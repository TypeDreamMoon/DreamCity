// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityKit.h"
#include "DreamCityLot.h"

/**
 * What a street or corner profile reads as field.<Name>: a city's fields where a place is, as a road of a class on a layer
 * sees them -- what was painted over them, what stands there, the road's class, the block, each field's default
 * (FDreamCityFields); and what ground dressed as a lot of its own reads, as the lot has them. Read from any thread while
 * roads are dressed.
 */
class IDreamCityFields
{
public:
	virtual ~IDreamCityFields() = default;

	/** The field's value at a point of the world for a road of Class on Layer: an amount, or a kind's number. False for a
	 *  field the city does not have. */
	virtual bool Sample(FName Field, const FVector& Point, FName Class, int32 Layer, double& OutValue) const = 0;

	/** The field's value as a lot has it, for a grammar to read as field.<Name> (FDreamCityLot::Fields). False for a field the
	 *  city does not have. */
	virtual bool SampleLot(FName Field, const FDreamCityLot& Lot, double& OutValue) const = 0;
};

/** What near.<what> measures to, in a street, corner or gore profile. */
enum class EDreamCityNear : uint8
{
	/** The stretch of sidewalk a way out of a building on foot crosses, street line to kerb. */
	Door,
	/** A driveway, street line to carriageway. */
	Drive,
	/** A crossing, at a junction or between two: 0 on it. */
	Crossing,
	/** The stretch of sidewalk a bus or tram stop takes: 0 on it. */
	Stop,
	/** A junction's face: 0 on it. */
	Junction,
	/** Where a station's way down or up meets the street: a lift's door, or the station itself. */
	Station,
};

/**
 * What a profile or a grammar of open ground or of yards reads as near.<what>: how far in plan a place is from the nearest of
 * what the city made before its streets were dressed -- ways out, crossings, stops, junctions, stations -- as a road on Layer
 * sees them, cm; NearReach where none is nearer. And as vista, how long a straight run of street looks at a place. Read from
 * any thread while the dressing is laid.
 */
class IDreamCityNodes
{
public:
	virtual ~IDreamCityNodes() = default;

	virtual double Near(EDreamCityNear What, const FVector& Point, int32 Layer) const = 0;

	/** How conspicuous a place is, cm: of the ends of the views down the city's streets on Layer (FDreamCityNodes), the most
	 *  any gives it -- its weight, the length of the straight run looking at it, in full within VistaNear of it and less
	 *  farther, to nothing at twice that; 0 where none is so near. */
	virtual double Vista(const FVector& Point, int32 Layer) const = 0;
};

namespace DreamCity
{
	/** How far near.<what> looks, and what it reads with nothing so near, cm. */
	inline constexpr double NearReach = 20000.0;

	/** Within how far of the end of a view down a street vista reads its weight in full, cm; it fades to 0 at twice that. */
	inline constexpr double VistaNear = 800.0;
}

/** What a hole in a room's wall is for: a window's glass, a door of its shop, or its staff's door -- what lining(Window, Door,
 *  Staff) grows in it; keep keeps the ground before a door of either kind clear. */
enum class EDreamCityGrammarHoleKind : uint8
{
	Window,
	Door,
	Staff,
};

/** A hole in a wall of a room a room grammar furnishes: on which edge of its floor, how far along it from the edge's start and
 *  how high over the floor, cm; and what it is for. */
struct FDreamCityGrammarHole
{
	int32 Edge = INDEX_NONE;
	FVector2D Along = FVector2D::ZeroVector;
	FVector2D Rise = FVector2D::ZeroVector;
	EDreamCityGrammarHoleKind Kind = EDreamCityGrammarHoleKind::Window;
};

