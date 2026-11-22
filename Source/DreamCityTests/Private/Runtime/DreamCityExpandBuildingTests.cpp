// Copyright DreamMoon. All Rights Reserved.

// The Expand Building node grows lots handed to it as polygons into the pieces the bake made of them, to the bit, and
// hands control back between lots.

#include "Data/PCGBasePointData.h"
#include "Data/PCGPolygon2DData.h"
#include "Data/PCGDynamicMeshData.h"
#include "DreamCityExpandBuilding.h"
#include "UDynamicMesh.h"
#include "DreamCityLotData.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityExpandBuildingTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExpandBuildingNodeTest, "DreamCity.Runtime.Expand.TheExpandBuildingNodeGrowsLotsAsTheBakeDid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityExpandBuildingNodeTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;

	// Where the bake put every piece.
	struct FBakedPiece
	{
		FString Mesh;
		FTransform Transform;
		FDreamCityId Lot;
	};
	TMap<FDreamCityId, FBakedPiece> BakedPieces;
	TMap<FDreamCityId, int32> PiecesOfLot;
	for (const FDreamCityInstanceGroup& Group : Data.Instances)
	{
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			BakedPieces.Add(Group.Instances[Index], { Group.Mesh, Group.Transforms[Index], Group.Lots[Index] });
			++PiecesOfLot.FindOrAdd(Group.Lots[Index]);
		}
	}

	// Every lot of the town as a polygon, into the node.
	TArray<TStrongObjectPtr<UPCGPolygon2DData>> Polygons;
	FPCGDataCollection Inputs;
	for (const FDreamCityLot& Lot : Data.Lots)
	{
		Polygons.Emplace(DreamCity::LotToPolygon(Lot));
		AddInput(Inputs, UDreamCityExpandBuildingSettings::LotsPin, Polygons.Last().Get());
	}
	const TStrongObjectPtr<UDreamCityExpandBuildingSettings> Settings(NewObject<UDreamCityExpandBuildingSettings>());
	Settings->City = Town.Data.Get();
	const FPCGElementRun Run = RunPCGElement(Settings.Get(), Inputs);
	if (!TestTrue(TEXT("the node ran"), Run.bCompleted))
	{
		return false;
	}

	// A lot at a time: with no time to spare, the node hands control back after every lot.
	TestTrue(FString::Printf(TEXT("it stepped lot by lot (%d steps for %d lots)"), Run.ExecuteCalls, Data.Lots.Num()), Run.ExecuteCalls >= Data.Lots.Num());

	// A point data per lot, in order, every point a piece where the bake put it.
	const TArray<const UPCGBasePointData*> Outputs = Run.PointsOn(UDreamCityExpandBuildingSettings::PiecesPin);
	if (!TestEqual(TEXT("a point data per lot"), Outputs.Num(), Data.Lots.Num()))
	{
		return false;
	}
	int32 Points = 0;
	int32 Wrong = 0;
	for (int32 Index = 0; Index < Outputs.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Data.Lots[Index];
		const UPCGBasePointData* Pieces = Outputs[Index];
		const UPCGMetadata* Metadata = Pieces->ConstMetadata();
		const FPCGMetadataAttribute<FSoftObjectPath>* Meshes = Metadata->GetConstTypedAttribute<FSoftObjectPath>(DreamCity::PieceAttributes::Mesh);
		const FPCGMetadataAttribute<int64>* Instances = Metadata->GetConstTypedAttribute<int64>(DreamCity::PieceAttributes::InstanceId);
		const FPCGMetadataAttribute<int64>* Lots = Metadata->GetConstTypedAttribute<int64>(DreamCity::PieceAttributes::LotId);
		if (Data.IsDetached(Lot.Id))
		{
			TestEqual(TEXT("a lot let go of grows nothing"), Pieces->GetNumPoints(), 0);
			continue;
		}
		if (Pieces->GetNumPoints() != PiecesOfLot.FindRef(Lot.Id) || (Pieces->GetNumPoints() > 0 && (!Meshes || !Instances || !Lots)))
		{
			++Wrong;
			continue;
		}
		const TConstPCGValueRange<FTransform> Transforms = Pieces->GetConstTransformValueRange();
		const TConstPCGValueRange<int64> Entries = Pieces->GetConstMetadataEntryValueRange();
		for (int32 Point = 0; Point < Pieces->GetNumPoints(); ++Point, ++Points)
		{
			const FDreamCityId Instance(EDreamCityIdKind::Instance, static_cast<uint64>(Instances->GetValueFromItemKey(Entries[Point])));
			const FBakedPiece* Baked = BakedPieces.Find(Instance);
			const bool bRight = Baked && Baked->Lot == Lot.Id && static_cast<uint64>(Lots->GetValueFromItemKey(Entries[Point])) == Lot.Id.Value
				&& SameBits(Transforms[Point], Baked->Transform) && Meshes->GetValueFromItemKey(Entries[Point]).ToString() == DreamCity::MeshObjectPath(Baked->Mesh);
			Wrong += bRight ? 0 : 1;
		}
	}
	TestEqual(TEXT("every piece of every lot"), Points, Data.InstanceCount());
	TestEqual(TEXT("each where the bake put it, with its mesh, its identity and its lot"), Wrong, 0);

	// The lots' polygons -- the roofs -- as one dynamic mesh, as many triangles as the bake drew of them, a section each.
	const TArray<FPCGTaggedData> Drawn = Run.Output.GetInputsByPin(UDreamCityExpandBuildingSettings::PolygonsPin);
	if (TestEqual(TEXT("one dynamic mesh of the polygons"), Drawn.Num(), 1))
	{
		const UPCGDynamicMeshData* Mesh = Cast<UPCGDynamicMeshData>(Drawn[0].Data);
		int32 Baked = 0;
		int32 Sections = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			Baked += Surface.Kind == EDreamCitySurfaceKind::Building ? Surface.Indices.Num() / 3 : 0;
			Sections += Surface.Kind == EDreamCitySurfaceKind::Building ? 1 : 0;
		}
		if (TestNotNull(TEXT("a dynamic mesh"), Mesh))
		{
			TestEqual(TEXT("the bake's triangles of them"), Mesh->GetDynamicMesh()->GetMeshRef().TriangleCount(), Baked);
			TestEqual(TEXT("a material for each of the bake's surfaces of them"), Mesh->GetMaterials().Num(), Sections);
		}
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
