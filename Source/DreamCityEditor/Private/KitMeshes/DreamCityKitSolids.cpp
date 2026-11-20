// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityKitSolids.h"

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

namespace DreamCity::KitMeshes
{
	TArray<FBox> SolidsOf(const FMeshDescription& Description)
	{
		const TVertexAttributesConstRef<FVector3f> Positions = FStaticMeshConstAttributes(Description).GetVertexPositions();
		double Foot = TNumericLimits<double>::Max();
		double Top = TNumericLimits<double>::Lowest();
		for (const FVertexID Vertex : Description.Vertices().GetElementIDs())
		{
			Foot = FMath::Min(Foot, static_cast<double>(Positions[Vertex].Z));
			Top = FMath::Max(Top, static_cast<double>(Positions[Vertex].Z));
		}
		if (Foot > Top)
		{
			return {};
		}
		const int32 Storeys = FMath::Max(FMath::CeilToInt32((Top - Foot) / SolidStorey), 1);
		TArray<FBox> Storey;
		Storey.Init(FBox(ForceInit), Storeys);
		TArray<FVector, TInlineAllocator<8>> Face;
		TArray<FVector, TInlineAllocator<8>> Cut;
		// A face cut to what of it lies above Height (bAbove), or below it.
		const auto CutAt = [](const TArray<FVector, TInlineAllocator<8>>& In, TArray<FVector, TInlineAllocator<8>>& Out, const double Height, const bool bAbove)
		{
			Out.Reset();
			for (int32 Index = 0; Index < In.Num(); ++Index)
			{
				const FVector& From = In[Index];
				const FVector& To = In[(Index + 1) % In.Num()];
				const bool bFromIn = bAbove ? From.Z >= Height : From.Z <= Height;
				const bool bToIn = bAbove ? To.Z >= Height : To.Z <= Height;
				if (bFromIn)
				{
					Out.Add(From);
				}
				if (bFromIn != bToIn)
				{
					Out.Add(FMath::Lerp(From, To, (Height - From.Z) / (To.Z - From.Z)));
				}
			}
		};
		for (const FTriangleID Triangle : Description.Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> Corners = Description.GetTriangleVertices(Triangle);
			FVector Corner[3];
			double Low = TNumericLimits<double>::Max();
			double High = TNumericLimits<double>::Lowest();
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Corner[Index] = FVector(Positions[Corners[Index]]);
				Low = FMath::Min(Low, Corner[Index].Z);
				High = FMath::Max(High, Corner[Index].Z);
			}
			const int32 First = FMath::Clamp(FMath::FloorToInt32((Low - Foot) / SolidStorey), 0, Storeys - 1);
			const int32 Last = FMath::Clamp(FMath::FloorToInt32((High - Foot) / SolidStorey), 0, Storeys - 1);
			for (int32 Level = First; Level <= Last; ++Level)
			{
				Face = { Corner[0], Corner[1], Corner[2] };
				CutAt(Face, Cut, Foot + SolidStorey * Level, true);
				Face = Cut;
				if (Level < Storeys - 1)
				{
					CutAt(Face, Cut, Foot + SolidStorey * (Level + 1), false);
					Face = Cut;
				}
				for (const FVector& Point : Face)
				{
					Storey[Level] += Point;
				}
			}
		}
		TArray<FBox> Solids;
		for (int32 Level = 0; Level < Storeys; ++Level)
		{
			const FBox& Box = Storey[Level];
			if (!Box.IsValid)
			{
				continue;
			}
			const bool bAlike = !Solids.IsEmpty() && Level > 0 && Storey[Level - 1].IsValid
				&& FMath::Abs(Solids.Last().Min.X - Box.Min.X) <= SolidAlike && FMath::Abs(Solids.Last().Max.X - Box.Max.X) <= SolidAlike
				&& FMath::Abs(Solids.Last().Min.Y - Box.Min.Y) <= SolidAlike && FMath::Abs(Solids.Last().Max.Y - Box.Max.Y) <= SolidAlike;
			if (bAlike)
			{
				Solids.Last().Max.Z = FMath::Max(Solids.Last().Max.Z, Box.Max.Z);
			}
			else
			{
				Solids.Add(Box);
			}
		}
		return Solids;
	}

	void AddSolids(UBodySetup& Body, const TConstArrayView<FBox> Solids)
	{
		Body.CollisionTraceFlag = CTF_UseSimpleAsComplex;
		for (const FBox& Solid : Solids)
		{
			const FVector Extent = Solid.GetSize();
			FKBoxElem Box(static_cast<float>(Extent.X), static_cast<float>(Extent.Y), static_cast<float>(Extent.Z));
			Box.Center = Solid.GetCenter();
			Body.AggGeom.BoxElems.Add(Box);
		}
	}

	bool CollideAsSolids(UStaticMesh& Mesh)
	{
		const FMeshDescription* Description = Mesh.GetMeshDescription(0);
		const TArray<FBox> Solids = Description ? SolidsOf(*Description) : TArray<FBox>();
		if (Solids.IsEmpty())
		{
			return false;
		}
		Mesh.CreateBodySetup();
		UBodySetup* Body = Mesh.GetBodySetup();
		Body->Modify();
		Body->RemoveSimpleCollision();
		AddSolids(*Body, Solids);
		Body->InvalidatePhysicsData();
		Body->CreatePhysicsMeshes();
		Mesh.MarkPackageDirty();
		return true;
	}
}