/** The room a room grammar furnishes (FDreamCityGrammarIR::bRoom), its floor the lot's footprint: its identity, which what is
 *  laid in it hangs off instead of a building's; the holes in its walls, which lining leaves open, and per wall -- each edge of
 *  the footprint -- how far behind it its lining lies, cm: as far as a front wall's facade stands behind it;
 *  its main door's middle at its front, world, and the way into the room from it; and its floor's middle. */
struct FDreamCityGrammarRoomSpace
{
	FDreamCityId Id;
	TArray<FDreamCityGrammarHole> Holes;
	TArray<double> Behind;
	FVector2D Door = FVector2D::ZeroVector;
	FVector2D Inward = FVector2D::ZeroVector;
	FVector2D Middle = FVector2D::ZeroVector;
};

struct FDreamCityExpandOptions
{
	/** The symbol the lot starts as; none means the grammar's own start symbol (Lot). */
	FName Start;

	/** The room a room grammar furnishes, its lot the room's floor; none for any other. Not owned. */
	const FDreamCityGrammarRoomSpace* Room = nullptr;

	/** Fill FDreamCityGrammarInstance::Path and FDreamCityGrammarPolygon::Path. */
	bool bRecordPaths = false;

	/** Fill FDreamCityGrammarOutput::Scopes. */
	bool bRecordScopes = false;

	/**
	 * For an offline render rather than a game: a tiling lays its pieces even where its slot names a Flat material, and
	 * a cell its polygon's edge crosses is a piece cut to the polygon (FDreamCityGrammarInstance::Clip) rather than a
	 * flat polygon.
	 */
	bool bOffline = false;

	/** Past this many scopes, or this many kit pieces, expansion stops with an error and the lot is left empty: a
	 *  grammar that runs away on a lot it was not written for builds nothing rather than millions of pieces. */
	int32 MaxScopes = 1 << 20;
	int32 MaxInstances = 1 << 18;

	/** The city's fields, for a profile's field.<Name>; none, and every field reads 0 with a warning. Not owned. */
	const IDreamCityFields* Fields = nullptr;

	/** What the city made before its streets were dressed, for a profile's near.<what>; none, and each reads
	 *  DreamCity::NearReach. Not owned. */
	const IDreamCityNodes* Nodes = nullptr;

	/** For a yard grammar: the yard's values, its yard.<name> by DreamCity::YardValues; for a room grammar, the room's, its
	 *  room.<name> by DreamCity::RoomValues. Not owned. */
	const TMap<FName, double>* Values = nullptr;
};

/** What a street profile reads of the road it dresses, as road.<name>: centimetres for lengths. */
namespace DreamCity::RoadValues
{
	/** The carriageway, kerb to kerb. */
	inline const FName Width = TEXT("width");

	/** Kerb to street line on each side. */
	inline const FName Sidewalk = TEXT("sidewalk");

	/** Lanes in all, and those travelling towards the road's end node and towards its start. */
	inline const FName Lanes = TEXT("lanes");
	inline const FName Forward = TEXT("forward");
	inline const FName Backward = TEXT("backward");

	/** The raised strip between the two directions; 0 for a painted line. */
	inline const FName Median = TEXT("median");

	/** The piece of road dressed, along its centreline. */
	inline const FName Length = TEXT("length");

	/** 0 on the ground, above it for raised roads, below for sunken ones. */
	inline const FName Layer = TEXT("layer");

	/** 1 where the road has a title to write on its name plates, else 0. */
	inline const FName Titled = TEXT("titled");

	/** How wide the strip by each kerb cars park in is, as the road's class says; 0 where nobody parks. */
	inline const FName Parking = TEXT("parking");

	/** How steeply the piece of road climbs the way the profile runs along it, from its start to its end, per cent. */
	inline const FName Grade = TEXT("grade");

	/** How far along the road, the way the profile runs along it, the piece starts from where the road does: what paving laid
	 *  along the whole road is measured from, and the scatters over the piece are laid from. */
	inline const FName U = TEXT("u");

