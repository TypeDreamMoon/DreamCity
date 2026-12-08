// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityQuerySubsystem.h"

#include "Algo/AllOf.h"
#include "Containers/Ticker.h"
#include "DreamCityActor.h"
#include "DreamCityAddresses.h"
#include "DreamCityAgents.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityRegionState.h"
#include "DreamCityWhereIndex.h"
#include "DreamCityZonesSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

FString FDreamCityPlaceInfo::ToString() const
{
	if (!bInCity)
	{
		return TEXT("in no city");
	}
	FString Out = FString::Printf(TEXT("city %s"), *City);
	Out += FString::Printf(TEXT("\ndistrict %s"), !District.IsNone() ? *District.ToString() : DistrictId.IsValid() ? *DistrictId.ToString() : TEXT("none"));
	Out += FString::Printf(TEXT("\nblock %s"), Block.IsEmpty() ? TEXT("none") : *Block);
	Out += FString::Printf(TEXT("\nlot %s"), Lot.IsEmpty() ? TEXT("none") : *Lot);
	if (!Address.IsEmpty())
	{
		Out += FString::Printf(TEXT("\naddress %s"), *Address);
	}
	if (!Region.IsNone())
	{
		Out += FString::Printf(TEXT("\nregion %s"), *Region.ToString());
	}
	if (!NearestAnchor.IsNone())
	{
		Out += FString::Printf(TEXT("\nnearest anchor %s, %.1f m"), *NearestAnchor.ToString(), AnchorDistance / 100.0);
	}
	return Out;
}

UDreamCityQuerySubsystem* UDreamCityQuerySubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityQuerySubsystem>() : nullptr;
}

const FDreamCityWhereIndex& UDreamCityQuerySubsystem::IndexOf(const UDreamCityData& City)
{
	TSharedPtr<FDreamCityWhereIndex>& Index = Indexes.FindOrAdd(&City);
	if (!Index || Index->GetRevision() != City.Revision)
	{
		Index = MakeShared<FDreamCityWhereIndex>(City);
	}
	return *Index;
}

FDreamCityPlaceInfo UDreamCityQuerySubsystem::WhereIs(const UDreamCityData& City, const FVector& Location)
{
	const FDreamCityWhereIndex& Index = IndexOf(City);
	FDreamCityPlaceInfo Out;
	const int32 Block = Index.BlockAt(FVector2D(Location));
	const int32 Lot = Index.LotAt(Location);
	if (Block == INDEX_NONE && Lot == INDEX_NONE)
	{
		return Out;
	}
	Out.bInCity = true;
	Out.Data = &City;
	Out.City = City.City;
	if (Block != INDEX_NONE)
	{
		Out.BlockId = City.Blocks[Block].Id;
		Out.Block = Out.BlockId.ToString();
		Out.Region = City.Blocks[Block].Region;
	}
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityAnchor& Anchor : City.Anchors)
	{
		const double Distance = FVector::Dist(Anchor.World.GetLocation(), Location);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Out.NearestAnchor = Anchor.Id;
			Out.AnchorDistance = static_cast<float>(Distance);
		}
	}
	if (Lot != INDEX_NONE)
	{
		const FDreamCityLot& Of = City.Lots[Lot];
		Out.LotId = Of.Id;
		Out.Lot = Of.Id.ToString();
		Out.DistrictId = Of.District;
		Out.District = City.DistrictName(Of.District);
		if (const FDreamCityAddress* Address = DreamCity::Address::AddressOf(City, Lot); Address && Address->Street != INDEX_NONE)
		{
			Out.Address = FString::Printf(TEXT("%s %d"), *DreamCity::Address::StreetName(City, Address->Street).ToString(), Address->Number);
			if (Address->Sub > 0)
			{
				Out.Address += FString::Printf(TEXT("-%d"), Address->Sub);
			}
		}
	}
	return Out;
}

FDreamCityPlaceInfo UDreamCityQuerySubsystem::WhereIs(const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FDreamCityPlaceInfo();
	}
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			FDreamCityPlaceInfo Where = WhereIs(*City, Location);
			if (Where.bInCity)
			{
				return Where;
			}
		}
	}
	return FDreamCityPlaceInfo();
}

