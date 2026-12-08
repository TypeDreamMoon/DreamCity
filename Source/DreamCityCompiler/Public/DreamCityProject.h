// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBakeCache.h"
#include "DreamCityCity.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrowCache.h"
#include "DreamCityKit.h"
#include "DreamCityPlay.h"
#include "DreamCityRooms.h"
#include "DreamCitySettle.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityWords.h"

class ADreamCityActor;
class FDreamCityPCGRunner;
struct FDreamCityBuildingTarget;
struct FDreamCityPlacedPiece;
class UDreamCityData;
class UDreamCityOverrides;
class UTexture2D;
class UMaterialInterface;
class UWorld;
enum class EDreamCitySurfaceKind : uint8;

// A city and everything it names, compiled together: the .dct, the .dcg grammars it imports, the .dck kits those name.
// Text is read through IDreamCityTextFiles, packages are found through FDreamCityPackages, splines and mesh bounds come
// from the sources given, so the whole compile runs the same in the editor, in a commandlet and in a test.

/** The height of the ground a city stands on: a level actor in the editor, a function in tests. */
class IDreamCityGround
{
public:
	virtual ~IDreamCityGround() = default;

	/** The ground's height at Point, cm; false where there is no ground. */
	virtual bool Height(const FVector2D& Point, double& OutZ) const = 0;
};

/** The zones a city is compiled with (FDreamCityZone): those of a level's zone actors that are for it in the editor, a table in tests. */
class IDreamCityZoneSource
{
public:
	virtual ~IDreamCityZoneSource() = default;

	/** Every zone the city is compiled with, in an order that does not change between reads. */
	virtual void ReadZones(TArray<FDreamCityZone>& OutZones) const = 0;
};

/** Reads text sources: the disk by default, a table in tests. */
class IDreamCityTextFiles
{
public:
	virtual ~IDreamCityTextFiles() = default;

	/** False if there is no file at File. */
	virtual bool Read(const FString& File, FString& OutText) const = 0;
};

/** Where packages live: "@scope/rest" under the root registered for scope, "/Game/rest" under the root of "Game". */
struct DREAMCITYCOMPILER_API FDreamCityPackages
{
	/** By scope, without the "@". */
	TMap<FString, FString> Roots;

	/** The file a package names, Extension (".dck") added when it has none of its own. False if its scope has no root. */
	bool Resolve(FStringView Package, FStringView Extension, FString& OutFile) const;

	/** The package a file lies in, "@scope/rest.ext" with its extension, as Resolve takes it back: under the deepest
	 *  root that holds it. Empty when no root holds it. */
	FString PackageOf(const FString& File) const;

	/** "dreamcity": the plugin's Library folder; "Game": the project's DCity folder. */
	static FDreamCityPackages Default();
};

struct FDreamCityProjectSources
{
	/** Null reads the disk. */
	const IDreamCityTextFiles* Files = nullptr;
	const IDreamCityDctSplines* Splines = nullptr;
	const IDreamCityZoneSource* Zones = nullptr;
	const IDreamCityDckMeshes* Meshes = nullptr;
	FDreamCityPackages Packages = FDreamCityPackages::Default();
};

/** A city compiled with every grammar and kit it names. */
struct DREAMCITYCOMPILER_API FDreamCityCompiledCity
{
	/** The .dct it was compiled from, as given: what its layout's diagnostics are said against. */
	FString File;

	FDreamCityDefinition Definition;

	/** By grammar name. */
	TMap<FName, FDreamCityGrammarIR> Grammars;

	/** By package, the name grammars give them by. */
	TMap<FString, FDreamCityKit> Kits;

	/** Every file read, with a fingerprint of its text: what a compiled city is checked against to know it is stale. */
	TMap<FString, FString> Sources;

	/** What of the level it read, as its .dct names it: the splines and folders of them, and its ground. */
	TArray<FString> LevelPaths;

	/** What it read of the level, as one number (DreamCity::Project::LevelFingerprint): 0 compiled without a level. */
	uint64 LevelFingerprint = 0;

	TArray<FDreamCityDiagnostic> Diagnostics;

	bool HasErrors() const;
};

/** A compiled city laid out, and every lot that has a grammar expanded with it. */
struct DREAMCITYCOMPILER_API FDreamCityBuiltCity
{
	FDreamCityLayout Layout;

