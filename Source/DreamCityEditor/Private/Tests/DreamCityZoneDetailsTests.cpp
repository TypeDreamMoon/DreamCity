// Copyright DreamMoon. All Rights Reserved.

// The district of a zone in the details: typed in the rule itself, so a district can be named when no city has been compiled, and
// picked from the districts the city last compiled has, by a row of its own that sets it and ticks it in.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityReevaluation.h"
#include "DreamCityZoneActor.h"
#include "DreamCityZoneDetails.h"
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

namespace DreamCityZoneDetailsTests
{
	/** Whether a widget of that type is the widget or below it. */
	bool Holds(const TSharedRef<SWidget>& Widget, const FName Type)
	{
		if (Widget->GetType() == Type)
		{
			return true;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (Holds(Children->GetChildAt(Index), Type))
			{
				return true;
			}
		}
		return false;
	}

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

	/** Every row of the tree below Node, Node's own among them. */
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneDetailsTest, "DreamCity.Editor.Zones.TheDistrictOfAZoneIsTypedOrPickedFromTheCityCompiled",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneDetailsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityZoneDetailsTests;
	using namespace DreamCity::Reevaluation;
	const bool bInstalledWatch = DreamCityEditor::RegisterLevelWatch();
	ON_SCOPE_EXIT { if (bInstalledWatch) { DreamCityEditor::UnregisterLevelWatch(); } };
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Previous = SetHandler([&Made](ADreamCityActor& Actor) { Made.Add(&Actor); });
	ON_SCOPE_EXIT { Flush(); SetHandler(MoveTemp(Previous)); };
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->City = NewObject<UDreamCityData>();
	ADreamCityZoneActor* Zone = World->SpawnActor<ADreamCityZoneActor>();
	Flush();
	Made.Reset();

	// Picking sets the district and ticks it in, in one edit that the city follows.
	TestFalse(TEXT("a new zone names no district"), Zone->Rules.bDistrict);
	DreamCityEditor::PickDistrict(*Zone, TEXT("Docklands"));
	TestTrue(TEXT("picked, the district is set and its box ticked"), Zone->Rules.bDistrict && Zone->Rules.District == FName(TEXT("Docklands")));
	TestEqual(TEXT("and the city it is for is made again"), Flush(), 1);
	TestTrue(TEXT("the one it is for"), Made.Num() == 1 && Made[0] == City);

	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("there is no Slate application here to build the details with"));
		return true;
	}
	FPropertyEditorModule& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	const TSharedRef<IPropertyRowGenerator> Generator = Properties.CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());
	Generator->SetObjects({ Zone });
	TArray<TSharedRef<IDetailTreeNode>> Rows;
	for (const TSharedRef<IDetailTreeNode>& Root : Generator->GetRootTreeNodes())
	{
		DreamCityZoneDetailsTests::Rows(Root, Rows);
	}
	int32 Pickers = 0;
	int32 Typed = 0;
	for (const TSharedRef<IDetailTreeNode>& Row : Rows)
	{
		const FNodeWidgets Widgets = Row->CreateNodeWidgets();
		if (Widgets.NameWidget.IsValid() && Says(Widgets.NameWidget.ToSharedRef(), TEXT("Pick District")) && Widgets.ValueWidget.IsValid() && Holds(Widgets.ValueWidget.ToSharedRef(), TEXT("SComboButton")))
		{
			++Pickers;
		}
		if (Row->GetNodeName() == GET_MEMBER_NAME_CHECKED(FDreamCityZoneRules, District) && Widgets.ValueWidget.IsValid() && Holds(Widgets.ValueWidget.ToSharedRef(), TEXT("SEditableTextBox")))
		{
			++Typed;
		}
	}
	TestEqual(TEXT("one row lists the districts of the city to pick from"), Pickers, 1);
	TestEqual(TEXT("and the district itself stays a text box, to type"), Typed, 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
