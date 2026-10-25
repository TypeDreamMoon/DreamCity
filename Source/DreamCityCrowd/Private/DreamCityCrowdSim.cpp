// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdSim.h"

#include "Algo/BinarySearch.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"

namespace DreamCityCrowdSimPrivate
{
	/** Viewers that moved less than this since the walkways round them were gathered keep them, cm. */
	constexpr double RegatherDistance = 2000.0;

	/** Slower than this is standing, cm/s. */
	constexpr double StandingSpeed = 5.0;

	/** How soon someone closes up to the gap they keep behind another, s. */
	constexpr double CloseUp = 0.6;

	/** What someone keeps clear of the edge of a walkway, and of someone they pass, cm. */
	constexpr double Clearance = 10.0;
	constexpr double PassClearance = 15.0;

	/** Someone going their way this much slower than they like to walk is passed, where there is room. */
	constexpr double SlowerThan = 0.85;

	/** How slowly, as a share of their pace, two coming at each other with no room to pass squeeze by. */
	constexpr double Squeeze = 0.3;

	/** How near the end of their edge someone asks whether they may cross the road next, cm. */
	constexpr double AskAt = 300.0;

	/** A crossing's place, for the traffic to keep clear of, reaches this far beyond its edges, cm. */
	constexpr double Spill = 50.0;

	/** How long a driver takes to start braking, s. */
	constexpr double Reaction = 0.5;

	/** Someone this far above or below another is on another level, cm. */
	constexpr double OtherLevel = 200.0;

	/** The right of a way, on the ground: in Unreal's frame, +Y is right of +X. */
	FVector RightOf(const FVector& Along)
	{
		return FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
	}

	/** How far someone has to go to the end of their edge. */
	double ToEnd(const FDreamCityPersonPlace& Place, const double Length)
	{
		return Place.bForward ? Length - Place.Distance : Place.Distance;
	}
}

FDreamCityCrowdSim::FDreamCityCrowdSim(TSharedRef<const FDreamCityWalkGraph> InWalks, TSharedPtr<const FDreamCityCrossings> InCrossings, TArray<FDreamCityPersonKind> InKinds,
	const FDreamCityCrowdSettings& InSettings, const uint64 Seed)
	: Walks(MoveTemp(InWalks))
	, Crossings(MoveTemp(InCrossings))
	, Kinds(MoveTemp(InKinds))
	, Settings(InSettings)
	, Random(DreamCity::SeedFor(Seed, TEXT("crowd")))
	, Policy(MakeShared<FDreamCityCrowdPolicy>())
{
	if (Kinds.IsEmpty())
	{
		Kinds.AddDefaulted();
	}
}

double FDreamCityCrowdSim::Room(const int32 Edge, const double Radius) const
{
	using namespace DreamCityCrowdSimPrivate;
	return FMath::Max(Walks->GetEdges()[Edge].Width * 0.5 - Radius - Clearance, 0.0);
}

void FDreamCityCrowdSim::SetPolicy(TSharedPtr<IDreamCityCrowdPolicy> InPolicy)
{
	Policy = InPolicy ? InPolicy.ToSharedRef() : MakeShared<FDreamCityCrowdPolicy>();
}

int32 FDreamCityCrowdSim::ChooseNext(const int32 Edge, const int32 Node, const FDreamCityPerson& Person)
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	if (!Walks->GetNodes().IsValidIndex(Node))
	{
		return INDEX_NONE;
	}
	// Going somewhere: on along their way, where it goes on from here.
	if (Person.GoalEdge != INDEX_NONE && !Person.Route.IsEmpty())
	{
		const int32 Next = Person.Route[0];
		if (Edges.IsValidIndex(Next) && (Edges[Next].Start == Node || Edges[Next].End == Node))
		{
			return Next;
		}
	}
	TArray<int32, TInlineAllocator<8>> Options;
	TArray<double, TInlineAllocator<8>> Weights;
	for (const int32 Other : Walks->EdgesAt(Node))
	{
		if (Other == Edge || Edges[Other].Length <= 0.0 || Edges[Other].Start == Edges[Other].End)
		{
			continue;
		}
		const double Weight = Edges[Other].Kind == EDreamCityWalkwayKind::Crossing ? Settings.CrossingWeight
			: Edges[Other].Kind == EDreamCityWalkwayKind::Corner ? Settings.CornerWeight : Settings.AlongWeight;
		if (Weight > 0.0)
		{
			Options.Add(Other);
			Weights.Add(Weight);
		}
	}
	FDreamCityWayChoice Choice;
	Choice.Person = &Person;
	Choice.Edge = Edge;
	Choice.Node = Node;
	Choice.Ways = Options;
	Choice.Weights = Weights;
	const int32 Chosen = Policy->ChooseWay(*this, Choice, Random);
	// At the end of the way, or told to: back the way they came.
	return Options.IsValidIndex(Chosen) ? Options[Chosen] : Edge;
}

