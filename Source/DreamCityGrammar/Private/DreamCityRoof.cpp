// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoof.h"

#include "DreamCityPolygon.h"

namespace DreamCityRoofPrivate
{
	/** Facet edges cut by the tie with another edge's plane are tagged BisectorTag + that edge. */
	constexpr int32 BisectorTag = 1 << 20;

	/** One sloping plane: height = Tan * (Normal . p - Line), Normal the edge's inward unit normal. */
	struct FSlope
	{
		FVector2D Normal = FVector2D::ZeroVector;
		double Line = 0;
		double Tan = 0;
		int32 Edge = INDEX_NONE;

		double HeightAt(const FVector2D& Point) const
		{
			return Tan * (FVector2D::DotProduct(Normal, Point) - Line);
		}
	};

	bool IsGable(const FDreamCityRoofEdge& Edge)
	{
		return Edge.bGable || Edge.Pitch >= DreamCity::Roof::GablePitch;
	}

	FVector2D InwardNormal(const FVector2D& From, const FVector2D& To)
	{
		const FVector2D Direction = (To - From).GetSafeNormal();
		return FVector2D(-Direction.Y, Direction.X);
	}

	/** One slope per run of pitched edges that continue each other in a straight line at the same pitch: such edges
	 *  are one plane, and two equal planes would tie everywhere. A run is named after its smallest edge. */
	TArray<FSlope> MakeSlopes(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> Edges)
	{
		const int32 Count = Polygon.Num();
		TArray<bool> ContinuesPrevious;
		ContinuesPrevious.SetNumZeroed(Count);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const int32 Previous = (Edge + Count - 1) % Count;
			if (IsGable(Edges[Edge]) || IsGable(Edges[Previous]) || Edges[Edge].Pitch != Edges[Previous].Pitch)
			{
				continue;
			}
			const FVector2D In = (Polygon[Edge] - Polygon[Previous]).GetSafeNormal();
			const FVector2D Out = (Polygon[(Edge + 1) % Count] - Polygon[Edge]).GetSafeNormal();
			ContinuesPrevious[Edge] = FVector2D::DotProduct(In, Out) > 1.0 - 1e-12;
		}

		TArray<int32> RunOf;
		RunOf.Init(INDEX_NONE, Count);
		int32 Start = 0;
		while (Start < Count && ContinuesPrevious[Start])
		{
			++Start;
		}
		if (Start == Count)
		{
			return {};
		}
		for (int32 Step = 0; Step < Count; ++Step)
		{
			const int32 Edge = (Start + Step) % Count;
			if (IsGable(Edges[Edge]))
			{
				continue;
			}
			const int32 Previous = (Edge + Count - 1) % Count;
			RunOf[Edge] = ContinuesPrevious[Edge] ? RunOf[Previous] : Edge;
			if (ContinuesPrevious[Edge])
			{
				// Name the run after its smallest edge, wherever the walk entered it.
				const int32 Smallest = FMath::Min(RunOf[Previous], Edge);
				for (int32 Back = 0; Back < Count; ++Back)
				{
					if (RunOf[Back] == RunOf[Previous])
					{
						RunOf[Back] = Smallest;
					}
				}
				RunOf[Edge] = Smallest;
			}
		}

