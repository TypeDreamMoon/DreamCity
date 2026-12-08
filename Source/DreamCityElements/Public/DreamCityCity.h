// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAnchors.h"
#include "DreamCityExpr.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityCrowdLevels.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLife.h"
#include "DreamCityMegastructures.h"
#include "DreamCityNightLight.h"
#include "DreamCityPaint.h"
#include "DreamCityReserve.h"
#include "DreamCityThrough.h"
#include "DreamCityZones.h"

class FDreamCityPCGRunner;

// A city from what a .dct says: authored roads, road classes, districts with their rules. Zoning happens in two
// levels. A district's Where is asked of every primary block -- a block the authored roads and the boundary close --
// and the first district that answers yes takes it; its Fill lays roads in it. A patchwork fill splits a block into
// patches, and each patch takes the first of the district's patch districts whose Where holds there, whose own fill
// lays the patch's streets. Every block of the finished layout belongs to the district of the primary block, or of
// the patch, it lies in: that district's reservations take whole blocks, its lot rules cut the rest, and each lot
// draws its height and its grammar from the district's rules. Differences between lots of one district are the
// grammar's business, through lot.* in its conditions. Zones laid over the city say, where they lie, what a district
// says -- which district a block is, whether it is reserved, a lot's height, setbacks, coverage and grammar -- and are heard
// over the districts. Landmarks come before all of it: fills lay no road across them, no lot takes their ground, and each
// stands on a lot of its own.

/** What a rule of play does where it rules (City.md, Rules of play). */
enum class EDreamCityPlay : uint8
{
	/** Its lots grow nothing -- no building, no way out, nothing they are for -- laid out so before anything grows. */
	Open,
	/** A piece of cover in each stretch of so long along each side of its road, laid before the dressing is settled. */
	Cover,
	/** No piece of the dressing in it stands higher than so over its ground, once the dressing is settled. */
	Lower,
};

/** A rule of play (rule Name { ... }; City.md, Rules of play): one thing it does, where it says. */
struct FDreamCityPlayRule
{
	FName Name;
	EDreamCityPlay Play = EDreamCityPlay::Open;

	/** Open's and Lower's: the ground it rules, a closed ring, cm. */
	TArray<FVector2D> Area;

	/** Cover's: the roads it rules, by their index in FDreamCityDefinition::Roads -- those drawn by the name it gives. */
	TArray<int32> Roads;

	/** Lower's: the tags of the pieces it lowers; none for every piece of the dressing. And the most one may stand, cm. */
	TArray<FName> Of;
	double Height = 0.0;

	/** Cover's: the tag a piece of cover carries; how long a stretch of each side of the road keeps one, cm; the slot of the
	 *  road's kit laid where a stretch has none; which sides; how far onto the sidewalk from the kerb, cm. */
	FName Cover;
	double Every = 0.0;
	FName Lay;
	bool bRight = true;
	bool bLeft = true;
	double Offset = 60.0;

	FDreamCitySourcePosition Position;
};

/** A road class: its cross-section, and what it adds at junctions. */
struct FDreamCityRoadClass
{
	FName Name;

	/** Carriageway width, and sidewalk width on each side, cm. */
	double Width = 1000;
	double Sidewalk = 200;

	/** How far past its sidewalks the ground under a raised road of the class is kept clear of lots, for its piers and the
	 *  light round it, cm. */
	double Clearance = 300;

	/** A raised road of the class passes through the buildings of the blocks it crosses, Clearance off its deck, instead of
	 *  the lots keeping off the ground under it (DreamCityThrough.h). */
	bool bThrough = false;

	FDreamCityStreetClass Street;

	/** The street profile the class's roads are dressed with, by name: a profile the city imports, laid along each road
	 *  between its junctions (DreamCityStreetProfiles.h). The road's surfaces are drawn from the widths above either way. */
	FName Profile;

	/** Where the .dct names the profile, for a compile that finds no such profile to say so. */
	int32 ProfileLine = 0;
	int32 ProfileColumn = 0;

	/** The corner profile the corners of the class's junctions are dressed with, by name: each corner by the profile of the
	 *  higher-ranked of the two roads it lies between (DreamCity::DressCorners). */
	FName Corners;
	int32 CornersLine = 0;
	int32 CornersColumn = 0;

	/** The gore profile the gores where the class's roads part from others are dressed with, by name: each gore by the profile
	 *  of the higher-ranked of its two roads (DreamCity::DressGores). */
	FName Gores;
	int32 GoresLine = 0;
	int32 GoresColumn = 0;

	/** What the class's roads give the city's fields along them, by field (FDreamCityFieldDefinition): an amount, or a
	 *  kind's number. A field it gives nothing keeps the block's, else its default. */
	TMap<FName, double> Fields;
};

/**
 * A field of the city's, declared `field Name = amount(Default = d);` or `field Name = kinds(A = 0, B = 1, Default = A);`:
 * what its street and corner profiles read as field.<Name> wherever they lay a piece (DreamCityFields.h). An amount runs
 * from 0 to 1 and is blended where it is painted; a kind is one of the field's named numbers, never blended.
 */
struct FDreamCityFieldDefinition
{
	FName Name;

	/** Whether its values are kinds rather than amounts. */
	bool bKinds = false;

	/** Where nothing gives it another: an amount, or a kind's number. */
	double Default = 0;

	/** A kinds field's kinds, each its number, 0 to 255: the number is what is painted and kept, so it stays the kind's
	 *  however the list is ordered. */
	TMap<FName, int32> Kinds;

	FDreamCitySourcePosition Position;
};

