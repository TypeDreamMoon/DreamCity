// Copyright DreamMoon. All Rights Reserved.

// Signs of the city's dressing: a street profile's or open ground's point("sign") is written as a building's sign is -- on the
// ground a shop's door holds, as the shop's sign, its brand's word in its colour; on a lot's yard, as that lot's; anywhere
// else in the words of the district it stands by -- and is no place to go to; and a board's faces that lean keep their lean
// on the street, their words lying on them.

#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCitySettle.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityWords.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDressingSignsTests
{
	const TCHAR* const Signed = TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(6m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point(("door", "shop"))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}

// Each shop's board beside its door, its faces leaning back 12 degrees; a row of notices on posts by the frontage every 5 m or
// so, free to slide 2 m along it -- one laid where a door's way is kept clear is settled off it as a post is, its face with it;
// a sign by the kerb every 12 m or so.
profile Signed(Kit = "@dreamcity/kits/Signs")
{
    Section -> split(X) "[RightWalk][Road][LeftWalk]"
    Road(Size = road.width, Scalable) -> nil
    RightWalk(Size = road.sidewalk) -> split(X) "[Front][Notices][RightPath][Kerb]"
    LeftWalk(Size = road.sidewalk)  -> split(X) "[Kerb][LeftPath][Notices][Front]"
    RightPath(Size = 1m, Scalable) -> walk(Min = 1.5m)
    LeftPath(Size = 1m, Scalable)  -> walk(Min = 1.5m)
    Front(Size = 1.2m) -> occupy(Of = Shop, Reach = 3m) SetOut
    SetOut when scope.index == 1 && scope.size.y >= 1.2m -> Board
    SetOut -> nil
    Board -> point("sign", Size = (50cm, 70cm), Offset = (0, 0, 60cm), Facing = (0, 0.978148, 0.207912))
    Notices(Size = 60cm) -> split(Y) "[NoticeGap, Notice]*[NoticeGap]"
    NoticeGap(Size = 4m, Scalable) -> nil
    Notice(Size = 1m) -> NoticePost NoticeFace
    NoticePost -> mesh(Kit.Post, Fit = Center, Slide = 2m)
    NoticeFace -> point("sign", Size = (30cm, 40cm), Offset = (0, 0, 1.5m), Facing = (0, 1, 0))
    Kerb(Size = 1m) -> split(Y) "[KerbGap, Guide]*[KerbGap]"
    KerbGap(Size = 12m, Scalable) -> nil
    Guide(Size = 1m) -> point("sign", Size = (60cm, 1m), Offset = (0, 0, 2.5m), Facing = (0, 1, 0))
}

// A sign in each front yard.
grammar Yards(Kit = "@dreamcity/kits/Box", Yard = true)
{
    FrontYard -> point("sign", Size = (60cm, 40cm), Offset = (0, 0, 80cm))
}

brands Signs
{
    brand Lumen { Category = Cafe; Colour = "#A88452"; Font = Bold; Chain = true; }
}

// A sign is an anchor here, as the library's EastAsia has it: placed first, standing in a zone all the same.
settle Quiet
{
    Default = 0.5m;
    class "sign"   { Clear = 0; Stage = Anchor; }
    class "notice" { Stage = Filler; }
    zone Door      { Margin = 0.3m; }
    zone Territory { }
}
)DCG");

	const TCHAR* const SignsKit = TEXT(R"DCK(kit "@dreamcity/kits/Signs"
{
    Post { Size = (20cm, 20cm, 1.8m); Tags = "notice"; }
}
)DCK");

	const TCHAR* const City = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Signed.dcg";

city Signed(Seed = 11)
{
    Boundary  = rect(Size = (240m, 160m));
    Settle    = Quiet;
    Brands    = Signs;
    SignWords = ("Harbour");

    network {
        Main = line((-120m, 0m), (120m, 0m), Class = Wide);
        class Wide { Width = 10m; Sidewalk = 5m; Lanes = (1, 1); Profile = Signed; }
    }

    district Shops {
        Lots      = subdivide(Frontage = 8m .. 12m, MaxDepth = 20m, MinArea = 60m2);
        Height    = 6m;
        Grammar   = Shop;
        Yard      = Yards;
        Use       = Shop;
        Shops     = { Cafe: 1 };
        Setback   = setback(Street = 3m, Sides = 0m, Rear = 0m);
        SignWords = ("Lantern");
    }
}
)DCT");

	/** Whose ground a street's point stands on: the lot of the door that holds it, else none. */
	FDreamCityId DoorLotOf(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, const FDreamCityGrammarPoint& Point)
	{
		const FDreamCityGrammarSettle* Said = Street.Output.Settles.FindByPredicate([&Point](const FDreamCityGrammarSettle& Each) { return Each.bPoint && Each.Of == Point.Instance; });
		if (!Said || !Street.Output.Territories.IsValidIndex(Said->Territory) || Street.Output.Territories[Said->Territory].Kind != EDreamCityTerritoryKind::Door)
		{
			return FDreamCityId();
		}
		const FDreamCityId& Owner = Street.Output.Territories[Said->Territory].Owner;
		const FDreamCityConnection* Door = Layout.Connections.FindByPredicate([&Owner](const FDreamCityConnection& Each) { return Each.Id == Owner; });
		return Door ? Door->Lot : FDreamCityId();
	}

	/** How far each corner of a sign's words stands out of the plane through its point square to the way it looks, least
	 *  and most. */
	FVector2D OutOfFace(const TArray<FDreamCityLetters>& Letters, const FDreamCityGrammarPoint& Point)
	{
		const FVector At = Point.Transform.GetLocation();
		const FVector Way = Point.Transform.GetUnitAxis(EAxis::X);
		FVector2D Range(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const FDreamCityLetters& Each : Letters)
		{
			for (const FVector& Corner : Each.Corners)
			{
				const double Out = FVector::DotProduct(Corner - At, Way);
				Range.X = FMath::Min(Range.X, Out);
				Range.Y = FMath::Max(Range.Y, Out);
			}
		}
		return Range;
	}
}

