// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The .dct front end's codes, so tests and tools name them instead of repeating strings. Docs/City.md lists them. */
namespace DreamCity::DctCodes
{
	// Lexing and parsing.
	inline const TCHAR* const UnknownCharacter = TEXT("DCT1001");
	inline const TCHAR* const UnterminatedString = TEXT("DCT1002");
	inline const TCHAR* const UnterminatedComment = TEXT("DCT1003");
	inline const TCHAR* const BadNumber = TEXT("DCT1004");
	inline const TCHAR* const BadEscape = TEXT("DCT1005");
	inline const TCHAR* const Expected = TEXT("DCT1010");
	inline const TCHAR* const UnexpectedToken = TEXT("DCT1011");

	// Meaning.
	inline const TCHAR* const NoCity = TEXT("DCT2001");
	inline const TCHAR* const DuplicateName = TEXT("DCT2002");
	inline const TCHAR* const UnknownName = TEXT("DCT2003");
	inline const TCHAR* const UnknownArgument = TEXT("DCT2004");
	inline const TCHAR* const MissingArgument = TEXT("DCT2005");
	inline const TCHAR* const WrongArgument = TEXT("DCT2006");
	inline const TCHAR* const DuplicateArgument = TEXT("DCT2007");
	inline const TCHAR* const Dimension = TEXT("DCT2010");
	inline const TCHAR* const Unreachable = TEXT("DCT2020");
	inline const TCHAR* const NotHere = TEXT("DCT2040");
	inline const TCHAR* const BadShape = TEXT("DCT2060");
	inline const TCHAR* const ImportNotResolved = TEXT("DCT2090");
	inline const TCHAR* const NotSupported = TEXT("DCT2091");
	inline const TCHAR* const GrammarNotFound = TEXT("DCT2092");
	inline const TCHAR* const ProfileNotFound = TEXT("DCT2093");
	inline const TCHAR* const SettleNotFound = TEXT("DCT2094");
	/** A district's Yard names a grammar that is not a yard grammar, or a district, a landmark or a wall names a yard grammar as
	 *  the grammar its lots are built with. */
	inline const TCHAR* const NotAYardGrammar = TEXT("DCT2095");
	/** A city's Brands names no brands table its imports hold, or a district, a landmark or a wall names one as its grammar. */
	inline const TCHAR* const BrandsNotFound = TEXT("DCT2096");
	/** A district's Shops names what no brand of the city's brands table sells. */
	inline const TCHAR* const NoBrandSells = TEXT("DCT2097");
	/** A preset no import holds, or a grammar named as one; or a preset's kit the city draws nothing with, or a palette or colour
	 *  of it the kit does not have. */
	inline const TCHAR* const PresetNotFound = TEXT("DCT2098");
	/** A rule of play that does not say one thing to do, or where: no Area, no road drawn by its Along, no Every or Lay. */
	inline const TCHAR* const RuleWrong = TEXT("DCT2099");
	/** A grammar a district, a landmark or a wall builds lots with reads near.* or vista, which read as nothing near there: a
	 *  building is built before the city knows its ways out. */
	inline const TCHAR* const BuildingReadsNodes = TEXT("DCT2100");
	/** A city's Adverts names no adverts table its imports hold, or a district, a landmark or a wall names one as its grammar. */
	inline const TCHAR* const AdvertsNotFound = TEXT("DCT2101");
	/** An adverts table the city names is of another brands table than the city's Brands, or an ad of it is of no brand of it. */
	inline const TCHAR* const AdvertOfNoBrand = TEXT("DCT2102");
	/** Faces marked point("ad") no picture of the city's adverts tables can be shown on: said once with how many (warning). */
	inline const TCHAR* const NoAdvert = TEXT("DCT2103");
	/** Words of the city's signs and ads its atlas of words has no room for, written as triangles: said once, naming them
	 *  (warning). */
	inline const TCHAR* const WordsLeft = TEXT("DCT2104");
	/** A preset of the city's own, imported from anywhere but the library, named as one of the library's (@dreamcity): the
	 *  city's own is the one Preset takes, the library's hidden (info). */
	inline const TCHAR* const PresetHidden = TEXT("DCT2105");
	/** Words of the city's signs and ads in a file face (DreamCity::Lettering::IsFileFace) that cannot be written: a character
	 *  the face has no glyph for, no room in the atlas, or an upright word too long for a cell. A file face's words are laid
	 *  from their cells alone and never as triangles, so each is an error, named. */
	inline const TCHAR* const WordsUnwritten = TEXT("DCT2106");
	/** What a rule of play did: the lots it kept open, the cover it found and laid, the pieces it lowered away (info). */
	inline const TCHAR* const RulePlayed = TEXT("DCT9002");

