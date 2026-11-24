// Copyright DreamMoon. All Rights Reserved.

// What of a mesh takes the ground under a height (DreamCity::Agents::FootprintBelow), as it stands: the library's lamp
// standing, its post and not its arm; knocked over, all of it along the ground; under a height over its top, all of it as it
// stands; and a cube, as high as the height asks and as wide as it is.

#include "DreamCityFootprintBelow.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFootprintBelowTests
{
	/** How far Boxes reach across the ground together, along X and along Y, cm. */
	FVector2D ReachOf(TConstArrayView<FBox> Boxes)
	{
		FBox2D All(ForceInit);
		for (const FBox& Each : Boxes)
		{
			All += FVector2D(Each.Min);
			All += FVector2D(Each.Max);
		}
		return All.bIsValid ? All.GetSize() : FVector2D::ZeroVector;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFootprintBelowTest, "DreamCity.Agents.FootprintBelow.WhatAMeshHasUnderAHeightAsItStands",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFootprintBelowTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Agents;
		const UStaticMesh* Lamp = LoadObject<UStaticMesh>(nullptr, TEXT("/DreamCity/Kits/Street/SM_Lamp.SM_Lamp"));
		const UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!TestTrue(TEXT("the library's lamp and the engine's cube"), Lamp && Cube))
		{
			return false;
		}
		// Standing: its tallest axis up.
		const FVector Size = Lamp->GetBoundingBox().GetSize();
		const FVector Tall = Size.X >= Size.Y && Size.X >= Size.Z ? FVector::XAxisVector : Size.Y >= Size.Z ? FVector::YAxisVector : FVector::ZAxisVector;
		const FQuat Stand = FQuat::FindBetweenNormals(Tall, FVector::ZAxisVector);
		const FTransform Standing(Stand, FVector(1000.0, 2000.0, 15.0));
		const FBox Whole = Lamp->GetBoundingBox().TransformBy(Standing);
		const FVector2D WholeReach(Whole.GetSize().X, Whole.GetSize().Y);
		TArray<FBox> Up;
		FootprintBelow(*Lamp, Standing, 210.0, Up);
		const FVector2D UpReach = ReachOf(Up);
		double UpTop = 0.0;
		for (const FBox& Each : Up)
		{
			UpTop = FMath::Max(UpTop, Each.Max.Z);
		}
		AddInfo(FString::Printf(TEXT("standing: %d boxes reaching %.0f by %.0f cm, up to %.0f cm over its foot; the lamp %.0f by %.0f by %.0f cm"), Up.Num(), UpReach.X,
			UpReach.Y, UpTop - Whole.Min.Z, WholeReach.X, WholeReach.Y, Whole.GetSize().Z));
		TestTrue(TEXT("standing: something of it takes the ground"), !Up.IsEmpty());
		TestTrue(TEXT("standing: its post, not its arm -- far less across than the lamp reaches"), UpReach.GetMax() < 0.5 * WholeReach.GetMax());
		TestTrue(TEXT("standing: as high as asked and no higher"), UpTop <= Whole.Min.Z + 210.0 + 0.01);

		// Knocked over, lying along X: all of it along the ground.
		const FTransform Lying(FQuat(FVector::YAxisVector, UE_HALF_PI) * Stand, FVector(1000.0, 2000.0, 30.0));
		TArray<FBox> Down;
		FootprintBelow(*Lamp, Lying, 210.0, Down);
		const FVector2D DownReach = ReachOf(Down);
		const FBox Fallen = Lamp->GetBoundingBox().TransformBy(Lying);
		AddInfo(FString::Printf(TEXT("lying: %d boxes reaching %.0f by %.0f cm; the lamp %.0f by %.0f cm across the ground"), Down.Num(), DownReach.X, DownReach.Y,
			Fallen.GetSize().X, Fallen.GetSize().Y));
		TestTrue(TEXT("lying: all its length along the ground"), DownReach.X >= Fallen.GetSize().X - 1.0);

		// Under a height over its top: all of it, as it stands.
		TArray<FBox> All;
		FootprintBelow(*Lamp, Standing, 2000.0, All);
		const FVector2D AllReach = ReachOf(All);
		TestTrue(FString::Printf(TEXT("under more than its height: all it reaches (%.0f by %.0f cm)"), AllReach.X, AllReach.Y),
			AllReach.X >= WholeReach.X - 1.0 && AllReach.Y >= WholeReach.Y - 1.0);

		// A metre's cube under half a metre: as wide as it is, half as high.
		TArray<FBox> Low;
		const FTransform At(FVector(0.0, 0.0, 100.0));
		FootprintBelow(*Cube, At, 50.0, Low);
		const FBox CubeBox = Cube->GetBoundingBox().TransformBy(At);
		TestTrue(TEXT("a cube: one box as wide as it, half as high"), Low.Num() == 1 && Low[0].Min.Equals(CubeBox.Min, 0.01)
			&& FMath::IsNearlyEqual(Low[0].Max.Z, CubeBox.Min.Z + 50.0, 0.01) && FMath::IsNearlyEqual(Low[0].Max.X, CubeBox.Max.X, 0.01));
		// Asked again where it stands elsewhere: what it is made of kept, where it is taken anew.
		TArray<FBox> Moved;
		FootprintBelow(*Cube, FTransform(FVector(500.0, 0.0, 100.0)), 50.0, Moved);
		TestTrue(TEXT("a cube moved: its box moved with it"), Moved.Num() == 1 && FMath::IsNearlyEqual(Moved[0].Min.X, Low[0].Min.X + 500.0, 0.01));
		return true;
	}
}

#endif
