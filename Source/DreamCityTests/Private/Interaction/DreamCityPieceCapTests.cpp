// Copyright DreamMoon. All Rights Reserved.

// As many pieces changed as are kept (FDreamCityPieceStates::Capacity): those held to -- an owner's, kept over rounds, in
// someone's hands -- neither put back nor counted, however many of them; the one changed longest ago of the rest put back as
// one more is changed, said with how many there are.

#include "DreamCityData.h"
#include "DreamCityId.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceStates.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/CriticalSection.h"
#include "Misc/AutomationTest.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopeLock.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPieceCapTests
{
	/** The lines logged that say the pieces changed are too many. */
	class FFull final : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Text && FCString::Strstr(Text, TEXT("DCI1009")))
			{
				FScopeLock Lock(&Guard);
				Lines.Add(Text);
			}
		}

		virtual bool CanBeUsedOnAnyThread() const override
		{
			return true;
		}

		virtual bool CanBeUsedOnMultipleThreads() const override
		{
			return true;
		}

		TArray<FString> Taken()
		{
			FScopeLock Lock(&Guard);
			return Lines;
		}

	private:
		FCriticalSection Guard;
		TArray<FString> Lines;
	};

	/** A piece of no cell drawn: one of many made up. */
	FDreamCityId Made(const int32 Number)
	{
		return FDreamCityId(EDreamCityIdKind::Instance, 7000000 + Number);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPieceCapTest, "DreamCity.Interact.Pieces.ThoseHeldToAreNeitherPutBackNorCountedAsTooManyAreChanged",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPieceCapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPieceCapTests;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	FFull Full;
	GLog->AddOutputDevice(&Full);
	ON_SCOPE_EXIT
	{
		GLog->RemoveOutputDevice(&Full);
	};
	constexpr int32 Capacity = FDreamCityPieceStates::Capacity;

	// More held to than may be put back: an owner's -- a story's gate, a room's hidden piece -- by the thousand, one kept over
	// rounds, one in someone's hands.
	constexpr int32 Owned = Capacity + 900;
	for (int32 Number = 0; Number < Owned; ++Number)
	{
		FDreamCityPieceState Story;
		Story.Where = EDreamCityPieceWhere::Hidden;
		Story.Restore = EDreamCityPieceRestore::Owner;
		Story.Owner = TEXT("Story");
		Story.SeenAt = -100.0;
		Interaction->SetPieceState(*Data, Made(Number), Story);
	}
	const FDreamCityId Kept = Made(Owned);
	FDreamCityPieceState Switched;
	Switched.Flags = 1u;
	Switched.SeenAt = -100.0;
	Interaction->SetPieceState(*Data, Kept, Switched);
	TestTrue(TEXT("kept over rounds"), Interaction->SetPieceKept(*Data, Kept, true));
	const FDreamCityId Carried = Made(Owned + 1);
	FDreamCityPieceState Held;
	Held.Where = EDreamCityPieceWhere::Held;
	Held.SeenAt = -100.0;
	Interaction->SetPieceState(*Data, Carried, Held);
	const int32 HeldTo = Owned + 2;
	const FDreamCityPieceStates* States = Interaction->PieceStatesOf(*Data);
	if (!TestNotNull(TEXT("the city's states"), States))
	{
		return false;
	}
	TestEqual(TEXT("each held to"), States->NumHeldTo(), HeldTo);
	TestEqual(TEXT("none that may be put back yet"), States->NumMayGo(), 0);

	// As many that may be put back as are kept -- a game's switch each, unseen long since: none put back for those held to.
	const int32 First = HeldTo;
	for (int32 Number = First; Number < First + Capacity; ++Number)
	{
		FDreamCityPieceState Switch;
		Switch.Flags = 1u;
		Switch.Restore = EDreamCityPieceRestore::Round;
		Switch.SeenAt = -100.0;
		Interaction->SetPieceState(*Data, Made(Number), Switch);
	}
	TestEqual(TEXT("every one kept, those held to leaving them their room"), States->NumMayGo(), Capacity);
	TestEqual(TEXT("nothing put back"), States->Num(), HeldTo + Capacity);
	TestEqual(TEXT("nothing said"), Full.Taken().Num(), 0);

	// One more: the first of them put back, said with how many there are; none held to put back.
	FDreamCityPieceState More;
	More.Flags = 1u;
	More.Restore = EDreamCityPieceRestore::Round;
	More.SeenAt = -100.0;
	Interaction->SetPieceState(*Data, Made(First + Capacity), More);
	TestEqual(TEXT("as many as are kept"), States->NumMayGo(), Capacity);
	TestNull(TEXT("the one changed longest ago put back"), Interaction->PieceStateOf(*Data, Made(First)));
	TestNotNull(TEXT("the one just changed kept"), Interaction->PieceStateOf(*Data, Made(First + Capacity)));
	int32 Left = 0;
	for (int32 Number = 0; Number < Owned; ++Number)
	{
		Left += Interaction->PieceStateOf(*Data, Made(Number)) ? 1 : 0;
	}
	TestEqual(TEXT("an owner's, every one"), Left, Owned);
	TestTrue(TEXT("the one kept over rounds"), Interaction->IsPieceKept(*Data, Kept));
	const FDreamCityPieceState* InHands = Interaction->PieceStateOf(*Data, Carried);
	TestTrue(TEXT("the one in someone's hands"), InHands && InHands->Where == EDreamCityPieceWhere::Held);
	GLog->Flush();
	const TArray<FString> Said = Full.Taken();
	const FString Counts = FString::Printf(TEXT("has %d pieces changed that may be put back, more than the %d kept (and %d held to)"), Capacity + 1, Capacity, HeldTo);
	TestTrue(FString::Printf(TEXT("said once, with how many: %s"), Said.IsEmpty() ? TEXT("nothing") : *Said[0]), Said.Num() == 1 && Said[0].Contains(Counts));

	// Let go of by their owner: counted among those that may be put back no more, nor held to.
	TestEqual(TEXT("an owner's put back"), Interaction->RestoreOwned(TEXT("Story")), Owned);
	TestEqual(TEXT("held to, those left"), States->NumHeldTo(), 2);
	TestEqual(TEXT("may be put back, as many still"), States->NumMayGo(), Capacity);
	return true;
}

#endif
