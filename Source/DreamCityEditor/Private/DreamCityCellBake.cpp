// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellBake.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityHandEdits.h"
#include "DreamCityLog.h"
#include "DreamCityLotCollision.h"
#include "DreamCityNavMarks.h"
#include "DreamCityUnusedMeshes.h"
#include "DreamCityWords.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Hash/xxhash.h"
#include "ISourceControlModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "PackageTools.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/GCObject.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "WorldPartition/WorldPartitionHelpers.h"

namespace DreamCityCellBakePrivate
{
	const TCHAR* const FallbackMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** How much of a map's name its mesh directory keeps. */
	constexpr int32 MaxMapNameInMeshRoot = 32;

	/** "/Game/Kit/SM_Wall" names the asset "/Game/Kit/SM_Wall.SM_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	template <typename T>
	T* LoadQuietly(const FString& Path)
	{
		return Path.IsEmpty() ? nullptr : LoadObject<T>(nullptr, *ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	UMaterialInterface* MaterialOf(const FDreamCitySurfaceMesh& Surface)
	{
		UMaterialInterface* Material = LoadQuietly<UMaterialInterface>(DreamCity::SurfaceMaterialPath(Surface));
		return Material ? Material : LoadObject<UMaterialInterface>(nullptr, FallbackMaterial);
	}

	/** Whether a partitioned world's actor may be the city's: its descriptor names the city, or predates naming one. */
	bool MayBelongTo(const FWorldPartitionActorDescInstance& Desc, const FString& CityPath)
	{
		FName City;
		return !Desc.GetProperty(DreamCity::CityActorDescProperty(), &City) || City == FName(*CityPath);
	}

	/**
	 * Where a world keeps the meshes it bakes of a city: <city>_Worlds/<map>_<hash>, in the city's mounted content even
	 * for an unsaved /Temp map. The hash is of the map's full package name and persistent GUID: copied maps keep the
	 * GUID but not the name, a reused untitled name gets a new GUID, and both survive an ordinary reload. The map's
	 * short name is only for people, and cut short: however deep the map lies, the paths stay short enough to cook.
	 */
	FString MeshRootOf(const FString& CityPath, const UPackage& WorldPackage)
	{
		const FString Identity = WorldPackage.GetName().ToLower() + TEXT("|") + WorldPackage.GetPersistentGuid().ToString(EGuidFormats::Digits);
		const FTCHARToUTF8 Bytes(*Identity);
		const uint64 Hash = FXxHash64::HashBuffer(Bytes.Get(), Bytes.Length()).Hash;
		return FString::Printf(TEXT("%s_Worlds/%s_%016llx"), *CityPath, *FPackageName::GetShortName(WorldPackage.GetName()).Left(MaxMapNameInMeshRoot), Hash);
	}

	/** "SM_Cell_m3_5" for the cell (-3, 5): package names keep to letters, digits and underscores. */
	FString CellName(const FIntPoint& Cell)
	{
		const auto Part = [](const int32 Value) { return Value < 0 ? FString::Printf(TEXT("m%d"), -Value) : FString::FromInt(Value); };
		return FString::Printf(TEXT("SM_Cell_%s_%s"), *Part(Cell.X), *Part(Cell.Y));
	}

	/** The asset's package, loaded when it is on disk, made otherwise. */
	UPackage* PackageAt(const FString& Path)
	{
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Loaded = LoadPackage(nullptr, *Path, LOAD_None))
			{
				return Loaded;
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		return Package;
	}

	/** Keep empty dirty mesh packages available to Save All, just as world partition keeps deleted actors available.
	 *  These references must not be reported to the editor's deletion checks, which would prevent their saving.
	 *
	 *  A bake made inside a transaction -- a Details panel button makes one -- removes cells undoably, but no transaction
	 *  records object flags: undoing it brings a cell back whose mesh is still private, an empty package the next save
	 *  would delete under it, or refuse to save the cell over. After every undo and redo, each retired mesh is made an
	 *  asset again while a cell of its world draws it. It is retired again only when the cell it was retired with is
	 *  removed again, its removal unsaved: a cell merely unloaded since may still draw it from disk. */
	class FPendingMeshPackages : public FGCObject
	{
	public:
		static FPendingMeshPackages& Get()
		{
			static FPendingMeshPackages Pending;
			return Pending;
		}

		/** Retires the package's objects, remembering their flags so an undo can give them back. Cell is the removed
		 *  cell that drew the mesh, CellPackage its external package if it had one. */
		void Retire(UWorld& World, UPackage& Package, AActor* Cell, UPackage* CellPackage)
		{
			FEntry* Entry = Pending.FindByPredicate([&Package](const FEntry& Each) { return Each.Package == &Package; });
			if (!Entry)
			{
				Entry = &Pending.AddDefaulted_GetRef();
				Entry->Package = &Package;
			}
			Entry->World = &World;
			Entry->Cell = Cell;
			Entry->CellPackage = CellPackage;
			// Retired before, the package may hold its objects again as any asset does: garbage collection took the
			// retired ones, and a later bake reloaded the mesh from disk or made it anew. Those are retired now.
			bool bRevived = false;
			ForEachObjectWithPackage(&Package, [&bRevived](UObject* Object)
			{
				bRevived = Object->HasAnyFlags(RF_Public | RF_Standalone);
				return !bRevived;
			});
			if (!Entry->bRetired || bRevived)
			{
				Entry->Flags.Reset();
				ForEachObjectWithPackage(&Package, [Entry](UObject* Object)
				{
					Object->Modify();
					Entry->Flags.Emplace(Object, Object->GetFlags() & (RF_Public | RF_Standalone));
					Object->ClearFlags(RF_Public | RF_Standalone);
					return true;
				});
				Entry->bRetired = true;
			}
			Package.MarkPackageDirty();
			if (GIsEditor && !UndoListener.IsValid())
			{
				// Taken away again with the module (StopListening): the delegate outlives code that is unloaded.
				UndoListener = FEditorDelegates::PostUndoRedo.AddLambda([]() { Get().Reconcile(); });
			}
			if (GIsEditor && !DeleteListener.IsValid())
			{
				DeleteListener = FEditorDelegates::OnPackageDeleted.AddLambda([](UPackage* Deleted)
				{
					if (Deleted)
					{
						Get().Deleting(*Deleted);
					}
				});
			}
		}

