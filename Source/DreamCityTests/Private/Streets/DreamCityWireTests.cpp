// Copyright DreamMoon. All Rights Reserved.

// Overhead wires a street profile hangs: poles on each sidewalk, each marked where its wire hangs; the wires run from pole to
// pole along each sidewalk, never across the road, round each corner of a junction from one road's last pole to the next
// road's first, sagging as they hang; and the bake draws them as cables and keeps no place where they hang.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWireTests
{
	/** A pole every 15 m or so on each sidewalk, its wire hung 7 m up. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Wired(Kit = "@dreamcity/kits/Box")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Pole]*[Gap]"
    Gap(Size = 15m, Scalable) -> nil
    Pole(Size = 30cm) -> point(("wire", "power"), Offset = (0, 0, 7m))
}
)DCG");

	/** Two streets crossing at the origin, each 300 m long. */
	const TCHAR* const WiredTown = TEXT(R"DCT(import "@dreamcity/grammars/Wires.dcg";

city Wired(Seed = 8)
{
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-160m, 0m), (160m, 0m), Class = Street);
        Cross = line((0m, -160m), (0m, 160m), Class = Street);
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Corner = 5m; Crossing = 3m; Profile = Wired; }
    }
    district All { Fill = none; }
}
)DCT");

	/** The town compiled with the profile, built, its streets dressed. */
	struct FWired
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
	};

	bool Make(FAutomationTestBase& Test, FWired& Out)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Wired.dct"), WiredTown);
		Files.Texts.Add(TEXT("Lib/grammars/Wires.dcg"), Profiles);
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Wired.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Out.City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (Out.City.HasErrors())
		{
			return false;
		}
		Out.Built = DreamCity::Project::BuildCity(Out.City);
		return true;
	}

	/** The wire points the profile marked, where they stand. */
	TArray<FVector> WirePoints(const FDreamCityBuiltCity& Built)
	{
		TArray<FVector> Out;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				if (Point.Tags.Contains(DreamCity::PointTags::Wire))
				{
					Out.Add(Point.Transform.GetLocation());
				}
			}
		}
		return Out;
	}

	/** The piece a wire point is of, by its index among the dressed streets. */
	int32 PieceOf(const FDreamCityBuiltCity& Built, const FVector& Where)
	{
		for (int32 Piece = 0; Piece < Built.Streets.Num(); ++Piece)
		{
			for (const FDreamCityGrammarPoint& Point : Built.Streets[Piece].Output.Points)
			{
				if (Point.Transform.GetLocation().Equals(Where, 0.01))
				{
					return Piece;
				}
			}
		}
		return INDEX_NONE;
	}

	/** How far a point is from a road's middle, in plan. */
	double FromMiddle(TConstArrayView<FVector> Line, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D Along = FVector2D(Line[Index + 1]) - A;
			const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Point) - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(FVector2D(Point), A + Along * T));
		}
		return Nearest;
	}
}

