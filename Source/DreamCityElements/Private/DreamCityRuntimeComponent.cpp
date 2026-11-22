// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRuntimeComponent.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawing.h"
#include "DreamCityDrawnCells.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "WorldPartition/WorldPartition.h"

struct UDreamCityRuntimeComponent::FStreets
{
	struct FCell
	{
		UE::Geometry::FDynamicMesh3 Mesh;

		/** Per section of the mesh: its surface's kind and the material it asks for. */
		TArray<TPair<uint8, FString>> Sections;

		/** As the asset has them. */
		int32 Triangles = 0;

		/** What the street profiles placed in it, grouped as the asset groups them. */
		TArray<FDreamCityInstanceGroup> Pieces;
	};

	UE::Tasks::TTask<TMap<FIntPoint, FCell>> Task;
};

namespace DreamCityRuntimePrivate
{
	/** Baked positions and streaming sources are world coordinates, independently of the owning actor's transform. */
	void AttachInWorldSpace(USceneComponent& Component, USceneComponent& Parent)
	{
		Component.SetupAttachment(&Parent);
		Component.SetAbsolute(true, true, true);
		Component.SetWorldTransform(FTransform::Identity);
	}

	/** A cell's square on the ground. */
	FBox2D CellBox(const FIntPoint& Cell, const double CellSize)
	{
		return FBox2D(FVector2D(Cell.X * CellSize, Cell.Y * CellSize), FVector2D((Cell.X + 1) * CellSize, (Cell.Y + 1) * CellSize));
	}

	double Distance(const FIntPoint& Cell, const double CellSize, const FVector& Point)
	{
		return FMath::Sqrt(CellBox(Cell, CellSize).ComputeSquaredDistanceToPoint(FVector2D(Point)));
	}

	/** Packages that are there: a missing one is not asked for, so loading says nothing about it. */
	void AddIfThere(TArray<FSoftObjectPath>& Paths, const FString& Path)
	{
		const FString Object = DreamCity::MeshObjectPath(Path);
		if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Object)))
		{
			Paths.AddUnique(FSoftObjectPath(Object));
		}
	}
}

UDreamCityRuntimeComponent::UDreamCityRuntimeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = false;
}

FIntPoint UDreamCityRuntimeComponent::CellOfLot(const FDreamCityLot& Lot, const double InCellSize)
{
	FVector2D Centre = FVector2D::ZeroVector;
	for (const FVector2D& Corner : Lot.Polygon)
	{
		Centre += Corner;
	}
	Centre /= FMath::Max(1, Lot.Polygon.Num());
	return UDreamCityData::CellOf(FVector(Centre, 0.0), InCellSize);
}

void UDreamCityRuntimeComponent::SetSources(TArray<FVector> Points)
{
	GivenSources = MoveTemp(Points);
}

void UDreamCityRuntimeComponent::ClearSources()
{
	GivenSources.Reset();
}

TArray<FVector> UDreamCityRuntimeComponent::Sources() const
{
	if (GivenSources)
	{
		return *GivenSources;
	}
	TArray<FVector> Points;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return Points;
	}
	if (const UWorldPartition* Partition = World->GetWorldPartition())
	{
		for (const FWorldPartitionStreamingSource& Source : Partition->GetStreamingSources())
		{
			Points.Add(Source.Location);
		}
	}
	if (Points.IsEmpty())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* Controller = It->Get())
			{
				FVector Location;
				FRotator Rotation;
				Controller->GetPlayerViewPoint(Location, Rotation);
				Points.Add(Location);
			}
		}
	}
	return Points;
}

