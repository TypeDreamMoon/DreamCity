// Copyright DreamMoon. All Rights Reserved.

// A lot grown again from its city's asset, without the compiler, is the building the bake made of it, to the bit.
// Overrides count -- pieces hidden, moved and given another mesh, a mesh that is not there drawn as a box, a lot let go
// of -- and the asset keeps what growing needs when written in bulk and read back.

#include "DreamCityBuildings.h"
#include "DreamCityGrammarVM.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrowBuildingTests
{
	/** The asset's expansion written in bulk and read back. */
	FDreamCityExpansion WrittenAndRead(FDreamCityExpansion Expansion)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		Expansion.Serialize(Writer);
		FMemoryReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		FDreamCityExpansion Read;
		Read.Serialize(Reader);
		return Read;
	}
}

using namespace DreamCityTests;
using namespace DreamCityGrowBuildingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrowBuildingTest, "DreamCity.Runtime.Expand.ALotGrowsFromItsCitysAssetAsTheBakeGrewIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrowBuildingTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;

	// The asset keeps the grammars, kits, pieces changed by hand and the mesh that was not found, and reads them back.
	TestEqual(TEXT("the grammar"), Data.Expansion.Grammars.Num(), 1);
	TestEqual(TEXT("its kit"), Data.Expansion.Kits.Num(), 1);
	TestEqual(TEXT("the pieces changed by hand"), Data.Expansion.Pieces.Num(), 4);
	TestEqual(TEXT("the mesh not found"), Data.Expansion.MissingMeshes, TArray<FString>({ GoneMesh }));
	const FDreamCityExpansion Expansion = WrittenAndRead(Data.Expansion);
	TestTrue(TEXT("written in bulk and read back, every field"), FDreamCityExpansion::StaticStruct()->CompareScriptStruct(&Expansion, &Data.Expansion, PPF_None));

	// The VM run on the grammar read back gives what it gave on the grammar compiled.
	const FDreamCityGrammarIR& Compiled = Town.City.Grammars.FindChecked(TEXT("Box"));
	const FDreamCityKit& Kit = Town.City.Kits.FindChecked(Compiled.Kit);
	TestTrue(TEXT("the kit read back is the kit compiled"), FDreamCityKit::StaticStruct()->CompareScriptStruct(Expansion.FindKit(Compiled.Kit), &Kit, PPF_None));
	int32 Different = 0;
	for (int32 Index = 0; Index < Town.Built.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityGrammarOutput Again = DreamCity::Grammar::Expand(Town.Built.Layout.Lots[Index], *Expansion.FindGrammar(TEXT("Box")), *Expansion.FindKit(Compiled.Kit));
		const FDreamCityGrammarOutput& Direct = Town.Built.Buildings[Index];
		bool bSame = Again.Instances.Num() == Direct.Instances.Num() && Again.Polygons.Num() == Direct.Polygons.Num();
		for (int32 Piece = 0; bSame && Piece < Direct.Instances.Num(); ++Piece)
		{
			bSame = Again.Instances[Piece].Instance == Direct.Instances[Piece].Instance && SameBits(Again.Instances[Piece].Transform, Direct.Instances[Piece].Transform);
		}
		for (int32 Polygon = 0; bSame && Polygon < Direct.Polygons.Num(); ++Polygon)
		{
			bSame = Again.Polygons[Polygon].Points == Direct.Polygons[Polygon].Points;
		}
		Different += bSame ? 0 : 1;
	}
	TestEqual(TEXT("the VM grows every lot alike from the grammar compiled and the grammar the asset keeps"), Different, 0);

	// The whole town grown again from the asset, lot by lot, gathered as the bake gathers: the bake's buildings, to the
	// bit, with every override where the bake put it.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;
	FDreamCityBuildingTarget Whole(Surfaces, Instances);
	TArray<FDreamCityDetachedLot> Detached;
	for (const FDreamCityLot& Lot : Data.Lots)
	{
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Lot, Expansion);
		if (Data.IsDetached(Lot.Id))
		{
			FDreamCityDetachedLot& Apart = Detached.AddDefaulted_GetRef();
			Apart.Lot = Lot.Id;
			FDreamCityBuildingTarget(Apart.Surfaces, Apart.Instances).Add(Building);
			continue;
		}
		Whole.Add(Building);
	}
	const TArray<FDreamCitySurfaceMesh> Baked = Data.Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TestTrue(TEXT("its pieces are the bake's, mesh for mesh, piece for piece, to the bit"), SameGroups(Instances, Data.Instances));
	TestTrue(TEXT("its polygons are the bake's, triangle for triangle"), SameSurfaces(Surfaces, Baked));
	if (TestEqual(TEXT("the lot let go of, apart"), Detached.Num(), Data.Detached.Num()) && Detached.Num() == 1)
	{
		TestTrue(TEXT("grown as it was baked apart"), SameGroups(Detached[0].Instances, Data.Detached[0].Instances) && SameSurfaces(Detached[0].Surfaces, Data.Detached[0].Surfaces));
	}

	// The changes are in it: the box where the mesh was not found among them.
	const FDreamCityInstanceGroup* Boxes = Instances.FindByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh.IsEmpty(); });
	TestTrue(TEXT("a piece whose mesh is not there is a box"), Boxes && Boxes->Transforms.Num() == 1);
	TestTrue(TEXT("a piece given another mesh has it"), Instances.ContainsByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh == OtherMesh && Group.Transforms.Num() == 1; }));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
