// Copyright DreamMoon. All Rights Reserved.

// Hand-placed actors saved as a kit's pack and placed again from it: the pieces written into the kit's text and read back as
// they were, and the actors placed from the pack standing where the hand put them -- of a slot that turns nothing, turned to
// the bit as they were set; of a slot whose mesh is turned, and of a mesh by its path, as near as a turn reads back.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "KitEditor/DreamCityPackActors.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPackActorsTests
{
	const TCHAR* const Kit = TEXT(R"DCK(kit "@test/kits/Packs"
{
    Cube   { Mesh = "/Engine/BasicShapes/Cube"; Size = (100cm, 100cm, 100cm); Pivot = (50cm, 50cm, 50cm); Up = Y; }
    Turned { Mesh = "/Engine/BasicShapes/Cone"; Size = (100cm, 100cm, 100cm); Pivot = (50cm, 50cm, 0); Forward = Y; Up = Z; }
}
)DCK");

	/** An actor placed by hand: its rotation and scale typed in, as the details panel sets them. */
	AStaticMeshActor* Place(UWorld& World, const TCHAR* Mesh, const FVector& At, const FRotator& Rotation, const FVector& Scale)
	{
		AStaticMeshActor* Actor = World.SpawnActor<AStaticMeshActor>(At, FRotator::ZeroRotator);
		if (Actor)
		{
			UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
			Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh));
			Component->SetRelativeRotation_Direct(Rotation);
			Component->SetRelativeScale3D_Direct(Scale);
			Component->UpdateComponentToWorld();
		}
		return Actor;
	}
}

using namespace DreamCityPackActorsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPackActorsTest, "DreamCity.Editor.Pack.ActorsSavedAsAPackComeBackWhereTheyStood",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPackActorsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	// Two cubes of the kit's slot, a cylinder no slot draws, and a cone of a slot whose mesh is turned; the cone selected last.
	const TArray<AStaticMeshActor*> Hand =
	{
		Place(*World, TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(123.25, -45.5, 10.0), FRotator(0.0, 37.5, 0.0), FVector(1.0, 1.0, 1.5)),
		Place(*World, TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(300.0, 20.125, 0.0), FRotator(10.0, 200.5, -5.0), FVector(0.75)),
		Place(*World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(180.0, 140.0, 5.0), FRotator(0.0, 90.0, 0.0), FVector::OneVector),
		Place(*World, TEXT("/Engine/BasicShapes/Cone.Cone"), FVector(-50.0, 60.5, 0.0), FRotator(0.0, 15.0, 0.0), FVector(1.0, 2.0, 1.0)),
	};
	if (!TestFalse(TEXT("the shapes are there"), Hand.Contains(nullptr) || !Hand.Last()->GetStaticMeshComponent()->GetStaticMesh()))
	{
		return false;
	}
	const FDreamCityDckResult Read = DreamCity::Dck::Compile(Kit);
	const FDreamCityKit* Packs = Read.Find(TEXT("@test/kits/Packs"));
	if (!TestTrue(TEXT("the kit compiles"), Packs && !Read.HasErrors()))
	{
		return false;
	}
	const TArray<const AStaticMeshActor*> Actors(Hand);
	const FVector Origin = DreamCityEditor::Packs::OriginOf(Actors);
	TestTrue(TEXT("the origin where the last selected stands, at the lowest foot"), Origin.X == -50.0 && Origin.Y == 60.5 && Origin.Z < 1.0);
	const TArray<FDreamCityKitPackMember> Pieces = DreamCityEditor::Packs::PiecesOf(Actors, *Packs, Origin);
	if (!TestEqual(TEXT("a piece of each"), Pieces.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("each by its slot, or by its mesh"), Pieces[0].Slot == TEXT("Cube") && Pieces[1].Slot == TEXT("Cube") && Pieces[2].Slot.IsNone()
		&& Pieces[2].Mesh == TEXT("/Engine/BasicShapes/Cylinder") && Pieces[3].Slot == TEXT("Turned"));
	TestTrue(TEXT("a cube turned as it was set"), Pieces[1].Rotation == FRotator(10.0, 200.5, -5.0));

	// Written into the kit, read back as it was written.
	const FDreamCityDckEdit Saved = DreamCity::Dck::SetPack(Kit, TEXT("@test/kits/Packs"), TEXT("Set"), {}, Pieces);
	const FDreamCityDckResult Again = DreamCity::Dck::Compile(Saved.Text);
	const FDreamCityKit* Written = Again.Find(TEXT("@test/kits/Packs"));
	const int32 Set = Written ? Written->FindSlot(TEXT("Set")) : INDEX_NONE;
	if (!TestTrue(FString::Printf(TEXT("saved as a pack of the kit (%s)"), *Saved.Error), Saved.Succeeded() && !Again.HasErrors() && Set != INDEX_NONE && Written->Slots[Set].IsPack()))
	{
		return false;
	}
	const FDreamCityKitSlot& Pack = Written->Slots[Set];
	bool bAsWritten = Pack.Members.Num() == Pieces.Num();
	for (int32 Index = 0; bAsWritten && Index < Pieces.Num(); ++Index)
	{
		const FDreamCityKitPackMember& A = Pieces[Index];
		const FDreamCityKitPackMember& B = Pack.Members[Index];
		bAsWritten = A.Slot == B.Slot && A.Mesh == B.Mesh && A.At == B.At && A.Rotation == B.Rotation && A.Scale == B.Scale;
	}
	TestTrue(TEXT("read back as written, to the bit"), bAsWritten);

	// Placed again where it was saved from: each where the hand put it.
	const TArray<AStaticMeshActor*> Placed = DreamCityEditor::Packs::Spawn(*World, *Written, TEXT("@test/kits/Packs"), Pack, Origin);
	if (!TestEqual(TEXT("an actor for each piece"), Placed.Num(), Hand.Num()))
	{
		return false;
	}
	for (int32 Index = 0; Index < Hand.Num(); ++Index)
	{
		const UStaticMeshComponent* Was = Hand[Index]->GetStaticMeshComponent();
		const UStaticMeshComponent* Is = Placed[Index]->GetStaticMeshComponent();
		TestTrue(FString::Printf(TEXT("piece %d drawn with its mesh"), Index), Is->GetStaticMesh() == Was->GetStaticMesh());
		TestTrue(FString::Printf(TEXT("piece %d where the hand put it"), Index), Is->GetComponentTransform().Equals(Was->GetComponentTransform(), 1e-4));
		FString PackKit;
		FString PackName;
		TestTrue(FString::Printf(TEXT("piece %d tagged with its pack"), Index), DreamCityEditor::Packs::PackOf(*Placed[Index], PackKit, PackName) && PackKit == TEXT("@test/kits/Packs")
			&& PackName == TEXT("Set"));
	}
	TestTrue(TEXT("of a slot that turns nothing, and of a mesh by its path, turned to the bit as set"),
		Placed[0]->GetStaticMeshComponent()->GetRelativeRotation() == Hand[0]->GetStaticMeshComponent()->GetRelativeRotation()
		&& Placed[1]->GetStaticMeshComponent()->GetRelativeRotation() == Hand[1]->GetStaticMeshComponent()->GetRelativeRotation()
		&& Placed[2]->GetStaticMeshComponent()->GetRelativeRotation() == Hand[2]->GetStaticMeshComponent()->GetRelativeRotation());
	return true;
}

#endif
