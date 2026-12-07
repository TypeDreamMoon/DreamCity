// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigationRuntime.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "AI/NavigationModifier.h"
#include "DreamCityData.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityKit.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavMarks.h"
#include "DreamCitySpotUser.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NavAreas/NavArea_Null.h"

namespace DreamCityNavigationRuntimePrivate
{
	/** Whether a point in plan lies in a box's plan. */
	bool InPlan(const FBox& Box, const FVector& Point)
	{
		return Point.X >= Box.Min.X && Point.X <= Box.Max.X && Point.Y >= Box.Min.Y && Point.Y <= Box.Max.Y;
	}

	/** The middle of a mark: of its outline's points, halfway up. */
	FVector MiddleOf(const FDreamCityRuntimeNavMark& Mark)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Mark.Points)
		{
			Sum += Point;
		}
		return FVector(Mark.Points.IsEmpty() ? Sum : Sum / Mark.Points.Num(), (Mark.MinZ + Mark.MaxZ) * 0.5);
	}

	/** Whether two lists of marks mark the same, in the same order. */
	bool Same(TConstArrayView<FDreamCityRuntimeNavMark> A, TConstArrayView<FDreamCityRuntimeNavMark> B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (A[Index].Area != B[Index].Area || A[Index].MinZ != B[Index].MinZ || A[Index].MaxZ != B[Index].MaxZ || A[Index].Points != B[Index].Points)
			{
				return false;
			}
		}
		return true;
	}
}

UDreamCityRuntimeNavComponent::UDreamCityRuntimeNavComponent()
{
	// An element of the navigation of its own, whatever its actor's root.
	bAttachToOwnersRoot = false;
}

void UDreamCityRuntimeNavComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	for (const FDreamCityRuntimeNavMark& Mark : Marks)
	{
		if (!Mark.Area || Mark.Points.Num() < 3)
		{
			continue;
		}
		TArray<FVector, TInlineAllocator<16>> Points;
		for (const FVector2D& Point : Mark.Points)
		{
			Points.Add(FVector(Point, Mark.MinZ));
			Points.Add(FVector(Point, Mark.MaxZ));
		}
		Data.Modifiers.Add(FAreaNavModifier(TConstArrayView<FVector>(Points), ENavigationCoordSystem::Unreal, FTransform::Identity, Mark.Area));
	}
}

void UDreamCityRuntimeNavComponent::CalcAndCacheBounds() const
{
	Bounds = FBox(ForceInit);
	for (const FDreamCityRuntimeNavMark& Mark : Marks)
	{
		for (const FVector2D& Point : Mark.Points)
		{
			Bounds += FVector(Point, Mark.MinZ);
			Bounds += FVector(Point, Mark.MaxZ);
		}
	}
	bBoundsInitialized = true;
}

namespace DreamCity::Navigation
{
	TSubclassOf<UNavAreaBase> AreaOfDoorway(const EDreamCityDoorwayMark Mark)
	{
		switch (Mark)
		{
		case EDreamCityDoorwayMark::Door: return UDreamCityNavAreaDoor::StaticClass();
		case EDreamCityDoorwayMark::Locked: return UDreamCityNavAreaDoorLocked::StaticClass();
		case EDreamCityDoorwayMark::NotReady: return UNavArea_Null::StaticClass();
		default: return nullptr;
		}
	}

	FDreamCityRuntimeNavMark DoorwayMark(const FVector& Outside, const FVector& Inside, const double Width, const TSubclassOf<UNavAreaBase> Area)
	{
		FDreamCityRuntimeNavMark Mark;
		const FVector2D In = FVector2D(Inside - Outside).GetSafeNormal();
		const FVector2D Side = FVector2D(-In.Y, In.X) * (Width * 0.5);
		const FVector2D A(Outside);
		const FVector2D B(Inside);
		Mark.Points = { A - Side, B - Side, B + Side, A + Side };
		Mark.MinZ = FMath::Min(Outside.Z, Inside.Z) - DoorwayBelow;
		Mark.MaxZ = FMath::Max(Outside.Z, Inside.Z) + DoorwayAbove;
		Mark.Area = Area;
		return Mark;
	}