const FDreamCityAnchor* UDreamCityQuerySubsystem::FindAnchor(const FName Id, const UDreamCityData** OutCity) const
{
	UWorld* World = GetWorld();
	for (TActorIterator<ADreamCityActor> It(World); World && It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			if (const FDreamCityAnchor* Anchor = DreamCity::Anchors::Find(*City, Id))
			{
				if (OutCity)
				{
					*OutCity = City;
				}
				return Anchor;
			}
		}
	}
	return nullptr;
}

TArray<FDreamCityAnchor> UDreamCityQuerySubsystem::AnchorsTagged(const FName Tag) const
{
	TArray<FDreamCityAnchor> Out;
	UWorld* World = GetWorld();
	for (TActorIterator<ADreamCityActor> It(World); World && It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			for (const FDreamCityAnchor& Anchor : City->Anchors)
			{
				if (Anchor.Tags.Contains(Tag))
				{
					Out.Add(Anchor);
				}
			}
		}
	}
	return Out;
}

TArray<const UDreamCityData*> UDreamCityQuerySubsystem::Cities() const
{
	TArray<const UDreamCityData*> Out;
	UWorld* World = GetWorld();
	for (TActorIterator<ADreamCityActor> It(World); World && It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			Out.AddUnique(City);
		}
	}
	return Out;
}

const UDreamCityData* UDreamCityQuerySubsystem::CityAt(const FVector& Location)
{
	const TArray<const UDreamCityData*> All = Cities();
	for (const UDreamCityData* City : All)
	{
		const FDreamCityWhereIndex& Index = IndexOf(*City);
		if (Index.BlockAt(FVector2D(Location)) != INDEX_NONE || Index.LotAt(Location) != INDEX_NONE)
		{
			return City;
		}
	}
	return All.IsEmpty() ? nullptr : All[0];
}

bool UDreamCityQuerySubsystem::IsRegionOpenNow(const FName Region) const
{
	const UWorld* World = GetWorld();
	const IDreamCityRegionState* State = World ? DreamCity::Regions::StateOf(*World) : nullptr;
	return !State || State->IsRegionOpen(Region);
}

const TBitArray<>& UDreamCityQuerySubsystem::ShutNow(const UDreamCityData& City)
{
	FShutCache& Cache = ShutCaches.FindOrAdd(&City);
	const UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(this);
	const uint32 Version = Zones ? Zones->GetRegionsVersion() : 0;
	if (Cache.Revision != City.Revision || Cache.Version != Version)
	{
		Cache.Revision = City.Revision;
		Cache.Version = Version;
		Cache.Shut.Reset();
		const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(City);
		if (Zones && Graphs.Walks)
		{
			Cache.Shut = DreamCity::Ways::ShutBy(City, *Graphs.Walks, [Zones, &City](const FDreamCityBlockade& Blockade) { return Zones->IsClosed(City, Blockade); });
		}
	}
	return Cache.Shut;
}

double UDreamCityQuerySubsystem::WalkDistance(const FVector& From, const FVector& To, const bool bHonourBlockades)
{
	const UDreamCityData* City = CityAt(From);
	const FDreamCityAgentGraphs Graphs = City ? DreamCity::Agents::GraphsOf(*City) : FDreamCityAgentGraphs();
	if (!Graphs.Walks)
	{
		return -1.0;
	}
	const FDreamCityWalkField Field(*Graphs.Walks, From, bHonourBlockades ? &ShutNow(*City) : nullptr);
	return Field.DistanceTo(To);
}

double UDreamCityQuerySubsystem::AnchorWalkDistance(const FName From, const FName To, const bool bHonourBlockades)
{
	const FDreamCityAnchor* A = FindAnchor(From);
	const FDreamCityAnchor* B = FindAnchor(To);
	return A && B ? WalkDistance(A->World.GetLocation(), B->World.GetLocation(), bHonourBlockades) : -1.0;
}

double UDreamCityQuerySubsystem::NavPathLength(const FVector& From, const FVector& To) const
{
	UWorld* World = GetWorld();
	UNavigationSystemV1* Navigation = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Navigation)
	{
		return -1.0;
	}
	const UNavigationPath* Path = Navigation->FindPathToLocationSynchronously(World, From, To);
	return Path && Path->IsValid() && !Path->IsPartial() ? Path->GetPathLength() : -1.0;
}

