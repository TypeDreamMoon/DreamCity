// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

/** The codes, so tests and tools name them instead of repeating strings. Docs/Grammar.md lists what each means. */
namespace DreamCity::GrammarCodes
{
	// Lexing and parsing.
	inline const TCHAR* const UnknownCharacter = TEXT("DCG1001");
	inline const TCHAR* const UnterminatedString = TEXT("DCG1002");
	inline const TCHAR* const UnterminatedComment = TEXT("DCG1003");
	inline const TCHAR* const BadNumber = TEXT("DCG1004");
	inline const TCHAR* const BadEscape = TEXT("DCG1005");
	inline const TCHAR* const Expected = TEXT("DCG1010");
	inline const TCHAR* const UnexpectedToken = TEXT("DCG1011");
	inline const TCHAR* const NothingMayFollow = TEXT("DCG1012");
	inline const TCHAR* const BadFitString = TEXT("DCG1020");

	// Meaning.
	inline const TCHAR* const UnknownSymbol = TEXT("DCG2001");
	inline const TCHAR* const DuplicateName = TEXT("DCG2002");
	inline const TCHAR* const UnknownName = TEXT("DCG2003");
	inline const TCHAR* const UnknownArgument = TEXT("DCG2004");
	inline const TCHAR* const MissingArgument = TEXT("DCG2005");
	inline const TCHAR* const WrongArgument = TEXT("DCG2006");
	inline const TCHAR* const DuplicateArgument = TEXT("DCG2007");
	inline const TCHAR* const Dimension = TEXT("DCG2010");
	inline const TCHAR* const UnreachableRule = TEXT("DCG2020");
	inline const TCHAR* const SymbolCase = TEXT("DCG2021");
	inline const TCHAR* const MissingSize = TEXT("DCG2030");
	inline const TCHAR* const AutoOnNonTerminal = TEXT("DCG2031");
	inline const TCHAR* const ConflictingSize = TEXT("DCG2032");
	inline const TCHAR* const OverrideNotInPattern = TEXT("DCG2033");
	inline const TCHAR* const NotConstant = TEXT("DCG2040");
	inline const TCHAR* const NoStartSymbol = TEXT("DCG2050");
	inline const TCHAR* const BadComp = TEXT("DCG2060");
	inline const TCHAR* const UnknownKitSlot = TEXT("DCG2070");
	inline const TCHAR* const Reserved = TEXT("DCG2080");
	inline const TCHAR* const NotInProfile = TEXT("DCG2081");
	inline const TCHAR* const ImportNotResolved = TEXT("DCG2090");

	// Expanding a lot.
	inline const TCHAR* const BadLot = TEXT("DCG5001");
	inline const TCHAR* const NotApplicable = TEXT("DCG5002");
	inline const TCHAR* const PolygonCollapsed = TEXT("DCG5010");
	inline const TCHAR* const PartySetBack = TEXT("DCG5011");
	inline const TCHAR* const PartyBuiltTwice = TEXT("DCG5012");
	inline const TCHAR* const SplitGap = TEXT("DCG5020");
	inline const TCHAR* const SplitTooShort = TEXT("DCG5021");
	inline const TCHAR* const BadSize = TEXT("DCG5022");
	inline const TCHAR* const TooManyRepeats = TEXT("DCG5023");
	inline const TCHAR* const RoofConcave = TEXT("DCG5030");
	inline const TCHAR* const RoofNoPitch = TEXT("DCG5031");
	inline const TCHAR* const DepthExceeded = TEXT("DCG5040");
	inline const TCHAR* const BudgetExceeded = TEXT("DCG5041");
	inline const TCHAR* const MissingKitSlot = TEXT("DCG5050");
	inline const TCHAR* const MissingLotValue = TEXT("DCG5051");
	inline const TCHAR* const MissingField = TEXT("DCG5052");
	inline const TCHAR* const BadValue = TEXT("DCG5060");
	inline const TCHAR* const DecalNotLevel = TEXT("DCG5061");
	/** A pack is laid whole, at its own size: Fit = None or Center; given another, nothing of it is laid. */
	inline const TCHAR* const PackNotWhole = TEXT("DCG5062");
	/** occupy(Of = Door, Shop or Home) holds ground by the ways out along a street: in a street profile only. */
	inline const TCHAR* const OccupyNotHere = TEXT("DCG5063");
	/** occupy holds ground: on a level scope only -- a lot, a yard, a band of a street's section. */
	inline const TCHAR* const OccupyNotLevel = TEXT("DCG5064");
	/** A piece of the dressing stands in a walk(), once it is settled. */
	inline const TCHAR* const InTheWalk = TEXT("DCG5070");
	/** What is left clear across a walk() is narrower than its Min. */
	inline const TCHAR* const WalkTooNarrow = TEXT("DCG5071");
	/** Two ads of an adverts table whose texts are known to a localization by one key: of one brand, neither given an Id. */
	inline const TCHAR* const AdTextKeyShared = TEXT("DCG5072");
	/** A point laid Every so far along a box shorter than that: none is laid there. A warning. */
	inline const TCHAR* const EveryTooShort = TEXT("DCG5080");

