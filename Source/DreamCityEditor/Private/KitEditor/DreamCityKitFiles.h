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

	/** How a slot is used, in a few words (Kits.md, How a piece is used): its points by kind -- a point laid every so far said
	 *  so -- what it does when hit, whether it is carried, whether it is a door; empty for a slot only seen. */
	FString DescribeUse(const struct FDreamCityKitInteraction& Interaction);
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

	/**
	 * What the edits wrote, a step at a time, to be undone and done again: a step is everything one edit wrote -- the
	 * .dck, and for a rename the grammars that name the slot too -- each file as it was before and after. A write made
	 * outside BeginStep and EndStep is a step of its own. A step that wrote nothing is none.
	 */
	void BeginStep(const FString& What);
	void EndStep();

	/** Writes another text source -- a grammar a rename changes -- from Before to NewText, in its encoding, as a write of
	 *  the open step. False when it is not Before on disk any more, is read-only, or could not be written. */
	bool WriteSource(const FString& Path, const FString& Before, const FString& NewText, EDreamCityKitFileEncoding Encoding);

	/** What Undo would undo and Redo do again; empty when there is nothing to. */
	FString UndoName() const;
	FString RedoName() const;

	/**
	 * Puts every file the last step wrote back as it was before it -- only when each is still as the step left it, else
	 * nothing is written and OutError says which changed -- and keeps the step to be done again. Redo does the step done
	 * last again, likewise. A new step forgets every step undone.
	 */
	bool Undo(FString& OutWhat, FString& OutError);
	bool Redo(FString& OutWhat, FString& OutError);

	/** How many steps are kept to undo; the oldest go past it. */
	static constexpr int32 MaxSteps = 100;

private:
	/** One file a step wrote, as it was before and after. */
	struct FChange
	{
		FString Path;
		FString Before;
		FString After;
		EDreamCityKitFileEncoding Encoding{};
	};

	struct FStep
	{
		FString What;
		TArray<FChange> Changes;
	};

	TArray<FStep> Done;
	TArray<FStep> Undone;
	int32 OpenSteps = 0;
	FString OpenWhat;
	/** Whether the open step has written anything yet: its first write makes it a step. */
	bool bOpenRecorded = false;
	bool bReplaying = false;

	/** A file written, into the open step or a step of its own. */
	void Record(const FString& Path, const FString& Before, const FString& After, EDreamCityKitFileEncoding Encoding);

	/** Writes each file of Step back as it was before it (Back) or after it, when each is as the other side has it. */
	bool Replay(const FStep& Step, bool bBack, FString& OutError);

	FDreamCityPackages Packages;
	TArray<TSharedRef<FDreamCityKitFile>> KitFiles;

	/** Each root watched, with its watch. */
	TArray<TPair<FString, FDelegateHandle>> Watches;

	void OnDirectoryChanged(const TArray<FFileChangeData>& Changes);

	/** The outline and the compile, from the text. */
	static void Derive(FDreamCityKitFile& File);
};
