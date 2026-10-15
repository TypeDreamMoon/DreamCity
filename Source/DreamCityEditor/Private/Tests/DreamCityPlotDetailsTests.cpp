// Copyright DreamMoon. All Rights Reserved.

// A plot's details show what the plot is: one drawn its shape, setback and stand-in and no lot; one that claims a lot the lot, how
// it stands, and a button that gives it back, but no shape.

#include "DreamCityPlotActor.h"
#include "DreamCityPlotDetails.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "IDetailTreeNode.h"
#include "IPropertyRowGenerator.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Widgets/SWidget.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlotDetailsTests
{
	/** Whether the widget or one below it is a text block that says Text. */
	bool Says(const TSharedRef<SWidget>& Widget, const FString& Text)
	{
		if (Widget->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Text)
		{
			return true;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (Says(Children->GetChildAt(Index), Text))
			{
				return true;
			}
		}
		return false;
	}

	void Rows(const TSharedRef<IDetailTreeNode>& Node, TArray<TSharedRef<IDetailTreeNode>>& Out)
	{
		Out.Add(Node);
		TArray<TSharedRef<IDetailTreeNode>> Children;
		Node->GetChildren(Children);
		for (const TSharedRef<IDetailTreeNode>& Child : Children)
		{
			Rows(Child, Out);
		}
	}

	/** What the details of Plot show: the names of their property rows, and whether a row gives the lot back. */
	struct FShown
	{
		TSet<FName> Properties;
		bool bGivesBack = false;
	};

	FShown Shown(ADreamCityPlotActor& Plot)
	{
		FPropertyEditorModule& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		const TSharedRef<IPropertyRowGenerator> Generator = Properties.CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());
		Generator->SetObjects({ &Plot });
		TArray<TSharedRef<IDetailTreeNode>> All;
		for (const TSharedRef<IDetailTreeNode>& Root : Generator->GetRootTreeNodes())
		{
			Rows(Root, All);
		}
		FShown Out;
		for (const TSharedRef<IDetailTreeNode>& Row : All)
		{
			if (Row->GetNodeType() == EDetailNodeType::Item)
			{
				Out.Properties.Add(Row->GetNodeName());
			}
			const FNodeWidgets Widgets = Row->CreateNodeWidgets();
			Out.bGivesBack |= Widgets.WholeRowWidget.IsValid() && Says(Widgets.WholeRowWidget.ToSharedRef(), TEXT("Give the Lot Back to the City"));
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotDetailsTest, "DreamCity.Editor.Plots.APlotsDetailsShowWhatThePlotIs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotDetailsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotDetailsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("there is no Slate application here to build the details with"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	DreamCityEditor::RegisterPlotDetails();

	ADreamCityPlotActor* Drawn = World->SpawnActor<ADreamCityPlotActor>();
	const FShown OfDrawn = Shown(*Drawn);
	TestTrue(TEXT("a plot drawn shows its shape, setback and stand-in"), OfDrawn.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Shape))
		&& OfDrawn.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Setback)) && OfDrawn.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Grammar)));
	TestFalse(TEXT("and no lot"), OfDrawn.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, ClaimedLot)) || OfDrawn.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, LotState)));
	TestFalse(TEXT("nor anything to give back"), OfDrawn.bGivesBack);

	ADreamCityPlotActor* Claimed = World->SpawnActor<ADreamCityPlotActor>();
	Claimed->ClaimedLot = FDreamCityId(EDreamCityIdKind::Lot, 0x5eed);
	const FShown OfClaimed = Shown(*Claimed);
	TestTrue(TEXT("a claimed plot shows its lot and how it stands"), OfClaimed.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, ClaimedLot))
		&& OfClaimed.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, LotState)));
	TestFalse(TEXT("and no shape, setback or stand-in"), OfClaimed.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Shape))
		|| OfClaimed.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Setback)) || OfClaimed.Properties.Contains(GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Grammar)));
	TestTrue(TEXT("and a button that gives the lot back"), OfClaimed.bGivesBack);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
