// Copyright DreamMoon. All Rights Reserved.

// A piece laid with Fit = Deform where its scope is bent, as a bake draws it: the triangles of its mesh, bent along the
// curve, where hands that moved the piece moved it before.

#include "DreamCityBuildings.h"
#include "DreamCityDeform.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformBakeTest, "DreamCity.Grammar.Deform.ABakedPieceIsTheTrianglesOfItsMeshBentAlongTheCurve",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformBakeTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	const FDreamCityDeformCurve Curve = BentCurve();

	// The box, 1 m by 30 cm by 20 cm, stretched six times along the curve from 1 m on: it reaches across the joint at 4 m,
	// half way along it.
	FDreamCityPlacedPiece Piece;
	Piece.Mesh = Box.Path();
	Piece.Materials = { TEXT("/Game/Test/M_Box") };
	Piece.Curve = Curve;
	Piece.Straight = FTransform(FQuat::Identity, FVector(100.0, 0.0, 0.0), FVector(6.0, 1.0, 1.0));
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	if (!TestTrue(TEXT("a mesh with a source is bent"), DreamCity::Project::DeformPiece(Piece, Target)))
	{
		return false;
	}
	TestEqual(TEXT("no piece is laid"), Groups.Num(), 0);
	if (!TestEqual(TEXT("one surface"), Surfaces.Num(), 1))
	{
		return false;
	}
	const FDreamCitySurfaceMesh& Surface = Surfaces[0];
	TestEqual(TEXT("in the material the piece is made of"), Surface.Material, FString(TEXT("/Game/Test/M_Box")));

	// Twelve triangles, the eight that cross the joint cut into three each.
	TestEqual(TEXT("28 triangles"), Surface.Indices.Num(), 28 * 3);

	const FVector Size = FTestBoxMesh::Size();
	const auto Bent = [&](const FVector& Local) { return Curve.Map(Piece.Straight.TransformPosition(Local)); };
	const auto HasVertex = [&Surface](const FVector& Position, FVector2D* OutUV = nullptr)
	{
		for (int32 Index = 0; Index < Surface.Positions.Num(); ++Index)
		{
			if (FVector::Dist(FVector(Surface.Positions[Index]), Position) < 1e-2)
			{
				if (OutUV)
				{
					*OutUV = FVector2D(Surface.UVs[Index]);
				}
				return true;
			}
		}
		return false;
	};

	// Every corner of the box is where the curve puts it.
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FVector Local = Size * FVector(Corner & 1, (Corner >> 1) & 1, (Corner >> 2) & 1);
		TestTrue(FString::Printf(TEXT("corner %d is at %s"), Corner, *Bent(Local).ToString()), HasVertex(Bent(Local)));
	}
	// And so is each end of the cuts across the joint, with the texture run on to it.
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const FVector Local(50.0, Corner & 1 ? Size.Y : 0.0, Corner & 2 ? Size.Z : 0.0);
		FVector2D UV;
		if (TestTrue(FString::Printf(TEXT("a cut corner at %s"), *Bent(Local).ToString()), HasVertex(Bent(Local), &UV)))
		{
			// The mesh's texture, a hundredth of its X and a thirtieth of its Y, in cm.
			TestTrue(TEXT("textured as the mesh is there"), UV.Equals(FVector2D(50.0, Local.Y / 30.0 * 100.0), 1e-3));
		}
	}

	// Wound out, as the surfaces are: every triangle faces away from the middle of the box.
	const FVector Middle = Bent(Size * 0.5);
	int32 Inside = 0;
	for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
	{
		const FVector A(Surface.Positions[Surface.Indices[Index]]);
		const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
		const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
		Inside += FVector::DotProduct(FVector::CrossProduct(B - A, C - A), (A + B + C) / 3.0 - Middle) <= 0.0 ? 1 : 0;
	}
	TestEqual(TEXT("no triangle faces in"), Inside, 0);

	// A piece whose mesh has no source to read is not drawn: the bake lays it on its chord.
	FDreamCityPlacedPiece Missing = Piece;
	Missing.Mesh = TEXT("/Temp/DreamCityTests/SM_Nowhere");
	TestFalse(TEXT("no mesh, no triangles"), DreamCity::Project::DeformPiece(Missing, Target));
	FDreamCityPlacedPiece Straight = Piece;
	Straight.Curve = FDreamCityDeformCurve();
	TestFalse(TEXT("no curve, no bending"), DreamCity::Project::DeformPiece(Straight, Target));
	TestEqual(TEXT("and nothing more was drawn"), Surfaces[0].Indices.Num(), 28 * 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformHandsTest, "DreamCity.Grammar.Deform.HandsMoveAPieceInItsOwnFrameBeforeItIsBent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformHandsTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	FDreamCityKit Kit;
	Kit.AddSlot(TEXT("Pane"), FTestBoxMesh::Size()).Mesh = Box.Path();

	// A pane laid where the grammar would on a bend: its chord, and the curve and the space it is bent in.
	FDreamCityGrammarInstance Instance;
	Instance.Slot = TEXT("Pane");
	Instance.Transform = FTransform(FQuat(FVector::ZAxisVector, 0.3), FVector(10.0, 20.0, 30.0), FVector(2.0, 1.0, 1.0));
	Instance.Curve = BentCurve();
	Instance.Straight = FTransform(FQuat(FVector::ZAxisVector, -0.1), FVector(100.0, 5.0, 0.0), FVector(2.0, 1.0, 1.0));
	Instance.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Text(TEXT("pane")).Build();
	const auto Exists = [](const FString&) { return true; };

	FString Mesh;
	FTransform Chord;
	FTransform Plain;
	if (!TestTrue(TEXT("placed"), DreamCity::PlacePiece(Instance, &Kit, nullptr, Exists, Mesh, Chord, &Plain)))
	{
		return false;
	}
	TestTrue(TEXT("placed in the space of the curve as it stands"), Plain.GetTranslation().Equals(Instance.Straight.GetTranslation(), 1e-9) && Plain.GetScale3D().Equals(Instance.Straight.GetScale3D(), 1e-9));

	// Moved by hand: in the piece's own frame, before the curve bends it, as the chord is moved.
	FDreamCityInstanceOverride Hand;
	Hand.Instance = Instance.Instance;
	Hand.Offset = FTransform(FVector(0.0, 0.0, 50.0));
	FTransform MovedChord;
	FTransform Moved;
	TestTrue(TEXT("placed with an override"), DreamCity::PlacePiece(Instance, &Kit, &Hand, Exists, Mesh, MovedChord, &Moved));
	for (const FVector& Point : { FVector::ZeroVector, FVector(100.0, 30.0, 20.0) })
	{
		TestTrue(TEXT("the straight piece is moved in its own frame"), AreNear(Moved.TransformPosition(Point), Plain.TransformPosition(Point + FVector(0.0, 0.0, 50.0)), 1e-6));
		TestTrue(TEXT("as the chord is"), AreNear(MovedChord.TransformPosition(Point), Chord.TransformPosition(Point + FVector(0.0, 0.0, 50.0)), 1e-6));
	}

	// A piece with no curve leaves the straight space alone; one hidden by hand is not placed.
	FDreamCityGrammarInstance Whole = Instance;
	Whole.Curve = FDreamCityDeformCurve();
	FTransform Untouched = FTransform(FVector(1.0, 2.0, 3.0));
	TestTrue(TEXT("placed"), DreamCity::PlacePiece(Whole, &Kit, nullptr, Exists, Mesh, Chord, &Untouched));
	TestTrue(TEXT("with no curve nothing is said of the straight space"), Untouched.Equals(FTransform(FVector(1.0, 2.0, 3.0)), 0.0));
	Hand.bHidden = true;
	TestFalse(TEXT("hidden by hand"), DreamCity::PlacePiece(Instance, &Kit, &Hand, Exists, Mesh, Chord, &Plain));

	// A piece that is placed carries its curve on, but only with a mesh to bend: a box standing in for one does not.
	const TArray<FDreamCityGrammarInstance> Instances = { Instance };
	const TArray<FDreamCityPlacedPiece> WithMesh = DreamCity::PlacePieces(Instances, &Kit, [](const FDreamCityId&) { return nullptr; }, Exists);
	const TArray<FDreamCityPlacedPiece> NoMesh = DreamCity::PlacePieces(Instances, &Kit, [](const FDreamCityId&) { return nullptr; }, [](const FString&) { return false; });
	if (TestEqual(TEXT("both placed"), WithMesh.Num() + NoMesh.Num(), 2))
	{
		TestFalse(TEXT("a piece with a mesh carries the curve"), WithMesh[0].Curve.IsEmpty());
		TestTrue(TEXT("a box carries none"), NoMesh[0].Curve.IsEmpty());
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
