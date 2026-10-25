// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStationStairs.h"

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityTransit.h"

namespace DreamCityStationStairsPrivate
{
	/** How far apart a stair's treads are drawn, and a level way's points; how finely a stair's foot is looked for along its
	 *  line, and its way walked to see what it passes over, cm. */
	constexpr double Step = 200.0;
	constexpr double Search = 50.0;
	constexpr double Walk = 100.0;

	/** How far a stair's top stands back from its platform's outer edge, on the platform, and how far under the platform's top
	 *  its way starts, out of sight, cm. */
	constexpr double OnPlatform = 30.0;
	constexpr double UnderTop = 2.0;

	/** How far in from a platform's ends a stair's way leaves it, past its own half width, cm. */
	constexpr double EndClear = 50.0;

	/** How far back from its platform's end a stair on the ground starts, on the platform, cm. */
	constexpr double OnGroundDeck = 100.0;

	/** How far a stair's foot keeps inside a sidewalk's edges; how high over a street a stair passes no lower than to cross
	 *  its carriageway; how far out, a metre at a time, it may be moved from beside its platform to find a sidewalk to come down
	 *  to, cm. */
	constexpr double SidewalkInside = 20.0;
	constexpr double OverTraffic = 250.0;
	constexpr int32 MostMoves = 10;
	constexpr double MoveStep = 100.0;

	/** A street on the ground near a station: its centreline, its half width and sidewalk, and how far round it reaches. */
	struct FStreet
	{
		const TArray<FVector>* Line = nullptr;
		double Half = 0.0;
		double Sidewalk = 0.0;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	/** What lies under a point in plan: how far it is from the middle of the street it is nearest, that street's half width,
	 *  sidewalk and height there; whether it is over a carriageway, or over a sidewalk well inside its edges, or over any part
	 *  of a street. */
	struct FUnder
	{
		bool bCarriageway = false;
		bool bSidewalk = false;
		bool bStreet = false;
		double Ground = 0.0;
		double OffMiddle = 0.0;
	};

	FUnder UnderAt(const TConstArrayView<FStreet> Streets, const FVector2D& Point)
	{
		FUnder Out;
		for (const FStreet& Street : Streets)
		{
			if (!Street.Bounds.IsInside(Point))
			{
				continue;
			}
			const TArray<FVector>& Line = *Street.Line;
			for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
			{
				const FVector2D A(Line[Index]);
				const FVector2D B(Line[Index + 1]);
				const FVector2D Ab = B - A;
				const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / FMath::Max(Ab.SizeSquared(), 1.0), 0.0, 1.0);
				const double Distance = FVector2D::Distance(A + Ab * T, Point);
				if (Distance < Street.Half)
				{
					Out.bCarriageway = true;
				}
				if (Distance <= Street.Half + Street.Sidewalk)
				{
					Out.bStreet = true;
				}
				if (Distance >= Street.Half + SidewalkInside && Distance <= Street.Half + Street.Sidewalk - SidewalkInside)
				{
					Out.bSidewalk = true;
					Out.Ground = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
					Out.OffMiddle = FMath::Abs(Distance - Street.Half - Street.Sidewalk * 0.5);
				}
			}
		}
		Out.bSidewalk &= !Out.bCarriageway;
		return Out;
	}
}

namespace DreamCity
{
	using namespace DreamCityStationStairsPrivate;

