// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLoc.h"

#include "DreamCityAdverts.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityLocPrivate
{
	/** Text as a JSON string's body. */
	FString Escaped(const FString& Text)
	{
		FString Out;
		Out.Reserve(Text.Len() + 8);
		for (const TCHAR Char : Text)
		{
			switch (Char)
			{
			case TEXT('"'): Out += TEXT("\\\""); break;
			case TEXT('\\'): Out += TEXT("\\\\"); break;
			case TEXT('\n'): Out += TEXT("\\n"); break;
			case TEXT('\r'): Out += TEXT("\\r"); break;
			case TEXT('\t'): Out += TEXT("\\t"); break;
			default:
				if (Char < 0x20)
				{
					Out += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(Char));
				}
				else
				{
					Out.AppendChar(Char);
				}
			}
		}
		return Out;
	}

	/** A number as short as it reads back. */
	FString Short(const float Value)
	{
		return FString::SanitizeFloat(Value, 0);
	}

	/** Where Full stands under Root, with forward slashes; empty where it does not. */
	FString Under(const FString& Full, const FString& Root)
	{
		FString Base = FPaths::ConvertRelativePathToFull(Root);
		FPaths::NormalizeDirectoryName(Base);
		Base += TEXT("/");
		return Full.StartsWith(Base, ESearchCase::IgnoreCase) ? Full.RightChop(Base.Len()) : FString();
	}
}

namespace DreamCity::Loc
{
	using namespace DreamCityLocPrivate;

