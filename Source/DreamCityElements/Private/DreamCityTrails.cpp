// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrails.h"

#include "CanvasTypes.h"
#include "Components/CapsuleComponent.h"
#include "Debug/DebugDrawService.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/Canvas.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "RHICommandList.h"
#include "RHIUtilities.h"
#include "RenderingThread.h"
#include "TextureResource.h"

// What the trodden ground costs a frame on the game thread: stat DreamCityTrails.
DECLARE_STATS_GROUP(TEXT("DreamCityTrails"), STATGROUP_DreamCityTrails, STATCAT_Advanced);
DECLARE_CYCLE_STAT(TEXT("Gather what treads"), STAT_DreamCityTrailsGather, STATGROUP_DreamCityTrails);
DECLARE_CYCLE_STAT(TEXT("Draw the map"), STAT_DreamCityTrailsDraw, STATGROUP_DreamCityTrails);
DECLARE_DWORD_COUNTER_STAT(TEXT("Stamps"), STAT_DreamCityTrailsStamps, STATGROUP_DreamCityTrails);

namespace DreamCityTrailsPrivate
{
	TAutoConsoleVariable<int32> CVarTrails(TEXT("DreamCity.Trails"), 1,
		TEXT("1 draws the trodden ground round the player (the grass bent, the fallen leaves pushed aside where something trod); 0 draws ")
		TEXT("none, every material as with no trails."));
	TAutoConsoleVariable<int32> CVarSize(TEXT("DreamCity.Trails.Size"), DreamCity::Trails::DefaultSize,
		TEXT("The trodden ground's map's cells across."));
	TAutoConsoleVariable<float> CVarExtent(TEXT("DreamCity.Trails.Extent"), static_cast<float>(DreamCity::Trails::DefaultExtent / 100.0),
		TEXT("How far across the trodden ground's map is, metres, round the player."));
	TAutoConsoleVariable<float> CVarMaxAge(TEXT("DreamCity.Trails.MaxAge"), DreamCity::Trails::DefaultMaxAge,
		TEXT("Seconds after which trodden ground is as if never trodden on."));
	TAutoConsoleVariable<int32> CVarMaxStamps(TEXT("DreamCity.Trails.MaxStamps"), 256,
		TEXT("The most pieces of what treads on the ground the map takes in a frame, nearest the player first."));
	TAutoConsoleVariable<float> CVarPlayerWeight(TEXT("DreamCity.Trails.PlayerWeight"), 0.5f,
		TEXT("How heavily the player treads, 0 to 1: a person 0.5, a wheel 1."));
	TAutoConsoleVariable<int32> CVarMaxPeople(TEXT("DreamCity.Trails.MaxPeople"), 128,
		TEXT("The most of a city's people that tread on the trodden ground in a frame, nearest the player first."));
	TAutoConsoleVariable<int32> CVarMaxVehicles(TEXT("DreamCity.Trails.MaxVehicles"), 16,
		TEXT("The most of a city's vehicles whose wheels tread on the trodden ground in a frame, nearest the player first."));
	TAutoConsoleVariable<int32> CVarCrowdWrites(TEXT("DreamCity.Trails.Writers.Crowd"), 1,
		TEXT("1: a city's people tread on the trodden ground; 0: they do not."));
	TAutoConsoleVariable<int32> CVarVehiclesWrite(TEXT("DreamCity.Trails.Writers.Vehicles"), 1,
		TEXT("1: a city's vehicles' wheels tread on the trodden ground; 0: they do not."));
	TAutoConsoleVariable<float> CVarHeightReach(TEXT("DreamCity.Trails.HeightReach"), 300.0f,
		TEXT("How far above or below the player's feet, cm, what treads still treads on the map: the map is flat, so one on a bridge ")
		TEXT("over the player, or on a street under the player's, does not."));
	TAutoConsoleVariable<int32> CVarTickWhenPaused(TEXT("DreamCity.Trails.TickWhenPaused"), 0,
		TEXT("1 draws the trodden ground on while the game is paused, as a measure that pauses it to measure it needs ")
		TEXT("(DreamCity.Far.Measure); 0, as a game wants, not."));
	TAutoConsoleVariable<int32> CVarDebug(TEXT("DreamCity.Trails.Debug"), 0,
		TEXT("1 draws the trodden ground's map in the screen's corner: this frame's feet and wheels."));

	TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Trails::FWriter>>& Writers()
	{
		static TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Trails::FWriter>> Kept;
		return Kept;
	}

	float Quantized(const float Value)
	{
		return FMath::RoundToFloat(FMath::Clamp(Value, 0.0f, 1.0f) * 255.0f) / 255.0f;
	}

	/** A stamp's direction and weight as its triangles' vertex colour carries them, to the byte. */
	FLinearColor ColourOf(const FDreamCityTrailStamp& Stamp)
	{
		const FVector2D Direction = Stamp.Direction.GetSafeNormal();
		return FLinearColor(Quantized(0.5f + 0.5f * static_cast<float>(Direction.X)), Quantized(0.5f + 0.5f * static_cast<float>(Direction.Y)),
			Quantized(Stamp.Weight), 1.0f);
	}