	/** One per lot, in the layout's order; empty for a lot with no grammar to expand. */
	TArray<FDreamCityGrammarOutput> Buildings;

	/** The city's dressing, settled (DreamCity::Settle): every road whose class's profile the city holds, dressed with it, in the
	 *  network's order; then every corner whose roads' classes name a corner profile it holds, by junction and kerb
	 *  (FDreamCityDressedStreet::IsCorner); the gores, the bridges between buildings, the stops and the open ground. */
	TArray<FDreamCityDressedStreet> Streets;

	/** What settling the dressing kept, moved and left out, and why. */
	FDreamCitySettleReport Settled;

	/** What each of the city's rules of play did, by its index (City.md, Rules of play). */
	TArray<FDreamCityPlayReport> Played;

	/** The words its signs and its ads write, laid out in its atlas of words (DreamCity::Words::Lay): what the bake writes as
	 *  quads of their cells. Those it has no room for are said (DCT2104) and written as triangles. */
	DreamCity::Words::FAtlas Words;

	/** The materials words of Words are drawn in -- a sign's whose word has a cell, and, where it has any, every ad's picture --
	 *  each with how bold a word of a file face is drawn in it where it is drawn less bold (DreamCity::Words::BoldenOf), sorted:
	 *  those the city draws in children of its own that read its atlas. Their children's names are not given yet. */
	TArray<FDreamCityWordMaterial> WordMaterials;

	/** The characters its door plates write along a line, laid out in its atlas of plates (DreamCity::Words::LayPlates): what
	 *  the bake writes a plate with, a quad of each character's cell. A plate with a character it has no room for is written as
	 *  triangles, the characters said (DCT4008). */
	DreamCity::Words::FPlateAtlas Plates;

	/** The materials those plates are drawn in, sorted: those the city draws in children of its own that read its atlas of
	 *  plates. Empty where it has none. */
	TArray<FString> PlateMaterials;

	/** The raised words its lots' raised signs stand their letters up with (DreamCity::RaisedWordsOf), each word, face, way and
	 *  look once, sorted: what the bake makes into meshes beside the city (KeepRaisedWords). No mesh yet. */
	TArray<FDreamCityRaisedWord> RaisedWords;

	/** Its shops' rooms (DreamCity::Rooms::Cut), in the order of their lots: what the bake keeps, for a room's interior to be
	 *  furnished in near the player. */
	TArray<FDreamCityRoom> Rooms;

	/** Its life, its life block's over the library's, and its shops: a lot each with shops and a door into them, in the order
	 *  of their lots, with what each sells and when it is open (DreamCityLife.h). */
	FDreamCityLife Life;
	TArray<FDreamCityShop> Shops;

	/** The places its .dct names, each bound to a lot, in the order it names them (City.md, Anchors): bound as it says, then
	 *  held to the bake before by the compile baking it (KeepAnchors). */
	TArray<FDreamCityAnchor> Anchors;

	/** The lots its .dct reserves for levels made by hand, each with where its level instance stands (City.md, Reserves). */
	TArray<FDreamCityReserve> Reserves;

	/** The layout's and the expansions'. The layout's are said against the .dct, each at the statement making the first
	 *  of the things it is about that the .dct makes (Docs/Project.md). An expansion's are said once per place in a
	 *  grammar or a profile, however many lots or roads met it: Count counts every time, Ids names every lot and road. */
	TArray<FDreamCityDiagnostic> Diagnostics;

	/** The overrides whose lot or piece the city no longer makes, by the identity each keeps, and the lot or piece each
	 *  follows instead: one like it, standing where its anchor says it stood (DreamCity::FollowLots, FollowPieces). */
	TMap<FDreamCityId, FDreamCityId> Followed;

	/** Built on ground of its own (Ground = Project): the bake leaves the blocks' land to it. */
	bool bOnGround = false;

	/** Built for an offline render (FDreamCityExpandOptions::bOffline): the bake cuts the pieces at a tiling's edge out
	 *  of their meshes. */
	bool bOffline = false;

