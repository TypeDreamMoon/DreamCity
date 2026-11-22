// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** The test town's streets dressed with pieces that are used: what the interaction tests bake. */
namespace DreamCityTests::Interaction
{
	/** A bench to sit on and lie on, knocked over; a lamp knocked over, its light with it; a post, only seen. */
	inline const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Street"
{
    Bench { Mesh = "/Game/Street/SM_Bench"; Size = (70cm, 180cm, 80cm); Pivot = (35cm, 90cm, 0); Up = Y; Tags = "bench";
            point Seat { At = (38cm, 90cm, 46cm); Facing = X; Every = 60cm; Along = Y; }
            point Lie  { At = (38cm, 90cm, 46cm); Facing = Y; Length = 170cm; Enter = X; Blocks = Seat; }
            react { Knock = Tip; Mass = 45kg; } }
    Lamp  { Mesh = "/Game/Street/SM_Lamp"; Size = (180cm, 40cm, 870cm); Pivot = (20cm, 20cm, 0); Up = Y; Tags = "lamp";
            react { Knock = Tip; Speed = 20km/h; } }
    Post  { Mesh = "/Game/Street/SM_Post"; Size = (30cm, 30cm, 100cm); }
}
)DCK");

	/** Along each sidewalk, again and again: a bench, one stretched to 3 m, one mirrored, a lamp and its light, a post, and a
	 *  ledge sat on every 60 cm across the walk. */
	inline const TCHAR* const Profiles = TEXT(R"DCG(profile Used(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Things]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Things(Size = 10m) -> split(Y) "[Bench][Long][Mirrored][Lamp][Post][Ledge][Rest]"
    Bench(Size = 180cm) -> mesh(Kit.Bench, Fit = None, Place = 1)
    Long(Size = 3m) -> mesh(Kit.Bench, Fit = Stretch)
    Mirrored(Size = 180cm) -> mesh(Kit.Bench, Fit = None, Place = 1, Mirror = true)
    Lamp(Size = 40cm) -> LampMesh LampLight
    LampMesh -> mesh(Kit.Lamp, Fit = None, Place = 0.2)
    LampLight -> point("light", Place = 0.2, Offset = (100cm, 0, 800cm))
    Post(Size = 30cm) -> mesh(Kit.Post, Fit = Center)
    Ledge(Size = 120cm) -> point(("seat", "ledge"), Every = 60cm)
    Rest(Size = 1m, Scalable) -> nil
}
)DCG");

	/** The test town so dressed, baked; null, said, where it does not compile. Its kit's meshes are none a test has: with
	 *  bBoxes, its bench, lamp and post are drawn as their boxes, as what a test draws must be. Dressed by the profile Used of
	 *  Dressing where given, Profiles where not; of the kit Pieces where given, Kit where not. */
	inline UDreamCityData* BakeUsedTown(FAutomationTestBase& Test, const bool bBoxes = false, const TCHAR* const Dressing = nullptr, const TCHAR* const Pieces = nullptr)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		FString& Text = Files.Texts[TEXT("Cities/Small.dct")];
		Text = Text.Replace(TEXT("Profile = Walks;"), TEXT("Profile = Used;"));
		Files.Texts[TEXT("Lib/grammars/Streets.dcg")] = Dressing ? Dressing : Profiles;
		FString KitText = Pieces ? Pieces : Kit;
		if (bBoxes)
		{
			for (const TCHAR* Mesh : { TEXT("Mesh = \"/Game/Street/SM_Bench\"; "), TEXT("Mesh = \"/Game/Street/SM_Lamp\"; "), TEXT("Mesh = \"/Game/Street/SM_Post\"; "),
				TEXT("Pivot = (35cm, 90cm, 0); Up = Y; "), TEXT("Pivot = (20cm, 20cm, 0); Up = Y; ") })
			{
				KitText.ReplaceInline(Mesh, TEXT(""));
			}
		}
		Files.Texts[TEXT("Lib/kits/Street.dck")] = KitText;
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

	/** An item's points, as they stand. */
	inline TArray<FDreamCitySpot> SpotsOf(const UDreamCityData& Data, const int32 Item)
	{
		TArray<FDreamCitySpot> Spots;
		DreamCity::Interaction::SpotsOf(Data.Interaction, Item, Spots);
		return Spots;
	}

	inline int32 CountOf(const TArray<FDreamCitySpot>& Spots, const FName Kind)
	{
		return Spots.FilterByPredicate([Kind](const FDreamCitySpot& Spot) { return Spot.Kind == Kind; }).Num();
	}
}

#endif
