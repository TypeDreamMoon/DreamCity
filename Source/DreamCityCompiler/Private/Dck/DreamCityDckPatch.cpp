// Copyright DreamMoon. All Rights Reserved.

// Field-level edits of .dck text. The file is lexed and parsed by the compiler's own front end, the statement to change
// is found by name, and only the span the parser says it stands in is rewritten. What an edit writes follows what is
// around it: the file's line break, its neighbours' indentation, one line or several.

#include "DreamCityDckPatch.h"

#include "Dck/DreamCityDckText.h"
#include "DreamCityKit.h"
#include "Text/DreamCityTextStatements.h"

namespace DreamCity::Dck
{
	namespace
	{
		using namespace DreamCity::Text;

		/** The order properties are added in, so a slot reads as the documentation writes it. */
		const TCHAR* const PropertyOrder[] =
		{
			TEXT("Mesh"), TEXT("Size"), TEXT("Pivot"), TEXT("Forward"), TEXT("Flip"), TEXT("Up"), TEXT("Scalable"), TEXT("Tileable"), TEXT("Mirrorable"), TEXT("Tags"),
		};

		/** A file read for editing: its statements, and every lexing and parsing problem, in source order. */
		struct FParsed
		{
			FStatementFile File;
			TArray<FDreamCityDiagnostic> Problems;
		};

		FParsed Parse(const FStringView Source)
		{
			FParsed Out;
			const FLineTable Lines(Source);
			TArray<FToken> Tokens = Lex(Source, Lines, TextCodeTable(), Out.Problems);
			Out.File = ParseStatements(MoveTemp(Tokens), TextCodeTable(), Out.Problems);
			Out.Problems.StableSort([](const FDreamCityDiagnostic& A, const FDreamCityDiagnostic& B)
			{
				return A.Line != B.Line ? A.Line < B.Line : A.Column < B.Column;
			});
			return Out;
		}

		// ------------------------------------------------------------------ finding things

		bool SameName(const FStringView A, const FStringView B)
		{
			// Slots are FNames and properties are compared as FStrings: neither minds case.
			return A.Equals(B, ESearchCase::IgnoreCase);
		}

		const FStatement* FindKit(const FStatementFile& File, const FStringView Kit)
		{
			for (const int32 Index : File.Top)
			{
				const FStatement& Statement = File.Statements[Index];
				if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("kit") && SameName(Statement.Name, Kit))
				{
					return &Statement;
				}
			}
			return nullptr;
		}

		/** The first slot of that name, the one the compiler keeps. */
		const FStatement* FindSlot(const FStatementFile& File, const FStatement& Kit, const FStringView Slot)
		{
			for (const int32 Index : Kit.Children)
			{
				const FStatement& Statement = File.Statements[Index];
				if (Statement.Kind == EStatement::Block && SameName(Statement.Keyword, Slot))
				{
					return &Statement;
				}
			}
			return nullptr;
		}

		bool HasCategory(const FStatementFile& File, const FStatement& Kit, const FStringView Category)
		{
			for (const int32 Index : Kit.Children)
			{
				const FStatement& Statement = File.Statements[Index];
				if (Statement.Kind == EStatement::Declaration && Statement.Keyword == TEXT("category") && SameName(Statement.Name, Category))
				{
					return true;
				}
			}
			return false;
		}

		/** The first property of that name, the one the compiler reads. */
		const FStatement* FindProperty(const FStatementFile& File, const FStatement& Slot, const FStringView Property)
		{
			for (const int32 Index : Slot.Children)
			{
				const FStatement& Statement = File.Statements[Index];
				if (Statement.Kind == EStatement::Property && SameName(Statement.Name, Property))
				{
					return &Statement;
				}
			}
			return nullptr;
		}

