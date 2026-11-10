// Copyright DreamMoon. All Rights Reserved.

#include "Async/ParallelFor.h"
#include "DreamCityArrows.h"
#include "DreamCityBakeCache.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDirections.h"
#include "DreamCityFingerprint.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLettering.h"
#include "DreamCityLines.h"
#include "DreamCityLog.h"
#include "DreamCityOverrides.h"
#include "DreamCityParks.h"
#include "DreamCityProject.h"
#include "DreamCityRoadPaint.h"
#include "DreamCitySkybridges.h"
#include "DreamCityTerrain.h"
#include "Algo/Reverse.h"
#include "Misc/ScopeExit.h"

namespace DreamCityBakePrivate
{
	/** What placing a kit's pieces reads of it: its slots, whole. */
	uint64 KitFingerprint(const FDreamCityKit& Kit)
	{
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Put(Kit.Slots.Num());
		for (FDreamCityKitSlot Slot : Kit.Slots)
		{
			Fingerprint.Put(FDreamCityKitSlot::StaticStruct(), &Slot);
		}
		return Fingerprint.Finish();
	}

	/**
	 * Everything baking one lot reads: its polygons and the pieces its grammar placed -- the fields the bake gathers them
	 * by, and no others -- the slots of the kit that places them, its signs and the words they are written with, and what
	 * hands changed in those pieces. A field the bake starts to read has to go in here too.
	 */
	uint64 LotFingerprint(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const uint64 Kit, const TMap<FDreamCityId, const FDreamCityInstanceOverride*>& InstanceOverrides,
		const TConstArrayView<FString> Words)
	{
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Reserve(Building.Instances.Num() * 160 + Building.Polygons.Num() * 160);
		Fingerprint.Put(Kit);
		int32 Signs = 0;
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::SignTag))
			{
				++Signs;
				Fingerprint.Put(Point.Transform);
				Fingerprint.Put(Point.Size);
				Fingerprint.Put(Point.Word);
				Fingerprint.Put(Point.Material);
			}
		}
		Fingerprint.Put(Signs);
		if (Signs > 0)
		{
			Fingerprint.Put(Lot.Seed);
			Fingerprint.Put(Words.Num());
			for (const FString& Word : Words)
			{
				Fingerprint.Put(Word);
			}
		}
		Fingerprint.Put(Building.Polygons.Num());
		for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
		{
			Fingerprint.Put(Polygon.Points);
			Fingerprint.Put(Polygon.Normal);
			Fingerprint.Put(Polygon.Material);
			Fingerprint.Put(Polygon.Mesh);
			Fingerprint.Put(Polygon.UAxis);
			Fingerprint.Put(Polygon.VAxis);
			Fingerprint.Put(Polygon.UVOrigin);
			Fingerprint.Put(Polygon.UVOffset);
		}
		Fingerprint.Put(Building.Instances.Num());
		TArray<int32> Handled;
		for (int32 Index = 0; Index < Building.Instances.Num(); ++Index)
		{
			const FDreamCityGrammarInstance& Instance = Building.Instances[Index];
			Fingerprint.Put(Instance.Slot);
			Fingerprint.Put(Instance.Asset);
			Fingerprint.Put(Instance.Transform);
			Fingerprint.Put(Instance.Instance);
			Fingerprint.Put(Instance.Materials);
			Fingerprint.Put(Instance.bTinted);
			Fingerprint.Put(Instance.Tint);
			Fingerprint.Put(Instance.Clip);
			// What bends its mesh, if anything: by what it is, not by where the table holds it.
			const bool bBent = Building.Deforms.IsValidIndex(Instance.Deform);
			Fingerprint.Put(bBent);
			if (bBent)
			{
				Fingerprint.Put(Building.Deforms[Instance.Deform].Straight);
				Fingerprint.Put(Building.Deforms[Instance.Deform].Curve);
			}
			if (!InstanceOverrides.IsEmpty() && InstanceOverrides.Contains(Instance.Instance))
			{
				Handled.Add(Index);
			}
		}
		// The hands on its pieces come last, so that a lot none of them touches has the same fingerprint whatever hands the
		// rest of the city has.
		Fingerprint.Put(Handled.Num());
		for (const int32 Index : Handled)
		{
			FDreamCityInstanceOverride Plain = *InstanceOverrides[Building.Instances[Index].Instance];
			Fingerprint.Put(Index);
			Fingerprint.Put(FDreamCityInstanceOverride::StaticStruct(), &Plain);
		}
		return Fingerprint.Finish();
	}

	/** The kit a lot's pieces are placed by: its grammar's. */
	const FDreamCityKit* KitOf(const FDreamCityCompiledCity& City, const FDreamCityLot& Lot)
	{
		const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lot.Grammar);
		return Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
	}

	/** One lot's polygons, then the words on its signs, written with Words, then its pieces, into Target; the triangles it
	 *  made pieces of into Made too, each by its piece, and the meshes it made them of into MadeOf. */
	void AddLot(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const FDreamCityKit* Kit, TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf,
		TFunctionRef<bool(const FString&)> Exists, FDreamCityBuildingTarget& Target, TArray<FDreamCityMadePiece>& Made, const TConstArrayView<FString> Words, FString& OutMissing,
		TArray<FString>* MadeOf = nullptr)
	{
		for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
		{
			Target.AddPolygon(Polygon);
		}
		Target.AddLetters(DreamCity::LetterSigns(Lot, Building.Points, Words, &OutMissing));
		for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Building.Instances, Kit, OverrideOf, Exists, Building.Deforms))
		{
			if (Piece.Clip.IsEmpty() && !Piece.Bend)
			{
				Target.AddPiece(Piece, Lot.Id);
				continue;
			}
			// Built offline, a piece at a tiling's edge is cut out of its mesh, and one bent along a curve is made of
			// triangles: gathered on their own, kept for growing the lot again, and then gathered here as they would have
			// been. One whose mesh has no source to cut or bend is laid whole, on its chord.
			FDreamCityMadePiece Triangles;
			Triangles.Instance = Piece.Instance;
			TArray<FDreamCityInstanceGroup> None;
			FDreamCityBuildingTarget Own(Triangles.Surfaces, None, Target.Kind);
			Own.KnownMaterials = Target.KnownMaterials;
			if ((!Piece.Clip.IsEmpty() && DreamCity::Project::CutPiece(Piece, Own)) || (Piece.Bend && DreamCity::Project::DeformPiece(Piece, Own)))
			{
				Target.bReadsAssets = true;
				Target.Append(Triangles.Surfaces, {});
				Made.Add(MoveTemp(Triangles));
				if (MadeOf)
				{
					MadeOf->AddUnique(Piece.Mesh);
				}
				continue;
			}
			Target.AddPiece(Piece, Lot.Id);
		}
	}

	/** Whether what a lot of the cache was baked in the light of is as it was: the meshes it asked about there or missing,
	 *  and the first materials of the meshes its polygons are drawn in. */
	/** A point a rule marked, as the city keeps it. */
	FDreamCityPoint PointOf(const FDreamCityGrammarPoint& Marked)
	{
		FDreamCityPoint Point;
		Point.Id = Marked.Instance;
		Point.Tags = Marked.Tags;
		Point.Location = Marked.Transform.GetLocation();
		Point.Forward = Marked.Transform.GetUnitAxis(EAxis::X);
		return Point;
	}

	/** A ring's middle: the mean of its points. */
	FVector2D OpenRingMiddle(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Ring.IsEmpty() ? Sum : Sum / Ring.Num();
	}

	/** Whether a point lies within a ring: even-odd. */
	bool OpenRingHas(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** A ring's area, cm2: above nought where it winds counter-clockwise. */
	double OpenRingArea(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}

	/**
	 * The ways into a lot that marked none: on open ground -- a park, a plaza, a square -- an entry in the middle of each street
	 * side; on a lot with a building, or for one, a door in the middle of its front, at the line its building stands back to.
	 */
	void MakeDoors(const FDreamCityLot& Lot, TArray<FDreamCityPoint>& Out)
	{
		const int32 Count = Lot.Polygon.Num();
		if (Count < 3 || Lot.Edges.Num() != Count)
		{
			return;
		}
		const bool bOpen = Lot.Use == TEXT("Park") || Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Square");
		if (!bOpen && Lot.Grammar.IsNone() && Lot.Use.IsNone())
		{
			return;
		}
		// An edge's middle and the way out of the lot there: the polygon winds counter-clockwise, so out is to the right.
		const auto Add = [&Lot, &Out](const int32 Edge, const FName Tag, const int32 Ordinal, const double Inward)
		{
			const FVector2D A = Lot.Polygon[Edge];
			const FVector2D B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
			const FVector2D Along = (B - A).GetSafeNormal();
			const FVector2D Outward(Along.Y, -Along.X);
			const FVector2D Middle = (A + B) * 0.5 - Outward * Inward;
			FDreamCityPoint& Point = Out.AddDefaulted_GetRef();
			Point.Id = DreamCity::Grammar::InstanceId(DreamCity::Grammar::ScopeId(Lot.Id, FString::Printf(TEXT("%s[%d]"), *Tag.ToString(), Ordinal)));
			Point.Tags = { Tag };
			Point.Location = FVector(Middle, Lot.BaseZ);
			Point.Forward = FVector(Outward, 0.0);
			Point.Lot = Lot.Id;
			Point.bMade = true;
		};
		if (bOpen)
		{
			int32 Ordinal = 0;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front)
				{
					Add(Edge, DreamCity::PointTags::Entry, Ordinal++, 0.0);
				}
			}
			return;
		}
		// The front anchor, Polygon[0], is a front where the lot has one; else the longest edge.
		int32 Front = 0;
		if (Lot.Edges[0].Category != EDreamCityEdgeCategory::Front)
		{
			double Longest = -1.0;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const double Length = FVector2D::Distance(Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Count]);
				if (Length > Longest)
				{
					Longest = Length;
					Front = Edge;
				}
			}
		}
		const double* Setback = Lot.Values.Find(DreamCity::LotValues::StreetSetback);
		Add(Front, DreamCity::PointTags::Door, 0, Setback ? FMath::Max(*Setback, 0.0) : 0.0);
	}

	bool AsBefore(const FDreamCityBakeCache::FLot& Entry, TFunctionRef<bool(const FString&)> Exists, TFunctionRef<const FString&(const FString&)> FirstMaterial,
		TFunctionRef<const FString&(const FString&)> SourceOf)
	{
		for (const TPair<FString, FString>& Mesh : Entry.Sources)
		{
			if (Mesh.Value.IsEmpty() || SourceOf(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		for (const TPair<FString, bool>& Mesh : Entry.Meshes)
		{
			if (Exists(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		for (const TPair<FString, FString>& Mesh : Entry.FirstMaterials)
		{
			if (FirstMaterial(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		return true;
	}

	/** What the bake was told of a mesh: whether it is there, and which lot asked last. */
	struct FMeshAnswer
	{
		bool bExists = false;
		int32 AskedBy = INDEX_NONE;
	};
}

namespace DreamCity::Project
{
	using namespace DreamCityBakePrivate;

	void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists, const UDreamCityOverrides* Overrides,
		FDreamCityBuildCache* Cache)
	{
		FDreamCityBakeCache* Baked = Cache ? &Cache->Baked : nullptr;
		// How long each part of the bake took, said once it is done.
		double Lapped = FPlatformTime::Seconds();
		const double BakeStarted = Lapped;
		FString Laps;
		const auto Lap = [&Lapped, &Laps](const TCHAR* Part)
		{
			const double Now = FPlatformTime::Seconds();
			Laps += FString::Printf(TEXT("%s%s %.2f"), Laps.IsEmpty() ? TEXT("") : TEXT(", "), Part, Now - Lapped);
			Lapped = Now;
		};
		if (Baked)
		{
			Baked->BeginBake();
		}
		ON_SCOPE_EXIT
		{
			if (Baked)
			{
				Baked->EndBake();
			}
		};
		// A mesh a piece is cut or bent from is read once for the bake, however many pieces name it.
		const DreamCityBakeSource::FScope Meshes;
		const FDreamCityLayout& Layout = Built.Layout;
		Out.City = City.Definition.City;
		Out.Network = Layout.Network;
		// What reads the streets without the sources needs what the roads took from their classes, and which side traffic
		// keeps to.
		Out.RoadClasses.Reset(City.Definition.Classes.Num());
		for (const FDreamCityRoadClass& Class : City.Definition.Classes)
		{
			FDreamCityBakedRoadClass& Kept = Out.RoadClasses.AddDefaulted_GetRef();
			Kept.Name = Class.Name;
			Kept.Width = Class.Width;
			Kept.Sidewalk = Class.Sidewalk;
			Kept.ForwardLanes = Class.Street.ForwardLanes;
			Kept.BackwardLanes = Class.Street.BackwardLanes;
			Kept.Median = Class.Street.Median;
			Kept.CornerRadius = Class.Street.CornerRadius;
			Kept.CrossingDepth = Class.Street.CrossingDepth;
			Kept.Rank = Class.Street.Rank;
			Kept.Parking = Class.Street.Parking;
			Kept.bControlled = Class.Street.bControlled;
			Kept.Speed = Class.Street.Speed;
			Kept.Control = Class.Street.Control;
		}
		Out.JunctionControls = Layout.JunctionControls;
		Out.bKeepRight = City.Definition.bKeepRight;
		Out.DistanceFields = City.Definition.DistanceFields;
		Out.SeedRoot = Layout.SeedRoot;
		Out.Traffic = Layout.Traffic;
		Out.Transit = Layout.Transit;
		Out.Blocks = Layout.Blocks;
		Out.Lots = Layout.Lots;
		Out.Sources = City.Sources;
		Out.LevelPaths = City.LevelPaths;
		Out.LevelFingerprint = City.LevelFingerprint;
		Out.Connections = Layout.Connections;
		Out.FilledStreets = Layout.Filled;
		Out.FilledAreas = Layout.FilledAreas;
		TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides ? Overrides->LotsById() : TMap<FDreamCityId, const FDreamCityLotOverride*>();
		TMap<FDreamCityId, const FDreamCityInstanceOverride*> InstanceOverrides = Overrides ? Overrides->InstancesById() : TMap<FDreamCityId, const FDreamCityInstanceOverride*>();
		// An override whose lot or piece is gone applies to the one it follows (FDreamCityBuiltCity::Followed) as that one's own:
		// a piece's under the identity it follows, so that growing the lot again at run time finds it.
		TArray<FDreamCityInstanceOverride> FollowingPieces;
		FollowingPieces.Reserve(Built.Followed.Num());
		for (const TPair<FDreamCityId, FDreamCityId>& Follows : Built.Followed)
		{
			if (const FDreamCityLotOverride* Lot = LotOverrides.FindRef(Follows.Key))
			{
				LotOverrides.Add(Follows.Value, Lot);
			}
			else if (const FDreamCityInstanceOverride* Piece = InstanceOverrides.FindRef(Follows.Key))
			{
				FDreamCityInstanceOverride& Following = FollowingPieces.Add_GetRef(*Piece);
				Following.Instance = Follows.Value;
				InstanceOverrides.Add(Follows.Value, &Following);
			}
		}
		Out.Followed = Built.Followed;

		// The ground and the streets.
		Out.Surfaces.Reset();
		Out.Instances.Reset();
		Out.StreetPieces.Reset();
		Out.Detached.Reset();
		Out.Cuts.Reset();
		Out.MadePieces.Reset();
		// No longer its buildings; their size is kept, for making them again.
		Out.FarCells.Reset();
		DreamCity::BakeStreets(Layout, Out.Surfaces, Baked, &Out.Cuts);
		Lap(TEXT("streets"));
		// A kind the city gives a material of its own: its texture coordinates, drawn in metres, in repeats of the
		// material's tile.
		const auto GiveCityMaterial = [&City](FDreamCitySurfaceMesh& Surface)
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
		};
		for (FDreamCitySurfaceMesh& Surface : Out.Surfaces)
		{
			GiveCityMaterial(Surface);
		}
		if (Built.bOnGround && !Built.Layout.Ground.IsSet())
		{
			// The ground the city stands on is its blocks' land; ground the .dct gives is drawn with the city.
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
		if (Baked)
		{
			Whole.ExpectedPieces = Baked->PiecesPerGroup;
		}
		TArray<FDreamCityBuildingTarget> Apart;
		for (FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Apart.Emplace(Detached.Surfaces, Detached.Instances);
		}

		// The kit pieces: a mesh turned into its scope's axes, or a box the size of its slot, then moved by hand. A lot made
		// for the cache notes the meshes it asks about, once each, to be taken again only while they are as they were.
		TMap<FString, FMeshAnswer> Known;
		TArray<TPair<FString, bool>>* Asking = nullptr;
		int32 AskedBy = INDEX_NONE;
		const auto Exists = [&Known, &MeshExists, &Asking, &AskedBy](const FString& Mesh)
		{
			FMeshAnswer* Found = Known.Find(Mesh);
			if (!Found)
			{
				Found = &Known.Add(Mesh, FMeshAnswer{ MeshExists(Mesh), INDEX_NONE });
			}
			if (Asking && Found->AskedBy != AskedBy)
			{
				Found->AskedBy = AskedBy;
				Asking->Emplace(Mesh, Found->bExists);
			}
			return Found->bExists;
		};
		const auto OverrideOf = [&InstanceOverrides](const FDreamCityId& Instance)
		{
			const FDreamCityInstanceOverride* const* Found = InstanceOverrides.Find(Instance);
			return Found ? *Found : nullptr;
		};
		// The material a polygon without one is drawn in, found once for every lot of the bake.
		TMap<FString, FString> FirstMaterials;
		const auto FirstMaterial = [&FirstMaterials](const FString& Mesh) -> const FString&
		{
			const FString* Found = FirstMaterials.Find(Mesh);
			return Found ? *Found : FirstMaterials.Add(Mesh, DreamCity::FirstMaterialOf(Mesh));
		};
		// What a mesh a piece is bent or cut from is, read once for every lot of the bake.
		TMap<FString, FString> Sources;
		const auto SourceOf = [&Sources](const FString& Mesh) -> const FString&
		{
			const FString* Found = Sources.Find(Mesh);
			return Found ? *Found : Sources.Add(Mesh, DreamCityBakeSource::SourceOf(Mesh));
		};

		TArray<const FDreamCityKit*> Kits;
		Kits.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Kits[Index] = KitOf(City, Layout.Lots[Index]);
		}
		// The words the signs are written with: the city's, and each district's that gives its own.
		TArray<FDreamCitySignWords> SignWords;
		if (!City.Definition.SignWords.IsEmpty())
		{
			SignWords.Add({ FDreamCityId(), City.Definition.SignWords });
		}
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			if (!District.SignWords.IsEmpty())
			{
				SignWords.Add({ DreamCity::DistrictId(Layout.City, District.Name), District.SignWords });
			}
		}
		const auto WordsOf = [&SignWords](const FDreamCityLot& Lot) { return DreamCity::SignWordsFor(SignWords, Lot); };
		FString SignsMissing;
		// The lots of a city baked again and again mostly come out as they did: what baking each one reads is boiled down
		// to a fingerprint, and a lot with the fingerprint it had is taken as it was.
		TArray<uint64> Fingerprints;
		if (Baked)
		{
			TMap<const FDreamCityKit*, uint64> KitFingerprints;
			for (const FDreamCityKit* Kit : Kits)
			{
				if (Kit && !KitFingerprints.Contains(Kit))
				{
					KitFingerprints.Add(Kit, KitFingerprint(*Kit));
				}
			}
			Fingerprints.SetNumUninitialized(Count);
			ParallelFor(Count, [&Built, &Layout, &Kits, &KitFingerprints, &InstanceOverrides, &Fingerprints, &WordsOf](const int32 Index)
			{
				const uint64* Kit = Kits[Index] ? KitFingerprints.Find(Kits[Index]) : nullptr;
				Fingerprints[Index] = LotFingerprint(Layout.Lots[Index], Built.Buildings[Index], Kit ? *Kit : 0, InstanceOverrides, WordsOf(Layout.Lots[Index]));
			});
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			FDreamCityBuildingTarget& Target = TargetOf[Index] == INDEX_NONE ? Whole : Apart[TargetOf[Index]];
			if (!Baked)
			{
				AddLot(Lot, Built.Buildings[Index], Kits[Index], OverrideOf, Exists, Target, Out.MadePieces, WordsOf(Lot), SignsMissing);
				continue;
			}

			// Taken from the cache when its lot reads what it read, else made apart, into a target of its own.
			FDreamCityBakeCache::FLot* Entry = Baked->Lots.Find(Lot.Id);
			if (Entry && Entry->Fingerprint == Fingerprints[Index] && AsBefore(*Entry, Exists, FirstMaterial, SourceOf))
			{
				++Baked->LotsKept;
			}
			else
			{
				FDreamCityBakeCache::FLot Made;
				Made.Fingerprint = Fingerprints[Index];
				for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
				{
					if (Polygon.Material.IsNone() && !Polygon.Mesh.IsEmpty() && !Made.FirstMaterials.ContainsByPredicate([&Polygon](const TPair<FString, FString>& Each) { return Each.Key == Polygon.Mesh; }))
					{
						Made.FirstMaterials.Emplace(Polygon.Mesh, FirstMaterial(Polygon.Mesh));
					}
				}
				FDreamCityBuildingTarget Alone(Made.Surfaces, Made.Groups);
				Alone.KnownMaterials = &FirstMaterials;
				Asking = &Made.Meshes;
				AskedBy = Index;
				TArray<FString> MadeOf;
				AddLot(Lot, Built.Buildings[Index], Kits[Index], OverrideOf, Exists, Alone, Made.Made, WordsOf(Lot), SignsMissing, &MadeOf);
				Asking = nullptr;
				++Baked->LotsMade;
				// What it drew of a mesh's triangles depended on what the mesh holds, which no fingerprint of the lot says: it
				// is kept with what the mesh was as it read it.
				for (const FString& Mesh : MadeOf)
				{
					Made.Sources.Emplace(Mesh, SourceOf(Mesh));
				}
				Entry = &Baked->Lots.Add(Lot.Id, MoveTemp(Made));
			}
			Entry->Bake = Baked->Bake;
			Target.Append(Entry->Surfaces, Entry->Groups);
			Out.MadePieces.Append(Entry->Made);
		}

		Lap(TEXT("lots"));
		if (Baked)
		{
			Baked->PiecesPerGroup = Whole.PiecesPerGroup();
		}
		Out.MadePieces.Sort([](const FDreamCityMadePiece& A, const FDreamCityMadePiece& B) { return A.Instance < B.Instance; });
		// The places people and vehicles go to: what each lot's grammar marked, and the doors of those that marked none.
		Out.Points.Reset();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			bool bDoor = false;
			for (const FDreamCityGrammarPoint& Marked : Built.Buildings[Index].Points)
			{
				// A sign's face is no place to go to: words are written on it.
				if (Marked.Tags.Contains(DreamCity::Grammar::SignTag))
				{
					continue;
				}
				FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Marked));
				Point.Lot = Lot.Id;
				bDoor |= Point.HasTag(DreamCity::PointTags::Door) || Point.HasTag(DreamCity::PointTags::Entry);
			}
			if (!bDoor)
			{
				MakeDoors(Lot, Out.Points);
			}
		}
		// And the doors the bridges between buildings come to, a floor up or more.
		DreamCity::SkybridgeDoors(Layout.Skybridges, Out.Points);
		// And where people wait at each stop of the bus and tram lines, facing the road.
		for (const FDreamCityLine& Line : Layout.Traffic.Lines)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				FDreamCityPoint& Point = Out.Points.AddDefaulted_GetRef();
				Point.Id = Stop.Id;
				Point.Tags = { DreamCity::PointTags::Stop };
				Point.Location = Stop.Waiting;
				const FVector2D Facing = FVector2D(Stop.Kerb - Stop.Waiting).GetSafeNormal();
				Point.Forward = Facing.IsNearlyZero() ? FVector(-Stop.Direction.Y, Stop.Direction.X, 0.0).GetSafeNormal() : FVector(Facing, 0.0);
				Point.Road = Layout.Traffic.Lanes.IsValidIndex(Stop.Lane) ? Layout.Traffic.Lanes[Stop.Lane].SubEdge : FDreamCityId();
				Point.bMade = true;
			}
		}

		Lap(TEXT("places"));
		// What the street profiles placed along the roads, placed as the lots' pieces are and gathered apart from them,
		// each under its road; hands do not change them. A piece bent along its road is surface of its own kind, which
		// goes in with the city's: a city grown at run time grows its buildings again, and draws the streets as baked.
		TArray<FDreamCitySurfaceMesh> StreetSurfaces;
		FDreamCityBuildingTarget Streets(StreetSurfaces, Out.StreetPieces, EDreamCitySurfaceKind::StreetPiece);
		// The name plates' words: the title of the road each face is kept with, written on it; and the stop signs', the city's
		// stop word.
		FDreamCitySurfaceMesh Lettering;
		Lettering.Kind = EDreamCitySurfaceKind::Lettering;
		const FString Font = DreamCity::Lettering::DefaultFont();
		FString Missing;
		bool bFontRead = true;
		// What direction signs call the districts and the landmarks that have titles.
		TMap<FDreamCityId, FString> Titles;
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			if (!District.Title.IsEmpty())
			{
				Titles.Add(DreamCity::DistrictId(Layout.City, District.Name), District.Title);
			}
		}
		for (const FDreamCityLandmark& Landmark : City.Definition.Landmarks)
		{
			if (!Landmark.Title.IsEmpty())
			{
				Titles.Add(DreamCity::LandmarkId(Layout.City, Landmark.Name), Landmark.Title);
			}
		}
		const FDreamCityWaysOutReading WaysReading(Layout, Titles);
		double PlaceSeconds = 0.0;
		double BendSeconds = 0.0;
		double WaysSeconds = 0.0;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			const FDreamCityGrammarIR* Profile = City.Grammars.Find(Street.Profile);
			const FDreamCityKit* Kit = Profile ? City.Kits.Find(Profile->Kit) : nullptr;
			// A bridge's under the street it crosses, or itself where it crosses none.
			const FDreamCitySkybridge* Bridge = Street.IsBridge() ? &Layout.Skybridges[Street.Bridge] : nullptr;
			const FDreamCityId Road = !Bridge ? Layout.Network.SubEdges[Street.SubEdge].Id : Bridge->Road.IsValid() ? Bridge->Road : Bridge->Id;
			// A corner's points each by the road whose end it stands nearer, and its junction: a traffic light shows that road's
			// light at that junction.
			for (int32 Index = 0; Index < Street.Output.Points.Num(); ++Index)
			{
				// Where a wire hangs is no place to go to: the wires are hung below.
				const FDreamCityGrammarPoint& Marked = Street.Output.Points[Index];
				if (Marked.Tags.Contains(DreamCity::PointTags::Wire))
				{
					continue;
				}
				// Nor is a name plate's face: the road's title is written on it, where the road has one.
				if (Marked.Tags.Contains(DreamCity::PointTags::Name))
				{
					const int32 SubEdge = Street.PointRoads.IsValidIndex(Index) ? Street.PointRoads[Index] : Bridge ? INDEX_NONE : Street.SubEdge;
					const int32 Parent = Layout.Network.SubEdges.IsValidIndex(SubEdge) ? Layout.Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
					const FString* Title = Layout.Network.ParentEdges.IsValidIndex(Parent) ? &Layout.Network.ParentEdges[Parent].Title : nullptr;
					if (Title && !Title->IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, *Title, Face.Location, Face.Forward, DreamCity::Lettering::NameHeight,
							DreamCity::Lettering::NameWidth, DreamCity::Lettering::NameLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				// Nor is a stop sign's plate: its line's title is written on it.
				if (Marked.Tags.Contains(DreamCity::PointTags::Title))
				{
					const FString* Title = Street.IsStop() && Layout.Traffic.Lines.IsValidIndex(Street.Line) ? &Layout.Traffic.Lines[Street.Line].Title : nullptr;
					if (Title && !Title->IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, *Title, Face.Location, Face.Forward, DreamCity::Lettering::SignHeight,
							DreamCity::Lettering::SignWidth, DreamCity::Lettering::SignLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				// Nor is a stop sign's timetable: its line's title and stops are written on it, the stop it stands at marked.
				if (Marked.Tags.Contains(DreamCity::PointTags::Timetable))
				{
					const FDreamCityLine* Line = Street.IsStop() && Layout.Traffic.Lines.IsValidIndex(Street.Line) ? &Layout.Traffic.Lines[Street.Line] : nullptr;
					if (Line && bFontRead && Marked.Size.X > 0.0 && Marked.Size.Y > 0.0)
					{
						TArray<FString> Stops;
						for (const FDreamCityLineStop& Each : Line->Stops)
						{
							Stops.Add(Each.Title.IsEmpty() ? Each.Name.ToString() : Each.Title);
						}
						TArray<FVector2D> Flat;
						bFontRead = DreamCity::Lettering::ShapeTimetable(Line->Title, Stops, Street.Stop, Font, Marked.Size.X, Marked.Size.Y, Flat, &Missing);
						TArray<FVector> Corners;
						TArray<FVector2D> UVs;
						const FDreamCityPoint Face = PointOf(Marked);
						if (DreamCity::Lettering::Stand(Flat, Face.Location, Face.Forward, DreamCity::Lettering::SignWordsLift, Corners, UVs))
						{
							Lettering.AddTriangles(Corners, UVs);
						}
					}
					continue;
				}
				// Nor is a direction sign's face: which way leads where is drawn on it, for the traffic coming in by its road.
				if (Marked.Tags.Contains(DreamCity::Grammar::DirectionsTag))
				{
					const int32 Arriving = Street.PointRoads.IsValidIndex(Index) ? Street.PointRoads[Index] : Street.SubEdge;
					if (Street.IsCorner() && bFontRead && Marked.Size.X > 0.0 && Marked.Size.Y > 0.0)
					{
						const double Finding = FPlatformTime::Seconds();
						const FDreamCityDirections Ways = DreamCity::Directions::WaysOut(WaysReading, Street.Node, Arriving);
						WaysSeconds += FPlatformTime::Seconds() - Finding;
						TArray<FVector2D> Flat;
						bFontRead = DreamCity::Directions::ShapeSign(Ways, Marked.Size.X, Marked.Size.Y, Font, Flat, &Missing);
						TArray<FVector> Corners;
						TArray<FVector2D> UVs;
						const FDreamCityPoint Face = PointOf(Marked);
						if (DreamCity::Lettering::Stand(Flat, Face.Location, Face.Forward, DreamCity::Lettering::NameLift, Corners, UVs))
						{
							Lettering.AddTriangles(Corners, UVs);
						}
					}
					continue;
				}
				if (Marked.Tags.Contains(DreamCity::PointTags::Word))
				{
					const FString& Word = City.Definition.StopWord;
					if (!Word.IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, Word, Face.Location, Face.Forward, DreamCity::Lettering::SignHeight,
							DreamCity::Lettering::SignWidth, DreamCity::Lettering::SignLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Street.Output.Points[Index]));
				Point.Road = Street.PointRoads.IsValidIndex(Index) ? Layout.Network.SubEdges[Street.PointRoads[Index]].Id : Road;
				Point.Junction = Street.IsCorner() ? Layout.Network.Nodes[Street.Node].Id : FDreamCityId();
			}
			const double Placing = FPlatformTime::Seconds();
			for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Street.Output.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Street.Output.Deforms))
			{
				if (Piece.Bend)
				{
					const double Bending = FPlatformTime::Seconds();
					const bool bBent = DeformPiece(Piece, Streets);
					BendSeconds += FPlatformTime::Seconds() - Bending;
					if (bBent)
					{
						continue;
					}
				}
				Streets.AddPiece(Piece, Road);
			}
			PlaceSeconds += FPlatformTime::Seconds() - Placing;
		}
		const FString PlaceNote = FString::Printf(TEXT("; placing the streets' pieces %.2f, of which bending %.2f; finding the ways out direction signs show %.2f"), PlaceSeconds, BendSeconds, WaysSeconds);
		Lap(TEXT("street pieces"));
		// The open ground dressed with the city's grammars (City.md, PlazaGrammar and ParkGrammar): each plaza and square, and
		// each park -- each terrace of one cut into terraces (DreamCity::Parks) -- expanded as a lot of its own, in no block's
		// lots, at the height it is drawn at; where it follows ground of its own, each of its pieces, polygons and places
		// stands on the ground where it lies. What it puts off its ground -- outside its outline, or in a hole in it, where a
		// landmark stands -- is left out.
		if (!City.Definition.PlazaGrammar.IsNone() || !City.Definition.ParkGrammar.IsNone())
		{
			static const FDreamCityKit NoOpenKit;
			const FDreamCityFittedGround Fitted(Layout);
			const FDreamCityParkTerraces Terraced = DreamCity::Parks::Terraces(Layout, Fitted);
			struct FOpenLot
			{
				FDreamCityId Id;
				int32 Block = INDEX_NONE;
				TArray<FVector2D> Ring;
				TArray<TArray<FVector2D>> Holes;
				double Z = 0;
				bool bLevel = true;
				FName Grammar;
				FName Use;
			};
			TArray<FOpenLot> OpenLots;
			const auto AddOpen = [&Layout, &Fitted, &OpenLots](const FDreamCityId& Id, const FDreamCityId& Block, const FDreamCityArea& Area, const FName Grammar, const FName Use)
			{
				FOpenLot& Open = OpenLots.AddDefaulted_GetRef();
				Open.Id = Id;
				Open.Block = Layout.FindBlock(Block);
				Open.Ring = Area.Outer.Points;
				for (const FDreamCityRing& Hole : Area.Holes)
				{
					Open.Holes.Add(Hole.Points);
				}
				Open.Z = DreamCity::OpenGroundHeight(Layout, Fitted, Open.Block, OpenRingMiddle(Open.Ring));
				Open.bLevel = !Fitted.IsSet();
				Open.Grammar = Grammar;
				Open.Use = Use;
			};
			for (int32 Index = 0; !City.Definition.PlazaGrammar.IsNone() && Index < Layout.Plazas.Num(); ++Index)
			{
				const FDreamCityOpenArea& Open = Layout.Plazas[Index];
				AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("plaza")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
					City.Definition.PlazaGrammar, TEXT("Plaza"));
			}
			for (int32 Index = 0; !City.Definition.ParkGrammar.IsNone() && Index < Layout.Parks.Num(); ++Index)
			{
				const FDreamCityOpenArea& Open = Layout.Parks[Index];
				if (!Terraced.Terraced.Contains(Index))
				{
					AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("park")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
						City.Definition.ParkGrammar, TEXT("Park"));
				}
			}
			for (const FDreamCityParkTerrace& Terrace : City.Definition.ParkGrammar.IsNone() ? TArray<FDreamCityParkTerrace>() : Terraced.Terraces)
			{
				FOpenLot& Open = OpenLots.AddDefaulted_GetRef();
				Open.Id = Terrace.Id;
				Open.Block = Layout.FindBlock(Layout.Parks[Terrace.Park].Block);
				Open.Ring = Terrace.Outline.Num() >= 3 ? Terrace.Outline : Terrace.Ring;
				Open.Z = Terrace.Z;
				Open.Grammar = City.Definition.ParkGrammar;
				Open.Use = TEXT("Park");
			}
			int32 Dressed = 0;
			int32 Placed = 0;
			TSet<FString> Said;
			for (FOpenLot& Open : OpenLots)
			{
				const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Open.Grammar);
				if (!Grammar || Grammar->bProfile || Open.Ring.Num() < 3)
				{
					continue;
				}
				++Dressed;
				const FDreamCityKit* Kit = City.Kits.Find(Grammar->Kit);
				if (OpenRingArea(Open.Ring) < 0.0)
				{
					Algo::Reverse(Open.Ring);
				}
				FDreamCityLot Lot;
				Lot.Id = Open.Id;
				Lot.Building = Open.Id;
				Lot.Face = Layout.Blocks.IsValidIndex(Open.Block) ? Layout.Blocks[Open.Block].Id : FDreamCityId();
				Lot.bInner = true;
				Lot.Seed = FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(Open.Id).Int(City.Definition.Seed).Build().Value;
				Lot.Polygon = Open.Ring;
				Lot.Edges.SetNum(Open.Ring.Num());
				Lot.BaseZ = Open.Z;
				Lot.Grammar = Open.Grammar;
				Lot.Use = Open.Use;
				Lot.Values.Add(DreamCity::LotValues::Area, FMath::Abs(OpenRingArea(Open.Ring)));
				Lot.Values.Add(DreamCity::LotValues::Inner, 1.0);
				const FDreamCityGrammarOutput Output = DreamCity::Grammar::Expand(Lot, *Grammar, Kit ? *Kit : NoOpenKit);
				// What the grammar said of it, each thing once.
				for (const FDreamCityDiagnostic& Diagnostic : Output.Diagnostics)
				{
					if (Said.Num() < 16 && !Said.Contains(Diagnostic.Message))
					{
						Said.Add(Diagnostic.Message);
						UE_LOG(LogDreamCity, Warning, TEXT("Dressing open ground with %s: %s"), *Open.Grammar.ToString(), *Diagnostic.ToString());
					}
				}
				// How far a thing at a point of it stands below the ground there, where it follows the ground.
				const auto Settle = [&Layout, &Fitted, &Open](const FVector& At)
				{
					return Open.bLevel ? 0.0 : DreamCity::OpenGroundHeight(Layout, Fitted, Open.Block, FVector2D(At)) - Open.Z;
				};
				// Whether a point lies on the ground: within its outline, in none of its holes.
				const auto OnIt = [&Open](const FVector& At)
				{
					return OpenRingHas(Open.Ring, FVector2D(At)) && !Open.Holes.ContainsByPredicate([&At](const TArray<FVector2D>& Hole) { return OpenRingHas(Hole, FVector2D(At)); });
				};
				for (FDreamCityGrammarPolygon Polygon : Output.Polygons)
				{
					FVector Middle = FVector::ZeroVector;
					for (const FVector& Point : Polygon.Points)
					{
						Middle += Point / FMath::Max(Polygon.Points.Num(), 1);
					}
					if (!OnIt(Middle))
					{
						continue;
					}
					const double Lift = Settle(Middle);
					for (FVector& Point : Polygon.Points)
					{
						Point.Z += Lift;
					}
					Streets.AddPolygon(Polygon);
				}
				for (const FDreamCityGrammarPoint& Marked : Output.Points)
				{
					if (!OnIt(Marked.Transform.GetLocation()))
					{
						continue;
					}
					FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Marked));
					Point.Location.Z += Settle(Point.Location);
					Point.Lot = Open.Id;
				}
				for (FDreamCityPlacedPiece Piece : DreamCity::PlacePieces(Output.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Output.Deforms))
				{
					if (!OnIt(Piece.Transform.GetLocation()))
					{
						continue;
					}
					Piece.Transform.AddToTranslation(FVector(0.0, 0.0, Settle(Piece.Transform.GetLocation())));
					Streets.AddPiece(Piece, Open.Id);
					++Placed;
				}
			}
			UE_LOG(LogDreamCity, Display, TEXT("Dressed %d of %d pieces of open ground with the city's grammars: %d pieces placed"), Dressed, OpenLots.Num(), Placed);
		}
		Lap(TEXT("open ground"));
		Out.Surfaces.Append(MoveTemp(StreetSurfaces));
		if (!bFontRead)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("No name plate or sign is lettered: the font %s cannot be read."), *Font);
		}
		Missing += SignsMissing;
		if (!Missing.IsEmpty())
		{
			UE_LOG(LogDreamCity, Warning, TEXT("The font %s has no glyph for some of the characters of the roads' titles, the stop word or the signs' words (%s): they are left as spaces."), *Font, *Missing.Left(64));
		}
		if (!Lettering.Indices.IsEmpty())
		{
			GiveCityMaterial(Lettering);
			Out.Surfaces.Add(MoveTemp(Lettering));
		}
		// The overhead wires the profiles hang, one point of a line to the next.
		const TArray<FDreamCityWire> Wires = DreamCity::HangWires(Layout, Built.Streets);
		if (!Wires.IsEmpty())
		{
			FDreamCitySurfaceMesh& Cables = Out.Surfaces.AddDefaulted_GetRef();
			Cables.Kind = EDreamCitySurfaceKind::Cable;
			for (const FDreamCityWire& Wire : Wires)
			{
				DreamCity::AddWire(Cables, Wire);
			}
			GiveCityMaterial(Cables);
		}
		// The word before the stop line of each lane whose road stops before the junction it comes to.
		{
			const FDreamCityJunctionRules Rules = DreamCity::JunctionRulesOf(Layout, City.Definition.Classes);
			TArray<int32> Stopping;
			for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
			{
				const FDreamCityLane& Each = Layout.Traffic.Lanes[Lane];
				if (Rules.Approaches.Contains(Each.ToNode) && Rules.ApproachOf(Each.ToNode, Each.FromNode) == EDreamCityApproach::Stop)
				{
					Stopping.Add(Lane);
				}
			}
			// And along each bus lane, the city's bus word.
			FDreamCitySurfaceMesh Words;
			Words.Kind = EDreamCitySurfaceKind::Marking;
			if (!Stopping.IsEmpty())
			{
				DreamCity::Arrows::AddStopWords(Words, Layout, Stopping, City.Definition.StopWord, DreamCity::Lettering::DefaultFont());
			}
			if (Layout.Traffic.Lanes.ContainsByPredicate([](const FDreamCityLane& Lane) { return Lane.bBus; }))
			{
				DreamCity::Arrows::AddBusWords(Words, Layout, City.Definition.BusWord, DreamCity::Lettering::DefaultFont());
			}
			if (!Words.Indices.IsEmpty())
			{
				GiveCityMaterial(Words);
				Out.Surfaces.Add(MoveTemp(Words));
			}
		}
		Lap(TEXT("words and wires"));
		// The paint laid on what it is painted on, each coat cut away under the coats over it.
		{
			const double Started = FPlatformTime::Seconds();
			const DreamCity::RoadPaint::FLaid Laid = DreamCity::RoadPaint::Lay(Out.Surfaces, Baked);
			UE_LOG(LogDreamCity, Display, TEXT("Laid the paint: %d triangles made %d; %d cut where they lie on the carriageway's, %d where a coat lies over them; %d squares kept, %d laid (%.1f s)"),
				Laid.Before, Laid.After, Laid.Draped, Laid.Covered, Baked ? Baked->PaintKept : 0, Baked ? Baked->PaintMade : 0, FPlatformTime::Seconds() - Started);
		}
		Lap(TEXT("paint"));
		// The rails of the tram lines, along the lanes and through the junctions their ways take.
		if (Layout.Traffic.Lines.ContainsByPredicate([](const FDreamCityLine& Line) { return Line.bTram; }))
		{
			FDreamCitySurfaceMesh Rails;
			Rails.Kind = EDreamCitySurfaceKind::Rail;
			DreamCity::Lines::AddTramRails(Rails, Layout);
			if (!Rails.Indices.IsEmpty())
			{
				GiveCityMaterial(Rails);
				Out.Surfaces.Add(MoveTemp(Rails));
			}
		}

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
		for (const TPair<FString, FMeshAnswer>& Mesh : Known)
		{
			if (!Mesh.Value.bExists)
			{
				Out.Expansion.MissingMeshes.Add(Mesh.Key);
			}
		}
		Out.Expansion.SignWords = MoveTemp(SignWords);
		Out.Expansion.Sort();
		Out.RebuildRuntimeAssets();

		Lap(TEXT("rails and what grows again"));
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
		Lap(TEXT("bounds"));
		// What it is to what grows and lies round it.
		Out.Environment = DreamCity::MakeEnvironment(Out);
		Lap(TEXT("environment"));
		UE_LOG(LogDreamCity, Display, TEXT("Baked in %.2f s: %s%s"), FPlatformTime::Seconds() - BakeStarted, *Laps, *PlaceNote);
		++Out.Revision;
	}
}
