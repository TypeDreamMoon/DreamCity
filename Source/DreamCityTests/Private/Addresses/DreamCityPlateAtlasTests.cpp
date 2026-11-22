// Copyright DreamMoon. All Rights Reserved.

// Door plates written from an atlas of their characters (Grammar.md, Door plates): each character a city's plates write
// drawn once, in the default face, in a cell of its own; a plate along a line a quad of each of its characters' cells, side by
// side; a plate with a character the atlas has no room for, or a city with no atlas, as triangles. None of it in the atlas
// of words. Baked beside the city, and grown again as the bake wrote it.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityBuildings.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Engine/Texture2D.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlateAtlasTests
{
	using namespace DreamCityTests::Addresses;
	using namespace DreamCity::Words;

	/** The fixture's plated street, each door's plate as Plate writes it. */
	DreamCityTests::FFileTable PlatedFiles(const TCHAR* Plate)
	{
		return Files(*FString::Printf(TEXT("Odd = Left; Step = 10m; Plate = \"%s\";"), Plate), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Plated"));
	}

	/** What each lot's plates write along a line (DreamCity::PlateTextsOf). */
	TArray<TArray<TPair<FString, FString>>> TextsOf(const FNumbered& Numbered, const TConstArrayView<FDreamCityDoorPlate> Plates)
	{
		TArray<TArray<TPair<FString, FString>>> Out;
		const FDreamCityLayout& Layout = Numbered.Built.Layout;
		for (int32 Index = 0; Index < Layout.Lots.Num() && Index < Numbered.Built.Buildings.Num(); ++Index)
		{
			DreamCity::PlateTextsOf(Numbered.Built.Buildings[Index].Points, Plates, Out.AddDefaulted_GetRef());
		}
		return Out;
	}

	/** Text's characters but its spaces: a quad each. */
	TArray<FString> InkedOf(const FString& Text)
	{
		return DreamCity::Lettering::CharactersIn(Text.TrimStartAndEnd()).FilterByPredicate([](const FString& Character) { return !FChar::IsWhitespace(Character[0]); });
	}

	/** The quads among Letters drawn in Material from an atlas, and the triangles. */
	FIntPoint QuadsAndTriangles(const TConstArrayView<FDreamCityLetters> Letters, const FString& Material)
	{
		FIntPoint Out(0, 0);
		for (const FDreamCityLetters& Each : Letters)
		{
			(Each.Cell.IsSet() && Each.Material == Material ? Out.X : Out.Y) += 1;
		}
		return Out;
	}

	/** Every lot's letters, its plates written as Plates says. */
	TArray<TArray<FDreamCityLetters>> LettersOf(const FNumbered& Numbered, const DreamCity::FDreamCityPlates& Plates)
	{
		TArray<TArray<FDreamCityLetters>> Out;
		const FDreamCityLayout& Layout = Numbered.Built.Layout;
		for (int32 Index = 0; Index < Layout.Lots.Num() && Index < Numbered.Built.Buildings.Num(); ++Index)
		{
			Out.Add(DreamCity::LetterSigns(Layout.Lots[Index], Numbered.Built.Buildings[Index].Points, {}, {}, nullptr, {}, {}, DreamCity::FDreamCitySignStyle(), Plates));
		}
		return Out;
	}

	/** Seventy characters of no plate's numbers, each once. */
	FString Seventy()
	{
		FString Out;
		for (int32 Index = 0; Index < 70; ++Index)
		{
			Out.AppendChar(static_cast<TCHAR>(0x4E00 + Index));
		}
		return Out;
	}
}

namespace DreamCityPlateAtlasTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlateGlyphsTest, "DreamCity.Addresses.Plates.APlateIsWrittenACharacterAtATimeFromItsCitysAtlasOfPlates",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlateGlyphsTest::RunTest(const FString& Parameters)
{
	const FNumbered Written = Build(*this, PlatedFiles(TEXT("No. {n}")));
	if (Written.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Written.Built.Layout;
	const TArray<FDreamCityDoorPlate> Plates = DreamCity::Addresses::PlatesOf(Layout.Connections, Layout.Addresses, Layout.NamedStreets);
	const TArray<TArray<TPair<FString, FString>>> Texts = TextsOf(Written, Plates);
	TSet<FString> Wanted;
	int32 Inked = 0;
	int32 Written1 = 0;
	for (const TArray<TPair<FString, FString>>& Lot : Texts)
	{
		for (const TPair<FString, FString>& Text : Lot)
		{
			Wanted.Append(DreamCity::Lettering::CharactersIn(Text.Key.TrimStartAndEnd()));
			Inked += InkedOf(Text.Key).Num();
			Written1 += Text.Key.Contains(TEXT("1")) ? 1 : 0;
		}
	}
	if (!TestTrue(FString::Printf(TEXT("plates to write (%d characters)"), Inked), Inked > 20 && Wanted.Contains(TEXT(" "))))
	{
		return false;
	}

	// Its atlas of plates: those characters, each once, sorted; each but the space a cell of its own on the grid, as high as
	// holds them, in steps of two.
	const FPlateAtlas& Laid = Written.Built.Plates;
	TArray<FString> Sorted = Wanted.Array();
	Sorted.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
	TArray<FString> Characters;
	TSet<FVector2f> Origins;
	int32 Cells = 0;
	bool bSquare = true;
	for (const FDreamCityPlateGlyph& Glyph : Laid.Glyphs)
	{
		Characters.Add(Glyph.Character);
		const bool bSpace = FChar::IsWhitespace(Glyph.Character[0]);
		bSquare &= bSpace ? Glyph.Size == FVector2f::ZeroVector
			: Glyph.Size == FVector2f(static_cast<float>(PlateCell) / Laid.Width, static_cast<float>(PlateCell) / Laid.Height) && Glyph.Advance > 0.0f && Glyph.Em > 0.0f;
		if (!bSpace)
		{
			++Cells;
			Origins.Add(Glyph.Origin);
		}
	}
	TestEqual(TEXT("each of its plates' characters once, sorted"), Characters, Sorted);
	TestTrue(FString::Printf(TEXT("each a cell of its own, the space none (%d cells, %d by %d)"), Cells, Laid.Width, Laid.Height), bSquare && Origins.Num() == Cells
		&& Laid.Width == PlateWidth && FMath::IsPowerOfTwo(Laid.Height) && Laid.Height >= FMath::DivideAndRoundUp(Cells, PlateWidth / PlateCell) * PlateCell && Laid.Left.IsEmpty());
	TestEqual(TEXT("drawn in their material, which reads an atlas"), Written.Built.PlateMaterials, TArray<FString>({ DreamCity::SignLettersMaterial }));
	TestFalse(TEXT("and none of them a word of the atlas of words"), Written.Built.Words.Cells.ContainsByPredicate([&Plates](const FDreamCityWordCell& Cell)
	{
		return Plates.ContainsByPredicate([&Cell](const FDreamCityDoorPlate& Plate) { return Plate.Text == Cell.Text; });
	}));

	// Written from it in the city's own child of their material: a quad of each character's cell but the space's, each corner
	// in its cell, in the order the plate writes them.
	const TArray<FDreamCityWordMaterial> Children = PlateMaterialsOf(TEXT("/Temp/DreamCityPlates/Numbered"), Written.Built.PlateMaterials);
	if (!TestTrue(TEXT("a child of the material beside the city"), Children.Num() == 1 && Children[0].Words == TEXT("/Temp/DreamCityPlates/Numbered_Plates_MI_NeonWhite")))
	{
		return false;
	}
	const TArray<TArray<FDreamCityLetters>> FromAtlas = LettersOf(Written, DreamCity::FDreamCityPlates{ Plates, Laid.Glyphs, Children });
	int32 Quads = 0;
	int32 Triangles = 0;
	int32 Corners = 0;
	int32 InCell = 0;
	int32 InOrder = 0;
	int32 Alone = 0;
	for (int32 Index = 0; Index < FromAtlas.Num(); ++Index)
	{
		const FIntPoint Counted = QuadsAndTriangles(FromAtlas[Index], Children[0].Words);
		Quads += Counted.X;
		Triangles += Counted.Y;
		for (const FDreamCityLetters& Glyph : FromAtlas[Index])
		{
			for (const FVector2D& UV : Glyph.UVs)
			{
				++Corners;
				InCell += UV.X >= -0.001 && UV.X <= 100.001 && UV.Y >= -0.001 && UV.Y <= 100.001 ? 1 : 0;
			}
		}
		// A lot of one plate: its quads its characters' cells, in order.
		if (Texts[Index].Num() == 1)
		{
			++Alone;
			const TArray<FString> Inks = InkedOf(Texts[Index][0].Key);
			bool bSame = Inks.Num() == FromAtlas[Index].Num();
			for (int32 Glyph = 0; bSame && Glyph < Inks.Num(); ++Glyph)
			{
				const FDreamCityPlateGlyph* Cell = FindGlyph(Laid.Glyphs, Inks[Glyph]);
				bSame = Cell && FromAtlas[Index][Glyph].Cell.GetValue() == FVector4f(Cell->Origin.X, Cell->Origin.Y, Cell->Size.X, Cell->Size.Y);
			}
			InOrder += bSame ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a quad a character (%d of %d), none as triangles (%d)"), Quads, Inked, Triangles), Quads == Inked && Triangles == 0);
	TestTrue(FString::Printf(TEXT("each corner in its cell (%d of %d)"), InCell, Corners), Corners == Quads * 6 && InCell == Corners);
	TestTrue(FString::Printf(TEXT("each plate's characters in order (%d of %d lots of one plate)"), InOrder, Alone), Alone > 0 && InOrder == Alone);

	// With no atlas, or no child of its material: as triangles, each plate one.
	const auto Plain = [this, &Written, &Texts](const TCHAR* What, const DreamCity::FDreamCityPlates& Given)
	{
		int32 Lettered = 0;
		int32 Plated = 0;
		int32 Celled = 0;
		const TArray<TArray<FDreamCityLetters>> Letters = LettersOf(Written, Given);
		for (int32 Index = 0; Index < Letters.Num(); ++Index)
		{
			Lettered += Letters[Index].Num();
			Plated += Texts[Index].Num();
			Celled += Letters[Index].FilterByPredicate([](const FDreamCityLetters& Each) { return Each.Cell.IsSet(); }).Num();
		}
		TestTrue(FString::Printf(TEXT("%s: as triangles, a plate one (%d of %d, %d quads)"), What, Lettered, Plated, Celled), Lettered == Plated && Celled == 0);
	};
	Plain(TEXT("no atlas"), DreamCity::FDreamCityPlates{ Plates });
	Plain(TEXT("no child of its material"), DreamCity::FDreamCityPlates{ Plates, Laid.Glyphs, {} });

	// A character it has no glyph for: the plates with it as triangles, the rest from the atlas still.
	const TArray<FDreamCityPlateGlyph> NoOne = Laid.Glyphs.FilterByPredicate([](const FDreamCityPlateGlyph& Glyph) { return Glyph.Character != TEXT("1"); });
	FIntPoint Without(0, 0);
	for (const TArray<FDreamCityLetters>& Lot : LettersOf(Written, DreamCity::FDreamCityPlates{ Plates, NoOne, Children }))
	{
		Without += QuadsAndTriangles(Lot, Children[0].Words);
	}
	int32 InkedWithout = 0;
	for (const TArray<TPair<FString, FString>>& Lot : Texts)
	{
		for (const TPair<FString, FString>& Text : Lot)
		{
			InkedWithout += Text.Key.Contains(TEXT("1")) ? 0 : InkedOf(Text.Key).Num();
		}
	}
	TestTrue(FString::Printf(TEXT("a plate with a character the atlas lacks as triangles (%d of %d), the rest quads (%d of %d)"), Without.Y, Written1, Without.X, InkedWithout),
		Written1 > 0 && Without.Y == Written1 && Without.X == InkedWithout);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlateRoomTest, "DreamCity.Addresses.Plates.AnAtlasOfPlatesHoldsSixtyFourCharactersAndSaysTheRest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlateRoomTest::RunTest(const FString& Parameters)
{
	// Seventy characters of no number, and a number with a space: the digits first, then the first sixty-one of the seventy,
	// as high as the atlas grows; the last nine left, in order.
	const FString Many = Seventy();
	const FPlateAtlas Laid = LayPlates({ Many, TEXT(" 12 3 ") });
	const TArray<FDreamCityPlateGlyph> Celled = Laid.Glyphs.FilterByPredicate([](const FDreamCityPlateGlyph& Glyph) { return Glyph.Size.X > 0.0f; });
	TArray<FString> Last;
	for (int32 Index = 61; Index < 70; ++Index)
	{
		Last.Add(Many.Mid(Index, 1));
	}
	TestTrue(FString::Printf(TEXT("sixty-four cells (%d), %d by %d"), Celled.Num(), Laid.Width, Laid.Height), Celled.Num() == MostPlateGlyphs && Laid.Width == PlateWidth
		&& Laid.Height == MostPlateHeight);
	TestTrue(TEXT("the digits among them, the space with no cell"), FindGlyph(Laid.Glyphs, TEXT("1")) && FindGlyph(Laid.Glyphs, TEXT("1"))->Size.X > 0.0f
		&& FindGlyph(Laid.Glyphs, TEXT(" ")) && FindGlyph(Laid.Glyphs, TEXT(" "))->Size.X == 0.0f);
	TestEqual(TEXT("the last nine left, in order"), Laid.Left, Last);
	TestTrue(TEXT("whatever order they come in"), PlateFingerprint(LayPlates({ TEXT("3 21"), Many }).Glyphs) == PlateFingerprint(Laid.Glyphs)
		&& PlateFingerprint(LayPlates({ TEXT("12 4") }).Glyphs) != PlateFingerprint(LayPlates({ TEXT("12 3") }).Glyphs));

	// A plate of the digits: a quad each, side by side, left to right, on the face; one of a character left, none.
	TArray<FPlateQuad> Quads;
	const FVector2D Face(40.0, 20.0);
	const bool bLaid = PlateQuads(TEXT(" 12 3 "), Laid.Glyphs, Face, Quads);
	const double Em = DreamCity::Lettering::SignEm(false, 4, FindGlyph(Laid.Glyphs, TEXT("1"))->Advance + FindGlyph(Laid.Glyphs, TEXT("2"))->Advance
		+ FindGlyph(Laid.Glyphs, TEXT(" "))->Advance + FindGlyph(Laid.Glyphs, TEXT("3"))->Advance, Face.X, Face.Y);
	TestTrue(TEXT("a quad of each digit"), bLaid && Quads.Num() == 3 && Quads[0].Glyph->Character == TEXT("1") && Quads[1].Glyph->Character == TEXT("2")
		&& Quads[2].Glyph->Character == TEXT("3"));
	if (Quads.Num() == 3)
	{
		TestTrue(TEXT("side by side, the space between the last two"), Quads[0].Middle.X < Quads[1].Middle.X && Quads[1].Middle.X < Quads[2].Middle.X
			&& Quads[2].Middle.X - Quads[1].Middle.X > Quads[1].Middle.X - Quads[0].Middle.X);
		TestTrue(TEXT("at the em the face writes the line at"), FMath::IsNearlyEqual(Quads[0].Scale * Quads[0].Glyph->Em, Em, 1.0e-6));
		bool bOnFace = true;
		for (const FPlateQuad& Quad : Quads)
		{
			bOnFace &= Quad.Low.X >= -Face.X * 0.5 && Quad.High.X <= Face.X * 0.5 && Quad.Low.Y >= -Face.Y * 0.5 && Quad.High.Y <= Face.Y * 0.5;
			const FVector2f Middle = PlateLocalAt(Quad, Quad.Middle);
			bOnFace &= FMath::IsNearlyEqual(Middle.X, 0.5f) && FMath::IsNearlyEqual(Middle.Y, 0.5f);
		}
		TestTrue(TEXT("cut to the face, each middle its cell's"), bOnFace);
	}
	TestFalse(TEXT("one with a character left, none"), PlateQuads(TEXT("1") + Last[0], Laid.Glyphs, Face, Quads));

	// Drawn: a digit's glyph inside its cell -- its stroke's middle well inside its edge, which is 128 -- its corners clear.
	FPlateAtlas Drawn = Laid;
	Draw(Drawn);
	const FDreamCityPlateGlyph& One = *FindGlyph(Drawn.Glyphs, TEXT("1"));
	const FIntPoint Corner(FMath::RoundToInt32(One.Origin.X * Drawn.Width), FMath::RoundToInt32(One.Origin.Y * Drawn.Height));
	uint8 Most = 0;
	for (int32 Y = 0; Y < PlateCell; ++Y)
	{
		for (int32 X = 0; X < PlateCell; ++X)
		{
			Most = FMath::Max(Most, Drawn.Texels[(Corner.Y + Y) * Drawn.Width + Corner.X + X]);
		}
	}
	TestTrue(FString::Printf(TEXT("a digit drawn in its cell (%d), its corner clear"), Most), Drawn.Texels.Num() == Drawn.Width * Drawn.Height && Most > 160
		&& Drawn.Texels[Corner.Y * Drawn.Width + Corner.X] == 0);

	// A city whose plates write more: said, once, at its Names; its plates as triangles.
	const FNumbered Crowded = Build(*this, PlatedFiles(*(Many + TEXT("{n}"))));
	const FDreamCityDiagnostic* Said = Crowded.Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::PlatesLeft; });
	TestTrue(TEXT("the characters left said, once, how many"), Said && Said->Severity == EDreamCityDiagnosticSeverity::Warning && Said->Count == Crowded.Built.Plates.Left.Num()
		&& Said->Count > 0 && Crowded.Built.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::PlatesLeft; }).Num() == 1);
	const FDreamCityLayout& Layout = Crowded.Built.Layout;
	const TArray<FDreamCityDoorPlate> Plates = DreamCity::Addresses::PlatesOf(Layout.Connections, Layout.Addresses, Layout.NamedStreets);
	const TArray<FDreamCityWordMaterial> Children = PlateMaterialsOf(TEXT("/Temp/DreamCityPlates/Crowded"), Crowded.Built.PlateMaterials);
	FIntPoint Counted(0, 0);
	for (const TArray<FDreamCityLetters>& Lot : LettersOf(Crowded, DreamCity::FDreamCityPlates{ Plates, Crowded.Built.Plates.Glyphs, Children }))
	{
		Counted += QuadsAndTriangles(Lot, Children.IsEmpty() ? FString() : Children[0].Words);
	}
	TestTrue(FString::Printf(TEXT("each plate as triangles (%d), none of quads (%d)"), Counted.Y, Counted.X), Counted.Y > 0 && Counted.X == 0);
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlateBakedTest, "DreamCity.Addresses.Plates.ACitysAtlasOfPlatesIsKeptBesideItAndItsPlatesGrowAsTheBakeWroteThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlateBakedTest::RunTest(const FString& Parameters)
{
	const FNumbered Written = Build(*this, PlatedFiles(TEXT("No. {n}")));
	if (Written.City.HasErrors())
	{
		return false;
	}
	const FString Path = TEXT("/Temp/DreamCityPlates/Numbered_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*Path), *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
	const TStrongObjectPtr<UDreamCityData> Held(Data);
	DreamCity::Project::Bake(Written.City, Written.Built, *Data, [](const FString&) { return false; });

	// Its atlas of plates beside it, as its plates' characters lay out, one channel of distance; its own child of their
	// material beside it too, reading it.
	const FPlateAtlas& Laid = Written.Built.Plates;
	UTexture2D* Atlas = Data->PlateAtlas.Get();
	if (!TestTrue(TEXT("drawn beside the city, as big as its characters laid out"), Atlas && Atlas->GetOutermost()->GetName() == Path + PlatesSuffix
		&& Atlas->Source.GetSizeX() == Laid.Width && Atlas->Source.GetSizeY() == Laid.Height && Atlas->Source.GetFormat() == TSF_G8 && !Atlas->SRGB))
	{
		return false;
	}
	TestTrue(TEXT("with what it is drawn from"), Data->PlateAtlasFingerprint == PlateFingerprint(Laid.Glyphs) && Data->Expansion.PlateGlyphs.Num() == Laid.Glyphs.Num());
	TArray64<uint8> Texels;
	Atlas->Source.GetMipData(Texels, 0);
	FPlateAtlas Drawn = Laid;
	Draw(Drawn);
	TestTrue(TEXT("its texels the characters' distances"), Texels.Num() == Drawn.Texels.Num() && FMemory::Memcmp(Texels.GetData(), Drawn.Texels.GetData(), Texels.Num()) == 0);
	const FString Child = Path + TEXT("_Plates_MI_NeonWhite");
	UMaterialInstanceConstant* Instance = FindObject<UMaterialInstanceConstant>(nullptr, *(Child + TEXT(".") + FPackageName::GetShortName(Child)));
	UTexture* Reads = nullptr;
	TestTrue(TEXT("its own child of their material, reading it"), Data->Expansion.PlateMaterials.Num() == 1 && Data->Expansion.PlateMaterials[0].Words == Child && Instance
		&& Instance->GetTextureParameterValue(FHashedMaterialParameterInfo(AtlasParameter), Reads) && Reads == Atlas);
	const FDreamCitySurfaceMesh* Baked = Data->Surfaces.FindByPredicate([&Child](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == Child; });
	TestTrue(TEXT("its plates drawn in it, each corner with its cell"), Baked && Baked->Positions.Num() > 0 && Baked->ExtraUVChannels == 2 && Baked->ExtraUVs.Num() == Baked->Positions.Num() * 2);

	// Grown again from the asset, lot by lot, gathered as the bake gathers: the bake's, to the bit.
	const auto Grown = [&Data](TArray<FDreamCitySurfaceMesh>& Surfaces)
	{
		const TSharedRef<const FDreamCityExpansion> Expansion = Data->GetExpansionToGrow();
		TArray<FDreamCityInstanceGroup> Instances;
		FDreamCityBuildingTarget Whole(Surfaces, Instances);
		for (const FDreamCityLot& Lot : Data->Lots)
		{
			Whole.Add(DreamCity::GrowBuilding(Lot, *Expansion));
		}
	};
	TArray<FDreamCitySurfaceMesh> Again;
	Grown(Again);
	TestEqual(TEXT("no lot let go of"), Data->Detached.Num(), 0);
	TestTrue(TEXT("grown as the bake wrote it"), DreamCityTests::SameSurfaces(Again, Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Kind == EDreamCitySurfaceKind::Building;
	})));

	// Its atlas gone: its plates triangles, as a city baked before.
	Data->PlateAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/DreamCity/Nowhere/T_Gone.T_Gone")));
	TArray<FDreamCitySurfaceMesh> Gone;
	Grown(Gone);
	TestFalse(TEXT("an atlas gone, no plate of quads"), Gone.ContainsByPredicate([&Child](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == Child; }));
	TestTrue(TEXT("but of triangles"), Gone.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == DreamCity::SignLettersMaterial && Surface.Positions.Num() > 0; }));
	return true;
}
#endif
}

#endif // WITH_DEV_AUTOMATION_TESTS
