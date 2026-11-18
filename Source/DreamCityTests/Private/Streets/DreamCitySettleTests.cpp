// Copyright DreamMoon. All Rights Reserved.

// The city's dressing settled among itself (DreamCity::Settle): a table read as it is written; any two pieces it keeps as far
// apart as their classes say; nothing a zone forbids standing in it, an anchor only where the zone keeps anchors, else moved
// out of it or left out; an anchor never pushed out by a filler, and of one stage the larger kept; the same city settled the
// same, to the bit, whatever order its dressing comes in; a change somewhere changing only what stands near it; a piece moved
// along its row before it is left out; a limit and a cap holding; a walk too narrow, or stood in, said; a city that names no
// table dressed as it always was; and how far near.* reads it is from what the city made.

#include "DreamCityCeilings.h"
#include "DreamCityConnections.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityNodes.h"
#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "DreamCitySettle.h"
#include "DreamCityTerrain.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleTests
{
	/** A table of its own for the tests: lamps, trees, benches, bins and kiosks, and every zone. */
	const TCHAR* const TestTable = TEXT(R"DCG(
settle Test
{
    Default  = 1.5m;
    Headroom = 2.1m;

    class "lamp"   { Clear = 1m; Stage = Anchor; }
    class "tree"   { Stage = Filler; Keep = { "lamp": 3m }; }
    class "bench"  { Clear = 0.5m; Stage = Filler; }
    class "bin"    { Clear = 0.5m; Stage = Filler; }
    class "kiosk"  { Stage = Fixture; }
    class "stain"  { Stage = Decal; }

    zone Door     { Margin = 0.3m; }
    zone Drive    { Margin = 0.5m; Anchors = Clear; }
    zone Crossing { Margin = 1m; Allow = ("signal"); }
    zone Corner   { Reach = 3m; Allow = ("lamp", "signal", "sign", "bollard", "post", "name"); }
    zone Sight    { Reach = 9m; Height = 1m; Allow = ("lamp", "signal", "sign", "post", "name"); }
    zone Stop     { Margin = 1m; Allow = ("bench", "bin"); }
    zone Painted  { Field = Opening; Above = 0.5; Anchors = Clear; }

    limit Kiosk  { Count = 1; Per = City; }
    limit Stall  { Count = 2; Per = City; }
    cap Uprights { Of = ("lamp"); Count = 2; Within = 20m; }
}
)DCG");

	/** The table compiled; false, said, where it does not compile. */
	bool CompileTable(FAutomationTestBase& Test, const FString& Source, const FName Name, FDreamCitySettleRules& Out)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Source, TEXT("Table.dcg"), nullptr);
		const FDreamCityGrammarIR* IR = Result.Find(Name);
		if (Result.HasErrors() || !IR || !IR->bSettle)
		{
			Test.AddError(FString::Printf(TEXT("the table compiles: %s"), *DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics)));
			return false;
		}
		Out = IR->Settle;
		return true;
	}

	/** Pieces standing on a piece of open ground of their own, each alone in a cell of a split of its own unless a row is
	 *  given, boxes of a kit -- a lamp 40 cm square, a tree 2 m, a bench 1.8 m by 70 cm, a bin 50 cm, a kiosk 2 m -- each
	 *  its box's middle on its origin. */
	struct FGround
	{
		FDreamCityLayout Layout;
		TArray<FDreamCityDressedStreet> Streets;
		FDreamCityKit Kit;
		int32 Next = 0;

		FGround()
		{
			const auto Slot = [this](const TCHAR* Name, const FVector& Size, const TCHAR* Tag)
			{
				FDreamCityKitSlot& Each = Kit.AddSlot(Name, Size, FVector(Size.X * 0.5, Size.Y * 0.5, 0.0));
				Each.Tags.Add(Tag);
			};
			Slot(TEXT("Lamp"), FVector(40, 40, 600), TEXT("lamp"));
			Slot(TEXT("Tree"), FVector(200, 200, 500), TEXT("tree"));
			Slot(TEXT("Bench"), FVector(180, 70, 80), TEXT("bench"));
			Slot(TEXT("Bin"), FVector(50, 50, 90), TEXT("bin"));
			Slot(TEXT("Kiosk"), FVector(200, 200, 300), TEXT("kiosk"));
			Slot(TEXT("Stain"), FVector(100, 100, 1), TEXT("stain"));
			FDreamCityDressedStreet& Ground = Streets.AddDefaulted_GetRef();
			Ground.Source = EDreamCityDressingSource::Plaza;
			Ground.Lot = FDreamCityId(EDreamCityIdKind::Lot, 1);
			Ground.Profile = TEXT("Ground");
		}

		/** A piece of Slot at At, what Said says for settling it; its identity's value Order, else the next. */
		FDreamCityId Add(const FName Slot, const FVector2D& At, const FDreamCityGrammarSettle* Said = nullptr, const FString& Row = FString(), const uint64 Order = 0)
		{
			++Next;
			FDreamCityGrammarInstance& Instance = Streets[0].Output.Instances.AddDefaulted_GetRef();
			Instance.Slot = Slot;
			Instance.Transform = FTransform(FVector(At, 0.0));
			Instance.Instance = FDreamCityId(EDreamCityIdKind::Instance, Order ? Order : 1000 + Next);
			Instance.Path = Row.IsEmpty() ? FString::Printf(TEXT("Lot/P%d/Cell[0]/mesh[0]"), Next) : FString::Printf(TEXT("Lot/%s/Cell[%d]/mesh[0]"), *Row, Next);
			if (Said)
			{
				FDreamCityGrammarSettle& Settle = Streets[0].Output.Settles.Add_GetRef(*Said);
				Settle.Of = Instance.Instance;
			}
			return Instance.Instance;
		}

		FDreamCitySettleReport Settle(const FDreamCitySettleRules* Rules, const IDreamCityFields* Fields = nullptr, const FDreamCityCeilings* Ceilings = nullptr)
		{
			FDreamCitySettleInputs Inputs;
			Inputs.Rules = Rules;
			Inputs.Table = Rules ? FName(TEXT("Test")) : NAME_None;
			Inputs.Fields = Fields;
			Inputs.Ceilings = Ceilings;
			return DreamCity::Settle(Streets, Layout, Inputs, [this](FName, const FName Slot) -> const FDreamCityKitSlot*
			{
				const int32 Index = Kit.FindSlot(Slot);
				return Index == INDEX_NONE ? nullptr : &Kit.Slots[Index];
			});
		}

		const FDreamCityGrammarInstance* Find(const FDreamCityId& Id) const
		{
			return Streets[0].Output.Instances.FindByPredicate([&Id](const FDreamCityGrammarInstance& Each) { return Each.Instance == Id; });
		}

		/** A way out of a building on foot from From to the street line at To, a metre and a half wide. */
		void AddDoor(const FVector2D& From, const FVector2D& To, const bool bDrive = false)
		{
			FDreamCityConnection& Way = Layout.Connections.AddDefaulted_GetRef();
			Way.Kind = bDrive ? EDreamCityConnectionKind::Vehicle : EDreamCityConnectionKind::Foot;
			Way.bConnected = true;
			Way.From = FVector(From, 0.0);
			Way.StreetLine = FVector(From, 0.0);
			Way.To = FVector(To, 0.0);
			Way.Width = bDrive ? 300.0 : 150.0;
		}
	};

	/** How far apart two axis-aligned boxes standing on their middles are, edge to edge; 0 where they overlap. */
	double BoxesApart(const FVector2D& A, const FVector2D& HalfA, const FVector2D& B, const FVector2D& HalfB)
	{
		const FVector2D Gap((FMath::Abs(A.X - B.X) - HalfA.X - HalfB.X), (FMath::Abs(A.Y - B.Y) - HalfA.Y - HalfB.Y));
		return FVector2D(FMath::Max(Gap.X, 0.0), FMath::Max(Gap.Y, 0.0)).Size();
	}

	/** Opening is 1 west of x = 5 m, else 0. */
	class FPainted final : public IDreamCityFields
	{
	public:
		virtual bool Sample(const FName Field, const FVector& Point, FName, int32, double& OutValue) const override
		{
			OutValue = Point.X < 500.0 ? 1.0 : 0.0;
			return Field == TEXT("Opening");
		}

		/** Painted along the roads only: no lot has it. */
		virtual bool SampleLot(FName, const FDreamCityLot&, double& OutValue) const override
		{
			OutValue = 0.0;
			return false;
		}
	};

	/** A square of avenues with crossings at its junctions, a bus round it with a stop on each side, its lots shops with a door
	 *  on their fronts and garages with a way out for a car; dressed by the library's Street, StreetCorner and BusStop, settled by
	 *  the table Settle names, none for none. */
	FDreamCityBuiltCity BuildTown(FAutomationTestBase& Test, const FString& Settle, FDreamCityCompiledCity* OutCity = nullptr)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
		{
			FString Read;
			Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
			Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
		}
		Files.Texts.Add(TEXT("Lib/grammars/Shops.dcg"), FString(TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(6m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point("door")
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}

grammar Garage(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(4m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Way
    Way   -> point("drive")
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG")) + TestTable);
		FString Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Streets.dcg";
import "@dreamcity/grammars/Shops.dcg";

city Settled(Seed = 12)
{
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    %SETTLE%
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; Profile = Street; Corners = StreetCorner; }
        transit {
            bus Loop {
                Stop = BusStop;
                Vehicles = 2;
                stop Westside = (8m, 100m);
                stop Southside = (100m, 8m);
                stop Eastside = (192m, 100m);
                stop Northside = (100m, 192m);
            }
        }
    }
    district Market {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Grammar = { Shop: 2, Garage: 1 };
    }
}
)DCT");
		Files.Texts.Add(TEXT("Cities/Settled.dct"), Town.Replace(TEXT("%SETTLE%"), *Settle));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Settled.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (OutCity)
		{
			*OutCity = City;
		}
		return DreamCity::Project::BuildCity(City);
	}

	/** Each piece's origin by its identity, and what it is: the slot it was laid as. */
	TMap<FDreamCityId, FTransform> PiecesOf(const FDreamCityBuiltCity& Built)
	{
		TMap<FDreamCityId, FTransform> Out;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Out.Add(Instance.Instance, Instance.Transform);
			}
		}
		return Out;
	}
}

