// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityExpr.h"

#include "DreamCityRandom.h"

namespace DreamCity
{
	double Evaluate(const TConstArrayView<FDreamCityExprNode> Nodes, const int32 Index, IDreamCityExprHost& Host)
	{
		if (!Nodes.IsValidIndex(Index))
		{
			return 0;
		}
		const FDreamCityExprNode& Node = Nodes[Index];
		const auto Arg = [&Nodes, &Host](const int32 Child)
		{
			return Evaluate(Nodes, Child, Host);
		};
		switch (Node.Op)
		{
		case EDreamCityExprOp::Constant:
			return Node.Value;
		case EDreamCityExprOp::Negate:
			return -Arg(Node.A);
		case EDreamCityExprOp::Not:
			return Arg(Node.A) != 0 ? 0.0 : 1.0;
		case EDreamCityExprOp::Add:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			return Left + Right;
		}
		case EDreamCityExprOp::Subtract:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			return Left - Right;
		}
		case EDreamCityExprOp::Multiply:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			return Left * Right;
		}
		case EDreamCityExprOp::Divide:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			if (Right == 0)
			{
				Host.DivisionByZero();
				return 0;
			}
			return Left / Right;
		}
		case EDreamCityExprOp::Less:
		case EDreamCityExprOp::LessEqual:
		case EDreamCityExprOp::Greater:
		case EDreamCityExprOp::GreaterEqual:
		case EDreamCityExprOp::Equal:
		case EDreamCityExprOp::NotEqual:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			bool bResult = false;
			switch (Node.Op)
			{
			case EDreamCityExprOp::Less:
				bResult = Left < Right;
				break;
			case EDreamCityExprOp::LessEqual:
				bResult = Left <= Right;
				break;
			case EDreamCityExprOp::Greater:
				bResult = Left > Right;
				break;
			case EDreamCityExprOp::GreaterEqual:
				bResult = Left >= Right;
				break;
			case EDreamCityExprOp::Equal:
				bResult = Left == Right;
				break;
			default:
				bResult = Left != Right;
				break;
			}
			return bResult ? 1.0 : 0.0;
		}
		case EDreamCityExprOp::And:
			return Arg(Node.A) != 0 && Arg(Node.B) != 0 ? 1.0 : 0.0;
		case EDreamCityExprOp::Or:
			return Arg(Node.A) != 0 || Arg(Node.B) != 0 ? 1.0 : 0.0;
		case EDreamCityExprOp::Select:
			return Arg(Node.A) != 0 ? Arg(Node.B) : Arg(Node.C);
		case EDreamCityExprOp::Range:
		{
			const double Low = Arg(Node.A);
			const double High = Arg(Node.B);
			const double Skew = Node.C != INDEX_NONE ? Arg(Node.C) : 1.0;
			double Draw = Host.Random().Fraction();
			if (Skew != 1.0)
			{
				Draw = FMath::Pow(Draw, FMath::Max(Skew, 1e-6));
			}
			return Low + (High - Low) * Draw;
		}
		case EDreamCityExprOp::LogNormal:
		{
			const double Median = Arg(Node.A);
			const double Spread = Arg(Node.B);
			FDreamCityRandom& Random = Host.Random();
			// Box-Muller from two draws of the stream.
			const double First = FMath::Max(Random.Fraction(), 1e-12);
			const double Second = Random.Fraction();
			const double Normal = FMath::Sqrt(-2.0 * FMath::Loge(First)) * FMath::Cos(2.0 * UE_DOUBLE_PI * Second);
			return Median * FMath::Exp(Spread * Normal);
		}
		case EDreamCityExprOp::Minimum:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			return FMath::Min(Left, Right);
		}
		case EDreamCityExprOp::Maximum:
		{
			const double Left = Arg(Node.A);
			const double Right = Arg(Node.B);
			return FMath::Max(Left, Right);
		}
		case EDreamCityExprOp::Clamp:
		{
			const double Value = Arg(Node.A);
			const double Low = Arg(Node.B);
			const double High = Arg(Node.C);
			return FMath::Clamp(Value, Low, High);
		}
		case EDreamCityExprOp::Lerp:
		{
			const double From = Arg(Node.A);
			const double To = Arg(Node.B);
			const double Alpha = Arg(Node.C);
			return From + (To - From) * Alpha;
		}
		case EDreamCityExprOp::Floor:
			return FMath::FloorToDouble(Arg(Node.A));
		case EDreamCityExprOp::Ceil:
			return FMath::CeilToDouble(Arg(Node.A));
		case EDreamCityExprOp::Round:
			return FMath::FloorToDouble(Arg(Node.A) + 0.5);
		case EDreamCityExprOp::Abs:
			return FMath::Abs(Arg(Node.A));
		default:
			return Host.Leaf(Node, Arg);
		}
	}
}

int32 FDreamCityExprBuilder::Constant(const double Value)
{
	FDreamCityExprNode& Node = Nodes.AddDefaulted_GetRef();
	Node.Op = EDreamCityExprOp::Constant;
	Node.Value = Value;
	return Nodes.Num() - 1;
}

int32 FDreamCityExprBuilder::Named(const EDreamCityExprOp InOp, const FName Name, const int32 Index)
{
	FDreamCityExprNode& Node = Nodes.AddDefaulted_GetRef();
	Node.Op = InOp;
	Node.Name = Name;
	Node.Index = Index;
	return Nodes.Num() - 1;
}

int32 FDreamCityExprBuilder::Op(const EDreamCityExprOp InOp, const int32 A, const int32 B, const int32 C)
{
	FDreamCityExprNode& Node = Nodes.AddDefaulted_GetRef();
	Node.Op = InOp;
	Node.A = A;
	Node.B = B;
	Node.C = C;
	return Nodes.Num() - 1;
}

int32 FDreamCityExprBuilder::Range(const double Low, const double High, const double Skew)
{
	const int32 A = Constant(Low);
	const int32 B = Constant(High);
	return Op(EDreamCityExprOp::Range, A, B, Skew != 1.0 ? Constant(Skew) : INDEX_NONE);
}

int32 FDreamCityExprBuilder::Noise(const double Scale, const int32 Octaves)
{
	const int32 A = Constant(Scale);
	const int32 B = Constant(Octaves);
	return Op(EDreamCityExprOp::Noise, A, B);
}
