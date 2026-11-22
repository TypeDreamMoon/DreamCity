// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRaised.h"

#include "ConstrainedDelaunay2.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLettering.h"
#include "DreamCityWords.h"
#include "Hash/CityHash.h"

namespace DreamCityRaisedPrivate
{
	/** The point of Ring before Index, and after it, that stands elsewhere than it: a ring's repeated points have no way. */
	int32 Neighbour(const TConstArrayView<FVector2D> Ring, const int32 Index, const int32 Way)
	{
		const int32 Count = Ring.Num();
		for (int32 Step = 1; Step < Count; ++Step)
		{
			const int32 Other = ((Index + Way * Step) % Count + Count) % Count;
			if (!Ring[Other].Equals(Ring[Index], UE_DOUBLE_KINDA_SMALL_NUMBER))
			{
				return Other;
			}
		}
		return Index;
	}

	/** Which side of the line A-B a point lies: positive to its left. */
	double Side(const FVector2D& A, const FVector2D& B, const FVector2D& P)
	{
		return FVector2D::CrossProduct(B - A, P - A);
	}

	/** Whether the segments A-B and C-D meet, touching included. */
	bool Meet(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		if (FMath::Max(A.X, B.X) < FMath::Min(C.X, D.X) || FMath::Max(C.X, D.X) < FMath::Min(A.X, B.X)
			|| FMath::Max(A.Y, B.Y) < FMath::Min(C.Y, D.Y) || FMath::Max(C.Y, D.Y) < FMath::Min(A.Y, B.Y))
		{
			return false;
		}
		const double D1 = Side(C, D, A);
		const double D2 = Side(C, D, B);
		const double D3 = Side(A, B, C);
		const double D4 = Side(A, B, D);
		return ((D1 > 0.0) != (D2 > 0.0) || D1 == 0.0 || D2 == 0.0) && ((D3 > 0.0) != (D4 > 0.0) || D3 == 0.0 || D4 == 0.0);
	}

	/** One segment of a ring: which ring, and its first point. */
	struct FEdge
	{
		int32 Ring = 0;
		int32 First = 0;
	};

	/** How many of Rings, but Skip, wind round a point, by the even-odd rule. */
	int32 Around(const TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& Point, const int32 Skip = INDEX_NONE)
	{
		int32 Count = 0;
		for (int32 Index = 0; Index < Rings.Num(); ++Index)
		{
			Count += Index != Skip && DreamCityGeometry::PointInRing(Point, Rings[Index]) ? 1 : 0;
		}
		return Count;
	}

	/** Whether rings moved in hold their shape: each turned as it was and of some area, inside the shape they were moved in
	 *  from, a hole inside the outer ring moved in and in no other hole; none crossing itself or another, none crossing the
	 *  rings they were moved in from. */
	bool Holds(const TConstArrayView<TArray<FVector2D>> Rings, const TConstArrayView<TArray<FVector2D>> Moved)
	{
		for (int32 Index = 0; Index < Rings.Num(); ++Index)
		{
			const double Was = DreamCityGeometry::SignedArea(Rings[Index]);
			const double Now = DreamCityGeometry::SignedArea(Moved[Index]);
			if ((Was > 0.0) != (Now > 0.0) || FMath::Abs(Now) <= UE_DOUBLE_KINDA_SMALL_NUMBER || Moved[Index].IsEmpty())
			{
				return false;
			}
			// In the shape: inside its outer ring and none of its holes. A hole moved in, inside the outer one moved in alone.
			if (Around(Rings, Moved[Index][0]) % 2 != 1 || (Index > 0 && Around(Moved, Moved[Index][0], Index) != 1))
			{
				return false;
			}
		}
		TArray<FEdge> Edges;
		for (int32 Ring = 0; Ring < Moved.Num(); ++Ring)
		{
			for (int32 First = 0; First < Moved[Ring].Num(); ++First)
			{
				Edges.Add({ Ring, First });
			}
		}
		const auto Ends = [](const TConstArrayView<TArray<FVector2D>> Of, const FEdge& Edge, FVector2D& OutA, FVector2D& OutB)
		{
			const TArray<FVector2D>& Ring = Of[Edge.Ring];
			OutA = Ring[Edge.First];
			OutB = Ring[(Edge.First + 1) % Ring.Num()];
		};
		for (int32 One = 0; One < Edges.Num(); ++One)
		{
			FVector2D A;
			FVector2D B;
			Ends(Moved, Edges[One], A, B);
			// Against the others moved, but its own neighbours, which share a point with it.
			for (int32 Two = One + 1; Two < Edges.Num(); ++Two)
			{
				const int32 Count = Moved[Edges[One].Ring].Num();
				if (Edges[Two].Ring == Edges[One].Ring)
				{
					const int32 Apart = FMath::Abs(Edges[Two].First - Edges[One].First);
					if (Apart <= 1 || Apart == Count - 1)
					{
						continue;
					}
				}
				FVector2D C;
				FVector2D D;
				Ends(Moved, Edges[Two], C, D);
				if (Meet(A, B, C, D))
				{
					return false;
				}
			}
			// And against every ring as it was.
			for (int32 Ring = 0; Ring < Rings.Num(); ++Ring)
			{
				for (int32 First = 0; First < Rings[Ring].Num(); ++First)
				{
					FVector2D C;
					FVector2D D;
					Ends(Rings, FEdge{ Ring, First }, C, D);
					if (Meet(A, B, C, D))
					{
						return false;
					}
				}
			}
		}
		return true;
	}