FDreamCityAgentHandle FDreamCityCrowdSim::Add(const FDreamCityPersonPlace& Place, const int32 Kind)
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	if (!Edges.IsValidIndex(Place.Edge) || Edges[Place.Edge].Start == INDEX_NONE || Edges[Place.Edge].Points.Num() < 2)
	{
		return FDreamCityAgentHandle();
	}
	const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
	FDreamCityPerson Person;
	Person.Kind = Kinds.IsValidIndex(Kind) ? Kind : 0;
	Person.Place = Place;
	Person.Place.Distance = FMath::Clamp(Place.Distance, 0.0, Edge.Length);
	const double Room = this->Room(Place.Edge, Kinds[Person.Kind].Radius);
	Person.Place.Side = FMath::Clamp(Place.Side, -Room, Room);
	Person.Previous = Person.Place;
	Person.Pace = FMath::Max(Settings.WalkSpeed * (1.0 + Random.Range(-Settings.SpeedSpread, Settings.SpeedSpread)), 1.0);
	Person.Speed = Person.Pace;
	Person.Keep = Random.Range(0.2, 0.9);
	Person.Number = Made++;
	Person.NextEdge = ChooseNext(Place.Edge, Place.bForward ? Edge.End : Edge.Start, Person);
	return People.Add(MoveTemp(Person));
}

bool FDreamCityCrowdSim::Remove(const FDreamCityAgentHandle& Person)
{
	return People.Remove(Person);
}

bool FDreamCityCrowdSim::SetExternal(const FDreamCityAgentHandle& Person, const bool bExternal)
{
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	Found->bExternal = bExternal;
	Found->bWaiting = false;
	Found->bCleared = false;
	Found->Previous = Found->Place;
	return true;
}

TArray<double> FDreamCityCrowdSim::KindWeightsAt(const int32 Edge) const
{
	const int32 Set = Density.Sets.IsValidIndex(Edge) ? Density.Sets[Edge] : INDEX_NONE;
	if (Density.KindSets.IsValidIndex(Set))
	{
		return Density.KindSets[Set];
	}
	TArray<double> Weights;
	for (const FDreamCityPersonKind& Kind : Kinds)
	{
		Weights.Add(Kind.Weight);
	}
	return Weights;
}

void FDreamCityCrowdSim::SetDensity(FDreamCityDensity InDensity)
{
	Density = MoveTemp(InDensity);
	GatheredAt.Reset();
}

bool FDreamCityCrowdSim::SetKept(const FDreamCityAgentHandle& Person, const bool bKept)
{
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	Found->bKept = bKept;
	return true;
}

bool FDreamCityCrowdSim::Restyle(const FDreamCityAgentHandle& Person, const int32 Kind, const double Pace)
{
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found || !Kinds.IsValidIndex(Kind))
	{
		return false;
	}
	Found->Kind = Kind;
	Found->Pace = FMath::Max(Pace, 1.0);
	const double Room = this->Room(Found->Place.Edge, Kinds[Kind].Radius);
	Found->Place.Side = FMath::Clamp(Found->Place.Side, -Room, Room);
	return true;
}

bool FDreamCityCrowdSim::SetOrders(const FDreamCityAgentHandle& Person, const FDreamCityPersonOrders& Orders)
{
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	Found->Orders = Orders;
	if (Orders.TurnBack != 0 && Orders.TurnBack != Found->TurnedBack)
	{
		Found->TurnedBack = Orders.TurnBack;
		if (!Found->bExternal)
		{
			// Back the way they came, from where they stand: on a crossing too, whatever the lights.
			FDreamCityPersonPlace& Place = Found->Place;
			const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Place.Edge];
			Place.bForward = !Place.bForward;
			Found->Previous = Place;
			Found->bWaiting = false;
			Found->bCleared = false;
			Found->NextEdge = ChooseNext(Place.Edge, Place.bForward ? Edge.End : Edge.Start, *Found);
		}
	}
	return true;
}

bool FDreamCityCrowdSim::Route(FDreamCityPerson& Person, const int32 Edge, const double Distance)
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	if (!Edges.IsValidIndex(Edge) || Edges[Edge].Points.Num() < 2 || !Edges.IsValidIndex(Person.Place.Edge))
	{
		return false;
	}
	const double Goal = FMath::Clamp(Distance, 0.0, Edges[Edge].Length);
	FDreamCityPersonPlace& Place = Person.Place;
	const FDreamCityWalkEdge& From = Edges[Place.Edge];
	const FDreamCityWalkEdge& To = Edges[Edge];
	TArray<int32> Best;
	bool bForward = Place.bForward;
	double Shortest = TNumericLimits<double>::Max();
	if (Place.Edge == Edge)
	{
		Shortest = FMath::Abs(Goal - Place.Distance);
		bForward = Goal >= Place.Distance;
	}
	else
	{
		// Off either end of the edge they are on, onto either end of the goal's: the shortest of the four ways.
		for (const bool bLeaveAtEnd : { true, false })
		{
			const int32 Leave = bLeaveAtEnd ? From.End : From.Start;
			const double ToLeave = bLeaveAtEnd ? From.Length - Place.Distance : Place.Distance;
			for (const bool bArriveAtStart : { true, false })
			{
				const int32 Arrive = bArriveAtStart ? To.Start : To.End;
				double Length = ToLeave + (bArriveAtStart ? Goal : To.Length - Goal);
				TArray<int32> Way;
				if (Leave != Arrive)
				{
					Way = Walks->FindRoute(Leave, Arrive);
					if (Way.IsEmpty() || Way.Contains(Place.Edge) || Way.Contains(Edge))
					{
						continue;
					}
				}
				for (const int32 Each : Way)
				{
					Length += Edges[Each].Length;
				}
				if (Length < Shortest)
				{
					Shortest = Length;
					Best = MoveTemp(Way);
					bForward = bLeaveAtEnd;
				}
			}
		}
		if (Shortest == TNumericLimits<double>::Max())
		{
			return false;
		}
		Best.Add(Edge);
	}
	Person.GoalEdge = Edge;
	Person.GoalDistance = Goal;
	Person.Route = MoveTemp(Best);
	Person.bArrived = false;
	if (!Person.bExternal)
	{
		if (Place.bForward != bForward)
		{
			Place.bForward = bForward;
			Person.Previous = Place;
			Person.bWaiting = false;
			Person.bCleared = false;
		}
		Person.NextEdge = ChooseNext(Place.Edge, Place.bForward ? From.End : From.Start, Person);
	}
	return true;
}

