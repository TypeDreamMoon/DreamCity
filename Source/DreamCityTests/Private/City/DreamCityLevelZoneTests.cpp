// Copyright DreamMoon. All Rights Reserved.

// Zones drawn in the level: a Dream City Zone actor is a closed spline read flat, a city compiled in a level reads the
// zones that belong to it, and what a zone names that the city lacks is said and left out. Taking a zone away puts the
// city back as it was.

#include "Components/SplineComponent.h"
#include "Components/TextRenderComponent.h"
#include "DreamCityActor.h"
#include "DreamCityLevelZones.h"
#include "DreamCityProject.h"
#include "DreamCityZoneActor.h"
#include "DreamCityZoneShade.h"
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

	FDreamCityCompiledCity Compile(const UWorld& World, const FFileTable& Table, const ADreamCityActor* For = nullptr)
	{
		const FDreamCityLevelZones Zones(World, For);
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

	/** What the editor sends when a point of a zone's spline is dragged, or the spline is edited in the details. */
	void SplineEdited(ADreamCityZoneActor& Zone)
	{
		FPropertyChangedEvent Event(nullptr);
		FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(Zone.Spline, Event);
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
	SplineEdited(*Zone);
	TestTrue(TEXT("opened, it closes again"), Zone->Spline->IsClosedLoop());

	// Open all the same, the outline closes the last point on the first.
	ADreamCityZoneActor* Open = Lay(World, TEXT("Zones/Open"), FBox2D(FVector2D(0.0, 0.0), FVector2D(1000.0, 1000.0)));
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

	// Two cities in the level, and zones for one, for the other, and for the city of their own level.
	ADreamCityActor* Ours = World.SpawnActor<ADreamCityActor>();
	ADreamCityActor* Theirs = World.SpawnActor<ADreamCityActor>();
	ADreamCityZoneActor* Taken = Lay(World, TEXT("Zones/Old"), NorthEast);
	Taken->Rules.bDistrict = true;
	Taken->Rules.District = TEXT("Old");
	ADreamCityZoneActor* Named = Lay(World, TEXT("Zones/Named"), NorthEast);
	Named->City = Ours;
	Named->Rules.bHeight = true;
	ADreamCityZoneActor* Other = Lay(World, TEXT("Zones/Other"), NorthEast);
	Other->City = Theirs;
	Other->Rules.bHeight = true;
	const FDreamCityCompiledCity Plain = Compile(World, Table, Ours);
	TestFalse(TEXT("it compiles"), Plain.HasErrors());
	TestEqual(TEXT("it takes the zone that names no city and the one that names it, not the one that names another"), Plain.Definition.Zones.Num(), 2);
	TestEqual(TEXT("and says nothing of them"), Plain.Diagnostics.Num(), 0);
	if (Plain.Definition.Zones.Num() == 2)
	{
		TestEqual(TEXT("each read as the level has it: its path"), Plain.Definition.Zones[0].Path, FString(TEXT("Zones/Named")));
		TestEqual(TEXT("its area"), Plain.Definition.Zones[1].Ring.Num(), 4);
		TestTrue(TEXT("and its rules"), Plain.Definition.Zones[1].Rules.bDistrict && Plain.Definition.Zones[1].Rules.District == FName(TEXT("Old")));
	}
	const FDreamCityCompiledCity ForTheirs = Compile(World, Table, Theirs);
	TestTrue(TEXT("the other city takes its own zone and the one that names none"), ForTheirs.Definition.Zones.Num() == 2 && ForTheirs.Definition.Zones[0].Path == TEXT("Zones/Old") && ForTheirs.Definition.Zones[1].Path == TEXT("Zones/Other"));
	TestEqual(TEXT("a compile that is not about one city actor takes them all"), Compile(World, Table).Definition.Zones.Num(), 3);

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
	// Squashed flat, its four points in a line.
	ADreamCityZoneActor* Flat = Lay(World, TEXT("Zones/Flat"), FBox2D(FVector2D(0.0, 3000.0), FVector2D(4000.0, 3000.0)));
	Flat->Rules.bHeight = true;
	ADreamCityZoneActor* Boxed = Lay(World, TEXT("Zones/Boxed"), NorthEast);
	Boxed->Rules.bGrammar = true;
	Boxed->Rules.Grammars = { { TEXT("Box"), 1.0 } };
	const FDreamCityCompiledCity Said = Compile(World, Table, Ours);
	TestFalse(TEXT("a zone that is left out is a warning, not an error"), Said.HasErrors());
	TestTrue(TEXT("a district the city lacks (DCT7001)"), Says(Said, DreamCity::DctCodes::ZoneDistrictNotFound));
	TestTrue(TEXT("a grammar no import holds (DCT7002)"), Says(Said, DreamCity::DctCodes::ZoneGrammarNotFound));
	TestEqual(TEXT("a zone that covers no ground, of fewer than three points or of points in a line (DCT7003)"),
		Said.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::ZoneWithoutArea; }).Num(), 2);
	TestEqual(TEXT("one warning for each"), Said.Diagnostics.Num(), 4);
	const TArray<FString> LeftOut = { Nowhere->GetPathName(), Unknown->GetPathName(), Thin->GetPathName(), Flat->GetPathName() };
	for (const FDreamCityDiagnostic& Diagnostic : Said.Diagnostics)
	{
		TestEqual(TEXT("said against the city's file"), Diagnostic.File, FString(TEXT("Cities/Zoned.dct")));
		TestTrue(TEXT("naming the zone"), Diagnostic.Message.Contains(TEXT("Zones/")));
		TestTrue(TEXT("and carrying it, for the editor to say it on"), LeftOut.Contains(Diagnostic.Object));
	}
	TestEqual(TEXT("the four are left out and the grammar that is held is not"), Said.Definition.Zones.Num(), 3);
	for (const FDreamCityZone& Zone : Said.Definition.Zones)
	{
		TestFalse(TEXT("none of the four"), Zone.Path == TEXT("Zones/Nowhere") || Zone.Path == TEXT("Zones/Unknown") || Zone.Path == TEXT("Zones/Thin") || Zone.Path == TEXT("Zones/Flat") || Zone.Path == TEXT("Zones/Other"));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneDrawnTest, "DreamCity.City.Zones.AZoneIsDrawnInTheColourOfWhatItSaysWithAFillAndItsName",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneDrawnTest::RunTest(const FString& Parameters)
{
	FScratchWorld Scratch;
	UWorld& World = *Scratch.World;
	ADreamCityZoneActor* Zone = Lay(World, TEXT("Zones/Old Town"), FBox2D(FVector2D(1000.0, 2000.0), FVector2D(5000.0, 6000.0)), 300.0);
	if (!TestNotNull(TEXT("a zone has a fill"), Zone->Shade.Get()) || !TestNotNull(TEXT("and a name"), Zone->Label.Get()))
	{
		return false;
	}

	// The colour is the zone's: neutral for one that says nothing, a muted one of its own for each district, and for a kind of open ground.
	const FLinearColor Neutral = Zone->Tint();
	Zone->Rules.bDistrict = true;
	Zone->Rules.District = TEXT("Old");
	const FLinearColor Old = Zone->Tint();
	Zone->Rules.District = TEXT("old");
	TestTrue(TEXT("a district's colour does not depend on the case it is written in"), Zone->Tint().Equals(Old, 1e-6f));
	Zone->Rules.District = TEXT("Docklands");
	const FLinearColor Docklands = Zone->Tint();
	TestFalse(TEXT("two districts are not one colour"), Docklands.Equals(Old, 0.01f));
	TestFalse(TEXT("nor is a district the colour of a zone that says nothing"), Old.Equals(Neutral, 0.01f));
	Zone->Rules.bReserve = true;
	TArray<FLinearColor> Open;
	for (const EDreamCityZoneReserve Kind : { EDreamCityZoneReserve::Park, EDreamCityZoneReserve::Plaza, EDreamCityZoneReserve::Square })
	{
		Zone->Rules.Reserve = Kind;
		Open.Add(Zone->Tint());
	}
	TestTrue(TEXT("each kind of open ground has a colour of its own, whatever the district"), !Open[0].Equals(Open[1], 0.01f) && !Open[1].Equals(Open[2], 0.01f) && !Open[0].Equals(Open[2], 0.01f));
	Zone->Rules.Reserve = EDreamCityZoneReserve::None;
	TestTrue(TEXT("a zone that reserves nothing is its district's colour"), Zone->Tint().Equals(Docklands, 1e-6f));
	TestEqual(TEXT("and says so"), Zone->Describe(), FString(TEXT("not reserved, Docklands")));
	for (const FLinearColor& Colour : { Neutral, Old, Docklands, Open[0], Open[1], Open[2] })
	{
		const float Spread = FMath::Max3(Colour.R, Colour.G, Colour.B) - FMath::Min3(Colour.R, Colour.G, Colour.B);
		TestTrue(FString::Printf(TEXT("a muted colour, not a loud one (%.2f)"), Spread), Spread < 0.45f);
	}

	// What it draws is what the zone is: the outline in its colour, the fill over its area, the name on it.
	Zone->Rules.bReserve = false;
	Zone->Rules.bHeight = true;
	Zone->RefreshShade();
	TestTrue(TEXT("the outline is in the zone's colour"), Zone->Spline->EditorUnselectedSplineSegmentColor.Equals(Docklands, 1e-4f));
	TestEqual(TEXT("the fill has the four corners"), Zone->Shade->GetVertices().Num(), 4);
	TestEqual(TEXT("as two triangles"), Zone->Shade->GetIndices().Num(), 6);
	TestTrue(TEXT("a veil of the same colour"), Zone->Shade->GetColour().A > 0.05f && Zone->Shade->GetColour().A < 0.3f && FMath::IsNearlyEqual(Zone->Shade->GetColour().R, Docklands.R));
	const FBoxSphereBounds Where = Zone->Shade->Bounds;
	TestTrue(TEXT("over the area, a little above the points"), Where.GetBox().Min.Equals(FVector(1000.0, 2000.0, 320.0), 1.0) && Where.GetBox().Max.Equals(FVector(5000.0, 6000.0, 320.0), 1.0));
	const FString Name = Zone->Label->Text.ToString();
	TestTrue(TEXT("the name is the label and what the zone says"), Name == TEXT("Old Town\nDocklands, height"));
	TestTrue(TEXT("lying at the middle of the area"), Zone->Label->GetComponentLocation().Equals(FVector(3000.0, 4000.0, 360.0), 1.0));
	TestTrue(TEXT("hidden in a game, and not carried into one"), Zone->Label->bHiddenInGame && Zone->Shade->bHiddenInGame && Zone->Label->bIsEditorOnly && Zone->Shade->bIsEditorOnly && Zone->bIsEditorOnlyActor);

	// It moves with the zone, and follows its shape and its words.
	Zone->SetActorLocation(FVector(500.0, 0.0, 100.0));
	TestTrue(TEXT("moved, the fill is still over the area"), Zone->Shade->Bounds.GetBox().Min.Equals(FVector(1500.0, 2000.0, 420.0), 1.0));
	Zone->Spline->SetLocationAtSplinePoint(2, FVector(9000.0, 9000.0, 400.0), ESplineCoordinateSpace::World, true);
	SplineEdited(*Zone);
	TestTrue(TEXT("reshaped, the fill follows"), Zone->Shade->Bounds.GetBox().Max.X > 8999.0 && Zone->Shade->Bounds.GetBox().Max.Y > 8999.0);
	Zone->SetActorLabel(TEXT("New Name"));
	TestTrue(TEXT("renamed, the name follows"), Zone->Label->Text.ToString().StartsWith(TEXT("New Name")));
	Zone->SetActorScale3D(FVector(3.0, 1.0, 1.0));
	TestTrue(TEXT("scaled, the name is written as it was, not stretched"), Zone->Label->GetComponentScale().Equals(FVector::OneVector, 1e-6));

	// One that says nothing is named, and has no second line.
	Zone->Rules = FDreamCityZoneRules();
	Zone->RefreshShade();
	TestEqual(TEXT("a zone that says nothing is only its name"), Zone->Label->Text.ToString(), FString(TEXT("New Name")));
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