	/** A ring turning less than this between two edges -- the cosine of 40 degrees -- is smooth there: a curve's corners share
	 *  their sides' and bevel's vertices, a letter's sharp corners do not. */
	constexpr double SmoothCos = 0.766;

	/** A vertex of a raised word's mesh, all it keeps: one with another the same as it is one vertex. */
	struct FVertexKey
	{
		FVector3f Position;
		FVector3f Normal;
		FVector2f UV;
		FColor Colour;

		bool operator==(const FVertexKey& Other) const
		{
			return Position == Other.Position && Normal == Other.Normal && UV == Other.UV && Colour == Other.Colour;
		}

		friend uint32 GetTypeHash(const FVertexKey& Key)
		{
			return HashCombine(HashCombine(GetTypeHash(Key.Position), GetTypeHash(Key.Normal)), HashCombine(GetTypeHash(Key.UV), GetTypeHash(Key.Colour)));
		}
	};

	/** The vertices of Mesh from First on that are the same in all they keep made one, in the order they first come; its
	 *  triangles from there on pointed at them. */
	void Weld(FDreamCitySurfaceMesh& Mesh, const int32 First)
	{
		TMap<FVertexKey, int32> Seen;
		TArray<int32> Remap;
		Remap.SetNum(Mesh.Positions.Num() - First);
		int32 Kept = First;
		for (int32 Index = First; Index < Mesh.Positions.Num(); ++Index)
		{
			const FVertexKey Key{ Mesh.Positions[Index], Mesh.Normals[Index], Mesh.UVs[Index], Mesh.Colors[Index] };
			if (const int32* Found = Seen.Find(Key))
			{
				Remap[Index - First] = *Found;
				continue;
			}
			Seen.Add(Key, Kept);
			Remap[Index - First] = Kept;
			Mesh.Positions[Kept] = Mesh.Positions[Index];
			Mesh.Normals[Kept] = Mesh.Normals[Index];
			Mesh.UVs[Kept] = Mesh.UVs[Index];
			Mesh.Colors[Kept] = Mesh.Colors[Index];
			++Kept;
		}
		for (int32& Index : Mesh.Indices)
		{
			if (Index >= First)
			{
				Index = Remap[Index - First];
			}
		}
		Mesh.Positions.SetNum(Kept);
		Mesh.Normals.SetNum(Kept);
		Mesh.UVs.SetNum(Kept);
		Mesh.Colors.SetNum(Kept);
	}

