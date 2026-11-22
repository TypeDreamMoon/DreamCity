// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPolygon.h"

#include "Algo/Reverse.h"
#include "Curve/GeneralPolygon2.h"
#include "Curve/PolygonIntersectionUtils.h"

namespace DreamCityPolygonPrivate
{
	/** A point this close to a cut line (cm) counts as on it, and so as kept. */
	constexpr double ClipEpsilon = 1e-9;

	/**
	 * How far, in offset distances, a mitred corner may lie from the corner it moved from. A turn of less than a right
	 * angle with one distance on both sides mitres within sqrt(2) of it; past this, two edges at different distances
	 * that run on almost straight meet far off, and step instead, as edges that run on exactly straight do.
	 */
	constexpr double MiterLimit = 2.0;

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	FVector2D InwardNormal(const FVector2D& Direction)
	{
		// Counter-clockwise polygons have their inside on the left of each edge.
		return FVector2D(-Direction.Y, Direction.X);
	}

	/** Orientation of C relative to the line AB: >0 left, <0 right. */
	double Orient(const FVector2D& A, const FVector2D& B, const FVector2D& C)
	{
		return Cross(B - A, C - A);
	}

	/** How nearly straight back an edge must run along the one before for the corner between them to be a spike's tip, as
	 *  a sine; and how short an edge is none, cm. */
	constexpr double SpikeSine = 1e-6;
	constexpr double NoLength = 1e-3;

