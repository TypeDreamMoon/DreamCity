// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"

#include "Async/ParallelFor.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityBlockadeCollision.h"
#include "DreamCityData.h"
#include "DreamCityDrawing.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityFarComponent.h"
#include "DreamCityLeaves.h"
#include "DreamCityNight.h"
#include "DreamCityOverrides.h"
#include "DreamCityReevaluation.h"
#include "DreamCityRuntimeComponent.h"
#include "DreamCityTrafficDrawingComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Hash/xxhash.h"
#include "Materials/MaterialInterface.h"

ADreamCityActor::ADreamCityActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = false;
	Night = CreateDefaultSubobject<UDreamCityNightComponent>(TEXT("Night"));
	Night->SetupAttachment(RootComponent);
	Leaves = CreateDefaultSubobject<UDreamCityLeavesComponent>(TEXT("Leaves"));
	Leaves->SetupAttachment(RootComponent);
	Far = CreateDefaultSubobject<UDreamCityFarComponent>(TEXT("Far"));
	Blockades = CreateDefaultSubobject<UDreamCityBlockadeComponent>(TEXT("Blockades"));
	Blockades->SetupAttachment(RootComponent);
#if WITH_EDITORONLY_DATA
	// The city as a whole, not a place in it: always loaded in a partitioned world.
	bIsSpatiallyLoaded = false;
	TrafficDrawing = CreateEditorOnlyDefaultSubobject<UDreamCityTrafficDrawingComponent>(TEXT("TrafficDrawing"));
	if (TrafficDrawing)
	{
		TrafficDrawing->SetupAttachment(RootComponent);
	}
#endif
}

void ADreamCityActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && City && (City != Drawn || City->Revision != DrawnRevision))
	{
		Redraw();
	}
}

#if WITH_EDITOR
TFunction<void(ADreamCityActor&)> ADreamCityActor::CompileHandler;
TFunction<void(ADreamCityActor&)> ADreamCityActor::BakeHandler;

void ADreamCityActor::Compile()
{
	if (CompileHandler)
	{
		CompileHandler(*this);
	}
}

void ADreamCityActor::BakeIntoCells()
{
	if (BakeHandler)
	{
		BakeHandler(*this);
	}
}

TFunction<void(ADreamCityActor&)> ADreamCityActor::LandscapeHandler;

void ADreamCityActor::WriteToLandscape()
{
	if (LandscapeHandler)
	{
		LandscapeHandler(*this);
	}
}

TFunction<void(ADreamCityActor&)> ADreamCityActor::SeamsHandler;

void ADreamCityActor::FindSeams()
{
	if (SeamsHandler)
	{
		SeamsHandler(*this);
	}
}

TFunction<void(ADreamCityActor&)> ADreamCityActor::NavigationHandler;
TFunction<void(ADreamCityActor&)> ADreamCityActor::LetGoRoadsHandler;

void ADreamCityActor::BuildNavigation()
{
	if (NavigationHandler)
	{
		NavigationHandler(*this);
	}
}

void ADreamCityActor::LetKeptSmallRoadsGo()
{
	if (LetGoRoadsHandler)
	{
		LetGoRoadsHandler(*this);
	}
}

namespace DreamCityActorEditing
{
	/**
	 * An edit -- and an undo or a redo, which go through one -- takes all of an actor's components down before it and puts them
	 * up again after it. The preview's meshes are the city drawn, not parts of the actor, and putting half a million pieces back
	 * in the physics scene takes seconds: for as long as this lives they are not among the actor's components, and stay up.
	 */
	class FDrawingSetAside
	{
	public:
		explicit FDrawingSetAside(ADreamCityActor& InActor)
			: Actor(InActor)
			, Drawing(InActor.GetDrawingComponents())
		{
			for (UActorComponent* Component : Drawing)
			{
				Actor.RemoveOwnedComponent(Component);
			}
		}

