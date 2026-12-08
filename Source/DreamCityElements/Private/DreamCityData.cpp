// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"

#include "DreamCityAdverts.h"
#include "DreamCityFarComponent.h"
#include "DreamCityWords.h"

#include "DreamCityNight.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "CompGeom/PolygonTriangulation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TextureResource.h"
#include "ConstrainedDelaunay2.h"
#include "DreamCityArrows.h"
#include "DreamCityBakeCache.h"
#include "DreamCityBinarySchema.h"
#include "DreamCityBuildings.h"
#include "DreamCityCity.h"
#include "DreamCityGeometry.h"
#include "DreamCityGores.h"
#include "DreamCityGuides.h"
#include "DreamCityHatching.h"
#include "DreamCityParks.h"
#include "DreamCityLayout.h"
#include "DreamCityLeaves.h"
#include "DreamCityLettering.h"
#include "DreamCityLog.h"
#include "DreamCitySkybridges.h"
#include "DreamCityStationStairs.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTerrain.h"
#include "DreamCityThrough.h"
#include "DreamCityViaducts.h"
#include "DreamCityWalkways.h"
#include "DreamCityWeather.h"
#include "Hash/xxhash.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/ObjectSaveContext.h"

namespace DreamCityDataPrivate
{
	using DreamCityGeometry::FPolygon;

	/** How far above the carriageway what lies on it is drawn, cm, so nothing flickers against it. */
	constexpr float GroundDrop = 3.0f;
	constexpr float SidewalkLift = 1.0f;

	/** A terrace's walls are drawn in pieces this long along its edges, measuring the land this far beyond, and not where it
	 *  and the land part by less than this, cm. */
	constexpr double TerraceWallStep = 250.0;
	constexpr double TerraceWallReach = 30.0;
	constexpr double TerraceWallLeast = 5.0;

	/** How far past a terrace's edge what lies just beyond it is looked at: land in a gap wider than this before the terrace
	 *  beyond is closed along the edge, cm. */
	constexpr double TerraceGapLeast = 1.0;

	/** Where what lies beyond a terrace wall's piece changes along it, the piece is split there to within this, cm. */
	constexpr double TerraceWallSplit = 5.0;

	/** How far below the lower side a terrace wall stands into the ground, so it meets the land drawn there, cm. */
	constexpr double TerraceWallFoot = 50.0;

	/** A terrace wall more than CopingLeast high has a coping along its top, on its higher side: how wide, how high, cm. */
	constexpr double CopingLeast = 30.0;
	constexpr double CopingWidth = 30.0;
	constexpr double CopingHeight = 15.0;
	/** What lies on the carriageway as a surface of its own, not paint -- a gore's paving, a hump -- lies this far over it, cm.
	 *  Paint is made at the height of what it is painted on, and lifted as it is laid (DreamCity::RoadPaint). */
	constexpr float OnCarriagewayLift = 2.0f;
	constexpr float WaterDrop = 60.0f;

	/** How far below the water a quay along its edge reaches, cm. */
	constexpr double QuayFoot = 100.0;

	/** A barrier across a road where it meets the edge of a city that is a world of its own: how high, and how thick, cm. */
	constexpr double EdgeBarrierHeight = 100.0;
	constexpr double EdgeBarrierThickness = 60.0;
	/** How far a wall's faces reach below the ground, so it stands in the ground where the ground dips. */
	constexpr float WallFoot = 50.0f;
	constexpr double MarkingHalfWidth = 7.5;

	/** Appends a triangle, wound so it faces Normal. */
	void AddTriangle(FDreamCitySurfaceMesh& Mesh, const int32 A, int32 B, int32 C, const FVector& Normal)
	{
		const FVector PA(Mesh.Positions[A]);
		const FVector PB(Mesh.Positions[B]);
		const FVector PC(Mesh.Positions[C]);
		if (FVector::DotProduct(FVector::CrossProduct(PB - PA, PC - PA), Normal) < 0)
		{
			Swap(B, C);
		}
		Mesh.Indices.Append({ A, B, C });
	}

	int32 AddVertex(FDreamCitySurfaceMesh& Mesh, const FVector& Position, const FVector2D& UV)
	{
		Mesh.Positions.Add(FVector3f(Position));
		Mesh.UVs.Add(FVector2f(UV));
		return Mesh.Positions.Num() - 1;
	}

	/** How much of a piece of land its triangulation may lose before it is drawn another way, cm2: one that keeps to the
	 *  outline loses none, and a sliver lost by one that does not leaves a hole however large the land round it. */
	constexpr double LostLand = 100.0;

	/** Where a triangulation of a piece of ground loses part of it, the piece is drawn square by square of a grid this wide,
	 *  cm, unless it is land over the ground's own grid. */
	constexpr double LostLandSquare = 500.0;

	/** Flat land wider than this is drawn square by square of a grid this wide on the world's grid, cm: a road moved at one
	 *  end of a block changes the triangles of the squares it reaches, not the whole block's. */
	constexpr double LandSquare = 5000.0;

	/** A ring without a point repeating the one before it or a spike going back on itself -- what a clipped polygon can be left
	 *  with where it was cut along an edge of its own, and a triangulation loses the land beside. */
	TArray<FVector2D> WithoutSpikes(const TArray<FVector2D>& Ring)
	{
		TArray<FVector2D> Out = Ring;
		for (bool bChanged = true; bChanged && Out.Num() >= 3;)
		{
			bChanged = false;
			for (int32 Index = 0; Index < Out.Num() && Out.Num() >= 3; ++Index)
			{
				const FVector2D& Before = Out[(Index + Out.Num() - 1) % Out.Num()];
				const FVector2D& After = Out[(Index + 1) % Out.Num()];
				const FVector2D In = Out[Index] - Before;
				const FVector2D On = After - Out[Index];
				const bool bRepeat = In.SizeSquared() < 1e-4;
				const bool bSpike = FMath::Abs(FVector2D::CrossProduct(In, On)) <= 1e-6 * In.Size() * On.Size() && FVector2D::DotProduct(In, On) < 0;
				if (bRepeat || bSpike)
				{
					Out.RemoveAt(Index);
					bChanged = true;
					break;
				}
			}
		}
		return Out;
	}

