// Copyright DreamMoon. All Rights Reserved.

// A city's shops and their brands (DreamCity::Brands): a brands table read and its mistakes said; each shop along a side of a
// street of another brand than the one before it, a chain no more often than its limit, the signs of a side along one band;
// and a brand's signs written with its word, in its face and its colour, alike baked and grown again at run time.

#include "Algo/AnyOf.h"
#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityRandom.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBrandsTests
{
	/** Four brands, one of them writing Japanese. */
	const FString Table = FString(TEXT("brands Town\n{\n"))
		+ TEXT("    brand Lumen    { Category = Cafe; Colour = \"#A88452\"; Font = Bold; Chain = true; Limit = CafeChain; }\n")
		+ TEXT("    brand Corner   { Word = \"Corner Cup\"; Category = Cafe; Colour = \"#6F8A74\"; Font = Light; }\n")
		+ TEXT("    brand Hana     { Word = \"\u82B1\u30CE\u706F\"; Category = Florist; Colour = \"#A07A86\"; Font = CJK; }\n")
		+ TEXT("    brand Nightly  { Category = Convenience; Colour = \"#4E7FA0\"; Font = Black; Chain = true; }\n")
		+ TEXT("}\n");

	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }).Num();
	}

	/** The small town, its fronts each with a fascia where its lot has shops, its district selling as Shops says, of Town. */
	DreamCityTests::FFileTable ShopFiles(const FString& Shops, const FString& CityLines = TEXT("    Brands = Town;\n"))
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"), TEXT("import \"@dreamcity/grammars/Box.dcg\";\nimport \"@dreamcity/grammars/Town.dcg\";"));
		City = City.Replace(TEXT("    Boundary = rect("), *(CityLines + TEXT("    SignWords = (\"PLAIN\");\n    Boundary = rect(")));
		City = City.Replace(TEXT("        Grammar = Box;"), *FString::Printf(TEXT("        Grammar = Box;\n        Shops = %s;"), *Shops));
		Files.Texts.Add(TEXT("Lib/grammars/Town.dcg"), Table);
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Fascia
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Fascia when lot.shops > 0 -> point("sign", Size = (3m, 60cm), Offset = (0, lot.sign_band + 30cm, 5cm))
    Fascia -> nil
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");
		return Files;
	}

	/** Lots along streets: Sides sides of Along lots each, their blocks and roads their own, all of district 1. */
	/** Mesh bounds from the assets. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	TArray<FDreamCityLot> StreetLots(const int32 Sides, const int32 Along)
	{
		TArray<FDreamCityLot> Lots;
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			for (int32 Index = 0; Index < Along; ++Index)
			{
				FDreamCityLot& Lot = Lots.AddDefaulted_GetRef();
				Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 1000 + Side * 100 + Index);
				Lot.Seed = DreamCity::SeedFor(77, Lot.Id);
				Lot.FrontageEdge = FDreamCityId(EDreamCityIdKind::Edge, 10 + Side / 2);
				Lot.Face = FDreamCityId(EDreamCityIdKind::Face, 20 + Side);
				Lot.District = FDreamCityId(EDreamCityIdKind::District, 1);
				Lot.Ordinal = Along - Index;
				Lot.Grammar = TEXT("Box");
			}
		}
		return Lots;
	}
}

namespace DreamCityBrandsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsTableTest, "DreamCity.Signs.Brands.ATableIsReadAndItsMistakesSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsTableTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Table, TEXT("Town.dcg"));
	TestEqual(TEXT("read without a word said"), Read.Diagnostics.Num(), 0);
	const FDreamCityGrammarIR* Town = Read.Grammars.FindByPredicate([](const FDreamCityGrammarIR& Each) { return Each.Name == TEXT("Town"); });
	if (!TestTrue(TEXT("a brands table"), Town && Town->bBrands && Town->Brands.Num() == 4))
	{
		return false;
	}
	const FDreamCityBrand& Lumen = Town->Brands[0];
	TestTrue(TEXT("its word its name unless it says"), Lumen.Word == TEXT("Lumen") && Town->Brands[1].Word == TEXT("Corner Cup"));
	TestTrue(TEXT("in any script"), Town->Brands[2].Word == TEXT("\u82B1\u30CE\u706F") && Town->Brands[2].Font == EDreamCityBrandFont::CJK);
	TestTrue(TEXT("what it sells, its colour, its face"), Lumen.Category == TEXT("Cafe") && Lumen.Colour == FColor(0xA8, 0x84, 0x52) && Lumen.Font == EDreamCityBrandFont::Bold);
	TestTrue(TEXT("a chain and its limit"), Lumen.bChain && Lumen.Limit == TEXT("CafeChain") && !Town->Brands[1].bChain);

	// Its mistakes.
	const auto Said = [](const TCHAR* Source) { return DreamCity::Dcg::Compile(Source, TEXT("Bad.dcg")).Diagnostics; };
	TestEqual(TEXT("a field no brand has"), Count(Said(TEXT("brands T { brand A { Category = Cafe; Glow = 2; } }")), UnknownArgument), 1);
	TestEqual(TEXT("anything but a brand"), Count(Said(TEXT("brands T { shop A { Category = Cafe; } }")), UnknownArgument), 1);
	TestEqual(TEXT("a colour not #RRGGBB"), Count(Said(TEXT("brands T { brand A { Category = Cafe; Colour = \"#12\"; } }")), WrongArgument), 1);
	TestEqual(TEXT("a face there is not"), Count(Said(TEXT("brands T { brand A { Category = Cafe; Font = Serif; } }")), WrongArgument), 1);
	TestEqual(TEXT("a chain true or false"), Count(Said(TEXT("brands T { brand A { Category = Cafe; Chain = 3; } }")), WrongArgument), 1);
	TestEqual(TEXT("a brand that sells nothing"), Count(Said(TEXT("brands T { brand A { Colour = \"#123456\"; } }")), MissingArgument), 1);
	TestEqual(TEXT("a brand twice"), Count(Said(TEXT("brands T { brand A { Category = Cafe; } brand A { Category = Bar; } }")), DuplicateArgument), 1);
	TestEqual(TEXT("a table with no name"), Count(Said(TEXT("brands { brand A { Category = Cafe; } }")), MissingArgument), 1);

	// What a city says of them.
	using namespace DreamCity::DctCodes;
	const auto Compiled = [](const DreamCityTests::FFileTable& Files) { return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files)).Diagnostics; };
	const TArray<FDreamCityDiagnostic> Plain = Compiled(ShopFiles(TEXT("{ Cafe: 2, Florist: 1 }")));
	TestEqual(TEXT("a city of its brands, a limit it has no settle table for said"), Count(Plain, SettleNotFound), 1);
	TestEqual(TEXT("and nothing else"), Count(Plain, BrandsNotFound) + Count(Plain, NoBrandSells), 0);
	TestEqual(TEXT("a table no import holds"), Count(Compiled(ShopFiles(TEXT("Cafe"), TEXT("    Brands = Nowhere;\n"))), BrandsNotFound), 1);
	TestEqual(TEXT("a grammar named for a table"), Count(Compiled(ShopFiles(TEXT("Cafe"), TEXT("    Brands = Box;\n"))), BrandsNotFound), 1);
	TestEqual(TEXT("what no brand sells"), Count(Compiled(ShopFiles(TEXT("{ Cafe: 1, Toys: 1 }"))), NoBrandSells), 1);
	DreamCityTests::FFileTable Built = ShopFiles(TEXT("Cafe"));
	Built.Texts[TEXT("Cities/Small.dct")] = Built.Texts[TEXT("Cities/Small.dct")].Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Town;"));
	TestTrue(TEXT("a table named for a grammar"), Compiled(Built).ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == BrandsNotFound && Each.Severity == EDreamCityDiagnosticSeverity::Error;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsNeighboursTest, "DreamCity.Signs.Brands.NeighboursAlongAStreetNeverShareABrand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsNeighboursTest::RunTest(const FString& Parameters)
{
	// Eight sides of twelve shops, all cafes, of three brands, none a chain but one with no limit.
	TArray<FDreamCityBrand> Brands;
	for (const TCHAR* Name : { TEXT("A"), TEXT("B"), TEXT("C") })
	{
		FDreamCityBrand& Brand = Brands.AddDefaulted_GetRef();
		Brand.Name = Name;
		Brand.Word = Name;
		Brand.Category = TEXT("Cafe");
		Brand.bChain = true;
	}
	const TArray<TPair<FName, double>> Cafes = { { TEXT("Cafe"), 1.0 } };
	TArray<FDreamCityLot> Lots = StreetLots(8, 12);
	DreamCity::Brands::Assign(Lots, Brands, [&Cafes](const FDreamCityLot&) { return &Cafes; }, nullptr);

	// Along each side, by their order along it: never one brand twice in a row, and every shop a brand's.
	int32 Same = 0;
	int32 None = 0;
	TMap<int32, int32> Uses;
	for (int32 Side = 0; Side < 8; ++Side)
	{
		TArray<const FDreamCityLot*> Along;
		for (const FDreamCityLot& Lot : Lots)
		{
			if (Lot.Face.Value == static_cast<uint64>(20 + Side))
			{
				Along.Add(&Lot);
			}
		}
		Along.Sort([](const FDreamCityLot& A, const FDreamCityLot& B) { return A.Ordinal < B.Ordinal; });
		for (int32 Index = 0; Index < Along.Num(); ++Index)
		{
			const int32 Brand = FMath::RoundToInt32(Along[Index]->Values.FindRef(DreamCity::LotValues::Brand));
			None += Brand == 0 ? 1 : 0;
			++Uses.FindOrAdd(Brand);
			Same += Index > 0 && Brand == FMath::RoundToInt32(Along[Index - 1]->Values.FindRef(DreamCity::LotValues::Brand)) ? 1 : 0;
		}
	}
	TestEqual(TEXT("never a brand beside itself"), Same, 0);
	TestEqual(TEXT("every shop a brand's"), None, 0);
	TestTrue(TEXT("and every brand among them"), Uses.Num() == 3);

	// From identities: the same lots, the same brands; a shop changed changes no more than the one after it.
	TArray<FDreamCityLot> Again = StreetLots(8, 12);
	DreamCity::Brands::Assign(Again, Brands, [&Cafes](const FDreamCityLot&) { return &Cafes; }, nullptr);
	bool bSame = true;
	for (int32 Index = 0; Index < Lots.Num(); ++Index)
	{
		bSame &= Lots[Index].Values.FindRef(DreamCity::LotValues::Brand) == Again[Index].Values.FindRef(DreamCity::LotValues::Brand);
	}
	TestTrue(TEXT("the same lots are the same brands"), bSame);

	// A lot for nothing in a district that says nothing has no shops; a lot for Shop has them whatever its district says.
	TArray<FDreamCityLot> Quiet = StreetLots(1, 2);
	Quiet[1].Use = DreamCity::Windows::ShopUse;
	DreamCity::Brands::Assign(Quiet, Brands, [](const FDreamCityLot&) { return nullptr; }, nullptr);
	TestFalse(TEXT("no shops unless said"), Quiet[0].Values.Contains(DreamCity::LotValues::Shops));
	TestTrue(TEXT("a lot for Shop has its shops, and a brand"), Quiet[1].Values.FindRef(DreamCity::LotValues::Shops) == 1.0 && Quiet[1].Values.FindRef(DreamCity::LotValues::Brand) > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsCategoryTest, "DreamCity.Signs.Brands.AShopSellsWhatItsBrandSellsOrWhatItDrew",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsCategoryTest::RunTest(const FString& Parameters)
{
	// Cafes of two brands and bookshops of one that is no chain, so standing once along a road: most bookshops have no brand.
	TArray<FDreamCityBrand> Brands;
	for (const TPair<const TCHAR*, const TCHAR*>& Each : { TPair<const TCHAR*, const TCHAR*>(TEXT("A"), TEXT("Cafe")), { TEXT("B"), TEXT("Cafe") }, { TEXT("Z"), TEXT("Books") } })
	{
		FDreamCityBrand& Brand = Brands.AddDefaulted_GetRef();
		Brand.Name = Each.Key;
		Brand.Word = Each.Key;
		Brand.Category = Each.Value;
		Brand.bChain = Brand.Category == TEXT("Cafe");
	}
	const TArray<TPair<FName, double>> Sells = { { TEXT("Cafe"), 1.0 }, { TEXT("Books"), 1.0 } };
	const auto ShopsOf = [&Sells](const FDreamCityLot&) { return &Sells; };
	TArray<FDreamCityLot> Lots = StreetLots(4, 10);
	DreamCity::Brands::Assign(Lots, Brands, ShopsOf, nullptr);

	// A shop of a brand sells what its brand sells; one of none sells what it drew -- the draw its brand would have been chosen
	// by, so a branded shop's lot without its brand still sells the same.
	int32 Branded = 0;
	int32 Unbranded = 0;
	int32 Wrong = 0;
	for (const FDreamCityLot& Lot : Lots)
	{
		const FName Category = DreamCity::Brands::CategoryOf(Lot, Brands, ShopsOf);
		if (const FDreamCityBrand* Brand = DreamCity::Brands::BrandOf(Lot, Brands))
		{
			++Branded;
			Wrong += Category != Brand->Category ? 1 : 0;
			FDreamCityLot Without = Lot;
			Without.Values.Remove(DreamCity::LotValues::Brand);
			Wrong += DreamCity::Brands::CategoryOf(Without, Brands, ShopsOf) != Brand->Category ? 1 : 0;
		}
		else
		{
			++Unbranded;
			Wrong += Category != TEXT("Books") ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("shops of brands (%d) and of none (%d)"), Branded, Unbranded), Branded > 0 && Unbranded > 0);
	TestEqual(TEXT("each sells what its brand sells or what it drew"), Wrong, 0);

	// A lot of no shops sells nothing; a shop whose district says nothing draws from all the brands sell.
	TArray<FDreamCityLot> Quiet = StreetLots(1, 2);
	Quiet[1].Use = DreamCity::Windows::ShopUse;
	DreamCity::Brands::Assign(Quiet, Brands, [](const FDreamCityLot&) { return nullptr; }, nullptr);
	const auto Nothing = [](const FDreamCityLot&) -> const TArray<TPair<FName, double>>* { return nullptr; };
	TestTrue(TEXT("no shops, nothing sold"), DreamCity::Brands::CategoryOf(Quiet[0], Brands, Nothing).IsNone());
	const FName Drawn = DreamCity::Brands::CategoryOf(Quiet[1], Brands, Nothing);
	TestTrue(*FString::Printf(TEXT("a shop of a quiet district sells what a brand sells (%s)"), *Drawn.ToString()), Drawn == TEXT("Cafe") || Drawn == TEXT("Books"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityShopSavedTest, "DreamCity.Signs.Brands.AShopIsKeptInAGamesSave",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityShopSavedTest::RunTest(const FString& Parameters)
{
	// Written as a game writes its save -- what is not SaveGame left out -- and read back: the same shop.
	FDreamCityShopId Shop;
	Shop.Lot = FDreamCityId(EDreamCityIdKind::Lot, 0x0123456789abcdefull);
	Shop.Index = 2;
	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		FObjectAndNameAsStringProxyArchive Names(Writer, /*bInLoadIfFindFails*/ false);
		Names.ArIsSaveGame = true;
		FDreamCityShopId::StaticStruct()->SerializeItem(Names, &Shop, nullptr);
	}
	FDreamCityShopId Back;
	{
		FMemoryReader Reader(Bytes);
		FObjectAndNameAsStringProxyArchive Names(Reader, /*bInLoadIfFindFails*/ false);
		Names.ArIsSaveGame = true;
		FDreamCityShopId::StaticStruct()->SerializeItem(Names, &Back, nullptr);
	}
	TestTrue(FString::Printf(TEXT("the same shop read back (%s, %d)"), *Back.Lot.ToString(), Back.Index), Back == Shop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsChainTest, "DreamCity.Signs.Brands.AChainStandsNoMoreTimesThanItsLimit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsChainTest::RunTest(const FString& Parameters)
{
	// A chain held to twice a road, a chain with no limit, and two shops of their own, each once along a road.
	FDreamCitySettleRules Settle;
	FDreamCitySettleLimit& Limit = Settle.Limits.AddDefaulted_GetRef();
	Limit.Name = TEXT("Twice");
	Limit.Count = 2;
	Limit.Per = EDreamCitySettlePer::Road;
	TArray<FDreamCityBrand> Brands;
	const auto Add = [&Brands](const TCHAR* Name, const bool bChain, const TCHAR* Held)
	{
		FDreamCityBrand& Brand = Brands.AddDefaulted_GetRef();
		Brand.Name = Name;
		Brand.Word = Name;
		Brand.Category = TEXT("Cafe");
		Brand.bChain = bChain;
		Brand.Limit = Held ? FName(Held) : NAME_None;
	};
	Add(TEXT("Held"), true, TEXT("Twice"));
	Add(TEXT("Free"), true, nullptr);
	Add(TEXT("One"), false, nullptr);
	Add(TEXT("Own"), false, nullptr);
	const TArray<TPair<FName, double>> Cafes = { { TEXT("Cafe"), 1.0 } };
	// Six sides, two to a road: three roads.
	TArray<FDreamCityLot> Lots = StreetLots(6, 10);
	DreamCity::Brands::Assign(Lots, Brands, [&Cafes](const FDreamCityLot&) { return &Cafes; }, &Settle);
	TMap<uint64, int32> HeldPerRoad;
	int32 One = 0;
	int32 Own = 0;
	int32 Free = 0;
	for (const FDreamCityLot& Lot : Lots)
	{
		const FDreamCityBrand* Brand = DreamCity::Brands::BrandOf(Lot, Brands);
		const FName Name = Brand ? Brand->Name : NAME_None;
		HeldPerRoad.FindOrAdd(Lot.FrontageEdge.Value) += Name == TEXT("Held") ? 1 : 0;
		One += Name == TEXT("One") ? 1 : 0;
		Own += Name == TEXT("Own") ? 1 : 0;
		Free += Name == TEXT("Free") ? 1 : 0;
	}
	for (const TPair<uint64, int32>& Road : HeldPerRoad)
	{
		TestEqual(FString::Printf(TEXT("the held chain twice along road %llu"), Road.Key), Road.Value, 2);
	}
	TestTrue(FString::Printf(TEXT("a shop of its own once along each road (%d, %d)"), One, Own), One == 3 && Own == 3);
	TestTrue(TEXT("the chain with no limit everywhere else it may"), Free > 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsBandTest, "DreamCity.Signs.Brands.TheSignsOfAStreetSideShareOneBand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsBandTest::RunTest(const FString& Parameters)
{
	// Each side's band one, 3 to 4.5 m, in 10 cm steps; the sides' not all one.
	TArray<FDreamCityLot> Lots = StreetLots(12, 6);
	const TArray<TPair<FName, double>> Cafes = { { TEXT("Cafe"), 1.0 } };
	DreamCity::Brands::Assign(Lots, {}, [&Cafes](const FDreamCityLot&) { return &Cafes; }, nullptr);
	TMap<uint64, TSet<double>> BySide;
	TSet<double> All;
	bool bSteps = true;
	for (const FDreamCityLot& Lot : Lots)
	{
		const double Band = Lot.Values.FindRef(DreamCity::LotValues::SignBand);
		BySide.FindOrAdd(Lot.Face.Value).Add(Band);
		All.Add(Band);
		bSteps &= Band >= DreamCity::Brands::LowestBand && Band <= DreamCity::Brands::HighestBand && FMath::IsNearlyEqual(FMath::Fmod(Band, 10.0), 0.0);
		TestFalse(TEXT("no brand without a table"), Lot.Values.Contains(DreamCity::LotValues::Brand));
	}
	TestTrue(TEXT("3 to 4.5 m, 10 cm apart"), bSteps);
	TestFalse(TEXT("one band to a side"), Algo::AnyOf(BySide, [](const TPair<uint64, TSet<double>>& Side) { return Side.Value.Num() != 1; }));
	TestTrue(TEXT("sides of their own"), All.Num() > 1);

	// The island's: every shop of a side on one band; its shops are all in the library's towers, whose signs stand on their
	// shop fronts' fascia whatever the band -- their middle 4.35 m over their ground -- none higher than 9 m.
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	FString File;
	FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Island"), TEXT(".dct"), File);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	if (!TestFalse(TEXT("the island compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TMap<FString, TSet<double>> IslandSides;
	int32 Shops = 0;
	int32 Branded = 0;
	int32 Signs = 0;
	int32 TooHigh = 0;
	int32 OffFascia = 0;
	for (int32 Index = 0; Index < Built.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Built.Layout.Lots[Index];
		if (Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0)
		{
			continue;
		}
		++Shops;
		Branded += Lot.Values.FindRef(DreamCity::LotValues::Brand) > 0.0 ? 1 : 0;
		const double Band = Lot.Values.FindRef(DreamCity::LotValues::SignBand);
		IslandSides.FindOrAdd(FString::Printf(TEXT("%llu/%llu"), Lot.FrontageEdge.Value, Lot.Face.Value)).Add(Band);
		for (const FDreamCityGrammarPoint& Point : Built.Buildings[Index].Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::SignTag))
			{
				++Signs;
				const double Middle = Point.Transform.GetLocation().Z - Lot.BaseZ;
				TooHigh += Middle + Point.Size.Y * 0.5 > 900.0 + 0.5 ? 1 : 0;
				OffFascia += Lot.Grammar != TEXT("NY_Tower") || FMath::Abs(Middle - 435.0) > 1.0 ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the business district's shops (%d), of brands (%d)"), Shops, Branded), Shops > 20 && Branded * 2 > Shops);
	TestFalse(TEXT("one band to each side of the island's streets"), Algo::AnyOf(IslandSides, [](const TPair<FString, TSet<double>>& Side) { return Side.Value.Num() != 1; }));
	TestTrue(FString::Printf(TEXT("their signs (%d)"), Signs), Signs >= Shops);
	TestEqual(TEXT("towers' signs, on their fascia"), OffFascia, 0);
	TestEqual(TEXT("none higher than 9 m"), TooHigh, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsSignTest, "DreamCity.Signs.Brands.ABrandsSignIsWrittenInItsColourAndFont",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsSignTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::FFileTable Files = ShopFiles(TEXT("{ Cafe: 2, Florist: 1 }"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("the asset keeps the brands"), Data->Expansion.Brands.Num(), 4);

	// Each brand's shops' signs in the brand's material, their corners in its colour, linear; a shop no brand was left for
	// writes the city's words, as any sign does -- a quad of its city's atlas white, its alpha one random of the sign's.
	const auto SameColour = [](const FColor& A, const FColor& B) { return A.R == B.R && A.G == B.G && A.B == B.B; };
	int32 Shops = 0;
	int32 Written = 0;
	int32 Unbranded = 0;
	int32 Worded = 0;
	for (const FDreamCityLot& Lot : Data->Lots)
	{
		const FDreamCityBrand* Brand = DreamCity::Brands::BrandOf(Lot, Data->Expansion.Brands);
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Lot, Data->Expansion);
		if (!Brand)
		{
			Unbranded += Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0 ? 1 : 0;
			for (const FDreamCityLetters& Sign : Building.Letters)
			{
				Worded += Sign.Material == DreamCity::SignLettersMaterial && (Sign.Cell.IsSet() ? SameColour(Sign.Colour.Get(FColor::Black), FColor::White) : !Sign.Colour.IsSet()) ? 1 : 0;
			}
			continue;
		}
		++Shops;
		for (const FDreamCityLetters& Sign : Building.Letters)
		{
			Written += Sign.Material == DreamCity::BrandLettersMaterial && Sign.Colour.IsSet() && SameColour(Sign.Colour.GetValue(), Brand->Colour) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a shop of no brand (%d) writes the city's words (%d)"), Unbranded, Worded), Worded >= Unbranded);
	TestTrue(FString::Printf(TEXT("the brands' shops (%d) write their signs in their colour (%d)"), Shops, Written), Shops > 2 && Written >= Shops);
	const FColor Lumen = FLinearColor::FromSRGBColor(FColor(0xA8, 0x84, 0x52)).ToFColor(false);
	TestTrue(TEXT("the bake's letters carry it"), Data->Surfaces.ContainsByPredicate([&Lumen, &SameColour](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Material == DreamCity::BrandLettersMaterial && Surface.Colors.ContainsByPredicate([&](const FColor& Each) { return SameColour(Each, Lumen); });
	}));

	// In its face: a brand's word in bold is not the word in the city's face; one its face cannot write in the face that writes
	// every script.
	TArray<FVector2D> Bold;
	TArray<FVector2D> Plain;
	TestTrue(TEXT("written in bold"), DreamCity::Lettering::ShapeSign(TEXT("Lumen"), DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold), 300.0, 60.0, Bold));
	TestTrue(TEXT("and plain"), DreamCity::Lettering::ShapeSign(TEXT("Lumen"), DreamCity::Lettering::DefaultFont(), 300.0, 60.0, Plain));
	TestTrue(TEXT("a face of its own"), Bold != Plain);
	FDreamCityLot Florist = Data->Lots[0];
	const int32 Hana = Data->Expansion.Brands.IndexOfByPredicate([](const FDreamCityBrand& Brand) { return Brand.Name == TEXT("Hana"); });
	Florist.Values.Add(DreamCity::LotValues::Brand, Hana + 1);
	FDreamCityGrammarPoint Fascia;
	Fascia.Tags = { DreamCity::Grammar::SignTag };
	Fascia.Size = FVector2D(300.0, 60.0);
	FString Missing;
	const TArray<FDreamCityLetters> Kana = DreamCity::LetterSigns(Florist, { Fascia }, {}, Data->Expansion.Brands, &Missing);
	TestTrue(TEXT("its own script written, nothing missing"), Kana.Num() == 1 && !Kana[0].Corners.IsEmpty() && Missing.IsEmpty());

	// Grown again from the asset, lot by lot: the bake's, triangle for triangle.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;
	FDreamCityBuildingTarget Whole(Surfaces, Instances);
	for (const FDreamCityLot& Each : Data->Lots)
	{
		Whole.Add(DreamCity::GrowBuilding(Each, Data->Expansion));
	}
	const TArray<FDreamCitySurfaceMesh> Baked = Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TestTrue(TEXT("grown again, the bake's"), DreamCityTests::SameSurfaces(Surfaces, Baked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBrandsShapedTest, "DreamCity.Signs.Brands.ABrandsWordIsWrittenAsTheEngineShapesItBakedAndGrownAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBrandsShapedTest::RunTest(const FString& Parameters)
{
	// A word whose pairs kern, and one of Latin and a Chinese character its face lacks, both in bold.
	const FString Flower = FString(TEXT("Hana ")) + TCHAR(0x82B1);
	DreamCityTests::FFileTable Files = ShopFiles(TEXT("{ Cafe: 2, Florist: 1 }"));
	Files.Texts[TEXT("Lib/grammars/Town.dcg")] = FString(TEXT("brands Town\n{\n"))
		+ TEXT("    brand Avatar { Word = \"AVATAR\"; Category = Cafe; Colour = \"#A88452\"; Font = Bold; Chain = true; }\n")
		+ TEXT("    brand Hana   { Word = \"") + Flower + TEXT("\"; Category = Florist; Colour = \"#A07A86\"; Font = Bold; }\n")
		+ TEXT("}\n");
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.Message);
		}
		return false;
	}
	const FString Bold = DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold);
	const auto Baked = [&City]()
	{
		TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
		DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });
		return Data;
	};
	const TStrongObjectPtr<UDreamCityData> Data = Baked();
	// And baked as before its words were shaped.
	IConsoleVariable* Shape = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.ShapeWords"));
	if (!TestNotNull(TEXT("shaping can be turned off"), Shape))
	{
		return false;
	}
	Shape->Set(false, ECVF_SetByCode);
	const TStrongObjectPtr<UDreamCityData> Unshaped = Baked();
	Shape->Set(true, ECVF_SetByCode);

	// The asset keeps its brands' words as the engine shaped them, what its face lacks in the default face.
	const FDreamCityShapedLine* Avatar = DreamCity::Words::FindShaped(Data->Expansion.Shaped, TEXT("AVATAR"), Bold);
	const FDreamCityShapedLine* Hana = DreamCity::Words::FindShaped(Data->Expansion.Shaped, Flower, Bold);
	TestTrue(TEXT("AVATAR shaped, kept"), Avatar && Avatar->Glyphs.Num() == 6);
	TestTrue(TEXT("Hana shaped in bold, its Chinese character the default face's"), Hana && Hana->Glyphs.Num() == 5 && Hana->Glyphs.Last().bFallback);
	TestTrue(TEXT("none kept shaped off"), Unshaped->Expansion.Shaped.IsEmpty());
	const FDreamCityWordCell* Cell = DreamCity::Words::Find(Data->Expansion.Words, DreamCity::Words::FWord{ TEXT("AVATAR"), Bold, false });
	const FDreamCityWordCell* OwnCell = DreamCity::Words::Find(Unshaped->Expansion.Words, DreamCity::Words::FWord{ TEXT("AVATAR"), Bold, false });
	TestTrue(FString::Printf(TEXT("its cell's word kerned narrower (%.1f, %.1f)"), Cell ? Cell->Extent.X : -1.0f, OwnCell ? OwnCell->Extent.X : -1.0f),
		Cell && OwnCell && Cell->Extent.X < OwnCell->Extent.X - 2.0f);
	TestTrue(TEXT("the florist's word in its own face, a cell of its own"), DreamCity::Words::Find(Data->Expansion.Words, DreamCity::Words::FWord{ Flower, Bold, false }) != nullptr);
	TestTrue(TEXT("the same lots either way"), Data->Lots.Num() == Unshaped->Lots.Num() && !Data->Lots.ContainsByPredicate([&Unshaped](const FDreamCityLot& Lot)
	{
		return !Unshaped->Lots.ContainsByPredicate([&Lot](const FDreamCityLot& Other) { return Other.Id == Lot.Id; });
	}));

	// Grown again from the asset, lot by lot: the bake's, by the lines it keeps; grown by none, not.
	const auto Grown = [&Data](const FDreamCityExpansion& Expansion)
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Instances;
		FDreamCityBuildingTarget Whole(Surfaces, Instances);
		for (const FDreamCityLot& Each : Data->Lots)
		{
			Whole.Add(DreamCity::GrowBuilding(Each, Expansion));
		}
		return Surfaces;
	};
	const TArray<FDreamCitySurfaceMesh> Building = Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TestTrue(TEXT("grown again, the bake's"), DreamCityTests::SameSurfaces(Grown(Data->Expansion), Building));
	FDreamCityExpansion Forgotten = Data->Expansion;
	Forgotten.Shaped.Reset();
	TestFalse(TEXT("grown by no lines, not"), DreamCityTests::SameSurfaces(Grown(Forgotten), Building));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
