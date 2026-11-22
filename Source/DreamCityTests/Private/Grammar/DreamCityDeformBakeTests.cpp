// Copyright DreamMoon. All Rights Reserved.

// A piece laid with Fit = Deform where its scope is bent, as a bake draws it: the triangles of its mesh, bent along the
// curve, with what the mesh authored at their corners -- normals and tangents turned with the curve, colours and texture
// coordinates kept -- where hands that moved the piece moved it before. A piece cut at a tiling's edge keeps the same.

#include "DreamCityBuildings.h"
#include "DreamCityDeform.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeformBakeTests
{
	using namespace DreamCityTests::Grammar;

	/** How a mesh is bent: placed in the space the curve measures, and the curve. */
	TSharedPtr<const FDreamCityPlacedBend> BendOf(const FTransform& Straight, const FDreamCityDeformCurve& Curve)
	{
		const TSharedRef<FDreamCityPlacedBend> Bend = MakeShared<FDreamCityPlacedBend>();
		Bend->Straight = Straight;
		Bend->Curve = Curve;
		return Bend;
	}

	/** The direction of the second stretch of the bent curve. */
	FVector SecondStretch()
	{
		return FVector(FMath::Cos(FMath::DegreesToRadians(60.0)), FMath::Sin(FMath::DegreesToRadians(60.0)), 0.0);
	}

	/** The box mesh's vertex, from what its corners say of it: the mesh's own X, Y and Z, from the first texture
	 *  coordinate (cm, a metre to a unit) and the second. */
	FVector MeshPlace(const FDreamCitySurfaceMesh& Surface, const int32 Vertex)
	{
		return FVector(Surface.UVs[Vertex].X, Surface.UVs[Vertex].Y * 30.0 / 100.0, Surface.ExtraUVs[Vertex].X * 20.0);
	}

	/** The triangle's face normal, out. */
	FVector FaceOf(const FDreamCitySurfaceMesh& Surface, const int32 First)
	{
		const FVector A(Surface.Positions[Surface.Indices[First]]);
		const FVector B(Surface.Positions[Surface.Indices[First + 1]]);
		const FVector C(Surface.Positions[Surface.Indices[First + 2]]);
		return FVector::CrossProduct(B - A, C - A).GetSafeNormal();
	}

	/** Whether a vertex colour is that of the linear colour to a step of a bit. */
	bool IsColor(const FColor& Color, const FLinearColor& Linear)
	{
		const FColor Want = Linear.ToFColor(true);
		return FMath::Abs(static_cast<int32>(Color.R) - Want.R) <= 1 && FMath::Abs(static_cast<int32>(Color.G) - Want.G) <= 1
			&& FMath::Abs(static_cast<int32>(Color.B) - Want.B) <= 1 && Color.A == Want.A;
	}
}

