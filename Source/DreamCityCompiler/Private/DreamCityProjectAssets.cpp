// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityLevelFingerprint.h"
#include "DreamCityLog.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "DreamCityLevelPlots.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityLevelZones.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"

namespace DreamCityProjectAssetsPrivate
{
	UStaticMesh* LoadMesh(const FString& Path)
	{
		return LoadObject<UStaticMesh>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const UStaticMesh* Mesh = LoadMesh(Path);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}

		virtual bool MaterialExists(const FString& Path) const override
		{
			return LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr;
		}

		virtual bool TopTexture(const FString& Path, const FQuat& Turn, const FVector& Pivot, FVector2D& OutU, FVector2D& OutV, FVector2D& OutOrigin) const override
		{
			UStaticMesh* Mesh = LoadMesh(Path);
			const FMeshDescription* Source = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
			if (!Source)
			{
				return false;
			}
			const FStaticMeshConstAttributes Attributes(*Source);
			const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
			const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
			const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
			if (!UVs.IsValid() || !Normals.IsValid() || UVs.GetNumChannels() < 1)
			{
				return false;
			}
			// Every corner of what faces up in the slot's axes, where it lies and its texture coordinate.
			TArray<TPair<FVector2D, FVector2D>> Samples;
			for (const FVertexInstanceID Instance : Source->VertexInstances().GetElementIDs())
			{
				if (Turn.RotateVector(FVector(Normals[Instance])).Z < 0.7)
				{
					continue;
				}
				const FVector At = Turn.RotateVector(FVector(Positions[Source->GetVertexInstanceVertex(Instance)])) + Pivot;
				Samples.Emplace(FVector2D(At.X, At.Y), FVector2D(UVs.Get(Instance, 0)));
			}
			return DreamCity::Project::FitTexture(Samples, OutU, OutV, OutOrigin);
		}

		virtual bool GlassBox(const FString& Path, const FQuat& Turn, const FVector& Pivot, FBox& OutBox) const override
		{
			UStaticMesh* Mesh = LoadMesh(Path);
			const FMeshDescription* Source = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
			if (!Source)
			{
				return false;
			}
			const FStaticMeshConstAttributes Attributes(*Source);
			const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
			const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
			const auto IsGlass = [](const FString& Name) { return Name.Contains(TEXT("glass"), ESearchCase::IgnoreCase); };
			FBox Box(ForceInit);
			for (const FPolygonGroupID Group : Source->PolygonGroups().GetElementIDs())
			{
				// Glass by its material slot's name, or its material's, or as its material blends.
				const FName SlotName = SlotNames.IsValid() ? SlotNames[Group] : NAME_None;
				const int32 Index = Mesh->GetMaterialIndex(SlotName);
				const UMaterialInterface* Material = Index != INDEX_NONE ? Mesh->GetMaterial(Index) : nullptr;
				if (!IsGlass(SlotName.ToString()) && !(Material && (IsGlass(Material->GetName()) || IsTranslucentBlendMode(Material->GetBlendMode()))))
				{
					continue;
				}
				for (const FTriangleID Triangle : Source->GetPolygonGroupTriangles(Group))
				{
					for (const FVertexID Vertex : Source->GetTriangleVertices(Triangle))
					{
						Box += Turn.RotateVector(FVector(Positions[Vertex])) + Pivot;
					}
				}
			}
			if (!Box.IsValid)
			{
				return false;
			}
			OutBox = Box;
			return true;
		}
	};
}

