// Copyright DreamMoon. All Rights Reserved.

// A building's pieces to carry left out where they stand in the street's dressing as it was settled (DreamCity::SettleCarried):
// a carton in a bench's box left out, with what its rule said for settling it, and said; one over the bench, one clear of
// it, one on a decal and a piece that is not to carry kept.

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

#endif // WITH_DEV_AUTOMATION_TESTS
