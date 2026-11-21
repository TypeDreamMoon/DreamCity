// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCollision.h"

#include "DreamCityData.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace DreamCityCollisionPrivate
{
	/** A convex shape's volume: its hull's, from its triangles where it keeps them, else from those of the engine's hull; zero
	 *  where neither is there. */
	double VolumeOf(const FKConvexElem& Convex)
	{
		const TArray<FVector>& Vertices = Convex.VertexData;
		TArray<int32> Made;
		if (Convex.IndexData.Num() < 12 && Convex.GetChaosConvexMesh())
		{
			Made = Convex.GetChaosConvexIndices();
		}
		const TArray<int32>& Indices = Made.IsEmpty() ? Convex.IndexData : Made;
		if (Indices.Num() >= 12 && Indices.Num() % 3 == 0)
		{
			// Each triangle and the origin a tetrahedron, signed: their sum is the hull's, whichever way its triangles wind.
			double Sum = 0.0;
			for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
			{
				if (!Vertices.IsValidIndex(Indices[Index]) || !Vertices.IsValidIndex(Indices[Index + 1]) || !Vertices.IsValidIndex(Indices[Index + 2]))
				{
					return 0.0;
				}
				Sum += FVector::DotProduct(Vertices[Indices[Index]], FVector::CrossProduct(Vertices[Indices[Index + 1]], Vertices[Indices[Index + 2]]));
			}
			return FMath::Abs(Sum) / 6.0;
		}
		return 0.0;
	}
}

namespace DreamCity::Collision
{
	using namespace DreamCityCollisionPrivate;

	EDreamCityCollision ModeOf(const FDreamCityInstanceGroup& Group, const bool bStreet, const bool bMoves)
	{
		if (Group.bDecal)
		{
			return EDreamCityCollision::None;
		}
		if (bMoves)
		{
			return EDreamCityCollision::Own;
		}
		if (Group.Collision != EDreamCityCollision::Unsaid)
		{
			return Group.Collision;
		}
		if (bStreet || Group.Shown != EDreamCityShown::Always)
		{
			return EDreamCityCollision::Own;
		}
		return EDreamCityCollision::Merged;
	}

	EDreamCityCollision AsMergeable(const EDreamCityCollision Mode, const EDreamCityMergeable Mergeable)
	{
		if (Mode != EDreamCityCollision::Merged)
		{
			return Mode;
		}
		switch (Mergeable)
		{
		case EDreamCityMergeable::Yes:
			return EDreamCityCollision::Merged;
		case EDreamCityMergeable::Nothing:
			return EDreamCityCollision::None;
		default:
			return EDreamCityCollision::Own;
		}
	}

	FDreamCityMeshShapes ShapesOf(const FKAggregateGeom& Geometry, const bool bTriangles, UPhysicalMaterial* Material)
	{
		FDreamCityMeshShapes Out;
		Out.Material = Material;
		if (bTriangles)
		{
			Out.Mergeable = EDreamCityMergeable::Triangles;
			return Out;
		}
		Out.Shapes.SphereElems = Geometry.SphereElems;
		Out.Shapes.BoxElems = Geometry.BoxElems;
		Out.Shapes.SphylElems = Geometry.SphylElems;
		// A tapered capsule as the box round it, along its Z as a capsule is.
		for (const FKTaperedCapsuleElem& Tapered : Geometry.TaperedCapsuleElems)
		{
			const float Radius = FMath::Max(Tapered.Radius0, Tapered.Radius1);
			FKBoxElem Box(2.0f * Radius, 2.0f * Radius, Tapered.Length + Tapered.Radius0 + Tapered.Radius1);
			Box.Center = Tapered.Center;
			Box.Rotation = Tapered.Rotation;
			Out.Shapes.BoxElems.Add(Box);
		}
		for (const FKConvexElem& Convex : Geometry.ConvexElems)
		{
			const FBox Bounds = Convex.ElemBox;
			if (!Bounds.IsValid || Bounds.GetVolume() <= UE_SMALL_NUMBER)
			{
				continue;
			}
			if (VolumeOf(Convex) < LeastConvexFill * Bounds.GetVolume())
			{
				Out.Shapes = FKAggregateGeom();
				Out.Mergeable = EDreamCityMergeable::Hollow;
				return Out;
			}
			const FTransform At = FTransform(Bounds.GetCenter()) * Convex.GetTransform();
			FKBoxElem Box(static_cast<float>(Bounds.GetSize().X), static_cast<float>(Bounds.GetSize().Y), static_cast<float>(Bounds.GetSize().Z));
			Box.Center = At.GetLocation();
			Box.Rotation = At.Rotator();
			Out.Shapes.BoxElems.Add(Box);
		}
		Out.Mergeable = Out.Shapes.GetElementCount() > 0 ? EDreamCityMergeable::Yes : EDreamCityMergeable::Nothing;
		return Out;
	}

	FDreamCityMeshShapes ShapesOf(const UStaticMesh& Mesh)
	{
		const UBodySetup* Body = Mesh.GetBodySetup();
		if (!Body)
		{
			return FDreamCityMeshShapes();
		}
		return ShapesOf(Body->AggGeom, Body->GetCollisionTraceFlag() == CTF_UseComplexAsSimple, Body->PhysMaterial);
	}
}
