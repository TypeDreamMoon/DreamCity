// Copyright DreamMoon. All Rights Reserved.

// A junction a few metres short of where a road goes onto its bridge -- a street along the river crossing it -- is shaped
// whole, past the bank's edge, and the bridge starts where it is done: nothing lies on anything at the bridge's head,
// whatever the angle the road crosses the river at, and both pieces of the road there keep their lanes.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBridgeHeadTests
{
	/**
	 * A river 60 m wide with 10 m of bank, its shore 40 m off its middle; a ring crossing it at {Angle} degrees and an avenue
	 * nearly square, both bridging it; and along each bank a street 3 m beyond the shore, so the ring's and the avenue's
	 * junctions with them are a few metres short of where each goes onto its bridge.
	 */
	const TCHAR* const BridgeTown = TEXT(R"DCT(city BridgeTown(Seed = 1)
{
    Boundary = rect(Size = (1200m, 800m), Center = (0m, 0m));
    network {
        River = water(line((-650m, 0m), (0m, 12m), (650m, 0m)), Width = 60m, Bank = 10m, Bridges = { Ring, Arterial });
        Main  = line(({West}m, -450m), ({East}m, 450m), Class = Ring);
        Ave   = line((250m, -450m), (350m, 450m), Class = Arterial);
        North = line((-650m, 43m), (0m, 55m), (650m, 43m), Class = Local);
        South = line((-650m, -43m), (0m, -31m), (650m, -43m), Class = Local);
        class Ring     { Width = 20m; Sidewalk = 5m; Lanes = 4; Median = 3m; Priority = 4; Corner = 10m; Crossing = 4m; }
        class Arterial { Width = 18m; Sidewalk = 4m; Lanes = 4; Median = 2m; Priority = 3; Corner = 9m; Crossing = 4m; }
        class Local    { Width = 10m; Sidewalk = 3m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district All {
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 26m, MinArea = 60m2);
    }
}
)DCT");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBridgeHeadTest, "DreamCity.Streets.AJunctionByAShoreIsShapedWholeAndItsBridgeStartsWhereItIsDone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBridgeHeadTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBridgeHeadTests;
	for (const double Angle : { 90.0, 60.0, 45.0 })
	{
		const double Lean = 450.0 / FMath::Tan(FMath::DegreesToRadians(Angle));
		const FString Text = FString(BridgeTown).Replace(TEXT("{West}"), *FString::SanitizeFloat(-200.0 - Lean)).Replace(TEXT("{East}"), *FString::SanitizeFloat(-200.0 + Lean));
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		if (!TestFalse(FString::Printf(TEXT("%.0f degrees: it compiles"), Angle), Compiled.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(Compiled.City);
		TestFalse(FString::Printf(TEXT("%.0f degrees: it builds"), Angle), Layout.HasErrors());
		const FDreamCityNetwork& Network = Layout.Network;

		// Nothing lies on anything: the bridge's first edge, square across it, used to reach back over the bank onto the
		// junction's face and the street beside.
		int32 Lying = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				++Lying;
				AddInfo(FString::Printf(TEXT("%.0f degrees: %s"), Angle, *Diagnostic.Message));
			}
		}
		TestEqual(FString::Printf(TEXT("%.0f degrees: no road lies on another at the bridges' heads"), Angle), Lying, 0);

		// Each node the ring or the avenue passes the shore at: both its pieces have their lanes.
		int32 Heads = 0;
		int32 Laned = 0;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			TArray<int32> Roads;
			bool bShore = false;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const FDreamCityParentEdge& Parent = Network.ParentEdges[Network.SubEdges[Link.SubEdge].ParentIndex];
				bShore |= Parent.Kind == EDreamCityRoadKind::Water;
				if (Parent.Kind == EDreamCityRoadKind::Road)
				{
					Roads.Add(Link.SubEdge);
				}
			}
			if (!bShore || Roads.Num() != 2)
			{
				continue;
			}
			++Heads;
			Laned += !Layout.Streets.Roads[Roads[0]].Lanes.IsEmpty() && !Layout.Streets.Roads[Roads[1]].Lanes.IsEmpty() ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("%.0f degrees: the road on either side of each of the bridges' %d heads keeps its lanes (%d do)"), Angle, Heads, Laned), Heads == 4 && Laned == Heads);

		// The junctions of the streets along the river with the ring and the avenue: none cut short.
		int32 Junctions = 0;
		int32 Whole = 0;
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
		{
			bool bLocal = false;
			bool bBridging = false;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const FName Class = Network.ParentEdges[Network.SubEdges[Link.SubEdge].ParentIndex].Class;
				bLocal |= Class == FName(TEXT("Local"));
				bBridging |= Class == FName(TEXT("Ring")) || Class == FName(TEXT("Arterial"));
			}
			if (!bLocal || !bBridging)
			{
				continue;
			}
			++Junctions;
			Whole += !Layout.Streets.Junctions[Node].Cuts.ContainsByPredicate([](const FDreamCityJunctionCut& Cut) { return Cut.bClamped; }) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("%.0f degrees: the %d junctions by the bridges' heads shaped whole (%d are)"), Angle, Junctions, Whole), Junctions == 4 && Whole == Junctions);
	}
	return true;
}

#endif
