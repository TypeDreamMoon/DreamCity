// Copyright DreamMoon. All Rights Reserved.

// A city written into a landscape: into an edit layer of its own, the landscape under the city's ground brought just under
// it, its own height far off, opened in a cutting to its walls, and written again the same.

#include "DreamCityData.h"
#include "DreamCityLandscapeWrite.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLandscapeWriteTests
{
	/** A city's environment by hand: 4 m cells over 400 m square round the origin, the city's ground flat at 0 over the middle
	 *  200 m square, built over the middle 100 m. */
	FDreamCityEnvironment Square()
	{
		FDreamCityEnvironment Environment;
		Environment.Cell = 400.0;
		Environment.Columns = 100;
		Environment.Rows = 100;
		Environment.Origin = FVector2D(-20000.0 + 200.0);
		const int32 Count = Environment.Columns * Environment.Rows;
		Environment.Occupancy.SetNumZeroed(Count);
		Environment.ToBuilt.SetNumZeroed(Count);
		Environment.ToEdge.SetNumZeroed(Count);
		Environment.Ground.SetNumZeroed(Count);
		Environment.Height.SetNumZeroed(Count);
		for (int32 Row = 0; Row < Environment.Rows; ++Row)
		{
			for (int32 Column = 0; Column < Environment.Columns; ++Column)
			{
				const FVector2D At = Environment.Origin + FVector2D(Column, Row) * Environment.Cell;
				const int32 Index = Row * Environment.Columns + Column;
				Environment.Ground[Index] = FMath::Abs(At.X) < 10000.0 && FMath::Abs(At.Y) < 10000.0 ? 1 : 0;
				Environment.Occupancy[Index] = FMath::Abs(At.X) < 5000.0 && FMath::Abs(At.Y) < 5000.0 ? 255 : 0;
			}
		}
		return Environment;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandscapeWriteTest, "DreamCity.Editor.Landscape.ACityIsWrittenIntoALandscapeInALayerOfItsOwn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandscapeWriteTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLandscapeWriteTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	// A landscape 630 m square, a vertex every 10 m, flat 5 m up.
	constexpr int32 Quads = 63;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(FVector(-32000.0, -32000.0, 500.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("a landscape"), Landscape))
	{
		return true;
	}
	Landscape->SetActorRelativeScale3D(FVector(1000.0, 1000.0, 100.0));
	TMap<FGuid, TArray<uint16>> Heights;
	Heights.Add(FGuid(), TArray<uint16>());
	Heights[FGuid()].Init(static_cast<uint16>(LandscapeDataAccess::MidValue), (Quads + 1) * (Quads + 1));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> Layers;
	Layers.Add(FGuid(), {});
	Landscape->Import(FGuid::NewGuid(), 0, 0, Quads, Quads, 1, Quads, Heights, TEXT(""), Layers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!TestNotNull(TEXT("known to its world"), Info))
	{
		return true;
	}

	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	City->Environment = Square();
	// A cutting 40 m by 60 m well off the city's ground, its floor 3 m down.
	FDreamCityOpenCut& Cut = City->Cuts.AddDefaulted_GetRef();
	Cut.Ring = { FVector(20000.0, -3000.0, -300.0), FVector(24000.0, -3000.0, -300.0), FVector(24000.0, 3000.0, -300.0), FVector(20000.0, 3000.0, -300.0) };
	Cut.Bounds = FBox2D(FVector2D(20000.0, -3000.0), FVector2D(24000.0, 3000.0));
	FDreamCityLandscapeWrite Write;
	FText Why;
	if (!TestTrue(TEXT("it is written"), DreamCityEditor::WriteCityToLandscape(*Landscape, *City, Write, Why)))
	{
		AddInfo(Why.ToString());
		return true;
	}
	const int32 Ours = Landscape->GetLayerIndex(Write.EditLayer);
	if (!TestTrue(TEXT("into an edit layer of its own"), Ours != INDEX_NONE && Landscape->GetEditLayerConst(Ours)))
	{
		return true;
	}
	// The vertex at a world point, and what the city's layer holds there.
	const auto Held = [Info, Landscape, Ours](const FVector2D& At)
	{
		const FVector Local = Landscape->GetActorTransform().InverseTransformPosition(FVector(At, 0.0));
		int32 X1 = FMath::RoundToInt32(Local.X);
		int32 Y1 = FMath::RoundToInt32(Local.Y);
		int32 X2 = X1;
		int32 Y2 = Y1;
		uint16 Value = 0;
		FLandscapeEditDataInterface Edit(Info, Landscape->GetEditLayerConst(Ours)->GetGuid());
		Edit.GetHeightData(X1, Y1, X2, Y2, &Value, 0);
		return Value;
	};
	// 5 m up brought to 20 cm under the city's ground at 0: 5.2 m down, 100 cm a step of 128 on a scale of 100.
	const int32 Expected = FMath::RoundToInt32(LandscapeDataAccess::MidValue - 520.0 / 100.0 * 128.0);
	TestTrue(FString::Printf(TEXT("under the city, its ground (%d, %d wanted)"), Held(FVector2D(0.0, 0.0)), Expected), FMath::Abs(int32(Held(FVector2D(0.0, 0.0))) - Expected) <= 2);
	TestEqual(TEXT("far off, nothing"), int32(Held(FVector2D(-30000.0, 0.0))), int32(LandscapeDataAccess::MidValue));
	const int32 Between = Held(FVector2D(11000.0, 0.0));
	TestTrue(FString::Printf(TEXT("10 m beyond its ground, on the way back (%d)"), Between), Between > Expected + 2 && Between < int32(LandscapeDataAccess::MidValue));
	// In the cutting, 5 m up brought to 20 cm under its floor 3 m down; 10 m outside it, as it was.
	const int32 InCut = FMath::RoundToInt32(LandscapeDataAccess::MidValue - 820.0 / 100.0 * 128.0);
	TestTrue(FString::Printf(TEXT("in the cutting, under its floor (%d, %d wanted)"), Held(FVector2D(22000.0, 0.0)), InCut), FMath::Abs(int32(Held(FVector2D(22000.0, 0.0))) - InCut) <= 2);
	TestEqual(TEXT("beside it, as it was"), int32(Held(FVector2D(26000.0, 0.0))), int32(LandscapeDataAccess::MidValue));

	// Written again, the same: the city's layer is not counted under itself.
	TestTrue(TEXT("written again"), DreamCityEditor::WriteCityToLandscape(*Landscape, *City, Write, Why));
	TestTrue(TEXT("the same"), FMath::Abs(int32(Held(FVector2D(0.0, 0.0))) - Expected) <= 2);
	TestEqual(TEXT("in the same layer"), Landscape->GetLayerIndex(Write.EditLayer), Ours);
	return true;
}

#endif