	// Names tables (City.md, Streets and names).
	/** A names table with no Stems, or an empty set of them. */
	inline const TCHAR* const NamesWithoutStems = TEXT("DCG5090");
	/** A format of a names table with a {placeholder} it does not know. */
	inline const TCHAR* const NamesUnknownPlaceholder = TEXT("DCG5091");
	/** A stem given twice in one names table: the second is not drawn. A warning. */
	inline const TCHAR* const NamesStemTwice = TEXT("DCG5092");
	/** A names table's Numbers saying Odd or Step wrongly. */
	inline const TCHAR* const NamesNumbersWrong = TEXT("DCG5093");

	// Raised signs (Grammar.md, Signs; City.md, Raised signs).
	/** Raised or Bevel on a point that writes no words -- anything but a point("sign") -- or a Bevel with no Raised. */
	inline const TCHAR* const RaisedNotOnSign = TEXT("DCG5094");
	/** Raised other than a length from 0.5 cm to 30 cm, or a Bevel other than a length more than none, with from 1 to 4 steps. */
	inline const TCHAR* const RaisedOutOfRange = TEXT("DCG5095");
	/** A Bevel wider than its letters are raised. */
	inline const TCHAR* const BevelTooDeep = TEXT("DCG5096");

	// Interiors (Grammar.md, Interiors; City.md, Rooms).
	/** interior() on a scope that is not level -- a side face, a line: no room is kept (warning). */
	inline const TCHAR* const InteriorNotLevel = TEXT("DCG5097");
	/** interior() whose kind is no word, or a Height other than a length from 2 m to 10 m, or a Wall other than one up to 1 m. */
	inline const TCHAR* const InteriorOutOfRange = TEXT("DCG5098");
	/** A second room of one kind on one lot's building: the first is kept (warning). */
	inline const TCHAR* const InteriorTwice = TEXT("DCG5099");
	// Room grammars (Grammar.md, Room grammars).
	/** room.* read in a grammar that furnishes no room (error). */
	inline const TCHAR* const RoomValueOutside = TEXT("DCG5100");
	/** A room grammar with no Room to start from: no room is furnished by it (error). */
	inline const TCHAR* const RoomNoStart = TEXT("DCG5101");
	/** lining or keep in a grammar that furnishes no room (error). */
	inline const TCHAR* const RoomOnlyOutside = TEXT("DCG5102");
	/** keep's Door or Aisle other than a length up to 5 m (error written, clamped and said read). */
	inline const TCHAR* const KeepOutOfRange = TEXT("DCG5103");
	/** A footprint's parts narrower than the least a building is built across, cut away before its grammar builds: an arm
	 *  of the lot that its setbacks did not take (info, with how much). */
	inline const TCHAR* const NarrowPartCut = TEXT("DCG5104");
}
