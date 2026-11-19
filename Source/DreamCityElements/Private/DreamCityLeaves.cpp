// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLeaves.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityNight.h"
#include "Engine/Texture2D.h"
#include "DreamCityLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraSystem.h"

namespace DreamCityLeavesPrivate
{
	/** Over each city's own, to weigh what the leaves cost: how many trees' leaves fall at once, and how many lie on the ground
	 *  round the view; 0 for none, -1 as each city's leaves say. */
	TAutoConsoleVariable<int32> CVarTrees(TEXT("DreamCity.Leaves.Trees"), -1,
		TEXT("How many trees' leaves fall at once near the view in every city, over its own MaxTrees, up to 32: 0 for none; -1, as each city's says."));
	TAutoConsoleVariable<int32> CVarGround(TEXT("DreamCity.Leaves.Ground"), -1,
		TEXT("How many fallen leaves lie on the ground round the view in every city, over its own GroundBudget: 0 for none; -1, as each city's says."));

	/** What each city's leaves draw now, into the log. */
	FAutoConsoleCommandWithWorld CommandReport(TEXT("DreamCity.Leaves.Report"),
		TEXT("Says, of each city in the world, how many trees it marks, from how many of those near the view leaves fall now, and how many leaves lie round the view on how many of the ground's maps."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (World)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *DreamCity::Leaves::Report(*World));
			}
		}));

	/** A tree's leaves behind the view, how far they may be and still be first. */
	constexpr double Behind = 1000.0;

	/** The effects' quality, 0 (low) to 4 (cinematic): 3 where the engine has none. */
	int32 EffectsQuality()
	{
		static IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
		return FMath::Clamp(Quality ? Quality->GetInt() : 3, 0, 4);
	}

	bool InBox(const FIntPoint& Cell, const FIntPoint& Min, const FIntPoint& Max)
	{
		return Cell.X >= Min.X && Cell.Y >= Min.Y && Cell.X <= Max.X && Cell.Y <= Max.Y;
	}

	bool InWindow(const FIntPoint& Cell, const FIntPoint& Window)
	{
		return InBox(Cell, Window, Window + FIntPoint(1, 1));
	}
}

// The user parameters by the names of what they are set on: in the component's own functions its members Falling and Ground
// stand for its own.
namespace DreamCityLeavesFalling = DreamCity::Leaves::Falling;
namespace DreamCityLeavesGround = DreamCity::Leaves::Ground;

namespace DreamCity::Leaves
{
	float FallRate(const FDreamCityLeafTree& Tree, const float Season, const float WindSpeed, const float LeafRate)
	{
		if (!Tree.Look || LeafRate <= 0.0f)
		{
			return 0.0f;
		}
		const float S = DreamCity::Season::At(Season, *Tree.Look, Tree.Random);
		// All through the autumn, as many as it still has; an evergreen, which loses none of its crown by winter, none.
		const float Sheds = FMath::Clamp(Tree.Look->AutumnLeaves - Tree.Look->WinterLeaves, 0.0f, 1.0f);
		const float Autumn = DreamCity::Season::LeavesAt(*Tree.Look, S) * DreamCity::Season::Weights(S).Z * Sheds;
		// And more as it thins fastest.
		const float Falling = FMath::Clamp(DreamCity::Season::FallingAt(*Tree.Look, S) / FastestFalling, 0.0f, 1.0f);
		const float Wind = 1.0f + FMath::Max(WindSpeed, 0.0f) / 500.0f;
		return LeafRate * 0.5f * (Autumn + Falling) * Wind * FMath::Max(Tree.Look->Seasoned, 0.0f);
	}

	FLinearColor LeafColour(const FDreamCityLeafTree& Tree, const float Season)
	{
		if (!Tree.Look)
		{
			return FLinearColor::White;
		}
		const float S = DreamCity::Season::At(Season, *Tree.Look, Tree.Random);
		FLinearColor Colour = Tree.Look->LeafColour * DreamCity::Season::TintAt(*Tree.Look, S);
		Colour.A = 1.0f;
		return Colour;
	}