	/** How long building it took, seconds: laying it out (zoning, overrides and shared walls among it), growing its
	 *  buildings, dressing its streets. */
	double LayoutSeconds = 0;
	double BuildingsSeconds = 0;
	double StreetsSeconds = 0;
};

/**
 * What building and baking a city again can take from the builds before, so a city compiled again and again -- while a
 * spline is dragged -- does again only what changed: the network fused and the streets laid out (FDreamCityLayoutCache),
 * the blocks cut into lots (FDreamCityLotCache), the buildings grown on the lots (FDreamCityGrowCache), and the lots and
 * junctions baked (FDreamCityBakeCache). What it takes is what building or baking it again would make, to the bit. One
 * for each city built again and again; a build or a bake given none makes everything.
 */
struct FDreamCityBuildCache
{
	/** The road network fused and the streets laid out from the same roads and settings (FDreamCityLayoutCache). */
	FDreamCityLayoutCache Layout;

	FDreamCityLotCache Lots;
	FDreamCityGrowCache Buildings;
	FDreamCityBakeCache Baked;
};

/** Of what one bake made, how much a later compile makes again. */
struct FDreamCityKept
{
	int32 Before = 0;
	int32 Kept = 0;

	/** Kept of Before; 1 when there was nothing to keep. */
	double Rate() const { return Before > 0 ? static_cast<double>(Kept) / Before : 1.0; }
};

/** Why the lot or piece an override names is no longer made. */
enum class EDreamCityOverrideLoss : uint8
{
	/** Its lot's block is gone: a road now crosses it, or no longer parts it from a neighbour. */
	BlockGone,
	/** Its lot's block is there, cut into lots another way. */
	LotCutAgain,
	/** A piece whose lot is gone. */
	LotGone,
	/** A piece whose lot is there, its building grown without it: another height, grammar or kit. */
	GrownWithout,
	/** Not in the bake compared with either: there is nothing to say where it was. */
	NotBaked,
};

/** A built city against the asset as it was last baked. */
struct DREAMCITYCOMPILER_API FDreamCitySurvival
{
	FDreamCityKept Nodes;
	FDreamCityKept SubEdges;
	FDreamCityKept Blocks;
	FDreamCityKept Lots;
	FDreamCityKept Pieces;
	FDreamCityKept Overrides;

	/** Each override whose lot or piece is no longer made, and why. */
	TArray<TPair<FDreamCityId, EDreamCityOverrideLoss>> Lost;

	/** Of the overrides made again, those that follow another lot or piece, their own being gone. */
	int32 Followed = 0;

	int32 LostTo(EDreamCityOverrideLoss Loss) const;

	/** What was made again, and why the overrides that were not went. */
	FString ToString() const;
};

/** A source a city was compiled from that no longer reads as it did. */
struct FDreamCitySourceChange
{
	/** As the city records it: a package, "@scope/rest.ext", or a file no package root holds. */
	FString Source;

	/** Where it is looked for now. */
	FString File;

	/** There is no file there any more. */
	bool bMissing = false;
};

namespace DreamCity::Project
{
	/** The fingerprint of a source's text: 64-bit XXH3 of its UTF-8, in hex. */
	DREAMCITYCOMPILER_API FString Fingerprint(FStringView Text);

	/**
	 * Of the sources a city was compiled from -- FDreamCityCompiledCity::Sources, UDreamCityData::Sources: each with the
	 * fingerprint of the text compiled -- those whose text is not that any more, or that are gone, sorted by source. A
	 * package is looked for where the package roots put it now, so a project opened elsewhere still finds its sources.
	 */
	DREAMCITYCOMPILER_API TArray<FDreamCitySourceChange> ChangedSources(const TMap<FString, FString>& Compiled, const FDreamCityProjectSources& Sources = FDreamCityProjectSources());

	/**
	 * Compiles the .dct at File and everything it names: each import as a .dcg, each grammar's and profile's Kit as a
	 * .dck. Every diagnostic carries the file it is about, and the line where it can say: an import, a Kit or a grammar
	 * not found is said where it is named. A grammar a district, a landmark or a wall names but no import holds is
	 * reported; its lots stay open. A profile a road class names that no import holds, a profile named as a grammar or a
	 * grammar named as a profile is an error (DCT2093).
	 */
	DREAMCITYCOMPILER_API FDreamCityCompiledCity CompileCity(const FString& File, const FDreamCityProjectSources& Sources = FDreamCityProjectSources());

