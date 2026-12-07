// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgents.h"

#include "DreamCityAgentsStats.h"
#include "DreamCityAgentsSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "DreamCityCrossings.h"
#include "DreamCityData.h"
#include "DreamCityFootprintBelow.h"
#include "Engine/StaticMesh.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ObjectKey.h"

int32 FDreamCityFixedStep::Advance(const double DeltaSeconds)
{
	if (Step <= 0.0)
	{
		return 0;
	}
	Pending += FMath::Max(DeltaSeconds, 0.0);
	// A millionth of a step short of a whole one is a whole one: frames' times added up miss by that much, and a step lost to
	// rounding would come a frame late.
	const double Whole = FMath::FloorToDouble(Pending / Step + 1e-6);
	int32 Steps = int32(FMath::Min(Whole, double(MAX_int32)));
	if (Steps > MaxSteps)
	{
		// What a frame cannot take goes: the steps beyond MaxSteps, not the part of a step still to come.
		Steps = FMath::Max(MaxSteps, 0);
		Pending = FMath::Fmod(Pending, Step);
	}
	else
	{
		Pending = FMath::Max(Pending - Steps * Step, 0.0);
	}
	Taken += Steps;
	return Steps;
}

double FDreamCityFixedStep::Alpha() const
{
	return Step > 0.0 ? FMath::Clamp(Pending / Step, 0.0, 1.0) : 0.0;
}

DEFINE_LOG_CATEGORY(LogDreamCityAgents);
DEFINE_STAT(STAT_DreamCityTraffic);
DEFINE_STAT(STAT_DreamCityTrafficSteps);
DEFINE_STAT(STAT_DreamCityTrafficNear);
DEFINE_STAT(STAT_DreamCityTrafficDraw);
DEFINE_STAT(STAT_DreamCityCrowd);
DEFINE_STAT(STAT_DreamCityCrowdSteps);
DEFINE_STAT(STAT_DreamCityCrowdNear);
DEFINE_STAT(STAT_DreamCityCrowdDraw);
DEFINE_STAT(STAT_DreamCityTrains);
DEFINE_STAT(STAT_DreamCityBehaviours);
DEFINE_STAT(STAT_DreamCityTrips);
DEFINE_STAT(STAT_DreamCityReactions);
DEFINE_STAT(STAT_DreamCityInteraction);
DEFINE_STAT(STAT_DreamCityInteractionFind);
DEFINE_STAT(STAT_DreamCityInteractionReady);
DEFINE_STAT(STAT_DreamCityInteractionRestore);
DEFINE_STAT(STAT_DreamCityPiecesChanged);
DEFINE_STAT(STAT_DreamCityPiecesPromoted);
DEFINE_STAT(STAT_DreamCityDoorsMoving);
DEFINE_STAT(STAT_DreamCityLampWrites);
DEFINE_STAT(STAT_DreamCitySpotsHeld);
DEFINE_STAT(STAT_DreamCityVehicles);
DEFINE_STAT(STAT_DreamCityPeople);
DEFINE_STAT(STAT_DreamCityPassengers);
DEFINE_STAT(STAT_DreamCityBrains);

namespace DreamCityAgentsPrivate
{
	struct FCached
	{
		int32 Revision = 0;
		FDreamCityAgentGraphs Graphs;
	};

	TMap<FObjectKey, FCached>& Cache()
	{
		static TMap<FObjectKey, FCached> Graphs;
		return Graphs;
	}
}

