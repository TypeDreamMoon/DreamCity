// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdSim.h"

#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"

namespace DreamCityCrowdSimPrivate
{
	/** Viewers that moved less than this since the walkways round them were gathered keep them, cm. */
	constexpr double RegatherDistance = 2000.0;

	/** Dealt again (Redeal): how many may come a step, and how many steps on with none coming it gives up. */
	constexpr int32 RedealSpawnsPerStep = 32;
	constexpr int32 RedealPatience = 30;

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

	/** How near the kerb someone coming off a crossing is, in the line of one waiting there to go on, for the one waiting to
	 *  hold at the kerb and let them off first, cm. */
	constexpr double LetOffReach = 300.0;

	/** Slower than this at a kerb, cm/s, someone is standing there waiting. */
	constexpr double WaitingSpeed = 10.0;

	/** A crossing's place, for the traffic to keep clear of, reaches this far beyond its edges, cm: as far as the traffic keeps
	 *  clear of it to stop. */
	constexpr double Spill = FDreamCityCrossings::Spill;

	/** How long a driver takes to start braking, s. */
	constexpr double Reaction = 0.5;

	/** Someone this far above or below another is on another level, cm. */
	constexpr double OtherLevel = 200.0;

	/** Over a road away from its crossings: they take a way no nearer than this ahead of them, cm; step over to the road's
	 *  side of the sidewalk this far from where they step off, cm; wait at the kerb this long for a gap before walking on, s;
	 *  and, going somewhere, cross so only where it saves them this much of the way round by a crossing, cm. */
	constexpr double JaywalkAhead = 200.0;
	constexpr double JaywalkSidestep = 500.0;
	constexpr double JaywalkPatience = 10.0;
	constexpr double JaywalkSaving = 2000.0;

	/** Coming off a way over the road, within this of its end they look for room on the far sidewalk, cm; for anyone on the
	 *  spot they step onto or reaching it within LandingLook, s; and wait a metre short of it, up on the kerb, for at most
	 *  LandingPatience, s. */
	constexpr double JaywalkLanding = 200.0;
	constexpr double LandingLook = 1.5;
	constexpr double LandingShort = 100.0;
	constexpr double LandingPatience = 3.0;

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
	, JaywalkSeed(DreamCity::SeedFor(Seed, TEXT("crowd/jaywalk")))
	, Policy(MakeShared<FDreamCityCrowdPolicy>())
{
	if (Kinds.IsEmpty())
	{
		Kinds.AddDefaulted();
	}
}

FDreamCityCrowdSim::~FDreamCityCrowdSim()
{
	Settle();
}

void FDreamCityCrowdSim::Settle()
{
	if (bBegun)
	{
		Begun.Wait();
		bBegun = false;
	}
}

bool FDreamCityCrowdSim::IsRiding(const FDreamCityPerson& Person) const
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	return Edges.IsValidIndex(Person.Place.Edge) && Edges[Person.Place.Edge].IsRidden();
}

double FDreamCityCrowdSim::WalkingSpeedOf(const FDreamCityPerson& Person) const
{
	return IsRiding(Person) ? 0.0 : Person.Speed;
}

double FDreamCityCrowdSim::Room(const int32 Edge, const double Radius) const
{
	using namespace DreamCityCrowdSimPrivate;
	return FMath::Max(Walks->GetEdges()[Edge].Width * 0.5 - Radius - Clearance, 0.0);
}

void FDreamCityCrowdSim::SetPolicy(TSharedPtr<IDreamCityCrowdPolicy> InPolicy)
{
	Settle();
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
		// Not up an escalator the wrong way.
		if (Other == Edge || Edges[Other].Length <= 0.0 || Edges[Other].Start == Edges[Other].End || !Edges[Other].LeavesFrom(Node))
		{
			continue;
		}
		const double Weight = Edges[Other].Kind == EDreamCityWalkwayKind::Crossing ? Settings.CrossingWeight
			: Edges[Other].Kind == EDreamCityWalkwayKind::Corner ? Settings.CornerWeight
			: Edges[Other].Kind == EDreamCityWalkwayKind::Open ? Settings.OpenWeight : Settings.AlongWeight;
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
	Settle();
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
	PlanJaywalk(Person);
	return People.Add(MoveTemp(Person));
}

bool FDreamCityCrowdSim::Remove(const FDreamCityAgentHandle& Person)
{
	Settle();
	return People.Remove(Person);
}

bool FDreamCityCrowdSim::SetExternal(const FDreamCityAgentHandle& Person, const bool bExternal)
{
	Settle();
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	Found->bExternal = bExternal;
	Found->bWaiting = false;
	Found->bCleared = false;
	Found->Previous = Found->Place;
	// Off the point they were at on their own feet -- run from a car, knocked off it: at it no more.
	if (bExternal)
	{
		Found->AtSpot = FDreamCityPersonAtSpot();
	}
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
	Settle();
	Density = MoveTemp(InDensity);
	GatheredAt.Reset();
}

void FDreamCityCrowdSim::SetBlocks(TArray<FDreamCityWalkBlock> InBlocks)
{
	Settle();
	Blocks = MoveTemp(InBlocks);
	BlockCells.Reset();
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		BlockCells.FindOrAdd(CellOf(Blocks[Index].Location)).Add(Index);
	}
}

bool FDreamCityCrowdSim::SetKept(const FDreamCityAgentHandle& Person, const bool bKept)
{
	Settle();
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
	Settle();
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
	Settle();
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found)
	{
		return false;
	}
	const bool bJaywalkNews = Orders.JaywalkShare != Found->Orders.JaywalkShare || Orders.JaywalkMaxLanes != Found->Orders.JaywalkMaxLanes;
	Found->Orders = Orders;
	if (bJaywalkNews && !Found->bExternal)
	{
		// Told otherwise of crossing away from the crossings: whether they do so on the sidewalk they are on, as told now; let
		// over where they no longer mean to cross, they are not.
		const int32 Meant = Found->Jaywalk;
		PlanJaywalk(*Found);
		if (Meant != INDEX_NONE && Found->Jaywalk != Meant)
		{
			Found->bCleared = false;
		}
	}
	if (Orders.TurnBack != 0 && Orders.TurnBack != Found->TurnedBack)
	{
		Found->TurnedBack = Orders.TurnBack;
		if (!Found->bExternal)
		{
			// Back the way they came, from where they stand: on a crossing too, whatever the lights; on their way over a road
			// away from its crossings, back to the sidewalk they left, to walk back along it.
			FDreamCityPersonPlace& Place = Found->Place;
			const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Place.Edge];
			Place.bForward = !Place.bForward;
			Found->Previous = Place;
			Found->bWaiting = false;
			Found->bCleared = false;
			Found->Heading = -Found->Heading;
			Found->NextEdge = ChooseNext(Place.Edge, Place.bForward ? Edge.End : Edge.Start, *Found);
			PlanJaywalk(*Found);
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
	if (From.Kind == EDreamCityWalkwayKind::Jaywalk)
	{
		// Over a road away from its crossings, where no way goes on from: on their way from the far side, once there.
		Person.GoalEdge = Edge;
		Person.GoalDistance = Goal;
		Person.Route.Reset();
		Person.bArrived = false;
		return true;
	}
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
		ChooseOnward(Person);
	}
	return true;
}