bool FDreamCityCrowdSim::SetGoal(const FDreamCityAgentHandle& Person, const int32 Edge, const double Distance)
{
	FDreamCityPerson* Found = People.Find(Person);
	return Found && Route(*Found, Edge, Distance);
}

bool FDreamCityCrowdSim::ClearGoal(const FDreamCityAgentHandle& Person)
{
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	const bool bHad = Found->GoalEdge != INDEX_NONE;
	Found->GoalEdge = INDEX_NONE;
	Found->Route.Reset();
	Found->bArrived = false;
	if (bHad && !Found->bExternal)
	{
		const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Found->Place.Edge];
		Found->NextEdge = ChooseNext(Found->Place.Edge, Found->Place.bForward ? Edge.End : Edge.Start, *Found);
	}
	return true;
}

bool FDreamCityCrowdSim::SetPlace(const FDreamCityAgentHandle& Person, const FDreamCityPersonPlace& Place, const double Speed)
{
	FDreamCityPerson* Found = People.Find(Person);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	if (!Found || !Edges.IsValidIndex(Place.Edge) || Edges[Place.Edge].Start == INDEX_NONE || Edges[Place.Edge].Points.Num() < 2)
	{
		return false;
	}
	const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
	const double Room = this->Room(Place.Edge, Kinds[Found->Kind].Radius);
	Found->Place = Place;
	Found->Place.Distance = FMath::Clamp(Place.Distance, 0.0, Edge.Length);
	Found->Place.Side = FMath::Clamp(Place.Side, -Room, Room);
	Found->Previous = Found->Place;
	Found->Speed = FMath::Max(Speed, 0.0);
	Found->Standing = 0.0;
	Found->bWaiting = false;
	Found->bCleared = false;
	// Back on the walkways: on their way again, from where they are.
	if (Found->GoalEdge == INDEX_NONE || !Route(*Found, Found->GoalEdge, Found->GoalDistance))
	{
		Found->NextEdge = ChooseNext(Place.Edge, Place.bForward ? Edge.End : Edge.Start, *Found);
	}
	return true;
}

void FDreamCityCrowdSim::Enter(FDreamCityPerson& Person, const int32 Edge, const int32 Node, const double Over)
{
	const FDreamCityWalkEdge& Onto = Walks->GetEdges()[Edge];
	FDreamCityPersonPlace& Place = Person.Place;
	// The same side of the way as they were on, as far over as there is room.
	const double Own = Place.bForward ? Place.Side : -Place.Side;
	const bool bFromStart = Onto.Start == Node;
	const double Room = this->Room(Edge, Kinds[Person.Kind].Radius);
	Place.Edge = Edge;
	Place.bForward = bFromStart;
	Place.Distance = bFromStart ? FMath::Min(Over, Onto.Length) : FMath::Max(Onto.Length - Over, 0.0);
	Place.Side = FMath::Clamp(bFromStart ? Own : -Own, -Room, Room);
	if (!Person.Route.IsEmpty() && Person.Route[0] == Edge)
	{
		Person.Route.RemoveAt(0, EAllowShrinking::No);
	}
	Person.NextEdge = ChooseNext(Edge, Walks->OtherEnd(Edge, Node), Person);
	Person.bWaiting = false;
	Person.bCleared = false;
}

bool FDreamCityCrowdSim::Threatens(const FDreamCityVehicleSim& Traffic, const int32 Track, const double ZoneStart, const double ZoneEnd)
{
	using namespace DreamCityCrowdSimPrivate;
	if (!bVehiclesSorted)
	{
		VehiclesOn.Reset();
		Traffic.GetVehicles().ForEach([this](const int32 Slot, const FDreamCityVehicle& Vehicle) { VehiclesOn.FindOrAdd(Vehicle.Place.Track).Add(Slot); });
		bVehiclesSorted = true;
	}
	const FDreamCityLaneGraph& Graph = Traffic.GetGraph();
	const double Braking = FMath::Max(Traffic.GetSettings().ComfortableBraking, 1.0);

	// The tracks a vehicle may be on and reach the place on Track: Track itself, those just after it with their back still on
	// it, and the two before it that lead onto it. Each with where its start is from Track's start, and the track a vehicle on
	// it must go on to.
	struct FWay
	{
		int32 Track = INDEX_NONE;
		double Start = 0.0;
		int32 Onto = INDEX_NONE;
		bool bBehindOnly = false;
	};
	TArray<FWay, TInlineAllocator<12>> Ways;
	Ways.Add({ Track, 0.0, INDEX_NONE, false });
	for (const int32 After : Graph.NextOf(Track))
	{
		Ways.Add({ After, Graph.GetTrack(Track).Length, INDEX_NONE, true });
	}
	for (const int32 Before : Graph.PreviousOf(Track))
	{
		const double Start = -Graph.GetTrack(Before).Length;
		Ways.Add({ Before, Start, Track, false });
		for (const int32 Further : Graph.PreviousOf(Before))
		{
			Ways.Add({ Further, Start - Graph.GetTrack(Further).Length, Before, false });
		}
	}

	for (const FWay& Way : Ways)
	{
		const TArray<int32>* On = VehiclesOn.Find(Way.Track);
		if (!On)
		{
			continue;
		}
		const FDreamCityTrack& Along = Graph.GetTrack(Way.Track);
		for (const int32 Slot : *On)
		{
			const FDreamCityVehicle& Vehicle = Traffic.GetVehicles()[Slot];
			if (Way.bBehindOnly && Vehicle.Place.Behind != Track)
			{
				continue;
			}
			// A vehicle on a lane comes onto the track only by the movement it takes.
			if (Way.Onto != INDEX_NONE && Along.IsLane() && Vehicle.NextMovement != Way.Onto)
			{
				continue;
			}
			const double Front = Way.Start + Vehicle.Place.Distance;
			const double Back = Front - Traffic.GetKinds()[Vehicle.Kind].Length;
			if (Back < ZoneEnd && Front > ZoneStart)
			{
				return true;
			}
			if (Front > ZoneStart)
			{
				continue;
			}
			// One that will stop at a red light before it gets there does not.
			if (Along.IsLane() && Along.StopAt >= 0.0 && Vehicle.Place.Distance <= Along.StopAt + 1.0 && Way.Start + Along.StopAt <= ZoneStart
				&& Vehicle.NextMovement != INDEX_NONE && Traffic.SignalOf(Vehicle.NextMovement) == EDreamCitySignal::Red)
			{
				continue;
			}
			const double Stopping = Vehicle.Speed * Reaction + FMath::Square(Vehicle.Speed) / (2.0 * Braking);
			if (ZoneStart - Front < Stopping)
			{
				return true;
			}
		}
	}
	return false;
}

