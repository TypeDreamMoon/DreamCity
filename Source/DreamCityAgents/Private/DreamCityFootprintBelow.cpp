// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFootprintBelow.h"

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "UObject/ObjectKey.h"

namespace DreamCityFootprintBelowPrivate
{
	/** What a mesh is made of, as its ground is read from it, in its own frame: its simple shapes' boxes; else, of one with
	 *  none, its vertices -- at most MaxPoints of them, evenly through them -- where they can be read; and its bounds. */
	struct FMeshParts
	{
		TArray<FBox> Shapes;
		TArray<FVector3f> Points;
		FBox Bounds = FBox(ForceInit);
	};

	constexpr int32 MaxPoints = 16384;

	FMeshParts PartsOf(const UStaticMesh& Mesh)
	{
		FMeshParts Parts;
		Parts.Bounds = Mesh.GetBoundingBox();
		if (const UBodySetup* Body = Mesh.GetBodySetup())
		{
			const FKAggregateGeom& Geom = Body->AggGeom;
			for (const FKBoxElem& Each : Geom.BoxElems)
			{
				Parts.Shapes.Add(Each.CalcAABB(FTransform::Identity, 1.0f));
			}
			for (const FKSphereElem& Each : Geom.SphereElems)
			{
				Parts.Shapes.Add(Each.CalcAABB(FTransform::Identity, 1.0f));
			}
			for (const FKSphylElem& Each : Geom.SphylElems)
			{
				Parts.Shapes.Add(Each.CalcAABB(FTransform::Identity, 1.0f));
			}
			for (const FKConvexElem& Each : Geom.ConvexElems)
			{
				Parts.Shapes.Add(Each.CalcAABB(FTransform::Identity, FVector::OneVector));
			}
			for (const FKTaperedCapsuleElem& Each : Geom.TaperedCapsuleElems)
			{
				Parts.Shapes.Add(Each.CalcAABB(FTransform::Identity, 1.0f));
			}
		}
		if (!Parts.Shapes.IsEmpty())
		{
			return Parts;
		}
		// No shapes: its first level of detail's vertices, where the mesh keeps them where they can be read.
		const FStaticMeshRenderData* Render = Mesh.GetRenderData();
		if (Render && !Render->LODResources.IsEmpty())
		{
			const FPositionVertexBuffer& Positions = Render->LODResources[0].VertexBuffers.PositionVertexBuffer;
			const int32 Count = static_cast<int32>(Positions.GetNumVertices());
			if (Count > 0 && Positions.GetVertexData())
			{
				const int32 Stride = FMath::Max(1, FMath::DivideAndRoundUp(Count, MaxPoints));
				Parts.Points.Reserve(Count / Stride + 1);
				for (int32 Index = 0; Index < Count; Index += Stride)
				{
					Parts.Points.Add(Positions.VertexPosition(Index));
				}
			}
		}
		return Parts;
	}

	/** Each mesh's parts, read the first time it is asked after. */
	TMap<FObjectKey, FMeshParts>& KeptParts()
	{
		static TMap<FObjectKey, FMeshParts> Parts;
		return Parts;
	}
}

namespace DreamCity::Agents
{
	void FootprintBelow(const UStaticMesh& Mesh, const FTransform& Where, const double Height, TArray<FBox>& Out)
	{
		check(IsInGameThread());
		using namespace DreamCityFootprintBelowPrivate;
		const FObjectKey Key(&Mesh);
		const FMeshParts* Parts = KeptParts().Find(Key);
		if (!Parts)
		{
			Parts = &KeptParts().Add(Key, PartsOf(Mesh));
		}
		const auto Under = [](const FBox& Part, const double Top) { return FBox(Part.Min, FVector(Part.Max.X, Part.Max.Y, FMath::Min(Part.Max.Z, Top))); };

		// Its shapes where it stands, each that reaches down under Height over the lowest of them.
		if (!Parts->Shapes.IsEmpty())
		{
			TArray<FBox, TInlineAllocator<8>> Placed;
			double Lowest = TNumericLimits<double>::Max();
			for (const FBox& Shape : Parts->Shapes)
			{
				const FBox& Each = Placed.Add_GetRef(Shape.TransformBy(Where));
				Lowest = FMath::Min(Lowest, Each.Min.Z);
			}
			const double Top = Lowest + Height;
			for (const FBox& Each : Placed)
			{
				if (Each.Min.Z <= Top)
				{
					Out.Add(Under(Each, Top));
				}
			}
			return;
		}
		// Its vertices where it stands, those under Height over the lowest of them.
		if (!Parts->Points.IsEmpty())
		{
			TArray<FVector, TInlineAllocator<64>> Placed;
			Placed.Reserve(Parts->Points.Num());
			double Lowest = TNumericLimits<double>::Max();
			for (const FVector3f& Point : Parts->Points)
			{
				const FVector& Each = Placed.Add_GetRef(Where.TransformPosition(FVector(Point)));
				Lowest = FMath::Min(Lowest, Each.Z);
			}
			const double Top = Lowest + Height;
			FBox Box(ForceInit);
			for (const FVector& Each : Placed)
			{
				if (Each.Z <= Top)
				{
					Box += Each;
				}
			}
			if (Box.IsValid)
			{
				Out.Add(Box);
			}
			return;
		}
		// Neither: its bounds, as high.
		const FBox Bounds = Parts->Bounds.TransformBy(Where);
		if (Bounds.IsValid)
		{
			Out.Add(Under(Bounds, Bounds.Min.Z + Height));
		}
	}
}
