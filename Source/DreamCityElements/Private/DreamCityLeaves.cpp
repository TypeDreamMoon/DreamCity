// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLeaves.h"

#include "Camera/PlayerCameraManager.h"
#include "DreamCityActor.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeRWLock.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "UObject/ObjectKey.h"

namespace DreamCityLeavesPrivate
{
	/** Over each city's own, to weigh what the leaves cost: how many trees' leaves fall at once, and at how many places at once
	 *  leaves are stirred up; 0 for none, -1 as each city's leaves say. */
	TAutoConsoleVariable<int32> CVarTrees(TEXT("DreamCity.Leaves.Trees"), -1,
		TEXT("How many trees' leaves fall at once near the view in every city, over its own MaxTrees, up to 32: 0 for none; -1, as each city's says."));
	TAutoConsoleVariable<int32> CVarStir(TEXT("DreamCity.Leaves.Stir"), -1,
		TEXT("At how many places at once leaves are stirred up near the view in every city, over its own StirPlaces, up to 64: 0 for none; -1, as each city's says."));

	/** The rules of stirring, to tune them looking at a city: -1, as they are (DreamCity::Leaves::FStirRules). */
	TAutoConsoleVariable<float> CVarGustThreshold(TEXT("DreamCity.Leaves.Stir.GustThreshold"), -1.0f,
		TEXT("How gusty the wind is, 0 to 1, before a gust stirs leaves up; -1, 0.45."));
	TAutoConsoleVariable<float> CVarGustMinSpeed(TEXT("DreamCity.Leaves.Stir.GustMinSpeed"), -1.0f,
		TEXT("How fast the wind blows at least, m/s, for a gust to stir leaves up; -1, 3."));
	TAutoConsoleVariable<float> CVarFrontStep(TEXT("DreamCity.Leaves.Stir.FrontStep"), -1.0f,
		TEXT("How far a gust's front goes, m, from one row of places it stirs to the next; -1, as the effects' quality says (4, 3 or 2.5)."));
	TAutoConsoleVariable<float> CVarFrontSpacing(TEXT("DreamCity.Leaves.Stir.FrontSpacing"), -1.0f,
		TEXT("How far apart the places on a row a gust's front stirs are, m; -1, as the effects' quality says (4, 3 or 2.5)."));
	TAutoConsoleVariable<float> CVarFrontNear(TEXT("DreamCity.Leaves.Stir.FrontNear"), -1.0f,
		TEXT("How near before the view the ground a gust's front stirs begins, m; -1, 5."));
	TAutoConsoleVariable<float> CVarFrontFar(TEXT("DreamCity.Leaves.Stir.FrontFar"), -1.0f,
		TEXT("How far before the view the ground a gust's front stirs ends, m; -1, 25."));
	TAutoConsoleVariable<float> CVarFrontOutside(TEXT("DreamCity.Leaves.Stir.FrontOutside"), -1.0f,
		TEXT("How many of the places a gust's front crosses outside the view it stirs, 0 to 1; -1, 0."));
	TAutoConsoleVariable<float> CVarFrontDelay(TEXT("DreamCity.Leaves.Stir.FrontDelay"), -1.0f,
		TEXT("Up to how long after a gust's front reaches a place its leaves rise, seconds, each place its own; -1, 0.3."));
	TAutoConsoleVariable<int32> CVarWhirl(TEXT("DreamCity.Leaves.Stir.Whirl"), -1,
		TEXT("Whether a whirlwind now and then turns leaves up where the wind blows hard: 0 for never, 1; -1, 1."));
	TAutoConsoleVariable<float> CVarWhirlMinSpeed(TEXT("DreamCity.Leaves.Stir.WhirlMinSpeed"), -1.0f,
		TEXT("How fast the wind blows at least, m/s, for a whirlwind to rise; -1, 5."));
	TAutoConsoleVariable<float> CVarWhirlPerMinute(TEXT("DreamCity.Leaves.Stir.WhirlPerMinute"), -1.0f,
		TEXT("How many whirlwinds rise a minute on the whole while the wind blows hard enough; -1, 0.5."));
	TAutoConsoleVariable<int32> CVarWhirlLeaves(TEXT("DreamCity.Leaves.Stir.WhirlLeaves"), -1,
		TEXT("How many leaves a whirlwind gathers up, its own and none of the places'; -1, as the effects' quality says (none, 40, 80 or 120)."));
	TAutoConsoleVariable<float> CVarWhirlFor(TEXT("DreamCity.Leaves.Stir.WhirlFor"), -1.0f,
		TEXT("How long a whirlwind holds its leaves, seconds, a second either way; -1, 4."));
	TAutoConsoleVariable<float> CVarWhirlHeight(TEXT("DreamCity.Leaves.Stir.WhirlHeight"), -1.0f,
		TEXT("How high a whirlwind lifts its leaves, m, a metre either way; -1, 3."));
	TAutoConsoleVariable<float> CVarPlaceCooldown(TEXT("DreamCity.Leaves.Stir.PlaceCooldown"), -1.0f,
		TEXT("How long a place a gust stirred is let be, seconds; -1, 2."));
	TAutoConsoleVariable<float> CVarPlaceDistance(TEXT("DreamCity.Leaves.Stir.PlaceDistance"), -1.0f,
		TEXT("How near another a place is the same place, m; -1, 3."));
	TAutoConsoleVariable<float> CVarVehicleMinSpeed(TEXT("DreamCity.Leaves.Stir.VehicleMinSpeed"), -1.0f,
		TEXT("How fast a vehicle goes at least, km/h, to stir leaves up; -1, 15."));
	TAutoConsoleVariable<float> CVarVehicleCooldown(TEXT("DreamCity.Leaves.Stir.VehicleCooldown"), -1.0f,
		TEXT("How long after a vehicle stirred leaves up it stirs again at the soonest, seconds; -1, 0.5."));
	TAutoConsoleVariable<float> CVarPersonCooldown(TEXT("DreamCity.Leaves.Stir.PersonCooldown"), -1.0f,
		TEXT("How long after a person stirred leaves up they stir again at the soonest, seconds; -1, 1."));
	TAutoConsoleVariable<int32> CVarGustLeaves(TEXT("DreamCity.Leaves.Stir.GustLeaves"), -1,
		TEXT("How many leaves a gust stirs up at a place at most, before the effects' quality's cap; -1, 30."));
	TAutoConsoleVariable<int32> CVarVehicleLeaves(TEXT("DreamCity.Leaves.Stir.VehicleLeaves"), -1,
		TEXT("How many leaves a vehicle stirs up at most, before the effects' quality's cap; -1, 20."));
	TAutoConsoleVariable<int32> CVarPersonLeaves(TEXT("DreamCity.Leaves.Stir.PersonLeaves"), -1,
		TEXT("How many leaves a person stirs up at most, before the effects' quality's cap; -1, 3."));

