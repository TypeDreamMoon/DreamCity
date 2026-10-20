// Copyright DreamMoon. All Rights Reserved.

// A raised junction's face is one deck: a face down to the slab and a parapet stand along its edges open to the air, and
// nowhere across it, between the pieces it is drawn in.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionDeckTests
{
	using namespace DreamCityTests;

	// A road 18 m up north to south over one 10 m up east to west, a cloverleaf between them. They are not freeways, so a loop
	// meets each at a junction, not by a taper: a raised junction whose face is a fan of pieces round its node, a loop's deck
	// parting from the road's at a shallow angle.
	const TCHAR* const CloverCity = TEXT(R"DCT(city Clover(Seed = 4096)
{
    Boundary = rect(Size = (1800m, 1200m), Center = (0m, 0m));

    network {
        WestX   = line((-545m, 570m, 0m), (-545m, 350m, 18m), (-545m, -110m, 18m), (-545m, -330m, 0m), Class = Freeway, Level = 2);
        Central = line((-870m, 100m, 0m), (-760m, 100m, 10m), (-340m, 100m, 10m), (-210m, 100m, 0m), Class = Freeway, Level = 1);
        interchange WestJunction { Over = WestX; Under = Central; Type = Cloverleaf; Class = Ramp; Radius = 30m; Outer = 210m; }
        class Freeway { Width = 22m; Sidewalk = 0m; Lanes = (3, 3); Median = 2m; Speed = 80; Piers = 30m; Clearance = 12m; }
        class Ramp    { Width = 6.5m; Sidewalk = 0m; Lanes = 1; Speed = 50; Piers = 25m; Clearance = 6m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/** Whether a point lies inside a polygon and at least Margin from each of its edges. */
	bool WellInside(const FVector2D& Point, const TArray<FVector2D>& Polygon, const double Margin)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Previous];
			const FVector2D& B = Polygon[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
			const FVector2D Along = B - A;
			const double T = Along.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
			if (FVector2D::Distance(Point, A + Along * T) < Margin)
			{
				return false;
			}
		}
		return bInside;
	}
}

using namespace DreamCityJunctionDeckTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionDeckWallTest, "DreamCity.Streets.Viaduct.ARaisedJunctionHasNoWallAcrossItsFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionDeckWallTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Clover.dct"), CloverCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Clover.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Viaduct = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	if (!TestNotNull(TEXT("what holds the decks up"), Viaduct))
	{
		return true;
	}
	// Over each raised junction's face, a metre in from its edges, nothing of the viaduct stands above the deck.
	int32 Faces = 0;
	int32 Walls = 0;
	for (int32 Node = 0; Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
	{
		const FDreamCityNode& Here = Layout.Network.Nodes[Node];
		const FDreamCityJunction& Junction = Layout.Streets.Junctions[Node];
		if (Here.Layer <= 0 || Junction.bMerge || Junction.Polygon.Num() < 3)
		{
			continue;
		}
		++Faces;
		for (const FVector3f& Corner : Viaduct->Positions)
		{
			const FVector2D At(Corner.X, Corner.Y);
			if (Corner.Z > Layout.Streets.FaceHeight(Node, Here.Position.Z, At) + 30.0 && WellInside(At, Junction.Polygon, 100.0))
			{
				if (++Walls <= 5)
				{
					AddInfo(FString::Printf(TEXT("the viaduct stands %.0f cm up at (%.0f, %.0f) on the face of the junction at (%.0f, %.0f)"),
						Corner.Z - Here.Position.Z, Corner.X, Corner.Y, Here.Position.X, Here.Position.Y));
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the loops leave the freeways at raised junctions (%d)"), Faces), Faces >= 4);
	TestEqual(TEXT("nothing of the viaduct stands on a raised junction's face"), Walls, 0);
	return true;
}

#endif