		~FDrawingSetAside()
		{
			for (UActorComponent* Component : Drawing)
			{
				if (IsValid(Component))
				{
					Actor.AddOwnedComponent(Component);
				}
			}
		}

	private:
		ADreamCityActor& Actor;
		const TArray<UActorComponent*> Drawing;
	};
}

void ADreamCityActor::PreEditChange(FProperty* PropertyAboutToChange)
{
	const DreamCityActorEditing::FDrawingSetAside SetAside(*this);
	Super::PreEditChange(PropertyAboutToChange);
}

void ADreamCityActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	{
		const DreamCityActorEditing::FDrawingSetAside SetAside(*this);
		Super::PostEditChangeProperty(Event);
	}
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, City) || Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, bPreview)
		|| (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, PreviewCellSize) && Event.ChangeType != EPropertyChangeType::Interactive))
	{
		Redraw();
	}
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, bShowTraffic) && TrafficDrawing)
	{
		TrafficDrawing->Refresh();
	}
	// Other overrides are other hands: the city is made with them.
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, Overrides) && bRemakeWhenOverridesChange && Event.ChangeType != EPropertyChangeType::Interactive)
	{
		DreamCity::Reevaluation::MarkDirty(*this);
	}
}

void ADreamCityActor::PreEditUndo()
{
	Super::PreEditUndo();
	OverridesBeforeUndo = FObjectKey(Overrides);
}

void ADreamCityActor::PostEditUndo()
{
	Super::PostEditUndo();
	OverridesUndone();
}

void ADreamCityActor::PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation)
{
	// An actor undone with an annotation is not told the other way.
	Super::PostEditUndo(TransactionAnnotation);
	OverridesUndone();
}

void ADreamCityActor::OverridesUndone()
{
	// Other overrides put back are other hands, as when they are set. Undoing the first hand edit takes the overrides it made
	// off the city: their own undo cannot say so, for the city no longer points at them. They are compared by who they
	// are: the same undo throws away the overrides it had made.
	const UWorld* World = GetWorld();
	if (FObjectKey(Overrides) != OverridesBeforeUndo && bRemakeWhenOverridesChange && World && World->WorldType == EWorldType::Editor)
	{
		DreamCity::Reevaluation::MarkDirty(*this);
	}
	OverridesBeforeUndo = FObjectKey();
}
#endif

namespace DreamCityActorPrivate
{
	/** Changes to an instanced mesh it keeps its collision through. */
	constexpr int32 SmallChange = 64;

	/** How long the city must have stopped changing before its pieces get their collision, seconds, and about how many
	 *  get it a frame then. */
	constexpr double SettleAfter = 0.3;
	constexpr int32 SettlePerFrame = 4000;

	/** A fingerprint of how a piece is drawn: where it stands, its tint, its grime and its light. Component by component: a
	 *  transform's own memory holds lanes nothing reads. */
	uint64 PieceFingerprintOf(const FTransform& Transform, const FVector3f* Tint, const FVector2f* Grime, const FVector3f* Light)
	{
		const FVector Location = Transform.GetLocation();
		const FQuat Rotation = Transform.GetRotation();
		const FVector Scale = Transform.GetScale3D();
		const double Values[] = { Location.X, Location.Y, Location.Z, Rotation.X, Rotation.Y, Rotation.Z, Rotation.W, Scale.X, Scale.Y, Scale.Z,
			Tint ? Tint->X : -1.0, Tint ? Tint->Y : -1.0, Tint ? Tint->Z : -1.0, Grime ? Grime->X : -1.0, Grime ? Grime->Y : -1.0,
			Light ? Light->X : -1.0, Light ? Light->Y : -1.0, Light ? Light->Z : -1.0 };
		return FXxHash64::HashBuffer(Values, sizeof(Values)).Hash;
	}

