// Copyright DreamMoon. All Rights Reserved.

// How a piece collides, as a kit says it (Kits.md, Collision): a slot's Collision read as written, nothing said where it says
// nothing; and what it says against what the piece is -- a pack, a piece that moves, a decal, a season -- said where it is.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckCodes.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCollisionKitTests
{
	const TCHAR* const Said = TEXT(R"DCK(kit "@test/kits/Said"
{
    Wall    { Size = (400cm, 400cm, 20cm); Collision = Merged; }
    Glass   { Size = (200cm, 250cm, 5cm); Collision = Own; }
    AirCon  { Size = (80cm, 60cm, 30cm); Collision = None; }
    Balcony { Size = (300cm, 110cm, 120cm); }
    Front   { Size = (500cm, 500cm, 20cm); Collision = Apart; }
    pack Unit { place AirCon { At = (0, 0, 0); } place Balcony { At = (0, 100cm, 0); } }
}
)DCK");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionKitReadTest, "DreamCity.Collision.Kit.HowASlotCollidesIsReadAsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionKitReadTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionKitTests;
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Said);
	if (!TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0))
	{
		AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics));
		return false;
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@test/kits/Said"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("its slots and its pack"), Kit->Slots.Num(), 6))
	{
		return false;
	}
	TestTrue(TEXT("a wall merged"), Kit->Slots[0].Collision == EDreamCityCollision::Merged);
	TestTrue(TEXT("glass with a body of its own"), Kit->Slots[1].Collision == EDreamCityCollision::Own);
	TestTrue(TEXT("an air conditioner colliding with nothing"), Kit->Slots[2].Collision == EDreamCityCollision::None);
	TestTrue(TEXT("a balcony that says nothing"), Kit->Slots[3].Collision == EDreamCityCollision::Unsaid);
	TestTrue(TEXT("a shop's front merged and kept apart"), Kit->Slots[4].Collision == EDreamCityCollision::Apart);
	TestTrue(TEXT("a pack says nothing of its own: its pieces collide as their slots say"), Kit->Slots[5].Collision == EDreamCityCollision::Unsaid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionKitProblemsTest, "DreamCity.Collision.Kit.WhatIsWrongWithHowASlotCollidesIsSaidWhereItIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionKitProblemsTest::RunTest(const FString& Parameters)
{
	struct FProblem
	{
		const TCHAR* Slot;
		const TCHAR* Code;
		EDreamCityDiagnosticSeverity Severity;
		EDreamCityCollision Read;
	};
	// Each the fourth line of its kit; what the slot reads as after, for the warnings.
	const FProblem Problems[] = {
		{ TEXT("pack P { place B { At = (0, 0, 0); } Collision = None; }"), DreamCity::DckCodes::PackCollision, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Unsaid },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Merged; react { Knock = Tip; } }"), DreamCity::DckCodes::MovingMerged, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Merged },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Merged; carry { } }"), DreamCity::DckCodes::MovingMerged, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Merged },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Apart; react { Knock = Fly; } }"), DreamCity::DckCodes::MovingMerged, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Apart },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Merged; door { } }"), DreamCity::DckCodes::MovingMerged, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Merged },
		{ TEXT("A { Size = (1m, 1m, 1cm); Decal = true; Collision = Own; }"), DreamCity::DckCodes::DecalCollides, EDreamCityDiagnosticSeverity::Warning, EDreamCityCollision::Own },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Solid; }"), DreamCity::DckCodes::WrongArgument, EDreamCityDiagnosticSeverity::Error, EDreamCityCollision::Unsaid },
		{ TEXT("A { Size = (1m, 1m, 1m); Collision = Own; Collision = None; }"), DreamCity::DckCodes::DuplicateArgument, EDreamCityDiagnosticSeverity::Error, EDreamCityCollision::Own },
		{ TEXT("A { Size = (1m, 1m, 1m); Autumn { Collision = None; } }"), DreamCity::DckCodes::SeasonPlaces, EDreamCityDiagnosticSeverity::Error, EDreamCityCollision::Unsaid },
	};
	for (const FProblem& Problem : Problems)
	{
		const FString Source = FString::Printf(TEXT("kit \"@test/kits/K\"\n{\n    B { Size = (1m, 1m, 1m); }\n    %s\n}\n"), Problem.Slot);
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source);
		const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Each) { return Each.Code == Problem.Code; });
		if (!TestNotNull(FString::Printf(TEXT("%s says %s"), Problem.Slot, Problem.Code), Found))
		{
			AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics));
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s: on the slot's line"), Problem.Code), Found->Line, 4);
		TestTrue(FString::Printf(TEXT("%s: as an error or a warning, as it is"), Problem.Code), Found->Severity == Problem.Severity);
		if (Problem.Severity == EDreamCityDiagnosticSeverity::Warning && TestEqual(FString::Printf(TEXT("%s: the kit is made all the same"), Problem.Code), Result.Kits.Num(), 1))
		{
			const FDreamCityKit& Kit = Result.Kits[0];
			const int32 Slot = Kit.Slots.Num() - 1;
			TestTrue(FString::Printf(TEXT("%s: the slot keeps what it says"), Problem.Code), Kit.Slots[Slot].Collision == Problem.Read);
		}
	}
	return true;
}

#endif
