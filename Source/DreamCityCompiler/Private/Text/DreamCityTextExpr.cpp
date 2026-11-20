// Copyright DreamMoon. All Rights Reserved.

#include "Text/DreamCityTextExpr.h"

#include "Algo/Find.h"

namespace DreamCity::Text
{
	const TCHAR* DimName(const EDim Dim)
	{
		switch (Dim)
		{
		case EDim::Scalar:
			return TEXT("a plain number");
		case EDim::Length:
			return TEXT("a length");
		case EDim::Area:
			return TEXT("an area");
		case EDim::Angle:
			return TEXT("an angle");
		case EDim::Time:
			return TEXT("a time");
		case EDim::Mass:
			return TEXT("a mass");
		case EDim::Speed:
			return TEXT("a speed");
		case EDim::Bool:
			return TEXT("a condition");
		case EDim::Any:
			return TEXT("a value");
		default:
			return TEXT("an invalid value");
		}
	}

	bool IsNumeric(const EDim Dim)
	{
		return Dim == EDim::Scalar || Dim == EDim::Length || Dim == EDim::Area || Dim == EDim::Angle || Dim == EDim::Time || Dim == EDim::Mass
			|| Dim == EDim::Speed || Dim == EDim::Any;
	}

	EDim Unify(const EDim Left, const EDim Right)
	{
		if (Left == EDim::Any)
		{
			return Right;
		}
		if (Right == EDim::Any || Left == Right)
		{
			return Left;
		}
		return EDim::Error;
	}

	EDim MultiplyDims(const EDim Left, const EDim Right)
	{
		if (!IsNumeric(Left) || !IsNumeric(Right))
		{
			return EDim::Error;
		}
		if (Left == EDim::Any || Right == EDim::Any)
		{
			return EDim::Any;
		}
		if (Left == EDim::Scalar)
		{
			return Right;
		}
		if (Right == EDim::Scalar)
		{
			return Left;
		}
		if (Left == EDim::Length && Right == EDim::Length)
		{
			return EDim::Area;
		}
		if ((Left == EDim::Speed && Right == EDim::Time) || (Left == EDim::Time && Right == EDim::Speed))
		{
			return EDim::Length;
		}
		return EDim::Error;
	}

	EDim DivideDims(const EDim Left, const EDim Right)
	{
		if (!IsNumeric(Left) || !IsNumeric(Right))
		{
			return EDim::Error;
		}
		if (Left == EDim::Any || Right == EDim::Any)
		{
			return EDim::Any;
		}
		if (Right == EDim::Scalar)
		{
			return Left;
		}
		if (Left == Right)
		{
			return EDim::Scalar;
		}
		if (Left == EDim::Area && Right == EDim::Length)
		{
			return EDim::Length;
		}
		if (Left == EDim::Length && Right == EDim::Time)
		{
			return EDim::Speed;
		}
		if (Left == EDim::Length && Right == EDim::Speed)
		{
			return EDim::Time;
		}
		return EDim::Error;
	}

	EDim LotValueDim(const FStringView Name)
	{
		const auto Is = [Name](std::initializer_list<const TCHAR*> Names)
		{
			for (const TCHAR* Candidate : Names)
			{
				if (Name.Equals(Candidate, ESearchCase::CaseSensitive))
				{
					return true;
				}
			}
			return false;
		};
		if (Is({ TEXT("area") }))
		{
			return EDim::Area;
		}
		if (Is({ TEXT("frontage"), TEXT("depth"), TEXT("height"), TEXT("clearance"), TEXT("hedge"), TEXT("opening"), TEXT("bridge_floor"), TEXT("walkway"), TEXT("over") }))
		{
			return EDim::Length;
		}
		if (Is({ TEXT("floors"), TEXT("seed"), TEXT("bridges") }))
		{
			return EDim::Scalar;
		}
		if (Is({ TEXT("corner"), TEXT("inner"), TEXT("reserved"), TEXT("field"), TEXT("wall"), TEXT("gate"), TEXT("through") }))
		{
			return EDim::Bool;
		}
		// Zoning may add values of its own; their unit is not known here.
		return EDim::Any;
	}

