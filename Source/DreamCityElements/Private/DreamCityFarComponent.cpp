// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarComponent.h"

#include "Async/Async.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawing.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityFarFacades.h"
#include "DreamCityLog.h"
#include "DreamCityNight.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/ScopeExit.h"
#include "StaticMeshAttributes.h"
#include "TextureResource.h"

DECLARE_STATS_GROUP(TEXT("DreamCityFar"), STATGROUP_DreamCityFar, STATCAT_Advanced);
DECLARE_CYCLE_STAT(TEXT("Far view tick"), STAT_DreamCityFarTick, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Boxes and roofs"), STAT_DreamCityFarBoxes, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Ground patches"), STAT_DreamCityFarGround, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Lights"), STAT_DreamCityFarLights, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Traffic bands"), STAT_DreamCityFarBands, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Cells drawn"), STAT_DreamCityFarDrawn, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Cells hidden in"), STAT_DreamCityFarHidden, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Memory, KB"), STAT_DreamCityFarMemory, STATGROUP_DreamCityFar);
DECLARE_DWORD_COUNTER_STAT(TEXT("Cells' texels written"), STAT_DreamCityFarTexels, STATGROUP_DreamCityFar);

namespace DreamCityFarComponentPrivate
{
	TAutoConsoleVariable<int32> CVarBuildings(TEXT("DreamCity.Far.Buildings"), 1,
		TEXT("Whether a city's far view draws its buildings (Far.md): 1, as it does; 0, not -- to see what they cost."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarGround(TEXT("DreamCity.Far.Ground"), 1,
		TEXT("Whether a city's far view draws its ground (Far.md): 1, as it does; 0, not -- to see what it costs."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarLights(TEXT("DreamCity.Far.Lights"), 1,
		TEXT("Whether a city's far view draws its lights (Far.md): 1, as it does; 0, not -- to see what they cost."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarTraffic(TEXT("DreamCity.Far.Traffic"), 1,
		TEXT("Whether a city's far view draws its traffic (Far.md): 1, as it does; 0, not -- to see what it costs."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarQuality(TEXT("DreamCity.Far.Quality"), DreamCity::Far::Auto,
		TEXT("How much of a city's far view is drawn (Far.md, Its settings): 0 none; 1 light (its boxes in bands, lit by the share of their windows; its ground; its street and aviation lights); 2 full; 3 graded (as full: its grades far away are not made yet); -1 as the project says (Dream City Far View), else as sg.ViewDistanceQuality (0 and 1 light, 2 full, 3 graded). No higher than its city's actor allows."),
		ECVF_Scalability);
	TAutoConsoleVariable<int32> CVarLandmarks(TEXT("DreamCity.Far.Landmarks"), 1,
		TEXT("Whether a city's far view draws its landmarks and raised lines as they are (Far.md, Landmarks and raised lines): 1, by their own pieces and surfaces; 0, its landmarks as boxes and its raised lines not at all, as a city's far view is built -- switched to 0 after, both hidden, to see what they cost."),
		ECVF_Default);
	TAutoConsoleVariable<float> CVarAviationShield(TEXT("DreamCity.Far.AviationShield"), -1.0f,
		TEXT("How near a tall building leaves its aviation lights dark to a taller one lit, m (Far.md, Its lights): 0 lights every one; under 0 as the project says (Dream City Far View). Taken as a city's far view is built."),
		ECVF_Default);

	/** The engine's view distance quality now: Epic's where it has none. */
	int32 ViewDistanceQuality()
	{
		static IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ViewDistanceQuality"));
		return Variable ? Variable->GetInt() : 3;
	}

	/** Out's one slot, of texel density a metre to a unit of its texture coordinates, as every mesh here lays them. Texture
	 *  streaming asks it of every slot of a mesh drawn, and a mesh built at runtime is given none: the editor sets one as its
	 *  resources start, of zero for a fast build; a cooked game leaves it unset, and ensures as it streams. */
	void AddSlot(UStaticMesh& Out)
	{
		FStaticMaterial Slot;
		Slot.UVChannelData = FMeshUVChannelInfo(100.0f);
		Out.GetStaticMaterials().Add(Slot);
	}

	/** A mesh of flat faces, each a polygon round its middle, every face's normal pointing away from Inside: a box's or a
	 *  roof's, drawn two-sided, so their winding is nothing to it. */
	UStaticMesh* MakeMesh(UObject* Outer, const TCHAR* Name, TConstArrayView<TArray<FVector3f>> Faces, const FVector3f& Inside)
	{
		FMeshDescription Mesh;
		FStaticMeshAttributes Attributes(Mesh);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
		Uvs.SetNumChannels(1);
		const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
		for (const TArray<FVector3f>& Face : Faces)
		{
			FVector3f Middle = FVector3f::ZeroVector;
			for (const FVector3f& Corner : Face)
			{
				Middle += Corner;
			}
			Middle /= static_cast<float>(Face.Num());
			FVector3f Normal = FVector3f::CrossProduct(Face[1] - Face[0], Face[2] - Face[0]).GetSafeNormal();
			if (FVector3f::DotProduct(Normal, Middle - Inside) < 0.0f)
			{
				Normal = -Normal;
			}
			TArray<FVertexInstanceID> Corners;
			for (const FVector3f& Corner : Face)
			{
				const FVertexID Vertex = Mesh.CreateVertex();
				Positions[Vertex] = Corner;
				const FVertexInstanceID Instance = Mesh.CreateVertexInstance(Vertex);
				Normals[Instance] = Normal;
				Uvs.Set(Instance, 0, FVector2f(Corner.X, Corner.Y) / 100.0f);
				Corners.Add(Instance);
			}
			Mesh.CreatePolygon(Group, Corners);
		}
		UStaticMesh* Out = NewObject<UStaticMesh>(Outer, Name, RF_Transient);
		AddSlot(*Out);
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Out->BuildFromMeshDescriptions({ &Mesh }, Params);
		return Out;
	}

	/** A box a metre each way, standing on the middle of its bottom. */
	UStaticMesh* MakeBox(UObject* Outer)
	{
		const float H = 50.0f;
		const TArray<TArray<FVector3f>> Faces = {
			{ { -H, -H, 0.0f }, { H, -H, 0.0f }, { H, H, 0.0f }, { -H, H, 0.0f } },
			{ { -H, -H, 100.0f }, { -H, H, 100.0f }, { H, H, 100.0f }, { H, -H, 100.0f } },
			{ { -H, -H, 0.0f }, { -H, -H, 100.0f }, { H, -H, 100.0f }, { H, -H, 0.0f } },
			{ { -H, H, 0.0f }, { H, H, 0.0f }, { H, H, 100.0f }, { -H, H, 100.0f } },
			{ { -H, -H, 0.0f }, { -H, H, 0.0f }, { -H, H, 100.0f }, { -H, -H, 100.0f } },
			{ { H, -H, 0.0f }, { H, -H, 100.0f }, { H, H, 100.0f }, { H, H, 0.0f } },
		};
		return MakeMesh(Outer, TEXT("FarBox"), Faces, FVector3f(0.0f, 0.0f, 50.0f));
	}

	/** A gable roof a metre each way: its ridge along X, a metre over the middle of its bottom. */
	UStaticMesh* MakeRoof(UObject* Outer)
	{
		const float H = 50.0f;
		const TArray<TArray<FVector3f>> Faces = {
			{ { -H, -H, 0.0f }, { H, -H, 0.0f }, { H, H, 0.0f }, { -H, H, 0.0f } },
			{ { -H, -H, 0.0f }, { -H, 0.0f, 100.0f }, { H, 0.0f, 100.0f }, { H, -H, 0.0f } },
			{ { -H, H, 0.0f }, { H, H, 0.0f }, { H, 0.0f, 100.0f }, { -H, 0.0f, 100.0f } },
			{ { -H, -H, 0.0f }, { -H, H, 0.0f }, { -H, 0.0f, 100.0f } },
			{ { H, -H, 0.0f }, { H, 0.0f, 100.0f }, { H, H, 0.0f } },
		};
		return MakeMesh(Outer, TEXT("FarRoof"), Faces, FVector3f(0.0f, 0.0f, 30.0f));
	}

	/** A flat patch a metre each way from its corner, Squares by Squares, its normal up: a cell's ground, lifted by its
	 *  material. */
	UStaticMesh* MakePatch(UObject* Outer, const int32 Squares)
	{
		FMeshDescription Mesh;
		FStaticMeshAttributes Attributes(Mesh);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
		Uvs.SetNumChannels(1);
		const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
		TArray<FVertexInstanceID> Instances;
		for (int32 Y = 0; Y <= Squares; ++Y)
		{
			for (int32 X = 0; X <= Squares; ++X)
			{
				const FVertexID Vertex = Mesh.CreateVertex();
				Positions[Vertex] = FVector3f(X * 100.0f / Squares, Y * 100.0f / Squares, 0.0f);
				const FVertexInstanceID Instance = Mesh.CreateVertexInstance(Vertex);
				Normals[Instance] = FVector3f::UpVector;
				Uvs.Set(Instance, 0, FVector2f(static_cast<float>(X) / Squares, static_cast<float>(Y) / Squares));
				Instances.Add(Instance);
			}
		}
		for (int32 Y = 0; Y < Squares; ++Y)
		{
			for (int32 X = 0; X < Squares; ++X)
			{
				const int32 Corner = Y * (Squares + 1) + X;
				Mesh.CreatePolygon(Group, { Instances[Corner], Instances[Corner + Squares + 1], Instances[Corner + Squares + 2], Instances[Corner + 1] });
			}
		}
		UStaticMesh* Out = NewObject<UStaticMesh>(Outer, TEXT("FarGroundPatch"), RF_Transient);
		AddSlot(*Out);
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Out->BuildFromMeshDescriptions({ &Mesh }, Params);
		return Out;
	}

	/** A texture of Width by Height texels of Format, Bytes each, read from Texels as it is, filtered so. */
	UTexture2D* MakeTexture(const int32 Width, const int32 Height, const EPixelFormat Format, const TextureFilter Filter, const void* Texels, const int32 Bytes, const TCHAR* Name)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, Format, Name);
		Texture->SRGB = false;
		Texture->Filter = Filter;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		if (FTexturePlatformData* Platform = Texture->GetPlatformData(); Platform && !Platform->Mips.IsEmpty())
		{
			void* Bits = Platform->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Bits, Texels, static_cast<SIZE_T>(Width) * Height * Bytes);
			Platform->Mips[0].BulkData.Unlock();
		}
		Texture->UpdateResource();
		return Texture;
	}

	/** The memory something holds, bytes; none of nothing. */
	int64 BytesOf(const UObject* Object)
	{
		return Object ? static_cast<int64>(const_cast<UObject*>(Object)->GetResourceSizeBytes(EResourceSizeMode::EstimatedTotal)) : 0;
	}

	/** A group's: its instances and their data, and its mesh. */
	int64 GroupBytes(const UInstancedStaticMeshComponent* Group)
	{
		return Group ? BytesOf(Group) + BytesOf(Group->GetStaticMesh()) : 0;
	}

	/** A building's random, 0 to 1, from its lot's identity. */
	float RandomOf(const FDreamCityId& Lot)
	{
		return static_cast<float>(GetTypeHash(Lot) % 65521u) / 65521.0f;
	}

	/** One texel of a texture set, on the render thread. */
	void Upload(UTexture2D& Texture, const FIntPoint& At, const uint8 Value)
	{
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(At.X, At.Y, 0, 0, 1, 1);
		uint8* Data = new uint8(Value);
		Texture.UpdateTextureRegions(0, 1, Region, 1, 1, Data, [](uint8* SrcData, const FUpdateTextureRegion2D* Regions)
		{
			delete SrcData;
			delete Regions;
		});
	}

	/** A flat square a metre each way about its middle, in its X and Y, facing up: a far light, turned to face the view by its
	 *  material. */
	UStaticMesh* MakeQuad(UObject* Outer)
	{
		const float H = 50.0f;
		const TArray<TArray<FVector3f>> Faces = { { { -H, -H, 0.0f }, { H, -H, 0.0f }, { H, H, 0.0f }, { -H, H, 0.0f } } };
		return MakeMesh(Outer, TEXT("FarLight"), Faces, FVector3f(0.0f, 0.0f, -1.0f));
	}

	/** A band a metre long from its start along its X, a metre across its Y, facing up: a stretch of a lane, turned across to
	 *  face the view by its material. */
	UStaticMesh* MakeBand(UObject* Outer)
	{
		const float H = 50.0f;
		const TArray<TArray<FVector3f>> Faces = { { { 0.0f, -H, 0.0f }, { 100.0f, -H, 0.0f }, { 100.0f, H, 0.0f }, { 0.0f, H, 0.0f } } };
		return MakeMesh(Outer, TEXT("FarBand"), Faces, FVector3f(50.0f, 0.0f, -1.0f));
	}

	UInstancedStaticMeshComponent* MakeGroup(AActor& Owner, UStaticMesh* Mesh, UMaterialInterface* Material, const int32 Floats = DreamCity::Far::Data::Count)
	{
		UInstancedStaticMeshComponent* Group = NewObject<UInstancedStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
		Group->SetStaticMesh(Mesh);
		Group->SetMaterial(0, Material);
		Group->SetupAttachment(Owner.GetRootComponent());
		Group->SetUsingAbsoluteLocation(true);
		Group->SetUsingAbsoluteRotation(true);
		Group->SetUsingAbsoluteScale(true);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCanEverAffectNavigation(false);
		Group->SetCastShadow(false);
		Group->bAffectDistanceFieldLighting = false;
		Group->bVisibleInRayTracing = false;
		Group->SetNumCustomDataFloats(Floats);
#if WITH_EDITORONLY_DATA
		// In the editor, drawn and never picked: what lies behind it is what is picked.
		Group->bSelectable = false;
#endif
		Group->RegisterComponent();
		Group->SetWorldTransform(FTransform::Identity);
		return Group;
	}

	/** A component of what the far view draws as it is, under Owner's root, before it is registered: in world space, nothing
	 *  colliding with it nor casting a shadow, never picked. */
	void PlaceResident(UPrimitiveComponent& Component, AActor& Owner)
	{
		Component.SetupAttachment(Owner.GetRootComponent());
		Component.SetUsingAbsoluteLocation(true);
		Component.SetUsingAbsoluteRotation(true);
		Component.SetUsingAbsoluteScale(true);
		Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component.SetCanEverAffectNavigation(false);
		Component.SetCastShadow(false);
#if WITH_EDITORONLY_DATA
		Component.bSelectable = false;
#endif
	}
}

UDreamCityFarComponent::UDreamCityFarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Its quality and switches taken as they change while the game is paused too: a pause menu's settings.
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	bTickInEditor = true;
}

int32 UDreamCityFarComponent::NumBoxes() const
{
	return (Boxes ? Boxes->GetInstanceCount() : 0) + NumRoofs();
}

int32 UDreamCityFarComponent::NumRoofs() const
{
	return Roofs ? Roofs->GetInstanceCount() : 0;
}

int32 UDreamCityFarComponent::NumGroundPatches() const
{
	return Ground ? Ground->GetInstanceCount() : 0;
}

int32 UDreamCityFarComponent::NumCards() const
{
	return CardCount;
}

int32 UDreamCityFarComponent::NumBands() const
{
	return Traffic ? Traffic->GetInstanceCount() : 0;
}

bool UDreamCityFarComponent::ReadTraffic()
{
	// UDreamCityTrafficComponent is of a module this one comes before: its class found by its name, read by its properties'
	// names. Those of its class alone looked through, each frame until one is: none of the world's actors.
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (!TrafficClass.IsValid())
	{
		TrafficClass = FindFirstObject<UClass>(TEXT("DreamCityTrafficComponent"), EFindFirstObjectOptions::NativeFirst);
	}
	UClass* Class = TrafficClass.Get();
	if (!Class)
	{
		return false;
	}
	TArray<UObject*> Found;
	GetObjectsOfClass(Class, Found, /*bIncludeDerivedClasses*/ true, RF_ClassDefaultObject | RF_ArchetypeObject);
	for (const UObject* Object : Found)
	{
		const UActorComponent* Each = Cast<UActorComponent>(Object);
		if (!Each || Each->GetWorld() != World)
		{
			continue;
		}
		const auto Read = [Each](const TCHAR* Name, float& Out)
		{
			if (const FFloatProperty* Property = FindFProperty<FFloatProperty>(Each->GetClass(), Name))
			{
				Out = Property->GetPropertyValue_InContainer(Each);
			}
		};
		float From = static_cast<float>(TrafficNear.X);
		float To = static_cast<float>(TrafficNear.Y);
		Read(TEXT("SpawnRadius"), From);
		Read(TEXT("DespawnRadius"), To);
		Read(TEXT("Density"), TrafficDensity);
		TrafficNear = FVector2D(From, FMath::Max(To, From + 1.0f));
		bTrafficRead = true;
		return true;
	}
	return false;
}

void UDreamCityFarComponent::BuildTraffic(const UDreamCityData& City, const TConstArrayView<DreamCity::Far::FFarBand> Bands)
{
	using namespace DreamCityFarComponentPrivate;
	namespace Far = DreamCity::Far;
	namespace BandData = DreamCity::Far::BandData;
	AActor* Owner = GetOwner();
	const TArray<float> Tides = Far::TideTableOf(City);
	TideTable = MakeTexture(Tides.Num(), 1, PF_R32_FLOAT, TF_Bilinear, Tides.GetData(), sizeof(float), TEXT("DreamCityFarTide"));
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, Far::TrafficMasterPath);
	if (!Master)
	{
		Master = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	TrafficMaterial = UMaterialInstanceDynamic::Create(Master, this);
	TrafficMaterial->SetTextureParameterValue(Far::Parameters::TideTable, TideTable);
	ReadTraffic();
	TrafficMaterial->SetScalarParameterValue(Far::Parameters::NearFrom, static_cast<float>(TrafficNear.X));
	TrafficMaterial->SetScalarParameterValue(Far::Parameters::NearTo, static_cast<float>(TrafficNear.Y));
	TrafficMaterial->SetScalarParameterValue(Far::Parameters::Density, TrafficDensity);
	Traffic = MakeGroup(*Owner, MakeBand(this), TrafficMaterial, BandData::Count);
	TArray<FTransform> Places;
	Places.Reserve(Bands.Num());
	for (const Far::FFarBand& Band : Bands)
	{
		const FVector Way = Band.End - Band.Start;
		Places.Add(FTransform(FRotationMatrix::MakeFromX(Way).Rotator(), Band.Start + FVector(0.0, 0.0, Far::BandLift), FVector(Way.Size() / 100.0, 1.0, 1.0)));
	}
	Traffic->AddInstances(Places, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
	float Values[BandData::Count];
	for (int32 Index = 0; Index < Bands.Num(); ++Index)
	{
		const Far::FFarBand& Band = Bands[Index];
		Values[BandData::Along] = Band.Along;
		Values[BandData::Length] = static_cast<float>(FVector::Dist(Band.Start, Band.End));
		Values[BandData::Random] = Band.Random;
		Values[BandData::ToStop] = Band.ToStop;
		Traffic->SetCustomData(Index, Values, /*bMarkRenderStateDirty*/ false);
	}
	Traffic->MarkRenderStateDirty();
}

int32 UDreamCityFarComponent::NumLights() const
{
	return Lights ? Lights->GetInstanceCount() : 0;
}

int32 UDreamCityFarComponent::NumLightsOf(const DreamCity::Far::EFarLightKind Kind) const
{
	return LightCounts[FMath::Clamp(static_cast<int32>(Kind), 0, DreamCity::Far::FarLightKinds - 1)];
}

void UDreamCityFarComponent::BuildLights(const TConstArrayView<DreamCity::Far::FFarLight> FarLights)
{
	using namespace DreamCityFarComponentPrivate;
	namespace Far = DreamCity::Far;
	namespace LightData = DreamCity::Far::LightData;
	AActor* Owner = GetOwner();
	// The night's colours, of its street lights and its shops', and how bright a shop's is of a street light's.
	FLinearColor LampColour(1.0f, 0.78f, 0.55f);
	FLinearColor ShopColour(1.0f, 0.70f, 0.42f);
	float ShopBright = 1500.0f / 2700.0f;
	if (const ADreamCityActor* CityActor = Cast<ADreamCityActor>(Owner); CityActor && CityActor->Night)
	{
		LampColour = CityActor->Night->LightColour;
		ShopColour = CityActor->Night->ShopLightColour;
		ShopBright = CityActor->Night->Intensity > 0.0f ? CityActor->Night->ShopIntensity / CityActor->Night->Intensity : 1.0f;
	}
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, Far::LightsMasterPath);
	if (!Master)
	{
		Master = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	LightsMaterial = UMaterialInstanceDynamic::Create(Master, this);
	LightsMaterial->SetTextureParameterValue(Far::Parameters::DrawnCells, DrawnCells);
	LightsMaterial->SetScalarParameterValue(Far::Parameters::GridWidth, bHiding ? static_cast<float>(GridSize.X) : 0.0f);
	LightsMaterial->SetScalarParameterValue(Far::Parameters::GridHeight, bHiding ? static_cast<float>(GridSize.Y) : 0.0f);
	Lights = MakeGroup(*Owner, MakeQuad(this), LightsMaterial, LightData::Count);
	TArray<FTransform> Places;
	Places.Reserve(FarLights.Num());
	for (const Far::FFarLight& Light : FarLights)
	{
		Places.Add(FTransform(Light.Location));
	}
	Lights->AddInstances(Places, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
	float Values[LightData::Count];
	for (int32 Index = 0; Index < FarLights.Num(); ++Index)
	{
		const Far::FFarLight& Light = FarLights[Index];
		const FIntPoint Cell = LightCellOf(Light) - GridMin;
		// An aviation light never hidden: no near light stands for it.
		const bool bInGrid = bHiding && Light.Kind != Far::EFarLightKind::Aviation && Cell.X >= 0 && Cell.Y >= 0 && Cell.X < GridSize.X && Cell.Y < GridSize.Y;
		const FLinearColor Colour = Light.Kind == Far::EFarLightKind::Lamp ? LampColour : Light.Kind == Far::EFarLightKind::Shop ? ShopColour : Light.Colour;
		Values[LightData::CellX] = bInGrid ? static_cast<float>(Cell.X) : -1.0f;
		Values[LightData::CellY] = bInGrid ? static_cast<float>(Cell.Y) : -1.0f;
		Values[LightData::Kind] = static_cast<float>(Light.Kind);
		Values[LightData::Red] = Colour.R;
		Values[LightData::Green] = Colour.G;
		Values[LightData::Blue] = Colour.B;
		Values[LightData::Size] = Light.Size;
		Values[LightData::Bright] = Light.Bright * (Light.Kind == Far::EFarLightKind::Shop ? ShopBright : 1.0f);
		Values[LightData::Hours] = Light.Hours;
		Values[LightData::Random] = Light.Random;
		Lights->SetCustomData(Index, Values, /*bMarkRenderStateDirty*/ false);
		++LightCounts[FMath::Clamp(static_cast<int32>(Light.Kind), 0, Far::FarLightKinds - 1)];
	}
	Lights->MarkRenderStateDirty();
}

FIntPoint UDreamCityFarComponent::LightCellOf(const DreamCity::Far::FFarLight& Light) const
{
	const FIntPoint* OfLot = Light.Lot.IsValid() ? LotCells.Find(Light.Lot) : nullptr;
	return OfLot ? *OfLot : UDreamCityData::CellOf(Light.Location, CellSize);
}

bool UDreamCityFarComponent::IsCellHidden(const FIntPoint& Cell) const
{
	const FIntPoint At = Cell - GridMin;
	return bHiding && At.X >= 0 && At.Y >= 0 && At.X < GridSize.X && At.Y < GridSize.Y && Hidden[At.Y * GridSize.X + At.X] != 0;
}

EDreamCityRound UDreamCityFarComponent::RoundNow() const
{
	const UWorld* World = GetWorld();
	const UDreamCityShownSubsystem* Shown = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr;
	return Shown ? Shown->GetRound() : EDreamCityRound::R1;
}

int32 UDreamCityFarComponent::WantedQuality() const
{
	return DreamCity::Far::QualityOf(DreamCityFarComponentPrivate::CVarQuality.GetValueOnGameThread(), GetDefault<UDreamCityFarSettings>()->DefaultQuality,
		DreamCityFarComponentPrivate::ViewDistanceQuality(), MaxQuality);
}

void UDreamCityFarComponent::ApplyQuality(const int32 Quality)
{
	using namespace DreamCityFarComponentPrivate;
	namespace Far = DreamCity::Far;
	const bool bAny = Quality > Far::Quality::Off;
	const auto Show = [](UInstancedStaticMeshComponent* Group, const bool bShow)
	{
		if (Group && Group->IsVisible() != bShow)
		{
			Group->SetVisibility(bShow);
		}
	};
	const bool bBuildings = bAny && CVarBuildings.GetValueOnGameThread() != 0;
	Show(Boxes, bBuildings);
	Show(Roofs, bBuildings);
	Show(Ground, bAny && CVarGround.GetValueOnGameThread() != 0);
	Show(Lights, bAny && CVarLights.GetValueOnGameThread() != 0);
	Show(Traffic, Far::TrafficAt(Quality) && CVarTraffic.GetValueOnGameThread() != 0);
	// What it draws as it is, with its buildings; hidden, not built again, where it is switched off after it is built.
	const bool bResident = bBuildings && CVarLandmarks.GetValueOnGameThread() != 0;
	if (bResidentShown != bResident)
	{
		bResidentShown = bResident;
		for (const FIntPoint& Cell : ResidentCells)
		{
			ShowResident(Cell);
		}
	}
	if (Quality == Applied)
	{
		return;
	}
	Applied = Quality;
	// Its boxes' facades drawn at full alone; else in bands, by the light instance of their master, told all Material is.
	UMaterialInterface* Wanted = Material;
	if (!Far::FacadesAt(Quality) && Material)
	{
		if (!LiteMaterial)
		{
			if (UMaterialInterface* Lite = LoadObject<UMaterialInterface>(nullptr, Far::LiteInstancePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				LiteMaterial = UMaterialInstanceDynamic::Create(Lite, this);
				LiteMaterial->CopyParameterOverrides(Material);
			}
		}
		if (LiteMaterial)
		{
			Wanted = LiteMaterial;
		}
	}
	for (UInstancedStaticMeshComponent* Group : { Boxes.Get(), Roofs.Get() })
	{
		if (Group && Wanted && Group->GetMaterial(0) != Wanted)
		{
			Group->SetMaterial(0, Wanted);
		}
	}
	if (LightsMaterial)
	{
		LightsMaterial->SetScalarParameterValue(Far::Parameters::LightKinds, static_cast<float>(Far::LightKindsAt(Quality)));
	}
}

DreamCity::Far::FFarLayerCost UDreamCityFarComponent::CostOf(const DreamCity::Far::EFarLayer Layer) const
{
	return Costs[FMath::Clamp(static_cast<int32>(Layer), 0, DreamCity::Far::FarLayers - 1)];
}

bool UDreamCityFarComponent::IsLayerShown(const DreamCity::Far::EFarLayer Layer) const
{
	namespace Far = DreamCity::Far;
	const UInstancedStaticMeshComponent* Group = Layer == Far::EFarLayer::Buildings ? Boxes.Get() : Layer == Far::EFarLayer::Ground ? Ground.Get()
		: Layer == Far::EFarLayer::Lights ? Lights.Get() : Traffic.Get();
	return Group && Group->IsVisible();
}

const UMaterialInterface* UDreamCityFarComponent::GetBoxMaterial() const
{
	return Boxes ? Boxes->GetMaterial(0) : nullptr;
}

void UDreamCityFarComponent::CountCosts()
{
	using namespace DreamCityFarComponentPrivate;
	namespace Far = DreamCity::Far;
	const auto Count = [](const UInstancedStaticMeshComponent* Group) { return Group ? Group->GetInstanceCount() : 0; };
	Far::FFarLayerCost& Buildings = Costs[static_cast<int32>(Far::EFarLayer::Buildings)];
	Buildings.Instances = Count(Boxes) + Count(Roofs) + LandmarkPieces + RaisedCells;
	Buildings.Bytes = GroupBytes(Boxes) + GroupBytes(Roofs) + BytesOf(Storeys) + BytesOf(Cards) + BytesOf(DrawnCells) + ResidentBytes;
	Far::FFarLayerCost& Earth = Costs[static_cast<int32>(Far::EFarLayer::Ground)];
	Earth.Instances = Count(Ground);
	Earth.Bytes = GroupBytes(Ground) + BytesOf(GroundHeights) + BytesOf(GroundKinds);
	Far::FFarLayerCost& Lamps = Costs[static_cast<int32>(Far::EFarLayer::Lights)];
	Lamps.Instances = Count(Lights);
	Lamps.Bytes = GroupBytes(Lights);
	Far::FFarLayerCost& Cars = Costs[static_cast<int32>(Far::EFarLayer::Traffic)];
	Cars.Instances = Count(Traffic);
	Cars.Bytes = GroupBytes(Traffic) + BytesOf(TideTable);
}

bool UDreamCityFarComponent::ShouldDraw() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (World->IsGameWorld())
	{
		return true;
	}
	return World->WorldType == EWorldType::Editor && (bDrawInEditor || GetDefault<UDreamCityFarSettings>()->bDrawInEditor);
}

void UDreamCityFarComponent::OnRegister()
{
	Super::OnRegister();
	// Built the first time it is drawn at all: none of it held while its quality is none. Once its actor's components are
	// all registered -- its grower among them -- else on its first tick.
	const AActor* Owner = GetOwner();
	if (Owner && Owner->HasActorRegisteredAllComponents() && ShouldDraw() && WantedQuality() > DreamCity::Far::Quality::Off)
	{
		Start();
	}
}

void UDreamCityFarComponent::OnUnregister()
{
	Clear();
	Super::OnUnregister();
}

void UDreamCityFarComponent::Rebuild(const bool bKeepDrawn)
{
	Clear(bKeepDrawn);
	if (IsRegistered() && ShouldDraw() && WantedQuality() > DreamCity::Far::Quality::Off)
	{
		Start();
	}
}

#if WITH_EDITOR
void UDreamCityFarComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	Rebuild();
}
#endif

void UDreamCityFarComponent::Start()
{
	using namespace DreamCityFarComponentPrivate;
	const ADreamCityActor* CityActor = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* City = CityActor ? CityActor->City.Get() : nullptr;
	if (!City || City->Lots.IsEmpty())
	{
		return;
	}
	BuiltFor = City;
	BuiltRevision = City->Revision;
	BuiltRound = RoundNow();
	BuildBegan = FPlatformTime::Seconds();
	// Grown at run time, its cells the size its grower grows them; else baked, the size the cell bake made them.
	const UDreamCityRuntimeComponent* Grows = CityActor->FindComponentByClass<UDreamCityRuntimeComponent>();
	Grower = Grows;
	CellSize = Grows ? Grows->CellSize : City->FarMassCellSize > 0.0 ? City->FarMassCellSize : DreamCity::Far::BakedCellSize;
	LotCells.Reset();
	if (Grows)
	{
		for (const FDreamCityLot& Lot : City->Lots)
		{
			LotCells.Add(Lot.Id, UDreamCityRuntimeComponent::CellOfLot(Lot, CellSize));
		}
	}
	DrawnHandle = DreamCity::Drawn::OnDrawn().AddUObject(this, &UDreamCityFarComponent::HearDrawn);
	GoneHandle = DreamCity::Drawn::OnGone().AddUObject(this, &UDreamCityFarComponent::HearGone);
	// The cells drawn before it began to listen -- those round the players as the map loaded, or before it was built again --
	// heard of now, as they would have been told.
	DreamCity::Drawn::ForEachDrawnNow([this](const FDreamCityDrawnCell& Cell) { HearDrawn(Cell); });
	// What it draws as it is, worked out off the game thread; its landmarks known now, that they have no boxes.
	if (CVarLandmarks.GetValueOnGameThread() != 0)
	{
		Landmarks = DreamCity::Far::LandmarkLotsOf(*City);
		const double Size = CellSize;
		const EDreamCityRound Round = BuiltRound;
		PendingResident = Async(EAsyncExecution::ThreadPool, [City, Size, Round]() { return DreamCity::Far::ResidentOf(*City, Size, DreamCity::Far::LandmarkHeight, Round); });
	}
	if (!City->FarMasses.IsEmpty())
	{
		// Those standing in the round alone, where any stand in some rounds alone.
		const bool bByRound = DreamCity::Far::AnyByRound(City->FarMasses);
		if (City->FarMassCellSize > 0.0 && City->FarMassCellSize == CellSize && LotCells.IsEmpty())
		{
			if (bByRound)
			{
				Build(*City, DreamCity::Far::MassesIn(City->FarMasses, BuiltRound), CellSize);
			}
			else
			{
				Build(*City, City->FarMasses, CellSize);
			}
			return;
		}
		// Kept, but never baked into cells of its size: their cells as a bake of that size would make them.
		TArray<FDreamCityFarMass> Celled = bByRound ? DreamCity::Far::MassesIn(City->FarMasses, BuiltRound) : City->FarMasses;
		DreamCity::Far::SetCells(Celled, CellSize);
		DreamCity::Far::SetLotCells(Celled, LotCells);
		Build(*City, Celled, CellSize);
		return;
	}
	// Baked before its masses were kept: each building round its pieces, worked out off the game thread, its meshes' bounds
	// read here.
	UE_LOG(LogDreamCity, Display, TEXT("DCF1008: %s was baked before its buildings' masses were kept: its far view draws each round its pieces, without its setbacks and towers, until it is baked again"),
		*City->GetName());
	TArray<FBox> MeshBoxes;
	MeshBoxes.SetNum(City->Instances.Num());
	TMap<FString, FBox> Read;
	for (int32 Index = 0; Index < City->Instances.Num(); ++Index)
	{
		const FString& Path = City->Instances[Index].Mesh;
		if (const FBox* Known = Read.Find(Path))
		{
			MeshBoxes[Index] = *Known;
			continue;
		}
		const UStaticMesh* Mesh = Path.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Path);
		MeshBoxes[Index] = Read.Add(Path, Mesh ? Mesh->GetBoundingBox() : FBox(ForceInit));
	}
	const double Size = CellSize;
	Pending = Async(EAsyncExecution::ThreadPool, [City, Boxes = MoveTemp(MeshBoxes), Size]()
	{
		return DreamCity::Far::MassesRoundPieces(*City, Boxes, Size);
	});
}

void UDreamCityFarComponent::Build(const UDreamCityData& City, const TConstArrayView<FDreamCityFarMass> InMasses, const double InCellSize)
{
	using namespace DreamCityFarComponentPrivate;
	namespace Data = DreamCity::Far::Data;
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent())
	{
		return;
	}
	Masses = TArray<FDreamCityFarMass>(InMasses.GetData(), InMasses.Num());
	// Its landmarks drawn by their own pieces, not as boxes.
	if (!Landmarks.IsEmpty())
	{
		const TSet<FDreamCityId> Drawn(Landmarks);
		Masses.RemoveAll([&Drawn](const FDreamCityFarMass& Mass) { return Drawn.Contains(Mass.Lot); });
	}
	CellSize = InCellSize;
	++Builds;
	// The cells with ground: those a square of it that is any lies in.
	TSet<FIntPoint> GroundCells;
	const FDreamCityFarGround& Earth = City.FarGround;
	if (!Earth.IsEmpty())
	{
		for (int32 Y = 0; Y < Earth.Height; ++Y)
		{
			for (int32 X = 0; X < Earth.Width; ++X)
			{
				if (Earth.KindAt(X, Y) != EDreamCityFarGroundKind::None)
				{
					GroundCells.Add(UDreamCityData::CellOf(FVector(Earth.Origin + (FVector2D(X, Y) + 0.5) * Earth.Step, 0.0), CellSize));
				}
			}
		}
	}
	// Its lights, from what its bake kept: a flat sign's in the colour its words' material lights them in at night; its tall
	// buildings' aviation lights shielded as the game or the project says.
	const double Shield = DreamCity::Far::AviationShieldOf(DreamCityFarComponentPrivate::CVarAviationShield.GetValueOnGameThread(), GetDefault<UDreamCityFarSettings>()->AviationShield);
	const TArray<DreamCity::Far::FFarLight> FarLights = DreamCity::Far::LightsOf(City, [](const FString& Path)
	{
		FLinearColor Ink = FLinearColor::White;
		const UMaterialInterface* Words = Path.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Words)
		{
			Words->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("NightColour")), Ink);
		}
		return Ink;
	}, Shield);
	if (Masses.IsEmpty() && GroundCells.IsEmpty() && FarLights.IsEmpty())
	{
		return;
	}
	// The grid of drawn cells: every cell a box, ground or a light lies in.
	FIntPoint Min(TNumericLimits<int32>::Max());
	FIntPoint Max(TNumericLimits<int32>::Lowest());
	for (const FDreamCityFarMass& Mass : Masses)
	{
		Min = FIntPoint(FMath::Min(Min.X, Mass.Cell.X), FMath::Min(Min.Y, Mass.Cell.Y));
		Max = FIntPoint(FMath::Max(Max.X, Mass.Cell.X + Mass.SpanX), FMath::Max(Max.Y, Mass.Cell.Y + Mass.SpanY));
	}
	for (const FIntPoint& Cell : GroundCells)
	{
		Min = FIntPoint(FMath::Min(Min.X, Cell.X), FMath::Min(Min.Y, Cell.Y));
		Max = FIntPoint(FMath::Max(Max.X, Cell.X), FMath::Max(Max.Y, Cell.Y));
	}
	for (const DreamCity::Far::FFarLight& Light : FarLights)
	{
		const FIntPoint Cell = LightCellOf(Light);
		Min = FIntPoint(FMath::Min(Min.X, Cell.X), FMath::Min(Min.Y, Cell.Y));
		Max = FIntPoint(FMath::Max(Max.X, Cell.X), FMath::Max(Max.Y, Cell.Y));
	}
	GridMin = Min;
	GridSize = Max - Min + FIntPoint(1, 1);
	bHiding = GridSize.X <= DreamCity::Far::MostGrid && GridSize.Y <= DreamCity::Far::MostGrid;
	if (!bHiding)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("DCF1010: %s's far view lies over %d by %d cells, more than %d: it hides none of its buildings in the cells drawn"),
			*City.GetName(), GridSize.X, GridSize.Y, DreamCity::Far::MostGrid);
		GridSize = FIntPoint(1, 1);
	}
	Hidden.Init(0, GridSize.X * GridSize.Y);
	DrawnCells = UTexture2D::CreateTransient(GridSize.X, GridSize.Y, PF_G8, TEXT("DreamCityFarDrawnCells"));
	DrawnCells->SRGB = false;
	DrawnCells->Filter = TF_Nearest;
	DrawnCells->AddressX = TA_Clamp;
	DrawnCells->AddressY = TA_Clamp;
	if (FTexturePlatformData* Platform = DrawnCells->GetPlatformData(); Platform && !Platform->Mips.IsEmpty())
	{
		void* Bits = Platform->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memzero(Bits, GridSize.X * GridSize.Y);
		Platform->Mips[0].BulkData.Unlock();
	}
	DrawnCells->UpdateResource();

	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, DreamCity::Far::MasterPath);
	if (!Master)
	{
		Master = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	Material = UMaterialInstanceDynamic::Create(Master, this);
	Material->SetTextureParameterValue(DreamCity::Far::Parameters::DrawnCells, DrawnCells);
	Material->SetScalarParameterValue(DreamCity::Far::Parameters::GridWidth, bHiding ? static_cast<float>(GridSize.X) : 0.0f);
	Material->SetScalarParameterValue(DreamCity::Far::Parameters::GridHeight, bHiding ? static_cast<float>(GridSize.Y) : 0.0f);
	// Its facades: their runs of storeys, three texels each, RunsPerRow along a row; their cards, CardsPerRow along each row
	// of the atlas.
	{
		namespace Far = DreamCity::Far;
		CardCount = City.FarCards.Num() / Far::CardTexels;
		const int32 RunCount = City.FarStoreys.Num();
		if (CardCount > 0 && RunCount > 0)
		{
			const int32 RunsWidth = Far::RunsPerRow * 3;
			const int32 RunsHeight = FMath::DivideAndRoundUp(RunCount, Far::RunsPerRow);
			TArray<FVector4f> Runs;
			Runs.SetNumZeroed(RunsWidth * RunsHeight);
			for (int32 Index = 0; Index < RunCount; ++Index)
			{
				const FDreamCityFarStoreys& Run = City.FarStoreys[Index];
				FVector4f* At = &Runs[(Index / Far::RunsPerRow) * RunsWidth + (Index % Far::RunsPerRow) * 3];
				At[0] = FVector4f(Run.Bottom, Run.Height, static_cast<float>(Run.Count), static_cast<float>(Run.Card));
				At[1] = FVector4f(Run.Bay, Run.PivotU, Run.PivotZ, static_cast<float>(Run.Faces));
				At[2] = Run.Phase;
			}
			Storeys = MakeTexture(RunsWidth, RunsHeight, PF_A32B32G32R32F, TF_Nearest, Runs.GetData(), sizeof(FVector4f), TEXT("DreamCityFarStoreys"));
			const int32 Width = Far::CardsPerRow * Far::CardSide;
			const int32 Height = FMath::DivideAndRoundUp(CardCount, Far::CardsPerRow) * Far::CardSide;
			TArray<uint8> Atlas;
			Atlas.SetNumZeroed(Width * Height);
			for (int32 Card = 0; Card < CardCount; ++Card)
			{
				const int32 X = (Card % Far::CardsPerRow) * Far::CardSide;
				const int32 Y = (Card / Far::CardsPerRow) * Far::CardSide;
				for (int32 Row = 0; Row < Far::CardSide; ++Row)
				{
					FMemory::Memcpy(&Atlas[(Y + Row) * Width + X], &City.FarCards[Card * Far::CardTexels + Row * Far::CardSide], Far::CardSide);
				}
			}
			Cards = MakeTexture(Width, Height, PF_G8, TF_Bilinear, Atlas.GetData(), sizeof(uint8), TEXT("DreamCityFarCards"));
			Material->SetTextureParameterValue(Far::Parameters::Storeys, Storeys);
			Material->SetTextureParameterValue(Far::Parameters::Cards, Cards);
			Material->SetVectorParameterValue(Far::Parameters::CardsSize, FLinearColor(static_cast<float>(Width), static_cast<float>(Height), 0.0f, 0.0f));
		}
		else
		{
			CardCount = 0;
		}
	}

	Boxes = MakeGroup(*Owner, MakeBox(this), Material);
	Roofs = MakeGroup(*Owner, MakeRoof(this), Material);
	TArray<FTransform> BoxPlaces;
	TArray<FTransform> RoofPlaces;
	TArray<const FDreamCityFarMass*> RoofMasses;
	BoxPlaces.Reserve(Masses.Num());
	for (const FDreamCityFarMass& Mass : Masses)
	{
		const FRotator Turn(0.0, Mass.Yaw, 0.0);
		const FVector Scale(Mass.Half.X / 50.0, Mass.Half.Y / 50.0, FMath::Max(Mass.Height, 1.0f) / 100.0);
		BoxPlaces.Add(FTransform(Turn, FVector(Mass.Base), Scale));
		if (Mass.Roof == EDreamCityFarRoof::Gable && Mass.RoofHeight > 0.0f)
		{
			RoofPlaces.Add(FTransform(Turn, FVector(Mass.Base) + FVector(0.0, 0.0, Mass.Height), FVector(Scale.X, Scale.Y, Mass.RoofHeight / 100.0)));
			RoofMasses.Add(&Mass);
		}
	}
	// A box's bands at the storey, or its facade; a roof's none.
	const int32 RunTotal = CardCount > 0 ? City.FarStoreys.Num() : 0;
	const auto Fill = [this, RunTotal](UInstancedStaticMeshComponent& Group, const TArray<FTransform>& Places, const double Storey, TFunctionRef<const FDreamCityFarMass&(int32)> MassAt)
	{
		Group.AddInstances(Places, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		float Values[Data::Count];
		for (int32 Index = 0; Index < Places.Num(); ++Index)
		{
			const FDreamCityFarMass& Mass = MassAt(Index);
			Values[Data::CellX] = static_cast<float>(Mass.Cell.X - GridMin.X);
			Values[Data::CellY] = static_cast<float>(Mass.Cell.Y - GridMin.Y);
			Values[Data::SpanX] = static_cast<float>(Mass.SpanX);
			Values[Data::SpanY] = static_cast<float>(Mass.SpanY);
			Values[Data::Random] = RandomOf(Mass.Lot);
			Values[Data::Storey] = static_cast<float>(Storey);
			Values[Data::HalfX] = Mass.Half.X;
			Values[Data::HalfY] = Mass.Half.Y;
			Values[Data::Height] = FMath::Max(Mass.Height, 1.0f);
			Values[Data::Yaw] = FMath::DegreesToRadians(Mass.Yaw);
			for (int32 Rest = Data::First; Rest < Data::Count; ++Rest)
			{
				Values[Rest] = 0.0f;
			}
			Values[Data::First] = -1.0f;
			const FDreamCityFarFacade& Facade = Mass.Facade;
			if (Storey > 0.0 && Facade.First != INDEX_NONE && Facade.Runs > 0 && Facade.First + Facade.Runs <= RunTotal)
			{
				Values[Data::Random] = Facade.Random;
				Values[Data::First] = static_cast<float>(Facade.First);
				Values[Data::Runs] = static_cast<float>(Facade.Runs);
				Values[Data::Inset] = Facade.Inset;
				Values[Data::RiseBase] = Facade.RiseBase;
				Values[Data::Use] = Facade.Use;
				Values[Data::Hours] = Facade.Hours;
			}
			Group.SetCustomData(Index, Values, /*bMarkRenderStateDirty*/ false);
		}
		Group.MarkRenderStateDirty();
	};
	Fill(*Boxes, BoxPlaces, DreamCity::Far::Storey, [this](const int32 Index) -> const FDreamCityFarMass& { return Masses[Index]; });
	Fill(*Roofs, RoofPlaces, 0.0, [&RoofMasses](const int32 Index) -> const FDreamCityFarMass& { return *RoofMasses[Index]; });
	if (!GroundCells.IsEmpty())
	{
		BuildGround(City, GroundCells);
	}
	if (!FarLights.IsEmpty())
	{
		BuildLights(FarLights);
	}
	// Its traffic, drawn wherever the vehicles about the players are not: no cell hides it.
	const TArray<DreamCity::Far::FFarBand> Bands = DreamCity::Far::BandsOf(City);
	if (!Bands.IsEmpty())
	{
		BuildTraffic(City, Bands);
	}

	CountCosts();
	// Shown at its quality from its first frame.
	Applied = INDEX_NONE;
	ApplyQuality(WantedQuality());

	// Cells drawn before it was built: hidden as they are now.
	for (const TPair<FIntPoint, TSet<FObjectKey>>& Drawn : DrawnBy)
	{
		if (!Drawn.Value.IsEmpty() && !Warming.Contains(Drawn.Key))
		{
			SetHidden(Drawn.Key, true);
		}
	}
	// How long it took the game thread, from the start or from its masses worked out, said once.
	BuildMs = (FPlatformTime::Seconds() - BuildBegan) * 1000.0;
	UE_LOG(LogDreamCity, Display, TEXT("DreamCity far view of %s built in %.1f ms: %d boxes, %d roofs, %d ground patches, %d lights, %d bands, %d by %d cells of %.0f m"),
		*City.GetName(), BuildMs, NumBoxes(), NumRoofs(), NumGroundPatches(), NumLights(), NumBands(), GridSize.X, GridSize.Y, CellSize / 100.0);
}

void UDreamCityFarComponent::BuildGround(const UDreamCityData& City, const TSet<FIntPoint>& Cells)
{
	using namespace DreamCityFarComponentPrivate;
	namespace Data = DreamCity::Far::Data;
	namespace Parameters = DreamCity::Far::Parameters;
	const FDreamCityFarGround& Earth = City.FarGround;
	AActor* Owner = GetOwner();
	// Its corners' heights, between which the patches are lifted, and its squares' kinds, each read as it is.
	GroundHeights = MakeTexture(Earth.Width + 1, Earth.Height + 1, PF_R32_FLOAT, TF_Bilinear, Earth.Heights.GetData(), sizeof(float), TEXT("DreamCityFarGroundHeights"));
	GroundKinds = MakeTexture(Earth.Width, Earth.Height, PF_G8, TF_Nearest, Earth.Kinds.GetData(), sizeof(uint8), TEXT("DreamCityFarGroundKinds"));
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, DreamCity::Far::GroundMasterPath);
	if (!Master)
	{
		Master = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	GroundMaterial = UMaterialInstanceDynamic::Create(Master, this);
	GroundMaterial->SetTextureParameterValue(Parameters::DrawnCells, DrawnCells);
	GroundMaterial->SetScalarParameterValue(Parameters::GridWidth, bHiding ? static_cast<float>(GridSize.X) : 0.0f);
	GroundMaterial->SetScalarParameterValue(Parameters::GridHeight, bHiding ? static_cast<float>(GridSize.Y) : 0.0f);
	GroundMaterial->SetTextureParameterValue(Parameters::GroundHeights, GroundHeights);
	GroundMaterial->SetTextureParameterValue(Parameters::GroundKinds, GroundKinds);
	GroundMaterial->SetVectorParameterValue(Parameters::GroundOrigin, FLinearColor(static_cast<float>(Earth.Origin.X), static_cast<float>(Earth.Origin.Y), 0.0f, 0.0f));
	GroundMaterial->SetScalarParameterValue(Parameters::GroundStep, static_cast<float>(Earth.Step));
	GroundMaterial->SetVectorParameterValue(Parameters::GroundSquares, FLinearColor(static_cast<float>(Earth.Width), static_cast<float>(Earth.Height), 0.0f, 0.0f));

	// A patch is flat where it is laid and lifted by its material: its bounds as high and low as the ground goes, so that it is
	// not culled as if it lay flat.
	UStaticMesh* Patch = MakePatch(this, DreamCity::Far::PatchSquares);
	float Lowest = 0.0f;
	float Highest = 0.0f;
	for (const float Height : Earth.Heights)
	{
		Lowest = FMath::Min(Lowest, Height);
		Highest = FMath::Max(Highest, Height);
	}
	Patch->SetPositiveBoundsExtension(FVector(0.0, 0.0, Highest));
	Patch->SetNegativeBoundsExtension(FVector(0.0, 0.0, -Lowest));
	Patch->CalculateExtendedBounds();
	Ground = MakeGroup(*Owner, Patch, GroundMaterial);
	TArray<FTransform> Places;
	TArray<FIntPoint> Order = Cells.Array();
	Order.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y < B.Y || (A.Y == B.Y && A.X < B.X); });
	for (const FIntPoint& Cell : Order)
	{
		Places.Add(FTransform(FQuat::Identity, FVector(Cell.X * CellSize, Cell.Y * CellSize, 0.0), FVector(CellSize / 100.0, CellSize / 100.0, 1.0)));
	}
	Ground->AddInstances(Places, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
	float Values[Data::Count] = {};
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		Values[Data::CellX] = static_cast<float>(Order[Index].X - GridMin.X);
		Values[Data::CellY] = static_cast<float>(Order[Index].Y - GridMin.Y);
		Ground->SetCustomData(Index, Values, /*bMarkRenderStateDirty*/ false);
	}
	Ground->MarkRenderStateDirty();
}

