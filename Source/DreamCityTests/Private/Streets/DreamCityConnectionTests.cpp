// Copyright DreamMoon. All Rights Reserved.

// A building's ways out met to the street: a garage's door, point("drive"), by a driveway to the carriageway it faces, a
// door by a path to the street line; one that faces away meets nothing and is said. The bake lowers the sidewalk across
// each driveway and leaves the kerb out there, paves both ways on their lots, and what they open a profile reads, so the
// rail along the kerb makes way.

#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityConnectionTests
{
	using namespace DreamCityTests;

	/** A road along X, Y = 0, 10 m of carriageway and 3 m of sidewalk each side, a rail of posts along each kerb; lots both
	 *  sides, each building set back 5 m from its street, a door and a garage's door on its front and a garage's door on
	 *  its back, facing away from any street. */
	FFileTable Files()
	{
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Drives.dct"), TEXT(R"DCT(import "@dreamcity/grammars/Garage.dcg";

city Drives(Seed = 3)
{
    field Opening = amount();
    Boundary = rect(Size = (200m, 80m), Center = (0m, 0m));
    network {
        Main = line((-110m, 0m), (110m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; Profile = Rails; }
    }
    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 18m .. 22m, MaxDepth = 25m);
        Grammar = Garage;
    }
}
)DCT"));
		Files.Texts.Add(TEXT("Lib/grammars/Garage.dcg"), TEXT(R"DCG(grammar Garage(Kit = "@dreamcity/kits/Garage")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front  Back: Back }
    Front -> FrontDoor Garage
    FrontDoor -> point("door", Place = 0.25)
    Garage -> point("drive", Place = 0.75)
    Back -> point("drive", Place = 0.5)
}

profile Rails(Kit = "@dreamcity/kits/Garage")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(X) "[Path][Kerb]"
    Path(Size = 1m, Scalable) -> nil
    Kerb(Size = 40cm) -> split(Y) "[Post]*"
    Post(Size = 1m, Scalable) when field.Opening.max > 0.5 -> nil
    Post -> mesh(Kit.Post, Fit = Center, Place = 0.5)
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Garage.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Garage"
{
    Post { Size = (20cm, 20cm, 100cm); }
}
)DCK"));
		return Files;
	}

	/** How far a point lies from the line through A and B, in plan. */
	double Across(const FVector& A, const FVector& B, const FVector& Point)
	{
		const FVector2D Along = FVector2D(B - A).GetSafeNormal();
		return FMath::Abs(FVector2D::CrossProduct(Along, FVector2D(Point - A)));
	}
}

