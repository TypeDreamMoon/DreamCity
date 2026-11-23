// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The .dck front end's codes, so tests and tools name them instead of repeating strings. Docs/Kits.md lists them. */
namespace DreamCity::DckCodes
{
	// Lexing and parsing.
	inline const TCHAR* const UnknownCharacter = TEXT("DCK1001");
	inline const TCHAR* const UnterminatedString = TEXT("DCK1002");
	inline const TCHAR* const UnterminatedComment = TEXT("DCK1003");
	inline const TCHAR* const BadNumber = TEXT("DCK1004");
	inline const TCHAR* const BadEscape = TEXT("DCK1005");
	inline const TCHAR* const Expected = TEXT("DCK1010");
	inline const TCHAR* const UnexpectedToken = TEXT("DCK1011");

	// Meaning.
	inline const TCHAR* const NoKit = TEXT("DCK2001");
	inline const TCHAR* const DuplicateName = TEXT("DCK2002");
	inline const TCHAR* const UnknownName = TEXT("DCK2003");
	inline const TCHAR* const UnknownArgument = TEXT("DCK2004");
	inline const TCHAR* const MissingArgument = TEXT("DCK2005");
	inline const TCHAR* const WrongArgument = TEXT("DCK2006");
	inline const TCHAR* const DuplicateArgument = TEXT("DCK2007");
	/** A slot's season saying what places the piece -- its size, pivot, axes or what it is -- not only how it is drawn. */
	inline const TCHAR* const SeasonPlaces = TEXT("DCK2008");
	inline const TCHAR* const Dimension = TEXT("DCK2010");
	inline const TCHAR* const NotHere = TEXT("DCK2040");
	inline const TCHAR* const ImportNotResolved = TEXT("DCK2090");
	inline const TCHAR* const NotSupported = TEXT("DCK2091");

	// How a piece is used (Kits.md, Interaction): its points, what it does when hit, whether it is carried, how it opens.
	/** A point whose At stands more than a metre outside its slot's box. A warning. */
	inline const TCHAR* const PointOutside = TEXT("DCK2301");
	/** A point's Blocks names a kind no other point of the piece is. */
	inline const TCHAR* const BlocksNothing = TEXT("DCK2302");
	/** A point laid Every so little apart that two of them overlap, Every under its Width. A warning. */
	inline const TCHAR* const PointsOverlap = TEXT("DCK2303");
	/** A piece that bends with no Bent mesh to be drawn with once bent. */
	inline const TCHAR* const BendsToNothing = TEXT("DCK2304");
	/** A piece that breaks with nothing left of it and nothing to break into: neither Broken nor Pieces. */
	inline const TCHAR* const BreaksToNothing = TEXT("DCK2305");
	/** A slot that is a door and is carried too. */
	inline const TCHAR* const CarriedDoor = TEXT("DCK2306");
	/** A door that slides or is gone through saying how it swings: Hinge, Swing or Angle. */
	inline const TCHAR* const DoorDoesNotSwing = TEXT("DCK2307");
	/** A pack saying how it is used: its pieces are used as their own slots say. */
	inline const TCHAR* const PackInteraction = TEXT("DCK2308");
	/** A Broken mesh that is not there, or no mesh, where the assets can be read. */
	inline const TCHAR* const BrokenNotFound = TEXT("DCK2309");
	/** More than six static meshes for a piece to break into. */
	inline const TCHAR* const TooManyFragments = TEXT("DCK2310");
	/** A door that reacts otherwise than Fixed or Break -- it tips, flies, slides or bends: a door hangs on its hinge, and breaks
	 *  open or does nothing. */
	inline const TCHAR* const DoorReacts = TEXT("DCK2311");
	/** A slot of no mesh -- a box of its size -- tagged window: a shop's room seen through it does not clear it, its glass
	 *  being a mesh's glass slot (City.md, Rooms). A warning. */
	inline const TCHAR* const BoxedWindow = TEXT("DCK2312");

	// How a piece collides (Kits.md, Collision).
	/** A pack saying how it collides: its pieces collide as their own slots say. A warning. */
	inline const TCHAR* const PackCollision = TEXT("DCK2350");
	/** A piece that moves -- reacts, is carried or is a door -- said to be Merged: it keeps a body of its own. A warning. */
	inline const TCHAR* const MovingMerged = TEXT("DCK2351");
	/** A decal said to collide: nothing collides with a decal. A warning. */
	inline const TCHAR* const DecalCollides = TEXT("DCK2352");

	// Assets.
	inline const TCHAR* const NoBounds = TEXT("DCK8001");
	inline const TCHAR* const MeshNotFound = TEXT("DCK8002");
	inline const TCHAR* const MaterialNotFound = TEXT("DCK8003");
	/** A Bent mesh, or the Pieces a piece breaks into, that is not there, where the assets can be read. */
	inline const TCHAR* const ReactAssetNotFound = TEXT("DCK8004");
	// DCK8006 and DCK8007, a piece to be merged whose mesh cannot be, are said as its collision is merged (DreamCityCollision.h).
}