bool FDreamCityCrowdSim::SetGoal(const FDreamCityAgentHandle& Person, const int32 Edge, const double Distance)
{
	Settle();
	FDreamCityPerson* Found = People.Find(Person);
	return Found && Route(*Found, Edge, Distance);
}

bool FDreamCityCrowdSim::ClearGoal(const FDreamCityAgentHandle& Person)
{
	Settle();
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
		ChooseOnward(*Found);
	}
	return true;
}

bool FDreamCityCrowdSim::SetPlace(const FDreamCityAgentHandle& Person, const FDreamCityPersonPlace& Place, const double Speed)
{
	Settle();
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
		PlanJaywalk(*Found);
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
	PlanJaywalk(Person);
}

void FDreamCityCrowdSim::ChooseOnward(FDreamCityPerson& Person)
{
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Person.Place.Edge];
	const int32 WasNext = Person.NextEdge;
	const int32 WasJaywalk = Person.Jaywalk;
	Person.NextEdge = ChooseNext(Person.Place.Edge, Person.Place.bForward ? Edge.End : Edge.Start, Person);
	PlanJaywalk(Person);
	// Let over, or waiting to be, for the way on they were going to take: going on another way now, they are asked again
	// there -- never kept let over a crossing they no longer mean to go onto, keeping the traffic off it.
	if (Person.NextEdge != WasNext || Person.Jaywalk != WasJaywalk)
	{
		Person.bWaiting = false;
		Person.bCleared = false;
	}
}

void FDreamCityCrowdSim::PlanJaywalk(FDreamCityPerson& Person)
{
	using namespace DreamCityCrowdSimPrivate;
	Person.Jaywalk = INDEX_NONE;
	const FDreamCityPersonPlace& Place = Person.Place;
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const double Share = Person.Orders.JaywalkShare >= 0.0 ? Person.Orders.JaywalkShare : Settings.JaywalkShare;
	if (Share <= 0.0 || Person.bExternal || Person.bArrived || !Edges.IsValidIndex(Place.Edge) || Edges[Place.Edge].Kind != EDreamCityWalkwayKind::Sidewalk)
	{
		return;
	}
	const TConstArrayView<int32> Ways = Walks->JaywalksFrom(Place.Edge);
	if (Ways.IsEmpty())
	{
		return;
	}
	FDreamCityRandom Draw(DreamCity::SeedFor(JaywalkSeed, *FString::Printf(TEXT("%u/%d/%lld"), Person.Number, Place.Edge, FMath::RoundToInt64(Person.Walked))));
	if (Draw.Fraction() >= Share)
	{
		return;
	}
	// The ways they would take: ahead of them, over no more lanes than they cross so.
	const int32 MaxLanes = Person.Orders.JaywalkMaxLanes >= 0 ? Person.Orders.JaywalkMaxLanes : Settings.JaywalkMaxLanes;
	const double Way = Place.bForward ? 1.0 : -1.0;
	TArray<const FDreamCityJaywalk*, TInlineAllocator<16>> Ahead;
	for (const int32 Index : Ways)
	{
		const FDreamCityJaywalk& Jaywalk = Walks->GetJaywalks()[Index];
		const FDreamCityCrossing* Over = Crossings ? Crossings->Find(Jaywalk.Edge) : nullptr;
		if ((Jaywalk.DistanceOn(Place.Edge) - Place.Distance) * Way >= JaywalkAhead && (!Over || Over->Lanes <= MaxLanes))
		{
			Ahead.Add(&Jaywalk);
		}
	}
	if (Ahead.IsEmpty())
	{
		return;
	}
	if (Person.GoalEdge == INDEX_NONE)
	{
		Person.Jaywalk = Ahead[FMath::Min(int32(Draw.Fraction() * Ahead.Num()), Ahead.Num() - 1)]->Edge;
		return;
	}
	// Going somewhere: over to the sidewalk across the road, where their way comes to it round by a crossing and that saves
	// them enough. The way round: to the end of this sidewalk, on by the edges of their way to the far one, along it to where
	// they leave it -- for the next edge of their way, or their goal.
	const int32 Far = Ahead[0]->From == Place.Edge ? Ahead[0]->To : Ahead[0]->From;
	const int32 OnWay = Person.Route.Find(Far);
	if (OnWay == INDEX_NONE)
	{
		return;
	}
	double Round = ToEnd(Place, Edges[Place.Edge].Length);
	int32 Node = Place.bForward ? Edges[Place.Edge].End : Edges[Place.Edge].Start;
	for (int32 Index = 0; Index < OnWay; ++Index)
	{
		Round += Edges[Person.Route[Index]].Length;
		Node = Walks->OtherEnd(Person.Route[Index], Node);
	}
	const FDreamCityWalkEdge& Across = Edges[Far];
	const double Enters = Node == Across.Start ? 0.0 : Across.Length;
	const double Leaves = OnWay + 1 < Person.Route.Num() ? Across.Length - Enters : Person.GoalDistance;
	Round += FMath::Abs(Leaves - Enters);
	const FDreamCityJaywalk* Best = nullptr;
	double Shortest = TNumericLimits<double>::Max();
	for (const FDreamCityJaywalk* Each : Ahead)
	{
		const double Length = FMath::Abs(Each->DistanceOn(Place.Edge) - Place.Distance) + Edges[Each->Edge].Length + FMath::Abs(Leaves - Each->DistanceOn(Far));
		if (Length < Shortest)
		{
			Shortest = Length;
			Best = Each;
		}
	}
	if (Best && Round - Shortest >= JaywalkSaving)
	{
		Person.Jaywalk = Best->Edge;
	}
}

void FDreamCityCrowdSim::StartJaywalk(FDreamCityPerson& Person)
{
	using namespace DreamCityCrowdSimPrivate;
	const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Person.Jaywalk);
	if (!Jaywalk)
	{
		Person.Jaywalk = INDEX_NONE;
		return;
	}
	FDreamCityPersonPlace& Place = Person.Place;
	// The way they walk along the road, to walk on by on the other side; and where they stand, as far along their way over it
	// and to one side of it.
	FVector Along;
	Walks->PointAt(Place.Edge, Place.Distance, &Along);
	Person.Heading = FVector2D(Place.bForward ? Along : -Along).GetSafeNormal();
	const FVector Where = LocationOf(Place);
	const double Distance = Walks->NearestAlong(Jaywalk->Edge, Where);
	FVector Over;
	const FVector OnIt = Walks->PointAt(Jaywalk->Edge, Distance, &Over);
	const double Room = this->Room(Jaywalk->Edge, Kinds[Person.Kind].Radius);
	Place.bForward = Jaywalk->From == Place.Edge;
	Place.Edge = Jaywalk->Edge;
	Place.Distance = Distance;
	Place.Side = FMath::Clamp(FVector::DotProduct(Where - OnIt, RightOf(Over)), -Room, Room);
	Person.NextEdge = INDEX_NONE;
	Person.Jaywalk = INDEX_NONE;
	Person.bWaiting = false;
	Person.bCleared = false;
}