	FDreamCityRuntimeNavMark ObstacleMark(const FBox& Box)
	{
		FDreamCityRuntimeNavMark Mark;
		const FVector2D Min = FVector2D(Box.Min) - FVector2D(ObstacleGrow);
		const FVector2D Max = FVector2D(Box.Max) + FVector2D(ObstacleGrow);
		Mark.Points = { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) };
		Mark.MinZ = Box.Min.Z - ObstacleDown;
		Mark.MaxZ = Box.Max.Z;
		Mark.Area = UNavArea_Null::StaticClass();
		return Mark;
	}

	FDreamCityRuntimeNavMark BlockadeMark(const FVector& Location, const FVector& Across, const double Width, const double MinZ, const double MaxZ,
		const TSubclassOf<UNavAreaBase> Area)
	{
		const FVector2D Out = FVector2D(Across).GetSafeNormal().IsNearlyZero() ? FVector2D(1.0, 0.0) : FVector2D(Across).GetSafeNormal();
		const FVector2D Along(-Out.Y, Out.X);
		const FVector2D Middle(Location);
		const FVector2D Deep = Out * (BlockadeDepth * 0.5);
		const FVector2D Wide = Along * (Width * 0.5);
		FDreamCityRuntimeNavMark Mark;
		// Counter-clockwise.
		Mark.Points = { Middle - Deep - Wide, Middle + Deep - Wide, Middle + Deep + Wide, Middle - Deep + Wide };
		Mark.MinZ = MinZ;
		Mark.MaxZ = MaxZ;
		Mark.Area = Area ? Area : TSubclassOf<UNavAreaBase>(UDreamCityNavAreaBlockade::StaticClass());
		return Mark;
	}
}

UDreamCityNavigationSubsystem* UDreamCityNavigationSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityNavigationSubsystem>() : nullptr;
}

bool UDreamCityNavigationSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityNavigationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UDreamCityInteractionSubsystem* Interaction = Collection.InitializeDependency<UDreamCityInteractionSubsystem>();
	if (!Interaction)
	{
		return;
	}
	DrawnHandle = Interaction->OnCellDrawn.AddUObject(this, &UDreamCityNavigationSubsystem::CellDrawn);
	GoneHandle = Interaction->OnCellGone.AddUObject(this, &UDreamCityNavigationSubsystem::CellGone);
	AreaHandle = Interaction->OnAreaChanged.AddUObject(this, &UDreamCityNavigationSubsystem::AreaChanged);
	ToldHandle = Interaction->OnAreasTold.AddUObject(this, &UDreamCityNavigationSubsystem::AreasTold);
	Teller = Interaction;
	DoorHandle = Interaction->OnDoorAccessChanged.AddUObject(this, &UDreamCityNavigationSubsystem::DoorAccessChanged);
}

void UDreamCityNavigationSubsystem::Deinitialize()
{
	if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
	{
		Interaction->OnCellDrawn.Remove(DrawnHandle);
		Interaction->OnCellGone.Remove(GoneHandle);
		Interaction->OnAreaChanged.Remove(AreaHandle);
		Interaction->OnAreasTold.Remove(ToldHandle);
		Interaction->OnDoorAccessChanged.Remove(DoorHandle);
	}
	for (TPair<FCellKey, FCell>& Each : Cells)
	{
		if (AActor* Actor = Each.Value.Actor.Get())
		{
			Actor->Destroy();
		}
	}
	if (AActor* Actor = Loose.Actor.Get())
	{
		Actor->Destroy();
	}
	Loose = FCell();
	Cells.Reset();
	CellsOfDoor.Reset();
	Named.Reset();
	Whole.Reset();
	Cities.Reset();
	Super::Deinitialize();
}

TStatId UDreamCityNavigationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityNavigationSubsystem, STATGROUP_Tickables);
}

