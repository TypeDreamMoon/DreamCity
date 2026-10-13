// Copyright DreamMoon. All Rights Reserved.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityHandEdits.h"
#include "DreamCityOverrides.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityHandAlignmentTests
{
	struct FWorldFixture
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		ADreamCityCellActor* Cell = World->SpawnActor<ADreamCityCellActor>();
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Cell);
		FString City = TEXT("/Game/Test/HandAlignment");

		explicit FWorldFixture(const int32 PieceCount = 3)
		{
			Cell->City = City;
			Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Component->SetupAttachment(Cell->GetRootComponent());
			Cell->AddInstanceComponent(Component);
			Component->RegisterComponent();
			Component->SetWorldTransform(FTransform(FVector(17, 23, 29)));
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetVisibility(false);
			FDreamCityCellPieces& Pieces = Cell->Pieces.AddDefaulted_GetRef();
			Pieces.Component = Component;
			for (int32 Index = 0; Index < PieceCount; ++Index)
			{
				Pieces.Baked.Add(FTransform(FVector(Index * 200, 0, 0)));
				Pieces.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 100 + Index));
				Pieces.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, 1));
			}
			Component->AddInstances(Pieces.Baked, false, true);
		}
		~FWorldFixture() { World->DestroyWorld(false); }
		TArray<FDreamCityHandEdit> Edits() const { return DreamCity::HandEdits::Find(*World, City); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandAlignmentTest, "DreamCity.City.Overrides.MeshSelectionPreservesUnselectedIdentitiesAfterAnAnchorIsSplit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandAlignmentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityHandAlignmentTests;
	for (const bool bAdopt : { false, true })
	{
		for (const bool bRemoved : { false, true })
		{
			FWorldFixture Fixture;
			const FString Context = FString::Printf(TEXT("%s with %s"), bAdopt ? TEXT("adopt") : TEXT("revert"), bRemoved ? TEXT("a removal") : TEXT("crossed positions"));
			if (bRemoved)
			{
				Fixture.Component->RemoveInstance(0);
				Fixture.Component->UpdateInstanceTransform(1, FTransform(FVector(450, 0, 0)), true);
			}
			else
			{
				Fixture.Component->UpdateInstanceTransform(0, FTransform(FVector(50, 0, 0)), true);
				Fixture.Component->UpdateInstanceTransform(2, FTransform(FVector(0, 0, 0)), true);
			}
			Fixture.Component->AddInstance(FTransform(FVector(900, 0, 0)), true);
			Fixture.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			const TArray<FDreamCityHandEdit> Before = Fixture.Edits();
			const FDreamCityId Anchor(EDreamCityIdKind::Instance, 101);
			const TArray<FDreamCityHandEdit> Selected = Before.FilterByPredicate([Anchor](const FDreamCityHandEdit& Edit)
			{
				return Edit.Kind == EDreamCityHandEdit::MeshChanged && Edit.Instance == Anchor;
			});
			if (!TestEqual(Context + TEXT(": one anchor selected"), Selected.Num(), 1))
			{
				return false;
			}
			TestTrue(Context + TEXT(": C starts with its own move"), Before.ContainsByPredicate([](const FDreamCityHandEdit& Edit)
			{
				return Edit.Kind == EDreamCityHandEdit::Moved && Edit.Instance == FDreamCityId(EDreamCityIdKind::Instance, 102);
			}));
			if (bAdopt)
			{
				UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>();
				TestEqual(Context + TEXT(": one override adopted"), DreamCity::HandEdits::Adopt(Selected, *Overrides), 1);
				TestEqual(Context + TEXT(": no unselected overrides"), Overrides->Instances.Num(), 1);
			}
			else
			{
				DreamCity::HandEdits::Revert(Selected);
			}
			const TArray<FDreamCityHandEdit> After = Fixture.Edits();
			TestEqual(Context + TEXT(": only the selected row disappears"), After.Num(), Before.Num() - 1);
			for (const FDreamCityHandEdit& Pending : Before)
			{
				if (Pending.Kind == EDreamCityHandEdit::MeshChanged && Pending.Instance == Anchor)
				{
					continue;
				}
				TestTrue(Context + TEXT(": unselected row retains identity and transforms"), After.ContainsByPredicate([&Pending](const FDreamCityHandEdit& Edit)
				{
					return Edit.Kind == Pending.Kind && Edit.Instance == Pending.Instance && Edit.Lot == Pending.Lot
						&& Edit.Now.Equals(Pending.Now, 0.1) && Edit.Baked.Equals(Pending.Baked, 0.1) && Edit.Mesh == Pending.Mesh;
				}));
			}
			TestTrue(Context + TEXT(": the source component is reused"), Fixture.Cell->Pieces[0].Component == Fixture.Component);
			for (const FDreamCityCellPieces& Pieces : Fixture.Cell->Pieces)
			{
				TestTrue(Context + TEXT(": split component is registered and owned"), Pieces.Component->IsRegistered()
					&& Pieces.Component->GetOwner() == Fixture.Cell && Fixture.Cell->GetInstanceComponents().Contains(Pieces.Component));
				TestTrue(Context + TEXT(": template state and transform survive"), !Pieces.Component->IsVisible()
					&& Pieces.Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision
					&& Pieces.Component->GetComponentTransform().Equals(FTransform(FVector(17, 23, 29)), 0.1));
			}
			DreamCity::HandEdits::Revert(After);
			TestEqual(Context + TEXT(": remaining rows can be reverted"), Fixture.Edits().Num(), 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandMeshMaterialsTest, "DreamCity.City.Overrides.SelectedMeshUsesItsOwnMaterialBaseline",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandMeshMaterialsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityHandAlignmentTests;
	for (const bool bAdopt : { false, true })
	{
		FWorldFixture Fixture;
		const FString MaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
		UMaterialInterface* Baseline = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
		UMaterialInterface* Changed = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
		if (!TestNotNull(TEXT("baseline material loads"), Baseline) || !TestNotNull(TEXT("changed material loads"), Changed))
		{
			return false;
		}
		Fixture.Cell->Pieces[0].Materials.Add(MaterialPath);
		Fixture.Component->SetMaterial(0, Changed);
		Fixture.Component->SetMaterial(1, Changed);
		Fixture.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		const FDreamCityId SelectedId(EDreamCityIdKind::Instance, 101);
		const TArray<FDreamCityHandEdit> Selected = Fixture.Edits().FilterByPredicate([SelectedId](const FDreamCityHandEdit& Edit)
		{
			return Edit.Kind == EDreamCityHandEdit::MeshChanged && Edit.Instance == SelectedId;
		});
		if (!TestEqual(TEXT("one mesh selected"), Selected.Num(), 1))
		{
			return false;
		}
		if (bAdopt)
		{
			UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>();
			DreamCity::HandEdits::Adopt(Selected, *Overrides);
		}
		else
		{
			DreamCity::HandEdits::Revert(Selected);
		}
		TestEqual(TEXT("unambiguous groups do not split per piece"), Fixture.Cell->Pieces.Num(), 2);
		for (const FDreamCityCellPieces& Pieces : Fixture.Cell->Pieces)
		{
			if (Pieces.Instances.Contains(SelectedId))
			{
				TestEqual(TEXT("selected mesh drops stale material slots"), Pieces.Component->GetNumOverrideMaterials(), bAdopt ? 0 : 1);
				TestTrue(TEXT("selected mesh draws the correct material"), Pieces.Component->GetMaterial(0)
					== (bAdopt ? Pieces.Component->GetStaticMesh()->GetMaterial(0) : Baseline));
			}
			else
			{
				TestEqual(TEXT("unselected material slots remain"), Pieces.Component->GetNumOverrideMaterials(), 2);
				TestTrue(TEXT("unselected material remains"), Pieces.Component->GetMaterial(0) == Changed);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandRemovedMeshTest, "DreamCity.City.Overrides.RevertingARemovalRestoresItsBakedMesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandRemovedMeshTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityHandAlignmentTests;
	for (const bool bRevertAll : { false, true })
	{
		FWorldFixture Fixture;
		Fixture.Component->RemoveInstance(0);
		Fixture.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		const TArray<FDreamCityHandEdit> Before = Fixture.Edits();
		TestEqual(TEXT("one removal and two mesh changes found"), Before.Num(), 3);
		const TArray<FDreamCityHandEdit> Selected = Before.FilterByPredicate([bRevertAll](const FDreamCityHandEdit& Edit)
		{
			return bRevertAll || Edit.Kind == EDreamCityHandEdit::Removed;
		});
		DreamCity::HandEdits::Revert(Selected);
		const TArray<FDreamCityHandEdit> After = Fixture.Edits();
		TestEqual(TEXT("only unselected mesh changes remain"), After.Num(), bRevertAll ? 0 : 2);
		const FDreamCityId Restored(EDreamCityIdKind::Instance, 100);
		TestFalse(TEXT("restored removal does not become a new mesh edit"), After.ContainsByPredicate([Restored](const FDreamCityHandEdit& Edit)
		{
			return Edit.Instance == Restored;
		}));
		for (const FDreamCityCellPieces& Pieces : Fixture.Cell->Pieces)
		{
			if (Pieces.Instances.Contains(Restored))
			{
				TestEqual(TEXT("restored piece draws its baked cube"), Pieces.Component->GetStaticMesh()->GetName(), FString(TEXT("Cube")));
			}
			else if (!bRevertAll)
			{
				TestEqual(TEXT("unselected pieces still draw their sphere"), Pieces.Component->GetStaticMesh()->GetName(), FString(TEXT("Sphere")));
			}
		}
		DreamCity::HandEdits::Revert(After);
		TestEqual(TEXT("all remaining mesh changes can be reverted"), Fixture.Edits().Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandLargeGroupTest, "DreamCity.City.Overrides.AdoptingOneRowOfALargeAmbiguousGroupSplitsOnlyThePiecesInvolved",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandLargeGroupTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityHandAlignmentTests;
	constexpr int32 Count = 300;
	constexpr int32 First = 100;
	for (const bool bAdopt : { false, true })
	{
		FWorldFixture Fixture(Count);
		const FString Context = bAdopt ? TEXT("adopt") : TEXT("revert");

		// Two pieces cross, the first moved a little and the third onto where the first was baked, with the piece the
		// selection takes out between them. Every piece now draws another mesh, and one is added past the end.
		Fixture.Component->UpdateInstanceTransform(First, FTransform(FVector(First * 200 + 50, 0, 0)), true);
		Fixture.Component->UpdateInstanceTransform(First + 2, FTransform(FVector(First * 200, 0, 0)), true);
		Fixture.Component->AddInstance(FTransform(FVector(Count * 200 + 5000, 0, 0)), true);
		Fixture.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		const TArray<FDreamCityHandEdit> Before = Fixture.Edits();
		TestEqual(Context + TEXT(": a mesh change for every piece, two moves and the added piece"), Before.Num(), Count + 3);

		const FDreamCityId Anchor(EDreamCityIdKind::Instance, 100 + First + 1);
		const TArray<FDreamCityHandEdit> Selected = Before.FilterByPredicate([Anchor](const FDreamCityHandEdit& Edit)
		{
			return Edit.Kind == EDreamCityHandEdit::MeshChanged && Edit.Instance == Anchor;
		});
		if (!TestEqual(Context + TEXT(": one anchor selected"), Selected.Num(), 1))
		{
			return false;
		}
		if (bAdopt)
		{
			UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>();
			TestEqual(Context + TEXT(": one override adopted"), DreamCity::HandEdits::Adopt(Selected, *Overrides), 1);
		}
		else
		{
			DreamCity::HandEdits::Revert(Selected);
		}

		// Nothing else changed its identity or its transform.
		const TArray<FDreamCityHandEdit> After = Fixture.Edits();
		TestEqual(Context + TEXT(": only the selected row disappears"), After.Num(), Before.Num() - 1);
		int32 Lost = 0;
		for (const FDreamCityHandEdit& Pending : Before)
		{
			if (Pending.Kind == EDreamCityHandEdit::MeshChanged && Pending.Instance == Anchor)
			{
				continue;
			}
			Lost += After.ContainsByPredicate([&Pending](const FDreamCityHandEdit& Edit)
			{
				return Edit.Kind == Pending.Kind && Edit.Instance == Pending.Instance && Edit.Lot == Pending.Lot
					&& Edit.Now.Equals(Pending.Now, 0.1) && Edit.Baked.Equals(Pending.Baked, 0.1) && Edit.Mesh == Pending.Mesh;
			}) ? 0 : 1;
		}
		TestEqual(Context + TEXT(": every unselected row keeps its identity and transforms"), Lost, 0);

		// The pieces that cross, and the one taken out, stand alone; the rest are still one instanced component.
		int32 Largest = 0;
		for (const FDreamCityCellPieces& Pieces : Fixture.Cell->Pieces)
		{
			Largest = FMath::Max(Largest, Pieces.Component->GetInstanceCount());
			TestTrue(Context + TEXT(": a component is registered and owned"), Pieces.Component->IsRegistered() && Pieces.Component->GetOwner() == Fixture.Cell);
		}
		TestTrue(FString::Printf(TEXT("%s: a few components, not one a piece (%d)"), *Context, Fixture.Cell->Pieces.Num()), Fixture.Cell->Pieces.Num() <= 5);
		TestTrue(FString::Printf(TEXT("%s: the rest of the pieces stay together (%d of %d)"), *Context, Largest, Count), Largest >= Count - 5);

		DreamCity::HandEdits::Revert(After);
		TestEqual(Context + TEXT(": the remaining rows can be reverted"), Fixture.Edits().Num(), 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