TArray<FDreamCityStationInfo> UDreamCityQuerySubsystem::Stations() const
{
	TArray<FDreamCityStationInfo> Out;
	UDreamCityQuerySubsystem* Self = const_cast<UDreamCityQuerySubsystem*>(this);
	for (const UDreamCityData* City : Cities())
	{
		for (const FDreamCityStation& Station : City->Transit.Stations)
		{
			FDreamCityStationInfo& Info = Out.AddDefaulted_GetRef();
			Info.StationId = Station.Id;
			Info.Id = Station.Id.ToString();
			Info.Name = Station.Name;
			Info.Title = Station.Title;
			Info.Data = City;
			if (City->Transit.Lines.IsValidIndex(Station.Line))
			{
				const FDreamCityRail& Line = City->Transit.Lines[Station.Line];
				Info.Line = Line.Name;
				FVector Direction = FVector::ForwardVector;
				Info.Location = DreamCity::Transit::PointAt(Line, Station.Along, &Direction);
				Info.Along = FVector(FVector2D(Direction).GetSafeNormal(), 0.0);
			}
			for (const FDreamCityId& Lot : Station.HallLots)
			{
				Info.HallLots.Add(Lot.ToString());
			}
			for (const FDreamCityStationExit& Exit : Station.Exits)
			{
				FDreamCityStationExitInfo& Way = Info.Exits.AddDefaulted_GetRef();
				Way.Kind = Exit.Kind == EDreamCityStationExitKind::Escalator ? FName(TEXT("Escalator")) : Exit.Kind == EDreamCityStationExitKind::Lift ? FName(TEXT("Lift")) : FName(TEXT("Stair"));
				Way.Ground = Exit.Ground;
				Way.Top = Exit.Top;
				Way.Facing = Exit.Facing;
				Way.Width = Exit.Width;
			}
			for (const FDreamCityStationGate& Gate : Station.Gates)
			{
				FDreamCityStationGateInfo& Through = Info.Gates.AddDefaulted_GetRef();
				Through.Location = Gate.Location;
				Through.Facing = Gate.Facing;
				Through.Width = Gate.Width;
				Through.Lot = Gate.Lot.ToString();
			}
			const FVector Where = !Station.Exits.IsEmpty() ? Station.Exits[0].Ground : !Station.Gates.IsEmpty() ? Station.Gates[0].Location : Info.Location;
			Info.Region = Self->WhereIs(*City, Where).Region;
		}
	}
	return Out;
}

bool UDreamCityQuerySubsystem::NearestStation(const FVector& From, FDreamCityStationInfo& OutStation, double& OutDistance, int32& OutExit)
{
	OutDistance = -1.0;
	OutExit = INDEX_NONE;
	const UDreamCityData* City = CityAt(From);
	const FDreamCityAgentGraphs Graphs = City ? DreamCity::Agents::GraphsOf(*City) : FDreamCityAgentGraphs();
	if (!Graphs.Walks)
	{
		return false;
	}
	const FDreamCityWalkField Field(*Graphs.Walks, From, &ShutNow(*City));
	bool bFound = false;
	for (const FDreamCityStationInfo& Station : Stations())
	{
		if (Station.Data.Get() != City)
		{
			continue;
		}
		const auto Consider = [&](const FVector& At, const int32 Exit)
		{
			const double Distance = Field.DistanceTo(At);
			if (Distance >= 0.0 && (!bFound || Distance < OutDistance))
			{
				bFound = true;
				OutDistance = Distance;
				OutExit = Exit;
				OutStation = Station;
			}
		};
		if (!Station.Exits.IsEmpty())
		{
			for (int32 Exit = 0; Exit < Station.Exits.Num(); ++Exit)
			{
				Consider(Station.Exits[Exit].Ground, Exit);
			}
		}
		else
		{
			for (const FDreamCityStationGateInfo& Gate : Station.Gates)
			{
				Consider(Gate.Location, INDEX_NONE);
			}
		}
	}
	return bFound;
}