	/** How many doors open onto the side of the road the scope is on, to 100 m of its street line -- of them those into shops
	 *  and into homes -- and how many garages' driveways (DreamCityDoors.h). */
	inline const FName Doors = TEXT("doors");
	inline const FName ShopDoors = TEXT("shop_doors");
	inline const FName HomeDoors = TEXT("home_doors");
	inline const FName Drives = TEXT("drives");

	/** How far the city lets the street advertise where the scope lies: its field Advertising there (City.md, Adverts) -- 1
	 *  Strict, 2 General, 3 Showcase -- read whether or not the city declares the field, 0 where it does not. */
	inline const FName Advertising = TEXT("advertising");

	/** A value a piece of road gives each of its sides apart, Name on the right -- the side X starts from -- or on the left:
	 *  road.<Name> reads the one on the side the middle of the scope's box lies on. */
	DREAMCITYGRAMMAR_API FName OnSide(FName Name, bool bRight);
}

/** What a street profile measures from the middle of a scope's box across its road, as dist.<name>, cm. A grammar measures
 *  in plan to the nearest edge of its lot of a face category or with a tag, as dist.Front or dist.wall. */
namespace DreamCity::ScopeDistances
{
	/** To the nearer kerb: an edge of the carriageway, or the kerb a corner or a stop runs along. */
	inline const FName Kerb = TEXT("kerb");

	/** To the nearer street line. */
	inline const FName Line = TEXT("line");
}

/**
 * What a corner profile reads of the corner it dresses, as corner.<name>: centimetres for lengths, degrees for angles. A
 * corner runs along its kerb from where the first road's kerb meets the junction to where the last road's does, the junction
 * on its left and the sidewalk on its right (FDreamCityCornerPiece).
 */
namespace DreamCity::CornerValues
{
	/** Along the kerb, from the first road's cut to the last's. */
	inline const FName Length = TEXT("length");

	/** Kerb to street line: the narrower of the two roads' sidewalks. */
	inline const FName Sidewalk = TEXT("sidewalk");

	/** How many roads meet at the junction. */
	inline const FName Legs = TEXT("legs");

	/** Which of the junction's corners it is, counted round it from 0 to legs - 1 the way its roads come round: every other one
	 *  is 0, 2, ..., two diagonally across a crossroads. */
	inline const FName Number = TEXT("number");

	/** 1 where the junction has traffic lights, else 0. */
	inline const FName Signals = TEXT("signals");

	/** How wide the corner opens between its two roads: 90 at a square corner, more than 180 outside a bend, 360 round a
	 *  dead end. */
	inline const FName Angle = TEXT("angle");

	/** The two roads' classes' ranks. */
	inline const FName FirstRank = TEXT("first_rank");
	inline const FName LastRank = TEXT("last_rank");

	/** The lanes on the corner's side of each road that run into the junction: where traffic arrives by the corner. */
	inline const FName FirstIn = TEXT("first_in");
	inline const FName LastIn = TEXT("last_in");

	/** 1 where each of the two roads has a title to write on its name plates, else 0. */
	inline const FName FirstTitled = TEXT("first_titled");
	inline const FName LastTitled = TEXT("last_titled");

	/** How each of the two roads comes into the junction (DreamCity::JunctionRules): 0 on its way, 1 giving way, 2 stopping
	 *  first, 3 by lights. */
	inline const FName FirstControl = TEXT("first_control");
	inline const FName LastControl = TEXT("last_control");

	/** 1 where traffic coming in by each of the two roads is to be shown which way leads where -- its class says Directions,
	 *  it comes in by the corner and the junction has three roads or more -- else 0 (Grammar.md, Direction signs). */
	inline const FName FirstDirections = TEXT("first_directions");
	inline const FName LastDirections = TEXT("last_directions");

	/** How long each of the two roads runs from this junction's crossing to the next junction's, cm: what its road.length
	 *  reads there. What stands back along a road from the corner -- a direction sign 12 m before the junction -- stands on
	 *  it only where it runs so far. */
	inline const FName FirstLength = TEXT("first_length");
	inline const FName LastLength = TEXT("last_length");

