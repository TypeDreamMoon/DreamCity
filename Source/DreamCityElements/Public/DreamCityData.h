// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAddresses.h"
#include "DreamCityAnchors.h"
#include "DreamCityBlocks.h"
#include "DreamCityConnections.h"
#include "DreamCityCrowdLevels.h"
#include "DreamCityDeform.h"
#include "DreamCityDoors.h"
#include "DreamCityEnvironment.h"
#include "DreamCityFar.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGroundLeaves.h"
#include "DreamCityInteraction.h"
#include "DreamCityKit.h"
#include "DreamCityLife.h"
#include "DreamCityLot.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityNightLight.h"
#include "DreamCityOverrides.h"
#include "DreamCityRaised.h"
#include "DreamCityRegions.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityRooms.h"
#include "DreamCityTraffic.h"
#include "DreamCityTransit.h"
#include "DreamCityWords.h"
#include "DreamCityYards.h"
#include "Serialization/BulkData.h"
#include "UObject/SoftObjectPath.h"
#include "DreamCityData.generated.h"

class FObjectPreSaveContext;
class FDreamCityFittedGround;
class UTexture2D;
class UInstancedStaticMeshComponent;
class UMeshComponent;
struct FDreamCityBakeCache;
struct FDreamCityLayout;
struct FDreamCityWire;

// A compiled city, as an asset: its layout -- network, blocks, lots, each with its identity -- and what a bake made of
// it: the streets and the grammars' polygons as triangles, the kit pieces as instances grouped by mesh, and what the
// street profiles placed along the roads, grouped the same way. Plain arrays, no PCG data, so it serializes as long as
// the structs do. ADreamCityActor draws it.

UENUM()
enum class EDreamCitySurfaceKind : uint8
{
	/** A block's land under its lots and open ground. */
	Ground,
	/** Kerb to kerb: roads and junction faces. */
	Carriageway,
	Sidewalk,
	Crossing,
	Median,
	/** Lane, centre and stop lines, turn arrows and words: white paint (DreamCity::RoadPaint). */
	Marking,
	/** A grammar's poly(...), of the material it names. */
	Building,
	/** A river's or a lake's surface, a little below the ground. */
	Water,
	/** A town wall: its top and faces, or the ground under it where its grammar builds it. */
	Wall,
	/** What a street profile placed that is drawn as the triangles of its mesh bent along the road, of the material it
	 *  is made of (Fit = Deform). Kept apart from Building, which a city grown at run time grows again, so that it is
	 *  drawn with the streets. */
	StreetPiece,
	/** Open public ground that is paved: the ground a landmark's setback keeps clear, a block reserved as a plaza or a
	 *  square. Over the ground of its block. */
	Plaza,
	/** Open public ground that is green: a block reserved as a park. Over the ground of its block. */
	Park,
	/** What holds a raised road up: the underside and edges of its deck, and its piers (DreamCityViaducts.h). */
	Viaduct,
	/** A rail line's tracks' beds, ballast on its deck. */
	Trackbed,
	/** A rail line's rails. */
	Rail,
	/** What a sunken road runs between: the walls of its cutting, a tunnel's walls and roof, and the portals over its mouths
	 *  (DreamCityViaducts.h). */
	Tunnel,
	/** The walls between a city's terraces on ground of its own, where a lot stands above or below the land round it
	 *  (DreamCityTerrain.h). */
	Retaining,
	/** What gives light of its own: the lamps along a tunnel's roof (DreamCityViaducts.h). */
	Lamp,
	/** Overhead wires a street profile hangs from point to point (DreamCityStreetProfiles.h). */
	Cable,
	/** A kerb's face, where the carriageway meets the sidewalk or the block that stands above it (FDreamCityStreets::Kerb). */
	Kerb,
	/** The glass along a bridge between buildings (DreamCitySkybridges.h). */
	Glazing,
	/** Words written on what a profile placed: a road's title on its name plates (DreamCityLettering.h). */
	Lettering,
	/** A lane for buses alone, painted from crossing to crossing (FDreamCityRoadSurface::LeftBusLane). */
	BusLane,
	/** Lines painted yellow: a centre line nobody overtakes across (FDreamCityRoadMarking::bYellow). */
	MarkingYellow,
	/** A lane for bicycles by the kerb, painted from crossing to crossing (FDreamCityRoadSurface::LeftBikeLane). */
	BikeLane,
	/** A junction's face paved in colour, in place of its carriageway (FDreamCityJunction::bPaved). */
	ColourPaving,
	/** Tactile paving on a sidewalk: its guiding strip, and the tiles warning of a crossing (FDreamCityRoadSurface::LeftTactile). */
	Tactile,
	/** The dark blocks of a hump across the carriageway before a stop line, between its yellow ones (FDreamCityRoadSurface::Humps):
	 *  rubber standing on the carriageway, not paint. */
	Hump,
	/** Panels of light on the faces of the piers holding the raised roads and rail lines up, where the city says PierLights
	 *  (DreamCity::BakePierLights). */
	LightPanel,
	/** A hump's yellow blocks, between its dark ones. */
	HumpYellow,
	/** The glass round a lift's shaft or its kiosk (DreamCityStationStairs.h): the street kit's panes, nothing lit behind
	 *  them, where a bridge's Glazing is lit inside at night. */
	LiftGlass,
};

/**
 * What a surface keeps of each vertex besides its position and first texture coordinate. Ground, streets and a grammar's
 * polygons keep nothing, and are as small as that; a surface drawn from the triangles of a mesh's source keeps what the
 * mesh authored, so that it is drawn as the mesh would be.
 */
struct DREAMCITYELEMENTS_API FDreamCitySurfaceLayout
{
	bool bNormals = false;
	bool bTangents = false;
	bool bColors = false;

	/** Texture coordinate channels past the first. */
	int32 ExtraUVs = 0;

	bool IsPlain() const
	{
		return !bNormals && !bTangents && !bColors && ExtraUVs == 0;
	}

	bool operator==(const FDreamCitySurfaceLayout& Other) const
	{
		return bNormals == Other.bNormals && bTangents == Other.bTangents && bColors == Other.bColors && ExtraUVs == Other.ExtraUVs;
	}

	/** How many of FDreamCityMeshCorner::Carried a corner of this layout fills: the first texture coordinate, in cm; the
	 *  colour, linear RGBA, if there is one; then each channel past the first, as the mesh authored it. */
	int32 Carried() const
	{
		return 2 + (bColors ? 4 : 0) + 2 * ExtraUVs;
	}

	int32 ColorAt() const
	{
		return 2;
	}

	int32 ExtraUVAt(const int32 Channel) const
	{
		return 2 + (bColors ? 4 : 0) + 2 * Channel;
	}

	/** Text that tells layouts apart. */
	FString Key() const
	{
		return IsPlain() ? FString() : FString::Printf(TEXT("%d%d%d%d"), bNormals, bTangents, bColors, ExtraUVs);
	}
};

