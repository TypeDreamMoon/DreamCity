// Copyright DreamMoon. All Rights Reserved.

// A shop's room (City.md, Rooms): the bake cutting a shop's front room from the floor its grammar marks -- or from its building's
// footprint, guessed and said -- as deep as what it sells has it, its walls set in, its doors and its staff door; a room its lot's
// alone, kept with the city; and a count of any baked city's shops.

#include "Algo/Count.h"
#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "DreamCityRooms.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteriorTests
{
	/** A building of 9 m whose bottom is a shop's room 4 m high, its walls 25 cm in, and a door in the middle of each front. */
	const TCHAR* const ShopGrammar = TEXT(R"DCG(grammar Shop(Kit = "@test/kits/Rooms")
{
    Lot  -> extrude(9m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S  Top: S  Bottom: Room }
    Room -> interior("shop", Height = 4m, Wall = 25cm)
    F    -> point("door")
    S    -> nil
}
)DCG");

	FDreamCityKit RoomsKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Rooms");
		Kit.AddSlot(TEXT("Wall"), FVector(100, 100, 10));
		return Kit;
	}

	/** A lot of shops, its footprint counter-clockwise from the start of its front, at y = 0 and looking down -y. */
	FDreamCityLot ShopLot(const TCHAR* Name, const TArray<FVector2D>& Polygon, const TArray<EDreamCityEdgeCategory>& Categories)
	{
		FDreamCityLot Lot = DreamCityTests::Grammar::MakeLot(Name, Polygon, Categories, 900.0);
		Lot.Values.Add(DreamCity::LotValues::Shops, 1.0);
		return Lot;
	}

	FDreamCityLot Rect(const TCHAR* Name, const double Width, const double Depth)
	{
		using E = EDreamCityEdgeCategory;
		return ShopLot(Name, { { 0, 0 }, { Width, 0 }, { Width, Depth }, { 0, Depth } }, { E::Front, E::Side, E::Back, E::Side });
	}

	/** Its doors as ways out into shops: their points' feet, looking out of the building. */
	TArray<FDreamCityConnection> DoorsOf(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building)
	{
		TArray<FDreamCityConnection> Connections;
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::PointTags::Door))
			{
				FDreamCityConnection& Door = Connections.AddDefaulted_GetRef();
				Door.Kind = EDreamCityConnectionKind::Foot;
				Door.Door = EDreamCityDoorKind::Shop;
				Door.Lot = Lot.Id;
				Door.Source = Point.Instance;
				Door.From = Point.Transform.GetLocation();
				Door.Facing = FVector(FVector2D(Point.Transform.GetUnitAxis(EAxis::X)).GetSafeNormal(), 0.0);
			}
		}
		return Connections;
	}

	TArray<int32> AllOf(const TArray<FDreamCityConnection>& Connections)
	{
		TArray<int32> Indices;
		for (int32 Index = 0; Index < Connections.Num(); ++Index)
		{
			Indices.Add(Index);
		}
		return Indices;
	}

	double FromOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(Polygon[Index], 0.0), FVector(Polygon[(Index + 1) % Polygon.Num()], 0.0));
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, FVector(Point, 0.0)));
		}
		return Nearest;
	}

	/** The deepest a room reaches behind the front at y = 0. */
	double DeepestOf(const FDreamCityRoom& Room)
	{
		double Deepest = 0.0;
		for (const FVector2D& Point : Room.Outline())
		{
			Deepest = FMath::Max(Deepest, Point.Y);
		}
		return Deepest;
	}
}