TArray<FDreamCityMarkedPoint> UDreamCityQuerySubsystem::PointsTagged(const FName Tag, const FVector& Center, const double Radius, const bool bOpenOnly)
{
	TArray<FDreamCityMarkedPoint> Out;
	for (const UDreamCityData* City : Cities())
	{
		const FDreamCityWhereIndex& Index = IndexOf(*City);
		for (const FDreamCityPoint& Point : City->Points)
		{
			if (!Point.HasTag(Tag) || (Radius >= 0.0 && FVector::DistSquared(Point.Location, Center) > FMath::Square(Radius)))
			{
				continue;
			}
			const int32 Block = Index.BlockAt(FVector2D(Point.Location));
			const FName Region = Block != INDEX_NONE ? City->Blocks[Block].Region : NAME_None;
			if (bOpenOnly && !IsRegionOpenNow(Region))
			{
				continue;
			}
			FDreamCityMarkedPoint& Marked = Out.AddDefaulted_GetRef();
			Marked.PointId = Point.Id;
			Marked.Location = Point.Location;
			Marked.Forward = Point.Forward;
			Marked.Size = Point.Size;
			Marked.Tags = Point.Tags;
			Marked.Region = Region;
			Marked.Lot = Point.Lot.IsValid() ? Point.Lot.ToString() : FString();
			Marked.Road = Point.Road.IsValid() ? Point.Road.ToString() : FString();
		}
	}
	return Out;
}

const TArray<FDreamCitySweepPoint>& UDreamCityQuerySubsystem::SweepPointsOf(const UDreamCityData& City)
{
	FSweepCache& Cache = SweepCaches.FindOrAdd(&City);
	if (Cache.Revision != City.Revision)
	{
		Cache.Revision = City.Revision;
		const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(City);
		Cache.Points = Graphs.Walks ? DreamCity::Ways::SweepPointsOf(City, *Graphs.Walks) : TArray<FDreamCitySweepPoint>();
	}
	return Cache.Points;
}

TArray<FDreamCitySweepPoint> UDreamCityQuerySubsystem::SweepPoints(const FVector& Center, const double Inner, const double Outer, const FDreamCitySweepFilter& Filter)
{
	TArray<FDreamCitySweepPoint> Out;
	const double InnerSquared = FMath::Square(FMath::Max(0.0, Inner));
	const double OuterSquared = FMath::Square(FMath::Max(0.0, Outer));
	const double StageSquared = FMath::Square(static_cast<double>(Filter.StageRadius));
	for (const UDreamCityData* City : Cities())
	{
		for (const FDreamCitySweepPoint& Point : SweepPointsOf(*City))
		{
			const double Squared = FVector::DistSquared2D(Point.Location, Center);
			if (Squared < InnerSquared || Squared > OuterSquared || (Filter.bLargeOnly && !Point.bLarge) || (Filter.bMainRoadOnly && !Point.bMainRoad)
				|| (Filter.bOpenOnly && !IsRegionOpenNow(Point.Region)))
			{
				continue;
			}
			if (Filter.StageRadius > 0.0f && Filter.Stages.ContainsByPredicate([&Point, StageSquared](const FVector& Stage) { return FVector::DistSquared2D(Stage, Point.Location) < StageSquared; }))
			{
				continue;
			}
			Out.Add(Point);
		}
	}
	return Out;
}

namespace DreamCity::Debug
{
	bool ParseGoTo(const TConstArrayView<FString> Args, FGoTo& Out, FString& OutError)
	{
		Out = FGoTo();
		TArray<FString> Words;
		for (const FString& Arg : Args)
		{
			TArray<FString> Parts;
			Arg.ParseIntoArray(Parts, TEXT(","));
			for (FString& Part : Parts)
			{
				Part.TrimStartAndEndInline();
				Part.RemoveFromStart(TEXT("("));
				Part.RemoveFromEnd(TEXT(")"));
				if (!Part.IsEmpty())
				{
					Words.Add(Part);
				}
			}
		}
		if (Words.IsEmpty())
		{
			OutError = TEXT("go to what: <X> <Y> [Z] in metres, or an anchor's name");
			return false;
		}
		if (Words.Num() == 1)
		{
			if (Words[0].IsNumeric())
			{
				OutError = FString::Printf(TEXT("'%s' is a number alone: a place is <X> <Y> [Z], in metres"), *Words[0]);
				return false;
			}
			Out.Anchor = FName(*Words[0]);
			return true;
		}
		if (Words.Num() > 3 || !Algo::AllOf(Words, [](const FString& Word) { return Word.IsNumeric(); }))
		{
			OutError = FString::Printf(TEXT("'%s' is no place: <X> <Y> [Z], in metres, or an anchor's name"), *FString::Join(Words, TEXT(" ")));
			return false;
		}
		Out.Place = FVector2D(FCString::Atod(*Words[0]), FCString::Atod(*Words[1])) * 100.0;
		if (Words.Num() == 3)
		{
			Out.Height = FCString::Atod(*Words[2]) * 100.0;
		}
		return true;
	}

