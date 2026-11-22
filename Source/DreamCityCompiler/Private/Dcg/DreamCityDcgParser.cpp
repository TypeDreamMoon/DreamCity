// Copyright DreamMoon. All Rights Reserved.

#include "Dcg/DreamCityDcgSyntax.h"

// Rules have no terminator: a rule's body runs until the next thing that can only start a rule -- a symbol
// followed by "->", by "when", by its attribute list or by the "{" of a group -- or a const, or the closing brace of the
// grammar or the group. Inside a body a lower-case keyword starts an operator, a tail or a terminal, and any other name
// is a successor. A street profile is written as a grammar is, under the word profile. A settle table, settle Name { ... },
// is written as a .dct is: its block's tokens go to the shared statement parser.
//
// Two things are written here that the checker never sees as such. A group, Name { rules }, qualifies the symbols of the
// rules in it -- L00 { Cell -> ... } is a rule of L00.Cell -- and a rule remembers the group it was written in, for the
// checker to look names up in. A switch, R when C -> ops switch (Subject) { case < V: body ... else: body }, is the rules
// R when C && Subject < V -> ops body, one per case in order, the else's R when C -> ops body.

namespace DreamCity::Dcg
{
	namespace Codes = DreamCity::GrammarCodes;

	namespace
	{
		const TCHAR* const Operators[] = { TEXT("setback"), TEXT("extrude"), TEXT("offset"), TEXT("translate"), TEXT("size"), TEXT("taper"), TEXT("rotate"), TEXT("roof"), TEXT("fillet"), TEXT("keep") };
		const TCHAR* const Tails[] = { TEXT("split"), TEXT("comp"), TEXT("scatter"), TEXT("occupy"), TEXT("lining"), TEXT("mesh"), TEXT("poly"), TEXT("point"), TEXT("walk"), TEXT("interior"), TEXT("geoscript") };
		/** A switch, and the words of its cases. */
		const TCHAR* const SwitchWords[] = { TEXT("switch"), TEXT("case"), TEXT("else") };
		/** What a case of a switch with a subject may compare it by; a case with none compares it by ==. */
		const TCHAR* const CaseComparisons[] = { TEXT("<"), TEXT("<="), TEXT(">"), TEXT(">="), TEXT("=="), TEXT("!=") };

		bool IsIn(const FStringView Word, const TArrayView<const TCHAR* const> Words)
		{
			for (const TCHAR* Candidate : Words)
			{
				if (Word.Equals(Candidate, ESearchCase::CaseSensitive))
				{
					return true;
				}
			}
			return false;
		}

		class FParser : public Text::FTextParser
		{
		public:
			FParser(TArray<FToken>&& InTokens, FAstFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTextParser(MoveTemp(InTokens), TextCodeTable(), InFile, InDiagnostics)
				, File(InFile)
			{
			}

			void Run()
			{
				while (!AtEnd())
				{
					if (IsWord(Peek(), TEXT("import")))
					{
						ParseImport();
					}
					else if (IsWord(Peek(), TEXT("settle")))
					{
						File.Settles.Add(ParseTable());
					}
					else if (IsWord(Peek(), TEXT("brands")))
					{
						File.Brands.Add(ParseTable());
					}
					else if (IsWord(Peek(), TEXT("adverts")))
					{
						File.Adverts.Add(ParseTable());
					}
					else if (IsWord(Peek(), TEXT("names")))
					{
						File.Names.Add(ParseTable());
					}
					else if (IsWord(Peek(), TEXT("preset")))
					{
						ParsePreset();
					}
					else if (AtBlock())
					{
						ParseGrammar();
					}
					else
					{
						Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("expected 'grammar', 'profile', 'settle', 'brands', 'adverts', 'names', 'preset' or 'import', found %s"), *Describe(Peek())));
						Advance();
						while (!AtEnd() && !AtBlock() && !IsWord(Peek(), TEXT("import")))
						{
							Advance();
						}
					}
				}
			}