void FDreamCityCrowdSim::EndJaywalk(FDreamCityPerson& Person)
{
	const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Person.Place.Edge);
	if (!Jaywalk)
	{
		return;
	}
	FDreamCityPersonPlace& Place = Person.Place;
	const int32 Onto = Place.bForward ? Jaywalk->To : Jaywalk->From;
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Onto];
	FVector Along;
	Walks->PointAt(Onto, Jaywalk->DistanceOn(Onto), &Along);
	Place.Edge = Onto;
	Place.Distance = Jaywalk->DistanceOn(Onto);
	Place.bForward = FVector2D::DotProduct(FVector2D(Along), Person.Heading) >= 0.0;
	Place.Side = 0.0;
	Person.bWaiting = false;
	Person.bCleared = false;
	if (Person.GoalEdge == INDEX_NONE || !Route(Person, Person.GoalEdge, Person.GoalDistance))
	{
		Person.NextEdge = ChooseNext(Onto, Place.bForward ? Edge.End : Edge.Start, Person);
	}
	// Over once: on along this side.
	Person.Jaywalk = INDEX_NONE;
}

bool FDreamCityCrowdSim::Threatens(const FDreamCityVehicleSim& Traffic, const int32 Track, const double ZoneStart, const double ZoneEnd, const double Within)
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
			// One in the junction already, on its way out over the place where that way begins, is let out first, however
			// slowly it comes: kept waiting by someone always stepping on, it would keep every way through the junction that
			// crosses its own waiting too.
			if (!Along.IsLane() && Way.Onto == Track && ZoneStart <= 0.0)
			{
				return true;
			}
			// One that will stop at a red light before it gets there does not.
			if (Along.IsLane() && Along.StopAt >= 0.0 && Vehicle.Place.Distance <= Along.StopAt + 1.0 && Way.Start + Along.StopAt <= ZoneStart
				&& Vehicle.NextMovement != INDEX_NONE && Traffic.SignalOf(Vehicle.NextMovement) == EDreamCitySignal::Red)
			{
				continue;
			}
			const double Stopping = Vehicle.Speed * Reaction + FMath::Square(Vehicle.Speed) / (2.0 * Braking);
			if (ZoneStart - Front < Stopping || ZoneStart - Front < Vehicle.Speed * Within)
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
	Choice.Takes = CrossingTime(Person, Edge);
	Choice.bJaywalk = Over.Kind == EDreamCityWalkwayKind::Jaywalk;
	const FDreamCityCrossing* Crossing = Crossings ? Crossings->Find(Edge) : nullptr;
	if (!Traffic || !Crossing)
	{
		return Choice;
	}
	if (Choice.bJaywalk)
	{
		// No lights, and nothing stops for them until they are on the road: they go into a gap that leaves them the one they
		// want after they are over each lane, from the end they step off at.
		const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Edge);
		const bool bFromStart = !Jaywalk || Jaywalk->From == Person.Place.Edge;
		const double Speed = FMath::Max(Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.01) * Settings.CrossingHurry, 1.0);
		const double Gap = Person.Orders.JaywalkGap >= 0.0 ? Person.Orders.JaywalkGap : Settings.JaywalkGap;
		const double Half = Over.Width * 0.5 + Spill;
		for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
		{
			const double Along = bFromStart ? Conflict.AlongCrossing : Over.Length - Conflict.AlongCrossing;
			if (Threatens(*Traffic, Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half, (Along + Half) / Speed + Gap))
			{
				Choice.bTrafficClear = false;
				break;
			}
		}
		Choice.bClear = Choice.bTrafficClear;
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
	TArray<int32> Slots;
	Slots.Reserve(People.Num());
	People.ForEach([&Slots](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (!Person.bExternal && Person.AtSpot.Stage == EDreamCityAtSpot::None)
		{
			Slots.Add(Slot);
		}
	});
	// Each where they stand, apart; then the cells, in slot order.
	ParallelFor(Slots.Num(), [this, &Slots](const int32 Index)
	{
		FSpot& Spot = Spots[Slots[Index]];
		Spot.Location = LocationOf(People[Slots[Index]].Place, &Spot.Facing);
		Spot.Right = DreamCityCrowdSimPrivate::RightOf(Spot.Facing);
	}, Slots.Num() < 64 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None);
	for (const int32 Slot : Slots)
	{
		Cells.FindOrAdd(CellOf(Spots[Slot].Location)).Add(Slot);
	}
}

void FDreamCityCrowdSim::SetSettings(const FDreamCityCrowdSettings& InSettings)
{
	Settle();
	const bool bKeepRight = Settings.bKeepRight;
	Settings = InSettings;
	Settings.bKeepRight = bKeepRight;
}

