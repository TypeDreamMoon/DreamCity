// Copyright DreamMoon. All Rights Reserved.

// Any mesh hooked up to the city's season and weather (DreamCity::Weathering): each slot's material copied, the original left
// as it is -- an upright piece's to take the weather, how much a parameter of its own, a slot of leaves' to follow the season
// first -- and the mesh given the copies; a slot taking the weather already left alone, so run again nothing changes; the
// meshes left as they are when only the copies are asked for, and everything when only what would be done is; a mesh outside
// the project's own content never touched; a skeletal mesh as a static one; the content browser offering it on a folder and on
// meshes. And a ground's copy as it always was: the season before the weather, its fallen leaves on, its instance the child
// of its root's copy.

#include "DreamCityTrails.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionStaticBool.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MaterialEditingLibrary.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshCompiler.h"
#include "ToolMenu.h"
#include "ToolMenus.h"
#include "UObject/Package.h"
#include "Weathered/DreamCityWeathering.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWeatheredTests
{
	using namespace DreamCity::Weathering;

	const TCHAR* const WeatheredPack = TEXT("/Temp/DreamCityWeatheredTest/Pack");
	const TCHAR* const WeatheredOut = TEXT("/Temp/DreamCityWeatheredTest/Out");

	/** A root material of a pack's, its colour a constant, in a package of its own. */
	UMaterial* PackMaterial(const FString& Name, const EMaterialShadingModel Shading = MSM_DefaultLit)
	{
		UPackage* Package = CreatePackage(*(FString(WeatheredPack) / Name));
		UMaterial* Material = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone | RF_Transient);
		UMaterialExpressionConstant3Vector* Colour = CastChecked<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass()));
		Colour->Constant = FLinearColor(0.4f, 0.3f, 0.2f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, FString(), MP_BaseColor);
		Material->SetShadingModel(Shading);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* PackInstance(const FString& Name, UMaterialInterface* Parent)
	{
		UPackage* Package = CreatePackage(*(FString(WeatheredPack) / Name));
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone | RF_Transient);
		Instance->SetParentEditorOnly(Parent);
		Instance->PostEditChange();
		return Instance;
	}

	/** The engine's cube, again, in a package of the pack's, its slots as given. */
	UStaticMesh* PackMesh(const FString& Name, const TArray<TPair<FName, UMaterialInterface*>>& Slots)
	{
		UPackage* Package = CreatePackage(*(FString(WeatheredPack) / Name));
		UStaticMesh* Mesh = DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), Package, *Name);
		Mesh->SetFlags(RF_Public | RF_Standalone | RF_Transient);
		FStaticMeshCompilingManager::Get().FinishAllCompilation();
		Mesh->GetStaticMaterials().Reset();
		for (const TPair<FName, UMaterialInterface*>& Slot : Slots)
		{
			Mesh->GetStaticMaterials().Add(FStaticMaterial(Slot.Value, Slot.Key, Slot.Key));
		}
		return Mesh;
	}

	FPropOptions TestOptions()
	{
		FPropOptions Options;
		Options.Out = WeatheredOut;
		Options.bSave = false;
		Options.Roots = { TEXT("/Temp/DreamCityWeatheredTest/") };
		return Options;
	}

	/** Whether a material's root calls a function of the path given. */
	bool Calls(const UMaterialInterface* Material, const TCHAR* Function)
	{
		const UMaterial* Root = Material ? Material->GetMaterial() : nullptr;
		for (const UMaterialExpression* Expression : Root ? Root->GetExpressions() : TConstArrayView<TObjectPtr<UMaterialExpression>>())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			if (Call && Call->MaterialFunction && Call->MaterialFunction->GetPathName().StartsWith(Function))
			{
				return true;
			}
		}
		return false;
	}

	UMaterialInterface* SlotOf(const UStaticMesh& Mesh, const int32 Slot)
	{
		return Mesh.GetStaticMaterials()[Slot].MaterialInterface;
	}
}

