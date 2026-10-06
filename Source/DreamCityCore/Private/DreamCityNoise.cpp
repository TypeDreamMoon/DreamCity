// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNoise.h"

namespace DreamCityNoisePrivate
{
	/** A 64-bit finalizer (SplitMix64's): every input bit moves every output bit. */
	uint64 Mix(uint64 Value)
	{
		Value ^= Value >> 30;
		Value *= 0xBF58476D1CE4E5B9ull;
		Value ^= Value >> 27;
		Value *= 0x94D049BB133111EBull;
		Value ^= Value >> 31;
		return Value;
	}

	// Twelve gradients: the edges of a cube seen from above, as in the reference simplex implementation.
	constexpr double Gradients[12][2] = {
		{ 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 },
		{ 1, 0 }, { -1, 0 }, { 1, 0 }, { -1, 0 },
		{ 0, 1 }, { 0, -1 }, { 0, 1 }, { 0, -1 },
	};

	double Corner(const int64 I, const int64 J, const uint64 Seed, const double X, const double Y)
	{
		const double Falloff = 0.5 - X * X - Y * Y;
		if (Falloff <= 0)
		{
			return 0;
		}
		const uint64 Hash = Mix(Seed ^ Mix(static_cast<uint64>(I) * 0x9E3779B97F4A7C15ull ^ static_cast<uint64>(J) * 0xC2B2AE3D27D4EB4Full));
		const double* Gradient = Gradients[Hash % 12];
		const double Squared = Falloff * Falloff;
		return Squared * Squared * (Gradient[0] * X + Gradient[1] * Y);
	}

	/** One octave of two-dimensional simplex noise, about [-1, 1]. */
	double Simplex(const double X, const double Y, const uint64 Seed)
	{
		constexpr double F2 = 0.36602540378443864676; // (sqrt(3) - 1) / 2
		constexpr double G2 = 0.21132486540518711775; // (3 - sqrt(3)) / 6

		// The simplex cell the point is in, and the point relative to its three corners.
		const double Skew = (X + Y) * F2;
		const int64 I = static_cast<int64>(FMath::FloorToDouble(X + Skew));
		const int64 J = static_cast<int64>(FMath::FloorToDouble(Y + Skew));
		const double Unskew = static_cast<double>(I + J) * G2;
		const double X0 = X - (static_cast<double>(I) - Unskew);
		const double Y0 = Y - (static_cast<double>(J) - Unskew);
		const int64 I1 = X0 > Y0 ? 1 : 0;
		const int64 J1 = X0 > Y0 ? 0 : 1;
		const double X1 = X0 - static_cast<double>(I1) + G2;
		const double Y1 = Y0 - static_cast<double>(J1) + G2;
		const double X2 = X0 - 1.0 + 2.0 * G2;
		const double Y2 = Y0 - 1.0 + 2.0 * G2;

		const double Sum = Corner(I, J, Seed, X0, Y0) + Corner(I + I1, J + J1, Seed, X1, Y1) + Corner(I + 1, J + 1, Seed, X2, Y2);
		return 70.0 * Sum;
	}
}

FDreamCityNoise::FDreamCityNoise(const uint64 InSeed)
	: Seed(InSeed)
{
}

double FDreamCityNoise::Sample(const FVector2D& Position, const double Scale, const int32 Octaves) const
{
	using namespace DreamCityNoisePrivate;

	if (Scale <= 0)
	{
		return 0.5;
	}
	double Sum = 0;
	double Weight = 1;
	double Weights = 0;
	double Frequency = 1;
	for (int32 Octave = 0; Octave < FMath::Max(Octaves, 1); ++Octave)
	{
		// Each octave has its own gradients and its own origin, so no lattice point is shared by all of them.
		const uint64 OctaveSeed = Mix(Seed + 0x9E3779B97F4A7C15ull * static_cast<uint64>(Octave + 1));
		const double OffsetX = static_cast<double>((OctaveSeed >> 12) & 0xFFFFF) / 256.0;
		const double OffsetY = static_cast<double>((OctaveSeed >> 32) & 0xFFFFF) / 256.0;
		Sum += Weight * Simplex(Position.X / Scale * Frequency + OffsetX, Position.Y / Scale * Frequency + OffsetY, OctaveSeed);
		Weights += Weight;
		Weight *= 0.5;
		Frequency *= 2.0;
	}
	return FMath::Clamp(0.5 + 0.5 * Sum / Weights, 0.0, 1.0);
}
