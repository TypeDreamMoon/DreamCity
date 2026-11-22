// Copyright DreamMoon. All Rights Reserved.

// Raised signs (City.md, Raised signs): a word's glyphs filled as their font fills them, and the bevel round their front's
// edge -- each shape's rings moved in vertex for vertex, step by step along a quarter round, and a shape whose stroke is too
// thin for the bevel left flat rather than crossed.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityRaised.h"
#include "Engine/StaticMesh.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialInstanceConstant.h"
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
		Front += Mesh.Normals[Index].Equals(FVector3f(0, 1, 0)) && Mesh.Positions[Index].Y == 1.0f && Mesh.Colors[Index] == FColor::White ? 1 : 0;
		Sides += Mesh.Positions[Index].Y == 0.0f && FMath::IsNearlyZero(Mesh.Normals[Index].Y) && Mesh.Colors[Index] == FColor::White ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("its sides and bevel, a quad an edge each (%d triangles)"), Raised.Triangles), Raised.Triangles >= 8 * 2 + 8 * 2 * 2 + 8);
	TestTrue(TEXT("each triangle facing as its corners' normals do"), Raised.bFacing);
	TestTrue(FString::Printf(TEXT("closed but on the face (%d edges open)"), Raised.Open), Raised.bClosed);
	TestTrue(TEXT("a unit deep, as wide and high as the square"), Raised.Bounds.Min.Equals(FVector3f(0, 0, 0)) && Raised.Bounds.Max.Equals(FVector3f(10, 1, 10)));
	TestTrue(FString::Printf(TEXT("its front facing out and its sides' feet facing aside, all white (%d, %d)"), Front, Sides), Front >= 8 && Sides == 16);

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

	/** A grammar of one sign written as Sign says, compiled: its diagnostics' codes, and the sign's terminal. */
	TArray<FString> SignCodes(const TCHAR* Sign, FDreamCityGrammarTerminal* OutTerminal = nullptr)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(FString::Printf(TEXT("grammar G(Kit = \"@dreamcity/kits/Doors\") { Lot -> %s }"), Sign), TEXT("G.dcg"));
		TArray<FString> Codes;
		for (const FDreamCityDiagnostic& Each : Result.Diagnostics)
		{
			Codes.Add(Each.Code);
		}
		for (const FDreamCityGrammarIR& Grammar : Result.Grammars)
		{
			for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
			{
				if (OutTerminal && Rule.Terminal.Kind == EDreamCityTerminalKind::Point)
				{
					*OutTerminal = Rule.Terminal;
				}
			}
		}
		return Codes;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedGrammarTest, "DreamCity.Signs.Raised.ASignSaysHowFarItsLettersStandOutAndACityOrDistrictWhereTheyDo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedGrammarTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	// A sign's letters raised, and their bevel: in the grammar as written; a quarter of how far they stand, in two steps, unless
	// it says.
	FDreamCityGrammarTerminal Terminal;
	TestTrue(TEXT("Raised and Bevel read"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 4cm, Bevel = (1cm, 3))"), &Terminal).IsEmpty());
	TestTrue(TEXT("as written"), Terminal.Raised == 4.0f && Terminal.Bevel == 1.0f && Terminal.BevelSteps == 3);
	TestTrue(TEXT("Raised alone"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 50mm)"), &Terminal).IsEmpty() && Terminal.Raised == 5.0f && Terminal.Bevel < 0.0f
		&& Terminal.BevelSteps == 2);
	TestTrue(TEXT("a sign of neither, flat"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm))"), &Terminal).IsEmpty() && Terminal.Raised == 0.0f);

	// What is wrong of them, said.
	TestTrue(TEXT("Raised on a point that writes no words"), SignCodes(TEXT("point(\"door\", Raised = 4cm)")).Contains(RaisedNotOnSign));
	TestTrue(TEXT("a Bevel with no Raised"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Bevel = 1cm)")).Contains(RaisedNotOnSign));
	TestTrue(TEXT("Raised too far"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 40cm)")).Contains(RaisedOutOfRange));
	TestTrue(TEXT("Raised no length"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 4)")).Contains(RaisedOutOfRange));
	TestTrue(TEXT("a Bevel of too many steps"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 4cm, Bevel = (1cm, 5))")).Contains(RaisedOutOfRange));
	TestTrue(TEXT("a Bevel wider than the letters stand"), SignCodes(TEXT("point(\"sign\", Size = (3m, 60cm), Raised = 4cm, Bevel = 5cm)")).Contains(BevelTooDeep));

	// Where a lot raises its signs: at Showcase, whatever is said; else as its district says, else as the city does.
	FDreamCityLot Lot;
	Lot.District = FDreamCityId(EDreamCityIdKind::City, 42);
	FDreamCitySignWords City;
	City.bRaisedSaid = true;
	City.bRaised = true;
	FDreamCitySignWords District;
	District.District = Lot.District;
	TestFalse(TEXT("nothing said, none"), DreamCity::RaisesSigns({}, Lot));
	TestTrue(TEXT("the city's"), DreamCity::RaisesSigns({ City }, Lot));
	TestTrue(TEXT("a district saying nothing, the city's"), DreamCity::RaisesSigns({ City, District }, Lot));
	District.bRaisedSaid = true;
	TestFalse(TEXT("a district saying not, none"), DreamCity::RaisesSigns({ City, District }, Lot));
	Lot.Values.Add(DreamCity::LotValues::Advertising, 3.0);
	TestTrue(TEXT("at Showcase, whatever is said"), DreamCity::RaisesSigns({ City, District }, Lot));
	Lot.Values.Add(DreamCity::LotValues::Advertising, 2.0);
	TestFalse(TEXT("at General, as said"), DreamCity::RaisesSigns({ City, District }, Lot));

	// A city saying so: its sign words say it; one that does not says nothing, as a city made before; a wrong value, said.
	const DreamCityTests::Addresses::FNumbered Says = DreamCityTests::Addresses::Build(*this, DreamCityTests::Addresses::Files(TEXT(""), TEXT(""),
		TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Doors"), TEXT("Names = Plain;"), TEXT("RaisedSigns = true;")));
	const TArray<FDreamCitySignWords> Raised = DreamCity::Project::SignWordsOf(Says.City, Says.Built.Layout);
	TestTrue(TEXT("a city raising its signs says so"), Raised.Num() == 1 && Raised[0].bRaisedSaid && Raised[0].bRaised && !Raised[0].District.IsValid());
	const DreamCityTests::Addresses::FNumbered Plain = DreamCityTests::Addresses::Build(*this, DreamCityTests::Addresses::Files(TEXT("")));
	TestTrue(TEXT("one that does not says nothing"), DreamCity::Project::SignWordsOf(Plain.City, Plain.Built.Layout).IsEmpty());
	const FDreamCityCompiledCity Wrong = DreamCity::Project::CompileCity(DreamCityTests::Addresses::CityFile,
		DreamCityTests::SmallSources(DreamCityTests::Addresses::Files(TEXT(""), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Doors"), TEXT("Names = Plain;"),
			TEXT("RaisedSigns = 3;"))));
	TestTrue(TEXT("RaisedSigns of no truth said"), Wrong.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Message.Contains(TEXT("RaisedSigns")); }));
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

	/** A street of shops: a fascia on each front facing it, its letters raised 4 cm, the city's words on them; Says among its own
	 *  properties. */
	const TCHAR* const RaisingCity = TEXT("Cities/Raising.dct");

	DreamCityTests::FFileTable RaisingFiles(const TCHAR* Says)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(RaisingCity, FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Fascia.dcg";

city Raising(Seed = 3)
{
    SignWords = ("Cafe", "Bakery");
    %s
    Boundary = rect(Size = (200m, 80m), Center = (0m, 0m));
    network {
        Main = line((-110m, 0m), (110m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; }
    }
    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 18m .. 22m, MaxDepth = 25m);
        Grammar = Fascia;
    }
}
)DCT"), Says));
		Files.Texts.Add(TEXT("Lib/grammars/Fascia.dcg"), TEXT(R"DCG(grammar Fascia(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front }
    Front -> point("sign", Size = (3m, 60cm), Place = 0.5, Offset = (0, 3m, 5cm), Raised = 4cm)
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Doors.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Doors"
{
    Post { Size = (20cm, 20cm, 100cm); }
}
)DCK"));
		return Files;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedPlacedTest, "DreamCity.Signs.Raised.ARaisedSignStandsItsWordsMeshOnItsFaceNearAsTheBakeAndAGrownLotDo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedPlacedTest::RunTest(const FString& Parameters)
{
	// A city raising its signs: built, its raised words each of a look, no mesh yet.
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(RaisingCity, DreamCityTests::SmallSources(RaisingFiles(TEXT("RaisedSigns = true;"))));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestTrue(FString::Printf(TEXT("its raised words (%d), each of a look, no mesh yet"), Built.RaisedWords.Num()), !Built.RaisedWords.IsEmpty()
		&& !Built.RaisedWords.ContainsByPredicate([](const FDreamCityRaisedWord& Word) { return !Word.Mesh.IsEmpty() || Word.BevelEm <= 0.0f || Word.Steps != 2; }));
	TMap<FDreamCityId, const FDreamCityGrammarPoint*> Signs;
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::SignTag) && Point.Raised > 0.0f)
			{
				Signs.Add(FDreamCityIdBuilder(EDreamCityIdKind::Instance, Point.Instance).Text(TEXT("raised")).Build(), &Point);
			}
		}
	}

	// Baked beside a package: each a mesh there; its signs' letters in groups of their own, drawn near, colliding with nothing,
	// tinted; one on each sign, standing on its face as its quad does, as deep as it is raised.
	const FString Path = TEXT("/Temp/DreamCityRaised/Raising_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*Path), *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
	const TStrongObjectPtr<UDreamCityData> Held(Data);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("each raised word a mesh beside it"), Data->Expansion.RaisedWords.Num() == Built.RaisedWords.Num()
		&& !Data->Expansion.RaisedWords.ContainsByPredicate([&Path](const FDreamCityRaisedWord& Word) { return !Word.Mesh.StartsWith(Path + DreamCity::Raised::MeshInfix); }));
	int32 Raised = 0;
	int32 Placed = 0;
	bool bNear = true;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		if (!Group.Mesh.StartsWith(Path + DreamCity::Raised::MeshInfix))
		{
			bNear &= Group.CullDistance == 0.0f;
			continue;
		}
		bNear &= Group.CullDistance == DreamCity::RaisedNear && Group.Collision == EDreamCityCollision::None && Group.Tints.Num() == Group.Transforms.Num()
			&& Group.Lights.IsEmpty();
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			++Raised;
			const FDreamCityGrammarPoint* const* Sign = Group.Instances.IsValidIndex(Index) ? Signs.Find(Group.Instances[Index]) : nullptr;
			if (!Sign)
			{
				continue;
			}
			const FTransform& At = Group.Transforms[Index];
			const FVector Forward = (*Sign)->Transform.GetUnitAxis(EAxis::X);
			Placed += At.GetLocation().Equals((*Sign)->Transform.GetLocation(), 0.01) && At.GetUnitAxis(EAxis::Y).Equals(Forward, 1e-4)
				&& FMath::IsNearlyZero(At.GetUnitAxis(EAxis::X).Z, 1e-4) && FMath::IsNearlyEqual(At.GetScale3D().Y, 4.0, 1e-4) && At.GetScale3D().X > 0.0
				&& FMath::IsNearlyEqual(At.GetScale3D().X, At.GetScale3D().Z, 1e-6) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a raised word on each raised sign (%d of %d)"), Raised, Signs.Num()), Raised == Signs.Num() && Raised > 0);
	TestTrue(FString::Printf(TEXT("each on its sign's face, as deep as it is raised (%d of %d)"), Placed, Raised), Placed == Raised);
	TestTrue(TEXT("drawn near, colliding with nothing, tinted, no window's light; every other group at any distance"), bNear);

	// Its raised signs' quads drawn only far, in the city's own child of their material that says so, as near as the letters
	// stand.
	const FDreamCityWordMaterial* Far = Data->Expansion.WordMaterials.FindByPredicate([](const FDreamCityWordMaterial& Each) { return Each.bNear; });
	const UMaterialInstanceConstant* FarChild = Far ? FindObject<UMaterialInstanceConstant>(nullptr, *(Far->Words + TEXT(".") + FPackageName::GetShortName(Far->Words))) : nullptr;
	float Near = 0.0f;
	TestTrue(TEXT("a child of their material drawing only far, as near as the letters stand"), Far && Far->Words.EndsWith(TEXT("_Near")) && FarChild
		&& FarChild->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearParameter), Near, /*bOveriddenOnly=*/true) && Near == DreamCity::RaisedNear);
	TestTrue(TEXT("their quads drawn in it"), Far && Data->Surfaces.ContainsByPredicate([Far](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Material == Far->Words && Surface.ExtraUVChannels == 2 && Surface.Positions.Num() > 0;
	}));

	// Grown again from the asset, lot by lot: the bake's, to the bit.
	{
		const TSharedRef<const FDreamCityExpansion> Expansion = Data->GetExpansionToGrow();
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Instances;
		FDreamCityBuildingTarget Whole(Surfaces, Instances);
		for (const FDreamCityLot& Lot : Data->Lots)
		{
			Whole.Add(DreamCity::GrowBuilding(Lot, *Expansion));
		}
		TestTrue(TEXT("grown as baked, its raised letters among its pieces"), DreamCityTests::SameGroups(Instances, Data->Instances));
	}

	// A city that does not raise its signs: none, whatever its rules say; and its words drawn at any distance.
	const FDreamCityCompiledCity Flat = DreamCity::Project::CompileCity(RaisingCity, DreamCityTests::SmallSources(RaisingFiles(TEXT(""))));
	const FDreamCityBuiltCity FlatBuilt = DreamCity::Project::BuildCity(Flat);
	TestTrue(TEXT("a city that does not raise its signs has no raised words"), FlatBuilt.RaisedWords.IsEmpty());
	TestFalse(TEXT("nor a material drawing only far"), FlatBuilt.WordMaterials.ContainsByPredicate([](const FDreamCityWordMaterial& Each) { return Each.bNear; }));
	return true;
}