EDreamCityDoorwayMark UDreamCityNavigationSubsystem::MarkOf(const UDreamCityData& City, const int32 Item) const
{
	const UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction)
	{
		return EDreamCityDoorwayMark::None;
	}
	if (!FMath::IsNearlyZero(Interaction->DoorOpenOf(City, Item)))
	{
		return EDreamCityDoorwayMark::None;
	}
	switch (Interaction->IsDoorLocked(City, Item))
	{
	case EDreamCityDoorAccess::Locked: return EDreamCityDoorwayMark::Locked;
	case EDreamCityDoorAccess::NotReady: return EDreamCityDoorwayMark::NotReady;
	default: return EDreamCityDoorwayMark::Door;
	}
}

void UDreamCityNavigationSubsystem::CellDrawn(const FDreamCityDrawnCell& Drawn, const FBox& Bounds)
{
	using namespace DreamCityNavigationRuntimePrivate;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	UWorld* World = GetWorld();
	if (!Interaction || !World || !Drawn.City || !Drawn.Owner || !Bounds.IsValid)
	{
		return;
	}
	const UDreamCityData& City = *Drawn.City;
	const FCellKey Key(FObjectKey(Drawn.Owner), Drawn.Cell);
	CellGone(FObjectKey(Drawn.Owner), Drawn.Cell);
	FCell& Cell = Cells.Add(Key);
	Cell.City = &City;
	Cell.Bounds = Bounds;
	Cities.Add(FObjectKey(&City), &City);

	// Its swinging and sliding doors -- not a curtain or a shop front, which stand still and are geometry -- each asked now:
	// those it draws, so that a door by two cells whose bounds overlap is one cell's.
	TArray<int32> Items;
	DreamCity::Interaction::ItemsIn(City.Interaction, FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max)), Items);
	TMap<FDreamCityId, int32> Doors;
	for (const int32 Item : Items)
	{
		const FDreamCityKitDoor* Block = Interaction->DoorBlockOf(City, Item);
		if (Block && Block->Kind != EDreamCityDoorOpening::Pass)
		{
			Doors.Add(City.Interaction.Items.Pieces[Item], Item);
		}
	}
	for (const FDreamCityDrawnGroup& Group : Drawn.Groups)
	{
		// A door is a piece that moves, drawn apart.
		for (int32 Each = 0; Group.bMoves && Group.Pieces && Each < Group.Pieces->Num() && !Doors.IsEmpty(); ++Each)
		{
			int32 Item = INDEX_NONE;
			if (Doors.RemoveAndCopyValue((*Group.Pieces)[Each], Item))
			{
				Cell.Doors.Add(Item, MarkOf(City, Item));
				CellsOfDoor.FindOrAdd(FDoorKey(FObjectKey(&City), Item)).AddUnique(Key);
			}
		}
	}
	FindObstacles(Cell);

	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags = RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Bounds.GetCenter()), Spawn);
	if (!Actor)
	{
		return;
	}
	Cell.Actor = Actor;
	for (TWeakObjectPtr<UDreamCityRuntimeNavComponent>& Component : Cell.Components)
	{
		Component = NewObject<UDreamCityRuntimeNavComponent>(Actor, NAME_None, RF_Transient);
		Component->SetNavigationRelevancy(false);
	}
	// Marked before they are registered: each told the navigation once, as it is, or not at all where it marks nothing.
	Remark(Cell);
	for (const TWeakObjectPtr<UDreamCityRuntimeNavComponent>& Component : Cell.Components)
	{
		Component->RegisterComponent();
	}
	// A cell drawn: its part of the navigation, streamed in with it, may join what was apart.
	OnMarksChanged.Broadcast(Bounds);

	// It may draw pieces that cells drawn before it mark, which could read no mesh of them then: those cells marked again.
	for (TPair<FCellKey, FCell>& Each : Cells)
	{
		FCell& Other = Each.Value;
		if (Each.Key == Key || !Other.bGuessed || Other.City.Get() != &City || !Other.Bounds.Intersect(Bounds))
		{
			continue;
		}
		FindObstacles(Other);
		const FBox Changed = Remark(Other);
		if (Changed.IsValid)
		{
			OnMarksChanged.Broadcast(Changed);
		}
	}
	// What it stands over now its own, the world's no longer.
	RemarkLoose();
}

