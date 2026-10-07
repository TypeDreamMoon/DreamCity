// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityProject.h"

namespace DreamCity::Project
{
	void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists)
	{
		const FDreamCityLayout& Layout = Built.Layout;
		Out.City = City.Definition.City;
		Out.Network = Layout.Network;
		Out.Blocks = Layout.Blocks;
		Out.Lots = Layout.Lots;
		Out.Sources = City.Sources;

		// The ground and the streets, then the grammars' polygons by material.
		Out.Surfaces.Reset();
		DreamCity::BakeStreets(Layout, Out.Surfaces);
		if (Built.bOnGround)
		{
			// The ground the city stands on is its blocks' land.
			Out.Surfaces.RemoveAll([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
		}
		TMap<FString, int32> SurfaceOf;
		for (const FDreamCityGrammarOutput& Building : Built.Buildings)
		{
			for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
			{
				const FString Material = Polygon.Material.IsNone() ? FString() : Polygon.Material.ToString();
				int32* Found = SurfaceOf.Find(Material);
				if (!Found)
				{
					FDreamCitySurfaceMesh& Surface = Out.Surfaces.AddDefaulted_GetRef();
					Surface.Kind = EDreamCitySurfaceKind::Building;
					Surface.Material = Material;
					Found = &SurfaceOf.Add(Material, Out.Surfaces.Num() - 1);
				}
				Out.Surfaces[*Found].AddPolygon(Polygon.Points, Polygon.Normal);
			}
		}

		// The kit pieces, grouped by mesh: a mesh turned into its scope's axes, or a box the size of its slot.
		Out.Instances.Reset();
		TMap<FString, int32> GroupOf;
		TMap<FString, bool> Known;
		for (int32 Index = 0; Index < Built.Buildings.Num() && Index < Layout.Lots.Num(); ++Index)
		{
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Layout.Lots[Index].Grammar);
			const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
			for (const FDreamCityGrammarInstance& Instance : Built.Buildings[Index].Instances)
			{
				const int32 SlotIndex = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
				const FDreamCityKitSlot* Slot = SlotIndex != INDEX_NONE ? &Kit->Slots[SlotIndex] : nullptr;
				// The kit's mesh for a slot, as the kit says now; a path the rule named for anything else.
				FString Mesh = Slot ? Slot->Mesh : Instance.Asset;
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
					Transform = FTransform(Slot ? Slot->MeshRotation : FQuat::Identity) * Instance.Transform;
				}
				int32* Found = GroupOf.Find(Mesh);
				if (!Found)
				{
					Out.Instances.AddDefaulted_GetRef().Mesh = Mesh;
					Found = &GroupOf.Add(Mesh, Out.Instances.Num() - 1);
				}
				Out.Instances[*Found].Transforms.Add(Transform);
				Out.Instances[*Found].Instances.Add(Instance.Instance);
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
		for (const FDreamCitySurfaceMesh& Surface : Out.Surfaces)
		{
			for (const FVector3f& Position : Surface.Positions)
			{
				Out.Bounds += FVector(Position);
			}
		}
		for (const FDreamCityInstanceGroup& Group : Out.Instances)
		{
			for (const FTransform& Transform : Group.Transforms)
			{
				Out.Bounds += Transform.GetLocation();
			}
		}
		++Out.Revision;
	}
}
