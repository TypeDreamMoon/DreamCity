// Copyright DreamMoon. All Rights Reserved.

// How a piece is used, as a kit says it (Kits.md, Interaction): a slot's points, its react, carry and door blocks, read as
// written in the units they are written in; what is wrong with them said where it is; and a kit's other cells edited round
// them without a character of them changed; and the library's cartons and cones carried.

#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionKitTests
{
	/** Mesh bounds by path, and the assets that are there. */
	class FAssets final : public IDreamCityDckMeshes
	{
	public:
		TMap<FString, FBox> Boxes;
		TSet<FString> Others;

		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FBox* Found = Boxes.Find(Path);
			if (Found)
			{
				OutBounds = *Found;
			}
			return Found != nullptr;
		}

		virtual bool AssetExists(const FString& Path) const override
		{
			return Others.Contains(Path);
		}
	};

	const TCHAR* const Used = TEXT(R"DCK(kit "@test/kits/Used"
{
    Bench { Size = (70cm, 180cm, 80cm); Pivot = (35cm, 90cm, 0); Up = Y; Tags = "bench";
            point Seat { At = (38cm, 90cm, 46cm); Facing = X; Every = 60cm; Along = Y; Tags = ("shade", "view"); }
            point Lie  { At = (38cm, 90cm, 46cm); Facing = Y; Length = 170cm; Enter = X; Blocks = Seat; Users = People; }
            react { Knock = Tip; Kick = Fixed; Mass = 45kg; Speed = 25km/h; Restore = Unseen(10min); } }
    Bin   { Size = (50cm, 50cm, 90cm);
            point Use { At = (-20cm, 25cm, 0); Facing = X; Enter = (-Y, X, (0, 1, 0)); Touch = (25cm, 25cm, 90cm); Event = "Game.Use.Bin"; Anim = Drop; Width = 50cm; }
            react { Knock = Fly; Kick = Slide; Speed = 1.5m/s; Restore = Round; }
            carry { Hands = 2; Grip = (25cm, 25cm, 60cm); Mass = 3kg; Throw = false; } }
    Door  { Size = (120cm, 300cm, 15cm);
            door { Hinge = End; Swing = Out; Angle = 100deg; Time = 0.5s; Close = 0s; } }
    Shop  { Size = (180cm, 250cm, 10cm); door { Kind = Slide; Time = 1s; Close = 1min; } }
    Noren { Size = (182cm, 220cm, 6cm); door { Kind = Pass; } }
    Plain { Size = (100cm, 100cm, 100cm); }
}
)DCK");
}

