// Copyright DreamMoon. All Rights Reserved.

// Renaming a slot everywhere it is named. The .dck is renamed by the field-level patcher; a .dcg is parsed by the
// grammar front end, each grammar and profile built from the kit is walked expression by expression, and every
// Kit.<Slot> in it is replaced at the offset the parser recorded for the slot's name.

#include "DreamCitySlotRename.h"

#include "Dcg/DreamCityDcgSyntax.h"

namespace DreamCitySlotRenamePrivate
{
	using namespace DreamCity::Dcg;

	/** The kit a grammar's header names: its Kit argument, or the first positional one, as the checker binds them. */
	FString KitOf(const FAstFile& File, const FAstGrammar& Grammar)
	{
		if (!File.Calls.IsValidIndex(Grammar.Header))
		{
			return FString();
		}
		const TArray<FAstArg>& Args = File.Calls[Grammar.Header].Args;
		const FAstArg* Kit = Args.FindByPredicate([](const FAstArg& Arg) { return Arg.Name.Equals(TEXT("Kit"), ESearchCase::CaseSensitive); });
		if (!Kit && !Args.IsEmpty() && Args[0].Name.IsEmpty())
		{
			Kit = &Args[0];
		}
		if (!Kit || !File.Exprs.IsValidIndex(Kit->Expr) || File.Exprs[Kit->Expr].Kind != EAstExpr::String)
		{
			return FString();
		}
		return File.Exprs[Kit->Expr].Text;
	}

	/** Gathers every Kit.<Slot> under an expression or a call: the offset of the slot's name, and its length. */
	class FReferenceWalk
	{
	public:
		FReferenceWalk(const FAstFile& InFile, const FStringView InSlot)
			: File(InFile)
			, Slot(InSlot)
		{
		}

		TMap<int32, int32> Names;

		void Expr(const int32 Index)
		{
			if (!File.Exprs.IsValidIndex(Index))
			{
				return;
			}
			const FAstExpr& Node = File.Exprs[Index];
			if (Node.Kind == EAstExpr::Member && Node.Children.Num() == 1 && File.Exprs.IsValidIndex(Node.Children[0]))
			{
				const FAstExpr& Root = File.Exprs[Node.Children[0]];
				if (Root.Kind == EAstExpr::Name && Root.Text.Equals(TEXT("Kit"), ESearchCase::CaseSensitive)
					&& Slot.Equals(Node.Text, ESearchCase::IgnoreCase) && Node.MemberOffset != INDEX_NONE)
				{
					Names.Add(Node.MemberOffset, Node.Text.Len());
				}
			}
			for (const int32 Child : Node.Children)
			{
				Expr(Child);
			}
			if (Node.Kind == EAstExpr::Call)
			{
				Call(Node.Call);
			}
		}

		void Call(const int32 Index)
		{
			if (!File.Calls.IsValidIndex(Index))
			{
				return;
			}
			for (const FAstArg& Arg : File.Calls[Index].Args)
			{
				Expr(Arg.Expr);
				Items(Arg.Items);
			}
		}

		void Items(const TArray<FAstItem>& Entries)
		{
			for (const FAstItem& Entry : Entries)
			{
				Expr(Entry.Value);
			}
		}

		void Grammar(const FAstGrammar& Grammar)
		{
			for (const FAstConst& Const : Grammar.Consts)
			{
				Expr(Const.Value);
			}
			for (const FAstRule& Rule : Grammar.Rules)
			{
				for (const FAstAttr& Attr : Rule.Attrs)
				{
					Expr(Attr.Value);
				}
				Expr(Rule.Condition);
				for (const int32 Op : Rule.Ops)
				{
					Call(Op);
				}
				Call(Rule.TailCall);
				Items(Rule.Successors);
				Items(Rule.CompEntries);
			}
		}

	private:
		const FAstFile& File;
		FStringView Slot;
	};

	/** Text with every span replaced by Name. */
	FString Replaced(const FStringView Source, const TArray<FDreamCityTextSpan>& Spans, const FString& Name)
	{
		TArray<FDreamCityTextSpan> Sorted = Spans;
		Sorted.Sort([](const FDreamCityTextSpan& A, const FDreamCityTextSpan& B) { return A.Offset < B.Offset; });
		FString Out;
		Out.Reserve(Source.Len() + Sorted.Num() * Name.Len());
		int32 At = 0;
		for (const FDreamCityTextSpan& Span : Sorted)
		{
			Out.Append(Source.GetData() + At, Span.Offset - At);
			Out.Append(Name);
			At = Span.Offset + Span.Length;
		}
		Out.Append(Source.GetData() + At, Source.Len() - At);
		return Out;
	}
}