void UDreamCityNavigationSubsystem::CellGone(const FObjectKey Owner, const FIntPoint& Cell)
{
	const FCellKey Key(Owner, Cell);
	FCell Gone;
	if (!Cells.RemoveAndCopyValue(Key, Gone))
	{
		return;
	}
	if (const UDreamCityData* City = Gone.City.Get())
	{
		for (const TPair<int32, EDreamCityDoorwayMark>& Door : Gone.Doors)
		{
			const FDoorKey DoorKey(FObjectKey(City), Door.Key);
			if (TArray<FCellKey>* In = CellsOfDoor.Find(DoorKey))
			{
				In->Remove(Key);
				if (In->IsEmpty())
				{
					CellsOfDoor.Remove(DoorKey);
				}
			}
		}
	}
	if (AActor* Actor = Gone.Actor.Get())
	{
		Actor->Destroy();
	}
	OnMarksChanged.Broadcast(Gone.Bounds);
	RemarkLoose();
}

void UDreamCityNavigationSubsystem::FindObstacles(FCell& Cell)
{
	using namespace DreamCityNavigationRuntimePrivate;
	Cell.Obstacles.Reset();
	Cell.bGuessed = false;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* City = Cell.City.Get();
	if (!Interaction || !City)
	{
		return;
	}
	// Each in the cell its middle stands in, so that two cells' boxes overlapping mark it once: what of it takes the ground.
	Interaction->ForEachObstacle(*City, Cell.Bounds, [&Cell, Interaction, City](const FDreamCityId& Piece, const FBox& Box)
	{
		if (Box.IsValid && InPlan(Cell.Bounds, Box.GetCenter()))
		{
			Cell.bGuessed |= !Interaction->GroundOf(*City, Piece, Box, DreamCity::Navigation::ObstacleHeadroom, Cell.Obstacles);
		}
	});
}

FBox UDreamCityNavigationSubsystem::Remark(FCell& Cell)
{
	using namespace DreamCityNavigationRuntimePrivate;
	FBox Changed(ForceInit);
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const UDreamCityData* City = Cell.City.Get();
	if (!Interaction || !City)
	{
		return Changed;
	}
	TArray<FDreamCityRuntimeNavMark> Marks[NumAreas];
	for (const FBox& Box : Cell.Obstacles)
	{
		Marks[0].Add(DreamCity::Navigation::ObstacleMark(Box));
	}
	for (const TPair<int32, EDreamCityDoorwayMark>& Door : Cell.Doors)
	{
		FDreamCityDoorWay Way;
		const TSubclassOf<UNavAreaBase> Area = DreamCity::Navigation::AreaOfDoorway(Door.Value);
		if (Area && Interaction->DoorWay(*City, Door.Key, Way))
		{
			const int32 Slot = Door.Value == EDreamCityDoorwayMark::Door ? 1 : Door.Value == EDreamCityDoorwayMark::Locked ? 2 : 0;
			Marks[Slot].Add(DreamCity::Navigation::DoorwayMark(Way.Outside, Way.Inside, Way.Width, Area));
		}
	}
	// What is shut over the world: each by the cell its middle stands in.
	for (const TPair<TObjectKey<UObject>, TArray<FDreamCityRuntimeNavMark>>& Source : ShutMarks)
	{
		for (const FDreamCityRuntimeNavMark& Mark : Source.Value)
		{
			if (InPlan(Cell.Bounds, MiddleOf(Mark)))
			{
				Marks[SlotOf(Mark.Area.Get())].Add(Mark);
			}
		}
	}
	return Apply(Cell, Marks, City);
}

