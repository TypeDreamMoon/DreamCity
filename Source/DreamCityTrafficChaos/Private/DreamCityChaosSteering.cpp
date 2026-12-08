// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityChaosSteering.h"

#include "Curves/RichCurve.h"
#include "VehicleUtility.h"

namespace DreamCityChaosSteeringPrivate
{
	using FWheel = DreamCity::Traffic::ChaosSteering::FWheel;

	/** Whether the engine can sample a curve of shares by speed: not at all with no key, and never done where its last is at
	 *  0; and what it samples is over the most of it. */
	bool CanSample(const FRichCurve* Curve)
	{
		if (!Curve || Curve->IsEmpty())
		{
			return false;
		}
		for (const FRichCurveKey& Key : Curve->GetConstRefOfKeys())
		{
			if (!FMath::IsFinite(Key.Time) || !FMath::IsFinite(Key.Value))
			{
				return false;
			}
		}
		float Least = 0.0f;
		float Most = 0.0f;
		Curve->GetValueRange(Least, Most);
		return Curve->GetLastKey().Time / 20.0f > 0.0f && FMath::IsFinite(Most) && Most > 0.0f;
	}

	/**
	 * The two wheels that steer, the one on the left and the one on the right: none but two, one on each side, ahead of every
	 * wheel that does not -- and one at least that does not. Whether there are.
	 */
	bool FindFront(const TConstArrayView<FWheel> Wheels, const FWheel*& OutLeft, const FWheel*& OutRight)
	{
		OutLeft = nullptr;
		OutRight = nullptr;
		double Rearmost = TNumericLimits<double>::Max();
		double Foremost = TNumericLimits<double>::Lowest();
		int32 NumSteered = 0;
		for (const FWheel& Wheel : Wheels)
		{
			if (Wheel.At.ContainsNaN())
			{
				return false;
			}
			if (!Wheel.bSteered)
			{
				Foremost = FMath::Max(Foremost, Wheel.At.X);
				continue;
			}
			++NumSteered;
			Rearmost = FMath::Min(Rearmost, Wheel.At.X);
			OutLeft = Wheel.At.Y < 0.0 ? &Wheel : OutLeft;
			OutRight = Wheel.At.Y > 0.0 ? &Wheel : OutRight;
		}
		return NumSteered == 2 && Wheels.Num() > 2 && OutLeft && OutRight && Rearmost > Foremost;
	}
}