	TArray<int32> Pick(const TConstArrayView<FDreamCityLeafTree> Trees, const TConstArrayView<float> Rates, const FVector& View, const FVector& Facing,
		const int32 Count, const double Reach, const double Behind)
	{
		// Only the trees whose leaves fall take a place: none in summer, none of an evergreen.
		TArray<FVector> Roots;
		TArray<int32> Of;
		for (int32 Index = 0; Index < Trees.Num(); ++Index)
		{
			if (Rates.IsValidIndex(Index) && Rates[Index] > 0.0f)
			{
				Roots.Add(Trees[Index].Root);
				Of.Add(Index);
			}
		}
		TArray<int32> Picked = DreamCity::Night::Nearest(Roots, View, Count, Reach, Facing, Behind);
		for (int32& Index : Picked)
		{
			Index = Of[Index];
		}
		return Picked;
	}

	FIntPoint WindowOf(const FVector& View)
	{
		// The cells' corner nearest it: the window is the four cells round it.
		const int32 X = FMath::RoundToInt32(View.X / DreamCity::GroundLeaves::CellSize);
		const int32 Y = FMath::RoundToInt32(View.Y / DreamCity::GroundLeaves::CellSize);
		return FIntPoint(X - 1, Y - 1);
	}

	FWindow MakeWindow(const FIntPoint& Cell, const TConstArrayView<const FDreamCityGroundLeavesMap*> Maps)
	{
		using namespace DreamCity::GroundLeaves;
		FWindow Window;
		Window.Cell = Cell;
		Window.Heights.SetNumZeroed(WindowPixels * WindowPixels);
		Window.Litter.SetNumZeroed(WindowPixels * WindowPixels);
		// Its maps, and the heights of all the pixels leaves gather at between them.
		const FDreamCityGroundLeavesMap* Of[2][2] = {};
		float Lowest = TNumericLimits<float>::Max();
		float Highest = TNumericLimits<float>::Lowest();
		for (const FDreamCityGroundLeavesMap* Map : Maps)
		{
			const FIntPoint At = Map ? Map->Cell - Cell : FIntPoint(-1, -1);
			if (At.X < 0 || At.Y < 0 || At.X > 1 || At.Y > 1 || Map->Heights.Num() != Pixels * Pixels || Map->Litter.Num() != Pixels * Pixels)
			{
				continue;
			}
			Of[At.Y][At.X] = Map;
			for (int32 Pixel = 0; Pixel < Pixels * Pixels; ++Pixel)
			{
				if (Map->Litter[Pixel] > 0)
				{
					const float Height = Map->HeightAt(Pixel);
					Lowest = FMath::Min(Lowest, Height);
					Highest = FMath::Max(Highest, Height);
				}
			}
		}
		if (Lowest > Highest)
		{
			Window.Range = 1.0f;
			return Window;
		}
		// The window's heights a millimetre apart at the finest, as a map's are: its range 65535 of them at the least.
		Window.Base = Lowest;
		Window.Range = FMath::Max(Highest - Lowest, 0.1f * 65535.0f);
		for (int32 CellY = 0; CellY < 2; ++CellY)
		{
			for (int32 CellX = 0; CellX < 2; ++CellX)
			{
				const FDreamCityGroundLeavesMap* Map = Of[CellY][CellX];
				if (!Map)
				{
					continue;
				}
				for (int32 Y = 0; Y < Pixels; ++Y)
				{
					for (int32 X = 0; X < Pixels; ++X)
					{
						const int32 Pixel = Y * Pixels + X;
						const uint8 Litter = Map->Litter[Pixel];
						if (Litter == 0)
						{
							continue;
						}
						const int32 To = (CellY * Pixels + Y) * WindowPixels + CellX * Pixels + X;
						const double Height = (Map->HeightAt(Pixel) - Window.Base) / Window.Range;
						Window.Heights[To] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(Height * 65535.0), 0, 65535));
						// 0 to 255 for 0 to 2 as 0 to 65535 for the same.
						Window.Litter[To] = static_cast<uint16>(Litter * 257);
					}
				}
			}
		}
		return Window;
	}

	FString Report(UWorld& World)
	{
		TArray<FString> Lines;
		const float Season = UDreamCityWeatherLibrary::GetSeason(&World);
		const float Litter = UDreamCityWeatherLibrary::GetLitter(&World);
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			const UDreamCityLeavesComponent* Leaves = It->Leaves.Get();
			if (!Leaves)
			{
				continue;
			}
			const UDreamCityData* Data = It->City.Get();
			const FIntPoint Window = Leaves->GroundWindow();
			int32 Mapped = 0;
			for (int32 Y = 0; Y < 2 && Data && Window.X != MAX_int32; ++Y)
			{
				for (int32 X = 0; X < 2; ++X)
				{
					Mapped += Data->FindGroundLeaves(Window + FIntPoint(X, Y)) ? 1 : 0;
				}
			}
			Lines.Add(FString::Printf(TEXT("%s: %d trees, %d within Reach losing their leaves, falling from %d of at most %d; %d leaves lying within %.0f m ")
				TEXT("(%d held), window (%d, %d), %d of its 4 cells mapped of %d the city has, %d of its pixels gathering, %d maps read, %d being read; ")
				TEXT("season %.2f, fallen leaves %.2f"),
				*It->GetName(), Leaves->Trees().Num(), Leaves->TreesLosingLeaves(), Leaves->TreesFalling(), Leaves->TreesNow(), Leaves->GroundLying(),
				Leaves->GroundRadiusNow() / 100.0f, Leaves->GroundParticles(), Window.X, Window.Y, Mapped, Data ? Data->GroundLeaves.Num() : 0,
				Leaves->GroundPixelsGathering(), Leaves->GroundMaps().Num(), Leaves->GroundMapsReading(), Season, Litter));
		}
		return Lines.IsEmpty() ? FString(TEXT("no city's leaves in the world")) : FString::Join(Lines, TEXT("\n"));
	}

	FDreamCityLeafTree TreeOf(const FVector& Root, const FVector2D& Crown, const FName Kind, const uint64 Identity)
	{
		FDreamCityLeafTree Tree;
		Tree.Root = Root;
		Tree.Crown = Crown.X > 0.0 && Crown.Y > 0.0 ? Crown : FDreamCityLeafTree().Crown;
		Tree.Look = DreamCity::Season::Find(Kind);
		if (!Tree.Look)
		{
			Tree.Look = DreamCity::Season::Find(TEXT("Deciduous"));
		}
		// The identity is a hash already: its top 24 bits, 0 to 1 -- never 0, which the season's sums count as none.
		Tree.Random = (static_cast<float>(Identity >> 40) + 0.5f) / 16777216.0f;
		return Tree;
	}
}

