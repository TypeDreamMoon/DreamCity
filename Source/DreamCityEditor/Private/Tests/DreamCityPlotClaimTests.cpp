// Copyright DreamMoon. All Rights Reserved.

// Claiming a lot the city generated for a building made by hand: the claim is kept in the city's overrides with a plot on the
// lot; the plot follows the lot when the city is made again and says when the lot is gone; deleting the plot, or the command to
// unclaim, gives the lot back; and one undo takes the claim and the plot away, and the building returns -- the first claim of
// a city too, which gave it its overrides.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityPlotActor.h"
#include "DreamCityPlotClaims.h"
#include "DreamCityStationHandles.h"
#include "Components/SplineComponent.h"
#include "DreamCityProject.h"
#include "DreamCityReevaluation.h"
#include "DreamCityLevelSplines.h"
#include "DreamCitySmallRoads.h"
#include "DreamCitySplineActor.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlotClaimTests
{
	/** Text sources by file name. */
	class FTable final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			const FString* Found = Texts.Find(File);
			if (Found)
			{
				OutText = *Found;
			}
			return Found != nullptr;
		}
	};

	/** A town 200 m by 150 m with a main road and a grid of local roads, every lot built with a box. */
	const TCHAR* const TownText = TEXT(R"DCT(city Town(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
        GRAMMAR
    }
}
)DCT");

	const TCHAR* const BoxText = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");

	const TCHAR* const KitText = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
}
)DCK");

	/** The town built with the Box grammar, from a table. */
	FDreamCityCompiledCity CompileBoxTown(FTable& Files)
	{
		Files.Texts.Add(TEXT("Cities/Town.dct"), FString(TEXT("import \"@dreamcity/grammars/Box.dcg\";\n")) + FString(TownText).Replace(TEXT("GRAMMAR"), TEXT("Grammar = Box;")));
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), BoxText);
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), KitText);
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
		return DreamCity::Project::CompileCity(TEXT("Cities/Town.dct"), Sources);
	}

	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Sum += Ring[Index].X * Ring[(Index + 1) % Ring.Num()].Y - Ring[(Index + 1) % Ring.Num()].X * Ring[Index].Y;
		}
		return FMath::Abs(Sum) * 0.5;
	}

	FVector2D RingMiddle(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Sum / FMath::Max(Ring.Num(), 1);
	}

	int32 Plots(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<ADreamCityPlotActor> It(&World); It; ++It)
		{
			++Count;
		}
		return Count;
	}

	/** Whether the plot's footprint is the lot's polygon, by area and middle. */
	bool Stands(const ADreamCityPlotActor& Plot, const FDreamCityLot& Lot)
	{
		double BaseZ = 0;
		const TArray<FVector2D> Ring = Plot.GetFootprint(BaseZ);
		return Ring.Num() == Lot.Polygon.Num() && FMath::IsNearlyEqual(RingArea(Ring), RingArea(Lot.Polygon), 1.0)
			&& FVector2D::Distance(RingMiddle(Ring), RingMiddle(Lot.Polygon)) < 1.0 && FMath::IsNearlyEqual(BaseZ, Lot.BaseZ, 0.01);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotClaimUndoTest, "DreamCity.Editor.Plots.AClaimedLotGrowsNothingAndOneUndoBringsTheBuildingBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotClaimUndoTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	const bool bInstalled = DreamCityEditor::RegisterPlotClaims();
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([](ADreamCityActor&) {});
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		// The transactions hold the fixture's objects; let them go before the world does.
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity plot claim test")));
		World->DestroyWorld(false);
		if (bInstalled)
		{
			DreamCityEditor::UnregisterPlotClaims();
		}
	};

	FTable Files;
	const FDreamCityCompiledCity City = CompileBoxTown(Files);
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Data, [](const FString&) { return false; });
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Data;
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);

	int32 Chosen = INDEX_NONE;
	for (int32 Index = 0; Index < Plain.Buildings.Num() && Chosen == INDEX_NONE; ++Index)
	{
		Chosen = Plain.Buildings[Index].Instances.IsEmpty() ? INDEX_NONE : Index;
	}
	if (!TestTrue(TEXT("a lot with a building"), Chosen != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Was = Plain.Layout.Lots[Chosen];

	// The lot is found under a click on its building, or beside it.
	TestEqual(TEXT("a point inside the lot finds it"), DreamCityEditor::LotAt(*Data, RingMiddle(Was.Polygon)), Was.Id);
	TestFalse(TEXT("a point far from every lot finds none"), DreamCityEditor::LotAt(*Data, FVector2D(-90000, -90000)).IsValid());
	TestTrue(TEXT("and the lot can be claimed"), DreamCityEditor::CanClaim(*Town, Was.Id));

	ADreamCityPlotActor* Plot = DreamCityEditor::ClaimLot(*Town, Was.Id);
	if (!TestNotNull(TEXT("claiming gives a plot"), Plot))
	{
		return false;
	}
	TestTrue(TEXT("the plot stands for the lot, in the city's level"), Plot->IsClaimed() && Plot->ClaimedLot == Was.Id && Plot->GetLevel() == Town->GetLevel() && Plot->Serves(Town));
	const FDreamCityLotOverride* Claim = Town->Overrides->FindLot(Was.Id);
	TestTrue(TEXT("the claim is in the city's overrides"), Claim && Claim->bClaimed);
	TestTrue(TEXT("the plot is the lot's outline"), Stands(*Plot, Was));
	TestFalse(TEXT("a claimed lot cannot be claimed again"), DreamCityEditor::CanClaim(*Town, Was.Id));
	TestNull(TEXT("and claiming it again gives nothing"), DreamCityEditor::ClaimLot(*Town, Was.Id));
	TestEqual(TEXT("there is one plot"), Plots(*World), 1);

	// The city made again: the lot is where it was and grows nothing, and the plot says it is claimed.
	const FDreamCityBuiltCity Claimed = DreamCity::Project::BuildCity(City, nullptr, nullptr, Town->Overrides);
	DreamCity::Project::Bake(City, Claimed, *Data, [](const FString&) { return false; }, Town->Overrides);
	const int32 Kept = Claimed.Layout.FindLot(Was.Id);
	TestTrue(TEXT("the lot keeps its place and grows nothing"), Kept != INDEX_NONE && Claimed.Layout.Lots[Kept].Polygon == Was.Polygon && Claimed.Buildings[Kept].Instances.IsEmpty());
	Plot->FollowLot(*Data);
	TestTrue(TEXT("the plot follows it, claimed"), Plot->LotState == EDreamCityLotState::Claimed && Stands(*Plot, Claimed.Layout.Lots[Kept]));
	TestTrue(TEXT("its label says so"), Plot->GetCaption().Contains(TEXT("claimed lot")));

	// One undo takes the claim and the plot away, and the city grows the building again.
	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestTrue(TEXT("undone, the lot is not claimed"), !Town->Overrides->FindLot(Was.Id) || !Town->Overrides->FindLot(Was.Id)->bClaimed);
	TestEqual(TEXT("and the plot is gone"), Plots(*World), 0);
	const FDreamCityBuiltCity Restored = DreamCity::Project::BuildCity(City, nullptr, nullptr, Town->Overrides);
	const int32 Back = Restored.Layout.FindLot(Was.Id);
	TestTrue(TEXT("the building is back, as it was"), Back != INDEX_NONE && Restored.Buildings[Back].Instances.Num() == Plain.Buildings[Chosen].Instances.Num());

	// Redone, it is claimed again.
	GEngine->Exec(World, TEXT("TRANSACTION REDO"));
	TestTrue(TEXT("redone, the claim is back"), Town->Overrides->FindLot(Was.Id) && Town->Overrides->FindLot(Was.Id)->bClaimed);
	TestEqual(TEXT("with its plot"), Plots(*World), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotFirstClaimUndoTest, "DreamCity.Editor.Plots.UndoingTheClaimThatGaveACityItsOverridesMakesTheCityAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotFirstClaimUndoTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	const bool bInstalled = DreamCityEditor::RegisterPlotClaims();
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	TArray<ADreamCityActor*> Remade;
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([&Remade](ADreamCityActor& Made) { Remade.Add(&Made); });
	// The city's asset in an unsaved package of its own: the overrides the claim makes go beside it.
	UPackage* Package = CreatePackage(*(TEXT("/Temp/DreamCityTests/FirstClaim_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
	UDreamCityOverrides* Made = nullptr;
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity plot claim test")));
		World->DestroyWorld(false);
		if (Made)
		{
			FAssetRegistryModule::AssetDeleted(Made);
			Made->ClearFlags(RF_Public | RF_Standalone);
			Made->GetPackage()->SetDirtyFlag(false);
		}
		Package->SetDirtyFlag(false);
		if (bInstalled)
		{
			DreamCityEditor::UnregisterPlotClaims();
		}
	};

	FTable Files;
	const FDreamCityCompiledCity City = CompileBoxTown(Files);
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(Package, TEXT("Town"));
	DreamCity::Project::Bake(City, Plain, *Data, [](const FString&) { return false; });
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Data;
	TestNull(TEXT("a city with nothing changed by hand has no overrides"), Town->Overrides.Get());

	// The first claim gives the city its overrides, and the city is made again with them.
	ADreamCityPlotActor* Plot = DreamCityEditor::ClaimLot(*Town, Plain.Layout.Lots[0].Id);
	Made = Town->Overrides;
	if (!TestTrue(TEXT("the claim is in overrides made for the city"), Plot && Made && Made->FindLot(Plain.Layout.Lots[0].Id) && Made->FindLot(Plain.Layout.Lots[0].Id)->bClaimed))
	{
		return false;
	}
	Remade.Reset();
	DreamCity::Reevaluation::Flush();
	TestTrue(TEXT("claimed, the city is made again"), Remade.Contains(Town));

	// Undone, the city has no overrides again -- and so nothing to say of the claim -- and is made again without them.
	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestNull(TEXT("undone, the city has no overrides"), Town->Overrides.Get());
	TestEqual(TEXT("and the plot is gone"), Plots(*World), 0);
	Remade.Reset();
	DreamCity::Reevaluation::Flush();
	TestTrue(TEXT("and the city is made again, the building back"), Remade.Contains(Town));

	// Redone, the overrides and the claim are back, and so is what the city is made with.
	GEngine->Exec(World, TEXT("TRANSACTION REDO"));
	TestTrue(TEXT("redone, the city has its overrides with the claim"), Town->Overrides == Made && Made->FindLot(Plain.Layout.Lots[0].Id) && Made->FindLot(Plain.Layout.Lots[0].Id)->bClaimed);
	Remade.Reset();
	DreamCity::Reevaluation::Flush();
	TestTrue(TEXT("and the city is made again with them"), Remade.Contains(Town));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotClaimGiveBackTest, "DreamCity.Editor.Plots.DeletingAClaimedPlotOrUnclaimingItGivesTheLotBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotClaimGiveBackTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	const bool bInstalled = DreamCityEditor::RegisterPlotClaims();
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	int32 Remade = 0;
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([&Remade](ADreamCityActor&) { ++Remade; });
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity plot claim test")));
		World->DestroyWorld(false);
		if (bInstalled)
		{
			DreamCityEditor::UnregisterPlotClaims();
		}
	};

	FTable Files;
	const FDreamCityCompiledCity City = CompileBoxTown(Files);
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Data, [](const FString&) { return false; });
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Data;
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	const FDreamCityId First = Plain.Layout.Lots[0].Id;
	const FDreamCityId Second = Plain.Layout.Lots[1].Id;

	// A plot deleted gives its lot back, and a claim some other plot also makes is kept.
	ADreamCityPlotActor* Deleted = DreamCityEditor::ClaimLot(*Town, First);
	ADreamCityPlotActor* Unclaimed = DreamCityEditor::ClaimLot(*Town, Second);
	if (!TestTrue(TEXT("two lots are claimed"), Deleted && Unclaimed && Town->Overrides->Lots.Num() == 2))
	{
		return false;
	}
	DreamCity::Reevaluation::Flush();
	Remade = 0;
	World->EditorDestroyActor(Deleted, true);
	TestTrue(TEXT("deleting the plot clears the claim, and the override that held nothing else goes"), !Town->Overrides->FindLot(First) && Town->Overrides->FindLot(Second));
	TestEqual(TEXT("the city is made again for it, once"), DreamCity::Reevaluation::Flush(), 1);
	TestEqual(TEXT("by the handler"), Remade, 1);

	// The command removes the plot as well.
	TestTrue(TEXT("unclaiming a plot says it did"), DreamCityEditor::Unclaim(*Unclaimed));
	TestTrue(TEXT("the lot is given back"), Town->Overrides->Lots.IsEmpty());
	TestEqual(TEXT("and the plot is gone"), Plots(*World), 0);
	TestFalse(TEXT("a plot drawn has nothing to unclaim"), DreamCityEditor::Unclaim(*World->SpawnActor<ADreamCityPlotActor>()));

	// A claim with something else in its override leaves the rest.
	ADreamCityPlotActor* Mixed = DreamCityEditor::ClaimLot(*Town, First);
	Town->Overrides->FindOrAddLot(First).Values.Add(TEXT("height"), 1000.0);
	DreamCityEditor::Unclaim(*Mixed);
	const FDreamCityLotOverride* Left = Town->Overrides->FindLot(First);
	TestTrue(TEXT("what else hands decided about the lot stays"), Left && !Left->bClaimed && Left->Values.Contains(TEXT("height")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotClaimFollowTest, "DreamCity.Editor.Plots.AClaimedPlotFollowsItsLotWhenTheCityIsMadeAgainAndSaysWhenItIsGone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotClaimFollowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	const bool bInstalled = DreamCityEditor::RegisterPlotClaims();
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	// The city is made by the editor's own compile, from a file with no grammars: nothing here needs a kit.
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/PlotClaims") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		World->DestroyWorld(false);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		if (bInstalled)
		{
			DreamCityEditor::UnregisterPlotClaims();
		}
	};
	const FString File = Directory / TEXT("Town.dct");
	const auto Write = [&File](const FString& Text) { return FFileHelper::SaveStringToFile(Text, *File); };
	const FString Plain = FString(TownText).Replace(TEXT("GRAMMAR"), TEXT(""));
	if (!TestTrue(TEXT("wrote the city"), Write(Plain)))
	{
		return false;
	}
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->Source = File;
	Town->City = NewObject<UDreamCityData>(GetTransientPackage());
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	if (!TestTrue(TEXT("the town compiles"), DreamCityEditor::CompileActor(*Town, true)))
	{
		return false;
	}
	const UDreamCityData& Data = *Town->City;

	// The biggest lot that is first along its street keeps its identity when the lots are cut wider, and is bigger or smaller.
	int32 Chosen = INDEX_NONE;
	for (int32 Index = 0; Index < Data.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Data.Lots[Index];
		if (Lot.Ordinal == 0 && !Lot.bInner && Lot.District.IsValid() && (Chosen == INDEX_NONE || RingArea(Lot.Polygon) > RingArea(Data.Lots[Chosen].Polygon)))
		{
			Chosen = Index;
		}
	}
	if (!TestTrue(TEXT("a lot to claim"), Chosen != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityId Id = Data.Lots[Chosen].Id;
	const double AreaBefore = RingArea(Data.Lots[Chosen].Polygon);

	// Claimed, the city is made again at the end of the frame by the editor's own handler, and the plot follows.
	ADreamCityPlotActor* Plot = DreamCityEditor::ClaimLot(*Town, Id);
	if (!TestNotNull(TEXT("claimed"), Plot))
	{
		return false;
	}
	TestTrue(TEXT("the claim marks the city to be made again"), DreamCity::Reevaluation::NumDirty() >= 1);
	DreamCity::Reevaluation::Flush();
	{
		const int32 Found = Town->City->FindLot(Id);
		TestTrue(TEXT("the city made again has the lot claimed"), Found != INDEX_NONE && Town->City->Lots[Found].Values.FindRef(DreamCity::LotValues::Claimed) == 1.0);
		TestTrue(TEXT("and the plot is on it"), Found != INDEX_NONE && Plot->LotState == EDreamCityLotState::Claimed && Stands(*Plot, Town->City->Lots[Found]));
	}

	// The lots cut wider: the lot is still made, somewhere else in size, and the plot goes with it.
	Write(Plain.Replace(TEXT("Frontage = 10m .. 16m"), TEXT("Frontage = 14m .. 22m")));
	TestTrue(TEXT("the town compiles with wider lots"), DreamCityEditor::CompileActor(*Town, true));
	{
		const int32 Found = Town->City->FindLot(Id);
		if (TestTrue(TEXT("the lot is still made"), Found != INDEX_NONE))
		{
			const FDreamCityLot& Lot = Town->City->Lots[Found];
			AddInfo(FString::Printf(TEXT("the lot's area went from %.0f to %.0f m2"), AreaBefore / 1.0e4, RingArea(Lot.Polygon) / 1.0e4));
			TestTrue(TEXT("and the plot stands on it as it is now"), Plot->LotState == EDreamCityLotState::Claimed && Stands(*Plot, Lot));
			TestEqual(TEXT("still claimed, and nothing is said of it"), Lot.Values.FindRef(DreamCity::LotValues::Claimed), 1.0);
		}
	}

	// With no grid of streets the lot is not made: it is reported, and the plot says so where it was.
	Write(Plain.Replace(TEXT("Fill    = grid(Cell = (60m, 40m), Class = Road);"), TEXT("Fill    = none;")));
	const FTransform Where = Plot->GetActorTransform();
	TestTrue(TEXT("the town compiles without its grid"), DreamCityEditor::CompileActor(*Town, true));
	TestEqual(TEXT("the plot says its lot is gone"), Plot->LotState, EDreamCityLotState::Gone);
	TestTrue(TEXT("in its label"), Plot->GetCaption().Contains(TEXT("its lot is gone")));
	TestTrue(TEXT("and stays where its lot was"), Plot->GetActorTransform().Equals(Where, 0.01));
	const FDreamCityCompileRecord* Record = DreamCityEditor::LastCompile(*Town);
	const FDreamCityDiagnostic* Said = Record ? Record->Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DctCodes::ClaimedLotGone; }) : nullptr;
	TestTrue(TEXT("the compile reports the claim, by the lot"), Said && Said->Ids.Contains(Id));
	TestTrue(TEXT("the claim is kept for when the city makes the lot again"), Town->Overrides->FindLot(Id) && Town->Overrides->FindLot(Id)->bClaimed);

	// As it was, the lot is claimed again and the plot is back on it.
	Write(Plain);
	TestTrue(TEXT("the town compiles as it did"), DreamCityEditor::CompileActor(*Town, true));
	{
		const int32 Found = Town->City->FindLot(Id);
		TestTrue(TEXT("the plot is on its lot again"), Found != INDEX_NONE && Plot->LotState == EDreamCityLotState::Claimed && Stands(*Plot, Town->City->Lots[Found]));
	}

	// The claim cleared by hand in the overrides, the plot says the lot is not claimed any more.
	Town->Overrides->FindOrAddLot(Id).bClaimed = false;
	TestTrue(TEXT("the town compiles unclaimed"), DreamCityEditor::CompileActor(*Town, true));
	TestEqual(TEXT("the plot says its lot is not claimed any more"), Plot->LotState, EDreamCityLotState::Released);
	TestTrue(TEXT("in its label"), Plot->GetCaption().Contains(TEXT("not claimed any more")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotReshapeTest, "DreamCity.Editor.Plots.AReshapingPlotDrawsItsLotsOutline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotReshapeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("reshaping needs the editor"));
		return true;
	}
	const bool bInstalled = DreamCityEditor::RegisterPlotClaims();
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([](ADreamCityActor&) {});
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity plot reshape test")));
		World->DestroyWorld(false);
		if (bInstalled)
		{
			DreamCityEditor::UnregisterPlotClaims();
		}
	};

	FTable Files;
	const FDreamCityCompiledCity City = CompileBoxTown(Files);
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Data, [](const FString&) { return false; });
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Data;
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	int32 Chosen = INDEX_NONE;
	for (int32 Index = 0; Index < Plain.Buildings.Num() && Chosen == INDEX_NONE; ++Index)
	{
		Chosen = Plain.Buildings[Index].Instances.IsEmpty() ? INDEX_NONE : Index;
	}
	if (!TestTrue(TEXT("a lot with a building"), Chosen != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Was = Plain.Layout.Lots[Chosen];

	// A plot on the lot, its spline the lot's outline, kept in the overrides as the lot's outline.
	ADreamCityPlotActor* Plot = DreamCityEditor::ReshapeLot(*Town, Was.Id);
	if (!TestNotNull(TEXT("reshaping gives a plot"), Plot))
	{
		return false;
	}
	TestTrue(TEXT("reshaping its lot"), Plot->IsReshaping() && Plot->ClaimedLot == Was.Id && Plot->Shape == EDreamCityPlotShape::Spline);
	const FDreamCityLotOverride* Override = Town->Overrides->FindLot(Was.Id);
	TestTrue(TEXT("the lot's outline in the overrides, not claimed"), Override && Override->Outline == Was.Polygon && !Override->bClaimed);
	double BaseZ = 0;
	const TArray<FVector2D> Drawn = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("the plot drawn as the lot"), Drawn.Num() == Was.Polygon.Num() && FMath::IsNearlyEqual(RingArea(Drawn), RingArea(Was.Polygon), 1.0));

	// Its first corner dragged 2 m out: the lot's outline follows, and the city grows the lot on it.
	const FVector Corner = Plot->Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::World);
	const FVector2D Out = (FVector2D(Corner) - RingMiddle(Was.Polygon)).GetSafeNormal() * 200.0;
	Plot->Spline->SetLocationAtSplinePoint(0, Corner + FVector(Out, 0.0), ESplineCoordinateSpace::World, true);
	TestTrue(TEXT("drawn anew, the outline changes"), DreamCityEditor::ReshapeFromPlot(*Plot));
	Override = Town->Overrides->FindLot(Was.Id);
	const TArray<FVector2D> Now = Plot->GetFootprint(BaseZ);
	TestTrue(TEXT("to the plot's footprint"), Override && Override->Outline == Now && RingArea(Now) > RingArea(Was.Polygon) + 1e4);
	const FDreamCityBuiltCity Reshaped = DreamCity::Project::BuildCity(City, nullptr, nullptr, Town->Overrides);
	const FDreamCityLot* Grown = Reshaped.Layout.Lots.FindByPredicate([&Was](const FDreamCityLot& Each) { return Each.Id == Was.Id; });
	TestTrue(TEXT("the lot grown on it, as itself"), Grown && FMath::IsNearlyEqual(RingArea(Grown->Polygon), RingArea(Now), 1.0) && Grown->Grammar == Was.Grammar);

	// The city made again: the plot stays where the hand put it.
	const FVector Before = Plot->GetActorLocation();
	Plot->FollowLot(*Data);
	TestTrue(TEXT("a reshaping plot stays where it is"), Plot->GetActorLocation().Equals(Before, 0.01) && Plot->LotState == EDreamCityLotState::Claimed);

	// Given back: the lot's own outline again, and no override left.
	TestTrue(TEXT("given back"), DreamCityEditor::Unclaim(*Plot));
	TestNull(TEXT("no override left"), Town->Overrides->FindLot(Was.Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeptPointTest, "DreamCity.Editor.SmallRoads.MovingAKeptPointMovesItsJunction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeptPointTest::RunTest(const FString& Parameters)
{
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("moving needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([](ADreamCityActor&) {});
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity kept point test")));
		World->DestroyWorld(false);
	};
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	Town->Overrides = Overrides;
	// A road along X from the block's west edge, and one north from its middle: a junction there.
	FDreamCityKeptStreet& Along = Overrides->KeptStreets.AddDefaulted_GetRef();
	Along.Points = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(2000, 0) };
	Along.bStartMet = true;
	FDreamCityKeptStreet& North = Overrides->KeptStreets.AddDefaulted_GetRef();
	North.Points = { FVector2D(1000, 0), FVector2D(1000, 1000) };
	FDreamCityKeptArea& Block = Overrides->KeptAreas.AddDefaulted_GetRef();
	Block.Polygon = { FVector2D(0, -500), FVector2D(3000, -500), FVector2D(3000, 1500), FVector2D(0, 1500) };

	TestTrue(TEXT("the junction moved"), DreamCityEditor::MoveKeptPoint(*Town, 0, 1, FVector2D(1100, 50)));
	TestTrue(TEXT("on both its roads"), Overrides->KeptStreets[0].Points[1] == FVector2D(1100, 50) && Overrides->KeptStreets[1].Points[0] == FVector2D(1100, 50));
	TestEqual(TEXT("the rest where they were"), Overrides->KeptStreets[0].Points[2], FVector2D(2000, 0));

	DreamCityEditor::MoveKeptPoint(*Town, 0, 0, FVector2D(300, 0));
	TestTrue(TEXT("an end moved off the block's edge is held where the hand put it"), !Overrides->KeptStreets[0].bStartMet && Overrides->KeptStreets[0].bStartLocked);
	DreamCityEditor::MoveKeptPoint(*Town, 0, 0, FVector2D(0, 200));
	TestTrue(TEXT("and moved back onto it, met again"), Overrides->KeptStreets[0].bStartMet && !Overrides->KeptStreets[0].bStartLocked);
	TestFalse(TEXT("a point the city does not keep"), DreamCityEditor::MoveKeptPoint(*Town, 5, 0, FVector2D::ZeroVector));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeepSmallRoadsTest, "DreamCity.Editor.SmallRoads.KeepingTakesWhatTheFillsLaidAndNothingWhereThereIsNone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeepSmallRoadsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("keeping needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity keep small roads test")));
		World->DestroyWorld(false);
	};
	const auto Baked = [](const FDreamCityCompiledCity& City)
	{
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
		DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });
		return Data;
	};

	// The town's grid fills: what it laid kept, in the overrides it has.
	FTable Files;
	const FDreamCityCompiledCity Filled = CompileBoxTown(Files);
	if (!TestFalse(TEXT("the town compiles"), Filled.HasErrors()))
	{
		return false;
	}
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Baked(Filled);
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	TestTrue(TEXT("a city baked by this build keeps what its fills laid"), Town->City->KeepsFills() && !Town->City->FilledStreets.IsEmpty());
	TestEqual(TEXT("its small roads kept"), DreamCityEditor::KeepSmallRoads(*Town), Town->City->FilledStreets.Num());
	TestEqual(TEXT("in its overrides"), Town->Overrides->KeptStreets.Num(), Town->City->FilledStreets.Num());

	// The same town filling nothing: nothing to keep, and no overrides made for it.
	FTable Bare;
	CompileBoxTown(Bare);
	Bare.Texts[TEXT("Cities/Town.dct")].ReplaceInline(TEXT("Fill    = grid(Cell = (60m, 40m), Class = Road);"), TEXT("Fill    = none;"));
	FDreamCityProjectSources Sources;
	Sources.Files = &Bare;
	Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
	const FDreamCityCompiledCity Unfilled = DreamCity::Project::CompileCity(TEXT("Cities/Town.dct"), Sources);
	if (!TestFalse(TEXT("the town compiles without its grid"), Unfilled.HasErrors()))
	{
		return false;
	}
	ADreamCityActor* Plain = World->SpawnActor<ADreamCityActor>();
	Plain->City = Baked(Unfilled);
	TestEqual(TEXT("a town that fills nothing keeps nothing"), DreamCityEditor::KeepSmallRoads(*Plain), 0);
	TestNull(TEXT("and has no overrides made for it"), Plain->Overrides.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrawSmallRoadsTest, "DreamCity.Editor.SmallRoads.DrawnAsSplinesTheyLeaveTheTownAsItWas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrawSmallRoadsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotClaimTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("drawing needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/DrawSmallRoads"));
	const FString File = Dir / TEXT("Town.dct");
	ON_SCOPE_EXIT
	{
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity draw small roads test")));
		World->DestroyWorld(false);
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	};

	// The town as baked, its text on disk for the drawing to give a streets() to.
	FTable Files;
	const FDreamCityCompiledCity City = CompileBoxTown(Files);
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()) || !TestTrue(TEXT("its text written"), FFileHelper::SaveStringToFile(Files.Texts[TEXT("Cities/Town.dct")], *File)))
	{
		return false;
	}
	const FDreamCityBuiltCity AsItWas = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, AsItWas, *Data, [](const FString&) { return false; });
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->City = Data;
	Town->Source = File;
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);

	const DreamCityEditor::FDreamCityDrawnSmallRoads Drawn = DreamCityEditor::DrawSmallRoadsIn(*Town, FBox2D(FVector2D(-1e9), FVector2D(1e9)));
	TestTrue(FString::Printf(TEXT("drawn without a word against it (%s)"), *Drawn.Error.ToString()), Drawn.Error.IsEmpty());
	TestEqual(TEXT("every small road drawn"), Drawn.Streets, Data->FilledStreets.Num());
	TestEqual(TEXT("in the town's folder"), Drawn.Folder, FString(TEXT("Town/Streets")));
	TestEqual(TEXT("every block kept"), Town->Overrides->KeptAreas.Num(), Data->FilledAreas.Num());
	int32 Splines = 0;
	int32 Holding = 0;
	for (TActorIterator<ADreamCitySplineActor> It(World); It; ++It)
	{
		++Splines;
		FDreamCityKeptStreet From;
		Holding += DreamCity::Kept::DrawnFrom(It->SourceId, From) && Data->FilledStreets.ContainsByPredicate([&From](const FDreamCityKeptStreet& Each) { return Each.Id == From.Id; }) ? 1 : 0;
		TestEqual(TEXT("in the folder"), It->GetFolderPath().ToString(), Drawn.Folder);
	}
	TestEqual(TEXT("a spline each"), Splines, Drawn.Streets);
	TestEqual(TEXT("each holding the identity of the road it was drawn from"), Holding, Splines);

	// The text reads them, and the town read from them is the town it was.
	FString Text;
	FFileHelper::LoadFileToString(Text, *File);
	TestTrue(TEXT("the text reads the folder"), Drawn.bStatementAdded && Text.Contains(TEXT("HandStreets = streets(\"Town/Streets\", Class = Road);")));
	Files.Texts[TEXT("Cities/Town.dct")] = Text;
	const FDreamCityLevelSplines Level(*World);
	FDreamCityProjectSources Sources;
	Sources.Files = &Files;
	Sources.Splines = &Level;
	Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
	const FDreamCityCompiledCity FromSplines = DreamCity::Project::CompileCity(TEXT("Cities/Town.dct"), Sources);
	if (!TestFalse(TEXT("it compiles"), FromSplines.HasErrors()))
	{
		return false;
	}
	TestEqual(TEXT("each read as a small road drawn by hand"), FromSplines.Definition.DrawnStreets.Num(), Drawn.Streets);
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(FromSplines, nullptr, nullptr, Town->Overrides);
	bool bSame = Again.Layout.Lots.Num() == AsItWas.Layout.Lots.Num();
	for (int32 Index = 0; bSame && Index < AsItWas.Layout.Lots.Num(); ++Index)
	{
		bSame &= Again.Layout.Lots[Index].Id == AsItWas.Layout.Lots[Index].Id && Again.Layout.Lots[Index].Polygon == AsItWas.Layout.Lots[Index].Polygon;
	}
	TestTrue(FString::Printf(TEXT("the town as it was, lot for lot (%d and %d lots)"), Again.Layout.Lots.Num(), AsItWas.Layout.Lots.Num()), bSame);

	// Drawn again, nothing is added to the text twice.
	const DreamCityEditor::FDreamCityDrawnSmallRoads Twice = DreamCityEditor::DrawSmallRoadsIn(*Town, FBox2D(FVector2D(-1e9), FVector2D(1e9)));
	TestFalse(TEXT("the text read the folder already"), Twice.bStatementAdded);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