	/** Constrained Delaunay, which also copes with a ring that touches itself, each vertex put where Place says; the area it
	 *  covers, cm2, as the shape lies. Place before positions are stored as floats: reprojecting rounded X/Y can move a
	 *  sloping cut away from its road's original Z. */
	double AddPlaced(FDreamCitySurfaceMesh& Mesh, const FPolygon& Shape, TFunctionRef<FVector(const FVector2D&)> Place)
	{
		const TArray<FVector2D> Outer = WithoutSpikes(Shape.GetOuter().GetVertices());
		if (Outer.Num() < 3)
		{
			return 0.0;
		}
		FPolygon Polygon{ UE::Geometry::FPolygon2d(Outer) };
		for (const UE::Geometry::FPolygon2d& Hole : Shape.GetHoles())
		{
			const TArray<FVector2D> Kept = WithoutSpikes(Hole.GetVertices());
			if (Kept.Num() >= 3)
			{
				Polygon.AddHole(UE::Geometry::FPolygon2d(Kept), false, false);
			}
		}
		TArray<UE::Geometry::TVector2<double>> Vertices;
		const TArray<UE::Geometry::FIndex3i> Triangles = UE::Geometry::ConstrainedDelaunayTriangulateWithVertices<double>(Polygon, Vertices);
		const int32 First = Mesh.Positions.Num();
		for (const UE::Geometry::TVector2<double>& Vertex : Vertices)
		{
			const FVector Placed = Place(FVector2D(Vertex.X, Vertex.Y));
			AddVertex(Mesh, Placed, FVector2D(Placed));
		}
		double Covered = 0;
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			AddTriangle(Mesh, First + Triangle.A, First + Triangle.B, First + Triangle.C, FVector::UpVector);
			const FVector2D A(Vertices[Triangle.A].X, Vertices[Triangle.A].Y);
			Covered += FMath::Abs(FVector2D::CrossProduct(FVector2D(Vertices[Triangle.B].X, Vertices[Triangle.B].Y) - A, FVector2D(Vertices[Triangle.C].X, Vertices[Triangle.C].Y) - A)) * 0.5;
		}
		return Covered;
	}

	/** The same where the shape lies: each vertex where it is, at the height HeightAt gives it. */
	double AddTriangulated(FDreamCitySurfaceMesh& Mesh, const FPolygon& Shape, TFunctionRef<double(const FVector2D&)> HeightAt)
	{
		return AddPlaced(Mesh, Shape, [&HeightAt](const FVector2D& Point) { return FVector(Point, HeightAt(Point)); });
	}

	/** The lanes' turn arrows, each drawn in its own frame and laid along its lane, on its road's carriageway. */
	void AddTurnArrows(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout)
	{
		using namespace DreamCity::Arrows;
		for (const FDreamCityTurnArrow& Arrow : TurnArrows(Layout))
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Arrow.Lane];
			TArray<FPolygon> Pieces;
			for (const TArray<FVector2D>& Ring : Glyph(Arrow.bStraight, Arrow.bLeft, Arrow.bRight, Arrow.Squeeze))
			{
				Pieces.Add(DreamCityGeometry::RingPolygon(Ring));
			}
			for (const FPolygon& Piece : DreamCityGeometry::Union(Pieces))
			{
				AddPlaced(Mesh, Piece, [&Layout, &Lane, &Arrow](const FVector2D& Point)
				{
					return OnCarriageway(Layout, Lane, Arrow.Tail + Point.X, Point.Y);
				});
			}
		}
	}

	/** Square by square of a grid Step wide, each piece of the polygon within a square triangulated by itself, by a
	 *  triangulation that copes with a hole touching the outline or another hole: whole. The squares are cut on the world's
	 *  grid, so a square the polygon changed nothing of comes out as it did. */
	void AddSquareBySquare(FDreamCitySurfaceMesh& Mesh, const FPolygon& Polygon, const double Step, TFunctionRef<double(const FVector2D&)> HeightAt)
	{
		const FBox2D Box = DreamCityGeometry::PolygonBounds(Polygon);
		for (double Y = FMath::FloorToDouble(Box.Min.Y / Step) * Step; Y < Box.Max.Y; Y += Step)
		{
			for (double X = FMath::FloorToDouble(Box.Min.X / Step) * Step; X < Box.Max.X; X += Step)
			{
				const FPolygon Square = DreamCityGeometry::RingPolygon({ FVector2D(X, Y), FVector2D(X + Step, Y), FVector2D(X + Step, Y + Step), FVector2D(X, Y + Step) });
				for (const FPolygon& Piece : DreamCityGeometry::Intersection({ Polygon }, { Square }))
				{
					AddTriangulated(Mesh, Piece, HeightAt);
				}
			}
		}
	}

	/** The polygon triangulated whole, or, where its triangulation loses part of it, square by square. */
	void AddHeightField(FDreamCitySurfaceMesh& Mesh, const FPolygon& Polygon, TFunctionRef<double(const FVector2D&)> HeightAt)
	{
		const int32 FirstVertex = Mesh.Positions.Num();
		const int32 FirstIndex = Mesh.Indices.Num();
		if (AddTriangulated(Mesh, Polygon, HeightAt) >= DreamCityGeometry::PolygonArea(Polygon) - LostLand)
		{
			return;
		}
		Mesh.Positions.SetNum(FirstVertex);
		Mesh.UVs.SetNum(FirstVertex);
		Mesh.Indices.SetNum(FirstIndex);
		AddSquareBySquare(Mesh, Polygon, LostLandSquare, HeightAt);
	}

	/**
	 * Where a walkway runs against a building that opens onto it, the strip the building stands back across, floored at the
	 * walkway's height: its floor into Floor; into Slab, the slab under it, FootDeckThickness deep, and at each end the next strip
	 * does not carry on from, the slab's end and a parapet across the strip, DeckParapet high, on the strip's side of its end.
	 */
	void AddWalkwayFronts(FDreamCitySurfaceMesh& Floor, FDreamCitySurfaceMesh& Slab, const TConstArrayView<FDreamCityWalkwayFront> Fronts)
	{
		const auto CarriedOn = [&Fronts](const int32 Index, const bool bAtFrom)
		{
			const FDreamCityWalkwayFront& Here = Fronts[Index];
			const FVector2D End = bAtFrom ? Here.From : Here.To;
			for (int32 Other = 0; Other < Fronts.Num(); ++Other)
			{
				const FDreamCityWalkwayFront& There = Fronts[Other];
				if (Other != Index && FVector2D::Distance(bAtFrom ? There.To : There.From, End) <= 10.0
					&& FMath::Abs(There.Floor - Here.Floor) <= DreamCity::WalkwayFrontRise && There.Depth > 1.0)
				{
					return true;
				}
			}
			return false;
		};
		const FVector Up(0.0, 0.0, DreamCity::DeckParapet);
		for (int32 Index = 0; Index < Fronts.Num(); ++Index)
		{
			const FDreamCityWalkwayFront& Front = Fronts[Index];
			const FVector2D Way = (Front.To - Front.From).GetSafeNormal();
			if (Front.Depth <= 1.0 || Way.IsNearlyZero())
			{
				continue;
			}
			const FVector2D Back = Front.Inward * Front.Depth;
			const double Top = Front.Floor;
			const double Under = Top - DreamCity::FootDeckThickness;
			const FVector2D A = Front.From;
			const FVector2D B = Front.To;
			const FVector2D C = B + Back;
			const FVector2D D = A + Back;
			Floor.AddPolygon({ FVector(A, Top), FVector(B, Top), FVector(C, Top), FVector(D, Top) }, FVector::UpVector, FVector(Way, 0.0), FVector(Front.Inward, 0.0), FVector(A, Top));
			Slab.AddPolygon({ FVector(D, Under), FVector(C, Under), FVector(B, Under), FVector(A, Under) }, FVector::DownVector);
			for (const bool bAtFrom : { true, false })
			{
				if (CarriedOn(Index, bAtFrom))
				{
					continue;
				}
				// The end across the strip, from the street line back to the building, facing out of the strip.
				const FVector2D P = bAtFrom ? A : B;
				const FVector2D Q = bAtFrom ? D : C;
				const FVector2D Out = bAtFrom ? -Way : Way;
				const FVector2D Thick = -Out * DreamCity::DeckParapetThickness;
				Slab.AddPolygon({ FVector(P, Under), FVector(Q, Under), FVector(Q, Top), FVector(P, Top) }, FVector(Out, 0.0));
				Slab.AddPolygon({ FVector(P, Top), FVector(Q, Top), FVector(Q, Top) + Up, FVector(P, Top) + Up }, FVector(Out, 0.0));
				Slab.AddPolygon({ FVector(Q + Thick, Top), FVector(P + Thick, Top), FVector(P + Thick, Top) + Up, FVector(Q + Thick, Top) + Up }, FVector(-Out, 0.0));
				Slab.AddPolygon({ FVector(P, Top) + Up, FVector(Q, Top) + Up, FVector(Q + Thick, Top) + Up, FVector(P + Thick, Top) + Up }, FVector::UpVector);
				Slab.AddPolygon({ FVector(P + Thick, Top), FVector(P, Top), FVector(P, Top) + Up, FVector(P + Thick, Top) + Up }, FVector(-Front.Inward, 0.0));
			}
		}
	}

	void AddFlat(FDreamCitySurfaceMesh& Mesh, const FPolygon& Polygon, const double Z)
	{
		AddHeightField(Mesh, Polygon, [Z](const FVector2D&) { return Z; });
	}

	/** Land flat at Z: no wider than LandSquare, triangulated whole; wider, square by square of LandSquare on the world's grid. */
	void AddFlatLand(FDreamCitySurfaceMesh& Mesh, const FPolygon& Polygon, const double Z)
	{
		if (DreamCityGeometry::PolygonBounds(Polygon).GetSize().GetMax() <= LandSquare)
		{
			AddFlat(Mesh, Polygon, Z);
			return;
		}
		AddSquareBySquare(Mesh, Polygon, LandSquare, [Z](const FVector2D&) { return Z; });
	}

	/** A ring with a point at most Step apart along each side. */
	TArray<FVector2D> Densified(const TArray<FVector2D>& Ring, const double Step)
	{
		TArray<FVector2D> Out;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / Step));
			for (int32 Part = 0; Part < Steps; ++Part)
			{
				Out.Add(FMath::Lerp(A, B, double(Part) / Steps));
			}
		}
		return Out;
	}

	/** Land over the ground's grid: a point every two cells within it, and along its outline as often as a terrace's wall has
	 *  a piece -- so where a wall stands along it, the land meets the wall's top piece by piece -- each at the ground's height
	 *  there and Lift more, so a hill is drawn as a hill and not as a flat across its block. */
	void AddTerrain(FDreamCitySurfaceMesh& Mesh, const FPolygon& Polygon, const double Step, const TFunctionRef<double(const FVector2D&)> GroundAt, const double Lift)
	{
		const double Along = FMath::Min(Step, TerraceWallStep);
		UE::Geometry::TConstrainedDelaunay2<double> Triangulation;
		const auto AddRing = [&Triangulation](const TArray<FVector2D>& Ring, const bool bHole)
		{
			UE::Geometry::FPolygon2d Loop(Ring);
			if (Loop.IsClockwise() != bHole)
			{
				Loop.Reverse();
			}
			Triangulation.Add(Loop, bHole);
		};
		TArray<TArray<FVector2D>> Rings = { Densified(WithoutSpikes(Polygon.GetOuter().GetVertices()), Along) };
		AddRing(Rings[0], false);
		for (const UE::Geometry::FPolygon2d& Hole : Polygon.GetHoles())
		{
			AddRing(Rings.Add_GetRef(Densified(WithoutSpikes(Hole.GetVertices()), Along)), true);
		}
		// Points within, none nearer the outline than a quarter step: one nearly on it would leave the triangulation unable
		// to keep to it.
		const auto NearTheOutline = [&Rings, Step](const FVector2D& Point)
		{
			for (const TArray<FVector2D>& Ring : Rings)
			{
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					const FVector2D& A = Ring[Index];
					const FVector2D Along = Ring[(Index + 1) % Ring.Num()] - A;
					const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
					if (FVector2D::DistSquared(Point, A + Along * T) < FMath::Square(0.25 * Step))
					{
						return true;
					}
				}
			}
			return false;
		};
		const FBox2D Bounds = DreamCityGeometry::PolygonBounds(Polygon);
		for (double Y = FMath::CeilToDouble(Bounds.Min.Y / Step) * Step; Y < Bounds.Max.Y; Y += Step)
		{
			for (double X = FMath::CeilToDouble(Bounds.Min.X / Step) * Step; X < Bounds.Max.X; X += Step)
			{
				const FVector2D Point(X, Y);
				if (DreamCityGeometry::PointInPolygon(Point, Polygon) && !NearTheOutline(Point))
				{
					Triangulation.Vertices.Emplace(X, Y);
				}
			}
		}
		// Square by square of the grid instead: as fine, and whole.
		const auto SquareBySquare = [&Mesh, &Polygon, &GroundAt, Lift, Step]()
		{
			AddSquareBySquare(Mesh, Polygon, Step, [&GroundAt, Lift](const FVector2D& Point) { return GroundAt(Point) + Lift; });
		};
		if (!Triangulation.Triangulate())
		{
			SquareBySquare();
			return;
		}
		// Only what lies within: where the triangulation could not keep to the outline, it fills past it. Where it lost part of
		// the land instead -- a hole touching the outline can leave it unable to tell inside from out -- the land is drawn
		// square by square.
		TArray<UE::Geometry::FIndex3i> Within;
		double Kept = 0;
		for (const UE::Geometry::FIndex3i& Triangle : Triangulation.Triangles)
		{
			const FVector2D A(Triangulation.Vertices[Triangle.A]);
			const FVector2D B(Triangulation.Vertices[Triangle.B]);
			const FVector2D C(Triangulation.Vertices[Triangle.C]);
			if (DreamCityGeometry::PointInPolygon((A + B + C) / 3.0, Polygon))
			{
				Within.Add(Triangle);
				Kept += FMath::Abs(FVector2D::CrossProduct(B - A, C - A)) * 0.5;
			}
		}
		if (Kept < DreamCityGeometry::PolygonArea(Polygon) - LostLand)
		{
			SquareBySquare();
			return;
		}
		const int32 First = Mesh.Positions.Num();
		for (const FVector2D& Vertex : Triangulation.Vertices)
		{
			const FVector2D Point(Vertex.X, Vertex.Y);
			AddVertex(Mesh, FVector(Point, GroundAt(Point) + Lift), Point);
		}
		for (const UE::Geometry::FIndex3i& Triangle : Within)
		{
			AddTriangle(Mesh, First + Triangle.A, First + Triangle.B, First + Triangle.C, FVector::UpVector);
		}
	}

	/** How steep a way for people on foot may climb before it is stepped, and how high a step is at most, cm. */
	constexpr double MostRamp = 0.08;
	constexpr double MostRiser = 17.0;

	/** How far below a flight of steps its sides reach, below the slope it climbs, its lowest tread and what lies beside it,
	 *  cm; and how far out from a side what lies beside it is looked at. */
	constexpr double StepSideFoot = 50.0;
	constexpr double StepBeside = 100.0;

	/** A strip as paving that people walk: a slope where it climbs gently, steps where it climbs steeply -- treads level, each
	 *  rising MostRiser at most, a riser between each, and along each side of a flight, beside each tread, its side down below
	 *  the slope it climbs and below what lies beside it (GroundAt: the ground fitted to the streets, as high as a junction
	 *  or a road there), so nothing shows through under the treads from beside them. */
	void AddSteps(FDreamCitySurfaceMesh& Mesh, const FDreamCityRoadStrip& Strip, const float Lift, const TFunction<double(const FVector2D&)>& GroundAt = nullptr)
	{
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		for (int32 Row = 0; Row + 1 < Count; ++Row)
		{
			const FVector L0 = Strip.Left[Row];
			const FVector L1 = Strip.Left[Row + 1];
			const FVector R0 = Strip.Right[Row];
			const FVector R1 = Strip.Right[Row + 1];
			const double Rise = ((L1.Z + R1.Z) - (L0.Z + R0.Z)) * 0.5;
			const double Run = FVector::Dist2D((L0 + R0) * 0.5, (L1 + R1) * 0.5);
			const FVector Up(0.0, 0.0, Lift);
			if (Run <= 0.0 || FMath::Abs(Rise) <= MostRamp * Run)
			{
				Mesh.AddPolygon({ L0 + Up, R0 + Up, R1 + Up, L1 + Up }, FVector::UpVector);
				continue;
			}
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(Rise) / MostRiser));
			const FVector2D Along = FVector2D((L1 + R1) - (L0 + R0)).GetSafeNormal();
			const FVector Riser = FVector(Rise > 0.0 ? -Along : Along, 0.0);
			const double Bottom = (L0.Z + R0.Z) * 0.5;
			// Where the flight starts and ends, between its level tread and the row there -- which falls across the strip as the
			// road does -- a face each way, so what meets it there meets it whole.
			const auto Close = [&Mesh, &Along](const FVector& Left, const FVector& Right, const double LeftTread, const double RightTread)
			{
				if (FMath::Abs(Left.Z - LeftTread) < 1.0 && FMath::Abs(Right.Z - RightTread) < 1.0)
				{
					return;
				}
				const TArray<FVector> Face = { FVector(Left.X, Left.Y, FMath::Min(Left.Z, LeftTread)), FVector(Right.X, Right.Y, FMath::Min(Right.Z, RightTread)),
					FVector(Right.X, Right.Y, FMath::Max(Right.Z, RightTread)), FVector(Left.X, Left.Y, FMath::Max(Left.Z, LeftTread)) };
				Mesh.AddPolygon(Face, FVector(Along, 0.0));
				Mesh.AddPolygon(Face, FVector(-Along, 0.0));
			};
			Close(L0 + Up, R0 + Up, Bottom + Lift, Bottom + Lift);
			Close(L1 + Up, R1 + Up, Bottom + Rise + Lift, Bottom + Rise + Lift);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const double T0 = double(Step) / Steps;
				const double T1 = double(Step + 1) / Steps;
				const double Tread = Bottom + Rise * Step / Steps + Lift;
				const double Next = Bottom + Rise * (Step + 1) / Steps + Lift;
				const FVector A = FMath::Lerp(L0, L1, T0);
				const FVector B = FMath::Lerp(R0, R1, T0);
				const FVector C = FMath::Lerp(R0, R1, T1);
				const FVector D = FMath::Lerp(L0, L1, T1);
				Mesh.AddPolygon({ FVector(A.X, A.Y, Tread), FVector(B.X, B.Y, Tread), FVector(C.X, C.Y, Tread), FVector(D.X, D.Y, Tread) }, FVector::UpVector);
				if (Step + 1 < Steps || !FMath::IsNearlyEqual(Tread, Next))
				{
					Mesh.AddPolygon({ FVector(D.X, D.Y, Tread), FVector(C.X, C.Y, Tread), FVector(C.X, C.Y, Next), FVector(D.X, D.Y, Next) }, Riser);
				}
				const double Low = FMath::Min(Tread, FMath::Min(FMath::Min(A.Z, B.Z), FMath::Min(C.Z, D.Z)) + Lift);
				const FVector2D Across = FVector2D(B - A).GetSafeNormal();
				const auto FootBeside = [&GroundAt, Low](const FVector& From, const FVector& To, const FVector2D& Out)
				{
					const double Beside = GroundAt ? FMath::Min(GroundAt(FVector2D(From) + Out * StepBeside), GroundAt(FVector2D(To) + Out * StepBeside)) : Low;
					return FMath::Min(Low, Beside) - StepSideFoot;
				};
				const double LeftFoot = FootBeside(A, D, -Across);
				const double RightFoot = FootBeside(B, C, Across);
				Mesh.AddPolygon({ FVector(A.X, A.Y, LeftFoot), FVector(D.X, D.Y, LeftFoot), FVector(D.X, D.Y, Tread), FVector(A.X, A.Y, Tread) }, FVector(-Across, 0.0));
				Mesh.AddPolygon({ FVector(B.X, B.Y, RightFoot), FVector(C.X, C.Y, RightFoot), FVector(C.X, C.Y, Tread), FVector(B.X, B.Y, Tread) }, FVector(Across, 0.0));
				// Where the slope climbs above the tread, the ground beside it does too: its edge, facing the treads, up to the slope.
				for (const TPair<FVector, FVector>& Side : { TPair<FVector, FVector>(A, D), TPair<FVector, FVector>(B, C) })
				{
					const double SlopeFrom = Side.Key.Z + Lift;
					const double SlopeTo = Side.Value.Z + Lift;
					if (FMath::Max(SlopeFrom, SlopeTo) <= Tread + 1.0)
					{
						continue;
					}
					TArray<FVector> Edge = { FVector(Side.Key.X, Side.Key.Y, Tread), FVector(Side.Value.X, Side.Value.Y, Tread) };
					if (SlopeTo > Tread + 1.0)
					{
						Edge.Add(FVector(Side.Value.X, Side.Value.Y, SlopeTo));
					}
					if (SlopeFrom > Tread + 1.0)
					{
						Edge.Add(FVector(Side.Key.X, Side.Key.Y, SlopeFrom));
					}
					Mesh.AddPolygon(Edge, FVector(Side.Key == A ? Across : -Across, 0.0));
				}
			}
		}
	}

	/** A junction boundary meets its road strips at their own heights. Between cuts, grade each corner along
	 *  its boundary; use that same boundary to lift vertices introduced when a crossing ring is made simple. Where no cut
	 *  is, each corner lies on the face, at DefaultAt. Made simple first, since a face or a corner crosses itself where cut
	 *  short; and without what Clips covers. */
	void AddGradedRing(FDreamCitySurfaceMesh& Mesh, TConstArrayView<FVector2D> Ring, TConstArrayView<FVector> Cuts, const TFunctionRef<double(const FVector2D&)> DefaultAt, const double Lift,
		TConstArrayView<FPolygon> Clips = TConstArrayView<FPolygon>())
	{
		if (Ring.Num() < 3)
		{
			return;
		}
		const TArray<double> Heights = DreamCity::GradedRingHeights(Ring, Cuts, DefaultAt);
		const double DefaultZ = Heights[0];
		// Without what Clips covers: a corner's sidewalk kept off the carriageway it folds over at a sharp corner.
		const TArray<FPolygon> Pieces = Clips.IsEmpty() ? DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Ring) })
			: DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Ring) }, Clips);
		if (!Heights.ContainsByPredicate([DefaultZ](const double Height) { return Height != DefaultZ; }))
		{
			// Keep flat streets' geometry and vertex order unchanged.
			for (const FPolygon& Piece : Pieces)
			{
				AddFlat(Mesh, Piece, DefaultZ + Lift);
			}
			return;
		}
		const auto HeightAt = [Ring, &Heights, DefaultZ, Lift](const FVector2D& Point)
		{
			double Closest = TNumericLimits<double>::Max();
			double Height = DefaultZ;
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const int32 Next = (Index + 1) % Ring.Num();
				double T = 0;
				const double Distance = DreamCityGeometry::DistanceToSegment(Point, Ring[Index], Ring[Next], T);
				if (Distance < Closest)
				{
					Closest = Distance;
					Height = FMath::Lerp(Heights[Index], Heights[Next], T);
				}
			}
			return Height + Lift;
		};
		for (const FPolygon& Piece : Pieces)
		{
			AddHeightField(Mesh, Piece, HeightAt);
		}
	}

	/** A strip's quads, its own texture coordinates kept. */
	void AddStrip(FDreamCitySurfaceMesh& Mesh, const FDreamCityRoadStrip& Strip, const float Lift)
	{
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		if (Count < 2)
		{
			return;
		}
		const FVector Up(0, 0, Lift);
		const int32 First = Mesh.Positions.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			AddVertex(Mesh, Strip.Left[Index] + Up, Strip.LeftUV.IsValidIndex(Index) ? Strip.LeftUV[Index] : FVector2D(Strip.Left[Index]));
			AddVertex(Mesh, Strip.Right[Index] + Up, Strip.RightUV.IsValidIndex(Index) ? Strip.RightUV[Index] : FVector2D(Strip.Right[Index]));
		}
		for (int32 Index = 0; Index + 1 < Count; ++Index)
		{
			const int32 L0 = First + Index * 2;
			const int32 R0 = L0 + 1;
			const int32 L1 = L0 + 2;
			const int32 R1 = L0 + 3;
			AddTriangle(Mesh, L0, R0, R1, FVector::UpVector);
			AddTriangle(Mesh, L0, R1, L1, FVector::UpVector);
		}
	}

	/** A carriageway's second texture coordinates for every vertex it has (DreamCity::KerbUV): those it has none for -- a
	 *  junction's face, a gore's -- far from any kerb. */
	void PadKerbUVs(FDreamCitySurfaceMesh& Mesh)
	{
		if (Mesh.Positions.IsEmpty())
		{
			return;
		}
		Mesh.ExtraUVChannels = 1;
		while (Mesh.ExtraUVs.Num() < Mesh.Positions.Num())
		{
			Mesh.ExtraUVs.Add(DreamCity::KerbUV::None());
		}
	}

	/** A road's carriageway, as AddStrip lays it, each vertex saying how far it is from either edge -- 0 from its own, the
	 *  strip's width from the other (DreamCity::KerbUV). */
	void AddCarriageway(FDreamCitySurfaceMesh& Mesh, const FDreamCityRoadStrip& Strip, const float Lift)
	{
		PadKerbUVs(Mesh);
		const int32 First = Mesh.Positions.Num();
		AddStrip(Mesh, Strip, Lift);
		if (Mesh.Positions.Num() == First)
		{
			return;
		}
		Mesh.ExtraUVChannels = 1;
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Width = Strip.LeftUV.IsValidIndex(Index) && Strip.RightUV.IsValidIndex(Index) ? Strip.RightUV[Index].Y - Strip.LeftUV[Index].Y
				: FVector2D::Distance(FVector2D(Strip.Left[Index]), FVector2D(Strip.Right[Index]));
			Mesh.ExtraUVs.Add(DreamCity::KerbUV::Of(0.0, Width));
			Mesh.ExtraUVs.Add(DreamCity::KerbUV::Of(Width, 0.0));
		}
		check(Mesh.ExtraUVs.Num() == Mesh.Positions.Num());
	}

	/** A strip's quads, as AddStrip lays them, but for each whose middle lies within one of Rings. */
	void AddStripOutside(FDreamCitySurfaceMesh& Mesh, const FDreamCityRoadStrip& Strip, const float Lift, const TConstArrayView<TArray<FVector2D>> Rings)
	{
		const auto Within = [&Rings](const FVector2D& Point)
		{
			return Rings.ContainsByPredicate([&Point](const TArray<FVector2D>& Ring)
			{
				bool bInside = false;
				for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
				{
					const FVector2D& P = Ring[Index];
					const FVector2D& Q = Ring[Previous];
					bInside ^= (P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X;
				}
				return bInside;
			});
		};
		// Runs of rows between the quads left out, each laid as a strip of its own.
		FDreamCityRoadStrip Run;
		const auto Lay = [&Mesh, &Run, Lift]()
		{
			if (Run.Left.Num() >= 2)
			{
				AddStrip(Mesh, Run, Lift);
			}
			Run = FDreamCityRoadStrip();
		};
		const auto Take = [&Run, &Strip](const int32 Row)
		{
			Run.Left.Add(Strip.Left[Row]);
			Run.Right.Add(Strip.Right[Row]);
			Run.LeftUV.Add(Strip.LeftUV.IsValidIndex(Row) ? Strip.LeftUV[Row] : FVector2D(Strip.Left[Row]));
			Run.RightUV.Add(Strip.RightUV.IsValidIndex(Row) ? Strip.RightUV[Row] : FVector2D(Strip.Right[Row]));
		};
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		for (int32 Row = 0; Row + 1 < Count; ++Row)
		{
			if (Within(FVector2D(Strip.Left[Row] + Strip.Right[Row] + Strip.Left[Row + 1] + Strip.Right[Row + 1]) * 0.25))
			{
				Lay();
				continue;
			}
			if (Run.Left.IsEmpty())
			{
				Take(Row);
			}
			Take(Row + 1);
		}
		Lay();
	}

	/** Tactile paving lies this far over the sidewalk, cm. */
	constexpr float TactileLift = 0.5f;

	/** A hump: how high it stands, how much of its depth along the road each slope up to its top takes, and how wide each of its
	 *  blocks across the road is at most, cm. */
	constexpr double HumpHeight = 4.0;
	constexpr double HumpSlope = 0.3;
	constexpr double HumpBlock = 45.0;

	/**
	 * A hump over Strip, as deep as the strip and from its left side to its right: a slope up from its near side, a flat top and a
	 * slope down to its far side, closed at either end, in blocks across the road no wider than HumpBlock, yellow and dark in turn
	 * from the left. Each block's texture coordinates are the strip's under it.
	 */
	void AddHump(FDreamCitySurfaceMesh& Yellow, FDreamCitySurfaceMesh& Dark, const FDreamCityRoadStrip& Strip, const float Lift)
	{
		const int32 Last = FMath::Min(Strip.Left.Num(), Strip.Right.Num()) - 1;
		if (Last < 1)
		{
			return;
		}
		const auto UVAt = [&Strip](const int32 Row, const bool bRight)
		{
			const TArray<FVector2D>& UVs = bRight ? Strip.RightUV : Strip.LeftUV;
			return UVs.IsValidIndex(Row) ? UVs[Row] : FVector2D(bRight ? Strip.Right[Row] : Strip.Left[Row]);
		};
		const double Wide = (FVector::Dist2D(Strip.Left[0], Strip.Right[0]) + FVector::Dist2D(Strip.Left[Last], Strip.Right[Last])) * 0.5;
		const int32 Blocks = FMath::Max(1, FMath::CeilToInt32(Wide / HumpBlock - UE_KINDA_SMALL_NUMBER));
		// Along the hump, from its near side: where each slope meets the top, and how high it stands there.
		const double Along[] = { 0.0, HumpSlope, 1.0 - HumpSlope, 1.0 };
		const double High[] = { 0.0, HumpHeight, HumpHeight, 0.0 };
		const FVector Outward = (Strip.Left[0] - Strip.Right[0]).GetSafeNormal2D();
		for (int32 Block = 0; Block < Blocks; ++Block)
		{
			FDreamCitySurfaceMesh& Mesh = Block % 2 == 0 ? Yellow : Dark;
			// Each block's corners, row by row along it, at its left side and its right.
			int32 Corners[4][2];
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const double Across = static_cast<double>(Block + Side) / Blocks;
				const FVector Near = FMath::Lerp(Strip.Left[0], Strip.Right[0], Across);
				const FVector Far = FMath::Lerp(Strip.Left[Last], Strip.Right[Last], Across);
				const FVector2D NearUV = FMath::Lerp(UVAt(0, false), UVAt(0, true), Across);
				const FVector2D FarUV = FMath::Lerp(UVAt(Last, false), UVAt(Last, true), Across);
				for (int32 Row = 0; Row < 4; ++Row)
				{
					Corners[Row][Side] = AddVertex(Mesh, FMath::Lerp(Near, Far, Along[Row]) + FVector(0, 0, Lift + High[Row]), FMath::Lerp(NearUV, FarUV, Along[Row]));
				}
			}
			for (int32 Row = 0; Row < 3; ++Row)
			{
				AddTriangle(Mesh, Corners[Row][0], Corners[Row][1], Corners[Row + 1][1], FVector::UpVector);
				AddTriangle(Mesh, Corners[Row][0], Corners[Row + 1][1], Corners[Row + 1][0], FVector::UpVector);
			}
			// Its ends, at the kerbs.
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if ((Side == 0 && Block == 0) || (Side == 1 && Block == Blocks - 1))
				{
					const FVector Facing = Side == 0 ? Outward : -Outward;
					AddTriangle(Mesh, Corners[0][Side], Corners[1][Side], Corners[2][Side], Facing);
					AddTriangle(Mesh, Corners[0][Side], Corners[2][Side], Corners[3][Side], Facing);
				}
			}
		}
	}

	/** A crossing's bars, how wide each and the gap between, and how far in from the kerbs the first and last stay at least,
	 *  cm. */
	constexpr double ZebraBar = 45.0;
	constexpr double ZebraGap = 45.0;
	constexpr double ZebraKerb = 25.0;

	/**
	 * A crossing painted on its strip of the carriageway: bars along the road, ZebraBar wide and ZebraGap apart across it,
	 * the run of them in the middle, at the strip's heights. Laid, each bar is cut where the carriageway's triangles under it
	 * meet (DreamCity::RoadPaint): where a road leans one way and climbs another its quads do not lie flat.
	 */
	void AddZebra(FDreamCitySurfaceMesh& Mesh, const FDreamCityRoadStrip& Strip)
	{
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		if (Count < 2)
		{
			return;
		}
		double Narrowest = TNumericLimits<double>::Max();
		for (int32 Row = 0; Row < Count; ++Row)
		{
			Narrowest = FMath::Min(Narrowest, FVector::Dist2D(Strip.Left[Row], Strip.Right[Row]));
		}
		const int32 Bars = FMath::FloorToInt32((Narrowest - 2.0 * ZebraKerb + ZebraGap) / (ZebraBar + ZebraGap));
		if (Bars < 1)
		{
			return;
		}
		// From the left kerb, where the first bar begins, cm: the bars centred across the narrowest row, and each row's
		// width shared out as the narrowest's, so the bars run square to the kerbs whatever the crossing's ends lean.
		const double Inset = (Narrowest - (Bars * (ZebraBar + ZebraGap) - ZebraGap)) * 0.5;
		const auto Across = [&Strip, Narrowest](const int32 Row, const double At)
		{
			const double Width = FMath::Max(FVector::Dist2D(Strip.Left[Row], Strip.Right[Row]), UE_KINDA_SMALL_NUMBER);
			return FMath::Lerp(Strip.Left[Row], Strip.Right[Row], (At + (Width - Narrowest) * 0.5) / Width);
		};
		for (int32 Bar = 0; Bar < Bars; ++Bar)
		{
			const double From = Inset + Bar * (ZebraBar + ZebraGap);
			const double To = From + ZebraBar;
			for (int32 Row = 0; Row + 1 < Count; ++Row)
			{
				const int32 First = Mesh.Positions.Num();
				for (const FVector& Corner : { Across(Row, From), Across(Row, To), Across(Row + 1, To), Across(Row + 1, From) })
				{
					AddVertex(Mesh, Corner, FVector2D(Corner));
				}
				AddTriangle(Mesh, First, First + 1, First + 2, FVector::UpVector);
				AddTriangle(Mesh, First, First + 2, First + 3, FVector::UpVector);
			}
		}
	}

	/** A line of paint, as a thin strip along it. */
	void AddLine(FDreamCitySurfaceMesh& Mesh, TConstArrayView<FVector> Points)
	{
		FDreamCityRoadStrip Strip;
		double Along = 0;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D Direction = FVector2D(Points[FMath::Min(Index + 1, Points.Num() - 1)] - Points[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			const FVector Side(-Direction.Y * MarkingHalfWidth, Direction.X * MarkingHalfWidth, 0.0);
			Along += Index > 0 ? FVector::Dist2D(Points[Index - 1], Points[Index]) : 0.0;
			Strip.Left.Add(Points[Index] - Side);
			Strip.Right.Add(Points[Index] + Side);
			Strip.LeftUV.Emplace(Along, -MarkingHalfWidth);
			Strip.RightUV.Emplace(Along, MarkingHalfWidth);
		}
		AddStrip(Mesh, Strip, 0.0f);
	}

	/** A gore's paint: a line along each side, within it, and a chevron across it every ChevronStep back from its nose while it
	 *  is ChevronLeast wide there, its bars ChevronBar wide, a V pointing back to where it starts and clipped to within the
	 *  lines, cm. */
	constexpr double GoreLine = 2.0 * MarkingHalfWidth;
	constexpr double ChevronStep = 300.0;
	constexpr double ChevronLeast = 100.0;
	constexpr double ChevronBar = 45.0;

	/** A gore paved rib by rib between its sides, Lift over them, and painted. */
	void AddGore(FDreamCitySurfaceMesh& Paving, FDreamCitySurfaceMesh& Paint, const FDreamCityGore& Gore, const double Lift)
	{
		const int32 Ribs = FMath::Min(Gore.Right.Num(), Gore.Left.Num());
		const FVector Up(0.0, 0.0, Lift);
		for (int32 Rib = 0; Rib + 1 < Ribs; ++Rib)
		{
			const int32 First = Paving.Positions.Num();
			for (const FVector& Corner : { Gore.Right[Rib], Gore.Right[Rib + 1], Gore.Left[Rib + 1], Gore.Left[Rib] })
			{
				AddVertex(Paving, Corner + Up, FVector2D(Corner));
			}
			if (FVector::Dist2D(Gore.Right[Rib + 1], Gore.Left[Rib + 1]) >= 1.0)
			{
				AddTriangle(Paving, First, First + 1, First + 2, FVector::UpVector);
			}
			if (FVector::Dist2D(Gore.Right[Rib], Gore.Left[Rib]) >= 1.0)
			{
				AddTriangle(Paving, First, First + 2, First + 3, FVector::UpVector);
			}
		}

		// A line just within each side, rib by rib, narrowing to the middle where the gore is narrower than two.
		const TArray<FVector> Middle = Gore.Middle();
		for (const TArray<FVector>* Side : { &Gore.Right, &Gore.Left })
		{
			FDreamCityRoadStrip Line;
			for (int32 Rib = 0; Rib < Ribs; ++Rib)
			{
				const FVector2D Inward = FVector2D(Middle[Rib] - (*Side)[Rib]);
				const FVector2D Within = FVector2D((*Side)[Rib]) + Inward.GetSafeNormal() * FMath::Min(GoreLine, Inward.Size());
				Line.Left.Add((*Side)[Rib]);
				Line.Right.Add(FVector(Within, Gore.HeightAt(Within)));
			}
			AddStrip(Paint, Line, static_cast<float>(Lift));
		}

		// The chevrons within the lines, each a V of two bars.
		const TArray<FPolygon> Inside = DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Gore.Outline()) }, -GoreLine);
		const TArray<double> Stations = Gore.Stations();
		for (double At = Stations.Last() - ChevronStep * 0.5; At > 0.0; At -= ChevronStep)
		{
			int32 Segment = 0;
			while (Segment + 2 < Stations.Num() && Stations[Segment + 1] < At)
			{
				++Segment;
			}
			const double T = (At - Stations[Segment]) / FMath::Max(Stations[Segment + 1] - Stations[Segment], UE_DOUBLE_KINDA_SMALL_NUMBER);
			const double Wide = FMath::Lerp(FVector::Dist2D(Gore.Right[Segment], Gore.Left[Segment]), FVector::Dist2D(Gore.Right[Segment + 1], Gore.Left[Segment + 1]), T);
			if (Wide < ChevronLeast)
			{
				break;
			}
			const FVector2D Apex(FMath::Lerp(Middle[Segment], Middle[Segment + 1], T));
			const FVector2D Out = FVector2D(Middle[Segment + 1] - Middle[Segment]).GetSafeNormal();
			const FVector2D Side(-Out.Y, Out.X);
			TArray<FPolygon> Bars;
			for (const double Hand : { 1.0, -1.0 })
			{
				// Each bar from just behind the apex out past the side it runs to, the lines clipping it.
				const FVector2D Arm = (Out + Side * Hand).GetSafeNormal();
				const FVector2D Across = FVector2D(-Arm.Y, Arm.X) * (ChevronBar * 0.5);
				const FVector2D From = Apex - Arm * (ChevronBar * 0.5);
				const FVector2D To = Apex + Arm * Wide;
				Bars.Add(DreamCityGeometry::RingPolygon({ From - Across, To - Across, To + Across, From + Across }));
			}
			for (const FPolygon& Piece : DreamCityGeometry::Intersection(DreamCityGeometry::Union(Bars), Inside))
			{
				AddPlaced(Paint, Piece, [&Gore, Lift](const FVector2D& Point) { return FVector(Point, Gore.HeightAt(Point) + Lift); });
			}
		}
	}

	/** A hatched zone's paint (DreamCityHatching.h): a line HatchLine wide just within its edge, and within the line, clipped
	 *  to it: bars HatchBar wide every HatchStep across it along its Bars; a box nobody stops in's grid, lines GridLine wide
	 *  every GridStep along its Bars and square to them, or its two diagonals, as wide, cm. Yellow, it lies over the white
	 *  lines and arrows of the lane a stop's box lies on, and the guide lines through a junction (DreamCity::RoadPaint). */
	constexpr double HatchLine = 2.0 * MarkingHalfWidth;
	constexpr double HatchStep = 140.0;
	constexpr double HatchBar = 40.0;
	constexpr double GridLine = 2.0 * MarkingHalfWidth;
	constexpr double GridStep = 150.0;

	/** Bars Width wide every Step across a zone with these corners, along Along, the first half a step in from its edge. */
	TArray<FPolygon> BarsAcross(TConstArrayView<FVector2D> Corners, const FVector2D& Along, const double Width, const double Step)
	{
		const FVector2D Across(-Along.Y, Along.X);
		const FVector2D Origin = Corners[0];
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		double Back = TNumericLimits<double>::Max();
		double Front = TNumericLimits<double>::Lowest();
		for (const FVector2D& Corner : Corners)
		{
			const double A = FVector2D::DotProduct(Corner - Origin, Across);
			const double B = FVector2D::DotProduct(Corner - Origin, Along);
			Low = FMath::Min(Low, A);
			High = FMath::Max(High, A);
			Back = FMath::Min(Back, B);
			Front = FMath::Max(Front, B);
		}
		TArray<FPolygon> Bars;
		for (double At = Low + Step * 0.5; At < High; At += Step)
		{
			const FVector2D Middle = Origin + Across * At;
			const FVector2D From = Middle + Along * (Back - Width);
			const FVector2D To = Middle + Along * (Front + Width);
			const FVector2D Side = Across * (Width * 0.5);
			Bars.Add(DreamCityGeometry::RingPolygon({ From - Side, To - Side, To + Side, From + Side }));
		}
		return Bars;
	}

	void AddHatch(FDreamCitySurfaceMesh& Paint, const FDreamCityHatch& Hatch, const TFunctionRef<double(const FVector2D&)> HeightAt)
	{
		if (Hatch.Outline.Num() < 3)
		{
			return;
		}
		TArray<FPolygon> Holes;
		for (const TArray<FVector2D>& Hole : Hatch.Holes)
		{
			if (Hole.Num() >= 3)
			{
				Holes.Add(DreamCityGeometry::RingPolygon(Hole));
			}
		}
		const FPolygon Outer = DreamCityGeometry::RingPolygon(Hatch.Outline);
		const TArray<FPolygon> Zone = Holes.IsEmpty() ? TArray<FPolygon>{ Outer } : DreamCityGeometry::Difference({ Outer }, Holes);
		const TArray<FPolygon> Inside = DreamCityGeometry::Offset(Zone, -HatchLine);
		for (const FPolygon& Piece : DreamCityGeometry::Difference(Zone, Inside))
		{
			AddTriangulated(Paint, Piece, HeightAt);
		}

		// Within the line, counted from its first corner: the bars every HatchStep across the zone; a grid, every GridStep along
		// its Bars and square to them, one union so its crossings are drawn once; or the diagonals from corner to corner.
		const FVector2D Along = Hatch.Bars.GetSafeNormal();
		TArray<FPolygon> Bars;
		switch (Hatch.Pattern)
		{
		case EDreamCityHatchPattern::Grid:
			Bars = BarsAcross(Hatch.Outline, Along, GridLine, GridStep);
			Bars.Append(BarsAcross(Hatch.Outline, FVector2D(-Along.Y, Along.X), GridLine, GridStep));
			Bars = DreamCityGeometry::Union(Bars);
			break;
		case EDreamCityHatchPattern::Cross:
			if (Hatch.Outline.Num() == 4)
			{
				for (const int32 First : { 0, 1 })
				{
					const FVector2D From = Hatch.Outline[First];
					const FVector2D To = Hatch.Outline[First + 2];
					const FVector2D Way = (To - From).GetSafeNormal();
					const FVector2D Side = FVector2D(-Way.Y, Way.X) * (GridLine * 0.5);
					Bars.Add(DreamCityGeometry::RingPolygon({ From - Way * GridLine - Side, To + Way * GridLine - Side, To + Way * GridLine + Side, From - Way * GridLine + Side }));
				}
				Bars = DreamCityGeometry::Union(Bars);
			}
			break;
		default:
			Bars = BarsAcross(Hatch.Outline, Along, HatchBar, HatchStep);
			break;
		}
		for (const FPolygon& Piece : DreamCityGeometry::Intersection(Bars, Inside))
		{
			AddTriangulated(Paint, Piece, HeightAt);
		}
	}

	/**
	 * A way down between a park's terraces (DreamCity::Parks): a flight's treads and risers, or a ramp's slope and its upper
	 * end, into Paving; their sides, from a little below the lower terrace, into Sides.
	 */
	void AddParkWay(FDreamCitySurfaceMesh& Paving, FDreamCitySurfaceMesh& Sides, const FDreamCityParkWay& Way)
	{
		const FVector2D Down = Way.Down.GetSafeNormal();
		const FVector2D Side(-Down.Y, Down.X);
		const FVector2D Origin(Way.Top);
		const double Upper = Way.Top.Z;
		const double Lower = Upper - Way.Drop;
		const double Floor = Lower - 5.0;
		const double Half = Way.Width * 0.5;
		const FVector Forward(Down, 0.0);
		const FVector Right(Side, 0.0);
		const auto At = [&Origin, &Down, &Side](const double Along, const double Across, const double Z)
		{
			return FVector(Origin + Down * Along + Side * Across, Z);
		};
		if (Way.Length <= 0.0 || Way.Drop <= 0.0)
		{
			return;
		}
		if (Way.bRamp)
		{
			const double Fall = Way.Drop / Way.Length;
			Paving.AddPolygon({ At(0.0, -Half, Upper), At(0.0, Half, Upper), At(Way.Length, Half, Lower), At(Way.Length, -Half, Lower) }, FVector(Down * Fall, 1.0).GetSafeNormal());
			for (const double Hand : { -1.0, 1.0 })
			{
				Sides.AddPolygon({ At(0.0, Hand * Half, Floor), At(Way.Length, Hand * Half, Floor), At(Way.Length, Hand * Half, Lower), At(0.0, Hand * Half, Upper) }, Right * Hand);
			}
			Sides.AddPolygon({ At(0.0, -Half, Floor), At(0.0, Half, Floor), At(0.0, Half, Upper), At(0.0, -Half, Upper) }, -Forward);
			return;
		}
		const int32 Treads = FMath::Max(Way.Risers - 1, 1);
		const double Deep = Way.Length / Treads;
		const double Rise = Way.Drop / FMath::Max(Way.Risers, 1);
		for (int32 Step = 0; Step < Treads; ++Step)
		{
			const double From = Step * Deep;
			const double To = (Step + 1) * Deep;
			const double Z = Upper - (Step + 1) * Rise;
			Paving.AddPolygon({ At(From, -Half, Z), At(From, Half, Z), At(To, Half, Z), At(To, -Half, Z) }, FVector::UpVector);
			Paving.AddPolygon({ At(From, -Half, Z), At(From, Half, Z), At(From, Half, Z + Rise), At(From, -Half, Z + Rise) }, Forward);
			for (const double Hand : { -1.0, 1.0 })
			{
				Sides.AddPolygon({ At(From, Hand * Half, Floor), At(To, Hand * Half, Floor), At(To, Hand * Half, Z), At(From, Hand * Half, Z) }, Right * Hand);
			}
		}
		// The last riser, from the lower terrace up to the last tread.
		Paving.AddPolygon({ At(Way.Length, -Half, Lower), At(Way.Length, Half, Lower), At(Way.Length, Half, Lower + Rise), At(Way.Length, -Half, Lower + Rise) }, Forward);
	}

	/** A junction as the bake reads it -- its face, its kerbs and the street lines behind them, the height of its node, how
	 *  high its sidewalks stand and the cuts its roads make in it -- boiled down to 64 bits. Not the cuts' bookkeeping, which
	 *  the bake does not read. */
	uint64 JunctionFingerprint(const FDreamCityJunction& Junction, const double Z, const double Lift, TConstArrayView<FVector> Cuts, TConstArrayView<FPolygon> Clips)
	{
		FXxHash64Builder Hash;
		const auto Count = [&Hash](const int32 Num)
		{
			Hash.Update(&Num, sizeof(Num));
		};
		const auto Ring = [&Hash, &Count](TConstArrayView<FVector2D> Points)
		{
			Count(Points.Num());
			Hash.Update(Points.GetData(), Points.Num() * sizeof(FVector2D));
		};
		Ring(Junction.Polygon);
		for (const TArray<FVector2D>& Taper : Junction.Tapers)
		{
			Ring(Taper);
		}
		for (const TArray<double>& Heights : Junction.TaperHeights)
		{
			Count(Heights.Num());
			Hash.Update(Heights.GetData(), Heights.Num() * sizeof(double));
		}
		Hash.Update(&Junction.Tilt, sizeof(Junction.Tilt));
		for (const TArray<TArray<FVector2D>>* Rings : { &Junction.Kerbs, &Junction.StreetLines })
		{
			Count(Rings->Num());
			for (const TArray<FVector2D>& Each : *Rings)
			{
				Ring(Each);
			}
		}
		Hash.Update(&Z, sizeof(Z));
		Hash.Update(&Lift, sizeof(Lift));
		Count(Cuts.Num());
		Hash.Update(Cuts.GetData(), Cuts.Num() * sizeof(FVector));
		Count(Clips.Num());
		for (const FPolygon& Clip : Clips)
		{
			Ring(Clip.GetOuter().GetVertices());
		}
		return Hash.Finalize().Hash;
	}

	/** A fingerprint of what drawing a block's land on flat ground reads: its areas, the roads' surfaces cut out of it, its
	 *  height and the kerb it stands above them, and the cuttings open to the sky where any reaches it. */
	uint64 LandFingerprint(const FDreamCityBlock& Block, TConstArrayView<FPolygon> Roads, const double Z, const double Kerb, TConstArrayView<FPolygon> Cuttings,
		const FBox2D& CuttingBounds)
	{
		FXxHash64Builder Hash;
		const auto Count = [&Hash](const int32 Num)
		{
			Hash.Update(&Num, sizeof(Num));
		};
		const auto Ring = [&Hash, &Count](TConstArrayView<FVector2D> Points)
		{
			Count(Points.Num());
			Hash.Update(Points.GetData(), Points.Num() * sizeof(FVector2D));
		};
		const auto Shape = [&Ring, &Count](const FPolygon& Polygon)
		{
			Ring(Polygon.GetOuter().GetVertices());
			Count(Polygon.GetHoles().Num());
			for (const UE::Geometry::FPolygon2d& Hole : Polygon.GetHoles())
			{
				Ring(Hole.GetVertices());
			}
		};
		FBox2D Bounds(ForceInit);
		Count(Block.Shape.Num());
		for (const FDreamCityArea& Area : Block.Shape)
		{
			Ring(Area.Outer.Points);
			Count(Area.Holes.Num());
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				Ring(Hole.Points);
			}
			for (const FVector2D& Point : Area.Outer.Points)
			{
				Bounds += Point;
			}
		}
		Count(Roads.Num());
		for (const FPolygon& Road : Roads)
		{
			Shape(Road);
		}
		Hash.Update(&Z, sizeof(Z));
		Hash.Update(&Kerb, sizeof(Kerb));
		// A piece of the land lies within the block's bounds: none is cut where they are clear of the cuttings, and where they
		// are not, a piece is cut by every cutting at once.
		const bool bCut = !Cuttings.IsEmpty() && CuttingBounds.Intersect(Bounds);
		Count(bCut ? Cuttings.Num() : 0);
		for (int32 Index = 0; bCut && Index < Cuttings.Num(); ++Index)
		{
			Shape(Cuttings[Index]);
		}
		return Hash.Finalize().Hash;
	}

	/** How far below the carriageway a kerb's face reaches, so it meets the road wherever the road is drawn a little lower. */
	constexpr double KerbFoot = 5.0;

	/** A kerb stone's top: how wide, back from its face, and how far it stands proud of the paving behind it, cm. */
	constexpr double KerbTop = 15.0;
	constexpr double KerbProud = 1.0;

	/** How far to either side of a junction's kerb, cm, to tell its face from what lies beyond. */
	constexpr double CornerProbe = 20.0;

	/** How much ground, cm^2, a sidewalk round a junction's corner covers at the least; a corner with less has none. */
	constexpr double CornerLeast = 5000.0;

	/**
	 * A kerb along a line on the carriageway's edge: its face, from KerbFoot below the line up to Height above it and a
	 * little proud, facing the carriageway -- on the right of the line's way (+Y of a line along +X) where Toward is +1, on
	 * its left where it is -1 -- and the stone's top behind it, KerbTop wide.
	 */
	void AddKerbFace(FDreamCitySurfaceMesh& Mesh, const TConstArrayView<FVector> Line, const double Height, const double Toward)
	{
		if (Height <= 0.0 || Line.Num() < 2)
		{
			return;
		}
		const FVector Foot(0.0, 0.0, -KerbFoot);
		const FVector Top(0.0, 0.0, Height + KerbProud);
		// Back from the face at each point, along the bisector of the pieces either side of it.
		TArray<FVector> Back;
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			const FVector2D Way = FVector2D(Line[FMath::Min(Index + 1, Line.Num() - 1)] - Line[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Back.Add(FVector(Way.Y, -Way.X, 0.0) * (Toward * KerbTop));
		}
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector& A = Line[Index];
			const FVector& B = Line[Index + 1];
			const FVector2D Along = FVector2D(B - A).GetSafeNormal();
			if (Along.IsNearlyZero())
			{
				continue;
			}
			Mesh.AddPolygon({ A + Foot, B + Foot, B + Top, A + Top }, FVector(-Along.Y, Along.X, 0.0) * Toward);
			Mesh.AddPolygon({ A + Top, B + Top, B + Top + Back[Index + 1], A + Top + Back[Index] }, FVector::UpVector);
		}
	}

	/** How high over the carriageway a dropped kerb's foot stands, where a driveway meets the road, cm. */
	constexpr double DroppedKerb = 1.0;

	/** How much past each side of a driveway its sidewalk is lowered, cm: the flares a car's wheels roll down. */
	constexpr double DriveFlare = 50.0;

	/** How much past each side of a crossing its sidewalk is lowered where the crossing meets it, cm: the flares of the ramp
	 *  people on foot step down to the carriageway by. */
	constexpr double CrossingFlare = 50.0;

	/** How far in from its kerb a crossing's ramp reaches, cm, and at most what share of the way to the street line on a narrow
	 *  sidewalk: the rest of the sidewalk, where people walk along it, stays at its height. */
	constexpr double CrossingRamp = 120.0;
	constexpr double CrossingRampShare = 0.4;

	/** How high over its lot a way out's paving stands where it leaves the building, cm. */
	constexpr double WayLift = 2.0;

	/** The height of the polyline nearest a point in plan, where it is nearest. */
	double HeightOn(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double Height = Line.IsEmpty() ? 0.0 : Line[0].Z;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D AB = FVector2D(Line[Index + 1]) - A;
			const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::DistSquared(Point, A + AB * T);
			if (Distance < Best)
			{
				Best = Distance;
				Height = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
			}
		}
		return Height;
	}

	/** How far a point lies from a polyline in plan. */
	double DistanceOff(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D AB = FVector2D(Line[Index + 1]) - A;
			const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
		}
		return Best;
	}

	/** Whether a point lies in a ring in plan. */
	bool InRing(const TConstArrayView<FVector2D> Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& P = Ring[Index];
			const FVector2D& Q = Ring[Previous];
			if ((P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** The pieces of a polyline outside every ring: cut where it crosses one, its heights carried along. */
	TArray<TArray<FVector>> OutsideOf(const TConstArrayView<FVector> Line, const TConstArrayView<TArray<FVector2D>> Rings)
	{
		TArray<TArray<FVector>> Pieces;
		TArray<FVector> Current;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector& A = Line[Index];
			const FVector& B = Line[Index + 1];
			// Where along it it crosses a ring's edge, then each stretch between kept or left by its middle.
			TArray<double> Cuts = { 0.0, 1.0 };
			for (const TArray<FVector2D>& Ring : Rings)
			{
				for (int32 Edge = 0, Previous = Ring.Num() - 1; Edge < Ring.Num(); Previous = Edge++)
				{
					const FVector2D R = FVector2D(B - A);
					const FVector2D S = Ring[Edge] - Ring[Previous];
					const double Denominator = R ^ S;
					if (FMath::Abs(Denominator) < UE_SMALL_NUMBER)
					{
						continue;
					}
					const double T = ((Ring[Previous] - FVector2D(A)) ^ S) / Denominator;
					const double U = ((Ring[Previous] - FVector2D(A)) ^ R) / Denominator;
					if (T > 0.0 && T < 1.0 && U >= 0.0 && U <= 1.0)
					{
						Cuts.Add(T);
					}
				}
			}
			Cuts.Sort();
			for (int32 Cut = 0; Cut + 1 < Cuts.Num(); ++Cut)
			{
				if (Cuts[Cut + 1] - Cuts[Cut] < UE_KINDA_SMALL_NUMBER)
				{
					continue;
				}
				const FVector2D Middle = FVector2D(FMath::Lerp(A, B, (Cuts[Cut] + Cuts[Cut + 1]) * 0.5));
				const bool bInside = Rings.ContainsByPredicate([&Middle](const TArray<FVector2D>& Ring) { return InRing(Ring, Middle); });
				if (bInside)
				{
					if (Current.Num() >= 2)
					{
						Pieces.Add(MoveTemp(Current));
					}
					Current.Reset();
					continue;
				}
				if (Current.IsEmpty())
				{
					Current.Add(FMath::Lerp(A, B, Cuts[Cut]));
				}
				Current.Add(FMath::Lerp(A, B, Cuts[Cut + 1]));
			}
		}
		if (Current.Num() >= 2)
		{
			Pieces.Add(MoveTemp(Current));
		}
		return Pieces;
	}

	/** Where a driveway drops a sidewalk, across the road from its street line to its kerb: at each of four places along the
	 *  road -- the far end of one flare, the driveway's two sides, the far end of the other -- the point on the street line
	 *  and the point on the kerb. */
	struct FDrop
	{
		FVector2D Outer[4];
		FVector2D Inner[4];
		FVector Axis = FVector::ZeroVector;

		/** Its plan, counter-clockwise: what the sidewalk loses to it. */
		TArray<FVector2D> Ring() const
		{
			TArray<FVector2D> Out = { Outer[0], Outer[3], Inner[3], Inner[0] };
			if (DreamCityGeometry::SignedArea(Out) < 0)
			{
				Algo::Reverse(Out);
			}
			return Out;
		}
	};

	FVector2D NearestOn2D(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		FVector2D Best = Point;
		double BestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D AB = FVector2D(Line[Index + 1]) - A;
			const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::DistSquared(Point, A + AB * T);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = A + AB * T;
			}
		}
		return Best;
	}

	FDrop DropOf(const FDreamCityConnection& Connection, const TConstArrayView<FVector> Kerb, const TConstArrayView<FVector> Line)
	{
		FDrop Drop;
		const FVector2D Axis = FVector2D(Connection.To - Connection.StreetLine).GetSafeNormal();
		const FVector2D Along(-Axis.Y, Axis.X);
		const double Half = Connection.Width * 0.5;
		const double Offsets[4] = { -Half - DriveFlare, -Half, Half, Half + DriveFlare };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Drop.Outer[Index] = NearestOn2D(Line, FVector2D(Connection.StreetLine) + Along * Offsets[Index]);
			Drop.Inner[Index] = NearestOn2D(Kerb, FVector2D(Connection.To) + Along * Offsets[Index]);
		}
		Drop.Axis = FVector(Axis, 0.0);
		return Drop;
	}

	/** How far along a polyline its point nearest Point is, in plan, cm; and the point that far along it. */
	double ArcOf(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double At = 0.0;
		double Run = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D AB = FVector2D(Line[Index + 1]) - A;
			const double Length = AB.Size();
			const double T = Length > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / (Length * Length), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::DistSquared(Point, A + AB * T);
			if (Distance < Best)
			{
				Best = Distance;
				At = Run + Length * T;
			}
			Run += Length;
		}
		return At;
	}

	FVector2D AtArc(const TConstArrayView<FVector> Line, double Along)
	{
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D B(Line[Index + 1]);
			const double Length = FVector2D::Distance(A, B);
			if (Along <= Length || Index + 2 == Line.Num())
			{
				return Length > UE_SMALL_NUMBER ? A + (B - A) * FMath::Clamp(Along / Length, 0.0, 1.0) : A;
			}
			Along -= Length;
		}
		return Line.IsEmpty() ? FVector2D::ZeroVector : FVector2D(Line[0]);
	}

	/** Where a crossing drops a sidewalk: the crossing's end on its kerb, From to To along it, dropped to the carriageway, and
	 *  a flare either side, a short ramp up from it into the sidewalk, CrossingRamp deep or CrossingRampShare of the way to the
	 *  street line -- all of it a flare off the kerb's ends, so the sidewalk meets a junction's corner at its height where it
	 *  is cut; none where too little of it is left. */
	TOptional<FDrop> DropAcross(const FVector2D& From, const FVector2D& To, const TConstArrayView<FVector> Kerb, const TConstArrayView<FVector> Line)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Kerb.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Kerb[Index]), FVector2D(Kerb[Index + 1]));
		}
		double Low = ArcOf(Kerb, From);
		double High = ArcOf(Kerb, To);
		if (Low > High)
		{
			Swap(Low, High);
		}
		Low = FMath::Max(Low, CrossingFlare);
		High = FMath::Min(High, Length - CrossingFlare);
		if (High - Low < CrossingFlare)
		{
			return {};
		}
		FDrop Drop;
		const double Arcs[4] = { Low - CrossingFlare, Low, High, High + CrossingFlare };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Drop.Inner[Index] = AtArc(Kerb, Arcs[Index]);
			const FVector2D Street = NearestOn2D(Line, Drop.Inner[Index]);
			const double Across = FVector2D::Distance(Drop.Inner[Index], Street);
			Drop.Outer[Index] = Drop.Inner[Index] + (Street - Drop.Inner[Index]).GetSafeNormal() * FMath::Min(CrossingRamp, Across * CrossingRampShare);
		}
		Drop.Axis = FVector(((Drop.Inner[1] + Drop.Inner[2]) - (Drop.Outer[1] + Drop.Outer[2])).GetSafeNormal(), 0.0);
		return Drop;
	}

	/**
	 * A sidewalk crossed by driveways: across each, from its street line down to a kerb dropped to the carriageway, the full
	 * width of the driveway, and up again over a flare either side; the rest as AddStrip lays it. Kerb is the strip's edge
	 * along the carriageway, Line its street line. The kerb's face along each flare goes with it, into Kerbs.
	 */
	void AddDroppedStrip(FDreamCitySurfaceMesh& Mesh, FDreamCitySurfaceMesh& Kerbs, const FDreamCityRoadStrip& Strip, const float Lift, const TConstArrayView<FVector> Kerb,
		const TConstArrayView<FVector> Line, const TConstArrayView<FDrop> Drops)
	{
		if (Strip.Left.Num() < 2 || Strip.Right.Num() < 2)
		{
			return;
		}
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		if (DreamCityGeometry::SignedArea(Ring) < 0)
		{
			Algo::Reverse(Ring);
		}
		TArray<FPolygon> Holes;
		for (const FDrop& Drop : Drops)
		{
			Holes.Add(DreamCityGeometry::RingPolygon(Drop.Ring()));
		}
		for (const FPolygon& Piece : DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Ring) }, Holes))
		{
			AddTriangulated(Mesh, Piece, [&Kerb, Lift](const FVector2D& Point) { return HeightOn(Kerb, Point) + Lift; });
		}
		for (const FDrop& Drop : Drops)
		{
			// Its top -- a driveway's street line, a crossing's ramp's -- stays at the sidewalk's height; the kerb drops between its
			// sides and rises over the flares.
			FVector Outer[4];
			FVector Inner[4];
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Outer[Index] = FVector(Drop.Outer[Index], HeightOn(Kerb, Drop.Outer[Index]) + Lift);
				Inner[Index] = FVector(Drop.Inner[Index], HeightOn(Kerb, Drop.Inner[Index]) + (Index == 1 || Index == 2 ? DroppedKerb : static_cast<double>(Lift)));
			}
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Mesh.AddPolygon({ Outer[Index], Outer[Index + 1], Inner[Index + 1], Inner[Index] }, FVector::UpVector);
			}
			// The kerb's face down each flare, from the sidewalk's edge to below the road, facing it.
			for (const TPair<int32, int32>& Flare : { TPair<int32, int32>(0, 1), TPair<int32, int32>(3, 2) })
			{
				const FVector& High = Inner[Flare.Key];
				const FVector& Low = Inner[Flare.Value];
				const double FootZ = FMath::Min(HeightOn(Kerb, FVector2D(High)), HeightOn(Kerb, FVector2D(Low))) - KerbFoot;
				Kerbs.AddPolygon({ FVector(FVector2D(High), FootZ), FVector(FVector2D(Low), FootZ), Low, High }, Drop.Axis);
			}
		}
	}

	/** A way out's paving on its lot: from where it leaves the building, at the building's foot, up or down to the street
	 *  line's sidewalk. */
	void AddWayOut(FDreamCitySurfaceMesh& Mesh, const FDreamCityConnection& Connection, const float Lift)
	{
		const FVector From = Connection.From + FVector(0.0, 0.0, WayLift);
		const FVector To = Connection.StreetLine + FVector(0.0, 0.0, Lift);
		if (FVector2D::Distance(FVector2D(From), FVector2D(To)) < DreamCity::Connections::LeastLength)
		{
			return;
		}
		const TArray<FVector2D> Plan = DreamCity::Connections::Strip(From, To, Connection.Width);
		// Its first two corners at the building, its last two at the street line.
		Mesh.AddPolygon({ FVector(Plan[0], From.Z), FVector(Plan[1], To.Z), FVector(Plan[2], To.Z), FVector(Plan[3], From.Z) }, FVector::UpVector);
	}

	int32 SurfaceFor(TArray<FDreamCitySurfaceMesh>& Surfaces, const EDreamCitySurfaceKind Kind)
	{
		for (int32 Index = 0; Index < Surfaces.Num(); ++Index)
		{
			if (Surfaces[Index].Kind == Kind && Surfaces[Index].Material.IsEmpty())
			{
				return Index;
			}
		}
		FDreamCitySurfaceMesh& Surface = Surfaces.AddDefaulted_GetRef();
		Surface.Kind = Kind;
		return Surfaces.Num() - 1;
	}
}

