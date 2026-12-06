// Copyright DreamMoon. All Rights Reserved.

// What a Chaos vehicle's steering is given for its front wheels to be turned as its driver asks, with no vehicle made: turned
// on by the engine's own function, share and angles, they come to what was asked, or as far as they turn; the same to either
// side, no step asked making a jump; as worked out by hand; by its curve as the engine samples it, which is not the curve
// where it bends between two samples; and what cannot be worked out given as it is, or no number as none, and why.

#include "ChaosWheeledVehicleMovementComponent.h"
#include "DreamCityChaosSteering.h"
#include "Misc/AutomationTest.h"
#include "SteeringSystem.h"
#include "VehicleUtility.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityChaosSteeringTests
{
	using EWhy = DreamCity::Traffic::ChaosSteering::EWhy;
	using FSteering = DreamCity::Traffic::ChaosSteering::FSteering;
	using FWheel = DreamCity::Traffic::ChaosSteering::FWheel;

	FWheel Wheel(const bool bSteered, const float Most, const double X, const double Y)
	{
		FWheel Made;
		Made.bSteered = bSteered;
		Made.Most = Most;
		Made.At = FVector(X, Y, 0.0);
		return Made;
	}

	/** A car as set: as a Chaos vehicle is at first but for its input, linear unless it is set. */
	struct FCar
	{
		FVehicleInputRateConfig Input;
		FVehicleSteeringConfig Steering;
		TArray<FWheel> Wheels = { Wheel(true, 35.0f, 145.0, -77.0), Wheel(true, 35.0f, 145.0, 77.0), Wheel(false, 0.0f, -145.0, -77.0), Wheel(false, 0.0f, -145.0, 77.0) };
		double Full = 35.0;

		FSteering Make() const
		{
			return FSteering(Input, Steering, Wheels, Full);
		}

		/** Its curve of shares by speed, mph, made of these alone. */
		void SetCurve(const TConstArrayView<FVector2f> Keys)
		{
			FRichCurve* Curve = Steering.SteeringCurve.GetRichCurve();
			Curve->Reset();
			for (const FVector2f& Key : Keys)
			{
				Curve->AddKey(Key.X, Key.Y);
			}
		}

		/** The mean of its front wheels' angles, given Given and done rising to it, going at Speed: all of it the engine's. */
		double Turned(const float Given, const double Speed) const
		{
			FVehicleInputRateConfig Function = Input;
			FVehicleSteeringConfig Config = Steering;
			Chaos::FSimpleSteeringSim Sim(&Config.GetPhysicsSteeringConfig(FVector2D(290.0, 154.0)));
			const float Part = Function.CalcControlFunction(FMath::Clamp(Given, -1.0f, 1.0f)) * Sim.GetSteeringFromVelocity(Chaos::CmSToMPH(float(Speed)));
			return 0.5 * (Sim.GetSteeringAngle(Part, Wheels[0].Most, float(Wheels[0].At.Y)) + Sim.GetSteeringAngle(Part, Wheels[1].Most, float(Wheels[1].At.Y)));
		}
	};

	/** What is given, where it is to be worked out. */
	float Give(FAutomationTestBase& Test, const FSteering& Steering, const float Asked, const double Speed)
	{
		EWhy Why = EWhy::None;
		const float Given = Steering.Give(Asked, Speed, Why);
		if (Why != EWhy::None)
		{
			Test.AddError(FString::Printf(TEXT("asked %.3f at %.1f cm/s, not worked out: %s"), Asked, Speed, DreamCity::Traffic::ChaosSteering::Say(Why)));
		}
		return Given;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosSteeringAskedTest, "DreamCity.Traffic.Chaos.Steering.WhatIsAskedIsWhatTheWheelsAreTurnedTo",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityChaosSteeringAskedTest::RunTest(const FString& Parameters)
	{
		int32 NumReached = 0;
		int32 NumHeld = 0;
		// A custom function with no curve is taken as linear.
		for (const EInputFunctionType Function : { EInputFunctionType::LinearFunction, EInputFunctionType::SquaredFunction, EInputFunctionType::CustomCurve })
		{
			// 0: both wheels alike, with no ratio.
			for (const float Ratio : { 0.0f, 0.5f, 0.7f, 1.2f })
			{
				for (const FVector2f& Most : { FVector2f(35.0f, 35.0f), FVector2f(45.0f, 45.0f), FVector2f(30.0f, 40.0f) })
				{
					FCar Car;
					Car.Input.InputCurveFunction = Function;
					Car.Steering.SteeringType = Ratio > 0.0f ? ESteeringType::AngleRatio : ESteeringType::SingleAngle;
					Car.Steering.AngleRatio = Ratio;
					Car.Wheels[0].Most = Most.X;
					Car.Wheels[1].Most = Most.Y;
					const FSteering Steering = Car.Make();
					for (const double Speed : { -300.0, 0.0, 400.0, 850.0, 1300.0, 3000.0, 6000.0 })
					{
						for (const float Size : { 0.02f, 0.1f, 0.5f, 1.0f })
						{
							for (const float Asked : { Size, -Size })
							{
								const float Given = Give(*this, Steering, Asked, Speed);
								const double Turned = Car.Turned(Given, Speed);
								const double Wanted = Asked * Car.Full;
								const double Furthest = Car.Turned(Asked > 0.0f ? 1.0f : -1.0f, Speed);
								const FString What = FString::Printf(TEXT("function %d, ratio %.1f, %.0f and %.0f degrees, %.0f cm/s, asked %+.2f: given %+.6f, turned %.5f of %.5f, %.5f at most"),
									int32(Function), Ratio, Most.X, Most.Y, Speed, Asked, Given, Turned, Wanted, Furthest);
								if (FMath::Abs(Wanted) >= FMath::Abs(Furthest))
								{
									++NumHeld;
									if (FMath::Abs(Given) != 1.0f || (Given > 0.0f) != (Asked > 0.0f))
									{
										AddError(What + TEXT(": not all of it"));
									}
								}
								else
								{
									++NumReached;
									if (FMath::Abs(Turned - Wanted) > 0.01)
									{
										AddError(What);
									}
								}
							}
						}
					}
				}
			}
		}
		TestEqual(TEXT("so many of them looked at"), NumReached + NumHeld, 3 * 4 * 3 * 7 * 4 * 2);
		TestTrue(FString::Printf(TEXT("%d turned as far as asked, and %d as far as they turn"), NumReached, NumHeld), NumReached > 0 && NumHeld > 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosSteeringEvenTest, "DreamCity.Traffic.Chaos.Steering.ItIsTheSameToEitherSideAndNoAskedStepJumps",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityChaosSteeringEvenTest::RunTest(const FString& Parameters)
	{
		for (const EInputFunctionType Function : { EInputFunctionType::LinearFunction, EInputFunctionType::SquaredFunction })
		{
			FCar Car;
			Car.Input.InputCurveFunction = Function;
			const FSteering Steering = Car.Make();
			for (const double Speed : { 0.0, 850.0, 3000.0 })
			{
				TestEqual(FString::Printf(TEXT("function %d, %.0f cm/s: asked none, given none"), int32(Function), Speed), Give(*this, Steering, 0.0f, Speed), 0.0f, 0.0f);
				TestEqual(TEXT("nor for none to the left"), Give(*this, Steering, -0.0f, Speed), 0.0f, 0.0f);
				bool bEven = true;
				bool bRising = true;
				double Widest = 0.0;
				bool bHeld = false;
				for (int32 Step = -999; Step <= 1000; ++Step)
				{
					const float Asked = Step / 1000.0f;
					const float Given = Give(*this, Steering, Asked, Speed);
					const float Before = Give(*this, Steering, (Step - 1) / 1000.0f, Speed);
					bEven &= Give(*this, Steering, -Asked, Speed) == -Given;
					bRising &= Given >= Before;
					bHeld |= Given == 1.0f;
					Widest = FMath::Max(Widest, FMath::Abs(Car.Turned(Given, Speed) - Car.Turned(Before, Speed)));
				}
				const FString What = FString::Printf(TEXT("function %d, %.0f cm/s"), int32(Function), Speed);
				TestTrue(What + TEXT(": the same to either side"), bEven);
				TestTrue(What + TEXT(": more asked is never less given"), bRising);
				TestTrue(What + TEXT(": all of it given, in the end"), bHeld);
				TestTrue(FString::Printf(TEXT("%s: a step of a thousandth asked turns them by %.5f degrees at most"), *What, Widest), Widest <= 0.001 * Car.Full + 0.01);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosSteeringByHandTest, "DreamCity.Traffic.Chaos.Steering.TheWheelsAreHeldToWhatTheSpeedAllows",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityChaosSteeringByHandTest::RunTest(const FString& Parameters)
	{
		// All of these worked out by hand, none by the code.
		TestEqual(TEXT("a metre a second, mph"), Chaos::CmSToMPH(100.0f), 2.23694185f, 0.000001f);
		FCar Car;
		Car.Input.InputCurveFunction = EInputFunctionType::SquaredFunction;
		const FSteering Squared = Car.Make();
		// Both wheels' mean at full is 35 * (1 + 0.7) / 2 = 29.75 degrees. Standing or going backwards, all of it.
		TestEqual(TEXT("3.5 degrees, standing: the root of 3.5 / 29.75"), Give(*this, Squared, 0.1f, 0.0), 0.3429972f, 0.00001f);
		TestEqual(TEXT("and going backwards"), Give(*this, Squared, 0.1f, -500.0), 0.3429972f, 0.00001f);
		// At 4 m/s, 8.947767 mph, 1 - 0.01 * 8.947767 = 0.910522 of it: 27.08804 degrees.
		TestEqual(TEXT("3.5 degrees at 4 m/s: the root of 3.5 / 27.08804"), Give(*this, Squared, 0.1f, 400.0), 0.3594556f, 0.00001f);
		TestEqual(TEXT("17.5 to the left"), Give(*this, Squared, -0.5f, 400.0), -0.8037671f, 0.00001f);
		TestEqual(TEXT("35 is more than that: all of it"), Give(*this, Squared, 1.0f, 400.0), 1.0f, 0.0f);
		TestEqual(TEXT("to the left too"), Give(*this, Squared, -1.0f, 400.0), -1.0f, 0.0f);
		// At 13 m/s, 29.080244 mph, 0.8 - 0.01 * 9.080244 = 0.709198 of it: 21.09863 degrees.
		TestEqual(TEXT("7 degrees at 13 m/s: the root of 7 / 21.09863"), Give(*this, Squared, 0.2f, 1300.0), 0.5759992f, 0.00001f);

		// Linear, both wheels alike, 45 degrees: 40.97350 at 4 m/s.
		Car = FCar();
		Car.Steering.SteeringType = ESteeringType::SingleAngle;
		Car.Wheels[0].Most = Car.Wheels[1].Most = 45.0f;
		TestEqual(TEXT("7 degrees, linear, both alike, 45 degrees: 7 / 40.97350"), Give(*this, Car.Make(), 0.2f, 400.0), 0.1708421f, 0.00001f);

		// 30 degrees on the left and 40 on the right, the other's by a half: (40 + 15) / 2 to the right, (30 + 20) / 2 to the left.
		Car = FCar();
		Car.Steering.AngleRatio = 0.5f;
		Car.Wheels[0].Most = 30.0f;
		Car.Wheels[1].Most = 40.0f;
		TestEqual(TEXT("7 degrees to the right: 7 / 27.5"), Give(*this, Car.Make(), 0.2f, 0.0), 0.2545455f, 0.00001f);
		TestEqual(TEXT("to the left: 7 / 25"), Give(*this, Car.Make(), -0.2f, 0.0), -0.28f, 0.00001f);

		// What is asked is of the full angle the driver steers by, whatever the wheels'.
		Car.Full = 50.0;
		TestEqual(TEXT("10 degrees of 50 to the right: 10 / 27.5"), Give(*this, Car.Make(), 0.2f, 0.0), 0.3636364f, 0.00001f);
		return true;
	}

	/** A share by speed, mph, as the engine's source has it, written again here: its curve sampled each twentieth of the way to
	 *  its last key, over the most of it, and straight between two samples. */
	float SampledShare(const FRichCurve& Curve, const float Most, const float Mph)
	{
		TArray<FVector2f> Samples;
		const float Last = Curve.GetLastKey().Time;
		for (float X = 0.0f; X <= Last; X += Last / 20.0f)
		{
			Samples.Emplace(X, Curve.Eval(X) / Most);
		}
		if (Mph <= Samples[0].X)
		{
			return Samples[0].Y;
		}
		if (Mph >= Samples.Last().X)
		{
			return Samples.Last().Y;
		}
		const float Step = (Samples.Last().X - Samples[0].X) / (Samples.Num() - 1);
		const int32 Index = FMath::Min(int32(Mph / Step), Samples.Num() - 2);
		const float Along = (Mph - Samples[Index].X) / Step;
		return Samples[Index].Y * (1.0f - Along) + Samples[Index + 1].Y * Along;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosSteeringCurveTest, "DreamCity.Traffic.Chaos.Steering.TheCurveIsReadAsTheEngineReadsIt",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityChaosSteeringCurveTest::RunTest(const FString& Parameters)
	{
		struct FCurve
		{
			const TCHAR* Name;
			float Most;
			TArray<FVector2f> Keys;

			/** Whether the curve itself is not what is sampled of it somewhere looked at. */
			bool bOther;
		};
		const FCurve Curves[] = {
			{ TEXT("each key twice"), 1.0f,
				{ { 0.0f, 1.0f }, { 0.0f, 1.0f }, { 20.0f, 0.8f }, { 20.0f, 0.8f }, { 60.0f, 0.4f }, { 60.0f, 0.4f }, { 120.0f, 0.3f }, { 120.0f, 0.3f } }, false },
			{ TEXT("bending between two samples, no whole number of them to its last"), 1.0f, { { 0.0f, 1.0f }, { 7.0f, 0.5f }, { 111.0f, 0.4f } }, true },
			{ TEXT("the most of it 2, not at its first"), 2.0f, { { 0.0f, 1.6f }, { 13.0f, 2.0f }, { 33.3f, 0.7f } }, true },
			{ TEXT("begun after 0, at a sample"), 1.0f, { { 5.0f, 1.0f }, { 50.0f, 0.5f } }, false },
		};
		for (const FCurve& Each : Curves)
		{
			// Linear and both alike, the wheels turning by the full angle: what is given is what is asked over the share.
			FCar Car;
			Car.Steering.SteeringType = ESteeringType::SingleAngle;
			Car.SetCurve(Each.Keys);
			const FSteering Steering = Car.Make();
			const FRichCurve& Curve = *Car.Steering.SteeringCurve.GetRichCurveConst();
			const float Last = Each.Keys.Last().X;
			const float Step = Last / 20.0f;
			TArray<float> Speeds = { -10.0f, 0.0f, 0.5f * Step, Step, 1.3f * Step, 7.5f * Step, 10.0f * Step, Last - 0.5f * Step, Last, Last + 50.0f };
			for (const FVector2f& Key : Each.Keys)
			{
				Speeds.Add(Key.X);
			}
			double Apart = 0.0;
			for (const float Mph : Speeds)
			{
				const double Speed = Mph / 0.0223694185;
				constexpr float Asked = 0.1f;
				const double Share = Asked / Give(*this, Steering, Asked, Speed);
				const double Sampled = SampledShare(Curve, Each.Most, Chaos::CmSToMPH(float(Speed)));
				TestTrue(FString::Printf(TEXT("%s, %.4f mph: %.8f of it, %.8f as the engine samples it"), Each.Name, Mph, Share, Sampled), FMath::Abs(Share - Sampled) <= 0.000001);
				Apart = FMath::Max(Apart, FMath::Abs(Curve.Eval(FMath::Max(Mph, 0.0f)) / Each.Most - Sampled));
			}
			TestTrue(FString::Printf(TEXT("%s: the curve itself %.5f from its samples at most, %s"), Each.Name, Apart, Each.bOther ? TEXT("not the same") : TEXT("the same")),
				Each.bOther ? Apart > 0.01 : Apart < 0.00001);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityChaosSteeringAsItIsTest, "DreamCity.Traffic.Chaos.Steering.WhatCannotBeWorkedOutIsGivenAsItIs",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityChaosSteeringAsItIsTest::RunTest(const FString& Parameters)
	{
		constexpr float NotANumber = std::numeric_limits<float>::quiet_NaN();
		constexpr float Infinite = std::numeric_limits<float>::infinity();

		// Set so that none of what is asked is worked out. No vehicle is made of any of these: the engine itself cannot make
		// one of a curve with no key, or none after 0.
		const auto TestSet = [this](const TCHAR* What, const EWhy Expected, TFunctionRef<void(FCar&)> Set)
		{
			FCar Car;
			Set(Car);
			const FSteering Steering = Car.Make();
			TestTrue(FString::Printf(TEXT("%s: why, %d, to be %d"), What, int32(Steering.GetWhy()), int32(Expected)), Steering.GetWhy() == Expected);
			for (const float Asked : { 0.3f, -0.7f, 1.5f, -1.5f })
			{
				EWhy Why = EWhy::None;
				TestEqual(FString::Printf(TEXT("%s: given %.1f as it is"), What, Asked), Steering.Give(Asked, 400.0, Why), FMath::Clamp(Asked, -1.0f, 1.0f), 0.0f);
				TestTrue(FString::Printf(TEXT("%s: and why"), What), Why == Expected);
			}
			EWhy Why = EWhy::None;
			TestEqual(FString::Printf(TEXT("%s: none asked is none"), What), Steering.Give(0.0f, 400.0, Why), 0.0f, 0.0f);
			TestEqual(FString::Printf(TEXT("%s: no number is none"), What), Steering.Give(NotANumber, 400.0, Why), 0.0f, 0.0f);
			TestTrue(FString::Printf(TEXT("%s: and said so"), What), Why == EWhy::Asked);
		};
		TestSet(TEXT("an input curve of its own"), EWhy::InputCurve, [](FCar& Car)
		{
			Car.Input.InputCurveFunction = EInputFunctionType::CustomCurve;
			Car.Input.UserCurve.GetRichCurve()->AddKey(0.0f, 0.0f);
			Car.Input.UserCurve.GetRichCurve()->AddKey(1.0f, 1.0f);
		});
		TestSet(TEXT("Ackermann"), EWhy::SteeringType, [](FCar& Car) { Car.Steering.SteeringType = ESteeringType::Ackermann; });
		for (const float Ratio : { 0.0f, -0.5f, NotANumber, Infinite })
		{
			TestSet(TEXT("its ratio none, less, or no number"), EWhy::AngleRatio, [Ratio](FCar& Car) { Car.Steering.AngleRatio = Ratio; });
		}

		TestSet(TEXT("no wheels"), EWhy::Wheels, [](FCar& Car) { Car.Wheels.Reset(); });
		TestSet(TEXT("none of them steering"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[0].bSteered = Car.Wheels[1].bSteered = false; });
		TestSet(TEXT("one of them steering"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[0].bSteered = false; });
		TestSet(TEXT("all of them steering"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[2].bSteered = Car.Wheels[3].bSteered = true; });
		TestSet(TEXT("no others"), EWhy::Wheels, [](FCar& Car) { Car.Wheels.SetNum(2); });
		TestSet(TEXT("those at its back steering"), EWhy::Wheels, [](FCar& Car)
		{
			Car.Wheels = { Wheel(false, 0.0f, 145.0, -77.0), Wheel(false, 0.0f, 145.0, 77.0), Wheel(true, 35.0f, -145.0, -77.0), Wheel(true, 35.0f, -145.0, 77.0) };
		});
		TestSet(TEXT("one at its front and one at its back"), EWhy::Wheels, [](FCar& Car)
		{
			Car.Wheels[1].bSteered = false;
			Car.Wheels[3].bSteered = true;
		});
		TestSet(TEXT("two axles of them steering"), EWhy::Wheels, [](FCar& Car)
		{
			Car.Wheels.Insert({ Wheel(true, 35.0f, 60.0, -77.0), Wheel(true, 35.0f, 60.0, 77.0) }, 2);
		});
		TestSet(TEXT("both on one side"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[0].At.Y = 60.0; });
		TestSet(TEXT("one in the middle"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[0].At.Y = 0.0; });
		TestSet(TEXT("level with another"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[2].At.X = 145.0; });
		TestSet(TEXT("one nowhere"), EWhy::Wheels, [](FCar& Car) { Car.Wheels[3].At.X = std::numeric_limits<double>::quiet_NaN(); });
		for (const float Most : { 0.0f, -35.0f, NotANumber, Infinite })
		{
			TestSet(TEXT("a wheel's furthest none, less, or no number"), EWhy::WheelAngle, [Most](FCar& Car) { Car.Wheels[1].Most = Most; });
			TestSet(TEXT("the full angle none, less, or no number"), EWhy::FullAngle, [Most](FCar& Car) { Car.Full = Most; });
		}

		TestSet(TEXT("a speed curve of no key"), EWhy::SpeedCurve, [](FCar& Car) { Car.SetCurve({}); });
		TestSet(TEXT("its only key at 0"), EWhy::SpeedCurve, [](FCar& Car) { Car.SetCurve({ FVector2f(0.0f, 1.0f) }); });
		TestSet(TEXT("its keys before 0"), EWhy::SpeedCurve, [](FCar& Car) { Car.SetCurve({ FVector2f(-20.0f, 1.0f), FVector2f(-10.0f, 0.5f) }); });
		TestSet(TEXT("the most of it 0"), EWhy::SpeedCurve, [](FCar& Car) { Car.SetCurve({ FVector2f(0.0f, 0.0f), FVector2f(60.0f, 0.0f) }); });
		TestSet(TEXT("all of it less than 0"), EWhy::SpeedCurve, [](FCar& Car) { Car.SetCurve({ FVector2f(0.0f, -1.0f), FVector2f(60.0f, -0.5f) }); });
		TestSet(TEXT("a key of no number"), EWhy::SpeedCurve, [=](FCar& Car) { Car.SetCurve({ FVector2f(0.0f, 1.0f), FVector2f(60.0f, NotANumber) }); });

		// Worked out, but not at some speeds: as it is at those alone.
		FCar Car;
		Car.SetCurve({ FVector2f(0.0f, 1.0f), FVector2f(30.0f, 0.0f), FVector2f(60.0f, -1.0f) });
		const FSteering Steering = Car.Make();
		TestTrue(TEXT("its share falling past 0: worked out"), Steering.GetWhy() == EWhy::None);
		EWhy Why = EWhy::None;
		TestTrue(TEXT("while there is a share"), Steering.Give(0.1f, 400.0, Why) > 0.1f && Why == EWhy::None);
		TestTrue(TEXT("as it is once there is none"), Steering.Give(0.1f, 30.0 / 0.0223694185 + 10.0, Why) == 0.1f && Why == EWhy::Share);
		TestTrue(TEXT("and where it is less"), Steering.Give(-0.1f, 6000.0, Why) == -0.1f && Why == EWhy::Share);
		for (const float Speed : { NotANumber, Infinite, -Infinite })
		{
			TestTrue(TEXT("as it is where its speed is no number"), Steering.Give(0.1f, Speed, Why) == 0.1f && Why == EWhy::Speed);
		}
		for (const float Asked : { NotANumber, Infinite, -Infinite })
		{
			TestTrue(TEXT("what is no number is none"), Steering.Give(Asked, 400.0, Why) == 0.0f && Why == EWhy::Asked);
		}
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