namespace DreamCityWeatheredTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatheredPropTest, "DreamCity.Editor.Weathered.AMeshsSlotsAreHookedUpToTheSeasonAndTheWeather",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatheredPropTest::RunTest(const FString& Parameters)
{
	UMaterial* Body = PackMaterial(TEXT("M_Body"));
	UMaterialInstanceConstant* BodyInstance = PackInstance(TEXT("MI_Body"), Body);
	UMaterial* Leaves = PackMaterial(TEXT("M_Leaves"));
	UMaterial* Surface = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_Surface.M_Surface"));
	if (!TestNotNull(TEXT("the library's master"), Surface))
	{
		return false;
	}
	UStaticMesh* Prop = PackMesh(TEXT("SM_Prop"), { { TEXT("Body"), BodyInstance }, { TEXT("Tree_Leaves"), Leaves }, { TEXT("Kerb"), Surface } });

	const FPropResult First = HookUp({ Prop }, TestOptions());
	for (const FString& Line : First.Lines)
	{
		AddInfo(Line);
	}
	TestFalse(TEXT("nothing failed"), First.bFailed);
	TestTrue(TEXT("the mesh given the copies"), First.Changed.Num() == 1 && First.Changed[0] == Prop);

	// The upright piece: its instance's copy the child of its root's copy, which takes the weather and how much by Weathered.
	const UMaterialInstanceConstant* Upright = Cast<UMaterialInstanceConstant>(SlotOf(*Prop, 0));
	float Weathered = 0.0f;
	TestTrue(TEXT("the body's slot an instance, MI_Body_Weathered"), Upright && Upright->GetName() == TEXT("MI_Body_Weathered"));
	TestTrue(TEXT("its parent the root's copy, taking the weather"), Upright && Upright->Parent && Upright->Parent->GetName() == TEXT("M_Body_Weathered")
		&& TakesWeather(Upright) && Calls(Upright, TEXT("/DreamCity/Materials/MF_DreamCityWeather")));
	TestTrue(TEXT("with a parameter Weathered, 1 unless set"), Upright && Upright->GetMaterial()->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(WeatheredParameter), Weathered)
		&& Weathered == 1.0f);
	TestFalse(TEXT("and no fallen leaves: no season on it"), Upright && Calls(Upright, TEXT("/DreamCity/Materials/MF_DreamCitySeason")));

	// The leaves: the season before the weather.
	const UMaterialInterface* Leafy = SlotOf(*Prop, 1);
	TestTrue(TEXT("the leaves' slot following the season, then the weather"), Leafy && Leafy->GetMaterial()->GetName() == TEXT("M_Leaves_Seasoned")
		&& Calls(Leafy, TEXT("/DreamCity/Materials/MF_DreamCitySeason")) && Calls(Leafy, TEXT("/DreamCity/Materials/MF_DreamCityWeather")));
	// Bent over where something treads: its World Position Offset the trodden bend's, its numbers parameters of its own.
	const UMaterial* LeafyRoot = Leafy ? Leafy->GetMaterial() : nullptr;
	const UMaterialExpression* Offsetting = LeafyRoot ? LeafyRoot->GetEditorOnlyData()->WorldPositionOffset.Expression : nullptr;
	const UMaterialExpressionMaterialFunctionCall* Bending = Cast<UMaterialExpressionMaterialFunctionCall>(Offsetting);
	float ReboundTime = 0.0f;
	TestTrue(TEXT("and bent over where something treads, by the trodden bend"), Bending && Bending->MaterialFunction
		&& Bending->MaterialFunction->GetPathName() == DreamCity::Trails::BendFunctionPath);
	TestTrue(TEXT("springing back as grass does unless an instance says"), LeafyRoot
		&& LeafyRoot->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(TEXT("ReboundTime")), ReboundTime) && ReboundTime == 4.0f);

	// The library's own, taking the weather already: left as it is. And the pack's own materials as they were.
	TestTrue(TEXT("a slot taking the weather already left as it is"), SlotOf(*Prop, 2) == Surface);
	TestTrue(TEXT("the pack's materials as they were"), BodyInstance->Parent == Body && !TakesWeather(Body) && !TakesWeather(Leaves));

	// Again: every slot takes the weather now, so nothing is made or changed.
	UMaterialInterface* const Before[] = { SlotOf(*Prop, 0), SlotOf(*Prop, 1), SlotOf(*Prop, 2) };
	const FPropResult Again = HookUp({ Prop }, TestOptions());
	TestTrue(TEXT("run again, nothing changes"), Again.Changed.IsEmpty() && SlotOf(*Prop, 0) == Before[0] && SlotOf(*Prop, 1) == Before[1] && SlotOf(*Prop, 2) == Before[2]);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatheredLeftAloneTest, "DreamCity.Editor.Weathered.OnlyWhatItIsAskedToChangeIsChanged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatheredLeftAloneTest::RunTest(const FString& Parameters)
{
	UMaterial* Plain = PackMaterial(TEXT("M_Plain"));
	UMaterial* Foliage = PackMaterial(TEXT("M_Foliage"), MSM_TwoSidedFoliage);

	// Which slots are leaves: a name ending with Leaves, whatever its case; one named; a root shaded as two-sided foliage.
	TestTrue(TEXT("Kit_Leaves, leaves and a slot named are leaves; Leaf is not"), IsLeafSlot(TEXT("Kit_Leaves"), Plain, {}) && IsLeafSlot(TEXT("leaves"), Plain, {})
		&& IsLeafSlot(TEXT("Crown"), Plain, { FName(TEXT("Crown")) }) && !IsLeafSlot(TEXT("Leaf"), Plain, {}));
	TestTrue(TEXT("a root shaded as two-sided foliage is"), IsLeafSlot(TEXT("Anything"), Foliage, {}));

	// Copies alone: the mesh as it was, its slots said for a kit.
	UStaticMesh* Kept = PackMesh(TEXT("SM_Kept"), { { TEXT("Body"), Plain } });
	FPropOptions Copies = TestOptions();
	Copies.bCopies = true;
	const FPropResult Copied = HookUp({ Kept }, Copies);
	TestTrue(TEXT("-Copies: the mesh as it was"), SlotOf(*Kept, 0) == Plain && Copied.Changed.IsEmpty());
	TestTrue(TEXT("its slots said for a kit"), Copied.Lines.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("Materials = (\"")) && Line.Contains(TEXT("M_Plain_Weathered")); }));

	// A dry run: nothing made, nothing changed, what would be said.
	UMaterial* Untouched = PackMaterial(TEXT("M_Untouched"));
	UStaticMesh* Dry = PackMesh(TEXT("SM_Dry"), { { TEXT("Body"), Untouched } });
	FPropOptions DryRun = TestOptions();
	DryRun.bDryRun = true;
	const FPropResult Said = HookUp({ Dry }, DryRun);
	TestTrue(TEXT("-DryRun: the mesh as it was, and no copy made"), SlotOf(*Dry, 0) == Untouched && Said.Changed.IsEmpty()
		&& !FindObject<UMaterial>(nullptr, TEXT("/Temp/DreamCityWeatheredTest/Out/M_Untouched_Weathered.M_Untouched_Weathered")));
	TestTrue(TEXT("what would be done said"), Said.Lines.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("would be copied")); }));

	// The engine's mesh: not the project's own, never touched.
	UStaticMesh* Engine = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* EngineSlot = Engine ? SlotOf(*Engine, 0) : nullptr;
	const FPropResult Outside = HookUp({ Engine }, TestOptions());
	TestTrue(TEXT("the engine's cube left alone"), Engine && SlotOf(*Engine, 0) == EngineSlot && Outside.Skipped == 1 && Outside.Changed.IsEmpty());

	// A skeletal mesh hooked up as a static one.
	UPackage* Package = CreatePackage(TEXT("/Temp/DreamCityWeatheredTest/Pack/SK_Prop"));
	USkeletalMesh* Skeletal = DuplicateObject<USkeletalMesh>(LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube")), Package, TEXT("SK_Prop"));
	if (TestNotNull(TEXT("the engine's skeletal cube"), Skeletal))
	{
		UMaterial* Shell = PackMaterial(TEXT("M_Shell"));
		Skeletal->SetFlags(RF_Public | RF_Standalone | RF_Transient);
		Skeletal->GetMaterials()[0].MaterialInterface = Shell;
		const FPropResult Hooked = HookUp({ Skeletal }, TestOptions());
		const UMaterialInterface* Now = Skeletal->GetMaterials()[0].MaterialInterface;
		TestTrue(TEXT("a skeletal mesh's slot given its copy, taking the weather"), Hooked.Changed.Num() == 1 && Now && Now->GetName() == TEXT("M_Shell_Weathered") && TakesWeather(Now));
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatheredGroundTest, "DreamCity.Editor.Weathered.AGroundsCopyTakesTheSeasonAndThenTheWeather",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatheredGroundTest::RunTest(const FString& Parameters)
{
	// As the commandlet's -Ground has always made it: the root's copy calling the season as a ground's -- Foliage off, Ground
	// on -- then the weather; the instance's copy the child of the root's copy, its parameters as they were; the original as
	// it was.
	UMaterial* Ground = PackMaterial(TEXT("M_Ground"));
	UMaterialInstanceConstant* Paving = PackInstance(TEXT("MI_Paving"), Ground);
	Paving->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Anything")), 0.5f);
	FWeatherer Weatherer(WeatheredOut);
	if (!TestTrue(TEXT("the library's functions"), Weatherer.LoadFunctions(/*bSeason*/ true)))
	{
		return false;
	}
	const UMaterialInstanceConstant* Copy = Cast<UMaterialInstanceConstant>(Weatherer.Copy(Paving, ECopy::Ground));
	TestTrue(TEXT("MI_Paving_Weathered, the child of M_Ground_Weathered"), Copy && Copy->GetName() == TEXT("MI_Paving_Weathered") && Copy->Parent
		&& Copy->Parent->GetName() == TEXT("M_Ground_Weathered"));
	TestTrue(TEXT("its parameters as they were"), Copy && Copy->ScalarParameterValues.Num() == Paving->ScalarParameterValues.Num());
	TestTrue(TEXT("the season, then the weather"), Calls(Copy, TEXT("/DreamCity/Materials/MF_DreamCitySeason")) && Calls(Copy, TEXT("/DreamCity/Materials/MF_DreamCityWeather")));
	bool bGround = false;
	for (const UMaterialExpression* Expression : Copy ? Copy->GetMaterial()->GetExpressions() : TConstArrayView<TObjectPtr<UMaterialExpression>>())
	{
		const UMaterialExpressionStaticBool* Flag = Cast<UMaterialExpressionStaticBool>(Expression);
		bGround |= Flag && Flag->Value;
	}
	TestTrue(TEXT("as a ground's"), bGround);
	TestTrue(TEXT("no Weathered parameter of a prop's"), Copy && !Copy->GetMaterial()->GetExpressions().ContainsByPredicate([](const UMaterialExpression* Expression)
	{
		const UMaterialExpressionScalarParameter* Scalar = Cast<UMaterialExpressionScalarParameter>(Expression);
		return Scalar && Scalar->ParameterName == WeatheredParameter;
	}));
	TestTrue(TEXT("the original as it was"), Paving->Parent == Ground && !TakesWeather(Ground));
	TestTrue(TEXT("asked again, the same copy"), Weatherer.Copy(Paving, ECopy::Ground) == Copy);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatheredMenuTest, "DreamCity.Editor.Weathered.TheContentBrowserOffersItOnAFolderAndOnMeshes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatheredMenuTest::RunTest(const FString& Parameters)
{
	UToolMenus* Menus = UToolMenus::TryGet();
	if (!Menus)
	{
		AddInfo(TEXT("no menus in this editor: nothing to offer it in"));
		return true;
	}
	for (const TCHAR* Name : { TEXT("ContentBrowser.FolderContextMenu"), TEXT("ContentBrowser.AssetContextMenu.StaticMesh"), TEXT("ContentBrowser.AssetContextMenu.SkeletalMesh") })
	{
		UToolMenu* Menu = Menus->ExtendMenu(Name);
		const FToolMenuSection* Section = Menu ? Menu->FindSection(TEXT("DreamCity")) : nullptr;
		const bool bOffered = Section && Section->Blocks.ContainsByPredicate([](const FToolMenuEntry& Entry) { return Entry.Name == TEXT("DreamCityHookUpWeather"); });
		TestTrue(FString::Printf(TEXT("%s: Dream City > Hook Up Season and Weather"), Name), bOffered);
	}
	return !HasAnyErrors();
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
