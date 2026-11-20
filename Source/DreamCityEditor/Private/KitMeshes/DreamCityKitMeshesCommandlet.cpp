// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitMeshesCommandlet.h"

#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityWalkBake.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "KitMeshes/DreamCityKitPieces.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCity::KitMeshes
{
	FString FKitPiece::MeshPath() const
	{
		return FString::Printf(TEXT("/DreamCity/Kits/%s/SM_%s"), *Kit, *Slot.ToString());
	}
}

namespace DreamCityKitMeshesCommandletPrivate
{
	using namespace DreamCity::KitMeshes;

	/**
	 * The package at Path, to be written from scratch: what its file on disk holds is never read, and an asset of its
	 * name already loaded is moved out of the way.
	 */
	UPackage* PackageFor(const FString& Path)
	{
		UPackage* Package = CreatePackage(*Path);
		if (UObject* Old = StaticFindObjectFast(UObject::StaticClass(), Package, FName(FPackageName::GetShortName(Path))))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		Package->MarkAsFullyLoaded();
		return Package;
	}

	/** How tall each storey of what a body meets of a piece is, cm: a car stands within the first, a bus within two. */
	constexpr double SolidStorey = 200.0;

	/** Two storeys' boxes this near alike across are one, cm. */
	constexpr double SolidAlike = 0.01;

	/**
	 * What a body meets of a piece: for each storey of SolidStorey up from its foot, a box round what it has there -- its
	 * faces cut at the storey's floor and ceiling -- and storeys alike across one box. A lamp's post is a box up to its arm,
	 * and its arm one over it; a wall one box from its foot to its top; nothing where a storey has nothing.
	 */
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

	/** The identities of the inputs and outputs of the function saved at Path, none where there is none: the one thing read of
	 *  what is on disk, so a material that calls the function still finds them once it is made again (KeepIds). */
	FFunctionIds IdsOnDisk(const FString& Path)
	{
		if (!FPackageName::DoesPackageExist(Path))
		{
			return FFunctionIds();
		}
		const UMaterialFunction* Old = LoadObject<UMaterialFunction>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)));
		return Old ? IdsOf(*Old) : FFunctionIds();
	}

	/** A function made again, given the identities its inputs and outputs had. */
	UMaterialFunction* Kept(UMaterialFunction* Function, const TMap<FString, FFunctionIds>& Ids, const TCHAR* Path)
	{
		if (Function && Ids.Contains(Path))
		{
			KeepIds(*Function, Ids[Path]);
		}
		return Function;
	}

	bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		return bSaved;
	}

	/**
	 * A piece made into a static mesh: Nanite, which turns the faces of a mirrored instance back out where an instanced
	 * mesh without it would draw them inside out, and boxes to collide with, storey by storey (SolidsOf) -- but a decal,
	 * which Nanite cannot draw and nothing collides with.
	 */
	UStaticMesh* CreateMesh(const FKitPiece& Piece, const TMap<ESurface, UMaterialInterface*>& Materials, int32& OutTriangles)
	{
		FPieceBuilder Builder(Piece.Forward, Piece.Up, Piece.Pivot);
		Piece.Build(Builder);
		OutTriangles = Builder.NumTriangles();
		FMeshDescription Description = Builder.MakeMeshDescription();
		const TArray<FBox> Solids = SolidsOf(Description);

		const FString Path = Piece.MeshPath();
		UStaticMesh* Mesh = NewObject<UStaticMesh>(PackageFor(Path), FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
		Mesh->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = true;
		Build.bUseMikkTSpace = true;
		Build.bGenerateLightmapUVs = false;
		Build.bRemoveDegenerates = true;

		// One material slot per surface, in the order of the polygon groups, which name them.
		const TArray<ESurface> Surfaces = Builder.SurfacesUsed();
		TArray<FStaticMaterial> Slots;
		for (const ESurface Surface : Surfaces)
		{
			FStaticMaterial& Slot = Slots.Emplace_GetRef(Materials.FindRef(Surface), FName(SurfaceName(Surface)), FName(SurfaceName(Surface)));
			Slot.UVChannelData = FMeshUVChannelInfo(1.0f);
		}
		Mesh->SetStaticMaterials(Slots);
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		UStaticMesh::FCommitMeshDescriptionParams Commit;
		Commit.bMarkPackageDirty = false;
		Commit.bUseHashAsGuid = true;
		Mesh->CommitMeshDescription(0, Commit);
		for (int32 Section = 0; Section < Surfaces.Num(); ++Section)
		{
			Mesh->GetSectionInfoMap().Set(0, Section, FMeshSectionInfo(Section));
		}
		Mesh->GetOriginalSectionInfoMap().CopyFrom(Mesh->GetSectionInfoMap());

		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = !Piece.bDecal;
		Mesh->SetNaniteSettings(Nanite);
		if (Piece.bDecal)
		{
			Mesh->PostEditChange();
			return Mesh;
		}

		Mesh->CreateBodySetup();
		UBodySetup* Body = Mesh->GetBodySetup();
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		for (const FBox& Solid : Solids)
		{
			const FVector Extent = Solid.GetSize();
			FKBoxElem Box(static_cast<float>(Extent.X), static_cast<float>(Extent.Y), static_cast<float>(Extent.Z));
			Box.Center = Solid.GetCenter();
			Body->AggGeom.BoxElems.Add(Box);
		}

		Mesh->PostEditChange();
		return Mesh;
	}
}

