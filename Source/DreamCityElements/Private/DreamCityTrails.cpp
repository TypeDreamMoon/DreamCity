// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrails.h"

#include "Components/CapsuleComponent.h"
#include "Debug/DebugDrawService.h"
#include "DreamCityAmbience.h"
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
#include "Materials/MaterialParameterCollection.h"
#include "DreamCityTrailsRulesCpp.h"
#include "DreamCityTrailsShaders.h"
#include "RenderGraphBuilder.h"
#include "RenderTargetPool.h"
#include "RHI.h"
#include "SceneViewExtension.h"
#include "RenderingThread.h"
#include "TextureResource.h"

// What the trodden ground costs a frame on the game thread: stat DreamCityTrails.
DECLARE_STATS_GROUP(TEXT("DreamCityTrails"), STATGROUP_DreamCityTrails, STATCAT_Advanced);
DECLARE_CYCLE_STAT(TEXT("Gather what treads"), STAT_DreamCityTrailsGather, STATGROUP_DreamCityTrails);
DECLARE_CYCLE_STAT(TEXT("Hand the frame over"), STAT_DreamCityTrailsDraw, STATGROUP_DreamCityTrails);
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
	TAutoConsoleVariable<int32> CVarCrowdEvery(TEXT("DreamCity.Trails.Writers.CrowdEvery"), 2,
		TEXT("Every how many frames a city's person treads, each frame a share of them, a piece that many frames long (1: every frame)."));
	TAutoConsoleVariable<int32> CVarVehiclesWrite(TEXT("DreamCity.Trails.Writers.Vehicles"), 1,
		TEXT("1: a city's vehicles' wheels tread on the trodden ground; 0: they do not."));
	TAutoConsoleVariable<float> CVarHeightReach(TEXT("DreamCity.Trails.HeightReach"), 300.0f,
		TEXT("How far above or below the player's feet, cm, what treads still treads on the map: the map is flat, so one on a bridge ")
		TEXT("over the player, or on a street under the player's, does not."));
	TAutoConsoleVariable<int32> CVarTickWhenPaused(TEXT("DreamCity.Trails.TickWhenPaused"), 0,
		TEXT("1 draws the trodden ground on while the game is paused, as a measure that pauses it to measure it needs ")
		TEXT("(DreamCity.Far.Measure); 0, as a game wants, not."));
	TAutoConsoleVariable<int32> CVarDebug(TEXT("DreamCity.Trails.Debug"), 0,
		TEXT("1 draws the trodden ground's map in the screen's corner."));

	TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Trails::FWriter>>& Writers()
	{
		static TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Trails::FWriter>> Kept;
		return Kept;
	}

	UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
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
		Grid.Size = FMath::Max(DreamCity::TrailsShaders::TileCells, Size & ~1);
		Grid.CellSize = Extent / Grid.Size;
		Grid.Origin = FIntPoint(FMath::RoundToInt(View.X / Grid.CellSize), FMath::RoundToInt(View.Y / Grid.CellSize));
		return Grid;
	}

	float CoverageOf(const float Distance)
	{
		return DreamCityTrailsRules::DreamCityTrailsCoverage(Distance);
	}

	float Coverage(const FVector2D& At, const FDreamCityTrailStamp& Stamp)
	{
		if (Stamp.Radius <= 0.0f)
		{
			return 0.0f;
		}
		// From the stamp's start, in floats, as the shader works in cells from the window's corner.
		const FVector2D P = At - Stamp.From;
		const FVector2D B = Stamp.To - Stamp.From;
		return CoverageOf(DreamCityTrailsRules::DreamCityTrailsSegmentDistance(static_cast<float>(P.X), static_cast<float>(P.Y), 0.0f, 0.0f,
			static_cast<float>(B.X), static_cast<float>(B.Y)) / Stamp.Radius);
	}

	FDreamCityTrailsStampGPU LocalStamp(const FGrid& Grid, const FDreamCityTrailStamp& Stamp)
	{
		const FVector2D Corner = FVector2D(Grid.WindowStart()) * Grid.CellSize;
		const FVector2D From = (Stamp.From - Corner) / Grid.CellSize;
		const FVector2D To = (Stamp.To - Corner) / Grid.CellSize;
		FVector2D Direction = Stamp.Direction.GetSafeNormal();
		if (Direction.IsNearlyZero())
		{
			Direction = FVector2D(1.0, 0.0);
		}
		FDreamCityTrailsStampGPU Out;
		Out.FromX = static_cast<float>(From.X);
		Out.FromY = static_cast<float>(From.Y);
		Out.ToX = static_cast<float>(To.X);
		Out.ToY = static_cast<float>(To.Y);
		Out.Radius = static_cast<float>(Stamp.Radius / Grid.CellSize);
		Out.Weight = FMath::Clamp(Stamp.Weight, 0.0f, 1.0f);
		Out.DirectionX = static_cast<float>(Direction.X);
		Out.DirectionY = static_cast<float>(Direction.Y);
		return Out;
	}

	void BuildTiles(const int32 Size, const TConstArrayView<FDreamCityTrailsStampGPU> Locals, TArray<FUintVector2>& OutRanges, TArray<uint32>& OutTileStamps)
	{
		const int32 Across = FMath::DivideAndRoundUp(Size, TrailsShaders::TileCells);
		TArray<TArray<uint32, TInlineAllocator<4>>> Lists;
		Lists.SetNum(Across * Across);
		for (int32 Index = 0; Index < Locals.Num(); ++Index)
		{
			const FDreamCityTrailsStampGPU& Each = Locals[Index];
			if (Each.Radius <= 0.0f || Each.Weight <= 0.0f)
			{
				continue;
			}
			// The cells whose middles its radius reaches, and a cell more each way: a tile too many never matters.
			const FIntPoint Low(FMath::FloorToInt(FMath::Min(Each.FromX, Each.ToX) - Each.Radius - 0.5f) - 1, FMath::FloorToInt(FMath::Min(Each.FromY, Each.ToY) - Each.Radius - 0.5f) - 1);
			const FIntPoint High(FMath::CeilToInt(FMath::Max(Each.FromX, Each.ToX) + Each.Radius - 0.5f) + 1, FMath::CeilToInt(FMath::Max(Each.FromY, Each.ToY) + Each.Radius - 0.5f) + 1);
			if (High.X < 0 || High.Y < 0 || Low.X >= Size || Low.Y >= Size)
			{
				continue;
			}
			const FIntPoint TileLow(FMath::Max(Low.X, 0) / TrailsShaders::TileCells, FMath::Max(Low.Y, 0) / TrailsShaders::TileCells);
			const FIntPoint TileHigh(FMath::Min(High.X, Size - 1) / TrailsShaders::TileCells, FMath::Min(High.Y, Size - 1) / TrailsShaders::TileCells);
			for (int32 Y = TileLow.Y; Y <= TileHigh.Y; ++Y)
			{
				for (int32 X = TileLow.X; X <= TileHigh.X; ++X)
				{
					Lists[Y * Across + X].Add(static_cast<uint32>(Index));
				}
			}
		}
		OutRanges.SetNumUninitialized(Lists.Num());
		OutTileStamps.Reset();
		for (int32 Tile = 0; Tile < Lists.Num(); ++Tile)
		{
			OutRanges[Tile] = FUintVector2(static_cast<uint32>(OutTileStamps.Num()), static_cast<uint32>(Lists[Tile].Num()));
			OutTileStamps.Append(Lists[Tile]);
		}
	}

	const FDreamCityTrailCell* FMap::At(const FIntPoint Index) const
	{
		using namespace DreamCityTrailsRules;
		if (Index.X < 0 || Index.Y < 0 || Index.X >= Grid.Size || Index.Y >= Grid.Size || Cells.Num() != Grid.Size * Grid.Size)
		{
			return nullptr;
		}
		const FIntPoint Start = Grid.WindowStart();
		return &Cells[DreamCityTrailsTexel(Start.Y + Index.Y, Grid.Size) * Grid.Size + DreamCityTrailsTexel(Start.X + Index.X, Grid.Size)];
	}

	void Reset(FMap& Map, const FGrid& Grid, const float Now, const float MaxAge)
	{
		Map.Grid = Grid;
		FDreamCityTrailCell Never;
		Never.T = Now - MaxAge;
		Map.Cells.Init(Never, Grid.Size * Grid.Size);
	}

	void Step(FMap& Map, const FGrid& Grid, const TConstArrayView<FDreamCityTrailStamp> Stamps, const float Now, const float MaxAge, const int32 Sweep)
	{
		using namespace DreamCityTrailsRules;
		if (Map.Grid.Size != Grid.Size || Map.Grid.CellSize != Grid.CellSize || Map.Cells.Num() != Grid.Size * Grid.Size)
		{
			Reset(Map, Grid, Now, MaxAge);
		}
		// Thread by thread as the shader goes (DreamCityTrails.usf): each texel's cell now and before, its pieces, its sweep.
		const float Floor = Now - MaxAge;
		TArray<FDreamCityTrailsStampGPU> Locals;
		Locals.Reserve(Stamps.Num());
		for (const FDreamCityTrailStamp& Each : Stamps)
		{
			Locals.Add(LocalStamp(Grid, Each));
		}
		const int32 Size = Grid.Size;
		const FIntPoint Start = Grid.WindowStart();
		const FIntPoint Previous = Map.Grid.WindowStart();
		for (int32 Ty = 0; Ty < Size; ++Ty)
		{
			for (int32 Tx = 0; Tx < Size; ++Tx)
			{
				const int32 Ix = DreamCityTrailsTexel(Tx - DreamCityTrailsTexel(Start.X, Size), Size);
				const int32 Iy = DreamCityTrailsTexel(Ty - DreamCityTrailsTexel(Start.Y, Size), Size);
				const int32 Px = DreamCityTrailsTexel(Tx - DreamCityTrailsTexel(Previous.X, Size), Size);
				const int32 Py = DreamCityTrailsTexel(Ty - DreamCityTrailsTexel(Previous.Y, Size), Size);
				const bool bExposed = Previous.X + Px != Start.X + Ix || Previous.Y + Py != Start.Y + Iy;
				const bool bSweep = Ty % TrailsShaders::SweepBands == Sweep;
				FDreamCityTrailCell& Cell = Map.Cells[Ty * Size + Tx];
				FDreamCityTrailCell Was = Cell;
				if (bExposed)
				{
					Was = FDreamCityTrailCell();
					Was.T = Floor;
				}
				const float CentreX = static_cast<float>(Ix) + 0.5f;
				const float CentreY = static_cast<float>(Iy) + 0.5f;
				float Weight = 0.0f;
				float PushX = 0.0f;
				float PushY = 0.0f;
				for (const FDreamCityTrailsStampGPU& Piece : Locals)
				{
					if (Piece.Radius <= 0.0f || Piece.Weight <= 0.0f)
					{
						continue;
					}
					const float On = Piece.Weight * DreamCityTrailsCoverage(DreamCityTrailsSegmentDistance(CentreX, CentreY, Piece.FromX, Piece.FromY, Piece.ToX, Piece.ToY) / Piece.Radius);
					Weight += On;
					PushX += On * Piece.DirectionX;
					PushY += On * Piece.DirectionY;
				}
				if (DreamCityTrailsTrodden(Weight))
				{
					DreamCityTrailsClampPush(PushX, PushY);
					DreamCityTrailsKeepHeavier(Now - Was.T, Was.Push.X, Was.Push.Y, PushX, PushY);
					Cell.T = Now;
					Cell.Push = FVector2f(PushX, PushY);
				}
				else if (bSweep)
				{
					Was.T = max(Was.T, Floor);
					Cell = Was;
				}
				else if (bExposed)
				{
					Cell = Was;
				}
			}
		}
		Map.Grid = Grid;
	}

	float AgeAt(const FDreamCityTrailCell& Cell, const float Now, const float MaxAge)
	{
		return FMath::Min(Now - Cell.T, MaxAge);
	}

	float Bend(const float Age, const float Weight, const float ReboundTime, const float Overshoot, const float BendSteps)
	{
		return DreamCityTrailsRules::DreamCityTrailsBend(Age, Weight, ReboundTime, Overshoot, BendSteps);
	}

	float Fresh(const float Age, const float Weight, const float Recover)
	{
		return DreamCityTrailsRules::DreamCityTrailsFresh(Age, Weight, Recover);
	}

	float TroddenCover(const float Cover, const float FreshNow, const float PileUp)
	{
		return DreamCityTrailsRules::DreamCityTrailsTroddenCover(Cover, FreshNow, PileUp);
	}

	float Trampled(const float FreshNow, const float Darken)
	{
		return DreamCityTrailsRules::DreamCityTrailsTrampled(FreshNow, Darken);
	}

	void RenderFrame(FRDGBuilder& Graph, FRHITexture* Target, const FFrameToDraw& Frame, FRenderState& State)
	{
		// A map made with no unordered access cannot be drawn into: left as it is rather than asserted on.
		if (!Target || !EnumHasAnyFlags(Target->GetFlags(), ETextureCreateFlags::UAV))
		{
			return;
		}
		TArray<FDreamCityTrailsStampGPU> Locals;
		Locals.Reserve(Frame.Stamps.Num());
		for (const FDreamCityTrailStamp& Each : Frame.Stamps)
		{
			Locals.Add(LocalStamp(Frame.Grid, Each));
		}
		TArray<FUintVector2> Ranges;
		TArray<uint32> TileStamps;
		BuildTiles(Frame.Grid.Size, Locals, Ranges, TileStamps);
		const FRDGTextureRef Map = Graph.RegisterExternalTexture(CreateRenderTarget(Target, TEXT("RT_DreamCityTrails")));
		FDreamCityTrailsPassInputs Inputs;
		Inputs.Map = Map;
		Inputs.Stamps = Locals;
		Inputs.TileRanges = Ranges;
		Inputs.TileStamps = TileStamps;
		Inputs.WindowStart = Frame.Grid.WindowStart();
		Inputs.PreviousStart = State.PreviousStart;
		Inputs.bHasPrevious = State.bHasPrevious && !Frame.bReset;
		Inputs.bReset = Frame.bReset;
		Inputs.Size = Frame.Grid.Size;
		Inputs.Sweep = Frame.Sweep;
		Inputs.Now = Frame.Now;
		Inputs.Floor = Frame.Floor;
		TrailsShaders::AddPass(Graph, Inputs);
		// The scene's materials read it as any texture, where the graph does not follow it.
		Graph.SetTextureAccessFinal(Map, ERHIAccess::SRVMask);
		State.PreviousStart = Inputs.WindowStart;
		State.bHasPrevious = true;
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

	int32 CrowdEvery()
	{
		return FMath::Clamp(DreamCityTrailsPrivate::CVarCrowdEvery.GetValueOnGameThread(), 1, 8);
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

namespace DreamCityTrailsPrivate
{
	/** Draws the trodden ground's latest frame into the frame's own graph, before the scene, for its world's views: once a
	 *  frame however many view families there are (split screens, scene captures) -- the first takes the frame, the others find
	 *  none -- and not at all in a frame its world handed it none (paused, or not ticked). */
	class FDreamCityTrailsViewExtension final : public FWorldSceneViewExtension
	{
	public:
		FDreamCityTrailsViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld)
			: FWorldSceneViewExtension(AutoRegister, InWorld)
		{
		}

		virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& Graph, FSceneViewFamily& Family) override
		{
			DrawPending(Graph);
		}

		/** The render thread's: the frame to draw next and the target it is drawn into, and where the window was. */
		void Hand(DreamCity::Trails::FFrameToDraw&& Frame, FTextureRenderTargetResource* InTarget)
		{
			// A reset not yet drawn stays due under the frame that comes after it.
			const bool bResetDue = Pending.IsSet() && Pending->bReset;
			Pending = MoveTemp(Frame);
			Pending->bReset |= bResetDue;
			Target = InTarget;
		}

		void DrawPending(FRDGBuilder& Graph)
		{
			if (!Pending.IsSet() || !Target)
			{
				return;
			}
			DreamCity::Trails::RenderFrame(Graph, Target->GetRenderTargetTexture(), *Pending, State);
			Pending.Reset();
		}

	private:
		TOptional<DreamCity::Trails::FFrameToDraw> Pending;
		FTextureRenderTargetResource* Target = nullptr;
		DreamCity::Trails::FRenderState State;
	};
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
	Extension = FSceneViewExtensions::NewExtension<DreamCityTrailsPrivate::FDreamCityTrailsViewExtension>(&InWorld);
	// The map in the screen's corner while DreamCity.Trails.Debug says: bright where trodden on lately.
	DebugDraw = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateWeakLambda(this, [this](UCanvas* Canvas, APlayerController*)
	{
		if (Canvas && Map && DreamCityTrailsPrivate::CVarDebug.GetValueOnGameThread() != 0)
		{
			const float Side = FMath::Min(Canvas->ClipX, Canvas->ClipY) * 0.3f;
			Canvas->K2_DrawTexture(Map, FVector2D(Canvas->ClipX - Side - 16.0f, 16.0f), FVector2D(Side, Side), FVector2D::ZeroVector);
		}
	}));
}