void UDreamCityFarComponent::BuildResident(const UDreamCityData& City, DreamCity::Far::FResident&& Made)
{
	using namespace DreamCityFarComponentPrivate;
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent() || Made.IsEmpty())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const auto Add = [this](UPrimitiveComponent* Component, const FIntPoint& Cell)
	{
		ResidentIn.Add(Cell, Resident.Add(Component));
		ResidentCells.AddUnique(Cell);
	};
	// Its landmarks' pieces, a group's in a cell, drawn as their cells draw them.
	TMap<FString, UStaticMesh*> Meshes;
	for (const DreamCity::Far::FResidentPieces& Pieces : Made.Pieces)
	{
		if (!City.Instances.IsValidIndex(Pieces.Group))
		{
			continue;
		}
		const FDreamCityInstanceGroup& Group = City.Instances[Pieces.Group];
		UStaticMesh* const* Known = Meshes.Find(Group.Mesh);
		UStaticMesh* Mesh = Known ? *Known : Meshes.Add(Group.Mesh,
			LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Mesh || Group.bDecal)
		{
			continue;
		}
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		Component->SetStaticMesh(Mesh);
		if (Group.Mesh.IsEmpty())
		{
			// A piece with no mesh is a box, as the city draws it.
			Component->SetMaterial(0, DreamCityDrawing::MaterialFor(this, DreamCityDrawing::BoxKind, FString()));
		}
		DreamCity::ApplyMaterials(*Component, Group.Materials);
		PlaceResident(*Component, *Owner);
		Component->RegisterComponent();
		Component->SetWorldTransform(FTransform::Identity);
		TArray<FTransform> Transforms;
		TArray<FVector3f> PieceTints;
		TArray<FVector2f> PieceGrimes;
		TArray<FVector3f> PieceLights;
		for (const int32 Index : Pieces.Indices)
		{
			Transforms.Add(Group.Transforms[Index]);
			if (!Group.Tints.IsEmpty())
			{
				PieceTints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
			}
			if (!Group.Grimes.IsEmpty())
			{
				PieceGrimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
			}
			if (!Group.Lights.IsEmpty())
			{
				PieceLights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
			}
		}
		Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		DreamCity::ApplyCustomData(*Component, 0, PieceTints, PieceGrimes, PieceLights);
		LandmarkPieces += Transforms.Num();
		ResidentBytes += GroupBytes(Component);
		Add(Component, Pieces.Cell);
	}
	// Its raised lines' surfaces, a mesh a cell.
	TMap<FString, UMaterialInterface*> Materials;
	for (DreamCity::Far::FResidentSurfaces& Each : Made.Raised)
	{
		TArray<UMaterialInterface*> Sections;
		for (const FDreamCitySurfaceMesh& Surface : Each.Surfaces)
		{
			const FString Path = DreamCity::SurfaceMaterialPath(Surface);
			const FString Key = FString::Printf(TEXT("%d:%s"), static_cast<int32>(Surface.Kind), *Path);
			UMaterialInterface* const* Known = Materials.Find(Key);
			Sections.Add(Known ? *Known : Materials.Add(Key, DreamCityDrawing::MaterialFor(this, static_cast<uint8>(Surface.Kind), Path)));
			RaisedTriangles += Surface.Indices.Num() / 3;
			ResidentBytes += Surface.Positions.Num() * static_cast<int64>(sizeof(FVector3f) + sizeof(FVector2f) + sizeof(FVector3f) * 2) + Surface.Indices.Num() * static_cast<int64>(sizeof(int32));
		}
		UDynamicMeshComponent* Component = NewObject<UDynamicMeshComponent>(Owner, NAME_None, RF_Transient);
		PlaceResident(*Component, *Owner);
		DreamCityDrawing::SetMesh(*Component, DreamCityDrawing::MeshOf(Each.Surfaces));
		Component->ConfigureMaterialSet(Sections);
		Component->SetTwoSided(true);
		Component->RegisterComponent();
		++RaisedCells;
		Add(Component, Each.Cell);
	}
	for (const FIntPoint& Cell : ResidentCells)
	{
		ShowResident(Cell);
	}
	CountCosts();
	UE_LOG(LogDreamCity, Display, TEXT("DreamCity far view of %s drew its landmarks and raised lines as they are in %.1f ms: %d lots, %d pieces in %d groups, %d triangles in %d cells; %.1f MB"),
		*City.GetName(), (FPlatformTime::Seconds() - Began) * 1000.0, Landmarks.Num(), LandmarkPieces, Resident.Num() - RaisedCells, RaisedTriangles, RaisedCells,
		ResidentBytes / (1024.0 * 1024.0));
}

