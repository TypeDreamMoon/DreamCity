// Copyright DreamMoon. All Rights Reserved.

// Zones drawn in the level: a Dream City Zone actor is a closed spline read flat, a city compiled in a level reads the
// zones that belong to it, and what a zone names that the city lacks is said and left out. Taking a zone away puts the
// city back as it was.

#include "Components/SplineComponent.h"
#include "DreamCityLevelZones.h"
#include "DreamCityProject.h"
#include "DreamCityZoneActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityLayoutBytes.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityLevelZoneTests
{
	using namespace DreamCityTests;

	/** The quarters town of DreamCityZoneTests, imported from the box grammar so that its grammars are found. */
	const TCHAR* const ZonedCity = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Zoned(Seed = 5)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main  = line((-210m, 0m), (210m, 0m), Class = Lane);
        Cross = line((0m, -160m), (0m, 160m), Class = Lane);
        class Lane { Width = 8m; Sidewalk = 2m; }
    }

    district Old {
        Where   = block.x > 500000m;
        Fill    = none;
        Lots    = subdivide(Frontage = 6m .. 9m, MaxDepth = 14m);
        Height  = 6m .. 8m;
        Grammar = Box;
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Lane);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Height  = 10m .. 14m;
        Grammar = Box;
    }
}
)DCT");

	const FBox2D NorthEast(FVector2D(200.0, 200.0), FVector2D(20500.0, 15500.0));

	/** A transient editor world, gone with the scope. */
	struct FScratchWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);

		~FScratchWorld()
		{
			World->DestroyWorld(false);
		}
	};

	/** Lays a zone at Path, "Folder/Label", over Box, its corners straight and at Height. */
	ADreamCityZoneActor* Lay(UWorld& World, const FString& Path, const FBox2D& Box, const double Height = 0.0)
	{
		ADreamCityZoneActor* Actor = World.SpawnActor<ADreamCityZoneActor>();
		FString Folder;
		FString Label = Path;
		Path.Split(TEXT("/"), &Folder, &Label, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(*Folder);
		Actor->Spline->ClearSplinePoints(false);
		for (const FVector& Corner : { FVector(Box.Min.X, Box.Min.Y, Height), FVector(Box.Max.X, Box.Min.Y, Height), FVector(Box.Max.X, Box.Max.Y, Height), FVector(Box.Min.X, Box.Max.Y, Height) })
		{
			Actor->Spline->AddSplinePoint(Corner, ESplineCoordinateSpace::World, false);
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Actor->Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Actor->Spline->SetClosedLoop(true, false);
		Actor->Spline->UpdateSpline();
		return Actor;
	}

	FFileTable Files()
	{
		FFileTable Table = SmallFiles();
		Table.Texts.Add(TEXT("Cities/Zoned.dct"), ZonedCity);
		return Table;
	}

	FDreamCityCompiledCity Compile(const UWorld& World, const FFileTable& Table)
	{
		const FDreamCityLevelZones Zones(World);
		FDreamCityProjectSources Sources = SmallSources(Table);
		Sources.Zones = &Zones;
		return DreamCity::Project::CompileCity(TEXT("Cities/Zoned.dct"), Sources);
	}

	bool InNorthEast(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point / Lot.Polygon.Num();
		}
		return NorthEast.IsInside(Sum);
	}

	bool Says(const FDreamCityCompiledCity& City, const TCHAR* Code)
	{
		return City.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning; });
	}
}