void FDreamCityCrowdSim::WorkOutMove(FMove& Move) const
{
	using namespace DreamCityCrowdSimPrivate;
	const int32 Slot = Move.Slot;
	const FDreamCityPerson& Person = People[Slot];
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const double Mine = Settings.bKeepRight ? 1.0 : -1.0;
	const FDreamCityPersonPlace& Place = Person.Place;
	const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
	const double Way = Place.bForward ? 1.0 : -1.0;
	const double Radius = Kinds[Person.Kind].Radius;
	const double Room = this->Room(Place.Edge, Radius);
	// Across the way as they walk it: to their right is positive.
	const double Here = Place.Side * Way;
	const double Kept = Mine * Person.Keep * Room;
	const bool bOverRoad = Edge.Kind == EDreamCityWalkwayKind::Crossing || Edge.Kind == EDreamCityWalkwayKind::Jaywalk;
	// On an escalator, or in a lift, they stand, carried at its speed, where they stepped on.
	const bool bRiding = Edge.IsRidden();
	const double Ridden = Edge.Kind == EDreamCityWalkwayKind::Lift ? FDreamCityWalkGraph::LiftSpeed : FMath::Abs(Edge.Moving);
	const double Pace = bRiding ? Ridden : Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.0) * (bOverRoad ? Settings.CrossingHurry : 1.0);
	// Told to stand, or come where they were going: they stop where they are, as they can.
	double Cap = (Person.Orders.bStand || Person.bArrived) && !bRiding ? 0.0 : Pace;
	double Want = bRiding ? Here : Kept;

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
	// Coming off a way over the road onto the far sidewalk: where on it, to wait for room there.
	const FDreamCityJaywalk* Landing = Edge.Kind == EDreamCityWalkwayKind::Jaywalk && Left < JaywalkLanding ? Walks->JaywalkOf(Place.Edge) : nullptr;
	const int32 LandOn = Landing ? (Place.bForward ? Landing->To : Landing->From) : INDEX_NONE;
	const double LandAt = Landing ? Landing->DistanceOn(LandOn) : 0.0;
	bool bNoRoom = false;
	// At the kerb of a crossing they are to go over, and whether someone coming off it there is near, in their line, to be let
	// off first. On a crossing, the walk node they come off it at.
	const bool bAtKerb = Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing && Left < AskAt;
	bool bLetOff = false;
	const bool bOnCrossing = Edge.Kind == EDreamCityWalkwayKind::Crossing;
	const int32 OffAt = Place.bForward ? Edge.End : Edge.Start;
	// The walk node they are near, and how far short of it they are, below 0 past it: the one they come to, near it; else the
	// one they have just come from.
	const int32 FromAt = Place.bForward ? Edge.Start : Edge.End;
	const int32 NearNode = Left < Settings.LookAhead ? OffAt : Edge.Length - Left < Settings.LookAhead ? FromAt : INDEX_NONE;
	const double OursTo = NearNode == OffAt ? Left : Left - Edge.Length;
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
				// Someone standing at the kerb they come off their crossing at, waiting to go onto it: they come off first, by them as
				// by one coming the other way -- squeezing by where there is no room -- never waiting behind them.
				const FDreamCityWalkEdge& TheirWay = Edges[Other.Place.Edge];
				const bool bWaitingForOurs = bOnCrossing && Other.NextEdge == Place.Edge && Other.Place.Edge != Place.Edge
					&& (Other.Place.bForward ? TheirWay.End : TheirWay.Start) == OffAt && ToEnd(Other.Place, TheirWay.Length) < AskAt && Other.Speed < WaitingSpeed;
				// On the same walkway, or on the next where they are about to go onto it: along them, through the end they
				// share. Where a walkway bends sharply, round a corner drawn in a few points, two coming at each other on it
				// face across each other where they stand, as though their ways crossed.
				const bool bSameWay = Other.Place.Edge == Place.Edge;
				const bool bNextWay = !bSameWay && Round && Other.Place.Edge == Person.NextEdge;
				// Near a walk node -- the one they come to, or the one they have just come from -- someone on another walkway
				// that comes to it or goes on from it: how far short of it each is along their own, below 0 past it, as both see
				// it alike; ahead as each faces, two meeting at a corner from two sides can each see the other. Whoever is nearer
				// it, or further past, goes first, as near the one made first: one further back, going their way, is no one to wait
				// behind.
				bool bBehindUs = false;
				if (!bSameWay && NearNode != INDEX_NONE)
				{
					const int32 TheirEnd = Other.Place.bForward ? TheirWay.End : TheirWay.Start;
					const int32 TheirStart = Other.Place.bForward ? TheirWay.Start : TheirWay.End;
					if (TheirEnd == NearNode || TheirStart == NearNode)
					{
						const double TheirsLeft = ToEnd(Other.Place, TheirWay.Length);
						const double TheirsTo = TheirEnd == NearNode ? TheirsLeft : TheirsLeft - TheirWay.Length;
						bBehindUs = TheirsTo > OursTo || (TheirsTo == OursTo && Other.Number > Person.Number);
					}
				}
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
				if (bWaitingForOurs)
				{
					Along = -1.0;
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
				if (Other.Place.Edge == LandOn)
				{
					// Someone on the spot they step onto, or soon there, walking along the sidewalk.
					const double ToSpot = (LandAt - Other.Place.Distance) * (Other.Place.bForward ? 1.0 : -1.0);
					bNoRoom |= ToSpot > -(Both + Settings.Gap) && ToSpot < Both + Settings.Gap + Other.Speed * LandingLook;
				}
				if (Round && !bNextWay)
				{
					// Round the corner: past where they turn, as they will face then.
					const FVector FromTurn = Theirs.Location - Round->Location;
					const double Beyond = FVector::DotProduct(FromTurn, Round->Facing);
					const double RoundAlong = bWaitingForOurs ? -1.0 : FVector::DotProduct(Theirs.Facing, Round->Facing);
					if (Beyond > -Both && Left + Beyond <= Settings.LookAhead && !(bBehindUs && RoundAlong > 0.5))
					{
						Keep(Other, Left + Beyond, FVector::DotProduct(FromTurn, Round->Right), RoundAlong, Both);
					}
				}
				if (Ahead > Settings.LookAhead || Ahead <= -Both)
				{
					continue;
				}
				const bool bComing = Along < -0.5;
				const bool bSame = Along > 0.5;
				// Someone coming off their crossing at their kerb, near it and in their line: let off first.
				if (bAtKerb && bNextWay && bComing && ToEnd(Other.Place, Edges[Other.Place.Edge].Length) < LetOffReach && FMath::Abs(There - Here) < Both + Clearance)
				{
					bLetOff = true;
				}
				// Someone coming the other way is kept clear of until past: not drifted back towards while still beside them.
				const bool bNotPast = bComing && Ahead > -Both;
				if (bNotPast)
				{
					Coming.Emplace(There, Both);
				}
				if (!(bBehindUs && bSame))
				{
					Keep(Other, Ahead, There - Here, Along, Both);
				}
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
	// What stands in the way, still: slowed short of it while it is in their way, and round it, as round someone standing, to
	// whichever side there is room -- nearer their own -- where it is in the line they would keep, nearer than anyone.
	double NearestBlock = TNumericLimits<double>::Max();
	double BlockSide = 0.0;
	double BlockBoth = 0.0;
	for (int32 CellY = Cell.Y - 1; CellY <= Cell.Y + 1 && !BlockCells.IsEmpty(); ++CellY)
	{
		for (int32 CellX = Cell.X - 1; CellX <= Cell.X + 1; ++CellX)
		{
			const TArray<int32>* InCell = BlockCells.Find(FIntPoint(CellX, CellY));
			if (!InCell)
			{
				continue;
			}
			for (const int32 Index : *InCell)
			{
				const FDreamCityWalkBlock& Block = Blocks[Index];
				const FVector Delta = Block.Location - Spot.Location;
				const double Ahead = FVector::DotProduct(Delta, Spot.Facing);
				const double There = Here + FVector::DotProduct(Delta, Spot.Right);
				const double Both = Radius + Block.Radius;
				if (FMath::Abs(Delta.Z) > OtherLevel || Ahead > Settings.LookAhead || Ahead <= -Both)
				{
					continue;
				}
				if (Ahead > 0.0 && FMath::Abs(There - Here) < Both + Clearance)
				{
					Cap = FMath::Min(Cap, FMath::Max((Ahead - Both - Settings.Gap) / CloseUp, 0.0));
				}
				if (FMath::Abs(There - Kept) < Both + Clearance && Ahead < NearestBlock)
				{
					NearestBlock = Ahead;
					BlockSide = There;
					BlockBoth = Both;
				}
			}
		}
	}
	if (NearestBlock < NearestInLine && NearestBlock < TNumericLimits<double>::Max())
	{
		const double Own = BlockSide + Mine * (BlockBoth + PassClearance);
		const double Other = BlockSide - Mine * (BlockBoth + PassClearance);
		const bool bOwn = FMath::Abs(Own) <= Room;
		const bool bOther = FMath::Abs(Other) <= Room;
		if (bOwn || bOther)
		{
			Want = bOwn && (!bOther || FMath::Abs(Own - Kept) <= FMath::Abs(Other - Kept)) ? Own : Other;
		}
		NearestInLine = TNumericLimits<double>::Max();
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
	// A road to cross away from its crossings: over to the road's side of the sidewalk as they come to where they step off
	// it, ask there, and wait at the kerb for the gap they want -- or, waited long enough, walk on.
	bool bWaiting = false;
	bool bCleared = Person.bCleared;
	bool bDropJaywalk = false;
	if (const FDreamCityJaywalk* Jaywalk = Edge.Kind == EDreamCityWalkwayKind::Sidewalk ? Walks->JaywalkOf(Person.Jaywalk) : nullptr)
	{
		const double ToIt = (Jaywalk->DistanceOn(Place.Edge) - Place.Distance) * Way;
		if (ToIt < -1.0 || (Person.bWaiting && Person.Standing > JaywalkPatience))
		{
			bDropJaywalk = true;
		}
		else
		{
			if (ToIt < JaywalkSidestep)
			{
				// Over to the kerb, where nobody coming is in the way.
				const TArray<FVector>& Points = Edges[Jaywalk->Edge].Points;
				const FVector Off = Jaywalk->From == Place.Edge ? Points[1] - Points[0] : Points[Points.Num() - 2] - Points.Last();
				FVector Along;
				Walks->PointAt(Place.Edge, Jaywalk->DistanceOn(Place.Edge), &Along);
				const double Kerbside = (FVector::DotProduct(Off, RightOf(Along)) >= 0.0 ? 1.0 : -1.0) * Way * Room;
				bool bFree = true;
				for (const TPair<double, double>& Other : Coming)
				{
					bFree &= FMath::Abs(Other.Key - Kerbside) >= Other.Value + Clearance;
				}
				Want = bFree ? Kerbside : Want;
			}
			if (ToIt < AskAt && !bCleared)
			{
				Move.Ask = Jaywalk->Edge;
				Move.AskStop = FMath::Max(ToIt, 0.0);
			}
		}
	}
	Want = FMath::Clamp(Want, -Room, Room);
	if (bNoRoom && Person.Standing < LandingPatience)
	{
		Cap = FMath::Min(Cap, FMath::Sqrt(2.0 * Settings.Deceleration * FMath::Max(Left - LandingShort, 0.0)));
	}
	// Whoever is coming off the crossing goes first: they hold at the kerb, to their own side of them, until they are off.
	if (bLetOff)
	{
		Cap = FMath::Min(Cap, FMath::Sqrt(2.0 * Settings.Deceleration * FMath::Max(Left - Radius, 0.0)));
	}

	// A road to cross at the end of the edge: ask as they come to it, and wait at its kerb until let over.
	if (Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing
		&& !bCleared && Left < AskAt && (Person.Jaywalk == INDEX_NONE || bDropJaywalk))
	{
		Move.Ask = Person.NextEdge;
		Move.AskStop = FMath::Max(Left - Radius, 0.0);
	}

	Move.Cap = Cap;
	Move.Pace = Pace;
	Move.Here = Here;
	Move.Want = Want;
	Move.bWaiting = bWaiting;
	Move.bCleared = bCleared;
	Move.bDropJaywalk = bDropJaywalk;
}

void FDreamCityCrowdSim::BeginStep()
{
	Settle();
	Locate();
	bBegun = true;
	Begun = UE::Tasks::Launch(UE_SOURCE_LOCATION, [this] { WorkOutMoves(); });
}

void FDreamCityCrowdSim::WorkOutMoves()
{
	TArray<int32> Slots;
	Slots.Reserve(People.Num());
	People.ForEach([&Slots](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (!Person.bExternal && Person.AtSpot.Stage == EDreamCityAtSpot::None)
		{
			Slots.Add(Slot);
		}
	});
	Moves.Reset();
	Moves.SetNum(Slots.Num());
	// Each reads only where everyone was, and writes its own: the same on any number of threads.
	ParallelFor(Slots.Num(), [this, &Slots](const int32 Index)
	{
		Moves[Index].Slot = Slots[Index];
		WorkOutMove(Moves[Index]);
	}, Slots.Num() < 64 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None);
}

void FDreamCityCrowdSim::FinishMoves(const double DeltaSeconds, const FDreamCityVehicleSim* Traffic)
{
	using namespace DreamCityCrowdSimPrivate;
	for (FMove& Move : Moves)
	{
		const FDreamCityPerson& Person = People[Move.Slot];
		// A road come up to: asked now, one by one, as what answers may be the game's.
		if (Move.Ask != INDEX_NONE)
		{
			const FDreamCityCrossChoice Choice = CrossingAhead(Move.Ask, Person, Traffic);
			if (Policy->Cross(*this, Choice))
			{
				Move.bCleared = true;
			}
			else
			{
				Move.Cap = FMath::Min(Move.Cap, FMath::Sqrt(2.0 * Settings.Deceleration * Move.AskStop));
				Move.bWaiting = Move.AskStop < 1.0;
			}
		}
		const double Top = FMath::Clamp(Move.Cap, 0.0, Move.Pace);
		Move.Speed = Person.Speed < Top ? FMath::Min(Person.Speed + Settings.Acceleration * DeltaSeconds, Top)
			: FMath::Max(Person.Speed - Settings.Deceleration * DeltaSeconds, Top);
		// Slowed for whoever is ahead at once, not as they can: walkers stop in a step.
		Move.Speed = FMath::Min(Move.Speed, Top);
		Move.Side = Move.Here + FMath::Clamp(Move.Want - Move.Here, -Settings.SideSpeed * DeltaSeconds, Settings.SideSpeed * DeltaSeconds);
	}
}

void FDreamCityCrowdSim::Step(const double DeltaSeconds, const TConstArrayView<FDreamCityViewer> Viewers, const FDreamCityVehicleSim* Traffic)
{
	using namespace DreamCityCrowdSimPrivate;
	if (DeltaSeconds <= 0.0)
	{
		Settle();
		return;
	}
	bVehiclesSorted = false;
	// How fast each walks and where across the way they go, from where everyone was at the step's start: none sees another
	// half-moved. Begun ahead, as is; else now.
	if (bBegun)
	{
		Begun.Wait();
		bBegun = false;
	}
	else
	{
		Locate();
		WorkOutMoves();
	}
	FinishMoves(DeltaSeconds, Traffic);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();

	for (const FMove& Move : Moves)
	{
		FDreamCityPerson& Person = People[Move.Slot];
		FDreamCityPersonPlace& Place = Person.Place;
		const double Way = Place.bForward ? 1.0 : -1.0;
		Person.Previous = Place;
		Person.Speed = Move.Speed;
		Person.bWaiting = Move.bWaiting;
		Person.bCleared = Move.bCleared;
		if (Move.bDropJaywalk)
		{
			Person.Jaywalk = INDEX_NONE;
			Person.bCleared = false;
		}
		Person.Standing = Person.Speed < StandingSpeed ? Person.Standing + DeltaSeconds : 0.0;
		Place.Side = Move.Side * Way;
		double Travel = Person.Speed * DeltaSeconds;
		// Carried on an escalator, they take no steps.
		Person.Walked += IsRiding(Person) ? 0.0 : Travel;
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
			// Where they step off the sidewalk to cross away from its crossings: over, once let; else they stop there.
			if (const FDreamCityJaywalk* Jaywalk = Edge.Kind == EDreamCityWalkwayKind::Sidewalk ? Walks->JaywalkOf(Person.Jaywalk) : nullptr)
			{
				const double ToIt = (Jaywalk->DistanceOn(Place.Edge) - Place.Distance) * (Place.bForward ? 1.0 : -1.0);
				if (ToIt >= -1.0 && Travel >= ToIt)
				{
					Place.Distance = Jaywalk->DistanceOn(Place.Edge);
					if (!Person.bCleared)
					{
						break;
					}
					Travel -= FMath::Max(ToIt, 0.0);
					StartJaywalk(Person);
					continue;
				}
			}
			const double Left = ToEnd(Place, Edge.Length);
			if (Travel <= Left)
			{
				Place.Distance += Travel * (Place.bForward ? 1.0 : -1.0);
				break;
			}
			Travel -= Left;
			if (Edge.Kind == EDreamCityWalkwayKind::Jaywalk)
			{
				EndJaywalk(Person);
				continue;
			}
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
	StepAtSpots(DeltaSeconds);
	Time += DeltaSeconds;

	Despawn(Viewers);
	// Dealt again: many a step where none sees, until the walkways are full -- or have taken all they will for a while.
	if (RedealSteps >= 0)
	{
		const int32 Before = People.Num();
		Spawn(Viewers, DreamCityCrowdSimPrivate::RedealSpawnsPerStep, false);
		++RedealSteps;
		if (People.Num() >= Target || (People.Num() == Before && RedealSteps > DreamCityCrowdSimPrivate::RedealPatience))
		{
			RedealSteps = -1;
		}
	}
	else
	{
		Spawn(Viewers, Settings.SpawnsPerStep, false);
	}
}

void FDreamCityCrowdSim::Redeal(const TConstArrayView<FDreamCityViewer> Viewers, const bool bEvenSeen)
{
	// The step begun ahead is for those who were there: settled, it is worked out again for those who are.
	Settle();
	TArray<FDreamCityAgentHandle> Gone;
	People.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (Person.bExternal || Person.bKept)
		{
			return;
		}
		if (bEvenSeen || !DreamCity::Agents::IsSeen(LocationOf(Person.Place), Kinds[Person.Kind].Radius, Viewers, Settings.ViewDistance))
		{
			Gone.Add(People.HandleOf(Slot));
		}
	});
	for (const FDreamCityAgentHandle& Handle : Gone)
	{
		People.Remove(Handle);
	}
	if (bEvenSeen)
	{
		RedealSteps = -1;
		Populate(Viewers);
	}
	else
	{
		RedealSteps = 0;
	}
}