		private:
			FAstFile& File;

			/** At the word that starts a grammar, a profile, a settle table, a brands table, an adverts table, a names table or a preset. */
			bool AtBlock() const
			{
				return IsWord(Peek(), TEXT("grammar")) || IsWord(Peek(), TEXT("profile")) || IsWord(Peek(), TEXT("settle")) || IsWord(Peek(), TEXT("brands"))
					|| IsWord(Peek(), TEXT("adverts")) || IsWord(Peek(), TEXT("names")) || IsWord(Peek(), TEXT("preset"));
			}

			bool IsRuleStart(const int32 Index) const
			{
				const FToken& Token = Peek(Index - Cursor);
				if (Token.Kind != ETokenKind::Identifier || IsBodyKeyword(Token.Text) || IsWord(Token, TEXT("const")) || IsWord(Token, TEXT("nil")))
				{
					return false;
				}
				const FToken& Next = Peek(Index - Cursor + 1);
				return IsPunct(Next, TEXT("->")) || IsWord(Next, TEXT("when")) || IsPunct(Next, TEXT("(")) || IsPunct(Next, TEXT("{"));
			}

			/** After an error: skip to something a grammar body can go on from. */
			void Synchronize()
			{
				if (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					Advance();
				}
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")) && !IsWord(Peek(), TEXT("const")) && !IsRuleStart(Cursor))
				{
					Advance();
				}
			}

			// -------------------------------------------------------------- declarations

			void ParseImport()
			{
				FAstImport& Import = File.Imports.AddDefaulted_GetRef();
				Import.Pos = Advance().Pos;
				if (Peek().Kind != ETokenKind::String)
				{
					Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected a package path after import, found %s"), *Describe(Peek())));
					return;
				}
				Import.Path = Advance().Text;
				Accept(TEXT(";"));
			}

			/** settle Name { ... }, brands Name { ... }: the block's tokens, from its word to the brace that closes it, read as a
			 *  .dct's statements are. */
			FAstTable ParseTable()
			{
				FAstTable Table;
				Table.Pos = Peek().Pos;
				Table.Name = Peek(1).Kind == ETokenKind::Identifier ? Peek(1).Text : FString();
				Table.Statements = ReadBlock();
				return Table;
			}

			/** preset Name { ... }: read as a table is, and where its statements' text lies between its braces. */
			void ParsePreset()
			{
				FAstPreset Preset;
				Preset.Pos = Peek().Pos;
				Preset.Name = Peek(1).Kind == ETokenKind::Identifier ? Peek(1).Text : FString();
				Preset.Statements = ReadBlock();
				if (!Preset.Statements.Top.IsEmpty())
				{
					const Text::FStatement& Block = Preset.Statements.Statements[Preset.Statements.Top[0]];
					Preset.BodyBegin = Block.OpenBrace + 1;
					Preset.BodyEnd = Block.CloseBrace;
				}
				File.Presets.Add(MoveTemp(Preset));
			}

			/** The tokens of a block read as a .dct's statements are, from the word that opens it to the brace that closes it. */
			Text::FStatementFile ReadBlock()
			{
				const int32 From = Cursor;
				Advance();
				int32 Depth = 0;
				while (!AtEnd())
				{
					const FToken& Token = Advance();
					Depth += IsPunct(Token, TEXT("{")) ? 1 : IsPunct(Token, TEXT("}")) ? -1 : 0;
					// The brace that closes it; or, for one never opened, the next block.
					if (Depth == 0 && (IsPunct(Token, TEXT("}")) || AtBlock() || IsWord(Peek(), TEXT("import"))))
					{
						break;
					}
				}
				TArray<FToken> Block(Tokens.GetData() + From, Cursor - From);
				FToken End;
				End.Kind = ETokenKind::End;
				End.Pos = Block.Last().Pos;
				End.Offset = Block.Last().EndOffset;
				End.EndOffset = End.Offset;
				Block.Add(MoveTemp(End));
				return Text::ParseStatements(MoveTemp(Block), TextCodes, Diagnostics);
			}

