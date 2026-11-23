// Copyright DreamMoon. All Rights Reserved.

// The kerb: a city's sidewalks stand a kerb above their roads, and the blocks behind them with all that stands in them; the
// bake draws a kerb's face where the carriageway meets them, and what a street profile lays on a sidewalk stands on it --
// a piece and the points laid with it alike -- while what it lays on the carriageway stays on the road. People walk along
// the sidewalks at their height and step down to cross. A city may have its streets flush, and no kerb higher than 30 cm.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityWeather.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKerbTests
{
	/** On each sidewalk a post with a lens marked 4 m out over the road and 5 m up; on the carriageway a mark of its own. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Probed(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> point("road")
    Walk(Size = road.sidewalk) -> Post Lens
    Post -> mesh(Kit.Post, Fit = Center, Place = 0.5)
    Lens -> point("lens", Offset = (4m, 0, 5m))
}
)DCG");

	/** The fixture's small town, on flat ground at 0, its roads laid with Probed and its kerb as Kerb gives it ("" for the
	 *  city's own). */
	bool Make(FAutomationTestBase& Test, const TCHAR* Kerb, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt, const bool bExpectErrors = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("Profile = Walks;"), TEXT("Profile = Probed;"));
		if (*Kerb)
		{
			City = City.Replace(TEXT("    network {"), *FString::Printf(TEXT("    Kerb = %s;\n\n    network {"), Kerb));
		}
		Files.Texts[TEXT("Lib/grammars/Streets.dcg")] = Profiles;
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		if (bExpectErrors)
		{
			return OutCity.HasErrors();
		}
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (OutCity.HasErrors())
		{
			return false;
		}
		OutBuilt = DreamCity::Project::BuildCity(OutCity);
		return true;
	}

	const FDreamCitySurfaceMesh* SurfaceOf(const UDreamCityData& Data, const EDreamCitySurfaceKind Kind)
	{
		return Data.Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}

	/** How many of a surface's vertices lie within a millimetre of Z. */
	int32 AtHeight(const FDreamCitySurfaceMesh& Surface, const float Z)
	{
		int32 Count = 0;
		for (const FVector3f& Position : Surface.Positions)
		{
			Count += FMath::IsNearlyEqual(Position.Z, Z, 0.1f) ? 1 : 0;
		}
		return Count;
	}

	/** The heights of the points the profile marked with Tag, and of the pieces it laid. */
	TArray<double> PointHeights(const FDreamCityBuiltCity& Built, const FName Tag)
	{
		TArray<double> Out;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				if (Point.Tags.Contains(Tag))
				{
					Out.Add(Point.Transform.GetLocation().Z);
				}
			}
		}
		return Out;
	}

	TArray<double> PieceHeights(const FDreamCityBuiltCity& Built)
	{
		TArray<double> Out;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Out.Add(Instance.Transform.GetLocation().Z);
			}
		}
		return Out;
	}

	bool AllNear(const TArray<double>& Heights, const double Z)
	{
		return !Heights.IsEmpty() && !Heights.ContainsByPredicate([Z](const double Each) { return !FMath::IsNearlyEqual(Each, Z, 0.1); });
	}
}

