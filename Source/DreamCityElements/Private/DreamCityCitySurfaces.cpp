// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCitySurfaces.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGDynamicMeshData.h"
#include "DreamCityDrawing.h"
#include "Materials/MaterialInterface.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGGraphExecutionStateInterface.h"
#include "PCGModule.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "UDynamicMesh.h"

#define LOCTEXT_NAMESPACE "DreamCityCitySurfaces"

const FName UDreamCitySurfacesSettings::SurfacesPin = TEXT("Surfaces");
const FName UDreamCitySurfacesSettings::DecalsPin = TEXT("Decals");

namespace DreamCityCitySurfacesPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;

		/** Whether the node's Decals pin leads anywhere: true where there is no node to ask, as when it runs alone. */
		bool bDecalsWired = true;

		/** The surfaces taken, owned by the context: no pointers into the mutable asset. */
		TArray<FDreamCitySurfaceMesh> Surfaces;

		/** Each surface's material, loaded on the game thread; none where it names none, or one not there. */
		TArray<TObjectPtr<UMaterialInterface>> Materials;

		/** Whether each surface's material is a decal's, asked on the game thread. */
		TArray<bool> Decals;

		virtual void AddExtraStructReferencedObjects(FReferenceCollector& Collector) override
		{
			Collector.AddReferencedObjects(Materials);
		}
	};

	class FElement : public IPCGElementWithCustomContext<FContext>
	{
	protected:
		virtual bool PrepareDataInternal(FPCGContext* InContext) const override
		{
			FContext* Context = static_cast<FContext*>(InContext);
			const UDreamCitySurfacesSettings* Settings = Context->GetInputSettings<UDreamCitySurfacesSettings>();
			check(Settings);
			if (!Context->WasLoadRequested() && !Settings->City.IsNull())
			{
				if (!Context->RequestResourceLoad(Context, { Settings->City.ToSoftObjectPath() }, !Settings->bSynchronousLoad))
				{
					return false;
				}
			}
			// Taken here, on the game thread, with the materials: the editor can bake the asset again while Execute runs.
			if (const UDreamCityData* City = Settings->City.Get())
			{
				Context->bHasCity = true;
				FBox Bounds(ForceInit);
				if (Settings->bInBounds && Context->ExecutionSource.IsValid())
				{
					Bounds = Context->ExecutionSource->GetExecutionState().GetBounds();
				}
				Context->Surfaces = DreamCity::SurfacesInBounds(City->Surfaces, Bounds, [](const EDreamCitySurfaceKind Kind) { return Kind == EDreamCitySurfaceKind::Building; });
				TArray<UMaterialInterface*> Loaded;
				for (const FDreamCitySurfaceMesh& Surface : Context->Surfaces)
				{
					const FString Path = DreamCity::SurfaceMaterialPath(Surface);
					Loaded.Add(Path.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet));
				}
				Context->Decals = DreamCityDrawing::DecalsAmong(Loaded);
				Context->Materials.Append(Loaded);
			}
			Context->bDecalsWired = !Context->Node || Context->Node->IsOutputPinConnected(UDreamCitySurfacesSettings::DecalsPin);
			return true;
		}

		virtual bool ExecuteInternal(FPCGContext* InContext) const override
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCitySurfacesElement::Execute);
			FContext* Context = static_cast<FContext*>(InContext);
			if (!Context->bHasCity)
			{
				PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoCity", "No city's asset to take the surfaces from."));
				return true;
			}
			if (Context->Surfaces.IsEmpty())
			{
				return true;
			}
			TArray<UMaterialInterface*> Materials;
			for (const TObjectPtr<UMaterialInterface>& Material : Context->Materials)
			{
				Materials.Add(Material.Get());
			}
			// What is solid on one pin, the decals -- the streets' paint -- on the other, to be drawn as decals are.
			DreamCityDrawing::FDrawnSurfaces Drawn = DreamCityDrawing::SplitDecals(DreamCityDrawing::MeshOf(Context->Surfaces), Materials, Context->Decals);
			const auto Emit = [Context](UE::Geometry::FDynamicMesh3&& Half, const TArray<UMaterialInterface*>& Slots, const FName Pin)
			{
				if (Half.TriangleCount() == 0)
				{
					return;
				}
				UPCGDynamicMeshData* Mesh = FPCGContext::NewObject_AnyThread<UPCGDynamicMeshData>(Context);
				Mesh->Initialize(MoveTemp(Half), Slots);
				FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
				Output.Data = Mesh;
				Output.Pin = Pin;
			};
			const bool bDecals = Drawn.Decals.TriangleCount() > 0;
			Emit(MoveTemp(Drawn.Solid), Drawn.SolidMaterials, UDreamCitySurfacesSettings::SurfacesPin);
			Emit(MoveTemp(Drawn.Decals), Drawn.DecalMaterials, UDreamCitySurfacesSettings::DecalsPin);
			if (bDecals && !Context->bDecalsWired)
			{
				PCGE_LOG(Warning, GraphAndLog, LOCTEXT("DecalsNotWired", "The city's paint is on the Decals pin, which leads nowhere: nothing draws it. Wire it to Spawn Decals."));
			}
			return true;
		}

		/** Loading the city's asset and its materials happens on the game thread; the rest on any. */
		virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override
		{
			return !Context || Context->CurrentPhase == EPCGExecutionPhase::PrepareData;
		}

		/** What it gives depends on the city's asset, which a bake changes under the same path. */
		virtual bool IsCacheable(const UPCGSettings* InSettings) const override
		{
			return false;
		}
	};
}