using namespace DreamCityTests;
using namespace DreamCityConnectionTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConnectionTest, "DreamCity.Streets.Connections.WaysOutMeetTheStreetsTheyFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConnectionTest::RunTest(const FString& Parameters)
{
	const FFileTable Table = Files();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Drives.dct"), SmallSources(Table));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TArray<FDreamCityConnection>& Connections = Built.Layout.Connections;
	int32 Lots = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		Lots += Lot.Grammar == TEXT("Garage") ? 1 : 0;
	}

	// The front's: a driveway to the carriageway's edge, 5 m off the road's middle, across the street line 8 m off it; a path
	// to the street line. The back's: none, and said.
	int32 Driveways = 0;
	int32 Paths = 0;
	int32 Unmet = 0;
	int32 Wrong = 0;
	for (const FDreamCityConnection& Connection : Connections)
	{
		if (!Connection.bConnected)
		{
			++Unmet;
			Wrong += Connection.Kind == EDreamCityConnectionKind::Vehicle && !Connection.Reason.IsEmpty() ? 0 : 1;
			continue;
		}
		const double ToY = FMath::Abs(Connection.To.Y);
		const double LineY = FMath::Abs(Connection.StreetLine.Y);
		if (Connection.Kind == EDreamCityConnectionKind::Vehicle)
		{
			++Driveways;
			Wrong += FMath::IsNearlyEqual(ToY, 500.0, 5.0) && FMath::IsNearlyEqual(LineY, 800.0, 5.0) && Connection.Width == DreamCity::Connections::VehicleWidth ? 0 : 1;
		}
		else
		{
			++Paths;
			Wrong += FMath::IsNearlyEqual(ToY, 800.0, 5.0) && FMath::IsNearlyEqual(LineY, 800.0, 5.0) ? 0 : 1;
		}
		// Straight across, the way the front faces.
		Wrong += FMath::Abs(Connection.To.X - Connection.From.X) < 5.0 && FMath::Abs(Connection.From.Y) > 1250.0 ? 0 : 1;
		Wrong += Connection.Road.IsValid() ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("a driveway (%d) and a path (%d) from each lot's front (%d lots)"), Driveways, Paths, Lots), Lots >= 4 && Driveways >= 4 && Paths >= Driveways);
	TestTrue(FString::Printf(TEXT("the backs' driveways meet nothing (%d)"), Unmet), Unmet >= 4);
	TestEqual(TEXT("each where it should meet, or why not"), Wrong, 0);
	const int32 Said = Built.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5801"); }).Num();
	TestEqual(TEXT("each driveway that meets nothing said"), Said, Unmet);

	// The rail along the kerb makes way where a driveway opens it, a little wider than the driveway.
	int32 Posts = 0;
	int32 InTheWay = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			++Posts;
			for (const FDreamCityConnection& Connection : Connections)
			{
				if (Connection.bConnected && Connection.Kind == EDreamCityConnectionKind::Vehicle && FMath::Sign(Connection.To.Y) == FMath::Sign(Piece.Transform.GetLocation().Y)
					&& Across(Connection.From, Connection.To, Piece.Transform.GetLocation()) < Connection.Width * 0.5 + 90.0)
				{
					++InTheWay;
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("posts along the kerbs (%d)"), Posts), Posts > 100);
	TestEqual(TEXT("none in a driveway's opening"), InTheWay, 0);

	// Baked: the connections kept; across each driveway the sidewalk lowered to the road and no kerb; each way paved.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("the connections kept"), Data->Connections.Num(), Connections.Num());
	int32 Lowered = 0;
	int32 Kerbed = 0;
	int32 Paved = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		// The sidewalk by the kerb across a driveway, near the road's height.
		for (const FVector3f& Corner : Surface.Positions)
		{
			for (const FDreamCityConnection& Connection : Connections)
			{
				Lowered += Surface.Kind == EDreamCitySurfaceKind::Sidewalk && Connection.bConnected && Connection.Kind == EDreamCityConnectionKind::Vehicle
					&& FMath::Sign(Connection.To.Y) == FMath::Sign(Corner.Y) && Across(Connection.From, Connection.To, FVector(Corner)) < Connection.Width * 0.5 + 5.0
					&& FMath::Abs(Corner.Y) < 505.0 && Corner.Z < 5.0 ? 1 : 0;
			}
		}
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
			for (const FDreamCityConnection& Connection : Connections)
			{
				if (!Connection.bConnected || FMath::Sign(Connection.To.Y) != FMath::Sign(Middle.Y))
				{
					continue;
				}
				const double Off = Across(Connection.From, Connection.To, Middle);
				const double Y = FMath::Abs(Middle.Y);
				if (Connection.Kind == EDreamCityConnectionKind::Vehicle && Off < Connection.Width * 0.5 - 20.0)
				{
					Kerbed += Surface.Kind == EDreamCitySurfaceKind::Kerb && Y < 540.0 ? 1 : 0;
				}
				// Between the building and the street line, paved.
				Paved += Surface.Kind == EDreamCitySurfaceKind::Sidewalk && Off < Connection.Width * 0.5 - 10.0 && Y > 820.0 && Y < 1250.0 ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the sidewalk lowered across the driveways (%d corners)"), Lowered), Lowered >= Driveways);
	TestEqual(TEXT("no kerb across them"), Kerbed, 0);
	TestTrue(FString::Printf(TEXT("the ways paved on their lots (%d triangles)"), Paved), Paved >= 2 * (Driveways + Paths));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConnectionCrossingTest, "DreamCity.Streets.Connections.ACrossingBetweenJunctionsOpensTheRail",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConnectionCrossingTest::RunTest(const FString& Parameters)
{
	// The garages' street crossed every 40 m or so between its ends: its rail along each kerb ends clear of each crossing.
	FFileTable Table = Files();
	Table.Texts[TEXT("Cities/Drives.dct")] = Table.Texts[TEXT("Cities/Drives.dct")].Replace(TEXT("Profile = Rails; }"), TEXT("Profile = Rails; Midblock = 40m; }"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Drives.dct"), SmallSources(Table));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TArray<FBox2D> Crossings;
	for (const FDreamCityRoadSurface& Road : Built.Layout.Streets.Roads)
	{
		for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
		{
			FBox2D Box(ForceInit);
			for (const FVector& Point : Mid.Left)
			{
				Box += FVector2D(Point);
			}
			for (const FVector& Point : Mid.Right)
			{
				Box += FVector2D(Point);
			}
			Crossings.Add(Box);
		}
	}
	TestTrue(FString::Printf(TEXT("crossings between its ends (%d)"), Crossings.Num()), Crossings.Num() >= 2);
	int32 Posts = 0;
	int32 InTheWay = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			const FVector At = Piece.Transform.GetLocation();
			++Posts;
			InTheWay += Crossings.ContainsByPredicate([&At](const FBox2D& Crossing) { return At.X > Crossing.Min.X && At.X < Crossing.Max.X && FMath::Abs(At.Y) > 500.0 && FMath::Abs(At.Y) < 800.0; }) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a rail along the kerbs (%d posts)"), Posts), Posts > 100);
	TestEqual(TEXT("none of it across a crossing"), InTheWay, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConnectionTactileTest, "DreamCity.Streets.Connections.TactilePavingLeavesADrivewayOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConnectionTactileTest::RunTest(const FString& Parameters)
{
	// The garages' street with tactile paving 1.6 m in from each kerb: none of it over a driveway, where the sidewalk drops.
	FFileTable Table = Files();
	Table.Texts[TEXT("Cities/Drives.dct")] = Table.Texts[TEXT("Cities/Drives.dct")].Replace(TEXT("Profile = Rails; }"), TEXT("Profile = Rails; Tactile = 1.6m; }"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Drives.dct"), SmallSources(Table));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Laid = 0;
	int32 OverDriveways = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Tactile && Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			++Laid;
			const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
			for (const FDreamCityConnection& Connection : Built.Layout.Connections)
			{
				OverDriveways += Connection.bConnected && Connection.Kind == EDreamCityConnectionKind::Vehicle && FMath::Sign(Connection.To.Y) == FMath::Sign(Middle.Y)
					&& Across(Connection.From, Connection.To, Middle) < Connection.Width * 0.5 - 10.0 && FMath::Abs(Middle.Y) > 500.0 && FMath::Abs(Middle.Y) < 800.0 ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("tactile paving laid (%d triangles)"), Laid), Laid > 100);
	TestEqual(TEXT("none over a driveway"), OverDriveways, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConnectionJunctionTest, "DreamCity.Streets.Connections.AWayOutCrossesNoJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConnectionJunctionTest::RunTest(const FString& Parameters)
{
	// A roundabout where an avenue crosses a street, its ring 20 m round the middle, 12 m wide, a 4 m sidewalk outside it:
	// a door just behind the street line by one of its junctions, between where a road comes in and where the ring is cut,
	// facing the island. The ring's kerb straight ahead past the junction's face is no kerb it may meet: a way out crosses no
	// junction, as it crosses no road.
	FFileTable Table = Files();
	Table.Texts.Add(TEXT("Cities/Drives.dct"), TEXT(R"DCT(city Drives(Seed = 3)
{
    Boundary = rect(Size = (200m, 200m), Center = (0m, 0m));
    network {
        Down = line((0m, -110m), (0m, 110m), Class = Avenue);
        Across = line((-110m, 0m), (110m, 0m), Class = Street);
        roundabout Circus { At = (0m, 0m); Radius = 20m; }
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Drives.dct"), SmallSources(Table));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TArray<FDreamCityConnectionAnchor> Anchors;
	for (const double Degrees : { 8.0, 98.0, 188.0, 278.0, -8.0, 82.0, 172.0, 262.0 })
	{
		const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)));
		FDreamCityConnectionAnchor& Door = Anchors.AddDefaulted_GetRef();
		Door.Source = FDreamCityId(EDreamCityIdKind::Lot, Anchors.Num());
		Door.Kind = EDreamCityConnectionKind::Foot;
		Door.Location = FVector(Out * 3100.0, 0.0);
		Door.Facing = FVector(-Out, 0.0);
	}
	TArray<FDreamCityDiagnostic> Said;
	const TArray<FDreamCityConnection> Connections = DreamCity::Connections::Connect(Layout, City.Definition.Classes, Anchors, Said);
	const auto Inside = [](const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& P = Polygon[Index];
			const FVector2D& Q = Polygon[Previous];
			bInside ^= (P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X;
		}
		return bInside;
	};
	TestEqual(TEXT("a way out for each door"), Connections.Num(), Anchors.Num());
	for (const FDreamCityConnection& Connection : Connections)
	{
		if (!Connection.bConnected)
		{
			continue;
		}
		bool bThrough = false;
		for (int32 Step = 1; Step < 50 && !bThrough; ++Step)
		{
			const FVector2D Point = FMath::Lerp(FVector2D(Connection.From), FVector2D(Connection.To), Step / 50.0);
			for (int32 Node = 0; Node < Layout.Streets.Junctions.Num() && !bThrough; ++Node)
			{
				const TArray<FVector2D>& Face = Layout.Streets.Junctions[Node].Polygon;
				bThrough = Face.Num() >= 3 && Inside(Face, Point);
			}
		}
		TestFalse(FString::Printf(TEXT("from %s to %s through no junction's face"), *Connection.From.ToString(), *Connection.To.ToString()), bThrough);
		TestTrue(FString::Printf(TEXT("from %s to %s, outside the ring"), *Connection.From.ToString(), *Connection.To.ToString()), FVector2D(Connection.To).Size() > 2500.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConnectionCornerTest, "DreamCity.Streets.Connections.ADoorBesideACornerMeetsTheCornersStreetLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConnectionCornerTest::RunTest(const FString& Parameters)
{
	// Two streets crossing, 8 m of carriageway and 3 m of sidewalk each side, their corners rounded 9 m: their street lines 7 m
	// from the middles, a road's own ending some 13 m out where its junction is cut, the corner's street line round each block
	// between. A door 2 m from a block's corner and a metre behind the street line, facing its street, has the corner's
	// sidewalk before it and its street's own too far round to face, and meets the street there, as the nearer of the
	// corner's two roads; one in the middle of the block meets its own.
	FFileTable Table = Files();
	Table.Texts.Add(TEXT("Cities/Drives.dct"), TEXT(R"DCT(city Drives(Seed = 3)
{
    Boundary = rect(Size = (200m, 200m), Center = (0m, 0m));
    network {
        Down   = line((0m, -110m), (0m, 110m), Class = Street);
        Across = line((-110m, 0m), (110m, 0m), Class = Street);
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Corner = 9m; Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Drives.dct"), SmallSources(Table));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const auto LotAt = [&Layout](const FVector2D& Point)
	{
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			bool bInside = false;
			for (int32 Index = 0, Previous = Lot.Polygon.Num() - 1; Index < Lot.Polygon.Num(); Previous = Index++)
			{
				const FVector2D& P = Lot.Polygon[Index];
				const FVector2D& Q = Lot.Polygon[Previous];
				bInside ^= (P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X;
			}
			if (bInside)
			{
				return Lot.Id;
			}
		}
		return FDreamCityId();
	};
	TArray<FDreamCityConnectionAnchor> Anchors;
	for (const FVector2D& At : { FVector2D(900.0, 800.0), FVector2D(3000.0, 800.0) })
	{
		FDreamCityConnectionAnchor& Door = Anchors.AddDefaulted_GetRef();
		Door.Source = FDreamCityId(EDreamCityIdKind::Lot, Anchors.Num());
		Door.Lot = LotAt(At);
		Door.Kind = EDreamCityConnectionKind::Foot;
		Door.Location = FVector(At, 0.0);
		Door.Facing = FVector(0.0, -1.0, 0.0);
	}
	TArray<FDreamCityDiagnostic> Said;
	const TArray<FDreamCityConnection> Connections = DreamCity::Connections::Connect(Layout, City.Definition.Classes, Anchors, Said);
	if (!TestEqual(TEXT("a way out for each door"), Connections.Num(), 2))
	{
		return false;
	}
	const auto FromLine = [](const FVector2D& Point, const TArray<FVector2D>& Line)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D Ab = Line[Index + 1] - Line[Index];
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - Line[Index], Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, Line[Index] + Ab * T));
		}
		return Best;
	};
	const auto Flat = [](const TArray<FVector>& Line)
	{
		TArray<FVector2D> Out;
		for (const FVector& Point : Line)
		{
			Out.Add(FVector2D(Point));
		}
		return Out;
	};
	// The road's own street line on the side the connection says.
	const auto StreetLineOf = [&Layout, &Flat](const FDreamCityConnection& Connection)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Connection.Road);
		if (!Layout.Streets.Roads.IsValidIndex(SubEdge))
		{
			return TArray<FVector2D>();
		}
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		const FDreamCityRoadStrip& Walk = Connection.bRight ? Road.RightSidewalk : Road.LeftSidewalk;
		return Flat(Connection.bRight ? Walk.Right : Walk.Left);
	};

	// No road's own street line comes before the door by the corner: the nearest is round the corner, well over a metre off.
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
	{
		for (const FDreamCityRoadStrip* Walk : { &Road.LeftSidewalk, &Road.RightSidewalk })
		{
			for (const TArray<FVector>* Line : { &Walk->Left, &Walk->Right })
			{
				Nearest = FMath::Min(Nearest, FromLine(FVector2D(Anchors[0].Location), Flat(*Line)));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("no street's own street line is before the door by the corner (the nearest %.0f cm off)"), Nearest), Nearest > 150.0);

	// By the corner: on the corner's street line, the nearer road's, on its side.
	const FDreamCityConnection& Corner = Connections[0];
	TestTrue(FString::Printf(TEXT("the door by the corner meets the street (%s)"), *Corner.Reason), Corner.bConnected);
	const TArray<FVector2D>* Round = nullptr;
	for (const FDreamCityJunction& Junction : Layout.Streets.Junctions)
	{
		for (const TArray<FVector2D>& Line : Junction.StreetLines)
		{
			Round = Line.Num() >= 2 && FromLine(FVector2D(Corner.StreetLine), Line) < 1.0 ? &Line : Round;
		}
	}
	if (TestNotNull(TEXT("on the street line round the corner"), Round))
	{
		TestTrue(TEXT("straight ahead of it, a metre off"), FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Corner.From), FVector2D(Corner.StreetLine)), 100.0, 1.0));
		const FVector2D Near = FVector2D::Distance(FVector2D(Corner.StreetLine), (*Round)[0]) <= FVector2D::Distance(FVector2D(Corner.StreetLine), Round->Last()) ? (*Round)[0] : Round->Last();
		const TArray<FVector2D> Own = StreetLineOf(Corner);
		TestTrue(TEXT("as the nearer of its two roads', on its side: that road's street line ends where the corner's does"),
			Own.Num() >= 2 && FMath::Min(FVector2D::Distance(Own[0], Near), FVector2D::Distance(Own.Last(), Near)) < 1.0);
	}
	const FVector2D Kerb(DreamCity::Connections::Kerb(Layout, Corner));
	bool bOnCornerKerb = false;
	for (const FDreamCityJunction& Junction : Layout.Streets.Junctions)
	{
		for (const TArray<FVector2D>& Line : Junction.Kerbs)
		{
			bOnCornerKerb |= Line.Num() >= 2 && FromLine(Kerb, Line) < 1.0;
		}
	}
	TestTrue(TEXT("and comes to the kerb round the corner"), bOnCornerKerb);

	// In the middle of the block: its own street's street line, as before.
	const FDreamCityConnection& Middle = Connections[1];
	TestTrue(TEXT("the door in the middle of the block meets its street"), Middle.bConnected);
	TestTrue(TEXT("on its own street line"), FromLine(FVector2D(Middle.StreetLine), StreetLineOf(Middle)) < 1.0);
	TestTrue(TEXT("a metre off"), FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Middle.From), FVector2D(Middle.StreetLine)), 100.0, 1.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