FDreamCityAgentGraphs DreamCity::Agents::GraphsOf(const UDreamCityData& City)
{
	using namespace DreamCityAgentsPrivate;
	check(IsInGameThread());
	TMap<FObjectKey, FCached>& Graphs = Cache();
	// Cities gone since: nothing will ask for theirs again.
	for (auto It = Graphs.CreateIterator(); It; ++It)
	{
		if (!It.Key().ResolveObjectPtr())
		{
			It.RemoveCurrent();
		}
	}
	FCached& Entry = Graphs.FindOrAdd(FObjectKey(&City));
	if (!Entry.Graphs.IsValid() || Entry.Revision != City.Revision)
	{
		Entry.Revision = City.Revision;
		Entry.Graphs.Lanes = MakeShared<const FDreamCityLaneGraph>(City.Traffic);
		// Where people do not step past onto a road.
		TArray<FVector> Barriers;
		for (const FDreamCityPoint& Point : City.Points)
		{
			if (Point.HasTag(DreamCity::PointTags::Barrier))
			{
				Barriers.Add(Point.Location);
			}
		}
		// The open ground people walk across: its parks, plazas and squares.
		TArray<FDreamCityOpenLot> OpenGround;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (Lot.Use == TEXT("Park") || Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Square"))
			{
				OpenGround.Add({ Lot.Polygon, Lot.BaseZ });
			}
		}
		Entry.Graphs.Walks = MakeShared<const FDreamCityWalkGraph>(City.Traffic, Barriers, OpenGround);
		Entry.Graphs.Crossings = MakeShared<const FDreamCityCrossings>(City.Traffic, *Entry.Graphs.Lanes, *Entry.Graphs.Walks);
		Entry.Graphs.Places = MakeShared<const FDreamCityPlaces>(City, *Entry.Graphs.Walks, *Entry.Graphs.Lanes);
	}
	return Entry.Graphs;
}

bool DreamCity::Agents::ChangedRange(const TConstArrayView<FTransform> Now, TArray<FTransform>& Sent, int32& OutFirst, int32& OutLast)
{
	OutFirst = INDEX_NONE;
	OutLast = INDEX_NONE;
	for (int32 Index = 0; Index < Now.Num(); ++Index)
	{
		const bool bSame = Index < Sent.Num() && Now[Index].GetTranslation() == Sent[Index].GetTranslation()
			&& Now[Index].GetRotation() == Sent[Index].GetRotation() && Now[Index].GetScale3D() == Sent[Index].GetScale3D();
		if (!bSame)
		{
			OutFirst = OutFirst == INDEX_NONE ? Index : OutFirst;
			OutLast = Index;
		}
	}
	Sent = TArray<FTransform>(Now.GetData(), Now.Num());
	return OutFirst != INDEX_NONE;
}

bool DreamCity::Agents::ChangedRange(const TConstArrayView<float> Now, TArray<float>& Sent, const int32 PerInstance, int32& OutFirst, int32& OutLast)
{
	OutFirst = INDEX_NONE;
	OutLast = INDEX_NONE;
	const int32 Per = FMath::Max(PerInstance, 1);
	for (int32 Index = 0; Index < Now.Num(); ++Index)
	{
		if (Index >= Sent.Num() || Now[Index] != Sent[Index])
		{
			OutFirst = OutFirst == INDEX_NONE ? Index / Per : OutFirst;
			OutLast = Index / Per;
		}
	}
	Sent = TArray<float>(Now.GetData(), Now.Num());
	return OutFirst != INDEX_NONE;
}

TArray<FDreamCityViewer> DreamCity::Agents::ViewersOf(const UWorld& World)
{
	TArray<FDreamCityViewer> Viewers;
	for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (!Controller || !Controller->IsLocalController())
		{
			continue;
		}
		FVector Location;
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Location, Rotation);
		const float FieldOfView = Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle() : 90.0f;
		FDreamCityViewer& Viewer = Viewers.AddDefaulted_GetRef();
		Viewer.Location = Location;
		Viewer.Forward = Rotation.Vector();
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(FieldOfView * 0.5);
	}
	return Viewers;
}

double DreamCity::Agents::NearestViewer(const FVector& Point, const TConstArrayView<FDreamCityViewer> Viewers)
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityViewer& Viewer : Viewers)
	{
		Nearest = FMath::Min(Nearest, FVector::Dist(Point, Viewer.Location));
	}
	return Nearest;
}

