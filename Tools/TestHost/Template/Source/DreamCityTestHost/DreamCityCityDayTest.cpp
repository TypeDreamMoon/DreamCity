// Copyright DreamMoon. All Rights Reserved.

// The interaction steps of v3's "a city's day" demo, headless, as each whole check of a host runs its tests: a player sits on
// an empty seat, a bin kicked over, a lamp knocked down by something going as fast as a car -- its light out -- a carton
// carried 4 m and put down, an open shop's door opened at noon; then saved, a new round begun, and loaded -- all of it as it
// was. On TokyoDay (DREAMCITY_CITYDAY_CITY names another), its pieces about the crossing of Chuo-dori and Showa-dori as its demo
// route has them; on another city the first of each kind it has. Not run where the city is not in the host: it is in the main
// host's and the town line's alone.

#include "Components/SceneComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsState.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityNight.h"
#include "DreamCityPieceActor.h"
#include "DreamCityPieceStates.h"
#include "DreamCitySpots.h"
#include "DreamCityKit.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityDayTest
{
	const TCHAR* const TokyoDay = TEXT("/Game/DreamCity/TokyoDay.TokyoDay");

	/** Where each step's piece is on TokyoDay's demo route (the town line's city-day-tokyoday.ps1, its step-2 bake), cm: the
	 *  nearest of its kind to it, within 3 m, is taken. */
	struct FRoute
	{
		TOptional<FVector> Seat, Bin, Lamp, Carton, Door;
	};

	FRoute RouteOf(const FString& City)
	{
		FRoute Route;
		if (City == TokyoDay)
		{
			Route.Seat = FVector(1872.0, -1220.0, 15.0);
			Route.Bin = FVector(790.0, 2298.0, 15.0);
			Route.Lamp = FVector(762.0, -2250.0, 15.0);
			Route.Carton = FVector(-1057.0, -1807.0, 15.0);
			Route.Door = FVector(1116.0, -1520.0, 100.0);
		}
		return Route;
	}

	/** A world played, as a game's: its physics simulated, its agents' clock running, a floor at 0 under the whole of Area --
	 *  the ground a game's map has, there being no map. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const FBox& Area)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			const FVector Middle = Area.IsValid ? Area.GetCenter() : FVector::ZeroVector;
			const FVector Size = Area.IsValid ? Area.GetSize() + FVector(20000.0) : FVector(40000.0);
			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(Middle.X, Middle.Y, -50.0), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(Size.X / 100.0, Size.Y / 100.0, 1.0));
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FPlayed()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				World->Tick(LEVELTICK_All, 1.0f / 60.0f);
				// A frame of its own each: what the physics and the components' ticks go by.
				++GFrameCounter;
			}
		}
	};

	/** The items of City that Keep keeps, nearest Near first where it is given and within 3 m of it, else in the order they are kept. */
	TArray<int32> ItemsOf(const UDreamCityData& City, const TOptional<FVector>& Near, TFunctionRef<bool(int32 Item)> Keep)
	{
		const FDreamCityInteractionItems& Items = City.Interaction.Items;
		TArray<int32> Out;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			if ((!Near.IsSet() || FVector2D::Distance(FVector2D(FVector(Items.Locations[Item])), FVector2D(Near.GetValue())) <= 300.0) && Keep(Item))
			{
				Out.Add(Item);
			}
		}
		if (Near.IsSet())
		{
			Out.Sort([&Items, &Near](const int32 A, const int32 B)
			{
				return FVector::DistSquared(FVector(Items.Locations[A]), Near.GetValue()) < FVector::DistSquared(FVector(Items.Locations[B]), Near.GetValue());
			});
		}
		return Out;
	}

	/** The light of an item's own, where it has one (a lamp's). */
	FDreamCityId LightOf(const UDreamCityData& City, const int32 Item)
	{
		const FDreamCityInteractionItems& Items = City.Interaction.Items;
		if (Items.FirstLinks[Item] == INDEX_NONE)
		{
			return FDreamCityId();
		}
		for (int32 Link = Items.FirstLinks[Item]; Link < Items.FirstLinks[Item] + Items.LinkCounts[Item]; ++Link)
		{
			const FDreamCityPoint* Point = City.Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == Items.Links[Link]; });
			if (Point && Point->HasTag(DreamCity::PointTags::Light))
			{
				return Point->Id;
			}
		}
		return FDreamCityId();
	}

	/** How an item's body goes now, where it has one: where, how fast, turning, awake and simulated. */
	FString BodyNow(const UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const int32 Item)
	{
		const ADreamCityPieceActor* Actor = Item != INDEX_NONE ? Interaction.FindPromoted(City, City.Interaction.Items.Pieces[Item]) : nullptr;
		if (!Actor || !Actor->Body)
		{
			return TEXT("no body");
		}
		const UStaticMeshComponent& Body = *Actor->Body;
		const FVector At = Body.GetComponentLocation() - FVector(City.Interaction.Items.Locations[Item]);
		return FString::Printf(TEXT("%.0f cm from where it stood (%.0f, %.0f, %.0f), going %.0f cm/s, turning %.0f deg/s, %s, %s, %s"), At.Size(), At.X, At.Y, At.Z,
			Body.GetPhysicsLinearVelocity().Size(), Body.GetPhysicsAngularVelocityInDegrees().Size(), Body.RigidBodyIsAwake() ? TEXT("awake") : TEXT("asleep"),
			Body.IsSimulatingPhysics() ? TEXT("simulated") : TEXT("not simulated"), Actor->IsLoose() ? TEXT("loose") : TEXT("not loose"));
	}

	/** The way an item has room to fall: of eight ways round, +Y first, the first in which its box, from a fifth of its height
	 *  up, swept a metre meets nothing it does not start in; +Y where none has room. */
	FVector RoomToFall(const UWorld& World, const UDreamCityData& City, const int32 Item)
	{
		const FBox Box = DreamCity::Interaction::WorldBox(City.Interaction, Item);
		if (!Box.IsValid)
		{
			return FVector(0.0, 1.0, 0.0);
		}
		const FVector Extent = Box.GetExtent();
		const FVector From = Box.GetCenter() + FVector(0.0, 0.0, Extent.Z * 0.2);
		const FCollisionShape Shape = FCollisionShape::MakeBox(Extent * FVector(0.9, 0.9, 0.6));
		const FCollisionQueryParams Params(TEXT("DreamCityCityDayRoomToFall"), false);
		for (const double Degrees : { 90.0, 270.0, 0.0, 180.0, 45.0, 135.0, 225.0, 315.0 })
		{
			const FVector Way(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)), 0.0);
			TArray<FHitResult> Hits;
			World.SweepMultiByObjectType(Hits, From, From + Way * 100.0, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Shape, Params);
			if (!Hits.ContainsByPredicate([](const FHitResult& Hit) { return !Hit.bStartPenetrating; }))
			{
				return Way;
			}
		}
		return FVector(0.0, 1.0, 0.0);
	}

	FVector WhereNow(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const int32 Item)
	{
		const FDreamCityPieceState* State = Interaction.PieceStateOf(City, City.Interaction.Items.Pieces[Item]);
		return State && State->Where == EDreamCityPieceWhere::Moved ? State->Transform.GetLocation() : FVector(City.Interaction.Items.Locations[Item]);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostCityDayTest, "DreamCityHost.CityDay.TheDemosInteractionStepsAndASaveTakenBack",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityHostCityDayTest::RunTest(const FString& Parameters)
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_CITYDAY_CITY"));
		const FString Path = Named.IsEmpty() ? FString(TokyoDay) : (Named.Contains(TEXT(".")) ? Named : Named + TEXT(".") + FPaths::GetBaseFilename(Named));
		UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!City)
		{
			AddInfo(FString::Printf(TEXT("no %s in this host: not run"), *Path));
			return true;
		}
		const FRoute Route = RouteOf(Path);
		FBox Area(ForceInit);
		for (const FVector3f& Each : City->Interaction.Items.Locations)
		{
			Area += FVector(Each);
		}
		FPlayed Played(Area);
		ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
		Actor->City = City;
		Actor->Redraw();
		// What a game keeps a city's pieces over a save with.
		UDreamCityInteractionComponent* Kept = NewObject<UDreamCityInteractionComponent>(Actor, TEXT("DreamCityCityDayKept"));
		Kept->City = City;
		Kept->RegisterComponent();
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(Played.World);
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Played.World);
		if (!TestTrue(TEXT("the world's interaction and agents"), Interaction && Agents))
		{
			return false;
		}
		Agents->HoldHourOfDay(12.0f);
		Played.Tick(0.5);
		const FDreamCityInteractionItems& Items = City->Interaction.Items;
		using namespace DreamCity::Interaction::ItemFlags;
		const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
		const auto Say = [this](const FString& Line)
		{
			AddInfo(Line);
			UE_LOG(LogTemp, Display, TEXT("CityDay: %s"), *Line);
		};

		// 1. A player sits on an empty seat.
		FDreamCitySpotRef Seat;
		{
			FDreamCitySpotSearch Search;
			Search.Query.Location = Route.Seat.Get(FVector(Items.Locations.IsEmpty() ? FVector3f::ZeroVector : Items.Locations[0]));
			Search.Query.Radius = Route.Seat.IsSet() ? 300.0 : 1.0e7;
			Search.Query.Kinds = { TEXT("seat") };
			Search.Query.Max = 1;
			Search.City = City;
			Search.User = Player;
			TArray<FDreamCityFoundSpot> Found;
			Interaction->FindSpots(Search, Found);
			Seat = Found.IsEmpty() ? FDreamCitySpotRef() : Found[0].Ref;
		}
		const bool bSat = Seat.IsValid() && Interaction->Occupy(Seat, Player);
		const FDreamCityOccupant* Sitter = Seat.IsValid() ? Interaction->FindHolder(Seat) : nullptr;
		TestTrue(TEXT("sat on an empty seat"), bSat && Sitter && Sitter->User == Player && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);
		Say(FString::Printf(TEXT("seat %s: %s"), *Seat.ToString(), bSat ? TEXT("sat on, in use") : TEXT("none to sit on")));

		// 2. A bin kicked over: the first that reacts and is no lamp, door or carton, the way it has room to fall -- what stands
		// round it stops it, as it should, a direction post a metre off the way it is kicked.
		int32 Bin = INDEX_NONE;
		bool bBinReady = false;
		for (const int32 Item : ItemsOf(*City, Route.Bin, [&](const int32 Each)
			{ return (Items.Flags[Each] & Reacts) && !(Items.Flags[Each] & (Door | Carried)) && !LightOf(*City, Each).IsValid(); }))
		{
			const bool bReady = Interaction->FindPromoted(*City, Items.Pieces[Item]) != nullptr;
			const FVector Way = RoomToFall(*Played.World, *City, Item);
			if (Interaction->Kick(*City, Items.Pieces[Item], Way * 400.0 + FVector(0.0, 0.0, 150.0)))
			{
				Bin = Item;
				bBinReady = bReady;
				break;
			}
		}
		// How its body goes as it is kicked, and a second on (below): a kick that does not move it says why.
		const FString BinKicked = BodyNow(*Interaction, *City, Bin);
		FString BinASecondOn = TEXT("not looked at");
		// 3. A lamp knocked down by something going 15 m/s: its light out.
		int32 Lamp = INDEX_NONE;
		FDreamCityId Light;
		for (const int32 Item : ItemsOf(*City, Route.Lamp, [&](const int32 Each) { return (Items.Flags[Each] & Reacts) && LightOf(*City, Each).IsValid(); }))
		{
			if (Interaction->Knock(*City, Items.Pieces[Item], FVector(0.0, -1500.0, 0.0)))
			{
				Lamp = Item;
				Light = LightOf(*City, Item);
				break;
			}
		}
		const bool bLightOut = Lamp != INDEX_NONE && Actor->Night && Actor->Night->IsPointOff(Light);
		// Both come to rest.
		for (int32 Second = 0; Second < 20 && Interaction->NumPromoted() > 0; ++Second)
		{
			Played.Tick(1.0);
			if (Second == 0)
			{
				BinASecondOn = BodyNow(*Interaction, *City, Bin);
			}
		}
		// Kicked over -- fallen, or gone 30 cm and more -- and come to rest where it lies.
		const FDreamCityPieceState* Lies = Bin != INDEX_NONE ? Interaction->PieceStateOf(*City, Items.Pieces[Bin]) : nullptr;
		const double Kicked = Bin != INDEX_NONE ? FVector::Dist(WhereNow(*Interaction, *City, Bin), FVector(Items.Locations[Bin])) : 0.0;
		const bool bFallen = Lies && (Lies->Off & DreamCity::Interaction::PieceOff::Knocked);
		TestTrue(TEXT("a bin kicked over"), Lies && Lies->Where == EDreamCityPieceWhere::Moved && (bFallen || Kicked > 30.0));
		Say(FString::Printf(TEXT("bin %d: kicked %.0f cm, %s, %s; %d pieces with a body still"), Bin, Kicked,
			!Lies ? TEXT("nothing of it changed") : Lies->Where == EDreamCityPieceWhere::Moved ? TEXT("lying where it came to rest") : TEXT("not moved"),
			bFallen ? TEXT("fallen") : TEXT("upright"), Interaction->NumPromoted()));
		Say(FString::Printf(TEXT("bin %d's body: %s before it was kicked; as kicked %s; a second on %s"), Bin, bBinReady ? TEXT("made ready") : TEXT("none"), *BinKicked,
			*BinASecondOn));
		const FDreamCityPieceState* Down = Lamp != INDEX_NONE ? Interaction->PieceStateOf(*City, Items.Pieces[Lamp]) : nullptr;
		TestTrue(TEXT("a lamp knocked down, its light out"), bLightOut && Actor->Night->IsPointOff(Light));
		Say(FString::Printf(TEXT("lamp %d: knocked, light %s, %s"), Lamp, bLightOut ? TEXT("out") : TEXT("on"),
			!Down ? TEXT("still going") : (Down->Off & DreamCity::Interaction::PieceOff::Knocked) ? TEXT("lying down") : TEXT("come to rest upright")));

		// 4. A carton carried 4 m and put down there.
		int32 Carton = INDEX_NONE;
		FVector PutAt = FVector::ZeroVector;
		const TArray<int32> Cartons = ItemsOf(*City, Route.Carton, [&](const int32 Each) { return (Items.Flags[Each] & Carried) != 0; });
		if (!Cartons.IsEmpty())
		{
			Carton = Cartons[0];
			AActor* Hands = Played.World->SpawnActor<AActor>();
			USceneComponent* Hand = NewObject<USceneComponent>(Hands, TEXT("Hand"));
			Hands->SetRootComponent(Hand);
			Hand->RegisterComponent();
			Hands->SetActorLocation(FVector(Items.Locations[Carton]) + FVector(0.0, 0.0, 100.0));
			const bool bTaken = Interaction->Carry(*City, Items.Pieces[Carton], Player, Hand);
			Played.Tick(0.2);
			PutAt = FVector(Items.Locations[Carton]) + FVector(0.0, -400.0, 0.0);
			const bool bPut = bTaken && Interaction->Drop(*City, Items.Pieces[Carton], Interaction->DownAt(*City, Items.Pieces[Carton], PutAt, 0.0, Hands));
			Played.Tick(0.2);
			const double Off = FVector2D::Distance(FVector2D(WhereNow(*Interaction, *City, Carton)), FVector2D(PutAt));
			TestTrue(TEXT("a carton carried and put down 4 m off"), bPut && Off < 50.0);
			Say(FString::Printf(TEXT("carton %d: %s, %.0f cm from where it was put down"), Carton, bPut ? TEXT("carried and put down") : TEXT("not carried"), Off));
		}
		else
		{
			AddError(TEXT("no carton to carry"));
		}

		// 5. An open shop's door opened at noon.
		int32 ShopDoor = INDEX_NONE;
		for (const int32 Item : ItemsOf(*City, Route.Door, [&](const int32 Each)
			{
				const FDreamCityKitDoor* Block = (Items.Flags[Each] & Door) ? Interaction->DoorBlockOf(*City, Each) : nullptr;
				return Block && Block->Kind != EDreamCityDoorOpening::Pass;
			}))
		{
			if (Interaction->OpenDoor(*City, Item, Player, EDreamCityDoorSide::Outside))
			{
				ShopDoor = Item;
				break;
			}
		}
		Played.Tick(1.5);
		const float Open = ShopDoor != INDEX_NONE ? Interaction->DoorOpenOf(*City, ShopDoor) : 0.0f;
		TestTrue(TEXT("a shop's door opened"), FMath::Abs(Open) > 0.5f);
		Say(FString::Printf(TEXT("door %d: open %.2f"), ShopDoor, Open));

		// 6. Saved, a new round begun -- all of it put back -- and loaded: all of it as it was.
		const FVector BinWas = Bin != INDEX_NONE ? WhereNow(*Interaction, *City, Bin) : FVector::ZeroVector;
		const FVector CartonWas = Carton != INDEX_NONE ? WhereNow(*Interaction, *City, Carton) : FVector::ZeroVector;
		// The door as open as it stands as it is saved: a door that shuts of itself its Close seconds after is open a while yet.
		const float OpenSaved = ShopDoor != INDEX_NONE ? Interaction->DoorOpenOf(*City, ShopDoor) : 0.0f;
		const FDreamCityAgentsState Saved = Agents->CaptureState();
		Interaction->RestoreAll();
		Played.Tick(0.2);
		const bool bRoundBack = (Lamp == INDEX_NONE || !Actor->Night->IsPointOff(Light))
			&& (Carton == INDEX_NONE || FVector::Dist(WhereNow(*Interaction, *City, Carton), FVector(Items.Locations[Carton])) < 1.0);
		TestTrue(TEXT("a new round: the lamp lit again, the carton back"), bRoundBack);
		Agents->RestoreState(Saved);
		Played.Tick(0.1);
		const FDreamCityOccupant* SitterAfter = Seat.IsValid() ? Interaction->FindHolder(Seat) : nullptr;
		const bool bSeat = !bSat || (SitterAfter && SitterAfter->User == Player);
		const bool bLamp = Lamp == INDEX_NONE || Actor->Night->IsPointOff(Light);
		const double BinOff = Bin != INDEX_NONE ? FVector::Dist(WhereNow(*Interaction, *City, Bin), BinWas) : 0.0;
		const double CartonOff = Carton != INDEX_NONE ? FVector::Dist(WhereNow(*Interaction, *City, Carton), CartonWas) : 0.0;
		const float OpenAfter = ShopDoor != INDEX_NONE ? Interaction->DoorOpenOf(*City, ShopDoor) : 0.0f;
		TestTrue(TEXT("loaded: the seat theirs still"), bSeat);
		TestTrue(TEXT("loaded: the lamp down, its light out"), bLamp);
		TestTrue(TEXT("loaded: the bin where it lay"), BinOff < 1.0);
		TestTrue(TEXT("loaded: the carton where it was put"), CartonOff < 1.0);
		TestTrue(TEXT("loaded: the door as open as it was saved"), FMath::Abs(OpenSaved) > 0.5f && FMath::IsNearlyEqual(OpenAfter, OpenSaved, 0.1f));
		Say(FString::Printf(TEXT("saved and loaded: seat %s, lamp %s, bin %.1f cm off, carton %.1f cm off, door open %.2f (%.2f as saved)"),
			bSeat ? TEXT("theirs") : TEXT("lost"), bLamp ? TEXT("down") : TEXT("lit"), BinOff, CartonOff, OpenAfter, OpenSaved));
		return true;
	}
}

#endif
