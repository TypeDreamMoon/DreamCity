// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityGrammarOutput.h"

// A lot's building as a bake makes it, made the one way for everything that makes it: the bake, the Expand Building
// node and the cities grown at run time. The grammar expands the lot; each piece it emits is then placed -- turned into
// its scope's axes, a box where it has no mesh, changed by hand -- and the polygons and pieces gathered by material and
// by mesh. Placing and gathering live here and nowhere else, so a building made at run time is the baked one to the bit.

struct FDreamCityDressedStreet;

/** How the mesh of a placed piece is bent, for the piece that is: what bends it, and the mesh placed in the space that
 *  curve measures (FDreamCityGrammarDeform), as Transform places it in the world, hands included. */
struct FDreamCityPlacedBend
{
	FTransform Straight;
	FDreamCityDeformCurve Curve;
};

/** A kit piece where a bake puts it. */
struct FDreamCityPlacedPiece
{
	/** As the city names it; empty for a slot drawn as the engine's unit cube made the slot's box. */
	FString Mesh;

	FTransform Transform;

	/** H(Instance, scope): what hands change it by. */
	FDreamCityId Instance;

	/** Per material slot of its mesh, the material it is made of; empty or none keeps the mesh's own. A mesh given by
	 *  hand keeps all its own, as does a box standing in for a mesh not there; a slot with no mesh, a box by design, has the
	 *  materials it and its rule give it. */
	TArray<FString> Materials;

	/** Its tint, linear, when its rule tints it. */
	bool bTinted = false;
	FLinearColor Tint = FLinearColor::White;

	/** How grimy it is, 0 to 1 (FDreamCityGrammarInstance::Grime), and how high its origin stands over its ground, cm. */
	float Grime = 0.0f;
	float Rise = 0.0f;

	/** A window's light (FDreamCityGrammarInstance::Light): what its part of its building is for and its randoms; zero for
	 *  anything that is no window. */
	FVector3f Light = FVector3f::ZeroVector;

	/** It is a decal (FDreamCityKitSlot::bDecal), its group drawn with nothing colliding with it and no shadow. */
	bool bDecal = false;

	/** When it is drawn (FDreamCityGrammarInstance::Shown), its group switched by the time of day. */
	EDreamCityShown Shown = EDreamCityShown::Always;
	/** The rounds it is drawn in (FDreamCityGrammarInstance::Rounds), its group switched as the game's round changes. */
	uint8 Rounds = 0;
	/** How it collides, as its slot says (FDreamCityKitSlot::Collision), its group gathered apart where it says. */
	EDreamCityCollision Collision = EDreamCityCollision::Unsaid;

	/** World space: of a piece laid offline where its tiling's edge cuts it, what of it to draw (FDreamCityGrammarInstance::Clip). */
	TArray<FVector> Clip;

	/** Of a piece laid with Fit = Deform where its scope is bent, with a mesh: how the mesh is bent. Null for every other
	 *  piece, which costs a pointer. */
	TSharedPtr<const FDreamCityPlacedBend> Bend;

	/** How near it is drawn, cm -- a raised sign's letters (DreamCity::RaiseSigns) -- its group gathered apart and fading out
	 *  towards it; 0 for any distance. */
	float CullDistance = 0.0f;
};

/** The words written on one sign: triangles, three corners each, wound out, world space, and their flat corners as texture
 *  coordinates, in what they are drawn in -- or, where its city's atlas of words has them (DreamCity::Words), one quad of
 *  two, each corner's texture coordinates where it falls in the word's cell (DreamCity::Words::LocalAt). */
struct FDreamCityLetters
{
	FString Material;
	TArray<FVector> Corners;
	TArray<FVector2D> UVs;
	/** A brand's letters, their colour, sRGB, given their corners for their material to paint and light them in; none for
	 *  others, drawn as their material is. */
	TOptional<FColor> Colour;
	/** A quad of the atlas: the word's cell, its top-left corner and its size as fractions of the atlas, the second and third
	 *  texture coordinates of every corner. */
	TOptional<FVector4f> Cell;
	/** How bold a quad's word is drawn where it is drawn less bold than its material draws words
	 *  (DreamCity::Words::BoldenOf): -1 as its material does. */
	float Bolden = -1.0f;
	/** A raised sign's quad: drawn only farther off than its letters stand up near (DreamCity::RaiseSigns), in its city's own
	 *  child of its material that draws only far (FDreamCityWordMaterial::bNear). */
	bool bNear = false;
};