/** Triangles of one kind and material, world space, cm; texture coordinates in cm. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCitySurfaceMesh
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCitySurfaceKind Kind = EDreamCitySurfaceKind::Ground;

	/** Building surfaces: the material the grammar named; street surfaces: the city's own for their kind, if it gives
	 *  one. */
	UPROPERTY()
	FString Material;

	UPROPERTY()
	TArray<FVector3f> Positions;

	UPROPERTY()
	TArray<FVector2f> UVs;

	/** Three per triangle, wound so (b - a) x (c - a) faces out: up for the ground and the streets. */
	UPROPERTY()
	TArray<int32> Indices;

	// What a surface drawn from the triangles of a mesh's source keeps of each vertex besides the above, as the mesh
	// authored it, turned and placed with the triangles: each is empty, or has an entry for every vertex.

	/** Unit, world space. */
	UPROPERTY()
	TArray<FVector3f> Normals;

	/** Unit tangents, world space, with the sign of the binormal (Normal x Tangent times it) in W. */
	UPROPERTY()
	TArray<FVector4f> Tangents;

	/** Vertex colours, as a static mesh keeps them. */
	UPROPERTY()
	TArray<FColor> Colors;

	/** Texture coordinates past the first, as authored (not in cm): ExtraUVChannels entries to a vertex, vertex after
	 *  vertex. */
	UPROPERTY()
	TArray<FVector2f> ExtraUVs;

	UPROPERTY()
	int32 ExtraUVChannels = 0;

	/** Whether it is words, written as triangles or as quads of an atlas -- a sign's, an ad's (FDreamCityBuildingTarget::AddLetters):
	 *  a surface of its own, never shared with anything else of its material. Baked into a cell, it takes no part in what
	 *  distance fields or traced rays light, as a street's lettering does not: glyphs half a centimetre before a wall, in a
	 *  cell's coarse distance field, would shade the wall behind them. */
	UPROPERTY()
	bool bLetters = false;

	/** What it keeps of each vertex. */
	FDreamCitySurfaceLayout Layout() const;

	/** Adds a flat polygon facing Normal, triangulated; its texture coordinates run along its plane, cm -- along UAxis
	 *  and VAxis from UVOrigin, UVOffset added, when they are given. */
	void AddPolygon(TConstArrayView<FVector> Points, const FVector& Normal, const FVector& UAxis = FVector::ZeroVector, const FVector& VAxis = FVector::ZeroVector,
		const FVector& UVOrigin = FVector::ZeroVector, const FVector2D& UVOffset = FVector2D::ZeroVector);

	/** Adds triangles as they are, three corners each wound out, with their texture coordinates, cm. */
	void AddTriangles(TConstArrayView<FVector> Corners, TConstArrayView<FVector2D> CornerUVs);

	/** Adds triangles as AddTriangles does, but the corners among them that stand at one place with one texture coordinate
	 *  one vertex: a word's, whose glyphs' triangles meet at their corners, a third as many vertices as corners or fewer.
	 *  Corners of two calls are never one. */
	void AddWeldedTriangles(TConstArrayView<FVector> Corners, TConstArrayView<FVector2D> CornerUVs);

	/** Adds another mesh's triangles after its own, as if they had been added one by one. Its kind and material are not
	 *  taken. */
	void Append(const FDreamCitySurfaceMesh& Part);

	/** Adds triangles drawn from a mesh, three corners each wound out, each corner a vertex of its own with what Layout
	 *  says of it from FDreamCityMeshCorner::Carried. The surface must keep what Layout says and no more. */
	void AddMeshTriangles(const FDreamCitySurfaceLayout& InLayout, TConstArrayView<FDreamCityMeshCorner> Corners);

	/** Its arrays in bulk, not element by element; assets saved before read as they were written. */
	bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FDreamCitySurfaceMesh> : TStructOpsTypeTraitsBase2<FDreamCitySurfaceMesh>
{
	enum
	{
		WithSerializer = true,
	};
};

/** Every instance of one mesh made of the same materials. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityInstanceGroup
{
	GENERATED_BODY()

	/** The mesh; empty for kit slots without one, whose instances are the engine's unit cube made the slot's box. */
	UPROPERTY()
	FString Mesh;

	/** Per material slot of the mesh, the material it is drawn with; empty, or an empty entry, keeps the mesh's own. */
	UPROPERTY()
	TArray<FString> Materials;

	/** Per instance, its tint, linear RGB, once a piece of the group is tinted -- the others white; empty when none is. */
	UPROPERTY()
	TArray<FVector3f> Tints;

	/** Per instance, its grime and how high its origin stands over its ground, cm (FDreamCityPlacedPiece::Grime, Rise), once a
	 *  piece of the group has grime -- the others none; empty when none has. */
	UPROPERTY()
	TArray<FVector2f> Grimes;

	/** Per instance, a window's light (FDreamCityPlacedPiece::Light), once a piece of the group is a window -- the others none;
	 *  empty when none is. A window keeps its rise in Grimes, grimy or not. */
	UPROPERTY()
	TArray<FVector3f> Lights;

	/** Its pieces are decals (FDreamCityKitSlot::bDecal): nothing collides with them, and they cast no shadow. */
	UPROPERTY()
	bool bDecal = false;

	/** When its pieces are drawn: by day alone, by night alone, or always; switched as the city's night falls and lifts
	 *  (UDreamCityShownSubsystem). */
	UPROPERTY()
	EDreamCityShown Shown = EDreamCityShown::Always;

	/** The rounds its pieces are drawn in, a bit each (DreamCity::Rounds): none, every round; switched as the game's round
	 *  changes (UDreamCityShownSubsystem::SetRound). */
	UPROPERTY()
	uint8 Rounds = 0;

	/** How its pieces collide where their slots say (FDreamCityKitSlot::Collision): pieces of the same mesh whose slots say
	 *  otherwise are gathered apart. Unsaid, as where they stand says (DreamCity::Collision::ModeOf). */
	UPROPERTY()
	EDreamCityCollision Collision = EDreamCityCollision::Unsaid;

	/** How near its pieces are drawn, cm -- a raised sign's letters (DreamCity::RaiseSigns) -- fading out over RaisedFade
	 *  towards it (DreamCity::ApplyCullDistance); 0 for any distance. Pieces drawn as near apart from those drawn otherwise. */
	UPROPERTY()
	float CullDistance = 0.0f;

	UPROPERTY()
	TArray<FTransform> Transforms;

	/** Each instance's identity, H(Instance, scope): what an instance-level hand edit is kept under. */
	UPROPERTY()
	TArray<FDreamCityId> Instances;

	/** The lot each instance was grown on. */
	UPROPERTY()
	TArray<FDreamCityId> Lots;

	/** Its arrays in bulk, not element by element; assets saved before read as they were written. */
	bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FDreamCityInstanceGroup> : TStructOpsTypeTraitsBase2<FDreamCityInstanceGroup>
{
	enum
	{
		WithSerializer = true,
	};
};

/** Where a sunken road or line is open to the sky -- a cutting, out to the outsides of its walls -- each corner at the height of
 *  its floor there (DreamCity::OpenCuts). */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityOpenCut
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector> Ring;

	UPROPERTY()
	FBox2D Bounds = FBox2D(ForceInit);
};