bool UDreamCityRuntimeComponent::Prepare()
{
	using namespace DreamCityRuntimePrivate;
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	UDreamCityData* Data = City ? City.Get() : Owner ? Owner->City.Get() : nullptr;
	if (Data == PreparedSource && (!Data || (Data->Revision == PreparedRevision && CellSize == PreparedCellSize)))
	{
		return Prepared != nullptr;
	}
	Release();
	if (!Data)
	{
		return false;
	}
	// A source write in the editor can rebake this same asset while PIE workers read the previous city. Copy only
	// what growing and street splitting use, on the game thread; no task or cached index may refer to the source.
	PreparedSource = Data;
	PreparedRevision = Data->Revision;
	PreparedCellSize = CellSize;
	Prepared = NewObject<UDreamCityData>(this, NAME_None, RF_Transient);
	Prepared->Lots = Data->Lots;
	PreparedExpansion = Data->GetExpansionToGrow();
	Prepared->Surfaces = Data->Surfaces;
	Prepared->StreetPieces = Data->StreetPieces;
	PreparedItems = DreamCity::Interaction::ItemsByPiece(Data->Interaction);
	PreparedMoving = DreamCity::Drawn::MovingPieces(Data->Interaction);
	Prepared->MadePieces = Data->MadePieces;
	Prepared->FarCells = Data->FarCells;
	Prepared->FarCellSize = Data->FarCellSize;
	for (const FDreamCityDetachedLot& Lot : Data->Detached)
	{
		Prepared->Detached.AddDefaulted_GetRef().Lot = Lot.Lot;
	}
	// SplitIntoCells also accepts baked building instances, but the runtime only consumes its surfaces and street
	// pieces. Buildings grow from Lots and Expansion, so copying their baked instances would only duplicate memory.
	Data = Prepared;
	const FDreamCityExpansion& Expansion = *PreparedExpansion;

	// The lots that grow something, by cell.
	for (int32 Index = 0; Index < Data->Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Data->Lots[Index];
		if (!Lot.Polygon.IsEmpty() && Expansion.FindGrammar(Lot.Grammar) && !Data->IsDetached(Lot.Id))
		{
			LotsByCell.FindOrAdd(CellOfLot(Lot, CellSize)).Add(Index);
		}
	}

	// The streets and ground, and what the street profiles placed along them, split into cells as the bake splits them
	// and made ready to draw, away from the game thread.
	if (bStreets)
	{
		Streets = MakeShared<FStreets>();
		const double Size = CellSize;
		Streets->Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Data, Size]()
		{
			TMap<FIntPoint, FStreets::FCell> Out;
			for (FDreamCityCell& Cell : Data->SplitIntoCells(Size))
			{
				const TArray<FDreamCitySurfaceMesh> Kept = Cell.Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind != EDreamCitySurfaceKind::Building; });
				if (Kept.IsEmpty() && Cell.StreetPieces.IsEmpty())
				{
					continue;
				}
				FStreets::FCell& Each = Out.Add(Cell.Cell);
				if (!Kept.IsEmpty())
				{
					Each.Mesh = DreamCityDrawing::MeshOf(Kept);
				}
				for (const FDreamCitySurfaceMesh& Surface : Kept)
				{
					Each.Sections.Emplace(static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface));
					Each.Triangles += Surface.Indices.Num() / 3;
				}
				Each.Pieces = MoveTemp(Cell.StreetPieces);
			}
			return Out;
		});
	}

	// Every mesh and material the city may draw, on its way in.
	TArray<FSoftObjectPath> Paths;
	AddIfThere(Paths, FString());
	const auto AddMesh = [&Paths, &Expansion](const FString& Mesh)
	{
		if (!Mesh.IsEmpty() && Expansion.MeshExists(Mesh))
		{
			Paths.AddUnique(FSoftObjectPath(DreamCity::MeshObjectPath(Mesh)));
		}
	};
	for (const FDreamCityKit& Kit : Expansion.Kits)
	{
		for (const FDreamCityKitSlot& Slot : Kit.Slots)
		{
			AddMesh(Slot.Mesh);
			for (const FString& Material : Slot.Materials)
			{
				if (Material.StartsWith(TEXT("/")))
				{
					AddIfThere(Paths, Material);
				}
			}
		}
		for (const FDreamCityKitPalette& Palette : Kit.Palettes)
		{
			for (const FString& Material : Palette.Materials)
			{
				AddIfThere(Paths, Material);
			}
		}
	}
	for (const FDreamCityInstanceOverride& Piece : Expansion.Pieces)
	{
		AddMesh(Piece.Mesh);
	}
	for (const FDreamCityGrammarIR& Grammar : Expansion.Grammars)
	{
		for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
		{
			if (Rule.Tail == EDreamCityRuleTail::Terminal)
			{
				AddMesh(Rule.Terminal.Asset);
				// A path; a palette's name is the kit's, and its materials are on their way above.
				if (Rule.Terminal.Material.ToString().StartsWith(TEXT("/")))
				{
					AddIfThere(Paths, Rule.Terminal.Material.ToString());
				}
			}
		}
	}
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		if (Surface.Kind != EDreamCitySurfaceKind::Building)
		{
			AddIfThere(Paths, DreamCity::SurfaceMaterialPath(Surface));
		}
	}
	if (bStreets)
	{
		for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
		{
			AddMesh(Group.Mesh);
			for (const FString& Material : Group.Materials)
			{
				if (!Material.IsEmpty())
				{
					AddIfThere(Paths, Material);
				}
			}
		}
	}
	if (UAssetManager::IsInitialized())
	{
		Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
	}
	return true;
}

void UDreamCityRuntimeComponent::Release()
{
	DropProxies();
	TArray<FIntPoint> Grown;
	Cells.GetKeys(Grown);
	for (const FIntPoint& Cell : Grown)
	{
		DropCell(Cell);
	}
	// Released, nothing is left to take out a little at a time.
	RemoveDoomed(MAX_int32);
	Pending.Reset();
	PendingCount = 0;
	for (const FQueued& Each : Queue)
	{
		if (Each.Task.IsValid())
		{
			Abandoned.Add(Each.Task);
		}
	}
	Queue.Reset();
	Queued.Reset();
	for (const UE::Tasks::TTask<FDreamCityBuilding>& Task : Abandoned)
	{
		Task.Wait();
	}
	Abandoned.Reset();
	if (Streets)
	{
		Streets->Task.Wait();
		Streets.Reset();
	}
	if (Loading)
	{
		Loading->CancelHandle();
		Loading.Reset();
	}
	LotsByCell.Reset();
	Meshes.Reset();
	Materials.Reset();
	Prepared = nullptr;
	PreparedExpansion.Reset();
	PreparedSource = nullptr;
	PreparedRevision = INDEX_NONE;
	PreparedCellSize = 0.0;
}

