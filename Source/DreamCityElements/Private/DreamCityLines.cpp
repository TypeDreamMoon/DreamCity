// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLines.h"

#include "DreamCityArrows.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityStreets.h"

namespace DreamCityLinesPrivate
{
	using namespace DreamCity::Lines;

	constexpr double Unreached = TNumericLimits<double>::Max();

	/** Where a polyline runs nearest a point in plan: how far along it, measured as it runs, and how far off. */
	struct FOnLine
	{
		double Along = 0.0;
		double Off = Unreached;
		FVector Point = FVector::ZeroVector;
	};

	FOnLine Nearest(TConstArrayView<FVector> Points, const FVector2D& To)
	{
		FOnLine Best;
		double Travelled = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector2D A(Points[Index]);
			const FVector2D B(Points[Index + 1]);
			const FVector2D Ab = B - A;
			const double T = Ab.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(To - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Off = FVector2D::Distance(To, A + Ab * T);
			const double Span = FVector::Dist(Points[Index], Points[Index + 1]);
			if (Off < Best.Off)
			{
				Best.Off = Off;
				Best.Along = Travelled + Span * T;
				Best.Point = FMath::Lerp(Points[Index], Points[Index + 1], T);
			}
			Travelled += Span;
		}
		return Best;
	}