/** A lot the city let go of (FDreamCityLotOverride::bDetached), as it was last grown: its building's polygons and
 *  pieces, for a lot actor of its own. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityDetachedLot
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Lot;

	UPROPERTY()
	TArray<FDreamCitySurfaceMesh> Surfaces;

	UPROPERTY()
	TArray<FDreamCityInstanceGroup> Instances;
};

/** A lot's piece the bake made of triangles -- bent along a curve (Fit = Deform), or cut where its tiling ends -- as it
 *  drew them, world space: for whatever grows the lot again to draw it so. A game has no mesh source to bend or cut. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityMadePiece
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Instance;

	UPROPERTY()
	TArray<FDreamCitySurfaceMesh> Surfaces;
};

/** The words a district's signs are written with (DreamCity::LetterSigns); the city's where District is invalid. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCitySignWords
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId District;

	UPROPERTY()
	TArray<FString> Words;

	/** The face its signs of no brand are written in, as written (SignFont); empty for the default face, or the city's. */
	UPROPERTY()
	FString Font;

	/** Whether it gives those signs' words a colour (SignInk), and the colour, sRGB. */
	UPROPERTY()
	bool bInk = false;

	UPROPERTY()
	FColor Ink = FColor::White;

	/** Whether it says whether its signs' letters stand out where a rule says how far (RaisedSigns), and what it says. The
	 *  city's always says. */
	UPROPERTY()
	bool bRaisedSaid = false;

	UPROPERTY()
	bool bRaised = false;
};

namespace DreamCity
{
	/** The words the signs of a lot are written with: its district's where SignWords gives some, else the city's. */
	DREAMCITYELEMENTS_API TConstArrayView<FString> SignWordsFor(TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot);

	/** The face the signs of a lot that are of no brand are written in: its district's where SignFont gives one, else the
	 *  city's, else the default face (DreamCity::Lettering::DefaultFont). */
	DREAMCITYELEMENTS_API FString SignFontFor(TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot);

	/** The colour those signs' words are given: its district's where SignInk gives one, else the city's, else none. */
	DREAMCITYELEMENTS_API TOptional<FColor> SignInkFor(TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot);

	/** Whether a lot's signs stand their letters out where a rule says how far (City.md, Raised signs): it advertises at
	 *  Showcase (lot.advertising), or its district says so (RaisedSigns), else the city does. */
	DREAMCITYELEMENTS_API bool RaisesSigns(TConstArrayView<FDreamCitySignWords> SignWords, const FDreamCityLot& Lot);
}

/**
 * What growing a lot needs once the compiler is gone, as the bake kept it: the grammars the city compiled and the kits
 * they are built from, the pieces hands changed, and the meshes the bake asked for and did not find. A lot grown from
 * these (DreamCity::GrowBuilding, DreamCityBuildings.h) is the building the bake made of it, to the bit.
 *
 * Written in bulk: the structs' properties in binary, names once each, behind a fingerprint of the structs' layout. An
 * asset whose fingerprint no longer matches reads as empty, and says so; baking it again brings it back.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityExpansion
{
	GENERATED_BODY()

	/** By name. */
	UPROPERTY()
	TArray<FDreamCityGrammarIR> Grammars;

	/** By name: the package grammars name them by. */
	UPROPERTY()
	TArray<FDreamCityKit> Kits;

	/** The pieces hands changed, by identity. */
	UPROPERTY()
	TArray<FDreamCityInstanceOverride> Pieces;

	/** Every mesh the bake asked for and did not find, sorted: a piece of one is a box, as it was baked. */
	UPROPERTY()
	TArray<FString> MissingMeshes;

	/** The pieces of the lots a city that drops what no one can see (DropHidden; Project.md, Auditing a city) was baked
	 *  without, by identity, sorted: a lot grown again lays none of them. */
	UPROPERTY()
	TArray<FDreamCityId> Culled;

	/** The words signs are written with (DreamCity::LetterSigns): the city's, its district invalid, and each district's that
	 *  gives its own. */
	UPROPERTY()
	TArray<FDreamCitySignWords> SignWords;

	/** The brands the city's shops are of, its brands table's (DreamCity::Brands): what a shop's signs say, in what face and
	 *  colour, by each lot's lot.brand. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityBrand> Brands;

	/** The pictures shown on the faces marked point("ad"), the adverts tables the city names (Adverts) in their order, those of
	 *  its brands table alone (DreamCity::Adverts). Empty for none. */
	UPROPERTY()
	TArray<FDreamCityAdverts> Adverts;

	/** The words of its atlas of words (DreamCity::Words): what its signs and its ads write, each in the cell it is drawn in.
	 *  A word not here -- the atlas had no room for it, or the city was baked before there were atlases -- is written as
	 *  triangles. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityWordCell> Words;

	/** The materials its words are drawn in from its atlas, each with the city's own child of it that reads the atlas
	 *  (DreamCity::Words::MaterialsOf), sorted: what a quad of a sign's words, or an ad's picture that draws its word, is
	 *  drawn in instead. Empty for a city of none, or baked into no package of its own. */
	UPROPERTY()
	TArray<FDreamCityWordMaterial> WordMaterials;

	/** Its signs' and its ads' words along a line as the engine shaped them when it was baked
	 *  (DreamCity::Lettering::ShapeWithEngine): what a sign writes its word by, quad or triangles, so a lot grown again writes
	 *  what the bake wrote, shaping nothing of its own. A word not here is written by its glyphs' own advances. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityShapedLine> Shaped;

	/** What the plate by each door that has an address says (point("number"); DreamCity::Addresses::PlatesOf), sorted by the
	 *  door's point. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityDoorPlate> Plates;

	/** The characters of its atlas of plates (DreamCity::Words::LayPlates), in the default face, sorted: what its plates along a
	 *  line are written with, a quad of each character's cell. A plate with a character not here -- the atlas had no room for
	 *  it -- is written as triangles. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityPlateGlyph> PlateGlyphs;

	/** The materials its plates are drawn in from that atlas, each with the city's own child of it that reads it
	 *  (DreamCity::Words::PlateMaterialsOf), sorted. Empty for a city of none, or baked into no package of its own. */
	UPROPERTY()
	TArray<FDreamCityWordMaterial> PlateMaterials;

	/** Its raised words (DreamCity::Raised; City.md, Raised signs), each with the mesh beside the city it is made into: what a
	 *  raised sign stands its letters up with, near, over its quad. Empty for none. */
	UPROPERTY()
	TArray<FDreamCityRaisedWord> RaisedWords;

	/** Each shop's hours (DreamCity::Life::HoursCode) by its lot's identity's value, in their order: what its front's windows
	 *  and its signs' raised letters keep as its lot grows (Life.md, Windows and signs). Empty for a city baked before. */
	UPROPERTY()
	TArray<uint64> HoursLots;

	UPROPERTY()
	TArray<int32> HoursCodes;

	/** The hours of the shop of Lot, 0 for none. */
	uint32 HoursOf(const FDreamCityId& Lot) const;

	/** Keeps the hours of Shops (UDreamCityData::Shops). */
	void KeepHours(TConstArrayView<FDreamCityShop> Shops);

	/** Read from an asset whose grammars were baked in a form this build no longer reads, or that did not read back:
	 *  it is empty, and the city must be baked again to grow its lots at run time. Not saved. */
	bool bUnreadable = false;

	bool IsEmpty() const
	{
		return Grammars.IsEmpty();
	}

	const FDreamCityGrammarIR* FindGrammar(FName Name) const;
	const FDreamCityKit* FindKit(FStringView Name) const;

	/** The words the signs of a lot are written with: its district's where it gives some, else the city's. */
	TConstArrayView<FString> WordsFor(const FDreamCityLot& Lot) const;
	const FDreamCityInstanceOverride* FindPiece(const FDreamCityId& Instance) const;
	bool MeshExists(const FString& Mesh) const;

	/** Whether the bake dropped the piece as no one can see it (Culled). */
	bool IsCulled(const FDreamCityId& Instance) const;

	/** Puts every array in the order the finds above search: grammars, kits and meshes by name, pieces by identity. */
	void Sort();

	bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FDreamCityExpansion> : TStructOpsTypeTraitsBase2<FDreamCityExpansion>
{
	enum
	{
		WithSerializer = true,
	};
};

