// Copyright DreamMoon. All Rights Reserved.

#include "Dcg/DreamCityDcgSyntax.h"

// Rules have no terminator: a rule's body runs until the next thing that can only start a rule -- a symbol
// followed by "->", by "when", by its attribute list or by the "{" of a group -- or a const, or the closing brace of the
// grammar or the group. Inside a body a lower-case keyword starts an operator, a tail or a terminal, and any other name
// is a successor. A street profile is written as a grammar is, under the word profile.
//
// A group, Name { rules }, qualifies the symbols of the rules in it -- L00 { Cell -> ... } is a rule of L00.Cell -- and a
// rule remembers the group it was written in, for the checker to look names up in.

namespace DreamCity::Dcg
{
	namespace Codes = DreamCity::GrammarCodes;

	namespace
	{
		const TCHAR* const Operators[] = { TEXT("setback"), TEXT("extrude"), TEXT("offset"), TEXT("translate"), TEXT("size"), TEXT("taper"), TEXT("rotate"), TEXT("roof") };
		const TCHAR* const Tails[] = { TEXT("split"), TEXT("comp"), TEXT("mesh"), TEXT("poly"), TEXT("point"), TEXT("geoscript") };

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
					else if (AtBlock())
					{
						ParseGrammar();
					}
					else
					{
						Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("expected 'grammar', 'profile' or 'import', found %s"), *Describe(Peek())));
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

			/** At the word that starts a grammar or a profile. */
			bool AtBlock() const
			{
				return IsWord(Peek(), TEXT("grammar")) || IsWord(Peek(), TEXT("profile"));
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

				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")) && !IsWord(Peek(), TEXT("const")))
				{
					const FToken& Token = Peek();
					if (Token.Kind == ETokenKind::Identifier)
					{
						if (IsRuleStart(Cursor))
						{
							break;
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
				Grammar.Rules.Add(MoveTemp(Rule));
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
		return IsIn(Word, Operators) || IsIn(Word, Tails) || Word.Equals(TEXT("nil"), ESearchCase::CaseSensitive);
	}

	FAstFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FAstFile File;
		FParser Parser(MoveTemp(Tokens), File, Diagnostics);
		Parser.Run();
		return File;
	}
}
