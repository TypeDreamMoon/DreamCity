// Copyright DreamMoon. All Rights Reserved.

// How a piece collides, as a bake keeps it (Kits.md, How a piece collides): the pieces of a slot that says how they collide
// are gathered apart from the others of their mesh, the group saying so, and saved and read back so; a kit that says nothing
// of it gathers its pieces as it always did.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCollisionGroupsTests
{
	/** Each of Slots placed once, in order, a metre apart, and gathered as a bake gathers them. */
	TArray<FDreamCityInstanceGroup> Gather(const FDreamCityKit& Kit, std::initializer_list<const TCHAR*> Slots, TArray<FDreamCityPlacedPiece>& OutPieces)
	{
		TArray<FDreamCityGrammarInstance> Instances;
		for (const TCHAR* Slot : Slots)
		{
			FDreamCityGrammarInstance& Instance = Instances.AddDefaulted_GetRef();
			Instance.Slot = Slot;
			Instance.Transform = FTransform(FVector(100.0 * Instances.Num(), 0, 0));
			Instance.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Int(Instances.Num()).Build();
		}
		OutPieces = DreamCity::PlacePieces(Instances, &Kit, [](const FDreamCityId&) { return nullptr; }, [](const FString&) { return true; });
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Groups;
		FDreamCityBuildingTarget Target(Surfaces, Groups);
		for (const FDreamCityPlacedPiece& Piece : OutPieces)
		{
			Target.AddPiece(Piece, FDreamCityId());
		}
		return Groups;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionGroupsTest, "DreamCity.Collision.Groups.PiecesOfASlotThatSaysHowTheyCollideAreGatheredApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionGroupsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionGroupsTests;
	// Three slots of one window mesh: the front's glass a body of its own, a window above saying nothing, and a blind one
	// colliding with nothing.
	const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(TEXT(R"DCK(kit "@test/kits/Windows"
{
    Front  { Mesh = "/Game/Kit/SM_Window"; Size = (200cm, 250cm, 10cm); Collision = Own; }
    Upper  { Mesh = "/Game/Kit/SM_Window"; Size = (200cm, 250cm, 10cm); }
    Blind  { Mesh = "/Game/Kit/SM_Window"; Size = (200cm, 250cm, 10cm); Collision = None; }
}
)DCK"));
	const FDreamCityKit* Kit = Compiled.Kits.IsEmpty() ? nullptr : &Compiled.Kits[0];
	if (!TestFalse(TEXT("the kit compiles"), Compiled.HasErrors()) || !TestNotNull(TEXT("the kit"), Kit))
	{
		return false;
	}
	TArray<FDreamCityPlacedPiece> Pieces;
	const TArray<FDreamCityInstanceGroup> Groups = Gather(*Kit, { TEXT("Upper"), TEXT("Front"), TEXT("Upper"), TEXT("Blind"), TEXT("Front") }, Pieces);
	TestTrue(TEXT("each piece knows what its slot says"), Pieces.Num() == 5 && Pieces[0].Collision == EDreamCityCollision::Unsaid
		&& Pieces[1].Collision == EDreamCityCollision::Own && Pieces[3].Collision == EDreamCityCollision::None);
	if (!TestEqual(TEXT("three groups of the one mesh"), Groups.Num(), 3))
	{
		return false;
	}
	// In the order their first pieces came.
	TestTrue(TEXT("the windows above, saying nothing"), Groups[0].Collision == EDreamCityCollision::Unsaid && Groups[0].Transforms.Num() == 2);
	TestTrue(TEXT("the front's glass, its own"), Groups[1].Collision == EDreamCityCollision::Own && Groups[1].Transforms.Num() == 2);
	TestTrue(TEXT("the blind one, colliding with nothing"), Groups[2].Collision == EDreamCityCollision::None && Groups[2].Transforms.Num() == 1);

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	FDreamCityInstanceGroup Own = Groups[1];
	Own.Serialize(Writer);
	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersions(Writer.GetCustomVersions());
	FDreamCityInstanceGroup Read;
	Read.Serialize(Reader);
	TestTrue(TEXT("saved and read back, saying how it collides"), !Reader.IsError() && Reader.AtEnd() && Read.Collision == EDreamCityCollision::Own && Read.Transforms.Num() == 2);

	// A kit that says nothing of it: the one group, as before there was anything to say.
	const FDreamCityDckResult Plain = DreamCity::Dck::Compile(TEXT(R"DCK(kit "@test/kits/Plain"
{
    Front  { Mesh = "/Game/Kit/SM_Window"; Size = (200cm, 250cm, 10cm); }
    Upper  { Mesh = "/Game/Kit/SM_Window"; Size = (200cm, 250cm, 10cm); }
}
)DCK"));
	if (TestFalse(TEXT("the plain kit compiles"), Plain.HasErrors()) && TestEqual(TEXT("the plain kit"), Plain.Kits.Num(), 1))
	{
		const TArray<FDreamCityInstanceGroup> One = Gather(Plain.Kits[0], { TEXT("Upper"), TEXT("Front"), TEXT("Upper") }, Pieces);
		TestTrue(TEXT("one group, saying nothing"), One.Num() == 1 && One[0].Collision == EDreamCityCollision::Unsaid && One[0].Transforms.Num() == 3);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