	double SegmentDistance(const FVector2D& At, const FVector2D& From, const FVector2D& To)
	{
		const FVector2D Along = To - From;
		const double Length2 = Along.SizeSquared();
		const double T = Length2 > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(At - From, Along) / Length2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(At, From + Along * T);
	}

	UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	}

	UTextureRenderTarget2D* MakeTarget(UObject* Outer, const FName Name, const int32 Size, const ETextureRenderTargetFormat Format)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(Outer, MakeUniqueObjectName(Outer, UTextureRenderTarget2D::StaticClass(), Name));
		Target->RenderTargetFormat = Format;
		Target->ClearColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		Target->bAutoGenerateMips = false;
		Target->Filter = TF_Nearest;
		Target->AddressX = TA_Clamp;
		Target->AddressY = TA_Clamp;
		Target->InitAutoFormat(Size, Size);
		Target->UpdateResourceImmediate(true);
		return Target;
	}

	FAutoConsoleCommandWithWorldAndArgs ReportCommand(
		TEXT("DreamCity.Trails.Report"),
		TEXT("Says where the trodden ground's map is and what trod on it this frame, by writer."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const UDreamCityTrailsSubsystem* Trails = World ? World->GetSubsystem<UDreamCityTrailsSubsystem>() : nullptr;
			if (!Trails)
			{
				UE_LOG(LogDreamCity, Display, TEXT("Dream City trails: none in this world (only a game's world has them)"));
				return;
			}
			const DreamCity::Trails::FGrid& Grid = Trails->GetGrid();
			int32 All = 0;
			FString By;
			for (const TPair<FName, int32>& Each : Trails->GetLastStamps())
			{
				All += Each.Value;
				By += FString::Printf(TEXT(" %s %d"), *Each.Key.ToString(), Each.Value);
			}
			UE_LOG(LogDreamCity, Display, TEXT("Dream City trails: %s, %d cells across %.0f m round (%.0f, %.0f) cm, at %.3f s; %d stamps this frame:%s"),
				CVarTrails.GetValueOnGameThread() != 0 ? TEXT("on") : TEXT("off"), Grid.Size, Grid.Extent() / 100.0, Grid.Centre().X, Grid.Centre().Y,
				Trails->GetNow(), All, By.IsEmpty() ? TEXT(" none") : *By);
		}));
}

namespace DreamCity::Trails
{
	FGuid ParameterId(const FName Name)
	{
		// "Trai", "lsDr", "eamC", "it" and the parameter's number.
		return FGuid(0x54726169, 0x6C734472, 0x65616D43, 0x69740001 + (Name == NowParameter ? 1 : 0));
	}

	FVector2D FGrid::CellCentre(const FIntPoint Index) const
	{
		return Centre() + (FVector2D(Index - FIntPoint(Size / 2)) + FVector2D(0.5, 0.5)) * CellSize;
	}

	FGrid GridAt(const FVector2D& View, const int32 Size, const double Extent)
	{
		FGrid Grid;
		Grid.Size = FMath::Max(2, Size & ~1);
		Grid.CellSize = Extent / Grid.Size;
		Grid.Origin = FIntPoint(FMath::RoundToInt(View.X / Grid.CellSize), FMath::RoundToInt(View.Y / Grid.CellSize));
		return Grid;
	}

	float CoverageOf(const float Distance)
	{
		return FMath::Clamp(2.0f - 2.0f * Distance, 0.0f, 1.0f);
	}

	float Coverage(const FVector2D& At, const FDreamCityTrailStamp& Stamp)
	{
		using namespace DreamCityTrailsPrivate;
		return Stamp.Radius > 0.0f ? CoverageOf(static_cast<float>(SegmentDistance(At, Stamp.From, Stamp.To) / Stamp.Radius)) : 0.0f;
	}

	void Stamp(const FGrid& Grid, const TConstArrayView<FDreamCityTrailStamp> Stamps, TArray<FVector3f>& OutStamped)
	{
		using namespace DreamCityTrailsPrivate;
		OutStamped.Init(FVector3f::ZeroVector, Grid.Size * Grid.Size);
		const FVector2D Corner = Grid.Centre() - FVector2D(Grid.Extent() * 0.5);
		for (const FDreamCityTrailStamp& Each : Stamps)
		{
			// As the triangles carry it: the direction and weight to the byte.
			const FLinearColor Colour = ColourOf(Each);
			const FVector2f Direction(Colour.R * 2.0f - 1.0f, Colour.G * 2.0f - 1.0f);
			const FBox2D Box = FBox2D(TArray<FVector2D>{ Each.From, Each.To }).ExpandBy(Each.Radius);
			const FIntPoint Low(FMath::Max(0, FMath::FloorToInt((Box.Min.X - Corner.X) / Grid.CellSize)), FMath::Max(0, FMath::FloorToInt((Box.Min.Y - Corner.Y) / Grid.CellSize)));
			const FIntPoint High(FMath::Min(Grid.Size - 1, FMath::FloorToInt((Box.Max.X - Corner.X) / Grid.CellSize)), FMath::Min(Grid.Size - 1, FMath::FloorToInt((Box.Max.Y - Corner.Y) / Grid.CellSize)));
			for (int32 Y = Low.Y; Y <= High.Y; ++Y)
			{
				for (int32 X = Low.X; X <= High.X; ++X)
				{
					const float Weight = Colour.B * Coverage(Grid.CellCentre(FIntPoint(X, Y)), Each);
					if (Weight > 0.0f)
					{
						OutStamped[Y * Grid.Size + X] += FVector3f(Weight, Weight * Direction.X, Weight * Direction.Y);
					}
				}
			}
		}
	}