	/**
	 * Takes the spikes out of a polygon -- an edge running straight back along the one before encloses nothing -- and the
	 * edges of no length: at a spike's tip the corner goes, and the edge from the corner before to the one after runs the
	 * way the longer of the two did, with its tag and, where Distances is given, its distance. Whether any went.
	 */
	bool RemoveSpikes(FDreamCityTrackedPolygon& Polygon, TArray<double>* Distances)
	{
		bool bAny = false;
		bool bChanged = true;
		while (bChanged && Polygon.Num() >= 3)
		{
			bChanged = false;
			const int32 Count = Polygon.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Before = (Index + Count - 1) % Count;
				const FVector2D In = Polygon.Points[Index] - Polygon.Points[Before];
				const FVector2D Out = Polygon.Points[(Index + 1) % Count] - Polygon.Points[Index];
				const double InLength = In.Size();
				const double OutLength = Out.Size();
				const bool bNone = OutLength <= NoLength;
				const bool bTip = !bNone && InLength > NoLength && FVector2D::DotProduct(In, Out) < 0.0 && FMath::Abs(Cross(In, Out)) <= SpikeSine * InLength * OutLength;
				if (!bNone && !bTip)
				{
					continue;
				}
				// The edge before now runs on to the corner after; where it ran back the shorter way, it takes the other's place.
				if (bTip && OutLength > InLength)
				{
					Polygon.Edges[Before] = Polygon.Edges[Index];
					if (Distances)
					{
						(*Distances)[Before] = (*Distances)[Index];
					}
				}
				Polygon.Points.RemoveAt(Index);
				Polygon.Edges.RemoveAt(Index);
				if (Distances)
				{
					Distances->RemoveAt(Index);
				}
				bAny = bChanged = true;
				break;
			}
		}
		if (Polygon.Num() < 3)
		{
			Polygon.Points.Reset();
			Polygon.Edges.Reset();
		}
		return bAny;
	}

	bool OnSegment(const FVector2D& A, const FVector2D& B, const FVector2D& P)
	{
		return FMath::Min(A.X, B.X) - ClipEpsilon <= P.X && P.X <= FMath::Max(A.X, B.X) + ClipEpsilon
			&& FMath::Min(A.Y, B.Y) - ClipEpsilon <= P.Y && P.Y <= FMath::Max(A.Y, B.Y) + ClipEpsilon;
	}

	bool SegmentsTouch(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double O1 = Orient(A, B, C);
		const double O2 = Orient(A, B, D);
		const double O3 = Orient(C, D, A);
		const double O4 = Orient(C, D, B);
		const double Tolerance = 1e-9 * FMath::Max(1.0, (B - A).Size() * (D - C).Size());
		const auto Sign = [Tolerance](const double Value)
		{
			return Value > Tolerance ? 1 : Value < -Tolerance ? -1 : 0;
		};
		const int32 S1 = Sign(O1);
		const int32 S2 = Sign(O2);
		const int32 S3 = Sign(O3);
		const int32 S4 = Sign(O4);
		if (S1 != S2 && S3 != S4 && S1 != 0 && S2 != 0 && S3 != 0 && S4 != 0)
		{
			return true;
		}
		return (S1 == 0 && OnSegment(A, B, C)) || (S2 == 0 && OnSegment(A, B, D)) || (S3 == 0 && OnSegment(C, D, A)) || (S4 == 0 && OnSegment(C, D, B));
	}

	/** Mitred offset of a polygon that may be concave; see DreamCity::Polygon::Offset. */
	bool MiterOffset(const FDreamCityTrackedPolygon& In, const TArrayView<const double> Inward, FDreamCityTrackedPolygon& Out)
	{
		const int32 Count = In.Num();
		TArray<FVector2D> Directions;
		TArray<FVector2D> Normals;
		TArray<double> Lines;
		Directions.SetNum(Count);
		Normals.SetNum(Count);
		Lines.SetNum(Count);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FVector2D& A = In.Points[Edge];
			const FVector2D& B = In.Points[(Edge + 1) % Count];
			Directions[Edge] = (B - A).GetSafeNormal();
			if (Directions[Edge].IsZero())
			{
				return false;
			}
			Normals[Edge] = InwardNormal(Directions[Edge]);
			Lines[Edge] = FVector2D::DotProduct(Normals[Edge], A) + Inward[Edge];
		}

		TArray<int32> Active;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			Active.Add(Edge);
		}

		for (int32 Round = 0; Round <= Count; ++Round)
		{
			const int32 Live = Active.Num();
			if (Live < 3)
			{
				return false;
			}

			// Per live edge, the one or two vertices it starts with: two where it continues its predecessor in a
			// straight line but at another distance, so a step joins them.
			FDreamCityTrackedPolygon Candidate;
			// Per slot, the first vertex it emitted (where the previous edge ends) and the vertex its own edge
			// starts at; they differ only at a step.
			TArray<int32> FirstOf;
			TArray<int32> StartOf;
			FirstOf.SetNum(Live);
			StartOf.SetNum(Live);
			for (int32 Slot = 0; Slot < Live; ++Slot)
			{
				const int32 Previous = Active[(Slot + Live - 1) % Live];
				const int32 Current = Active[Slot];
				const double Denominator = Cross(Directions[Previous], Directions[Current]);
				if (FMath::Abs(Denominator) < 1e-9)
				{
					if ((Previous + 1) % Count != Current || FVector2D::DotProduct(Directions[Previous], Directions[Current]) < 0)
					{
						return false;
					}
					const FVector2D& Shared = In.Points[Current];
					if (FMath::Abs(Inward[Previous] - Inward[Current]) < 1e-9)
					{
						FirstOf[Slot] = StartOf[Slot] = Candidate.Points.Add(Shared + Normals[Current] * Inward[Current]);
						Candidate.Edges.Add(In.Edges[Current]);
					}
					else
					{
						FirstOf[Slot] = Candidate.Points.Add(Shared + Normals[Previous] * Inward[Previous]);
						Candidate.Edges.Add(In.Edges[Current]);
						StartOf[Slot] = Candidate.Points.Add(Shared + Normals[Current] * Inward[Current]);
						Candidate.Edges.Add(In.Edges[Current]);
					}
					continue;
				}
				// Solve Np . p = Lp and Nc . p = Lc.
				const FVector2D& Np = Normals[Previous];
				const FVector2D& Nc = Normals[Current];
				const double Determinant = Np.X * Nc.Y - Np.Y * Nc.X;
				const FVector2D Point(
					(Lines[Previous] * Nc.Y - Np.Y * Lines[Current]) / Determinant,
					(Np.X * Lines[Current] - Lines[Previous] * Nc.X) / Determinant);
				if ((Previous + 1) % Count == Current && FVector2D::DotProduct(Directions[Previous], Directions[Current]) > 0)
				{
					const FVector2D& Shared = In.Points[Current];
					const double Reach = MiterLimit * FMath::Max(FMath::Abs(Inward[Previous]), FMath::Abs(Inward[Current]));
					if (FVector2D::DistSquared(Point, Shared) > Reach * Reach)
					{
						FirstOf[Slot] = Candidate.Points.Add(Shared + Np * Inward[Previous]);
						Candidate.Edges.Add(In.Edges[Current]);
						StartOf[Slot] = Candidate.Points.Add(Shared + Nc * Inward[Current]);
						Candidate.Edges.Add(In.Edges[Current]);
						continue;
					}
				}
				FirstOf[Slot] = StartOf[Slot] = Candidate.Points.Add(Point);
				Candidate.Edges.Add(In.Edges[Current]);
			}

			// An edge whose offset runs backwards has shrunk past nothing: drop it and meet its neighbours.
			int32 Reversed = INDEX_NONE;
			for (int32 Slot = 0; Slot < Live && Reversed == INDEX_NONE; ++Slot)
			{
				const FVector2D& Start = Candidate.Points[StartOf[Slot]];
				const FVector2D& End = Candidate.Points[FirstOf[(Slot + 1) % Live]];
				if (FVector2D::DotProduct(End - Start, Directions[Active[Slot]]) <= 0)
				{
					Reversed = Slot;
				}
			}
			if (Reversed != INDEX_NONE)
			{
				Active.RemoveAt(Reversed);
				continue;
			}

			DreamCity::Polygon::Clean(Candidate);
			if (Candidate.IsEmpty() || DreamCity::Polygon::SignedArea(Candidate.Points) <= 1e-6 || !DreamCity::Polygon::IsSimple(Candidate.Points))
			{
				return false;
			}
			Out = MoveTemp(Candidate);
			return true;
		}
		return false;
	}

	UE::Geometry::FGeneralPolygon2d Piece(TArray<FVector2D> Points)
	{
		if (DreamCity::Polygon::SignedArea(Points) < 0)
		{
			Algo::Reverse(Points);
		}
		return UE::Geometry::FGeneralPolygon2d(UE::Geometry::FPolygon2d(Points));
	}

	/**
	 * Insets a concave polygon by taking away what each edge sweeps as it moves in, and at each corner what lies
	 * within either edge's distance between their sweeps: up to the mitre where the moved edges meet near the corner,
	 * the half-plane offset; where they would meet far off -- a needle narrower than its two setbacks, two edges at
	 * different distances that run on almost straight -- only the triangle between the corner and its two moved
	 * ends, so the needle goes and the corner steps instead of a mitre flying off. Each edge of the result takes the
	 * tag of the moved edge it lies along. Of several pieces the largest is kept.
	 */
	bool BandInset(const FDreamCityTrackedPolygon& In, const TArrayView<const double> Inward, FDreamCityTrackedPolygon& Out)
	{
		const int32 Count = In.Num();
		TArray<FVector2D> Directions;
		TArray<FVector2D> Normals;
		Directions.SetNum(Count);
		Normals.SetNum(Count);
		FBox2D Bounds(ForceInit);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			Directions[Edge] = (In.Points[(Edge + 1) % Count] - In.Points[Edge]).GetSafeNormal();
			Normals[Edge] = InwardNormal(Directions[Edge]);
			Bounds += In.Points[Edge];
		}

		TArray<UE::Geometry::FGeneralPolygon2d> Taken;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (Inward[Edge] <= 1e-9 || Directions[Edge].IsZero())
			{
				continue;
			}
			const FVector2D& A = In.Points[Edge];
			const FVector2D& B = In.Points[(Edge + 1) % Count];
			const FVector2D Moved = Normals[Edge] * Inward[Edge];
			Taken.Add(Piece({ A, B, B + Moved, A + Moved }));
		}
		for (int32 Current = 0; Current < Count; ++Current)
		{
			const int32 Previous = (Current + Count - 1) % Count;
			if ((Inward[Previous] <= 1e-9 && Inward[Current] <= 1e-9) || Directions[Previous].IsZero() || Directions[Current].IsZero())
			{
				continue;
			}
			const FVector2D& Corner = In.Points[Current];
			const FVector2D OnPrevious = Corner + Normals[Previous] * Inward[Previous];
			const FVector2D OnCurrent = Corner + Normals[Current] * Inward[Current];
			const double Turn = Cross(Directions[Previous], Directions[Current]);
			const double Reach = MiterLimit * FMath::Max(Inward[Previous], Inward[Current]);
			if (FMath::Abs(Turn) > 1e-9)
			{
				const double Along = Cross(OnCurrent - OnPrevious, Directions[Current]) / Turn;
				const FVector2D Mitre = OnPrevious + Directions[Previous] * Along;
				if (FVector2D::DistSquared(Mitre, Corner) <= Reach * Reach)
				{
					Taken.Add(Piece({ Corner, OnPrevious, Mitre, OnCurrent }));
					continue;
				}
			}
			if (FMath::Abs(Cross(OnPrevious - Corner, OnCurrent - Corner)) > 1e-9)
			{
				Taken.Add(Piece({ Corner, OnPrevious, OnCurrent }));
			}
		}

		// Taken away in one go: the pieces overlap, and the non-zero rule joins them. (Joined first, the bands round a
		// polygon whose every edge moves would make a ring, and its hole would have to survive the round trip.)
		TArray<UE::Geometry::FGeneralPolygon2d> Left;
		const UE::Geometry::FGeneralPolygon2d Whole = Piece(In.Points);
		UE::Geometry::PolygonsDifference(MakeArrayView(&Whole, 1), Taken, Left);
		const UE::Geometry::FGeneralPolygon2d* Largest = nullptr;
		double LargestArea = 0;
		for (const UE::Geometry::FGeneralPolygon2d& Each : Left)
		{
			const double Area = FMath::Abs(DreamCity::Polygon::SignedArea(Each.GetOuter().GetVertices()));
			if (Area > LargestArea)
			{
				Largest = &Each;
				LargestArea = Area;
			}
		}
		if (!Largest || LargestArea <= 1e-6)
		{
			return false;
		}

		// Where a piece taken away ran along an edge that stays, the boundary can run out and straight back: drop
		// such spikes, and repeated points.
		TArray<FVector2D> Points(Largest->GetOuter().GetVertices());
		if (DreamCity::Polygon::SignedArea(Points) < 0)
		{
			Algo::Reverse(Points);
		}
		const double Tolerance = 1e-7 * FMath::Max(1.0, Bounds.GetSize().GetMax());
		for (bool bChanged = true; bChanged && Points.Num() >= 3;)
		{
			bChanged = false;
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& Before = Points[(Index + Points.Num() - 1) % Points.Num()];
				const FVector2D& Here = Points[Index];
				const FVector2D& After = Points[(Index + 1) % Points.Num()];
				const FVector2D InDirection = Here - Before;
				const FVector2D OutDirection = After - Here;
				const bool bRepeated = InDirection.SizeSquared() <= Tolerance * Tolerance;
				const bool bSpike = FVector2D::DotProduct(InDirection, OutDirection) < 0
					&& FMath::Abs(Cross(InDirection, OutDirection)) <= Tolerance * FMath::Max(InDirection.Size(), OutDirection.Size());
				if (bRepeated || bSpike)
				{
					Points.RemoveAt(Index);
					bChanged = true;
					break;
				}
			}
		}
		if (Points.Num() < 3)
		{
			return false;
		}

		// Each edge takes the tag of the moved edge it lies along; a step lies along none, and takes the nearest's.
		FDreamCityTrackedPolygon Result;
		Result.Points = Points;
		Result.Edges.SetNum(Points.Num());
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D& A = Points[Index];
			const FVector2D& B = Points[(Index + 1) % Points.Num()];
			const FVector2D Direction = (B - A).GetSafeNormal();
			int32 Best = INDEX_NONE;
			double BestScore = TNumericLimits<double>::Max();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (FVector2D::DotProduct(Direction, Directions[Edge]) <= 0.5)
				{
					continue;
				}
				const double Line = FVector2D::DotProduct(Normals[Edge], In.Points[Edge]) + FMath::Max(Inward[Edge], 0.0);
				const double Score = FMath::Max(FMath::Abs(FVector2D::DotProduct(Normals[Edge], A) - Line), FMath::Abs(FVector2D::DotProduct(Normals[Edge], B) - Line));
				if (Score < BestScore)
				{
					BestScore = Score;
					Best = Edge;
				}
			}
			if (Best == INDEX_NONE || BestScore > Tolerance)
			{
				const FVector2D Middle = (A + B) * 0.5;
				BestScore = TNumericLimits<double>::Max();
				for (int32 Edge = 0; Edge < Count; ++Edge)
				{
					const FVector2D Closest = FMath::ClosestPointOnSegment2D(Middle, In.Points[Edge], In.Points[(Edge + 1) % Count]);
					const double Distance = FVector2D::DistSquared(Middle, Closest);
					if (Distance < BestScore)
					{
						BestScore = Distance;
						Best = Edge;
					}
				}
			}
			Result.Edges[Index] = In.Edges[Best];
		}
		DreamCity::Polygon::Clean(Result);
		if (Result.IsEmpty() || !DreamCity::Polygon::IsSimple(Result.Points))
		{
			return false;
		}
		Out = MoveTemp(Result);
		return true;
	}
}