FDreamCityCrossChoice FDreamCityCrowdSim::CrossingAhead(const int32 Edge, const FDreamCityPerson& Person, const FDreamCityVehicleSim* Traffic)
{
	using namespace DreamCityCrowdSimPrivate;
	FDreamCityCrossChoice Choice;
	Choice.Person = &Person;
	Choice.Crossing = Edge;
	Choice.bClear = true;
	const FDreamCityWalkEdge& Over = Walks->GetEdges()[Edge];
	Choice.Takes = Over.Length / FMath::Max(Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.01) * Settings.CrossingHurry, 1.0);
	const FDreamCityCrossing* Crossing = Crossings ? Crossings->Find(Edge) : nullptr;
	if (!Traffic || !Crossing)
	{
		return Choice;
	}
	Choice.bLights = Traffic->LightOf(Crossing->Node, Crossing->Road, Choice.Signal, Choice.SignalLeft);
	const bool bLetOver = !Choice.bLights || (Choice.Signal == EDreamCitySignal::Red && Choice.SignalLeft >= Choice.Takes + Settings.CrossingMargin);
	const double Half = Over.Width * 0.5 + Spill;
	for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
	{
		if (Threatens(*Traffic, Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half))
		{
			Choice.bTrafficClear = false;
			break;
		}
	}
	Choice.bClear = bLetOver && Choice.bTrafficClear;
	return Choice;
}

FIntPoint FDreamCityCrowdSim::CellOf(const FVector& Location) const
{
	const double Size = FMath::Max(Settings.LookAhead, 100.0);
	return FIntPoint(FMath::FloorToInt32(Location.X / Size), FMath::FloorToInt32(Location.Y / Size));
}

void FDreamCityCrowdSim::Locate()
{
	Spots.SetNum(People.Slots());
	Cells.Reset();
	People.ForEach([this](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (Person.bExternal)
		{
			return;
		}
		FSpot& Spot = Spots[Slot];
		Spot.Location = LocationOf(Person.Place, &Spot.Facing);
		Spot.Right = DreamCityCrowdSimPrivate::RightOf(Spot.Facing);
		Cells.FindOrAdd(CellOf(Spot.Location)).Add(Slot);
	});
}

void FDreamCityCrowdSim::SetSettings(const FDreamCityCrowdSettings& InSettings)
{
	const bool bKeepRight = Settings.bKeepRight;
	Settings = InSettings;
	Settings.bKeepRight = bKeepRight;
}

