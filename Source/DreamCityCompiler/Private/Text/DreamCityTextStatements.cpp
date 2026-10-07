// Copyright DreamMoon. All Rights Reserved.

#include "Text/DreamCityTextStatements.h"

// A statement's first two tokens say what it is: a name and '=' a property, a name and '(' a call, anything else a
// word opening a block or a declaration. Properties, declarations and calls end in ';'; blocks end at their '}'.

namespace DreamCity::Text
{
	namespace
	{
		class FStatementParser : public FTextParser
		{
		public:
			FStatementParser(TArray<FToken>&& InTokens, const FTextCodes& InCodes, FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTextParser(MoveTemp(InTokens), InCodes, InFile, InDiagnostics)
				, File(InFile)
			{
			}

			void Run()
			{
				while (!AtEnd())
				{
					if (Accept(TEXT(";")))
					{
						continue;
					}
					if (IsWord(Peek(), TEXT("import")))
					{
						ParseImport();
						continue;
					}
					if (IsPunct(Peek(), TEXT("}")))
					{
						Error(Peek(), TextCodes.UnexpectedToken, TEXT("'}' closes nothing here"));
						Advance();
						continue;
					}
					const int32 Statement = ParseStatement();
					if (Statement == INDEX_NONE)
					{
						Synchronize();
						continue;
					}
					File.Top.Add(Statement);
				}
			}

		private:
			FStatementFile& File;

			int32 AddStatement(FStatement&& Statement)
			{
				return File.Statements.Add(MoveTemp(Statement));
			}

			/** The source offset just past the last token read. */
			int32 EndOfPrevious() const
			{
				return Tokens[FMath::Max(Cursor - 1, 0)].EndOffset;
			}

			/** After an error: skip the rest of the statement -- to its ';', past its braces, or to the '}' that closes the
			 *  block around it. */
			void Synchronize()
			{
				int32 Depth = 0;
				while (!AtEnd())
				{
					const FToken& Token = Peek();
					if (Depth == 0 && IsPunct(Token, TEXT(";")))
					{
						Advance();
						return;
					}
					if (Depth == 0 && IsPunct(Token, TEXT("}")))
					{
						return;
					}
					if (IsPunct(Token, TEXT("{")) || IsPunct(Token, TEXT("(")) || IsPunct(Token, TEXT("[")))
					{
						++Depth;
					}
					else if (IsPunct(Token, TEXT("}")) || IsPunct(Token, TEXT(")")) || IsPunct(Token, TEXT("]")))
					{
						--Depth;
						if (Depth == 0 && IsPunct(Token, TEXT("}")))
						{
							Advance();
							return;
						}
					}
					Advance();
				}
			}

			void ParseImport()
			{
				FStatementImport& Import = File.Imports.AddDefaulted_GetRef();
				Import.Pos = Advance().Pos;
				if (Peek().Kind != ETokenKind::String)
				{
					Error(Peek(), TextCodes.Expected, FString::Printf(TEXT("expected a package path after import, found %s"), *Describe(Peek())));
					Synchronize();
					return;
				}
				Import.Path = Advance().Text;
				Expect(TEXT(";"), TEXT("after the import"));
			}

			/** One statement; INDEX_NONE, reported, if it could not be read. */
			int32 ParseStatement()
			{
				const FToken& First = Peek();
				if (First.Kind != ETokenKind::Identifier)
				{
					Error(First, TextCodes.UnexpectedToken, FString::Printf(TEXT("expected a declaration or a property, found %s"), *Describe(First)));
					return INDEX_NONE;
				}

				FStatement Statement;
				Statement.Pos = First.Pos;
				Statement.Begin = First.Offset;
				const FToken& Second = Peek(1);
				if (IsPunct(Second, TEXT("=")))
				{
					Statement.Kind = EStatement::Property;
					Statement.Name = First.Text;
					Statement.NamePos = First.Pos;
					Advance();
					Advance();
					if (!ParseValue(Statement) || !Expect(TEXT(";"), FString::Printf(TEXT("after %s's value"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
					Statement.End = EndOfPrevious();
					return AddStatement(MoveTemp(Statement));
				}
				if (IsPunct(Second, TEXT("(")))
				{
					Statement.Kind = EStatement::Call;
					Statement.Name = First.Text;
					Statement.NamePos = First.Pos;
					Statement.Call = ParseCall(First.Text, First.Pos, true);
					if (Statement.Call == INDEX_NONE || !Expect(TEXT(";"), FString::Printf(TEXT("after %s(...)"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
					Statement.End = EndOfPrevious();
					return AddStatement(MoveTemp(Statement));
				}
				if (Second.Kind != ETokenKind::Identifier && Second.Kind != ETokenKind::String && !IsPunct(Second, TEXT("{")))
				{
					Advance();
					Error(Peek(), TextCodes.Expected, FString::Printf(TEXT("expected '=' after %s, found %s"), *First.Text, *Describe(Peek())));
					return INDEX_NONE;
				}

				Statement.Keyword = Advance().Text;
				if (Peek().Kind == ETokenKind::Identifier || (Peek().Kind == ETokenKind::String && !IsPunct(Peek(1), TEXT("="))))
				{
					Statement.bQuotedName = Peek().Kind == ETokenKind::String;
					Statement.NamePos = Peek().Pos;
					Statement.Name = Advance().Text;
				}
				if (!Statement.Name.IsEmpty() && IsPunct(Peek(), TEXT("=")))
				{
					Statement.Kind = EStatement::Declaration;
					Advance();
					if (!ParseValue(Statement) || !Expect(TEXT(";"), FString::Printf(TEXT("after %s's value"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
					Statement.End = EndOfPrevious();
					return AddStatement(MoveTemp(Statement));
				}
				if (IsPunct(Peek(), TEXT("(")))
				{
					const FString& Called = Statement.Name.IsEmpty() ? Statement.Keyword : Statement.Name;
					Statement.Call = ParseCall(Called, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos);
					if (Statement.Call == INDEX_NONE)
					{
						return INDEX_NONE;
					}
				}
				const FString Opened = Statement.Name.IsEmpty() ? Statement.Keyword : FString::Printf(TEXT("%s %s"), *Statement.Keyword, *Statement.Name);
				if (!Expect(TEXT("{"), FString::Printf(TEXT("to open %s"), *Opened)))
				{
					return INDEX_NONE;
				}

				Statement.Kind = EStatement::Block;
				Statement.OpenBrace = Tokens[Cursor - 1].Offset;
				const int32 Index = AddStatement(MoveTemp(Statement));
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					if (Accept(TEXT(";")))
					{
						continue;
					}
					if (IsWord(Peek(), TEXT("import")))
					{
						Error(Peek(), TextCodes.UnexpectedToken, TEXT("imports stand at the top of the file"));
						Synchronize();
						continue;
					}
					const int32 Child = ParseStatement();
					if (Child == INDEX_NONE)
					{
						Synchronize();
						continue;
					}
					File.Statements[Index].Children.Add(Child);
				}
				if (IsPunct(Peek(), TEXT("}")))
				{
					File.Statements[Index].CloseBrace = Peek().Offset;
				}
				Expect(TEXT("}"), FString::Printf(TEXT("to close %s"), *Opened));
				File.Statements[Index].End = EndOfPrevious();
				return Index;
			}

			/** An expression or a braced set. */
			bool ParseValue(FStatement& Statement)
			{
				Statement.ValuePos = Peek().Pos;
				Statement.ValueBegin = Peek().Offset;
				if (!IsPunct(Peek(), TEXT("{")))
				{
					Statement.Value = ParseExpr();
					Statement.ValueEnd = EndOfPrevious();
					return Statement.Value != INDEX_NONE;
				}
				Statement.bSet = true;
				Advance();
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					FSetItem Item;
					Item.Offset = Peek().Offset;
					if (Peek().Kind == ETokenKind::String)
					{
						Item.bQuoted = true;
						Item.Pos = Peek().Pos;
						Item.Name = Advance().Text;
					}
					else if (!ExpectIdentifier(TEXT("a name"), Item.Name, Item.Pos))
					{
						return false;
					}
					if (!Item.bQuoted && IsPunct(Peek(), TEXT("(")))
					{
						Item.Args = ParseCall(Item.Name, Item.Pos);
						if (Item.Args == INDEX_NONE)
						{
							return false;
						}
					}
					if (Accept(TEXT(":")))
					{
						Item.Value = ParseExpr();
						if (Item.Value == INDEX_NONE)
						{
							return false;
						}
						if (IsPunct(Peek(), TEXT("(")))
						{
							Item.ValueArgs = ParseCall(Item.Name, Peek().Pos);
							if (Item.ValueArgs == INDEX_NONE)
							{
								return false;
							}
						}
					}
					Statement.Items.Add(MoveTemp(Item));
					if (!Accept(TEXT(",")))
					{
						break;
					}
				}
				const bool bClosed = Expect(TEXT("}"), TEXT("to close the braces"));
				Statement.ValueEnd = EndOfPrevious();
				return bClosed;
			}
		};
	}

	FStatementFile ParseStatements(TArray<FToken> Tokens, const FTextCodes& Codes, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FStatementFile File;
		FStatementParser Parser(MoveTemp(Tokens), Codes, File, Diagnostics);
		Parser.Run();
		return File;
	}
}
