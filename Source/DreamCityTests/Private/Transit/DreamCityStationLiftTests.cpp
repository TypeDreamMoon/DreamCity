// Copyright DreamMoon. All Rights Reserved.

// A station's lifts: beside each raised station's stair and escalator, outside them, a bridge level off the platform to a
// glass shaft on the sidewalk; by each underground entrance, a kiosk on the sidewalk over a shaft down to a passage to the
// entrance's foot. Ridden either way, standing; nobody's nearest way.

#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStationStairs.h"
#include "DreamCityTransit.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationLiftTests
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both along y = 30 m, a station halfway between --
	 *  its platforms crossing nothing -- and another over the east avenue; each stair with an escalator and a lift. */
	const TCHAR* const Town = TEXT(R"DCT(city Raised(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; Escalator = StationEscalator; Lift = true; }
            Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);
            station Middle { Line = Line; At = 100m; }
            station Over { Line = Line; At = 350m; }
        }
        class Avenue          { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class StationStair    { Width = 2.4m; Sidewalk = 0m; Foot = true; }
        class StationEscalator { Width = 1.2m; Sidewalk = 0m; Foot = true; Moving = 0.5; }
    }
    district Town { Fill = none; }
}
)DCT");

	const TCHAR* const Raised = TEXT("Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);");
	const TCHAR* const Underground = TEXT("Line = line((-150m, 30m, -15m), (450m, 30m, -15m), Class = Metro, Level = -1);");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Raised.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Raised.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	/** Each lift's edge in the walk graph, by its lift. */
	TArray<int32> LiftEdges(const FDreamCityWalkGraph& Walks)
	{
		TArray<int32> Out;
		for (int32 Edge = 0; Edge < Walks.GetEdges().Num(); ++Edge)
		{
			if (Walks.GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Lift)
			{
				Out.Add(Edge);
			}
		}
		return Out;
	}

	/** The walk node on a platform nearest a point in plan; INDEX_NONE where none is. */
	int32 NearestOnPlatform(const FDreamCityWalkGraph& Walks, const FDreamCityLayout& Layout, const FVector& Point)
	{
		int32 Nearest = INDEX_NONE;
		for (int32 Node = 0; Node < Walks.GetNodes().Num(); ++Node)
		{
			const FVector& At = Walks.GetNodes()[Node];
			const bool bOn = Layout.Platforms.ContainsByPredicate([&At](const FDreamCityDeck& Deck)
			{
				return FMath::Abs(At.Z - Deck.Z) < 5.0 && FBox2D(Deck.Outline).ExpandBy(1.0).IsInside(FVector2D(At));
			});
			if (bOn && (Nearest == INDEX_NONE || FVector::Dist2D(At, Point) < FVector::Dist2D(Walks.GetNodes()[Nearest], Point)))
			{
				Nearest = Node;
			}
		}
		return Nearest;
	}

	/** Whether a baked surface of a kind has a triangle round a lift's shaft, its middle in plan by the shaft and it reaching
	 *  between two heights. */
	bool HasIn(const UDreamCityData& Data, const EDreamCitySurfaceKind Kind, const FDreamCityLift& Lift, const double Low, const double High)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == Kind && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const double Lowest = FMath::Min3(A.Z, B.Z, C.Z);
				const double Highest = FMath::Max3(A.Z, B.Z, C.Z);
				if (FVector2D::Distance(FVector2D((A + B + C) / 3.0), Lift.Shaft) <= Lift.Size * 0.75 && Lowest < High && Highest > Low)
				{
					return true;
				}
			}
		}
		return false;
	}
}

