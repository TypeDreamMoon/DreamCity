// Copyright DreamMoon. All Rights Reserved.

// How a junction is run: by lights where three roads or more come in, unless a road's class or the .dct says otherwise --
// a road that stops before it, one that gives way, one on its way. Where no lights stand, a vehicle from a road that stops
// stands at its line first, and gives way to whoever has the way over it; nobody goes onto a way through the junction that
// crosses one somebody is on. The corners read how each road comes in, and the bake paints the city's stop word before the
// line.

#include "DreamCityArrows.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityVehicleSim.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionControlTests
{
	using namespace DreamCityTests;

	/** An avenue, and a lane that stops before it, meeting it at a T. */
	const TCHAR* const Town = TEXT(R"DCT(city Stops(Seed = 21)
{
    Boundary = rect(Size = (400m, 300m));
    StopWord = "STOP";
    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        Side = line((0m, 0m), (0m, 160m), Class = Lane);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Priority = 3; Crossing = 3m; }
        class Lane   { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Crossing = 3m; Control = Stop; }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Stops.dct"), Text);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Stops.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	FName ClassOfLane(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
		return SubEdge == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[SubEdge].Class;
	}

	/** The node where the lane meets the avenue. */
	int32 TeeOf(const FDreamCityLayout& Layout)
	{
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			if (FVector2D(Layout.Network.Nodes[Node].Position).Equals(FVector2D::ZeroVector, 100.0))
			{
				return Node;
			}
		}
		return INDEX_NONE;
	}

	/** What each lane's road says, as a sim is told it. */
	TArray<FDreamCityLaneRule> RulesOf(const FDreamCityLayout& Layout, const FDreamCityDefinition& Definition)
	{
		TArray<FDreamCityLaneRule> Rules;
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			FDreamCityLaneRule& Rule = Rules.AddDefaulted_GetRef();
			const FName Class = ClassOfLane(Layout, Lane);
			if (const FDreamCityRoadClass* Of = Definition.Classes.FindByPredicate([Class](const FDreamCityRoadClass& Each) { return Each.Name == Class; }))
			{
				Rule.Control = Of->Street.Control;
				Rule.Rank = Of->Street.Rank;
			}
		}
		return Rules;
	}
}

namespace DreamCityJunctionControlTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionRulesTest, "DreamCity.Traffic.JunctionControl.HowEachJunctionIsRun",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionRulesTest::RunTest(const FString& Parameters)
{
	// A junction, 0, four roads in from 1 to 4; 1 and 3 an avenue, rank 3, and 2 and 4 a lane, rank 1.
	const auto Junction = [](const EDreamCityControl Avenue, const EDreamCityControl Lane)
	{
		TArray<FDreamCitySignalMovement> Movements;
		for (const int32 From : { 1, 2, 3, 4 })
		{
			const bool bAvenue = From % 2 == 1;
			Movements.Add({ 0, From, false, bAvenue ? Avenue : Lane, bAvenue ? 3 : 1 });
		}
		return Movements;
	};
	using EC = EDreamCityControl;
	using EA = EDreamCityApproach;
	TestTrue(TEXT("every road Auto: lights"), DreamCity::JunctionRules(Junction(EC::Auto, EC::Auto)).Signalled.Contains(0));
	TestTrue(TEXT("one road Signals: lights"), DreamCity::JunctionRules(Junction(EC::Signals, EC::Stop)).Signalled.Contains(0));
	const FDreamCityJunctionRules Stopping = DreamCity::JunctionRules(Junction(EC::Auto, EC::Stop));
	TestFalse(TEXT("a lane that stops: no lights"), Stopping.Signalled.Contains(0));
	TestTrue(TEXT("the avenue on its way, the lane stopping"), Stopping.ApproachOf(0, 1) == EA::Free && Stopping.ApproachOf(0, 3) == EA::Free
		&& Stopping.ApproachOf(0, 2) == EA::Stop && Stopping.ApproachOf(0, 4) == EA::Stop);
	const FDreamCityJunctionRules Lower = DreamCity::JunctionRules(Junction(EC::Stop, EC::Auto));
	TestTrue(TEXT("an Auto road of a lower rank gives way"), Lower.ApproachOf(0, 2) == EA::Yield && Lower.ApproachOf(0, 1) == EA::Stop);
	const FDreamCityJunctionRules Open = DreamCity::JunctionRules(Junction(EC::None, EC::Yield));
	TestTrue(TEXT("None on its way, Yield giving way"), Open.ApproachOf(0, 1) == EA::Free && Open.ApproachOf(0, 2) == EA::Yield);

	// What the .dct says of the junction over its roads.
	const TMap<int32, EDreamCityControl> AllStop = { { 0, EC::Stop } };
	const FDreamCityJunctionRules FourWay = DreamCity::JunctionRules(Junction(EC::Auto, EC::Auto), AllStop);
	TestTrue(TEXT("a junction told Stop: every road stops"), !FourWay.Signalled.Contains(0) && FourWay.ApproachOf(0, 1) == EA::Stop && FourWay.ApproachOf(0, 4) == EA::Stop);
	const TMap<int32, EDreamCityControl> Lit = { { 0, EC::Signals } };
	TestTrue(TEXT("a junction told Signals: lights"), DreamCity::JunctionRules(Junction(EC::Stop, EC::Stop), Lit).Signalled.Contains(0));
	const TMap<int32, EDreamCityControl> Nothing = { { 0, EC::None } };
	const FDreamCityJunctionRules Free = DreamCity::JunctionRules(Junction(EC::Auto, EC::Stop), Nothing);
	TestTrue(TEXT("a junction told None: every road on its way"), !Free.Signalled.Contains(0) && Free.ApproachOf(0, 2) == EA::Free);

