// Copyright DreamMoon. All Rights Reserved.

#include "Dct/DreamCityDctSyntax.h"

#include "DreamCityDctCodes.h"

// A statement's first two tokens say what it is: a name and '=' a property, a name and '(' a call, anything else a
// word opening a block or a declaration. Properties, declarations and calls end in ';'; blocks end at their '}'.

namespace DreamCity::Dct
{
	namespace Codes = DreamCity::DctCodes;

	namespace
	{
		class FParser : public Text::FTextParser
		{
		public:
			FParser(TArray<FToken>&& InTokens, FDctFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTextParser(MoveTemp(InTokens), TextCodeTable(), InFile, InDiagnostics)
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
						Error(Peek(), Codes::UnexpectedToken, TEXT("'}' closes nothing here"));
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
			FDctFile& File;

			int32 AddStatement(FDctStatement&& Statement)
			{
				return File.Statements.Add(MoveTemp(Statement));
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
				FDctImport& Import = File.Imports.AddDefaulted_GetRef();
				Import.Pos = Advance().Pos;
				if (Peek().Kind != ETokenKind::String)
				{
					Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected a package path after import, found %s"), *Describe(Peek())));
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
					Error(First, Codes::UnexpectedToken, FString::Printf(TEXT("expected a declaration or a property, found %s"), *Describe(First)));
					return INDEX_NONE;
				}

				FDctStatement Statement;
				Statement.Pos = First.Pos;
				const FToken& Second = Peek(1);
				if (IsPunct(Second, TEXT("=")))
				{
					Statement.Kind = EDctStatement::Property;
					Statement.Name = First.Text;
					Statement.NamePos = First.Pos;
					Advance();
					Advance();
					if (!ParseValue(Statement) || !Expect(TEXT(";"), FString::Printf(TEXT("after %s's value"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
					return AddStatement(MoveTemp(Statement));
				}
				if (IsPunct(Second, TEXT("(")))
				{
					Statement.Kind = EDctStatement::Call;
					Statement.Name = First.Text;
					Statement.NamePos = First.Pos;
					Statement.Call = ParseCall(First.Text, First.Pos, true);
					if (Statement.Call == INDEX_NONE || !Expect(TEXT(";"), FString::Printf(TEXT("after %s(...)"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
					return AddStatement(MoveTemp(Statement));
				}
				if (Second.Kind != ETokenKind::Identifier && !IsPunct(Second, TEXT("{")))
				{
					Advance();
					Error(Peek(), Codes::Expected, FString::Printf(TEXT("expected '=' after %s, found %s"), *First.Text, *Describe(Peek())));
					return INDEX_NONE;
				}

				Statement.Keyword = Advance().Text;
				if (Peek().Kind == ETokenKind::Identifier)
				{
					Statement.NamePos = Peek().Pos;
					Statement.Name = Advance().Text;
				}
				if (!Statement.Name.IsEmpty() && IsPunct(Peek(), TEXT("=")))
				{
					Statement.Kind = EDctStatement::Declaration;
					Advance();
					if (!ParseValue(Statement) || !Expect(TEXT(";"), FString::Printf(TEXT("after %s's value"), *Statement.Name)))
					{
						return INDEX_NONE;
					}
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

				Statement.Kind = EDctStatement::Block;
				const int32 Index = AddStatement(MoveTemp(Statement));
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					if (Accept(TEXT(";")))
					{
						continue;
					}
					if (IsWord(Peek(), TEXT("import")))
					{
						Error(Peek(), Codes::UnexpectedToken, TEXT("imports stand at the top of the file"));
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
				Expect(TEXT("}"), FString::Printf(TEXT("to close %s"), *Opened));
				return Index;
			}

			/** An expression or a braced set. */
			bool ParseValue(FDctStatement& Statement)
			{
				Statement.ValuePos = Peek().Pos;
				if (!IsPunct(Peek(), TEXT("{")))
				{
					Statement.Value = ParseExpr();
					return Statement.Value != INDEX_NONE;
				}
				Statement.bSet = true;
				Advance();
				while (!AtEnd() && !IsPunct(Peek(), TEXT("}")))
				{
					FDctItem Item;
					if (!ExpectIdentifier(TEXT("a name"), Item.Name, Item.Pos))
					{
						return false;
					}
					if (IsPunct(Peek(), TEXT("(")))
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
				return Expect(TEXT("}"), TEXT("to close the braces"));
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
			Out.NotHere = Codes::NotHere;
			return Out;
		}();
		return Table;
	}

	FDctFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		FDctFile File;
		FParser Parser(MoveTemp(Tokens), File, Diagnostics);
		Parser.Run();
		return File;
	}
}