namespace DreamCity
{
	TArray<FDreamCitySurfaceMesh> SurfacesInBounds(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox& Bounds, const TFunctionRef<bool(EDreamCitySurfaceKind)> Leave)
	{
		const bool bEverywhere = !Bounds.IsValid || Bounds.GetSize().X <= 0 || Bounds.GetSize().Y <= 0;
		TArray<FDreamCitySurfaceMesh> Taken;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			if (Leave(Surface.Kind))
			{
				continue;
			}
			FDreamCitySurfaceMesh Piece;
			Piece.Kind = Surface.Kind;
			Piece.Material = Surface.Material;
			Piece.bLetters = Surface.bLetters;
			Piece.ExtraUVChannels = Surface.ExtraUVChannels;
			TMap<int32, int32> Remap;
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector3f Middle = (Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0f;
				if (!bEverywhere && !(Middle.X >= Bounds.Min.X && Middle.X < Bounds.Max.X && Middle.Y >= Bounds.Min.Y && Middle.Y < Bounds.Max.Y))
				{
					continue;
				}
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const int32 Vertex = Surface.Indices[Index + Corner];
					int32* Mapped = Remap.Find(Vertex);
					if (!Mapped)
					{
						Piece.Positions.Add(Surface.Positions[Vertex]);
						Piece.UVs.Add(Surface.UVs.IsValidIndex(Vertex) ? Surface.UVs[Vertex] : FVector2f::ZeroVector);
						if (!Surface.Normals.IsEmpty())
						{
							Piece.Normals.Add(Surface.Normals[Vertex]);
						}
						if (!Surface.Tangents.IsEmpty())
						{
							Piece.Tangents.Add(Surface.Tangents[Vertex]);
						}
						if (!Surface.Colors.IsEmpty())
						{
							Piece.Colors.Add(Surface.Colors[Vertex]);
						}
						if (!Surface.ExtraUVs.IsEmpty())
						{
							Piece.ExtraUVs.Append(Surface.ExtraUVs.GetData() + Vertex * Surface.ExtraUVChannels, Surface.ExtraUVChannels);
						}
						Mapped = &Remap.Add(Vertex, Piece.Positions.Num() - 1);
					}
					Piece.Indices.Add(*Mapped);
				}
			}
			if (!Piece.Indices.IsEmpty())
			{
				Taken.Add(MoveTemp(Piece));
			}
		}
		return Taken;
	}
}

#if WITH_EDITOR
FText UDreamCitySurfacesSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "City Surfaces");
}

FText UDreamCitySurfacesSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "A Dream City's streets and ground out of its asset -- every surface the bake drew but the buildings' -- those in the bounds the graph runs in: what is solid on Surfaces, as a dynamic mesh for Spawn Dynamic Mesh to draw; the streets' paint on Decals, for Spawn Decals.");
}
#endif

TArray<FPCGPinProperties> UDreamCitySurfacesSettings::InputPinProperties() const
{
	return {};
}

TArray<FPCGPinProperties> UDreamCitySurfacesSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(SurfacesPin, EPCGDataType::DynamicMesh);
	Pins.Emplace(DecalsPin, EPCGDataType::DynamicMesh);
	return Pins;
}

FPCGElementPtr UDreamCitySurfacesSettings::CreateElement() const
{
	return MakeShared<DreamCityCitySurfacesPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
