// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDrawRoadsCommandlet.h"

#include "Components/SplineComponent.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "DreamCitySplineActor.h"
#include "DreamCityWorldCompile.h"
#include "EditorWorldUtils.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Hash/xxhash.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace DreamCityDrawRoadsPrivate
{
	/** A road written point by point: its name, where its statement's value starts and ends in the text -- line( to the ) that
	 *  closes it -- and the road the city made of it. */
	struct FWritten
	{
		FString Name;
		int32 From = 0;
		int32 To = 0;
		const FDreamCityRoad* Road = nullptr;
	};

	bool IsNameChar(const TCHAR Char)
	{
		return FChar::IsAlnum(Char) || Char == TEXT('_');
	}

	/** Where the bracket opened at Open closes, strings and comments skipped; INDEX_NONE where it does not. */
	int32 Closing(const FString& Text, const int32 Open)
	{
		int32 Depth = 0;
		for (int32 At = Open; At < Text.Len(); ++At)
		{
			const TCHAR Char = Text[At];
			if (Char == TEXT('"'))
			{
				for (++At; At < Text.Len() && Text[At] != TEXT('"'); ++At)
				{
					At += Text[At] == TEXT('\\') ? 1 : 0;
				}
			}
			else if (Char == TEXT('/') && At + 1 < Text.Len() && Text[At + 1] == TEXT('/'))
			{
				while (At < Text.Len() && Text[At] != TEXT('\n'))
				{
					++At;
				}
			}
			else if (Char == TEXT('('))
			{
				++Depth;
			}
			else if (Char == TEXT(')') && --Depth == 0)
			{
				return At;
			}
		}
		return INDEX_NONE;
	}

	/** Every statement of the text that says Name = line(...), not in a comment, whose road the city made: by the identity
	 *  a road drawn in the text has, the hash of its name. */
	TArray<FWritten> FindWritten(const FString& Text, const FDreamCityDefinition& Definition)
	{
		TArray<FWritten> Out;
		int32 LineStart = 0;
		while (LineStart < Text.Len())
		{
			int32 LineEnd = LineStart;
			while (LineEnd < Text.Len() && Text[LineEnd] != TEXT('\n'))
			{
				++LineEnd;
			}
			// Name = line( at the start of the line.
			int32 At = LineStart;
			while (At < LineEnd && FChar::IsWhitespace(Text[At]))
			{
				++At;
			}
			const int32 NameFrom = At;
			while (At < LineEnd && IsNameChar(Text[At]))
			{
				++At;
			}
			const FString Name = Text.Mid(NameFrom, At - NameFrom);
			while (At < LineEnd && FChar::IsWhitespace(Text[At]))
			{
				++At;
			}
			if (!Name.IsEmpty() && FChar::IsAlpha(Name[0]) && At < LineEnd && Text[At] == TEXT('='))
			{
				++At;
				while (At < LineEnd && FChar::IsWhitespace(Text[At]))
				{
					++At;
				}
				if (Text.Mid(At, 4) == TEXT("line") && At + 4 < Text.Len())
				{
					int32 Open = At + 4;
					while (Open < Text.Len() && FChar::IsWhitespace(Text[Open]))
					{
						++Open;
					}
					const int32 Close = Open < Text.Len() && Text[Open] == TEXT('(') ? Closing(Text, Open) : INDEX_NONE;
					const FGuid Source = DreamCity::Dct::InlineGuid(Name);
					const FDreamCityRoad* Road = Definition.Roads.FindByPredicate([&Source](const FDreamCityRoad& Each)
					{
						return Each.Source == Source && Each.Kind == EDreamCityRoadKind::Road;
					});
					if (Close != INDEX_NONE && Road)
					{
						Out.Add({ Name, At, Close + 1, Road });
						LineEnd = Close;
						while (LineEnd < Text.Len() && Text[LineEnd] != TEXT('\n'))
						{
							++LineEnd;
						}
					}
				}
			}
			LineStart = LineEnd + 1;
		}
		return Out;
	}

	/** What a road says in its spline() in place of its line(): its path, and its class, level and title as the city read them. */
	FString SplineCall(const FString& Folder, const FWritten& Written)
	{
		const FDreamCityRoad& Road = *Written.Road;
		FString Out = FString::Printf(TEXT("spline(\"%s/%s\", Class = %s"), *Folder, *Written.Name, *Road.Class.ToString());
		if (Road.Layer != 0)
		{
			Out += FString::Printf(TEXT(", Level = %d"), Road.Layer);
		}
		if (!Road.Title.IsEmpty())
		{
			Out += FString::Printf(TEXT(", Title = \"%s\""), *Road.Title.ReplaceCharWithEscapedChar());
		}
		return Out + TEXT(")");
	}

	/** Every lot of a built city, its identity and outline: two cities with the same are the same city to its lots. */
	uint64 LotsPrint(const FDreamCityBuiltCity& Built)
	{
		FXxHash64Builder Hash;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			const uint64 Id[] = { Lot.Id.Value, static_cast<uint64>(Lot.Id.Kind), static_cast<uint64>(Lot.Polygon.Num()) };
			Hash.Update(Id, sizeof(Id));
			Hash.Update(Lot.Polygon.GetData(), Lot.Polygon.Num() * sizeof(FVector2D));
		}
		const int32 Counts[] = { Built.Layout.Lots.Num(), Built.Layout.Blocks.Num(), Built.Layout.Network.SubEdges.Num() };
		Hash.Update(Counts, sizeof(Counts));
		return Hash.Finalize().Hash;
	}

	UWorld::InitializationValues WorldValues()
	{
		UWorld::InitializationValues Values;
		Values.RequiresHitProxies(false);
		Values.ShouldSimulatePhysics(false);
		Values.EnableTraceCollision(false);
		Values.CreateNavigation(false);
		Values.CreateAISystem(false);
		Values.AllowAudioPlayback(false);
		Values.CreatePhysicsScene(false);
		return Values;
	}
}