/** What of a city lies in one square cell of the ground: triangles by their centroid, pieces by their origin. */
struct FDreamCityCell
{
	FIntPoint Cell = FIntPoint::ZeroValue;
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;

	/** What the street profiles placed, apart from the lots' pieces. */
	TArray<FDreamCityInstanceGroup> StreetPieces;

	FBox Bounds = FBox(ForceInit);
};

/**
 * A road class as the city's roads were built with it: what a road takes from its class and the network does not carry on
 * each road -- its lanes and median when the road names none, its corners, its crossings, its rank -- for what reads the
 * streets of a baked city without its sources, as traffic will.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityBakedRoadClass
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** Carriageway width, and sidewalk width on each side, cm. */
	UPROPERTY()
	double Width = 0;

	UPROPERTY()
	double Sidewalk = 0;

	/** Lanes running the way the road is drawn, and the other way; a sub-edge's -1 is these. */
	UPROPERTY()
	int32 ForwardLanes = 1;

	UPROPERTY()
	int32 BackwardLanes = 1;

	/** cm wide; 0 for a painted centre line. */
	UPROPERTY()
	double Median = 0;

	/** Kerb fillet radius at the class's corners, and depth of its crossings, cm. */
	UPROPERTY()
	double CornerRadius = 0;

	UPROPERTY()
	double CrossingDepth = 0;

	/** Higher is more important. */
	UPROPERTY()
	int32 Rank = 1;

	/** How wide the strip by each kerb cars park in is, cm; 0 for none. */
	UPROPERTY()
	double Parking = 0;

	/** A controlled-access road, a freeway's: no lights where it runs, and traffic merging onto it gives way. */
	UPROPERTY()
	bool bControlled = false;

	/** Its speed limit, km/h; 0 takes its Rank's. */
	UPROPERTY()
	double Speed = 0;

	/** How its traffic comes into a junction (DreamCity::JunctionRules). */
	UPROPERTY()
	EDreamCityControl Control = EDreamCityControl::Auto;

	/** The yellow line along each kerb of its roads with no parking beside it, an EDreamCityNoParking: unbroken, nobody stops
	 *  by it; in dashes, nobody stays long. None on a class whose roads have a strip to park in, nor on a way for people on foot. */
	UPROPERTY()
	uint8 NoParking = 0;
};

/** The tags of FDreamCityPoint the city itself reads. */
namespace DreamCity::PointTags
{
	/** A way into a building: the city lays a path from it to the nearest street line it faces (DreamCityConnections.h). */
	inline const FName Door(TEXT("door"));
	/** Where a car comes out of a building, a garage's door: the city lays a driveway from it across the sidewalk, the kerb
	 *  dropped, to the nearest carriageway it faces (DreamCityConnections.h). */
	inline const FName Drive(TEXT("drive"));
	/** A door that opens into a shop, or into a home: what the doors along a street count it as (DreamCityDoors.h), whatever its
	 *  lot is for. */
	inline const FName Shop(TEXT("shop"));
	inline const FName Home(TEXT("home"));
	/** A way onto open ground: a park, a plaza, a square. */
	inline const FName Entry(TEXT("entry"));
	/** Somewhere to sit. */
	inline const FName Seat(TEXT("seat"));
	/** Somewhere to wait for a bus or a tram. */
	inline const FName Stop(TEXT("stop"));
	/** Where a street profile hangs an overhead wire: the bake hangs a cable from it to the next point of its line, and keeps
	 *  no point there (DreamCity::HangWires). */
	inline const FName Wire(TEXT("wire"));
	/** A street light's lamp: where light falls from at night (UDreamCityNightComponent). */
	inline const FName Light(TEXT("light"));
	/** A fare gate's way through, on a station hall's lot: the station keeps it (FDreamCityStation::Gates), as wide as its
	 *  Size. */
	inline const FName Gate(TEXT("gate"));

	/** A tree, at its root: where its leaves fall from in their season (UDreamCityLeavesComponent), the point's other tag its
	 *  kind (DreamCity::Season::Looks) and its Size its crown's width and height, cm. The bake marks every piece of a mesh a
	 *  slot tagged "tree" draws. */
	inline const FName Tree(TEXT("tree"));
	/** A traffic signal's head, which a street or corner profile marks where its lamps stand (DreamCitySignalLamps.h). */
	inline const FName Signal(TEXT("signal"));
	/** A screen's face, point("screen", Size = (w, h)): where a game may draw a live picture over the screen the kit draws,
	 *  its middle at the point, facing its way, as big as its Size (FDreamCityPoint::Size; Extras/DreamCityDreamGUI). */
	inline const FName Screen(TEXT("screen"));
	/** An advertisement's face, point("ad", Size = (w, h)): a picture of the city's adverts tables is shown there, its brand's
	 *  words written over it (DreamCity::Adverts; Grammar::AdTag). */
	inline const FName Ad(TEXT("ad"));
	/** A public speaker, point("speaker"): where a game may play what the city's speakers say -- its announcements, its
	 *  broadcasts -- facing its way (UDreamCityQuerySubsystem::PointsTagged). No place to go to. */
	inline const FName Speaker(TEXT("speaker"));
	/** The face of a street name plate: the bake writes the title of the road the point is kept with on it, facing its way,
	 *  and keeps no point there (DreamCity::Lettering). */
	inline const FName Name(TEXT("name"));
	/** The face of a stop sign: the bake writes the city's stop word on it, facing its way, and keeps no point there. */
	inline const FName Word(TEXT("word"));
	/** The face of a bus or tram stop's sign: the bake writes the title of the stop's line on it, facing its way, and keeps no
	 *  point there. */
	inline const FName Title(TEXT("title"));

	/** A stop sign's timetable's face, point("timetable", Size = ...): the bake writes its line's title and stops there, the
	 *  stop it stands at marked (DreamCity::Lettering::ShapeTimetable). */
	inline const FName Timetable(TEXT("timetable"));
	/** Something people do not step past from a sidewalk onto its road: a guard rail along the kerb, marked at its middle.
	 *  No way over the road away from its crossings is laid by one (FDreamCityWalkGraph), and it is no place to go to. */
	inline const FName Barrier(TEXT("barrier"));
}