bool UDreamCityFarComponent::IsResidentShown(const FIntPoint& Cell) const
{
	return bResidentShown && !IsCellHidden(Cell);
}

void UDreamCityFarComponent::ShowResident(const FIntPoint& Cell)
{
	const bool bShow = IsResidentShown(Cell);
	for (auto It = ResidentIn.CreateConstKeyIterator(Cell); It; ++It)
	{
		UPrimitiveComponent* Component = Resident.IsValidIndex(It.Value()) ? Resident[It.Value()].Get() : nullptr;
		if (Component && Component->IsVisible() != bShow)
		{
			Component->SetVisibility(bShow);
		}
	}
}

void UDreamCityFarComponent::Clear(const bool bKeepDrawn)
{
	DreamCity::Drawn::OnDrawn().Remove(DrawnHandle);
	DreamCity::Drawn::OnGone().Remove(GoneHandle);
	DrawnHandle.Reset();
	GoneHandle.Reset();
	for (TObjectPtr<UInstancedStaticMeshComponent>* Group : { &Boxes, &Roofs, &Ground, &Lights, &Traffic })
	{
		if (*Group)
		{
			(*Group)->DestroyComponent();
			*Group = nullptr;
		}
	}
	for (const TObjectPtr<UPrimitiveComponent>& Each : Resident)
	{
		if (Each)
		{
			Each->DestroyComponent();
		}
	}
	Resident.Reset();
	ResidentCells.Reset();
	ResidentIn.Reset();
	Landmarks.Reset();
	LandmarkPieces = 0;
	RaisedCells = 0;
	RaisedTriangles = 0;
	ResidentBytes = 0;
	bResidentShown = true;
	PendingResident = TFuture<DreamCity::Far::FResident>();
	Pending = TFuture<TArray<FDreamCityFarMass>>();
	Masses.Reset();
	DrawnCells = nullptr;
	GroundHeights = nullptr;
	GroundKinds = nullptr;
	Storeys = nullptr;
	Cards = nullptr;
	CardCount = 0;
	Material = nullptr;
	LiteMaterial = nullptr;
	GroundMaterial = nullptr;
	LightsMaterial = nullptr;
	TrafficMaterial = nullptr;
	TideTable = nullptr;
	bTrafficRead = false;
	for (int32& Count : LightCounts)
	{
		Count = 0;
	}
	BuiltFor.Reset();
	BuiltRevision = INDEX_NONE;
	Grower.Reset();
	LotCells.Reset();
	Hidden.Reset();
	HiddenCount = 0;
	for (DreamCity::Far::FFarLayerCost& Cost : Costs)
	{
		Cost = DreamCity::Far::FFarLayerCost();
	}
	if (!bKeepDrawn)
	{
		DrawnBy.Reset();
		Warming.Reset();
	}
	GridSize = FIntPoint::ZeroValue;
	bHiding = false;
	Applied = INDEX_NONE;
}