UDreamCityDrawRoadsCommandlet::UDreamCityDrawRoadsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityDrawRoadsCommandlet::Main(const FString& Params)
{
	using namespace DreamCityDrawRoadsPrivate;
	FString CityArgument;
	if (!FParse::Value(*Params, TEXT("City="), CityArgument))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityDrawRoads -City=<file.dct | @scope/package> [-Map=/Game/...] [-Folder=<City>/Roads] [-Write]"));
		return 1;
	}
	// Asked to draw the small roads, it draws nothing rather than the roads the text writes out.
	if (FParse::Param(*Params, TEXT("Streets")))
	{
		UE_LOG(LogDreamCity, Error, TEXT("-Streets is retired: the small roads a city's fills lay are moved in its text now, with edits { } (Overrides.md, Roads moved in the text). Nothing drawn"));
		return 1;
	}
	const FString File = DreamCity::Project::ResolveCity(CityArgument);
	const FString Name = FPaths::GetBaseFilename(File);
	FString MapPath = FString::Printf(TEXT("/Game/DreamCity/%s_Map"), *Name);
	FParse::Value(*Params, TEXT("Map="), MapPath);
	FString Folder = Name + TEXT("/Roads");
	FParse::Value(*Params, TEXT("Folder="), Folder);
	Folder = FDreamCityLevelSplines::Normalize(Folder);
	const bool bWrite = FParse::Param(*Params, TEXT("Write"));

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Could not read %s"), *File);
		return 1;
	}
	if (!FPackageName::DoesPackageExist(MapPath))
	{
		UE_LOG(LogDreamCity, Error, TEXT("There is no map %s to draw the roads in: bake the city into it first, or name one with -Map="), *MapPath);
		return 1;
	}
	FScopedEditorWorld Opened(MapPath, WorldValues());
	UWorld* World = Opened.GetWorld();
	if (!World)
	{
		UE_LOG(LogDreamCity, Error, TEXT("Could not load %s"), *MapPath);
		return 1;
	}

	// The city as the text has it, its splines read from the map as they are now.
	FDreamCityProjectSources Sources;
	const FDreamCityLevelSplines Before(*World);
	Sources.Splines = &Before;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	if (City.HasErrors())
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s does not compile as it is"), *File);
		return 1;
	}
	const TArray<FWritten> Written = FindWritten(Text, City.Definition);
	if (Written.IsEmpty())
	{
		UE_LOG(LogDreamCity, Display, TEXT("%s writes no road out point by point: nothing to draw"), *File);
		return 0;
	}
	TSet<FString> Taken;
	for (TActorIterator<ADreamCitySplineActor> It(World); It; ++It)
	{
		Taken.Add(FDreamCityLevelSplines::PathOf(**It));
	}
	for (const FWritten& Each : Written)
	{
		const FString Path = Folder + TEXT("/") + Each.Name;
		UE_LOG(LogDreamCity, Display, TEXT("%s: %d points, class %s%s -> %s"), *Each.Name, Each.Road->Points.Num(), *Each.Road->Class.ToString(),
			Each.Road->bClosed ? TEXT(", closed") : TEXT(""), *Path);
		if (Taken.Contains(Path))
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s already has a spline at %s: draw the roads into another folder with -Folder="), *MapPath, *Path);
			return 1;
		}
	}
	if (!bWrite)
	{
		UE_LOG(LogDreamCity, Display, TEXT("Would draw %d roads of %s into %s, folder %s: run again with -Write"), Written.Num(), *File, *MapPath, *Folder);
		return 0;
	}
	const FDreamCityBuiltCity AsWritten = DreamCity::Project::BuildCity(City);

	// Each road a spline of its own at the origin, its points straight ones where it was written, with its identity.
	for (const FWritten& Each : Written)
	{
		FActorSpawnParameters Spawning;
		Spawning.bDeferConstruction = true;
		ADreamCitySplineActor* Actor = World->SpawnActor<ADreamCitySplineActor>(ADreamCitySplineActor::StaticClass(), FTransform::Identity, Spawning);
		if (!Actor)
		{
			UE_LOG(LogDreamCity, Error, TEXT("Could not add a spline for %s to %s"), *Each.Name, *MapPath);
			return 1;
		}
		Actor->SourceId = Each.Road->Source;
		USplineComponent& Spline = *Actor->Spline;
		Spline.ClearSplinePoints(false);
		for (const FVector& Point : Each.Road->Points)
		{
			Spline.AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
		}
		for (int32 Index = 0; Index < Spline.GetNumberOfSplinePoints(); ++Index)
		{
			Spline.SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Spline.SetClosedLoop(Each.Road->bClosed, false);
		Spline.UpdateSpline();
		Actor->FinishSpawning(FTransform::Identity);
		Actor->SetActorLabel(Each.Name);
		Actor->SetFolderPath(FName(*Folder));
	}

	// The text reading them, and the city it makes the same, lot for lot.
	FString Drawn = Text;
	for (int32 Index = Written.Num() - 1; Index >= 0; --Index)
	{
		Drawn = Drawn.Left(Written[Index].From) + SplineCall(Folder, Written[Index]) + Drawn.Mid(Written[Index].To);
	}
	const FString Kept = File + TEXT(".before-splines");
	if (!FFileHelper::SaveStringToFile(Text, *Kept, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !FFileHelper::SaveStringToFile(Drawn, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Could not write %s"), *File);
		return 1;
	}
	const FDreamCityLevelSplines After(*World);
	Sources.Splines = &After;
	const FDreamCityCompiledCity FromSplines = DreamCity::Project::CompileCity(File, Sources);
	const bool bSame = !FromSplines.HasErrors() && LotsPrint(DreamCity::Project::BuildCity(FromSplines)) == LotsPrint(AsWritten);
	if (!bSame)
	{
		for (const FDreamCityDiagnostic& Each : FromSplines.Diagnostics)
		{
			if (Each.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s"), *Each.ToString());
			}
		}
		FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		IFileManager::Get().Delete(*Kept);
		UE_LOG(LogDreamCity, Error, TEXT("Read from the splines, %s is not the city it was: nothing written"), *File);
		return 1;
	}
	if (!DreamCityEditor::SaveAll())
	{
		FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogDreamCity, Error, TEXT("Could not save %s: %s put back as it was"), *MapPath, *File);
		return 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Drew %d roads of %s into %s, folder %s; %s reads them now, the city the same lot for lot (the text as it was kept in %s)"),
		Written.Num(), *File, *MapPath, *Folder, *File, *Kept);
	return 0;
}
