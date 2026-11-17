// Copyright DreamMoon. All Rights Reserved.

// The lots of a block, and the land among them no lot holds, as one mesh: every corner once, every boundary once, so that
// what moves a boundary moves it for both sides. Built from rings that meet to the booleans' rounding, cleaned, joined and
// cut, it stays a partition; and the lots a city is cut into meet edge to edge, to the last bit.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityLotMesh.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotMeshTests
{
	TArray<FVector2D> Box(const double X0, const double Y0, const double X1, const double Y1)
	{
		return { FVector2D(X0, Y0), FVector2D(X1, Y0), FVector2D(X1, Y1), FVector2D(X0, Y1) };
	}

	/** Every lot edge with a lot across: that lot has the same edge, the other way, to the last bit, and names this lot back. No
	 *  corner of a lot lies inside another's edge in its block. */
	void CheckMeeting(FAutomationTestBase& Test, const TCHAR* What, const TArray<FDreamCityLot>& Lots)
	{
		TMap<FDreamCityId, int32> ById;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			ById.Add(Lots[Index].Id, Index);
		}
		int32 Shared = 0;
		int32 Unmatched = 0;
		int32 Inside = 0;
		FString First;
		for (const FDreamCityLot& Lot : Lots)
		{
			const int32 Count = Lot.Polygon.Num();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FDreamCityLotEdge& Out = Lot.Edges[Edge];
				const int32* Other = Out.Category == EDreamCityEdgeCategory::Front ? nullptr : ById.Find(Out.Neighbor);
				if (!Other)
				{
					continue;
				}
				++Shared;
				const FVector2D& A = Lot.Polygon[Edge];
				const FVector2D& B = Lot.Polygon[(Edge + 1) % Count];
				const FDreamCityLot& Across = Lots[*Other];
				bool bFound = false;
				for (int32 Theirs = 0; Theirs < Across.Polygon.Num() && !bFound; ++Theirs)
				{
					bFound = Across.Polygon[Theirs] == B && Across.Polygon[(Theirs + 1) % Across.Polygon.Num()] == A && Across.Edges[Theirs].Neighbor == Lot.Id;
				}
				if (!bFound)
				{
					++Unmatched;
					if (First.IsEmpty())
					{
						First = FString::Printf(TEXT("%s edge %d (%s) - (%s) toward %s"), *Lot.Id.ToString(), Edge, *A.ToString(), *B.ToString(), *Across.Id.ToString());
					}
				}
			}
		}
		// No corner of one lot inside the edge of another of its block.
		TMap<FDreamCityId, TArray<int32>> ByFace;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			ByFace.FindOrAdd(Lots[Index].Face).Add(Index);
		}
		for (const TPair<FDreamCityId, TArray<int32>>& Face : ByFace)
		{
			for (const int32 Index : Face.Value)
			{
				const TArray<FVector2D>& Ring = Lots[Index].Polygon;
				for (int32 Edge = 0; Edge < Ring.Num(); ++Edge)
				{
					const FVector2D& A = Ring[Edge];
					const FVector2D& B = Ring[(Edge + 1) % Ring.Num()];
					const FVector2D Along = B - A;
					const double Length = Along.Size();
					for (const int32 Other : Face.Value)
					{
						if (Other == Index)
						{
							continue;
						}
						for (const FVector2D& Corner : Lots[Other].Polygon)
						{
							const double T = FVector2D::DotProduct(Corner - A, Along) / FMath::Max(Length * Length, UE_DOUBLE_SMALL_NUMBER);
							if (T > 0.0 && T < 1.0 && FMath::Abs(FVector2D::CrossProduct(Along, Corner - A)) / FMath::Max(Length, UE_DOUBLE_SMALL_NUMBER) < FDreamCityLotMesh::Same
								&& FVector2D::Distance(Corner, A) >= FDreamCityLotMesh::Same && FVector2D::Distance(Corner, B) >= FDreamCityLotMesh::Same)
							{
								++Inside;
							}
						}
					}
				}
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: %d lots, %d edges with a lot across"), What, Lots.Num(), Shared));
		Test.TestTrue(FString::Printf(TEXT("%s: the lot across has the same edge the other way (%d not: %s)"), What, Unmatched, *First), Unmatched == 0 && Shared > 0);
		Test.TestEqual(FString::Printf(TEXT("%s: no corner inside another lot's edge"), What), Inside, 0);
	}
}