void FDreamCityCrowdSim::Step(const double DeltaSeconds, const TConstArrayView<FDreamCityViewer> Viewers, const FDreamCityVehicleSim* Traffic)
{
	using namespace DreamCityCrowdSimPrivate;
	if (DeltaSeconds <= 0.0)
	{
		return;
	}
	bVehiclesSorted = false;
	Locate();
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const double Mine = Settings.bKeepRight ? 1.0 : -1.0;

	// How fast each walks and where across the way they go, from where everyone was at the step's start: none sees another
	// half-moved.
	struct FMove
	{
		int32 Slot = INDEX_NONE;
		double Speed = 0.0;
		double Side = 0.0;
		bool bWaiting = false;
		bool bCleared = false;
	};
	TArray<FMove> Moves;
	Moves.Reserve(People.Num());
	People.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (Person.bExternal)
		{
			return;
		}
		const FDreamCityPersonPlace& Place = Person.Place;
		const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
		const double Way = Place.bForward ? 1.0 : -1.0;
		const double Radius = Kinds[Person.Kind].Radius;
		const double Room = this->Room(Place.Edge, Radius);
		// Across the way as they walk it: to their right is positive.
		const double Here = Place.Side * Way;
		const double Kept = Mine * Person.Keep * Room;
		const double Pace = Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.0) * (Edge.Kind == EDreamCityWalkwayKind::Crossing ? Settings.CrossingHurry : 1.0);
		// Told to stand, or come where they were going: they stop where they are, as they can.
		double Cap = Person.Orders.bStand || Person.bArrived ? 0.0 : Pace;
		double Want = Kept;

		// Who is ahead of them, or beside them, on whatever walkway: in their way, and in the line they would keep. Measured
		// where they stand, not along the walkways, which bend at the kerbs; and, near the end of their walkway, as they will
		// face on the next, for whoever is round the corner.
		double NearestInLine = TNumericLimits<double>::Max();
		double LineSide = 0.0;
		double LineBoth = 0.0;
		bool bLineComing = false;
		bool bLineSlower = false;
		TArray<TPair<double, double>, TInlineAllocator<8>> Coming;
		const FSpot& Spot = Spots[Slot];
		const FIntPoint Cell = CellOf(Spot.Location);
		const double Left = ToEnd(Place, Edge.Length);
		TOptional<FSpot> Round;
		if (Left < Settings.LookAhead && Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Points.Num() >= 2)
		{
			const FDreamCityWalkEdge& Next = Edges[Person.NextEdge];
			const int32 Node = Place.bForward ? Edge.End : Edge.Start;
			const FVector Towards = Next.Start == Node ? Next.Points[1] - Next.Points[0] : Next.Points[Next.Points.Num() - 2] - Next.Points.Last();
			FSpot& Then = Round.Emplace();
			Then.Facing = Towards.GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, Spot.Facing);
			Then.Right = RightOf(Then.Facing);
			Then.Location = Walks->GetNodes()[Node] + Then.Right * Here;
		}
		// Slows them for someone in their way, Ahead of them and Across to their right.
		const auto Keep = [&](const FDreamCityPerson& Other, const double Ahead, const double Across, const double Along, const double Both)
		{
			if (Ahead <= 0.0 || FMath::Abs(Across) >= Both + Clearance)
			{
				return;
			}
			const double Free = Ahead - Both - Settings.Gap;
			if (Along < -0.5)
			{
				Cap = FMath::Min(Cap, FMath::Max(Pace * Squeeze, Free / (2.0 * CloseUp)));
			}
			else if (Along > 0.5)
			{
				Cap = FMath::Min(Cap, FMath::Max(Other.Speed * Along + Free / CloseUp, 0.0));
			}
			else if (Other.Number < Person.Number)
			{
				// Their ways cross: whoever came later lets the other by.
				Cap = FMath::Min(Cap, FMath::Max(Free / CloseUp, 0.0));
			}
		};
		for (int32 CellY = Cell.Y - 1; CellY <= Cell.Y + 1; ++CellY)
		{
			for (int32 CellX = Cell.X - 1; CellX <= Cell.X + 1; ++CellX)
			{
				const TArray<int32>* InCell = Cells.Find(FIntPoint(CellX, CellY));
				if (!InCell)
				{
					continue;
				}
				for (const int32 OtherSlot : *InCell)
				{
					if (OtherSlot == Slot)
					{
						continue;
					}
					const FDreamCityPerson& Other = People[OtherSlot];
					const FSpot& Theirs = Spots[OtherSlot];
					const FVector Delta = Theirs.Location - Spot.Location;
					// On the same walkway, or on the next where they are about to go onto it: along them, through the end they
					// share. Where a walkway bends sharply, round a corner drawn in a few points, two coming at each other on it
					// face across each other where they stand, as though their ways crossed.
					const bool bSameWay = Other.Place.Edge == Place.Edge;
					const bool bNextWay = !bSameWay && Round && Other.Place.Edge == Person.NextEdge;
					double Ahead = 0.0;
					double There = 0.0;
					double Along = 0.0;
					if (bSameWay)
					{
						Ahead = (Other.Place.Distance - Place.Distance) * Way;
						There = Other.Place.Side * Way;
						Along = Other.Place.bForward == Place.bForward ? 1.0 : -1.0;
					}
					else if (bNextWay)
					{
						const FDreamCityWalkEdge& Next = Edges[Person.NextEdge];
						const bool bFromStart = Next.Start == (Place.bForward ? Edge.End : Edge.Start);
						Ahead = Left + (bFromStart ? Other.Place.Distance : Next.Length - Other.Place.Distance);
						There = Other.Place.Side * (bFromStart ? 1.0 : -1.0);
						Along = Other.Place.bForward == bFromStart ? 1.0 : -1.0;
					}
					else
					{
						Ahead = FVector::DotProduct(Delta, Spot.Facing);
						There = Here + FVector::DotProduct(Delta, Spot.Right);
						Along = FVector::DotProduct(Theirs.Facing, Spot.Facing);
					}
					if (Ahead == 0.0)
					{
						// Side by side to the centimetre: the one made first is ahead.
						Ahead = OtherSlot < Slot ? UE_DOUBLE_SMALL_NUMBER : -UE_DOUBLE_SMALL_NUMBER;
					}
					const double Both = Radius + Kinds[Other.Kind].Radius;
					if (FMath::Abs(Delta.Z) > OtherLevel)
					{
						continue;
					}
					if (Round && !bNextWay)
					{
						// Round the corner: past where they turn, as they will face then.
						const FVector FromTurn = Theirs.Location - Round->Location;
						const double Beyond = FVector::DotProduct(FromTurn, Round->Facing);
						if (Beyond > -Both && Left + Beyond <= Settings.LookAhead)
						{
							Keep(Other, Left + Beyond, FVector::DotProduct(FromTurn, Round->Right), FVector::DotProduct(Theirs.Facing, Round->Facing), Both);
						}
					}
					if (Ahead > Settings.LookAhead || Ahead <= -Both)
					{
						continue;
					}
					const bool bComing = Along < -0.5;
					const bool bSame = Along > 0.5;
					// Someone coming the other way is kept clear of until past: not drifted back towards while still beside them.
					const bool bNotPast = bComing && Ahead > -Both;
					if (bNotPast)
					{
						Coming.Emplace(There, Both);
					}
					Keep(Other, Ahead, There - Here, Along, Both);
					const bool bSlower = bSame && Other.Speed < Person.Pace * SlowerThan;
					// Whoever is in the line they would keep: someone coming, ahead; someone going their way, slower, ahead or
					// beside.
					if (FMath::Abs(There - Kept) < Both + Clearance && (bNotPast || bSlower) && Ahead < NearestInLine)
					{
						NearestInLine = Ahead;
						LineSide = There;
						LineBoth = Both;
						bLineComing = bComing;
						bLineSlower = bSlower;
					}
				}
			}
		}
		if (NearestInLine < TNumericLimits<double>::Max())
		{
			if (bLineComing)
			{
				// Keep to their own side of whoever is coming.
				Want = LineSide + Mine * (LineBoth + PassClearance);
			}
			else if (bLineSlower)
			{
				// Pass on the other side, unless someone coming is there.
				const double Pass = LineSide - Mine * (LineBoth + PassClearance);
				bool bClear = FMath::Abs(Pass) <= Room;
				for (const TPair<double, double>& Other : Coming)
				{
					bClear &= FMath::Abs(Other.Key - Pass) >= Other.Value + Clearance;
				}
				if (bClear)
				{
					Want = Pass;
				}
			}
		}
		Want = FMath::Clamp(Want, -Room, Room);

		// A road to cross at the end of the edge: ask as they come to it, and wait at its kerb until let over.
		bool bWaiting = false;
		bool bCleared = Person.bCleared;
		if (Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing
			&& !bCleared && Left < AskAt)
		{
			const FDreamCityCrossChoice Choice = CrossingAhead(Person.NextEdge, Person, Traffic);
			if (Policy->Cross(*this, Choice))
			{
				bCleared = true;
			}
			else
			{
				const double ToKerb = FMath::Max(Left - Radius, 0.0);
				Cap = FMath::Min(Cap, FMath::Sqrt(2.0 * Settings.Deceleration * ToKerb));
				bWaiting = ToKerb < 1.0;
			}
		}

		FMove& Move = Moves.AddDefaulted_GetRef();
		Move.Slot = Slot;
		const double Target = FMath::Clamp(Cap, 0.0, Pace);
		Move.Speed = Person.Speed < Target ? FMath::Min(Person.Speed + Settings.Acceleration * DeltaSeconds, Target)
			: FMath::Max(Person.Speed - Settings.Deceleration * DeltaSeconds, Target);
		// Slowed for whoever is ahead at once, not as they can: walkers stop in a step.
		Move.Speed = FMath::Min(Move.Speed, Target);
		Move.Side = Here + FMath::Clamp(Want - Here, -Settings.SideSpeed * DeltaSeconds, Settings.SideSpeed * DeltaSeconds);
		Move.bWaiting = bWaiting;
		Move.bCleared = bCleared;
	});

	for (const FMove& Move : Moves)
	{
		FDreamCityPerson& Person = People[Move.Slot];
		FDreamCityPersonPlace& Place = Person.Place;
		const double Way = Place.bForward ? 1.0 : -1.0;
		Person.Previous = Place;
		Person.Speed = Move.Speed;
		Person.bWaiting = Move.bWaiting;
		Person.bCleared = Move.bCleared;
		Person.Standing = Person.Speed < StandingSpeed ? Person.Standing + DeltaSeconds : 0.0;
		Place.Side = Move.Side * Way;
		double Travel = Person.Speed * DeltaSeconds;
		Person.Walked += Travel;
		// Along the edge, and on along the next where it ends; never onto a road not yet let over.
		for (int32 Hops = 0; Travel > 0.0 && Hops < 4; ++Hops)
		{
			const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
			// Come to where they were going: they stand there.
			if (Person.GoalEdge == Place.Edge && Person.Route.IsEmpty() && !Person.bArrived)
			{
				const double Ahead = (Person.GoalDistance - Place.Distance) * (Place.bForward ? 1.0 : -1.0);
				if (Ahead >= -1.0 && Travel >= Ahead)
				{
					Place.Distance = Person.GoalDistance;
					Person.bArrived = true;
					break;
				}
			}
			const double Left = ToEnd(Place, Edge.Length);
			if (Travel <= Left)
			{
				Place.Distance += Travel * (Place.bForward ? 1.0 : -1.0);
				break;
			}
			Travel -= Left;
			const int32 Node = Place.bForward ? Edge.End : Edge.Start;
			const bool bRoadAhead = Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge
				&& Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing && !Person.bCleared;
			if (Person.bWaiting || bRoadAhead || !Edges.IsValidIndex(Person.NextEdge))
			{
				Place.Distance = Place.bForward ? Edge.Length : 0.0;
				break;
			}
			Enter(Person, Person.NextEdge, Node, 0.0);
		}
	}
	Time += DeltaSeconds;

	Despawn(Viewers);
	Spawn(Viewers, Settings.SpawnsPerStep, false);
}