void FDreamCitySurfaceMesh::AddPolygon(const TConstArrayView<FVector> Points, const FVector& Normal, const FVector& UAxis, const FVector& VAxis, const FVector& UVOrigin,
	const FVector2D& UVOffset)
{
	using namespace DreamCityDataPrivate;
	if (Points.Num() < 3)
	{
		return;
	}
	// Into the polygon's plane, triangulated there; texture coordinates are the plane's, in cm, or run along the axes
	// given.
	FVector AxisU;
	FVector AxisV;
	Normal.GetSafeNormal().FindBestAxisVectors(AxisU, AxisV);
	TArray<UE::Geometry::TVector2<double>> Flat;
	for (const FVector& Point : Points)
	{
		Flat.Emplace(FVector::DotProduct(Point, AxisU), FVector::DotProduct(Point, AxisV));
	}
	const bool bAxes = !UAxis.IsNearlyZero() && !VAxis.IsNearlyZero();
	TArray<UE::Geometry::FIndex3i> Triangles;
	PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
	// A face standing up -- a wall, a riser, a step's side -- is textured as it stands: across, left to right as one faces
	// it, and down, so what is drawn on it runs level and upright, as on a wall given its axes.
	const FVector Facing = Normal.GetSafeNormal();
	const bool bStanding = !bAxes && FMath::Abs(Facing.Z) < 0.7;
	const FVector Across = bStanding ? FVector::CrossProduct(FVector(Facing.X, Facing.Y, 0.0), FVector::UpVector).GetSafeNormal() : FVector::ZeroVector;
	const int32 First = Positions.Num();
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector2D UV = bAxes ? FVector2D(FVector::DotProduct(Points[Index] - UVOrigin, UAxis), FVector::DotProduct(Points[Index] - UVOrigin, VAxis)) + UVOffset
			: bStanding ? FVector2D(FVector::DotProduct(Points[Index], Across), -Points[Index].Z)
			: FVector2D(Flat[Index].X, Flat[Index].Y);
		AddVertex(*this, Points[Index], UV);
	}
	for (const UE::Geometry::FIndex3i& Triangle : Triangles)
	{
		AddTriangle(*this, First + Triangle.A, First + Triangle.B, First + Triangle.C, Normal);
	}
}

FDreamCitySurfaceLayout FDreamCitySurfaceMesh::Layout() const
{
	FDreamCitySurfaceLayout Layout;
	Layout.bNormals = !Normals.IsEmpty();
	Layout.bTangents = !Tangents.IsEmpty();
	Layout.bColors = !Colors.IsEmpty();
	Layout.ExtraUVs = ExtraUVs.IsEmpty() ? 0 : ExtraUVChannels;
	return Layout;
}

void FDreamCitySurfaceMesh::AddMeshTriangles(const FDreamCitySurfaceLayout& InLayout, const TConstArrayView<FDreamCityMeshCorner> Corners)
{
	ExtraUVChannels = InLayout.ExtraUVs;
	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		const int32 First = Positions.Num();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const FDreamCityMeshCorner& Each = Corners[Index + Corner];
			Positions.Add(FVector3f(Each.Position));
			UVs.Add(FVector2f(Each.Carried[0], Each.Carried[1]));
			if (InLayout.bNormals)
			{
				Normals.Add(FVector3f(Each.Normal));
			}
			if (InLayout.bTangents)
			{
				Tangents.Add(FVector4f(FVector3f(Each.Tangent), static_cast<float>(Each.BinormalSign)));
			}
			if (InLayout.bColors)
			{
				const float* Color = Each.Carried + InLayout.ColorAt();
				Colors.Add(FLinearColor(Color[0], Color[1], Color[2], Color[3]).ToFColor(true));
			}
			for (int32 Channel = 0; Channel < InLayout.ExtraUVs; ++Channel)
			{
				const float* UV = Each.Carried + InLayout.ExtraUVAt(Channel);
				ExtraUVs.Add(FVector2f(UV[0], UV[1]));
			}
		}
		Indices.Append({ First, First + 1, First + 2 });
	}
}

void FDreamCitySurfaceMesh::AddTriangles(const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> CornerUVs)
{
	using namespace DreamCityDataPrivate;
	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		const int32 First = Positions.Num();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			AddVertex(*this, Corners[Index + Corner], CornerUVs.IsValidIndex(Index + Corner) ? CornerUVs[Index + Corner] : FVector2D::ZeroVector);
		}
		Indices.Append({ First, First + 1, First + 2 });
	}
}

void FDreamCitySurfaceMesh::AddWeldedTriangles(const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> CornerUVs)
{
	using namespace DreamCityDataPrivate;
	// A corner is one vertex with every other at the same place, as kept, with the same texture coordinate.
	TMap<TPair<FVector3f, FVector2f>, int32> Welded;
	Welded.Reserve(Corners.Num() / 2);
	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const TPair<FVector3f, FVector2f> Key(FVector3f(Corners[Index + Corner]),
				FVector2f(CornerUVs.IsValidIndex(Index + Corner) ? CornerUVs[Index + Corner] : FVector2D::ZeroVector));
			const int32* Found = Welded.Find(Key);
			Indices.Add(Found ? *Found : Welded.Add(Key, AddVertex(*this, FVector(Key.Key), FVector2D(Key.Value))));
		}
	}
}

void FDreamCitySurfaceMesh::Append(const FDreamCitySurfaceMesh& Part)
{
	const int32 First = Positions.Num();
	// A per-vertex array the mesh gains -- normals, tangents, more texture coordinates, colours -- is appended here beside
	// these two, and kept by whoever keeps a part of a mesh (FDreamCityBuildingTarget::Append, the bake cache). A part
	// keeps what the mesh does: a target gathers triangles of one layout into a surface.
	Positions.Append(Part.Positions);
	UVs.Append(Part.UVs);
	Normals.Append(Part.Normals);
	Tangents.Append(Part.Tangents);
	Colors.Append(Part.Colors);
	ExtraUVs.Append(Part.ExtraUVs);
	ExtraUVChannels = Part.ExtraUVs.IsEmpty() ? ExtraUVChannels : Part.ExtraUVChannels;
	Indices.Reserve(Indices.Num() + Part.Indices.Num());
	for (const int32 Index : Part.Indices)
	{
		Indices.Add(First + Index);
	}
}

