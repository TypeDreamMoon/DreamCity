// Copyright DreamMoon. All Rights Reserved.

// Street profiles laid along the shaped streets: lamps stand on the sidewalks of straight and curved roads, nowhere in a
// junction's face, on a crossing or on a carriageway; a road narrower than the profile's MinWidth is skipped; a reversed
// profile dresses the other side; what stands on a road keeps its identities, its draws and its place when another
// road changes; and a piece laid with Fit = Deform is bent along a curved road.

#include "DreamCityBuildings.h"
#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetProfileTests
{
	using namespace DreamCityTests::Grammar;

	/** Lamps along both sidewalks of a road wide enough, a lamp or a bollard drawn for each; the same on one side only,
	 *  reversed. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Lamps(Kit = "@test/kits/Street", MinWidth = 10m)
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Lamp]*[Gap]"
    Gap(Size = 10m, Scalable) -> nil
    Lamp(Size = auto) -> mesh(Kit.Lamp, Fit = Center, Place = 0.3)
}

profile Drawn(Kit = "@test/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Post(Size = 40cm) -> { Tall: 1, Short: 1 }
    Tall -> mesh(Kit.Lamp, Fit = Center, Place = 0.5)
    Short -> mesh(Kit.Bollard, Fit = Center, Place = 0.5)
}

profile Kerbed(Kit = "@test/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> mesh(Kit.Kerb, Fit = Deform)
}

profile OneSide(Kit = "@test/kits/Street", Reverse = true)
{
    Section -> split(X) "[Walk][Road]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Lamp]*[Gap]"
    Gap(Size = 10m, Scalable) -> nil
    Lamp(Size = auto) -> mesh(Kit.Lamp, Fit = Center, Place = 0.5)
}
)DCG");

	/** A cross of avenues and a grid of narrow lanes, all named for the profile Profile. */
	FString CrossTown(const TCHAR* Profile)
	{
		return FString::Printf(TEXT(R"DCT(
city Dressed(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));
    network {
        Main  = line((-10m, 100m), (310m, 100m), Class = Avenue);
        Cross = line((150m, -10m), (150m, 210m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = 2; Corner = 6m; Crossing = 4m; Profile = %s; }
        class Lane   { Width = 6m; Sidewalk = 1m; Profile = %s; }
    }
    district All { Fill = grid(Cell = (70m, 50m), Class = Lane); }
}
)DCT"), Profile, Profile);
	}

	/** Two avenues that never meet, the second along Y = FarY; and a quarter of a circle, 80 m round the origin. */
	FString TwoRoads(const double FarY, const TCHAR* Profile)
	{
		return FString::Printf(TEXT(R"DCT(
city Apart(Seed = 9)
{
    Boundary = rect(Size = (300m, 300m), Center = (150m, 150m));
    network {
        Main = line((-10m, 60m), (310m, 60m), Class = Avenue);
        Far  = line((-10m, %.0fm), (310m, %.0fm), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Profile = %s; }
    }
    district All { Fill = none; }
}
)DCT"), FarY, FarY, Profile);
	}

	FString CurvedRoad(const TCHAR* Profile = TEXT("Lamps"))
	{
		TArray<FString> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(-10.0 + 110.0 * Step / 24.0);
			Points.Add(FString::Printf(TEXT("(%.2fm, %.2fm)"), 80.0 * FMath::Cos(Angle), 80.0 * FMath::Sin(Angle)));
		}
		return FString::Printf(TEXT(R"DCT(
city Curved(Seed = 2)
{
    Boundary = rect(Size = (240m, 240m), Center = (0m, 0m));
    network {
        Bend = line(%s, Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Profile = %s; }
    }
    district All { Fill = none; }
}
)DCT"), *FString::Join(Points, TEXT(", ")), Profile);
	}

	FDreamCityKit StreetKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Street");
		Kit.AddSlot(TEXT("Lamp"), FVector(40, 40, 600));
		Kit.AddSlot(TEXT("Bollard"), FVector(30, 30, 90));
		Kit.AddSlot(TEXT("Kerb"), FTestBoxMesh::Size());
		return Kit;
	}

	struct FDressedTown
	{
		FDreamCityDefinition Definition;
		FDreamCityLayout Layout;
		TArray<FDreamCityDressedStreet> Streets;
	};

	bool Dress(FAutomationTestBase& Test, const FString& City, FDressedTown& Out)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(City);
		const FDreamCityDcgResult Grammars = DreamCity::Dcg::Compile(Profiles, TEXT("Profiles.dcg"));
		for (const TArray<FDreamCityDiagnostic>* Diagnostics : { &Compiled.Diagnostics, &Grammars.Diagnostics })
		{
			for (const FDreamCityDiagnostic& Diagnostic : *Diagnostics)
			{
				if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					Test.AddError(Diagnostic.ToString());
				}
			}
		}
		if (Compiled.HasErrors() || Grammars.HasErrors())
		{
			return false;
		}
		Out.Definition = Compiled.City;
		Out.Layout = DreamCity::BuildCity(Out.Definition);
		const FDreamCityKit Kit = StreetKit();
		FDreamCityExpandOptions Options;
		Options.bRecordPaths = true;
		Out.Streets = DreamCity::DressStreets(Out.Layout, Out.Definition.Classes, [&Grammars](const FName Profile) { return Grammars.Find(Profile); },
			[&Kit](const FString& Name) { return Name == Kit.Name ? &Kit : nullptr; }, Options);
		return true;
	}

	bool InRing(TConstArrayView<FVector2D> Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	TArray<FVector2D> RingOf(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		return Ring;
	}

	/** How far a point is from a polyline, in plan. */
	double DistanceTo(TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D B(Line[Index + 1]);
			const FVector2D Along = B - A;
			const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, A + Along * T));
		}
		return Nearest;
	}

	/** The same bits: rotation, translation and scale. */
	bool StandsAsItStood(const FTransform& A, const FTransform& B)
	{
		const FQuat RotationA = A.GetRotation();
		const FQuat RotationB = B.GetRotation();
		const FVector TranslationA = A.GetTranslation();
		const FVector TranslationB = B.GetTranslation();
		const FVector ScaleA = A.GetScale3D();
		const FVector ScaleB = B.GetScale3D();
		return FMemory::Memcmp(&RotationA, &RotationB, sizeof(FQuat)) == 0 && FMemory::Memcmp(&TranslationA, &TranslationB, sizeof(FVector)) == 0
			&& FMemory::Memcmp(&ScaleA, &ScaleB, sizeof(FVector)) == 0;
	}

	/** What stands on roads of a class, in the order dressed. */
	TArray<const FDreamCityGrammarInstance*> PiecesOn(const FDressedTown& Town, const FName Class)
	{
		TArray<const FDreamCityGrammarInstance*> Out;
		for (const FDreamCityDressedStreet& Street : Town.Streets)
		{
			if (Town.Layout.Network.SubEdges[Street.SubEdge].Class == Class)
			{
				for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
				{
					Out.Add(&Instance);
				}
			}
		}
		return Out;
	}
}

