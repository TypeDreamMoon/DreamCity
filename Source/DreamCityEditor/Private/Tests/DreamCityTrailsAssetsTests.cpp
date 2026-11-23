// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's assets and passes: the map, its materials and its function are made as the materials read them; and
// drawn on the GPU (a real RHI, -RenderOffScreen) the map is the one the CPU works out -- its times to the bit, the map only
// ever moved and stamped, and which way and how heavily within what the stamps' colours carry.

#include "DreamCityNight.h"
#include "DreamCityTrails.h"
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstance.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "TextureResource.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrailsAssetsTests
{
	UTextureRenderTarget2D* Target(const int32 Size, const ETextureRenderTargetFormat Format)
	{
		UTextureRenderTarget2D* Out = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		Out->RenderTargetFormat = Format;
		Out->ClearColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		Out->bAutoGenerateMips = false;
		Out->Filter = TF_Nearest;
		Out->InitAutoFormat(Size, Size);
		Out->UpdateResourceImmediate(true);
		return Out;
	}

	FDreamCityTrailStamp Foot(const FVector2D& From, const FVector2D& To, const float Weight)
	{
		FDreamCityTrailStamp Stamp;
		Stamp.From = From;
		Stamp.To = To;
		Stamp.Radius = 30.0f;
		Stamp.Weight = Weight;
		Stamp.Direction = (To - From).IsNearlyZero() ? FVector2D(0.0, 1.0) : (To - From).GetSafeNormal();
		return Stamp;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsAssetsTest, "DreamCity.Trails.Materials.TheMapItsPassesAndItsFunctionAreMade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsAssetsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const UTextureRenderTarget2D* Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
	if (TestNotNull(TEXT("the map"), Map))
	{
		TestTrue(TEXT("a 32-bit float map, as many cells across as the trails draw, read blended"), Map->RenderTargetFormat == RTF_RGBA32f
			&& Map->SizeX == DefaultSize && Map->SizeY == DefaultSize && Map->Filter == TF_Bilinear);
	}
	const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	if (TestNotNull(TEXT("the collection"), Collection))
	{
		const FCollectionVectorParameter* Where = Collection->VectorParameters.FindByPredicate([](const FCollectionVectorParameter& Each) { return Each.ParameterName == Parameter; });
		const FCollectionScalarParameter* When = Collection->ScalarParameters.FindByPredicate([](const FCollectionScalarParameter& Each) { return Each.ParameterName == NowParameter; });
		TestTrue(TEXT("it says where the map is, off unless a game draws it, by the same identity every time"), Where && Where->Id == ParameterId(Parameter) && Where->DefaultValue.A == 0.0f);
		TestTrue(TEXT("and what time its cells' T are of"), When && When->Id == ParameterId(NowParameter));
	}
	const UMaterial* Stamp = LoadObject<UMaterial>(nullptr, StampMaterialPath);
	const UMaterial* Merge = LoadObject<UMaterial>(nullptr, MergeMaterialPath);
	TestTrue(TEXT("the stamp pass adds its pieces up, unlit"), Stamp && Stamp->BlendMode == BLEND_Additive && Stamp->GetShadingModels().HasOnlyShadingModel(MSM_Unlit));
	if (TestTrue(TEXT("the merge pass writes what it works out as it is, unlit and negative too"), Merge && Merge->BlendMode == BLEND_Opaque && Merge->bAllowNegativeEmissiveColor))
	{
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Merge->GetAllTextureParameterInfo(Infos, Ids);
		TestTrue(TEXT("reading the map as it was and the frame's stamps"), Infos.ContainsByPredicate([](const FMaterialParameterInfo& Each) { return Each.Name == HistoryParameter; })
			&& Infos.ContainsByPredicate([](const FMaterialParameterInfo& Each) { return Each.Name == StampsParameter; }));
		Merge->GetAllScalarParameterInfo(Infos, Ids);
		TestTrue(TEXT("at a time, nothing older than a floor"), Infos.ContainsByPredicate([](const FMaterialParameterInfo& Each) { return Each.Name == NowMergeParameter; })
			&& Infos.ContainsByPredicate([](const FMaterialParameterInfo& Each) { return Each.Name == FloorParameter; }));
	}
	UMaterialFunction* Function = LoadObject<UMaterialFunction>(nullptr, FunctionPath);
	if (TestNotNull(TEXT("the function"), Function))
	{
		TArray<FFunctionExpressionInput> Inputs;
		TArray<FFunctionExpressionOutput> Outputs;
		Function->GetInputsAndOutputs(Inputs, Outputs);
		TArray<FName> Names;
		for (const FFunctionExpressionOutput& Each : Outputs)
		{
			Names.Add(Each.ExpressionOutput ? Each.ExpressionOutput->OutputName : NAME_None);
		}
		TestTrue(TEXT("it gives how long ago, which way, how heavily and how much of the map is there"),
			Names == TArray<FName>{ TEXT("Age"), TEXT("Direction"), TEXT("Weight"), TEXT("Inside") });
		TestTrue(TEXT("at a point given, the pixel's own unless"), Inputs.Num() == 1 && Inputs[0].ExpressionInput && Inputs[0].ExpressionInput->InputName == TEXT("WorldPosition"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsGpuTest, "DreamCity.Trails.Rhi.TheMapDrawnOnTheGpuIsTheOneTheCpuWorksOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsGpuTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	if (FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		AddInfo(TEXT("needs a real RHI to draw (-RenderOffScreen): not drawn under -nullrhi"));
		return true;
	}
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	UMaterialInterface* StampMaterial = LoadObject<UMaterialInterface>(nullptr, StampMaterialPath);
	UMaterialInterface* MergeMaterial = LoadObject<UMaterialInterface>(nullptr, MergeMaterialPath);
	if (!TestNotNull(TEXT("a world"), World) || !TestNotNull(TEXT("the stamp material"), StampMaterial) || !TestNotNull(TEXT("the merge material"), MergeMaterial))
	{
		return false;
	}
	constexpr int32 Size = 64;
	constexpr float MaxAge = 2.0f;
	FPasses Passes;
	Passes.Map = Target(Size, RTF_RGBA32f);
	Passes.History = Target(Size, RTF_RGBA32f);
	Passes.Stamps = Target(Size, RTF_RGBA16f);
	Passes.StampMaterial = StampMaterial;
	Passes.Merge = UMaterialInstanceDynamic::Create(MergeMaterial, GetTransientPackage());
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}

	// A walk across the map and back, the map following, then standing; a second walker; over more than MaxAge, so some of it is
	// older than the floor.
	FMap Cpu;
	FGrid Grid = GridAt(FVector2D::ZeroVector, Size, 800.0);
	const float Start = 1000.0f;
	Reset(Cpu, Grid, Start, MaxAge);
	UKismetRenderingLibrary::ClearRenderTarget2D(World, Passes.Map, FLinearColor(Start - MaxAge, 0.0f, 0.0f, 0.0f));
	TSet<FIntPoint> Borderline;
	FVector2D Was(-300.0, -100.0);
	for (int32 Frame = 1; Frame <= 200; ++Frame)
	{
		const float Now = Start + Frame / 60.0f;
		const FVector2D Is = Frame <= 150 ? Was + FVector2D(4.0, 1.5) : Was;
		TArray<FDreamCityTrailStamp> Pieces = { Foot(Was, Is, 0.5f) };
		if (Frame % 3 == 0)
		{
			Pieces.Add(Foot(FVector2D(100.0, 200.0 - Frame), FVector2D(100.0, 197.0 - Frame), 1.0f));
		}
		const FGrid Next = GridAt(Is * 0.5, Size, 800.0);
		const FIntPoint Shift = Next.Origin - Grid.Origin;
		// Cells a stamp barely reaches, where the pixel's coverage and the CPU's may fall either side of TroddenLeast.
		TArray<FVector3f> Stamped;
		Stamp(Next, Pieces, Stamped);
		for (int32 Index = 0; Index < Stamped.Num(); ++Index)
		{
			if (Stamped[Index].X > TroddenLeast * 0.5f && Stamped[Index].X < TroddenLeast * 2.0f)
			{
				Borderline.Add(Next.Origin + FIntPoint(Index % Size, Index / Size));
			}
		}
		Step(Cpu, Next, Pieces, Now, MaxAge);
		DrawPasses(World, Passes, Next, Pieces, Shift, Now, Now - MaxAge);
		Grid = Next;
		Was = Is;
	}
	FlushRenderingCommands();
	TArray<FLinearColor> Pixels;
	Passes.Map->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels);
	if (!TestEqual(TEXT("the map read back"), Pixels.Num(), Size * Size))
	{
		return false;
	}
	int32 Compared = 0;
	int32 Trodden = 0;
	int32 TimesOff = 0;
	float PushOff = 0.0f;
	for (int32 Index = 0; Index < Pixels.Num(); ++Index)
	{
		if (Borderline.Contains(Grid.Origin + FIntPoint(Index % Size, Index / Size)))
		{
			continue;
		}
		const FDreamCityTrailCell& Want = Cpu.Cells[Index];
		++Compared;
		Trodden += Want.T > Start + 200 / 60.0f - MaxAge ? 1 : 0;
		TimesOff += Pixels[Index].R == Want.T ? 0 : 1;
		PushOff = FMath::Max(PushOff, FMath::Max(FMath::Abs(Pixels[Index].G - Want.Push.X), FMath::Abs(Pixels[Index].B - Want.Push.Y)));
	}
	AddInfo(FString::Printf(TEXT("%d cells compared, %d trodden on within MaxAge, %d near a stamp's edge left out"), Compared, Trodden, Borderline.Num()));
	TestTrue(TEXT("the walks are on the map"), Trodden > 50);
	TestEqual(TEXT("every time is the CPU's, to the bit"), TimesOff, 0);
	TestTrue(FString::Printf(TEXT("which way and how heavily, within what the stamps carry (off by %.4f at most)"), PushOff), PushOff <= 0.02f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsGameTest, "DreamCity.Trails.Rhi.AGameWorldDrawsWhatTreadsInItIntoTheMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsGameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	if (FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		AddInfo(TEXT("needs a real RHI to draw (-RenderOffScreen): not drawn under -nullrhi"));
		return true;
	}
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { RemoveWriter(World, TEXT("Walker")); World->DestroyWorld(false); };
	UDreamCityTrailsSubsystem* Trails = World->GetSubsystem<UDreamCityTrailsSubsystem>();
	if (!TestNotNull(TEXT("the collection"), Collection) || !TestNotNull(TEXT("a game's world has the trodden ground"), Trails))
	{
		return false;
	}
	// Someone standing a metre from the map's centre, which with no player stays where it is.
	AddWriter(World, TEXT("Walker"), [](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		Out.Add(Foot(FVector2D(100.0, 0.0), FVector2D(100.0, 0.0), 1.0f));
	});
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	Trails->OnWorldBeginPlay(*World);
	for (int32 Frame = 0; Frame < 3; ++Frame)
	{
		Trails->Tick(1.0f / 60.0f);
	}
	FlushRenderingCommands();
	UTextureRenderTarget2D* Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
	TArray<FLinearColor> Pixels;
	if (!TestNotNull(TEXT("the map"), Map) || !TestTrue(TEXT("read back"), Map->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels)))
	{
		return false;
	}
	const FGrid& Grid = Trails->GetGrid();
	const FVector2D Corner = Grid.Centre() - FVector2D(Grid.Extent() * 0.5);
	const auto At = [&](const FVector2D& Where) { return Pixels[FMath::FloorToInt((Where.Y - Corner.Y) / Grid.CellSize) * Grid.Size + FMath::FloorToInt((Where.X - Corner.X) / Grid.CellSize)]; };
	const float Now = Trails->GetNow();
	const FLinearColor Under = At(FVector2D(100.0, 0.0));
	const FLinearColor Away = At(FVector2D(-1000.0, 500.0));
	TestTrue(TEXT("where it stands was trodden on now, heavily"), Under.R == Now && FMath::IsNearlyEqual(FVector2D(Under.G, Under.B).Size(), 1.0, 0.02));
	TestTrue(TEXT("elsewhere nothing was"), Now - Away.R >= DreamCity::Trails::DefaultMaxAge - 0.01f && Away.G == 0.0f && Away.B == 0.0f);
	const FLinearColor Where = UKismetMaterialLibrary::GetVectorParameterValue(World, Collection, Parameter);
	TestTrue(TEXT("and the collection says where the map is and that it is drawn"), Where.A == 1.0f && FMath::IsNearlyEqual(Where.B, static_cast<float>(Grid.Extent())));
	TestEqual(TEXT("what trod this frame"), Trails->GetLastStamps().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsReadersTest, "DreamCity.Trails.Materials.TheGroundAndThePlantsReadTheTroddenGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsReadersTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const auto InputsOf = [](UMaterialFunction* Function)
	{
		TArray<FFunctionExpressionInput> Inputs;
		TArray<FFunctionExpressionOutput> Outputs;
		TArray<FName> Names;
		if (Function)
		{
			Function->GetInputsAndOutputs(Inputs, Outputs);
		}
		for (const FFunctionExpressionInput& Each : Inputs)
		{
			Names.Add(Each.ExpressionInput ? Each.ExpressionInput->InputName : NAME_None);
		}
		for (const FFunctionExpressionOutput& Each : Outputs)
		{
			Names.Add(Each.ExpressionOutput ? FName(*(TEXT("out:") + Each.ExpressionOutput->OutputName.ToString())) : NAME_None);
		}
		return Names;
	};
	const TArray<FName> Season = InputsOf(LoadObject<UMaterialFunction>(nullptr, TEXT("/DreamCity/Materials/MF_DreamCitySeason.MF_DreamCitySeason")));
	for (const TCHAR* Name : { TEXT("Trodden"), TEXT("Trampled"), TEXT("PushDistance"), TEXT("PileUp"), TEXT("LeafRecover"), TEXT("TrampleDarken"), TEXT("TrampleRecover") })
	{
		TestTrue(FString::Printf(TEXT("the season takes %s"), Name), Season.Contains(FName(Name)));
	}
	const UMaterial* Surface = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_Surface.M_Surface"));
	float Recover = 0.0f;
	TestTrue(TEXT("the master's instances set how soon the fallen leaves lie over a path again"), Surface
		&& Surface->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(TEXT("LeafRecover")), Recover) && Recover == 60.0f);
	for (const TCHAR* Lawn : { TEXT("/DreamCity/Materials/Streets/MI_Park.MI_Park"), TEXT("/DreamCity/Materials/Streets/MI_Ground.MI_Ground") })
	{
		const UMaterialInstance* Instance = LoadObject<UMaterialInstance>(nullptr, Lawn);
		bool bOn = false;
		FGuid Id;
		TestTrue(FString::Printf(TEXT("%s is a lawn pressed where something treads"), Lawn), Instance
			&& Instance->GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(TEXT("Trampled")), bOn, Id) && bOn);
	}
	const TArray<FName> Bend = InputsOf(LoadObject<UMaterialFunction>(nullptr, BendFunctionPath));
	TestTrue(TEXT("the trodden bend takes what offsets a plant already and gives it with the bend"), Bend.Contains(TEXT("Offset")) && Bend.Contains(TEXT("out:WorldPositionOffset")));
	for (const TCHAR* Name : { TEXT("BendMax"), TEXT("Flatten"), TEXT("ReboundTime"), TEXT("Overshoot"), TEXT("BendSteps"), TEXT("BendHeight") })
	{
		TestTrue(FString::Printf(TEXT("and %s, a material's to set"), Name), Bend.Contains(FName(Name)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsCompileTest, "DreamCity.Trails.Rhi.TheMaterialsThatReadItCompile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsCompileTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	if (FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		AddInfo(TEXT("needs a real RHI to compile shaders (-RenderOffScreen): not compiled under -nullrhi"));
		return true;
	}
	// A plant of nothing but the trodden bend on its World Position Offset, as a Weathered copy's.
	UMaterial* Plant = NewObject<UMaterial>(GetTransientPackage());
	UMaterialFunction* BendFunction = LoadObject<UMaterialFunction>(nullptr, BendFunctionPath);
	if (!TestNotNull(TEXT("the trodden bend"), BendFunction))
	{
		return false;
	}
	UMaterialExpressionMaterialFunctionCall* Call = CastChecked<UMaterialExpressionMaterialFunctionCall>(
		UMaterialEditingLibrary::CreateMaterialExpression(Plant, UMaterialExpressionMaterialFunctionCall::StaticClass()));
	Call->SetMaterialFunction(BendFunction);
	UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("WorldPositionOffset"), MP_WorldPositionOffset);
	Plant->bUsedWithInstancedStaticMeshes = true;
	Plant->PostEditChange();
	const TPair<const TCHAR*, UMaterialInterface*> Materials[] = {
		{ TEXT("M_Surface, its leaves pushed aside"), LoadObject<UMaterialInterface>(nullptr, TEXT("/DreamCity/Materials/M_Surface.M_Surface")) },
		{ TEXT("MI_Park, a lawn pressed and its leaves pushed aside"), LoadObject<UMaterialInterface>(nullptr, TEXT("/DreamCity/Materials/Streets/MI_Park.MI_Park")) },
		{ TEXT("a plant bent over"), Plant },
	};
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	for (const TPair<const TCHAR*, UMaterialInterface*>& Each : Materials)
	{
		const FMaterialResource* Resource = Each.Value ? Each.Value->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr;
		if (!TestNotNull(FString::Printf(TEXT("%s, made"), Each.Key), Resource))
		{
			continue;
		}
		for (const FString& Error : Resource->GetCompileErrors())
		{
			AddError(FString::Printf(TEXT("%s: %s"), Each.Key, *Error));
		}
		TestTrue(FString::Printf(TEXT("%s compiles"), Each.Key), Resource->GetCompileErrors().IsEmpty());
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
