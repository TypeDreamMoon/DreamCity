// Copyright DreamMoon. All Rights Reserved.

// What moves fast among the agents and what stands in their way, as the world's agents gather them from whoever says: a
// source's movers in place of what it said before; a blocker lying across a road is an obstacle in each lane it lies
// across, still, and gone as it is taken away; and of the library's lamp, standing, only its post is in the way -- its arm
// over a lane is driven under, and walked under -- and knocked over at a slant, all of it, along the slant and no wider.

#include "DreamCityAgentsSubsystem.h"
#include "Interaction/DreamCityInteractionFixture.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "DreamCityFootprintBelow.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentsMoversTest, "DreamCity.Agents.InTheWay.MoversAreEachSourcesInPlaceOfWhatItSaidBefore",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentsMoversTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	AActor* One = World.Get().SpawnActor<AActor>();
	AActor* Other = World.Get().SpawnActor<AActor>();
	FDreamCityMover Car;
	Car.Actor = One;
	Car.Velocity = FVector(1000.0, 0.0, 0.0);
	Agents->SetMovers(One, { Car, Car });
	Agents->SetMovers(Other, { Car });
	TArray<FDreamCityMover> Movers;
	Agents->GetMovers(Movers);
	TestEqual(TEXT("every source's"), Movers.Num(), 3);
	Agents->SetMovers(One, { Car });
	Agents->GetMovers(Movers);
	TestEqual(TEXT("a source's in place of what it said before"), Movers.Num(), 2);
	Agents->SetMovers(One, {});
	Agents->SetMovers(Other, {});
	Agents->GetMovers(Movers);
	TestEqual(TEXT("none said, none"), Movers.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentsBlockersTest, "DreamCity.Agents.InTheWay.WhatLiesAcrossARoadIsInTheWayOfItsLanes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentsBlockersTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 0;
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	if (!TestTrue(TEXT("the traffic made"), Agents && Traffic->GetSim()))
	{
		return false;
	}
	// A lane in the middle of the town, and a box 3 m long lying across it there.
	const FDreamCityLaneGraph& Graph = Traffic->GetSim()->GetGraph();
	const FDreamCityTrackPoint Lane = Graph.FindNearest(FVector(10000.0, 7500.0, 0.0), 1.0e6, /*bLanesOnly*/ true);
	if (!TestTrue(TEXT("a lane"), Lane.IsValid()))
	{
		return false;
	}
	FVector Along = FVector::ForwardVector;
	const FVector At = Graph.PointAt(Lane.Track, Lane.Distance, &Along);
	FDreamCityBlocker Fallen;
	Fallen.Where = FTransform(FRotator(0.0, Along.Rotation().Yaw + 90.0, 0.0), At + FVector(0.0, 0.0, 30.0));
	Fallen.HalfSize = FVector(150.0, 25.0, 25.0);
	const int32 Before = Agents->GetBlockersRevision();
	Agents->SetBlockers(Holder, { Fallen });
	TestTrue(TEXT("its change counted"), Agents->GetBlockersRevision() != Before);
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const auto Covers = [&]()
	{
		for (const FDreamCityObstacle& Each : Traffic->GetSim()->GetObstaclesOn(Lane.Track))
		{
			if (Each.Speed == 0.0 && Each.Distance >= Lane.Distance && Each.Distance - Each.Length <= Lane.Distance)
			{
				return true;
			}
		}
		return false;
	};
	TestTrue(TEXT("in the way of the lane it lies across, still, where it lies"), Covers());
	Agents->SetBlockers(Holder, {});
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("taken away, in the way no more"), Covers());

	// A lamp 8 m tall knocked over, lying along what was its height: its middle 2.5 m beside the lane, its head across it.
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal();
	FDreamCityBlocker Lamp;
	Lamp.Where = FTransform(FRotator(0.0, Along.Rotation().Yaw, 90.0), At + Side * 250.0 + FVector(0.0, 0.0, 15.0));
	Lamp.HalfSize = FVector(15.0, 60.0, 400.0);
	const FDreamCityBlockerFootprint Footprint = DreamCity::Agents::FootprintOf(Lamp);
	TestTrue(TEXT("a lamp knocked over lies across the ground along what was its height"), FMath::Abs(FVector::DotProduct(Footprint.Along, Side)) > 0.99);
	TestEqual(TEXT("as long on the ground as it was tall"), Footprint.HalfLong, 400.0, 1.0);
	TestEqual(TEXT("as wide on the ground as it was deep"), Footprint.HalfWide, 15.0, 1.0);
	TestEqual(TEXT("its foot as low as its arm reaches down"), Footprint.FootZ, At.Z + 15.0 - 60.0, 1.0);
	Agents->SetBlockers(Holder, { Lamp });
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("a lamp lying across the lane, its middle beside it, in its way"), Covers());
	Agents->SetBlockers(Holder, {});

	// The library's lamp standing beside the lane, its arm over it: its post, 3 m from the lane's middle, the way in.
	const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/DreamCity/Kits/Street/SM_Lamp.SM_Lamp"));
	if (!TestNotNull(TEXT("the library's lamp"), Mesh))
	{
		return false;
	}
	const FVector Size = Mesh->GetBoundingBox().GetSize();
	const FVector Tall = Size.X >= Size.Y && Size.X >= Size.Z ? FVector::XAxisVector : Size.Y >= Size.Z ? FVector::YAxisVector : FVector::ZAxisVector;
	const FQuat Stand = FQuat::FindBetweenNormals(Tall, FVector::ZAxisVector);
	// Where its post stands and the way its arm reaches, from where it stands at the origin unturned.
	TArray<FBox> Post;
	DreamCity::Agents::FootprintBelow(*Mesh, FTransform(Stand), 210.0, Post);
	FBox PostBox(ForceInit);
	for (const FBox& Each : Post)
	{
		PostBox += Each;
	}
	const FVector Reach = FVector(Mesh->GetBoundingBox().TransformBy(FTransform(Stand)).GetCenter() - PostBox.GetCenter()) * FVector(1.0, 1.0, 0.0);
	if (!TestTrue(TEXT("its post, and an arm reaching from it"), PostBox.IsValid && Reach.Size() > 50.0))
	{
		return false;
	}
	const FQuat Turn(FVector::UpVector, FMath::Atan2(-Side.Y, -Side.X) - FMath::Atan2(Reach.Y, Reach.X));
	const FVector PostAt = At + Side * 300.0;
	const FTransform Standing(Turn * Stand, PostAt - Turn.RotateVector(PostBox.GetCenter() * FVector(1.0, 1.0, 0.0)) + FVector(0.0, 0.0, At.Z - PostBox.Min.Z));
	const FBox Whole = Mesh->GetBoundingBox().TransformBy(Standing);
	FDreamCityBlocker Up;
	Up.Where = FTransform(Standing.GetRotation(), Standing.TransformPosition(Mesh->GetBoundingBox().GetCenter()));
	Up.HalfSize = Mesh->GetBoundingBox().GetExtent();
	Up.Mesh = Mesh;
	Up.MeshWhere = Standing;
	AddInfo(FString::Printf(TEXT("the lamp %.0f cm tall, its arm reaching %.0f cm over the lane"), Whole.GetSize().Z, Reach.Size()));
	// What a vehicle and a person go round: the post, near where it stands, and nothing over the lane's middle.
	for (const double Height : { 210.0, 400.0 })
	{
		TArray<FDreamCityBlockedGround> Ground;
		DreamCity::Agents::BlockedGround(Up, Height, 60.0, Ground);
		double Furthest = 0.0;
		bool bOverLane = false;
		for (const FDreamCityBlockedGround& Each : Ground)
		{
			Furthest = FMath::Max(Furthest, FVector::Dist2D(Each.At, PostAt));
			bOverLane |= FVector::Dist2D(Each.At, At) < 150.0 + Each.Radius;
		}
		TestTrue(FString::Printf(TEXT("under %.0f cm, its post: %d points, the furthest %.0f cm from it"), Height, Ground.Num(), Furthest), !Ground.IsEmpty() && Furthest < 100.0);
		TestFalse(FString::Printf(TEXT("under %.0f cm, nothing of it over the lane"), Height), bOverLane);
	}
	Agents->SetBlockers(Holder, { Up });
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("standing, its arm over the lane is driven under"), Covers());

	// Knocked over across the lane at a slant: all of it along the ground there, and nothing far off its length.
	const FVector Slant = (Side + Along).GetSafeNormal();
	const FQuat Down = FQuat(FVector::UpVector, FMath::Atan2(Slant.Y, Slant.X)) * FQuat::FindBetweenNormals(Tall, FVector::XAxisVector);
	const FTransform Lying(Down, At - Down.RotateVector(Mesh->GetBoundingBox().GetCenter()) + FVector(0.0, 0.0, 30.0));
	FDreamCityBlocker Fell;
	Fell.Where = FTransform(Lying.GetRotation(), Lying.TransformPosition(Mesh->GetBoundingBox().GetCenter()));
	Fell.HalfSize = Mesh->GetBoundingBox().GetExtent();
	Fell.Mesh = Mesh;
	Fell.MeshWhere = Lying;
	TArray<FDreamCityBlockedGround> Lies;
	DreamCity::Agents::BlockedGround(Fell, 210.0, 60.0, Lies);
	double Longest = 0.0;
	double Widest = 0.0;
	for (const FDreamCityBlockedGround& Each : Lies)
	{
		const FVector From = (Each.At - Fell.Where.GetLocation()) * FVector(1.0, 1.0, 0.0);
		Longest = FMath::Max(Longest, FMath::Abs(FVector::DotProduct(From, Slant)));
		Widest = FMath::Max(Widest, FMath::Abs(FVector::DotProduct(From, FVector::CrossProduct(FVector::UpVector, Slant))));
	}
	const double HalfTall = Tall.Dot(Mesh->GetBoundingBox().GetExtent());
	TestTrue(FString::Printf(TEXT("lying at a slant: along all its length (%.0f of %.0f cm)"), Longest, HalfTall), Longest > HalfTall - 100.0);
	const double LiesWide = DreamCity::Agents::FootprintOf(Fell).HalfWide;
	TestTrue(FString::Printf(TEXT("and no wider than it lies (%.0f cm off its length at most, its box %.0f)"), Widest, LiesWide), Widest <= LiesWide + 60.0);
	Agents->SetBlockers(Holder, { Fell });
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("knocked over across the lane, in its way"), Covers());
	Agents->SetBlockers(Holder, {});
	return true;
}

#endif