		void StopListening()
		{
			if (UndoListener.IsValid())
			{
				FEditorDelegates::PostUndoRedo.Remove(UndoListener);
				UndoListener.Reset();
			}
			if (DeleteListener.IsValid())
			{
				FEditorDelegates::OnPackageDeleted.Remove(DeleteListener);
				DeleteListener.Reset();
			}
			if (LingerTicker.IsValid())
			{
				FTSTicker::RemoveTicker(LingerTicker);
				LingerTicker.Reset();
			}
			Lingering.Reset();
		}

		/**
		 * A retired mesh's package saved, so deleted: its file deleted here, before the engine tries it once and leaves it on
		 * disk where something still reads it -- a file just written is read a moment by whatever watches the disk, and
		 * Windows lets none delete it then (a sharing violation). Tried again for a second; then on the editor's ticks for
		 * half a minute; then said. Under source control the engine's own way: marked for delete there.
		 */
		void Deleting(UPackage& Package)
		{
			const FEntry* Entry = Pending.FindByPredicate([&Package](const FEntry& Each) { return Each.Package == &Package; });
			FString File;
			if (!Entry || !Entry->bRetired || ISourceControlModule::Get().IsEnabled() || !FPackageName::DoesPackageExist(Package.GetName(), &File))
			{
				return;
			}
			// What loaded it from disk let go of first, as the engine does before it deletes.
			ResetLoaders(&Package);
			for (int32 Try = 0; Try < DeleteTries; ++Try)
			{
				if (TryDelete(File))
				{
					return;
				}
				FPlatformProcess::Sleep(DeleteWait);
			}
			Lingering.Add({ File, FPlatformTime::Seconds() + LingerFor });
			if (!LingerTicker.IsValid())
			{
				LingerTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
				{
					return Get().TendLingering();
				}), 0.5f);
			}
		}


		bool IsListening() const
		{
			return UndoListener.IsValid();
		}

		/** Gives a retired package's objects back the flags they had; false when it holds none retired here. */
		bool Restore(const UPackage& Package)
		{
			FEntry* Entry = Pending.FindByPredicate([&Package](const FEntry& Each) { return Each.Package == &Package; });
			if (!Entry || !Entry->bRetired)
			{
				return false;
			}
			SetRetired(*Entry, false);
			return true;
		}

		void Reconcile()
		{
			Prune();
			for (FEntry& Entry : Pending)
			{
				UPackage& Package = *Entry.Package.Get();
				bool bDrawn = false;
				for (TActorIterator<ADreamCityCellActor> It(Entry.World.Get()); It && !bDrawn; ++It)
				{
					const UStaticMesh* Mesh = It->Surfaces ? It->Surfaces->GetStaticMesh() : nullptr;
					bDrawn = Mesh && Mesh->GetPackage() == &Package;
				}
				if (bDrawn && Entry.bRetired)
				{
					// An undo also gives the package back the clean state it had: nothing to save while its file is
					// still on disk. One a save deleted meanwhile is saved again.
					SetRetired(Entry, false);
					if (!FPackageName::DoesPackageExist(Package.GetName()))
					{
						Package.MarkPackageDirty();
					}
				}
				else if (!bDrawn && !Entry.bRetired && IsRemovedUnsaved(Entry))
				{
					SetRetired(Entry, true);
					Package.MarkPackageDirty();
				}
			}
			Prune();
		}

		virtual void AddReferencedObjects(FReferenceCollector& Collector) override
		{
			if (!IsGarbageCollecting())
			{
				return;
			}
			Prune();
			for (const FEntry& Entry : Pending)
			{
				// A clean retired package -- saved, so deleted, or made clean by an undo -- may go: the transactions
				// that could bring its cell back hold its objects.
				if (Entry.Package->IsDirty())
				{
					TObjectPtr<UPackage> Package = Entry.Package.Get();
					Collector.AddReferencedObject(Package);
				}
			}
		}

		virtual FString GetReferencerName() const override
		{
			return TEXT("DreamCityPendingMeshPackages");
		}

	private:
		struct FEntry
		{
			TWeakObjectPtr<UWorld> World;
			TWeakObjectPtr<UPackage> Package;

			/** RF_Public and RF_Standalone as each object of the package had them before it was retired. */
			TArray<TPair<TWeakObjectPtr<UObject>, EObjectFlags>> Flags;

			/** The cell removed with it, kept by the transactions that can bring it back, and its own package. */
			TWeakObjectPtr<AActor> Cell;
			TWeakObjectPtr<UPackage> CellPackage;

			bool bRetired = false;
		};

		/** Whether the cell the mesh was retired with is gone again, and saving would delete it, not keep it on disk. */
		static bool IsRemovedUnsaved(const FEntry& Entry)
		{
			const AActor* Cell = Entry.Cell.Get(true);
			if (!Cell || IsValid(Cell))
			{
				return false;
			}
			// A cell of a level's own package goes with that package's save; an external one with its own.
			const UPackage* Package = Entry.CellPackage.Get();
			return Entry.CellPackage.IsExplicitlyNull() || (Package && Package->IsDirty());
		}

		/** Forgets what has gone, and meshes that are assets again with nothing left to save once no transaction can
		 *  remove their cell again. A clean retired package is kept in mind: an undo makes it clean, and its cell may
		 *  come back. Only dirty packages are held. */
		void Prune()
		{
			Pending.RemoveAll([](const FEntry& Entry)
			{
				return !Entry.World.IsValid() || !Entry.World->bIsWorldInitialized || !Entry.Package.IsValid()
					|| (!Entry.bRetired && !Entry.Package->IsDirty() && !Entry.Cell.Get(true));
			});
		}

		static void SetRetired(FEntry& Entry, const bool bRetired)
		{
			for (const TPair<TWeakObjectPtr<UObject>, EObjectFlags>& Kept : Entry.Flags)
			{
				if (UObject* Object = Kept.Key.Get())
				{
					if (bRetired)
					{
						Object->ClearFlags(RF_Public | RF_Standalone);
					}
					else
					{
						Object->SetFlags(Kept.Value);
					}
				}
			}
			if (!bRetired)
			{
				ForEachObjectWithPackage(Entry.Package.Get(), [](UObject* Object)
				{
					if (Object->IsAsset())
					{
						FAssetRegistryModule::AssetCreated(Object);
					}
					return true;
				});
			}
			Entry.bRetired = bRetired;
		}

		/** Deleted, or not there: true. Something that reads it still: false, quietly. */
		static bool TryDelete(const FString& File)
		{
			IFileManager& Files = IFileManager::Get();
			return !Files.FileExists(*File) || Files.Delete(*File, /*RequireExists*/ false, /*EvenReadOnly*/ false, /*Quiet*/ true);
		}

		bool TendLingering()
		{
			const double Now = FPlatformTime::Seconds();
			Lingering.RemoveAll([Now](const FLingering& Each)
			{
				if (TryDelete(Each.File))
				{
					return true;
				}
				if (Now < Each.Until)
				{
					return false;
				}
				UE_LOG(LogDreamCity, Warning, TEXT("Could not delete %s, the file of a cell mesh a bake retired, saved so deleted: something reads it still. The next bake of its city deletes it once nothing does."),
					*Each.File);
				return true;
			});
			if (Lingering.IsEmpty())
			{
				LingerTicker.Reset();
				return false;
			}
			return true;
		}

		static constexpr int32 DeleteTries = 20;
		static constexpr float DeleteWait = 0.05f;
		static constexpr double LingerFor = 30.0;

		struct FLingering
		{
			FString File;
			double Until = 0.0;
		};

		TArray<FEntry> Pending;
		FDelegateHandle UndoListener;
		FDelegateHandle DeleteListener;
		TArray<FLingering> Lingering;
		FTSTicker::FDelegateHandle LingerTicker;
	};

	/**
	 * The distance field resolution scale of a mesh this large, as a city asks (EDreamCityDistanceFields): Full, as any mesh;
	 * Half, the scale at which its longest side has half the voxels the engine allows a mesh along a side -- a cell has as many
	 * as that at Full already, so half its scale would build the same -- and each voxel as large along every side; Off, none.
	 */
	float DistanceFieldScale(const EDreamCityDistanceFields DistanceFields, const FVector3f& Size)
	{
		if (DistanceFields == EDreamCityDistanceFields::Off)
		{
			return 0.0f;
		}
		if (DistanceFields == EDreamCityDistanceFields::Full)
		{
			return 1.0f;
		}
		// As the engine counts them (MeshUtilities): at a scale of 1 or less, at most half MaxPerMeshResolution along a side, at
		// DefaultVoxelDensity a centimetre.
		const IConsoleVariable* Most = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DistanceFields.MaxPerMeshResolution"));
		const IConsoleVariable* Density = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DistanceFields.DefaultVoxelDensity"));
		const float Longest = FMath::Max3(Size.X, Size.Y, Size.Z);
		if (!Most || !Density || Longest <= 0.0f || Density->GetFloat() <= 0.0f)
		{
			return 0.5f;
		}
		return 0.5f * FMath::Min(1.0f, Most->GetInt() * 0.5f / (Longest * Density->GetFloat()));
	}

	/**
	 * Writes a cell's surfaces into a static mesh asset, relative to Origin: a section per surface, its material the
	 * one the surface asks for. Normals and tangents are left to the build, except where a surface kept what a mesh
	 * authored -- its normals, tangents, vertex colours and texture coordinates past the first -- which are written as
	 * they are; collision is the mesh itself, so the streets can be walked on. Its distance field is as fine as the city asks.
	 */
	UStaticMesh* WriteSurfaces(const FString& Path, TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FVector& Origin, const EDreamCityDistanceFields DistanceFields)
	{
		const FString Name = FPackageName::GetShortName(Path);
		UPackage* Package = PackageAt(Path);
		UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		}
		else if (!Mesh->IsAsset())
		{
			// The cell may return before an unsaved retirement is saved or collected.
			FPendingMeshPackages::Get().Restore(*Package);
			if (!Mesh->IsAsset())
			{
				Mesh->SetFlags(RF_Public | RF_Standalone);
				FAssetRegistryModule::AssetCreated(Mesh);
			}
			Mesh->SetFlags(RF_Transactional);
		}
		Mesh->PreEditChange(nullptr);

		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> BinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		// A channel past the first for as many as any surface has; a surface without it has zero there.
		int32 Channels = 1;
		bool bKept = false;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			Channels = FMath::Max(Channels, 1 + (Surface.ExtraUVs.IsEmpty() ? 0 : Surface.ExtraUVChannels));
			bKept |= !Surface.Normals.IsEmpty();
		}
		UVs.SetNumChannels(Channels);
		TArray<FStaticMaterial> Materials;
		const FVector3f Offset(Origin);
		FBox3f Bounds(ForceInit);
		for (int32 Section = 0; Section < Surfaces.Num(); ++Section)
		{
			const FDreamCitySurfaceMesh& Surface = Surfaces[Section];
			const int32 SurfaceChannels = Surface.ExtraUVs.IsEmpty() ? 0 : Surface.ExtraUVChannels;
			const FPolygonGroupID Group = Description.CreatePolygonGroup();
			const FName Slot(*FString::Printf(TEXT("%s_%d"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)), Section));
			SlotNames[Group] = Slot;
			Materials.Emplace(MaterialOf(Surface), Slot, Slot);
			TArray<FVertexID> Vertices;
			Vertices.Reserve(Surface.Positions.Num());
			for (const FVector3f& Position : Surface.Positions)
			{
				const FVertexID Vertex = Description.CreateVertex();
				Positions[Vertex] = Position - Offset;
				Bounds += Position;
				Vertices.Add(Vertex);
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				// The asset winds (b - a) x (c - a) out; a static mesh, left-handed, takes (c - a) x (b - a).
				const int32 Corners[3] = { Surface.Indices[Index], Surface.Indices[Index + 2], Surface.Indices[Index + 1] };
				TArray<FVertexInstanceID, TFixedAllocator<3>> Instances;
				for (const int32 Corner : Corners)
				{
					const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Corner]);
					// Texture coordinates in metres.
					UVs.Set(Instance, 0, Surface.UVs.IsValidIndex(Corner) ? Surface.UVs[Corner] * 0.01f : FVector2f::ZeroVector);
					for (int32 Channel = 1; Channel < Channels; ++Channel)
					{
						UVs.Set(Instance, Channel, Channel <= SurfaceChannels ? Surface.ExtraUVs[Corner * SurfaceChannels + Channel - 1] : FVector2f::ZeroVector);
					}
					// What the mesh authored goes with the vertex it was authored at.
					if (!Surface.Normals.IsEmpty())
					{
						Normals[Instance] = Surface.Normals[Corner];
					}
					if (!Surface.Tangents.IsEmpty())
					{
						Tangents[Instance] = FVector3f(Surface.Tangents[Corner].X, Surface.Tangents[Corner].Y, Surface.Tangents[Corner].Z);
						BinormalSigns[Instance] = Surface.Tangents[Corner].W;
					}
					if (!Surface.Colors.IsEmpty())
					{
						Colors[Instance] = FVector4f(FLinearColor(Surface.Colors[Corner]));
					}
					Instances.Add(Instance);
				}
				Description.CreateTriangle(Group, Instances);
			}
		}

		Mesh->GetStaticMaterials() = Materials;
		if (Mesh->GetNumSourceModels() == 0)
		{
			Mesh->SetNumSourceModels(1);
		}
		FStaticMeshSourceModel& Source = Mesh->GetSourceModel(0);
		// The build computes normals and tangents for all, unless surfaces kept their own: it then keeps what is there and
		// computes only what is missing, the polygons' and the streets'.
		Source.BuildSettings.bRecomputeNormals = !bKept;
		Source.BuildSettings.bRecomputeTangents = !bKept;
		Source.BuildSettings.bUseMikkTSpace = true;
		Source.BuildSettings.bGenerateLightmapUVs = false;
		Source.BuildSettings.DistanceFieldResolutionScale = DistanceFieldScale(DistanceFields, Bounds.IsValid ? Bounds.GetSize() : FVector3f::ZeroVector);
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);
		// A masked surface -- a sign's word drawn from its city's atlas -- is drawn where its mask lets it, but a distance field
		// is built of all of it, and rays traced past it -- Lumen's -- take it whole: a slab before its wall that shades the
		// wall. Words written as triangles -- a sign's, an ad's, a street's lettering -- half a centimetre before their wall, in
		// a cell's coarse distance field, shade it too. They take no part in what distance fields or traced rays light; they
		// are drawn, and shadowed, as they are.
		// A decal -- the streets' paint -- is colour on what lies under it, not a surface of its own, and lies a centimetre
		// over the carriageway (DreamCity::RoadPaint::Lift): the sun's traced rays, meeting it on their way up from the
		// carriageway under it, shade the carriageway, and the paint with it. It takes no part in traced rays, distance fields
		// or shadows. Its material casting no traced shadow is not enough, nor is r.RayTracing.ExcludeDecals: a shadow ray
		// still stops at a decal section of a mesh that has solid ones, for a reason not known here. Out of the mesh's ray
		// tracing geometry, nothing meets it.
		for (int32 Section = 0; Section < Materials.Num(); ++Section)
		{
			const UMaterialInterface* Drawn = Materials[Section].MaterialInterface;
			const bool bWords = Surfaces.IsValidIndex(Section) && (Surfaces[Section].bLetters || Surfaces[Section].Kind == EDreamCitySurfaceKind::Lettering);
			const bool bDecal = Drawn && Drawn->IsDeferredDecal();
			if ((Drawn && Drawn->GetBlendMode() == BLEND_Masked) || bWords || bDecal)
			{
				FMeshSectionInfo Info = Mesh->GetSectionInfoMap().Get(0, Section);
				Info.MaterialIndex = Section;
				Info.bAffectDistanceFieldLighting = false;
				Info.bVisibleInRayTracing = false;
				// Printed words, half a centimetre over what they are printed on, cast no shadow onto it either.
				Info.bCastShadow = !bDecal && !(bWords && DreamCity::Words::CastsNoShadow(Drawn));
				Mesh->GetSectionInfoMap().Set(0, Section, Info);
			}
		}
		Mesh->CreateBodySetup();
		Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		// PostEditChange builds it, once, and in the background: the next cell's mesh is laid while this one builds, and its
		// distance field after it. Built here as well, it would wait for the build it began and build again.
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
		return Mesh;
	}

	/** Retires an owned mesh in memory. Its empty dirty package is deleted by the normal editor save path, never by
	 *  a bake: closing the editor without saving keeps the previous map and its dependencies on disk. */
	void RetireAsset(UWorld& World, const FString& Path, AActor& Cell, UPackage* CellPackage)
	{
		UPackage* Package = FindPackage(nullptr, *Path);
		if (!Package && FPackageName::DoesPackageExist(Path))
		{
			Package = LoadPackage(nullptr, *Path, LOAD_None);
		}
		if (!Package)
		{
			return;
		}
		Package->FullyLoad();
		// A mesh just loaded with its cell can still be compiling or pinned as a loader import. Finish its work
		// before retirement so the normal save path does not mistake those temporary pins for live references.
		UPackageTools::FlushAsyncCompilation({ Package });
		FlushAsyncLoading();
		FPendingMeshPackages::Get().Retire(World, *Package, &Cell, CellPackage);
	}

	/**
	 * Marks the materials an instanced mesh is drawn with for instanced meshes, as the editor does when it first draws
	 * one, so the mark is saved with the bake. A material made for meshes placed one by one -- a pack's, say -- may not
	 * carry it, and a game draws an instanced mesh of one with the engine's default material.
	 */
	void MarkForInstancing(UInstancedStaticMeshComponent& Component)
	{
		for (int32 Slot = 0; Slot < Component.GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Material = Component.GetMaterial(Slot);
			UMaterial* Base = Material ? const_cast<UMaterialInterface*>(Material)->GetMaterial() : nullptr;
			if (Base && !Base->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
			{
				Base->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
				if (!Base->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
				{
					UE_LOG(LogDreamCity, Warning, TEXT("%s is not marked for instanced meshes and could not be: a game draws %s with the default material"),
						*Base->GetPathName(), *Component.GetStaticMesh()->GetPathName());
				}
			}
		}
	}

	/** How WriteSurfaces lays a cell's surfaces into its mesh: a change to that changes it, and every cell is written again.
	 *  2: masked surfaces and words take no part in distance fields or traced rays. 3: nor do decals, which cast no shadow
	 *  either. */
	constexpr uint64 SurfacesFormat = 3;

	/** A fingerprint of what the mesh WriteSurfaces makes of these surfaces about Origin draws -- in whatever order its triangles
	 *  come, so a cell whose triangles only moved in order is not written again -- its distance field as fine as asked: Full
	 *  fingerprinted as before there was a choice, so a city that makes none is not written again for it. */
	uint64 SurfacesFingerprintAt(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FVector& Origin, const EDreamCityDistanceFields DistanceFields)
	{
		const uint64 Parts[] = { SurfacesFormat, DreamCity::SurfacesContentFingerprint(Surfaces) };
		const double Where[] = { Origin.X, Origin.Y, Origin.Z };
		FXxHash64Builder Hash;
		Hash.Update(Parts, sizeof(Parts));
		Hash.Update(Where, sizeof(Where));
		if (DistanceFields != EDreamCityDistanceFields::Full)
		{
			const uint64 Fineness = 1 + static_cast<uint64>(DistanceFields);
			Hash.Update(&Fineness, sizeof(Fineness));
		}
		return Hash.Finalize().Hash;
	}

	/** Whether a cell's surfaces are drawn by the mesh at Path baked from them already, or by none when it has none. */
	bool HasSurfaces(const ADreamCityCellActor& Actor, const FString& Path, const uint64 Fingerprint, const bool bEmpty)
	{
		const UStaticMesh* Mesh = Actor.Surfaces ? Actor.Surfaces->GetStaticMesh() : nullptr;
		if (bEmpty)
		{
			return !Mesh;
		}
		return Mesh && Actor.BakedSurfaces == Fingerprint && Mesh->IsAsset() && Mesh->GetOutermost()->GetName() == Path;
	}

	/** Whether an actor's pieces are these already, as SetPieces would set them: the same meshes and materials in order,
	 *  those that move apart as Moves says, each piece baked where it stands and drawn there. */
	bool HasPieces(TConstArrayView<FDreamCityCellPieces> Pieces, TConstArrayView<FDreamCityInstanceGroup> Groups, TConstArrayView<bool> Moves,
		TConstArrayView<EDreamCityCollision> Modes = {})
	{
		if (Pieces.Num() != Groups.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const FDreamCityCellPieces& Have = Pieces[Index];
			const FDreamCityInstanceGroup& Want = Groups[Index];
			if (!Have.Component || Have.Mesh != Want.Mesh || Have.Materials != Want.Materials || Have.Instances != Want.Instances
				|| Have.Lots != Want.Lots || Have.Tints != Want.Tints || Have.Grimes != Want.Grimes || Have.Lights != Want.Lights || Have.bDecal != Want.bDecal
				|| Have.Shown != Want.Shown || Have.CullDistance != Want.CullDistance
				|| Have.bMoves != (Moves.IsValidIndex(Index) && Moves[Index])
				|| Have.Collision != (Modes.IsValidIndex(Index) ? Modes[Index] : EDreamCityCollision::Unsaid)
				|| Have.Baked.Num() != Want.Transforms.Num()
				|| Have.Component->GetInstanceCount() != Want.Transforms.Num())
			{
				return false;
			}
			for (int32 Piece = 0; Piece < Want.Transforms.Num(); ++Piece)
			{
				const FTransform& A = Have.Baked[Piece];
				const FTransform& B = Want.Transforms[Piece];
				if (A.GetLocation() != B.GetLocation() || !(A.GetRotation() == B.GetRotation()) || A.GetScale3D() != B.GetScale3D())
				{
					return false;
				}
			}
		}
		return true;
	}

	/** The mesh a group is drawn with: its own, or the engine's cube for a slot drawn as a box; null where it does not load. */
	UStaticMesh* MeshOf(const FDreamCityInstanceGroup& Group)
	{
		return Group.Mesh.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, BoxMesh) : LoadQuietly<UStaticMesh>(Group.Mesh);
	}

	/** How each of Groups collides (DreamCity::Collision::FinalModeOf), and its mesh. */
	void ModesOf(TConstArrayView<FDreamCityInstanceGroup> Groups, TConstArrayView<bool> Moves, DreamCity::Collision::FMeshShapesCache& Cache,
		TArray<EDreamCityCollision>& OutModes, TArray<const UStaticMesh*>& OutMeshes)
	{
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const UStaticMesh* Mesh = MeshOf(Groups[Index]);
			OutMeshes.Add(Mesh);
			OutModes.Add(DreamCity::Collision::FinalModeOf(Groups[Index], Moves.IsValidIndex(Index) && Moves[Index], Mesh, Cache));
		}
	}

	/** Sets an actor's pieces to these: an instanced mesh per mesh and materials, reused when both are the same; those of
	 *  pieces that move, as Moves says, movable and no part of the navigation (DreamCity::Drawn::ApplyMoving); each colliding
	 *  as Modes says (DreamCity::Collision::ApplyMode), with bodies of their own where it says nothing. */
	void SetPieces(AActor& Actor, TArray<FDreamCityCellPieces>& Pieces, TConstArrayView<FDreamCityInstanceGroup> Groups, TConstArrayView<bool> Moves = {},
		TConstArrayView<EDreamCityCollision> Modes = {})
	{
		TArray<FDreamCityCellPieces> Old = MoveTemp(Pieces);
		Pieces.Reset();
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const FDreamCityInstanceGroup& Group = Groups[Index];
			const bool bMoves = Moves.IsValidIndex(Index) && Moves[Index];
			const EDreamCityCollision Mode = Modes.IsValidIndex(Index) ? Modes[Index] : EDreamCityCollision::Unsaid;
			UStaticMesh* Mesh = MeshOf(Group);
			if (!Mesh)
			{
				continue;
			}
			const int32 Reused = Old.IndexOfByPredicate([&Group, bMoves, Mode](const FDreamCityCellPieces& Pieces)
			{
				return Pieces.Mesh == Group.Mesh && Pieces.Materials == Group.Materials && Pieces.bDecal == Group.bDecal && Pieces.Shown == Group.Shown && Pieces.Rounds == Group.Rounds && Pieces.CullDistance == Group.CullDistance
					&& Pieces.bMoves == bMoves && Pieces.Collision == Mode && Pieces.Component;
			});
			UInstancedStaticMeshComponent* Component = nullptr;
			if (Reused != INDEX_NONE)
			{
				Component = Old[Reused].Component;
				Old.RemoveAtSwap(Reused);
				Component->ClearInstances();
			}
			else
			{
				Component = NewObject<UInstancedStaticMeshComponent>(&Actor, MakeUniqueObjectName(&Actor, UInstancedStaticMeshComponent::StaticClass(), TEXT("Pieces")), RF_Transactional);
				Component->SetMobility(EComponentMobility::Static);
				if (bMoves)
				{
					DreamCity::Drawn::ApplyMoving(*Component);
				}
				DreamCity::Collision::ApplyMode(*Component, Mode);
				Component->SetupAttachment(Actor.GetRootComponent());
				Actor.AddInstanceComponent(Component);
				Component->RegisterComponent();
			}
			Component->SetStaticMesh(Mesh);
			if (Group.Mesh.IsEmpty())
			{
				Component->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, FallbackMaterial));
			}
			DreamCity::ApplyMaterials(*Component, Group.Materials);
			DreamCity::ApplyDecal(*Component, Group.bDecal);
			DreamCity::ApplyCullDistance(*Component, Group.CullDistance);
			MarkForInstancing(*Component);
			Component->AddInstances(Group.Transforms, false, true);
			DreamCity::ApplyCustomData(*Component, 0, Group.Tints, Group.Grimes, Group.Lights);
			DreamCity::ApplyShown(*Component, Group.Shown, Group.Rounds);
			FDreamCityCellPieces& Added = Pieces.AddDefaulted_GetRef();
			Added.Component = Component;
			Added.Mesh = Group.Mesh;
			Added.Materials = Group.Materials;
			Added.Instances = Group.Instances;
			Added.Lots = Group.Lots;
			Added.Baked = Group.Transforms;
			Added.Tints = Group.Tints;
			Added.Grimes = Group.Grimes;
			Added.Lights = Group.Lights;
			Added.bDecal = Group.bDecal;
			Added.Shown = Group.Shown;
			Added.Rounds = Group.Rounds;
			Added.bMoves = bMoves;
			Added.Collision = Mode;
			Added.CullDistance = Group.CullDistance;
		}
		for (const FDreamCityCellPieces& Unused : Old)
		{
			if (Unused.Component)
			{
				Actor.RemoveInstanceComponent(Unused.Component);
				Unused.Component->DestroyComponent();
			}
		}
	}
}

