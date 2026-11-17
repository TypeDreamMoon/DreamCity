// Copyright DreamMoon. All Rights Reserved.

// A city's fields: declared in its .dct as amounts or numbered kinds, given by road classes and districts, painted over by
// a hand -- an amount blended with what the city gives, a painted 0 kept, a kind never blended, rubbed out back to the
// city's -- and read by street profiles as field.<Name> where they lay each piece.

#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFields.h"
#include "DreamCityLayout.h"
#include "DreamCityPaint.h"
#include "DreamCityStreetProfiles.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFieldTests
{
	/** Posts along every sidewalk, each what the fields make it where it stands: a kerb stone where the road is damaged, a
	 *  lamp on gravel, a bollard on grass, nothing where there is no shoulder. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Marked(Kit = "@test/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Post(Size = 40cm) when field.Damage > 0.5 -> mesh(Kit.Kerb, Fit = Center, Place = 0.5)
    Post when field.Shoulder == 2 -> mesh(Kit.Lamp, Fit = Center, Place = 0.5)
    Post when field.Shoulder == 1 -> mesh(Kit.Bollard, Fit = Center, Place = 0.5)
    Post -> nil
}

profile Unknown(Kit = "@test/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) when field.Missing.max > 0 -> nil
    Walk -> mesh(Kit.Bollard, Fit = Center, Place = 0.5)
}
)DCG");

	const TCHAR* const Town = TEXT(R"DCT(
city Fielded(Seed = 5)
{
    field Damage = amount();
    field Shoulder = kinds(None = 0, Grass = 1, Gravel = 2, Default = None);
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));
    network {
        Main  = line((-10m, 100m), (310m, 100m), Class = Avenue);
        Cross = line((150m, -10m), (150m, 210m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = 2; Corner = 6m; Profile = Marked; Shoulder = Gravel; }
        class Lane   { Width = 6m; Sidewalk = 2m; Profile = Marked; }
    }
    district All { Fill = grid(Cell = (70m, 50m), Class = Lane); Shoulder = Grass; }
}
)DCT");

	FDreamCityKit StreetKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Street");
		Kit.AddSlot(TEXT("Lamp"), FVector(40, 40, 600));
		Kit.AddSlot(TEXT("Bollard"), FVector(30, 30, 90));
		Kit.AddSlot(TEXT("Kerb"), FVector(40, 40, 20));
		return Kit;
	}

	/** Paints the cells from Low to High, inclusive, of a layer to Value. */
	void PaintCells(FDreamCityPaintLayer& Layer, const FIntPoint& Low, const FIntPoint& High, const uint8 Value)
	{
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				Layer.Cells.Add(FIntPoint(X, Y), Value);
			}
		}
	}

	bool HasErrors(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		return Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error; });
	}
}

