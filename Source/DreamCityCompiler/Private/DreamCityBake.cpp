// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"

namespace DreamCity::Project
{
	void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists, const UDreamCityOverrides* Overrides)
	{
		const FDreamCityLayout& Layout = Built.Layout;
		Out.City = City.Definition.City;
		Out.Network = Layout.Network;
		Out.Blocks = Layout.Blocks;
		Out.Lots = Layout.Lots;
		Out.Sources = City.Sources;
		Out.LevelPaths = City.LevelPaths;
		const TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides ? Overrides->LotsById() : TMap<FDreamCityId, const FDreamCityLotOverride*>();
		const TMap<FDreamCityId, const FDreamCityInstanceOverride*> InstanceOverrides = Overrides ? Overrides->InstancesById() : TMap<FDreamCityId, const FDreamCityInstanceOverride*>();

		// The ground and the streets.
		Out.Surfaces.Reset();
		Out.Instances.Reset();
		Out.StreetPieces.Reset();
		Out.Detached.Reset();
		DreamCity::BakeStreets(Layout, Out.Surfaces);
		// A kind the city gives a material of its own: its texture coordinates, drawn in metres, in repeats of the
		// material's tile.
		for (FDreamCitySurfaceMesh& Surface : Out.Surfaces)
		{
			const FName Kind(StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)));
			if (const FDreamCityStreetMaterial* Street = City.Definition.StreetMaterials.Find(Kind))
			{
				Surface.Material = Street->Material;
				for (FVector2f& UV : Surface.UVs)
				{
					UV *= static_cast<float>(100.0 / Street->Tile);
				}
			}
		}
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
		FDreamCityBuildingTarget Whole(Out.Surfaces, Out.Instances);
		TArray<FDreamCityBuildingTarget> Apart;
		for (FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Apart.Emplace(Detached.Surfaces, Detached.Instances);
		}

		// The kit pieces: a mesh turned into its scope's axes, or a box the size of its slot, then moved by hand.
		TMap<FString, bool> Known;
		const auto Exists = [&Known, &MeshExists](const FString& Mesh)
		{
			bool* Found = Known.Find(Mesh);
			return Found ? *Found : Known.Add(Mesh, MeshExists(Mesh));
		};
		const auto OverrideOf = [&InstanceOverrides](const FDreamCityId& Instance)
		{
			const FDreamCityInstanceOverride* const* Found = InstanceOverrides.Find(Instance);
			return Found ? *Found : nullptr;
		};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			FDreamCityBuildingTarget& Target = TargetOf[Index] == INDEX_NONE ? Whole : Apart[TargetOf[Index]];
			for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
			{
				Target.AddPolygon(Polygon);
			}
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lot.Grammar);
			const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
			for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Built.Buildings[Index].Instances, Kit, OverrideOf, Exists))
			{
				// Built offline, a piece at a tiling's edge is cut out of its mesh; one whose mesh has no source to cut
				// is laid whole.
				if (!Piece.Clip.IsEmpty() && CutPiece(Piece, Target))
				{
					continue;
				}
				// One bent along a curve is made of triangles; one whose mesh has no source to bend is laid on its chord.
				if (!Piece.Curve.IsEmpty() && DeformPiece(Piece, Target))
				{
					continue;
				}
				Target.AddPiece(Piece, Lot.Id);
			}
		}

		// What the street profiles placed along the roads, placed as the lots' pieces are and gathered apart from them,
		// each under its road; hands do not change them. A piece bent along its road is surface, which goes in with the
		// city's.
		TArray<FDreamCitySurfaceMesh> StreetSurfaces;
		FDreamCityBuildingTarget Streets(StreetSurfaces, Out.StreetPieces);
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			const FDreamCityGrammarIR* Profile = City.Grammars.Find(Street.Profile);
			const FDreamCityKit* Kit = Profile ? City.Kits.Find(Profile->Kit) : nullptr;
			const FDreamCityId& Road = Layout.Network.SubEdges[Street.SubEdge].Id;
			for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Street.Output.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists))
			{
				if (!Piece.Curve.IsEmpty() && DeformPiece(Piece, Streets))
				{
					continue;
				}
				Streets.AddPiece(Piece, Road);
			}
		}
		Out.Surfaces.Append(MoveTemp(StreetSurfaces));

		// What growing the lots again needs: the grammars and kits, the pieces hands changed, the meshes not found. The
		// street profiles, whose pieces are baked, and the kits only they name stay out.
		Out.Expansion = FDreamCityExpansion();
		TSet<FString> Named;
		TSet<FString> NamedByProfiles;
		for (const TPair<FName, FDreamCityGrammarIR>& Grammar : City.Grammars)
		{
			(Grammar.Value.bProfile ? NamedByProfiles : Named).Add(Grammar.Value.Kit.ToLower());
			if (!Grammar.Value.bProfile)
			{
				Out.Expansion.Grammars.Add(Grammar.Value);
			}
		}
		for (const TPair<FString, FDreamCityKit>& Kit : City.Kits)
		{
			const FString Name = Kit.Key.ToLower();
			if (Named.Contains(Name) || !NamedByProfiles.Contains(Name))
			{
				Out.Expansion.Kits.Add(Kit.Value);
			}
		}
		for (const TPair<FDreamCityId, const FDreamCityInstanceOverride*>& Piece : InstanceOverrides)
		{
			Out.Expansion.Pieces.Add(*Piece.Value);
		}
		for (const TPair<FString, bool>& Mesh : Known)
		{
			if (!Mesh.Value)
			{
				Out.Expansion.MissingMeshes.Add(Mesh.Key);
			}
		}
		Out.Expansion.Sort();
		Out.RebuildRuntimeAssets();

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
		Reach({}, Out.StreetPieces);
		for (const FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Reach(Detached.Surfaces, Detached.Instances);
		}
		++Out.Revision;
	}
}