	/**
	 * Lays the compiled city out, expands every lot whose grammar it holds, and dresses every road whose class's profile
	 * it holds. A city that stands on ground of its own is set on Ground once laid out (see Docs/City.md), and its roads
	 * are dressed as their surfaces lie on it. A lot overridden by hand is grown with the grammar and lot.* values its
	 * override gives; an override whose lot or piece the city no longer makes follows one like it where its anchor says it
	 * stood (Followed, DCT6005), else is reported (DCT6001, DCT6002), and kept.
	 */
	DREAMCITYCOMPILER_API FDreamCityBuiltCity BuildCity(const FDreamCityCompiledCity& City, FDreamCityPCGRunner* Runner = nullptr, const IDreamCityGround* Ground = nullptr,
		const UDreamCityOverrides* Overrides = nullptr, bool bOffline = false, FDreamCityBuildCache* Cache = nullptr);

	/** The words a city's signs are written with (SignWords): the city's, its district invalid, then each district's that gives
	 *  its own, in the order the .dct declares them. */
	DREAMCITYCOMPILER_API TArray<FDreamCitySignWords> SignWordsOf(const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout);

	/** The brands a city's shops are of, its brands table's; and the adverts tables it shows, in the order it names them, those
	 *  of its own brands table alone. */
	DREAMCITYCOMPILER_API TArray<FDreamCityBrand> BrandsOf(const FDreamCityCompiledCity& City);
	DREAMCITYCOMPILER_API TArray<FDreamCityAdverts> AdvertsOf(const FDreamCityCompiledCity& City, TConstArrayView<FDreamCityBrand> Brands);

	/** The words a built city's signs and ads write -- its lots' signs and ads, its streets' and its open ground's too -- laid out
	 *  in its atlas of words (DreamCity::Words::Lay), not yet drawn, those along a line shaped as the engine writes them, on the
	 *  game thread (DreamCity::Lettering::ShapeWithEngine; FAtlas::Shaped), whether the atlas holds them or not; and, in
	 *  OutMaterials, what they are drawn in (FDreamCityBuiltCity::WordMaterials). */
	DREAMCITYCOMPILER_API DreamCity::Words::FAtlas LayWords(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, TArray<FDreamCityWordMaterial>* OutMaterials = nullptr);

	/** The characters a built city's door plates write along a line (DreamCity::PlateTextsOf) -- of those drawn in a material
	 *  that reads an atlas -- laid out in its atlas of plates (DreamCity::Words::LayPlates), not yet drawn; and, in OutMaterials,
	 *  what those plates are drawn in, where it has any characters. None where the city lays no words in atlases
	 *  (DreamCity.WordAtlas). */
	DREAMCITYCOMPILER_API DreamCity::Words::FPlateAtlas LayPlates(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, TArray<FString>* OutMaterials = nullptr);

	/** The raised words a built city's lots' raised signs stand their letters up with (DreamCity::RaisedWordsOf, by the words its
	 *  atlas of words laid, Built.Words), each once, sorted by word, face, way and look. */
	DREAMCITYCOMPILER_API TArray<FDreamCityRaisedWord> LayRaised(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built);