void FDreamCityCrowdSim::Populate(const TConstArrayView<FDreamCityViewer> Viewers)
{
	Spawn(Viewers, Settings.MaxPeople, true);
}

void FDreamCityCrowdSim::GatherObstacles(TArray<FDreamCityObstacle>& Out) const
{
	using namespace DreamCityCrowdSimPrivate;
	if (!Crossings)
	{
		return;
	}
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	TArray<int32> Taken;
	People.ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		if (Person.bExternal)
		{
			return;
		}
		const FDreamCityWalkEdge& Edge = Edges[Person.Place.Edge];
		if (Edge.Kind == EDreamCityWalkwayKind::Crossing)
		{
			Taken.AddUnique(Person.Place.Edge);
		}
		else if (Person.bCleared && Edges.IsValidIndex(Person.NextEdge) && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing)
		{
			Taken.AddUnique(Person.NextEdge);
		}
	});
	Taken.Sort();
	for (const int32 Edge : Taken)
	{
		const FDreamCityCrossing* Crossing = Crossings->Find(Edge);
		if (!Crossing)
		{
			continue;
		}
		const double Half = Edges[Edge].Width * 0.5 + Spill;
		for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
		{
			FDreamCityObstacle& Obstacle = Out.AddDefaulted_GetRef();
			Obstacle.Track = Conflict.Track;
			Obstacle.Distance = Conflict.AlongTrack + Half;
			Obstacle.Length = Half * 2.0;
			Obstacle.Speed = 0.0;
		}
	}
}