UDreamCityLeavesComponent::UDreamCityLeavesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
	FallingLeaves = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/DreamCity/FX/NS_DreamCityFallingLeaves.NS_DreamCityFallingLeaves")));
	GroundLeaves = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/DreamCity/FX/NS_DreamCityGroundLeaves.NS_DreamCityGroundLeaves")));
}

int32 UDreamCityLeavesComponent::TreesNow() const
{
	static constexpr int32 ByQuality[] = {4, 8, 12, 24, 24};
	const int32 Console = DreamCityLeavesPrivate::CVarTrees.GetValueOnGameThread();
	const int32 Own = MaxTrees >= 0 ? MaxTrees : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
	return FMath::Clamp(Console >= 0 ? Console : Own, 0, 32);
}

int32 UDreamCityLeavesComponent::GroundBudgetNow() const
{
	static constexpr int32 ByQuality[] = {0, 1500, 4000, 8000, 8000};
	const int32 Console = DreamCityLeavesPrivate::CVarGround.GetValueOnGameThread();
	const int32 Own = GroundBudget >= 0 ? GroundBudget : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
	return FMath::Max(Console >= 0 ? Console : Own, 0);
}

float UDreamCityLeavesComponent::GroundRadiusNow() const
{
	static constexpr float ByQuality[] = {1200.0f, 1200.0f, 2000.0f, 3000.0f, 3000.0f};
	return GroundRadius >= 0.0f ? GroundRadius : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
}

int32 UDreamCityLeavesComponent::GroundParticles() const
{
	const FNiagaraSystemInstanceControllerConstPtr Controller = Ground ? Ground->GetSystemInstanceController() : nullptr;
	const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
	int32 Count = 0;
	for (const FNiagaraEmitterInstanceRef& Emitter : Instance ? Instance->GetEmitters() : TConstArrayView<FNiagaraEmitterInstanceRef>())
	{
		Count += Emitter->GetNumParticles();
	}
	return Count;
}