using namespace DreamCityStreetProfileTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileStraightTest, "DreamCity.Streets.Profiles.LampsStandOnTheSidewalksAndNowhereInAJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileStraightTest::RunTest(const FString& Parameters)
{
	FDressedTown Town;
	if (!Dress(*this, CrossTown(TEXT("Lamps")), Town))
	{
		return false;
	}
	const FDreamCityStreets& Streets = Town.Layout.Streets;
	const TArray<const FDreamCityGrammarInstance*> Lamps = PiecesOn(Town, TEXT("Avenue"));
	TestTrue(FString::Printf(TEXT("the avenues have lamps (%d)"), Lamps.Num()), Lamps.Num() >= 40);

	// Every lamp on a sidewalk of its own avenue, 6 m to 10 m from its centreline, upright; none in a junction's face, on
	// a crossing or on any road's carriageway.
	int32 OffSidewalk = 0;
	int32 Leaning = 0;
	int32 InJunction = 0;
	int32 OnCarriageway = 0;
	for (const FDreamCityDressedStreet& Street : Town.Streets)
	{
		const FDreamCitySubEdge& Edge = Town.Layout.Network.SubEdges[Street.SubEdge];
		if (Edge.Class != FName(TEXT("Avenue")))
		{
			continue;
		}
		for (const FDreamCityGrammarInstance& Lamp : Street.Output.Instances)
		{
			const FVector2D At(Lamp.Transform.GetTranslation());
			const double Away = DistanceTo(Edge.Points, At);
			OffSidewalk += Away >= 600.0 && Away <= 1000.0 ? 0 : 1;
			Leaning += Lamp.Transform.GetRotation().GetAxisZ().Equals(FVector::UpVector, 1e-9) ? 0 : 1;
			for (const FDreamCityJunction& Junction : Streets.Junctions)
			{
				InJunction += Junction.Polygon.Num() >= 3 && InRing(Junction.Polygon, At) ? 1 : 0;
			}
			for (const FDreamCityRoadSurface& Road : Streets.Roads)
			{
				for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.StartCrossing, &Road.EndCrossing })
				{
					OnCarriageway += Strip->Left.Num() >= 2 && InRing(RingOf(*Strip), At) ? 1 : 0;
				}
			}
		}
	}
	TestEqual(TEXT("every lamp on a sidewalk of its avenue"), OffSidewalk, 0);
	TestEqual(TEXT("every lamp upright"), Leaning, 0);
	TestEqual(TEXT("none in a junction's face"), InJunction, 0);
	TestEqual(TEXT("none on a carriageway or a crossing"), OnCarriageway, 0);

	// The lanes, 8 m from street line to street line, are narrower than the profile's 10 m: skipped, and said.
	int32 LaneStreets = 0;
	int32 Said = 0;
	for (const FDreamCityDressedStreet& Street : Town.Streets)
	{
		if (Town.Layout.Network.SubEdges[Street.SubEdge].Class == FName(TEXT("Lane")))
		{
			++LaneStreets;
			Said += HasDiagnostic(Street.Output.Diagnostics, DreamCity::GrammarCodes::BadLot) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the lanes are dressed (%d)"), LaneStreets), LaneStreets > 0);
	TestEqual(TEXT("and nothing stands on them"), PiecesOn(Town, TEXT("Lane")).Num(), 0);
	TestEqual(TEXT("each says it is narrower than MinWidth"), Said, LaneStreets);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileCurveTest, "DreamCity.Streets.Profiles.ACurvedRoadIsDressedAlongItsCentrelineWithoutOverlapsOrGaps",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileCurveTest::RunTest(const FString& Parameters)
{
	FDressedTown Town;
	if (!Dress(*this, CurvedRoad(), Town))
	{
		return false;
	}

	// Each side's lamps by their angle round the bend's centre: on the sidewalk, 80 m plus or minus 6 to 10 m from it,
	// turned with the road, and spaced as a straight road spaces them -- some 10.4 m along the centreline -- spread on
	// the outside and drawn together on the inside, never overlapping and never leaving a gap.
	TArray<TPair<double, FVector>> Outside;
	TArray<TPair<double, FVector>> Inside;
	int32 Off = 0;
	int32 Turned = 0;
	for (const FDreamCityGrammarInstance* Lamp : PiecesOn(Town, TEXT("Avenue")))
	{
		const FVector At = Lamp->Transform.GetTranslation();
		const double Radius = FVector2D(At).Size();
		const double Angle = FMath::Atan2(At.Y, At.X);
		const bool bOutside = Radius > 8000.0;
		const double Away = FMath::Abs(Radius - 8000.0);
		Off += Away >= 600.0 - 1.0 && Away <= 1000.0 + 1.0 ? 0 : 1;
		const FVector Tangent(-FMath::Sin(Angle), FMath::Cos(Angle), 0.0);
		Turned += FMath::Abs(FVector::DotProduct(Lamp->Transform.GetRotation().GetAxisY(), Tangent)) > 0.99 ? 0 : 1;
		(bOutside ? Outside : Inside).Emplace(Angle, At);
	}
	TestTrue(FString::Printf(TEXT("lamps on both sides (%d outside, %d inside)"), Outside.Num(), Inside.Num()), Outside.Num() >= 8 && Inside.Num() >= 8);
	TestEqual(TEXT("every lamp on a sidewalk"), Off, 0);
	TestEqual(TEXT("every lamp turned with the road where it stands"), Turned, 0);
	for (TArray<TPair<double, FVector>>* Side : { &Outside, &Inside })
	{
		Side->Sort([](const TPair<double, FVector>& A, const TPair<double, FVector>& B) { return A.Key < B.Key; });
		double Nearest = TNumericLimits<double>::Max();
		double Furthest = 0;
		for (int32 Index = 1; Index < Side->Num(); ++Index)
		{
			const double Apart = FVector::Dist2D((*Side)[Index - 1].Value, (*Side)[Index].Value);
			Nearest = FMath::Min(Nearest, Apart);
			Furthest = FMath::Max(Furthest, Apart);
		}
		const TCHAR* Which = Side == &Outside ? TEXT("outside") : TEXT("inside");
		TestTrue(FString::Printf(TEXT("%s, no two lamps closer than 7 m (%.0f cm)"), Which, Nearest), Nearest >= 700.0);
		TestTrue(FString::Printf(TEXT("%s, none further apart than 14 m (%.0f cm)"), Which, Furthest), Furthest <= 1400.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileReverseTest, "DreamCity.Streets.Profiles.AReversedProfileDressesTheOtherSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileReverseTest::RunTest(const FString& Parameters)
{
	FDressedTown Town;
	if (!Dress(*this, TwoRoads(240.0, TEXT("OneSide")), Town))
	{
		return false;
	}
	// Main runs along +X at Y = 60 m, so a driver's right is +Y. Reversed, the profile's one sidewalk is the other side.
	int32 Right = 0;
	int32 Left = 0;
	for (const FDreamCityDressedStreet& Street : Town.Streets)
	{
		const FDreamCitySubEdge& Edge = Town.Layout.Network.SubEdges[Street.SubEdge];
		const double Y = Edge.Points[0].Y;
		for (const FDreamCityGrammarInstance& Lamp : Street.Output.Instances)
		{
			Right += Lamp.Transform.GetTranslation().Y > Y ? 1 : 0;
			Left += Lamp.Transform.GetTranslation().Y < Y ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("every lamp on a driver's left (%d), none on the right (%d)"), Left, Right), Left > 0 && Right == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileIdentityTest, "DreamCity.Streets.Profiles.MovingAnotherRoadLeavesARoadsPiecesAsTheyWere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileIdentityTest::RunTest(const FString& Parameters)
{
	FDressedTown Before;
	FDressedTown After;
	if (!Dress(*this, TwoRoads(240.0, TEXT("Drawn")), Before) || !Dress(*this, TwoRoads(200.0, TEXT("Drawn")), After))
	{
		return false;
	}

	// Main's pieces, by their road: each hangs off the sub-edge, H(Instance, H(Scope, sub-edge, path)).
	const auto MainOf = [](const FDressedTown& Town, FDreamCityId& OutRoad)
	{
		TArray<const FDreamCityGrammarInstance*> Pieces;
		for (const FDreamCityDressedStreet& Street : Town.Streets)
		{
			const FDreamCitySubEdge& Edge = Town.Layout.Network.SubEdges[Street.SubEdge];
			if (FMath::IsNearlyEqual(Edge.Points[0].Y, 6000.0))
			{
				OutRoad = Edge.Id;
				for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
				{
					Pieces.Add(&Instance);
				}
			}
		}
		return Pieces;
	};
	FDreamCityId Road;
	FDreamCityId RoadAfter;
	const TArray<const FDreamCityGrammarInstance*> Was = MainOf(Before, Road);
	const TArray<const FDreamCityGrammarInstance*> Is = MainOf(After, RoadAfter);
	if (!TestTrue(FString::Printf(TEXT("Main is dressed (%d pieces)"), Was.Num()), Was.Num() >= 20) || !TestEqual(TEXT("Main keeps its identity"), RoadAfter, Road))
	{
		return false;
	}
	int32 Wrong = 0;
	for (const FDreamCityGrammarInstance* Piece : Was)
	{
		Wrong += Piece->Instance == DreamCity::Grammar::InstanceId(DreamCity::Grammar::ScopeId(Road, Piece->Path)) ? 0 : 1;
	}
	TestEqual(TEXT("each piece's identity is H(Instance, H(Scope, its road, its path))"), Wrong, 0);
	int32 Tall = 0;
	for (const FDreamCityGrammarInstance* Piece : Was)
	{
		Tall += Piece->Slot == FName(TEXT("Lamp")) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("its draws are a mix (%d lamps of %d)"), Tall, Was.Num()), Tall > 0 && Tall < Was.Num());

	// Far moved 40 m nearer: Main's pieces are the ones they were, drawn the same and standing to the bit where they stood.
	bool bSame = Was.Num() == Is.Num();
	for (int32 Index = 0; bSame && Index < Was.Num(); ++Index)
	{
		bSame = Was[Index]->Instance == Is[Index]->Instance && Was[Index]->Slot == Is[Index]->Slot && StandsAsItStood(Was[Index]->Transform, Is[Index]->Transform);
	}
	TestTrue(TEXT("moving another road leaves Main's pieces, their draws and their places as they were"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileDeformTest, "DreamCity.Streets.Profiles.APieceLaidWithDeformIsBentAlongACurvedRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileDeformTest::RunTest(const FString& Parameters)
{
	const FTestBoxMesh Box;
	FDressedTown Curved;
	FDressedTown Straight;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()) || !Dress(*this, CurvedRoad(TEXT("Kerbed")), Curved) || !Dress(*this, CrossTown(TEXT("Kerbed")), Straight))
	{
		return false;
	}

	// A road that runs straight is stretched as it always was: nothing to bend a mesh along.
	int32 Pieces = 0;
	int32 WithCurves = 0;
	for (const FDreamCityDressedStreet& Street : Straight.Streets)
	{
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			++Pieces;
			WithCurves += Piece.Deform == INDEX_NONE ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("straight roads are dressed (%d pieces)"), Pieces), Pieces > 0);
	TestEqual(TEXT("and none of their pieces carries a curve"), WithCurves, 0);

	FDreamCityKit Kit = StreetKit();
	Kit.Slots[Kit.FindSlot(TEXT("Kerb"))].Mesh = Box.Path();
	const auto Exists = [](const FString&) { return true; };
	if (!TestTrue(TEXT("the curved road is dressed"), !Curved.Streets.IsEmpty()))
	{
		return false;
	}
	for (const FDreamCityDressedStreet& Street : Curved.Streets)
	{
		const FName ClassName = Curved.Layout.Network.SubEdges[Street.SubEdge].Class;
		const FDreamCityRoadClass* Class = Curved.Definition.Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Each) { return Each.Name == ClassName; });
		FDreamCityStreetPiece Road;
		if (!TestNotNull(TEXT("the road's class"), Class) || !TestTrue(TEXT("the road's piece"), DreamCity::StreetPiece(Curved.Layout, Street.SubEdge, *Class, false, Road)))
		{
			return false;
		}
		if (!TestEqual(TEXT("a kerb along each sidewalk"), Street.Output.Instances.Num(), 2))
		{
			return false;
		}

		// A kerb stretched the whole length of the road is bent along it, joint by joint, and stands where a sidewalk is,
		// 6 m to 10 m from the centreline, whatever the road does -- where laid on its chord it leaves the road.
		for (const FDreamCityGrammarInstance& Kerb : Street.Output.Instances)
		{
			if (!TestTrue(TEXT("it names what bends it"), Street.Output.Deforms.IsValidIndex(Kerb.Deform)))
			{
				return false;
			}
			const FDreamCityGrammarDeform& Bend = Street.Output.Deforms[Kerb.Deform];
			TestEqual(TEXT("it carries the road's joints"), Bend.Curve.Points.Num(), Road.Points.Num());
			double Worst = 0;
			for (const double Along : { 0.0, 0.25, 0.5, 0.75, 1.0 })
			{
				for (const double Across : { 0.0, 0.5, 1.0 })
				{
					const FVector Local = FTestBoxMesh::Size() * FVector(Across, Along, 0.0);
					const FVector Bent = Bend.Curve.Map(Bend.Straight.TransformPosition(Local));
					const double Away = DistanceTo(Road.Points, FVector2D(Bent));
					Worst = FMath::Max(Worst, FMath::Max(600.0 - Away, Away - 1000.0));
				}
			}
			TestTrue(FString::Printf(TEXT("every point of it on the sidewalk, %.2f cm off at worst"), Worst), Worst < 5.0);

			const FVector Far = FTestBoxMesh::Size() * FVector(0.5, 1.0, 0.0);
			TestTrue(TEXT("its chord does not follow the road"), DistanceTo(Road.Points, FVector2D(Kerb.Transform.TransformPosition(Far))) > 5000.0);
		}

		// A bake draws it as the triangles of its mesh along the road.
		const TArray<FDreamCityPlacedPiece> Placed = DreamCity::PlacePieces(Street.Output.Instances, &Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Street.Output.Deforms);
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Groups;
		FDreamCityBuildingTarget Target(Surfaces, Groups);
		for (const FDreamCityPlacedPiece& Piece : Placed)
		{
			TestTrue(TEXT("a kerb is bent"), DreamCity::Project::DeformPiece(Piece, Target));
		}
		TestEqual(TEXT("no kerb is laid as an instance"), Groups.Num(), 0);
		if (!TestEqual(TEXT("in the one material of the mesh"), Surfaces.Num(), 1))
		{
			return false;
		}
		double Lowest = TNumericLimits<double>::Max();
		double Highest = TNumericLimits<double>::Lowest();
		double Off = 0;
		// On the sidewalks, a kerb above the road.
		const double Lift = Curved.Layout.Streets.Kerb;
		for (const FVector3f& Position : Surfaces[0].Positions)
		{
			const FVector At(Position);
			const double Away = DistanceTo(Road.Points, FVector2D(At));
			Off = FMath::Max(Off, FMath::Max(600.0 - Away, Away - 1000.0));
			Lowest = FMath::Min(Lowest, FMath::RadiansToDegrees(FMath::Atan2(At.Y, At.X)));
			Highest = FMath::Max(Highest, FMath::RadiansToDegrees(FMath::Atan2(At.Y, At.X)));
			if (At.Z < Lift - 0.01 || At.Z > FTestBoxMesh::Size().Z + Lift + 0.01)
			{
				Off = TNumericLimits<double>::Max();
			}
		}
		TestTrue(FString::Printf(TEXT("every triangle on the sidewalks, %.2f cm off at worst"), Off), Off < 5.0);
		TestTrue(FString::Printf(TEXT("all along the quarter-turn road (%.0f to %.0f degrees)"), Lowest, Highest), Highest - Lowest > 80.0);
		TestTrue(TEXT("cut at the road's joints"), Surfaces[0].Indices.Num() > 12 * 3 * Road.Points.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetProfileRaisedTest, "DreamCity.Streets.Profiles.ARaisedRoadIsDressedOnlyWhereItsClassNamesAProfile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetProfileRaisedTest::RunTest(const FString& Parameters)
{
	// A rail with no sidewalk and no profile, and a deck with both, side by side 12 m up, and an avenue on the ground.
	const FString City = TEXT(R"DCT(
city Elevated(Seed = 4)
{
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));
    network {
        Main = line((-10m, 100m), (310m, 100m), Class = Avenue);
        RailLine = line((-10m, 40m, 12m), (310m, 40m, 12m), Class = Rail, Level = 1);
        DeckLine = line((-10m, 160m, 12m), (310m, 160m, 12m), Class = Viaduct, Level = 1);
        class Avenue { Width = 12m; Sidewalk = 4m; Profile = Lamps; }
        class Rail { Width = 16m; Sidewalk = 0m; }
        class Viaduct { Width = 12m; Sidewalk = 4m; Profile = Lamps; }
    }
    district All { Fill = none; }
}
)DCT");
	FDressedTown Town;
	if (!Dress(*this, City, Town))
	{
		return false;
	}
	TestEqual(TEXT("the rail has no piece of street on it"), PiecesOn(Town, TEXT("Rail")).Num(), 0);
	TestFalse(TEXT("nor is it dressed at all"), Town.Streets.ContainsByPredicate([&Town](const FDreamCityDressedStreet& Street) { return Town.Layout.Network.SubEdges[Street.SubEdge].Class == TEXT("Rail"); }));
	const TArray<const FDreamCityGrammarInstance*> OnDeck = PiecesOn(Town, TEXT("Viaduct"));
	TestTrue(FString::Printf(TEXT("the deck, whose class names a profile, is dressed (%d)"), OnDeck.Num()), OnDeck.Num() >= 10);
	for (const FDreamCityGrammarInstance* Lamp : OnDeck)
	{
		TestTrue(TEXT("on the deck's sidewalks, 12 m up and a kerb"), FMath::IsNearlyEqual(Lamp->Transform.GetTranslation().Z, 1200.0 + Town.Layout.Streets.Kerb, 1.0));
	}
	TestTrue(TEXT("and so is the avenue on the ground"), PiecesOn(Town, TEXT("Avenue")).Num() >= 10);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