/**
 * A place people and vehicles go to: as a grammar or a street profile marked it with point(...), or as the bake made it
 * where a lot marked none -- a door in the middle of a built lot's front, at its building's line, an entry in the middle of
 * each street side of open ground.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityPoint
{
	GENERATED_BODY()

	/** H(Instance, scope) of the point(...) that marked it; for one the bake made, of the scope "door[k]" or "entry[k]" of
	 *  its lot. */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	TArray<FName> Tags;

	/** Where it stands, cm. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	/** The way it faces, level: out of the building, from a seat. */
	UPROPERTY()
	FVector Forward = FVector::ForwardVector;

	/** How wide and how high a face it marks is, cm, as its point(..., Size = ...) said: a screen's or an ad's; none for anything
	 *  else. */
	UPROPERTY()
	FVector2D Size = FVector2D::ZeroVector;

	/** An ad's face (PointTags::Ad): the picture it shows, as DreamCity::Adverts chose it -- of the city's adverts tables
	 *  (FDreamCityExpansion::Adverts) the table, of its ads the ad, of the ad's versions the one; INDEX_NONE where it shows
	 *  none, and for anything else. */
	UPROPERTY()
	int32 AdTable = INDEX_NONE;

	UPROPERTY()
	int32 Ad = INDEX_NONE;

	UPROPERTY()
	int32 AdVersion = INDEX_NONE;

	/** The lot it is on; none for a street profile's. */
	UPROPERTY()
	FDreamCityId Lot;

	/** A street profile's: the road's sub-edge it was placed along; a corner profile's, the road whose end it stands nearer. */
	UPROPERTY()
	FDreamCityId Road;

	/** A corner profile's: the node of the junction whose corner it stands on. */
	UPROPERTY()
	FDreamCityId Junction;

	/** Made by the bake where none was marked. */
	UPROPERTY()
	bool bMade = false;

	/** A light's (PointTags::Light): how it shines at night, as its point(...) said -- unsaid, as the night's street lights. */
	UPROPERTY()
	FDreamCityLampLight Light;

	bool HasTag(const FName Tag) const
	{
		return Tags.Contains(Tag);
	}
};

/** One cell's map of where the ground's fallen leaves lie and how high it is there (DreamCityGroundLeaves.h), kept with the city
 *  apart from the rest of it: its pixels read only when asked for. */
struct FDreamCityGroundLeavesCell
{
	FIntPoint Cell = FIntPoint::ZeroValue;
	float Base = 0.0f;
	float Step = 1.0f;

	/** FDreamCityGroundLeavesMap::Encode's bytes, kept out of the city's own. */
	FByteBulkData Bytes;
};