		TArray<FSlope> Slopes;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (RunOf[Edge] != Edge)
			{
				continue;
			}
			FSlope& Slope = Slopes.AddDefaulted_GetRef();
			Slope.Normal = InwardNormal(Polygon[Edge], Polygon[(Edge + 1) % Count]);
			Slope.Line = FVector2D::DotProduct(Slope.Normal, Polygon[Edge]);
			Slope.Tan = FMath::Tan(FMath::DegreesToRadians(Edges[Edge].Pitch));
			Slope.Edge = Edge;
		}
		return Slopes;
	}

	/** How narrow a sliver of footprint is, cm, where it turns back on itself, to be no part of the roof. */
	constexpr double NeedleWidth = 10.0;

	/**
	 * A footprint without its needles -- a corner where the outline turns back along a sliver narrower than NeedleWidth,
	 * which its overhang would carry far out -- or its edges of no length: the corner goes, the edges either side of it
	 * one, the longer's. Kept[i] is the edge of the footprint the i-th edge of what is left was. False where none went.
	 */
	bool DropNeedles(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> Edges, TArray<FVector2D>& OutPolygon, TArray<FDreamCityRoofEdge>& OutEdges, TArray<int32>& Kept)
	{
		OutPolygon = TArray<FVector2D>(Polygon.GetData(), Polygon.Num());
		OutEdges = TArray<FDreamCityRoofEdge>(Edges.GetData(), Edges.Num());
		Kept.Reset();
		for (int32 Edge = 0; Edge < Polygon.Num(); ++Edge)
		{
			Kept.Add(Edge);
		}
		bool bDropped = false;
		while (OutPolygon.Num() > 3)
		{
			const int32 Count = OutPolygon.Num();
			int32 Needle = INDEX_NONE;
			for (int32 Corner = 0; Corner < Count && Needle == INDEX_NONE; ++Corner)
			{
				const FVector2D In = OutPolygon[Corner] - OutPolygon[(Corner + Count - 1) % Count];
				const FVector2D Out = OutPolygon[(Corner + 1) % Count] - OutPolygon[Corner];
				const double Longer = FMath::Max(In.Size(), Out.Size());
				const bool bNoLength = FMath::Min(In.Size(), Out.Size()) <= 1e-6;
				// How far the shorter side's far end lies from the longer's line: the sliver's width.
				const bool bSliver = FVector2D::DotProduct(In, Out) < 0.0 && FMath::Abs(In.X * Out.Y - In.Y * Out.X) < NeedleWidth * Longer;
				Needle = bNoLength || bSliver ? Corner : INDEX_NONE;
			}
			if (Needle == INDEX_NONE)
			{
				break;
			}
			const int32 Before = (Needle + Count - 1) % Count;
			const double BeforeLength = FVector2D::Distance(OutPolygon[Before], OutPolygon[Needle]);
			const double NeedleLength = FVector2D::Distance(OutPolygon[Needle], OutPolygon[(Needle + 1) % Count]);
			if (NeedleLength > BeforeLength)
			{
				OutEdges[Before] = OutEdges[Needle];
				Kept[Before] = Kept[Needle];
			}
			OutPolygon.RemoveAt(Needle);
			OutEdges.RemoveAt(Needle);
			Kept.RemoveAt(Needle);
			bDropped = true;
		}
		return bDropped;
	}

	/** Every edge a gable, no roof could rise: the edges that run along the longest one -- within 45 degrees of it, either
	 *  way -- slope instead, so the roof runs the footprint's length with gables at its ends. Empty where an edge slopes
	 *  already, or none could: every one at 90 degrees or more. */
	TArray<FDreamCityRoofEdge> PitchAlongLongest(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> Edges)
	{
		const int32 Count = Polygon.Num();
		int32 Longest = INDEX_NONE;
		double LongestLength = 0;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (!IsGable(Edges[Edge]))
			{
				return {};
			}
			// Of edges as long as each other, the first: a square runs along its first edge whatever the rounding.
			const double Length = FVector2D::Distance(Polygon[Edge], Polygon[(Edge + 1) % Count]);
			if (Edges[Edge].Pitch < DreamCity::Roof::GablePitch && Length > LongestLength * (1.0 + 1e-9))
			{
				Longest = Edge;
				LongestLength = Length;
			}
		}
		if (Longest == INDEX_NONE)
		{
			return {};
		}
		const FVector2D Axis = (Polygon[(Longest + 1) % Count] - Polygon[Longest]).GetSafeNormal();
		TArray<FDreamCityRoofEdge> Along(Edges.GetData(), Count);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FVector2D Direction = (Polygon[(Edge + 1) % Count] - Polygon[Edge]).GetSafeNormal();
			if (Along[Edge].Pitch < DreamCity::Roof::GablePitch && FMath::Abs(FVector2D::DotProduct(Direction, Axis)) > UE_HALF_SQRT_2 + 1e-9)
			{
				Along[Edge].bGable = false;
			}
		}
		return Along;
	}

	void AddFlat(FDreamCityRoofResult& Result, const FDreamCityTrackedPolygon& Domain)
	{
		Result.bFlat = true;
		FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
		for (const FVector2D& Point : Domain.Points)
		{
			Face.Points.Emplace(Point.X, Point.Y, 0.0);
		}
		Face.Normal = FVector::UpVector;
	}

	/** Removes profile points that lie on the straight line between their neighbours. */
	void DropCollinear(TArray<FVector>& Points)
	{
		for (int32 Index = 1; Index + 1 < Points.Num();)
		{
			const FVector In = Points[Index] - Points[Index - 1];
			const FVector Out = Points[Index + 1] - Points[Index];
			const bool bRepeated = In.SizeSquared() < 1e-18;
			if (bRepeated || (FVector::CrossProduct(In, Out).Size() <= 1e-9 * FMath::Max(1.0, In.Size() * Out.Size()) && FVector::DotProduct(In, Out) > 0))
			{
				Points.RemoveAt(Index);
			}
			else
			{
				++Index;
			}
		}
	}
}

