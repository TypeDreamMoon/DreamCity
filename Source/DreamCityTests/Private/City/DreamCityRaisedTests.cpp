// Copyright DreamMoon. All Rights Reserved.

// Raised signs (City.md, Raised signs): a word's glyphs filled as their font fills them, and the bevel round their front's
// edge -- each shape's rings moved in vertex for vertex, step by step along a quarter round, and a shape whose stroke is too
// thin for the bevel left flat rather than crossed.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityRaised.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRaisedTests
{
	using namespace DreamCity::Raised;

	double Area(const TConstArrayView<FVector2D> Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}

	/** Whether two segments cross or touch, worked out apart from what the bevel works it out with. */
	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::IsNearlyZero(Denominator))
		{
			return false;
		}
		const double T = FVector2D::CrossProduct(C - A, S) / Denominator;
		const double U = FVector2D::CrossProduct(C - A, R) / Denominator;
		return T >= 0.0 && T <= 1.0 && U >= 0.0 && U <= 1.0;
	}

	/** Whether rings are simple and apart: no segment crossing another but its neighbours. */
	bool Apart(const TConstArrayView<TArray<FVector2D>> Rings)
	{
		for (int32 R1 = 0; R1 < Rings.Num(); ++R1)
		{
			for (int32 E1 = 0; E1 < Rings[R1].Num(); ++E1)
			{
				for (int32 R2 = R1; R2 < Rings.Num(); ++R2)
				{
					for (int32 E2 = R2 == R1 ? E1 + 1 : 0; E2 < Rings[R2].Num(); ++E2)
					{
						const int32 Count = Rings[R1].Num();
						if (R2 == R1 && (E2 - E1 <= 1 || E2 - E1 == Count - 1))
						{
							continue;
						}
						if (Cross(Rings[R1][E1], Rings[R1][(E1 + 1) % Count], Rings[R2][E2], Rings[R2][(E2 + 1) % Rings[R2].Num()]))
						{
							return false;
						}
					}
				}
			}
		}
		return true;
	}

	/** A word's shapes bevelled: how many, how many bevelled, and whether every bevelled one's steps are simple, apart and turned
	 *  as its rings are. */
	struct FChecked
	{
		int32 Shapes = 0;
		int32 Bevelled = 0;
		int32 Holes = 0;
		bool bSound = true;
	};

	FChecked Check(const FString& Text, const double Width)
	{
		FChecked Out;
		TArray<TArray<TArray<FVector2D>>> Shapes;
		if (!DreamCity::Lettering::ShapeSignFilled(Text, DreamCity::Lettering::DefaultFont(), 512.0, 128.0, Shapes))
		{
			Out.bSound = false;
			return Out;
		}
		for (const FBevelledShape& Shape : Bevel(Shapes, Width, 2))
		{
			++Out.Shapes;
			Out.Holes += Shape.Rings.Num() - 1;
			Out.bSound &= Area(Shape.Rings[0]) > 0.0;
			for (int32 Hole = 1; Hole < Shape.Rings.Num(); ++Hole)
			{
				Out.bSound &= Area(Shape.Rings[Hole]) < 0.0;
			}
			if (!Shape.IsBevelled())
			{
				continue;
			}
			++Out.Bevelled;
			for (const TArray<TArray<FVector2D>>& Step : Shape.Steps)
			{
				Out.bSound &= Step.Num() == Shape.Rings.Num() && Apart(Step);
				for (int32 Ring = 0; Ring < Step.Num(); ++Ring)
				{
					Out.bSound &= Step[Ring].Num() == Shape.Rings[Ring].Num() && (Area(Step[Ring]) > 0.0) == (Area(Shape.Rings[Ring]) > 0.0);
				}
			}
		}
		return Out;
	}

	/** What a raised word's mesh is, checked: its triangles; whether each faces as its corners' normals do and they are of unit
	 *  length; whether it is closed but on the face -- every edge, its corners where they stand, two triangles', but those
	 *  lying on the face, one's; how many vertices; and its bounds. */
	struct FMeshChecked
	{
		int32 Triangles = 0;
		int32 Vertices = 0;
		bool bFacing = true;
		bool bClosed = true;
		int32 Open = 0;
		FBox3f Bounds = FBox3f(ForceInit);
	};

	FMeshChecked CheckMesh(const FDreamCitySurfaceMesh& Mesh)
	{
		FMeshChecked Out;
		Out.Triangles = Mesh.Indices.Num() / 3;
		Out.Vertices = Mesh.Positions.Num();
		Out.bFacing = Mesh.Indices.Num() % 3 == 0 && Mesh.Normals.Num() == Mesh.Positions.Num() && Mesh.Colors.Num() == Mesh.Positions.Num() && Mesh.UVs.Num() == Mesh.Positions.Num();
		TMap<FVector3f, int32> Welded;
		const auto Weld = [&Welded, &Mesh](const int32 Vertex) { return Welded.FindOrAdd(Mesh.Positions[Vertex], Welded.Num()); };
		TMap<TPair<int32, int32>, int32> Edges;
		for (const FVector3f& Position : Mesh.Positions)
		{
			Out.Bounds += Position;
		}
		for (int32 Index = 0; Index + 2 < Mesh.Indices.Num(); Index += 3)
		{
			const int32 Corner[] = { Mesh.Indices[Index], Mesh.Indices[Index + 1], Mesh.Indices[Index + 2] };
			const FVector3f A = Mesh.Positions[Corner[0]];
			const FVector3f Face = FVector3f::CrossProduct(Mesh.Positions[Corner[1]] - A, Mesh.Positions[Corner[2]] - A);
			for (const int32 Each : Corner)
			{
				Out.bFacing &= FMath::IsNearlyEqual(Mesh.Normals[Each].Size(), 1.0f, 1e-3f) && (Face.SizeSquared() < 1e-12f || FVector3f::DotProduct(Face, Mesh.Normals[Each]) > 0.0f);
			}
			for (int32 Side = 0; Side < 3; ++Side)
			{
				const int32 From = Weld(Corner[Side]);
				const int32 To = Weld(Corner[(Side + 1) % 3]);
				Edges.FindOrAdd(TPair<int32, int32>(FMath::Min(From, To), FMath::Max(From, To)))++;
			}
		}
		TArray<FVector3f> Places;
		Places.SetNum(Welded.Num());
		for (const TPair<FVector3f, int32>& Each : Welded)
		{
			Places[Each.Value] = Each.Key;
		}
		for (const TPair<TPair<int32, int32>, int32>& Edge : Edges)
		{
			const bool bOnFace = Places[Edge.Key.Key].Y == 0.0f && Places[Edge.Key.Value].Y == 0.0f;
			Out.bClosed &= bOnFace ? Edge.Value == 1 : Edge.Value == 2;
			Out.Open += !bOnFace && Edge.Value != 2 ? 1 : 0;
		}
		return Out;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedBevelTest, "DreamCity.Signs.Raised.AWordsBevelStepsInVertexForVertexWhereItsStrokesHoldIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedBevelTest::RunTest(const FString& Parameters)
{
	// A square moved in: a square, corner for corner; a hole moved in grows, as the shape round it shrinks.
	const TArray<FVector2D> Square = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
	const TArray<FVector2D> In = Inset(Square, 1.0);
	TestTrue(TEXT("a square moved in a unit, corner for corner"), In.Num() == 4 && In[0].Equals({ 1, 1 }, 1e-9) && In[1].Equals({ 9, 1 }, 1e-9) && In[2].Equals({ 9, 9 }, 1e-9)
		&& In[3].Equals({ 1, 9 }, 1e-9));
	const TArray<FVector2D> Hole = { { 3, 3 }, { 3, 7 }, { 7, 7 }, { 7, 3 } };
	TestTrue(TEXT("a hole, clockwise, grows"), Inset(Hole, 1.0)[0].Equals({ 2, 2 }, 1e-9));
	// A sharp corner's mitre is cut off at MostMitre widths.
	const TArray<FVector2D> Spike = { { 0, 0 }, { 100, 1 }, { 0, 2 } };
	TestTrue(TEXT("a spike's corner moved in no more than MostMitre widths"), FVector2D::Distance(Inset(Spike, 1.0)[1], Spike[1]) <= MostMitre + 1e-9);

	// Its bevel: two steps along a quarter round, in Width (1 - cos) and up sin of 45 and 90 degrees.
	const TArray<FBevelledShape> Bevelled = Bevel({ { Square, Hole } }, 1.0, 2);
	TestTrue(TEXT("a square with a hole, bevelled"), Bevelled.Num() == 1 && Bevelled[0].IsBevelled() && Bevelled[0].Steps.Num() == 2);
	if (Bevelled.Num() == 1 && Bevelled[0].Steps.Num() == 2)
	{
		TestTrue(TEXT("along a quarter round"), FMath::IsNearlyEqual(Bevelled[0].Insets[0], 1.0 - FMath::Cos(UE_DOUBLE_HALF_PI * 0.5), 1e-9) && FMath::IsNearlyEqual(Bevelled[0].Insets[1], 1.0, 1e-9)
			&& FMath::IsNearlyEqual(Bevelled[0].Rises[0], FMath::Sin(UE_DOUBLE_HALF_PI * 0.5), 1e-9) && FMath::IsNearlyEqual(Bevelled[0].Rises[1], 1.0, 1e-9));
		TestTrue(TEXT("its last step its rings moved in the whole width"), Bevelled[0].Steps[1][0][0].Equals({ 1, 1 }, 1e-9) && Bevelled[0].Steps[1][1][0].Equals({ 2, 2 }, 1e-9));
	}
	// A stroke thinner than twice the bevel, or a hole wider than the space round it, is left flat, never crossed.
	const TArray<FVector2D> Thin = { { 0, 0 }, { 10, 0 }, { 10, 1 }, { 0, 1 } };
	TestFalse(TEXT("a stroke too thin for the bevel left flat"), Bevel({ { Thin } }, 1.0, 2)[0].IsBevelled());
	const TArray<FVector2D> WideHole = { { 0.5, 0.5 }, { 0.5, 9.5 }, { 9.5, 9.5 }, { 9.5, 0.5 } };
	TestFalse(TEXT("a wall too thin round its hole left flat"), Bevel({ { Square, WideHole } }, 1.0, 2)[0].IsBevelled());
	TestFalse(TEXT("no width, no bevel"), Bevel({ { Square } }, 0.0, 2)[0].IsBevelled());

	// A word's glyphs, filled: a shape a letter or so, the holes of its o's and e's; each bevelled sound, those whose strokes
	// hold it bevelled; and the densest characters, left flat where they must be, never crossed.
	const FChecked Latin = Check(TEXT("Boulangerie"), 1.5);
	TestTrue(FString::Printf(TEXT("a Latin word filled and bevelled (%d shapes, %d holes, %d bevelled)"), Latin.Shapes, Latin.Holes, Latin.Bevelled),
		Latin.bSound && Latin.Shapes >= 11 && Latin.Holes >= 6 && Latin.Bevelled * 10 >= Latin.Shapes * 8);
	// Some of the densest characters there are, and a shop street's.
	const TCHAR DenseChars[] = { 0x9B31, 0x9F8D, 0x9A6A, 0x9F49, 0x5546, 0x5E97, 0x8857, 0 };
	const FChecked Dense = Check(DenseChars, 2.0);
	TestTrue(FString::Printf(TEXT("dense characters, sound where bevelled (%d shapes, %d bevelled)"), Dense.Shapes, Dense.Bevelled), Dense.bSound && Dense.Shapes > 0);
	const FChecked Wide = Check(FString(DenseChars).Left(4), 6.0);
	TestTrue(FString::Printf(TEXT("and with a wide bevel, flat where it does not hold (%d of %d bevelled)"), Wide.Bevelled, Wide.Shapes), Wide.bSound && Wide.Bevelled < Wide.Shapes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedMeshTest, "DreamCity.Signs.Raised.AWordIsExtrudedClosedButOnTheFaceItsFrontBevelledOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedMeshTest::RunTest(const FString& Parameters)
{
	// A square with a hole raised: its front a unit out of the face within the bevel's last step, two bands of bevel round its
	// eight edges, its sides from the face up to the bevel; each triangle facing as its normals do; closed but on the face.
	const TArray<FVector2D> Square = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
	const TArray<FVector2D> Hole = { { 3, 3 }, { 3, 7 }, { 7, 7 }, { 7, 3 } };
	FDreamCitySurfaceMesh Mesh;
	TestTrue(TEXT("a square with a hole raised"), Extrude({ { Square, Hole } }, FVector2D(20.0, 20.0), 1.0, 2, 0.25, Mesh));
	const FMeshChecked Raised = CheckMesh(Mesh);
	int32 Front = 0;
	int32 Sides = 0;
	for (int32 Index = 0; Index < Mesh.Positions.Num(); ++Index)
	{
		Front += Mesh.Normals[Index].Equals(FVector3f(0, 1, 0)) && Mesh.Positions[Index].Y == 1.0f && Mesh.Colors[Index].R == 255 ? 1 : 0;
		Sides += Mesh.Positions[Index].Y == 0.0f && FMath::IsNearlyZero(Mesh.Normals[Index].Y) && Mesh.Colors[Index].R == 0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("its sides and bevel, a quad an edge each (%d triangles)"), Raised.Triangles), Raised.Triangles >= 8 * 2 + 8 * 2 * 2 + 8);
	TestTrue(TEXT("each triangle facing as its corners' normals do"), Raised.bFacing);
	TestTrue(FString::Printf(TEXT("closed but on the face (%d edges open)"), Raised.Open), Raised.bClosed);
	TestTrue(TEXT("a unit deep, as wide and high as the square"), Raised.Bounds.Min.Equals(FVector3f(0, 0, 0)) && Raised.Bounds.Max.Equals(FVector3f(10, 1, 10)));
	TestTrue(FString::Printf(TEXT("its front facing out, red, and its sides' feet facing aside, black (%d, %d)"), Front, Sides), Front >= 8 && Sides == 16);

	// One the bevel does not hold: sharp, its sides up to its front, still closed.
	FDreamCitySurfaceMesh Sharp;
	const TArray<FVector2D> Thin = { { 0, 0 }, { 10, 0 }, { 10, 1 }, { 0, 1 } };
	TestTrue(TEXT("a thin stroke raised"), Extrude({ { Thin } }, FVector2D(20.0, 20.0), 1.0, 2, 0.25, Sharp));
	const FMeshChecked Flat = CheckMesh(Sharp);
	TestTrue(FString::Printf(TEXT("sharp: its front and four sides (%d triangles), closed"), Flat.Triangles), Flat.Triangles == 2 + 4 * 2 && Flat.bClosed && Flat.bFacing);

	// A word: closed but on the face, every triangle facing as it should, its letters a unit deep within its cell's box.
	FDreamCitySurfaceMesh Word;
	TestTrue(TEXT("a word raised"), MakeWord(TEXT("Boulangerie"), DreamCity::Lettering::DefaultFont(), false, nullptr, FLook(), Word));
	const FMeshChecked Raised2 = CheckMesh(Word);
	TestTrue(FString::Printf(TEXT("a word closed but on the face, facing as it should (%d triangles, %d vertices, %d edges open)"), Raised2.Triangles, Raised2.Vertices, Raised2.Open),
		Raised2.bClosed && Raised2.bFacing && Raised2.Triangles > 500);
	TestTrue(TEXT("a unit deep, within its cell's box"), FMath::IsNearlyEqual(Raised2.Bounds.Max.Y, 1.0f) && Raised2.Bounds.Min.Y == 0.0f && Raised2.Bounds.Max.X <= 256.0f
		&& Raised2.Bounds.Min.X >= -256.0f && Raised2.Bounds.Max.Z <= 64.0f && Raised2.Bounds.Min.Z >= -64.0f);
	AddInfo(FString::Printf(TEXT("Boulangerie raised: %d vertices, %d triangles"), Raised2.Vertices, Raised2.Triangles));
	return true;
}

#if WITH_EDITOR
	FDreamCityRaisedWord RaisedWord(const TCHAR* Text, const float BevelEm = 0.02f)
	{
		FDreamCityRaisedWord Word;
		Word.Text = Text;
		Word.Font = DreamCity::Lettering::DefaultFont();
		Word.BevelEm = BevelEm;
		Word.Steps = 2;
		Word.BevelDepth = 0.25f;
		return Word;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedKeptTest, "DreamCity.Signs.Raised.ACitysRaisedWordsAreMadeOnceBesideItAndAgainOnlyWhenTheyChange",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedKeptTest::RunTest(const FString& Parameters)
{
	const FString Path = TEXT("/Temp/DreamCityRaised/City_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*Path), *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
	const TStrongObjectPtr<UDreamCityData> Held(Data);

	// Two words, each made into a mesh beside the city, named for what it is made from: its triangles the word's, raised.
	TArray<FDreamCityRaisedWord> Words = { RaisedWord(TEXT("Boulangerie")), RaisedWord(TEXT("Cafe")) };
	TestEqual(TEXT("both made"), DreamCity::Project::KeepRaisedWords(*Data, Words, {}, DreamCity::SignLettersMaterial), 2);
	bool bBeside = true;
	for (const FDreamCityRaisedWord& Word : Words)
	{
		bBeside &= Word.Mesh == DreamCity::Raised::MeshPathOf(Path, DreamCity::Raised::Fingerprint(Word, nullptr));
		const UStaticMesh* Mesh = FindObject<UStaticMesh>(nullptr, *(Word.Mesh + TEXT(".") + FPackageName::GetShortName(Word.Mesh)));
		FDreamCitySurfaceMesh Made;
		DreamCity::Raised::MakeWord(Word.Text, Word.Font, Word.bUpright, nullptr, DreamCity::Raised::LookOf(Word), Made);
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		bBeside &= Description && Description->Triangles().Num() == Made.Indices.Num() / 3 && Mesh->GetOutermost()->IsDirty() && !Mesh->GetNaniteSettings().bEnabled
			&& Mesh->GetStaticMaterials().Num() == 1;
	}
	TestTrue(TEXT("each a mesh beside the city, named for what it is made from, of the word's triangles"), bBeside && Words[0].Mesh != Words[1].Mesh);

	// The same again: as they are. One of another look: made again, under another name.
	const FString Before = Words[0].Mesh;
	TestEqual(TEXT("the same words, none made again"), DreamCity::Project::KeepRaisedWords(*Data, Words, {}, DreamCity::SignLettersMaterial), 0);
	TestEqual(TEXT("and named as they were"), Words[0].Mesh, Before);
	Words[0].BevelEm = 0.03f;
	TestEqual(TEXT("a word of another bevel, made again"), DreamCity::Project::KeepRaisedWords(*Data, Words, {}, DreamCity::SignLettersMaterial), 1);
	TestTrue(TEXT("under another name"), Words[0].Mesh != Before && !Words[0].Mesh.IsEmpty());
	TestTrue(TEXT("found by what it writes and how"), DreamCity::Raised::Find(Words, TEXT("Cafe"), DreamCity::Lettering::DefaultFont(), false, DreamCity::Raised::FLook()) == &Words[1]
		&& !DreamCity::Raised::Find(Words, TEXT("Cafe"), DreamCity::Lettering::DefaultFont(), true, DreamCity::Raised::FLook()));

	// An asset of no package of its own: none.
	const TStrongObjectPtr<UDreamCityData> Loose(NewObject<UDreamCityData>());
	TArray<FDreamCityRaisedWord> LooseWords = { RaisedWord(TEXT("Cafe")) };
	TestTrue(TEXT("an asset in no package of its own, none"), DreamCity::Project::KeepRaisedWords(*Loose, LooseWords, {}, DreamCity::SignLettersMaterial) == 0 && LooseWords[0].Mesh.IsEmpty());
	return true;
}
#endif
}

#endif // WITH_DEV_AUTOMATION_TESTS