/** The picture an ad's face shows (DreamCity::Adverts): of the city's adverts tables (FDreamCityExpansion::Adverts) the table,
 *  of its ads the ad, of the ad's versions the one; none where no picture fits the face. */
struct FDreamCityAdPick
{
	int32 Table = INDEX_NONE;
	int32 Ad = INDEX_NONE;
	int32 Version = INDEX_NONE;

	bool IsSet() const
	{
		return Table != INDEX_NONE;
	}
};

/** One ad's face drawn (DreamCity::Adverts::Draw): its picture, two triangles in its atlas's material just in front of the
 *  face, and its brand's words over it. */
struct FDreamCityAdvert
{
	FDreamCityAdPick Pick;
	/** The picture's material: its atlas's, for how the face is lit (DreamCity::Adverts::MaterialOf). */
	FString Material;
	/** Three corners a triangle, wound out, world space. */
	TArray<FVector> Corners;
	/** Each corner's place on the picture, cm -- 100 its whole width or height -- from its top left: of the picture, the part
	 *  the face shows, its middle, as much of it as the face's proportions hold. */
	TArray<FVector2D> UVs;
	/** Every corner's second texture coordinates: the cell of the version shown and of the one a face that turns turns to. */
	FVector2f Cells = FVector2f::ZeroVector;
	/** Every corner's third: how many cells across a version takes, and a random of the face's own, 0 to 1. */
	FVector2f Span = FVector2f::ZeroVector;
	/** Its brand's words, in its brand's face and its ad's ink; no corners where it has none, or where its city's atlas of
	 *  words draws them. */
	FDreamCityLetters Words;
	/** Its city lays its words in an atlas (DreamCity::Words): every corner also keeps where it falls in its word's cell, 0 to
	 *  1 across and down it -- -1 where it has no word drawn so -- its fourth texture coordinates; the cell's top-left corner
	 *  and size as fractions of the atlas, its fifth and sixth; and the ad's ink, sRGB, its colour. */
	bool bWordsLaid = false;
	TArray<FVector2f> WordUVs;
	FVector4f WordCell = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
	FColor Ink = FColor::White;
	/** Its ad's texts (FDreamCityAd::Texts), printed over it: a quad of its atlas's cell for each line, and a solid one for
	 *  each rule -- a cell of no size -- in its ink. */
	TArray<FDreamCityLetters> Texts;
};

/** One lot's building: its pieces placed, in the order the grammar emitted them, those hidden by hand left out; its
 *  polygons as the grammar made them; the words on its signs (DreamCity::LetterSigns); the pictures on its ads' faces
 *  (DreamCity::Adverts::AdvertSigns). */
struct FDreamCityBuilding
{
	FDreamCityId Lot;
	TArray<FDreamCityPlacedPiece> Pieces;
	TArray<FDreamCityGrammarPolygon> Polygons;
	TArray<FDreamCityLetters> Letters;
	TArray<FDreamCityAdvert> Adverts;
	TArray<FDreamCityDiagnostic> Diagnostics;
};

/** Where buildings are gathered as a bake gathers them: polygons into a surface of Kind per material, pieces into a
 *  group per mesh and materials, each surface and group made when it is first needed and filled in the order things
 *  come. */
struct DREAMCITYELEMENTS_API FDreamCityBuildingTarget
{
	TArray<FDreamCitySurfaceMesh>* Surfaces = nullptr;
	TArray<FDreamCityInstanceGroup>* Instances = nullptr;

	/** Set once a piece was cut out of its mesh (DreamCity::Project::CutPiece): what it drew depended on the triangles of an
	 *  asset, which nothing about the building says, and whoever keeps what it gathered must not keep it past the asset. */
	bool bReadsAssets = false;

	/** The first material of meshes a polygon may be drawn in, found already: a mesh it holds is not loaded to find it. */
	const TMap<FString, FString>* KnownMaterials = nullptr;

