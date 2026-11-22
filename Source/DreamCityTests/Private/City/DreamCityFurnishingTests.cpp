// Copyright DreamMoon. All Rights Reserved.

// A shop's room furnished (Grammar.md, Room grammars; City.md, Rooms): a room grammar starts from the room, reads room.*, its
// faces looking into it; lining lines its walls round their holes, each hole growing what it names; keep keeps the ground
// before its doors and its aisle clear; what is wrong with one is said.

#include "DreamCityDcgCompiler.h"
#include "DreamCityFurnishing.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFurnishingTests
{
	/** A room 6 m along its front and 10 m deep, 4 m high, standing 1 m up: in its front a window and its door, in its back its
	 *  staff door. */
	FDreamCityRoom ProbeRoom()
	{
		FDreamCityRoom Room;
		Room.Id = FDreamCityId(EDreamCityIdKind::Room, 0x5EED);
		Room.Kind = DreamCity::Rooms::ShopKind;
		Room.Category = TEXT("Cafe");
		Room.Polygon = { { 0, 0 }, { 600, 0 }, { 600, 1000 }, { 0, 1000 } };
		Room.Walls = { EDreamCityRoomWall::Front, EDreamCityRoomWall::Side, EDreamCityRoomWall::Back, EDreamCityRoomWall::Side };
		Room.Base = 100.0;
		Room.Height = 400.0;
		Room.Doors = { 0 };
		const auto Hole = [&Room](const int32 Wall, const EDreamCityRoomOpening Kind, const FVector2D& Along, const FVector2D& Rise)
		{
			FDreamCityRoomHole& Out = Room.Holes.AddDefaulted_GetRef();
			Out.Wall = Wall;
			Out.Kind = Kind;
			Out.Along = Along;
			Out.Rise = Rise;
		};
		Hole(0, EDreamCityRoomOpening::Window, FVector2D(50, 250), FVector2D(40, 300));
		Hole(0, EDreamCityRoomOpening::Door, FVector2D(350, 450), FVector2D(0, 240));
		Hole(2, EDreamCityRoomOpening::Staff, FVector2D(60, 160), FVector2D(0, 210));
		Room.Grammar = TEXT("Probe");
		return Room;
	}

	FDreamCityLot ShopLot()
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 0x5401);
		Lot.Values.Add(TEXT("height"), 900.0);
		return Lot;
	}

	FDreamCityKit ProbeKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Furnish");
		Kit.AddSlot(TEXT("Panel"), FVector(100, 100, 2));
		Kit.AddSlot(TEXT("Marker"), FVector(100, 100, 1));
		Kit.AddSlot(TEXT("Box"), FVector(40, 40, 80), FVector(20, 20, 0));
		Kit.AddSlot(TEXT("Rug"), FVector(100, 100, 1), FVector(50, 50, 0));
		Kit.AddSlot(TEXT("Lamp"), FVector(20, 20, 20), FVector(10, 10, 0));
		return Kit;
	}

	/** Where a piece's box is, world space: its slot's box placed by its transform. */
	struct FPrint
	{
		FVector Corners[8];
		double Low = 0.0;
		double High = 0.0;
	};

	FPrint PrintOf(const FTransform& Transform, const FVector& Size, const FVector& Pivot)
	{
		FPrint Out;
		Out.Low = TNumericLimits<double>::Max();
		Out.High = TNumericLimits<double>::Lowest();
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Pick(Corner & 1 ? 1.0 : 0.0, Corner & 2 ? 1.0 : 0.0, Corner & 4 ? 1.0 : 0.0);
			Out.Corners[Corner] = Transform.TransformPosition(Pick * Size - Pivot);
			Out.Low = FMath::Min(Out.Low, Out.Corners[Corner].Z);
			Out.High = FMath::Max(Out.High, Out.Corners[Corner].Z);
		}
		return Out;
	}

	/** Its outline seen from above, counter-clockwise. */
	TArray<FVector2D> HullOf(const FPrint& Print)
	{
		TArray<FVector2D> Points;
		for (const FVector& Corner : Print.Corners)
		{
			Points.Add(FVector2D(Corner));
		}
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		TArray<FVector2D> Hull;
		const auto Turn = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return FVector2D::CrossProduct(A - O, B - O); };
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Start = Hull.Num();
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& Point = Points[Pass == 0 ? Index : Points.Num() - 1 - Index];
				while (Hull.Num() >= Start + 2 && Turn(Hull[Hull.Num() - 2], Hull.Last(), Point) <= 1e-9)
				{
					Hull.Pop();
				}
				Hull.Add(Point);
			}
			Hull.Pop();
		}
		return Hull;
	}

	/** How far two convex outlines reach into each other along the axis that parts them most; at most 0 where they are apart. */
	double Overlap(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
	{
		double Least = TNumericLimits<double>::Max();
		for (const TArray<FVector2D>* Shape : { &A, &B })
		{
			for (int32 Index = 0; Index < Shape->Num(); ++Index)
			{
				const FVector2D Along = (*Shape)[(Index + 1) % Shape->Num()] - (*Shape)[Index];
				if (Along.Size() < 1e-6)
				{
					continue;
				}
				const FVector2D Axis = FVector2D(-Along.Y, Along.X).GetSafeNormal();
				FVector2D SpanA(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
				FVector2D SpanB = SpanA;
				for (const FVector2D& Point : A)
				{
					SpanA = FVector2D(FMath::Min(SpanA.X, Point | Axis), FMath::Max(SpanA.Y, Point | Axis));
				}
				for (const FVector2D& Point : B)
				{
					SpanB = FVector2D(FMath::Min(SpanB.X, Point | Axis), FMath::Max(SpanB.Y, Point | Axis));
				}
				Least = FMath::Min(Least, FMath::Min(SpanA.Y, SpanB.Y) - FMath::Max(SpanA.X, SpanB.X));
			}
		}
		return Least;
	}

	double DistanceToOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(Polygon[Index], 0.0), FVector(Polygon[(Index + 1) % Polygon.Num()], 0.0));
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, FVector(Point, 0.0)));
		}
		return Nearest;
	}

	/** Whether Point lies in the convex outline, or within Reach of it. */
	bool Near(const TArray<FVector2D>& Hull, const FVector2D& Point, const double Reach)
	{
		bool bInside = true;
		for (int32 Index = 0; Index < Hull.Num(); ++Index)
		{
			bInside &= FVector2D::CrossProduct(Hull[(Index + 1) % Hull.Num()] - Hull[Index], Point - Hull[Index]) >= 0.0;
		}
		return bInside || DistanceToOutline(Hull, Point) < Reach;
	}

	/** The ground before each door of a room and its aisle, as keep keeps it: a door's Door deep and KeepBeside wider either side;
	 *  the aisle Aisle wide from its main door straight in as deep as its middle and across to it, each leg on half its width past
	 *  its end. */
	TArray<TArray<FVector2D>> KeptOf(const FDreamCityRoomFloor& Floor, const double Door, const double Aisle)
	{
		TArray<TArray<FVector2D>> Zones;
		const TArray<FVector2D>& Polygon = Floor.Lot.Polygon;
		for (const FDreamCityGrammarHole& Hole : Floor.Space.Holes)
		{
			if (Hole.Kind == EDreamCityGrammarHoleKind::Window)
			{
				continue;
			}
			const FVector2D Start = Polygon[Hole.Edge];
			const FVector2D Way = (Polygon[(Hole.Edge + 1) % Polygon.Num()] - Start).GetSafeNormal();
			const FVector2D In(-Way.Y, Way.X);
			const FVector2D From = Start + Way * (Hole.Along.X - DreamCity::GrammarIR::KeepBeside);
			const FVector2D To = Start + Way * (Hole.Along.Y + DreamCity::GrammarIR::KeepBeside);
			Zones.Add({ From, To, To + In * Door, From + In * Door });
		}
		const FVector2D In = Floor.Space.Inward.GetSafeNormal();
		const FVector2D Turn = Floor.Space.Door + In * FMath::Max(FVector2D::DotProduct(Floor.Space.Middle - Floor.Space.Door, In), 0.0);
		for (const TPair<FVector2D, FVector2D>& Leg : { TPair<FVector2D, FVector2D>(Floor.Space.Door, Turn), TPair<FVector2D, FVector2D>(Turn, Floor.Space.Middle) })
		{
			const FVector2D Run = Leg.Value - Leg.Key;
			if (Aisle > 0.0 && Run.Size() > 1e-3)
			{
				const FVector2D Way = Run.GetSafeNormal() * (Aisle * 0.5);
				const FVector2D Side(-Way.Y, Way.X);
				Zones.Add({ Leg.Key - Side, Leg.Value + Way - Side, Leg.Value + Way + Side, Leg.Key + Side });
			}
		}
		return Zones;
	}

	const TCHAR* const ProbeGrammar = TEXT(R"DCG(grammar Probe(Kit = "@test/kits/Furnish", Room = true)
{
    Room   -> Shell Check
    Shell  -> extrude(room.height) comp(Faces) { Front: F  Back: B  Side: S  Top: T  Bottom: G }
    F      -> FMark DoorX Lined
    B      -> BMark
    S      -> SMark
    T      -> point("top")
    G      -> point("bottom")
    FMark  -> point("front")
    BMark  -> point("back")
    SMark  -> point("side")
    DoorX  -> point("door_x", Place = 0, Offset = (room.door_x, 0, 0))
    Lined  -> lining(Window = Glass, Door = Way) Panel
    Panel  -> mesh(Kit.Panel, Fit = Stretch)
    Glass  -> mesh(Kit.Marker, Fit = Stretch)
    Way    -> point("way")
    Check when room.width > 599cm && room.width < 601cm && room.depth > 999cm && room.depth < 1001cm && room.height > 399cm && room.height < 401cm
        && room.doors > 0.5 && room.doors < 1.5 && lot.height > 899cm -> point("values")
    Check  -> point("wrong")
}

grammar Lined(Kit = "@test/kits/Furnish", Room = true)
{
    Room   -> extrude(room.height) comp(Faces) { Front: F  Back: B  Side: S }
    F      -> lining(Window = Glass) Panel
    B      -> lining(Staff = Door) Panel
    S      -> lining() Panel
    Panel  -> mesh(Kit.Panel, Fit = Stretch)
    Glass  -> mesh(Kit.Marker, Fit = Stretch)
    Door   -> mesh(Kit.Marker, Fit = Stretch)
}

grammar Kept(Kit = "@test/kits/Furnish", Room = true)
{
    Room   -> keep() Things Rug Lamp
    Things -> split(X) "[Cell]*[Rest]"
    Cell(Size = 50cm) -> split(Y) "[Spot]*[Rest]"
    Rest(Size = 1cm, Scalable) -> nil
    Spot(Size = 50cm) -> mesh(Kit.Box, Fit = Center)
    Rug    -> mesh(Kit.Rug, Fit = Center)
    Lamp   -> translate(0, 0, 3m) mesh(Kit.Lamp, Fit = Center)
}

grammar Unkept(Kit = "@test/kits/Furnish", Room = true)
{
    Room   -> Things
    Things -> split(X) "[Cell]*[Rest]"
    Cell(Size = 50cm) -> split(Y) "[Spot]*[Rest]"
    Rest(Size = 1cm, Scalable) -> nil
    Spot(Size = 50cm) -> mesh(Kit.Box, Fit = Center)
}
)DCG");

	bool CompileProbe(FAutomationTestBase& Test, const FName Name, const FDreamCityKit& Kit, FDreamCityGrammarIR& Out)
	{
		return DreamCityTests::Grammar::CompileGrammar(Test, ProbeGrammar, Name, Out, &Kit);
	}

	/** A file of grammars, compiled: its diagnostics' codes. */
	TArray<FString> CodesOf(const FString& Text)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Text, TEXT("G.dcg"));
		TArray<FString> Codes;
		for (const FDreamCityDiagnostic& Each : Result.Diagnostics)
		{
			Codes.Add(Each.Code);
		}
		return Codes;
	}

	TArray<const FDreamCityGrammarPoint*> PointsTagged(const FDreamCityGrammarOutput& Out, const TCHAR* Tag)
	{
		TArray<const FDreamCityGrammarPoint*> Found;
		for (const FDreamCityGrammarPoint& Point : Out.Points)
		{
			if (Point.Tags.Contains(FName(Tag)))
			{
				Found.Add(&Point);
			}
		}
		return Found;
	}
}

