// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UScriptStruct;

// A struct's properties written in binary -- no name or size per field, names once each in a table beside them -- and,
// beside that, how every struct reached was laid out when it was written: the schema. A build whose structs are as they
// were reads the bytes straight back; one whose structs have changed reads them by the schema instead, field by field by
// name: a field added since keeps its default, a field gone or of another kind is passed over, a field moved is found
// where it was written. What a city's asset keeps of its grammars is written so (FDreamCityExpansion), so that changing
// those structs does not leave every city baked before unable to grow its lots.

namespace DreamCity::BinarySchema
{
	/**
	 * Value, an instance of Struct, in binary into OutBytes, each name it holds an index into OutNames; and into OutSchema
	 * how each struct reached is laid out, Struct's first. OutSchema is left empty when a property is of a kind the schema
	 * cannot describe (an object, a set, a delegate): such a value reads back only into the structs it was written from.
	 */
	DREAMCITYELEMENTS_API void Write(const UScriptStruct& Struct, const void* Value, TArray<uint8>& OutBytes, TArray<FString>& OutNames, TArray<FString>& OutSchema);

	/** Bytes and Names as Write wrote them, read into Value, a default instance of Struct as it is now laid out: exactly when
	 *  Struct is as it was, else by Schema. False when they do not read to their end -- Value is then as far as it got. */
	DREAMCITYELEMENTS_API bool Read(const UScriptStruct& Struct, void* Value, const TArray<uint8>& Bytes, const TArray<FString>& Names, const TArray<FString>& Schema);

	/** How Struct and every struct it reaches are laid out now, as Write would describe them: what Read compares a schema
	 *  with. Empty when a property is of a kind the schema cannot describe. */
	DREAMCITYELEMENTS_API TArray<FString> SchemaOf(const UScriptStruct& Struct);
}