	/** A group's key in its square: the lots' or the streets', its mesh, its materials. */
	FString GroupKey(const TCHAR* Whose, const FDreamCityInstanceGroup& Group)
	{
		FString Key = Whose;
		Key += TEXT('|');
		Key += Group.Mesh;
		for (const FString& Material : Group.Materials)
		{
			Key += TEXT('|');
			Key += Material;
		}
		if (Group.bDecal)
		{
			Key += TEXT("|decal");
		}
		if (Group.Shown != EDreamCityShown::Always)
		{
			Key += DreamCity::ShownKey(Group.Shown);
		}
		Key += DreamCity::Rounds::Key(Group.Rounds);
		if (Group.Collision != EDreamCityCollision::Unsaid)
		{
			Key += TEXT("|collision");
			Key.AppendInt(static_cast<int32>(Group.Collision));
		}
		if (Group.CullDistance > 0.0f)
		{
			Key += TEXT("|near");
			Key.AppendInt(FMath::RoundToInt32(Group.CullDistance));
		}
		return Key;
	}

	void DestroyPieces(FDreamCityPreviewPieces& Pieces)
	{
		if (Pieces.Component)
		{
			Pieces.Component->DestroyComponent();
			Pieces.Component = nullptr;
		}
		Pieces.Drawn.Reset();
		Pieces.Pieces.Reset();
	}

	void DestroySurfaces(FDreamCityPreviewCell& Cell)
	{
		for (TObjectPtr<UDynamicMeshComponent>* Drawn : { &Cell.Surfaces, &Cell.Decals })
		{
			if (*Drawn)
			{
				(*Drawn)->DestroyComponent();
				*Drawn = nullptr;
			}
		}
	}

	void DestroyDrawing(FDreamCityPreviewCell& Cell)
	{
		DestroySurfaces(Cell);
		for (TPair<FString, FDreamCityPreviewPieces>& Pieces : Cell.Pieces)
		{
			DestroyPieces(Pieces.Value);
		}
		Cell.Pieces.Reset();
		Cell.SurfacesFingerprint = 0;
	}
}

void ADreamCityActor::Clear()
{
	for (TPair<FIntPoint, FDreamCityPreviewCell>& Cell : PreviewCells)
	{
		TellGone(Cell.Key);
		DreamCityActorPrivate::DestroyDrawing(Cell.Value);
	}
	PreviewCells.Reset();
}

void ADreamCityActor::TellDrawn() const
{
	if (!City || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Square : PreviewCells)
	{
		FDreamCityDrawnCell Told;
		Told.City = City;
		Told.Owner = this;
		Told.Cell = Square.Key;
		for (const TPair<FString, FDreamCityPreviewPieces>& Pieces : Square.Value.Pieces)
		{
			if (Pieces.Value.Component)
			{
				Told.Groups.Add({ Pieces.Value.Component.Get(), &Pieces.Value.Pieces, Pieces.Value.bMoves });
			}
		}
		if (Square.Value.Surfaces)
		{
			Told.Ground.Add(Square.Value.Surfaces.Get());
		}
		DreamCity::Drawn::TellDrawn(Told);
	}
}

void ADreamCityActor::TellGone(const FIntPoint& Square) const
{
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		DreamCity::Drawn::TellGone(*this, Square);
	}
}

void ADreamCityActor::Rebuild()
{
	Clear();
	Redraw();
}

