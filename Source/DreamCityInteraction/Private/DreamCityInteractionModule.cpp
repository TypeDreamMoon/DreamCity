// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"

class FDreamCityInteractionModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// The debug view colours a point by how the world's interaction says it stands, and the report says how many are held.
		DreamCity::Interaction::SetSpotLooks(
			[](const UWorld& World, const UDreamCityData& City, const int32 Item, const int32 Point)
			{
				const UDreamCityInteractionSubsystem* Interaction = World.GetSubsystem<UDreamCityInteractionSubsystem>();
				const int32 Source = Interaction ? Interaction->FindCity(City) : 0;
				if (Source == 0)
				{
					return EDreamCitySpotLook::Free;
				}
				// A door's ways through as off while it lets nobody in particular through from outside.
				if (Interaction->IsDoor(City, Item) && Interaction->IsDoorLocked(City, Item) != EDreamCityDoorAccess::Open)
				{
					return EDreamCitySpotLook::Off;
				}
				switch (Interaction->StateOf(FDreamCitySpotRef(Source, Item, Point)))
				{
				case EDreamCitySpotState::Reserved:
					return EDreamCitySpotLook::Reserved;
				case EDreamCitySpotState::Used:
				case EDreamCitySpotState::Blocked:
					return EDreamCitySpotLook::Used;
				case EDreamCitySpotState::Off:
					return EDreamCitySpotLook::Off;
				default:
					return EDreamCitySpotLook::Free;
				}
			},
			[](const UWorld& World)
			{
				const UDreamCityInteractionSubsystem* Interaction = World.GetSubsystem<UDreamCityInteractionSubsystem>();
				return Interaction ? Interaction->Report() : FString(TEXT("no interaction in this world: its points are nobody's"));
			});
		// The cells the cities draw, as they are drawn and go: where their pieces are, for those that change how they look.
		DreamCity::Drawn::SetHooks(
			[](const FDreamCityDrawnCell& Cell)
			{
				if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(Cell.Owner))
				{
					Interaction->CellDrawn(Cell);
				}
			},
			[](const UObject& Owner, const FIntPoint& Cell)
			{
				if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&Owner))
				{
					Interaction->CellGone(Owner, Cell);
				}
			});
	}

	virtual void ShutdownModule() override
	{
		DreamCity::Interaction::SetSpotLooks(nullptr, nullptr);
		DreamCity::Drawn::SetHooks(nullptr, nullptr);
	}
};

IMPLEMENT_MODULE(FDreamCityInteractionModule, DreamCityInteraction);
