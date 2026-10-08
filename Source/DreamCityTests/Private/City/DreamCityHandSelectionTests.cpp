// Copyright DreamMoon. All Rights Reserved.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityHandEdits.h"
#include "DreamCityOverrides.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityHandSelectionTests
{
	struct FWorldFixture
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		ADreamCityCellActor* Cell = World->SpawnActor<ADreamCityCellActor>();
		FString City = TEXT("/Game/Test/HandSelection");

		FWorldFixture()
		{
			Cell->City = City;
			for (int32 Group = 1; Group <= 3; ++Group)
			{
				FDreamCityCellPieces& Pieces = Cell->Pieces.AddDefaulted_GetRef();
				Pieces.Component = NewObject<UInstancedStaticMeshComponent>(Cell);
				Pieces.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Pieces.Component->SetupAttachment(Cell->GetRootComponent());
				Cell->AddInstanceComponent(Pieces.Component);
				Pieces.Component->RegisterComponent();
				for (int32 Index = 0; Index < 6; ++Index)
				{
					Pieces.Baked.Add(FTransform(FVector(Index * 200, Group * 1000, 0)));
					Pieces.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, Group * 100 + Index));
					Pieces.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, Group));
				}
				Pieces.Component->AddInstances(Pieces.Baked, false, true);
			}
		}
		~FWorldFixture() { World->DestroyWorld(false); }
		TArray<FDreamCityHandEdit> Edits() const { return DreamCity::HandEdits::Find(*World, City); }
		TArray<FDreamCityHandEdit> Select(const EDreamCityHandEdit Kind, const int64 Id) const
		{
			return Edits().FilterByPredicate([Kind, Id](const FDreamCityHandEdit& Edit)
			{
				return Edit.Kind == Kind && Edit.Instance == FDreamCityId(EDreamCityIdKind::Instance, Id);
			});
		}
		bool Has(const EDreamCityHandEdit Kind, const int64 Id) const { return Select(Kind, Id).Num() == 1; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandSelectionTest, "DreamCity.City.Overrides.SelectedHandEditsLeaveOtherRowsPending",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandSelectionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityHandSelectionTests;
	FWorldFixture Fixture;
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>();
	UInstancedStaticMeshComponent* First = Fixture.Cell->Pieces[0].Component;
	UInstancedStaticMeshComponent* Second = Fixture.Cell->Pieces[1].Component;
	UInstancedStaticMeshComponent* Third = Fixture.Cell->Pieces[2].Component;
	First->UpdateInstanceTransform(1, FTransform(FVector(200, 1000, 50)), true);
	First->UpdateInstanceTransform(2, FTransform(FVector(400, 1000, 70)), true);
	First->RemoveInstance(4);
	Second->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Second->UpdateInstanceTransform(1, FTransform(FVector(200, 2000, 90)), true);
	Third->UpdateInstanceTransform(1, FTransform(FVector(200, 3000, 110)), true);

	TestEqual(TEXT("one selected move adopted"), DreamCity::HandEdits::Adopt(Fixture.Select(EDreamCityHandEdit::Moved, 101), *Overrides), 1);
	TestFalse(TEXT("selected move resolved"), Fixture.Has(EDreamCityHandEdit::Moved, 101));
	TestTrue(TEXT("another move in that group remains"), Fixture.Has(EDreamCityHandEdit::Moved, 102));
	TestTrue(TEXT("unselected deletion remains"), Fixture.Has(EDreamCityHandEdit::Removed, 104));
	TestTrue(TEXT("unselected other group move remains"), Fixture.Has(EDreamCityHandEdit::Moved, 301));
	TestTrue(TEXT("unselected mesh swap remains"), Fixture.Has(EDreamCityHandEdit::MeshChanged, 201));
	TestEqual(TEXT("no unselected overrides recorded"), Overrides->Instances.Num(), 1);

	DreamCity::HandEdits::Revert(Fixture.Select(EDreamCityHandEdit::Moved, 102));
	TestFalse(TEXT("only selected move reverted"), Fixture.Has(EDreamCityHandEdit::Moved, 102));
	TestTrue(TEXT("revert preserves deletion"), Fixture.Has(EDreamCityHandEdit::Removed, 104));
	TestTrue(TEXT("revert preserves other group"), Fixture.Has(EDreamCityHandEdit::Moved, 301));

	DreamCity::HandEdits::Adopt(Fixture.Select(EDreamCityHandEdit::MeshChanged, 201), *Overrides);
	TestFalse(TEXT("selected mesh adopted"), Fixture.Has(EDreamCityHandEdit::MeshChanged, 201));
	TestTrue(TEXT("unselected move of same piece remains"), Fixture.Has(EDreamCityHandEdit::Moved, 201));
	TestTrue(TEXT("other mesh rows in same component remain"), Fixture.Has(EDreamCityHandEdit::MeshChanged, 202));
	TestTrue(TEXT("unselected removed piece still pending"), Fixture.Has(EDreamCityHandEdit::Removed, 104));
	const FDreamCityInstanceOverride* MeshOverride = Overrides->FindInstance(FDreamCityId(EDreamCityIdKind::Instance, 201));
	TestTrue(TEXT("only chosen identity gets sphere"), MeshOverride && MeshOverride->Mesh == TEXT("/Engine/BasicShapes/Sphere"));

	DreamCity::HandEdits::Revert(Fixture.Select(EDreamCityHandEdit::MeshChanged, 202));
	TestFalse(TEXT("selected mesh reverted"), Fixture.Has(EDreamCityHandEdit::MeshChanged, 202));
	TestTrue(TEXT("remaining mesh swaps stay pending"), Fixture.Has(EDreamCityHandEdit::MeshChanged, 203));
	for (const FDreamCityCellPieces& Pieces : Fixture.Cell->Pieces)
	{
		if (Pieces.Instances.Contains(FDreamCityId(EDreamCityIdKind::Instance, 202)))
		{
			TestEqual(TEXT("reverted piece really draws the cube"), Pieces.Component->GetStaticMesh()->GetName(), FString(TEXT("Cube")));
		}
		if (Pieces.Instances.Contains(FDreamCityId(EDreamCityIdKind::Instance, 201)))
		{
			TestEqual(TEXT("adopted piece still draws the sphere"), Pieces.Component->GetStaticMesh()->GetName(), FString(TEXT("Sphere")));
		}
	}

	DreamCity::HandEdits::Revert(Fixture.Select(EDreamCityHandEdit::Removed, 104));
	TestFalse(TEXT("selected removal restored"), Fixture.Has(EDreamCityHandEdit::Removed, 104));
	TestEqual(TEXT("restored group's original count"), First->GetInstanceCount(), 6);
	First->RemoveInstance(4);
	DreamCity::HandEdits::Adopt(Fixture.Select(EDreamCityHandEdit::Removed, 104), *Overrides);
	TestFalse(TEXT("adopted removal resolved"), Fixture.Has(EDreamCityHandEdit::Removed, 104));
	TestTrue(TEXT("removal adoption preserves another group"), Fixture.Has(EDreamCityHandEdit::Moved, 301));

	const FTransform Extra(FVector(9000, 9000, 0));
	Third->AddInstance(Extra, true);
	Third->AddInstance(Extra, true);
	TArray<FDreamCityHandEdit> Added = Fixture.Edits().FilterByPredicate([](const FDreamCityHandEdit& Edit) { return Edit.Kind == EDreamCityHandEdit::Added; });
	if (TestEqual(TEXT("identical extras are separate edits"), Added.Num(), 2))
	{
		Added.SetNum(1);
		DreamCity::HandEdits::Revert(Added);
		TestEqual(TEXT("only selected extra removed"), Third->GetInstanceCount(), 7);
		TestTrue(TEXT("extra revert preserves moved piece"), Fixture.Has(EDreamCityHandEdit::Moved, 301));
	}
	DreamCity::HandEdits::Revert(Fixture.Edits());
	TestEqual(TEXT("all remaining edits can then be reverted"), Fixture.Edits().Num(), 0);
	FTransform Adopted;
	First->GetInstanceTransform(1, Adopted, true);
	TestTrue(TEXT("revert keeps already adopted position"), Adopted.Equals(FTransform(FVector(200, 1000, 50)), 0.1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
