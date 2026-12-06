// Copyright DreamMoon. All Rights Reserved.

// Where a vehicle is drawn round a bend: between its front and its back, not where its way is half its length back -- round a
// bend that lies out on the bend's outside, and two turning past each other close, each on its own way, were drawn into
// each other.

#include "DreamCityLaneGraph.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTurnDrawnTests
{
	/** The radius of each turn, cm; how far apart the middles of the two turns' ways are, cm. */
	constexpr double Radius = 830.0;
	constexpr double Apart = 152.5;

	/** A lane east to a corner, a left turn round it, a lane north from it; and the same turned half round about a point
	 *  past the middle of the turn, so the two turns' middles face each other Apart across. */
	FDreamCityTraffic TwoTurns()
	{
		const FVector2D Middle(Radius * UE_HALF_SQRT_2, Radius * (1.0 - UE_HALF_SQRT_2));
		const FVector2D Out(UE_HALF_SQRT_2, -UE_HALF_SQRT_2);
		const FVector2D About = Middle + Out * Apart * 0.5;
		const auto Turned = [&About](const FVector& Point) { return FVector(2.0 * About.X - Point.X, 2.0 * About.Y - Point.Y, Point.Z); };

		FDreamCityTraffic Traffic;
		const TArray<FVector> In = { FVector(-2000.0, 0.0, 0.0), FVector(0.0, 0.0, 0.0) };
		const TArray<FVector> On = { FVector(Radius, Radius, 0.0), FVector(Radius, Radius + 2000.0, 0.0) };
		for (int32 Which = 0; Which < 2; ++Which)
		{
			const int32 From = Traffic.Lanes.Num();
			FDreamCityLane& Coming = Traffic.Lanes.AddDefaulted_GetRef();
			Coming.Width = 350.0f;
			Coming.Points = In;
			Coming.FirstMovement = Traffic.Movements.Num();
			Coming.NumMovements = 1;
			FDreamCityLane& Going = Traffic.Lanes.AddDefaulted_GetRef();
			Going.Width = 350.0f;
			Going.Points = On;
			if (Which == 1)
			{
				for (FDreamCityLane* Lane : { &Traffic.Lanes[From], &Traffic.Lanes[From + 1] })
				{
					for (FVector& Point : Lane->Points)
					{
						Point = Turned(Point);
					}
				}
			}
			FDreamCityMovement& Movement = Traffic.Movements.AddDefaulted_GetRef();
			Movement.Node = 0;
			Movement.From = From;
			Movement.To = From + 1;
			Movement.Turn = EDreamCityTurn::Left;
		}
		return Traffic;
	}

	/** How far apart two boxes standing on the ground are, cm, across the line that parts them most; less than nothing where
	 *  they overlap. */
	double Gap(const FTransform& A, const FVector2D& HalfA, const FTransform& B, const FVector2D& HalfB)
	{
		const FVector2D AxesA[] = { FVector2D(A.GetUnitAxis(EAxis::X)).GetSafeNormal(), FVector2D(A.GetUnitAxis(EAxis::Y)).GetSafeNormal() };
		const FVector2D AxesB[] = { FVector2D(B.GetUnitAxis(EAxis::X)).GetSafeNormal(), FVector2D(B.GetUnitAxis(EAxis::Y)).GetSafeNormal() };
		const FVector2D Between = FVector2D(B.GetLocation() - A.GetLocation());
		double Most = TNumericLimits<double>::Lowest();
		for (const FVector2D& Axis : { AxesA[0], AxesA[1], AxesB[0], AxesB[1] })
		{
			const double ReachA = HalfA.X * FMath::Abs(FVector2D::DotProduct(Axis, AxesA[0])) + HalfA.Y * FMath::Abs(FVector2D::DotProduct(Axis, AxesA[1]));
			const double ReachB = HalfB.X * FMath::Abs(FVector2D::DotProduct(Axis, AxesB[0])) + HalfB.Y * FMath::Abs(FVector2D::DotProduct(Axis, AxesB[1]));
			Most = FMath::Max(Most, FMath::Abs(FVector2D::DotProduct(Between, Axis)) - ReachA - ReachB);
		}
		return Most;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnDrawnTest, "DreamCity.Traffic.Sim.OnABendEachIsDrawnBetweenItsFrontAndItsBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnDrawnTest::RunTest(const FString& Parameters)
{
	FDreamCityVehicleKind Car;
	Car.Length = 500.0;
	Car.Width = 185.0;
	FDreamCityVehicleKind Small;
	Small.Length = 430.0;
	Small.Width = 180.0;
	FDreamCityTrafficSettings Settings;
	Settings.MaxVehicles = 2;
	Settings.Density = 0.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(DreamCityTurnDrawnTests::TwoTurns()), {}, { Car, Small }, Settings, 5);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const int32 Turns[] = { Graph.NumLanes(), Graph.NumLanes() + 1 };
	if (!TestTrue(TEXT("two turns"), Graph.GetTracks().IsValidIndex(Turns[1]) && Graph.GetTrack(Turns[0]).Length > 1000.0
		&& FMath::IsNearlyEqual(Graph.GetTrack(Turns[0]).Length, Graph.GetTrack(Turns[1]).Length, 0.01)))
	{
		return true;
	}

	// Each standing with its middle at its turn's: there, where the way is, the two are less than half their widths apart
	// together -- drawn there, they would overlap.
	const double Half = Graph.GetTrack(Turns[0]).Length * 0.5;
	const double Ways = FVector::Dist2D(Graph.PointAt(Turns[0], Half), Graph.PointAt(Turns[1], Half));
	TestTrue(FString::Printf(TEXT("the turns' ways %.1f cm apart at their middles, less than half the two widths: %.1f"), Ways, (Car.Width + Small.Width) * 0.5),
		Ways < (Car.Width + Small.Width) * 0.5);
	const FDreamCityVehicleKind Kinds[] = { Car, Small };
	FTransform Drawn[2];
	for (int32 Which = 0; Which < 2; ++Which)
	{
		const double Length = Kinds[Which].Length;
		const FDreamCityAgentHandle Handle = Sim.Add(Turns[Which], Half + Length * 0.5, 0.0, Which);
		const int32 Slot = Sim.GetVehicles().IsAlive(Handle) ? Handle.Index : INDEX_NONE;
		if (!TestTrue(TEXT("put down"), Slot != INDEX_NONE))
		{
			return true;
		}
		Drawn[Which] = Sim.TransformOf(Slot, 1.0);
		const FVector Front = Graph.PointAt(Turns[Which], Half + Length * 0.5);
		const FVector Rear = Graph.PointAt(Turns[Which], Half - Length * 0.5);
		const double Off = FVector::Dist2D(Drawn[Which].GetLocation(), 0.5 * (Front + Rear));
		TestTrue(FString::Printf(TEXT("the %s drawn halfway between its front and its back: %.2f cm off"), Which == 0 ? TEXT("car") : TEXT("small car"), Off), Off < 1.0);
	}

	// Drawn so, they pass clear.
	const double Clear = DreamCityTurnDrawnTests::Gap(Drawn[0], FVector2D(Car.Length, Car.Width) * 0.5, Drawn[1], FVector2D(Small.Length, Small.Width) * 0.5);
	AddInfo(FString::Printf(TEXT("ways %.1f cm apart at the turns' middles; drawn, %.1f cm clear"), Ways, Clear));
	TestTrue(FString::Printf(TEXT("drawn clear of each other: %.1f cm"), Clear), Clear > 0.0);
	return true;
}

#endif