	FDreamCityTrailCell Merge(const FDreamCityTrailCell* History, const FVector3f& Stamped, const float Now, const float Floor)
	{
		FDreamCityTrailCell Cell;
		if (Stamped.X >= TroddenLeast)
		{
			Cell.T = Now;
			Cell.Push = FVector2f(Stamped.Y, Stamped.Z);
			const float Length = Cell.Push.Size();
			if (Length > 1.0f)
			{
				Cell.Push /= Length;
			}
			return Cell;
		}
		if (!History)
		{
			Cell.T = Floor;
			return Cell;
		}
		Cell.T = FMath::Max(History->T, Floor);
		Cell.Push = History->Push;
		return Cell;
	}

	const FDreamCityTrailCell* FMap::At(const FIntPoint Index) const
	{
		return Index.X >= 0 && Index.Y >= 0 && Index.X < Grid.Size && Index.Y < Grid.Size && Cells.Num() == Grid.Size * Grid.Size
			? &Cells[Index.Y * Grid.Size + Index.X] : nullptr;
	}

	void Reset(FMap& Map, const FGrid& Grid, const float Now, const float MaxAge)
	{
		Map.Grid = Grid;
		FDreamCityTrailCell Never;
		Never.T = Now - MaxAge;
		Map.Cells.Init(Never, Grid.Size * Grid.Size);
	}

	void Step(FMap& Map, const FGrid& Grid, const TConstArrayView<FDreamCityTrailStamp> Stamps, const float Now, const float MaxAge)
	{
		if (Map.Grid.Size != Grid.Size || Map.Grid.CellSize != Grid.CellSize || Map.Cells.Num() != Grid.Size * Grid.Size)
		{
			Reset(Map, Grid, Now, MaxAge);
		}
		TArray<FVector3f> Stamped;
		Stamp(Grid, Stamps, Stamped);
		const FIntPoint Shift = Grid.Origin - Map.Grid.Origin;
		const float Floor = Now - MaxAge;
		TArray<FDreamCityTrailCell> Cells;
		Cells.SetNumUninitialized(Grid.Size * Grid.Size);
		for (int32 Y = 0; Y < Grid.Size; ++Y)
		{
			for (int32 X = 0; X < Grid.Size; ++X)
			{
				Cells[Y * Grid.Size + X] = Merge(Map.At(FIntPoint(X, Y) + Shift), Stamped[Y * Grid.Size + X], Now, Floor);
			}
		}
		Map.Grid = Grid;
		Map.Cells = MoveTemp(Cells);
	}

	float AgeAt(const FDreamCityTrailCell& Cell, const float Now)
	{
		return Now - Cell.T;
	}

	float Bend(const float Age, const float Weight, const float ReboundTime, const float Overshoot, const float BendSteps)
	{
		const float S = FMath::Clamp(Age / FMath::Max(ReboundTime, 0.01f), 0.0f, 1.0f);
		const float Amount = Weight * ((1.0f - S * S * (3.0f - 2.0f * S)) - Overshoot * FMath::Sin(S * 3.14159265f));
		return BendSteps > 0.5f ? FMath::FloorToFloat(Amount * BendSteps + 0.5f) / BendSteps : Amount;
	}

	float Fresh(const float Age, const float Weight, const float Recover)
	{
		const float T = FMath::Clamp(Age / FMath::Max(Recover, 0.01f), 0.0f, 1.0f);
		return Weight * (1.0f - T * T * (3.0f - 2.0f * T));
	}

	float TroddenCover(const float Cover, const float FreshNow, const float PileUp)
	{
		return FMath::Clamp(Cover * (1.0f - FreshNow + PileUp * 4.0f * FreshNow * (1.0f - FreshNow)), 0.0f, 1.0f);
	}

	float Trampled(const float FreshNow, const float Darken)
	{
		return 1.0f - Darken * FreshNow;
	}

	FString CoverageCode()
	{
		return TEXT("return saturate(2.0 - 2.0 * Distance);");
	}

	FString StampCode()
	{
		// The weight to the byte its colour carries, times how much of the stamp is on the pixel.
		return TEXT("float c = saturate(2.0 - 2.0 * length(Uv));\n")
			TEXT("float w = Colour.b * c;\n")
			TEXT("float2 d = Colour.rg * 2.0 - 1.0;\n")
			TEXT("return float3(w, w * d);");
	}

