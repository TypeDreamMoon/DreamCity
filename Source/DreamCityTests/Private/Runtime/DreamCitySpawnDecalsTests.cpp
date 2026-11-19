// Copyright DreamMoon. All Rights Reserved.

// Spawn Decals draws a dynamic mesh of decals -- a city's paint, City Surfaces' Decals -- as the bake and the preview draw
// them: on a component the PCG component keeps, with the data's mesh, materials and tags, that nothing collides with, that
// casts no shadow and that neither traced rays nor distance fields know. City Surfaces says paint on a Decals pin that
// leads nowhere, as nothing would draw it; and a graph of the plugin's that takes a city's surfaces draws their paint so.

#include "Algo/AnyOf.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/DynamicMeshComponent.h"
#include "Data/PCGDynamicMeshData.h"
#include "DreamCityCitySurfaces.h"
#include "DreamCityData.h"
#include "DreamCityPCGRunner.h"
#include "DreamCitySpawnDecals.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "GameFramework/Actor.h"
#include "Helpers/PCGHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "PCGComponent.h"
#include "PCGEdge.h"
#include "PCGGraph.h"
#include "PCGManagedResource.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "UDynamicMesh.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySpawnDecalsTests
{
	/** The plugin's white paint, a decal. */
	const TCHAR* const Paint = TEXT("/DreamCity/Materials/Streets/MI_Marking.MI_Marking");

	/** A flat triangle, one section. */
	UE::Geometry::FDynamicMesh3 Triangle()
	{
		UE::Geometry::FDynamicMesh3 Mesh;
		Mesh.EnableAttributes();
		Mesh.Attributes()->EnableMaterialID();
		const int32 A = Mesh.AppendVertex(FVector3d(100, 100, 1));
		const int32 B = Mesh.AppendVertex(FVector3d(100, 400, 1));
		const int32 C = Mesh.AppendVertex(FVector3d(400, 100, 1));
		const int32 Made = Mesh.AppendTriangle(A, B, C);
		Mesh.Attributes()->GetMaterialID()->SetValue(Made, 0);
		return Mesh;
	}

	/** The dynamic mesh components on an actor. */
	TArray<UDynamicMeshComponent*> MeshesOn(const AActor& Actor)
	{
		TArray<UDynamicMeshComponent*> Meshes;
		Actor.GetComponents(Meshes);
		return Meshes;
	}

	/** A flat ground and a line painted on it in the plugin's paint. */
	FDreamCitySurfaceMesh Flat(const EDreamCitySurfaceKind Kind, const float Z)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		Surface.Positions = { FVector3f(100, 100, Z), FVector3f(400, 100, Z), FVector3f(100, 400, Z) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
		Surface.Indices = { 0, 1, 2 };
		return Surface;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySpawnDecalsTest, "DreamCity.Runtime.Expand.SpawnDecalsDrawsDecalsAsTheBakeDrawsThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySpawnDecalsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySpawnDecalsTests;
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Paint);
	if (!TestTrue(TEXT("the plugin's paint, a decal"), Material && Material->IsDeferredDecal()))
	{
		return false;
	}
	const TStrongObjectPtr<UPCGDynamicMeshData> Data(NewObject<UPCGDynamicMeshData>());
	Data->Initialize(Triangle(), { Material });
	FPCGDataCollection Inputs;
	FPCGTaggedData& Input = Inputs.TaggedData.Emplace_GetRef();
	Input.Data = Data.Get();
	Input.Pin = PCGPinConstants::DefaultInputLabel;
	Input.Tags.Add(TEXT("Paint"));

	FDreamCityPCGRunner Runner;
	const TArray<UDynamicMeshComponent*> Before = MeshesOn(*Runner.GetActor());
	const TStrongObjectPtr<UDreamCitySpawnDecalsSettings> Settings(NewObject<UDreamCitySpawnDecalsSettings>());
	const FDreamCityPCGRun Run = Runner.Run(Settings.Get(), Inputs);
	TArray<UDynamicMeshComponent*> Spawned = MeshesOn(*Runner.GetActor());
	Spawned.RemoveAll([&Before](const UDynamicMeshComponent* Each) { return Before.Contains(Each); });
	if (!TestTrue(TEXT("the node ran"), Run.bCompleted) || !TestEqual(TEXT("a component drawn on the actor"), Spawned.Num(), 1))
	{
		return false;
	}
	const UDynamicMeshComponent* Component = Spawned[0];

	// The data's mesh, materials and tags.
	TestEqual(TEXT("drawing the data's mesh"), Component->GetMesh()->TriangleCount(), 1);
	TestTrue(TEXT("in its material"), Component->GetNumMaterials() == 1 && Component->GetMaterial(0) == Material);
	TestTrue(TEXT("tagged as the data is, and as the PCG component's"), Component->ComponentTags.Contains(TEXT("Paint")) && Component->ComponentTags.Contains(PCGHelpers::DefaultPCGTag));
	TestTrue(TEXT("registered"), Component->IsRegistered());

	// Drawn as the bake and the preview draw decals.
	TestTrue(TEXT("nothing collides with it"), Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestFalse(TEXT("it casts no shadow"), Component->CastShadow);
	TestFalse(TEXT("traced rays do not know it"), Component->GetEnableRaytracing());
	TestFalse(TEXT("nor do distance fields"), Component->bAffectDistanceFieldLighting);

	// Kept by the PCG component, and what it was given given on.
	bool bKept = false;
	Runner.GetComponent()->ForEachManagedResource([&bKept, Component](UPCGManagedResource* Resource)
	{
		const UPCGManagedComponent* Managed = Cast<UPCGManagedComponent>(Resource);
		bKept |= Managed && Managed->GeneratedComponent.Get() == Component;
	});
	TestTrue(TEXT("kept by the PCG component"), bKept);
	const TArray<FPCGTaggedData> Out = Run.Output.GetInputsByPin(PCGPinConstants::DefaultOutputLabel);
	TestTrue(TEXT("what it was given given on"), Out.Num() == 1 && Out[0].Data == Data.Get());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDecalsWiredTest, "DreamCity.Runtime.Expand.PaintOnADecalsPinThatLeadsNowhereIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDecalsWiredTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySpawnDecalsTests;
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>());
	City->Surfaces = { Flat(EDreamCitySurfaceKind::Carriageway, 0.0f), Flat(EDreamCitySurfaceKind::Marking, 1.0f) };

	// City Surfaces as a node of a graph, its Decals pin leading nowhere: said once.
	const TStrongObjectPtr<UPCGGraph> Graph(NewObject<UPCGGraph>());
	UDreamCitySurfacesSettings* Surfaces = nullptr;
	UPCGNode* SurfacesNode = Graph->AddNodeOfType(Surfaces);
	Surfaces->City = City.Get();
	Surfaces->bInBounds = false;
	Surfaces->bSynchronousLoad = true;
	FDreamCityPCGRunner Runner;
	AddExpectedMessage(TEXT("leads nowhere"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	const FDreamCityPCGRun Alone = Runner.Run(Surfaces, FPCGDataCollection(), 120.0, SurfacesNode);
	TestTrue(TEXT("the paint given on Decals"), Alone.bCompleted && Alone.Output.GetInputsByPin(UDreamCitySurfacesSettings::DecalsPin).Num() == 1);

	// Wired to Spawn Decals: nothing said -- the one message expected above is the first run's.
	UDreamCitySpawnDecalsSettings* Spawn = nullptr;
	UPCGNode* SpawnNode = Graph->AddNodeOfType(Spawn);
	Graph->AddEdge(SurfacesNode, UDreamCitySurfacesSettings::DecalsPin, SpawnNode, PCGPinConstants::DefaultInputLabel);
	const FDreamCityPCGRun Wired = Runner.Run(Surfaces, FPCGDataCollection(), 120.0, SurfacesNode);
	TestTrue(TEXT("and given again"), Wired.bCompleted && Wired.Output.GetInputsByPin(UDreamCitySurfacesSettings::DecalsPin).Num() == 1);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPluginGraphsDecalsTest, "DreamCity.Runtime.Expand.ThePluginsGraphsDrawACitysPaintAsDecals",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPluginGraphsDecalsTest::RunTest(const FString& Parameters)
{
	// Every graph in the plugin's content: where it takes a city's surfaces, their Decals lead to Spawn Decals and nowhere else.
	IAssetRegistry& Registry = IAssetRegistry::GetChecked();
	Registry.ScanPathsSynchronous({ TEXT("/DreamCity") }, true);
	TArray<FAssetData> Found;
	Registry.GetAssetsByClass(UPCGGraph::StaticClass()->GetClassPathName(), Found, true);
	int32 Graphs = 0;
	int32 Taking = 0;
	for (const FAssetData& Asset : Found)
	{
		if (!Asset.PackageName.ToString().StartsWith(TEXT("/DreamCity/")))
		{
			continue;
		}
		const UPCGGraph* Graph = Cast<UPCGGraph>(Asset.GetAsset());
		if (!TestNotNull(FString::Printf(TEXT("%s loads"), *Asset.PackageName.ToString()), Graph))
		{
			continue;
		}
		++Graphs;
		for (const UPCGNode* Node : Graph->GetNodes())
		{
			if (!Node || !Cast<UDreamCitySurfacesSettings>(Node->GetSettings()))
			{
				continue;
			}
			++Taking;
			const UPCGPin* Decals = Node->GetOutputPin(UDreamCitySurfacesSettings::DecalsPin);
			const bool bDrawn = Decals && !Decals->Edges.IsEmpty() && !Algo::AnyOf(Decals->Edges, [Decals](const UPCGEdge* Edge)
			{
				const UPCGPin* Other = Edge ? Edge->GetOtherPin(Decals) : nullptr;
				return !Other || !Other->Node || !Cast<UDreamCitySpawnDecalsSettings>(Other->Node->GetSettings());
			});
			TestTrue(FString::Printf(TEXT("%s: its city's paint drawn by Spawn Decals"), *Asset.PackageName.ToString()), bDrawn);
		}
	}
	TestTrue(FString::Printf(TEXT("the plugin's graphs looked at (%d, %d taking a city's surfaces)"), Graphs, Taking), Graphs > 0);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