using namespace DreamCitySettleTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleTableTest, "DreamCity.Grammar.Settle.ATableIsReadAsItIsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleTableTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	TestTrue(TEXT("its default and its headroom, in centimetres"), Rules.Default == 150.0 && Rules.Headroom == 210.0);
	TestEqual(TEXT("its classes"), Rules.Classes.Num(), 6);
	const FDreamCitySettleClass* Tree = Rules.FindClass(TEXT("tree"));
	TestTrue(TEXT("a tree is a filler that keeps 3 m from a lamp, and its own Clear unsaid"), Tree && Tree->Stage == EDreamCitySettleStage::Filler && Tree->Clear < 0.0
		&& Tree->Keep.Num() == 1 && Tree->Keep[0].Of == TEXT("lamp") && Tree->Keep[0].Clear == 300.0);
	const FDreamCitySettleZoneRule* Crossing = Rules.FindZone(EDreamCitySettleZone::Crossing);
	TestTrue(TEXT("a crossing a metre wider either way, signals allowed"), Crossing && Crossing->Margin == 100.0 && Crossing->Allow == TArray<FName>{ TEXT("signal") });
	const FDreamCitySettleZoneRule* Sight = Rules.FindZone(EDreamCitySettleZone::Sight);
	TestTrue(TEXT("the sight triangle 9 m back, what is no higher than a metre allowed"), Sight && Sight->Reach == 900.0 && Sight->Height == 100.0 && Sight->Allow.Num() == 5);
	const FDreamCitySettleZoneRule* Painted = Rules.FindZone(EDreamCitySettleZone::Painted);
	TestTrue(TEXT("where the field Opening reads more than a half"), Painted && Painted->Field == TEXT("Opening") && Painted->Above == 0.5);
	const FDreamCitySettleZoneRule* Drive = Rules.FindZone(EDreamCitySettleZone::Drive);
	TestTrue(TEXT("a driveway and painted ground clear anchors; a crossing, saying nothing, keeps them"), Drive && Drive->Anchors == EDreamCitySettleAnchors::Clear
		&& Painted && Painted->Anchors == EDreamCitySettleAnchors::Clear && Crossing && Crossing->Anchors == EDreamCitySettleAnchors::Keep);
	TestEqual(TEXT("seven zones"), Rules.Zones.Num(), 7);
	const FDreamCitySettleLimit* Kiosk = Rules.FindLimit(TEXT("Kiosk"));
	TestTrue(TEXT("one kiosk in the city"), Kiosk && Kiosk->Count == 1 && Kiosk->Per == EDreamCitySettlePer::City);
	TestTrue(TEXT("at most two lamps in any 20 m"), Rules.Caps.Num() == 1 && Rules.Caps[0].Of == TArray<FName>{ TEXT("lamp") } && Rules.Caps[0].Count == 2 && Rules.Caps[0].Within == 2000.0);

	using namespace DreamCity::GrammarCodes;
	struct FWrong
	{
		const TCHAR* Source;
		const TCHAR* Code;
	};
	const FWrong Wrongs[] =
	{
		{ TEXT("settle T\n{\n    Spacing = 1m;\n}"), UnknownArgument },
		{ TEXT("settle T\n{\n    zone Hydrant { Margin = 1m; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    class \"tree\" { Stage = Soon; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    Default = 30deg;\n}"), Dimension },
		{ TEXT("settle T\n{\n    Default = 1m;\n    Default = 2m;\n}"), DuplicateArgument },
		{ TEXT("settle T\n{\n    limit K { Per = Planet; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    zone Painted { Above = 0.5; }\n}"), MissingArgument },
		{ TEXT("settle T\n{\n    zone Door { Anchors = Move; }\n}"), WrongArgument },
		{ TEXT("grammar T\n{\n    Lot -> nil\n}\nsettle T\n{\n}"), DuplicateName },
	};
	for (const FWrong& Wrong : Wrongs)
	{
		const TArray<FDreamCityDiagnostic> Diagnostics = DreamCity::Dcg::Compile(Wrong.Source, TEXT("T.dcg"), nullptr).Diagnostics;
		if (!TestTrue(FString::Printf(TEXT("%s is said, in: %s"), Wrong.Code, *FString(Wrong.Source).Replace(TEXT("\n"), TEXT(" | "))), DreamCityTests::Grammar::HasDiagnostic(Diagnostics, Wrong.Code)))
		{
			AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Diagnostics));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleApartTest, "DreamCity.Settle.AnyTwoKeepTheTableApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleApartTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// Lamps, trees, benches and bins strewn 1.5 m apart and less: far nearer than the table keeps them.
	FGround Ground;
	const FName Slots[] = { TEXT("Lamp"), TEXT("Tree"), TEXT("Bench"), TEXT("Bin") };
	for (int32 Index = 0; Index < 60; ++Index)
	{
		const FVector2D At(Index % 10 * 150.0 + (Index * 37 % 11) * 7.0, Index / 10 * 150.0 + (Index * 53 % 13) * 5.0);
		Ground.Add(Slots[Index * 7 % 4], At);
	}
	const FDreamCitySettleReport Report = Ground.Settle(&Rules);
	TestTrue(FString::Printf(TEXT("some are left out for standing too near (%d)"), Report.LeftFor(EDreamCitySettleReason::Apart)), Report.LeftFor(EDreamCitySettleReason::Apart) > 0);
	TestEqual(TEXT("every piece kept or left out"), Report.Kept + Report.Moved + Report.Left.Num(), 60);
	const TArray<FDreamCityGrammarInstance>& Kept = Ground.Streets[0].Output.Instances;
	TestEqual(TEXT("what is left out is taken out"), Kept.Num(), Report.Kept + Report.Moved);
	const auto ClearOf = [](const FName A, const FName B)
	{
		const auto Is = [&](const TCHAR* X, const TCHAR* Y) { return (A == X && B == Y) || (A == Y && B == X); };
		if (Is(TEXT("Tree"), TEXT("Lamp")))
		{
			return 300.0;
		}
		const auto Own = [](const FName Slot) { return Slot == TEXT("Lamp") ? 100.0 : Slot == TEXT("Tree") ? 150.0 : 50.0; };
		return FMath::Max(Own(A), Own(B));
	};
	int32 Near = 0;
	for (int32 A = 0; A < Kept.Num(); ++A)
	{
		for (int32 B = A + 1; B < Kept.Num(); ++B)
		{
			const FDreamCityKitSlot& SA = Ground.Kit.Slots[Ground.Kit.FindSlot(Kept[A].Slot)];
			const FDreamCityKitSlot& SB = Ground.Kit.Slots[Ground.Kit.FindSlot(Kept[B].Slot)];
			const double Apart = BoxesApart(FVector2D(Kept[A].Transform.GetLocation()), FVector2D(SA.Size) * 0.5, FVector2D(Kept[B].Transform.GetLocation()), FVector2D(SB.Size) * 0.5);
			Near += Apart + 0.01 < ClearOf(Kept[A].Slot, Kept[B].Slot) ? 1 : 0;
		}
	}
	TestEqual(TEXT("no two kept stand nearer than their classes keep"), Near, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleZonesTest, "DreamCity.Settle.NothingForbiddenStandsInAZone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleZonesTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Bare = BuildTown(*this, FString());
	const FDreamCityBuiltCity Built = BuildTown(*this, TEXT("Settle = Test;"), &City);
	const FDreamCityGrammarIR* Table = City.Grammars.Find(TEXT("Test"));
	if (!TestTrue(TEXT("the town is settled by its table"), Table && Table->bSettle && Built.Settled.Table == TEXT("Test")))
	{
		return false;
	}
	FDreamCitySettleInputs Inputs;
	Inputs.Rules = &Table->Settle;
	Inputs.Classes = City.Definition.Classes;
	Inputs.bKeepRight = City.Definition.bKeepRight;
	// Of each zone the town makes: what stood in it as the profiles laid it, and what stands in it settled -- a piece by its
	// origin, unless the zone allows it, it was laid for that very place, or it is an anchor and the zone keeps anchors.
	for (const FDreamCitySettleZoneRule& Zone : Table->Settle.Zones)
	{
		if (Zone.Zone == EDreamCitySettleZone::Painted)
		{
			continue;
		}
		const TArray<TArray<FVector2D>> Rings = DreamCity::SettleZoneGround(Built.Layout, Built.Streets, Zone, Inputs);
		const FString Name = StaticEnum<EDreamCitySettleZone>()->GetNameStringByValue(static_cast<int64>(Zone.Zone));
		TestTrue(FString::Printf(TEXT("the town has ground %s keeps clear (%d)"), *Name, Rings.Num()), Rings.Num() > 0);
		const auto Within = [&](const FDreamCityBuiltCity& Town)
		{
			int32 Count = 0;
			for (const FDreamCityDressedStreet& Street : Town.Streets)
			{
				if ((Zone.Zone == EDreamCitySettleZone::Stop && Street.IsStop()) || (Zone.Zone == EDreamCitySettleZone::Corner && Street.IsCorner()))
				{
					continue;
				}
				const FDreamCityKit* Kit = City.Kits.Find(City.Grammars.FindRef(Street.Profile).Kit);
				for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
				{
					const int32 Slot = Kit ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
					const bool bAllowed = Slot != INDEX_NONE && Kit->Slots[Slot].Tags.ContainsByPredicate([&Zone](const FString& Tag) { return Zone.Allow.Contains(FName(Tag)); });
					const bool bLow = Zone.Zone == EDreamCitySettleZone::Sight && Slot != INDEX_NONE && Kit->Slots[Slot].Size.Z <= Zone.Height;
					const bool bAnchor = Zone.Anchors == EDreamCitySettleAnchors::Keep && Slot != INDEX_NONE
						&& Kit->Slots[Slot].Tags.ContainsByPredicate([Table](const FString& Tag)
					{
						const FDreamCitySettleClass* Class = Table->Settle.FindClass(FName(Tag));
						return Class && Class->Stage == EDreamCitySettleStage::Anchor;
					});
					const FVector2D At(Instance.Transform.GetLocation());
					if (Instance.Transform.GetLocation().Z > 100.0)
					{
						continue;
					}
					Count += !bAllowed && !bLow && !bAnchor && Rings.ContainsByPredicate([&At](const TArray<FVector2D>& Ring) { return FDreamCityDressingGround{ { Ring }, {} }.Holds(At); }) ? 1 : 0;
				}
			}
			return Count;
		};
		const int32 Before = Within(Bare);
		const int32 After = Within(Built);
		AddInfo(FString::Printf(TEXT("%s: %d stood in it as laid, %d settled"), *Name, Before, After));
		TestEqual(FString::Printf(TEXT("nothing %s forbids stands in it"), *Name), After, 0);
	}
	TestTrue(FString::Printf(TEXT("pieces were left out for the zones (%s)"), *Built.Settled.Summary()), Built.Settled.LeftFor(EDreamCitySettleReason::Zone) > 0);
	TestFalse(TEXT("what stands in a zone all the same is an anchor, a lamp, in a zone that keeps anchors"), Built.Settled.InZone.ContainsByPredicate([](const FDreamCitySettleLeft& Each)
	{
		return !Each.Tags.Contains(TEXT("lamp")) || Each.What.IsNone() || Each.What == TEXT("Drive") || Each.What == TEXT("Painted");
	}));
	TestTrue(TEXT("and said at the city's Settle"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::DctCodes::Settled && Each.Severity == EDreamCityDiagnosticSeverity::Info && Each.Line > 0;
	}));

	// Where a field is painted, and under what is over the street, on ground of its own.
	FDreamCitySettleRules Rules = Table->Settle;
	FGround Ground;
	const FDreamCityId Painted = Ground.Add(TEXT("Bin"), FVector2D(200.0, 0.0));
	const FDreamCityId Clear = Ground.Add(TEXT("Bin"), FVector2D(900.0, 0.0));
	const FDreamCityId Under = Ground.Add(TEXT("Lamp"), FVector2D(2000.0, 0.0));
	const FDreamCityCeilings Over(TArray<FDreamCityCeiling>{ FDreamCityCeiling::Level({ FVector2D(1900, -100), FVector2D(2100, -100), FVector2D(2100, 100), FVector2D(1900, 100) }, 400.0, 100.0) });
	const FPainted Field;
	const FDreamCitySettleReport Report = Ground.Settle(&Rules, &Field, &Over);
	TestTrue(TEXT("a bin where the field is painted is left out, one clear of it kept"), !Ground.Find(Painted) && Ground.Find(Clear));
	TestTrue(TEXT("a lamp reaching what is over it is left out"), !Ground.Find(Under) && Report.LeftFor(EDreamCitySettleReason::Overhead) == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleStagesTest, "DreamCity.Settle.AnAnchorIsNeverPushedOutByAFillerAndOfOneStageTheLargerStays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleStagesTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	FGround Ground;
	// A tree over a lamp, the tree's identity the least and its box the larger: the lamp, an anchor, stays.
	const FDreamCityId Tree = Ground.Add(TEXT("Tree"), FVector2D(0.0, 0.0), nullptr, FString(), 1);
	const FDreamCityId Lamp = Ground.Add(TEXT("Lamp"), FVector2D(50.0, 0.0), nullptr, FString(), 2);
	// A bin on a bench, both fillers, the bin's identity the less: the bench, the larger, stays.
	const FDreamCityId Bin = Ground.Add(TEXT("Bin"), FVector2D(5000.0, 0.0), nullptr, FString(), 3);
	const FDreamCityId Bench = Ground.Add(TEXT("Bench"), FVector2D(5030.0, 0.0), nullptr, FString(), 4);
	// A stain on the bench: a decal keeps nothing away and is kept from nothing.
	FDreamCityGrammarSettle Decal;
	Decal.Stage = EDreamCitySettleStage::Decal;
	const FDreamCityId Stain = Ground.Add(TEXT("Stain"), FVector2D(5030.0, 0.0), &Decal);
	const FDreamCitySettleReport Report = Ground.Settle(&Rules);
	TestTrue(TEXT("the lamp stays and the tree goes"), Ground.Find(Lamp) && !Ground.Find(Tree));
	TestTrue(TEXT("the bench stays and the bin goes"), Ground.Find(Bench) && !Ground.Find(Bin));
	TestTrue(TEXT("the stain stays"), Ground.Find(Stain) != nullptr);
	const FDreamCitySettleLeft* Left = Report.Left.FindByPredicate([&Tree](const FDreamCitySettleLeft& Each) { return Each.Id == Tree; });
	TestTrue(TEXT("the tree was too near the lamp"), Left && Left->Reason == EDreamCitySettleReason::Apart && Left->Other == Lamp && Left->What == TEXT("lamp"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleSameTest, "DreamCity.Settle.TheSameCitySettlesTheSameToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleSameTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity First = BuildTown(*this, TEXT("Settle = Test;"));
	const FDreamCityBuiltCity Second = BuildTown(*this, TEXT("Settle = Test;"));
	const TMap<FDreamCityId, FTransform> A = PiecesOf(First);
	const TMap<FDreamCityId, FTransform> B = PiecesOf(Second);
	bool bSame = A.Num() == B.Num() && A.Num() > 0;
	for (const TPair<FDreamCityId, FTransform>& Each : A)
	{
		const FTransform* Other = B.Find(Each.Key);
		bSame &= Other && Other->Equals(Each.Value, 0.0);
	}
	TestTrue(FString::Printf(TEXT("built twice, the same pieces where they were (%d)"), A.Num()), bSame);

	// The dressing settled again in the other order: the same, for its order is the city's, not the list's.
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Bare = BuildTown(*this, FString(), &City);
	const FDreamCityGrammarIR* Table = City.Grammars.Find(TEXT("Test"));
	if (!TestNotNull(TEXT("the table"), Table))
	{
		return false;
	}
	const auto SlotOf = [&City](const FName Profile, const FName Slot) -> const FDreamCityKitSlot*
	{
		const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Profile);
		const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
		const int32 Index = Kit ? Kit->FindSlot(Slot) : INDEX_NONE;
		return Index == INDEX_NONE ? nullptr : &Kit->Slots[Index];
	};
	FDreamCitySettleInputs Inputs;
	Inputs.Rules = &Table->Settle;
	Inputs.Classes = City.Definition.Classes;
	Inputs.bKeepRight = City.Definition.bKeepRight;
	TArray<FDreamCityDressedStreet> Forward = Bare.Streets;
	TArray<FDreamCityDressedStreet> Backward = Bare.Streets;
	Algo::Reverse(Backward);
	const FDreamCitySettleReport One = DreamCity::Settle(Forward, Bare.Layout, Inputs, SlotOf);
	const FDreamCitySettleReport Other = DreamCity::Settle(Backward, Bare.Layout, Inputs, SlotOf);
	TMap<FDreamCityId, FTransform> Ahead;
	TMap<FDreamCityId, FTransform> Behind;
	for (const TArray<FDreamCityDressedStreet>* Streets : { &Forward, &Backward })
	{
		for (const FDreamCityDressedStreet& Street : *Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				(Streets == &Forward ? Ahead : Behind).Add(Instance.Instance, Instance.Transform);
			}
		}
	}
	bool bOrder = Ahead.Num() == Behind.Num() && One.Left.Num() == Other.Left.Num() && One.Moved == Other.Moved;
	for (const TPair<FDreamCityId, FTransform>& Each : Ahead)
	{
		const FTransform* There = Behind.Find(Each.Key);
		bOrder &= There && There->Equals(Each.Value, 0.0);
	}
	TestTrue(FString::Printf(TEXT("whatever order the dressing comes in (%s)"), *One.Summary()), bOrder);

	// Pieces strewn far nearer than the table keeps them, laid in one order and in the other: the same kept, where they were.
	const FDreamCitySettleRules Rules = Table->Settle;
	const auto Strew = [&Rules](const bool bBackward, FDreamCitySettleReport& OutReport)
	{
		FGround Ground;
		const FName Slots[] = { TEXT("Lamp"), TEXT("Tree"), TEXT("Bench"), TEXT("Bin") };
		for (int32 Index = 0; Index < 60; ++Index)
		{
			Ground.Add(Slots[Index * 7 % 4], FVector2D(Index % 10 * 150.0 + (Index * 37 % 11) * 7.0, Index / 10 * 150.0 + (Index * 53 % 13) * 5.0));
		}
		if (bBackward)
		{
			Algo::Reverse(Ground.Streets[0].Output.Instances);
		}
		OutReport = Ground.Settle(&Rules);
		return Ground;
	};
	FDreamCitySettleReport Once;
	FDreamCitySettleReport Again;
	const FGround Forth = Strew(false, Once);
	const FGround Back = Strew(true, Again);
	bool bStrewn = Forth.Streets[0].Output.Instances.Num() == Back.Streets[0].Output.Instances.Num() && Once.Left.Num() > 0;
	for (const FDreamCityGrammarInstance& Each : Forth.Streets[0].Output.Instances)
	{
		const FDreamCityGrammarInstance* There = Back.Find(Each.Instance);
		bStrewn &= There && There->Transform.Equals(Each.Transform, 0.0);
	}
	TestTrue(FString::Printf(TEXT("pieces strewn close, in either order (%d left out, then %d)"), Once.Left.Num(), Again.Left.Num()), bStrewn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleLocalTest, "DreamCity.Settle.MovingADoorChangesOnlyWhatIsNearIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleLocalTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// A row of benches and trees 4 m apart and 236 m long, every one of them free to slide 2 m along it, and a door out across it.
	FDreamCityGrammarSettle Slides;
	Slides.Slide = 200.0;
	Slides.Along = FVector::XAxisVector;
	const auto Lay = [&Slides](const double Door)
	{
		FGround Ground;
		for (int32 Index = 0; Index < 60; ++Index)
		{
			Ground.Add(Index % 3 == 0 ? TEXT("Tree") : TEXT("Bench"), FVector2D(Index * 400.0, 0.0), &Slides);
		}
		Ground.AddDoor(FVector2D(Door, 300.0), FVector2D(Door, -300.0));
		return Ground;
	};
	FGround Here = Lay(1200.0);
	FGround There = Lay(1600.0);
	FDreamCitySettleRules Doors = Rules;
	Here.Settle(&Doors);
	There.Settle(&Doors);
	int32 Far = 0;
	int32 Changed = 0;
	int32 Near = 0;
	for (const FDreamCityGrammarInstance& Each : Here.Streets[0].Output.Instances)
	{
		const FDreamCityGrammarInstance* Other = There.Find(Each.Instance);
		const double X = Each.Transform.GetLocation().X;
		if (X > 1600.0 + 5000.0)
		{
			++Far;
			Changed += Other && Other->Transform.Equals(Each.Transform, 0.0) ? 0 : 1;
		}
		else
		{
			Near += Other && Other->Transform.Equals(Each.Transform, 0.0) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("there is a row beyond 50 m of either door (%d)"), Far), Far > 10);
	TestEqual(TEXT("beyond 50 m of either, to the bit as it was"), Changed, 0);
	TestTrue(FString::Printf(TEXT("near them, the door moved something (%d)"), Near), Near > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleSlideTest, "DreamCity.Settle.APieceSlidesBeforeItIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleSlideTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	FGround Ground;
	// A tree free to slide 3 m along X across a door's way, and one that may not move.
	FDreamCityGrammarSettle Slides;
	Slides.Slide = 300.0;
	Slides.Along = FVector::XAxisVector;
	const FDreamCityId Moving = Ground.Add(TEXT("Tree"), FVector2D(0.0, 0.0), &Slides);
	const FDreamCityId Staying = Ground.Add(TEXT("Tree"), FVector2D(3000.0, 0.0));
	Ground.AddDoor(FVector2D(0.0, 300.0), FVector2D(0.0, -300.0));
	Ground.AddDoor(FVector2D(3000.0, 300.0), FVector2D(3000.0, -300.0));
	const FDreamCitySettleReport Report = Ground.Settle(&Rules);
	const FDreamCityGrammarInstance* Moved = Ground.Find(Moving);
	// Clear of the way: half the way, its margin and half the tree.
	TestTrue(TEXT("the tree that may slide is moved clear of the way, along its row"), Moved && FMath::Abs(Moved->Transform.GetLocation().X) >= 75.0 + 30.0 + 100.0
		&& FMath::Abs(Moved->Transform.GetLocation().X) <= 300.0 && Moved->Transform.GetLocation().Y == 0.0);
	TestTrue(TEXT("the one that may not is left out, for the door's zone"), !Ground.Find(Staying) && Report.Left.Num() == 1 && Report.Left[0].Reason == EDreamCitySettleReason::Zone
		&& Report.Left[0].What == TEXT("Door"));
	TestEqual(TEXT("one moved"), Report.Moved, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleLimitTest, "DreamCity.Settle.ALimitKeepsOneInTheCityAndNoStretchHoldsMoreThanItsCap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleLimitTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	FGround Ground;
	FDreamCityGrammarSettle Kiosk;
	Kiosk.Limits = { TEXT("Kiosk") };
	const FDreamCityId First = Ground.Add(TEXT("Kiosk"), FVector2D(0.0, 0.0), &Kiosk, FString(), 30);
	const FDreamCityId Second = Ground.Add(TEXT("Kiosk"), FVector2D(10000.0, 0.0), &Kiosk, FString(), 20);
	const FDreamCityId Third = Ground.Add(TEXT("Kiosk"), FVector2D(20000.0, 0.0), &Kiosk, FString(), 40);
	const FDreamCitySettleReport Report = Ground.Settle(&Rules);
	TestTrue(TEXT("of three kiosks as large, the least identity's alone"), Ground.Find(Second) && !Ground.Find(First) && !Ground.Find(Third)
		&& Report.LeftFor(EDreamCitySettleReason::Limit) == 2);

	// Lamps every 5 m along the right of a street 100 m long: at most two in any 20 m of it.
	FGround Street;
	FDreamCitySubEdge& Road = Street.Layout.Network.SubEdges.AddDefaulted_GetRef();
	Road.Id = FDreamCityId(EDreamCityIdKind::Edge, 7);
	Road.Points = { FVector(0, 0, 0), FVector(10000, 0, 0) };
	FDreamCityDressedStreet& Dressed = Street.Streets[0];
	Dressed.Source = EDreamCityDressingSource::Street;
	Dressed.SubEdge = 0;
	Dressed.Lot = FDreamCityId();
	TArray<FDreamCityId> Lamps;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Lamps.Add(Street.Add(TEXT("Lamp"), FVector2D(Index * 500.0 + 250.0, -400.0)));
	}
	// And one on the other side, which caps nothing on this one.
	Street.Add(TEXT("Lamp"), FVector2D(250.0, 400.0));
	Street.Settle(&Rules);
	TArray<double> Along;
	int32 Left = 0;
	for (const FDreamCityGrammarInstance& Each : Street.Streets[0].Output.Instances)
	{
		(Each.Transform.GetLocation().Y < 0.0 ? Along.Add_GetRef(Each.Transform.GetLocation().X) : ++Left);
	}
	Along.Sort();
	int32 Over = 0;
	for (int32 Index = 0; Index + 2 < Along.Num(); ++Index)
	{
		Over += Along[Index + 2] - Along[Index] <= 2000.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("some lamps stay on the right (%d)"), Along.Num()), Along.Num() >= 5);
	TestEqual(TEXT("no 20 m of it holds more than two"), Over, 0);
	TestEqual(TEXT("the left's lamp stays"), Left, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleWalkTest, "DreamCity.Settle.AWalkTooNarrowIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleWalkTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	FDreamCityKit Kit;
	Kit.AddSlot(TEXT("Bin"), FVector(50, 50, 90), FVector(25, 25, 0)).Tags.Add(TEXT("bin"));
	// A strip 1 m wide walked along, and another 4 m wide a bin stands in the middle of.
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, TEXT(R"DCG(grammar Walks
{
    Lot -> split(X) "[Narrow][Space][Wide]"
    Narrow(Size = 1m) -> walk(Min = 1.5m)
    Space(Size = 1m, Scalable) -> nil
    Wide(Size = 4m) -> WideWalk Bin
    WideWalk -> walk(Min = 1.5m)
    Bin -> mesh(Kit.Bin, Fit = Center)
}
)DCG"), TEXT("Walks"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Walks"), FVector2D::ZeroVector, 0, 2000, 1000, 0);
	const FDreamCityLayout Layout;
	const FDreamCityFittedGround Fitted(Layout);
	FDreamCityExpandOptions Options;
	Options.bRecordPaths = true;
	FDreamCityDressingGround Ground;
	Ground.Rings.Add({ FVector2D(-100, -100), FVector2D(2100, -100), FVector2D(2100, 1100), FVector2D(-100, 1100) });
	TArray<FDreamCityDressedStreet> Streets = { DreamCity::DressGround(Layout, Fitted, Lot, Ground, INDEX_NONE, false, EDreamCityDressingSource::Yard, Grammar, Kit, Options) };
	TestEqual(TEXT("two walks are marked"), Streets[0].Output.Walks.Num(), 2);
	FDreamCitySettleInputs Inputs;
	Inputs.Rules = &Rules;
	DreamCity::Settle(Streets, Layout, Inputs, [&Kit](FName, const FName Slot) -> const FDreamCityKitSlot* { const int32 Index = Kit.FindSlot(Slot); return Index == INDEX_NONE ? nullptr : &Kit.Slots[Index]; });
	const TArray<FDreamCityDiagnostic>& Said = Streets[0].Output.Diagnostics;
	const FDreamCityDiagnostic* Narrow = Said.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::GrammarCodes::WalkTooNarrow && Each.Line == 4; });
	const FDreamCityDiagnostic* Stood = Said.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::GrammarCodes::InTheWalk && Each.Line == 7; });
	TestTrue(TEXT("the strip a metre wide is too narrow, all along it"), Narrow && Narrow->Count >= 20 && Narrow->Severity == EDreamCityDiagnosticSeverity::Warning);
	TestTrue(TEXT("the bin stands in the wide one"), Stood && Stood->Count >= 1);
	TestFalse(TEXT("which is wide enough beside the bin"), Said.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::GrammarCodes::WalkTooNarrow && Each.Line == 7; }));
	if (!Narrow || !Stood)
	{
		AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Said));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleNoneTest, "DreamCity.Settle.ACityWithoutATableIsAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleNoneTest::RunTest(const FString& Parameters)
{
	// On a street: a tree across a driveway, one whose footprint is clear of it but whose box is not, a bench over a tree --
	// kept apart by nothing -- and a stain across the driveway, a decal.
	FGround Street;
	FDreamCitySubEdge& Road = Street.Layout.Network.SubEdges.AddDefaulted_GetRef();
	Road.Id = FDreamCityId(EDreamCityIdKind::Edge, 7);
	Road.Points = { FVector(0, 0, 0), FVector(10000, 0, 0) };
	Street.Streets[0].Source = EDreamCityDressingSource::Street;
	Street.Streets[0].SubEdge = 0;
	Street.AddDoor(FVector2D(1000.0, -800.0), FVector2D(1000.0, -500.0), true);
	FDreamCityGrammarSettle Small;
	Small.Footprint = FVector2D(20.0, 20.0);
	Street.Streets[0].Output.Instances.Reserve(8);
	const FDreamCityId Across = Street.Add(TEXT("Tree"), FVector2D(1000.0, -650.0));
	const FDreamCityId Boxed = Street.Add(TEXT("Tree"), FVector2D(1240.0, -650.0), &Small);
	const FDreamCityId Tree = Street.Add(TEXT("Tree"), FVector2D(5000.0, -650.0));
	const FDreamCityId Bench = Street.Add(TEXT("Bench"), FVector2D(5050.0, -650.0));
	Street.Kit.Slots[Street.Kit.FindSlot(TEXT("Stain"))].Tags.Add(TEXT("decal"));
	const FDreamCityId Stain = Street.Add(TEXT("Stain"), FVector2D(1000.0, -650.0));
	// The same on ground of its own, which no zone of the built-in table reaches.
	FDreamCityDressedStreet& Plaza = Street.Streets.AddDefaulted_GetRef();
	Plaza.Source = EDreamCityDressingSource::Plaza;
	FDreamCityGrammarInstance& Open = Plaza.Output.Instances.AddDefaulted_GetRef();
	Open.Slot = TEXT("Tree");
	Open.Transform = FTransform(FVector(1000.0, -650.0, 0.0));
	Open.Instance = FDreamCityId(EDreamCityIdKind::Instance, 99);
	Open.Path = TEXT("Lot/Cell[0]/mesh[0]");
	const FDreamCitySettleReport Report = Street.Settle(nullptr);
	TestTrue(TEXT("a tree across the driveway is left out"), !Street.Find(Across));
	TestTrue(TEXT("and one whose box reaches it, whatever footprint it was given"), !Street.Find(Boxed));
	TestTrue(TEXT("a bench over a tree: both kept, nothing kept apart"), Street.Find(Tree) && Street.Find(Bench));
	TestTrue(TEXT("a stain, a decal, kept"), Street.Find(Stain) != nullptr);
	TestEqual(TEXT("the open ground's tree kept"), Street.Streets[1].Output.Instances.Num(), 1);
	TestTrue(TEXT("by the built-in table, nothing moved"), Report.Table.IsNone() && Report.Moved == 0 && Report.LeftFor(EDreamCitySettleReason::Zone) == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleNamedTest, "DreamCity.City.Settle.ACityNamesItsTableOrIsToldWhy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleNamedTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	BuildTown(*this, TEXT("Settle = Nowhere;"), &City);
	TestTrue(TEXT("a table no import holds is said"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::DctCodes::SettleNotFound && Each.Severity == EDreamCityDiagnosticSeverity::Warning && Each.Line > 0;
	}));
	FDreamCityCompiledCity Shop;
	BuildTown(*this, TEXT("Settle = Shop;"), &Shop);
	TestTrue(TEXT("and a grammar named as one"), Shop.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::DctCodes::SettleNotFound && Each.Message.Contains(TEXT("grammar"));
	}));
	const FDreamCityBuiltCity Built = BuildTown(*this, TEXT("Settle = Test;"));
	TestTrue(FString::Printf(TEXT("a table it names settles it (%s)"), *Built.Settled.Summary()), Built.Settled.Table == TEXT("Test") && Built.Settled.Pieces > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleNearTest, "DreamCity.Settle.NearReadsHowFarTheCityMadeThingsAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleNearTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	const FDreamCityBuiltCity Built = BuildTown(*this, FString(), &City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNodes Nodes(Layout, City.Definition.bKeepRight);
	// On the middle of each way out across its sidewalk, of each crossing and of each stop's stretch: nothing between.
	int32 Doors = 0;
	int32 Drives = 0;
	int32 Off = 0;
	for (const FDreamCityConnection& Way : Layout.Connections)
	{
		if (!Way.bConnected)
		{
			continue;
		}
		const bool bFoot = Way.Kind == EDreamCityConnectionKind::Foot;
		(bFoot ? Doors : Drives) += 1;
		const FVector Middle = (Way.StreetLine + (bFoot ? DreamCity::Connections::Kerb(Layout, Way) : Way.To)) * 0.5;
		Off += Nodes.Near(bFoot ? EDreamCityNear::Door : EDreamCityNear::Drive, Middle, 0) < 1.0 ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the town has doors and driveways (%d, %d)"), Doors, Drives), Doors > 0 && Drives > 0);
	TestEqual(TEXT("each on its way out"), Off, 0);
	int32 Crossings = 0;
	for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
	{
		if (Road.StartCrossing.Left.Num() >= 2 && Road.StartCrossing.Right.Num() >= 2)
		{
			++Crossings;
			const FVector Middle = (Road.StartCrossing.Left[0] + Road.StartCrossing.Left.Last() + Road.StartCrossing.Right[0] + Road.StartCrossing.Right.Last()) * 0.25;
			Off += Nodes.Near(EDreamCityNear::Crossing, Middle, 0) == 0.0 ? 0 : 1;
		}
	}
	int32 Stops = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		FDreamCityStreetPiece Piece;
		if (Street.IsStop() && DreamCity::StopPiece(Layout, Street.Line, Street.Stop, City.Definition.bKeepRight, Piece) && Piece.Stations.Num() >= 2)
		{
			++Stops;
			const FVector Middle = Piece.Bend(FTransform(FVector(Piece.Right * 0.5, Piece.Stations.Last() * 0.5, 0.0))).GetLocation();
			Off += Nodes.Near(EDreamCityNear::Stop, Middle, 0) == 0.0 ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the town has crossings and stops (%d, %d)"), Crossings, Stops), Crossings > 0 && Stops > 0);
	TestEqual(TEXT("each read as 0 on it"), Off, 0);
	TestEqual(TEXT("on a junction's face it is 0 to the junction"), Nodes.Near(EDreamCityNear::Junction, FVector(0, 0, 0), 0), 0.0);
	// From a stop's middle out along the road, as far as it goes.
	const double Near = Nodes.Near(EDreamCityNear::Stop, FVector(10000.0, 6000.0, 0.0), 0);
	TestTrue(FString::Printf(TEXT("a block's middle is some way from the nearest stop (%.0f cm)"), Near), Near > 500.0 && Near < DreamCity::NearReach);
	TestEqual(TEXT("and far out of town, as far as it looks"), Nodes.Near(EDreamCityNear::Door, FVector(100000.0, 100000.0, 0.0), 0), DreamCity::NearReach);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleAnchorTest, "DreamCity.Settle.AnAnchorStandsInAZoneAndIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleAnchorTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// A lamp, an anchor, and a bin each in a door's way; and a lamp under what is over the street.
	FGround Ground;
	Ground.AddDoor(FVector2D(0.0, 300.0), FVector2D(0.0, -300.0));
	Ground.AddDoor(FVector2D(1000.0, 300.0), FVector2D(1000.0, -300.0));
	const FDreamCityId Lamp = Ground.Add(TEXT("Lamp"), FVector2D(0.0, 0.0));
	const FDreamCityId Bin = Ground.Add(TEXT("Bin"), FVector2D(1000.0, 0.0));
	const FDreamCityId Under = Ground.Add(TEXT("Lamp"), FVector2D(2000.0, 0.0));
	const FDreamCityCeilings Over(TArray<FDreamCityCeiling>{ FDreamCityCeiling::Level({ FVector2D(1900, -100), FVector2D(2100, -100), FVector2D(2100, 100), FVector2D(1900, 100) }, 400.0, 100.0) });
	const FDreamCitySettleReport Report = Ground.Settle(&Rules, nullptr, &Over);
	TestTrue(TEXT("the lamp stands in the door's way all the same"), Ground.Find(Lamp) != nullptr);
	TestTrue(TEXT("and is said, with the zone"), Report.InZone.Num() == 1 && Report.InZone[0].Id == Lamp && Report.InZone[0].What == TEXT("Door"));
	TestTrue(TEXT("the bin, a filler, is left out"), !Ground.Find(Bin));
	TestTrue(TEXT("a lamp under what is over the street is left out all the same"), !Ground.Find(Under) && Report.LeftFor(EDreamCitySettleReason::Overhead) == 1);
	TestTrue(FString::Printf(TEXT("the summary counts it (%s)"), *Report.Summary()), Report.Summary().Contains(TEXT("1 anchors stand in a zone")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleDoorWalkTest, "DreamCity.Settle.ADoorsWayIsKeptClearOnlyAcrossTheWalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleDoorWalkTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// A sidewalk from its street line at y = 3 m to its kerb at y = -2 m, a door's way out across it at x = 0, and where a walk is
	// marked, the 2 m of it by the street line.
	const auto Lay = [](const bool bWalk)
	{
		FGround Ground;
		Ground.AddDoor(FVector2D(0.0, 300.0), FVector2D(0.0, -200.0));
		if (bWalk)
		{
			FDreamCityGrammarWalk& Walk = Ground.Streets[0].Output.Walks.AddDefaulted_GetRef();
			Walk.Min = 150.0;
			for (double X = -1000.0; X <= 1000.0; X += 50.0)
			{
				Walk.From.Add(FVector(X, 300.0, 0.0));
				Walk.To.Add(FVector(X, 100.0, 0.0));
			}
		}
		return Ground;
	};
	// A bin in the walk before the door, and one by the kerb past the walk.
	FGround Walked = Lay(true);
	const FDreamCityId InTheWalk = Walked.Add(TEXT("Bin"), FVector2D(0.0, 200.0));
	const FDreamCityId ByTheKerb = Walked.Add(TEXT("Bin"), FVector2D(0.0, -100.0));
	Walked.Settle(&Rules);
	TestTrue(TEXT("in the walk before the door, left out"), !Walked.Find(InTheWalk));
	TestTrue(TEXT("by the kerb past the walk, kept"), Walked.Find(ByTheKerb) != nullptr);
	// Where no walk is marked, the way is kept clear to the kerb.
	FGround Bare = Lay(false);
	const FDreamCityId Kerbside = Bare.Add(TEXT("Bin"), FVector2D(0.0, -100.0));
	Bare.Settle(&Rules);
	TestTrue(TEXT("where no walk is marked, a bin by the kerb in the way is left out"), !Bare.Find(Kerbside));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleClearAnchorsTest, "DreamCity.Settle.AZoneThatClearsAnchorsMovesThemOutOrLeavesThemOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleClearAnchorsTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// Two driveways 3 m wide, kept clear half a metre more either side, a lamp across each, the first free to slide 3 m along X;
	// a lamp in a door's way, which keeps anchors; and a lamp where Opening is painted, which clears them.
	FGround Ground;
	Ground.AddDoor(FVector2D(1000.0, 300.0), FVector2D(1000.0, -300.0), true);
	Ground.AddDoor(FVector2D(3000.0, 300.0), FVector2D(3000.0, -300.0), true);
	Ground.AddDoor(FVector2D(5000.0, 300.0), FVector2D(5000.0, -300.0));
	FDreamCityGrammarSettle Slides;
	Slides.Slide = 300.0;
	Slides.Along = FVector::XAxisVector;
	const FDreamCityId Moving = Ground.Add(TEXT("Lamp"), FVector2D(1000.0, 0.0), &Slides);
	const FDreamCityId Staying = Ground.Add(TEXT("Lamp"), FVector2D(3000.0, 0.0));
	const FDreamCityId Kept = Ground.Add(TEXT("Lamp"), FVector2D(5000.0, 0.0));
	const FDreamCityId Painted = Ground.Add(TEXT("Lamp"), FVector2D(200.0, 0.0));
	const FPainted Field;
	const FDreamCitySettleReport Report = Ground.Settle(&Rules, &Field);
	const auto LeftOut = [&Report](const FDreamCityId& Id)
	{
		return Report.Left.FindByPredicate([&Id](const FDreamCitySettleLeft& Each) { return Each.Id == Id; });
	};
	// Clear of the driveway: half its width, its margin and half the lamp.
	const FDreamCityGrammarInstance* Moved = Ground.Find(Moving);
	TestTrue(TEXT("the lamp that may slide is moved out of the driveway, along its row"), Moved && FMath::Abs(Moved->Transform.GetLocation().X - 1000.0) >= 150.0 + 50.0 + 20.0
		&& FMath::Abs(Moved->Transform.GetLocation().X - 1000.0) <= 300.0 && Moved->Transform.GetLocation().Y == 0.0);
	const FDreamCitySettleLeft* Out = LeftOut(Staying);
	TestTrue(TEXT("the one that may not is left out, for the driveway, and said an anchor"), !Ground.Find(Staying) && Out && Out->Reason == EDreamCitySettleReason::Zone
		&& Out->What == TEXT("Drive") && Out->Stage == EDreamCitySettleStage::Anchor);
	const FDreamCitySettleLeft* Unpainted = LeftOut(Painted);
	TestTrue(TEXT("the lamp where Opening is painted is left out, for it"), !Ground.Find(Painted) && Unpainted && Unpainted->What == TEXT("Painted"));
	const FDreamCityGrammarInstance* InTheWay = Ground.Find(Kept);
	TestTrue(TEXT("the lamp in the door's way stands where it was laid, and is said"), InTheWay && InTheWay->Transform.GetLocation().X == 5000.0
		&& Report.InZone.Num() == 1 && Report.InZone[0].Id == Kept && Report.InZone[0].What == TEXT("Door"));
	TestEqual(TEXT("one moved"), Report.Moved, 1);
	TestTrue(FString::Printf(TEXT("the summary counts the anchors left out of a zone apart (%s)"), *Report.Summary()),
		Report.Summary().Contains(TEXT("2 in a zone, 2 of them anchors")));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleRankTest, "DreamCity.Settle.APieceCountsAgainstEveryLimitItNamesAndOfAStageTheHigherRankGoesFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleRankTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	FDreamCityGrammarSettle Kiosk;
	Kiosk.Limits = { TEXT("Kiosk") };
	// Three kiosks as large, one in the city at most, the one of the greatest identity ranked higher: of one stage the higher
	// is placed first, so it is the one kept, not the least identity's.
	FGround Ranked;
	FDreamCityGrammarSettle High = Kiosk;
	High.Rank = 1.0;
	const FDreamCityId Low = Ranked.Add(TEXT("Kiosk"), FVector2D(10000.0, 0.0), &Kiosk, FString(), 20);
	Ranked.Add(TEXT("Kiosk"), FVector2D(0.0, 0.0), &Kiosk, FString(), 30);
	const FDreamCityId Higher = Ranked.Add(TEXT("Kiosk"), FVector2D(20000.0, 0.0), &High, FString(), 40);
	Ranked.Settle(&Rules);
	TestTrue(TEXT("ranked higher, the greater identity is kept and the least left out"), Ranked.Find(Higher) && !Ranked.Find(Low));

	// Pieces counting against two limits stand only where both have room, and count against both: two stalls in the city
	// at most and one kiosk.
	FGround Both;
	FDreamCityGrammarSettle Stall;
	Stall.Limits = { TEXT("Stall") };
	FDreamCityGrammarSettle StallKiosk;
	StallKiosk.Limits = { TEXT("Stall"), TEXT("Kiosk") };
	const FDreamCityId OneStall = Both.Add(TEXT("Kiosk"), FVector2D(0.0, 0.0), &Stall, FString(), 10);
	const FDreamCityId StallAndKiosk = Both.Add(TEXT("Kiosk"), FVector2D(10000.0, 0.0), &StallKiosk, FString(), 20);
	const FDreamCityId ThirdStall = Both.Add(TEXT("Kiosk"), FVector2D(20000.0, 0.0), &Stall, FString(), 30);
	const FDreamCityId SecondKiosk = Both.Add(TEXT("Kiosk"), FVector2D(30000.0, 0.0), &Kiosk, FString(), 40);
	const FDreamCitySettleReport Counted = Both.Settle(&Rules);
	const auto LeftFor = [&Counted](const FDreamCityId& Id) { return Counted.Left.FindByPredicate([&Id](const FDreamCitySettleLeft& Each) { return Each.Id == Id; }); };
	TestTrue(TEXT("a stall, and a stall that is a kiosk too, stand"), Both.Find(OneStall) && Both.Find(StallAndKiosk));
	TestTrue(TEXT("a third stall is left out, for the stalls"), !Both.Find(ThirdStall) && LeftFor(ThirdStall) && LeftFor(ThirdStall)->What == TEXT("Stall"));
	TestTrue(TEXT("a kiosk after the stall that is one is left out, for the kiosks"), !Both.Find(SecondKiosk) && LeftFor(SecondKiosk) && LeftFor(SecondKiosk)->What == TEXT("Kiosk"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleTerritoryTest, "DreamCity.Life.Occupy.APieceKeepsToItsGroundAndOthersKeepOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleTerritoryTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	// Ground held by two occupants, the second over the first's edge and crossed by a walk: the first 4 m square, the second
	// 4 m from 3 m along, the walk across its last metre.
	const auto Lay = []()
	{
		FGround Ground;
		FDreamCityGrammarOutput& Output = Ground.Streets[0].Output;
		const auto Hold = [&Output](const uint64 Owner, const double From, const double To)
		{
			FDreamCityGrammarTerritory& Held = Output.Territories.AddDefaulted_GetRef();
			Held.Owner = FDreamCityId(EDreamCityIdKind::Scope, Owner);
			Held.Ring = { FVector(From, 0.0, 0.0), FVector(To, 0.0, 0.0), FVector(To, 400.0, 0.0), FVector(From, 400.0, 0.0) };
		};
		Hold(1, 0.0, 400.0);
		Hold(2, 300.0, 700.0);
		FDreamCityGrammarWalk& Walk = Output.Walks.AddDefaulted_GetRef();
		Walk.Min = 50.0;
		for (double Y = -100.0; Y <= 500.0; Y += 50.0)
		{
			Walk.From.Add(FVector(600.0, Y, 0.0));
			Walk.To.Add(FVector(700.0, Y, 0.0));
		}
		return Ground;
	};
	FDreamCityGrammarSettle First;
	First.Territory = 0;
	FDreamCityGrammarSettle Second;
	Second.Territory = 1;
	FDreamCityGrammarSettle Sliding = Second;
	Sliding.Slide = 200.0;
	Sliding.Along = FVector::XAxisVector;
	FDreamCityGrammarSettle Bench;
	Bench.Stage = EDreamCitySettleStage::Fixture;

	// Kept clear for each occupant's own, but for lamps.
	FDreamCitySettleRules Keeping = Rules;
	FDreamCitySettleZoneRule& Kept = Keeping.Zones.AddDefaulted_GetRef();
	Kept.Zone = EDreamCitySettleZone::Territory;
	Kept.Allow = { TEXT("lamp") };
	FGround Ground = Lay();
	const FDreamCityId Seat = Ground.Add(TEXT("Bench"), FVector2D(100.0, 200.0), &First);
	const FDreamCityId Bin = Ground.Add(TEXT("Bin"), FVector2D(60.0, 200.0), &First);
	const FDreamCityId OnTheFirsts = Ground.Add(TEXT("Bin"), FVector2D(350.0, 200.0), &Second);
	const FDreamCityId OnItsOwn = Ground.Add(TEXT("Bin"), FVector2D(450.0, 200.0), &Second);
	const FDreamCityId OnTheWalk = Ground.Add(TEXT("Bin"), FVector2D(650.0, 200.0), &Second);
	const FDreamCityId Slides = Ground.Add(TEXT("Bin"), FVector2D(350.0, 80.0), &Sliding);
	const FDreamCityId Stranger = Ground.Add(TEXT("Bench"), FVector2D(200.0, 330.0), &Bench);
	const FDreamCityId Lamp = Ground.Add(TEXT("Lamp"), FVector2D(380.0, 380.0));
	const FDreamCitySettleReport Report = Ground.Settle(&Keeping);
	const auto LeftFor = [&Report](const FDreamCityId& Id) { return Report.Left.FindByPredicate([&Id](const FDreamCitySettleLeft& Each) { return Each.Id == Id; }); };

	// The ground as settled: the first's whole, the second's between the first's and the walk.
	if (TestEqual(TEXT("two grounds held"), Report.Territories.Num(), 2))
	{
		const auto AreaOf = [](const FDreamCitySettleTerritory& Territory)
		{
			double Area = 0.0;
			for (const TArray<FVector2D>& Ring : Territory.Ground)
			{
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					Area += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]) * 0.5;
				}
			}
			return FMath::Abs(Area);
		};
		TestTrue(FString::Printf(TEXT("the first holds its 4 m by 4 m (%.0f cm2)"), AreaOf(Report.Territories[0])), Report.Territories[0].Owner == FDreamCityId(EDreamCityIdKind::Scope, 1)
			&& FMath::IsNearlyEqual(AreaOf(Report.Territories[0]), 160000.0, 1.0));
		TestTrue(FString::Printf(TEXT("the second 2 m by 4 m, less the first's and the walk (%.0f cm2)"), AreaOf(Report.Territories[1])),
			FMath::IsNearlyEqual(AreaOf(Report.Territories[1]), 80000.0, 1.0));
	}
	TestTrue(TEXT("one occupant's pieces stand together, over one another"), Ground.Find(Seat) && Ground.Find(Bin));
	TestTrue(TEXT("the second's on the first's ground is left out, off its own"), !Ground.Find(OnTheFirsts) && LeftFor(OnTheFirsts)
		&& LeftFor(OnTheFirsts)->Reason == EDreamCitySettleReason::Territory);
	TestTrue(TEXT("on its own, kept"), Ground.Find(OnItsOwn) != nullptr);
	TestTrue(TEXT("on the walk across it, left out"), !Ground.Find(OnTheWalk) && LeftFor(OnTheWalk) && LeftFor(OnTheWalk)->Reason == EDreamCitySettleReason::Territory);
	const FDreamCityGrammarInstance* Slid = Ground.Find(Slides);
	TestTrue(TEXT("one that may slide moves onto its own"), Slid && Slid->Transform.GetLocation().X >= 425.0 && Slid->Transform.GetLocation().X <= 550.0);
	TestTrue(TEXT("a stranger is kept off an occupant's ground"), !Ground.Find(Stranger) && LeftFor(Stranger) && LeftFor(Stranger)->Reason == EDreamCitySettleReason::Zone
		&& LeftFor(Stranger)->What == TEXT("Territory"));
	TestTrue(TEXT("a lamp the zone allows stands"), Ground.Find(Lamp) != nullptr);
	TestTrue(FString::Printf(TEXT("the summary says so (%s)"), *Report.Summary()), Report.Summary().Contains(TEXT("2 occupants hold ground, 2 of their pieces left out off it")));

	// With no Territory zone, a stranger stands on it.
	FGround Open = Lay();
	const FDreamCityId Again = Open.Add(TEXT("Bench"), FVector2D(200.0, 330.0), &Bench);
	Open.Settle(&Rules);
	TestTrue(TEXT("with no Territory zone a stranger stands"), Open.Find(Again) != nullptr);
	return true;
}

#endif