enum class EDreamCityFillKind : uint8
{
	None,
	Grid,
	Patchwork,
	Organic,
	Tensor,
	Fields,
	Loop,
};

struct FDreamCityFillRules
{
	EDreamCityFillKind Kind = EDreamCityFillKind::None;

	/** Only the settings of the kind are read; their Class names the class of the roads laid. */
	FDreamCityGridSettings Grid;
	FDreamCityPatchworkSettings Patchwork;
	FDreamCityOrganicSettings Organic;
	FDreamCityTensorSettings Tensor;
	FDreamCityFieldSettings Fields;
	FDreamCityLoopSettings Loop;
};

struct FDreamCityDistrictRules
{
	/** H(District, city, Name). */
	FName Name;

	/** Asked of a block (or a patch): block.area, block.x, block.y, noise, dist(), inside(). INDEX_NONE answers yes:
	 *  the `else` district. */
	int32 Where = INDEX_NONE;

	/** A patch's chance of being chosen where its Where holds, drawn from the patch's own stream: 1 always. */
	double Weight = 1.0;

	FDreamCityFillRules Fill;

	/** What it lays again inside each block its Fill closes -- lanes, ways on foot through the blocks -- with roads of a class
	 *  of its own: a grid or an organic fill, or none. */
	FDreamCityFillRules Infill;

	/** For a patchwork fill: the districts its patches may be, by index, asked in order. */
	TArray<int32> PatchDistricts;

	FDreamCityLotRules Lots;

	/** lot.height, asked of each lot, its draws from the lot's own stream; INDEX_NONE leaves it unset. */
	int32 Height = INDEX_NONE;

	/** How far a building stands back from its lot's street edges, its open sides and its back (lot.street_setback,
	 *  lot.side_setback, lot.rear_setback), each asked of each lot as Height is; INDEX_NONE builds to that line. */
	int32 StreetSetback = INDEX_NONE;
	int32 SideSetback = INDEX_NONE;
	int32 RearSetback = INDEX_NONE;

	/** The most of its lot a building covers (lot.coverage), 0 to 1, asked of each lot; INDEX_NONE sets no limit. */
	int32 Coverage = INDEX_NONE;

	/** Whether and how its lots are bridged to those across their streets (DreamCitySkybridges.h); unset for none. */
	FDreamCitySkybridgeRules Skybridges;

	/** Whether and how its buildings are joined over their streets by a piece of one of them (DreamCityThrough.h); unset for
	 *  none. */
	FDreamCitySpanRules Spans;

	/** The grammars a lot draws from, by weight. */
	TArray<TPair<FName, double>> Grammars;

	/** The yard grammar the ground round its buildings is dressed with (Yard; DreamCityYards.h): every yard and way out of its
	 *  lots, and the courtyards and spare land of its blocks. None leaves that ground as it is. */
	FName Yard;

	/** What its lots are for, by weight, each lot drawing its own (FDreamCityLot::Use); empty says nothing. */
	TArray<TPair<FName, double>> Uses;

	/** The words its signs are written with (SignWords; DreamCity::LetterSigns); empty takes the city's. */
	TArray<FString> SignWords;

	/** The face its signs that are of no brand are written in (SignFont): an engine face's file or a file face, as written
	 *  (DreamCity::Lettering::IsFileFace); empty takes the city's. */
	FString SignFont;

	/** The colour those signs' words are given, sRGB, for a material that paints them in it (SignInk); none takes the city's. */
	TOptional<FColor> SignInk;

	/** Whether its signs' letters stand out of their faces where a rule says how far (RaisedSigns; City.md, Raised signs),
	 *  whatever its lots advertise; none takes the city's. */
	TOptional<bool> RaisedSigns;

	/** What its shops sell, by weight (Shops = { Cafe: 3, Florist: 1 }): each of its lots on a street has a shop on its
	 *  ground floor, of a brand of the city's (Brands) that sells what it draws. Empty, only a lot for Shop has one, selling
	 *  anything. */
	TArray<TPair<FName, double>> Shops;
	FDreamCitySourcePosition ShopsPosition;

	/** What direction signs call it (Title; DreamCity::Directions); empty, it is not named on them. */
	FString Title;

	/** The names table its streets are named from (Names; City.md, Streets and names), over the city's; none, the city's. */
	FName Names;
	FDreamCitySourcePosition NamesPosition;

	/** Blocks reserved whole, by share or by merit: a reserved block is one lot whose grammar is the reservation's
	 *  name. A reservation with a count chooses by the score its expression gives each block (ReserveScores, in the
	 *  same order; INDEX_NONE for a share). */
	TArray<FDreamCityReservation> Reserve;
	TArray<int32> ReserveScores;

	/** What its blocks give the city's fields, by field, where the road being dressed gives nothing: an amount, or a kind's
	 *  number. A patch starts from its district's. */
	TMap<FName, double> Fields;

	/** Where the .dct declares the district, gives its Fill, the Lots its blocks are cut by and the Grammar its lots draw
	 *  -- a patch that gives no Lots or Grammar of its own, its district's -- so a problem with a road its fill laid, a
	 *  block or a lot of it, or a grammar it names, is said there. Unset in a definition made in code. */
	FDreamCitySourcePosition Position;
	FDreamCitySourcePosition FillPosition;
	FDreamCitySourcePosition LotsPosition;
	FDreamCitySourcePosition GrammarPosition;
	FDreamCitySourcePosition YardPosition;
};

/** A way out of a building made by hand, marked on it (UDreamCityDoorComponent): where it stands, facing out along its X, and
 *  whether it is a garage's, which cars come out of, or a door people walk through. Its name tells it from the others. */
