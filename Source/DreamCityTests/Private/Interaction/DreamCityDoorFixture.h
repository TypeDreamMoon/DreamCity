// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** The test town's houses fronted with the doors a city has, and the machines someone uses: what the door and use tests bake. */
namespace DreamCityTests::Doors
{
	/** A door that swings either way and shuts of itself; one that swings out alone and stays open; one that slides; a curtain
	 *  gone through; a machine and a bin someone uses, each saying its own event. All drawn as their boxes. */
	inline const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel   { Size = (3m, 3m, 20cm); }
    Door    { Size = (100cm, 220cm, 10cm); door { Hinge = Start; Swing = Both; Close = 2s; Time = 0.5s; } }
    Gate    { Size = (100cm, 220cm, 10cm); door { Hinge = End; Swing = Out; Close = 0s; Time = 0.5s; } }
    Slider  { Size = (160cm, 220cm, 10cm); door { Kind = Slide; Close = 0s; Time = 0.5s; } }
    Noren   { Size = (160cm, 200cm, 6cm); door { Kind = Pass; } }
    Machine { Size = (90cm, 180cm, 70cm); Tags = "vending";
              point Use { At = (45cm, 0, 120cm); Facing = -Z; Enter = Z; Tags = "vending"; Event = "DreamCity.Event.Piece.Kicked"; } }
    Bin     { Size = (50cm, 90cm, 50cm); Tags = "bin";
              point Use { At = (25cm, 0, 90cm); Facing = -Z; Enter = Z; Tags = "bin"; Event = "DreamCity.Test.Use.NoSuchTag"; } }
}
)DCK");

	/** Each house's front: along its ground floor a shop's door, a home's gate, a sliding door, a curtain, a machine and a
	 *  bin, a short wall between the doors, each door with the way out it opens; above, a panel. */
	inline const TCHAR* const Grammar = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot    -> extrude(lot.height) Mass
    Mass   -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front  -> split(Y) "[Ground][Upper]"
    Ground(Size = 220cm) -> split(X) "[ShopDoor][Pier][HomeGate][Pier][Slide][Pier][Curtain][Machine][Bin][Rest]"
    Upper(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)
    ShopDoor(Size = 100cm) -> ShopLeaf ShopWay
    ShopLeaf -> mesh(Kit.Door)
    ShopWay  -> point(("door", "shop"))
    HomeGate(Size = 100cm) -> HomeLeaf HomeWay
    HomeLeaf -> mesh(Kit.Gate)
    HomeWay  -> point(("door", "home"))
    Slide(Size = 160cm) -> SlideLeaf SlideWay
    SlideLeaf -> mesh(Kit.Slider)
    SlideWay  -> point("door")
    Curtain(Size = 160cm) -> CurtainLeaf CurtainWay
    CurtainLeaf -> mesh(Kit.Noren)
    CurtainWay  -> point("door")
    Machine(Size = 90cm) -> mesh(Kit.Machine)
    Bin(Size = 50cm) -> mesh(Kit.Bin)
    Pier(Size = 50cm) -> mesh(Kit.Panel, Fit = Stretch)
    Rest(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");

	/** The test town so fronted, baked; null, said, where it does not compile. */
	inline UDreamCityData* BakeDoorTown(FAutomationTestBase& Test, const TCHAR* const Pieces = nullptr)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Grammar;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = Pieces ? Pieces : Kit;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** The items of a slot, in their order. */
	inline TArray<int32> ItemsOf(const UDreamCityData& Data, const FName Slot)
	{
		TArray<int32> Out;
		const FDreamCityInteractionData& Used = Data.Interaction;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			if (Used.Templates[Used.Items.Templates[Item]].Slot == Slot)
			{
				Out.Add(Item);
			}
		}
		return Out;
	}
}

#endif
