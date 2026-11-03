// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDoorComponent.h"

UDreamCityDoorComponent::UDreamCityDoorComponent()
{
	ArrowSize = 1.5f;
	ArrowLength = 120.0f;
	bHiddenInGame = true;
	bIsEditorOnly = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArrowColor = FLinearColor(0.25f, 0.75f, 0.35f).ToFColor(true);
}

void UDreamCityDoorComponent::Colour()
{
	SetArrowColor(bGarage ? FLinearColor(0.85f, 0.55f, 0.15f) : FLinearColor(0.25f, 0.75f, 0.35f));
}

#if WITH_EDITOR
void UDreamCityDoorComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UDreamCityDoorComponent, bGarage))
	{
		Colour();
	}
}
#endif