struct FDreamCityHandDoor
{
	FString Name;
	FTransform Transform;
	bool bGarage = false;
};

/**
 * A building placed by hand. It takes precedence over the districts: no road a fill lays crosses its footprint or
 * comes nearer than its setback, no other lot takes that land, and the footprint is a lot of its own,
 * H(Lot, city, "landmark", Name), built with the landmark's grammar.
 */
struct FDreamCityLandmark
{
	FName Name;

	/** The ways out marked on the building a plot stands for (FDreamCityLevelPlots): its lot's, as a grammar's doors are. */
	TArray<FDreamCityHandDoor> Doors;

	/** Counter-clockwise or not, cm. */
	TArray<FVector2D> Footprint;

	/** Height of the ground under it, cm. */
	double BaseZ = 0;

	/** What messages call it when its Name is not one a person wrote: a plot drawn in the level, by its path there. Empty
	 *  calls it by its Name. */
	FString DisplayName;

	/** Open ground kept round the footprint: road surfaces and other lots stay this far away, cm. */
	double Setback = 0;

	/** Which way its front faces (Facing): toward the nearest point of these lines -- the road the .dct names, its centrelines --
	 *  or, with none, along FacingDirection, a unit vector; with neither its front is the one its lot finds facing the streets
	 *  round it (DreamCity's LandmarkLot). */
	TArray<TArray<FVector2D>> FacingLines;
	FVector2D FacingDirection = FVector2D::ZeroVector;

	/** Over the streets on the ground it stands on, how high it stands from them, cm, the streets passing under it
	 *  (DreamCity::CutLandmark); 0 for one that stands on no street. */
	double Arch = 0;

	/** It stands under the deck its footprint lies on, from the ground up to the underside of the deck's slab, its roof
	 *  that deck -- a megastructure's podium (DreamCityMegastructures.h) -- instead of on it. */
	bool bUnderDeck = false;

	/** It stands under a raised rail line's deck, from the ground up to HallUnderDeck below the deck's underside -- a
	 *  station's hall (DreamCityStationHalls.h). */
	bool bUnderLine = false;

	/** A roundabout's island (DreamCityRoundabouts.h): it stands inside its ring's kerb, where the ring and the roads coming
	 *  into it put it, so none of them is said to stand on it (DCT5301). */
	bool bIsland = false;

	/** The grammar its lot draws, by weight; none leaves the lot a placeholder for a building made by hand. */
	TArray<TPair<FName, double>> Grammars;

	/** The yard grammar the ground of its footprint its building does not stand on is dressed with (Yard; DreamCityYards.h);
	 *  none leaves that ground as it is. */
	FName Yard;

	/** lot.height, asked of its lot as a district's is; INDEX_NONE leaves it unset. */
	int32 Height = INDEX_NONE;

	/** What its lot is for, and what the place is in a story (FDreamCityLot::Use, Story); none says nothing. */
	FName Use;
	FName Story;

	/** What direction signs call it (Title; DreamCity::Directions); empty, it is not named on them. */
	FString Title;

	/** Where the .dct declares the landmark and gives its Grammar and its Yard. */
	FDreamCitySourcePosition Position;
	FDreamCitySourcePosition GrammarPosition;
	FDreamCitySourcePosition YardPosition;
};

/** A raised floor for people on foot: `deck Name { Area = ...; Height = ...; }`. The layout keeps it as an FDreamCityDeck, its
 *  floor Height over the lowest ground under its corners. */
struct FDreamCityDeckDefinition
{
	FName Name;

	/** Counter-clockwise or not, cm. */
	TArray<FVector2D> Outline;

	/** The ground under it where the city stands on none of its own: the lowest of its points, cm. */
	double BaseZ = 0;

	/** How high its floor stands over the ground, cm. */
	double Height = 600.0;

	/** How far apart the columns under it stand, cm. */
	double Spacing = 1200.0;

	/** Where the .dct declares it. */
	FDreamCitySourcePosition Position;
};

/** A bridge between two buildings drawn by hand: `skybridge Name { From = (x, y); To = (x, y); Floor = 2; FloorHeight = 3.5m;
 *  Width = 4m; }`, joining the buildings whose lots hold its two ends (DreamCity::PlaceDrawnSkybridges). */
struct FDreamCitySkybridgeDefinition
{
	FName Name;

	/** A point in each of the two lots it joins, cm. */
	FVector2D From = FVector2D::ZeroVector;
	FVector2D To = FVector2D::ZeroVector;

	/** Its floor, counted up from the ground floor of the higher of the two, 0, each FloorHeight high; how wide its walk is
	 *  inside its glass, cm. */
	int32 Floor = 2;
	double FloorHeight = 350.0;
	double Width = 400.0;

	/** The street profile its floor is dressed with, none for bare. */
	FName Profile;

	/** Where the .dct declares it. */
	FDreamCitySourcePosition Position;
};

/** How a junction is run, drawn by hand: `junction Name { At = (x, y); Control = Stop; }`, over what its roads' classes say,
 *  for the junction nearest At within JunctionReach (DreamCity::ResolveJunctionControls). */
struct FDreamCityJunctionControl
{
	FName Name;
	FVector2D At = FVector2D::ZeroVector;
	EDreamCityControl Control = EDreamCityControl::Auto;

	/** Where the .dct declares it. */
	FDreamCitySourcePosition Position;
};

/** A roundabout drawn by hand: `roundabout Name { At = (x, y); Radius = 18m; Class = Avenue; Island = RoundaboutIsland; }`, a
 *  ring round an island in place of the junction of roads on the ground nearest At (DreamCity::LayRoundabouts). */