namespace DreamCityDeformBakeTests
{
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
	Piece.Bend = BendOf(FTransform(FQuat::Identity, FVector(100.0, 0.0, 0.0), FVector(6.0, 1.0, 1.0)), Curve);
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
	const auto Bent = [&](const FVector& Local) { return Curve.Map(Piece.Bend->Straight.TransformPosition(Local)); };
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
	Straight.Bend = nullptr;
	TestFalse(TEXT("no curve, no bending"), DreamCity::Project::DeformPiece(Straight, Target));
	TestEqual(TEXT("and nothing more was drawn"), Surfaces[0].Indices.Num(), 28 * 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformAttributesTest, "DreamCity.Grammar.Deform.ABentPieceKeepsItsNormalsTangentsColoursAndTextureChannelsTurnedWithTheCurve",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformAttributesTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	const FDreamCityDeformCurve Curve = BentCurve();
	const FVector Along[2] = { FVector::XAxisVector, SecondStretch() };

	// The box twice: as it is, and mirrored along the curve, laid from the far end. Both are bent across the joint at 4 m.
	for (const bool bMirrored : { false, true })
	{
		FDreamCityPlacedPiece Piece;
		Piece.Mesh = Box.Path();
		Piece.Materials = { TEXT("/Game/Test/M_Box") };
		Piece.Bend = BendOf(bMirrored ? FTransform(FQuat::Identity, FVector(700.0, 0.0, 0.0), FVector(-6.0, 1.0, 1.0)) : FTransform(FQuat::Identity, FVector(100.0, 0.0, 0.0), FVector(6.0, 1.0, 1.0)), Curve);
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Groups;
		FDreamCityBuildingTarget Target(Surfaces, Groups);
		if (!TestTrue(TEXT("bent"), DreamCity::Project::DeformPiece(Piece, Target)) || !TestEqual(TEXT("one surface"), Surfaces.Num(), 1))
		{
			return false;
		}
		const FDreamCitySurfaceMesh& Surface = Surfaces[0];
		const FString Which = bMirrored ? TEXT("mirrored") : TEXT("as it is");

		// It keeps what the mesh authored, an entry to a vertex: the layout of the mesh, the second texture coordinate its
		// one channel past the first.
		const FDreamCitySurfaceLayout Layout = Surface.Layout();
		TestTrue(FString::Printf(TEXT("%s: it keeps normals, tangents, colours and a channel more"), *Which), Layout.bNormals && Layout.bTangents && Layout.bColors && Layout.ExtraUVs == 1);
		const int32 Count = Surface.Positions.Num();
		if (!TestTrue(FString::Printf(TEXT("%s: one of each to a vertex"), *Which), Surface.Normals.Num() == Count && Surface.Tangents.Num() == Count && Surface.Colors.Num() == Count && Surface.ExtraUVs.Num() == Count))
		{
			return false;
		}

		// Each attribute stays with the vertex it was authored at: the colour and the second texture coordinate are
		// functions of the mesh's own place, found from the first texture coordinate and the second's X; and the vertex is
		// where the curve puts that place.
		int32 Misplaced = 0;
		int32 Miscoloured = 0;
		int32 Mistextured = 0;
		for (int32 Vertex = 0; Vertex < Count; ++Vertex)
		{
			const FVector Place = MeshPlace(Surface, Vertex);
			Misplaced += AreNear(FVector(Surface.Positions[Vertex]), Curve.Map(Piece.Bend->Straight.TransformPosition(Place)), 1e-2) ? 0 : 1;
			Miscoloured += IsColor(Surface.Colors[Vertex], FLinearColor(Place.X / 100.0, Place.Y / 30.0, Place.Z / 20.0, 1.0)) ? 0 : 1;
			Mistextured += FMath::IsNearlyEqual(Surface.ExtraUVs[Vertex].Y, static_cast<float>(Place.X / 100.0), 1e-4f) ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("%s: every vertex where the curve puts its place"), *Which), Misplaced, 0);
		TestEqual(FString::Printf(TEXT("%s: with the colour authored there"), *Which), Miscoloured, 0);
		TestEqual(FString::Printf(TEXT("%s: and the second texture coordinate"), *Which), Mistextured, 0);

		// The normals stay square to the faces they were authored on and out of the box, wherever the curve turns and
		// shears them; the tangents stay unit and square to their normals, and lie along the curve on the faces that run
		// along it, the way the texture runs: with the curve on the box as it is, against it on the mirrored one.
		int32 Leaning = 0;
		int32 Crooked = 0;
		int32 TopsOnStretch[2] = { 0, 0 };
		int32 WrongSign = 0;
		for (int32 First = 0; First + 2 < Surface.Indices.Num(); First += 3)
		{
			const FVector Face = FaceOf(Surface, First);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const int32 Vertex = Surface.Indices[First + Corner];
				const FVector Normal(Surface.Normals[Vertex]);
				const FVector Tangent(Surface.Tangents[Vertex].X, Surface.Tangents[Vertex].Y, Surface.Tangents[Vertex].Z);
				Leaning += FVector::DotProduct(Normal, Face) > 1.0 - 1e-5 ? 0 : 1;
				Crooked += FMath::IsNearlyEqual(Tangent.Size(), 1.0, 1e-5) && FMath::Abs(FVector::DotProduct(Normal, Tangent)) < 1e-5 ? 0 : 1;
				if (Face.Z > 1.0 - 1e-5 || Face.Z < -1.0 + 1e-5)
				{
					const double Direction = bMirrored ? -1.0 : 1.0;
					for (int32 Stretch = 0; Stretch < 2; ++Stretch)
					{
						TopsOnStretch[Stretch] += FVector::DotProduct(Tangent, Along[Stretch] * Direction) > 1.0 - 1e-5 ? 1 : 0;
					}
					// The top's binormal is +1 in the mesh and the bottom's -1; a mirror turns each.
					const float Want = (Face.Z > 0.0 ? 1.0f : -1.0f) * (bMirrored ? -1.0f : 1.0f);
					WrongSign += Surface.Tangents[Vertex].W == Want ? 0 : 1;
				}
			}
		}
		TestEqual(FString::Printf(TEXT("%s: every normal square to its face and out"), *Which), Leaning, 0);
		TestEqual(FString::Printf(TEXT("%s: every tangent unit and square to its normal"), *Which), Crooked, 0);
		TestTrue(FString::Printf(TEXT("%s: the tangents of the top and bottom run along each stretch of the curve (%d, %d)"), *Which, TopsOnStretch[0], TopsOnStretch[1]), TopsOnStretch[0] > 0 && TopsOnStretch[1] > 0);
		TestEqual(FString::Printf(TEXT("%s: and the binormal's sign is the mesh's, turned by a mirror"), *Which), WrongSign, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCutAttributesTest, "DreamCity.Grammar.Deform.APieceCutAtATilingsEdgeKeepsWhatItsMeshAuthoredToo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCutAttributesTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to cut"), Box.IsValid()))
	{
		return false;
	}
	// The box, turned a quarter about Z and moved, cut to a rectangle over its top: x from 30 to 70 cm and y from 0 to 40.
	FDreamCityPlacedPiece Piece;
	Piece.Mesh = Box.Path();
	Piece.Materials = { TEXT("/Game/Test/M_Box") };
	const FQuat Quarter(FVector::ZAxisVector, UE_DOUBLE_HALF_PI);
	Piece.Transform = FTransform(Quarter, FVector(1000.0, 2000.0, 300.0));
	const auto World = [&Piece](const FVector& Local) { return Piece.Transform.TransformPosition(Local); };
	Piece.Clip = { World(FVector(30, -10, 0)), World(FVector(70, -10, 0)), World(FVector(70, 40, 0)), World(FVector(30, 40, 0)) };
	// Wound counter-clockwise about +Z once turned a quarter: the corners in turn are (30,-10), (70,-10), (70,40), (30,40).
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	if (!TestTrue(TEXT("cut"), DreamCity::Project::CutPiece(Piece, Target)) || !TestEqual(TEXT("one surface"), Surfaces.Num(), 1))
	{
		return false;
	}
	const FDreamCitySurfaceMesh& Surface = Surfaces[0];
	const FDreamCitySurfaceLayout Layout = Surface.Layout();
	TestTrue(TEXT("it keeps normals, tangents, colours and a channel more"), Layout.bNormals && Layout.bTangents && Layout.bColors && Layout.ExtraUVs == 1);
	const int32 Count = Surface.Positions.Num();
	if (!TestTrue(TEXT("one of each to a vertex, and some vertices"), Count > 0 && Surface.Normals.Num() == Count && Surface.Tangents.Num() == Count && Surface.Colors.Num() == Count && Surface.ExtraUVs.Num() == Count))
	{
		return false;
	}
	int32 Outside = 0;
	int32 Misplaced = 0;
	int32 Miscoloured = 0;
	for (int32 Vertex = 0; Vertex < Count; ++Vertex)
	{
		const FVector Place = MeshPlace(Surface, Vertex);
		Outside += Place.X > 30.0 - 1e-2 && Place.X < 70.0 + 1e-2 && Place.Y > -1e-2 && Place.Y < 30.0 + 1e-2 ? 0 : 1;
		Misplaced += AreNear(FVector(Surface.Positions[Vertex]), World(Place), 1e-2) ? 0 : 1;
		Miscoloured += IsColor(Surface.Colors[Vertex], FLinearColor(Place.X / 100.0, Place.Y / 30.0, Place.Z / 20.0, 1.0)) ? 0 : 1;
	}
	TestEqual(TEXT("only what lies over the clip"), Outside, 0);
	TestEqual(TEXT("each vertex where the mesh has its place, placed"), Misplaced, 0);
	TestEqual(TEXT("with the colour authored there, mixed along the cuts"), Miscoloured, 0);

	// The normals are the faces', turned with the piece; the tangents too, and unit.
	int32 Leaning = 0;
	int32 Crooked = 0;
	for (int32 First = 0; First + 2 < Surface.Indices.Num(); First += 3)
	{
		const FVector Face = FaceOf(Surface, First);
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const int32 Vertex = Surface.Indices[First + Corner];
			const FVector Normal(Surface.Normals[Vertex]);
			const FVector Tangent(Surface.Tangents[Vertex].X, Surface.Tangents[Vertex].Y, Surface.Tangents[Vertex].Z);
			Leaning += FVector::DotProduct(Normal, Face) > 1.0 - 1e-5 ? 0 : 1;
			Crooked += FMath::IsNearlyEqual(Tangent.Size(), 1.0, 1e-5) && FMath::Abs(FVector::DotProduct(Normal, Tangent)) < 1e-5 ? 0 : 1;
		}
	}
	TestEqual(TEXT("every normal square to its face and out"), Leaning, 0);
	TestEqual(TEXT("every tangent unit and square to its normal"), Crooked, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformHandsTest, "DreamCity.Grammar.Deform.HandsMoveAPieceInItsOwnFrameBeforeItIsBent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformHandsTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	FDreamCityKit Kit;
	Kit.AddSlot(TEXT("Pane"), FTestBoxMesh::Size()).Mesh = Box.Path();

	// A pane laid where the grammar would on a bend: its chord, and what bends it -- the curve and the space it is bent in --
	// in the table of the output it comes from.
	FDreamCityGrammarOutput Output;
	FDreamCityGrammarInstance& Instance = Output.Instances.AddDefaulted_GetRef();
	Instance.Slot = TEXT("Pane");
	Instance.Transform = FTransform(FQuat(FVector::ZAxisVector, 0.3), FVector(10.0, 20.0, 30.0), FVector(2.0, 1.0, 1.0));
	Instance.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Text(TEXT("pane")).Build();
	Instance.Deform = 0;
	FDreamCityGrammarDeform& Deform = Output.Deforms.AddDefaulted_GetRef();
	Deform.Curve = BentCurve();
	Deform.Straight = FTransform(FQuat(FVector::ZAxisVector, -0.1), FVector(100.0, 5.0, 0.0), FVector(2.0, 1.0, 1.0));
	const auto Exists = [](const FString&) { return true; };

	FString Mesh;
	FTransform Chord;
	FTransform Plain;
	if (!TestTrue(TEXT("placed"), DreamCity::PlacePiece(Instance, &Kit, nullptr, Exists, Mesh, Chord, &Deform, &Plain)))
	{
		return false;
	}
	TestTrue(TEXT("placed in the space of the curve as it stands"), Plain.GetTranslation().Equals(Deform.Straight.GetTranslation(), 1e-9) && Plain.GetScale3D().Equals(Deform.Straight.GetScale3D(), 1e-9));

	// Moved by hand: in the piece's own frame, before the curve bends it, as the chord is moved.
	FDreamCityInstanceOverride Hand;
	Hand.Instance = Instance.Instance;
	Hand.Offset = FTransform(FVector(0.0, 0.0, 50.0));
	FTransform MovedChord;
	FTransform Moved;
	TestTrue(TEXT("placed with an override"), DreamCity::PlacePiece(Instance, &Kit, &Hand, Exists, Mesh, MovedChord, &Deform, &Moved));
	for (const FVector& Point : { FVector::ZeroVector, FVector(100.0, 30.0, 20.0) })
	{
		TestTrue(TEXT("the straight piece is moved in its own frame"), AreNear(Moved.TransformPosition(Point), Plain.TransformPosition(Point + FVector(0.0, 0.0, 50.0)), 1e-6));
		TestTrue(TEXT("as the chord is"), AreNear(MovedChord.TransformPosition(Point), Chord.TransformPosition(Point + FVector(0.0, 0.0, 50.0)), 1e-6));
	}

	// A piece bent by nothing leaves the straight space alone; one hidden by hand is not placed.
	FTransform Untouched = FTransform(FVector(1.0, 2.0, 3.0));
	TestTrue(TEXT("placed"), DreamCity::PlacePiece(Instance, &Kit, nullptr, Exists, Mesh, Chord, nullptr, &Untouched));
	TestTrue(TEXT("with nothing to bend it nothing is said of the straight space"), Untouched.Equals(FTransform(FVector(1.0, 2.0, 3.0)), 0.0));
	Hand.bHidden = true;
	TestFalse(TEXT("hidden by hand"), DreamCity::PlacePiece(Instance, &Kit, &Hand, Exists, Mesh, Chord, &Deform, &Plain));

	// A piece that is placed carries how it is bent on, but only with a mesh to bend and a table to name it in: a box
	// standing in for a mesh does not, nor does a piece placed without the table.
	const auto None = [](const FDreamCityId&) { return nullptr; };
	const TArray<FDreamCityPlacedPiece> WithMesh = DreamCity::PlacePieces(Output.Instances, &Kit, None, Exists, Output.Deforms);
	const TArray<FDreamCityPlacedPiece> NoMesh = DreamCity::PlacePieces(Output.Instances, &Kit, None, [](const FString&) { return false; }, Output.Deforms);
	const TArray<FDreamCityPlacedPiece> NoTable = DreamCity::PlacePieces(Output.Instances, &Kit, None, Exists);
	if (TestEqual(TEXT("all placed"), WithMesh.Num() + NoMesh.Num() + NoTable.Num(), 3))
	{
		TestTrue(TEXT("a piece with a mesh carries how it is bent"), WithMesh[0].Bend.IsValid() && !WithMesh[0].Bend->Curve.IsEmpty());
		TestFalse(TEXT("a box carries none"), NoMesh[0].Bend.IsValid());
		TestFalse(TEXT("nor does one placed without the table"), NoTable[0].Bend.IsValid());
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
