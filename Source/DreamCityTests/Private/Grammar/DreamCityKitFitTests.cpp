// Copyright DreamMoon. All Rights Reserved.

// The kit editor's fit preview: a fit string of a kit's slots goes through the grammar's fitter, each slot measured
// along the face and a category by its first slot, and what cannot be fitted says why.

#include "DreamCityKitFit.h"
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

#endif // WITH_DEV_AUTOMATION_TESTS