namespace DreamCityInteriorTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorFloorTest, "DreamCity.Interior.Rooms.AMarkedRoomIsItsFloorInsideItsWalls",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorFloorTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = RoomsKit();
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, ShopGrammar, TEXT("Shop"), Grammar, &Kit))
	{
		return false;
	}
	using E = EDreamCityEdgeCategory;
	const FDreamCityLot Lots[] = {
		Rect(TEXT("Rectangle"), 1200.0, 2000.0),
		ShopLot(TEXT("L"), { { 0, 0 }, { 1600, 0 }, { 1600, 800 }, { 800, 800 }, { 800, 2000 }, { 0, 2000 } }, { E::Front, E::Side, E::Side, E::Side, E::Back, E::Side }),
		ShopLot(TEXT("Trapezoid"), { { 0, 0 }, { 1400, 0 }, { 1100, 1800 }, { 200, 1800 } }, { E::Front, E::Side, E::Back, E::Side }),
		ShopLot(TEXT("Notched"), { { 0, 0 }, { 1500, 0 }, { 1500, 1800 }, { 1000, 1800 }, { 1000, 1200 }, { 500, 1200 }, { 500, 1800 }, { 0, 1800 } },
			{ E::Front, E::Side, E::Back, E::Side, E::Back, E::Side, E::Back, E::Side }),
	};
	for (const FDreamCityLot& Lot : Lots)
	{
		const FString Name = Lot.Id.ToString();
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
		TestFalse(*(Name + TEXT(": expands")), Out.HasErrors());
		if (!TestEqual(*(Name + TEXT(": one room")), Out.Rooms.Num(), 1))
		{
			continue;
		}
		// interior() keeps its scope's polygon -- the mass's bottom, the footprint -- seen from above, at its foot.
		const FDreamCityGrammarRoom& Marked = Out.Rooms[0];
		TestTrue(*(Name + TEXT(": a shop's")), Marked.Kind == DreamCity::Rooms::ShopKind);
		TestEqual(*(Name + TEXT(": the footprint's area")), DreamCity::Polygon::SignedArea(Marked.Polygon), DreamCity::Polygon::SignedArea(Lot.Polygon), 1.0);
		TestEqual(*(Name + TEXT(": at the lot's foot")), Marked.Base, Lot.BaseZ, 0.01);
		TestTrue(*(Name + TEXT(": as high and as thick as it says")), FMath::IsNearlyEqual(Marked.Height, 400.0) && FMath::IsNearlyEqual(Marked.Wall, 25.0));

		// Cut: inside the footprint, every corner a wall's thickness in from it, and nothing of it but the room.
		const TArray<FDreamCityConnection> Connections = DoorsOf(Lot, Out);
		FDreamCityRoom Room;
		if (!TestTrue(*(Name + TEXT(": has a room")), DreamCity::Rooms::Cut(Lot, Out, nullptr, Connections, AllOf(Connections), TEXT("Cafe"), Room)))
		{
			continue;
		}
		int32 Outside = 0;
		for (const FVector2D& Point : Room.Outline())
		{
			Outside += !DreamCity::Polygon::Contains(Lot.Polygon, Point) || FromOutline(Lot.Polygon, Point) < DreamCity::Rooms::FrontInset - 0.01 ? 1 : 0;
		}
		TestEqual(*(Name + TEXT(": every corner inside the footprint")), Outside, 0);
		// Its front walls -- its doors' -- just behind the facade; the rest a wall's thickness in.
		int32 Fronts = 0;
		int32 Wrong = 0;
		for (int32 Edge = 0; Edge < Room.Polygon.Num() && Room.Walls.Num() == Room.Polygon.Num(); ++Edge)
		{
			const double In = FromOutline(Lot.Polygon, (FVector2D(Room.Polygon[Edge]) + FVector2D(Room.Polygon[(Edge + 1) % Room.Polygon.Num()])) * 0.5);
			const bool bFront = Room.Walls[Edge] == EDreamCityRoomWall::Front;
			Fronts += bFront ? 1 : 0;
			Wrong += bFront ? !FMath::IsNearlyEqual(In, DreamCity::Rooms::FrontInset, 0.01) : In < 25.0 - 0.01;
		}
		TestTrue(*(Name + TEXT(": a wall each, its front just behind the facade, the rest a wall in")), Room.Walls.Num() == Room.Polygon.Num() && Fronts >= 1 && Wrong == 0);
		TestTrue(*(Name + TEXT(": counter-clockwise, and less than the footprint")), DreamCity::Polygon::SignedArea(Room.Outline()) > 0.0
			&& DreamCity::Polygon::SignedArea(Room.Outline()) < DreamCity::Polygon::SignedArea(Lot.Polygon));
		TestFalse(*(Name + TEXT(": marked, not guessed")), Room.bFallback);
		TestTrue(*(Name + TEXT(": its shop the lot's first")), Room.Shop.Lot == Lot.Id && Room.Shop.Index == 0 && Room.Id == DreamCity::Rooms::RoomId(Lot.Id, 0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorDepthTest, "DreamCity.Interior.Rooms.AShopsRoomIsCutAsDeepAsWhatItSells",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorDepthTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = RoomsKit();
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, ShopGrammar, TEXT("Shop"), Grammar, &Kit))
	{
		return false;
	}

	// A deep lot: cut as deep as a convenience store's range has it, its back wall a wall in from that, its staff door in it.
	const FDreamCityLot Deep = Rect(TEXT("Deep"), 1200.0, 3000.0);
	const FDreamCityGrammarOutput DeepOut = DreamCityTests::Grammar::ExpandForTest(Deep, Grammar, Kit);
	TArray<FDreamCityConnection> Connections = DoorsOf(Deep, DeepOut);
	FDreamCityRoom Room;
	if (TestTrue(TEXT("a deep lot has a room"), DreamCity::Rooms::Cut(Deep, DeepOut, nullptr, Connections, AllOf(Connections), TEXT("Convenience"), Room)))
	{
		const double Depth = DreamCity::Rooms::DepthOf(Room.Id, TEXT("Convenience"));
		TestTrue(*FString::Printf(TEXT("a convenience store 10 to 15 m deep (%.0f cm)"), Depth), Depth >= 1000.0 && Depth <= 1500.0);
		TestEqual(TEXT("cut there, its back wall a wall in"), DeepestOf(Room), Depth - 25.0, 0.5);
		TestEqual(TEXT("its staff door in its back wall"), double(Room.StaffDoor.Y), Depth - 25.0, 0.5);
		TestEqual(TEXT("60 cm in from the corner its wall's face runs to, the door's middle 50 cm more"), double(Room.StaffDoor.X), 1175.0 - 110.0, 0.5);
		TestTrue(TEXT("opening out of the room to the back"), Room.StaffFacing.Equals(FVector2f(0.0f, 1.0f), 1e-6f));
		TestEqual(TEXT("its door the front's"), Room.Doors.Num(), 1);
		const FDreamCityRoomHole* Door = Room.Holes.FindByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Door; });
		const FDreamCityRoomHole* Staff = Room.Holes.FindByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Staff; });
		TestTrue(TEXT("a hole for its door in its front, a metre wide where its way says no wider, 2.4 m high, round its foot"),
			Door && Room.Walls[Door->Wall] == EDreamCityRoomWall::Front && FMath::IsNearlyEqual(double(Door->Along().Y) - double(Door->Along().X), 100.0, DreamCity::Rooms::HoleStep)
			&& FMath::IsNearlyEqual(double(Door->Rise().Y), DreamCity::Rooms::DoorHoleHeight, 0.01) && FMath::IsNearlyEqual(double(Door->Along().X) + 50.0, 600.0 - 25.0, 0.5));
		TestTrue(TEXT("and one for its staff door in its back"), Staff && Room.Walls[Staff->Wall] == EDreamCityRoomWall::Back
			&& FMath::IsNearlyEqual(double(Staff->Along().Y) - double(Staff->Along().X), DreamCity::Rooms::StaffDoorWidth, DreamCity::Rooms::HoleStep) && FMath::IsNearlyEqual(double(Staff->Rise().Y), DreamCity::Rooms::StaffDoorHeight, 0.01));
		TestTrue(TEXT("as high as its grammar says, at its foot"), FMath::IsNearlyEqual(double(Room.Height), 400.0) && FMath::IsNearlyEqual(double(Room.Base), Deep.BaseZ, 0.01));
	}
	TestTrue(TEXT("a bookshop shallower than a grocer"), DreamCity::Rooms::DepthRange(TEXT("Books")).Y < DreamCity::Rooms::DepthRange(TEXT("Grocer")).Y
		&& DreamCity::Rooms::DepthRange(TEXT("Laundrette")) == DreamCity::Rooms::DepthRange(TEXT("Cafe")));

	// A shallow lot: to its back, the staff door in the back wall.
	const FDreamCityLot Shallow = Rect(TEXT("Shallow"), 1200.0, 600.0);
	const FDreamCityGrammarOutput ShallowOut = DreamCityTests::Grammar::ExpandForTest(Shallow, Grammar, Kit);
	const TArray<FDreamCityConnection> ShallowDoors = DoorsOf(Shallow, ShallowOut);
	if (TestTrue(TEXT("a shallow lot has a room"), DreamCity::Rooms::Cut(Shallow, ShallowOut, nullptr, ShallowDoors, AllOf(ShallowDoors), TEXT("Convenience"), Room)))
	{
		TestEqual(TEXT("to its back"), DeepestOf(Room), 600.0 - 25.0, 0.5);
		TestTrue(TEXT("its staff door in its back wall, opening to the back"), FMath::IsNearlyEqual(double(Room.StaffDoor.Y), 575.0, 0.5) && Room.StaffFacing.Equals(FVector2f(0.0f, 1.0f), 1e-6f));
	}

	// A corner shop: its main door in front; a door on its side within the room is one of its doors, one past its back wall not.
	FDreamCityConnection& Near = Connections.AddDefaulted_GetRef();
	Near = Connections[0];
	Near.From = FVector(1200.0, 300.0, 0.0);
	Near.Facing = FVector(1.0, 0.0, 0.0);
	FDreamCityConnection& Far = Connections.AddDefaulted_GetRef();
	Far = Connections[0];
	Far.From = FVector(1200.0, 2500.0, 0.0);
	Far.Facing = FVector(1.0, 0.0, 0.0);
	if (TestTrue(TEXT("a corner shop has a room"), DreamCity::Rooms::Cut(Deep, DeepOut, nullptr, Connections, AllOf(Connections), TEXT("Convenience"), Room)))
	{
		TestTrue(TEXT("its main door and the one on its side within it"), Room.Doors == TArray<int32>({ 0, 1 }));
	}

	// A grammar that marks no room: its footprint, as high as a shop's front, said to be guessed.
	FDreamCityGrammarOutput Unmarked = DeepOut;
	Unmarked.Rooms.Empty();
	if (TestTrue(TEXT("an unmarked building has a room"), DreamCity::Rooms::Cut(Deep, Unmarked, nullptr, Connections, AllOf(Connections), TEXT("Convenience"), Room)))
	{
		TestTrue(TEXT("guessed, as high as a shop's front"), Room.bFallback && FMath::IsNearlyEqual(double(Room.Height), DreamCity::GrammarIR::RoomHeight));
	}

	// No door into a shop, no room.
	TArray<FDreamCityConnection> Homes = DoorsOf(Deep, DeepOut);
	Homes[0].Door = EDreamCityDoorKind::Home;
	TestFalse(TEXT("a lot whose doors open into homes has none"), DreamCity::Rooms::Cut(Deep, DeepOut, nullptr, Homes, AllOf(Homes), TEXT("Cafe"), Room));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorHolesTest, "DreamCity.Interior.Rooms.ARoomLeavesItsShopsGlassAndDoorsOpen",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorHolesTest::RunTest(const FString& Parameters)
{
	// A front of shop windows, each 3 m wide, its glass from 25 cm in either side and 70 cm to 2.8 m up, its door in the middle.
	FDreamCityKit Kit = RoomsKit();
	FDreamCityKitSlot& Pane = Kit.AddSlot(TEXT("Pane"), FVector(300, 300, 10));
	Pane.Tags = { TEXT("window") };
	Pane.bGlass = true;
	Pane.GlassMin = FVector(25, 70, 4);
	Pane.GlassMax = FVector(275, 280, 6);
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, FString(ShopGrammar).Replace(TEXT("F    -> point(\"door\")"),
		TEXT("F    -> split(Y) \"[Ground][Upper]\"\n    Ground(Size = 3m) -> Row Way\n    Upper(Size = 6m, Scalable) -> nil\n")
		TEXT("    Row  -> split(X, Fit = Pitch) \"[Pane]+\"\n    Pane(Size = 3m) -> mesh(Kit.Pane)\n    Way  -> point(\"door\")")), TEXT("Shop"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = Rect(TEXT("Fronted"), 1200.0, 2000.0);
	const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
	const TArray<FDreamCityConnection> Connections = DoorsOf(Lot, Out);
	FDreamCityRoom Room;
	if (!TestTrue(TEXT("has a room"), DreamCity::Rooms::Cut(Lot, Out, &Kit, Connections, AllOf(Connections), TEXT("Cafe"), Room)))
	{
		return false;
	}
	// Its front just behind the facade; a hole for each pane's glass, where the glass is along it from the front wall's corner
	// -- which stands a wall in from the lot's side -- and as high; one for its door.
	const TArray<FDreamCityRoomHole> Windows = Room.Holes.FilterByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Window; });
	if (TestEqual(TEXT("a hole for each pane"), Windows.Num(), 4))
	{
		int32 Wrong = 0;
		for (const FDreamCityRoomHole& Hole : Windows)
		{
			const double From = double(Hole.Along().X) + 25.0;
			const int32 Bay = FMath::RoundToInt32((From - 25.0) / 300.0);
			Wrong += Room.Walls[Hole.Wall] != EDreamCityRoomWall::Front || !FMath::IsNearlyEqual(From, 300.0 * Bay + 25.0, 0.5) || !FMath::IsNearlyEqual(double(Hole.Along().Y) - double(Hole.Along().X), 250.0, 0.5)
				|| !FMath::IsNearlyEqual(double(Hole.Rise().X), 70.0, 0.5) || !FMath::IsNearlyEqual(double(Hole.Rise().Y), 280.0, 0.5) ? 1 : 0;
		}
		TestEqual(TEXT("each where its glass is, as wide and as high"), Wrong, 0);
	}
	TestEqual(TEXT("and one for its door"), Room.Holes.FilterByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Door; }).Num(), 1);

	// A kit that measured no glass in its pane: the whole pane is its hole.
	Kit.Slots[Kit.FindSlot(TEXT("Pane"))].bGlass = false;
	if (TestTrue(TEXT("has a room, its panes measured no glass"), DreamCity::Rooms::Cut(Lot, Out, &Kit, Connections, AllOf(Connections), TEXT("Cafe"), Room)))
	{
		const FDreamCityRoomHole* Whole = Room.Holes.FindByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Window; });
		TestTrue(TEXT("its whole pane a hole, from its foot to its top"), Whole && FMath::IsNearlyEqual(double(Whole->Rise().X), 0.0, 0.5) && FMath::IsNearlyEqual(double(Whole->Rise().Y), 300.0, 0.5));
	}
	return true;
}
}

