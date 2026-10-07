// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityKit.h"

class FDreamCityPCGRunner;
class UDreamCityData;

// A city and everything it names, compiled together: the .dct, the .dcg grammars it imports, the .dck kits those name.
// Text is read through IDreamCityTextFiles, packages are found through FDreamCityPackages, splines and mesh bounds come
// from the sources given, so the whole compile runs the same in the editor, in a commandlet and in a test.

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

	/** "dreamcity": the plugin's Library folder; "Game": the project's DCity folder. */
	static FDreamCityPackages Default();
};

struct FDreamCityProjectSources
{
	/** Null reads the disk. */
	const IDreamCityTextFiles* Files = nullptr;
	const IDreamCityDctSplines* Splines = nullptr;
	const IDreamCityDckMeshes* Meshes = nullptr;
	FDreamCityPackages Packages = FDreamCityPackages::Default();
};

/** A city compiled with every grammar and kit it names. */
struct DREAMCITYCOMPILER_API FDreamCityCompiledCity
{
	FDreamCityDefinition Definition;

	/** By grammar name. */
	TMap<FName, FDreamCityGrammarIR> Grammars;

	/** By package, the name grammars give them by. */
	TMap<FString, FDreamCityKit> Kits;

	/** Every file read, with a fingerprint of its text: what a compiled city is checked against to know it is stale. */
	TMap<FString, FString> Sources;

	TArray<FDreamCityDiagnostic> Diagnostics;

	bool HasErrors() const;
};

/** A compiled city laid out, and every lot that has a grammar expanded with it. */
struct DREAMCITYCOMPILER_API FDreamCityBuiltCity
{
	FDreamCityLayout Layout;

	/** One per lot, in the layout's order; empty for a lot with no grammar to expand. */
	TArray<FDreamCityGrammarOutput> Buildings;

	/** The layout's and the expansions', each expansion's reported once per code and lot. */
	TArray<FDreamCityDiagnostic> Diagnostics;
};

namespace DreamCity::Project
{
	/** The fingerprint of a source's text: 64-bit XXH3 of its UTF-8, in hex. */
	DREAMCITYCOMPILER_API FString Fingerprint(FStringView Text);

	/**
	 * Compiles the .dct at File and everything it names: each import as a .dcg, each grammar's Kit as a .dck. Every
	 * diagnostic carries the file it is about. A grammar a district or a landmark names but no import holds is reported;
	 * its lots stay open.
	 */
	DREAMCITYCOMPILER_API FDreamCityCompiledCity CompileCity(const FString& File, const FDreamCityProjectSources& Sources = FDreamCityProjectSources());

	/** Lays the compiled city out and expands every lot whose grammar it holds. */
	DREAMCITYCOMPILER_API FDreamCityBuiltCity BuildCity(const FDreamCityCompiledCity& City, FDreamCityPCGRunner* Runner = nullptr);

	/**
	 * Fills a city's asset from the compiled and built city: its layout, its streets and the grammars' polygons as
	 * triangles, its kit pieces grouped by mesh. A piece whose slot has no mesh, or a mesh MeshExists does not know, is
	 * the engine's unit cube made the slot's box.
	 */
	DREAMCITYCOMPILER_API void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists);
}
