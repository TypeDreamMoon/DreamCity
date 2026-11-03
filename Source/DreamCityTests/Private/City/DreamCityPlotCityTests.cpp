// Copyright DreamMoon. All Rights Reserved.

// A city that reads the plots of its level: each plot is a landmark, named after the plot's own identity. Its lot is its
// footprint, roads and lots keep off it and its setback, nothing is grown on it unless the plot names a grammar, moving or
// reshaping it keeps its lot, and a plot on a road drawn by hand or outside the city is said so.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityConnections.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDoorComponent.h"
#include "DreamCityLevelPlots.h"
#include "DreamCityPlotActor.h"
#include "DreamCityProject.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityPlotCityTests
{
	using namespace DreamCityTests;

	/** A plot in World, a box Half this far either way from Where, with Setback of open ground. */
	ADreamCityPlotActor* Place(UWorld& World, const FVector2D& Where, const FVector2D& Half, const double Setback = 0.0, const TCHAR* Label = nullptr)
	{
		ADreamCityPlotActor* Plot = World.SpawnActor<ADreamCityPlotActor>(FVector(Where.X, Where.Y, 0), FRotator::ZeroRotator);
		Plot->Extent = Half;
		Plot->Setback = Setback;
		if (Label)
		{
			Plot->SetActorLabel(Label);
		}
		return Plot;
	}

	/** Small.dct compiled with the plots of World, and built. */
	FDreamCityBuiltCity BuildSmall(FAutomationTestBase& Test, UWorld& World, FDreamCityCompiledCity& OutCity, const FFileTable& Files)
	{
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		FDreamCityLevelPlots(World).AddTo(OutCity);
		Test.TestFalse(TEXT("the town compiles with its plots"), OutCity.HasErrors());
		return DreamCity::Project::BuildCity(OutCity);
	}

	double DistanceToBox(const FBox2D& Box, const FVector2D& Point)
	{
		const double DX = FMath::Max3(Box.Min.X - Point.X, 0.0, Point.X - Box.Max.X);
		const double DY = FMath::Max3(Box.Min.Y - Point.Y, 0.0, Point.Y - Box.Max.Y);
		return FMath::Sqrt(DX * DX + DY * DY);
	}

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	bool Says(const FDreamCityBuiltCity& Built, const TCHAR* Code, const FDreamCityId& About)
	{
		return Built.Diagnostics.ContainsByPredicate([Code, &About](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Ids.Contains(About); });
	}

	const FDreamCityLot* FindLot(const FDreamCityBuiltCity& Built, const FDreamCityId& Id)
	{
		const int32 Found = Built.Layout.FindLot(Id);
		return Found != INDEX_NONE ? &Built.Layout.Lots[Found] : nullptr;
	}

	FDreamCityId LotOf(const FDreamCityBuiltCity& Built, const ADreamCityPlotActor& Plot)
	{
		return DreamCity::LandmarkId(Built.Layout.City, Plot.GetLandmarkName());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotLotTest, "DreamCity.City.Plots.APlotIsALotOfItsFootprintWithNothingGrownOnItAndGroundKeptRoundIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotLotTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FFileTable Files = SmallFiles();

	// A building 30 m by 20 m for the story, in the town's south, with 4 m of open ground round it.
	constexpr double Setback = 400.0;
	const FBox2D Footprint(FVector2D(3500, 2000), FVector2D(6500, 4000));
	ADreamCityPlotActor* Plot = Place(*World, Footprint.GetCenter(), Footprint.GetExtent(), Setback, TEXT("Apartment"));
	Plot->Story = TEXT("home");

	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity With = BuildSmall(*this, *World, City, Files);
	const FDreamCityCompiledCity Plain = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	const FDreamCityBuiltCity Without = DreamCity::Project::BuildCity(Plain);
	TestFalse(TEXT("nothing to say about where it stands"), With.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code.StartsWith(TEXT("DCT53")); }));

	const FDreamCityId Id = LotOf(With, *Plot);
	const FDreamCityLot* Lot = FindLot(With, Id);
	if (!TestNotNull(TEXT("the plot is a lot"), Lot))
	{
		return false;
	}
	TestEqual(TEXT("its footprint is 30 m by 20 m"), Lot->Values.FindRef(DreamCity::LotValues::Area), 6.0e6, 1.0);
	TestEqual(TEXT("marked a landmark"), Lot->Values.FindRef(DreamCity::LotValues::Landmark), 1.0);
	TestTrue(TEXT("with no district, in the block it stands in"), !Lot->District.IsValid() && With.Layout.FindBlock(Lot->Face) != INDEX_NONE);
	TestTrue(TEXT("on the ground it was put on"), FMath::IsNearlyEqual(Lot->BaseZ, 0.0));
	bool bCorners = Lot->Polygon.Num() == 4;
	for (const FVector2D& Corner : { Footprint.Min, FVector2D(Footprint.Max.X, Footprint.Min.Y), Footprint.Max, FVector2D(Footprint.Min.X, Footprint.Max.Y) })
	{
		bCorners &= Lot->Polygon.ContainsByPredicate([&Corner](const FVector2D& Point) { return Point.Equals(Corner, 0.5); });
	}
	TestTrue(TEXT("at its four corners"), bCorners);

	// Nothing is grown on it: the plot names no grammar, so the lot is left for a building made by hand.
	const int32 Index = With.Layout.FindLot(Id);
	TestTrue(TEXT("no grammar, so nothing grown on it"), Lot->Grammar.IsNone() && With.Buildings[Index].Instances.IsEmpty() && With.Buildings[Index].Polygons.IsEmpty());

	// No other lot on its ground or its setback.
	const FBox2D Kept = Footprint.ExpandBy(Setback - 1.0);
	int32 Overlaps = 0;
	for (const FDreamCityLot& Other : With.Layout.Lots)
	{
		if (Other.Id == Id)
		{
			continue;
		}
		for (double X = Kept.Min.X; X <= Kept.Max.X; X += 50.0)
		{
			for (double Y = Kept.Min.Y; Y <= Kept.Max.Y; Y += 50.0)
			{
				Overlaps += InRing(Other.Polygon, FVector2D(X, Y)) ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("no lot on the plot's ground or its setback"), Overlaps, 0);

	// No road surface nearer than the setback.
	int32 Near = 0;
	for (const FDreamCitySubEdge& SubEdge : With.Layout.Network.SubEdges)
	{
		if (SubEdge.Layer != 0 || SubEdge.Width <= 0)
		{
			continue;
		}
		const double Keep = Setback + SubEdge.Width * 0.5 + SubEdge.Sidewalk - 1.0;
		for (int32 Point = 1; Point < SubEdge.Points.Num(); ++Point)
		{
			const FVector2D A(SubEdge.Points[Point - 1]);
			const FVector2D B(SubEdge.Points[Point]);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 50.0));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				Near += DistanceToBox(Footprint, FMath::Lerp(A, B, double(Step) / Steps)) < Keep ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("no road on its ground or its setback"), Near, 0);

	// The ground it keeps is open public ground, the lots round it facing it.
	TestTrue(TEXT("the ground round it is a plaza"), !With.Layout.Plazas.IsEmpty() && With.Layout.Plazas.Num() > Without.Layout.Plazas.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotDoorsTest, "DreamCity.City.Plots.ADoorMarkedOnABuildingMadeByHandIsItsWayOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotDoorsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FFileTable Files = SmallFiles();

	// A building made by hand 30 m by 16 m on the main road's south side, its street line 2 m beyond its front; a door in the
	// middle of its front and a garage toward its west end, clear of the junction there, both facing the road, marked on
	// what is attached to the plot. The ground left between its front and the street line is too thin for a lot, and open.
	ADreamCityPlotActor* Plot = Place(*World, FVector2D(10000, 5800), FVector2D(1500, 800), 0.0, TEXT("Shop"));
	AActor* Building = World->SpawnActor<AActor>(FVector(10000, 5800, 0), FRotator::ZeroRotator);
	USceneComponent* Root = NewObject<USceneComponent>(Building, TEXT("Root"));
	Building->SetRootComponent(Root);
	Root->RegisterComponent();
	Building->AttachToActor(Plot, FAttachmentTransformRules::KeepWorldTransform);
	const auto Mark = [Building, Root](const TCHAR* Name, const FVector& Where, const bool bGarage)
	{
		UDreamCityDoorComponent* Door = NewObject<UDreamCityDoorComponent>(Building, Name);
		Door->bGarage = bGarage;
		Door->SetupAttachment(Root);
		Door->RegisterComponent();
		Door->SetWorldLocationAndRotation(Where, FRotator(0, 90, 0));
	};
	Mark(TEXT("Front"), FVector(10000, 6600, 0), false);
	Mark(TEXT("Garage"), FVector(9600, 6600, 0), true);

	// The lots round it are cut by its identity; under each of a few, both are met, across open ground.
	FDreamCityId Lot;
	for (int32 Identity = 0; Identity < 6; ++Identity)
	{
		Plot->PlotId = FGuid(0x5eed, 0, 0, Identity);
		FDreamCityCompiledCity City;
		const FDreamCityBuiltCity Built = BuildSmall(*this, *World, City, Files);
		const FDreamCityLandmark* Landmark = City.Definition.Landmarks.FindByPredicate([Plot](const FDreamCityLandmark& Each) { return Each.Name == Plot->GetLandmarkName(); });
		TestTrue(TEXT("the plot's landmark has both ways out, the attached building's"), Landmark && Landmark->Doors.Num() == 2);
		Lot = LotOf(Built, *Plot);
		int32 Foot = 0;
		int32 Vehicle = 0;
		for (const FDreamCityConnection& Connection : Built.Layout.Connections)
		{
			if (Connection.Lot != Lot)
			{
				continue;
			}
			if (!Connection.bConnected)
			{
				AddError(FString::Printf(TEXT("plot %d: a way out at %s not met: %s"), Identity, *Connection.From.ToString(), *Connection.Reason));
				continue;
			}
			++(Connection.Kind == EDreamCityConnectionKind::Foot ? Foot : Vehicle);
			TestTrue(FString::Printf(TEXT("plot %d: met to the main road's street line (%s)"), Identity, *Connection.StreetLine.ToString()), FMath::IsNearlyEqual(Connection.StreetLine.Y, 6800.0, 5.0));
		}
		TestEqual(FString::Printf(TEXT("plot %d: the door is a path to the street"), Identity), Foot, 1);
		TestEqual(FString::Printf(TEXT("plot %d: the garage a driveway"), Identity), Vehicle, 1);
		TestFalse(FString::Printf(TEXT("plot %d: no lot between its front and the street"), Identity), Built.Layout.Lots.ContainsByPredicate([&Lot](const FDreamCityLot& Each)
		{
			return Each.Id != Lot && (InRing(Each.Polygon, FVector2D(10000, 6700)) || InRing(Each.Polygon, FVector2D(9600, 6700)));
		}));
	}

	// None without the marks.
	World->DestroyActor(Building);
	FDreamCityCompiledCity Bare;
	const FDreamCityBuiltCity Plain = BuildSmall(*this, *World, Bare, Files);
	TestFalse(TEXT("no way out the city guesses"), Plain.Layout.Connections.ContainsByPredicate([&Lot](const FDreamCityConnection& Each) { return Each.Lot == Lot; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotStandInTest, "DreamCity.City.Plots.APlotGrowsItsStandInGrammarToItsHeight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotStandInTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FFileTable Files = SmallFiles();
	ADreamCityPlotActor* Plot = Place(*World, FVector2D(5000, 3000), FVector2D(1500, 1000), 400.0, TEXT("Apartment"));

	// A grammar the city imports, to a height, grows a stand-in building on the lot.
	Plot->Grammar = TEXT("Box");
	Plot->Height = 2400.0;
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built = BuildSmall(*this, *World, City, Files);
	const FDreamCityId Id = LotOf(Built, *Plot);
	const int32 Index = Built.Layout.FindLot(Id);
	if (!TestTrue(TEXT("the plot's lot"), Index != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Lot = Built.Layout.Lots[Index];
	TestEqual(TEXT("its grammar"), Lot.Grammar, FName(TEXT("Box")));
	TestEqual(TEXT("its height"), Lot.Values.FindRef(DreamCity::LotValues::Height), 2400.0);
	TestEqual(TEXT("marked a landmark still"), Lot.Values.FindRef(DreamCity::LotValues::Landmark), 1.0);
	TestFalse(TEXT("a stand-in is grown on it"), Built.Buildings[Index].Instances.IsEmpty());
	double Top = 0;
	for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
	{
		for (const FVector& Point : Polygon.Points)
		{
			Top = FMath::Max(Top, Point.Z - Lot.BaseZ);
		}
	}
	TestTrue(FString::Printf(TEXT("up to the plot's height (%.0f cm)"), Top), FMath::IsNearlyEqual(Top, 2400.0, 1.0));
	TestFalse(TEXT("nothing wrong with it"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::GrammarNotFound; }));

	// A grammar the city does not hold is said, and the lot is left empty.
	Plot->Grammar = TEXT("Pagoda");
	Built = BuildSmall(*this, *World, City, Files);
	const FDreamCityDiagnostic* Said = City.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::GrammarNotFound; });
	TestTrue(TEXT("a grammar no import holds is said, by the plot's path"), Said && Said->Severity == EDreamCityDiagnosticSeverity::Warning && Said->Message.Contains(TEXT("Pagoda")) && Said->Message.Contains(TEXT("Apartment")));
	const int32 Empty = Built.Layout.FindLot(LotOf(Built, *Plot));
	TestTrue(TEXT("and its lot is left empty"), Empty != INDEX_NONE && Built.Buildings[Empty].Instances.IsEmpty());

	// No grammar, no stand-in, whatever the height says.
	Plot->Grammar = NAME_None;
	Built = BuildSmall(*this, *World, City, Files);
	const int32 None = Built.Layout.FindLot(LotOf(Built, *Plot));
	TestTrue(TEXT("a plot that names none grows none"), None != INDEX_NONE && Built.Layout.Lots[None].Grammar.IsNone() && Built.Buildings[None].Instances.IsEmpty() && !Built.Layout.Lots[None].Values.Contains(DreamCity::LotValues::Height));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotMovesTest, "DreamCity.City.Plots.MovingAPlotMovesItsLotAndKeepsItsIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotMovesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FFileTable Files = SmallFiles();
	ADreamCityPlotActor* Plot = Place(*World, FVector2D(5000, 3000), FVector2D(1500, 1000), 400.0, TEXT("Apartment"));

	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Before = BuildSmall(*this, *World, City, Files);
	const FDreamCityId Id = LotOf(Before, *Plot);
	const FDreamCityLot* First = FindLot(Before, Id);
	if (!TestNotNull(TEXT("the plot's lot"), First))
	{
		return false;
	}
	const FVector2D Was = First->Polygon[0];

	// Moved 80 m east, renamed and made a little wider: the same lot, standing where the plot does.
	Plot->SetActorLocation(FVector(13000, 3000, 0));
	Plot->SetActorLabel(TEXT("Flat Above The Bakery"));
	Plot->Extent = FVector2D(1800, 1000);
	const FDreamCityBuiltCity After = BuildSmall(*this, *World, City, Files);
	TestEqual(TEXT("the plot is the same lot wherever it stands"), LotOf(After, *Plot), Id);
	const FDreamCityLot* Moved = FindLot(After, Id);
	if (!TestNotNull(TEXT("and has it"), Moved))
	{
		return false;
	}
	FBox2D Bounds(ForceInit);
	for (const FVector2D& Point : Moved->Polygon)
	{
		Bounds += Point;
	}
	TestTrue(TEXT("now at its new footprint"), Bounds.Min.Equals(FVector2D(11200, 2000), 0.5) && Bounds.Max.Equals(FVector2D(14800, 4000), 0.5));
	TestFalse(TEXT("away from where it was"), Moved->Polygon[0].Equals(Was, 1.0));
	TestEqual(TEXT("its area is the new one's"), Moved->Values.FindRef(DreamCity::LotValues::Area), 7.2e6, 1.0);

	// Two plots at once: the order the level holds them in changes nothing.
	ADreamCityPlotActor* Other = Place(*World, FVector2D(15000, 11000), FVector2D(800, 800), 200.0, TEXT("Kiosk"));
	const FDreamCityBuiltCity Both = BuildSmall(*this, *World, City, Files);
	TestTrue(TEXT("each has its lot"), FindLot(Both, LotOf(Both, *Plot)) && FindLot(Both, LotOf(Both, *Other)) && LotOf(Both, *Plot) != LotOf(Both, *Other));

	UWorld* Reverse = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { Reverse->DestroyWorld(false); };
	ADreamCityPlotActor* ReverseOther = Place(*Reverse, FVector2D(15000, 11000), FVector2D(800, 800), 200.0, TEXT("Kiosk"));
	ReverseOther->PlotId = Other->PlotId;
	ADreamCityPlotActor* ReversePlot = Place(*Reverse, FVector2D(13000, 3000), FVector2D(1800, 1000), 400.0, TEXT("Flat Above The Bakery"));
	ReversePlot->PlotId = Plot->PlotId;
	FDreamCityCompiledCity ReverseCity;
	const FDreamCityBuiltCity Reversed = BuildSmall(*this, *Reverse, ReverseCity, Files);
	bool bSame = Reversed.Layout.Lots.Num() == Both.Layout.Lots.Num();
	for (int32 Index = 0; bSame && Index < Both.Layout.Lots.Num(); ++Index)
	{
		bSame = Both.Layout.Lots[Index].Id == Reversed.Layout.Lots[Index].Id && Both.Layout.Lots[Index].Polygon == Reversed.Layout.Lots[Index].Polygon;
	}
	TestTrue(TEXT("the same city whichever plot was placed first"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotPlacedTest, "DreamCity.City.Plots.APlotOnARoadDrawnByHandOrOutsideTheCityIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotPlacedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const FFileTable Files = SmallFiles();
	ADreamCityPlotActor* OnRoad = Place(*World, FVector2D(5000, 7500), FVector2D(1000, 1000), 0.0, TEXT("Bridge House"));
	ADreamCityPlotActor* Outside = Place(*World, FVector2D(-30000, 2000), FVector2D(1000, 1000), 0.0, TEXT("Island"));
	ADreamCityPlotActor* Fine = Place(*World, FVector2D(14000, 2500), FVector2D(800, 800), 0.0, TEXT("Cottage"));
	ADreamCityPlotActor* Overlapping = Place(*World, FVector2D(14500, 2500), FVector2D(800, 800), 0.0, TEXT("Annex"));

	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = BuildSmall(*this, *World, City, Files);
	TestTrue(TEXT("a plot on the main road says so"), Says(Built, TEXT("DCT5301"), LotOf(Built, *OnRoad)));
	TestTrue(TEXT("a plot outside the city says so"), Says(Built, TEXT("DCT5303"), LotOf(Built, *Outside)));
	TestFalse(TEXT("a plot where nothing is in its way does not"), Says(Built, TEXT("DCT5301"), LotOf(Built, *Fine)) || Says(Built, TEXT("DCT5303"), LotOf(Built, *Fine)));
	TestTrue(TEXT("two plots on one another say so"), Says(Built, TEXT("DCT5302"), LotOf(Built, *Overlapping)) || Says(Built, TEXT("DCT5302"), LotOf(Built, *Fine)));
	TestTrue(TEXT("each still has its lot"), FindLot(Built, LotOf(Built, *OnRoad)) && FindLot(Built, LotOf(Built, *Outside)) && FindLot(Built, LotOf(Built, *Fine)));

	// A message names the plot by its path in the level, not by an identity made to be unique.
	const FDreamCityDiagnostic* Message = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5301"); });
	TestTrue(TEXT("by its label"), Message && Message->Message.Contains(TEXT("plot Bridge House")));
	TestFalse(TEXT("and not by its identity"), Message && Message->Message.Contains(TEXT("Plot-")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotCompileTest, "DreamCity.City.Plots.ACompileOfALevelReadsThePlotsForItsCity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotCompileTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotCityTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityPlotActor* Plot = Place(*World, FVector2D(5000, 3000), FVector2D(1500, 1000), 400.0, TEXT("Apartment"));
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	ADreamCityActor* Elsewhere = World->SpawnActor<ADreamCityActor>();
	Plot->City = Town;

	// A city on disk with no grammars, as the commandlet reads one.
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/Plots") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	const FString File = Directory / TEXT("Town.dct");
	const FString Text = TEXT(R"DCT(city Town(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill = grid(Cell = (60m, 40m), Class = Road);
        Lots = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height = 9m .. 15m;
    }
}
)DCT");
	if (!TestTrue(TEXT("wrote the city"), FFileHelper::SaveStringToFile(Text, *File)))
	{
		return false;
	}

	const auto Compile = [&](const ADreamCityActor* For)
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		TestTrue(TEXT("the city compiles from the level"), DreamCity::Project::CompileAndBuild(File, World, nullptr, City, Built, false, nullptr, For));
		return Built;
	};
	const FDreamCityBuiltCity ForTown = Compile(Town);
	const FDreamCityBuiltCity ForElsewhere = Compile(Elsewhere);
	const FDreamCityBuiltCity ForAny = Compile(nullptr);
	TestNotNull(TEXT("the city the plot names has its lot"), FindLot(ForTown, LotOf(ForTown, *Plot)));
	TestNull(TEXT("another city of the level has not"), FindLot(ForElsewhere, LotOf(ForElsewhere, *Plot)));
	TestNotNull(TEXT("a compile that is not about one city reads every plot"), FindLot(ForAny, LotOf(ForAny, *Plot)));

	const FDreamCityLot* Lot = FindLot(ForTown, LotOf(ForTown, *Plot));
	TestTrue(TEXT("of the plot's footprint"), Lot && FMath::IsNearlyEqual(Lot->Values.FindRef(DreamCity::LotValues::Area), 6.0e6, 1.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