	FString MergeCode()
	{
		return FString::Printf(
			TEXT("float2 Cell = floor(Parameters.SvPosition.xy);\n")
			TEXT("float3 s = Stamps.Load(int3(Cell, 0)).rgb;\n")
			TEXT("if (s.x >= %.9g)\n")
			TEXT("{\n")
			TEXT("    float2 p = s.yz;\n")
			TEXT("    float l = length(p);\n")
			TEXT("    if (l > 1.0) { p = p / l; }\n")
			TEXT("    return float3(Now, p);\n")
			TEXT("}\n")
			TEXT("float2 From = Cell + Shift;\n")
			TEXT("if (any(From < 0.0) || any(From >= Cells)) { return float3(Floor, 0.0, 0.0); }\n")
			TEXT("float3 h = History.Load(int3(From, 0)).rgb;\n")
			TEXT("return float3(max(h.x, Floor), h.yz);"), TroddenLeast);
	}

	void StampTriangles(const FGrid& Grid, const TConstArrayView<FDreamCityTrailStamp> Stamps, TArray<FCanvasUVTri>& OutTriangles)
	{
		using namespace DreamCityTrailsPrivate;
		OutTriangles.Reset(Stamps.Num() * 6);
		const FVector2D Corner = Grid.Centre() - FVector2D(Grid.Extent() * 0.5);
		const auto Pixel = [&Grid, &Corner](const FVector2D& At) { return (At - Corner) / Grid.CellSize; };
		const auto Quad = [&OutTriangles](const FVector2D (&P)[4], const FVector2D (&Uv)[4], const FLinearColor& Colour)
		{
			static constexpr int32 Corners[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
			for (const int32 (&Tri)[3] : Corners)
			{
				FCanvasUVTri& Out = OutTriangles.AddDefaulted_GetRef();
				Out.V0_Pos = P[Tri[0]]; Out.V0_UV = Uv[Tri[0]]; Out.V0_Color = Colour;
				Out.V1_Pos = P[Tri[1]]; Out.V1_UV = Uv[Tri[1]]; Out.V1_Color = Colour;
				Out.V2_Pos = P[Tri[2]]; Out.V2_UV = Uv[Tri[2]]; Out.V2_Color = Colour;
			}
		};
		for (const FDreamCityTrailStamp& Each : Stamps)
		{
			const double Radius = Each.Radius / Grid.CellSize;
			if (Radius <= 0.0)
			{
				continue;
			}
			const FVector2D From = Pixel(Each.From);
			const FVector2D To = Pixel(Each.To);
			FVector2D Along = (To - From).GetSafeNormal();
			if (Along.IsNearlyZero())
			{
				Along = FVector2D(1.0, 0.0);
			}
			const FVector2D Across(-Along.Y, Along.X);
			const FVector2D A = Along * Radius;
			const FVector2D N = Across * Radius;
			// The canvas makes a triangle's colour bytes as sRGB (ToFColor(true)) and the material reads the bytes as they are:
			// given as the sRGB colour of the bytes wanted, the bytes are those.
			const FLinearColor Colour = FLinearColor::FromSRGBColor(ColourOf(Each).ToFColor(false));
			// Its body, then its two ends: X out of an end, Y across.
			Quad({ From - N, To - N, To + N, From + N }, { FVector2D(0, -1), FVector2D(0, -1), FVector2D(0, 1), FVector2D(0, 1) }, Colour);
			Quad({ From - N, From + N, From + N - A, From - N - A }, { FVector2D(0, -1), FVector2D(0, 1), FVector2D(1, 1), FVector2D(1, -1) }, Colour);
			Quad({ To - N, To - N + A, To + N + A, To + N }, { FVector2D(0, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(0, 1) }, Colour);
		}
	}

	void DrawPasses(UObject* WorldContext, const FPasses& Passes, const FGrid& Grid, const TConstArrayView<FDreamCityTrailStamp> Pieces, const FIntPoint Shift,
		const float Now, const float Floor)
	{
		if (!Passes.Map || !Passes.History || !Passes.Stamps || !Passes.StampMaterial || !Passes.Merge)
		{
			return;
		}
		// This frame's feet and wheels. Each pass is named where a GPU trace shows it (-trace=gpu): the clear and the copy
		// DreamCityTrailsClear and DreamCityTrailsCopy, the canvas's two after their targets. A CSV profile's GPU stats do not
		// show them: they are none of the scene's passes (Environment.md, Trodden ground).
		FTextureRenderTargetResource* Cleared = Passes.Stamps->GameThread_GetRenderTargetResource();
		ENQUEUE_RENDER_COMMAND(DreamCityTrailsClear)([Cleared](FRHICommandListImmediate& RHICmdList)
		{
			if (FRHITexture* Texture = Cleared ? Cleared->GetRenderTargetTexture() : nullptr)
			{
				RHI_BREADCRUMB_EVENT(RHICmdList, "DreamCityTrailsClear");
				RHICmdList.Transition(FRHITransitionInfo(Texture, ERHIAccess::Unknown, ERHIAccess::RTV));
				ClearRenderTarget(RHICmdList, Texture);
			}
		});
		if (!Pieces.IsEmpty())
		{
			TArray<FCanvasUVTri> Triangles;
			StampTriangles(Grid, Pieces, Triangles);
			UCanvas* Canvas = nullptr;
			FVector2D Size;
			FDrawToRenderTargetContext Context;
			UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(WorldContext, Passes.Stamps, Canvas, Size, Context);
			if (Canvas)
			{
				Canvas->K2_DrawMaterialTriangle(Passes.StampMaterial, Triangles);
			}
			UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(WorldContext, Context);
		}

		// The map as it was, aside.
		FTextureRenderTargetResource* From = Passes.Map->GameThread_GetRenderTargetResource();
		FTextureRenderTargetResource* To = Passes.History->GameThread_GetRenderTargetResource();
		ENQUEUE_RENDER_COMMAND(DreamCityTrailsCopy)([From, To](FRHICommandListImmediate& RHICmdList)
		{
			if (From && To && From->GetRenderTargetTexture() && To->GetRenderTargetTexture())
			{
				RHI_BREADCRUMB_EVENT(RHICmdList, "DreamCityTrailsCopy");
				TransitionAndCopyTexture(RHICmdList, From->GetRenderTargetTexture(), To->GetRenderTargetTexture(), FRHICopyTextureInfo());
			}
		});

		// And the two merged into the map, moved by Shift. The material reads History and Stamps by its parameters.
		Passes.Merge->SetTextureParameterValue(HistoryParameter, Passes.History);
		Passes.Merge->SetTextureParameterValue(StampsParameter, Passes.Stamps);
		Passes.Merge->SetVectorParameterValue(ShiftParameter, FLinearColor(static_cast<float>(Shift.X), static_cast<float>(Shift.Y), 0.0f, 0.0f));
		Passes.Merge->SetScalarParameterValue(CellsParameter, static_cast<float>(Grid.Size));
		Passes.Merge->SetScalarParameterValue(NowMergeParameter, Now);
		Passes.Merge->SetScalarParameterValue(FloorParameter, Floor);
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(WorldContext, Passes.Map, Passes.Merge);
	}

	void AddWriter(const UWorld* World, const FName Name, FWriter Writer)
	{
		if (World && Writer)
		{
			DreamCityTrailsPrivate::Writers().FindOrAdd(TObjectKey<UWorld>(World)).Add(Name, MoveTemp(Writer));
		}
	}

	void RemoveWriter(const UWorld* World, const FName Name)
	{
		const TObjectKey<UWorld> Key(World);
		if (TMap<FName, FWriter>* Of = DreamCityTrailsPrivate::Writers().Find(Key))
		{
			Of->Remove(Name);
			if (Of->IsEmpty())
			{
				DreamCityTrailsPrivate::Writers().Remove(Key);
			}
		}
	}

	void StampsNear(const UWorld& World, const FVector2D& Centre, const double Extent, const int32 Most, TArray<FDreamCityTrailStamp>& Out,
		TArray<TPair<FName, int32>>* OutByWriter, const double Feet, const double Reach)
	{
		// Copied first: a writer may add or remove one.
		TArray<TPair<FName, FWriter>> Called;
		if (const TMap<FName, FWriter>* Of = DreamCityTrailsPrivate::Writers().Find(TObjectKey<UWorld>(&World)))
		{
			for (const TPair<FName, FWriter>& Each : *Of)
			{
				Called.Emplace(Each.Key, Each.Value);
			}
		}
		Called.Sort([](const TPair<FName, FWriter>& A, const TPair<FName, FWriter>& B) { return A.Key.LexicalLess(B.Key); });
		TArray<TPair<FDreamCityTrailStamp, FName>> All;
		for (const TPair<FName, FWriter>& Each : Called)
		{
			TArray<FDreamCityTrailStamp> Of;
			Each.Value(World, Centre, Extent, Of);
			for (const FDreamCityTrailStamp& Stamp : Of)
			{
				// The map is flat: a piece far above or below the player's feet -- on a bridge, on a street under a deck -- is not
				// on the ground the player sees.
				if (Feet > FDreamCityTrailStamp::UnknownZ && Stamp.Z > FDreamCityTrailStamp::UnknownZ && FMath::Abs(Stamp.Z - Feet) > Reach)
				{
					continue;
				}
				All.Emplace(Stamp, Each.Key);
			}
		}
		if (All.Num() > Most)
		{
			All.StableSort([&Centre](const TPair<FDreamCityTrailStamp, FName>& A, const TPair<FDreamCityTrailStamp, FName>& B)
			{
				return FVector2D::DistSquared(A.Key.To, Centre) < FVector2D::DistSquared(B.Key.To, Centre);
			});
			All.SetNum(FMath::Max(0, Most));
		}
		for (const TPair<FDreamCityTrailStamp, FName>& Each : All)
		{
			Out.Add(Each.Key);
			if (OutByWriter)
			{
				if (TPair<FName, int32>* Counted = OutByWriter->FindByPredicate([&Each](const TPair<FName, int32>& Known) { return Known.Key == Each.Value; }))
				{
					++Counted->Value;
				}
				else
				{
					OutByWriter->Emplace(Each.Value, 1);
				}
			}
		}
	}

	TArray<FName> WritersOf(const UWorld* World)
	{
		TArray<FName> Names;
		if (const TMap<FName, FWriter>* Of = DreamCityTrailsPrivate::Writers().Find(TObjectKey<UWorld>(World)))
		{
			Of->GetKeys(Names);
		}
		Names.Sort(FNameLexicalLess());
		return Names;
	}

	FDreamCityTrailStamp WalkerStamp(const FTransform& Place, const double Speed, const double Dt)
	{
		FDreamCityTrailStamp Stamp;
		const FVector2D Facing = FVector2D(Place.GetUnitAxis(EAxis::X)).GetSafeNormal();
		Stamp.To = FVector2D(Place.GetLocation());
		Stamp.From = Stamp.To - Facing * (FMath::Max(Speed, 0.0) * FMath::Max(Dt, 0.0));
		Stamp.Radius = 20.0f;
		Stamp.Weight = 0.5f;
		Stamp.Direction = Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Facing;
		Stamp.Z = Place.GetLocation().Z;
		return Stamp;
	}

	void WheelStamps(const FTransform& Place, const double Length, const double Width, const double Speed, const double Dt, TArray<FDreamCityTrailStamp>& Out)
	{
		const FVector2D Facing = FVector2D(Place.GetUnitAxis(EAxis::X)).GetSafeNormal();
		const FVector2D Side(-Facing.Y, Facing.X);
		const FVector2D Middle(Place.GetLocation());
		const FVector2D Back = Facing * (FMath::Max(Speed, 0.0) * FMath::Max(Dt, 0.0));
		const double Along = Length * 0.25;
		const double Across = FMath::Max(Width * 0.5 - 15.0, 0.0);
		for (const double A : { Along, -Along })
		{
			for (const double S : { Across, -Across })
			{
				FDreamCityTrailStamp& Wheel = Out.AddDefaulted_GetRef();
				Wheel.To = Middle + Facing * A + Side * S;
				Wheel.From = Wheel.To - Back;
				Wheel.Radius = 15.0f;
				Wheel.Weight = 1.0f;
				Wheel.Direction = Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Facing;
				Wheel.Z = Place.GetLocation().Z;
			}
		}
	}

	int32 MaxPeople()
	{
		return FMath::Max(0, DreamCityTrailsPrivate::CVarMaxPeople.GetValueOnGameThread());
	}

	int32 MaxVehicles()
	{
		return FMath::Max(0, DreamCityTrailsPrivate::CVarMaxVehicles.GetValueOnGameThread());
	}

	bool CrowdWrites()
	{
		return DreamCityTrailsPrivate::CVarCrowdWrites.GetValueOnGameThread() != 0;
	}

	bool VehiclesWrite()
	{
		return DreamCityTrailsPrivate::CVarVehiclesWrite.GetValueOnGameThread() != 0;
	}

	void KeepNearest(TArray<FDreamCityTrailStamp>& Candidates, const FVector2D& Centre, const int32 Most)
	{
		if (Candidates.Num() <= Most)
		{
			return;
		}
		TArray<int32> Order;
		Order.Reserve(Candidates.Num());
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.StableSort([&Candidates, &Centre](const int32 A, const int32 B)
		{
			return FVector2D::DistSquared(Candidates[A].To, Centre) < FVector2D::DistSquared(Candidates[B].To, Centre);
		});
		Order.SetNum(FMath::Max(0, Most));
		Order.Sort();
		TArray<FDreamCityTrailStamp> Kept;
		Kept.Reserve(Order.Num());
		for (const int32 Index : Order)
		{
			Kept.Add(Candidates[Index]);
		}
		Candidates = MoveTemp(Kept);
	}

	bool PawnStamp(const APawn& Pawn, const FVector& From, const float Weight, FDreamCityTrailStamp& Out)
	{
		const UWorld* World = Pawn.GetWorld();
		const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Pawn.GetRootComponent());
		const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
		const FVector At = Pawn.GetActorLocation();
		bool bOnGround = false;
		if (const ACharacter* Character = Cast<ACharacter>(&Pawn); Character && Character->GetCharacterMovement())
		{
			bOnGround = Character->GetCharacterMovement()->IsMovingOnGround();
		}
		else if (World)
		{
			// No walking to ask: on the ground where the ground is within 50 cm of its feet.
			FHitResult Hit;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(DreamCityTrails), false, &Pawn);
			bOnGround = World->LineTraceSingleByChannel(Hit, At, At - FVector(0.0, 0.0, HalfHeight + 50.0), ECC_Visibility, Query);
		}
		if (!bOnGround)
		{
			return false;
		}
		Out.From = FVector2D(From);
		Out.To = FVector2D(At);
		Out.Radius = (Capsule ? Capsule->GetScaledCapsuleRadius() : 34.0f) * 0.6f;
		Out.Z = At.Z - HalfHeight;
		Out.Weight = FMath::Clamp(Weight, 0.0f, 1.0f);
		const FVector2D Velocity(Pawn.GetVelocity());
		Out.Direction = Velocity.Size() > 10.0 ? Velocity.GetSafeNormal() : FVector2D(Pawn.GetActorForwardVector()).GetSafeNormal();
		if (Out.Direction.IsNearlyZero())
		{
			Out.Direction = FVector2D(1.0, 0.0);
		}
		return true;
	}
}