	/** 1 where a row of short posts is to stand along the kerb round the corner -- the class of either of its two roads says
	 *  CornerPosts, the junction has three roads or more and the corner opens less than 150 degrees, one traffic turns
	 *  round -- else 0 (Grammar.md, Corner profiles). */
	inline const FName Posts = TEXT("posts");
}

/**
 * What a gore profile reads of the gore it dresses, as gore.<name>: centimetres for lengths, degrees for angles. A gore runs
 * from where two roads' facing edges part out to its nose, where they are 3 m apart (FDreamCityGore).
 */
namespace DreamCity::GoreValues
{
	/** Along its middle from where its sides part to its nose, less the parapet across the nose of one on a deck. */
	inline const FName Length = TEXT("length");

	/** Across its nose. */
	inline const FName Width = TEXT("width");

	/** How wide it opens between its sides. */
	inline const FName Angle = TEXT("angle");

	/** 1 where traffic beside it runs out along it towards its nose -- a road parting from another -- so that the nose faces
	 *  it; 0 where the two join. */
	inline const FName Faced = TEXT("faced");

	/** 0 on the ground, above it on a deck, below it for sunken roads. */
	inline const FName Layer = TEXT("layer");
}

/**
 * What a yard grammar reads of the yard, way out or piece of open land it dresses, as yard.<name>: centimetres for lengths,
 * square centimetres for areas. A yard's scope starts at its outer edge -- along its street, else its lot's line -- X along it
 * and Y in from it (DreamCityYards.h).
 */
namespace DreamCity::YardValues
{
	/** How much ground it is. */
	inline const FName Area = TEXT("area");

	/** How far it reaches in from its outer edge: a front yard's from the street to the building, a side yard's how wide the
	 *  gap between the building and the lot's line is; a way's, how far it runs out from its door. */
	inline const FName Depth = TEXT("depth");

	/** How long it runs along its outer edge; a way's, how wide it is. */
	inline const FName Length = TEXT("length");

	/** How many ways out open onto it. */
	inline const FName Doors = TEXT("doors");

	/** 1 where it faces a street or open public ground, else 0. */
	inline const FName Street = TEXT("street");

	/** A way's: 1 where it meets a street, else 0. */
	inline const FName Connected = TEXT("connected");
}

/** What a room grammar reads of the shop's room it furnishes, as room.<name>: centimetres for lengths. */
namespace DreamCity::RoomValues
{
	/** How high it is. */
	inline const FName Height = TEXT("height");

	/** How long its front is, all its front walls together, and how deep it runs from its front to its back wall. */
	inline const FName Width = TEXT("width");
	inline const FName Depth = TEXT("depth");

	/** How far its main door's middle stands along the wall it is in, from the wall's left end seen from inside: its X on the
	 *  face of that wall, the first Front face, as comp(Faces) gives it. */
	inline const FName DoorX = TEXT("door_x");

	/** How wide its main door's hole is. */
	inline const FName DoorWidth = TEXT("door_width");

	/** How many doors of its shop open into it. */
	inline const FName Doors = TEXT("doors");

	/** How long its longest back wall is; 0 where it has none -- a shop glazed all round. */
	inline const FName Back = TEXT("back");
}

/** The symbols a yard grammar's yards start as, one for each kind of ground: a yard without its symbol is not dressed. */
namespace DreamCity::YardStarts
{
	inline const FName FrontYard = TEXT("FrontYard");
	inline const FName SideYard = TEXT("SideYard");
	inline const FName BackYard = TEXT("BackYard");
	inline const FName CornerYard = TEXT("CornerYard");
	inline const FName Courtyard = TEXT("Courtyard");
	inline const FName Spare = TEXT("Spare");
	inline const FName Door = TEXT("Door");
	inline const FName Drive = TEXT("Drive");
	/** A gap between lots': GapYard, not Gap, a name the library's yards give a part of a side yard, so that no piece of one is
	 *  named anew. */
	inline const FName Gap = TEXT("GapYard");