	TArray<FEntry> EntriesOf(const TConstArrayView<const FDreamCityGrammarIR*> Tables)
	{
		TArray<FEntry> Out;
		for (const FDreamCityGrammarIR* Table : Tables)
		{
			if (!Table)
			{
				continue;
			}
			const FString Name = Table->Name.ToString();
			if (Table->bNames)
			{
				// A street named from the table is its stem in its class's format: the parts are translated, never a name whole.
				const FDreamCityNameTable& Names = Table->Names;
				TArray<FString> Classes;
				for (const TPair<FName, FString>& Format : Names.Formats)
				{
					Classes.Add(Format.Key.ToString());
				}
				for (const FString& Stem : Names.Stems)
				{
					FEntry& Entry = Out.AddDefaulted_GetRef();
					Entry.Key = FString::Printf(TEXT("names.%s.stem.%s"), *Name, *Stem);
					Entry.Source = Stem;
					Entry.At = FString::Printf(TEXT("%s/Stems/%s"), *Name, *Stem);
					Entry.Kind = TEXT("street-stem");
					Entry.Context.Emplace(TEXT("table"), Name);
					Entry.Context.Emplace(TEXT("classes"), FString::Join(Classes, TEXT(", ")));
				}
				const auto AddFormat = [&Out, &Name](const FString& Key, const FString& At, const FString& Source, const TCHAR* Kind, const TCHAR* Fills)
				{
					FEntry& Entry = Out.AddDefaulted_GetRef();
					Entry.Key = FString::Printf(TEXT("names.%s.%s"), *Name, *Key);
					Entry.Source = Source;
					Entry.At = FString::Printf(TEXT("%s/%s"), *Name, *At);
					Entry.Kind = Kind;
					Entry.Context.Emplace(TEXT("table"), Name);
					Entry.Context.Emplace(TEXT("fills"), Fills);
				};
				for (const TPair<FName, FString>& Format : Names.Formats)
				{
					AddFormat(FString::Printf(TEXT("format.%s"), *Format.Key.ToString()), FString::Printf(TEXT("Formats/%s"), *Format.Key.ToString()), Format.Value,
						TEXT("street-format"), TEXT("{stem} a stem, {parent} the street it branches off, {n} its number along that one, {seq} a sequence number"));
				}
				AddFormat(TEXT("number"), TEXT("Numbers/Format"), Names.NumberFormat, TEXT("street-format"), TEXT("{street} the street's name, {n} the door's number"));
				AddFormat(TEXT("sub"), TEXT("Numbers/Sub"), Names.SubFormat, TEXT("street-format"), TEXT("{n} the number shared, {sub} which of the doors sharing it"));
				if (!Names.StopCross.IsEmpty())
				{
					AddFormat(TEXT("stop.cross"), TEXT("Stops/Cross"), Names.StopCross, TEXT("place-format"), TEXT("{street} the stop's street, {cross} the street crossing it"));
				}
				if (!Names.StopAlong.IsEmpty())
				{
					AddFormat(TEXT("stop.along"), TEXT("Stops/Along"), Names.StopAlong, TEXT("place-format"), TEXT("{street} the stop's street"));
				}
				if (!Names.StopStation.IsEmpty())
				{
					AddFormat(TEXT("stop.station"), TEXT("Stops/Station"), Names.StopStation, TEXT("place-format"), TEXT("{district} the station's district, {street} the street nearest it"));
				}
			}
			if (Table->bBrands)
			{
				for (const FDreamCityBrand& Brand : Table->Brands)
				{
					FEntry& Entry = Out.AddDefaulted_GetRef();
					Entry.Key = FString::Printf(TEXT("brand.%s.%s"), *Name, *Brand.Name.ToString());
					Entry.Source = Brand.Word;
					Entry.At = FString::Printf(TEXT("%s/%s"), *Name, *Brand.Name.ToString());
					Entry.Kind = TEXT("brand");
					Entry.Context.Emplace(TEXT("category"), Brand.Category.ToString());
				}
			}
			if (Table->bAdverts)
			{
				for (const FDreamCityAd& Ad : Table->Adverts.Ads)
				{
					const FString Key = DreamCity::Adverts::KeyOf(Ad).ToString();
					const double Shape = DreamCity::Adverts::ShapeOf(Table->Adverts, Ad);
					for (const FDreamCityAdText& Text : Ad.Texts)
					{
						// A text that writes its brand's word is the brand's.
						if (Text.bBrand || Text.Lines.IsEmpty())
						{
							continue;
						}
						FEntry& Entry = Out.AddDefaulted_GetRef();
						Entry.Key = FString::Printf(TEXT("%s.%s.%s"), *Name, *Key, *Text.Name.ToString());
						Entry.Source = FString::Join(Text.Lines, TEXT("\n"));
						Entry.At = FString::Printf(TEXT("%s/%s/%s"), *Name, *Key, *Text.Name.ToString());
						Entry.Kind = TEXT("ad");
						Entry.Context.Emplace(TEXT("brand"), Ad.Brand.ToString());
						Entry.Context.Emplace(TEXT("shape"), Ad.Shape.X > 0.0f ? FString::Printf(TEXT("%s:%s"), *Short(Ad.Shape.X), *Short(Ad.Shape.Y)) : Short(static_cast<float>(Shape)));
						Entry.Context.Emplace(TEXT("box"), FString::Printf(TEXT("%s,%s,%s,%s"), *Short(Text.Box.X), *Short(Text.Box.Y), *Short(Text.Box.Z), *Short(Text.Box.W)));
						Entry.Context.Emplace(TEXT("upright"), Text.bUpright ? TEXT("true") : TEXT("false"));
					}
				}
			}
		}
		return Out;
	}

