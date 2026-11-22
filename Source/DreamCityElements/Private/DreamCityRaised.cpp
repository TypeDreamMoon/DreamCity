// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRaised.h"

#include "DreamCityGeometry.h"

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
}