	// A freeway through it: no rule at all.
	TArray<FDreamCitySignalMovement> Freeway = Junction(EC::Auto, EC::Stop);
	Freeway[0].bFreeway = true;
	const FDreamCityJunctionRules Merging = DreamCity::JunctionRules(Freeway);
	TestTrue(TEXT("a freeway runs through: no lights and no rule"), Merging.Signalled.IsEmpty() && Merging.Approaches.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionControlCityTest, "DreamCity.Traffic.JunctionControl.TheDctTheCornersAndTheBakeSayIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionControlCityTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityRoadClass* Lane = City.Definition.Classes.FindByPredicate([](const FDreamCityRoadClass& Each) { return Each.Name == TEXT("Lane"); });
	TestTrue(TEXT("the lane's class stops"), Lane && Lane->Street.Control == EDreamCityControl::Stop);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 Tee = TeeOf(Layout);
	if (!TestTrue(TEXT("the T"), Tee != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityJunctionRules Rules = DreamCity::JunctionRulesOf(Layout, City.Definition.Classes);
	TestFalse(TEXT("no lights at the T"), Rules.Signalled.Contains(Tee));

	// Its corners: by the lane's end, stopping; by the avenue's, on its way.
	int32 Corners = 0;
	int32 Wrong = 0;
	for (const FDreamCityCornerPiece& Corner : DreamCity::CornerPieces(Layout, City.Definition.Classes, Rules))
	{
		if (Corner.Node != Tee)
		{
			continue;
		}
		++Corners;
		const auto Expect = [&Layout](const int32 SubEdge) { return Layout.Network.SubEdges[SubEdge].Class == TEXT("Lane") ? 2.0 : 0.0; };
		const TMap<FName, double>& Values = Corner.Piece.Section.Values;
		Wrong += Values.FindRef(DreamCity::CornerValues::FirstControl) != Expect(Corner.First) || Values.FindRef(DreamCity::CornerValues::LastControl) != Expect(Corner.Last)
			|| Values.FindRef(DreamCity::CornerValues::Signals) != 0.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("corners at the T (%d)"), Corners), Corners >= 2);
	TestEqual(TEXT("each reads how its roads come in"), Wrong, 0);

	// The stop word before the lane's line: on the lane, before the line, facing up.
	int32 Stopping = INDEX_NONE;
	for (int32 Index = 0; Index < Layout.Traffic.Lanes.Num(); ++Index)
	{
		if (ClassOfLane(Layout, Index) == TEXT("Lane") && Layout.Traffic.Lanes[Index].ToNode == Tee)
		{
			Stopping = Index;
		}
	}
	if (TestTrue(TEXT("the lane coming to the T"), Stopping != INDEX_NONE))
	{
		const FDreamCityLane& Coming = Layout.Traffic.Lanes[Stopping];
		FDreamCitySurfaceMesh Words;
		DreamCity::Arrows::AddStopWords(Words, Layout, { Stopping }, TEXT("STOP"), DreamCity::Lettering::DefaultFont());
		bool bOnLane = Words.Indices.Num() > 0;
		const FVector2D End(Coming.Points.Last());
		for (int32 Index = 0; Index + 2 < Words.Indices.Num(); Index += 3)
		{
			const FVector A(Words.Positions[Words.Indices[Index]]);
			const FVector B(Words.Positions[Words.Indices[Index + 1]]);
			const FVector C(Words.Positions[Words.Indices[Index + 2]]);
			bOnLane &= FVector::CrossProduct(B - A, C - A).Z > 0.0 && FMath::Abs(A.X - Coming.Points.Last().X) < Coming.Width * 0.5
				&& FVector2D::Distance(FVector2D(A), End) > Coming.StopBack + DreamCity::Arrows::WordBeforeStop - 1.0;
		}
		TestTrue(TEXT("the stop word on the lane before its line, facing up"), bOnLane);
	}

	// Baked: the classes keep it, and a junction told otherwise is kept.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCityBakedRoadClass* Kept = Data->FindRoadClass(TEXT("Lane"));
	TestTrue(TEXT("the baked class stops"), Kept && Kept->Control == EDreamCityControl::Stop);
	const FDreamCityCompiledCity Told = Compile(*this, FString(Town).Replace(TEXT("class Avenue"), TEXT("junction Tee { At = (2m, -3m); Control = Signals; }\n        class Avenue")));
	const FDreamCityBuiltCity ToldBuilt = DreamCity::Project::BuildCity(Told);
	TestTrue(TEXT("the junction told Signals is found"), ToldBuilt.Layout.JunctionControls.FindRef(TeeOf(ToldBuilt.Layout)) == EDreamCityControl::Signals);
	TestTrue(TEXT("and has lights"), DreamCity::JunctionRulesOf(ToldBuilt.Layout, Told.Definition.Classes).Signalled.Contains(TeeOf(ToldBuilt.Layout)));
	const FDreamCityCompiledCity Far = Compile(*this, FString(Town).Replace(TEXT("class Avenue"), TEXT("junction Lost { At = (150m, 120m); Control = Stop; }\n        class Avenue")));
	TestTrue(TEXT("one with no junction near is said"), DreamCity::Project::BuildCity(Far).Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5503");
	}));