UDreamCityData* UDreamCityLeavesComponent::City() const
{
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

UNiagaraSystem* UDreamCityLeavesComponent::Load(const TSoftObjectPtr<UNiagaraSystem>& System, bool& bTried) const
{
	if (UNiagaraSystem* Loaded = System.Get())
	{
		return Loaded;
	}
	if (bTried || System.IsNull())
	{
		return nullptr;
	}
	bTried = true;
	return System.LoadSynchronous();
}

UNiagaraComponent* UDreamCityLeavesComponent::MakeSystem(UNiagaraSystem* Asset)
{
	UNiagaraComponent* System = NewObject<UNiagaraComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
	System->SetAutoActivate(false);
	System->SetAutoDestroy(false);
	// Leaves moving every frame would have the shadows drawn again every frame.
	System->SetCastShadow(false);
	System->SetAsset(Asset);
	System->SetupAttachment(this);
	System->RegisterComponent();
	return System;
}

void UDreamCityLeavesComponent::ReadTrees()
{
	// Read again when the city is another, or baked again.
	const UDreamCityData* Data = City();
	const int32 Points = Data ? Data->Points.Num() : 0;
	if (Data == TreesOf.Get() && Points == PointsRead)
	{
		return;
	}
	TreesOf = Data;
	PointsRead = Points;
	TreesRead.Reset();
	for (const FDreamCityPoint& Point : Data ? Data->Points : TArray<FDreamCityPoint>())
	{
		if (!Point.HasTag(DreamCity::PointTags::Tree))
		{
			continue;
		}
		// Its kind is its other tag, as the bake marks it.
		FName Kind = NAME_None;
		for (const FName& Tag : Point.Tags)
		{
			if (Tag != DreamCity::PointTags::Tree)
			{
				Kind = Tag;
				break;
			}
		}
		TreesRead.Add(DreamCity::Leaves::TreeOf(Point.Location, Point.Size, Kind, Point.Id.Value));
	}
	// The systems' trees are another city's.
	for (int32& Tree : PoolTree)
	{
		Tree = INDEX_NONE;
	}
}

void UDreamCityLeavesComponent::Refresh(const FVector& View, const FVector& Facing)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bRefreshed = true;
	// The one truth is the collection: whatever sets the season or the weather sets it there.
	const float Season = UDreamCityWeatherLibrary::GetSeason(this);
	const float Litter = UDreamCityWeatherLibrary::GetLitter(this);
	const FDreamCityWeather Weather = UDreamCityWeatherLibrary::GetWeather(this);
	ReadTrees();
	FallFrom(View, Facing, Season);
	LieOnGround(View, Litter, Weather.Snow);
}

