// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentsDebugger.h"

#if WITH_GAMEPLAY_DEBUGGER

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBehaviour.h"
#include "GameFramework/Actor.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"

FDreamCityAgentsDebuggerCategory::FDreamCityAgentsDebuggerCategory()
{
	bShowOnlyWithDebugActor = true;
}

TSharedRef<FGameplayDebuggerCategory> FDreamCityAgentsDebuggerCategory::MakeInstance()
{
	return MakeShared<FDreamCityAgentsDebuggerCategory>();
}

void FDreamCityAgentsDebuggerCategory::CollectData(APlayerController* OwnerPC, AActor* DebugActor)
{
	const UDreamCityAgentsSubsystem* Agents = DebugActor ? UDreamCityAgentsSubsystem::Get(DebugActor) : nullptr;
	// What its traffic, crowd or trains say of it: where it goes, and the way there.
	TArray<FString> Lines;
	TArray<FVector> Way;
	if (Agents)
	{
		Agents->FindAgents<UActorComponent>([&](const UActorComponent& Each)
		{
			const IDreamCityBehaviourHost* Host = Cast<IDreamCityBehaviourHost>(&Each);
			return Host && Host->DescribeAgent(*DebugActor, Lines, Way);
		});
	}
	for (const FString& Line : Lines)
	{
		AddTextLine(Line);
	}
	for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
	{
		AddShape(FGameplayDebuggerShape::MakeSegment(Way[Index] + FVector(0.0, 0.0, 50.0), Way[Index + 1] + FVector(0.0, 0.0, 50.0), 4.0f, FColor(200, 170, 90)));
	}
	const FDreamCityBrain* Brain = Agents ? Agents->FindBrain(DebugActor) : nullptr;
	if (!Brain)
	{
		AddTextLine(TEXT("{grey}no Dream City behaviour"));
		return;
	}
	const FDreamCityAgent& Agent = Brain->Agent;
	AddTextLine(FString::Printf(TEXT("{white}%s {yellow}%d{white}, type %d, %s"), *UEnum::GetDisplayValueAsText(Agent.Kind).ToString(), Agent.Number, Agent.Type,
		*UEnum::GetDisplayValueAsText(Agent.Tier).ToString()));
	UActorComponent* Owner = Agent.Agents.Get();
	if (Owner && Brain->Tree)
	{
		FStateTreeReadOnlyExecutionContext Context(Owner, Brain->Tree.Get(), const_cast<FStateTreeInstanceData&>(Brain->Data));
		const FString States = FString::JoinBy(Context.GetActiveStateNames(), TEXT(" / "), [](const FName State) { return State.ToString(); });
		AddTextLine(FString::Printf(TEXT("{white}%s: {green}%s"), *Brain->Tree->GetName(), States.IsEmpty() ? TEXT("not running") : *States));
	}
	FString Rules;
	for (const FDreamCityRuleEntry& Entry : Brain->Mind.Rules)
	{
		const UScriptStruct* Struct = Entry.Rule.GetScriptStruct();
		// Its display name where the editor keeps one; a game has only its name.
#if WITH_EDITOR
		const FString Name = Struct ? Struct->GetDisplayNameText().ToString() : TEXT("?");
#else
		const FString Name = Struct ? Struct->GetName() : TEXT("?");
#endif
		Rules += (Rules.IsEmpty() ? TEXT("") : TEXT(", ")) + Name;
	}
	AddTextLine(FString::Printf(TEXT("{white}Rules: {yellow}%s"), Rules.IsEmpty() ? TEXT("none") : *Rules));
	if (Brain->Mind.Asked.IsValid())
	{
		AddTextLine(FString::Printf(TEXT("{white}Asked {yellow}%s{white}: %s"), *Brain->Mind.Asked.ToString(), Brain->Mind.bAnswered ? TEXT("answered") : TEXT("{red}not answered")));
	}
	if (Brain->Mind.Heard.Tag.IsValid())
	{
		AddTextLine(FString::Printf(TEXT("{white}Heard {yellow}%s{white} at %.1f s"), *Brain->Mind.Heard.Tag.ToString(), Brain->Mind.Heard.Time));
	}
}

#endif
