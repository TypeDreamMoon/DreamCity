// Copyright DreamMoon. All Rights Reserved.

// Auditing a baked city: what it holds counted as the bake holds it -- every piece once, by mesh, slot, source and cell, each
// cell as many as the cells the bake splits the city into hold -- and what no one can see found: a crate shut inside each
// building and one sunk under each lot, and nothing else; and a city that drops what is hidden baked and grown without it.

#include "DreamCityAudit.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAuditTests
{
	/** The small town's box of a building, a crate shut inside it, and a crate sunk 3 m under its lot. */
	const TCHAR* const Hiding = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot    -> House Sunk
    House  -> extrude(lot.height) Mass
    Mass   -> Shell Inside
    Shell  -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Roof   -> poly(Material = "/Game/M_Roof")
    Inside -> mesh(Kit.Crate, Fit = Center)
    Sunk   -> translate(0, 0, -3m) mesh(Kit.Crate, Fit = Center)
}
)DCG");

	const TCHAR* const HidingKit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
    Crate { Size = (1m, 1m, 1m); }
}
)DCK");

	struct FBaked
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		UDreamCityData* Data = nullptr;
	};

	/** The small town with its streets dressed, its lots built with Building and Kit, baked: the street kit's post's mesh there,
	 *  every other missing. */
	FBaked Bake(FAutomationTestBase& Test, const TCHAR* Building, const TCHAR* Kit, const bool bDropHidden = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		if (bDropHidden)
		{
			FString& City = Files.Texts[TEXT("Cities/Small.dct")];
			City = City.Replace(TEXT("    Boundary ="), TEXT("    DropHidden = true;\n    Boundary ="), ESearchCase::CaseSensitive);
		}
		if (Building)
		{
			Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Building;
			Files.Texts[TEXT("Lib/kits/Box.dck")] = Kit;
		}
		FBaked Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Out.City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		Out.Built = DreamCity::Project::BuildCity(Out.City);
		Out.Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(Out.City, Out.Built, *Out.Data, [](const FString& Mesh) { return Mesh == DreamCityTests::PostMesh; });
		return Out;
	}

	/** How many lots' outlines pass within Reach of a point, in plan. */
	int32 LotsBy(const FDreamCityLayout& Layout, const FVector& At, const double Reach)
	{
		int32 Count = 0;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			for (int32 Index = 0, Previous = Lot.Polygon.Num() - 1; Index < Lot.Polygon.Num(); Previous = Index++)
			{
				if (FMath::PointDistToSegment(FVector(At.X, At.Y, 0.0), FVector(Lot.Polygon[Previous], 0.0), FVector(Lot.Polygon[Index], 0.0)) <= Reach)
				{
					++Count;
					break;
				}
			}
		}
		return Count;
	}

	int64 PiecesOf(const TArray<FDreamCityInstanceGroup>& Groups)
	{
		int64 Count = 0;
		for (const FDreamCityInstanceGroup& Group : Groups)
		{
			Count += Group.Transforms.Num();
		}
		return Count;
	}
}