void UDreamCityLeavesComponent::FallFrom(const FVector& View, const FVector& Facing, const float Season)
{
	using namespace DreamCity::Leaves;
	UWorld* World = GetWorld();
	const int32 Count = TreesNow();
	UNiagaraSystem* Asset = Count > 0 && !TreesRead.IsEmpty() ? Load(FallingLeaves, bFallingTried) : nullptr;
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;

	// The trees within reach whose leaves fall, as fast as they fall in still air -- the wind only adds to a tree's that fall
	// -- and of them the nearest, those before the view first.
	TArray<int32> Picked;
	TArray<float> Rates;
	if (Asset)
	{
		const FVector From = CitySpace.InverseTransformPosition(View);
		const FVector Along = CitySpace.InverseTransformVectorNoScale(Facing);
		const double ReachSquared = FMath::Square(static_cast<double>(Reach));
		Rates.SetNumZeroed(TreesRead.Num());
		for (int32 Index = 0; Index < TreesRead.Num(); ++Index)
		{
			if (FVector2D::DistSquared(FVector2D(TreesRead[Index].Root), FVector2D(From)) <= ReachSquared)
			{
				Rates[Index] = FallRate(TreesRead[Index], Season, 0.0f, LeafRate);
			}
		}
		Picked = Pick(TreesRead, Rates, From, Along, Count, Reach, DreamCityLeavesPrivate::Behind);
	}
	Losing = Rates.FilterByPredicate([](const float Rate) { return Rate > 0.0f; }).Num();

	// Each system stays on its tree while the tree is still picked; the rest move on to the trees picked anew, a system made
	// where there are too few. A system moved on lets the leaves it had in the air fall still: they are in the world's space.
	TArray<int32> Anew;
	for (const int32 Tree : Picked)
	{
		if (!PoolTree.Contains(Tree))
		{
			Anew.Add(Tree);
		}
	}
	for (int32& Tree : PoolTree)
	{
		if (Tree != INDEX_NONE && !Picked.Contains(Tree))
		{
			Tree = INDEX_NONE;
		}
	}
	for (const int32 Tree : Anew)
	{
		int32 Free = PoolTree.IndexOfByKey(INDEX_NONE);
		if (Free == INDEX_NONE)
		{
			Pool.Add(MakeSystem(Asset));
			Free = PoolTree.Add(INDEX_NONE);
		}
		PoolTree[Free] = Tree;
	}

	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		UNiagaraComponent* System = Pool[Index];
		if (!System)
		{
			continue;
		}
		const int32 Tree = PoolTree[Index];
		if (Tree == INDEX_NONE)
		{
			// Let its leaves fall and the system finish.
			if (System->IsActive())
			{
				System->SetVariableFloat(DreamCityLeavesFalling::Rate, 0.0f);
				System->Deactivate();
			}
			continue;
		}
		const FDreamCityLeafTree& Leaves = TreesRead[Tree];
		const FVector Root = CitySpace.TransformPosition(Leaves.Root);
		const FDreamCityWindSample Wind = DreamCity::Wind::At(World, Root);
		if (System->GetAsset() != Asset)
		{
			System->SetAsset(Asset);
		}
		System->SetWorldLocation(Root);
		System->SetVariableFloat(DreamCityLeavesFalling::Rate, FallRate(Leaves, Season, static_cast<float>(Wind.Velocity.Size2D()), LeafRate));
		System->SetVariableLinearColor(DreamCityLeavesFalling::Colour, LeafColour(Leaves, Season));
		System->SetVariableVec2(DreamCityLeavesFalling::Crown, Leaves.Crown * CitySpace.GetScale3D().X);
		System->SetVariableVec3(DreamCityLeavesFalling::Wind, Wind.Velocity);
		System->SetVariableFloat(DreamCityLeavesFalling::Gust, Wind.Gust);
		System->SetVariableFloat(DreamCityLeavesFalling::Ground, static_cast<float>(Root.Z));
		if (!System->IsActive())
		{
			System->Activate(false);
		}
	}
	Falling = Picked.Num();
}

bool UDreamCityLeavesComponent::ReadAround(UDreamCityData& Data, const FIntPoint& Cell)
{
	using DreamCityLeavesPrivate::InBox;
	using DreamCityLeavesPrivate::InWindow;
	// The window's 2 by 2 and a ring round it: those it moves to next, read ahead.
	const FIntPoint Min = Cell - FIntPoint(1, 1);
	const FIntPoint Max = Cell + FIntPoint(2, 2);
	bool bWindowRead = false;
	for (auto It = MapsRead.CreateIterator(); It; ++It)
	{
		if (!InBox(It.Key(), Min, Max))
		{
			It.RemoveCurrent();
		}
	}
	// A read is let go once it is done: until then it writes into its buffer.
	for (auto It = Reading.CreateIterator(); It; ++It)
	{
		FReading& Read = *It.Value();
		if (InBox(It.Key(), Min, Max))
		{
			if (!Read.Request.IsCompleted())
			{
				continue;
			}
			const FDreamCityGroundLeavesCell* Kept = Data.FindGroundLeaves(It.Key());
			FDreamCityGroundLeavesMap Map;
			const FMemoryView Bytes = Read.Buffer.GetView();
			if (Read.Request.IsOk() && Kept && Map.Decode(TConstArrayView<uint8>(static_cast<const uint8*>(Bytes.GetData()), static_cast<int32>(Bytes.GetSize()))))
			{
				Map.Cell = Kept->Cell;
				Map.Base = Kept->Base;
				Map.Step = Kept->Step;
				MapsRead.Add(It.Key(), MoveTemp(Map));
				bWindowRead |= InWindow(It.Key(), Cell);
			}
			It.RemoveCurrent();
		}
		else if (Read.Request.IsCompleted())
		{
			It.RemoveCurrent();
		}
		else
		{
			Read.Request.Cancel();
		}
	}
	for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
	{
		for (int32 X = Min.X; X <= Max.X; ++X)
		{
			const FIntPoint Each(X, Y);
			if (MapsRead.Contains(Each) || Reading.Contains(Each))
			{
				continue;
			}
			const FDreamCityGroundLeavesCell* Kept = Data.FindGroundLeaves(Each);
			if (!Kept)
			{
				continue;
			}
			// Held already -- baked in this session, or never kept apart -- it is copied as it is; else read from its file.
			if (Kept->Bytes.IsBulkDataLoaded() || !Kept->Bytes.CanLoadFromDisk())
			{
				FDreamCityGroundLeavesMap Map;
				if (Data.ReadGroundLeaves(Each, Map))
				{
					MapsRead.Add(Each, MoveTemp(Map));
					bWindowRead |= InWindow(Each, Cell);
				}
				continue;
			}
			TUniquePtr<FReading> Read = MakeUnique<FReading>();
			FBulkDataBatchRequest::NewBatch(1).Read(Kept->Bytes, 0, MAX_uint64, FBulkDataRequest::DefaultPriority, Read->Buffer).Issue(Read->Request);
			Reading.Add(Each, MoveTemp(Read));
		}
	}
	return bWindowRead;
}