using namespace DreamCityFieldTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFieldPaintTest, "DreamCity.Streets.Fields.PaintedAmountsAndKindsAreOverWhatTheCityGives",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFieldPaintTest::RunTest(const FString& Parameters)
{
	FDreamCityPaint Paint;
	Paint.CellSize = 500.0;
	FDreamCityPaintLayer& Amount = Paint.Layers.AddDefaulted_GetRef();
	Amount.Name = TEXT("Damage");
	Amount.Kind = EDreamCityPaintKind::Amount;
	FDreamCityPaintLayer& Kind = Paint.Layers.AddDefaulted_GetRef();
	Kind.Name = TEXT("Shoulder");
	Kind.Kind = EDreamCityPaintKind::Kind;

	// An amount painted to 0 is 0, whatever the city gives; past the paint, the city's own; between, blended.
	TestTrue(TEXT("painting an amount changes cells"), Paint.Set(0, FVector2D(2500.0, 2500.0), 1200.0, 0.0, 1.0));
	TestEqual(TEXT("a painted 0 is kept"), Paint.Layers[0].Cells.FindRef(FIntPoint(5, 5)), uint8(0));
	TestTrue(TEXT("and the cell is painted"), Paint.Layers[0].Cells.Contains(FIntPoint(5, 5)));
	TestEqual(TEXT("in the paint, what was painted"), Paint.Amount(0, FVector2D(2750.0, 2750.0), 0.8), 0.0, 1e-9);
	TestEqual(TEXT("past it, what the city gives"), Paint.Amount(0, FVector2D(20000.0, 20000.0), 0.8), 0.8, 1e-9);
	// Halfway between the centre of the last cell painted, (6, 5), and the first not, (7, 5).
	const double Edge = Paint.Amount(0, FVector2D(3500.0, 2750.0), 0.8);
	TestEqual(TEXT("at its edge, halfway"), Edge, 0.4, 1e-9);
	// A softer dab blends what is painted towards the value: cell (5, 5) is halfway out to its edge.
	Paint.Set(0, FVector2D(2950.0, 2750.0), 400.0, 1.0, 0.0);
	const uint8 Blended = Paint.Layers[0].Cells.FindRef(FIntPoint(5, 5));
	TestTrue(FString::Printf(TEXT("a soft dab goes part of the way (%d)"), Blended), Blended > 0 && Blended < 255);
	// Rubbed out, the city's own shows again.
	TestTrue(TEXT("rubbing out changes cells"), Paint.Set(0, FVector2D(2500.0, 2500.0), 3000.0, 0.0, 1.0, true));
	TestTrue(TEXT("no cell is left painted"), Paint.Layers[0].Cells.IsEmpty());
	TestEqual(TEXT("and the city's own is read"), Paint.Amount(0, FVector2D(2750.0, 2750.0), 0.8), 0.8, 1e-9);

	// A kind is the number of the cell, never blended; a cell not painted has none.
	Paint.Set(1, FVector2D(2500.0, 2500.0), 800.0, 2.0, 0.0);
	int32 Number = INDEX_NONE;
	TestTrue(TEXT("a painted kind"), Paint.KindAt(1, FVector2D(2600.0, 2600.0), Number) && Number == 2);
	TestFalse(TEXT("no kind where it is not painted"), Paint.KindAt(1, FVector2D(20000.0, 20000.0), Number));
	Paint.Set(1, FVector2D(2500.0, 2500.0), 800.0, 0.0, 0.0);
	TestTrue(TEXT("a kind numbered 0 painted is a kind"), Paint.KindAt(1, FVector2D(2600.0, 2600.0), Number) && Number == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFieldDeclarationsTest, "DreamCity.Streets.Fields.TheDctDeclaresFieldsAndClassesAndDistrictsGiveThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFieldDeclarationsTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Town);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()) || !TestEqual(TEXT("two fields"), Compiled.City.Fields.Num(), 2))
	{
		return false;
	}
	const FDreamCityFieldDefinition& Damage = Compiled.City.Fields[0];
	const FDreamCityFieldDefinition& Shoulder = Compiled.City.Fields[1];
	TestTrue(TEXT("an amount, 0 by default"), Damage.Name == TEXT("Damage") && !Damage.bKinds && Damage.Default == 0.0);
	TestTrue(TEXT("kinds, each its number"), Shoulder.bKinds && Shoulder.Kinds.FindRef(TEXT("Grass")) == 1 && Shoulder.Kinds.FindRef(TEXT("Gravel")) == 2);
	TestEqual(TEXT("its default the one it names"), Shoulder.Default, 0.0);
	const FDreamCityRoadClass* Avenue = Compiled.City.Classes.FindByPredicate([](const FDreamCityRoadClass& Each) { return Each.Name == TEXT("Avenue"); });
	TestTrue(TEXT("a class gives a kind by name"), Avenue && Avenue->Fields.FindRef(TEXT("Shoulder")) == 2.0);
	TestTrue(TEXT("a district gives one"), !Compiled.City.Districts.IsEmpty() && Compiled.City.Districts[0].Fields.FindRef(TEXT("Shoulder")) == 1.0);

	// What is wrong is said.
	const auto Fails = [this](const TCHAR* Field, const TCHAR* Given, const TCHAR* What)
	{
		const FString Source = FString::Printf(TEXT(R"DCT(
city Wrong(Seed = 1)
{
    %s
    Boundary = rect(Size = (100m, 100m), Center = (50m, 50m));
    network { Main = line((-10m, 50m), (110m, 50m), Class = Avenue); class Avenue { Width = 10m; %s } }
    district All { Fill = none; }
}
)DCT"), Field, Given);
		TestTrue(What, HasErrors(DreamCity::Dct::Compile(Source).Diagnostics));
	};
	Fails(TEXT("field Shoulder = kinds(None = 0, Grass = 0);"), TEXT(""), TEXT("two kinds numbered alike"));
	Fails(TEXT("field Shoulder = kinds(None = 0, Grass = 1, Default = Sand);"), TEXT(""), TEXT("a default that is no kind"));
	Fails(TEXT("field Shoulder = kinds(None = 0, Grass = 1);"), TEXT("Shoulder = Sand;"), TEXT("a class giving no kind of the field"));
	Fails(TEXT("field Damage = amount();"), TEXT("Damage = 1.5;"), TEXT("an amount past 1"));
	Fails(TEXT("field Damage = amount(Default = 2);"), TEXT(""), TEXT("a default past 1"));
	Fails(TEXT("field Width = amount();"), TEXT(""), TEXT("a field named as a class's value"));
	Fails(TEXT("field Damage = noise();"), TEXT(""), TEXT("a field that is neither amount() nor kinds()"));
	Fails(TEXT(""), TEXT("Damage = 0.5;"), TEXT("a class giving a field the city does not declare"));

	// Profiles read fields, and so does a building's grammar, as its lot has them (DreamCity.Grammar.Fields); a const cannot.
	const FDreamCityDcgResult Grammar = DreamCity::Dcg::Compile(TEXT(R"DCG(grammar Plain(Kit = "@test/kits/Street")
{
    Lot when field.Damage > 0 -> nil
    Lot -> nil
}
)DCG"), TEXT("Plain.dcg"));
	TestFalse(TEXT("a grammar reads a field"), HasErrors(Grammar.Diagnostics));
	const FDreamCityDcgResult Const = DreamCity::Dcg::Compile(TEXT(R"DCG(grammar Fixed(Kit = "@test/kits/Street")
{
    const Worn = field.Damage;
    Lot -> nil
}
)DCG"), TEXT("Fixed.dcg"));
	TestTrue(TEXT("a const does not"), HasErrors(Const.Diagnostics));
	const FDreamCityDcgResult Profile = DreamCity::Dcg::Compile(Profiles, TEXT("Profiles.dcg"));
	TestFalse(TEXT("a profile can, and its most or least along a scope"), HasErrors(Profile.Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFieldDressingTest, "DreamCity.Streets.Fields.ProfilesReadTheFieldsWhereTheyLayEachPiece",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFieldDressingTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Town);
	const FDreamCityDcgResult Grammars = DreamCity::Dcg::Compile(Profiles, TEXT("Profiles.dcg"));
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors() || Grammars.HasErrors()))
	{
		return false;
	}
	FDreamCityDefinition Definition = Compiled.City;
	// Damage painted over Main from 20 m to 60 m, and no shoulder at all from 220 m to 260 m.
	Definition.Paint.CellSize = 500.0;
	FDreamCityPaintLayer& Damage = Definition.Paint.Layers.AddDefaulted_GetRef();
	Damage.Name = TEXT("Damage");
	Damage.Kind = EDreamCityPaintKind::Amount;
	PaintCells(Damage, FIntPoint(4, 18), FIntPoint(11, 21), 255);
	FDreamCityPaintLayer& Shoulder = Definition.Paint.Layers.AddDefaulted_GetRef();
	Shoulder.Name = TEXT("Shoulder");
	Shoulder.Kind = EDreamCityPaintKind::Kind;
	PaintCells(Shoulder, FIntPoint(44, 18), FIntPoint(51, 21), 0);
	const FBox2D Damaged(FVector2D(2000.0, 9000.0), FVector2D(6000.0, 11000.0));
	const FBox2D Bare(FVector2D(22000.0, 9000.0), FVector2D(26000.0, 11000.0));

	const FDreamCityLayout Layout = DreamCity::BuildCity(Definition);
	const FDreamCityFields Fields(Definition, Layout);
	const FDreamCityKit Kit = StreetKit();
	FDreamCityExpandOptions Options;
	Options.Fields = &Fields;
	const auto ProfileOf = [&Grammars](const FName Profile) { return Grammars.Find(Profile); };
	const auto KitOf = [&Kit](const FString& Name) { return Name == Kit.Name ? &Kit : nullptr; };
	const TArray<FDreamCityDressedStreet> Streets = DreamCity::DressStreets(Layout, Definition.Classes, ProfileOf, KitOf, Options);

	int32 Lamps = 0;
	int32 Bollards = 0;
	int32 Kerbs = 0;
	int32 Wrong = 0;
	for (const FDreamCityDressedStreet& Street : Streets)
	{
		const bool bAvenue = Layout.Network.SubEdges[Street.SubEdge].Class == TEXT("Avenue");
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			const FVector2D At(Piece.Transform.GetLocation());
			const bool bDamaged = Damaged.ExpandBy(-500.0).IsInside(At);
			const bool bNearDamage = Damaged.ExpandBy(500.0).IsInside(At);
			const bool bBare = Bare.IsInside(At);
			Lamps += Piece.Slot == TEXT("Lamp") ? 1 : 0;
			Bollards += Piece.Slot == TEXT("Bollard") ? 1 : 0;
			Kerbs += Piece.Slot == TEXT("Kerb") ? 1 : 0;
			// Painted over: damaged where it was painted, nothing where no shoulder was. Elsewhere, the class's for an
			// avenue, the district's for a lane.
			if (bBare || (bDamaged && Piece.Slot != TEXT("Kerb")) || (!bNearDamage && Piece.Slot == TEXT("Kerb"))
				|| (!bNearDamage && Piece.Slot != (bAvenue ? TEXT("Lamp") : TEXT("Bollard"))))
			{
				++Wrong;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("lamps along the avenues (%d), bollards along the lanes (%d), kerbs where it was damaged (%d)"), Lamps, Bollards, Kerbs), Lamps > 10 && Bollards > 10 && Kerbs > 0);
	TestEqual(TEXT("each what the fields make it where it stands"), Wrong, 0);

	// A field the city does not declare reads 0, said where the profile reads it.
	const TArray<FDreamCityDressedStreet> Unknown = DreamCity::DressStreets(Layout, Definition.Classes, [&Grammars](const FName) { return Grammars.Find(TEXT("Unknown")); }, KitOf, Options);
	TestTrue(TEXT("a field the city does not have is said"), Unknown.ContainsByPredicate([](const FDreamCityDressedStreet& Street)
	{
		return Street.Output.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCG5052"); });
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
