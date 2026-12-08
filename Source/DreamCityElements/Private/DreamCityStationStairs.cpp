// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStationStairs.h"

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"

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

	/** How far a point is from a line, in plan. */
	double DistanceToLine(const TArray<FVector>& Line, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D Ab = FVector2D(Line[Index + 1]) - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / FMath::Max(Ab.SizeSquared(), 1.0), 0.0, 1.0);
			Nearest = FMath::Min(Nearest, FVector2D::Distance(A + Ab * T, Point));
		}
		return Nearest;
	}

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
	FDreamCityId PlatformId(const FDreamCityStation& Station, const int32 Side)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("platform")).Int(Side).Build();
	}

	TArray<FDreamCityStationStair> StationStairs(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityRailClass> RailClasses,
		const TConstArrayView<FDreamCityRoadClass> Classes, const TConstArrayView<FDreamCityRoad> Roads, const double Kerb)
	{
		using namespace DreamCityStationStairsPrivate;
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
			if (Line.bThrough || !StairClass || !StairClass->Street.bFoot)
			{
				continue;
			}
			const bool bGround = Line.Layer == 0;
			const bool bUnder = Line.Layer < 0;
			const double Length = LengthOf(Line);
			double Inner = 0.0;
			double Outer = 0.0;
			PlatformReach(Line, Inner, Outer);
			// On the ground a stair runs on from its platform's end, no wider than the platform, between the line's walls.
			const double Width = bGround ? FMath::Min(StairClass->Width, Outer - Inner - 20.0) : StairClass->Width;
			// A raised station's escalator, beside its stair, outside it, and an underground one's beside its entrance's, behind it:
			// the two come down as one flight as wide as both and EscalatorGap between them. A line on the ground climbs to no
			// height worth one.
			const FDreamCityRoadClass* EscalatorClass = !bGround ? Classes.FindByPredicate([RailClass](const FDreamCityRoadClass& Each) { return Each.Name == RailClass->Escalator; }) : nullptr;
			if (EscalatorClass && (!EscalatorClass->Street.bFoot || EscalatorClass->Street.Moving <= 0.0 || EscalatorClass->Width <= 0.0))
			{
				EscalatorClass = nullptr;
			}
			// A raised station's lift, where its class says so: a bridge as wide as the stair, outside the escalator -- or the stair --
			// LiftGap off, level from the platform to the shaft by the flight's foot. An underground one's stands apart, on the sidewalk.
			const bool bRaisedLift = RailClass->bLift && !bGround && !bUnder;
			const double Both = (EscalatorClass ? Width + EscalatorGap + EscalatorClass->Width : Width) + (bRaisedLift ? LiftGap + Width : 0.0);
			// The escalator's own way off the platform, beside the stair's, behind it: as far back as half of each and the gap.
			const double EscalatorBack = EscalatorClass ? Width * 0.5 + EscalatorGap + EscalatorClass->Width * 0.5 : 0.0;
			// The lift's, behind that.
			const double LiftBack = (EscalatorClass ? EscalatorBack + EscalatorClass->Width * 0.5 : Width * 0.5) + LiftGap + Width * 0.5;
			const double Clear = bRaisedLift ? LiftBack + Width * 0.5 : EscalatorClass ? EscalatorBack + EscalatorClass->Width * 0.5 : Width * 0.5;
			const double First = Station.Along - Line.Platform * 0.5;
			const double Last = Station.Along + Line.Platform * 0.5;
			const double From = First + Clear + EndClear;
			const double To = Last - Clear - EndClear;
			if (From > To || Width <= 0.0)
			{
				continue;
			}
			const double Floor = PointAt(Line, Station.Along).Z + PlatformHeight;
			// The ground the line keeps open beside it, which a stair may come down through.
			const double Open = Line.Width * 0.5 + Line.PlatformWidth + MarginOf(Line);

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

			// An underground station's entrances: along each street near it, every two metres, from either side of it, down either
			// way, the shortest way to the platform that opens to the sky only where no street lies. Where the line's class names an
			// escalator, the entrance is a flight as wide as the stair, the escalator and the gap between, the stair on the street's
			// side of it; the two never meet, and the stair runs on past its foot, level, as far as the flight is wide and a metre
			// more, before it turns for the platform -- the way on clear of the escalator's foot beside it.
			for (int32 Side = 1; bUnder && Side >= -1; Side -= 2)
			{
				double Best = TNumericLimits<double>::Max();
				// The best entrance: where along its street it starts, the way back from the street and along it down, how far the
				// flight runs, and the ground and the passage on to the platform.
				FVector2D BestHere = FVector2D::ZeroVector;
				FVector2D BestBack = FVector2D::ZeroVector;
				FVector2D BestDown = FVector2D::ZeroVector;
				double BestStreet = 0.0;
				double BestRun = 0.0;
				double BestGround = 0.0;
				double BestMeets = 0.0;
				const double Landing = Both * 0.5 + 50.0;
				const double RunOn = EscalatorClass ? Both + 100.0 : 0.0;
				for (const FStreet& Street : Streets)
				{
					const TArray<FVector>& Centre = *Street.Line;
					for (int32 Piece = 0; Piece + 1 < Centre.Num(); ++Piece)
					{
						const FVector2D A(Centre[Piece]);
						const FVector2D B(Centre[Piece + 1]);
						const double Span = FVector2D::Distance(A, B);
						if (Span < 1.0)
						{
							continue;
						}
						const FVector2D Along = (B - A) / Span;
						const FVector2D Across(-Along.Y, Along.X);
						for (double At = 0.0; At <= Span; At += Step)
						{
							const FVector2D Here = A + Along * At;
							if (FVector2D::Distance(Here, Middle) > StationEntranceReach)
							{
								continue;
							}
							const double Ground = FMath::Lerp(Centre[Piece].Z, Centre[Piece + 1].Z, At / Span) + Kerb;
							const double Rise = Ground - Floor;
							if (Rise < TunnelHeadroom)
							{
								continue;
							}
							const double Run = Rise * StationStairRun;
							const double Behind = Street.Half + Street.Sidewalk + Both * 0.5;
							for (const double StreetSide : { 1.0, -1.0 })
							{
								for (const double Down : { 1.0, -1.0 })
								{
									// The landing, back to the flight's line, along it, and down to the platform's level.
									const FVector2D Top = Here + Across * (StreetSide * Behind);
									const FVector2D Turn = Top + Along * (Down * Landing);
									const FVector2D Foot = Turn + Along * (Down * Run);
									const FVector2D On = Foot + Along * (Down * RunOn);
									// On under the ground to the hall's wall beside the platform, square to the line, from its side.
									const double Meets = FMath::Clamp(AlongNearest(Line, On), From, To);
									FVector LineWay;
									const FVector2D OnLine(PointAt(Line, Meets, &LineWay));
									const FVector2D Right = FVector2D(-LineWay.Y, LineWay.X).GetSafeNormal();
									if (FMath::Min(FVector2D::DotProduct(Foot - OnLine, Right), FVector2D::DotProduct(On - OnLine, Right)) * Side < Outer + Both + 150.0)
									{
										continue;
									}
									const FVector2D Wall(OffsetAt(Line, Meets, Side * (Outer + 150.0)));
									// Open to the sky only where no street lies: the landing, and the flight -- and the stair's way on past its
									// foot -- as far as it is shallow, across all of it.
									bool bClear = !UnderAt(Streets, Here + Across * (StreetSide * (Street.Half + Street.Sidewalk + 50.0))).bStreet;
									const int32 Steps = FMath::Max(1, FMath::CeilToInt32((Landing + Run + RunOn) / Walk));
									const TArray<double> Offs = EscalatorClass ? TArray<double>{ -0.5, 0.0, 0.5 } : TArray<double>{ 0.0 };
									for (int32 Each = 0; bClear && Each <= Steps; ++Each)
									{
										const double Gone = (Landing + Run + RunOn) * Each / Steps;
										const double Depth = FMath::Min(FMath::Max(Gone - Landing, 0.0) / StationStairRun, Rise);
										for (const double Off : Offs)
										{
											bClear &= Depth >= TunnelHeadroom + TunnelRoof
												|| !UnderAt(Streets, Top + Along * (Down * Gone) + Across * (StreetSide * Off * (Both - 50.0))).bStreet;
										}
									}
									// Kept to its own side of the line, clear of the line's tunnel and hall, and of the other entrances: the
									// flight, every metre.
									const auto Keeps = [&](const FVector2D& Point)
									{
										const double Near = AlongNearest(Line, Point);
										FVector Way;
										const FVector2D OnIt(PointAt(Line, Near, &Way));
										const double Off = FVector2D::DotProduct(Point - OnIt, FVector2D(-Way.Y, Way.X).GetSafeNormal()) * Side;
										return Off >= Outer + Both * 0.5 + 150.0 && !Out.ContainsByPredicate([&Point, Both](const FDreamCityStationStair& Other)
										{
											return Other.bUnder && DistanceToLine(Other.Road.Points, Point) < Both + 100.0;
										});
									};
									const FVector2D Path[] = { Here + Across * (StreetSide * (Street.Half + Street.Sidewalk + 50.0)), Top, Turn, Foot, On };
									for (int32 Leg = 0; bClear && Leg + 1 < UE_ARRAY_COUNT(Path); ++Leg)
									{
										const int32 Bits = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(Path[Leg], Path[Leg + 1]) / Walk));
										for (int32 Bit = 0; bClear && Bit <= Bits; ++Bit)
										{
											bClear &= Keeps(FMath::Lerp(Path[Leg], Path[Leg + 1], double(Bit) / Bits));
										}
									}
									// And the way on to the hall clear of its own flight: never back under it.
									const double Passage = FVector2D::Distance(On, Wall);
									const TArray<FVector> Flight = { FVector(Top, 0.0), FVector(Foot, 0.0) };
									for (double Gone = Both + 100.0; bClear && Gone <= Passage; Gone += Walk)
									{
										bClear &= DistanceToLine(Flight, On + (Wall - On) * (Gone / FMath::Max(Passage, 1.0))) >= Both + 100.0;
									}
									const double Cost = Run + RunOn + Passage + FVector2D::Distance(Here, Middle) * 0.25;
									if (!bClear || Cost >= Best)
									{
										continue;
									}
									Best = Cost;
									BestHere = Here;
									BestBack = Across * StreetSide;
									BestDown = Along * Down;
									BestStreet = Street.Half + Street.Sidewalk;
									BestRun = Run;
									BestGround = Ground;
									BestMeets = Meets;
								}
							}
						}
					}
				}
				if (Best == TNumericLimits<double>::Max())
				{
					continue;
				}
				// A way down the flight Behind back from the street: on from the street's edge to its landing, along it, down the
				// flight to the platform's level.
				const auto Down = [&](FDreamCityRoad& Road, const double Behind)
				{
					const FVector2D Top = BestHere + BestBack * Behind;
					const FVector2D Turn = Top + BestDown * Landing;
					Road.Points.Add(FVector(Top, BestGround));
					Road.Points.Add(FVector(Turn, BestGround));
					const int32 Treads = FMath::Max(1, FMath::CeilToInt32(BestRun / Step));
					for (int32 Tread = 1; Tread <= Treads; ++Tread)
					{
						const double T = double(Tread) / Treads;
						Road.Points.Add(FVector(Turn + BestDown * (BestRun * T), FMath::Lerp(BestGround, Floor, T)));
					}
				};
				// The stair on the street's side of the flight, on past its foot beside the escalator's, to the hall's wall and onto the
				// platform.
				const double StairBehind = BestStreet + Width * 0.5;
				FDreamCityStationStair& Stair = Out.AddDefaulted_GetRef();
				Stair.Station = Index;
				Stair.Side = Side;
				Stair.bUnder = true;
				FDreamCityRoad& Road = Stair.Road;
				const FDreamCityId Made = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("entrance")).Int(Side).Build();
				Road.Source = FGuid(static_cast<uint32>(Made.Value >> 32), static_cast<uint32>(Made.Value), 0x454E5452u, static_cast<uint32>(Side + 2));
				Road.Class = StairClass->Name;
				Road.Width = Width;
				Road.Sidewalk = FMath::Max(StairClass->Sidewalk, 0.0);
				Road.Kind = EDreamCityRoadKind::Road;
				Road.Points.Add(FVector(BestHere + BestBack * (BestStreet + 50.0), BestGround));
				Down(Road, StairBehind);
				if (RunOn > 0.0)
				{
					Road.Points.Add(FVector(BestHere + BestBack * StairBehind + BestDown * (Landing + BestRun + RunOn), Floor));
				}
				Road.Points.Add(FVector(FVector2D(OffsetAt(Line, BestMeets, Side * (Outer + 150.0))), Floor));
				Road.Points.Add(FVector(FVector2D(OffsetAt(Line, BestMeets, Side * (Outer - OnPlatform))), Floor - UnderTop));
				// The lift: a kiosk on the sidewalk by the stair's landing, against the street line, before the flight; from the bottom
				// of its shaft a passage on to the stair's foot, kept to the line's side and clear of its tunnel -- along the street
				// under the sidewalk to abreast of the foot, then across to it, never alongside a flight, which the network would fuse
				// it onto. None where the sidewalk has no room for it.
				if (RailClass->bLift)
				{
					const FVector2D Kiosk = BestHere + BestBack * (BestStreet - LiftSize * 0.5 - 30.0) - BestDown * (LiftSize * 0.5 + 100.0);
					const FVector2D StairFoot = BestHere + BestBack * StairBehind + BestDown * (Landing + BestRun);
					bool bRoom = true;
					for (const FVector2D Corner : { FVector2D(0.0, 0.0), FVector2D(-0.5, -0.5), FVector2D(-0.5, 0.5), FVector2D(0.5, -0.5), FVector2D(0.5, 0.5) })
					{
						bRoom &= UnderAt(Streets, Kiosk + BestBack * (Corner.X * LiftSize) + BestDown * (Corner.Y * LiftSize)).bSidewalk;
					}
					const FVector2D Abreast = Kiosk + BestDown * FVector2D::DotProduct(StairFoot - Kiosk, BestDown);
					TArray<FVector2D> Passage = { Kiosk };
					for (const FVector2D& Leg : { Abreast, StairFoot })
					{
						const FVector2D Was = Passage.Last();
						const int32 Bits = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(Was, Leg) / Step));
						for (int32 Bit = 1; Bit <= Bits; ++Bit)
						{
							Passage.Add(FMath::Lerp(Was, Leg, double(Bit) / Bits));
						}
					}
					for (const FVector2D& Point : Passage)
					{
						if (!bRoom)
						{
							break;
						}
						const double Near = AlongNearest(Line, Point);
						FVector LineWay;
						const FVector2D OnIt(PointAt(Line, Near, &LineWay));
						bRoom &= FVector2D::DotProduct(Point - OnIt, FVector2D(-LineWay.Y, LineWay.X).GetSafeNormal()) * Side >= Outer + Width * 0.5 + 150.0;
					}
					if (bRoom)
					{
						FDreamCityStationStair& ToLift = Out.AddDefaulted_GetRef();
						ToLift.Station = Index;
						ToLift.Side = Side;
						ToLift.bUnder = true;
						ToLift.bLift = true;
						FDreamCityRoad& Under = ToLift.Road;
						const FDreamCityId Lifted = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("entrance lift")).Int(Side).Build();
						Under.Source = FGuid(static_cast<uint32>(Lifted.Value >> 32), static_cast<uint32>(Lifted.Value), 0x4C494654u, static_cast<uint32>(Side + 6));
						Under.Class = StairClass->Name;
						Under.Width = Width;
						Under.Sidewalk = FMath::Max(StairClass->Sidewalk, 0.0);
						Under.Kind = EDreamCityRoadKind::Road;
						for (const FVector2D& Point : Passage)
						{
							Under.Points.Add(FVector(Point, Floor));
						}
						FDreamCityLift& Lift = ToLift.Lift;
						Lift.Id = Lifted;
						Lift.Shaft = Kiosk;
						Lift.Size = float(LiftSize);
						Lift.Way = Under.Points[0];
						// Its door opens off the street line onto the sidewalk.
						Lift.Facing = -BestBack;
						Lift.Street = FVector(Kiosk - BestBack * (LiftSize * 0.5), BestGround);
						Lift.bDown = true;
					}
				}
				if (!EscalatorClass)
				{
					continue;
				}
				// The escalator behind it, its own landing beside the stair's and down beside the stair, meeting it at neither end: a
				// junction there would need more of the ways than the gap between them. People step off it at the top onto the
				// stair's landing, at the foot onto the stair's way on, as a way on foot that ends in nothing steps onto the walk
				// beside it (BuildTraffic); down, they walk the stair.
				const double EscalatorBehind = BestStreet + Both - EscalatorClass->Width * 0.5;
				FDreamCityStationStair& Moving = Out.AddDefaulted_GetRef();
				Moving.Station = Index;
				Moving.Side = Side;
				Moving.bUnder = true;
				Moving.bEscalator = true;
				FDreamCityRoad& Escalator = Moving.Road;
				const FDreamCityId Moves = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("entrance escalator")).Int(Side).Build();
				Escalator.Source = FGuid(static_cast<uint32>(Moves.Value >> 32), static_cast<uint32>(Moves.Value), 0x45534341u, static_cast<uint32>(Side + 6));
				Escalator.Class = EscalatorClass->Name;
				Escalator.Width = EscalatorClass->Width;
				Escalator.Sidewalk = FMath::Max(EscalatorClass->Sidewalk, 0.0);
				Escalator.Kind = EDreamCityRoadKind::Road;
				Down(Escalator, EscalatorBehind);
			}

			for (int32 Side = 1; !bUnder && Side >= -1; Side -= 2)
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
					const double Across = bGround ? Side * (Inner + Outer) * 0.5 : Side * (Outer + StationStairGap + Both * 0.5 + Moved * MoveStep);
					const bool bInOpen = bGround || FMath::Abs(Across) + Both * 0.5 <= Open;
					const auto Beside = [&Line, Across](const double Along) { return FVector2D(OffsetAt(Line, Along, Across)); };
					// The flight comes down Way along the line, its foot ahead of its top. Its foot is looked for out from the
					// platform's middle: ahead, on past the platform's end; and back, under the platform -- a street crossing under
					// it is come down to from beyond it, on the far side.
					for (const int32 Way : { 1, -1 })
					{
						for (const int32 Look : { Way, -Way })
						{
							if (bGround && Look != Way)
							{
								continue;
							}
							const double End = Look != Way ? (Look > 0 ? Last : First) : Way > 0 ? Last + StationStairReach : First - StationStairReach;
							for (double Foot = Station.Along; (End - Foot) * Look > 0.0; Foot += Look * Search)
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
								for (FUnder Next = UnderAt(Streets, Beside(Foot + Look * Search)); Next.bSidewalk && Next.OffMiddle < Under.OffMiddle; Next = UnderAt(Streets, Beside(Foot + Look * Search)))
								{
									Foot += Look * Search;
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
								// Out of the ground the line keeps open, only over a street; low, never over its traffic: from the
								// escalator's way off the platform, behind the stair's, to the foot.
								bool bClear = true;
								const double Back = Leave - Way * EscalatorBack;
								const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(Foot - Back) / Walk));
								for (int32 Each = 0; bClear && Each <= Steps; ++Each)
								{
									const double Along = FMath::Lerp(Back, Foot, double(Each) / Steps);
									const double Height = FMath::Abs(Along - Foot) < FMath::Abs(Top - Foot) ? Rise * FMath::Abs(Along - Foot) / FMath::Max(FMath::Abs(Top - Foot), 1.0) : Rise;
									const FUnder Passed = UnderAt(Streets, Beside(Along));
									bClear &= (bInOpen || Passed.bStreet) && (Height >= OverTraffic || !Passed.bCarriageway);
								}
								// And the ways from the platform out to the flight's line.
								for (const double Off : { Leave, Back })
								{
									for (int32 Each = 0; bClear && !bGround && !bInOpen && Each <= 4; ++Each)
									{
										const double Bridge = FMath::Lerp(Side * (Outer - OnPlatform), Across, Each / 4.0);
										bClear &= UnderAt(Streets, FVector2D(OffsetAt(Line, Off, Bridge))).bStreet || FMath::Abs(Bridge) + Width * 0.5 <= Open;
									}
								}
								// A lift's bridge, outermost, level from the platform to over the foot -- in the open or over a street -- its
								// shaft standing on the sidewalk where the flight comes down, as wide across it as a sidewalk has room for.
								if (bClear && bRaisedLift)
								{
									const double LiftAcross = Across + Side * (Both - Width) * 0.5;
									const bool bLiftInOpen = FMath::Abs(LiftAcross) + Width * 0.5 <= Open;
									const double LiftFrom = Leave - Way * LiftBack;
									const double Door = Foot - Way * LiftSize * 0.5;
									const int32 Bits = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(Door - LiftFrom) / Walk));
									for (int32 Bit = 0; bClear && !bLiftInOpen && Bit <= Bits; ++Bit)
									{
										bClear &= UnderAt(Streets, FVector2D(OffsetAt(Line, FMath::Lerp(LiftFrom, Door, double(Bit) / Bits), LiftAcross))).bStreet;
									}
									for (int32 Each = 0; bClear && Each <= 4; ++Each)
									{
										const double Bridge = FMath::Lerp(Side * (Outer - OnPlatform), LiftAcross, Each / 4.0);
										bClear &= UnderAt(Streets, FVector2D(OffsetAt(Line, LiftFrom, Bridge))).bStreet || FMath::Abs(Bridge) + Width * 0.5 <= Open;
									}
									for (const FVector2D Corner : { FVector2D(0.0, 0.0), FVector2D(-0.5, -0.5), FVector2D(-0.5, 0.5), FVector2D(0.5, -0.5), FVector2D(0.5, 0.5) })
									{
										bClear &= UnderAt(Streets, FVector2D(OffsetAt(Line, Foot + Corner.X * LiftSize, LiftAcross + Corner.Y * LiftSize))).bSidewalk;
									}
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
				}
				if (Best == TNumericLimits<double>::Max())
				{
					continue;
				}
				// The stair inside the flight, by the platform; the escalator, where there is one, outside it.
				const double StairAcross = BestAcross - Side * (Both - Width) * 0.5;
				const double Way = BestFoot > BestLeave ? 1.0 : -1.0;
				const double Run = FMath::Abs(BestFoot - BestTop);
				// Along a line Across from Start: level to the flight, where it starts before it, and down onto the sidewalk.
				const auto Along = [&](FDreamCityRoad& Road, const double Across, const double Start)
				{
					const auto Beside = [&Line, Across](const double At) { return FVector2D(OffsetAt(Line, At, Across)); };
					const double Level = FMath::Abs(BestTop - Start);
					const int32 Flat = FMath::CeilToInt32(Level / Step);
					Road.Points.Add(FVector(Beside(Start), Floor));
					for (int32 Point = 1; Point <= Flat; ++Point)
					{
						Road.Points.Add(FVector(Beside(Start + Way * Level * Point / Flat), Floor));
					}
					const int32 Treads = FMath::Max(1, FMath::CeilToInt32(Run / Step));
					for (int32 Point = 1; Point <= Treads; ++Point)
					{
						const double T = double(Point) / Treads;
						Road.Points.Add(FVector(Beside(BestTop + Way * Run * T), FMath::Lerp(Floor, BestGround, T)));
					}
				};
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
				// On the platform, out to the stair's line -- on the ground, along the platform to its end -- then along it.
				const FVector OnTheDeck = bGround ? OffsetAt(Line, BestLeave - Way * OnGroundDeck, StairAcross) : OffsetAt(Line, BestLeave, Side * (Outer - OnPlatform));
				Road.Points.Add(FVector(FVector2D(OnTheDeck), Floor - UnderTop));
				Along(Road, StairAcross, BestLeave);
				// The lift: its bridge out from the platform behind the escalator -- or the stair -- to the outermost line, and on along
				// it level to its door, over the flight's foot, where its shaft stands on the sidewalk.
				if (bRaisedLift)
				{
					const double LiftAcross = BestAcross + Side * (Both - Width) * 0.5;
					const double LiftFrom = BestLeave - Way * LiftBack;
					FDreamCityStationStair& ToLift = Out.AddDefaulted_GetRef();
					ToLift.Station = Index;
					ToLift.Side = Side;
					ToLift.bLift = true;
					FDreamCityRoad& Bridge = ToLift.Road;
					const FDreamCityId Lifted = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("lift")).Int(Side).Build();
					Bridge.Source = FGuid(static_cast<uint32>(Lifted.Value >> 32), static_cast<uint32>(Lifted.Value), 0x4C494654u, static_cast<uint32>(Side + 2));
					Bridge.Class = StairClass->Name;
					Bridge.Width = Width;
					Bridge.Sidewalk = FMath::Max(StairClass->Sidewalk, 0.0);
					Bridge.Kind = EDreamCityRoadKind::Road;
					Bridge.Points.Add(FVector(FVector2D(OffsetAt(Line, LiftFrom, Side * (Outer - OnPlatform))), Floor - UnderTop));
					const double Level = FMath::Abs(BestFoot - Way * LiftSize * 0.5 - LiftFrom);
					const int32 Flat = FMath::Max(1, FMath::CeilToInt32(Level / Step));
					for (int32 Point = 0; Point <= Flat; ++Point)
					{
						Bridge.Points.Add(FVector(FVector2D(OffsetAt(Line, LiftFrom + Way * Level * Point / Flat, LiftAcross)), Floor));
					}
					FDreamCityLift& Lift = ToLift.Lift;
					Lift.Id = Lifted;
					Lift.Shaft = FVector2D(OffsetAt(Line, BestFoot, LiftAcross));
					Lift.Size = float(LiftSize);
					Lift.Way = Bridge.Points.Last();
					// Its doors, one over the other, face back along the bridge.
					Lift.Facing = (FVector2D(Lift.Way) - Lift.Shaft).GetSafeNormal();
					Lift.Street = FVector(FVector2D(Lift.Way), BestGround);
					Lift.bDown = false;
				}
				if (!EscalatorClass)
				{
					continue;
				}
				// The escalator leaves the platform EscalatorBack behind the stair, out past the stair's line to its own, outside it,
				// and along it level to the top of the flight and down beside the stair: the two never meet.
				const double EscalatorLeave = BestLeave - Way * EscalatorBack;
				FDreamCityStationStair& Moving = Out.AddDefaulted_GetRef();
				Moving.Station = Index;
				Moving.Side = Side;
				Moving.bEscalator = true;
				FDreamCityRoad& Escalator = Moving.Road;
				const FDreamCityId Moves = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Station.Id).Text(TEXT("escalator")).Int(Side).Build();
				Escalator.Source = FGuid(static_cast<uint32>(Moves.Value >> 32), static_cast<uint32>(Moves.Value), 0x45534341u, static_cast<uint32>(Side + 2));
				Escalator.Class = EscalatorClass->Name;
				Escalator.Width = EscalatorClass->Width;
				Escalator.Sidewalk = FMath::Max(EscalatorClass->Sidewalk, 0.0);
				Escalator.Kind = EDreamCityRoadKind::Road;
				Escalator.Points.Add(FVector(FVector2D(OffsetAt(Line, EscalatorLeave, Side * (Outer - OnPlatform))), Floor - UnderTop));
				Along(Escalator, BestAcross - Side * Both * 0.5 + Side * (Width + EscalatorGap + EscalatorClass->Width * 0.5), EscalatorLeave);
			}
		}
		return Out;
	}

	void StationExits(FDreamCityTransit& Transit, const TConstArrayView<FDreamCityStationStair> Stairs)
	{
		for (FDreamCityStation& Station : Transit.Stations)
		{
			Station.Exits.Reset();
		}
		for (const FDreamCityStationStair& Stair : Stairs)
		{
			const TArray<FVector>& Points = Stair.Road.Points;
			if (!Transit.Stations.IsValidIndex(Stair.Station) || Points.Num() < 2)
			{
				continue;
			}
			FDreamCityStationExit& Exit = Transit.Stations[Stair.Station].Exits.AddDefaulted_GetRef();
			Exit.Kind = Stair.bLift ? EDreamCityStationExitKind::Lift : Stair.bEscalator ? EDreamCityStationExitKind::Escalator : EDreamCityStationExitKind::Stair;
			Exit.Side = Stair.Side;
			Exit.Top = Stair.bUnder ? Points.Last() : Points[0];
			Exit.Width = float(Stair.bLift ? Stair.Lift.Size : Stair.Road.Width);
			if (Stair.bLift)
			{
				Exit.Ground = Stair.Lift.Street;
				Exit.Facing = FVector(Stair.Lift.Facing.GetSafeNormal(), 0.0);
			}
			else
			{
				Exit.Ground = Stair.bUnder ? Points[0] : Points.Last();
				const FVector& Before = Stair.bUnder ? Points[1] : Points[Points.Num() - 2];
				Exit.Facing = FVector(FVector2D(Exit.Ground - Before).GetSafeNormal(), 0.0);
			}
		}
	}

	TArray<FDreamCityDeck> PlatformDecks(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityStationStair> Stairs)
	{
		using namespace DreamCityStationStairsPrivate;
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

	void BakeLifts(const TConstArrayView<FDreamCityLift> Lifts, FDreamCitySurfaceMesh& Structure, FDreamCitySurfaceMesh& Glazing, FDreamCitySurfaceMesh& Shafts)
	{
		const FVector Up = FVector::UpVector;
		for (const FDreamCityLift& Lift : Lifts)
		{
			const FVector2D Facing = Lift.Facing.GetSafeNormal();
			if (Facing.IsNearlyZero() || Lift.Size <= 0.0f)
			{
				continue;
			}
			const FVector2D Across(-Facing.Y, Facing.X);
			const double Half = Lift.Size * 0.5;
			// Its corners, round from the door's side.
			const FVector2D Corners[4] = { Lift.Shaft + (Facing - Across) * Half, Lift.Shaft + (Facing + Across) * Half,
				Lift.Shaft + (Across - Facing) * Half, Lift.Shaft - (Facing + Across) * Half };
			const double Bottom = Lift.Street.Z;
			const double Top = (Lift.bDown ? Lift.Street.Z : Lift.Way.Z) + LiftHeadroom;
			// One side of the box round the shaft, from Low to High, seen from outside or from in.
			const auto Wall = [&](FDreamCitySurfaceMesh& Mesh, const int32 Side, const double Low, const double High, const bool bOut)
			{
				const FVector2D A = Corners[Side];
				const FVector2D B = Corners[(Side + 1) % 4];
				const FVector Out(((A + B) * 0.5 - Lift.Shaft).GetSafeNormal(), 0.0);
				Mesh.AddPolygon({ FVector(A, Low), FVector(B, Low), FVector(B, High), FVector(A, High) }, bOut ? Out : -Out);
			};
			const auto Lid = [&](FDreamCitySurfaceMesh& Mesh, const double Z, const FVector& Normal)
			{
				Mesh.AddPolygon({ FVector(Corners[0], Z), FVector(Corners[1], Z), FVector(Corners[2], Z), FVector(Corners[3], Z) }, Normal);
			};
			// The glass, seen from the street and from inside; the roof over it, its edges and its ceiling.
			for (int32 Side = 0; Side < 4; ++Side)
			{
				Wall(Glazing, Side, Bottom, Top, true);
				Wall(Glazing, Side, Bottom, Top, false);
				Wall(Structure, Side, Top, Top + LiftRoof, true);
			}
			Lid(Structure, Top + LiftRoof, Up);
			Lid(Structure, Top, -Up);
			// A post at each corner, up the glass.
			for (const FVector2D& Corner : Corners)
			{
				const FVector2D In = (Lift.Shaft - Corner).GetSafeNormal() * (LiftPost * UE_SQRT_2 * 0.5);
				const FVector2D Middle = Corner + In;
				const FVector2D Post[4] = { Middle + (Facing - Across) * (LiftPost * 0.5), Middle + (Facing + Across) * (LiftPost * 0.5),
					Middle + (Across - Facing) * (LiftPost * 0.5), Middle - (Facing + Across) * (LiftPost * 0.5) };
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const FVector2D A = Post[Side];
					const FVector2D B = Post[(Side + 1) % 4];
					const FVector Out(((A + B) * 0.5 - Middle).GetSafeNormal(), 0.0);
					Structure.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, Out);
				}
			}
			// Going down, its shaft walled through the ground, from over the passage's ceiling up to the street.
			const double Floor = Lift.Way.Z + LiftHeadroom;
			if (Lift.bDown && Floor < Bottom)
			{
				for (int32 Side = 0; Side < 4; ++Side)
				{
					Wall(Shafts, Side, Floor, Bottom, false);
				}
			}
		}
	}
}
