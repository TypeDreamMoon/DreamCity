// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFar.h"

#include "Algo/Reverse.h"
#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityData.h"
#include "DreamCityFarResident.h"
#include "DreamCityTransit.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityKit.h"
#include "DreamCityNavMarks.h"
#include "DreamCityPolygon.h"
#include "IndexTypes.h"
#include "VectorTypes.h"

namespace DreamCityFarPrivate
{
	double Cross(const FVector2D& O, const FVector2D& A, const FVector2D& B)
	{
		return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X);
	}

	/** The convex hull, counter-clockwise (Andrew's monotone chain). */
	TArray<FVector2D> HullOf(TConstArrayView<FVector2D> Points)
	{
		TArray<FVector2D> Sorted(Points.GetData(), Points.Num());
		Sorted.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		if (Sorted.Num() < 3)
		{
			return Sorted;
		}
		TArray<FVector2D> Hull;
		Hull.SetNum(2 * Sorted.Num());
		int32 Count = 0;
		for (const FVector2D& Point : Sorted)
		{
			while (Count >= 2 && Cross(Hull[Count - 2], Hull[Count - 1], Point) <= 0.0)
			{
				--Count;
			}
			Hull[Count++] = Point;
		}
		for (int32 Index = Sorted.Num() - 2, Lower = Count + 1; Index >= 0; --Index)
		{
			while (Count >= Lower && Cross(Hull[Count - 2], Hull[Count - 1], Sorted[Index]) <= 0.0)
			{
				--Count;
			}
			Hull[Count++] = Sorted[Index];
		}
		Hull.SetNum(Count - 1);
		return Hull;
	}

	/** How far a point is from a polygon's inside: 0 within it, else the distance to its nearest edge. */
	double DistanceOut(const FVector2D& Point, TConstArrayView<FVector2D> Polygon)
	{
		if (DreamCity::Polygon::Contains(Polygon, Point))
		{
			return 0.0;
		}
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Best;
	}

	/** A polygon's convex pieces, each counter-clockwise: the triangles it is cut into, joined while they stay convex. */
	TArray<TArray<FVector2D>> ConvexPiecesOf(TConstArrayView<FVector2D> Polygon)
	{
		TArray<FVector2d> Flat;
		for (const FVector2D& Point : Polygon)
		{
			Flat.Emplace(Point.X, Point.Y);
		}
		TArray<UE::Geometry::FIndex3i> Triangles;
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		TArray<FVector> Corners;
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVector2d& At = Flat[Triangle[Corner]];
				Corners.Add(FVector(At.X, At.Y, 0.0));
			}
		}
		TArray<TArray<FVector>> Pieces3;
		DreamCity::Navigation::ConvexPieces(Corners, Pieces3);
		TArray<TArray<FVector2D>> Out;
		for (const TArray<FVector>& Piece : Pieces3)
		{
			TArray<FVector2D>& Into = Out.AddDefaulted_GetRef();
			for (const FVector& Point : Piece)
			{
				Into.Add(FVector2D(Point));
			}
		}
		return Out;
	}
}

