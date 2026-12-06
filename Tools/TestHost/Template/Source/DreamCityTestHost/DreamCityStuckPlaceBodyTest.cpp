// Copyright DreamMoon. All Rights Reserved.

// Play in the editor on TokyoDay: an ambulance -- the game's patrol car, a Chaos vehicle -- sent to the place on Chuo-dori where
// the rules before had one pulling over stop short and stick (lane 1543, its front at 1800, where they had it at 1650), the
// view kept near enough that it comes there a body of its own. Whether it stands there, and was a body as it did. Needs the
// host's map and cars, so it lives here (DreamCityHost.*).

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace DreamCityStuckPlaceBodyTest
{
	const TCHAR* const Map = TEXT("/Game/DreamCity/TokyoDay_Map");
	const TCHAR* const CarClass = TEXT("/Game/Vehicles/Family01/BP_Veh_Family01.BP_Veh_Family01_C");
	const TCHAR* const CarMesh = TEXT("/Game/Vehicles/Family01/SM_Veh_Family01.SM_Veh_Family01");
	const TCHAR* const AmbulanceClass = TEXT("/Game/Vehicles/Patrol01/BP_Veh_Patrol01.BP_Veh_Patrol01_C");
	const TCHAR* const AmbulanceMesh = TEXT("/Game/Vehicles/Patrol01/SM_Veh_Patrol01.SM_Veh_Patrol01");

	/** The place: the lane and how far along it its front should stand; and where the rules before stopped it. */
	constexpr int32 Lane = 1543;
	constexpr double Place = 1800.0;
	constexpr double OldPlace = 1650.0;

	/** How near its front stands to the place for it to have stood there, cm; how long it is let take, on the traffic's clock
	 *  and on the machine's, s. */
	constexpr double StandsWithin = 60.0;
	constexpr double TrafficLongest = 300.0;
	constexpr double WallLongest = 900.0;

	/** Where the view is kept: to the side of the place and above it, cm. */
	constexpr double ViewAside = 1200.0;
	constexpr double ViewUp = 600.0;

	struct FRun
	{
		TWeakObjectPtr<UDreamCityTrafficComponent> Traffic;
		int32 Number = INDEX_NONE;
		double SentAt = -1.0;
		bool bSentTried = false;

		/** Where it was sent to pull over, as the traffic told it. */
		int32 PullTrack = INDEX_NONE;
		double PullAt = 0.0;

		/** The play's frames and their steps of time: how many, the shortest, the longest, in all. */
		int32 Frames = 0;
		double ShortestFrame = TNumericLimits<double>::Max();
		double LongestFrame = 0.0;
		double FramesTime = 0.0;

		/** How long it was a body and how far it went as one, cm; when it first was; how near the view came to it at least. */
		double AsBody = 0.0;
		double BodyWent = 0.0;
		TOptional<FVector> BodyFrom;
		double BodyFirstAt = -1.0;
		double NearestView = TNumericLimits<double>::Max();
		double LeastUp = 1.0;

		/** When it stood at its place, on the traffic's clock since it was sent; how far its front was from the place; whether it
		 *  was a body then; and for how long it has stood. */
		double StoodAt = -1.0;
		double StoodOff = 0.0;
		bool bBodyWhenStood = false;
		double StoodFor = 0.0;

		/** Where it was last, as the traffic has it. */
		int32 LastTrack = INDEX_NONE;
		double LastDistance = 0.0;
		double LastSpeed = 0.0;

		double NextNote = 0.0;
		bool bGone = false;
		double LastAt = -1.0;
	};

	UDreamCityTrafficComponent* TrafficOf(UWorld& World)
	{
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (UDreamCityTrafficComponent* Traffic = It->FindComponentByClass<UDreamCityTrafficComponent>())
			{
				return Traffic;
			}
		}
		return nullptr;
	}

	FDreamCityVehicleType TypeOf(UStaticMesh* Mesh, UClass* Actor, const EDreamCityDuty Duty, const float Weight)
	{
		FDreamCityVehicleType Type;
		Type.Mesh = Mesh;
		Type.Actor = Actor;
		Type.Duty = Duty;
		Type.Weight = Weight;
		return Type;
	}
}