namespace DreamCityInteractionKitTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitReadTest, "DreamCity.Interact.Kit.HowASlotIsUsedIsReadAsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitReadTest::RunTest(const FString& Parameters)
{
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Used);
	if (!TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0))
	{
		AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics));
		return false;
	}
	const FDreamCityKit* Kit = Result.Find(TEXT("@test/kits/Used"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("its slots"), Kit->Slots.Num(), 6))
	{
		return false;
	}
	// The bench: a row of seats along it, lain on whole, knocked over.
	const FDreamCityKitInteraction& Bench = Kit->Slots[0].Interaction;
	if (TestEqual(TEXT("the bench's points"), Bench.Points.Num(), 2))
	{
		const FDreamCityKitPoint& Seat = Bench.Points[0];
		TestTrue(TEXT("a seat, compared without case"), Seat.Kind == DreamCity::Interaction::Seat);
		TestEqual(TEXT("where it stands in the box"), Seat.At, FVector(38.0, 90.0, 46.0));
		TestEqual(TEXT("facing X"), Seat.Facing, FVector(1.0, 0.0, 0.0));
		TestEqual(TEXT("laid every 60 cm"), Seat.Every, 60.0);
		TestEqual(TEXT("along Y"), Seat.Along, FVector(0.0, 1.0, 0.0));
		TestEqual(TEXT("its tags"), Seat.Tags, TArray<FString>{ TEXT("shade"), TEXT("view") });
		TestTrue(TEXT("its kind's own sides, said by none"), Seat.Enter.IsEmpty());
		TestEqual(TEXT("its kind's own width, said by none"), Seat.Width, 0.0);
		TestTrue(TEXT("for anyone"), Seat.Users == EDreamCityPointUsers::All);
		const FDreamCityKitPoint& Lie = Bench.Points[1];
		TestTrue(TEXT("a lie"), Lie.Kind == DreamCity::Interaction::Lie);
		TestEqual(TEXT("its length"), Lie.Length, 170.0);
		TestEqual(TEXT("come to from X alone"), Lie.Enter, TArray<FVector>{ FVector(1.0, 0.0, 0.0) });
		TestEqual(TEXT("taking the seats"), Lie.Blocks, TArray<FName>{ FName(TEXT("Seat")) });
		TestTrue(TEXT("for the city's people alone"), Lie.Users == EDreamCityPointUsers::People);
		TestEqual(TEXT("laid once"), Lie.Every, 0.0);
	}
	TestTrue(TEXT("the bench reacts"), Bench.React.bSaid);
	TestTrue(TEXT("tips when knocked"), Bench.React.Knock == EDreamCityPieceReaction::Tip);
	TestTrue(TEXT("stays put when kicked"), Bench.React.Kick == EDreamCityPieceReaction::Fixed);
	TestEqual(TEXT("45 kg"), Bench.React.Mass, 45.0);
	TestTrue(TEXT("25 km/h, in cm/s"), FMath::IsNearlyEqual(Bench.React.Speed, 2500000.0 / 3600.0, 1e-6));
	TestTrue(TEXT("put back once unseen"), Bench.React.Restore == EDreamCityRestore::Unseen);
	TestEqual(TEXT("10 minutes unseen, in seconds"), Bench.React.RestoreAfter, 600.0);
	TestFalse(TEXT("the bench is not carried"), Bench.Carry.bSaid);
	TestFalse(TEXT("nor a door"), Bench.Door.bSaid);

	// The bin: used from its side, sent flying, carried.
	const FDreamCityKitInteraction& Bin = Kit->Slots[1].Interaction;
	if (TestEqual(TEXT("the bin's points"), Bin.Points.Num(), 1))
	{
		const FDreamCityKitPoint& Use = Bin.Points[0];
		TestTrue(TEXT("a use"), Use.Kind == DreamCity::Interaction::Use);
		TestEqual(TEXT("its three sides, an axis, an axis and three numbers"), Use.Enter, TArray<FVector>{ FVector(0.0, -1.0, 0.0), FVector(1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0) });
		TestTrue(TEXT("a hand touches it"), Use.bTouch);
		TestEqual(TEXT("there"), Use.Touch, FVector(25.0, 25.0, 90.0));
		TestEqual(TEXT("what it tells a game"), Use.Event, FString(TEXT("Game.Use.Bin")));
		TestTrue(TEXT("its animation's word"), Use.Anim == FName(TEXT("Drop")));
		TestEqual(TEXT("its width"), Use.Width, 50.0);
	}
	TestTrue(TEXT("flies when knocked"), Bin.React.Knock == EDreamCityPieceReaction::Fly);
	TestTrue(TEXT("slides when kicked"), Bin.React.Kick == EDreamCityPieceReaction::Slide);
	TestEqual(TEXT("1.5 m/s, in cm/s"), Bin.React.Speed, 150.0);
	TestTrue(TEXT("put back at the next round"), Bin.React.Restore == EDreamCityRestore::Round);
	TestTrue(TEXT("carried"), Bin.Carry.bSaid);
	TestEqual(TEXT("in two hands"), Bin.Carry.Hands, 2);
	TestTrue(TEXT("held where it says"), Bin.Carry.bGrip && Bin.Carry.Grip == FVector(25.0, 25.0, 60.0));
	TestEqual(TEXT("3 kg"), Bin.Carry.Mass, 3.0);
	TestFalse(TEXT("not to be thrown"), Bin.Carry.bThrow);

	// The doors: one that swings, one that slides, one gone through.
	const FDreamCityKitDoor& Door = Kit->Slots[2].Interaction.Door;
	TestTrue(TEXT("a door"), Door.bSaid && Door.Kind == EDreamCityDoorOpening::Swing);
	TestTrue(TEXT("hung at its end"), Door.bHingeAtEnd);
	TestTrue(TEXT("opening out"), Door.Swing == EDreamCityDoorSwing::Out);
	TestEqual(TEXT("100 degrees"), Door.Angle, 100.0);
	TestEqual(TEXT("in half a second"), Door.Time, 0.5);
	TestEqual(TEXT("closing never of itself"), Door.Close, 0.0);
	const FDreamCityKitDoor& Shop = Kit->Slots[3].Interaction.Door;
	TestTrue(TEXT("a sliding door"), Shop.bSaid && Shop.Kind == EDreamCityDoorOpening::Slide);
	TestEqual(TEXT("closing after a minute"), Shop.Close, 60.0);
	TestTrue(TEXT("a curtain gone through"), Kit->Slots[4].Interaction.Door.Kind == EDreamCityDoorOpening::Pass);
	TestTrue(TEXT("a slot that says nothing of it is only seen"), Kit->Slots[5].Interaction.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitProblemsTest, "DreamCity.Interact.Kit.WhatIsWrongWithHowASlotIsUsedIsSaidWhereItIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitProblemsTest::RunTest(const FString& Parameters)
{
	struct FProblem
	{
		const TCHAR* Slot;
		const TCHAR* Code;
		EDreamCityDiagnosticSeverity Severity;
	};
	// Each the third line of its kit, as Line below says.
	const FProblem Problems[] = {
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { At = (3m, 0, 0); } }"), DreamCity::DckCodes::PointOutside, EDreamCityDiagnosticSeverity::Warning },
		{ TEXT("A { Size = (1m, 1m, 1m); point Lie { At = (0, 0, 0); Blocks = Seat; } }"), DreamCity::DckCodes::BlocksNothing, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { At = (0, 0, 0); Every = 30cm; Along = Y; } }"), DreamCity::DckCodes::PointsOverlap, EDreamCityDiagnosticSeverity::Warning },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Bend; } }"), DreamCity::DckCodes::BendsToNothing, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Kick = Break; } }"), DreamCity::DckCodes::BreaksToNothing, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); door { } carry { } }"), DreamCity::DckCodes::CarriedDoor, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); door { Kind = Slide; Hinge = End; } }"), DreamCity::DckCodes::DoorDoesNotSwing, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("pack P { place B { At = (0, 0, 0); } react { Knock = Tip; } }"), DreamCity::DckCodes::PackInteraction, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); Autumn { react { Knock = Tip; } } }"), DreamCity::DckCodes::SeasonPlaces, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { } react { } }"), DreamCity::DckCodes::DuplicateName, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { At = (0, 0, 0); At = (1cm, 0, 0); } }"), DreamCity::DckCodes::DuplicateArgument, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { At = (0, 0, 0); Height = 1m; } }"), DreamCity::DckCodes::UnknownArgument, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { At = (0, 0, 0); Users = Children; } }"), DreamCity::DckCodes::WrongArgument, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); point Seat { Facing = X; } }"), DreamCity::DckCodes::MissingArgument, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Speed = 2m; } }"), DreamCity::DckCodes::Dimension, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Restore = Unseen(10m); } }"), DreamCity::DckCodes::Dimension, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Bend; Bent = \"/Game/Kit/SM_Gone\"; } }"), DreamCity::DckCodes::ReactAssetNotFound, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Break; Pieces = \"/Game/Kit/GC_Gone\"; } }"), DreamCity::DckCodes::ReactAssetNotFound, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Break; Broken = \"/Game/Kit/SM_Gone\"; } }"), DreamCity::DckCodes::BrokenNotFound, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Break; Pieces = (\"/Game/Kit/SM_B\", \"/Game/Kit/SM_Gone\"); } }"), DreamCity::DckCodes::ReactAssetNotFound, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); react { Knock = Break; Pieces = (\"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\", \"/Game/Kit/SM_B\"); } }"),
			DreamCity::DckCodes::TooManyFragments, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 1m, 1m); door { } react { Knock = Tip; } }"), DreamCity::DckCodes::DoorReacts, EDreamCityDiagnosticSeverity::Error },
		{ TEXT("A { Size = (1m, 3m, 2cm); Tags = \"window\"; door { Kind = Slide; } }"), DreamCity::DckCodes::BoxedWindow, EDreamCityDiagnosticSeverity::Warning },
	};
	FAssets Assets;
	Assets.Boxes.Add(TEXT("/Game/Kit/SM_B"), FBox(FVector(-10.0), FVector(10.0)));
	for (const FProblem& Problem : Problems)
	{
		const FString Source = FString::Printf(TEXT("kit \"@test/kits/K\"\n{\n    B { Mesh = \"/Game/Kit/SM_B\"; }\n    %s\n}\n"), Problem.Slot);
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source, &Assets);
		const FDreamCityDiagnostic* Said = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Each) { return Each.Code == Problem.Code; });
		if (!TestNotNull(FString::Printf(TEXT("%s says %s"), Problem.Slot, Problem.Code), Said))
		{
			AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics));
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s: on the slot's line"), Problem.Code), Said->Line, 4);
		TestTrue(FString::Printf(TEXT("%s: as an error or a warning, as it is"), Problem.Code), Said->Severity == Problem.Severity);
	}
	// A window of a mesh, and a box that is no window, say nothing of it; a box that is, is made all the same.
	{
		const FDreamCityDckResult Windows = DreamCity::Dck::Compile(TEXT("kit \"@test/kits/W\"\n{\n    G { Mesh = \"/Game/Kit/SM_B\"; Tags = \"window\"; }\n    F { Size = (1m, 1m, 1m); Tags = \"frame\"; }\n    P { Size = (1m, 3m, 2cm); Tags = (\"glass\", \"window\"); }\n}\n"), &Assets);
		const int32 Said = Windows.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DckCodes::BoxedWindow; }).Num();
		TestEqual(TEXT("only the box that is a window is said"), Said, 1);
		TestTrue(TEXT("and kept, a window still"), !Windows.HasErrors() && Windows.Kits.Num() == 1 && Windows.Kits[0].Slots.Num() == 3
			&& Windows.Kits[0].Slots[2].Tags.Contains(TEXT("window")));
	}
	// Units read as they are written, and a speed's over its slash alone.
	const FDreamCityDckResult Units = DreamCity::Dck::Compile(TEXT("kit \"@test/kits/U\"\n{\n    A { Size = (4m, 1m / 2, 1m); react { Speed = 36km/h; Mass = 2kg; Restore = Unseen(90s); } door { } }\n    B { Size = (1m, 1m, 1m); door { Time = 2min / 4; } }\n}\n"));
	if (TestFalse(TEXT("times, masses and speeds and a length divided"), Units.HasErrors()))
	{
		const FDreamCityKit& Kit = Units.Kits[0];
		TestEqual(TEXT("1m / 2 still divides"), Kit.Slots[0].Size.Y, 50.0);
		TestEqual(TEXT("36 km/h is 1000 cm/s"), Kit.Slots[0].Interaction.React.Speed, 1000.0);
		TestEqual(TEXT("2 kg"), Kit.Slots[0].Interaction.React.Mass, 2.0);
		TestEqual(TEXT("90 s"), Kit.Slots[0].Interaction.React.RestoreAfter, 90.0);
		TestEqual(TEXT("2 min / 4 is 30 s"), Kit.Slots[1].Interaction.Door.Time, 30.0);
	}
	else
	{
		AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Units.Diagnostics));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitEditTest, "DreamCity.Interact.Kit.EditingASlotLeavesHowItIsUsedAsItWasWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitEditTest::RunTest(const FString& Parameters)
{
	const FString Source(Used);
	const auto Blocks = [](const FString& Text)
	{
		// Every line of the bench's and the bin's that says how they are used.
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		return Lines.FilterByPredicate([](const FString& Line) { return Line.Contains(TEXT("point ")) || Line.Contains(TEXT("react {")) || Line.Contains(TEXT("carry {")) || Line.Contains(TEXT("door {")); });
	};
	const TArray<FString> Before = Blocks(Source);
	// A value set, one added and one removed on slots that say how they are used.
	FDreamCityDckEdit Edit = DreamCity::Dck::SetProperty(Source, TEXT("@test/kits/Used"), TEXT("Bench"), TEXT("Size"), TEXT("(70cm, 240cm, 80cm)"));
	if (!TestTrue(TEXT("the bench's size set"), Edit.Succeeded()))
	{
		AddInfo(Edit.Error);
		return false;
	}
	Edit = DreamCity::Dck::SetProperty(Edit.Text, TEXT("@test/kits/Used"), TEXT("Bin"), TEXT("Mesh"), TEXT("\"/Game/Kit/SM_Bin\""));
	if (!TestTrue(TEXT("the bin's mesh added"), Edit.Succeeded()))
	{
		AddInfo(Edit.Error);
		return false;
	}
	Edit = DreamCity::Dck::RemoveProperty(Edit.Text, TEXT("@test/kits/Used"), TEXT("Bench"), TEXT("Tags"));
	if (!TestTrue(TEXT("the bench's tags removed"), Edit.Succeeded()))
	{
		AddInfo(Edit.Error);
		return false;
	}
	TestEqual(TEXT("every line of how they are used as it was"), Blocks(Edit.Text), Before);
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Edit.Text);
	TestFalse(TEXT("and the kit still compiles"), Result.HasErrors());
	if (!Result.HasErrors())
	{
		TestEqual(TEXT("its bench as long as it was set"), Result.Kits[0].Slots[0].Size.Y, 240.0);
		TestEqual(TEXT("its bench's points as they were"), Result.Kits[0].Slots[0].Interaction.Points.Num(), 2);
		TestTrue(TEXT("its bin as carried as it was"), Result.Kits[0].Slots[1].Interaction.Carry.bSaid);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitBreakTest, "DreamCity.Interact.Kit.APieceThatBreaksSaysWhatIsLeftOfItAndWhatFlies",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitBreakTest::RunTest(const FString& Parameters)
{
	// A rail that breaks: its posts left where it stood, three lengths of it flung; a shelter that breaks into a geometry
	// collection, for what breaks one to break it so; one that leaves what is left alone; a door broken open.
	FAssets Assets;
	for (const TCHAR* Mesh : { TEXT("/Game/Kit/SM_Rail"), TEXT("/Game/Kit/SM_Posts"), TEXT("/Game/Kit/SM_A"), TEXT("/Game/Kit/SM_B"), TEXT("/Game/Kit/SM_C") })
	{
		Assets.Boxes.Add(Mesh, FBox(FVector(-10.0), FVector(10.0)));
	}
	Assets.Others.Add(TEXT("/Game/Kit/GC_Shelter"));
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(TEXT(R"DCK(kit "@test/kits/Break"
{
    Rail    { Mesh = "/Game/Kit/SM_Rail"; react { Knock = Break; Broken = "/Game/Kit/SM_Posts"; Pieces = ("/Game/Kit/SM_A", "/Game/Kit/SM_B", "/Game/Kit/SM_C"); } }
    Shelter { Size = (3m, 2m, 1m); react { Knock = Break; Pieces = "/Game/Kit/GC_Shelter"; } }
    Sign    { Size = (1m, 2m, 10cm); react { Knock = Break; Broken = "/Game/Kit/SM_Posts"; } }
    Single  { Size = (1m, 1m, 1m); react { Knock = Break; Pieces = "/Game/Kit/SM_A"; } }
    Gate    { Size = (1m, 2m, 10cm); door { } react { Knock = Break; Kick = Fixed; Speed = 20km/h; } }
}
)DCK"), &Assets);
	if (!TestFalse(TEXT("breaking read"), Result.HasErrors()) || !TestEqual(TEXT("its slots"), Result.Kits.IsEmpty() ? 0 : Result.Kits[0].Slots.Num(), 5))
	{
		AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics));
		return false;
	}
	const auto Of = [&Result](const TCHAR* Name) -> const FDreamCityKitReact&
	{
		return Result.Kits[0].Slots.FindByPredicate([Name](const FDreamCityKitSlot& Slot) { return Slot.Name == Name; })->Interaction.React;
	};
	TestTrue(TEXT("a rail: its posts left, three lengths flung"), Of(TEXT("Rail")).Broken == TEXT("/Game/Kit/SM_Posts")
		&& Of(TEXT("Rail")).Fragments == TArray<FString>{ TEXT("/Game/Kit/SM_A"), TEXT("/Game/Kit/SM_B"), TEXT("/Game/Kit/SM_C") } && Of(TEXT("Rail")).Pieces.IsEmpty());
	TestTrue(TEXT("a shelter: a geometry collection, none of it flung by DreamCity"), Of(TEXT("Shelter")).Pieces == TEXT("/Game/Kit/GC_Shelter") && Of(TEXT("Shelter")).Fragments.IsEmpty()
		&& Of(TEXT("Shelter")).Broken.IsEmpty());
	TestTrue(TEXT("a sign: what is left alone"), Of(TEXT("Sign")).Broken == TEXT("/Game/Kit/SM_Posts") && Of(TEXT("Sign")).Fragments.IsEmpty());
	TestTrue(TEXT("one path that is a mesh: one piece flung"), Of(TEXT("Single")).Fragments == TArray<FString>{ TEXT("/Game/Kit/SM_A") } && Of(TEXT("Single")).Pieces.IsEmpty());
	TestTrue(TEXT("a door broken open"), Of(TEXT("Gate")).Knock == EDreamCityPieceReaction::Break && Of(TEXT("Gate")).Kick == EDreamCityPieceReaction::Fixed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitLifeCarryTest, "DreamCity.Interact.Kit.TheLibrarysCartonsAndConesAreCarried",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitLifeCarryTest::RunTest(const FString& Parameters)
{
	// The life kit's cartons and cones, what its tales of a move, an accident and works are told with, are picked up and
	// knocked about: a carton in both hands, pushed along; a cone in one hand by its top, knocked over or flying.
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	FString Text;
	if (!TestTrue(TEXT("the library's life kit"), Plugin.IsValid() && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), TEXT("kits"), TEXT("Life.dck")))))
	{
		return false;
	}
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Text);
	const FDreamCityKit* Kit = Result.Kits.IsEmpty() ? nullptr : &Result.Kits[0];
	const FDreamCityKitSlot* Carton = Kit ? Kit->Slots.FindByPredicate([](const FDreamCityKitSlot& Slot) { return Slot.Name == TEXT("Carton"); }) : nullptr;
	const FDreamCityKitSlot* Cone = Kit ? Kit->Slots.FindByPredicate([](const FDreamCityKitSlot& Slot) { return Slot.Name == TEXT("Cone"); }) : nullptr;
	if (!TestTrue(TEXT("its carton and cone"), Carton && Cone))
	{
		return false;
	}
	TestTrue(TEXT("a carton carried in both hands, thrown"), Carton->Interaction.Carry.bSaid && Carton->Interaction.Carry.Hands == 2 && Carton->Interaction.Carry.bThrow
		&& Carton->Interaction.Carry.Mass == 4.0);
	TestTrue(TEXT("a carton pushed along, sent flying"), Carton->Interaction.React.bSaid && Carton->Interaction.React.Kick == EDreamCityPieceReaction::Slide
		&& Carton->Interaction.React.Knock == EDreamCityPieceReaction::Fly);
	TestTrue(TEXT("a cone carried in one hand by its top"), Cone->Interaction.Carry.bSaid && Cone->Interaction.Carry.Hands == 1 && Cone->Interaction.Carry.bGrip
		&& Cone->Interaction.Carry.Grip == FVector(20.0, 20.0, 65.0));
	TestTrue(TEXT("a cone knocked over, sent flying"), Cone->Interaction.React.bSaid && Cone->Interaction.React.Kick == EDreamCityPieceReaction::Tip
		&& Cone->Interaction.React.Knock == EDreamCityPieceReaction::Fly);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKitLifeSeatsTest, "DreamCity.Interact.Kit.TheLibrarysCafeTablesAreSatAtAndItsSeatsTaggedWhereTheyStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKitLifeSeatsTest::RunTest(const FString& Parameters)
{
	// A cafe's table set out by day is sat at, four chairs about it, each a cafe's; packed away by night it is not. Where the
	// library's grammars place a seat, they say what it is: a cafe's under its parasol in the shade, a square's bench looking
	// out over it, a yard's beside its tree in the shade.
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	const auto Read = [this, &Plugin](const TCHAR* const Folder, const TCHAR* const File, FString& Out)
	{
		return TestTrue(FString::Printf(TEXT("the library's %s"), File), Plugin.IsValid() && FFileHelper::LoadFileToString(Out, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Folder, File)));
	};
	FString Text;
	if (!Read(TEXT("kits"), TEXT("Life.dck"), Text))
	{
		return false;
	}
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Text);
	const FDreamCityKit* Kit = Result.Kits.IsEmpty() ? nullptr : &Result.Kits[0];
	const FDreamCityKitSlot* Set = Kit ? Kit->Slots.FindByPredicate([](const FDreamCityKitSlot& Slot) { return Slot.Name == TEXT("CafeSet"); }) : nullptr;
	const FDreamCityKitSlot* Stacked = Kit ? Kit->Slots.FindByPredicate([](const FDreamCityKitSlot& Slot) { return Slot.Name == TEXT("CafeSetStacked"); }) : nullptr;
	if (!TestTrue(TEXT("its cafe's table, set out and packed away"), Set && Stacked))
	{
		return false;
	}
	const TArray<FDreamCityKitPoint>& Seats = Set->Interaction.Points;
	TestEqual(TEXT("four chairs"), Seats.Num(), 4);
	int32 Facing = 0;
	for (const FDreamCityKitPoint& Seat : Seats)
	{
		TestTrue(TEXT("a cafe's seat, as high as a chair"), Seat.Kind == DreamCity::Interaction::Seat && Seat.Tags.Contains(TEXT("cafe")) && FMath::IsNearlyEqual(Seat.At.Z, 45.0));
		// Facing the table in the middle of the set.
		Facing += FVector::DotProduct(Seat.Facing, FVector(0.5 * Set->Size.X, 0.5 * Set->Size.Y, Seat.At.Z) - Seat.At) > 0.0 ? 1 : 0;
	}
	TestEqual(TEXT("each facing the table"), Facing, Seats.Num());
	TestTrue(TEXT("packed away, sat at by nobody"), Stacked->Interaction.Points.IsEmpty());

	// What each grammar says of the seats it places, by the slots it places.
	const auto TagsOf = [this, &Read](const TCHAR* const File, const FName Slot, TArray<TArray<FName>>& Out)
	{
		FString Source;
		if (!Read(TEXT("grammars"), File, Source))
		{
			return;
		}
		for (const FDreamCityGrammarIR& Grammar : DreamCity::Dcg::Compile(Source, File).Grammars)
		{
			for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
			{
				if (Rule.Terminal.Kind == EDreamCityTerminalKind::Mesh && Rule.Terminal.Slot == Slot)
				{
					Out.Add(Rule.Terminal.Tags);
				}
			}
		}
	};
	const FName Shade(TEXT("shade"));
	const FName View(TEXT("view"));
	TArray<TArray<FName>> Cafes;
	TagsOf(TEXT("Life.dcg"), TEXT("CafeSet"), Cafes);
	TestTrue(TEXT("a cafe's table under its parasol, in the shade"), !Cafes.IsEmpty() && !Cafes.ContainsByPredicate([&Shade](const TArray<FName>& Tags) { return !Tags.Contains(Shade); }));
	for (const TCHAR* const Squares : { TEXT("Life.dcg"), TEXT("Wards.dcg") })
	{
		TArray<TArray<FName>> Benches;
		TagsOf(Squares, TEXT("Bench"), Benches);
		TestTrue(FString::Printf(TEXT("a square's bench of %s looking out over it"), Squares), Benches.ContainsByPredicate([&View](const TArray<FName>& Tags) { return Tags.Contains(View); }));
	}
	TArray<TArray<FName>> Yards;
	TagsOf(TEXT("Yards.dcg"), TEXT("Bench"), Yards);
	TestTrue(TEXT("a yard's bench beside its tree, in the shade"), Yards.ContainsByPredicate([&Shade](const TArray<FName>& Tags) { return Tags.Contains(Shade); }));
	return true;
}
}

#endif
