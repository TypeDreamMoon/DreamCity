// Copyright DreamMoon. All Rights Reserved.

// A raised station's escalators: an escalator beside each of its stairs, outside it, off the platform behind the stair's way
// and down beside its flight onto the same sidewalk, which people ride up, standing, and never down.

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
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationEscalatorTests
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both along y = 30 m, a station halfway between --
	 *  its platforms crossing nothing -- and another over the east avenue. */
	const TCHAR* const Town = TEXT(R"DCT(city Raised(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; Escalator = StationEscalator; }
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

	/** The town; where bLibrary, its escalators dressed by the library's profile for them, with the library's street kit. */
	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text, const bool bLibrary = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Dct = Text;
		if (bLibrary)
		{
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
			for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
			{
				FString Read;
				Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
				Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
			}
			Dct = TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n") + Dct.Replace(TEXT("Moving = 0.5; }"), TEXT("Moving = 0.5; Profile = Escalator; }"));
		}
		Files.Texts.Add(TEXT("Cities/Raised.dct"), Dct);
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

	/** The highest and lowest of a way's points. */
	FVector TopOf(const TArray<FVector>& Points)
	{
		return Points[0].Z > Points.Last().Z ? Points[0] : Points.Last();
	}

	FVector FootOf(const TArray<FVector>& Points)
	{
		return Points[0].Z > Points.Last().Z ? Points.Last() : Points[0];
	}
}

using namespace DreamCityStationEscalatorTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationEscalatorTest, "DreamCity.Transit.Escalators.AnEscalatorStandsBesideEachStairAndCarriesPeopleUpIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationEscalatorTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityRoadClass* Escalator = City.Definition.Classes.FindByPredicate([](const FDreamCityRoadClass& Class) { return Class.Name == TEXT("StationEscalator"); });
	TestTrue(TEXT("the class names its escalators, a way on foot that moves at 50 cm/s"), City.Definition.RailClasses.Num() == 1
		&& City.Definition.RailClasses[0].Escalator == TEXT("StationEscalator") && Escalator && FMath::IsNearlyEqual(Escalator->Street.Moving, 50.0));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const double PlatformTop = 1200.0 + DreamCity::Transit::PlatformHeight;

	// Each side of each station, a stair and an escalator: Over's come down beyond the avenue under its platforms, onto its
	// far sidewalk. The two leave the platform apart and never meet: no junction between them, none too close to the next.
	const TArray<FDreamCityStationStair> Stairs = DreamCity::StationStairs(Layout.Transit, City.Definition.RailClasses, City.Definition.Classes, City.Definition.Roads, City.Definition.Kerb);
	for (int32 Station = 0; Station < 2; ++Station)
	{
		for (const int32 Side : { 1, -1 })
		{
			for (const bool bEscalator : { false, true })
			{
				const FDreamCityStationStair* Found = Stairs.FindByPredicate([&](const FDreamCityStationStair& Stair) { return Stair.Station == Station && Stair.Side == Side && Stair.bEscalator == bEscalator; });
				const double FootX = Found ? FootOf(Found->Road.Points).X : 0.0;
				TestTrue(FString::Printf(TEXT("station %d, side %d: %s (its foot at x = %.0f)"), Station, Side, bEscalator ? TEXT("an escalator") : TEXT("a stair"), FootX),
					Found && (Station == 0 || FMath::Abs(FootX - 20000.0) < 1000.0));
			}
		}
	}
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("no junction overlaps another: %s"), *Diagnostic.ToString()), Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5207"));
	}

	// The ground kept open beside the line has room for a stair and its escalator to come down through.
	TestTrue(TEXT("the line keeps room beside it for a stair and its escalator"), Layout.Transit.Lines.Num() == 1
		&& FMath::IsNearlyEqual(DreamCity::Transit::MarginOf(Layout.Transit.Lines[0]), 2.0 * DreamCity::StationStairGap + 240.0 + DreamCity::EscalatorGap + 120.0, 1.0));

	// Beside each stair, outside it, the escalator: as far off it as half of each and the gap, from the platform's level down
	// onto the same sidewalk.
	TArray<FVector> StairFeet;
	TArray<FVector> EscalatorFeet;
	for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
	{
		if (Edge.Points.Num() < 3)
		{
			continue;
		}
		if (Edge.Class == TEXT("StationStair") && FootOf(Edge.Points).Z < 100.0)
		{
			StairFeet.Add(FootOf(Edge.Points));
		}
		else if (Edge.Class == TEXT("StationEscalator"))
		{
			EscalatorFeet.Add(FootOf(Edge.Points));
			TestTrue(FString::Printf(TEXT("an escalator's top at the platform's level (%s)"), *TopOf(Edge.Points).ToString()), FMath::Abs(TopOf(Edge.Points).Z - PlatformTop) < 5.0);
		}
	}
	TestTrue(FString::Printf(TEXT("an escalator for each stair (%d, %d)"), EscalatorFeet.Num(), StairFeet.Num()), EscalatorFeet.Num() == StairFeet.Num() && EscalatorFeet.Num() == 4);
	const double Apart = 240.0 * 0.5 + DreamCity::EscalatorGap + 120.0 * 0.5;
	for (const FVector& Foot : EscalatorFeet)
	{
		const FVector* Stair = StairFeet.FindByPredicate([&Foot](const FVector& Each) { return FVector::Dist2D(Each, Foot) < 400.0; });
		TestTrue(FString::Printf(TEXT("its foot beside a stair's, outside it, on the sidewalk (%s)"), *Foot.ToString()), Stair
			&& FMath::IsNearlyEqual(FMath::Abs(Foot.Y - 3000.0) - FMath::Abs(Stair->Y - 3000.0), Apart, 5.0) && FMath::Abs(Foot.Z - Stair->Z) < 5.0);
	}

	// Baked: each escalator a walkway people ride up, never down; the way up from the street rides it, the way down walks the stair.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	// Its sides are its profile's, its balustrades: no parapet stands on an escalator, nothing of the raised ways over it.
	int32 Over = 0;
	for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
	{
		for (const FDreamCitySurfaceMesh& Surface : Edge.Class == TEXT("StationEscalator") ? Data->Surfaces : TArray<FDreamCitySurfaceMesh>())
		{
			for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Viaduct && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
				for (int32 Point = 0; Point + 1 < Edge.Points.Num(); ++Point)
				{
					const FVector2D A(Edge.Points[Point]);
					const FVector2D Ab = FVector2D(Edge.Points[Point + 1]) - A;
					const double T = FMath::Clamp(FVector2D::DotProduct(FVector2D(Middle) - A, Ab) / FMath::Max(Ab.SizeSquared(), 1.0), 0.0, 1.0);
					if (FVector2D::Distance(A + Ab * T, FVector2D(Middle)) < 70.0 && Middle.Z > FMath::Lerp(Edge.Points[Point].Z, Edge.Points[Point + 1].Z, T) + 30.0)
					{
						++Over;
						break;
					}
				}
			}
		}
	}
	TestEqual(TEXT("nothing stands on an escalator's way, no parapet"), Over, 0);

	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Data->Traffic);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	int32 Rides = INDEX_NONE;
	for (int32 Edge = 0; Edge < Edges.Num() && Rides == INDEX_NONE; ++Edge)
	{
		Rides = Edges[Edge].Kind == EDreamCityWalkwayKind::Escalator ? Edge : INDEX_NONE;
	}
	if (!TestTrue(TEXT("an escalator walked as one"), Rides != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityWalkEdge& Ride = Edges[Rides];
	const int32 Bottom = Ride.Moving > 0.0f ? Ride.Start : Ride.End;
	const int32 Up = Ride.Moving > 0.0f ? Ride.End : Ride.Start;
	TestTrue(TEXT("it carries people up, at its class's speed"), Walks->GetNodes()[Up].Z > Walks->GetNodes()[Bottom].Z + 500.0 && FMath::IsNearlyEqual(FMath::Abs(Ride.Moving), 50.0f));
	TestTrue(TEXT("up from its foot"), Walks->FindRoute(Bottom, Up).Contains(Rides));
	const TArray<int32> Down = Walks->FindRoute(Up, Bottom);
	TestTrue(TEXT("and down by another way, never down it"), !Down.IsEmpty() && !Down.Contains(Rides));

	// Ridden: someone stepping on at its foot is carried up at its speed, their feet still.
	const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Data->Traffic);
	const TSharedRef<const FDreamCityCrossings> Crossings = MakeShared<const FDreamCityCrossings>(Data->Traffic, *Lanes, *Walks);
	FDreamCityCrowdSettings Settings;
	Settings.MaxPeople = 0;
	FDreamCityCrowdSim Crowd(Walks, Crossings, {}, Settings, 7);
	FDreamCityPersonPlace Place;
	Place.Edge = Rides;
	Place.bForward = Ride.Moving > 0.0f;
	Place.Distance = Place.bForward ? 50.0 : Ride.Length - 50.0;
	const FDreamCityAgentHandle Rider = Crowd.Add(Place);
	FDreamCityViewer Viewer;
	Viewer.Location = Walks->GetNodes()[Bottom] + FVector(0.0, 0.0, 500.0);
	for (int32 Round = 0; Round < 90; ++Round)
	{
		Crowd.Step(1.0 / 30.0, { Viewer }, nullptr);
	}
	const FDreamCityPerson* Carried = Crowd.GetPeople().Find(Rider);
	if (TestNotNull(TEXT("still there"), Carried))
	{
		TestTrue(FString::Printf(TEXT("carried at its speed (%.1f cm/s), riding, their feet still (%.1f cm walked)"), Carried->Speed, Carried->Walked),
			Carried->Place.Edge == Rides && FMath::IsNearlyEqual(Carried->Speed, 50.0, 1.0) && Crowd.IsRiding(*Carried) && Crowd.WalkingSpeedOf(*Carried) == 0.0 && Carried->Walked < 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationEscalatorProfileTest, "DreamCity.Transit.Escalators.TheLibraryDressesAnEscalatorWithBalustrades",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationEscalatorProfileTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town, true);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNetwork& Network = Built.Layout.Network;
	// Each escalator, by the library's profile for it: a balustrade along either side of it, the whole way down.
	int32 Escalators = 0;
	for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		if (Edge.Class != TEXT("StationEscalator"))
		{
			continue;
		}
		++Escalators;
		const FDreamCityDressedStreet* Dressed = Built.Streets.FindByPredicate([SubEdge](const FDreamCityDressedStreet& Street) { return Street.SubEdge == SubEdge; });
		double Length = 0.0;
		for (int32 Point = 0; Point + 1 < Edge.Points.Num(); ++Point)
		{
			Length += FVector::Dist(Edge.Points[Point], Edge.Points[Point + 1]);
		}
		int32 Panes = 0;
		for (const FDreamCityGrammarInstance& Instance : Dressed ? Dressed->Output.Instances : TArray<FDreamCityGrammarInstance>())
		{
			Panes += Instance.Slot == TEXT("Balustrade") ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("escalator %s, %.0f cm long: its balustrades (%d panes)"), *Edge.Id.ToString(), Length, Panes), Panes >= FMath::FloorToInt32(Length / 100.0));
	}
	TestEqual(TEXT("each escalator dressed"), Escalators, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationEscalatorWordsTest, "DreamCity.Transit.Escalators.TheDctSaysWhatAnEscalatorMustBe",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationEscalatorWordsTest::RunTest(const FString& Parameters)
{
	const auto Says = [this](const FString& Text, const TCHAR* What)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Raised.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Raised.dct"), DreamCityTests::SmallSources(Files));
		return City.Diagnostics.ContainsByPredicate([What](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Message.Contains(What); });
	};
	const FString Base = Town;
	TestTrue(TEXT("an escalator that does not move"), Says(Base.Replace(TEXT("Foot = true; Moving = 0.5;"), TEXT("Foot = true;")), TEXT("its escalators carry people on foot")));
	TestTrue(TEXT("a class that moves people not on foot"), Says(Base.Replace(TEXT("Sidewalk = 0m; Foot = true; Moving = 0.5;"), TEXT("Sidewalk = 0m; Moving = 0.5;")), TEXT("says Foot = true too")));
	TestTrue(TEXT("an escalator with no stairs to stand beside"), Says(Base.Replace(TEXT("Stairs = StationStair; "), TEXT("")), TEXT("name its Stairs too")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundEscalatorTest, "DreamCity.Transit.Escalators.AnUndergroundEntranceHasItsEscalatorBehindItsStair",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundEscalatorTest::RunTest(const FString& Parameters)
{
	// The metro 15 m under the town.
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);"),
		TEXT("Line = line((-150m, 30m, -15m), (450m, 30m, -15m), Class = Metro, Level = -1);")));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TArray<const FDreamCityParentEdge*> Stairs;
	TArray<const FDreamCityParentEdge*> Escalators;
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		if (Edge.Class == TEXT("StationStair"))
		{
			Stairs.Add(&Edge);
		}
		else if (Edge.Class == TEXT("StationEscalator"))
		{
			Escalators.Add(&Edge);
		}
	}
	TestTrue(TEXT("entrances"), Stairs.Num() >= 2);
	TestEqual(TEXT("an escalator to each"), Escalators.Num(), Stairs.Num());
	TestFalse(TEXT("below everything else"), Layout.Network.SubEdges.ContainsByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("StationEscalator") && Edge.Layer >= 0; }));
	// The stair and the escalator never meet: no junction between them that the gap has no room for.
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("no junction overlaps another: %s"), *Diagnostic.ToString()), Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5207"));
	}
	// How far a point is from a way, by its points.
	const auto Off = [](const FDreamCityParentEdge& Way, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Way.Points.Num(); ++Index)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist(Point, FMath::ClosestPointOnSegment(Point, Way.Points[Index], Way.Points[Index + 1])));
		}
		return Nearest;
	};
	for (const FDreamCityParentEdge* Escalator : Escalators)
	{
		// From beside a stair's landing, a kerb up, to beside its way on at the platform's level: within reach of a step across,
		// touching it nowhere.
		const FVector Top = Escalator->Points[0];
		const FVector Foot = Escalator->Points.Last();
		const FDreamCityParentEdge* const* Stair = Stairs.FindByPredicate([&Top, &Off](const FDreamCityParentEdge* Each) { return Off(*Each, Top) < 300.0; });
		if (!TestNotNull(FString::Printf(TEXT("it starts beside a stair's landing (%s)"), *Top.ToString()), Stair))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("and ends beside the same stair's way on (%s, %.0f off)"), *Foot.ToString(), Off(**Stair, Foot)), Off(**Stair, Foot) < 300.0);
		TestTrue(FString::Printf(TEXT("touching it nowhere (%.0f, %.0f off)"), Off(**Stair, Top), Off(**Stair, Foot)), Off(**Stair, Top) > 150.0 && Off(**Stair, Foot) > 150.0);
		TestTrue(TEXT("down from the street to the platforms' level"), Top.Z > Foot.Z + 1000.0);
		// Behind the stair: further from the avenue it runs along than the stair's flight.
		const auto FromAvenue = [](const FVector& Point) { return FMath::Min(FMath::Abs(Point.X), FMath::Abs(Point.X - 20000.0)); };
		double StairOff = 0.0;
		double EscalatorOff = 0.0;
		for (const FVector& Point : (*Stair)->Points)
		{
			StairOff = FMath::Max(StairOff, Point.Z > Foot.Z + 10.0 && Point.Z < Top.Z - 10.0 ? FromAvenue(Point) : 0.0);
		}
		for (const FVector& Point : Escalator->Points)
		{
			EscalatorOff = FMath::Max(EscalatorOff, Point.Z > Foot.Z + 10.0 && Point.Z < Top.Z - 10.0 ? FromAvenue(Point) : 0.0);
		}
		TestTrue(FString::Printf(TEXT("its flight behind the stair's (%.0f, the stair's %.0f)"), EscalatorOff, StairOff), EscalatorOff > StairOff + 100.0);
	}
	// Ridden up, out of the ground.
	int32 Up = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		if (Walk.Kind == EDreamCityWalkwayKind::Escalator)
		{
			const FVector From = Walk.Moving > 0.0f ? Walk.Points[0] : Walk.Points.Last();
			const FVector To = Walk.Moving > 0.0f ? Walk.Points.Last() : Walk.Points[0];
			Up += To.Z > From.Z + 1000.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("each ridden up out of the ground"), Up, Escalators.Num());

	// Stepped into off the sidewalk: from the avenue's sidewalk by each entrance's landing, a way down to a platform -- the
	// short landing the stair's top takes in walked over all the same.
	const FDreamCityWalkGraph Walks(Layout.Traffic);
	for (const FDreamCityParentEdge* Stair : Stairs)
	{
		const FVector Landing = Stair->Points[0];
		if (Landing.Z < -100.0)
		{
			continue;
		}
		const double Avenue = Landing.X < 10000.0 ? 0.0 : 20000.0;
		const FDreamCityWalkPoint Street = Walks.FindNearest(Landing + FVector(300.0 * FMath::Sign(Avenue - Landing.X), 0.0, 0.0), 300.0);
		int32 OnPlatform = INDEX_NONE;
		for (int32 Node = 0; Node < Walks.GetNodes().Num(); ++Node)
		{
			const FVector& At = Walks.GetNodes()[Node];
			const bool bOn = Layout.Platforms.ContainsByPredicate([&At](const FDreamCityDeck& Deck)
			{
				return FMath::Abs(At.Z - Deck.Z) < 5.0 && FBox2D(Deck.Outline).ExpandBy(1.0).IsInside(FVector2D(At));
			});
			if (bOn && (OnPlatform == INDEX_NONE || FVector::Dist2D(At, Landing) < FVector::Dist2D(Walks.GetNodes()[OnPlatform], Landing)))
			{
				OnPlatform = Node;
			}
		}
		const int32 From = Street.IsValid() ? Walks.GetEdges()[Street.Edge].Start : INDEX_NONE;
		TestTrue(FString::Printf(TEXT("from the sidewalk by the landing at %s down to the platform"), *Landing.ToString()),
			From != INDEX_NONE && OnPlatform != INDEX_NONE && !Walks.FindRoute(From, OnPlatform).IsEmpty());
		// And up from the platform the escalator's way: stepped onto from the stair's way on, off onto its landing.
		const TArray<int32> Climb = From != INDEX_NONE && OnPlatform != INDEX_NONE ? Walks.FindRoute(OnPlatform, From) : TArray<int32>();
		TestTrue(FString::Printf(TEXT("up from the platform to the sidewalk by %s on the escalator"), *Landing.ToString()),
			Climb.ContainsByPredicate([&Walks](const int32 Edge) { return Walks.GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Escalator; }));
	}
	return true;
}

#endif