namespace DreamCityEditor
{
	void BakeCells(UWorld& World, UDreamCityData& Data, const FDreamCityBakeOptions& Options, FDreamCityBakeResult& Result)
	{
		using namespace DreamCityCellBakePrivate;
		const FString CityPath = Data.GetOutermost()->GetName();
		// A city can be baked into several maps with different local mesh origins: each map writes its own meshes.
		const FString MeshRoot = MeshRootOf(CityPath, *World.GetOutermost());

		// In a partitioned world, the city's cell and lot actors are loaded first, so they are found. Other cities'
		// stay unloaded: their descriptors name their city.
		if (UWorldPartition* Partition = World.GetWorldPartition())
		{
			const auto Load = [Partition, &Result, &CityPath](const FWorldPartitionActorDescInstance* Desc)
			{
				if (MayBelongTo(*Desc, CityPath))
				{
					Result.Loaded.Emplace(Partition, Desc->GetGuid());
				}
				return true;
			};
			FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityCellActor>(Partition, Load);
			FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityLotActor>(Partition, Load);
		}
		// Hand edits are kept, reverted or let go of before a bake writes over them.
		Result.HandEdits = DreamCity::HandEdits::Find(World, CityPath).Num();
		if (Result.HandEdits > 0 && !Options.bDiscardHandEdits)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s has %d hand edits in its cells: adopt, revert or let go of them first; nothing is baked"), *Data.City, Result.HandEdits);
			return;
		}