void UDreamCityRuntimeComponent::DropCell(const FIntPoint& Key)
{
	FDreamCityRuntimeCell Cell;
	if (!Cells.RemoveAndCopyValue(Key, Cell))
	{
		return;
	}
	if (Cell.bTold)
	{
		DreamCity::Drawn::TellGone(*this, Key);
	}
	// Its lots' bodies, a few for many pieces: gone at once.
	for (const TObjectPtr<UDreamCityLotCollisionComponent>& Lot : Cell.LotCollision)
	{
		if (Lot)
		{
			Lot->DestroyComponent();
		}
	}
	// Its instanced meshes hidden at once and their pieces taken out a budget an update (RemoveDoomed): destroying
	// thousands of physics bodies at once is a frame's stall. What was still to be added to them is not. Each leaves the
	// navigation first, whole: a piece taken out of a mesh that bears on it updates the navigation round the piece, and a
	// thousand such cost a hundred times what taking the pieces out does.
	for (const TArray<FDreamCityCellPieces>* Groups : { &Cell.Pieces, &Cell.StreetPieces })
	{
		for (const FDreamCityCellPieces& Pieces : *Groups)
		{
			if (Pieces.Component)
			{
				// Hidden for good: no night shows it again.
				if (UDreamCityShownSubsystem* Switch = GetWorld() ? GetWorld()->GetSubsystem<UDreamCityShownSubsystem>() : nullptr)
				{
					Switch->Remove(Pieces.Component);
				}
				Pieces.Component->SetVisibility(false);
				Pieces.Component->SetCanEverAffectNavigation(false);
				Doomed.Add(Pieces.Component);
				Pending.RemoveAll([this, Component = Pieces.Component.Get()](const FPendingPieces& Each)
				{
					if (Each.Component.Get() != Component)
					{
						return false;
					}
					PendingCount -= Each.Transforms.Num() - Each.Next;
					return true;
				});
			}
		}
	}
	for (UDynamicMeshComponent* Surface : Cell.Surfaces)
	{
		if (Surface)
		{
			Surface->DestroyComponent();
		}
	}
	// What of it is still queued goes; what is growing finishes on its own and is not placed.
	for (int32 Index = Queue.Num() - 1; Index >= 0; --Index)
	{
		if (Queue[Index].Cell == Key)
		{
			if (Queue[Index].Task.IsValid())
			{
				Abandoned.Add(Queue[Index].Task);
			}
			Queued.Remove(Prepared->Lots[Queue[Index].Lot].Id);
			Queue.RemoveAt(Index);
		}
	}
}

UStaticMesh* UDreamCityRuntimeComponent::MeshFor(const FString& Mesh)
{
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Mesh))
	{
		return *Found;
	}
	UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Meshes.Add(Mesh, Loaded);
	return Loaded;
}

UMaterialInterface* UDreamCityRuntimeComponent::MaterialFor(const uint8 Kind, const FString& Material)
{
	const FString Key = FString::Printf(TEXT("%d:%s"), Kind, *Material);
	if (const TObjectPtr<UMaterialInterface>* Found = Materials.Find(Key))
	{
		return *Found;
	}
	UMaterialInterface* Chosen = DreamCityDrawing::MaterialFor(this, Kind, Material);
	Materials.Add(Key, Chosen);
	return Chosen;
}

namespace DreamCityRuntimePrivate
{
	/** A mesh of surfaces under Parent, into Into: what is solid walked on and built against, its collision the mesh itself,
	 *  cooked off the game thread; its decals -- the streets' paint -- apart, drawn as decals are. */
	void AddSurfaces(TArray<TObjectPtr<UDynamicMeshComponent>>& Into, USceneComponent& Parent, UE::Geometry::FDynamicMesh3&& Mesh, const TArray<UMaterialInterface*>& Materials)
	{
		DreamCityDrawing::FDrawnSurfaces Drawn = DreamCityDrawing::SplitDecals(MoveTemp(Mesh), Materials);
		const auto Add = [&Into, &Parent](UE::Geometry::FDynamicMesh3&& Half, const TArray<UMaterialInterface*>& Slots, const bool bDecals)
		{
			if (Half.TriangleCount() == 0)
			{
				return;
			}
			UDynamicMeshComponent* Component = NewObject<UDynamicMeshComponent>(Parent.GetOwner(), NAME_None, RF_Transient);
			if (bDecals)
			{
				DreamCityDrawing::DrawAsDecals(*Component);
			}
			else
			{
				DreamCityDrawing::Collide(*Component);
			}
			AttachInWorldSpace(*Component, Parent);
			DreamCityDrawing::SetMesh(*Component, MoveTemp(Half));
			Component->ConfigureMaterialSet(Slots);
			Component->SetTwoSided(true);
			Component->RegisterComponent();
			Into.Add(Component);
		};
		Add(MoveTemp(Drawn.Solid), Drawn.SolidMaterials, false);
		Add(MoveTemp(Drawn.Decals), Drawn.DecalMaterials, true);
	}
}

void UDreamCityRuntimeComponent::DropProxies()
{
	for (const TPair<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& Proxy : Proxies)
	{
		if (Proxy.Value)
		{
			Proxy.Value->DestroyComponent();
		}
	}
	Proxies.Reset();
}

UDynamicMeshComponent* UDreamCityRuntimeComponent::NewProxy(const FIntPoint& Cell)
{
	// The cell's buildings simplified, where the editor made them at this cell size; else each lot's footprint raised to
	// its height: a top, and a wall down each edge facing out.
	FDreamCitySurfaceMesh Masses;
	Masses.Kind = EDreamCitySurfaceKind::Building;
	const FDreamCitySurfaceMesh* Far = Prepared->FindFarCell(Cell, CellSize);
	for (const int32 Index : Far ? TArray<int32>() : LotsByCell.FindRef(Cell))
	{
		const FDreamCityLot& Lot = Prepared->Lots[Index];
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		if (Height <= 0 || Lot.Polygon.Num() < 3)
		{
			continue;
		}
		const double Bottom = Lot.BaseZ;
		const double Top = Lot.BaseZ + Height;
		TArray<FVector> Roof;
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Roof.Add(FVector(Corner, Top));
		}
		Masses.AddPolygon(Roof, FVector::UpVector);
		for (int32 Edge = 0; Edge < Lot.Polygon.Num(); ++Edge)
		{
			const FVector2D& A = Lot.Polygon[Edge];
			const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
			const FVector2D Along = B - A;
			if (Along.IsNearlyZero())
			{
				continue;
			}
			// The footprint runs counter-clockwise, so out of it is to the right of each edge.
			const FVector Out = FVector(FVector2D(Along.Y, -Along.X).GetSafeNormal(), 0.0);
			Masses.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, Out);
		}
	}
	const FDreamCitySurfaceMesh& Drawn = Far ? *Far : Masses;
	if (Drawn.Indices.IsEmpty())
	{
		return nullptr;
	}
	UDynamicMeshComponent* Component = NewObject<UDynamicMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	DreamCityRuntimePrivate::AttachInWorldSpace(*Component, *this);
	Component->SetMesh(DreamCityDrawing::MeshOf({ Drawn }));
	Component->ConfigureMaterialSet({ MaterialFor(DreamCityDrawing::BoxKind, FString()) });
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);
	Component->RegisterComponent();
	return Component;
}

