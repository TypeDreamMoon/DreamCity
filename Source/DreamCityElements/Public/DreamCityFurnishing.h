// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBuildings.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityRooms.h"

// A shop's room furnished (City.md, Rooms; Grammar.md, Room grammars): its room grammar expanded on its floor, the one way for
// everything that furnishes it -- the bake's checks, the tests and the rooms grown at run time -- so a room is furnished the
// same to the bit wherever it is.

/** What a shop's room is furnished with: its pieces, placed as a building's are, the flat polygons its grammar drew, and the
 *  places it marked -- its lights, where its staff stand -- world space; what its grammar said; and how many pieces its keep
 *  kept off the ground before its doors and its aisle. */
struct FDreamCityFurnishing
{
	FDreamCityId Room;
	TArray<FDreamCityPlacedPiece> Pieces;
	TArray<FDreamCityGrammarPolygon> Polygons;
	TArray<FDreamCityGrammarPoint> Points;
	TArray<FDreamCityDiagnostic> Diagnostics;
	int32 KeptOff = 0;
};

/** What a room grammar is given of a room: its floor as a lot, the room it furnishes and what room.* reads. */
struct FDreamCityRoomFloor
{
	FDreamCityLot Lot;
	FDreamCityGrammarRoomSpace Space;
	TMap<FName, double> Values;
};

namespace DreamCity::Rooms
{
	/**
	 * A room's floor as its room grammar starts from it: a lot of Shop's values and district, its outline the room's from its
	 * main door's wall on -- so the room starts as a level scope, X along that wall and Y into the room -- each edge Front, Back or
	 * Side as its wall is, standing at its floor, its seed the room's, H(room seed, "room"); its holes, its linings FrontInset behind
	 * every wall -- so a front wall's meets its facade -- and its main door's middle, the way in and its floor's middle; and
	 * room.height, width (its front walls together), depth (from its main door's wall to its deepest), door_x (how far its main
	 * door's middle stands along its wall from the wall's left end seen from inside: its X on that wall's face), door_width (its
	 * hole's), doors and back
	 * (its longest back wall, 0 for none). Its
	 * main door is its first door's hole, else the middle of its first front wall, else of its first wall.
	 */
	DREAMCITYELEMENTS_API FDreamCityRoomFloor FloorOf(const FDreamCityRoom& Room, const FDreamCityLot& Shop);

	/** The room furnished with Grammar, a room grammar, and its Kit: what it expands to, its pieces as the grammar lays them. Any
	 *  thread; the same room, shop and grammar give the same to the bit, whatever else of the city there is. */
	DREAMCITYELEMENTS_API FDreamCityGrammarOutput Furnish(const FDreamCityRoom& Room, const FDreamCityLot& Shop, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		bool bRecordPaths = false);

	/** The room furnished from what its city's asset keeps: with the room grammar it names and that grammar's kit, its pieces placed
	 *  as a building's are, with the bake's overrides and the meshes the bake found. Empty when the asset holds no such grammar. Any
	 *  thread. */
	DREAMCITYELEMENTS_API FDreamCityFurnishing Grow(const FDreamCityRoom& Room, const FDreamCityLot& Shop, const FDreamCityExpansion& Expansion);
}