	double LengthOf(TConstArrayView<FVector> Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector::Dist(Points[Index], Points[Index + 1]);
		}
		return Length;
	}

	/** The point Along a polyline, as it runs, and the way it runs there. */
	FVector PointAt(TConstArrayView<FVector> Points, const double Along, FVector& OutDirection)
	{
		double Travelled = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const double Span = FVector::Dist(Points[Index], Points[Index + 1]);
			if (Along <= Travelled + Span || Index + 2 == Points.Num())
			{
				OutDirection = (Points[Index + 1] - Points[Index]).GetSafeNormal();
				return FMath::Lerp(Points[Index], Points[Index + 1], Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((Along - Travelled) / Span, 0.0, 1.0) : 0.0);
			}
			Travelled += Span;
		}
		OutDirection = FVector::ForwardVector;
		return Points.IsEmpty() ? FVector::ZeroVector : Points[0];
	}

	/** The lanes and movements as one graph, numbered as the lane graph numbers them: what it costs to go from the start of
	 *  each track -- or, for a lane moved over to, from where its start would be -- to that of each it goes on to. */
	struct FGraph
	{
		int32 Lanes = 0;
		TArray<double> Length;
		TArray<TArray<TPair<int32, double>, TInlineAllocator<4>>> Onward;

		FGraph(const FDreamCityTraffic& Traffic, const bool bMovesOver)
		{
			Lanes = Traffic.Lanes.Num();
			const int32 Count = Lanes + Traffic.Movements.Num();
			Length.SetNumZeroed(Count);
			Onward.SetNum(Count);
			for (int32 Lane = 0; Lane < Lanes; ++Lane)
			{
				Length[Lane] = LengthOf(Traffic.Lanes[Lane].Points);
			}
			for (int32 Movement = 0; Movement < Traffic.Movements.Num(); ++Movement)
			{
				Length[Lanes + Movement] = LengthOf(Traffic.PathOf(Traffic.Movements[Movement]));
				const int32 To = Traffic.Movements[Movement].To;
				if (Traffic.Lanes.IsValidIndex(To))
				{
					Onward[Lanes + Movement].Emplace(To, Length[Lanes + Movement]);
				}
			}
			for (int32 Lane = 0; Lane < Lanes; ++Lane)
			{
				const FDreamCityLane& Each = Traffic.Lanes[Lane];
				for (int32 Movement = Each.FirstMovement; Movement < Each.FirstMovement + Each.NumMovements; ++Movement)
				{
					Onward[Lane].Emplace(Lanes + Movement, Length[Lane]);
				}
				for (const int32 Beside : { Each.Left, Each.Right })
				{
					if (bMovesOver && Traffic.Lanes.IsValidIndex(Beside) && Length[Lane] >= MoveOverLength && Length[Beside] >= MoveOverLength)
					{
						Onward[Lane].Emplace(Beside, MoveOverCost);
					}
				}
			}
		}
	};

	/** Why a stop's vehicle stands elsewhere along its lane than where the stop is drawn. */
	enum class EMoved : uint8
	{
		/** Where it is drawn. */
		None,
		/** The lane is too short to stand StopFromStart past its start and StopBeforeEnd before its end. */
		ShortLane,
		/** Drawn nearer the lane's start than StopFromStart. */
		NearStart,
		/** Drawn nearer the lane's end -- its stop line -- than StopBeforeEnd. */
		NearEnd,
		/** Drawn past the lane's end: in the junction there, or beyond. */
		PastEnd,
	};

	/** A place on a lane: the lane, and how far along it. */
	struct FSpot
	{
		int32 Lane = INDEX_NONE;
		double Distance = 0.0;

		/** How far it is from where the stop was drawn, as the round counts it. */
		double Off = 0.0;

		/** How far along the lane the stop is drawn, and why the vehicle stands elsewhere where it does. */
		double Drawn = 0.0;
		EMoved Moved = EMoved::None;

		/** The side of its road its lane is by, as the road runs: 1 its right, -1 its left. */
		int32 Side = 0;
	};

	/** A stop drawn no further than this either side of its road's middle is drawn on neither side, cm. */
	constexpr double StopSideMiddle = 50.0;

	/** The way a direction in plan points, as a map's: +Y north, +X east. */
	const TCHAR* CompassOf(const FVector2D& Way)
	{
		return FMath::Abs(Way.X) >= FMath::Abs(Way.Y) ? (Way.X >= 0.0 ? TEXT("east") : TEXT("west")) : (Way.Y >= 0.0 ? TEXT("north") : TEXT("south"));
	}

	/** The way from From to each of To, shortest first: how far, and the tracks taken, From's and its lane's both in. */
	struct FWay
	{
		double Cost = Unreached;
		TArray<int32> Tracks;
	};

	TArray<FWay> WaysFrom(const FGraph& Graph, const FSpot& From, TConstArrayView<FSpot> To)
	{
		TArray<FWay> Ways;
		Ways.SetNum(To.Num());
		// On along its own lane, where the next is further along it.
		int32 Left = 0;
		for (int32 Index = 0; Index < To.Num(); ++Index)
		{
			if (To[Index].Lane == From.Lane && To[Index].Distance > From.Distance)
			{
				Ways[Index].Cost = To[Index].Distance - From.Distance;
				Ways[Index].Tracks = { From.Lane };
			}
			else
			{
				++Left;
			}
		}
		if (Left == 0)
		{
			return Ways;
		}
		// Else on from it, what it costs to reach the start of each track from where From is, and the track it came from:
		// none for one reached from From, so that From's own lane may be come to again, the way round. A lane moved over to from
		// From's, or on over from that, with no junction between, is where From is along it, and goes on from there: it is a
		// place of its own in the search -- Count past the track -- where what is come to is no nearer the lane's start than
		// From is along its own. A bus moves over and back again only going on, never back along a lane; through a junction,
		// anywhere along the lanes after it.
		constexpr int32 FromStart = -2;
		const int32 Count = Graph.Length.Num();
		const int32 Places = 2 * Count;
		TArray<double> Cost;
		Cost.Init(Unreached, Places);
		TArray<int32> Came;
		Came.Init(INDEX_NONE, Places);
		TBitArray<> Closed(false, Places);
		using FOpen = TPair<double, int32>;
		TArray<FOpen> Open;
		const auto Order = [](const FOpen& A, const FOpen& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; };
		// On from a track, as come to through a junction or, Held, moved over to from From's lane: moving over keeps it held.
		const auto OnFrom = [&](const int32 Track, const bool bHeld, const double At, const int32 CameFrom)
		{
			for (const TPair<int32, double>& Edge : Graph.Onward[Track])
			{
				const bool bOver = Track < Graph.Lanes && Edge.Key < Graph.Lanes;
				const int32 Place = bOver && bHeld ? Count + Edge.Key : Edge.Key;
				const double Reached = At + Edge.Value;
				if (!Closed[Place] && Reached < Cost[Place])
				{
					Cost[Place] = Reached;
					Came[Place] = CameFrom;
					Open.HeapPush({ Reached, Place }, Order);
				}
			}
		};
		OnFrom(From.Lane, true, -From.Distance, FromStart);
		while (!Open.IsEmpty() && Left > 0)
		{
			FOpen Top;
			Open.HeapPop(Top, Order);
			if (Closed[Top.Value])
			{
				continue;
			}
			Closed[Top.Value] = true;
			const bool bHeld = Top.Value >= Count;
			const int32 Track = bHeld ? Top.Value - Count : Top.Value;
			for (int32 Index = 0; Index < To.Num(); ++Index)
			{
				if (To[Index].Lane == Track && Ways[Index].Cost == Unreached && (!bHeld || To[Index].Distance >= From.Distance))
				{
					Ways[Index].Cost = Top.Key + To[Index].Distance;
					for (int32 Place = Top.Value; Place != FromStart; Place = Came[Place])
					{
						Ways[Index].Tracks.Add(Place >= Count ? Place - Count : Place);
					}
					Ways[Index].Tracks.Add(From.Lane);
					Algo::Reverse(Ways[Index].Tracks);
					--Left;
				}
			}
			OnFrom(Track, bHeld, Top.Key, Top.Value);
		}
		return Ways;
	}

	FDreamCityDiagnostic Warning(const TCHAR* Code, const FDreamCitySourcePosition& Position, FString Message)
	{
		FDreamCityDiagnostic Said;
		Said.Code = Code;
		Said.Severity = EDreamCityDiagnosticSeverity::Warning;
		Said.Line = Position.Line;
		Said.Column = Position.Column;
		Said.Message = MoveTemp(Message);
		return Said;
	}
}

