// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmartObjects.h"

#include "Annotations/SmartObjectSlotEntranceAnnotation.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityKit.h"
#include "GameplayTagsManager.h"
#include "Modules/ModuleManager.h"
#include "SmartObjectDefinition.h"
#include "WorldConditionQuery.h"
#include "WorldConditions/SmartObjectWorldConditionSchema.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, DreamCitySmartObjects)

DEFINE_LOG_CATEGORY(LogDreamCitySmartObjects);

namespace DreamCity::SmartObjects::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Spot, "DreamCity.Spot", "A point of a Dream City's someone uses, as a Smart Object's slot: of a kind the project has no tag of its own for.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Seat, "DreamCity.Spot.Seat", "A point of a Dream City's sat at, as a Smart Object's slot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lean, "DreamCity.Spot.Lean", "A point of a Dream City's leant at, as a Smart Object's slot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lie, "DreamCity.Spot.Lie", "A point of a Dream City's lain at, as a Smart Object's slot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Use, "DreamCity.Spot.Use", "A point of a Dream City's where something is used -- a machine, a bin, a door -- as a Smart Object's slot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Stand, "DreamCity.Spot.Stand", "A point of a Dream City's stood at, as a Smart Object's slot.");
}

const USmartObjectDefinition* UDreamCitySmartObjectDefinitions::Find(const FDreamCityInteractionTemplate& Template, const int32 Point) const
{
	const TObjectPtr<USmartObjectDefinition>* Found = Definitions.Find(DreamCity::SmartObjects::KeyOf(Template, Point));
	return Found ? Found->Get() : nullptr;
}

namespace DreamCity::SmartObjects
{
	FString KeyOf(const FDreamCityInteractionTemplate& Template, const int32 Point)
	{
		// A grammar's points have no kit nor slot: told apart by their kind.
		const FName Kind = Template.Interaction.Points.IsValidIndex(Point) ? Template.Interaction.Points[Point].Kind : NAME_None;
		return FString::Printf(TEXT("%s|%s|%d|%s"), *Template.Kit, *Template.Slot.ToString(), Point, *Kind.ToString().ToLower());
	}

	FGameplayTag TagOf(const FName Kind, bool& bKnown)
	{
		bKnown = true;
		const FString Word = Kind.ToString();
		const TPair<const TCHAR*, FGameplayTag> Known[] = {
			{ TEXT("Seat"), Tags::Seat }, { TEXT("Lean"), Tags::Lean }, { TEXT("Lie"), Tags::Lie }, { TEXT("Use"), Tags::Use }, { TEXT("Stand"), Tags::Stand } };
		for (const TPair<const TCHAR*, FGameplayTag>& Each : Known)
		{
			if (Word.Equals(Each.Key, ESearchCase::IgnoreCase))
			{
				return Each.Value;
			}
		}
		// A game's own word: its own tag where the project has one.
		const FGameplayTag Own = UGameplayTagsManager::Get().RequestGameplayTag(FName(*(TEXT("DreamCity.Spot.") + Word)), /*ErrorIfNotFound*/ false);
		bKnown = Own.IsValid();
		return bKnown ? Own : FGameplayTag(Tags::Spot);
	}

	USmartObjectDefinition* MakeDefinition(const FDreamCityInteractionTemplate& Template, const int32 Point, UObject* Outer, const FName Name)
	{
		if (!Template.Interaction.Points.IsValidIndex(Point))
		{
			return nullptr;
		}
		const FDreamCityKitPoint& Of = Template.Interaction.Points[Point];
		bool bKnown = true;
		const FGameplayTag Tag = TagOf(Of.Kind, bKnown);
		if (!bKnown)
		{
			UE_LOG(LogDreamCitySmartObjects, Warning, TEXT("DCI1020: %s's point %d is of the kind %s, which the project has no tag DreamCity.Spot.%s for: its slot is of DreamCity.Spot"),
				*KeyOf(Template, Point), Point, *Of.Kind.ToString(), *Of.Kind.ToString());
		}
		USmartObjectDefinition* Definition = NewObject<USmartObjectDefinition>(Outer ? Outer : GetTransientPackage(), Name, Outer ? RF_Public | RF_Standalone : RF_NoFlags);
		Definition->SetActivityTags(FGameplayTagContainer(Tag));
		FSmartObjectSlotDefinition& Slot = Definition->DebugAddSlot();
		// Its conditions, none, of the definition's schema -- the object's and the slot's -- as the editor gives a definition made
		// there: without one, each says as it is saved and loaded that it has none.
		const TSubclassOf<USmartObjectWorldConditionSchema> Schema = Definition->GetWorldConditionSchemaClass();
		Slot.SelectionPreconditions.SetSchemaClass(Schema);
		if (const FStructProperty* Object = FindFProperty<FStructProperty>(USmartObjectDefinition::StaticClass(), TEXT("Preconditions"));
			Object && Object->Struct == FWorldConditionQueryDefinition::StaticStruct())
		{
			Object->ContainerPtrToValuePtr<FWorldConditionQueryDefinition>(Definition)->SetSchemaClass(Schema);
		}
		Slot.Name = Of.Kind;
		Slot.ActivityTags.AddTag(Tag);
		UDreamCitySmartObjectBehavior* Behavior = NewObject<UDreamCitySmartObjectBehavior>(Definition);
		Behavior->Kind = Of.Kind;
		Behavior->Anim = Of.Anim;
		Behavior->Event = Of.Event;
		Slot.BehaviorDefinitions.Add(Behavior);
		// The slot where the object stands, as a point stands: X the way someone there faces, level. A way in each side it is come
		// to from, 60 cm out, facing the slot -- as the piece stands unturned: one turned or stretched comes to it much the same.
		const FVector Level(Of.Facing.X, Of.Facing.Y, 0.0);
		const FVector Ahead = Level.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
		const FMatrix Frame = FRotationMatrix::MakeFromXZ(Ahead, FVector::UpVector);
		TArray<FVector, TInlineAllocator<2>> Ways;
		for (const FVector& Way : Of.Enter)
		{
			const FVector Side = FVector(Way.X, Way.Y, 0.0).GetSafeNormal();
			if (!Side.IsZero())
			{
				Ways.AddUnique(Side);
			}
		}
		if (Ways.IsEmpty())
		{
			Ways.Add(Ahead);
		}
		for (const FVector& Way : Ways)
		{
			const FVector Local = Frame.InverseTransformVector(Way);
			FSmartObjectSlotEntranceAnnotation Entrance;
			Entrance.Offset = FVector3f(Local * 60.0);
			Entrance.Rotation = FRotator3f((-Local).Rotation());
			Entrance.bIsEntry = true;
			Entrance.bIsExit = true;
			Entrance.bTraceGroundLocation = false;
			Entrance.bCheckTransitionTrajectory = false;
			Slot.DefinitionData.Add(FSmartObjectDefinitionDataProxy::Make(Entrance));
		}
		Definition->Validate();
		return Definition;
	}

	void ForEachPoint(const UDreamCityData& City, TFunctionRef<void(const FDreamCityInteractionTemplate& Template, int32 Point, const FString& Key)> Do)
	{
		TSet<FString> Done;
		for (const FDreamCityInteractionTemplate& Template : City.Interaction.Templates)
		{
			for (int32 Point = 0; Point < Template.Interaction.Points.Num(); ++Point)
			{
				const FString Key = KeyOf(Template, Point);
				bool bAlready = false;
				Done.Add(Key, &bAlready);
				if (!bAlready)
				{
					Do(Template, Point, Key);
				}
			}
		}
	}
}
