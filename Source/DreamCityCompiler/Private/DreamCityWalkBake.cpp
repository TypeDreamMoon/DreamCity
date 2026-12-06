// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWalkBake.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "BonePose.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MeshDescription.h"
#include "Misc/MemStack.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"

namespace DreamCityWalkBakePrivate
{
	/** The widest a baked walk's texture is, vertices a row. */
	constexpr int32 MaxWidth = 2048;

	/** The tallest it may be, rows. */
	constexpr int32 MaxHeight = 16384;

	/** A vertex of the body's model, and the bones its section's influences are numbered among. */
	struct FBodyVertex
	{
		const FSoftSkinVertex* Vertex = nullptr;
		const TArray<FBoneIndexType>* BoneMap = nullptr;
	};

	/** Where a vertex is with its bones as RefToLocal has them. */
	FVector3f Skin(const FBodyVertex& Each, TConstArrayView<FMatrix44f> RefToLocal)
	{
		const FSoftSkinVertex& Vertex = *Each.Vertex;
		FVector3f Sum = FVector3f::ZeroVector;
		float Total = 0.0f;
		for (int32 Influence = 0; Influence < MAX_TOTAL_INFLUENCES; ++Influence)
		{
			const float Weight = Vertex.InfluenceWeights[Influence];
			if (Weight <= 0.0f || !Each.BoneMap->IsValidIndex(Vertex.InfluenceBones[Influence]))
			{
				continue;
			}
			const int32 Bone = (*Each.BoneMap)[Vertex.InfluenceBones[Influence]];
			if (!RefToLocal.IsValidIndex(Bone))
			{
				continue;
			}
			Sum += RefToLocal[Bone].TransformPosition(Vertex.Position) * Weight;
			Total += Weight;
		}
		return Total > 0.0f ? Sum / Total : Vertex.Position;
	}

	/** The package for an asset named Name under Path, to be written from scratch; the transient package without a path. */
	UObject* OuterFor(const FString& Path, const FString& Name)
	{
		if (Path.IsEmpty())
		{
			return GetTransientPackage();
		}
		const FString Long = Path / Name;
		UPackage* Package = CreatePackage(*Long);
		if (UObject* Old = StaticFindObjectFast(UObject::StaticClass(), Package, FName(Name)))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		Package->MarkAsFullyLoaded();
		return Package;
	}

	EObjectFlags FlagsFor(const FString& Path)
	{
		return Path.IsEmpty() ? RF_Transient : RF_Public | RF_Standalone;
	}
}

