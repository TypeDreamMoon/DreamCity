// Copyright DreamMoon. All Rights Reserved.

// The .dcg front end's last pass: resolves names, checks dimensions (a length is not an angle), binds operator
// arguments and symbol sizes, and emits the grammar IR. Names are case-sensitive; two symbols that differ only in
// case are an error, since the IR names them with FNames, which do not tell them apart.

#include "DreamCityDcgCompiler.h"

#include "Dcg/DreamCityDcgSyntax.h"
#include "DreamCityFit.h"
#include "DreamCityKit.h"

namespace DreamCity::Dcg
{
	namespace Codes = DreamCity::GrammarCodes;

	namespace
	{
		enum class EDim : uint8
		{
			Error,
			Scalar,
			Length,
			Area,
			Angle,
			Bool,
			/** A lot value the grammar cannot know the unit of: it goes with anything. */
			Any,
		};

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
			return Dim == EDim::Scalar || Dim == EDim::Length || Dim == EDim::Area || Dim == EDim::Angle || Dim == EDim::Any;
		}

		/** The same dimension, or Error. Any takes the other side's. */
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
			return EDim::Error;
		}

		/** What an expression may read where it stands. */
		struct FAllowed
		{
			bool bScope = false;
			bool bLot = false;
			bool bRandom = false;
			bool bKit = false;
			/** Consts [0, Consts) are visible. */
			int32 Consts = 0;
			const TCHAR* Where = TEXT("here");
		};

		const TCHAR* const CategoryNames[] = { TEXT("Front"), TEXT("Side"), TEXT("Back"), TEXT("Party"), TEXT("Top"), TEXT("Bottom") };
		constexpr int32 NumCategories = 6;
		static_assert(UE_ARRAY_COUNT(CategoryNames) == NumCategories, "one name per EDreamCityFaceCategory");

		int32 CategoryIndex(const FStringView Name)
		{
			for (int32 Index = 0; Index < NumCategories; ++Index)
			{
				if (Name.Equals(CategoryNames[Index], ESearchCase::CaseSensitive))
				{
					return Index;
				}
			}
			return INDEX_NONE;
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

		class FChecker
		{
		public:
			FChecker(const FAstFile& InFile, const FAstGrammar& InAst, const FDreamCityKit* InKit, const FLineTable& InLines, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: File(InFile)
				, GrammarAst(InAst)
				, Kit(InKit)
				, Lines(InLines)
				, Diagnostics(InDiagnostics)
			{
			}

			void Run(FDreamCityGrammarIR& Out)
			{
				IR = &Out;
				Out.Name = FName(GrammarAst.Name);
				Header();

				for (const FAstConst& Const : GrammarAst.Consts)
				{
					if (FindConst(Const.Name) != INDEX_NONE)
					{
						Error(Codes::DuplicateName, Const.Pos, FString::Printf(TEXT("const %s is defined twice"), *Const.Name));
						continue;
					}
					FAllowed Allowed;
					Allowed.bKit = true;
					Allowed.Consts = ConstNames.Num();
					Allowed.Where = TEXT("in a const, which may use numbers, kit sizes and earlier consts only");
					EDim Dim = EDim::Error;
					FDreamCityGrammarConst& Compiled = Out.Consts.AddDefaulted_GetRef();
					Compiled.Name = FName(Const.Name);
					Compiled.Value = CompileExpr(Const.Value, Allowed, Dim);
					ConstNames.Add(Const.Name);
					ConstDims.Add(Dim);
				}

				for (const FAstRule& Rule : GrammarAst.Rules)
				{
					DeclareSymbol(Rule.Symbol, Rule.Pos);
				}
				for (const FAstRule& Rule : GrammarAst.Rules)
				{
					CompileRule(Rule);
				}

				CheckReachability();
				ResolveAutoSizes();
				CheckSplitSizes();

				Out.Start = FindSymbol(TEXT("Lot"));
				if (Out.Start == INDEX_NONE)
				{
					Error(Codes::NoStartSymbol, GrammarAst.Pos, FString::Printf(TEXT("grammar %s has no rule for Lot, the symbol every lot starts as"), *GrammarAst.Name));
				}
			}

		private:
			const FAstFile& File;
			const FAstGrammar& GrammarAst;
			const FDreamCityKit* Kit;
			const FLineTable& Lines;
			TArray<FDreamCityDiagnostic>& Diagnostics;
			FDreamCityGrammarIR* IR = nullptr;

			TArray<FString> ConstNames;
			TArray<EDim> ConstDims;
			TArray<FString> SymbolNames;

			struct FSymbolInfo
			{
				bool bSizeDeclared = false;
				FSourcePos SizePos;
			};
			TArray<FSymbolInfo> SymbolInfo;

			struct FPendingSplit
			{
				int32 Rule = INDEX_NONE;
				TArray<FSourcePos> SymbolPos;
			};
			TArray<FPendingSplit> PendingSplits;

			// -------------------------------------------------------------- reporting

			void Error(const TCHAR* Code, const FSourcePos& Pos, const FString& Message)
			{
				AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Error, Pos, Message);
			}

			void Warning(const TCHAR* Code, const FSourcePos& Pos, const FString& Message)
			{
				AddDiagnostic(Diagnostics, Code, EDreamCityDiagnosticSeverity::Warning, Pos, Message);
			}

			const FAstExpr& ExprAt(const int32 Index) const
			{
				return File.Exprs[Index];
			}

			// -------------------------------------------------------------- names

			int32 FindConst(const FString& Name) const
			{
				for (int32 Index = 0; Index < ConstNames.Num(); ++Index)
				{
					if (ConstNames[Index].Equals(Name, ESearchCase::CaseSensitive))
					{
						return Index;
					}
				}
				return INDEX_NONE;
			}

			int32 FindSymbol(const FString& Name) const
			{
				for (int32 Index = 0; Index < SymbolNames.Num(); ++Index)
				{
					if (SymbolNames[Index].Equals(Name, ESearchCase::CaseSensitive))
					{
						return Index;
					}
				}
				return INDEX_NONE;
			}

			void DeclareSymbol(const FString& Name, const FSourcePos& Pos)
			{
				if (FindSymbol(Name) != INDEX_NONE)
				{
					return;
				}
				for (const FString& Existing : SymbolNames)
				{
					if (Existing.Equals(Name, ESearchCase::IgnoreCase))
					{
						Error(Codes::DuplicateName, Pos, FString::Printf(TEXT("%s differs from %s only in case; symbols must differ in more than that"), *Name, *Existing));
						break;
					}
				}
				if (!Name.IsEmpty() && !FChar::IsUpper(Name[0]))
				{
					Warning(Codes::SymbolCase, Pos, FString::Printf(TEXT("rule symbols are PascalCase; %s starts in lower case"), *Name));
				}
				FDreamCityGrammarSymbol& Symbol = IR->Symbols.AddDefaulted_GetRef();
				Symbol.Name = FName(Name);
				Symbol.Line = Pos.Line;
				Symbol.Column = Pos.Column;
				SymbolNames.Add(Name);
				SymbolInfo.AddDefaulted();
			}

			// -------------------------------------------------------------- expressions

			int32 Emit(const EDreamCityExprOp Op, const int32 A = INDEX_NONE, const int32 B = INDEX_NONE, const int32 C = INDEX_NONE)
			{
				FDreamCityExprNode& Node = IR->Expressions.AddDefaulted_GetRef();
				Node.Op = Op;
				Node.A = A;
				Node.B = B;
				Node.C = C;
				return IR->Expressions.Num() - 1;
			}

			int32 EmitConstant(const double Value)
			{
				const int32 Index = Emit(EDreamCityExprOp::Constant);
				IR->Expressions[Index].Value = Value;
				return Index;
			}

			bool Allow(const bool bAllowed, const FSourcePos& Pos, const TCHAR* What, const FAllowed& Allowed)
			{
				if (!bAllowed)
				{
					Error(Codes::NotConstant, Pos, FString::Printf(TEXT("%s cannot be used %s"), What, Allowed.Where));
				}
				return bAllowed;
			}

			void DimensionError(const FSourcePos& Pos, const FString& Message)
			{
				Error(Codes::Dimension, Pos, Message);
			}

			int32 CompileAs(const int32 Ast, const FAllowed& Allowed, const EDim Want, const TCHAR* What)
			{
				EDim Dim = EDim::Error;
				const int32 Node = CompileExpr(Ast, Allowed, Dim);
				if (Node != INDEX_NONE && Dim != Want && Dim != EDim::Any && Dim != EDim::Error)
				{
					DimensionError(ExprAt(Ast).Pos, FString::Printf(TEXT("%s must be %s, but this is %s"), What, DimName(Want), DimName(Dim)));
				}
				return Node;
			}

			int32 CompileExpr(const int32 AstIndex, const FAllowed& Allowed, EDim& Dim)
			{
				Dim = EDim::Error;
				if (!File.Exprs.IsValidIndex(AstIndex))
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
					Error(Codes::WrongArgument, Expr.Pos, TEXT("a string is not a value here"));
					return INDEX_NONE;

				case EAstExpr::Tuple:
					Error(Codes::WrongArgument, Expr.Pos, TEXT("a tuple is not a value here"));
					return INDEX_NONE;

				case EAstExpr::Name:
				{
					const int32 Const = FindConst(Expr.Text);
					if (Const != INDEX_NONE)
					{
						if (Const >= Allowed.Consts)
						{
							Error(Codes::NotConstant, Expr.Pos, FString::Printf(TEXT("const %s cannot be used %s"), *Expr.Text, Allowed.Where));
							return INDEX_NONE;
						}
						Dim = ConstDims[Const];
						const int32 Node = Emit(EDreamCityExprOp::Const);
						IR->Expressions[Node].Index = Const;
						return Node;
					}
					if (FindSymbol(Expr.Text) != INDEX_NONE)
					{
						Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s is a rule symbol, not a value"), *Expr.Text));
					}
					else if (Expr.Text == TEXT("lot") || Expr.Text == TEXT("scope") || Expr.Text == TEXT("edge") || Expr.Text == TEXT("Kit"))
					{
						Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s needs a member, as in lot.height or scope.size.x"), *Expr.Text));
					}
					else
					{
						Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("unknown name %s"), *Expr.Text));
					}
					return INDEX_NONE;
				}

				case EAstExpr::Member:
					return CompileMember(AstIndex, Allowed, Dim);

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

			int32 CompileBinary(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim)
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

			int32 CompileMember(const int32 AstIndex, const FAllowed& Allowed, EDim& Dim)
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
				const FSourcePos Pos = Base.Pos;
				if (Base.Kind != EAstExpr::Name)
				{
					Error(Codes::UnknownName, Pos, TEXT("only lot, scope, edge and Kit have members"));
					return INDEX_NONE;
				}
				Parts.Insert(Base.Text, 0);
				const FString& Root = Parts[0];
				const FString Joined = FString::Join(Parts, TEXT("."));

				if (Root.Equals(TEXT("lot"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot, Pos, TEXT("lot.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a lot value is lot.<name>"), *Joined));
						return INDEX_NONE;
					}
					const FString& Name = Parts[1];
					if (Name == TEXT("area"))
					{
						Dim = EDim::Area;
					}
					else if (Name == TEXT("frontage") || Name == TEXT("depth") || Name == TEXT("height") || Name == TEXT("clearance"))
					{
						Dim = EDim::Length;
					}
					else if (Name == TEXT("floors") || Name == TEXT("seed"))
					{
						Dim = EDim::Scalar;
					}
					else if (Name == TEXT("corner") || Name == TEXT("inner") || Name == TEXT("reserved"))
					{
						Dim = EDim::Bool;
					}
					else
					{
						// Zoning may add values of its own; their unit is not known here.
						Dim = EDim::Any;
					}
					const int32 Node = Emit(EDreamCityExprOp::LotValue);
					IR->Expressions[Node].Name = FName(Name);
					return Node;
				}

				if (Root.Equals(TEXT("scope"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bScope, Pos, TEXT("scope.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() == 3 && Parts[1].Equals(TEXT("size"), ESearchCase::CaseSensitive))
					{
						const int32 Axis = Parts[2].Equals(TEXT("x"), ESearchCase::CaseSensitive) ? 0 : Parts[2].Equals(TEXT("y"), ESearchCase::CaseSensitive) ? 1 : Parts[2].Equals(TEXT("z"), ESearchCase::CaseSensitive) ? 2 : INDEX_NONE;
						if (Axis != INDEX_NONE)
						{
							Dim = EDim::Length;
							const int32 Node = Emit(EDreamCityExprOp::ScopeSize);
							IR->Expressions[Node].Index = Axis;
							return Node;
						}
					}
					if (Parts.Num() == 2)
					{
						const FString& Name = Parts[1];
						EDreamCityExprOp Op = EDreamCityExprOp::Constant;
						if (Name.Equals(TEXT("index"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeIndex;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("count"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeCount;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("level"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeLevel;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("first"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeFirst;
							Dim = EDim::Bool;
						}
						else if (Name.Equals(TEXT("last"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeLast;
							Dim = EDim::Bool;
						}
						if (Op != EDreamCityExprOp::Constant)
						{
							return Emit(Op);
						}
					}
					Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a scope has size.x, size.y, size.z, index, count, level, first and last"), *Joined));
					return INDEX_NONE;
				}

				if (Root.Equals(TEXT("edge"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot, Pos, TEXT("edge.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: an edge test is edge.<Category> or edge.<tag>"), *Joined));
						return INDEX_NONE;
					}
					Dim = EDim::Bool;
					const int32 Category = CategoryIndex(Parts[1]);
					if (Category != INDEX_NONE)
					{
						const int32 Node = Emit(EDreamCityExprOp::EdgeCategory);
						IR->Expressions[Node].Index = Category;
						return Node;
					}
					const int32 Node = Emit(EDreamCityExprOp::EdgeTag);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				if (Root.Equals(TEXT("Kit"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bKit, Pos, TEXT("Kit.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() == 4 && Parts[2].Equals(TEXT("Size"), ESearchCase::CaseSensitive))
					{
						const int32 Axis = Parts[3].Equals(TEXT("x"), ESearchCase::CaseSensitive) ? 0 : Parts[3].Equals(TEXT("y"), ESearchCase::CaseSensitive) ? 1 : Parts[3].Equals(TEXT("z"), ESearchCase::CaseSensitive) ? 2 : INDEX_NONE;
						if (Axis != INDEX_NONE)
						{
							CheckKitSlot(Parts[1], Pos, false);
							Dim = EDim::Length;
							const int32 Node = Emit(EDreamCityExprOp::KitSize);
							IR->Expressions[Node].Name = FName(Parts[1]);
							IR->Expressions[Node].Index = Axis;
							return Node;
						}
					}
					if (Parts.Num() == 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s names a kit piece; its size is %s.Size.x, .y or .z"), *Joined, *Joined));
						return INDEX_NONE;
					}
					Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a kit size is Kit.<Slot>.Size.x, .y or .z"), *Joined));
					return INDEX_NONE;
				}

				Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: only lot, scope, edge and Kit have members"), *Joined));
				return INDEX_NONE;
			}

			void CheckKitSlot(const FString& Slot, const FSourcePos& Pos, const bool bAllowCategory)
			{
				if (!Kit)
				{
					return;
				}
				const FName Name(Slot);
				if (Kit->FindSlot(Name) == INDEX_NONE && (!bAllowCategory || Kit->FindCategory(Name) == INDEX_NONE))
				{
					Error(Codes::UnknownKitSlot, Pos, FString::Printf(TEXT("kit %s has no %s %s"), *Kit->Name, bAllowCategory ? TEXT("slot or category") : TEXT("slot"), *Slot));
				}
			}

			int32 CompileCall(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim)
			{
				const FAstCall& Call = File.Calls[Expr.Call];
				const FString& Name = Call.Name;
				const bool bNamedAllowed = Name == TEXT("lognormal");
				TArray<int32> Positional;
				for (const FAstArg& Arg : Call.Args)
				{
					if (Arg.bBraced)
					{
						Error(Codes::WrongArgument, Arg.Pos, FString::Printf(TEXT("%s() takes values, not braces"), *Name));
						return INDEX_NONE;
					}
					if (!Arg.Name.IsEmpty() && !bNamedAllowed)
					{
						Error(Codes::UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s() takes its arguments in order, without names"), *Name));
						return INDEX_NONE;
					}
					Positional.Add(Arg.Expr);
				}
				const auto Count = [this, &Call, &Name](const int32 Min, const int32 Max)
				{
					if (Call.Args.Num() < Min || Call.Args.Num() > Max)
					{
						Error(Codes::WrongArgument, Call.Pos, Min == Max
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
						Error(Codes::MissingArgument, Call.Pos, TEXT("lognormal() needs a Median and a Spread"));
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
						Error(Codes::WrongArgument, Range.Pos, TEXT("Clamp takes two values, as in Clamp = (20m, 200m)"));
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

				if (Name == TEXT("skew") || Name == TEXT("uniform"))
				{
					Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("%s belongs after '~' in a range, as in 5m .. 9m ~ skew(1.6)"), *Name));
					return INDEX_NONE;
				}
				if (Name == TEXT("noise") || Name == TEXT("dist") || Name == TEXT("inside") || Name == TEXT("east") || Name == TEXT("west"))
				{
					Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("%s() is a layout function and is not available in grammars"), *Name));
					return INDEX_NONE;
				}
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown function %s()"), *Name));
				return INDEX_NONE;
			}

			bool FoldConstant(const int32 Node, double& Out) const
			{
				if (!IR->Expressions.IsValidIndex(Node))
				{
					return false;
				}
				const FDreamCityExprNode& Expr = IR->Expressions[Node];
				double A = 0;
				double B = 0;
				switch (Expr.Op)
				{
				case EDreamCityExprOp::Constant:
					Out = Expr.Value;
					return true;
				case EDreamCityExprOp::Negate:
					if (!FoldConstant(Expr.A, A))
					{
						return false;
					}
					Out = -A;
					return true;
				case EDreamCityExprOp::Add:
				case EDreamCityExprOp::Subtract:
				case EDreamCityExprOp::Multiply:
				case EDreamCityExprOp::Divide:
					if (!FoldConstant(Expr.A, A) || !FoldConstant(Expr.B, B))
					{
						return false;
					}
					Out = Expr.Op == EDreamCityExprOp::Add ? A + B : Expr.Op == EDreamCityExprOp::Subtract ? A - B : Expr.Op == EDreamCityExprOp::Multiply ? A * B : (B != 0 ? A / B : 0.0);
					return true;
				default:
					return false;
				}
			}

			// -------------------------------------------------------------- arguments

			bool Bind(const FAstCall& Call, const std::initializer_list<const TCHAR*> Params, TArray<const FAstArg*>& Out)
			{
				const TArray<const TCHAR*> Names(Params);
				Out.Init(nullptr, Names.Num());
				int32 Next = 0;
				bool bOk = true;
				for (const FAstArg& Arg : Call.Args)
				{
					int32 Slot = INDEX_NONE;
					if (Arg.Name.IsEmpty())
					{
						while (Next < Names.Num() && Out[Next])
						{
							++Next;
						}
						Slot = Next++;
						if (Slot >= Names.Num())
						{
							Error(Codes::UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s takes at most %d argument%s"), *Call.Name, Names.Num(), Names.Num() == 1 ? TEXT("") : TEXT("s")));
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
							Error(Codes::UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s has no argument %s; it takes %s"), *Call.Name, *Arg.Name, *JoinWords(Names)));
							bOk = false;
							continue;
						}
					}
					if (Out[Slot])
					{
						Error(Codes::DuplicateArgument, Arg.Pos, FString::Printf(TEXT("%s's %s is given twice"), *Call.Name, Names[Slot]));
						bOk = false;
						continue;
					}
					Out[Slot] = &Arg;
				}
				return bOk;
			}

			/** A bare word from a fixed set, such as an axis; INDEX_NONE (reported) if it is not one of them. */
			int32 ReadWord(const FAstArg* Arg, const std::initializer_list<const TCHAR*> Words, const TCHAR* What)
			{
				const TArray<const TCHAR*> Choices(Words);
				if (Arg && !Arg->bBraced && File.Exprs.IsValidIndex(Arg->Expr) && ExprAt(Arg->Expr).Kind == EAstExpr::Name)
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
				Error(Codes::WrongArgument, Arg ? Arg->Pos : FSourcePos(), FString::Printf(TEXT("%s is %s"), What, *JoinWords(Choices)));
				return INDEX_NONE;
			}

			bool ReadString(const FAstArg* Arg, const TCHAR* What, FString& Out)
			{
				if (Arg && !Arg->bBraced && File.Exprs.IsValidIndex(Arg->Expr) && ExprAt(Arg->Expr).Kind == EAstExpr::String)
				{
					Out = ExprAt(Arg->Expr).Text;
					return true;
				}
				Error(Codes::WrongArgument, Arg ? Arg->Pos : FSourcePos(), FString::Printf(TEXT("%s is a string"), What));
				return false;
			}

			int32 ReadValue(const FAstArg* Arg, const FAllowed& Allowed, const EDim Want, const TCHAR* What)
			{
				if (!Arg)
				{
					return INDEX_NONE;
				}
				if (Arg->bBraced)
				{
					Error(Codes::WrongArgument, Arg->Pos, FString::Printf(TEXT("%s is %s, not a braced list"), What, DimName(Want)));
					return INDEX_NONE;
				}
				return CompileAs(Arg->Expr, Allowed, Want, What);
			}

			/** X, Y and Z given one by one, or as one tuple in the first place. */
			bool ReadVector(const FAstCall& Call, TArray<const FAstArg*>& Bound, TArray<int32>& OutAsts)
			{
				OutAsts.Init(INDEX_NONE, 3);
				if (Bound[0] && !Bound[0]->bBraced && !Bound[1] && !Bound[2] && File.Exprs.IsValidIndex(Bound[0]->Expr) && ExprAt(Bound[0]->Expr).Kind == EAstExpr::Tuple)
				{
					const FAstExpr& Tuple = ExprAt(Bound[0]->Expr);
					if (Tuple.Children.Num() != 3)
					{
						Error(Codes::WrongArgument, Tuple.Pos, FString::Printf(TEXT("%s takes (x, y, z)"), *Call.Name));
						return false;
					}
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						OutAsts[Axis] = Tuple.Children[Axis];
					}
					return true;
				}
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					if (Bound[Axis])
					{
						if (Bound[Axis]->bBraced)
						{
							Error(Codes::WrongArgument, Bound[Axis]->Pos, FString::Printf(TEXT("%s takes values, not braces"), *Call.Name));
							return false;
						}
						OutAsts[Axis] = Bound[Axis]->Expr;
					}
				}
				return true;
			}

			// -------------------------------------------------------------- the header

			void Header()
			{
				if (GrammarAst.Header == INDEX_NONE)
				{
					return;
				}
				const FAstCall& Call = File.Calls[GrammarAst.Header];
				TArray<const FAstArg*> Bound;
				Bind(Call, { TEXT("Kit"), TEXT("Modulus"), TEXT("Palette"), TEXT("MinFrontage") }, Bound);
				if (Bound[0])
				{
					ReadString(Bound[0], TEXT("Kit"), IR->Kit);
				}
				if (Bound[2])
				{
					ReadString(Bound[2], TEXT("Palette"), IR->Palette);
				}
				FAllowed Plain;
				Plain.Where = TEXT("in the grammar's header, which takes plain values");
				for (const int32 Slot : { 1, 3 })
				{
					if (!Bound[Slot])
					{
						continue;
					}
					const int32 Node = ReadValue(Bound[Slot], Plain, EDim::Length, Slot == 1 ? TEXT("Modulus") : TEXT("MinFrontage"));
					double Value = 0;
					if (Node != INDEX_NONE && !FoldConstant(Node, Value))
					{
						Error(Codes::NotConstant, Bound[Slot]->Pos, TEXT("the grammar's header takes plain values"));
					}
					(Slot == 1 ? IR->Modulus : IR->MinFrontage) = Value;
				}
			}

			// -------------------------------------------------------------- rules

			static FAllowed InRule()
			{
				FAllowed Allowed;
				Allowed.bScope = true;
				Allowed.bLot = true;
				Allowed.bRandom = true;
				Allowed.bKit = true;
				Allowed.Consts = MAX_int32;
				return Allowed;
			}

			void CompileRule(const FAstRule& Ast)
			{
				const int32 SymbolIndex = FindSymbol(Ast.Symbol);
				const int32 RuleIndex = IR->Rules.AddDefaulted();
				IR->Symbols[SymbolIndex].Rules.Add(RuleIndex);
				{
					FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
					Rule.Symbol = SymbolIndex;
					Rule.Line = Ast.Pos.Line;
					Rule.Column = Ast.Pos.Column;
					Rule.TailLine = Ast.TailPos.Line;
					Rule.TailColumn = Ast.TailPos.Column;
				}
				const FAllowed Allowed = InRule();

				for (const FAstAttr& Attr : Ast.Attrs)
				{
					FSymbolInfo& Info = SymbolInfo[SymbolIndex];
					if (Attr.Name.Equals(TEXT("Size"), ESearchCase::CaseSensitive))
					{
						if (Info.bSizeDeclared)
						{
							Error(Codes::ConflictingSize, Attr.Pos, FString::Printf(TEXT("%s's Size is already given at line %d; give it once"), *Ast.Symbol, Info.SizePos.Line));
							continue;
						}
						Info.bSizeDeclared = true;
						Info.SizePos = Attr.Pos;
						if (Attr.bAuto)
						{
							IR->Symbols[SymbolIndex].bSizeAuto = true;
						}
						else if (Attr.Value == INDEX_NONE)
						{
							Error(Codes::MissingArgument, Attr.Pos, TEXT("Size needs a value: a length, or auto"));
						}
						else
						{
							IR->Symbols[SymbolIndex].Size = CompileAs(Attr.Value, Allowed, EDim::Length, TEXT("Size"));
						}
					}
					else if (Attr.Name.Equals(TEXT("Scalable"), ESearchCase::CaseSensitive))
					{
						bool bScalable = true;
						if (Attr.Value != INDEX_NONE)
						{
							const int32 Node = CompileAs(Attr.Value, FAllowed(), EDim::Bool, TEXT("Scalable"));
							double Value = 0;
							if (Node != INDEX_NONE && !FoldConstant(Node, Value))
							{
								Error(Codes::NotConstant, Attr.Pos, TEXT("Scalable is true or false"));
							}
							bScalable = Value != 0;
						}
						IR->Symbols[SymbolIndex].bScalable |= bScalable;
					}
					else
					{
						Error(Codes::UnknownArgument, Attr.Pos, FString::Printf(TEXT("a rule's attributes are Size and Scalable, not %s"), *Attr.Name));
					}
				}

				if (Ast.Condition != INDEX_NONE)
				{
					const int32 Condition = CompileAs(Ast.Condition, Allowed, EDim::Bool, TEXT("a when condition"));
					IR->Rules[RuleIndex].Condition = Condition;
				}

				for (const int32 Call : Ast.Ops)
				{
					FDreamCityGrammarOp Op;
					if (CompileOp(File.Calls[Call], Op))
					{
						IR->Rules[RuleIndex].Ops.Add(MoveTemp(Op));
					}
				}

				switch (Ast.Tail)
				{
				case EAstTail::None:
					IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::None;
					break;
				case EAstTail::Nil:
					IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Nil;
					break;
				case EAstTail::Successors:
					CompileSuccessors(Ast, RuleIndex);
					break;
				case EAstTail::Weighted:
					CompileWeighted(Ast, RuleIndex);
					break;
				case EAstTail::Comp:
					CompileComp(Ast, RuleIndex);
					break;
				case EAstTail::Split:
					CompileSplit(Ast, RuleIndex);
					break;
				case EAstTail::Terminal:
					CompileTerminal(Ast, RuleIndex);
					break;
				}
			}

			bool CompileOp(const FAstCall& Call, FDreamCityGrammarOp& Op)
			{
				Op.Line = Call.Pos.Line;
				Op.Column = Call.Pos.Column;
				const FAllowed Allowed = InRule();
				TArray<const FAstArg*> Bound;
				const FString& Name = Call.Name;

				if (Name == TEXT("setback"))
				{
					Op.Kind = EDreamCityOpKind::Setback;
					if (!Bind(Call, { TEXT("Street"), TEXT("Sides"), TEXT("Rear") }, Bound))
					{
						return false;
					}
					for (int32 Slot = 0; Slot < 3; ++Slot)
					{
						Op.Args.Add(ReadValue(Bound[Slot], Allowed, EDim::Length, Slot == 0 ? TEXT("Street") : Slot == 1 ? TEXT("Sides") : TEXT("Rear")));
					}
					return true;
				}
				if (Name == TEXT("extrude") || Name == TEXT("offset") || Name == TEXT("taper"))
				{
					const bool bTaper = Name == TEXT("taper");
					Op.Kind = Name == TEXT("extrude") ? EDreamCityOpKind::Extrude : Name == TEXT("offset") ? EDreamCityOpKind::Offset : EDreamCityOpKind::Taper;
					const TCHAR* Param = Name == TEXT("extrude") ? TEXT("Height") : Name == TEXT("offset") ? TEXT("Distance") : TEXT("Top");
					if (!Bind(Call, { Param }, Bound))
					{
						return false;
					}
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("%s needs %s"), *Name, bTaper ? TEXT("a factor, as in taper(Top = 0.7)") : TEXT("a length")));
						return false;
					}
					Op.Args.Add(ReadValue(Bound[0], Allowed, bTaper ? EDim::Scalar : EDim::Length, Param));
					return Op.Args[0] != INDEX_NONE;
				}
				if (Name == TEXT("translate") || Name == TEXT("size"))
				{
					const bool bSize = Name == TEXT("size");
					Op.Kind = bSize ? EDreamCityOpKind::Size : EDreamCityOpKind::Translate;
					TArray<int32> Asts;
					if (!Bind(Call, { TEXT("X"), TEXT("Y"), TEXT("Z") }, Bound) || !ReadVector(Call, Bound, Asts))
					{
						return false;
					}
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						if (Asts[Axis] == INDEX_NONE)
						{
							Op.Args.Add(INDEX_NONE);
							continue;
						}
						EDim Dim = EDim::Error;
						const int32 Node = CompileExpr(Asts[Axis], Allowed, Dim);
						Op.Args.Add(Node);
						// size() takes a length or a factor per axis; translate() only lengths.
						if (bSize && Dim == EDim::Scalar)
						{
							Op.Flags |= 1 << Axis;
						}
						else if (Node != INDEX_NONE && Dim != EDim::Length && Dim != EDim::Any && Dim != EDim::Error)
						{
							DimensionError(ExprAt(Asts[Axis]).Pos, FString::Printf(TEXT("%s's components are %s, not %s"), *Name, bSize ? TEXT("lengths or factors") : TEXT("lengths"), DimName(Dim)));
						}
					}
					return true;
				}
				if (Name == TEXT("rotate"))
				{
					Op.Kind = EDreamCityOpKind::Rotate;
					if (!Bind(Call, { TEXT("Axis"), TEXT("Angle") }, Bound))
					{
						return false;
					}
					if (!Bound[0] || !Bound[1])
					{
						Error(Codes::MissingArgument, Call.Pos, TEXT("rotate needs an axis and an angle, as in rotate(Z, 15deg)"));
						return false;
					}
					const int32 Axis = ReadWord(Bound[0], { TEXT("X"), TEXT("Y"), TEXT("Z") }, TEXT("rotate's axis"));
					Op.Flags = FMath::Max(Axis, 0);
					Op.Args.Add(ReadValue(Bound[1], Allowed, EDim::Angle, TEXT("Angle")));
					return Axis != INDEX_NONE;
				}
				if (Name == TEXT("roof"))
				{
					return CompileRoof(Call, Op);
				}
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown operator %s"), *Name));
				return false;
			}

			bool CompileRoof(const FAstCall& Call, FDreamCityGrammarOp& Op)
			{
				Op.Kind = EDreamCityOpKind::Roof;
				const FAllowed Allowed = InRule();
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Type"), TEXT("Pitch"), TEXT("Overhang"), TEXT("Gable") }, Bound))
				{
					return false;
				}
				enum { Flat, Gable, Hip };
				int32 Type = Hip;
				if (Bound[0])
				{
					Type = ReadWord(Bound[0], { TEXT("Flat"), TEXT("Gable"), TEXT("Hip") }, TEXT("a roof's Type"));
					if (Type == INDEX_NONE)
					{
						return false;
					}
				}
				int32 Mask = 0;
				if (Bound[3])
				{
					if (Bound[0])
					{
						Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("give a roof a Type or a Gable set, not both"));
						return false;
					}
					if (!Bound[3]->bBraced)
					{
						Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("Gable is a set of edge categories, as in Gable = { Side, Back }"));
						return false;
					}
					for (const FAstItem& Item : Bound[3]->Items)
					{
						const int32 Category = CategoryIndex(Item.Name);
						if (Category == INDEX_NONE || Category > static_cast<int32>(EDreamCityFaceCategory::Party) || Item.Value != INDEX_NONE)
						{
							Error(Codes::WrongArgument, Item.Pos, FString::Printf(TEXT("%s is not an edge category: Front, Side, Back or Party"), *Item.Name));
							return false;
						}
						Mask |= 1 << Category;
					}
				}
				if (Type == Gable)
				{
					Mask = 1 << static_cast<int32>(EDreamCityFaceCategory::Side);
				}
				if (Type == Flat)
				{
					if (Bound[1])
					{
						Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("a flat roof has no Pitch"));
						return false;
					}
					Op.Args.Add(EmitConstant(0.0));
				}
				else if (!Bound[1])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("roof needs a Pitch, as in roof(Pitch = 30deg), or Type = Flat"));
					return false;
				}
				else
				{
					Op.Args.Add(ReadValue(Bound[1], Allowed, EDim::Angle, TEXT("Pitch")));
				}
				Op.Args.Add(ReadValue(Bound[2], Allowed, EDim::Length, TEXT("Overhang")));
				Op.Flags = Mask;
				return true;
			}

			void CompileSuccessors(const FAstRule& Ast, const int32 RuleIndex)
			{
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Successors;
				for (const FAstItem& Item : Ast.Successors)
				{
					const int32 Symbol = FindSymbol(Item.Name);
					if (Symbol == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Item.Pos, FString::Printf(TEXT("%s has no rule"), *Item.Name));
						continue;
					}
					// Two copies of one successor would share one scope path, and so one identity.
					bool bRepeated = false;
					for (const FDreamCityGrammarSuccessor& Existing : IR->Rules[RuleIndex].Successors)
					{
						bRepeated |= Existing.Symbol == Symbol;
					}
					if (bRepeated)
					{
						Error(Codes::DuplicateName, Item.Pos, FString::Printf(TEXT("%s follows this rule twice"), *Item.Name));
						continue;
					}
					FDreamCityGrammarSuccessor& Successor = IR->Rules[RuleIndex].Successors.AddDefaulted_GetRef();
					Successor.Symbol = Symbol;
				}
			}

			void CompileWeighted(const FAstRule& Ast, const int32 RuleIndex)
			{
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Weighted;
				const FAllowed Allowed = InRule();
				for (const FAstItem& Item : Ast.Successors)
				{
					int32 Symbol = INDEX_NONE;
					if (!Item.bNil)
					{
						Symbol = FindSymbol(Item.Name);
						if (Symbol == INDEX_NONE)
						{
							Error(Codes::UnknownSymbol, Item.Pos, FString::Printf(TEXT("%s has no rule"), *Item.Name));
						}
					}
					if (Item.Value == INDEX_NONE)
					{
						Error(Codes::MissingArgument, Item.Pos, FString::Printf(TEXT("%s needs a weight, as in { A: 3, B: 1 }"), *Item.Name));
						continue;
					}
					const int32 Weight = CompileAs(Item.Value, Allowed, EDim::Scalar, TEXT("a weight"));
					FDreamCityGrammarSuccessor& Successor = IR->Rules[RuleIndex].Successors.AddDefaulted_GetRef();
					Successor.Symbol = Symbol;
					Successor.Weight = Weight;
				}
			}

			void CompileComp(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Comp;
				Rule.Comp.Successors.Init(INDEX_NONE, NumCategories);

				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Selector") }, Bound))
				{
					return;
				}
				const FString Selector = Bound[0] && !Bound[0]->bBraced && File.Exprs.IsValidIndex(Bound[0]->Expr) && ExprAt(Bound[0]->Expr).Kind == EAstExpr::Name
					? ExprAt(Bound[0]->Expr).Text : FString();
				if (Selector.Equals(TEXT("Edges"), ESearchCase::CaseSensitive))
				{
					Error(Codes::BadComp, Call.Pos, TEXT("comp(Edges) is not supported yet; use comp(Faces)"));
					return;
				}
				if (!Selector.Equals(TEXT("Faces"), ESearchCase::CaseSensitive))
				{
					Error(Codes::BadComp, Bound[0] ? Bound[0]->Pos : Call.Pos, TEXT("comp splits a mass into its Faces: write comp(Faces)"));
					return;
				}

				TArray<bool> Seen;
				Seen.Init(false, NumCategories);
				for (const FAstItem& Entry : Ast.CompEntries)
				{
					const int32 Category = CategoryIndex(Entry.Name);
					if (Category == INDEX_NONE)
					{
						Error(Codes::BadComp, Entry.Pos, FString::Printf(TEXT("%s is not a face category: Front, Side, Back, Party, Top or Bottom"), *Entry.Name));
						continue;
					}
					if (Seen[Category])
					{
						Error(Codes::BadComp, Entry.Pos, FString::Printf(TEXT("%s is given twice"), *Entry.Name));
						continue;
					}
					Seen[Category] = true;
					if (Category == static_cast<int32>(EDreamCityFaceCategory::Party))
					{
						Rule.Comp.bPartyMentioned = true;
					}
					if (Entry.bNil)
					{
						continue;
					}
					const FAstExpr& Symbol = ExprAt(Entry.Value);
					const int32 SymbolIndex = FindSymbol(Symbol.Text);
					if (SymbolIndex == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Symbol.Pos, FString::Printf(TEXT("%s has no rule"), *Symbol.Text));
						continue;
					}
					Rule.Comp.Successors[Category] = SymbolIndex;
				}
			}

			FSourcePos PatternPos(const FAstRule& Ast, const int32 Offset) const
			{
				if (Ast.PatternOffsets.IsValidIndex(Offset))
				{
					return Lines.At(Ast.PatternOffsets[Offset]);
				}
				return Lines.At(FMath::Max(Ast.PatternEndOffset - 1, 0));
			}

			void CompileSplit(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Split;
				FDreamCityGrammarSplit& Split = IR->Rules[RuleIndex].Split;

				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Axis"), TEXT("Override"), TEXT("Fit") }, Bound))
				{
					return;
				}
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("split needs an axis: split(X), split(Y) or split(Z)"));
					return;
				}
				const int32 Axis = ReadWord(Bound[0], { TEXT("X"), TEXT("Y"), TEXT("Z") }, TEXT("split's axis"));
				Split.Axis = static_cast<EDreamCityAxis>(FMath::Max(Axis, 0));
				if (Bound[2])
				{
					const int32 Fit = ReadWord(Bound[2], { TEXT("Center"), TEXT("Start"), TEXT("End"), TEXT("Pitch") }, TEXT("split's Fit"));
					Split.Fit = static_cast<EDreamCityFitMode>(FMath::Max(Fit, 0));
					Split.bFitGiven = true;
				}

				FString Problem;
				int32 ProblemOffset = 0;
				if (!DreamCity::Fit::Parse(Ast.Pattern, Split.Pattern, Problem, ProblemOffset))
				{
					Error(Codes::BadFitString, PatternPos(Ast, ProblemOffset), FString::Printf(TEXT("fit string: %s"), *Problem));
					return;
				}

				// Pattern symbols are FNames, which ignore case; look them up by their text as written.
				FPendingSplit& Pending = PendingSplits.AddDefaulted_GetRef();
				Pending.Rule = RuleIndex;
				TArray<FString> Written;
				for (int32 Index = 0; Index < Split.Pattern.Symbols.Num(); ++Index)
				{
					const int32 Offset = Split.Pattern.SymbolOffsets[Index];
					int32 End = Offset;
					while (End < Ast.Pattern.Len() && (FChar::IsAlnum(Ast.Pattern[End]) || Ast.Pattern[End] == TEXT('_')))
					{
						++End;
					}
					Written.Add(Ast.Pattern.Mid(Offset, End - Offset));
					const FSourcePos Pos = PatternPos(Ast, Offset);
					Pending.SymbolPos.Add(Pos);
					const int32 Symbol = FindSymbol(Written.Last());
					if (Symbol == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Pos, FString::Printf(TEXT("%s has no rule"), *Written.Last()));
					}
					Split.Symbols.Add(Symbol);
				}

				Split.Overrides.Init(INDEX_NONE, Written.Num());
				if (Bound[1])
				{
					if (!Bound[1]->bBraced)
					{
						Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("Override is a braced list of sizes, as in Override = { Post: 45cm }"));
						return;
					}
					for (const FAstItem& Item : Bound[1]->Items)
					{
						const int32 Index = Written.IndexOfByPredicate([&Item](const FString& Name) { return Name.Equals(Item.Name, ESearchCase::CaseSensitive); });
						if (Item.Value == INDEX_NONE)
						{
							Error(Codes::MissingArgument, Item.Pos, FString::Printf(TEXT("Override needs a size for %s, as in %s: 45cm"), *Item.Name, *Item.Name));
							continue;
						}
						const int32 Size = CompileAs(Item.Value, Allowed, EDim::Length, TEXT("an Override size"));
						if (Index == INDEX_NONE)
						{
							Warning(Codes::OverrideNotInPattern, Item.Pos, FString::Printf(TEXT("%s is not in this split's fit string, so its Override does nothing"), *Item.Name));
							continue;
						}
						Split.Overrides[Index] = Size;
					}
				}
			}

			void CompileTerminal(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Terminal;
				FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
				TArray<const FAstArg*> Bound;

				if (Call.Name == TEXT("geoscript"))
				{
					Error(Codes::Reserved, Call.Pos, TEXT("geoscript is reserved for a later version"));
					Rule.Tail = EDreamCityRuleTail::Nil;
					return;
				}
				if (Call.Name == TEXT("poly"))
				{
					Terminal.Kind = EDreamCityTerminalKind::Poly;
					if (Bind(Call, { TEXT("Material") }, Bound) && Bound[0])
					{
						FString Material;
						if (ReadString(Bound[0], TEXT("Material"), Material))
						{
							Terminal.Material = FName(Material);
						}
					}
					return;
				}

				Terminal.Kind = EDreamCityTerminalKind::Mesh;
				if (!Bind(Call, { TEXT("Ref"), TEXT("Fit"), TEXT("Mirror"), TEXT("Material") }, Bound))
				{
					return;
				}
				if (!Bound[0] || Bound[0]->bBraced)
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("mesh needs a kit piece, as in mesh(Kit.Wall), or an asset path"));
					return;
				}
				const FAstExpr& Ref = ExprAt(Bound[0]->Expr);
				if (Ref.Kind == EAstExpr::String)
				{
					Terminal.Asset = Ref.Text;
				}
				else if (Ref.Kind == EAstExpr::Member && ExprAt(Ref.Children[0]).Kind == EAstExpr::Name
					&& ExprAt(Ref.Children[0]).Text.Equals(TEXT("Kit"), ESearchCase::CaseSensitive))
				{
					Terminal.Slot = FName(Ref.Text);
					CheckKitSlot(Ref.Text, Ref.Pos, true);
				}
				else
				{
					Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("mesh takes a kit piece, as in mesh(Kit.Wall), or an asset path"));
					return;
				}
				if (Bound[1])
				{
					const int32 Fit = ReadWord(Bound[1], { TEXT("Stretch"), TEXT("None"), TEXT("Center"), TEXT("Tile") }, TEXT("mesh's Fit"));
					Terminal.Fit = static_cast<EDreamCityMeshFit>(FMath::Max(Fit, 0));
				}
				if (Bound[2])
				{
					Terminal.Mirror = ReadValue(Bound[2], Allowed, EDim::Bool, TEXT("Mirror"));
				}
				if (Bound[3])
				{
					FString Material;
					if (ReadString(Bound[3], TEXT("Material"), Material))
					{
						Terminal.Material = FName(Material);
					}
				}
			}

			// -------------------------------------------------------------- whole-grammar checks

			void CheckReachability()
			{
				for (const FDreamCityGrammarSymbol& Symbol : IR->Symbols)
				{
					bool bAlwaysApplies = false;
					for (const int32 RuleIndex : Symbol.Rules)
					{
						const FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
						if (bAlwaysApplies)
						{
							Warning(Codes::UnreachableRule, FSourcePos{ Rule.Line, Rule.Column },
								FString::Printf(TEXT("this rule for %s can never apply: an earlier rule for it has no when"), *Symbol.Name.ToString()));
						}
						bAlwaysApplies |= Rule.Condition == INDEX_NONE;
					}
				}
			}

			void ResolveAutoSizes()
			{
				for (int32 Index = 0; Index < IR->Symbols.Num(); ++Index)
				{
					FDreamCityGrammarSymbol& Symbol = IR->Symbols[Index];
					if (!Symbol.bSizeAuto)
					{
						continue;
					}
					const FSourcePos Pos = SymbolInfo[Index].SizePos;
					bool bTerminal = true;
					for (const int32 RuleIndex : Symbol.Rules)
					{
						const EDreamCityRuleTail Tail = IR->Rules[RuleIndex].Tail;
						bTerminal &= Tail == EDreamCityRuleTail::Terminal || Tail == EDreamCityRuleTail::Nil;
						const FDreamCityGrammarTerminal& Terminal = IR->Rules[RuleIndex].Terminal;
						if (Symbol.AutoSlot.IsNone() && Tail == EDreamCityRuleTail::Terminal && Terminal.Kind == EDreamCityTerminalKind::Mesh)
						{
							Symbol.AutoSlot = Terminal.Slot;
						}
					}
					if (!bTerminal)
					{
						Error(Codes::AutoOnNonTerminal, Pos, FString::Printf(TEXT("Size = auto measures a kit piece, but %s is not a terminal; give it a size such as Size = 3m or Size = Kit.<Slot>.Size.x"), *Symbol.Name.ToString()));
					}
					else if (Symbol.AutoSlot.IsNone())
					{
						Error(Codes::AutoOnNonTerminal, Pos, FString::Printf(TEXT("Size = auto needs a mesh(Kit.<Slot>) rule for %s to measure"), *Symbol.Name.ToString()));
					}
				}
			}

			void CheckSplitSizes()
			{
				for (const FPendingSplit& Pending : PendingSplits)
				{
					const FDreamCityGrammarSplit& Split = IR->Rules[Pending.Rule].Split;
					for (int32 Index = 0; Index < Split.Symbols.Num(); ++Index)
					{
						const int32 Symbol = Split.Symbols[Index];
						if (Symbol == INDEX_NONE || Split.Overrides[Index] != INDEX_NONE)
						{
							continue;
						}
						const FDreamCityGrammarSymbol& Info = IR->Symbols[Symbol];
						if (Info.Size == INDEX_NONE && !Info.bSizeAuto)
						{
							Error(Codes::MissingSize, Pending.SymbolPos[Index], FString::Printf(TEXT("%s is placed by a split but has no Size; give it Size = <length>, Size = auto or an Override"), *Info.Name.ToString()));
						}
					}
				}
			}
		};
	}

	FDreamCityDcgResult Compile(const FStringView Source, const FString& FileName, const FDreamCityKit* Kit)
	{
		FDreamCityDcgResult Result;
		const FLineTable Lines(Source);
		TArray<FToken> Tokens = Lex(Source, Lines, Result.Diagnostics);
		const FAstFile File = Parse(MoveTemp(Tokens), Result.Diagnostics);

		for (const FAstImport& Import : File.Imports)
		{
			Result.Imports.Add(Import.Path);
			AddDiagnostic(Result.Diagnostics, Codes::ImportNotResolved, EDreamCityDiagnosticSeverity::Warning, Import.Pos,
				FString::Printf(TEXT("imports are recorded but not resolved yet: %s"), *Import.Path));
		}

		// Meaning is checked once the text parses: a rule that failed to parse would make every use of its symbol an
		// error of its own.
		const bool bParsed = !Result.HasErrors();
		for (const FAstGrammar& Grammar : File.Grammars)
		{
			if (Result.Find(FName(Grammar.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Grammar.Pos,
					FString::Printf(TEXT("grammar %s is defined twice"), *Grammar.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Grammar.Name);
			IR.SourceFile = FileName;
			if (bParsed)
			{
				FChecker Checker(File, Grammar, Kit, Lines, Result.Diagnostics);
				Checker.Run(IR);
			}
		}

		Result.Diagnostics.StableSort([](const FDreamCityDiagnostic& A, const FDreamCityDiagnostic& B)
		{
			return A.Line != B.Line ? A.Line < B.Line : A.Column < B.Column;
		});
		return Result;
	}
}

bool FDreamCityDcgResult::HasErrors() const
{
	for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			return true;
		}
	}
	return false;
}

const FDreamCityGrammarIR* FDreamCityDcgResult::Find(const FName Grammar) const
{
	for (const FDreamCityGrammarIR& IR : Grammars)
	{
		if (IR.Name == Grammar)
		{
			return &IR;
		}
	}
	return nullptr;
}