using namespace DreamCityAuditTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAuditCountsTest, "DreamCity.Audit.WhatACityHoldsIsCountedAsTheBakeHoldsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAuditCountsTest::RunTest(const FString& Parameters)
{
	const FBaked Baked = Bake(*this, nullptr, nullptr);
	if (!TestNotNull(TEXT("the town is baked"), Baked.Data))
	{
		return false;
	}
	const UDreamCityData& Data = *Baked.Data;
	FDreamCityAuditOptions Options;
	Options.CellSize = 6400.0;
	Options.bHidden = false;
	const FDreamCityAudit Audit = DreamCity::Project::AuditCity(Data, Options);
	const int64 Lots = PiecesOf(Data.Instances);
	const int64 Streets = PiecesOf(Data.StreetPieces);
	TestTrue(TEXT("the town has buildings and posts along its streets"), Lots > 0 && Streets > 0);
	TestEqual(TEXT("every piece once"), Audit.Pieces.Pieces, Lots + Streets);
	const FDreamCityAuditCount* Buildings = Audit.BySource.Find(EDreamCityAuditSource::Building);
	const FDreamCityAuditCount* Posts = Audit.BySource.Find(EDreamCityAuditSource::Street);
	TestTrue(TEXT("the lots' pieces are the buildings'"), Buildings && Buildings->Pieces == Lots);
	TestTrue(TEXT("and the dressing's the streets'"), Posts && Posts->Pieces == Streets);

	// Each of a mesh's pieces its triangles: here none has a source to read, and each is drawn as the engine's cube.
	int64 ByMesh = 0;
	for (const TPair<FString, FDreamCityAuditCount>& Each : Audit.ByMesh)
	{
		ByMesh += Each.Value.Pieces;
	}
	TestEqual(TEXT("as many by mesh"), ByMesh, Audit.Pieces.Pieces);
	TestEqual(TEXT("a cube each, 12 triangles"), Audit.Pieces.Triangles, Audit.Pieces.Pieces * 12);
	const FDreamCityAuditCount* Post = Audit.BySlot.Find(TEXT("SM_Post"));
	TestTrue(TEXT("the posts counted by their mesh's name, the street kit not kept"), Post && Post->Pieces == Streets);
	const FDreamCityAuditCount* Panels = Audit.BySlot.Find(TEXT("box"));
	TestTrue(TEXT("and the buildings' panels, which have none, as boxes"), Panels && Panels->Pieces == Lots);

	// Each cell as many as the bake's cell of the same size holds.
	int32 Matched = 0;
	int32 Wrong = 0;
	int64 InCells = 0;
	for (const FDreamCityCell& Cell : Data.SplitIntoCells(Options.CellSize))
	{
		const int64 Held = PiecesOf(Cell.Instances) + PiecesOf(Cell.StreetPieces);
		InCells += Held;
		const FDreamCityAuditCount* Counted = Audit.ByCell.Find(Cell.Cell);
		(Held == (Counted ? Counted->Pieces : 0) ? Matched : Wrong) += 1;
	}
	TestTrue(FString::Printf(TEXT("each cell's pieces as the bake's cells hold them (%d of %d)"), Matched, Matched + Wrong), Matched > 1 && Wrong == 0);
	TestEqual(TEXT("and all of them"), InCells, Audit.Pieces.Pieces);

	// The surfaces' triangles: its streets and its roofs.
	int64 Surfaces = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
	{
		Surfaces += Surface.Indices.Num() / 3;
	}
	TestEqual(TEXT("every surface triangle"), Audit.SurfaceTriangles, Surfaces);
	const FString Json = Audit.ToJson();
	TestTrue(TEXT("the report written as JSON"), Json.StartsWith(TEXT("{")) && Json.Contains(TEXT("\"byMesh\"")) && Json.Contains(TEXT("\"byCell\"")));
	TestTrue(TEXT("and for a person"), Audit.Summary().Contains(TEXT("pieces")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAuditHiddenTest, "DreamCity.Audit.WhatIsShutInABuildingOrSunkUnderTheGroundIsFound",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAuditHiddenTest::RunTest(const FString& Parameters)
{
	const FBaked Baked = Bake(*this, Hiding, HidingKit);
	if (!TestNotNull(TEXT("the town is baked"), Baked.Data))
	{
		return false;
	}
	// The crates the grammar shut in and sank, by identity, and the rule that laid each piece.
	TSet<FDreamCityId> Shut;
	TSet<FDreamCityId> Sunk;
	TMap<FDreamCityId, FName> RuleOf;
	for (const FDreamCityGrammarOutput& Building : Baked.Built.Buildings)
	{
		for (const FDreamCityGrammarInstance& Instance : Building.Instances)
		{
			RuleOf.Add(Instance.Instance, Instance.Rule);
			if (Instance.Slot == TEXT("Crate"))
			{
				(Instance.Rule == TEXT("Sunk") ? Sunk : Shut).Add(Instance.Instance);
			}
		}
	}
	if (!TestTrue(FString::Printf(TEXT("a crate shut in and one sunk on each lot (%d, %d)"), Shut.Num(), Sunk.Num()), Shut.Num() > 3 && Shut.Num() == Sunk.Num()))
	{
		return false;
	}
	const FDreamCityAudit Audit = DreamCity::Project::AuditCity(*Baked.Data);
	TSet<FDreamCityId> FoundShut;
	TSet<FDreamCityId> FoundSunk;
	int32 Else = 0;
	int32 Walls = 0;
	for (const FDreamCityAuditHidden& Hidden : Audit.Hidden)
	{
		const bool bIn = Hidden.Why == EDreamCityAuditHiding::InBuilding;
		if ((bIn ? Shut : Sunk).Contains(Hidden.Instance))
		{
			(bIn ? FoundShut : FoundSunk).Add(Hidden.Instance);
		}
		else if (bIn && RuleOf.FindRef(Hidden.Instance) == TEXT("Wall") && LotsBy(Baked.Built.Layout, Hidden.Location, 100.0) >= 2)
		{
			// A wall two buildings stand back to back against, seen from neither side.
			++Walls;
		}
		else
		{
			++Else;
			if (Else == 1)
			{
				AddInfo(FString::Printf(TEXT("hidden and not a crate: %s by %s at %s"), *Hidden.Mesh, *RuleOf.FindRef(Hidden.Instance).ToString(), *Hidden.Location.ToString()));
			}
		}
	}
	AddInfo(Audit.Summary(5));
	TestEqual(TEXT("every crate shut in a building is found in it"), FoundShut.Num(), Shut.Num());
	TestEqual(TEXT("every crate sunk is found under the ground"), FoundSunk.Num(), Sunk.Num());
	AddInfo(FString::Printf(TEXT("%d walls between two buildings hidden"), Walls));
	TestEqual(TEXT("and nothing else but a wall two buildings stand against: the rest of the walls, the roofs and the posts are seen"), Else, 0);
	TestEqual(TEXT("each piece looked into once"), Audit.Looked, Audit.Pieces.Pieces);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAuditDropTest, "DreamCity.Audit.ACityThatDropsWhatIsHiddenIsBakedAndGrownWithoutIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAuditDropTest::RunTest(const FString& Parameters)
{
	const FBaked Plain = Bake(*this, Hiding, HidingKit);
	const FBaked Dropping = Bake(*this, Hiding, HidingKit, /*bDropHidden=*/true);
	if (!TestTrue(TEXT("both baked"), Plain.Data && Dropping.Data))
	{
		return false;
	}
	TestTrue(TEXT("the city says it"), Dropping.City.Definition.bDropHidden && !Plain.City.Definition.bDropHidden);
	TSet<FDreamCityId> Hidden;
	for (const FDreamCityAuditHidden& Each : DreamCity::Project::AuditCity(*Plain.Data).Hidden)
	{
		Hidden.Add(Each.Instance);
	}
	const auto PiecesBy = [](const UDreamCityData& Data)
	{
		TMap<FDreamCityId, FTransform> Out;
		for (const TArray<FDreamCityInstanceGroup>* Groups : { &Data.Instances, &Data.StreetPieces })
		{
			for (const FDreamCityInstanceGroup& Group : *Groups)
			{
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					Out.Add(Group.Instances[Index], Group.Transforms[Index]);
				}
			}
		}
		return Out;
	};
	const TMap<FDreamCityId, FTransform> Before = PiecesBy(*Plain.Data);
	const TMap<FDreamCityId, FTransform> After = PiecesBy(*Dropping.Data);
	int32 Kept = 0;
	int32 Wrong = 0;
	for (const TPair<FDreamCityId, FTransform>& Each : Before)
	{
		const FTransform* Now = After.Find(Each.Key);
		if (Hidden.Contains(Each.Key) ? Now != nullptr : !(Now && Now->Equals(Each.Value, 0.0)))
		{
			++Wrong;
		}
		Kept += Now ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("baked without the %d hidden, the other %d where they were"), Hidden.Num(), Kept), Hidden.Num() > 3 && Wrong == 0);
	TestEqual(TEXT("and nothing more"), After.Num(), Before.Num() - Hidden.Num());
	TArray<FDreamCityId> Culled = Hidden.Array();
	Culled.Sort();
	TestTrue(TEXT("each kept by identity"), Dropping.Data->Expansion.Culled == Culled);
	TestTrue(TEXT("none kept so where nothing is dropped"), Plain.Data->Expansion.Culled.IsEmpty());

	// Grown again, a lot lays none of what was dropped, and all else.
	int32 Grown = 0;
	int32 Laid = 0;
	for (const FDreamCityLot& Lot : Dropping.Data->Lots)
	{
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Lot, Dropping.Data->Expansion);
		for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
		{
			++Grown;
			Laid += Hidden.Contains(Piece.Instance) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("its lots grown again lay none of it (%d of %d)"), Laid, Grown), Grown > 0 && Laid == 0);
	return true;
}

#endif
