// Copyright DreamMoon. All Rights Reserved.

// The rules of play: Open keeps its lots from growing -- no building, no door -- before anything grows, a lot a hand changed
// left to the hand; Cover lays a piece of cover in each stretch of each side of its road that has none, as anchors, the same
// pieces in the same places every time and near one end whatever the other does; Lower takes away what stands too high once
// all is settled, of the tags it names; and a rule that says not what it does, or where, is said.

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlayTests
{
	/** The dressed town's street kit with its posts tagged, and a bench to keep as cover. */
	const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Street"
{
    palette Paint = { "/Game/Street/MI_Green", "/Game/Street/MI_Black" };

    Post  { Mesh = "/Game/Street/SM_Post"; Size = (30cm, 30cm, 100cm); Materials = (Paint, "/Game/Street/MI_Cap"); Tags = "post"; }
    Bench { Size = (60cm, 150cm, 80cm); Pivot = (30cm, 75cm, 0); Tags = "cover"; }
}
)DCK");

	/** The dressed town, its city saying Says where its Boundary is said; Main its road from (-10 m, 75 m) to (EndX, 75 m). */
	DreamCityTests::FFileTable Town(const TCHAR* Says, const TCHAR* EndX = TEXT("210m"))
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("    Boundary ="), *FString::Printf(TEXT("    %s\n    Boundary ="), Says), ESearchCase::CaseSensitive);
		City = City.Replace(TEXT("(210m, 75m)"), *FString::Printf(TEXT("(%s, 75m)"), EndX), ESearchCase::CaseSensitive);
		Files.Texts[TEXT("Lib/kits/Street.dck")] = Kit;
		return Files;
	}

	struct FBuilt
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
	};

	FBuilt Build(FAutomationTestBase& Test, const DreamCityTests::FFileTable& Files, const UDreamCityOverrides* Overrides = nullptr)
	{
		FBuilt Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Out.City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City, nullptr, nullptr, Overrides);
		}
		return Out;
	}

	/** Every piece of the dressing of a slot, by identity, where it stands. */
	TMap<FDreamCityId, FTransform> PiecesOf(const FDreamCityBuiltCity& Built, const FName Slot)
	{
		TMap<FDreamCityId, FTransform> Out;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				if (Instance.Slot == Slot)
				{
					Out.Add(Instance.Instance, Instance.Transform);
				}
			}
		}
		return Out;
	}

	bool Says(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}
}