struct FDreamCityRoundaboutDefinition
{
	FName Name;
	FVector2D At = FVector2D::ZeroVector;

	/** How far from its middle the middle of its ring runs, cm. */
	double Radius = 1800.0;

	/** The ring's class; none takes the most important of the roads that come into it. */
	FName Class;

	/** The grammar its island draws, by weight; none leaves it open. */
	TArray<TPair<FName, double>> Island;

	/** Where the .dct declares it, and names its island's grammar. */
	FDreamCitySourcePosition Position;
	FDreamCitySourcePosition IslandPosition;
};

/** A river or a lake: water() in a network. */
struct FDreamCityWater
{
	FName Name;

	/** The spline it was drawn with, or the 128-bit XXH3 of its name when drawn in the text. */
	FGuid Source;

	/** A river's middle, open; a lake's shore, closed. cm. */
	TArray<FVector> Points;
	bool bClosed = false;

	/** A river's width; a lake is as wide as its shore. cm. */
	double Width = 0;

	/** Land kept clear along each shore, cm: no lot reaches nearer the water. */
	double Bank = 0;

	/** The road classes that cross it on bridges; every other road drawn by hand ends at its bank. */
	TArray<FName> Bridges;
};

/**
 * A town wall: wall() in a network. Its middle grown by half its width either side, mitred where it turns, is wall:
 * its faces close blocks as a shore does, and every road drawn by hand that crosses it ends at it, except those of the
 * classes it has gates for, which pass through a gate.
 */
struct FDreamCityWall
{
	FName Name;

	/** The spline it was drawn with, or the 128-bit XXH3 of its name when drawn in the text. */
	FGuid Source;

	/** Its middle, open or closed, cm. */
	TArray<FVector> Points;
	bool bClosed = false;

	/** How thick it is, and how high it stands, cm. */
	double Width = 300;
	double Height = 800;

	/** The road classes that pass through it at gates. */
	TArray<FName> Gates;

	/** The grammars its stretches and gatehouses are built with, by weight; none leaves the bake to stand it up as a
	 *  plain wall of its height. */
	TArray<TPair<FName, double>> Grammars;

	/** Towers along it, so far apart, cm: each run between two corners draws its spacing between the two. None when
	 *  the most is 0. */
	double TowerSpacingMin = 0;
	double TowerSpacingMax = 0;
};

/** A kind of street surface drawn with a material of the city's own. */
struct FDreamCityStreetMaterial
{
	/** The material's path. */
	FString Material;

	/** How far one repeat of its texture spans, cm: the surface's texture coordinates, which are drawn in metres, are
	 *  its position over this. */
	double Tile = 100.0;
};

/** A class of rail line: its tracks, the deck they lie on, its stations' platforms, and how fast its trains go. */
struct FDreamCityRailClass
{
	FName Name;

	/** One, or two: a way each. */
	int32 Tracks = 2;

	/** Between the tracks' middles, and between a track's two rails, cm. */
	double Spacing = 400.0;
	double Gauge = 143.5;

	/** The deck the tracks lie on, edge to edge, cm. */
	double Width = 900.0;

	/** How far apart the piers of a raised line stand, cm at most; 0 for none. */
	double PierSpacing = 3000.0;

	/** A station's platforms, one along each side of the deck: how long and how wide, cm. */
	double Platform = 9000.0;
	double PlatformWidth = 350.0;

	/** How fast its trains go at most, cm/s. */
	double Speed = 70.0 / 3.6 * 100.0;

	/** A raised line of the class passes through the buildings of the blocks it crosses, RailMargin off its deck and
	 *  platforms, instead of the lots keeping off the ground under it (DreamCityThrough.h). */
	bool bThrough = false;

	/** The class of the stairs from its stations' platforms to the street, a way on foot (DreamCityStationStairs.h); none
	 *  where it names none, and its riders climb to the platforms out of sight. */
	FName Stairs;

	/** The class of an escalator beside each of a raised station's stairs, up from the street, a way on foot that moves
	 *  (FDreamCityStreetClass::Moving); none where it names none. */
	FName Escalator;

	/** The grammar of the hall a raised station stands over, built on the ground under its platforms (DreamCityStationHalls.h);
	 *  none where it names none; and where the .dct names it. */
	FName Hall;
	FDreamCitySourcePosition HallPosition;

	/** Each of its stations' stairs has a lift beside it, from the street to its platform (DreamCityStationStairs.h). */
	bool bLift = false;
};

/** A rail line: its middle as drawn, from its start, at its points' own heights; one that closes on itself is a loop. */
struct FDreamCityRailLine
{
	FName Name;
	FName Class;

	/** The spline it was read from, or the statement's own identity when it is drawn in the text. */
	FGuid Source;

	TArray<FVector> Points;
	bool bClosed = false;

	/** The level it lies on, as a road's: above the ground at 1 and up. */
	int32 Layer = 1;

	FDreamCitySourcePosition Position;
};

/** A station on a rail line, by where its middle is: a distance along the line from its start, a share of its length, or
 *  the point of it nearest a point. */
struct FDreamCityStationDefinition
{
	FName Name;
	FName Line;

	/** cm, or INDEX_NONE; a share from 0 to 1, or INDEX_NONE; or nearest Near. One of the three. */
	double Along = INDEX_NONE;
	double Share = INDEX_NONE;
	bool bNear = false;
	FVector2D Near = FVector2D::ZeroVector;

	/** What it is called, as "东站"; empty for what its names table calls it, else its name. */
	FString Title;