namespace DreamCityFurnishingTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFurnishingStartTest, "DreamCity.Interior.Grammar.ARoomGrammarStartsFromItsRoomItsFacesLookingIntoIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFurnishingStartTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = ProbeKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileProbe(*this, TEXT("Probe"), Kit, Grammar))
	{
		return false;
	}
	TestTrue(TEXT("a room grammar"), Grammar.bRoom);
	const FDreamCityRoom Room = ProbeRoom();
	const FDreamCityGrammarOutput Out = DreamCity::Rooms::Furnish(Room, ShopLot(), Grammar, Kit, true);
	TestFalse(TEXT("furnished"), Out.HasErrors());
	for (const FDreamCityDiagnostic& Diagnostic : Out.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}

	// room.* and its shop's lot.*.
	TestEqual(TEXT("room.* read as the room is, lot.* as its shop's lot is"), PointsTagged(Out, TEXT("values")).Num(), 1);
	TestEqual(TEXT("and nothing read wrong"), PointsTagged(Out, TEXT("wrong")).Num(), 0);

	// Its faces: one a wall, each Front, Back or Side as its wall is, looking into the room; its floor and its ceiling.
	const TArray<const FDreamCityGrammarPoint*> Front = PointsTagged(Out, TEXT("front"));
	const TArray<const FDreamCityGrammarPoint*> Back = PointsTagged(Out, TEXT("back"));
	const TArray<const FDreamCityGrammarPoint*> Sides = PointsTagged(Out, TEXT("side"));
	TestTrue(TEXT("a front, a back and two sides"), Front.Num() == 1 && Back.Num() == 1 && Sides.Num() == 2);
	TestTrue(TEXT("a floor and a ceiling"), PointsTagged(Out, TEXT("top")).Num() == 1 && PointsTagged(Out, TEXT("bottom")).Num() == 1);
	if (Front.Num() == 1 && Back.Num() == 1)
	{
		TestTrue(*FString::Printf(TEXT("its front looks into the room (%s)"), *Front[0]->Transform.GetUnitAxis(EAxis::X).ToString()),
			Front[0]->Transform.GetUnitAxis(EAxis::X).Equals(FVector(0, 1, 0), 1e-6));
		TestTrue(TEXT("and its back"), Back[0]->Transform.GetUnitAxis(EAxis::X).Equals(FVector(0, -1, 0), 1e-6));
		TestTrue(*FString::Printf(TEXT("its front at the foot of its wall (%s)"), *Front[0]->Transform.GetLocation().ToString()),
			FMath::IsNearlyEqual(Front[0]->Transform.GetLocation().Y, 0.0, 0.01) && FMath::IsNearlyEqual(Front[0]->Transform.GetLocation().Z, 100.0, 0.01));
	}
	for (const FDreamCityGrammarPoint* Side : Sides)
	{
		const FVector Way = Side->Transform.GetUnitAxis(EAxis::X);
		const double X = Side->Transform.GetLocation().X;
		TestTrue(*FString::Printf(TEXT("each side looks into the room (%s at x %.1f)"), *Way.ToString(), X),
			(X < 1.0 && Way.Equals(FVector(1, 0, 0), 1e-6)) || (X > 599.0 && Way.Equals(FVector(-1, 0, 0), 1e-6)));
	}

	// room.door_x: its main door's middle along the face of its wall.
	const TArray<const FDreamCityGrammarPoint*> DoorX = PointsTagged(Out, TEXT("door_x"));
	if (TestEqual(TEXT("door_x marked"), DoorX.Num(), 1))
	{
		TestTrue(*FString::Printf(TEXT("room.door_x is its door's middle on its wall's face (%s)"), *DoorX[0]->Transform.GetLocation().ToString()),
			FVector2D(DoorX[0]->Transform.GetLocation()).Equals(FVector2D(400.0, 0.0), 0.01));
	}

	// The same room, from where its polygon starts: the same.
	FDreamCityRoom Turned = Room;
	Turned.Polygon = { Room.Polygon[2], Room.Polygon[3], Room.Polygon[0], Room.Polygon[1] };
	Turned.Walls = { Room.Walls[2], Room.Walls[3], Room.Walls[0], Room.Walls[1] };
	for (FDreamCityRoomHole& Hole : Turned.Holes)
	{
		Hole.Wall = (Hole.Wall + 2) % 4;
	}
	FString Difference;
	TestTrue(TEXT("a room is furnished from its main door's wall, wherever its outline starts"),
		DreamCityTests::Grammar::AreBitIdentical(Out, DreamCity::Rooms::Furnish(Turned, ShopLot(), Grammar, Kit, true), Difference));
	if (!Difference.IsEmpty())
	{
		AddInfo(Difference);
	}

	// A room grammar furnishes rooms, not lots; a grammar of lots no room.
	const FDreamCityGrammarOutput OnALot = DreamCity::Grammar::Expand(DreamCity::Rooms::FloorOf(Room, ShopLot()).Lot, Grammar, Kit);
	TestTrue(TEXT("a room grammar given a lot says so"), OnALot.HasErrors() && OnALot.Instances.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFurnishingLiningTest, "DreamCity.Interior.Grammar.ALiningCoversItsWallButItsHolesAndEachHoleGrowsWhatItNames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFurnishingLiningTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = ProbeKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileProbe(*this, TEXT("Lined"), Kit, Grammar))
	{
		return false;
	}
	const FDreamCityRoom Room = ProbeRoom();
	const FDreamCityGrammarOutput Out = DreamCity::Rooms::Furnish(Room, ShopLot(), Grammar, Kit, true);
	TestFalse(TEXT("furnished"), Out.HasErrors());
	const FDreamCityKitSlot& Panel = Kit.Slots[Kit.FindSlot(TEXT("Panel"))];
	const FDreamCityKitSlot& Marker = Kit.Slots[Kit.FindSlot(TEXT("Marker"))];

	// Each wall: its pieces, along it from its start, up it from the floor and in from its line.
	for (int32 Wall = 0; Wall < Room.Polygon.Num(); ++Wall)
	{
		const FVector2D Start = Room.Polygon[Wall];
		const FVector2D Way = (Room.Polygon[(Wall + 1) % 4] - Start).GetSafeNormal();
		const FVector2D In(-Way.Y, Way.X);
		const double Length = FVector2D::Distance(Start, Room.Polygon[(Wall + 1) % 4]);
		TArray<FBox2D> Holes;
		for (const FDreamCityRoomHole& Hole : Room.Holes)
		{
			if (Hole.Wall == Wall)
			{
				Holes.Add(FBox2D(FVector2D(Hole.Along.X, Hole.Rise.X), FVector2D(Hole.Along.Y, Hole.Rise.Y)));
			}
		}
		double Covered = 0.0;
		int32 Pieces = 0;
		bool bBehind = true;
		bool bClear = true;
		TArray<FBox2D> Grown;
		for (const FDreamCityGrammarInstance& Instance : Out.Instances)
		{
			const bool bPanel = Instance.Slot == Panel.Name;
			const FPrint Print = PrintOf(Instance.Transform, bPanel ? Panel.Size : Marker.Size, FVector::ZeroVector);
			FBox2D Face(ForceInit);
			FVector2D Depth(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
			for (const FVector& Corner : Print.Corners)
			{
				Face += FVector2D(FVector2D(Corner) - Start | Way, Corner.Z - Room.Base);
				const double Inward = FVector2D(Corner) - Start | In;
				Depth = FVector2D(FMath::Min(Depth.X, Inward), FMath::Max(Depth.Y, Inward));
			}
			if (Depth.X < -10.0 || Depth.Y > 10.0 || Face.Max.X < 0.5 || Face.Min.X > Length - 0.5)
			{
				continue;
			}
			if (!bPanel)
			{
				Grown.Add(Face);
				continue;
			}
			++Pieces;
			Covered += Face.GetArea();
			// Its lining as far behind it as the front's facade stands: from FrontInset behind its line to its line.
			bBehind &= FMath::IsNearlyEqual(Depth.X, -DreamCity::Rooms::FrontInset, 0.01) && FMath::IsNearlyEqual(Depth.Y, 0.0, 0.01);
			for (const FBox2D& Hole : Holes)
			{
				const FBox2D Over(FVector2D(FMath::Max(Face.Min.X, Hole.Min.X), FMath::Max(Face.Min.Y, Hole.Min.Y)), FVector2D(FMath::Min(Face.Max.X, Hole.Max.X), FMath::Min(Face.Max.Y, Hole.Max.Y)));
				bClear &= Over.Max.X - Over.Min.X <= 0.01 || Over.Max.Y - Over.Min.Y <= 0.01;
			}
		}
		double Open = 0.0;
		for (const FBox2D& Hole : Holes)
		{
			Open += Hole.GetArea();
		}
		TestTrue(*FString::Printf(TEXT("wall %d: lined round its holes, %d pieces covering %.0f of %.0f cm2 and its holes %.0f"), Wall, Pieces, Covered, Length * Room.Height, Open),
			FMath::IsNearlyEqual(Covered + Open, Length * Room.Height, 1.0));
		TestTrue(FString::Printf(TEXT("wall %d: no piece over a hole"), Wall), bClear);
		TestTrue(FString::Printf(TEXT("wall %d: its lining 2 cm thick behind its line"), Wall), bBehind);
		// Its front's window grows its glass and its door nothing; its back's staff door its door, each filling its hole.
		const int32 Named = Wall == 0 ? 1 : Wall == 2 ? 1 : 0;
		if (TestEqual(FString::Printf(TEXT("wall %d: what its holes name grown in them"), Wall), Grown.Num(), Named) && Named == 1)
		{
			const FBox2D& Hole = Holes[0];
			TestTrue(FString::Printf(TEXT("wall %d: filling its hole"), Wall), Grown[0].Min.Equals(Hole.Min, 0.01) && Grown[0].Max.Equals(Hole.Max, 0.01));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFurnishingKeepTest, "DreamCity.Interior.Grammar.KeepKeepsTheGroundBeforeItsDoorsAndItsAisleClear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFurnishingKeepTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = ProbeKit();
	FDreamCityGrammarIR Kept;
	FDreamCityGrammarIR Unkept;
	if (!CompileProbe(*this, TEXT("Kept"), Kit, Kept) || !CompileProbe(*this, TEXT("Unkept"), Kit, Unkept))
	{
		return false;
	}
	const FDreamCityRoom Room = ProbeRoom();
	const FDreamCityGrammarOutput With = DreamCity::Rooms::Furnish(Room, ShopLot(), Kept, Kit, true);
	const FDreamCityGrammarOutput Without = DreamCity::Rooms::Furnish(Room, ShopLot(), Unkept, Kit, true);
	TestFalse(TEXT("furnished"), With.HasErrors() || Without.HasErrors());
	const FDreamCityRoomFloor Floor = DreamCity::Rooms::FloorOf(Room, ShopLot());
	const TArray<TArray<FVector2D>> Zones = KeptOf(Floor, DreamCity::GrammarIR::KeepDoor, DreamCity::GrammarIR::KeepAisle);
	const FDreamCityKitSlot& Box = Kit.Slots[Kit.FindSlot(TEXT("Box"))];

	const auto InTheWay = [&](const FDreamCityGrammarOutput& Out)
	{
		int32 Boxes = 0;
		int32 Blocking = 0;
		for (const FDreamCityGrammarInstance& Instance : Out.Instances)
		{
			if (Instance.Slot != Box.Name)
			{
				continue;
			}
			++Boxes;
			const TArray<FVector2D> Hull = HullOf(PrintOf(Instance.Transform, Box.Size, Box.Pivot));
			for (const TArray<FVector2D>& Zone : Zones)
			{
				if (Overlap(Hull, Zone) > DreamCity::GrammarIR::KeepSlack)
				{
					++Blocking;
					break;
				}
			}
		}
		return FIntPoint(Boxes, Blocking);
	};
	const FIntPoint Before = InTheWay(Without);
	const FIntPoint After = InTheWay(With);
	AddInfo(FString::Printf(TEXT("%d boxes, %d in the way; kept, %d, %d in the way, %d kept off"), Before.X, Before.Y, After.X, After.Y, With.KeptOff));
	TestTrue(TEXT("without keep boxes stand before the doors and in the aisle"), Before.Y > 0);
	TestEqual(TEXT("with it none do"), After.Y, 0);
	TestEqual(TEXT("and only those are kept off"), After.X, Before.X - Before.Y);
	TestEqual(TEXT("counted"), With.KeptOff, Before.Y);
	TestTrue(TEXT("a rug on the floor and a lamp overhead are kept"), With.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Slot == TEXT("Rug"); })
		&& With.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Slot == TEXT("Lamp"); }));
	// What was kept is where it was: its identity and its place as they were.
	bool bSame = true;
	for (const FDreamCityGrammarInstance& Instance : With.Instances)
	{
		const FDreamCityGrammarInstance* Was = Without.Instances.FindByPredicate([&Instance](const FDreamCityGrammarInstance& Each) { return Each.Instance == Instance.Instance; });
		bSame &= Instance.Slot != Box.Name || (Was && Was->Transform.Equals(Instance.Transform, 0.0));
	}
	TestTrue(TEXT("what is kept stands where it stood, as itself"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFurnishingSaidTest, "DreamCity.Interior.Grammar.WhatIsWrongWithARoomGrammarIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFurnishingSaidTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	// A grammar of lots, and a room grammar, whose rules are Body.
	const auto Plain = [](const TCHAR* Body) { return FString(TEXT("grammar G(Kit = \"@test/kits/Furnish\")\n{\n    Lot -> ")) + Body + TEXT("\n}\n"); };
	const auto Room = [](const TCHAR* Body) { return FString(TEXT("grammar G(Kit = \"@test/kits/Furnish\", Room = true)\n{\n    ")) + Body + TEXT("\n}\n"); };
	TestTrue(TEXT("room.* where no room is furnished"), CodesOf(Plain(TEXT("extrude(room.height) A\n    A -> nil"))).Contains(RoomValueOutside));
	TestTrue(TEXT("a room grammar with no Room"), CodesOf(Room(TEXT("Lot -> nil"))).Contains(RoomNoStart));
	TestTrue(TEXT("keep where no room is furnished"), CodesOf(Plain(TEXT("keep() A\n    A -> nil"))).Contains(RoomOnlyOutside));
	TestTrue(TEXT("lining where no room is furnished"), CodesOf(Plain(TEXT("lining() A\n    A -> nil"))).Contains(RoomOnlyOutside));
	TestTrue(TEXT("keep's Door past 5 m"), CodesOf(Room(TEXT("Room -> keep(Door = 6m) A\n    A -> nil"))).Contains(KeepOutOfRange));
	TestTrue(TEXT("keep's Aisle below nothing"), CodesOf(Room(TEXT("Room -> keep(Aisle = -1m) A\n    A -> nil"))).Contains(KeepOutOfRange));
	TestTrue(TEXT("a lining's hole naming no symbol"), CodesOf(Room(TEXT("Room -> extrude(3m) comp(Faces) { Front: F }\n    F -> lining(Staff = Nowhere) A\n    A -> nil"))).Contains(UnknownSymbol));
	TestTrue(TEXT("a room grammar that is a yard's too"), CodesOf(TEXT("grammar G(Kit = \"@test/kits/Furnish\", Room = true, Yard = true)\n{\n    Room -> nil\n}\n")).Contains(WrongArgument));
	const TArray<FString> Good = CodesOf(Room(TEXT("Room -> keep(Door = 1.2m, Aisle = 1m) A\n    A -> nil")));
	TestTrue(*FString::Printf(TEXT("a good one says nothing (%s)"), *FString::Join(Good, TEXT(", "))), Good.IsEmpty());
	return true;
}
}

#endif
