// Copyright DreamMoon. All Rights Reserved.

#include "Vehicles/DreamCityVehicleImport.h"

#include "AnimationRuntime.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "DreamCityChaosVehicle.h"
#include "DreamCityVehicleLook.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "IAssetTools.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "InterchangeManager.h"
#include "InterchangeProjectSettings.h"
#include "InterchangeSourceData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "DreamCityLog.h"
#include "Engine/Blueprint.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityVehicleImportPrivate
{
	using namespace DreamCity::Vehicles;

	/** The bones the standard names, but the wheels' (wheel_*): a van's doors at its back, door_bl and door_br, among its doors. */
	const TArray<FName>& StandardBones()
	{
		static const TArray<FName> Names = { TEXT("root"), TEXT("body"), TEXT("door_fl"), TEXT("door_fr"), TEXT("door_rl"), TEXT("door_rr"), TEXT("door_bl"),
			TEXT("door_br"), TEXT("hood"), TEXT("trunk"), TEXT("bumper_f"), TEXT("bumper_r") };
		return Names;
	}

	/**
	 * The parts that come loose, of the standard's bones: told by their names' beginnings, so any door_* is a door -- at its
	 * side or at its back -- and any bumper_* a bumper. A bone the standard does not name is said (StandardBones) but, so
	 * begun, still a part.
	 */
	bool IsPart(const FName Bone)
	{
		const FString Name = Bone.ToString();
		return Name.StartsWith(TEXT("door_")) || Name == TEXT("hood") || Name == TEXT("trunk") || Name.StartsWith(TEXT("bumper_"));
	}

	const TArray<FName>& StandardSlots()
	{
		static const TArray<FName> Names = { TEXT("Paint"), TEXT("Trim"), TEXT("Glass"), TEXT("Lamps"), TEXT("Interior"), TEXT("Wheels"), TEXT("Plate") };
		return Names;
	}

	/**
	 * A wheel bone's place by its name: which axle, counted from the front, and its side -- wheel_fl, wheel_fr, wheel_rl and
	 * wheel_rr, or wheel_<axle>_<l or r>, axles numbered from the front. False for a name of neither form.
	 */
	bool WheelName(const FName Bone, int32& OutAxle, bool& bOutLeft)
	{
		const FString Name = Bone.ToString();
		if (!Name.StartsWith(TEXT("wheel_")))
		{
			return false;
		}
		const FString Rest = Name.RightChop(6);
		if (Rest.Len() == 2 && (Rest[0] == TEXT('f') || Rest[0] == TEXT('r')) && (Rest[1] == TEXT('l') || Rest[1] == TEXT('r')))
		{
			OutAxle = Rest[0] == TEXT('f') ? 0 : 1;
			bOutLeft = Rest[1] == TEXT('l');
			return true;
		}
		FString Axle;
		FString Side;
		if (Rest.Split(TEXT("_"), &Axle, &Side) && Axle.IsNumeric() && (Side == TEXT("l") || Side == TEXT("r")))
		{
			OutAxle = FCString::Atoi(*Axle);
			bOutLeft = Side == TEXT("l");
			return true;
		}
		return false;
	}

	/** A vertex of the mesh as it was made, the one bone it is on, and its slot. */
	struct FVertex
	{
		FVector3f Position;
		int32 Bone = INDEX_NONE;
		FName Slot;
		FColor Colour;
	};

	FString Joined(const TArray<FString>& Items, const int32 AtMost = 8)
	{
		FString Out;
		for (int32 Index = 0; Index < Items.Num() && Index < AtMost; ++Index)
		{
			Out += (Index ? TEXT(", ") : TEXT("")) + Items[Index];
		}
		return Items.Num() > AtMost ? Out + FString::Printf(TEXT(" and %d more"), Items.Num() - AtMost) : Out;
	}

	/**
	 * What the import is told: the project's own pipelines for an FBX, as it imports one, with no physics asset made -- the tool
	 * makes its own; with the FBX importer of old, its options of a skeletal mesh, materials and vertex colours as they are.
	 * Pipelines made for it are rooted until the import is done.
	 */
	UObject* ImportOptions(const FString& Fbx, UObject& Outer, TArray<UObject*>& Rooted)
	{
		UInterchangeManager& Manager = UInterchangeManager::GetInterchangeManager();
		const UInterchangeSourceData* Source = UInterchangeManager::CreateSourceData(Fbx);
		if (Source && UInterchangeManager::IsInterchangeImportEnabled() && Manager.CanTranslateSourceData(Source))
		{
			const FName StackName = FInterchangeProjectSettingsUtils::GetDefaultPipelineStackName(false, *Source);
			const FInterchangeImportSettings& Settings = FInterchangeProjectSettingsUtils::GetDefaultImportSettings(false);
			if (const FInterchangePipelineStack* Stack = Settings.PipelineStacks.Find(StackName))
			{
				const TArray<FSoftObjectPath>* Pipelines = &Stack->Pipelines;
				UE::Interchange::FScopedTranslator Translator(Source);
				for (const FInterchangeTranslatorPipelines& Each : Stack->PerTranslatorPipelines)
				{
					const UClass* TranslatorClass = Each.Translator.LoadSynchronous();
					if (TranslatorClass && Translator.GetTranslator() && Translator.GetTranslator()->IsA(TranslatorClass))
					{
						Pipelines = &Each.Pipelines;
						break;
					}
				}
				UInterchangePipelineStackOverride* Override = NewObject<UInterchangePipelineStackOverride>(&Outer);
				for (const FSoftObjectPath& Path : *Pipelines)
				{
					UInterchangePipelineBase* Default = Cast<UInterchangePipelineBase>(Path.TryLoad());
					UInterchangePipelineBase* Pipeline = Default ? UE::Interchange::GeneratePipelineInstance(Path) : nullptr;
					if (!Pipeline)
					{
						continue;
					}
					Pipeline->TransferAdjustSettings(Default);
					if (UInterchangeGenericAssetsPipeline* Generic = Cast<UInterchangeGenericAssetsPipeline>(Pipeline); Generic && Generic->MeshPipeline)
					{
						Generic->MeshPipeline->bCreatePhysicsAsset = false;
					}
					Pipeline->AddToRoot();
					Rooted.Add(Pipeline);
					Override->AddPipeline(Pipeline);
				}
				return Override;
			}
		}
		UFbxImportUI* Legacy = NewObject<UFbxImportUI>(&Outer);
		Legacy->bAutomatedImportShouldDetectType = false;
		Legacy->bImportAsSkeletal = true;
		Legacy->MeshTypeToImport = FBXIT_SkeletalMesh;
		Legacy->bImportMesh = true;
		Legacy->bCreatePhysicsAsset = false;
		Legacy->bImportAnimations = false;
		Legacy->bImportMaterials = true;
		Legacy->SkeletalMeshImportData->VertexColorImportOption = EVertexColorImportOption::Replace;
		return Legacy;
	}

	UMaterial* MasterAt(const TCHAR* Path)
	{
		return LoadObject<UMaterial>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)));
	}

	/**
	 * The traffic's near glass on a vehicle's Glass slot, unless it has it, or an instance of it, already; its Paint and Lamps
	 * slots have instances of their own (MakePaint, MakeLamps). Every other slot keeps its own -- Interior among them,
	 * single-sided as it was made: the dark face inside the windows it draws hides the far side's outside, seen through them.
	 */
	void Glass(USkeletalMesh& Mesh, TArray<FString>& Lines)
	{
		UMaterial* Master = MasterAt(DreamCity::Traffic::VehicleGlassMasterPath);
		bool bChanged = false;
		for (FSkeletalMaterial& Material : Mesh.GetMaterials())
		{
			if (Material.MaterialSlotName != TEXT("Glass") || !Master)
			{
				continue;
			}
			if (Material.MaterialInterface && Material.MaterialInterface->GetBaseMaterial() == Master)
			{
				Lines.Add(FString::Printf(TEXT("Glass slot: %s, of the traffic's master already"), *Material.MaterialInterface->GetName()));
				continue;
			}
			Lines.Add(FString::Printf(TEXT("Glass slot: given %s"), *Master->GetName()));
			Material.MaterialInterface = Master;
			bChanged = true;
		}
		if (bChanged)
		{
			Mesh.PostEditChange();
			Mesh.MarkPackageDirty();
		}
	}

	/** Slot, of Mesh, given Material, where it has another. */
	void Give(USkeletalMesh& Mesh, FSkeletalMaterial& Slot, UMaterialInterface* Material)
	{
		if (Slot.MaterialInterface != Material)
		{
			Slot.MaterialInterface = Material;
			Mesh.PostEditChange();
			Mesh.MarkPackageDirty();
		}
	}

	FSkeletalMaterial* SlotNamed(USkeletalMesh& Mesh, const FName Name)
	{
		return Mesh.GetMaterials().FindByPredicate([Name](const FSkeletalMaterial& Each) { return Each.MaterialSlotName == Name; });
	}

	/** An instance of Master named Name beside Mesh: the one there, or one made; its parameters cleared, to be set as the tool
	 *  is told, the same each time it is run. */
	UMaterialInstanceConstant* InstanceBeside(const USkeletalMesh& Mesh, const FString& Name, UMaterial& Master)
	{
		UPackage* Package = PackageBeside(Mesh, Name);
		UMaterialInstanceConstant* Instance = FindObject<UMaterialInstanceConstant>(Package, *Name);
		if (!Instance)
		{
			Instance = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(Instance);
		}
		Instance->PreEditChange(nullptr);
		Instance->SetParentEditorOnly(&Master);
		Instance->ClearParameterValuesEditorOnly();
		return Instance;
	}

	/**
	 * The colour of the vehicle's own material for Slot, as its FBX brought it, linear: the slot's material, unless it is of
	 * Master -- the tool gave it -- else the one beside the mesh named as the slot is, which an import leaves there; its
	 * DiffuseColor, as Interchange brings an FBX's, else its BaseColor. False where neither has either; From, the material
	 * read, or none.
	 */
	bool OwnColour(const USkeletalMesh& Mesh, const FSkeletalMaterial& Slot, const UMaterial& Master, FLinearColor& Out, const UMaterialInterface*& From)
	{
		From = Slot.MaterialInterface && Slot.MaterialInterface->GetBaseMaterial() != &Master ? Slot.MaterialInterface.Get() : nullptr;
		if (!From)
		{
			const FString Name = Slot.MaterialSlotName.ToString();
			const FString Path = FPackageName::GetLongPackagePath(Mesh.GetOutermost()->GetName()) / Name;
			From = LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		for (const TCHAR* Parameter : { TEXT("DiffuseColor"), TEXT("BaseColor") })
		{
			if (From && From->GetVectorParameterValue(FHashedMaterialParameterInfo(Parameter), Out))
			{
				return true;
			}
		}
		return false;
	}

	/** Low and high, inclusive. */
	struct FBand
	{
		double Low;
		double High;

		bool Holds(const double Value) const
		{
			return Value >= Low && Value <= High;
		}
	};

	/**
	 * A road vehicle's size, cm, whatever its kind -- from a kei car to a twelve-metre bus or a truck -- for what is far out of
	 * it: made in other units, a hundred times too small or 2.54 times, or its scale set wrongly.
	 */
	constexpr FBand RoadLength = { 250.0, 1300.0 };
	constexpr FBand RoadWidth = { 120.0, 260.0 };
	constexpr FBand RoadHeight = { 100.0, 420.0 };
	/** A road vehicle's wheels' radius, cm, and the span of its axles against its length, whatever its kind. */
	constexpr FBand RoadWheelRadius = { 20.0, 70.0 };
	constexpr FBand RoadSpanOfLength = { 0.45, 0.80 };

	/** Each kind's size, cm, by EVehicleClass. */
	struct FClassSize
	{
		const TCHAR* Name;
		FBand Length;
		FBand Width;
		FBand Height;
	};
	constexpr FClassSize ClassSizes[] = {
		{ TEXT("Compact"), { 250.0, 420.0 }, { 140.0, 180.0 }, { 130.0, 190.0 } },
		{ TEXT("Car"), { 400.0, 520.0 }, { 165.0, 200.0 }, { 130.0, 200.0 } },
		{ TEXT("Van"), { 420.0, 650.0 }, { 170.0, 210.0 }, { 180.0, 290.0 } },
		{ TEXT("Truck"), { 500.0, 1200.0 }, { 190.0, 255.0 }, { 220.0, 400.0 } },
		{ TEXT("Bus"), { 900.0, 1300.0 }, { 230.0, 260.0 }, { 280.0, 420.0 } },
	};

	FString BandText(const FBand& Range)
	{
		return FString::Printf(TEXT("%.0f to %.0f"), Range.Low, Range.High);
	}

	/** The units a vehicle of Size, out of a road vehicle's, was most likely made in: each by which it would be one, and its size so. */
	FString LikelyUnits(const FVector& Size)
	{
		struct FUnit
		{
			const TCHAR* Said;
			double Times;
		};
		static const FUnit Units[] = { { TEXT("made in metres"), 100.0 }, { TEXT("made in inches"), 2.54 }, { TEXT("made in decimetres"), 10.0 },
			{ TEXT("made in millimetres"), 0.1 }, { TEXT("its scale a hundred times too large"), 0.01 } };
		TArray<FString> Each;
		for (const FUnit& Unit : Units)
		{
			const FVector Would = Size * Unit.Times;
			if (RoadLength.Holds(Would.X) && RoadWidth.Holds(Would.Y) && RoadHeight.Holds(Would.Z))
			{
				Each.Add(FString::Printf(TEXT("%s, it would be %.0f long, %.0f wide and %.0f high"), Unit.Said, Would.X, Would.Y, Would.Z));
			}
		}
		return Each.Num() ? TEXT("most likely its units are wrong -- ") + FString::Join(Each, TEXT("; or ")) : FString(TEXT("most likely its units or its scale are wrong"));
	}
}

