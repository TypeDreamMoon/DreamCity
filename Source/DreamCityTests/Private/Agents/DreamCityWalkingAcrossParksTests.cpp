// Copyright DreamMoon. All Rights Reserved.

// Open ground people walk across: a way runs from each corner of the sidewalks round a park to a walk node in its middle,
// joined to the walkways, so that a way from one corner of the park to the far one goes across it and people come into it;
// a point in the park is nearest a way across it; and people walking about go across the parks now and then.

#include "DreamCityAgents.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWalkingAcrossParksTests
{
	/** Four streets round and through a town whose blocks are all parks. */
	const TCHAR* const ParkTown = TEXT(R"DCT(city Parks(Seed = 9)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Street);
        class Street { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill    = none;
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Reserve = { Park: 100% };
    }
}
)DCT");

	UDreamCityData* Bake(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Parks.dct"), ParkTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Parks.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}
}

using namespace DreamCityWalkingAcrossParksTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkingAcrossParksGraphTest, "DreamCity.Agents.Graph.WaysAcrossAParkRunFromTheCornersOfItsSidewalksToItsMiddle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkingAcrossParksGraphTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	const FDreamCityWalkGraph& Walks = *Graphs.Walks;
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();

	// The park in the middle of the town, between the four streets.
	const FDreamCityLot* Middle = Data->Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Use == TEXT("Park") && Inside(Lot.Polygon, FVector2D::ZeroVector); });
	if (!TestNotNull(TEXT("a park in the middle"), Middle))
	{
		return true;
	}
	TArray<int32> Across;
	TArray<int32> Gates;
	int32 Hub = INDEX_NONE;
	int32 Wrong = 0;
	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		const FDreamCityWalkEdge& Way = Edges[Edge];
		if (Way.Kind != EDreamCityWalkwayKind::Open)
		{
			continue;
		}
		// From a walk node of the sidewalks and corners round it, into its middle.
		bool bFromStreet = false;
		for (const int32 Other : Walks.EdgesAt(Way.Start))
		{
			bFromStreet |= Edges[Other].Kind == EDreamCityWalkwayKind::Sidewalk || Edges[Other].Kind == EDreamCityWalkwayKind::Corner;
		}
		const bool bIntoPark = Data->Lots.ContainsByPredicate([&](const FDreamCityLot& Lot) { return Lot.Use == TEXT("Park") && Inside(Lot.Polygon, FVector2D(Walks.GetNodes()[Way.End])); });
		Wrong += bFromStreet && bIntoPark && Way.Walkway == INDEX_NONE && Way.Length > 0.0 ? 0 : 1;
		if (Inside(Middle->Polygon, FVector2D(Walks.GetNodes()[Way.End])))
		{
			Across.Add(Edge);
			Gates.Add(Way.Start);
			Hub = Way.End;
		}
	}
	TestEqual(TEXT("every way across a park from the street into its middle"), Wrong, 0);
	if (!TestEqual(TEXT("the middle park, from each of its four corners"), Across.Num(), 4))
	{
		return true;
	}
	TestEqual(TEXT("still one graph"), Walks.NumPieces(), 1);
	TestTrue(TEXT("its middle well inside it"), FVector2D::Distance(FVector2D(Walks.GetNodes()[Hub]), FVector2D::ZeroVector) < 1000.0);

	// From one corner to the far one: across the park, shorter than round it.
	int32 From = Gates[0];
	int32 To = Gates[0];
	for (const int32 Gate : Gates)
	{
		const FVector& At = Walks.GetNodes()[Gate];
		From = At.X + At.Y < Walks.GetNodes()[From].X + Walks.GetNodes()[From].Y ? Gate : From;
		To = At.X + At.Y > Walks.GetNodes()[To].X + Walks.GetNodes()[To].Y ? Gate : To;
	}
	const TArray<int32> Route = Walks.FindRoute(From, To);
	double Length = 0.0;
	bool bAcross = false;
	for (const int32 Edge : Route)
	{
		Length += Edges[Edge].Length;
		bAcross |= Edges[Edge].Kind == EDreamCityWalkwayKind::Open;
	}
	const FVector2D Corner = FVector2D(Walks.GetNodes()[To]) - FVector2D(Walks.GetNodes()[From]);
	TestTrue(TEXT("a way from corner to far corner goes across the park"), bAcross);
	TestTrue(FString::Printf(TEXT("shorter than round it: %.0f m against %.0f m"), Length / 100.0, (FMath::Abs(Corner.X) + FMath::Abs(Corner.Y)) / 100.0),
		Length < FMath::Abs(Corner.X) + FMath::Abs(Corner.Y));

	// A point in the park, a bench say, is nearest a way across it.
	const FDreamCityWalkPoint Nearest = Walks.FindNearest(FVector(1500.0, 1200.0, Middle->BaseZ), 5000.0);
	TestTrue(TEXT("a point in the park is nearest a way across it"), Nearest.IsValid() && Edges[Nearest.Edge].Kind == EDreamCityWalkwayKind::Open);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkingAcrossParksCrowdTest, "DreamCity.Crowd.Sim.PeopleWalkingAboutGoAcrossTheParks",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkingAcrossParksCrowdTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(Bake(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	const auto Count = [&](const double Weight)
	{
		FDreamCityCrowdSettings Settings;
		Settings.MaxPeople = 120;
		Settings.Density = 120.0;
		Settings.OpenWeight = Weight;
		FDreamCityCrowdSim Crowd(Graphs.Walks.ToSharedRef(), Graphs.Crossings, {}, Settings, 3);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 1000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		const TArray<FDreamCityViewer> Viewers = { Viewer };
		Crowd.Populate(Viewers);
		const TArray<FDreamCityWalkEdge>& Edges = Graphs.Walks->GetEdges();
		int32 Entered = 0;
		for (int32 Round = 0; Round < 30 * 90; ++Round)
		{
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
			Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				Entered += Person.Previous.Edge != Person.Place.Edge && Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Open
					&& Edges[Person.Previous.Edge].Kind != EDreamCityWalkwayKind::Open ? 1 : 0;
			});
		}
		return Entered;
	};
	const int32 Often = Count(1.0);
	TestTrue(FString::Printf(TEXT("people walking about go into the parks: %d times"), Often), Often > 10);
	TestEqual(TEXT("told never to, they keep to the streets"), Count(0.0), 0);
	return true;
}

#endif