UCLASS(BlueprintType)
class DREAMCITYELEMENTS_API UDreamCityData : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FString City;

	UPROPERTY()
	FDreamCityNetwork Network;

	/** The classes the roads of Network were built with, as the .dct declares them. */
	UPROPERTY()
	TArray<FDreamCityBakedRoadClass> RoadClasses;

	/** The junctions the .dct runs as it says, over their roads' classes, by node: indices into Network's nodes. */
	UPROPERTY()
	TMap<int32, EDreamCityControl> JunctionControls;

	/** Whether traffic keeps to the right (Drive = Right): a road's forward lanes lie on the right of the way it is drawn. */
	UPROPERTY()
	bool bKeepRight = true;

	/** How finely the meshes a bake makes of its cells build their distance fields (DistanceFields in the .dct). */
	UPROPERTY()
	EDreamCityDistanceFields DistanceFields = EDreamCityDistanceFields::Full;

	/** How brightly it gives light at night (Night = night(...) in the .dct): what its night component gives the materials and
	 *  the lights it stands (UDreamCityNightComponent). */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityNightLight NightLight;

	/** How busy its sidewalks are, one to the next (Crowd = crowd(...) in the .dct): what its places share a crowd out by
	 *  (FDreamCityPlaces::Density). */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityCrowdLevels Crowd;

	/** The root every seed of the city derives from (DreamCity::SeedFor), for what draws its randomness from identities
	 *  at run time as the bake did. */
	UPROPERTY()
	uint64 SeedRoot = 0;

	/** The class named Name, or null. */
	const FDreamCityBakedRoadClass* FindRoadClass(FName Name) const;

	/** The lanes of the roads, the movements through the junctions and the walkways of the streets (DreamCityTraffic.h). */
	UPROPERTY()
	FDreamCityTraffic Traffic;

	/** The rail lines and their stations (DreamCityTransit.h). */
	UPROPERTY()
	FDreamCityTransit Transit;

	UPROPERTY()
	TArray<FDreamCityBlock> Blocks;

	UPROPERTY()
	TArray<FDreamCityLot> Lots;

	/** The places its .dct names for a game to find, each bound to a lot (City.md, Anchors; DreamCity::Anchors::Find). */
	UPROPERTY()
	TArray<FDreamCityAnchor> Anchors;

	/** The tagged pieces the bake drew on its anchors' lots, for a story to find (City.md, Story pieces). */
	UPROPERTY()
	TArray<FDreamCityStoryPiece> StoryPieces;

	/** The lots it reserves for levels made by hand, each with where its level instance stands (City.md, Reserves). */
	UPROPERTY()
	TArray<FDreamCityReserve> Reserves;

	/** Its regions, as a game opens them to the player one after another, and the blockades where a way crosses from one
	 *  into another (City.md, Regions). None where its .dct names no region. */
	UPROPERTY()
	TArray<FDreamCityRegion> Regions;

	UPROPERTY()
	TArray<FDreamCityBlockade> Blockades;

	/** The round its ground of no region opens in -- past its edge, a block of none -- with the earliest of the regions beside
	 *  it (City.md, Regions; DreamCity::Regions::IsNoneOpen). INDEX_NONE where no region with a round is beside it, or it was
	 *  baked before this was kept: open always. */
	UPROPERTY()
	int32 NoneOpens = INDEX_NONE;

	/** The region each road's sub-edge is of, by identity: of a road between two regions, the one opening first. */
	UPROPERTY()
	TMap<FDreamCityId, FName> RoadRegions;

	UPROPERTY()
	TArray<FDreamCitySurfaceMesh> Surfaces;

	UPROPERTY()
	TArray<FDreamCityInstanceGroup> Instances;

	/** What the street profiles placed along the roads, grouped by mesh and materials as Instances are; each piece's lot
	 *  is the road's sub-edge. Drawn with the streets, never grown again, and out of reach of hand edits. */
	UPROPERTY()
	TArray<FDreamCityInstanceGroup> StreetPieces;

	/** The places people and vehicles go to (FDreamCityPoint): what the grammars and street profiles marked with point(...),
	 *  and the doors and entries the bake made where they marked none. Among them what is no place to go to, whose tags
	 *  DreamCity::Places::NotPlaces lists: a rail along a kerb, a signal head, a lamp -- a street's, or one over a shop's
	 *  front, on its lot -- that the night lights (UDreamCityNightComponent), and a screen's face. */
	UPROPERTY()
	TArray<FDreamCityPoint> Points;

	/** How its pieces are used (Kits.md, Interaction; DreamCityInteraction.h): every piece whose slot says how, and every point
	 *  a grammar marked for someone to use -- a seat, a lean, a lie, a use, a stand, which are kept here and not in Points --
	 *  each where the bake laid it, by cell. Empty for a city made before data version 48. */
	UPROPERTY()
	FDreamCityInteractionData Interaction;

	/** The lots let go of, apart from the rest: never in Surfaces or Instances. */
	UPROPERTY()
	TArray<FDreamCityDetachedLot> Detached;

	/** The lots' pieces the bake made of triangles, by identity: drawn so where a lot grows again (Runtime.md), as they
	 *  are in Surfaces. */
	UPROPERTY()
	TArray<FDreamCityMadePiece> MadePieces;

	/** Each building's masses as a baked city's far view draws them, a few upright boxes each (Far.md), in the order of their
	 *  lots: as its grammar left them, or, of a building it left none of, round its pieces. None in a city baked before they
	 *  were kept, whose far view draws its buildings round their pieces as it is loaded. */
	UPROPERTY()
	TArray<FDreamCityFarMass> FarMasses;

	/** The size of the cells FarMasses' cells are of, cm: the bake's. 0 where none were kept. */
	UPROPERTY()
	double FarMassCellSize = 0.0;

	/** Its ground as a baked city's far view draws it, out past the cells drawn now (Far.md): the topmost ground's height and
	 *  kind, sampled over the city. Empty in a city baked before it was kept, whose far view draws no ground. */
	UPROPERTY()
	FDreamCityFarGround FarGround;

	/** Its buildings' facades as its far view draws them (Far.md, Its facades): each box's runs of storeys alike, bottom to
	 *  top, its facade saying which (FDreamCityFarFacade::First, Runs); and their cards, each DreamCity::Far::CardTexels, G8 --
	 *  where the windows are in a cell -- those alike kept once. Empty in a city baked before they were kept, whose far view
	 *  draws its boxes in bands. */
	UPROPERTY()
	TArray<FDreamCityFarStoreys> FarStoreys;

	UPROPERTY()
	TArray<uint8> FarCards;

	/** The buildings' ways out and where they meet the streets, as the bake laid them: where a car leaves a garage onto
	 *  a road, where people step out of a door onto a sidewalk (DreamCityConnections.h). */
	UPROPERTY()
	TArray<FDreamCityConnection> Connections;

	/** Its shops' rooms, as the bake cut them (DreamCityRooms.h; City.md, Rooms): their outlines, their doors among Connections
	 *  and their staff doors, in the order of their lots. Their furniture is not kept: it grows near the player. */
	UPROPERTY()
	TArray<FDreamCityRoom> Rooms;

	/** Its life, as its .dct's life block gave it over the library's (DreamCityLife.h; Life.md): its shops' hours, its people's
	 *  routines, how full its parking is by the hour. Empty for a city made before shops were (data version Shops), which goes
	 *  by the library's (DreamCity::Life::LifeOf). */
	UPROPERTY()
	FDreamCityLife Life;

	/** Its shops, a lot each that has shops and a door into them, in the order of their lots: what each sells, when it is open,
	 *  its doors (DreamCityLife.h). Empty for a city made before shops were (DreamCity::Life::ShopsOf makes them up). */
	UPROPERTY()
	TArray<FDreamCityShop> Shops;

	/** Its shops by lot and by door, made the first time they are asked after each bake or read. Game thread only. */
	const FDreamCityShopsIndex& ShopsIndex() const;

	/** How many doors and driveways open onto each side of each road on the ground, by what the doors open into, as the bake
	 *  met them (DreamCityDoors.h): sorted by road and side, for DoorsAlong. */
	UPROPERTY()
	TArray<FDreamCityStreetDoors> StreetDoors;

	/** The doors and driveways along the side of Road -- its right as it runs from its start node, or its left -- null for a
	 *  road the asset has none of. */
	const FDreamCityStreetDoors* DoorsAlong(const FDreamCityId& Road, bool bRight) const;

	/** Its streets, sorted by identity, each with its name and how its doors are numbered, as the bake named them
	 *  (DreamCityNamedStreets.h; City.md, Streets and names). Empty for a city made before data version 49. */
	UPROPERTY()
	TArray<FDreamCityNamedStreet> Streets;

	/** Its districts' names, as its .dct declares them, in order: what a lot's District -- H(District, city, name), DreamCity::
	 *  DistrictId -- is called (DistrictName). Empty for a city baked before they were kept. */
	UPROPERTY()
	TArray<FName> DistrictNames;

	/** What the district District is called, by DistrictNames; none for one not declared -- a patch's, an infill's -- or a city
	 *  baked before they were kept. */
	FName DistrictName(const FDreamCityId& District) const;

	/** Its doors' addresses, and those of its lots with no door meeting a street (DreamCityAddresses.h; City.md, Addresses):
	 *  sorted by street -- an index into Streets -- then number, then sub; each lot's is its Address. Empty for a city made
	 *  before data version 49, whose lots have none. */
	UPROPERTY()
	TArray<FDreamCityAddress> Addresses;

	/** Its named streets by name, an index into Streets each -- of two of one name, the smaller identity's -- made the first
	 *  time it is asked after each bake or read. Game thread only. */
	const TMap<FString, int32>& StreetsByName() const;

	/** The ground round the buildings as the bake laid it (DreamCityYards.h): each lot's yards and ways out, and the courtyards
	 *  and spare land of its blocks, where their districts dress them, by identity. */
	UPROPERTY()
	TArray<FDreamCityYard> Yards;

	/** What the fills laid when it was baked, as keeping its small roads keeps them (FDreamCityLayout::Filled). */
	UPROPERTY()
	TArray<FDreamCityKeptStreet> FilledStreets;

	UPROPERTY()
	TArray<FDreamCityKeptArea> FilledAreas;

	/** Where its sunken roads and lines are open to the sky: what writing it into a landscape opens the landscape in. */
	UPROPERTY()
	TArray<FDreamCityOpenCut> Cuts;

	/** The overrides whose lot or piece the city no longer makes, by the identity each keeps, and the lot or piece each
	 *  follows: one like it where it stood. A plot whose claimed lot is gone follows it there too. */
	UPROPERTY()
	TMap<FDreamCityId, FDreamCityId> Followed;

	/** What its lots are grown with at run time. */
	UPROPERTY()
	FDreamCityExpansion Expansion;

	/** Its atlas of words (DreamCity::Words; FDreamCityExpansion::Words), as the editor saved it beside it when it baked it:
	 *  what its signs' and its ads' quads read their words from. None where it was baked with none. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TSoftObjectPtr<UTexture2D> WordAtlas;

	/** What its atlas of words was drawn from (DreamCity::Words::Fingerprint): a bake that lays out the same words does not
	 *  draw them again. */
	UPROPERTY()
	uint64 WordAtlasFingerprint = 0;

	/** Its atlas of plates (DreamCity::Words::LayPlates; FDreamCityExpansion::PlateGlyphs), saved beside it as its atlas of
	 *  words is, "<city>_Plates": what its plates' quads read their characters from. None where it was baked with none. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TSoftObjectPtr<UTexture2D> PlateAtlas;

	/** What its atlas of plates was drawn from (DreamCity::Words::PlateFingerprint). */
	UPROPERTY()
	uint64 PlateAtlasFingerprint = 0;

	/** Resources runtime drawing may load. Kept as real soft references outside the bulk data so the cooker follows
	 *  them even when no baked cell actor references their meshes or materials: among them what the modules name by path
	 *  alone (DreamCity::RuntimeAssets), the far view's masters too. */
	UPROPERTY()
	TArray<FSoftObjectPath> RuntimeAssets;

	/** Every source file read, with the fingerprint of its text when it was compiled. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TMap<FString, FString> Sources;

	/** What of its level it read when it was compiled, as its .dct names it -- "Folder/Label" of a spline, a folder of
	 *  them, its ground: what an editor follows to compile it again when the level changes. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FString> LevelPaths;

	/** What it read of its level when it was compiled, as one number: the editor tells the city fell behind its level when
	 *  what is there now no longer gives it (DreamCity::Project::LevelFingerprint). 0 compiled without a level. */
	UPROPERTY()
	uint64 LevelFingerprint = 0;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Errors = 0;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Warnings = 0;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FBox Bounds = FBox(ForceInit);

	/** Bumped by every bake, so an actor knows to draw again. */
	UPROPERTY()
	int32 Revision = 0;

	/** The data version it was made at: written as it is baked; for an asset saved before it was kept, the version that saved
	 *  it, as it is read (NoteRead). Kept as it is saved again -- by the cook too, which saves every package at its own
	 *  version -- so a packaged game knows what an older city lacks (MadeVersion). 0, never read nor baked. */
	UPROPERTY()
	int32 MadeAt = 0;

	/** What the city is to what grows and lies round it: where it has built, how far from that and from its edge a place is,
	 *  and the ground it draws (DreamCityEnvironment.h). */
	UPROPERTY()
	FDreamCityEnvironment Environment;

	/** Where its ground's fallen leaves lie near the camera and how high the ground is there, a map a cell where any gather, by
	 *  cell (DreamCityGroundLeaves.h): what its leaves' particles lie on, each read only when asked for. None for a city baked
	 *  before them. */
	TIndirectArray<FDreamCityGroundLeavesCell> GroundLeaves;

	/** Keeps Maps as the city's ground's, each apart from the rest of it. */
	void SetGroundLeaves(TConstArrayView<FDreamCityGroundLeavesMap> Maps);

	/** A cell's map's record, its pixels not read; none where the city has none for it. */
	const FDreamCityGroundLeavesCell* FindGroundLeaves(const FIntPoint& Cell) const;

	/** A cell's map, read now; false where the city has none for it. */
	bool ReadGroundLeaves(const FIntPoint& Cell, FDreamCityGroundLeavesMap& Out);

	virtual void Serialize(FArchive& Ar) override;

	/** The city's environment at a place: how built it is, how far from what is built and from the city's edge, the ground
	 *  the city draws there. Nothing built, and far, where the city was baked with none. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dream City|Environment")
	FDreamCityEnvironmentSample SampleEnvironment(FVector Location) const;

	/**
	 * The environment as a texture, for a material -- a landscape's, its grass's -- to read: red how built a place is, green
	 * how far from what is built as a share of Range, blue how far from the city's edge, 0.5 on it, less inside and more
	 * outside, as a share of twice Range, alpha whether the city draws ground. Its texture coordinates over the world are
	 * (X, Y) less Min, over Size (GetEnvironmentArea). None where the city was baked with no environment.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Environment")
	UTexture2D* MakeEnvironmentTexture(float Range = 10000.0f) const;

	/** The rectangle the environment covers, cm. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dream City|Environment")
	void GetEnvironmentArea(FVector2D& Min, FVector2D& Size) const;

	int32 InstanceCount() const;

	/** Whether an actor at ActorPath ("Folder/Label") is something it read: one of LevelPaths, or in a folder that is. */
	bool Reads(const FString& ActorPath) const;

	/** How many pieces the street profiles placed. */
	int32 StreetPieceCount() const;

	/** A lot by identity; INDEX_NONE when the city has none. */
	int32 FindLot(const FDreamCityId& Lot) const;

	/** A lot by identity, or, gone, the lot its override follows (Followed); INDEX_NONE when the city has neither. */
	int32 FindLotOrFollowed(const FDreamCityId& Lot) const;

	/** Whether a lot was let go of: it has an actor of its own, and nothing grows it again. */
	bool IsDetached(const FDreamCityId& Lot) const;

	/** The triangles the bake made a piece of, by its identity: null for a piece laid as an instance. */
	const TArray<FDreamCitySurfaceMesh>* FindMadePiece(const FDreamCityId& Instance) const;

	/** The city in square cells of CellSize (cm), the cell (0, 0) starting at the origin; only cells with something
	 *  in them, ordered by Y and then X. Surfaces keep their kind and material, and only the vertices they use; street
	 *  pieces stay apart from the lots'. */
	TArray<FDreamCityCell> SplitIntoCells(double CellSize) const;

	/** The cell a point lies in. */
	static FIntPoint CellOf(const FVector& Point, double CellSize);

	/** Rebuilds the cooker-visible resource list from the city and its expansion, without loading any resources. */
	void RebuildRuntimeAssets();

	/**
	 * Expansion as it is at this revision: one immutable copy shared by every PCG execution and runtime component that
	 * grows from it, which read it on worker threads while a bake replaces the asset's own. Game thread only. A new
	 * revision, a load or an undo makes a new copy; one still held stays as it was.
	 */
	TSharedRef<const FDreamCityExpansion> GetExpansionSnapshot() const;

	/**
	 * What its lots grow by, where they grow again from it -- at run time, in a level's PCG, into far cells: its expansion as
	 * it is (GetExpansionSnapshot), or, where its words are laid in an atlas but its WordAtlas is none or does not load, a
	 * copy of it with no atlas's cells nor its own materials for them, so every word is written as triangles in the
	 * material it was given (City.md, The atlas of words); and the same of its plates where its PlateAtlas is none or does
	 * not load (City.md, The atlas of plates). Game thread only.
	 */
	TSharedRef<const FDreamCityExpansion> GetExpansionToGrow() const;

	/** The data version what it holds was made at: MadeAt while it is as it was read, this build's once it is baked again or
	 *  when it was never read from a package; and the one this build writes. An asset made at an older one lacks what later
	 *  versions added, and a bake brings it up to date. */
	int32 MadeVersion() const;
	static int32 LatestVersion();

	/** Read from a package saved at data version SavedAt (PostLoad): as it is now, it was read; made at SavedAt where it
	 *  does not say what it was made at. */
	void NoteRead(int32 SavedAt);

	/** Whether it was made by a DreamCity that keeps what its fills laid (FilledStreets): one saved before has none to
	 *  keep, whatever its fills laid, until it is baked again. */
	bool KeepsFills() const;

	/**
	 * What this asset, made at data version Made, lacks that a bake now would give it: what later versions bake for every
	 * city, and what they bake from what this one has -- the lamps of its tunnels, the crossings of its rail lines on the
	 * ground, the portals of those under it, the places people wait at its bus stops, what it read of its level, the ways
	 * out of its lots, what its fills laid. What a later version bakes only for a city whose sources ask for it, it does
	 * not lack while its sources are as they were: they could not have asked then. Nothing lacking, the asset is up to
	 * date, older as it is, and saving it again writes it at the latest version.
	 */
	TArray<FString> LackingSince(int32 Made) const;

	virtual void PostLoad() override;

	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

