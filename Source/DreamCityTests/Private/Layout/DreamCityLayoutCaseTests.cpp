// Copyright DreamMoon. All Rights Reserved.

// The junction cases (Tests/Cases/Junctions.json) and the layered cases (Tests/Cases/Layers.json) through the
// layout, one test per case, each recorded as a golden under Tests/Layout/Cases. The goldens pin the network,
// the blocks and the lots as the layout makes them today; junction shaping will change them on purpose.

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutCaseTests
{
	using namespace DreamCityTests;

	struct FLayoutCase
	{
		FString Name;
		FString Expected;
		FDreamCityLayoutInput Input;
	};

	/** The lot rules every case is cut with. */
	FDreamCityLotRules CaseLotRules()
	{
		FDreamCityLotRules Rules;
		Rules.FrontageMin = 600.0;
		Rules.FrontageMax = 1200.0;
		Rules.Wide = 0.08;
		Rules.MaxDepth = 2500.0;
		Rules.Angle = 2.0;
		Rules.MinArea = 40.0 * 1.0e4;
		return Rules;
	}

	/** Reads a case file: roads in metres, an optional third number per point for its height, an optional layer.
	 *  Every road gets a 2 m sidewalk and a source named after the case and its index. */
	bool LoadCases(const FString& File, TArray<FLayoutCase>& OutCases, FString& OutError)
	{
		const FString Path = FPaths::Combine(TestsDirectory(), TEXT("Cases"), File);
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *Path);
			return false;
		}
		for (const TSharedPtr<FJsonValue>& CaseValue : Root->GetArrayField(TEXT("cases")))
		{
			const TSharedPtr<FJsonObject> CaseObject = CaseValue->AsObject();
			FLayoutCase& Case = OutCases.AddDefaulted_GetRef();
			Case.Name = CaseObject->GetStringField(TEXT("name"));
			CaseObject->TryGetStringField(TEXT("expected"), Case.Expected);
			Case.Input.City = Case.Name;
			Case.Input.Seed = 1;
			Case.Input.bRecordRecipes = true;
			Case.Input.Lots = CaseLotRules();
			const TArray<TSharedPtr<FJsonValue>>& Roads = CaseObject->GetArrayField(TEXT("roads"));
			for (int32 RoadIndex = 0; RoadIndex < Roads.Num(); ++RoadIndex)
			{
				const TSharedPtr<FJsonObject> RoadObject = Roads[RoadIndex]->AsObject();
				TArray<FVector> Points;
				for (const TSharedPtr<FJsonValue>& PointValue : RoadObject->GetArrayField(TEXT("points")))
				{
					const TArray<TSharedPtr<FJsonValue>>& Numbers = PointValue->AsArray();
					if (Numbers.Num() < 2)
					{
						OutError = FString::Printf(TEXT("case %s has a point that is not [x, y] or [x, y, z]"), *Case.Name);
						return false;
					}
					Points.Emplace(Numbers[0]->AsNumber(), Numbers[1]->AsNumber(), Numbers.Num() > 2 ? Numbers[2]->AsNumber() : 0.0);
				}
				double Width = 0;
				RoadObject->TryGetNumberField(TEXT("width"), Width);
				int32 Layer = 0;
				RoadObject->TryGetNumberField(TEXT("layer"), Layer);
				FDreamCityRoad Road = MakeRoad3D(FString::Printf(TEXT("%s/%d"), *Case.Name, RoadIndex), Points, Width, 2.0, Layer);
				RoadObject->TryGetBoolField(TEXT("closed"), Road.bClosed);
				FString Class;
				RoadObject->TryGetStringField(TEXT("class"), Class);
				Road.Class = FName(*Class);
				Case.Input.Roads.Add(MoveTemp(Road));
			}
		}
		return true;
	}

	bool LoadAllCases(TArray<FLayoutCase>& OutCases, FString& OutError)
	{
		return LoadCases(TEXT("Junctions.json"), OutCases, OutError) && LoadCases(TEXT("Layers.json"), OutCases, OutError);
	}
}

namespace DreamCityLayoutCaseTests
{
	using namespace DreamCityTests;

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FDreamCityLayoutCaseTest, "DreamCity.Layout.Cases",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

void FDreamCityLayoutCaseTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	TArray<FLayoutCase> Cases;
	FString Error;
	if (!LoadAllCases(Cases, Error))
	{
		// Still one test, so the failure to load is reported rather than silently running nothing.
		OutBeautifiedNames.Add(TEXT("LoadTheCases"));
		OutTestCommands.Add(FString());
		return;
	}
	for (const FLayoutCase& Case : Cases)
	{
		OutBeautifiedNames.Add(Case.Name);
		OutTestCommands.Add(Case.Name);
	}
}

bool FDreamCityLayoutCaseTest::RunTest(const FString& Parameters)
{
	TArray<FLayoutCase> Cases;
	FString Error;
	if (!LoadAllCases(Cases, Error))
	{
		AddError(FString::Printf(TEXT("The cases did not load: %s"), *Error));
		return false;
	}
	const FLayoutCase* Case = Cases.FindByPredicate([&Parameters](const FLayoutCase& Candidate) { return Candidate.Name == Parameters; });
	if (!Case)
	{
		AddError(FString::Printf(TEXT("No case named %s"), *Parameters));
		return false;
	}

	const FDreamCityLayout Layout = RunLayout(*this, Case->Input);
	TestTrue(TEXT("the frame closes blocks around the junction"), Layout.Blocks.Num() > 0);
	AddInfo(FString::Printf(TEXT("%d nodes, %d sub-edges, %d blocks, %d lots. Expected once junctions are shaped: %s"), Layout.Network.Nodes.Num(),
		Layout.Network.SubEdges.Num(), Layout.Blocks.Num(), Layout.Lots.Num(), *Case->Expected));

	if (Case->Name == TEXT("ViaductOverAGroundRoad"))
	{
		for (const FDreamCityNode& Node : Layout.Network.Nodes)
		{
			TestTrue(TEXT("the viaduct meets nothing: its nodes are its two ends"), Node.Layer == 0 || Node.Kind == EDreamCityNodeKind::End);
		}
		TestEqual(TEXT("the ring and the arterial make two blocks"), Layout.Blocks.Num(), 2);
		const FDreamCityId Viaduct = ParentOf(TEXT("ViaductOverAGroundRoad/1"));
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			TestFalse(TEXT("no block is bounded by the viaduct"), Block.Parents.Contains(Viaduct));
		}
		// The ground under the viaduct is kept open, three metres either side of its deck.
		int32 Under = 0;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			Under += ClosestApproachToDecks(Layout, Lot) < 295.0 ? 1 : 0;
			TestFalse(TEXT("so no lot has a clearance to speak of"), Lot.Values.Contains(DreamCity::LotValues::Clearance));
		}
		TestEqual(TEXT("no lot stands under the viaduct"), Under, 0);
		TestTrue(TEXT("while lots stand beside it"), Layout.Lots.Num() > 10);
	}

	DrawLayout(*this, TEXT("Case_") + Case->Name, Layout);
	CheckLayoutGolden(*this, FString::Printf(TEXT("Layout/Cases/%s"), *Case->Name), Layout);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