void ADreamCityActor::Redraw()
{
	using namespace DreamCityActorPrivate;
	LastDraw = FDreamCityPreviewDraw();
	if (City != Drawn || PreviewCellSize != DrawnCellSize)
	{
		Clear();
	}
	Drawn = City;
	DrawnRevision = City ? City->Revision : INDEX_NONE;
	DrawnCellSize = PreviewCellSize;
#if WITH_EDITORONLY_DATA
	if (TrafficDrawing && bShowTraffic)
	{
		TrafficDrawing->Refresh();
	}
#endif
	// In a game a city grown at run time draws itself, cell by cell.
	const bool bGrown = GetWorld() && GetWorld()->IsGameWorld() && FindComponentByClass<UDreamCityRuntimeComponent>();
	if (!City || !bPreview || IsTemplate() || bGrown)
	{
		LastDraw.SquaresRemoved = PreviewCells.Num();
		Clear();
		return;
	}

	// In each square, its surfaces drawn again where they differ, and its pieces brought to what the square now holds;
	// squares nothing is in any more taken away.
	TSet<FIntPoint> Seen;
	const TArray<FDreamCityCell> Cells = City->SplitIntoCells(FMath::Max(PreviewCellSize, 1000.0));
	const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(City->Interaction);
	// What each square's surfaces draw, found on every thread; drawing is the game thread's.
	TArray<uint64> Prints;
	Prints.SetNumZeroed(Cells.Num());
	ParallelFor(Cells.Num(), [&Cells, &Prints](const int32 Index)
	{
		Prints[Index] = DreamCity::SurfacesContentFingerprint(Cells[Index].Surfaces);
	});
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		const FDreamCityCell& Cell = Cells[Index];
		Seen.Add(Cell.Cell);
		++LastDraw.Squares;
		FDreamCityPreviewCell& Drawing = PreviewCells.FindOrAdd(Cell.Cell);
		DrawSurfaces(Cell, Prints[Index], Drawing);
		TSet<FString> Groups;
		// Those that move apart from the rest.
		const auto DrawAll = [this, &Groups, &Drawing, &Moving](const TCHAR* Whose, const TArray<FDreamCityInstanceGroup>& All)
		{
			TArray<FDreamCityInstanceGroup> Split;
			TArray<bool> Moves;
			DreamCity::Drawn::SplitAllMoving(All, Moving, Split, Moves);
			for (int32 Group = 0; Group < Split.Num(); ++Group)
			{
				const FString Key = GroupKey(Whose, Split[Group]) + (Moves[Group] ? TEXT("|moves") : TEXT(""));
				Groups.Add(Key);
				DrawPieces(Split[Group], Drawing.Pieces.FindOrAdd(Key), Moves[Group]);
			}
		};
		DrawAll(TEXT("lots"), Cell.Instances);
		DrawAll(TEXT("streets"), Cell.StreetPieces);
		for (auto It = Drawing.Pieces.CreateIterator(); It; ++It)
		{
			if (!Groups.Contains(It.Key()))
			{
				LastDraw.Removed += It.Value().Drawn.Num();
				DestroyPieces(It.Value());
				It.RemoveCurrent();
			}
		}
	}
	for (auto It = PreviewCells.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			for (const TPair<FString, FDreamCityPreviewPieces>& Pieces : It.Value().Pieces)
			{
				LastDraw.Removed += Pieces.Value.Drawn.Num();
			}
			TellGone(It.Key());
			DestroyDrawing(It.Value());
			It.RemoveCurrent();
			++LastDraw.SquaresRemoved;
		}
	}

	// Collision for what was drawn without it: in a game at once, in the editor once the city stops changing.
	LastDrawn = FPlatformTime::Seconds();
	if (!Unsettled.IsEmpty())
	{
		if (GetWorld() && GetWorld()->IsGameWorld())
		{
			SettleCollision(MAX_int32);
		}
		else
		{
			ScheduleSettling();
		}
	}
	TellDrawn();
}

TArray<UActorComponent*> ADreamCityActor::GetDrawingComponents() const
{
	TArray<UActorComponent*> Drawing;
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : PreviewCells)
	{
		for (UDynamicMeshComponent* Mesh : { Cell.Value.Surfaces.Get(), Cell.Value.Decals.Get() })
		{
			if (Mesh)
			{
				Drawing.Add(Mesh);
			}
		}
		for (const TPair<FString, FDreamCityPreviewPieces>& Pieces : Cell.Value.Pieces)
		{
			if (Pieces.Value.Component)
			{
				Drawing.Add(Pieces.Value.Component);
			}
		}
	}
	return Drawing;
}

