// Copyright DreamMoon. All Rights Reserved.

// The stairs of a raised station: one from each platform, beside the line, level from the platform's end as far as it must and
// down onto the near sidewalk of a street that crosses the line; laid with the roads as ways on foot, the platforms walked
// along as decks are. The walk from the street goes up them to the platform, which is the station's way up for its riders;
// the .dct names their class, a way on foot.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityStationStairs.h"
#include "DreamCityTransit.h"
#include "DreamCityTrainsComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationStairsTests
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both along y = 30 m, a station halfway between. */
	const TCHAR* const Town = TEXT(R"DCT(city Raised(Seed = 41)
{
    Boundary = rect(Size = (520m, 300m), Center = (100m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; }
            Line = line((-150m, 30m, 12m), (350m, 30m, 12m), Class = Metro, Level = 1);
            station Middle { Line = Line; At = 50%; }
        }
        class Avenue       { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class StationStair { Width = 2.4m; Sidewalk = 0m; Foot = true; }
    }
    district Town { Fill = none; }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Raised.dct"), Text);
		return DreamCity::Project::CompileCity(TEXT("Cities/Raised.dct"), DreamCityTests::SmallSources(Files));
	}
}

using namespace DreamCityStationStairsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationStairsTest, "DreamCity.Transit.Stairs.ARaisedStationsStairsComeDownToAStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationStairsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	TestEqual(TEXT("the class names its stairs"), City.Definition.RailClasses.Num() == 1 ? City.Definition.RailClasses[0].Stairs : NAME_None, FName(TEXT("StationStair")));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	if (!TestEqual(TEXT("a station"), Layout.Transit.Stations.Num(), 1))
	{
		return false;
	}
	const FDreamCityStation& Station = Layout.Transit.Stations[0];
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	double Inner = 0.0;
	double Outer = 0.0;
	DreamCity::Transit::PlatformReach(Line, Inner, Outer);
	const double PlatformTop = 1200.0 + DreamCity::Transit::PlatformHeight;

	// A stair from each platform, a way on foot laid with the roads: its top on its platform, then out beside it, its foot on
	// the near sidewalk of the avenue it comes down to, a kerb over the ground; it climbs no steeper than one in two.
	int32 Stairs = 0;
	TSet<int32> Sides;
	TArray<FVector> Feet;
	for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
	{
		if (Edge.Class != TEXT("StationStair") || Edge.Points.Num() < 3)
		{
			continue;
		}
		++Stairs;
		const FVector Top = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points[0] : Edge.Points.Last();
		const FVector Foot = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points.Last() : Edge.Points[0];
		const double Across = Top.Y - 3000.0;
		Sides.Add(Across > 0.0 ? 1 : -1);
		Feet.Add(Foot);
		TestTrue(FString::Printf(TEXT("its top on its platform (%s)"), *Top.ToString()),
			FMath::Abs(Across) > Inner && FMath::Abs(Across) < Outer && FMath::Abs(Top.Z - PlatformTop) < 5.0
			&& FMath::Abs(Top.X - Station.Along + 15000.0) < Line.Platform * 0.5);
		const bool bWest = FMath::Abs(Foot.X - 800.0) < 60.0;
		const bool bEast = FMath::Abs(Foot.X - 19200.0) < 60.0;
		TestTrue(FString::Printf(TEXT("its foot on the middle of an avenue's near sidewalk, a kerb up (%s)"), *Foot.ToString()),
			(bWest || bEast) && FMath::Abs(Foot.Z - City.Definition.Kerb) < 5.0);
		TestTrue(FString::Printf(TEXT("beside the line, out of its platform's way (%.0f cm out)"), FMath::Abs(Foot.Y - 3000.0)),
			FMath::Abs(Foot.Y - 3000.0) > Outer + DreamCity::StationStairGap);
		double Steepest = 0.0;
		for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
		{
			const double Run = FVector::Dist2D(Edge.Points[Index], Edge.Points[Index + 1]);
			Steepest = FMath::Max(Steepest, Run > 1.0 ? FMath::Abs(Edge.Points[Index + 1].Z - Edge.Points[Index].Z) / Run : 0.0);
		}
		TestTrue(FString::Printf(TEXT("no steeper than one in two (%.2f)"), Steepest), Steepest <= 1.0 / DreamCity::StationStairRun + 0.01);
	}
	TestEqual(TEXT("a stair from each platform"), Stairs, 2);
	TestEqual(TEXT("one each side"), Sides.Num(), 2);
	TestEqual(TEXT("both platforms walked along"), Layout.Platforms.Num(), 2);

	// Baked: the walk goes from the avenues' sidewalks up the stairs onto the platforms, and the station's ways up are its
	// platforms.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCityWalkGraph Walks(Data->Traffic);
	const FDreamCityLaneGraph Lanes(Data->Traffic);
	const FDreamCityPlaces Places(*Data, Walks, Lanes);
	int32 OnPlatforms = 0;
	for (const int32 Side : { 1, -1 })
	{
		const int32 Access = Places.StationAccess(0, Side, /*bEither*/ false);
		if (!TestTrue(FString::Printf(TEXT("a way up on side %d"), Side), Access != INDEX_NONE))
		{
			continue;
		}
		const FDreamCityPlace& Place = Places.GetPlaces()[Access];
		OnPlatforms += Place.bOnPlatform && FMath::Abs(Place.Location.Z - PlatformTop) < 5.0 ? 1 : 0;
		// From the sidewalk where a stair comes down -- the node it is parted at -- to the platform, up the stair.
		int32 Street = INDEX_NONE;
		double Nearest = 300.0;
		for (int32 Node = 0; Node < Data->Traffic.WalkNodes.Num(); ++Node)
		{
			const FVector& At = Data->Traffic.WalkNodes[Node];
			for (const FVector& Foot : Feet)
			{
				if (FMath::Abs(At.Z - City.Definition.Kerb) < 5.0 && FVector::Dist2D(At, Foot) < Nearest && FMath::Sign(Foot.Y - 3000.0) == Side)
				{
					Nearest = FVector::Dist2D(At, Foot);
					Street = Node;
				}
			}
		}
		const FDreamCityWalkEdge& OnIt = Walks.GetEdges()[Place.WalkEdge];
		const TArray<int32> Route = Street != INDEX_NONE ? Walks.FindRoute(Street, OnIt.Start) : TArray<int32>();
		TestTrue(FString::Printf(TEXT("walked to from the sidewalk its stair comes down to, side %d (%d edges)"), Side, Route.Num()), Route.Num() > 0);
	}
	TestEqual(TEXT("both ways up on the platforms"), OnPlatforms, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationStairsRidersTest, "DreamCity.Transit.Stairs.OneOnThePlatformWaitsThereForTheTrain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationStairsRidersTest::RunTest(const FString& Parameters)
{
	// A second station, 100 m west of the west avenue.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("station Middle { Line = Line; At = 50%; }"),
		TEXT("station Middle { Line = Line; At = 50%; } station West { Line = Line; At = 10%; }")));
	if (City.HasErrors())
	{
		AddError(TEXT("the town does not compile"));
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
	Trains->City = Data.Get();
	Trains->bActors = false;
	Trains->Headway = 40.0f;
	Holder->SetRootComponent(Trains);
	Trains->RegisterComponent();
	Trains->TickComponent(0.1f, LEVELTICK_All, nullptr);

	// From the middle station to the west one, from each platform: the one whose trains go there waits on it; the other
	// crosses to it out of sight, as one from the street climbs.
	if (!TestTrue(TEXT("boards from the right of the line"), Trains->Board(nullptr, 0, NAME_None, 0, 1, 1))
		|| !TestTrue(TEXT("and from the left"), Trains->Board(nullptr, 0, NAME_None, 0, 1, -1))
		|| !TestTrue(TEXT("and from the street"), Trains->Board(nullptr, 0, NAME_None, 0, 1)))
	{
		return false;
	}
	const TArray<FDreamCityPassenger>& Passengers = Trains->GetPassengers();
	const int32 Waiting = Passengers.FilterByPredicate([](const FDreamCityPassenger& Each) { return Each.State == EDreamCityPassengerState::Waiting; }).Num();
	TestEqual(TEXT("one waits where they are"), Waiting, 1);
	TestTrue(TEXT("on the platform of the trains going there"), Passengers.ContainsByPredicate([](const FDreamCityPassenger& Each)
	{
		return Each.State == EDreamCityPassengerState::Waiting && Each.Side == Each.Track * -2 + 1;
	}));
	TestTrue(TEXT("the one from the street climbs"), Passengers.Last().State == EDreamCityPassengerState::Climbing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationStairsClassTest, "DreamCity.Transit.Stairs.TheirClassIsAWayOnFootTheNetworkDeclares",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationStairsClassTest::RunTest(const FString& Parameters)
{
	const auto Fails = [this](const FString& Text, const TCHAR* What)
	{
		const FDreamCityCompiledCity City = Compile(*this, Text);
		TestTrue(What, City.HasErrors());
	};
	Fails(FString(Town).Replace(TEXT("Stairs = StationStair;"), TEXT("Stairs = Nothing;")), TEXT("a class the network does not declare is said"));
	Fails(FString(Town).Replace(TEXT("Stairs = StationStair;"), TEXT("Stairs = Avenue;")), TEXT("a class not on foot is said"));
	Fails(FString(Town).Replace(TEXT("Stairs = StationStair;"), TEXT("Stairs = 3m;")), TEXT("a value not a name is said"));

	// No stairs named, none laid: the riders climb out of sight as before.
	const FDreamCityCompiledCity Without = Compile(*this, FString(Town).Replace(TEXT(" Stairs = StationStair;"), TEXT("")));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Without);
	TestFalse(TEXT("without stairs named, none"), Built.Layout.Network.SubEdges.ContainsByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("StationStair"); }));
	TestEqual(TEXT("and no platform walked"), Built.Layout.Platforms.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundStationStairsTest, "DreamCity.Transit.Stairs.AStationOnTheGroundRunsOnToTheStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundStationStairsTest::RunTest(const FString& Parameters)
{
	// The line on the ground: from each platform's end along its middle, between the line's walls, onto the sidewalk of an
	// avenue where it crosses at a level crossing.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("(-150m, 30m, 12m), (350m, 30m, 12m), Class = Metro, Level = 1"),
		TEXT("(-150m, 30m, 0m), (350m, 30m, 0m), Class = Metro, Level = 0")));
	if (City.HasErrors())
	{
		AddError(TEXT("the town does not compile"));
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	double Inner = 0.0;
	double Outer = 0.0;
	DreamCity::Transit::PlatformReach(Line, Inner, Outer);
	int32 Stairs = 0;
	for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
	{
		if (Edge.Class != TEXT("StationStair") || Edge.Points.Num() < 2)
		{
			continue;
		}
		++Stairs;
		const FVector Top = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points[0] : Edge.Points.Last();
		const FVector Foot = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points.Last() : Edge.Points[0];
		TestTrue(FString::Printf(TEXT("its top on the platform (%s)"), *Top.ToString()), FMath::Abs(Top.Z - DreamCity::Transit::PlatformHeight) < 5.0);
		TestTrue(FString::Printf(TEXT("its foot on an avenue's near sidewalk, a kerb up (%s)"), *Foot.ToString()),
			(FMath::Abs(Foot.X - 800.0) < 60.0 || FMath::Abs(Foot.X - 19200.0) < 60.0) && FMath::Abs(Foot.Z - City.Definition.Kerb) < 5.0);
		bool bBetween = true;
		for (const FVector& Point : Edge.Points)
		{
			const double Across = FMath::Abs(Point.Y - 3000.0);
			bBetween &= Across > Inner - 1.0 && Across < Outer + 1.0;
		}
		TestTrue(TEXT("along its platform's middle, between the line's walls"), bBetween);
	}
	TestEqual(TEXT("one from each platform"), Stairs, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundEntrancesTest, "DreamCity.Transit.Stairs.AnUndergroundStationsEntrancesComeDownFromTheStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundEntrancesTest::RunTest(const FString& Parameters)
{
	// The metro 15 m under the town: from behind an avenue's street line down along it, then on through the hall's wall onto
	// each platform.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("(-150m, 30m, 12m), (350m, 30m, 12m), Class = Metro, Level = 1"),
		TEXT("(-150m, 30m, -15m), (350m, 30m, -15m), Class = Metro, Level = -1")));
	if (City.HasErrors())
	{
		AddError(TEXT("the town does not compile"));
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	const FDreamCityStation& Station = Layout.Transit.Stations[0];
	double Inner = 0.0;
	double Outer = 0.0;
	DreamCity::Transit::PlatformReach(Line, Inner, Outer);
	const double PlatformTop = -1500.0 + DreamCity::Transit::PlatformHeight;
	TArray<TPair<int32, double>> Through;
	int32 Entrances = 0;
	TestTrue(TEXT("below everything else"), Layout.Network.SubEdges.ContainsByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("StationStair"); })
		&& !Layout.Network.SubEdges.ContainsByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("StationStair") && Edge.Layer >= 0; }));
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		if (Edge.Class != TEXT("StationStair") || Edge.Points.Num() < 3)
		{
			continue;
		}
		++Entrances;
		const FVector Top = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points[0] : Edge.Points.Last();
		const FVector End = Edge.Points[0].Z > Edge.Points.Last().Z ? Edge.Points.Last() : Edge.Points[0];
		// Its landing half a metre behind an avenue's street line, a kerb up.
		const bool bWest = FMath::Abs(FMath::Abs(Top.X) - 1050.0) < 5.0;
		const bool bEast = FMath::Abs(FMath::Abs(Top.X - 20000.0) - 1050.0) < 5.0;
		TestTrue(FString::Printf(TEXT("its landing behind an avenue's street line (%s)"), *Top.ToString()), (bWest || bEast) && FMath::Abs(Top.Z - City.Definition.Kerb) < 5.0);
		// Its end on a platform.
		const double Across = End.Y - 3000.0;
		TestTrue(FString::Printf(TEXT("its end on a platform (%s)"), *End.ToString()),
			FMath::Abs(Across) > Inner && FMath::Abs(Across) < Outer && FMath::Abs(End.Z - PlatformTop) < 5.0);
		Through.Emplace(Across > 0.0 ? 1 : -1, DreamCity::Transit::AlongNearest(Line, FVector2D(End)));
		// No steeper than one in two.
		double Steepest = 0.0;
		for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
		{
			const double Run = FVector::Dist2D(Edge.Points[Index], Edge.Points[Index + 1]);
			Steepest = FMath::Max(Steepest, Run > 1.0 ? FMath::Abs(Edge.Points[Index + 1].Z - Edge.Points[Index].Z) / Run : 0.0);
		}
		TestTrue(FString::Printf(TEXT("no steeper than one in two (%.2f)"), Steepest), Steepest <= 1.0 / DreamCity::StationStairRun + 0.01);
	}
	TestEqual(TEXT("an entrance to each platform"), Entrances, 2);
	TestEqual(TEXT("each one way, meeting nothing on its level -- not another entrance, nor itself"),
		Layout.Network.SubEdges.FilterByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("StationStair"); }).Num(), Entrances);
	TestEqual(TEXT("both platforms walked along"), Layout.Platforms.Num(), 2);

	// Baked: the hall's wall open where each comes through; and the walk from the street down to the platform.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto Walled = [&Data](const FVector& Point)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Tunnel && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const FVector Normal = FVector::CrossProduct(B - A, C - A);
				if (Normal.SizeSquared() < 1.0 || FMath::Abs(FVector::DotProduct(Normal.GetSafeNormal(), Point - A)) > 5.0)
				{
					continue;
				}
				const FVector Barycentric = FMath::ComputeBaryCentric2D(Point, A, B, C);
				if (Barycentric.GetMin() >= -0.001)
				{
					return true;
				}
			}
		}
		return false;
	};
	for (const TPair<int32, double>& Opening : Through)
	{
		const FVector InTheWall = DreamCity::Transit::OffsetAt(Line, Opening.Value, Opening.Key * Outer) + FVector(0.0, 0.0, 300.0);
		TestFalse(FString::Printf(TEXT("the hall's wall open where the entrance comes through on side %d"), Opening.Key), Walled(InTheWall));
		const FVector Beside = DreamCity::Transit::OffsetAt(Line, Opening.Value + 1500.0 * (Opening.Value < Station.Along ? 1.0 : -1.0), Opening.Key * Outer) + FVector(0.0, 0.0, 300.0);
		TestTrue(FString::Printf(TEXT("and walled beside it, side %d"), Opening.Key), Walled(Beside));
	}
	const FDreamCityWalkGraph Walks(Data->Traffic);
	const FDreamCityLaneGraph Lanes(Data->Traffic);
	const FDreamCityPlaces Places(*Data, Walks, Lanes);
	for (const int32 Side : { 1, -1 })
	{
		const int32 Access = Places.StationAccess(0, Side, /*bEither*/ false);
		TestTrue(FString::Printf(TEXT("the way in on side %d is its platform"), Side), Access != INDEX_NONE && Places.GetPlaces()[Access].bOnPlatform);
	}
	return true;
}

#endif