	FDreamCitySourcePosition Position;
};

/** A stop of a line, as the .dct gives it: stop Market = (480m, 40m). */
struct FDreamCityLineStopDefinition
{
	FName Name;

	/** Where it is, cm: the line's vehicles stop by the kerb of the road nearest it. */
	FVector2D At = FVector2D::ZeroVector;

	/** What the timetables of the line's stops call it, as "东门"; empty for its name. */
	FString Title;

	FDreamCitySourcePosition Position;
};

/** A line buses or trams run along the roads, from stop to stop and on from the last to the first: bus Name { ... } or
 *  tram Name { ... } in a network's transit (Transit.md, Buses and trams). */
struct FDreamCityLineDefinition
{
	FName Name;

	/** Its vehicles are trams: they keep to the lanes their rails are laid along, never moving over. */
	bool bTram = false;

	/** What its stops and vehicles show, as "01"; empty for its name. */
	FString Title;

	/** How many vehicles run it. */
	int32 Vehicles = 2;

	/** The street profile each of its stops is dressed with; none for none. */
	FName Stop;
	FDreamCitySourcePosition StopPosition;

	/** How long a box is painted on the lane where its vehicles stand at each stop, cm; 0 for none (Roads.md, Hatched zones). */
	double StopBox = 0;

	/** In the order they are run, two or more. */
	TArray<FDreamCityLineStopDefinition> Stops;

	FDreamCitySourcePosition Position;
};

/** A name a city's streets block gives a street, by its identity (City.md, Streets and names): one written (Name), or a stem of
 *  the names table it is named from kept for it (Stem), as freezing writes it. */
struct FDreamCityStreetPin
{
	FDreamCityId Street;
	FString Name;
	FString Stem;
	FDreamCitySourcePosition Position;
};

/** A place a .dct names for a game to find (anchor <Name> { ... }; City.md, Anchors), as it says it: what it is bound by, and
 *  where in its lot's frame it stands (FDreamCityAnchor). */
struct FDreamCityAnchorDefinition
{
	FName Id;
	EDreamCityAnchorKind Kind = EDreamCityAnchorKind::Lot;

	/** At, or a street's or a gate's Near: world cm. */
	FVector2D At = FVector2D::ZeroVector;

	/** Whether it says Near: a gate's, the nearest of its wall's gates, else the first. */
	bool bNear = false;

	/** The landmark, the road, or the anchor whose lot it shares. */
	FName Of;

	/** From where it is bound, in its lot's frame, cm. */
	FVector Offset = FVector::ZeroVector;

	/** Which way it faces in its lot's frame, degrees from along its front; or the anchor it is turned to face. */
	double Yaw = 0;
	FName FacingTarget;

	TArray<FName> Tags;

	/** How far it may stand from where the bake before put it, cm (DCT6102). */
	double Tolerance = 200.0;

	/** What its statement says, as one number (FDreamCityAnchor::Definition). */
	uint64 Definition = 0;

	FDreamCitySourcePosition Position;
};

/** A lot reserved for a level made by hand (reserve <Name> { ... }; City.md, Reserves), as the .dct says it. */
struct FDreamCityReserveDefinition
{
	FName Id;

	/** The anchor whose lot it is. */
	FName Anchor;

	/** How tall what stands there is, cm: the lot's height, as the lots beside it and the far view take it. */
	double Height = 0;

	/** The level, a package path; empty for none. */
	FString Level;

	/** Where its level instance stands in the lot's frame, cm, and which way it faces there, degrees. */
	FVector Offset = FVector::ZeroVector;
	double Yaw = 0;

	/** The rectangle its lot is drawn anew to (Outline = rect(Size, Center)), cm, in the lot's frame as the city cut it: Size
	 *  along the frame's X and into the lot, its middle at Center, its first edge the side nearest the front. A zero Size
	 *  leaves the lot as cut. */
	FVector2D OutlineSize = FVector2D::ZeroVector;
	FVector2D OutlineCenter = FVector2D::ZeroVector;

	FDreamCitySourcePosition Position;
};

/** What a lot shows in some rounds alone (variant <Name> { ... }; City.md, Variants), as the .dct says it: a grammar laid in
 *  place of its own in Rounds, an overlay laid over what stands there in them, or both. */
struct FDreamCityVariantDefinition
{
	FName Id;

	/** The anchor whose lot it is. */
	FName Anchor;

	/** A bit for each round (DreamCity::Rounds). */
	uint8 Rounds = 0;

	/** The grammar laid in place of the lot's own, and the one laid over it; None for none. */
	FName Grammar;
	FName Overlay;

	FDreamCitySourcePosition Position;
};

/** A line of sight a .dct keeps clear (sightline <Name> { ... }; City.md, Sightlines): from one anchor to Down below another,
 *  Width wide, every lot it crosses held Margin below it. */
struct FDreamCitySightlineDefinition
{
	FName Id;
	FName From;
	FName To;
	double Down = 0;
	double Width = 600.0;
	double Margin = 100.0;
	FDreamCitySourcePosition Position;
};

/** A region a .dct names (region <Name> { ... }; City.md, Regions): blocks a game opens to the player together, each block
 *  of the first region whose Where holds at its middle, or whose Outline its middle lies in. */
struct FDreamCityRegionDefinition
{
	FName Id;

	/** Which round it opens in, 1 the first: of a road between two regions, the one opening first holds it. INDEX_NONE
	 *  where it says none, opening after all that say. */
	int32 Opens = INDEX_NONE;