namespace DreamCity::Vehicles
{
	void AddDiagnostic(TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& Message, const UObject* About)
	{
		FDreamCityDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.Message = Message;
		Diagnostic.Object = About ? About->GetPathName() : FString();
	}

	double FShape::WheelBase() const
	{
		if (Axles.Num() < 2)
		{
			return 0.0;
		}
		double Rest = 0.0;
		for (int32 Axle = 1; Axle < Axles.Num(); ++Axle)
		{
			Rest += Axles[Axle];
		}
		return Axles[0] - Rest / (Axles.Num() - 1);
	}

	double FShape::Middle() const
	{
		return Axles.IsEmpty() ? 0.0 : Axles[0] - WheelBase() * 0.5;
	}

	double FShape::AxleHeight() const
	{
		double Sum = 0.0;
		for (const FWheel& Wheel : Wheels)
		{
			Sum += Wheel.Center.Z;
		}
		return Wheels.Num() ? Sum / Wheels.Num() : 0.0;
	}

	UPackage* PackageBeside(const USkeletalMesh& Mesh, const FString& Name)
	{
		const FString Path = FPackageName::GetLongPackagePath(Mesh.GetOutermost()->GetName()) / Name;
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		return Package;
	}

	bool ClassOf(const FString& Name, EVehicleClass& Out)
	{
		using namespace DreamCityVehicleImportPrivate;
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(ClassSizes)); ++Index)
		{
			if (Name.Equals(ClassSizes[Index].Name, ESearchCase::IgnoreCase))
			{
				Out = static_cast<EVehicleClass>(Index);
				return true;
			}
		}
		return false;
	}

	FKindOfSize KindOfSize(const FShape& Shape, const FOptions& Options)
	{
		using namespace DreamCityVehicleImportPrivate;
		FKindOfSize Out;
		const bool bBusSized = Shape.IsBusSized();
		const TOptional<EVehicleClass>& Class = Options.Class;
		const bool bHeavy = Class.IsSet() ? (*Class == EVehicleClass::Truck || *Class == EVehicleClass::Bus) : bBusSized;
		const bool bBus = Class.IsSet() ? *Class == EVehicleClass::Bus : bBusSized;
		Out.Mass = Options.Mass > 0.0f ? Options.Mass : (bHeavy ? 12000.0f : 1500.0f);
		Out.Role = Options.Role.Get(bBus ? EDreamCityVehicleRole::Bus : EDreamCityVehicleRole::Car);
		const FString Kind = Class.IsSet() ? FString(ClassSizes[static_cast<int32>(*Class)].Name).ToLower() : FString();
		Out.Size = Class.IsSet() ? FString::Printf(TEXT("a %s, as said"), *Kind) : bBusSized ? TEXT("longer than 9 m, a bus's size") : TEXT("a car's size");
		Out.MassOf = Options.Mass > 0.0f ? FString() : Class.IsSet() ? FString::Printf(TEXT(", a %s's"), *Kind) : bBusSized ? TEXT(", a bus's") : TEXT(", a car's");
		return Out;
	}

	void CheckStanding(const FShape& Shape, const double Lowest, TArray<FDreamCityDiagnostic>& Diagnostics, const UObject* About)
	{
		double Track = 0.0;
		for (const FWheel& Wheel : Shape.Wheels)
		{
			Track += Wheel.Center.Y / Shape.Wheels.Num();
		}
		const double Middle = Shape.Middle();
		if (FMath::Abs(Lowest) > 1.0 || FMath::Abs(Middle) > 2.0 || FMath::Abs(Track) > 2.0)
		{
			AddDiagnostic(Diagnostics, Codes::OffGround, EDreamCityDiagnosticSeverity::Warning,
				FString::Printf(TEXT("its wheels stand at Z = 0, its origin halfway along its wheelbase and between its wheels: lowest at %.1f, wheelbase's middle at X %.1f, wheels' at Y %.1f"),
					Lowest, Middle, Track), About);
		}
	}

	void CheckSize(const FShape& Shape, const TOptional<EVehicleClass>& Class, TArray<FDreamCityDiagnostic>& Diagnostics, const UObject* About)
	{
		using namespace DreamCityVehicleImportPrivate;
		// A road vehicle's size, whatever its kind: out of it, its units are most likely wrong.
		const FVector Size = Shape.Bounds.IsValid ? Shape.Bounds.GetSize() : FVector::ZeroVector;
		if (!RoadLength.Holds(Size.X) || !RoadWidth.Holds(Size.Y) || !RoadHeight.Holds(Size.Z))
		{
			AddDiagnostic(Diagnostics, Codes::OddSize, EDreamCityDiagnosticSeverity::Warning, FString::Printf(TEXT("%.1f long, %.1f wide and %.1f high, where a road vehicle is %s long, %s wide and %s high, in centimetres: %s"),
				Size.X, Size.Y, Size.Z, *BandText(RoadLength), *BandText(RoadWidth), *BandText(RoadHeight), *LikelyUnits(Size)), About);
		}
		// Its wheels and the span of its axles a road vehicle's, whatever its kind: what a mistaken scale or shape puts out.
		TArray<FString> OddWheels;
		for (const FWheel& Wheel : Shape.Wheels)
		{
			if (!RoadWheelRadius.Holds(Wheel.Radius))
			{
				OddWheels.Add(FString::Printf(TEXT("%s %.1f"), *Wheel.Bone.ToString(), Wheel.Radius));
			}
		}
		if (OddWheels.Num())
		{
			AddDiagnostic(Diagnostics, Codes::OddWheel, EDreamCityDiagnosticSeverity::Warning, FString::Printf(TEXT("a road vehicle's wheels are %s in radius: %s"),
				*BandText(RoadWheelRadius), *FString::Join(OddWheels, TEXT(", "))), About);
		}
		const double Span = Size.X > 0.0 ? Shape.WheelBase() / Size.X : 0.0;
		if (Shape.Axles.Num() >= 2 && !RoadSpanOfLength.Holds(Span))
		{
			AddDiagnostic(Diagnostics, Codes::OddWheelBase, EDreamCityDiagnosticSeverity::Warning, FString::Printf(TEXT("between its axles %.1f of its %.1f length, %.2f of it, where a road vehicle's is %.2f to %.2f of it"),
				Shape.WheelBase(), Size.X, Span, RoadSpanOfLength.Low, RoadSpanOfLength.High), About);
		}
		// Its kind's size, said: out of it, only told -- a kind's size is the design's to say, not the check's.
		if (Class.IsSet())
		{
			const FClassSize& Kind = ClassSizes[static_cast<int32>(Class.GetValue())];
			if (!Kind.Length.Holds(Size.X) || !Kind.Width.Holds(Size.Y) || !Kind.Height.Holds(Size.Z))
			{
				AddDiagnostic(Diagnostics, Codes::NotItsClass, EDreamCityDiagnosticSeverity::Info, FString::Printf(TEXT("%.1f long, %.1f wide and %.1f high, where a %s is %s long, %s wide and %s high"),
					Size.X, Size.Y, Size.Z, Kind.Name, *BandText(Kind.Length), *BandText(Kind.Width), *BandText(Kind.Height)), About);
			}
		}
	}

	bool Read(const USkeletalMesh& Mesh, FShape& Out, TArray<FDreamCityDiagnostic>& Diagnostics, const TOptional<EVehicleClass>& Class)
	{
		using namespace DreamCityVehicleImportPrivate;
		Out = FShape();
		const FString MeshName = Mesh.GetName();
		Out.Name = MeshName.StartsWith(TEXT("SK_Veh_")) ? MeshName.RightChop(7) : MeshName;
		bool bMade = true;
		const auto Error = [&](const TCHAR* Code, const FString& Message)
		{
			AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Error, Message, &Mesh);
			bMade = false;
		};
		const auto Warn = [&](const TCHAR* Code, const FString& Message)
		{
			AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Warning, Message, &Mesh);
		};

		// Its bones: root first, the body; none turned or scaled; any the standard does not name said.
		const FReferenceSkeleton& Bones = Mesh.GetRefSkeleton();
		if (Bones.GetNum() == 0 || Bones.GetBoneName(0) != TEXT("root"))
		{
			Error(Codes::MissingBone, TEXT("its first bone is not root"));
		}
		const int32 Body = Bones.FindBoneIndex(TEXT("body"));
		if (Body == INDEX_NONE)
		{
			Error(Codes::MissingBone, TEXT("it has no bone body"));
		}
		TArray<FString> Turned;
		TArray<FString> Unknown;
		TArray<FVector> BoneAt;
		for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
		{
			const FTransform& Pose = Bones.GetRefBonePose()[Bone];
			const FName Name = Bones.GetBoneName(Bone);
			if (!Pose.GetRotation().Equals(FQuat::Identity, 1.0e-4) || !Pose.GetScale3D().Equals(FVector::OneVector, 1.0e-4))
			{
				Turned.Add(FString::Printf(TEXT("%s turned %s, scaled %s"), *Name.ToString(), *Pose.GetRotation().Rotator().ToCompactString(), *Pose.GetScale3D().ToCompactString()));
			}
			int32 Axle = 0;
			bool bLeft = false;
			if (!StandardBones().Contains(Name) && !WheelName(Name, Axle, bLeft))
			{
				Unknown.Add(Name.ToString());
			}
			BoneAt.Add(FAnimationRuntime::GetComponentSpaceTransformRefPose(Bones, Bone).GetLocation());
		}
		if (Turned.Num())
		{
			Error(Codes::TurnedBone, FString::Printf(TEXT("bones are placed, not turned or scaled: %s"), *Joined(Turned)));
		}
		if (Unknown.Num())
		{
			Warn(Codes::UnknownBone, FString::Printf(TEXT("bones the standard does not name, left as they are: %s"), *Joined(Unknown)));
		}

		const FSkeletalMeshModel* Model = Mesh.GetImportedModel();
		if (!Model || Model->LODModels.Num() == 0 || Model->LODModels[0].Sections.Num() == 0)
		{
			Error(Codes::NoMesh, TEXT("it has no geometry as it was imported"));
			return false;
		}
		const FSkeletalMeshLODModel& Lod = Model->LODModels[0];
		const TArray<FSkeletalMaterial>& Materials = Mesh.GetMaterials();

		// Its vertices, each on one bone, weighted 1.
		TArray<FVertex> Vertices;
		TArray<FString> Shared;
		TSet<FVector3f> SharedAt;
		int32 NumShared = 0;
		for (const FSkelMeshSection& Section : Lod.Sections)
		{
			const FName Slot = Materials.IsValidIndex(Section.MaterialIndex) ? Materials[Section.MaterialIndex].MaterialSlotName : NAME_None;
			Vertices.SetNum(FMath::Max(Vertices.Num(), static_cast<int32>(Section.BaseVertexIndex) + Section.SoftVertices.Num()));
			for (int32 Index = 0; Index < Section.SoftVertices.Num(); ++Index)
			{
				const FSoftSkinVertex& Soft = Section.SoftVertices[Index];
				FVertex& Vertex = Vertices[Section.BaseVertexIndex + Index];
				Vertex.Position = Soft.Position;
				Vertex.Slot = Slot;
				Vertex.Colour = Soft.Color;
				int32 Influences = 0;
				uint16 Heaviest = 0;
				for (int32 Influence = 0; Influence < MAX_TOTAL_INFLUENCES; ++Influence)
				{
					if (Soft.InfluenceWeights[Influence] > 0)
					{
						++Influences;
						if (Soft.InfluenceWeights[Influence] > Heaviest && Section.BoneMap.IsValidIndex(Soft.InfluenceBones[Influence]))
						{
							Heaviest = Soft.InfluenceWeights[Influence];
							Vertex.Bone = Section.BoneMap[Soft.InfluenceBones[Influence]];
						}
					}
				}
				// Counted once a place: a corner split for its normals or texture coordinates is one vertex as it was made.
				if (Influences != 1 && !SharedAt.Contains(Soft.Position))
				{
					SharedAt.Add(Soft.Position);
					++NumShared;
					if (Shared.Num() < 20)
					{
						TArray<FString> On;
						for (int32 Influence = 0; Influence < MAX_TOTAL_INFLUENCES; ++Influence)
						{
							if (Soft.InfluenceWeights[Influence] > 0 && Section.BoneMap.IsValidIndex(Soft.InfluenceBones[Influence]))
							{
								On.Add(FString::Printf(TEXT("%s %.2f"), *Bones.GetBoneName(Section.BoneMap[Soft.InfluenceBones[Influence]]).ToString(),
									Soft.InfluenceWeights[Influence] / 65535.0f));
							}
						}
						Shared.Add(FString::Printf(TEXT("(%s) on %s"), *FVector(Soft.Position).ToCompactString(), *FString::Join(On, TEXT(" and "))));
					}
				}
			}
			Out.Triangles += Section.NumTriangles;
			Out.LampTriangles += Slot == TEXT("Lamps") ? Section.NumTriangles : 0;
		}
		if (NumShared)
		{
			Error(Codes::SharedVertex, FString::Printf(TEXT("%d vertices are on more than one bone, or less than wholly on one: %s"), NumShared, *Joined(Shared, 20)));
		}
		for (const FVertex& Vertex : Vertices)
		{
			Out.Bounds += FVector(Vertex.Position);
		}

		// Its wheels: their bones by name, their axles by where they stand, front to back; each measured from its vertices,
		// its Wheels slot's if it has them.
		TArray<int32> NameAxles;
		for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
		{
			FWheel Wheel;
			int32 NameAxle = 0;
			if (!WheelName(Bones.GetBoneName(Bone), NameAxle, Wheel.bLeft))
			{
				continue;
			}
			Wheel.Bone = Bones.GetBoneName(Bone);
			Wheel.Center = BoneAt[Bone];
			bool bOwnSlot = false;
			for (const FVertex& Vertex : Vertices)
			{
				bOwnSlot |= Vertex.Bone == Bone && Vertex.Slot == TEXT("Wheels");
			}
			double MinY = TNumericLimits<double>::Max();
			double MaxY = TNumericLimits<double>::Lowest();
			for (const FVertex& Vertex : Vertices)
			{
				if (Vertex.Bone == Bone && (!bOwnSlot || Vertex.Slot == TEXT("Wheels")))
				{
					Wheel.Radius = FMath::Max(Wheel.Radius, FVector2D(Vertex.Position.X - Wheel.Center.X, Vertex.Position.Z - Wheel.Center.Z).Size());
					MinY = FMath::Min(MinY, static_cast<double>(Vertex.Position.Y));
					MaxY = FMath::Max(MaxY, static_cast<double>(Vertex.Position.Y));
				}
			}
			if (Wheel.Radius <= 0.0)
			{
				Error(Codes::BareWheel, FString::Printf(TEXT("%s has no vertices on it to measure its wheel by"), *Wheel.Bone.ToString()));
				continue;
			}
			Wheel.Width = MaxY - MinY;
			Out.Wheels.Add(Wheel);
			NameAxles.Add(NameAxle);
		}
		// Axles by where the wheels stand: a wheel within 5 cm of an axle's X is on it.
		TArray<int32> Order;
		for (int32 Index = 0; Index < Out.Wheels.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.Sort([&Out](const int32 A, const int32 B) { return Out.Wheels[A].Center.X > Out.Wheels[B].Center.X; });
		for (const int32 Index : Order)
		{
			FWheel& Wheel = Out.Wheels[Index];
			if (Out.Axles.IsEmpty() || FMath::Abs(Out.Axles.Last() - Wheel.Center.X) > 5.0)
			{
				Out.Axles.Add(Wheel.Center.X);
			}
			Wheel.Axle = Out.Axles.Num() - 1;
		}
		bool bTwoSides = Out.Axles.Num() >= 2;
		for (int32 Axle = 0; Axle < Out.Axles.Num(); ++Axle)
		{
			bool bLeft = false;
			bool bRight = false;
			for (const FWheel& Wheel : Out.Wheels)
			{
				bLeft |= Wheel.Axle == Axle && Wheel.bLeft;
				bRight |= Wheel.Axle == Axle && !Wheel.bLeft;
			}
			bTwoSides &= bLeft && bRight;
		}
		if (!bTwoSides)
		{
			Error(Codes::MissingBone, FString::Printf(TEXT("its wheels must stand on two axles at least, a left and a right on each: wheel_fl, wheel_fr, wheel_rl and wheel_rr, or wheel_<axle>_<l or r>; %d found on %d axles"),
				Out.Wheels.Num(), Out.Axles.Num()));
		}
		// Its front along +X, its left along -Y: the wheels named nearer the front stand further along X, the left ones below 0 in Y.
		TArray<FString> Wrong;
		for (int32 A = 0; A < Out.Wheels.Num(); ++A)
		{
			const FWheel& Wheel = Out.Wheels[A];
			if (Wheel.bLeft != (Wheel.Center.Y < 0.0))
			{
				Wrong.Add(FString::Printf(TEXT("%s at Y %.1f, its car's %s"), *Wheel.Bone.ToString(), Wheel.Center.Y, Wheel.bLeft ? TEXT("left, -Y") : TEXT("right, +Y")));
			}
			for (int32 B = 0; B < Out.Wheels.Num(); ++B)
			{
				if (NameAxles[A] < NameAxles[B] && Wheel.Center.X <= Out.Wheels[B].Center.X)
				{
					Wrong.Add(FString::Printf(TEXT("%s is not ahead of %s along +X"), *Wheel.Bone.ToString(), *Out.Wheels[B].Bone.ToString()));
				}
			}
		}
		if (Wrong.Num())
		{
			Error(Codes::WrongWay, FString::Printf(TEXT("its front is along +X and its left along -Y: %s"), *Joined(Wrong)));
		}
		if (!bMade)
		{
			return false;
		}

		// The body: below its windows' foot, from its wheels' middles up, and above it.
		const double AxleZ = Out.AxleHeight();
		Out.BodyBone = BoneAt[Body];
		double GlassFoot = TNumericLimits<double>::Max();
		for (const FVertex& Vertex : Vertices)
		{
			if (Vertex.Bone == Body && Vertex.Slot == TEXT("Glass"))
			{
				GlassFoot = FMath::Min(GlassFoot, static_cast<double>(Vertex.Position.Z));
			}
		}
		FBox Lower(ForceInit);
		FBox Upper(ForceInit);
		const bool bGlass = GlassFoot > AxleZ && GlassFoot < TNumericLimits<double>::Max();
		// What stands at the foot itself, within half a centimetre -- the shell's top where the glass stands on it -- is below.
		constexpr double AtFoot = 0.5;
		for (const FVertex& Vertex : Vertices)
		{
			if (Vertex.Bone != Body)
			{
				continue;
			}
			const FVector At(Vertex.Position);
			if (!bGlass || At.Z <= GlassFoot + AtFoot)
			{
				Lower += At;
			}
			else
			{
				Upper += At;
			}
		}
		if (Lower.IsValid)
		{
			Lower.Min.Z = FMath::Max(Lower.Min.Z, AxleZ);
			Lower.Max.Z = bGlass ? GlassFoot : Lower.Max.Z;
			if (Lower.Max.Z > Lower.Min.Z)
			{
				Out.Body.Add(Lower);
			}
		}
		if (Upper.IsValid)
		{
			Upper.Min.Z = GlassFoot;
			Out.Body.Add(Upper);
		}

		// The parts, each a box over its vertices -- its own shells, a door's handle and mirror with it, a bumper's plate -- at its
		// hinge, sharing no place with the body.
		TMap<FVector3f, int32> FirstAt;
		TArray<FString> Touching;
		for (int32 Index = 0; Index < Vertices.Num(); ++Index)
		{
			const FVertex& Vertex = Vertices[Index];
			if (const int32* First = FirstAt.Find(Vertex.Position))
			{
				const int32 Other = Vertices[*First].Bone;
				if (Other != Vertex.Bone && (Other == Body || Vertex.Bone == Body) && (IsPart(Bones.GetBoneName(Other)) || IsPart(Bones.GetBoneName(Vertex.Bone))))
				{
					Touching.AddUnique(Bones.GetBoneName(Other == Body ? Vertex.Bone : Other).ToString());
				}
			}
			else
			{
				FirstAt.Add(Vertex.Position, Index);
			}
		}
		for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
		{
			if (!IsPart(Bones.GetBoneName(Bone)))
			{
				continue;
			}
			FPart Part;
			Part.Bone = Bones.GetBoneName(Bone);
			Part.Hinge = BoneAt[Bone];
			for (const FVertex& Vertex : Vertices)
			{
				if (Vertex.Bone == Bone)
				{
					Part.Box += FVector(Vertex.Position);
				}
			}
			if (Part.Box.IsValid)
			{
				Out.Parts.Add(Part);
			}
		}
		if (Touching.Num())
		{
			Warn(Codes::PartTouchesBody, FString::Printf(TEXT("a part comes off whole, sharing no place with the body: %s share places with it"), *Joined(Touching)));
		}

		// Its slots by the standard's names, its lamps in their bands.
		TArray<FString> Slots;
		for (const FSkeletalMaterial& Material : Materials)
		{
			if (!StandardSlots().Contains(Material.MaterialSlotName))
			{
				Slots.Add(Material.MaterialSlotName.ToString());
			}
		}
		if (Slots.Num())
		{
			Warn(Codes::UnknownSlot, FString::Printf(TEXT("slots the standard does not name, drawn as they are: %s"), *Joined(Slots)));
		}
		TMap<FColor, int32> OffBand;
		for (const FVertex& Vertex : Vertices)
		{
			if (Vertex.Slot != TEXT("Lamps"))
			{
				continue;
			}
			const int32 Middle = 16 + 32 * DreamCity::Traffic::LampBandOf(Vertex.Colour.R);
			if (FMath::Abs(Vertex.Colour.R - Middle) > 2 || Vertex.Colour.G != 0 || Vertex.Colour.B != 0)
			{
				++OffBand.FindOrAdd(Vertex.Colour);
			}
		}
		if (OffBand.Num())
		{
			TArray<FString> Colours;
			for (const TPair<FColor, int32>& Each : OffBand)
			{
				Colours.Add(FString::Printf(TEXT("(%d, %d, %d) %d times"), Each.Key.R, Each.Key.G, Each.Key.B, Each.Value));
			}
			Warn(Codes::LampOffBand, FString::Printf(TEXT("a lamp's red is the middle of its band, its green and blue 0: %s"), *Joined(Colours)));
		}

		// On the ground, its origin between its axles; of a road vehicle's size.
		double Lowest = TNumericLimits<double>::Max();
		for (const FVertex& Vertex : Vertices)
		{
			for (const FWheel& Wheel : Out.Wheels)
			{
				Lowest = Vertex.Bone == Bones.FindBoneIndex(Wheel.Bone) ? FMath::Min(Lowest, static_cast<double>(Vertex.Position.Z)) : Lowest;
			}
		}
		CheckStanding(Out, Lowest, Diagnostics, &Mesh);
		CheckSize(Out, Class, Diagnostics, &Mesh);
		return true;
	}

	USkeletalMesh* Import(const FString& Fbx, const FString& Folder, TArray<UObject*>& Imported, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		using namespace DreamCityVehicleImportPrivate;
		if (!FPaths::FileExists(Fbx))
		{
			AddDiagnostic(Diagnostics, Codes::NoMesh, EDreamCityDiagnosticSeverity::Error, FString::Printf(TEXT("there is no file %s"), *Fbx), nullptr);
			return nullptr;
		}
		const TStrongObjectPtr<UAssetImportTask> Task(NewObject<UAssetImportTask>());
		Task->Filename = Fbx;
		Task->DestinationPath = Folder;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		Task->bAsync = false;
		TArray<UObject*> Rooted;
		Task->Options = ImportOptions(Fbx, *Task.Get(), Rooted);
		FAssetToolsModule::GetModule().Get().ImportAssetTasks({ Task.Get() });
		for (UObject* Pipeline : Rooted)
		{
			Pipeline->RemoveFromRoot();
		}
		USkeletalMesh* Mesh = nullptr;
		int32 Meshes = 0;
		for (UObject* Object : Task->GetObjects())
		{
			Imported.Add(Object);
			if (USkeletalMesh* Each = Cast<USkeletalMesh>(Object))
			{
				Mesh = Each;
				++Meshes;
			}
		}
		if (Meshes != 1)
		{
			AddDiagnostic(Diagnostics, Codes::NoMesh, EDreamCityDiagnosticSeverity::Error, FString::Printf(TEXT("%s came in as %d skeletal meshes, where a vehicle is one"), *Fbx, Meshes), nullptr);
			return nullptr;
		}
		return Mesh;
	}

	bool Save(const TArray<UObject*>& Assets)
	{
		bool bSaved = true;
		TSet<UPackage*> Done;
		for (UObject* Asset : Assets)
		{
			UPackage* Package = Asset ? Asset->GetPackage() : nullptr;
			if (!Package || Done.Contains(Package))
			{
				continue;
			}
			Done.Add(Package);
			const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			Args.Error = GError;
			if (!UPackage::SavePackage(Package, Asset, *Filename, Args))
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s did not save"), *Filename);
				bSaved = false;
			}
		}
		return bSaved;
	}

	UMaterialInstanceConstant* MakePaint(USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FString>& Lines, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		using namespace DreamCityVehicleImportPrivate;
		namespace Traffic = DreamCity::Traffic;
		UMaterial* Master = MasterAt(Traffic::VehiclePaintMasterPath);
		FSkeletalMaterial* Slot = SlotNamed(Mesh, TEXT("Paint"));
		if (!Master || !Slot)
		{
			return nullptr;
		}
		FLinearColor Colour;
		const UMaterialInterface* From = nullptr;
		const bool bOwn = OwnColour(Mesh, *Slot, *Master, Colour, From);
		UMaterialInstanceConstant* Paint = InstanceBeside(Mesh, TEXT("MI_Veh_") + Shape.Name + TEXT("_Paint"), *Master);
		FString Said = FString::Printf(TEXT("Paint slot: given %s"), *Paint->GetName());
		if (bOwn)
		{
			Paint->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Traffic::BodyColourName), Colour);
			Said += FString::Printf(TEXT(", its own colour (%.3f, %.3f, %.3f) from %s"), Colour.R, Colour.G, Colour.B, *From->GetName());
		}
		else
		{
			Said += TEXT(", the master's grey");
			AddDiagnostic(Diagnostics, Codes::NoOwnColour, EDreamCityDiagnosticSeverity::Warning, From
				? FString::Printf(TEXT("its Paint slot's own material %s has no DiffuseColor or BaseColor to read its colour from: it is drawn in the master's grey"), *From->GetName())
				: FString(TEXT("there is no material of its own for its Paint slot, on the slot or named Paint beside it, to read its colour from: it is drawn in the master's grey")), &Mesh);
		}
		// Set on or off each time, as the tool is told, not left to the instance's clearing.
		Paint->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(Traffic::LiveryName), Options.LiveryTexture != nullptr);
		if (Options.LiveryTexture)
		{
			Paint->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(Traffic::LiveryTextureName), Options.LiveryTexture);
			Said += FString::Printf(TEXT(", its livery %s"), *Options.LiveryTexture->GetName());
		}
		Paint->PostEditChange();
		Paint->MarkPackageDirty();
		Lines.Add(Said);
		Give(Mesh, *Slot, Paint);
		return Paint;
	}

	UMaterialInstanceConstant* MakeLamps(USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FString>& Lines)
	{
		using namespace DreamCityVehicleImportPrivate;
		namespace Traffic = DreamCity::Traffic;
		UMaterial* Master = MasterAt(Traffic::VehicleLampsMasterPath);
		FSkeletalMaterial* Slot = SlotNamed(Mesh, TEXT("Lamps"));
		if (!Master || !Slot)
		{
			return nullptr;
		}
		UMaterialInstanceConstant* Lamps = InstanceBeside(Mesh, TEXT("MI_Veh_") + Shape.Name + TEXT("_Lamps"), *Master);
		Lamps->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Traffic::ExtraColourName), Options.ExtraColour);
		Lamps->PostEditChange();
		Lamps->MarkPackageDirty();
		const FColor Said = Options.ExtraColour.ToFColorSRGB();
		Lines.Add(FString::Printf(TEXT("Lamps slot: given %s, its extra lamps (%d, %d, %d)"), *Lamps->GetName(), Said.R, Said.G, Said.B));
		Give(Mesh, *Slot, Lamps);
		return Lamps;
	}

	bool ColourOf(const FString& Text, FLinearColor& Out)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","), false);
		if (Parts.Num() != 3)
		{
			return false;
		}
		uint8 Bytes[3];
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FString Part = Parts[Index].TrimStartAndEnd();
			bool bDigits = !Part.IsEmpty() && Part.Len() <= 3;
			for (const TCHAR Char : Part)
			{
				bDigits &= FChar::IsDigit(Char);
			}
			const int32 Value = bDigits ? FCString::Atoi(*Part) : 256;
			if (Value > 255)
			{
				return false;
			}
			Bytes[Index] = static_cast<uint8>(Value);
		}
		Out = FLinearColor::FromSRGBColor(FColor(Bytes[0], Bytes[1], Bytes[2]));
		return true;
	}

	FString KindOf(UStaticMesh* Far, UClass* Actor, const EDreamCityVehicleRole Role, const bool bLivery)
	{
		FDreamCityVehicleType Kind;
		Kind.Mesh = Far;
		Kind.Actor = Actor;
		Kind.Role = Role;
		Kind.Paint = bLivery ? EDreamCityVehiclePaintRule::Livery : EDreamCityVehiclePaintRule::Auto;
		const FDreamCityVehicleType Defaults;
		FString Text;
		FDreamCityVehicleType::StaticStruct()->ExportText(Text, &Kind, &Defaults, nullptr, PPF_None, nullptr);
		return Text;
	}

	bool Make(USkeletalMesh& Mesh, const FOptions& Options, FMade& Out, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		using namespace DreamCityVehicleImportPrivate;
		Out = FMade();
		FShape Shape;
		if (!Read(Mesh, Shape, Diagnostics, Options.Class))
		{
			return false;
		}
		const FKindOfSize Kind = KindOfSize(Shape, Options);
		const float Mass = Kind.Mass;
		const EDreamCityVehicleRole Role = Kind.Role;
		const FVector Size = Shape.Bounds.GetSize();
		Out.Lines.Add(FString::Printf(TEXT("%s: %.0f long, %.0f wide and %.0f high -- %s; %d triangles, %d of them its lamps'"), *Mesh.GetName(), Size.X, Size.Y, Size.Z,
			*Kind.Size, Shape.Triangles, Shape.LampTriangles));
		FString Axles;
		for (int32 Axle = 0; Axle < Shape.Axles.Num(); ++Axle)
		{
			for (const FWheel& Wheel : Shape.Wheels)
			{
				if (Wheel.Axle == Axle && Wheel.bLeft)
				{
					Axles += FString::Printf(TEXT("%s axle %d at X %.1f, its wheels %.1f in radius and %.1f wide"), Axle ? TEXT(";") : TEXT(""), Axle, Shape.Axles[Axle], Wheel.Radius, Wheel.Width);
					break;
				}
			}
		}
		Out.Lines.Add(FString::Printf(TEXT("%s; between its axles %.1f"), *Axles, Shape.WheelBase()));
		Out.Lines.Add(FString::Printf(TEXT("%.0f kg%s, %s wheels driven"), Mass, *Kind.MassOf,
			Options.Drive == EDrive::Front ? TEXT("its front") : Options.Drive == EDrive::Rear ? TEXT("its rear") : TEXT("all its")));
		TArray<FString> Parts;
		for (const FPart& Part : Shape.Parts)
		{
			Parts.Add(Part.Bone.ToString());
		}
		Out.Lines.Add(FString::Printf(TEXT("its body %d boxes; its parts that come loose: %s"), Shape.Body.Num(), Parts.Num() ? *FString::Join(Parts, TEXT(", ")) : TEXT("none")));
		Out.Paint = MakePaint(Mesh, Shape, Options, Out.Lines, Diagnostics);
		Out.Lamps = MakeLamps(Mesh, Shape, Options, Out.Lines);
		Glass(Mesh, Out.Lines);

		Out.Physics = MakePhysics(Mesh, Shape, Mass);
		Out.Wheels = MakeWheels(Mesh, Shape, Options.Drive, Mass);
		Out.Vehicle = MakeVehicle(Mesh, Shape, *Out.Physics, Out.Wheels, Mass, Options.Drive);
		Out.Far = MakeFar(Mesh, Shape, Options, Diagnostics);
		for (const FStaticMaterial& Slot : Out.Far ? Out.Far->GetStaticMaterials() : TArray<FStaticMaterial>())
		{
			if (Slot.MaterialSlotName == TEXT("Glass") && Slot.MaterialInterface)
			{
				Out.Lines.Add(FString::Printf(TEXT("Glass slot far off: given %s"), *Slot.MaterialInterface->GetName()));
			}
		}
		Out.Kind = KindOf(Out.Far, Out.Vehicle ? Out.Vehicle->GeneratedClass.Get() : nullptr, Role, Options.bLivery);
		Out.Assets.Add(&Mesh);
		Out.Assets.Add(Out.Paint);
		Out.Assets.Add(Out.Lamps);
		Out.Assets.Add(Out.Physics);
		for (UBlueprint* Wheel : Out.Wheels)
		{
			Out.Assets.Add(Wheel);
		}
		Out.Assets.Add(Out.Vehicle);
		Out.Assets.Add(Out.Far);
		Out.Assets.Remove(nullptr);
		for (const UObject* Asset : Out.Assets)
		{
			Out.Lines.Add(FString::Printf(TEXT("%s %s"), Asset == &Mesh ? TEXT("given its physics asset:") : TEXT("made"), *Asset->GetPathName()));
		}
		Out.Lines.Add(FString::Printf(TEXT("its kind, for a traffic's Vehicles: %s"), *Out.Kind));
		return Out.Physics && Out.Vehicle && Out.Far && Out.Wheels.Num() == Shape.Axles.Num();
	}
}
