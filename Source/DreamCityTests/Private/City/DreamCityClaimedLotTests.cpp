// Copyright DreamMoon. All Rights Reserved.

// A lot claimed for a building made by hand stays where generation put it and grows nothing: its neighbours build their own
// walls, a remake keeps the claim, a remake that no longer makes the lot says so, and clearing the claim gives the lot back.

#include "DreamCityLayout.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityZones.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityClaimedLotTests
{
	using namespace DreamCityTests;

	FDreamCityCompiledCity CompileSmall(const FString& Text, const FString& Grammar = FString())
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Small.dct"), Text);
		if (!Grammar.IsEmpty())
		{
			Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), Grammar);
		}
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	}

	int32 CountCode(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; }).Num();
	}

	bool IsEmpty(const FDreamCityGrammarOutput& Building)
	{
		return Building.Instances.IsEmpty() && Building.Polygons.IsEmpty();
	}

	/** The first lot with a building whose block has the most of them, so that it has neighbours. */
	int32 BuiltLot(const FDreamCityBuiltCity& Built)
	{
		for (int32 Index = 0; Index < Built.Buildings.Num(); ++Index)
		{
			if (!Built.Buildings[Index].Instances.IsEmpty())
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** A claim in a new overrides asset. */
	UDreamCityOverrides* Claim(const FDreamCityId& Lot)
	{
		UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
		Overrides->FindOrAddLot(Lot).bClaimed = true;
		return Overrides;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClaimedLotTest, "DreamCity.City.Overrides.AClaimedLotKeepsItsPlaceAndGrowsNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityClaimedLotTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityClaimedLotTests;
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	const int32 Chosen = BuiltLot(Plain);
	if (!TestTrue(TEXT("a lot with a building"), Chosen != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Was = Plain.Layout.Lots[Chosen];

	UDreamCityOverrides* Overrides = Claim(Was.Id);
	const FDreamCityBuiltCity Claimed = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	TestEqual(TEXT("the city makes the same lots"), Claimed.Layout.Lots.Num(), Plain.Layout.Lots.Num());
	const int32 Index = Claimed.Layout.FindLot(Was.Id);
	if (!TestTrue(TEXT("the claimed lot is still made"), Index != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Lot = Claimed.Layout.Lots[Index];
	TestTrue(TEXT("where generation put it"), Lot.Polygon == Was.Polygon && Lot.Face == Was.Face && Lot.FrontageEdge == Was.FrontageEdge && Lot.Seed == Was.Seed);
	TestTrue(TEXT("with its streets and its neighbours"), Lot.Edges.Num() == Was.Edges.Num() && Lot.Edges[0].Neighbor == Was.Edges[0].Neighbor);
	TestTrue(TEXT("grown with no grammar"), Lot.Grammar.IsNone());
	TestEqual(TEXT("marked claimed"), Lot.Values.FindRef(DreamCity::LotValues::Claimed), 1.0);
	TestEqual(TEXT("and with no height"), Lot.Values.FindRef(DreamCity::LotValues::Height), 0.0);
	TestTrue(TEXT("and nothing is grown on it"), IsEmpty(Claimed.Buildings[Index]));
	TestEqual(TEXT("its area is what it was"), Lot.Values.FindRef(DreamCity::LotValues::Area), Was.Values.FindRef(DreamCity::LotValues::Area), 1.0);
	TestEqual(TEXT("nothing is said of it"), CountCode(Claimed.Diagnostics, DreamCity::DctCodes::ClaimedLotGone) + CountCode(Claimed.Diagnostics, DreamCity::DctCodes::OverriddenLotGone), 0);

	// Every other building is as it was.
	int32 Changed = 0;
	for (int32 Other = 0; Other < Plain.Layout.Lots.Num(); ++Other)
	{
		const int32 Same = Claimed.Layout.FindLot(Plain.Layout.Lots[Other].Id);
		if (Plain.Layout.Lots[Other].Id != Was.Id)
		{
			Changed += Same == INDEX_NONE || Claimed.Buildings[Same].Instances.Num() != Plain.Buildings[Other].Instances.Num() ? 1 : 0;
		}
	}
	TestEqual(TEXT("every other lot grows the building it grew"), Changed, 0);

	// Given back, the lot grows the building it did.
	Overrides->FindOrAddLot(Was.Id).bClaimed = false;
	const FDreamCityBuiltCity Given = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	const int32 Back = Given.Layout.FindLot(Was.Id);
	TestTrue(TEXT("a claim cleared gives the lot back to the generator"), Back != INDEX_NONE && Given.Buildings[Back].Instances.Num() == Plain.Buildings[Chosen].Instances.Num()
		&& Given.Layout.Lots[Back].Grammar == Was.Grammar && !Given.Layout.Lots[Back].Values.Contains(DreamCity::LotValues::Claimed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClaimedPartyTest, "DreamCity.City.Overrides.ANeighbourOfAClaimedLotBuildsItsOwnWall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityClaimedPartyTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityClaimedLotTests;
	const TCHAR* const Walls = TEXT(R"DCG(grammar Box
{
    Lot -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: OwnWall  Side: OwnWall  Back: OwnWall  Party: SharedWall }
    OwnWall -> poly(Material = "own")
    SharedWall -> poly(Material = "shared")
}
)DCG");
	const FDreamCityCompiledCity City = CompileSmall(FString(SmallCity).Replace(TEXT("Height  = 9m .. 15m;"), TEXT("Height  = 10m;\n        Party = Shared;")), Walls);
	if (!TestFalse(TEXT("the shared-wall city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	int32 OwnerIndex = INDEX_NONE;
	int32 EdgeIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Plain.Layout.Lots.Num() && OwnerIndex == INDEX_NONE; ++Index)
	{
		const FDreamCityLot& Lot = Plain.Layout.Lots[Index];
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Party && Lot.Edges[Edge].bOwnsParty && Plain.Layout.FindLot(Lot.Edges[Edge].Neighbor) != INDEX_NONE)
			{
				OwnerIndex = Index;
				EdgeIndex = Edge;
				break;
			}
		}
	}
	if (!TestTrue(TEXT("a lot that owns a shared wall"), OwnerIndex != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Owner = Plain.Layout.Lots[OwnerIndex];
	const FDreamCityId Neighbour = Owner.Edges[EdgeIndex].Neighbor;
	const FDreamCityId Party = Owner.Edges[EdgeIndex].Party;
	const FVector2D Start = Owner.Polygon[EdgeIndex];
	const FVector2D End = Owner.Polygon[(EdgeIndex + 1) % Owner.Polygon.Num()];
	const FVector2D Along = (End - Start).GetSafeNormal();
	const double Length = FVector2D::Distance(Start, End);

	// How many faces of a material the neighbour builds along the wall, and how high the tallest reaches.
	const auto WallAlong = [&](const FDreamCityBuiltCity& Built, const FName Material, double& OutTop)
	{
		const int32 Index = Built.Layout.FindLot(Neighbour);
		int32 Count = 0;
		OutTop = 0;
		for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
		{
			if (Polygon.Material != Material || Polygon.Points.Num() < 3)
			{
				continue;
			}
			bool bOnEdge = true;
			double Top = 0;
			for (const FVector& Point : Polygon.Points)
			{
				const FVector2D Relative = FVector2D(Point) - Start;
				const double Distance = FVector2D::DotProduct(Relative, Along);
				bOnEdge &= FMath::Abs(Relative.X * Along.Y - Relative.Y * Along.X) < 0.1 && Distance >= -0.1 && Distance <= Length + 0.1;
				Top = FMath::Max(Top, Point.Z);
			}
			if (bOnEdge)
			{
				++Count;
				OutTop = FMath::Max(OutTop, Top);
			}
		}
		return Count;
	};
	double Top = 0;
	TestEqual(TEXT("while the owner builds, its neighbour builds no wall there of its own"), WallAlong(Plain, TEXT("own"), Top), 0);

	const FDreamCityBuiltCity Claimed = DreamCity::Project::BuildCity(City, nullptr, nullptr, Claim(Owner.Id));
	const int32 Beside = Claimed.Layout.FindLot(Neighbour);
	if (!TestTrue(TEXT("the neighbour is still there"), Beside != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLotEdge* Shared = Claimed.Layout.Lots[Beside].Edges.FindByPredicate([&Party](const FDreamCityLotEdge& Edge) { return Edge.Party == Party; });
	TestTrue(TEXT("its shared wall has nothing left to share"), Shared && Shared->PartyBottom == 0.0 && Shared->PartyTop == 0.0);
	TestEqual(TEXT("it builds its own wall there, once"), WallAlong(Claimed, TEXT("own"), Top), 1);
	TestTrue(TEXT("whole, to its own height"), FMath::IsNearlyEqual(Top - Claimed.Layout.Lots[Beside].BaseZ, 1000.0, 0.1));
	TestEqual(TEXT("and leaves none to the claimed lot"), WallAlong(Claimed, TEXT("shared"), Top), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClaimedRemakeTest, "DreamCity.City.Overrides.AClaimSurvivesARemakeAndIsReportedWhenItsLotIsGone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityClaimedRemakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityClaimedLotTests;
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	const int32 Chosen = BuiltLot(Plain);
	if (!TestTrue(TEXT("a lot with a building"), Chosen != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityId Id = Plain.Layout.Lots[Chosen].Id;
	UDreamCityOverrides* Overrides = Claim(Id);

	// Remade with another height: the lots are the same, and so is the claim.
	const FDreamCityCompiledCity Taller = CompileSmall(FString(SmallCity).Replace(TEXT("Height  = 9m .. 15m;"), TEXT("Height  = 30m;")));
	const FDreamCityBuiltCity Higher = DreamCity::Project::BuildCity(Taller, nullptr, nullptr, Overrides);
	const int32 Kept = Higher.Layout.FindLot(Id);
	TestTrue(TEXT("a remake that cuts the same lots keeps the claim"), Kept != INDEX_NONE && IsEmpty(Higher.Buildings[Kept]) && Higher.Layout.Lots[Kept].Values.FindRef(DreamCity::LotValues::Claimed) == 1.0);
	TestEqual(TEXT("and says nothing"), CountCode(Higher.Diagnostics, DreamCity::DctCodes::ClaimedLotGone), 0);

	// Remade with no grid of streets, the blocks are cut as they never were: the lot is gone, and said to be.
	const FDreamCityCompiledCity Open = CompileSmall(FString(SmallCity).Replace(TEXT("Fill    = grid(Cell = (60m, 40m), Class = Road);"), TEXT("Fill    = none;")));
	if (!TestFalse(TEXT("the city without its grid compiles"), Open.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Gone = DreamCity::Project::BuildCity(Open, nullptr, nullptr, Overrides);
	TestEqual(TEXT("the lot is not made"), Gone.Layout.FindLot(Id), INDEX_NONE);
	const FDreamCityDiagnostic* Said = Gone.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::ClaimedLotGone; });
	TestTrue(TEXT("a claim of a lot the city no longer makes is reported, naming it"), Said && Said->Severity == EDreamCityDiagnosticSeverity::Warning && Said->Ids.Contains(Id)
		&& Said->Message.Contains(TEXT("claimed")));
	TestEqual(TEXT("as a claim, not as an override"), CountCode(Gone.Diagnostics, DreamCity::DctCodes::OverriddenLotGone), 0);
	TestEqual(TEXT("and kept, for when the city makes the lot again"), Overrides->Lots.Num(), 1);

	// Made again as it was, the lot is claimed again.
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	const int32 Back = Again.Layout.FindLot(Id);
	TestTrue(TEXT("the city that makes the lot again finds it claimed"), Back != INDEX_NONE && IsEmpty(Again.Buildings[Back]) && CountCode(Again.Diagnostics, DreamCity::DctCodes::ClaimedLotGone) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClaimedLotParkTest, "DreamCity.City.Overrides.AClaimedLotAZoneMakesAParkOfIsSaidToBeGone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityClaimedLotParkTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityClaimedLotTests;
	FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const int32 Index = BuiltLot(Built);
	if (!TestTrue(TEXT("a lot with a building"), Index != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityId Id = Built.Layout.Lots[Index].Id;
	const int32 Block = Built.Layout.FindBlock(Built.Layout.Lots[Index].Face);
	if (!TestTrue(TEXT("in a block"), Block != INDEX_NONE))
	{
		return false;
	}
	UDreamCityOverrides* Overrides = Claim(Id);

	// A zone over its block makes a park of it: the block is one open lot, the claimed one is not made, and that is said.
	FDreamCityZone& Zone = City.Definition.Zones.AddDefaulted_GetRef();
	Zone.Path = TEXT("Zones/Park");
	const FVector2D Middle = Built.Layout.Blocks[Block].Centroid;
	Zone.Ring = { Middle + FVector2D(-100.0, -100.0), Middle + FVector2D(100.0, -100.0), Middle + FVector2D(100.0, 100.0), Middle + FVector2D(-100.0, 100.0) };
	Zone.Rules.bReserve = true;
	Zone.Rules.Reserve = EDreamCityZoneReserve::Park;
	const FDreamCityBuiltCity Parked = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	TestTrue(TEXT("the block is a park"), Parked.Layout.Parks.ContainsByPredicate([&Built, Block](const FDreamCityOpenArea& Park) { return Park.Block == Built.Layout.Blocks[Block].Id; }));
	TestEqual(TEXT("the claimed lot is not made"), Parked.Layout.FindLot(Id), INDEX_NONE);
	const FDreamCityDiagnostic* Said = Parked.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::ClaimedLotGone; });
	TestTrue(TEXT("and that is said, naming it"), Said && Said->Ids.Contains(Id));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
