// Copyright DreamMoon. All Rights Reserved.

// The "Dream City Audit" tab: given a city, it audits it, says what it holds, and lists what is hidden a row each, a row taking
// the viewports to its piece.

#include "Audit/SDreamCityAudit.h"
#include "DreamCityData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAuditPanelTest, "DreamCity.Editor.Audit.TheTabListsWhatIsHiddenAndTakesTheViewportsToIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAuditPanelTest::RunTest(const FString& Parameters)
{
	// A lot 20 m square at ground level, and two boxes on it: one standing on it, one sunk 5 m under it.
	UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	City->City = TEXT("Panel");
	FDreamCityLot& Lot = City->Lots.AddDefaulted_GetRef();
	Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 7);
	Lot.Polygon = { FVector2D(0.0, 0.0), FVector2D(2000.0, 0.0), FVector2D(2000.0, 2000.0), FVector2D(0.0, 2000.0) };
	FDreamCityInstanceGroup& Boxes = City->Instances.AddDefaulted_GetRef();
	const FVector Standing(1000.0, 1000.0, 50.0);
	const FVector Sunk(500.0, 500.0, -500.0);
	for (const FVector& At : { Standing, Sunk })
	{
		Boxes.Transforms.Add(FTransform(At));
		Boxes.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, Boxes.Instances.Num() + 1));
		Boxes.Lots.Add(Lot.Id);
	}

	const TSharedRef<SDreamCityAudit> Tab = SNew(SDreamCityAudit);
	Tab->Audit(*City);
	if (!TestEqual(TEXT("one row: the box sunk under the lot"), Tab->GetRows().Num(), 1))
	{
		return false;
	}
	const FDreamCityAuditHidden& Row = *Tab->GetRows()[0];
	TestTrue(TEXT("hidden under the ground, where it lies"), Row.Why == EDreamCityAuditHiding::UnderGround && Row.Location.Equals(Sunk));
	const FBox Jump = SDreamCityAudit::JumpBox(Row);
	TestTrue(TEXT("clicked, the viewports are taken round it"), Jump.IsInside(Sunk) && !Jump.IsInside(Standing));
	return true;
}

#endif