	// What the .dct cannot take.
	for (const FString& Wrong2 : {
		FString(Town).Replace(TEXT("Control = Stop;"), TEXT("Control = Maybe;")),
		FString(Town).Replace(TEXT("StopWord = \"STOP\";"), TEXT("StopWord = 5m;")),
		FString(Town).Replace(TEXT("class Avenue"), TEXT("junction Tee { Control = Stop; }\n        class Avenue")),
		FString(Town).Replace(TEXT("class Avenue"), TEXT("junction Tee { At = (0m, 0m); Control = Stop; Width = 2m; }\n        class Avenue")) })
	{
		TestTrue(TEXT("refused"), DreamCity::Dct::Compile(Wrong2).HasErrors());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionControlSimTest, "DreamCity.Traffic.JunctionControl.AtAStopSignTrafficStandsThenTakesItsTurn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionControlSimTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Tee = TeeOf(Layout);
	if (!TestTrue(TEXT("the T"), Tee != INDEX_NONE))
	{
		return false;
	}
	FDreamCityTrafficSettings Settings;
	Settings.Density = 15.0;
	Settings.MaxVehicles = 40;
	Settings.SpawnRadius = 20000.0;
	Settings.MinSpawnDistance = 3000.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	TestFalse(TEXT("no lights at the T"), Sim.GetSignalled().Contains(Tee));

	// The ways through the T that cross, as the test finds them: from different roads, crossing in plan or ending on one lane.
	TArray<int32> Through;
	for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
	{
		if (Graph.GetTrack(Track).Node == Tee && !Graph.PreviousOf(Track).IsEmpty())
		{
			Through.Add(Track);
		}
	}
	const auto Crossing = [&Graph](const int32 A, const int32 B)
	{
		if (Graph.GetTrack(Graph.PreviousOf(A)[0]).FromNode == Graph.GetTrack(Graph.PreviousOf(B)[0]).FromNode)
		{
			return false;
		}
		if (!Graph.NextOf(A).IsEmpty() && !Graph.NextOf(B).IsEmpty() && Graph.NextOf(A)[0] == Graph.NextOf(B)[0])
		{
			return true;
		}
		const TArray<FVector>& P = Graph.GetTrack(A).Points;
		const TArray<FVector>& Q = Graph.GetTrack(B).Points;
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			for (int32 J = 0; J + 1 < Q.Num(); ++J)
			{
				FVector Hit;
				if (FMath::SegmentIntersection2D(FVector(FVector2D(P[I]), 0.0), FVector(FVector2D(P[I + 1]), 0.0), FVector(FVector2D(Q[J]), 0.0), FVector(FVector2D(Q[J + 1]), 0.0), Hit))
				{
					return true;
				}
			}
		}
		return false;
	};

	// Watched from high over the T, looking up, so traffic comes and goes round it.
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	const double Step = 1.0 / 30.0;
	TMap<uint32, double> StoodAtLine;
	int32 FromTheLane = 0;
	int32 Unstopped = 0;
	int32 Clashes = 0;
	TMap<uint32, int32> WasOn;
	for (int32 Round = 0; Round < 30 * 240; ++Round)
	{
		Sim.Step(Step, { Viewer });
		TMap<int32, int32> OnWay;
		Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			const FDreamCityTrack& Track = Graph.GetTrack(Vehicle.Place.Track);
			const bool bLaneIn = Track.IsLane() && Track.Node == Tee && ClassOfLane(Layout, Vehicle.Place.Track) == TEXT("Lane");
			if (bLaneIn && Track.StopAt >= 0.0 && Track.StopAt - Vehicle.Place.Distance < 500.0)
			{
				double& Stood = StoodAtLine.FindOrAdd(Vehicle.Number, 0.0);
				Stood = FMath::Max(Stood, Vehicle.Standing);
			}
			// Off the lane onto a way through the T: it had stood at the line.
			const int32* Before = WasOn.Find(Vehicle.Number);
			if (Before && *Before != Vehicle.Place.Track && Through.Contains(Vehicle.Place.Track))
			{
				const FDreamCityTrack& Came = Graph.GetTrack(*Before);
				if (Came.IsLane() && Came.Node == Tee && ClassOfLane(Layout, *Before) == TEXT("Lane"))
				{
					++FromTheLane;
					Unstopped += StoodAtLine.FindRef(Vehicle.Number) < Settings.StopTime - Step ? 1 : 0;
				}
			}
			WasOn.Add(Vehicle.Number, Vehicle.Place.Track);
			if (Through.Contains(Vehicle.Place.Track))
			{
				OnWay.Add(Vehicle.Place.Track, Slot);
			}
		});
		// Never two vehicles on ways through the T that cross.
		for (const TPair<int32, int32>& A : OnWay)
		{
			for (const TPair<int32, int32>& B : OnWay)
			{
				Clashes += A.Key < B.Key && Crossing(A.Key, B.Key) ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("traffic came out of the lane onto the avenue (%d)"), FromTheLane), FromTheLane >= 3);
	TestEqual(TEXT("every one stood at the line first"), Unstopped, 0);
	TestEqual(TEXT("never two on ways that cross"), Clashes, 0);
	return true;
}
}

namespace DreamCityJunctionControlTests
{
	/** A corner profile standing a stop sign by each end whose road stops, its face marked. */
	const TCHAR* const Signs = TEXT(R"DCG(profile Signs(Kit = "@dreamcity/kits/Signs", Corner = true)
{
    Section -> split(X) "[Back][Verge]"
    Back(Size = 1m, Scalable) -> nil
    Verge(Size = 60cm) -> split(Y) "[Start][Middle][End]"
    Middle(Size = 1m, Scalable) -> nil
    Start(Size = 40cm) when corner.first_control == 2 && corner.first_in > 0 -> point("word", Offset = (0, -5.1cm, 2.25m), Facing = (0, -1, 0))
    Start -> nil
    End(Size = 40cm) when corner.last_control == 2 && corner.last_in > 0 -> point("word", Offset = (0, 5.1cm, 2.25m), Facing = (0, 1, 0))
    End -> nil
}
)DCG");

	const TCHAR* const SignsKit = TEXT(R"DCK(kit "@dreamcity/kits/Signs"
{
    Post { Mesh = "/Test/SM_Post"; Size = (10cm, 10cm, 100cm); }
}
)DCK");
}