	/** The triangles of a flat shape -- its outer ring counter-clockwise, then its holes clockwise -- each three points of
	 *  OutPoints, counter-clockwise; none where it cannot be triangulated. */
	TArray<UE::Geometry::FIndex3i> Triangulate(const TConstArrayView<TArray<FVector2D>> Rings, TArray<FVector2D>& OutPoints)
	{
		OutPoints.Reset();
		if (Rings.IsEmpty())
		{
			return {};
		}
		UE::Geometry::FGeneralPolygon2d Shape;
		Shape.SetOuter(UE::Geometry::FPolygon2d(Rings[0]));
		for (int32 Hole = 1; Hole < Rings.Num(); ++Hole)
		{
			Shape.AddHole(UE::Geometry::FPolygon2d(Rings[Hole]), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
		}
		TArray<UE::Geometry::FIndex3i> Triangles = UE::Geometry::ConstrainedDelaunayTriangulateWithVertices<double>(Shape, OutPoints);
		for (UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			const FVector2D A(OutPoints[Triangle.A]);
			if (FVector2D::CrossProduct(FVector2D(OutPoints[Triangle.B]) - A, FVector2D(OutPoints[Triangle.C]) - A) < 0.0)
			{
				Swap(Triangle.B, Triangle.C);
			}
		}
		return Triangles;
	}
}

namespace DreamCity::Raised
{
	TArray<FVector2D> Inset(const TConstArrayView<FVector2D> Ring, const double Distance)
	{
		using namespace DreamCityRaisedPrivate;
		TArray<FVector2D> Out;
		Out.Reserve(Ring.Num());
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& Here = Ring[Index];
			const FVector2D In = (Here - Ring[Neighbour(Ring, Index, -1)]).GetSafeNormal();
			const FVector2D On = (Ring[Neighbour(Ring, Index, 1)] - Here).GetSafeNormal();
			const FVector2D LeftIn(-In.Y, In.X);
			const FVector2D LeftOn(-On.Y, On.X);
			FVector2D Way = LeftIn + LeftOn;
			double Length = MostMitre * Distance;
			if (Way.SizeSquared() < UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				// A ring that turns right back: in along the way it came from.
				Way = -In;
			}
			else
			{
				Way.Normalize();
				Length = Distance / FMath::Max(FVector2D::DotProduct(Way, LeftIn), 1.0 / MostMitre);
			}
			Out.Add(Here + Way * Length);
		}
		return Out;
	}

	TArray<FBevelledShape> Bevel(const TConstArrayView<TArray<TArray<FVector2D>>> Shapes, const double Width, const int32 Steps)
	{
		using namespace DreamCityRaisedPrivate;
		TArray<FBevelledShape> Out;
		Out.Reserve(Shapes.Num());
		for (const TArray<TArray<FVector2D>>& Shape : Shapes)
		{
			FBevelledShape& Bevelled = Out.AddDefaulted_GetRef();
			Bevelled.Rings = Shape;
			if (Width <= 0.0 || Steps <= 0)
			{
				continue;
			}
			bool bHolds = true;
			for (int32 Step = 1; Step <= Steps && bHolds; ++Step)
			{
				const double Angle = UE_DOUBLE_HALF_PI * Step / Steps;
				const double In = Width * (1.0 - FMath::Cos(Angle));
				TArray<TArray<FVector2D>>& Moved = Bevelled.Steps.AddDefaulted_GetRef();
				for (const TArray<FVector2D>& Ring : Shape)
				{
					Moved.Add(Inset(Ring, In));
				}
				bHolds = Holds(Shape, Moved);
				Bevelled.Insets.Add(In);
				Bevelled.Rises.Add(FMath::Sin(Angle));
			}
			if (!bHolds)
			{
				Bevelled.Steps.Reset();
				Bevelled.Insets.Reset();
				Bevelled.Rises.Reset();
			}
		}
		return Out;
	}