#if WITH_EDITOR
	virtual void PostEditUndo() override;
#endif

private:
	/** Where each cell's map is in GroundLeaves. */
	TMap<FIntPoint, int32> GroundLeavesAt;

	mutable TSharedPtr<const FDreamCityExpansion> ExpansionSnapshot;
	mutable int32 ExpansionSnapshotRevision = INDEX_NONE;

	/** StreetsByName, and the revision and the count of streets it was made at. */
	mutable TMap<FString, int32> StreetNames;
	mutable int32 StreetNamesRevision = INDEX_NONE;
	mutable int32 StreetNamesCount = INDEX_NONE;

	/** ShopsIndex, as made last. */
	mutable FDreamCityShopsIndex Shopping;

	/** The revision it was read at: another, it has been baked since, and holds what this build makes (MadeVersion). */
	int32 ReadRevision = INDEX_NONE;
};

namespace DreamCity
{
	/** The material a surface asks for: a building surface the one its grammar named, a street surface the city's for its
	 *  kind or else the plugin's, /DreamCity/Materials/Streets/MI_<Kind>. Whoever draws it falls back when the path does
	 *  not load. */
	DREAMCITYELEMENTS_API FString SurfaceMaterialPath(const FDreamCitySurfaceMesh& Surface);

	/** The ends of the roads at a node as its junction is drawn to meet them: each road's carriageway's and sidewalks' corners
	 *  where it is cut there, at their heights. */
	DREAMCITYELEMENTS_API TArray<FVector> JunctionCuts(const FDreamCityLayout& Layout, int32 Node);