void FDreamCityCrowdSim::StepAtSpots(const double DeltaSeconds)
{
	People.ForEach([this, DeltaSeconds](const int32 Slot, const FDreamCityPerson& Each)
	{
		FDreamCityPerson& Person = People[Slot];
		FDreamCityPersonAtSpot& At = Person.AtSpot;
		if (At.Stage == EDreamCityAtSpot::None || Person.bExternal)
		{
			return;
		}
		At.Was = AtSpotTransform(Person);
		Person.Previous = Person.Place;
		At.Time += DeltaSeconds;
		const FVector Off = LocationOf(Person.Place);
		const double Walk = FVector::Dist2D(Off, At.Way) / FMath::Max(Person.Pace, 10.0);
		const bool bWalking = At.Stage == EDreamCityAtSpot::Going || At.Stage == EDreamCityAtSpot::Leaving;
		Person.Speed = bWalking ? Person.Pace : 0.0;
		Person.Walked += bWalking ? Person.Pace * DeltaSeconds : 0.0;
		// Stood still only from when they are there.
		Person.Standing = At.Stage == EDreamCityAtSpot::There ? Person.Standing + DeltaSeconds : 0.0;
		switch (At.Stage)
		{
		case EDreamCityAtSpot::Going:
			if (At.Time >= Walk)
			{
				At.Stage = EDreamCityAtSpot::Settling;
				At.Time = 0.0;
			}
			break;
		case EDreamCityAtSpot::Settling:
			if (At.Time >= SettleTime)
			{
				At.Stage = EDreamCityAtSpot::There;
				At.Time = 0.0;
			}
			break;
		case EDreamCityAtSpot::Rising:
			if (At.Time >= SettleTime)
			{
				At.Stage = EDreamCityAtSpot::Leaving;
				At.Time = 0.0;
			}
			break;
		case EDreamCityAtSpot::Leaving:
			if (At.Time >= Walk)
			{
				// Back on the walkway where they left it, walking on as they are told.
				At = FDreamCityPersonAtSpot();
				Person.Speed = 0.0;
			}
			break;
		default:
			break;
		}
	});
}