	/** How many pieces each group is expected to gather, by the key it is found under (PiecesPerGroup): its arrays are made
	 *  that big when it is made, instead of growing a piece at a time. */
	TMap<FString, int32> ExpectedPieces;

	/** What its surfaces are: a grammar's building, or what a street profile placed. */
	EDreamCitySurfaceKind Kind = EDreamCitySurfaceKind::Building;

	/** Of a piece, the triangles a bake made it of -- bent, or cut where its tiling ends -- where they are kept
	 *  (UDreamCityData::FindMadePiece): Add draws those instead of laying it as an instance, as the bake did. */
	TFunction<const TArray<FDreamCitySurfaceMesh>*(const FDreamCityId&)> MadeOf;

	FDreamCityBuildingTarget() = default;

	FDreamCityBuildingTarget(TArray<FDreamCitySurfaceMesh>& InSurfaces, TArray<FDreamCityInstanceGroup>& InInstances, const EDreamCitySurfaceKind InKind = EDreamCitySurfaceKind::Building)
		: Surfaces(&InSurfaces)
		, Instances(&InInstances)
		, Kind(InKind)
	{
	}

	/** Its polygons, then the words on its signs, then the pictures on its ads' faces, then its pieces: each the triangles
	 *  MadeOf gives it, where it gives some, else an instance. */
	void Add(const FDreamCityBuilding& Building);

	/** The words on signs, each into the surface of its material. */
	void AddLetters(TConstArrayView<FDreamCityLetters> Letters);

	/** The pictures on ads' faces, each into the surface of its material, every corner its cells and span as its second and
	 *  third texture coordinates; then their words. */
	void AddAdverts(TConstArrayView<FDreamCityAdvert> Adverts);

	/** A polygon into the surface of its material; one drawn in a mesh's material loads the mesh to find it. */
	void AddPolygon(const FDreamCityGrammarPolygon& Polygon);
	void AddPiece(const FDreamCityPlacedPiece& Piece, const FDreamCityId& Lot);

	/**
	 * What another target gathered, after what this one has: each of its surfaces into the surface of its material, each
	 * of its groups into the group of its mesh and materials, made where this one has none, in the order they were made
	 * there. Gathering a building into a target of its own and appending that is gathering it here, to the bit.
	 */
	void Append(TConstArrayView<FDreamCitySurfaceMesh> OtherSurfaces, TConstArrayView<FDreamCityInstanceGroup> OtherGroups);

	/** How many pieces each of its groups gathered, by the key it is found under. */
	TMap<FString, int32> PiecesPerGroup() const;

	/** Triangles drawn from a mesh into the surface of a material that keeps what Layout says of each vertex, apart from
	 *  the polygons' and from any with another layout (FDreamCitySurfaceMesh::AddMeshTriangles). */
	void AddMeshTriangles(const FString& Material, const FDreamCitySurfaceLayout& Layout, TConstArrayView<FDreamCityMeshCorner> Corners);

private:
	FDreamCitySurfaceMesh& SurfaceFor(const FString& Material, const FDreamCitySurfaceLayout& Layout = FDreamCitySurfaceLayout(), bool bLetters = false);
	FDreamCityInstanceGroup& GroupFor(const FString& Mesh, TConstArrayView<FString> Materials, bool bDecal, EDreamCityShown Shown, EDreamCityCollision Collision, float CullDistance = 0.0f, uint8 Rounds = 0);

	TMap<FString, int32> SurfaceOf;
	TMap<FString, int32> GroupOf;

	/** The first material of each mesh a polygon was drawn in, as it was found. */
	TMap<FString, FString> MaterialOfMesh;
};