FBox UDreamCityNavigationSubsystem::Apply(FCell& Cell, TArray<FDreamCityRuntimeNavMark> (&Marks)[NumAreas], const UObject* Of)
{
	using namespace DreamCityNavigationRuntimePrivate;
	FBox Changed(ForceInit);
	for (int32 Slot = 0; Slot < NumAreas; ++Slot)
	{
		UDreamCityRuntimeNavComponent* Component = Cell.Components[Slot].Get();
		if (!Component || Same(Component->Marks, Marks[Slot]))
		{
			continue;
		}
		if (Marks[Slot].Num() > DreamCity::Navigation::MarksBudget && !Cell.bSaidOver)
		{
			Cell.bSaidOver = true;
			UE_LOG(LogDreamCityInteraction, Warning, TEXT("DCF1006: a cell of %s marks %d pieces of its navigation with %s as the game runs, more than %d: each tile of it looks at every one as it is made again"),
				*GetNameSafe(Of), Marks[Slot].Num(), *GetNameSafe(Marks[Slot][0].Area.Get()), DreamCity::Navigation::MarksBudget);
		}
		// Where it marked, and where it marks now.
		if (Component->IsNavigationRelevant())
		{
			Changed += Component->GetNavigationBounds();
		}
		Component->Marks = MoveTemp(Marks[Slot]);
		Component->UpdateNavigationBounds();
		if (!Component->Marks.IsEmpty())
		{
			Changed += Component->GetNavigationBounds();
		}
		// Nothing marked, not an element of the navigation at all; else told it anew.
		const bool bRelevant = !Component->Marks.IsEmpty();
		if (Component->IsNavigationRelevant() != bRelevant)
		{
			Component->SetNavigationRelevancy(bRelevant);
		}
		else if (bRelevant)
		{
			Component->RefreshNavigationModifiers();
		}
	}
	return Changed;
}

int32 UDreamCityNavigationSubsystem::SlotOf(const UClass* Area)
{
	return Area == UDreamCityNavAreaDoor::StaticClass() ? 1 : Area == UDreamCityNavAreaDoorLocked::StaticClass() ? 2
		: Area == UDreamCityNavAreaBlockade::StaticClass() ? 3 : 0;
}

void UDreamCityNavigationSubsystem::SetShutMarks(const UObject* Source, TArray<FDreamCityRuntimeNavMark> Marks)
{
	using namespace DreamCityNavigationRuntimePrivate;
	// Where it marked, and where it marks now: every cell there marked again.
	FBox Where(ForceInit);
	const auto Cover = [&Where](TConstArrayView<FDreamCityRuntimeNavMark> Of)
	{
		for (const FDreamCityRuntimeNavMark& Mark : Of)
		{
			Where += MiddleOf(Mark);
		}
	};
	if (const TArray<FDreamCityRuntimeNavMark>* Before = ShutMarks.Find(Source))
	{
		Cover(*Before);
	}
	Cover(Marks);
	if (Marks.IsEmpty())
	{
		ShutMarks.Remove(Source);
	}
	else
	{
		ShutMarks.Add(Source, MoveTemp(Marks));
	}
	if (!Where.IsValid)
	{
		return;
	}
	for (TPair<FCellKey, FCell>& Each : Cells)
	{
		FCell& Cell = Each.Value;
		if (!Cell.Bounds.Intersect(Where))
		{
			continue;
		}
		const FBox Changed = Remark(Cell);
		if (Changed.IsValid)
		{
			OnMarksChanged.Broadcast(Changed);
		}
	}
	// What no cell drawn stands over, the world's own.
	RemarkLoose();
}

void UDreamCityNavigationSubsystem::AreaChanged(const UDreamCityData& City, const FBox& Before, const FBox& After)
{
	// Of many places told at once, a cell several meet made again once, as all are told.
	const UDreamCityInteractionSubsystem* Interaction = Teller.Get();
	const bool bGather = Interaction && Interaction->IsTellingAreas();
	for (TPair<FCellKey, FCell>& Each : Cells)
	{
		FCell& Cell = Each.Value;
		if (Cell.City.Get() != &City || !((Before.IsValid && Cell.Bounds.Intersect(Before)) || (After.IsValid && Cell.Bounds.Intersect(After))))
		{
			continue;
		}
		if (bGather)
		{
			Stale.Add(Each.Key);
			continue;
		}
		Refind(Cell);
	}
}

void UDreamCityNavigationSubsystem::AreasTold()
{
	const TSet<FCellKey> Now = MoveTemp(Stale);
	Stale.Reset();
	for (const FCellKey& Key : Now)
	{
		if (FCell* Cell = Cells.Find(Key))
		{
			Refind(*Cell);
		}
	}
}

void UDreamCityNavigationSubsystem::Refind(FCell& Cell)
{
	FindObstacles(Cell);
	const FBox Changed = Remark(Cell);
	if (Changed.IsValid)
	{
		OnMarksChanged.Broadcast(Changed);
	}
}