	// Assets.
	inline const TCHAR* const SplineNotFound = TEXT("DCT8001");
	inline const TCHAR* const PackageNotFound = TEXT("DCT8002");
	inline const TCHAR* const FileNotFound = TEXT("DCT8003");
	inline const TCHAR* const SplineIdShared = TEXT("DCT8004");
	inline const TCHAR* const GroundNotFound = TEXT("DCT8005");
	inline const TCHAR* const PaintNotFound = TEXT("DCT8006");
	inline const TCHAR* const StreetTakesClassWidths = TEXT("DCT8007");
	/** A kind of street surface the decals a game lays over the ground fall on, drawn with a material whose master answers no
	 *  DBuffer decal, or that is not opaque or masked (DreamCity::Project::DecalProblem). */
	inline const TCHAR* const SurfaceTakesNoDecals = TEXT("DCT8008");
	/** A face standing up from the ground -- a kerb's, a deck's edge, a pier, a tunnel's wall -- drawn with a material whose
	 *  master answers DBuffer decals: one laid over the ground runs down it (DreamCity::Project::DecalProblem). */
	inline const TCHAR* const FaceTakesDecals = TEXT("DCT8009");

	// Zones in the level.
	inline const TCHAR* const ZoneDistrictNotFound = TEXT("DCT7001");
	inline const TCHAR* const ZoneGrammarNotFound = TEXT("DCT7002");
	inline const TCHAR* const ZoneWithoutArea = TEXT("DCT7003");
	inline const TCHAR* const ZoneYardNotFound = TEXT("DCT7004");

	// Hand edits.
	inline const TCHAR* const OverriddenLotGone = TEXT("DCT6001");
	inline const TCHAR* const OverriddenPieceGone = TEXT("DCT6002");
	inline const TCHAR* const ClaimedLotGone = TEXT("DCT6003");
	inline const TCHAR* const MovedStationGone = TEXT("DCT6004");
	inline const TCHAR* const OverrideFollows = TEXT("DCT6005");
	/** An anchor's lot the city no longer makes: it stands on the lot it is bound to now (warning). */
	inline const TCHAR* const AnchorLotGone = TEXT("DCT6101");
	/** An anchor farther than its Tolerance from where the bake before put it (error). */
	inline const TCHAR* const AnchorMoved = TEXT("DCT6102");
	/** An anchor bound to no lot (error). */
	inline const TCHAR* const AnchorUnbound = TEXT("DCT6103");
	/** A reserve whose anchor is bound to no lot, or to a landmark's (error). */
	inline const TCHAR* const ReserveUnbound = TEXT("DCT6104");
	/** A reserve's level that is not there to stand on its lot (warning; the bake). */
	inline const TCHAR* const ReserveLevelMissing = TEXT("DCT6105");
	/** A level instance standing for a reserve the .dct no longer says: left where it is (warning; the bake). */
	inline const TCHAR* const ReserveGone = TEXT("DCT6106");
	/** The lots a sightline held down below it (info). */
	inline const TCHAR* const SightlineCapped = TEXT("DCT6111");
	/** A sightline from or to an anchor bound to no lot (error). */
	inline const TCHAR* const SightlineUnbound = TEXT("DCT6112");
	/** A variant whose anchor is bound to no lot, or to one nothing grows on (error). */
	inline const TCHAR* const VariantUnbound = TEXT("DCT6113");
	/** A variant whose Grammar or Overlay the city has not, or is grown with a kit other than its lot's grammar's (error). */
	inline const TCHAR* const VariantGrammar = TEXT("DCT6114");
	/** A road or a junction a city's edits name twice: the first edit of it is kept (warning). What applying the edits says --
	 *  DCT5210 to DCT5212 -- the build says (DreamCityRoadEdits.h). */
	inline const TCHAR* const EditTwice = TEXT("DCT5213");

