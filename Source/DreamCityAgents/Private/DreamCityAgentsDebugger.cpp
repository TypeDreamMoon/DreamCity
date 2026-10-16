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
		Rules += (Rules.IsEmpty() ? TEXT("") : TEXT(", ")) + (Struct ? Struct->GetDisplayNameText().ToString() : TEXT("?"));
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