using namespace DreamCityPlayTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlayOpenTest, "DreamCity.Play.AnOpenRuleKeepsItsLotsFromGrowingButLeavesAHandsLot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlayOpenTest::RunTest(const FString& Parameters)
{
	const TCHAR* const Rule = TEXT("area Square = rect(Size = (120m, 60m), Center = (100m, 110m));\n    rule Clear { Area = Square; Open = true; }");
	const FBuilt Plain = Build(*this, Town(TEXT("")));
	const FBuilt Open = Build(*this, Town(Rule));
	if (!TestEqual(TEXT("the same lots"), Open.Built.Layout.Lots.Num(), Plain.Built.Layout.Lots.Num()) || !TestEqual(TEXT("a report for the rule"), Open.Built.Played.Num(), 1))
	{
		return false;
	}
	int32 Opened = 0;
	int32 Same = 0;
	int32 Wrong = 0;
	FDreamCityId Kept;
	for (int32 Index = 0; Index < Open.Built.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Open.Built.Layout.Lots[Index];
		const bool bInside = !Lot.Polygon.ContainsByPredicate([](const FVector2D& Corner) { return Corner.X < 4000.0 || Corner.X > 16000.0 || Corner.Y < 8000.0 || Corner.Y > 14000.0; });
		if (bInside)
		{
			Opened += 1;
			Wrong += Lot.Grammar.IsNone() && Lot.Use.IsNone() && Open.Built.Buildings[Index].Instances.IsEmpty() ? 0 : 1;
			Kept = Lot.Id;
		}
		else
		{
			const bool bSame = Lot.Grammar == Plain.Built.Layout.Lots[Index].Grammar && Open.Built.Buildings[Index].Instances.Num() == Plain.Built.Buildings[Index].Instances.Num();
			(bSame ? Same : Wrong) += 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the lots wholly in its area grow nothing (%d), the rest as they did (%d)"), Opened, Same), Opened > 0 && Same > 0 && Wrong == 0);
	TestEqual(TEXT("and it says so"), Open.Built.Played[0].Opened, Opened);
	TestTrue(TEXT("said at the rule"), Says(Open.Built.Diagnostics, DreamCity::DctCodes::RulePlayed));

	// Baked, no door is made on a lot kept open.
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	DreamCity::Project::Bake(Open.City, Open.Built, *Data, [](const FString&) { return false; });
	TSet<FDreamCityId> OpenLots;
	for (const FDreamCityLot& Lot : Open.Built.Layout.Lots)
	{
		if (Lot.Grammar.IsNone() && Lot.Use.IsNone())
		{
			OpenLots.Add(Lot.Id);
		}
	}
	TestFalse(TEXT("no door on a lot kept open"), Data->Points.ContainsByPredicate([&OpenLots](const FDreamCityPoint& Point) { return OpenLots.Contains(Point.Lot); }));

	// A lot a hand gave a grammar is the hand's: the rule leaves it as the hand changed it.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transient);
	FDreamCityLotOverride& Hand = Overrides->Lots.AddDefaulted_GetRef();
	Hand.Lot = Kept;
	Hand.Grammar = TEXT("Box");
	const FBuilt Handled = Build(*this, Town(Rule), Overrides);
	const FDreamCityLot* HandLot = Handled.Built.Layout.Lots.FindByPredicate([&Kept](const FDreamCityLot& Lot) { return Lot.Id == Kept; });
	const int32 HandIndex = HandLot ? static_cast<int32>(HandLot - Handled.Built.Layout.Lots.GetData()) : INDEX_NONE;
	TestTrue(TEXT("a lot a hand changed grows as the hand says"), HandLot && HandLot->Grammar == TEXT("Box") && !Handled.Built.Buildings[HandIndex].Instances.IsEmpty());
	TestTrue(TEXT("and the rule says it left it"), Handled.Built.Played.Num() == 1 && Handled.Built.Played[0].Held == 1 && Handled.Built.Played[0].Opened == Opened - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlayCoverTest, "DreamCity.Play.ACoverRuleLaysCoverWhereAStretchHasNoneTheSameEveryTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlayCoverTest::RunTest(const FString& Parameters)
{
	const TCHAR* const Rule = TEXT("rule Shelter { Along = Main; Cover = \"cover\"; Every = 15m; Lay = Bench; }");
	const FBuilt Covered = Build(*this, Town(Rule));
	const FBuilt Again = Build(*this, Town(Rule));
	if (!TestEqual(TEXT("a report for the rule"), Covered.Built.Played.Num(), 1))
	{
		return false;
	}
	const FDreamCityPlayReport& Report = Covered.Built.Played[0];
	const TMap<FDreamCityId, FTransform> Benches = PiecesOf(Covered.Built, TEXT("Bench"));
	AddInfo(Report.Summary(Covered.City.Definition.Rules[0]));
	// Main runs the town's 200 m: some thirteen stretches a side, a post every 8 m none of them cover; a stretch whose middle
	// falls in a junction lies on no piece of road, and has none.
	TestTrue(FString::Printf(TEXT("a bench laid in each stretch of each side that has none (%d)"), Report.Laid), Report.Laid >= 12 && Report.Covered == 0);
	TestTrue(FString::Printf(TEXT("as anchors, kept as they were laid once all is settled (%d of %d)"), Report.Kept, Report.Laid), Report.Kept == Report.Laid && Benches.Num() == Report.Kept);
	TestTrue(TEXT("each a piece of dressing of the rule's own"), Covered.Built.Streets.ContainsByPredicate([](const FDreamCityDressedStreet& Street) { return Street.Source == EDreamCityDressingSource::Rule; }));
	// Each on its sidewalk, off the carriageway.
	int32 OnSidewalk = 0;
	for (const FDreamCityDressedStreet& Street : Covered.Built.Streets)
	{
		for (int32 Index = 0; Index < Street.Output.Instances.Num() && Street.Source == EDreamCityDressingSource::Rule; ++Index)
		{
			const double Across = Street.InstanceAcross[Index];
			OnSidewalk += Across < Street.Piece.Section.RoadFrom || Across > Street.Piece.Section.RoadTo ? 1 : 0;
		}
	}
	TestEqual(TEXT("every bench on a sidewalk"), OnSidewalk, Benches.Num());

	// The same benches in the same places every time; and near the road's start, the same whatever is done at its end.
	const TMap<FDreamCityId, FTransform> Twice = PiecesOf(Again.Built, TEXT("Bench"));
	bool bSame = Twice.Num() == Benches.Num();
	for (const TPair<FDreamCityId, FTransform>& Each : Benches)
	{
		const FTransform* Other = Twice.Find(Each.Key);
		bSame &= Other && Other->Equals(Each.Value, 0.0);
	}
	TestTrue(TEXT("the same every time"), bSame);
	// A change at one end of the town -- its lots there kept open, no door opening onto the street -- leaves the benches at the
	// other end as they were.
	const FBuilt Changed = Build(*this, Town(*(FString(Rule) + TEXT("\n    rule Far { Area = rect(Size = (50m, 160m), Center = (185m, 75m)); Open = true; }"))));
	const TMap<FDreamCityId, FTransform> Far = PiecesOf(Changed.Built, TEXT("Bench"));
	int32 Near = 0;
	int32 Moved = 0;
	for (const TPair<FDreamCityId, FTransform>& Each : Benches)
	{
		if (Each.Value.GetLocation().X < 10000.0)
		{
			const FTransform* Other = Far.Find(Each.Key);
			(Other && Other->Equals(Each.Value, 0.0) ? Near : Moved) += 1;
		}
	}
	TestTrue(FString::Printf(TEXT("lots kept open at the far end move no bench at this one (%d kept, %d moved)"), Near, Moved), Near > 0 && Moved == 0
		&& Changed.Built.Played.Num() == 2 && Changed.Built.Played[1].Opened > 0);

	// Where a stretch has cover already, none is laid.
	DreamCityTests::FFileTable Posts = Town(Rule);
	Posts.Texts[TEXT("Lib/kits/Street.dck")].ReplaceInline(TEXT("Tags = \"post\";"), TEXT("Tags = \"cover\";"), ESearchCase::CaseSensitive);
	const FBuilt Sheltered = Build(*this, Posts);
	TestTrue(TEXT("a street whose posts are cover lays none, every stretch covered"), Sheltered.Built.Played.Num() == 1 && Sheltered.Built.Played[0].Laid == 0
		&& Sheltered.Built.Played[0].Covered == Report.Laid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlayLowerTest, "DreamCity.Play.ALowerRuleTakesAwayWhatStandsTooHighOfItsTags",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlayLowerTest::RunTest(const FString& Parameters)
{
	const FBuilt Plain = Build(*this, Town(TEXT("")));
	const TCHAR* const Area = TEXT("area West = rect(Size = (100m, 200m), Center = (40m, 75m));\n    ");
	const FBuilt Low = Build(*this, Town(*(FString(Area) + TEXT("rule Low { Area = West; Lower = 80cm; }"))));
	const FBuilt High = Build(*this, Town(*(FString(Area) + TEXT("rule High { Area = West; Lower = 120cm; }"))));
	const FBuilt Benches = Build(*this, Town(*(FString(Area) + TEXT("rule Low { Area = West; Lower = 80cm; Of = (\"cover\"); }"))));
	const TMap<FDreamCityId, FTransform> Before = PiecesOf(Plain.Built, TEXT("Post"));
	const TMap<FDreamCityId, FTransform> After = PiecesOf(Low.Built, TEXT("Post"));
	int32 West = 0;
	int32 Left = 0;
	int32 East = 0;
	int32 Kept = 0;
	for (const TPair<FDreamCityId, FTransform>& Each : Before)
	{
		const FTransform* Now = After.Find(Each.Key);
		if (Each.Value.GetLocation().X < 9000.0 && Each.Value.GetLocation().X > -1000.0)
		{
			++West;
			Left += Now ? 1 : 0;
		}
		else if (Each.Value.GetLocation().X > 9100.0)
		{
			++East;
			Kept += Now && Now->Equals(Each.Value, 0.0) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the posts in its area, a metre high, taken away (%d of %d left)"), Left, West), West > 0 && Left == 0);
	TestTrue(FString::Printf(TEXT("those past it left where they stood (%d of %d)"), Kept, East), East > 0 && Kept == East);
	TestTrue(TEXT("and it says how many"), Low.Built.Played.Num() == 1 && Low.Built.Played[0].Lowered == West);
	TestEqual(TEXT("none taken where it lowers to more than a post stands"), PiecesOf(High.Built, TEXT("Post")).Num(), Before.Num());
	TestEqual(TEXT("none of a tag the rule does not name"), PiecesOf(Benches.Built, TEXT("Post")).Num(), Before.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlaySaidTest, "DreamCity.Play.ARuleThatSaysNotWhatItDoesOrWhereIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlaySaidTest::RunTest(const FString& Parameters)
{
	const auto Wrong = [](const TCHAR* Rule)
	{
		const FString Text = FString::Printf(TEXT("city C(Seed = 1) { Boundary = rect(Size = (100m, 100m), Center = (0, 0)); network { Main = line((-60m, 0), (60m, 0), Class = Road); class Road { Width = 8m; } } %s }"), Rule);
		return DreamCity::Dct::Compile(Text).Diagnostics;
	};
	TestTrue(TEXT("a rule that does nothing"), Says(Wrong(TEXT("rule R { Area = rect(Size = (10m, 10m), Center = (0, 0)); }")), DreamCity::DctCodes::RuleWrong));
	TestTrue(TEXT("a rule that does two things"), Says(Wrong(TEXT("rule R { Area = rect(Size = (10m, 10m), Center = (0, 0)); Open = true; Lower = 1m; }")), DreamCity::DctCodes::RuleWrong));
	TestTrue(TEXT("one kept open with no area"), Says(Wrong(TEXT("rule R { Open = true; }")), DreamCity::DctCodes::RuleWrong));
	TestTrue(TEXT("one along a road the network does not draw"), Says(Wrong(TEXT("rule R { Along = Side; Cover = \"bench\"; Every = 15m; Lay = Bench; }")), DreamCity::DctCodes::RuleWrong));
	TestTrue(TEXT("cover with no stretch"), Says(Wrong(TEXT("rule R { Along = Main; Cover = \"bench\"; Lay = Bench; }")), DreamCity::DctCodes::RuleWrong));
	TestTrue(TEXT("an area the city does not declare"), Says(Wrong(TEXT("rule R { Area = Nowhere; Open = true; }")), DreamCity::DctCodes::RuleWrong));
	const FDreamCityDctResult Right = DreamCity::Dct::Compile(TEXT("city C(Seed = 1) { Boundary = rect(Size = (100m, 100m), Center = (0, 0)); network { Main = line((-60m, 0), (60m, 0), Class = Road); class Road { Width = 8m; } } ")
		TEXT("area Sq = rect(Size = (10m, 10m), Center = (0, 0)); rule A { Area = Sq; Open = true; } rule B { Along = Main; Cover = \"bench\"; Every = 15m; Lay = Bench; Sides = Left; Offset = 1m; } rule C { Area = Sq; Lower = 1.2m; Of = (\"bin\", \"kiosk\"); } }"));
	if (TestEqual(TEXT("three rules read as written"), Right.City.Rules.Num(), 3))
	{
		TestTrue(TEXT("open"), Right.City.Rules[0].Play == EDreamCityPlay::Open && Right.City.Rules[0].Area.Num() >= 4);
		TestTrue(TEXT("cover"), Right.City.Rules[1].Play == EDreamCityPlay::Cover && Right.City.Rules[1].Roads.Num() == 1 && Right.City.Rules[1].Every == 1500.0 && !Right.City.Rules[1].bRight
			&& Right.City.Rules[1].bLeft && Right.City.Rules[1].Offset == 100.0);
		TestTrue(TEXT("lower"), Right.City.Rules[2].Play == EDreamCityPlay::Lower && Right.City.Rules[2].Height == 120.0 && Right.City.Rules[2].Of.Num() == 2);
	}
	return true;
}

#endif
