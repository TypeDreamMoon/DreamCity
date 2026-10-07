// Copyright DreamMoon. All Rights Reserved.

#include "Text/DreamCityTextSyntax.h"

namespace DreamCity::Text
{
	FTextParser::FTextParser(TArray<FToken>&& InTokens, const FTextCodes& InCodes, FAstExprs& InAst, TArray<FDreamCityDiagnostic>& InDiagnostics)
		: Tokens(MoveTemp(InTokens))
		, TextCodes(InCodes)
		, Tree(InAst)
		, Diagnostics(InDiagnostics)
	{
	}

	// ------------------------------------------------------------------ tokens

	const FToken& FTextParser::Peek(const int32 Ahead) const
	{
		return Tokens[FMath::Min(Cursor + Ahead, Tokens.Num() - 1)];
	}

	const FToken& FTextParser::Advance()
	{
		const int32 Current = Cursor;
		if (Cursor < Tokens.Num() - 1)
		{
			++Cursor;
		}
		return Tokens[Current];
	}

	bool FTextParser::AtEnd() const
	{
		return Peek().Kind == ETokenKind::End;
	}

	bool FTextParser::IsPunct(const FToken& Token, const TCHAR* Punct)
	{
		return Token.Kind == ETokenKind::Punct && Token.Text.Equals(Punct, ESearchCase::CaseSensitive);
	}

	bool FTextParser::IsWord(const FToken& Token, const TCHAR* Word)
	{
		return Token.Kind == ETokenKind::Identifier && Token.Text.Equals(Word, ESearchCase::CaseSensitive);
	}

	bool FTextParser::Accept(const TCHAR* Punct)
	{
		if (IsPunct(Peek(), Punct))
		{
			Advance();
			return true;
		}
		return false;
	}

	bool FTextParser::Expect(const TCHAR* Punct, const FString& Context)
	{
		if (Accept(Punct))
		{
			return true;
		}
		Error(Peek(), TextCodes.Expected, FString::Printf(TEXT("expected '%s' %s, found %s"), Punct, *Context, *Describe(Peek())));
		return false;
	}

	bool FTextParser::ExpectIdentifier(const TCHAR* What, FString& OutName, FSourcePos& OutPos)
	{
		if (Peek().Kind != ETokenKind::Identifier)
		{
			Error(Peek(), TextCodes.Expected, FString::Printf(TEXT("expected %s, found %s"), What, *Describe(Peek())));
			return false;
		}
		OutPos = Peek().Pos;
		OutName = Advance().Text;
		return true;
	}

	void FTextParser::Error(const FToken& At, const TCHAR* Code, const FString& Message)
	{
		AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Error, At.Pos, Message);
	}

	FString FTextParser::Describe(const FToken& Token)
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

	int32 FTextParser::AddExpr(FAstExpr&& Expr)
	{
		return Tree.Exprs.Add(MoveTemp(Expr));
	}

	// ------------------------------------------------------------------ calls and braces

	bool FTextParser::ParseBraced(TArray<FAstItem>& Items, const bool bAllowNil)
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

	int32 FTextParser::ParseCall(const FString& Name, const FSourcePos& Pos, const bool bAtName)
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
		return Tree.Calls.Add(MoveTemp(Call));
	}

	// ------------------------------------------------------------------ expressions

	int32 FTextParser::ParseExpr()
	{
		return ParseTernary();
	}

	int32 FTextParser::Binary(const FString& Op, const FSourcePos& Pos, const int32 Left, const int32 Right)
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

	int32 FTextParser::ParseTernary()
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
	int32 FTextParser::ParseLeftAssociative(NextFn&& Next, const std::initializer_list<const TCHAR*> Ops)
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

	int32 FTextParser::ParseOr()
	{
		return ParseLeftAssociative([this]() { return ParseAnd(); }, { TEXT("||") });
	}

	int32 FTextParser::ParseAnd()
	{
		return ParseLeftAssociative([this]() { return ParseEquality(); }, { TEXT("&&") });
	}

	int32 FTextParser::ParseEquality()
	{
		return ParseLeftAssociative([this]() { return ParseRelational(); }, { TEXT("=="), TEXT("!=") });
	}

	int32 FTextParser::ParseRelational()
	{
		return ParseLeftAssociative([this]() { return ParseRange(); }, { TEXT("<="), TEXT(">="), TEXT("<"), TEXT(">") });
	}

	int32 FTextParser::ParseRange()
	{
		const int32 Low = ParseAdditive();
		// a +/- b, written with the plus-minus sign, is the range a - b .. a + b.
		if (Low != INDEX_NONE && IsPunct(Peek(), TEXT("\x00B1")))
		{
			const FSourcePos Pos = Advance().Pos;
			const int32 Spread = ParseAdditive();
			if (Spread == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			FAstExpr Expr;
			Expr.Kind = EAstExpr::Range;
			Expr.Pos = Pos;
			Expr.Children = { Binary(TEXT("-"), Pos, Low, Spread), Binary(TEXT("+"), Pos, Low, Spread) };
			return AddExpr(MoveTemp(Expr));
		}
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
				Error(Peek(), TextCodes.Expected, FString::Printf(TEXT("expected uniform or skew(k) after '~', found %s"), *Describe(Peek())));
				return INDEX_NONE;
			}
		}
		return AddExpr(MoveTemp(Expr));
	}

	int32 FTextParser::ParseAdditive()
	{
		return ParseLeftAssociative([this]() { return ParseTerm(); }, { TEXT("+"), TEXT("-") });
	}

	int32 FTextParser::ParseTerm()
	{
		return ParseLeftAssociative([this]() { return ParseUnary(); }, { TEXT("*"), TEXT("/") });
	}

	int32 FTextParser::ParseUnary()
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

	int32 FTextParser::ParsePostfix()
	{
		int32 Base = ParsePrimary();
		while (Base != INDEX_NONE && IsPunct(Peek(), TEXT(".")))
		{
			Advance();
			FAstExpr Expr;
			Expr.Kind = EAstExpr::Member;
			Expr.MemberOffset = Peek().Offset;
			FSourcePos Pos;
			if (!ExpectIdentifier(TEXT("a member name after '.'"), Expr.Text, Pos))
			{
				return INDEX_NONE;
			}
			Expr.Pos = Tree.Exprs[Base].Pos;
			Expr.Children = { Base };
			Base = AddExpr(MoveTemp(Expr));
		}
		return Base;
	}

	int32 FTextParser::ParsePrimary()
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
		Error(Token, TextCodes.Expected, FString::Printf(TEXT("expected a value, found %s"), *Describe(Token)));
		return INDEX_NONE;
	}
}
