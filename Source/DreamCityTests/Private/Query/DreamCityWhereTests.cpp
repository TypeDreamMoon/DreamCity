// Copyright DreamMoon. All Rights Reserved.

// Where in a city a place is (Query.md): as every lot and block looked at in turn says, over a baked town; of the district its
// .dct names. And DreamCity.Debug.GoTo: what it reads, and where it stands the player -- on the ground there, or held over it
// until the ground is there.

#include "DreamCityActor.h"
#include "DreamCityAnchors.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityQuerySubsystem.h"
#include "DreamCityWhereIndex.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWhereTests
{
	/** The small test town (DreamCityTests::SmallCity), baked; null, said, where it does not compile. */
	UDreamCityData* BakeSmall(FAutomationTestBase& Test)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(DreamCityTests::SmallFiles()));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	bool Inside(const FVector2D& Point, const TConstArrayView<FVector2D> Ring)
	{
		// Winding number, unlike the index's even-odd: the two agree on the rings a city makes, which never cross themselves.
		int32 Winding = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const double Side = (B.X - A.X) * (Point.Y - A.Y) - (Point.X - A.X) * (B.Y - A.Y);
			if (A.Y <= Point.Y && B.Y > Point.Y && Side > 0.0)
			{
				++Winding;
			}
			else if (A.Y > Point.Y && B.Y <= Point.Y && Side < 0.0)
			{
				--Winding;
			}
		}
		return Winding != 0;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWhereTest, "DreamCity.Query.Where.IsAsEveryLotAndBlockLookedAtSaysAndOfTheDistrictItsCityNames",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWhereTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		if (!Data || !TestTrue(TEXT("lots and blocks"), Data->Lots.Num() > 10 && Data->Blocks.Num() > 1))
		{
			return false;
		}
		TestEqual(TEXT("its districts' names kept"), Data->DistrictNames, TArray<FName>{ TEXT("All") });
		const FDreamCityId All = DreamCity::DistrictId(DreamCity::CityId(Data->City), TEXT("All"));
		TestEqual(TEXT("a district's identity named"), Data->DistrictName(All), FName(TEXT("All")));
		TestEqual(TEXT("one not declared: none"), Data->DistrictName(DreamCity::DistrictId(DreamCity::CityId(Data->City), TEXT("Other"))), FName());

		DreamCityTests::FPhysicsWorld World;
		UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(&World.Get());
		if (!TestNotNull(TEXT("the world's query"), Query))
		{
			return false;
		}
		FRandomStream Random(29);
		int32 OnLots = 0;
		int32 OffLots = 0;
		int32 Wrong = 0;
		for (int32 Index = 0; Index < 4000; ++Index)
		{
			const FVector Location(Random.FRandRange(-3000.0, 23000.0), Random.FRandRange(-3000.0, 18000.0), 0.0);
			const FVector2D Point(Location);
			const int32 Lot = Data->Lots.IndexOfByPredicate([&Point](const FDreamCityLot& Each) { return Inside(Point, Each.Polygon); });
			const int32 Block = Data->Blocks.IndexOfByPredicate([&Point](const FDreamCityBlock& Each)
			{
				return Each.Shape.ContainsByPredicate([&Point](const FDreamCityArea& Part)
				{
					return Inside(Point, Part.Outer.Points) && !Part.Holes.ContainsByPredicate([&Point](const FDreamCityRing& Hole) { return Inside(Point, Hole.Points); });
				});
			});
			const FDreamCityPlaceInfo Where = Query->WhereIs(*Data, Location);
			const bool bRight = Where.bInCity == (Lot != INDEX_NONE || Block != INDEX_NONE)
				&& Where.LotId == (Lot != INDEX_NONE ? Data->Lots[Lot].Id : FDreamCityId())
				&& Where.BlockId == (Block != INDEX_NONE ? Data->Blocks[Block].Id : FDreamCityId())
				&& Where.District == (Lot != INDEX_NONE ? FName(TEXT("All")) : FName())
				&& Where.Lot == (Lot != INDEX_NONE ? Where.LotId.ToString() : FString()) && Where.Block == (Block != INDEX_NONE ? Where.BlockId.ToString() : FString());
			if (!bRight && ++Wrong <= 5)
			{
				AddError(FString::Printf(TEXT("at (%.0f, %.0f): lot %d block %d, said %s / %s"), Location.X, Location.Y, Lot, Block, *Where.Lot, *Where.Block));
			}
			(Lot != INDEX_NONE ? OnLots : OffLots) += 1;
		}
		TestEqual(TEXT("every place as every lot and block says"), Wrong, 0);
		TestTrue(TEXT("places on lots and off them"), OnLots > 500 && OffLots > 500);
		TestFalse(TEXT("far out of the city: in none"), Query->WhereIs(*Data, FVector(-100000.0, 0.0, 0.0)).bInCity);
		TestTrue(TEXT("the same index again, of the same bake"), &Query->IndexOf(*Data) == &Query->IndexOf(*Data));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoToParseTest, "DreamCity.Query.GoTo.ReadsAPlaceInMetresOrAnAnchorsName",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityGoToParseTest::RunTest(const FString& Parameters)
	{
		using DreamCity::Debug::FGoTo;
		FGoTo GoTo;
		FString Error;
		TestTrue(TEXT("X Y"), DreamCity::Debug::ParseGoTo({ TEXT("-762"), TEXT("440") }, GoTo, Error) && GoTo.Place == FVector2D(-76200.0, 44000.0) && !GoTo.Height && GoTo.Anchor.IsNone());
		TestTrue(TEXT("X, Y, Z"), DreamCity::Debug::ParseGoTo({ TEXT("(-762,"), TEXT("440.5,"), TEXT("15)") }, GoTo, Error) && GoTo.Place == FVector2D(-76200.0, 44050.0)
			&& GoTo.Height == 1500.0);
		TestTrue(TEXT("one word: an anchor"), DreamCity::Debug::ParseGoTo({ TEXT("RIN_APARTMENT") }, GoTo, Error) && !GoTo.Place && GoTo.Anchor == TEXT("RIN_APARTMENT"));
		TestFalse(TEXT("nothing"), DreamCity::Debug::ParseGoTo({}, GoTo, Error));
		TestFalse(TEXT("a number alone"), DreamCity::Debug::ParseGoTo({ TEXT("12") }, GoTo, Error));
		TestFalse(TEXT("words"), DreamCity::Debug::ParseGoTo({ TEXT("north"), TEXT("gate") }, GoTo, Error));
		TestFalse(TEXT("four numbers"), DreamCity::Debug::ParseGoTo({ TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4") }, GoTo, Error));
		TestFalse(TEXT("said why"), Error.IsEmpty());
		return true;
	}

	/** A slab of the engine's cube over Area, its top at Top. */
	AStaticMeshActor* Slab(UWorld& World, const FBox2D& Area, const double Top)
	{
		AStaticMeshActor* Slab = World.SpawnActor<AStaticMeshActor>(FVector(Area.GetCenter(), Top - 50.0), FRotator::ZeroRotator);
		Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Slab->SetActorScale3D(FVector(Area.GetSize().X / 100.0, Area.GetSize().Y / 100.0, 1.0));
		return Slab;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoToLandTest, "DreamCity.Query.GoTo.StandsOnTheGroundThereOrIsHeldOverItUntilItIs",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityGoToLandTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FPhysicsWorld World;
		Slab(World.Get(), FBox2D(FVector2D(4000.0, 4000.0), FVector2D(6000.0, 6000.0)), 300.0);
		const TOptional<FVector> OnSlab = DreamCity::Debug::LandingAt(World.Get(), FVector2D(5000.0, 5000.0), 0.0, 90.0, nullptr);
		TestTrue(TEXT("on the slab's top"), OnSlab && FMath::IsNearlyEqual(OnSlab->Z, 300.0 + 92.0, 1.0));
		const TOptional<FVector> OnFloor = DreamCity::Debug::LandingAt(World.Get(), FVector2D(-5000.0, 0.0), 0.0, 90.0, nullptr);
		TestTrue(TEXT("on the floor"), OnFloor && FMath::IsNearlyEqual(OnFloor->Z, 92.0, 1.0));
		TestFalse(TEXT("no ground, no mesh: nowhere"), DreamCity::Debug::LandingAt(World.Get(), FVector2D(100000.0, 0.0), 0.0, 90.0, nullptr).IsSet());

		// A player taken where nothing is yet: held over it, still; stood on it once it is there, its walking given back.
		ACharacter* Player = World.Get().SpawnActor<ACharacter>(FVector(0.0, 0.0, 200.0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("a player"), Player))
		{
			return false;
		}
		const double Half = Player->GetSimpleCollisionHalfHeight();
		const FVector2D Away(100000.0, 0.0);
		TestTrue(TEXT("going"), DreamCity::Debug::TeleportPawn(*Player, Away, {}, 5.0));
		TestTrue(TEXT("held over it"), FVector2D(Player->GetActorLocation()).Equals(Away, 1.0));
		TestEqual(TEXT("held still"), Player->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
		FTSTicker::GetCoreTicker().Tick(0.1f);
		Slab(World.Get(), FBox2D(Away - FVector2D(1000.0), Away + FVector2D(1000.0)), 700.0);
		FTSTicker::GetCoreTicker().Tick(0.1f);
		TestTrue(TEXT("stood on it once it is there"), FMath::IsNearlyEqual(Player->GetActorLocation().Z, 700.0 + Half + 2.0, 1.0));
		TestEqual(TEXT("walking again"), Player->GetCharacterMovement()->MovementMode.GetValue(), MOVE_Walking);

		// Where it is asked to stand: there.
		TestTrue(TEXT("a height given"), DreamCity::Debug::TeleportPawn(*Player, FVector2D(5000.0, 5000.0), 1500.0) && FMath::IsNearlyEqual(Player->GetActorLocation().Z, 1500.0 + Half, 1.0));
		return true;
	}

	/** An anchor of Id where Location is, facing Yaw, with Tags. */
	FDreamCityAnchor AnchorAt(const FName Id, const FVector& Location, const double Yaw, TArray<FName> Tags = {})
	{
		FDreamCityAnchor Anchor;
		Anchor.Id = Id;
		Anchor.World = FTransform(FRotator(0.0, Yaw, 0.0), Location);
		Anchor.Tags = MoveTemp(Tags);
		return Anchor;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWhereAnchorsTest, "DreamCity.Query.Anchors.FoundByNameAndTagNearestToAPlaceAndGoneToFacingAsTheyDo",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWhereAnchorsTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		if (!Data || !TestTrue(TEXT("blocks"), Data->Blocks.Num() > 1))
		{
			return false;
		}
		// Anchors and regions as a .dct would give them, set here: the town's names none yet.
		Data->Anchors = { AnchorAt(TEXT("CAFE"), FVector(3000.0, 3000.0, 0.0), 90.0, { TEXT("story") }),
			AnchorAt(TEXT("PLAZA"), FVector(15000.0, 11000.0, 0.0), 180.0, { TEXT("story"), TEXT("plaza") }) };
		Data->Anchors.Sort([](const FDreamCityAnchor& A, const FDreamCityAnchor& B) { return A.Id.LexicalLess(B.Id); });
		for (FDreamCityBlock& Block : Data->Blocks)
		{
			Block.Region = Block.Centroid.X < 10000.0 ? FName(TEXT("West")) : FName(TEXT("East"));
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(&World.Get());
		if (!TestNotNull(TEXT("the world's query"), Query))
		{
			return false;
		}
		const UDreamCityData* Of = nullptr;
		const FDreamCityAnchor* Cafe = Query->FindAnchor(TEXT("CAFE"), &Of);
		TestTrue(TEXT("found by name, in its city"), Cafe && Of == Data.Get() && Cafe->World.GetLocation().Equals(FVector(3000.0, 3000.0, 0.0)));
		TestNull(TEXT("none of a name no city has"), Query->FindAnchor(TEXT("NOWHERE")));
		TestEqual(TEXT("by tag"), Query->AnchorsTagged(TEXT("story")).Num(), 2);
		TestEqual(TEXT("by a tag one has"), Query->AnchorsTagged(TEXT("plaza")).Num(), 1);

		// Where a place is: the region of its block, the anchor nearest it.
		const FVector Near(3500.0, 3200.0, 0.0);
		const FDreamCityPlaceInfo Where = Query->WhereIs(Near);
		TestEqual(TEXT("the nearest anchor"), Where.NearestAnchor, FName(TEXT("CAFE")));
		TestTrue(TEXT("as far as it is"), FMath::IsNearlyEqual(Where.AnchorDistance, static_cast<float>(FVector::Dist(Near, FVector(3000.0, 3000.0, 0.0))), 1.0f));
		TestTrue(TEXT("its block's region"), !Where.bInCity || Where.Block.IsEmpty() || Where.Region == FName(TEXT("West")));
		const FDreamCityPlaceInfo East = Query->WhereIs(FVector(18000.0, 11000.0, 0.0));
		TestTrue(TEXT("east, east"), !East.bInCity || East.Block.IsEmpty() || East.Region == FName(TEXT("East")));

		// Gone to: stood where it is, at its height, facing as it does.
		ACharacter* Player = World.Get().SpawnActor<ACharacter>(FVector(0.0, 0.0, 300.0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("a player"), Player))
		{
			return false;
		}
		TestTrue(TEXT("gone to the plaza"), DreamCity::Debug::TeleportPawnToAnchor(*Player, TEXT("PLAZA")));
		TestTrue(TEXT("stood there"), FVector2D(Player->GetActorLocation()).Equals(FVector2D(15000.0, 11000.0), 1.0)
			&& FMath::IsNearlyEqual(Player->GetActorLocation().Z, Player->GetSimpleCollisionHalfHeight(), 1.0));
		TestTrue(TEXT("facing as it does"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(Player->GetActorRotation().Yaw), 180.0, 0.5)
			|| FMath::IsNearlyEqual(FRotator::NormalizeAxis(Player->GetActorRotation().Yaw), -180.0, 0.5));
		TestFalse(TEXT("nowhere for a name no city has"), DreamCity::Debug::TeleportPawnToAnchor(*Player, TEXT("NOWHERE")));
		return true;
	}
}

#endif