namespace DreamCity::Project
{
	FString ResolveCity(const FString& City, const FDreamCityPackages& Packages)
	{
		FString File;
		if ((City.StartsWith(TEXT("@")) || City.StartsWith(TEXT("/Game/"))) && Packages.Resolve(City, TEXT(".dct"), File))
		{
			return File;
		}
		return FPaths::IsRelative(City) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), City) : City;
	}

	bool FitTexture(const TConstArrayView<TPair<FVector2D, FVector2D>> Samples, FVector2D& OutU, FVector2D& OutV, FVector2D& OutOrigin)
	{
		// Least squares, u = a x + b y + c and v likewise, through the normal equations about the samples' mean.
		if (Samples.Num() < 3)
		{
			return false;
		}
		FVector2D Mean = FVector2D::ZeroVector;
		FVector2D MeanUV = FVector2D::ZeroVector;
		for (const TPair<FVector2D, FVector2D>& Sample : Samples)
		{
			Mean += Sample.Key;
			MeanUV += Sample.Value;
		}
		Mean /= Samples.Num();
		MeanUV /= Samples.Num();
		double XX = 0, XY = 0, YY = 0, XU = 0, YU = 0, XV = 0, YV = 0;
		for (const TPair<FVector2D, FVector2D>& Sample : Samples)
		{
			const FVector2D D = Sample.Key - Mean;
			const FVector2D T = Sample.Value - MeanUV;
			XX += D.X * D.X;
			XY += D.X * D.Y;
			YY += D.Y * D.Y;
			XU += D.X * T.X;
			YU += D.Y * T.X;
			XV += D.X * T.Y;
			YV += D.Y * T.Y;
		}
		const double Determinant = XX * YY - XY * XY;
		if (Determinant <= 1e-6 * FMath::Max(XX * YY, 1.0))
		{
			return false;
		}
		OutU = FVector2D((YY * XU - XY * YU) / Determinant, (XX * YU - XY * XU) / Determinant);
		OutV = FVector2D((YY * XV - XY * YV) / Determinant, (XX * YV - XY * XV) / Determinant);
		OutOrigin = MeanUV - FVector2D(FVector2D::DotProduct(OutU, Mean), FVector2D::DotProduct(OutV, Mean));
		// A texture that is no plane over the top -- islands, a wrapped atlas -- says nothing a flat polygon can follow.
		double Worst = 0;
		for (const TPair<FVector2D, FVector2D>& Sample : Samples)
		{
			const FVector2D Fitted(FVector2D::DotProduct(OutU, Sample.Key), FVector2D::DotProduct(OutV, Sample.Key));
			Worst = FMath::Max(Worst, (Fitted + OutOrigin - Sample.Value).Size());
		}
		return Worst <= 1e-3;
	}

	const IDreamCityDckMeshes& AssetMeshes()
	{
		using namespace DreamCityProjectAssetsPrivate;
		static const FAssetMeshes Meshes;
		return Meshes;
	}

	bool MeshExists(const FString& Path)
	{
		using namespace DreamCityProjectAssetsPrivate;
		return LoadMesh(Path) != nullptr;
	}

	bool CompileAndBuild(const FString& File, const UWorld* World, const UDreamCityOverrides* Overrides, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt,
		const bool bOffline, FDreamCityBuildCache* Cache, const ADreamCityActor* For, const UDreamCityData* Before)
	{
		TUniquePtr<FDreamCityLevelSplines> Splines;
		TUniquePtr<FDreamCityLevelZones> Zones;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &AssetMeshes();
		if (World)
		{
			Splines = MakeUnique<FDreamCityLevelSplines>(*World);
			Sources.Splines = Splines.Get();
			Zones = MakeUnique<FDreamCityLevelZones>(*World, For);
			Sources.Zones = Zones.Get();
		}
		OutCity = CompileCity(File, Sources);
		if (World && !OutCity.HasErrors())
		{
			FDreamCityLevelPlots(*World, For).AddTo(OutCity);
		}
		if (Splines)
		{
			OutCity.LevelPaths = Splines->PathsRead().Array();
		}
		if (!OutCity.Definition.Ground.IsEmpty())
		{
			OutCity.LevelPaths.AddUnique(FDreamCityLevelSplines::Normalize(OutCity.Definition.Ground));
		}
		OutCity.LevelPaths.Sort();
		if (World)
		{
			OutCity.LevelFingerprint = LevelFingerprint(*World, For, OutCity.LevelPaths);
		}
		if (OutCity.HasErrors())
		{
			return false;
		}
		if (Before)
		{
			OutCity.Definition.AnchorsBefore = Before->Anchors;
		}
		CheckDecals(File, OutCity);
		const FString& Path = OutCity.Definition.Ground;
		if (Path.IsEmpty())
		{
			OutBuilt = BuildCity(OutCity, nullptr, nullptr, Overrides, bOffline, Cache);
			return true;
		}
		const TUniquePtr<FDreamCityLevelGround> Ground = World ? MakeUnique<FDreamCityLevelGround>(*World, Path) : nullptr;
		if (!Ground || Ground->IsEmpty())
		{
			FDreamCityDiagnostic& Diagnostic = OutCity.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = DreamCity::DctCodes::GroundNotFound;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
			Diagnostic.File = File;
			Diagnostic.Line = OutCity.Definition.GroundPosition.Line;
			Diagnostic.Column = OutCity.Definition.GroundPosition.Column;
			Diagnostic.Message = World
				? FString::Printf(TEXT("the city stands on %s, and the level has no actor there with collision to stand on"), *Path)
				: FString::Printf(TEXT("the city stands on %s: compile it in the level that holds it"), *Path);
			return false;
		}
		OutBuilt = BuildCity(OutCity, nullptr, Ground.Get(), Overrides, bOffline, Cache);
		return true;
	}

	template <typename T>
	T* LoadOrCreate(const FString& Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Package = LoadPackage(nullptr, *Path, LOAD_None))
			{
				if (T* Found = FindObject<T>(Package, *Name))
				{
					return Found;
				}
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		if (T* Found = FindObject<T>(Package, *Name))
		{
			return Found;
		}
		return NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	}

	UDreamCityOverrides* LoadOrCreateOverrides(const FString& Path)
	{
		return LoadOrCreate<UDreamCityOverrides>(Path);
	}

	UDreamCityData* LoadOrCreateData(const FString& Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Package = LoadPackage(nullptr, *Path, LOAD_None))
			{
				if (UDreamCityData* Found = FindObject<UDreamCityData>(Package, *Name))
				{
					return Found;
				}
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		if (UDreamCityData* Found = FindObject<UDreamCityData>(Package, *Name))
		{
			return Found;
		}
		return NewObject<UDreamCityData>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	}