int32 ADreamCityActor::SettleCollision(const int32 Budget)
{
	int32 Given = 0;
	while (!Unsettled.IsEmpty() && Given < Budget)
	{
		UInstancedStaticMeshComponent* Piece = Unsettled[0].Get();
		Unsettled.RemoveAt(0, EAllowShrinking::No);
		if (IsValid(Piece) && Piece->IsRegistered())
		{
			// A piece hidden for its time or its round collides once it is shown again.
			UDreamCityShownSubsystem* Switch = GetWorld() ? GetWorld()->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
			Switch ? Switch->SetCollision(*Piece, ECollisionEnabled::QueryAndPhysics) : Piece->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Given += Piece->GetInstanceCount();
		}
	}
	return Given;
}

void ADreamCityActor::ScheduleSettling()
{
	using namespace DreamCityActorPrivate;
	if (Settling.IsValid())
	{
		return;
	}
	Settling = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		if (FPlatformTime::Seconds() - LastDrawn < SettleAfter)
		{
			return true;
		}
		SettleCollision(SettlePerFrame);
		if (Unsettled.IsEmpty())
		{
			Settling.Reset();
			return false;
		}
		return true;
	}));
}

void ADreamCityActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Its cells told gone as its play ends -- destroyed, or its world torn down -- not only as it is cleared or drawn again.
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : PreviewCells)
	{
		TellGone(Cell.Key);
	}
	Super::EndPlay(EndPlayReason);
}

void ADreamCityActor::BeginDestroy()
{
	if (Settling.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Settling);
		Settling.Reset();
	}
	Super::BeginDestroy();
}

UMaterialInterface* ADreamCityActor::PreviewMaterial(const uint8 Kind, const FString& Material)
{
	const FString Key = FString::Printf(TEXT("%d|%s"), Kind, *Material);
	if (const TObjectPtr<UMaterialInterface>* Found = PreviewMaterials.Find(Key); Found && *Found)
	{
		return *Found;
	}
	UMaterialInterface* Made = DreamCityDrawing::MaterialFor(this, Kind, Material);
	PreviewMaterials.Add(Key, Made);
	return Made;
}

void ADreamCityActor::DrawSurfaces(const FDreamCityCell& Cell, const uint64 Fingerprint, FDreamCityPreviewCell& Out)
{
	using namespace DreamCityActorPrivate;
	if (Fingerprint == Out.SurfacesFingerprint && (Out.Surfaces || Out.Decals || Cell.Surfaces.IsEmpty()))
	{
		return;
	}
	DestroySurfaces(Out);
	Out.SurfacesFingerprint = Fingerprint;
	++LastDraw.Surfaces;
	if (Cell.Surfaces.IsEmpty())
	{
		return;
	}
	// One mesh, a material slot per kind and material; its decals drawn apart, as decals are.
	TArray<UMaterialInterface*> Materials;
	for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
	{
		Materials.Add(PreviewMaterial(static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface)));
	}
	DreamCityDrawing::FDrawnSurfaces Split = DreamCityDrawing::SplitDecals(DreamCityDrawing::MeshOf(Cell.Surfaces), Materials);
	const auto Draw = [this](UE::Geometry::FDynamicMesh3&& Mesh, const TArray<UMaterialInterface*>& Slots, const bool bDecals)
	{
		UDynamicMeshComponent* Component = NewObject<UDynamicMeshComponent>(this, NAME_None, RF_Transient);
		if (bDecals)
		{
			DreamCityDrawing::DrawAsDecals(*Component);
		}
		else
		{
			// The ground actors are dropped on and snapped to, as in a game.
			DreamCityDrawing::Collide(*Component);
		}
		Component->SetupAttachment(RootComponent);
		DreamCityDrawing::SetMesh(*Component, MoveTemp(Mesh));
		Component->ConfigureMaterialSet(Slots);
		Component->SetTwoSided(true);
		Component->RegisterComponent();
		return Component;
	};
	if (Split.Solid.TriangleCount() > 0)
	{
		Out.Surfaces = Draw(MoveTemp(Split.Solid), Split.SolidMaterials, false);
	}
	if (Split.Decals.TriangleCount() > 0)
	{
		Out.Decals = Draw(MoveTemp(Split.Decals), Split.DecalMaterials, true);
	}
}