void UDreamCityFarComponent::HearDrawn(const FDreamCityDrawnCell& Cell)
{
	// Its city's cells, baked or grown at run time at the size it cuts it in; a preview's squares are of another size.
	if (Cell.City != BuiltFor.Get() || !Cell.Owner || Cell.Owner->GetWorld() != GetWorld())
	{
		return;
	}
	const UDreamCityRuntimeComponent* Grows = Cast<UDreamCityRuntimeComponent>(Cell.Owner);
	if (!Cell.Owner->IsA<ADreamCityCellActor>() && !(Grows && Grows->CellSize == CellSize))
	{
		return;
	}
	TSet<FObjectKey>& By = DrawnBy.FindOrAdd(Cell.Cell);
	const bool bFirst = By.IsEmpty();
	By.Add(FObjectKey(Cell.Owner));
	if (bFirst && !IsCellHidden(Cell.Cell))
	{
		const UWorld* World = GetWorld();
		Warming.Add(Cell.Cell, World ? World->GetRealTimeSeconds() : 0.0);
	}
}

void UDreamCityFarComponent::HearGone(const UObject& Owner, const FIntPoint& Cell)
{
	TSet<FObjectKey>* By = DrawnBy.Find(Cell);
	if (!By || By->Remove(FObjectKey(&Owner)) == 0 || !By->IsEmpty())
	{
		return;
	}
	// Shown again at once: its pieces go now, and nothing may stand where they stood.
	DrawnBy.Remove(Cell);
	Warming.Remove(Cell);
	SetHidden(Cell, false);
}