bool UDreamCityTrailsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UDreamCityTrailsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bStarted = true;
	bResetDue = true;
	// This frame's feet and wheels in the screen's corner, while DreamCity.Trails.Debug says.
	DebugDraw = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateWeakLambda(this, [this](UCanvas* Canvas, APlayerController*)
	{
		if (Canvas && Stamps && DreamCityTrailsPrivate::CVarDebug.GetValueOnGameThread() != 0)
		{
			const float Side = FMath::Min(Canvas->ClipX, Canvas->ClipY) * 0.3f;
			Canvas->K2_DrawTexture(Stamps, FVector2D(Canvas->ClipX - Side - 16.0f, 16.0f), FVector2D(Side, Side), FVector2D::ZeroVector);
		}
	}));
}

void UDreamCityTrailsSubsystem::Deinitialize()
{
	UDebugDrawService::Unregister(DebugDraw);
	SetCollection(false);
	Super::Deinitialize();
}

bool UDreamCityTrailsSubsystem::IsTickableWhenPaused() const
{
	return DreamCityTrailsPrivate::CVarTickWhenPaused.GetValueOnGameThread() != 0;
}

TStatId UDreamCityTrailsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityTrailsSubsystem, STATGROUP_Tickables);
}

void UDreamCityTrailsSubsystem::Reset()
{
	bResetDue = true;
}