	/** One of Expressions, asked at a block's middle; INDEX_NONE where it gives an Outline instead. */
	int32 Where = INDEX_NONE;

	/** World cm; empty where it gives a Where. */
	TArray<FVector2D> Outline;

	FDreamCitySourcePosition Position;
};

/** Everything a city is made from: what a .dct compiles to. */
struct FDreamCityDefinition
{
	FString City;
	int64 Seed = 0;

	/** The level actor the city stands on, by outliner folder and label: its roads, landmarks and lots are projected
	 *  onto it when it is built. Empty for flat ground, the roads' own heights. */
	FString Ground;

	/** Where the .dct gives the Ground, for a compile that finds nothing there to stand on to say so. */
	FDreamCitySourcePosition GroundPosition;

	/** The ground's height where the .dct gives it as an expression, Ground = Height(...): one of Expressions, evaluated at a
	 *  place in plan (FDreamCityGroundField). INDEX_NONE for none. */
	int32 GroundHeight = INDEX_NONE;

	/** What a hand painted over the city, where it lies, for paint(Layer) to read; no layers when it names none. */
	FDreamCityPaint Paint;

	/** Its fields, in the order the .dct declares them. */
	TArray<FDreamCityFieldDefinition> Fields;

	/** The small roads a hand kept, and the blocks they were kept with (DreamCityKeptStreets.h): a block mostly within those
	 *  is not filled again but takes its kept roads, met to it as it now lies. From the city's overrides. */
	TArray<FDreamCityKeptStreet> KeptStreets;
	TArray<FDreamCityKeptArea> KeptAreas;

	/** The small roads drawn by hand, the level's splines its .dct reads with streets() (DreamCityKeptStreets.h): each laid
	 *  with the fill of the blocks it lies in, as a kept road is, the fill's own roads laid round it. The streets its edits
	 *  add are among them. */
	TArray<FDreamCityKeptStreet> DrawnStreets;

	/** What a hand moved of the roads the city lays, as its edits { ... } say (DreamCityRoadEdits.h): the roads its fills lay
	 *  bent or taken out as they are laid, and junctions moved once the roads are fused. */
	FDreamCityRoadEdits RoadEdits;

	/** Arterials, rings, the boundary: the roads drawn by hand. A road's width and sidewalk come from its class when
	 *  the class is listed. */
	TArray<FDreamCityRoad> Roads;

	TArray<FDreamCityRoadClass> Classes;
	bool bKeepRight = true;

	/** How high a kerb stands above the carriageway, cm: the sidewalks, and the blocks behind them, are this much above their
	 *  roads (FDreamCityStreets::Kerb). 0 for streets flush from wall to wall. */
	double Kerb = 15.0;

	/** What is painted on a lane before a stop line where its road stops before a junction (StopWord). */
	FString StopWord = TEXT("STOP");

	/** What is painted along a bus lane (BusWord). */
	FString BusWord = TEXT("BUS");

	/** The words the signs of its buildings are written with, where a district gives none of its own (SignWords;
	 *  DreamCity::LetterSigns). */
	TArray<FString> SignWords;

	/** The face and the colour its signs of no brand are written in where a district gives none of its own (SignFont,
	 *  SignInk): the default face and none unless it says. */
	FString SignFont;
	TOptional<FColor> SignInk;

	/** Whether its signs' letters stand out of their faces where a rule says how far, where a district says nothing of its own,
	 *  whatever its lots advertise (RaisedSigns; City.md, Raised signs); a lot that advertises at Showcase raises them anyway. */
	bool bRaisedSigns = false;

	/** How finely the meshes of its cells build their distance fields (DistanceFields). */
	EDreamCityDistanceFields DistanceFields = EDreamCityDistanceFields::Full;

	/** How far out round its boundary a city that is a world of its own draws its ground, cm: its land carried on past its
	 *  edge, its water too, and a barrier across each road where it meets the edge. 0 for none: a city set into a level that
	 *  goes on round it. */
	double Outskirts = 0;

	/** Each pier holding a raised road or rail line up carries a panel of light on each face, lit at night (PierLights). */
	bool bPierLights = false;

	/** How brightly it gives light at night: its shops, its windows, its street lamps (Night = night(...)). */
	FDreamCityNightLight NightLight;

	/** How busy its sidewalks are, one to the next (Crowd = crowd(...)). */
	FDreamCityCrowdLevels Crowd;

	/** Its life as its life block and its districts give it (Life.md): what it has otherwise than the library's. */
	FDreamCityLife Life;

	/** On ground of its own, a park on a slope is cut into level terraces this far apart in height, cm (ParkTerraces); 0 for
	 *  none. */
	double ParkTerraces = 0;

	/** The grammars the open ground is dressed with: each plaza's and square's, and each park's -- each terrace of a terraced
	 *  one -- as a lot of its own (PlazaGrammar, ParkGrammar); none for none. */
	FName PlazaGrammar;
	FName ParkGrammar;
	FDreamCitySourcePosition PlazaGrammarPosition;
	FDreamCitySourcePosition ParkGrammarPosition;

	/** The street profiles its blockades are dressed with, by kind -- Road, Walkway, Fence, Gate, in EDreamCityBlockadeKind's
	 *  order (RoadBlockade, WalkwayBlockade, FenceBlockade, GateBlockade; City.md, Regions); none for none. */
	FName BlockadeProfiles[4];
	FDreamCitySourcePosition BlockadeProfilePositions[4];

	/** The settle table the city's dressing is settled by (Settle; City.md, Settling): a table its imports hold; none for the
	 *  built-in one. */
	FName Settle;
	FDreamCitySourcePosition SettlePosition;

