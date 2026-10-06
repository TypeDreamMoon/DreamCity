// Copyright DreamMoon. All Rights Reserved.

// The identity rules at the grammar layer: expansion is a pure function of its inputs, to the bit and on any thread;
// a scope's identity is H(Scope, building, path) and an instance's H(Instance, scope); changing one rule moves only
// identities in the subtree it governs; and changing the city's seed changes random choices but no identity above a
// weighted pick.

#include "Async/ParallelFor.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityRandom.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrammarIdentityTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const SeedsSource = TEXT(R"DCG(grammar Seeds
{
    Lot     -> extrude(rand(9m, 12m)) Mass
    Mass    -> comp(Faces) { Front: Facade  Side: Facade  Back: Facade }
    Facade  -> { Plain: 1, Windows: 1 }
    Plain   -> poly(Material = "plain")
    Windows -> split(X) "[Bay]*"
    Bay(Size = 2m) -> poly(Material = "bay")
}

grammar Recipe
{
    Lot  -> extrude(rand(1m, 2m)) Mass
    Mass -> comp(Faces) { Top: Cap }
    Cap  -> poly(Material = "cap")
}
)DCG");

	bool SameTransform(const FTransform& A, const FTransform& B)
	{
		const FQuat QA = A.GetRotation();
		const FQuat QB = B.GetRotation();
		return A.GetTranslation() == B.GetTranslation() && A.GetScale3D() == B.GetScale3D() && QA.X == QB.X && QA.Y == QB.Y && QA.Z == QB.Z && QA.W == QB.W;
	}
}

using namespace DreamCityGrammarIdentityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrammarTenRunsTest, "DreamCity.Grammar.Identity.TenRunsOnManyThreadsAgreeToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrammarTenRunsTest::RunTest(const FString& Parameters)
{
	FString KyotoSource;
	FString TowerSource;
	FDreamCityGrammarIR Kyoto;
	FDreamCityGrammarIR Tower;
	if (!LoadSource(*this, TEXT("Kyoto.dcg"), KyotoSource) || !LoadSource(*this, TEXT("NY_Tower.dcg"), TowerSource)
		|| !CompileGrammar(*this, KyotoSource, TEXT("Kyoto"), Kyoto) || !CompileGrammar(*this, TowerSource, TEXT("NY_Tower"), Tower))
	{
		return false;
	}
	const FDreamCityKit KyotoPieces = KyotoKit();
	const FDreamCityKit TowerPieces = NyKit();

	struct FJob
	{
		FDreamCityLot Lot;
		const FDreamCityGrammarIR* Grammar = nullptr;
		const FDreamCityKit* Kit = nullptr;
	};
	TArray<FJob> Jobs;
	for (const FNamedLot& Lot : KyotoLots())
	{
		Jobs.Add({ Lot.Lot, &Kyoto, &KyotoPieces });
	}
	for (const FNamedLot& Lot : NyLots())
	{
		Jobs.Add({ Lot.Lot, &Tower, &TowerPieces });
	}

	TArray<FDreamCityGrammarOutput> Reference;
	for (const FJob& Job : Jobs)
	{
		Reference.Add(ExpandForTest(Job.Lot, *Job.Grammar, *Job.Kit));
	}

	// Ten rounds of every lot, all at once, interleaved across the worker threads.
	constexpr int32 Rounds = 10;
	TArray<FDreamCityGrammarOutput> Runs;
	Runs.SetNum(Rounds * Jobs.Num());
	ParallelFor(Runs.Num(), [&Runs, &Jobs](const int32 Index)
	{
		const FJob& Job = Jobs[Index % Jobs.Num()];
		Runs[Index] = ExpandForTest(Job.Lot, *Job.Grammar, *Job.Kit);
	});

	int32 Instances = 0;
	for (int32 Index = 0; Index < Runs.Num(); ++Index)
	{
		FString Difference;
		if (!AreBitIdentical(Reference[Index % Jobs.Num()], Runs[Index], Difference))
		{
			AddError(FString::Printf(TEXT("Round %d of lot %d differs from the reference: %s"), Index / Jobs.Num(), Index % Jobs.Num(), *Difference));
			return false;
		}
		Instances += Runs[Index].Instances.Num();
	}
	TestTrue(FString::Printf(TEXT("the runs placed something (%d instances)"), Instances), Instances > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrammarRecipeTest, "DreamCity.Grammar.Identity.IdentitiesAndSeedsFollowTheDocumentedRecipes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrammarRecipeTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Recipe;
	if (!CompileGrammar(*this, SeedsSource, TEXT("Recipe"), Recipe))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Recipe"), FVector2D(0, 0), 0, 1000, 1000, 500);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Recipe, FDreamCityKit());
	if (!TestEqual(TEXT("one polygon"), Output.Polygons.Num(), 1))
	{
		return false;
	}
	const FDreamCityGrammarPolygon& Cap = Output.Polygons[0];
	TestEqual(TEXT("its path"), Cap.Path, FString(TEXT("Lot/Mass/Cap[top.0]/poly[0]")));

	// building.id == lot.id; scope = H(Scope, building, path); instance = H(Instance, scope).
	const FDreamCityId Building(EDreamCityIdKind::Building, Lot.Id.Value);
	const FDreamCityId Scope = FDreamCityIdBuilder(EDreamCityIdKind::Scope, Building).Text(Cap.Path).Build();
	TestEqual(TEXT("the scope identity"), Cap.Scope, Scope);
	TestEqual(TEXT("the instance identity"), Cap.Instance, FDreamCityIdBuilder(EDreamCityIdKind::Instance, Scope).Build());

	// The first draw of the lot's own scope: seed(scope) = H(seed, building seed, path).
	FDreamCityRandom Stream(DreamCity::SeedFor(Lot.Seed, TEXT("Lot")));
	const double Height = 100.0 + 100.0 * Stream.Fraction();
	TestEqual(TEXT("rand(1m, 2m) is the first draw of the Lot scope's stream"), Cap.Points[0].Z, Height, 1e-9);

	// Identities hold no coordinates: the same lot moved and turned keeps them.
	const FDreamCityLot Moved = MakeRectLot(TEXT("Recipe"), FVector2D(7000, -3000), 25, 1000, 1000, 500);
	const FDreamCityGrammarOutput MovedOutput = ExpandForTest(Moved, Recipe, FDreamCityKit());
	if (TestEqual(TEXT("one polygon, moved"), MovedOutput.Polygons.Num(), 1))
	{
		TestEqual(TEXT("the same instance identity, moved"), MovedOutput.Polygons[0].Instance, Cap.Instance);
		TestEqual(TEXT("the same random height, moved"), MovedOutput.Polygons[0].Points[0].Z, Height, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrammarRuleLocalityTest, "DreamCity.Grammar.Identity.ChangingOneRuleMovesOnlyItsSubtree",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrammarRuleLocalityTest::RunTest(const FString& Parameters)
{
	FString Source;
	if (!LoadSource(*this, TEXT("Kyoto.dcg"), Source))
	{
		return false;
	}
	// The shop floor's door moves from the left to the right.
	const FString Changed = Source.Replace(TEXT("\"[Post][Noren][Shoji]*[Post]\""), TEXT("\"[Post][Shoji]*[Noren][Post]\""), ESearchCase::CaseSensitive);
	if (!TestNotEqual(TEXT("the source changed"), Changed, Source))
	{
		return false;
	}
	FDreamCityGrammarIR Before;
	FDreamCityGrammarIR After;
	if (!CompileGrammar(*this, Source, TEXT("Kyoto"), Before) || !CompileGrammar(*this, Changed, TEXT("Kyoto"), After))
	{
		return false;
	}

	const FDreamCityKit Kit = KyotoKit();
	for (const FNamedLot& Lot : KyotoLots())
	{
		const FDreamCityGrammarOutput Old = ExpandForTest(Lot.Lot, Before, Kit);
		const FDreamCityGrammarOutput New = ExpandForTest(Lot.Lot, After, Kit);
		TMap<FString, const FDreamCityGrammarInstance*> NewByPath;
		for (const FDreamCityGrammarInstance& Instance : New.Instances)
		{
			NewByPath.Add(Instance.Path, &Instance);
		}

		int32 Kept = 0;
		int32 Moved = 0;
		for (const FDreamCityGrammarInstance& Instance : Old.Instances)
		{
			const bool bUnderShop = Instance.Path.Contains(TEXT("/Shop["));
			const FDreamCityGrammarInstance* const* Match = NewByPath.Find(Instance.Path);
			if (!bUnderShop)
			{
				if (!Match || (*Match)->Instance != Instance.Instance || !SameTransform((*Match)->Transform, Instance.Transform))
				{
					AddError(FString::Printf(TEXT("%s: %s is outside the changed rule but moved"), *Lot.Name, *Instance.Path));
				}
				++Kept;
			}
			else if (!Match || !SameTransform((*Match)->Transform, Instance.Transform) || (*Match)->Slot != Instance.Slot)
			{
				++Moved;
			}
		}
		int32 NewOutside = 0;
		for (const FDreamCityGrammarInstance& Instance : New.Instances)
		{
			NewOutside += Instance.Path.Contains(TEXT("/Shop[")) ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("%s: nothing appears outside the changed rule"), *Lot.Name), NewOutside, Kept);
		TestTrue(FString::Printf(TEXT("%s: the change shows inside it (%d moved)"), *Lot.Name, Moved), Moved > 0);
		TestTrue(FString::Printf(TEXT("%s: and most of the building is untouched (%d kept)"), *Lot.Name, Kept), Kept > Moved);
		TestEqual(FString::Printf(TEXT("%s: the polygons are untouched"), *Lot.Name), New.Polygons.Num(), Old.Polygons.Num());
		for (int32 Index = 0; Index < Old.Polygons.Num() && Index < New.Polygons.Num(); ++Index)
		{
			TestEqual(FString::Printf(TEXT("%s: polygon %d keeps its identity"), *Lot.Name, Index), New.Polygons[Index].Instance, Old.Polygons[Index].Instance);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrammarSeedTest, "DreamCity.Grammar.Identity.ChangingTheCitySeedKeepsIdentitiesAboveAWeightedPick",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrammarSeedTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Seeds;
	if (!CompileGrammar(*this, SeedsSource, TEXT("Seeds"), Seeds))
	{
		return false;
	}
	int32 PicksChanged = 0;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const FString Name = FString::Printf(TEXT("Seeds%d"), Index);
		const FDreamCityLot First = MakeRectLot(Name, FVector2D(0, 0), 0, 1000, 800, 900, {}, 1337);
		const FDreamCityLot Second = MakeRectLot(Name, FVector2D(0, 0), 0, 1000, 800, 900, {}, 4242);
		TestEqual(*FString::Printf(TEXT("%s: the lot keeps its identity"), *Name), Second.Id, First.Id);
		TestNotEqual(*FString::Printf(TEXT("%s: but not its seed"), *Name), Second.Seed, First.Seed);

		const FDreamCityGrammarOutput A = ExpandForTest(First, Seeds, FDreamCityKit(), 1337);
		const FDreamCityGrammarOutput B = ExpandForTest(Second, Seeds, FDreamCityKit(), 4242);

		// Every scope above the pick -- the lot, the mass, the facades -- keeps its identity.
		TMap<FString, FDreamCityId> Above;
		for (const FDreamCityGrammarScopeRecord& Scope : A.Scopes)
		{
			if (!Scope.Path.Contains(TEXT("/Plain")) && !Scope.Path.Contains(TEXT("/Windows")))
			{
				Above.Add(Scope.Path, Scope.Id);
			}
		}
		TestEqual(*FString::Printf(TEXT("%s: the lot, the mass and four facades are above the pick"), *Name), Above.Num(), 6);
		int32 Matched = 0;
		for (const FDreamCityGrammarScopeRecord& Scope : B.Scopes)
		{
			if (const FDreamCityId* Id = Above.Find(Scope.Path))
			{
				Matched += *Id == Scope.Id ? 1 : 0;
			}
		}
		TestEqual(*FString::Printf(TEXT("%s: all of them keep their identities under another seed"), *Name), Matched, Above.Num());

		// The height is random and follows the seed.
		const auto Highest = [](const FDreamCityGrammarOutput& Output)
		{
			double Z = 0;
			for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
			{
				for (const FVector& Point : Polygon.Points)
				{
					Z = FMath::Max(Z, Point.Z);
				}
			}
			return Z;
		};
		TestNotEqual(*FString::Printf(TEXT("%s: another seed, another height"), *Name), Highest(B), Highest(A));

		// Which facades took which branch.
		const auto Picks = [](const FDreamCityGrammarOutput& Output)
		{
			TArray<FString> Paths;
			for (const FDreamCityGrammarScopeRecord& Scope : Output.Scopes)
			{
				if (Scope.Symbol == FName(TEXT("Plain")) || Scope.Symbol == FName(TEXT("Windows")))
				{
					Paths.Add(Scope.Path);
				}
			}
			return FString::Join(Paths, TEXT(" "));
		};
		PicksChanged += Picks(A) != Picks(B) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("another seed changes some picks (%d of 6 lots)"), PicksChanged), PicksChanged > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
