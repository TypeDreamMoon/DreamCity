// Copyright DreamMoon. All Rights Reserved.

// The vehicles' material function and masters, and the test car made in Blender as Traffic.md says vehicles are made. The
// function takes what a vehicle's materials give it and gives what they need, reading the look's seven floats from an
// instance's custom data or else its component's custom primitive data; the masters draw a vehicle's paint -- a livery's
// picture over it where switched on -- its lamps and its glass, near and far, from it; the plugin's function is the one the code makes. And the test car, imported as the project
// imports an FBX, comes in as it was made in Blender: its lamps' bands, its bones where they were put, unscaled and in real
// centimetres, front +X and left -Y, no bone of its armature object's, and its material slots.

#include "AssetImportTask.h"
#include "AnimationRuntime.h"
#include "AssetToolsModule.h"
#include "DreamCityVehicleLook.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "Materials/Material.h"
#include "MaterialCachedData.h"
#include "MaterialShared.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionThinTranslucentMaterialOutput.h"
#include "Materials/MaterialFunction.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleMaterialsTests
{
	/** A function's inputs' and outputs' names, in order. */
	void NamesOf(const UMaterialFunction& Function, TArray<FName>& OutInputs, TArray<FName>& OutOutputs)
	{
		TArray<FFunctionExpressionInput> Inputs;
		TArray<FFunctionExpressionOutput> Outputs;
		Function.GetInputsAndOutputs(Inputs, Outputs);
		for (const FFunctionExpressionInput& Input : Inputs)
		{
			OutInputs.Add(Input.ExpressionInput ? Input.ExpressionInput->InputName : NAME_None);
		}
		for (const FFunctionExpressionOutput& Output : Outputs)
		{
			OutOutputs.Add(Output.ExpressionOutput ? Output.ExpressionOutput->OutputName : NAME_None);
		}
	}

	FString Joined(const TArray<FName>& Names)
	{
		return FString::JoinBy(Names, TEXT(", "), [](const FName Name) { return Name.ToString(); });
	}

	/** Whether a material's property is fed by a call's output of that name. */
	bool FedBy(const FExpressionInput& Property, const UMaterialExpressionMaterialFunctionCall* Call, const FName Output)
	{
		const int32 Index = Call ? Call->FunctionOutputs.IndexOfByPredicate([Output](const FFunctionExpressionOutput& Each)
		{
			return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Output;
		}) : INDEX_NONE;
		return Index != INDEX_NONE && Property.Expression == Call && Property.OutputIndex == Index;
	}

	/** A material's call of the function given. */
	const UMaterialExpressionMaterialFunctionCall* CallIn(const UMaterial& Material, const UMaterialFunction* Function)
	{
		for (const UMaterialExpression* Expression : Material.GetExpressions())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			if (Call && Call->MaterialFunction == Function)
			{
				return Call;
			}
		}
		return nullptr;
	}

	/** Whether a call's input of that name is fed by another call's output of that name. */
	bool Feeds(const UMaterialExpressionMaterialFunctionCall* From, const FName Output, const UMaterialExpressionMaterialFunctionCall* To, const FName Input)
	{
		const FFunctionExpressionInput* Fed = To ? To->FunctionInputs.FindByPredicate([Input](const FFunctionExpressionInput& Each)
		{
			return Each.ExpressionInput && Each.ExpressionInput->InputName == Input;
		}) : nullptr;
		return Fed && FedBy(Fed->Input, From, Output);
	}
}

using namespace DreamCityVehicleMaterialsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleFunctionTest, "DreamCity.Editor.KitMeshes.TheVehicleFunctionReadsALookAndDrawsPaintLampsAndGlass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleFunctionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::KitMeshes;
	UPackage* Package = GetTransientPackage();
	UMaterialFunction* Function = CreateVehicleFunction(Package, MakeUniqueObjectName(Package, UMaterialFunction::StaticClass(), TEXT("Vehicle")));

	// What it takes and gives, as Traffic.md says.
	TArray<FName> Inputs;
	TArray<FName> Outputs;
	NamesOf(*Function, Inputs, Outputs);
	TArray<FName> Wanted = { TEXT("BodyColour"), TEXT("BodyMetallic"), TEXT("BodyRoughness"), TEXT("LampColour"), TEXT("ExtraColour") };
	for (const TPair<FName, float>& Each : DreamCity::Traffic::LampIntensityInputs())
	{
		Wanted.Add(Each.Key);
	}
	Wanted.Add(TEXT("VertexColour"));
	TestTrue(FString::Printf(TEXT("it takes %s"), *Joined(Inputs)), Inputs == Wanted);
	const TArray<FName> Given = { TEXT("Paint"), TEXT("Metallic"), TEXT("Roughness"), TEXT("Random"), TEXT("LampEmissive"), TEXT("LampBaseColor") };
	TestTrue(FString::Printf(TEXT("and gives %s"), *Joined(Outputs)), Outputs == Given);

	// Each of the seven floats an instance's custom data, else its component's custom primitive data of the same index.
	int32 Read = 0;
	for (const UMaterialExpression* Expression : Function->GetExpressions())
	{
		const UMaterialExpressionPerInstanceCustomData* Data = Cast<UMaterialExpressionPerInstanceCustomData>(Expression);
		const UMaterialExpressionScalarParameter* Primitive = Data ? Cast<UMaterialExpressionScalarParameter>(Data->DefaultValue.Expression) : nullptr;
		Read |= Primitive && Primitive->bUseCustomPrimitiveData && Primitive->PrimitiveDataIndex == Data->DataIndex ? 1 << Data->DataIndex : 0;
	}
	TestEqual(TEXT("it reads floats 0 to 6 from an instance, else from its component"), Read, (1 << DreamCity::Traffic::VehicleLookFloats) - 1);

	// A lamp's glow and its lens told whether its face turns to the vehicle's side: its normal turned into the vehicle's own
	// frame at the vertex, carried to the pixel.
	int32 Facing = 0;
	for (const UMaterialExpression* Expression : Function->GetExpressions())
	{
		const UMaterialExpressionCustom* Lamp = Cast<UMaterialExpressionCustom>(Expression);
		const FCustomInput* Told = Lamp && (Lamp->Description == TEXT("Lamp glow") || Lamp->Description == TEXT("Lamp lens"))
			? Lamp->Inputs.FindByPredicate([](const FCustomInput& Each) { return Each.InputName == TEXT("Sideways"); }) : nullptr;
		const UMaterialExpressionCustom* Sideways = Told ? Cast<UMaterialExpressionCustom>(Told->Input.Expression) : nullptr;
		const UMaterialExpressionVertexInterpolator* Carried = Sideways && Sideways->Inputs.Num() == 1 ? Cast<UMaterialExpressionVertexInterpolator>(Sideways->Inputs[0].Input.Expression) : nullptr;
		const UMaterialExpressionTransform* Turned = Carried ? Cast<UMaterialExpressionTransform>(Carried->Input.Expression) : nullptr;
		Facing += Turned && Turned->TransformSourceType == TRANSFORMSOURCE_World && Turned->TransformType == TRANSFORM_Instance
			&& Cast<UMaterialExpressionVertexNormalWS>(Turned->Input.Expression) ? 1 : 0;
	}
	TestEqual(TEXT("its glow and its lens told its face's facing in the vehicle's own frame, turned at the vertex"), Facing, 2);

	// The masters: the paint under the weather and a clear coat, the lamps lit, their lenses under the weather too; both drawn
	// by a skeletal mesh, instances and Nanite.
	UMaterialFunction* Weather = LoadObject<UMaterialFunction>(nullptr, *(FString(WeatherFunctionPath) + TEXT(".") + FPackageName::GetShortName(WeatherFunctionPath)));
	if (!TestNotNull(TEXT("the weather's function"), Weather))
	{
		return false;
	}
	UMaterial* Paint = CreateVehiclePaintMaster(Package, MakeUniqueObjectName(Package, UMaterial::StaticClass(), TEXT("VehiclePaint")), Function, Weather);
	UMaterial* Lamps = CreateVehicleLampsMaster(Package, MakeUniqueObjectName(Package, UMaterial::StaticClass(), TEXT("VehicleLamps")), Function, Weather);
	const UMaterialEditorOnlyData& PaintData = *Paint->GetEditorOnlyData();
	const UMaterialEditorOnlyData& LampsData = *Lamps->GetEditorOnlyData();
	const UMaterialExpressionMaterialFunctionCall* PaintCall = CallIn(*Paint, Function);
	const UMaterialExpressionMaterialFunctionCall* PaintWeather = CallIn(*Paint, Weather);
	const UMaterialExpressionMaterialFunctionCall* LampsCall = CallIn(*Lamps, Function);
	const UMaterialExpressionMaterialFunctionCall* LampsWeather = CallIn(*Lamps, Weather);
	TestTrue(TEXT("the paint master clear coated"), Paint->GetShadingModels().HasShadingModel(MSM_ClearCoat));
	TestTrue(TEXT("its roughness the function's under the weather, its metallic the function's"), Feeds(PaintCall, TEXT("Roughness"), PaintWeather, TEXT("Roughness"))
		&& FedBy(PaintData.BaseColor, PaintWeather, TEXT("BaseColor")) && FedBy(PaintData.Roughness, PaintWeather, TEXT("Roughness")) && FedBy(PaintData.Metallic, PaintCall, TEXT("Metallic")));
	// Its colour the function's, and its livery's picture over it where an instance switches Livery on -- off unless said --
	// by the picture's alpha; under the weather, so the picture is wet and under snow with the paint.
	const UMaterialExpressionStaticSwitchParameter* Livery = nullptr;
	for (UMaterialExpression* Expression : Paint->GetExpressions())
	{
		Livery = Livery ? Livery : Cast<UMaterialExpressionStaticSwitchParameter>(Expression);
	}
	const UMaterialExpressionLinearInterpolate* Over = Livery ? Cast<UMaterialExpressionLinearInterpolate>(Livery->A.Expression) : nullptr;
	const UMaterialExpressionTextureSampleParameter2D* Picture = Over ? Cast<UMaterialExpressionTextureSampleParameter2D>(Over->B.Expression) : nullptr;
	const FFunctionExpressionInput* Weathered = PaintWeather ? PaintWeather->FunctionInputs.FindByPredicate([](const FFunctionExpressionInput& Each)
	{
		return Each.ExpressionInput && Each.ExpressionInput->InputName == TEXT("BaseColor");
	}) : nullptr;
	TestTrue(TEXT("its livery a static switch, off unless said, under the weather"), Livery && Livery->ParameterName == DreamCity::Traffic::LiveryName && !Livery->DefaultValue
		&& Weathered && Weathered->Input.Expression == Livery);
	TestTrue(TEXT("off, the function's paint"), Livery && FedBy(Livery->B, PaintCall, TEXT("Paint")));
	TestTrue(TEXT("on, its picture over the function's paint by its alpha"), Over && FedBy(Over->A, PaintCall, TEXT("Paint")) && Picture
		&& Picture->ParameterName == DreamCity::Traffic::LiveryTextureName && Picture->SamplerType == SAMPLERTYPE_Color && Over->B.OutputIndex == 0
		&& Over->Alpha.Expression == Picture && Over->Alpha.OutputIndex == 4);
	TestTrue(TEXT("the lamps master its lens's colour under the weather and its glow"), Feeds(LampsCall, TEXT("LampBaseColor"), LampsWeather, TEXT("BaseColor"))
		&& FedBy(LampsData.BaseColor, LampsWeather, TEXT("BaseColor")) && FedBy(LampsData.EmissiveColor, LampsCall, TEXT("LampEmissive")));
	const FFunctionExpressionInput* Extra = LampsCall ? LampsCall->FunctionInputs.FindByPredicate([](const FFunctionExpressionInput& Each)
	{
		return Each.ExpressionInput && Each.ExpressionInput->InputName == TEXT("ExtraColour");
	}) : nullptr;
	const UMaterialExpressionVectorParameter* ExtraParameter = Extra ? Cast<UMaterialExpressionVectorParameter>(Extra->Input.Expression) : nullptr;
	TestTrue(TEXT("its extra lamps' colour a parameter of its own, white unless an instance says"), ExtraParameter
		&& ExtraParameter->ParameterName == TEXT("ExtraColour") && ExtraParameter->DefaultValue == FLinearColor::White);
	bool bDrawn = true;
	for (const UMaterial* Master : { Paint, Lamps })
	{
		bDrawn &= Master->GetUsageByFlag(MATUSAGE_SkeletalMesh) && Master->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes) && Master->GetUsageByFlag(MATUSAGE_Nanite);
	}
	TestTrue(TEXT("both drawn by a skeletal mesh, by instances and by Nanite"), bDrawn);

	// The glass near by, a thin translucent pane lit forward at its surface, its roughness under the weather and the light
	// through it given; far off, opaque, its colour and roughness under the weather; each reading the vehicle function, so a
	// kind drawn in either reads the traffic's look.
	UMaterial* Glass = CreateVehicleGlassMaster(Package, MakeUniqueObjectName(Package, UMaterial::StaticClass(), TEXT("VehicleGlass")), Function, Weather);
	UMaterial* FarGlass = CreateVehicleGlassFarMaster(Package, MakeUniqueObjectName(Package, UMaterial::StaticClass(), TEXT("VehicleGlassFar")), Function, Weather);
	const UMaterialExpressionMaterialFunctionCall* GlassWeather = CallIn(*Glass, Weather);
	const UMaterialExpressionMaterialFunctionCall* FarWeather = CallIn(*FarGlass, Weather);
	bool bThrough = false;
	for (const UMaterialExpression* Expression : Glass->GetExpressions())
	{
		const UMaterialExpressionThinTranslucentMaterialOutput* Thin = Cast<UMaterialExpressionThinTranslucentMaterialOutput>(Expression);
		bThrough |= Thin && Thin->TransmittanceColor.Expression != nullptr;
	}
	TestTrue(TEXT("the near glass thin translucent, lit forward at its surface"), Glass->GetShadingModels().HasShadingModel(MSM_ThinTranslucent)
		&& IsTranslucentBlendMode(Glass->GetBlendMode()) && Glass->TranslucencyLightingMode == TLM_SurfacePerPixelLighting);
	TestTrue(TEXT("its roughness under the weather, the light through it given, its cover"), FedBy(Glass->GetEditorOnlyData()->Roughness, GlassWeather, TEXT("Roughness"))
		&& bThrough && Glass->GetEditorOnlyData()->Opacity.Expression != nullptr);
	TestTrue(TEXT("the far glass opaque, its colour and roughness under the weather"), FarGlass->GetBlendMode() == BLEND_Opaque
		&& FarGlass->GetShadingModels().HasShadingModel(MSM_DefaultLit) && FedBy(FarGlass->GetEditorOnlyData()->BaseColor, FarWeather, TEXT("BaseColor"))
		&& FedBy(FarGlass->GetEditorOnlyData()->Roughness, FarWeather, TEXT("Roughness")));
	TestTrue(TEXT("both reading the vehicle function, drawn by a skeletal mesh, by instances and by Nanite"), CallIn(*Glass, Function) && CallIn(*FarGlass, Function)
		&& Glass->GetUsageByFlag(MATUSAGE_SkeletalMesh) && FarGlass->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes) && FarGlass->GetUsageByFlag(MATUSAGE_Nanite));

	// The plugin's own, as the kits were last made: the same as the code makes.
	const UMaterialFunction* Committed = LoadObject<UMaterialFunction>(nullptr, DreamCity::Traffic::VehicleFunctionPath);
	if (TestNotNull(TEXT("the plugin has the vehicle function"), Committed))
	{
		TArray<FName> CommittedInputs;
		TArray<FName> CommittedOutputs;
		NamesOf(*Committed, CommittedInputs, CommittedOutputs);
		TestTrue(TEXT("taking and giving what the code's does"), CommittedInputs == Inputs && CommittedOutputs == Outputs);
	}
	const UMaterial* CommittedPaint = LoadObject<UMaterial>(nullptr, DreamCity::Traffic::VehiclePaintMasterPath);
	TArray<FMaterialParameterInfo> Switches;
	TArray<FMaterialParameterInfo> Textures;
	TArray<FGuid> Ids;
	if (CommittedPaint)
	{
		CommittedPaint->GetAllStaticSwitchParameterInfo(Switches, Ids);
		CommittedPaint->GetAllTextureParameterInfo(Textures, Ids);
	}
	TestTrue(TEXT("and its paint master, its livery switched and its picture"), CommittedPaint
		&& Switches.ContainsByPredicate([](const FMaterialParameterInfo& Info) { return Info.Name == DreamCity::Traffic::LiveryName; })
		&& Textures.ContainsByPredicate([](const FMaterialParameterInfo& Info) { return Info.Name == DreamCity::Traffic::LiveryTextureName; }));
	const UMaterial* CommittedLamps = LoadObject<UMaterial>(nullptr, DreamCity::Traffic::VehicleLampsMasterPath);
	TArray<FMaterialParameterInfo> Vectors;
	if (CommittedLamps)
	{
		CommittedLamps->GetAllVectorParameterInfo(Vectors, Ids);
	}
	TestTrue(TEXT("and its lamps master, its extra lamps' colour"), CommittedLamps
		&& Vectors.ContainsByPredicate([](const FMaterialParameterInfo& Info) { return Info.Name == DreamCity::Traffic::ExtraColourName; }));
	for (const TCHAR* Path : { DreamCity::Traffic::VehicleGlassMasterPath, DreamCity::Traffic::VehicleGlassFarMasterPath })
	{
		const UMaterial* CommittedGlass = LoadObject<UMaterial>(nullptr, Path);
		bool bReads = false;
		for (const FMaterialFunctionInfo& Info : CommittedGlass ? CommittedGlass->GetCachedExpressionData().FunctionInfos : TArray<FMaterialFunctionInfo>())
		{
			bReads |= Info.Function.Get() == Committed;
		}
		TestTrue(FString::Printf(TEXT("and its glass master %s, reading the vehicle function"), Path), CommittedGlass && Committed && bReads);
	}
	const UMaterial* CommittedNear = LoadObject<UMaterial>(nullptr, DreamCity::Traffic::VehicleGlassMasterPath);
	const UMaterial* CommittedFar = LoadObject<UMaterial>(nullptr, DreamCity::Traffic::VehicleGlassFarMasterPath);
	TestTrue(TEXT("the near one thin translucent, the far one opaque"), CommittedNear && CommittedFar && CommittedNear->GetShadingModels().HasShadingModel(MSM_ThinTranslucent)
		&& IsTranslucentBlendMode(CommittedNear->GetBlendMode()) && CommittedFar->GetBlendMode() == BLEND_Opaque);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleImportTest, "DreamCity.Editor.Vehicles.ACarMadeInBlenderComesInAsItWasMade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleImportTest::RunTest(const FString& Parameters)
{
	namespace Traffic = DreamCity::Traffic;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	if (!TestTrue(TEXT("the plugin"), Plugin.IsValid()))
	{
		return false;
	}
	// The test car Tools/Blender/DreamCityTestCar.py makes, imported as the project imports an FBX.
	const FString Fbx = FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests/Vehicles/SK_Veh_TestCar.fbx")));
	if (!TestTrue(FString::Printf(TEXT("the test car at %s"), *Fbx), FPaths::FileExists(Fbx)))
	{
		return false;
	}
	const IConsoleVariable* Interchange = IConsoleManager::Get().FindConsoleVariable(TEXT("Interchange.FeatureFlags.Import.FBX"));
	AddInfo(FString::Printf(TEXT("imported by %s"), Interchange && Interchange->GetBool() ? TEXT("Interchange") : TEXT("the FBX importer")));
	const TStrongObjectPtr<UAssetImportTask> Task(NewObject<UAssetImportTask>());
	Task->Filename = Fbx;
	Task->DestinationPath = TEXT("/Temp/DreamCityVehicleImport");
	Task->bAutomated = true;
	Task->bReplaceExisting = true;
	Task->bSave = false;
	Task->bAsync = false;
	FAssetToolsModule::GetModule().Get().ImportAssetTasks({ Task.Get() });
	USkeletalMesh* Mesh = nullptr;
	for (UObject* Object : Task->GetObjects())
	{
		Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Object);
	}
	if (!TestNotNull(TEXT("it comes in a skeletal mesh"), Mesh))
	{
		return false;
	}

	// Its slots by name.
	TArray<FName> Slots;
	for (const FSkeletalMaterial& Material : Mesh->GetMaterials())
	{
		Slots.Add(Material.MaterialSlotName);
	}
	const TArray<FName> Wanted = { TEXT("Paint"), TEXT("Trim"), TEXT("Glass"), TEXT("Lamps"), TEXT("Interior"), TEXT("Wheels"), TEXT("Plate") };
	bool bSlots = Slots.Num() == Wanted.Num();
	for (const FName Slot : Wanted)
	{
		bSlots &= Slots.Contains(Slot);
	}
	TestTrue(FString::Printf(TEXT("its slots %s"), *Joined(Slots)), bSlots);

	// Its bones: root its first -- the armature object, named Armature, no bone of its own -- the body on it, every part on the
	// body; each where Blender put it, in real centimetres, its front along +X and its left along -Y; none scaled or turned.
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	struct FWhere
	{
		const TCHAR* Name;
		FVector Location;
	};
	const FWhere Parts[] = { { TEXT("wheel_fl"), FVector(140.0, -78.0, 33.0) }, { TEXT("wheel_fr"), FVector(140.0, 78.0, 33.0) },
		{ TEXT("wheel_rl"), FVector(-140.0, -78.0, 33.0) }, { TEXT("wheel_rr"), FVector(-140.0, 78.0, 33.0) }, { TEXT("door_fl"), FVector(75.0, -90.0, 75.0) },
		{ TEXT("door_fr"), FVector(75.0, 90.0, 75.0) }, { TEXT("door_rl"), FVector(-25.0, -90.0, 75.0) }, { TEXT("door_rr"), FVector(-25.0, 90.0, 75.0) },
		{ TEXT("hood"), FVector(95.0, 0.0, 100.0) }, { TEXT("trunk"), FVector(-115.0, 0.0, 100.0) }, { TEXT("bumper_f"), FVector(215.0, 0.0, 42.0) },
		{ TEXT("bumper_r"), FVector(-215.0, 0.0, 42.0) } };
	const int32 Body = Bones.FindBoneIndex(TEXT("body"));
	TestTrue(FString::Printf(TEXT("its bones, %d: root first, no Armature among them, the body on it"), Bones.GetNum()), Bones.GetNum() == 14
		&& Bones.GetBoneName(0) == TEXT("root") && Bones.FindBoneIndex(TEXT("Armature")) == INDEX_NONE && Body != INDEX_NONE && Bones.GetParentIndex(Body) == 0);
	FString Misplaced;
	for (const FWhere& Part : Parts)
	{
		const int32 Bone = Bones.FindBoneIndex(Part.Name);
		const FVector At = Bone == INDEX_NONE ? FVector(MAX_dbl) : FAnimationRuntime::GetComponentSpaceTransformRefPose(Bones, Bone).GetLocation();
		if (Bone == INDEX_NONE || Bones.GetParentIndex(Bone) != Body || !At.Equals(Part.Location, 0.5))
		{
			Misplaced += FString::Printf(TEXT(" %s at %s;"), Part.Name, *At.ToString());
		}
	}
	TestTrue(FString::Printf(TEXT("each part on the body, where it was made, front +X and left -Y:%s"), Misplaced.IsEmpty() ? TEXT(" all") : *Misplaced), Misplaced.IsEmpty());
	FString Scaled;
	for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
	{
		const FTransform& Pose = Bones.GetRefBonePose()[Bone];
		if (!Pose.GetScale3D().Equals(FVector::OneVector, 1.0e-4) || !Pose.GetRotation().Equals(FQuat::Identity, 1.0e-4))
		{
			Scaled += FString::Printf(TEXT(" %s scale %s rotation %s;"), *Bones.GetBoneName(Bone).ToString(), *Pose.GetScale3D().ToString(), *Pose.GetRotation().Rotator().ToString());
		}
	}
	TestTrue(FString::Printf(TEXT("no bone scaled or turned:%s"), Scaled.IsEmpty() ? TEXT(" none") : *Scaled), Scaled.IsEmpty());
	const FBox Bounds = Mesh->GetImportedBounds().GetBox();
	TestTrue(FString::Printf(TEXT("its size real, 460 by 180 cm and its wheels on the ground: %s"), *Bounds.ToString()), FMath::IsNearlyEqual(Bounds.GetSize().X, 460.0, 0.5)
		&& FMath::IsNearlyEqual(Bounds.GetSize().Y, 180.0, 0.5) && FMath::IsNearlyEqual(Bounds.Min.Z, 0.0, 0.5));

	// Its lamps: every band Blender gave the Lamps slot's corners, each red the band it was given. Every other slot's corners
	// are left as they come, white, and read by no material.
	const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
	if (!TestTrue(TEXT("its first level of detail"), Model && Model->LODModels.Num() > 0))
	{
		return false;
	}
	uint32 Bands = 0;
	int32 Furthest = 0;
	TSet<uint32> Seen;
	for (const FSkelMeshSection& Section : Model->LODModels[0].Sections)
	{
		if (!Mesh->GetMaterials().IsValidIndex(Section.MaterialIndex) || Mesh->GetMaterials()[Section.MaterialIndex].MaterialSlotName != TEXT("Lamps"))
		{
			continue;
		}
		for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
		{
			const int32 Band = Traffic::LampBandOf(Vertex.Color.R);
			Bands |= 1u << Band;
			Furthest = FMath::Max(Furthest, FMath::Abs(Vertex.Color.R - (16 + 32 * Band)));
			Seen.Add(Vertex.Color.DWColor());
		}
	}
	FString Colours;
	for (const uint32 Each : Seen)
	{
		const FColor Colour(Each);
		Colours += FString::Printf(TEXT(" (%d, %d, %d, %d)"), Colour.R, Colour.G, Colour.B, Colour.A);
	}
	AddInfo(FString::Printf(TEXT("the Lamps slot's corners:%s"), *Colours));
	TestEqual(TEXT("its lamps every band"), Bands, 0xFFu);
	TestEqual(TEXT("each red its band's middle, as Blender wrote it"), Furthest, 0);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
