// Copyright DreamMoon. All Rights Reserved.

// The City Street Pieces node gives what the street profiles placed along a city's roads as the points Expand Building
// gives a lot's pieces as: every piece, where the bake put it, with its mesh, materials, identity and road; and those in a
// cell of the world, the same pieces the bake and a city grown at run time put in that cell. City Surfaces gives the
// streets and the ground, what is solid apart from the paint.

#include "Algo/AllOf.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGDynamicMeshData.h"
#include "DreamCityCitySurfaces.h"
#include "DreamCityExpandBuilding.h"
#include "DreamCityStreetPieces.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Materials/MaterialInterface.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Misc/AutomationTest.h"
#include "UDynamicMesh.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetPiecesNodeTests
{
	const TCHAR* const Cylinder = TEXT("/Engine/BasicShapes/Cylinder");
	const TCHAR* const Paints[] = { TEXT("/Engine/BasicShapes/BasicShapeMaterial"), TEXT("/Engine/EngineMaterials/WorldGridMaterial") };

	/** The small town's roads dressed with posts, baked: the posts an engine mesh painted with engine materials. */
	bool BakeDressedTown(FAutomationTestBase& Test, UDreamCityData& Out)
	{
		using namespace DreamCityTests;
		FFileTable Files = DressedFiles();
		FString& Kit = Files.Texts[TEXT("Lib/kits/Street.dck")];
		Kit = Kit.Replace(PostMesh, Cylinder).Replace(TEXT("/Game/Street/MI_Green"), Paints[0]).Replace(TEXT("/Game/Street/MI_Black"), Paints[1]);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		if (!Test.TestFalse(TEXT("the town compiles"), City.HasErrors()))
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		DreamCity::Project::Bake(City, Built, Out, [](const FString& Mesh) { return Mesh == Cylinder; });
		return true;
	}

	TSet<FDreamCityId> InstancesOf(TConstArrayView<FDreamCityInstanceGroup> Groups)
	{
		TSet<FDreamCityId> Ids;
		for (const FDreamCityInstanceGroup& Group : Groups)
		{
			Ids.Append(Group.Instances);
		}
		return Ids;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetPiecesNodeTest, "DreamCity.Runtime.Expand.TheStreetPiecesNodeGivesWhatTheProfilesPlaced",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetPiecesNodeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	using namespace DreamCityStreetPiecesNodeTests;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	if (!BakeDressedTown(*this, *Data))
	{
		return false;
	}
	const int32 Placed = Data->StreetPieceCount();
	if (!TestTrue(FString::Printf(TEXT("posts along the roads (%d)"), Placed), Placed > 50))
	{
		return false;
	}

	// Every piece the bake placed, by identity.
	struct FBakedPiece
	{
		const FDreamCityInstanceGroup* Group = nullptr;
		int32 Index = INDEX_NONE;
	};
	TMap<FDreamCityId, FBakedPiece> Baked;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			Baked.Add(Group.Instances[Index], { &Group, Index });
		}
	}

	const TStrongObjectPtr<UDreamCityStreetPiecesSettings> Settings(NewObject<UDreamCityStreetPiecesSettings>());
	Settings->City = Data.Get();
	Settings->bInBounds = false;
	Settings->bSynchronousLoad = true;
	const FPCGElementRun Run = RunPCGElement(Settings.Get(), FPCGDataCollection());
	if (!TestTrue(TEXT("the node ran"), Run.bCompleted))
	{
		return false;
	}
	const TArray<const UPCGBasePointData*> Outputs = Run.PointsOn(UDreamCityStreetPiecesSettings::PiecesPin);
	if (!TestEqual(TEXT("one point data"), Outputs.Num(), 1))
	{
		return false;
	}
	const UPCGBasePointData& Points = *Outputs[0];
	TestEqual(TEXT("a point for every piece the profiles placed"), Points.GetNumPoints(), Placed);

	const UPCGMetadata* Metadata = Points.ConstMetadata();
	const FPCGMetadataAttribute<FSoftObjectPath>* Meshes = Metadata->GetConstTypedAttribute<FSoftObjectPath>(DreamCity::PieceAttributes::Mesh);
	const FPCGMetadataAttribute<int64>* Instances = Metadata->GetConstTypedAttribute<int64>(DreamCity::PieceAttributes::InstanceId);
	const FPCGMetadataAttribute<int64>* Roads = Metadata->GetConstTypedAttribute<int64>(DreamCity::PieceAttributes::LotId);
	const FPCGMetadataAttribute<FVector>* Tints = Metadata->GetConstTypedAttribute<FVector>(DreamCity::PieceAttributes::Tint);
	if (!TestTrue(TEXT("the attributes Expand Building writes"), Meshes && Instances && Roads && Tints))
	{
		return false;
	}
	TArray<const FPCGMetadataAttribute<FSoftObjectPath>*> Materials;
	for (int32 Slot = 0; Slot < DreamCity::PieceAttributes::MinimumMaterialAttributes; ++Slot)
	{
		Materials.Add(Metadata->GetConstTypedAttribute<FSoftObjectPath>(DreamCity::PieceAttributes::MaterialAttribute(Slot)));
		TestNotNull(FString::Printf(TEXT("DC/Material%d"), Slot), Materials.Last());
	}
	if (Materials.Contains(nullptr))
	{
		return false;
	}

	const TConstPCGValueRange<FTransform> Transforms = Points.GetConstTransformValueRange();
	const TConstPCGValueRange<int64> Entries = Points.GetConstMetadataEntryValueRange();
	TSet<FDreamCityId> Seen;
	int32 Wrong = 0;
	for (int32 Point = 0; Point < Points.GetNumPoints(); ++Point)
	{
		const FDreamCityId Instance(EDreamCityIdKind::Instance, static_cast<uint64>(Instances->GetValueFromItemKey(Entries[Point])));
		const FBakedPiece* Piece = Baked.Find(Instance);
		bool bAlready = false;
		Seen.Add(Instance, &bAlready);
		bool bRight = Piece && !bAlready;
		if (bRight)
		{
			const FDreamCityInstanceGroup& Group = *Piece->Group;
			bRight = SameBits(Transforms[Point], Group.Transforms[Piece->Index])
				&& Meshes->GetValueFromItemKey(Entries[Point]).ToString() == DreamCity::MeshObjectPath(Group.Mesh)
				&& static_cast<uint64>(Roads->GetValueFromItemKey(Entries[Point])) == Group.Lots[Piece->Index].Value;
			for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
			{
				const FString Want = Group.Materials.IsValidIndex(Slot) && !Group.Materials[Slot].IsEmpty() ? DreamCity::ObjectPathOf(Group.Materials[Slot]) : FString();
				bRight &= Materials[Slot]->GetValueFromItemKey(Entries[Point]).ToString() == Want;
			}
		}
		Wrong += bRight ? 0 : 1;
	}
	TestEqual(TEXT("each once, where the bake put it, with its mesh, its materials and its road"), Wrong, 0);
	const FString Painted = Materials[0]->GetValueFromItemKey(Entries[0]).ToString();
	TestTrue(TEXT("and the posts are painted: a material of their kit's palette is named"), Painted.StartsWith(Paints[0]) || Painted.StartsWith(Paints[1]));

	// By the bounds the graph runs in: the pieces of each cell of the bake, and every piece in one cell or another.
	constexpr double CellSize = 5000.0;
	int32 InCells = 0;
	int32 Differ = 0;
	for (const FDreamCityCell& Cell : Data->SplitIntoCells(CellSize))
	{
		const FBox Bounds(FVector(Cell.Cell.X * CellSize, Cell.Cell.Y * CellSize, -1.0e9), FVector((Cell.Cell.X + 1) * CellSize, (Cell.Cell.Y + 1) * CellSize, 1.0e9));
		const TArray<FDreamCityInstanceGroup> Taken = DreamCity::StreetPiecesInBounds(*Data, Bounds);
		InCells += InstancesOf(Taken).Num();
		const TSet<FDreamCityId> Ids = InstancesOf(Taken);
		const TSet<FDreamCityId> InCell = InstancesOf(Cell.StreetPieces);
		Differ += Ids.Num() == InCell.Num() && Ids.Includes(InCell) ? 0 : 1;
	}
	TestEqual(TEXT("the pieces in a cell's bounds are the pieces the bake puts in that cell"), Differ, 0);
	TestEqual(TEXT("so the cells together have every piece, none twice"), InCells, Placed);
	TestEqual(TEXT("no bounds, or none with an area, is every piece"), InstancesOf(DreamCity::StreetPiecesInBounds(*Data, FBox(ForceInit))).Num(), Placed);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurfacesNodeTest, "DreamCity.Runtime.Expand.TheCitySurfacesNodeGivesTheStreetsAndGround",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurfacesNodeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	using namespace DreamCityStreetPiecesNodeTests;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	if (!BakeDressedTown(*this, *Data))
	{
		return false;
	}
	int32 Streets = 0;
	int32 Sections = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Streets += Surface.Kind != EDreamCitySurfaceKind::Building ? Surface.Indices.Num() / 3 : 0;
		Sections += Surface.Kind != EDreamCitySurfaceKind::Building ? 1 : 0;
	}

	// Every surface but the buildings': what is solid as one dynamic mesh, the paint -- decals -- as another.
	const TStrongObjectPtr<UDreamCitySurfacesSettings> Settings(NewObject<UDreamCitySurfacesSettings>());
	Settings->City = Data.Get();
	Settings->bInBounds = false;
	Settings->bSynchronousLoad = true;
	const FPCGElementRun Run = RunPCGElement(Settings.Get(), FPCGDataCollection());
	const TArray<FPCGTaggedData> Solid = Run.Output.GetInputsByPin(UDreamCitySurfacesSettings::SurfacesPin);
	const TArray<FPCGTaggedData> Decals = Run.Output.GetInputsByPin(UDreamCitySurfacesSettings::DecalsPin);
	if (!TestTrue(TEXT("the node ran"), Run.bCompleted) || !TestEqual(TEXT("one dynamic mesh of what is solid"), Solid.Num(), 1)
		|| !TestEqual(TEXT("and one of the paint"), Decals.Num(), 1))
	{
		return false;
	}
	const UPCGDynamicMeshData* Mesh = Cast<UPCGDynamicMeshData>(Solid[0].Data);
	const UPCGDynamicMeshData* Paint = Cast<UPCGDynamicMeshData>(Decals[0].Data);
	if (!TestNotNull(TEXT("a dynamic mesh"), Mesh) || !TestNotNull(TEXT("and another"), Paint))
	{
		return false;
	}
	const auto AreDecals = [](const UPCGDynamicMeshData& Each, const bool bDecals)
	{
		return !Each.GetMaterials().IsEmpty() && Algo::AllOf(Each.GetMaterials(), [bDecals](const TObjectPtr<UMaterialInterface>& Material)
		{
			return (Material && Material->IsDeferredDecal()) == bDecals;
		});
	};
	TestTrue(TEXT("no decal among what is solid"), AreDecals(*Mesh, false));
	TestTrue(TEXT("nothing but decals among the paint"), AreDecals(*Paint, true));
	TestEqual(TEXT("every triangle of the streets and ground, between them"),
		Mesh->GetDynamicMesh()->GetMeshRef().TriangleCount() + Paint->GetDynamicMesh()->GetMeshRef().TriangleCount(), Streets);
	TestEqual(TEXT("a material for each surface, between them"), Mesh->GetMaterials().Num() + Paint->GetMaterials().Num(), Sections);

	// In a box: the triangles whose middles lie in it, and no other.
	const FBox Box(FVector(0.0, 0.0, -1e5), FVector(6000.0, 7500.0, 1e5));
	const TArray<FDreamCitySurfaceMesh> Inside = DreamCity::SurfacesInBounds(Data->Surfaces, Box, [](const EDreamCitySurfaceKind Kind) { return Kind == EDreamCitySurfaceKind::Building; });
	int32 Taken = 0;
	int32 Outside = 0;
	for (const FDreamCitySurfaceMesh& Surface : Inside)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector3f Middle = (Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0f;
			Outside += Middle.X >= 0.0f && Middle.X < 6000.0f && Middle.Y >= 0.0f && Middle.Y < 7500.0f ? 0 : 1;
			++Taken;
		}
	}
	TestTrue(FString::Printf(TEXT("some of the town, not all (%d of %d)"), Taken, Streets), Taken > 0 && Taken < Streets);
	TestEqual(TEXT("none whose middle is outside"), Outside, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
