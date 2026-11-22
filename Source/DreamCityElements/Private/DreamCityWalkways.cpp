// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWalkways.h"

#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityWalkedLine.h"

namespace DreamCityWalkwaysPrivate
{
	/** How finely the street is walked to find where it lies inside the boundary, and a stair laid along it, cm. */
	constexpr double Step = 100.0;
	constexpr double StairStep = 200.0;

	/** How far a stair keeps from another street's line, cm. */
	constexpr double Clear = 300.0;
}

namespace DreamCity
{
	bool MakeWalkways(const TConstArrayView<FVector> Street, const FDreamCityWalkwaySpec& Spec, TArray<FDreamCityWalkwayLine>& OutLines, FString& OutError)
	{
		using namespace DreamCityWalkwaysPrivate;
		OutLines.Reset();
		if (Spec.WalkwayWidth + Spec.StairWidth + WalkwayStairFromKerb > Spec.Sidewalk + 1.0)
		{
			OutError = FString::Printf(TEXT("a walkway %.0f cm wide and a stair %.0f cm wide do not fit side by side on a sidewalk %.0f cm wide"),
				Spec.WalkwayWidth, Spec.StairWidth, Spec.Sidewalk);
			return false;
		}
		const FDreamCityWalkedLine Walked(Street);
		double From = 0.0;
		double To = 0.0;
		const bool bInside = Walked.Points.Num() >= 2 && Walked.LongestInside(Spec.Boundary, Step, From, To);
		From = FMath::Max(From + Spec.Inset, Spec.AlongFrom);
		To = FMath::Min(To - Spec.Inset, Spec.AlongTo);
		if (!bInside || To - From <= Step)
		{
			OutError = TEXT("too little of its street lies inside the city for walkways over it");
			return false;
		}

		// Where a point Across the street's middle lies at a station along it, Up over the street there (a driver's right, in
		// Unreal's world: along +X, +Y).
		const auto Beside = [&Walked](const double Station, const double Across, const double Up)
		{
			FVector2D Way;
			const FVector Middle = Walked.At(Station, Way);
			return FVector(FVector2D(Middle) + FVector2D(-Way.Y, Way.X) * Across, Middle.Z + Up);
		};
		const double Floor = Spec.Kerb + Spec.Height;
		const double WalkwayAt = Spec.HalfWidth + Spec.Sidewalk - Spec.WalkwayWidth * 0.5;
		const double StairAt = Spec.HalfWidth + WalkwayStairFromKerb + Spec.StairWidth * 0.5;

		// The walkways, one a side, right first.
		for (const double Side : { 1.0, -1.0 })
		{
			FDreamCityWalkwayLine& Walkway = OutLines.AddDefaulted_GetRef();
			Walkway.Label = Side > 0.0 ? TEXT("right") : TEXT("left");
			Walkway.Points.Add(Beside(From, Side * WalkwayAt, Floor));
			for (const double Station : Walked.Stations)
			{
				if (Station > From + 1.0 && Station < To - 1.0)
				{
					Walkway.Points.Add(Beside(Station, Side * WalkwayAt, Floor));
				}
			}
			Walkway.Points.Add(Beside(To, Side * WalkwayAt, Floor));
		}

		// The stairs down, each side its own, the left's half a spacing on from the right's; and the stretches of the street
		// they take, which no bridge across may cross.
		const double Run = Spec.Height * Spec.StairRun;
		const double Landing = Spec.StairWidth;
		TArray<TPair<double, double>> Taken;
		for (const double Side : { 1.0, -1.0 })
		{
			int32 Count = 0;
			for (double Top = From + Spec.Entrances * (Side > 0.0 ? 0.5 : 1.0); Top + Landing + Run <= To; Top += Spec.Entrances, ++Count)
			{
				FDreamCityWalkwayLine Stair;
				Stair.Kind = EDreamCityWalkwayLine::Stair;
				Stair.Label = FString::Printf(TEXT("%s/stair/%d"), Side > 0.0 ? TEXT("right") : TEXT("left"), Count);
				// From the walkway's middle across to the stair's line, along it the landing, then down onto the sidewalk.
				Stair.Points.Add(Beside(Top, Side * WalkwayAt, Floor));
				Stair.Points.Add(Beside(Top, Side * StairAt, Floor));
				const int32 Treads = FMath::Max(1, FMath::CeilToInt32(Run / StairStep));
				for (int32 Index = 0; Index <= Treads; ++Index)
				{
					Stair.Points.Add(Beside(Top + Landing + Run * Index / Treads, Side * StairAt, Floor - Spec.Height * Index / Treads));
				}
				bool bClear = true;
				for (const FVector& Point : Stair.Points)
				{
					bClear &= Spec.Boundary.Num() < 3 || DreamCityGeometry::PointInRing(FVector2D(Point), Spec.Boundary);
					for (int32 Other = 0; bClear && Other < Spec.Others.Num(); ++Other)
					{
						const double HalfWidth = Spec.OtherHalfWidths.IsValidIndex(Other) ? Spec.OtherHalfWidths[Other] : 0.0;
						bClear &= DistanceToLine(Spec.Others[Other], FVector2D(Point)) > HalfWidth + Clear + Spec.StairWidth * 0.5;
					}
				}
				if (bClear)
				{
					OutLines.Add(MoveTemp(Stair));
					Taken.Emplace(Top - Spec.WalkwayWidth, Top + Landing + Run + Spec.WalkwayWidth);
				}
			}
		}

		// The bridges across, from one walkway's middle to the other's, each on past a stair's stretch it would cross.
		int32 Count = 0;
		for (double Asked = From + Spec.Crossings * 0.5; Spec.Crossings > 0.0 && Asked < To; Asked += Spec.Crossings, ++Count)
		{
			double At = Asked;
			for (bool bMoved = true; bMoved;)
			{
				bMoved = false;
				for (const TPair<double, double>& Stretch : Taken)
				{
					if (At > Stretch.Key && At < Stretch.Value)
					{
						At = Stretch.Value;
						bMoved = true;
					}
				}
			}
			if (At >= To)
			{
				continue;
			}
			FDreamCityWalkwayLine& Crossing = OutLines.AddDefaulted_GetRef();
			Crossing.Kind = EDreamCityWalkwayLine::Crossing;
			Crossing.Label = FString::Printf(TEXT("crossing/%d"), Count);
			Crossing.Points = { Beside(At, WalkwayAt, Floor), Beside(At, -WalkwayAt, Floor) };
		}
		return true;
	}
}

