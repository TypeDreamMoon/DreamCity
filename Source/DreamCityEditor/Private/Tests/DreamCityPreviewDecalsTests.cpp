// Copyright DreamMoon. All Rights Reserved.

// A city's preview draws its decals -- the streets' paint -- as the bake does: apart from the ground under them, each with its
// own decal material, on a mesh that nothing collides with, that casts no shadow and that neither traced rays nor distance
// fields know, so the sun's traced rays do not stop at the paint and shade the carriageway under it. The ground stays as it
// was, walked on; paint a city draws with a material that is not a decal stays with it.

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Components/DynamicMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPreviewDecalsTests
{
	/** A flat triangle of a kind, with a material (none: the plugin's for its kind), at X. */
	FDreamCitySurfaceMesh Flat(const EDreamCitySurfaceKind Kind, const TCHAR* Material, const float X, const float Z)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		Surface.Material = Material;
		Surface.Positions = { FVector3f(X, 100, Z), FVector3f(X + 300, 100, Z), FVector3f(X, 400, Z) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
		Surface.Indices = { 0, 1, 2 };
		return Surface;
	}

	/** The materials a component draws its mesh's triangles with, slot by slot of those it uses. */
	TSet<const UMaterialInterface*> MaterialsDrawn(const UDynamicMeshComponent& Component)
	{
		TSet<const UMaterialInterface*> Drawn;
		const UE::Geometry::FDynamicMesh3* Mesh = Component.GetMesh();
		for (const int32 Triangle : Mesh->TriangleIndicesItr())
		{
			Drawn.Add(Component.GetMaterial(Mesh->Attributes()->GetMaterialID()->GetValue(Triangle)));
		}
		return Drawn;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewDecalsTest, "DreamCity.Editor.Preview.DecalsAreDrawnApartAsTheBakeDrawsThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewDecalsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPreviewDecalsTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	// A carriageway; a line and a crossing on it in the plugin's paint; and a line a city paints with a material that is not
	// a decal.
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	Data->Surfaces = {
		Flat(EDreamCitySurfaceKind::Carriageway, TEXT(""), 100.0f, 0.0f),
		Flat(EDreamCitySurfaceKind::Marking, TEXT(""), 100.0f, 1.0f),
		Flat(EDreamCitySurfaceKind::Crossing, TEXT(""), 500.0f, 1.0f),
		Flat(EDreamCitySurfaceKind::Marking, TEXT("/DreamCity/Materials/Streets/MI_Kerb"), 900.0f, 1.0f),
	};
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
	const FDreamCityPreviewCell& Cell = Actor->GetPreviewCells().CreateConstIterator()->Value;
	if (!TestNotNull(TEXT("its surfaces"), Cell.Surfaces.Get()) || !TestNotNull(TEXT("and its decals apart"), Cell.Decals.Get()))
	{
		return false;
	}

	// The decals: the line and the crossing, each with its own decal material, on a mesh drawn as decals are.
	const TSet<const UMaterialInterface*> Decals = MaterialsDrawn(*Cell.Decals);
	TestEqual(TEXT("the decals' mesh holds the line and the crossing"), Cell.Decals->GetMesh()->TriangleCount(), 2);
	TestEqual(TEXT("each with its own material"), Decals.Num(), 2);
	TestTrue(TEXT("each a decal: the plugin's paint"), Decals.Num() > 0 && Algo::AllOf(Decals, [](const UMaterialInterface* Material) { return Material && Material->IsDeferredDecal(); }));
	TestTrue(TEXT("nothing collides with them"), Cell.Decals->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestFalse(TEXT("they cast no shadow"), Cell.Decals->CastShadow);
	TestFalse(TEXT("traced rays do not know them"), Cell.Decals->GetEnableRaytracing());
	TestFalse(TEXT("nor do distance fields"), Cell.Decals->bAffectDistanceFieldLighting);

	// The rest as it was: the carriageway and the opaque line, walked on, shadowed and traced.
	const TSet<const UMaterialInterface*> Solid = MaterialsDrawn(*Cell.Surfaces);
	TestEqual(TEXT("the surfaces' mesh holds the carriageway and the opaque line"), Cell.Surfaces->GetMesh()->TriangleCount(), 2);
	TestTrue(TEXT("no decal among them"), Solid.Num() == 2 && !Algo::AnyOf(Solid, [](const UMaterialInterface* Material) { return Material && Material->IsDeferredDecal(); }));
	TestTrue(TEXT("walked on"), Cell.Surfaces->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestTrue(TEXT("casting their shadow"), Cell.Surfaces->CastShadow);
	TestTrue(TEXT("and known to traced rays"), Cell.Surfaces->GetEnableRaytracing());

	// Both are the square's drawing, and both go with it.
	TestEqual(TEXT("both drawn"), Actor->GetDrawingComponents().Num(), 2);
	Actor->City = nullptr;
	Actor->Redraw();
	TestEqual(TEXT("and both gone with the city"), Actor->GetDrawingComponents().Num(), 0);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
