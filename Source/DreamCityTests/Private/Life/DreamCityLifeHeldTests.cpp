// Copyright DreamMoon. All Rights Reserved.

// A city's shops holding ground in front of their doors (occupy(Of = Shop)), settled: no two grounds overlap, none lies on a
// walk or where a door's way is kept clear, how deep each reaches from the frontage follows how wide its sidewalk is -- the
// sidewalk less its furniture and the walk, the walk half the sidewalk at least -- and what is set out either side of a door
// is settled on its own, kept or left out apart from the next side's.

#include "DreamCityConnections.h"
#include "DreamCityProject.h"
#include "DreamCitySettle.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeHeldTests
{
	const TCHAR* const Life = TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(6m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point(("door", "shop"))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}

// Cafe ground by each shop's door, as deep as the sidewalk spares beyond its furniture and a walk half the sidewalk wide,
// 2.44 m at the least; then the walk, then the furniture by the kerb.
profile Cafes(Kit = "@dreamcity/kits/Box")
{
    Section -> split(X) "[RightWalk][Road][LeftWalk]"
    Road(Size = road.width, Scalable) -> nil
    RightWalk(Size = road.sidewalk) -> split(X) "[RightCafe][RightPath][RightKerb]"
    LeftWalk(Size = road.sidewalk)  -> split(X) "[LeftKerb][LeftPath][LeftCafe]"
    RightCafe(Size = max(0, road.sidewalk - 1m - max(0.5 * road.sidewalk, 2.44m))) -> occupy(Of = Shop) Seats
    LeftCafe(Size = max(0, road.sidewalk - 1m - max(0.5 * road.sidewalk, 2.44m)))  -> occupy(Of = Shop) Seats
    RightPath(Size = 1m, Scalable) -> walk(Min = 1.5m)
    LeftPath(Size = 1m, Scalable)  -> walk(Min = 1.5m)
    RightKerb(Size = 1m) -> nil
    LeftKerb(Size = 1m)  -> nil
    Seats -> point("seat")
}

settle Held
{
    Default = 0.5m;
    zone Door      { Margin = 0.3m; }
    zone Drive     { Margin = 0.5m; }
    zone Territory { }
}
)DCG");

	const TCHAR* const City = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Life.dcg";

city Held(Seed = 9)
{
    Boundary = rect(Size = (300m, 200m));
    Settle   = Held;

    network {
        Main = line((-150m, 0m), (150m, 0m), Class = Wide);
        Side = line((40m, 0m), (40m, 100m), Class = Narrow);
        class Wide   { Width = 10m; Sidewalk = 6m; Lanes = (1, 1); Profile = Cafes; }
        class Narrow { Width = 8m;  Sidewalk = 4m; Lanes = (1, 1); Profile = Cafes; }
    }

    district Shops {
        Lots    = subdivide(Frontage = 8m .. 12m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 6m;
        Grammar = Shop;
    }
}
)DCT");

	bool Inside(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double ToEdge(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Least = FMath::Min(Least, FMath::PointDistToSegment(FVector(Point, 0.0), FVector(Ring[Index], 0.0), FVector(Ring[(Index + 1) % Ring.Num()], 0.0)));
		}
		return Least;
	}

	/** Points every 10 cm inside a ground, a centimetre or more in from its edges. */
	TArray<FVector2D> Within(const TArray<FVector2D>& Ring)
	{
		const FBox2D Box(Ring);
		TArray<FVector2D> Out;
		for (double Y = FMath::CeilToDouble(Box.Min.Y / 10.0) * 10.0; Y <= Box.Max.Y; Y += 10.0)
		{
			for (double X = FMath::CeilToDouble(Box.Min.X / 10.0) * 10.0; X <= Box.Max.X; X += 10.0)
			{
				const FVector2D Point(X, Y);
				if (Inside(Point, Ring) && ToEdge(Point, Ring) >= 1.0)
				{
					Out.Add(Point);
				}
			}
		}
		return Out;
	}

	/** How far a ground reaches across its road: its farthest from the centreline less its nearest. */
	double DepthOf(const TArray<FVector2D>& Ring, const TArray<FVector>& Centreline)
	{
		double Near = TNumericLimits<double>::Max();
		double Far = 0.0;
		for (const FVector2D& Point : Ring)
		{
			double Least = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 1 < Centreline.Num(); ++Index)
			{
				Least = FMath::Min(Least, FMath::PointDistToSegment(FVector(Point, 0.0), Centreline[Index] * FVector(1, 1, 0), Centreline[Index + 1] * FVector(1, 1, 0)));
			}
			Near = FMath::Min(Near, Least);
			Far = FMath::Max(Far, Least);
		}
		return Far - Near;
	}
}

