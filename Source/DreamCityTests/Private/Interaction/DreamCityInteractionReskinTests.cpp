// Copyright DreamMoon. All Rights Reserved.

// A piece drawn with other materials than its own: by Nanite only while all of them are opaque or masked -- a shop's window
// glass is not -- and a body's drawing taking none of the last piece's materials.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionReskinTests
{
	const TCHAR* const GlassPath = TEXT("/DreamCity/Kits/Materials/MI_ShopGlassClear.MI_ShopGlassClear");

	/** What of the world holds the pieces drawn moved or changed, if anything does. */
	AActor* MovedHolder(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->GetName().StartsWith(TEXT("DreamCityMovedPieces")))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** The instanced mesh drawing the changed pieces of Mesh, there being one. */
	UInstancedStaticMeshComponent* DrawnChanged(UWorld& World, const UStaticMesh* Mesh, const UMaterialInterface* Material)
	{
		AActor* Holder = MovedHolder(World);
		TArray<UInstancedStaticMeshComponent*> Components;
		if (Holder)
		{
			Holder->GetComponents(Components);
		}
		for (UInstancedStaticMeshComponent* Each : Components)
		{
			if (Each->GetStaticMesh() == Mesh && Each->GetInstanceCount() > 0 && (Each->GetNumOverrideMaterials() > 0 ? Each->GetMaterial(0) == Material : Material == nullptr))
			{
				return Each;
			}
		}
		return nullptr;
	}

	/** Two of City's street pieces that do not move. */
	bool TwoStill(const UDreamCityData& City, FDreamCityId& OutFirst, FDreamCityId& OutSecond)
	{
		const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(City.Interaction);
		TArray<FDreamCityId, TInlineAllocator<2>> Found;
		for (const FDreamCityInstanceGroup& Group : City.StreetPieces)
		{
			for (const FDreamCityId& Each : Group.Instances)
			{
				if (!Moving.Contains(Each) && Found.Num() < 2)
				{
					Found.Add(Each);
				}
			}
		}
		if (Found.Num() < 2)
		{
			return false;
		}
		OutFirst = Found[0];
		OutSecond = Found[1];
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractReskinNaniteTest, "DreamCity.Interact.Pieces.APieceChangedToGlassIsNotDrawnByNanite",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractReskinNaniteTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UMaterialInterface* Glass = LoadObject<UMaterialInterface>(nullptr, GlassPath);
		FDreamCityId First;
		FDreamCityId Second;
		if (!Data || !Cube || !TestNotNull(TEXT("the shop's glass"), Glass) || !TestTrue(TEXT("two pieces of the town's"), TwoStill(*Data, First, Second)))
		{
			return false;
		}
		if (!TestFalse(TEXT("the glass neither opaque nor masked"), IsOpaqueOrMaskedBlendMode(*Glass)))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		// One drawn a cube of glass, one a cube as it is.
		UMaterialInterface* const Glazed[] = { Glass };
		TestTrue(TEXT("one changed to glass"), Interaction->ReskinPiece(*Data, First, Cube, Glazed, TEXT("Shop.1")));
		TestTrue(TEXT("one changed as it is"), Interaction->ReskinPiece(*Data, Second, Cube, {}, TEXT("Shop.1")));
		const UInstancedStaticMeshComponent* OfGlass = DrawnChanged(World.Get(), Cube, Glass);
		const UInstancedStaticMeshComponent* AsItIs = DrawnChanged(World.Get(), Cube, nullptr);
		TestTrue(TEXT("the glass not drawn by Nanite"), OfGlass && OfGlass->IsDisallowNanite());
		TestTrue(TEXT("the other as Nanite may"), AsItIs && AsItIs != OfGlass && !AsItIs->IsDisallowNanite());

		// A body given glass, then a piece of its own mesh's materials: nothing of the glass left on it, Nanite allowed again.
		ADreamCityPieceActor* Body = World.Get().SpawnActor<ADreamCityPieceActor>();
		Body->TakeUp(Cube, Glazed, {}, FTransform(FVector(0.0, 0.0, 5000.0)), 0.0);
		TestTrue(TEXT("a body of glass not drawn by Nanite"), Body->Drawn->IsDisallowNanite() && Body->Drawn->GetMaterial(0) == Glass);
		Body->PutAway();
		Body->TakeUp(Cube, {}, {}, FTransform(FVector(0.0, 0.0, 5000.0)), 0.0);
		TestTrue(TEXT("taken up again, none of the glass kept"), Body->Drawn->GetNumOverrideMaterials() == 0 && Body->Drawn->GetMaterial(0) != Glass);
		TestFalse(TEXT("and Nanite allowed"), Body->Drawn->IsDisallowNanite());
		return true;
	}

}

#endif