bool DreamCity::Crowd::BakeWalk(USkeletalMesh& Body, UAnimSequence& Walk, UAnimSequence* Idle, const FDreamCityWalkBakeSettings& Settings,
	const FString& PackagePath, const FString& Name, FDreamCityBakedWalk& Out, FString& OutError)
{
	using namespace DreamCityWalkBakePrivate;
	Out = FDreamCityBakedWalk();
#if WITH_EDITOR
	const FSkeletalMeshModel* Model = Body.GetImportedModel();
	if (!Model || Model->LODModels.IsEmpty())
	{
		OutError = FString::Printf(TEXT("%s has no model to bake"), *Body.GetName());
		return false;
	}
	const USkeleton* Skeleton = Body.GetSkeleton();
	TArray<const UAnimSequence*> Animations = { &Walk, Idle };
	Animations.Append(Settings.Poses);
	for (const UAnimSequence* Anim : Animations)
	{
		if (Anim && (!Skeleton || !Skeleton->IsCompatibleForEditor(Anim->GetSkeleton())))
		{
			OutError = FString::Printf(TEXT("%s is not of %s's skeleton"), *Anim->GetName(), *Body.GetName());
			return false;
		}
	}
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, WalkMasterPath);
	if (!Master)
	{
		OutError = FString::Printf(TEXT("the walk master %s is not there"), WalkMasterPath);
		return false;
	}

	// The vertices of the level of detail baked, section after section as its index buffer numbers them.
	const int32 Lod = Settings.LOD == INDEX_NONE ? Model->LODModels.Num() - 1 : FMath::Clamp(Settings.LOD, 0, Model->LODModels.Num() - 1);
	const FSkeletalMeshLODModel& LodModel = Model->LODModels[Lod];
	TArray<FBodyVertex> Vertices;
	for (const FSkelMeshSection& Section : LodModel.Sections)
	{
		Vertices.SetNum(FMath::Max(Vertices.Num(), int32(Section.BaseVertexIndex) + Section.SoftVertices.Num()));
		for (int32 Index = 0; Index < Section.SoftVertices.Num(); ++Index)
		{
			Vertices[Section.BaseVertexIndex + Index] = { &Section.SoftVertices[Index], &Section.BoneMap };
		}
	}
	if (Vertices.IsEmpty() || Vertices.ContainsByPredicate([](const FBodyVertex& Each) { return !Each.Vertex; }))
	{
		OutError = FString::Printf(TEXT("%s's level of detail %d has no vertices to bake"), *Body.GetName(), Lod);
		return false;
	}
	const int32 Frames = FMath::Clamp(Settings.Frames, 2, 256);
	const int32 Width = FMath::Min(Vertices.Num(), MaxWidth);
	const int32 Rows = FMath::DivideAndRoundUp(Vertices.Num(), Width);
	// The poses, as far as the last given.
	int32 Poses = 0;
	for (int32 Index = 0; Index < Settings.Poses.Num(); ++Index)
	{
		Poses = Settings.Poses[Index] ? Index + 1 : Poses;
	}
	const int32 RunFrames = Settings.Run ? FMath::Clamp(Settings.RunFrames, 2, 256) : 0;
	const int32 Height = Rows * (Frames + 1 + Poses + RunFrames);
	if (Height > MaxHeight)
	{
		OutError = FString::Printf(TEXT("%s's level of detail %d has too many vertices for %d frames and %d poses: %d"), *Body.GetName(), Lod, Frames, Poses, Vertices.Num());
		return false;
	}

	// Each bone's way from where it was made to where an animation has it at a time, its root held where it stands.
	const int32 NumBones = Body.GetRefSkeleton().GetNum();
	TArray<FBoneIndexType> Required;
	for (int32 Bone = 0; Bone < NumBones; ++Bone)
	{
		Required.Add(FBoneIndexType(Bone));
	}
	FBoneContainer Bones;
	Bones.InitializeTo(Required, UE::Anim::FCurveFilterSettings(), Body);
	const TArray<FMatrix44f>& RefBasesInv = Body.GetRefBasesInvMatrix();
	const FVector RootMade = Body.GetRefSkeleton().GetRefBonePose().IsValidIndex(0) ? Body.GetRefSkeleton().GetRefBonePose()[0].GetTranslation() : FVector::ZeroVector;
	const auto RootAt = [&Bones](const UAnimSequence& Anim, const double Time)
	{
		// Poses are made on the stack of memory marked here, and let go of with it.
		FMemMark Mark(FMemStack::Get());
		FCompactPose Pose;
		Pose.SetBoneContainer(&Bones);
		FBlendedCurve Curve;
		Curve.InitFrom(Bones);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData PoseData(Pose, Curve, Attributes);
		Anim.GetAnimationPose(PoseData, FAnimExtractContext(Time, /*bExtractRootMotion*/ false));
		return Pose[FCompactPoseBoneIndex(0)].GetTranslation();
	};
	const auto PoseAt = [&](const UAnimSequence& Anim, const double Time, TArray<FMatrix44f>& OutRefToLocal)
	{
		FMemMark Mark(FMemStack::Get());
		FCompactPose Pose;
		Pose.SetBoneContainer(&Bones);
		FBlendedCurve Curve;
		Curve.InitFrom(Bones);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData PoseData(Pose, Curve, Attributes);
		Anim.GetAnimationPose(PoseData, FAnimExtractContext(Time, /*bExtractRootMotion*/ false));
		// The root where it was made, across the ground: walking in place, however the animation moves it on.
		FTransform& Root = Pose[FCompactPoseBoneIndex(0)];
		Root.SetTranslation(FVector(RootMade.X, RootMade.Y, Root.GetTranslation().Z));
		FCSPose<FCompactPose> Component;
		Component.InitPose(Pose);
		OutRefToLocal.Init(FMatrix44f::Identity, NumBones);
		for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
		{
			const int32 Bone = Bones.MakeMeshPoseIndex(Index).GetInt();
			if (RefBasesInv.IsValidIndex(Bone))
			{
				OutRefToLocal[Bone] = RefBasesInv[Bone] * FMatrix44f(Component.GetComponentSpaceTransform(Index).ToMatrixWithScale());
			}
		}
	};

	// The stride: how far the walk's root moves on over it, where it does; else its length at its speed.
	const double Length = Walk.GetPlayLength();
	const FVector Moved = RootAt(Walk, Length) - RootAt(Walk, 0.0);
	const double Stride = Moved.Size2D() > 10.0 ? Moved.Size2D() : FMath::Max(Settings.Speed, 1.0) * Length;
	// Running's, the same way.
	const double RunLength = Settings.Run ? Settings.Run->GetPlayLength() : 0.0;
	const FVector RunMoved = Settings.Run ? RootAt(*Settings.Run, RunLength) - RootAt(*Settings.Run, 0.0) : FVector::ZeroVector;
	const double RunStride = !Settings.Run ? 0.0 : RunMoved.Size2D() > 10.0 ? RunMoved.Size2D() : FMath::Max(Settings.RunSpeed, 1.0) * RunLength;

	// Each vertex's offset at each frame of the cycle, then standing: turned to face +X with the body.
	const FQuat4f Turn(FRotator3f(0.0f, float(Settings.Facing), 0.0f).Quaternion());
	TArray<FFloat16Color> Texels;
	Texels.SetNumZeroed(Width * Height);
	TArray<FMatrix44f> RefToLocal;
	float Farthest = 0.0f;
	for (int32 Frame = 0; Frame <= Frames + Poses + RunFrames; ++Frame)
	{
		const UAnimSequence* Pose = Frame > Frames && Frame <= Frames + Poses ? Settings.Poses[Frame - Frames - 1] : nullptr;
		if (Frame < Frames)
		{
			PoseAt(Walk, Length * Frame / Frames, RefToLocal);
		}
		else if (Frame > Frames + Poses)
		{
			// Running, its cycle.
			PoseAt(*Settings.Run, RunLength * (Frame - Frames - Poses - 1) / RunFrames, RefToLocal);
		}
		else if (Pose)
		{
			// At a point: the first frame of its animation, its root at the point's reference.
			PoseAt(*Pose, 0.0, RefToLocal);
		}
		else
		{
			PoseAt(Idle ? *Idle : Walk, 0.0, RefToLocal);
		}
		for (int32 Index = 0; Index < Vertices.Num(); ++Index)
		{
			const FVector3f Offset = Turn.RotateVector(Skin(Vertices[Index], RefToLocal) - Vertices[Index].Vertex->Position);
			Farthest = FMath::Max(Farthest, Offset.Size());
			const int32 Texel = (Frame * Rows + Index / Width) * Width + Index % Width;
			Texels[Texel] = FFloat16Color(FLinearColor(Offset.X, Offset.Y, Offset.Z, 1.0f));
		}
	}

	// The texture: exact values, read texel by texel.
	UTexture2D* Offsets = NewObject<UTexture2D>(OuterFor(PackagePath, TEXT("T_") + Name), FName(TEXT("T_") + Name), FlagsFor(PackagePath));
	Offsets->Source.Init(Width, Height, 1, 1, TSF_RGBA16F, reinterpret_cast<const uint8*>(Texels.GetData()));
	Offsets->CompressionSettings = TC_HDR;
	Offsets->SRGB = false;
	Offsets->Filter = TF_Nearest;
	Offsets->MipGenSettings = TMGS_NoMipmaps;
	Offsets->LODGroup = TEXTUREGROUP_16BitData;
	Offsets->NeverStream = true;
	Offsets->AddressX = TA_Clamp;
	Offsets->AddressY = TA_Clamp;
	Offsets->PostEditChange();

	// The instance of the master that reads it.
	UMaterialInstanceConstant* Material = NewObject<UMaterialInstanceConstant>(OuterFor(PackagePath, TEXT("MI_") + Name), FName(TEXT("MI_") + Name), FlagsFor(PackagePath));
	Material->SetParentEditorOnly(Master);
	Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Offsets), Offsets);
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Width), float(Width));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Height), float(Height));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Rows), float(Rows));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Frames), float(Frames));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Stride), float(Stride));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Poses), float(Poses));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::RunFrames), float(RunFrames));
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::RunStride), float(FMath::Max(RunStride, 1.0)));
	Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(WalkParameters::Colour), Settings.Colour);
	Material->PostEditChange();

	// The mesh: the body as it was made, turned, one vertex for each of the model's, numbered in its second coordinates.
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
	UVs.SetNumChannels(2);
	Attributes.GetPolygonGroupMaterialSlotNames()[Description.CreatePolygonGroup()] = TEXT("Walk");
	Description.ReserveNewVertices(Vertices.Num());
	Description.ReserveNewVertexInstances(Vertices.Num());
	for (int32 Index = 0; Index < Vertices.Num(); ++Index)
	{
		const FSoftSkinVertex& Vertex = *Vertices[Index].Vertex;
		const FVertexID Point = Description.CreateVertex();
		Positions[Point] = Turn.RotateVector(Vertex.Position);
		const FVertexInstanceID Instance = Description.CreateVertexInstance(Point);
		Normals[Instance] = Turn.RotateVector(FVector3f(Vertex.TangentZ));
		Tangents[Instance] = Turn.RotateVector(Vertex.TangentX);
		Signs[Instance] = FMatrix44f(Vertex.TangentX, Vertex.TangentY, FVector3f(Vertex.TangentZ), FVector3f::ZeroVector).Determinant() < 0.0f ? -1.0f : 1.0f;
		UVs.Set(Instance, 0, Vertex.UVs[0]);
		UVs.Set(Instance, 1, FVector2f(float(Index), 0.0f));
	}
	const FPolygonGroupID Group(0);
	for (const FSkelMeshSection& Section : LodModel.Sections)
	{
		if (Section.bDisabled)
		{
			continue;
		}
		for (uint32 Triangle = 0; Triangle < Section.NumTriangles; ++Triangle)
		{
			const uint32 First = Section.BaseIndex + Triangle * 3;
			if (First + 2 >= uint32(LodModel.IndexBuffer.Num()))
			{
				break;
			}
			const FVertexInstanceID Corners[3] = { FVertexInstanceID(int32(LodModel.IndexBuffer[First])), FVertexInstanceID(int32(LodModel.IndexBuffer[First + 1])),
				FVertexInstanceID(int32(LodModel.IndexBuffer[First + 2])) };
			if (Corners[0] != Corners[1] && Corners[1] != Corners[2] && Corners[0] != Corners[2])
			{
				Description.CreateTriangle(Group, Corners);
			}
		}
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(OuterFor(PackagePath, TEXT("SM_") + Name), FName(TEXT("SM_") + Name), FlagsFor(PackagePath));
	Mesh->SetNumSourceModels(1);
	FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
	Build.bRecomputeNormals = false;
	Build.bRecomputeTangents = false;
	Build.bGenerateLightmapUVs = false;
	Build.bRemoveDegenerates = false;
	Build.bUseFullPrecisionUVs = true;
	TArray<FStaticMaterial> Slots;
	Slots.Emplace(Material, TEXT("Walk"), TEXT("Walk"));
	Slots[0].UVChannelData = FMeshUVChannelInfo(1.0f);
	Mesh->SetStaticMaterials(Slots);
	Mesh->CreateMeshDescription(0, MoveTemp(Description));
	UStaticMesh::FCommitMeshDescriptionParams Commit;
	Commit.bMarkPackageDirty = false;
	Commit.bUseHashAsGuid = true;
	Mesh->CommitMeshDescription(0, Commit);
	// Moved as it walks beyond where it stands as made: never culled for it.
	Mesh->SetPositiveBoundsExtension(FVector(Farthest));
	Mesh->SetNegativeBoundsExtension(FVector(Farthest));
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = false;
	Mesh->SetNaniteSettings(Nanite);
	Mesh->PostEditChange();

	Out.Mesh = Mesh;
	Out.Offsets = Offsets;
	Out.Material = Material;
	Out.Vertices = Vertices.Num();
	Out.Width = Width;
	Out.Rows = Rows;
	Out.Frames = Frames;
	Out.Poses = Poses;
	Out.Stride = Stride;
	Out.RunFrames = RunFrames;
	Out.RunStride = RunStride;
	return true;
#else
	OutError = TEXT("walks are baked in the editor");
	return false;
#endif
}

FVector3f DreamCity::Crowd::WalkOffset(const FDreamCityBakedWalk& Walk, const int32 Vertex, const int32 Frame)
{
#if WITH_EDITOR
	if (!Walk.Offsets || Walk.Width <= 0 || Vertex < 0 || Vertex >= Walk.Vertices || Frame < 0 || Frame > Walk.Frames + Walk.Poses + Walk.RunFrames)
	{
		return FVector3f::ZeroVector;
	}
	FTextureSource& Source = Walk.Offsets->Source;
	const int32 Texel = (Frame * Walk.Rows + Vertex / Walk.Width) * Walk.Width + Vertex % Walk.Width;
	const FFloat16Color* Data = reinterpret_cast<const FFloat16Color*>(Source.LockMipReadOnly(0));
	const FVector3f Offset = Data ? FVector3f(Data[Texel].R.GetFloat(), Data[Texel].G.GetFloat(), Data[Texel].B.GetFloat()) : FVector3f::ZeroVector;
	Source.UnlockMip(0);
	return Offset;
#else
	return FVector3f::ZeroVector;
#endif
}
