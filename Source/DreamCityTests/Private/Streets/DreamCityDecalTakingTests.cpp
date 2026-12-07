// Copyright DreamMoon. All Rights Reserved.

// The decals a game lays over the ground -- frost, puddles, tracks -- and the city's surfaces (DreamCity::Decals::OfKind,
// DreamCity::Project::DecalProblem): what is walked and driven on takes them, a face standing up from the ground refuses
// them; a kind drawn with a material that does the other is said when the city is compiled; the library's own are each as
// their kind should be.

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDecals.h"
#include "DreamCityProject.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDecalTakingTests
{
	using EKind = EDreamCitySurfaceKind;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDecalTakingTest, "DreamCity.Decals.TheGroundTakesDecalsAndItsFacesRefuseThemAndAMaterialThatDoesTheOtherIsSaid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityDecalTakingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Project;
	namespace Codes = DreamCity::DctCodes;

	// Which each is.
	for (const EKind Kind : { EKind::Ground, EKind::Carriageway, EKind::Sidewalk, EKind::Plaza, EKind::Park, EKind::ColourPaving, EKind::Tactile, EKind::Marking })
	{
		TestTrue(TEXT("walked and driven on, it takes them"), DreamCity::Decals::OfKind(Kind) == EDreamCityDecalTaking::Takes);
	}
	for (const EKind Kind : { EKind::Kerb, EKind::Viaduct, EKind::Retaining, EKind::Tunnel })
	{
		TestTrue(TEXT("a face standing up, it refuses them"), DreamCity::Decals::OfKind(Kind) == EDreamCityDecalTaking::Refuses);
	}
	TestTrue(TEXT("glass, neither"), DreamCity::Decals::OfKind(EKind::Glazing) == EDreamCityDecalTaking::Either);

	// A material as each finds it.
	const TStrongObjectPtr<UMaterial> Answers(NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient));
	const TStrongObjectPtr<UMaterial> Deaf(NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient));
	Deaf->MaterialDecalResponse = MDR_None;
	const TStrongObjectPtr<UMaterial> Clear(NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient));
	Clear->BlendMode = BLEND_Translucent;
	const TStrongObjectPtr<UMaterial> Decal(NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient));
	Decal->MaterialDomain = MD_DeferredDecal;
	Decal->BlendMode = BLEND_Translucent;
	TestNull(TEXT("ground of a master answering them: nothing wrong"), DecalProblem(EKind::Carriageway, *Answers));
	TestEqual(TEXT("ground of one answering none: said"), FString(DecalProblem(EKind::Carriageway, *Deaf)), FString(Codes::SurfaceTakesNoDecals));
	TestEqual(TEXT("ground not opaque: said"), FString(DecalProblem(EKind::Sidewalk, *Clear)), FString(Codes::SurfaceTakesNoDecals));
	TestEqual(TEXT("a kerb's face of a master answering them: said"), FString(DecalProblem(EKind::Kerb, *Answers)), FString(Codes::FaceTakesDecals));
	TestNull(TEXT("a kerb's face of one answering none: nothing wrong"), DecalProblem(EKind::Kerb, *Deaf));
	TestNull(TEXT("paint that is a decal: nothing wrong"), DecalProblem(EKind::Marking, *Decal));
	TestNull(TEXT("glass of anything: nothing wrong"), DecalProblem(EKind::Glazing, *Deaf));

	// The library's own, each as its kind should be.
	const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
	int32 Looked = 0;
	for (int32 Index = 0; Index < Kinds->NumEnums() - 1; ++Index)
	{
		const EKind Kind = static_cast<EKind>(Kinds->GetValueByIndex(Index));
		if (Kind == EKind::Building || Kind == EKind::StreetPiece)
		{
			continue;
		}
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		const FString Path = DreamCity::SurfaceMaterialPath(Surface);
		const UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)));
		if (!TestNotNull(*(TEXT("the library's ") + Path), Material))
		{
			continue;
		}
		++Looked;
		TestNull(*(TEXT("the library's ") + Path + TEXT(" as its kind should be")), DecalProblem(Kind, *Material));
	}
	TestEqual(TEXT("each of the library's looked at, every kind but a grammar's and a profile's"), Looked, Kinds->NumEnums() - 3);

	// A city's own material for a kerb that takes them, said once, naming the kind; the library's for the rest, none.
	FDreamCityCompiledCity City;
	City.Definition.StreetMaterials.Add(TEXT("Kerb"), FDreamCityStreetMaterial{ TEXT("/Engine/EngineMaterials/WorldGridMaterial") });
	CheckDecals(TEXT("Decals.dct"), City);
	if (TestEqual(TEXT("one said"), City.Diagnostics.Num(), 1))
	{
		const FDreamCityDiagnostic& Said = City.Diagnostics[0];
		TestTrue(TEXT("the kerb's, a warning, of the city's file"), Said.Code == FString(Codes::FaceTakesDecals) && Said.Severity == EDreamCityDiagnosticSeverity::Warning
			&& Said.File == TEXT("Decals.dct") && Said.Message.StartsWith(TEXT("Kerb is drawn with its surfaces' /Engine/EngineMaterials/WorldGridMaterial")));
	}
	return true;
}
}

#endif