EDreamCityCollision UDreamCityRuntimeComponent::ModeOf(const FDreamCityInstanceGroup& Group, const bool bMoves)
{
	return DreamCity::Collision::FinalModeOf(Group, bMoves, MeshFor(Group.Mesh), CollisionShapes);
}

UInstancedStaticMeshComponent* UDreamCityRuntimeComponent::NewPieces(const FDreamCityInstanceGroup& Group, const bool bMoves, const EDreamCityCollision Mode)
{
	UStaticMesh* Mesh = MeshFor(Group.Mesh);
	if (!Mesh)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	DreamCityRuntimePrivate::AttachInWorldSpace(*Component, *this);
	Component->SetStaticMesh(Mesh);
	if (Group.Mesh.IsEmpty())
	{
		Component->SetMaterial(0, MaterialFor(DreamCityDrawing::BoxKind, FString()));
	}
	DreamCity::ApplyMaterials(*Component, Group.Materials);
	DreamCity::ApplyDecal(*Component, Group.bDecal);
	DreamCity::ApplyCullDistance(*Component, Group.CullDistance);
	if (bMoves)
	{
		DreamCity::Drawn::ApplyMoving(*Component);
	}
	DreamCity::Collision::ApplyMode(*Component, Mode);
	Component->RegisterComponent();
	DreamCity::ApplyShown(*Component, Group.Shown);
	return Component;
}

bool UDreamCityRuntimeComponent::UpdateProxies(const TArray<FVector>& Points)
{
	using namespace DreamCityRuntimePrivate;
	if (FarRange <= 0)
	{
		DropProxies();
		return false;
	}
	const auto IsGrown = [this](const FIntPoint& Cell)
	{
		const FDreamCityRuntimeCell* Grown = Cells.Find(Cell);
		return Grown && Grown->IsGrown();
	};

	// A proxy goes once its cell is grown, or is out of range and half a cell.
	TArray<FIntPoint> Gone;
	for (const TPair<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& Proxy : Proxies)
	{
		const bool bNear = Points.ContainsByPredicate([this, &Proxy](const FVector& Point) { return Distance(Proxy.Key, CellSize, Point) <= FarRange + CellSize * 0.5; });
		if (!bNear || IsGrown(Proxy.Key))
		{
			Gone.Add(Proxy.Key);
		}
	}
	for (const FIntPoint& Cell : Gone)
	{
		if (UDynamicMeshComponent* Proxy = Proxies.FindAndRemoveChecked(Cell))
		{
			Proxy->DestroyComponent();
		}
	}

	// The nearest cell with lots in range that is neither grown nor drawn yet, ties to the lower cell.
	bool bFound = false;
	FIntPoint Best = FIntPoint::ZeroValue;
	double BestAway = TNumericLimits<double>::Max();
	for (const FVector& Point : Points)
	{
		const FIntPoint Min = UDreamCityData::CellOf(Point - FVector(FarRange), CellSize);
		const FIntPoint Max = UDreamCityData::CellOf(Point + FVector(FarRange), CellSize);
		for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
		{
			for (int32 X = Min.X; X <= Max.X; ++X)
			{
				const FIntPoint Cell(X, Y);
				if (!LotsByCell.Contains(Cell) || Proxies.Contains(Cell) || IsGrown(Cell))
				{
					continue;
				}
				const double Away = Distance(Cell, CellSize, Point);
				const bool bBetter = Away < BestAway || (Away == BestAway && (Cell.Y != Best.Y ? Cell.Y < Best.Y : Cell.X < Best.X));
				if (Away <= FarRange && (!bFound || bBetter))
				{
					bFound = true;
					Best = Cell;
					BestAway = Away;
				}
			}
		}
	}
	if (!bFound)
	{
		return false;
	}
	Proxies.Add(Best, NewProxy(Best));
	return true;
}

