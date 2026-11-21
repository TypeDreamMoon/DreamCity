// Copyright DreamMoon. All Rights Reserved.

// A lot's pieces merged into bodies of its own (Runtime.md, A lot's collision): each shape where its piece stands; wall panels
// that meet edge to edge, of one plane, size and turn, made one box, and nothing else made one; a box wholly in another left
// out; each lot's, of each material, apart, in bodies of no more shapes than a hit tells apart; and which piece a hit is.

#include "DreamCityCollision.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCollisionMergeTests
{
	/** A wall panel's mesh: a box 400 cm along X, 20 cm thick along Y, 400 cm up, from its foot's middle. */
	FDreamCityMeshShapes Panel(UPhysicalMaterial* Material = nullptr)
	{
		FKAggregateGeom Geometry;
		FKBoxElem Box(400.0f, 20.0f, 400.0f);
		Box.Center = FVector(0.0, 0.0, 200.0);
		Geometry.BoxElems.Add(Box);
		return DreamCity::Collision::ShapesOf(Geometry, false, Material);
	}

	/** Pieces of one mesh: where each stands, which it is, its lot. */
	struct FPieces
	{
		TArray<FTransform> Transforms;
		TArray<FDreamCityId> Pieces;
		TArray<FDreamCityId> Lots;

		FDreamCityId Add(const FTransform& Where, const int32 Lot = 1)
		{
			const FDreamCityId Piece = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Int(Pieces.Num() + 1000 * Lot).Build();
			Transforms.Add(Where);
			Pieces.Add(Piece);
			Lots.Add(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Int(Lot).Build());
			return Piece;
		}

		FDreamCityMergeGroup Of(const FDreamCityMeshShapes& Mesh, const bool bApart = false) const
		{
			return { &Mesh, Transforms, Pieces, Lots, bApart };
		}
	};

	TArray<FDreamCityLotBody> Merge(const FDreamCityMeshShapes& Mesh, const FPieces& Pieces, const FTransform& ToLocal = FTransform::Identity)
	{
		const FDreamCityMergeGroup Groups[] = { Pieces.Of(Mesh) };
		return DreamCity::Collision::MergeLots(Groups, ToLocal);
	}

	int32 Shapes(TConstArrayView<FDreamCityLotBody> Bodies)
	{
		int32 Count = 0;
		for (const FDreamCityLotBody& Body : Bodies)
		{
			Count += Body.Shapes.GetElementCount();
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionWallTest, "DreamCity.Collision.Merge.WallPanelsThatMeetEdgeToEdgeAreOneBox",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionWallTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionMergeTests;
	const FDreamCityMeshShapes Mesh = Panel();

	// Three along and two up: one box, 12 m by 8 m, its six pieces each where it stood.
	FPieces Wall;
	FDreamCityId Second;
	for (int32 Up = 0; Up < 2; ++Up)
	{
		for (int32 Along = 0; Along < 3; ++Along)
		{
			const FDreamCityId Piece = Wall.Add(FTransform(FVector(400.0 * Along, 0.0, 400.0 * Up)));
			if (Up == 0 && Along == 1)
			{
				Second = Piece;
			}
		}
	}
	const TArray<FDreamCityLotBody> One = Merge(Mesh, Wall);
	if (TestEqual(TEXT("one body"), One.Num(), 1) && TestEqual(TEXT("of one box"), One[0].Shapes.BoxElems.Num(), 1))
	{
		const FKBoxElem& Box = One[0].Shapes.BoxElems[0];
		const FVector Size = FTransform(Box.Rotation).TransformVector(FVector(Box.X, Box.Y, Box.Z)).GetAbs();
		TestTrue(TEXT("12 m along, 20 cm thick, 8 m up"), Size.Equals(FVector(1200.0, 20.0, 800.0), 0.01));
		TestTrue(TEXT("its middle the wall's"), Box.Center.Equals(FVector(400.0, 0.0, 400.0), 0.01));
		TestEqual(TEXT("standing for all six panels"), One[0].Table.Pieces.Num(), 6);
		TestTrue(TEXT("a hit on the second panel's face is the second panel"),
			DreamCity::Collision::PieceAt(One[0].Shapes, One[0].Table, 0, FVector(450.0, -10.0, 250.0)) == Second);
		TestTrue(TEXT("one just short of it, on the first's, is not"),
			DreamCity::Collision::PieceAt(One[0].Shapes, One[0].Table, 0, FVector(190.0, -10.0, 250.0)) != Second);
	}

	// Turned to run along Y: still one box.
	FPieces Turned;
	for (int32 Along = 0; Along < 3; ++Along)
	{
		Turned.Add(FTransform(FRotator(0.0, 90.0, 0.0), FVector(500.0, 400.0 * Along, 0.0)));
	}
	TestEqual(TEXT("panels turned along Y, one box"), Shapes(Merge(Mesh, Turned)), 1);

	// What does not make a box is left as it is.
	FPieces Gap;
	Gap.Add(FTransform(FVector(0.0)));
	Gap.Add(FTransform(FVector(410.0, 0.0, 0.0)));
	TestEqual(TEXT("ten centimetres apart, two"), Shapes(Merge(Mesh, Gap)), 2);
	FPieces Stepped;
	Stepped.Add(FTransform(FVector(0.0)));
	Stepped.Add(FTransform(FVector(400.0, 5.0, 0.0)));
	TestEqual(TEXT("five centimetres out of the plane, two"), Shapes(Merge(Mesh, Stepped)), 2);
	FPieces Thicker;
	Thicker.Add(FTransform(FVector(0.0)));
	Thicker.Add(FTransform(FQuat::Identity, FVector(400.0, 0.0, 0.0), FVector(1.0, 1.5, 1.0)));
	TestEqual(TEXT("a thicker one beside, two"), Shapes(Merge(Mesh, Thicker)), 2);
	FPieces Ell;
	Ell.Add(FTransform(FVector(0.0)));
	Ell.Add(FTransform(FVector(400.0, 0.0, 0.0)));
	Ell.Add(FTransform(FVector(0.0, 0.0, 400.0)));
	TestEqual(TEXT("an L of three, two: a row and the one above it"), Shapes(Merge(Mesh, Ell)), 2);
	FPieces Lots;
	Lots.Add(FTransform(FVector(0.0)), 1);
	Lots.Add(FTransform(FVector(400.0, 0.0, 0.0)), 2);
	const TArray<FDreamCityLotBody> TwoLots = Merge(Mesh, Lots);
	TestTrue(TEXT("two lots' panels, a body each"), TwoLots.Num() == 2 && TwoLots[0].Table.Lot != TwoLots[1].Table.Lot);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionHeldTest, "DreamCity.Collision.Merge.ABoxWhollyInAnotherIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionHeldTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionMergeTests;
	const FDreamCityMeshShapes Wall = Panel();
	FKAggregateGeom Frame;
	FKBoxElem Box(100.0f, 10.0f, 150.0f);
	Box.Center = FVector(0.0, 0.0, 75.0);
	Frame.BoxElems.Add(Box);
	const FDreamCityMeshShapes Window = DreamCity::Collision::ShapesOf(Frame, false, nullptr);

	FPieces Walls;
	const FDreamCityId Panel0 = Walls.Add(FTransform(FVector(0.0)));
	FPieces Windows;
	Windows.Add(FTransform(FVector(0.0, 0.0, 100.0)));
	// One standing out of the wall's face is kept.
	Windows.Add(FTransform(FVector(0.0, 20.0, 100.0)));
	const FDreamCityMergeGroup Groups[] = { Walls.Of(Wall), Windows.Of(Window) };
	const TArray<FDreamCityLotBody> Bodies = DreamCity::Collision::MergeLots(Groups, FTransform::Identity);
	if (TestEqual(TEXT("one body"), Bodies.Num(), 1))
	{
		TestEqual(TEXT("the wall and the window standing out of it"), Bodies[0].Shapes.BoxElems.Num(), 2);
		TestTrue(TEXT("a hit on the wall where the window in it is, the wall"),
			DreamCity::Collision::PieceAt(Bodies[0].Shapes, Bodies[0].Table, 0, FVector(0.0, -10.0, 150.0)) == Panel0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionBodiesTest, "DreamCity.Collision.Merge.ALotsShapesAreInBodiesAHitTellsApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionBodiesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionMergeTests;
	using namespace DreamCity::Collision;

	// 600 posts a metre apart: none meets another, so three bodies of 255, 255 and 90, from the lowest up.
	FKAggregateGeom Post;
	Post.BoxElems.Add(FKBoxElem(10.0f));
	const FDreamCityMeshShapes Posts = ShapesOf(Post, false, nullptr);
	FPieces Row;
	for (int32 Index = 0; Index < 600; ++Index)
	{
		Row.Add(FTransform(FVector(100.0 * (Index % 30), 100.0 * (Index / 30), 50.0 * (Index % 7))));
	}
	const TArray<FDreamCityLotBody> Bodies = Merge(Posts, Row);
	if (TestEqual(TEXT("three bodies"), Bodies.Num(), 3))
	{
		TestEqual(TEXT("255 in the first"), Bodies[0].Shapes.GetElementCount(), MaxShapesPerBody);
		TestEqual(TEXT("255 in the second"), Bodies[1].Shapes.GetElementCount(), MaxShapesPerBody);
		TestEqual(TEXT("90 in the third"), Bodies[2].Shapes.GetElementCount(), 90);
		double Highest = -1.0;
		for (const FKBoxElem& Box : Bodies[0].Shapes.BoxElems)
		{
			Highest = FMath::Max(Highest, Box.Center.Z);
		}
		double Lowest = TNumericLimits<double>::Max();
		for (const FKBoxElem& Box : Bodies[2].Shapes.BoxElems)
		{
			Lowest = FMath::Min(Lowest, Box.Center.Z);
		}
		TestTrue(TEXT("the first from the ground, the last highest"), Highest <= Lowest);
	}

	// Of two materials, a body each; and in the space asked for.
	UPhysicalMaterial* const Stone = reinterpret_cast<UPhysicalMaterial*>(UPTRINT(0x10));
	const FDreamCityMeshShapes Walls = Panel();
	const FDreamCityMeshShapes Stones = Panel(Stone);
	FPieces Plaster;
	Plaster.Add(FTransform(FVector(10000.0, 0.0, 0.0)));
	FPieces Masonry;
	Masonry.Add(FTransform(FVector(10400.0, 0.0, 0.0)));
	const FDreamCityMergeGroup Groups[] = { Plaster.Of(Walls), Masonry.Of(Stones) };
	const TArray<FDreamCityLotBody> Two = MergeLots(Groups, FTransform(FVector(-10000.0, 0.0, 0.0)));
	if (TestEqual(TEXT("a body of each material"), Two.Num(), 2))
	{
		TestTrue(TEXT("each of its own"), Two[0].Material == nullptr && Two[1].Material == Stone);
		TestTrue(TEXT("where the cell's space has it"), Two[0].Shapes.BoxElems[0].Center.Equals(FVector(0.0, 0.0, 200.0), 0.01));
	}

	// A body's shapes go as its elements do: spheres, boxes, capsules, each standing for its piece.
	FKAggregateGeom Mixed;
	Mixed.SphylElems.Add(FKSphylElem(10.0f, 100.0f));
	Mixed.BoxElems.Add(FKBoxElem(50.0f));
	FKSphereElem Ball(20.0f);
	Ball.Center = FVector(0.0, 0.0, 300.0);
	Mixed.SphereElems.Add(Ball);
	const FDreamCityMeshShapes Lamp = ShapesOf(Mixed, false, nullptr);
	FPieces Lamps;
	const FDreamCityId Only = Lamps.Add(FTransform(FVector(0.0)));
	const TArray<FDreamCityLotBody> Lit = Merge(Lamp, Lamps);
	if (TestEqual(TEXT("a lamp, one body"), Lit.Num(), 1))
	{
		const FDreamCityLotBody& Body = Lit[0];
		TestTrue(TEXT("a sphere, a box and a capsule"), Body.Shapes.SphereElems.Num() == 1 && Body.Shapes.BoxElems.Num() == 1 && Body.Shapes.SphylElems.Num() == 1);
		TestEqual(TEXT("a row of the table each, and one closing it"), Body.Table.First.Num(), 4);
		TestTrue(TEXT("its sphere first, its piece"), PieceAt(Body.Shapes, Body.Table, 0, Body.Shapes.SphereElems[0].Center) == Only);
		TestTrue(TEXT("its capsule last, its piece"), PieceAt(Body.Shapes, Body.Table, 2, FVector(0.0)) == Only);
		TestTrue(TEXT("no fourth shape"), !PieceAt(Body.Shapes, Body.Table, 3, FVector(0.0)).IsValid());
	}

	// A sphere stretched is the box round it.
	FKAggregateGeom Round;
	Round.SphereElems.Add(FKSphereElem(50.0f));
	FPieces Stretched;
	Stretched.Add(FTransform(FQuat::Identity, FVector(0.0), FVector(2.0, 1.0, 1.0)));
	const TArray<FDreamCityLotBody> Egg = Merge(ShapesOf(Round, false, nullptr), Stretched);
	if (TestEqual(TEXT("a stretched ball, one body"), Egg.Num(), 1) && TestEqual(TEXT("of a box"), Egg[0].Shapes.BoxElems.Num(), 1))
	{
		const FKBoxElem& Box = Egg[0].Shapes.BoxElems[0];
		const FVector Size = FTransform(Box.Rotation).TransformVector(FVector(Box.X, Box.Y, Box.Z)).GetAbs();
		TestTrue(TEXT("two metres by one by one"), Size.Equals(FVector(200.0, 100.0, 100.0), 0.01));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionApartTest, "DreamCity.Collision.Merge.PiecesKeptApartAreNeitherMadeOneNorLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionApartTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionMergeTests;
	using namespace DreamCity::Collision;
	const FDreamCityMeshShapes Wall = Panel();
	FKAggregateGeom Frame;
	FKBoxElem Box(100.0f, 10.0f, 150.0f);
	Box.Center = FVector(0.0, 0.0, 75.0);
	Frame.BoxElems.Add(Box);
	const FDreamCityMeshShapes Window = ShapesOf(Frame, false, nullptr);

	// Two shop fronts side by side, kept apart: two boxes, each its own piece's alone.
	FPieces Fronts;
	Fronts.Add(FTransform(FVector(0.0)));
	Fronts.Add(FTransform(FVector(400.0, 0.0, 0.0)));
	const FDreamCityMergeGroup Apart[] = { Fronts.Of(Wall, /*bApart=*/true) };
	const TArray<FDreamCityLotBody> Two = MergeLots(Apart, FTransform::Identity);
	if (TestEqual(TEXT("one body"), Two.Num(), 1) && TestEqual(TEXT("of two boxes, not made one"), Two[0].Shapes.BoxElems.Num(), 2))
	{
		TestTrue(TEXT("each standing for its piece alone"), Two[0].Table.First == TArray<int32>{ 0, 1, 2 });
	}

	// A window in a front kept apart is not left out within it, nor a window kept apart within a wall: hidden, neither takes the
	// other's collision with it.
	FPieces Front;
	Front.Add(FTransform(FVector(0.0)));
	FPieces Inside;
	Inside.Add(FTransform(FVector(0.0, 0.0, 100.0)));
	const FDreamCityMergeGroup FrontAndWindow[] = { Front.Of(Wall, /*bApart=*/true), Inside.Of(Window) };
	TestEqual(TEXT("a window in a front kept apart is kept"), MergeLots(FrontAndWindow, FTransform::Identity)[0].Shapes.BoxElems.Num(), 2);
	const FDreamCityMergeGroup WallAndPane[] = { Front.Of(Wall), Inside.Of(Window, /*bApart=*/true) };
	TestEqual(TEXT("a pane kept apart in a wall is kept"), MergeLots(WallAndPane, FTransform::Identity)[0].Shapes.BoxElems.Num(), 2);
	const FDreamCityMergeGroup Plain[] = { Front.Of(Wall), Inside.Of(Window) };
	TestEqual(TEXT("as against a window in a wall, left out"), MergeLots(Plain, FTransform::Identity)[0].Shapes.BoxElems.Num(), 1);

	TestTrue(TEXT("a front kept apart is merged all the same"), IsMerged(EDreamCityCollision::Apart) && AsMergeable(EDreamCityCollision::Apart, EDreamCityMergeable::Yes) == EDreamCityCollision::Apart);
	TestTrue(TEXT("and keeps its own where its mesh cannot be merged"), AsMergeable(EDreamCityCollision::Apart, EDreamCityMergeable::Hollow) == EDreamCityCollision::Own);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