namespace DreamCity
{
	void MarkWalkways(FDreamCityLayout& Layout)
	{
		// The raised ways for people on foot, by the squares their middles pass through.
		constexpr double Square = 4000.0;
		const auto SquareOf = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square)); };
		const FDreamCityNetwork& Network = Layout.Network;
		TMap<FIntPoint, TArray<int32>> WaysIn;
		for (int32 Edge = 0; Edge < Network.SubEdges.Num() && Edge < Layout.Streets.Roads.Num(); ++Edge)
		{
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			if (Sub.Layer <= 0 || !Layout.Streets.Roads[Edge].bFoot)
			{
				continue;
			}
			TSet<FIntPoint> Squares;
			for (int32 Index = 0; Index + 1 < Sub.Points.Num(); ++Index)
			{
				const FVector2D A(Sub.Points[Index]);
				const FVector2D B(Sub.Points[Index + 1]);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / (Square * 0.5)));
				for (int32 Piece = 0; Piece <= Steps; ++Piece)
				{
					Squares.Add(SquareOf(FMath::Lerp(A, B, double(Piece) / Steps)));
				}
			}
			for (const FIntPoint& Each : Squares)
			{
				WaysIn.FindOrAdd(Each).Add(Edge);
			}
		}
		if (WaysIn.IsEmpty())
		{
			return;
		}
		const double Along = FMath::Cos(FMath::DegreesToRadians(20.0));
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			double Highest = -TNumericLimits<double>::Max();
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
			{
				if (Lot.Edges[Edge].Category != EDreamCityEdgeCategory::Front)
				{
					continue;
				}
				const FVector2D A = Lot.Polygon[Edge];
				const FVector2D B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
				const double Length = FVector2D::Distance(A, B);
				if (Length <= KINDA_SMALL_NUMBER)
				{
					continue;
				}
				// The footprint winds with its inside on the left of each edge: out is on its right.
				const FVector2D Middle = (A + B) * 0.5;
				const FVector2D Way = (B - A) / Length;
				const FVector2D Out(Way.Y, -Way.X);
				double Nearest = WalkwayReach;
				double Z = 0.0;
				bool bFound = false;
				const FIntPoint Home = SquareOf(Middle);
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					for (int32 DY = -1; DY <= 1; ++DY)
					{
						for (const int32 Candidate : WaysIn.FindRef(Home + FIntPoint(DX, DY)))
						{
							const TArray<FVector>& Points = Network.SubEdges[Candidate].Points;
							for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
							{
								double T = 0.0;
								const FVector2D P(Points[Index]);
								const FVector2D Q(Points[Index + 1]);
								DreamCityGeometry::DistanceToSegment(Middle, P, Q, T);
								const FVector2D Offset = FMath::Lerp(P, Q, T) - Middle;
								const double Ahead = FVector2D::DotProduct(Offset, Out);
								if (Ahead > 0.0 && Ahead <= Nearest && FMath::Abs(FVector2D::DotProduct(Offset, Way)) <= Length * 0.5
									&& FMath::Abs(FVector2D::DotProduct((Q - P).GetSafeNormal(), Way)) >= Along)
								{
									Nearest = Ahead;
									Z = FMath::Lerp(Points[Index].Z, Points[Index + 1].Z, T);
									bFound = true;
								}
							}
						}
					}
				}
				if (bFound)
				{
					Highest = FMath::Max(Highest, Z);
				}
			}
			if (Highest > -TNumericLimits<double>::Max())
			{
				Lot.Values.Add(LotValues::Walkway, Highest - Lot.BaseZ);
			}
		}
	}

	TArray<FDreamCityWalkwayFront> WalkwayFronts(const FDreamCityLayout& Layout)
	{
		// The floors of the raised ways for people on foot: each one's middle and half its width.
		struct FWay
		{
			const TArray<FVector>* Line = nullptr;
			double Half = 0.0;
			FBox2D Bounds = FBox2D(ForceInit);
		};
		const FDreamCityNetwork& Network = Layout.Network;
		TArray<FWay> Ways;
		for (int32 Edge = 0; Edge < Network.SubEdges.Num() && Edge < Layout.Streets.Roads.Num(); ++Edge)
		{
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			if (Sub.Layer <= 0 || !Layout.Streets.Roads[Edge].bFoot || Sub.Points.Num() < 2)
			{
				continue;
			}
			FWay& Way = Ways.AddDefaulted_GetRef();
			Way.Line = &Sub.Points;
			Way.Half = FMath::Max(Sub.Width, 0.0) * 0.5 + FMath::Max(Sub.Sidewalk, 0.0);
			for (const FVector& Point : Sub.Points)
			{
				Way.Bounds += FVector2D(Point);
			}
			Way.Bounds = Way.Bounds.ExpandBy(Way.Half);
		}
		// Whether a way's floor lies at Point, Floor high.
		const auto Floored = [&Ways](const FVector2D& Point, const double Floor)
		{
			return Ways.ContainsByPredicate([&Point, Floor](const FWay& Way)
			{
				if (!Way.Bounds.IsInside(Point))
				{
					return false;
				}
				const TArray<FVector>& Line = *Way.Line;
				for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
				{
					double T = 0.0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T);
					if (Distance <= Way.Half && FMath::Abs(FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T) - Floor) <= WalkwayFrontRise)
					{
						return true;
					}
				}
				return false;
			});
		};

		TArray<FDreamCityWalkwayFront> Fronts;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const double* Walkway = Lot.Values.Find(LotValues::Walkway);
			if (!Walkway)
			{
				continue;
			}
			const double Floor = Lot.BaseZ + *Walkway;
			const double Depth = FMath::Max(Lot.Values.FindRef(LotValues::StreetSetback), 0.0);
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
			{
				if (Lot.Edges[Edge].Category != EDreamCityEdgeCategory::Front)
				{
					continue;
				}
				const FVector2D A = Lot.Polygon[Edge];
				const FVector2D B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
				const double Length = FVector2D::Distance(A, B);
				if (Length <= WalkwayFrontStep)
				{
					continue;
				}
				// The footprint winds with its inside on the left of each edge: out is on its right.
				const FVector2D Way = (B - A) / Length;
				const FVector2D Out(Way.Y, -Way.X);
				const int32 Steps = FMath::CeilToInt32(Length / WalkwayFrontStep);
				int32 Start = INDEX_NONE;
				for (int32 Sample = 0; Sample <= Steps; ++Sample)
				{
					const bool bAgainst = Sample < Steps && Floored(FMath::Lerp(A, B, (Sample + 0.5) / Steps) + Out * WalkwayFrontReach, Floor);
					if (bAgainst && Start == INDEX_NONE)
					{
						Start = Sample;
					}
					else if (!bAgainst && Start != INDEX_NONE)
					{
						FDreamCityWalkwayFront& Front = Fronts.AddDefaulted_GetRef();
						Front.From = FMath::Lerp(A, B, double(Start) / Steps);
						Front.To = FMath::Lerp(A, B, double(Sample) / Steps);
						Front.Inward = -Out;
						Front.Depth = Depth;
						Front.Floor = Floor;
						Start = INDEX_NONE;
					}
				}
			}
		}
		return Fronts;
	}

	bool AgainstWalkwayFront(const TConstArrayView<FDreamCityWalkwayFront> Fronts, const FVector& Point)
	{
		const FVector2D At(Point);
		return Fronts.ContainsByPredicate([&At, &Point](const FDreamCityWalkwayFront& Front)
		{
			double T = 0.0;
			return DreamCityGeometry::DistanceToSegment(At, Front.From, Front.To, T) <= WalkwayFrontReach && FMath::Abs(Point.Z - Front.Floor) <= WalkwayFrontRise;
		});
	}
}
