// Copyright DreamMoon. All Rights Reserved.

// The library's advertisements (NY_Tower.dcg, Streets.dcg's Street and BusStop) on a town of towers north of its main street
// and shops south of it, a bus along a park: as its field Advertising lets them -- a city with no such field none, its shelters'
// screens screens alone, and nothing said of it; General, two posters on the ground floor of each tower with no shops, a column
// of four on each side of a street of shops, and each face of a shelter's lightboxes an ad's and a screen both; Showcase, over
// the towers' district, a billboard on each corner tower's roof; Strict, none of them.

#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLot.h"
#include "DreamCityProject.h"
#include "Engine/Texture2D.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryAdvertsTests
{
	const TCHAR* const Shops = TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point(("door", "shop"))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");

	/** The town, its field Advertising as Field declares it -- none for none -- the towers' district saying Towers of it. */
	FDreamCityBuiltCity Build(FAutomationTestBase& Test, const TCHAR* Field, const TCHAR* Towers)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("grammars/NY_Tower.dcg"), TEXT("kits/Street.dck"), TEXT("kits/Tower.dck") })
		{
			FString Read;
			Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
			Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
		}
		Files.Texts.Add(TEXT("Lib/grammars/Shops.dcg"), Shops);
		Files.Texts.Add(TEXT("Cities/Posted.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";
import "@dreamcity/grammars/NY_Tower.dcg";
import "@dreamcity/grammars/Shops.dcg";

city Posted(Seed = 31)
{
    Settle   = NYC;
    %s
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));

    network {
        Main  = line((-150m, 0m), (150m, 0m), Class = Shops);
        North = line((-150m, 70m), (150m, 70m), Class = Shops);
        South = line((-150m, -70m), (150m, -70m), Class = Shops);
        West  = line((-60m, -100m), (-60m, 100m), Class = Shops);
        East  = line((60m, -100m), (60m, 100m), Class = Shops);
        class Shops { Width = 12m; Sidewalk = 6m; Lanes = (1, 1); Crossing = 3m; Corner = 6m; Profile = Street; }
        transit {
            bus Shuttle {
                Vehicles = 1;
                Stop = BusStop;
                stop West = (-30m, -78m);
                stop East = (30m, -78m);
            }
        }
    }

    area Uptown = rect(Size = (300m, 70m), Center = (0m, 35m));
    area Green = rect(Size = (300m, 30m), Center = (0m, -85m));
    district Park {
        Where   = inside(Green);
        Fill    = none;
        Reserve = { Park: 100%% };
    }
    district Towers {
        Where  = inside(Uptown);
        Fill   = none;
        Lots   = subdivide(Frontage = 16m .. 22m, MaxDepth = 30m);
        Height = 30m .. 40m;
        Grammar = NY_Tower;
        %s
    }
    district Shops {
        Where   = else;
        Fill    = none;
        Lots    = subdivide(Frontage = 6m .. 9m, MaxDepth = 24m);
        Height  = 7m .. 12m;
        Grammar = Shop;
    }
}
)DCT"), Field, Towers));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Posted.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City.HasErrors() ? FDreamCityBuiltCity() : DreamCity::Project::BuildCity(City);
	}

	/** What a town built with: its towers' posters and billboards and their faces, its streets' columns and theirs. */
	struct FCount
	{
		int32 PosterWalls = 0;
		int32 Posters = 0;
		int32 PostersOnShops = 0;
		int32 Boards = 0;
		int32 BoardFaces = 0;
		int32 BoardsOffCorners = 0;
		int32 CornerTowers = 0;
		int32 Columns = 0;
		int32 ColumnFaces = 0;
		int32 Screens = 0;
		int32 AdScreens = 0;
		int32 ColumnsNotFourFaced = 0;
		int32 Advertising = 0;
		int32 Unsaid = 0;
	};

	FCount Count(const FDreamCityBuiltCity& Built)
	{
		FCount Out;
		const auto Said = [&Out](const TArray<FDreamCityDiagnostic>& Diagnostics)
		{
			for (const FDreamCityDiagnostic& Each : Diagnostics)
			{
				Out.Unsaid += Each.Code == DreamCity::GrammarCodes::MissingField || Each.Code == DreamCity::GrammarCodes::MissingLotValue ? 1 : 0;
			}
		};
		Said(Built.Diagnostics);
		for (int32 Index = 0; Index < Built.Buildings.Num() && Index < Built.Layout.Lots.Num(); ++Index)
		{
			const FDreamCityGrammarOutput& Output = Built.Buildings[Index];
			const FDreamCityLot& Lot = Built.Layout.Lots[Index];
			Said(Output.Diagnostics);
			Out.Advertising += Lot.Values.Contains(DreamCity::LotValues::Advertising) ? 1 : 0;
			const bool bCorner = DreamCity::Grammar::LotValuesOf(Lot).FindRef(TEXT("corner")) > 0;
			Out.CornerTowers += bCorner && Lot.Grammar == TEXT("NY_Tower") ? 1 : 0;
			const bool bShops = Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0;
			for (const FDreamCityGrammarInstance& Piece : Output.Instances)
			{
				if (Piece.Slot == TEXT("L00_Posters"))
				{
					++Out.PosterWalls;
					Out.PostersOnShops += bShops ? 1 : 0;
				}
				if (Piece.Slot == TEXT("AdBillboard"))
				{
					++Out.Boards;
					Out.BoardsOffCorners += bCorner ? 0 : 1;
				}
			}
			for (const FDreamCityGrammarPoint& Point : Output.Points)
			{
				if (!Point.Tags.Contains(TEXT("ad")))
				{
					continue;
				}
				if (Point.Size.Equals(FVector2D(101.6, 152.4), 0.01) && Point.Lit == EDreamCityAdLit::None)
				{
					++Out.Posters;
				}
				else if (Point.Size.Equals(FVector2D(610.0, 305.0), 0.01) && Point.Lit == EDreamCityAdLit::Front)
				{
					++Out.BoardFaces;
				}
			}
		}
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			Said(Street.Output.Diagnostics);
			TArray<FVector> Faces;
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				// A shelter's lightboxes: each face a screen, and where the city lets it advertise an ad's lit from behind too.
				if (Point.Tags.Contains(TEXT("screen")))
				{
					++Out.Screens;
					Out.AdScreens += Point.Tags.Contains(TEXT("ad")) && Point.Lit == EDreamCityAdLit::Back && Point.Size.Y == 198.0 ? 1 : 0;
				}
				if (Point.Tags.Contains(TEXT("ad")) && Point.Size.Equals(FVector2D(101.6, 152.4), 0.01) && Point.Lit == EDreamCityAdLit::Front)
				{
					Faces.Add(Point.Transform.GetLocation());
				}
			}
			Out.ColumnFaces += Faces.Num();
			for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
			{
				if (Piece.Slot != TEXT("AdColumn"))
				{
					continue;
				}
				++Out.Columns;
				// Its four faces, 58 cm from its middle, 1.425 m over its foot.
				const FVector Foot = Piece.Transform.GetLocation();
				int32 Own = 0;
				for (const FVector& Face : Faces)
				{
					Own += FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Face), FVector2D(Foot)), 58.0, 1.0) && FMath::IsNearlyEqual(Face.Z - Foot.Z, 142.5, 1.0) ? 1 : 0;
				}
				Out.ColumnsNotFourFaced += Own == 4 ? 0 : 1;
			}
		}
		return Out;
	}
}

using namespace DreamCityLibraryAdvertsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryAdvertsTest, "DreamCity.Library.Adverts.TowersStreetsAndSheltersAdvertiseAsTheirCityLetsThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryAdvertsTest::RunTest(const FString& Parameters)
{
	const auto Field = [](const TCHAR* Default)
	{
		return FString::Printf(TEXT("field Advertising = kinds(None = 0, Strict = 1, General = 2, Showcase = 3, Default = %s);"), Default);
	};

	// A city that says nothing of it: no advertisement, and nothing said of a field it has not.
	const FCount Silent = Count(Build(*this, TEXT(""), TEXT("")));
	TestTrue(FString::Printf(TEXT("no field, no posters, billboards or lots let advertise (%d, %d, %d)"), Silent.PosterWalls, Silent.Boards, Silent.Advertising),
		Silent.PosterWalls == 0 && Silent.Posters == 0 && Silent.Boards == 0 && Silent.BoardFaces == 0 && Silent.Advertising == 0);
	TestEqual(TEXT("and nothing said of it"), Silent.Unsaid, 0);
	TestTrue(FString::Printf(TEXT("its shelters' screens (%d) screens alone (%d an ad's), and no columns (%d)"), Silent.Screens, Silent.AdScreens, Silent.Columns),
		Silent.Screens >= 8 && Silent.AdScreens == 0 && Silent.Columns == 0);

	// General, the towers' district Showcase.
	const FCount Shown = Count(Build(*this, *Field(TEXT("General")), TEXT("Advertising = Showcase;")));
	TestEqual(TEXT("nothing said of the field"), Shown.Unsaid, 0);
	TestTrue(FString::Printf(TEXT("every lot let advertise (%d)"), Shown.Advertising), Shown.Advertising > 20);
	TestTrue(FString::Printf(TEXT("towers' poster walls (%d), none on a shop's lot (%d), each two posters (%d)"), Shown.PosterWalls, Shown.PostersOnShops, Shown.Posters),
		Shown.PosterWalls > 4 && Shown.PostersOnShops == 0 && Shown.Posters == 2 * Shown.PosterWalls);
	TestTrue(FString::Printf(TEXT("billboards (%d) on the corner towers (%d) alone (%d off them), each its lit face (%d)"), Shown.Boards, Shown.CornerTowers,
		Shown.BoardsOffCorners, Shown.BoardFaces), Shown.Boards > 0 && Shown.Boards <= Shown.CornerTowers && Shown.BoardsOffCorners == 0 && Shown.BoardFaces == Shown.Boards);
	TestTrue(FString::Printf(TEXT("columns on the shop streets (%d), each with its four lit faces (%d faces, %d not four)"), Shown.Columns, Shown.ColumnFaces,
		Shown.ColumnsNotFourFaced), Shown.Columns > 0 && Shown.ColumnsNotFourFaced == 0 && Shown.ColumnFaces == 4 * Shown.Columns);
	TestTrue(FString::Printf(TEXT("each face of the shelters' lightboxes (%d) an ad's and a screen both (%d)"), Shown.Screens, Shown.AdScreens),
		Shown.Screens >= 8 && Shown.AdScreens == Shown.Screens);

	// General all over: posters and columns, no billboards.
	const FCount General = Count(Build(*this, *Field(TEXT("General")), TEXT("")));
	TestTrue(FString::Printf(TEXT("General, posters (%d) and columns (%d) but no billboard (%d)"), General.PosterWalls, General.Columns, General.Boards),
		General.PosterWalls == Shown.PosterWalls && General.Columns == Shown.Columns && General.Boards == 0);

	// Strict: none of it.
	const FCount Strict = Count(Build(*this, *Field(TEXT("Strict")), TEXT("")));
	TestTrue(FString::Printf(TEXT("Strict, no posters (%d), billboards (%d) or columns (%d)"), Strict.PosterWalls, Strict.Boards, Strict.Columns),
		Strict.PosterWalls == 0 && Strict.Posters == 0 && Strict.Boards == 0 && Strict.Columns == 0 && Strict.ColumnFaces == 0);
	TestTrue(FString::Printf(TEXT("Strict, the shelters' screens (%d) screens alone (%d an ad's)"), Strict.Screens, Strict.AdScreens), Strict.Screens >= 8 && Strict.AdScreens == 0);
	TestEqual(TEXT("and nothing said"), Strict.Unsaid, 0);

	// The island's corner towers, whose roofs are not all their boxes: each billboard with its face, and every face with its
	// board.
	const FDreamCityCompiledCity Island = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	if (!TestFalse(TEXT("the island compiles"), Island.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Island);
	int32 Boards = 0;
	int32 Unmatched = 0;
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		const int32 Faces = Building.Points.FilterByPredicate([](const FDreamCityGrammarPoint& Point)
		{
			return Point.Tags.Contains(TEXT("ad")) && Point.Size.Equals(FVector2D(610.0, 305.0), 0.01);
		}).Num();
		const int32 Standing = Building.Instances.FilterByPredicate([](const FDreamCityGrammarInstance& Piece) { return Piece.Slot == TEXT("AdBillboard"); }).Num();
		Boards += Standing;
		Unmatched += Faces == Standing ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the island's billboards (%d), each with its face and every face with its board (%d towers not)"), Boards, Unmatched),
		Boards > 0 && Unmatched == 0);

	// The library's sample table: its atlas and the materials its pictures are drawn in, and on the island, which names it,
	// a picture on every face.
	TestNotNull(TEXT("the library's sample atlas"), LoadObject<UTexture2D>(nullptr, TEXT("/DreamCity/Ads/T_Ads_Town.T_Ads_Town")));
	for (const TCHAR* Look : { TEXT("Paper"), TEXT("Back"), TEXT("Front") })
	{
		TestNotNull(FString::Printf(TEXT("and its %s material"), Look),
			LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/DreamCity/Ads/MI_Ads_Town_%s.MI_Ads_Town_%s"), Look, Look)));
	}
	TestFalse(TEXT("every face on the island a picture of it"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::DctCodes::NoAdvert || Each.Code == DreamCity::DctCodes::AdvertsNotFound || Each.Code == DreamCity::DctCodes::AdvertOfNoBrand;
	}) || Island.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::DctCodes::AdvertsNotFound || Each.Code == DreamCity::DctCodes::AdvertOfNoBrand;
	}));
	return true;
}

#endif