void UDreamCityFarComponent::SetHidden(const FIntPoint& Cell, const bool bInHidden)
{
	const FIntPoint At = Cell - GridMin;
	if (!bHiding || !DrawnCells || At.X < 0 || At.Y < 0 || At.X >= GridSize.X || At.Y >= GridSize.Y)
	{
		return;
	}
	uint8& Texel = Hidden[At.Y * GridSize.X + At.X];
	const uint8 Value = bInHidden ? 255 : 0;
	if (Texel != Value)
	{
		HiddenCount += bInHidden ? 1 : -1;
		INC_DWORD_STAT(STAT_DreamCityFarTexels);
		Texel = Value;
		DreamCityFarComponentPrivate::Upload(*DrawnCells, At, Value);
		ShowResident(Cell);
	}
}

void UDreamCityFarComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SCOPE_CYCLE_COUNTER(STAT_DreamCityFarTick);
	const uint64 Began = FPlatformTime::Cycles64();
	ON_SCOPE_EXIT
	{
		TickMs = FMath::Lerp(TickMs, FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began), 0.05);
		if (BuiltFor.IsValid())
		{
			namespace Far = DreamCity::Far;
			INC_DWORD_STAT_BY(STAT_DreamCityFarBoxes, Costs[static_cast<int32>(Far::EFarLayer::Buildings)].Instances);
			INC_DWORD_STAT_BY(STAT_DreamCityFarGround, Costs[static_cast<int32>(Far::EFarLayer::Ground)].Instances);
			INC_DWORD_STAT_BY(STAT_DreamCityFarLights, Costs[static_cast<int32>(Far::EFarLayer::Lights)].Instances);
			INC_DWORD_STAT_BY(STAT_DreamCityFarBands, Costs[static_cast<int32>(Far::EFarLayer::Traffic)].Instances);
			INC_DWORD_STAT_BY(STAT_DreamCityFarDrawn, DrawnBy.Num());
			INC_DWORD_STAT_BY(STAT_DreamCityFarHidden, HiddenCount);
			int64 Bytes = 0;
			for (const Far::FFarLayerCost& Cost : Costs)
			{
				Bytes += Cost.Bytes;
			}
			INC_DWORD_STAT_BY(STAT_DreamCityFarMemory, static_cast<uint32>(Bytes / 1024));
		}
	};
	const ADreamCityActor* CityActor = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* City = CityActor ? CityActor->City.Get() : nullptr;
	const int32 Quality = WantedQuality();
	const bool bDrawn = ShouldDraw();
	// Built once drawn at any quality, and kept as its quality changes: changing it makes nothing again.
	const bool bWanted = bDrawn && (Quality > DreamCity::Far::Quality::Off || BuiltFor.IsValid());
	// Its city changed or baked again, a grower come or gone or cutting it in cells of another size, or whether it is drawn:
	// made again.
	const UDreamCityRuntimeComponent* Grows = CityActor ? CityActor->FindComponentByClass<UDreamCityRuntimeComponent>() : nullptr;
	const bool bRecut = BuiltFor.IsValid() && (Grows != Grower.Get() || (Grows && Grows->CellSize != CellSize));
	// The game's round changed: what stands in it alone drawn, the cells drawn as they are.
	const bool bRound = BuiltFor.IsValid() && RoundNow() != BuiltRound;
	if ((bWanted && (City != BuiltFor.Get() || (City && City->Revision != BuiltRevision) || bRecut || bRound)) || (!bDrawn && BuiltFor.IsValid()))
	{
		// Its city baked again at the same cells' size: the cells drawn as they are, whoever told of them first.
		Rebuild(bWanted && City && City == BuiltFor.Get() && !bRecut);
	}
	if (Pending.IsValid() && Pending.IsReady())
	{
		const TArray<FDreamCityFarMass> Worked = Pending.Get();
		Pending = TFuture<TArray<FDreamCityFarMass>>();
		if (const UDreamCityData* For = BuiltFor.Get())
		{
			BuildBegan = FPlatformTime::Seconds();
			TArray<FDreamCityFarMass> Celled = DreamCity::Far::MassesIn(Worked, BuiltRound);
			DreamCity::Far::SetLotCells(Celled, LotCells);
			Build(*For, Celled, CellSize);
		}
	}
	if (PendingResident.IsValid() && PendingResident.IsReady())
	{
		DreamCity::Far::FResident Made = PendingResident.Consume();
		PendingResident = TFuture<DreamCity::Far::FResident>();
		// Drawn once its boxes are: its cells hidden as theirs are.
		if (const UDreamCityData* For = BuiltFor.Get(); For && !Pending.IsValid())
		{
			BuildResident(*For, MoveTemp(Made));
		}
		else if (For)
		{
			PendingResident = MakeFulfilledPromise<DreamCity::Far::FResident>(MoveTemp(Made)).GetFuture();
		}
	}
	if (!Warming.IsEmpty() && DrawnCells)
	{
		const UWorld* World = GetWorld();
		const double Now = World ? World->GetRealTimeSeconds() : 0.0;
		for (auto It = Warming.CreateIterator(); It; ++It)
		{
			if (Now - It.Value() >= DreamCity::Far::Warmup)
			{
				SetHidden(It.Key(), true);
				It.RemoveCurrent();
			}
		}
	}
	if (BuiltFor.IsValid())
	{
		ApplyQuality(Quality);
	}
	// The world's traffic as it comes to be: where its vehicles are about the players.
	if (Traffic && !bTrafficRead && ReadTraffic() && TrafficMaterial)
	{
		TrafficMaterial->SetScalarParameterValue(DreamCity::Far::Parameters::NearFrom, static_cast<float>(TrafficNear.X));
		TrafficMaterial->SetScalarParameterValue(DreamCity::Far::Parameters::NearTo, static_cast<float>(TrafficNear.Y));
		TrafficMaterial->SetScalarParameterValue(DreamCity::Far::Parameters::Density, TrafficDensity);
	}
}
