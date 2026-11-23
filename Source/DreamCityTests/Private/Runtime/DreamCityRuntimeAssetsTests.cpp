// Copyright DreamMoon. All Rights Reserved.

// Runtime resources must be visible to a package-reference archive even without baked actors or loaded meshes; and what
// code names by path alone -- the far view's masters, each module's -- as well, each an asset there is.

#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "DreamCityGroundLeaves.h"
#include "DreamCityLeaves.h"
#include "DreamCityNight.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Serialization/ArchiveUObject.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/ObjectSaveContext.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRuntimeAssetsTests
{
	/** The soft-reference part of a cooker's package harvest, filtering out editor-only and uncollectable paths. */
	class FResourceCollector : public FArchiveUObject
	{
	public:
		TSet<FSoftObjectPath> Paths;

		FResourceCollector()
		{
			ArIsObjectReferenceCollector = true;
			ArIsModifyingWeakAndStrongReferences = true;
			SetIsSaving(true);
			SetIsPersistent(true);
			SetFilterEditorOnly(true);
		}

		virtual FArchive& operator<<(UObject*& Object) override
		{
			return *this;
		}

		virtual FArchive& operator<<(FSoftObjectPath& Path) override
		{
			FName Package;
			FName Property;
			ESoftObjectPathCollectType Collect;
			ESoftObjectPathSerializeType Serialize;
			FSoftObjectPathThreadContext::Get().GetSerializationOptions(Package, Property, Collect, Serialize, this);
			if (!Path.IsNull() && Collect == ESoftObjectPathCollectType::AlwaysCollect)
			{
				Paths.Add(Path);
			}
			return *this;
		}
	};

	TSet<FSoftObjectPath> ResourcesOf(UDreamCityData& Data)
	{
		FResourceCollector Collector;
		Data.Serialize(Collector);
		return MoveTemp(Collector.Paths);
	}

	bool Has(const TSet<FSoftObjectPath>& Paths, const TCHAR* Path)
	{
		return Paths.Contains(FSoftObjectPath(DreamCity::ObjectPathOf(Path)));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeAssetReferencesTest, "DreamCity.Runtime.Assets.TheCookerCanSeeEveryResourceWithoutBakedActors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeAssetReferencesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRuntimeAssetsTests;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	FDreamCityInstanceGroup& Baked = Data->Instances.AddDefaulted_GetRef();
	Baked.Mesh = TEXT("/Game/RuntimeRefs/SM_Baked");
	Baked.Materials = { TEXT("/Game/RuntimeRefs/M_Baked") };
	FDreamCityInstanceGroup& Street = Data->StreetPieces.AddDefaulted_GetRef();
	Street.Mesh = TEXT("/Game/RuntimeRefs/SM_Post");
	Street.Materials = { TEXT("/Game/RuntimeRefs/M_Post") };
	Data->Surfaces.AddDefaulted_GetRef().Kind = EDreamCitySurfaceKind::Carriageway;
	Data->Surfaces.AddDefaulted_GetRef().Material = TEXT("/Game/RuntimeRefs/M_Ground");
	FDreamCityDetachedLot& Detached = Data->Detached.AddDefaulted_GetRef();
	Detached.Instances.AddDefaulted_GetRef().Mesh = TEXT("/Game/RuntimeRefs/SM_Detached");
	Detached.Surfaces.AddDefaulted_GetRef().Material = TEXT("/Game/RuntimeRefs/M_Detached");

	FDreamCityKit& Kit = Data->Expansion.Kits.AddDefaulted_GetRef();
	FDreamCityKitSlot& Slot = Kit.Slots.AddDefaulted_GetRef();
	Slot.Mesh = TEXT("/Game/RuntimeRefs/SM_Alternative");
	Slot.Materials = { TEXT("Paint"), TEXT("/Game/RuntimeRefs/M_Slot"), TEXT("") };
	Kit.Palettes.AddDefaulted_GetRef().Materials = { TEXT("/Game/RuntimeRefs/M_PaintA"), TEXT("/Game/RuntimeRefs/M_PaintB") };
	Kit.Slots.AddDefaulted_GetRef().Mesh = TEXT("/Game/RuntimeRefs/SM_Missing");
	Data->Expansion.MissingMeshes = { TEXT("/Game/RuntimeRefs/SM_Missing") };
	FDreamCityGrammarIR& Grammar = Data->Expansion.Grammars.AddDefaulted_GetRef();
	FDreamCityGrammarRule& Terminal = Grammar.Rules.AddDefaulted_GetRef();
	Terminal.Tail = EDreamCityRuleTail::Terminal;
	Terminal.Terminal.Asset = TEXT("/Game/RuntimeRefs/SM_Direct");
	Terminal.Terminal.Material = TEXT("/Game/RuntimeRefs/M_Terminal");
	FDreamCityGrammarRule& Polygon = Grammar.Rules.AddDefaulted_GetRef();
	Polygon.Tail = EDreamCityRuleTail::Terminal;
	Polygon.Terminal.Kind = EDreamCityTerminalKind::Poly;
	Polygon.Terminal.Material = TEXT("/Game/RuntimeRefs/M_Polygon");
	Data->Expansion.Pieces.AddDefaulted_GetRef().Mesh = TEXT("/Game/RuntimeRefs/SM_Override");
	Data->RebuildRuntimeAssets();

	// Inspect the object's serialization, not the helper's array: strings hidden in bulk data are not dependencies.
	const TSet<FSoftObjectPath> Resources = ResourcesOf(*Data);
	const TCHAR* Expected[] = {
		TEXT("/Game/RuntimeRefs/SM_Baked"), TEXT("/Game/RuntimeRefs/M_Baked"),
		TEXT("/Game/RuntimeRefs/SM_Post"), TEXT("/Game/RuntimeRefs/M_Post"),
		TEXT("/Game/RuntimeRefs/M_Ground"), TEXT("/Game/RuntimeRefs/SM_Detached"), TEXT("/Game/RuntimeRefs/M_Detached"),
		TEXT("/Game/RuntimeRefs/SM_Alternative"), TEXT("/Game/RuntimeRefs/M_Slot"),
		TEXT("/Game/RuntimeRefs/M_PaintA"), TEXT("/Game/RuntimeRefs/M_PaintB"),
		TEXT("/Game/RuntimeRefs/SM_Direct"), TEXT("/Game/RuntimeRefs/M_Terminal"), TEXT("/Game/RuntimeRefs/M_Polygon"),
		TEXT("/Game/RuntimeRefs/SM_Override"), TEXT("/DreamCity/Materials/Streets/MI_Carriageway"),
		DreamCity::BoxMesh, TEXT("/Engine/BasicShapes/BasicShapeMaterial")
	};
	for (const TCHAR* Path : Expected)
	{
		TestTrue(FString::Printf(TEXT("the cooker sees %s"), Path), Has(Resources, Path));
	}
	// And what code names by path alone, besides (DreamCity::RuntimeAssets::NamedFor).
	TSet<FSoftObjectPath> All = DreamCity::RuntimeAssets::NamedFor(*Data);
	for (const TCHAR* Path : Expected)
	{
		All.Add(FSoftObjectPath(DreamCity::ObjectPathOf(Path)));
	}
	TestEqual(TEXT("only resource paths, no palette names or missing meshes"), Resources.Num(), All.Num());
	TestFalse(TEXT("a mesh baked as a box is not requested for cooking"), Has(Resources, TEXT("/Game/RuntimeRefs/SM_Missing")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeAssetUpgradeTest, "DreamCity.Runtime.Assets.BakesAndOlderAssetsExposeTheirResources",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeAssetUpgradeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRuntimeAssetsTests;
	DreamCityTests::FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const TSet<FSoftObjectPath> Baked = ResourcesOf(*Town.Data);
	TestTrue(TEXT("a bake publishes the kit mesh"), Has(Baked, DreamCityTests::PanelMesh));
	TestTrue(TEXT("and the mesh given by hand"), Has(Baked, DreamCityTests::OtherMesh));
	TestFalse(TEXT("but not a missing mesh"), Has(Baked, DreamCityTests::GoneMesh));

	// An older city has all its bulk data, but no resource list. Read that state through the asset's serializer.
	Town.Data->RuntimeAssets.Reset();
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes, true);
	FObjectAndNameAsStringProxyArchive Save(Writer, false);
	Town.Data->Serialize(Save);
	const TStrongObjectPtr<UDreamCityData> Read(NewObject<UDreamCityData>());
	FMemoryReader Reader(Bytes, true);
	FObjectAndNameAsStringProxyArchive Load(Reader, false);
	Load.SetCustomVersions(Save.GetCustomVersions());
	Read->Serialize(Load);
	if (!TestFalse(TEXT("the city reads back"), Load.IsError()))
	{
		return false;
	}
	TestTrue(TEXT("the saved city had no resource list"), Read->RuntimeAssets.IsEmpty());
	Read->PostLoad();
	const TSet<FSoftObjectPath> Upgraded = ResourcesOf(*Read);
	TestEqual(TEXT("loading the older asset restores every dependency"), Upgraded.Num(), Baked.Num());
	for (const FSoftObjectPath& Path : Baked)
	{
		TestTrue(FString::Printf(TEXT("the older asset exposes %s"), *Path.ToString()), Upgraded.Contains(Path));
	}

	// Saving a city changed in memory replaces stale dependencies, rather than growing the list forever.
	Read->Expansion.Pieces.AddDefaulted_GetRef().Mesh = TEXT("/Game/RuntimeRefs/SM_NewOverride");
	Read->RuntimeAssets.Add(FSoftObjectPath(TEXT("/Game/RuntimeRefs/SM_Stale.SM_Stale")));
	FObjectSaveContextData SaveData;
	Read->PreSave(FObjectPreSaveContext(SaveData));
	const TSet<FSoftObjectPath> Saved = ResourcesOf(*Read);
	TestTrue(TEXT("saving collects new runtime choices"), Has(Saved, TEXT("/Game/RuntimeRefs/SM_NewOverride")));
	TestFalse(TEXT("saving removes stale dependencies"), Has(Saved, TEXT("/Game/RuntimeRefs/SM_Stale")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeAssetLeavesTest, "DreamCity.Runtime.Assets.ACityWithTreesOrFallenLeavesIsCookedWithWhatDrawsTheLeaves",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeAssetLeavesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRuntimeAssetsTests;
	const TCHAR* Leaves[] = { DreamCity::Leaves::FallingLeavesSystem, DreamCity::Leaves::StirredLeavesSystem, DreamCity::Leaves::WhirledLeavesSystem, DreamCity::Leaves::LeafMaterial };
	// How many of what draws the leaves the cooker sees in a city.
	const auto Seen = [&](UDreamCityData& Data)
	{
		Data.RebuildRuntimeAssets();
		const TSet<FSoftObjectPath> Resources = ResourcesOf(Data);
		int32 Count = 0;
		for (const TCHAR* Path : Leaves)
		{
			Count += Has(Resources, Path) ? 1 : 0;
		}
		return Count;
	};

	// With neither trees nor fallen leaves, none: no Niagara cooked for a city with no leaves.
	const TStrongObjectPtr<UDreamCityData> Bare(NewObject<UDreamCityData>());
	Bare->Points.AddDefaulted_GetRef().Tags = { DreamCity::PointTags::Ad };
	TestEqual(TEXT("a city with neither trees nor fallen leaves cooks none of what draws leaves"), Seen(*Bare.Get()), 0);

	// A tree's point, as the bake marks one: all of it.
	const TStrongObjectPtr<UDreamCityData> Treed(NewObject<UDreamCityData>());
	Treed->Points.AddDefaulted_GetRef().Tags = { DreamCity::PointTags::Tree, TEXT("Deciduous") };
	TestEqual(TEXT("a city with trees cooks what falls their leaves, stirs and whirls them, and draws each"), Seen(*Treed.Get()), 4);

	// A map of where its ground's fallen leaves lie: all of it.
	const TStrongObjectPtr<UDreamCityData> Littered(NewObject<UDreamCityData>());
	FDreamCityGroundLeavesMap Map;
	Map.Heights.Init(0, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	Map.Litter.Init(128, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	Littered->SetGroundLeaves({ Map });
	TestEqual(TEXT("a city with fallen leaves on its ground cooks all of it too"), Seen(*Littered.Get()), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeAssetNamedTest, "DreamCity.Runtime.Assets.WhatCodeNamesByPathIsCookedWithEveryCity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeAssetNamedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityRuntimeAssetsTests;
	DreamCityTests::FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	Town.Data->RebuildRuntimeAssets();
	const TSet<FSoftObjectPath> Resources = ResourcesOf(*Town.Data);
	// The far view's masters and its light instance; each module's own, as many as are loaded here.
	const TCHAR* Named[] = {
		DreamCity::Far::MasterPath, DreamCity::Far::GroundMasterPath, DreamCity::Far::LightsMasterPath, DreamCity::Far::TrafficMasterPath, DreamCity::Far::LiteInstancePath,
		DreamCity::Night::CollectionPath,
		TEXT("/DreamCity/Kits/Street/SM_SignalLamp.SM_SignalLamp"), TEXT("/DreamCity/Materials/Streets/MI_SignalRed.MI_SignalRed"),
		TEXT("/DreamCity/Kits/Materials/MI_SignRed.MI_SignRed"), TEXT("/DreamCity/Materials/M_DreamCityVehiclePaint"),
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/DreamCity/Kits/Materials/MI_ShutterDown.MI_ShutterDown"),
		TEXT("/DreamCity/Kits/Materials/MI_ShopGlassClear"),
	};
	for (const TCHAR* Path : Named)
	{
		TestTrue(FString::Printf(TEXT("the cooker sees %s"), Path), Has(Resources, Path));
	}
	// Each a real asset's: a path mistyped, or an asset gone, is cooked as nothing.
	int32 Missing = 0;
	for (const FSoftObjectPath& Path : DreamCity::RuntimeAssets::NamedFor(*Town.Data))
	{
		if (!FPackageName::DoesPackageExist(Path.GetLongPackageName()))
		{
			++Missing;
			AddError(FString::Printf(TEXT("no asset %s"), *Path.ToString()));
		}
	}
	TestEqual(TEXT("each named an asset there is"), Missing, 0);

	// A city of no lots draws nothing far: its masters not asked for.
	const TStrongObjectPtr<UDreamCityData> Empty(NewObject<UDreamCityData>());
	Empty->RebuildRuntimeAssets();
	TestFalse(TEXT("no lots, no far view's masters"), Has(ResourcesOf(*Empty), DreamCity::Far::MasterPath));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