using namespace DreamCityDressingSignsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDressingSignsTest, "DreamCity.Signs.Dressing.AStreetsAndAYardsSignsAreWrittenAsTheirLotsOrTheirDistrictsAndAreNoPlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDressingSignsTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Signed.dcg"), Signed);
	Files.Texts.Add(TEXT("Lib/kits/Signs.dck"), SignsKit);
	Files.Texts.Add(TEXT("Cities/Signed.dct"), City);
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Signed.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (Compiled.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const FDreamCityLayout& Layout = Built.Layout;
	const TArray<FDreamCitySignWords> SignWords = DreamCity::Project::SignWordsOf(Compiled, Layout);
	const TArray<FDreamCityBrand> Brands = DreamCity::Project::BrandsOf(Compiled);

	// A notice laid where a door's way is kept clear is settled off it as its post is: its face makes it no anchor, which would
	// stand in the zone all the same.
	TestTrue(FString::Printf(TEXT("the notices in doors' ways are moved or left out (%d moved, %d left out of a zone)"), Built.Settled.Moved,
		Built.Settled.LeftFor(EDreamCitySettleReason::Zone)), Built.Settled.Moved + Built.Settled.LeftFor(EDreamCitySettleReason::Zone) > 0);
	TestEqual(TEXT("and none stands in a zone as an anchor does"), Built.Settled.InZone.Num(), 0);

	// Each sign of the dressing, by where it stands: on a shop's ground, by the kerb, in a yard.
	int32 Held = 0;
	int32 Boards = 0;
	int32 HeldAsTheShop = 0;
	int32 Free = 0;
	int32 FreeInTheDistrict = 0;
	int32 Yards = 0;
	int32 YardsAsTheLot = 0;
	TSet<FString> HeldWords;
	TSet<FString> FreeWords;
	TSet<FString> YardWords;
	const FDreamCityId Shops = DreamCity::DistrictId(Layout.City, TEXT("Shops"));
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (!Point.Tags.Contains(DreamCity::Grammar::SignTag))
			{
				continue;
			}
			const FDreamCityLot Lot = DreamCity::DressingSignLot(Layout, Street, Point);
			TArray<DreamCity::Words::FWord> Own;
			DreamCity::SignWordsOf(Lot, MakeArrayView(&Point, 1), DreamCity::SignWordsFor(SignWords, Lot), Brands, Own);
			const FString Text = Own.IsEmpty() ? FString() : Own[0].Text;
			// A lot's own word: its brand's where it has one -- no two shops beside each other share one -- else its district's.
			const bool bOwnWord = Text == (DreamCity::Brands::BrandOf(Lot, Brands) ? TEXT("Lumen") : TEXT("Lantern"));
			if (Street.IsGround())
			{
				++Yards;
				YardsAsTheLot += Lot.Id == Street.Lot && bOwnWord ? 1 : 0;
				YardWords.Add(Text);
				continue;
			}
			const FDreamCityId Door = DoorLotOf(Layout, Street, Point);
			if (Door.IsValid())
			{
				++Held;
				Boards += Point.Rule == TEXT("Board") ? 1 : 0;
				HeldAsTheShop += Lot.Id == Door && bOwnWord ? 1 : 0;
				HeldWords.Add(Text);
			}
			else
			{
				++Free;
				FreeInTheDistrict += Lot.District == Shops && !DreamCity::Brands::BrandOf(Lot, Brands) ? 1 : 0;
				FreeWords.Add(Text);
			}
		}
	}
	if (!TestTrue(FString::Printf(TEXT("signs on shops' ground (%d), by the kerb (%d) and in yards (%d)"), Held, Free, Yards), Held > 2 && Free > 2 && Yards > 2))
	{
		return false;
	}
	TestEqual(TEXT("a sign on a shop's ground is the shop's, its own word"), HeldAsTheShop, Held);
	TestEqual(TEXT("a yard's sign is its lot's, its own word"), YardsAsTheLot, Yards);
	TestEqual(TEXT("a sign of no lot's stands in the district by it, of no brand"), FreeInTheDistrict, Free);
	TestTrue(TEXT("the shops' ground and the yards write the brand where their shops are of it"), HeldWords.Contains(TEXT("Lumen")) && YardWords.Contains(TEXT("Lumen"))
		&& !HeldWords.Contains(TEXT("Harbour")) && !YardWords.Contains(TEXT("Harbour")));
	TestTrue(TEXT("by the kerb, the district's words, not the city's"), FreeWords.Num() == 1 && FreeWords.Contains(TEXT("Lantern")));
	// What the atlas of words is drawn of holds them: the brand's in its face, the district's in the city's.
	TArray<DreamCity::Words::FWord> Atlas;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		DreamCity::DressingSignWordsOf(Layout, Street, SignWords, Brands, Atlas);
	}
	TestTrue(TEXT("the atlas is drawn of the brand's word in its face"), Atlas.ContainsByPredicate([&Brands](const DreamCity::Words::FWord& Word)
	{
		return Word.Text == TEXT("Lumen") && Word.Font == DreamCity::Brands::FaceOf(Brands[0]);
	}));
	TestTrue(TEXT("and of the district's"), Atlas.ContainsByPredicate([](const DreamCity::Words::FWord& Word) { return Word.Text == TEXT("Lantern"); }));
	TestTrue(TEXT("built, the atlas lays them"), Built.Words.Cells.ContainsByPredicate([](const FDreamCityWordCell& Cell) { return Cell.Text == TEXT("Lumen"); })
		&& Built.Words.Cells.ContainsByPredicate([](const FDreamCityWordCell& Cell) { return Cell.Text == TEXT("Lantern"); }));

	// Baked: written, the shops' in their brand's colour, the kerb's in the white neon; and none of them a place to go to.
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });
	const FColor Lumen = FLinearColor::FromSRGBColor(FColor(0xA8, 0x84, 0x52)).ToFColor(false);
	const auto SameColour = [](const FColor& A, const FColor& B) { return A.R == B.R && A.G == B.G && A.B == B.B; };
	const auto Written = [&Data](const TCHAR* Material, TFunctionRef<bool(const FColor&)> Colour)
	{
		return Data->Surfaces.ContainsByPredicate([&](const FDreamCitySurfaceMesh& Surface)
		{
			return Surface.Kind == EDreamCitySurfaceKind::StreetPiece && Surface.Material == Material && !Surface.Indices.IsEmpty()
				&& Surface.Colors.ContainsByPredicate([&](const FColor& Each) { return Colour(Each); });
		});
	};
	TestTrue(TEXT("the brand's signs are written in its colour"), Written(DreamCity::BrandLettersMaterial, [&](const FColor& Each) { return SameColour(Each, Lumen); }));
	TestTrue(TEXT("and the district's in the white neon"), Written(DreamCity::SignLettersMaterial, [](const FColor&) { return true; }));
	TestFalse(TEXT("no sign is kept as a place"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::Grammar::SignTag); }));
	TestTrue(TEXT("the doors still are"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Door); }));

	// A board's faces lean, and its words lie on them: every corner as far out of the face as the words stand off a sign.
	int32 Leaning = 0;
	int32 Lying = 0;
	int32 Upright = 0;
	int32 StandingLevel = 0;
	double Worst = 0.0;
	FString First;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (!Point.Tags.Contains(DreamCity::Grammar::SignTag) || Street.IsGround())
			{
				continue;
			}
			const FVector Way = Point.Transform.GetUnitAxis(EAxis::X);
			if (!Point.bLeans)
			{
				++Upright;
				StandingLevel += Way.Z == 0.0 ? 1 : 0;
				continue;
			}
			++Leaning;
			const FDreamCityLot Lot = DreamCity::DressingSignLot(Layout, Street, Point);
			const TArray<FDreamCityLetters> Letters = DreamCity::LetterSigns(Lot, MakeArrayView(&Point, 1), DreamCity::SignWordsFor(SignWords, Lot), Brands);
			const FVector2D Out = OutOfFace(Letters, Point);
			const double Off = FMath::Max(FMath::Abs(Out.X - DreamCity::Lettering::SignWordsLift), FMath::Abs(Out.Y - DreamCity::Lettering::SignWordsLift));
			Worst = FMath::Max(Worst, Off);
			const bool bLying = !Letters.IsEmpty() && FMath::IsNearlyEqual(Way.Z, 0.207912, 1e-3) && Off < 0.05;
			Lying += bLying ? 1 : 0;
			if (!bLying && First.IsEmpty())
			{
				First = FString::Printf(TEXT("%d letters, looking up %.4f, %.3f cm off"), Letters.Num(), Way.Z, Off);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("each board's faces lean (%d of %d), and no other's"), Leaning, Boards), Boards > 2 && Leaning == Boards);
	TestTrue(FString::Printf(TEXT("every other's, which look level, stand level (%d of %d)"), StandingLevel, Upright), Upright > 2 && StandingLevel == Upright);
	TestEqual(FString::Printf(TEXT("and their words lie on them (at worst %.3f cm off; %s)"), Worst, *First), Lying, Leaning);
	return true;
}

#endif