#if WITH_EDITOR
	/**
	 * An atlas of distances beside a city's asset, "<asset><Suffix>", Width by Height: drawn again where Print is not Kept, the
	 * print it was drawn from, or it is not there or not of that size or keeping; left as it is where it is. Its package left
	 * dirty for whoever saves the city's; none for an asset in no package of its own.
	 */
	static UTexture2D* KeepAtlas(const UDreamCityData& Data, const TCHAR* Suffix, const int32 Width, const int32 Height, const uint64 Print, const uint64 Kept,
		TFunctionRef<TArray<uint8>()> Draw, const TCHAR* What, const int32 Count)
	{
		const UPackage* Owner = Data.GetOutermost();
		if (!Owner || Owner == GetTransientPackage())
		{
			return nullptr;
		}
		const FString Path = Owner->GetName() + Suffix;
		const FString Name = FPackageName::GetShortName(Path);
		UTexture2D* Atlas = FindObject<UTexture2D>(nullptr, *(Path + TEXT(".") + Name));
		if (!Atlas && FPackageName::DoesPackageExist(Path))
		{
			Atlas = LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		const bool bNew = Atlas == nullptr;
		if (bNew)
		{
			UPackage* Package = CreatePackage(*Path);
			Package->FullyLoad();
			Atlas = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		}
		// Drawn from the same words, faces and drawer, and there: as it is.
		if (bNew || Print != Kept || Atlas->Source.GetSizeX() != Width || Atlas->Source.GetSizeY() != Height
			|| Atlas->CompressionSettings != (DreamCity::Words::bAtlasBC4 ? TC_Alpha : TC_Grayscale))
		{
			const double Started = FPlatformTime::Seconds();
			const TArray<uint8> Texels = Draw();
			Atlas->PreEditChange(nullptr);
			Atlas->Source.Init(Width, Height, 1, 1, TSF_G8, Texels.GetData());
			// One channel of distance, read as it is.
			Atlas->SRGB = false;
			Atlas->CompressionSettings = DreamCity::Words::bAtlasBC4 ? TC_Alpha : TC_Grayscale;
			// Each mip a plain mean of the one above: a cell's texels, on a grid of 128, never mixed with a neighbour's.
			Atlas->MipGenSettings = TMGS_SimpleAverage;
			Atlas->AddressX = TA_Clamp;
			Atlas->AddressY = TA_Clamp;
			Atlas->PostEditChange();
			Atlas->MarkPackageDirty();
			if (bNew)
			{
				FAssetRegistryModule::AssetCreated(Atlas);
			}
			UE_LOG(LogDreamCity, Display, TEXT("Drew %d %s into %s, %d by %d, in %.2f s"), Count, What, *Path, Width, Height, FPlatformTime::Seconds() - Started);
		}
		return Atlas;
	}

	/** A city's own children of Materials, each reading Atlas as its WordsAtlas: made, set again or left as KeepWordMaterials
	 *  says; how many it made or set again. */
	static int32 KeepChildren(const UDreamCityData& Data, const TConstArrayView<FDreamCityWordMaterial> Materials, UTexture2D* Atlas, const TCHAR* What)
	{
		int32 Kept = 0;
		for (const FDreamCityWordMaterial& Each : Materials)
		{
			UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Each.Material), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Parent)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s draws words, but cannot be loaded: %s is not made"), *Each.Material, *Each.Words);
				continue;
			}
			const FString Name = FPackageName::GetShortName(Each.Words);
			const FString ObjectPath = Each.Words + TEXT(".") + Name;
			UMaterialInstanceConstant* Child = FindObject<UMaterialInstanceConstant>(nullptr, *ObjectPath);
			if (!Child && FPackageName::DoesPackageExist(Each.Words))
			{
				Child = LoadObject<UMaterialInstanceConstant>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			const bool bNew = Child == nullptr;
			if (bNew)
			{
				UPackage* Package = CreatePackage(*Each.Words);
				Package->FullyLoad();
				Child = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
			}
			UTexture* Reads = nullptr;
			const bool bReads = Child->GetTextureParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::AtlasParameter), Reads, /*bOveriddenOnly=*/true);
			// And, drawing its words less bold than its parent does, as bold as it says.
			float Bold = -1.0f;
			const bool bBold = Child->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::BoldenParameter), Bold, /*bOveriddenOnly=*/true);
			const bool bBoldAsSaid = Each.Bolden < 0.0f ? !bBold : bBold && Bold == Each.Bolden;
			// And, drawing them only farther off than a raised sign's letters stand near, as near as they stand.
			float Near = 0.0f;
			const bool bNearSaid = Child->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearParameter), Near, /*bOveriddenOnly=*/true);
			const bool bNearAsSaid = Each.bNear ? bNearSaid && Near == DreamCity::RaisedNear : !bNearSaid;
			if (!bNew && Child->Parent == Parent && bReads && Reads == Atlas && bBoldAsSaid && bNearAsSaid)
			{
				continue;
			}
			Child->PreEditChange(nullptr);
			Child->SetParentEditorOnly(Parent);
			Child->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::Words::AtlasParameter), Atlas);
			if (Each.Bolden >= 0.0f)
			{
				Child->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::Words::BoldenParameter), Each.Bolden);
			}
			if (Each.bNear)
			{
				Child->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::Words::NearParameter), DreamCity::RaisedNear);
				Child->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::Words::NearFadeParameter), DreamCity::RaisedFade);
			}
			Child->PostEditChange();
			Child->MarkPackageDirty();
			if (bNew)
			{
				FAssetRegistryModule::AssetCreated(Child);
			}
			++Kept;
		}
		if (Kept > 0)
		{
			UE_LOG(LogDreamCity, Display, TEXT("Made or set again %d of the %d materials %s draws its %s in"), Kept, Materials.Num(), *Data.GetOutermost()->GetName(), What);
		}
		return Kept;
	}
