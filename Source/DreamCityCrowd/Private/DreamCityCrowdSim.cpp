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

	/** Stepping back out of the way of someone who goes before them, how fast, as a share of their pace. */
	constexpr double BackShare = 0.3;

	/** Waiting at a kerb to cross, they stand this much further back from it than the room they take, cm: room for whoever
	 *  comes off the crossing there to step off it past them. */
	constexpr double KerbBack = 50.0;

	/** Someone ranked below another, in their way within this beyond the gap they keep, makes way for them, cm. */
	constexpr double MakeWayReach = 100.0;

	/** Let over the road but standing off it, at its kerb, longer than this: let over no more, and asked again, s. */
	constexpr double ClearedPatience = 2.0;

	/** Someone or something ahead of a person or beside them, in their way to go by: At across their way, to their right, the
	 *  room both take, and how far Ahead along it, cm. */
	struct FLane
	{
		double At = 0.0;
		double Both = 0.0;
		double Ahead = 0.0;
		/** Someone coming at them, and whether they go before them (RankOf). */
		bool bComing = false;
		bool bBefore = false;
	};

	/** How much nearer than the room both take a move may bring two, cm: for rounding, no more. */
	constexpr double FitSlack = 0.5;

	/** Coming onto another walkway beside someone: the sides across it tried, either side of the one they would come onto it
	 *  at, this far apart, cm, and this many each way. */
	constexpr double LandingStep = 15.0;
	constexpr int32 LandingTries = 8;

	/** Who goes before whom where their ways meet, highest last: standing -- waiting at a kerb, told to, or come where they
	 *  were going; walking; let over the road and stepping onto it; just off it and leaving its kerb, before anyone onto it
	 *  there; over the road; and riding, whom nobody stops. (Running from something, were people told to, would go above
	 *  walking and below those at the road.) */
	enum class EGoes : uint8
	{
		Standing,
		Walking,
		SteppingOn,
		LeavingKerb,
		OverTheRoad,
		Riding,
	};

	/** How near the end of their edge someone asks whether they may cross the road next, cm. */
	constexpr double AskAt = 300.0;

	/** How near the kerb someone coming off a crossing is, in the line of one waiting there to go on, for the one waiting to
	 *  hold at the kerb and let them off first, cm. */
	constexpr double LetOffReach = 300.0;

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
	// The walk nodes a crossing begins or ends at: kerbs.
	Kerbs.Init(false, Walks->GetNodes().Num());
	for (const FDreamCityWalkEdge& Edge : Walks->GetEdges())
	{
		if (Edge.Kind == EDreamCityWalkwayKind::Crossing && Kerbs.IsValidIndex(Edge.Start) && Kerbs.IsValidIndex(Edge.End))
		{
			Kerbs[Edge.Start] = true;
			Kerbs[Edge.End] = true;
		}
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

uint64 FDreamCityCrowdSim::RankOf(const FDreamCityPerson& Person) const
{
	using namespace DreamCityCrowdSimPrivate;
	const FDreamCityPersonPlace& Place = Person.Place;
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Place.Edge];
	const int32 From = Place.bForward ? Edge.Start : Edge.End;
	EGoes Goes = EGoes::Walking;
	if (Edge.IsRidden())
	{
		Goes = EGoes::Riding;
	}
	else if (Edge.Kind == EDreamCityWalkwayKind::Crossing || Edge.Kind == EDreamCityWalkwayKind::Jaywalk)
	{
		Goes = EGoes::OverTheRoad;
	}
	else if (!Person.bWaiting && Kerbs.IsValidIndex(From) && Kerbs[From] && Edge.Length - ToEnd(Place, Edge.Length) < LetOffReach)
	{
		Goes = EGoes::LeavingKerb;
	}
	else if (ClearedOnto(Person) != INDEX_NONE)
	{
		Goes = EGoes::SteppingOn;
	}
	else if (Person.bWaiting || Person.Orders.bStand || Person.bArrived)
	{
		Goes = EGoes::Standing;
	}
	// Within each, whoever was made first: never two the same.
	return (uint64(Goes) << 32) | uint64(MAX_uint32 - Person.Number);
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
		// Not up an escalator the wrong way, nor onto a way shut.
		if (Other == Edge || Edges[Other].Length <= 0.0 || Edges[Other].Start == Edges[Other].End || !Edges[Other].LeavesFrom(Node)
			|| FDreamCityWalkGraph::IsShut(&Shut, Other))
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

void FDreamCityCrowdSim::SetPassers(TArray<FDreamCityPasser> InPassers)
{
	Settle();
	Passers = MoveTemp(InPassers);
}

void FDreamCityCrowdSim::SetNoneCome(TBitArray<> InNoneCome)
{
	Settle();
	NoneCome = MoveTemp(InNoneCome);
	// Looked for where they come again, at once.
	GatheredAt.Reset();
}

void FDreamCityCrowdSim::SetActiveAreas(TArray<FDreamCityActiveArea> InAreas)
{
	if (DreamCity::Agents::SameAreas(InAreas, Areas))
	{
		return;
	}
	Settle();
	Areas = MoveTemp(InAreas);
	if (Areas.IsEmpty())
	{
		People.ForEach([](const int32, FDreamCityPerson& Person) { Person.Every = 1; });
	}
}

void FDreamCityCrowdSim::SetSyncedPace(const double Pace)
{
	Settle();
	SyncedPace = FMath::Max(Pace, 0.0);
}

void FDreamCityCrowdSim::SetJaywalkShare(const double Share)
{
	Settle();
	Settings.JaywalkShare = Share;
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
	// Nowhere on a way shut; off one they are on only away from where it is shut.
	const TOptional<bool> Off = WayOffShut(Person);
	if (FDreamCityWalkGraph::IsShut(&Shut, Edge))
	{
		return false;
	}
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
			if (Off && *Off != bLeaveAtEnd)
			{
				continue;
			}
			const int32 Leave = bLeaveAtEnd ? From.End : From.Start;
			const double ToLeave = bLeaveAtEnd ? From.Length - Place.Distance : Place.Distance;
			for (const bool bArriveAtStart : { true, false })
			{
				const int32 Arrive = bArriveAtStart ? To.Start : To.End;
				double Length = ToLeave + (bArriveAtStart ? Goal : To.Length - Goal);
				TArray<int32> Way;
				if (Leave != Arrive)
				{
					Way = Walks->FindRoute(Leave, Arrive, &Shut);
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

FDreamCityPersonPlace FDreamCityCrowdSim::EnterPlace(const int32 Kind, const FDreamCityPersonPlace& From, const int32 Edge, const int32 Node, const double Over,
	const TOptional<double> LandSide) const
{
	const FDreamCityWalkEdge& Onto = Walks->GetEdges()[Edge];
	// The same side of the way as they were on, or as they are told, as far over as there is room.
	const double Own = LandSide ? *LandSide : From.bForward ? From.Side : -From.Side;
	const bool bFromStart = Onto.Start == Node;
	const double Room = this->Room(Edge, Kinds[Kind].Radius);
	FDreamCityPersonPlace Place;
	Place.Edge = Edge;
	Place.bForward = bFromStart;
	Place.Distance = bFromStart ? FMath::Min(Over, Onto.Length) : FMath::Max(Onto.Length - Over, 0.0);
	Place.Side = FMath::Clamp(bFromStart ? Own : -Own, -Room, Room);
	return Place;
}

void FDreamCityCrowdSim::Enter(FDreamCityPerson& Person, const int32 Edge, const int32 Node, const double Over, const TOptional<double> LandSide)
{
	Person.Place = EnterPlace(Person.Kind, Person.Place, Edge, Node, Over, LandSide);
	if (!Person.Route.IsEmpty() && Person.Route[0] == Edge)
	{
		Person.Route.RemoveAt(0, EAllowShrinking::No);
	}
	// Onto a way shut -- back the way they came, at the end of a way with no other -- never on past where it is shut.
	if (const TOptional<bool> Off = WayOffShut(Person); Off && *Off != Person.Place.bForward)
	{
		Person.Place.bForward = *Off;
	}
	const FDreamCityWalkEdge& Onto = Walks->GetEdges()[Edge];
	Person.NextEdge = ChooseNext(Edge, Person.Place.bForward ? Onto.End : Onto.Start, Person);
	Person.bWaiting = false;
	Person.bCleared = false;
	PlanJaywalk(Person);
}

TOptional<bool> FDreamCityCrowdSim::WayOffShut(const FDreamCityPerson& Person) const
{
	const FDreamCityPersonPlace& Place = Person.Place;
	if (!FDreamCityWalkGraph::IsShut(&Shut, Place.Edge))
	{
		return {};
	}
	// Away from where it is shut; of one shut all along, by its nearer end.
	const double* At = ShutAt.Find(Place.Edge);
	return Place.Distance > (At ? *At : Walks->GetEdges()[Place.Edge].Length * 0.5);
}

namespace DreamCityCrowdSimPrivate
{
	/** A viewer stands where the walkway nearest them within this is, cm. */
	constexpr double ViewerReach = 5000.0;

	/** Spans along an edge: sorted, those that meet made one. */
	void Merge(FDreamCityCrowdSim::FSpans& Spans)
	{
		Spans.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
		int32 Kept = 0;
		for (int32 Index = 0; Index < Spans.Num(); ++Index)
		{
			if (Spans[Index].Y < Spans[Index].X)
			{
				continue;
			}
			if (Kept > 0 && Spans[Index].X <= Spans[Kept - 1].Y)
			{
				Spans[Kept - 1].Y = FMath::Max(Spans[Kept - 1].Y, Spans[Index].Y);
				continue;
			}
			Spans[Kept++] = Spans[Index];
		}
		Spans.SetNum(Kept, EAllowShrinking::No);
	}
}

int32 FDreamCityCrowdSim::PlaceKey(const int32 Edge, const double Distance, const bool bOpen) const
{
	const FDreamCityWalkEdge& Of = Walks->GetEdges()[Edge];
	if (Of.Kind == EDreamCityWalkwayKind::Jaywalk)
	{
		const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Edge);
		return Jaywalk && !(bOpen && FDreamCityWalkGraph::IsShut(&Shut, Edge)) ? Walks->GetNodes().Num() + static_cast<int32>(Jaywalk - Walks->GetJaywalks().GetData()) : INDEX_NONE;
	}
	if (!bOpen || !FDreamCityWalkGraph::IsShut(&Shut, Edge))
	{
		return Of.Start;
	}
	const double* At = ShutAt.Find(Edge);
	return !At ? INDEX_NONE : Distance < *At ? Of.Start : Of.End;
}

void FDreamCityCrowdSim::WorkOutPieces(const bool bOpen, TArray<int32>& Out) const
{
	// The walk nodes, joined by the edges between them -- an edge shut where it is shut, not -- and after them the ways over
	// the roads, each joined to where it leaves and reaches its sidewalks.
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const int32 Nodes = Walks->GetNodes().Num();
	const int32 Num = Nodes + Walks->GetJaywalks().Num();
	TArray<int32> Parent;
	Parent.SetNumUninitialized(Num);
	for (int32 Key = 0; Key < Num; ++Key)
	{
		Parent[Key] = Key;
	}
	const auto Find = [&Parent](int32 Key)
	{
		while (Parent[Key] != Key)
		{
			Parent[Key] = Parent[Parent[Key]];
			Key = Parent[Key];
		}
		return Key;
	};
	const auto Join = [&Parent, &Find](const int32 A, const int32 B)
	{
		if (A != INDEX_NONE && B != INDEX_NONE)
		{
			const int32 RootA = Find(A);
			const int32 RootB = Find(B);
			Parent[FMath::Max(RootA, RootB)] = FMath::Min(RootA, RootB);
		}
	};
	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		if (Edges[Edge].Kind != EDreamCityWalkwayKind::Jaywalk && !(bOpen && FDreamCityWalkGraph::IsShut(&Shut, Edge)))
		{
			Join(Edges[Edge].Start, Edges[Edge].End);
		}
	}
	for (int32 Index = 0; Index < Walks->GetJaywalks().Num(); ++Index)
	{
		const FDreamCityJaywalk& Jaywalk = Walks->GetJaywalks()[Index];
		if (!Edges.IsValidIndex(Jaywalk.Edge) || (bOpen && FDreamCityWalkGraph::IsShut(&Shut, Jaywalk.Edge)))
		{
			continue;
		}
		if (Edges.IsValidIndex(Jaywalk.From))
		{
			Join(Nodes + Index, PlaceKey(Jaywalk.From, Jaywalk.FromDistance, bOpen));
		}
		if (Edges.IsValidIndex(Jaywalk.To))
		{
			Join(Nodes + Index, PlaceKey(Jaywalk.To, Jaywalk.ToDistance, bOpen));
		}
	}
	Out.SetNumUninitialized(Num);
	for (int32 Key = 0; Key < Num; ++Key)
	{
		Out[Key] = Find(Key);
	}
}

void FDreamCityCrowdSim::WorkOutReach()
{
	using namespace DreamCityCrowdSimPrivate;
	OpenPieces.Reset();
	PastShut.Reset();
	ViewerWhole.Reset();
	ViewerOpen.Reset();
	if (Shut.Find(true) == INDEX_NONE)
	{
		return;
	}
	if (WholePieces.IsEmpty())
	{
		WorkOutPieces(false, WholePieces);
	}
	WorkOutPieces(true, OpenPieces);
	const double Past = Settings.SeenPastBlockade;
	if (Past <= 0.0)
	{
		return;
	}
	// Out both ways from where each edge shut is shut -- of one shut all along, from its ends -- along the walkways open, as far
	// as Past: never on past where another is.
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	TMap<int32, double> NodeDistance;
	TArray<TPair<double, int32>> Heap;
	const auto Nearer = [](const TPair<double, int32>& A, const TPair<double, int32>& B)
	{
		return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value);
	};
	const auto Reach = [&](const int32 Node, const double Distance)
	{
		if (Node == INDEX_NONE || Distance >= Past)
		{
			return;
		}
		if (const double* Was = NodeDistance.Find(Node); Was && *Was <= Distance)
		{
			return;
		}
		NodeDistance.Add(Node, Distance);
		Heap.HeapPush(TPair<double, int32>(Distance, Node), Nearer);
	};
	for (TConstSetBitIterator<> It(Shut); It; ++It)
	{
		const int32 Each = It.GetIndex();
		const FDreamCityWalkEdge& Edge = Edges[Each];
		if (const double* At = ShutAt.Find(Each))
		{
			PastShut.FindOrAdd(Each).Add(FVector2D(FMath::Max(*At - Past, 0.0), FMath::Min(*At + Past, Edge.Length)));
			Reach(Edge.Start, *At);
			Reach(Edge.End, Edge.Length - *At);
		}
		else
		{
			Reach(Edge.Start, 0.0);
			Reach(Edge.End, 0.0);
		}
	}
	while (!Heap.IsEmpty())
	{
		TPair<double, int32> Top;
		Heap.HeapPop(Top, Nearer);
		if (NodeDistance.FindChecked(Top.Value) < Top.Key)
		{
			continue;
		}
		const double Left = Past - Top.Key;
		for (const int32 Each : Walks->EdgesAt(Top.Value))
		{
			const double* At = ShutAt.Find(Each);
			if (FDreamCityWalkGraph::IsShut(&Shut, Each) && !At)
			{
				continue;
			}
			// Along it as far as is left, never past where it is shut; on to its other end where it is all open.
			const FDreamCityWalkEdge& Edge = Edges[Each];
			FSpans& Spans = PastShut.FindOrAdd(Each);
			if (Edge.Start == Top.Value)
			{
				Spans.Add(FVector2D(0.0, FMath::Min(Left, At ? *At : Edge.Length)));
				if (!At)
				{
					Reach(Edge.End, Top.Key + Edge.Length);
				}
			}
			if (Edge.End == Top.Value)
			{
				Spans.Add(FVector2D(FMath::Max(Edge.Length - Left, At ? *At : 0.0), Edge.Length));
				if (!At)
				{
					Reach(Edge.Start, Top.Key + Edge.Length);
				}
			}
		}
	}
	for (TPair<int32, FSpans>& Each : PastShut)
	{
		Merge(Each.Value);
	}
}

void FDreamCityCrowdSim::SpansOf(const int32 Edge, FSpans& Out) const
{
	using namespace DreamCityCrowdSimPrivate;
	Out.Reset();
	const double Length = Walks->GetEdges()[Edge].Length;
	const double* At = ShutAt.Find(Edge);
	// Nothing shut, no viewer near a walkway, an edge shut all along: all of it.
	if (ViewerOpen.IsEmpty() || (FDreamCityWalkGraph::IsShut(&Shut, Edge) && !At))
	{
		Out.Add(FVector2D(0.0, Length));
		return;
	}
	// Each side of it -- of one shut partway, each side of where it is -- of no piece of the viewers' however the ways are shut,
	// or of one they can walk to; and what is in sight past what is shut.
	const auto Side = [&](const double From, const double To, const double Distance)
	{
		const int32 Key = PlaceKey(Edge, Distance, true);
		const int32 Whole = PlaceKey(Edge, Distance, false);
		if (Key != INDEX_NONE && Whole != INDEX_NONE && (!ViewerWhole.Contains(WholePieces[Whole]) || ViewerOpen.Contains(OpenPieces[Key])))
		{
			Out.Add(FVector2D(From, To));
		}
	};
	if (At && FDreamCityWalkGraph::IsShut(&Shut, Edge))
	{
		Side(0.0, *At, 0.0);
		Side(*At, Length, Length);
	}
	else
	{
		Side(0.0, Length, 0.0);
	}
	if (const FSpans* Past = PastShut.Find(Edge))
	{
		Out.Append(*Past);
	}
	Merge(Out);
}

bool FDreamCityCrowdSim::MayBeAt(const int32 Edge, const double Distance) const
{
	if (!Walks->GetEdges().IsValidIndex(Edge))
	{
		return false;
	}
	FSpans Spans;
	SpansOf(Edge, Spans);
	return Spans.ContainsByPredicate([Distance](const FVector2D& Span) { return Distance >= Span.X - 1.0 && Distance <= Span.Y + 1.0; });
}

void FDreamCityCrowdSim::SetShut(const TConstArrayView<FDreamCityShutEdge> InShut)
{
	Settle();
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	Shut.Init(false, Edges.Num());
	ShutAt.Reset();
	TSet<int32> Whole;
	for (const FDreamCityShutEdge& Each : InShut)
	{
		if (!Edges.IsValidIndex(Each.Edge))
		{
			continue;
		}
		Shut[Each.Edge] = true;
		// Shut all along by one, all along; else where the first says.
		if (Each.At < 0.0 || Whole.Contains(Each.Edge))
		{
			Whole.Add(Each.Edge);
			ShutAt.Remove(Each.Edge);
		}
		else if (!ShutAt.Contains(Each.Edge))
		{
			ShutAt.Add(Each.Edge, FMath::Clamp(Each.At, 0.0, Edges[Each.Edge].Length));
		}
	}
	// None comes on a way shut, nor where it parts from the viewers but in sight past it: the walkways round them found again.
	WorkOutReach();
	GatheredAt.Reset();
	People.ForEach([this, &Edges](const int32 Slot, FDreamCityPerson& Person)
	{
		if (Person.bExternal || Person.AtSpot.Stage != EDreamCityAtSpot::None || !Edges.IsValidIndex(Person.Place.Edge)
			|| Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Jaywalk)
		{
			return;
		}
		FDreamCityPersonPlace& Place = Person.Place;
		if (const TOptional<bool> Off = WayOffShut(Person); Off && *Off != Place.bForward)
		{
			Place.bForward = *Off;
			Person.Previous = Place;
			Person.bWaiting = false;
			Person.bCleared = false;
		}
		if (Person.GoalEdge != INDEX_NONE && Route(Person, Person.GoalEdge, Person.GoalDistance))
		{
			return;
		}
		// No way there now: on as they will.
		Person.GoalEdge = INDEX_NONE;
		Person.Route.Reset();
		ChooseOnward(Person);
	});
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
		const bool bShut = FDreamCityWalkGraph::IsShut(&Shut, Jaywalk.Edge) || FDreamCityWalkGraph::IsShut(&Shut, Jaywalk.From == Place.Edge ? Jaywalk.To : Jaywalk.From);
		if (!bShut && (Jaywalk.DistanceOn(Place.Edge) - Place.Distance) * Way >= JaywalkAhead && (!Over || Over->Lanes <= MaxLanes))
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

FDreamCityPersonPlace FDreamCityCrowdSim::JaywalkStartPlace(const int32 Kind, const FDreamCityJaywalk& Jaywalk, const FDreamCityPersonPlace& From) const
{
	using namespace DreamCityCrowdSimPrivate;
	// As far along the way over the road and to one side of it as where they step off the sidewalk.
	const FVector Where = LocationOf(From);
	const double Distance = Walks->NearestAlong(Jaywalk.Edge, Where);
	FVector Over;
	const FVector OnIt = Walks->PointAt(Jaywalk.Edge, Distance, &Over);
	const double Room = this->Room(Jaywalk.Edge, Kinds[Kind].Radius);
	FDreamCityPersonPlace Place;
	Place.bForward = Jaywalk.From == From.Edge;
	Place.Edge = Jaywalk.Edge;
	Place.Distance = Distance;
	Place.Side = FMath::Clamp(FVector::DotProduct(Where - OnIt, RightOf(Over)), -Room, Room);
	return Place;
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
	// The way they walk along the road, to walk on by on the other side; and where they stand on their way over it.
	FVector Along;
	Walks->PointAt(Person.Place.Edge, Person.Place.Distance, &Along);
	Person.Heading = FVector2D(Person.Place.bForward ? Along : -Along).GetSafeNormal();
	Person.Place = JaywalkStartPlace(Person.Kind, *Jaywalk, Person.Place);
	Person.NextEdge = INDEX_NONE;
	Person.Jaywalk = INDEX_NONE;
	Person.bWaiting = false;
	Person.bCleared = false;
}

FDreamCityPersonPlace FDreamCityCrowdSim::JaywalkEndPlace(const int32 Kind, const FDreamCityJaywalk& Jaywalk, const FDreamCityPersonPlace& From, const FVector2D& Heading,
	const TOptional<double> LandSide) const
{
	// Where the way over the road meets the far sidewalk, walking along it the way they walked along the road: in its middle,
	// or LandSide across their way on it, as far over as there is room.
	FDreamCityPersonPlace Place;
	Place.Edge = From.bForward ? Jaywalk.To : Jaywalk.From;
	FVector Along;
	Walks->PointAt(Place.Edge, Jaywalk.DistanceOn(Place.Edge), &Along);
	Place.Distance = Jaywalk.DistanceOn(Place.Edge);
	Place.bForward = FVector2D::DotProduct(FVector2D(Along), Heading) >= 0.0;
	const double Room = this->Room(Place.Edge, Kinds[Kind].Radius);
	Place.Side = LandSide ? FMath::Clamp(*LandSide * (Place.bForward ? 1.0 : -1.0), -Room, Room) : 0.0;
	return Place;
}

void FDreamCityCrowdSim::EndJaywalk(FDreamCityPerson& Person, const TOptional<double> LandSide)
{
	const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Person.Place.Edge);
	if (!Jaywalk)
	{
		return;
	}
	FDreamCityPersonPlace& Place = Person.Place;
	Place = JaywalkEndPlace(Person.Kind, *Jaywalk, Place, Person.Heading, LandSide);
	const int32 Onto = Place.Edge;
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[Onto];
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
	Choice.bRoomOff = RoomToStepOff(Edge, Person);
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
		const double Speed = FMath::Max(PaceOf(Person) * FMath::Max(Person.Orders.PaceFactor, 0.01) * Settings.CrossingHurry, 1.0);
		const double Gap = Person.Orders.JaywalkGap >= 0.0 ? Person.Orders.JaywalkGap : Settings.JaywalkGap;
		const double Half = Over.Width * 0.5 + Spill;
		for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
		{
			// A siren coming: not over at all, whatever the gap.
			Choice.bSiren |= Traffic->PriorityComing(Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half, Settings.SirenLead);
			const double Along = bFromStart ? Conflict.AlongCrossing : Over.Length - Conflict.AlongCrossing;
			if (Threatens(*Traffic, Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half, (Along + Half) / Speed + Gap))
			{
				Choice.bTrafficClear = false;
			}
		}
		Choice.bClear = Choice.bTrafficClear && !Choice.bSiren;
		return Choice;
	}
	Choice.bLights = Traffic->LightOf(Crossing->Node, Crossing->Road, Choice.Signal, Choice.SignalLeft);
	const bool bLetOver = !Choice.bLights || (Choice.Signal == EDreamCitySignal::Red && Choice.SignalLeft >= Choice.Takes + Settings.CrossingMargin);
	const double Half = Over.Width * 0.5 + Spill;
	for (const FDreamCityConflict& Conflict : Crossing->Conflicts)
	{
		// A siren coming over it within SirenLead: nobody steps onto it, green or not.
		Choice.bSiren |= Traffic->PriorityComing(Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half, Settings.SirenLead);
		if (Threatens(*Traffic, Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half))
		{
			Choice.bTrafficClear = false;
		}
	}
	Choice.bClear = bLetOver && Choice.bTrafficClear && !Choice.bSiren;
	return Choice;
}