int32 UDreamCityRuntimeComponent::AddPending(const int32 Budget)
{
	int32 Added = 0;
	while (!Pending.IsEmpty() && Added < Budget)
	{
		FPendingPieces& Front = Pending[0];
		const int32 Left = Front.Transforms.Num() - Front.Next;
		UInstancedStaticMeshComponent* Component = Front.Component.Get();
		// A cell dropped since: its pieces go with it.
		if (!Component || Left <= 0)
		{
			PendingCount -= FMath::Max(Left, 0);
			Pending.RemoveAt(0, EAllowShrinking::No);
			continue;
		}
		const int32 Count = FMath::Min(Left, Budget - Added);
		const int32 First = Component->GetInstanceCount();
		Component->AddInstances(TArray<FTransform>(Front.Transforms.GetData() + Front.Next, Count), /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		const bool bTints = Front.Tints.Num() >= Front.Next + Count;
		const bool bGrimes = Front.Grimes.Num() >= Front.Next + Count;
		const bool bLights = Front.Lights.Num() >= Front.Next + Count;
		if (bTints || bGrimes || bLights)
		{
			DreamCity::ApplyCustomData(*Component, First, bTints ? MakeArrayView(Front.Tints.GetData() + Front.Next, Count) : TConstArrayView<FVector3f>(),
				bGrimes ? MakeArrayView(Front.Grimes.GetData() + Front.Next, Count) : TConstArrayView<FVector2f>(),
				bLights ? MakeArrayView(Front.Lights.GetData() + Front.Next, Count) : TConstArrayView<FVector3f>());
		}
		Front.Next += Count;
		Added += Count;
		PendingCount -= Count;
		if (Front.Next >= Front.Transforms.Num())
		{
			Pending.RemoveAt(0, EAllowShrinking::No);
		}
	}
	return Added;
}

void UDreamCityRuntimeComponent::TellDrawn()
{
	const UDreamCityData* Source = PreparedSource.Get();
	if (!Source || !GetWorld())
	{
		return;
	}
	// Told in a world being played alone; a cell's lots' bodies made in any.
	const bool bPlayed = GetWorld()->IsGameWorld();
	TSet<const UInstancedStaticMeshComponent*> Waiting;
	for (const FPendingPieces& Each : Pending)
	{
		Waiting.Add(Each.Component.Get());
	}
	for (TPair<FIntPoint, FDreamCityRuntimeCell>& Each : Cells)
	{
		FDreamCityRuntimeCell& Cell = Each.Value;
		if (Cell.bTold || (!bPlayed && Cell.bMerged) || !Cell.IsGrown() || (Streets && !Cell.bStreets))
		{
			continue;
		}
		FDreamCityDrawnCell Drawn;
		Drawn.City = Source;
		Drawn.Owner = this;
		Drawn.Cell = Each.Key;
		DreamCity::Drawn::GroupsOf(Cell.Pieces, Cell.StreetPieces, Drawn.Groups);
		if (Drawn.Groups.ContainsByPredicate([&Waiting](const FDreamCityDrawnGroup& Group) { return Waiting.Contains(Group.Component); }))
		{
			continue;
		}
		// Its lots' merged pieces' bodies first, as a baked cell has them as it is told drawn: what is told of a piece hidden
		// finds its collision there.
		TArray<FDreamCityMergeGroup> Merging;
		for (const TArray<FDreamCityCellPieces>* Groups : { &Cell.Pieces, &Cell.StreetPieces })
		{
			for (const FDreamCityCellPieces& Pieces : *Groups)
			{
				const UStaticMesh* Mesh = DreamCity::Collision::IsMerged(Pieces.Collision) ? MeshFor(Pieces.Mesh) : nullptr;
				if (Mesh)
				{
					Merging.Add({ &CollisionShapes.Of(*Mesh, Pieces.Materials), Pieces.Baked, Pieces.Instances, Pieces.Lots, Pieces.Collision == EDreamCityCollision::Apart });
				}
			}
		}
		AActor* Owner = GetOwner();
		if (!Cell.bMerged && Owner && !Merging.IsEmpty())
		{
			const TArray<FDreamCityLotBody> Bodies = DreamCity::Collision::MergeLots(Merging, FTransform::Identity);
			DreamCity::Collision::SetLotCollision(*Owner, this, Cell.LotCollision, Bodies, Source->GetOutermost()->GetFName(), /*bWorldSpace=*/true);
		}
		Cell.bMerged = true;
		if (!bPlayed)
		{
			continue;
		}
		Cell.bTold = true;
		DreamCity::Drawn::TellDrawn(Drawn);
	}
}

int32 UDreamCityRuntimeComponent::RemoveDoomed(const int32 Budget)
{
	int32 Removed = 0;
	while (!Doomed.IsEmpty() && Removed < Budget)
	{
		UInstancedStaticMeshComponent* Component = Doomed[0].Get();
		if (!Component)
		{
			Doomed.RemoveAt(0, EAllowShrinking::No);
			continue;
		}
		const int32 Count = Component->GetInstanceCount();
		const int32 Take = FMath::Min(Count, Budget - Removed);
		if (Take > 0)
		{
			// The last ones, highest first: nothing after them moves down.
			TArray<int32> Last;
			Last.Reserve(Take);
			for (int32 Index = Count - 1; Index >= Count - Take; --Index)
			{
				Last.Add(Index);
			}
			Component->RemoveInstances(Last, /*bInstanceArrayAlreadySortedInReverseOrder=*/true);
			Removed += Take;
		}
		if (Component->GetInstanceCount() == 0)
		{
			Component->DestroyComponent();
			Doomed.RemoveAt(0, EAllowShrinking::No);
		}
	}
	return Removed;
}

bool UDreamCityRuntimeComponent::DrawStreets(FDreamCityRuntimeCell& Cell)
{
	using namespace DreamCityRuntimePrivate;
	Cell.bStreets = true;
	const FStreets::FCell* Found = Streets->Task.GetResult().Find(Cell.Cell);
	if (!Found)
	{
		return false;
	}
	if (!Found->Sections.IsEmpty())
	{
		TArray<UMaterialInterface*> Sections;
		for (const TPair<uint8, FString>& Section : Found->Sections)
		{
			Sections.Add(MaterialFor(Section.Key, Section.Value));
		}
		AddSurfaces(Cell.Surfaces, *this, UE::Geometry::FDynamicMesh3(Found->Mesh), Sections);
		Cell.Triangles += Found->Triangles;
	}

	// What the street profiles placed, an instanced mesh per mesh and materials, every piece kept as the asset has it; those
	// that move apart from the rest.
	const auto DrawGroup = [this, &Cell](const FDreamCityInstanceGroup& Group, const bool bMoves)
	{
		FDreamCityCellPieces& Pieces = Cell.StreetPieces.AddDefaulted_GetRef();
		Pieces.Mesh = Group.Mesh;
		Pieces.Materials = Group.Materials;
		Pieces.bDecal = Group.bDecal;
		Pieces.Shown = Group.Shown;
		Pieces.bMoves = bMoves;
		Pieces.Collision = ModeOf(Group, bMoves);
		Pieces.CullDistance = Group.CullDistance;
		Pieces.Component = NewPieces(Group, bMoves, Pieces.Collision);
		if (Pieces.Component)
		{
			Pieces.Component->AddInstances(Group.Transforms, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
			DreamCity::ApplyCustomData(*Pieces.Component, 0, Group.Tints, Group.Grimes, Group.Lights);
		}
		Pieces.Instances = Group.Instances;
		Pieces.Lots = Group.Lots;
		Pieces.Tints = Group.Tints;
		Pieces.Grimes = Group.Grimes;
		Pieces.Lights = Group.Lights;
		Pieces.Baked = Group.Transforms;
	};
	for (const FDreamCityInstanceGroup& Group : Found->Pieces)
	{
		FDreamCityInstanceGroup Still;
		FDreamCityInstanceGroup Moving;
		if (DreamCity::Drawn::SplitMoving(Group, PreparedMoving, Still, Moving))
		{
			for (const TPair<const FDreamCityInstanceGroup*, bool> Each : { TPair<const FDreamCityInstanceGroup*, bool>(&Still, false), TPair<const FDreamCityInstanceGroup*, bool>(&Moving, true) })
			{
				if (!Each.Key->Transforms.IsEmpty())
				{
					DrawGroup(*Each.Key, Each.Value);
				}
			}
			continue;
		}
		DrawGroup(Group, false);
	}
	// A cell of no lots is grown once its streets are: it keeps where it draws each of its pieces that is used.
	if (Cell.IsGrown())
	{
		Cell.Items = DreamCity::Interaction::CellItems(PreparedItems, Cell.Pieces, Cell.StreetPieces);
	}
	return true;
}

void UDreamCityRuntimeComponent::Place(TArray<TPair<FIntPoint, FDreamCityBuilding>>& Finished, FDreamCityRuntimePhases& Phases)
{
	double Mark = FPlatformTime::Seconds();
	const auto Lap = [&Mark](double& Phase)
	{
		const double Now = FPlatformTime::Seconds();
		Phase += Now - Mark;
		Mark = Now;
	};
	using namespace DreamCityRuntimePrivate;

	// Each cell's lots of this update gathered as the bake gathers them, then drawn at once: an instanced mesh per mesh,
	// a mesh of their polygons.
	struct FBatch
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Groups;
		FDreamCityBuildingTarget Target;
	};
	TArray<TPair<FIntPoint, TUniquePtr<FBatch>>> Batches;
	for (TPair<FIntPoint, FDreamCityBuilding>& Each : Finished)
	{
		FDreamCityRuntimeCell* Cell = Cells.Find(Each.Key);
		if (!Cell)
		{
			continue;
		}
		TPair<FIntPoint, TUniquePtr<FBatch>>* Batch = Batches.FindByPredicate([&Each](const TPair<FIntPoint, TUniquePtr<FBatch>>& Made) { return Made.Key == Each.Key; });
		if (!Batch)
		{
			Batch = &Batches.Emplace_GetRef(Each.Key, MakeUnique<FBatch>());
			Batch->Value->Target = FDreamCityBuildingTarget(Batch->Value->Surfaces, Batch->Value->Groups);
			// A piece the bake bent or cut is drawn as the triangles it made of it, as the baked cells draw it.
			Batch->Value->Target.MadeOf = [Made = Prepared.Get()](const FDreamCityId& Instance) { return Made->FindMadePiece(Instance); };
		}
		Batch->Value->Target.Add(Each.Value);
		++Cell->Placed;
	}
	Lap(Phases.Gather);

	for (const TPair<FIntPoint, TUniquePtr<FBatch>>& Batch : Batches)
	{
		FDreamCityRuntimeCell& Cell = Cells.FindChecked(Batch.Key);
		// Those that move apart from the rest.
		TArray<TPair<FDreamCityInstanceGroup, bool>> Split;
		for (FDreamCityInstanceGroup& Group : Batch.Value->Groups)
		{
			FDreamCityInstanceGroup Still;
			FDreamCityInstanceGroup Moving;
			if (!DreamCity::Drawn::SplitMoving(Group, PreparedMoving, Still, Moving))
			{
				Split.Emplace(MoveTemp(Group), false);
				continue;
			}
			if (!Still.Transforms.IsEmpty())
			{
				Split.Emplace(MoveTemp(Still), false);
			}
			Split.Emplace(MoveTemp(Moving), true);
		}
		for (TPair<FDreamCityInstanceGroup, bool>& Made : Split)
		{
			const FDreamCityInstanceGroup& Group = Made.Key;
			const bool bMoves = Made.Value;
			const EDreamCityCollision Mode = ModeOf(Group, bMoves);
			FDreamCityCellPieces* Pieces = Cell.Pieces.FindByPredicate([&Group, bMoves, Mode](const FDreamCityCellPieces& Each)
			{
				return Each.Mesh == Group.Mesh && Each.Materials == Group.Materials && Each.bDecal == Group.bDecal && Each.Shown == Group.Shown && Each.bMoves == bMoves
					&& Each.CullDistance == Group.CullDistance
					&& Each.Collision == Mode;
			});
			if (!Pieces)
			{
				Pieces = &Cell.Pieces.AddDefaulted_GetRef();
				Pieces->Mesh = Group.Mesh;
				Pieces->Materials = Group.Materials;
				Pieces->bDecal = Group.bDecal;
				Pieces->Shown = Group.Shown;
				Pieces->bMoves = bMoves;
				Pieces->Collision = Mode;
				Pieces->CullDistance = Group.CullDistance;
				Pieces->Component = NewPieces(Group, bMoves, Mode);
				++Phases.NewComponents;
			}
			if (Pieces->Component)
			{
				// Added to the instanced mesh in turn, as many an update as PiecesPerFrame allows.
				FPendingPieces& Add = Pending.AddDefaulted_GetRef();
				Add.Component = Pieces->Component;
				Add.Transforms = Group.Transforms;
				Add.Tints = Group.Tints;
				Add.Grimes = Group.Grimes;
				Add.Lights = Group.Lights;
				PendingCount += Group.Transforms.Num();
			}
			// Tints run beside the pieces once one is tinted, the others white.
			if (!Group.Tints.IsEmpty() || !Pieces->Tints.IsEmpty())
			{
				while (Pieces->Tints.Num() < Pieces->Baked.Num())
				{
					Pieces->Tints.Add(FVector3f::OneVector);
				}
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					Pieces->Tints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
				}
			}
			// And grime once one has some, the others none.
			if (!Group.Grimes.IsEmpty() || !Pieces->Grimes.IsEmpty())
			{
				Pieces->Grimes.SetNumZeroed(Pieces->Baked.Num());
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					Pieces->Grimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
				}
			}
			// And windows' light once one is a window, the others none.
			if (!Group.Lights.IsEmpty() || !Pieces->Lights.IsEmpty())
			{
				Pieces->Lights.SetNumZeroed(Pieces->Baked.Num());
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					Pieces->Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
				}
			}
			Pieces->Instances.Append(Group.Instances);
			Pieces->Lots.Append(Group.Lots);
			Pieces->Baked.Append(Group.Transforms);
		}
		Lap(Phases.Pieces);
		if (!Batch.Value->Surfaces.IsEmpty())
		{
			TArray<UMaterialInterface*> Sections;
			for (const FDreamCitySurfaceMesh& Surface : Batch.Value->Surfaces)
			{
				Sections.Add(MaterialFor(static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface)));
				Cell.Triangles += Surface.Indices.Num() / 3;
			}
			AddSurfaces(Cell.Surfaces, *this, DreamCityDrawing::MeshOf(Batch.Value->Surfaces), Sections);
		}
		Lap(Phases.Surfaces);
		// Grown, it keeps where it draws each of its pieces that is used, as a baked cell does.
		if (Cell.IsGrown())
		{
			Cell.Items = DreamCity::Interaction::CellItems(PreparedItems, Cell.Pieces, Cell.StreetPieces);
		}
	}
}