	/** The brands table its shops are of (Brands; City.md, Shops and brands): a table its imports hold; none for no brands,
	 *  its signs written with its words. */
	FName Brands;
	FDreamCitySourcePosition BrandsPosition;

	/** The names table its streets are named from where their district names none (Names; City.md, Streets and names): one its
	 *  imports hold; none, its streets have only the names its roads' Titles and its streets block give them. */
	FName Names;
	FDreamCitySourcePosition NamesPosition;

	/** The names its streets block gives streets, by their identities (City.md, Streets and names). */
	TArray<FDreamCityStreetPin> StreetPins;

	/** Where its streets are numbered from (AddressFrom; City.md, Addresses): each starts at its end nearer this point, and its
	 *  doors are numbered from there. Not given, from the end nearer the origin. */
	bool bAddressFrom = false;
	FVector2D AddressFrom = FVector2D::ZeroVector;

	/** The adverts tables the pictures on its faces marked point("ad") are of (Adverts; City.md, Adverts): tables its imports
	 *  hold, in the order it names them; none for no pictures. */
	TArray<FName> Adverts;
	FDreamCitySourcePosition AdvertsPosition;

	/** The preset the city takes what it does not say itself from (Preset; City.md, Presets): one its imports hold. Read where
	 *  the city is compiled with its imports, which write the preset into the city; none for none. */
	FName Preset;
	FDreamCitySourcePosition PresetPosition;

	/** The season the city is dressed for (Season; City.md, Seasons): Spring, Summer, Autumn or Winter (DreamCity::Seasons), which
	 *  its grammars read as season.<Season> and its kits' slots are drawn for; none for none, the city dressed as ever. */
	FName Season;

	/** The bake leaves out what no one can see -- a piece shut in a building, one sunk under the ground -- as an audit finds it
	 *  (DropHidden; Project.md, Auditing a city), and a lot grown again lays none of it. */
	bool bDropHidden = false;

	/** The rules of play, in the order written (City.md, Rules of play). */
	TArray<FDreamCityPlayRule> Rules;

	/** Rivers and lakes: each closes blocks along its bank, and keeps them off its water. */
	TArray<FDreamCityWater> Waters;

	/** Town walls: each closes blocks along its faces, and keeps roads out but at its gates. */
	TArray<FDreamCityWall> Walls;

	/** Where the .dct draws each road -- the boundary among them -- water and wall, by source GUID: the statement that
	 *  does, which for splines("...") draws several. Empty in a definition made in code. */
	TMap<FGuid, FDreamCitySourcePosition> DrawnAt;

	/** What the .dct calls each of them, by source GUID: the statement's name -- with the spline's own after it where the
	 *  statement reads a spline -- a small road's spline, or a block's name and the label of the way it draws. Empty in a
	 *  definition made in code. */
	TMap<FGuid, FString> DrawnNames;

	/** Named areas the expressions measure from, cm, closed rings. */
	TMap<FName, TArray<FVector2D>> Areas;

	/** Named lines the expressions measure from: each road, water and wall the network names, as its lines, cm. A line
	 *  that closes on itself repeats its first point at its end. */
	TMap<FName, TArray<TArray<FVector2D>>> Lines;

	/** Every expression the districts refer to. */
	TArray<FDreamCityExprNode> Expressions;

	/** The materials kinds of street surface are drawn with, by the kind's name (EDreamCitySurfaceKind: Ground,
	 *  Carriageway, Sidewalk, Crossing, Median, Marking, Water, Wall, Plaza, Park, Viaduct, Trackbed, Rail, Tunnel, Retaining); a kind not named is drawn with the plugin's own. */
	TMap<FName, FDreamCityStreetMaterial> StreetMaterials;

	/** In declaration order: the first district whose Where holds takes a block. */
	TArray<FDreamCityDistrictRules> Districts;

	TArray<FDreamCityLandmark> Landmarks;

	/** The places it names for a game to find, in the order it names them. */
	TArray<FDreamCityAnchorDefinition> Anchors;

	/** Where the bake before put them, by the project compile from the city's asset: what the build holds them to
	 *  (DreamCity::Project::KeepAnchors). */
	TArray<FDreamCityAnchor> AnchorsBefore;

	/** The lots it reserves for levels made by hand, and the lines of sight it keeps clear. */
	TArray<FDreamCityReserveDefinition> Reserves;
	TArray<FDreamCitySightlineDefinition> Sightlines;

	/** What some of its lots show in some rounds alone. */
	TArray<FDreamCityVariantDefinition> Variants;

	/** In declaration order: the first region whose Where holds at a block's middle, or whose Outline it lies in, takes it. */
	TArray<FDreamCityRegionDefinition> Regions;

	/** Raised floors for people on foot. */
	TArray<FDreamCityDeckDefinition> Decks;

	/** The megastructures' stairs up onto their roofs, laid once every street is: along the streets the .dct draws and those
	 *  its districts' fills lay (DreamCity::MakeMegastructureStairs). */
	TArray<FDreamCityMegastructureStairs> MegastructureStairs;

	/** The bridges between buildings drawn by hand. */
	TArray<FDreamCitySkybridgeDefinition> Skybridges;

	/** The junctions run as the .dct says, over their roads' classes. */
	TArray<FDreamCityJunctionControl> JunctionControls;

	/** The roundabouts drawn in place of junctions. */
	TArray<FDreamCityRoundaboutDefinition> Roundabouts;

	/** The rail lines, a network of their own that meets no road, their classes, and their stations. */
	TArray<FDreamCityRailClass> RailClasses;
	TArray<FDreamCityRailLine> Rails;
	TArray<FDreamCityStationDefinition> Stations;