int32 DreamCity::Agents::StepEveryAt(const TConstArrayView<FDreamCityActiveArea> Areas, const FVector& Location)
{
	int32 Every = Areas.IsEmpty() ? 1 : MAX_int32;
	for (const FDreamCityActiveArea& Area : Areas)
	{
		if (FVector::DistSquared2D(Location, Area.Center) <= FMath::Square(Area.Radius))
		{
			return 1;
		}
		Every = FMath::Min(Every, FMath::Max(Area.OutsideEvery, 1));
	}
	return Every;
}

int32 DreamCity::Agents::StepEveryAt(const UWorld& World, const FVector& Location)
{
	const UDreamCityAgentsSubsystem* Agents = World.GetSubsystem<UDreamCityAgentsSubsystem>();
	return Agents ? StepEveryAt(Agents->GetActiveAreas(), Location) : 1;
}

bool DreamCity::Agents::IsSeen(const FVector& Point, const double Radius, const TConstArrayView<FDreamCityViewer> Viewers, const double MaxDistance)
{
	for (const FDreamCityViewer& Viewer : Viewers)
	{
		const FVector Towards = Point - Viewer.Location;
		const double Distance = Towards.Size();
		if (Distance > MaxDistance + Radius || Viewer.HalfFieldOfView <= 0.0)
		{
			continue;
		}
		if (Distance <= Radius)
		{
			return true;
		}
		// The angle off the way the viewer looks, less the angle the thing spans.
		const double Off = FMath::Acos(FMath::Clamp(FVector::DotProduct(Towards / Distance, Viewer.Forward.GetSafeNormal()), -1.0, 1.0));
		const double Spans = FMath::Asin(FMath::Min(Radius / Distance, 1.0));
		if (Off - Spans <= Viewer.HalfFieldOfView)
		{
			return true;
		}
	}
	return false;
}

void DreamCity::Agents::BlockedGround(const FDreamCityBlocker& Blocker, const double Height, const double Step, TArray<FDreamCityBlockedGround>& Out)
{
	const FDreamCityBlockerFootprint Lies = FootprintOf(Blocker);
	const FVector Across(-Lies.Along.Y, Lies.Along.X, 0.0);
	const double Spacing = FMath::Max(Step, 1.0);
	// A rectangle on the ground at FootZ, Middle and half as long as HalfU along U and HalfV along V: points in the middle of
	// cells of it about Spacing across, each reaching their corners; Kept, only those within where the box lies.
	const auto Fill = [&](const FVector& Middle, const FVector& U, const FVector& V, const double HalfU, const double HalfV, const double FootZ, const bool bKept)
	{
		const int32 AlongU = FMath::Max(1, FMath::CeilToInt32(2.0 * HalfU / Spacing));
		const int32 AlongV = FMath::Max(1, FMath::CeilToInt32(2.0 * HalfV / Spacing));
		const double CellU = 2.0 * HalfU / AlongU;
		const double CellV = 2.0 * HalfV / AlongV;
		const double Radius = 0.5 * FMath::Sqrt(CellU * CellU + CellV * CellV);
		for (int32 IndexU = 0; IndexU < AlongU; ++IndexU)
		{
			for (int32 IndexV = 0; IndexV < AlongV; ++IndexV)
			{
				FVector At = Middle + U * (-HalfU + CellU * (IndexU + 0.5)) + V * (-HalfV + CellV * (IndexV + 0.5));
				At.Z = FootZ;
				const FVector From = At - Lies.Middle;
				if (!bKept || (FMath::Abs(FVector::DotProduct(From, Lies.Along)) <= Lies.HalfLong + Radius * 0.5
					&& FMath::Abs(FVector::DotProduct(From, Across)) <= Lies.HalfWide + Radius * 0.5))
				{
					Out.Add({ At, Radius });
				}
			}
		}
	};
	TArray<FBox, TInlineAllocator<8>> Boxes;
	if (const UStaticMesh* Mesh = Blocker.Mesh.Get())
	{
		TArray<FBox> Read;
		FootprintBelow(*Mesh, Blocker.MeshWhere, Height, Read);
		Boxes.Append(Read);
	}
	if (Boxes.IsEmpty())
	{
		Fill(FVector(Lies.Middle.X, Lies.Middle.Y, Lies.FootZ), Lies.Along, Across, Lies.HalfLong, Lies.HalfWide, Lies.FootZ, false);
		return;
	}
	for (const FBox& Box : Boxes)
	{
		const FVector Extent = Box.GetExtent();
		Fill(Box.GetCenter(), FVector::XAxisVector, FVector::YAxisVector, Extent.X, Extent.Y, Box.Min.Z, true);
	}
}

