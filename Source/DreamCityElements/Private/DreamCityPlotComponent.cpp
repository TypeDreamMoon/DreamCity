// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlotComponent.h"

#include "DebugRenderSceneProxy.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityPlotActor.h"
#include "DynamicMeshBuilder.h"
#include "SceneView.h"

namespace DreamCityPlotComponentPrivate
{
	// Muted: ochre for a plot drawn, the ground kept round it a shade darker.
	const FColor OutlineColour(212, 178, 110);
	const FColor SetbackColour(142, 120, 80);
	const FColor FillColour(212, 178, 110, 34);
	const FColor LabelColour(236, 226, 204);

	/** How far above the ground it lies, so that neither the outline nor the fill sinks into it, cm. */
	constexpr double Lift = 20.0;

	/** How high above the footprint the label floats, cm. */
	constexpr double LabelHeight = 250.0;

	class FPlotSceneProxy final : public FDebugRenderSceneProxy
	{
	public:
		explicit FPlotSceneProxy(const UDreamCityPlotComponent* Component)
			: FDebugRenderSceneProxy(Component)
		{
			// The label is drawn by the debug service of the editor's viewports, whose flag it is.
			ViewFlagName = TEXT("Editor");
			ViewFlagIndex = static_cast<uint32>(FEngineShowFlags::FindIndexByName(*ViewFlagName));
			TextWithoutShadowDistance = 1.0e7f;
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = View->Family->EngineShowFlags.GetSingleFlag(ViewFlagIndex) && IsShown(View);
			Result.bDynamicRelevance = true;
			Result.bSeparateTranslucency = Result.bNormalTranslucency = true;
			return Result;
		}

		/** The ring as lines at Z. */
		void AddRing(TConstArrayView<FVector2D> Ring, const double Z, const FColor& Colour, const float Thickness)
		{
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
				Lines.Emplace(FVector(A.X, A.Y, Z), FVector(B.X, B.Y, Z), Colour, Thickness);
			}
		}

		/** The ring as a translucent face, up. */
		void AddFill(TConstArrayView<FVector2D> Ring, const double Z, const FColor& Colour)
		{
			TArray<FVector> Points;
			for (const FVector2D& Point : Ring)
			{
				Points.Emplace(Point.X, Point.Y, Z);
			}
			FDreamCitySurfaceMesh Face;
			Face.AddPolygon(Points, FVector::UpVector);
			if (Face.Indices.IsEmpty())
			{
				return;
			}
			FMesh& Mesh = Meshes.AddDefaulted_GetRef();
			Mesh.Color = Colour;
			for (const FVector3f& Position : Face.Positions)
			{
				Mesh.Vertices.Emplace(Position);
				Mesh.Box += FVector(Position);
			}
			for (const int32 Index : Face.Indices)
			{
				Mesh.Indices.Add(static_cast<uint32>(Index));
			}
		}
	};
}

UDreamCityPlotComponent::UDreamCityPlotComponent()
{
	// A plot's drawing is for the person placing it: never part of the game. Clicking it selects the plot.
	bIsEditorOnly = true;
	bHiddenInGame = true;
	SetGenerateOverlapEvents(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimaryComponentTick.bCanEverTick = false;
}

void UDreamCityPlotComponent::Refresh()
{
	UpdateBounds();
	MarkRenderStateDirty();
}

FBoxSphereBounds UDreamCityPlotComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	const ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(GetOwner());
	if (!Plot)
	{
		return Super::CalcBounds(LocalToWorld);
	}
	double BaseZ = 0.0;
	const TArray<FVector2D> Ring = Plot->GetFootprint(BaseZ);
	if (Ring.IsEmpty())
	{
		return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector(100.0), 100.0);
	}
	FBox Box(ForceInit);
	for (const FVector2D& Point : Ring)
	{
		Box += FVector(Point.X, Point.Y, BaseZ);
	}
	return FBoxSphereBounds(Box.ExpandBy(FVector(Plot->Setback + 100.0, Plot->Setback + 100.0, DreamCityPlotComponentPrivate::LabelHeight + 100.0)));
}

FDebugRenderSceneProxy* UDreamCityPlotComponent::CreateDebugSceneProxy()
{
	using namespace DreamCityPlotComponentPrivate;
	const ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(GetOwner());
	if (!Plot)
	{
		return nullptr;
	}
	double BaseZ = 0.0;
	const TArray<FVector2D> Ring = Plot->GetFootprint(BaseZ);
	if (Ring.Num() < 3)
	{
		return nullptr;
	}
	FPlotSceneProxy* Proxy = new FPlotSceneProxy(this);
	const double Z = BaseZ + Lift;
	Proxy->AddRing(Ring, Z, OutlineColour, 3.0f);
	Proxy->AddFill(Ring, Z, FillColour);
	if (Plot->Setback > 0.0)
	{
		for (const DreamCityGeometry::FPolygon& Grown : DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Ring) }, Plot->Setback))
		{
			Proxy->AddRing(Grown.GetOuter().GetVertices(), Z, SetbackColour, 1.0f);
		}
	}
	const FVector2D Middle = DreamCityGeometry::Centroid(Ring);
	Proxy->Texts.Emplace(Plot->GetCaption(), FVector(Middle.X, Middle.Y, BaseZ + LabelHeight), FLinearColor(LabelColour));
	return Proxy;
}