namespace DreamCityKerbTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbStandsTest, "DreamCity.Streets.Kerb.SidewalksAndBlocksStandAKerbAboveTheirRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbStandsTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Make(*this, TEXT(""), City, Built))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Built.Layout;
	TestEqual(TEXT("a city's kerb is 15 cm unless it says"), Layout.Streets.Kerb, 15.0);
	int32 Sidewalks = 0;
	for (int32 Road = 0; Road < Layout.Streets.Roads.Num(); ++Road)
	{
		for (const bool bRight : { false, true })
		{
			const FDreamCityRoadStrip& Strip = bRight ? Layout.Streets.Roads[Road].RightSidewalk : Layout.Streets.Roads[Road].LeftSidewalk;
			Sidewalks += Strip.IsEmpty() ? 0 : 1;
			TestEqual(TEXT("a sidewalk stands a kerb above its road, and no sidewalk none"), Layout.Streets.KerbOf(Road, bRight), Strip.IsEmpty() ? 0.0 : 15.0);
		}
	}
	TestTrue(FString::Printf(TEXT("sidewalks (%d)"), Sidewalks), Sidewalks > 8);
	TestTrue(FString::Printf(TEXT("lots (%d)"), Layout.Lots.Num()), Layout.Lots.Num() > 10);
	TestFalse(TEXT("every lot a kerb above its roads"), Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return !FMath::IsNearlyEqual(Lot.BaseZ, 15.0, 0.1); }));

	// People walk the sidewalks at their height, and cross on the road.
	int32 Walked = 0;
	int32 Crossed = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		if (Walk.Kind == EDreamCityWalkwayKind::Sidewalk)
		{
			Walked += Walk.Points.ContainsByPredicate([](const FVector& Point) { return !FMath::IsNearlyEqual(Point.Z, 15.0, 0.1); }) ? 0 : 1;
			TestTrue(TEXT("along a sidewalk on it"), !Walk.Points.ContainsByPredicate([](const FVector& Point) { return !FMath::IsNearlyEqual(Point.Z, 15.0, 0.1); }));
		}
		else if (Walk.Kind == EDreamCityWalkwayKind::Crossing && Walk.Points.Num() == 4)
		{
			++Crossed;
			TestEqual(TEXT("a crossing from the kerb's top"), Walk.Points[0].Z, 15.0, 0.1);
			TestEqual(TEXT("over the road"), Walk.Points[1].Z, 0.0, 2.0);
		}
	}
	TestTrue(FString::Printf(TEXT("sidewalks walked (%d) and crossings crossed (%d)"), Walked, Crossed), Walked > 8 && Crossed > 0);

	// The bake: carriageways on the road, sidewalks a kerb above, a kerb's face from a little below the road to a little proud
	// of the sidewalk, and the land behind raised with them, at the road's height still under the roads.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Carriageway = SurfaceOf(*Data, EDreamCitySurfaceKind::Carriageway);
	const FDreamCitySurfaceMesh* Sidewalk = SurfaceOf(*Data, EDreamCitySurfaceKind::Sidewalk);
	const FDreamCitySurfaceMesh* Kerb = SurfaceOf(*Data, EDreamCitySurfaceKind::Kerb);
	const FDreamCitySurfaceMesh* Ground = SurfaceOf(*Data, EDreamCitySurfaceKind::Ground);
	if (!TestNotNull(TEXT("carriageways"), Carriageway) || !TestNotNull(TEXT("sidewalks"), Sidewalk) || !TestNotNull(TEXT("kerbs"), Kerb) || !TestNotNull(TEXT("land"), Ground))
	{
		return false;
	}
	TestEqual(TEXT("the carriageways on the road"), AtHeight(*Carriageway, 0.0f), Carriageway->Positions.Num());
	TestTrue(FString::Printf(TEXT("the sidewalks a kerb above it (%d of %d)"), AtHeight(*Sidewalk, 15.0f), Sidewalk->Positions.Num()), AtHeight(*Sidewalk, 15.0f) > Sidewalk->Positions.Num() / 2);
	TestFalse(TEXT("none of them flush with it, but where a crossing drops its kerb to a centimetre over it"),
		Sidewalk->Positions.ContainsByPredicate([](const FVector3f& Position) { return Position.Z < 10.0f && !FMath::IsNearlyEqual(Position.Z, 1.0f, 0.1f); }));
	TestTrue(TEXT("dropped where crossings meet them"), AtHeight(*Sidewalk, 1.0f) > 0);
	TestTrue(TEXT("the kerbs' faces from below the road"), AtHeight(*Kerb, -5.0f) > 0);
	TestEqual(TEXT("to the stones' tops, a little proud -- down a dropped kerb's flares, from the sidewalk to a centimetre over the road"),
		AtHeight(*Kerb, -5.0f) + AtHeight(*Kerb, 16.0f) + AtHeight(*Kerb, 15.0f) + AtHeight(*Kerb, 1.0f), Kerb->Positions.Num());
	TestEqual(TEXT("in the plugin's kerb material"), DreamCity::SurfaceMaterialPath(*Kerb), FString(TEXT("/DreamCity/Materials/Streets/MI_Kerb")));
	TestTrue(TEXT("the land raised behind the sidewalks"), AtHeight(*Ground, 12.0f) > 0);
	TestTrue(TEXT("and at the road's height under the roads"), AtHeight(*Ground, -3.0f) > 0);

	// A profile's pieces and marks on a sidewalk stand on it; its marks on the carriageway lie on the road.
	TestTrue(TEXT("the posts on the sidewalks"), AllNear(PieceHeights(Built), 15.0));
	TestTrue(TEXT("their lenses lifted with them, though they reach out over the road"), AllNear(PointHeights(Built, TEXT("lens")), 515.0));
	TestTrue(TEXT("the carriageway's marks on the road"), AllNear(PointHeights(Built, TEXT("road")), 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbFlushTest, "DreamCity.Streets.Kerb.AFlushCityHasNoKerb",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbFlushTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Make(*this, TEXT("0cm"), City, Built))
	{
		return false;
	}
	TestEqual(TEXT("no kerb"), Built.Layout.Streets.Kerb, 0.0);
	TestFalse(TEXT("the lots on the road's level"), Built.Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return !FMath::IsNearlyEqual(Lot.BaseZ, 0.0, 0.1); }));
	TestTrue(TEXT("the posts too"), AllNear(PieceHeights(Built), 0.0));
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestNull(TEXT("no kerb's face"), SurfaceOf(*Data, EDreamCitySurfaceKind::Kerb));
	const FDreamCitySurfaceMesh* Sidewalk = SurfaceOf(*Data, EDreamCitySurfaceKind::Sidewalk);
	if (TestNotNull(TEXT("sidewalks"), Sidewalk))
	{
		TestFalse(TEXT("the sidewalks a centimetre above the road, as they always were"), Sidewalk->Positions.ContainsByPredicate([](const FVector3f& Position) { return Position.Z > 1.5f; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbTooHighTest, "DreamCity.Streets.Kerb.NoKerbHigherThanAStep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbTooHighTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	TestTrue(TEXT("a 40 cm kerb is refused"), Make(*this, TEXT("40cm"), City, Built, true));
	TestTrue(TEXT("saying how high one may be"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Message.Contains(TEXT("from 0 to 30cm")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbGuttersTest, "DreamCity.Streets.Kerb.ACarriagewaySaysHowFarItsKerbsAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbGuttersTest::RunTest(const FString& Parameters)
{
	// A carriageway's second texture coordinates say how far each point is from the kerbs either side (DreamCity::KerbUV), for
	// fallen leaves to gather along them alone: across a road, 0 from its own edge and the road's width from the other, so
	// exact between them; a junction's face far from both.
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Make(*this, TEXT(""), City, Built))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Carriageway = SurfaceOf(*Data, EDreamCitySurfaceKind::Carriageway);
	if (!TestNotNull(TEXT("carriageways"), Carriageway))
	{
		return false;
	}
	if (!TestTrue(FString::Printf(TEXT("a pair for every vertex (%d channels, %d pairs, %d vertices)"), Carriageway->ExtraUVChannels, Carriageway->ExtraUVs.Num(), Carriageway->Positions.Num()),
		Carriageway->ExtraUVChannels == 1 && Carriageway->ExtraUVs.Num() == Carriageway->Positions.Num()))
	{
		return false;
	}
	int32 Edges = 0;
	int32 Far = 0;
	bool bAllSay = true;
	bool bWidths = true;
	for (const FVector2f& Pair : Carriageway->ExtraUVs)
	{
		const float Distance = DreamCity::KerbUV::DistanceOf(Pair);
		bAllSay &= Distance >= 0.0f;
		Edges += Distance < 0.01f ? 1 : 0;
		Far += Distance >= DreamCity::KerbUV::Far * 0.5f ? 1 : 0;
		if (Distance < DreamCity::KerbUV::Far * 0.5f)
		{
			// Across a road the two together are its width.
			const float Width = -Pair.X - 1.0f - Pair.Y - 1.0f;
			bWidths &= Width > 200.0f && Width < 3000.0f;
		}
	}
	TestTrue(TEXT("every vertex says how far its kerbs are"), bAllSay);
	TestTrue(FString::Printf(TEXT("the roads' edges at 0 (%d)"), Edges), Edges > 8);
	TestTrue(FString::Printf(TEXT("the junctions' faces far from any (%d)"), Far), Far > 0);
	TestTrue(TEXT("across each road, the two together its width"), bWidths);

	// A road's first point on its left edge: 0 from it, the road's width from its right.
	const FDreamCityRoadStrip* Strip = nullptr;
	for (const FDreamCityRoadSurface& Road : Built.Layout.Streets.Roads)
	{
		Strip = !Road.bFoot && Road.Carriageway.Left.Num() >= 2 && Road.Carriageway.LeftUV.Num() >= 2 ? &Road.Carriageway : Strip;
	}
	if (TestNotNull(TEXT("a road"), Strip))
	{
		const FVector3f Corner(Strip->Left[0]);
		int32 Nearest = INDEX_NONE;
		float Best = TNumericLimits<float>::Max();
		for (int32 Vertex = 0; Vertex < Carriageway->Positions.Num(); ++Vertex)
		{
			const float Gap = FVector3f::DistSquared2D(Carriageway->Positions[Vertex], Corner);
			if (Gap < Best && DreamCity::KerbUV::DistanceOf(Carriageway->ExtraUVs[Vertex]) < DreamCity::KerbUV::Far * 0.5f)
			{
				Best = Gap;
				Nearest = Vertex;
			}
		}
		const float Width = static_cast<float>(Strip->RightUV[0].Y - Strip->LeftUV[0].Y);
		TestTrue(FString::Printf(TEXT("its left edge 0 from it and %.0f from its right"), Width), Nearest != INDEX_NONE && Best < 1.0f
			&& FMath::IsNearlyEqual(-Carriageway->ExtraUVs[Nearest].X - 1.0f, 0.0f, 0.01f) && FMath::IsNearlyEqual(-Carriageway->ExtraUVs[Nearest].Y - 1.0f, Width, 0.5f));
	}

	// What says nothing of kerbs: a mesh's own second coordinates, 0 or above, or a cell's surface with none.
	TestTrue(TEXT("a pair at or above 0 says nothing"), DreamCity::KerbUV::DistanceOf(FVector2f(0.0f, 0.0f)) < 0.0f && DreamCity::KerbUV::DistanceOf(FVector2f(0.3f, 0.7f)) < 0.0f);
	TestEqual(TEXT("and one written says how far"), DreamCity::KerbUV::DistanceOf(DreamCity::KerbUV::Of(45.0, 600.0)), 45.0f, 0.001f);
	return true;
}
}

#endif