	FString ListOf(const FString& Source, const bool bPlugin, const TConstArrayView<FEntry> Entries)
	{
		FString Out = TEXT("{\n  \"version\": 1,\n  \"provider\": \"DreamCity\",\n");
		Out += FString::Printf(TEXT("  \"source\": \"%s\",\n"), *Escaped(Source));
		if (bPlugin)
		{
			Out += TEXT("  \"root\": \"Plugin.DreamCity\",\n");
		}
		Out += FString::Printf(TEXT("  \"namespace\": \"DCity/%s\",\n  \"entries\": [\n"), *Escaped(FPaths::GetBaseFilename(Source)));
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			const FEntry& Entry = Entries[Index];
			Out += FString::Printf(TEXT("    { \"key\": \"%s\", \"src\": \"%s\", \"at\": \"%s\", \"kind\": \"%s\""), *Escaped(Entry.Key), *Escaped(Entry.Source), *Escaped(Entry.At), *Escaped(Entry.Kind));
			if (!Entry.Context.IsEmpty())
			{
				TArray<FString> Pairs;
				for (const TPair<FString, FString>& Each : Entry.Context)
				{
					Pairs.Add(FString::Printf(TEXT("\"%s\": \"%s\""), *Escaped(Each.Key), *Escaped(Each.Value)));
				}
				Out += FString::Printf(TEXT(", \"context\": { %s }"), *FString::Join(Pairs, TEXT(", ")));
			}
			Out += Index + 1 < Entries.Num() ? TEXT(" },\n") : TEXT(" }\n");
		}
		Out += TEXT("  ]\n}\n");
		return Out;
	}

	bool WriteList(const FString& SourceFile, const TConstArrayView<const FDreamCityGrammarIR*> Tables, bool* bOutWritten)
	{
		if (bOutWritten)
		{
			*bOutWritten = false;
		}
		const TArray<FEntry> Entries = EntriesOf(Tables);
		if (Entries.IsEmpty())
		{
			return true;
		}
		// The plugin's own first: it may stand inside the project.
		FString Full = FPaths::ConvertRelativePathToFull(SourceFile);
		FPaths::NormalizeFilename(Full);
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		FString Source = Plugin ? Under(Full, Plugin->GetBaseDir()) : FString();
		const bool bPlugin = !Source.IsEmpty();
		const FString Root = bPlugin ? Plugin->GetBaseDir() : FPaths::ProjectDir();
		if (!bPlugin)
		{
			Source = Under(Full, FPaths::ProjectDir());
		}
		if (Source.IsEmpty())
		{
			return false;
		}
		const FString List = ListOf(Source, bPlugin, Entries);
		const FString Path = FPaths::Combine(Root, TEXT("Intermediate/DLoc/extract/DreamCity"), Source + TEXT(".json"));
		FString Before;
		if (FFileHelper::LoadFileToString(Before, *Path) && Before == List)
		{
			return true;
		}
		if (!FFileHelper::SaveStringToFile(List, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogDreamCity, Warning, TEXT("Could not write the extraction list %s"), *Path);
			return false;
		}
		if (bOutWritten)
		{
			*bOutWritten = true;
		}
		return true;
	}

	int32 WriteLists(const FDreamCityCompiledCity& City)
	{
		// Its tables by the file each came from, in the order the files name them.
		TMap<FString, TArray<const FDreamCityGrammarIR*>> ByFile;
		TArray<FString> Files;
		for (const TPair<FName, FDreamCityGrammarIR>& Each : City.Grammars)
		{
			if ((Each.Value.bBrands || Each.Value.bAdverts || Each.Value.bNames) && !Each.Value.SourceFile.IsEmpty())
			{
				if (!ByFile.Contains(Each.Value.SourceFile))
				{
					Files.Add(Each.Value.SourceFile);
				}
				ByFile.FindOrAdd(Each.Value.SourceFile).Add(&Each.Value);
			}
		}
		Files.Sort();
		int32 Written = 0;
		for (const FString& File : Files)
		{
			TArray<const FDreamCityGrammarIR*>& Tables = ByFile.FindChecked(File);
			Tables.Sort([](const FDreamCityGrammarIR& A, const FDreamCityGrammarIR& B) { return A.Name.LexicalLess(B.Name); });
			bool bWritten = false;
			WriteList(File, Tables, &bWritten);
			Written += bWritten ? 1 : 0;
		}
		return Written;
	}
}