	/**
	 * Fills a city's asset from the compiled and built city: its layout, its streets and the grammars' polygons as
	 * triangles, its kit pieces grouped by mesh, and what the street profiles placed grouped the same way, apart from
	 * them, in Out.StreetPieces. A piece whose slot has no mesh, or a mesh MeshExists does not know, is the engine's unit
	 * cube made the slot's box. A piece overridden by hand is hidden, given its mesh, or moved by its offset in its own
	 * frame; a piece laid with Fit = Deform where its scope is bent is drawn as surface, its mesh bent along the curve
	 * (DeformPiece), where its mesh can be read; a lot let go of goes into Out.Detached instead of the city's surfaces
	 * and pieces. The grammars and their kits, the overrides of pieces and the meshes not found go into Out.Expansion,
	 * so the lots can be grown again without the compiler, to the bit (DreamCityBuildings.h); the street profiles and
	 * the kits only they name do not, their pieces being baked.
	 *
	 * Given a cache, a lot whose building, kit and overrides are as they were when it was last baked -- and whose meshes
	 * are still there or still missing -- is taken from it instead of being placed and gathered again, and so is a
	 * junction of the streets; the asset comes out the same as without, to the bit, in the same order. A lot with a
	 * piece drawn from the triangles of its mesh, cut or bent, is always made again: no fingerprint says what the mesh
	 * holds.
	 */
	DREAMCITYCOMPILER_API void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists,
		const UDreamCityOverrides* Overrides = nullptr, FDreamCityBuildCache* Cache = nullptr);

	/**
	 * A piece laid offline where its tiling's edge cuts it (FDreamCityPlacedPiece::Clip), drawn as the part of its mesh
	 * over the clip: each triangle of the mesh's source, placed, is cut by the walls the clip's edges raise along its
	 * normal and goes into the target's surfaces in the material the piece is made of there. The mesh is read as the
	 * engine builds it to draw it, and what a surface keeps of each vertex comes from it -- normal, tangent, colour and
	 * texture coordinates -- mixed along each cut. False, and nothing drawn, when the piece has no clip or its mesh no
	 * source to read.
	 */
	DREAMCITYCOMPILER_API bool CutPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target);

	/**
	 * A piece laid with Fit = Deform where its scope is bent (FDreamCityPlacedPiece::Bend), drawn as its mesh bent along
	 * the curve: each triangle of the mesh's source, placed in the space the curve measures, is cut where it crosses a
	 * joint, every corner goes where the curve puts it, its offset across the curve kept, and the triangles go into the
	 * target's surfaces in the material the piece is made of there. The mesh is read as the engine builds it to draw it;
	 * its normals and tangents are turned with the frame of the curve at each corner, its colours and texture
	 * coordinates kept. A piece is surface then, not an instance: it is untinted, and a hand cannot pick it up, though
	 * an override of its identity still hides it, swaps its mesh or moves it in its own frame before it is bent. False,
	 * and nothing drawn, when the piece has no curve or its mesh no source to read, as in a cooked game: it is then laid
	 * whole on its chord.
	 */
	DREAMCITYCOMPILER_API bool DeformPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target);

	/**
	 * How much of the city as Before baked it After makes again -- nodes, sub-edges, blocks, lots and pieces, by identity
	 * -- and, of Overrides, which are made again and why the others are not. A lost lot is placed by Before's lots; a
	 * lost piece by the lot its override keeps, else by Before's pieces.
	 */
	DREAMCITYCOMPILER_API FDreamCitySurvival Survival(const UDreamCityData& Before, const FDreamCityBuiltCity& After, const UDreamCityOverrides* Overrides);

	/**
	 * Writes into each override where the lot or piece it applies to stands as Built makes it -- its own, or the one it
	 * follows -- where its anchor says otherwise (DreamCity::SameAnchor), so that a compile that no longer makes it finds one
	 * like it there. Returns how many anchors it wrote: an override asset to be saved again where any.
	 */
	DREAMCITYCOMPILER_API int32 AnchorOverrides(const FDreamCityBuiltCity& Built, UDreamCityOverrides& Overrides);

	/** Each anchor where its lot's frame puts it now (FDreamCityAnchor::World), and one facing another turned to it. */
	DREAMCITYCOMPILER_API void PlaceAnchors(const FDreamCityLayout& Layout, TArray<FDreamCityAnchor>& Anchors);

	/** The anchors City names, each bound to a lot of Layout as it says; one bound to none is said (DCT6103) and left out. */
	DREAMCITYCOMPILER_API TArray<FDreamCityAnchor> BindAnchors(const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/**
	 * Holds each of Built's anchors that Before has, said as it was, to where the bake before put it: on its lot where it stood
	 * in it while the lot is made, said where its lot is gone (DCT6101) or where it stands farther than its Tolerance from
	 * there (DCT6102), into Built's diagnostics.
	 */
	DREAMCITYCOMPILER_API void KeepAnchors(const FDreamCityCompiledCity& City, TConstArrayView<FDreamCityAnchor> Before, FDreamCityBuiltCity& Built);

	/**
	 * Draws anew to its Outline the lot of each anchor a reserve with one names, as the anchor binds to the lots the city cut,
	 * and makes the lots beside them give way (DreamCity::Lots::GiveWay): before the anchors are bound for good, so that they
	 * stand in the lots' frames as drawn. Returns the lot each such reserve drew, by the reserve's name.
	 */
	DREAMCITYCOMPILER_API TMap<FName, FDreamCityId> ShapeReserves(const FDreamCityCompiledCity& City, FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/**
	 * Reserves for levels made by hand the lots of the anchors City's reserves name (City.md, Reserves): nothing grown on each,
	 * its height the reserve's, and where its level instance stands, into Built's Reserves. One whose anchor is bound to no
	 * lot, or to a landmark's, is said (DCT6104); so is one ShapeReserves drew a lot for (Drawn) whose anchor is bound to
	 * another.
	 */
	DREAMCITYCOMPILER_API void StageReserves(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built, const TMap<FName, FDreamCityId>& Drawn = TMap<FName, FDreamCityId>());

	/**
	 * Gives the lots of the anchors City's variants name what they lay in their rounds (City.md, Variants): a Grammar in place of
	 * the lot's own (VariantGrammar), an Overlay over it (OverlayGrammar). One whose anchor is bound to no lot, or to one nothing
	 * grows on, is said (DCT6113); so is one that lays a grammar the city has not, or one of another kit than its lot's (DCT6114).
	 */
	DREAMCITYCOMPILER_API void StageVariants(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built);

	/**
	 * Holds every lot City's sightlines cross below them, Margin under the line where it comes nearest the line's start
	 * (City.md, Sightlines): its height cut, the lot marked capped, and how many and by how much said (DCT6111).
	 */
	DREAMCITYCOMPILER_API void HoldSightlines(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built);

	/** A city as a tool names it: a package ("@scope/rest", "/Game/rest") through the package roots, anything else a
	 *  file relative to the project. */
	DREAMCITYCOMPILER_API FString ResolveCity(const FString& City, const FDreamCityPackages& Packages = FDreamCityPackages::Default());

	/** The plane through samples of a texture across a mesh's top -- where each lies, cm, and its texture coordinate --
	 *  as FDreamCityKitSlot::TopU, TopV and TopOrigin say it; false for fewer than three, all on a line, or a texture
	 *  that strays from the plane by more than a thousandth anywhere. */
	DREAMCITYCOMPILER_API bool FitTexture(TConstArrayView<TPair<FVector2D, FVector2D>> Samples, FVector2D& OutU, FVector2D& OutV, FVector2D& OutOrigin);

	/** Mesh bounds from the assets themselves, and whether a mesh is there: what the editor and the commandlet compile
	 *  and bake with. */
	DREAMCITYCOMPILER_API const IDreamCityDckMeshes& AssetMeshes();
	DREAMCITYCOMPILER_API bool MeshExists(const FString& Path);

	/** Compiles the city at File with the splines of World (none when null) and the meshes' own bounds, and builds it
	 *  when it compiles -- on the ground it names in World, if it names one (DCT8005 when World has none). The plots of World
	 *  that are for the city actor For, or for any city when it is null, are landmarks of it (FDreamCityLevelPlots), and the zones
	 *  that are for it lie over it (FDreamCityLevelZones). Its anchors are held to where Before, the bake before, put them
	 *  (KeepAnchors). False, with the diagnostics in City, when it does not compile. */
	DREAMCITYCOMPILER_API bool CompileAndBuild(const FString& File, const UWorld* World, const UDreamCityOverrides* Overrides, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt,
		bool bOffline = false, FDreamCityBuildCache* Cache = nullptr, const ADreamCityActor* For = nullptr, const UDreamCityData* Before = nullptr);

	/** What is wrong with drawing a kind of street surface with Material, as the decals a game lays over the ground go
	 *  (DreamCity::Decals::OfKind): DCT8008 for one that should take them and whose master answers no DBuffer decal, or that
	 *  is not opaque or masked; DCT8009 for a face that should not and whose master answers them; null when nothing is. A
	 *  decal -- the streets' paint -- is never wrong. */
	DREAMCITYCOMPILER_API const TCHAR* DecalProblem(EDreamCitySurfaceKind Kind, const UMaterialInterface& Material);

	/** Each kind of street surface's material as City draws it -- its surfaces' own, else the plugin's -- loaded and looked
	 *  at by DecalProblem: a warning in City's diagnostics for each that is wrong. One not there is passed over. */
	DREAMCITYCOMPILER_API void CheckDecals(const FString& File, FDreamCityCompiledCity& City);

	/** Whether a bake of Built would put a story's places where nobody meant them: an anchor farther than its Tolerance from
	 *  where the bake before put it (DCT6102) or bound to no lot (DCT6103), and a reserve or a sightline of one bound to none
	 *  (DCT6104, DCT6112). Errors: the bake stops, its asset and its map left as they were, unless they are accepted. */
	DREAMCITYCOMPILER_API bool AnchorsStopTheBake(const FDreamCityBuiltCity& Built);

	/** Accepts what AnchorsStopTheBake stops at: each of those errors a warning, the anchors standing where they are bound now.
	 *  How many it accepted. */
	DREAMCITYCOMPILER_API int32 AcceptAnchorMoves(FDreamCityBuiltCity& Built);

	/** The city's asset at a package path: the one saved there, or a new one. */
	DREAMCITYCOMPILER_API UDreamCityData* LoadOrCreateData(const FString& Path);

	/**
	 * A city's atlas of words beside its asset, "<asset>_Words", its words as Laid lays them out (DreamCity::Words): drawn
	 * again, and the asset's WordAtlas and WordAtlasFingerprint set, where what it is drawn from has changed or it is not
	 * there; left as it is where it has not. None for a city that writes no words, its WordAtlas emptied, or for an asset in
	 * no package of its own. Its package is left dirty for whoever saves the city's. The bake keeps it so; editor only.
	 */
	DREAMCITYCOMPILER_API UTexture2D* KeepWordAtlas(UDreamCityData& Data, const DreamCity::Words::FAtlas& Laid);

	/**
	 * A city's own children of the materials its words are drawn in (FDreamCityExpansion::WordMaterials), each beside its
	 * asset as the table names it: a material instance of the material, its WordsAtlas the city's atlas of words; made where
	 * it is not there, set again where its parent or its atlas is not these, left as it is where they are. A material that
	 * cannot be loaded has none. Their packages are left dirty for whoever saves the city's; how many it made or set again.
	 * The ones the table no longer names are DreamCityEditor's to take away (DropUnusedWords). Editor only.
	 */
	DREAMCITYCOMPILER_API int32 KeepWordMaterials(UDreamCityData& Data);

	/** A city's atlas of plates beside its asset, "<asset>_Plates", as Laid lays it out (DreamCity::Words::LayPlates), kept as
	 *  its atlas of words is (KeepWordAtlas): the asset's PlateAtlas and PlateAtlasFingerprint. Editor only. */
	DREAMCITYCOMPILER_API UTexture2D* KeepPlateAtlas(UDreamCityData& Data, const DreamCity::Words::FPlateAtlas& Laid);

	/** A city's own children of the materials its plates are drawn in (FDreamCityExpansion::PlateMaterials), kept as its words'
	 *  are (KeepWordMaterials), each reading its atlas of plates as its WordsAtlas. Editor only. */
	DREAMCITYCOMPILER_API int32 KeepPlateMaterials(UDreamCityData& Data);

	/**
	 * A city's raised words' meshes beside its asset (DreamCity::Raised), each at the path its fingerprint names
	 * (DreamCity::Raised::MeshPathOf) -- a word along a line made by its line among Shaped where it has one -- each word's Mesh
	 * set to it: made, in Material, where it is not there yet, its package left dirty for whoever saves the city's; left as it is
	 * where it is. A word whose face cannot be read, or that draws nothing, has none; so has every word of an asset in no package
	 * of its own. How many it made. The ones the city no longer uses are DreamCityEditor's to take away (DropUnusedWords).
	 * Editor only.
	 */
	DREAMCITYCOMPILER_API int32 KeepRaisedWords(UDreamCityData& Data, TArray<FDreamCityRaisedWord>& Words, TConstArrayView<FDreamCityShapedLine> Shaped, const FString& Material);

	/** The overrides asset at a package path: the one saved there, or a new, empty one. */
	DREAMCITYCOMPILER_API UDreamCityOverrides* LoadOrCreateOverrides(const FString& Path);
}
