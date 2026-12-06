// Copyright DreamMoon. All Rights Reserved.

// Reserves and sightlines (City.md, Reserves; Sightlines): a lot an anchor is bound to kept for a level made by hand, nothing
// grown on it, its level instance where its lot's frame puts it, made again and again; and the lots a line of sight crosses
// held below it, those beside it left as they were.

#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityReservedLotTests
{
	/** The small city with these statements in it, before its district. */
	FDreamCityCompiledCity Compile(const TCHAR* Statements)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
		Town = Town.Replace(TEXT("    district All {"), *(FString(Statements) + TEXT("    district All {")));
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	const FDreamCityDiagnostic* Find(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Last = Polygon.Num() - 1; Index < Polygon.Num(); Last = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	const TCHAR* const Reserved = TEXT(R"(    anchor HOME { At = (40m, 50m); }
    reserve HOME_LEVEL { Anchor = HOME; Height = 26m; Level = "/Game/Levels/LI_Home"; Offset = (2m, 3m, 0m); Facing = 90deg; }
)");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReserveTest, "DreamCity.Reserves.AReservedLotGrowsNothingAndHoldsItsLevelWhereItsLotPutsIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityReserveTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City = Compile(Reserved);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.ToString());
		}
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestNull(TEXT("its lot reserved"), Find(Built.Diagnostics, DreamCity::DctCodes::ReserveUnbound));
	if (!TestEqual(TEXT("one reserve"), Built.Reserves.Num(), 1) || !TestEqual(TEXT("one anchor"), Built.Anchors.Num(), 1))
	{
		return false;
	}
	const FDreamCityReserve& Reserve = Built.Reserves[0];
	const int32 Index = Built.Layout.FindLot(Reserve.Lot);
	if (!TestEqual(TEXT("the lot of its anchor"), Reserve.Lot, Built.Anchors[0].Lot) || !TestTrue(TEXT("a lot made"), Index != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Lot = Built.Layout.Lots[Index];
	TestTrue(TEXT("nothing grows on it"), Lot.Grammar.IsNone() && (!Built.Buildings.IsValidIndex(Index) || Built.Buildings[Index].Instances.IsEmpty()));
	TestEqual(TEXT("marked staged"), Lot.Values.FindRef(DreamCity::LotValues::Staged), 1.0);
	TestEqual(TEXT("as tall as the reserve says"), Lot.Values.FindRef(DreamCity::LotValues::Height), 2600.0);
	const FTransform Expected = FTransform(FRotator(0.0, 90.0, 0.0), FVector(200.0, 300.0, 0.0)) * DreamCity::Anchors::LotFrame(Lot);
	TestTrue(TEXT("its level instance where its lot's frame puts it"), Reserve.Transform.Equals(Expected, 0.01));
	TestEqual(TEXT("its level"), Reserve.Level.ToString(), FString(TEXT("/Game/Levels/LI_Home.LI_Home")));

	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
	TestTrue(TEXT("baked with it"), Data->Reserves.Num() == 1 && Data->Reserves[0].Transform.Equals(Expected, 0.01) && Data->Anchors.Num() == 1);

	// Made again, held to the bake before: the same lot, the level where it stood.
	City.Definition.AnchorsBefore = Data->Anchors;
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
	TestTrue(TEXT("made again, on the same lot, where it stood"), Again.Reserves.Num() == 1 && Again.Reserves[0].Lot == Reserve.Lot
		&& Again.Reserves[0].Transform.Equals(Reserve.Transform, 0.01));
	TestNull(TEXT("its anchor not moved"), Find(Again.Diagnostics, DreamCity::DctCodes::AnchorMoved));

	// What it cannot be.
	TestTrue(TEXT("a reserve of no anchor"), Compile(TEXT("    reserve R { Anchor = NOWHERE; }\n")).HasErrors());
	TestTrue(TEXT("a reserve naming no anchor"), Compile(TEXT("    reserve R { Height = 10m; }\n")).HasErrors());
	TestTrue(TEXT("two reserves of one anchor's lot"),
		Compile(TEXT("    anchor A { At = (40m, 50m); }\n    reserve R { Anchor = A; }\n    reserve S { Anchor = A; }\n")).HasErrors());
	TestTrue(TEXT("a level that is no package path"), Compile(TEXT("    anchor A { At = (40m, 50m); }\n    reserve R { Anchor = A; Level = \"LI_Home\"; }\n")).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySightlineTest, "DreamCity.Sightlines.EveryLotALineOfSightCrossesIsHeldBelowItAndNoOtherIsTouched",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCitySightlineTest::RunTest(const FString& Parameters)
{
	// A window 3 m up at the town's south-west, and a tower's crown 30 m up at its north-east: the line climbs over lots
	// 9 m to 15 m tall.
	const TCHAR* const Ends = TEXT("    anchor WINDOW { At = (20m, 20m); Offset = (0m, 0m, 3m); }\n    anchor CROWN { At = (180m, 130m); Offset = (0m, 0m, 32m); }\n");
	const FDreamCityCompiledCity Without = Compile(Ends);
	const FDreamCityCompiledCity With = Compile(*(FString(Ends) + TEXT("    sightline VIEW { From = WINDOW; To = CROWN; Down = 2m; Width = 6m; Margin = 1m; }\n")));
	if (!TestFalse(TEXT("both compile"), Without.HasErrors() || With.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : With.Diagnostics)
		{
			AddInfo(Each.ToString());
		}
		return false;
	}
	const FDreamCityBuiltCity Free = DreamCity::Project::BuildCity(Without);
	const FDreamCityBuiltCity Held = DreamCity::Project::BuildCity(With);
	if (!TestEqual(TEXT("as many lots"), Held.Layout.Lots.Num(), Free.Layout.Lots.Num()) || !TestEqual(TEXT("both ends bound"), Held.Anchors.Num(), 2))
	{
		return false;
	}
	const FDreamCityDiagnostic* Said = Find(Held.Diagnostics, DreamCity::DctCodes::SightlineCapped);
	TestTrue(TEXT("what it held said, an info"), Said && Said->Severity == EDreamCityDiagnosticSeverity::Info);

	// Every lot not held is as it was; every one held is lower.
	int32 Capped = 0;
	for (int32 Index = 0; Index < Held.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Held.Layout.Lots[Index];
		const double Now = Lot.Values.FindRef(DreamCity::LotValues::Height);
		const double Was = Free.Layout.Lots[Index].Values.FindRef(DreamCity::LotValues::Height);
		if (Lot.Values.FindRef(DreamCity::LotValues::Capped) == 1.0)
		{
			++Capped;
			TestTrue(FString::Printf(TEXT("%s held lower"), *Lot.Id.ToString()), Now < Was);
		}
		else
		{
			TestEqual(FString::Printf(TEXT("%s untouched"), *Lot.Id.ToString()), Now, Was);
		}
	}
	TestTrue(FString::Printf(TEXT("lots in its way held (%d)"), Capped), Capped > 0);

	// Walked along the corridor every metre and across it every half metre: no lot there rises past the line less its margin,
	// but those it runs from and to.
	const FVector Start = Held.Anchors[0].World.GetLocation();
	const FVector End = Held.Anchors[1].World.GetLocation() - FVector(0.0, 0.0, 200.0);
	const FVector2D Way = FVector2D(End - Start);
	const FVector2D Across = FVector2D(-Way.Y, Way.X).GetSafeNormal();
	const int32 Steps = FMath::CeilToInt32(Way.Size() / 100.0);
	int32 Over = 0;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const double Along = double(Step) / Steps;
		const double Line = FMath::Lerp(Start.Z, End.Z, Along);
		for (double Side = -300.0; Side <= 300.0; Side += 50.0)
		{
			const FVector2D Point = FVector2D(Start) + Way * Along + Across * Side;
			for (const FDreamCityLot& Lot : Held.Layout.Lots)
			{
				if (Lot.Id != Held.Anchors[0].Lot && Lot.Id != Held.Anchors[1].Lot && Inside(Lot.Polygon, Point)
					&& Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height) > Line - 100.0 + 1.0)
				{
					++Over;
				}
			}
		}
	}
	TestEqual(TEXT("no lot under the line rises past it"), Over, 0);

	TestTrue(TEXT("a sightline to no anchor"), Compile(*(FString(Ends) + TEXT("    sightline V { From = WINDOW; To = NOWHERE; }\n"))).HasErrors());
	TestTrue(TEXT("a sightline to itself"), Compile(*(FString(Ends) + TEXT("    sightline V { From = WINDOW; To = WINDOW; }\n"))).HasErrors());
	TestTrue(TEXT("a sightline with no end"), Compile(*(FString(Ends) + TEXT("    sightline V { From = WINDOW; }\n"))).HasErrors());
	return true;
}
}

#endif