using namespace DreamCityLifeHeldTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHeldTest, "DreamCity.Life.Occupy.EachShopHoldsGroundBesideItsDoorAndNoTwoOverlap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHeldTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Life.dcg"), Life);
	Files.Texts.Add(TEXT("Cities/Held.dct"), City);
	FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Held.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TArray<FDreamCitySettleTerritory>& Held = Built.Settled.Territories;
	int32 Grounds = 0;
	for (const FDreamCitySettleTerritory& Each : Held)
	{
		Grounds += Each.Ground.Num();
	}
	if (!TestTrue(FString::Printf(TEXT("the shops hold ground (%d occupants, %d grounds)"), Held.Num(), Grounds), Grounds > 10))
	{
		return false;
	}

	// No two overlap.
	int32 Overlaps = 0;
	for (int32 Index = 0; Index < Held.Num(); ++Index)
	{
		for (const TArray<FVector2D>& Ring : Held[Index].Ground)
		{
			for (const FVector2D& Point : Within(Ring))
			{
				for (int32 Other = 0; Other < Held.Num(); ++Other)
				{
					for (const TArray<FVector2D>& Theirs : Other == Index ? TArray<TArray<FVector2D>>() : Held[Other].Ground)
					{
						Overlaps += Inside(Point, Theirs) ? 1 : 0;
					}
				}
			}
		}
	}
	TestEqual(TEXT("no two grounds overlap"), Overlaps, 0);

	// None on a walk, nor where a door's way is kept clear.
	TArray<TArray<FVector2D>> Clear;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarWalk& Walk : Street.Output.Walks)
		{
			TArray<FVector2D>& Ring = Clear.AddDefaulted_GetRef();
			for (const FVector& Point : Walk.From)
			{
				Ring.Add(FVector2D(Point));
			}
			for (int32 Index = Walk.To.Num() - 1; Index >= 0; --Index)
			{
				Ring.Add(FVector2D(Walk.To[Index]));
			}
		}
	}
	const FDreamCityGrammarIR* Table = Compiled.Grammars.Find(TEXT("Held"));
	FDreamCitySettleInputs Inputs;
	Inputs.Rules = Table ? &Table->Settle : nullptr;
	Inputs.Classes = Compiled.Definition.Classes;
	Inputs.bKeepRight = Compiled.Definition.bKeepRight;
	for (const FDreamCitySettleZoneRule& Zone : Table ? Table->Settle.Zones : TArray<FDreamCitySettleZoneRule>())
	{
		if (Zone.Zone == EDreamCitySettleZone::Door || Zone.Zone == EDreamCitySettleZone::Drive)
		{
			Clear.Append(DreamCity::SettleZoneGround(Built.Layout, Built.Streets, Zone, Inputs));
		}
	}
	int32 OnClear = 0;
	for (const FDreamCitySettleTerritory& Each : Held)
	{
		for (const TArray<FVector2D>& Ring : Each.Ground)
		{
			for (const FVector2D& Point : Within(Ring))
			{
				for (const TArray<FVector2D>& Kept : Clear)
				{
					OnClear += Inside(Point, Kept) && ToEdge(Point, Kept) >= 1.0 ? 1 : 0;
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("walks and doors' ways to keep clear (%d)"), Clear.Num()), Clear.Num() > 10);
	TestEqual(TEXT("no ground on a walk or a door's way"), OnClear, 0);

	// Each side of each door a piece of its own to settle, its seat: kept, or left out alone.
	int32 Sides = 0;
	int32 Seats = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarTerritory& Each : Street.Output.Territories)
		{
			Sides += Each.Kind == EDreamCityTerritoryKind::Door ? 1 : 0;
		}
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			Seats += Point.Tags.Contains(TEXT("seat")) ? 1 : 0;
		}
	}
	const int32 SeatsLeft = Built.Settled.Left.FilterByPredicate([](const FDreamCitySettleLeft& Each) { return Each.Tags.Contains(TEXT("seat")); }).Num();
	TestTrue(FString::Printf(TEXT("as many pieces settled as sides of doors (%d, %d)"), Built.Settled.Pieces, Sides), Sides > 10 && Built.Settled.Pieces == Sides);
	TestEqual(FString::Printf(TEXT("each side's seat kept or left out alone (%d kept, %d left)"), Seats, SeatsLeft), Seats + SeatsLeft, Sides);

	// As deep as each sidewalk spares: 6 m less 1 m and 3 m on the main street, 4 m less 1 m and 2.44 m on the side street.
	double Deepest[2] = { 0.0, 0.0 };
	for (const FDreamCitySettleTerritory& Each : Held)
	{
		const FDreamCityConnection* Door = Built.Layout.Connections.FindByPredicate([&Each](const FDreamCityConnection& Way) { return Way.Id == Each.Owner; });
		const FDreamCitySubEdge* Road = Door ? Built.Layout.Network.SubEdges.FindByPredicate([Door](const FDreamCitySubEdge& Sub) { return Sub.Id == Door->Road; }) : nullptr;
		if (!Road)
		{
			continue;
		}
		const int32 Kind = Road->Class == TEXT("Wide") ? 0 : 1;
		for (const TArray<FVector2D>& Ring : Each.Ground)
		{
			Deepest[Kind] = FMath::Max(Deepest[Kind], DepthOf(Ring, Road->Points));
		}
	}
	TestTrue(FString::Printf(TEXT("2 m deep on the main street (%.1f cm)"), Deepest[0]), FMath::IsNearlyEqual(Deepest[0], 200.0, 2.0));
	TestTrue(FString::Printf(TEXT("56 cm on the side street (%.1f cm)"), Deepest[1]), FMath::IsNearlyEqual(Deepest[1], 56.0, 2.0));
	return true;
}

#endif