namespace DreamCity::Far
{
	EDreamCityFarGroundKind GroundKindOf(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::BusLane:
		case EDreamCitySurfaceKind::BikeLane:
		case EDreamCitySurfaceKind::Crossing:
		case EDreamCitySurfaceKind::Hump:
		case EDreamCitySurfaceKind::Viaduct:
			return EDreamCityFarGroundKind::Road;
		case EDreamCitySurfaceKind::Sidewalk:
		case EDreamCitySurfaceKind::Plaza:
		case EDreamCitySurfaceKind::ColourPaving:
		case EDreamCitySurfaceKind::Tactile:
		case EDreamCitySurfaceKind::Median:
			return EDreamCityFarGroundKind::Walk;
		case EDreamCitySurfaceKind::Park:
			return EDreamCityFarGroundKind::Green;
		case EDreamCitySurfaceKind::Water:
			return EDreamCityFarGroundKind::Water;
		case EDreamCitySurfaceKind::Trackbed:
			return EDreamCityFarGroundKind::Track;
		case EDreamCitySurfaceKind::Ground:
			return EDreamCityFarGroundKind::Earth;
		default:
			return EDreamCityFarGroundKind::None;
		}
	}

	FDreamCityFarGround GroundOf(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox2D& Bounds, const double InStep)
	{
		return GroundOf(Surfaces, Bounds, InStep, {});
	}

	FDreamCityFarGround GroundOf(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox2D& Bounds, const double InStep, const TConstArrayView<FDreamCityRail> RaisedLines)
	{
		FDreamCityFarGround Out;
		if (!Bounds.bIsValid || InStep <= 0.0)
		{
			return Out;
		}
		const FVector2D Size = Bounds.GetSize();
		const double Step = FMath::Max(InStep, FMath::Max(Size.X, Size.Y) / MostGroundSide);
		Out.Origin = Bounds.Min;
		Out.Step = Step;
		Out.Width = FMath::Max(1, FMath::CeilToInt32(Size.X / Step));
		Out.Height = FMath::Max(1, FMath::CeilToInt32(Size.Y / Step));
		const int32 Columns = Out.Width + 1;
		TArray<float> Corners;
		Corners.Init(TNumericLimits<float>::Lowest(), Columns * (Out.Height + 1));
		TArray<float> Middles;
		Middles.Init(TNumericLimits<float>::Lowest(), Out.Width * Out.Height);
		Out.Kinds.Init(static_cast<uint8>(EDreamCityFarGroundKind::None), Out.Width * Out.Height);

		// Each ground triangle, laid on the grid's samples under it: the corners at whole steps, the middles at half ones.
		const auto Lay = [&](const FVector3f& A, const FVector3f& B, const FVector3f& C, const EDreamCityFarGroundKind Kind)
		{
			const FVector2D P0(FVector2D(A.X, A.Y) - Out.Origin);
			const FVector2D P1(FVector2D(B.X, B.Y) - Out.Origin);
			const FVector2D P2(FVector2D(C.X, C.Y) - Out.Origin);
			const double Area = (P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X);
			if (FMath::Abs(Area) < 1.0)
			{
				return;
			}
			const auto Weights = [&](const FVector2D& P, double& W0, double& W1, double& W2)
			{
				W0 = ((P1.X - P.X) * (P2.Y - P.Y) - (P1.Y - P.Y) * (P2.X - P.X)) / Area;
				W1 = ((P2.X - P.X) * (P0.Y - P.Y) - (P2.Y - P.Y) * (P0.X - P.X)) / Area;
				W2 = 1.0 - W0 - W1;
				return W0 >= -1e-6 && W1 >= -1e-6 && W2 >= -1e-6;
			};
			const FVector2D Min = FVector2D::Min(P0, FVector2D::Min(P1, P2)) / Step;
			const FVector2D Max = FVector2D::Max(P0, FVector2D::Max(P1, P2)) / Step;
			// Corners.
			for (int32 Y = FMath::Max(0, FMath::CeilToInt32(Min.Y)); Y <= FMath::Min(Out.Height, FMath::FloorToInt32(Max.Y)); ++Y)
			{
				for (int32 X = FMath::Max(0, FMath::CeilToInt32(Min.X)); X <= FMath::Min(Out.Width, FMath::FloorToInt32(Max.X)); ++X)
				{
					double W0, W1, W2;
					if (Weights(FVector2D(X, Y) * Step, W0, W1, W2))
					{
						float& Z = Corners[Y * Columns + X];
						Z = FMath::Max(Z, static_cast<float>(A.Z * W0 + B.Z * W1 + C.Z * W2));
					}
				}
			}
			// Middles: what the topmost ground there is.
			for (int32 Y = FMath::Max(0, FMath::CeilToInt32(Min.Y - 0.5)); Y <= FMath::Min(Out.Height - 1, FMath::FloorToInt32(Max.Y - 0.5)); ++Y)
			{
				for (int32 X = FMath::Max(0, FMath::CeilToInt32(Min.X - 0.5)); X <= FMath::Min(Out.Width - 1, FMath::FloorToInt32(Max.X - 0.5)); ++X)
				{
					double W0, W1, W2;
					if (Weights((FVector2D(X, Y) + 0.5) * Step, W0, W1, W2))
					{
						const float Z = static_cast<float>(A.Z * W0 + B.Z * W1 + C.Z * W2);
						float& Top = Middles[Y * Out.Width + X];
						if (Z > Top)
						{
							Top = Z;
							Out.Kinds[Y * Out.Width + X] = static_cast<uint8>(Kind);
						}
					}
				}
			}
		};
		// What is of a raised line left out: drawn as it is, over the land under it.
		const FRaisedLines Raised(RaisedLines);
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			const EDreamCityFarGroundKind Kind = GroundKindOf(Surface.Kind);
			if (Kind == EDreamCityFarGroundKind::None)
			{
				continue;
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector3f& A = Surface.Positions[Surface.Indices[Index]];
				const FVector3f& B = Surface.Positions[Surface.Indices[Index + 1]];
				const FVector3f& C = Surface.Positions[Surface.Indices[Index + 2]];
				if (!Raised.IsEmpty() && Raised.Holds(Surface.Kind, FVector(A + B + C) / 3.0))
				{
					continue;
				}
				Lay(A, B, C, Kind);
			}
		}

		// A corner no ground covers: as high as the nearest that some covers, spread out a ring at a time.
		TArray<int32> Ring;
		for (int32 Index = 0; Index < Corners.Num(); ++Index)
		{
			if (Corners[Index] != TNumericLimits<float>::Lowest())
			{
				Ring.Add(Index);
			}
		}
		if (Ring.IsEmpty())
		{
			Corners.Init(0.0f, Corners.Num());
		}
		TArray<int32> Next;
		while (!Ring.IsEmpty())
		{
			Next.Reset();
			for (const int32 Index : Ring)
			{
				const int32 X = Index % Columns;
				const int32 Y = Index / Columns;
				const FIntPoint Around[] = { { X - 1, Y }, { X + 1, Y }, { X, Y - 1 }, { X, Y + 1 } };
				for (const FIntPoint& Each : Around)
				{
					if (Each.X >= 0 && Each.Y >= 0 && Each.X < Columns && Each.Y <= Out.Height && Corners[Each.Y * Columns + Each.X] == TNumericLimits<float>::Lowest())
					{
						Corners[Each.Y * Columns + Each.X] = Corners[Index];
						Next.Add(Each.Y * Columns + Each.X);
					}
				}
			}
			Swap(Ring, Next);
		}
		Out.Heights = MoveTemp(Corners);
		return Out;
	}

	void FFootprintBox::Corners(FVector2D (&Out)[4]) const
	{
		const double Radians = FMath::DegreesToRadians(Yaw);
		const FVector2D X(FMath::Cos(Radians), FMath::Sin(Radians));
		const FVector2D Y(-X.Y, X.X);
		Out[0] = Center - X * Half.X - Y * Half.Y;
		Out[1] = Center + X * Half.X - Y * Half.Y;
		Out[2] = Center + X * Half.X + Y * Half.Y;
		Out[3] = Center - X * Half.X + Y * Half.Y;
	}

	FFootprintBox SmallestBox(const TConstArrayView<FVector2D> Points)
	{
		using namespace DreamCityFarPrivate;
		FFootprintBox Best;
		const TArray<FVector2D> Hull = HullOf(Points);
		if (Hull.IsEmpty())
		{
			return Best;
		}
		double BestArea = TNumericLimits<double>::Max();
		// The smallest box round a convex polygon has a side along one of its edges.
		for (int32 Index = 0; Index < FMath::Max(1, Hull.Num()); ++Index)
		{
			const FVector2D Edge = Hull.Num() > 1 ? Hull[(Index + 1) % Hull.Num()] - Hull[Index] : FVector2D(1.0, 0.0);
			const FVector2D X = Edge.GetSafeNormal().IsNearlyZero() ? FVector2D(1.0, 0.0) : Edge.GetSafeNormal();
			const FVector2D Y(-X.Y, X.X);
			FVector2D Min(TNumericLimits<double>::Max());
			FVector2D Max(TNumericLimits<double>::Lowest());
			for (const FVector2D& Point : Hull)
			{
				const FVector2D Local(FVector2D::DotProduct(Point, X), FVector2D::DotProduct(Point, Y));
				Min = FVector2D::Min(Min, Local);
				Max = FVector2D::Max(Max, Local);
			}
			const double Area = (Max.X - Min.X) * (Max.Y - Min.Y);
			if (Area < BestArea - 1e-6)
			{
				BestArea = Area;
				const FVector2D Middle = (Min + Max) * 0.5;
				Best.Center = X * Middle.X + Y * Middle.Y;
				Best.Half = (Max - Min) * 0.5;
				Best.Yaw = FMath::RadiansToDegrees(FMath::Atan2(X.Y, X.X));
			}
		}
		return Best;
	}

	double Overshoot(const FFootprintBox& Box, const TConstArrayView<FVector2D> Polygon)
	{
		FVector2D Corners[4];
		Box.Corners(Corners);
		double Most = 0.0;
		for (const FVector2D& Corner : Corners)
		{
			Most = FMath::Max(Most, DreamCityFarPrivate::DistanceOut(Corner, Polygon));
		}
		return Most;
	}

	TArray<FFootprintBox> BoxesOf(const TConstArrayView<FVector2D> Polygon)
	{
		using namespace DreamCityFarPrivate;
		TArray<FFootprintBox> Out;
		if (Polygon.Num() < 3)
		{
			return Out;
		}
		TArray<FVector2D> Ccw(Polygon.GetData(), Polygon.Num());
		if (DreamCity::Polygon::SignedArea(Ccw) < 0.0)
		{
			Algo::Reverse(Ccw);
		}
		const FFootprintBox Whole = SmallestBox(Ccw);
		if (Overshoot(Whole, Ccw) <= MostOvershoot)
		{
			Out.Add(Whole);
			return Out;
		}
		// Its convex pieces, joined two at a time -- those whose box stands out of the whole least -- down to MostBoxes; and a
		// piece narrower than LeastWidth, a sliver along a crooked edge, to the one it stands out of the whole least with.
		TArray<TArray<FVector2D>> Pieces = ConvexPiecesOf(Ccw);
		if (Pieces.IsEmpty())
		{
			Out.Add(Whole);
			return Out;
		}
		const auto Thin = [&Pieces]()
		{
			for (int32 Index = 0; Pieces.Num() > 1 && Index < Pieces.Num(); ++Index)
			{
				const FFootprintBox Box = SmallestBox(Pieces[Index]);
				if (2.0 * FMath::Min(Box.Half.X, Box.Half.Y) < LeastWidth)
				{
					return Index;
				}
			}
			return int32(INDEX_NONE);
		};
		for (int32 Sliver = Thin(); Pieces.Num() > MostBoxes || Sliver != INDEX_NONE; Sliver = Thin())
		{
			int32 BestA = 0;
			int32 BestB = 1;
			double BestOver = TNumericLimits<double>::Max();
			for (int32 A = 0; A < Pieces.Num(); ++A)
			{
				for (int32 B = A + 1; B < Pieces.Num(); ++B)
				{
					if (Sliver != INDEX_NONE && A != Sliver && B != Sliver)
					{
						continue;
					}
					TArray<FVector2D> Both = Pieces[A];
					Both.Append(Pieces[B]);
					const double Over = Overshoot(SmallestBox(Both), Ccw);
					if (Over < BestOver)
					{
						BestOver = Over;
						BestA = A;
						BestB = B;
					}
				}
			}
			Pieces[BestA].Append(Pieces[BestB]);
			Pieces.RemoveAt(BestB);
		}
		for (const TArray<FVector2D>& Piece : Pieces)
		{
			Out.Add(SmallestBox(Piece));
		}
		return Out;
	}

	bool CellsOf(const FFootprintBox& Box, const double CellSize, FIntPoint& OutCell, FIntPoint& OutSpan)
	{
		FVector2D Corners[4];
		Box.Corners(Corners);
		FIntPoint Min(TNumericLimits<int32>::Max());
		FIntPoint Max(TNumericLimits<int32>::Lowest());
		for (const FVector2D& Corner : Corners)
		{
			const FIntPoint Cell = UDreamCityData::CellOf(FVector(Corner, 0.0), CellSize);
			Min = FIntPoint(FMath::Min(Min.X, Cell.X), FMath::Min(Min.Y, Cell.Y));
			Max = FIntPoint(FMath::Max(Max.X, Cell.X), FMath::Max(Max.Y, Cell.Y));
		}
		OutCell = Min;
		OutSpan = FIntPoint(FMath::Min(Max.X - Min.X, MostSpan), FMath::Min(Max.Y - Min.Y, MostSpan));
		return Max.X - Min.X <= MostSpan && Max.Y - Min.Y <= MostSpan;
	}

	FDreamCityFarMass MassOf(const FDreamCityId& Lot, const FFootprintBox& Footprint, const double Base, const double Height, const EDreamCityFarRoof Roof,
		const double RoofHeight, const double CellSize)
	{
		FDreamCityFarMass Mass;
		Mass.Lot = Lot;
		Mass.Base = FVector3f(static_cast<float>(Footprint.Center.X), static_cast<float>(Footprint.Center.Y), static_cast<float>(Base));
		Mass.Half = FVector2f(Footprint.Half);
		Mass.Yaw = static_cast<float>(Footprint.Yaw);
		Mass.Height = static_cast<float>(FMath::Max(Height, 0.0));
		Mass.Roof = Roof;
		Mass.RoofHeight = Roof == EDreamCityFarRoof::Flat ? 0.0f : static_cast<float>(FMath::Max(RoofHeight, 0.0));
		if (CellSize > 0.0)
		{
			FIntPoint Span;
			CellsOf(Footprint, CellSize, Mass.Cell, Span);
			Mass.SpanX = static_cast<uint8>(Span.X);
			Mass.SpanY = static_cast<uint8>(Span.Y);
		}
		return Mass;
	}

	void AddMassesOf(const FDreamCityId& Lot, const TConstArrayView<FDreamCityGrammarMass> Masses, TArray<FDreamCityFarMass>& Out)
	{
		for (const FDreamCityGrammarMass& Mass : Masses)
		{
			// Lower than a storey, a hedge, a field's crop, a garden wall: no building's, nothing seen from afar.
			if (Mass.Height + Mass.RoofHeight < LeastHeight)
			{
				continue;
			}
			// Its roof as steep over each box as over the mass across its narrower side: a narrow wing's lower than the whole's.
			const bool bPitched = Mass.Roof == EDreamCityGrammarRoof::Pitched && Mass.RoofHeight > 0.0;
			const FFootprintBox Whole = SmallestBox(Mass.Points);
			const double Pitch = bPitched ? Mass.RoofHeight / FMath::Max(FMath::Min(Whole.Half.X, Whole.Half.Y), 1.0) : 0.0;
			for (FFootprintBox Box : BoxesOf(Mass.Points))
			{
				// Its X its longer side: a gable's ridge runs along it.
				if (Box.Half.Y > Box.Half.X)
				{
					Box.Half = FVector2D(Box.Half.Y, Box.Half.X);
					Box.Yaw += 90.0;
				}
				const double Rise = bPitched && 2.0 * Box.Half.Y >= LeastWidth ? FMath::Min(Mass.RoofHeight, Pitch * Box.Half.Y) : 0.0;
				Out.Add(MassOf(Lot, Box, Mass.Base, Mass.Height, Rise > 0.0 ? EDreamCityFarRoof::Gable : EDreamCityFarRoof::Flat, Rise, 0.0));
			}
		}
	}

	int32 SetCells(const TArrayView<FDreamCityFarMass> Masses, const double CellSize)
	{
		int32 Over = 0;
		for (FDreamCityFarMass& Mass : Masses)
		{
			FFootprintBox Box;
			Box.Center = FVector2D(Mass.Base.X, Mass.Base.Y);
			Box.Half = FVector2D(Mass.Half);
			Box.Yaw = Mass.Yaw;
			FIntPoint Span;
			Over += CellsOf(Box, CellSize, Mass.Cell, Span) ? 0 : 1;
			Mass.SpanX = static_cast<uint8>(Span.X);
			Mass.SpanY = static_cast<uint8>(Span.Y);
		}
		return Over;
	}

	void SetLotCells(const TArrayView<FDreamCityFarMass> Masses, const TMap<FDreamCityId, FIntPoint>& LotCells)
	{
		for (FDreamCityFarMass& Mass : Masses)
		{
			if (const FIntPoint* Cell = LotCells.Find(Mass.Lot))
			{
				Mass.Cell = *Cell;
				Mass.SpanX = 0;
				Mass.SpanY = 0;
			}
		}
	}

	TArray<FDreamCityFarMass> MassesRoundPieces(const UDreamCityData& City, const TConstArrayView<FBox> MeshBoxes, const double CellSize)
	{
		constexpr int32 RoundCount = static_cast<int32>(EDreamCityRound::Final) + 1;
		// Each lot's frame: its smallest box's turn, its middle the origin; round its pieces standing in each of a game's rounds.
		struct FAbout
		{
			FVector2D Origin = FVector2D::ZeroVector;
			FVector2D X = FVector2D(1.0, 0.0);
			FVector2D Y = FVector2D(0.0, 1.0);
			double Yaw = 0.0;
			double BaseZ = 0.0;
			FBox Local[RoundCount] = { FBox(ForceInit), FBox(ForceInit), FBox(ForceInit), FBox(ForceInit) };
			bool bByRound = false;
		};
		TMap<FDreamCityId, int32> LotIndex;
		TArray<FAbout> Abouts;
		Abouts.SetNum(City.Lots.Num());
		for (int32 Index = 0; Index < City.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = City.Lots[Index];
			LotIndex.Add(Lot.Id, Index);
			const FFootprintBox Box = SmallestBox(Lot.Polygon);
			const double Radians = FMath::DegreesToRadians(Box.Yaw);
			Abouts[Index].Origin = Box.Center;
			Abouts[Index].X = FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
			Abouts[Index].Y = FVector2D(-Abouts[Index].X.Y, Abouts[Index].X.X);
			Abouts[Index].Yaw = Box.Yaw;
			Abouts[Index].BaseZ = Lot.BaseZ;
		}
		for (int32 GroupIndex = 0; GroupIndex < City.Instances.Num(); ++GroupIndex)
		{
			const FDreamCityInstanceGroup& Group = City.Instances[GroupIndex];
			const FBox Mesh = MeshBoxes.IsValidIndex(GroupIndex) && MeshBoxes[GroupIndex].IsValid ? MeshBoxes[GroupIndex] : FBox(FVector::ZeroVector, FVector::ZeroVector);
			FVector Corners[8];
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Corners[Corner] = FVector(Corner & 1 ? Mesh.Max.X : Mesh.Min.X, Corner & 2 ? Mesh.Max.Y : Mesh.Min.Y, Corner & 4 ? Mesh.Max.Z : Mesh.Min.Z);
			}
			bool bShownIn[RoundCount];
			for (int32 In = 0; In < RoundCount; ++In)
			{
				bShownIn[In] = DreamCity::Rounds::ShownIn(Group.Rounds, static_cast<EDreamCityRound>(In));
			}
			const bool bSome = DreamCity::Rounds::Normal(Group.Rounds) != DreamCity::Rounds::Every;
			for (int32 Piece = 0; Piece < Group.Transforms.Num() && Piece < Group.Lots.Num(); ++Piece)
			{
				const int32* Index = LotIndex.Find(Group.Lots[Piece]);
				if (!Index)
				{
					continue;
				}
				FAbout& About = Abouts[*Index];
				About.bByRound |= bSome;
				const FTransform& Transform = Group.Transforms[Piece];
				for (const FVector& Corner : Corners)
				{
					const FVector World = Transform.TransformPosition(Corner);
					const FVector2D Flat = FVector2D(World) - About.Origin;
					const FVector Local(FVector2D::DotProduct(Flat, About.X), FVector2D::DotProduct(Flat, About.Y), World.Z);
					for (int32 In = 0; In < RoundCount; ++In)
					{
						if (bShownIn[In])
						{
							About.Local[In] += Local;
						}
					}
				}
			}
		}
		TArray<FDreamCityFarMass> Out;
		for (int32 Index = 0; Index < Abouts.Num(); ++Index)
		{
			const FAbout& About = Abouts[Index];
			// Its box the same in every round, one for every round; else one for each set of rounds whose boxes are the same.
			uint8 Done = 0;
			for (int32 In = 0; In < RoundCount; ++In)
			{
				if (Done & DreamCity::Rounds::Bit(static_cast<EDreamCityRound>(In)))
				{
					continue;
				}
				const FBox& Local = About.Local[In];
				uint8 Same = 0;
				for (int32 Other = In; Other < RoundCount; ++Other)
				{
					const FBox& Of = About.Local[Other];
					if (!About.bByRound || (Of.IsValid == Local.IsValid && (!Local.IsValid || (Of.Min.Equals(Local.Min, 1.0) && Of.Max.Equals(Local.Max, 1.0)))))
					{
						Same |= DreamCity::Rounds::Bit(static_cast<EDreamCityRound>(Other));
					}
				}
				Done |= Same;
				// A lot with no piece standing over its ground in these rounds has no building to draw in them.
				if (!Local.IsValid || Local.Max.Z - About.BaseZ < LeastHeight)
				{
					continue;
				}
				FFootprintBox Footprint;
				const FVector2D Middle = FVector2D(Local.GetCenter());
				Footprint.Center = About.Origin + About.X * Middle.X + About.Y * Middle.Y;
				Footprint.Half = FVector2D(Local.GetExtent());
				Footprint.Yaw = About.Yaw;
				const double Base = FMath::Min(About.BaseZ, Local.Min.Z);
				FDreamCityFarMass& Mass = Out.Add_GetRef(MassOf(City.Lots[Index].Id, Footprint, Base, Local.Max.Z - Base, EDreamCityFarRoof::Flat, 0.0, CellSize));
				Mass.Rounds = DreamCity::Rounds::Normal(Same);
			}
		}
		return Out;
	}

	bool AnyByRound(const TConstArrayView<FDreamCityFarMass> Masses)
	{
		return Masses.ContainsByPredicate([](const FDreamCityFarMass& Mass) { return DreamCity::Rounds::Normal(Mass.Rounds) != DreamCity::Rounds::Every; });
	}

	TArray<FDreamCityFarMass> MassesIn(const TConstArrayView<FDreamCityFarMass> Masses, const EDreamCityRound Round)
	{
		TArray<FDreamCityFarMass> Out;
		Out.Reserve(Masses.Num());
		for (const FDreamCityFarMass& Mass : Masses)
		{
			if (DreamCity::Rounds::ShownIn(Mass.Rounds, Round))
			{
				Out.Add(Mass);
			}
		}
		return Out;
	}
}