FVector FDreamCityCrowdSim::LocationOf(const FDreamCityPersonPlace& Place, FVector* OutFacing) const
{
	using namespace DreamCityCrowdSimPrivate;
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Place.Edge];
	const TArray<FVector>& Points = Edge.Points;
	if (Points.Num() < 2)
	{
		FVector Along;
		const FVector Middle = Walks->PointAt(Place.Edge, Place.Distance, &Along);
		if (OutFacing)
		{
			*OutFacing = (Place.bForward ? Along : -Along).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
		}
		return Middle + RightOf(Along) * Place.Side;
	}
	const TArray<double>& Distances = Edge.Distances;
	const int32 Segment = FMath::Clamp(int32(Algo::UpperBound(Distances, Place.Distance)) - 1, 0, Points.Num() - 2);
	const double Span = Distances[Segment + 1] - Distances[Segment];
	const double T = Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((Place.Distance - Distances[Segment]) / Span, 0.0, 1.0) : 0.0;
	const FVector Along = (Points[Segment + 1] - Points[Segment]).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
	if (OutFacing)
	{
		*OutFacing = Place.bForward ? Along : -Along;
	}
	// Off the middle along the way's mitred sides, so that someone to one side goes round a bend in it, not jumping across
	// as the way turns: at each bend, the side is out along the bend's bisector, as far as keeps it Side from both stretches.
	const auto SideAt = [&Points](const int32 Point)
	{
		const auto RightOfStretch = [&Points](const int32 From) { return RightOf(Points[From + 1] - Points[From]); };
		if (Point == 0)
		{
			return RightOfStretch(0);
		}
		if (Point == Points.Num() - 1)
		{
			return RightOfStretch(Points.Num() - 2);
		}
		const FVector Before = RightOfStretch(Point - 1);
		const FVector After = RightOfStretch(Point);
		const FVector Bisector = (Before + After).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, After);
		return Bisector / FMath::Max(FVector::DotProduct(Bisector, After), 0.5);
	};
	return FMath::Lerp(Points[Segment] + SideAt(Segment) * Place.Side, Points[Segment + 1] + SideAt(Segment + 1) * Place.Side, T);
}

FTransform FDreamCityCrowdSim::TransformOf(const int32 Slot, const double Alpha) const
{
	const FDreamCityPerson& Person = People[Slot];
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const auto Stand = [this](const FDreamCityPersonPlace& Place)
	{
		FVector Facing;
		const FVector Where = LocationOf(Place, &Facing);
		return FTransform(FRotationMatrix::MakeFromX(Facing).ToQuat(), Where);
	};
	FTransform Now = Stand(Person.Place);
	if (Person.bWaiting && Edges.IsValidIndex(Person.NextEdge) && Edges[Person.NextEdge].Points.Num() >= 2)
	{
		// Waiting at the kerb, they face the road they will cross.
		const FDreamCityWalkEdge& Over = Edges[Person.NextEdge];
		const int32 Node = Person.Place.bForward ? Edges[Person.Place.Edge].End : Edges[Person.Place.Edge].Start;
		const FVector Towards = Over.Start == Node ? Over.Points[1] - Over.Points[0] : Over.Points[Over.Points.Num() - 2] - Over.Points.Last();
		Now.SetRotation(FRotationMatrix::MakeFromX(Towards.GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector)).ToQuat());
	}
	if (Alpha >= 1.0 || !Edges.IsValidIndex(Person.Previous.Edge))
	{
		return Now;
	}
	const FTransform Then = Stand(Person.Previous);
	FTransform Between;
	Between.Blend(Then, Now, float(FMath::Clamp(Alpha, 0.0, 1.0)));
	return Between;
}