UDreamCityKitMeshesCommandlet::UDreamCityKitMeshesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityKitMeshesCommandlet::Main(const FString& Params)
{
	using namespace DreamCityKitMeshesCommandletPrivate;

	FString Filename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(FString(MasterPath), Filename))
	{
		UE_LOG(LogDreamCity, Error, TEXT("/DreamCity/ is not mounted: the plugin's content cannot be written"));
		return 1;
	}

	int32 Failed = 0;
	// The functions as they are now, read before anything is made again: each made again keeps its inputs' and outputs'
	// identities, so what calls it -- the masters, a pack's own materials -- still finds them.
	TMap<FString, FFunctionIds> Ids;
	for (const TCHAR* Path : { WeatherFunctionPath, SeasonFunctionPath, SeasonWeightsFunctionPath, NatureFunctionPath, WindowFunctionPath, WordsFunctionPath,
		DreamCity::Traffic::VehicleFunctionPath })
	{
		Ids.Add(Path, IdsOnDisk(Path));
	}
	// The time of day and the weather every material reads, then the masters reading them.
	const FString ParametersPath = FPackageName::ObjectPathToPackageName(FString(DreamCity::Night::CollectionPath));
	UMaterialParameterCollection* Parameters = CreateParameters(PackageFor(ParametersPath), FName(FPackageName::GetShortName(ParametersPath)));
	Failed += Save(Parameters) ? 0 : 1;
	// The weather, worked out in one place for the masters and for a pack's own materials alike.
	UMaterialFunction* Weather = Kept(CreateWeatherFunction(PackageFor(WeatherFunctionPath), FName(FPackageName::GetShortName(WeatherFunctionPath)), Parameters), Ids, WeatherFunctionPath);
	Failed += Save(Weather) ? 0 : 1;
	// The season, worked out in one place too, before the weather; its weights for a material's own use; and the two in one.
	UMaterialFunction* Season = Kept(CreateSeasonFunction(PackageFor(SeasonFunctionPath), FName(FPackageName::GetShortName(SeasonFunctionPath)), Parameters), Ids, SeasonFunctionPath);
	Failed += Save(Season) ? 0 : 1;
	Failed += Save(Kept(CreateSeasonWeightsFunction(PackageFor(SeasonWeightsFunctionPath), FName(FPackageName::GetShortName(SeasonWeightsFunctionPath)), Parameters), Ids,
		SeasonWeightsFunctionPath)) ? 0 : 1;
	Failed += Save(Kept(CreateNatureFunction(PackageFor(NatureFunctionPath), FName(FPackageName::GetShortName(NatureFunctionPath)), Season, Weather), Ids, NatureFunctionPath)) ? 0 : 1;
	UMaterial* Master = CreateMaster(PackageFor(MasterPath), FName(FPackageName::GetShortName(MasterPath)), Parameters, Weather, Season);
	Failed += Save(Master) ? 0 : 1;
	// How the masters light a window, for a pack's own window material.
	Failed += Save(Kept(CreateWindowFunction(PackageFor(WindowFunctionPath), FName(FPackageName::GetShortName(WindowFunctionPath)), Parameters), Ids, WindowFunctionPath)) ? 0 : 1;
	// How a city's words are read from its atlas, with none of its own an atlas of nothing; and the master of a sign's
	// letters, the master's own code reading them.
	UTexture2D* NoWords = CreateNoWords(PackageFor(NoWordsPath), FName(FPackageName::GetShortName(NoWordsPath)));
	Failed += Save(NoWords) ? 0 : 1;
	UMaterialFunction* Words = Kept(CreateWordsFunction(PackageFor(WordsFunctionPath), FName(FPackageName::GetShortName(WordsFunctionPath)), NoWords), Ids, WordsFunctionPath);
	Failed += Save(Words) ? 0 : 1;
	UMaterial* WordsMaster = CreateWordsMaster(PackageFor(WordsMasterPath), FName(FPackageName::GetShortName(WordsMasterPath)), Parameters, Weather, Words, NoWords);
	Failed += Save(WordsMaster) ? 0 : 1;
	// How a vehicle is painted and its lamps lit, for a vehicle's own materials; and the masters of its paint, its lamps and its
	// glass, near and far.
	{
		using namespace DreamCity::Traffic;
		UMaterialFunction* Vehicle = Kept(CreateVehicleFunction(PackageFor(VehicleFunctionPath), FName(FPackageName::GetShortName(VehicleFunctionPath))), Ids, VehicleFunctionPath);
		Failed += Save(Vehicle) ? 0 : 1;
		Failed += Save(CreateVehiclePaintMaster(PackageFor(VehiclePaintMasterPath), FName(FPackageName::GetShortName(VehiclePaintMasterPath)), Vehicle, Weather)) ? 0 : 1;
		Failed += Save(CreateVehicleLampsMaster(PackageFor(VehicleLampsMasterPath), FName(FPackageName::GetShortName(VehicleLampsMasterPath)), Vehicle, Weather)) ? 0 : 1;
		Failed += Save(CreateVehicleGlassMaster(PackageFor(VehicleGlassMasterPath), FName(FPackageName::GetShortName(VehicleGlassMasterPath)), Vehicle, Weather)) ? 0 : 1;
		Failed += Save(CreateVehicleGlassFarMaster(PackageFor(VehicleGlassFarMasterPath), FName(FPackageName::GetShortName(VehicleGlassFarMasterPath)), Vehicle, Weather)) ? 0 : 1;
	}
	// The ground's decals: oil, grime, a patch, a puddle and a gutter's grime, oil the Stain surface's.
	TMap<ESurface, UMaterialInterface*> Materials;
	UMaterial* DecalMaster = CreateDecalMaster(PackageFor(DecalMasterPath), FName(FPackageName::GetShortName(DecalMasterPath)), Weather);
	Failed += Save(DecalMaster) ? 0 : 1;
	for (const TPair<FString, FDecalLook>& Each : DecalLooks())
	{
		UMaterialInstanceConstant* Instance = CreateDecalInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), DecalMaster, Each.Value);
		Failed += Save(Instance) ? 0 : 1;
		if (Each.Key == SurfaceMaterialPath(ESurface::Stain))
		{
			Materials.Add(ESurface::Stain, Instance);
		}
	}
	// The crowd's walks' master, every baked walk an instance of it.
	const FString WalkMaster = FPackageName::ObjectPathToPackageName(FString(DreamCity::Crowd::WalkMasterPath));
	Failed += Save(CreateCrowdWalkMaster(PackageFor(WalkMaster), FName(FPackageName::GetShortName(WalkMaster)))) ? 0 : 1;
	// The screens' master, and the instance a kit names: as the master is.
	UMaterial* ScreenMaster = CreateScreenMaster(PackageFor(ScreenMasterPath), FName(FPackageName::GetShortName(ScreenMasterPath)), Parameters);
	Failed += Save(ScreenMaster) ? 0 : 1;
	{
		UMaterialInstanceConstant* Screen = NewObject<UMaterialInstanceConstant>(PackageFor(ScreenPath), FName(FPackageName::GetShortName(ScreenPath)), RF_Public | RF_Standalone);
		Screen->SetParentEditorOnly(ScreenMaster);
		Screen->PostEditChange();
		Failed += Save(Screen) ? 0 : 1;
	}
	// The piers' panels of light (the LightPanel street surface): the screens' master, their colours full, dim by day and
	// glowing at night, each held half a minute.
	{
		const FString Path = TEXT("/DreamCity/Materials/Streets/MI_LightPanel");
		UMaterialInstanceConstant* Panel = NewObject<UMaterialInstanceConstant>(PackageFor(Path), FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
		Panel->SetParentEditorOnly(ScreenMaster);
		Panel->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Saturation")), 0.9f);
		Panel->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Day")), 0.25f);
		Panel->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("AtNight")), 4.0f);
		Panel->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Hold")), 30.0f);
		Panel->PostEditChange();
		Failed += Save(Panel) ? 0 : 1;
	}

	// The advertisements' master, and the instances each atlas's own are made of: for a face lit no way, from behind and from
	// the front (DreamCity::Adverts).
	UMaterial* AdMaster = CreateAdMaster(PackageFor(AdMasterPath), FName(FPackageName::GetShortName(AdMasterPath)), Parameters, Words, NoWords);
	Failed += Save(AdMaster) ? 0 : 1;
	// The fallen leaves near the view (DreamCityLeaves.h): what their Niagara systems draw each leaf with.
	Failed += Save(CreateLeafMaster(PackageFor(LeafMasterPath), FName(FPackageName::GetShortName(LeafMasterPath)), Parameters)) ? 0 : 1;
	for (const TPair<FString, FAdLook>& Each : AdLooks())
	{
		Failed += Save(CreateAdInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), AdMaster, Each.Value)) ? 0 : 1;
	}

	for (int32 Index = 0; Index < static_cast<int32>(ESurface::Num); ++Index)
	{
		const ESurface Surface = static_cast<ESurface>(Index);
		const FString Path = SurfaceMaterialPath(Surface);
		if (Surface == ESurface::Stain)
		{
			continue;
		}
		// A shelter's lightbox is of the ads' master, showing no picture of its own: its panel, lit. The picture a city shows
		// there is drawn in front of it, where its profile marks the face point("ad").
		if (Surface == ESurface::Lightbox)
		{
			UMaterialInstanceConstant* Lightbox = CreateAdInstance(PackageFor(Path), FName(FPackageName::GetShortName(Path)), AdMaster, BlankLightboxLook());
			Materials.Add(Surface, Lightbox);
			Failed += Save(Lightbox) ? 0 : 1;
			continue;
		}
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Path), FName(FPackageName::GetShortName(Path)), Master, LookOf(Surface));
		Materials.Add(Surface, Instance);
		Failed += Save(Instance) ? 0 : 1;
	}
	for (const TPair<FString, FSurfaceLook>& Each : StreetLooks())
	{
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), Master, Each.Value);
		Failed += Save(Instance) ? 0 : 1;
	}
	// A sign's letters of the letters' master, which reads them from a city's atlas of words; an ad's words written as
	// triangles, where the atlas has no room for them, of the master.
	for (const TPair<FString, FSurfaceLook>& Each : SignLooks())
	{
		const bool bLetters = !FPackageName::GetShortName(Each.Key).StartsWith(TEXT("MI_AdWords"));
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), bLetters ? WordsMaster : Master, Each.Value);
		Failed += Save(Instance) ? 0 : 1;
	}
	// The streets' paint, decals of the paint master.
	UMaterial* PaintMaster = CreatePaintMaster(PackageFor(PaintMasterPath), FName(FPackageName::GetShortName(PaintMasterPath)), Weather);
	Failed += Save(PaintMaster) ? 0 : 1;
	for (const TPair<FString, FPaintLook>& Each : PaintLooks())
	{
		UMaterialInstanceConstant* Instance = CreatePaintInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), PaintMaster, Each.Value);
		Failed += Save(Instance) ? 0 : 1;
	}

	// The tiled roofs a game draws flat (the kits' Flat materials).
	UMaterial* RoofMaster = CreateRoofMaster(PackageFor(RoofMasterPath), FName(FPackageName::GetShortName(RoofMasterPath)), Parameters, Weather, Season);
	Failed += Save(RoofMaster) ? 0 : 1;
	for (const TPair<FString, FRoofLook>& Roof : RoofLooks())
	{
		UMaterialInstanceConstant* Instance = CreateRoofInstance(PackageFor(Roof.Key), FName(FPackageName::GetShortName(Roof.Key)), RoofMaster, Roof.Value);
		Failed += Save(Instance) ? 0 : 1;
	}
	// And the street surfaces laid in blocks.
	for (const TPair<FString, FRoofLook>& Street : StreetPatterns())
	{
		UMaterialInstanceConstant* Instance = CreateRoofInstance(PackageFor(Street.Key), FName(FPackageName::GetShortName(Street.Key)), RoofMaster, Street.Value);
		Failed += Save(Instance) ? 0 : 1;
	}

	TArray<FKitPiece> Pieces = TowerPieces();
	Pieces.Append(KyotoPieces());
	Pieces.Append(MedievalPieces());
	Pieces.Append(StreetPieces());
	for (const FKitPiece& Piece : Pieces)
	{
		int32 Triangles = 0;
		UStaticMesh* Mesh = CreateMesh(Piece, Materials, Triangles);
		UE_LOG(LogDreamCity, Display, TEXT("%s: %d triangles, %s"), *Piece.MeshPath(), Triangles, *Mesh->GetBoundingBox().ToString());
		Failed += Save(Mesh) ? 0 : 1;
	}

	if (Failed > 0)
	{
		UE_LOG(LogDreamCity, Error, TEXT("%d assets could not be saved"), Failed);
	}
	return Failed > 0 ? 1 : 0;
}