	/** What each city's leaves draw now, into the log. */
	FAutoConsoleCommandWithWorld CommandReport(TEXT("DreamCity.Leaves.Report"),
		TEXT("Says, of each city in the world, how many trees it marks and from how many of those near the view leaves fall now, and how many places leaves were stirred up at in the last second, by what, and how many leaves are up now."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (World)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *DreamCity::Leaves::Report(*World));
			}
		}));

	/** A tree's leaves behind the view, how far they may be and still be first. */
	constexpr double Behind = 1000.0;

	/** How far behind a vehicle's middle it stirs leaves up, and how far out to its sides it reaches for its gutter -- of a
	 *  wide lane too -- in steps of, cm; and how far over or under the road it stands on ground may be and still be the road's,
	 *  cm: a kerb steps up 15. */
	constexpr double VehicleBehind = 150.0;
	constexpr double VehicleReachFrom = 50.0;
	constexpr double VehicleReachTo = 450.0;
	constexpr double VehicleReachStep = 25.0;
	constexpr double RoadLevel = 8.0;

	/** How much of a vehicle's speed its leaves are flung out to the gutter's side at, as well as after it. */
	constexpr double VehicleFlungOut = 0.07;

	/** How long after it is stirred a place's leaves are taken to be in the air, against the places stirring at once, seconds;
	 *  and how many systems, of those places, hold leaves at most, lying or in the air. */
	constexpr double InTheAir = 3.0;
	constexpr int32 SystemsAPlace = 4;

	/** How many whirlwinds' systems at most: one may rise while the last one's leaves still lie. */
	constexpr int32 Whirlwinds = 2;

	/** A whirlwind's place: how many tries for one in the view, how high and how far its rays go to see it is open, cm, and
	 *  how many ways. */
	constexpr int32 WhirlTries = 8;
	constexpr double WhirlRayHeight = 100.0;
	constexpr double WhirlRayLength = 600.0;
	constexpr int32 WhirlRays = 8;

	/** How much of what stirs them a stirred leaf is flung at, of each kind: a gust's wind, a vehicle's speed, a person's, a
	 *  whirlwind's drift on the wind. */
	float FlungOf(const EDreamCityStirKind Kind)
	{
		switch (Kind)
		{
		case EDreamCityStirKind::Gust:
			return 0.6f;
		case EDreamCityStirKind::Vehicle:
			return 0.25f;
		case EDreamCityStirKind::Person:
			return 0.4f;
		default:
			return 0.5f;
		}
	}

	/** The patch of ground a place's leaves rise from, cm along the way they are flung and across it, of each kind: a gust
	 *  front's a strip across the wind, a vehicle's its gutter, a person's at their feet. */
	FVector2D PatchOf(const EDreamCityStirKind Kind)
	{
		switch (Kind)
		{
		case EDreamCityStirKind::Gust:
			return FVector2D(50.0, 150.0);
		case EDreamCityStirKind::Vehicle:
			return FVector2D(80.0, 24.0);
		case EDreamCityStirKind::Person:
			return FVector2D(40.0, 40.0);
		default:
			return FVector2D(80.0, 80.0);
		}
	}

	/** Each world's source of where a gust's front is, as another plugin moves it. */
	TMap<TObjectKey<UWorld>, DreamCity::Leaves::FFrontSource>& FrontSources()
	{
		static TMap<TObjectKey<UWorld>, DreamCity::Leaves::FFrontSource> Kept;
		return Kept;
	}

	/** The corners of a view's ground (FStirView): its near and far edges at either side and straight ahead, across the ground;
	 *  where it looks no way, the round of Far. */
	TArray<FVector2D> ViewGround(const DreamCity::Leaves::FStirView& View, const DreamCity::Leaves::FStirRules& Rules, const bool bRound)
	{
		TArray<FVector2D> Corners;
		const FVector2D Facing = View.Facing.GetSafeNormal();
		if (bRound || Facing.IsNearlyZero())
		{
			for (int32 Way = 0; Way < 8; ++Way)
			{
				const double Angle = UE_TWO_PI * Way / 8.0;
				Corners.Add(View.At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (Rules.FrontFar / FMath::Cos(UE_PI / 8.0)));
			}
			return Corners;
		}
		const double Half = FMath::DegreesToRadians(FMath::Clamp(View.HalfAngle, 1.0f, 89.0f));
		for (const double Turn : { -Half, -Half * 0.5, 0.0, Half * 0.5, Half })
		{
			const FVector2D Way = Facing.GetRotated(FMath::RadiansToDegrees(Turn));
			Corners.Add(View.At + Way * Rules.FrontNear);
			Corners.Add(View.At + Way * Rules.FrontFar);
		}
		return Corners;
	}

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

	/** Each world's sources of what stirs its leaves, by name. */
	FRWLock SourcesLock;
	TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Leaves::FStirSource>>& Sources()
	{
		static TMap<TObjectKey<UWorld>, TMap<FName, DreamCity::Leaves::FStirSource>> Kept;
		return Kept;
	}

	/** Each world's sources that draw its leaves elsewhere (DreamCity::Leaves::SetDrawnElsewhere). */
	TMap<TObjectKey<UWorld>, TSet<FName>>& DrawnElsewhere()
	{
		static TMap<TObjectKey<UWorld>, TSet<FName>> Kept;
		return Kept;
	}

	/** The leaves a system holds now, its emitters' together. */
	int32 LeavesOf(const UNiagaraComponent* System)
	{
		const FNiagaraSystemInstanceControllerConstPtr Controller = System ? System->GetSystemInstanceController() : nullptr;
		const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
		int32 Count = 0;
		for (const FNiagaraEmitterInstanceRef& Emitter : Instance ? Instance->GetEmitters() : TConstArrayView<FNiagaraEmitterInstanceRef>())
		{
			Count += Emitter->GetNumParticles();
		}
		return Count;
	}
}

