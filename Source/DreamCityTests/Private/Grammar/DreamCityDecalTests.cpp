// Copyright DreamMoon. All Rights Reserved.

// Decals as a bake keeps them: a slot that says Decal = true is a decal, tagged so; its pieces are gathered apart from any
// other of their mesh and drawn with nothing colliding with them and no shadow.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDecalSlotTest, "DreamCity.Grammar.Decal.ADecalSlotIsTaggedAndDrawnApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDecalSlotTest::RunTest(const FString& Parameters)
{
	const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(TEXT(R"DCK(kit "@test/kits/Ground"
{
    Stain  { Mesh = "/Game/Ground/SM_Flat"; Size = (100cm, 100cm, 1cm); Decal = true; }
    Slab   { Mesh = "/Game/Ground/SM_Flat"; Size = (100cm, 100cm, 1cm); Tags = ("paving"); }
}
)DCK"));
	const FDreamCityKit* Kit = Compiled.Kits.IsEmpty() ? nullptr : &Compiled.Kits[0];
	if (!TestFalse(TEXT("the kit compiles"), Compiled.HasErrors()) || !TestNotNull(TEXT("the kit"), Kit))
	{
		return false;
	}
	const FDreamCityKitSlot& Stain = Kit->Slots[Kit->FindSlot(TEXT("Stain"))];
	const FDreamCityKitSlot& Slab = Kit->Slots[Kit->FindSlot(TEXT("Slab"))];
	TestTrue(TEXT("a decal is one, and tagged so"), Stain.bDecal && Stain.Tags.Contains(DreamCity::Kit::DecalTag));
	TestTrue(TEXT("another piece is not"), !Slab.bDecal && !Slab.Tags.Contains(DreamCity::Kit::DecalTag));
	TestTrue(TEXT("Decal is true or false"), DreamCity::Dck::Compile(TEXT(R"DCK(kit "@test/kits/Bad" { Stain { Size = (1m, 1m, 1cm); Decal = 2; } })DCK")).HasErrors());

	// Pieces of the one mesh, a decal and not: two groups, the decal's said so.
	TArray<FDreamCityGrammarInstance> Instances;
	for (const TCHAR* Slot : { TEXT("Stain"), TEXT("Slab"), TEXT("Stain") })
	{
		FDreamCityGrammarInstance& Instance = Instances.AddDefaulted_GetRef();
		Instance.Slot = Slot;
		Instance.Transform = FTransform(FVector(100.0 * Instances.Num(), 0, 0));
		Instance.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Int(Instances.Num()).Build();
	}
	const TArray<FDreamCityPlacedPiece> Pieces = DreamCity::PlacePieces(Instances, Kit, [](const FDreamCityId&) { return nullptr; }, [](const FString&) { return true; });
	TestTrue(TEXT("the decal's pieces know they are"), Pieces.Num() == 3 && Pieces[0].bDecal && !Pieces[1].bDecal && Pieces[2].bDecal);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	for (const FDreamCityPlacedPiece& Piece : Pieces)
	{
		Target.AddPiece(Piece, FDreamCityId());
	}
	TestTrue(TEXT("gathered apart"), Groups.Num() == 2 && Groups[0].bDecal && Groups[0].Transforms.Num() == 2 && !Groups[1].bDecal && Groups[1].Transforms.Num() == 1);
	if (Groups.Num() == 2)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		Groups[0].Serialize(Writer);
		FMemoryReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		FDreamCityInstanceGroup Read;
		Read.Serialize(Reader);
		TestTrue(TEXT("saved and read back a decal's"), !Reader.IsError() && Reader.AtEnd() && Read.bDecal && Read.Transforms.Num() == 2);
	}

	// Drawn with nothing colliding with them, and no shadow.
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>();
	DreamCity::ApplyDecal(*Component, true);
	TestTrue(TEXT("a decal's mesh is not collided with and casts no shadow"), Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Component->CastShadow);
	UInstancedStaticMeshComponent* Other = NewObject<UInstancedStaticMeshComponent>();
	const ECollisionEnabled::Type Before = Other->GetCollisionEnabled();
	DreamCity::ApplyDecal(*Other, false);
	TestTrue(TEXT("another is left as it is"), Other->GetCollisionEnabled() == Before && Other->CastShadow);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
