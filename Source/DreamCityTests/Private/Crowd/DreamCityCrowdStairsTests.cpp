// Copyright DreamMoon. All Rights Reserved.

// Two people on a stair of 30 degrees, as laid out by hand -- a flat walkway, the stair, a flat walkway -- going the same way
// up it, one catching the other up, and coming at each other on it: their bodies never stand in each other across the ground,
// as they stand upright, whatever their distance along the slope says. And the same on the flat, to tell a slope's doing from
// the crowd's.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTraffic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdStairsTests
{
	constexpr double Step = 1.0 / 30.0;

	/** How long each flat walkway is, and the stair's length across the ground, cm. */
	constexpr double Flat = 1000.0;
	constexpr double Run = 1200.0;

	/** A flat walkway, a stair rising at Degrees -- 0 for none -- and a flat walkway at its top, 2.5 m wide; the stair the second. */
	FDreamCityTraffic StairOf(const double Degrees)
	{
		const double Rise = Run * FMath::Tan(FMath::DegreesToRadians(Degrees));
		FDreamCityTraffic Traffic;
		Traffic.WalkNodes = { FVector(0.0, 0.0, 0.0), FVector(Flat, 0.0, 0.0), FVector(Flat + Run, 0.0, Rise), FVector(Flat * 2.0 + Run, 0.0, Rise) };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FDreamCityWalkway& Way = Traffic.Walkways.AddDefaulted_GetRef();
			Way.Id = FDreamCityId(EDreamCityIdKind::Lane, 1000 + Index);
			Way.SubEdge = FDreamCityId(EDreamCityIdKind::Edge, 900);
			Way.Kind = EDreamCityWalkwayKind::Sidewalk;
			Way.Start = Index;
			Way.End = Index + 1;
			Way.Width = 250.0f;
			// The stair in steps of a metre across the ground, each rising as the slope does.
			const FVector From = Traffic.WalkNodes[Index];
			const FVector To = Traffic.WalkNodes[Index + 1];
			const int32 Pieces = Index == 1 ? FMath::CeilToInt32(Run / 100.0) : 1;
			for (int32 Piece = 0; Piece <= Pieces; ++Piece)
			{
				Way.Points.Add(FMath::Lerp(From, To, static_cast<double>(Piece) / Pieces));
			}
		}
		return Traffic;
	}

	/** People on a stair, and nobody of the crowd's own. */
	struct FScene
	{
		FDreamCityTraffic Traffic;
		TSharedRef<const FDreamCityWalkGraph> Walks;
		TSharedRef<const FDreamCityLaneGraph> Lanes;
		TSharedPtr<const FDreamCityCrossings> Crossings;
		FDreamCityCrowdSim Crowd;

		static FDreamCityCrowdSettings Settings()
		{
			FDreamCityCrowdSettings Out;
			Out.MaxPeople = 0;
			Out.Density = 0.0;
			Out.SpawnRadius = 15000.0;
			Out.DespawnRadius = 1.0e6;
			Out.ViewDistance = 20000.0;
			return Out;
		}

		FScene(const double Degrees, const uint64 Seed)
			: Traffic(StairOf(Degrees))
			, Walks(MakeShared<const FDreamCityWalkGraph>(Traffic))
			, Lanes(MakeShared<const FDreamCityLaneGraph>(Traffic))
			, Crossings(MakeShared<const FDreamCityCrossings>(Traffic, *Lanes, *Walks))
			, Crowd(Walks, Crossings, {}, Settings(), Seed)
		{
		}

		TArray<FDreamCityViewer> Viewers() const
		{
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(Flat + Run * 0.5, -1500.0, 800.0);
			Viewer.Forward = FVector(0.0, 1.0, 0.0);
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
			return { Viewer };
		}
	};

	/** Of two people over many rounds: how often they stood in each other across the ground, and how near they came, across
	 *  the ground and along the way, less what their bodies take. */
	struct FMet
	{
		int32 Rounds = 0;
		int32 Into = 0;
		double Nearest = TNumericLimits<double>::Max();
		double NearestAlong = TNumericLimits<double>::Max();
	};

	/** Two people on the stair, Ahead of whom Behind comes Gap cm along the way, going the same way up it -- or, bMeeting, one
	 *  at each end of it coming at the other -- for Seconds, both on the stair. */
	void Walk(const double Degrees, const bool bMeeting, FMet& Met)
	{
		for (uint64 Seed = 1; Seed <= 24; ++Seed)
		{
			FScene Scene(Degrees, Seed);
			FDreamCityCrowdSim& Crowd = Scene.Crowd;
			const int32 Stair = 1;
			const double Length = Crowd.GetWalks().GetEdges()[Stair].Length;
			FDreamCityPersonPlace First;
			First.Edge = Stair;
			First.bForward = true;
			FDreamCityPersonPlace Second = First;
			if (bMeeting)
			{
				First.Distance = 50.0;
				Second.Distance = Length - 50.0;
				Second.bForward = false;
			}
			else
			{
				// Whoever is the quicker of the two by their seed catches up or draws away: one behind the other by a body and a half.
				First.Distance = 300.0;
				Second.Distance = 210.0;
			}
			const FDreamCityAgentHandle A = Crowd.Add(First);
			const FDreamCityAgentHandle B = Crowd.Add(Second);
			// Each going to the far end of the way they face: over the stair and on.
			Crowd.SetGoal(A, 2, Crowd.GetWalks().GetEdges()[2].Length - 100.0);
			Crowd.SetGoal(B, bMeeting ? 0 : 2, bMeeting ? 100.0 : Crowd.GetWalks().GetEdges()[2].Length - 100.0);
			const TArray<FDreamCityViewer> Viewers = Scene.Viewers();
			for (int32 Round = 0; Round < 30 * 20; ++Round)
			{
				Crowd.Step(Step, Viewers, nullptr);
				const FDreamCityPerson* PA = Crowd.GetPeople().Find(A);
				const FDreamCityPerson* PB = Crowd.GetPeople().Find(B);
				if (!PA || !PB)
				{
					break;
				}
				if (PA->Place.Edge != Stair || PB->Place.Edge != Stair)
				{
					continue;
				}
				const double Both = Crowd.GetKinds()[PA->Kind].Radius + Crowd.GetKinds()[PB->Kind].Radius;
				const double Across = FVector::Dist2D(Crowd.LocationOf(PA->Place), Crowd.LocationOf(PB->Place)) - Both;
				const double Along = FVector::Dist(Crowd.LocationOf(PA->Place), Crowd.LocationOf(PB->Place)) - Both;
				++Met.Rounds;
				Met.Into += Across < -2.0 ? 1 : 0;
				Met.Nearest = FMath::Min(Met.Nearest, Across);
				Met.NearestAlong = FMath::Min(Met.NearestAlong, Along);
			}
		}
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdStairsTest, "DreamCity.Crowd.Sim.TwoOnAStairNeverStandInEachOtherAcrossTheGround",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdStairsTest::RunTest(const FString& Parameters)
	{
		const FDreamCityWalkGraph Probe(StairOf(30.0));
		if (!TestTrue(TEXT("three walkways, the stair the second"), Probe.GetEdges().Num() == 3))
		{
			return false;
		}
		const double Slope = FMath::RadiansToDegrees(FMath::Atan2(Probe.GetEdges()[1].Points.Last().Z - Probe.GetEdges()[1].Points[0].Z,
			FVector::Dist2D(Probe.GetEdges()[1].Points.Last(), Probe.GetEdges()[1].Points[0])));
		AddInfo(FString::Printf(TEXT("the stair: %.0f cm along it, %.1f degrees"), Probe.GetEdges()[1].Length, Slope));
		for (const bool bMeeting : { false, true })
		{
			FMet Stair;
			FMet Level;
			Walk(30.0, bMeeting, Stair);
			Walk(0.0, bMeeting, Level);
			const TCHAR* const How = bMeeting ? TEXT("coming at each other") : TEXT("going the same way");
			AddInfo(FString::Printf(TEXT("%s: on the stair %d rounds, %d standing in each other, the nearest %.1f cm across the ground (%.1f along the slope); on the flat %d rounds, %d, the nearest %.1f cm"),
				How, Stair.Rounds, Stair.Into, Stair.Nearest, Stair.NearestAlong, Level.Rounds, Level.Into, Level.Nearest));
			TestTrue(FString::Printf(TEXT("%s: both on the stair a while"), How), Stair.Rounds > 30 * 24);
			TestEqual(FString::Printf(TEXT("%s on the stair: never standing in each other across the ground"), How), Stair.Into, 0);
			TestEqual(FString::Printf(TEXT("%s on the flat: never either"), How), Level.Into, 0);
		}
		return true;
	}
}

#endif