namespace DreamCityDataVersion
{
	enum Type : int32
	{
		/** Surfaces and instance groups as tagged properties, element by element. */
		Tagged = 0,
		/** Surfaces and instance groups in bulk. */
		Bulk = 1,
		/** What lots are grown with at run time. */
		Expansion = 2,
		/** The materials an instance group's mesh is drawn with. */
		GroupMaterials = 3,
		/** The tints of an instance group's instances. */
		GroupTints = 4,
		/** What the street profiles placed along the roads. */
		StreetPieces = 5,
		/** The normals, tangents, colours and texture coordinates a surface drawn from a mesh keeps. */
		SurfaceAttributes = 6,
		/** The road classes the roads were built with, the side traffic keeps to, and the seed root. */
		RoadSemantics = 7,
		/** The lanes, the movements through the junctions and the walkways. */
		Traffic = 8,
		/** Where cars park by the kerbs. */
		Parking = 9,
		/** The rail lines and their stations. */
		Transit = 10,
		/** The places people and vehicles go to, and what lots are for. */
		Points = 11,
		/** Which road classes are freeways, and their speed limits. */
		Access = 12,
		/** What the sunken roads run between: their walls, roofs and portals, and the ground open over them. */
		Tunnels = 13,
		/** Ground of a city's own fitted to its streets, its lots on terraces, and the walls between them. */
		Terraces = 14,
		/** The lamps along a tunnel's roof. */
		Lamps = 15,
		/** What the city is to what grows and lies round it. */
		Environment = 16,
		/** What corner profiles placed round the junctions, their points each with its junction. */
		Corners = 17,
		/** The overhead wires the street profiles hang. */
		Wires = 18,
		/** Sidewalks a kerb above their roads, and the kerbs' faces. */
		Kerbs = 19,
		/** The bridges between buildings across their streets, and their glass. */
		Skybridges = 20,
		/** The roads' titles, and the lettering the bake writes with them on the name plates. */
		Lettering = 21,
		/** How the classes' roads come into junctions, the junctions the .dct runs, and the words before stop lines. */
		JunctionControls = 22,
		/** The rail lines on the ground, and where they cross the roads on the ground. */
		LevelCrossings = 23,
		/** Where the underground lines come up: their portals, cuttings and walls on the ground. */
		Portals = 24,
		/** The stairs of the raised stations, and their platforms walked along. */
		StationStairs = 25,
		/** The lanes for buses alone, their paint and their words. */
		BusLanes = 26,
		/** The bus and tram lines: their stops, and the ways between them. */
		Lines = 27,
		/** The places people wait at the stops, and what the stops' profile stands there. */
		Stops = 28,
		/** Beside what grows the lots, how its structs were laid out, for a build whose structs differ to read it by. */
		ExpansionSchema = 29,
		/** The lots' pieces the bake bent or cut, as triangles, for growing the lots again. */
		MadePieces = 30,
		/** What it read of its level, as one number, to tell when it falls behind its level. */
		LevelRead = 31,
		/** The ways from the lots' garages and doors to the streets they face. */
		WaysOut = 32,
		/** What its fills laid, for keeping its small roads. */
		Fills = 33,
		/** Its dressing settled among itself, as its table says: what stands where it was laid, where it was moved to, what was
		 *  left out. */
		Settled = 35,
		/** The ground round its buildings: each lot's yards and ways out, and its blocks' courtyards and spare land. */
		Yards = 36,
		/** The fields its lots' grammars read, kept on each lot; the grime of an instance group's instances, and whether they
		 *  are decals. */
		Wear = 37,
		/** How many doors open onto each side of each street, and what each way out's door opens into; the light of an instance
		 *  group's windows. */
		Night = 39,
		/** When an instance group's pieces are drawn: by day, by night or always. */
		Life = 40,
		/** The adverts tables its faces' pictures are of, and the picture each ad's face shows. */
		Ads = 41,
		/** Its signs' and its ads' words drawn once each in an atlas, and the cell each is drawn in; its quads read them there. */
		Words = 42,
		/** Its signs' and its ads' words along a line as the engine shaped them: kerned, a ligature's characters one glyph. */
		Shaped = 43,
		/** Its carriageways' second texture coordinates: how far each point is from the kerbs either side (DreamCity::KerbUV). */
		Gutters = 44,
		/** Where its trees stand, their kinds and their crowns, for their leaves to fall from (DreamCity::PointTags::Tree); and
		 *  the ground's leaves' maps. */
		Trees = 45,
		/** How each of its lights shines, as its point("light") said: down in its cone or all round, how far, how bright and from
		 *  how big a source (FDreamCityPoint::Light). Nothing is lacking before it: a light that said nothing shines as the night's
		 *  street lights, as every light did. */
		LampLights = 46,
		/** Words in a font file of the project's or the plugin's, laid from their cells alone: each cell's advance, an ad's
		 *  texts, the face and ink of a district's signs, a brand's face's file, the boldness of the city's materials of words.
		 *  Nothing is lacking before it: a city made before it named no font file, SignFont, SignInk or text, and writes as it did. */
		FileLettering = 47,
		/** How its pieces are used (UDreamCityData::Interaction, Kits.md, Interaction): every piece whose slot says points,
		 *  a react, carry or door block, and every point a grammar marked for someone to use, each where the bake laid it; and
		 *  each cell's own of them. A city made before has none, whatever its kits say. */
		Interaction = 48,
		/** Its streets, named and numbered, and its doors' addresses (UDreamCityData::Streets, Addresses; City.md, Addresses). */
		Addresses = 49,
		/** Its lots as they are cut now (Layout.md, Lots): a hairline given to a lot beside it, a scrap shared among the lots round
		 *  it, the cuts between lots turned onto the corners they land beside and off landing sharp, a block of lanes keeping from
		 *  a corner as its junction will be once merged; the gaps left between lots marked, dressed as gaps and walled by the
		 *  buildings beside them. */
		TownLots = 50,
		/** Its streets' names on their plates and ways out, its stops and stations called as its names tables say
		 *  (City.md, Streets and names; FDreamCityStation::Title). */
		Signs = 51,
		/** How an instance group's pieces collide where their slots say (FDreamCityInstanceGroup::Collision, Kits.md, How a piece
		 *  collides). A city made before gathered its pieces whatever its kits say, as where they stand says they collide. */
		MergedCollision = 52,
		/** Its streets' names' words as a localization translates them (FDreamCityNamedStreet::TextSpace; City.md,
		 *  Localization): what DreamCity::Address::StreetName writes in the game's language. The number is a placeholder until
		 *  the asset's versions are ordered as the branches merge. */
		StreetText = 53,
		/** Its door plates written from an atlas of their characters of its own (FDreamCityExpansion::PlateGlyphs,
		 *  UDreamCityData::PlateAtlas; Grammar.md, Door plates). The number is a placeholder until the asset's versions are
		 *  ordered as the branches merge. */
		Plates = 54,
		/** Raised signs: how near an instance group's pieces are drawn (FDreamCityInstanceGroup::CullDistance), and the city's
		 *  raised words (FDreamCityExpansion::RaisedWords; City.md, Raised signs). The number is a placeholder until the asset's
		 *  versions are ordered as the branches merge. */
		Raised = 55,
		/** Its shops' rooms (UDreamCityData::Rooms; City.md, Rooms). The number is a placeholder until the asset's versions are
		 *  ordered as the branches merge. */
		Rooms = 56,
		/** Its shops' rooms' walls, which of them are the shops' fronts, and the holes in them -- glass, doors, staff doors -- and
		 *  the room grammar each is furnished with (FDreamCityRoom::Walls, Holes, Grammar; City.md, Rooms). The number is a
		 *  placeholder until the asset's versions are ordered as the branches merge. */
		RoomFronts = 57,
		/** Its life and its shops: their hours, its people's routines, how full its parking is by the hour (UDreamCityData::Life,
		 *  Shops; Life.md). The number is a placeholder until the asset's versions are ordered as the branches merge. */
		Shops = 58,
		/** Its buildings' masses as its far view draws them (UDreamCityData::FarMasses; Far.md). The number is a placeholder
		 *  until the asset's versions are ordered as the branches merge. */
		FarMasses = 59,
		/** Its shops' rooms kept small: their holes' places in 2 mm steps as 16-bit numbers, their outlines and staff doors as
		 *  floats (FDreamCityRoom, FDreamCityRoomHole; City.md, Rooms). Rooms kept before are let go of as they are read. The
		 *  number is a placeholder until the asset's versions are ordered as the branches merge. */
		RoomsPacked = 60,
		/** Its ground as its far view draws it (UDreamCityData::FarGround; Far.md). The number is a placeholder until the asset's
		 *  versions are ordered as the branches merge. */
		FarGround = 61,
		/** Its homes' windows lit household by household, and its shops' fronts and signs' raised letters by their shops' hours
		 *  (FDreamCityGrammarInstance::Light, FDreamCityExpansion::HoursLots; Life.md, Windows and signs). The number is a
		 *  placeholder until the asset's versions are ordered as the branches merge. */
		Schedules = 62,
		/** Its buildings' facades as its far view draws them, their windows' cells and cards (FDreamCityFarFacade,
		 *  UDreamCityData::FarCards; Far.md). The number is a placeholder until the asset's versions are ordered as the branches
		 *  merge. */
		FarFacades = 63,
		/** Its named anchors, its regions and their blockades (UDreamCityData::Anchors, Regions, Blockades; City.md, Anchors and
		 *  Regions). The number is a placeholder until the asset's versions are ordered as the branches merge. */
		Anchors = 64,
		/** What an instance group shows in some rounds alone (FDreamCityInstanceGroup::Rounds; Runtime.md, Rounds). The number is a
		 *  placeholder until the asset's versions are ordered as the branches merge. */
		Rounds = 65,
		/** The yellow line along the kerbs of its road classes' roads (FDreamCityBakedRoadClass::NoParking; Roads.md, The paint),
		 *  which its traffic pulls over by only as it says. A city made before has none, and is pulled over by anywhere, as
		 *  before. The number is a placeholder until the asset's versions are ordered as the branches merge. */
		NoParking = 66,
		/** The round its ground of no region opens in (UDreamCityData::NoneOpens; City.md, Regions). The number is a placeholder
		 *  until the asset's versions are ordered as the branches merge. */
		NoneOpens = 67,

		Latest = NoneOpens,
	};

	const FGuid Guid(0x6D3C1A52, 0x4F0B4E8A, 0x9A6E21C7, 0x3B5D9F04);
	const FCustomVersionRegistration Registration(Guid, Latest, TEXT("DreamCityData"));

	/** True when Ar reads or writes in bulk; false sends an older asset to the tagged properties it was saved as. */
	bool InBulk(FArchive& Ar)
	{
		Ar.UsingCustomVersion(Guid);
		return Ar.CustomVer(Guid) >= Type::Bulk;
	}

	void SerializeIds(FArchive& Ar, TArray<FDreamCityId>& Ids)
	{
		int32 Count = Ids.Num();
		Ar << Count;
		if (Ar.IsLoading())
		{
			Ids.SetNum(Count);
		}
		for (FDreamCityId& Id : Ids)
		{
			uint8 Kind = static_cast<uint8>(Id.Kind);
			Ar << Id.Value << Kind;
			Id.Kind = static_cast<EDreamCityIdKind>(Kind);
		}
	}
}

const FDreamCityStreetDoors* UDreamCityData::DoorsAlong(const FDreamCityId& Road, const bool bRight) const
{
	return DreamCity::Doors::Along(StreetDoors, Road, bRight);
}

FName UDreamCityData::DistrictName(const FDreamCityId& District) const
{
	if (!District.IsValid())
	{
		return NAME_None;
	}
	const FDreamCityId Of = DreamCity::CityId(City);
	for (const FName Name : DistrictNames)
	{
		if (DreamCity::DistrictId(Of, Name) == District)
		{
			return Name;
		}
	}
	return NAME_None;
}

const TMap<FString, int32>& UDreamCityData::StreetsByName() const
{
	// Again after a bake or a read: each bumps the revision, or brings another count of streets.
	if (StreetNamesRevision != Revision || StreetNamesCount != Streets.Num())
	{
		StreetNames.Reset();
		for (int32 Index = 0; Index < Streets.Num(); ++Index)
		{
			if (!Streets[Index].Name.IsEmpty() && !StreetNames.Contains(Streets[Index].Name))
			{
				StreetNames.Add(Streets[Index].Name, Index);
			}
		}
		StreetNamesRevision = Revision;
		StreetNamesCount = Streets.Num();
	}
	return StreetNames;
}

FDreamCityEnvironmentSample UDreamCityData::SampleEnvironment(const FVector Location) const
{
	return Environment.Sample(FVector2D(Location));
}

UTexture2D* UDreamCityData::MakeEnvironmentTexture(const float Range) const
{
	if (!Environment.IsSet())
	{
		return nullptr;
	}
	UTexture2D* Texture = UTexture2D::CreateTransient(Environment.Columns, Environment.Rows, PF_B8G8R8A8);
	if (!Texture)
	{
		return nullptr;
	}
	Texture->Filter = TF_Bilinear;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	Texture->SRGB = false;
	Texture->CompressionSettings = TC_VectorDisplacementmap;
	const double Reach = FMath::Max(static_cast<double>(Range), 1.0);
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	FColor* Texels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Index = 0; Index < Environment.Columns * Environment.Rows; ++Index)
	{
		const double ToBuilt = Environment.ToBuilt[Index] * 10.0;
		const double ToEdge = Environment.ToEdge[Index] * 10.0;
		Texels[Index] = FColor(
			Environment.Occupancy[Index],
			static_cast<uint8>(FMath::RoundToInt32(255.0 * FMath::Clamp(ToBuilt / Reach, 0.0, 1.0))),
			static_cast<uint8>(FMath::RoundToInt32(255.0 * FMath::Clamp(0.5 + ToEdge / (2.0 * Reach), 0.0, 1.0))),
			Environment.Ground[Index] ? 255 : 0);
	}
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	return Texture;
}

void UDreamCityData::GetEnvironmentArea(FVector2D& Min, FVector2D& Size) const
{
	const FBox2D Area = Environment.IsSet() ? Environment.Area() : FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	Min = Area.Min;
	Size = Area.GetSize();
}

int32 UDreamCityData::MadeVersion() const
{
	// Baked since it was read, or never read: what it holds is this build's.
	return ReadRevision != INDEX_NONE && Revision == ReadRevision && MadeAt > 0 ? MadeAt : DreamCityDataVersion::Latest;
}

void UDreamCityData::NoteRead(const int32 SavedAt)
{
	ReadRevision = Revision;
	if (MadeAt <= 0)
	{
		MadeAt = SavedAt;
	}
}

bool UDreamCityData::KeepsFills() const
{
	return MadeVersion() >= DreamCityDataVersion::Fills;
}

int32 UDreamCityData::LatestVersion()
{
	return DreamCityDataVersion::Latest;
}

const TArray<FDreamCitySurfaceMesh>* UDreamCityData::FindMadePiece(const FDreamCityId& Instance) const
{
	const int32 Index = Algo::LowerBound(MadePieces, Instance, [](const FDreamCityMadePiece& Piece, const FDreamCityId& Value) { return Piece.Instance < Value; });
	return MadePieces.IsValidIndex(Index) && MadePieces[Index].Instance == Instance ? &MadePieces[Index].Surfaces : nullptr;
}

TArray<FString> UDreamCityData::LackingSince(const int32 Made) const
{
	namespace Version = DreamCityDataVersion;
	bool bTunnels = false;
	for (const FDreamCitySubEdge& Edge : Network.SubEdges)
	{
		bTunnels |= Edge.Layer < 0;
	}
	const bool bGroundRail = Transit.Lines.ContainsByPredicate([](const FDreamCityRail& Line) { return Line.Layer == 0; });
	const bool bUndergroundRail = Transit.Lines.ContainsByPredicate([](const FDreamCityRail& Line) { return Line.Layer < 0; });
	const bool bBusLines = !Traffic.Lines.IsEmpty();
	const bool bShops = Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0; });
	// A grammar that bends or tiles its pieces may have made some of triangles; one that reads the city's fields needs them
	// on its lots.
	bool bMadePieces = false;
	bool bReadsFields = false;
	// A grammar or a pack that draws a piece by day or by night alone.
	bool bShown = false;
	for (const FDreamCityGrammarIR& Grammar : Expansion.Grammars)
	{
		for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
		{
			bMadePieces |= Rule.Terminal.Fit == EDreamCityMeshFit::Deform || Rule.Terminal.Fit == EDreamCityMeshFit::Tile;
			bShown |= Rule.Terminal.Shown != EDreamCityShown::Always;
		}
		bReadsFields |= !DreamCity::Grammar::FieldsRead(Grammar).IsEmpty();
	}
	// A kit that draws trees: their leaves fall from them. One whose pieces are used, or a grammar marking points that are.
	bool bTrees = false;
	bool bUsed = false;
	for (const FDreamCityKit& Kit : Expansion.Kits)
	{
		for (const FDreamCityKitSlot& Slot : Kit.Slots)
		{
			bShown |= Slot.Members.ContainsByPredicate([](const FDreamCityKitPackMember& Member) { return Member.Shown != EDreamCityShown::Always; });
			bTrees |= Slot.Tags.Contains(DreamCity::PointTags::Tree.ToString());
			bUsed |= !Slot.Interaction.IsEmpty();
		}
	}
	for (const FDreamCityGrammarIR& Grammar : Expansion.Grammars)
	{
		for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
		{
			bUsed |= Rule.Terminal.Kind == EDreamCityTerminalKind::Point && Rule.Terminal.Tags.ContainsByPredicate([](const FName& Tag) { return DreamCity::Interaction::IsKnownKind(Tag); });
		}
	}
	struct FAdded
	{
		int32 Version;
		bool bLacking;
		const TCHAR* What;
	};
	const FAdded Added[] = {
		{ Version::Expansion, true, TEXT("what its lots are grown with at run time") },
		{ Version::GroupMaterials, true, TEXT("its pieces' materials") },
		{ Version::GroupTints, true, TEXT("its pieces' tints") },
		{ Version::StreetPieces, true, TEXT("what the street profiles placed along its roads") },
		{ Version::SurfaceAttributes, true, TEXT("its surfaces' normals and colours") },
		{ Version::RoadSemantics, true, TEXT("its roads' classes and seeds") },
		{ Version::Traffic, true, TEXT("its lanes and walkways") },
		{ Version::Points, true, TEXT("the places people and vehicles go to") },
		{ Version::Access, true, TEXT("its road classes' limits") },
		{ Version::Tunnels, bTunnels, TEXT("its sunken roads' walls and roofs") },
		{ Version::Lamps, bTunnels, TEXT("its tunnels' lamps") },
		{ Version::Environment, true, TEXT("what it is to what grows round it") },
		{ Version::Corners, true, TEXT("what the corner profiles placed round its junctions") },
		{ Version::Wires, true, TEXT("its overhead wires") },
		{ Version::Kerbs, true, TEXT("its kerbs") },
		{ Version::JunctionControls, true, TEXT("how its roads come into junctions") },
		{ Version::LevelCrossings, bGroundRail, TEXT("its level crossings") },
		{ Version::Portals, bUndergroundRail, TEXT("its underground lines' portals") },
		{ Version::Stops, bBusLines, TEXT("the places people wait at its stops") },
		{ Version::MadePieces, bMadePieces, TEXT("the pieces it bent or cut, for growing its lots again") },
		{ Version::LevelRead, !LevelPaths.IsEmpty(), TEXT("what it read of its level, for telling when it falls behind it") },
		{ Version::WaysOut, !Lots.IsEmpty(), TEXT("the ways from its garages and doors to its streets") },
		// Fills are as old as blocks: one could have laid roads in any of them.
		{ Version::Fills, !Blocks.IsEmpty(), TEXT("what its fills laid, for keeping its small roads") },
		{ Version::Settled, !StreetPieces.IsEmpty(), TEXT("its dressing settled among itself") },
		{ Version::Wear, bReadsFields, TEXT("the fields its lots' grammars read") },
		{ Version::Life, bShown, TEXT("which of its pieces it draws by day alone and which by night") },
		// Signs write words wherever there are words or brands to write.
		{ Version::Words, !Expansion.Brands.IsEmpty() || !Expansion.SignWords.IsEmpty(), TEXT("its signs' and ads' words drawn once each in an atlas") },
		{ Version::Shaped, !Expansion.Brands.IsEmpty() || !Expansion.SignWords.IsEmpty(), TEXT("its signs' and ads' words as the engine shapes them, kerned") },
		{ Version::Gutters, !Network.SubEdges.IsEmpty(), TEXT("how far its carriageways are from their kerbs, for fallen leaves to gather along them") },
		// The kits only its street profiles name are not kept with it: any city they dressed may have trees among their pieces.
		{ Version::Trees, bTrees || !StreetPieces.IsEmpty(), TEXT("where its trees stand, for their leaves to fall from") },
		// And benches, bins and lamps that are used.
		{ Version::Interaction, bUsed || !StreetPieces.IsEmpty(), TEXT("how its pieces are used: where they are sat on and used, what does what when hit, what is carried and opened") },
		// Every city with a road has streets, and every lot an address.
		{ Version::Addresses, !Network.ParentEdges.IsEmpty(), TEXT("its streets and its doors' addresses") },
		// Every city with lots may have them cut otherwise now, and gaps between them.
		{ Version::TownLots, !Lots.IsEmpty(), TEXT("its lots as they are cut now, and the gaps between them marked and walled") },
		// Every city with a road has streets a names table may name, and every station a name.
		{ Version::Signs, !Network.ParentEdges.IsEmpty() || !Transit.Stations.IsEmpty(), TEXT("its streets' names on their plates, and its stops and stations called by them") },
		// Nothing is lacking before MergedCollision: a kit that says how its pieces collide is a source changed since the bake.
		// Every city with streets names them in the game's language now, where they are translated.
		{ Version::StreetText, !Streets.IsEmpty(), TEXT("its streets' names in the game's language") },
		// Nothing is lacking before Plates: a grammar that marks a door's plate is a source changed since the bake.
		// Nor before Raised: a grammar that raises a sign's letters is too.
		// Every shop has a room now, whether or not its grammar marks one.
		{ Version::Rooms, bShops, TEXT("its shops' rooms") },
		{ Version::RoomFronts, bShops, TEXT("its shops' rooms' fronts and the holes in their walls") },
		// Every city has a life now, the library's where its .dct gives none.
		{ Version::Shops, bShops, TEXT("its shops' hours and its people's routines: they go by the library's") },
		// Every city with buildings keeps their masses now; its far view draws those baked before round their pieces.
		{ Version::FarMasses, !Lots.IsEmpty(), TEXT("its buildings' masses: its far view draws them round their pieces, without their setbacks and towers") },
		// Its rooms as they were kept before cannot be read now: none till it is baked again.
		{ Version::RoomsPacked, bShops, TEXT("its shops' rooms as they are kept now: none are shown till it is baked again") },
		// Every city with surfaces keeps its ground for its far view now.
		{ Version::FarGround, !Surfaces.IsEmpty(), TEXT("its ground as its far view draws it: none is drawn far away") },
		// Every city with lots lights its homes' windows by household now, and its shops' by their hours.
		{ Version::Schedules, !Lots.IsEmpty(), TEXT("its windows lit home by home and its shops' by their hours: they light one by one, as before") },
		// Every city with lots keeps its buildings' facades for its far view now.
		{ Version::FarFacades, !Lots.IsEmpty(), TEXT("its buildings' facades as its far view draws them: their boxes are drawn in bands, no window lit") },
		// Nothing is lacking before Anchors: a .dct that names anchors or regions is a source changed since the bake.
		// Any road class may paint a yellow line by its kerbs.
		{ Version::NoParking, !RoadClasses.IsEmpty(), TEXT("the yellow lines by its kerbs: its traffic pulls over by them as by any kerb") },
		// Every city with regions keeps the round its ground of no region opens in now.
		{ Version::NoneOpens, !Regions.IsEmpty(), TEXT("the round its ground of no region opens in: it is open from the first, as before") },
	};
	TArray<FString> Lacking;
	for (const FAdded& Each : Added)
	{
		if (Made < Each.Version && Each.bLacking)
		{
			Lacking.Add(Each.What);
		}
	}
	return Lacking;
}

const FDreamCityBakedRoadClass* UDreamCityData::FindRoadClass(const FName Name) const
{
	return RoadClasses.FindByPredicate([Name](const FDreamCityBakedRoadClass& Class) { return Class.Name == Name; });
}

namespace DreamCityExpansionPrivate
{
	/** Every property of a struct and of the structs it holds, by name and type: what binary serialization depends on. */
	void Describe(const UStruct* Struct, FString& Out, TSet<const UStruct*>& Seen)
	{
		bool bSeen = false;
		Seen.Add(Struct, &bSeen);
		Out += Struct->GetName();
		if (bSeen)
		{
			return;
		}
		Out += TEXT("{");
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			FString Extended;
			const FString Type = It->GetCPPType(&Extended);
			Out += FString::Printf(TEXT("%s:%s%s;"), *It->GetName(), *Type, *Extended);
			const FProperty* Held = *It;
			if (const FArrayProperty* Array = CastField<FArrayProperty>(Held))
			{
				Held = Array->Inner;
			}
			if (const FStructProperty* Inner = CastField<FStructProperty>(Held))
			{
				Describe(Inner->Struct, Out, Seen);
			}
		}
		Out += TEXT("}");
	}

	uint64 Layout()
	{
		static const uint64 Fingerprint = []()
		{
			FString Text;
			TSet<const UStruct*> Seen;
			Describe(FDreamCityExpansion::StaticStruct(), Text, Seen);
			const FTCHARToUTF8 Utf8(*Text, Text.Len());
			return FXxHash64::HashBuffer(Utf8.Get(), Utf8.Length()).Hash;
		}();
		return Fingerprint;
	}
}

