// Copyright DreamMoon. All Rights Reserved.

// How much a layout moves when its input does, by next to nothing: every point drawn by hand nudged by the last bit of
// its coordinates, or by a tenth of a millimetre, each its own way. The network and the blocks keep every identity and the
// lots kept draw the same grammars. Moved by its last bits a layout is the same, lot for lot -- a difference is the layout
// breaking a tie by rounding: a hand that drags a point by nothing must not renumber the city. Moved by a tenth of a
// millimetre, a real move, few of its lots come or go, held to what it does today (Layout.md, A nudged input).

#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityProject.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPerturbationTests
{
	using namespace DreamCityTests;

	/** How far a point moves: by the last bit of each coordinate, or by a distance, cm, each its own way. */
	struct FNudge
	{
		bool bLastBit = false;
		double Distance = 0.0;
		FRandomStream Stream{ 7 };

		double Bit(const double Value)
		{
			return std::nextafter(Value, Stream.FRand() < 0.5f ? -HUGE_VAL : HUGE_VAL);
		}

		void Move(double& X, double& Y)
		{
			if (bLastBit)
			{
				X = Bit(X);
				Y = Bit(Y);
				return;
			}
			const double Angle = Stream.FRand() * UE_DOUBLE_TWO_PI;
			X += Distance * FMath::Cos(Angle);
			Y += Distance * FMath::Sin(Angle);
		}

		void Move(FVector& Point) { Move(Point.X, Point.Y); }
		void Move(FVector2D& Point) { Move(Point.X, Point.Y); }

		template <typename T>
		void MoveAll(TArray<T>& Points)
		{
			for (T& Point : Points)
			{
				Move(Point);
			}
		}
	};

	/** What a layout keeps of itself when its input is nudged. */
	struct FReport
	{
		FString Counts;
		FSurvival Survival;
		bool bSameCounts = false;
		int32 Nodes = 0;
		int32 NodesMoved = 0;
		double NodeMost = 0.0;
		double NodeMostAcross = 0.0;
		double NodeMostUp = 0.0;
		int32 Lots = 0;
		int32 LotsMoved = 0;
		int32 LotsReshaped = 0;
		double LotMost = 0.0;
		int32 GrammarsChanged = 0;
		/** Each lot lost or gained, and of which block. */
		TArray<FString> Blocks;

		bool NetworkKept() const
		{
			return Survival.ParentEdges.Unchanged() && Survival.Nodes.Unchanged() && Survival.SubEdges.Unchanged() && Survival.Blocks.Unchanged();
		}

		FString Describe() const
		{
			return FString::Printf(TEXT("%s; parent edges %s, nodes %s, sub-edges %s, blocks %s, lots %s; nodes moved over 1 cm %d of %d (most %.4f cm: %.4f across, %.4f up); ")
				TEXT("lots moved over 1 cm %d of %d (most %.4f cm), %d with another number of corners; %d lots draw another grammar"),
				*Counts, *Survival.ParentEdges.Describe(), *Survival.Nodes.Describe(), *Survival.SubEdges.Describe(), *Survival.Blocks.Describe(),
				*Survival.Lots.Describe(), NodesMoved, Nodes, NodeMost, NodeMostAcross, NodeMostUp, LotsMoved, Lots, LotMost, LotsReshaped, GrammarsChanged);
		}
	};

	double AreaOf(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return FMath::Abs(Twice) * 0.5;
	}

	FString CountsOf(const FDreamCityLayout& Layout)
	{
		return FString::Printf(TEXT("%d nodes, %d sub-edges, %d blocks, %d lots"), Layout.Network.Nodes.Num(), Layout.Network.SubEdges.Num(), Layout.Blocks.Num(), Layout.Lots.Num());
	}

	FReport Compare(const FDreamCityLayout& Before, const FDreamCityLayout& After)
	{
		FReport Report;
		Report.Counts = CountsOf(Before) + TEXT(" -> ") + CountsOf(After);
		Report.bSameCounts = CountsOf(Before) == CountsOf(After);
		Report.Survival = CompareLayouts(Before, After);
		for (const TPair<const TArray<FDreamCityId>*, const FDreamCityLayout*>& Side : { TPair<const TArray<FDreamCityId>*, const FDreamCityLayout*>(&Report.Survival.Lots.Removed, &Before),
			TPair<const TArray<FDreamCityId>*, const FDreamCityLayout*>(&Report.Survival.Lots.Added, &After) })
		{
			for (const FDreamCityId& Id : *Side.Key)
			{
				const FDreamCityLot& Lot = Side.Value->Lots[Side.Value->FindLot(Id)];
				Report.Blocks.Add(FString::Printf(TEXT("%s %s of block %s: %s ordinal %d, %d corners, %.1f m2"), Side.Value == &Before ? TEXT("lost") : TEXT("gained"), *Id.ToString(),
					*Lot.Face.ToString(), Lot.bInner ? TEXT("inner") : TEXT("frontage"), Lot.Ordinal, Lot.Polygon.Num(), AreaOf(Lot.Polygon) / 10000.0));
			}
		}

		TMap<FDreamCityId, FVector> Nodes;
		for (const FDreamCityNode& Node : After.Network.Nodes)
		{
			Nodes.Add(Node.Id, Node.Position);
		}
		for (const FDreamCityNode& Node : Before.Network.Nodes)
		{
			if (const FVector* Moved = Nodes.Find(Node.Id))
			{
				const double Distance = FVector::Dist(Node.Position, *Moved);
				++Report.Nodes;
				Report.NodesMoved += Distance > 1.0 ? 1 : 0;
				Report.NodeMost = FMath::Max(Report.NodeMost, Distance);
				Report.NodeMostAcross = FMath::Max(Report.NodeMostAcross, FVector::Dist2D(Node.Position, *Moved));
				Report.NodeMostUp = FMath::Max(Report.NodeMostUp, FMath::Abs(Node.Position.Z - Moved->Z));
			}
		}

		TMap<FDreamCityId, const FDreamCityLot*> Lots;
		for (const FDreamCityLot& Lot : After.Lots)
		{
			Lots.Add(Lot.Id, &Lot);
		}
		for (const FDreamCityLot& Lot : Before.Lots)
		{
			const FDreamCityLot* const* Found = Lots.Find(Lot.Id);
			if (!Found)
			{
				continue;
			}
			const FDreamCityLot& Moved = **Found;
			++Report.Lots;
			Report.GrammarsChanged += Lot.Grammar != Moved.Grammar ? 1 : 0;
			if (Lot.Polygon.Num() != Moved.Polygon.Num())
			{
				++Report.LotsReshaped;
				continue;
			}
			double Most = 0.0;
			for (int32 Corner = 0; Corner < Lot.Polygon.Num(); ++Corner)
			{
				Most = FMath::Max(Most, FVector2D::Distance(Lot.Polygon[Corner], Moved.Polygon[Corner]));
			}
			Report.LotsMoved += Most > 1.0 ? 1 : 0;
			Report.LotMost = FMath::Max(Report.LotMost, Most);
		}

		return Report;
	}

	/** Whether two layouts name the same streets, each of the same parent edges in the same order (Layout.md, Named streets),
	 *  by the same name (City.md, Streets and names); where not, the first that differs. */
	bool SameStreets(const FDreamCityLayout& A, const FDreamCityLayout& B, FString& OutWhy)
	{
		if (A.NamedStreets.Num() != B.NamedStreets.Num())
		{
			OutWhy = FString::Printf(TEXT("%d streets, then %d"), A.NamedStreets.Num(), B.NamedStreets.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.NamedStreets.Num(); ++Index)
		{
			const FDreamCityNamedStreet& Was = A.NamedStreets[Index];
			const FDreamCityNamedStreet& Now = B.NamedStreets[Index];
			bool bSame = Was.Id == Now.Id && Was.Parents.Num() == Now.Parents.Num() && Was.Forward == Now.Forward;
			for (int32 Parent = 0; bSame && Parent < Was.Parents.Num(); ++Parent)
			{
				bSame = A.Network.ParentEdges[Was.Parents[Parent]].Id == B.Network.ParentEdges[Now.Parents[Parent]].Id;
			}
			if (!bSame)
			{
				OutWhy = FString::Printf(TEXT("street %s, then %s"), *Was.Id.ToString(), *Now.Id.ToString());
				return false;
			}
			if (Was.Name != Now.Name)
			{
				OutWhy = FString::Printf(TEXT("street %s named %s, then %s"), *Was.Id.ToString(), *Was.Name, *Now.Name);
				return false;
			}
		}
		return true;
	}

	/** Of the doors and doorless lots two layouts both have -- by their addresses' identities -- how many are given another street
	 *  or number (City.md, Addresses); the first of them in OutWhy. */
	int32 AddressesChanged(const FDreamCityLayout& A, const FDreamCityLayout& B, int32& OutBoth, FString& OutWhy)
	{
		TMap<FDreamCityId, const FDreamCityAddress*> Then;
		for (const FDreamCityAddress& Address : B.Addresses)
		{
			Then.Add(Address.Id, &Address);
		}
		int32 Changed = 0;
		OutBoth = 0;
		for (const FDreamCityAddress& Was : A.Addresses)
		{
			const FDreamCityAddress* const* Now = Then.Find(Was.Id);
			if (!Now)
			{
				continue;
			}
			++OutBoth;
			const bool bSame = A.NamedStreets[Was.Street].Id == B.NamedStreets[(*Now)->Street].Id && Was.Number == (*Now)->Number && Was.Sub == (*Now)->Sub;
			if (!bSame && Changed++ == 0)
			{
				OutWhy = FString::Printf(TEXT("%s numbered %d-%d, then %d-%d"), *Was.Id.ToString(), Was.Number, Was.Sub, (*Now)->Number, (*Now)->Sub);
			}
		}
		return Changed;
	}

	FDreamCityLayoutInput Nudged(FDreamCityLayoutInput Input, FNudge Nudge)
	{
		for (FDreamCityRoad& Road : Input.Roads)
		{
			Nudge.MoveAll(Road.Points);
		}
		return Input;
	}

	/** Every point the definition draws by hand nudged: roads, water, walls, areas and lines, landmarks, decks and rails. */
	FDreamCityCompiledCity Nudged(FDreamCityCompiledCity City, FNudge Nudge)
	{
		FDreamCityDefinition& Definition = City.Definition;
		for (FDreamCityRoad& Road : Definition.Roads)
		{
			Nudge.MoveAll(Road.Points);
		}
		for (FDreamCityWater& Water : Definition.Waters)
		{
			Nudge.MoveAll(Water.Points);
		}
		for (FDreamCityWall& Wall : Definition.Walls)
		{
			Nudge.MoveAll(Wall.Points);
		}
		for (TPair<FName, TArray<FVector2D>>& Area : Definition.Areas)
		{
			Nudge.MoveAll(Area.Value);
		}
		for (TPair<FName, TArray<TArray<FVector2D>>>& Line : Definition.Lines)
		{
			for (TArray<FVector2D>& Points : Line.Value)
			{
				Nudge.MoveAll(Points);
			}
		}
		for (FDreamCityLandmark& Landmark : Definition.Landmarks)
		{
			Nudge.MoveAll(Landmark.Footprint);
		}
		for (FDreamCityDeckDefinition& Deck : Definition.Decks)
		{
			Nudge.MoveAll(Deck.Outline);
		}
		for (FDreamCityRailLine& Rail : Definition.Rails)
		{
			Nudge.MoveAll(Rail.Points);
		}
		return City;
	}

	FNudge LastBit()
	{
		FNudge Nudge;
		Nudge.bLastBit = true;
		return Nudge;
	}

	/** Every point moved by Distance, each its own way, the ways drawn from a stream of the Way given. */
	FNudge By(const double Distance, const int32 Way = 7)
	{
		FNudge Nudge;
		Nudge.Distance = Distance;
		Nudge.Stream = FRandomStream(Way);
		return Nudge;
	}

	/** How many ways a tenth of a millimetre is tried: one way is one draw of which thresholds the move tips, too few to say
	 *  how a layout fares. */
	constexpr int32 Ways = 8;

	FDreamCityCompiledCity Island(FAutomationTestBase& Test)
	{
		FString File;
		FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Island"), TEXT(".dct"), File);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	/** The island, its streets named from a table of its own -- which the library's island names none of -- so that its names
	 *  are nudged with it. */
	FDreamCityCompiledCity Named(FDreamCityCompiledCity City)
	{
		const FDreamCityDcgResult Table = DreamCity::Dcg::Compile(TEXT(R"DCG(names Isle
{
    Stems = { "Alder", "Aspen", "Beech", "Birch", "Cedar", "Elm", "Fir", "Hawthorn", "Hazel", "Holly", "Juniper", "Larch",
              "Linden", "Maple", "Oak", "Pine", "Poplar", "Rowan", "Spruce", "Willow", "Yew" };
    Formats { Arterial = "{stem} Avenue"; Collector = "{stem} Street"; Local = "{parent} Lane {n}"; }
}
)DCG"), TEXT("Isle.dcg"));
		if (Table.Grammars.Num() == 1 && Table.Diagnostics.IsEmpty())
		{
			City.Grammars.Add(Table.Grammars[0].Name, Table.Grammars[0]);
			City.Definition.Names = Table.Grammars[0].Name;
		}
		return City;
	}
}

using namespace DreamCityPerturbationTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPerturbedLayoutTest, "DreamCity.Layout.Perturbation.ANudgedInputKeepsTheTopologyAndEveryIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPerturbedLayoutTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = MixedInput();
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	int32 Total = 0;
	for (int32 Way = 0; Way <= Ways; ++Way)
	{
		// Way 0 the last bit; the rest a tenth of a millimetre, each their own way.
		const bool bLastBit = Way == 0;
		const FString Name = bLastBit ? FString(TEXT("the last bit")) : FString::Printf(TEXT("a tenth of a millimetre, way %d"), Way);
		const FDreamCityLayout Again = RunLayout(*this, Nudged(Input, bLastBit ? LastBit() : By(0.01, Way)));
		const FReport Report = Compare(Layout, Again);
		AddInfo(FString::Printf(TEXT("%s: %s"), *Name, *Report.Describe()));
		FString StreetsWhy;
		const bool bSameStreets = SameStreets(Layout, Again, StreetsWhy);
		TestTrue(FString::Printf(TEXT("%s: every street keeps its identity and its parent edges (%s)"), *Name, *StreetsWhy), bSameStreets);
		for (int32 Block = 0; Block < FMath::Min(Report.Blocks.Num(), 4); ++Block)
		{
			AddInfo(Report.Blocks[Block]);
		}
		TestTrue(FString::Printf(TEXT("%s: the network and the blocks keep every identity"), *Name), Report.NetworkKept());
		TestTrue(FString::Printf(TEXT("%s: the nodes stay put (most %.4f cm)"), *Name, Report.NodeMost), Report.NodeMost <= 1.0);
		TestEqual(FString::Printf(TEXT("%s: every lot kept draws its grammar"), *Name), Report.GrammarsChanged, 0);
		const int32 Changed = Report.Survival.Lots.Removed.Num() + Report.Survival.Lots.Added.Num();
		if (bLastBit)
		{
			// The last bits are no move: every boolean snaps to one grid, and they snap where they did (Layout.md, A nudged input).
			TestTrue(FString::Printf(TEXT("the last bit: every lot kept, and where it was (%d come or go, %d moved, %d with another number of corners)"), Changed,
				Report.LotsMoved, Report.LotsReshaped), Changed == 0 && Report.LotsMoved == 0 && Report.LotsReshaped == 0);
			continue;
		}
		Total += Changed;
	}
	// A tenth of a millimetre is a move: a frontage a hair longer or shorter leaves room for a lot more or less, and a scrap or
	// the land within a block can tip over a threshold. On average over the ways, what it does today a ceiling, so that worse
	// shows.
	TestTrue(FString::Printf(TEXT("a tenth of a millimetre: few lots come or go (%.1f of %d on average)"), double(Total) / Ways, Layout.Lots.Num()),
		Total * 100 <= Layout.Lots.Num() * 2 * Ways);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPerturbedCityTest, "DreamCity.City.Perturbation.TheIslandNudgedKeepsItsNetworkAndBlocksAndMostOfItsLots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPerturbedCityTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Named(Island(*this));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	AddInfo(CountsOf(Built.Layout));
	TestTrue(TEXT("the island's streets are named"), Built.Layout.NamedStreets.ContainsByPredicate([](const FDreamCityNamedStreet& Each)
	{
		return Each.NameSource == EDreamCityStreetNameSource::Auto && Each.Name.Contains(TEXT(" Lane "));
	}));
	TestTrue(FString::Printf(TEXT("the island's doors are numbered (%d addresses)"), Built.Layout.Addresses.Num()), Built.Layout.Addresses.Num() > 100);
	int32 Total = 0;
	int32 Renumbered = 0;
	int32 Numbered = 0;
	for (int32 Way = 0; Way <= Ways; ++Way)
	{
		const bool bLastBit = Way == 0;
		const FString Name = bLastBit ? FString(TEXT("the last bit")) : FString::Printf(TEXT("a tenth of a millimetre, way %d"), Way);
		const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(Nudged(City, bLastBit ? LastBit() : By(0.01, Way)));
		const FReport Report = Compare(Built.Layout, Again.Layout);
		AddInfo(FString::Printf(TEXT("%s: %s"), *Name, *Report.Describe()));
		FString StreetsWhy;
		const bool bSameStreets = SameStreets(Built.Layout, Again.Layout, StreetsWhy);
		TestTrue(FString::Printf(TEXT("%s: every street keeps its identity and its parent edges (%s)"), *Name, *StreetsWhy), bSameStreets);
		int32 Both = 0;
		FString AddressWhy;
		const int32 Otherwise = AddressesChanged(Built.Layout, Again.Layout, Both, AddressWhy);
		AddInfo(FString::Printf(TEXT("%s: %d of the %d addresses both have numbered otherwise%s%s"), *Name, Otherwise, Both, Otherwise > 0 ? TEXT(": ") : TEXT(""), *AddressWhy));
		if (bLastBit)
		{
			TestTrue(FString::Printf(TEXT("the last bit: every address kept, as it was (%d of %d, then %d)"), Both, Built.Layout.Addresses.Num(), Again.Layout.Addresses.Num()),
				Otherwise == 0 && Both == Built.Layout.Addresses.Num() && Both == Again.Layout.Addresses.Num());
		}
		else
		{
			Renumbered += Otherwise;
			Numbered += Both;
		}
		for (int32 Block = 0; Block < FMath::Min(Report.Blocks.Num(), 4); ++Block)
		{
			AddInfo(Report.Blocks[Block]);
		}
		TestTrue(FString::Printf(TEXT("%s: the network and the blocks keep every identity"), *Name), Report.NetworkKept());
		TestEqual(FString::Printf(TEXT("%s: every lot kept draws its grammar"), *Name), Report.GrammarsChanged, 0);
		TestTrue(FString::Printf(TEXT("%s: the nodes stay put (most %.4f cm)"), *Name, Report.NodeMost), Report.NodeMost <= 1.0);
		const int32 Changed = Report.Survival.Lots.Removed.Num() + Report.Survival.Lots.Added.Num();
		if (bLastBit)
		{
			// Finer than a micron is no move: the island is laid out the same, lot for lot (Layout.md, A nudged input).
			TestTrue(FString::Printf(TEXT("the last bit: every lot kept, and where it was (%d come or go, %d moved)"), Changed, Report.LotsMoved),
				Changed == 0 && Report.LotsMoved == 0);
			continue;
		}
		Total += Changed;
	}
	// A tenth of a millimetre is a move: a few of its lots are cut again. On average over the ways, what it does today a ceiling,
	// so that worse shows.
	TestTrue(FString::Printf(TEXT("a tenth of a millimetre: few lots come or go (%.1f of %d on average)"), double(Total) / Ways, Built.Layout.Lots.Num()),
		Total * 100 <= Built.Layout.Lots.Num() * 3 * Ways);
	// And the addresses kept keep their numbers, but where a lot come or gone beside them moves one.
	TestTrue(FString::Printf(TEXT("a tenth of a millimetre: the addresses kept keep their numbers (%.1f of %.0f renumbered on average)"), double(Renumbered) / Ways,
		double(Numbered) / Ways), Renumbered * 100 <= Numbered * 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