void UDreamCityRuntimeComponent::Update()
{
	using namespace DreamCityRuntimePrivate;
	const double Started = FPlatformTime::Seconds();
	int32 PlacedNow = 0;
	bool bStreetsNow = false;
	bool bProxyNow = false;
	FDreamCityRuntimePhases Phases;
	double Mark = Started;
	// The time since the last mark, into a phase.
	const auto Lap = [&Mark](double& Phase)
	{
		const double Now = FPlatformTime::Seconds();
		Phase += Now - Mark;
		Mark = Now;
	};
	if (Prepare())
	{
		Mark = FPlatformTime::Seconds();
		// Cells out of range go, with what of them is queued.
		const TArray<FVector> Points = Sources();
		TArray<FIntPoint> Gone;
		for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Cells)
		{
			const bool bNear = Points.ContainsByPredicate([this, &Cell](const FVector& Point) { return Distance(Cell.Key, CellSize, Point) <= LoadingRange + CellSize * 0.5; });
			if (!bNear)
			{
				Gone.Add(Cell.Key);
			}
		}
		for (const FIntPoint& Cell : Gone)
		{
			DropCell(Cell);
		}
		Lap(Phases.Drop);

		// Cells coming into range, nearest first: their lots queued, each once.
		const TMap<FIntPoint, FStreets::FCell>* Split = Streets && Streets->Task.IsCompleted() ? &Streets->Task.GetResult() : nullptr;
		TMap<FIntPoint, double> Coming;
		for (const FVector& Point : Points)
		{
			const FIntPoint Min = UDreamCityData::CellOf(Point - FVector(LoadingRange), CellSize);
			const FIntPoint Max = UDreamCityData::CellOf(Point + FVector(LoadingRange), CellSize);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					const FIntPoint Cell(X, Y);
					const double Away = Distance(Cell, CellSize, Point);
					if (Away > LoadingRange || Cells.Contains(Cell) || !(LotsByCell.Contains(Cell) || (Split && Split->Contains(Cell))))
					{
						continue;
					}
					double& Closest = Coming.FindOrAdd(Cell, Away);
					Closest = FMath::Min(Closest, Away);
				}
			}
		}
		TArray<TPair<FIntPoint, double>> Nearest = Coming.Array();
		Nearest.Sort([](const TPair<FIntPoint, double>& A, const TPair<FIntPoint, double>& B)
		{
			return A.Value != B.Value ? A.Value < B.Value : (A.Key.Y != B.Key.Y ? A.Key.Y < B.Key.Y : A.Key.X < B.Key.X);
		});
		for (const TPair<FIntPoint, double>& Cell : Nearest)
		{
			FDreamCityRuntimeCell& Added = Cells.Add(Cell.Key);
			Added.Cell = Cell.Key;
			Added.Lots = LotsByCell.FindRef(Cell.Key);
			for (const int32 Lot : Added.Lots)
			{
				bool bAlready = false;
				Queued.Add(Prepared->Lots[Lot].Id, &bAlready);
				if (!bAlready)
				{
					Queue.Add({ Lot, Cell.Key, {} });
				}
			}
		}

		Lap(Phases.Queue);

		// One cell's streets per update, once they are split and the city's assets are in.
		const bool bAssetsIn = !Loading || Loading->HasLoadCompleted();
		if (Split && bAssetsIn)
		{
			for (TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Cells)
			{
				if (!Cell.Value.bStreets && DrawStreets(Cell.Value))
				{
					bStreetsNow = true;
					break;
				}
			}
		}

		Lap(Phases.Streets);

		// Cells too far to grow, or not grown yet, drawn as proxies.
		bProxyNow = UpdateProxies(Points);
		Lap(Phases.Proxies);

		// The lots at the front of the queue grow on worker threads, twice as many as are placed per update.
		const TSharedRef<const FDreamCityExpansion> Expansion = PreparedExpansion.ToSharedRef();
		const int32 Growing = FMath::Min(Queue.Num(), LotsPerFrame * 2);
		for (int32 Index = 0; Index < Growing; ++Index)
		{
			if (!Queue[Index].Task.IsValid())
			{
				const FDreamCityLot* Lot = &Prepared->Lots[Queue[Index].Lot];
				Queue[Index].Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Lot, Expansion]() { return DreamCity::GrowBuilding(*Lot, *Expansion); });
			}
		}

		Lap(Phases.Grow);

		// At most LotsPerFrame finished lots placed, in the order they were queued, once the city's assets are in: a lot
		// once the pieces still waiting to be added and its own fit in one update's, or alone when none wait.
		if (bAssetsIn)
		{
			TArray<TPair<FIntPoint, FDreamCityBuilding>> Finished;
			int32 Pieces = PendingCount;
			while (Finished.Num() < LotsPerFrame && !Queue.IsEmpty() && Queue[0].Task.IsValid() && Queue[0].Task.IsCompleted())
			{
				const int32 More = Queue[0].Task.GetResult().Pieces.Num();
				if (Pieces > 0 && PiecesPerFrame > 0 && Pieces + More > PiecesPerFrame)
				{
					break;
				}
				Pieces += More;
				Queued.Remove(Prepared->Lots[Queue[0].Lot].Id);
				Finished.Emplace(Queue[0].Cell, MoveTemp(Queue[0].Task.GetResult()));
				Queue.RemoveAt(0, EAllowShrinking::No);
			}
			Place(Finished, Phases);
			PlacedNow = Finished.Num();
		}
		Abandoned.RemoveAll([](const UE::Tasks::TTask<FDreamCityBuilding>& Task) { return Task.IsCompleted(); });
		Lap(Phases.Place);

		// The placed pieces into their instanced meshes, and dropped cells' out of theirs, PiecesPerFrame between them:
		// adding first, but while cells wait to be emptied, taking out keeps half.
		const int32 Budget = PiecesPerFrame > 0 ? PiecesPerFrame : MAX_int32;
		Phases.Added = AddPending(PiecesPerFrame > 0 && !Doomed.IsEmpty() ? Budget - Budget / 2 : Budget);
		Lap(Phases.Add);
		Phases.Removed = RemoveDoomed(PiecesPerFrame > 0 ? Budget - Phases.Added : MAX_int32);
		Lap(Phases.Remove);
		TellDrawn();
	}

	const double Seconds = FPlatformTime::Seconds() - Started;
	++Stats.Updates;
	Stats.LotsPlaced += PlacedNow;
	Stats.MostLots = FMath::Max(Stats.MostLots, PlacedNow);
	Stats.MostPieces = FMath::Max(Stats.MostPieces, Phases.Added + Phases.Removed);
	Stats.Busy += PlacedNow > 0 || bStreetsNow || bProxyNow || Phases.Added > 0 || Phases.Removed > 0 ? 1 : 0;
	Stats.Proxies += bProxyNow ? 1 : 0;
	Stats.TotalSeconds += Seconds;
	if (Seconds > Stats.PeakSeconds)
	{
		Stats.PeakSeconds = Seconds;
		Stats.PeakLots = PlacedNow;
		Stats.bPeakStreets = bStreetsNow;
		Stats.PeakPhases = Phases;
	}
}

bool UDreamCityRuntimeComponent::IsSettled() const
{
	if (!Queue.IsEmpty() || !Pending.IsEmpty() || !Doomed.IsEmpty())
	{
		return false;
	}
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Cells)
	{
		if (!Cell.Value.IsGrown() || (Streets && !Cell.Value.bStreets))
		{
			return false;
		}
	}
	return true;
}

void UDreamCityRuntimeComponent::WaitForAssets()
{
	if (Loading)
	{
		Loading->WaitUntilComplete();
	}
	if (Streets)
	{
		Streets->Task.Wait();
	}
}

void UDreamCityRuntimeComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Update();
}

void UDreamCityRuntimeComponent::OnUnregister()
{
	Release();
	Super::OnUnregister();
}