bool FDreamCitySlotRename::Succeeded() const
{
	return Error.IsEmpty();
}

int32 FDreamCitySlotRename::Count() const
{
	int32 Count = 0;
	for (const FDreamCityRenamedFile& File : Files)
	{
		Count += File.Names.Num();
	}
	return Count;
}

namespace DreamCity::Dcg
{
	TArray<FDreamCityTextSpan> FindSlotReferences(const FStringView Source, const FStringView Kit, const FStringView Slot, TArray<FDreamCityDiagnostic>* OutProblems)
	{
		using namespace DreamCitySlotRenamePrivate;
		TArray<FDreamCityTextSpan> Out;
		TArray<FDreamCityDiagnostic> Problems;
		const FLineTable Lines(Source);
		TArray<FToken> Tokens = Text::Lex(Source, Lines, TextCodeTable(), Problems);
		const FAstFile File = Parse(MoveTemp(Tokens), Problems);
		if (!Problems.IsEmpty())
		{
			if (OutProblems)
			{
				*OutProblems = MoveTemp(Problems);
			}
			return Out;
		}
		FReferenceWalk Walk(File, Slot);
		for (const FAstGrammar& Grammar : File.Grammars)
		{
			if (KitOf(File, Grammar).Equals(FString(Kit), ESearchCase::IgnoreCase))
			{
				Walk.Grammar(Grammar);
			}
		}
		Walk.Names.KeySort(TLess<int32>());
		for (const TPair<int32, int32>& Name : Walk.Names)
		{
			const FSourcePos Pos = Lines.At(Name.Key);
			Out.Add(FDreamCityTextSpan{ Name.Key, Name.Value, Pos.Line, Pos.Column });
		}
		return Out;
	}
}

namespace DreamCity::Dck
{
	FDreamCitySlotRename RenameSlotEverywhere(const FDreamCitySourceFile& KitFile, const FStringView Kit, const FStringView Slot, const FStringView NewName,
		const TConstArrayView<FDreamCitySourceFile> Grammars)
	{
		using namespace DreamCitySlotRenamePrivate;
		FDreamCitySlotRename Out;
		const FString Name = FString(NewName).TrimStartAndEnd();
		const FDreamCityDckEdit Edit = RenameSlot(KitFile.Text, Kit, Slot, Name);
		if (!Edit.Succeeded())
		{
			Out.Error = Edit.Error;
			return Out;
		}
		TArray<FDreamCityTextSpan> KitNames = FindSlotNames(KitFile.Text, Kit, Slot);
		if (KitNames.IsEmpty() || Edit.Text.Equals(KitFile.Text, ESearchCase::CaseSensitive))
		{
			// The slot is called that already.
			return Out;
		}
		const FString OldName = KitFile.Text.Mid(KitNames[0].Offset, KitNames[0].Length);
		const FString KitName(Kit);
		Out.Files.Add(FDreamCityRenamedFile{ KitFile.Path, Edit.Text, MoveTemp(KitNames) });

		for (const FDreamCitySourceFile& Grammar : Grammars)
		{
			TArray<FDreamCityDiagnostic> Problems;
			TArray<FDreamCityTextSpan> References = DreamCity::Dcg::FindSlotReferences(Grammar.Text, KitName, OldName, &Problems);
			if (!Problems.IsEmpty())
			{
				// A file that cannot be read may name the slot where it cannot be found; one that does not mention the kit
				// cannot.
				if (Grammar.Text.Contains(KitName, ESearchCase::IgnoreCase))
				{
					const FDreamCityDiagnostic& First = Problems[0];
					Out.Error = FString::Printf(TEXT("%s does not parse (%d:%d: %s %s) and may name the slot; fix it first"),
						*Grammar.Path, First.Line, First.Column, *First.Code, *First.Message);
					Out.Files.Reset();
					return Out;
				}
				continue;
			}
			if (!Name.Equals(OldName, ESearchCase::IgnoreCase))
			{
				const TArray<FDreamCityTextSpan> Taken = DreamCity::Dcg::FindSlotReferences(Grammar.Text, KitName, Name);
				if (!Taken.IsEmpty())
				{
					Out.Error = FString::Printf(TEXT("%s already names Kit.%s at %d:%d, which would then mean the renamed slot"),
						*Grammar.Path, *Name, Taken[0].Line, Taken[0].Column);
					Out.Files.Reset();
					return Out;
				}
			}
			if (!References.IsEmpty())
			{
				FString Text = Replaced(Grammar.Text, References, Name);
				Out.Files.Add(FDreamCityRenamedFile{ Grammar.Path, MoveTemp(Text), MoveTemp(References) });
			}
		}
		return Out;
	}
}
