// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "DreamCityProject.h"

struct FFileChangeData;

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

namespace DreamCity::KitEditor
{
	/**
	 * The asset a .dck names, by its package ("/Game/Kit/SM_Wall") or its object path, of Class: loaded when it is not
	 * already, quietly; null when there is none.
	 */
	UObject* LoadKitAsset(const FString& Path, UClass* Class);

	template <typename AssetType>
	AssetType* LoadKitAsset(const FString& Path)
	{
		return Cast<AssetType>(LoadKitAsset(Path, AssetType::StaticClass()));
	}
}

/** The .dck files under the package roots, read from and written to the disk, and watched there. */
class FDreamCityKitFiles
{
public:
	explicit FDreamCityKitFiles(const FDreamCityPackages& InPackages);
	~FDreamCityKitFiles();

	/** Broadcast once a file under the roots was added, removed, or changed by something other than Write. */
	FSimpleMulticastDelegate OnChanged;

	/** Watches the roots that exist, so a file edited in a text editor is read again without asking. */
	void Watch();

	/**
	 * Finds every .dck file under the roots and reads it; files no longer there are dropped. True if a file was added
	 * or dropped, or read with a text it did not hold.
	 */
	bool Scan();

	const TArray<TSharedRef<FDreamCityKitFile>>& Files() const;
	TSharedPtr<FDreamCityKitFile> Find(const FString& Path) const;

	/** The roots that exist, as absolute directories with forward slashes. */
	TArray<FString> Roots() const;

	/** Every .dcg file under the roots, absolute with forward slashes, in order. */
	TArray<FString> GrammarFiles() const;

	/** Reads the file from the disk again; true if what it holds changed. */
	bool Reload(FDreamCityKitFile& File);

	/**
	 * Writes NewText into the file, in its encoding, and derives everything from it again. Refused, with OutError, when
	 * the file is read-only, or when its text on disk is no longer what was last read -- it is then read again, so the
	 * edit can be made against what is there.
	 */
	bool Write(FDreamCityKitFile& File, const FString& NewText, FString& OutError);

	/** Reads a text source, and says how it is encoded; false when it cannot be read. */
	static bool ReadText(const FString& Path, FString& OutText, EDreamCityKitFileEncoding& OutEncoding);

	/** Writes a text source in the encoding it was read in. */
	static bool WriteText(const FString& Path, const FString& Text, EDreamCityKitFileEncoding Encoding);

private:
	FDreamCityPackages Packages;
	TArray<TSharedRef<FDreamCityKitFile>> KitFiles;

	/** Each root watched, with its watch. */
	TArray<TPair<FString, FDelegateHandle>> Watches;

	void OnDirectoryChanged(const TArray<FFileChangeData>& Changes);

	/** The outline and the compile, from the text. */
	static void Derive(FDreamCityKitFile& File);
};