namespace DreamCity
{
	/**
	 * Where a bake puts one piece the grammar emitted. Its mesh is the one given by hand, else its kit slot's, else the
	 * path its rule named; a mesh MeshExists does not know is no mesh. A mesh is turned into the scope's axes by its
	 * slot's MeshRotation and stretched along them as the grammar stretched the slot's box -- the instance's scale runs
	 * along the scope's axes, so each is carried to the mesh axis turned onto it. With no mesh the piece is the engine's
	 * unit cube made the slot's box, where the slot's pivot puts it. A piece moved by hand is moved last, in its own
	 * frame. False when nothing is placed: hidden by hand, or no mesh and no slot to make a box of.
	 *
	 * A piece given what bends its mesh (Deform, one of the output's FDreamCityGrammarDeform) and with a mesh is placed in
	 * the space the curve measures too, the same way and moved by hand the same way: that is OutStraight, set only then.
	 * OutTransform is where it lies on its chord, for whatever cannot bend its mesh.
	 */
	DREAMCITYELEMENTS_API bool PlacePiece(const FDreamCityGrammarInstance& Instance, const FDreamCityKit* Kit, const FDreamCityInstanceOverride* Override,
		TFunctionRef<bool(const FString&)> MeshExists, FString& OutMesh, FTransform& OutTransform, const FDreamCityGrammarDeform* Deform = nullptr, FTransform* OutStraight = nullptr);

	/** The material a mesh is drawn in where its polygon names none: the first of its material slots, as a path the way the
	 *  city names materials; empty when the mesh is not there or has none. */
	DREAMCITYELEMENTS_API FString FirstMaterialOf(const FString& Mesh);

	/**
	 * Every piece of one expansion placed with PlacePiece, in order, those placed nowhere left out. Deforms is the
	 * output's table (FDreamCityGrammarOutput::Deforms): the pieces that name an entry of it carry how they are bent;
	 * given none, none does.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityPlacedPiece> PlacePieces(TConstArrayView<FDreamCityGrammarInstance> Instances, const FDreamCityKit* Kit,
		TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf, TFunctionRef<bool(const FString&)> MeshExists,
		TConstArrayView<FDreamCityGrammarDeform> Deforms = TConstArrayView<FDreamCityGrammarDeform>());

	/** What a sign's words are drawn in where its rule names nothing: the plugin's white neon, painted by day and lit at night;
	 *  and a brand's, the same neon painted and lit in its letters' colour (Kits.md). */
	inline const TCHAR* const SignLettersMaterial = TEXT("/DreamCity/Kits/Materials/MI_NeonWhite");
	inline const TCHAR* const BrandLettersMaterial = TEXT("/DreamCity/Kits/Materials/MI_NeonBrand");

	/** Which of Words a sign of a lot's building is written with: H(the building's seed, "sign/<Word>"), so the signs of a
	 *  building that give one number say one word. Empty where there are no words. */
	DREAMCITYELEMENTS_API FString SignWord(const FDreamCityLot& Lot, int32 Word, TConstArrayView<FString> Words);

	/** How a lot's signs of no brand are written: the face and the colour its district, or its city, gives them (SignFont,
	 *  SignInk; DreamCity::SignFontFor, SignInkFor) -- the default face and none where nothing says. */
	struct FDreamCitySignStyle
	{
		FString Font;
		TOptional<FColor> Ink;
		/** Whether the lot raises its signs' letters where they say how far (DreamCity::RaisesSigns), and its city's raised words,
		 *  each with its mesh (FDreamCityExpansion::RaisedWords): a raised sign's letters stand up on it near
		 *  (DreamCity::RaiseSigns), its quad drawn only farther off. */
		bool bRaises = false;
		TConstArrayView<FDreamCityRaisedWord> RaisedWords;
		/** The hours the lot's shop keeps (DreamCity::Life::HoursCode), its raised letters lit by: 0 for none, lit all night. */
		uint32 ShopHours = 0;
	};

	/** How a city's door plates are written (Grammar.md, Door plates): what the plate by each door says
	 *  (DreamCity::Addresses::PlatesOf), and, where the city has an atlas of plates (DreamCity::Words::LayPlates), its
	 *  characters and the city's own children of the materials plates are drawn in that read it -- none where it has none. */
	struct FDreamCityPlates
	{
		TConstArrayView<FDreamCityDoorPlate> Plates;
		TConstArrayView<FDreamCityPlateGlyph> Glyphs;
		TConstArrayView<FDreamCityWordMaterial> Materials;
	};

