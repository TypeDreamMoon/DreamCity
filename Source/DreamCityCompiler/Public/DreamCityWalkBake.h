// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimSequence;
class UMaterialInstanceConstant;
class USkeletalMesh;
class UStaticMesh;
class UTexture2D;

/** How a body's walk is baked for the crowd's far-off people. */
struct FDreamCityWalkBakeSettings
{
	/** The frames the walk's cycle is baked in. */
	int32 Frames = 24;

	/** The body's level of detail baked: INDEX_NONE for its last, of the fewest vertices -- far off, people are small. */
	int32 LOD = INDEX_NONE;

	/** How fast the walk goes played at its own rate, cm/s: its stride is this times its length (a Dream City Person's
	 *  WalkAnimationSpeed). Where its root moves on of its own, how far it moves over the walk is its stride instead. */
	double Speed = 150.0;

	/** How far round the body is turned to face +X, degrees about its up: one made facing +Y, as characters mostly are, -90. */
	double Facing = -90.0;

	/** The colour it is drawn in, far off. */
	FLinearColor Colour = FLinearColor(0.32f, 0.32f, 0.35f);

	/** The ways of being someone at a point is in, a frame each after standing, as the crowd's instances number them: sitting,
	 *  leaning, lying -- each the first frame of its animation, its root at the point's reference, facing +X as the body is
	 *  turned to -- then, of a reaction (Life.md, Reactions), 4 a frame standing (running is a cycle of its own, below),
	 *  cowering and a phone up. Null for one not baked, its frame standing's; none after the last given. */
	TArray<UAnimSequence*> Poses;

	/** Running, a cycle of its own after the poses, in RunFrames frames: what someone running from a stimulus is drawn with far
	 *  off, by how far they have run. None, they walk faster. How fast it goes played at its own rate, cm/s, where its root
	 *  stays where it is. */
	UAnimSequence* Run = nullptr;
	int32 RunFrames = 16;
	double RunSpeed = 330.0;
};

/**
 * A body's walk baked for drawing far off by instances: a static mesh of the body as it was made, turned to face +X, each
 * vertex's number in its second texture coordinates; a texture of how far each vertex is from there at each frame of the
 * walk's cycle -- Rows rows a frame, Width vertices a row, a frame after the cycle for standing, and after that one for each
 * of Poses ways of being at a point; and an instance of the walk master that moves each vertex so by how far each person has
 * walked and how fast, or as they are at a point (FDreamCityPersonType::Mesh).
 */
struct FDreamCityBakedWalk
{
	UStaticMesh* Mesh = nullptr;
	UTexture2D* Offsets = nullptr;
	UMaterialInstanceConstant* Material = nullptr;
	int32 Vertices = 0;
	int32 Width = 0;
	int32 Rows = 0;
	int32 Frames = 0;

	/** The frames after standing, for sitting, leaning and lying, as far as they are baked. */
	int32 Poses = 0;

	/** cm walked in a cycle of the walk. */
	double Stride = 0.0;

	/** The frames of running after the poses, and how far a cycle of it runs, cm; none, 0. */
	int32 RunFrames = 0;
	double RunStride = 0.0;
};

namespace DreamCity::Crowd
{
	/** The master a baked walk is drawn with, made with the library's materials. */
	constexpr const TCHAR* WalkMasterPath = TEXT("/DreamCity/Materials/M_CrowdWalk");

	/** Its parameters: names other tools' far materials share too (DreamVEd's), not to be changed without telling them. */
	namespace WalkParameters
	{
		inline const FName Offsets = TEXT("Offsets");
		inline const FName Width = TEXT("Width");
		inline const FName Height = TEXT("Height");
		inline const FName Rows = TEXT("Rows");
		inline const FName Frames = TEXT("Frames");
		inline const FName Stride = TEXT("Stride");
		inline const FName Colour = TEXT("Colour");

		/** How many poses it has frames for after the frame standing: sitting, leaning, lying, as the instance's third custom data
		 *  float numbers them (FDreamCityPersonType::Mesh) -- the fourth, running, never one, a cycle of its own. */
		inline const FName Poses = TEXT("Poses");

		/** Running's cycle after the poses' frames: how many frames, none for none, and how far it runs, cm. */
		inline const FName RunFrames = TEXT("RunFrames");
		inline const FName RunStride = TEXT("RunStride");
	}

	/**
	 * Bakes Body walking by Walk -- standing by Idle, or as the walk begins without one -- as FDreamCityBakedWalk says, each
	 * asset named after Name: in packages of their own under PackagePath, to be saved; or, with none, transient. False, with
	 * why, where Body has no model to bake, Walk is not of its skeleton, or the walk master is not there.
	 */
	DREAMCITYCOMPILER_API bool BakeWalk(USkeletalMesh& Body, UAnimSequence& Walk, UAnimSequence* Idle, const FDreamCityWalkBakeSettings& Settings,
		const FString& PackagePath, const FString& Name, FDreamCityBakedWalk& Out, FString& OutError);

	/** How far a baked walk's vertex Vertex is from where the body was made at frame Frame -- the cycle's, its count for
	 *  standing, and after that its poses' -- as its texture holds it, cm. */
	DREAMCITYCOMPILER_API FVector3f WalkOffset(const FDreamCityBakedWalk& Walk, int32 Vertex, int32 Frame);
}