// The user parameters by the names of what they are set on: in the component's own functions its member Falling stands for
// its own.
namespace DreamCityLeavesFalling = DreamCity::Leaves::Falling;
namespace DreamCityLeavesStirred = DreamCity::Leaves::Stirred;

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

	bool GroundAt(const TMap<FIntPoint, FDreamCityGroundLeavesMap>& Maps, const FVector2D& At, float& Gathering, float& Height)
	{
		using namespace DreamCity::GroundLeaves;
		const FIntPoint Cell = CellOf(At);
		const FDreamCityGroundLeavesMap* Map = Maps.Find(Cell);
		if (!Map || Map->Heights.Num() != Pixels * Pixels || Map->Litter.Num() != Pixels * Pixels)
		{
			return false;
		}
		const FVector2D Local = At - FVector2D(Cell) * CellSize;
		const int32 X = FMath::Clamp(FMath::FloorToInt32(Local.X / PixelSize), 0, Pixels - 1);
		const int32 Y = FMath::Clamp(FMath::FloorToInt32(Local.Y / PixelSize), 0, Pixels - 1);
		const int32 Pixel = Y * Pixels + X;
		Gathering = Map->LitterAt(Pixel);
		Height = Map->HeightAt(Pixel);
		return true;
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

	void SetDrawnElsewhere(const UWorld* World, const FName Source, const bool bElsewhere)
	{
		if (!World)
		{
			return;
		}
		TMap<TObjectKey<UWorld>, TSet<FName>>& Drawn = DreamCityLeavesPrivate::DrawnElsewhere();
		// Worlds gone are forgotten as another is told.
		for (auto It = Drawn.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		if (bElsewhere)
		{
			Drawn.FindOrAdd(TObjectKey<UWorld>(World)).Add(Source);
		}
		else if (TSet<FName>* Of = Drawn.Find(TObjectKey<UWorld>(World)))
		{
			Of->Remove(Source);
			if (Of->IsEmpty())
			{
				Drawn.Remove(TObjectKey<UWorld>(World));
			}
		}
	}

	bool IsDrawnElsewhere(const UWorld* World)
	{
		return World && DreamCityLeavesPrivate::DrawnElsewhere().Contains(TObjectKey<UWorld>(World));
	}

	void AddStirSource(const UWorld* World, const FName Name, FStirSource Source)
	{
		if (!World || !Source)
		{
			return;
		}
		FWriteScopeLock Write(DreamCityLeavesPrivate::SourcesLock);
		// Worlds gone are forgotten as another is added.
		for (auto It = DreamCityLeavesPrivate::Sources().CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		DreamCityLeavesPrivate::Sources().FindOrAdd(TObjectKey<UWorld>(World)).Add(Name, MoveTemp(Source));
	}

	void RemoveStirSource(const UWorld* World, const FName Name)
	{
		if (!World)
		{
			return;
		}
		FWriteScopeLock Write(DreamCityLeavesPrivate::SourcesLock);
		if (TMap<FName, FStirSource>* Of = DreamCityLeavesPrivate::Sources().Find(TObjectKey<UWorld>(World)))
		{
			Of->Remove(Name);
			if (Of->IsEmpty())
			{
				DreamCityLeavesPrivate::Sources().Remove(TObjectKey<UWorld>(World));
			}
		}
	}

	void StirsNear(const UWorld& World, const FVector& View, const double Radius, TArray<FDreamCityStir>& Out)
	{
		// Each source called outside the lock: one may add or remove another as it goes.
		TArray<FStirSource> Called;
		{
			FReadScopeLock Read(DreamCityLeavesPrivate::SourcesLock);
			if (const TMap<FName, FStirSource>* Of = DreamCityLeavesPrivate::Sources().Find(TObjectKey<UWorld>(&World)))
			{
				Of->GenerateValueArray(Called);
			}
		}
		for (const FStirSource& Source : Called)
		{
			Source(World, View, Radius, Out);
		}
	}

	void SetFrontSource(const UWorld* World, FFrontSource Source)
	{
		if (!World)
		{
			return;
		}
		FWriteScopeLock Write(DreamCityLeavesPrivate::SourcesLock);
		// Worlds gone are forgotten as another is set.
		for (auto It = DreamCityLeavesPrivate::FrontSources().CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		if (Source)
		{
			DreamCityLeavesPrivate::FrontSources().Add(TObjectKey<UWorld>(World), MoveTemp(Source));
		}
		else
		{
			DreamCityLeavesPrivate::FrontSources().Remove(TObjectKey<UWorld>(World));
		}
	}

	bool FrontFromSource(const UWorld& World, FDreamCityGustFront& Out)
	{
		// Called outside the lock, as the stir sources are.
		FFrontSource Called;
		{
			FReadScopeLock Read(DreamCityLeavesPrivate::SourcesLock);
			if (const FFrontSource* Source = DreamCityLeavesPrivate::FrontSources().Find(TObjectKey<UWorld>(&World)))
			{
				Called = *Source;
			}
		}
		return Called && Called(World, Out);
	}

	FStirRules StirRulesNow()
	{
		using namespace DreamCityLeavesPrivate;
		FStirRules Rules;
		const auto Over = [](float& Value, const TAutoConsoleVariable<float>& Said, const float Scale)
		{
			const float Now = Said.GetValueOnGameThread();
			Value = Now >= 0.0f ? Now * Scale : Value;
		};
		const auto OverInt = [](int32& Value, const TAutoConsoleVariable<int32>& Said)
		{
			const int32 Now = Said.GetValueOnGameThread();
			Value = Now >= 0 ? Now : Value;
		};
		Over(Rules.GustThreshold, CVarGustThreshold, 1.0f);
		Over(Rules.GustMinSpeed, CVarGustMinSpeed, 100.0f);
		// A gust front's rows and their places as the effects' quality says: fewer and farther apart the lower it is.
		const float ByQuality[] = { 400.0f, 400.0f, 300.0f, 250.0f, 250.0f };
		Rules.FrontStep = ByQuality[EffectsQuality()];
		Rules.FrontSpacing = ByQuality[EffectsQuality()];
		Over(Rules.FrontStep, CVarFrontStep, 100.0f);
		Over(Rules.FrontSpacing, CVarFrontSpacing, 100.0f);
		Over(Rules.FrontNear, CVarFrontNear, 100.0f);
		Over(Rules.FrontFar, CVarFrontFar, 100.0f);
		Over(Rules.FrontOutside, CVarFrontOutside, 1.0f);
		Over(Rules.FrontDelay, CVarFrontDelay, 1.0f);
		const int32 Whirl = CVarWhirl.GetValueOnGameThread();
		Rules.bWhirl = Whirl < 0 ? Rules.bWhirl : Whirl > 0;
		Over(Rules.WhirlMinSpeed, CVarWhirlMinSpeed, 100.0f);
		Over(Rules.WhirlPerMinute, CVarWhirlPerMinute, 1.0f);
		Over(Rules.WhirlFor, CVarWhirlFor, 1.0f);
		Over(Rules.WhirlHeight, CVarWhirlHeight, 100.0f);
		Over(Rules.PlaceCooldown, CVarPlaceCooldown, 1.0f);
		Over(Rules.PlaceDistance, CVarPlaceDistance, 100.0f);
		Over(Rules.VehicleMinSpeed, CVarVehicleMinSpeed, 100.0f / 3.6f);
		Over(Rules.VehicleCooldown, CVarVehicleCooldown, 1.0f);
		Over(Rules.PersonCooldown, CVarPersonCooldown, 1.0f);
		OverInt(Rules.GustLeaves, CVarGustLeaves);
		OverInt(Rules.VehicleLeaves, CVarVehicleLeaves);
		OverInt(Rules.PersonLeaves, CVarPersonLeaves);
		return Rules;
	}

	bool InView(const FVector2D& Point, const FStirView& View, const FStirRules& Rules, const bool bBand)
	{
		const FVector2D To = Point - View.At;
		const double Distance = To.Size();
		if (bBand && (Distance < Rules.FrontNear || Distance > Rules.FrontFar))
		{
			return false;
		}
		const FVector2D Facing = View.Facing.GetSafeNormal();
		if (Facing.IsNearlyZero() || Distance < 1.0)
		{
			return true;
		}
		return FVector2D::DotProduct(To / Distance, Facing) >= FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(static_cast<double>(View.HalfAngle), 0.0, 180.0)));
	}

	FGustFront StartFront(const FStirView& View, const FVector2D& Wind, const FStirRules& Rules)
	{
		FGustFront Front;
		Front.Way = Wind.GetSafeNormal();
		if (Front.Way.IsNearlyZero())
		{
			return Front;
		}
		// From a little upwind of the most upwind of the view's ground to its most downwind.
		Front.Origin = View.At;
		Front.Speed = Wind.Size();
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (const FVector2D& Corner : DreamCityLeavesPrivate::ViewGround(View, Rules, Rules.FrontOutside > 0.0f))
		{
			const double Along = FVector2D::DotProduct(Corner - View.At, Front.Way);
			Low = FMath::Min(Low, Along);
			High = FMath::Max(High, Along);
		}
		Front.Travelled = Low - Rules.FrontStart;
		Front.Ends = High;
		Front.bOn = true;
		return Front;
	}

	double AdvanceFront(FGustFront& Front, const float Gust, const float WindSpeed, const float DeltaTime, const FStirRules& Rules)
	{
		const double Was = Front.Travelled;
		if (!Front.bOn)
		{
			return Was;
		}
		if (Gust < Rules.GustThreshold || WindSpeed < Rules.GustMinSpeed)
		{
			Front.bOn = false;
			return Was;
		}
		Front.Speed = WindSpeed;
		Front.Travelled = FMath::Min(Front.Travelled + Front.Speed * FMath::Max(DeltaTime, 0.0f), Front.Ends);
		Front.bOn = Front.Travelled < Front.Ends;
		return Was;
	}

	TArray<FVector2D> FrontPlaces(const FGustFront& Front, const double From, const double To, const FStirView& View, const FStirRules& Rules, FRandomStream& Random)
	{
		TArray<FVector2D> Places;
		const double Step = FMath::Max(static_cast<double>(Rules.FrontStep), 10.0);
		const double Spacing = FMath::Max(static_cast<double>(Rules.FrontSpacing), 10.0);
		if (To <= From || Front.Way.IsNearlyZero())
		{
			return Places;
		}
		// The rows it crosses, each across the view's ground.
		const FVector2D Across(-Front.Way.Y, Front.Way.X);
		double Left = TNumericLimits<double>::Max();
		double Right = TNumericLimits<double>::Lowest();
		for (const FVector2D& Corner : DreamCityLeavesPrivate::ViewGround(View, Rules, Rules.FrontOutside > 0.0f))
		{
			const double Side = FVector2D::DotProduct(Corner - Front.Origin, Across);
			Left = FMath::Min(Left, Side);
			Right = FMath::Max(Right, Side);
		}
		for (int64 Row = FMath::FloorToInt64(From / Step) + 1; static_cast<double>(Row) * Step <= To; ++Row)
		{
			for (int64 Column = FMath::FloorToInt64(Left / Spacing); static_cast<double>(Column) * Spacing <= Right; ++Column)
			{
				const FVector2D Jitter = FVector2D(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f)) * (Spacing / 3.0);
				const FVector2D Point = Front.Origin + Front.Way * (static_cast<double>(Row) * Step) + Across * (static_cast<double>(Column) * Spacing) + Jitter;
				const bool bOutside = !InView(Point, View, Rules, true);
				const float Chance = Random.FRand();
				if (!bOutside || (FVector2D::Distance(Point, View.At) <= Rules.FrontFar && Chance < Rules.FrontOutside))
				{
					Places.Add(Point);
				}
			}
		}
		return Places;
	}

	TArray<int32> PaceFront(const TConstArrayView<FVector2D> Places, const FStirView& View, const int32 Budget, const double InTheAir, const float DeltaTime, float& Carry)
	{
		// Due as the budget's places come free; what a step with too few places to take it leaves carried on to the next row, up
		// to a second's share.
		const float Rate = Budget > 0 && InTheAir > 0.0 ? static_cast<float>(Budget / InTheAir) : 0.0f;
		Carry += Rate * FMath::Max(DeltaTime, 0.0f);
		const int32 Due = FMath::Min(FMath::FloorToInt32(Carry), Places.Num());
		Carry = FMath::Min(Carry - static_cast<float>(Due), FMath::Max(Rate, 1.0f));
		TArray<int32> Order;
		for (int32 Index = 0; Index < Places.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.StableSort([&Places, &View](const int32 A, const int32 B) { return FVector2D::DistSquared(Places[A], View.At) < FVector2D::DistSquared(Places[B], View.At); });
		Order.SetNum(FMath::Min(Due, Order.Num()));
		return Order;
	}

	bool WhirlDue(const float WindSpeed, const float DeltaTime, const float Random, const FStirRules& Rules)
	{
		if (!Rules.bWhirl || WindSpeed < Rules.WhirlMinSpeed || Rules.WhirlPerMinute <= 0.0f || DeltaTime <= 0.0f)
		{
			return false;
		}
		// As likely each step as makes WhirlPerMinute a minute, the steps' chances apart.
		return Random < 1.0 - FMath::Exp(-static_cast<double>(Rules.WhirlPerMinute) / 60.0 * DeltaTime);
	}

	bool IsOpen(const TConstArrayView<bool> Clear)
	{
		int32 Went = 0;
		for (const bool bClear : Clear)
		{
			Went += bClear ? 1 : 0;
		}
		return !Clear.IsEmpty() && Went * 4 >= Clear.Num() * 3;
	}

	bool LetStir(const FDreamCityStir& Stir, const double Now, const TConstArrayView<FStirred> Lately, const FStirRules& Rules)
	{
		const bool bKeyed = Stir.Kind == EDreamCityStirKind::Vehicle || Stir.Kind == EDreamCityStirKind::Person;
		if (Stir.Kind == EDreamCityStirKind::Vehicle && Stir.Velocity.Size2D() < Rules.VehicleMinSpeed)
		{
			return false;
		}
		const double Cooldown = Stir.Kind == EDreamCityStirKind::Vehicle ? Rules.VehicleCooldown : Rules.PersonCooldown;
		const double DistanceSquared = FMath::Square(static_cast<double>(Rules.PlaceDistance));
		for (const FStirred& Each : Lately)
		{
			if (bKeyed)
			{
				// The same vehicle or person, again too soon.
				if (Each.Kind == Stir.Kind && Each.Key == Stir.Key && Now - Each.When < Cooldown)
				{
					return false;
				}
			}
			// A place stirred lately, by a gust or anything else that is no vehicle or person -- but its own front's.
			else if (Each.Kind != EDreamCityStirKind::Vehicle && Each.Kind != EDreamCityStirKind::Person && Now - Each.When < Rules.PlaceCooldown
				&& FVector::DistSquaredXY(Each.At, Stir.At) < DistanceSquared && (Stir.Key == 0 || Each.Key != Stir.Key))
			{
				return false;
			}
		}
		return true;
	}

	float StirLeaves(const FDreamCityStir& Stir, const float Gathering, const float Litter, const float Snow, const int32 PerPlace, const FStirRules& Rules)
	{
		if (Gathering <= 0.0f || Litter <= 0.0f || PerPlace <= 0)
		{
			return 0.0f;
		}
		const int32 Most = Stir.Kind == EDreamCityStirKind::Vehicle ? Rules.VehicleLeaves : (Stir.Kind == EDreamCityStirKind::Person ? Rules.PersonLeaves : Rules.GustLeaves);
		const float Leaves = static_cast<float>(FMath::Max(Most, 0)) * FMath::Clamp(Stir.Strength, 0.0f, 1.0f) * FMath::Clamp(Gathering, 0.0f, 2.0f)
			* FMath::Clamp(Litter, 0.0f, 1.0f) * (1.0f - FMath::Clamp(Snow, 0.0f, 1.0f));
		return FMath::Min(Leaves, static_cast<float>(PerPlace));
	}

	TArray<int32> RankStirs(const TConstArrayView<FVector> At, const FStirView& View, const FStirRules& Rules)
	{
		TArray<int32> Order;
		TArray<bool> Seen;
		for (int32 Index = 0; Index < At.Num(); ++Index)
		{
			Order.Add(Index);
			Seen.Add(InView(FVector2D(At[Index]), View, Rules, false));
		}
		// Those in sight first, then the rest, each the nearest first.
		Order.StableSort([&At, &View, &Seen](const int32 A, const int32 B)
		{
			return Seen[A] != Seen[B] ? Seen[A] : FVector2D::DistSquared(FVector2D(At[A]), View.At) < FVector2D::DistSquared(FVector2D(At[B]), View.At);
		});
		return Order;
	}

	TArray<int32> WithinBudget(const TConstArrayView<FVector> At, const FStirView& View, const FStirRules& Rules, const int32 Places)
	{
		TArray<int32> Order = RankStirs(At, View, Rules);
		Order.SetNum(FMath::Clamp(Places, 0, Order.Num()));
		return Order;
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
			const int32 Gusts = Leaves->StirredLately(EDreamCityStirKind::Gust);
			const int32 Vehicles = Leaves->StirredLately(EDreamCityStirKind::Vehicle);
			const int32 People = Leaves->StirredLately(EDreamCityStirKind::Person);
			const int32 Others = Leaves->StirredLately(EDreamCityStirKind::Other);
			const int32 Whirls = Leaves->StirredLately(EDreamCityStirKind::Whirl);
			const FGustFront& Front = Leaves->GustFront();
			const FString Going = Front.bOn ? FString::Printf(TEXT("a gust's front going, at %.1f m along the wind from the view it started by, to %.1f m"),
				Front.Travelled / 100.0, Front.Ends / 100.0) : FString(TEXT("no gust's front going"));
			Lines.Add(FString::Printf(TEXT("%s: %d trees, %d within Reach losing their leaves, falling from %d of at most %d; ")
				TEXT("stirred up in the last second at %d places (gusts %d, vehicles %d, people %d, others %d, whirlwinds %d; offered now %d, %d, %d, %d, %d), %d stirring of at most %d, %d more lying, holding %d leaves, %d a place at most, within %.0f m; ")
				TEXT("%s, %d whirlwinds in the last minute, %d holding leaves, %d leaves a whirlwind; %d of the ground's maps read, %d being read; season %.2f, fallen leaves %.2f"),
				*It->GetName(), Leaves->Trees().Num(), Leaves->TreesLosingLeaves(), Leaves->TreesFalling(), Leaves->TreesNow(),
				Gusts + Vehicles + People + Others + Whirls, Gusts, Vehicles, People, Others, Whirls, Leaves->StirsOffered(EDreamCityStirKind::Gust),
				Leaves->StirsOffered(EDreamCityStirKind::Vehicle), Leaves->StirsOffered(EDreamCityStirKind::Person), Leaves->StirsOffered(EDreamCityStirKind::Other),
				Leaves->StirsOffered(EDreamCityStirKind::Whirl), Leaves->Stirring(), Leaves->StirPlacesNow(), Leaves->StirredLying(), Leaves->StirredLeavesHeld(),
				Leaves->StirLeavesNow(), Leaves->StirRadiusNow() / 100.0f, *Going, Leaves->WhirlsLately(), Leaves->Whirling(), Leaves->WhirlLeavesNow(), Leaves->GroundMaps().Num(),
				Leaves->GroundMapsReading(), Season, Litter));
		}
		return Lines.IsEmpty() ? FString(TEXT("no city's leaves in the world")) : FString::Join(Lines, TEXT("\n"));
	}
}