namespace DreamCity::Lines
{
	FDreamCityId StopId(const FDreamCityId& City, const FName Line, const FName Stop)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Station, City).Text(TEXT("stop")).Text(Line.ToString()).Text(Stop.ToString()).Build();
	}

	void AddTramRails(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout)
	{
		using namespace DreamCityLinesPrivate;
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		TSet<int32> Taken;
		for (const FDreamCityLine& Line : Traffic.Lines)
		{
			for (const FDreamCityLineLeg& Leg : Line.Legs)
			{
				for (const int32 Track : Line.bTram ? TConstArrayView<int32>(Leg.Tracks) : TConstArrayView<int32>())
				{
					Taken.Add(Track);
				}
			}
		}
		TArray<int32> Tracks = Taken.Array();
		Tracks.Sort();
		const int32 Lanes = Traffic.Lanes.Num();
		TArray<FVector> Corners;
		TArray<FVector2D> UVs;
		// A strip along a rail's middle, RailHead wide, faced up.
		const auto Strip = [&Corners, &UVs](const TConstArrayView<FVector> Rail)
		{
			for (int32 Index = 0; Index + 1 < Rail.Num(); ++Index)
			{
				const FVector2D Along = FVector2D(Rail[Index + 1] - Rail[Index]).GetSafeNormal();
				if (Along.IsNearlyZero())
				{
					continue;
				}
				const FVector Side(FVector2D(-Along.Y, Along.X) * RailHead * 0.5, 0.0);
				const FVector Up(0.0, 0.0, RailLift);
				const FVector A = Rail[Index] - Side + Up;
				const FVector B = Rail[Index] + Side + Up;
				const FVector C = Rail[Index + 1] + Side + Up;
				const FVector D = Rail[Index + 1] - Side + Up;
				for (const FVector& Corner : { A, C, B, A, D, C })
				{
					Corners.Add(Corner);
					UVs.Add(FVector2D(Corner));
				}
			}
		};
		for (const int32 Track : Tracks)
		{
			for (const double Side : { -1.0, 1.0 })
			{
				TArray<FVector> Rail;
				if (Track >= 0 && Track < Lanes)
				{
					// Along a lane, a point every metre, on the carriageway as it lies there.
					const FDreamCityLane& Lane = Traffic.Lanes[Track];
					double Length = 0.0;
					for (int32 Index = 0; Index + 1 < Lane.Points.Num(); ++Index)
					{
						Length += FVector::Dist2D(Lane.Points[Index], Lane.Points[Index + 1]);
					}
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / 100.0));
					for (int32 Step = 0; Step <= Steps; ++Step)
					{
						Rail.Add(DreamCity::Arrows::OnCarriageway(Layout, Lane, Length * Step / Steps, Side * TramGauge * 0.5));
					}
				}
				else if (Traffic.Movements.IsValidIndex(Track - Lanes))
				{
					// Through a junction, along the way its movement takes.
					const TArray<FVector> Path = Traffic.PathOf(Traffic.Movements[Track - Lanes], 17);
					for (int32 Index = 0; Index < Path.Num(); ++Index)
					{
						const FVector2D Along = FVector2D(Path[FMath::Min(Index + 1, Path.Num() - 1)] - Path[FMath::Max(Index - 1, 0)]).GetSafeNormal();
						Rail.Add(Path[Index] + FVector(FVector2D(-Along.Y, Along.X) * Side * TramGauge * 0.5, 0.0));
					}
				}
				Strip(Rail);
			}
		}
		Mesh.AddTriangles(Corners, UVs);
	}

	FDreamCityLinesResult PlanLines(const FDreamCityTraffic& Traffic, const FDreamCityNetwork& Network, const FDreamCityStreets& Streets,
		const TConstArrayView<FDreamCityLineDefinition> Lines, const FDreamCityId& City, const bool bKeepRight)
	{
		using namespace DreamCityLinesPrivate;
		FDreamCityLinesResult Result;
		if (Lines.IsEmpty())
		{
			return Result;
		}
		TOptional<FGraph> BusGraph;
		TOptional<FGraph> TramGraph;
		// Each road's lanes by the kerb, by its sub-edge, in the order of the lanes.
		const auto ByKerb = [bKeepRight](const FDreamCityLane& Lane) { return bKeepRight ? Lane.Right == INDEX_NONE : Lane.Left == INDEX_NONE; };
		TMap<int32, TArray<int32>> KerbLanes;
		for (int32 Lane = 0; Lane < Traffic.Lanes.Num(); ++Lane)
		{
			const FDreamCityLane& Each = Traffic.Lanes[Lane];
			const int32 SubEdge = ByKerb(Each) && Each.Points.Num() >= 2 ? Network.FindSubEdge(Each.SubEdge) : INDEX_NONE;
			if (Network.SubEdges.IsValidIndex(SubEdge))
			{
				KerbLanes.FindOrAdd(SubEdge).Add(Lane);
			}
		}
		for (const FDreamCityLineDefinition& Line : Lines)
		{
			const FString LineName = Line.Name.ToString();
			// Each stop's places. Drawn on a road -- its carriageway or a sidewalk, beside a lane of it by the kerb -- by that
			// road's lanes by the kerb alone, each way; drawn on none, by the lane by the kerb of each road near it, each way, the
			// nearest few. Each counts as far off as its vehicle's front stands from where the stop is drawn.
			struct FStop
			{
				int32 Index = INDEX_NONE;
				TArray<FSpot, TInlineAllocator<StopPlaces>> Spots;

				/** The road it is drawn on, by its sub-edge, INDEX_NONE for none; and the side of it, as the road runs, 1 its right,
				 *  -1 its left, 0 its middle. Whether that side has a lane by its kerb. */
				int32 Road = INDEX_NONE;
				int32 Side = 0;
				bool bSideHasLane = false;
			};
			TArray<FStop> Stops;
			for (int32 Index = 0; Index < Line.Stops.Num(); ++Index)
			{
				const FDreamCityLineStopDefinition& Drawn = Line.Stops[Index];
				const auto SpotOn = [&](const int32 Lane, const FOnLine& On)
				{
					const FDreamCityLane& Each = Traffic.Lanes[Lane];
					const double Length = LengthOf(Each.Points);
					const double End = Each.StopBack >= 0.0f ? Length - Each.StopBack : Length;
					const double Low = StopFromStart;
					const double High = End - StopBeforeEnd;
					// On a lane too short for both, its back clear of the lane's start where the lane lets it be.
					const double Short = FMath::Min(FMath::Max(StopLength + StopBackClear, Length * 0.5), FMath::Max(End, Length * 0.5));
					const EMoved Moved = High < Low ? EMoved::ShortLane : On.Along < Low ? EMoved::NearStart
						: On.Along >= Length - 1.0 && FVector2D::DotProduct(Drawn.At - FVector2D(Each.Points.Last()), FVector2D(Each.Points.Last() - Each.Points.Last(1))) > 0.0 ? EMoved::PastEnd
						: On.Along > High ? EMoved::NearEnd : EMoved::None;
					FSpot Spot{ Lane, High >= Low ? FMath::Clamp(On.Along, Low, High) : Short, 0.0, On.Along, Moved };
					// Off by how far its vehicle's front stands from where the stop is drawn, on the ground before over or under it.
					FVector Way;
					Spot.Off = FVector2D::Distance(FVector2D(PointAt(Each.Points, Spot.Distance, Way)), Drawn.At) + (Each.Layer != 0 ? StopReach * 3.0 : 0.0);
					Spot.Side = Each.bForward == bKeepRight ? 1 : -1;
					return Spot;
				};
				FStop Stop;
				Stop.Index = Index;
				// The road it is drawn on: within its half width and a sidewalk of its middle, and beside a lane of it by the kerb
				// -- not before that lane's start nor past its end; of several, the one on the ground before one over or under
				// it, else the one whose middle is nearest.
				double Nearest = Unreached;
				for (const TPair<int32, TArray<int32>>& Road : KerbLanes)
				{
					const FDreamCitySubEdge& SubEdge = Network.SubEdges[Road.Key];
					const FOnLine Middle = DreamCityLinesPrivate::Nearest(SubEdge.Points, Drawn.At);
					if (Middle.Off > SubEdge.Width * 0.5 + SubEdge.Sidewalk + 1.0)
					{
						continue;
					}
					const bool bBeside = Road.Value.ContainsByPredicate([&](const int32 Lane)
					{
						const FOnLine On = DreamCityLinesPrivate::Nearest(Traffic.Lanes[Lane].Points, Drawn.At);
						return On.Along > 1.0 && On.Along < LengthOf(Traffic.Lanes[Lane].Points) - 1.0;
					});
					const double Score = Middle.Off + (SubEdge.Layer != 0 ? StopReach * 3.0 : 0.0);
					if (bBeside && (Score < Nearest || (Score == Nearest && Road.Key < Stop.Road)))
					{
						Nearest = Score;
						Stop.Road = Road.Key;
						FVector Way;
						const FVector Across = PointAt(SubEdge.Points, Middle.Along, Way);
						const double Side = FVector2D::CrossProduct(FVector2D(Way).GetSafeNormal(), Drawn.At - FVector2D(Across));
						Stop.Side = Side > StopSideMiddle ? 1 : Side < -StopSideMiddle ? -1 : 0;
					}
				}
				if (Stop.Road != INDEX_NONE)
				{
					for (const int32 Lane : KerbLanes[Stop.Road])
					{
						Stop.Spots.Add(SpotOn(Lane, DreamCityLinesPrivate::Nearest(Traffic.Lanes[Lane].Points, Drawn.At)));
						Stop.bSideHasLane |= Stop.Side != 0 && Stop.Spots.Last().Side == Stop.Side;
					}
				}
				else
				{
					// The nearest of each road each way within reach, on the ground before over it or under it.
					TMap<TPair<FDreamCityId, bool>, FSpot> ByRoad;
					for (const TPair<int32, TArray<int32>>& Road : KerbLanes)
					{
						for (const int32 Lane : Road.Value)
						{
							const FDreamCityLane& Each = Traffic.Lanes[Lane];
							const FOnLine On = DreamCityLinesPrivate::Nearest(Each.Points, Drawn.At);
							if (On.Off > StopReach)
							{
								continue;
							}
							const FSpot Spot = SpotOn(Lane, On);
							FSpot* Kept = ByRoad.Find({ Each.SubEdge, Each.bForward });
							if (!Kept || Spot.Off < Kept->Off || (Spot.Off == Kept->Off && Lane < Kept->Lane))
							{
								ByRoad.Add({ Each.SubEdge, Each.bForward }, Spot);
							}
						}
					}
					TArray<FSpot> Found;
					ByRoad.GenerateValueArray(Found);
					Found.Sort([](const FSpot& A, const FSpot& B) { return A.Off != B.Off ? A.Off < B.Off : A.Lane < B.Lane; });
					for (int32 Each = 0; Each < Found.Num() && Each < StopPlaces; ++Each)
					{
						Stop.Spots.Add(Found[Each]);
					}
				}
				if (Stop.Spots.IsEmpty())
				{
					Result.Diagnostics.Add(Warning(TEXT("DCT5510"), Drawn.Position, FString::Printf(TEXT("line %s: stop %s at (%.0f m, %.0f m) is within %.0f m of no road a vehicle can stop by, and is left out"),
						*LineName, *Drawn.Name.ToString(), Drawn.At.X / 100.0, Drawn.At.Y / 100.0, StopReach / 100.0)));
					continue;
				}
				Stops.Add(MoveTemp(Stop));
			}
			if (Stops.Num() < 2)
			{
				Result.Diagnostics.Add(Warning(TEXT("DCT5511"), Line.Position, FString::Printf(TEXT("line %s has fewer than two stops by its roads, and is left out"), *LineName)));
				continue;
			}

			// The way from each place of each stop to each of the next's.
			const FGraph& Graph = Line.bTram ? (TramGraph.IsSet() ? *TramGraph : TramGraph.Emplace(Traffic, false)) : (BusGraph.IsSet() ? *BusGraph : BusGraph.Emplace(Traffic, true));
			const int32 Count = Stops.Num();
			// Ways[S][A][B]: from place A of stop S to place B of the next.
			TArray<TArray<TArray<FWay>>> Ways;
			Ways.SetNum(Count);
			int32 Blocked = INDEX_NONE;
			for (int32 S = 0; S < Count; ++S)
			{
				const FStop& Next = Stops[(S + 1) % Count];
				bool bAny = false;
				for (const FSpot& From : Stops[S].Spots)
				{
					Ways[S].Add(WaysFrom(Graph, From, Next.Spots));
					for (const FWay& Way : Ways[S].Last())
					{
						bAny |= Way.Cost < Unreached;
					}
				}
				if (!bAny && Blocked == INDEX_NONE)
				{
					Blocked = S;
				}
			}
			// Each stop's place, so that the whole round is shortest: from each place of the first, on stop by stop and back to it.
			// A stop drawn on a side of its road stands by that side's kerb where any round runs so, and only where none does by
			// either side.
			double BestRound = Unreached;
			TArray<int32> Chosen;
			const auto Choose = [&](const bool bEitherSide)
			{
				const auto Allowed = [&](const int32 S, const int32 A)
				{
					return bEitherSide || !Stops[S].bSideHasLane || Stops[S].Spots[A].Side == Stops[S].Side;
				};
				for (int32 First = 0; Blocked == INDEX_NONE && First < Stops[0].Spots.Num(); ++First)
				{
					if (!Allowed(0, First))
					{
						continue;
					}
					// Upto[S][B]: the shortest way from the first's place to place B of stop S, and the place of the stop before it.
					TArray<TArray<TPair<double, int32>>> Upto;
					Upto.SetNum(Count);
					Upto[0].Init({ Unreached, INDEX_NONE }, Stops[0].Spots.Num());
					Upto[0][First] = { Stops[0].Spots[First].Off * OffCost, INDEX_NONE };
					for (int32 S = 1; S < Count; ++S)
					{
						Upto[S].Init({ Unreached, INDEX_NONE }, Stops[S].Spots.Num());
						for (int32 A = 0; A < Stops[S - 1].Spots.Num(); ++A)
						{
							for (int32 B = 0; B < Stops[S].Spots.Num() && Upto[S - 1][A].Key < Unreached; ++B)
							{
								const double Way = Ways[S - 1][A][B].Cost;
								const double Here = Upto[S - 1][A].Key + Way + Stops[S].Spots[B].Off * OffCost;
								if (Allowed(S, B) && Way < Unreached && Here < Upto[S][B].Key)
								{
									Upto[S][B] = { Here, A };
								}
							}
						}
					}
					for (int32 Last = 0; Last < Stops[Count - 1].Spots.Num(); ++Last)
					{
						const double Way = Ways[Count - 1][Last][First].Cost;
						if (Upto[Count - 1][Last].Key < Unreached && Way < Unreached && Upto[Count - 1][Last].Key + Way < BestRound)
						{
							BestRound = Upto[Count - 1][Last].Key + Way;
							Chosen.SetNum(Count);
							Chosen[Count - 1] = Last;
							for (int32 S = Count - 1; S > 0; --S)
							{
								Chosen[S - 1] = Upto[S][Chosen[S]].Value;
							}
						}
					}
				}
			};
			Choose(false);
			if (BestRound == Unreached)
			{
				Choose(true);
			}
			if (BestRound == Unreached)
			{
				const int32 S = Blocked != INDEX_NONE ? Blocked : 0;
				const FDreamCityLineStopDefinition& From = Line.Stops[Stops[S].Index];
				const FDreamCityLineStopDefinition& To = Line.Stops[Stops[(S + 1) % Count].Index];
				Result.Diagnostics.Add(Warning(TEXT("DCT5511"), Line.Position, FString::Printf(TEXT("line %s: no way along the lanes from stop %s to stop %s%s%s, and the line is left out"),
					*LineName, *From.Name.ToString(), *To.Name.ToString(), Blocked == INDEX_NONE ? TEXT(" with the others on the way round") : TEXT(""),
					Line.bTram ? TEXT(" -- a tram never moves over to the lane beside its own") : TEXT(""))));
				continue;
			}

			FDreamCityLine& Out = Result.Lines.AddDefaulted_GetRef();
			Out.Name = Line.Name;
			Out.Title = Line.Title.IsEmpty() ? LineName : Line.Title;
			Out.bTram = Line.bTram;
			Out.Vehicles = Line.Vehicles;
			Out.StopBox = static_cast<float>(Line.StopBox);
			for (int32 S = 0; S < Count; ++S)
			{
				const FSpot& Spot = Stops[S].Spots[Chosen[S]];
				const FDreamCityLane& Lane = Traffic.Lanes[Spot.Lane];
				FDreamCityLineStop& Stop = Out.Stops.AddDefaulted_GetRef();
				const FName StopName = Line.Stops[Stops[S].Index].Name;
				Stop.Id = StopId(City, Line.Name, StopName);
				Stop.Name = StopName;
				Stop.Title = Line.Stops[Stops[S].Index].Title.IsEmpty() ? StopName.ToString() : Line.Stops[Stops[S].Index].Title;
				Stop.Lane = Spot.Lane;
				Stop.Distance = static_cast<float>(Spot.Distance);
				// The kerb of its lane's side abreast of a place along its lane, and the way out from the road there: where people
				// wait by its doors, and where to draw it to stand where it does.
				const int32 SubEdge = Network.FindSubEdge(Lane.SubEdge);
				const bool bRightSide = Lane.bForward == bKeepRight;
				const bool bRoad = Streets.Roads.IsValidIndex(SubEdge) && Network.SubEdges.IsValidIndex(SubEdge);
				const double Sidewalk = bRoad ? Network.SubEdges[SubEdge].Sidewalk : 0.0;
				const auto KerbAt = [&](const double Along, FVector& OutDirection, FVector2D& OutOut)
				{
					const FVector At = PointAt(Lane.Points, Along, OutDirection);
					OutOut = (bKeepRight ? FVector2D(-OutDirection.Y, OutDirection.X) : FVector2D(OutDirection.Y, -OutDirection.X)).GetSafeNormal();
					FVector Kerb = At + FVector(OutOut * Lane.Width * 0.5, 0.0);
					if (bRoad)
					{
						const FDreamCityRoadStrip& Carriageway = Streets.Roads[SubEdge].Carriageway;
						const FOnLine Edge = Nearest(bRightSide ? Carriageway.Right : Carriageway.Left, FVector2D(At));
						if (Edge.Off < Unreached)
						{
							Kerb = Edge.Point;
						}
					}
					return Kerb;
				};
				// A vehicle standing by another side of its road than the stop is drawn on, or more than half a stop's stretch along
				// it from there, or the stop drawn on no road and standing beyond its road's sidewalk from there: said, how far it
				// stands, by which road's kerb and why, and where to draw it.
				{
					const FStop& Of = Stops[S];
					const FDreamCityLineStopDefinition& Drawn = Line.Stops[Of.Index];
					FVector Way;
					FVector2D Outward;
					const FVector Front = PointAt(Lane.Points, Spot.Distance, Way);
					const FVector FrontKerb = KerbAt(Spot.Distance, Way, Outward);
					const FVector2D Along2D = FVector2D(Way).GetSafeNormal();
					const FVector2D FromFront = Drawn.At - FVector2D(Front);
					const double Along = FMath::Abs(FVector2D::DotProduct(FromFront, Along2D));
					const double Across = FMath::Abs(FVector2D::CrossProduct(Along2D, FromFront));
					const bool bOtherSide = Of.Road != INDEX_NONE && Of.Side != 0 && Spot.Side != Of.Side;
					const bool bOffRoad = Of.Road == INDEX_NONE && (Along > StopMovedSaid || Across > Lane.Width * 0.5 + Sidewalk + 1.0);
					if (bOtherSide || bOffRoad || Along > StopMovedSaid)
					{
						const double LaneLength = LengthOf(Lane.Points);
						TArray<FString> Why;
						if (Of.Road == INDEX_NONE)
						{
							Why.Add(TEXT("it is drawn on no road's carriageway or sidewalk beside a lane of it, so it stands by the road near it that makes its line's round shortest"));
						}
						if (bOtherSide)
						{
							Why.Add(Of.bSideHasLane
								? FString::Printf(TEXT("it is drawn by its road's %s kerb, and no way round its line runs with it there"), CompassOf(-Outward))
								: FString::Printf(TEXT("it is drawn by its road's %s kerb, and its road's traffic runs one way, by its %s kerb"), CompassOf(-Outward), CompassOf(Outward)));
						}
						if (Along > StopMovedSaid)
						{
							switch (Spot.Moved)
							{
							case EMoved::ShortLane:
								Why.Add(FString::Printf(TEXT("its lane, %.0f m between its junctions, is too short for a vehicle to stand %.0f m past its start and %.0f m before its end, so it stands with its back %.0f m past the start"),
									LaneLength / 100.0, StopFromStart / 100.0, StopBeforeEnd / 100.0, StopBackClear / 100.0));
								break;
							case EMoved::NearStart:
								Why.Add(FString::Printf(TEXT("it is drawn within %.0f m of its lane's start, the junction there"), StopFromStart / 100.0));
								break;
							case EMoved::NearEnd:
								Why.Add(FString::Printf(TEXT("it is drawn within %.0f m of its lane's end, the junction there"), StopBeforeEnd / 100.0));
								break;
							case EMoved::PastEnd:
								Why.Add(LaneLength < StopFromStart + StopBeforeEnd
									? FString::Printf(TEXT("it is drawn past its lane's end, in the junction there, and the lane, %.0f m between its junctions, is too short for a vehicle to stand %.0f m past its start and %.0f m before its end"),
										LaneLength / 100.0, StopFromStart / 100.0, StopBeforeEnd / 100.0)
									: FString(TEXT("it is drawn past its lane's end, in the junction there")));
								break;
							default:
								if (Of.Road != INDEX_NONE)
								{
									Why.Add(TEXT("its lane leaves it no nearer"));
								}
								break;
							}
						}
						const bool bShort = Along > StopMovedSaid && (Spot.Moved == EMoved::ShortLane || (Spot.Moved == EMoved::PastEnd && LaneLength < StopFromStart + StopBeforeEnd));
						const FVector2D Here = FVector2D(FrontKerb) + Outward * Sidewalk * 0.5;
						FDreamCityDiagnostic Said = Warning(TEXT("DCT5706"), Drawn.Position, FString::Printf(TEXT("line %s: stop %s, drawn at (%.0f m, %.0f m), stands %.0f m from there, a vehicle's front at (%.1f m, %.1f m) by its road's %s kerb: %s. Draw it on the sidewalk of the road and the side it stands by, about (%.0f m, %.0f m)%s."),
							*LineName, *Drawn.Name.ToString(), Drawn.At.X / 100.0, Drawn.At.Y / 100.0, FVector2D::Distance(Drawn.At, FVector2D(Front)) / 100.0, Front.X / 100.0, Front.Y / 100.0,
							CompassOf(Outward), *FString::Join(Why, TEXT("; ")), Here.X / 100.0, Here.Y / 100.0,
							bShort ? *FString::Printf(TEXT(", or where its road between two junctions is %.0f m long and more"), (StopFromStart + StopBeforeEnd) / 100.0) : TEXT("")));
						Said.Ids = { Lane.SubEdge };
						Result.Diagnostics.Add(MoveTemp(Said));
					}
				}
				// Its doors a little behind its front; the kerb beside them on the side traffic keeps to, and people waiting
				// a little in from it.
				FVector Direction;
				FVector2D Out2D;
				const FVector Kerb = KerbAt(FMath::Max(Spot.Distance - 300.0, 0.0), Direction, Out2D);
				Stop.Direction = Direction;
				Stop.Kerb = Kerb;
				Stop.Waiting = Kerb + FVector(Out2D * (Sidewalk > 0.0 ? FMath::Min(WaitIn, Sidewalk * 0.5) : 0.0), bRoad ? Streets.KerbOf(SubEdge, bRightSide) : 0.0);
				FDreamCityLineLeg& Leg = Out.Legs.AddDefaulted_GetRef();
				const FWay& Way = Ways[S][Chosen[S]][Chosen[(S + 1) % Count]];
				Leg.Tracks = Way.Tracks;
				Leg.Length = static_cast<float>(Way.Cost);
			}
		}
		return Result;
	}
}
