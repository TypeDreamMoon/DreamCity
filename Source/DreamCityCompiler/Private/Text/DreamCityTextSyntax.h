// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

// What the text sources share. .dct and .dcg are lexed alike and write values alike: numbers with units, ranges,
// tuples, strings, calls with named arguments, expressions. The lexer turns text into tokens and FTextParser reads
// values from them; each front end's parser derives from it to read its own declarations. The shared passes report
// under the codes of the language they are reading.

namespace DreamCity::Text
{
	/** The codes a language reports the shared passes' problems under. */
	struct FTextCodes
	{
		// Lexing and parsing.
		const TCHAR* UnknownCharacter = nullptr;
		const TCHAR* UnterminatedString = nullptr;
		const TCHAR* UnterminatedComment = nullptr;
		const TCHAR* BadNumber = nullptr;
		const TCHAR* BadEscape = nullptr;
		const TCHAR* Expected = nullptr;
		const TCHAR* UnexpectedToken = nullptr;

		// Meaning.
		const TCHAR* UnknownName = nullptr;
		const TCHAR* UnknownArgument = nullptr;
		const TCHAR* MissingArgument = nullptr;
		const TCHAR* WrongArgument = nullptr;
		const TCHAR* DuplicateArgument = nullptr;
		const TCHAR* Dimension = nullptr;
		/** A name that exists but may not be read where it stands, such as lot.* in a const. */
		const TCHAR* NotHere = nullptr;
	};

	struct FSourcePos
	{
		int32 Line = 0;
		int32 Column = 0;
	};

	/** Offsets to lines and columns, both 1-based. */
	class FLineTable
	{
	public:
		explicit FLineTable(FStringView Source);
		FSourcePos At(int32 Offset) const;

	private:
		TArray<int32> Starts;
	};

	enum class ETokenKind : uint8
	{
		End,
		Identifier,
		Number,
		String,
		Punct,
	};

	enum class EUnit : uint8
	{
		None,
		Meter,
		Centimeter,
		Millimeter,
		Degree,
		SquareMeter,
		Percent,
		Second,
		Minute,
		Kilogram,
		MeterPerSecond,
		KilometerPerHour,
	};

	struct FToken
	{
		ETokenKind Kind = ETokenKind::End;
		/** Identifier name, punctuation, a number as written, or a string's contents with escapes resolved. */
		FString Text;
		double Number = 0;
		EUnit Unit = EUnit::None;
		FSourcePos Pos;
		/** The source offset of the token's first character. */
		int32 Offset = 0;
		/** Strings: the source offset of each character of Text, so a fit string's errors point into the file. */
		TArray<int32> SourceOffsets;
		/** The source offset just past the token: for a string, past the closing quote. */
		int32 EndOffset = 0;
	};

	void AddDiagnostic(TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, EDreamCityDiagnosticSeverity Severity, const FSourcePos& Pos, const FString& Message);

	/** Turns source text into tokens. Problems become diagnostics and the lexer carries on after them. */
	TArray<FToken> Lex(FStringView Source, const FLineTable& Lines, const FTextCodes& Codes, TArray<FDreamCityDiagnostic>& Diagnostics);

	// ------------------------------------------------------------------ values

	enum class EAstExpr : uint8
	{
		Number,
		Bool,
		String,
		Name,
		/** Children[0] . Text */
		Member,
		/** Call: an index into FAstExprs::Calls. */
		Call,
		/** Text is the operator; Children[0]. */
		Unary,
		/** Text is the operator; Children[0], Children[1]. */
		Binary,
		/** Children: condition, then, else. */
		Ternary,
		/** Children: low, high, and the skew exponent when "~ skew(k)" is given. */
		Range,
		/** ( a, b, ... ) with two or more items. */
		Tuple,
	};

	struct FAstExpr
	{
		EAstExpr Kind = EAstExpr::Number;
		FSourcePos Pos;
		double Number = 0;
		EUnit Unit = EUnit::None;
		bool bBool = false;
		FString Text;
		TArray<int32> Children;
		int32 Call = INDEX_NONE;
		/** Member: the source offset of the member's name, so a tool can rewrite the name where it stands. */
		int32 MemberOffset = INDEX_NONE;
	};

	/** One entry of a braced argument: a name alone ({ Side, Back }) or a name and a value ({ Sym: 45cm }). */
	struct FAstItem
	{
		FString Name;
		FSourcePos Pos;
		int32 Value = INDEX_NONE;
		bool bNil = false;
	};

	struct FAstArg
	{
		/** Empty for a positional argument. */
		FString Name;
		FSourcePos Pos;
		/** An expression, or INDEX_NONE for a braced value. */
		int32 Expr = INDEX_NONE;
		bool bBraced = false;
		TArray<FAstItem> Items;
	};

	struct FAstCall
	{
		FString Name;
		FSourcePos Pos;
		TArray<FAstArg> Args;
	};

	/** Every expression and call of a file; declarations refer to them by index. */
	struct FAstExprs
	{
		TArray<FAstExpr> Exprs;
		TArray<FAstCall> Calls;
	};

	/** Reads values: expressions, calls and braced lists. A front end's parser derives from it for its declarations. */
	class FTextParser
	{
	protected:
		FTextParser(TArray<FToken>&& InTokens, const FTextCodes& InCodes, FAstExprs& InAst, TArray<FDreamCityDiagnostic>& InDiagnostics);

		const FToken& Peek(int32 Ahead = 0) const;
		const FToken& Advance();
		bool AtEnd() const;
		static bool IsPunct(const FToken& Token, const TCHAR* Punct);
		static bool IsWord(const FToken& Token, const TCHAR* Word);
		bool Accept(const TCHAR* Punct);
		bool Expect(const TCHAR* Punct, const FString& Context);
		bool ExpectIdentifier(const TCHAR* What, FString& OutName, FSourcePos& OutPos);
		void Error(const FToken& At, const TCHAR* Code, const FString& Message);
		static FString Describe(const FToken& Token);
		int32 AddExpr(FAstExpr&& Expr);

		int32 ParseExpr();

		/** name ( [Name =] value, ... ). The cursor is on the name, or on the '(' when bAtName is false. */
		int32 ParseCall(const FString& Name, const FSourcePos& Pos, bool bAtName = false);

		/** { Name, Name } or { Name: value, ... }, the cursor on the '{'; nil may stand for a name where bAllowNil. */
		bool ParseBraced(TArray<FAstItem>& Items, bool bAllowNil);

		TArray<FToken> Tokens;
		const FTextCodes& TextCodes;
		FAstExprs& Tree;
		TArray<FDreamCityDiagnostic>& Diagnostics;
		int32 Cursor = 0;

	private:
		int32 Binary(const FString& Op, const FSourcePos& Pos, int32 Left, int32 Right);
		int32 ParseTernary();
		template <typename NextFn>
		int32 ParseLeftAssociative(NextFn&& Next, std::initializer_list<const TCHAR*> Ops);
		int32 ParseOr();
		int32 ParseAnd();
		int32 ParseEquality();
		int32 ParseRelational();
		int32 ParseRange();
		int32 ParseAdditive();
		int32 ParseTerm();
		int32 ParseUnary();
		int32 ParsePostfix();
		int32 ParsePrimary();
	};
}
