// Copyright DreamMoon. All Rights Reserved.

// A preset written into a city (City.md, Presets): its statements put into the city's text where the city says none of them,
// as a hand would write them, so that a city that takes a preset is the city that writes what it takes.

#include "Dct/DreamCityDctSyntax.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDctCompiler.h"

namespace DreamCityDctPresetPrivate
{
	using namespace DreamCity::Dct;

	/** What opens the preset's text so it is read as a block of statements; its statements' offsets past it are the text's. */
	const TCHAR* const Opening = TEXT("preset Preset {");

	/** A text read as a .dct's statements are; what is wrong with it is said where it is compiled. */
	FDctFile Read(const FStringView Text)
	{
		TArray<FDreamCityDiagnostic> Ignored;
		const FLineTable Lines(Text);
		return Parse(DreamCity::Text::Lex(Text, Lines, TextCodeTable(), Ignored), Ignored);
	}

	FStringView TextOf(const FStringView Text, const FDctStatement& Statement)
	{
		return Text.Mid(Statement.Begin, Statement.End - Statement.Begin);
	}

	/** A statement's text on one line, to go into a block on the line it closes on: its line breaks spaces, where nothing in
	 *  it runs to the end of a line. */
	FString OneLine(const FStringView Text)
	{
		FString Out(Text);
		if (!Out.Contains(TEXT("//")))
		{
			Out.ReplaceInline(TEXT("\r\n"), TEXT(" "));
			Out.ReplaceInline(TEXT("\n"), TEXT(" "));
		}
		return Out;
	}

	/** The child of a block of this kind, keyword and name; INDEX_NONE for none. */
	int32 Find(const FDctFile& File, const TArray<int32>& Children, const EDctStatement Kind, const FString& Keyword, const FString& Name)
	{
		for (const int32 Child : Children)
		{
			const FDctStatement& Each = File.Statements[Child];
			if (Each.Kind == Kind && Each.Keyword == Keyword && Each.Name == Name)
			{
				return Child;
			}
		}
		return INDEX_NONE;
	}

	/** The block's own properties' names. */
	TSet<FString> PropertiesOf(const FDctFile& File, const FDctStatement& Block)
	{
		TSet<FString> Out;
		for (const int32 Child : Block.Children)
		{
			if (File.Statements[Child].Kind == EDctStatement::Property)
			{
				Out.Add(File.Statements[Child].Name);
			}
		}
		return Out;
	}
}