using namespace DreamCityLotMeshTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotMeshBuildTest, "DreamCity.Lots.Mesh.RingsThatMeetToTheRoundingMakeOneBoundary",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotMeshBuildTest::RunTest(const FString& Parameters)
{
	// Two lots side by side, their shared corners a millionth of a centimetre apart; and a third under both, whose corner
	// stands in the middle of the bottom edge of the pair: that edge is two, one for each lot above.
	const double Off = 1.0e-6;
	TArray<TArray<FVector2D>> Rings = {
		Box(0, 1000, 1000, 2000),
		{ FVector2D(1000 + Off, 1000 - Off), FVector2D(2000, 1000), FVector2D(2000, 2000), FVector2D(1000 - Off, 2000 + Off) },
		Box(0, 0, 2000, 1000) };
	int32 Overlaps = -1;
	const FDreamCityLotMesh Mesh = FDreamCityLotMesh::Build(Rings, { 0, 1, 2 }, &Overlaps);
	FString Why;
	TestTrue(FString::Printf(TEXT("the mesh is sound (%s)"), *Why), Mesh.IsSound(&Why));
	TestEqual(TEXT("nothing claimed twice"), Overlaps, 0);
	TestEqual(TEXT("each corner once"), Mesh.Points.Num(), 8);
	TestEqual(TEXT("the left lot and the right share their side"), Mesh.SharedLength(0, 1), 1000.0, 1e-3);
	TestEqual(TEXT("the bottom lot shares its top with both"), Mesh.SharedLength(2, 0) + Mesh.SharedLength(2, 1), 2000.0, 1e-3);
	TestEqual(TEXT("the bottom lot's top is split where the two above meet"), Mesh.Regions[2].Ring.Num(), 5);
	TestEqual(TEXT("the bottom lot has two neighbours"), Mesh.Neighbours(2).Num(), 2);

	// A ring that runs out along an edge and back loses the hair; one that comes by a corner twice keeps its larger loop and
	// gives the smaller to no lot.
	TArray<FVector2D> Hair = Box(0, 0, 1000, 1000);
	Hair.Insert(FVector2D(1500, 500), 2);
	Hair.Insert(FVector2D(1000, 500), 2);
	Hair.Insert(FVector2D(1000, 500), 4);
	const TArray<FVector2D> Eight = { FVector2D(5000, 0), FVector2D(6000, 0), FVector2D(6000, 1000), FVector2D(6200, 1100), FVector2D(6100, 1200),
		FVector2D(6000, 1000), FVector2D(5000, 1000) };
	const FDreamCityLotMesh Cleaned = FDreamCityLotMesh::Build({ Hair, Eight }, { 0, 1 });
	TestEqual(TEXT("the hair is gone"), Cleaned.RingOf(0).Num(), 5);
	TestEqual(TEXT("the larger loop keeps the lot"), Cleaned.AreaOf(1), 1000.0 * 1000.0, 1.0);
	TestTrue(TEXT("the smaller loop is land of no lot"), Cleaned.Regions.Num() == 3 && Cleaned.Regions[2].Owner == INDEX_NONE && Cleaned.AreaOf(2) > 0.0);

	// Rings that overlap are counted.
	int32 Overlapping = 0;
	FDreamCityLotMesh::Build({ Box(0, 0, 1000, 1000), Box(0, 0, 1000, 1000) }, { 0, 1 }, &Overlapping);
	TestTrue(TEXT("the same lot twice overlaps"), Overlapping > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotMeshJoinTest, "DreamCity.Lots.Mesh.TwoRegionsJoinedGoRoundBothUnlessTheyHoldAHole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotMeshJoinTest::RunTest(const FString& Parameters)
{
	FDreamCityLotMesh Mesh = FDreamCityLotMesh::Build({ Box(0, 0, 1000, 1000), Box(1000, 0, 2000, 1000), Box(3000, 0, 4000, 1000) }, { 0, 1, 2 });
	TestTrue(TEXT("two that share a side join"), Mesh.Join(0, 1));
	TestEqual(TEXT("the one goes round both"), Mesh.AreaOf(0), 2000.0 * 1000.0, 1.0);
	TestEqual(TEXT("as four corners and the two the other lot brought"), Mesh.Regions[0].Ring.Num(), 6);
	TestFalse(TEXT("the other is gone"), Mesh.IsLive(1));
	TestFalse(TEXT("two that share nothing do not"), Mesh.Join(0, 2));

	// A U round a square, and a lid on the U: together they would hold the square as a hole.
	const TArray<FVector2D> U = { FVector2D(0, 0), FVector2D(3000, 0), FVector2D(3000, 2000), FVector2D(2000, 2000), FVector2D(2000, 1000), FVector2D(1000, 1000),
		FVector2D(1000, 2000), FVector2D(0, 2000) };
	FDreamCityLotMesh Holed = FDreamCityLotMesh::Build({ U, Box(0, 2000, 3000, 3000), Box(1000, 1000, 2000, 2000) }, { 0, 1, 2 });
	FString Why;
	TestTrue(FString::Printf(TEXT("sound (%s)"), *Why), Holed.IsSound(&Why));
	TArray<int32> Ring;
	TestFalse(TEXT("a join that would hold a hole is refused"), Holed.JoinedRing(0, 1, Ring));
	TestTrue(TEXT("the square joins the U"), Holed.Join(0, 2));
	TestTrue(TEXT("and then the lid does"), Holed.Join(0, 1));
	TestEqual(TEXT("all of it"), Holed.AreaOf(0), 3000.0 * 3000.0, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotMeshCleanTest, "DreamCity.Lots.Mesh.CleaningMovesACornerForEveryRegionAtOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotMeshCleanTest::RunTest(const FString& Parameters)
{
	// Two lots whose shared side has a corner that is hardly one, and a step five millimetres long near its end.
	const TArray<FVector2D> Left = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000.02, 500), FVector2D(1000, 995), FVector2D(1000.5, 995), FVector2D(1000.5, 1000),
		FVector2D(0, 1000) };
	const TArray<FVector2D> Right = { FVector2D(1000, 0), FVector2D(2000, 0), FVector2D(2000, 1000), FVector2D(1000.5, 1000), FVector2D(1000.5, 995), FVector2D(1000, 995),
		FVector2D(1000.02, 500) };
	FDreamCityLotMesh Mesh = FDreamCityLotMesh::Build({ Left, Right }, { 0, 1 });
	Mesh.Clean(1.0, 0.05);
	FString Why;
	TestTrue(FString::Printf(TEXT("sound once cleaned (%s)"), *Why), Mesh.IsSound(&Why));
	TestEqual(TEXT("the corner that was no corner is gone from both, and the short edge is one corner"), Mesh.Regions[0].Ring.Num() + Mesh.Regions[1].Ring.Num(), 4 + 1 + 4 + 1);
	TestEqual(TEXT("they still share their whole side"), Mesh.SharedLength(0, 1), Mesh.SharedLength(1, 0), 1e-9);
	TestEqual(TEXT("and all the land"), Mesh.AreaOf(0) + Mesh.AreaOf(1), 2000.0 * 1000.0, 10.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotMeshSplitTest, "DreamCity.Lots.Mesh.ACutAcrossARegionIsCutForWhatLiesBesideItToo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotMeshSplitTest::RunTest(const FString& Parameters)
{
	FDreamCityLotMesh Mesh = FDreamCityLotMesh::Build({ Box(0, 0, 1000, 1000), Box(1000, 0, 2000, 1000) }, { 0, 1 });
	const auto CornerAt = [&Mesh](const FVector2D& Point) { return Mesh.Points.IndexOfByPredicate([&Point](const FVector2D& Each) { return Each == Point; }); };
	// The left lot's corner at (1000, 0) cut off, from a point on its bottom to one on the side it shares.
	const int32 Bottom = Mesh.InsertCorner(CornerAt(FVector2D(0, 0)), CornerAt(FVector2D(1000, 0)), FVector2D(800, 0));
	const int32 Side = Mesh.InsertCorner(CornerAt(FVector2D(1000, 0)), CornerAt(FVector2D(1000, 1000)), FVector2D(1000, 200));
	TestTrue(TEXT("the corner on the shared side is the neighbour's too"), Mesh.Regions[1].Ring.Contains(Side));
	const int32 Tip = Mesh.Split(0, Side, Bottom, INDEX_NONE);
	if (!TestTrue(TEXT("the cut makes a region"), Tip != INDEX_NONE))
	{
		return false;
	}
	FString Why;
	TestTrue(FString::Printf(TEXT("sound once cut (%s)"), *Why), Mesh.IsSound(&Why));
	TestEqual(TEXT("the tip is the triangle cut off"), Mesh.AreaOf(Tip), 200.0 * 200.0 * 0.5, 1e-6);
	TestTrue(TEXT("and land of no lot"), Mesh.Regions[Tip].Owner == INDEX_NONE);
	TestEqual(TEXT("the neighbour borders the tip and the lot"), Mesh.SharedLength(1, Tip) + Mesh.SharedLength(1, 0), 1000.0, 1e-6);
	TestEqual(TEXT("corners beside each other are refused"), Mesh.Split(0, Mesh.Regions[0].Ring[0], Mesh.Regions[0].Ring[1], INDEX_NONE), INDEX_NONE);
	TestEqual(TEXT("a line to a corner off the region is refused"), Mesh.Split(0, Bottom, CornerAt(FVector2D(2000, 0)), INDEX_NONE), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotMeshCityTest, "DreamCity.Lots.Mesh.TheLotsOfATownAndOfTheIslandMeetEdgeToEdge",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotMeshCityTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Town = DreamCityTests::RunLayout(*this, DreamCityTests::MixedInput());
	CheckMeeting(*this, TEXT("the test town"), Town.Lots);

	FString File;
	FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Island"), TEXT(".dct"), File);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
	if (City.HasErrors())
	{
		AddError(TEXT("the island does not compile"));
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	CheckMeeting(*this, TEXT("the island"), Built.Layout.Lots);
	return true;
}

#endif