const TCHAR* DreamCity::Traffic::ChaosSteering::Say(const EWhy Why)
{
	switch (Why)
	{
	case EWhy::InputCurve:
		return TEXT("its steering input goes by a curve of its own, which may have no way back: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::SteeringType:
		return TEXT("its wheels are turned as Ackermann has them, not in proportion: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::AngleRatio:
		return TEXT("its AngleRatio is not more than 0: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::Wheels:
		return TEXT("it is not steered by two wheels alone, one on each side, ahead of the others: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::WheelAngle:
		return TEXT("a wheel that steers it has a MaxSteerAngle not more than 0: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::FullAngle:
		return TEXT("the furthest the traffic takes its wheels to turn is not more than 0: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::SpeedCurve:
		return TEXT("its SteeringCurve has no key, none after 0 or nothing more than 0: it is steered by what is asked as it is, not by the angle asked");
	case EWhy::Speed:
		return TEXT("its speed was no number: it was steered by what was asked as it was, not by the angle asked");
	case EWhy::Share:
		return TEXT("its SteeringCurve was not more than 0 at its speed: it was steered by what was asked as it was, not by the angle asked");
	case EWhy::Asked:
		return TEXT("its steering was asked for by no number: it was not steered");
	case EWhy::None:
		break;
	}
	return TEXT("its steering is worked out");
}

DreamCity::Traffic::ChaosSteering::FSteering::FSteering(const FVehicleInputRateConfig& Input, const FVehicleSteeringConfig& Steering, const TConstArrayView<FWheel> Wheels,
	const double InFull)
	: Full(InFull)
{
	using namespace DreamCityChaosSteeringPrivate;

	// A curve of its own with no key is none: the engine takes the input as it is.
	const FRichCurve* InputCurve = Input.UserCurve.GetRichCurveConst();
	const bool bLinear = Input.InputCurveFunction == EInputFunctionType::LinearFunction
		|| (Input.InputCurveFunction == EInputFunctionType::CustomCurve && (!InputCurve || InputCurve->IsEmpty()));
	bSquared = Input.InputCurveFunction == EInputFunctionType::SquaredFunction;
	if (!bLinear && !bSquared)
	{
		Why = EWhy::InputCurve;
		return;
	}
	const bool bRatio = Steering.SteeringType == ESteeringType::AngleRatio;
	if (!bRatio && Steering.SteeringType != ESteeringType::SingleAngle)
	{
		Why = EWhy::SteeringType;
		return;
	}
	if (bRatio && (!FMath::IsFinite(Steering.AngleRatio) || Steering.AngleRatio <= 0.0f))
	{
		Why = EWhy::AngleRatio;
		return;
	}
	const FWheel* OnLeft = nullptr;
	const FWheel* OnRight = nullptr;
	if (!FindFront(Wheels, OnLeft, OnRight))
	{
		Why = EWhy::Wheels;
		return;
	}
	if (!FMath::IsFinite(OnLeft->Most) || !FMath::IsFinite(OnRight->Most) || OnLeft->Most <= 0.0f || OnRight->Most <= 0.0f)
	{
		Why = EWhy::WheelAngle;
		return;
	}
	if (!FMath::IsFinite(Full) || Full <= 0.0)
	{
		Why = EWhy::FullAngle;
		return;
	}
	if (!CanSample(Steering.SteeringCurve.GetRichCurveConst()))
	{
		Why = EWhy::SpeedCurve;
		return;
	}
	// The wheel on the side it turns to by all of its own angle, the other by the ratio of its own.
	const double Other = bRatio ? double(Steering.AngleRatio) : 1.0;
	Right = 0.5 * (OnRight->Most + Other * OnLeft->Most);
	Left = 0.5 * (OnLeft->Most + Other * OnRight->Most);
	// Sampled by the engine itself, as it does where it makes the vehicle. Of how far its wheels stand apart, which it takes
	// for Ackermann, nothing is read here.
	FVehicleSteeringConfig Sampled = Steering;
	Shares = Sampled.GetPhysicsSteeringConfig(FVector2D(1.0, 1.0)).SpeedVsSteeringCurve;
}

float DreamCity::Traffic::ChaosSteering::FSteering::Give(const float Asked, const double Speed, EWhy& OutWhy) const
{
	OutWhy = EWhy::None;
	if (!FMath::IsFinite(Asked))
	{
		OutWhy = EWhy::Asked;
		return 0.0f;
	}
	const float Held = FMath::Clamp(Asked, -1.0f, 1.0f);
	if (Held == 0.0f)
	{
		// None is none, however it is set: no more to say of a car that stands than of one let go of.
		return 0.0f;
	}
	if (Why != EWhy::None)
	{
		OutWhy = Why;
		return Held;
	}
	if (!FMath::IsFinite(Speed))
	{
		OutWhy = EWhy::Speed;
		return Held;
	}
	const double Share = Shares.EvaluateY(Chaos::CmSToMPH(float(Speed)));
	if (!FMath::IsFinite(Share) || Share <= 0.0)
	{
		OutWhy = EWhy::Share;
		return Held;
	}
	// Past all it can be given, it is given all: its wheels turned as far as they turn at that speed (MostAt).
	const double Given = FMath::Min(FMath::Abs(double(Held)) * Full / (Share * (Held > 0.0f ? Right : Left)), 1.0);
	const double Magnitude = bSquared ? FMath::Sqrt(Given) : Given;
	return float(Held > 0.0f ? Magnitude : -Magnitude);
}

double DreamCity::Traffic::ChaosSteering::FSteering::MostAt(const double Speed, const double Fallback) const
{
	if (Why != EWhy::None || !FMath::IsFinite(Speed))
	{
		return Fallback;
	}
	const double Share = Shares.EvaluateY(Chaos::CmSToMPH(float(FMath::Abs(Speed))));
	if (!FMath::IsFinite(Share) || Share <= 0.0)
	{
		return Fallback;
	}
	return FMath::Min(Full, Share * FMath::Min(Right, Left));
}