using namespace DreamCityLevelZoneTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneActorOutlineTest, "DreamCity.City.Zones.AZoneActorIsTheFlatAreaItsClosedSplineEncloses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneActorOutlineTest::RunTest(const FString& Parameters)
{
	FScratchWorld Scratch;
	UWorld& World = *Scratch.World;

	// A zone starts as a square, closed.
	ADreamCityZoneActor* Fresh = World.SpawnActor<ADreamCityZoneActor>();
	TestTrue(TEXT("a new zone is a closed loop"), Fresh->Spline->IsClosedLoop());
	TestEqual(TEXT("of four corners"), Fresh->Outline().Num(), 4);
	World.DestroyActor(Fresh);

	ADreamCityZoneActor* Zone = Lay(World, TEXT("Zones/North"), FBox2D(FVector2D(1000.0, 2000.0), FVector2D(5000.0, 6000.0)), 750.0);
	TArray<FVector2D> Ring = Zone->Outline();
	if (!TestEqual(TEXT("a polygon with the spline's four points, none repeated"), Ring.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("flat: its X and Y, whatever the height"), Ring[0].Equals(FVector2D(1000.0, 2000.0), 1e-3) && Ring[2].Equals(FVector2D(5000.0, 6000.0), 1e-3));

	// It moves with the actor.
	Zone->SetActorLocation(FVector(300.0, -200.0, 90.0));
	Ring = Zone->Outline();
	TestTrue(TEXT("moved with the actor"), Ring.Num() == 4 && Ring[0].Equals(FVector2D(1300.0, 1800.0), 1e-3));

	// A curved corner is a polyline within the tolerance of the curve.
	Zone->Spline->SetSplinePointType(1, ESplinePointType::Curve, true);
	TestTrue(FString::Printf(TEXT("a curved corner is cut into straight pieces (%d points)"), Zone->Outline().Num()), Zone->Outline().Num() > 4);

	// However the spline is edited it stays a loop.
	Zone->Spline->SetClosedLoop(false, true);
	TestTrue(TEXT("opened, it closes again"), Zone->Spline->IsClosedLoop());

	// Open all the same, the outline closes the last point on the first.
	ADreamCityZoneActor* Open = Lay(World, TEXT("Zones/Open"), FBox2D(FVector2D(0.0, 0.0), FVector2D(1000.0, 1000.0)));
	Open->Spline->GetOnSplineChanged().RemoveAll(Open);
	Open->Spline->SetClosedLoop(false, true);
	TestEqual(TEXT("an open spline's outline is its points"), Open->Outline().Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneReadTest, "DreamCity.City.Zones.ACompileTakesTheZonesOfItsCityAndSaysThoseItLeavesOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneReadTest::RunTest(const FString& Parameters)
{
	FScratchWorld Scratch;
	UWorld& World = *Scratch.World;
	const FFileTable Table = Files();

	ADreamCityZoneActor* Taken = Lay(World, TEXT("Zones/Old"), NorthEast);
	Taken->Rules.bDistrict = true;
	Taken->Rules.District = TEXT("Old");
	ADreamCityZoneActor* Named = Lay(World, TEXT("Zones/Named"), NorthEast);
	Named->City = TEXT("Zoned");
	Named->Rules.bHeight = true;
	ADreamCityZoneActor* Other = Lay(World, TEXT("Zones/Other"), NorthEast);
	Other->City = TEXT("Elsewhere");
	Other->Rules.bHeight = true;
	const FDreamCityCompiledCity Plain = Compile(World, Table);
	TestFalse(TEXT("it compiles"), Plain.HasErrors());
	TestEqual(TEXT("it takes the zone that names no city and the one that names it, not the one that names another"), Plain.Definition.Zones.Num(), 2);
	TestEqual(TEXT("and says nothing of them"), Plain.Diagnostics.Num(), 0);
	if (Plain.Definition.Zones.Num() == 2)
	{
		TestEqual(TEXT("each read as the level has it: its path"), Plain.Definition.Zones[0].Path, FString(TEXT("Zones/Named")));
		TestEqual(TEXT("its area"), Plain.Definition.Zones[1].Ring.Num(), 4);
		TestTrue(TEXT("and its rules"), Plain.Definition.Zones[1].Rules.bDistrict && Plain.Definition.Zones[1].Rules.District == FName(TEXT("Old")));
	}

	// What a zone names that the city lacks is said, once, against the city's file, and the zone is left out.
	ADreamCityZoneActor* Nowhere = Lay(World, TEXT("Zones/Nowhere"), NorthEast);
	Nowhere->Rules.bDistrict = true;
	Nowhere->Rules.District = TEXT("Nowhere");
	ADreamCityZoneActor* Unknown = Lay(World, TEXT("Zones/Unknown"), NorthEast);
	Unknown->Rules.bGrammar = true;
	Unknown->Rules.Grammars = { { TEXT("Box"), 1.0 }, { TEXT("Nothing"), 1.0 } };
	ADreamCityZoneActor* Thin = Lay(World, TEXT("Zones/Thin"), NorthEast);
	Thin->Spline->ClearSplinePoints(false);
	Thin->Spline->AddSplinePoint(FVector(0, 0, 0), ESplineCoordinateSpace::World, false);
	Thin->Spline->AddSplinePoint(FVector(1000, 0, 0), ESplineCoordinateSpace::World, true);
	Thin->Rules.bHeight = true;
	ADreamCityZoneActor* Boxed = Lay(World, TEXT("Zones/Boxed"), NorthEast);
	Boxed->Rules.bGrammar = true;
	Boxed->Rules.Grammars = { { TEXT("Box"), 1.0 } };
	const FDreamCityCompiledCity Said = Compile(World, Table);
	TestFalse(TEXT("a zone that is left out is a warning, not an error"), Said.HasErrors());
	TestTrue(TEXT("a district the city lacks (DCT7001)"), Says(Said, DreamCity::DctCodes::ZoneDistrictNotFound));
	TestTrue(TEXT("a grammar no import holds (DCT7002)"), Says(Said, DreamCity::DctCodes::ZoneGrammarNotFound));
	TestTrue(TEXT("a zone with fewer than three points (DCT7003)"), Says(Said, DreamCity::DctCodes::ZoneWithoutArea));
	TestEqual(TEXT("one warning for each"), Said.Diagnostics.Num(), 3);
	for (const FDreamCityDiagnostic& Diagnostic : Said.Diagnostics)
	{
		TestEqual(TEXT("said against the city's file"), Diagnostic.File, FString(TEXT("Cities/Zoned.dct")));
		TestTrue(TEXT("naming the zone"), Diagnostic.Message.Contains(TEXT("Zones/")));
	}
	TestEqual(TEXT("the three are left out and the grammar that is held is not"), Said.Definition.Zones.Num(), 3);
	for (const FDreamCityZone& Zone : Said.Definition.Zones)
	{
		TestFalse(TEXT("none of the three"), Zone.Path == TEXT("Zones/Nowhere") || Zone.Path == TEXT("Zones/Unknown") || Zone.Path == TEXT("Zones/Thin") || Zone.Path == TEXT("Zones/Other"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneLevelEditTest, "DreamCity.City.Zones.AZoneDrawnEditedAndTakenAwayInTheLevelMakesAndRestoresTheCity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneLevelEditTest::RunTest(const FString& Parameters)
{
	FScratchWorld Scratch;
	UWorld& World = *Scratch.World;
	const FFileTable Table = Files();
	const auto Built = [&World, &Table]()
	{
		return DreamCity::BuildCity(Compile(World, Table).Definition);
	};

	const uint64 Wanted = LayoutHash(Built());
	TestEqual(TEXT("a city with no zone in its level is the same city every time"), LayoutHash(Built()), Wanted);

	// A zone with a district makes the blocks it covers that district's.
	ADreamCityZoneActor* Old = Lay(World, TEXT("Zones/Old"), NorthEast);
	Old->Rules.bDistrict = true;
	Old->Rules.District = TEXT("Old");
	const FDreamCityLayout With = Built();
	const uint64 Drawn = LayoutHash(With);
	TestTrue(TEXT("drawn, it changes the city"), Drawn != Wanted);
	const FDreamCityId City = DreamCity::CityId(TEXT("Zoned"));
	int32 Inside = 0;
	for (const FDreamCityLot& Lot : With.Lots)
	{
		const bool bOld = Lot.District == DreamCity::DistrictId(City, TEXT("Old"));
		TestEqual(TEXT("a lot is Old's exactly where the zone lies"), bOld, InNorthEast(Lot));
		Inside += bOld ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("lots in the zone (%d)"), Inside), Inside > 0);
	TestEqual(TEXT("and it is the same city every time"), LayoutHash(Built()), Drawn);

	// Reshaped, ruled differently or moved, it is another city; put back, it is the same.
	Old->Spline->SetLocationAtSplinePoint(2, FVector(8000.0, 8000.0, 0.0), ESplineCoordinateSpace::World, true);
	const uint64 Reshaped = LayoutHash(Built());
	TestTrue(TEXT("reshaped, it is not the city it was"), Reshaped != Drawn);
	Old->Spline->SetLocationAtSplinePoint(2, FVector(NorthEast.Max.X, NorthEast.Max.Y, 0.0), ESplineCoordinateSpace::World, true);
	TestEqual(TEXT("put back, it is"), LayoutHash(Built()), Drawn);
	Old->Rules.bHeight = true;
	Old->Rules.Height = { 5000.0, 6000.0 };
	TestTrue(TEXT("ruled with a height too, it is not"), LayoutHash(Built()) != Drawn);
	Old->Rules.bHeight = false;
	TestEqual(TEXT("with the box unticked, it is the city it was"), LayoutHash(Built()), Drawn);

	// Taken away, the city is exactly what it was without it.
	World.DestroyActor(Old);
	TestEqual(TEXT("deleted, the city is as it was before the zone"), LayoutHash(Built()), Wanted);

	// Listed in whatever order the level holds them, the same zones make the same city.
	ADreamCityZoneActor* Tall = Lay(World, TEXT("Zones/Tall"), NorthEast);
	Tall->Rules.bHeight = true;
	Tall->Rules.Height = { 5000.0, 6000.0 };
	ADreamCityZoneActor* Tower = Lay(World, TEXT("Zones/Tower"), NorthEast);
	Tower->Rules.bHeight = true;
	Tower->Rules.Height = { 9000.0, 9000.0 };
	const uint64 Two = LayoutHash(Built());
	FScratchWorld Reversed;
	ADreamCityZoneActor* TowerFirst = Lay(*Reversed.World, TEXT("Zones/Tower"), NorthEast);
	TowerFirst->Rules = Tower->Rules;
	ADreamCityZoneActor* TallSecond = Lay(*Reversed.World, TEXT("Zones/Tall"), NorthEast);
	TallSecond->Rules = Tall->Rules;
	const FDreamCityCompiledCity Other = Compile(*Reversed.World, Table);
	TestEqual(TEXT("laid in the other order, the same city"), LayoutHash(DreamCity::BuildCity(Other.Definition)), Two);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneMapCompileTest, "DreamCity.City.Zones.ACityCompiledInAMapReadsTheZonesItHolds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneMapCompileTest::RunTest(const FString& Parameters)
{
	// The compile of a map -- the editor's, the commandlet's -- is CompileAndBuild: the splines and the zones of the world it is given.
	const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCity/Tests/Zoned.dct"));
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*File); };
	if (!TestTrue(TEXT("the city is written"), FFileHelper::SaveStringToFile(FString(ZonedCity).Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"), TEXT("")), *File)))
	{
		return false;
	}
	FScratchWorld Scratch;
	const auto Lots = [&File, &Scratch]()
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		DreamCity::Project::CompileAndBuild(File, Scratch.World, nullptr, City, Built);
		return Built.Layout.Lots;
	};
	const FDreamCityId Old = DreamCity::DistrictId(DreamCity::CityId(TEXT("Zoned")), TEXT("Old"));
	const auto InOld = [&Old](const TArray<FDreamCityLot>& All)
	{
		int32 Count = 0;
		for (const FDreamCityLot& Lot : All)
		{
			Count += Lot.District == Old ? 1 : 0;
		}
		return Count;
	};
	TestEqual(TEXT("with no zone in the map, no lot is Old's"), InOld(Lots()), 0);
	ADreamCityZoneActor* Zone = Lay(*Scratch.World, TEXT("Zones/Old"), NorthEast);
	Zone->Rules.bDistrict = true;
	Zone->Rules.District = TEXT("Old");
	const TArray<FDreamCityLot> With = Lots();
	int32 Inside = 0;
	for (const FDreamCityLot& Lot : With)
	{
		Inside += InNorthEast(Lot) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("with one, the lots of its quarter are (%d of %d)"), InOld(With), Inside), InOld(With) > 0 && InOld(With) == Inside);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
