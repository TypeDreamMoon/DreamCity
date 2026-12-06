// Copyright DreamMoon. All Rights Reserved.

// Anchors: places a .dct names, bound to a lot by its identity, kept on it as the city is made again (City.md, Anchors).

#include "DreamCityAnchors.h"
#include "DreamCityDctCodes.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAnchorTests
{
	/** The small city with these statements in it, before its district. */
	FDreamCityCompiledCity Compile(const TCHAR* Anchors)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
		Town = Town.Replace(TEXT("    district All {"), *(FString(Anchors) + TEXT("    district All {")));
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	const FDreamCityDiagnostic* Find(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}

	const FDreamCityLot* LotOf(const FDreamCityBuiltCity& Built, const FDreamCityAnchor& Anchor)
	{
		const int32 Index = Built.Layout.FindLot(Anchor.Lot);
		return Index == INDEX_NONE ? nullptr : &Built.Layout.Lots[Index];
	}

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Last = Polygon.Num() - 1; Index < Polygon.Num(); Last = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAnchorBoundTest, "DreamCity.Anchors.EachIsBoundToTheLotItNamesAndStandsWhereItSays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAnchorBoundTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(TEXT(R"(    anchor HOME { At = (40m, 50m); Offset = (0m, 0m, 3m); Tags = (Story, Home); }
    anchor WINDOW { Lot = HOME; Offset = (0m, 2m, 6m); Facing = toward(CORNER); }
    anchor CORNER { Street = Main; Near = (150m, 75m); Facing = 90deg; Tolerance = 5m; }
)"));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.ToString());
		}
		return false;
	}
	TestEqual(TEXT("three anchors said"), City.Definition.Anchors.Num(), 3);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestNull(TEXT("all bound"), Find(Built.Diagnostics, DreamCity::DctCodes::AnchorUnbound));
	const TArray<FDreamCityAnchor>& Anchors = Built.Anchors;
	if (!TestEqual(TEXT("three anchors made, in the order said"), Anchors.Num(), 3) || Anchors[0].Id != TEXT("HOME") || Anchors[2].Id != TEXT("CORNER"))
	{
		return false;
	}
	const FDreamCityAnchor& Home = Anchors[0];
	const FDreamCityLot* HomeLot = LotOf(Built, Home);
	if (!TestNotNull(TEXT("HOME is bound to a lot made"), HomeLot))
	{
		return false;
	}
	const FDreamCityLot* Holding = Built.Layout.Lots.FindByPredicate([](const FDreamCityLot& Each) { return Inside(Each.Polygon, FVector2D(4000.0, 5000.0)); });
	TestTrue(TEXT("the lot its point falls in, where one does"), !Holding || Holding == HomeLot);
	TestTrue(TEXT("standing there, 3 m over the lot's ground"), FVector::Dist(Home.World.GetLocation(), FVector(4000.0, 5000.0, HomeLot->BaseZ + 300.0)) < 1.0);
	TestTrue(TEXT("with its tags"), Home.Tags.Contains(TEXT("Story")) && Home.Tags.Contains(TEXT("Home")));
	TestTrue(TEXT("found by name"), DreamCity::Anchors::Find(Anchors, TEXT("HOME")) == &Home && !DreamCity::Anchors::Find(Anchors, TEXT("NOWHERE")));

	const FDreamCityAnchor& Window = Anchors[1];
	const FDreamCityAnchor& Corner = Anchors[2];
	TestEqual(TEXT("WINDOW shares HOME's lot"), Window.Lot, Home.Lot);
	TestTrue(TEXT("offset from HOME in its frame"), FVector::Dist(Window.InLot.GetLocation(), Home.InLot.GetLocation() + FVector(0.0, 200.0, 600.0)) < 1.0);
	const FVector2D Toward = FVector2D(Corner.World.GetLocation() - Window.World.GetLocation()).GetSafeNormal();
	TestTrue(TEXT("and faces CORNER"), FVector2D::DotProduct(FVector2D(Window.World.GetRotation().GetForwardVector()), Toward) > 0.999);

	const FDreamCityLot* CornerLot = LotOf(Built, Corner);
	if (!TestNotNull(TEXT("CORNER is bound to a lot made"), CornerLot))
	{
		return false;
	}
	TestTrue(TEXT("on a lot fronting Main, its front along it"), FMath::Abs(Corner.World.GetLocation().Y - 7500.0) < 1000.0);
	TestEqual(TEXT("its Tolerance"), Corner.Tolerance, 500.0);
	const FTransform Frame = DreamCity::Anchors::LotFrame(*CornerLot);
	TestTrue(TEXT("turned a quarter in its lot's frame"), FMath::IsNearlyEqual(Corner.InLot.Rotator().Yaw, 90.0, 0.01)
		&& Corner.World.GetRotation().GetForwardVector().Equals(Frame.GetRotation().GetRightVector(), 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAnchorKeptTest, "DreamCity.Anchors.EachIsKeptOnItsLotAsTheCityIsMadeAgainAndSaysWhereItCannotBe",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAnchorKeptTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(TEXT("    anchor HOME { At = (40m, 50m); }\n    anchor SHOP { At = (160m, 100m); Tolerance = 1m; }\n"));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity First = DreamCity::Project::BuildCity(City);
	if (!TestEqual(TEXT("both made"), First.Anchors.Num(), 2))
	{
		return false;
	}

	// The bake before had HOME elsewhere in its lot: it stays there.
	TArray<FDreamCityAnchor> Before = First.Anchors;
	Before[0].InLot.AddToTranslation(FVector(50.0, 100.0, 0.0));
	{
		FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
		DreamCity::Project::KeepAnchors(City, Before, Again);
		const FDreamCityAnchor& Home = Again.Anchors[0];
		TestEqual(TEXT("its lot still made, it stays on it"), Home.Lot, Before[0].Lot);
		TestTrue(TEXT("where it stood in it"), Home.InLot.GetLocation().Equals(Before[0].InLot.GetLocation(), 0.01));
		TestTrue(TEXT("the world where its lot puts it"), FVector::Dist(Home.World.GetLocation(), First.Anchors[0].World.GetLocation()) < 115.0);
		TestNull(TEXT("nothing said: it moved by no more than its Tolerance"), Find(Again.Diagnostics, DreamCity::DctCodes::AnchorMoved));
	}

	// Its lot gone, it stands where it is bound now, said; farther than its Tolerance, an error.
	Before = First.Anchors;
	Before[1].Lot = DreamCity::LandmarkId(FDreamCityId(), TEXT("Gone"));
	Before[1].World.AddToTranslation(FVector(500.0, 0.0, 0.0));
	{
		FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
		DreamCity::Project::KeepAnchors(City, Before, Again);
		const FDreamCityAnchor& Shop = Again.Anchors[1];
		TestEqual(TEXT("its lot gone, it stands on the one it is bound to now"), Shop.Lot, First.Anchors[1].Lot);
		const FDreamCityDiagnostic* Gone = Find(Again.Diagnostics, DreamCity::DctCodes::AnchorLotGone);
		TestTrue(TEXT("said, a warning, at its statement"), Gone && Gone->Severity == EDreamCityDiagnosticSeverity::Warning && Gone->Line > 0);
		const FDreamCityDiagnostic* Moved = Find(Again.Diagnostics, DreamCity::DctCodes::AnchorMoved);
		TestTrue(TEXT("5 m from where it stood, past its 1 m, an error"), Moved && Moved->Severity == EDreamCityDiagnosticSeverity::Error);
	}

	// Written anew, it is not held to the bake before.
	const FDreamCityCompiledCity Rewritten = Compile(TEXT("    anchor HOME { At = (40m, 50m); Offset = (1m, 0m, 0m); }\n    anchor SHOP { At = (160m, 100m); Tolerance = 1m; }\n"));
	Before = First.Anchors;
	Before[0].World.AddToTranslation(FVector(5000.0, 0.0, 0.0));
	{
		FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(Rewritten);
		DreamCity::Project::KeepAnchors(Rewritten, Before, Again);
		TestNull(TEXT("an anchor written anew is not held"), Find(Again.Diagnostics, DreamCity::DctCodes::AnchorMoved));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAnchorErrorsTest, "DreamCity.Anchors.AnAnchorBoundNoWayOrToNothingIsAnError",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAnchorErrorsTest::RunTest(const FString& Parameters)
{
	const auto Errs = [this](const TCHAR* What, const TCHAR* Anchors)
	{
		const FDreamCityCompiledCity City = Compile(Anchors);
		TestTrue(What, City.HasErrors());
	};
	Errs(TEXT("bound no way"), TEXT("    anchor A { Tags = (Story); }\n"));
	Errs(TEXT("bound two ways"), TEXT("    anchor A { At = (40m, 50m); Street = Main; Near = (40m, 75m); }\n"));
	Errs(TEXT("a street with no Near"), TEXT("    anchor A { Street = Main; }\n"));
	Errs(TEXT("a street the city has not"), TEXT("    anchor A { Street = Nowhere; Near = (40m, 75m); }\n"));
	Errs(TEXT("sharing the lot of no anchor"), TEXT("    anchor A { Lot = B; }\n"));
	Errs(TEXT("facing no anchor"), TEXT("    anchor A { At = (40m, 50m); Facing = toward(B); }\n"));
	Errs(TEXT("named twice"), TEXT("    anchor A { At = (40m, 50m); }\n    anchor A { At = (60m, 50m); }\n"));

	const FDreamCityCompiledCity Far = Compile(TEXT("    anchor A { At = (900m, 900m); }\n"));
	TestFalse(TEXT("a point far from the city compiles"), Far.HasErrors());
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Far);
	const FDreamCityDiagnostic* Unbound = Find(Built.Diagnostics, DreamCity::DctCodes::AnchorUnbound);
	TestTrue(TEXT("but bound to no lot, an error at its statement"), Unbound && Unbound->Severity == EDreamCityDiagnosticSeverity::Error && Unbound->Line > 0);
	TestEqual(TEXT("and not made"), Built.Anchors.Num(), 0);
	return true;
}
}

#endif