/** The inputs a master's expressions need and are not fed: a game draws a master with any as the default material. */
TArray<FString> UnfedInputsOf(const UMaterial& Master)
{
	TArray<FString> Unfed;
	for (UMaterialExpression* Expression : Master.GetExpressions())
	{
		// Noise reads the world's position and a filter width of its own where it is fed none, though its inputs do not say so.
		if (Cast<UMaterialExpressionNoise>(Expression))
		{
			continue;
		}
		for (int32 Index = 0; Expression && Index < Expression->CountInputs(); ++Index)
		{
			const FExpressionInput* Input = Expression->GetInput(Index);
			if (Input && Expression->IsInputConnectionRequired(Index) && !Input->GetTracedInput().Expression)
			{
				Unfed.Add(FString::Printf(TEXT("%s %s"), *Expression->GetName(), *Expression->GetInputName(Index).ToString()));
			}
		}
	}
	return Unfed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedMaterialsTest, "DreamCity.Signs.Raised.RaisedLettersFadeOutNearTheirCullDistanceAndTheirQuadsIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedMaterialsTest::RunTest(const FString& Parameters)
{
	// The masters the raised letters and their quads are drawn with, and the kit's they share a tint with, each fed all it needs.
	for (const TCHAR* Path : { TEXT("/DreamCity/Materials/M_DreamCityRaised"), TEXT("/DreamCity/Materials/M_DreamCityWords"), TEXT("/DreamCity/Materials/M_Surface"),
			 TEXT("/DreamCity/Materials/M_RoofTiles") })
	{
		const UMaterial* Each = LoadObject<UMaterial>(nullptr, *DreamCity::ObjectPathOf(Path));
		const TArray<FString> Unfed = Each ? UnfedInputsOf(*Each) : TArray<FString>();
		TestTrue(FString::Printf(TEXT("%s, fed all it needs (unfed: %s)"), Path, *FString::Join(Unfed, TEXT(", "))), Each && Unfed.IsEmpty());
	}

	// Raised letters' material: of a master masked, as letters handing over to their quads near their cull distance are;
	// painted and lit in its instance's tint.
	const UMaterialInterface* Raised = LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(DreamCity::RaisedLettersMaterial));
	const UMaterial* Master = Raised ? Raised->GetMaterial() : nullptr;
	float Tint = 0.0f;
	TestTrue(TEXT("raised letters' material, of a masked master"), Master && Master->BlendMode == BLEND_Masked && Master->GetPathName().Contains(TEXT("M_DreamCityRaised")));
	TestTrue(TEXT("lit in its tint"), Raised && Raised->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightTint")), Tint) && Tint == 1.0f);

	// A sign's words' master draws them at any distance unless an instance says how near it draws none.
	const UMaterialInterface* Words = LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(DreamCity::SignLettersMaterial));
	float Near = -1.0f;
	float Fade = -1.0f;
	TestTrue(TEXT("words at any distance unless an instance says"), Words && Words->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearParameter), Near)
		&& Near == 0.0f && Words->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearFadeParameter), Fade) && Fade == DreamCity::RaisedFade);

	// The letters handing over to their quads where their instances are culled, each pixel to one of them: the same distance
	// into the hand-over, dithered the two ways -- the letters kept where the noise is under 1 less it, the quad where over.
	TestTrue(TEXT("handing over where its instances are culled"), Raised && Raised->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearParameter), Near)
		&& Near == DreamCity::RaisedNear && Raised->GetScalarParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::NearFadeParameter), Fade) && Fade == DreamCity::RaisedFade);
	const UMaterialExpressionCustom* Letters = Master ? Cast<UMaterialExpressionCustom>(Master->GetEditorOnlyData()->OpacityMask.Expression) : nullptr;
	const UMaterial* WordsMaster = Words ? Words->GetMaterial() : nullptr;
	const UMaterialExpressionIf* Kept = WordsMaster ? Cast<UMaterialExpressionIf>(WordsMaster->GetEditorOnlyData()->OpacityMask.Expression) : nullptr;
	const UMaterialExpressionCustom* Quad = Kept ? Cast<UMaterialExpressionCustom>(Kept->A.Expression) : nullptr;
	TestTrue(TEXT("each pixel kept by the letters or the quad"), Letters && Quad && Letters->Code.Contains(TEXT("1.5 - Value - InterleavedGradientNoise"))
		&& Quad->Code.Contains(TEXT("Value + InterleavedGradientNoise")) && Quad->Code.Contains(TEXT(") - 0.5;")) && Kept->ConstB == 0.5f);

	// A city's own children: one drawing only far beside the one at any distance, found by it; one only far it has none of
	// falling back on the one at any distance, never on the material.
	FDreamCityWordMaterial Plain;
	Plain.Material = DreamCity::SignLettersMaterial;
	FDreamCityWordMaterial OnlyFar = Plain;
	OnlyFar.bNear = true;
	const TArray<FDreamCityWordMaterial> Children = DreamCity::Words::MaterialsOf(TEXT("/Game/City"), TArray<FDreamCityWordMaterial>({ OnlyFar, Plain }));
	TestTrue(TEXT("one only far beside the one at any distance"), Children.Num() == 2 && !Children[0].bNear && Children[1].bNear
		&& Children[0].Words == TEXT("/Game/City_Words_MI_NeonWhite") && Children[1].Words == TEXT("/Game/City_Words_MI_NeonWhite_Near"));
	TestEqual(TEXT("found by it"), DreamCity::Words::MaterialFor(Children, DreamCity::SignLettersMaterial, -1.0f, true), FString(TEXT("/Game/City_Words_MI_NeonWhite_Near")));
	TestEqual(TEXT("one only far it has none of, the one at any distance"), DreamCity::Words::MaterialFor(TArray<FDreamCityWordMaterial>({ Children[0] }),
		DreamCity::SignLettersMaterial, -1.0f, true), FString(TEXT("/Game/City_Words_MI_NeonWhite")));
	return true;
}
#endif
}

#endif // WITH_DEV_AUTOMATION_TESTS
