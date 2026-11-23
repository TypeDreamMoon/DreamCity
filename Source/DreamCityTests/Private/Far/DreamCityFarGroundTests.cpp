// Copyright DreamMoon. All Rights Reserved.

// A city's ground as its far view draws it (DreamCity::Far::GroundOf, UDreamCityData::FarGround): the topmost ground at each
// sample -- a viaduct's deck over the road under it -- what it is, a marking no ground; a corner none covers as high as its
// neighbour; and drawn by the far view a patch a cell with ground.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityFarComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarGroundTests
{
	/** A flat rectangle of a kind at a height, two triangles. */
	FDreamCitySurfaceMesh Rectangle(const EDreamCitySurfaceKind Kind, const FVector2D& Min, const FVector2D& Max, const float Z)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		Surface.Positions = { FVector3f(Min.X, Min.Y, Z), FVector3f(Max.X, Min.Y, Z), FVector3f(Max.X, Max.Y, Z), FVector3f(Min.X, Max.Y, Z) };
		Surface.Indices = { 0, 1, 2, 0, 2, 3 };
		return Surface;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarGroundTest, "DreamCity.Far.Ground.TheTopmostGroundSampledAndWhatItIs",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarGroundTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Far;
		// Over 32 by 16 m sampled every 8 m: a road over the west half, a viaduct's deck 6 m over its north, a park and water
		// in the east, a marking over everything -- and the east's middle row nothing.
		TArray<FDreamCitySurfaceMesh> Surfaces;
		Surfaces.Add(Rectangle(EDreamCitySurfaceKind::Carriageway, { 0.0, 0.0 }, { 1600.0, 1600.0 }, 100.0f));
		Surfaces.Add(Rectangle(EDreamCitySurfaceKind::Viaduct, { 0.0, 800.0 }, { 1600.0, 1600.0 }, 700.0f));
		Surfaces.Add(Rectangle(EDreamCitySurfaceKind::Park, { 1600.0, 0.0 }, { 2400.0, 800.0 }, 50.0f));
		Surfaces.Add(Rectangle(EDreamCitySurfaceKind::Water, { 2400.0, 0.0 }, { 3200.0, 800.0 }, -100.0f));
		Surfaces.Add(Rectangle(EDreamCitySurfaceKind::Marking, { 0.0, 0.0 }, { 3200.0, 1600.0 }, 2000.0f));
		const FDreamCityFarGround Ground = GroundOf(Surfaces, FBox2D(FVector2D(0.0, 0.0), FVector2D(3200.0, 1600.0)), 800.0);
		if (!TestFalse(TEXT("sampled"), Ground.IsEmpty()) || !TestTrue(TEXT("four by two squares"), Ground.Width == 4 && Ground.Height == 2))
		{
			return false;
		}
		TestEqual(TEXT("the road's south square, a road"), Ground.KindAt(0, 0), EDreamCityFarGroundKind::Road);
		TestEqual(TEXT("under the deck: the deck, a road"), Ground.KindAt(1, 1), EDreamCityFarGroundKind::Road);
		TestEqual(TEXT("the park, green"), Ground.KindAt(2, 0), EDreamCityFarGroundKind::Green);
		TestEqual(TEXT("the water"), Ground.KindAt(3, 0), EDreamCityFarGroundKind::Water);
		TestEqual(TEXT("where only the marking is, nothing"), Ground.KindAt(3, 1), EDreamCityFarGroundKind::None);
		TestEqual(TEXT("the road's corner, as high as the road"), Ground.HeightAt(0, 0), 100.0f);
		TestEqual(TEXT("the deck's corner, as high as the deck, not the road under it"), Ground.HeightAt(1, 2), 700.0f);
		TestEqual(TEXT("not as high as the marking"), Ground.HeightAt(3, 0) < 1000.0f, true);
		TestTrue(TEXT("a corner none covers, as high as one beside it"), Ground.HeightAt(4, 2) == Ground.HeightAt(4, 1) || Ground.HeightAt(4, 2) == Ground.HeightAt(3, 2));
		TestEqual(TEXT("a marking is no ground"), GroundKindOf(EDreamCitySurfaceKind::Marking), EDreamCityFarGroundKind::None);
		TestEqual(TEXT("a building is no ground"), GroundKindOf(EDreamCitySurfaceKind::Building), EDreamCityFarGroundKind::None);

		// A baked town: its ground kept, and drawn a patch a cell that has some.
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestFalse(TEXT("a baked town's ground kept"), Data->FarGround.IsEmpty()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("its ground drawn, a patch a cell"), CityActor->Far->NumGroundPatches() > 0);
		return true;
	}
}

#endif
