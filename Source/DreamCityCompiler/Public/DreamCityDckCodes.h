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

	// Assets.
	inline const TCHAR* const NoBounds = TEXT("DCK8001");
	inline const TCHAR* const MeshNotFound = TEXT("DCK8002");
	inline const TCHAR* const MaterialNotFound = TEXT("DCK8003");
}
