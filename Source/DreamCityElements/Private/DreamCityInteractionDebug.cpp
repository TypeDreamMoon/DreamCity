// Copyright DreamMoon. All Rights Reserved.

// How a city's pieces are used, seen and counted (Runtime.md, What the asset keeps): DreamCity.Interact.Debug draws the points
// near the view of every city in every world, each frame, in muted colours -- a point someone holds coloured by how they hold
// it; DreamCity.Interact.Report says, of each city in the world, how many of its pieces are used and how, and how many stand to
// a cell, and of the world how many of its points are held.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityLog.h"
#include "Containers/Ticker.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace DreamCityInteractionDebugPrivate
{
	/** A point of a kind someone uses, a piece that reacts and a door, drawn so; and the sides a point is come to from. */
	const FColor PointColour(150, 160, 162);
	const FColor LieColour(132, 146, 160);
	const FColor UseColour(168, 156, 128);
	const FColor EnterColour(120, 128, 116);
	const FColor ReactColour(150, 118, 86);
	const FColor DoorColour(104, 122, 146);

	/** A point held: reserved, in use -- or taken with another -- and off. Nobody's, as its kind is. */
	const FColor ReservedColour(176, 138, 76);
	const FColor UsedColour(108, 128, 152);
	const FColor OffColour(146, 82, 78);

	/** How the world's interaction says each point stands, and what more it says of a world (SetSpotLooks). */
	DreamCity::Interaction::FSpotLooks& Looks()
	{
		static DreamCity::Interaction::FSpotLooks Kept;
		return Kept;
	}

	DreamCity::Interaction::FWorldReport& WorldReport()
	{
		static DreamCity::Interaction::FWorldReport Kept;
		return Kept;
	}

	/** Where the world is seen from: its first player's camera, else where it was last drawn from. */
	bool ViewOf(const UWorld& World, FVector& Out)
	{
		if (const APlayerController* Player = World.GetFirstPlayerController())
		{
			FRotator Looking;
			Player->GetPlayerViewPoint(Out, Looking);
			return true;
		}
		if (!World.ViewLocationsRenderedLastFrame.IsEmpty())
		{
			Out = World.ViewLocationsRenderedLastFrame[0];
			return true;
		}
		return false;
	}

	/** A flat rectangle Long by Wide about Where, Long along Ahead, level. */
	void DrawPad(const UWorld& World, const FVector& Where, const FVector& Ahead, const double Long, const double Wide, const FColor& Colour)
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Ahead);
		const FVector A = Where + Ahead * Long * 0.5 + Side * Wide * 0.5;
		const FVector B = Where + Ahead * Long * 0.5 - Side * Wide * 0.5;
		const FVector C = Where - Ahead * Long * 0.5 - Side * Wide * 0.5;
		const FVector D = Where - Ahead * Long * 0.5 + Side * Wide * 0.5;
		DrawDebugLine(&World, A, B, Colour, false, -1.0f, SDPG_Foreground, 1.5f);
		DrawDebugLine(&World, B, C, Colour, false, -1.0f, SDPG_Foreground, 1.5f);
		DrawDebugLine(&World, C, D, Colour, false, -1.0f, SDPG_Foreground, 1.5f);
		DrawDebugLine(&World, D, A, Colour, false, -1.0f, SDPG_Foreground, 1.5f);
	}

	/** Every point within Reach of View of a city, and the box of each piece near that reacts or is a door. */
	void Draw(const UWorld& World, const UDreamCityData& City, const FVector& View, const double Reach)
	{
		const FDreamCityInteractionData& Data = City.Interaction;
		TArray<int32> Near;
		DreamCity::Interaction::FindItems(Data, View, Reach, 1e7, 1e7, [](const int32) { return true; }, 0, Near);
		TArray<FDreamCitySpot> Spots;
		for (const int32 Item : Near)
		{
			const uint16 Flags = Data.Items.Flags[Item];
			if (Flags & (DreamCity::Interaction::ItemFlags::Reacts | DreamCity::Interaction::ItemFlags::Door))
			{
				const FBox Box = DreamCity::Interaction::WorldBox(Data, Item);
				DrawDebugBox(&World, Box.GetCenter(), Box.GetExtent(), Flags & DreamCity::Interaction::ItemFlags::Door ? DoorColour : ReactColour, false, -1.0f, SDPG_World, 1.0f);
			}
			Spots.Reset();
			DreamCity::Interaction::SpotsOf(Data, Item, Spots);
			for (const FDreamCitySpot& Spot : Spots)
			{
				const FVector Where = Spot.Transform.GetLocation();
				const FVector Ahead = Spot.Transform.GetUnitAxis(EAxis::X);
				const bool bLie = Spot.Kind == DreamCity::Interaction::Lie;
				const bool bUse = Spot.Kind == DreamCity::Interaction::Use;
				const EDreamCitySpotLook Look = Looks() ? Looks()(World, City, Item, Spot.Index) : EDreamCitySpotLook::Free;
				const FColor& Colour = Look == EDreamCitySpotLook::Reserved ? ReservedColour : Look == EDreamCitySpotLook::Used ? UsedColour
					: Look == EDreamCitySpotLook::Off ? OffColour : bLie ? LieColour : bUse ? UseColour : PointColour;
				// Its room: across its width, a hand's depth -- or a body's length lying.
				DrawPad(World, Where, Ahead, bLie ? Spot.Length : 20.0, bLie ? 50.0 : Spot.Width, Colour);
				DrawDebugDirectionalArrow(&World, Where, Where + Ahead * 30.0, 8.0f, Colour, false, -1.0f, SDPG_Foreground, 1.5f);
				for (const FVector& Side : Spot.Enter)
				{
					DrawDebugLine(&World, Where + Side * 15.0, Where + Side * 55.0, EnterColour, false, -1.0f, SDPG_Foreground, 1.0f);
				}
				if (Spot.bTouch)
				{
					DrawDebugPoint(&World, Spot.Touch, 6.0f, Colour, false, -1.0f, SDPG_Foreground);
				}
			}
		}
	}

	FTSTicker::FDelegateHandle Drawing;

	TAutoConsoleVariable<float> CVarDebugReach(TEXT("DreamCity.Interact.DebugReach"), 3000.0f,
		TEXT("How far from the view across the ground DreamCity.Interact.Debug draws the points of how a city's pieces are used, cm."));

	TAutoConsoleVariable<int32> CVarDebug(TEXT("DreamCity.Interact.Debug"), 0,
		TEXT("1 draws, each frame, the points near the view where every city's pieces are used -- seats, leans, lies, uses, stands, the sides they are come to from -- and the boxes of the pieces that react and of the doors; 0 draws none."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable* Variable)
		{
			if (Variable->GetInt() > 0 && !Drawing.IsValid())
			{
				Drawing = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
				{
					if (!GEngine)
					{
						return true;
					}
					for (const FWorldContext& Context : GEngine->GetWorldContexts())
					{
						UWorld* World = Context.World();
						FVector View;
						if (!World || !ViewOf(*World, View))
						{
							continue;
						}
						for (TActorIterator<ADreamCityActor> It(World); It; ++It)
						{
							if (It->City)
							{
								Draw(*World, *It->City, View, FMath::Max(CVarDebugReach.GetValueOnGameThread(), 100.0f));
							}
						}
					}
					return true;
				}));
			}
			else if (Variable->GetInt() <= 0 && Drawing.IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(Drawing);
				Drawing.Reset();
			}
		}));

	FAutoConsoleCommandWithWorld CommandReport(TEXT("DreamCity.Interact.Report"),
		TEXT("Says, of each city in the world, how many of its pieces are used and how -- points of each kind, pieces that react, are carried, are doors, points marked -- and how many stand to a cell of its items at the most and on the whole."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World)
			{
				return;
			}
			for (TActorIterator<ADreamCityActor> It(World); It; ++It)
			{
				if (It->City)
				{
					UE_LOG(LogDreamCity, Display, TEXT("%s"), *DreamCity::Interaction::Report(*It->City));
				}
			}
			if (WorldReport())
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *WorldReport()(*World));
			}
		}));
}