bool FDreamCitySurfaceMesh::Serialize(FArchive& Ar)
{
	if (!DreamCityDataVersion::InBulk(Ar))
	{
		return false;
	}
	uint8 KindByte = static_cast<uint8>(Kind);
	Ar << KindByte;
	Kind = static_cast<EDreamCitySurfaceKind>(KindByte);
	Ar << Material;
	Positions.BulkSerialize(Ar);
	UVs.BulkSerialize(Ar);
	Indices.BulkSerialize(Ar);
	if (Ar.IsLoading())
	{
		Normals.Reset();
		Tangents.Reset();
		Colors.Reset();
		ExtraUVs.Reset();
		ExtraUVChannels = 0;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::SurfaceAttributes)
	{
		// Which of the attributes there are, then those: a surface of a polygon or a street keeps none and pays two bytes.
		uint8 Present = (!Normals.IsEmpty() ? 1 : 0) | (!Tangents.IsEmpty() ? 2 : 0) | (!Colors.IsEmpty() ? 4 : 0);
		uint8 Channels = static_cast<uint8>(ExtraUVs.IsEmpty() ? 0 : FMath::Clamp(ExtraUVChannels, 0, 255));
		Ar << Present << Channels;
		if (Present & 1)
		{
			Normals.BulkSerialize(Ar);
		}
		if (Present & 2)
		{
			Tangents.BulkSerialize(Ar);
		}
		if (Present & 4)
		{
			Colors.BulkSerialize(Ar);
		}
		if (Channels > 0)
		{
			ExtraUVs.BulkSerialize(Ar);
			ExtraUVChannels = Channels;
		}
	}
	return true;
}

bool FDreamCityInstanceGroup::Serialize(FArchive& Ar)
{
	if (!DreamCityDataVersion::InBulk(Ar))
	{
		return false;
	}
	Ar << Mesh;
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::GroupMaterials)
	{
		Ar << Materials;
	}
	Ar << Transforms;
	DreamCityDataVersion::SerializeIds(Ar, Instances);
	DreamCityDataVersion::SerializeIds(Ar, Lots);
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::GroupTints)
	{
		Ar << Tints;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::Wear)
	{
		Ar << Grimes;
		Ar << bDecal;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::Night)
	{
		Ar << Lights;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::Life)
	{
		Ar << Shown;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::MergedCollision)
	{
		Ar << Collision;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::Raised)
	{
		Ar << CullDistance;
	}
	if (Ar.CustomVer(DreamCityDataVersion::Guid) >= DreamCityDataVersion::Rounds)
	{
		Ar << Rounds;
	}
	return true;
}

bool FDreamCityInteractionItems::Serialize(FArchive& Ar)
{
	Ar.UsingCustomVersion(DreamCityDataVersion::Guid);
	if (Ar.IsLoading() && Ar.CustomVer(DreamCityDataVersion::Guid) < DreamCityDataVersion::Interaction)
	{
		*this = FDreamCityInteractionItems();
		return true;
	}
	DreamCityDataVersion::SerializeIds(Ar, Pieces);
	Ar << Locations << Rotations << Scales << Templates << Flags;
	DreamCityDataVersion::SerializeIds(Ar, Owners);
	Ar << FirstLinks << LinkCounts;
	DreamCityDataVersion::SerializeIds(Ar, Links);
	Ar << CellSize << Cells << CellStarts << Reach;
	return true;
}

bool FDreamCityExpansion::Serialize(FArchive& Ar)
{
	using namespace DreamCityExpansionPrivate;
	Ar.UsingCustomVersion(DreamCityDataVersion::Guid);
	const int32 Version = Ar.CustomVer(DreamCityDataVersion::Guid);
	if (Version < DreamCityDataVersion::Expansion)
	{
		return false;
	}
	uint64 Fingerprint = Layout();
	TArray<FString> Schema;
	TArray<FString> Names;
	TArray<uint8> Bytes;
	if (Ar.IsSaving())
	{
		DreamCity::BinarySchema::Write(*StaticStruct(), this, Bytes, Names, Schema);
	}
	Ar << Fingerprint;
	if (Version >= DreamCityDataVersion::ExpansionSchema)
	{
		Ar << Schema;
	}
	Ar << Names;
	Bytes.BulkSerialize(Ar);
	if (Ar.IsLoading())
	{
		*this = FDreamCityExpansion();
		// Written by a build whose structs were laid out as these are: straight back. Otherwise by the schema written beside
		// it, field by field; written before there was one, it cannot be read.
		const bool bSame = Fingerprint == Layout();
		if (!bSame && Schema.IsEmpty())
		{
			UE_LOG(LogDreamCity, Warning, TEXT("A city's grammars were baked in a form this build no longer reads; bake the city again to grow its lots at run time."));
			bUnreadable = true;
			return true;
		}
		if (!DreamCity::BinarySchema::Read(*StaticStruct(), this, Bytes, Names, bSame ? TArray<FString>() : Schema))
		{
			UE_LOG(LogDreamCity, Warning, TEXT("A city's grammars did not read back; bake the city again to grow its lots at run time."));
			*this = FDreamCityExpansion();
			bUnreadable = true;
		}
	}
	return true;
}

const FDreamCityGrammarIR* FDreamCityExpansion::FindGrammar(const FName Name) const
{
	const int32 Index = Algo::LowerBound(Grammars, Name, [](const FDreamCityGrammarIR& Grammar, const FName Value) { return Grammar.Name.LexicalLess(Value); });
	return Grammars.IsValidIndex(Index) && Grammars[Index].Name == Name ? &Grammars[Index] : nullptr;
}

const FDreamCityKit* FDreamCityExpansion::FindKit(const FStringView Name) const
{
	const int32 Index = Algo::LowerBound(Kits, Name, [](const FDreamCityKit& Kit, const FStringView Value) { return FStringView(Kit.Name).Compare(Value, ESearchCase::IgnoreCase) < 0; });
	return Kits.IsValidIndex(Index) && FStringView(Kits[Index].Name).Equals(Name, ESearchCase::IgnoreCase) ? &Kits[Index] : nullptr;
}

TConstArrayView<FString> DreamCity::SignWordsFor(const TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot)
{
	const FDreamCitySignWords* Own = Lot.District.IsValid() ? SignWords.FindByPredicate([&Lot](const FDreamCitySignWords& Each) { return Each.District == Lot.District; }) : nullptr;
	const FDreamCitySignWords* City = SignWords.FindByPredicate([](const FDreamCitySignWords& Each) { return !Each.District.IsValid(); });
	return Own && !Own->Words.IsEmpty() ? TConstArrayView<FString>(Own->Words) : City ? TConstArrayView<FString>(City->Words) : TConstArrayView<FString>();
}

FString DreamCity::SignFontFor(const TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot)
{
	const FDreamCitySignWords* Own = Lot.District.IsValid() ? SignWords.FindByPredicate([&Lot](const FDreamCitySignWords& Each) { return Each.District == Lot.District; }) : nullptr;
	const FDreamCitySignWords* City = SignWords.FindByPredicate([](const FDreamCitySignWords& Each) { return !Each.District.IsValid(); });
	return Own && !Own->Font.IsEmpty() ? Own->Font : City && !City->Font.IsEmpty() ? City->Font : DreamCity::Lettering::DefaultFont();
}

TOptional<FColor> DreamCity::SignInkFor(const TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot)
{
	const FDreamCitySignWords* Own = Lot.District.IsValid() ? SignWords.FindByPredicate([&Lot](const FDreamCitySignWords& Each) { return Each.District == Lot.District; }) : nullptr;
	const FDreamCitySignWords* City = SignWords.FindByPredicate([](const FDreamCitySignWords& Each) { return !Each.District.IsValid(); });
	return Own && Own->bInk ? TOptional<FColor>(Own->Ink) : City && City->bInk ? TOptional<FColor>(City->Ink) : TOptional<FColor>();
}

bool DreamCity::RaisesSigns(const TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot)
{
	// Showcase, as the city's field Advertising gives it the lot (City.md, Adverts): 3.
	if (Lot.Values.FindRef(DreamCity::LotValues::Advertising) >= 3.0)
	{
		return true;
	}
	const FDreamCitySignWords* Own = Lot.District.IsValid() ? SignWords.FindByPredicate([&Lot](const FDreamCitySignWords& Each) { return Each.District == Lot.District; }) : nullptr;
	const FDreamCitySignWords* City = SignWords.FindByPredicate([](const FDreamCitySignWords& Each) { return !Each.District.IsValid(); });
	return Own && Own->bRaisedSaid ? Own->bRaised : City && City->bRaised;
}

TConstArrayView<FString> FDreamCityExpansion::WordsFor(const FDreamCityLot& Lot) const
{
	return DreamCity::SignWordsFor(SignWords, Lot);
}

const FDreamCityInstanceOverride* FDreamCityExpansion::FindPiece(const FDreamCityId& Instance) const
{
	const int32 Index = Algo::LowerBound(Pieces, Instance, [](const FDreamCityInstanceOverride& Piece, const FDreamCityId& Value) { return Piece.Instance < Value; });
	return Pieces.IsValidIndex(Index) && Pieces[Index].Instance == Instance ? &Pieces[Index] : nullptr;
}

bool FDreamCityExpansion::IsCulled(const FDreamCityId& Instance) const
{
	const int32 Index = Algo::LowerBound(Culled, Instance);
	return Culled.IsValidIndex(Index) && Culled[Index] == Instance;
}

bool FDreamCityExpansion::MeshExists(const FString& Mesh) const
{
	const int32 Index = Algo::LowerBound(MissingMeshes, Mesh, [](const FString& Missing, const FString& Value) { return Missing.Compare(Value, ESearchCase::IgnoreCase) < 0; });
	return !(MissingMeshes.IsValidIndex(Index) && MissingMeshes[Index].Equals(Mesh, ESearchCase::IgnoreCase));
}

void FDreamCityExpansion::Sort()
{
	Grammars.StableSort([](const FDreamCityGrammarIR& A, const FDreamCityGrammarIR& B) { return A.Name.LexicalLess(B.Name); });
	Kits.StableSort([](const FDreamCityKit& A, const FDreamCityKit& B) { return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0; });
	Pieces.StableSort([](const FDreamCityInstanceOverride& A, const FDreamCityInstanceOverride& B) { return A.Instance < B.Instance; });
	MissingMeshes.StableSort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; });
	Culled.Sort();
}

namespace DreamCityDataRuntimeAssets
{
	/** Each module's names (DreamCity::RuntimeAssets::SetNames), on the game thread. */
	TMap<FName, DreamCity::RuntimeAssets::FNames>& Names()
	{
		static TMap<FName, DreamCity::RuntimeAssets::FNames> ByModule;
		return ByModule;
	}
}

namespace DreamCity::RuntimeAssets
{
	void SetNames(const FName Module, FNames InNames)
	{
		if (InNames)
		{
			DreamCityDataRuntimeAssets::Names().Add(Module, MoveTemp(InNames));
		}
		else
		{
			DreamCityDataRuntimeAssets::Names().Remove(Module);
		}
	}

	TSet<FSoftObjectPath> NamedFor(const UDreamCityData& City)
	{
		TSet<FSoftObjectPath> Out;
		const auto Name = [&Out](const FString& Path)
		{
			if (Path.StartsWith(TEXT("/")))
			{
				Out.Add(FSoftObjectPath(DreamCity::ObjectPathOf(Path)));
			}
		};
		// Its far view's masters, and its light instance, of a city that has lots to draw far (Far.md).
		if (!City.Lots.IsEmpty())
		{
			for (const TCHAR* Path : { DreamCity::Far::MasterPath, DreamCity::Far::GroundMasterPath, DreamCity::Far::LightsMasterPath, DreamCity::Far::TrafficMasterPath,
				DreamCity::Far::LiteInstancePath })
			{
				Name(Path);
			}
		}
		// What its signs' and advertisements' words are drawn in where the city names nothing, and the time of day every
		// material of its reads.
		for (const TCHAR* Path : { DreamCity::SignLettersMaterial, DreamCity::BrandLettersMaterial, DreamCity::Adverts::WordsMaterial, DreamCity::Adverts::LitWordsMaterial,
			DreamCity::Words::PrintMaterial, DreamCity::Words::PrintLitMaterial, DreamCity::Words::ChalkMaterial, DreamCity::Night::CollectionPath })
		{
			Name(Path);
		}
		// And what the other modules name.
		for (const TPair<FName, FNames>& Module : DreamCityDataRuntimeAssets::Names())
		{
			Module.Value(City, Name);
		}
		return Out;
	}
}

void UDreamCityData::RebuildRuntimeAssets()
{
	TSet<FSoftObjectPath> Assets;
	const auto Add = [&Assets](const FString& Path)
	{
		// Palette names and the grammar's symbolic polygon materials are not asset paths.
		if (Path.StartsWith(TEXT("/")))
		{
			Assets.Add(FSoftObjectPath(DreamCity::ObjectPathOf(Path)));
		}
	};
	const auto AddMesh = [this, &Add](const FString& Mesh)
	{
		if (!Mesh.IsEmpty() && Expansion.MeshExists(Mesh))
		{
			Add(Mesh);
		}
	};
	const auto AddGroups = [&Add, &AddMesh](const TConstArrayView<FDreamCityInstanceGroup> Groups)
	{
		for (const FDreamCityInstanceGroup& Group : Groups)
		{
			AddMesh(Group.Mesh);
			for (const FString& Material : Group.Materials)
			{
				Add(Material);
			}
		}
	};
	const auto AddSurfaces = [&Add](const TConstArrayView<FDreamCitySurfaceMesh> Meshes)
	{
		for (const FDreamCitySurfaceMesh& Surface : Meshes)
		{
			Add(DreamCity::SurfaceMaterialPath(Surface));
		}
	};

	// The fallback box and muted materials are requested by code, never by a kit.
	Add(DreamCity::BoxMesh);
	Add(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	AddGroups(Instances);
	AddGroups(StreetPieces);
	AddSurfaces(Surfaces);
	for (const FDreamCityDetachedLot& Lot : Detached)
	{
		AddGroups(Lot.Instances);
		AddSurfaces(Lot.Surfaces);
	}
	// Keep alternatives too: PCG can grow lots with values different from the baked lots'.
	for (const FDreamCityKit& Kit : Expansion.Kits)
	{
		for (const FDreamCityKitSlot& Slot : Kit.Slots)
		{
			AddMesh(Slot.Mesh);
			for (const FString& Material : Slot.Materials)
			{
				Add(Material);
			}
		}
		for (const FDreamCityKitPalette& Palette : Kit.Palettes)
		{
			for (const FString& Material : Palette.Materials)
			{
				Add(Material);
			}
		}
	}
	for (const FDreamCityGrammarIR& Grammar : Expansion.Grammars)
	{
		for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
		{
			if (Rule.Tail == EDreamCityRuleTail::Terminal)
			{
				AddMesh(Rule.Terminal.Asset);
				Add(Rule.Terminal.Material.ToString());
				// A sign's words in what its rule names, else the plugin's neon.
				if (Rule.Terminal.Kind == EDreamCityTerminalKind::Point && Rule.Terminal.Material.IsNone() && Rule.Terminal.Tags.Contains(DreamCity::Grammar::SignTag))
				{
					Add(DreamCity::SignLettersMaterial);
				}
			}
		}
	}
	for (const FDreamCityInstanceOverride& Piece : Expansion.Pieces)
	{
		AddMesh(Piece.Mesh);
	}
	// What its quads of words read their words from.
	if (!WordAtlas.IsNull())
	{
		Assets.Add(WordAtlas.ToSoftObjectPath());
	}
	// And its plates' quads their characters.
	if (!PlateAtlas.IsNull())
	{
		Assets.Add(PlateAtlas.ToSoftObjectPath());
	}
	// And its raised signs their letters, and what they are drawn in.
	for (const FDreamCityRaisedWord& Word : Expansion.RaisedWords)
	{
		Add(Word.Mesh);
	}
	if (!Expansion.RaisedWords.IsEmpty())
	{
		Add(DreamCity::RaisedLettersMaterial);
	}
	// What its leaves are drawn with, falling from its trees and lying on its ground; none for a city with neither.
	if (!GroundLeaves.IsEmpty() || Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Tree); }))
	{
		for (const TCHAR* Path : { DreamCity::Leaves::FallingLeavesSystem, DreamCity::Leaves::StirredLeavesSystem, DreamCity::Leaves::WhirledLeavesSystem, DreamCity::Leaves::LeafMaterial })
		{
			Add(Path);
		}
	}
	// And what code names by path alone (DreamCity::RuntimeAssets).
	Assets.Append(DreamCity::RuntimeAssets::NamedFor(*this));
	RuntimeAssets = Assets.Array();
	RuntimeAssets.Sort([](const FSoftObjectPath& A, const FSoftObjectPath& B) { return A.ToString() < B.ToString(); });
}

TSharedRef<const FDreamCityExpansion> UDreamCityData::GetExpansionSnapshot() const
{
	check(IsInGameThread());
	if (!ExpansionSnapshot || ExpansionSnapshotRevision != Revision)
	{
		ExpansionSnapshot = MakeShared<const FDreamCityExpansion>(Expansion);
		ExpansionSnapshotRevision = Revision;
	}
	return ExpansionSnapshot.ToSharedRef();
}

TSharedRef<const FDreamCityExpansion> UDreamCityData::GetExpansionToGrow() const
{
	check(IsInGameThread());
	const TSharedRef<const FDreamCityExpansion> Snapshot = GetExpansionSnapshot();
	const bool bWords = Snapshot->Words.IsEmpty() || (!WordAtlas.IsNull() && WordAtlas.LoadSynchronous());
	const bool bPlates = Snapshot->PlateGlyphs.IsEmpty() || (!PlateAtlas.IsNull() && PlateAtlas.LoadSynchronous());
	if (bWords && bPlates)
	{
		return Snapshot;
	}
	// No atlas to read the words, or the plates, from: every one written as triangles, in the material it was given.
	const TSharedRef<FDreamCityExpansion> Triangles = MakeShared<FDreamCityExpansion>(*Snapshot);
	if (!bWords)
	{
		Triangles->Words.Reset();
		Triangles->WordMaterials.Reset();
	}
	if (!bPlates)
	{
		Triangles->PlateGlyphs.Reset();
		Triangles->PlateMaterials.Reset();
	}
	return Triangles;
}

#if WITH_EDITOR
void UDreamCityData::PostEditUndo()
{
	Super::PostEditUndo();
	// An undo can restore an earlier expansion with a revision a later copy was made at; and earlier streets.
	ExpansionSnapshot.Reset();
	StreetNamesRevision = INDEX_NONE;
}
#endif

void UDreamCityData::SetGroundLeaves(const TConstArrayView<FDreamCityGroundLeavesMap> Maps)
{
	GroundLeaves.Empty(Maps.Num());
	GroundLeavesAt.Reset();
	for (const FDreamCityGroundLeavesMap& Map : Maps)
	{
		FDreamCityGroundLeavesCell* Kept = new FDreamCityGroundLeavesCell();
		Kept->Cell = Map.Cell;
		Kept->Base = Map.Base;
		Kept->Step = Map.Step;
		const TArray<uint8> Bytes = Map.Encode();
		// Kept apart from the city's own, so the city loads without them and each is read when asked for.
		Kept->Bytes.SetBulkDataFlags(BULKDATA_Force_NOT_InlinePayload);
		Kept->Bytes.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Kept->Bytes.Realloc(Bytes.Num()), Bytes.GetData(), Bytes.Num());
		Kept->Bytes.Unlock();
		GroundLeavesAt.Add(Map.Cell, GroundLeaves.Add(Kept));
	}
}

const FDreamCityGroundLeavesCell* UDreamCityData::FindGroundLeaves(const FIntPoint& Cell) const
{
	const int32* At = GroundLeavesAt.Find(Cell);
	return At ? &GroundLeaves[*At] : nullptr;
}

bool UDreamCityData::ReadGroundLeaves(const FIntPoint& Cell, FDreamCityGroundLeavesMap& Out)
{
	const int32* At = GroundLeavesAt.Find(Cell);
	if (!At)
	{
		return false;
	}
	FDreamCityGroundLeavesCell& Kept = GroundLeaves[*At];
	void* Copy = nullptr;
	Kept.Bytes.GetCopy(&Copy, false);
	const bool bRead = Copy && Out.Decode(TConstArrayView<uint8>(static_cast<const uint8*>(Copy), static_cast<int32>(Kept.Bytes.GetBulkDataSize())));
	FMemory::Free(Copy);
	Out.Cell = Kept.Cell;
	Out.Base = Kept.Base;
	Out.Step = Kept.Step;
	return bRead;
}

void UDreamCityData::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	// The ground's leaves' maps, after what its properties keep: a record each, its pixels apart.
	Ar.UsingCustomVersion(DreamCityDataVersion::Guid);
	if (Ar.IsLoading() && Ar.CustomVer(DreamCityDataVersion::Guid) < DreamCityDataVersion::Trees)
	{
		GroundLeaves.Empty();
		GroundLeavesAt.Reset();
		return;
	}
	int32 Count = GroundLeaves.Num();
	Ar << Count;
	if (Ar.IsLoading())
	{
		GroundLeaves.Empty(Count);
		GroundLeavesAt.Reset();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			GroundLeaves.Add(new FDreamCityGroundLeavesCell());
		}
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FDreamCityGroundLeavesCell& Kept = GroundLeaves[Index];
		Ar << Kept.Cell << Kept.Base << Kept.Step;
		Kept.Bytes.Serialize(Ar, this, Index);
		if (Ar.IsLoading())
		{
			GroundLeavesAt.Add(Kept.Cell, Index);
		}
	}
}

void UDreamCityData::PostLoad()
{
	Super::PostLoad();
	ExpansionSnapshot.Reset();
	StreetNamesRevision = INDEX_NONE;
	// A package read with no linker of its own -- as a packaged game reads them -- says what made it in MadeAt.
	NoteRead(GetLinker() ? GetLinkerCustomVersion(DreamCityDataVersion::Guid) : DreamCityDataVersion::Latest);
	// Rooms kept before they were kept small are read wrong -- their holes' places gone, their outlines as they were laid out
	// then: let go of, the asset saying it lacks them till it is baked again.
	if (GetLinker() && GetLinkerCustomVersion(DreamCityDataVersion::Guid) < DreamCityDataVersion::RoomsPacked)
	{
		Rooms.Empty();
	}
	// Older assets predate RuntimeAssets. Loading them for cooking must expose their resources too.
	RebuildRuntimeAssets();
}

void UDreamCityData::PreSave(FObjectPreSaveContext SaveContext)
{
	RebuildRuntimeAssets();
	Super::PreSave(SaveContext);
}

int32 UDreamCityData::FindLot(const FDreamCityId& Lot) const
{
	const int32 Index = Algo::LowerBound(Lots, Lot, [](const FDreamCityLot& Each, const FDreamCityId& Value) { return Each.Id < Value; });
	return Lots.IsValidIndex(Index) && Lots[Index].Id == Lot ? Index : INDEX_NONE;
}

int32 UDreamCityData::FindLotOrFollowed(const FDreamCityId& Lot) const
{
	const int32 Found = FindLot(Lot);
	const FDreamCityId* Now = Found == INDEX_NONE ? Followed.Find(Lot) : nullptr;
	return Now ? FindLot(*Now) : Found;
}

bool UDreamCityData::IsDetached(const FDreamCityId& Lot) const
{
	return Detached.ContainsByPredicate([&Lot](const FDreamCityDetachedLot& Each) { return Each.Lot == Lot; });
}

bool UDreamCityData::Reads(const FString& ActorPath) const
{
	return !ActorPath.IsEmpty() && LevelPaths.ContainsByPredicate([&ActorPath](const FString& Path)
	{
		return ActorPath == Path || (ActorPath.Len() > Path.Len() && ActorPath.StartsWith(Path) && ActorPath[Path.Len()] == TEXT('/'));
	});
}

int32 UDreamCityData::InstanceCount() const
{
	int32 Count = 0;
	for (const FDreamCityInstanceGroup& Group : Instances)
	{
		Count += Group.Transforms.Num();
	}
	return Count;
}

int32 UDreamCityData::StreetPieceCount() const
{
	int32 Count = 0;
	for (const FDreamCityInstanceGroup& Group : StreetPieces)
	{
		Count += Group.Transforms.Num();
	}
	return Count;
}

FIntPoint UDreamCityData::CellOf(const FVector& Point, const double CellSize)
{
	return FIntPoint(FMath::FloorToInt32(Point.X / CellSize), FMath::FloorToInt32(Point.Y / CellSize));
}