bool UDreamCityTrailsSubsystem::Ready()
{
	using namespace DreamCityTrailsPrivate;
	using namespace DreamCity::Trails;
	if (!Map)
	{
		Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
		StampMaterial = LoadObject<UMaterialInterface>(nullptr, StampMaterialPath);
		UMaterialInterface* MergeMaterial = LoadObject<UMaterialInterface>(nullptr, MergeMaterialPath);
		Merge = MergeMaterial ? UMaterialInstanceDynamic::Create(MergeMaterial, this) : nullptr;
		if (!Map || !StampMaterial || !Merge)
		{
			Map = nullptr;
			if (!bSaidMissing)
			{
				bSaidMissing = true;
				UE_LOG(LogDreamCity, Warning, TEXT("DCR1001: the trodden ground's map or its materials are not there (%s, %s, %s): the plugin's materials ")
					TEXT("were not made, or the game was packaged without them. Nothing is trodden on."), MapPath, StampMaterialPath, MergeMaterialPath);
			}
			return false;
		}
	}
	const int32 Size = FMath::Max(2, CVarSize.GetValueOnGameThread() & ~1);
	if (Map->SizeX != Size || !History || History->SizeX != Size)
	{
		Map->ResizeTarget(Size, Size);
		History = MakeTarget(this, TEXT("DreamCityTrailsHistory"), Size, RTF_RGBA32f);
		Stamps = MakeTarget(this, TEXT("DreamCityTrailsStamps"), Size, RTF_RGBA16f);
		bResetDue = true;
	}
	return true;
}