namespace DreamCityJunctionControlTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStopSignWordTest, "DreamCity.Traffic.JunctionControl.AStopSignSaysTheCitysStopWord",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStopSignWordTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityJunctionControlTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Signs.dcg"), Signs);
	Files.Texts.Add(TEXT("Lib/kits/Signs.dck"), SignsKit);
	Files.Texts.Add(TEXT("Cities/Stops.dct"), FString(TEXT("import \"@dreamcity/grammars/Signs.dcg\";\n")) + FString(Town)
		.Replace(TEXT("StopWord = \"STOP\";"), TEXT("StopWord = \"\u505C\";"))
		.Replace(TEXT("Control = Stop; }"), TEXT("Control = Stop; Corners = Signs; }"))
		.Replace(TEXT("Priority = 3; Crossing = 3m; }"), TEXT("Priority = 3; Crossing = 3m; Corners = Signs; }")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Stops.dct"), DreamCityTests::SmallSources(Files));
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
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Faces = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			Faces += Point.Tags.Contains(DreamCity::PointTags::Word) ? 1 : 0;
		}
	}
	TestEqual(TEXT("a sign on the right of the lane coming to the T"), Faces, 1);

	// Baked: the city's word on each face, up where the faces are, none kept as a place.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Lettering = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Lettering; });
	if (!TestNotNull(TEXT("lettering"), Lettering))
	{
		return false;
	}
	const int32 Triangles = Lettering->Indices.Num() / 3;
	TestTrue(FString::Printf(TEXT("the same word on each face (%d triangles)"), Triangles), Triangles > 0 && Triangles % Faces == 0);
	bool bUp = true;
	for (const FVector3f& Position : Lettering->Positions)
	{
		// 2.25 m over the sidewalk, a kerb up.
		bUp &= Position.Z > 225.0f - DreamCity::Lettering::SignHeight && Position.Z < 225.0f + 30.0f + DreamCity::Lettering::SignHeight;
	}
	TestTrue(TEXT("up where the faces are"), bUp);
	TestFalse(TEXT("no place kept where a sign is"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Word); }));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryStopSignTest, "DreamCity.Traffic.JunctionControl.TheLibrarysStopSignsSayTheCitysStopWord",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryStopSignTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityJunctionControlTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
	{
		FString Text;
		TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
		Files.Texts.Add(FString(TEXT("Lib/")) + Library, Text);
	}
	Files.Texts.Add(TEXT("Cities/Stops.dct"), FString(TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n")) + FString(Town)
		.Replace(TEXT("StopWord = \"STOP\";"), TEXT("StopWord = \"\u505C\";"))
		.Replace(TEXT("Control = Stop; }"), TEXT("Control = Stop; Corner = 4m; Corners = CornerSignals; }"))
		.Replace(TEXT("Priority = 3; Crossing = 3m; }"), TEXT("Priority = 3; Crossing = 3m; Corner = 6m; Corners = CornerSignals; }")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Stops.dct"), DreamCityTests::SmallSources(Files));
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
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Faces = 0;
	FVector Face = FVector::ZeroVector;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (Point.Tags.Contains(DreamCity::PointTags::Word))
			{
				++Faces;
				Face = Point.Transform.GetLocation();
			}
		}
	}
	if (!TestEqual(TEXT("the library's corner stands a sign on the right of the lane coming to the T, its face marked"), Faces, 1))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Path) { return Path.Contains(TEXT("SM_Stop")); });
	const FDreamCitySurfaceMesh* Lettering = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Lettering; });
	// The sign as placed: its plate's middle and the way its face looks, from the piece's own axes -- the plate 2.25 m up,
	// its face at the front of the piece, a start's looking back along -Y and an end's along +Y.
	const FDreamCityInstanceGroup* Placings = Data->StreetPieces.FindByPredicate([](const FDreamCityInstanceGroup& Group)
	{
		return Group.Mesh.Contains(TEXT("SM_StopStart")) || Group.Mesh.Contains(TEXT("SM_StopEnd"));
	});
	if (!TestTrue(TEXT("the sign stands"), Placings && Placings->Transforms.Num() == 1) || !TestNotNull(TEXT("lettering"), Lettering))
	{
		return false;
	}
	const double FacingY = Placings->Mesh.Contains(TEXT("SM_StopStart")) ? -1.0 : 1.0;
	const FTransform& Placed = Placings->Transforms[0];
	const FVector Middle = Placed.TransformPosition(FVector(0.0, FacingY * 5.0, 225.0));
	const FVector Looks = Placed.TransformVectorNoScale(FVector(0.0, FacingY, 0.0)).GetSafeNormal();
	FVector Centre = FVector::ZeroVector;
	int32 Triangles = 0;
	int32 Facing = 0;
	for (int32 Index = 0; Index + 2 < Lettering->Indices.Num(); Index += 3)
	{
		const FVector A(Lettering->Positions[Lettering->Indices[Index]]);
		const FVector B(Lettering->Positions[Lettering->Indices[Index + 1]]);
		const FVector C(Lettering->Positions[Lettering->Indices[Index + 2]]);
		if (FVector::Dist(A, Middle) > 100.0)
		{
			continue;
		}
		++Triangles;
		Centre += (A + B + C) / 3.0;
		Facing += FVector::DotProduct(FVector::CrossProduct(B - A, C - A).GetSafeNormal(), Looks) > 0.9 ? 1 : 0;
	}
	Centre /= FMath::Max(Triangles, 1);
	TestTrue(FString::Printf(TEXT("the word on the plate's face (%d triangles about %s, the plate's middle %s, the point %s)"), Triangles, *Centre.ToString(), *Middle.ToString(), *Face.ToString()),
		Triangles > 0 && FVector::Dist2D(Centre, Middle) < 5.0 && FMath::Abs(Centre.Z - Middle.Z) < 10.0);
	TestEqual(TEXT("facing the way the plate does"), Facing, Triangles);
	return true;
}
}

namespace DreamCityJunctionControlTests
{
	/** Two roads crossing where no lights stand: the north-south a lane giving way; the east-west the same, or with bAvenue an
	 *  avenue on its way. */
	FString CrossTown(const bool bAvenue)
	{
		return FString::Printf(TEXT(R"DCT(city Cross(Seed = 23)
{
    Boundary = rect(Size = (400m, 400m));
    network {
        EastWest = line((-190m, 0m), (190m, 0m), Class = %s);
        NorthSouth = line((0m, -190m), (0m, 190m), Class = Lane);
        class Avenue { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 3; Crossing = 3m; }
        class Lane   { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Crossing = 3m; Control = Yield; }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); }
}
)DCT"), bAvenue ? TEXT("Avenue") : TEXT("Lane"));
	}