		TMap<FIntPoint, ADreamCityCellActor*> Existing;
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (It->City == CityPath)
			{
				Existing.Add(It->Cell, *It);
			}
		}

		const TArray<FDreamCityCell> Cells = Data.SplitIntoCells(Options.CellSize);
		// Which pieces are used, for each cell to keep where it draws its own.
		const TMap<FDreamCityId, int32> ItemOf = DreamCity::Interaction::ItemsByPiece(Data.Interaction);
		// And which of them move, drawn apart from the rest.
		const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(Data.Interaction);
		// What of each mesh its lots' merged collision reads, once.
		DreamCity::Collision::FMeshShapesCache Shapes;
		const FName CityName(*CityPath);
		for (const FDreamCityCell& Cell : Cells)
		{
			TArray<FDreamCityInstanceGroup> Lots;
			TArray<bool> LotsMove;
			DreamCity::Drawn::SplitAllMoving(Cell.Instances, Moving, Lots, LotsMove);
			TArray<FDreamCityInstanceGroup> Streets;
			TArray<bool> StreetsMove;
			DreamCity::Drawn::SplitAllMoving(Cell.StreetPieces, Moving, Streets, StreetsMove);
			const FVector Origin((Cell.Cell.X + 0.5) * Options.CellSize, (Cell.Cell.Y + 0.5) * Options.CellSize, 0.0);
			// How each group collides, and its lots' merged pieces as bodies of their own, in the cell's space.
			TArray<EDreamCityCollision> LotModes;
			TArray<EDreamCityCollision> StreetModes;
			TArray<const UStaticMesh*> Meshes;
			ModesOf(Lots, LotsMove, Shapes, LotModes, Meshes);
			ModesOf(Streets, StreetsMove, Shapes, StreetModes, Meshes);
			TArray<const FDreamCityInstanceGroup*> Merging;
			for (const FDreamCityInstanceGroup& Group : Lots)
			{
				Merging.Add(&Group);
			}
			for (const FDreamCityInstanceGroup& Group : Streets)
			{
				Merging.Add(&Group);
			}
			TArray<EDreamCityCollision> Modes = LotModes;
			Modes.Append(StreetModes);
			const TArray<FDreamCityLotBody> Bodies = DreamCity::Collision::CellBodies(Merging, Modes, Meshes, FTransform(Origin), Shapes);
			Result.LotBodies += Bodies.Num();
			// A lot of so many bodies in a cell is most likely of too many physical materials, a body or more each.
			TMap<FDreamCityId, int32> BodiesOfLot;
			for (const FDreamCityLotBody& Body : Bodies)
			{
				++BodiesOfLot.FindOrAdd(Body.Table.Lot);
			}
			for (const TPair<FDreamCityId, int32>& Lot : BodiesOfLot)
			{
				if (Lot.Value > DreamCity::Collision::MostBodiesPerLot)
				{
					UE_LOG(LogDreamCity, Warning, TEXT("DCF1001: lot %s of %s is %d bodies in cell %s, more than %d: its pieces are likely of too many physical materials"),
						*Lot.Key.ToString(), *Data.City, Lot.Value, *Cell.Cell.ToString(), DreamCity::Collision::MostBodiesPerLot);
				}
			}
			// What it marks on the city's navigation mesh: its roads, crossings, what is closed, its lifts.
			const FBox2D Rect(FVector2D(Cell.Cell.X * Options.CellSize, Cell.Cell.Y * Options.CellSize),
				FVector2D((Cell.Cell.X + 1) * Options.CellSize, (Cell.Cell.Y + 1) * Options.CellSize));
			const FDreamCityCellNavigation Navigation = DreamCity::Navigation::MarksOf(Data, Cell, Rect, Bodies, FTransform(Origin));
			Result.NavMarks += Navigation.Num();
			for (const TArray<FDreamCityNavMark>& Kind : Navigation.Marks)
			{
				if (Kind.Num() > DreamCity::Navigation::MarksBudget)
				{
					if (Result.OverBudget++ == 0)
					{
						Result.FirstOverBudget = Cell.Cell;
					}
					Result.MostMarks = FMath::Max(Result.MostMarks, Kind.Num());
				}
			}
			const FString MeshPath = FString::Printf(TEXT("%s/Cells/%s"), *MeshRoot, *CellName(Cell.Cell));
			const uint64 Fingerprint = SurfacesFingerprintAt(Cell.Surfaces, Origin, Data.DistanceFields);
			const FString Label = FString::Printf(TEXT("%s_%s"), *Data.City, *CellName(Cell.Cell).RightChop(3));
			const FName Folder(*FString::Printf(TEXT("%s/Cells"), *Data.City));
			ADreamCityCellActor* Actor = nullptr;
			// What of a cell is as the bake would make it already is left be: its mesh is not built again, nor its pieces
			// laid again, and a cell that is all as it was is not even touched -- nothing of it to save. Pieces with hand
			// edits being thrown away are laid again.
			bool bSurfaces = false;
			bool bPieces = false;
			bool bStreetPieces = false;
			if (ADreamCityCellActor** Found = Existing.Find(Cell.Cell))
			{
				Actor = *Found;
				Existing.Remove(Cell.Cell);
				bSurfaces = HasSurfaces(*Actor, MeshPath, Fingerprint, Cell.Surfaces.IsEmpty());
				bPieces = Result.HandEdits == 0 && HasPieces(Actor->Pieces, Lots, LotsMove, LotModes);
				bStreetPieces = Result.HandEdits == 0 && HasPieces(Actor->StreetPieces, Streets, StreetsMove, StreetModes);
				// Its pieces as they were may be used otherwise now: a kit says more or less of them.
				const bool bItems = bPieces && bStreetPieces && Actor->Items == DreamCity::Interaction::CellItems(ItemOf, Actor->Pieces, Actor->StreetPieces);
				const bool bLotCollision = DreamCity::Collision::HasLotCollision(Actor->LotCollision, Bodies);
				const bool bNavigation = DreamCity::Navigation::HasMarks(Actor->Navigation, Navigation);
				// A cell that has not yet told what its navigation is built from is written once more, to tell it.
				if (bSurfaces && bPieces && bStreetPieces && bItems && bLotCollision && bNavigation && Actor->NavigationFrom != 0
					&& Actor->GetActorLocation() == Origin && Actor->GetActorLabel() == Label
					&& Actor->GetFolderPath() == Folder && Actor->GetHLODLayer() == Options.HLODLayer
					&& Actor->bEnableAutoLODGeneration == (Options.HLODLayer != nullptr))
				{
					++Result.Cells;
					++Result.Unchanged;
					continue;
				}
				Actor->Modify();
				Actor->SetActorLocation(Origin);
			}
			else
			{
				Actor = World.SpawnActor<ADreamCityCellActor>(Origin, FRotator::ZeroRotator);
				Actor->City = CityPath;
				Actor->Cell = Cell.Cell;
				++Result.Added;
			}
			Actor->SetActorLabel(Label);
			Actor->SetFolderPath(Folder);
			Actor->SetHLODLayer(Options.HLODLayer);
			// Out of HLODs unless a layer is named for them: the grid's default layer would copy every instance.
			Actor->bEnableAutoLODGeneration = Options.HLODLayer != nullptr;
			if (!bSurfaces)
			{
				Actor->Surfaces->SetStaticMesh(Cell.Surfaces.IsEmpty() ? nullptr : WriteSurfaces(MeshPath, Cell.Surfaces, Origin, Data.DistanceFields));
				Actor->BakedSurfaces = Fingerprint;
			}
			// A cell baked before its lots' pieces were merged, merged now.
			if (!Bodies.IsEmpty() && Actor->Pieces.ContainsByPredicate([](const FDreamCityCellPieces& Each) { return Each.Collision == EDreamCityCollision::Unsaid; }))
			{
				++Result.FirstMerged;
			}
			if (!bPieces)
			{
				SetPieces(*Actor, Actor->Pieces, Lots, LotsMove, LotModes);
			}
			if (!bStreetPieces)
			{
				SetPieces(*Actor, Actor->StreetPieces, Streets, StreetsMove, StreetModes);
			}
			DreamCity::Collision::SetLotCollision(*Actor, Actor->GetRootComponent(), Actor->LotCollision, Bodies, CityName);
			Actor->MergedFrom = Actor->MergedFingerprint();
			// A cell baked before it marked its city's navigation, marked now.
			if (!Navigation.IsEmpty() && Actor->Navigation.IsEmpty())
			{
				++Result.FirstNavigation;
			}
			DreamCity::Navigation::SetMarks(*Actor, Actor->GetRootComponent(), Actor->Navigation, Navigation);
			Actor->NavigationFrom = Actor->NavigationFingerprint();
			Actor->Items = DreamCity::Interaction::CellItems(ItemOf, Actor->Pieces, Actor->StreetPieces);
			Actor->MarkPackageDirty();
			++Result.Cells;
		}

		// Its buildings' masses' cells, of the size it bakes them at: what its far view hides each by (Far.md).
		if (!Data.FarMasses.IsEmpty())
		{
			const TArray<FDreamCityFarMass> Was = Data.FarMasses;
			const int32 Over = DreamCity::Far::SetCells(Data.FarMasses, Options.CellSize);
			bool bChanged = Data.FarMassCellSize != Options.CellSize;
			for (int32 Index = 0; Index < Was.Num() && !bChanged; ++Index)
			{
				const FDreamCityFarMass& Now = Data.FarMasses[Index];
				bChanged = Was[Index].Cell != Now.Cell || Was[Index].SpanX != Now.SpanX || Was[Index].SpanY != Now.SpanY;
			}
			if (bChanged)
			{
				Data.FarMassCellSize = Options.CellSize;
				Data.MarkPackageDirty();
			}
			if (Over > 0)
			{
				UE_LOG(LogDreamCity, Display, TEXT("DCF1011: %d boxes of %s's buildings lie over more than %d cells along a side: its far view hides each where the first of them are drawn"),
					Over, *Data.City, DreamCity::Far::MostSpan + 1);
			}
		}

		if (Result.FirstMerged > 0)
		{
			UE_LOG(LogDreamCity, Display, TEXT("DCF1003: %d cells of %s were baked before their lots' pieces were merged, each piece a body of its own; their lots' bodies are made now"),
				Result.FirstMerged, *Data.City);
		}
		if (Result.FirstNavigation > 0)
		{
			UE_LOG(LogDreamCity, Display, TEXT("DCF1004: %d cells of %s were baked before they marked the city's navigation; their marks are made now (%d in all)"),
				Result.FirstNavigation, *Data.City, Result.NavMarks);
		}
		if (Result.OverBudget > 0)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("DCF1006: %d elements of the navigation of %s's cells mark more than %d pieces each, as many as %d, the first in cell %s: each tile of a cell looks at every mark of its elements as it is made"),
				Result.OverBudget, *Data.City, DreamCity::Navigation::MarksBudget, Result.MostMarks, *Result.FirstOverBudget.ToString());
		}

		// Cells now empty go in memory. EditorDestroyActor keeps the external actor package dirty and tracked by its
		// world; the retired mesh's empty package is also left dirty. Only saving removes their files.
		for (const TPair<FIntPoint, ADreamCityCellActor*>& Gone : Existing)
		{
			UPackage* CellPackage = Gone.Value->GetExternalPackage();
			if (World.EditorDestroyActor(Gone.Value, true))
			{
				// Legacy <city>_Cells meshes may still serve another map. Only this map's new exports are retired.
				RetireAsset(World, FString::Printf(TEXT("%s/Cells/%s"), *MeshRoot, *CellName(Gone.Key)), *Gone.Value, CellPackage);
				++Result.Removed;
			}
		}

		// Lots let go of get an actor of their own, once; one already there is the hands' and is left alone.
		TSet<FDreamCityId> Placed;
		for (TActorIterator<ADreamCityLotActor> It(&World); It; ++It)
		{
			if (It->City == CityPath)
			{
				Placed.Add(It->Lot);
			}
		}
		for (const FDreamCityDetachedLot& Detached : Data.Detached)
		{
			if (Placed.Contains(Detached.Lot))
			{
				continue;
			}
			const FDreamCityLot* Lot = Data.Lots.FindByPredicate([&Detached](const FDreamCityLot& Each) { return Each.Id == Detached.Lot; });
			FVector Origin = FVector::ZeroVector;
			if (Lot && !Lot->Polygon.IsEmpty())
			{
				for (const FVector2D& Corner : Lot->Polygon)
				{
					Origin += FVector(Corner, 0.0);
				}
				Origin /= Lot->Polygon.Num();
				Origin.Z = Lot->BaseZ;
			}
			ADreamCityLotActor* Actor = World.SpawnActor<ADreamCityLotActor>(Origin, FRotator::ZeroRotator);
			Actor->City = CityPath;
			Actor->Lot = Detached.Lot;
			const FString Name = FString::Printf(TEXT("SM_Lot_%s"), *Detached.Lot.ToString().Replace(TEXT(":"), TEXT("_")));
#if WITH_EDITOR
			Actor->SetActorLabel(FString::Printf(TEXT("%s_%s"), *Data.City, *Name.RightChop(3)));
			Actor->SetFolderPath(*FString::Printf(TEXT("%s/Lots"), *Data.City));
#endif
			Actor->Surfaces->SetStaticMesh(Detached.Surfaces.IsEmpty() ? nullptr : WriteSurfaces(FString::Printf(TEXT("%s/Lots/%s"), *MeshRoot, *Name), Detached.Surfaces, Origin, Data.DistanceFields));
			SetPieces(*Actor, Actor->Pieces, Detached.Instances);
			Actor->MarkPackageDirty();
			++Result.LetGo;
		}

		// The city actor stops drawing what the cells now hold.
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (It->City == &Data && It->bPreview)
			{
				It->Modify();
				It->bPreview = false;
				It->Rebuild();
				It->MarkPackageDirty();
			}
		}
		UE_LOG(LogDreamCity, Display, TEXT("Baked %s into %d cells (%d new, %d removed, %d unchanged)%s"), *Data.City, Result.Cells, Result.Added, Result.Removed, Result.Unchanged,
			Result.LetGo > 0 ? *FString::Printf(TEXT("; %d lots let go of"), Result.LetGo) : TEXT(""));

		// The city's meshes no map uses any more go: an older bake's shared ones once every map using them was baked again
		// and saved, and those of maps gone or saved under another name.
		RemoveUnusedMeshes(CityPath);
	}
}