bool FDreamCityCrowdSim::RoomToStepOff(const int32 Edge, const FDreamCityPerson& Person) const
{
	using namespace DreamCityCrowdSimPrivate;
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const FDreamCityWalkEdge& Over = Edges[Edge];
	// Where they step off, and the walkways they step onto there, and how many abreast those have room for at its edge.
	FVector Off;
	TArray<int32, TInlineAllocator<4>> Onto;
	bool bOffAtEnd = true;
	if (Over.Kind == EDreamCityWalkwayKind::Jaywalk)
	{
		const FDreamCityJaywalk* Jaywalk = Walks->JaywalkOf(Edge);
		if (!Jaywalk)
		{
			return true;
		}
		bOffAtEnd = Jaywalk->From == Person.Place.Edge;
		const int32 Far = bOffAtEnd ? Jaywalk->To : Jaywalk->From;
		Off = Walks->PointAt(Far, Jaywalk->DistanceOn(Far));
		Onto.Add(Far);
	}
	else
	{
		const int32 Near = Person.Place.bForward ? Edges[Person.Place.Edge].End : Edges[Person.Place.Edge].Start;
		bOffAtEnd = Over.Start == Near;
		const int32 Far = bOffAtEnd ? Over.End : Over.Start;
		Off = Walks->GetNodes()[Far];
		for (const int32 Each : Walks->EdgesAt(Far))
		{
			if (Each != Edge && Edges[Each].Kind != EDreamCityWalkwayKind::Crossing && Edges[Each].Kind != EDreamCityWalkwayKind::Jaywalk)
			{
				Onto.Add(Each);
			}
		}
	}
	const double Abreast = 2.0 * Kinds[Person.Kind].Radius;
	int32 Room = 0;
	for (const int32 Each : Onto)
	{
		Room += FMath::Max(FMath::FloorToInt32(Edges[Each].Width / FMath::Max(Abreast, 1.0)), 1);
	}
	// Those standing near it, off the road, but for those waiting to cross back over it; and those on it coming to it.
	const double Near = Abreast * 2.0 + KerbBack;
	int32 Taken = 0;
	const FIntPoint Around = CellOf(Off);
	for (int32 CellY = Around.Y - 1; CellY <= Around.Y + 1; ++CellY)
	{
		for (int32 CellX = Around.X - 1; CellX <= Around.X + 1; ++CellX)
		{
			const TArray<int32>* InCell = Cells.Find(FIntPoint(CellX, CellY));
			for (int32 Index = 0; InCell && Index < InCell->Num(); ++Index)
			{
				const int32 Slot = (*InCell)[Index];
				const FDreamCityPerson& Other = People[Slot];
				if (&Other == &Person)
				{
					continue;
				}
				if (Other.Place.Edge == Edge)
				{
					Taken += Other.Place.bForward == bOffAtEnd ? 1 : 0;
					continue;
				}
				const EDreamCityWalkwayKind Kind = Edges[Other.Place.Edge].Kind;
				if (Kind != EDreamCityWalkwayKind::Crossing && Kind != EDreamCityWalkwayKind::Jaywalk && Other.NextEdge != Edge && Other.Jaywalk != Edge
					&& FVector::Dist2D(Spots[Slot].Location, Off) < Near && Other.Speed < PaceOf(Other) * SlowerThan)
				{
					++Taken;
				}
			}
		}
	}
	return Taken < Room;
}

