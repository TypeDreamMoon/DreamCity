// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZoneShade.h"

#include "CompGeom/PolygonTriangulation.h"
#include "DynamicMeshBuilder.h"
#include "Engine/Engine.h"
#include "IndexTypes.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "VectorTypes.h"

#if WITH_EDITOR
namespace DreamCityZoneShadePrivate
{
	/** The fill, drawn as a dynamic mesh of the debug material tinted by the zone's colour: translucent through its alpha. */
	class FZoneShadeProxy final : public FPrimitiveSceneProxy
	{
	public:
		FZoneShadeProxy(const UDreamCityZoneShadeComponent* Component)
			: FPrimitiveSceneProxy(Component)
			, Vertices(Component->GetVertices())
			, Indices(Component->GetIndices())
			, Colour(Component->GetColour())
		{
			bWillEverBeLit = false;
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			if (Vertices.IsEmpty() || Indices.IsEmpty() || !GEngine || !GEngine->DebugMeshMaterial)
			{
				return;
			}
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (!(VisibilityMap & (1 << ViewIndex)))
				{
					continue;
				}
				FDynamicMeshBuilder Builder(Views[ViewIndex]->GetFeatureLevel());
				for (const FVector& Vertex : Vertices)
				{
					Builder.AddVertex(FDynamicMeshVertex(FVector3f(Vertex)));
				}
				for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
				{
					Builder.AddTriangle(Indices[Index], Indices[Index + 1], Indices[Index + 2]);
				}
				const FMaterialRenderProxy* Material = &Collector.AllocateOneFrameResource<FColoredMaterialRenderProxy>(GEngine->DebugMeshMaterial->GetRenderProxy(), Colour);
				// Seen from above or below alike.
				Builder.GetMesh(GetLocalToWorld(), Material, SDPG_World, true, false, ViewIndex, Collector);
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bDynamicRelevance = true;
			Result.bShadowRelevance = false;
			// The fill is translucent by its colour's alpha, whatever the debug material is.
			Result.bSeparateTranslucency = Result.bNormalTranslucency = IsShown(View);
			Result.bEditorPrimitiveRelevance = UseEditorCompositing(View);
			return Result;
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize();
		}

		uint32 GetAllocatedSize() const
		{
			return FPrimitiveSceneProxy::GetAllocatedSize() + Vertices.GetAllocatedSize() + Indices.GetAllocatedSize();
		}

	private:
		TArray<FVector> Vertices;
		TArray<int32> Indices;
		FLinearColor Colour;
	};
}
#endif

UDreamCityZoneShadeComponent::UDreamCityZoneShadeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCastShadow(false);
	bSelectable = false;
	bUseAsOccluder = false;
	bIsEditorOnly = true;
	SetHiddenInGame(true);
}

void UDreamCityZoneShadeComponent::SetShape(const TArray<FVector2D>& Ring, const double Height, const FLinearColor& InColour)
{
	Vertices.Reset();
	Indices.Reset();
	Colour = InColour;
	if (Ring.Num() >= 3)
	{
		TArray<FVector2D> Flat;
		Flat.Reserve(Ring.Num());
		const FTransform ToLocal = GetComponentTransform().Inverse();
		for (const FVector2D& Point : Ring)
		{
			Flat.Add(Point);
			Vertices.Add(ToLocal.TransformPosition(FVector(Point, Height)));
		}
		TArray<UE::Geometry::FIndex3i> Triangles;
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			Indices.Add(Triangle.A);
			Indices.Add(Triangle.B);
			Indices.Add(Triangle.C);
		}
	}
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* UDreamCityZoneShadeComponent::CreateSceneProxy()
{
#if WITH_EDITOR
	return Vertices.IsEmpty() ? nullptr : new DreamCityZoneShadePrivate::FZoneShadeProxy(this);
#else
	return nullptr;
#endif
}

FBoxSphereBounds UDreamCityZoneShadeComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	if (Vertices.IsEmpty())
	{
		return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0);
	}
	return FBoxSphereBounds(FBox(Vertices).TransformBy(LocalToWorld));
}
