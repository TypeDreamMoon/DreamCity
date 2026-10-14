// Copyright DreamMoon. All Rights Reserved.

// A city's preview draws a surface that kept what a mesh authored with it -- its normals, tangents, vertex colours and
// texture coordinates past the first -- and computes those of the surfaces beside it, of polygons and streets, as ever.

#include "Components/DynamicMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewAttributesTest, "DreamCity.Editor.Preview.ASurfaceThatKeptWhatItsMeshAuthoredIsDrawnWithIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewAttributesTest::RunTest(const FString& Parameters)
{
	using namespace UE::Geometry;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	// A triangle lying flat that a mesh authored normals leaning towards +X for, tangents square to them, a red vertex
	// colour and a second texture coordinate; and a flat triangle of the ground beside it.
	const FVector3f Leaning(0.6f, 0.0f, 0.8f);
	const FVector4f Tangent(0.8f, 0.0f, -0.6f, -1.0f);
	FDreamCitySurfaceMesh Kept;
	Kept.Kind = EDreamCitySurfaceKind::Building;
	Kept.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Kept.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Kept.Indices = { 0, 1, 2 };
	Kept.Normals = { Leaning, Leaning, Leaning };
	Kept.Tangents = { Tangent, Tangent, Tangent };
	Kept.Colors = { FColor(255, 0, 0, 255), FColor(255, 0, 0, 255), FColor(255, 0, 0, 255) };
	Kept.ExtraUVChannels = 1;
	Kept.ExtraUVs = { FVector2f(0.25f, 0.5f), FVector2f(0.75f, 0.5f), FVector2f(0.25f, 0.9f) };
	FDreamCitySurfaceMesh Ground;
	Ground.Kind = EDreamCitySurfaceKind::Ground;
	Ground.Positions = { FVector3f(500, 100, 0), FVector3f(800, 100, 0), FVector3f(500, 400, 0) };
	Ground.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Ground.Indices = { 0, 1, 2 };
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	Data->Surfaces = { Kept, Ground };

	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city actor"), Actor))
	{
		return false;
	}
	Actor->City = Data;
	Actor->Rebuild();
	if (!TestEqual(TEXT("a square drawn"), Actor->GetPreviewCells().Num(), 1))
	{
		return false;
	}
	const UDynamicMeshComponent* Component = Actor->GetPreviewCells().CreateConstIterator()->Value.Surfaces;
	const FDynamicMesh3* Mesh = Component ? Component->GetMesh() : nullptr;
	if (!TestNotNull(TEXT("its surfaces"), Mesh) || !TestTrue(TEXT("with attributes"), Mesh->HasAttributes()))
	{
		return false;
	}
	const FDynamicMeshAttributeSet& Attributes = *Mesh->Attributes();
	TestEqual(TEXT("a second layer of texture coordinates"), Attributes.NumUVLayers(), 2);
	TestTrue(TEXT("colours"), Attributes.HasPrimaryColors());
	TestTrue(TEXT("and tangents, kept"), Attributes.HasTangentSpace());
	TestTrue(TEXT("drawn with the tangents the surfaces kept"), Component->GetTangentsType() == EDynamicMeshComponentTangentsMode::ExternallyProvided);
	TestTrue(TEXT("and colours as a static mesh takes them"), Component->GetVertexColorSpaceTransformMode() == EDynamicMeshVertexColorTransformMode::LinearToSRGB);

	int32 KeptCorners = 0;
	int32 Wrong = 0;
	for (const int32 Triangle : Mesh->TriangleIndicesItr())
	{
		const bool bIsKept = Attributes.GetMaterialID()->GetValue(Triangle) == 0;
		const FIndex3i Normals = Attributes.PrimaryNormals()->GetTriangle(Triangle);
		const FIndex3i Tangents = Attributes.PrimaryTangents()->GetTriangle(Triangle);
		const FIndex3i Binormals = Attributes.PrimaryBiTangents()->GetTriangle(Triangle);
		const FIndex3i Colors = Attributes.PrimaryColors()->GetTriangle(Triangle);
		const FIndex3i Extra = Attributes.GetUVLayer(1)->GetTriangle(Triangle);
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const FVector3f Normal = Attributes.PrimaryNormals()->GetElement(Normals[Corner]);
			const FVector4f Color = Attributes.PrimaryColors()->GetElement(Colors[Corner]);
			const FVector2f Second = Attributes.GetUVLayer(1)->GetElement(Extra[Corner]);
			if (bIsKept)
			{
				++KeptCorners;
				const FVector3f Tangent3(Tangent.X, Tangent.Y, Tangent.Z);
				Wrong += Normal.Equals(Leaning, 1e-5f) && Attributes.PrimaryTangents()->GetElement(Tangents[Corner]).Equals(Tangent3, 1e-5f)
					&& Attributes.PrimaryBiTangents()->GetElement(Binormals[Corner]).Equals(FVector3f::CrossProduct(Leaning, Tangent3) * Tangent.W, 1e-5f)
					&& Color.Equals(FVector4f(1.0f, 0.0f, 0.0f, 1.0f), 1e-5f) && Second.Y > 0.4f ? 0 : 1;
			}
			else
			{
				// Nothing was authored here: the normal is computed, up; the second texture coordinate zero; the colour white.
				Wrong += Normal.Equals(FVector3f(0.0f, 0.0f, 1.0f), 1e-4f) && Color.Equals(FVector4f(1.0f, 1.0f, 1.0f, 1.0f), 1e-5f) && Second.IsNearlyZero() ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("three corners of the surface that kept its own"), KeptCorners, 3);
	TestEqual(TEXT("each drawn with what it kept, the ground with nothing authored"), Wrong, 0);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