namespace DreamCityInteriorTests
{
	/** The small town, its lots shops selling Cafe, its buildings with a door in their front and, where Marked, their bottom
	 *  their shop's room. */
	DreamCityTests::FFileTable ShopTown(const bool bMarked)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = FString::Printf(TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof%s }
    Front -> Wall Way
    Way   -> point("door")
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
%s}
)DCG"), bMarked ? TEXT("  Bottom: Room") : TEXT(""), bMarked ? TEXT("    Room when lot.shops > 0 -> interior(\"shop\", Height = 4m)\n    Room -> nil\n") : TEXT(""));
		return Files;
	}
}

namespace DreamCityInteriorTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorGuessedTest, "DreamCity.Interior.Rooms.AShopWhoseGrammarMarksNoRoomIsGuessedAndSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorGuessedTest::RunTest(const FString& Parameters)
{
	// A city whose shops' grammars mark no room: each guessed, said once.
	const DreamCityTests::FFileTable Files = ShopTown(false);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TArray<FDreamCityDiagnostic> Said = Built.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::RoomsGuessed; });
		TestTrue(TEXT("its shops have rooms, guessed"), !Built.Rooms.IsEmpty() && !Built.Rooms.ContainsByPredicate([](const FDreamCityRoom& Room) { return !Room.bFallback; }));
		TestTrue(TEXT("said once, for each of them"), Said.Num() == 1 && Said[0].Severity == EDreamCityDiagnosticSeverity::Info && Said[0].Ids.Num() == Built.Rooms.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorKeptTest, "DreamCity.Interior.Rooms.ARoomIsItsLotsAndTheBakeKeepsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorKeptTest::RunTest(const FString& Parameters)
{
	// A room's identity is its lot's and its shop's alone.
	const FDreamCityId A(EDreamCityIdKind::Lot, 0xA);
	const FDreamCityId B(EDreamCityIdKind::Lot, 0xB);
	TestTrue(TEXT("a room is its lot's and its shop's"), DreamCity::Rooms::RoomId(A, 0) == DreamCity::Rooms::RoomId(A, 0) && DreamCity::Rooms::RoomId(A, 0) != DreamCity::Rooms::RoomId(B, 0)
		&& DreamCity::Rooms::RoomId(A, 0) != DreamCity::Rooms::RoomId(A, 1) && DreamCity::Rooms::RoomId(A, 0).Kind == EDreamCityIdKind::Room);

	// Cut from its lot alone: the city's other ways out before and after its own change nothing of it but where its doors are.
	const FDreamCityKit Kit = RoomsKit();
	FDreamCityGrammarIR Grammar;
	if (DreamCityTests::Grammar::CompileGrammar(*this, ShopGrammar, TEXT("Shop"), Grammar, &Kit))
	{
		const FDreamCityLot Lot = Rect(TEXT("Alone"), 1200.0, 2000.0);
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
		const TArray<FDreamCityConnection> Own = DoorsOf(Lot, Out);
		TArray<FDreamCityConnection> Among;
		FDreamCityConnection Other = Own[0];
		Other.Lot = B;
		Other.From = FVector(5000.0, 0.0, 0.0);
		Among.Add(Other);
		Among.Append(Own);
		Among.Add(Other);
		FDreamCityRoom Alone;
		FDreamCityRoom AmongOthers;
		TArray<int32> OwnDoors;
		for (int32 Index = 1; Index <= Own.Num(); ++Index)
		{
			OwnDoors.Add(Index);
		}
		if (TestTrue(TEXT("cut both ways"), DreamCity::Rooms::Cut(Lot, Out, nullptr, Own, AllOf(Own), TEXT("Cafe"), Alone) && DreamCity::Rooms::Cut(Lot, Out, nullptr, Among, OwnDoors, TEXT("Cafe"), AmongOthers)))
		{
			TestTrue(TEXT("the same room"), Alone.Id == AmongOthers.Id && Alone.Polygon == AmongOthers.Polygon && Alone.StaffDoor == AmongOthers.StaffDoor);
			TestTrue(TEXT("its doors where they are among the city's"), AmongOthers.Doors == TArray<int32>({ 1 }));
		}
	}

	// The bake keeps each shop's room with the city, its doors among the city's ways out, every time the same.
	const DreamCityTests::FFileTable Files = ShopTown(true);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	if (!TestTrue(TEXT("its shops have rooms, marked"), !Data->Rooms.IsEmpty() && !Data->Rooms.ContainsByPredicate([](const FDreamCityRoom& Room) { return Room.bFallback; })))
	{
		return false;
	}
	TestEqual(TEXT("kept as built"), Data->Rooms.Num(), Built.Rooms.Num());
	int32 Wrong = 0;
	for (int32 Index = 0; Index < Data->Rooms.Num(); ++Index)
	{
		const FDreamCityRoom& Room = Data->Rooms[Index];
		Wrong += Room.Id != DreamCity::Rooms::RoomId(Room.Shop.Lot, 0) || Room.Category != TEXT("Cafe") ? 1 : 0;
		for (const int32 Door : Room.Doors)
		{
			Wrong += !Data->Connections.IsValidIndex(Door) || Data->Connections[Door].Lot != Room.Shop.Lot || Data->Connections[Door].Door != EDreamCityDoorKind::Shop ? 1 : 0;
		}
		Wrong += !Again.Rooms.IsValidIndex(Index) || Again.Rooms[Index].Polygon != Room.Polygon ? 1 : 0;
	}
	TestEqual(TEXT("each its lot's, selling what its shop sells, its doors its shop's, the same again"), Wrong, 0);
	TestTrue(TEXT("kept since the asset has rooms"), UDreamCityData::LatestVersion() >= 56);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorCountTest, "DreamCity.Interior.Rooms.CountTheShopsOfTheCitiesNamedInTheEnvironment",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorCountTest::RunTest(const FString& Parameters)
{
	// A measure for any baked city, reading nothing but its asset: with DREAMCITY_ROOM_CITIES set to cities' assets
	// ("/Game/DCity/XinduTokyo"), separated by semicolons, it says how many of each's lots have shops, how many of those a door
	// into a shop -- a room each -- and how much its rooms take, as kept or, where it was baked before rooms, guessed from its
	// shops' lots' outlines; and how many of its shops' doors open behind its rooms, into none of them -- a corner shop's round the
	// corner, a deep lot's at its back -- counted from its rooms, or, where it was baked before rooms, at most those of its shops
	// with more than one door.
	TArray<FString> Cities;
	FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_ROOM_CITIES")).ParseIntoArray(Cities, TEXT(";"), /*InCullEmpty=*/true);
	if (Cities.IsEmpty())
	{
		AddInfo(TEXT("No city named: set DREAMCITY_ROOM_CITIES to count one's shops."));
		return true;
	}
	for (const FString& Path : Cities)
	{
		const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		const UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *Object);
		if (!TestNotNull(FString::Printf(TEXT("%s is a city"), *Path), City))
		{
			continue;
		}
		const TMap<FDreamCityId, TArray<int32>> Doors = DreamCity::DoorsByLot(City->Network, City->Connections);
		int32 Shops = 0;
		int32 WithDoor = 0;
		int64 Corners = 0;
		int32 ManyDoors = 0;
		int32 ExtraDoors = 0;
		for (const FDreamCityLot& Lot : City->Lots)
		{
			if (Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0)
			{
				continue;
			}
			++Shops;
			const TArray<int32>* Own = Doors.Find(Lot.Id);
			const int32 Main = Own ? DreamCity::MainDoor(City->Connections, *Own) : INDEX_NONE;
			if (City->Connections.IsValidIndex(Main) && City->Connections[Main].Door == EDreamCityDoorKind::Shop)
			{
				++WithDoor;
				Corners += Lot.Polygon.Num();
				const int32 ShopDoors = Algo::CountIf(*Own, [City](const int32 Door) { return City->Connections[Door].Door == EDreamCityDoorKind::Shop; });
				ManyDoors += ShopDoors > 1 ? 1 : 0;
				ExtraDoors += FMath::Max(ShopDoors - 1, 0);
			}
		}
		int64 Kept = 0;
		int64 Holes = 0;
		int32 Behind = 0;
		int32 RoomsBehind = 0;
		for (const FDreamCityRoom& Room : City->Rooms)
		{
			Kept += sizeof(FDreamCityRoom) + Room.Polygon.GetAllocatedSize() + Room.Doors.GetAllocatedSize() + Room.Walls.GetAllocatedSize() + Room.Holes.GetAllocatedSize();
			Holes += Room.Holes.Num();
			const TArray<int32>* Own = Doors.Find(Room.Shop.Lot);
			const int32 Out = Own ? Algo::CountIf(*Own, [City, &Room](const int32 Door) { return City->Connections[Door].Door == EDreamCityDoorKind::Shop && !Room.Doors.Contains(Door); }) : 0;
			Behind += Out;
			RoomsBehind += Out > 0 ? 1 : 0;
		}
		if (City->Rooms.IsEmpty())
		{
			AddInfo(FString::Printf(TEXT("BACKDOORS %s: baked before rooms; at most %d doors behind rooms, of %d shops with more than one shop door"), *Path, ExtraDoors, ManyDoors));
		}
		else
		{
			AddInfo(FString::Printf(TEXT("BACKDOORS %s: %d shop doors behind rooms, into none of them, of %d rooms; %d shops have more than one shop door, %d doors past their first"),
				*Path, Behind, RoomsBehind, ManyDoors, ExtraDoors));
		}
		// Each wall's kind with each corner, and as many holes as the island's rooms have on average, 15, where the asset has none.
		const int64 HolesGuessed = Holes > 0 ? Holes : WithDoor * 15;
		const int64 Guessed = WithDoor * static_cast<int64>(sizeof(FDreamCityRoom) + sizeof(int32)) + Corners * static_cast<int64>(sizeof(FVector2f) + sizeof(EDreamCityRoomWall))
			+ HolesGuessed * static_cast<int64>(sizeof(FDreamCityRoomHole));
		AddInfo(FString::Printf(TEXT("ROOMCOUNT %s: %d lots, %d with shops, %d of them a door into a shop; rooms kept %d, %lld bytes, %lld holes; guessed %lld bytes (%d bytes a room, its outline's corners %lld, its holes %lld of %d bytes)"),
			*Path, City->Lots.Num(), Shops, WithDoor, City->Rooms.Num(), Kept, Holes, Guessed, static_cast<int32>(sizeof(FDreamCityRoom)), Corners, HolesGuessed,
			static_cast<int32>(sizeof(FDreamCityRoomHole))));
	}
	return true;
}
}

#endif