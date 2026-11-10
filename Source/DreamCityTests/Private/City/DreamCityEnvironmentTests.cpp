// Copyright DreamMoon. All Rights Reserved.

// A baked city's environment: built on its streets and lots, the ground under a raised road the land's, distances that
// grow away from what it built and out from its edge, and a texture of it for a material. Over a tunnel the ground is
// what runs over it, and a landscape is opened in the cuttings, to their walls.

#include "Data/PCGBasePointData.h"
#include "DreamCityData.h"
#include "DreamCityEnvironmentPCG.h"
#include "DreamCityProject.h"
#include "Engine/Texture2D.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Metadata/PCGMetadata.h"
#include "PCGContext.h"
#include "PCGPin.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityEnvironmentTests
{
	using namespace DreamCityTests;

	// A town 400 m by 300 m on flat ground: an avenue along its middle, a freeway 12 m up along it 80 m north, streets of a grid.
	const TCHAR* const EnvironmentCity = TEXT(R"DCT(city Env(Seed = 7)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Avenue  = line((-200m, 0m), (200m, 0m), Class = Street);
        Highway = line((-200m, 80m, 12m), (200m, 80m, 12m), Class = Free, Level = 1);
        class Street { Width = 10m; Sidewalk = 2m; }
        class Free   { Width = 14m; Sidewalk = 0m; Lanes = (2, 2); Access = Controlled; Piers = 30m; }
    }

    district Town {
        Fill = grid(Cell = (60m, 40m), Class = Street);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

namespace DreamCityEnvironmentTests
{
	// A street along X, and a road on level -1 along Y that comes down from the ground to 8 m below it, passes under the
	// street in a tunnel, and comes back up: in a cutting either side of the tunnel.
	const TCHAR* const DipCity = TEXT(R"DCT(city Dip(Seed = 17)
{
    Boundary = rect(Size = (700m, 700m));

    network {
        Main  = line((-340m, 0m), (340m, 0m), Class = Street);
        Under = line((0m, -300m, 0m), (0m, -200m, 0m), (0m, -100m, -8m), (0m, 100m, -8m), (0m, 200m, 0m), (0m, 300m, 0m), Class = Sunk, Level = -1);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Sunk   { Width = 8m; Sidewalk = 0m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 30m);
    }
}
)DCT");
}

using namespace DreamCityEnvironmentTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvironmentCutTest, "DreamCity.City.Environment.OverATunnelTheGroundIsWhatRunsOverItAndACuttingIsOpened",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvironmentCutTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Dip.dct"), DipCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Dip.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return true;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("two cuttings kept, one either side of the tunnel"), Data->Cuts.Num(), 2);

	// A city whose land the level gives draws none of its own, so its ground is its streets'. Where the street runs over the
	// tunnel, that is the street's, not the tunnel's floor 8 m down.
	Data->Surfaces.RemoveAll([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
	Data->Environment = DreamCity::MakeEnvironment(*Data);
	const FDreamCityEnvironmentSample Over = Data->SampleEnvironment(FVector(0.0, 0.0, 0.0));
	TestTrue(FString::Printf(TEXT("over the tunnel, the street's ground (%.0f cm)"), Over.GroundHeight), Over.bGround && FMath::Abs(Over.GroundHeight) < 50.0f);

	// Written into a landscape 5 m up: in the cutting, halfway down to the tunnel, 20 cm under its floor 4 m down; 20 m beside
	// it, outside its walls, as the landscape is written there anyway; over the tunnel, under the street.
	const FDreamCityGroundReach Reach = DreamCity::ReachOfGround(Data->Environment);
	FDreamCityLandscapeWrite Write;
	const auto Written = [&Data, &Reach, &Write](const FVector2D& Point)
	{
		return DreamCity::CutLandscapeAt(Data->Cuts, Point, DreamCity::LandscapeHeightAt(Data->Environment, Reach, Point, 500.0, Write), Write);
	};
	const double InCut = Written(FVector2D(0.0, -15000.0));
	TestTrue(FString::Printf(TEXT("in the cutting, under its floor (%.0f cm)"), InCut), FMath::IsNearlyEqual(InCut, -420.0, 30.0));
	const FVector2D Beside(2000.0, -15000.0);
	TestEqual(TEXT("beside it, as it would be without it"), Written(Beside), DreamCity::LandscapeHeightAt(Data->Environment, Reach, Beside, 500.0, Write), 1e-6);
	const double OverTunnel = Written(FVector2D(0.0, 0.0));
	TestTrue(FString::Printf(TEXT("over the tunnel, under the street (%.0f cm)"), OverTunnel), FMath::IsNearlyEqual(OverTunnel, -20.0, 30.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvironmentTest, "DreamCity.City.Environment.ACitySaysWhereItBuiltHowFarAndItsGround",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvironmentTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Env.dct"), EnvironmentCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Env.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	if (!TestTrue(TEXT("the bake gives it an environment"), Data->Environment.IsSet()))
	{
		return true;
	}

	const FDreamCityEnvironmentSample Avenue = Data->SampleEnvironment(FVector(1000.0, 0.0, 0.0));
	TestTrue(FString::Printf(TEXT("the avenue is built on (%.2f)"), Avenue.Occupancy), Avenue.Occupancy > 0.9f);
	TestEqual(TEXT("and nothing is nearer what is built"), Avenue.DistanceToBuilt, 0.0f, 1.0f);
	TestTrue(FString::Printf(TEXT("deep inside the city, 150 m from its edge (%.0f cm)"), Avenue.DistanceToEdge), Avenue.DistanceToEdge < -12000.0f && Avenue.DistanceToEdge > -18000.0f);
	TestTrue(FString::Printf(TEXT("its ground the avenue's, on the ground (%.0f cm)"), Avenue.GroundHeight), Avenue.bGround && FMath::Abs(Avenue.GroundHeight) < 50.0f);

	const FDreamCityEnvironmentSample Under = Data->SampleEnvironment(FVector(1000.0, 8000.0, 0.0));
	TestTrue(TEXT("what is under the freeway is built on"), Under.Occupancy > 0.5f);
	TestTrue(FString::Printf(TEXT("the ground there is the land's, not the deck's 12 m up (%.0f cm)"), Under.GroundHeight), Under.bGround && Under.GroundHeight < 100.0f);

	const FDreamCityEnvironmentSample Far = Data->SampleEnvironment(FVector(0.0, 40000.0, 0.0));
	TestEqual(TEXT("250 m beyond its edge nothing is built"), Far.Occupancy, 0.0f);
	TestFalse(TEXT("nor is there ground of the city's"), Far.bGround);
	TestTrue(FString::Printf(TEXT("its edge 250 m off (%.0f cm)"), Far.DistanceToEdge), FMath::IsNearlyEqual(Far.DistanceToEdge, 25000.0f, 1500.0f));
	TestTrue(FString::Printf(TEXT("and what it built about as far (%.0f cm)"), Far.DistanceToBuilt), Far.DistanceToBuilt > 22000.0f && Far.DistanceToBuilt < 27000.0f);
	TestTrue(TEXT("further out, further off"), Data->SampleEnvironment(FVector(0.0, 60000.0, 0.0)).DistanceToEdge > Far.DistanceToEdge + 15000.0f);

	UTexture2D* Texture = Data->MakeEnvironmentTexture(10000.0f);
	if (TestNotNull(TEXT("a texture of it"), Texture))
	{
		TestTrue(TEXT("a texel a cell"), Texture->GetSizeX() == Data->Environment.Columns && Texture->GetSizeY() == Data->Environment.Rows);
	}
	// Written into a landscape 5 m up: under the city's ground 20 cm below it, its own far off, between at the city's edge.
	const FDreamCityGroundReach Reach = DreamCity::ReachOfGround(Data->Environment);
	FDreamCityLandscapeWrite Write;
	const double OnAvenue = DreamCity::LandscapeHeightAt(Data->Environment, Reach, FVector2D(1000.0, 0.0), 500.0, Write);
	TestTrue(FString::Printf(TEXT("under the avenue, just under it (%.0f cm)"), OnAvenue), FMath::IsNearlyEqual(OnAvenue, -20.0, 5.0));
	TestEqual(TEXT("far off, as it was"), DreamCity::LandscapeHeightAt(Data->Environment, Reach, FVector2D(0.0, 40000.0), 500.0, Write), 500.0, 1.0);
	const double AtEdge = DreamCity::LandscapeHeightAt(Data->Environment, Reach, FVector2D(0.0, 16500.0), 500.0, Write);
	TestTrue(FString::Printf(TEXT("15 m beyond the city's ground, on its way back (%.0f cm)"), AtEdge), AtEdge > 0.0 && AtEdge < 480.0);

	FVector2D Min;
	FVector2D Size;
	Data->GetEnvironmentArea(Min, Size);
	TestTrue(TEXT("over the city and round it"), Min.X < -20000.0 && Min.Y < -15000.0 && Min.X + Size.X > 20000.0 && Min.Y + Size.Y > 15000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvironmentPCGTest, "DreamCity.City.Environment.WhatGrowsRoundACityKeepsOffWhatItBuiltAndThinsOutTowardsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvironmentPCGTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Env.dct"), EnvironmentCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Env.dct"), SmallSources(Files));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	// Three points: on the avenue, 20 m beyond the city's edge, 250 m beyond it.
	const TStrongObjectPtr<UPCGBasePointData> Points(FPCGContext::NewPointData_AnyThread(nullptr));
	Points->SetNumPoints(3);
	Points->AllocateProperties(EPCGPointNativeProperties::Transform | EPCGPointNativeProperties::Density);
	{
		TPCGValueRange<FTransform> Transforms = Points->GetTransformValueRange();
		TPCGValueRange<float> Densities = Points->GetDensityValueRange();
		Transforms[0] = FTransform(FVector(1000.0, 0.0, 0.0));
		Transforms[1] = FTransform(FVector(0.0, 17000.0, 0.0));
		Transforms[2] = FTransform(FVector(0.0, 40000.0, 0.0));
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Densities[Index] = 1.0f;
		}
	}
	const TStrongObjectPtr<UDreamCityEnvironmentSettings> Settings(NewObject<UDreamCityEnvironmentSettings>(GetTransientPackage(), NAME_None, RF_Transient));
	Settings->City = Data.Get();
	Settings->bSynchronousLoad = true;
	Settings->ThinOut = 5000.0f;
	FPCGDataCollection Inputs;
	AddInput(Inputs, PCGPinConstants::DefaultInputLabel, Points.Get());
	const FPCGElementRun Run = RunPCGElement(Settings.Get(), Inputs);
	const TArray<const UPCGBasePointData*> Out = Run.PointsOn(PCGPinConstants::DefaultOutputLabel);
	if (!TestTrue(TEXT("it runs"), Run.bCompleted) || !TestEqual(TEXT("one points data out"), Out.Num(), 1))
	{
		return true;
	}
	const UPCGBasePointData* Kept = Out[0];
	if (!TestEqual(TEXT("the point on the avenue goes"), Kept->GetNumPoints(), 2))
	{
		return true;
	}
	const FConstPCGPointValueRanges Read(Kept);
	TestTrue(FString::Printf(TEXT("20 m off the city, thinned out (%.2f)"), Read.DensityRange[0]), Read.DensityRange[0] > 0.0f && Read.DensityRange[0] < 0.9f);
	TestEqual(TEXT("250 m off, as dense as it was"), Read.DensityRange[1], 1.0f, 1e-3f);
	const FPCGMetadataAttribute<float>* Distance = Kept->ConstMetadata()->GetConstTypedAttribute<float>(UDreamCityEnvironmentSettings::DistanceAttribute);
	const FPCGMetadataAttribute<float>* Edge = Kept->ConstMetadata()->GetConstTypedAttribute<float>(UDreamCityEnvironmentSettings::EdgeDistanceAttribute);
	if (TestNotNull(TEXT("each told how far it is from what is built"), Distance) && TestNotNull(TEXT("and from the edge"), Edge))
	{
		TestTrue(TEXT("the far one further"), Distance->GetValueFromItemKey(Read.MetadataEntryRange[1]) > Distance->GetValueFromItemKey(Read.MetadataEntryRange[0]) + 20000.0f);
		TestTrue(TEXT("and outside"), Edge->GetValueFromItemKey(Read.MetadataEntryRange[1]) > 20000.0f);
	}
	return true;
}
#endif