FVector2D UDreamCityTrailsSubsystem::View() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		return FVector2D(Player->PlayerCameraManager->GetCameraLocation());
	}
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	return Pawn ? FVector2D(Pawn->GetActorLocation()) : Grid.Centre();
}

void UDreamCityTrailsSubsystem::SetCollection(const bool bOn) const
{
	using namespace DreamCity::Trails;
	UWorld* World = GetWorld();
	UMaterialParameterCollection* Parameters = DreamCityTrailsPrivate::Collection();
	if (!World || !Parameters)
	{
		return;
	}
	const FVector2D Centre = Grid.Centre();
	UKismetMaterialLibrary::SetVectorParameterValue(World, Parameters, Parameter,
		FLinearColor(static_cast<float>(Centre.X), static_cast<float>(Centre.Y), static_cast<float>(Grid.Extent()), bOn ? 1.0f : 0.0f));
	UKismetMaterialLibrary::SetScalarParameterValue(World, Parameters, NowParameter, Now);
}

void UDreamCityTrailsSubsystem::Tick(const float DeltaTime)
{
	using namespace DreamCityTrailsPrivate;
	using namespace DreamCity::Trails;
	UWorld* World = GetWorld();
	if (!bStarted || !World)
	{
		return;
	}
	const float Was = Now;
	Now = static_cast<float>(World->GetTimeSeconds());
	if (CVarTrails.GetValueOnGameThread() == 0 || !Ready())
	{
		SetCollection(false);
		return;
	}
	const float MaxAge = FMath::Max(0.1f, CVarMaxAge.GetValueOnGameThread());
	const FGrid Next = GridAt(View(), Map->SizeX, FMath::Max(1.0, static_cast<double>(CVarExtent.GetValueOnGameThread()) * 100.0));
	if (Now < Was || Next.CellSize != Grid.CellSize)
	{
		// The game's time went back -- a game loaded -- or the map was made another size.
		bResetDue = true;
	}
	if (bResetDue)
	{
		UKismetRenderingLibrary::ClearRenderTarget2D(World, Map, FLinearColor(Now - MaxAge, 0.0f, 0.0f, 0.0f));
		Grid = Next;
		bResetDue = false;
	}

	// The player first, then what else treads here.
	TArray<FDreamCityTrailStamp> Pieces;
	{
		SCOPE_CYCLE_COUNTER(STAT_DreamCityTrailsGather);
		LastStamps.Reset();
		APawn* Pawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		if (Pawn != Walker.Get())
		{
			Walker = Pawn;
			WalkerWas = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		}
		if (Pawn)
		{
			FDreamCityTrailStamp Player;
			if (PawnStamp(*Pawn, WalkerWas, CVarPlayerWeight.GetValueOnGameThread(), Player))
			{
				Pieces.Add(Player);
				LastStamps.Emplace(TEXT("Player"), 1);
			}
			WalkerWas = Pawn->GetActorLocation();
		}
		double Feet = FDreamCityTrailStamp::UnknownZ;
		if (Pawn)
		{
			const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent());
			Feet = Pawn->GetActorLocation().Z - (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f);
		}
		StampsNear(*World, Next.Centre(), Next.Extent(), FMath::Max(0, CVarMaxStamps.GetValueOnGameThread() - Pieces.Num()), Pieces, &LastStamps,
			Feet, FMath::Max(0.0f, CVarHeightReach.GetValueOnGameThread()));
	}
	const FIntPoint Shift = Next.Origin - Grid.Origin;
	Grid = Next;
	SET_DWORD_STAT(STAT_DreamCityTrailsStamps, Pieces.Num());
	{
		SCOPE_CYCLE_COUNTER(STAT_DreamCityTrailsDraw);
		Draw(Pieces, Shift);
	}
	// Said once a world: that it draws, and when something first treads.
	if (!bSaidDrawing || (!bSaidTrodden && !Pieces.IsEmpty()))
	{
		UE_LOG(LogDreamCity, Log, TEXT("Dream City trails: drawing %d cells across %.0f m round (%.0f, %.0f) cm, %d pieces this frame"),
			Grid.Size, Grid.Extent() / 100.0, Grid.Centre().X, Grid.Centre().Y, Pieces.Num());
		bSaidTrodden |= !Pieces.IsEmpty();
		bSaidDrawing = true;
	}
	SetCollection(true);
}

