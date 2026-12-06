// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarTraffic.h"

#include "DreamCityData.h"
#include "DreamCityLife.h"

namespace DreamCityFarTrafficPrivate
{
	/** A 32-bit integer hash (PCG's), as the materials' code has it. */
	uint32 Pcg(const uint32 Value)
	{
		const uint32 State = Value * 747796405u + 2891336453u;
		const uint32 Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
		return (Word >> 22u) ^ Word;
	}
}

namespace DreamCity::Far
{
	TArray<FFarBand> BandsOf(const UDreamCityData& City)
	{
		TArray<FFarBand> Out;
		for (const FDreamCityLane& Lane : City.Traffic.Lanes)
		{
			if (Lane.Points.Num() < 2)
			{
				continue;
			}
			double Length = 0.0;
			for (int32 Index = 1; Index < Lane.Points.Num(); ++Index)
			{
				Length += FVector::Dist(Lane.Points[Index - 1], Lane.Points[Index]);
			}
			const double Stop = Lane.StopBack >= 0.0f ? Length - Lane.StopBack : -1.0;
			const float Random = static_cast<float>(GetTypeHash(Lane.Id) >> 8) / 16777216.0f;
			double Along = 0.0;
			for (int32 Index = 1; Index < Lane.Points.Num(); ++Index)
			{
				const FVector From = Lane.Points[Index - 1];
				const FVector To = Lane.Points[Index];
				const double Edge = FVector::Dist(From, To);
				const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(Edge / BandStep));
				for (int32 Piece = 0; Piece < Pieces && Edge > 1.0; ++Piece)
				{
					FFarBand& Band = Out.AddDefaulted_GetRef();
					Band.Start = FMath::Lerp(From, To, static_cast<double>(Piece) / Pieces);
					Band.End = FMath::Lerp(From, To, static_cast<double>(Piece + 1) / Pieces);
					Band.Along = static_cast<float>(Along + Edge * Piece / Pieces);
					Band.Random = Random;
					// Its lane's stop line ahead, within reach of its end: what its cars queue before.
					const double ToStop = Stop - Band.Along;
					Band.ToStop = Stop >= 0.0 && ToStop >= 0.0 && ToStop <= QueueReach + Edge / Pieces ? static_cast<float>(ToStop) : -1.0f;
				}
				Along += Edge;
			}
		}
		return Out;
	}

	TArray<float> TideTableOf(const UDreamCityData& City)
	{
		TArray<float> Table;
		Table.SetNum(96);
		const FDreamCityLife& Life = DreamCity::Life::LifeOf(City);
		for (int32 Quarter = 0; Quarter < 96; ++Quarter)
		{
			Table[Quarter] = DreamCity::Life::TideAt(Life, NAME_None, Quarter * 0.25);
		}
		return Table;
	}

	float OccupancyOf(const float Density, const float Tide, const bool bQueue)
	{
		const float Free = FMath::Clamp(Density * Tide * static_cast<float>(SlotLength) / 100000.0f, 0.0f, 0.95f);
		return bQueue ? FMath::Min(2.0f * Free + 0.3f, 0.95f) : Free;
	}

	bool CarAt(const FFarBand& Band, const double At, const double Seconds, const float Density, const float Tide)
	{
		using namespace DreamCityFarTrafficPrivate;
		const bool bQueue = Band.ToStop >= 0.0f && Band.ToStop - At >= 0.0 && Band.ToStop - At <= QueueReach;
		const double Speed = CarSpeed * (bQueue ? QueueSpeed : 1.0);
		const double Slots = (Band.Along + At - Speed * Seconds) / SlotLength;
		const double Slot = FMath::Floor(Slots);
		if (Slots - Slot >= CarLength / SlotLength)
		{
			return false;
		}
		const uint32 Hash = Pcg(static_cast<uint32>(static_cast<int32>(Slot)) ^ static_cast<uint32>(Band.Random * 16777216.0f) * 2654435769u);
		return static_cast<float>(Hash >> 8) / 16777216.0f < OccupancyOf(Density, Tide, bQueue);
	}

	FString TrafficCode()
	{
		// As CarAt, and lit as the vehicles' lamps are: a headlight toward the view, a tail lamp away, braking where it queues.
		return FString::Printf(TEXT(
			"float tcAt = Uv.x * Length;\n"
			"float tcAcross = saturate(1.0 - 4.0 * Uv.y * Uv.y);\n"
			"if (Night <= 0.0 || Fade <= 0.0 || tcAcross <= 0.0) { return float3(0.0, 0.0, 0.0); }\n"
			"float tcLeft = ToStop - tcAt;\n"
			"bool tcQueue = ToStop >= 0.0 && tcLeft >= 0.0 && tcLeft <= %.9g;\n"
			"float tcSpeed = %.9g * (tcQueue ? %.9g : 1.0);\n"
			"float tcSlots = (Along + tcAt - tcSpeed * Seconds) / %.9g;\n"
			"float tcSlot = floor(tcSlots);\n"
			"float tcIn = (tcSlots - tcSlot) / %.9g;\n"
			"if (tcIn >= 1.0) { return float3(0.0, 0.0, 0.0); }\n"
			"uint tcV = asuint((int)tcSlot) ^ ((uint)(Random * 16777216.0) * 2654435769u);\n"
			"uint tcS = tcV * 747796405u + 2891336453u;\n"
			"uint tcW = ((tcS >> ((tcS >> 28u) + 4u)) ^ tcS) * 277803737u;\n"
			"uint tcH = (tcW >> 22u) ^ tcW;\n"
			"float tcFree = clamp(Density * Tide * %.9g, 0.0, 0.95);\n"
			"float tcHas = tcQueue ? min(2.0 * tcFree + 0.3, 0.95) : tcFree;\n"
			"if ((float)(tcH >> 8u) / 16777216.0 >= tcHas) { return float3(0.0, 0.0, 0.0); }\n"
			"float tcCar = saturate(1.0 - abs(tcIn * 2.0 - 1.0));\n"
			"float3 tcLamp = Toward > 0.5 ? float3(1.0, 0.95, 0.85) * %.9g : float3(1.0, 0.05, 0.02) * (tcQueue ? %.9g : %.9g);\n"
			"return tcLamp * (Night * LampGlow * Glow * Fade * tcAcross * tcCar);\n"),
			QueueReach, CarSpeed, QueueSpeed, SlotLength, CarLength / SlotLength, SlotLength / 100000.0, HeadlightBright, BrakeBright, TailBright);
	}

	FString TrafficFacingCode()
	{
		return TEXT(
			"if (Night <= 0.0 || Fade <= 0.0) { return -LocalW; }\n"
			"float3 tfWay = normalize(Along);\n"
			"float3 tfMiddle = Pos - LocalW + tfWay * dot(LocalW, tfWay);\n"
			"float3 tfSide = cross(tfWay, normalize(CameraPos - tfMiddle));\n"
			"tfSide = length(tfSide) > 1e-3 ? normalize(tfSide) : float3(0.0, 0.0, 1.0);\n"
			"float tfFar = max(length(tfMiddle - CameraPos), 1.0);\n"
			"float tfPixel = 2.0 * tfFar * TanHalfFov.x / max(ViewSize.x, 1.0);\n"
			"float tfWidth = max(150.0, 1.5 * tfPixel);\n"
			"float3 tfWant = tfMiddle + tfSide * (Local.y / 100.0) * tfWidth;\n"
			"return tfWant - Pos;\n");
	}
}
