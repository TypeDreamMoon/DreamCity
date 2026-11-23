// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarLights.h"

#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"

namespace DreamCityFarLightsPrivate
{
	/** A raised sign's letter: where it stands, its tint, its shop's hours and its lot's random. */
	struct FLetter
	{
		FVector Location = FVector::ZeroVector;
		FLinearColor Tint = FLinearColor::White;
		float Hours = 0.0f;
		float Random = 0.0f;
		FDreamCityId Lot;
	};

	/** The root of a letter's sign, its path halved as it goes. */
	int32 RootOf(TArray<int32>& Parents, int32 Index)
	{
		while (Parents[Index] != Index)
		{
			Parents[Index] = Parents[Parents[Index]];
			Index = Parents[Index];
		}
		return Index;
	}

	/** How large a street or shop light is drawn where its point says no source, cm. */
	constexpr float LampSize = 40.0f;
}

namespace DreamCity::Far
{
	TArray<FFarLight> LightsOf(const UDreamCityData& City)
	{
		return LightsOf(City, [](const FString&) { return FLinearColor::White; });
	}

	TArray<FFarLight> LightsOf(const UDreamCityData& City, const TFunctionRef<FLinearColor(const FString& Material)> InkOf)
	{
		using namespace DreamCityFarLightsPrivate;
		TArray<FFarLight> Out;
		// Its street lights and its shops' lights, as its points say.
		for (const FDreamCityPoint& Point : City.Points)
		{
			if (!Point.HasTag(DreamCity::PointTags::Light))
			{
				continue;
			}
			FFarLight& Light = Out.AddDefaulted_GetRef();
			Light.Location = Point.Location;
			Light.Kind = Point.Lot.IsValid() ? EFarLightKind::Shop : EFarLightKind::Lamp;
			Light.Bright = Point.Light.bSaid ? Point.Light.Bright : 1.0f;
			Light.Size = Point.Light.bSaid && Point.Light.Source > 0.0f ? FMath::Max(2.0f * Point.Light.Source, 20.0f) : LampSize;
			Light.Hours = Point.Lot.IsValid() ? static_cast<float>(City.Expansion.HoursOf(Point.Lot)) : 0.0f;
			Light.Random = static_cast<float>(GetTypeHash(Point.Id) >> 8) / 16777216.0f;
			Light.Lot = Point.Lot;
		}

		// Its signs: raised letters of one shop -- one hours' code and one lot's random -- within SignReach of one another, one
		// sign; then flat ones, the glyphs of one surface of letters so, lit all night, its colour its vertices' or its ink's.
		TArray<FLetter> Letters;
		for (const FDreamCityInstanceGroup& Group : City.Instances)
		{
			if (Group.CullDistance <= 0.0f || Group.Lights.Num() != Group.Transforms.Num())
			{
				continue;
			}
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				FLetter& Letter = Letters.AddDefaulted_GetRef();
				Letter.Location = Group.Transforms[Index].GetLocation();
				Letter.Tint = Group.Tints.IsValidIndex(Index) ? FLinearColor(Group.Tints[Index].X, Group.Tints[Index].Y, Group.Tints[Index].Z) : FLinearColor::White;
				Letter.Hours = Group.Lights[Index].Z;
				Letter.Random = Group.Lights[Index].Y;
				Letter.Lot = Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId();
			}
		}
		const int32 Raised = Letters.Num();
		TSet<FString> Plates;
		for (const FDreamCityWordMaterial& Plate : City.Expansion.PlateMaterials)
		{
			Plates.Add(Plate.Material);
			Plates.Add(Plate.Words);
		}
		TMap<FString, FLinearColor> Inks;
		for (int32 SurfaceIndex = 0; SurfaceIndex < City.Surfaces.Num(); ++SurfaceIndex)
		{
			const FDreamCitySurfaceMesh& Surface = City.Surfaces[SurfaceIndex];
			if (!Surface.bLetters || Plates.Contains(Surface.Material))
			{
				continue;
			}
			FLinearColor* Ink = Inks.Find(Surface.Material);
			if (!Ink)
			{
				Ink = &Inks.Add(Surface.Material, InkOf(Surface.Material));
			}
			for (int32 Corner = 0; Corner + 2 < Surface.Indices.Num(); Corner += 3)
			{
				FLetter& Glyph = Letters.AddDefaulted_GetRef();
				FLinearColor Colour = FLinearColor::Transparent;
				for (int32 Each = 0; Each < 3; ++Each)
				{
					const int32 Vertex = Surface.Indices[Corner + Each];
					Glyph.Location += FVector(Surface.Positions[Vertex]) / 3.0;
					Colour += Surface.Colors.IsValidIndex(Vertex) ? FLinearColor(Surface.Colors[Vertex]) / 3.0f : *Ink / 3.0f;
				}
				Glyph.Tint = Colour;
				// Its surface its shop: no hours, its random the surface's.
				Glyph.Random = -1.0f - static_cast<float>(SurfaceIndex);
			}
		}
		TArray<int32> Parents;
		Parents.SetNum(Letters.Num());
		TMultiMap<FIntVector, int32> Grid;
		const auto CellOf = [](const FVector& Location) { return FIntVector(FMath::FloorToInt32(Location.X / SignReach), FMath::FloorToInt32(Location.Y / SignReach), FMath::FloorToInt32(Location.Z / SignReach)); };
		for (int32 Index = 0; Index < Letters.Num(); ++Index)
		{
			Parents[Index] = Index;
			Grid.Add(CellOf(Letters[Index].Location), Index);
		}
		TArray<int32, TInlineAllocator<16>> Near;
		for (int32 Index = 0; Index < Letters.Num(); ++Index)
		{
			const FLetter& Letter = Letters[Index];
			const FIntVector Cell = CellOf(Letter.Location);
			for (int32 X = -1; X <= 1; ++X)
			{
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					for (int32 Z = -1; Z <= 1; ++Z)
					{
						Near.Reset();
						Grid.MultiFind(Cell + FIntVector(X, Y, Z), Near);
						for (const int32 Other : Near)
						{
							const FLetter& That = Letters[Other];
							if (Other > Index && That.Hours == Letter.Hours && That.Random == Letter.Random && FVector::DistSquared(That.Location, Letter.Location) <= SignReach * SignReach)
							{
								Parents[RootOf(Parents, Other)] = RootOf(Parents, Index);
							}
						}
					}
				}
			}
		}
		// Each sign at its letters' middle, as large as they reach, in their tints, in the order its first letter came.
		TMap<int32, TArray<int32>> Signs;
		TArray<int32> Order;
		for (int32 Index = 0; Index < Letters.Num(); ++Index)
		{
			const int32 Root = RootOf(Parents, Index);
			if (!Signs.Contains(Root))
			{
				Order.Add(Root);
			}
			Signs.FindOrAdd(Root).Add(Index);
		}
		for (const int32 Root : Order)
		{
			const TArray<int32>& Members = Signs[Root];
			FBox Bounds(ForceInit);
			FLinearColor Tint = FLinearColor::Transparent;
			for (const int32 Index : Members)
			{
				Bounds += Letters[Index].Location;
				Tint += Letters[Index].Tint;
			}
			FFarLight& Light = Out.AddDefaulted_GetRef();
			Light.Location = Bounds.GetCenter();
			Light.Kind = EFarLightKind::Sign;
			Light.Colour = Tint / static_cast<float>(Members.Num());
			Light.Colour.A = 1.0f;
			Light.Size = static_cast<float>(FMath::Clamp(Bounds.GetSize().Size(), 50.0, 2000.0));
			Light.Hours = Root < Raised ? Letters[Root].Hours : 0.0f;
			Light.Random = Root < Raised ? Letters[Root].Random : static_cast<float>(GetTypeHash(Light.Location.X) >> 8) / 16777216.0f;
			Light.Lot = Root < Raised ? Letters[Root].Lot : FDreamCityId();
		}

		// Its tall buildings' aviation lights: the corners of the top of each lot's highest box, where it stands AviationHeight
		// over the lowest bottom of its boxes, its foot.
		TMap<FDreamCityId, const FDreamCityFarMass*> Highest;
		TMap<FDreamCityId, float> Foot;
		for (const FDreamCityFarMass& Mass : City.FarMasses)
		{
			const FDreamCityFarMass*& Top = Highest.FindOrAdd(Mass.Lot);
			if (!Top || Mass.Base.Z + Mass.Height > Top->Base.Z + Top->Height)
			{
				Top = &Mass;
			}
			float& Lowest = Foot.FindOrAdd(Mass.Lot, Mass.Base.Z);
			Lowest = FMath::Min(Lowest, Mass.Base.Z);
		}
		TArray<const FDreamCityFarMass*> Tall;
		for (const TPair<FDreamCityId, const FDreamCityFarMass*>& Each : Highest)
		{
			if (Each.Value->Base.Z + Each.Value->Height - Foot[Each.Key] >= AviationHeight)
			{
				Tall.Add(Each.Value);
			}
		}
		Tall.Sort([](const FDreamCityFarMass& A, const FDreamCityFarMass& B) { return A.Lot < B.Lot; });
		for (const FDreamCityFarMass* Mass : Tall)
		{
			const double Radians = FMath::DegreesToRadians(static_cast<double>(Mass->Yaw));
			const FVector2D X(FMath::Cos(Radians), FMath::Sin(Radians));
			const FVector2D Y(-X.Y, X.X);
			const float Random = static_cast<float>(GetTypeHash(Mass->Lot) >> 8) / 16777216.0f;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const FVector2D At = FVector2D(Mass->Base.X, Mass->Base.Y) + X * (Corner & 1 ? Mass->Half.X : -Mass->Half.X) + Y * (Corner & 2 ? Mass->Half.Y : -Mass->Half.Y);
				FFarLight& Light = Out.AddDefaulted_GetRef();
				Light.Location = FVector(At, Mass->Base.Z + Mass->Height + AviationSize);
				Light.Kind = EFarLightKind::Aviation;
				Light.Lot = Mass->Lot;
				Light.Colour = FLinearColor(1.0f, 0.05f, 0.02f);
				Light.Size = AviationSize;
				Light.Random = Random;
			}
		}
		return Out;
	}

	float LightLit(const FFarLight& Light, const double Hour, const double Seconds)
	{
		switch (Light.Kind)
		{
		case EFarLightKind::Aviation:
			return FMath::Frac(Seconds + Light.Random) < AviationShine ? 1.0f : 0.0f;
		case EFarLightKind::Shop:
			return DreamCity::Life::ShownAt(FVector3f(DreamCity::Windows::WhileOpen, 0.0f, Light.Hours), Hour);
		case EFarLightKind::Sign:
			// A sign of no shop's hours lit all night, as its letters are near (their master's share).
			return Light.Hours < 1.0f || DreamCity::Night::WindowLit(FVector3f(0.0f, Light.Random, Light.Hours), 0.0f, Hour) ? 1.0f : 0.0f;
		default:
			return 1.0f;
		}
	}

	FString LightsCode()
	{
		// As LightLit, the night and the city's glows: a street light's by its lamps', a shop's and a sign's by its shops'.
		FString Code = TEXT(
			"float2 lcAt = Uv * 2.0;\n"
			"float lcFall = saturate(1.0 - dot(lcAt, lcAt));\n"
			"lcFall *= lcFall;\n"
			"if (lcFall <= 0.0 || Night <= 0.0) { return float3(0.0, 0.0, 0.0); }\n"
			"float lcLit = 0.0;\n"
			"if (Kind < 0.5) { lcLit = LampGlow * Bright; }\n"
			"else if (Kind < 1.5) { lcLit = ShopGlow * Bright * ShopOpen; }\n");
		Code += FString::Printf(TEXT("else if (Kind > 2.5) { lcLit = frac(Seconds + Random) < %.9g ? 1.0 : 0.0; }\n"), AviationShine);
		Code += TEXT(
			"else\n"
			"{\n"
			"    float3 Light = float3(0.0, Random, Hours);\n"
			"    float Rise = 0.0;\n");
		Code += DreamCity::Night::WindowLitCode();
		Code += TEXT(
			"    lcLit = ShopGlow * (Hours < 1.0 || WindowLit > 0.0 ? 1.0 : 0.0);\n"
			"}\n"
			"return Colour * (Night * lcLit * lcFall * Glow);\n");
		return Code;
	}

	FString LightsFacingCode()
	{
		return FString::Printf(TEXT(
			"float3 lfMiddle = Pos - float3(Local.xy, 0.0);\n"
			"if (Hidden > 0.5) { return -float3(Local.xy, 0.0); }\n"
			"float lfFar = max(length(lfMiddle - CameraPos), 1.0);\n"
			"float lfPixel = 2.0 * lfFar * TanHalfFov.x / max(ViewSize.x, 1.0);\n"
			"float lfSize = clamp(Size, %.9g * lfPixel, %.9g * lfPixel);\n"
			"float3 lfCorner = (Right * (Local.x / 100.0) + Up * (Local.y / 100.0)) * lfSize;\n"
			"return lfCorner - float3(Local.xy, 0.0);\n"), LeastPixels, MostPixels);
	}
}