namespace DreamCity::Roof
{
	using namespace DreamCityRoofPrivate;

	FDreamCityRoofResult Solve(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> Edges)
	{
		FDreamCityRoofResult Result;
		const int32 Count = Polygon.Num();
		if (Count < 3 || Edges.Num() != Count || DreamCity::Polygon::SignedArea(Polygon) <= 1e-6)
		{
			Result.Fallback = EDreamCityRoofFallback::Degenerate;
			return Result;
		}
		TArray<FVector2D> Kept;
		TArray<FDreamCityRoofEdge> KeptEdges;
		TArray<int32> From;
		if (DropNeedles(Polygon, Edges, Kept, KeptEdges, From))
		{
			// Roofed without them, each face and line told by the footprint's own edges.
			FDreamCityRoofResult Without = Solve(Kept, KeptEdges);
			for (FDreamCityRoofFace& Face : Without.Faces)
			{
				Face.Edge = From.IsValidIndex(Face.Edge) ? From[Face.Edge] : Face.Edge;
			}
			for (FDreamCityRoofLine& Line : Without.Lines)
			{
				Line.EdgeA = From.IsValidIndex(Line.EdgeA) ? From[Line.EdgeA] : Line.EdgeA;
				Line.EdgeB = From.IsValidIndex(Line.EdgeB) ? From[Line.EdgeB] : Line.EdgeB;
				if (Line.EdgeA > Line.EdgeB)
				{
					Swap(Line.EdgeA, Line.EdgeB);
				}
			}
			Without.Faces.StableSort([](const FDreamCityRoofFace& A, const FDreamCityRoofFace& B) { return A.bGable != B.bGable ? !A.bGable : A.Edge < B.Edge; });
			return Without;
		}
		const TArray<FDreamCityRoofEdge> Along = PitchAlongLongest(Polygon, Edges);
		if (!Along.IsEmpty())
		{
			return Solve(Polygon, Along);
		}

		FDreamCityTrackedPolygon Footprint;
		Footprint.Points = TArray<FVector2D>(Polygon.GetData(), Count);
		TArray<double> Inward;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			Footprint.Edges.Add(Edge);
			Inward.Add(-Edges[Edge].Overhang);
		}
		FDreamCityTrackedPolygon Domain;
		if (!DreamCity::Polygon::Offset(Footprint, Inward, Domain))
		{
			Domain = Footprint;
		}

		if (!DreamCity::Polygon::IsConvex(Polygon))
		{
			// The closed form holds over convex footprints only: a concave one by its skeleton.
			return SolveBySkeleton(Polygon, Edges);
		}

		const TArray<FSlope> Slopes = MakeSlopes(Polygon, Edges);
		if (Slopes.IsEmpty())
		{
			Result.Fallback = EDreamCityRoofFallback::NoPitchedEdge;
			AddFlat(Result, Domain);
			return Result;
		}
		for (const FSlope& Slope : Slopes)
		{
			if (Slope.Tan <= 0)
			{
				// A level edge holds the whole roof at the eave: Z is the minimum, and its term is 0 everywhere.
				AddFlat(Result, Domain);
				return Result;
			}
		}