	/** Whether two ways through a junction from different roads cross in plan, or end on one lane. */
	bool WaysCross(const FDreamCityLaneGraph& Graph, const int32 A, const int32 B)
	{
		if (Graph.GetTrack(Graph.PreviousOf(A)[0]).FromNode == Graph.GetTrack(Graph.PreviousOf(B)[0]).FromNode)
		{
			return false;
		}
		if (!Graph.NextOf(A).IsEmpty() && !Graph.NextOf(B).IsEmpty() && Graph.NextOf(A)[0] == Graph.NextOf(B)[0])
		{
			return true;
		}
		const TArray<FVector>& P = Graph.GetTrack(A).Points;
		const TArray<FVector>& Q = Graph.GetTrack(B).Points;
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			for (int32 J = 0; J + 1 < Q.Num(); ++J)
			{
				FVector Hit;
				if (FMath::SegmentIntersection2D(FVector(FVector2D(P[I]), 0.0), FVector(FVector2D(P[I + 1]), 0.0), FVector(FVector2D(Q[J]), 0.0), FVector(FVector2D(Q[J + 1]), 0.0), Hit))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** One of those the test stands at the junction: the way it takes through it, how far short of its line it stands, and the
	 *  round it is put there -- held there until all are, so it has stood that much longer than those put after it. */
	struct FWaiting
	{
		int32 Way = INDEX_NONE;
		double Short = 0.0;
		int32 Round = 0;
	};

	/**
	 * Puts the vehicles at the cross's junction and holds them there until Release, nobody else about; then counts, over 30 s,
	 * how many of them came through onto their ways out, and how often two were on ways through it that cross at once.
	 */
	void GoThrough(FAutomationTestBase& Test, const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout, TConstArrayView<FWaiting> Waiting,
		const int32 Release, int32& OutThrough, int32& OutClashes)
	{
		OutThrough = 0;
		OutClashes = 0;
		FDreamCityTrafficSettings Settings;
		Settings.Density = 0.0;
		Settings.MaxVehicles = 0;
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 5000.0);
		Viewer.Forward = -FVector::UpVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
		const double Step = 1.0 / 30.0;
		TArray<FDreamCityAgentHandle> Handles;
		Handles.Init(FDreamCityAgentHandle(), Waiting.Num());
		TArray<FDreamCityObstacle> Holding;
		TSet<int32> Out;
		for (int32 Round = 0; Round < Release + 30 * 30; ++Round)
		{
			for (int32 Index = 0; Index < Waiting.Num(); ++Index)
			{
				if (Waiting[Index].Round != Round)
				{
					continue;
				}
				const int32 In = Graph.PreviousOf(Waiting[Index].Way)[0];
				const FDreamCityTrack& Lane = Graph.GetTrack(In);
				const double Front = (Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - Waiting[Index].Short;
				Handles[Index] = Sim.Add(In, Front, 0.0);
				Sim.SetWay(Handles[Index], { In, Waiting[Index].Way, Graph.NextOf(Waiting[Index].Way)[0] }, Front);
				FDreamCityObstacle& Held = Holding.AddDefaulted_GetRef();
				Held.Track = In;
				Held.Distance = Front + 30.0;
				Held.Length = 20.0;
			}
			Sim.SetObstacles(Round < Release ? Holding : TArray<FDreamCityObstacle>());
			Sim.Step(Step, { Viewer });
			TArray<int32> OnWays;
			for (int32 Index = 0; Index < Waiting.Num(); ++Index)
			{
				const FDreamCityVehicle* Vehicle = Handles[Index].IsValid() ? Sim.GetVehicles().Find(Handles[Index]) : nullptr;
				if (Vehicle && Vehicle->Place.Track == Waiting[Index].Way)
				{
					OnWays.Add(Waiting[Index].Way);
				}
				if (Vehicle && Vehicle->Place.Track == Graph.NextOf(Waiting[Index].Way)[0])
				{
					Out.Add(Index);
				}
			}
			for (const int32 A : OnWays)
			{
				for (const int32 B : OnWays)
				{
					OutClashes += A < B && WaysCross(Graph, A, B) ? 1 : 0;
				}
			}
		}
		OutThrough = Out.Num();
		Test.TestEqual(TEXT("each of them put there"), Handles.FilterByPredicate([](const FDreamCityAgentHandle& Handle) { return Handle.IsValid(); }).Num(), Waiting.Num());
	}

	/** The ways through the cross's junction, by the junction each comes from, with how they turn. */
	TArray<int32> WaysThrough(const FDreamCityLaneGraph& Graph, const int32 Junction)
	{
		TArray<int32> Ways;
		for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
		{
			if (Graph.GetTrack(Track).Node == Junction && !Graph.PreviousOf(Track).IsEmpty() && !Graph.NextOf(Track).IsEmpty())
			{
				Ways.Add(Track);
			}
		}
		return Ways;
	}
}

namespace DreamCityJunctionControlTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGiveWayCircleTest, "DreamCity.Traffic.JunctionControl.ThreeWithAsMuchWayAsEachOtherNeverWaitRoundForEachOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGiveWayCircleTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(false));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	const TArray<int32> Ways = WaysThrough(Graph, Cross);
	// Three ways from three roads, each crossing the other two -- every road giving way, none has more way than another.
	TArray<int32> Three;
	for (int32 A = 0; A < Ways.Num() && Three.IsEmpty(); ++A)
	{
		for (int32 B = A + 1; B < Ways.Num() && Three.IsEmpty(); ++B)
		{
			for (int32 C = B + 1; C < Ways.Num() && Three.IsEmpty(); ++C)
			{
				if (WaysCross(Graph, Ways[A], Ways[B]) && WaysCross(Graph, Ways[A], Ways[C]) && WaysCross(Graph, Ways[B], Ways[C]))
				{
					Three = { Ways[A], Ways[B], Ways[C] };
				}
			}
		}
	}
	if (!TestEqual(TEXT("three ways through that cross each other"), Three.Num(), 3))
	{
		return false;
	}
	// Each a little longer waiting and a little nearer its line than the next, by less than a quarter of a second each way:
	// the first at its line, put there last; the second 1.14 m short, put there a fifth of a second sooner; the third 2 m
	// short, three tenths of a second sooner. Whoever came to wait first goes first, however the others creep up meanwhile:
	// they go, one by one, never two on ways that cross.
	const FWaiting Waiting[] = { { Three[0], 0.0, 9 }, { Three[1], 114.0, 6 }, { Three[2], 200.0, 0 } };
	int32 Through = 0;
	int32 Clashes = 0;
	GoThrough(*this, City, Layout, Waiting, 30, Through, Clashes);
	TestEqual(TEXT("all three through within 30 s"), Through, 3);
	TestEqual(TEXT("never two on ways that cross"), Clashes, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGiveWayHeldTest, "DreamCity.Traffic.JunctionControl.OneFirstAtItsLineThatCannotGoDoesNotHoldTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGiveWayHeldTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(false));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	Settings.MaxVehicles = 0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// Two ways through from two roads that cross each other and go out onto different lanes, every road giving way.
	const TArray<int32> Ways = WaysThrough(Graph, Cross);
	int32 First = INDEX_NONE;
	int32 Second = INDEX_NONE;
	for (int32 A = 0; A < Ways.Num() && First == INDEX_NONE; ++A)
	{
		for (int32 B = 0; B < Ways.Num() && First == INDEX_NONE; ++B)
		{
			if (A != B && WaysCross(Graph, Ways[A], Ways[B]) && Graph.NextOf(Ways[A])[0] != Graph.NextOf(Ways[B])[0]
				&& Graph.GetTrack(Graph.PreviousOf(Ways[A])[0]).FromNode != Graph.GetTrack(Graph.PreviousOf(Ways[B])[0]).FromNode)
			{
				First = Ways[A];
				Second = Ways[B];
			}
		}
	}
	if (!TestTrue(TEXT("two ways through that cross"), First != INDEX_NONE))
	{
		return false;
	}
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = -FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	const double Step = 1.0 / 30.0;
	// The first's way out stands full -- one standing just onto it, held there -- and the first comes to its line first; the
	// second comes to its own two seconds after. The first can go nowhere: the second goes through once it has seen so.
	const int32 Out = Graph.NextOf(First)[0];
	Sim.Add(Out, 600.0, 0.0);
	FDreamCityObstacle Held;
	Held.Track = Out;
	Held.Distance = 650.0;
	Held.Length = 20.0;
	Sim.SetObstacles({ Held });
	const auto PutAt = [&Sim, &Graph](const int32 Way, const double Short)
	{
		const int32 In = Graph.PreviousOf(Way)[0];
		const FDreamCityTrack& Lane = Graph.GetTrack(In);
		const double Front = (Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - Short;
		const FDreamCityAgentHandle Handle = Sim.Add(In, Front, 0.0);
		Sim.SetWay(Handle, { In, Way, Graph.NextOf(Way)[0] }, Front);
		return Handle;
	};
	const FDreamCityAgentHandle Blocked = PutAt(First, 0.0);
	FDreamCityAgentHandle Then;
	double Through = -1.0;
	bool bFirstIn = false;
	for (int32 Round = 0; Round < 40 * 30 && Through < 0.0; ++Round)
	{
		if (Round == 60)
		{
			Then = PutAt(Second, 300.0);
		}
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Its = Then.IsValid() ? Sim.GetVehicles().Find(Then) : nullptr;
		if (Its && Its->Place.Track == Graph.NextOf(Second)[0])
		{
			Through = Sim.GetTime() - 2.0;
		}
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(Blocked);
		bFirstIn |= Ahead && Ahead->Place.Track != Graph.PreviousOf(First)[0];
	}
	AddInfo(FString::Printf(TEXT("the second through %.1f s after it came; the first went in %d"), Through, bFirstIn));
	TestTrue(TEXT("the one with nowhere to go stays at its line"), !bFirstIn);
	TestTrue(FString::Printf(TEXT("the second goes through, not waiting on it for ever: %.1f s"), Through), Through >= 0.0 && Through < 20.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityShortWayOutTest, "DreamCity.Traffic.JunctionControl.OneGoesOntoAnEmptyWayOutShorterThanItNeedsWithItsGap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityShortWayOutTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(false));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLaneGraph Plain(Layout.Traffic);
	int32 Way = INDEX_NONE;
	for (const int32 Each : WaysThrough(Plain, Cross))
	{
		Way = Way == INDEX_NONE && !Plain.GetTrack(Plain.NextOf(Each)[0]).bLeaves ? Each : Way;
	}
	if (!TestTrue(TEXT("a way through"), Way != INDEX_NONE))
	{
		return false;
	}
	// Its gap kept behind what is ahead as long as the whole way out: as a long van's body and gap on a short lane between two
	// junctions near each other. The way out empty, it goes on onto it, not waiting at its line for room it never has.
	const int32 Out = Plain.NextOf(Way)[0];
	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	Settings.MaxVehicles = 0;
	Settings.MinGap = Plain.GetTrack(Out).Length;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = -FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	const int32 In = Graph.PreviousOf(Way)[0];
	const FDreamCityTrack& Lane = Graph.GetTrack(In);
	const double Front = (Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - 300.0;
	const FDreamCityAgentHandle Handle = Sim.Add(In, Front, 0.0);
	Sim.SetWay(Handle, { In, Way, Out }, Front);
	double Onto = -1.0;
	for (int32 Round = 0; Round < 30 * 30 && Onto < 0.0; ++Round)
	{
		Sim.Step(1.0 / 30.0, { Viewer });
		const FDreamCityVehicle* Its = Sim.GetVehicles().Find(Handle);
		Onto = Its && Its->Place.Track == Out ? Sim.GetTime() : Onto;
	}
	AddInfo(FString::Printf(TEXT("way out %.0f cm, gap %.0f cm: onto it at %.1f s"), Graph.GetTrack(Out).Length, Settings.MinGap, Onto));
	TestTrue(FString::Printf(TEXT("onto the empty way out: %.1f s"), Onto), Onto >= 0.0 && Onto < 15.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGiveWayLetGoTest, "DreamCity.Traffic.JunctionControl.OneWithTheWayIsNotHeldByOneLetGoThatCannotGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGiveWayLetGoTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(true));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	Settings.MaxVehicles = 0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// A way off the lane giving way and a way off the avenue, on its way over it, that cross and go out onto different lanes.
	const TArray<int32> Ways = WaysThrough(Graph, Cross);
	const auto OnAvenue = [&Graph, &Layout](const int32 Way) { return ClassOfLane(Layout, Graph.PreviousOf(Way)[0]) == TEXT("Avenue"); };
	int32 Minor = INDEX_NONE;
	int32 Major = INDEX_NONE;
	for (const int32 A : Ways)
	{
		for (const int32 B : Ways)
		{
			if (Minor == INDEX_NONE && !OnAvenue(A) && OnAvenue(B) && WaysCross(Graph, A, B) && Graph.NextOf(A)[0] != Graph.NextOf(B)[0])
			{
				Minor = A;
				Major = B;
			}
		}
	}
	if (!TestTrue(TEXT("a way off the lane and one off the avenue that cross"), Minor != INDEX_NONE))
	{
		return false;
	}
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = -FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	const double Step = 1.0 / 30.0;
	// The one off the lane stands at its line with its way out full -- one standing just onto it, held there -- longer than it
	// waits to be let go; then one comes along the avenue and stops for it. Let go, it can go nowhere all the same: the one with
	// the way goes on, not waiting on it for ever.
	const int32 Out = Graph.NextOf(Minor)[0];
	Sim.Add(Out, 600.0, 0.0);
	FDreamCityObstacle Held;
	Held.Track = Out;
	Held.Distance = 650.0;
	Held.Length = 20.0;
	Sim.SetObstacles({ Held });
	const auto PutAt = [&Sim, &Graph](const int32 Way, const double Short)
	{
		const int32 In = Graph.PreviousOf(Way)[0];
		const FDreamCityTrack& Lane = Graph.GetTrack(In);
		const double Front = (Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length) - Short;
		const FDreamCityAgentHandle Handle = Sim.Add(In, Front, 0.0);
		Sim.SetWay(Handle, { In, Way, Graph.NextOf(Way)[0] }, Front);
		return Handle;
	};
	const FDreamCityAgentHandle Blocked = PutAt(Minor, 0.0);
	const double Came = Settings.YieldPatience + 3.0;
	FDreamCityAgentHandle Then;
	double Through = -1.0;
	bool bMinorIn = false;
	for (int32 Round = 0; Round < 60 * 30 && Through < 0.0; ++Round)
	{
		if (Round == FMath::RoundToInt32(Came / Step))
		{
			Then = PutAt(Major, 300.0);
		}
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Its = Then.IsValid() ? Sim.GetVehicles().Find(Then) : nullptr;
		if (Its && Its->Place.Track == Graph.NextOf(Major)[0])
		{
			Through = Sim.GetTime() - Came;
		}
		const FDreamCityVehicle* Ahead = Sim.GetVehicles().Find(Blocked);
		bMinorIn |= Ahead && Ahead->Place.Track != Graph.PreviousOf(Minor)[0];
	}
	AddInfo(FString::Printf(TEXT("the one with the way through %.1f s after it came; the one let go went in %d"), Through, bMinorIn));
	TestTrue(TEXT("the one with nowhere to go stays at its line"), !bMinorIn);
	TestTrue(FString::Printf(TEXT("the one with the way goes through, not waiting on it for ever: %.1f s"), Through), Through >= 0.0 && Through < 20.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGiveWayRoadTest, "DreamCity.Traffic.JunctionControl.ARoadOnItsWayHasItOverOneGivingWayHoweverItTurns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGiveWayRoadTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(true));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	const TArray<int32> Ways = WaysThrough(Graph, Cross);
	const auto OnAvenue = [&Graph, &Layout](const int32 Way) { return ClassOfLane(Layout, Graph.PreviousOf(Way)[0]) == TEXT("Avenue"); };
	const auto Turn = [&Graph](const int32 Way) { return Graph.GetTrack(Way).Turn; };
	// One off the avenue turning across the other side's way (left, traffic keeping right); one off the lane going straight
	// on; one off the lane's other end turning left too: each way crossing the other two.
	TArray<int32> Three;
	for (const int32 Turning : Ways)
	{
		for (const int32 Straight : Ways)
		{
			for (const int32 Across : Ways)
			{
				if (Three.IsEmpty() && OnAvenue(Turning) && Turn(Turning) == EDreamCityTurn::Left && !OnAvenue(Straight) && Turn(Straight) == EDreamCityTurn::Straight
					&& !OnAvenue(Across) && Turn(Across) == EDreamCityTurn::Left && WaysCross(Graph, Turning, Straight) && WaysCross(Graph, Turning, Across)
					&& WaysCross(Graph, Straight, Across))
				{
					Three = { Turning, Straight, Across };
				}
			}
		}
	}
	if (!TestEqual(TEXT("the three ways"), Three.Num(), 3))
	{
		return false;
	}
	// The one turning off the lane has stood longest, the one going straight on next, the one off the avenue least, each
	// half a second apart, all at their lines. The avenue has the way over the lane whichever way its traffic turns: the one
	// off it goes first, and then the two off the lane, the longer stood first.
	const FWaiting Waiting[] = { { Three[0], 0.0, 30 }, { Three[1], 0.0, 15 }, { Three[2], 0.0, 0 } };
	int32 Through = 0;
	int32 Clashes = 0;
	GoThrough(*this, City, Layout, Waiting, 45, Through, Clashes);
	TestEqual(TEXT("all three through within 30 s"), Through, 3);
	TestEqual(TEXT("never two on ways that cross"), Clashes, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGiveWayPriorityTest, "DreamCity.Traffic.JunctionControl.OneAheadOfAVehicleWithTheWayIsNotKeptWaitingOnOneStoppedForIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGiveWayPriorityTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, CrossTown(false));
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const int32 Cross = TeeOf(Layout);
	if (!TestTrue(TEXT("the cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	FDreamCityTrafficSettings Settings;
	Settings.Density = 0.0;
	Settings.MaxVehicles = 0;
	// Too wide for one to go by another in a lane, as an ambulance behind a van: the one with the way waits behind the one ahead.
	TArray<FDreamCityVehicleKind> Wide;
	Wide.AddDefaulted_GetRef().Width = 240.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, Wide, Settings, 9, TArray<bool>(), RulesOf(Layout, City.Definition));
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// Two ways straight through from two roads giving way, which cross: as much way as each other.
	const auto Straight = [&Graph](const int32 Way)
	{
		const TArray<FVector>& Points = Graph.GetTrack(Way).Points;
		const TArray<FVector>& In = Graph.GetTrack(Graph.PreviousOf(Way)[0]).Points;
		return Points.Num() >= 2 && In.Num() >= 2
			&& FVector::DotProduct((Points.Last() - Points[0]).GetSafeNormal2D(), (In.Last() - In[0]).GetSafeNormal2D()) > 0.95;
	};
	int32 Ours = INDEX_NONE;
	int32 Theirs = INDEX_NONE;
	const TArray<int32> Ways = WaysThrough(Graph, Cross);
	for (const int32 A : Ways)
	{
		for (const int32 B : Ways)
		{
			if (Ours == INDEX_NONE && A != B && Straight(A) && Straight(B) && WaysCross(Graph, A, B))
			{
				Ours = A;
				Theirs = B;
			}
		}
	}
	if (!TestTrue(TEXT("two ways straight through that cross"), Ours != INDEX_NONE))
	{
		return false;
	}
	const int32 OurLane = Graph.PreviousOf(Ours)[0];
	const int32 TheirLane = Graph.PreviousOf(Theirs)[0];
	const int32 OurOut = Graph.NextOf(Ours)[0];
	const auto LineOf = [&Graph](const int32 Lane) { return Graph.GetTrack(Lane).StopAt >= 0.0 ? Graph.GetTrack(Lane).StopAt : Graph.GetTrack(Lane).Length; };
	// Across, one at its line first; then, on ours, one at its line and behind it, 9 m short of it, one with the way: within
	// six seconds of the junction, so the way across is stopped for it. Both at the lines held there a second.
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = -FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	const double Step = 1.0 / 30.0;
	const int32 Release = 30;
	FDreamCityAgentHandle Across;
	FDreamCityAgentHandle Ahead;
	FDreamCityAgentHandle Ambulance;
	TArray<FDreamCityObstacle> Holding;
	double ThroughAt = -1.0;
	double AcrossInAt = -1.0;
	double AmbulanceInAt = -1.0;
	double AheadInAt = -1.0;
	int32 Clashes = 0;
	for (int32 Round = 0; Round < Release + 30 * 30 && ThroughAt < 0.0; ++Round)
	{
		const auto Put = [&](const int32 Lane, const int32 Way, const double Short)
		{
			const double Front = LineOf(Lane) - Short;
			const FDreamCityAgentHandle Handle = Sim.Add(Lane, Front, 0.0);
			Sim.SetWay(Handle, { Lane, Way, Graph.NextOf(Way)[0] }, Front);
			return Handle;
		};
		const auto Hold = [&](const int32 Lane)
		{
			FDreamCityObstacle& Held = Holding.AddDefaulted_GetRef();
			Held.Track = Lane;
			Held.Distance = LineOf(Lane) + 30.0;
			Held.Length = 20.0;
		};
		if (Round == 0)
		{
			Across = Put(TheirLane, Theirs, 0.0);
			Hold(TheirLane);
		}
		if (Round == 6)
		{
			Ahead = Put(OurLane, Ours, 0.0);
			Hold(OurLane);
			Ambulance = Put(OurLane, Ours, 900.0);
			FDreamCityVehicleOrders Siren;
			Siren.bPriority = true;
			Sim.SetOrders(Ambulance, Siren);
		}
		Sim.SetObstacles(Round < Release ? Holding : TArray<FDreamCityObstacle>());
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* A = Ambulance.IsValid() ? Sim.GetVehicles().Find(Ambulance) : nullptr;
		const FDreamCityVehicle* C = Across.IsValid() ? Sim.GetVehicles().Find(Across) : nullptr;
		const FDreamCityVehicle* L = Ahead.IsValid() ? Sim.GetVehicles().Find(Ahead) : nullptr;
		const double Now = Round * Step;
		if (L && L->Place.Track == Ours && AheadInAt < 0.0)
		{
			AheadInAt = Now;
		}
		if (A && A->Place.Track == Ours && AmbulanceInAt < 0.0)
		{
			AmbulanceInAt = Now;
		}
		if (C && C->Place.Track == Theirs && AcrossInAt < 0.0)
		{
			AcrossInAt = Now;
		}
		Clashes += A && C && A->Place.Track == Ours && C->Place.Track == Theirs ? 1 : 0;
		if (A && A->Place.Track == OurOut)
		{
			ThroughAt = Now;
		}
	}
	TestTrue(FString::Printf(TEXT("each of the three put there: %d %d %d"), Across.IsValid(), Ahead.IsValid(), Ambulance.IsValid()), Across.IsValid() && Ahead.IsValid() && Ambulance.IsValid());
	// The one ahead of it does not wait on the one across, which waits for the one with the way behind it: it goes, and the
	// one with the way after it -- long before it would have stood the ten seconds that the way lasts, standing.
	const double Released = Release * Step;
	AddInfo(FString::Printf(TEXT("let go at %.2f s; into the junction: the one ahead %.2f s, the one with the way %.2f s, the one across %.2f s; the one with the way out of it %.2f s"),
		Released, AheadInAt, AmbulanceInAt, AcrossInAt, ThroughAt));
	TestTrue(FString::Printf(TEXT("the one ahead of it into the junction within 3 s of being let go: at %.2f s, let go at %.2f s"), AheadInAt, Released),
		AheadInAt >= 0.0 && AheadInAt - Released < 3.0);
	TestTrue(FString::Printf(TEXT("the one with the way through the junction within 9 s of the two at their lines being let go: at %.2f s, let go at %.2f s"), ThroughAt, Released),
		ThroughAt >= 0.0 && ThroughAt - Released < 9.0);
	TestTrue(FString::Printf(TEXT("the one across waiting for it: into the junction at %.2f s, the one with the way at %.2f s"), AcrossInAt, AmbulanceInAt),
		AmbulanceInAt >= 0.0 && (AcrossInAt < 0.0 || AcrossInAt > AmbulanceInAt));
	TestEqual(TEXT("never the two on their ways across each other at once"), Clashes, 0);
	return true;
}
}

#endif
