// Copyright DreamMoon. All Rights Reserved.

// A grammar written with Size = auto is written against a kit's slots, not their sizes: the same text grown with a kit
// whose modules are wider fits fewer of them to each face, at about their own size, and says nothing new.

#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKitSwapTests
{
	using namespace DreamCityTests::Grammar;

	/** The tower kit with every slot 30% wider along the face. */
	FDreamCityKit WiderKit()
	{
		FDreamCityKit Kit = NyKit();
		for (FDreamCityKitSlot& Slot : Kit.Slots)
		{
			Slot.Size.X *= 1.3;
			Slot.Pivot.X *= 1.3;
		}
		return Kit;
	}

	/** Pieces along a face, the roof's tiles left out: they are cut, not fitted. */
	TArray<const FDreamCityGrammarInstance*> FacadePieces(const FDreamCityGrammarOutput& Output)
	{
		TArray<const FDreamCityGrammarInstance*> Pieces;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			if (Instance.Slot != TEXT("RoofDeck"))
			{
				Pieces.Add(&Instance);
			}
		}
		return Pieces;
	}

	TSet<FString> CodesOf(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TSet<FString> Codes;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			Codes.Add(Diagnostic.Code);
		}
		return Codes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitSwapTest, "DreamCity.Grammar.Kit.AKitOfOtherModuleSizesNeedsNoGrammarChange",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitSwapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityKitSwapTests;
	using namespace DreamCityTests::Grammar;
	FString Source;
	if (!LoadSource(*this, TEXT("NY_Tower.dcg"), Source))
	{
		return false;
	}
	const FDreamCityKit Kit = NyKit();
	const FDreamCityKit Wider = WiderKit();
	FDreamCityGrammarIR Grammar;
	FDreamCityGrammarIR WiderGrammar;
	if (!CompileGrammar(*this, Source, TEXT("NY_Tower"), Grammar, &Kit) || !CompileGrammar(*this, Source, TEXT("NY_Tower"), WiderGrammar, &Wider))
	{
		return false;
	}

	for (const FNamedLot& Named : NyLots())
	{
		const FDreamCityGrammarOutput Narrow = ExpandForTest(Named.Lot, Grammar, Kit);
		const FDreamCityGrammarOutput Wide = ExpandForTest(Named.Lot, WiderGrammar, Wider);
		const TArray<const FDreamCityGrammarInstance*> NarrowPieces = FacadePieces(Narrow);
		const TArray<const FDreamCityGrammarInstance*> WidePieces = FacadePieces(Wide);
		AddInfo(FString::Printf(TEXT("%s: %d pieces with the kit, %d with it 30%% wider"), *Named.Name, NarrowPieces.Num(), WidePieces.Num()));

		TestTrue(FString::Printf(TEXT("%s: the wider kit fills the faces with fewer pieces"), *Named.Name), !WidePieces.IsEmpty() && WidePieces.Num() < NarrowPieces.Num());
		const TSet<FString> Before = CodesOf(Narrow.Diagnostics);
		for (const FString& Code : CodesOf(Wide.Diagnostics))
		{
			TestTrue(FString::Printf(TEXT("%s: nothing new is said (%s)"), *Named.Name, *Code), Before.Contains(Code));
		}

		// Each piece at about its own width: the faces take whole modules, not modules pulled out of shape.
		double Least = TNumericLimits<double>::Max();
		double Most = 0;
		for (const FDreamCityGrammarInstance* Piece : WidePieces)
		{
			const double Stretch = FMath::Abs(Piece->Transform.GetScale3D().X);
			Least = FMath::Min(Least, Stretch);
			Most = FMath::Max(Most, Stretch);
		}
		AddInfo(FString::Printf(TEXT("%s: the wider pieces are stretched %.2f to %.2f along their faces"), *Named.Name, Least, Most));
		TestTrue(FString::Printf(TEXT("%s: no piece is stretched past half again or squeezed below two thirds (%.2f to %.2f)"), *Named.Name, Least, Most),
			Least > 0.66 && Most < 1.5);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