		int32 RankOf(const FStringView Property)
		{
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(PropertyOrder); ++Index)
			{
				if (SameName(Property, PropertyOrder[Index]))
				{
					return Index;
				}
			}
			return UE_ARRAY_COUNT(PropertyOrder);
		}

		// ------------------------------------------------------------------ lines

		bool IsBlank(const TCHAR Character)
		{
			return Character == TEXT(' ') || Character == TEXT('\t');
		}

		bool IsBlank(const FStringView Source, const int32 Begin, const int32 End)
		{
			for (int32 Index = Begin; Index < End; ++Index)
			{
				if (!IsBlank(Source[Index]))
				{
					return false;
				}
			}
			return true;
		}

		bool HasLineBreak(const FStringView Source, const int32 Begin, const int32 End)
		{
			int32 Found = INDEX_NONE;
			return Source.Mid(Begin, End - Begin).FindChar(TEXT('\n'), Found);
		}

		/** Where the line holding Offset starts. */
		int32 LineStart(const FStringView Source, int32 Offset)
		{
			while (Offset > 0 && Source[Offset - 1] != TEXT('\n'))
			{
				--Offset;
			}
			return Offset;
		}

		/** Where the line break ending the line holding Offset starts ("\r\n" or "\n"), or the end of the text. */
		int32 LineEnd(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && Source[Offset] != TEXT('\n'))
			{
				++Offset;
			}
			if (Offset < Source.Len() && Offset > 0 && Source[Offset - 1] == TEXT('\r'))
			{
				--Offset;
			}
			return Offset;
		}

		/** Just past the line break ending the line holding Offset, or the end of the text. */
		int32 NextLineStart(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && Source[Offset] != TEXT('\n'))
			{
				++Offset;
			}
			return FMath::Min(Offset + 1, Source.Len());
		}

		/** The spaces and tabs the line holding Offset starts with. */
		FString IndentOf(const FStringView Source, const int32 Offset)
		{
			const int32 Start = LineStart(Source, Offset);
			int32 End = Start;
			while (End < Source.Len() && IsBlank(Source[End]))
			{
				++End;
			}
			return FString(Source.Mid(Start, End - Start));
		}

		/** Whether what starts at Offset is the first thing on its line. */
		bool StartsLine(const FStringView Source, const int32 Offset)
		{
			return IsBlank(Source, LineStart(Source, Offset), Offset);
		}

		/** Whether nothing but blanks, and perhaps a // comment, follows Offset on its line. */
		bool EndsLine(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && IsBlank(Source[Offset]))
			{
				++Offset;
			}
			return Offset >= Source.Len() || Source[Offset] == TEXT('\r') || Source[Offset] == TEXT('\n')
				|| Source.Mid(Offset).StartsWith(TEXT("//"));
		}

		/** Whether the line starting at LineBegin holds a // comment alone; with bDocOnly, a /// doc comment. */
		bool IsCommentLine(const FStringView Source, const int32 LineBegin, const bool bDocOnly)
		{
			int32 At = LineBegin;
			while (At < Source.Len() && IsBlank(Source[At]))
			{
				++At;
			}
			return Source.Mid(At).StartsWith(bDocOnly ? TEXT("///") : TEXT("//"));
		}

		/** The start of the comment lines directly above the line holding Offset, or that line's start. */
		int32 StartOfLeadingComments(const FStringView Source, const int32 Offset, const bool bDocOnly)
		{
			int32 Start = LineStart(Source, Offset);
			while (Start > 0)
			{
				const int32 Above = LineStart(Source, Start - 1);
				if (!IsCommentLine(Source, Above, bDocOnly))
				{
					break;
				}
				Start = Above;
			}
			return Start;
		}

		/** The line break the file is written with: its first one, "\n" when it has none. */
		FString LineBreakOf(const FStringView Source)
		{
			int32 Index = INDEX_NONE;
			if (Source.FindChar(TEXT('\n'), Index) && Index > 0 && Source[Index - 1] == TEXT('\r'))
			{
				return TEXT("\r\n");
			}
			return TEXT("\n");
		}

		/** One step of indentation: the first indented line's tab or run of spaces; four spaces in a file with none. */
		FString IndentStepOf(const FStringView Source)
		{
			int32 Start = 0;
			while (Start < Source.Len())
			{
				int32 End = Start;
				while (End < Source.Len() && IsBlank(Source[End]))
				{
					++End;
				}
				if (End > Start && End < Source.Len() && Source[End] != TEXT('\r') && Source[End] != TEXT('\n'))
				{
					return Source[Start] == TEXT('\t') ? FString(TEXT("\t")) : FString(Source.Mid(Start, End - Start));
				}
				Start = NextLineStart(Source, Start);
				if (Start >= Source.Len() || Source[Start - 1] != TEXT('\n'))
				{
					break;
				}
			}
			return TEXT("    ");
		}

		// ------------------------------------------------------------------ splicing

		/** Text that replaces [Begin, End) of the source. */
		struct FSplice
		{
			int32 Begin = 0;
			int32 End = 0;
			FString Text;
		};

		FString Apply(const FStringView Source, TArray<FSplice> Splices)
		{
			Splices.Sort([](const FSplice& A, const FSplice& B) { return A.Begin < B.Begin; });
			FString Out;
			Out.Reserve(Source.Len() + 128);
			int32 At = 0;
			for (const FSplice& Splice : Splices)
			{
				Out.Append(Source.GetData() + At, Splice.Begin - At);
				Out.Append(Splice.Text);
				At = Splice.End;
			}
			Out.Append(Source.GetData() + At, Source.Len() - At);
			return Out;
		}

		/**
		 * Removing a statement: its whole lines, the /// doc comment above and a // comment after it included, when it
		 * stands alone on them; otherwise itself and the blanks after it, or before it when it ends its line.
		 */
		FSplice RemoveStatement(const FStringView Source, const FStatement& Statement)
		{
			const int32 First = LineStart(Source, Statement.Begin);
			if (IsBlank(Source, First, Statement.Begin) && EndsLine(Source, Statement.End))
			{
				int32 Begin = StartOfLeadingComments(Source, Statement.Begin, true);
				const int32 End = NextLineStart(Source, Statement.End);
				if (Begin > 0 && (End == 0 || Source[End - 1] != TEXT('\n')))
				{
					// The file's last line, with no line break of its own: the one before it goes instead.
					Begin = LineEnd(Source, Begin - 1);
				}
				return FSplice{ Begin, End, FString() };
			}
			int32 End = Statement.End;
			while (End < Source.Len() && IsBlank(Source[End]))
			{
				++End;
			}
			if (End < Source.Len() && Source[End] != TEXT('\r') && Source[End] != TEXT('\n'))
			{
				return FSplice{ Statement.Begin, End, FString() };
			}
			int32 Begin = Statement.Begin;
			while (Begin > First && IsBlank(Source[Begin - 1]))
			{
				--Begin;
			}
			return FSplice{ Begin, End, FString() };
		}

		/** The indentation of a block's statements: that of the first one starting a line, or the block's one step in. */
		FString ChildIndentOf(const FStringView Source, const FStatementFile& File, const FStatement& Block, const FString& Step)
		{
			for (const int32 Index : Block.Children)
			{
				const FStatement& Child = File.Statements[Index];
				if (StartsLine(Source, Child.Begin))
				{
					return IndentOf(Source, Child.Begin);
				}
			}
			return IndentOf(Source, Block.Begin) + Step;
		}

		/** Whether a slot's brace is lined up with its neighbours': its own name is padded out to it, or another slot's is. */
		bool IsBraceAligned(const FStringView Source, const FStatementFile& File, const FStatement& Kit, const FStatement& Slot)
		{
			const int32 NameEnd = Slot.Begin + Slot.Keyword.Len();
			if (!IsBlank(Source, NameEnd, Slot.OpenBrace))
			{
				return false;
			}
			const int32 Column = Slot.OpenBrace - LineStart(Source, Slot.OpenBrace);
			for (const int32 Index : Kit.Children)
			{
				const FStatement& Other = File.Statements[Index];
				const int32 OtherNameEnd = Other.Begin + Other.Keyword.Len();
				if (Other.Kind == EStatement::Block && Other.OpenBrace - OtherNameEnd > 1 && IsBlank(Source, OtherNameEnd, Other.OpenBrace)
					&& Other.OpenBrace - LineStart(Source, Other.OpenBrace) == Column)
				{
					return true;
				}
			}
			return false;
		}

		/** Adding Written ("Name = value;") to a slot's braces, in the order of PropertyOrder and the slot's style. */
		FSplice InsertProperty(const FStringView Source, const FStatementFile& File, const FStatement& Slot, const FString& Property, const FString& Written)
		{
			const FString Break = LineBreakOf(Source);
			const FString ChildIndent = ChildIndentOf(Source, File, Slot, IndentStepOf(Source));
			const bool bOneLine = !HasLineBreak(Source, Slot.OpenBrace, Slot.CloseBrace);

			if (Slot.Children.IsEmpty())
			{
				if (bOneLine)
				{
					return IsBlank(Source, Slot.OpenBrace + 1, Slot.CloseBrace)
						? FSplice{ Slot.OpenBrace + 1, Slot.CloseBrace, TEXT(" ") + Written + TEXT(" ") }
						: FSplice{ Slot.CloseBrace, Slot.CloseBrace, Written + TEXT(" ") };
				}
				const int32 CloseLine = LineStart(Source, Slot.CloseBrace);
				if (IsBlank(Source, CloseLine, Slot.CloseBrace))
				{
					return FSplice{ CloseLine, CloseLine, ChildIndent + Written + Break };
				}
				return FSplice{ Slot.CloseBrace, Slot.CloseBrace, Written + TEXT(" ") };
			}

			// Before the first property that comes after it in the order, else after the last statement.
			const int32 Rank = RankOf(Property);
			for (const int32 Index : Slot.Children)
			{
				const FStatement& Before = File.Statements[Index];
				if (Before.Kind != EStatement::Property || RankOf(Before.Name) <= Rank)
				{
					continue;
				}
				if (bOneLine || !StartsLine(Source, Before.Begin))
				{
					return FSplice{ Before.Begin, Before.Begin, Written + TEXT(" ") };
				}
				// Above the comments that lead into it, so they stay with it.
				const int32 At = StartOfLeadingComments(Source, Before.Begin, false);
				return FSplice{ At, At, IndentOf(Source, Before.Begin) + Written + Break };
			}
			const FStatement& Last = File.Statements[Slot.Children.Last()];
			if (bOneLine || !EndsLine(Source, Last.End))
			{
				return FSplice{ Last.End, Last.End, TEXT(" ") + Written };
			}
			const int32 At = LineEnd(Source, Last.End);
			return FSplice{ At, At, Break + ChildIndent + Written };
		}

		// ------------------------------------------------------------------ checking what is given

		bool Refuse(FDreamCityDckEdit& Edit, const FString& Error)
		{
			Edit.Error = Error;
			return false;
		}

		/** Whether Value reads as one value and nothing more, so writing it cannot spill into the statements around it. */
		bool CheckValue(const FString& Property, const FString& Value, FDreamCityDckEdit& Edit)
		{
			if (Value.IsEmpty())
			{
				return Refuse(Edit, FString::Printf(TEXT("%s needs a value"), *Property));
			}
			const FString Probe = FString::Printf(TEXT("%s = %s;"), *Property, *Value);
			const FParsed Parsed = Parse(Probe);
			if (!Parsed.Problems.IsEmpty())
			{
				return Refuse(Edit, FString::Printf(TEXT("%s is not a value: %s"), *Value, *Parsed.Problems[0].Message));
			}
			if (Parsed.File.Top.Num() != 1 || Parsed.File.Statements[Parsed.File.Top[0]].Kind != EStatement::Property
				|| Parsed.File.Statements[Parsed.File.Top[0]].End != Probe.Len())
			{
				return Refuse(Edit, FString::Printf(TEXT("%s is more than one value"), *Value));
			}
			return true;
		}

		bool CheckSlotName(const FString& Slot, FDreamCityDckEdit& Edit)
		{
			if (!IsName(Slot))
			{
				return Refuse(Edit, FString::Printf(TEXT("%s cannot name a slot: a slot's name is a letter or '_', then letters, digits and '_'"), *Slot));
			}
			if (Slot.Equals(TEXT("import"), ESearchCase::CaseSensitive) || Slot.Equals(TEXT("category"), ESearchCase::CaseSensitive))
			{
				return Refuse(Edit, FString::Printf(TEXT("%s is a keyword and cannot name a slot"), *Slot));
			}
			return true;
		}

		bool CheckPropertyName(const FString& Property, FDreamCityDckEdit& Edit)
		{
			if (!IsName(Property))
			{
				return Refuse(Edit, FString::Printf(TEXT("%s cannot name a property"), *Property));
			}
			return true;
		}

		/** Parses Source and finds the kit; false, with the reason in Edit, when the file does not parse or has no such kit. */
		bool OpenKit(const FStringView Source, const FString& Kit, FParsed& Parsed, const FStatement*& OutKit, FDreamCityDckEdit& Edit)
		{
			Parsed = Parse(Source);
			if (!Parsed.Problems.IsEmpty())
			{
				const FDreamCityDiagnostic& First = Parsed.Problems[0];
				return Refuse(Edit, FString::Printf(TEXT("the file does not parse (%d:%d: %s %s); fix the text first"), First.Line, First.Column, *First.Code, *First.Message));
			}
			OutKit = FindKit(Parsed.File, Kit);
			if (!OutKit)
			{
				return Refuse(Edit, FString::Printf(TEXT("there is no kit %s in the file"), *Kit));
			}
			return true;
		}

		/** OpenKit, and the slot in it. */
		bool OpenSlot(const FStringView Source, const FString& Kit, const FString& Slot, FParsed& Parsed, const FStatement*& OutKit, const FStatement*& OutSlot, FDreamCityDckEdit& Edit)
		{
			if (!OpenKit(Source, Kit, Parsed, OutKit, Edit))
			{
				return false;
			}
			OutSlot = FindSlot(Parsed.File, *OutKit, Slot);
			if (!OutSlot)
			{
				return Refuse(Edit, FString::Printf(TEXT("kit %s has no slot %s"), *Kit, *Slot));
			}
			return true;
		}

		/** The edit made: the new text, once it is known to parse as cleanly as the old. */
		FDreamCityDckEdit Finish(FDreamCityDckEdit& Edit, FString NewText)
		{
			if (!Parse(NewText).Problems.IsEmpty())
			{
				Edit.Error = TEXT("the edit would leave the file unreadable, so it was not made");
				return Edit;
			}
			Edit.Text = MoveTemp(NewText);
			return Edit;
		}

		FDreamCityDckEdit Unchanged(const FStringView Source)
		{
			FDreamCityDckEdit Edit;
			Edit.Text = FString(Source);
			return Edit;
		}
	}

	FDreamCityDckOutline Outline(const FStringView Source)
	{
		FDreamCityDckOutline Out;
		FParsed Parsed = Parse(Source);
		Out.Problems = MoveTemp(Parsed.Problems);
		const FStatementFile& File = Parsed.File;
		for (const int32 KitIndex : File.Top)
		{
			const FStatement& KitStatement = File.Statements[KitIndex];
			if (KitStatement.Kind != EStatement::Block || KitStatement.Keyword != TEXT("kit") || Out.Find(KitStatement.Name))
			{
				continue;
			}
			FDreamCityDckOutlineKit& Kit = Out.Kits.AddDefaulted_GetRef();
			Kit.Name = KitStatement.Name;
			Kit.Line = KitStatement.Pos.Line;
			for (const int32 ChildIndex : KitStatement.Children)
			{
				const FStatement& Child = File.Statements[ChildIndex];
				if (Child.Kind == EStatement::Declaration && Child.Keyword == TEXT("category"))
				{
					Kit.Categories.Add(Child.Name);
					continue;
				}
				if (Child.Kind == EStatement::Block && Child.Keyword == TEXT("pack") && !Child.Name.IsEmpty())
				{
					Kit.Packs.Add(Child.Name);
					continue;
				}
				if (Child.Kind != EStatement::Block || Kit.Find(Child.Keyword))
				{
					continue;
				}
				FDreamCityDckOutlineSlot& Slot = Kit.Slots.AddDefaulted_GetRef();
				Slot.Name = Child.Keyword;
				Slot.Line = Child.Pos.Line;
				Slot.Column = Child.Pos.Column;
				for (const int32 PropertyIndex : Child.Children)
				{
					const FStatement& Statement = File.Statements[PropertyIndex];
					if (Statement.Kind != EStatement::Property)
					{
						continue;
					}
					FDreamCityDckOutlineProperty& Property = Slot.Properties.AddDefaulted_GetRef();
					Property.Name = Statement.Name;
					Property.Text = FString(Source.Mid(Statement.ValueBegin, Statement.ValueEnd - Statement.ValueBegin));
					Property.Line = Statement.Pos.Line;
					Property.Column = Statement.Pos.Column;
					if (!Statement.bSet && File.Exprs.IsValidIndex(Statement.Value) && File.Exprs[Statement.Value].Kind == EAstExpr::String)
					{
						Property.bString = true;
						Property.String = File.Exprs[Statement.Value].Text;
					}
				}
			}
		}
		return Out;
	}

	FDreamCityDckEdit SetProperty(const FStringView Source, const FStringView Kit, const FStringView Slot, const FStringView Property, const FStringView Value)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		const FString PropertyName(Property);
		const FString ValueText = FString(Value).TrimStartAndEnd();
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		const FStatement* SlotStatement = nullptr;
		if (!CheckPropertyName(PropertyName, Edit) || !CheckValue(PropertyName, ValueText, Edit)
			|| !OpenSlot(Source, FString(Kit), FString(Slot), Parsed, KitStatement, SlotStatement, Edit))
		{
			return Edit;
		}
		if (const FStatement* Written = FindProperty(Parsed.File, *SlotStatement, PropertyName))
		{
			if (Source.Mid(Written->ValueBegin, Written->ValueEnd - Written->ValueBegin).Equals(ValueText, ESearchCase::CaseSensitive))
			{
				return Edit;
			}
			return Finish(Edit, Apply(Source, { FSplice{ Written->ValueBegin, Written->ValueEnd, ValueText } }));
		}
		const FString Statement = FString::Printf(TEXT("%s = %s;"), *PropertyName, *ValueText);
		return Finish(Edit, Apply(Source, { InsertProperty(Source, Parsed.File, *SlotStatement, PropertyName, Statement) }));
	}

	FDreamCityDckEdit RemoveProperty(const FStringView Source, const FStringView Kit, const FStringView Slot, const FStringView Property)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		const FStatement* SlotStatement = nullptr;
		if (!OpenSlot(Source, FString(Kit), FString(Slot), Parsed, KitStatement, SlotStatement, Edit))
		{
			return Edit;
		}
		const FStatement* Written = FindProperty(Parsed.File, *SlotStatement, Property);
		if (!Written)
		{
			Refuse(Edit, FString::Printf(TEXT("slot %s has no %s"), *SlotStatement->Keyword, *FString(Property)));
			return Edit;
		}
		return Finish(Edit, Apply(Source, { RemoveStatement(Source, *Written) }));
	}

	FDreamCityDckEdit AddSlot(const FStringView Source, const FStringView Kit, const FStringView Slot, const TConstArrayView<FDreamCityDckProperty> Properties, const FStringView Doc)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		const FString SlotName(Slot);
		if (!CheckSlotName(SlotName, Edit))
		{
			return Edit;
		}
		TArray<FString> Written;
		for (const FDreamCityDckProperty& Property : Properties)
		{
			const FString Value = Property.Value.TrimStartAndEnd();
			if (!CheckPropertyName(Property.Name, Edit) || !CheckValue(Property.Name, Value, Edit))
			{
				return Edit;
			}
			Written.Add(FString::Printf(TEXT("%s = %s;"), *Property.Name, *Value));
		}
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		if (!OpenKit(Source, FString(Kit), Parsed, KitStatement, Edit))
		{
			return Edit;
		}
		const FStatementFile& File = Parsed.File;
		if (FindSlot(File, *KitStatement, SlotName) || HasCategory(File, *KitStatement, SlotName))
		{
			Refuse(Edit, FString::Printf(TEXT("kit %s already has a slot or a category %s"), *KitStatement->Name, *SlotName));
			return Edit;
		}

		const FString Break = LineBreakOf(Source);
		const FString Step = IndentStepOf(Source);
		const FStatement* Last = nullptr;
		for (const int32 Index : KitStatement->Children)
		{
			if (File.Statements[Index].Kind == EStatement::Block)
			{
				Last = &File.Statements[Index];
			}
		}

		// Written as the last slot is: on one line, its brace aligned when the kit aligns them, or over several lines.
		const FString Indent = Last && StartsLine(Source, Last->Begin) ? IndentOf(Source, Last->Begin) : IndentOf(Source, KitStatement->Begin) + Step;
		FString Text;
		if (!Last || !HasLineBreak(Source, Last->Begin, Last->End))
		{
			FString Gap = TEXT(" ");
			if (Last && IsBraceAligned(Source, File, *KitStatement, *Last))
			{
				const int32 BraceColumn = Last->OpenBrace - LineStart(Source, Last->OpenBrace);
				Gap = FString::ChrN(FMath::Max(1, BraceColumn - Indent.Len() - SlotName.Len()), TEXT(' '));
			}
			Text = Indent + SlotName + Gap + (Written.IsEmpty() ? FString(TEXT("{ }")) : TEXT("{ ") + FString::Join(Written, TEXT(" ")) + TEXT(" }"));
		}
		else
		{
			const bool bBraceOnItsLine = HasLineBreak(Source, Last->Begin + Last->Keyword.Len(), Last->OpenBrace);
			const FString ChildIndent = ChildIndentOf(Source, File, *Last, Step);
			Text = Indent + SlotName + (bBraceOnItsLine ? Break + Indent + TEXT("{") : FString(TEXT(" {"))) + Break;
			for (const FString& Line : Written)
			{
				Text += ChildIndent + Line + Break;
			}
			Text += Indent + TEXT("}");
		}
		FString DocText;
		if (!Doc.IsEmpty())
		{
			TArray<FString> Lines;
			FString(Doc).ParseIntoArrayLines(Lines, false);
			for (const FString& Line : Lines)
			{
				DocText += Indent + (Line.IsEmpty() ? FString(TEXT("///")) : TEXT("/// ") + Line) + Break;
			}
		}

		FSplice Splice;
		if (Last)
		{
			const int32 At = EndsLine(Source, Last->End) ? LineEnd(Source, Last->End) : Last->End;
			Splice = FSplice{ At, At, Break + DocText + Text };
		}
		else if (!KitStatement->Children.IsEmpty())
		{
			// Before the kit's categories, and the comments that lead into them.
			const FStatement& First = File.Statements[KitStatement->Children[0]];
			const int32 At = StartsLine(Source, First.Begin) ? StartOfLeadingComments(Source, First.Begin, false) : First.Begin;
			Splice = StartsLine(Source, First.Begin)
				? FSplice{ At, At, DocText + Text + Break }
				: FSplice{ At, At, Break + DocText + Text + Break + IndentOf(Source, First.Begin) };
		}
		else
		{
			const int32 CloseLine = LineStart(Source, KitStatement->CloseBrace);
			if (CloseLine > KitStatement->OpenBrace && IsBlank(Source, CloseLine, KitStatement->CloseBrace))
			{
				Splice = FSplice{ CloseLine, CloseLine, DocText + Text + Break };
			}
			else
			{
				const bool bEmpty = IsBlank(Source, KitStatement->OpenBrace + 1, KitStatement->CloseBrace);
				Splice = FSplice{ bEmpty ? KitStatement->OpenBrace + 1 : KitStatement->CloseBrace, KitStatement->CloseBrace,
					Break + DocText + Text + Break + IndentOf(Source, KitStatement->Begin) };
			}
		}
		return Finish(Edit, Apply(Source, { Splice }));
	}

	FDreamCityDckEdit RemoveSlot(const FStringView Source, const FStringView Kit, const FStringView Slot)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		const FStatement* SlotStatement = nullptr;
		if (!OpenSlot(Source, FString(Kit), FString(Slot), Parsed, KitStatement, SlotStatement, Edit))
		{
			return Edit;
		}
		return Finish(Edit, Apply(Source, { RemoveStatement(Source, *SlotStatement) }));
	}

	FDreamCityDckEdit RenameSlot(const FStringView Source, const FStringView Kit, const FStringView Slot, const FStringView NewName)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		const FString Name(NewName);
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		const FStatement* SlotStatement = nullptr;
		if (!CheckSlotName(Name, Edit) || !OpenSlot(Source, FString(Kit), FString(Slot), Parsed, KitStatement, SlotStatement, Edit))
		{
			return Edit;
		}
		const FString& OldName = SlotStatement->Keyword;
		if (OldName.Equals(Name, ESearchCase::CaseSensitive))
		{
			return Edit;
		}
		const FStatementFile& File = Parsed.File;
		const FStatement* Taken = FindSlot(File, *KitStatement, Name);
		if ((Taken && Taken != SlotStatement) || HasCategory(File, *KitStatement, Name))
		{
			Refuse(Edit, FString::Printf(TEXT("kit %s already has a slot or a category %s"), *KitStatement->Name, *Name));
			return Edit;
		}

		TArray<FSplice> Splices;
		const int32 NameEnd = SlotStatement->Begin + OldName.Len();
		if (IsBraceAligned(Source, File, *KitStatement, *SlotStatement))
		{
			// Lined up with its neighbours: the brace stays where it is while the name fits.
			const int32 Gap = FMath::Max(1, SlotStatement->OpenBrace - SlotStatement->Begin - Name.Len());
			Splices.Add(FSplice{ SlotStatement->Begin, SlotStatement->OpenBrace, Name + FString::ChrN(Gap, TEXT(' ')) });
		}
		else
		{
			Splices.Add(FSplice{ SlotStatement->Begin, NameEnd, Name });
		}
		for (const int32 Index : KitStatement->Children)
		{
			const FStatement& Category = File.Statements[Index];
			if (Category.Kind != EStatement::Declaration || Category.Keyword != TEXT("category") || !Category.bSet)
			{
				continue;
			}
			for (const FSetItem& Item : Category.Items)
			{
				if (SameName(Item.Name, OldName))
				{
					Splices.Add(FSplice{ Item.Offset, Item.Offset + Item.Name.Len(), Name });
				}
			}
		}
		return Finish(Edit, Apply(Source, Splices));
	}

	TArray<FDreamCityTextSpan> FindSlotNames(const FStringView Source, const FStringView Kit, const FStringView Slot)
	{
		TArray<FDreamCityTextSpan> Out;
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		const FStatement* SlotStatement = nullptr;
		FDreamCityDckEdit Ignored;
		if (!OpenSlot(Source, FString(Kit), FString(Slot), Parsed, KitStatement, SlotStatement, Ignored))
		{
			return Out;
		}
		const FLineTable Lines(Source);
		const auto Add = [&Out, &Lines](const int32 Offset, const int32 Length)
		{
			const FSourcePos Pos = Lines.At(Offset);
			Out.Add(FDreamCityTextSpan{ Offset, Length, Pos.Line, Pos.Column });
		};
		const FString& Name = SlotStatement->Keyword;
		Add(SlotStatement->Begin, Name.Len());
		for (const int32 Index : KitStatement->Children)
		{
			const FStatement& Category = Parsed.File.Statements[Index];
			if (Category.Kind != EStatement::Declaration || Category.Keyword != TEXT("category") || !Category.bSet)
			{
				continue;
			}
			for (const FSetItem& Item : Category.Items)
			{
				if (SameName(Item.Name, Name))
				{
					Add(Item.Offset, Item.Name.Len());
				}
			}
		}
		return Out;
	}

	FString PivotText(const EDreamCityPivotAnchor Anchor, const FVector& Size)
	{
		// A length as the library writes one: "45.5cm", and 0 bare.
		const auto Length = [](const double Value)
		{
			const double Rounded = FMath::RoundToDouble(Value * 10000.0) / 10000.0;
			if (FMath::IsNearlyZero(Rounded, 1e-9))
			{
				return FString(TEXT("0"));
			}
			FString Text = FString::Printf(TEXT("%.4f"), Rounded);
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}
			Text.RemoveFromEnd(TEXT("."));
			return Text + TEXT("cm");
		};
		FVector Pivot = FVector::ZeroVector;
		switch (Anchor)
		{
		case EDreamCityPivotAnchor::Auto:
			return TEXT("auto");
		case EDreamCityPivotAnchor::MinCorner:
			break;
		case EDreamCityPivotAnchor::BottomCenter:
			Pivot = FVector(Size.X * 0.5, 0.0, Size.Z * 0.5);
			break;
		case EDreamCityPivotAnchor::Center:
			Pivot = Size * 0.5;
			break;
		}
		return FString::Printf(TEXT("(%s, %s, %s)"), *Length(Pivot.X), *Length(Pivot.Y), *Length(Pivot.Z));
	}

	FDreamCityDckEdit SetPivots(const FStringView Source, const FDreamCityKit& Kit, const TConstArrayView<FString> Slots, const EDreamCityPivotAnchor Anchor)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		for (const FString& Slot : Slots)
		{
			const int32 Index = Kit.FindSlot(FName(Slot));
			if (Index == INDEX_NONE)
			{
				Refuse(Edit, FString::Printf(TEXT("kit %s does not compile a slot %s"), *Kit.Name, *Slot));
				Edit.Text = FString(Source);
				return Edit;
			}
			const FDreamCityKitSlot& Compiled = Kit.Slots[Index];
			if (Anchor == EDreamCityPivotAnchor::Auto && Compiled.Mesh.IsEmpty())
			{
				Refuse(Edit, FString::Printf(TEXT("slot %s has no mesh to read its pivot from"), *Slot));
				Edit.Text = FString(Source);
				return Edit;
			}
			if ((Anchor == EDreamCityPivotAnchor::BottomCenter || Anchor == EDreamCityPivotAnchor::Center) && Compiled.Size.IsNearlyZero())
			{
				Refuse(Edit, FString::Printf(TEXT("slot %s has no size to find its middle in"), *Slot));
				Edit.Text = FString(Source);
				return Edit;
			}
			// Each slot set in turn in the text the last one left, and the whole written as one change.
			FDreamCityDckEdit Next = SetProperty(Edit.Text, Kit.Name, Slot, TEXT("Pivot"), PivotText(Anchor, Compiled.Size));
			if (!Next.Succeeded())
			{
				Next.Text = FString(Source);
				return Next;
			}
			Edit = MoveTemp(Next);
		}
		return Edit;
	}

	FString NumberText(const double Value, const FStringView Unit)
	{
		const double Size = FMath::Abs(Value);
		const FString Sign = FMath::IsNegativeOrNegativeZero(Value) ? FString(TEXT("-")) : FString();
		if (Size == 0.0)
		{
			return Sign + TEXT("0");
		}
		FString Text;
		for (int32 Digits = 1; Digits <= 17; ++Digits)
		{
			Text = FString::Printf(TEXT("%.*g"), Digits, Size);
			if (Text.Contains(TEXT("e")) || Text.Contains(TEXT("E")))
			{
				// As many places after the point as the digits reach, written out.
				const int32 Places = FMath::Clamp(Digits - 1 - FMath::FloorToInt32(FMath::LogX(10.0, Size)), 0, 340);
				Text = FString::Printf(TEXT("%.*f"), Places, Size);
			}
			if (FCString::Atod(*Text) == Size)
			{
				break;
			}
		}
		// A unit sticks to its number, and the number must not end in a bare point.
		return Sign + Text + FString(Unit);
	}

	FDreamCityDckEdit SetPack(const FStringView Source, const FStringView Kit, const FStringView Pack, const TConstArrayView<FString> Tags,
		const TConstArrayView<FDreamCityKitPackMember> Members)
	{
		FDreamCityDckEdit Edit = Unchanged(Source);
		const FString PackName(Pack);
		if (!IsName(PackName))
		{
			Refuse(Edit, FString::Printf(TEXT("%s is no name a pack can have: a letter, then letters, digits and _"), *PackName));
			return Edit;
		}
		if (Members.IsEmpty())
		{
			Refuse(Edit, FString::Printf(TEXT("pack %s would place nothing"), *PackName));
			return Edit;
		}
		FParsed Parsed;
		const FStatement* KitStatement = nullptr;
		if (!OpenKit(Source, FString(Kit), Parsed, KitStatement, Edit))
		{
			return Edit;
		}
		const FStatementFile& File = Parsed.File;
		const FStatement* Existing = nullptr;
		const FStatement* Last = nullptr;
		for (const int32 Index : KitStatement->Children)
		{
			const FStatement& Statement = File.Statements[Index];
			if (Statement.Kind == EStatement::Block)
			{
				Last = &Statement;
				if (!Existing && Statement.Keyword == TEXT("pack") && SameName(Statement.Name, PackName))
				{
					Existing = &Statement;
				}
			}
		}
		if (!Existing && (FindSlot(File, *KitStatement, PackName) || HasCategory(File, *KitStatement, PackName)))
		{
			Refuse(Edit, FString::Printf(TEXT("kit %s already has a slot or a category %s"), *KitStatement->Name, *PackName));
			return Edit;
		}
		const auto Three = [](const FVector& Value, const TCHAR* Unit)
		{
			return FString::Printf(TEXT("(%s, %s, %s)"), *NumberText(Value.X, Unit), *NumberText(Value.Y, Unit), *NumberText(Value.Z, Unit));
		};
		const FString Break = LineBreakOf(Source);
		const FString Step = IndentStepOf(Source);
		const FString Indent = Existing ? IndentOf(Source, Existing->Begin)
			: Last && StartsLine(Source, Last->Begin) ? IndentOf(Source, Last->Begin) : IndentOf(Source, KitStatement->Begin) + Step;
		const FString Inner = Indent + Step;
		FString Text = TEXT("pack ") + PackName + Break + Indent + TEXT("{") + Break;
		if (!Tags.IsEmpty())
		{
			TArray<FString> Quoted;
			for (const FString& Tag : Tags)
			{
				Quoted.Add(Quote(Tag));
			}
			Text += Inner + TEXT("Tags = ") + (Quoted.Num() == 1 ? Quoted[0] : TEXT("(") + FString::Join(Quoted, TEXT(", ")) + TEXT(")")) + TEXT(";") + Break;
		}
		for (const FDreamCityKitPackMember& Member : Members)
		{
			FString Piece = Inner + TEXT("place ") + (Member.Slot.IsNone() ? Quote(Member.Mesh) : Member.Slot.ToString()) + TEXT(" { At = ") + Three(Member.At, TEXT("cm")) + TEXT(";");
			if (Member.Rotation.Pitch != 0.0 || Member.Rotation.Yaw != 0.0 || Member.Rotation.Roll != 0.0)
			{
				Piece += TEXT(" Rotation = ") + Three(FVector(Member.Rotation.Pitch, Member.Rotation.Yaw, Member.Rotation.Roll), TEXT("deg")) + TEXT(";");
			}
			if (Member.Scale != FVector::OneVector)
			{
				Piece += TEXT(" Scale = ") + (Member.Scale.X == Member.Scale.Y && Member.Scale.Y == Member.Scale.Z ? NumberText(Member.Scale.X) : Three(Member.Scale, TEXT(""))) + TEXT(";");
			}
			if (Member.Shown != EDreamCityShown::Always)
			{
				Piece += Member.Shown == EDreamCityShown::Day ? TEXT(" Shown = Day;") : Member.Shown == EDreamCityShown::Night ? TEXT(" Shown = Night;")
					: Member.Shown == EDreamCityShown::Closed ? TEXT(" Shown = Closed;") : TEXT(" Shown = Open;");
			}
			Text += Piece + TEXT(" }") + Break;
		}
		Text += Indent + TEXT("}");

		FSplice Splice;
		if (Existing)
		{
			Splice = FSplice{ Existing->Begin, Existing->End, Text };
		}
		else if (Last)
		{
			const int32 At = EndsLine(Source, Last->End) ? LineEnd(Source, Last->End) : Last->End;
			Splice = FSplice{ At, At, Break + Indent + Text };
		}
		else
		{
			const int32 CloseLine = LineStart(Source, KitStatement->CloseBrace);
			if (CloseLine > KitStatement->OpenBrace && IsBlank(Source, CloseLine, KitStatement->CloseBrace))
			{
				Splice = FSplice{ CloseLine, CloseLine, Indent + Text + Break };
			}
			else
			{
				const bool bEmpty = IsBlank(Source, KitStatement->OpenBrace + 1, KitStatement->CloseBrace);
				Splice = FSplice{ bEmpty ? KitStatement->OpenBrace + 1 : KitStatement->CloseBrace, KitStatement->CloseBrace,
					Break + Indent + Text + Break + IndentOf(Source, KitStatement->Begin) };
			}
		}
		return Finish(Edit, Apply(Source, { Splice }));
	}

	FString Quote(const FStringView Text)
	{
		FString Out(TEXT("\""));
		for (const TCHAR Character : Text)
		{
			switch (Character)
			{
			case TEXT('"'):
				Out += TEXT("\\\"");
				break;
			case TEXT('\\'):
				Out += TEXT("\\\\");
				break;
			case TEXT('\n'):
				Out += TEXT("\\n");
				break;
			case TEXT('\t'):
				Out += TEXT("\\t");
				break;
			default:
				if (Character < TEXT(' '))
				{
					Out += FString::Printf(TEXT("\\u%04X"), static_cast<uint32>(Character));
				}
				else
				{
					Out.AppendChar(Character);
				}
				break;
			}
		}
		Out += TEXT("\"");
		return Out;
	}

	bool IsName(const FStringView Name)
	{
		if (Name.IsEmpty())
		{
			return false;
		}
		for (int32 Index = 0; Index < Name.Len(); ++Index)
		{
			const TCHAR Character = Name[Index];
			const bool bLetter = (Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('A') && Character <= TEXT('Z')) || Character == TEXT('_');
			const bool bDigit = Character >= TEXT('0') && Character <= TEXT('9');
			if (!bLetter && !(bDigit && Index > 0))
			{
				return false;
			}
		}
		return true;
	}
}

const FDreamCityDckOutlineProperty* FDreamCityDckOutlineSlot::Find(const FStringView Property) const
{
	return Properties.FindByPredicate([Property](const FDreamCityDckOutlineProperty& Candidate) { return Property.Equals(Candidate.Name, ESearchCase::IgnoreCase); });
}

const FDreamCityDckOutlineSlot* FDreamCityDckOutlineKit::Find(const FStringView Slot) const
{
	return Slots.FindByPredicate([Slot](const FDreamCityDckOutlineSlot& Candidate) { return Slot.Equals(Candidate.Name, ESearchCase::IgnoreCase); });
}

bool FDreamCityDckOutline::CanEdit() const
{
	return Problems.IsEmpty();
}

const FDreamCityDckOutlineKit* FDreamCityDckOutline::Find(const FStringView Kit) const
{
	return Kits.FindByPredicate([Kit](const FDreamCityDckOutlineKit& Candidate) { return Kit.Equals(Candidate.Name, ESearchCase::IgnoreCase); });
}

bool FDreamCityDckEdit::Succeeded() const
{
	return Error.IsEmpty();
}
