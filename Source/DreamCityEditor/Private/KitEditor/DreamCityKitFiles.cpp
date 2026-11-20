// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/DreamCityKitFiles.h"

#include "DirectoryWatcherModule.h"
#include "Engine/StaticMesh.h"
#include "IDirectoryWatcher.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace DreamCityKitFilesPrivate
{
	/** Mesh bounds for Size = auto and Pivot = auto, from the assets: loaded ones as they are, others from the disk. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const UStaticMesh* Mesh = DreamCity::KitEditor::LoadKitAsset<UStaticMesh>(Path);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}

		virtual bool MaterialExists(const FString& Path) const override
		{
			return DreamCity::KitEditor::LoadKitAsset<UMaterialInterface>(Path) != nullptr;
		}
	};

	IDirectoryWatcher* DirectoryWatcher()
	{
		FDirectoryWatcherModule* Module = FModuleManager::Get().LoadModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
		return Module ? Module->Get() : nullptr;
	}

	FString Normalized(const FString& Path)
	{
		FString Out = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Out);
		return Out;
	}

	/** "@dreamcity/kits/Kyoto_A" for <Library>/kits/Kyoto_A.dck, "/Game/kits/Brick" under the project's root. */
	FString PackageOf(const FString& Scope, const FString& Root, const FString& Path)
	{
		FString Relative = Path;
		FPaths::MakePathRelativeTo(Relative, *(Root / TEXT("")));
		Relative = FPaths::GetBaseFilename(Relative, false);
		return Scope == TEXT("Game") ? TEXT("/Game/") + Relative : FString::Printf(TEXT("@%s/%s"), *Scope, *Relative);
	}
}

