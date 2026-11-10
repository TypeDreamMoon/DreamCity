// Copyright DreamMoon. All Rights Reserved.

// The gores where ramps part from a freeway and join it: the wedge between their facing edges from where they part out to
// where they are 3 m apart, paved, its sides lined and chevrons across it; its nose facing the traffic where the ramp leaves,
// not where it joins. A gore profile dresses it, reading gore.* as a street profile reads road.*, laid across it in
// proportion as it narrows: the library's posts on its middle, and a crash cushion against a nose traffic drives at.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadPaint.h"
#include "DreamCityDecks.h"
#include "DreamCityGores.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGoreTests
{
	using namespace DreamCityTests;

	// A one-way freeway on level 1 along X, eastward, 16 m up at x = 0 and climbing 2%; a ramp coming up off a street 40 m south
	// of it to join it at x = 0, and another leaving it at x = 100 m down to the street.
	const TCHAR* const GoreCity = TEXT(R"DCT(city Gores(Seed = 43)
{
    Boundary = rect(Size = (700m, 300m));

    network {
        Highway = line((-300m, 0m, 10m), (300m, 0m, 22m), Class = Free, Level = 1);
        Entry   = line((-250m, -40m, 0m), (0m, 0m, 16m), Class = Ramp, Level = 1);
        Exit    = line((100m, 0m, 18m), (300m, -40m, 0m), Class = Ramp, Level = 1);
        Avenue  = line((-320m, -40m), (320m, -40m), Class = Street);
        class Free   { Width = 14m; Sidewalk = 0m; Lanes = (2, 0); Access = Controlled; Piers = 30m; }
        class Ramp   { Width = 5m; Sidewalk = 0m; Lanes = 1; Piers = 25m; }
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	const TCHAR* const ExitLine = TEXT("Exit    = line((100m, 0m, 18m), (300m, -40m, 0m), Class = Ramp, Level = 1);");

	/** The city built; Dressed, its freeway's gores dressed with the library's gore profile; Exit, its exit drawn so. */
	FDreamCityBuiltCity Build(FAutomationTestBase& Test, FDreamCityCompiledCity& OutCity, const bool bDressed = false, const TCHAR* Exit = ExitLine)
	{
		FFileTable Files = SmallFiles();
		FString City = FString(GoreCity).Replace(ExitLine, Exit);
		if (bDressed)
		{
			const FString Library = FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("DreamCity"))->GetBaseDir(), TEXT("Library"));
			FString Text;
			FFileHelper::LoadFileToString(Text, *FPaths::Combine(Library, TEXT("grammars/Streets.dcg")));
			Files.Texts.Add(TEXT("Lib/grammars/Streets.dcg"), Text);
			FFileHelper::LoadFileToString(Text, *FPaths::Combine(Library, TEXT("kits/Street.dck")));
			Files.Texts.Add(TEXT("Lib/kits/Street.dck"), Text);
			City = TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n\n") + City.Replace(TEXT("Piers = 30m; }"), TEXT("Piers = 30m; Gores = FreewayGore; }"));
		}
		Files.Texts.Add(TEXT("Cities/Gores.dct"), City);
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Gores.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::Project::BuildCity(OutCity);
	}

	/** The highest face up of a surface over a point, cm; -1 where none is. */
	double TopAt(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point)
	{
		double Top = -1.0;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector A(Surface.Positions[Surface.Indices[Index]]);
			const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
			const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::Abs(Area) < 1e-6 || FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z < 0.9)
			{
				continue;
			}
			const double W0 = ((B.X - Point.X) * (C.Y - Point.Y) - (C.X - Point.X) * (B.Y - Point.Y)) / Area;
			const double W1 = ((C.X - Point.X) * (A.Y - Point.Y) - (A.X - Point.X) * (C.Y - Point.Y)) / Area;
			if (W0 >= -1e-6 && W1 >= -1e-6 && 1.0 - W0 - W1 >= -1e-6)
			{
				Top = FMath::Max(Top, W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z);
			}
		}
		return Top;
	}

	/** How far a point lies from a polyline in plan, and how far along it the nearest point is. */
	double Nearest(const FVector2D& Point, const TArray<FVector>& Line, double* OutAlong = nullptr)
	{
		double Best = TNumericLimits<double>::Max();
		double Along = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D B(Line[Index + 1]);
			const double Span = FVector2D::Distance(A, B);
			const double T = Span > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, B - A) / (Span * Span), 0.0, 1.0) : 0.0;
			const double Off = FVector2D::Distance(Point, FMath::Lerp(A, B, T));
			if (Off < Best)
			{
				Best = Off;
				double Before = 0.0;
				for (int32 Each = 0; Each < Index; ++Each)
				{
					Before += FVector::Dist2D(Line[Each], Line[Each + 1]);
				}
				Along = Before + Span * T;
			}
		}
		if (OutAlong)
		{
			*OutAlong = Along;
		}
		return Best;
	}

	/** Where along a gore's middle a station lies, and which way it runs there. */
	FVector2D MiddleAt(const FDreamCityGore& Gore, const double Station, FVector2D& OutWay)
	{
		const TArray<FVector> Middle = Gore.Middle();
		const TArray<double> Stations = Gore.Stations();
		int32 Segment = 0;
		while (Segment + 2 < Stations.Num() && Stations[Segment + 1] < Station)
		{
			++Segment;
		}
		OutWay = FVector2D(Middle[Segment + 1] - Middle[Segment]).GetSafeNormal();
		const double T = (Station - Stations[Segment]) / FMath::Max(Stations[Segment + 1] - Stations[Segment], 1e-6);
		return FVector2D(FMath::Lerp(Middle[Segment], Middle[Segment + 1], T));
	}
}