void UDreamCityLeavesComponent::StopGround()
{
	if (Ground && Ground->IsActive())
	{
		Ground->DeactivateImmediate();
	}
	Lying = 0;
}

void UDreamCityLeavesComponent::LieOnGround(const FVector& View, const float Litter, const float Snow)
{
	using namespace DreamCity::Leaves;
	UDreamCityData* Data = City();
	const int32 Budget = GroundBudgetNow();
	UNiagaraSystem* Asset = Budget > 0 && Litter > 0.001f && Data && !Data->GroundLeaves.IsEmpty() ? Load(GroundLeaves, bGroundTried) : nullptr;
	if (!Asset)
	{
		StopGround();
		return;
	}
	if (Data != MapsOf.Get())
	{
		// Another city's maps, or none read yet: reads of the last let go as they finish.
		MapsOf = Data;
		MapsRead.Reset();
		bWindowMade = false;
	}
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	const FIntPoint Cell = WindowOf(CitySpace.InverseTransformPosition(View));
	if (Cell != WindowCell)
	{
		WindowCell = Cell;
		bWindowMade = false;
	}
	if (ReadAround(*Data, Cell))
	{
		bWindowMade = false;
	}
	if (!bWindowMade || !WindowTexture)
	{
		TArray<const FDreamCityGroundLeavesMap*> Maps;
		for (int32 Y = 0; Y < 2; ++Y)
		{
			for (int32 X = 0; X < 2; ++X)
			{
				if (const FDreamCityGroundLeavesMap* Map = MapsRead.Find(Cell + FIntPoint(X, Y)))
				{
					Maps.Add(Map);
				}
			}
		}
		const FWindow Window = MakeWindow(Cell, Maps);
		if (!WindowTexture)
		{
			WindowTexture = UTexture2D::CreateTransient(WindowPixels, WindowPixels, PF_G16R16);
			if (!WindowTexture)
			{
				StopGround();
				return;
			}
			WindowTexture->Filter = TF_Nearest;
			WindowTexture->AddressX = TA_Clamp;
			WindowTexture->AddressY = TA_Clamp;
			WindowTexture->SRGB = false;
			WindowTexture->UpdateResource();
		}
		// Its first channel each pixel's height, its second how many leaves gather there.
		uint32* Texels = new uint32[WindowPixels * WindowPixels];
		for (int32 Pixel = 0; Pixel < WindowPixels * WindowPixels; ++Pixel)
		{
			Texels[Pixel] = static_cast<uint32>(Window.Heights[Pixel]) | (static_cast<uint32>(Window.Litter[Pixel]) << 16);
		}
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, WindowPixels, WindowPixels);
		WindowTexture->UpdateTextureRegions(0, 1, Region, WindowPixels * sizeof(uint32), sizeof(uint32), reinterpret_cast<uint8*>(Texels),
			[](uint8* Copied, const FUpdateTextureRegion2D* Regions)
			{
				delete[] reinterpret_cast<uint32*>(Copied);
				delete Regions;
			});
		const FVector Corner = CitySpace.TransformPosition(FVector(FVector2D(Cell) * DreamCity::GroundLeaves::CellSize, 0.0));
		WindowOrigin = FVector2D(Corner);
		WindowBase = Window.Base + static_cast<float>(CitySpace.GetLocation().Z);
		WindowRange = Window.Range;
		WindowGathering = Window.Litter.FilterByPredicate([](const uint16 Litter) { return Litter > 0; }).Num();
		bWindowMade = true;
	}
	if (!Ground)
	{
		Ground = MakeSystem(Asset);
	}
	if (Ground->GetAsset() != Asset)
	{
		Ground->SetAsset(Asset);
	}
	// The leaves are all laid at once, as many as the budget: a budget changed lays them again.
	const bool bLaidAgain = BudgetSet != Budget;
	BudgetSet = Budget;
	Ground->SetWorldLocation(View);
	Ground->SetVariableInt(DreamCityLeavesGround::Budget, Budget);
	Ground->SetVariableFloat(DreamCityLeavesGround::Radius, GroundRadiusNow());
	// A texture's data interface takes its texture so: SetVariableTexture sets a texture object, which it does not read.
	UNiagaraFunctionLibrary::SetTextureObject(Ground, DreamCityLeavesGround::Map.ToString(), WindowTexture);
	Ground->SetVariableVec2(DreamCityLeavesGround::MapOrigin, WindowOrigin);
	Ground->SetVariableFloat(DreamCityLeavesGround::MapSize, static_cast<float>(WindowPixels * DreamCity::GroundLeaves::PixelSize));
	Ground->SetVariableFloat(DreamCityLeavesGround::MapBase, WindowBase);
	Ground->SetVariableFloat(DreamCityLeavesGround::MapRange, WindowRange);
	Ground->SetVariableFloat(DreamCityLeavesGround::Litter, Litter);
	Ground->SetVariableFloat(DreamCityLeavesGround::Snow, Snow);
	if (!Ground->IsActive())
	{
		Ground->Activate(true);
	}
	else if (bLaidAgain)
	{
		Ground->ReinitializeSystem();
	}
	Lying = Budget;
}

void UDreamCityLeavesComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// The view: the first player's camera and the way it looks, or in the editor the location the last view was drawn from,
	// every way alike.
	FVector View = GetComponentLocation();
	FVector Facing = FVector::ZeroVector;
	if (const APlayerController* Player = World->GetFirstPlayerController())
	{
		FRotator Looking;
		Player->GetPlayerViewPoint(View, Looking);
		Facing = Looking.Vector();
	}
	else if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		View = World->ViewLocationsRenderedLastFrame[0];
	}
	// The ground's leaves lie round the view as it moves; the rest moves on as often as Interval says.
	if (Ground && Ground->IsActive())
	{
		Ground->SetWorldLocation(View);
	}
	SinceRefresh += DeltaTime;
	if (SinceRefresh < Interval && bRefreshed)
	{
		return;
	}
	SinceRefresh = 0.0f;
	Refresh(View, Facing);
}

void UDreamCityLeavesComponent::OnRegister()
{
	Super::OnRegister();
	bFallingTried = false;
	bGroundTried = false;
}

void UDreamCityLeavesComponent::OnUnregister()
{
	for (UNiagaraComponent* System : Pool)
	{
		if (System)
		{
			System->DestroyComponent();
		}
	}
	Pool.Reset();
	PoolTree.Reset();
	if (Ground)
	{
		Ground->DestroyComponent();
		Ground = nullptr;
	}
	// Reads still going are waited for: they write into their buffers.
	for (TPair<FIntPoint, TUniquePtr<FReading>>& Read : Reading)
	{
		Read.Value->Request.Cancel();
		Read.Value->Request.Reset();
	}
	Reading.Reset();
	MapsRead.Reset();
	MapsOf.Reset();
	WindowCell = FIntPoint(MAX_int32, MAX_int32);
	bWindowMade = false;
	BudgetSet = -1;
	Falling = 0;
	Losing = 0;
	Lying = 0;
	TreesOf.Reset();
	PointsRead = 0;
	TreesRead.Reset();
	bRefreshed = false;
	Super::OnUnregister();
}