bool FDreamCityCrowdSim::SitDown(const FDreamCityAgentHandle& Person, const FTransform& Point, const FVector& Way, const uint8 Pose, const bool bThere)
{
	Settle();
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found || Found->bExternal)
	{
		return false;
	}
	FDreamCityPersonAtSpot& At = Found->AtSpot;
	At.Was = At.Stage == EDreamCityAtSpot::None ? TransformOf(Person.Index, 1.0) : AtSpotTransform(*Found);
	At.Point = Point;
	At.Way = Way;
	At.Pose = Pose;
	At.Time = 0.0;
	At.Stage = bThere ? EDreamCityAtSpot::There : EDreamCityAtSpot::Going;
	if (bThere)
	{
		At.Was = Point;
	}
	Found->Speed = 0.0;
	Found->Standing = 0.0;
	return true;
}

bool FDreamCityCrowdSim::GetUp(const FDreamCityAgentHandle& Person, const bool bAtOnce)
{
	Settle();
	FDreamCityPerson* Found = People.Find(Person);
	if (!Found || Found->AtSpot.Stage == EDreamCityAtSpot::None)
	{
		return false;
	}
	FDreamCityPersonAtSpot& At = Found->AtSpot;
	if (bAtOnce && (At.Stage == EDreamCityAtSpot::Settling || At.Stage == EDreamCityAtSpot::There || At.Stage == EDreamCityAtSpot::Rising))
	{
		// Standing where they stepped onto it, drawn so from this step on, not got up from it.
		At.Stage = EDreamCityAtSpot::Leaving;
		At.Time = 0.0;
		At.Was = AtSpotTransform(*Found);
		Found->Previous = Found->Place;
		Found->Standing = 0.0;
		return true;
	}
	switch (At.Stage)
	{
	case EDreamCityAtSpot::Going:
	{
		// Turned back on their way to it: as far back as they had come.
		const double Walk = FVector::Dist2D(LocationOf(Found->Place), At.Way) / FMath::Max(Found->Pace, 10.0);
		At.Stage = EDreamCityAtSpot::Leaving;
		At.Time = FMath::Max(Walk - At.Time, 0.0);
		break;
	}
	case EDreamCityAtSpot::Settling:
		At.Stage = EDreamCityAtSpot::Rising;
		At.Time = FMath::Max(SettleTime - At.Time, 0.0);
		break;
	case EDreamCityAtSpot::There:
		At.Stage = EDreamCityAtSpot::Rising;
		At.Time = 0.0;
		break;
	default:
		break;
	}
	Found->Standing = 0.0;
	return true;
}

