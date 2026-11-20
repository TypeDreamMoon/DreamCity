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
#include "Materials/Material.h"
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

	/** The traffic's masters on a vehicle's Paint and Lamps slots, unless a slot has one of them, or an instance of it, already. */
	void Masters(USkeletalMesh& Mesh, TArray<FString>& Lines)
	{
		const TPair<FName, const TCHAR*> Slots[] = { { TEXT("Paint"), DreamCity::Traffic::VehiclePaintMasterPath }, { TEXT("Lamps"), DreamCity::Traffic::VehicleLampsMasterPath } };
		bool bChanged = false;
		for (const TPair<FName, const TCHAR*>& Slot : Slots)
		{
			UMaterial* Master = LoadObject<UMaterial>(nullptr, *(FString(Slot.Value) + TEXT(".") + FPackageName::GetShortName(Slot.Value)));
			for (FSkeletalMaterial& Material : Mesh.GetMaterials())
			{
				if (Material.MaterialSlotName != Slot.Key || !Master)
				{
					continue;
				}
				if (Material.MaterialInterface && Material.MaterialInterface->GetBaseMaterial() == Master)
				{
					Lines.Add(FString::Printf(TEXT("%s slot: %s, of the traffic's master already"), *Slot.Key.ToString(), *Material.MaterialInterface->GetName()));
					continue;
				}
				Lines.Add(FString::Printf(TEXT("%s slot: given %s"), *Slot.Key.ToString(), *Master->GetName()));
				Material.MaterialInterface = Master;
				bChanged = true;
			}
		}
		if (bChanged)
		{
			Mesh.PostEditChange();
			Mesh.MarkPackageDirty();
		}
	}
}

namespace DreamCity::Vehicles
{
	using namespace DreamCityVehicleImportPrivate;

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

	bool Read(const USkeletalMesh& Mesh, FShape& Out, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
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

		// On the ground, its origin between its axles; of a car's or a bus's size.
		double Lowest = TNumericLimits<double>::Max();
		for (const FVertex& Vertex : Vertices)
		{
			for (const FWheel& Wheel : Out.Wheels)
			{
				Lowest = Vertex.Bone == Bones.FindBoneIndex(Wheel.Bone) ? FMath::Min(Lowest, static_cast<double>(Vertex.Position.Z)) : Lowest;
			}
		}
		double Track = 0.0;
		for (const FWheel& Wheel : Out.Wheels)
		{
			Track += Wheel.Center.Y / Out.Wheels.Num();
		}
		const double Middle = (Out.Axles[0] + Out.Axles.Last()) * 0.5;
		if (FMath::Abs(Lowest) > 1.0 || FMath::Abs(Middle) > 2.0 || FMath::Abs(Track) > 2.0)
		{
			Warn(Codes::OffGround, FString::Printf(TEXT("its wheels stand at Z = 0, its origin between its axles and its wheels: lowest at %.1f, axles' middle at X %.1f, wheels' at Y %.1f"),
				Lowest, Middle, Track));
		}
		const FVector Size = Out.Bounds.GetSize();
		const bool bBus = Out.IsBusSized();
		if (bBus ? (Size.X < 1050.0 || Size.X > 1200.0) : (Size.X < 450.0 || Size.X > 490.0 || Size.Y < 175.0 || Size.Y > 185.0))
		{
			Warn(Codes::OddSize, FString::Printf(TEXT("%.0f long and %.0f wide, where a %s is %s"), Size.X, Size.Y, bBus ? TEXT("bus") : TEXT("car"),
				bBus ? TEXT("1050 to 1200 long") : TEXT("450 to 490 long and 175 to 185 wide")));
		}
		return true;
	}

	USkeletalMesh* Import(const FString& Fbx, const FString& Folder, TArray<UObject*>& Imported, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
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

	FString KindOf(UStaticMesh* Far, UClass* Actor, const EDreamCityVehicleRole Role)
	{
		FDreamCityVehicleType Kind;
		Kind.Mesh = Far;
		Kind.Actor = Actor;
		Kind.Role = Role;
		const FDreamCityVehicleType Defaults;
		FString Text;
		FDreamCityVehicleType::StaticStruct()->ExportText(Text, &Kind, &Defaults, nullptr, PPF_None, nullptr);
		return Text;
	}

	bool Make(USkeletalMesh& Mesh, const FOptions& Options, FMade& Out, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		Out = FMade();
		FShape Shape;
		if (!Read(Mesh, Shape, Diagnostics))
		{
			return false;
		}
		const bool bBus = Shape.IsBusSized();
		const float Mass = Options.Mass > 0.0f ? Options.Mass : (bBus ? 12000.0f : 1500.0f);
		const EDreamCityVehicleRole Role = Options.Role.Get(bBus ? EDreamCityVehicleRole::Bus : EDreamCityVehicleRole::Car);
		const FVector Size = Shape.Bounds.GetSize();
		Out.Lines.Add(FString::Printf(TEXT("%s: %.0f long, %.0f wide and %.0f high -- %s; %d triangles, %d of them its lamps'"), *Mesh.GetName(), Size.X, Size.Y, Size.Z,
			bBus ? TEXT("longer than 9 m, a bus's size") : TEXT("a car's size"), Shape.Triangles, Shape.LampTriangles));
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
		Out.Lines.Add(FString::Printf(TEXT("%.0f kg%s, %s wheels driven"), Mass, Options.Mass > 0.0f ? TEXT("") : (bBus ? TEXT(", a bus's") : TEXT(", a car's")),
			Options.Drive == EDrive::Front ? TEXT("its front") : Options.Drive == EDrive::Rear ? TEXT("its rear") : TEXT("all its")));
		TArray<FString> Parts;
		for (const FPart& Part : Shape.Parts)
		{
			Parts.Add(Part.Bone.ToString());
		}
		Out.Lines.Add(FString::Printf(TEXT("its body %d boxes; its parts that come loose: %s"), Shape.Body.Num(), Parts.Num() ? *FString::Join(Parts, TEXT(", ")) : TEXT("none")));
		Masters(Mesh, Out.Lines);

		Out.Physics = MakePhysics(Mesh, Shape, Mass);
		Out.Wheels = MakeWheels(Mesh, Shape, Options.Drive);
		Out.Vehicle = MakeVehicle(Mesh, Shape, *Out.Physics, Out.Wheels, Mass, Options.Drive);
		Out.Far = MakeFar(Mesh, Shape, Options, Diagnostics);
		Out.Kind = KindOf(Out.Far, Out.Vehicle ? Out.Vehicle->GeneratedClass.Get() : nullptr, Role);
		Out.Assets.Add(&Mesh);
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