/** Sends the ambulance once the play's traffic has run a while, keeps the view by its place, and follows what it does. */
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDreamCityStuckPlaceBodyRun, DreamCityStuckPlaceBodyTest::FRun*, Run, FAutomationTestBase*, Test);
bool FDreamCityStuckPlaceBodyRun::Update()
{
	using namespace DreamCityStuckPlaceBodyTest;
	UWorld* Play = GEditor ? GEditor->PlayWorld.Get() : nullptr;
	const double Wall = FPlatformTime::Seconds() - StartTime;
	if (Wall > WallLongest)
	{
		Test->AddError(FString::Printf(TEXT("not done within %.0f s on the machine's clock"), WallLongest));
		return true;
	}
	APlayerController* Player = Play ? Play->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	UDreamCityTrafficComponent* Traffic = Play ? TrafficOf(*Play) : nullptr;
	const FDreamCityVehicleSim* Sim = Traffic ? Traffic->GetSim() : nullptr;
	if (!Pawn || !Sim)
	{
		return false;
	}
	Run->Traffic = Traffic;
	// By the play world's own clock: a world not ticking keeps its last step, which counted each frame would be time not played.
	const double Step = Run->LastAt < 0.0 ? 0.0 : Play->GetTimeSeconds() - Run->LastAt;
	Run->LastAt = Play->GetTimeSeconds();
	++Run->Frames;
	Run->ShortestFrame = Step > 0.0 ? FMath::Min(Run->ShortestFrame, Step) : Run->ShortestFrame;
	Run->LongestFrame = FMath::Max(Run->LongestFrame, Step);
	Run->FramesTime += Step;

	// The view by the place, looking at it.
	FVector Along;
	const FVector At = Sim->GetGraph().PointAt(Lane, Place, &Along);
	const FVector Aside = FVector(-Along.Y, Along.X, 0.0).GetSafeNormal();
	const FVector View = At + Aside * ViewAside + FVector(0.0, 0.0, ViewUp);
	Pawn->SetActorLocation(View, false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetControlRotation((At - View).Rotation());

	const double Now = Sim->GetTime();
	if (!Run->bSentTried)
	{
		// Two seconds of the traffic first, as the game has it running before anything is sent.
		if (Now < 2.0)
		{
			return false;
		}
		Run->bSentTried = true;
		Run->Number = Traffic->Dispatch(EDreamCityDuty::Emergency, At, 30.0f);
		Run->SentAt = Now;
		Test->AddInfo(FString::Printf(TEXT("sent to (%.0f, %.0f, %.0f), the front of lane %d at %.0f: number %d, at %.2f s of the traffic, frame %d"), At.X, At.Y, At.Z, Lane, Place,
			Run->Number, Now, Run->Frames));
		if (Run->Number == INDEX_NONE)
		{
			Test->AddError(TEXT("no ambulance sent"));
			return true;
		}
		return false;
	}

	int32 Slot = INDEX_NONE;
	Sim->GetVehicles().ForEach([&](const int32 Each, const FDreamCityVehicle& Vehicle) { Slot = int32(Vehicle.Number) == Run->Number ? Each : Slot; });
	if (Slot == INDEX_NONE)
	{
		Run->bGone = true;
		Test->AddError(FString::Printf(TEXT("the ambulance gone from the traffic at %.2f s after it was sent"), Now - Run->SentAt));
		return true;
	}
	const FDreamCityVehicle& It = Sim->GetVehicles()[Slot];
	if (Run->PullTrack == INDEX_NONE && It.Orders.PullOver.Track != INDEX_NONE)
	{
		Run->PullTrack = It.Orders.PullOver.Track;
		Run->PullAt = It.Orders.PullOver.Distance;
		Test->AddInfo(FString::Printf(TEXT("told to pull over on lane %d at %.1f, %.2f s after it was sent"), Run->PullTrack, Run->PullAt, Now - Run->SentAt));
	}
	Run->LastTrack = It.Place.Track;
	Run->LastDistance = It.Place.Distance;
	Run->LastSpeed = It.Speed;
	const FVector Middle = Sim->TransformOf(Slot, 1.0).GetLocation();
	const double ToView = FVector::Dist(Middle, View);
	Run->NearestView = FMath::Min(Run->NearestView, ToView);
	const EDreamCityVehicleMode Mode = Traffic->GetVehicleMode(Slot);
	const AActor* Actor = Traffic->GetVehicleActor(Slot);
	const bool bBody = Mode == EDreamCityVehicleMode::Physics && Actor;
	if (bBody)
	{
		Run->AsBody += Step;
		if (!Run->BodyFrom.IsSet())
		{
			Run->BodyFrom = Actor->GetActorLocation();
			Run->BodyFirstAt = Now - Run->SentAt;
		}
		Run->BodyWent = FMath::Max(Run->BodyWent, FVector::Dist2D(Actor->GetActorLocation(), Run->BodyFrom.GetValue()));
		Run->LeastUp = FMath::Min(Run->LeastUp, Actor->GetActorUpVector().Z);
	}
	if (Now >= Run->NextNote)
	{
		Run->NextNote = Now + 5.0;
		const TArray<FDreamCityViewer>& Viewers = UDreamCityAgentsSubsystem::Get(Play)->GetViewers();
		const double Seen = Viewers.IsEmpty() ? -1.0 : FVector::Dist(Viewers[0].Location, Middle);
		Test->AddInfo(FString::Printf(TEXT("%.1f s after sent: lane %d at %.0f, %.0f cm/s, pull stage %d, mode %d%s, external %d, %.0f m from the view (%d viewers, the first %.0f m), frame step %.3f s"),
			Now - Run->SentAt, It.Place.Track, It.Place.Distance, It.Speed, int32(It.PullStage), int32(Mode), Actor ? TEXT(" an actor") : TEXT(""), It.bExternal, ToView / 100.0,
			Viewers.Num(), Seen / 100.0, Step));
	}
	const bool bStanding = It.PullStage == EDreamCityPullStage::Standing && It.Speed < 10.0;
	if (bStanding)
	{
		if (Run->StoodAt < 0.0)
		{
			Run->StoodAt = Now - Run->SentAt;
			Run->StoodOff = It.Place.Track == Run->PullTrack ? FMath::Abs(It.Place.Distance - Run->PullAt) : TNumericLimits<double>::Max();
			Run->bBodyWhenStood = bBody;
		}
		Run->StoodFor += Step;
	}
	return (Run->StoodAt >= 0.0 && Run->StoodFor >= 2.0) || Now - Run->SentAt > TrafficLongest;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDreamCityStuckPlaceBodyCheck, DreamCityStuckPlaceBodyTest::FRun*, Run, FAutomationTestBase*, Test);
bool FDreamCityStuckPlaceBodyCheck::Update()
{
	using namespace DreamCityStuckPlaceBodyTest;
	Test->AddInfo(FString::Printf(TEXT("%d frames, a step of %.3f to %.3f s, %.1f s in all; told to pull over on lane %d at %.1f; a body %.1f s from %.1f s after sent, went %.1f m as one, upright %.2f at worst, the view %.1f m from it at nearest; ")
		TEXT("stood %.1f s after sent, its front %.1f cm from the place, a body then %d; last on lane %d at %.1f, %.0f cm/s"),
		Run->Frames, Run->ShortestFrame, Run->LongestFrame, Run->FramesTime, Run->PullTrack, Run->PullAt, Run->AsBody, Run->BodyFirstAt, Run->BodyWent / 100.0, Run->LeastUp,
		Run->NearestView / 100.0, Run->StoodAt, Run->StoodOff, Run->bBodyWhenStood, Run->LastTrack, Run->LastDistance, Run->LastSpeed));
	if (Run->Number != INDEX_NONE && !Run->bGone)
	{
		Test->TestTrue(FString::Printf(TEXT("sent to the place the rules before stuck short of: lane %d at %.1f"), Run->PullTrack, Run->PullAt),
			Run->PullTrack == Lane && FMath::Abs(Run->PullAt - Place) < 50.0);
		Test->TestTrue(FString::Printf(TEXT("a body of its own as it came there: %.1f s, %.1f m"), Run->AsBody, Run->BodyWent / 100.0), Run->AsBody > 2.0 && Run->BodyWent > 300.0);
		Test->TestTrue(FString::Printf(TEXT("stood there within %.0f s: %.1f s, its front %.1f cm off, not at %.0f where it once stuck"), TrafficLongest, Run->StoodAt, Run->StoodOff, OldPlace),
			Run->StoodAt >= 0.0 && Run->StoodOff <= StandsWithin);
		Test->TestTrue(TEXT("a body as it stood"), Run->bBodyWhenStood);
		Test->TestTrue(FString::Printf(TEXT("on its wheels: upright %.2f at worst"), Run->LeastUp), Run->LeastUp > 0.9);
	}
	delete Run;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStuckPlaceBodyTest, "DreamCityHost.PlayInEditor.AnAmbulanceWithABodySentWhereOneOnceStuckStandsThere",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStuckPlaceBodyTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityStuckPlaceBodyTest;
	UClass* Car = LoadObject<UClass>(nullptr, CarClass, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* CarShape = LoadObject<UStaticMesh>(nullptr, CarMesh, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UClass* Ambulance = LoadObject<UClass>(nullptr, AmbulanceClass, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* AmbulanceShape = LoadObject<UStaticMesh>(nullptr, AmbulanceMesh, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Car || !CarShape || !Ambulance || !AmbulanceShape || !FPackageName::DoesPackageExist(Map))
	{
		AddInfo(TEXT("this host has not the family car and the patrol car the vehicle tool makes (/Game/Vehicles), or TokyoDay's map: nothing to send"));
		return true;
	}
	if (!GEditor || !UEditorLoadingAndSavingUtils::LoadMap(Map))
	{
		AddError(TEXT("TokyoDay's map did not open"));
		return false;
	}
	UWorld* Editing = GEditor->GetEditorWorldContext().World();
	int32 Cities = 0;
	for (TActorIterator<ADreamCityActor> It(Editing); It; ++It)
	{
		++Cities;
		UDreamCityTrafficComponent* Traffic = It->FindComponentByClass<UDreamCityTrafficComponent>();
		if (!Traffic)
		{
			Traffic = NewObject<UDreamCityTrafficComponent>(*It, TEXT("PlayTraffic"));
			Traffic->SetupAttachment(It->GetRootComponent());
			It->AddInstanceComponent(Traffic);
			Traffic->RegisterComponent();
		}
		// As the game has it: family cars about, the patrol car standing in for the ambulance, sent only when told.
		Traffic->Vehicles = { TypeOf(CarShape, Car, EDreamCityDuty::None, 3.0f), TypeOf(AmbulanceShape, Ambulance, EDreamCityDuty::Emergency, 0.0f) };
		Traffic->EmergencyEvery = 0.0f;
		AddInfo(FString::Printf(TEXT("traffic: bodies within %.0f cm, %d at most; actors within %.0f cm"), Traffic->PhysicsRadius, Traffic->MaxBodies, Traffic->ActorRadius));
	}
	if (!TestEqual(TEXT("one city in the map"), Cities, 1))
	{
		return false;
	}
	FRun* Run = new FRun();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityStuckPlaceBodyRun(Run, this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityStuckPlaceBodyCheck(Run, this));
	return true;
}

#endif