	FDreamCityId PlatformId(const FDreamCityStation& Station, const int32 Side)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("platform")).Int(Side).Build();
	}

	TArray<FDreamCityStationStair> StationStairs(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityRailClass> RailClasses,
		const TConstArrayView<FDreamCityRoadClass> Classes, const TConstArrayView<FDreamCityRoad> Roads, const double Kerb)
	{
		using namespace DreamCity::Transit;
		TArray<FDreamCityStationStair> Out;
		for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
		{
			const FDreamCityStation& Station = Transit.Stations[Index];
			if (!Transit.Lines.IsValidIndex(Station.Line))
			{
				continue;
			}
			const FDreamCityRail& Line = Transit.Lines[Station.Line];
			const FDreamCityRailClass* RailClass = RailClasses.FindByPredicate([&Line](const FDreamCityRailClass& Each) { return Each.Name == Line.Class; });
			const FDreamCityRoadClass* StairClass = RailClass ? Classes.FindByPredicate([RailClass](const FDreamCityRoadClass& Each) { return Each.Name == RailClass->Stairs; }) : nullptr;
			// A raised line's stairs, and a line on the ground's from its platforms' ends; an underground line's are its entrances.
			if (Line.Layer < 0 || Line.bThrough || !StairClass || !StairClass->Street.bFoot)
			{
				continue;
			}
			const bool bGround = Line.Layer == 0;
			const double Length = LengthOf(Line);
			double Inner = 0.0;
			double Outer = 0.0;
			PlatformReach(Line, Inner, Outer);
			// On the ground a stair runs on from its platform's end, no wider than the platform, between the line's walls.
			const double Width = bGround ? FMath::Min(StairClass->Width, Outer - Inner - 20.0) : StairClass->Width;
			const double First = Station.Along - Line.Platform * 0.5;
			const double Last = Station.Along + Line.Platform * 0.5;
			const double From = First + Width * 0.5 + EndClear;
			const double To = Last - Width * 0.5 - EndClear;
			if (From > To || Width <= 0.0)
			{
				continue;
			}
			const double Floor = PointAt(Line, Station.Along).Z + PlatformHeight;
			// The ground the line keeps open beside it, which a stair may come down through.
			const double Open = Line.Width * 0.5 + Line.PlatformWidth + RailMargin;

			// The streets on the ground near enough to come down to.
			const FVector2D Middle(PointAt(Line, Station.Along));
			const double Reach = Line.Platform * 0.5 + StationStairReach + Open + MostMoves * MoveStep;
			TArray<FStreet> Streets;
			for (const FDreamCityRoad& Road : Roads)
			{
				const FDreamCityRoadClass* Class = Classes.FindByPredicate([&Road](const FDreamCityRoadClass& Each) { return Each.Name == Road.Class; });
				if (Road.Kind != EDreamCityRoadKind::Road || Road.Layer != 0 || Road.Width <= 0.0 || Road.Points.Num() < 2 || (Class && Class->Street.bFoot))
				{
					continue;
				}
				FStreet Street;
				Street.Line = &Road.Points;
				Street.Half = Road.Width * 0.5;
				Street.Sidewalk = FMath::Max(Road.Sidewalk, 0.0);
				for (const FVector& Point : Road.Points)
				{
					Street.Bounds += FVector2D(Point);
				}
				Street.Bounds = Street.Bounds.ExpandBy(Street.Half + Street.Sidewalk);
				if (Street.Bounds.ExpandBy(Reach).IsInside(Middle))
				{
					Streets.Add(Street);
				}
			}

			for (const int32 Side : { 1, -1 })
			{
				// Beside the platform, or moved out a metre at a time; each way along the line, the first place its foot comes onto a
				// sidewalk with room behind for the flight down to it.
				double Best = TNumericLimits<double>::Max();
				double BestAcross = 0.0;
				double BestLeave = 0.0;
				double BestTop = 0.0;
				double BestFoot = 0.0;
				double BestGround = 0.0;
				for (int32 Moved = 0; Moved <= (bGround ? 0 : MostMoves) && Best == TNumericLimits<double>::Max(); ++Moved)
				{
					const double Across = bGround ? Side * (Inner + Outer) * 0.5 : Side * (Outer + StationStairGap + Width * 0.5 + Moved * MoveStep);
					const bool bInOpen = bGround || FMath::Abs(Across) + Width * 0.5 <= Open;
					const auto Beside = [&Line, Across](const double Along) { return FVector2D(OffsetAt(Line, Along, Across)); };
					for (const int32 Way : { 1, -1 })
					{
						const double End = Way > 0 ? Last + StationStairReach : First - StationStairReach;
						for (double Foot = Station.Along; (End - Foot) * Way > 0.0; Foot += Way * Search)
						{
							if (!Line.bLoop && (Foot < 0.0 || Foot > Length))
							{
								break;
							}
							FUnder Under = UnderAt(Streets, Beside(Foot));
							if (!Under.bSidewalk)
							{
								continue;
							}
							// Come onto a sidewalk: on across it to its middle.
							for (FUnder Next = UnderAt(Streets, Beside(Foot + Way * Search)); Next.bSidewalk && Next.OffMiddle < Under.OffMiddle; Next = UnderAt(Streets, Beside(Foot + Way * Search)))
							{
								Foot += Way * Search;
								Under = Next;
							}
							const double Ground = Under.Ground + Kerb;
							const double Rise = Floor - Ground;
							if (Rise < (bGround ? 10.0 : 100.0))
							{
								continue;
							}
							// The flight up from the foot; the way leaves the platform beside its top -- on the ground, at the
							// platform's end -- level between, running on towards the foot.
							const double Top = Foot - Way * Rise * StationStairRun;
							const double Leave = bGround ? (Way > 0 ? Last : First) : FMath::Clamp(Top, From, To);
							if ((Top - Leave) * Way < -1.0 || FMath::Abs(Top - Leave) > StationStairLevel || (!Line.bLoop && (Top < 0.0 || Top > Length)))
							{
								continue;
							}
							// Out of the ground the line keeps open, only over a street; low, never over its traffic.
							bool bClear = true;
							const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(Foot - Leave) / Walk));
							for (int32 Each = 0; bClear && Each <= Steps; ++Each)
							{
								const double Along = FMath::Lerp(Leave, Foot, double(Each) / Steps);
								const double Height = FMath::Abs(Along - Foot) < FMath::Abs(Top - Foot) ? Rise * FMath::Abs(Along - Foot) / FMath::Max(FMath::Abs(Top - Foot), 1.0) : Rise;
								const FUnder Passed = UnderAt(Streets, Beside(Along));
								bClear &= (bInOpen || Passed.bStreet) && (Height >= OverTraffic || !Passed.bCarriageway);
							}
							// And the way from the platform out to the stair's line.
							for (int32 Each = 0; bClear && !bGround && !bInOpen && Each <= 4; ++Each)
							{
								const double Bridge = FMath::Lerp(Side * (Outer - OnPlatform), Across, Each / 4.0);
								bClear &= UnderAt(Streets, FVector2D(OffsetAt(Line, Leave, Bridge))).bStreet || FMath::Abs(Bridge) + Width * 0.5 <= Open;
							}
							if (bClear)
							{
								const double Cost = FMath::Abs(Top - Leave) + FMath::Abs(Foot - Top);
								if (Cost < Best)
								{
									Best = Cost;
									BestAcross = Across;
									BestLeave = Leave;
									BestTop = Top;
									BestFoot = Foot;
									BestGround = Ground;
								}
								break;
							}
						}
					}
				}
				if (Best == TNumericLimits<double>::Max())
				{
					continue;
				}
				FDreamCityStationStair& Stair = Out.AddDefaulted_GetRef();
				Stair.Station = Index;
				Stair.Side = Side;
				FDreamCityRoad& Road = Stair.Road;
				const FDreamCityId Made = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("stair")).Int(Side).Build();
				Road.Source = FGuid(static_cast<uint32>(Made.Value >> 32), static_cast<uint32>(Made.Value), 0x53544149u, static_cast<uint32>(Side + 2));
				Road.Class = StairClass->Name;
				Road.Width = Width;
				Road.Sidewalk = FMath::Max(StairClass->Sidewalk, 0.0);
				Road.Kind = EDreamCityRoadKind::Road;
				// On the platform, out to the stair's line -- on the ground, along the platform to its end -- level along it to the
				// flight, and down onto the sidewalk.
				const double Way = BestFoot > BestLeave ? 1.0 : -1.0;
				const auto Beside = [&Line, BestAcross](const double Along) { return FVector2D(OffsetAt(Line, Along, BestAcross)); };
				const FVector OnTheDeck = bGround ? OffsetAt(Line, BestLeave - Way * OnGroundDeck, BestAcross) : OffsetAt(Line, BestLeave, Side * (Outer - OnPlatform));
				Road.Points.Add(FVector(FVector2D(OnTheDeck), Floor - UnderTop));
				Road.Points.Add(FVector(Beside(BestLeave), Floor));
				const double Level = FMath::Abs(BestTop - BestLeave);
				const int32 Flat = FMath::CeilToInt32(Level / Step);
				for (int32 Point = 1; Point <= Flat; ++Point)
				{
					Road.Points.Add(FVector(Beside(BestLeave + Way * Level * Point / Flat), Floor));
				}
				const double Run = FMath::Abs(BestFoot - BestTop);
				const int32 Treads = FMath::Max(1, FMath::CeilToInt32(Run / Step));
				for (int32 Point = 1; Point <= Treads; ++Point)
				{
					const double T = double(Point) / Treads;
					Road.Points.Add(FVector(Beside(BestTop + Way * Run * T), FMath::Lerp(Floor, BestGround, T)));
				}
			}
		}
		return Out;
	}

	TArray<FDreamCityDeck> PlatformDecks(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityStationStair> Stairs)
	{
		using namespace DreamCity::Transit;
		TArray<FDreamCityDeck> Out;
		TSet<TPair<int32, int32>> Made;
		for (const FDreamCityStationStair& Stair : Stairs)
		{
			if (!Transit.Stations.IsValidIndex(Stair.Station) || Made.Contains({ Stair.Station, Stair.Side }))
			{
				continue;
			}
			Made.Add({ Stair.Station, Stair.Side });
			const FDreamCityStation& Station = Transit.Stations[Stair.Station];
			const FDreamCityRail& Line = Transit.Lines[Station.Line];
			double Inner = 0.0;
			double Outer = 0.0;
			PlatformReach(Line, Inner, Outer);
			const double First = Station.Along - Line.Platform * 0.5;
			const int32 Rows = FMath::Max(1, FMath::CeilToInt32(Line.Platform / Step));
			FDreamCityDeck& Deck = Out.AddDefaulted_GetRef();
			Deck.Id = PlatformId(Station, Stair.Side);
			Deck.Name = Station.Name;
			Deck.Z = PointAt(Line, Station.Along).Z + PlatformHeight;
			Deck.WalkInset = FMath::Max((Outer - Inner) * 0.5 - 50.0, 25.0);
			for (int32 Row = 0; Row <= Rows; ++Row)
			{
				Deck.Outline.Add(FVector2D(OffsetAt(Line, First + Line.Platform * Row / Rows, Stair.Side * Inner)));
			}
			for (int32 Row = Rows; Row >= 0; --Row)
			{
				Deck.Outline.Add(FVector2D(OffsetAt(Line, First + Line.Platform * Row / Rows, Stair.Side * Outer)));
			}
			// Counter-clockwise.
			double Area = 0.0;
			for (int32 Corner = 0; Corner < Deck.Outline.Num(); ++Corner)
			{
				Area += FVector2D::CrossProduct(Deck.Outline[Corner], Deck.Outline[(Corner + 1) % Deck.Outline.Num()]);
			}
			if (Area < 0.0)
			{
				Algo::Reverse(Deck.Outline);
			}
		}
		return Out;
	}
}
