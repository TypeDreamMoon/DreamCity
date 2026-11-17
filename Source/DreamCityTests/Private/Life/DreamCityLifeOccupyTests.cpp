// Copyright DreamMoon. All Rights Reserved.

// Ground an occupant holds (occupy): a scope's own, held by the scope; along a street, either side of each shop's door, to
// the next way out each way -- halfway to a door, to a driveway's edge -- as far as Reach; what is laid there saying whose
// it is. Held by doors only in a street profile, and only on level ground.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeOccupyTests
{
	/** A lot held whole, a panel laid on it. */
	const TCHAR* const Yard = TEXT(R"DCG(
grammar Yard
{
    Lot  -> occupy() Held
    Held -> mesh(Kit.Panel, Fit = Center)
}
)DCG");

	/** A band 3 m deep along the right street line, held by the shops along it, a panel in each cell. */
	const TCHAR* const Cafes = TEXT(R"DCG(
profile Cafes
{
    Section -> split(X) "[Front][Rest]"
    Front(Size = 3m) -> occupy(Of = Shop, Reach = 6m) Cafe
    Rest(Size = 1m, Scalable) -> nil
    Cafe -> mesh(Kit.Panel, Fit = Center)
}
)DCG");

	FDreamCityKit PanelKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Occupy");
		Kit.AddSlot(TEXT("Panel"), FVector(50, 50, 50));
		return Kit;
	}

	FDreamCitySectionWay Way(const uint64 Id, const double Along, const double Width, const bool bRight, const EDreamCityWayKind Kind)
	{
		FDreamCitySectionWay Out;
		Out.Id = FDreamCityId(EDreamCityIdKind::Instance, Id);
		Out.Along = Along;
		Out.Width = Width;
		Out.bRight = bRight;
		Out.Kind = Kind;
		return Out;
	}

	/** Where a territory reaches along the section's Y, from its least to its most. */
	FVector2D AlongOf(const FDreamCityGrammarTerritory& Territory)
	{
		FVector2D Span(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const FVector& Point : Territory.Ring)
		{
			Span.X = FMath::Min(Span.X, Point.Y);
			Span.Y = FMath::Max(Span.Y, Point.Y);
		}
		return Span;
	}
}

using namespace DreamCityLifeOccupyTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOccupyTest, "DreamCity.Life.Occupy.AScopeHoldsItsOwnGroundAndAShopEitherSideOfItsDoor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOccupyTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = PanelKit();
	// A lot held whole: its outline, and what is laid on it, the lot's.
	FDreamCityGrammarIR Held;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, Yard, TEXT("Yard"), Held, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Yard"), FVector2D(100.0, 200.0), 0.0, 1000.0, 600.0, 0.0);
	const FDreamCityGrammarOutput Output = DreamCityTests::Grammar::ExpandForTest(Lot, Held, Kit);
	if (TestEqual(TEXT("one ground held"), Output.Territories.Num(), 1))
	{
		const FDreamCityGrammarTerritory& Ground = Output.Territories[0];
		FBox2D Box(ForceInit);
		for (const FVector& Point : Ground.Ring)
		{
			Box += FVector2D(Point);
		}
		TestTrue(TEXT("the lot's outline, held by the scope"), Ground.Kind == EDreamCityTerritoryKind::Ground && Ground.Owner.IsValid()
			&& Box.Min.Equals(FVector2D(100.0, 200.0), 1e-6) && Box.Max.Equals(FVector2D(1100.0, 800.0), 1e-6));
		TestTrue(TEXT("what is laid on it says it is the scope's"), Output.Settles.Num() == 1 && Output.Settles[0].Territory == 0 && Output.Instances.Num() == 1
			&& Output.Settles[0].Of == Output.Instances[0].Instance);
	}

	// Along a street: shops on the right at 10 m and 26 m, a home between them at 20 m, a driveway at 35 m, and a shop on the
	// left at 40 m.
	FDreamCityGrammarIR Profile;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, Cafes, TEXT("Cafes"), Profile, &Kit))
	{
		return false;
	}
	FDreamCityRoadSection Section;
	Section.Id = FDreamCityId(EDreamCityIdKind::Edge, 3);
	Section.Seed = 77;
	Section.Width = 2000.0;
	Section.Length = 5000.0;
	Section.Ways =
	{
		Way(11, 1000.0, 150.0, true, EDreamCityWayKind::Shop),
		Way(12, 2000.0, 150.0, true, EDreamCityWayKind::Home),
		Way(13, 2600.0, 150.0, true, EDreamCityWayKind::Shop),
		Way(14, 3500.0, 300.0, true, EDreamCityWayKind::Drive),
		Way(15, 4000.0, 150.0, false, EDreamCityWayKind::Shop),
	};
	FDreamCityExpandOptions Options;
	Options.bRecordPaths = true;
	const FDreamCityGrammarOutput Street = DreamCity::Grammar::ExpandProfile(Section, Profile, Kit, Options);
	if (!TestEqual(FString::Printf(TEXT("two cells by each shop on the right (%s)"), *DreamCityTests::Grammar::DescribeDiagnostics(Street.Diagnostics)), Street.Territories.Num(), 4))
	{
		return false;
	}
	// The first shop: Reach before it, halfway to the home after it. The second: halfway back to the home, to the driveway's
	// edge -- Reach first -- after it.
	const FVector2D Expected[] = { FVector2D(400.0, 925.0), FVector2D(1075.0, 1500.0), FVector2D(2300.0, 2525.0), FVector2D(2675.0, 3200.0) };
	const uint64 Owners[] = { 11, 11, 13, 13 };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FDreamCityGrammarTerritory& Cell = Street.Territories[Index];
		const FVector2D Span = AlongOf(Cell);
		TestTrue(FString::Printf(TEXT("cell %d from %.0f to %.0f along, held by its shop (%.0f to %.0f)"), Index, Expected[Index].X, Expected[Index].Y, Span.X, Span.Y),
			Span.Equals(Expected[Index], 1e-6) && Cell.Kind == EDreamCityTerritoryKind::Door && Cell.Owner == FDreamCityId(EDreamCityIdKind::Instance, Owners[Index]));
	}
	int32 InTheirCells = 0;
	for (const FDreamCityGrammarSettle& Settle : Street.Settles)
	{
		const FDreamCityGrammarInstance* Piece = Street.Instances.FindByPredicate([&Settle](const FDreamCityGrammarInstance& Each) { return Each.Instance == Settle.Of; });
		if (Piece && Street.Territories.IsValidIndex(Settle.Territory))
		{
			const FVector2D Span = AlongOf(Street.Territories[Settle.Territory]);
			InTheirCells += Piece->Transform.GetLocation().Y > Span.X && Piece->Transform.GetLocation().Y < Span.Y ? 1 : 0;
		}
	}
	TestEqual(TEXT("a panel in each cell, said to be its shop's"), InTheirCells, 4);
	TestTrue(TEXT("each cell's path the door's, before it and after"), Street.Instances.Num() == 4 && Street.Instances[0].Path.Contains(TEXT(".0]")) && Street.Instances[1].Path.Contains(TEXT(".1]")));

	// Held by doors only in a street profile; and only on level ground.
	FDreamCityGrammarIR Ignored;
	const TArray<FDreamCityDiagnostic> NotHere = DreamCity::Dcg::Compile(TEXT("grammar G\n{\n    Lot -> occupy(Of = Shop) Held\n    Held -> nil\n}"), TEXT("G.dcg"), &Kit).Diagnostics;
	TestTrue(TEXT("a lot's grammar holds no doors' ground"), DreamCityTests::Grammar::HasDiagnostic(NotHere, DreamCity::GrammarCodes::OccupyNotHere));
	FDreamCityGrammarIR Upright;
	if (DreamCityTests::Grammar::CompileGrammar(*this, TEXT("grammar U\n{\n    Lot  -> extrude(3m) comp(Faces) { Front: Face }\n    Face -> occupy() Held\n    Held -> nil\n}"), TEXT("U"), Upright, &Kit))
	{
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Upright, Kit);
		TestTrue(TEXT("a face holds no ground"), Out.Territories.IsEmpty() && DreamCityTests::Grammar::HasDiagnostic(Out.Diagnostics, DreamCity::GrammarCodes::OccupyNotLevel));
	}
	return true;
}

#endif