UDreamCityLeavesComponent::UDreamCityLeavesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
	FallingLeaves = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(DreamCity::Leaves::FallingLeavesSystem));
	StirredLeaves = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(DreamCity::Leaves::StirredLeavesSystem));
	WhirledLeaves = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(DreamCity::Leaves::WhirledLeavesSystem));
}

int32 UDreamCityLeavesComponent::TreesNow() const
{
	static constexpr int32 ByQuality[] = {4, 8, 12, 24, 24};
	const int32 Console = DreamCityLeavesPrivate::CVarTrees.GetValueOnGameThread();
	const int32 Own = MaxTrees >= 0 ? MaxTrees : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
	return FMath::Clamp(Console >= 0 ? Console : Own, 0, 32);
}

int32 UDreamCityLeavesComponent::StirPlacesNow() const
{
	static constexpr int32 ByQuality[] = {0, 4, 8, 16, 16};
	const int32 Console = DreamCityLeavesPrivate::CVarStir.GetValueOnGameThread();
	const int32 Own = StirPlaces >= 0 ? StirPlaces : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
	return FMath::Clamp(Console >= 0 ? Console : Own, 0, 64);
}

int32 UDreamCityLeavesComponent::StirLeavesNow() const
{
	static constexpr int32 ByQuality[] = {0, 12, 20, 30, 30};
	return FMath::Clamp(StirLeavesAtOnce >= 0 ? StirLeavesAtOnce : ByQuality[DreamCityLeavesPrivate::EffectsQuality()], 0, 64);
}

