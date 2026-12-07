// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitMeshesCommandlet.h"

#include "DreamCityBuildings.h"
#include "DreamCityFarComponent.h"
#include "DreamCityKitSolids.h"
#include "DreamCityRoundWear.h"
#include "DreamCityLog.h"
#include "DreamCityFarLights.h"
#include "DreamCityFarTraffic.h"
#include "DreamCityNight.h"
#include "DreamCityRoomEvents.h"
#include "DreamCityTrails.h"
#include "Engine/TextureRenderTarget2D.h"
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

	/** A street surface the rounds wear nothing of, by its name: the ground -- a carriageway, a pavement, a kerb, a plaza, a
	 *  park's, the markings and lettering on them -- stays as it is however the city falls apart, and so do glass, water and
	 *  a signal's lamps. A wall, a viaduct, a tunnel, a rail, a lamp's post and a retaining wall's stone wear as walls do. */
	UMaterialInstanceConstant* AsStreet(UMaterialInstanceConstant* Instance)
	{
		static const TSet<FString> Unworn = { TEXT("Ground"), TEXT("Carriageway"), TEXT("Sidewalk"), TEXT("Crossing"), TEXT("Median"), TEXT("Marking"),
			TEXT("MarkingYellow"), TEXT("BusLane"), TEXT("BikeLane"), TEXT("Plaza"), TEXT("Park"), TEXT("Trackbed"), TEXT("Kerb"), TEXT("Lettering"),
			TEXT("ColourPaving"), TEXT("Tactile"), TEXT("Hump"), TEXT("HumpYellow"), TEXT("Water"), TEXT("Glazing"), TEXT("LiftGlass"), TEXT("SignalRed"),
			TEXT("SignalGreen"), TEXT("SignalYellow") };
		if (Unworn.Contains(Instance->GetName().RightChop(3)))
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(DreamCity::RoundWear::Amount), 0.0f);
			Instance->PostEditChange();
		}
		return Instance;
	}

	/** The noise the masters wear by, made before them (DreamCity::RoundWear::Add reads it). */
	bool SaveWearNoise()
	{
		const FString Path = DreamCity::RoundWear::NoisePath;
		return Save(DreamCity::RoundWear::CreateNoise(PackageFor(Path), FName(FPackageName::GetShortName(Path))));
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
		Nanite.bEnabled = !Piece.bDecal && !Piece.bLightOnly;
		Mesh->SetNaniteSettings(Nanite);
		if (Piece.bDecal || Piece.bLightOnly)
		{
			Mesh->PostEditChange();
			return Mesh;
		}

		Mesh->CreateBodySetup();
		AddSolids(*Mesh->GetBodySetup(), Solids);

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
	// -FarOnly: a baked city's far view's master alone, nothing else written (it reads no other).
	const FString FarMaster = FPackageName::ObjectPathToPackageName(FString(DreamCity::Far::MasterPath));
	const FString FarGroundMaster = FPackageName::ObjectPathToPackageName(FString(DreamCity::Far::GroundMasterPath));
	const FString FarLightsMaster = FPackageName::ObjectPathToPackageName(FString(DreamCity::Far::LightsMasterPath));
	const FString FarTrafficMaster = FPackageName::ObjectPathToPackageName(FString(DreamCity::Far::TrafficMasterPath));
	const FString FarLite = FPackageName::ObjectPathToPackageName(FString(DreamCity::Far::LiteInstancePath));
	if (FParse::Param(*Params, TEXT("FarOnly")))
	{
		// It reads the time of day from the collection as it is, its parameters' identities kept.
		UMaterialParameterCollection* Kept = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		UMaterial* Buildings = CreateFarMaster(PackageFor(FarMaster), FName(FPackageName::GetShortName(FarMaster)), Kept);
		const bool bBuildings = Save(Buildings) && Save(CreateFarLiteInstance(PackageFor(FarLite), FName(FPackageName::GetShortName(FarLite)), Buildings));
		const bool bGround = Save(CreateFarGroundMaster(PackageFor(FarGroundMaster), FName(FPackageName::GetShortName(FarGroundMaster))));
		const bool bLights = Save(CreateFarLightsMaster(PackageFor(FarLightsMaster), FName(FPackageName::GetShortName(FarLightsMaster)), Kept));
		const bool bTraffic = Save(CreateFarTrafficMaster(PackageFor(FarTrafficMaster), FName(FPackageName::GetShortName(FarTrafficMaster)), Kept));
		return bBuildings && bGround && bLights && bTraffic ? 0 : 1;
	}
	// -FacesOnly: the faces' master and the street surfaces made from it alone (FacesMasterPath), of the collection and the
	// functions as they are.
	if (FParse::Param(*Params, TEXT("FacesOnly")))
	{
		const auto Load = [](const TCHAR* Path) { return LoadObject<UMaterialFunction>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path))); };
		UMaterialParameterCollection* Kept = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		UMaterialFunction* KeptWeather = Load(WeatherFunctionPath);
		UMaterialFunction* KeptSeason = Load(SeasonFunctionPath);
		if (!Kept || !KeptWeather || !KeptSeason)
		{
			UE_LOG(LogDreamCity, Error, TEXT("the collection, the weather's or the season's function is not there: make them all again"));
			return 1;
		}
		UMaterial* Faces = CreateFacesMaster(PackageFor(FacesMasterPath), FName(FPackageName::GetShortName(FacesMasterPath)), false, Kept, KeptWeather, KeptSeason);
		Failed += Save(Faces) ? 0 : 1;
		UMaterial* RoofFaces = CreateFacesMaster(PackageFor(RoofFacesMasterPath), FName(FPackageName::GetShortName(RoofFacesMasterPath)), true, Kept, KeptWeather, KeptSeason);
		Failed += Save(RoofFaces) ? 0 : 1;
		for (const TPair<FString, FSurfaceLook>& Each : StreetLooks())
		{
			if (IsFaceStreet(Each.Key))
			{
				Failed += Save(CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), Faces, Each.Value)) ? 0 : 1;
			}
		}
		for (const TPair<FString, FRoofLook>& Each : StreetPatterns())
		{
			if (IsFaceStreet(Each.Key))
			{
				Failed += Save(CreateRoofInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), RoofFaces, Each.Value)) ? 0 : 1;
			}
		}
		return Failed == 0 ? 0 : 1;
	}
	// -WearOnly: the wear's noise, the masters that wear as the rounds go on (DreamCity::RoundWear) and the street surfaces
	// made from them alone, of the collection, the functions and the atlas of no words as they are.
	if (FParse::Param(*Params, TEXT("WearOnly")))
	{
		const auto Load = [](const TCHAR* Path) { return LoadObject<UMaterialFunction>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path))); };
		UMaterialParameterCollection* Kept = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		UMaterialFunction* KeptWeather = Load(WeatherFunctionPath);
		UMaterialFunction* KeptSeason = Load(SeasonFunctionPath);
		UMaterialFunction* KeptWords = Load(WordsFunctionPath);
		UTexture2D* KeptNoWords = LoadObject<UTexture2D>(nullptr, *(FString(NoWordsPath) + TEXT(".") + FPackageName::GetShortName(NoWordsPath)));
		if (!Kept || !KeptWeather || !KeptSeason || !KeptWords || !KeptNoWords)
		{
			UE_LOG(LogDreamCity, Error, TEXT("the collection, a function or the atlas of no words is not there: make them all again"));
			return 1;
		}
		Failed += SaveWearNoise() ? 0 : 1;
		const auto Named = [](const TCHAR* Path) { return FName(FPackageName::GetShortName(Path)); };
		UMaterial* WornMaster = CreateMaster(PackageFor(MasterPath), Named(MasterPath), Kept, KeptWeather, KeptSeason);
		UMaterial* Faces = CreateFacesMaster(PackageFor(FacesMasterPath), Named(FacesMasterPath), false, Kept, KeptWeather, KeptSeason);
		UMaterial* Roof = CreateRoofMaster(PackageFor(RoofMasterPath), Named(RoofMasterPath), Kept, KeptWeather, KeptSeason);
		UMaterial* RoofFaces = CreateFacesMaster(PackageFor(RoofFacesMasterPath), Named(RoofFacesMasterPath), true, Kept, KeptWeather, KeptSeason);
		for (UMaterial* Each : { WornMaster, Faces, Roof, RoofFaces,
			CreateWordsMaster(PackageFor(WordsMasterPath), Named(WordsMasterPath), Kept, KeptWeather, KeptWords, KeptNoWords),
			CreateRaisedMaster(PackageFor(RaisedMasterPath), Named(RaisedMasterPath), Kept, KeptWeather, KeptSeason) })
		{
			Failed += Save(Each) ? 0 : 1;
		}
		for (const TPair<FString, FSurfaceLook>& Each : StreetLooks())
		{
			const bool bFace = IsFaceStreet(Each.Key);
			Failed += Save(AsStreet(CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), bFace ? Faces : WornMaster, Each.Value))) ? 0 : 1;
		}
		for (const TPair<FString, FRoofLook>& Each : StreetPatterns())
		{
			const bool bFace = IsFaceStreet(Each.Key);
			Failed += Save(AsStreet(CreateRoofInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), bFace ? RoofFaces : Roof, Each.Value))) ? 0 : 1;
		}
		return Failed == 0 ? 0 : 1;
	}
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
	// The trodden ground's, before the season reads it.
	UMaterialFunction* TrailsFunction = nullptr;
	// The trodden ground's map, its passes' materials and the function a material reads it with, keeping its outputs' identities.
	{
		const FString MapPackage = FPackageName::ObjectPathToPackageName(FString(DreamCity::Trails::MapPath));
		const FString FunctionPackage = FPackageName::ObjectPathToPackageName(FString(DreamCity::Trails::FunctionPath));
		const FFunctionIds TrailsIds = IdsOnDisk(FunctionPackage);
		UTextureRenderTarget2D* TrailsMap = CreateTrailsMap(PackageFor(MapPackage), FName(FPackageName::GetShortName(MapPackage)));
		Failed += Save(TrailsMap) ? 0 : 1;
		TrailsFunction = CreateTrailsFunction(PackageFor(FunctionPackage), FName(FPackageName::GetShortName(FunctionPackage)), Parameters, TrailsMap);
		KeepIds(*TrailsFunction, TrailsIds);
		Failed += Save(TrailsFunction) ? 0 : 1;
		const FString BendPackage = FPackageName::ObjectPathToPackageName(FString(DreamCity::Trails::BendFunctionPath));
		const FFunctionIds BendIds = IdsOnDisk(BendPackage);
		UMaterialFunction* Bend = CreateTrailBendFunction(PackageFor(BendPackage), FName(FPackageName::GetShortName(BendPackage)), TrailsFunction);
		KeepIds(*Bend, BendIds);
		Failed += Save(Bend) ? 0 : 1;
	}
	// The weather, worked out in one place for the masters and for a pack's own materials alike.
	UMaterialFunction* Weather = Kept(CreateWeatherFunction(PackageFor(WeatherFunctionPath), FName(FPackageName::GetShortName(WeatherFunctionPath)), Parameters), Ids, WeatherFunctionPath);
	Failed += Save(Weather) ? 0 : 1;
	// The season, worked out in one place too, before the weather; its weights for a material's own use; and the two in one.
	UMaterialFunction* Season = Kept(CreateSeasonFunction(PackageFor(SeasonFunctionPath), FName(FPackageName::GetShortName(SeasonFunctionPath)), Parameters, TrailsFunction), Ids, SeasonFunctionPath);
	Failed += Save(Season) ? 0 : 1;
	Failed += Save(Kept(CreateSeasonWeightsFunction(PackageFor(SeasonWeightsFunctionPath), FName(FPackageName::GetShortName(SeasonWeightsFunctionPath)), Parameters), Ids,
		SeasonWeightsFunctionPath)) ? 0 : 1;
	Failed += Save(Kept(CreateNatureFunction(PackageFor(NatureFunctionPath), FName(FPackageName::GetShortName(NatureFunctionPath)), Season, Weather), Ids, NatureFunctionPath)) ? 0 : 1;
	Failed += SaveWearNoise() ? 0 : 1;
	UMaterial* Master = CreateMaster(PackageFor(MasterPath), FName(FPackageName::GetShortName(MasterPath)), Parameters, Weather, Season);
	Failed += Save(Master) ? 0 : 1;
	UMaterial* FacesMaster = CreateFacesMaster(PackageFor(FacesMasterPath), FName(FPackageName::GetShortName(FacesMasterPath)), false, Parameters, Weather, Season);
	Failed += Save(FacesMaster) ? 0 : 1;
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
	// And the master of a raised sign's letters, lit in their instance's tint and faded out near their cull distance.
	UMaterial* RaisedMaster = CreateRaisedMaster(PackageFor(RaisedMasterPath), FName(FPackageName::GetShortName(RaisedMasterPath)), Parameters, Weather, Season);
	Failed += Save(RaisedMaster) ? 0 : 1;
	// How a vehicle is painted and its lamps lit, for a vehicle's own materials; and the masters of its paint, its lamps and its
	// glass, near and far.
	{
		using namespace DreamCity::Traffic;
		UMaterialFunction* Vehicle = Kept(CreateVehicleFunction(PackageFor(VehicleFunctionPath), FName(FPackageName::GetShortName(VehicleFunctionPath))), Ids, VehicleFunctionPath);
		Failed += Save(Vehicle) ? 0 : 1;
		Failed += Save(CreateVehiclePaintMaster(PackageFor(VehiclePaintMasterPath), FName(FPackageName::GetShortName(VehiclePaintMasterPath)), Vehicle, Weather)) ? 0 : 1;
		Failed += Save(CreateVehicleLampsMaster(PackageFor(VehicleLampsMasterPath), FName(FPackageName::GetShortName(VehicleLampsMasterPath)), Vehicle, Weather)) ? 0 : 1;
		UMaterial* Glass = CreateVehicleGlassMaster(PackageFor(VehicleGlassMasterPath), FName(FPackageName::GetShortName(VehicleGlassMasterPath)), Vehicle, Weather);
		Failed += Save(Glass) ? 0 : 1;
		// A shop's front made clear as its room is shown behind it: the same thin pane, letting nearly all through.
		const FString ShopGlass = DreamCity::Interiors::ShopGlassMaterial;
		Failed += Save(CreateShopGlassInstance(PackageFor(ShopGlass), FName(FPackageName::GetShortName(ShopGlass)), Glass)) ? 0 : 1;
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
	// A baked city's far view's master (DreamCityFarComponent.h).
	UMaterial* FarBuildings = CreateFarMaster(PackageFor(FarMaster), FName(FPackageName::GetShortName(FarMaster)), Parameters);
	Failed += Save(FarBuildings) ? 0 : 1;
	Failed += Save(CreateFarLiteInstance(PackageFor(FarLite), FName(FPackageName::GetShortName(FarLite)), FarBuildings)) ? 0 : 1;
	Failed += Save(CreateFarGroundMaster(PackageFor(FarGroundMaster), FName(FPackageName::GetShortName(FarGroundMaster)))) ? 0 : 1;
	Failed += Save(CreateFarLightsMaster(PackageFor(FarLightsMaster), FName(FPackageName::GetShortName(FarLightsMaster)), Parameters)) ? 0 : 1;
	Failed += Save(CreateFarTrafficMaster(PackageFor(FarTrafficMaster), FName(FPackageName::GetShortName(FarTrafficMaster)), Parameters)) ? 0 : 1;
	// The screens' master, and the instance a kit names: as the master is.
	UMaterial* ScreenMaster = CreateScreenMaster(PackageFor(ScreenMasterPath), FName(FPackageName::GetShortName(ScreenMasterPath)), Parameters);
	Failed += Save(ScreenMaster) ? 0 : 1;
	{
		UMaterialInstanceConstant* Screen = NewObject<UMaterialInstanceConstant>(PackageFor(ScreenPath), FName(FPackageName::GetShortName(ScreenPath)), RF_Public | RF_Standalone);
		Screen->SetParentEditorOnly(ScreenMaster);
		Screen->PostEditChange();
		Failed += Save(Screen) ? 0 : 1;
	}
	// A hologram's master, light alone added over what is behind it.
	UMaterial* HologramMaster = CreateHologramMaster(PackageFor(HologramMasterPath), FName(FPackageName::GetShortName(HologramMasterPath)), Parameters);
	Failed += Save(HologramMaster) ? 0 : 1;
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
		// A column's wrap of light is of the screens' master, its colours full, dim by day and bright at night, each picture
		// held six seconds; a hologram's light of its own master.
		if (Surface == ESurface::LedWrap)
		{
			UMaterialInstanceConstant* Wrap = NewObject<UMaterialInstanceConstant>(PackageFor(Path), FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
			Wrap->SetParentEditorOnly(ScreenMaster);
			Wrap->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Saturation")), 0.85f);
			Wrap->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Day")), 1.2f);
			Wrap->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("AtNight")), 5.0f);
			Wrap->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Hold")), 6.0f);
			Wrap->PostEditChange();
			Materials.Add(Surface, Wrap);
			Failed += Save(Wrap) ? 0 : 1;
			continue;
		}
		if (Surface == ESurface::Hologram)
		{
			UMaterialInstanceConstant* Light = NewObject<UMaterialInstanceConstant>(PackageFor(Path), FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
			Light->SetParentEditorOnly(HologramMaster);
			Light->PostEditChange();
			Materials.Add(Surface, Light);
			Failed += Save(Light) ? 0 : 1;
			continue;
		}
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Path), FName(FPackageName::GetShortName(Path)), Master, LookOf(Surface));
		Materials.Add(Surface, Instance);
		Failed += Save(Instance) ? 0 : 1;
	}
	for (const TPair<FString, FSurfaceLook>& Each : StreetLooks())
	{
		const bool bFace = IsFaceStreet(Each.Key);
		UMaterialInstanceConstant* Instance = AsStreet(CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)), bFace ? FacesMaster : Master, Each.Value));
		Failed += Save(Instance) ? 0 : 1;
	}
	// A sign's letters of the letters' master, which reads them from a city's atlas of words; an ad's words written as
	// triangles, where the atlas has no room for them, of the master.
	// A raised sign's letters, of their own master.
	for (const TPair<FString, FSurfaceLook>& Each : SignLooks())
	{
		const bool bLetters = !FPackageName::GetShortName(Each.Key).StartsWith(TEXT("MI_AdWords"));
		const bool bRaised = Each.Key == DreamCity::RaisedLettersMaterial;
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Each.Key), FName(FPackageName::GetShortName(Each.Key)),
			bRaised ? RaisedMaster : bLetters ? WordsMaster : Master, Each.Value);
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
	// And the street surfaces laid in blocks, a face of them (a retaining wall's stone) of the master answering no decal.
	UMaterial* RoofFacesMaster = CreateFacesMaster(PackageFor(RoofFacesMasterPath), FName(FPackageName::GetShortName(RoofFacesMasterPath)), true, Parameters, Weather, Season);
	Failed += Save(RoofFacesMaster) ? 0 : 1;
	for (const TPair<FString, FRoofLook>& Street : StreetPatterns())
	{
		const bool bFace = IsFaceStreet(Street.Key);
		UMaterialInstanceConstant* Instance = AsStreet(CreateRoofInstance(PackageFor(Street.Key), FName(FPackageName::GetShortName(Street.Key)), bFace ? RoofFacesMaster : RoofMaster,
			Street.Value));
		Failed += Save(Instance) ? 0 : 1;
	}

	TArray<FKitPiece> Pieces = TowerPieces();
	Pieces.Append(KyotoPieces());
	Pieces.Append(MedievalPieces());
	Pieces.Append(StreetPieces());
	Pieces.Append(InteriorPieces());
	Pieces.Append(TransitPieces());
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