			void ParseGrammar()
			{
				FAstGrammar Grammar;
				Grammar.bProfile = IsWord(Peek(), TEXT("profile"));
				Grammar.Pos = Advance().Pos;
				FSourcePos NamePos;
				if (!ExpectIdentifier(Grammar.bProfile ? TEXT("the profile's name") : TEXT("the grammar's name"), Grammar.Name, NamePos))
				{
					while (!AtEnd() && !AtBlock())
					{
						Advance();
					}
					return;
				}
				if (IsPunct(Peek(), TEXT("(")))
				{
					Grammar.Header = ParseCall(Grammar.Name, NamePos);
				}
				if (!Expect(TEXT("{"), Grammar.bProfile ? TEXT("to open the profile") : TEXT("to open the grammar")))
				{
					while (!AtEnd() && !AtBlock())
					{
						Advance();
					}
					File.Grammars.Add(MoveTemp(Grammar));
					return;
				}
				ParseRules(Grammar, FString());
				Expect(TEXT("}"), Grammar.bProfile ? TEXT("to close the profile") : TEXT("to close the grammar"));
				File.Grammars.Add(MoveTemp(Grammar));
			}

			/** The rules, consts and groups of a grammar's block or of a group Group in it, up to its closing brace. */
			void ParseRules(FAstGrammar& Grammar, const FString& Group)
			{
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					if (IsWord(Peek(), TEXT("const")))
					{
						if (!Group.IsEmpty())
						{
							Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("a const belongs to the grammar, not to group %s: write it at the grammar's top"), *Group));
						}
						if (!ParseConst(Grammar))
						{
							Synchronize();
						}
					}
					else if (Peek().Kind == ETokenKind::Identifier && IsPunct(Peek(1), TEXT("{")) && !IsBodyKeyword(Peek().Text))
					{
						// A group: the rules in it are its symbols'.
						FString Name;
						FSourcePos NamePos;
						ExpectIdentifier(TEXT("the group's name"), Name, NamePos);
						Advance();
						const FString Inner = Group.IsEmpty() ? Name : Group + TEXT(".") + Name;
						ParseRules(Grammar, Inner);
						Expect(TEXT("}"), FString::Printf(TEXT("to close group %s"), *Inner));
					}
					else if (Peek().Kind == ETokenKind::Identifier)
					{
						if (!ParseRule(Grammar, Group))
						{
							Synchronize();
						}
					}
					else if (!Accept(TEXT(";")))
					{
						Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("expected a rule, a group or a const, found %s"), *Describe(Peek())));
						Synchronize();
					}
				}
			}

			bool ParseConst(FAstGrammar& Grammar)
			{
				Advance();
				FAstConst Const;
				if (!ExpectIdentifier(TEXT("the const's name"), Const.Name, Const.Pos) || !Expect(TEXT("="), TEXT("after the const's name")))
				{
					return false;
				}
				Const.Value = ParseExpr();
				if (Const.Value == INDEX_NONE)
				{
					return false;
				}
				Accept(TEXT(";"));
				Grammar.Consts.Add(MoveTemp(Const));
				return true;
			}

			bool ParseRule(FAstGrammar& Grammar, const FString& Group)
			{
				FAstRule Rule;
				Rule.Pos = Peek().Pos;
				Rule.Group = Group;
				Rule.Symbol = Group.IsEmpty() ? Advance().Text : Group + TEXT(".") + Advance().Text;

				if (Accept(TEXT("(")))
				{
					while (!IsPunct(Peek(), TEXT(")")))
					{
						FAstAttr Attr;
						if (!ExpectIdentifier(TEXT("an attribute such as Size or Scalable"), Attr.Name, Attr.Pos))
						{
							return false;
						}
						if (Accept(TEXT("=")))
						{
							if (IsWord(Peek(), TEXT("auto")))
							{
								Advance();
								Attr.bAuto = true;
							}
							else
							{
								Attr.Value = ParseExpr();
								if (Attr.Value == INDEX_NONE)
								{
									return false;
								}
							}
						}
						Rule.Attrs.Add(MoveTemp(Attr));
						if (!Accept(TEXT(",")))
						{
							break;
						}
					}
					if (!Expect(TEXT(")"), TEXT("to close the rule's attributes")))
					{
						return false;
					}
				}

				if (IsWord(Peek(), TEXT("when")))
				{
					Advance();
					Rule.Condition = ParseExpr();
					if (Rule.Condition == INDEX_NONE)
					{
						return false;
					}
				}

				if (!Expect(TEXT("->"), TEXT("after the rule's symbol")))
				{
					return false;
				}

				TArray<FAstRule> Cases;
				if (!ParseBody(Rule, /*bInCase=*/false, Cases))
				{
					return false;
				}
				if (Cases.IsEmpty())
				{
					Grammar.Rules.Add(MoveTemp(Rule));
				}
				else
				{
					Grammar.Rules.Append(MoveTemp(Cases));
				}
				return true;
			}

			/** Whether the body of a rule -- of a case, InCase -- ends here. */
			bool AtBodyEnd(const bool bInCase) const
			{
				return AtEnd() || IsPunct(Peek(), TEXT("}")) || IsWord(Peek(), TEXT("const")) || IsRuleStart(Cursor)
					|| (bInCase && (IsWord(Peek(), TEXT("case")) || IsWord(Peek(), TEXT("else"))));
			}

			/** Whether the expression draws -- a range, rand() or lognormal() -- anywhere in it. */
			bool Draws(const int32 Index) const
			{
				if (!Tree.Exprs.IsValidIndex(Index))
				{
					return false;
				}
				const FAstExpr& Expr = Tree.Exprs[Index];
				if (Expr.Kind == EAstExpr::Range)
				{
					return true;
				}
				if (Expr.Kind == EAstExpr::Call && Tree.Calls.IsValidIndex(Expr.Call))
				{
					const FAstCall& Call = Tree.Calls[Expr.Call];
					if (Call.Name == TEXT("rand") || Call.Name == TEXT("lognormal"))
					{
						return true;
					}
					for (const FAstArg& Arg : Call.Args)
					{
						if (Draws(Arg.Expr))
						{
							return true;
						}
					}
				}
				return Expr.Children.ContainsByPredicate([this](const int32 Child) { return Draws(Child); });
			}

			int32 Joined(const TCHAR* Op, const FSourcePos& Pos, const int32 Left, const int32 Right)
			{
				FAstExpr Expr;
				Expr.Kind = EAstExpr::Binary;
				Expr.Pos = Pos;
				Expr.Text = Op;
				Expr.Children = { Left, Right };
				return AddExpr(MoveTemp(Expr));
			}

			/**
			 * switch [(Subject)] { case [<|<=|>|>=|==|!=] Value: body ... else: body }, the cursor on switch: each case
			 * Rule's symbol, attributes -- on the first only -- condition and operators, its own condition and the
			 * operators and tail of its body after them, into OutCases in order.
			 */
			bool ParseSwitch(const FAstRule& Rule, TArray<FAstRule>& OutCases)
			{
				const FToken& Word = Advance();
				int32 Subject = INDEX_NONE;
				if (Accept(TEXT("(")))
				{
					Subject = ParseExpr();
					if (Subject == INDEX_NONE || !Expect(TEXT(")"), TEXT("to close the switch's subject")))
					{
						return false;
					}
					// Each case reads it again: what draws would draw anew for each.
					if (Draws(Subject))
					{
						Error(Word, Codes::NotConstant, TEXT("a switch's subject is read again for each case, and cannot draw: draw a weighted choice, { A: 1, B: 2 }, instead"));
					}
				}
				if (!Expect(TEXT("{"), TEXT("to open the switch's cases")))
				{
					return false;
				}
				bool bElse = false;
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					FAstRule Case;
					Case.Symbol = Rule.Symbol;
					Case.Group = Rule.Group;
					Case.Pos = Rule.Pos;
					if (OutCases.IsEmpty())
					{
						Case.Attrs = Rule.Attrs;
					}
					Case.Ops = Rule.Ops;
					const FToken& Head = Peek();
					if (bElse)
					{
						Error(Head, Codes::UnexpectedToken, TEXT("else is a switch's last case: nothing follows it but the switch's closing brace"));
						return false;
					}
					if (IsWord(Head, TEXT("case")))
					{
						Advance();
						int32 Condition = INDEX_NONE;
						if (Subject != INDEX_NONE)
						{
							const TCHAR* Op = TEXT("==");
							for (const TCHAR* Comparison : CaseComparisons)
							{
								if (IsPunct(Peek(), Comparison))
								{
									Op = Comparison;
									Advance();
									break;
								}
							}
							const int32 Value = ParseExpr();
							if (Value == INDEX_NONE)
							{
								return false;
							}
							Condition = Joined(Op, Head.Pos, Subject, Value);
						}
						else
						{
							Condition = ParseExpr();
							if (Condition == INDEX_NONE)
							{
								return false;
							}
						}
						Case.Condition = Rule.Condition == INDEX_NONE ? Condition : Joined(TEXT("&&"), Head.Pos, Rule.Condition, Condition);
					}
					else if (IsWord(Head, TEXT("else")))
					{
						Advance();
						bElse = true;
						Case.Condition = Rule.Condition;
					}
					else
					{
						Error(Head, Codes::Expected, FString::Printf(TEXT("expected case or else in the switch, found %s"), *Describe(Head)));
						return false;
					}
					if (!Expect(TEXT(":"), TEXT("after the case")))
					{
						return false;
					}
					TArray<FAstRule> Nested;
					if (!ParseBody(Case, /*bInCase=*/true, Nested))
					{
						return false;
					}
					if (!Nested.IsEmpty())
					{
						Error(Head, Codes::UnexpectedToken, TEXT("a case's body cannot be a switch: write its cases as the outer switch's, or name a symbol whose rule switches"));
						return false;
					}
					if (Case.Tail == EAstTail::None && Case.Ops.Num() == Rule.Ops.Num())
					{
						Error(Head, Codes::Expected, TEXT("a case needs a body: a successor, a tail, or nil"));
						return false;
					}
					OutCases.Add(MoveTemp(Case));
				}
				if (!Expect(TEXT("}"), TEXT("to close the switch")))
				{
					return false;
				}
				if (OutCases.IsEmpty())
				{
					Error(Word, Codes::Expected, TEXT("a switch needs a case"));
					return false;
				}
				return true;
			}

			/** The operators and the tail of Rule, up to where its body ends -- a case's, InCase; a switch's cases into
			 *  OutCases instead. */
			bool ParseBody(FAstRule& Rule, const bool bInCase, TArray<FAstRule>& OutCases)
			{
				while (!AtBodyEnd(bInCase))
				{
					const FToken& Token = Peek();
					if (Token.Kind == ETokenKind::Identifier)
					{
						if (IsWord(Token, TEXT("switch")))
						{
							if (!CheckNothingBefore(Rule, Token) || !ParseSwitch(Rule, OutCases))
							{
								return false;
							}
							if (!AtBodyEnd(bInCase))
							{
								Error(Peek(), Codes::NothingMayFollow, FString::Printf(TEXT("nothing may follow a switch, found %s"), *Describe(Peek())));
								return false;
							}
							return true;
						}
						if (IsWord(Token, TEXT("nil")))
						{
							if (!CheckNothingBefore(Rule, Token))
							{
								return false;
							}
							Rule.Tail = EAstTail::Nil;
							Rule.TailPos = Advance().Pos;
							continue;
						}
						if (IsIn(Token.Text, Operators))
						{
							if (!CheckNothingBefore(Rule, Token))
							{
								return false;
							}
							const int32 Call = ParseCall(Token.Text, Token.Pos, true);
							if (Call == INDEX_NONE)
							{
								return false;
							}
							Rule.Ops.Add(Call);
							continue;
						}
						if (IsIn(Token.Text, Tails))
						{
							if (!CheckNothingBefore(Rule, Token))
							{
								return false;
							}
							const FString Name = Token.Text;
							Rule.TailPos = Token.Pos;
							Rule.TailCall = ParseCall(Name, Token.Pos, true);
							if (Rule.TailCall == INDEX_NONE)
							{
								return false;
							}
							if (Name == TEXT("split"))
							{
								Rule.Tail = EAstTail::Split;
								if (Peek().Kind != ETokenKind::String)
								{
									Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected the fit string after split(...), found %s"), *Describe(Peek())));
									return false;
								}
								const FToken& Pattern = Advance();
								Rule.Pattern = Pattern.Text;
								Rule.PatternPos = Pattern.Pos;
								Rule.PatternOffsets = Pattern.SourceOffsets;
								Rule.PatternEndOffset = Pattern.EndOffset;
							}
							else if (Name == TEXT("comp"))
							{
								Rule.Tail = EAstTail::Comp;
								if (!ParseCompEntries(Rule))
								{
									return false;
								}
							}
							else if (Name == TEXT("scatter") || Name == TEXT("occupy") || Name == TEXT("lining"))
							{
								// The one symbol it strews, that grows on the ground held, or on each piece of a room's wall its holes leave,
								// qualified by its groups as a successor may be.
								const bool bScatter = Name == TEXT("scatter");
								const bool bLining = Name == TEXT("lining");
								Rule.Tail = bScatter ? EAstTail::Scatter : bLining ? EAstTail::Lining : EAstTail::Occupy;
								if (Peek().Kind != ETokenKind::Identifier || IsBodyKeyword(Peek().Text) || IsWord(Peek(), TEXT("nil")) || IsWord(Peek(), TEXT("const")))
								{
									Error(Peek(), Codes::Expected, bScatter ? FString::Printf(TEXT("expected the symbol to strew after scatter(...), found %s"), *Describe(Peek()))
										: bLining ? FString::Printf(TEXT("expected the symbol to line the wall with after lining(...), found %s"), *Describe(Peek()))
										: FString::Printf(TEXT("expected the symbol to grow on the ground held after occupy(...), found %s"), *Describe(Peek())));
									return false;
								}
								FAstItem& Strewn = Rule.Successors.AddDefaulted_GetRef();
								Strewn.Pos = Peek().Pos;
								Strewn.Name = Advance().Text;
								while (IsPunct(Peek(), TEXT(".")) && Peek(1).Kind == ETokenKind::Identifier)
								{
									Advance();
									Strewn.Name += TEXT(".") + Advance().Text;
								}
							}
							else
							{
								Rule.Tail = EAstTail::Terminal;
							}
							continue;
						}
						// A successor.
						if (Rule.Tail != EAstTail::None && Rule.Tail != EAstTail::Successors)
						{
							Error(Token, Codes::NothingMayFollow, FString::Printf(TEXT("nothing may follow the end of a rule, found %s"), *Describe(Token)));
							return false;
						}
						if (Rule.Tail == EAstTail::None)
						{
							Rule.Tail = EAstTail::Successors;
							Rule.TailPos = Token.Pos;
						}
						FAstItem& Successor = Rule.Successors.AddDefaulted_GetRef();
						Successor.Pos = Token.Pos;
						Successor.Name = Advance().Text;
						// A name qualified by its groups: L00.Cell.
						while (IsPunct(Peek(), TEXT(".")) && Peek(1).Kind == ETokenKind::Identifier)
						{
							Advance();
							Successor.Name += TEXT(".") + Advance().Text;
						}
						continue;
					}
					if (IsPunct(Token, TEXT("{")))
					{
						if (!CheckNothingBefore(Rule, Token))
						{
							return false;
						}
						Rule.Tail = EAstTail::Weighted;
						Rule.TailPos = Token.Pos;
						if (!ParseBraced(Rule.Successors, true))
						{
							return false;
						}
						continue;
					}
					Error(Token, Codes::UnexpectedToken, FString::Printf(TEXT("expected an operator, a successor or the next rule, found %s"), *Describe(Token)));
					return false;
				}
				return true;
			}

			/** Operators come first, then one tail; a tail ends the rule. */
			bool CheckNothingBefore(const FAstRule& Rule, const FToken& Token)
			{
				if (Rule.Tail == EAstTail::None)
				{
					return true;
				}
				Error(Token, Codes::NothingMayFollow, FString::Printf(TEXT("nothing may follow the end of a rule, found %s"), *Describe(Token)));
				return false;
			}

			bool ParseCompEntries(FAstRule& Rule)
			{
				if (!Expect(TEXT("{"), TEXT("after comp(...)")))
				{
					return false;
				}
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					if (Accept(TEXT(",")) || Accept(TEXT(";")))
					{
						continue;
					}
					FAstItem Entry;
					if (!ExpectIdentifier(TEXT("a face category"), Entry.Name, Entry.Pos) || !Expect(TEXT(":"), TEXT("after the face category")))
					{
						return false;
					}
					if (IsWord(Peek(), TEXT("nil")))
					{
						Entry.bNil = true;
						Advance();
					}
					else
					{
						FString Symbol;
						FSourcePos SymbolPos;
						if (!ExpectIdentifier(TEXT("a symbol or nil"), Symbol, SymbolPos))
						{
							return false;
						}
						// The symbol rides in a Name expression so the checker can point at it.
						FAstExpr Name;
						Name.Kind = EAstExpr::Name;
						Name.Pos = SymbolPos;
						Name.Text = Symbol;
						Entry.Value = AddExpr(MoveTemp(Name));
					}
					Rule.CompEntries.Add(MoveTemp(Entry));
				}
				return Expect(TEXT("}"), TEXT("to close comp's faces"));
			}
		};
	}

	const Text::FTextCodes& TextCodeTable()
	{
		static const Text::FTextCodes Table = []
		{
			Text::FTextCodes Out;
			Out.UnknownCharacter = Codes::UnknownCharacter;
			Out.UnterminatedString = Codes::UnterminatedString;
			Out.UnterminatedComment = Codes::UnterminatedComment;
			Out.BadNumber = Codes::BadNumber;
			Out.BadEscape = Codes::BadEscape;
			Out.Expected = Codes::Expected;
			Out.UnexpectedToken = Codes::UnexpectedToken;
			Out.UnknownName = Codes::UnknownName;
			Out.UnknownArgument = Codes::UnknownArgument;
			Out.MissingArgument = Codes::MissingArgument;
			Out.WrongArgument = Codes::WrongArgument;
			Out.DuplicateArgument = Codes::DuplicateArgument;
			Out.Dimension = Codes::Dimension;
			Out.NotHere = Codes::NotConstant;
			return Out;
		}();
		return Table;
	}

	bool IsBodyKeyword(const FStringView Word)
	{
		return IsIn(Word, Operators) || IsIn(Word, Tails) || IsIn(Word, SwitchWords) || Word.Equals(TEXT("nil"), ESearchCase::CaseSensitive);
	}

	FAstFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FAstFile File;
		FParser Parser(MoveTemp(Tokens), File, Diagnostics);
		Parser.Run();
		return File;
	}
}