namespace DreamCity::Dct
{
	FString WithPreset(const FStringView City, const FDreamCityPresetSource& Preset, TArray<FDreamCityPresetSpan>& OutSpans)
	{
		using namespace DreamCityDctPresetPrivate;
		OutSpans.Reset();
		const FDctFile CityFile = Read(City);
		int32 CityBlock = INDEX_NONE;
		for (const int32 Top : CityFile.Top)
		{
			const FDctStatement& Each = CityFile.Statements[Top];
			if (Each.Kind == EDctStatement::Block && Each.Keyword == TEXT("city") && Each.CloseBrace != INDEX_NONE)
			{
				CityBlock = Top;
				break;
			}
		}
		const FString Wrapped = FString(Opening) + Preset.Text + TEXT("}");
		const FDctFile PresetFile = Read(Wrapped);
		if (CityBlock == INDEX_NONE || PresetFile.Top.IsEmpty())
		{
			return FString(City);
		}
		const FDctStatement& Body = CityFile.Statements[CityBlock];
		const int32 Network = Find(CityFile, Body.Children, EDctStatement::Block, TEXT("network"), FString());
		const TArray<int32> NoChildren;
		const TArray<int32>& Classes = Network != INDEX_NONE ? CityFile.Statements[Network].Children : NoChildren;

		// What goes where: into a block of the city's, on the line it closes on; or, statement by statement, before the city's
		// own closing brace.
		TArray<TPair<int32, FString>> Into;
		TArray<const FDctStatement*> Appended;
		const FDctStatement& Held = PresetFile.Statements[PresetFile.Top[0]];
		const auto Fill = [&](const FDctStatement& Theirs, const FDctStatement& Ours)
		{
			const TSet<FString> Given = PropertiesOf(CityFile, Ours);
			FString Text;
			for (const int32 Child : Theirs.Children)
			{
				const FDctStatement& Each = PresetFile.Statements[Child];
				if (Each.Kind == EDctStatement::Property && !Given.Contains(Each.Name))
				{
					Text += TEXT(" ") + OneLine(TextOf(Wrapped, Each));
				}
			}
			if (!Text.IsEmpty())
			{
				Into.Emplace(Ours.CloseBrace, Text + TEXT(" "));
			}
		};
		for (const int32 Child : Held.Children)
		{
			const FDctStatement& Each = PresetFile.Statements[Child];
			if (Each.Kind == EDctStatement::Block && Each.Keyword == TEXT("kit"))
			{
				continue;
			}
			if (Each.Kind == EDctStatement::Block && Each.Keyword == TEXT("class"))
			{
				const int32 Ours = Find(CityFile, Classes, EDctStatement::Block, Each.Keyword, Each.Name);
				if (Ours != INDEX_NONE)
				{
					Fill(Each, CityFile.Statements[Ours]);
				}
				continue;
			}
			const int32 Ours = Find(CityFile, Body.Children, Each.Kind, Each.Keyword, Each.Name);
			if (Ours == INDEX_NONE)
			{
				Appended.Add(&Each);
			}
			else if (Each.Kind == EDctStatement::Block)
			{
				Fill(Each, CityFile.Statements[Ours]);
			}
		}

		// The city's text with all of it written in, in the order it comes.
		Into.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key < B.Key; });
		FString Out;
		int32 From = 0;
		TArray<TPair<int32, const FDctStatement*>> Starts;
		const auto Upto = [&Out, &From, City](const int32 Offset)
		{
			Out += City.Mid(From, Offset - From);
			From = Offset;
		};
		for (const TPair<int32, FString>& Each : Into)
		{
			if (Each.Key > Body.CloseBrace)
			{
				break;
			}
			Upto(Each.Key);
			Out += Each.Value;
		}
		Upto(Body.CloseBrace);
		if (!Appended.IsEmpty())
		{
			Out += TEXT("\n");
			for (const FDctStatement* Each : Appended)
			{
				Out += TEXT("    ");
				Starts.Emplace(Out.Len(), Each);
				Out += TextOf(Wrapped, *Each);
				Out += TEXT("\n");
			}
		}
		Upto(City.Len());

		// Where each statement written in starts, here and in the preset's file.
		const FLineTable Lines(Out);
		for (const TPair<int32, const FDctStatement*>& Start : Starts)
		{
			FDreamCityPresetSpan& Span = OutSpans.AddDefaulted_GetRef();
			Span.Line = Lines.At(Start.Key).Line;
			Span.PresetLine = Preset.Line + Start.Value->Pos.Line - 1;
			int32 Breaks = 0;
			for (const TCHAR Char : TextOf(Wrapped, *Start.Value))
			{
				Breaks += Char == TEXT('\n') ? 1 : 0;
			}
			Span.Lines = Breaks + 1;
		}
		return Out;
	}

	TArray<FDreamCityKit> PresetKits(const FDreamCityPresetSource& Preset, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityDctPresetPrivate;
		TArray<FDreamCityKit> Out;
		const FString Wrapped = FString(Opening) + Preset.Text + TEXT("}");
		const FDctFile PresetFile = Read(Wrapped);
		if (PresetFile.Top.IsEmpty())
		{
			return Out;
		}
		for (const int32 Child : PresetFile.Statements[PresetFile.Top[0]].Children)
		{
			const FDctStatement& Each = PresetFile.Statements[Child];
			if (Each.Kind != EDctStatement::Block || Each.Keyword != TEXT("kit") || Each.CloseBrace == INDEX_NONE)
			{
				continue;
			}
			// The kit's statements as a .dck writes them, its first on the line the kit opens on.
			const FString Kit = FString::Printf(TEXT("kit \"%s\" {"), *Each.Name) + Wrapped.Mid(Each.OpenBrace + 1, Each.CloseBrace - Each.OpenBrace - 1) + TEXT("}");
			FDreamCityDckResult Compiled = Dck::Compile(Kit);
			const int32 KitLine = Preset.Line + Each.Pos.Line - 1;
			for (FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
			{
				Diagnostic.File = Preset.File;
				Diagnostic.Line += KitLine - 1;
				OutDiagnostics.Add(MoveTemp(Diagnostic));
			}
			for (FDreamCityKit& Given : Compiled.Kits)
			{
				if (!Given.Slots.IsEmpty() || !Given.Categories.IsEmpty())
				{
					FDreamCityDiagnostic& Said = OutDiagnostics.AddDefaulted_GetRef();
					Said.Code = DctCodes::PresetNotFound;
					Said.Severity = EDreamCityDiagnosticSeverity::Error;
					Said.File = Preset.File;
					Said.Line = KitLine;
					Said.Column = 1;
					Said.Message = FString::Printf(TEXT("preset %s gives kit %s palettes and colours, not slots or categories"), *Preset.Name.ToString(), *Each.Name);
				}
				Out.Add(MoveTemp(Given));
			}
		}
		return Out;
	}
}