void FDreamCityCrowdSim::Gather(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityCrowdSimPrivate;
	bool bStale = GatheredAt.Num() != Viewers.Num();
	for (int32 Index = 0; !bStale && Index < Viewers.Num(); ++Index)
	{
		bStale = FVector::Dist(GatheredAt[Index], Viewers[Index].Location) > RegatherDistance;
	}
	if (!bStale)
	{
		return;
	}
	GatheredAt.Reset();
	TSet<int32> Near;
	for (const FDreamCityViewer& Viewer : Viewers)
	{
		GatheredAt.Add(Viewer.Location);
		for (const int32 Edge : Walks->EdgesNear(Viewer.Location, Settings.SpawnRadius))
		{
			Near.Add(Edge);
		}
	}
	Candidates.Reset();
	CandidateLengths.Reset();
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	for (const int32 Edge : Near)
	{
		// People come on sidewalks and corners, not halfway over a road.
		if (Edges[Edge].Kind != EDreamCityWalkwayKind::Crossing && Edges[Edge].Length > 0.0 && Edges[Edge].Start != Edges[Edge].End)
		{
			Candidates.Add(Edge);
		}
	}
	Candidates.Sort();
	double Total = 0.0;
	for (const int32 Edge : Candidates)
	{
		const double Length = Edges[Edge].Length * (Density.Scale.IsValidIndex(Edge) ? Density.Scale[Edge] : 1.0);
		CandidateLengths.Add(Length);
		Total += Length;
	}
	Target = FMath::Min(Settings.MaxPeople, FMath::RoundToInt32(Settings.Density * Total / 100000.0));
}

void FDreamCityCrowdSim::Despawn(const TConstArrayView<FDreamCityViewer> Viewers)
{
	if (Viewers.IsEmpty())
	{
		return;
	}
	TArray<FDreamCityAgentHandle> Gone;
	People.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		const double Radius = Kinds[Person.Kind].Radius;
		const FVector Where = LocationOf(Person.Place);
		// One whose place is told from outside goes when whoever tells it says; one kept, never.
		if (Person.bExternal || Person.bKept || DreamCity::Agents::IsSeen(Where, Radius, Viewers, Settings.ViewDistance))
		{
			return;
		}
		if (DreamCity::Agents::NearestViewer(Where, Viewers) > Settings.DespawnRadius || Person.Standing > Settings.StuckTime)
		{
			Gone.Add(People.HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		People.Remove(Handle);
	}
}

void FDreamCityCrowdSim::Spawn(const TConstArrayView<FDreamCityViewer> Viewers, const int32 Most, const bool bSeenToo)
{
	using namespace DreamCityCrowdSimPrivate;
	if (Viewers.IsEmpty())
	{
		return;
	}
	Gather(Viewers);
	if (Candidates.IsEmpty())
	{
		return;
	}
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	TArray<double, TInlineAllocator<8>> KindWeights;
	for (const FDreamCityPersonKind& Kind : Kinds)
	{
		KindWeights.Add(Kind.Weight);
	}
	int32 Added = 0;
	for (int32 Tries = Most * 8; Added < Most && People.Num() < Target && Tries > 0; --Tries)
	{
		FDreamCityPersonPlace Place;
		const int32 Candidate = Random.Weighted(CandidateLengths);
		if (Candidate == INDEX_NONE)
		{
			break;
		}
		Place.Edge = Candidates[Candidate];
		const int32 Set = Density.Sets.IsValidIndex(Place.Edge) ? Density.Sets[Place.Edge] : INDEX_NONE;
		const int32 Kind = FMath::Max(Random.Weighted(Density.KindSets.IsValidIndex(Set) ? TArrayView<const double>(Density.KindSets[Set]) : TArrayView<const double>(KindWeights)), 0);
		const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
		const double Radius = Kinds[Kind].Radius;
		Place.Distance = Random.Range(0.0, Edge.Length);
		Place.bForward = Random.Fraction() < 0.5;
		const double Room = this->Room(Place.Edge, Radius);
		Place.Side = Random.Range(-Room, Room);
		const FVector Where = LocationOf(Place);
		const double Nearest = DreamCity::Agents::NearestViewer(Where, Viewers);
		if (Nearest > Settings.SpawnRadius)
		{
			continue;
		}
		if (!bSeenToo && (Nearest < Settings.MinSpawnDistance || DreamCity::Agents::IsSeen(Where, Radius, Viewers, Settings.ViewDistance)))
		{
			continue;
		}
		// Room where they stand: nobody within reach of them on the edge.
		bool bRoom = true;
		People.ForEach([&](const int32, const FDreamCityPerson& Other)
		{
			if (bRoom && Other.Place.Edge == Place.Edge)
			{
				const double Both = Radius + Kinds[Other.Kind].Radius;
				bRoom = FMath::Abs(Other.Place.Distance - Place.Distance) >= Both + Settings.Gap || FMath::Abs(Other.Place.Side - Place.Side) >= Both + Clearance;
			}
		});
		if (!bRoom)
		{
			continue;
		}
		Add(Place, Kind);
		++Added;
	}
}

uint32 FDreamCityCrowdSim::Digest() const
{
	uint32 Hash = GetTypeHash(People.Num());
	People.ForEach([&Hash](const int32 Slot, const FDreamCityPerson& Person)
	{
		Hash = HashCombine(Hash, GetTypeHash(Slot));
		Hash = HashCombine(Hash, GetTypeHash(Person.Number));
		Hash = HashCombine(Hash, GetTypeHash(Person.Place.Edge));
		Hash = HashCombine(Hash, GetTypeHash(Person.Place.bForward));
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Person.Place.Distance * 100.0)));
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Person.Place.Side * 100.0)));
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Person.Speed * 100.0)));
		Hash = HashCombine(Hash, GetTypeHash(Person.NextEdge));
		Hash = HashCombine(Hash, GetTypeHash(Person.Kind));
	});
	return Hash;
}