namespace DreamCity::Polygon
{
	double SignedArea(const TArrayView<const FVector2D> Points)
	{
		double Sum = 0;
		const int32 Count = Points.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D& A = Points[Index];
			const FVector2D& B = Points[(Index + 1) % Count];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	FVector2D Centroid(const TArrayView<const FVector2D> Points)
	{
		const int32 Count = Points.Num();
		if (Count == 0)
		{
			return FVector2D::ZeroVector;
		}
		// Relative to the first point, so a polygon far from the origin loses no precision.
		const FVector2D Origin = Points[0];
		double Area = 0;
		FVector2D Sum = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D A = Points[Index] - Origin;
			const FVector2D B = Points[(Index + 1) % Count] - Origin;
			const double Weight = A.X * B.Y - B.X * A.Y;
			Area += Weight;
			Sum += (A + B) * Weight;
		}
		if (FMath::Abs(Area) < 1e-9)
		{
			FVector2D Mean = FVector2D::ZeroVector;
			for (const FVector2D& Point : Points)
			{
				Mean += Point;
			}
			return Mean / Count;
		}
		return Origin + Sum / (3.0 * Area);
	}

	bool IsConvex(const TArrayView<const FVector2D> Points, const double Tolerance)
	{
		using namespace DreamCityPolygonPrivate;
		const int32 Count = Points.Num();
		if (Count < 3)
		{
			return false;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D& Previous = Points[(Index + Count - 1) % Count];
			const FVector2D& Here = Points[Index];
			const FVector2D& Next = Points[(Index + 1) % Count];
			const FVector2D In = Here - Previous;
			const double Length = In.Size();
			if (Length <= 0)
			{
				continue;
			}
			// How far Next lies to the right of the incoming edge's line.
			if (Cross(In, Next - Here) / Length < -Tolerance)
			{
				return false;
			}
		}
		return true;
	}

