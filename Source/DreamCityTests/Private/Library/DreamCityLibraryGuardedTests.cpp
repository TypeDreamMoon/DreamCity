// Copyright DreamMoon. All Rights Reserved.

// The library's Guarded profile over a street whose fields say how busy and how littered it is and where it is open: more
// crowd stands more bins and more litter lies, each where it stood with less -- nothing moved -- and the rail along the kerb
// stops at a post either side of where it is open; settled by the library's EastAsia, nothing else stands there.

#include "DreamCityPaint.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryGuardedTests
{
	using namespace DreamCityTests;

	/** A street along X, its class's crowd and litter as given, guarded by the library's profile, settled by the table Settle
	 *  names, none for none. */
	FFileTable Files(const double Crowd, const double Litter, const TCHAR* Settle = TEXT(""))
	{
		FFileTable Table;
		const FString Library = FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("DreamCity"))->GetBaseDir(), TEXT("Library"));
		FString Text;
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(Library, TEXT("grammars/Streets.dcg")));
		Table.Texts.Add(TEXT("Lib/grammars/Streets.dcg"), Text);
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(Library, TEXT("kits/Street.dck")));
		Table.Texts.Add(TEXT("Lib/kits/Street.dck"), Text);
		Table.Texts.Add(TEXT("Cities/Guarded.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city Guarded(Seed = 6)
{
    %s
    field Opening = amount();
    field Crowd = amount();
    field Litter = amount();
    Boundary = rect(Size = (400m, 100m), Center = (0m, 0m));
    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Collector);
        class Collector { Width = 10m; Sidewalk = 5m; Profile = Guarded; Crowd = %.2f; Litter = %.2f; }
    }
    district All { Fill = none; }
}
)DCT"), Settle, Crowd, Litter));
		return Table;
	}

	/** Where the pieces of a slot stand, to the centimetre. */
	TSet<FIntVector> Where(const FDreamCityBuiltCity& Built, const FName Slot)
	{
		TSet<FIntVector> Places;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
			{
				if (Piece.Slot == Slot)
				{
					const FVector At = Piece.Transform.GetLocation();
					Places.Add(FIntVector(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), FMath::RoundToInt32(At.Z)));
				}
			}
		}
		return Places;
	}

	bool Build(FAutomationTestBase& Test, const FFileTable& Table, FDreamCityBuiltCity& Out, const FDreamCityPaint* Paint = nullptr)
	{
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Guarded.dct"), SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity != EDreamCityDiagnosticSeverity::Info)
			{
				Test.AddInfo(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			Test.AddError(TEXT("the street does not compile"));
			return false;
		}
		if (Paint)
		{
			City.Definition.Paint = *Paint;
		}
		Out = DreamCity::Project::BuildCity(City);
		return true;
	}
}

using namespace DreamCityLibraryGuardedTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryGuardedTest, "DreamCity.Library.Guarded.MoreCrowdAddsBinsAndMovesNoneAndTheRailStopsAtItsOpenings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryGuardedTest::RunTest(const FString& Parameters)
{
	FDreamCityBuiltCity Quiet;
	FDreamCityBuiltCity Busy;
	if (!Build(*this, Files(0.25, 0.2), Quiet) || !Build(*this, Files(0.75, 0.7), Busy))
	{
		return false;
	}
	const TSet<FIntVector> FewBins = Where(Quiet, TEXT("Bin"));
	const TSet<FIntVector> ManyBins = Where(Busy, TEXT("Bin"));
	const TSet<FIntVector> LittleLitter = Where(Quiet, TEXT("Litter"));
	const TSet<FIntVector> MuchLitter = Where(Busy, TEXT("Litter"));
	TestTrue(FString::Printf(TEXT("a busier street, more bins (%d, then %d)"), FewBins.Num(), ManyBins.Num()), FewBins.Num() > 0 && ManyBins.Num() > FewBins.Num());
	TestTrue(TEXT("each where it stood"), ManyBins.Includes(FewBins));
	TestTrue(FString::Printf(TEXT("more litter (%d, then %d)"), LittleLitter.Num(), MuchLitter.Num()), LittleLitter.Num() > 0 && MuchLitter.Num() > LittleLitter.Num());
	TestTrue(TEXT("each where it lay"), MuchLitter.Includes(LittleLitter));

	// Opened by hand from 40 m to 60 m along the street, on both sides: no rail there, a post either side of it.
	FDreamCityPaint Paint;
	Paint.CellSize = 100.0;
	FDreamCityPaintLayer& Opening = Paint.Layers.AddDefaulted_GetRef();
	Opening.Name = TEXT("Opening");
	Opening.Kind = EDreamCityPaintKind::Amount;
	for (int32 X = 40; X < 60; ++X)
	{
		for (int32 Y = -12; Y < 12; ++Y)
		{
			Opening.Cells.Add(FIntPoint(X, Y), 255);
		}
	}
	FDreamCityBuiltCity Opened;
	if (!Build(*this, Files(0.25, 0.2, TEXT("Settle = EastAsia;")), Opened, &Paint))
	{
		return false;
	}
	int32 InTheOpening = 0;
	for (const TSet<FIntVector>& Places : { Where(Opened, TEXT("Rail")), Where(Opened, TEXT("RailPost")) })
	{
		for (const FIntVector& At : Places)
		{
			InTheOpening += At.X > 4060 && At.X < 5940 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no rail in the opening"), InTheOpening, 0);
	int32 Ends = 0;
	for (const FIntVector& At : Where(Opened, TEXT("RailPost")))
	{
		Ends += (At.X > 3880 && At.X <= 4060) || (At.X >= 5940 && At.X < 6120) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("a post a metre or less from each end of it, each side (%d)"), Ends), Ends >= 4);
	int32 Standing = 0;
	for (const FName Slot : { FName(TEXT("Lamp")), FName(TEXT("Bin")) })
	{
		for (const FIntVector& At : Where(Opened, Slot))
		{
			Standing += At.X > 4000 && At.X < 6000 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no lamp and no bin in it"), Standing, 0);
	TestTrue(TEXT("rails elsewhere"), Where(Opened, TEXT("Rail")).Num() > 50);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