FDreamCityBlockerFootprint DreamCity::Agents::FootprintOf(const FDreamCityBlocker& Blocker)
{
	// Each half axis as it lies, and how much of it runs across the ground.
	const FQuat Turn = Blocker.Where.GetRotation();
	const FVector Half = Blocker.HalfSize.GetAbs();
	const FVector Axes[3] = { Turn.GetAxisX() * Half.X, Turn.GetAxisY() * Half.Y, Turn.GetAxisZ() * Half.Z };
	int32 Longest = 0;
	for (int32 Axis = 1; Axis < 3; ++Axis)
	{
		if (FVector2D(Axes[Axis]).SizeSquared() > FVector2D(Axes[Longest]).SizeSquared())
		{
			Longest = Axis;
		}
	}
	FDreamCityBlockerFootprint Footprint;
	Footprint.Middle = Blocker.Where.GetLocation();
	const FVector Flat(Axes[Longest].X, Axes[Longest].Y, 0.0);
	Footprint.Along = Flat.IsNearlyZero() ? Turn.GetAxisX().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector) : Flat.GetSafeNormal();
	const FVector Across(-Footprint.Along.Y, Footprint.Along.X, 0.0);
	// The box's shadow straight down: as long and as wide as its axes reach each way between them.
	double Down = 0.0;
	for (const FVector& Axis : Axes)
	{
		Footprint.HalfLong += FMath::Abs(FVector::DotProduct(Axis, Footprint.Along));
		Footprint.HalfWide += FMath::Abs(FVector::DotProduct(Axis, Across));
		Down += FMath::Abs(Axis.Z);
	}
	Footprint.FootZ = Footprint.Middle.Z - Down;
	return Footprint;
}

void DreamCity::Agents::AssignTiers(const TConstArrayView<double> Distances, const TConstArrayView<FDreamCityTierRule> Rules, const TConstArrayView<uint8> Forced, TArray<uint8>& InOutTiers)
{
	const int32 Num = Distances.Num();
	TArray<uint8> Before = InOutTiers;
	Before.SetNumZeroed(Num);
	InOutTiers.Init(0, Num);
	TBitArray<> Placed(false, Num);

	struct FCandidate
	{
		int32 Agent = INDEX_NONE;
		double Distance = 0;
		bool bForced = false;
	};
	TArray<FCandidate> Candidates;
	for (int32 Tier = Rules.Num(); Tier >= 1; --Tier)
	{
		const FDreamCityTierRule& Rule = Rules[Tier - 1];
		const double Leave = FMath::Max(Rule.Leave, Rule.Enter);
		Candidates.Reset();
		for (int32 Agent = 0; Agent < Num; ++Agent)
		{
			if (Placed[Agent] || Distances[Agent] == TNumericLimits<double>::Max())
			{
				continue;
			}
			const bool bForced = Forced.IsValidIndex(Agent) && Forced[Agent] >= Tier;
			if (bForced || Distances[Agent] <= (Before[Agent] >= Tier ? Leave : Rule.Enter))
			{
				Candidates.Add({ Agent, Distances[Agent], bForced });
			}
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			if (A.bForced != B.bForced)
			{
				return A.bForced;
			}
			return A.Distance != B.Distance ? A.Distance < B.Distance : A.Agent < B.Agent;
		});
		int32 Taken = 0;
		for (const FCandidate& Candidate : Candidates)
		{
			if (!Candidate.bForced && Taken >= Rule.Budget)
			{
				break;
			}
			InOutTiers[Candidate.Agent] = uint8(Tier);
			Placed[Candidate.Agent] = true;
			++Taken;
		}
	}
}
