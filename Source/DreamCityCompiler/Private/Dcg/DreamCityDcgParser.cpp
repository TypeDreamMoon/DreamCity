// Copyright DreamMoon. All Rights Reserved.

#include "Dcg/DreamCityDcgSyntax.h"

// Rules have no terminator: a rule's body runs until the next thing that can only start a rule -- a symbol
// followed by "->", by "when" or by its attribute list -- or a const, or the grammar's closing brace. Inside a body a
// lower-case keyword starts an operator, a tail or a terminal, and any other name is a successor.

namespace DreamCity::Dcg
{
	namespace Codes = DreamCity::GrammarCodes;

	namespace
	{
		const TCHAR* const Operators[] = { TEXT("setback"), TEXT("extrude"), TEXT("offset"), TEXT("translate"), TEXT("size"), TEXT("taper"), TEXT("rotate"), TEXT("roof") };
		const TCHAR* const Tails[] = { TEXT("split"), TEXT("comp"), TEXT("mesh"), TEXT("poly"), TEXT("geoscript") };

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

		class FParser
		{
		public:
			FParser(TArray<FToken>&& InTokens, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: Tokens(MoveTemp(InTokens))
				, Diagnostics(InDiagnostics)
			{
			}

			FAstFile Run()
			{
				while (!AtEnd())
				{
					if (IsWord(Peek(), TEXT("import")))
					{
						ParseImport();
					}
					else if (IsWord(Peek(), TEXT("grammar")))
					{
						ParseGrammar();
					}
					else
					{
						Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("expected 'grammar' or 'import', found %s"), *Describe(Peek())));
						Advance();
						while (!AtEnd() && !IsWord(Peek(), TEXT("grammar")) && !IsWord(Peek(), TEXT("import")))
						{
							Advance();
						}
					}
				}
				return MoveTemp(File);
			}

		private:
			TArray<FToken> Tokens;
			TArray<FDreamCityDiagnostic>& Diagnostics;
			FAstFile File;
			int32 Cursor = 0;

			// -------------------------------------------------------------- tokens

			const FToken& Peek(const int32 Ahead = 0) const
			{
				return Tokens[FMath::Min(Cursor + Ahead, Tokens.Num() - 1)];
			}

			const FToken& Advance()
			{
				const int32 Current = Cursor;
				if (Cursor < Tokens.Num() - 1)
				{
					++Cursor;
				}
				return Tokens[Current];
			}

			bool AtEnd() const
			{
				return Peek().Kind == ETokenKind::End;
			}

			static bool IsPunct(const FToken& Token, const TCHAR* Punct)
			{
				return Token.Kind == ETokenKind::Punct && Token.Text.Equals(Punct, ESearchCase::CaseSensitive);
			}

			static bool IsWord(const FToken& Token, const TCHAR* Word)
			{
				return Token.Kind == ETokenKind::Identifier && Token.Text.Equals(Word, ESearchCase::CaseSensitive);
			}

			bool Accept(const TCHAR* Punct)
			{
				if (IsPunct(Peek(), Punct))
				{
					Advance();
					return true;
				}
				return false;
			}

			bool Expect(const TCHAR* Punct, const FString& Context)
			{
				if (Accept(Punct))
				{
					return true;
				}
				Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected '%s' %s, found %s"), Punct, *Context, *Describe(Peek())));
				return false;
			}

			bool ExpectIdentifier(const TCHAR* What, FString& OutName, FSourcePos& OutPos)
			{
				if (Peek().Kind != ETokenKind::Identifier)
				{
					Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected %s, found %s"), What, *Describe(Peek())));
					return false;
				}
				OutPos = Peek().Pos;
				OutName = Advance().Text;
				return true;
			}

			void Error(const FToken& At, const TCHAR* Code, const FString& Message)
			{
				AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Error, At.Pos, Message);
			}

			static FString Describe(const FToken& Token)
			{
				switch (Token.Kind)
				{
				case ETokenKind::End:
					return TEXT("the end of the file");
				case ETokenKind::String:
					return TEXT("a string");
				default:
					return FString::Printf(TEXT("'%s'"), *Token.Text);
				}
			}