void ADreamCityActor::DrawPieces(const FDreamCityInstanceGroup& Group, FDreamCityPreviewPieces& Out, const bool bMoves)
{
	using namespace DreamCityActorPrivate;
	const bool bTinted = !Group.Tints.IsEmpty();
	const bool bGrimed = !Group.Grimes.IsEmpty();
	const bool bLit = !Group.Lights.IsEmpty();
	TArray<uint64> Wanted;
	Wanted.Reserve(Group.Transforms.Num());
	for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
	{
		Wanted.Add(PieceFingerprintOf(Group.Transforms[Index], bTinted && Group.Tints.IsValidIndex(Index) ? &Group.Tints[Index] : nullptr,
			bGrimed && Group.Grimes.IsValidIndex(Index) ? &Group.Grimes[Index] : nullptr, bLit && Group.Lights.IsValidIndex(Index) ? &Group.Lights[Index] : nullptr));
	}

	// What is drawn already and still wanted stays; what is not wanted any more goes; what is new is added. A group whose
	// pieces came to be tinted or grimed, or no longer are, is drawn again whole.
	const auto PieceOf = [&Group](const int32 Index) { return Group.Instances.IsValidIndex(Index) ? Group.Instances[Index] : FDreamCityId(); };
	if (Out.Component && (Out.bTinted != bTinted || Out.bGrimed != bGrimed || Out.bLit != bLit))
	{
		LastDraw.Removed += Out.Drawn.Num();
		DestroyPieces(Out);
	}
	TMap<uint64, TArray<int32, TInlineAllocator<1>>> DrawnAt;
	for (int32 Index = 0; Index < Out.Drawn.Num(); ++Index)
	{
		DrawnAt.FindOrAdd(Out.Drawn[Index]).Add(Index);
	}
	TBitArray<> Kept(false, Out.Drawn.Num());
	TArray<int32> Fresh;
	for (int32 Index = 0; Index < Wanted.Num(); ++Index)
	{
		TArray<int32, TInlineAllocator<1>>* At = DrawnAt.Find(Wanted[Index]);
		if (At && !At->IsEmpty())
		{
			// Where it was and as it was: drawn by the same instance, whichever piece it is now.
			const int32 Slot = At->Pop(EAllowShrinking::No);
			Kept[Slot] = true;
			Out.Pieces[Slot] = PieceOf(Index);
			continue;
		}
		Fresh.Add(Index);
	}
	TArray<int32> Gone;
	for (int32 Index = Out.Drawn.Num() - 1; Index >= 0; --Index)
	{
		if (!Kept[Index])
		{
			Gone.Add(Index);
		}
	}
	LastDraw.Kept += Out.Drawn.Num() - Gone.Num();
	LastDraw.Removed += Gone.Num();
	if (Fresh.IsEmpty() && Gone.IsEmpty())
	{
		return;
	}

	// A mesh changed by more than a few pieces gives its collision up until the city stops changing: every piece's body
	// would be made again with it, at twenty times the cost of drawing it.
	if (Out.Component && Gone.Num() + Fresh.Num() > SmallChange && Out.Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
	{
		Out.Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Unsettled.AddUnique(Out.Component);
	}

	// A piece gone and a piece new make one move: the instance that drew the one is moved to where the other stands,
	// keeping its body in the physics scene, rather than one taken out and another added. The lowest go first, so what
	// is left to take out is the last of the mesh's instances.
	int32 Moved = 0;
	if (Out.Component)
	{
		Moved = FMath::Min(Gone.Num(), Fresh.Num());
		for (int32 Move = 0; Move < Moved; ++Move)
		{
			const int32 Slot = Gone[Gone.Num() - 1 - Move];
			const int32 Index = Fresh[Move];
			Out.Component->UpdateInstanceTransform(Slot, Group.Transforms[Index], /*bWorldSpace=*/false, /*bMarkRenderStateDirty=*/false, /*bTeleport=*/true);
			if (bTinted || bGrimed || bLit)
			{
				const FVector3f Tint = Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector;
				const FVector2f Grime = Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector;
				const FVector3f Light = Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector;
				const float Floats[8] = { Tint.X, Tint.Y, Tint.Z, Grime.X, Grime.Y, Light.X, Light.Y, Light.Z };
				Out.Component->SetCustomData(Slot, MakeArrayView(Floats, bLit ? 8 : bGrimed ? 5 : 3), false);
			}
			Out.Drawn[Slot] = Wanted[Index];
			Out.Pieces[Slot] = PieceOf(Index);
		}
		Gone.SetNum(Gone.Num() - Moved);
		Fresh.RemoveAt(0, Moved);
		if (Moved > 0)
		{
			Out.Component->MarkRenderStateDirty();
		}
	}
	LastDraw.Added += Moved;

	if (Out.Component && !Gone.IsEmpty())
	{
		// Last first, as the mesh takes them out, its order mirrored.
		Out.Component->RemoveInstances(Gone, /*bInstanceArrayAlreadySortedInReverseOrder=*/true);
		const bool bSwap = Out.Component->SupportsRemoveSwap();
		for (const int32 Index : Gone)
		{
			if (bSwap)
			{
				Out.Drawn.RemoveAtSwap(Index, EAllowShrinking::No);
				Out.Pieces.RemoveAtSwap(Index, EAllowShrinking::No);
			}
			else
			{
				Out.Drawn.RemoveAt(Index, EAllowShrinking::No);
				Out.Pieces.RemoveAt(Index, EAllowShrinking::No);
			}
		}
	}
	if (Fresh.IsEmpty())
	{
		return;
	}
	if (!Out.Component)
	{
		// An instanced mesh for the group, a box for a slot without a mesh.
		UStaticMesh* StaticMesh = Group.Mesh.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, DreamCity::BoxMesh)
			: LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StaticMesh)
		{
			return;
		}
		UInstancedStaticMeshComponent* Piece = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetupAttachment(RootComponent);
		Piece->SetStaticMesh(StaticMesh);
		if (Group.Mesh.IsEmpty())
		{
			Piece->SetMaterial(0, PreviewMaterial(DreamCityDrawing::BoxKind, FString()));
		}
		DreamCity::ApplyMaterials(*Piece, Group.Materials);
		// Its collision comes once the city stops changing; a decal's never.
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DreamCity::ApplyDecal(*Piece, Group.bDecal);
		DreamCity::ApplyCullDistance(*Piece, Group.CullDistance);
		if (bMoves)
		{
			DreamCity::Drawn::ApplyMoving(*Piece);
		}
		Piece->RegisterComponent();
		DreamCity::ApplyShown(*Piece, Group.Shown, Group.Rounds);
		if (!Group.bDecal)
		{
			Unsettled.Add(Piece);
		}
		Out.Component = Piece;
		Out.bMoves = bMoves;
		Out.bTinted = bTinted;
		Out.bGrimed = bGrimed;
		Out.bLit = bLit;
	}
	TArray<FTransform> Transforms;
	TArray<FVector3f> Tints;
	TArray<FVector2f> Grimes;
	TArray<FVector3f> Lights;
	Transforms.Reserve(Fresh.Num());
	for (const int32 Index : Fresh)
	{
		Transforms.Add(Group.Transforms[Index]);
		Out.Drawn.Add(Wanted[Index]);
		Out.Pieces.Add(PieceOf(Index));
		if (bTinted)
		{
			Tints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
		}
		if (bGrimed)
		{
			Grimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
		}
		if (bLit)
		{
			Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
		}
	}
	const int32 First = Out.Component->GetInstanceCount();
	Out.Component->AddInstances(Transforms, false);
	DreamCity::ApplyCustomData(*Out.Component, First, Tints, Grimes, Lights);
	LastDraw.Added += Fresh.Num();
}