	// Settling the dressing.
	inline const TCHAR* const Settled = TEXT("DCT9001");

	// Streets and names (City.md, Streets and names).
	/** A city's or a district's Names names no names table its imports hold, or a district, a landmark or a wall names one as
	 *  its grammar. */
	inline const TCHAR* const NamesNotFound = TEXT("DCT4000");
	/** A street the city's streets block names that the city does not have: the name stays in the file, given to nothing
	 *  (warning). */
	inline const TCHAR* const PinnedStreetGone = TEXT("DCT4001");
	/** A street the streets block names twice: the first is kept. */
	inline const TCHAR* const StreetPinnedTwice = TEXT("DCT4002");
	/** The stems of a names table ran out for a format: the streets past them are told apart by {seq}, said once with how many
	 *  (info). */
	inline const TCHAR* const StemsRanOut = TEXT("DCT4003");
	/** A street of the streets block giving both Name and Stem, or neither, or a Stem the names table its street is named from
	 *  does not have. */
	inline const TCHAR* const StreetPinWrong = TEXT("DCT4004");
	/** A format of a names table a city or a district names its streets from is for a class of road the city does not declare:
	 *  it names no street (warning). */
	inline const TCHAR* const NamesClassUnknown = TEXT("DCT4005");
	/** Four doors or more on one side of a street share a number (City.md, Addresses): its numbering's Step may be too wide for
	 *  the doors along it. Said once for each street, of its most crowded number (warning). */
	inline const TCHAR* const NumbersCrowded = TEXT("DCT4006");
	/** AddressFrom given as anything but a point of two lengths, or in a district: the city's alone (City.md, Addresses). */
	inline const TCHAR* const AddressFromWrong = TEXT("DCT4007");
	/** Characters of the city's door plates its atlas of plates has no room for (DreamCity::Words::MostPlateGlyphs): the plates
	 *  with them are written as triangles. Said once, naming them (warning). */
	inline const TCHAR* const PlatesLeft = TEXT("DCT4008");
	/** Shops whose buildings' grammars mark no room with interior() (City.md, Rooms): each one's room is cut from its building's
	 *  footprint, as high as a shop's front. Said once, counting them, for a project to mark its grammars (info). */
	inline const TCHAR* const RoomsGuessed = TEXT("DCT4009");

	// The city's life (Life.md).
	/** A life block, or a routine in it, holds what it does not take. */
	inline const TCHAR* const LifeUnknown = TEXT("DCT3000");
	/** Hours written wrong: not a range of hours, more than two spans, or opening and shutting at once. */
	inline const TCHAR* const LifeHours = TEXT("DCT3001");
	/** Hours for a category no brand of the city's sells: no shop keeps them (warning). */
	inline const TCHAR* const LifeHoursUnsold = TEXT("DCT3002");
	/** The routines' shares do not come to 100%: they are taken as parts of the whole (warning). */
	inline const TCHAR* const LifeShares = TEXT("DCT3003");
	/** A routine's day has hours no stretch of it covers, taken as at home, or stretches over each other, the later taken
	 *  (warning). */
	inline const TCHAR* const LifeDay = TEXT("DCT3004");
	/** No such activity. */
	inline const TCHAR* const LifeActivity = TEXT("DCT3005");
	/** A Jitter outside 0 to 120 minutes, brought within (warning). */
	inline const TCHAR* const LifeJitter = TEXT("DCT3007");
	/** A category, routine or use given twice: the later taken (warning). */
	inline const TCHAR* const LifeTwice = TEXT("DCT3008");
	/** A district's Routines names a routine neither the city nor the library has. */
	inline const TCHAR* const LifeNoRoutine = TEXT("DCT3009");
	/** Parking written wrong: a use and its share of spots taken by day and by night. */
	inline const TCHAR* const LifeParking = TEXT("DCT3010");
	/** A shop's staff routine with stretches of its own: staff keep their shop's hours (warning). */
	inline const TCHAR* const LifeStaff = TEXT("DCT3011");
	inline const TCHAR* const LifeShownNoShop = TEXT("DCT3013");
}
