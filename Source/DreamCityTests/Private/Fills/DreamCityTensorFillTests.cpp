// Copyright DreamMoon. All Rights Reserved.

// Tensor fills: streets in a block between two curved roads run along and across them and never leave it; a named
// field turns them as it runs; identities and points come out the same to the bit, whatever the seed or the class;
// a round block gets ring streets that close on themselves; and drawings of them, for a person to look at.

#include "DreamCityFills.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTensorFillTests
{
	FDreamCityFillFrame TensorFrame(const TArray<FVector2D>& Polygon, const FVector2D& Axis)
	{
		FDreamCityFillFrame Frame;
		Frame.District = FDreamCityId(EDreamCityIdKind::District, 0xD157);
		Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACE);
		Frame.Polygon = Polygon;
		Frame.Anchor = Polygon[0];
		Frame.Axis = Axis;
		Frame.Seed = 1337;
		return Frame;
	}

	/** A quarter of a ring, 200 m to 500 m from the origin, counter-clockwise from (200 m, 0): two curved roads and two
	 *  straight ones running out from the centre. */
	TArray<FVector2D> QuarterRing()
	{
		constexpr int32 Steps = 24;
		TArray<FVector2D> Ring;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const double Angle = UE_DOUBLE_HALF_PI * Step / Steps;
			Ring.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 50000.0);
		}
		for (int32 Step = Steps; Step >= 0; --Step)
		{
			const double Angle = UE_DOUBLE_HALF_PI * Step / Steps;
			Ring.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 20000.0);
		}
		// Start at the inner end of the road along X, so the frame's anchor is a corner.
		Ring.Insert(Ring.Pop(), 0);
		return Ring;
	}

	bool InBlock(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double OffOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Along = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0);
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Best;
	}

	/** Degrees between a direction and the nearer of two lines at right angles. */
	double OffCross(const FVector2D& Direction, const FVector2D& Line)
	{
		const FVector2D Across(-Line.Y, Line.X);
		const double Along = FMath::Abs(FVector2D::DotProduct(Direction, Line));
		const double Over = FMath::Abs(FVector2D::DotProduct(Direction, Across));
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FMath::Max(Along, Over), 0.0, 1.0)));
	}

	bool SameToTheBit(const FDreamCityFillResult& A, const FDreamCityFillResult& B)
	{
		bool bSame = A.Roads.Num() == B.Roads.Num();
		for (int32 Index = 0; bSame && Index < A.Roads.Num(); ++Index)
		{
			bSame = A.Roads[Index].ParentEdge == B.Roads[Index].ParentEdge && A.Roads[Index].Points == B.Roads[Index].Points;
		}
		return bSame;
	}

	void DrawTensor(FAutomationTestBase& Test, const TCHAR* Name, const TArray<FVector2D>& Outline, const TArray<TArray<FVector2D>>& Field, const FDreamCityFillResult& Result)
	{
		using namespace DreamCityTests;
		TArray<FSvgLayer> Layers;
		FSvgLayer& Ground = Layers.AddDefaulted_GetRef();
		Ground.Fill = TEXT("#ece6d8");
		Ground.Stroke = TEXT("#1d2026");
		Ground.StrokeWidth = 2.0;
		Ground.Polygons.Add(Outline);
		FSvgLayer& Lines = Layers.AddDefaulted_GetRef();
		Lines.Stroke = TEXT("#7f9bb0");
		Lines.StrokeWidth = 2.0;
		Lines.Lines = Field;
		FSvgLayer& Streets = Layers.AddDefaulted_GetRef();
		Streets.Stroke = TEXT("#4a4f57");
		Streets.StrokeWidth = 1.2;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			Streets.Lines.Add(Road.Points);
		}
		Test.TestTrue(FString::Printf(TEXT("%s drawn"), Name), WriteSvg(DrawingPath(Name), Layers, 900.0, 1500.0));
	}
}