void UDreamCityTrailsSubsystem::Draw(const TConstArrayView<FDreamCityTrailStamp> Pieces, const FIntPoint Shift)
{
	DreamCity::Trails::FPasses Passes;
	Passes.Map = Map;
	Passes.History = History;
	Passes.Stamps = Stamps;
	Passes.StampMaterial = StampMaterial;
	Passes.Merge = Merge;
	const float MaxAge = FMath::Max(0.1f, DreamCityTrailsPrivate::CVarMaxAge.GetValueOnGameThread());
	DreamCity::Trails::DrawPasses(GetWorld(), Passes, Grid, Pieces, Shift, Now, Now - MaxAge);
}

void UDreamCityTrailWriterComponent::OnRegister()
{
	Super::OnRegister();
	UWorld* World = GetWorld();
	if (!World || IsTemplate())
	{
		return;
	}
	WriterName = FName(*FString::Printf(TEXT("Writer_%u"), GetUniqueID()));
	bWas = false;
	const TWeakObjectPtr<UDreamCityTrailWriterComponent> Weak(this);
	DreamCity::Trails::AddWriter(World, WriterName, [Weak](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		FDreamCityTrailStamp Stamp;
		if (UDreamCityTrailWriterComponent* Writer = Weak.Get(); Writer && Writer->Stamp(Stamp))
		{
			Out.Add(Stamp);
		}
	});
}

void UDreamCityTrailWriterComponent::OnUnregister()
{
	DreamCity::Trails::RemoveWriter(GetWorld(), WriterName);
	Super::OnUnregister();
}

bool UDreamCityTrailWriterComponent::Stamp(FDreamCityTrailStamp& Out)
{
	const AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}
	const FVector At = Owner->GetActorLocation();
	const FVector From = bWas ? Was : At;
	Was = At;
	bWas = true;
	FVector Origin;
	FVector Extent;
	Owner->GetActorBounds(true, Origin, Extent);
	const double Feet = Extent.IsNearlyZero() ? At.Z : Origin.Z - Extent.Z;
	if (bOnGround)
	{
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(DreamCityTrailWriter), false, Owner);
		if (!World->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Feet + 10.0), FVector(At.X, At.Y, Feet - 50.0), ECC_Visibility, Query))
		{
			return false;
		}
	}
	Out.From = FVector2D(From);
	Out.To = FVector2D(At);
	Out.Radius = Radius;
	Out.Weight = FMath::Clamp(Weight, 0.0f, 1.0f);
	const FVector2D Velocity(Owner->GetVelocity());
	const FVector2D Moved = Out.To - Out.From;
	Out.Direction = Velocity.Size() > 10.0 ? Velocity.GetSafeNormal() : !Moved.IsNearlyZero() ? Moved.GetSafeNormal() : FVector2D(Owner->GetActorForwardVector()).GetSafeNormal();
	if (Out.Direction.IsNearlyZero())
	{
		Out.Direction = FVector2D(1.0, 0.0);
	}
	Out.Z = Feet;
	return true;
}