	FString JoinWords(const TArrayView<const TCHAR* const> Words)
	{
		FString Joined;
		for (int32 Index = 0; Index < Words.Num(); ++Index)
		{
			Joined += Index == 0 ? TEXT("") : Index == Words.Num() - 1 ? TEXT(" or ") : TEXT(", ");
			Joined += Words[Index];
		}
		return Joined;
	}

	FExprCompiler::FExprCompiler(const FAstExprs& InAst, const FTextCodes& InCodes, TArray<FDreamCityDiagnostic>& InDiagnostics)
		: Tree(InAst)
		, TextCodes(InCodes)
		, Diagnostics(InDiagnostics)
	{
	}

	// ------------------------------------------------------------------ reporting

	void FExprCompiler::Error(const TCHAR* Code, const FSourcePos& Pos, const FString& Message)
	{
		AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Error, Pos, Message);
	}

	void FExprCompiler::Warning(const TCHAR* Code, const FSourcePos& Pos, const FString& Message)
	{
		AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Warning, Pos, Message);
	}

	void FExprCompiler::DimensionError(const FSourcePos& Pos, const FString& Message)
	{
		Error(TextCodes.Dimension, Pos, Message);
	}

	bool FExprCompiler::Allow(const bool bAllowed, const FSourcePos& Pos, const TCHAR* What, const FAllowed& Allowed)
	{
		if (!bAllowed)
		{
			Error(TextCodes.NotHere, Pos, FString::Printf(TEXT("%s cannot be used %s"), What, Allowed.Where));
		}
		return bAllowed;
	}

	const FAstExpr& FExprCompiler::ExprAt(const int32 Index) const
	{
		return Tree.Exprs[Index];
	}

	// ------------------------------------------------------------------ expressions

	int32 FExprCompiler::Emit(const EDreamCityExprOp Op, const int32 A, const int32 B, const int32 C)
	{
		FDreamCityExprNode& Node = ExprOut->AddDefaulted_GetRef();
		Node.Op = Op;
		Node.A = A;
		Node.B = B;
		Node.C = C;
		return ExprOut->Num() - 1;
	}

	int32 FExprCompiler::EmitConstant(const double Value)
	{
		const int32 Index = Emit(EDreamCityExprOp::Constant);
		(*ExprOut)[Index].Value = Value;
		return Index;
	}

	int32 FExprCompiler::CompileAs(const int32 AstIndex, const FAllowed& Allowed, const EDim Want, const TCHAR* What)
	{
		EDim Dim = EDim::Error;
		const int32 Node = CompileExpr(AstIndex, Allowed, Dim);
		if (Node != INDEX_NONE && Dim != Want && Dim != EDim::Any && Dim != EDim::Error)
		{
			DimensionError(ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s must be %s, but this is %s"), What, DimName(Want), DimName(Dim)));
		}
		return Node;
	}

	int32 FExprCompiler::CompileExpr(const int32 AstIndex, const FAllowed& Allowed, EDim& Dim)
	{
		Dim = EDim::Error;
		if (!Tree.Exprs.IsValidIndex(AstIndex))
		{
			return INDEX_NONE;
		}
		const FAstExpr& Expr = ExprAt(AstIndex);
		switch (Expr.Kind)
		{
		case EAstExpr::Number:
		{
			double Value = Expr.Number;
			switch (Expr.Unit)
			{
			case EUnit::Meter:
				Value *= 100.0;
				Dim = EDim::Length;
				break;
			case EUnit::Centimeter:
				Dim = EDim::Length;
				break;
			case EUnit::Millimeter:
				Value *= 0.1;
				Dim = EDim::Length;
				break;
			case EUnit::Degree:
				Dim = EDim::Angle;
				break;
			case EUnit::SquareMeter:
				Value *= 10000.0;
				Dim = EDim::Area;
				break;
			case EUnit::Percent:
				Value *= 0.01;
				Dim = EDim::Scalar;
				break;
			case EUnit::Second:
				Dim = EDim::Time;
				break;
			case EUnit::Minute:
				Value *= 60.0;
				Dim = EDim::Time;
				break;
			case EUnit::Kilogram:
				Dim = EDim::Mass;
				break;
			case EUnit::MeterPerSecond:
				Value *= 100.0;
				Dim = EDim::Speed;
				break;
			case EUnit::KilometerPerHour:
				Value *= 100000.0 / 3600.0;
				Dim = EDim::Speed;
				break;
			default:
				// A bare 0 is zero of anything, as in Offset = (0, 0, 10cm).
				Dim = Value == 0 ? EDim::Any : EDim::Scalar;
				break;
			}
			return EmitConstant(Value);
		}

		case EAstExpr::Bool:
			Dim = EDim::Bool;
			return EmitConstant(Expr.bBool ? 1.0 : 0.0);

		case EAstExpr::String:
			Error(TextCodes.WrongArgument, Expr.Pos, TEXT("a string is not a value here"));
			return INDEX_NONE;

		case EAstExpr::Tuple:
			Error(TextCodes.WrongArgument, Expr.Pos, TEXT("a tuple is not a value here"));
			return INDEX_NONE;

		case EAstExpr::Name:
			return CompileName(Expr, Allowed, Dim);

		case EAstExpr::Member:
			return CompileMemberChain(AstIndex, Allowed, Dim);

		case EAstExpr::Call:
			return CompileCall(Expr, Allowed, Dim);

		case EAstExpr::Unary:
		{
			EDim Inner = EDim::Error;
			const int32 Operand = CompileExpr(Expr.Children[0], Allowed, Inner);
			if (Operand == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			if (Expr.Text == TEXT("-"))
			{
				if (!IsNumeric(Inner))
				{
					DimensionError(Expr.Pos, FString::Printf(TEXT("'-' needs a number, not %s"), DimName(Inner)));
				}
				Dim = Inner;
				return Emit(EDreamCityExprOp::Negate, Operand);
			}
			if (Inner != EDim::Bool && Inner != EDim::Any)
			{
				DimensionError(Expr.Pos, FString::Printf(TEXT("'!' needs a condition, not %s"), DimName(Inner)));
			}
			Dim = EDim::Bool;
			return Emit(EDreamCityExprOp::Not, Operand);
		}

		case EAstExpr::Binary:
			return CompileBinary(Expr, Allowed, Dim);

		case EAstExpr::Ternary:
		{
			EDim Condition = EDim::Error;
			EDim Then = EDim::Error;
			EDim Else = EDim::Error;
			const int32 A = CompileExpr(Expr.Children[0], Allowed, Condition);
			const int32 B = CompileExpr(Expr.Children[1], Allowed, Then);
			const int32 C = CompileExpr(Expr.Children[2], Allowed, Else);
			if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			if (Condition != EDim::Bool && Condition != EDim::Any)
			{
				DimensionError(ExprAt(Expr.Children[0]).Pos, FString::Printf(TEXT("the condition of '?' must be a condition, not %s"), DimName(Condition)));
			}
			Dim = Unify(Then, Else);
			if (Dim == EDim::Error)
			{
				DimensionError(Expr.Pos, FString::Printf(TEXT("the two sides of '?' must agree: %s and %s"), DimName(Then), DimName(Else)));
			}
			return Emit(EDreamCityExprOp::Select, A, B, C);
		}

		case EAstExpr::Range:
		{
			if (!Allow(Allowed.bRandom, Expr.Pos, TEXT("a random range"), Allowed))
			{
				return INDEX_NONE;
			}
			EDim Low = EDim::Error;
			EDim High = EDim::Error;
			const int32 A = CompileExpr(Expr.Children[0], Allowed, Low);
			const int32 B = CompileExpr(Expr.Children[1], Allowed, High);
			if (A == INDEX_NONE || B == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			Dim = Unify(Low, High);
			if (Dim == EDim::Error || !IsNumeric(Dim))
			{
				DimensionError(Expr.Pos, FString::Printf(TEXT("a range's ends must be the same kind of number: %s and %s"), DimName(Low), DimName(High)));
				Dim = EDim::Error;
			}
			int32 C = INDEX_NONE;
			if (Expr.Children.Num() > 2)
			{
				C = CompileAs(Expr.Children[2], Allowed, EDim::Scalar, TEXT("skew"));
			}
			return Emit(EDreamCityExprOp::Range, A, B, C);
		}
		}
		return INDEX_NONE;
	}

	int32 FExprCompiler::CompileBinary(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim)
	{
		EDim Left = EDim::Error;
		EDim Right = EDim::Error;
		const int32 A = CompileExpr(Expr.Children[0], Allowed, Left);
		const int32 B = CompileExpr(Expr.Children[1], Allowed, Right);
		if (A == INDEX_NONE || B == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		const FString& Op = Expr.Text;
		EDreamCityExprOp Code = EDreamCityExprOp::Add;
		if (Op == TEXT("+") || Op == TEXT("-"))
		{
			Code = Op == TEXT("+") ? EDreamCityExprOp::Add : EDreamCityExprOp::Subtract;
			Dim = IsNumeric(Left) && IsNumeric(Right) ? Unify(Left, Right) : EDim::Error;
		}
		else if (Op == TEXT("*"))
		{
			Code = EDreamCityExprOp::Multiply;
			Dim = MultiplyDims(Left, Right);
		}
		else if (Op == TEXT("/"))
		{
			Code = EDreamCityExprOp::Divide;
			Dim = DivideDims(Left, Right);
		}
		else if (Op == TEXT("<") || Op == TEXT("<=") || Op == TEXT(">") || Op == TEXT(">="))
		{
			Code = Op == TEXT("<") ? EDreamCityExprOp::Less : Op == TEXT("<=") ? EDreamCityExprOp::LessEqual : Op == TEXT(">") ? EDreamCityExprOp::Greater : EDreamCityExprOp::GreaterEqual;
			Dim = IsNumeric(Left) && IsNumeric(Right) && Unify(Left, Right) != EDim::Error ? EDim::Bool : EDim::Error;
		}
		else if (Op == TEXT("==") || Op == TEXT("!="))
		{
			Code = Op == TEXT("==") ? EDreamCityExprOp::Equal : EDreamCityExprOp::NotEqual;
			Dim = Unify(Left, Right) != EDim::Error ? EDim::Bool : EDim::Error;
		}
		else
		{
			Code = Op == TEXT("&&") ? EDreamCityExprOp::And : EDreamCityExprOp::Or;
			const bool bLeft = Left == EDim::Bool || Left == EDim::Any;
			const bool bRight = Right == EDim::Bool || Right == EDim::Any;
			Dim = bLeft && bRight ? EDim::Bool : EDim::Error;
		}
		if (Dim == EDim::Error && Left != EDim::Error && Right != EDim::Error)
		{
			DimensionError(Expr.Pos, FString::Printf(TEXT("'%s' does not go between %s and %s"), *Op, DimName(Left), DimName(Right)));
		}
		return Emit(Code, A, B);
	}

	int32 FExprCompiler::CompileMemberChain(const int32 AstIndex, const FAllowed& Allowed, EDim& Dim)
	{
		// Flatten a.b.c into its names.
		TArray<FString> Parts;
		int32 Cursor = AstIndex;
		while (ExprAt(Cursor).Kind == EAstExpr::Member)
		{
			Parts.Insert(ExprAt(Cursor).Text, 0);
			Cursor = ExprAt(Cursor).Children[0];
		}
		const FAstExpr& Base = ExprAt(Cursor);
		if (Base.Kind != EAstExpr::Name)
		{
			Error(TextCodes.UnknownName, Base.Pos, FString::Printf(TEXT("only %s have members"), MemberRoots()));
			return INDEX_NONE;
		}
		Parts.Insert(Base.Text, 0);
		return CompileMember(Parts, Base.Pos, Allowed, Dim);
	}

	int32 FExprCompiler::CompileCall(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim)
	{
		const FAstCall& Call = Tree.Calls[Expr.Call];
		const FString& Name = Call.Name;
		static const TCHAR* const Shared[] = { TEXT("rand"), TEXT("min"), TEXT("max"), TEXT("clamp"), TEXT("lerp"), TEXT("floor"), TEXT("ceil"), TEXT("round"), TEXT("abs"),
			TEXT("lognormal"), TEXT("skew"), TEXT("uniform") };
		if (!Algo::FindByPredicate(Shared, [&Name](const TCHAR* Candidate) { return Name.Equals(Candidate, ESearchCase::CaseSensitive); }))
		{
			return CompileOtherCall(Call, Allowed, Dim);
		}

		const bool bNamedAllowed = Name == TEXT("lognormal");
		TArray<int32> Positional;
		for (const FAstArg& Arg : Call.Args)
		{
			if (Arg.bBraced)
			{
				Error(TextCodes.WrongArgument, Arg.Pos, FString::Printf(TEXT("%s() takes values, not braces"), *Name));
				return INDEX_NONE;
			}
			if (!Arg.Name.IsEmpty() && !bNamedAllowed)
			{
				Error(TextCodes.UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s() takes its arguments in order, without names"), *Name));
				return INDEX_NONE;
			}
			Positional.Add(Arg.Expr);
		}
		const auto Count = [this, &Call, &Name](const int32 Min, const int32 Max)
		{
			if (Call.Args.Num() < Min || Call.Args.Num() > Max)
			{
				Error(TextCodes.WrongArgument, Call.Pos, Min == Max
					? FString::Printf(TEXT("%s() takes %d argument%s"), *Name, Min, Min == 1 ? TEXT("") : TEXT("s"))
					: FString::Printf(TEXT("%s() takes %d to %d arguments"), *Name, Min, Max));
				return false;
			}
			return true;
		};

		if (Name == TEXT("rand"))
		{
			if (!Allow(Allowed.bRandom, Call.Pos, TEXT("rand()"), Allowed) || !Count(2, 2))
			{
				return INDEX_NONE;
			}
			EDim Low = EDim::Error;
			EDim High = EDim::Error;
			const int32 A = CompileExpr(Positional[0], Allowed, Low);
			const int32 B = CompileExpr(Positional[1], Allowed, High);
			if (A == INDEX_NONE || B == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			Dim = Unify(Low, High);
			if (!IsNumeric(Dim))
			{
				DimensionError(Call.Pos, FString::Printf(TEXT("rand() needs two numbers of one kind: %s and %s"), DimName(Low), DimName(High)));
			}
			return Emit(EDreamCityExprOp::Range, A, B);
		}

		if (Name == TEXT("min") || Name == TEXT("max") || Name == TEXT("clamp") || Name == TEXT("lerp"))
		{
			const bool bFold = Name == TEXT("min") || Name == TEXT("max");
			if (!(bFold ? Count(2, 16) : Count(3, 3)))
			{
				return INDEX_NONE;
			}
			TArray<int32> Nodes;
			TArray<EDim> Dims;
			for (const int32 Arg : Positional)
			{
				EDim ArgDim = EDim::Error;
				Nodes.Add(CompileExpr(Arg, Allowed, ArgDim));
				Dims.Add(ArgDim);
				if (Nodes.Last() == INDEX_NONE)
				{
					return INDEX_NONE;
				}
			}
			if (Name == TEXT("lerp"))
			{
				Dim = Unify(Dims[0], Dims[1]);
				if (Dims[2] != EDim::Scalar && Dims[2] != EDim::Any)
				{
					DimensionError(ExprAt(Positional[2]).Pos, FString::Printf(TEXT("lerp()'s third argument is a plain number, not %s"), DimName(Dims[2])));
				}
				if (!IsNumeric(Dim))
				{
					DimensionError(Call.Pos, FString::Printf(TEXT("lerp() needs two numbers of one kind: %s and %s"), DimName(Dims[0]), DimName(Dims[1])));
				}
				return Emit(EDreamCityExprOp::Lerp, Nodes[0], Nodes[1], Nodes[2]);
			}
			Dim = Dims[0];
			for (int32 Index = 1; Index < Dims.Num(); ++Index)
			{
				Dim = Unify(Dim, Dims[Index]);
			}
			if (!IsNumeric(Dim))
			{
				DimensionError(Call.Pos, FString::Printf(TEXT("%s() needs numbers of one kind"), *Name));
			}
			if (Name == TEXT("clamp"))
			{
				return Emit(EDreamCityExprOp::Clamp, Nodes[0], Nodes[1], Nodes[2]);
			}
			const EDreamCityExprOp Op = Name == TEXT("min") ? EDreamCityExprOp::Minimum : EDreamCityExprOp::Maximum;
			int32 Folded = Emit(Op, Nodes[0], Nodes[1]);
			for (int32 Index = 2; Index < Nodes.Num(); ++Index)
			{
				Folded = Emit(Op, Folded, Nodes[Index]);
			}
			return Folded;
		}

		if (Name == TEXT("floor") || Name == TEXT("ceil") || Name == TEXT("round") || Name == TEXT("abs"))
		{
			if (!Count(1, 1))
			{
				return INDEX_NONE;
			}
			const int32 A = CompileExpr(Positional[0], Allowed, Dim);
			if (A == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			if (!IsNumeric(Dim))
			{
				DimensionError(Call.Pos, FString::Printf(TEXT("%s() needs a number, not %s"), *Name, DimName(Dim)));
			}
			const EDreamCityExprOp Op = Name == TEXT("floor") ? EDreamCityExprOp::Floor : Name == TEXT("ceil") ? EDreamCityExprOp::Ceil : Name == TEXT("round") ? EDreamCityExprOp::Round : EDreamCityExprOp::Abs;
			return Emit(Op, A);
		}

		if (Name == TEXT("lognormal"))
		{
			if (!Allow(Allowed.bRandom, Call.Pos, TEXT("lognormal()"), Allowed))
			{
				return INDEX_NONE;
			}
			TArray<const FAstArg*> Bound;
			if (!Bind(Call, { TEXT("Median"), TEXT("Spread"), TEXT("Clamp") }, Bound))
			{
				return INDEX_NONE;
			}
			if (!Bound[0] || !Bound[1])
			{
				Error(TextCodes.MissingArgument, Call.Pos, TEXT("lognormal() needs a Median and a Spread"));
				return INDEX_NONE;
			}
			const int32 Median = CompileExpr(Bound[0]->Expr, Allowed, Dim);
			const int32 Spread = CompileAs(Bound[1]->Expr, Allowed, EDim::Scalar, TEXT("Spread"));
			if (Median == INDEX_NONE || Spread == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			const int32 Draw = Emit(EDreamCityExprOp::LogNormal, Median, Spread);
			if (!Bound[2])
			{
				return Draw;
			}
			const FAstExpr& Range = ExprAt(Bound[2]->Expr);
			if (Range.Kind != EAstExpr::Tuple || Range.Children.Num() != 2)
			{
				Error(TextCodes.WrongArgument, Range.Pos, TEXT("Clamp takes two values, as in Clamp = (20m, 200m)"));
				return INDEX_NONE;
			}
			EDim LowDim = EDim::Error;
			EDim HighDim = EDim::Error;
			const int32 Low = CompileExpr(Range.Children[0], Allowed, LowDim);
			const int32 High = CompileExpr(Range.Children[1], Allowed, HighDim);
			if (Low == INDEX_NONE || High == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			if (Unify(Unify(Dim, LowDim), HighDim) == EDim::Error)
			{
				DimensionError(Range.Pos, TEXT("Clamp's values must be the same kind of number as the Median"));
			}
			return Emit(EDreamCityExprOp::Clamp, Draw, Low, High);
		}

		Error(TextCodes.UnknownName, Call.Pos, FString::Printf(TEXT("%s belongs after '~' in a range, as in 5m .. 9m ~ skew(1.6)"), *Name));
		return INDEX_NONE;
	}

	bool FExprCompiler::FoldConstant(const int32 Node, double& OutValue) const
	{
		if (!ExprOut->IsValidIndex(Node))
		{
			return false;
		}
		const FDreamCityExprNode& Expr = (*ExprOut)[Node];
		double A = 0;
		double B = 0;
		switch (Expr.Op)
		{
		case EDreamCityExprOp::Constant:
			OutValue = Expr.Value;
			return true;
		case EDreamCityExprOp::Negate:
			if (!FoldConstant(Expr.A, A))
			{
				return false;
			}
			OutValue = -A;
			return true;
		case EDreamCityExprOp::Add:
		case EDreamCityExprOp::Subtract:
		case EDreamCityExprOp::Multiply:
		case EDreamCityExprOp::Divide:
			if (!FoldConstant(Expr.A, A) || !FoldConstant(Expr.B, B))
			{
				return false;
			}
			OutValue = Expr.Op == EDreamCityExprOp::Add ? A + B : Expr.Op == EDreamCityExprOp::Subtract ? A - B : Expr.Op == EDreamCityExprOp::Multiply ? A * B : (B != 0 ? A / B : 0.0);
			return true;
		default:
			return false;
		}
	}

	// ------------------------------------------------------------------ arguments

	bool FExprCompiler::Bind(const FAstCall& Call, const std::initializer_list<const TCHAR*> Params, TArray<const FAstArg*>& OutBound)
	{
		return Bind(Call, TConstArrayView<const TCHAR*>(Params.begin(), static_cast<int32>(Params.size())), OutBound);
	}

	int32 FExprCompiler::SlotOf(const TConstArrayView<const TCHAR*> Params, const TCHAR* Name)
	{
		const int32 Slot = Params.IndexOfByPredicate([Name](const TCHAR* Each) { return FCString::Strcmp(Each, Name) == 0; });
		check(Slot != INDEX_NONE);
		return Slot;
	}

	bool FExprCompiler::Bind(const FAstCall& Call, const TConstArrayView<const TCHAR*> Params, TArray<const FAstArg*>& OutBound)
	{
		const TArray<const TCHAR*> Names(Params.GetData(), Params.Num());
		OutBound.Init(nullptr, Names.Num());
		int32 Next = 0;
		bool bOk = true;
		for (const FAstArg& Arg : Call.Args)
		{
			int32 Slot = INDEX_NONE;
			if (Arg.Name.IsEmpty())
			{
				while (Next < Names.Num() && OutBound[Next])
				{
					++Next;
				}
				Slot = Next++;
				if (Slot >= Names.Num())
				{
					Error(TextCodes.UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s takes at most %d argument%s"), *Call.Name, Names.Num(), Names.Num() == 1 ? TEXT("") : TEXT("s")));
					bOk = false;
					continue;
				}
			}
			else
			{
				for (int32 Index = 0; Index < Names.Num(); ++Index)
				{
					if (Arg.Name.Equals(Names[Index], ESearchCase::CaseSensitive))
					{
						Slot = Index;
						break;
					}
				}
				if (Slot == INDEX_NONE)
				{
					Error(TextCodes.UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s has no argument %s; it takes %s"), *Call.Name, *Arg.Name, *JoinWords(Names)));
					bOk = false;
					continue;
				}
			}
			if (OutBound[Slot])
			{
				Error(TextCodes.DuplicateArgument, Arg.Pos, FString::Printf(TEXT("%s's %s is given twice"), *Call.Name, Names[Slot]));
				bOk = false;
				continue;
			}
			OutBound[Slot] = &Arg;
		}
		return bOk;
	}

	int32 FExprCompiler::ReadWord(const FAstArg* Arg, const std::initializer_list<const TCHAR*> Words, const TCHAR* What)
	{
		const TArray<const TCHAR*> Choices(Words);
		if (Arg && !Arg->bBraced && Tree.Exprs.IsValidIndex(Arg->Expr) && ExprAt(Arg->Expr).Kind == EAstExpr::Name)
		{
			const FString& Text = ExprAt(Arg->Expr).Text;
			for (int32 Index = 0; Index < Choices.Num(); ++Index)
			{
				if (Text.Equals(Choices[Index], ESearchCase::CaseSensitive))
				{
					return Index;
				}
			}
		}
		Error(TextCodes.WrongArgument, Arg ? Arg->Pos : FSourcePos(), FString::Printf(TEXT("%s is %s"), What, *JoinWords(Choices)));
		return INDEX_NONE;
	}

	bool FExprCompiler::ReadString(const FAstArg* Arg, const TCHAR* What, FString& OutText)
	{
		if (Arg && !Arg->bBraced && Tree.Exprs.IsValidIndex(Arg->Expr) && ExprAt(Arg->Expr).Kind == EAstExpr::String)
		{
			OutText = ExprAt(Arg->Expr).Text;
			return true;
		}
		Error(TextCodes.WrongArgument, Arg ? Arg->Pos : FSourcePos(), FString::Printf(TEXT("%s is a string"), What));
		return false;
	}

	int32 FExprCompiler::ReadValue(const FAstArg* Arg, const FAllowed& Allowed, const EDim Want, const TCHAR* What)
	{
		if (!Arg)
		{
			return INDEX_NONE;
		}
		if (Arg->bBraced)
		{
			Error(TextCodes.WrongArgument, Arg->Pos, FString::Printf(TEXT("%s is %s, not a braced list"), What, DimName(Want)));
			return INDEX_NONE;
		}
		return CompileAs(Arg->Expr, Allowed, Want, What);
	}
}