namespace DreamCityEditor
{
	void ShutdownCellBake()
	{
		using namespace DreamCityCellBakePrivate;
		DreamCityCellBakePrivate::FPendingMeshPackages::Get().StopListening();
	}

	bool IsListeningForUndo()
	{
		using namespace DreamCityCellBakePrivate;
		return DreamCityCellBakePrivate::FPendingMeshPackages::Get().IsListening();
	}

	bool CanPreviewCity(UWorld& World, const FString& CityPath, FString& OutError)
	{
		OutError.Reset();
		const auto Check = [&CityPath, &OutError](const FString& City)
		{
			if (City != CityPath)
			{
				return true;
			}
			OutError = FString::Printf(TEXT("%s already has baked cells in this map; a preview would draw the city twice."), *CityPath);
			return false;
		};
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (!Check(It->City))
			{
				return false;
			}
		}
		if (UWorldPartition* Partition = World.GetWorldPartition())
		{
			FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityCellActor>(Partition,
				[Partition, &OutError, &Check](const FWorldPartitionActorDescInstance* Desc)
				{
					// A descriptor naming its city answers without loading the cell; only older ones are loaded.
					FName City;
					if (Desc->GetProperty(DreamCity::CityActorDescProperty(), &City))
					{
						return Check(City.IsNone() ? FString() : City.ToString());
					}
					const FWorldPartitionReference Loaded(Partition, Desc->GetGuid());
					const ADreamCityCellActor* Cell = Cast<ADreamCityCellActor>(Loaded.GetActor());
					if (!Cell)
					{
						OutError = FString::Printf(TEXT("Could not inspect baked cell %s; the map cannot safely switch to a preview."), *Desc->GetGuid().ToString());
						return false;
					}
					return Check(Cell->City);
				});
		}
		return OutError.IsEmpty();
	}
}
