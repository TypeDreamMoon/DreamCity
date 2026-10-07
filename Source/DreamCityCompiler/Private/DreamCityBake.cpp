// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"

namespace DreamCityBakePrivate
{
	/** Where a lot's building goes: the city's own surfaces and pieces, or a lot let go of. */
	struct FTarget
	{
		TArray<FDreamCitySurfaceMesh>* Surfaces = nullptr;
		TArray<FDreamCityInstanceGroup>* Instances = nullptr;
		TMap<FString, int32> SurfaceOf;
		TMap<FString, int32> GroupOf;

		void AddPolygon(const FDreamCityGrammarPolygon& Polygon)
		{
			const FString Material = Polygon.Material.IsNone() ? FString() : Polygon.Material.ToString();
			int32* Found = SurfaceOf.Find(Material);
			if (!Found)
			{
				FDreamCitySurfaceMesh& Surface = Surfaces->AddDefaulted_GetRef();
				Surface.Kind = EDreamCitySurfaceKind::Building;
				Surface.Material = Material;
				Found = &SurfaceOf.Add(Material, Surfaces->Num() - 1);
			}
			(*Surfaces)[*Found].AddPolygon(Polygon.Points, Polygon.Normal);
		}

		void AddPiece(const FString& Mesh, const FTransform& Transform, const FDreamCityId& Instance, const FDreamCityId& Lot)
		{
			int32* Found = GroupOf.Find(Mesh);
			if (!Found)
			{
				Instances->AddDefaulted_GetRef().Mesh = Mesh;
				Found = &GroupOf.Add(Mesh, Instances->Num() - 1);
			}
			FDreamCityInstanceGroup& Group = (*Instances)[*Found];
			Group.Transforms.Add(Transform);
			Group.Instances.Add(Instance);
			Group.Lots.Add(Lot);
		}
	};

	/**
	 * A mesh placed as its instance says: turned into the scope's axes, then scaled, rotated and moved by the instance.
	 * The instance's scale runs along the scope's axes, so each is carried to the mesh axis turned onto it; composing the
	 * two transforms would scale the mesh along its own axes, and a mesh modelled standing on Z would be stretched out
	 * of its face where the scope stretches it up.
	 */
	FTransform MeshTransform(const FQuat& Turn, const FTransform& Instance)
	{
		const FVector Scale = Instance.GetScale3D();
		FVector MeshScale;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const FVector Onto = Turn.RotateVector(FVector(Axis == 0, Axis == 1, Axis == 2)).GetAbs();
			MeshScale[Axis] = Scale[Onto.X >= Onto.Y && Onto.X >= Onto.Z ? 0 : (Onto.Y >= Onto.Z ? 1 : 2)];
		}
		return FTransform(Instance.GetRotation() * Turn, Instance.GetTranslation(), MeshScale);
	}
}

namespace DreamCity::Project
{
	using namespace DreamCityBakePrivate;