float UDreamCityLeavesComponent::StirRadiusNow() const
{
	static constexpr float ByQuality[] = {1500.0f, 1500.0f, 2000.0f, 3000.0f, 3000.0f};
	return StirRadius >= 0.0f ? StirRadius : ByQuality[DreamCityLeavesPrivate::EffectsQuality()];
}

int32 UDreamCityLeavesComponent::StirredLately(const EDreamCityStirKind Kind) const
{
	return StirredLastSecond.FilterByPredicate([this, Kind](const DreamCity::Leaves::FStirred& Each) { return Each.Kind == Kind && StirClock - Each.When <= 1.0; }).Num();
}

int32 UDreamCityLeavesComponent::WhirlLeavesNow() const
{
	static constexpr int32 ByQuality[] = {0, 40, 80, 120, 120};
	const int32 Console = DreamCityLeavesPrivate::CVarWhirlLeaves.GetValueOnGameThread();
	return FMath::Clamp(Console >= 0 ? Console : ByQuality[DreamCityLeavesPrivate::EffectsQuality()], 0, 128);
}

int32 UDreamCityLeavesComponent::Stirring() const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < StirPool.Num(); ++Index)
	{
		const UNiagaraComponent* System = StirPool[Index];
		Count += System && System->IsActive() && StirAirUntil.IsValidIndex(Index) && StirClock < StirAirUntil[Index] ? 1 : 0;
	}
	return Count;
}

int32 UDreamCityLeavesComponent::Whirling() const
{
	return WhirlPool.FilterByPredicate([](const UNiagaraComponent* System) { return System && System->IsActive(); }).Num();
}

int32 UDreamCityLeavesComponent::SystemsActive() const
{
	int32 Count = 0;
	for (const TArray<TObjectPtr<UNiagaraComponent>>* Systems : { &Pool, &StirPool, &WhirlPool })
	{
		for (const UNiagaraComponent* System : *Systems)
		{
			Count += System && System->IsActive() ? 1 : 0;
		}
	}
	return Count;
}

void UDreamCityLeavesComponent::PutAway()
{
	for (TArray<TObjectPtr<UNiagaraComponent>>* Systems : { &Pool, &StirPool, &WhirlPool })
	{
		for (UNiagaraComponent* System : *Systems)
		{
			if (System && System->IsActive())
			{
				System->DeactivateImmediate();
			}
		}
	}
	for (int32& Tree : PoolTree)
	{
		Tree = INDEX_NONE;
	}
	for (double& Until : StirAirUntil)
	{
		Until = 0.0;
	}
	Lately.Reset();
	StirredLastSecond.Reset();
	Front.bOn = false;
	Falling = 0;
	Losing = 0;
	bPutAway = true;
}

int32 UDreamCityLeavesComponent::StirredLying() const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < StirPool.Num(); ++Index)
	{
		const UNiagaraComponent* System = StirPool[Index];
		Count += System && System->IsActive() && !(StirAirUntil.IsValidIndex(Index) && StirClock < StirAirUntil[Index]) ? 1 : 0;
	}
	return Count;
}

int32 UDreamCityLeavesComponent::WhirlsLately() const
{
	return WhirlTimes.FilterByPredicate([this](const double When) { return StirClock - When <= 60.0; }).Num();
}

int32 UDreamCityLeavesComponent::StirredLeavesHeld() const
{
	int32 Count = 0;
	for (const UNiagaraComponent* System : StirPool)
	{
		Count += DreamCityLeavesPrivate::LeavesOf(System);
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
	// The one truth is the collection: whatever sets the season sets it there.
	const float Season = UDreamCityWeatherLibrary::GetSeason(this);
	ReadTrees();
	FallFrom(View, Facing, Season);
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

void UDreamCityLeavesComponent::ReadAround(UDreamCityData& Data, const FIntPoint& Cell)
{
	using DreamCityLeavesPrivate::InBox;
	// The window's 2 by 2 and a ring round it: those it moves to next, read ahead.
	const FIntPoint Min = Cell - FIntPoint(1, 1);
	const FIntPoint Max = Cell + FIntPoint(2, 2);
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
				}
				continue;
			}
			TUniquePtr<FReading> Read = MakeUnique<FReading>();
			FBulkDataBatchRequest::NewBatch(1).Read(Kept->Bytes, 0, MAX_uint64, FBulkDataRequest::DefaultPriority, Read->Buffer).Issue(Read->Request);
			Reading.Add(Each, MoveTemp(Read));
		}
	}
}