TArray<FDreamCityCell> UDreamCityData::SplitIntoCells(const double CellSize) const
{
	// Done on every thread, the same as one at a time: each triangle's square by its centroid and each piece's by its origin;
	// then each square's surfaces, the vertices each uses in the order it first uses them, and its pieces, square by square.
	// What each square holds of a surface, or of a group of pieces: the triangles' first indices, or the pieces, in order.
	using FInSquares = TMap<FIntPoint, TArray<int32>>;
	constexpr int32 Chunk = 16384;
	const auto Gather = [](const int32 Num, TFunctionRef<FIntPoint(int32)> SquareOf)
	{
		TArray<FIntPoint> Keys;
		Keys.SetNumUninitialized(Num);
		ParallelFor(FMath::DivideAndRoundUp(Num, Chunk), [&Keys, &SquareOf, Num](const int32 Part)
		{
			for (int32 Index = Part * Chunk; Index < FMath::Min(Num, (Part + 1) * Chunk); ++Index)
			{
				Keys[Index] = SquareOf(Index);
			}
		});
		FInSquares Out;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Out.FindOrAdd(Keys[Index]).Add(Index);
		}
		return Out;
	};
	TArray<FInSquares> SurfaceSquares;
	SurfaceSquares.SetNum(Surfaces.Num());
	for (int32 Index = 0; Index < Surfaces.Num(); ++Index)
	{
		const FDreamCitySurfaceMesh& Surface = Surfaces[Index];
		SurfaceSquares[Index] = Gather(Surface.Indices.Num() / 3, [&Surface, CellSize](const int32 Triangle)
		{
			const FVector3f Centroid = (Surface.Positions[Surface.Indices[Triangle * 3]] + Surface.Positions[Surface.Indices[Triangle * 3 + 1]]
				+ Surface.Positions[Surface.Indices[Triangle * 3 + 2]]) / 3.0f;
			return CellOf(FVector(Centroid), CellSize);
		});
	}
	const auto GatherGroups = [&Gather, CellSize](const TArray<FDreamCityInstanceGroup>& Groups)
	{
		TArray<FInSquares> Out;
		Out.SetNum(Groups.Num());
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const FDreamCityInstanceGroup& Group = Groups[Index];
			Out[Index] = Gather(Group.Transforms.Num(), [&Group, CellSize](const int32 Piece) { return CellOf(Group.Transforms[Piece].GetLocation(), CellSize); });
		}
		return Out;
	};
	const TArray<FInSquares> InstanceSquares = GatherGroups(Instances);
	const TArray<FInSquares> StreetSquares = GatherGroups(StreetPieces);

	// Every square anything lies in, in order of Y then X.
	TSet<FIntPoint> Keys;
	const TArray<FInSquares>* const All[] = { &SurfaceSquares, &InstanceSquares, &StreetSquares };
	for (const TArray<FInSquares>* Each : All)
	{
		for (const FInSquares& Squares : *Each)
		{
			for (const TPair<FIntPoint, TArray<int32>>& Square : Squares)
			{
				Keys.Add(Square.Key);
			}
		}
	}
	TArray<FDreamCityCell> Out;
	Out.Reserve(Keys.Num());
	for (const FIntPoint& Key : Keys)
	{
		Out.AddDefaulted_GetRef().Cell = Key;
	}
	Out.Sort([](const FDreamCityCell& A, const FDreamCityCell& B) { return A.Cell.Y != B.Cell.Y ? A.Cell.Y < B.Cell.Y : A.Cell.X < B.Cell.X; });

	const auto SplitPieces = [](const TArray<FDreamCityInstanceGroup>& Groups, const TArray<FInSquares>& Squares, FDreamCityCell& Cell, TArray<FDreamCityInstanceGroup>& Into)
	{
		for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
		{
			const TArray<int32>* Here = Squares[GroupIndex].Find(Cell.Cell);
			if (!Here)
			{
				continue;
			}
			const FDreamCityInstanceGroup& Group = Groups[GroupIndex];
			FDreamCityInstanceGroup& Added = Into.AddDefaulted_GetRef();
			Added.Mesh = Group.Mesh;
			Added.Materials = Group.Materials;
			Added.bDecal = Group.bDecal;
			Added.Shown = Group.Shown;
			Added.Rounds = Group.Rounds;
			Added.Collision = Group.Collision;
			Added.CullDistance = Group.CullDistance;
			for (const int32 Index : *Here)
			{
				Added.Transforms.Add(Group.Transforms[Index]);
				if (Group.Instances.IsValidIndex(Index))
				{
					Added.Instances.Add(Group.Instances[Index]);
				}
				if (Group.Lots.IsValidIndex(Index))
				{
					Added.Lots.Add(Group.Lots[Index]);
				}
				if (!Group.Tints.IsEmpty())
				{
					Added.Tints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
				}
				if (!Group.Grimes.IsEmpty())
				{
					Added.Grimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
				}
				if (!Group.Lights.IsEmpty())
				{
					Added.Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
				}
				Cell.Bounds += Group.Transforms[Index].GetLocation();
			}
		}
	};
	ParallelFor(Out.Num(), [this, &Out, &SurfaceSquares, &InstanceSquares, &StreetSquares, &SplitPieces](const int32 CellIndex)
	{
		FDreamCityCell& Cell = Out[CellIndex];
		// Each surface's triangles here, the vertices they use in the order they are first used.
		TMap<int32, int32> Remap;
		for (int32 SurfaceIndex = 0; SurfaceIndex < Surfaces.Num(); ++SurfaceIndex)
		{
			const TArray<int32>* Here = SurfaceSquares[SurfaceIndex].Find(Cell.Cell);
			if (!Here)
			{
				continue;
			}
			const FDreamCitySurfaceMesh& Surface = Surfaces[SurfaceIndex];
			FDreamCitySurfaceMesh& Piece = Cell.Surfaces.AddDefaulted_GetRef();
			Piece.Kind = Surface.Kind;
			Piece.Material = Surface.Material;
			Piece.bLetters = Surface.bLetters;
			Piece.ExtraUVChannels = Surface.ExtraUVChannels;
			Remap.Reset();
			Piece.Indices.Reserve(Here->Num() * 3);
			for (const int32 Triangle : *Here)
			{
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const int32 Vertex = Surface.Indices[Triangle * 3 + Corner];
					int32* Mapped = Remap.Find(Vertex);
					if (!Mapped)
					{
						Piece.Positions.Add(Surface.Positions[Vertex]);
						Piece.UVs.Add(Surface.UVs.IsValidIndex(Vertex) ? Surface.UVs[Vertex] : FVector2f::ZeroVector);
						// What a mesh authored goes with the vertex it was authored at.
						if (!Surface.Normals.IsEmpty())
						{
							Piece.Normals.Add(Surface.Normals[Vertex]);
						}
						if (!Surface.Tangents.IsEmpty())
						{
							Piece.Tangents.Add(Surface.Tangents[Vertex]);
						}
						if (!Surface.Colors.IsEmpty())
						{
							Piece.Colors.Add(Surface.Colors[Vertex]);
						}
						if (!Surface.ExtraUVs.IsEmpty())
						{
							Piece.ExtraUVs.Append(Surface.ExtraUVs.GetData() + Vertex * Surface.ExtraUVChannels, Surface.ExtraUVChannels);
						}
						Mapped = &Remap.Add(Vertex, Piece.Positions.Num() - 1);
						Cell.Bounds += FVector(Surface.Positions[Vertex]);
					}
					Piece.Indices.Add(*Mapped);
				}
			}
		}
		// Pieces by their origin, the lots' and the streets' apart.
		SplitPieces(Instances, InstanceSquares, Cell, Cell.Instances);
		SplitPieces(StreetPieces, StreetSquares, Cell, Cell.StreetPieces);
	});
	return Out;
}

namespace DreamCity
{
	FString ObjectPathOf(const FString& Path)
	{
		if (Path.IsEmpty() || Path.Contains(TEXT(".")))
		{
			return Path;
		}
		return Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	FString MeshObjectPath(const FString& Mesh)
	{
		return Mesh.IsEmpty() ? FString(BoxMesh) : ObjectPathOf(Mesh);
	}

	void ApplyMaterials(UMeshComponent& Component, const TConstArrayView<FString> Materials)
	{
		for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
		{
			const FString& Path = Materials[Slot];
			if (Path.IsEmpty())
			{
				continue;
			}
			if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Component.SetMaterial(Slot, Material);
			}
		}
	}