void UDreamCityNavigationSubsystem::DoorAccessChanged(const UDreamCityData* City, const TConstArrayView<int32> Items)
{
	// Named doors are asked before a whole city's: a few told by name never wait behind thousands told at once.
	if (City && !Items.IsEmpty())
	{
		for (const int32 Item : Items)
		{
			const FDoorKey Key(FObjectKey(City), Item);
			if (CellsOfDoor.Contains(Key))
			{
				Named.AddUnique(Key);
			}
		}
		return;
	}
	for (const TPair<FDoorKey, TArray<FCellKey>>& Door : CellsOfDoor)
	{
		if (!City || Door.Key.Key == FObjectKey(City))
		{
			Whole.Add(Door.Key);
		}
	}
}

void UDreamCityNavigationSubsystem::Tick(float DeltaTime)
{
	TSet<FCellKey> Changed;
	int32 Left = DoorsPerFrame;
	for (TArray<FDoorKey>* Queue : { &Named, &Whole })
	{
		int32 Taken = 0;
		for (; Taken < Queue->Num() && Left > 0; ++Taken, --Left)
		{
			const FDoorKey& Door = (*Queue)[Taken];
			const TWeakObjectPtr<const UDreamCityData>* City = Cities.Find(Door.Key);
			const TArray<FCellKey>* In = CellsOfDoor.Find(Door);
			if (!City || !City->IsValid() || !In)
			{
				continue;
			}
			const EDreamCityDoorwayMark Now = MarkOf(*City->Get(), Door.Value);
			for (const FCellKey& Key : *In)
			{
				FCell* Cell = Cells.Find(Key);
				EDreamCityDoorwayMark* Was = Cell ? Cell->Doors.Find(Door.Value) : nullptr;
				if (Was && *Was != Now)
				{
					*Was = Now;
					Changed.Add(Key);
				}
			}
		}
		Queue->RemoveAt(0, Taken, EAllowShrinking::No);
	}
	for (const FCellKey& Key : Changed)
	{
		if (FCell* Cell = Cells.Find(Key))
		{
			const FBox Where = Remark(*Cell);
			if (Where.IsValid)
			{
				OnMarksChanged.Broadcast(Where);
			}
		}
	}
}

void UDreamCityNavigationSubsystem::RemarkLoose()
{
	using namespace DreamCityNavigationRuntimePrivate;
	TArray<FDreamCityRuntimeNavMark> Marks[NumAreas];
	bool bAny = false;
	for (const TPair<TObjectKey<UObject>, TArray<FDreamCityRuntimeNavMark>>& Source : ShutMarks)
	{
		for (const FDreamCityRuntimeNavMark& Mark : Source.Value)
		{
			const FVector Middle = MiddleOf(Mark);
			bool bDrawn = false;
			for (const TPair<FCellKey, FCell>& Each : Cells)
			{
				if (InPlan(Each.Value.Bounds, Middle))
				{
					bDrawn = true;
					break;
				}
			}
			if (!bDrawn)
			{
				Marks[SlotOf(Mark.Area.Get())].Add(Mark);
				bAny = true;
			}
		}
	}
	UWorld* World = GetWorld();
	if (!Loose.Actor.IsValid())
	{
		if (!bAny || !World)
		{
			return;
		}
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags = RF_Transient;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
		if (!Actor)
		{
			return;
		}
		Loose.Actor = Actor;
		for (TWeakObjectPtr<UDreamCityRuntimeNavComponent>& Component : Loose.Components)
		{
			Component = NewObject<UDreamCityRuntimeNavComponent>(Actor, NAME_None, RF_Transient);
			Component->SetNavigationRelevancy(false);
		}
	}
	// Marked before they are first registered: each told the navigation once, as it is.
	const FBox Changed = Apply(Loose, Marks, nullptr);
	for (const TWeakObjectPtr<UDreamCityRuntimeNavComponent>& Component : Loose.Components)
	{
		if (Component.IsValid() && !Component->IsRegistered())
		{
			Component->RegisterComponent();
		}
	}
	if (Changed.IsValid)
	{
		OnMarksChanged.Broadcast(Changed);
	}
}
