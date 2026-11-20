// Copyright DreamMoon. All Rights Reserved.

// A kit imported from meshes guesses where its pieces are used (Kits.md, Importing a kit): the import rules' [Points] name the
// kind a mesh's name makes it, and a point of the kind is written where the mesh measures it -- a seat on what faces up at its
// middle, a row of them along a long bench -- said above the slot, and the kit compiles.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractImportTest, "DreamCity.Interact.Import.TheRulesGuessWhereAnImportedPieceIsUsed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractImportTest::RunTest(const FString& Parameters)
{
	TArray<FString> Problems;
	const FDreamCityKitImportRules Rules = DreamCity::Dck::ParseImportRules(TEXT("[Points]\nSeat = Bench|Stool\nLean = Rail\nUse = Vending\n"), Problems);
	TestTrue(TEXT("the rules read, nothing wrong with them"), Problems.IsEmpty());
	if (!TestEqual(TEXT("three kinds a name makes a piece"), Rules.Points.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("in order"), Rules.Points[1].Name, FString(TEXT("Lean")));

	// A bench 180 cm long whose seat is 46 cm up, a stool, a rail and a machine; and a wall, of no kind.
	const TArray<FString> Meshes = { TEXT("/Game/Props/SM_Bench_01"), TEXT("/Game/Props/SM_Stool"), TEXT("/Game/Props/SM_Rail"), TEXT("/Game/Props/SM_Vending"),
		TEXT("/Game/Props/SM_Wall") };
	TArray<FDreamCityKitImportShape> Shapes;
	Shapes.Add({ FVector(180.0, 80.0, 70.0), 46.0 });
	Shapes.Add({ FVector(40.0, 60.0, 40.0), 0.0 });
	Shapes.Add({ FVector(200.0, 90.0, 10.0), 0.0 });
	Shapes.Add({ FVector(77.0, 183.0, 100.0), 0.0 });
	Shapes.Add({ FVector(300.0, 300.0, 20.0), 0.0 });
	const FString Text = DreamCity::Dck::WriteImportedKit(TEXT("@game/kits/Props"), Meshes, TEXT("/Game/Props"), Rules, {}, TEXT("\n"), Shapes);
	TestTrue(TEXT("each guess said above its slot"), Text.Contains(TEXT("point Seat by Bench|Stool")) && Text.Contains(TEXT("point Lean by Rail")) && Text.Contains(TEXT("point Use by Vending")));
	// Compiled as the import compiles it before it writes it: with the meshes' boxes as the shapes say.
	struct FBoxes final : IDreamCityDckMeshes
	{
		TArray<FVector> Sizes;
		TArray<FString> Paths;
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const int32 Index = Paths.IndexOfByKey(Path);
			if (Index != INDEX_NONE)
			{
				// Modelled with X along, Z up and Y across, as the import's default axes take a mesh.
				OutBounds = FBox(FVector::ZeroVector, FVector(Sizes[Index].X, Sizes[Index].Z, Sizes[Index].Y));
			}
			return Index != INDEX_NONE;
		}
	} Boxes;
	Boxes.Paths = Meshes;
	for (const FDreamCityKitImportShape& Shape : Shapes)
	{
		Boxes.Sizes.Add(Shape.Size);
	}
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Text, &Boxes);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@game/kits/Props"));
	if (!TestFalse(TEXT("the kit written compiles"), Result.HasErrors()) || !TestNotNull(TEXT("the kit"), Kit))
	{
		AddInfo(Text);
		return false;
	}
	const auto PointsOf = [Kit](const TCHAR* Slot) -> const TArray<FDreamCityKitPoint>&
	{
		return Kit->Slots[Kit->FindSlot(FName(Slot))].Interaction.Points;
	};
	const TArray<FDreamCityKitPoint>& Bench = PointsOf(TEXT("Bench"));
	if (TestEqual(TEXT("the bench sat on"), Bench.Num(), 1))
	{
		TestTrue(TEXT("a seat on its seat, 46 cm up, at its middle"), Bench[0].Kind == DreamCity::Interaction::Seat && Bench[0].At.Equals(FVector(90.0, 46.0, 35.0)));
		TestTrue(TEXT("every 60 cm along it, long as it is"), Bench[0].Every == 60.0 && Bench[0].Along == FVector::XAxisVector);
	}
	const TArray<FDreamCityKitPoint>& Stool = PointsOf(TEXT("Stool"));
	TestTrue(TEXT("a stool short of a row: one seat, just over half its height up"), Stool.Num() == 1 && Stool[0].Every == 0.0 && FMath::IsNearlyEqual(Stool[0].At.Y, 33.0));
	const TArray<FDreamCityKitPoint>& Rail = PointsOf(TEXT("Rail"));
	TestTrue(TEXT("a rail leant on along its top, every 70 cm"), Rail.Num() == 1 && Rail[0].Kind == DreamCity::Interaction::Lean && Rail[0].At.Y == 90.0 && Rail[0].Every == 70.0);
	const TArray<FDreamCityKitPoint>& Vending = PointsOf(TEXT("Vending"));
	TestTrue(TEXT("a machine used from 40 cm in front of it, facing it"), Vending.Num() == 1 && Vending[0].Kind == DreamCity::Interaction::Use
		&& Vending[0].At.Equals(FVector(38.5, 0.0, 140.0)) && Vending[0].Facing.Equals(FVector(0.0, 0.0, -1.0)));
	TestTrue(TEXT("a wall of no kind, only seen"), PointsOf(TEXT("Wall")).IsEmpty());
	TestTrue(TEXT("no box, no point guessed"), DreamCity::Dck::GuessPoint(TEXT("Seat"), FDreamCityKitImportShape()).IsEmpty());
	return true;
}

#endif
