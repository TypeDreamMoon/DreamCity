// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotCollision.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Engine/CollisionProfile.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"

namespace DreamCityLotCollisionPrivate
{
	/** Every lot collision registered, by its city. */
	TMultiMap<FName, TWeakObjectPtr<UDreamCityLotCollisionComponent>>& Registered()
	{
		static TMultiMap<FName, TWeakObjectPtr<UDreamCityLotCollisionComponent>> All;
		return All;
	}

	/** Of every city, the lot collisions registered that have a shape of each piece: what a piece's collision is found by. */
	using FLotsOfPiece = TArray<TWeakObjectPtr<UDreamCityLotCollisionComponent>, TInlineAllocator<1>>;
	TMap<FName, TMap<FDreamCityId, FLotsOfPiece>>& LotsByPiece()
	{
		static TMap<FName, TMap<FDreamCityId, FLotsOfPiece>> All;
		return All;
	}

	/** A lot collision's pieces, as its table has them, found by as it is registered, or no more. */
	void IndexPieces(UDreamCityLotCollisionComponent& Component, const bool bIndexed)
	{
		if (Component.City.IsNone())
		{
			return;
		}
		TMap<FDreamCityId, FLotsOfPiece>& Of = LotsByPiece().FindOrAdd(Component.City);
		const TWeakObjectPtr<UDreamCityLotCollisionComponent> Weak(&Component);
		for (const FDreamCityId& Piece : Component.Table.Pieces)
		{
			if (bIndexed)
			{
				Of.FindOrAdd(Piece).AddUnique(Weak);
			}
			else if (FLotsOfPiece* Lots = Of.Find(Piece))
			{
				Lots->Remove(Weak);
				if (Lots->IsEmpty())
				{
					Of.Remove(Piece);
				}
			}
		}
	}

	bool SameBox(const FKBoxElem& A, const FKBoxElem& B)
	{
		return A.Center == B.Center && A.Rotation == B.Rotation && A.X == B.X && A.Y == B.Y && A.Z == B.Z;
	}

	bool SameGeometry(const FKAggregateGeom& A, const FKAggregateGeom& B)
	{
		if (A.SphereElems.Num() != B.SphereElems.Num() || A.BoxElems.Num() != B.BoxElems.Num() || A.SphylElems.Num() != B.SphylElems.Num()
			|| A.ConvexElems.Num() != 0 || B.ConvexElems.Num() != 0 || A.TaperedCapsuleElems.Num() != B.TaperedCapsuleElems.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.SphereElems.Num(); ++Index)
		{
			if (A.SphereElems[Index].Center != B.SphereElems[Index].Center || A.SphereElems[Index].Radius != B.SphereElems[Index].Radius)
			{
				return false;
			}
		}
		for (int32 Index = 0; Index < A.BoxElems.Num(); ++Index)
		{
			if (!SameBox(A.BoxElems[Index], B.BoxElems[Index]))
			{
				return false;
			}
		}
		for (int32 Index = 0; Index < A.SphylElems.Num(); ++Index)
		{
			const FKSphylElem& One = A.SphylElems[Index];
			const FKSphylElem& Other = B.SphylElems[Index];
			if (One.Center != Other.Center || One.Rotation != Other.Rotation || One.Radius != Other.Radius || One.Length != Other.Length)
			{
				return false;
			}
		}
		return true;
	}

	bool SameTable(const FDreamCityLotShapes& A, const FDreamCityLotShapes& B)
	{
		return A.Lot == B.Lot && A.First == B.First && A.Pieces == B.Pieces && A.Where == B.Where;
	}
}

UDreamCityLotCollisionComponent::UDreamCityLotCollisionComponent()
{
	// It collides as the instanced meshes of the pieces it stands for did, and is part of the navigation as they were; it draws
	// nothing, and takes no part in HLODs, which have nothing of it to draw.
	Mobility = EComponentMobility::Static;
	BodyInstance.SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	bCanEverAffectNavigation = true;
	SetGenerateOverlapEvents(false);
	bEnableAutoLODGeneration = false;
	CastShadow = false;
	bVisibleInRayTracing = false;
	bAffectDistanceFieldLighting = false;
	PrimaryComponentTick.bCanEverTick = false;
}