FIntPoint FDreamCityCrowdSim::CellOf(const FVector& Location) const
{
	const double Size = FMath::Max(Settings.LookAhead, 100.0);
	return FIntPoint(FMath::FloorToInt32(Location.X / Size), FMath::FloorToInt32(Location.Y / Size));
}

void FDreamCityCrowdSim::PeopleAbout(const FVector& Center, const double Radius, TArray<int32>& OutSlots) const
{
	OutSlots.Reset();
	// A step's moves on from where they stood: a little more.
	const double Reach = Radius + 300.0;
	const FIntPoint Low = CellOf(Center - FVector(Reach, Reach, 0.0));
	const FIntPoint High = CellOf(Center + FVector(Reach, Reach, 0.0));
	const auto Take = [&](const TArray<int32>& InCell)
	{
		for (const int32 Slot : InCell)
		{
			if (People.IsAlive(Slot) && Spots.IsValidIndex(Slot) && FVector::DistSquared2D(Spots[Slot].Location, Center) < FMath::Square(Reach))
			{
				OutSlots.Add(Slot);
			}
		}
	};
	// The cells under the reach, or, where there are fewer cells with anyone in them than that, every one of those.
	const int64 Under = int64(High.X - Low.X + 1) * int64(High.Y - Low.Y + 1);
	if (Under <= Cells.Num())
	{
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				if (const TArray<int32>* InCell = Cells.Find(FIntPoint(X, Y)))
				{
					Take(*InCell);
				}
			}
		}
	}
	else
	{
		for (const TPair<FIntPoint, TArray<int32>>& Cell : Cells)
		{
			if (Cell.Key.X >= Low.X && Cell.Key.X <= High.X && Cell.Key.Y >= Low.Y && Cell.Key.Y <= High.Y)
			{
				Take(Cell.Value);
			}
		}
	}
	OutSlots.Sort();
}

