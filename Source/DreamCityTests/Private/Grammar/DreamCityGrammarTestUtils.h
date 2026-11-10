// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityLot.h"

class FAutomationTestBase;
class UStaticMesh;

// What the grammar tests share: lots and kits built in code, compiling a source and expanding it, comparing two
// expansions to the bit, and goldens under Tests/Grammar.

namespace DreamCityTests::Grammar
{
	/** Tests/Grammar under the plugin. */
	FString GrammarDirectory();

	/** Reads Tests/Grammar/<FileName>. */
	bool LoadSource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource);

	/** Compiles Source and takes the grammar named Grammar; any error fails the test with the diagnostics. */
	bool CompileGrammar(FAutomationTestBase& Test, const FString& Source, FName Grammar, FDreamCityGrammarIR& OutGrammar, const FDreamCityKit* Kit = nullptr);

	/** The test city's seed root for a seed. */
	uint64 CityRoot(int64 Seed = 1337);

	/**
	 * A lot named Name (its identity is derived from the name), its footprint counter-clockwise from the start of its
	 * front anchor edge, one category per edge, and lot.height. Front edges get a road neighbour each.
	 */
	FDreamCityLot MakeLot(const FString& Name, const TArray<FVector2D>& Polygon, const TArray<EDreamCityEdgeCategory>& Categories, double Height, int64 Seed = 1337);

	/** A Width x Depth rectangle whose front edge starts at Origin and runs along Angle degrees; the categories go
	 *  front, right side, back, left side unless given. */
	FDreamCityLot MakeRectLot(const FString& Name, const FVector2D& Origin, double AngleDegrees, double Width, double Depth, double Height,
		const TArray<EDreamCityEdgeCategory>& Categories = {}, int64 Seed = 1337);

	/** The kit Kyoto.dcg is written against. */
	FDreamCityKit KyotoKit();

	/** The kit NY_Tower.dcg is written against. */
	FDreamCityKit NyKit();

	struct FNamedLot
	{
		FString Name;
		FDreamCityLot Lot;
	};

	/** Hand-made lots for Kyoto: a narrow one (flat roof), a standard one turned 30 degrees whose storeys leave a gap,
	 *  and a corner lot with two fronts. */
	TArray<FNamedLot> KyotoLots();

	/** Hand-made lots for NY_Tower: a block turned -15 degrees and a corner trapezoid with two fronts. */
	TArray<FNamedLot> NyLots();

	/** Expands with paths and scopes recorded, and the test city's seed root. */
	FDreamCityGrammarOutput ExpandForTest(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, int64 Seed = 1337);

	/**
	 * A box of a static mesh with a source to read, made in memory and kept until this is gone: Size, its minimum corner at
	 * the origin, one material slot, "Face", its triangles wound as the engine winds a mesh's. Each face has its own
	 * corners, with the face's normal; a tangent along X (along Y for the ends), its binormal's sign -1 on the bottom and 1
	 * elsewhere; a texture coordinate that is a hundredth of its position along X and a thirtieth of its position along Y;
	 * a second, its height over 20 and its position along X over 100; and a vertex colour, linear, its position over Size
	 * and opaque. The mesh keeps them as they are: it is built without computing normals or tangents.
	 */
	class FTestBoxMesh
	{
	public:
		FTestBoxMesh();
		~FTestBoxMesh();

		FTestBoxMesh(const FTestBoxMesh&) = delete;
		FTestBoxMesh& operator=(const FTestBoxMesh&) = delete;

		bool IsValid() const
		{
			return Mesh != nullptr;
		}

		/** The path a piece names the mesh by. */
		FString Path() const;

		/** Commits its source again, as an edit of the mesh would: what it is made of then is another. */
		void Commit() const;

		static FVector Size()
		{
			return FVector(100.0, 30.0, 20.0);
		}

	private:
		UStaticMesh* Mesh = nullptr;
	};

	/** A curve that runs 4 m along X and then turns 60 degrees towards its right for 4 m more, its stations a centimetre
	 *  to the centimetre. */
	FDreamCityDeformCurve BentCurve();

	/** Whether two points are within Tolerance of each other, cm. */
	bool AreNear(const FVector& A, const FVector& B, double Tolerance = 1e-3);

	/** Every instance, polygon, roof line and diagnostic equal to the bit, in the same order. */
	bool AreBitIdentical(const FDreamCityGrammarOutput& A, const FDreamCityGrammarOutput& B, FString& OutDifference);

	bool HasDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, int32 Line = 0, int32 Column = 0);

	FString DescribeDiagnostics(const TArray<FDreamCityDiagnostic>& Diagnostics);

	/** The output as golden JSON: one record per line, numbers to a tenth of a millimetre. */
	FString ToGoldenJson(const FString& Grammar, const FString& Lot, const FDreamCityGrammarOutput& Output);

	/**
	 * Compares Json with Tests/Grammar/<Name>.json, numbers within Tolerance and diagnostic messages ignored. A missing
	 * or different golden writes <Name>.json.actual next to it and fails: review it and rename it over the golden if
	 * it is right. A stale .actual is removed once the result matches again.
	 */
	bool CheckGolden(FAutomationTestBase& Test, const FString& Name, const FString& Json, double Tolerance);
}
