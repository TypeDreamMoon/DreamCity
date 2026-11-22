// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/DreamCityPackActors.h"

#include "DreamCityBuildings.h"
#include "DreamCityGrammarOutput.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "DreamCityPackActors"

namespace DreamCityPackActorsPrivate
{
	const TCHAR* const TagPrefix = TEXT("DreamCityPack=");

	/** The path a kit names a mesh by: its package's. */
	FString PathOf(const UStaticMesh& Mesh)
	{
		return Mesh.GetPackage()->GetName();
	}

	/** The kit's first slot of one mesh drawn with Mesh; null where none is. */
	const FDreamCityKitSlot* SlotDrawing(const FDreamCityKit& Kit, const FString& Mesh)
	{
		return Kit.Slots.FindByPredicate([&Mesh](const FDreamCityKitSlot& Slot) { return !Slot.IsPack() && Slot.Mesh.Equals(Mesh, ESearchCase::IgnoreCase); });
	}

	/** Of a mesh turned by Turn, the axis of the scope each of the mesh's own axes runs along, as the bake carries a scale. */
	int32 OntoAxis(const FQuat& Turn, const int32 MeshAxis)
	{
		const FVector Onto = Turn.RotateVector(FVector(MeshAxis == 0, MeshAxis == 1, MeshAxis == 2)).GetAbs();
		return Onto.X >= Onto.Y && Onto.X >= Onto.Z ? 0 : (Onto.Y >= Onto.Z ? 1 : 2);
	}
}

namespace DreamCityEditor::Packs
{
	FName TagOf(const FString& Kit, const FString& Pack)
	{
		using namespace DreamCityPackActorsPrivate;
		return FName(*FString::Printf(TEXT("%s%s/%s"), TagPrefix, *Kit, *Pack));
	}

	bool PackOf(const AActor& Actor, FString& OutKit, FString& OutPack)
	{
		using namespace DreamCityPackActorsPrivate;
		for (const FName Tag : Actor.Tags)
		{
			const FString Text = Tag.ToString();
			int32 Slash = INDEX_NONE;
			if (Text.StartsWith(TagPrefix) && Text.FindLastChar(TEXT('/'), Slash) && Slash > FCString::Strlen(TagPrefix))
			{
				OutKit = Text.Mid(FCString::Strlen(TagPrefix), Slash - FCString::Strlen(TagPrefix));
				OutPack = Text.Mid(Slash + 1);
				return !OutKit.IsEmpty() && !OutPack.IsEmpty();
			}
		}
		return false;
	}

	FVector OriginOf(const TConstArrayView<const AStaticMeshActor*> Actors)
	{
		if (Actors.IsEmpty() || !Actors.Last())
		{
			return FVector::ZeroVector;
		}
		double Lowest = TNumericLimits<double>::Max();
		for (const AStaticMeshActor* Actor : Actors)
		{
			FVector Centre;
			FVector Extent;
			if (Actor)
			{
				Actor->GetActorBounds(false, Centre, Extent);
				Lowest = FMath::Min(Lowest, Centre.Z - Extent.Z);
			}
		}
		const FVector Last = Actors.Last()->GetActorLocation();
		return FVector(Last.X, Last.Y, Lowest);
	}