void UDreamCityLotCollisionComponent::SetBody(const FDreamCityLotBody& Made)
{
	if (!Body || Body->GetOuter() != this)
	{
		Body = NewObject<UBodySetup>(this, NAME_None, RF_Transactional);
	}
	Body->Modify();
	Body->AggGeom = Made.Shapes;
	Body->PhysMaterial = Made.Material;
	// Spheres, boxes and capsules alone: the shapes are all it collides as, and nothing of them is cooked.
	Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	Body->bNeverNeedsCookedCollisionData = true;
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	if (IsRegistered())
	{
		DreamCityLotCollisionPrivate::IndexPieces(*this, false);
	}
	Table = Made.Table;
	if (IsRegistered())
	{
		DreamCityLotCollisionPrivate::IndexPieces(*this, true);
	}
	ShapesOfPiece.Reset();
	bShapesOfPiece = false;
	UpdateBounds();
	if (IsRegistered())
	{
		RecreatePhysicsState();
		FindShapesInPlay();
	}
}

bool UDreamCityLotCollisionComponent::HasBody(const FDreamCityLotBody& Made) const
{
	using namespace DreamCityLotCollisionPrivate;
	return Body && Body->PhysMaterial == Made.Material && SameGeometry(Body->AggGeom, Made.Shapes) && SameTable(Table, Made.Table);
}

FDreamCityId UDreamCityLotCollisionComponent::PieceAt(const FHitResult& Hit) const
{
	if (Hit.GetComponent() != this || !Body)
	{
		return FDreamCityId();
	}
	const FVector Local = GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
	return DreamCity::Collision::PieceAt(Body->AggGeom, Table, Hit.ElementIndex, Local);
}

void UDreamCityLotCollisionComponent::FindShapes() const
{
	if (bShapesOfPiece)
	{
		return;
	}
	ShapesOfPiece.Reset();
	for (int32 Shape = 0; Shape < Table.Num(); ++Shape)
	{
		for (int32 Part = Table.First[Shape]; Part < Table.First[Shape + 1] && Table.Pieces.IsValidIndex(Part); ++Part)
		{
			ShapesOfPiece.Add(Table.Pieces[Part], Shape);
		}
	}
	bShapesOfPiece = true;
}

bool UDreamCityLotCollisionComponent::HasPiece(const FDreamCityId& Piece) const
{
	FindShapes();
	return ShapesOfPiece.Contains(Piece);
}

bool UDreamCityLotCollisionComponent::SetPieceCollision(const FDreamCityId& Piece, const bool bOn)
{
	FindShapes();
	TArray<int32> Shapes;
	ShapesOfPiece.MultiFind(Piece, Shapes);
	if (Shapes.IsEmpty() || !Body)
	{
		return false;
	}
	bool bAll = true;
	for (const int32 Shape : Shapes)
	{
		// A shape of several pieces stays: the others are there still.
		if (Table.First[Shape + 1] - Table.First[Shape] != 1)
		{
			bAll = false;
			continue;
		}
		const FKShapeElem* Element = Body->AggGeom.GetElement(Shape);
		BodyInstance.SetShapeCollisionEnabled(Shape, bOn && Element ? Element->GetCollisionEnabled() : ECollisionEnabled::NoCollision);
	}
	return bAll;
}

UBodySetup* UDreamCityLotCollisionComponent::GetBodySetup()
{
	return Body;
}

FBoxSphereBounds UDreamCityLotCollisionComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	if (!Body || Body->AggGeom.GetElementCount() == 0)
	{
		return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0);
	}
	return FBoxSphereBounds(Body->AggGeom.CalcAABB(LocalToWorld));
}

void UDreamCityLotCollisionComponent::FindShapesInPlay() const
{
	// Which of its shapes are each piece's found as it comes into a game's world, with its cell: not all its city's lots' at
	// once, in the frame the first of its pieces is hidden or changed -- every lot of the city is asked whether it has it.
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld())
	{
		FindShapes();
	}
}