	/**
	 * The words on a lot's signs: at each point its grammar marked "sign" (DreamCity::Grammar::SignTag), SignWord of Words for
	 * the point's Word, written on a face as big as its Size, upright, facing its way (DreamCity::Lettering::StandSign), in its
	 * Material or SignLettersMaterial. A lot whose shops are of a brand of Brands (DreamCity::Brands) writes the brand's word
	 * on every sign instead, in its face -- what the face has no glyph for in Droid Sans Fallback -- and its colour,
	 * in its Material or BrandLettersMaterial. A sign of no size, or with no words to write, has none. Characters the font has
	 * no glyph for are gathered in OutMissing. A sign whose word, in its face, along a line or upright as the sign writes it, is
	 * one of Cells -- its city's atlas of words -- is a quad of its cell, as big as the word is written, cut to the sign's face.
	 * A word along a line is written by its line among Shaped where it has one, as the engine shaped it
	 * (DreamCity::Lettering::ShapeWithEngine). A sign of no brand is written in Style's face and given its ink where it has
	 * them.
	 *
	 * And at each point marked "number" (DreamCity::Grammar::NumberTag) and not "sign", the plate of the door of the lot's own
	 * nearest it within NumberReach -- its point among Points marked "door" -- as Plates has it, written as a sign of no brand
	 * is, in the default face, in its Material or SignLettersMaterial, and Style's ink: a plate near no door with an address has
	 * none. Along a line, where its material has a child among Plates' materials and every character of it a glyph among their
	 * glyphs, a quad of each character's cell but a space's, side by side as the pen moves along it (DreamCity::Words::PlateQuads),
	 * in the child; else, upright as well, as triangles.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLetters> LetterSigns(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FString> Words,
		TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing = nullptr, TConstArrayView<FDreamCityWordCell> Cells = TConstArrayView<FDreamCityWordCell>(),
		TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>(), const FDreamCitySignStyle& Style = FDreamCitySignStyle(),
		const FDreamCityPlates& Plates = FDreamCityPlates());

	/** The words LetterSigns writes on a lot's signs, each in its face and along a line or upright as the sign writes it, added
	 *  to Out: what its city's atlas of words is drawn of; and, to OutMaterials, each with what it is drawn in. Its plates are
	 *  none of them (PlateTextsOf). */
	DREAMCITYELEMENTS_API void SignWordsOf(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FString> Words,
		TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutMaterials = nullptr,
		const FDreamCitySignStyle& Style = FDreamCitySignStyle());

	/** What LetterSigns writes along a line on a building's plates, by Plates, each plate's text and what it is drawn in,
	 *  added to Out once each: what its city's atlas of plates is drawn of (DreamCity::Words::LayPlates). */
	DREAMCITYELEMENTS_API void PlateTextsOf(TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FDreamCityDoorPlate> Plates, TArray<TPair<FString, FString>>& Out);

	/** How near a raised sign's letters are drawn, cm, and over how much of that they fade out towards it (City.md, Raised
	 *  signs): beyond, its quad of its atlas's cell alone; within, its letters, the quad fading out as they fade in. */
	inline constexpr float RaisedNear = 4000.0f;
	inline constexpr float RaisedFade = 500.0f;

	/** What raised letters are drawn in: lit from within at night, painted by day, in their sign's colour, the front brightest
	 *  (Kits.md). */
	inline const TCHAR* const RaisedLettersMaterial = TEXT("/DreamCity/Kits/Materials/MI_RaisedNeon");