	void ApplyCustomData(UInstancedStaticMeshComponent& Component, const int32 First, const TConstArrayView<FVector3f> Tints, const TConstArrayView<FVector2f> Grimes,
		const TConstArrayView<FVector3f> Lights)
	{
		if (Tints.IsEmpty() && Grimes.IsEmpty() && Lights.IsEmpty() && Component.NumCustomDataFloats == 0)
		{
			return;
		}
		const int32 Had = Component.NumCustomDataFloats;
		const int32 Wanted = FMath::Max(!Lights.IsEmpty() ? 8 : !Grimes.IsEmpty() ? 5 : 3, Had);
		const int32 Count = Component.GetInstanceCount();
		if (Had < Wanted)
		{
			// Every instance's custom data starts again at zero, black: the ones it had keep what they carried, white and clean
			// past it.
			const TArray<float> Old = Component.PerInstanceSMCustomData;
			Component.SetNumCustomDataFloats(Wanted);
			for (int32 Index = 0; Index < FMath::Min(First, Count); ++Index)
			{
				float Floats[8] = { 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
				for (int32 Kept = 0; Kept < Had && Old.IsValidIndex(Index * Had + Kept); ++Kept)
				{
					Floats[Kept] = Old[Index * Had + Kept];
				}
				Component.SetCustomData(Index, MakeArrayView(Floats, Wanted), false);
			}
		}
		for (int32 Index = FMath::Max(First, 0); Index < Count; ++Index)
		{
			const int32 Entry = Index - First;
			const FVector3f Tint = Entry >= 0 && Tints.IsValidIndex(Entry) ? Tints[Entry] : FVector3f::OneVector;
			const FVector2f Grime = Entry >= 0 && Grimes.IsValidIndex(Entry) ? Grimes[Entry] : FVector2f::ZeroVector;
			const FVector3f Light = Entry >= 0 && Lights.IsValidIndex(Entry) ? Lights[Entry] : FVector3f::ZeroVector;
			const float Floats[8] = { Tint.X, Tint.Y, Tint.Z, Grime.X, Grime.Y, Light.X, Light.Y, Light.Z };
			Component.SetCustomData(Index, MakeArrayView(Floats, Wanted), false);
		}
		Component.MarkRenderStateDirty();
	}

	void ApplyDecal(UInstancedStaticMeshComponent& Component, const bool bDecal)
	{
		if (!bDecal)
		{
			return;
		}
		Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component.SetCastShadow(false);
	}

	void ApplyCullDistance(UInstancedStaticMeshComponent& Component, const float CullDistance)
	{
		if (CullDistance <= 0.0f)
		{
			return;
		}
		// Culled at the end. Over the last RaisedFade its material fades it itself, pixel by pixel, as the quad drawn there far
		// fades in (City.md, Raised signs); the engine's own fade, from the start, is there for a material that reads it.
		Component.SetCullDistances(FMath::RoundToInt32(FMath::Max(CullDistance - DreamCity::RaisedFade, 0.0f)), FMath::RoundToInt32(CullDistance));
		Component.bEnableAutoLODGeneration = false;
	}

	void ApplyShown(UPrimitiveComponent& Component, const EDreamCityShown Shown, const uint8 Rounds)
	{
		// A piece shown by its shop's hours is its material's to show (Life.md, Shutters); in every round, every round.
		if (!DreamCity::IsShownByDay(Shown) && DreamCity::Rounds::Normal(Rounds) == DreamCity::Rounds::Every)
		{
			return;
		}
		Component.bEnableAutoLODGeneration = false;
		// What some rounds alone show is no part of the navigation baked: a round marks it as it shows it (Runtime.md, Rounds).
		if (DreamCity::Rounds::Normal(Rounds) != DreamCity::Rounds::Every)
		{
			Component.SetCanEverAffectNavigation(false);
		}
		UWorld* World = Component.GetWorld();
		if (UDreamCityShownSubsystem* Switch = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr)
		{
			Switch->Add(Component, Shown, Rounds);
		}
	}

	void AddWire(FDreamCitySurfaceMesh& Mesh, const FDreamCityWire& Wire)
	{
		using namespace DreamCityDataPrivate;
		const double Span = FVector::Dist(Wire.From, Wire.To);
		if (Span <= UE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		// A ring of corners round the curve at each joint, square to the line between its ends, and the faces between.
		const int32 Joints = FMath::Clamp(FMath::CeilToInt32(Span / WireJoint), 2, 64);
		const FVector Along = (Wire.To - Wire.From) / Span;
		const FVector Side = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
		const FVector Up = FVector::CrossProduct(Side, Along);
		const int32 First = Mesh.Positions.Num();
		const double Round = 2.0 * UE_DOUBLE_PI * WireRadius;
		for (int32 Joint = 0; Joint <= Joints; ++Joint)
		{
			const double T = double(Joint) / Joints;
			const FVector Middle = Wire.At(T);
			for (int32 Corner = 0; Corner <= WireSides; ++Corner)
			{
				const double Angle = 2.0 * UE_DOUBLE_PI * Corner / WireSides;
				const FVector Out = (Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * WireRadius;
				AddVertex(Mesh, Middle + Out, FVector2D(T * Span, Round * Corner / WireSides));
			}
		}
		const int32 Row = WireSides + 1;
		for (int32 Joint = 0; Joint < Joints; ++Joint)
		{
			const FVector Middle = Wire.At((Joint + 0.5) / Joints);
			for (int32 Corner = 0; Corner < WireSides; ++Corner)
			{
				const int32 A = First + Joint * Row + Corner;
				const int32 B = A + 1;
				const int32 C = A + Row;
				const int32 D = C + 1;
				// Faced away from the wire's middle.
				const FVector Out = FVector(Mesh.Positions[A] + Mesh.Positions[D]) * 0.5 - Middle;
				AddTriangle(Mesh, A, B, D, Out);
				AddTriangle(Mesh, A, D, C, Out);
			}
		}
	}

	TArray<FVector> JunctionCuts(const FDreamCityLayout& Layout, const int32 Node)
	{
		TArray<FVector> Cuts;
		if (!Layout.Network.Nodes.IsValidIndex(Node))
		{
			return Cuts;
		}
		for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Node].Links)
		{
			if (!Layout.Streets.Roads.IsValidIndex(Link.SubEdge))
			{
				continue;
			}
			const FDreamCityRoadSurface& Road = Layout.Streets.Roads[Link.SubEdge];
			for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
			{
				if (!Strip->Left.IsEmpty() && !Strip->Right.IsEmpty())
				{
					Cuts.Add(Link.bLeaves ? Strip->Left[0] : Strip->Left.Last());
					Cuts.Add(Link.bLeaves ? Strip->Right[0] : Strip->Right.Last());
				}
			}
		}
		return Cuts;
	}

	TArray<double> GradedRingHeights(const TConstArrayView<FVector2D> Ring, const TConstArrayView<FVector> Cuts, const TFunctionRef<double(const FVector2D&)> DefaultAt)
	{
		TArray<double> Heights;
		for (const FVector2D& Corner : Ring)
		{
			Heights.Add(DefaultAt(Corner));
		}
		TArray<int32> Anchors;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			for (const FVector& Cut : Cuts)
			{
				if (Ring[Index].Equals(FVector2D(Cut), 1e-3))
				{
					Heights[Index] = Cut.Z;
					Anchors.Add(Index);
					break;
				}
			}
		}
		for (int32 Anchor = 0; Anchor < Anchors.Num(); ++Anchor)
		{
			const int32 Start = Anchors[Anchor];
			const int32 End = Anchors[(Anchor + 1) % Anchors.Num()];
			const int32 Steps = End > Start ? End - Start : Ring.Num() + End - Start;
			double Length = 0;
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				Length += FVector2D::Distance(Ring[(Start + Step - 1) % Ring.Num()], Ring[(Start + Step) % Ring.Num()]);
			}
			double Along = 0;
			for (int32 Step = 1; Step < Steps; ++Step)
			{
				const int32 Index = (Start + Step) % Ring.Num();
				Along += FVector2D::Distance(Ring[(Start + Step - 1) % Ring.Num()], Ring[Index]);
				Heights[Index] = FMath::Lerp(Heights[Start], Heights[End], Length > 0 ? Along / Length : 0.0);
			}
		}
		return Heights;
	}

	FString SurfaceMaterialPath(const FDreamCitySurfaceMesh& Surface)
	{
		if (Surface.Kind == EDreamCitySurfaceKind::Building || Surface.Kind == EDreamCitySurfaceKind::StreetPiece || !Surface.Material.IsEmpty())
		{
			return Surface.Material;
		}
		return FString::Printf(TEXT("/DreamCity/Materials/Streets/MI_%s"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)));
	}

	uint64 SurfacesFingerprint(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces)
	{
		FXxHash64Builder Hash;
		const int32 SurfaceCount = Surfaces.Num();
		Hash.Update(&SurfaceCount, sizeof(SurfaceCount));
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			Hash.Update(&Surface.Kind, sizeof(Surface.Kind));
			const int32 MaterialLength = Surface.Material.Len();
			Hash.Update(&MaterialLength, sizeof(MaterialLength));
			Hash.Update(*Surface.Material, MaterialLength * sizeof(TCHAR));
			const int32 Counts[] = { Surface.Positions.Num(), Surface.UVs.Num(), Surface.Indices.Num() };
			Hash.Update(Counts, sizeof(Counts));
			Hash.Update(Surface.Positions.GetData(), Surface.Positions.Num() * sizeof(FVector3f));
			Hash.Update(Surface.UVs.GetData(), Surface.UVs.Num() * sizeof(FVector2f));
			Hash.Update(Surface.Indices.GetData(), Surface.Indices.Num() * sizeof(int32));
			// What a mesh authored, once the surface keeps it: a surface of polygons hashes as it always did.
			if (!Surface.Layout().IsPlain())
			{
				const int32 Kept[] = { Surface.Normals.Num(), Surface.Tangents.Num(), Surface.Colors.Num(), Surface.ExtraUVs.Num(), Surface.ExtraUVChannels };
				Hash.Update(Kept, sizeof(Kept));
				Hash.Update(Surface.Normals.GetData(), Surface.Normals.Num() * sizeof(FVector3f));
				Hash.Update(Surface.Tangents.GetData(), Surface.Tangents.Num() * sizeof(FVector4f));
				Hash.Update(Surface.Colors.GetData(), Surface.Colors.Num() * sizeof(FColor));
				Hash.Update(Surface.ExtraUVs.GetData(), Surface.ExtraUVs.Num() * sizeof(FVector2f));
			}
		}
		return Hash.Finalize().Hash;
	}

	uint64 SurfacesContentFingerprint(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces)
	{
		// Each triangle's hash, seeded with its surface's kind and material, mixed and summed: a sum takes them in any order.
		const auto Mix = [](uint64 Value)
		{
			Value ^= Value >> 31;
			Value *= 0x7FB5D329728EA185ull;
			Value ^= Value >> 27;
			Value *= 0x81DADEF4BC2DD44Dull;
			return Value ^ (Value >> 33);
		};
		uint64 Sum = 0;
		TArray<uint8, TInlineAllocator<512>> Corners;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			FXxHash64Builder Of;
			Of.Update(&Surface.Kind, sizeof(Surface.Kind));
			Of.Update(*Surface.Material, Surface.Material.Len() * sizeof(TCHAR));
			const bool bPlain = Surface.Layout().IsPlain();
			const int32 Channels = bPlain ? 0 : Surface.ExtraUVChannels;
			const bool Has[] = { !bPlain && !Surface.Normals.IsEmpty(), !bPlain && !Surface.Tangents.IsEmpty(), !bPlain && !Surface.Colors.IsEmpty() };
			Of.Update(Has, sizeof(Has));
			Of.Update(&Channels, sizeof(Channels));
			const uint64 Seed = Of.Finalize().Hash;
			const auto Put = [&Corners](const void* Data, const int32 Size)
			{
				Corners.Append(static_cast<const uint8*>(Data), Size);
			};
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				Corners.Reset();
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const int32 Vertex = Surface.Indices[Index + Corner];
					Put(&Surface.Positions[Vertex], sizeof(FVector3f));
					const FVector2f UV = Surface.UVs.IsValidIndex(Vertex) ? Surface.UVs[Vertex] : FVector2f::ZeroVector;
					Put(&UV, sizeof(UV));
					if (Has[0] && Surface.Normals.IsValidIndex(Vertex))
					{
						Put(&Surface.Normals[Vertex], sizeof(FVector3f));
					}
					if (Has[1] && Surface.Tangents.IsValidIndex(Vertex))
					{
						Put(&Surface.Tangents[Vertex], sizeof(FVector4f));
					}
					if (Has[2] && Surface.Colors.IsValidIndex(Vertex))
					{
						Put(&Surface.Colors[Vertex], sizeof(FColor));
					}
					if (Channels > 0 && Surface.ExtraUVs.IsValidIndex((Vertex + 1) * Channels - 1))
					{
						Put(Surface.ExtraUVs.GetData() + Vertex * Channels, Channels * sizeof(FVector2f));
					}
				}
				Sum += Mix(FXxHash64::HashBuffer(Corners.GetData(), Corners.Num()).Hash ^ Seed);
			}
		}
		return Sum;
	}

	double BlockLandHeight(const FDreamCityLayout& Layout, const int32 Block)
	{
		using namespace DreamCityDataPrivate;
		if (!Layout.Blocks.IsValidIndex(Block))
		{
			return -GroundDrop;
		}
		double Sum = 0;
		int32 Samples = 0;
		for (const FDreamCityBlockSide& Side : Layout.Blocks[Block].Sides)
		{
			if (Layout.Network.SubEdges.IsValidIndex(Side.SubEdge))
			{
				for (const FVector& Point : Layout.Network.SubEdges[Side.SubEdge].Points)
				{
					Sum += Point.Z;
					++Samples;
				}
			}
		}
		return (Samples > 0 ? Sum / Samples : 0.0) + Layout.Streets.BlockKerb(Layout.Blocks[Block]) - GroundDrop;
	}

	double OpenGroundHeight(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Ground, const int32 Block, const FVector2D& Point)
	{
		using namespace DreamCityDataPrivate;
		return (Ground.IsSet() ? Ground.At(Point) : BlockLandHeight(Layout, Block)) + SidewalkLift;
	}

	void BakeStreets(const FDreamCityLayout& Layout, TArray<FDreamCitySurfaceMesh>& OutSurfaces, FDreamCityBakeCache* Cache, TArray<FDreamCityOpenCut>* OutCuts)
	{
		using namespace DreamCityDataPrivate;
		// How long each part took, said once the streets are drawn.
		double Lapped = FPlatformTime::Seconds();
		FString Laps;
		const auto Lap = [&Lapped, &Laps](const TCHAR* Part)
		{
			const double Now = FPlatformTime::Seconds();
			Laps += FString::Printf(TEXT("%s%s %.2f"), Laps.IsEmpty() ? TEXT("") : TEXT(", "), Part, Now - Lapped);
			Lapped = Now;
		};
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		const int32 GroundAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Ground);
		const int32 CarriagewayAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Carriageway);
		const int32 SidewalkAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Sidewalk);
		const int32 CrossingAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Crossing);
		const int32 MedianAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Median);
		const int32 MarkingAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Marking);
		const int32 WaterAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Water);
		const int32 WallAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Wall);
		const int32 PlazaAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Plaza);
		const int32 ParkAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Park);
		const int32 ViaductAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Viaduct);
		const int32 TrackbedAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Trackbed);
		const int32 RailAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Rail);
		const int32 RetainingAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Retaining);
		const int32 LampAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Lamp);
		const int32 KerbAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Kerb);
		const int32 GlazingAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Glazing);
		const int32 TunnelAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Tunnel);
		const int32 LiftGlassAt = SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::LiftGlass);
		// The bus lanes' paint, where the city has any.
		const int32 BusLaneAt = Streets.Roads.ContainsByPredicate([](const FDreamCityRoadSurface& Road) { return !Road.LeftBusLane.IsEmpty() || !Road.RightBusLane.IsEmpty(); })
			? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::BusLane) : INDEX_NONE;
		// The bicycle lanes' paint, where the city has any.
		const int32 BikeLaneAt = Streets.Roads.ContainsByPredicate([](const FDreamCityRoadSurface& Road) { return !Road.LeftBikeLane.IsEmpty() || !Road.RightBikeLane.IsEmpty(); })
			? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::BikeLane) : INDEX_NONE;
		// The tactile paving, where the city has any.
		const int32 TactileAt = Streets.Roads.ContainsByPredicate([](const FDreamCityRoadSurface& Road) { return !Road.LeftTactile.IsEmpty() || !Road.RightTactile.IsEmpty(); })
			? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Tactile) : INDEX_NONE;
		// The junctions paved in colour, where the city has any.
		const int32 PavedAt = Streets.Junctions.ContainsByPredicate([](const FDreamCityJunction& Junction) { return Junction.bPaved; })
			? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::ColourPaving) : INDEX_NONE;
		// The humps' dark blocks and their yellow ones, where the city has any.
		const bool bHumps = Streets.Roads.ContainsByPredicate([](const FDreamCityRoadSurface& Road) { return !Road.Humps.IsEmpty(); });
		const int32 HumpAt = bHumps ? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::Hump) : INDEX_NONE;
		const int32 HumpYellowAt = bHumps ? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::HumpYellow) : INDEX_NONE;
		// The piers' panels of light, where the city says so.
		const int32 LightPanelAt = Layout.bPierLights ? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::LightPanel) : INDEX_NONE;
		// The zones hatched: what no traffic crosses of the junctions' faces, the boxes nobody stops in clear of them, and the
		// stops' boxes (DreamCity::Hatching).
		TArray<FDreamCityHatch> Hatches = DreamCity::Hatching::Channels(Layout);
		Hatches.Append(DreamCity::Hatching::KeepClear(Layout, Hatches));
		Hatches.Append(DreamCity::Hatching::StopBoxes(Layout));
		// The yellow paint and the zones hatched, where the city has any.
		const int32 YellowAt = !Hatches.IsEmpty() || Streets.Roads.ContainsByPredicate([](const FDreamCityRoadSurface& Road)
		{
			return Road.Markings.ContainsByPredicate([](const FDreamCityRoadMarking& Line) { return Line.bYellow; });
		}) ? SurfaceFor(OutSurfaces, EDreamCitySurfaceKind::MarkingYellow) : INDEX_NONE;
		FDreamCitySurfaceMesh& Ground = OutSurfaces[GroundAt];
		FDreamCitySurfaceMesh& Carriageway = OutSurfaces[CarriagewayAt];
		FDreamCitySurfaceMesh& Sidewalk = OutSurfaces[SidewalkAt];
		FDreamCitySurfaceMesh& Crossing = OutSurfaces[CrossingAt];
		FDreamCitySurfaceMesh& Median = OutSurfaces[MedianAt];
		FDreamCitySurfaceMesh& Marking = OutSurfaces[MarkingAt];
		FDreamCitySurfaceMesh& Water = OutSurfaces[WaterAt];
		FDreamCitySurfaceMesh& Wall = OutSurfaces[WallAt];
		FDreamCitySurfaceMesh& Plaza = OutSurfaces[PlazaAt];
		FDreamCitySurfaceMesh& Park = OutSurfaces[ParkAt];
		FDreamCitySurfaceMesh& Viaduct = OutSurfaces[ViaductAt];
		FDreamCitySurfaceMesh& Kerbs = OutSurfaces[KerbAt];
		// How high a sidewalk stands above its road: a kerb, or where the city has none, a little.
		const auto WalkLift = [](const double Kerb) { return static_cast<float>(Kerb > 0.0 ? Kerb : SidewalkLift); };

		// The driveways across each road's sidewalks, by road and side, a little wider than each for the flares; and every
		// way out's paving on its lot.
		TMap<int32, TArray<const FDreamCityConnection*>> DrivesOf;
		for (const FDreamCityConnection& Connection : Layout.Connections)
		{
			const int32 Road = Connection.bConnected ? Network.FindSubEdge(Connection.Road) : INDEX_NONE;
			if (Road == INDEX_NONE || !Streets.Roads.IsValidIndex(Road))
			{
				continue;
			}
			AddWayOut(Sidewalk, Connection, WalkLift(Streets.KerbOf(Road, Connection.bRight)));
			if (Connection.Kind == EDreamCityConnectionKind::Vehicle)
			{
				DrivesOf.FindOrAdd(Road * 2 + (Connection.bRight ? 1 : 0)).Add(&Connection);
			}
		}

		Lap(TEXT("hatches and ways out"));
		// The blocks' land, at the mean height of the roads round each, and a kerb above it where they have sidewalks.
		TArray<double> LandZ;
		TArray<double> BlockKerbs;
		for (int32 Block = 0; Block < Layout.Blocks.Num(); ++Block)
		{
			BlockKerbs.Add(Streets.BlockKerb(Layout.Blocks[Block]));
			LandZ.Add(DreamCity::BlockLandHeight(Layout, Block));
		}
		// Drawn without where a sunken road is open to the sky.
		TArray<FPolygon> Cuttings;
		FBox2D CuttingBounds(ForceInit);
		for (TArray<FVector>& Ring : OpenCuts(Layout, LandZ))
		{
			TArray<FVector2D> Plan;
			for (const FVector& Corner : Ring)
			{
				Plan.Emplace(Corner.X, Corner.Y);
			}
			Cuttings.Add(DreamCityGeometry::RingPolygon(Plan));
			CuttingBounds += DreamCityGeometry::PolygonBounds(Cuttings.Last());
			if (OutCuts)
			{
				FDreamCityOpenCut& Cut = OutCuts->AddDefaulted_GetRef();
				Cut.Bounds = FBox2D(Plan);
				Cut.Ring = MoveTemp(Ring);
			}
		}
		// Over the ground the .dct gives, where it gives one, fitted to the streets; else flat, at Z.
		const FDreamCityFittedGround Fitted(Layout);
		const auto FittedAt = [&Fitted](const FVector2D& Point) { return Fitted.At(Point); };
		const double TerrainStep = Layout.Ground.Cell;
		const auto AddLand = [&Cuttings, &CuttingBounds, &Layout, &FittedAt, TerrainStep](FDreamCitySurfaceMesh& Surface, const FPolygon& Land, const double Z, const double Lift)
		{
			const auto Draw = [&Surface, &Layout, &FittedAt, TerrainStep, Z, Lift](const FPolygon& Piece)
			{
				if (Layout.Ground.IsSet())
				{
					AddTerrain(Surface, Piece, TerrainStep, FittedAt, Lift);
				}
				else
				{
					AddFlatLand(Surface, Piece, Z);
				}
			};
			if (Cuttings.IsEmpty() || !CuttingBounds.Intersect(DreamCityGeometry::PolygonBounds(Land)))
			{
				Draw(Land);
				return;
			}
			for (const FPolygon& Kept : DreamCityGeometry::Difference({ Land }, Cuttings))
			{
				Draw(Kept);
			}
		};
		// A block runs to the middles of the roads round it, and round a dead end within it: flat, its land and open ground lie
		// under them. Over ground of its own, or flat a kerb above them, the roads' surfaces and their junctions' are cut out of
		// them, so the land drawn round them never comes up through them.
		TArray<TArray<FPolygon>> RoadShapes;
		RoadShapes.SetNum(Layout.Blocks.Num());
		for (int32 Block = 0; Block < Layout.Blocks.Num(); ++Block)
		{
			if (!Layout.Ground.IsSet() && BlockKerbs[Block] <= 0.0)
			{
				continue;
			}
			TArray<int32> Roads;
			for (const FDreamCityBlockSide& Side : Layout.Blocks[Block].Sides)
			{
				Roads.AddUnique(Side.SubEdge);
			}
			for (const int32 Spike : Layout.Blocks[Block].Spikes)
			{
				Roads.AddUnique(Spike);
			}
			for (const int32 Edge : Roads)
			{
				if (!Streets.Roads.IsValidIndex(Edge) || !Network.SubEdges.IsValidIndex(Edge))
				{
					continue;
				}
				const FDreamCityRoadSurface& Road = Streets.Roads[Edge];
				for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
				{
					if (Strip->Left.Num() >= 2 && Strip->Left.Num() == Strip->Right.Num())
					{
						TArray<FVector2D> Ring;
						for (const FVector& Point : Strip->Left)
						{
							Ring.Add(FVector2D(Point));
						}
						for (int32 Index = Strip->Right.Num() - 1; Index >= 0; --Index)
						{
							Ring.Add(FVector2D(Strip->Right[Index]));
						}
						RoadShapes[Block].Add(DreamCityGeometry::RingPolygon(Ring));
					}
				}
				for (const int32 Node : { Network.SubEdges[Edge].StartNode, Network.SubEdges[Edge].EndNode })
				{
					for (const TArray<FVector2D>& Piece : Streets.NodeSurface(Node))
					{
						RoadShapes[Block].Add(DreamCityGeometry::RingPolygon(Piece));
					}
				}
			}
		}
		// On ground of its own, each lot is a terrace: level at its height, its walls standing where the land round it is
		// higher or lower; and so is each terrace of a park cut into level terraces on a slope (DreamCity::Parks), drawn as the
		// park is. The block's land is drawn round the terraces.
		struct FTerrace
		{
			FPolygon Shape;
			TArray<FVector2D> Ring;
			double Top = 0;
			bool bPark = false;
		};
		TArray<FTerrace> TerraceShapes;
		TMap<FDreamCityId, TArray<int32>> Terraces;
		const FDreamCityParkTerraces ParkTerraces = DreamCity::Parks::Terraces(Layout, Fitted);
		if (Layout.Ground.IsSet())
		{
			TerraceShapes.SetNum(Layout.Lots.Num());
			for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
			{
				const FDreamCityLot& Lot = Layout.Lots[Index];
				const FVector2D Middle = DreamCityGeometry::Centroid(Lot.Polygon);
				// A block reserved whole as open ground is that ground, drawn as it is: no terrace of a lot's.
				const bool bOpen = Lot.Values.Contains(DreamCity::LotValues::Reserved) && (Lot.Use == TEXT("Park") || Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Square"));
				if (!bOpen && Lot.Polygon.Num() >= 3 && Lot.Face.IsValid() && DeckAt(Layout.Decks, FVector(Middle, Lot.BaseZ), 100.0) == INDEX_NONE)
				{
					TerraceShapes[Index] = { DreamCityGeometry::RingPolygon(Lot.Polygon), Lot.Polygon, Lot.BaseZ - GroundDrop, false };
					Terraces.FindOrAdd(Lot.Face).Add(Index);
				}
			}
			for (const FDreamCityParkTerrace& Terrace : ParkTerraces.Terraces)
			{
				Terraces.FindOrAdd(Layout.Parks[Terrace.Park].Block).Add(TerraceShapes.Add({ DreamCityGeometry::RingPolygon(Terrace.Ring), Terrace.Ring, Terrace.Z, true }));
			}
		}
		for (int32 Block = 0; Block < Layout.Blocks.Num(); ++Block)
		{
			const TArray<int32>* Lots = Terraces.Find(Layout.Blocks[Block].Id);
			TArray<FPolygon> Taken;
			for (const int32 Lot : Lots ? *Lots : TArray<int32>())
			{
				Taken.Add(TerraceShapes[Lot].Shape);
			}
			Taken.Append(RoadShapes[Block]);
			// On flat ground, a block whose land and roads are as they were draws the land it drew, taken from the cache.
			FDreamCityBakeCache::FLand* Kept = nullptr;
			bool bLandKept = false;
			if (Cache && !Layout.Ground.IsSet() && !Lots)
			{
				const FDreamCityId Id = Layout.Blocks[Block].Id;
				const uint64 Fingerprint = LandFingerprint(Layout.Blocks[Block], RoadShapes[Block], LandZ[Block], BlockKerbs[Block], Cuttings, CuttingBounds);
				Kept = Cache->Lands.Find(Id);
				bLandKept = Kept && Kept->Fingerprint == Fingerprint;
				if (!bLandKept)
				{
					Kept = &Cache->Lands.FindOrAdd(Id);
					*Kept = FDreamCityBakeCache::FLand();
					Kept->Fingerprint = Fingerprint;
				}
				Kept->Bake = Cache->Bake;
				++(bLandKept ? Cache->LandsKept : Cache->LandsMade);
			}
			FDreamCitySurfaceMesh& Land = Kept ? Kept->Ground : Ground;
			for (int32 Each = 0; !bLandKept && Each < Layout.Blocks[Block].Shape.Num(); ++Each)
			{
				const FDreamCityArea& Area = Layout.Blocks[Block].Shape[Each];
				for (const FPolygon& Piece : Taken.IsEmpty() ? TArray<FPolygon>{ DreamCityGeometry::ToPolygon(Area) } : DreamCityGeometry::Difference({ DreamCityGeometry::ToPolygon(Area) }, Taken))
				{
					AddLand(Land, Piece, LandZ[Block], -GroundDrop);
				}
				// Flat, a kerb above its roads: under them, its land at their height still.
				if (!Layout.Ground.IsSet() && BlockKerbs[Block] > 0.0)
				{
					for (const FPolygon& Under : DreamCityGeometry::Intersection({ DreamCityGeometry::ToPolygon(Area) }, RoadShapes[Block]))
					{
						AddFlatLand(Land, Under, LandZ[Block] - BlockKerbs[Block]);
					}
				}
			}
			if (Kept)
			{
				Ground.Append(Kept->Ground);
			}
			for (const int32 Index : Lots ? *Lots : TArray<int32>())
			{
				const FTerrace& Here = TerraceShapes[Index];
				const double Top = Here.Top;
				AddFlat(Here.bPark ? Park : Ground, Here.Shape, Top);
				// Its walls: along each edge, a piece every TerraceWallStep, from the land or the terrace beyond up to it -- or
				// from it up to the land beyond -- where they part by more than a few centimetres. Between two terraces the
				// higher stands the wall.
				const TArray<FVector2D>& Ring = Here.Ring;
				const bool bCounter = DreamCityGeometry::SignedArea(Ring) > 0;
				const auto Beyond = [&TerraceShapes, Lots, Index, &FittedAt](const FVector2D& Point, int32& OutTerrace)
				{
					OutTerrace = INDEX_NONE;
					for (const int32 Other : *Lots)
					{
						if (Other != Index && DreamCityGeometry::PointInPolygon(Point, TerraceShapes[Other].Shape))
						{
							OutTerrace = Other;
							return TerraceShapes[Other].Top;
						}
					}
					return FittedAt(Point) - GroundDrop;
				};
				FDreamCitySurfaceMesh& Retaining = OutSurfaces[RetainingAt];
				for (int32 Edge = 0; Edge < Ring.Num(); ++Edge)
				{
					const FVector2D A = Ring[Edge];
					const FVector2D B = Ring[(Edge + 1) % Ring.Num()];
					const FVector2D Along = (B - A).GetSafeNormal();
					const FVector2D Outward = bCounter ? FVector2D(Along.Y, -Along.X) : FVector2D(-Along.Y, Along.X);
					// The pieces, each split again where what lies beyond it changes -- another terrace beyond one part of it, the
					// land beyond the rest -- so each part has its wall, or leaves it to the terrace beyond, by itself; and again
					// where what lies just beyond its edge changes, so the land in a gap before a terrace is closed part by part.
					TArray<TPair<FVector2D, FVector2D>> Spans;
					const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / TerraceWallStep));
					for (int32 Piece = 0; Piece < Pieces; ++Piece)
					{
						Spans.Emplace(FMath::Lerp(A, B, double(Piece) / Pieces), FMath::Lerp(A, B, double(Piece + 1) / Pieces));
					}
					for (const double Reach : { TerraceWallReach, TerraceGapLeast })
					{
						const auto BeyondOf = [&Beyond, &Outward, Reach](const FVector2D& Point)
						{
							int32 Terrace = INDEX_NONE;
							Beyond(Point + Outward * Reach, Terrace);
							return Terrace;
						};
						TArray<TPair<FVector2D, FVector2D>> Parts;
						for (const TPair<FVector2D, FVector2D>& Span : Spans)
						{
							const FVector2D P = Span.Key;
							const FVector2D Q = Span.Value;
							const int32 AtP = BeyondOf(P + (Q - P) * 0.01);
							const int32 AtQ = BeyondOf(Q - (Q - P) * 0.01);
							if (AtP == AtQ)
							{
								Parts.Add(Span);
								continue;
							}
							double From = 0.01;
							double To = 0.99;
							while ((To - From) * FVector2D::Distance(P, Q) > TerraceWallSplit)
							{
								const double Middle = (From + To) * 0.5;
								(BeyondOf(FMath::Lerp(P, Q, Middle)) == AtP ? From : To) = Middle;
							}
							const FVector2D Split = FMath::Lerp(P, Q, (From + To) * 0.5);
							Parts.Emplace(P, Split);
							Parts.Emplace(Split, Q);
						}
						Spans = MoveTemp(Parts);
					}
					const auto OutAt = [&Beyond, &Outward](const FVector2D& Point, int32& OutTerrace) { return Beyond(Point + Outward * TerraceWallReach, OutTerrace); };
					// And where what lies beyond climbs past the terrace along a piece -- below it at one end, above it at the
					// other -- split again where it passes, each part walled on its own side.
					for (int32 Each = 0; Each < Spans.Num(); ++Each)
					{
						const FVector2D P = Spans[Each].Key;
						const FVector2D Q = Spans[Each].Value;
						int32 Ignored = INDEX_NONE;
						const double OutP = OutAt(P + (Q - P) * 0.01, Ignored);
						const double OutQ = OutAt(Q - (Q - P) * 0.01, Ignored);
						if ((OutP - Top) * (OutQ - Top) < 0.0 && FMath::Max(FMath::Abs(OutP - Top), FMath::Abs(OutQ - Top)) >= TerraceWallLeast)
						{
							const FVector2D Passes = FMath::Lerp(P, Q, FMath::Clamp((Top - OutP) / (OutQ - OutP), 0.02, 0.98));
							Spans[Each].Value = Passes;
							Spans.Insert(TPair<FVector2D, FVector2D>(Passes, Q), Each + 1);
							++Each;
						}
					}
					for (const TPair<FVector2D, FVector2D>& Span : Spans)
					{
						const FVector2D P = Span.Key;
						const FVector2D Q = Span.Value;
						int32 TerraceP = INDEX_NONE;
						int32 TerraceQ = INDEX_NONE;
						const double OutP = OutAt(P + (Q - P) * 0.01, TerraceP);
						const double OutQ = OutAt(Q - (Q - P) * 0.01, TerraceQ);
						const double Mean = (OutP + OutQ) * 0.5;
						// This one stands a wall here unless the terrace beyond is as high, or higher and stands it.
						const bool bTerraceBeyond = TerraceP != INDEX_NONE || TerraceQ != INDEX_NONE;
						const bool bLevel = FMath::Max(FMath::Abs(Top - OutP), FMath::Abs(Top - OutQ)) < TerraceWallLeast;
						const bool bTheirs = bTerraceBeyond && Mean > Top;
						if (bTerraceBeyond)
						{
							// Land left in a gap before the terrace beyond, narrower than the wall looks across, lies at the
							// ground's height: closed from this one's top up to it -- or down to it -- along this edge where the wall
							// between the two does not stand over it, so it is no shelf open along a wall's foot. Where the two
							// meet there is no gap, nor face.
							const auto EdgeAt = [&Beyond, &Outward, Top](const FVector2D& Point)
							{
								int32 Terrace = INDEX_NONE;
								const double Z = Beyond(Point + Outward * TerraceGapLeast, Terrace);
								return Terrace != INDEX_NONE ? Top : Z;
							};
							const double EdgeP = EdgeAt(P + (Q - P) * 0.01);
							const double EdgeQ = EdgeAt(Q - (Q - P) * 0.01);
							const bool bOwn = !bLevel && !bTheirs;
							if (FMath::Max(EdgeP, EdgeQ) >= Top + TerraceWallLeast)
							{
								const double Foot = bOwn ? Top : Top - TerraceWallFoot;
								Retaining.AddPolygon({ FVector(Q, Foot), FVector(P, Foot), FVector(P, FMath::Max(EdgeP, Top)), FVector(Q, FMath::Max(EdgeQ, Top)) }, FVector(-Outward, 0.0));
							}
							else if (!bOwn && FMath::Min(EdgeP, EdgeQ) <= Top - TerraceWallLeast)
							{
								Retaining.AddPolygon({ FVector(P, FMath::Min(EdgeP, Top) - TerraceWallFoot), FVector(Q, FMath::Min(EdgeQ, Top) - TerraceWallFoot), FVector(Q, Top), FVector(P, Top) }, FVector(Outward, 0.0));
							}
						}
						if (bLevel || bTheirs)
						{
							continue;
						}
						// Facing the lower side.
						const bool bAbove = Top > Mean;
						const FVector Normal(bAbove ? Outward : -Outward, 0.0);
						if (bAbove)
						{
							Retaining.AddPolygon({ FVector(P, FMath::Min(OutP, Top) - TerraceWallFoot), FVector(Q, FMath::Min(OutQ, Top) - TerraceWallFoot), FVector(Q, Top), FVector(P, Top) }, Normal);
						}
						else
						{
							Retaining.AddPolygon({ FVector(Q, Top - TerraceWallFoot), FVector(P, Top - TerraceWallFoot), FVector(P, FMath::Max(OutP, Top)), FVector(Q, FMath::Max(OutQ, Top)) }, Normal);
						}
						// Its coping along its top, on the higher side: its face on, its top and its back, and its ends.
						if (FMath::Abs(Top - Mean) > CopingLeast)
						{
							const FVector2D Back = (bAbove ? -Outward : Outward) * CopingWidth;
							const FVector Up(0.0, 0.0, CopingHeight);
							const FVector WallP(P, bAbove ? Top : FMath::Max(OutP, Top));
							const FVector WallQ(Q, bAbove ? Top : FMath::Max(OutQ, Top));
							// Only as far along it as nothing well below its top lies under its back -- this terrace, another, the
							// land or a road: by a corner where the next wall turns away, or a sharp one of its own, something may,
							// and there it stops short instead of hanging over it.
							const FPolygon& Own = TerraceShapes[Index].Shape;
							const auto Held = [&Beyond, &Own, &P, &Q, &Back, &WallP, &WallQ, Top](const double T)
							{
								const FVector2D Point = FMath::Lerp(P, Q, T) + Back * 0.95;
								int32 Terrace = INDEX_NONE;
								const double Z = DreamCityGeometry::PointInPolygon(Point, Own) ? Top : Beyond(Point, Terrace);
								return Z >= FMath::Lerp(WallP.Z, WallQ.Z, T) - CopingLeast;
							};
							// From where it is not held to where it is, the last place held.
							const auto HeldFrom = [&Held](double Off, double On)
							{
								while (FMath::Abs(On - Off) > 0.01)
								{
									const double Middle = (Off + On) * 0.5;
									(Held(Middle) ? On : Off) = Middle;
								}
								return On;
							};
							const bool bHeldP = Held(0.01);
							const bool bHeldQ = Held(0.99);
							const bool bHeldAnywhere = bHeldP || bHeldQ || Held(0.5);
							if (!bHeldAnywhere)
							{
								continue;
							}
							// And only as far as the wall stands CopingLeast high: where what lies beyond passes the terrace's height,
							// the wall's higher side changes, and the copings either side stop short of it, not meeting across the wall.
							const double HighP = FMath::Abs(Top - OutP);
							const double HighQ = FMath::Abs(Top - OutQ);
							const double Tall = (Top - OutP) * (Top - OutQ) < 0.0 || FMath::Abs(HighQ - HighP) < UE_SMALL_NUMBER ? -1.0 : (CopingLeast - HighP) / (HighQ - HighP);
							const double TallFrom = HighP >= CopingLeast || Tall < 0.0 ? 0.0 : Tall;
							const double TallTo = HighQ >= CopingLeast || Tall < 0.0 ? 1.0 : Tall;
							const double From = FMath::Max(bHeldP ? 0.0 : HeldFrom(0.01, bHeldQ ? 0.99 : 0.5), TallFrom);
							const double To = FMath::Min(bHeldQ ? 1.0 : HeldFrom(0.99, bHeldP ? 0.01 : 0.5), TallTo);
							if (To - From < UE_KINDA_SMALL_NUMBER)
							{
								continue;
							}
							const FVector TopP = FMath::Lerp(WallP, WallQ, From);
							const FVector TopQ = FMath::Lerp(WallP, WallQ, To);
							const FVector In(Back, 0.0);
							Retaining.AddPolygon({ TopP, TopQ, TopQ + Up, TopP + Up }, Normal);
							Retaining.AddPolygon({ TopP + Up, TopQ + Up, TopQ + Up + In, TopP + Up + In }, FVector::UpVector);
							Retaining.AddPolygon({ TopQ + In, TopP + In, TopP + In + Up, TopQ + In + Up }, -Normal);
							Retaining.AddPolygon({ TopP + In, TopP, TopP + Up, TopP + In + Up }, FVector(-Along, 0.0));
							Retaining.AddPolygon({ TopQ, TopQ + In, TopQ + In + Up, TopQ + Up }, FVector(Along, 0.0));
						}
					}
				}
			}
		}

		Lap(TEXT("land"));
		// Back alleys, paved a little above the land of the block they run through.
		for (const FDreamCityArea& Area : Layout.Alleys)
		{
			const FPolygon Alley = DreamCityGeometry::ToPolygon(Area);
			const FVector2D Middle = DreamCityGeometry::Centroid(Area.Outer.Points);
			double Z = -GroundDrop;
			int32 In = INDEX_NONE;
			for (int32 Block = 0; Block < Layout.Blocks.Num(); ++Block)
			{
				if (Layout.Blocks[Block].Shape.ContainsByPredicate([&Middle](const FDreamCityArea& Part) { return DreamCityGeometry::PointInPolygon(Middle, DreamCityGeometry::ToPolygon(Part)); }))
				{
					Z = LandZ[Block];
					In = Block;
					break;
				}
			}
			if (Layout.Ground.IsSet())
			{
				AddTerrain(Sidewalk, Alley, TerrainStep, FittedAt, SidewalkLift);
			}
			else if (In != INDEX_NONE && !RoadShapes[In].IsEmpty())
			{
				// A kerb above the roads it runs out to, and off them.
				for (const FPolygon& Piece : DreamCityGeometry::Difference({ Alley }, RoadShapes[In]))
				{
					AddFlat(Sidewalk, Piece, Z + SidewalkLift);
				}
			}
			else
			{
				AddFlat(Sidewalk, Alley, Z + SidewalkLift);
			}
		}

		// Open public ground, paved or green, a little above the land of the block it lies in, as the alleys are: it shows
		// through nothing, and a grammar's own polygons over it lie above it.
		const auto AddOpenGround = [&Layout, &LandZ, &AddLand, &RoadShapes](FDreamCitySurfaceMesh& Surface, const TArray<FDreamCityOpenArea>& Grounds, const TSet<int32>& Skip)
		{
			for (int32 Index = 0; Index < Grounds.Num(); ++Index)
			{
				// A park cut into terraces is drawn with the lots' terraces.
				if (Skip.Contains(Index))
				{
					continue;
				}
				const FDreamCityOpenArea& Ground = Grounds[Index];
				const int32 Block = Layout.FindBlock(Ground.Block);
				const FPolygon Open = DreamCityGeometry::ToPolygon(Ground.Area);
				const bool bCut = Block != INDEX_NONE && !RoadShapes[Block].IsEmpty();
				for (const FPolygon& Piece : bCut ? DreamCityGeometry::Difference({ Open }, RoadShapes[Block]) : TArray<FPolygon>{ Open })
				{
					AddLand(Surface, Piece, (Block != INDEX_NONE ? LandZ[Block] : -GroundDrop) + SidewalkLift, SidewalkLift);
				}
			}
		};
		AddOpenGround(Plaza, Layout.Plazas, TSet<int32>());
		AddOpenGround(Park, Layout.Parks, ParkTerraces.Terraced);
		// The ways down between the terraces, paved as plazas are, their sides as walls.
		for (const FDreamCityParkWay& Way : ParkTerraces.Ways)
		{
			AddParkWay(Plaza, OutSurfaces[RetainingAt], Way);
		}

		// Rivers and lakes, below the ground; their banks a promenade, at the height of the shore.
		const auto ShoreHeight = [&Network]()
		{
			for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
			{
				if (Parent.Kind == EDreamCityRoadKind::Water && !Parent.Points.IsEmpty())
				{
					return Parent.Points[0].Z;
				}
			}
			return 0.0;
		};
		const double Shore = ShoreHeight();
		for (const FDreamCityArea& Area : Layout.Water)
		{
			AddFlat(Water, DreamCityGeometry::ToPolygon(Area), Shore - WaterDrop);
			// A quay along its edge, from the bank down into the water, facing it.
			const FPolygon Wet = DreamCityGeometry::ToPolygon(Area);
			TArray<const TArray<FVector2D>*> Rings = { &Area.Outer.Points };
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				Rings.Add(&Hole.Points);
			}
			for (const TArray<FVector2D>* Ring : Rings)
			{
				for (int32 Index = 0; Index < Ring->Num(); ++Index)
				{
					const FVector2D& A = (*Ring)[Index];
					const FVector2D& B = (*Ring)[(Index + 1) % Ring->Num()];
					const FVector2D Along = (B - A).GetSafeNormal();
					if (Along.IsNearlyZero())
					{
						continue;
					}
					FVector2D Toward(-Along.Y, Along.X);
					if (!DreamCityGeometry::PointInPolygon((A + B) * 0.5 + Toward * 10.0, Wet))
					{
						Toward = -Toward;
					}
					OutSurfaces[RetainingAt].AddPolygon({ FVector(A, Shore - WaterDrop - QuayFoot), FVector(B, Shore - WaterDrop - QuayFoot), FVector(B, Shore + SidewalkLift),
						FVector(A, Shore + SidewalkLift) }, FVector(Toward, 0.0));
				}
			}
		}
		for (const FDreamCityArea& Area : Layout.Banks)
		{
			AddFlat(Sidewalk, DreamCityGeometry::ToPolygon(Area), Shore + SidewalkLift);
		}

		// Round a city that is a world of its own, its ground carried on past its boundary as far as its outskirts, but where its
		// water lies; and a barrier across each road where it meets the boundary.
		if (Layout.Outskirts > 0)
		{
			TArray<FPolygon> Inside;
			for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
			{
				if (Parent.Kind == EDreamCityRoadKind::Boundary && Parent.Points.Num() >= 3)
				{
					TArray<FVector2D> Ring;
					for (const FVector& Point : Parent.Points)
					{
						Ring.Add(FVector2D(Point));
					}
					Inside.Add(DreamCityGeometry::RingPolygon(Ring));
				}
			}
			TArray<FPolygon> Kept = Inside;
			for (const TArray<FDreamCityArea>* Areas : { &Layout.Water, &Layout.Banks })
			{
				for (const FDreamCityArea& Area : *Areas)
				{
					Kept.Add(DreamCityGeometry::ToPolygon(Area));
				}
			}
			for (const FPolygon& Piece : DreamCityGeometry::Difference(DreamCityGeometry::Offset(Inside, Layout.Outskirts), Kept))
			{
				if (Layout.Ground.IsSet())
				{
					AddTerrain(Ground, Piece, TerrainStep, FittedAt, -GroundDrop);
				}
				else
				{
					AddFlat(Ground, Piece, -GroundDrop);
				}
			}
			for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
			{
				const FDreamCitySubEdge& Sub = Network.SubEdges[Index];
				const FDreamCityRoadSurface& Road = Streets.Roads[Index];
				if (Sub.Layer != 0 || Road.bFoot || Road.Carriageway.Left.Num() < 2 || Road.Carriageway.Right.Num() < 2)
				{
					continue;
				}
				for (const bool bStart : { true, false })
				{
					// A dead end on the boundary: its node's one road, the boundary running by it.
					const int32 Node = bStart ? Sub.StartNode : Sub.EndNode;
					if (!Network.Nodes.IsValidIndex(Node))
					{
						continue;
					}
					int32 Roads = 0;
					bool bEdge = false;
					for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
					{
						const int32 Parent = Network.SubEdges.IsValidIndex(Link.SubEdge) ? Network.SubEdges[Link.SubEdge].ParentIndex : INDEX_NONE;
						const EDreamCityRoadKind Kind = Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Kind : EDreamCityRoadKind::Road;
						bEdge |= Kind == EDreamCityRoadKind::Boundary;
						Roads += Kind == EDreamCityRoadKind::Road ? 1 : 0;
					}
					if (!bEdge || Roads != 1)
					{
						continue;
					}
					// Across it, kerb to kerb and its sidewalks with them, just inside its end.
					const TArray<FVector>& Left = Road.LeftSidewalk.Left.Num() == Road.Carriageway.Left.Num() ? Road.LeftSidewalk.Left : Road.Carriageway.Left;
					const TArray<FVector>& Right = Road.RightSidewalk.Right.Num() == Road.Carriageway.Right.Num() ? Road.RightSidewalk.Right : Road.Carriageway.Right;
					const int32 End = bStart ? 0 : Left.Num() - 1;
					const int32 Next = bStart ? 1 : Left.Num() - 2;
					const FVector2D Inward = FVector2D((Left[Next] + Right[Next]) - (Left[End] + Right[End])).GetSafeNormal() * EdgeBarrierThickness;
					const FVector A = Left[End];
					const FVector B = Right[End];
					const FVector In(Inward, 0.0);
					const FVector Up(0.0, 0.0, EdgeBarrierHeight);
					const FVector2D Across = FVector2D(B - A).GetSafeNormal();
					FDreamCitySurfaceMesh& Barrier = Viaduct;
					Barrier.AddPolygon({ A, B, B + Up, A + Up }, FVector(-Inward.GetSafeNormal(), 0.0));
					Barrier.AddPolygon({ B + In, A + In, A + In + Up, B + In + Up }, FVector(Inward.GetSafeNormal(), 0.0));
					Barrier.AddPolygon({ A + Up, B + Up, B + In + Up, A + In + Up }, FVector::UpVector);
					Barrier.AddPolygon({ A, A + In, A + In + Up, A + Up }, FVector(-Across, 0.0));
					Barrier.AddPolygon({ B + In, B, B + Up, B + In + Up }, FVector(Across, 0.0));
				}
			}
		}

		// Town walls: a top at their height and a face down every side of them to below the ground; or, where a grammar
		// builds a wall, the ground under it.
		for (const FDreamCityWallPiece& Piece : Layout.Walls)
		{
			const FPolygon Polygon = DreamCityGeometry::ToPolygon(Piece.Area);
			if (Piece.Height <= 0)
			{
				AddFlat(Wall, Polygon, Piece.BaseZ + SidewalkLift);
				continue;
			}
			AddFlat(Wall, Polygon, Piece.BaseZ + Piece.Height);
			TArray<const TArray<FVector2D>*> Rings = { &Piece.Area.Outer.Points };
			for (const FDreamCityRing& Hole : Piece.Area.Holes)
			{
				Rings.Add(&Hole.Points);
			}
			const double Bottom = Piece.BaseZ - GroundDrop - WallFoot;
			const double Top = Piece.BaseZ + Piece.Height;
			for (const TArray<FVector2D>* Ring : Rings)
			{
				// The wall lies to the left of each edge of its outline and of its holes, so out is to the right.
				for (int32 Index = 0; Index < Ring->Num(); ++Index)
				{
					const FVector2D& A = (*Ring)[Index];
					const FVector2D& B = (*Ring)[(Index + 1) % Ring->Num()];
					const FVector2D Along = (B - A).GetSafeNormal();
					if (Along.IsNearlyZero())
					{
						continue;
					}
					Wall.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, FVector(Along.Y, -Along.X, 0.0));
				}
			}
		}

		Lap(TEXT("alleys, open ground, water, outskirts, walls"));
		// How many crossings' ends the kerb is dropped at, and how many a driveway already dropped it at, said once a bake.
		int32 CrossingDrops = 0;
		int32 CrossingShared = 0;
		// The roads between their junctions; a way for people on foot paved, in steps where it climbs steeply. Each sidewalk a
		// kerb above its carriageway, the kerb's face along the carriageway's edge.
		for (int32 Index = 0; Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCityRoadSurface& Road = Streets.Roads[Index];
			if (Road.bFoot)
			{
				AddSteps(Sidewalk, Road.Carriageway, SidewalkLift, Layout.Ground.IsSet() ? TFunction<double(const FVector2D&)>(FittedAt) : nullptr);
			}
			else
			{
				AddCarriageway(Carriageway, Road.Carriageway, 0.0f);
			}
			const double LeftKerb = Streets.KerbOf(Index, false);
			const double RightKerb = Streets.KerbOf(Index, true);
			// Each sidewalk, dropped where a driveway crosses it and where a crossing meets it, and its kerb's face left out there.
			const auto DropsOn = [&DrivesOf, &Road, &Streets, Index, &CrossingDrops, &CrossingShared](const bool bRight, TArray<FDrop>& OutDrops, TArray<TArray<FVector2D>>& OutRings)
			{
				const TArray<const FDreamCityConnection*>* Drives = DrivesOf.Find(Index * 2 + (bRight ? 1 : 0));
				const FDreamCityRoadStrip& Walk = bRight ? Road.RightSidewalk : Road.LeftSidewalk;
				const TArray<FVector>& Kerb = bRight ? Walk.Left : Walk.Right;
				const TArray<FVector>& Line = bRight ? Walk.Right : Walk.Left;
				TArray<FBox2D> Taken;
				for (int32 Drive = 0; Drives && !Walk.IsEmpty() && Drive < Drives->Num(); ++Drive)
				{
					OutDrops.Add(DropOf(*(*Drives)[Drive], Kerb, Line));
					// The kerb is cut a little past the carriageway's edge, so its face along it is surely within.
					OutRings.Add(DreamCity::Connections::Strip((*Drives)[Drive]->StreetLine, (*Drives)[Drive]->To, (*Drives)[Drive]->Width + 2.0 * DriveFlare, 50.0));
					Taken.Add(FBox2D(OutRings.Last()));
				}
				// Each crossing's end on this side, its kerb dropped across the crossing's width -- but where a driveway already
				// drops it there, which one drop does for both.
				const auto CrossingEnd = [&](const FDreamCityRoadStrip& Zebra)
				{
					const TArray<FVector>& End = bRight ? Zebra.Right : Zebra.Left;
					if (Walk.IsEmpty() || Zebra.IsEmpty() || End.Num() < 2 || Streets.KerbOf(Index, bRight) <= DroppedKerb)
					{
						return;
					}
					const TOptional<FDrop> Dropped = DropAcross(FVector2D(End[0]), FVector2D(End.Last()), Kerb, Line);
					if (!Dropped.IsSet())
					{
						return;
					}
					const FDrop& Drop = Dropped.GetValue();
					const FVector2D Middle = (Drop.Inner[1] + Drop.Inner[2]) * 0.5;
					const FVector2D Street = (Drop.Outer[1] + Drop.Outer[2]) * 0.5;
					TArray<FVector2D> Ring = DreamCity::Connections::Strip(FVector(Street, 0.0), FVector(Middle, 0.0),
						FVector2D::Distance(Drop.Inner[0], Drop.Inner[3]), 50.0);
					const FBox2D Box(Ring);
					if (Taken.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); }))
					{
						++CrossingShared;
						return;
					}
					++CrossingDrops;
					OutDrops.Add(Drop);
					OutRings.Add(MoveTemp(Ring));
					Taken.Add(Box);
				};
				CrossingEnd(Road.StartCrossing);
				CrossingEnd(Road.EndCrossing);
				for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
				{
					CrossingEnd(Mid);
				}
				return !OutDrops.IsEmpty();
			};
			TArray<FDrop> LeftDrops;
			TArray<FDrop> RightDrops;
			TArray<TArray<FVector2D>> LeftDrives;
			TArray<TArray<FVector2D>> RightDrives;
			if (DropsOn(false, LeftDrops, LeftDrives))
			{
				AddDroppedStrip(Sidewalk, Kerbs, Road.LeftSidewalk, WalkLift(LeftKerb), Road.LeftSidewalk.Right, Road.LeftSidewalk.Left, LeftDrops);
				for (const TArray<FVector>& Piece : OutsideOf(Road.Carriageway.Left, LeftDrives))
				{
					AddKerbFace(Kerbs, Piece, LeftKerb, 1.0);
				}
			}
			else
			{
				AddStrip(Sidewalk, Road.LeftSidewalk, WalkLift(LeftKerb));
				AddKerbFace(Kerbs, Road.Carriageway.Left, LeftKerb, 1.0);
			}
			if (DropsOn(true, RightDrops, RightDrives))
			{
				AddDroppedStrip(Sidewalk, Kerbs, Road.RightSidewalk, WalkLift(RightKerb), Road.RightSidewalk.Left, Road.RightSidewalk.Right, RightDrops);
				for (const TArray<FVector>& Piece : OutsideOf(Road.Carriageway.Right, RightDrives))
				{
					AddKerbFace(Kerbs, Piece, RightKerb, -1.0);
				}
			}
			else
			{
				AddStrip(Sidewalk, Road.RightSidewalk, WalkLift(RightKerb));
				AddKerbFace(Kerbs, Road.Carriageway.Right, RightKerb, -1.0);
			}
			// Tactile paving on each sidewalk, but over a driveway, where the sidewalk drops.
			for (int32 Side = 0; TactileAt != INDEX_NONE && Side < 2; ++Side)
			{
				for (const FDreamCityRoadStrip& Strip : Side == 0 ? Road.LeftTactile : Road.RightTactile)
				{
					AddStripOutside(OutSurfaces[TactileAt], Strip, WalkLift(Side == 0 ? LeftKerb : RightKerb) + TactileLift, Side == 0 ? LeftDrives : RightDrives);
				}
			}
			AddZebra(Crossing, Road.StartCrossing);
			AddZebra(Crossing, Road.EndCrossing);
			for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
			{
				AddZebra(Crossing, Mid);
			}
			for (const FDreamCityRoadStrip& Piece : Road.Median)
			{
				AddStrip(Median, Piece, 0.0f);
			}
			for (const TArray<FDreamCityRoadStrip>* Lane : { &Road.LeftBusLane, &Road.RightBusLane })
			{
				for (int32 Piece = 0; BusLaneAt != INDEX_NONE && Piece < Lane->Num(); ++Piece)
				{
					AddStrip(OutSurfaces[BusLaneAt], (*Lane)[Piece], 0.0f);
				}
			}
			for (const TArray<FDreamCityRoadStrip>* Lane : { &Road.LeftBikeLane, &Road.RightBikeLane })
			{
				for (int32 Piece = 0; BikeLaneAt != INDEX_NONE && Piece < Lane->Num(); ++Piece)
				{
					AddStrip(OutSurfaces[BikeLaneAt], (*Lane)[Piece], 0.0f);
				}
			}
			for (const FDreamCityRoadMarking& Line : Road.Markings)
			{
				AddLine(Line.bYellow && YellowAt != INDEX_NONE ? OutSurfaces[YellowAt] : Marking, Line.Points);
			}
			for (const FDreamCityRoadStrip& Hump : Road.Humps)
			{
				AddHump(OutSurfaces[HumpYellowAt], OutSurfaces[HumpAt], Hump, OnCarriagewayLift);
			}
		}
		// Flat, where a block stands a kerb above a road with no sidewalk on its side, its land meets the carriageway: a kerb's
		// face there too. Over ground of its own the land is fitted to the carriageway's edge, and meets it.
		for (int32 Block = 0; !Layout.Ground.IsSet() && Block < Layout.Blocks.Num(); ++Block)
		{
			if (BlockKerbs[Block] <= 0.0)
			{
				continue;
			}
			TArray<FDreamCityBlockSide> Sides = Layout.Blocks[Block].Sides;
			for (const int32 Spike : Layout.Blocks[Block].Spikes)
			{
				for (const bool bRight : { false, true })
				{
					FDreamCityBlockSide& Both = Sides.AddDefaulted_GetRef();
					Both.SubEdge = Spike;
					Both.bRight = bRight;
				}
			}
			for (const FDreamCityBlockSide& Side : Sides)
			{
				if (Streets.Roads.IsValidIndex(Side.SubEdge) && Streets.KerbOf(Side.SubEdge, Side.bRight) <= 0.0)
				{
					const FDreamCityRoadStrip& Edge = Streets.Roads[Side.SubEdge].Carriageway;
					AddKerbFace(Kerbs, Side.bRight ? Edge.Right : Edge.Left, BlockKerbs[Block], Side.bRight ? -1.0 : 1.0);
				}
			}
		}
		Lap(TEXT("roads"));
		if (CrossingDrops + CrossingShared > 0)
		{
			UE_LOG(LogDreamCity, Display, TEXT("Dropped the kerb at %d crossings' ends; %d more a driveway drops it at already"), CrossingDrops, CrossingShared);
		}
		// Which ways each lane coming into a junction goes on, and where those turning across the oncoming go through it.
		AddTurnArrows(Marking, Layout);
		for (const FDreamCityGuideLine& Guide : DreamCity::Guides::GuideLines(Layout))
		{
			for (const TArray<FVector>& Dash : DreamCity::Guides::Dashes(Guide.Points))
			{
				AddLine(Marking, Dash);
			}
		}

		// Flat, the blocks that stand a kerb above their roads, for the corners of junctions with no sidewalk round them.
		TArray<TPair<FPolygon, double>> RaisedLand;
		TArray<FBox2D> RaisedBounds;
		for (int32 Block = 0; !Layout.Ground.IsSet() && Block < Layout.Blocks.Num(); ++Block)
		{
			for (const FDreamCityArea& Area : BlockKerbs[Block] > 0.0 ? Layout.Blocks[Block].Shape : TArray<FDreamCityArea>())
			{
				RaisedLand.Emplace(DreamCityGeometry::ToPolygon(Area), BlockKerbs[Block]);
				RaisedBounds.Add(DreamCityGeometry::PolygonBounds(RaisedLand.Last().Key));
			}
		}
		const auto RaisedAt = [&RaisedLand, &RaisedBounds](const FVector2D& Point)
		{
			for (int32 Index = 0; Index < RaisedLand.Num(); ++Index)
			{
				if (RaisedBounds[Index].IsInside(Point) && DreamCityGeometry::PointInPolygon(Point, RaisedLand[Index].Key))
				{
					return RaisedLand[Index].Value;
				}
			}
			return 0.0;
		};

		Lap(TEXT("arrows and kerbs"));
		// The gores where roads part (DreamCity::Gores), paved as their carriageways are and painted. One on a deck lies at the
		// decks' height, its slab under it (BakeViaducts); one on the ground over the land there, a block's that stands a kerb
		// above its roads at that height.
		for (const FDreamCityGore& Gore : DreamCity::Gores(Layout))
		{
			const TArray<FVector> Middle = Gore.Middle();
			const double Lift = Gore.bDecked ? 0.0 : OnCarriagewayLift + RaisedAt(FVector2D(Middle[Middle.Num() / 2]));
			AddGore(Carriageway, Marking, Gore, Lift);
		}

		// The zones hatched: on a junction's face at its heights, a stop's box on its lane.
		for (const FDreamCityHatch& Hatch : Hatches)
		{
			if (Network.Nodes.IsValidIndex(Hatch.Node))
			{
				const double Z = Network.Nodes[Hatch.Node].Position.Z;
				AddHatch(OutSurfaces[YellowAt], Hatch, [&Streets, &Hatch, Z](const FVector2D& Point) { return Streets.FaceHeight(Hatch.Node, Z, Point); });
			}
			else
			{
				AddHatch(OutSurfaces[YellowAt], Hatch, [&Hatch](const FVector2D& Point) { return Hatch.HeightAlong(Point); });
			}
		}

		Lap(TEXT("gores and hatches"));
		// Junctions meet the actual cuts of their roads, including slopes and terrain crossfalls.
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			const double Z = Network.Nodes[Node].Position.Z;
			const TArray<FVector> Cuts = JunctionCuts(Layout, Node);
			// What a corner's sidewalk keeps off: the face, and the surfaces of the roads that meet there.
			TArray<FPolygon> Clips;
			if (Junction.Polygon.Num() >= 3)
			{
				Clips.Add(DreamCityGeometry::RingPolygon(Junction.Polygon));
			}
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				for (const TArray<FVector2D>& Surface : Streets.RoadSurface(Link.SubEdge))
				{
					Clips.Add(DreamCityGeometry::RingPolygon(Surface));
				}
			}
			// Its face on its plane, leaning where it leans with the ground.
			const auto FaceAt = [&Streets, Node, Z](const FVector2D& Point) { return Streets.FaceHeight(Node, Z, Point); };
			// Where ways for people on foot alone meet, the face is paved as they are, and its corners not raised.
			bool bFootOnly = !Network.Nodes[Node].Links.IsEmpty();
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				bFootOnly &= Streets.Roads.IsValidIndex(Link.SubEdge) && Streets.Roads[Link.SubEdge].bFoot;
			}
			const double CornerKerb = Streets.CornerKerb(Network, Node);
			const float CornerLift = WalkLift(CornerKerb);
			const auto AddJunction = [&Junction, &Cuts, &FaceAt, &Clips, CornerLift](FDreamCitySurfaceMesh& IntoCarriageway, FDreamCitySurfaceMesh& IntoSidewalk)
			{
				// Where ramps meet a freeway, their tapers, and nothing round the corners: the freeway runs on through.
				if (Junction.bMerge)
				{
					for (int32 Index = 0; Index < Junction.Tapers.Num(); ++Index)
					{
						// Each corner at the freeway's height where it lies, once fitted.
						const TArray<FVector2D>& Taper = Junction.Tapers[Index];
						TArray<FVector> Corners;
						if (Junction.TaperHeights.IsValidIndex(Index) && Junction.TaperHeights[Index].Num() == Taper.Num())
						{
							for (int32 Corner = 0; Corner < Taper.Num(); ++Corner)
							{
								Corners.Emplace(Taper[Corner], Junction.TaperHeights[Index][Corner]);
							}
						}
						AddGradedRing(IntoCarriageway, Taper, Corners.IsEmpty() ? TConstArrayView<FVector>(Cuts) : TConstArrayView<FVector>(Corners), FaceAt, 0.0);
					}
					return;
				}
				AddGradedRing(IntoCarriageway, Junction.Polygon, Cuts, FaceAt, 0.0);
				for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
				{
					TArray<FVector2D> Ring = Junction.Kerbs[Corner];
					for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
					{
						Ring.Add(Junction.StreetLines[Corner][Index]);
					}
					AddGradedRing(IntoSidewalk, Ring, Cuts, FaceAt, CornerLift, Clips);
				}
			};
			// The kerbs round its corners: a kerb's face along each, facing the face, where a sidewalk stands round the corner
			// above it -- or flat, where the block beyond it does.
			for (int32 Corner = 0; CornerKerb > 0.0 && !Junction.bMerge && Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
			{
				const TArray<FVector2D>& Kerb = Junction.Kerbs[Corner];
				// The face, Clips' first, where it has one.
				if (Kerb.Num() < 2 || Junction.Polygon.Num() < 3)
				{
					continue;
				}
				TArray<FVector2D> Ring = Kerb;
				for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
				{
					Ring.Add(Junction.StreetLines[Corner][Index]);
				}
				// Which side of it the face lies on, by its longest piece.
				int32 Longest = 0;
				for (int32 Index = 1; Index + 1 < Kerb.Num(); ++Index)
				{
					Longest = FVector2D::DistSquared(Kerb[Index], Kerb[Index + 1]) > FVector2D::DistSquared(Kerb[Longest], Kerb[Longest + 1]) ? Index : Longest;
				}
				const FVector2D Along = (Kerb[Longest + 1] - Kerb[Longest]).GetSafeNormal();
				const FVector2D Middle = (Kerb[Longest] + Kerb[Longest + 1]) * 0.5;
				const FVector2D Right(-Along.Y, Along.X);
				const double Toward = DreamCityGeometry::PointInPolygon(Middle + Right * CornerProbe, Clips[0]) ? 1.0 : -1.0;
				const double Height = FMath::Abs(DreamCityGeometry::SignedArea(Ring)) > CornerLeast ? CornerKerb : RaisedAt(Middle - Right * (Toward * CornerProbe));
				if (Height <= 0.0)
				{
					continue;
				}
				const TArray<double> Heights = DreamCity::GradedRingHeights(Ring, Cuts, FaceAt);
				TArray<FVector> Line;
				for (int32 Index = 0; Index < Kerb.Num(); ++Index)
				{
					Line.Emplace(Kerb[Index], Heights[Index]);
				}
				AddKerbFace(Kerbs, Line, Height, Toward);
			}
			FDreamCitySurfaceMesh& Face = bFootOnly ? Sidewalk : Junction.bPaved && PavedAt != INDEX_NONE ? OutSurfaces[PavedAt] : Carriageway;
			if (!Cache)
			{
				AddJunction(Face, Sidewalk);
				continue;
			}

			// A junction whose face, kerbs, street lines, height and cuts are as they were makes the same triangles, at
			// indices counted from its own first vertex.
			const uint64 Fingerprint = JunctionFingerprint(Junction, Z, CornerLift, Cuts, Clips);
			FDreamCityBakeCache::FJunction* Kept = Cache->Junctions.Find(Network.Nodes[Node].Id);
			if (Kept && Kept->Fingerprint == Fingerprint)
			{
				++Cache->JunctionsKept;
			}
			else
			{
				Kept = &Cache->Junctions.FindOrAdd(Network.Nodes[Node].Id);
				*Kept = FDreamCityBakeCache::FJunction();
				Kept->Fingerprint = Fingerprint;
				AddJunction(Kept->Carriageway, Kept->Sidewalk);
				++Cache->JunctionsMade;
			}
			Kept->Bake = Cache->Bake;
			Face.Append(Kept->Carriageway);
			Sidewalk.Append(Kept->Sidewalk);
		}

		Lap(TEXT("junctions"));
		// What holds the raised roads and the decks up, over the land drawn under them; and the raised rail lines, theirs with
		// them. What the sunken roads run between.
		BakeViaducts(Layout, LandZ, Viaduct);
		BakeDecks(Layout, LandZ, Viaduct);
		if (LightPanelAt != INDEX_NONE)
		{
			DreamCity::BakePierLights(Layout, LandZ, OutSurfaces[LightPanelAt]);
		}
		// The walkways floored on to the buildings that open onto them, across what they stand back.
		AddWalkwayFronts(Sidewalk, Viaduct, WalkwayFronts(Layout));
		// A deck's floor is paved as a plaza is, and so is a bridge's between buildings, its slab and roof as a viaduct's.
		for (const FDreamCityDeck& Deck : Layout.Decks)
		{
			if (Deck.Outline.Num() >= 3)
			{
				AddFlat(Plaza, DreamCityGeometry::RingPolygon(Deck.Outline), Deck.Z);
			}
		}
		DreamCity::BakeSkybridges(Layout.Skybridges, Viaduct, Plaza, OutSurfaces[GlazingAt]);
		DreamCity::BakeLifts(Layout.Lifts, Viaduct, OutSurfaces[LiftGlassAt], OutSurfaces[TunnelAt]);
		BakeRails(Layout, LandZ, { Viaduct, OutSurfaces[TrackbedAt], OutSurfaces[RailAt], Sidewalk, OutSurfaces[TunnelAt], OutSurfaces[LampAt] });
		BakeTunnels(Layout, LandZ, OutSurfaces[TunnelAt], &OutSurfaces[LampAt]);
		DreamCity::BakeThrough(Layout.Lots, OutSurfaces[TunnelAt], OutSurfaces[LampAt]);
		// How far the carriageways are from their kerbs, at every vertex they have: a junction's face, a gore's, a junction paved
		// in colour, far from any, no fallen leaves gathering on it.
		PadKerbUVs(Carriageway);
		if (PavedAt != INDEX_NONE)
		{
			PadKerbUVs(OutSurfaces[PavedAt]);
		}
		OutSurfaces.RemoveAll([](const FDreamCitySurfaceMesh& Surface) { return Surface.Indices.IsEmpty(); });
		Lap(TEXT("raised and sunken"));
		UE_LOG(LogDreamCity, Display, TEXT("Drew the streets: %s"), *Laps);
	}
}