void FDreamCityCrowdSim::Locate()
{
	// How many steps each walking walks once in, where they stand now.
	if (!Areas.IsEmpty())
	{
		People.ForEach([this](const int32, FDreamCityPerson& Person)
		{
			Person.Every = Person.bExternal || Person.AtSpot.Stage != EDreamCityAtSpot::None ? 1 : DreamCity::Agents::StepEveryAt(Areas, LocationOf(Person.Place));
		});
	}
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
		Spot.Rank = RankOf(People[Slots[Index]]);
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
	const double WasPast = Settings.SeenPastBlockade;
	Settings = InSettings;
	Settings.bKeepRight = bKeepRight;
	if (Settings.SeenPastBlockade != WasPast)
	{
		WorkOutReach();
		GatheredAt.Reset();
	}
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
	const double Pace = bRiding ? Ridden : PaceOf(Person) * FMath::Max(Person.Orders.PaceFactor, 0.0) * (bOverRoad ? Settings.CrossingHurry : 1.0);
	// Told to stand, or come where they were going: they stop where they are, as they can.
	double Cap = (Person.Orders.bStand || Person.bArrived) && !bRiding ? 0.0 : Pace;
	double Want = bRiding ? Here : Kept;

	// Who is ahead of them, or beside them, on whatever walkway: in their way, and in their way to go by. Measured where they
	// stand, not along the walkways, which bend at the kerbs; and, near the end of their walkway, as they will face on the
	// next, for whoever is round the corner.
	TArray<FLane, TInlineAllocator<16>> Lanes;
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
	// At the kerb of a crossing they are to go over, and whether someone coming off it there is near, in their line, to be let
	// off first.
	const bool bAtKerb = Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing && Left < AskAt;
	bool bLetOff = false;
	// Slows them for someone in their way, Ahead of them and Across to their right, going Along their way as much as it is
	// theirs. Behind whoever walks their way ahead of them along their walkway or the next, as fast as they go, whoever goes
	// first (RankOf): their places along it say who is ahead, the same as both see it. Short of whoever goes before them --
	// coming at them, across their way, or walking their way ahead of them off it -- by the gap they keep: they let them by.
	// And of whoever goes after them, along their walkway or the next, only never into them; off it, not at all -- it is
	// theirs to make way, and the move never into anyone on the walkway it ends on (FitMove).
	// Whoever goes before them coming at them, to let by once it is known where across their way they go (below): where they
	// are across it, how far ahead, how far across from them, and the room both take.
	struct FYield
	{
		double There = 0.0;
		double Ahead = 0.0;
		double Across = 0.0;
		double Both = 0.0;
	};
	TArray<FYield, TInlineAllocator<8>> Yields;
	const auto Keep = [&](const FDreamCityPerson& Other, const bool bBefore, const bool bAlongOurs, const double Ahead, const double Across, const double Along,
		const double Both, const bool bLater)
	{
		if (Ahead <= 0.0 || FMath::Abs(Across) >= Both)
		{
			return;
		}
		const double Free = Ahead - Both - Settings.Gap;
		if (Along > 0.5 && (bAlongOurs || bBefore))
		{
			Cap = FMath::Min(Cap, FMath::Max(Other.Speed * Along + Free / CloseUp, 0.0));
		}
		else if (bBefore)
		{
			// Coming at them and beside them already: by each other, as far apart across as they are.
			if (Along < -0.5 && Ahead < Both)
			{
				return;
			}
			if (Along < -0.5 && bLater)
			{
				Yields.Add({ Here + Across, Ahead, Across, Both });
				return;
			}
			Cap = FMath::Min(Cap, FMath::Max(Free / CloseUp, 0.0));
		}
		else if (bAlongOurs && FMath::Abs(Across) < Both)
		{
			// As far on as leaves the room both take between them.
			Cap = FMath::Min(Cap, FMath::Max((Ahead - FMath::Sqrt(Both * Both - Across * Across)) / CloseUp, 0.0));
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
				const bool bBefore = Theirs.Rank > Spot.Rank;
				// On the same walkway, or on the next where they are about to go onto it: along them, through the end they
				// share. Where a walkway bends sharply, round a corner drawn in a few points, two coming at each other on it
				// face across each other where they stand, as though their ways crossed.
				const bool bSameWay = Other.Place.Edge == Place.Edge;
				const bool bNextWay = !bSameWay && Round && Other.Place.Edge == Person.NextEdge;
				// Or near the end of theirs and coming onto this one next, at one of its ends: along it, as they will be on it.
				const FDreamCityWalkEdge& TheirWay = Edges[Other.Place.Edge];
				const int32 TheirEnd = Other.Place.bForward ? TheirWay.End : TheirWay.Start;
				const double TheirsLeft = ToEnd(Other.Place, TheirWay.Length);
				const bool bOntoOurs = !bSameWay && !bNextWay && Other.NextEdge == Place.Edge && TheirsLeft < Settings.LookAhead && Edge.Start != Edge.End
					&& (TheirEnd == Edge.Start || TheirEnd == Edge.End);
				// On another walkway round the walk node they have just left, not coming onto theirs: behind them, nobody to wait
				// for, though still someone to go by.
				const bool bBehindRound = !bSameWay && !bOntoOurs && Edge.Length - Left < Settings.LookAhead
					&& (TheirEnd == (Place.bForward ? Edge.Start : Edge.End) || (Other.Place.bForward ? TheirWay.Start : TheirWay.End) == (Place.bForward ? Edge.Start : Edge.End));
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
				else if (bOntoOurs)
				{
					// Onto it at the end they come to, coming at them; or at the end they come from, behind them.
					const bool bAtOurEnd = TheirEnd == (Place.bForward ? Edge.End : Edge.Start);
					Ahead = bAtOurEnd ? Left + TheirsLeft : -(Edge.Length - Left + TheirsLeft);
					Along = bAtOurEnd ? -1.0 : 1.0;
					There = (Other.Place.bForward ? Other.Place.Side : -Other.Place.Side) * Along;
				}
				else
				{
					Ahead = FVector::DotProduct(Delta, Spot.Facing);
					There = Here + FVector::DotProduct(Delta, Spot.Right);
					Along = FVector::DotProduct(Theirs.Facing, Spot.Facing);
				}
				if (Ahead == 0.0)
				{
					// Side by side to the centimetre: whoever goes first is ahead.
					Ahead = bBefore ? UE_DOUBLE_SMALL_NUMBER : -UE_DOUBLE_SMALL_NUMBER;
				}
				const double Both = Radius + Kinds[Other.Kind].Radius;
				if (FMath::Abs(Delta.Z) > OtherLevel)
				{
					continue;
				}
				// Across the way of someone who goes before them, walking, near ahead of them as they face: they walk on out of it
				// rather than wait for them.
				bool bCrossTheirWay = false;
				if (bBefore && (Theirs.Rank >> 32) > uint64(EGoes::Standing))
				{
					const double TheirAhead = -FVector::DotProduct(Delta, Theirs.Facing);
					const double TheirAcross = -FVector::DotProduct(Delta, Theirs.Right);
					bCrossTheirWay = TheirAhead > 0.0 && TheirAhead < Both + Settings.Gap + MakeWayReach && FMath::Abs(TheirAcross) < Both
						&& FMath::Abs(FVector::DotProduct(Theirs.Right, Spot.Right)) < 0.5;
				}
				if (Round && !bSameWay && !bNextWay && !bOntoOurs)
				{
					// Round the corner: past where they turn, as they will face then -- on another walkway than theirs.
					const FVector FromTurn = Theirs.Location - Round->Location;
					const double Beyond = FVector::DotProduct(FromTurn, Round->Facing);
					const double RoundAlong = FVector::DotProduct(Theirs.Facing, Round->Facing);
					if (Beyond > -Both && Left + Beyond <= Settings.LookAhead)
					{
						Keep(Other, bBefore && !bCrossTheirWay, false, Left + Beyond, FVector::DotProduct(FromTurn, Round->Right), RoundAlong, Both, false);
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
				// Queueing for the same crossing, near its kerb, going the same way along the same walkway: single file.
				const bool bQueue = bAtKerb && !Person.bCleared && bSameWay && bSame && Other.NextEdge == Person.NextEdge && !Other.bCleared;
				if (!bBehindRound)
				{
					Keep(Other, bBefore && !bCrossTheirWay, bSameWay || bNextWay || bOntoOurs, Ahead, bQueue && Ahead > 0.0 ? 0.0 : There - Here, Along, Both, true);
				}
				// In their way to go by: whoever comes at them or across their way, or goes their way slower, ahead; and anyone
				// beside them, coming, going or still -- but for those queueing with them, behind them, who give way to them, and
				// ahead of them and not beside, whom they queue behind rather than go by.
				const bool bSlower = bSame && Other.Speed < PaceOf(Person) * SlowerThan;
				if ((!bSame || bSlower || Ahead < Both) && !(bQueue && (Ahead < 0.0 || Ahead >= Both)))
				{
					Lanes.Add({ There, Both, Ahead, bComing, bBefore });
				}
			}
		}
	}
	// What stands in the way, still: slowed short of it while it is in their way, and gone round as anyone standing.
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
				Lanes.Add({ There, Both, Ahead });
			}
		}
	}
	// Those to go round who walk where they will (SetPassers): seen as far off as anyone coming at them, and gone round to their
	// own side at their own pace; too near to go round, a step's halt.
	for (const FDreamCityPasser& Passer : Passers)
	{
		const FVector Delta = Passer.Location - Spot.Location;
		const double Ahead = FVector::DotProduct(Delta, Spot.Facing);
		const double There = Here + FVector::DotProduct(Delta, Spot.Right);
		const double Both = Radius + Passer.Radius;
		if (FMath::Abs(Delta.Z) > OtherLevel || Ahead > Settings.LookAhead || Ahead <= -Both)
		{
			continue;
		}
		if (Ahead > 0.0 && Ahead < Both + Settings.Gap && FMath::Abs(There - Here) < Both)
		{
			Cap = 0.0;
		}
		Lanes.Add({ There, Both, Ahead, FVector::DotProduct(Passer.Velocity.GetSafeNormal2D(), Spot.Facing) < -0.5, false });
	}
	// Where across their way they would be: on their own side; waiting at the kerb of a crossing to be let over it, as far
	// to it as there is room, out of the way of those coming off it there and of those going on past them; and coming to
	// where they step off the sidewalk to cross away from the crossings, at its kerb (below).
	double Prefer = Want;
	if (bAtKerb && !Person.bCleared && Person.Jaywalk == INDEX_NONE)
	{
		Prefer = Mine * Room;
	}
	// Someone coming at them ahead, as far as they look: as far to their own side as there is room, and never over the
	// middle from their own half into theirs -- not to pass anyone, nor go round anything -- where they would meet them.
	bool bOncoming = false;
	for (const FLane& Lane : Lanes)
	{
		bOncoming |= Lane.bComing && Lane.Ahead > 0.0;
	}
	if (bOncoming && !bRiding)
	{
		Prefer = Mine * Room;
	}
	const bool bKeepHalf = bOncoming && Mine * Here >= -Clearance;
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
				Prefer = (FVector::DotProduct(Off, RightOf(Along)) >= 0.0 ? 1.0 : -1.0) * Way * Room;
			}
			if (ToIt < AskAt && !bCleared)
			{
				Move.Ask = Jaywalk->Edge;
				Move.AskStop = FMath::Max(ToIt, 0.0);
			}
		}
	}
	// Where across their way they go, as near where they would be as there is room: never across anyone beside them, who
	// bound how far either way they can go; clear of everyone in their way to go by -- by as much as they like to pass
	// by, or with no room for that by the room both take; or, with no room for that either, clear of those near enough for
	// it to matter now; or, clear of none, as near where they would be as they can go.
	if (!bRiding)
	{
		double Low = -Room;
		double High = Room;
		for (const FLane& Lane : Lanes)
		{
			if (FMath::Abs(Lane.Ahead) < Lane.Both)
			{
				if (Lane.At >= Here)
				{
					High = FMath::Min(High, Lane.At - Lane.Both);
				}
				else
				{
					Low = FMath::Max(Low, Lane.At + Lane.Both);
				}
			}
		}
		Low = FMath::Min(Low, Here);
		High = FMath::Max(High, Here);
		const double Wanted = FMath::Clamp(Prefer, Low, High);
		const double Near = 2.0 * Radius + Settings.Gap + MakeWayReach;
		Want = Wanted;
		bool bFound = false;
		for (const double Reach : { Settings.LookAhead, Near })
		{
			for (const double Margin : { PassClearance, 0.0 })
			{
				double Best = Wanted;
				double BestOff = TNumericLimits<double>::Max();
				const auto Consider = [&](const double Try)
				{
					const double At = FMath::Clamp(Try, Low, High);
					if (bKeepHalf && Mine * At < -Clearance)
					{
						return;
					}
					for (const FLane& Lane : Lanes)
					{
						if (Lane.Ahead <= Reach && FMath::Abs(Lane.At - At) < Lane.Both + Margin - UE_KINDA_SMALL_NUMBER)
						{
							return;
						}
					}
					const double Off = FMath::Abs(At - Wanted);
					if (Off < BestOff - UE_KINDA_SMALL_NUMBER || (Off < BestOff + UE_KINDA_SMALL_NUMBER && FMath::Abs(At - Here) < FMath::Abs(Best - Here)))
					{
						Best = At;
						BestOff = Off;
					}
				};
				Consider(Wanted);
				for (const FLane& Lane : Lanes)
				{
					if (Lane.Ahead <= Reach)
					{
						Consider(Lane.At + Lane.Both + Margin);
						Consider(Lane.At - Lane.Both - Margin);
					}
				}
				if (BestOff < TNumericLimits<double>::Max())
				{
					Want = Best;
					bFound = true;
					break;
				}
			}
			if (bFound)
			{
				break;
			}
		}
	}
	Want = FMath::Clamp(Want, -Room, Room);
	// Whoever goes before them coming at them: let by, short of them by the gap they keep, where where they go across does
	// not clear them; else only never into them, as both go by.
	for (const FYield& Yield : Yields)
	{
		if (FMath::Abs(Yield.There - Want) < Yield.Both)
		{
			Cap = FMath::Min(Cap, FMath::Max((Yield.Ahead - Yield.Both - Settings.Gap) / CloseUp, 0.0));
		}
		else if (FMath::Abs(Yield.Across) < Yield.Both)
		{
			Cap = FMath::Min(Cap, FMath::Max((Yield.Ahead - FMath::Sqrt(Yield.Both * Yield.Both - Yield.Across * Yield.Across)) / CloseUp, 0.0));
		}
	}
	// Held up, with someone who goes before them coming at them in the lane they keep -- near, or further with others held up
	// between, as in a queue -- and no room across to let them by: they step back, all together.
	if (!bRiding && Cap < StandingSpeed && Pace > 0.0 && !Person.Orders.bStand && !Person.bArrived && Edge.Length - Left > Radius)
	{
		for (const FLane& Lane : Lanes)
		{
			if (Lane.bComing && Lane.bBefore && Lane.Ahead > 0.0 && FMath::Abs(Lane.At - Want) < Lane.Both)
			{
				Move.bBack = true;
				break;
			}
		}
	}
	// Whoever is coming off the crossing goes first: they hold back from the kerb, to their own side of them, until they are
	// off.
	if (bLetOff)
	{
		Cap = FMath::Min(Cap, FMath::Sqrt(2.0 * Settings.Deceleration * FMath::Max(Left - Radius - KerbBack, 0.0)));
	}

	// A road to cross at the end of the edge: ask as they come to it, and wait back from its kerb until let over.
	if (Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge && Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing
		&& !bCleared && Left < AskAt && (Person.Jaywalk == INDEX_NONE || bDropJaywalk))
	{
		Move.Ask = Person.NextEdge;
		Move.AskStop = FMath::Max(Left - Radius - KerbBack, 0.0);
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
	// Out of the active areas, only those whose turn it is.
	People.ForEach([this, &Slots](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (!Person.bExternal && Person.AtSpot.Stage == EDreamCityAtSpot::None && DreamCity::Agents::StepsOn(Steps, Person.Number, Person.Every))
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
		Moves[Index].Every = People[Slots[Index]].Every;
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
			if (Choice.bRoomOff && !Choice.bSiren && Policy->Cross(*this, Choice))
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
		const double Over = DeltaSeconds * Move.Every;
		Move.Speed = Person.Speed < Top ? FMath::Min(Person.Speed + Settings.Acceleration * Over, Top)
			: FMath::Max(Person.Speed - Settings.Deceleration * Over, Top);
		// Slowed for whoever is ahead at once, not as they can: walkers stop in a step.
		Move.Speed = FMath::Min(Move.Speed, Top);
		Move.Side = Move.Here + FMath::Clamp(Move.Want - Move.Here, -Settings.SideSpeed * Over, Settings.SideSpeed * Over);
	}
}

FDreamCityPersonPlace FDreamCityCrowdSim::PlaceAfter(const FDreamCityPerson& Person, const double Side, double& InOutTravel, const TOptional<double> LandSide) const
{
	using namespace DreamCityCrowdSimPrivate;
	// As the step moves them (Step), from where they are: but never round more than one turn, nor off a way over the road
	// onto the far sidewalk -- cut short there, at the end.
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	FDreamCityPersonPlace Place = Person.Place;
	Place.Side = Side * (Place.bForward ? 1.0 : -1.0);
	if (InOutTravel < 0.0)
	{
		// Stepping back: back along their walkway, never off it.
		Place.Distance = FMath::Clamp(Place.Distance + InOutTravel * (Place.bForward ? 1.0 : -1.0), 0.0, Edges[Place.Edge].Length);
		return Place;
	}
	double Travel = InOutTravel;
	double Used = 0.0;
	bool bTurned = false;
	while (Travel > 0.0)
	{
		const FDreamCityWalkEdge& Edge = Edges[Place.Edge];
		const bool bGoalHere = Person.GoalEdge == Place.Edge && !Person.bArrived
			&& (Person.Route.IsEmpty() || (bTurned && Person.Route.Num() == 1 && Person.Route[0] == Place.Edge));
		if (bGoalHere)
		{
			const double Ahead = (Person.GoalDistance - Place.Distance) * (Place.bForward ? 1.0 : -1.0);
			if (Ahead >= -1.0 && Travel >= Ahead)
			{
				Place.Distance = Person.GoalDistance;
				return Place;
			}
		}
		const FDreamCityJaywalk* Jaywalk = !bTurned && Edge.Kind == EDreamCityWalkwayKind::Sidewalk ? Walks->JaywalkOf(Person.Jaywalk) : nullptr;
		if (Jaywalk)
		{
			const double ToIt = (Jaywalk->DistanceOn(Place.Edge) - Place.Distance) * (Place.bForward ? 1.0 : -1.0);
			if (ToIt >= -1.0 && Travel >= ToIt)
			{
				Place.Distance = Jaywalk->DistanceOn(Place.Edge);
				if (!Person.bCleared)
				{
					return Place;
				}
				Travel -= FMath::Max(ToIt, 0.0);
				Used += FMath::Max(ToIt, 0.0);
				Place = JaywalkStartPlace(Person.Kind, *Jaywalk, Place);
				bTurned = true;
				continue;
			}
		}
		const double Left = ToEnd(Place, Edge.Length);
		if (Travel <= Left)
		{
			Place.Distance += Travel * (Place.bForward ? 1.0 : -1.0);
			return Place;
		}
		if (bTurned)
		{
			Place.Distance = Place.bForward ? Edge.Length : 0.0;
			InOutTravel = FMath::Max(Used + Left - UE_KINDA_SMALL_NUMBER, Used);
			return Place;
		}
		if (Edge.Kind == EDreamCityWalkwayKind::Jaywalk)
		{
			// Off it onto the far sidewalk, and no further this step.
			const FDreamCityJaywalk* Over = Walks->JaywalkOf(Place.Edge);
			if (!Over)
			{
				Place.Distance = Place.bForward ? Edge.Length : 0.0;
				InOutTravel = Left;
				return Place;
			}
			InOutTravel = Left + UE_KINDA_SMALL_NUMBER;
			return JaywalkEndPlace(Person.Kind, *Over, Place, Person.Heading, LandSide);
		}
		Travel -= Left;
		Used += Left;
		const int32 Node = Place.bForward ? Edge.End : Edge.Start;
		const bool bRoadAhead = Edges.IsValidIndex(Person.NextEdge) && Person.NextEdge != Place.Edge
			&& Edges[Person.NextEdge].Kind == EDreamCityWalkwayKind::Crossing && !Person.bCleared;
		if (Person.bWaiting || bRoadAhead || !Edges.IsValidIndex(Person.NextEdge))
		{
			Place.Distance = Place.bForward ? Edge.Length : 0.0;
			return Place;
		}
		Place = EnterPlace(Person.Kind, Place, Person.NextEdge, Node, 0.0, LandSide);
		bTurned = true;
	}
	return Place;
}

bool FDreamCityCrowdSim::Fits(const FDreamCityPerson& Person, const int32 Slot, const FDreamCityPersonPlace& At) const
{
	using namespace DreamCityCrowdSimPrivate;
	const FVector Where = LocationOf(At);
	const FVector& Was = StepSpots[Slot];
	const double Radius = Kinds[Person.Kind].Radius;
	bool bFits = true;
	const auto Look = [&](const FIntPoint Around)
	{
		for (int32 CellY = Around.Y - 1; CellY <= Around.Y + 1 && bFits; ++CellY)
		{
			for (int32 CellX = Around.X - 1; CellX <= Around.X + 1 && bFits; ++CellX)
			{
				const TArray<int32>* InCell = Cells.Find(FIntPoint(CellX, CellY));
				for (int32 Index = 0; InCell && Index < InCell->Num() && bFits; ++Index)
				{
					const int32 OtherSlot = (*InCell)[Index];
					const FDreamCityPerson& Other = People[OtherSlot];
					if (OtherSlot == Slot || Other.Place.Edge != At.Edge)
					{
						continue;
					}
					// No nearer than the room both take; or, on this walkway nearer already, further apart than that.
					const double Both = Radius + Kinds[Other.Kind].Radius;
					const double Then = FVector::Dist2D(Where, StepSpots[OtherSlot]);
					bFits = Then >= Both - FitSlack || (At.Edge == Person.Place.Edge && Then > FVector::Dist2D(Was, StepSpots[OtherSlot]) + UE_KINDA_SMALL_NUMBER);
				}
			}
		}
	};
	const FIntPoint From = CellOf(Was);
	Look(From);
	if (bFits && CellOf(Where) != From)
	{
		Look(CellOf(Where));
	}
	return bFits;
}

void FDreamCityCrowdSim::FitMove(const FDreamCityPerson& Person, const int32 Slot, double& Side, double& Travel, TOptional<double>& LandSide) const
{
	using namespace DreamCityCrowdSimPrivate;
	const double Here = Person.Place.Side * (Person.Place.bForward ? 1.0 : -1.0);
	const auto Try = [&](const double TrySide, const double TryTravel, const TOptional<double> TryLand)
	{
		double Used = TryTravel;
		if (!Fits(Person, Slot, PlaceAfter(Person, TrySide, Used, TryLand)))
		{
			return false;
		}
		Side = TrySide;
		Travel = Used;
		LandSide = TryLand;
		return true;
	};
	// As they want.
	if (Try(Side, Travel, {}))
	{
		return;
	}
	// Coming onto another walkway beside someone: onto it as near the side they would come onto it at as there is room.
	double Reach = Travel;
	const FDreamCityPersonPlace Wanted = PlaceAfter(Person, Side, Reach, {});
	const bool bOffTheRoad = Walks->GetEdges()[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Jaywalk;
	if (Wanted.Edge != Person.Place.Edge && (Wanted.Edge == Person.NextEdge || bOffTheRoad))
	{
		const double Room = this->Room(Wanted.Edge, Kinds[Person.Kind].Radius);
		for (int32 Nth = 1; Nth <= LandingTries; ++Nth)
		{
			for (const double Way : { 1.0, -1.0 })
			{
				const double Land = (bOffTheRoad ? 0.0 : Side) + Way * Nth * LandingStep;
				if (FMath::Abs(Land) <= Room && Try(Side, Travel, Land))
				{
					return;
				}
			}
		}
	}
	// On, and across as far as fits: halved, and halved again; or not across at all.
	for (int32 Halving = 1; Halving <= 3 && Side != Here; ++Halving)
	{
		if (Try(Here + (Side - Here) / double(1 << Halving), Travel, {}))
		{
			return;
		}
	}
	if (Side != Here && Try(Here, Travel, {}))
	{
		return;
	}
	// As far on as fits, across as they want or not: halved, and halved again.
	for (const double TrySide : { Side, Here })
	{
		double Short = 0.0;
		double Long = Travel;
		bool bAny = false;
		for (int32 Halving = 0; Halving < 5; ++Halving)
		{
			const double Mid = (Short + Long) * 0.5;
			double Used = Mid;
			if (Fits(Person, Slot, PlaceAfter(Person, TrySide, Used, {})))
			{
				Short = Used;
				bAny = true;
			}
			else
			{
				Long = Mid;
			}
		}
		if (bAny)
		{
			Side = TrySide;
			Travel = Short;
			LandSide.Reset();
			return;
		}
	}
	// Where they are: that always fits, as everyone moved before them kept clear of it.
	Side = Here;
	Travel = 0.0;
	LandSide.Reset();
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
	// Highest ranked first (RankOf): the asks, and the moves.
	Moves.Sort([this](const FMove& A, const FMove& B) { return Spots[A.Slot].Rank > Spots[B.Slot].Rank; });
	FinishMoves(DeltaSeconds, Traffic);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	StepSpots.SetNumUninitialized(Spots.Num());
	for (const FMove& Move : Moves)
	{
		StepSpots[Move.Slot] = Spots[Move.Slot].Location;
	}
	// Those out of the active areas whose turn it is not: where they stand, for the others to keep out of.
	if (!Areas.IsEmpty())
	{
		People.ForEach([this](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (!Person.bExternal && Person.AtSpot.Stage == EDreamCityAtSpot::None && !DreamCity::Agents::StepsOn(Steps, Person.Number, Person.Every))
			{
				StepSpots[Slot] = Spots[Slot].Location;
			}
		});
	}

	for (const FMove& Move : Moves)
	{
		FDreamCityPerson& Person = People[Move.Slot];
		FDreamCityPersonPlace& Place = Person.Place;
		const double Way = Place.bForward ? 1.0 : -1.0;
		Person.Previous = Place;
		Person.bWaiting = Move.bWaiting;
		Person.bCleared = Move.bCleared;
		if (Move.bDropJaywalk)
		{
			Person.Jaywalk = INDEX_NONE;
			Person.bCleared = false;
		}
		// As far as they want, and where across, as far as it fits: never into anyone. Out of the active areas, as far as the
		// steps since they last walked take them.
		const double Over = DeltaSeconds * Move.Every;
		double Side = Move.Side;
		double Travel = Move.bBack ? -PaceOf(Person) * BackShare * Over : Move.Speed * Over;
		TOptional<double> LandSide;
		const double Wanted = Travel;
		FitMove(Person, Move.Slot, Side, Travel, LandSide);
		Person.Speed = Move.bBack ? 0.0 : Travel < Wanted ? Travel / Over : Move.Speed;
		Person.Standing = Person.Speed < StandingSpeed ? Person.Standing + Over : 0.0;
		Place.Side = Side * Way;
		// Carried on an escalator, they take no steps; stepping back, back along their walkway, never off it.
		Person.Walked += IsRiding(Person) ? 0.0 : FMath::Max(Travel, 0.0);
		if (Travel < 0.0)
		{
			Place.Distance = FMath::Clamp(Place.Distance + Travel * Way, 0.0, Edges[Place.Edge].Length);
		}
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
				EndJaywalk(Person, LandSide);
				LandSide.Reset();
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
			Enter(Person, Person.NextEdge, Node, 0.0, LandSide);
			LandSide.Reset();
		}
		StepSpots[Move.Slot] = LocationOf(Place);
		// Let over the road but kept off it at its kerb, standing there: let over no more -- nor the traffic kept off it for
		// them -- and asked again.
		const EDreamCityWalkwayKind Kind = Edges[Place.Edge].Kind;
		if (Person.bCleared && Kind != EDreamCityWalkwayKind::Crossing && Kind != EDreamCityWalkwayKind::Jaywalk && Person.Standing > ClearedPatience)
		{
			Person.bCleared = false;
		}
	}
	StepAtSpots(DeltaSeconds);
	Time += DeltaSeconds;
	++Steps;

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
		const double Walk = FVector::Dist2D(Off, At.Way) / FMath::Max(PaceOf(Person), 10.0);
		const bool bWalking = At.Stage == EDreamCityAtSpot::Going || At.Stage == EDreamCityAtSpot::Leaving;
		Person.Speed = bWalking ? PaceOf(Person) : 0.0;
		Person.Walked += bWalking ? PaceOf(Person) * DeltaSeconds : 0.0;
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
	const double Walk = FMath::Max(FVector::Dist2D(Off, Way) / FMath::Max(PaceOf(Person), 10.0), UE_DOUBLE_SMALL_NUMBER);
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
	return Edges.IsValidIndex(Edge) ? Edges[Edge].Length / FMath::Max(PaceOf(Person) * FMath::Max(Person.Orders.PaceFactor, 0.01) * Settings.CrossingHurry, 1.0) : 0.0;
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
	// Walking once in a few steps, drawn between over all of them.
	const double Drawn = DreamCity::Agents::AlphaOf(Steps, Person.Number, Person.Every, Alpha);
	if (Drawn >= 1.0 || !Edges.IsValidIndex(Person.Previous.Edge))
	{
		return Now;
	}
	const FTransform Then = Stand(Person.Previous);
	FTransform Between;
	Between.Blend(Then, Now, float(FMath::Clamp(Drawn, 0.0, 1.0)));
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
	CandidateSpans.Reset();
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	// With something shut, the pieces of the walkways the viewers stand in: where the walkway nearest each is -- the side of
	// where it is shut of one shut partway, its nearer end of one shut all along.
	ViewerWhole.Reset();
	ViewerOpen.Reset();
	if (!OpenPieces.IsEmpty())
	{
		for (const FDreamCityViewer& Viewer : Viewers)
		{
			int32 Nearest = INDEX_NONE;
			double NearestGap = ViewerReach;
			double Along = 0.0;
			for (const int32 Edge : Walks->EdgesNear(Viewer.Location, ViewerReach))
			{
				double Gap = 0.0;
				const double At = Walks->NearestAlong(Edge, Viewer.Location, &Gap);
				if (Gap < NearestGap)
				{
					Nearest = Edge;
					NearestGap = Gap;
					Along = At;
				}
			}
			if (Nearest == INDEX_NONE)
			{
				continue;
			}
			int32 Key = PlaceKey(Nearest, Along, true);
			if (Key == INDEX_NONE && Edges[Nearest].Kind != EDreamCityWalkwayKind::Jaywalk)
			{
				Key = Along < Edges[Nearest].Length * 0.5 ? Edges[Nearest].Start : Edges[Nearest].End;
			}
			const int32 Whole = Key != INDEX_NONE && Key < Walks->GetNodes().Num() ? Key : PlaceKey(Nearest, Along, false);
			if (Key != INDEX_NONE && Whole != INDEX_NONE)
			{
				ViewerWhole.AddUnique(WholePieces[Whole]);
				ViewerOpen.AddUnique(OpenPieces[Key]);
			}
		}
	}
	for (const int32 Edge : Near)
	{
		// People come on sidewalks and corners, not halfway over a road, nor on a way shut all along -- either side of where one
		// is shut partway -- nor where none is to come.
		if (Edges[Edge].Kind != EDreamCityWalkwayKind::Crossing && Edges[Edge].Length > 0.0 && Edges[Edge].Start != Edges[Edge].End
			&& (!FDreamCityWalkGraph::IsShut(&Shut, Edge) || ShutAt.Contains(Edge)) && !(NoneCome.IsValidIndex(Edge) && NoneCome[Edge]))
		{
			Candidates.Add(Edge);
		}
	}
	Candidates.Sort();
	// Nor where the viewers cannot walk to, past what is shut, but as far along as is in sight beyond it: what people there
	// are all where they can be seen.
	double Total = 0.0;
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		const int32 Edge = Candidates[Index];
		FSpans Spans;
		SpansOf(Edge, Spans);
		double Along = 0.0;
		for (const FVector2D& Span : Spans)
		{
			Along += Span.Y - Span.X;
		}
		if (Along <= 0.0)
		{
			Candidates.RemoveAt(Index--, EAllowShrinking::No);
			continue;
		}
		const double Length = Along * (Density.Scale.IsValidIndex(Edge) ? Density.Scale[Edge] : 1.0);
		CandidateSpans.Add(MoveTemp(Spans));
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
		// Away from the viewers, stuck; or left where they cannot walk to, past what is shut, and out of sight beyond it.
		if (DreamCity::Agents::NearestViewer(Where, Viewers) > Settings.DespawnRadius || Person.Standing > Settings.StuckTime
			|| !MayBeAt(Person.Place.Edge, Person.Place.Distance))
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
		// Along all of it; else along what of it they come on. Where it is shut partway, away from there.
		const FSpans* Spans = CandidateSpans.IsValidIndex(Candidate) ? &CandidateSpans[Candidate] : nullptr;
		if (!Spans || (Spans->Num() == 1 && (*Spans)[0].X <= 0.0 && (*Spans)[0].Y >= Edge.Length))
		{
			Place.Distance = Random.Range(0.0, Edge.Length);
		}
		else
		{
			double All = 0.0;
			for (const FVector2D& Span : *Spans)
			{
				All += Span.Y - Span.X;
			}
			double Along = Random.Range(0.0, All);
			Place.Distance = Spans->Last().Y;
			for (const FVector2D& Span : *Spans)
			{
				if (Along <= Span.Y - Span.X)
				{
					Place.Distance = Span.X + Along;
					break;
				}
				Along -= Span.Y - Span.X;
			}
		}
		Place.bForward = Random.Fraction() < 0.5;
		if (const double* At = ShutAt.Find(Place.Edge); At && FDreamCityWalkGraph::IsShut(&Shut, Place.Edge))
		{
			Place.bForward = Place.Distance > *At;
		}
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
		// Room where they stand: nobody within reach of them on the edge; nor anyone coming at them along it in the line they
		// walk, near enough for them to have to make way at once.
		bool bRoom = true;
		People.ForEach([&](const int32, const FDreamCityPerson& Other)
		{
			if (bRoom && Other.Place.Edge == Place.Edge)
			{
				const double Both = Radius + Kinds[Other.Kind].Radius;
				const double Ahead = (Other.Place.Distance - Place.Distance) * (Place.bForward ? 1.0 : -1.0);
				const bool bApart = FMath::Abs(Other.Place.Side - Place.Side) >= Both + Clearance;
				bRoom = (FMath::Abs(Ahead) >= Both + Settings.Gap || bApart) && FVector::Dist2D(LocationOf(Other.Place), Where) >= Both + Clearance
					&& (Other.Place.bForward == Place.bForward || Ahead <= 0.0 || Ahead > Settings.LookAhead || bApart);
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
	// What is shut is told again from outside, gathering again: until then, all of each.
	CandidateSpans.Reset();
	for (const int32 Edge : Candidates)
	{
		CandidateSpans.Add({ FVector2D(0.0, Walks->GetEdges()[Edge].Length) });
	}
	GatheredAt = MoveTemp(ReadGatheredAt);
	Target = ReadTarget;
	Moves.Reset();
	VehiclesOn.Reset();
	bVehiclesSorted = false;
	return true;
}