using namespace DreamCityGoreTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoreShapeTest, "DreamCity.Streets.Gores.ARampPartsFromItsFreewayAtAGoreOutToItsNose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGoreShapeTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City);
	const FDreamCityLayout& Layout = Built.Layout;
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Layout);
	if (!TestEqual(TEXT("a gore where each ramp meets the freeway"), Gores.Num(), 2))
	{
		return true;
	}
	for (const FDreamCityGore& Gore : Gores)
	{
		const bool bExit = Gore.Middle()[0].X > 5000.0;
		const TCHAR* Which = bExit ? TEXT("the exit's") : TEXT("the entry's");
		TestTrue(FString::Printf(TEXT("%s on a ramp's merge with the freeway"), Which), Layout.Streets.Junctions.IsValidIndex(Gore.Node) && Layout.Streets.Junctions[Gore.Node].bMerge);
		TestTrue(FString::Printf(TEXT("%s on the deck"), Which), Gore.bDecked);
		TestTrue(FString::Printf(TEXT("%s begins where the two edges meet (%.1f cm)"), Which, FVector::Dist2D(Gore.Right[0], Gore.Left[0])), FVector::Dist2D(Gore.Right[0], Gore.Left[0]) <= 2.0);
		TestTrue(FString::Printf(TEXT("%s nose 3 m across (%.1f cm)"), Which, Gore.Width()), FMath::IsNearlyEqual(Gore.Width(), DreamCity::GoreNose, 2.0));
		// The exit leaves 11.3 degrees off the freeway's way, the entry joins it at 9.1: 3 m apart 15 m and 19 m out.
		const double Expected = DreamCity::GoreNose / FMath::Tan(FMath::Atan(40.0 / (bExit ? 200.0 : 250.0)));
		TestTrue(FString::Printf(TEXT("%s as long as its angle makes it (%.0f cm, %.0f expected)"), Which, Gore.Length(), Expected), FMath::Abs(Gore.Length() - Expected) < 200.0);
		// Out away from its node: the exit's east of it, the entry's west.
		const TArray<FVector> Middle = Gore.Middle();
		TestTrue(FString::Printf(TEXT("%s runs out from its node"), Which), bExit ? Middle.Last().X > Middle[0].X : Middle.Last().X < Middle[0].X);
		// South of the freeway, its sides at the decks' height: the freeway's, and the ramp's as it eases off it.
		TestTrue(FString::Printf(TEXT("%s between the freeway and the ramp (%.0f cm)"), Which, Middle.Last().Y), Middle.Last().Y < -700.0 && Middle.Last().Y > -1100.0);
		for (int32 Rib = 0; Rib < Gore.Right.Num(); ++Rib)
		{
			const double Deck = 1600.0 + 0.02 * Gore.Right[Rib].X;
			TestTrue(FString::Printf(TEXT("%s rib %d at the freeway's height (%.0f, %.0f; %.0f cm)"), Which, Rib, Gore.Right[Rib].Z, Gore.Left[Rib].Z, Deck),
				FMath::Abs(Gore.Right[Rib].Z - Deck) <= DreamCity::GoreRise && FMath::Abs(Gore.Left[Rib].Z - Deck) <= DreamCity::GoreRise);
			// The ramp kept level with the freeway out to the gore's nose, its own profile only from there: level across.
			TestTrue(FString::Printf(TEXT("%s rib %d level across (%.1f cm)"), Which, Rib, Gore.Right[Rib].Z - Gore.Left[Rib].Z), FMath::Abs(Gore.Right[Rib].Z - Gore.Left[Rib].Z) <= 2.0);
		}
		// The traffic leaving by the exit drives at its nose; that joining by the entry drives away from it.
		TestEqual(FString::Printf(TEXT("%s nose faced"), Which), Gore.bFaced, bExit);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoreSteepTest, "DreamCity.Streets.Gores.ARampPartingAsSteeplyAsALoopStillHasAGore",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGoreSteepTest::RunTest(const FString& Parameters)
{
	// The exit leaving 25 degrees off the freeway's way, as a cloverleaf's loop does: still a merge, and still a gore, 3 m
	// across its nose 6.4 m out; it comes down to the street 86 m along.
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Gores.dct"), FString(GoreCity).Replace(TEXT("(300m, -40m, 0m), Class = Ramp"), TEXT("(186m, -40m, 0m), Class = Ramp")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Gores.dct"), SmallSources(Files));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Built.Layout);
	const FDreamCityGore* Exit = nullptr;
	for (const FDreamCityGore& Gore : Gores)
	{
		Exit = Gore.Middle()[0].X > 5000.0 ? &Gore : Exit;
	}
	if (!TestNotNull(TEXT("the steep exit's gore"), Exit))
	{
		return true;
	}
	TestTrue(TEXT("on its merge"), Built.Layout.Streets.Junctions[Exit->Node].bMerge);
	TestTrue(FString::Printf(TEXT("out to its nose (%.0f cm across)"), Exit->Width()), FMath::IsNearlyEqual(Exit->Width(), DreamCity::GoreNose, 2.0));
	const double Expected = DreamCity::GoreNose / (40.0 / 86.0);
	TestTrue(FString::Printf(TEXT("as long as its angle makes it (%.0f cm, %.0f expected)"), Exit->Length(), Expected), FMath::Abs(Exit->Length() - Expected) < 150.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGorePaintTest, "DreamCity.Streets.Gores.AGoreIsPavedLinedAndHatchedWithChevrons",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGorePaintTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City);
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Built.Layout);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Built.Layout, Surfaces);
	DreamCity::RoadPaint::Lay(Surfaces);
	const FDreamCitySurfaceMesh* Carriageway = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	const FDreamCitySurfaceMesh* Marking = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Marking; });
	if (!TestEqual(TEXT("two gores"), Gores.Num(), 2) || !TestNotNull(TEXT("a carriageway"), Carriageway) || !TestNotNull(TEXT("paint"), Marking))
	{
		return true;
	}
	for (const FDreamCityGore& Gore : Gores)
	{
		const double Length = Gore.Length();
		FVector2D Way;
		// Paved, at the decks' height, two thirds of the way out.
		const FVector2D Inside = MiddleAt(Gore, Length * 2.0 / 3.0, Way);
		TestTrue(FString::Printf(TEXT("paved within it (%.0f cm)"), TopAt(*Carriageway, Inside)), FMath::IsNearlyEqual(TopAt(*Carriageway, Inside), Gore.HeightAt(Inside), 2.0));
		// A line just within each side, at its middle.
		const int32 Half = Gore.Right.Num() / 2;
		for (const FVector& Side : { Gore.Right[Half], Gore.Left[Half] })
		{
			const FVector2D Within = FVector2D(Side) + (FVector2D(Gore.Middle()[Half]) - FVector2D(Side)).GetSafeNormal() * 7.0;
			TestTrue(TEXT("a line along its side"), TopAt(*Marking, Within) > Gore.HeightAt(Within));
		}
		// A chevron 1.5 m back from the nose, its point towards where the gore begins: painted just behind its point, bare
		// half way to the next one.
		const FVector2D Apex = MiddleAt(Gore, Length - 150.0, Way);
		TestTrue(TEXT("a chevron's point on its middle"), TopAt(*Marking, Apex + Way * 10.0) > Gore.HeightAt(Apex));
		TestEqual(TEXT("bare between chevrons"), TopAt(*Marking, Apex - Way * 150.0), -1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoreProfileNamesTest, "DreamCity.Streets.Gores.AGoreProfileReadsGoreValuesAndAClassNamesItAsItsGores",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGoreProfileNamesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	using namespace DreamCity::GrammarCodes;
	const auto Compile = [](const TCHAR* Header, const TCHAR* Size)
	{
		return DreamCity::Dcg::Compile(FString::Printf(TEXT("profile P(%s)\n{\n    Section(Size = %s) -> nil\n}\n"), Header, Size), TEXT("P.dcg"));
	};
	TestTrue(TEXT("road.* cannot be read in a gore profile"), HasDiagnostic(Compile(TEXT("Gore = true"), TEXT("road.width")).Diagnostics, NotConstant, 3));
	TestTrue(TEXT("gore.* cannot be read in a street profile"), HasDiagnostic(Compile(TEXT("MinWidth = 1m"), TEXT("gore.length")).Diagnostics, NotConstant, 3));
	TestTrue(TEXT("nor in a corner profile"), HasDiagnostic(Compile(TEXT("Corner = true"), TEXT("gore.width")).Diagnostics, NotConstant, 3));
	TestTrue(TEXT("a gore has no legs"), Compile(TEXT("Gore = true"), TEXT("gore.legs")).HasErrors());
	TestTrue(TEXT("a gore profile is not reversed"), Compile(TEXT("Gore = true, Reverse = true"), TEXT("1m")).HasErrors());
	TestTrue(TEXT("nor a corner profile too"), Compile(TEXT("Gore = true, Corner = true"), TEXT("1m")).HasErrors());
	const FDreamCityDcgResult Fine = Compile(TEXT("Gore = true"), TEXT("gore.length * (60cm / gore.width) + field.Crowd * 1m"));
	const FDreamCityGrammarIR* Profile = Fine.Find(TEXT("P"));
	TestTrue(TEXT("a gore profile reads gore.* and the city's fields"), !Fine.HasErrors() && Profile && Profile->bProfile && Profile->bGore && !Profile->bCorner);

	// A class's Gores names a gore profile, and a city says where one names what is none.
	const FDreamCityDctResult Classes = DreamCity::Dct::Compile(FString(GoreCity).Replace(TEXT("Piers = 30m; }"), TEXT("Piers = 30m; Gores = Nose; }")));
	const FDreamCityRoadClass* Free = Classes.City.Classes.FindByPredicate([](const FDreamCityRoadClass& Class) { return Class.Name == TEXT("Free"); });
	TestTrue(TEXT("Gores is a class's"), !Classes.HasErrors() && Free && Free->Gores == FName(TEXT("Nose")) && Free->GoresLine > 0);
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Gores.dct"), FString(GoreCity).Replace(TEXT("Piers = 30m; }"), TEXT("Piers = 30m; Gores = Nose; }")));
	const FDreamCityCompiledCity Missing = DreamCity::Project::CompileCity(TEXT("Cities/Gores.dct"), SmallSources(Files));
	TestTrue(TEXT("a gore profile no import holds is said"), Missing.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(TEXT("gore profile Nose"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGoreDressTest, "DreamCity.Streets.Gores.PostsStandOnAGoresMiddleAndACushionAgainstANoseTrafficDrivesAt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGoreDressTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City, /*bDressed=*/true);
	const FDreamCityLayout& Layout = Built.Layout;
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Layout);
	const TArray<FDreamCityGorePiece> Pieces = DreamCity::GorePieces(Layout, City.Definition.Classes);
	if (!TestEqual(TEXT("two gores"), Gores.Num(), 2) || !TestEqual(TEXT("a piece of each"), Pieces.Num(), 2))
	{
		return true;
	}
	for (int32 Index = 0; Index < Gores.Num(); ++Index)
	{
		const FDreamCityGore& Gore = Gores[Index];
		const FDreamCityGorePiece& Piece = Pieces[Index];
		const TCHAR* Which = Gore.bFaced ? TEXT("the exit's") : TEXT("the entry's");
		TestTrue(FString::Printf(TEXT("%s dressed first by the freeway's class"), Which), Piece.Node == Gore.Node && Layout.Network.SubEdges[Piece.First].Class == FName(TEXT("Free")));
		// Laid across it in proportion: X = 0 on its right side, the section's whole width on its left, wherever along it.
		const double Wide = Piece.Piece.Section.Width;
		for (const double Along : { Gore.Length() * 0.3, Gore.Length() * 0.8 })
		{
			const FVector2D OnRight(Piece.Piece.Bend(FTransform(FVector(0.0, Along, 0.0))).GetLocation());
			const FVector2D OnLeft(Piece.Piece.Bend(FTransform(FVector(Wide, Along, 0.0))).GetLocation());
			const double ToRight = Nearest(OnRight, Gore.Right);
			const double ToLeft = Nearest(OnLeft, Gore.Left);
			TestTrue(FString::Printf(TEXT("%s sides where the section's are, %.0f cm along (%.1f, %.1f cm off)"), Which, Along, ToRight, ToLeft), ToRight < 3.0 && ToLeft < 3.0);
		}

		const FDreamCityDressedStreet* Dressed = Built.Streets.FindByPredicate([&Gore](const FDreamCityDressedStreet& Street) { return Street.IsGore() && Street.GoreNode == Gore.Node; });
		if (!TestNotNull(FString::Printf(TEXT("%s dressed"), Which), Dressed))
		{
			continue;
		}
		const TArray<FVector> Middle = Gore.Middle();
		const auto OffMiddle = [&Middle](const FVector& At) { return Nearest(FVector2D(At), Middle); };
		const auto AlongMiddle = [&Middle](const FVector& At)
		{
			double Along = 0.0;
			Nearest(FVector2D(At), Middle, &Along);
			return Along;
		};
		int32 Posts = 0;
		int32 Cushions = 0;
		for (const FDreamCityGrammarInstance& Instance : Dressed->Output.Instances)
		{
			const FVector At = Instance.Transform.GetLocation();
			if (Instance.Slot == TEXT("Delineator"))
			{
				++Posts;
				TestTrue(FString::Printf(TEXT("%s post on its middle (%.1f cm off)"), Which, OffMiddle(At)), OffMiddle(At) < 3.0);
				TestTrue(FString::Printf(TEXT("%s post where it is 60 cm wide or more (%.0f cm along)"), Which, AlongMiddle(At)), AlongMiddle(At) >= Gore.Length() * 0.2 - 5.0);
			}
			else if (Instance.Slot == TEXT("Cushion"))
			{
				++Cushions;
				TestTrue(FString::Printf(TEXT("%s cushion on its middle (%.1f cm off)"), Which, OffMiddle(At)), OffMiddle(At) < 3.0);
				// Its face 4.5 m back from the nose's parapet, its back against it.
				const double Face = AlongMiddle(At);
				TestTrue(FString::Printf(TEXT("%s cushion against the nose (its face %.0f cm along of %.0f)"), Which, Face, Gore.Length()),
					FMath::IsNearlyEqual(Face, Gore.Length() - DreamCity::DeckParapetThickness - 450.0, 5.0));
				TestTrue(TEXT("facing back along the gore"), FVector2D::DotProduct(FVector2D(Instance.Transform.GetRotation().RotateVector(FVector::YAxisVector)), FVector2D(Middle.Last() - Middle[0]).GetSafeNormal()) > 0.99);
			}
		}
		// A post every 3 m or so from where it is 60 cm wide -- to the cushion where there is one.
		TestTrue(FString::Printf(TEXT("%s posts along it (%d)"), Which, Posts), Posts >= (Gore.bFaced ? 1 : 3));
		TestEqual(FString::Printf(TEXT("%s cushion where traffic drives at its nose"), Which), Cushions, Gore.bFaced ? 1 : 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityShortGoreDressTest, "DreamCity.Streets.Gores.AGoreTooShortForPostsStillHasItsCushion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityShortGoreDressTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityGoreTests;
	// The exit leaves at 25 degrees, as a cloverleaf's loop does: its gore is a few metres long.
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = Build(*this, City, /*bDressed=*/true, TEXT("Exit    = line((100m, 0m, 18m), (186m, -40m, 0m), Class = Ramp, Level = 1);"));
	const TArray<FDreamCityGore> Gores = DreamCity::Gores(Built.Layout);
	const FDreamCityGore* Exit = Gores.FindByPredicate([](const FDreamCityGore& Gore) { return Gore.bFaced; });
	if (!TestNotNull(TEXT("the exit's gore"), Exit))
	{
		return true;
	}
	// From where it is 60 cm wide, too short for a post and the 4.5 m cushion after it.
	const double Rest = (Exit->Length() - DreamCity::DeckParapetThickness) * (1.0 - 60.0 / Exit->Width());
	TestTrue(FString::Printf(TEXT("too short for posts before its cushion (%.0f cm)"), Rest), Rest < 550.0 && Rest > 450.0);
	const FDreamCityDressedStreet* Dressed = Built.Streets.FindByPredicate([Exit](const FDreamCityDressedStreet& Street) { return Street.IsGore() && Street.GoreNode == Exit->Node; });
	if (!TestNotNull(TEXT("dressed"), Dressed))
	{
		return true;
	}
	const TArray<FVector> Middle = Exit->Middle();
	int32 Cushions = 0;
	for (const FDreamCityGrammarInstance& Instance : Dressed->Output.Instances)
	{
		if (Instance.Slot == TEXT("Cushion"))
		{
			++Cushions;
			double Face = 0.0;
			Nearest(FVector2D(Instance.Transform.GetLocation()), Middle, &Face);
			TestTrue(FString::Printf(TEXT("against the nose (its face %.0f cm along of %.0f)"), Face, Exit->Length()),
				FMath::IsNearlyEqual(Face, Exit->Length() - DreamCity::DeckParapetThickness - 450.0, 5.0));
		}
	}
	TestEqual(TEXT("its cushion, with no posts before it"), Cushions, 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