	TOptional<FVector> LandingAt(const UWorld& World, const FVector2D& Place, const double Guess, const double HalfHeight, const AActor* Ignore, const double Above,
		const double Below)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityLanding), false, Ignore);
		FHitResult Hit;
		if (World.LineTraceSingleByChannel(Hit, FVector(Place, Above), FVector(Place, Below), ECC_Pawn, Params))
		{
			return Hit.ImpactPoint + FVector(0.0, 0.0, HalfHeight + 2.0);
		}
		if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World))
		{
			FNavLocation OnMesh;
			if (const_cast<UNavigationSystemV1*>(Navigation)->ProjectPointToNavigation(FVector(Place, Guess), OnMesh, FVector(200.0, 200.0, 5000.0)))
			{
				return OnMesh.Location + FVector(0.0, 0.0, HalfHeight + 2.0);
			}
		}
		return {};
	}

	namespace DreamCityQueryDebugPrivate
	{
		/** The ground a world's cities give Place, else 0. */
		double GroundOf(UWorld& World, const FVector2D& Place)
		{
			if (UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(&World))
			{
				const FDreamCityPlaceInfo Where = Query->WhereIs(FVector(Place, 0.0));
				if (const UDreamCityData* City = Where.Data.Get())
				{
					if (const FDreamCityLot* Lot = City->Lots.FindByPredicate([&Where](const FDreamCityLot& Each) { return Each.Id == Where.LotId; }))
					{
						return Lot->BaseZ;
					}
				}
			}
			return 0.0;
		}
	}

	bool TeleportPawn(APawn& Pawn, const FVector2D& Place, const TOptional<double> Height, const double MaxSeconds)
	{
		UWorld* World = Pawn.GetWorld();
		if (!World)
		{
			return false;
		}
		const double HalfHeight = Pawn.GetSimpleCollisionHalfHeight();
		if (Height.IsSet())
		{
			return Pawn.TeleportTo(FVector(Place, *Height + HalfHeight), Pawn.GetActorRotation());
		}
		const double Guess = DreamCityQueryDebugPrivate::GroundOf(*World, Place);
		if (const TOptional<FVector> Landing = LandingAt(*World, Place, Guess, HalfHeight, &Pawn))
		{
			return Pawn.TeleportTo(*Landing, Pawn.GetActorRotation());
		}
		// Not loaded there yet: held over it -- the world's streaming follows the player -- until it is.
		if (!Pawn.TeleportTo(FVector(Place, Guess + 500.0 + HalfHeight), Pawn.GetActorRotation()))
		{
			return false;
		}
		UCharacterMovementComponent* Movement = Cast<ACharacter>(&Pawn) ? Cast<ACharacter>(&Pawn)->GetCharacterMovement() : nullptr;
		if (Movement)
		{
			Movement->DisableMovement();
		}
		UE_LOG(LogDreamCity, Display, TEXT("DreamCity.Debug.GoTo: held over (%.1f, %.1f) m until its ground is loaded"), Place.X / 100.0, Place.Y / 100.0);
		const double Until = FPlatformTime::Seconds() + MaxSeconds;
		const TWeakObjectPtr<APawn> Held(&Pawn);
		const TWeakObjectPtr<UCharacterMovementComponent> HeldMovement(Movement);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Held, HeldMovement, Place, Guess, HalfHeight, Until](float)
		{
			APawn* Pawn = Held.Get();
			UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
			if (!World)
			{
				return false;
			}
			const TOptional<FVector> Landing = LandingAt(*World, Place, Guess, HalfHeight, Pawn);
			const bool bTimedOut = FPlatformTime::Seconds() > Until;
			if (!Landing && !bTimedOut)
			{
				return true;
			}
			if (Landing)
			{
				Pawn->TeleportTo(*Landing, Pawn->GetActorRotation());
			}
			else
			{
				UE_LOG(LogDreamCity, Warning, TEXT("DreamCity.Debug.GoTo: no ground at (%.1f, %.1f) m after waiting: left where it was held"), Place.X / 100.0, Place.Y / 100.0);
			}
			if (UCharacterMovementComponent* Movement = HeldMovement.Get())
			{
				// Its own way of moving on the ground: it stands on it now, or falls to it.
				Movement->SetDefaultMovementMode();
			}
			return false;
		}));
		return true;
	}

	bool TeleportPawnToAnchor(APawn& Pawn, const FName Id)
	{
		const UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(&Pawn);
		const FDreamCityAnchor* Anchor = Query ? Query->FindAnchor(Id) : nullptr;
		if (!Anchor)
		{
			return false;
		}
		const FVector At = Anchor->World.GetLocation();
		if (!TeleportPawn(Pawn, FVector2D(At), At.Z))
		{
			return false;
		}
		// Facing as the anchor does: its yaw alone.
		const FRotator Facing(0.0, Anchor->World.Rotator().Yaw, 0.0);
		Pawn.SetActorRotation(Facing);
		if (AController* Controller = Pawn.GetController())
		{
			Controller->SetControlRotation(Facing);
		}
		return true;
	}

	namespace DreamCityQueryDebugPrivate
	{
		APawn* PlayerPawn(UWorld* World)
		{
			APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
			return Player ? Player->GetPawn() : nullptr;
		}

		void Say(FOutputDevice& Out, const FString& Text, const bool bScreen)
		{
			Out.Log(Text);
			UE_LOG(LogDreamCity, Display, TEXT("%s"), *Text.Replace(TEXT("\n"), TEXT("; ")));
			if (bScreen && GEngine)
			{
				GEngine->AddOnScreenDebugMessage(INDEX_NONE, 10.0f, FColor::White, Text);
			}
		}

		FAutoConsoleCommandWithWorldArgsAndOutputDevice GoToCommand(TEXT("DreamCity.Debug.GoTo"),
			TEXT("Takes the player to a place: DreamCity.Debug.GoTo <X> <Y> [Z], in metres (Z where it stands; else on the ground there, once it is loaded), or <Anchor>."),
			FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
			{
				FGoTo GoTo;
				FString Error;
				if (!ParseGoTo(Args, GoTo, Error))
				{
					Say(Out, FString::Printf(TEXT("DreamCity.Debug.GoTo: %s"), *Error), true);
					return;
				}
				APawn* Pawn = PlayerPawn(World);
				if (!Pawn)
				{
					Say(Out, TEXT("DreamCity.Debug.GoTo: no player pawn to take"), true);
					return;
				}
				if (!GoTo.Place)
				{
					const bool bWent = TeleportPawnToAnchor(*Pawn, GoTo.Anchor);
					Say(Out, FString::Printf(TEXT("DreamCity.Debug.GoTo %s: %s"), *GoTo.Anchor.ToString(), bWent ? TEXT("going") : TEXT("no such anchor in the world's cities")), !bWent);
					return;
				}
				const bool bWent = TeleportPawn(*Pawn, *GoTo.Place, GoTo.Height);
				Say(Out, FString::Printf(TEXT("DreamCity.Debug.GoTo (%.1f, %.1f) m: %s"), GoTo.Place->X / 100.0, GoTo.Place->Y / 100.0, bWent ? TEXT("going") : TEXT("could not")), false);
			}));

		FAutoConsoleCommandWithWorldArgsAndOutputDevice WhereAmICommand(TEXT("DreamCity.Debug.WhereAmI"),
			TEXT("Says where in the city the player is -- its city, district, block, lot and address -- on the screen and in the log."),
			FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
			{
				APawn* Pawn = PlayerPawn(World);
				UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(World);
				if (!Pawn || !Query)
				{
					Say(Out, TEXT("DreamCity.Debug.WhereAmI: no player pawn"), true);
					return;
				}
				const FVector At = Pawn->GetActorLocation() - FVector(0.0, 0.0, Pawn->GetSimpleCollisionHalfHeight());
				Say(Out, FString::Printf(TEXT("at (%.1f, %.1f, %.1f) m\n%s"), At.X / 100.0, At.Y / 100.0, At.Z / 100.0, *Query->WhereIs(At).ToString()), true);
			}));
	}
}