#endif

	UTexture2D* KeepWordAtlas(UDreamCityData& Data, const DreamCity::Words::FAtlas& Laid)
	{
#if WITH_EDITOR
		if (Laid.Cells.IsEmpty())
		{
			Data.WordAtlas.Reset();
			Data.WordAtlasFingerprint = 0;
			return nullptr;
		}
		const uint64 Print = DreamCity::Words::Fingerprint(Laid.Cells, Laid.Shaped);
		UTexture2D* Atlas = KeepAtlas(Data, TEXT("_Words"), Laid.Width, Laid.Height, Print, Data.WordAtlasFingerprint, [&Laid]()
		{
			DreamCity::Words::FAtlas Drawn = Laid;
			DreamCity::Words::Draw(Drawn);
			return MoveTemp(Drawn.Texels);
		}, TEXT("words"), Laid.Cells.Num());
		if (Atlas && (Data.WordAtlas.Get() != Atlas || Data.WordAtlasFingerprint != Print))
		{
			Data.WordAtlas = Atlas;
			Data.WordAtlasFingerprint = Print;
		}
		return Atlas;
#else
		return nullptr;
#endif
	}

	int32 KeepWordMaterials(UDreamCityData& Data)
	{
#if WITH_EDITOR
		return KeepChildren(Data, Data.Expansion.WordMaterials, Data.WordAtlas.Get(), TEXT("words"));
#else
		return 0;
#endif
	}

	UTexture2D* KeepPlateAtlas(UDreamCityData& Data, const DreamCity::Words::FPlateAtlas& Laid)
	{
#if WITH_EDITOR
		if (!Laid.Glyphs.ContainsByPredicate([](const FDreamCityPlateGlyph& Glyph) { return Glyph.Size.X > 0.0f; }))
		{
			Data.PlateAtlas.Reset();
			Data.PlateAtlasFingerprint = 0;
			return nullptr;
		}
		const uint64 Print = DreamCity::Words::PlateFingerprint(Laid.Glyphs);
		UTexture2D* Atlas = KeepAtlas(Data, DreamCity::Words::PlatesSuffix, Laid.Width, Laid.Height, Print, Data.PlateAtlasFingerprint, [&Laid]()
		{
			DreamCity::Words::FPlateAtlas Drawn = Laid;
			DreamCity::Words::Draw(Drawn);
			return MoveTemp(Drawn.Texels);
		}, TEXT("characters of plates"), Laid.Glyphs.Num());
		if (Atlas && (Data.PlateAtlas.Get() != Atlas || Data.PlateAtlasFingerprint != Print))
		{
			Data.PlateAtlas = Atlas;
			Data.PlateAtlasFingerprint = Print;
		}
		return Atlas;
#else
		return nullptr;
#endif
	}

	int32 KeepPlateMaterials(UDreamCityData& Data)
	{
#if WITH_EDITOR
		return KeepChildren(Data, Data.Expansion.PlateMaterials, Data.PlateAtlas.Get(), TEXT("plates"));
#else
		return 0;
#endif
	}