void UDreamCityLotCollisionComponent::OnRegister()
{
	Super::OnRegister();
	if (!City.IsNone())
	{
		DreamCityLotCollisionPrivate::Registered().AddUnique(City, this);
		DreamCityLotCollisionPrivate::IndexPieces(*this, true);
	}
	FindShapesInPlay();
}

void UDreamCityLotCollisionComponent::OnUnregister()
{
	DreamCityLotCollisionPrivate::Registered().Remove(City, this);
	DreamCityLotCollisionPrivate::IndexPieces(*this, false);
	Super::OnUnregister();
}

namespace DreamCity::Collision
{
	const FDreamCityMeshShapes& FMeshShapesCache::Of(const UStaticMesh& Mesh, const TConstArrayView<FString> Materials)
	{
		const FString First = Materials.IsEmpty() ? FString() : Materials[0];
		const TPair<const UStaticMesh*, FString> Key(&Mesh, First);
		if (const TUniquePtr<FDreamCityMeshShapes>* Found = Read.Find(Key))
		{
			return **Found;
		}
		FDreamCityMeshShapes Shapes = ShapesOf(Mesh);
		if (!Shapes.Material)
		{
			// As the engine finds a simple shape's material where its body names none: its component's first material's.
			UMaterialInterface* Material = First.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(First), nullptr, LOAD_NoWarn | LOAD_Quiet);
			Material = Material ? Material : Mesh.GetMaterial(0);
			Shapes.Material = Material ? Material->GetPhysicalMaterial() : nullptr;
		}
		bool bSaid = false;
		Said.Add(&Mesh, &bSaid);
		if (!bSaid && Shapes.Mergeable == EDreamCityMergeable::Triangles)
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s: %s collides as its triangles do, with no simple shapes; its pieces keep bodies of their own"), MergedTrianglesCode, *Mesh.GetPathName());
		}
		else if (!bSaid && Shapes.Mergeable == EDreamCityMergeable::Hollow)
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s: a convex shape of %s fills too little of its box to stand as one; its pieces keep bodies of their own"), MergedHollowCode,
				*Mesh.GetPathName());
		}
		return *Read.Add(Key, MakeUnique<FDreamCityMeshShapes>(MoveTemp(Shapes)));
	}

	EDreamCityCollision FinalModeOf(const FDreamCityInstanceGroup& Group, const bool bMoves, const UStaticMesh* Mesh, FMeshShapesCache& Cache)
	{
		const EDreamCityCollision Mode = ModeOf(Group, bMoves);
		if (!IsMerged(Mode))
		{
			return Mode;
		}
		return Mesh ? AsMergeable(Mode, Cache.Of(*Mesh, Group.Materials).Mergeable) : EDreamCityCollision::Own;
	}

	void ApplyMode(UPrimitiveComponent& Component, const EDreamCityCollision Mode)
	{
		if (IsMerged(Mode) || Mode == EDreamCityCollision::None)
		{
			Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	TArray<FDreamCityLotBody> CellBodies(const TConstArrayView<const FDreamCityInstanceGroup*> Groups, const TConstArrayView<EDreamCityCollision> Modes,
		const TConstArrayView<const UStaticMesh*> Meshes, const FTransform& CellToWorld, FMeshShapesCache& Cache)
	{
		TArray<FDreamCityMergeGroup> Merged;
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const FDreamCityInstanceGroup* Group = Groups[Index];
			const UStaticMesh* Mesh = Meshes.IsValidIndex(Index) ? Meshes[Index] : nullptr;
			if (!Group || !Mesh || !Modes.IsValidIndex(Index) || !IsMerged(Modes[Index]))
			{
				continue;
			}
			Merged.Add({ &Cache.Of(*Mesh, Group->Materials), Group->Transforms, Group->Instances, Group->Lots, Modes[Index] == EDreamCityCollision::Apart });
		}
		return Merged.IsEmpty() ? TArray<FDreamCityLotBody>() : MergeLots(Merged, CellToWorld.Inverse());
	}

	bool HasLotCollision(const TConstArrayView<TObjectPtr<UDreamCityLotCollisionComponent>> Components, const TConstArrayView<FDreamCityLotBody> Bodies)
	{
		if (Components.Num() != Bodies.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Bodies.Num(); ++Index)
		{
			if (!Components[Index] || !Components[Index]->HasBody(Bodies[Index]))
			{
				return false;
			}
		}
		return true;
	}

	bool SetLotCollision(AActor& Owner, USceneComponent* Parent, TArray<TObjectPtr<UDreamCityLotCollisionComponent>>& Components, const TConstArrayView<FDreamCityLotBody> Bodies,
		const FName City, const bool bWorldSpace)
	{
		if (HasLotCollision(Components, Bodies))
		{
			return false;
		}
		TArray<TObjectPtr<UDreamCityLotCollisionComponent>> Old = MoveTemp(Components);
		Components.Reset();
		for (int32 Index = 0; Index < Bodies.Num(); ++Index)
		{
			UDreamCityLotCollisionComponent* Component = Old.IsValidIndex(Index) ? Old[Index].Get() : nullptr;
			if (!Component)
			{
				Component = NewObject<UDreamCityLotCollisionComponent>(&Owner, MakeUniqueObjectName(&Owner, UDreamCityLotCollisionComponent::StaticClass(), TEXT("LotCollision")),
					RF_Transactional);
				Component->City = City;
				if (Parent)
				{
					Component->SetupAttachment(Parent);
				}
				if (bWorldSpace)
				{
					Component->SetAbsolute(true, true, true);
					Component->SetWorldTransform(FTransform::Identity);
				}
				Owner.AddInstanceComponent(Component);
				Component->SetBody(Bodies[Index]);
				Component->RegisterComponent();
			}
			else if (!Component->HasBody(Bodies[Index]))
			{
				Component->Modify();
				Component->SetBody(Bodies[Index]);
			}
			Components.Add(Component);
		}
		for (int32 Index = Bodies.Num(); Index < Old.Num(); ++Index)
		{
			if (UDreamCityLotCollisionComponent* Unused = Old[Index].Get())
			{
				Owner.RemoveInstanceComponent(Unused);
				Unused->DestroyComponent();
			}
		}
		return true;
	}

	FDreamCityId PieceOf(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (const UDreamCityLotCollisionComponent* Lot = Cast<UDreamCityLotCollisionComponent>(Component))
		{
			return Lot->PieceAt(Hit);
		}
		const ADreamCityCellActor* Cell = Component ? Cast<ADreamCityCellActor>(Component->GetOwner()) : nullptr;
		if (!Cell || Hit.Item == INDEX_NONE)
		{
			return FDreamCityId();
		}
		for (const TArray<FDreamCityCellPieces>* Groups : { &Cell->Pieces, &Cell->StreetPieces })
		{
			for (const FDreamCityCellPieces& Group : *Groups)
			{
				if (Group.Component == Component)
				{
					return Group.Instances.IsValidIndex(Hit.Item) ? Group.Instances[Hit.Item] : FDreamCityId();
				}
			}
		}
		return FDreamCityId();
	}

	bool SetPieceCollision(const UDreamCityData& City, const FDreamCityId& Piece, const bool bOn)
	{
		using namespace DreamCityLotCollisionPrivate;
		// Those with a shape of its alone looked at: a city may have thousands registered.
		const TMap<FDreamCityId, FLotsOfPiece>* OfCity = LotsByPiece().Find(City.GetOutermost()->GetFName());
		const FLotsOfPiece* Lots = OfCity ? OfCity->Find(Piece) : nullptr;
		if (!Lots)
		{
			return false;
		}
		const FLotsOfPiece Of = *Lots;
		// In the worlds being played, not an editor's: a piece's shapes may be in more than one of its lot's bodies.
		bool bFound = false;
		bool bAll = true;
		for (const TWeakObjectPtr<UDreamCityLotCollisionComponent>& Each : Of)
		{
			UDreamCityLotCollisionComponent* Component = Each.Get();
			const UWorld* World = Component ? Component->GetWorld() : nullptr;
			if (World && World->IsGameWorld() && Component->HasPiece(Piece))
			{
				bFound = true;
				bAll &= Component->SetPieceCollision(Piece, bOn);
			}
		}
		return bFound && bAll;
	}
}
