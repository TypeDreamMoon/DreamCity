// Copyright DreamMoon. All Rights Reserved.

// The kit editor's fit preview: a fit string of a kit's slots goes through the grammar's fitter, each slot measured
// along the face and a category by its first slot, and what cannot be fitted says why. Its pieces are placed in the
// face as the grammar's terminals place them, to the transform.

#include "DreamCityDcgCompiler.h"
#include "DreamCityKitFit.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKitFitTests
{
	/** Posts 12 cm along the face, lattices 91 cm, and a category drawing lattices or 60 cm panels. */
	FDreamCityKit FenceKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@studio/kits/Fence");
		Kit.AddSlot(TEXT("Post"), FVector(12, 280, 12));
		Kit.AddSlot(TEXT("Lattice"), FVector(91, 280, 3));
		Kit.AddSlot(TEXT("Panel"), FVector(60, 280, 3));
		FDreamCityKitCategory& Infill = Kit.Categories.AddDefaulted_GetRef();
		Infill.Name = TEXT("Infill");
		Infill.Slots = { TEXT("Lattice"), TEXT("Panel") };
		Infill.Weights = { 2.0, 1.0 };
		return Kit;
	}

	FString RowOf(const FDreamCityKitFit& Fit)
	{
		TArray<FString> Names;
		for (const FDreamCityFitPiece& Piece : Fit.Result.Pieces)
		{
			Names.Add(Fit.Pattern.Symbols[Piece.Symbol].ToString());
		}
		return FString::Join(Names, TEXT(" "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitFitTest, "DreamCity.Grammar.Dck.FitPreviewFitsTheKitsSlots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitFitTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityKitFitTests;
	using DreamCity::Dck::FitKit;
	const FDreamCityKit Kit = FenceKit();

	// 12 + 3 x 91 + 12 = 297 cm of 300: three lattices, 3 cm left over.
	const FDreamCityKitFit Fixed = FitKit(Kit, TEXT("[Post][Lattice]+[Post]"), 300, EDreamCityFitMode::Start);
	TestTrue(TEXT("fitted"), Fixed.Error.IsEmpty());
	TestEqual(TEXT("posts around three lattices"), RowOf(Fixed), FString(TEXT("Post Lattice Lattice Lattice Post")));
	TestTrue(TEXT("3 cm unfilled"), Fixed.Result.Status == EDreamCityFitStatus::Gap && FMath::IsNearlyEqual(Fixed.Result.Leftover, 3.0, 1e-6));
	TestTrue(TEXT("each slot at its size along the face"), Fixed.Sizes == TArray<double>{ 12.0, 91.0 });

	// A scalable lattice takes up the rest.
	const FDreamCityKitFit Scaled = FitKit(Kit, TEXT("[Post][Lattice]+[Post]"), 300, EDreamCityFitMode::Start, { FName(TEXT("Lattice")) });
	TestTrue(TEXT("filled"), Scaled.Result.Status == EDreamCityFitStatus::Filled && Scaled.Result.Pieces.Num() == 5);
	TestTrue(TEXT("lattices stretched to fill"), Scaled.Result.Pieces.Num() == 5 && FMath::IsNearlyEqual(Scaled.Result.Pieces[1].Scale, 276.0 / 273.0, 1e-9)
		&& FMath::IsNearlyEqual(Scaled.Result.Pieces[0].Scale, 1.0, 1e-9));

	// A category is measured by its first slot.
	const FDreamCityKitFit Category = FitKit(Kit, TEXT("[Post][Infill]+[Post]"), 300, EDreamCityFitMode::Start);
	TestTrue(TEXT("a category fits as its first slot"), Category.Error.IsEmpty() && Category.Result.Pieces.Num() == 5 && Category.Sizes == TArray<double>{ 12.0, 91.0 });

	// Too short, a name the kit does not have, a string that does not parse.
	const FDreamCityKitFit Short = FitKit(Kit, TEXT("[Post][Lattice]+[Post]"), 100, EDreamCityFitMode::Center);
	TestTrue(TEXT("too short for what is required"), Short.Result.Status == EDreamCityFitStatus::TooShort && FMath::IsNearlyEqual(Short.Result.Required, 115.0, 1e-6));
	const FDreamCityKitFit Unknown = FitKit(Kit, TEXT("[Post][Gate]"), 300, EDreamCityFitMode::Center);
	TestTrue(TEXT("an unknown slot is named"), Unknown.Error.Contains(TEXT("Gate")) && Unknown.Result.Pieces.IsEmpty());
	const FDreamCityKitFit Broken = FitKit(Kit, TEXT("[Post"), 300, EDreamCityFitMode::Center);
	TestFalse(TEXT("a string that does not parse says so"), Broken.Error.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitRowTest, "DreamCity.Grammar.Dck.FitPreviewPlacesThePiecesInTheirCells",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitRowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityKitFitTests;
	using namespace DreamCity::Dck;
	FDreamCityKit Kit = FenceKit();
	// Posts stand on the foot of their centre line; lattices are lower than the posts.
	Kit.Slots[0].Pivot = FVector(6, 0, 6);
	Kit.Slots[1].Size.Y = 240;

	// 12 + 3 x 92 + 12: the lattices stretched to their cells, along the face and up it, the posts at their own size.
	const FDreamCityKitFit Fitted = FitKit(Kit, TEXT("[Post][Lattice]+[Post]"), 300, EDreamCityFitMode::Start, { FName(TEXT("Lattice")) });
	const FDreamCityKitRow Row = PlaceKitRow(Kit, Fitted);
	TestEqual(TEXT("as tall as the tallest piece"), Row.Height, 280.0);
	if (!TestEqual(TEXT("a placement per piece"), Row.Pieces.Num(), 5))
	{
		return false;
	}
	TestTrue(TEXT("the first post's origin at its foot's middle"), Row.Pieces[0].Transform.GetTranslation().Equals(FVector(6, 0, 6), 1e-9)
		&& Row.Pieces[0].Transform.GetScale3D().Equals(FVector::OneVector, 1e-9));
	TestTrue(TEXT("a lattice where its cell starts, stretched to it"), Row.Pieces[1].Transform.GetTranslation().Equals(FVector(12, 0, 0), 1e-9)
		&& Row.Pieces[1].Transform.GetScale3D().Equals(FVector(92.0 / 91.0, 280.0 / 240.0, 1.0), 1e-9));
	TestTrue(TEXT("the last post at the end"), Row.Pieces[4].Transform.GetTranslation().Equals(FVector(294, 0, 6), 1e-9));
	TestTrue(TEXT("each piece names its slot and mesh"), Row.Pieces[1].Slot == FName(TEXT("Lattice")) && Row.Pieces[1].Asset == Kit.Slots[1].Mesh);
	const FDreamCityKitRow Taller = PlaceKitRow(Kit, Fitted, 300.0, EDreamCityMeshFit::Stretch);
	TestTrue(TEXT("a face taller than the pieces stretches them all"), Taller.Height == 300.0 && Taller.Pieces.Num() == 5
		&& FMath::IsNearlyEqual(Taller.Pieces[0].Transform.GetScale3D().Y, 300.0 / 280.0, 1e-9));

	// A category draws a slot per piece, the same for the same seed.
	const FDreamCityKitFit Infill = FitKit(Kit, TEXT("[Post][Infill]+[Post]"), 300, EDreamCityFitMode::Start);
	TSet<FName> Drawn;
	for (uint64 Seed = 0; Seed < 16; ++Seed)
	{
		const FDreamCityKitRow Once = PlaceKitRow(Kit, Infill, 0, EDreamCityMeshFit::Stretch, Seed);
		const FDreamCityKitRow Again = PlaceKitRow(Kit, Infill, 0, EDreamCityMeshFit::Stretch, Seed);
		for (int32 Index = 0; Index < Once.Pieces.Num(); ++Index)
		{
			TestTrue(TEXT("the same seed draws the same"), Again.Pieces.IsValidIndex(Index) && Once.Pieces[Index].Slot == Again.Pieces[Index].Slot);
			Drawn.Add(Once.Pieces[Index].Slot);
		}
	}
	TestTrue(TEXT("lattices and panels are drawn"), Drawn.Contains(TEXT("Lattice")) && Drawn.Contains(TEXT("Panel")));

	// Piece for piece what the grammar places on a front face 300 cm wide and 280 cm tall, whose X runs along +X, Y up
	// and Z out of it, towards -Y.
	const FQuat Face(FMatrix(FVector::XAxisVector, FVector::ZAxisVector, -FVector::YAxisVector, FVector::ZeroVector));
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Fence"), FVector2D::ZeroVector, 0, 300, 600, 280);
	const TCHAR* const Fits[] = { TEXT("Stretch"), TEXT("None"), TEXT("Center") };
	const EDreamCityMeshFit MeshFits[] = { EDreamCityMeshFit::Stretch, EDreamCityMeshFit::None, EDreamCityMeshFit::Center };
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(Fits); ++Case)
	{
		const FString Source = FString::Printf(TEXT(
			"grammar Fence(Kit = \"@studio/kits/Fence\")\n"
			"{\n"
			"    Lot  -> extrude(280cm) Mass\n"
			"    Mass -> comp(Faces) { Front: Face }\n"
			"    Face -> split(X, Fit = Start) \"[Post][Lattice]+[Post]\"\n"
			"    Post(Size = auto) -> mesh(Kit.Post, Fit = %s)\n"
			"    Lattice(Size = auto, Scalable) -> mesh(Kit.Lattice, Fit = %s)\n"
			"}\n"), Fits[Case], Fits[Case]);
		FDreamCityGrammarIR Grammar;
		if (!DreamCityTests::Grammar::CompileGrammar(*this, Source, TEXT("Fence"), Grammar, &Kit))
		{
			return false;
		}
		const FDreamCityGrammarOutput Grown = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
		const FDreamCityKitRow Previewed = PlaceKitRow(Kit, Fitted, 280.0, MeshFits[Case]);
		if (!TestEqual(FString::Printf(TEXT("%s: as many pieces"), Fits[Case]), Previewed.Pieces.Num(), Grown.Instances.Num()))
		{
			continue;
		}
		for (int32 Index = 0; Index < Grown.Instances.Num(); ++Index)
		{
			const FTransform& Placed = Previewed.Pieces[Index].Transform;
			const FTransform InWorld(Face, Face.RotateVector(Placed.GetTranslation()), Placed.GetScale3D());
			const FTransform& Want = Grown.Instances[Index].Transform;
			TestTrue(FString::Printf(TEXT("%s: piece %d where the grammar puts it"), Fits[Case], Index),
				Previewed.Pieces[Index].Slot == Grown.Instances[Index].Slot && InWorld.GetTranslation().Equals(Want.GetTranslation(), 1e-6)
				&& InWorld.GetScale3D().Equals(Want.GetScale3D(), 1e-9) && InWorld.GetRotation().Equals(Want.GetRotation(), 1e-9));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