	void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists, const UDreamCityOverrides* Overrides)
	{
		const FDreamCityLayout& Layout = Built.Layout;
		Out.City = City.Definition.City;
		Out.Network = Layout.Network;
		Out.Blocks = Layout.Blocks;
		Out.Lots = Layout.Lots;
		Out.Sources = City.Sources;
		const TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides ? Overrides->LotsById() : TMap<FDreamCityId, const FDreamCityLotOverride*>();
		const TMap<FDreamCityId, const FDreamCityInstanceOverride*> InstanceOverrides = Overrides ? Overrides->InstancesById() : TMap<FDreamCityId, const FDreamCityInstanceOverride*>();

		// The ground and the streets.
		Out.Surfaces.Reset();
		Out.Instances.Reset();
		Out.Detached.Reset();
		DreamCity::BakeStreets(Layout, Out.Surfaces);
		if (Built.bOnGround)
		{
			// The ground the city stands on is its blocks' land.
			Out.Surfaces.RemoveAll([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
		}

		// Every lot's building: into the city's own surfaces and pieces, or, let go of, into a lot of its own.
		const int32 Count = FMath::Min(Built.Buildings.Num(), Layout.Lots.Num());
		TArray<int32> TargetOf;
		TargetOf.Init(INDEX_NONE, Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLotOverride* const* Override = LotOverrides.Find(Layout.Lots[Index].Id);
			if (Override && (*Override)->bDetached)
			{
				TargetOf[Index] = Out.Detached.Num();
				Out.Detached.AddDefaulted_GetRef().Lot = Layout.Lots[Index].Id;
			}
		}
		FTarget Whole;
		Whole.Surfaces = &Out.Surfaces;
		Whole.Instances = &Out.Instances;
		TArray<FTarget> Apart;
		Apart.SetNum(Out.Detached.Num());
		for (int32 Index = 0; Index < Apart.Num(); ++Index)
		{
			Apart[Index].Surfaces = &Out.Detached[Index].Surfaces;
			Apart[Index].Instances = &Out.Detached[Index].Instances;
		}

		TMap<FString, bool> Known;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			FTarget& Target = TargetOf[Index] == INDEX_NONE ? Whole : Apart[TargetOf[Index]];
			for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
			{
				Target.AddPolygon(Polygon);
			}

			// The kit pieces: a mesh turned into its scope's axes, or a box the size of its slot, then moved by hand.
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lot.Grammar);
			const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
			for (const FDreamCityGrammarInstance& Instance : Built.Buildings[Index].Instances)
			{
				const FDreamCityInstanceOverride* const* Found = InstanceOverrides.Find(Instance.Instance);
				const FDreamCityInstanceOverride* Override = Found ? *Found : nullptr;
				if (Override && Override->bHidden)
				{
					continue;
				}
				const int32 SlotIndex = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
				const FDreamCityKitSlot* Slot = SlotIndex != INDEX_NONE ? &Kit->Slots[SlotIndex] : nullptr;
				// A mesh given by hand, else the kit's mesh for a slot as the kit says now, else a path the rule named.
				FString Mesh = Override && !Override->Mesh.IsEmpty() ? Override->Mesh : Slot ? Slot->Mesh : Instance.Asset;
				if (!Mesh.IsEmpty())
				{
					bool* Exists = Known.Find(Mesh);
					if (!Exists)
					{
						Exists = &Known.Add(Mesh, MeshExists(Mesh));
					}
					if (!*Exists)
					{
						Mesh.Reset();
					}
				}
				FTransform Transform;
				if (Mesh.IsEmpty())
				{
					if (!Slot)
					{
						continue;
					}
					const FVector Size = Slot->Size.ComponentMax(FVector(1.0));
					Transform = FTransform(FQuat::Identity, Size * 0.5 - Slot->Pivot, Size / 100.0) * Instance.Transform;
				}
				else
				{
					Transform = MeshTransform(Slot ? Slot->MeshRotation : FQuat::Identity, Instance.Transform);
				}
				if (Override)
				{
					Transform = Override->Offset * Transform;
				}
				Target.AddPiece(Mesh, Transform, Instance.Instance, Lot.Id);
			}
		}

		// What was said, and how far it reaches.
		Out.Errors = 0;
		Out.Warnings = 0;
		for (const TArray<FDreamCityDiagnostic>* Diagnostics : { &City.Diagnostics, &Built.Diagnostics })
		{
			for (const FDreamCityDiagnostic& Diagnostic : *Diagnostics)
			{
				Out.Errors += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error ? 1 : 0;
				Out.Warnings += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning ? 1 : 0;
			}
		}
		Out.Bounds = FBox(ForceInit);
		const auto Reach = [&Out](TConstArrayView<FDreamCitySurfaceMesh> Surfaces, TConstArrayView<FDreamCityInstanceGroup> Groups)
		{
			for (const FDreamCitySurfaceMesh& Surface : Surfaces)
			{
				for (const FVector3f& Position : Surface.Positions)
				{
					Out.Bounds += FVector(Position);
				}
			}
			for (const FDreamCityInstanceGroup& Group : Groups)
			{
				for (const FTransform& Transform : Group.Transforms)
				{
					Out.Bounds += Transform.GetLocation();
				}
			}
		};
		Reach(Out.Surfaces, Out.Instances);
		for (const FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Reach(Detached.Surfaces, Detached.Instances);
		}
		++Out.Revision;
	}
}
