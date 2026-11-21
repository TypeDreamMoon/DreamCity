// Copyright DreamMoon. All Rights Reserved.

// A body's walk baked for the crowd's far-off people: a mesh of a vertex for each of the body's, turned to face +X; a texture
// of each vertex's offset at each frame of the walk's cycle and standing -- its legs swinging, its root held over where it
// stands; and an instance of the walk master reading it. A walk of another skeleton is not baked.

#include "Animation/AnimSequence.h"
#include "DreamCityWalkBake.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshResources.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkBakeTest, "DreamCity.Crowd.Walk.ABodysWalkBakedForFarOffSwingsItsLegsOverWhereItStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkBakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Crowd;
	// The test host's mannequin, walking, and standing.
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	UAnimSequence* Walk = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!TestTrue(TEXT("the test host's mannequin is there, with its walk and idle"), Body && Walk && Idle))
	{
		return true;
	}
	FDreamCityWalkBakeSettings Settings;
	Settings.Frames = 16;
	FDreamCityBakedWalk Baked;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("the walk is baked%s"), *Error), BakeWalk(*Body, *Walk, Idle, Settings, FString(), TEXT("Quinn_Walk"), Baked, Error)))
	{
		return true;
	}

	// The mesh: a vertex for each of the body's, none welded away; made with its arms out, wider across Y than along X, facing +X.
	const FStaticMeshRenderData* Render = Baked.Mesh->GetRenderData();
	const int32 Built = Render && !Render->LODResources.IsEmpty() ? Render->LODResources[0].GetNumVertices() : 0;
	TestEqual(TEXT("the mesh has a vertex for each of the body's"), Built, Baked.Vertices);
	const FVector Size = Baked.Mesh->GetBoundingBox().GetSize();
	TestTrue(FString::Printf(TEXT("its arms out across Y, it faces +X: %s"), *Size.ToString()), Size.Y > Size.X && Size.Z > 120.0);

	// The texture: Rows rows a frame, for each frame of the cycle and standing.
	TestEqual(TEXT("the texture is as wide as said"), Baked.Offsets->Source.GetSizeX(), int64(Baked.Width));
	TestEqual(TEXT("and as tall as the frames and standing ask"), Baked.Offsets->Source.GetSizeY(), int64(Baked.Rows * (Baked.Frames + 1)));

	// Its legs swing: something moves tens of centimetres over the walk, which may hold more than a cycle. Its root is held:
	// the body stays over where it stands, on average, frame after frame.
	double Swing = 0.0;
	TArray<FVector2f> Middles;
	Middles.SetNumZeroed(Baked.Frames + 1);
	int32 Sampled = 0;
	for (int32 Vertex = 0; Vertex < Baked.Vertices; Vertex += 5)
	{
		for (int32 Frame = 0; Frame <= Baked.Frames; ++Frame)
		{
			const FVector3f Offset = WalkOffset(Baked, Vertex, Frame);
			Middles[Frame] += FVector2f(Offset.X, Offset.Y);
			if (Frame < Baked.Frames)
			{
				Swing = FMath::Max(Swing, double((Offset - WalkOffset(Baked, Vertex, 0)).Size()));
			}
		}
		++Sampled;
	}
	double Drift = 0.0;
	for (int32 Frame = 1; Frame < Baked.Frames; ++Frame)
	{
		Drift = FMath::Max(Drift, double(FVector2f::Distance(Middles[Frame], Middles[0]) / FMath::Max(Sampled, 1)));
	}
	TestTrue(FString::Printf(TEXT("its legs swing: %.0f cm over the walk"), Swing), Swing > 15.0 && Swing < 150.0);
	TestTrue(FString::Printf(TEXT("over where it stands: %.1f cm off at most"), Drift), Drift < 15.0);
	TestTrue(FString::Printf(TEXT("a stride of a walk: %.0f cm"), Baked.Stride), Baked.Stride > 50.0 && Baked.Stride < 400.0);
	double Standing = 0.0;
	for (int32 Vertex = 0; Vertex < Baked.Vertices; Vertex += 5)
	{
		Standing = FMath::Max(Standing, double((WalkOffset(Baked, Vertex, Baked.Frames) - WalkOffset(Baked, Vertex, 0)).Size()));
	}
	TestTrue(FString::Printf(TEXT("standing is not a step of the walk: %.0f cm apart"), Standing), Standing > 5.0);

	// The material: the master's, reading the texture by the walk's frames and stride.
	UTexture* Read = nullptr;
	float Frames = 0.0f;
	float Stride = 0.0f;
	Baked.Material->GetTextureParameterValue(FMaterialParameterInfo(WalkParameters::Offsets), Read);
	Baked.Material->GetScalarParameterValue(FMaterialParameterInfo(WalkParameters::Frames), Frames);
	Baked.Material->GetScalarParameterValue(FMaterialParameterInfo(WalkParameters::Stride), Stride);
	TestTrue(TEXT("its material is the walk master's"), Baked.Material->Parent == LoadObject<UMaterialInterface>(nullptr, WalkMasterPath));
	TestTrue(TEXT("reading the walk's texture by its frames and stride"), Read == Baked.Offsets && int32(Frames) == Baked.Frames && FMath::IsNearlyEqual(double(Stride), Baked.Stride, 1.0));
	TestTrue(TEXT("and the mesh is drawn in it"), Baked.Mesh->GetMaterial(0) == Baked.Material);

	// A walk of another skeleton is not baked.
	USkeletalMesh* Cube = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
	FDreamCityBakedWalk Other;
	FString Why;
	if (Cube)
	{
		TestFalse(TEXT("a walk of another skeleton is not baked"), BakeWalk(*Cube, *Walk, nullptr, Settings, FString(), TEXT("Cube_Walk"), Other, Why));
		TestTrue(FString::Printf(TEXT("and says why: %s"), *Why), Why.Contains(TEXT("skeleton")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkBakePosesTest, "DreamCity.Crowd.Walk.PosesAtAPointAreBakedAFrameEachAfterStanding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkBakePosesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Crowd;
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	UAnimSequence* Walk = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!TestTrue(TEXT("the test host's mannequin is there, with its walk and idle"), Body && Walk && Idle))
	{
		return true;
	}
	FDreamCityWalkBakeSettings Settings;
	Settings.Frames = 8;
	FDreamCityBakedWalk Plain;
	FString Error;
	TestTrue(TEXT("baked without poses"), BakeWalk(*Body, *Walk, Idle, Settings, FString(), TEXT("Quinn_Plain"), Plain, Error));
	// Sitting as a step of the walk, no leaning, lying as the walk begins: three frames after standing, the one not given standing's.
	Settings.Poses = { Walk, nullptr, Idle };
	FDreamCityBakedWalk Posed;
	if (!TestTrue(FString::Printf(TEXT("baked with poses%s"), *Error), BakeWalk(*Body, *Walk, Idle, Settings, FString(), TEXT("Quinn_Posed"), Posed, Error)))
	{
		return true;
	}
	TestEqual(TEXT("as far as the last given"), Posed.Poses, 3);
	TestEqual(TEXT("a frame each after standing"), Posed.Offsets->Source.GetSizeY(), int64(Posed.Rows * (Posed.Frames + 1 + 3)));
	double Moved = 0.0;
	double AsStanding = 0.0;
	double AsGiven = 0.0;
	for (int32 Vertex = 0; Vertex < Posed.Vertices; Vertex += 5)
	{
		Moved = FMath::Max(Moved, double((WalkOffset(Posed, Vertex, Posed.Frames) - WalkOffset(Plain, Vertex, Plain.Frames)).Size()));
		AsStanding = FMath::Max(AsStanding, double((WalkOffset(Posed, Vertex, Posed.Frames + 2) - WalkOffset(Posed, Vertex, Posed.Frames)).Size()));
		AsGiven = FMath::Max(AsGiven, double((WalkOffset(Posed, Vertex, Posed.Frames + 1) - WalkOffset(Posed, Vertex, 0)).Size()));
	}
	TestTrue(FString::Printf(TEXT("standing as it was (%.2f cm)"), Moved), Moved < 0.01);
	TestTrue(FString::Printf(TEXT("the pose not given, standing (%.2f cm)"), AsStanding), AsStanding < 0.01);
	TestTrue(FString::Printf(TEXT("a pose its animation's first frame (%.2f cm)"), AsGiven), AsGiven < 0.01);
	float Poses = 0.0f;
	Posed.Material->GetScalarParameterValue(FMaterialParameterInfo(WalkParameters::Poses), Poses);
	TestEqual(TEXT("its material says how many"), FMath::RoundToInt32(Poses), 3);
	return true;
}

#endif