	/**
	 * The raised letters of a lot's signs, where it raises them (Style's bRaises; DreamCity::RaisesSigns): at each sign
	 * LetterSigns writes that says how far its letters stand out (Raised) and whose word its city's atlas of words has a cell
	 * for, the mesh of its raised word among Style's RaisedWords -- its word, face, way and look (RaisedLookOf) -- standing on its
	 * face as the quad stands, X to the reader's right, Z up the face, as big as the quad's word, Raised deep out of the face;
	 * tinted its sign's colour -- lit at night as a piece that is no window is -- colliding with nothing, drawn RaisedNear at
	 * most. A sign of a word with no mesh there has none, and its quad is drawn at any distance.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityPlacedPiece> RaiseSigns(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FString> Words,
		TConstArrayView<FDreamCityBrand> Brands, TConstArrayView<FDreamCityWordCell> Cells, TConstArrayView<FDreamCityShapedLine> Shaped, const FDreamCitySignStyle& Style);

	/** The raised words RaiseSigns stands a lot's signs' letters up with, each its word, face, way and look -- no mesh yet --
	 *  added to Out once each: what its city's raised words are made of; and, in OutSigns, each such sign's word and what its
	 *  quad is drawn in, once each: the quads its city draws only far. */
	DREAMCITYELEMENTS_API void RaisedWordsOf(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FString> Words,
		TConstArrayView<FDreamCityBrand> Brands, TConstArrayView<FDreamCityWordCell> Cells, TConstArrayView<FDreamCityShapedLine> Shaped, const FDreamCitySignStyle& Style,
		TArray<FDreamCityRaisedWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutSigns = nullptr);

	/** A raised sign's look on a face Face wide and high, its word Cell of its atlas, Advance ems along its line: its bevel Bevel
	 *  cm in -- a quarter of Raised where that is below none -- as a share of the em the face writes the word at, to the nearest
	 *  half percent and a half percent at least; of its depth, to the nearest twentieth, from one to twenty; in Steps steps.
	 *  Looks so rounded are shared by the signs of a word of near sizes, and so are their meshes. */
	DREAMCITYELEMENTS_API DreamCity::Raised::FLook RaisedLookOf(const FDreamCityWordCell& Cell, double Advance, const FVector2D& Face, float Raised, float Bevel, int32 Steps);

	/**
	 * The lot a sign of the city's dressing is written as a sign of (Grammar.md, Signs): one a street's, a corner's or a stop's
	 * profile marks (point("sign")) on the ground a door holds (Grammar.md, Occupying), of the door's lot -- its brand's word or
	 * its words, as its building's own signs; one open ground's grammar marks, of the lot the ground is dressed as -- a square,
	 * of no district, in the district of the lot nearest; any other, of none: a lot standing in for one, of no brand, its seed
	 * the dressing's, in the district of the lot nearest where the sign stands, within 20 m as a field reckons it
	 * (FDreamCityFields), else in none, so written with that district's words, face and colour, else the city's.
	 */
	DREAMCITYELEMENTS_API FDreamCityLot DressingSignLot(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, const FDreamCityGrammarPoint& Point);

	/** The words on the signs a piece of the city's dressing marks, each as LetterSigns writes a sign of the lot
	 *  DressingSignLot gives it, with the words, face and colour SignWords gives that lot. */
	DREAMCITYELEMENTS_API TArray<FDreamCityLetters> LetterDressingSigns(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street,
		TConstArrayView<FDreamCitySignWords> SignWords, TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing = nullptr,
		TConstArrayView<FDreamCityWordCell> Cells = TConstArrayView<FDreamCityWordCell>(), TConstArrayView<FDreamCityShapedLine> Shaped = TConstArrayView<FDreamCityShapedLine>());

	/** The words LetterDressingSigns writes, as SignWordsOf gives a lot's. */
	DREAMCITYELEMENTS_API void DressingSignWordsOf(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, TConstArrayView<FDreamCitySignWords> SignWords,
		TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutMaterials = nullptr);

	/** Signs' quads and ads' pictures that read their words from their city's atlas drawn in the city's own children of their
	 *  materials (FDreamCityExpansion::WordMaterials): the rest as they are. */
	DREAMCITYELEMENTS_API void UseWordMaterials(TArrayView<FDreamCityLetters> Letters, TArrayView<FDreamCityAdvert> Adverts, TConstArrayView<FDreamCityWordMaterial> Materials);

	/**
	 * A lot's building made from what its city's asset keeps: expanded with the grammar it names and that grammar's kit,
	 * its pieces placed with the bake's overrides and the meshes the bake found, its signs lettered with the words of its
	 * district (FDreamCityExpansion::WordsFor). Empty when the asset holds no such grammar. Any thread; the same lot gives
	 * the same building to the bit as the bake made.
	 */
	DREAMCITYELEMENTS_API FDreamCityBuilding GrowBuilding(const FDreamCityLot& Lot, const FDreamCityExpansion& Expansion);
}
