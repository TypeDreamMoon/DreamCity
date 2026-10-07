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
	File.Text = NewText;
	Derive(File);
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
