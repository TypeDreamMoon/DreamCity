// Copyright DreamMoon. All Rights Reserved.

// The library's cities' words (DreamCity::Words): every word each one's signs and ads write, in its face, along a line or
// upright, has a cell of its atlas of words -- none written as triangles, nothing said -- and how many there are is said.

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWordsTest, "DreamCity.Library.Words.EachCitysWordsHaveRoomInItsAtlas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWordsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Name : { TEXT("Island"), TEXT("Medieval"), TEXT("Night"), TEXT("Wards") })
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(FString::Printf(TEXT("@dreamcity/cities/%s"), Name)));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Name), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 Upright = 0;
		TSet<FString> Faces;
		for (const FDreamCityWordCell& Cell : Built.Words.Cells)
		{
			Upright += Cell.bUpright ? 1 : 0;
			Faces.Add(FPaths::GetCleanFilename(Cell.Font));
		}
		TArray<FString> Named = Faces.Array();
		Named.Sort();
		AddInfo(FString::Printf(TEXT("%s: %d words (%d along a line, %d upright) in %d faces (%s), its atlas %d by %d, %d left"), Name, Built.Words.Cells.Num(),
			Built.Words.Cells.Num() - Upright, Upright, Faces.Num(), *FString::Join(Named, TEXT(", ")), Built.Words.Width, Built.Words.Height, Built.Words.Left.Num()));
		TestTrue(FString::Printf(TEXT("%s: every word with room, nothing said"), Name), Built.Words.Left.IsEmpty()
			&& !Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; }));
	}
	return true;
}

namespace DreamCityLibraryWordsTests
{
	/** What a city's cells' meshes hold, as a bake of its cells would build them (DreamCityCellBake's WriteSurfaces): every
	 *  vertex of a cell a position, a normal and a tangent packed, as many texture coordinates of half floats as its surface
	 *  with the most has, and a colour where any of its surfaces has colours; and how many vertices and texture coordinates. */
	struct FCellBytes
	{
		int64 Vertices = 0;
		int64 VertexBytes = 0;
		int32 Cells = 0;
		int32 MostChannels = 0;
	};

	FCellBytes CellBytes(const UDreamCityData& Data)
	{
		FCellBytes Out;
		for (const FDreamCityCell& Cell : Data.SplitIntoCells(12800.0))
		{
			int32 Channels = 1;
			bool bColours = false;
			int64 Vertices = 0;
			for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
			{
				Channels = FMath::Max(Channels, 1 + (Surface.ExtraUVs.IsEmpty() ? 0 : Surface.ExtraUVChannels));
				bColours |= !Surface.Colors.IsEmpty();
				Vertices += Surface.Positions.Num();
			}
			Out.Vertices += Vertices;
			Out.VertexBytes += Vertices * (12 + 8 + 4 * Channels + (bColours ? 4 : 0));
			Out.MostChannels = FMath::Max(Out.MostChannels, Channels);
			Out.Cells += Cell.Surfaces.IsEmpty() ? 0 : 1;
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWordsCellsTest, "DreamCity.Library.Words.TheIslandsCellsHoldLessWithItsAtlasThanWithItsGlyphs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWordsCellsTest::RunTest(const FString& Parameters)
{
	// The island baked with its atlas of words, and again with none, its words written as triangles: its cells' meshes the
	// fewer bytes with the atlas, though its ads' pictures carry more texture coordinates, and every vertex of a cell with them.
	const FDreamCityCompiledCity Island = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	if (!TestFalse(TEXT("the island compiles"), Island.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Island);
	FDreamCityBuiltCity Glyphs = Built;
	Glyphs.Words = DreamCity::Words::FAtlas();
	const TStrongObjectPtr<UDreamCityData> WithAtlas(NewObject<UDreamCityData>());
	const TStrongObjectPtr<UDreamCityData> WithGlyphs(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Island, Built, *WithAtlas, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); });
	DreamCity::Project::Bake(Island, Glyphs, *WithGlyphs, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); });
	using namespace DreamCityLibraryWordsTests;
	const FCellBytes After = CellBytes(*WithAtlas);
	const FCellBytes Before = CellBytes(*WithGlyphs);
	AddInfo(FString::Printf(TEXT("the island's %d cells of 128 m: with glyphs %lld vertices, %lld bytes of vertices, at most %d texture coordinates; with its atlas %lld vertices, %lld bytes, at most %d"),
		After.Cells, Before.Vertices, Before.VertexBytes, Before.MostChannels, After.Vertices, After.VertexBytes, After.MostChannels));
	TestTrue(TEXT("its cells hold fewer bytes of vertices with its atlas"), After.VertexBytes < Before.VertexBytes);
	return true;
}

#endif