	bool Extrude(const TConstArrayView<TArray<TArray<FVector2D>>> Shapes, const FVector2D& Box, const double BevelWidth, const int32 Steps, const double BevelDepth,
		FDreamCitySurfaceMesh& Out)
	{
		using namespace DreamCityRaisedPrivate;
		const int32 Before = Out.Positions.Num();
		// The shapes' plane is the frame's X and Z; Y runs out of the face.
		const auto Vertex = [&Out, &Box](const FVector2D& Flat, const double Depth, const FVector3f& Normal, const double Facing)
		{
			Out.Positions.Emplace(static_cast<float>(Flat.X), static_cast<float>(Depth), static_cast<float>(Flat.Y));
			Out.UVs.Emplace(static_cast<float>(Flat.X / Box.X + 0.5), static_cast<float>(0.5 - Flat.Y / Box.Y));
			Out.Normals.Add(Normal);
			Out.Colors.Emplace(static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Facing * 255.0), 0, 255)), 0, 0, 255);
			return Out.Positions.Num() - 1;
		};
		const FVector3f Front(0.0f, 1.0f, 0.0f);
		// The way out of an edge, the shape to its left; and the normal a step up the bevel's quarter round of it.
		const auto Outward = [](const FVector2D& From, const FVector2D& To)
		{
			const FVector2D Along = (To - From).GetSafeNormal();
			return FVector2D(Along.Y, -Along.X);
		};
		const auto Rounded = [&Front](const FVector2D& Out2, const double Angle)
		{
			return (FVector3f(static_cast<float>(Out2.X), 0.0f, static_cast<float>(Out2.Y)) * static_cast<float>(FMath::Cos(Angle)) + Front * static_cast<float>(FMath::Sin(Angle)))
				.GetSafeNormal();
		};
		// The way out at a corner of a ring for the edge leaving it (bLeaving) or the one coming into it: where the ring turns
		// gently there, the two edges' ways out between them, so a curve is smooth; where it turns sharply, the edge's own.
		const auto WayAt = [&Outward](const TArray<FVector2D>& Ring, const int32 Index, const bool bLeaving)
		{
			const FVector2D In = Outward(Ring[Neighbour(Ring, Index, -1)], Ring[Index]);
			const FVector2D On = Outward(Ring[Index], Ring[Neighbour(Ring, Index, 1)]);
			if (FVector2D::DotProduct(In, On) >= SmoothCos)
			{
				return (In + On).GetSafeNormal();
			}
			return bLeaving ? On : In;
		};
		// A band of quads between two rings, vertex for vertex, the lower one's edges' ways out: low below, high above.
		const auto Band = [&Out, &Vertex, &WayAt, &Rounded](const TArray<FVector2D>& Edge, const TArray<FVector2D>& Low, const TArray<FVector2D>& High, const double LowDepth,
			const double HighDepth, const double LowAngle, const double HighAngle)
		{
			for (int32 Index = 0; Index < Edge.Num(); ++Index)
			{
				const int32 Next = (Index + 1) % Edge.Num();
				if (Edge[Index].Equals(Edge[Next], UE_DOUBLE_KINDA_SMALL_NUMBER))
				{
					continue;
				}
				const FVector2D From = WayAt(Edge, Index, /*bLeaving=*/true);
				const FVector2D To = WayAt(Edge, Next, /*bLeaving=*/false);
				const int32 P0 = Vertex(Low[Index], LowDepth, Rounded(From, LowAngle), FMath::Sin(LowAngle));
				const int32 Q0 = Vertex(Low[Next], LowDepth, Rounded(To, LowAngle), FMath::Sin(LowAngle));
				const int32 Q1 = Vertex(High[Next], HighDepth, Rounded(To, HighAngle), FMath::Sin(HighAngle));
				const int32 P1 = Vertex(High[Index], HighDepth, Rounded(From, HighAngle), FMath::Sin(HighAngle));
				Out.Indices.Append({ P0, Q1, Q0, P0, P1, Q1 });
			}
		};
		for (const FBevelledShape& Shape : Bevel(Shapes, BevelWidth, Steps))
		{
			// Its front within the bevel's last step; where that will not be triangulated, the shape unbevelled.
			TArray<FVector2D> Points;
			bool bBevelled = Shape.IsBevelled();
			TArray<UE::Geometry::FIndex3i> Triangles = Triangulate(bBevelled ? Shape.Steps.Last() : Shape.Rings, Points);
			if (Triangles.IsEmpty() && bBevelled)
			{
				bBevelled = false;
				Triangles = Triangulate(Shape.Rings, Points);
			}
			if (Triangles.IsEmpty())
			{
				continue;
			}
			const int32 First = Out.Positions.Num();
			for (const FVector2D& Point : Points)
			{
				Vertex(FVector2D(Point), 1.0, Front, 1.0);
			}
			// Counter-clockwise on the shapes' plane faces down Y: turned to face out of the face.
			for (const UE::Geometry::FIndex3i& Triangle : Triangles)
			{
				Out.Indices.Append({ First + Triangle.A, First + Triangle.C, First + Triangle.B });
			}
			// Its sides, straight, from the face up to the bevel; and the bevel, a band a step, rounding over to the front.
			const double Top = bBevelled ? 1.0 - BevelDepth : 1.0;
			for (const TArray<FVector2D>& Ring : Shape.Rings)
			{
				Band(Ring, Ring, Ring, 0.0, Top, 0.0, 0.0);
			}
			if (!bBevelled)
			{
				continue;
			}
			for (int32 Step = 0; Step < Shape.Steps.Num(); ++Step)
			{
				const double LowRise = Step == 0 ? 0.0 : Shape.Rises[Step - 1];
				const double LowAngle = UE_DOUBLE_HALF_PI * Step / Shape.Steps.Num();
				const double HighAngle = UE_DOUBLE_HALF_PI * (Step + 1) / Shape.Steps.Num();
				for (int32 Ring = 0; Ring < Shape.Rings.Num(); ++Ring)
				{
					Band(Shape.Rings[Ring], Step == 0 ? Shape.Rings[Ring] : Shape.Steps[Step - 1][Ring], Shape.Steps[Step][Ring], Top + BevelDepth * LowRise,
						Top + BevelDepth * Shape.Rises[Step], LowAngle, HighAngle);
				}
			}
		}
		Weld(Out, Before);
		return Out.Positions.Num() > Before;
	}

	bool MakeWord(const FString& Text, const FString& Font, const bool bUpright, const FDreamCityShapedLine* Line, const FLook& Look, FDreamCitySurfaceMesh& Out)
	{
		// The box its cell is, and the em it is written at there, as an atlas of words lays it.
		const double Advance = Lettering::AdvanceOf(Text, Font, bUpright ? nullptr : Line);
		const FVector2D Box = Words::CellBox(bUpright, Text, !bUpright && Lettering::IsFileFace(Font) ? Advance : 0.0);
		const double Em = Lettering::SignEm(bUpright, Lettering::CharactersOf(Text.TrimStartAndEnd()), Advance, Box.X, Box.Y);
		TArray<TArray<TArray<FVector2D>>> Shapes;
		if (Em <= 0.0 || !Lettering::ShapeSignFilled(Text, Font, Box.X, Box.Y, Shapes, nullptr, bUpright ? nullptr : Line))
		{
			return false;
		}
		return Extrude(Shapes, Box, Look.BevelEm * Em, Look.Steps, Look.BevelDepth, Out);
	}

	FLook LookOf(const FDreamCityRaisedWord& Word)
	{
		FLook Look;
		Look.BevelEm = Word.BevelEm;
		Look.Steps = Word.Steps;
		Look.BevelDepth = Word.BevelDepth;
		return Look;
	}

	uint64 Fingerprint(const FDreamCityRaisedWord& Word, const FDreamCityShapedLine* Line)
	{
		const FString Said = FString::Printf(TEXT("%d|%s|%s|%d|%g|%d|%g"), Drawer, *Word.Text, *Word.Font, Word.bUpright ? 1 : 0, Word.BevelEm, Word.Steps, Word.BevelDepth);
		const FTCHARToUTF8 Utf8(*Said);
		uint64 Hash = CityHash64(Utf8.Get(), Utf8.Length());
		const uint64 Face = Words::FaceFingerprint(Word.Font);
		Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Face), sizeof(Face), Hash);
		// What the default face writes of what the word's own lacks, too.
		const uint64 Default = Words::FaceFingerprint(Lettering::DefaultFont());
		Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Default), sizeof(Default), Hash);
		return Line && !Word.bUpright ? Words::LineFingerprint(*Line, Hash) : Hash;
	}

	FString MeshPathOf(const FString& City, const uint64 Print)
	{
		return FString::Printf(TEXT("%s%s%016llx"), *City, MeshInfix, Print);
	}

	const FDreamCityRaisedWord* Find(const TConstArrayView<FDreamCityRaisedWord> Words, const FString& Text, const FString& Font, const bool bUpright, const FLook& Look)
	{
		return Words.FindByPredicate([&](const FDreamCityRaisedWord& Word)
		{
			return Word.bUpright == bUpright && Word.Text.Equals(Text, ESearchCase::CaseSensitive) && Word.Font.Equals(Font, ESearchCase::CaseSensitive) && LookOf(Word) == Look;
		});
	}
}
