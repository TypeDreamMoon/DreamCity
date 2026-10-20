// Copyright DreamMoon. All Rights Reserved.

// A height changed by hand updates both sides of a shared wall before either building is expanded.

#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverridePartyHeightTest, "DreamCity.City.Overrides.LoweringAnOwnerExposesTheNeighboursWall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverridePartyHeightTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FFileTable Files = SmallFiles();
	Files.Texts[TEXT("Cities/Small.dct")] = FString(SmallCity).Replace(TEXT("Height  = 9m .. 15m;"), TEXT("Height  = 10m;\n        Party = Shared;"));
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box
{
    Lot -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: OwnWall  Side: OwnWall  Back: OwnWall  Party: SharedWall }
    OwnWall -> poly(Material = "own")
    SharedWall -> poly(Material = "shared")
}
)DCG");
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("the shared-wall city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	int32 OwnerIndex = INDEX_NONE;
	int32 EdgeIndex = INDEX_NONE;
	int32 NeighbourIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Plain.Layout.Lots.Num() && OwnerIndex == INDEX_NONE; ++Index)
	{
		const FDreamCityLot& Lot = Plain.Layout.Lots[Index];
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			const FDreamCityLotEdge& Shared = Lot.Edges[Edge];
			if (Shared.Category != EDreamCityEdgeCategory::Party || !Shared.bOwnsParty)
			{
				continue;
			}
			const int32 Neighbour = Plain.Layout.FindLot(Shared.Neighbor);
			if (Neighbour != INDEX_NONE)
			{
				OwnerIndex = Index;
				EdgeIndex = Edge;
				NeighbourIndex = Neighbour;
				break;
			}
		}
	}
	if (!TestTrue(TEXT("a shared edge with both lots is available"), OwnerIndex != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Owner = Plain.Layout.Lots[OwnerIndex];
	const FDreamCityLot& Neighbour = Plain.Layout.Lots[NeighbourIndex];
	const FDreamCityId Party = Owner.Edges[EdgeIndex].Party;
	const FVector2D Start = Owner.Polygon[EdgeIndex];
	const FVector2D End = Owner.Polygon[(EdgeIndex + 1) % Owner.Polygon.Num()];
	const FVector2D Along = (End - Start).GetSafeNormal();
	const double Length = FVector2D::Distance(Start, End);

	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	Overrides->FindOrAddLot(Owner.Id).Values.Add(TEXT("height"), 500.0);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	const int32 BuiltOwner = Built.Layout.FindLot(Owner.Id);
	const int32 BuiltNeighbour = Built.Layout.FindLot(Neighbour.Id);
	if (!TestTrue(TEXT("both lots retain their identities"), BuiltOwner != INDEX_NONE && BuiltNeighbour != INDEX_NONE))
	{
		return false;
	}
	for (const int32 Index : { BuiltOwner, BuiltNeighbour })
	{
		const FDreamCityLotEdge* Shared = Built.Layout.Lots[Index].Edges.FindByPredicate([&Party](const FDreamCityLotEdge& Edge) { return Edge.Party == Party; });
		if (TestNotNull(TEXT("the shared edge retains its identity"), Shared))
		{
			TestEqual(TEXT("both lots use the overridden shared height"), Shared->PartyTop, 500.0);
		}
	}

	// Heights above the lot's base, which stands a kerb above the street.
	const auto CheckWall = [&](const int32 Index, const FName Material, const double Bottom, const double Top)
	{
		const double Base = Built.Layout.Lots[Index].BaseZ;
		int32 Count = 0;
		for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
		{
			if (Polygon.Material != Material || Polygon.Points.Num() < 3)
			{
				continue;
			}
			FBox Bounds(ForceInit);
			bool bOnEdge = true;
			for (const FVector& Point : Polygon.Points)
			{
				const FVector2D Relative = FVector2D(Point) - Start;
				const double Distance = FVector2D::DotProduct(Relative, Along);
				bOnEdge &= FMath::Abs(Relative.X * Along.Y - Relative.Y * Along.X) < 0.1 && Distance >= -0.1 && Distance <= Length + 0.1;
				Bounds += Point;
			}
			if (bOnEdge)
			{
				++Count;
				TestEqual(TEXT("the wall starts at the shared interval boundary"), Bounds.Min.Z - Base, Bottom, 0.1);
				TestEqual(TEXT("the wall reaches its building's height"), Bounds.Max.Z - Base, Top, 0.1);
			}
		}
		return Count;
	};
	TestEqual(TEXT("the owner builds the lower shared wall once"), CheckWall(BuiltOwner, TEXT("shared"), 0.0, 500.0), 1);
	TestEqual(TEXT("the neighbour fills the newly exposed facade above it"), CheckWall(BuiltNeighbour, TEXT("own"), 500.0, 1000.0), 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