void UDreamCityTrailsSubsystem::Deinitialize()
{
	UDebugDrawService::Unregister(DebugDraw);
	SetCollection(false);
	Extension.Reset();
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
	using namespace DreamCity::Trails;
	// Nothing to draw with under the null RHI; and a device that cannot draw it is told of once.
	if (GUsingNullRHI)
	{
		return false;
	}
	static const bool bSupported = DreamCity::TrailsShaders::IsSupported(GMaxRHIShaderPlatform) && RHIIsTypedUAVLoadSupported(PF_A32B32G32R32F);
	if (!bSupported)
	{
		if (!bSaidUnsupported)
		{
			bSaidUnsupported = true;
			UE_LOG(LogDreamCity, Warning, TEXT("DCR1002: this device cannot draw the trodden ground (it needs compute shaders and RGBA32F's typed ")
				TEXT("loads in them): nothing is trodden on, every material drawn as with none."));
		}
		return false;
	}
	if (!Map)
	{
		Map = LoadObject<UTextureRenderTarget2D>(nullptr, MapPath);
		if (!Map)
		{
			if (!bSaidMissing)
			{
				bSaidMissing = true;
				UE_LOG(LogDreamCity, Warning, TEXT("DCR1001: the trodden ground's map is not there (%s): the plugin's materials were not made, or the ")
					TEXT("game was packaged without them. Nothing is trodden on."), MapPath);
			}
			return false;
		}
		if (!Map->bSupportsUAV)
		{
			// An older map, made before it was drawn by a compute shader.
			Map->bSupportsUAV = true;
			Map->UpdateResourceImmediate(false);
		}
	}
	const int32 Size = FMath::Max(DreamCity::TrailsShaders::TileCells, DreamCityTrailsPrivate::CVarSize.GetValueOnGameThread() & ~1);
	if (Map->SizeX != Size)
	{
		Map->ResizeTarget(Size, Size);
		bResetDue = true;
	}
	return Extension.IsValid();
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

void UDreamCityTrailsSubsystem::SetCollection(const bool bOn)
{
	using namespace DreamCity::Trails;
	UWorld* World = GetWorld();
	UMaterialParameterCollection* Parameters = DreamCityTrailsPrivate::Collection();
	if (!World || !Parameters)
	{
		return;
	}
	// Where the map is changes only as it moves; its time every frame.
	const FVector2D Centre = Grid.Centre();
	const FLinearColor Where(static_cast<float>(Centre.X), static_cast<float>(Centre.Y), static_cast<float>(Grid.Extent()), bOn ? 1.0f : 0.0f);
	if (!bSetWhere || Where != LastWhere)
	{
		UKismetMaterialLibrary::SetVectorParameterValue(World, Parameters, Parameter, Where);
		LastWhere = Where;
		bSetWhere = true;
	}
	UKismetMaterialLibrary::SetScalarParameterValue(World, Parameters, NowParameter, Now);
}

void UDreamCityTrailsSubsystem::Tick(const float DeltaTime)
{
	using namespace DreamCity::Trails;
	UWorld* World = GetWorld();
	if (!bStarted || !World)
	{
		return;
	}
	const float Was = Now;
	Now = static_cast<float>(World->GetTimeSeconds());
	// Off by the console or where the ambience keeps the trodden ground off: nothing stamped, nothing drawn.
	if (DreamCityTrailsPrivate::CVarTrails.GetValueOnGameThread() == 0 || !DreamCity::Ambience::Of(World).bTrails || !Ready())
	{
		LastStamps.Reset();
		SetCollection(false);
		return;
	}
	const float MaxAge = FMath::Max(0.1f, DreamCityTrailsPrivate::CVarMaxAge.GetValueOnGameThread());
	const FGrid Next = GridAt(View(), Map->SizeX, FMath::Max(1.0, static_cast<double>(DreamCityTrailsPrivate::CVarExtent.GetValueOnGameThread()) * 100.0));
	if (Now < Was || Next.CellSize != Grid.CellSize)
	{
		// The game's time went back -- a game loaded -- or the map was made another size.
		bResetDue = true;
	}

	// The player first, then what else treads here.
	FFrameToDraw Frame;
	{
		SCOPE_CYCLE_COUNTER(STAT_DreamCityTrailsGather);
		LastStamps.Reset();
		APawn* Pawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		if (Pawn != Walker.Get())
		{
			Walker = Pawn;
			WalkerWas = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		}
		double Feet = FDreamCityTrailStamp::UnknownZ;
		if (Pawn)
		{
			FDreamCityTrailStamp Player;
			if (PawnStamp(*Pawn, WalkerWas, DreamCityTrailsPrivate::CVarPlayerWeight.GetValueOnGameThread(), Player))
			{
				Frame.Stamps.Add(Player);
				LastStamps.Emplace(TEXT("Player"), 1);
			}
			WalkerWas = Pawn->GetActorLocation();
			const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent());
			Feet = Pawn->GetActorLocation().Z - (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f);
		}
		StampsNear(*World, Next.Centre(), Next.Extent(), FMath::Max(0, DreamCityTrailsPrivate::CVarMaxStamps.GetValueOnGameThread() - Frame.Stamps.Num()), Frame.Stamps, &LastStamps,
			Feet, FMath::Max(0.0f, DreamCityTrailsPrivate::CVarHeightReach.GetValueOnGameThread()));
	}
	SET_DWORD_STAT(STAT_DreamCityTrailsStamps, Frame.Stamps.Num());
	Grid = Next;
	{
		// Handed to the render thread whole, moved, not copied; drawn there into the frame's graph by the view extension.
		SCOPE_CYCLE_COUNTER(STAT_DreamCityTrailsDraw);
		Frame.Grid = Grid;
		Frame.Now = Now;
		Frame.Floor = Now - MaxAge;
		Frame.Sweep = static_cast<int32>(Sweeps++ % DreamCity::TrailsShaders::SweepBands);
		Frame.bReset = bResetDue;
		bResetDue = false;
		const int32 Pieces = Frame.Stamps.Num();
		ENQUEUE_RENDER_COMMAND(DreamCityTrailsFrame)([Into = Extension, Target = Map->GameThread_GetRenderTargetResource(), Frame = MoveTemp(Frame)](FRHICommandListImmediate&) mutable
		{
			Into->Hand(MoveTemp(Frame), Target);
		});
		if (!bSaidDrawing || (!bSaidTrodden && Pieces > 0))
		{
			UE_LOG(LogDreamCity, Log, TEXT("Dream City trails: drawing %d cells across %.0f m round (%.0f, %.0f) cm, %d pieces this frame"),
				Grid.Size, Grid.Extent() / 100.0, Grid.Centre().X, Grid.Centre().Y, Pieces);
			bSaidTrodden |= Pieces > 0;
			bSaidDrawing = true;
		}
	}
	SetCollection(true);
}

void UDreamCityTrailsSubsystem::DrawPendingNow()
{
	if (!Extension.IsValid())
	{
		return;
	}
	ENQUEUE_RENDER_COMMAND(DreamCityTrailsDrawNow)([Into = Extension](FRHICommandListImmediate& RHICmdList)
	{
		FRDGBuilder Graph(RHICmdList);
		Into->DrawPending(Graph);
		Graph.Execute();
	});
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
	SaidFrame = MAX_uint64;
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
	if (!Owner || !GetWorld())
	{
		return false;
	}
	const FVector At = Owner->GetActorLocation();
	if (SaidFrame != GFrameCounter || SaidAt != At)
	{
		bSaid = Tread(Said);
		SaidFrame = GFrameCounter;
		SaidAt = At;
	}
	if (bSaid)
	{
		Out = Said;
	}
	return bSaid;
}

bool UDreamCityTrailWriterComponent::Tread(FDreamCityTrailStamp& Out)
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