	inline TConstArrayView<FName> All()
	{
		static const FName Names[] = { FrontYard, SideYard, BackYard, CornerYard, Courtyard, Spare, Door, Drive, Gap };
		return Names;
	}
}

/**
 * A piece of road as a street profile sees it, straightened: a footprint scope with X across the road, from the street
 * line on a driver's right to the one on the left, Y along it from where the piece starts, and Z up; its origin where X
 * and Y start. Whoever lays the profile along the road bends what it places back onto the road's centreline.
 */
/** What a way out along a road opens from, as occupy(Of) reads it. */
enum class EDreamCityWayKind : uint8
{
	Other,
	Shop,
	Home,
	Drive,
};

/** A way out along a road, where its path crosses the street line: Along the section's Y, its width, on a driver's right or
 *  left as the section runs, what it opens from, and its identity; and what lot.* reads on the ground its door holds, the
 *  values of the lot it leads out of (DreamCity::Grammar::LotValuesOf) -- none where it leads out of none. */
struct FDreamCitySectionWay
{
	FDreamCityId Id;
	double Along = 0.0;
	double Width = 0.0;
	bool bRight = true;
	EDreamCityWayKind Kind = EDreamCityWayKind::Other;
	TMap<FName, double> LotValues;
};

struct FDreamCityRoadSection
{
	/** Every scope's identity hangs off it, H(Scope, Id, path): the sub-edge the piece lies on. */
	FDreamCityId Id;

	/** Every scope's stream is seeded from it, H(seed, Seed, path), and each palette is drawn once per piece from it. */
	uint64 Seed = 0;

	/** Street line to street line, and along the centreline, cm. */
	double Width = 0;
	double Length = 0;

	/** road.<name>, by the names DreamCity::RoadValues gives; for a corner, corner.<name>, by DreamCity::CornerValues; for a
	 *  gore, gore.<name>, by DreamCity::GoreValues. */
	TMap<FName, double> Values;

	/** The road the section is laid along, world space: its centreline from the section's start to its end, a joint to
	 *  each point with its distance along it (so the section's Y), and from the centreline out to the street line on a
	 *  driver's right, where the section's X starts. A piece laid with Fit = Deform is bent along it; with no road, or
	 *  one that runs straight and level, Deform is Stretch. */
	FDreamCityDeformCurve Road;
	double Right = 0;

	/** How high a sidewalk stands above the carriageway, cm, and where across the section the carriageway lies, from RoadFrom
	 *  to RoadTo: what a profile lays in a box whose middle is off the carriageway stands on a sidewalk, Kerb higher -- a
	 *  piece and the points laid with it alike. A corner's section is sidewalk all across, and has no carriageway. */
	double Kerb = 0;
	double RoadFrom = 0;
	double RoadTo = 0;

	/** The road's class and its layer -- 0 on the ground -- as the city's fields see them (FDreamCityExpandOptions::Fields):
	 *  what the class gives a field, and which layer's paint lies over it. */
	FName Class;
	int32 Layer = 0;

	/** A road's: its ways out, connected, along it, in no order; none for a corner, a gore, a bridge or a stop. */
	TArray<FDreamCitySectionWay> Ways;
};

