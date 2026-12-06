// Copyright DreamMoon. All Rights Reserved.

// A building's pieces to carry left out where they stand in the street's dressing as it was settled (DreamCity::SettleCarried):
// a carton in a bench's box left out, with what its rule said for settling it, and said; one over the bench, one clear of
// it, one on a decal and a piece that is not to carry kept. A carton laid on a building's face -- its scope's Y up, Z out of
// the face -- judged by its base square to Y: in the bench, out though its back on the wall stands clear of it. And one within
// 1.5 m of a door a building marked left out; one farther, one a storey up, kept.

#include "DreamCityData.h"
#include "DreamCityKit.h"
#include "DreamCitySettle.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleCarriedTests
{
	FDreamCityId IdOf(const EDreamCityIdKind Kind, const TCHAR* Name)
	{
		return FDreamCityIdBuilder(Kind).Text(Name).Build();
	}

	FDreamCityKitSlot SlotOf(const FName Name, const FVector& Size)
	{
		FDreamCityKitSlot Slot;
		Slot.Name = Name;
		Slot.Size = Size;
		return Slot;
	}

	FDreamCityGrammarInstance InstanceOf(const FName Slot, const TCHAR* Name, const FVector& At)
	{
		FDreamCityGrammarInstance Instance;
		Instance.Slot = Slot;
		Instance.Instance = IdOf(EDreamCityIdKind::Instance, Name);
		Instance.Transform = FTransform(At);
		return Instance;
	}
}

namespace DreamCitySettleCarriedTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleCarriedTest, "DreamCity.Settle.ABuildingsPieceToCarryStandingInTheStreetsDressingIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleCarriedTest::RunTest(const FString& Parameters)
{
	// The street's: a bench 150 x 50 cm, 80 cm high, at the origin; a mark on the ground, a decal, 10 m on.
	const FDreamCityKitSlot Bench = SlotOf(TEXT("Bench"), FVector(150.0, 50.0, 80.0));
	FDreamCityKitSlot Mark = SlotOf(TEXT("Mark"), FVector(100.0, 100.0, 1.0));
	Mark.bDecal = true;
	TArray<FDreamCityDressedStreet> Streets;
	FDreamCityDressedStreet& Street = Streets.AddDefaulted_GetRef();
	Street.Profile = TEXT("Walk");
	Street.Output.Instances.Add(InstanceOf(TEXT("Bench"), TEXT("bench"), FVector::ZeroVector));
	Street.Output.Instances.Add(InstanceOf(TEXT("Mark"), TEXT("mark"), FVector(1000.0, 0.0, 0.0)));

	// The building's: cartons 50 x 40 cm, 35 cm high, to carry -- one in the bench, one 2 m over it, one 5 m on, one on the
	// mark -- and a crate as big that is not to carry, in the bench too.
	FDreamCityKitSlot Carton = SlotOf(TEXT("Carton"), FVector(50.0, 40.0, 35.0));
	Carton.Interaction.Carry.bSaid = true;
	const FDreamCityKitSlot Crate = SlotOf(TEXT("Crate"), FVector(50.0, 40.0, 35.0));
	TArray<FDreamCityGrammarOutput> Buildings;
	FDreamCityGrammarOutput& Building = Buildings.AddDefaulted_GetRef();
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("in the bench"), FVector(20.0, 10.0, 0.0)));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("over the bench"), FVector(20.0, 10.0, 200.0)));
	Building.Instances.Add(InstanceOf(TEXT("Crate"), TEXT("a crate"), FVector(20.0, 10.0, 0.0)));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("clear"), FVector(500.0, 0.0, 0.0)));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("on the mark"), FVector(1010.0, 10.0, 0.0)));
	for (const TCHAR* Name : { TEXT("in the bench"), TEXT("clear") })
	{
		FDreamCityGrammarSettle& Said = Building.Settles.AddDefaulted_GetRef();
		Said.Of = IdOf(EDreamCityIdKind::Instance, Name);
	}
	const FDreamCityId Lot = IdOf(EDreamCityIdKind::Lot, TEXT("the shop's lot"));

	FDreamCitySettleReport Report;
	const int32 Left = DreamCity::SettleCarried(Buildings, { Lot }, Streets,
		[&](const int32, const FName Slot) -> const FDreamCityKitSlot* { return Slot == TEXT("Carton") ? &Carton : Slot == TEXT("Crate") ? &Crate : nullptr; },
		[&](const FName, const FName Slot) -> const FDreamCityKitSlot* { return Slot == TEXT("Bench") ? &Bench : Slot == TEXT("Mark") ? &Mark : nullptr; }, Report);

	TestEqual(TEXT("one left out"), Left, 1);
	TestFalse(TEXT("the carton in the bench left out"), Building.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Each)
		{ return Each.Instance == IdOf(EDreamCityIdKind::Instance, TEXT("in the bench")); }));
	TestEqual(TEXT("the rest kept: over the bench, the crate, clear, on the mark"), Building.Instances.Num(), 4);
	TestTrue(TEXT("what its rule said for settling it gone with it"), Building.Settles.Num() == 1 && Building.Settles[0].Of == IdOf(EDreamCityIdKind::Instance, TEXT("clear")));
	TestEqual(TEXT("the street's dressing all kept"), Streets[0].Output.Instances.Num(), 2);
	if (TestEqual(TEXT("said"), Report.Carried.Num(), 1))
	{
		const FDreamCitySettleCarried& Said = Report.Carried[0];
		TestTrue(TEXT("which, of which lot, where, and the bench it stood in"), Said.Id == IdOf(EDreamCityIdKind::Instance, TEXT("in the bench")) && Said.Lot == Lot
			&& Said.At.Equals(FVector(20.0, 10.0, 0.0)) && Said.Other == IdOf(EDreamCityIdKind::Instance, TEXT("bench")) && Said.OtherSlot == TEXT("Bench"));
	}
	TestTrue(FString::Printf(TEXT("and in the summary: %s"), *Report.Summary()), Report.Summary().Contains(TEXT("1 of the buildings' pieces to carry left out")));
	return true;
}
}

namespace DreamCitySettleCarriedTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleCarriedFaceDoorTest, "DreamCity.Settle.ABuildingsPieceToCarryOnAFaceOrInADoorsWayIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleCarriedFaceDoorTest::RunTest(const FString& Parameters)
{
	const FDreamCityKitSlot Bench = SlotOf(TEXT("Bench"), FVector(150.0, 50.0, 80.0));
	TArray<FDreamCityDressedStreet> Streets;
	FDreamCityDressedStreet& Street = Streets.AddDefaulted_GetRef();
	Street.Profile = TEXT("Walk");
	Street.Output.Instances.Add(InstanceOf(TEXT("Bench"), TEXT("bench"), FVector::ZeroVector));

	// A carton laid on a face that runs along X, out of it -Y: X along, Y up, Z out. Its back on the wall at Y = 60 cm, clear of
	// the bench (0 to 50 cm), its front 40 cm out at Y = 20 cm, in it.
	FDreamCityKitSlot Carton = SlotOf(TEXT("Carton"), FVector(50.0, 35.0, 40.0));
	Carton.Interaction.Carry.bSaid = true;
	const FTransform OnTheFace(FMatrix(FVector(1.0, 0.0, 0.0), FVector(0.0, 0.0, 1.0), FVector(0.0, -1.0, 0.0), FVector(20.0, 60.0, 0.0)));
	TArray<FDreamCityGrammarOutput> Buildings;
	FDreamCityGrammarOutput& Building = Buildings.AddDefaulted_GetRef();
	FDreamCityGrammarInstance& Face = Building.Instances.Add_GetRef(InstanceOf(TEXT("Carton"), TEXT("on the face"), FVector::ZeroVector));
	Face.Transform = OnTheFace;
	// A door 20 m on, and cartons 1 m from it, 3 m from it and 1 m from it a storey up.
	FDreamCityGrammarPoint& Door = Building.Points.AddDefaulted_GetRef();
	Door.Tags = { DreamCity::PointTags::Door };
	Door.Instance = IdOf(EDreamCityIdKind::Instance, TEXT("the door"));
	Door.Transform = FTransform(FVector(0.0, 2000.0, 0.0));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("by the door"), FVector(100.0, 2000.0, 0.0)));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("off the door"), FVector(300.0, 2000.0, 0.0)));
	Building.Instances.Add(InstanceOf(TEXT("Carton"), TEXT("a storey up"), FVector(100.0, 2000.0, 400.0)));

	FDreamCitySettleReport Report;
	const int32 Left = DreamCity::SettleCarried(Buildings, { IdOf(EDreamCityIdKind::Lot, TEXT("a lot")) }, Streets,
		[&](const int32, const FName Slot) -> const FDreamCityKitSlot* { return Slot == TEXT("Carton") ? &Carton : nullptr; },
		[&](const FName, const FName Slot) -> const FDreamCityKitSlot* { return Slot == TEXT("Bench") ? &Bench : nullptr; }, Report);

	const auto Has = [&Building](const TCHAR* Name)
	{
		return Building.Instances.ContainsByPredicate([Name](const FDreamCityGrammarInstance& Each) { return Each.Instance == IdOf(EDreamCityIdKind::Instance, Name); });
	};
	TestEqual(TEXT("two left out"), Left, 2);
	TestFalse(TEXT("the carton on the face, in the bench, left out"), Has(TEXT("on the face")));
	TestFalse(TEXT("the carton by the door left out"), Has(TEXT("by the door")));
	TestTrue(TEXT("the one off the door and the one a storey up kept"), Has(TEXT("off the door")) && Has(TEXT("a storey up")));
	if (TestEqual(TEXT("both said"), Report.Carried.Num(), 2))
	{
		TestTrue(TEXT("the first, in the bench"), !Report.Carried[0].bDoor && Report.Carried[0].OtherSlot == TEXT("Bench"));
		TestTrue(TEXT("the second, in the door's way"), Report.Carried[1].bDoor && Report.Carried[1].Other == IdOf(EDreamCityIdKind::Instance, TEXT("the door"))
			&& Report.Carried[1].OtherSlot == DreamCity::PointTags::Door);
	}
	TestTrue(FString::Printf(TEXT("and in the summary: %s"), *Report.Summary()), Report.Summary().Contains(TEXT("1 of the buildings' pieces to carry left out where they stood in the dressing, 1 in a door's way")));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
