// Copyright DreamMoon. All Rights Reserved.

// A city's streets and its doors' addresses as the bake keeps them (UDreamCityData::Streets, Addresses; each lot's Address):
// as the layout has them, and read back as they were written. A city made before keeps none, reads as having none, and says it
// lacks them.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "Misc/AutomationTest.h"
#include "Serialization/ObjectReader.h"
#include "Serialization/ObjectWriter.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAddressDataTests
{
	/** Whether two cities' streets are the same, field by field; where not, the first that differs. */
	bool SameStreets(const TArray<FDreamCityNamedStreet>& A, const TArray<FDreamCityNamedStreet>& B, FString& OutWhy)
	{
		if (A.Num() != B.Num())
		{
			OutWhy = FString::Printf(TEXT("%d streets, then %d"), A.Num(), B.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			const FDreamCityNamedStreet& X = A[Index];
			const FDreamCityNamedStreet& Y = B[Index];
			const bool bSame = X.Id == Y.Id && X.Anchor == Y.Anchor && X.Class == Y.Class && X.bDrawn == Y.bDrawn && X.Parents == Y.Parents && X.Forward == Y.Forward
				&& X.Start == Y.Start && X.Length == Y.Length && X.Name == Y.Name && X.NameSource == Y.NameSource && X.Table == Y.Table && X.Stem == Y.Stem && X.Seq == Y.Seq
				&& X.Numbering.Table == Y.Numbering.Table && X.Numbering.Format == Y.Numbering.Format && X.Numbering.Sub == Y.Numbering.Sub
				&& X.Numbering.bOddLeft == Y.Numbering.bOddLeft && X.Numbering.Step == Y.Numbering.Step;
			if (!bSame)
			{
				OutWhy = FString::Printf(TEXT("street %s"), *X.Id.ToString());
				return false;
			}
		}
		return true;
	}

	bool SameAddresses(const TArray<FDreamCityAddress>& A, const TArray<FDreamCityAddress>& B, FString& OutWhy)
	{
		if (A.Num() != B.Num())
		{
			OutWhy = FString::Printf(TEXT("%d addresses, then %d"), A.Num(), B.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			const FDreamCityAddress& X = A[Index];
			const FDreamCityAddress& Y = B[Index];
			if (!(X.Id == Y.Id && X.Lot == Y.Lot && X.Connection == Y.Connection && X.Street == Y.Street && X.Number == Y.Number && X.Sub == Y.Sub && X.bOdd == Y.bOdd
				&& X.Along == Y.Along))
			{
				OutWhy = FString::Printf(TEXT("address %s"), *X.Id.ToString());
				return false;
			}
		}
		return true;
	}

	/** Each lot's address, in the lots' order. */
	TArray<int32> LotsAddresses(const TArray<FDreamCityLot>& Lots)
	{
		TArray<int32> Out;
		for (const FDreamCityLot& Lot : Lots)
		{
			Out.Add(Lot.Address);
		}
		return Out;
	}

	/** City written as a package writes it, and read into a new one. */
	TStrongObjectPtr<UDreamCityData> WrittenAndRead(UDreamCityData& City)
	{
		TArray<uint8> Bytes;
		FObjectWriter Writer(&City, Bytes);
		TStrongObjectPtr<UDreamCityData> Read(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		FObjectReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		Read->Serialize(Reader);
		return Read;
	}
}

using namespace DreamCityTests;
using namespace DreamCityTests::Addresses;
using namespace DreamCityAddressDataTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressDataTest, "DreamCity.Addresses.Data.TheBakeKeepsTheStreetsAndAddressesAndTheyReadBackAsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressDataTest::RunTest(const FString& Parameters)
{
	const FNumbered Numbered = Build(*this, Files(TEXT("Format = \"{n} {street}\"; Odd = Right; Step = 20m;"), TEXT("Cross = line((0m, -50m), (0m, 50m), Class = Road);")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Numbered.Built.Layout;
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Numbered.City, Numbered.Built, *Data, [](const FString&) { return false; });

	// As the layout has them.
	FString Why;
	TestTrue(FString::Printf(TEXT("its streets, named and numbered, as the layout has them (%d)"), Data->Streets.Num()),
		Data->Streets.Num() >= 2 && SameStreets(Data->Streets, Layout.NamedStreets, Why));
	TestTrue(FString::Printf(TEXT("its addresses as the layout has them (%d)%s"), Data->Addresses.Num(), *Why), Data->Addresses.Num() > 10 && SameAddresses(Data->Addresses, Layout.Addresses, Why));
	TestTrue(TEXT("each lot's own"), LotsAddresses(Data->Lots) == LotsAddresses(Layout.Lots));
	const int32 Main = MainStreet(Layout);
	TestTrue(TEXT("numbered as its table says"), Main != INDEX_NONE && Data->Streets[Main].Numbering.Format == TEXT("{n} {street}") && !Data->Streets[Main].Numbering.bOddLeft
		&& Data->Streets[Main].Numbering.Step == 2000.0);

	// Written and read back.
	const TStrongObjectPtr<UDreamCityData> Read = WrittenAndRead(*Data);
	TestTrue(FString::Printf(TEXT("its streets read back as they were written%s"), *Why), SameStreets(Read->Streets, Data->Streets, Why));
	TestTrue(FString::Printf(TEXT("its addresses read back as they were written%s"), *Why), SameAddresses(Read->Addresses, Data->Addresses, Why));
	TestTrue(TEXT("and each lot's"), LotsAddresses(Read->Lots) == LotsAddresses(Data->Lots));
	TestFalse(TEXT("a city baked now lacks none of them"), Data->LackingSince(Data->MadeVersion()).Contains(TEXT("its streets and its doors' addresses")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressOlderTest, "DreamCity.Addresses.Data.ACityMadeBeforeHasNoneAndSaysItLacksThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressOlderTest::RunTest(const FString& Parameters)
{
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 10m;")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Numbered.City, Numbered.Built, *Data, [](const FString&) { return false; });

	// What a city made before holds: no street, no address, no lot's. Its properties are its defaults, so they are not written at
	// all, as a package saved before them has none: read back, it has none either.
	Data->Streets.Empty();
	Data->Addresses.Empty();
	for (FDreamCityLot& Lot : Data->Lots)
	{
		Lot.Address = INDEX_NONE;
	}
	const TStrongObjectPtr<UDreamCityData> Read = WrittenAndRead(*Data);
	TestTrue(TEXT("read back, no street and no address"), Read->Streets.IsEmpty() && Read->Addresses.IsEmpty());
	TestFalse(TEXT("nor any lot's"), Read->Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Address != INDEX_NONE; }));
	TestTrue(TEXT("a lot read with nothing of its address says none"), FDreamCityLot().Address == INDEX_NONE);

	// What it lacks, made before: its streets and addresses; made at the version that keeps them, nothing of them.
	TestTrue(TEXT("made at 48, it lacks its streets and addresses"), Data->LackingSince(48).Contains(TEXT("its streets and its doors' addresses")));
	TestFalse(TEXT("made at 49, it does not"), Data->LackingSince(49).Contains(TEXT("its streets and its doors' addresses")));
	TestTrue(TEXT("this build makes 49 or later"), UDreamCityData::LatestVersion() >= 49);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