namespace DreamCity::Grammar
{
	/**
	 * Expands one lot with one grammar and one kit.
	 *
	 * A pure function of its inputs: no shared state is read or written, so any number of lots may expand at once on
	 * any threads, and the same inputs give the same output to the bit. Randomness comes only from the scopes' own
	 * streams, seeded from the building's seed (or a shared wall's) and the scope path.
	 */
	DREAMCITYGRAMMAR_API FDreamCityGrammarOutput Expand(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * Expands one lot as Expand does, with what a .dct's variant lays on it beside (City.md, Variants): the pieces of its own
	 * grammar shown in the rounds its VariantGrammar leaves it, the variant's in VariantRounds, an overlay's over them in
	 * OverlayRounds -- each a piece's own Rounds kept within those. Only pieces are taken from a variant or an overlay: the lot's
	 * footprint, rooms, walks, points and the rest are its own grammar's. Both are grown with Kit, the lot's grammar's, under
	 * identities of their own. FindGrammar finds a grammar by name; a name it does not find lays nothing.
	 */
	DREAMCITYGRAMMAR_API FDreamCityGrammarOutput ExpandLot(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		TFunctionRef<const FDreamCityGrammarIR*(FName)> FindGrammar, const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * Expands one piece of road with one street profile and its kit, as Expand does a lot: the same interpreter, a pure
	 * function of its inputs. What it places is in the section's straightened frame; a piece laid with Fit = Deform
	 * along the section's road names the entry of the output's Deforms (FDreamCityGrammarDeform) that bends its mesh.
	 * A section narrower than the profile's MinWidth is skipped with a warning; a split(X) that gives no Fit takes the
	 * profile's Align.
	 */
	DREAMCITYGRAMMAR_API FDreamCityGrammarOutput ExpandProfile(const FDreamCityRoadSection& Section, const FDreamCityGrammarIR& Profile, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/** Every lot.<name> a lot has, as a grammar growing it reads them: what zoning set, and over what it did not, what is
	 *  measured from its footprint -- area, frontage, depth, corner, inner. */
	DREAMCITYGRAMMAR_API TMap<FName, double> LotValuesOf(const FDreamCityLot& Lot);

	/** The field a piece that says no Grime is as grimy as its place is let go by: 1 - field.Upkeep (City.md, The district's
	 *  character). */
	inline const FName UpkeepField = TEXT("Upkeep");

	/** The field a lot's lot.advertising is written from (City.md, Adverts). */
	inline const FName AdvertisingField = TEXT("Advertising");

	/** The city's fields a grammar reads, each once, sorted -- the seasons it reads (season.<Season>) among them, and Upkeep too
	 *  where one of its meshes says no Grime: what a lot it grows must have in FDreamCityLot::Fields before it grows. */
	DREAMCITYGRAMMAR_API TArray<FName> FieldsRead(const FDreamCityGrammarIR& Grammar);

	/** Whether a grammar reads near.* or vista: what a building's grammar cannot, its building being built before the city
	 *  knows its ways out. */
	DREAMCITYGRAMMAR_API bool ReadsNodes(const FDreamCityGrammarIR& Grammar);

	/** The identity of a scope: H(Scope, root, path), root being the building, a shared wall or a road. */
	DREAMCITYGRAMMAR_API FDreamCityId ScopeId(const FDreamCityId& Root, FStringView Path);

	/** The identity of the instance a terminal scope emits: H(Instance, scope). */
	DREAMCITYGRAMMAR_API FDreamCityId InstanceId(const FDreamCityId& Scope);

	/**
	 * Where mesh(...) puts a kit piece in a box of its scope, in the scope's own axes: the mesh's origin, where the slot's
	 * pivot puts it, and the scale along the scope's axes that Fit gives the piece -- stretched to the box on each axis
	 * it has extent along, at its own size, or centred. Mirror flips it along X within the box; Across stands it at its
	 * own width that far along what the box leaves it (mesh(..., Place)); Offset moves it last (mesh(..., Offset)). The
	 * interpreter places every piece through it, and a tool that shows where a piece goes calls it too; the scope's
	 * frame then turns the transform into the world.
	 */
	DREAMCITYGRAMMAR_API FTransform PlaceInBox(const FVector& BoxOrigin, const FVector& BoxSize, const FDreamCityKitSlot* Slot, EDreamCityMeshFit Fit, bool bMirror = false,
		TOptional<double> Across = TOptional<double>(), const FVector& Offset = FVector::ZeroVector);
}

/**
 * A building's windows as they are lit at night: what the part of the building a window is in is for, as its material reads it
 * (Kits.md, Lit windows) -- a shop's front low on a building that has shops, else what its lot is for -- and two randoms, its
 * building's and its own, from their identities alone, so the same window of the same building is lit alike every time it is
 * grown.
 */
namespace DreamCity::Windows
{
	inline constexpr float Home = 1.0f;
	inline constexpr float Shop = 2.0f;
	inline constexpr float Office = 3.0f;
	inline constexpr float Other = 4.0f;

	/** What a piece's light's X says of a piece shown while its lot's shop is shut, and of one shown while it is open
	 *  (EDreamCityShown::Closed, Open; Life.md, Shutters): its Z its shop's hours once the bake gives it them, 0 before. */
	inline constexpr float WhileShut = 5.0f;
	inline constexpr float WhileOpen = 6.0f;

	/** What a kit slot's Tags or a rule's say of a piece that is a window. */
	inline const FName Tag = TEXT("window");

	/** How high a shop's front reaches over its building's foot, cm: a window lower on a building that has shops is a shop's. */
	inline constexpr double ShopFront = 450.0;

	/** What a lot's Use says it is for: Shop, Home, Office. */
	inline const FName ShopUse = TEXT("Shop");
	inline const FName HomeUse = TEXT("Home");
	inline const FName OfficeUse = TEXT("Office");

	/** What the part of Lot's building a window Rise cm over its foot is in is for: a shop's front where the lot has shops --
	 *  its Use Shop, or lot.shops above 0 -- and the window is lower than ShopFront; else Home for a home or a shop's upper
	 *  floors, Office for an office, Other for anything else or nothing. */
	DREAMCITYGRAMMAR_API float UseOf(const FDreamCityLot& Lot, double Rise);

	/** How high a home's floor is, and how wide a household of it is along its building, cm: its windows lit together. */
	inline constexpr double HouseholdStorey = 320.0;
	inline constexpr double HouseholdWidth = 800.0;

	/**
	 * The random of the household a home's window at Location (the city's, cm), Rise cm over its building's foot, is of: of its
	 * building, its floor and which HouseholdWidth across the city's plan it stands in -- in 32-bit integers alone, so that a
	 * shader -- a far view's -- works out the same from what it has (HouseholdRandom; as material code, DreamCity::Night::
	 * HouseholdCode):
	 *
	 *   B = uint(BuildingRandom * 16777216)          its building's random, the window's light's Y (24 bits, exactly)
	 *   F = uint(floor(max(Rise, 0) / 320))           its floor, HouseholdStorey to a floor
	 *   X = uint(int(floor(Location.x / 800)))        which HouseholdWidth of the city's plan, two's complement
	 *   Y = uint(int(floor(Location.y / 800)))
	 *   h = Hash(B ^ (F * 2654435769u));  h = Hash(h ^ (X * 2246822519u));  h = Hash(h ^ (Y * 3266489917u))
	 *       Hash(v): s = v * 747796405u + 2891336453u;  w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;  (w >> 22u) ^ w   (PCG)
	 *   random = float(h >> 8u) / 16777216.0          24 bits, under 1
	 */
	DREAMCITYGRAMMAR_API float HouseholdOf(const FDreamCityLot& Lot, double Rise, const FVector& Location);
	DREAMCITYGRAMMAR_API float HouseholdRandom(float BuildingRandom, double Rise, const FVector& Location);

	/** The window's light: UseOf, its building's random and its own -- a home's, its household's (HouseholdOf). */
	DREAMCITYGRAMMAR_API FVector3f LightOf(const FDreamCityLot& Lot, const FDreamCityId& Instance, double Rise, const FVector& Location);
}