using namespace DreamCityStationLiftTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedLiftTest, "DreamCity.Transit.Lifts.ARaisedStationHasALiftBesideEachStairUpFromTheSidewalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedLiftTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	TestTrue(TEXT("the class has lifts"), City.Definition.RailClasses.Num() == 1 && City.Definition.RailClasses[0].bLift);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const double PlatformTop = 1200.0 + DreamCity::Transit::PlatformHeight;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("no lift left out, no junction overlapping another: %s"), *Diagnostic.ToString()),
			Diagnostic.Code == TEXT("DCT5504") || Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5207"));
	}

	// The ground kept open beside the line has room for the stair, its escalator and the lift's bridge.
	TestTrue(TEXT("the line keeps room beside it for a stair, its escalator and a lift's bridge"), Layout.Transit.Lines.Num() == 1
		&& FMath::IsNearlyEqual(DreamCity::Transit::MarginOf(Layout.Transit.Lines[0]),
			2.0 * DreamCity::StationStairGap + 240.0 + DreamCity::EscalatorGap + 120.0 + DreamCity::LiftGap + 240.0, 1.0));

	// A lift for each side of each station, from the sidewalk to the platform's level, its doors facing back along its bridge.
	TestEqual(TEXT("a lift for each stair"), Layout.Lifts.Num(), 4);
	for (const FDreamCityLift& Lift : Layout.Lifts)
	{
		TestTrue(FString::Printf(TEXT("lift %s up from the street to the platform (%.0f to %.0f)"), *Lift.Id.ToString(), Lift.Street.Z, Lift.Way.Z),
			!Lift.bDown && Lift.Street.Z < 100.0 && FMath::Abs(Lift.Way.Z - PlatformTop) < 5.0);
		TestTrue(TEXT("its shaft beside the line, outside the escalator"), FMath::Abs(Lift.Shaft.Y - 3000.0) > 450.0 + 240.0 + DreamCity::EscalatorGap + 120.0);
		TestTrue(TEXT("its door on the shaft's face"), FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Lift.Way), Lift.Shaft), Lift.Size * 0.5, 1.0)
			&& FVector2D::DotProduct(Lift.Facing, FVector2D(Lift.Way) - Lift.Shaft) > 0.0);
	}

	// Baked: glass round each shaft up past the platform, a roof over it; each lift a walkway, from the sidewalk to its bridge.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	for (const FDreamCityLift& Lift : Layout.Lifts)
	{
		TestTrue(TEXT("its glass, from the street"), HasIn(*Data, EDreamCitySurfaceKind::LiftGlass, Lift, Lift.Street.Z, Lift.Street.Z + 300.0));
		TestTrue(TEXT("its glass, up past the platform"), HasIn(*Data, EDreamCitySurfaceKind::LiftGlass, Lift, Lift.Way.Z, Lift.Way.Z + DreamCity::LiftHeadroom));
		TestTrue(TEXT("its roof"), HasIn(*Data, EDreamCitySurfaceKind::Viaduct, Lift, Lift.Way.Z + DreamCity::LiftHeadroom - 1.0, Lift.Way.Z + DreamCity::LiftHeadroom + DreamCity::LiftRoof + 1.0));
	}
	// Its glass the street kit's panes, dark at night -- no room lit behind it, as a bridge's glazing has.
	const FDreamCitySurfaceMesh* Glass = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::LiftGlass; });
	TestTrue(TEXT("the lifts' glass in the plugin's lift glass"), Glass && DreamCity::SurfaceMaterialPath(*Glass) == TEXT("/DreamCity/Materials/Streets/MI_LiftGlass"));
	TestFalse(TEXT("none of it a bridge's glazing"), Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Glazing; }));
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Data->Traffic);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const TArray<int32> Lifts = LiftEdges(*Walks);
	TestEqual(TEXT("each lift walked as one"), Lifts.Num(), Layout.Lifts.Num());
	if (Lifts.IsEmpty())
	{
		return true;
	}
	for (const int32 Lift : Lifts)
	{
		const FDreamCityWalkEdge& Ride = Edges[Lift];
		const FVector Bottom = Walks->GetNodes()[Ride.Start];
		const FVector Top = Walks->GetNodes()[Ride.End];
		TestTrue(FString::Printf(TEXT("from the sidewalk (%s) up to the bridge's end (%s), either way"), *Bottom.ToString(), *Top.ToString()),
			Bottom.Z < 100.0 && FMath::Abs(Top.Z - PlatformTop) < 5.0 && Ride.LeavesFrom(Ride.Start) && Ride.LeavesFrom(Ride.End) && Ride.IsRidden());
		// The bridge comes off the platform: up the lift and along it is a way onto the platform, and back down again.
		const int32 OnPlatform = NearestOnPlatform(*Walks, Layout, Top);
		TestTrue(TEXT("the lift and its bridge are a way onto the platform"), OnPlatform != INDEX_NONE && Walks->PieceOf(OnPlatform) == Walks->PieceOf(Ride.Start)
			&& !Walks->FindRoute(Ride.Start, OnPlatform).IsEmpty());
		// Nobody's nearest way: halfway up the shaft, the nearest is no lift.
		const FVector Halfway = FMath::Lerp(Bottom, Top, 0.5);
		const FDreamCityWalkPoint Nearest = Walks->FindNearest(Halfway, 2000.0);
		TestTrue(TEXT("never found in its shaft"), !Nearest.IsValid() || Edges[Nearest.Edge].Kind != EDreamCityWalkwayKind::Lift);
	}
	// Up, the escalator beside it is cheaper; from the lift's own door at the top down to the street, the lift.
	const FDreamCityWalkEdge& First = Edges[Lifts[0]];
	TestTrue(TEXT("the way down from its top door takes it"), Walks->FindRoute(First.End, First.Start).Contains(Lifts[0]));

	// Ridden: someone stepping in at the street is carried up at its speed, their feet still.
	const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Data->Traffic);
	const TSharedRef<const FDreamCityCrossings> Crossings = MakeShared<const FDreamCityCrossings>(Data->Traffic, *Lanes, *Walks);
	FDreamCityCrowdSettings Settings;
	Settings.MaxPeople = 0;
	FDreamCityCrowdSim Crowd(Walks, Crossings, {}, Settings, 7);
	FDreamCityPersonPlace Place;
	Place.Edge = Lifts[0];
	Place.bForward = true;
	Place.Distance = 20.0;
	const FDreamCityAgentHandle Rider = Crowd.Add(Place);
	FDreamCityViewer Viewer;
	Viewer.Location = Walks->GetNodes()[First.Start] + FVector(0.0, 0.0, 500.0);
	for (int32 Round = 0; Round < 90; ++Round)
	{
		Crowd.Step(1.0 / 30.0, { Viewer }, nullptr);
	}
	const FDreamCityPerson* Carried = Crowd.GetPeople().Find(Rider);
	if (TestNotNull(TEXT("still there"), Carried))
	{
		TestTrue(FString::Printf(TEXT("carried at its speed (%.1f cm/s), riding, their feet still (%.1f cm walked)"), Carried->Speed, Carried->Walked),
			Carried->Place.Edge == Lifts[0] && FMath::IsNearlyEqual(Carried->Speed, FDreamCityWalkGraph::LiftSpeed, 1.0) && Crowd.IsRiding(*Carried)
			&& Crowd.WalkingSpeedOf(*Carried) == 0.0 && Carried->Walked < 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundLiftTest, "DreamCity.Transit.Lifts.AnUndergroundEntranceHasALiftDownFromAKiosk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundLiftTest::RunTest(const FString& Parameters)
{
	// The metro 15 m under the town.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(Raised, Underground));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("no lift left out: %s"), *Diagnostic.ToString()), Diagnostic.Code == TEXT("DCT5504"));
	}
	int32 Entrances = 0;
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		Entrances += Edge.Class == TEXT("StationStair") && Edge.Points[0].Z > -100.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("a lift by entrances (%d lifts, %d entrances)"), Layout.Lifts.Num(), Entrances), Layout.Lifts.Num() >= 2 && Layout.Lifts.Num() <= Entrances);
	for (const FDreamCityLift& Lift : Layout.Lifts)
	{
		TestTrue(FString::Printf(TEXT("lift %s down from the street (%.0f) to the passage (%.0f), under its kiosk"), *Lift.Id.ToString(), Lift.Street.Z, Lift.Way.Z),
			Lift.bDown && Lift.Street.Z > Lift.Way.Z + 1000.0 && FVector2D::Distance(FVector2D(Lift.Way), Lift.Shaft) < 1.0);
	}

	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	for (const FDreamCityLift& Lift : Layout.Lifts)
	{
		TestTrue(TEXT("its kiosk's glass on the street"), HasIn(*Data, EDreamCitySurfaceKind::LiftGlass, Lift, Lift.Street.Z, Lift.Street.Z + DreamCity::LiftHeadroom));
		TestTrue(TEXT("its shaft walled through the ground"), HasIn(*Data, EDreamCitySurfaceKind::Tunnel, Lift, Lift.Way.Z + DreamCity::LiftHeadroom, Lift.Street.Z));
	}
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Data->Traffic);
	const TArray<int32> Lifts = LiftEdges(*Walks);
	TestEqual(TEXT("each lift walked as one"), Lifts.Num(), Layout.Lifts.Num());
	// Down it and along the passage to the entrance's foot, and on to the platform.
	for (const int32 Lift : Lifts)
	{
		const FDreamCityWalkEdge& Ride = Walks->GetEdges()[Lift];
		const FVector Street = Walks->GetNodes()[Ride.Start];
		const FVector Below = Walks->GetNodes()[Ride.End];
		TestTrue(FString::Printf(TEXT("from the sidewalk (%s) down (%s)"), *Street.ToString(), *Below.ToString()), Street.Z > Below.Z + 1000.0);
		const int32 OnPlatform = NearestOnPlatform(*Walks, Layout, Below);
		TestTrue(TEXT("on to the platform"), OnPlatform != INDEX_NONE && !Walks->FindRoute(Ride.End, OnPlatform).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationLiftWordsTest, "DreamCity.Transit.Lifts.TheDctSaysWhatALiftMustBe",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationLiftWordsTest::RunTest(const FString& Parameters)
{
	const auto Says = [this](const FString& Text, const TCHAR* What)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Raised.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Raised.dct"), DreamCityTests::SmallSources(Files));
		return City.Diagnostics.ContainsByPredicate([What](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Message.Contains(What); });
	};
	const FString Base = Town;
	TestTrue(TEXT("a lift that is not true or false"), Says(Base.Replace(TEXT("Lift = true;"), TEXT("Lift = 2;")), TEXT("Lift is true")));
	TestTrue(TEXT("a lift with no stairs to stand beside"), Says(Base.Replace(TEXT("Stairs = StationStair; Escalator = StationEscalator; "), TEXT("")), TEXT("a lift stands beside a station's stairs")));
	return true;
}

#endif