#if WITH_EDITOR
	/** A raised word's mesh written into a static mesh asset at Path, as it was made, in Material: its normals, colours and texture
	 *  coordinates as they are, tangents built from them; no collision, no distance field, no Nanite. Its package left dirty. */
	static UStaticMesh* WriteRaised(const FString& Path, const FDreamCitySurfaceMesh& Surface, const FString& Material)
	{
		const FString Name = FPackageName::GetShortName(Path);
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		const FName Slot(TEXT("Letters"));
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
		TArray<FVertexID> Vertices;
		Vertices.Reserve(Surface.Positions.Num());
		for (const FVector3f& Position : Surface.Positions)
		{
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = Position;
			Vertices.Add(Vertex);
		}
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			// Wound (b - a) x (c - a) out; a static mesh, left-handed, takes (c - a) x (b - a).
			const int32 Corners[3] = { Surface.Indices[Index], Surface.Indices[Index + 2], Surface.Indices[Index + 1] };
			TArray<FVertexInstanceID, TFixedAllocator<3>> Instances;
			for (const int32 Corner : Corners)
			{
				const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Corner]);
				Normals[Instance] = Surface.Normals[Corner];
				UVs.Set(Instance, 0, Surface.UVs[Corner]);
				Colours[Instance] = FVector4f(FLinearColor(Surface.Colors[Corner]));
				Instances.Add(Instance);
			}
			Description.CreateTriangle(Group, Instances);
		}
		Mesh->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = true;
		Build.bUseMikkTSpace = true;
		Build.bGenerateLightmapUVs = false;
		Build.DistanceFieldResolutionScale = 0.0f;
		TArray<FStaticMaterial> Slots;
		Slots.Emplace(LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet), Slot, Slot);
		Mesh->SetStaticMaterials(Slots);
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		UStaticMesh::FCommitMeshDescriptionParams Commit;
		Commit.bMarkPackageDirty = false;
		Commit.bUseHashAsGuid = true;
		Mesh->CommitMeshDescription(0, Commit);
		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = false;
		Mesh->SetNaniteSettings(Nanite);
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Mesh);
		return Mesh;
	}
#endif

	int32 KeepRaisedWords(UDreamCityData& Data, TArray<FDreamCityRaisedWord>& Words, const TConstArrayView<FDreamCityShapedLine> Shaped, const FString& Material)
	{
		int32 Made = 0;
#if WITH_EDITOR
		const UPackage* Owner = Data.GetOutermost();
		const bool bOwned = Owner && Owner != GetTransientPackage();
		const double Started = FPlatformTime::Seconds();
		for (FDreamCityRaisedWord& Word : Words)
		{
			Word.Mesh.Reset();
			if (!bOwned)
			{
				continue;
			}
			// Made from the same word, look, line and faces: the mesh there already.
			const FDreamCityShapedLine* Line = DreamCity::Words::FindShaped(Shaped, Word.Text, Word.Font);
			const FString Path = DreamCity::Raised::MeshPathOf(Owner->GetName(), DreamCity::Raised::Fingerprint(Word, Line));
			const FString Name = FPackageName::GetShortName(Path);
			if (FindObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name)) || FPackageName::DoesPackageExist(Path))
			{
				Word.Mesh = Path;
				continue;
			}
			FDreamCitySurfaceMesh Surface;
			if (DreamCity::Raised::MakeWord(Word.Text, Word.Font, Word.bUpright, Line, DreamCity::Raised::LookOf(Word), Surface))
			{
				WriteRaised(Path, Surface, Material);
				Word.Mesh = Path;
				++Made;
			}
		}
		if (Made > 0)
		{
			UE_LOG(LogDreamCity, Display, TEXT("Made %d of the %d raised words of %s, in %.2f s"), Made, Words.Num(), *Owner->GetName(), FPlatformTime::Seconds() - Started);
		}
#endif
		return Made;
	}
}