FTransform FDreamCityCrowdSim::AtSpotTransform(const FDreamCityPerson& Person) const
{
	const FDreamCityPersonAtSpot& At = Person.AtSpot;
	const FVector Off = LocationOf(Person.Place);
	const FVector Way(At.Way.X, At.Way.Y, At.Way.Z);
	const auto Facing = [](const FVector& From, const FVector& To, const FQuat& Else)
	{
		const FVector Ahead = (To - From).GetSafeNormal2D();
		return Ahead.IsNearlyZero() ? Else : FRotationMatrix::MakeFromX(Ahead).ToQuat();
	};
	const double Walk = FMath::Max(FVector::Dist2D(Off, Way) / FMath::Max(Person.Pace, 10.0), UE_DOUBLE_SMALL_NUMBER);
	// Facing what they sit on, lean on or lie on as they come to it; as the point faces once on it.
	const FQuat Towards = Facing(Way, At.Point.GetLocation(), At.Point.GetRotation());
	switch (At.Stage)
	{
	case EDreamCityAtSpot::Going:
	{
		const double Share = FMath::Clamp(At.Time / Walk, 0.0, 1.0);
		return FTransform(Facing(Off, Way, Towards), FMath::Lerp(Off, Way, Share));
	}
	case EDreamCityAtSpot::Settling:
	case EDreamCityAtSpot::Rising:
	{
		const double Into = FMath::Clamp(At.Time / SettleTime, 0.0, 1.0);
		const double Share = At.Stage == EDreamCityAtSpot::Settling ? Into : 1.0 - Into;
		return FTransform(FQuat::Slerp(Towards, At.Point.GetRotation(), Share), FMath::Lerp(Way, At.Point.GetLocation(), Share));
	}
	case EDreamCityAtSpot::There:
		return FTransform(At.Point.GetRotation(), At.Point.GetLocation());
	case EDreamCityAtSpot::Leaving:
	{
		const double Share = FMath::Clamp(At.Time / Walk, 0.0, 1.0);
		return FTransform(Facing(Way, Off, Towards), FMath::Lerp(Way, Off, Share));
	}
	default:
		return FTransform(FQuat::Identity, Off);
	}
}

void FDreamCityCrowdSim::Populate(const TConstArrayView<FDreamCityViewer> Viewers)
{
	Settle();
	Spawn(Viewers, Settings.MaxPeople, true);
}

int32 FDreamCityCrowdSim::ClearedOnto(const FDreamCityPerson& Person) const
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	if (!Person.bCleared)
	{
		return INDEX_NONE;
	}
	if (Person.Jaywalk != INDEX_NONE)
	{
		return Person.Jaywalk;
	}
	return Edges.IsValidIndex(Person.NextEdge) && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing ? Person.NextEdge : INDEX_NONE;
}

double FDreamCityCrowdSim::CrossingTime(const FDreamCityPerson& Person, const int32 Edge) const
{
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	return Edges.IsValidIndex(Edge) ? Edges[Edge].Length / FMath::Max(Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.01) * Settings.CrossingHurry, 1.0) : 0.0;
}

void FDreamCityCrowdSim::GatherObstacles(TArray<FDreamCityObstacle>& Out) const
{
	using namespace DreamCityCrowdSimPrivate;
	if (!Crossings)
	{
		return;
	}
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	// What is taken of each: all of a crossing; of a way over the road away from its crossings, what those on it have still to
	// cross, from where they are on.
	TMap<int32, TPair<double, double>> Taken;
	const auto Take = [&Taken](const int32 Edge, const double From, const double To)
	{
		TPair<double, double>& Span = Taken.FindOrAdd(Edge, { From, To });
		Span.Key = FMath::Min(Span.Key, From);
		Span.Value = FMath::Max(Span.Value, To);
	};
	constexpr double All = TNumericLimits<double>::Max();
	People.ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		if (Person.bExternal)
		{
			return;
		}
		const FDreamCityWalkEdge& Edge = Edges[Person.Place.Edge];
		if (Edge.Kind == EDreamCityWalkwayKind::Crossing)
		{
			Take(Person.Place.Edge, -All, All);
		}
		else if (Edge.Kind == EDreamCityWalkwayKind::Jaywalk)
		{
			const double Behind = Edge.Width * 0.5 + Spill;
			Take(Person.Place.Edge, Person.Place.bForward ? Person.Place.Distance - Behind : -All, Person.Place.bForward ? All : Person.Place.Distance + Behind);
		}
		else if (const int32 Onto = ClearedOnto(Person); Onto != INDEX_NONE)
		{
			Take(Onto, -All, All);
		}
	});
	Taken.KeySort(TLess<int32>());
	for (const TPair<int32, TPair<double, double>>& Each : Taken)
	{
		const FDreamCityCrossing* Crossing = Crossings->Find(Each.Key);
		if (!Crossing)
		{
			continue;
		}
		const double Half = Edges[Each.Key].Width * 0.5 + Spill;
		for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
		{
			if (Conflict.AlongCrossing < Each.Value.Key || Conflict.AlongCrossing > Each.Value.Value)
			{
				continue;
			}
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
	if (Person.AtSpot.Stage != EDreamCityAtSpot::None)
	{
		const FTransform Now = AtSpotTransform(Person);
		if (Alpha >= 1.0)
		{
			return Now;
		}
		FTransform Between;
		Between.Blend(Person.AtSpot.Was, Now, float(FMath::Clamp(Alpha, 0.0, 1.0)));
		return Between;
	}
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const auto Stand = [this](const FDreamCityPersonPlace& Place)
	{
		FVector Facing;
		const FVector Where = LocationOf(Place, &Facing);
		return FTransform(FRotationMatrix::MakeFromX(Facing).ToQuat(), Where);
	};
	FTransform Now = Stand(Person.Place);
	if (const FDreamCityJaywalk* Jaywalk = Person.bWaiting ? Walks->JaywalkOf(Person.Jaywalk) : nullptr)
	{
		// Waiting at the kerb to cross away from its crossings, they face the road.
		const TArray<FVector>& Points = Edges[Jaywalk->Edge].Points;
		const FVector Towards = Jaywalk->From == Person.Place.Edge ? Points[1] - Points[0] : Points[Points.Num() - 2] - Points.Last();
		Now.SetRotation(FRotationMatrix::MakeFromX(Towards.GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector)).ToQuat());
	}
	else if (Person.bWaiting && Edges.IsValidIndex(Person.NextEdge) && Edges[Person.NextEdge].Points.Num() >= 2)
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
		Hash = HashCombine(Hash, GetTypeHash(Person.Jaywalk));
		Hash = HashCombine(Hash, GetTypeHash(Person.Kind));
		Hash = HashCombine(Hash, GetTypeHash(static_cast<uint8>(Person.AtSpot.Stage)));
		Hash = HashCombine(Hash, GetTypeHash(Person.AtSpot.Pose));
	});
	return Hash;
}