			bool IsRuleStart(const int32 Index) const
			{
				const FToken& Token = Peek(Index - Cursor);
				if (Token.Kind != ETokenKind::Identifier || IsBodyKeyword(Token.Text) || IsWord(Token, TEXT("const")) || IsWord(Token, TEXT("nil")))
				{
					return false;
				}
				const FToken& Next = Peek(Index - Cursor + 1);
				return IsPunct(Next, TEXT("->")) || IsWord(Next, TEXT("when")) || IsPunct(Next, TEXT("("));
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

			int32 AddExpr(FAstExpr&& Expr)
			{
				return File.Exprs.Add(MoveTemp(Expr));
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
				Grammar.Pos = Advance().Pos;
				FSourcePos NamePos;
				if (!ExpectIdentifier(TEXT("the grammar's name"), Grammar.Name, NamePos))
				{
					while (!AtEnd() && !IsWord(Peek(), TEXT("grammar")))
					{
						Advance();
					}
					return;
				}
				if (IsPunct(Peek(), TEXT("(")))
				{
					Grammar.Header = ParseCall(Grammar.Name, NamePos);
				}
				if (!Expect(TEXT("{"), TEXT("to open the grammar")))
				{
					while (!AtEnd() && !IsWord(Peek(), TEXT("grammar")))
					{
						Advance();
					}
					File.Grammars.Add(MoveTemp(Grammar));
					return;
				}
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					if (IsWord(Peek(), TEXT("const")))
					{
						if (!ParseConst(Grammar))
						{
							Synchronize();
						}
					}
					else if (Peek().Kind == ETokenKind::Identifier)
					{
						if (!ParseRule(Grammar))
						{
							Synchronize();
						}
					}
					else if (!Accept(TEXT(";")))
					{
						Error(Peek(), Codes::UnexpectedToken, FString::Printf(TEXT("expected a rule or a const, found %s"), *Describe(Peek())));
						Synchronize();
					}
				}
				Expect(TEXT("}"), TEXT("to close the grammar"));
				File.Grammars.Add(MoveTemp(Grammar));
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

			bool ParseRule(FAstGrammar& Grammar)
			{
				FAstRule Rule;
				Rule.Pos = Peek().Pos;
				Rule.Symbol = Advance().Text;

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

			/** { Name, Name } or { Name: value, ... }; nil may stand for a name where bAllowNil. */
			bool ParseBraced(TArray<FAstItem>& Items, const bool bAllowNil)
			{
				Advance();
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					FAstItem Item;
					Item.Pos = Peek().Pos;
					if (bAllowNil && IsWord(Peek(), TEXT("nil")))
					{
						Item.bNil = true;
						Item.Name = Advance().Text;
					}
					else if (!ExpectIdentifier(TEXT("a name"), Item.Name, Item.Pos))
					{
						return false;
					}
					if (Accept(TEXT(":")))
					{
						Item.Value = ParseExpr();
						if (Item.Value == INDEX_NONE)
						{
							return false;
						}
					}
					Items.Add(MoveTemp(Item));
					if (!Accept(TEXT(",")))
					{
						break;
					}
				}
				return Expect(TEXT("}"), TEXT("to close the braces"));
			}

			/** name ( [Name =] value, ... ). The cursor is on the name, or on the '(' when bAtName is false. */
			int32 ParseCall(const FString& Name, const FSourcePos& Pos, const bool bAtName = false)
			{
				if (bAtName)
				{
					Advance();
				}
				FAstCall Call;
				Call.Name = Name;
				Call.Pos = Pos;
				if (!Expect(TEXT("("), FString::Printf(TEXT("after %s"), *Name)))
				{
					return INDEX_NONE;
				}
				while (!IsPunct(Peek(), TEXT(")")))
				{
					FAstArg Arg;
					Arg.Pos = Peek().Pos;
					if (Peek().Kind == ETokenKind::Identifier && IsPunct(Peek(1), TEXT("=")))
					{
						Arg.Name = Advance().Text;
						Advance();
					}
					if (IsPunct(Peek(), TEXT("{")))
					{
						Arg.bBraced = true;
						if (!ParseBraced(Arg.Items, false))
						{
							return INDEX_NONE;
						}
					}
					else
					{
						Arg.Expr = ParseExpr();
						if (Arg.Expr == INDEX_NONE)
						{
							return INDEX_NONE;
						}
					}
					Call.Args.Add(MoveTemp(Arg));
					if (!Accept(TEXT(",")))
					{
						break;
					}
				}
				if (!Expect(TEXT(")"), FString::Printf(TEXT("to close %s(...)"), *Name)))
				{
					return INDEX_NONE;
				}
				return File.Calls.Add(MoveTemp(Call));
			}

			// -------------------------------------------------------------- expressions

			int32 ParseExpr()
			{
				return ParseTernary();
			}

			int32 Binary(const FString& Op, const FSourcePos& Pos, const int32 Left, const int32 Right)
			{
				if (Left == INDEX_NONE || Right == INDEX_NONE)
				{
					return INDEX_NONE;
				}
				FAstExpr Expr;
				Expr.Kind = EAstExpr::Binary;
				Expr.Pos = Pos;
				Expr.Text = Op;
				Expr.Children = { Left, Right };
				return AddExpr(MoveTemp(Expr));
			}

			int32 ParseTernary()
			{
				const int32 Condition = ParseOr();
				if (Condition == INDEX_NONE || !IsPunct(Peek(), TEXT("?")))
				{
					return Condition;
				}
				const FSourcePos Pos = Advance().Pos;
				const int32 Then = ParseExpr();
				if (Then == INDEX_NONE || !Expect(TEXT(":"), TEXT("in a ? : conditional")))
				{
					return INDEX_NONE;
				}
				const int32 Else = ParseExpr();
				if (Else == INDEX_NONE)
				{
					return INDEX_NONE;
				}
				FAstExpr Expr;
				Expr.Kind = EAstExpr::Ternary;
				Expr.Pos = Pos;
				Expr.Children = { Condition, Then, Else };
				return AddExpr(MoveTemp(Expr));
			}

			template <typename NextFn>
			int32 ParseLeftAssociative(NextFn&& Next, const std::initializer_list<const TCHAR*> Ops)
			{
				int32 Left = Next();
				for (;;)
				{
					if (Left == INDEX_NONE)
					{
						return INDEX_NONE;
					}
					const TCHAR* Matched = nullptr;
					for (const TCHAR* Op : Ops)
					{
						if (IsPunct(Peek(), Op))
						{
							Matched = Op;
							break;
						}
					}
					if (!Matched)
					{
						return Left;
					}
					const FSourcePos Pos = Advance().Pos;
					Left = Binary(Matched, Pos, Left, Next());
				}
			}

			int32 ParseOr()
			{
				return ParseLeftAssociative([this]() { return ParseAnd(); }, { TEXT("||") });
			}

			int32 ParseAnd()
			{
				return ParseLeftAssociative([this]() { return ParseEquality(); }, { TEXT("&&") });
			}

			int32 ParseEquality()
			{
				return ParseLeftAssociative([this]() { return ParseRelational(); }, { TEXT("=="), TEXT("!=") });
			}

			int32 ParseRelational()
			{
				return ParseLeftAssociative([this]() { return ParseRange(); }, { TEXT("<="), TEXT(">="), TEXT("<"), TEXT(">") });
			}

			int32 ParseRange()
			{
				const int32 Low = ParseAdditive();
				if (Low == INDEX_NONE || !IsPunct(Peek(), TEXT("..")))
				{
					return Low;
				}
				const FSourcePos Pos = Advance().Pos;
				const int32 High = ParseAdditive();
				if (High == INDEX_NONE)
				{
					return INDEX_NONE;
				}
				FAstExpr Expr;
				Expr.Kind = EAstExpr::Range;
				Expr.Pos = Pos;
				Expr.Children = { Low, High };
				if (Accept(TEXT("~")))
				{
					if (IsWord(Peek(), TEXT("uniform")))
					{
						Advance();
					}
					else if (IsWord(Peek(), TEXT("skew")))
					{
						Advance();
						if (!Expect(TEXT("("), TEXT("after skew")))
						{
							return INDEX_NONE;
						}
						const int32 Skew = ParseExpr();
						if (Skew == INDEX_NONE || !Expect(TEXT(")"), TEXT("to close skew(...)")))
						{
							return INDEX_NONE;
						}
						Expr.Children.Add(Skew);
					}
					else
					{
						Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected uniform or skew(k) after '~', found %s"), *Describe(Peek())));
						return INDEX_NONE;
					}
				}
				return AddExpr(MoveTemp(Expr));
			}

			int32 ParseAdditive()
			{
				return ParseLeftAssociative([this]() { return ParseTerm(); }, { TEXT("+"), TEXT("-") });
			}

			int32 ParseTerm()
			{
				return ParseLeftAssociative([this]() { return ParseUnary(); }, { TEXT("*"), TEXT("/") });
			}

			int32 ParseUnary()
			{
				if (IsPunct(Peek(), TEXT("-")) || IsPunct(Peek(), TEXT("!")))
				{
					const FToken& Op = Advance();
					FAstExpr Expr;
					Expr.Kind = EAstExpr::Unary;
					Expr.Pos = Op.Pos;
					Expr.Text = Op.Text;
					const int32 Operand = ParseUnary();
					if (Operand == INDEX_NONE)
					{
						return INDEX_NONE;
					}
					Expr.Children = { Operand };
					return AddExpr(MoveTemp(Expr));
				}
				return ParsePostfix();
			}

			int32 ParsePostfix()
			{
				int32 Base = ParsePrimary();
				while (Base != INDEX_NONE && IsPunct(Peek(), TEXT(".")))
				{
					Advance();
					FAstExpr Expr;
					Expr.Kind = EAstExpr::Member;
					FSourcePos Pos;
					if (!ExpectIdentifier(TEXT("a member name after '.'"), Expr.Text, Pos))
					{
						return INDEX_NONE;
					}
					Expr.Pos = File.Exprs[Base].Pos;
					Expr.Children = { Base };
					Base = AddExpr(MoveTemp(Expr));
				}
				return Base;
			}

			int32 ParsePrimary()
			{
				const FToken& Token = Peek();
				FAstExpr Expr;
				Expr.Pos = Token.Pos;
				switch (Token.Kind)
				{
				case ETokenKind::Number:
					Expr.Kind = EAstExpr::Number;
					Expr.Number = Token.Number;
					Expr.Unit = Token.Unit;
					Expr.Text = Token.Text;
					Advance();
					return AddExpr(MoveTemp(Expr));
				case ETokenKind::String:
					Expr.Kind = EAstExpr::String;
					Expr.Text = Token.Text;
					Advance();
					return AddExpr(MoveTemp(Expr));
				case ETokenKind::Identifier:
					if (IsWord(Token, TEXT("true")) || IsWord(Token, TEXT("false")))
					{
						Expr.Kind = EAstExpr::Bool;
						Expr.bBool = IsWord(Token, TEXT("true"));
						Advance();
						return AddExpr(MoveTemp(Expr));
					}
					if (IsPunct(Peek(1), TEXT("(")))
					{
						const FString Name = Token.Text;
						Expr.Kind = EAstExpr::Call;
						Expr.Text = Name;
						Expr.Call = ParseCall(Name, Token.Pos, true);
						if (Expr.Call == INDEX_NONE)
						{
							return INDEX_NONE;
						}
						return AddExpr(MoveTemp(Expr));
					}
					Expr.Kind = EAstExpr::Name;
					Expr.Text = Token.Text;
					Advance();
					return AddExpr(MoveTemp(Expr));
				case ETokenKind::Punct:
					if (IsPunct(Token, TEXT("(")))
					{
						Advance();
						const int32 First = ParseExpr();
						if (First == INDEX_NONE)
						{
							return INDEX_NONE;
						}
						if (!IsPunct(Peek(), TEXT(",")))
						{
							return Expect(TEXT(")"), TEXT("to close the parenthesis")) ? First : INDEX_NONE;
						}
						Expr.Kind = EAstExpr::Tuple;
						Expr.Children.Add(First);
						while (Accept(TEXT(",")))
						{
							const int32 Item = ParseExpr();
							if (Item == INDEX_NONE)
							{
								return INDEX_NONE;
							}
							Expr.Children.Add(Item);
						}
						if (!Expect(TEXT(")"), TEXT("to close the tuple")))
						{
							return INDEX_NONE;
						}
						return AddExpr(MoveTemp(Expr));
					}
					break;
				default:
					break;
				}
				Error(Token, Codes::Expected, FString::Printf(TEXT("expected a value, found %s"), *Describe(Token)));
				return INDEX_NONE;
			}
		};
	}

	bool IsBodyKeyword(const FStringView Word)
	{
		return IsIn(Word, Operators) || IsIn(Word, Tails) || Word.Equals(TEXT("nil"), ESearchCase::CaseSensitive);
	}

	FAstFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FParser Parser(MoveTemp(Tokens), Diagnostics);
		return Parser.Run();
	}
}