	/** How thick an overhead wire is drawn, cm, round how many sides, and how far apart its joints are along it at most. */
	inline constexpr double WireRadius = 1.5;
	inline constexpr int32 WireSides = 6;
	inline constexpr double WireJoint = 100.0;

	/** An overhead wire drawn as a thin tube along the curve it hangs in, its texture running along it in centimetres. */
	DREAMCITYELEMENTS_API void AddWire(FDreamCitySurfaceMesh& Mesh, const FDreamCityWire& Wire);

	/** A ring of a junction at the heights it is drawn at: a corner that is one of Cuts at its height, those between two such
	 *  graded along the ring between them; with none, each corner on the face, at DefaultAt. */
	DREAMCITYELEMENTS_API TArray<double> GradedRingHeights(TConstArrayView<FVector2D> Ring, TConstArrayView<FVector> Cuts, TFunctionRef<double(const FVector2D&)> DefaultAt);

	/** A fingerprint of everything surfaces are drawn from: their kinds and materials, their triangles, and what a mesh
	 *  authored once a surface keeps it. */
	DREAMCITYELEMENTS_API uint64 SurfacesFingerprint(TConstArrayView<FDreamCitySurfaceMesh> Surfaces);

	/** A fingerprint of what surfaces draw, whatever order their triangles, or the surfaces themselves, come in: each
	 *  triangle's corners -- where they are, their texture coordinates, and what a mesh authored -- in its kind and material.
	 *  A square of a city made again where nothing changed but the order of what lies in it, as when a road elsewhere moves,
	 *  keeps it: the preview does not draw it again, nor a cell bake it again. */
	DREAMCITYELEMENTS_API uint64 SurfacesContentFingerprint(TConstArrayView<FDreamCitySurfaceMesh> Surfaces);

	/** The engine's unit cube: what a piece with no mesh is drawn as, made its slot's box. */
	inline const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");

	/**
	 * What the modules draw a city with that they name by path alone, so that a packaged game has them (Project.md,
	 * Packaging): no map refers to them, and the cook takes only what is referred to. Each module that loads such an asset
	 * as a city is drawn names it here as it starts -- Name adding each path, a package's or an object's -- and every city's
	 * RuntimeAssets keeps them (UDreamCityData::RebuildRuntimeAssets), as its asset is saved, and loaded to be cooked. None
	 * takes a module's names away.
	 */
	namespace RuntimeAssets
	{
		using FNames = TFunction<void(const UDreamCityData& City, TFunctionRef<void(const FString& Path)> Name)>;
		DREAMCITYELEMENTS_API void SetNames(FName Module, FNames Names);

		/** What a city is drawn with that code names by path alone, as RuntimeAssets keeps it: the far view's masters (of a city
		 *  with lots), the words' materials where a city names none, the time of day's collection, and what each module names. */
		DREAMCITYELEMENTS_API TSet<FSoftObjectPath> NamedFor(const UDreamCityData& City);
	}

	/** The object a path names, as a loader takes it: "/Game/Kit/MI_Brick" is "/Game/Kit/MI_Brick.MI_Brick"; a path that
	 *  names its object, or none, is kept. */
	DREAMCITYELEMENTS_API FString ObjectPathOf(const FString& Path);

	/** The object a piece's mesh names, as a loader takes it: "/Game/Kit/SM_Wall" is "/Game/Kit/SM_Wall.SM_Wall", and no
	 *  mesh is BoxMesh. */
	DREAMCITYELEMENTS_API FString MeshObjectPath(const FString& Mesh);

	/** Draws a group's mesh with its materials: each material slot given one is set to it, where it loads; the others
	 *  keep the mesh's own. */
	DREAMCITYELEMENTS_API void ApplyMaterials(UMeshComponent& Component, TConstArrayView<FString> Materials);

	/** Gives an instanced mesh's instances from First on their tints, as custom data 0 to 2 where a material reads them,
	 *  white past the end of Tints, their grime and rise, as custom data 3 and 4, none past the end of Grimes, and their
	 *  windows' light, as custom data 5 to 7, none past the end of Lights. A mesh given tints for the first time carries three
	 *  floats of custom data from then on, given grime five, and given light eight, the instances it had white, clean and
	 *  unlit. Nothing when all are empty and the mesh carries none. */
	DREAMCITYELEMENTS_API void ApplyCustomData(UInstancedStaticMeshComponent& Component, int32 First, TConstArrayView<FVector3f> Tints,
		TConstArrayView<FVector2f> Grimes = TConstArrayView<FVector2f>(), TConstArrayView<FVector3f> Lights = TConstArrayView<FVector3f>());

	/** Draws an instanced mesh as a group's pieces are drawn where it says they are decals: nothing collides with it and it
	 *  casts no shadow. */
	DREAMCITYELEMENTS_API void ApplyDecal(UInstancedStaticMeshComponent& Component, bool bDecal);

	/** A group's pieces drawn CullDistance near at most, fading out over the last RaisedFade of it, and kept out of what is drawn
	 *  for them far off (HLOD); none of it for a CullDistance of none. */
	DREAMCITYELEMENTS_API void ApplyCullDistance(UInstancedStaticMeshComponent& Component, float CullDistance);

	/** An instanced mesh of pieces drawn by day alone or by night alone: switched with its world's night
	 *  (UDreamCityShownSubsystem) from now on, as it is now, and kept out of HLODs, which cannot switch. Always: nothing. */
	DREAMCITYELEMENTS_API void ApplyShown(UPrimitiveComponent& Component, EDreamCityShown Shown, uint8 Rounds = 0);

	/**
	 * The layout's ground and streets as triangles: each block's land a little below the streets, its back alleys
	 * paved just above it; carriageways, sidewalks, crossings, medians and junction faces from the shaped streets, each
	 * road's strips keeping their texture coordinates; paint as thin strips a little above; and town walls, standing
	 * their height from below the ground, or laid on it where their grammars build them. Given a cache, a junction
	 * whose face and cuts are as they were is taken from it instead of being triangulated again; the surfaces come out
	 * the same to the bit. Into OutCuts, where given, where the sunken roads and lines are open to the sky (OpenCuts).
	 */
	/** The height a block's land is drawn at on flat ground: the mean of the heights along the roads round it, a kerb above
	 *  them where they have sidewalks, and a little below, cm. */
	DREAMCITYELEMENTS_API double BlockLandHeight(const FDreamCityLayout& Layout, int32 Block);

	/** The height open ground -- a plaza, a square, a park not cut into terraces -- is drawn at, at a point of the block it
	 *  lies in: the ground fitted to the streets there where the city has ground of its own, else its block's land; a little
	 *  above either, cm. */
	DREAMCITYELEMENTS_API double OpenGroundHeight(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Ground, int32 Block, const FVector2D& Point);

	DREAMCITYELEMENTS_API void BakeStreets(const FDreamCityLayout& Layout, TArray<FDreamCitySurfaceMesh>& OutSurfaces, FDreamCityBakeCache* Cache = nullptr,
		TArray<FDreamCityOpenCut>* OutCuts = nullptr);
}