void UDreamCityLeavesComponent::Stir(const FVector& View, const float DeltaTime, const FVector& Facing, const float FieldOfView)
{
	using namespace DreamCity::Leaves;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	StirClock += FMath::Max(DeltaTime, 0.0f);
	const FStirRules Rules = StirRulesNow();
	// What stirred is kept as long as it may hold another back, and a second for the report; whirlwinds a minute.
	const double Keep = FMath::Max(FMath::Max(Rules.PlaceCooldown, FMath::Max(Rules.VehicleCooldown, Rules.PersonCooldown)), 1.0f);
	Lately.RemoveAll([this, Keep](const FStirred& Each) { return StirClock - Each.When > Keep; });
	StirredLastSecond.RemoveAll([this](const FStirred& Each) { return StirClock - Each.When > 1.0; });
	WhirlTimes.RemoveAll([this](const double When) { return StirClock - When > 60.0; });

	// Nothing to stir without leaves lying, places to stir them at or the ground's maps to say where they gather.
	UDreamCityData* Data = City();
	const int32 Places = StirPlacesNow();
	const int32 PerPlace = StirLeavesNow();
	const float Litter = UDreamCityWeatherLibrary::GetLitter(this);
	const float Snow = UDreamCityWeatherLibrary::GetWeather(this).Snow;
	const FDreamCityWindSample Wind = DreamCity::Wind::At(World, View);
	const float GustBefore = WasGust;
	WasGust = Wind.Gust;
	UNiagaraSystem* Asset = Places > 0 && PerPlace > 0 && Litter > 0.001f && Data && !Data->GroundLeaves.IsEmpty() ? Load(StirredLeaves, bStirredTried) : nullptr;
	if (!Asset)
	{
		Front.bOn = false;
		return;
	}
	if (Data != MapsOf.Get())
	{
		// Another city's maps, or none read yet: reads of the last let go as they finish.
		MapsOf = Data;
		MapsRead.Reset();
	}
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	WindowCell = WindowOf(CitySpace.InverseTransformPosition(View));
	ReadAround(*Data, WindowCell);
	const double Radius = StirRadiusNow();
	FStirView Seen;
	Seen.At = FVector2D(View);
	Seen.Facing = FVector2D(Facing);
	Seen.HalfAngle = FMath::Clamp(FieldOfView * 0.5f + 10.0f, 10.0f, 180.0f);
	// The view's ground a front sweeps and a whirlwind rises on, no farther than leaves are stirred at all.
	FStirRules Area = Rules;
	Area.FrontFar = FMath::Min(Rules.FrontFar, static_cast<float>(Radius));
	Area.FrontNear = FMath::Min(Rules.FrontNear, Area.FrontFar);
	const float WindSpeed = static_cast<float>(Wind.Velocity.Size2D());

	// A gust's front across the view: another plugin's, where it says where one is -- its rows from where it first said it
	// was -- or else one of the leaves' own, sent as the wind's gust rises and going with the wind while it lasts. The rows
	// it crossed this step stir their places, each a gust's, its own front's.
	TArray<FDreamCityStir> Stirs;
	double From = Front.Travelled;
	FDreamCityGustFront Told;
	if (FrontFromSource(*World, Told))
	{
		const FVector2D Way = Told.Way.GetSafeNormal();
		if (!bSourceFront || FVector2D::DotProduct(Way, Front.Way) < 0.99)
		{
			Front = FGustFront();
			Front.Origin = Told.At;
			Front.Way = Way;
			Front.Key = ++FrontsMade;
			FrontCarry = 0.0f;
		}
		bSourceFront = true;
		From = Front.Travelled;
		Front.Travelled = FVector2D::DotProduct(Told.At - Front.Origin, Front.Way);
		Front.Ends = TNumericLimits<double>::Max();
		Front.Speed = Told.Speed;
		Front.bOn = Told.bGoing && !Way.IsNearlyZero();
		From = Front.bOn ? From : Front.Travelled;
	}
	else
	{
		if (bSourceFront)
		{
			Front.bOn = false;
			bSourceFront = false;
		}
		if (GustBefore < Rules.GustThreshold && Wind.Gust >= Rules.GustThreshold && WindSpeed >= Rules.GustMinSpeed)
		{
			Front = StartFront(Seen, FVector2D(Wind.Velocity), Area);
			Front.Key = ++FrontsMade;
			FrontCarry = 0.0f;
		}
		From = AdvanceFront(Front, Wind.Gust, WindSpeed, DeltaTime, Rules);
	}
	if (Front.Travelled > From)
	{
		// Of the places it crossed where leaves gather, as many as the budget keeps up with, the nearest first (PaceFront).
		TArray<FVector2D> Gathered;
		for (const FVector2D& Place : FrontPlaces(Front, From, Front.Travelled, Seen, Area, StirRandom))
		{
			float Gathering = 0.0f;
			float Height = 0.0f;
			if (GroundAt(MapsRead, FVector2D(CitySpace.InverseTransformPosition(FVector(Place, View.Z))), Gathering, Height) && Gathering > 0.0f)
			{
				Gathered.Add(Place);
			}
		}
		for (const int32 Index : PaceFront(Gathered, Seen, Places, DreamCityLeavesPrivate::InTheAir, DeltaTime, FrontCarry))
		{
			const FVector2D& Place = Gathered[Index];
			FDreamCityStir Gust;
			Gust.At = FVector(Place, View.Z);
			Gust.Velocity = Wind.Velocity;
			Gust.Strength = FMath::Max(Wind.Gust, Rules.GustThreshold);
			Gust.Kind = EDreamCityStirKind::Gust;
			Gust.Key = Front.Key;
			Stirs.Add(Gust);
		}
	}

	// Now and then a whirlwind where the wind blows hard, at an open place of the view's ground where leaves gather, one at a
	// time, the nearest such of its tries within the view's own field of view, to be seen: in a game's world alone, where the
	// city's cells collide -- in the editor's they do not, and every place would seem open.
	const bool bWhirling = !WhirlTimes.IsEmpty() && StirClock - WhirlTimes.Last() < Rules.WhirlFor + 1.0;
	if (World->IsGameWorld() && !bWhirling && WhirlDue(WindSpeed, DeltaTime, StirRandom.FRand(), Rules))
	{
		const FVector2D Ahead = Seen.Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Seen.Facing.GetSafeNormal();
		const float Aside = FMath::Max(Seen.HalfAngle - 10.0f, 5.0f);
		TOptional<FVector> Nearest;
		for (int32 Try = 0; Try < DreamCityLeavesPrivate::WhirlTries; ++Try)
		{
			const double Turn = Seen.Facing.IsNearlyZero() ? StirRandom.FRandRange(-180.0f, 180.0f) : StirRandom.FRandRange(-Aside, Aside);
			const double Away = FMath::Sqrt(FMath::Lerp(FMath::Square(Area.FrontNear), FMath::Square(Area.FrontFar), StirRandom.FRand()));
			const FVector2D Point = Seen.At + Ahead.GetRotated(Turn) * Away;
			float Gathering = 0.0f;
			float Height = 0.0f;
			if (!GroundAt(MapsRead, FVector2D(CitySpace.InverseTransformPosition(FVector(Point, View.Z))), Gathering, Height) || Gathering <= 0.0f)
			{
				continue;
			}
			const FVector Ground(Point, Height + CitySpace.GetLocation().Z);
			TArray<bool> Clear;
			for (int32 Way = 0; Way < DreamCityLeavesPrivate::WhirlRays; ++Way)
			{
				const double Angle = UE_TWO_PI * Way / DreamCityLeavesPrivate::WhirlRays;
				const FVector Start = Ground + FVector(0.0, 0.0, DreamCityLeavesPrivate::WhirlRayHeight);
				FHitResult Hit;
				Clear.Add(!World->LineTraceSingleByChannel(Hit, Start, Start + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * DreamCityLeavesPrivate::WhirlRayLength,
					ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DreamCityWhirl), false)));
			}
			if (IsOpen(Clear) && (!Nearest.IsSet() || FVector::DistSquaredXY(Ground, View) < FVector::DistSquaredXY(Nearest.GetValue(), View)))
			{
				Nearest = Ground;
			}
		}
		if (Nearest.IsSet())
		{
			FDreamCityStir Whirl;
			Whirl.At = Nearest.GetValue();
			Whirl.Velocity = Wind.Velocity;
			Whirl.Strength = 1.0f;
			Whirl.Kind = EDreamCityStirKind::Whirl;
			Whirl.Key = ++FrontsMade;
			Stirs.Add(Whirl);
			WhirlTimes.Add(StirClock);
		}
	}
	// What the world's sources say: its traffic, its crowd, another plugin's.
	StirsNear(*World, View, Radius, Stirs);
	FMemory::Memzero(Offered);
	for (const FDreamCityStir& Each : Stirs)
	{
		++Offered[static_cast<int32>(Each.Kind)];
	}

	// A whirlwind, the leaves' own or a source's, at a whirlwind's system of its own -- two at most -- none of the places'
	// budget: WhirlLeavesNow gathered up from the ground over its first seconds, as the fallen leaves lie and none under snow,
	// held WhirlFor and lifted WhirlHeight, each a little either way, the whole drifting on the wind short of what stands in
	// its way.
	UNiagaraSystem* Whirled = Load(WhirledLeaves, bWhirledTried);
	for (const FDreamCityStir& Each : Stirs)
	{
		if (Each.Kind != EDreamCityStirKind::Whirl || !Whirled || FVector::DistSquaredXY(Each.At, View) > FMath::Square(Radius))
		{
			continue;
		}
		int32 Free = WhirlPool.IndexOfByPredicate([](const UNiagaraComponent* System) { return System && !System->IsActive(); });
		if (Free == INDEX_NONE && WhirlPool.Num() < DreamCityLeavesPrivate::Whirlwinds)
		{
			Free = WhirlPool.Add(MakeSystem(Whirled));
		}
		const float Leaves = static_cast<float>(WhirlLeavesNow()) * FMath::Clamp(Litter, 0.0f, 1.0f) * (1.0f - FMath::Clamp(Snow, 0.0f, 1.0f));
		if (Free == INDEX_NONE || Leaves < 1.0f)
		{
			continue;
		}
		float Gathering = 0.0f;
		float Height = static_cast<float>(CitySpace.InverseTransformPosition(Each.At).Z);
		GroundAt(MapsRead, FVector2D(CitySpace.InverseTransformPosition(Each.At)), Gathering, Height);
		const float Ground = Height + static_cast<float>(CitySpace.GetLocation().Z);
		const FVector At(Each.At.X, Each.At.Y, Ground);
		const FDreamCityWindSample There = DreamCity::Wind::At(World, At);
		const FVector Blowing = There.Velocity.GetSafeNormal2D();
		// Holding them a second at least after it has gathered the last; drifting no farther in that time than the width of
		// its top short of what stands in its way, a metre up.
		const float Hold = FMath::Max(Rules.WhirlFor + StirRandom.FRandRange(-1.0f, 1.0f), DreamCity::Leaves::Whirled::Gathers + 1.0f);
		float Drifts = FMath::Clamp(static_cast<float>(There.Velocity.Size2D()) * DreamCity::Leaves::Whirled::DriftOfWind, DreamCity::Leaves::Whirled::DriftLeast,
			DreamCity::Leaves::Whirled::DriftMost);
		FHitResult Hit;
		const FVector Raised = At + FVector(0.0, 0.0, 100.0);
		if (!Blowing.IsNearlyZero() && World->LineTraceSingleByChannel(Hit, Raised, Raised + Blowing * (Drifts * Hold + DreamCity::Leaves::Whirled::Clearance), ECC_Visibility,
			FCollisionQueryParams(SCENE_QUERY_STAT(DreamCityWhirlDrift), false)))
		{
			Drifts = FMath::Max(static_cast<float>(Hit.Distance) - DreamCity::Leaves::Whirled::Clearance, 0.0f) / Hold;
		}
		UNiagaraComponent* System = WhirlPool[Free];
		if (System->GetAsset() != Whirled)
		{
			System->SetAsset(Whirled);
		}
		System->SetWorldLocation(At);
		System->SetVariableFloat(DreamCity::Leaves::Whirled::Rate, Leaves / DreamCity::Leaves::Whirled::Gathers);
		System->SetVariableFloat(DreamCity::Leaves::Whirled::Ground, Ground);
		System->SetVariableVec3(DreamCity::Leaves::Whirled::Wind, There.Velocity);
		System->SetVariableFloat(DreamCity::Leaves::Whirled::Gust, There.Gust);
		System->SetVariableFloat(DreamCity::Leaves::Whirled::Hold, Hold);
		System->SetVariableFloat(DreamCity::Leaves::Whirled::Lift, FMath::Max(Rules.WhirlHeight + StirRandom.FRandRange(-100.0f, 100.0f), 50.0f));
		System->SetVariableVec3(DreamCity::Leaves::Whirled::Drift, Blowing * Drifts);
		System->Activate(true);
		StirredLastSecond.Add({ At, Each.Key, Each.Kind, StirClock });
	}
	Stirs.RemoveAll([](const FDreamCityStir& Each) { return Each.Kind == EDreamCityStirKind::Whirl; });

	// Each let through by the rules, where leaves gather, as many as gather there; a vehicle's behind it, in its gutter. Each
	// rises from its kind's patch, a gust front's up to FrontDelay after the front reaches it.
	struct FCandidate
	{
		FDreamCityStir Stir;
		FVector Flung = FVector::ZeroVector;
		float Ground = 0.0f;
		int32 Count = 0;
		float Delay = 0.0f;
		FVector2D Patch = FVector2D::ZeroVector;
	};
	TArray<FCandidate> Candidates;
	for (const FDreamCityStir& Each : Stirs)
	{
		if (!LetStir(Each, StirClock, Lately, Rules))
		{
			continue;
		}
		FCandidate Candidate;
		Candidate.Stir = Each;
		Candidate.Flung = Each.Velocity * DreamCityLeavesPrivate::FlungOf(Each.Kind);
		float Gathering = 0.0f;
		float Height = 0.0f;
		bool bGround = false;
		if (Each.Kind == EDreamCityStirKind::Vehicle)
		{
			const FVector Along = Each.Velocity.GetSafeNormal2D();
			const FVector Side(-Along.Y, Along.X, 0.0);
			const double Road = CitySpace.InverseTransformPosition(Each.At).Z;
			// Its gutters: each side, out from it over the road -- none past where the ground steps up off it, onto a kerb -- the
			// band where most leaves gather, its outermost the nearest the kerb; of the two sides, where more gather, the nearer
			// where as many do. None where no leaves gather along the road, its traffic sweeping the rest away.
			FVector Out = FVector::ZeroVector;
			double Nearest = TNumericLimits<double>::Max();
			for (const double Way : { -1.0, 1.0 })
			{
				float Most = 0.0f;
				float MostHeight = 0.0f;
				double MostOut = 0.0;
				for (double Sideways = DreamCityLeavesPrivate::VehicleReachFrom; Sideways <= DreamCityLeavesPrivate::VehicleReachTo; Sideways += DreamCityLeavesPrivate::VehicleReachStep)
				{
					const FVector At = Each.At - Along * DreamCityLeavesPrivate::VehicleBehind + Side * (Way * Sideways);
					float Here = 0.0f;
					float HereHeight = 0.0f;
					if (!GroundAt(MapsRead, FVector2D(CitySpace.InverseTransformPosition(At)), Here, HereHeight) || Here <= 0.0f)
					{
						continue;
					}
					if (FMath::Abs(HereHeight - Road) > DreamCityLeavesPrivate::RoadLevel)
					{
						break;
					}
					if (Here >= Most)
					{
						Most = Here;
						MostHeight = HereHeight;
						MostOut = Sideways;
					}
				}
				if (Most > 0.0f && (Most > Gathering || (Most == Gathering && MostOut < Nearest)))
				{
					Gathering = Most;
					Height = MostHeight;
					Nearest = MostOut;
					bGround = true;
					Candidate.Stir.At = Each.At - Along * DreamCityLeavesPrivate::VehicleBehind + Side * (Way * MostOut);
					Out = Side * Way;
				}
			}
			// After it most, and a little out to the gutter's side.
			Candidate.Flung += Out * (Each.Velocity.Size2D() * DreamCityLeavesPrivate::VehicleFlungOut);
		}
		else
		{
			bGround = GroundAt(MapsRead, FVector2D(CitySpace.InverseTransformPosition(Each.At)), Gathering, Height);
		}
		// A vehicle or a person has tried, whether or not any leaves rise: it tries again only after its cooldown. A place is
		// taken once it is stirred (below).
		if (Each.Kind == EDreamCityStirKind::Vehicle || Each.Kind == EDreamCityStirKind::Person)
		{
			Lately.Add({ Candidate.Stir.At, Each.Key, Each.Kind, StirClock });
		}
		const float Leaves = bGround ? StirLeaves(Each, Gathering, Litter, Snow, PerPlace, Rules) : 0.0f;
		Candidate.Count = FMath::FloorToInt32(Leaves) + (FMath::FRand() < FMath::Frac(Leaves) ? 1 : 0);
		if (Candidate.Count <= 0 || FVector::DistSquaredXY(Candidate.Stir.At, View) > FMath::Square(Radius))
		{
			continue;
		}
		Candidate.Ground = Height + static_cast<float>(CitySpace.GetLocation().Z);
		Candidate.Patch = DreamCityLeavesPrivate::PatchOf(Each.Kind);
		Candidate.Delay = Each.Kind == EDreamCityStirKind::Gust && Each.Key != 0 ? StirRandom.FRandRange(0.0f, FMath::Max(Rules.FrontDelay, 0.0f)) : 0.0f;
		Candidates.Add(Candidate);
	}

	// As many as there are places free of leaves in the air, those in sight first, the nearest first (RankStirs); each at a
	// system done -- its leaves all lain and gone -- or one made, as many as SystemsAPlace a place at most: none while all of
	// those still hold leaves.
	TArray<FVector> At;
	for (const FCandidate& Candidate : Candidates)
	{
		At.Add(Candidate.Stir.At);
	}
	StirAirUntil.SetNum(StirPool.Num());
	for (const int32 Index : WithinBudget(At, Seen, Rules, Places - Stirring()))
	{
		const FCandidate& Candidate = Candidates[Index];
		int32 Free = StirPool.IndexOfByPredicate([](const UNiagaraComponent* Each) { return Each && !Each->IsActive(); });
		if (Free == INDEX_NONE)
		{
			if (StirPool.Num() >= Places * DreamCityLeavesPrivate::SystemsAPlace)
			{
				break;
			}
			Free = StirPool.Add(MakeSystem(Asset));
			StirAirUntil.Add(0.0);
		}
		UNiagaraComponent* System = StirPool[Free];
		StirAirUntil[Free] = StirClock + Candidate.Delay + DreamCityLeavesPrivate::InTheAir;
		if (System->GetAsset() != Asset)
		{
			System->SetAsset(Asset);
		}
		const FVector Ground(Candidate.Stir.At.X, Candidate.Stir.At.Y, Candidate.Ground);
		const FDreamCityWindSample There = DreamCity::Wind::At(World, Ground);
		System->SetWorldLocation(Ground);
		System->SetVariableInt(DreamCityLeavesStirred::Count, Candidate.Count);
		System->SetVariableVec3(DreamCityLeavesStirred::Direction, Candidate.Flung);
		System->SetVariableFloat(DreamCityLeavesStirred::Strength, FMath::Clamp(Candidate.Stir.Strength, 0.0f, 1.0f));
		System->SetVariableFloat(DreamCityLeavesStirred::Ground, Candidate.Ground);
		System->SetVariableVec3(DreamCityLeavesStirred::Wind, There.Velocity);
		System->SetVariableFloat(DreamCityLeavesStirred::Gust, There.Gust);
		System->SetVariableFloat(DreamCityLeavesStirred::Delay, Candidate.Delay);
		System->SetVariableFloat(DreamCityLeavesStirred::Along, static_cast<float>(Candidate.Patch.X));
		System->SetVariableFloat(DreamCityLeavesStirred::Across, static_cast<float>(Candidate.Patch.Y));
		System->Activate(true);
		StirredLastSecond.Add({ Candidate.Stir.At, Candidate.Stir.Key, Candidate.Stir.Kind, StirClock });
		if (Candidate.Stir.Kind != EDreamCityStirKind::Vehicle && Candidate.Stir.Kind != EDreamCityStirKind::Person)
		{
			Lately.Add({ Candidate.Stir.At, Candidate.Stir.Key, Candidate.Stir.Kind, StirClock });
		}
	}
}

void UDreamCityLeavesComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// None falling, stirred or whirled while the ambience keeps the leaves off, or another draws them: put away at once, no
	// trees nor places looked at; all looked at afresh as they are on again.
	if (!DreamCity::Ambience::Of(World).bLeaves || DreamCity::Leaves::IsDrawnElsewhere(World))
	{
		if (!bPutAway)
		{
			PutAway();
		}
		return;
	}
	if (bPutAway)
	{
		bPutAway = false;
		bRefreshed = false;
		SinceStir = StirInterval;
	}
	// The view: the first player's camera, the way it looks and how wide, or in the editor the location the last view was
	// drawn from, every way alike.
	FVector View = GetComponentLocation();
	FVector Facing = FVector::ZeroVector;
	float FieldOfView = 90.0f;
	if (const APlayerController* Player = World->GetFirstPlayerController())
	{
		FRotator Looking;
		Player->GetPlayerViewPoint(View, Looking);
		Facing = Looking.Vector();
		FieldOfView = Player->PlayerCameraManager ? Player->PlayerCameraManager->GetFOVAngle() : FieldOfView;
	}
	else if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		View = World->ViewLocationsRenderedLastFrame[0];
	}
	SinceStir += DeltaTime;
	if (SinceStir >= StirInterval)
	{
		Stir(View, SinceStir, Facing, FieldOfView);
		SinceStir = 0.0f;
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
	bStirredTried = false;
	bWhirledTried = false;
	StirRandom.Initialize(static_cast<int32>(GetUniqueID() * 2654435761u ^ static_cast<uint32>(FPlatformTime::Cycles())));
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
	for (UNiagaraComponent* System : StirPool)
	{
		if (System)
		{
			System->DestroyComponent();
		}
	}
	for (UNiagaraComponent* System : WhirlPool)
	{
		if (System)
		{
			System->DestroyComponent();
		}
	}
	Pool.Reset();
	PoolTree.Reset();
	StirPool.Reset();
	StirAirUntil.Reset();
	WhirlPool.Reset();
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
	Lately.Reset();
	StirredLastSecond.Reset();
	FMemory::Memzero(Offered);
	WasGust = 0.0f;
	StirClock = 0.0;
	Front = DreamCity::Leaves::FGustFront();
	FrontCarry = 0.0f;
	bSourceFront = false;
	WhirlTimes.Reset();
	Falling = 0;
	Losing = 0;
	TreesOf.Reset();
	PointsRead = 0;
	TreesRead.Reset();
	bRefreshed = false;
	SinceStir = 0.0f;
	Super::OnUnregister();
}
