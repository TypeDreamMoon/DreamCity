// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's assets and its compute pass: the map and its function are made as the materials read them, and the
// rules the shaders include are found where they include them; drawn on the GPU (a real RHI, -RenderOffScreen) the map is the
// one the CPU works out -- its times to the bit, a piece across the map's seam whole -- and a game's world draws what treads
// in it; and the materials that read it compile.

#include "DreamCityNight.h"
#include "DreamCityTrails.h"
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RenderGraphBuilder.h"
#include "RHI.h"
#include "ShaderCore.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstance.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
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
	/** A map as the trodden ground's, transient: RGBA32F, made for unordered access. */
	UTextureRenderTarget2D* Target(const int32 Size)
	{
		UTextureRenderTarget2D* Out = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		Out->RenderTargetFormat = RTF_RGBA32f;
		Out->ClearColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		Out->bAutoGenerateMips = false;
		Out->bSupportsUAV = true;
		Out->Filter = TF_Nearest;
		Out->AddressX = TA_Wrap;
		Out->AddressY = TA_Wrap;
		Out->InitAutoFormat(Size, Size);
		Out->UpdateResourceImmediate(true);
		return Out;
	}

	FDreamCityTrailStamp Foot(const FVector2D& From, const FVector2D& To, const float Weight, const float Radius = 30.0f)
	{
		FDreamCityTrailStamp Stamp;
		Stamp.From = From;
		Stamp.To = To;
		Stamp.Radius = Radius;
		Stamp.Weight = Weight;
		Stamp.Direction = (To - From).IsNearlyZero() ? FVector2D(0.0, 1.0) : (To - From).GetSafeNormal();
		return Stamp;
	}

	/** Draws Frame into Map on the GPU now, in a graph of its own, and waits for it. */
	void DrawNow(UTextureRenderTarget2D& Map, const DreamCity::Trails::FFrameToDraw& Frame, DreamCity::Trails::FRenderState& State)
	{
		FTextureRenderTargetResource* Resource = Map.GameThread_GetRenderTargetResource();
		ENQUEUE_RENDER_COMMAND(DreamCityTrailsTestFrame)([Resource, &Frame, &State](FRHICommandListImmediate& RHICmdList)
		{
			FRDGBuilder Graph(RHICmdList);
			DreamCity::Trails::RenderFrame(Graph, Resource->GetRenderTargetTexture(), Frame, State);
			Graph.Execute();
		});
		FlushRenderingCommands();
	}

	bool NullRhi()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsAssetsTest, "DreamCity.Trails.Materials.TheMapAndItsFunctionAreMade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsAssetsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	const UTextureRenderTarget2D* Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
	if (TestNotNull(TEXT("the map"), Map))
	{
		TestTrue(TEXT("a 32-bit float map, as many cells across as the trails draw, read blended"), Map->RenderTargetFormat == RTF_RGBA32f
			&& Map->SizeX == DefaultSize && Map->SizeY == DefaultSize && Map->Filter == TF_Bilinear);
		TestTrue(TEXT("made for a compute shader to draw it, and read wrapping round, as it is kept"), Map->bSupportsUAV && Map->AddressX == TA_Wrap && Map->AddressY == TA_Wrap);
	}
	const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	if (TestNotNull(TEXT("the collection"), Collection))
	{
		const FCollectionVectorParameter* Where = Collection->VectorParameters.FindByPredicate([](const FCollectionVectorParameter& Each) { return Each.ParameterName == Parameter; });
		const FCollectionScalarParameter* When = Collection->ScalarParameters.FindByPredicate([](const FCollectionScalarParameter& Each) { return Each.ParameterName == NowParameter; });
		TestTrue(TEXT("it says where the map is, off unless a game draws it, by the same identity every time"), Where && Where->Id == ParameterId(Parameter) && Where->DefaultValue.A == 0.0f);
		TestTrue(TEXT("and what time its cells' T are of"), When && When->Id == ParameterId(NowParameter));
	}
	TestNull(TEXT("the canvas's stamp material is gone"), LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityTrailsStamp.M_DreamCityTrailsStamp"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	TestNull(TEXT("and its merge material"), LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityTrailsMerge.M_DreamCityTrailsMerge"), nullptr, LOAD_NoWarn | LOAD_Quiet));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsShaderPathTest, "DreamCity.Trails.Materials.TheRulesAreFoundWhereTheShadersIncludeThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsShaderPathTest::RunTest(const FString& Parameters)
{
	// The compute shader and the materials' Custom nodes include the rules by their virtual path, which the plugin's shaders'
	// module maps at PostConfigInit, before anything is compiled -- in the editor, and in a cook, where a material is compiled
	// for the platform cooked for and its includes read from the same mapping.
	const FString Real = GetShaderSourceFilePath(DreamCity::TrailsShaders::RulesPath);
	TestTrue(FString::Printf(TEXT("the rules' virtual path is a file (%s)"), *Real), !Real.IsEmpty() && FPaths::FileExists(Real));
	FString Source;
	TestTrue(TEXT("and loads as a shader's source"), LoadShaderSourceFile(DreamCity::TrailsShaders::RulesPath, GMaxRHIShaderPlatform, &Source, nullptr)
		&& Source.Contains(TEXT("DreamCityTrailsFresh")) && Source.Contains(TEXT("DreamCityTrailsBend")));
	const FString Compute = GetShaderSourceFilePath(TEXT("/Plugin/DreamCity/Private/DreamCityTrails.usf"));
	TestTrue(TEXT("the compute shader's too"), !Compute.IsEmpty() && FPaths::FileExists(Compute));
	TestTrue(TEXT("the shaders' module loads before anything is compiled"), FModuleManager::Get().IsModuleLoaded(TEXT("DreamCityShaders")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsGpuTest, "DreamCity.Trails.Rhi.TheMapDrawnOnTheGpuIsTheOneTheCpuWorksOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsGpuTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	if (NullRhi())
	{
		AddInfo(TEXT("needs a real RHI to draw (-RenderOffScreen): not drawn under -nullrhi"));
		return true;
	}
	if (!TestTrue(TEXT("the device draws it"), DreamCity::TrailsShaders::IsSupported(GMaxRHIShaderPlatform) && RHIIsTypedUAVLoadSupported(PF_A32B32G32R32F)))
	{
		return false;
	}
	constexpr int32 Size = 64;
	constexpr float MaxAge = 2.0f;
	UTextureRenderTarget2D* Map = Target(Size);
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}

	// A walk across the map and back, the map following -- so the texels' seam crosses the window -- then standing; a second
	// walker; a piece laid right across the seam; over more than MaxAge, so some of it is older than the floor.
	FMap Cpu;
	FGrid Grid = GridAt(FVector2D::ZeroVector, Size, 800.0);
	FRenderState State;
	const float Start = 1000.0f;
	Reset(Cpu, Grid, Start, MaxAge);
	TSet<FIntPoint> Borderline;
	FVector2D Was(-300.0, -100.0);
	int32 AcrossSeam = 0;
	for (int32 Frame = 0; Frame <= 200; ++Frame)
	{
		const float Now = Start + Frame / 60.0f;
		const FVector2D Is = Frame <= 150 ? Was + FVector2D(4.0, 1.5) : Was;
		const FGrid Next = GridAt(Is * 0.5, Size, 800.0);
		TArray<FDreamCityTrailStamp> Pieces = { Foot(Was, Is, 0.5f) };
		if (Frame % 3 == 0)
		{
			Pieces.Add(Foot(FVector2D(100.0, 200.0 - Frame), FVector2D(100.0, 197.0 - Frame), 1.0f));
		}
		// The window's index whose cell is at the texels' last column: a piece from two cells before it to two after.
		const FIntPoint WindowStart = Next.WindowStart();
		for (int32 X = 2; X < Size - 3; ++X)
		{
			if (DreamCityTrailsRules::DreamCityTrailsTexel(WindowStart.X + X, Size) == Size - 1 && Frame % 5 == 0)
			{
				Pieces.Add(Foot(Next.CellCentre(FIntPoint(X - 2, 40)), Next.CellCentre(FIntPoint(X + 3, 40)), 1.0f, 8.0f));
				++AcrossSeam;
			}
		}
		// Cells a piece barely reaches, where the GPU's float sums and the CPU's may fall either side of TroddenLeast.
		for (const FDreamCityTrailStamp& Each : Pieces)
		{
			const FDreamCityTrailsStampGPU Local = LocalStamp(Next, Each);
			for (int32 Y = 0; Y < Size; ++Y)
			{
				for (int32 X = 0; X < Size; ++X)
				{
					const float On = Local.Weight * CoverageOf(DreamCityTrailsRules::DreamCityTrailsSegmentDistance(X + 0.5f, Y + 0.5f, Local.FromX, Local.FromY, Local.ToX, Local.ToY) / Local.Radius);
					if (On > 0.0f && On < TroddenLeast * 3.0f)
					{
						Borderline.Add(WindowStart + FIntPoint(X, Y));
					}
				}
			}
		}
		const int32 Sweep = Frame % DreamCity::TrailsShaders::SweepBands;
		Step(Cpu, Next, Pieces, Now, MaxAge, Sweep);
		FFrameToDraw Gpu;
		Gpu.Stamps = Pieces;
		Gpu.Grid = Next;
		Gpu.Now = Now;
		Gpu.Floor = Now - MaxAge;
		Gpu.Sweep = Sweep;
		Gpu.bReset = Frame == 0;
		DrawNow(*Map, Gpu, State);
		Grid = Next;
		Was = Is;
	}
	TArray<FLinearColor> Pixels;
	Map->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels);
	if (!TestEqual(TEXT("the map read back"), Pixels.Num(), Size * Size))
	{
		return false;
	}
	int32 Compared = 0;
	int32 Trodden = 0;
	int32 TimesOff = 0;
	float PushOff = 0.0f;
	FString Worst;
	const FIntPoint WindowStart = Grid.WindowStart();
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const FIntPoint Cell = WindowStart + FIntPoint(X, Y);
			if (Borderline.Contains(Cell))
			{
				continue;
			}
			const FDreamCityTrailCell* Want = Cpu.At(FIntPoint(X, Y));
			const FLinearColor& Got = Pixels[DreamCityTrailsRules::DreamCityTrailsTexel(Cell.Y, Size) * Size + DreamCityTrailsRules::DreamCityTrailsTexel(Cell.X, Size)];
			++Compared;
			Trodden += Want->T > Start + 200 / 60.0f - MaxAge ? 1 : 0;
			TimesOff += Got.R == Want->T ? 0 : 1;
			const float Off = FMath::Max(FMath::Abs(Got.G - Want->Push.X), FMath::Abs(Got.B - Want->Push.Y));
			if (Off > PushOff)
			{
				PushOff = Off;
				Worst = FString::Printf(TEXT("cell (%d, %d): the GPU's T %.4f push (%.4f, %.4f), the CPU's T %.4f push (%.4f, %.4f)"), Cell.X, Cell.Y, Got.R, Got.G, Got.B,
					Want->T, Want->Push.X, Want->Push.Y);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d cells compared, %d trodden on within MaxAge, %d near a piece's edge left out, %d pieces across the seam"),
		Compared, Trodden, Borderline.Num(), AcrossSeam));
	TestTrue(TEXT("the walks are on the map, and pieces lay across the seam"), Trodden > 50 && AcrossSeam > 0);
	if (!Worst.IsEmpty())
	{
		AddInfo(FString::Printf(TEXT("the push the most off: %s"), *Worst));
	}
	TestEqual(TEXT("every time is the CPU's, to the bit"), TimesOff, 0);
	TestTrue(FString::Printf(TEXT("which way and how heavily, as the CPU works it out (off by %.7f at most)"), PushOff), PushOff <= 1.0e-5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsGameTest, "DreamCity.Trails.Rhi.AGameWorldDrawsWhatTreadsInItIntoTheMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailsGameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	if (NullRhi())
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
	// The world is drawn by no view here: each frame it hands over is drawn as a view would.
	Trails->OnWorldBeginPlay(*World);
	for (int32 Frame = 0; Frame < 3; ++Frame)
	{
		Trails->Tick(1.0f / 60.0f);
		Trails->DrawPendingNow();
	}
	FlushRenderingCommands();
	UTextureRenderTarget2D* Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
	TArray<FLinearColor> Pixels;
	if (!TestNotNull(TEXT("the map"), Map) || !TestTrue(TEXT("read back"), Map->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels)))
	{
		return false;
	}
	const FGrid& Grid = Trails->GetGrid();
	const auto At = [&](const FVector2D& Where)
	{
		const int32 Cx = FMath::FloorToInt(Where.X / Grid.CellSize);
		const int32 Cy = FMath::FloorToInt(Where.Y / Grid.CellSize);
		return Pixels[DreamCityTrailsRules::DreamCityTrailsTexel(Cy, Grid.Size) * Grid.Size + DreamCityTrailsRules::DreamCityTrailsTexel(Cx, Grid.Size)];
	};
	const float Now = Trails->GetNow();
	const FLinearColor Under = At(FVector2D(100.0, 0.0));
	const FLinearColor Away = At(FVector2D(-1000.0, 500.0));
	TestTrue(TEXT("where it stands was trodden on now, heavily"), Under.R == Now && FMath::IsNearlyEqual(FVector2D(Under.G, Under.B).Size(), 1.0, 1.0e-5));
	TestTrue(TEXT("elsewhere nothing was"), Now - Away.R >= DefaultMaxAge - 0.01f && Away.G == 0.0f && Away.B == 0.0f);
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
