// Copyright DreamMoon. All Rights Reserved.

// How a group's pieces collide where their slots say nothing (Kits.md, How a piece collides), the first rule that holds; and
// what of a mesh merging reads: its simple shapes, a convex one as its box where it fills enough of it, or why it cannot be.

#include "DreamCityCollision.h"
#include "DreamCityData.h"
#include "DreamCityLotCollision.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionModeTest, "DreamCity.Collision.Mode.WhereASlotSaysNothingWhereThePieceStandsSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionModeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Collision;
	// A lot's piece and a street's alike: merged into its lot's bodies, or its stretch of road's.
	FDreamCityInstanceGroup Plain;
	TestTrue(TEXT("a piece that stands still is merged"), ModeOf(Plain, false) == EDreamCityCollision::Merged);
	TestTrue(TEXT("a piece that moves has its own"), ModeOf(Plain, true) == EDreamCityCollision::Own);

	FDreamCityInstanceGroup Night;
	Night.Shown = EDreamCityShown::Night;
	TestTrue(TEXT("one drawn by night alone has its own"), ModeOf(Night, false) == EDreamCityCollision::Own);

	FDreamCityInstanceGroup Said;
	Said.Collision = EDreamCityCollision::None;
	TestTrue(TEXT("what its slot says"), ModeOf(Said, false) == EDreamCityCollision::None);
	Said.Collision = EDreamCityCollision::Own;
	TestTrue(TEXT("its own, as its slot says"), ModeOf(Said, false) == EDreamCityCollision::Own);
	Said.Collision = EDreamCityCollision::Merged;
	TestTrue(TEXT("a piece that moves has its own whatever its slot says"), ModeOf(Said, true) == EDreamCityCollision::Own);
	Said.Shown = EDreamCityShown::Day;
	TestTrue(TEXT("one drawn by day alone its slot says is merged, merged"), ModeOf(Said, false) == EDreamCityCollision::Merged);

	FDreamCityInstanceGroup Decal;
	Decal.bDecal = true;
	Decal.Collision = EDreamCityCollision::Own;
	TestTrue(TEXT("nothing collides with a decal, whatever its slot says"), ModeOf(Decal, true) == EDreamCityCollision::None);

	TestTrue(TEXT("a mesh that can be merged is"), AsMergeable(EDreamCityCollision::Merged, EDreamCityMergeable::Yes) == EDreamCityCollision::Merged);
	TestTrue(TEXT("one of triangles keeps its own"), AsMergeable(EDreamCityCollision::Merged, EDreamCityMergeable::Triangles) == EDreamCityCollision::Own);
	TestTrue(TEXT("one too hollow keeps its own"), AsMergeable(EDreamCityCollision::Merged, EDreamCityMergeable::Hollow) == EDreamCityCollision::Own);
	TestTrue(TEXT("one with nothing to collide with collides with nothing"), AsMergeable(EDreamCityCollision::Merged, EDreamCityMergeable::Nothing) == EDreamCityCollision::None);
	TestTrue(TEXT("a piece not to be merged is as it was"), AsMergeable(EDreamCityCollision::Own, EDreamCityMergeable::Nothing) == EDreamCityCollision::Own);
	return true;
}

namespace DreamCityCollisionModeTests
{
	/** A convex shape of these corners and triangles. */
	FKConvexElem Convex(TArray<FVector> Corners, TArray<int32> Triangles)
	{
		FKConvexElem Out;
		Out.VertexData = MoveTemp(Corners);
		Out.IndexData = MoveTemp(Triangles);
		Out.UpdateElemBox();
		return Out;
	}