	/** The bus and tram lines along the roads. */
	TArray<FDreamCityLineDefinition> Routes;

	/** Zones laid over the city that say, where they lie, what its districts say (FDreamCityZone). They are in no .dct: the
	 *  project compile reads them from the level and keeps here those that belong to this city. */
	TArray<FDreamCityZone> Zones;

	/** What the lots claimed by plots drawn in the level are for, and are in a story, by lot: the plots' Use and Story. */
	TMap<FDreamCityId, TPair<FName, FName>> ClaimedPlaces;

	/** The ways out marked on the buildings made by hand on lots plots claimed, by lot. */
	TMap<FDreamCityId, TArray<FDreamCityHandDoor>> ClaimedDoors;

	double FuseTolerance = 50.0;

	/** The network's refinements, in order: run on the network the fills made, before its blocks are found. */
	FDreamCityPipeline Pipeline;

	bool bRecordRecipes = false;
};

/** What of its definition each road and block of a built city comes from, so a problem its layout finds with one can be
 *  said where the definition makes it. */
struct FDreamCityOrigins
{
	/** By parent edge: the source GUID of the road, water or wall drawn in the definition -- the boundary among them --
	 *  that it is, or is a piece of. Every road, water and wall drawn has its whole road's parent edge here, laid out or
	 *  not. */
	TMap<FDreamCityId, FGuid> Drawn;

	/** By parent edge: the district whose fill laid it, or a road it is a piece of, by index into the definition's
	 *  districts. */
	TMap<FDreamCityId, int32> Laid;

	/** By block: the district it is zoned, by index into the definition's districts. */
	TMap<FDreamCityId, int32> Zoned;
};

/**
 * The height of a city's ground where its .dct gives it as an expression (Ground = Height(...)): evaluated at a place in plan
 * as zoning evaluates a block's expressions there -- noise(), dist(), inside(), center, paint() -- a draw from a stream of
 * the place's own, so the same place is always as high.
 */
class DREAMCITYELEMENTS_API FDreamCityGroundField
{
public:
	explicit FDreamCityGroundField(const FDreamCityDefinition& Definition);
	~FDreamCityGroundField();

	bool IsSet() const;
	double At(const FVector2D& Point) const;

	/** Sampled every Cell over Bounds, and a sample beyond each of its edges. */
	FDreamCityGroundGrid Sample(const FBox2D& Bounds, double Cell) const;

private:
	struct FImpl;
	TUniquePtr<FImpl> Impl;
};

namespace DreamCity
{
	/** H(District, city, name). */
	DREAMCITYELEMENTS_API FDreamCityId DistrictId(const FDreamCityId& City, FName Name);

	/** A landmark's lot: H(Lot, city, "landmark", name). */
	DREAMCITYELEMENTS_API FDreamCityId LandmarkId(const FDreamCityId& City, FName Name, bool bRecordRecipe = false, FString* OutRecipe = nullptr);

	/** A deck: H(Lot, city, "deck", name). */
	DREAMCITYELEMENTS_API FDreamCityId DeckId(const FDreamCityId& City, FName Name, bool bRecordRecipe = false, FString* OutRecipe = nullptr);

	/** Gate k of a wall on a road drawn by hand, counted along the road: H(Lot, city, "gate", wall source, road's
	 *  parent edge, k). Its gatehouse's lot, when the wall has a grammar, takes it. */
	DREAMCITYELEMENTS_API FDreamCityId GateId(const FDreamCityId& City, const FGuid& Wall, const FDreamCityId& Road, int32 Ordinal, bool bRecordRecipe = false,
		FString* OutRecipe = nullptr);

	/** A stretch of a wall with a grammar: the piece k of the wall along segment i of its middle that its gates leave,
	 *  counted along the segment, H(Lot, city, "wall", wall source, i, k). */
	DREAMCITYELEMENTS_API FDreamCityId WallStretchId(const FDreamCityId& City, const FGuid& Wall, int32 Segment, int32 Piece, bool bRecordRecipe = false,
		FString* OutRecipe = nullptr);

	/** Tower k of a wall with a grammar, counted along its middle from its start: H(Lot, city, "tower", wall source,
	 *  k). */
	DREAMCITYELEMENTS_API FDreamCityId WallTowerId(const FDreamCityId& City, const FGuid& Wall, int32 Tower, bool bRecordRecipe = false, FString* OutRecipe = nullptr);

	/** The city: its layout with every lot's district, height, grammar and reservation. Deterministic to the bit. What
	 *  its roads and blocks come from goes into OutOrigins, when given; it changes nothing that is built.
	 *  LotBaseZ optionally supplies each lot's ground height in cm, before clearance and Height expressions are read.
	 *  Return the lot's current BaseZ where no ground is available. It applies to ordinary, landmark and wall lots.
	 *  Given a lot cache, a block cut as it was before is taken from it (FDreamCityLotCache), to the same bit; given a
	 *  layout cache, so is a road network fused, or a layout's streets made, from the roads and settings of an earlier
	 *  build (FDreamCityLayoutCache). */
	DREAMCITYELEMENTS_API FDreamCityLayout BuildCity(const FDreamCityDefinition& Definition, FDreamCityPCGRunner* Runner = nullptr, FDreamCityOrigins* OutOrigins = nullptr,
		TFunction<double(const FDreamCityLot&)> LotBaseZ = nullptr, FDreamCityLotCache* LotCache = nullptr, FDreamCityLayoutCache* LayoutCache = nullptr);
}
