// Copyright DreamMoon. All Rights Reserved.

// A lot reshaped by hand: grown on the outline drawn, as itself -- its identity and its grammar kept, its edges along the
// street still its front -- the lot beside it giving way: trimmed where the outline reaches into it, or gone where it takes
// all of it, and said.

#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotReshapeTests
{
	using namespace DreamCityTests;

	double Area(const TConstArrayView<FVector2D> Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Sum += Ring[Index] ^ Ring[(Index + 1) % Ring.Num()];
		}
		return FMath::Abs(Sum) * 0.5;
	}

	/** The convex hull of the points, counter-clockwise. */
	TArray<FVector2D> Hull(TArray<FVector2D> Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		TArray<FVector2D> Out;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Start = Out.Num();
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& P = Pass == 0 ? Points[Index] : Points[Points.Num() - 1 - Index];
				while (Out.Num() >= Start + 2 && ((Out.Last() - Out.Last(1)) ^ (P - Out.Last(1))) <= 0.0)
				{
					Out.Pop();
				}
				Out.Add(P);
			}
			Out.Pop();
		}
		return Out;
	}

	bool Inside(const TConstArrayView<FVector2D> Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			if ((Ring[Index].Y > Point.Y) != (Ring[Previous].Y > Point.Y)
				&& Point.X < (Ring[Previous].X - Ring[Index].X) * (Point.Y - Ring[Index].Y) / (Ring[Previous].Y - Ring[Index].Y) + Ring[Index].X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	const FDreamCityLot* Find(const FDreamCityBuiltCity& Built, const FDreamCityId& Id)
	{
		return Built.Layout.Lots.FindByPredicate([&Id](const FDreamCityLot& Each) { return Each.Id == Id; });
	}
}

using namespace DreamCityLotReshapeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotReshapeTest, "DreamCity.City.Overrides.AReshapedLotIsGrownOnItsOutlineAndItsNeighbourGivesWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotReshapeTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	// Two lots side by side on a street: the first with a front, and its neighbour across a side.
	const FDreamCityLot* First = nullptr;
	const FDreamCityLot* Beside = nullptr;
	for (const FDreamCityLot& Lot : Plain.Layout.Lots)
	{
		const bool bFront = Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; });
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			const FDreamCityLot* Other = Edge.Neighbor.IsValid() ? Find(Plain, Edge.Neighbor) : nullptr;
			if (!First && bFront && Other && Other->Polygon.Num() == 4 && Lot.Polygon.Num() == 4 && !Lot.Grammar.IsNone())
			{
				First = &Lot;
				Beside = Other;
			}
		}
	}
	if (!TestTrue(TEXT("two quadrilateral lots side by side"), First && Beside))
	{
		return false;
	}

	// The first takes all of its neighbour: the hull of the two.
	TArray<FVector2D> Both = First->Polygon;
	Both.Append(Beside->Polygon);
	const TArray<FVector2D> Merged = Hull(Both);
	const TStrongObjectPtr<UDreamCityOverrides> Overrides(NewObject<UDreamCityOverrides>());
	Overrides->FindOrAddLot(First->Id).Outline = Merged;
	const FDreamCityBuiltCity Joined = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	const FDreamCityLot* Grown = Find(Joined, First->Id);
	if (!TestNotNull(TEXT("the reshaped lot, as itself"), Grown))
	{
		return false;
	}
	TestEqual(TEXT("on its outline"), Area(Grown->Polygon), Area(Merged), 1.0);
	TestEqual(TEXT("its grammar kept"), Grown->Grammar, First->Grammar);
	TestTrue(TEXT("its edge along the street still its front"), Grown->Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; }));
	TestNull(TEXT("the neighbour gone"), Find(Joined, Beside->Id));
	TestTrue(TEXT("and said"), Joined.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT6006"); }));
	const int32 Index = Joined.Layout.Lots.IndexOfByPredicate([&First](const FDreamCityLot& Each) { return Each.Id == First->Id; });
	TestTrue(TEXT("a building grown on it"), Joined.Buildings.IsValidIndex(Index) && !Joined.Buildings[Index].Instances.IsEmpty());
	int32 Moved = 0;
	for (const FDreamCityLot& Lot : Plain.Layout.Lots)
	{
		const FDreamCityLot* Again = Lot.Id == First->Id || Lot.Id == Beside->Id ? nullptr : Find(Joined, Lot.Id);
		Moved += Again && Again->Polygon != Lot.Polygon ? 1 : 0;
	}
	TestEqual(TEXT("no other lot moved"), Moved, 0);

	// Its side pushed 2 m into its neighbour: the neighbour trimmed, as itself, and the two apart.
	TArray<FVector2D> Pushed = First->Polygon;
	const FVector2D Into = (FVector2D(Beside->Polygon[0] + Beside->Polygon[1] + Beside->Polygon[2] + Beside->Polygon[3]) * 0.25
		- FVector2D(First->Polygon[0] + First->Polygon[1] + First->Polygon[2] + First->Polygon[3]) * 0.25).GetSafeNormal();
	for (FVector2D& Corner : Pushed)
	{
		// The corners on the shared side, those nearest the neighbour.
		if (Beside->Polygon.ContainsByPredicate([&Corner](const FVector2D& Each) { return FVector2D::Distance(Each, Corner) < 10.0; }))
		{
			Corner += Into * 200.0;
		}
	}
	Overrides->FindOrAddLot(First->Id).Outline = Pushed;
	const FDreamCityBuiltCity Trimmed = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	const FDreamCityLot* Gave = Find(Trimmed, Beside->Id);
	const FDreamCityLot* Took = Find(Trimmed, First->Id);
	if (TestTrue(TEXT("both lots, as themselves"), Gave && Took))
	{
		TestTrue(FString::Printf(TEXT("the neighbour smaller (%.0f m2 of %.0f m2)"), Area(Gave->Polygon) / 1e4, Area(Beside->Polygon) / 1e4), Area(Gave->Polygon) < Area(Beside->Polygon) - 1e4);
		int32 Overlap = 0;
		for (const FVector2D& Corner : Gave->Polygon)
		{
			// A corner of the neighbour well inside the reshaped lot.
			const FVector2D Middle = (Corner * 0.9 + FVector2D(Gave->Polygon[0] + Gave->Polygon[1] + Gave->Polygon[2]) / 3.0 * 0.1);
			Overlap += Inside(Took->Polygon, Middle) ? 1 : 0;
		}
		TestEqual(TEXT("the two apart"), Overlap, 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