	/** A cube, Size a side, from the origin up. */
	FKConvexElem Cube(const double Size)
	{
		TArray<FVector> Corners;
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			Corners.Add(FVector((Corner & 1) ? Size : 0.0, (Corner & 2) ? Size : 0.0, (Corner & 4) ? Size : 0.0));
		}
		return Convex(MoveTemp(Corners), { 0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3 });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionShapesOfTest, "DreamCity.Collision.Mode.AMeshIsMergedAsItsSimpleShapesOrNotAtAll",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionShapesOfTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Collision;
	using namespace DreamCityCollisionModeTests;
	FKAggregateGeom Simple;
	Simple.BoxElems.Add(FKBoxElem(400.0f, 20.0f, 400.0f));
	Simple.SphereElems.Add(FKSphereElem(30.0f));
	Simple.SphylElems.Add(FKSphylElem(10.0f, 100.0f));
	Simple.ConvexElems.Add(Cube(100.0));
	const FDreamCityMeshShapes Read = ShapesOf(Simple, false, nullptr);
	TestTrue(TEXT("a mesh of simple shapes can be merged"), Read.Mergeable == EDreamCityMergeable::Yes);
	TestEqual(TEXT("its box, and its convex cube as a box"), Read.Shapes.BoxElems.Num(), 2);
	TestEqual(TEXT("its sphere"), Read.Shapes.SphereElems.Num(), 1);
	TestEqual(TEXT("its capsule"), Read.Shapes.SphylElems.Num(), 1);
	TestEqual(TEXT("no convex shape is kept"), Read.Shapes.ConvexElems.Num(), 0);
	if (Read.Shapes.BoxElems.Num() == 2)
	{
		const FKBoxElem& Cubed = Read.Shapes.BoxElems[1];
		TestTrue(TEXT("the cube's box where the cube is"), Cubed.Center.Equals(FVector(50.0), 1e-3) && FMath::IsNearlyEqual(Cubed.X, 100.0f, 1e-3f) && FMath::IsNearlyEqual(Cubed.Z, 100.0f, 1e-3f));
	}

	FKAggregateGeom Hollow;
	Hollow.ConvexElems.Add(Convex({ FVector(0.0), FVector(100.0, 0.0, 0.0), FVector(0.0, 100.0, 0.0), FVector(0.0, 0.0, 100.0) }, { 0, 1, 2, 0, 1, 3, 0, 2, 3, 1, 2, 3 }));
	TestTrue(TEXT("a corner of a box, a sixth of it, is too hollow to stand as it"), ShapesOf(Hollow, false, nullptr).Mergeable == EDreamCityMergeable::Hollow);

	TestTrue(TEXT("a mesh that collides as its triangles do cannot be merged"), ShapesOf(Simple, true, nullptr).Mergeable == EDreamCityMergeable::Triangles);
	TestTrue(TEXT("a mesh of no shapes has nothing to merge"), ShapesOf(FKAggregateGeom(), false, nullptr).Mergeable == EDreamCityMergeable::Nothing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionCacheTest, "DreamCity.Collision.Mode.WhatTheCacheGivesStaysWhereItIsAsMoreIsRead",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionCacheTest::RunTest(const FString& Parameters)
{
	// The engine's cube first, then hundreds of other meshes after it: what was given for the cube is where it was, as it was --
	// what the groups to merge hold to while more meshes are read for the rest.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, DreamCity::BoxMesh);
	if (!TestNotNull(TEXT("the engine's cube"), Cube))
	{
		return false;
	}
	DreamCity::Collision::FMeshShapesCache Cache;
	const FDreamCityMeshShapes& First = Cache.Of(*Cube, {});
	const FDreamCityMeshShapes* Where = &First;
	const int32 Boxes = First.Shapes.BoxElems.Num();
	TArray<UStaticMesh*> Others;
	for (int32 Index = 0; Index < 300; ++Index)
	{
		UStaticMesh* Other = NewObject<UStaticMesh>(GetTransientPackage());
		Others.Add(Other);
		Cache.Of(*Other, {});
	}
	TestTrue(TEXT("the cube's as it was, where it was"), &Cache.Of(*Cube, {}) == Where && Where->Shapes.BoxElems.Num() == Boxes && Where->Mergeable == EDreamCityMergeable::Yes);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
