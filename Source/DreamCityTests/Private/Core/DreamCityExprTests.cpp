// Copyright DreamMoon. All Rights Reserved.

// Expressions shared by cities and buildings: arithmetic and logic evaluated alike everywhere, names answered by the
// host, draws taken from the host's stream in a fixed order, and a division by zero reported and survived.

#include "DreamCityExpr.h"
#include "DreamCityRandom.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityExprTests
{
	/** A host where lot.<name> is looked up in a map, and every other name is 0. */
	struct FTestHost final : IDreamCityExprHost
	{
		TMap<FName, double> Values;
		FDreamCityRandom Stream;
		int32 Divisions = 0;

		explicit FTestHost(const uint64 Seed)
			: Stream(Seed)
		{
		}

		virtual double Leaf(const FDreamCityExprNode& Node, TFunctionRef<double(int32)> Arg) override
		{
			return Node.Op == EDreamCityExprOp::LotValue ? Values.FindRef(Node.Name) : 0.0;
		}

		virtual FDreamCityRandom& Random() override
		{
			return Stream;
		}

		virtual void DivisionByZero() override
		{
			++Divisions;
		}
	};
}

using namespace DreamCityExprTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExprTest, "DreamCity.Core.Expressions.EvaluateAlikeAndAskTheirHostForNamesAndDraws",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityExprTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCityExprNode> Nodes;
	FDreamCityExprBuilder Build(Nodes);

	// lot.height > 20m ? lot.height * 2 : 5m
	const int32 Height = Build.Named(EDreamCityExprOp::LotValue, TEXT("height"));
	const int32 Tall = Build.Op(EDreamCityExprOp::Greater, Height, Build.Constant(2000));
	const int32 Twice = Build.Op(EDreamCityExprOp::Multiply, Build.Named(EDreamCityExprOp::LotValue, TEXT("height")), Build.Constant(2));
	const int32 Choice = Build.Op(EDreamCityExprOp::Select, Tall, Twice, Build.Constant(500));

	FTestHost Host(7);
	Host.Values.Add(TEXT("height"), 3000);
	TestEqual(TEXT("a tall lot doubles"), DreamCity::Evaluate(Nodes, Choice, Host), 6000.0);
	Host.Values.Add(TEXT("height"), 1000);
	TestEqual(TEXT("a low one takes 5 m"), DreamCity::Evaluate(Nodes, Choice, Host), 500.0);

	// clamp(lerp(10, 30, 0.25), 0, 12) and friends.
	const int32 Lerp = Build.Op(EDreamCityExprOp::Lerp, Build.Constant(10), Build.Constant(30), Build.Constant(0.25));
	TestEqual(TEXT("lerp"), DreamCity::Evaluate(Nodes, Lerp, Host), 15.0);
	TestEqual(TEXT("clamp"), DreamCity::Evaluate(Nodes, Build.Op(EDreamCityExprOp::Clamp, Lerp, Build.Constant(0), Build.Constant(12)), Host), 12.0);
	TestEqual(TEXT("round"), DreamCity::Evaluate(Nodes, Build.Op(EDreamCityExprOp::Round, Build.Constant(2.5)), Host), 3.0);

	// Two draws in one expression come out of the host's stream in order: the left one first.
	const int32 Pair = Build.Op(EDreamCityExprOp::Subtract, Build.Range(0, 1), Build.Range(0, 1));
	FTestHost First(42);
	FDreamCityRandom Reference(42);
	const double A = Reference.Fraction();
	const double B = Reference.Fraction();
	TestEqual(TEXT("left draw first, to the bit"), DreamCity::Evaluate(Nodes, Pair, First), A - B);

	// A division by zero is reported and gives 0.
	TestEqual(TEXT("x / 0 is 0"), DreamCity::Evaluate(Nodes, Build.Op(EDreamCityExprOp::Divide, Build.Constant(1), Build.Constant(0)), Host), 0.0);
	TestEqual(TEXT("and reported"), Host.Divisions, 1);
	TestEqual(TEXT("no expression is 0"), DreamCity::Evaluate(Nodes, INDEX_NONE, Host), 0.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