namespace DreamCity::KitEditor
{
	UObject* LoadKitAsset(const FString& Path, UClass* Class)
	{
		// "/Game/Kit/SM_Wall" names the asset "/Game/Kit/SM_Wall.SM_Wall".
		int32 Dot = INDEX_NONE;
		const FString PackageName = Path.FindChar(TEXT('.'), Dot) ? Path.Left(Dot) : Path;
		if (!FPackageName::IsValidLongPackageName(PackageName))
		{
			return nullptr;
		}
		const FString ObjectPath = Dot != INDEX_NONE ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		UObject* Asset = StaticFindObject(Class, nullptr, *ObjectPath);
		if (!Asset && FPackageName::DoesPackageExist(PackageName))
		{
			Asset = StaticLoadObject(Class, nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		return Asset && Asset->IsA(Class) ? Asset : nullptr;
	}

	FString DescribeUse(const FDreamCityKitInteraction& Interaction)
	{
		TArray<FString> Parts;
		// Its points by kind, in the order first written; one laid every so far, as such.
		TArray<FName> Kinds;
		for (const FDreamCityKitPoint& Point : Interaction.Points)
		{
			Kinds.AddUnique(Point.Kind);
		}
		for (const FName& Kind : Kinds)
		{
			int32 Count = 0;
			double Every = 0.0;
			for (const FDreamCityKitPoint& Point : Interaction.Points)
			{
				if (Point.Kind == Kind)
				{
					++Count;
					Every = FMath::Max(Every, Point.Every);
				}
			}
			Parts.Add(Every > 0.0 ? FString::Printf(TEXT("%s every %gcm"), *Kind.ToString(), Every) : Count > 1 ? FString::Printf(TEXT("%d %s"), Count, *Kind.ToString())
				: Kind.ToString());
		}
		const auto Reaction = [](const EDreamCityPieceReaction Reaction)
		{
			return StaticEnum<EDreamCityPieceReaction>()->GetNameStringByValue(static_cast<int64>(Reaction));
		};
		if (Interaction.React.bSaid)
		{
			TArray<FString> Ways;
			if (Interaction.React.Knock != EDreamCityPieceReaction::Unsaid)
			{
				Ways.Add(TEXT("knocked: ") + Reaction(Interaction.React.Knock));
			}
			if (Interaction.React.Kick != EDreamCityPieceReaction::Unsaid)
			{
				Ways.Add(TEXT("kicked: ") + Reaction(Interaction.React.Kick));
			}
			Parts.Add(Ways.IsEmpty() ? FString(TEXT("reacts")) : FString::Join(Ways, TEXT(", ")));
		}
		if (Interaction.Carry.bSaid)
		{
			Parts.Add(Interaction.Carry.Hands == 2 ? TEXT("carried in both hands") : TEXT("carried"));
		}
		if (Interaction.Door.bSaid)
		{
			Parts.Add(Interaction.Door.Kind == EDreamCityDoorOpening::Slide ? TEXT("a sliding door") : Interaction.Door.Kind == EDreamCityDoorOpening::Pass ? TEXT("a curtain gone through")
				: TEXT("a door"));
		}
		return FString::Join(Parts, TEXT("; "));
	}
}

FDreamCityKitFiles::FDreamCityKitFiles(const FDreamCityPackages& InPackages)
	: Packages(InPackages)
{
}

FDreamCityKitFiles::~FDreamCityKitFiles()
{
	FDirectoryWatcherModule* Module = FModuleManager::GetModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	IDirectoryWatcher* Watcher = Module ? Module->Get() : nullptr;
	for (const TPair<FString, FDelegateHandle>& Watch : Watches)
	{
		if (Watcher)
		{
			Watcher->UnregisterDirectoryChangedCallback_Handle(Watch.Key, Watch.Value);
		}
	}
}

void FDreamCityKitFiles::Watch()
{
	using namespace DreamCityKitFilesPrivate;
	IDirectoryWatcher* Watcher = DirectoryWatcher();
	if (!Watcher)
	{
		return;
	}
	for (const FString& Root : Roots())
	{
		if (Watches.ContainsByPredicate([&Root](const TPair<FString, FDelegateHandle>& Watch) { return Watch.Key == Root; }))
		{
			continue;
		}
		FDelegateHandle Handle;
		if (Watcher->RegisterDirectoryChangedCallback_Handle(Root, IDirectoryWatcher::FDirectoryChanged::CreateRaw(this, &FDreamCityKitFiles::OnDirectoryChanged), Handle))
		{
			Watches.Emplace(Root, Handle);
		}
	}
}

void FDreamCityKitFiles::OnDirectoryChanged(const TArray<FFileChangeData>& Changes)
{
	using namespace DreamCityKitFilesPrivate;
	bool bChanged = false;
	bool bScan = false;
	for (const FFileChangeData& Change : Changes)
	{
		if (Change.Action == FFileChangeData::FCA_RescanRequired)
		{
			bScan = true;
			continue;
		}
		if (!FPaths::GetExtension(Change.Filename).Equals(TEXT("dck"), ESearchCase::IgnoreCase))
		{
			continue;
		}
		const TSharedPtr<FDreamCityKitFile> File = Find(Normalized(Change.Filename));
		if (!File || Change.Action != FFileChangeData::FCA_Modified)
		{
			bScan = true;
			continue;
		}
		// A file written by Write reads back as the text it holds already, and is no change.
		bChanged |= Reload(*File);
	}
	if (bScan)
	{
		bChanged |= Scan();
	}
	if (bChanged)
	{
		OnChanged.Broadcast();
	}
}

const TArray<TSharedRef<FDreamCityKitFile>>& FDreamCityKitFiles::Files() const
{
	return KitFiles;
}

TSharedPtr<FDreamCityKitFile> FDreamCityKitFiles::Find(const FString& Path) const
{
	const TSharedRef<FDreamCityKitFile>* Found = KitFiles.FindByPredicate([&Path](const TSharedRef<FDreamCityKitFile>& File) { return File->Path == Path; });
	return Found ? TSharedPtr<FDreamCityKitFile>(*Found) : nullptr;
}

TArray<FString> FDreamCityKitFiles::Roots() const
{
	using namespace DreamCityKitFilesPrivate;
	TArray<FString> Scopes;
	Packages.Roots.GetKeys(Scopes);
	Scopes.Sort();
	TArray<FString> Out;
	for (const FString& Scope : Scopes)
	{
		const FString Root = Normalized(Packages.Roots[Scope]);
		if (IFileManager::Get().DirectoryExists(*Root))
		{
			Out.Add(Root);
		}
	}
	return Out;
}

TArray<FString> FDreamCityKitFiles::GrammarFiles() const
{
	using namespace DreamCityKitFilesPrivate;
	TArray<FString> Out;
	for (const FString& Root : Roots())
	{
		TArray<FString> Paths;
		IFileManager::Get().FindFilesRecursive(Paths, *Root, TEXT("*.dcg"), true, false);
		for (const FString& Path : Paths)
		{
			Out.AddUnique(Normalized(Path));
		}
	}
	Out.Sort();
	return Out;
}

bool FDreamCityKitFiles::ReadText(const FString& Path, FString& OutText, EDreamCityKitFileEncoding& OutEncoding)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
	{
		return false;
	}
	OutEncoding = EDreamCityKitFileEncoding::Utf8;
	if (Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF)
	{
		OutEncoding = EDreamCityKitFileEncoding::Utf8WithBom;
	}
	else if (Bytes.Num() >= 2 && ((Bytes[0] == 0xFF && Bytes[1] == 0xFE) || (Bytes[0] == 0xFE && Bytes[1] == 0xFF)))
	{
		OutEncoding = EDreamCityKitFileEncoding::Utf16;
	}
	FFileHelper::BufferToString(OutText, Bytes.GetData(), Bytes.Num());
	return true;
}

bool FDreamCityKitFiles::WriteText(const FString& Path, const FString& Text, const EDreamCityKitFileEncoding Encoding)
{
	FFileHelper::EEncodingOptions Options = FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
	if (Encoding == EDreamCityKitFileEncoding::Utf8WithBom)
	{
		Options = FFileHelper::EEncodingOptions::ForceUTF8;
	}
	else if (Encoding == EDreamCityKitFileEncoding::Utf16)
	{
		Options = FFileHelper::EEncodingOptions::ForceUnicode;
	}
	return FFileHelper::SaveStringToFile(Text, *Path, Options);
}

bool FDreamCityKitFiles::Scan()
{
	using namespace DreamCityKitFilesPrivate;
	TArray<FString> Scopes;
	Packages.Roots.GetKeys(Scopes);
	Scopes.Sort();
	TArray<TSharedRef<FDreamCityKitFile>> Found;
	bool bChanged = false;
	int32 Kept = 0;
	for (const FString& Scope : Scopes)
	{
		const FString Root = Normalized(Packages.Roots[Scope]);
		if (!IFileManager::Get().DirectoryExists(*Root))
		{
			continue;
		}
		TArray<FString> Paths;
		IFileManager::Get().FindFilesRecursive(Paths, *Root, TEXT("*.dck"), true, false);
		Paths.Sort();
		for (const FString& Each : Paths)
		{
			const FString Path = Normalized(Each);
			if (Found.ContainsByPredicate([&Path](const TSharedRef<FDreamCityKitFile>& File) { return File->Path == Path; }))
			{
				continue;
			}
			const TSharedPtr<FDreamCityKitFile> Known = Find(Path);
			const TSharedRef<FDreamCityKitFile> File = Known ? Known.ToSharedRef() : MakeShared<FDreamCityKitFile>();
			File->Path = Path;
			File->Package = PackageOf(Scope, Root, Path);
			bChanged |= Reload(*File);
			Kept += Known ? 1 : 0;
			Found.Add(File);
		}
	}
	bChanged |= Kept != KitFiles.Num();
	KitFiles = MoveTemp(Found);
	return bChanged;
}

bool FDreamCityKitFiles::Reload(FDreamCityKitFile& File)
{
	using namespace DreamCityKitFilesPrivate;
	FString Text;
	EDreamCityKitFileEncoding Encoding = EDreamCityKitFileEncoding::Utf8;
	if (!ReadText(File.Path, Text, Encoding))
	{
		const bool bChanged = !File.bRead || File.ReadError.IsEmpty();
		File.bRead = true;
		File.ReadError = TEXT("the file cannot be read");
		File.Text.Reset();
		Derive(File);
		return bChanged;
	}
	if (File.bRead && File.ReadError.IsEmpty() && File.Encoding == Encoding && File.Text.Equals(Text, ESearchCase::CaseSensitive))
	{
		return false;
	}
	File.bRead = true;
	File.ReadError.Reset();
	File.Text = MoveTemp(Text);
	File.Encoding = Encoding;
	Derive(File);
	return true;
}

bool FDreamCityKitFiles::Write(FDreamCityKitFile& File, const FString& NewText, FString& OutError)
{
	using namespace DreamCityKitFilesPrivate;
	const FString Name = FPaths::GetCleanFilename(File.Path);
	FString OnDisk;
	EDreamCityKitFileEncoding Encoding = EDreamCityKitFileEncoding::Utf8;
	if (!ReadText(File.Path, OnDisk, Encoding))
	{
		Reload(File);
		OutError = FString::Printf(TEXT("%s cannot be read any more, so it was not written"), *Name);
		return false;
	}
	if (!OnDisk.Equals(File.Text, ESearchCase::CaseSensitive))
	{
		Reload(File);
		OutError = FString::Printf(TEXT("%s changed on disk since it was read; it has been read again, make the edit again"), *Name);
		return false;
	}
	if (IFileManager::Get().IsReadOnly(*File.Path))
	{
		OutError = FString::Printf(TEXT("%s is read-only: check it out or make it writable, then make the edit again"), *Name);
		return false;
	}
	if (!WriteText(File.Path, NewText, File.Encoding))
	{
		OutError = FString::Printf(TEXT("%s could not be written"), *Name);
		return false;
	}
	if (!bReplaying)
	{
		Record(File.Path, File.Text, NewText, File.Encoding);
	}
	File.Text = NewText;
	Derive(File);
	return true;
}

void FDreamCityKitFiles::BeginStep(const FString& What)
{
	if (OpenSteps++ == 0)
	{
		OpenWhat = What;
		bOpenRecorded = false;
	}
}

void FDreamCityKitFiles::EndStep()
{
	if (OpenSteps > 0 && --OpenSteps == 0)
	{
		bOpenRecorded = false;
	}
}

void FDreamCityKitFiles::Record(const FString& Path, const FString& Before, const FString& After, const EDreamCityKitFileEncoding Encoding)
{
	// The first write of an open step makes the step; a write outside one is one.
	if (OpenSteps == 0 || !bOpenRecorded)
	{
		FStep& Step = Done.AddDefaulted_GetRef();
		Step.What = OpenSteps > 0 && !OpenWhat.IsEmpty() ? OpenWhat : FString::Printf(TEXT("edit of %s"), *FPaths::GetCleanFilename(Path));
		bOpenRecorded = OpenSteps > 0;
		Undone.Reset();
		if (Done.Num() > MaxSteps)
		{
			Done.RemoveAt(0);
		}
	}
	Done.Last().Changes.Add({ Path, Before, After, Encoding });
}

bool FDreamCityKitFiles::WriteSource(const FString& Path, const FString& Before, const FString& NewText, const EDreamCityKitFileEncoding Encoding)
{
	FString OnDisk;
	EDreamCityKitFileEncoding Read = Encoding;
	if (!ReadText(Path, OnDisk, Read) || !OnDisk.Equals(Before, ESearchCase::CaseSensitive) || IFileManager::Get().IsReadOnly(*Path) || !WriteText(Path, NewText, Encoding))
	{
		return false;
	}
	if (!bReplaying)
	{
		Record(Path, Before, NewText, Encoding);
	}
	return true;
}

FString FDreamCityKitFiles::UndoName() const
{
	return Done.IsEmpty() ? FString() : Done.Last().What;
}

FString FDreamCityKitFiles::RedoName() const
{
	return Undone.IsEmpty() ? FString() : Undone.Last().What;
}

bool FDreamCityKitFiles::Replay(const FStep& Step, const bool bBack, FString& OutError)
{
	// Every file as the other side of the step has it, before anything is written: a file changed since by something
	// else -- a text editor, a pull -- leaves them all as they are.
	for (const FChange& Change : Step.Changes)
	{
		const FString& Expected = bBack ? Change.After : Change.Before;
		const TSharedPtr<FDreamCityKitFile> Known = Find(Change.Path);
		FString Now;
		EDreamCityKitFileEncoding Encoding = Change.Encoding;
		const bool bRead = Known ? true : ReadText(Change.Path, Now, Encoding);
		if (!bRead || !(Known ? Known->Text : Now).Equals(Expected, ESearchCase::CaseSensitive))
		{
			OutError = FString::Printf(TEXT("%s changed since \"%s\"; nothing was %s"), *FPaths::GetCleanFilename(Change.Path), *Step.What, bBack ? TEXT("undone") : TEXT("done again"));
			return false;
		}
		if (IFileManager::Get().IsReadOnly(*Change.Path))
		{
			OutError = FString::Printf(TEXT("%s is read-only: check it out or make it writable; nothing was %s"), *FPaths::GetCleanFilename(Change.Path), bBack ? TEXT("undone") : TEXT("done again"));
			return false;
		}
	}
	TGuardValue<bool> Replaying(bReplaying, true);
	for (int32 Index = 0; Index < Step.Changes.Num(); ++Index)
	{
		const FChange& Change = Step.Changes[bBack ? Step.Changes.Num() - 1 - Index : Index];
		const FString& Target = bBack ? Change.Before : Change.After;
		const TSharedPtr<FDreamCityKitFile> Known = Find(Change.Path);
		const bool bWritten = Known ? Write(*Known, Target, OutError) : WriteSource(Change.Path, bBack ? Change.After : Change.Before, Target, Change.Encoding);
		if (!bWritten)
		{
			if (OutError.IsEmpty())
			{
				OutError = FString::Printf(TEXT("%s could not be written"), *FPaths::GetCleanFilename(Change.Path));
			}
			return false;
		}
	}
	return true;
}

bool FDreamCityKitFiles::Undo(FString& OutWhat, FString& OutError)
{
	if (Done.IsEmpty())
	{
		OutError = TEXT("nothing to undo");
		return false;
	}
	OutWhat = Done.Last().What;
	if (!Replay(Done.Last(), true, OutError))
	{
		return false;
	}
	Undone.Add(Done.Pop());
	return true;
}

bool FDreamCityKitFiles::Redo(FString& OutWhat, FString& OutError)
{
	if (Undone.IsEmpty())
	{
		OutError = TEXT("nothing to do again");
		return false;
	}
	OutWhat = Undone.Last().What;
	if (!Replay(Undone.Last(), false, OutError))
	{
		return false;
	}
	Done.Add(Undone.Pop());
	return true;
}

void FDreamCityKitFiles::Derive(FDreamCityKitFile& File)
{
	using namespace DreamCityKitFilesPrivate;
	if (!File.ReadError.IsEmpty())
	{
		File.Outline = FDreamCityDckOutline();
		File.Compiled = FDreamCityDckResult();
		return;
	}
	const FAssetMeshes Meshes;
	File.Outline = DreamCity::Dck::Outline(File.Text);
	File.Compiled = DreamCity::Dck::Compile(File.Text, &Meshes);
}
