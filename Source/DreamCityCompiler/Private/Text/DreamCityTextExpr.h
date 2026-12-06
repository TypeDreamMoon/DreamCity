// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityExpr.h"
#include "Text/DreamCityTextSyntax.h"

// Expressions from the syntax tree to the shared expression nodes, with dimensions checked: a length is not an
// angle, and an area is a length times a length. Numbers, operators, ranges and the functions both languages have
// (rand, min, max, clamp, lerp, floor, ceil, round, abs, lognormal) are compiled here; names, members and every
// other function are the language's, through the hooks.

namespace DreamCity::Text
{
	enum class EDim : uint8
	{
		Error,
		Scalar,
		Length,
		Area,
		Angle,
		/** Seconds. */
		Time,
		/** Kilograms. */
		Mass,
		/** Centimetres a second: a length over a time. */
		Speed,
		Bool,
		/** A value whose unit cannot be known, such as a lot value zoning added: it goes with anything. */
		Any,
	};

	const TCHAR* DimName(EDim Dim);
	bool IsNumeric(EDim Dim);

	/** The same dimension, or Error. Any takes the other side's. */
	EDim Unify(EDim Left, EDim Right);
	EDim MultiplyDims(EDim Left, EDim Right);
	EDim DivideDims(EDim Left, EDim Right);

	/** What lot.<Name> is: lots carry areas, lengths, counts and flags; a value zoning added is Any. */
	EDim LotValueDim(FStringView Name);

	/** "a, b or c". */
	FString JoinWords(TArrayView<const TCHAR* const> Words);

	/** What an expression may read where it stands. */
	struct FAllowed
	{
		/** Draws: ranges, rand(), lognormal(). */
		bool bRandom = false;
		/** lot.*, and edge.* in a grammar. */
		bool bLot = false;
		/** Street profiles: road.*. */
		bool bRoad = false;
		/** Corner profiles: corner.*. */
		bool bCorner = false;
		/** Gore profiles: gore.*. */
		bool bGore = false;
		/** Yard grammars: yard.*. */
		bool bYard = false;
		/** Room grammars: room.*. */
		bool bRoom = false;
		/** Grammars: scope.*. */
		bool bScope = false;
		/** Grammars: Kit.*. */
		bool bKit = false;
		/** Cities: block.*, noise(), highest, center, and what a place is asked about lines and areas: dist(), near(),
		 *  inside(), outside(), east() and west(). */
		bool bPlace = false;
		/** Cities: follow(), in a fill's Turn or Orient. */
		bool bFollow = false;
		/** Grammars: consts [0, Consts) are visible. */
		int32 Consts = 0;
		/** Finishes "... cannot be used": where the expression stands and what it may use. */
		const TCHAR* Where = TEXT("here");
	};

	class FExprCompiler
	{
	public:
		FExprCompiler(const FAstExprs& InAst, const FTextCodes& InCodes, TArray<FDreamCityDiagnostic>& InDiagnostics);
		virtual ~FExprCompiler() = default;

	protected:
		// -------------------------------------------------------------- what a language adds

		virtual int32 CompileName(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim) = 0;

		/** a.b.c as its names, Parts[0] the root; Pos is the root's. */
		virtual int32 CompileMember(TConstArrayView<FString> Parts, const FSourcePos& Pos, const FAllowed& Allowed, EDim& Dim) = 0;

		/** Finishes "only ... have members". */
		virtual const TCHAR* MemberRoots() const = 0;

		/** A function that is not one of the shared ones: the language's own, or unknown, which it reports. */
		virtual int32 CompileOtherCall(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim) = 0;

		// -------------------------------------------------------------- reporting

		void Error(const TCHAR* Code, const FSourcePos& Pos, const FString& Message);
		void Warning(const TCHAR* Code, const FSourcePos& Pos, const FString& Message);
		void DimensionError(const FSourcePos& Pos, const FString& Message);

		/** Reports "<What> cannot be used <Allowed.Where>" unless bAllowed. */
		bool Allow(bool bAllowed, const FSourcePos& Pos, const TCHAR* What, const FAllowed& Allowed);

		const FAstExpr& ExprAt(int32 Index) const;

		// -------------------------------------------------------------- expressions, into *ExprOut

		int32 Emit(EDreamCityExprOp Op, int32 A = INDEX_NONE, int32 B = INDEX_NONE, int32 C = INDEX_NONE);
		int32 EmitConstant(double Value);
		int32 CompileExpr(int32 AstIndex, const FAllowed& Allowed, EDim& Dim);
		int32 CompileAs(int32 AstIndex, const FAllowed& Allowed, EDim Want, const TCHAR* What);

		/** The node's value when it is made of constants and arithmetic alone. */
		bool FoldConstant(int32 Node, double& OutValue) const;

		// -------------------------------------------------------------- arguments

		/** Arguments to parameters, by name or in order; unknown, extra and repeated ones are reported. */
		bool Bind(const FAstCall& Call, std::initializer_list<const TCHAR*> Params, TArray<const FAstArg*>& OutBound);
		bool Bind(const FAstCall& Call, TConstArrayView<const TCHAR*> Params, TArray<const FAstArg*>& OutBound);

		/** Where Bind puts the argument of the parameter Name among Params: what a call whose parameters are a list of its own
		 *  reads each by, rather than by where it stands in the list, which moves when one is added. Name must be one of them. */
		static int32 SlotOf(TConstArrayView<const TCHAR*> Params, const TCHAR* Name);

		/** A bare word from a fixed set, such as an axis; INDEX_NONE (reported) if it is not one of them. */
		int32 ReadWord(const FAstArg* Arg, std::initializer_list<const TCHAR*> Words, const TCHAR* What);

		bool ReadString(const FAstArg* Arg, const TCHAR* What, FString& OutText);
		int32 ReadValue(const FAstArg* Arg, const FAllowed& Allowed, EDim Want, const TCHAR* What);

		const FAstExprs& Tree;
		const FTextCodes& TextCodes;
		TArray<FDreamCityDiagnostic>& Diagnostics;

		/** Where nodes go. */
		TArray<FDreamCityExprNode>* ExprOut = nullptr;

	private:
		int32 CompileBinary(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim);
		int32 CompileMemberChain(int32 AstIndex, const FAllowed& Allowed, EDim& Dim);
		int32 CompileCall(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim);
	};
}