		// Facets: the part of the domain where the slope is the lowest of all, cut by its tie with every other.
		for (const FSlope& Slope : Slopes)
		{
			FDreamCityTrackedPolygon Facet = Domain;
			for (const FSlope& Other : Slopes)
			{
				if (&Other == &Slope)
				{
					continue;
				}
				// Slope.Tan (n . p - l) <= Other.Tan (m . p - k)  <=>  (Other.Tan m - Slope.Tan n) . p >= Other.Tan k - Slope.Tan l
				const FVector2D Normal = Other.Normal * Other.Tan - Slope.Normal * Slope.Tan;
				if (Normal.SizeSquared() < 1e-18)
				{
					continue;
				}
				DreamCity::Polygon::ClipHalfPlane(Facet, Normal, Other.Tan * Other.Line - Slope.Tan * Slope.Line, BisectorTag + Other.Edge);
				if (Facet.IsEmpty())
				{
					break;
				}
			}
			if (Facet.IsEmpty() || DreamCity::Polygon::SignedArea(Facet.Points) <= 1e-6)
			{
				continue;
			}

			FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
			Face.Edge = Slope.Edge;
			Face.Normal = FVector(-Slope.Tan * Slope.Normal.X, -Slope.Tan * Slope.Normal.Y, 1.0).GetSafeNormal();
			for (const FVector2D& Point : Facet.Points)
			{
				Face.Points.Emplace(Point.X, Point.Y, Slope.HeightAt(Point));
			}

			for (int32 Index = 0; Index < Facet.Num(); ++Index)
			{
				const int32 Tag = Facet.Edges[Index];
				if (Tag < BisectorTag || Tag - BisectorTag <= Slope.Edge)
				{
					continue;
				}
				FDreamCityRoofLine& Line = Result.Lines.AddDefaulted_GetRef();
				Line.A = Face.Points[Index];
				Line.B = Face.Points[(Index + 1) % Facet.Num()];
				Line.EdgeA = Slope.Edge;
				Line.EdgeB = Tag - BisectorTag;
				const double Rise = FMath::Abs(Line.A.Z - Line.B.Z);
				Line.Kind = Rise <= 1e-6 * FMath::Max(1.0, FVector::Distance(Line.A, Line.B)) ? EDreamCityRoofLineKind::Ridge : EDreamCityRoofLineKind::Hip;
			}
		}

		// Gable ends: the wall above each gable edge, up to where the roof crosses the edge's line. The profile along
		// the edge is the lower envelope of the slopes, so its corners are where two slopes cross.
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (!IsGable(Edges[Edge]))
			{
				continue;
			}
			const FVector2D& Start = Polygon[Edge];
			const FVector2D& End = Polygon[(Edge + 1) % Count];
			TArray<double> Params = { 0.0, 1.0 };
			for (int32 First = 0; First < Slopes.Num(); ++First)
			{
				for (int32 Second = First + 1; Second < Slopes.Num(); ++Second)
				{
					const double AtStart = Slopes[First].HeightAt(Start) - Slopes[Second].HeightAt(Start);
					const double AtEnd = Slopes[First].HeightAt(End) - Slopes[Second].HeightAt(End);
					if (AtStart * AtEnd < 0)
					{
						Params.Add(AtStart / (AtStart - AtEnd));
					}
				}
			}
			Params.Sort();

			TArray<FVector> Profile;
			for (const double Param : Params)
			{
				const FVector2D Point = Start + (End - Start) * Param;
				double Height = TNumericLimits<double>::Max();
				for (const FSlope& Slope : Slopes)
				{
					Height = FMath::Min(Height, Slope.HeightAt(Point));
				}
				Profile.Emplace(Point.X, Point.Y, FMath::Max(Height, 0.0));
			}
			DropCollinear(Profile);

			bool bHasHeight = false;
			for (const FVector& Point : Profile)
			{
				bHasHeight |= Point.Z > 1e-6;
			}
			if (!bHasHeight)
			{
				continue;
			}

			FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
			Face.Edge = Edge;
			Face.bGable = true;
			const FVector2D Direction = (End - Start).GetSafeNormal();
			Face.Normal = FVector(Direction.Y, -Direction.X, 0.0);
			// Along the eave, then back over the profile from the end to the start.
			Face.Points.Emplace(Start.X, Start.Y, 0.0);
			Face.Points.Emplace(End.X, End.Y, 0.0);
			for (int32 Index = Profile.Num() - 1; Index >= 0; --Index)
			{
				if (Profile[Index].Z > 1e-6)
				{
					Face.Points.Add(Profile[Index]);
				}
			}
		}
		return Result;
	}

	double HeightAt(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> Edges, const FVector2D& Point)
	{
		const int32 Count = Polygon.Num();
		double Height = TNumericLimits<double>::Max();
		bool bAny = false;
		for (int32 Edge = 0; Edge < Count && Edge < Edges.Num(); ++Edge)
		{
			if (IsGable(Edges[Edge]))
			{
				continue;
			}
			const FVector2D Normal = InwardNormal(Polygon[Edge], Polygon[(Edge + 1) % Count]);
			const double Distance = FVector2D::DotProduct(Normal, Point - Polygon[Edge]);
			Height = FMath::Min(Height, FMath::Tan(FMath::DegreesToRadians(Edges[Edge].Pitch)) * Distance);
			bAny = true;
		}
		return bAny ? Height : 0.0;
	}
}