	TArray<FDreamCityKitPackMember> PiecesOf(const TConstArrayView<const AStaticMeshActor*> Actors, const FDreamCityKit& Kit, const FVector& Origin)
	{
		using namespace DreamCityPackActorsPrivate;
		TArray<FDreamCityKitPackMember> Out;
		for (const AStaticMeshActor* Actor : Actors)
		{
			const UStaticMeshComponent* Component = Actor ? Actor->GetStaticMeshComponent() : nullptr;
			const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
			if (!Mesh)
			{
				continue;
			}
			const FString Path = PathOf(*Mesh);
			const FDreamCityKitSlot* Slot = SlotDrawing(Kit, Path);
			const FQuat Turn = Slot ? Slot->MeshRotation : FQuat::Identity;
			const FTransform Drawn = Component->GetComponentTransform();
			FDreamCityKitPackMember& Member = Out.AddDefaulted_GetRef();
			if (Slot)
			{
				Member.Slot = Slot->Name;
			}
			else
			{
				Member.Mesh = Path;
			}
			Member.At = Drawn.GetLocation() - Origin;
			if (Turn.Equals(FQuat::Identity, 0.0))
			{
				// Turned by nothing: the piece as the actor stands, its rotation as it was set.
				Member.Rotation = Component->GetRelativeRotation();
				Member.Scale = Drawn.GetScale3D();
				continue;
			}
			// Turned back out of the slot's axes: the bake draws the instance's rotation after the turn, and carries each of
			// the instance's scales onto the mesh axis turned onto it.
			Member.Rotation = (Drawn.GetRotation() * Turn.Inverse()).Rotator();
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Member.Scale[OntoAxis(Turn, Axis)] = Drawn.GetScale3D()[Axis];
			}
		}
		return Out;
	}

	bool DrawnAt(const FDreamCityKit& Kit, const FDreamCityKitPackMember& Member, const FVector& Origin, FString& OutMesh, FTransform& OutTransform)
	{
		FDreamCityGrammarInstance Instance;
		Instance.Slot = Member.Slot;
		Instance.Asset = Member.Mesh;
		Instance.Transform = Member.Transform() * FTransform(Origin);
		return DreamCity::PlacePiece(Instance, &Kit, nullptr, [](const FString&) { return true; }, OutMesh, OutTransform) && !OutMesh.IsEmpty();
	}

	TArray<AStaticMeshActor*> Spawn(UWorld& World, const FDreamCityKit& Kit, const FString& KitName, const FDreamCityKitSlot& Pack, const FVector& Origin)
	{
		TArray<AStaticMeshActor*> Out;
		const FScopedTransaction Transaction(FText::Format(LOCTEXT("PlacePack", "Place pack {0}"), FText::FromName(Pack.Name)));
		const FName Tag = TagOf(KitName, Pack.Name.ToString());
		for (int32 Index = 0; Index < Pack.Members.Num(); ++Index)
		{
			const FDreamCityKitPackMember& Member = Pack.Members[Index];
			FString MeshPath;
			FTransform Drawn;
			if (!DrawnAt(Kit, Member, Origin, MeshPath, Drawn))
			{
				continue;
			}
			const FString ObjectPath = MeshPath.Contains(TEXT(".")) ? MeshPath : FString::Printf(TEXT("%s.%s"), *MeshPath, *FPaths::GetBaseFilename(MeshPath));
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath);
			if (!Mesh)
			{
				continue;
			}
			FActorSpawnParameters Parameters;
			Parameters.ObjectFlags = RF_Transactional;
			AStaticMeshActor* Actor = World.SpawnActor<AStaticMeshActor>(Drawn.GetLocation(), Drawn.Rotator(), Parameters);
			if (!Actor)
			{
				continue;
			}
			Actor->Modify();
			UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
			Component->SetStaticMesh(Mesh);
			const int32 SlotIndex = Member.Slot.IsNone() ? INDEX_NONE : Kit.FindSlot(Member.Slot);
			const bool bTurned = SlotIndex != INDEX_NONE && !Kit.Slots[SlotIndex].MeshRotation.Equals(FQuat::Identity, 0.0);
			// A piece turned by nothing stands as written: its rotation set as the details panel sets it, not read back from a
			// quaternion as SetRelativeRotation reads it.
			Component->SetRelativeRotation_Direct(bTurned ? Drawn.Rotator() : Member.Rotation);
			Component->SetRelativeScale3D_Direct(Drawn.GetScale3D());
			Component->UpdateComponentToWorld();
			Actor->Tags.AddUnique(Tag);
#if WITH_EDITOR
			Actor->SetActorLabel(FString::Printf(TEXT("%s_%d"), *Pack.Name.ToString(), Index));
			Actor->SetFolderPath(*FString::Printf(TEXT("DreamCity Packs/%s"), *Pack.Name.ToString()));
#endif
			Out.Add(Actor);
		}
		return Out;
	}
}

#undef LOCTEXT_NAMESPACE