uint32 FDreamCityCrowdSim::Signature() const
{
	uint32 Hash = HashCombine(GetTypeHash(Walks->GetEdges().Num()), GetTypeHash(Walks->GetNodes().Num()));
	Hash = HashCombine(Hash, GetTypeHash(Kinds.Num()));
	for (const FDreamCityWalkEdge& Edge : Walks->GetEdges())
	{
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt64(Edge.Length)));
	}
	return Hash;
}

namespace DreamCityCrowdSimPrivate
{
	/** What a save of the crowd is: as people are written changes, so does this. */
	constexpr int32 SavedVersion = 2;

	void SerializePlace(FArchive& Ar, FDreamCityPersonPlace& Place)
	{
		Ar << Place.Edge << Place.Distance << Place.bForward << Place.Side;
	}

	void SerializePerson(FArchive& Ar, FDreamCityPerson& Person)
	{
		Ar << Person.Kind;
		SerializePlace(Ar, Person.Place);
		SerializePlace(Ar, Person.Previous);
		Ar << Person.Speed << Person.Pace << Person.Keep << Person.NextEdge << Person.bWaiting << Person.bCleared << Person.Jaywalk << Person.Heading;
		Ar << Person.Standing << Person.Walked << Person.Number << Person.bExternal;
		FDreamCityPersonOrders& Orders = Person.Orders;
		Ar << Orders.PaceFactor << Orders.bStand << Orders.TurnBack << Orders.JaywalkShare << Orders.JaywalkGap << Orders.JaywalkMaxLanes;
		Ar << Person.TurnedBack << Person.GoalEdge << Person.GoalDistance << Person.Route << Person.bArrived << Person.bKept;
		FDreamCityPersonAtSpot& At = Person.AtSpot;
		uint8 Stage = static_cast<uint8>(At.Stage);
		Ar << Stage << At.Point << At.Way << At.Pose << At.Time;
		At.Stage = static_cast<EDreamCityAtSpot>(FMath::Min<uint8>(Stage, static_cast<uint8>(EDreamCityAtSpot::Leaving)));
		if (Ar.IsLoading())
		{
			At.Was = At.Point;
		}
	}
}

bool FDreamCityCrowdSim::Serialize(FArchive& Ar)
{
	using namespace DreamCityCrowdSimPrivate;
	Settle();
	int32 Version = SavedVersion;
	uint32 Written = Signature();
	Ar << Version << Written;
	if (Ar.IsLoading() && (Ar.IsError() || Version != SavedVersion || Written != Signature()))
	{
		return false;
	}
	// Loading, all of it read aside first: none of it taken where any is amiss.
	TDreamCityAgentPool<FDreamCityPerson> ReadPeople;
	uint32 ReadMade = Made;
	double ReadTime = Time;
	uint32 State = Random.GetState();
	TArray<int32> ReadCandidates;
	TArray<double> ReadLengths;
	TArray<FVector> ReadGatheredAt;
	int32 ReadTarget = Target;
	const bool bLoading = Ar.IsLoading();
	TDreamCityAgentPool<FDreamCityPerson>& Pool = bLoading ? ReadPeople : People;
	const int32 Edges = Walks->GetEdges().Num();
	const auto IsEdge = [Edges](const int32 Edge, const bool bNone)
	{
		return (bNone && Edge == INDEX_NONE) || (Edge >= 0 && Edge < Edges);
	};
	Pool.Serialize(Ar, [&](FArchive& Each, FDreamCityPerson& Person)
	{
		SerializePerson(Each, Person);
		bool bSound = Person.Kind >= 0 && Person.Kind < Kinds.Num() && IsEdge(Person.Place.Edge, false) && IsEdge(Person.Previous.Edge, true)
			&& IsEdge(Person.NextEdge, true) && IsEdge(Person.Jaywalk, true) && IsEdge(Person.GoalEdge, true);
		for (const int32 Edge : Person.Route)
		{
			bSound &= IsEdge(Edge, false);
		}
		if (!bSound)
		{
			Each.SetError();
		}
	});
	Ar << (bLoading ? ReadMade : Made) << (bLoading ? ReadTime : Time) << State;
	Ar << (bLoading ? ReadCandidates : Candidates) << (bLoading ? ReadLengths : CandidateLengths) << (bLoading ? ReadGatheredAt : GatheredAt) << (bLoading ? ReadTarget : Target);
	if (!bLoading)
	{
		return !Ar.IsError();
	}
	bool bSound = !Ar.IsError() && ReadCandidates.Num() == ReadLengths.Num();
	for (const int32 Edge : ReadCandidates)
	{
		bSound &= IsEdge(Edge, false);
	}
	if (!bSound)
	{
		return false;
	}
	People = MoveTemp(ReadPeople);
	Made = ReadMade;
	Time = ReadTime;
	Random.SetState(State);
	Candidates = MoveTemp(ReadCandidates);
	CandidateLengths = MoveTemp(ReadLengths);
	GatheredAt = MoveTemp(ReadGatheredAt);
	Target = ReadTarget;
	Moves.Reset();
	VehiclesOn.Reset();
	bVehiclesSorted = false;
	return true;
}
