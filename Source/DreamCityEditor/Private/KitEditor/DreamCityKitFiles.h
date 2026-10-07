// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "DreamCityProject.h"

/** How a .dck file is encoded on disk, so it is written back the way it was. */
enum class EDreamCityKitFileEncoding : uint8
{
	Utf8,
	Utf8WithBom,
	/** Written back little-endian, with its byte-order mark. */
	Utf16,
};

/**
 * One .dck file as the kit editor shows it: its text as last read from or written to the disk, and what reading and
 * compiling that text says. The text is the only thing held; everything else is derived from it whenever it changes.
 */
struct FDreamCityKitFile
{
	/** Absolute, with forward slashes. */
	FString Path;

	/** The file as a package names it: "@dreamcity/kits/Kyoto_A", "/Game/kits/Brick". */
	FString Package;

	FString Text;
	EDreamCityKitFileEncoding Encoding = EDreamCityKitFileEncoding::Utf8;

	/** Whether the file has been read at all, and why the last read failed when it did. */
	bool bRead = false;
	FString ReadError;

	FDreamCityDckOutline Outline;
	FDreamCityDckResult Compiled;
};

/** The .dck files under the package roots, read from and written to the disk. */
class FDreamCityKitFiles
{
public:
	explicit FDreamCityKitFiles(const FDreamCityPackages& InPackages);

	/** Finds every .dck file under the roots and reads those whose text changed; files no longer there are dropped. */
	void Scan();

	const TArray<TSharedRef<FDreamCityKitFile>>& Files() const;
	TSharedPtr<FDreamCityKitFile> Find(const FString& Path) const;

	/** The roots that exist, as absolute directories with forward slashes. */
	TArray<FString> Roots() const;

	/** Reads the file from the disk again; true if what it holds changed. */
	bool Reload(FDreamCityKitFile& File);

	/**
	 * Writes NewText into the file, in its encoding, and derives everything from it again. Refused, with OutError, when
	 * the file is read-only, or when its text on disk is no longer what was last read -- it is then read again, so the
	 * edit can be made against what is there.
	 */
	bool Write(FDreamCityKitFile& File, const FString& NewText, FString& OutError);

private:
	FDreamCityPackages Packages;
	TArray<TSharedRef<FDreamCityKitFile>> KitFiles;

	/** The outline and the compile, from the text. */
	static void Derive(FDreamCityKitFile& File);
};
