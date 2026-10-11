// Copyright DreamMoon. All Rights Reserved.

// A street a fill lays that something stops a few metres past its junction -- here a landmark -- is no street: the
// junction's face would pave all of it and want more. The city leaves it out, keeps the rest of the street, and the
// road it met runs on without a junction there.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeadEndTests
{
	/** A square town a main road crosses 100 m south of its middle, and a square grid north and south of it. */
	const TCHAR* const Town = TEXT(R"DCT(city Stubs(Seed = 3)
{
    Boundary = rect(Size = (400m, 400m));

    network {
        Main = line((-250m, -100m), (250m, -100m), Class = Arterial);
        class Arterial { Width = 18m; Sidewalk = 4m; Corner = 9m; Crossing = 4m; }
        class Local    { Width = 8m;  Sidewalk = 2m; Corner = 4.5m; Crossing = 2.5m; }
    }

    district All {
        Fill = grid(Cell = (60m, 60m), Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m, MinArea = 60m2);
    }
%LANDMARK%
}
)DCT");

	bool Build(FAutomationTestBase& Test, const FString& Landmark, FDreamCityLayout& OutCity)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(FString(Town).Replace(TEXT("%LANDMARK%"), *Landmark));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
		if (!Test.TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
		{
			return false;
		}
		OutCity = DreamCity::BuildCity(Compiled.City);
		return Test.TestFalse(TEXT("it builds"), OutCity.HasErrors());
	}

	bool IsLaid(const FDreamCityNetwork& Network, const FDreamCitySubEdge& SubEdge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[SubEdge.ParentIndex];
		return Parent.Kind == EDreamCityRoadKind::Road && !Parent.Source.IsValid();
	}

	/** Laid sub-edges with a point within Reach of At. */
	int32 LaidNear(const FDreamCityLayout& City, const FVector2D& At, const double Reach)
	{
		int32 Count = 0;
		for (const FDreamCitySubEdge& SubEdge : City.Network.SubEdges)
		{
			if (!IsLaid(City.Network, SubEdge))
			{
				continue;
			}
			for (int32 Index = 1; Index < SubEdge.Points.Num(); ++Index)
			{
				const FVector Closest = FMath::ClosestPointOnSegment(FVector(At, 0.0), FVector(FVector2D(SubEdge.Points[Index - 1]), 0.0), FVector(FVector2D(SubEdge.Points[Index]), 0.0));
				if (FVector2D::Distance(FVector2D(Closest), At) <= Reach)
				{
					++Count;
					break;
				}
			}
		}
		return Count;
	}
}

using namespace DreamCityDeadEndTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySwallowedDeadEndTest, "DreamCity.City.ADeadEndItsJunctionWouldPaveOverIsNotLaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySwallowedDeadEndTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Open;
	if (!Build(*this, FString(), Open))
	{
		return false;
	}
	// A street of the grid leaving the main road northwards, the one nearest the middle.
	const FDreamCityId Main = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Main"))));
	double Street = TNumericLimits<double>::Max();
	for (const FDreamCityNode& Node : Open.Network.Nodes)
	{
		if (!Node.Parents.Contains(Main))
		{
			continue;
		}
		for (const FDreamCityNodeLink& Link : Node.Links)
		{
			const FDreamCitySubEdge& SubEdge = Open.Network.SubEdges[Link.SubEdge];
			if (IsLaid(Open.Network, SubEdge) && FMath::IsNearlyEqual(Link.Angle, UE_DOUBLE_HALF_PI, 0.01) && FMath::Abs(Node.Position.X) < FMath::Abs(Street))
			{
				Street = Node.Position.X;
			}
		}
	}
	if (!TestTrue(TEXT("a street of the grid leaves the main road northwards"), Street < TNumericLimits<double>::Max()))
	{
		return false;
	}

	// A hall across that street, its footprint 20 m north of the main road: kept 4 m clear, a local street's surface
	// stops 10 m short of it, which leaves 10 m of the street between the main road and the hall. Their junction needs
	// 16 m of it, face and crossing.
	FDreamCityLayout Cut;
	const FString Hall = FString::Printf(TEXT("    landmark Hall { Footprint = rect(Size = (20m, 5m), Center = (%.2fm, -77.5m)); Setback = 4m; }"), Street / 100.0);
	if (!Build(*this, Hall, Cut))
	{
		return false;
	}
	const FVector2D Between(Street, -9500.0);
	const FVector2D Beyond(Street, -5000.0);
	TestEqual(TEXT("before the hall, the street meets the main road there"), LaidNear(Open, Between, 50.0), 1);
	TestEqual(TEXT("with it, the stretch between the main road and the hall is not laid"), LaidNear(Cut, Between, 50.0), 0);
	TestEqual(TEXT("the street goes on north of the hall"), LaidNear(Cut, Beyond, 50.0), 1);

	// The main road runs on there as one road: no node of it is left where the stretch met it.
	bool bJunction = false;
	for (const FDreamCityNode& Node : Cut.Network.Nodes)
	{
		bJunction |= Node.Parents.Contains(Main) && FVector2D::Distance(FVector2D(Node.Position), FVector2D(Street, -10000.0)) < 100.0
			&& !Node.Links.ContainsByPredicate([&Cut](const FDreamCityNodeLink& Link) { return FMath::IsNearlyEqual(Link.Angle, -UE_DOUBLE_HALF_PI, 0.01) && IsLaid(Cut.Network, Cut.Network.SubEdges[Link.SubEdge]); });
	}
	TestFalse(TEXT("and no junction on the main road is left for it"), bJunction);

	// No dead end a fill laid is shorter than what its junction needs of it, and none of their overlaps is said.
	TestFalse(TEXT("no overlap said of a laid dead end"), Cut.Diagnostics.ContainsByPredicate([&Cut](const FDreamCityDiagnostic& Diagnostic)
	{
		const int32 SubEdge = Diagnostic.Code == TEXT("DCT5201") && !Diagnostic.Ids.IsEmpty() ? Cut.Network.FindSubEdge(Diagnostic.Ids[0]) : INDEX_NONE;
		if (SubEdge == INDEX_NONE || !IsLaid(Cut.Network, Cut.Network.SubEdges[SubEdge]))
		{
			return false;
		}
		const FDreamCitySubEdge& Edge = Cut.Network.SubEdges[SubEdge];
		return Cut.Network.Nodes[Edge.StartNode].Links.Num() == 1 || Cut.Network.Nodes[Edge.EndNode].Links.Num() == 1;
	}));
	DreamCityTests::DrawLayout(*this, TEXT("City_SwallowedDeadEnd"), Cut);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