namespace DreamCity::Interaction
{
	void SetSpotLooks(FSpotLooks InLooks, FWorldReport InReport)
	{
		DreamCityInteractionDebugPrivate::Looks() = MoveTemp(InLooks);
		DreamCityInteractionDebugPrivate::WorldReport() = MoveTemp(InReport);
	}

	FString Report(const UDreamCityData& City)
	{
		const FDreamCityInteractionItems& Items = City.Interaction.Items;
		if (Items.Num() == 0)
		{
			return FString::Printf(TEXT("%s: none of its pieces is used%s"), *City.City, City.MadeVersion() < UDreamCityData::LatestVersion() ? TEXT(" (made before they were kept: bake it again)") : TEXT(""));
		}
		int32 Reacting = 0;
		int32 Carried = 0;
		int32 Doors = 0;
		int32 Marked = 0;
		TMap<FName, int32> Kinds;
		TArray<FDreamCitySpot> Spots;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			const uint16 Flags = Items.Flags[Item];
			Reacting += (Flags & ItemFlags::Reacts) ? 1 : 0;
			Carried += (Flags & ItemFlags::Carried) ? 1 : 0;
			Doors += (Flags & ItemFlags::Door) ? 1 : 0;
			Marked += (Flags & ItemFlags::Marked) ? 1 : 0;
			Spots.Reset();
			SpotsOf(City.Interaction, Item, Spots);
			for (const FDreamCitySpot& Spot : Spots)
			{
				++Kinds.FindOrAdd(Spot.Kind);
			}
		}
		Kinds.KeySort([](const FName A, const FName B) { return A.LexicalLess(B); });
		FString Points;
		for (const TPair<FName, int32>& Kind : Kinds)
		{
			Points += FString::Printf(TEXT("%s%d %s"), Points.IsEmpty() ? TEXT("") : TEXT(", "), Kind.Value, *Kind.Key.ToString());
		}
		int32 Most = 0;
		for (int32 Cell = 0; Cell < Items.Cells.Num(); ++Cell)
		{
			Most = FMath::Max(Most, Items.CellStarts[Cell + 1] - Items.CellStarts[Cell]);
		}
		return FString::Printf(TEXT("%s: %d items of %d kinds -- points %s; %d react, %d carried, %d doors, %d of them marked by grammars -- in %d cells of %.0f m, %d at the most, %.1f on the whole; a point stands at most %.0f cm from its item"),
			*City.City, Items.Num(), City.Interaction.Templates.Num(), Points.IsEmpty() ? TEXT("none") : *Points, Reacting, Carried, Doors, Marked, Items.Cells.Num(), Items.CellSize / 100.0,
			Most, Items.Cells.IsEmpty() ? 0.0 : static_cast<double>(Items.Num()) / Items.Cells.Num(), Items.Reach);
	}
}