	bool IsSimple(const TArrayView<const FVector2D> Points)
	{
		using namespace DreamCityPolygonPrivate;
		const int32 Count = Points.Num();
		for (int32 First = 0; First < Count; ++First)
		{
			const FVector2D& A = Points[First];
			const FVector2D& B = Points[(First + 1) % Count];
			for (int32 Second = First + 1; Second < Count; ++Second)
			{
				if (Second == First + 1 || (First == 0 && Second == Count - 1))
				{
					continue;
				}
				if (SegmentsTouch(A, B, Points[Second], Points[(Second + 1) % Count]))
				{
					return false;
				}
			}
		}
		return true;
	}

	bool Contains(const TArrayView<const FVector2D> Points, const FVector2D& Point)
	{
		bool bInside = false;
		const int32 Count = Points.Num();
		for (int32 Index = 0, Previous = Count - 1; Index < Count; Previous = Index++)
		{
			const FVector2D& A = Points[Index];
			const FVector2D& B = Points[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y))
			{
				const double CrossX = A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y);
				if (Point.X < CrossX)
				{
					bInside = !bInside;
				}
			}
		}
		return bInside;
	}

	double Inradius(const TArrayView<const FVector2D> Points, const double Precision)
	{
		const int32 Count = Points.Num();
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Points)
		{
			Bounds += Point;
		}
		const FVector2D Size = Count >= 3 ? Bounds.GetSize() : FVector2D::ZeroVector;
		if (Size.X <= 0.0 || Size.Y <= 0.0)
		{
			return 0.0;
		}
		// How far a point is from the polygon's edges, inside it; negative outside.
		const auto Reach = [&Points, Count](const FVector2D& Point)
		{
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, FMath::ClosestPointOnSegment2D(Point, Points[Index], Points[(Index + 1) % Count])));
			}
			return Contains(Points, Point) ? Nearest : -Nearest;
		};
		// Square cells, the most promising -- the furthest a point in it could be inside -- looked into first, each split in four
		// until none could beat the best found by more than Precision.
		struct FCell
		{
			FVector2D Middle;
			double Half = 0.0;
			double Here = 0.0;
			double Most = 0.0;
		};
		const auto Make = [&Reach](const FVector2D& Middle, const double Half)
		{
			const double Here = Reach(Middle);
			return FCell{ Middle, Half, Here, Here + Half * UE_SQRT_2 };
		};
		const auto Promising = [](const FCell& A, const FCell& B) { return A.Most > B.Most; };
		TArray<FCell> Heap;
		const double Side = FMath::Min(Size.X, Size.Y);
		for (double X = Bounds.Min.X; X < Bounds.Max.X; X += Side)
		{
			for (double Y = Bounds.Min.Y; Y < Bounds.Max.Y; Y += Side)
			{
				Heap.HeapPush(Make(FVector2D(X, Y) + FVector2D(Side, Side) * 0.5, Side * 0.5), Promising);
			}
		}
		FCell Best = Make(Centroid(Points), 0.0);
		const FCell Middle = Make(Bounds.GetCenter(), 0.0);
		Best = Middle.Here > Best.Here ? Middle : Best;
		while (!Heap.IsEmpty())
		{
			FCell Cell;
			Heap.HeapPop(Cell, Promising);
			if (Cell.Here > Best.Here)
			{
				Best = Cell;
			}
			if (Cell.Most - Best.Here <= FMath::Max(Precision, 1e-3))
			{
				continue;
			}
			const double Quarter = Cell.Half * 0.5;
			for (const FVector2D Step : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
			{
				Heap.HeapPush(Make(Cell.Middle + Step * Quarter, Quarter), Promising);
			}
		}
		return FMath::Max(Best.Here, 0.0);
	}

	TArray<TArray<FVector2D>> InsideBox(const TArrayView<const FVector2D> Points, const FBox2D& Box)
	{
		using namespace DreamCityPolygonPrivate;
		TArray<TArray<FVector2D>> Out;
		if (Points.Num() < 3 || !Box.bIsValid)
		{
			return Out;
		}
		const UE::Geometry::FGeneralPolygon2d Subject = DreamCityPolygonPrivate::Piece(TArray<FVector2D>(Points.GetData(), Points.Num()));
		const UE::Geometry::FGeneralPolygon2d Clip = DreamCityPolygonPrivate::Piece({ Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y) });
		TArray<UE::Geometry::FGeneralPolygon2d> Pieces;
		UE::Geometry::PolygonsIntersection(MakeArrayView(&Subject, 1), MakeArrayView(&Clip, 1), Pieces);
		for (const UE::Geometry::FGeneralPolygon2d& Each : Pieces)
		{
			// A simple polygon and a box leave no holes between them.
			TArray<FVector2D>& Part = Out.AddDefaulted_GetRef();
			for (const FVector2D& Point : Each.GetOuter().GetVertices())
			{
				Part.Emplace(Point.X, Point.Y);
			}
			if (SignedArea(Part) < 0)
			{
				Algo::Reverse(Part);
			}
		}
		return Out;
	}

	void ClipHalfPlane(FDreamCityTrackedPolygon& Polygon, const FVector2D& Normal, const double Offset, const int32 CutTag)
	{
		using namespace DreamCityPolygonPrivate;
		const int32 Count = Polygon.Num();
		if (Count == 0)
		{
			return;
		}
		TArray<FVector2D> Points;
		TArray<int32> Incoming;
		Points.Reserve(Count + 2);
		Incoming.Reserve(Count + 2);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D& Start = Polygon.Points[Index];
			const FVector2D& End = Polygon.Points[(Index + 1) % Count];
			const int32 Tag = Polygon.Edges[Index];
			const double StartSide = FVector2D::DotProduct(Normal, Start) - Offset;
			const double EndSide = FVector2D::DotProduct(Normal, End) - Offset;
			const bool bStartIn = StartSide >= -ClipEpsilon;
			const bool bEndIn = EndSide >= -ClipEpsilon;
			if (bStartIn && bEndIn)
			{
				Points.Add(End);
				Incoming.Add(Tag);
			}
			else if (bStartIn)
			{
				Points.Add(Start + (End - Start) * (StartSide / (StartSide - EndSide)));
				Incoming.Add(Tag);
			}
			else if (bEndIn)
			{
				Points.Add(Start + (End - Start) * (StartSide / (StartSide - EndSide)));
				Incoming.Add(CutTag);
				Points.Add(End);
				Incoming.Add(Tag);
			}
		}
		// The edge leaving point k is the edge that arrives at point k + 1.
		const int32 Kept = Points.Num();
		Polygon.Points = MoveTemp(Points);
		Polygon.Edges.SetNum(Kept);
		for (int32 Index = 0; Index < Kept; ++Index)
		{
			Polygon.Edges[Index] = Incoming[(Index + 1) % Kept];
		}
		Clean(Polygon);
	}

	bool Offset(const FDreamCityTrackedPolygon& In, const TArrayView<const double> Inward, FDreamCityTrackedPolygon& Out)
	{
		using namespace DreamCityPolygonPrivate;
		const int32 Count = In.Num();
		if (Count < 3 || Inward.Num() != Count)
		{
			return false;
		}
		// A spike encloses nothing and no edge of it can move: its tip goes first, and what is moved is what is left.
		{
			FDreamCityTrackedPolygon Unspiked = In;
			TArray<double> UnspikedInward(Inward.GetData(), Inward.Num());
			if (DreamCityPolygonPrivate::RemoveSpikes(Unspiked, &UnspikedInward))
			{
				return Unspiked.Num() >= 3 && Offset(Unspiked, UnspikedInward, Out);
			}
		}
		const auto Finish = [&Out]()
		{
			DreamCityPolygonPrivate::RemoveSpikes(Out, nullptr);
			return Out.Num() >= 3;
		};
		bool bAnyMove = false;
		bool bAnyOutward = false;
		for (const double Distance : Inward)
		{
			if (!FMath::IsFinite(Distance))
			{
				return false;
			}
			bAnyMove |= FMath::Abs(Distance) > 1e-9;
			bAnyOutward |= Distance < -1e-9;
		}
		if (!bAnyMove)
		{
			Out = In;
			return true;
		}

		// Mitred: an edge of no length has no way to move, so it goes and its neighbours meet.
		const auto Mitred = [&In, &Inward, Count](FDreamCityTrackedPolygon& Result)
		{
			FDreamCityTrackedPolygon Kept;
			TArray<double> KeptInward;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (FVector2D::DistSquared(In.Points[Edge], In.Points[(Edge + 1) % Count]) > 1e-8)
				{
					Kept.Points.Add(In.Points[Edge]);
					Kept.Edges.Add(In.Edges[Edge]);
					KeptInward.Add(Inward[Edge]);
				}
			}
			return Kept.Num() >= 3 && MiterOffset(Kept, KeptInward, Result);
		};

		if (IsConvex(In.Points))
		{
			FDreamCityTrackedPolygon Result;
			if (!bAnyOutward)
			{
				// Insetting a convex polygon: cut it by each moved edge's half-plane. Edges that do not move are
				// never touched, so they keep their exact coordinates.
				Result = In;
			}
			else
			{
				// Something moves out: start from a box well beyond everything and cut it by every half-plane.
				FBox2D Bounds(ForceInit);
				for (const FVector2D& Point : In.Points)
				{
					Bounds += Point;
				}
				double Reach = Bounds.GetSize().GetMax();
				for (const double Distance : Inward)
				{
					Reach += FMath::Abs(Distance);
				}
				Reach = Reach * 4.0 + 100.0;
				const FVector2D Center = Bounds.GetCenter();
				Result.Points = {
					Center + FVector2D(-Reach, -Reach), Center + FVector2D(Reach, -Reach),
					Center + FVector2D(Reach, Reach), Center + FVector2D(-Reach, Reach) };
				Result.Edges = { MIN_int32, MIN_int32, MIN_int32, MIN_int32 };
			}
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (!bAnyOutward && Inward[Edge] <= 1e-9)
				{
					continue;
				}
				const FVector2D& A = In.Points[Edge];
				const FVector2D Direction = (In.Points[(Edge + 1) % Count] - A).GetSafeNormal();
				if (Direction.IsZero())
				{
					continue;
				}
				const FVector2D Normal = InwardNormal(Direction);
				ClipHalfPlane(Result, Normal, FVector2D::DotProduct(Normal, A) + Inward[Edge], In.Edges[Edge]);
				if (Result.IsEmpty())
				{
					return false;
				}
			}
			if (Result.Edges.Contains(MIN_int32) || SignedArea(Result.Points) <= 1e-6)
			{
				return false;
			}
			// Moved out, two edges that run on almost straight at different distances meet far off, and the half-planes
			// reach out to there: where a corner lies further from the polygon than a mitre may, it is mitred instead, and
			// steps.
			if (bAnyOutward)
			{
				double Most = 0;
				for (const double Distance : Inward)
				{
					Most = FMath::Max(Most, FMath::Abs(Distance));
				}
				const bool bFar = Result.Points.ContainsByPredicate([&In, Count, Most](const FVector2D& Point)
				{
					double Nearest = TNumericLimits<double>::Max();
					for (int32 Edge = 0; Edge < Count; ++Edge)
					{
						const FVector2D& A = In.Points[Edge];
						const FVector2D& B = In.Points[(Edge + 1) % Count];
						const FVector2D Along = B - A;
						const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
						Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, A + Along * T));
					}
					return Nearest > MiterLimit * Most + 1.0;
				});
				FDreamCityTrackedPolygon Stepped;
				if (bFar && Mitred(Stepped))
				{
					Out = MoveTemp(Stepped);
					return Finish();
				}
			}
			Out = MoveTemp(Result);
			return Finish();
		}

		if (bAnyOutward)
		{
			if (Mitred(Out))
			{
				return Finish();
			}
			// Crossing itself: what moves out first, by itself, then what moves in, by the distance of the edge it came from.
			TArray<double> Outward;
			TMap<int32, double> InwardOf;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				Outward.Add(FMath::Min(Inward[Edge], 0.0));
				if (Inward[Edge] > 1e-9)
				{
					double& Distance = InwardOf.FindOrAdd(In.Edges[Edge], 0.0);
					Distance = FMath::Max(Distance, Inward[Edge]);
				}
			}
			FDreamCityTrackedPolygon Grown;
			if (InwardOf.IsEmpty() || !Offset(In, Outward, Grown))
			{
				return false;
			}
			TArray<double> Then;
			for (const int32 Tag : Grown.Edges)
			{
				Then.Add(InwardOf.FindRef(Tag));
			}
			return Offset(Grown, Then, Out);
		}
		return BandInset(In, Inward, Out) && Finish();
	}

	void Clean(FDreamCityTrackedPolygon& Polygon, const double Tolerance)
	{
		using namespace DreamCityPolygonPrivate;
		bool bChanged = true;
		while (bChanged && Polygon.Num() >= 2)
		{
			bChanged = false;
			const int32 Count = Polygon.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector2D& Here = Polygon.Points[Index];
				const FVector2D& Next = Polygon.Points[(Index + 1) % Count];
				if (FVector2D::Distance(Here, Next) <= Tolerance)
				{
					// A zero-length edge disappears; its neighbours keep their tags.
					Polygon.Points.RemoveAt(Index);
					Polygon.Edges.RemoveAt(Index);
					bChanged = true;
					break;
				}
				const int32 PreviousEdge = (Index + Count - 1) % Count;
				if (Polygon.Edges[PreviousEdge] == Polygon.Edges[Index])
				{
					const FVector2D& Previous = Polygon.Points[PreviousEdge];
					const FVector2D In = Here - Previous;
					const FVector2D Out = Next - Here;
					if (FVector2D::DotProduct(In, Out) > 0 && FMath::Abs(Cross(In, Out)) <= Tolerance * FMath::Max(In.Size(), Out.Size()))
					{
						// A straight continuation of the same edge: the vertex carries nothing.
						Polygon.Points.RemoveAt(Index);
						Polygon.Edges.RemoveAt(Index);
						bChanged = true;
						break;
					}
				}
			}
		}
		if (Polygon.Num() < 3)
		{
			Polygon.Points.Reset();
			Polygon.Edges.Reset();
		}
	}

	void StartAtSmallestTag(FDreamCityTrackedPolygon& Polygon)
	{
		const int32 Count = Polygon.Num();
		int32 Smallest = MAX_int32;
		for (const int32 Tag : Polygon.Edges)
		{
			if (Tag >= 0)
			{
				Smallest = FMath::Min(Smallest, Tag);
			}
		}
		if (Smallest == MAX_int32)
		{
			return;
		}
		int32 Start = INDEX_NONE;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Polygon.Edges[Index] == Smallest && Polygon.Edges[(Index + Count - 1) % Count] != Smallest)
			{
				Start = Index;
				break;
			}
		}
		if (Start <= 0)
		{
			return;
		}
		TArray<FVector2D> Points;
		TArray<int32> Edges;
		for (int32 Offset = 0; Offset < Count; ++Offset)
		{
			Points.Add(Polygon.Points[(Start + Offset) % Count]);
			Edges.Add(Polygon.Edges[(Start + Offset) % Count]);
		}
		Polygon.Points = MoveTemp(Points);
		Polygon.Edges = MoveTemp(Edges);
	}
}