using namespace DreamCityTensorFillTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTensorCurvedTest, "DreamCity.Fills.Tensor.StreetsRunAlongAndAcrossCurvedRoadsAndStayInTheBlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTensorCurvedTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Block = QuarterRing();
	FDreamCityTensorSettings Settings;
	Settings.Spacing = 6000;
	const FDreamCityFillResult Result = FillTensor(TensorFrame(Block, FVector2D(1, 0)), Settings);
	if (!TestTrue(FString::Printf(TEXT("streets are laid (%d)"), Result.Roads.Num()), Result.Roads.Num() >= 8))
	{
		return false;
	}

	// Every stretch runs along the rings or out from the centre: the directions the curved roads and the straight
	// ones give the field. Near the curved roads it is held to them most closely.
	double Worst = 0;
	double WorstNear = 0;
	double Sum = 0;
	int32 Count = 0;
	int32 Rings = 0;
	int32 Spokes = 0;
	bool bInside = true;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		double Along = 0;
		double Out = 0;
		for (int32 Index = 0; Index < Road.Points.Num(); ++Index)
		{
			const FVector2D& Point = Road.Points[Index];
			bInside &= InBlock(Block, Point) || OffOutline(Block, Point) < 1.0;
			if (Index == 0)
			{
				continue;
			}
			const FVector2D Middle = (Road.Points[Index - 1] + Point) * 0.5;
			const FVector2D Stretch = Point - Road.Points[Index - 1];
			const double Off = OffCross(Stretch.GetSafeNormal(), Middle.GetSafeNormal());
			Worst = FMath::Max(Worst, Off);
			Sum += Off;
			++Count;
			const double Radius = Middle.Size();
			if (Radius < 26000.0 || Radius > 44000.0)
			{
				WorstNear = FMath::Max(WorstNear, Off);
			}
			const double Radial = FMath::Abs(FVector2D::DotProduct(Stretch, Middle.GetSafeNormal()));
			Out += Radial;
			Along += FMath::Sqrt(FMath::Max(Stretch.SizeSquared() - Radial * Radial, 0.0));
		}
		Rings += Along > Out ? 1 : 0;
		Spokes += Out >= Along ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d streets: %d along the rings, %d out from the centre; off the rings' cross by %.2f degrees on average, %.2f at worst, %.2f at worst near the curved roads"),
		Result.Roads.Num(), Rings, Spokes, Sum / FMath::Max(Count, 1), Worst, WorstNear));
	TestTrue(TEXT("no street leaves the block"), bInside);
	TestTrue(TEXT("streets along the rings and streets out from the centre"), Rings >= 3 && Spokes >= 3);
	TestTrue(FString::Printf(TEXT("streets keep to the rings' cross: %.2f degrees on average"), Sum / FMath::Max(Count, 1)), Sum / FMath::Max(Count, 1) < 2.0);
	TestTrue(FString::Printf(TEXT("and within 5 degrees near the curved roads (%.2f)"), WorstNear), WorstNear < 5.0);
	TestTrue(FString::Printf(TEXT("and within 6 degrees anywhere (%.2f)"), Worst), Worst < 6.0);

	// Streets along the rings keep a spacing from each other: no two ends on the straight road along X lie nearer
	// than half of it.
	TArray<double> OnTheRoad;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		for (const FVector2D& End : { Road.Points[0], Road.Points.Last() })
		{
			if (FMath::Abs(End.Y) < 1.0)
			{
				OnTheRoad.Add(End.X);
			}
		}
	}
	OnTheRoad.Sort();
	bool bSpaced = OnTheRoad.Num() >= 3;
	for (int32 Index = 1; Index < OnTheRoad.Num(); ++Index)
	{
		bSpaced &= OnTheRoad[Index] - OnTheRoad[Index - 1] > Settings.Spacing * 0.5;
	}
	TestTrue(FString::Printf(TEXT("ring streets meet the straight road a spacing apart (%d of them)"), OnTheRoad.Num()), bSpaced);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTensorFieldTest, "DreamCity.Fills.Tensor.ANamedFieldTurnsTheStreets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTensorFieldTest::RunTest(const FString& Parameters)
{
	// A straight line far off at 30 degrees: the streets of a square block follow it, not the block's own roads.
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(30000, 0), FVector2D(30000, 30000), FVector2D(0, 30000) };
	const FVector2D Line(FMath::Cos(FMath::DegreesToRadians(30.0)), FMath::Sin(FMath::DegreesToRadians(30.0)));
	FDreamCityTensorSettings Settings;
	Settings.Spacing = 5000;
	Settings.Field = { { FVector2D(-80000, -20000), FVector2D(-80000, -20000) + Line * 100000.0 } };
	const FDreamCityFillResult Result = FillTensor(TensorFrame(Square, FVector2D(1, 0)), Settings);
	double Worst = 0;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
		{
			Worst = FMath::Max(Worst, OffCross((Road.Points[Index] - Road.Points[Index - 1]).GetSafeNormal(), Line));
		}
	}
	TestTrue(FString::Printf(TEXT("streets are laid (%d)"), Result.Roads.Num()), Result.Roads.Num() >= 6);
	TestTrue(FString::Printf(TEXT("every street runs at 30 or 120 degrees (%.4f off at worst)"), Worst), Worst < 0.01);

	// With no field named, the same block gets streets along its own roads.
	const FDreamCityFillResult Own = FillTensor(TensorFrame(Square, FVector2D(1, 0)), FDreamCityTensorSettings());
	double WorstOwn = 0;
	for (const FDreamCityFillRoad& Road : Own.Roads)
	{
		for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
		{
			WorstOwn = FMath::Max(WorstOwn, OffCross((Road.Points[Index] - Road.Points[Index - 1]).GetSafeNormal(), FVector2D(1, 0)));
		}
	}
	TestTrue(FString::Printf(TEXT("its own roads give it a square grid (%d streets, %.4f off at worst)"), Own.Roads.Num(), WorstOwn), Own.Roads.Num() >= 4 && WorstOwn < 0.01);
	DrawTensor(*this, TEXT("Fill_TensorField"), Square, Settings.Field, Result);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTensorIdentityTest, "DreamCity.Fills.Tensor.IdentitiesAndPointsAreTheSameEveryTimeWhateverTheSeedOrClass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTensorIdentityTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Block = QuarterRing();
	FDreamCityTensorSettings Settings;
	FDreamCityFillFrame Fill = TensorFrame(Block, FVector2D(1, 0));
	const FDreamCityFillResult First = FillTensor(Fill, Settings);
	TestTrue(TEXT("and to the bit the same every time"), SameToTheBit(First, FillTensor(Fill, Settings)));

	Fill.Seed = 99;
	TestTrue(TEXT("another seed: the same streets in the same places"), SameToTheBit(First, FillTensor(Fill, Settings)));
	Settings.Class = TEXT("Lane");
	FDreamCityFillResult Classed = FillTensor(Fill, Settings);
	bool bClassed = !Classed.Roads.IsEmpty();
	for (FDreamCityFillRoad& Road : Classed.Roads)
	{
		bClassed &= Road.Class == TEXT("Lane");
		Road.Class = NAME_None;
	}
	TestTrue(TEXT("another class: the same streets, of that class"), bClassed && SameToTheBit(First, Classed));

	// Identities read as their recipes: the district, "tensor", the block, the family, the seed's place across the
	// street and the count of streets started there before it.
	Fill.bRecordRecipes = true;
	const FDreamCityFillResult Recorded = FillTensor(Fill, Settings);
	bool bRecipes = !Recorded.Roads.IsEmpty();
	TSet<FDreamCityId> Unique;
	for (const FDreamCityFillRoad& Road : Recorded.Roads)
	{
		bRecipes &= Road.Recipe.StartsWith(TEXT("edge(")) && Road.Recipe.Contains(TEXT("tensor"));
		Unique.Add(Road.ParentEdge);
	}
	TestTrue(TEXT("every street's recipe is recorded"), bRecipes);
	TestEqual(TEXT("no two streets share an identity"), Unique.Num(), Recorded.Roads.Num());
	DrawTensor(*this, TEXT("Fill_TensorQuarterRing"), Block, {}, First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTensorRoundTest, "DreamCity.Fills.Tensor.ARoundBlockGetsRingStreetsThatClose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTensorRoundTest::RunTest(const FString& Parameters)
{
	TArray<FVector2D> Circle;
	for (int32 Step = 0; Step < 64; ++Step)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Step / 64;
		Circle.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 20000.0);
	}
	FDreamCityTensorSettings Settings;
	Settings.Spacing = 5000;
	const FDreamCityFillResult Result = FillTensor(TensorFrame(Circle, (Circle[1] - Circle[0]).GetSafeNormal()), Settings);
	int32 Closed = 0;
	bool bRound = true;
	bool bInside = true;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		for (const FVector2D& Point : Road.Points)
		{
			bInside &= InBlock(Circle, Point) || OffOutline(Circle, Point) < 1.0;
		}
		if (Road.Points.Num() < 4 || Road.Points[0] != Road.Points.Last())
		{
			continue;
		}
		++Closed;
		double Least = TNumericLimits<double>::Max();
		double Most = 0;
		for (const FVector2D& Point : Road.Points)
		{
			Least = FMath::Min(Least, Point.Size());
			Most = FMath::Max(Most, Point.Size());
		}
		bRound &= Most - Least < 0.1 * Most;
	}
	AddInfo(FString::Printf(TEXT("%d streets, %d of them rings"), Result.Roads.Num(), Closed));
	TestTrue(TEXT("no street leaves the block"), bInside);
	TestTrue(FString::Printf(TEXT("ring streets close on themselves (%d)"), Closed), Closed >= 1);
	TestTrue(TEXT("and keep round"), bRound);
	DrawTensor(*this, TEXT("Fill_TensorRound"), Circle, {}, Result);

	// Not a check: a skewed block with a wavy road along one side, for a person to look at.
	TArray<FVector2D> Wavy = { FVector2D(0, 0) };
	for (int32 Step = 1; Step <= 20; ++Step)
	{
		Wavy.Add(FVector2D(Step * 2000.0, 3000.0 * FMath::Sin(Step * 0.35)));
	}
	Wavy.Add(FVector2D(36000, 26000));
	Wavy.Add(FVector2D(-4000, 22000));
	DrawTensor(*this, TEXT("Fill_TensorWavy"), Wavy, {}, FillTensor(TensorFrame(Wavy, (Wavy[1] - Wavy[0]).GetSafeNormal()), Settings));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