using namespace DreamCityWireTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWiresHangTest, "DreamCity.Streets.Wires.WiresRunFromPoleToPoleAndRoundEachCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWiresHangTest::RunTest(const FString& Parameters)
{
	FWired Town;
	if (!Make(*this, Town))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Town.Built.Layout;
	const TArray<FVector> Points = WirePoints(Town.Built);
	const TArray<FDreamCityWire> Wires = DreamCity::HangWires(Layout, Town.Built.Streets);
	TestTrue(FString::Printf(TEXT("poles to hang from (%d)"), Points.Num()), Points.Num() > 20);

	int32 FromPoles = 0;
	int32 Sagging = 0;
	int32 Short = 0;
	int32 AlongRoad = 0;
	int32 RoundCorners = 0;
	int32 AcrossRoad = 0;
	for (const FDreamCityWire& Wire : Wires)
	{
		const auto IsPole = [&Points](const FVector& End) { return Points.ContainsByPredicate([&End](const FVector& Pole) { return Pole.Equals(End, 0.01); }); };
		FromPoles += IsPole(Wire.From) && IsPole(Wire.To) ? 1 : 0;
		const double Span = FVector::Dist(Wire.From, Wire.To);
		Short += Span <= DreamCity::Wires::MaxSpan ? 1 : 0;
		Sagging += FMath::IsNearlyEqual(Wire.Sag, Span * DreamCity::Wires::Sag, 1e-6) && FMath::IsNearlyEqual(Wire.At(0.5).Z, (Wire.From.Z + Wire.To.Z) * 0.5 - Wire.Sag, 1e-6) ? 1 : 0;
		TestEqual(TEXT("of the line the poles are tagged with"), Wire.Line, FName(TEXT("power")));
		if (PieceOf(Town.Built, Wire.From) == PieceOf(Town.Built, Wire.To))
		{
			// Along a road, on one sidewalk: both ends as far from its middle, and the wire nowhere over the carriageway.
			const FDreamCitySubEdge& Road = Layout.Network.SubEdges[Town.Built.Streets[PieceOf(Town.Built, Wire.From)].SubEdge];
			const double Out = FromMiddle(Road.Points, Wire.From);
			++AlongRoad;
			AcrossRoad += FMath::Abs(FromMiddle(Road.Points, Wire.To) - Out) < 10.0 && FromMiddle(Road.Points, Wire.At(0.5)) > 400.0 ? 0 : 1;
		}
		else
		{
			// Round a corner of the crossing: from one road's last pole to the next road's first, never across the junction.
			RoundCorners += FVector2D(Wire.At(0.5)).Size() > 400.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("every wire hangs from pole to pole"), FromPoles, Wires.Num());
	TestEqual(TEXT("none longer than the longest span"), Short, Wires.Num());
	TestEqual(TEXT("each sagging by its share at its middle"), Sagging, Wires.Num());
	TestTrue(FString::Printf(TEXT("wires along the roads (%d)"), AlongRoad), AlongRoad > 0);
	TestEqual(TEXT("none of them across a road"), AcrossRoad, 0);
	TestEqual(TEXT("one round each corner of the crossing"), RoundCorners, 4);
	// Each sidewalk's poles one to the next: a wire fewer than the poles on each.
	TestEqual(TEXT("pole to pole along each sidewalk"), AlongRoad, Points.Num() - 2 * 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWiresBakeTest, "DreamCity.Streets.Wires.TheBakeDrawsThemAsCablesAndKeepsNoPlaceThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWiresBakeTest::RunTest(const FString& Parameters)
{
	FWired Town;
	if (!Make(*this, Town))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Town.City, Town.Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Cables = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Cable; });
	if (!TestNotNull(TEXT("cables"), Cables))
	{
		return false;
	}
	const TArray<FDreamCityWire> Wires = DreamCity::HangWires(Town.Built.Layout, Town.Built.Streets);
	int32 Expected = 0;
	for (const FDreamCityWire& Wire : Wires)
	{
		const int32 Joints = FMath::Clamp(FMath::CeilToInt32(FVector::Dist(Wire.From, Wire.To) / DreamCity::WireJoint), 2, 64);
		Expected += Joints * DreamCity::WireSides * 2;
	}
	TestEqual(TEXT("a tube along each wire"), Cables->Indices.Num() / 3, Expected);
	TestEqual(TEXT("in the plugin's cable material"), DreamCity::SurfaceMaterialPath(*Cables), FString(TEXT("/DreamCity/Materials/Streets/MI_Cable")));
	// Every vertex within the wire's radius of a wire's curve, nowhere near the ground.
	int32 High = 0;
	for (const FVector3f& Position : Cables->Positions)
	{
		High += Position.Z > 500.0f ? 1 : 0;
	}
	TestEqual(TEXT("hung high"), High, Cables->Positions.Num());
	TestFalse(TEXT("no place kept where a wire hangs"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Wire); }));
	return true;
}

#endif
