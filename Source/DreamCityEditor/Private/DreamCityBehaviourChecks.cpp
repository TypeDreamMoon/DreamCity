// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBehaviourChecks.h"

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentNodes.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityTrainBehaviour.h"
#include "DreamCityVehicleBehaviour.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditorData.h"
#include "StateTreeEditorModule.h"
#include "StateTreeEditorNode.h"
#include "StateTreeState.h"

namespace DreamCityBehaviourChecksPrivate
{
	/** The engine's Delay task, and what of it draws at random. */
	const TCHAR* const DelayTask = TEXT("/Script/StateTreeModule.StateTreeDelayTask");
	const FName RandomDeviation(TEXT("RandomDeviation"));

	/** Whether a node's struct, or one it derives from, carries Tag among its DreamStateTreeTags. */
	bool HasTag(const UStruct* Struct, const FStringView Tag)
	{
		for (const UStruct* Each = Struct; Each; Each = Each->GetSuperStruct())
		{
			TArray<FString> Tags;
			Each->GetMetaData(TEXT("DreamStateTreeTags")).ParseIntoArray(Tags, TEXT(";"));
			if (Tags.ContainsByPredicate([Tag](const FString& One) { return One.TrimStartAndEnd() == Tag; }))
			{
				return true;
			}
		}
		return false;
	}

	FString NameOf(const FStateTreeEditorNode& Node)
	{
		const UScriptStruct* Struct = Node.Node.GetScriptStruct();
		return Struct ? Struct->GetDisplayNameText().ToString() : TEXT("(none)");
	}

	FString PathOf(const UStateTreeState* State)
	{
		FString Path;
		for (const UStateTreeState* Each = State; Each; Each = Each->Parent)
		{
			Path = Path.IsEmpty() ? Each->Name.ToString() : Each->Name.ToString() + TEXT("/") + Path;
		}
		return Path;
	}

	/** Whether a state, or one above it, is entered only as near the players as an actor: a Tier condition of Near or up. */
	bool IsNearOnly(const UStateTreeState* State)
	{
		for (const UStateTreeState* Each = State; Each; Each = Each->Parent)
		{
			for (const FStateTreeEditorNode& Condition : Each->EnterConditions)
			{
				const FDreamCityTierCondition* Tier = Condition.Node.GetPtr<FDreamCityTierCondition>();
				const FDreamCityTierInstanceData* Data = Condition.Instance.GetPtr<FDreamCityTierInstanceData>();
				if (Tier && Data && !Tier->bInvert && Data->Min >= EDreamCityTier::Near)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** The tasks of a state. */
	void ForEachTask(const UStateTreeState& State, const TFunctionRef<void(const FStateTreeEditorNode&)> Visit)
	{
		for (const FStateTreeEditorNode& Task : State.Tasks)
		{
			Visit(Task);
		}
		if (State.SingleTask.Node.IsValid())
		{
			Visit(State.SingleTask);
		}
	}
}

TArray<DreamCityEditor::FBehaviourProblem> DreamCityEditor::CheckBehaviour(const UStateTreeEditorData& EditorData)
{
	using namespace DreamCityBehaviourChecksPrivate;
	TArray<FBehaviourProblem> Problems;
	const UDreamCityAgentSchema* Schema = Cast<UDreamCityAgentSchema>(EditorData.Schema);
	if (!Schema)
	{
		return Problems;
	}
	const auto Problem = [&Problems](const EMessageSeverity::Type Severity, const UStateTreeState* State, const FStateTreeEditorNode* Node, const TCHAR* Code, FString Message)
	{
		FBehaviourProblem& Added = Problems.AddDefaulted_GetRef();
		Added.Severity = Severity;
		Added.State = State;
		Added.Node = Node;
		Added.Code = Code;
		Added.Message = MoveTemp(Message);
	};
	static const FTopLevelAssetPath Delay(DelayTask);
	const auto CheckNode = [&](const UStateTreeState* State, const FStateTreeEditorNode& Node)
	{
		const UScriptStruct* Struct = Node.Node.GetScriptStruct();
		if (!Struct)
		{
			return;
		}
		if (UDreamCityAgentSchema::IsBarred(*Struct))
		{
			Problem(EMessageSeverity::Error, State, &Node, TEXT("DCT0001"), FString::Printf(
				TEXT("'%s' draws from randomness of its own, so the same seed would not make the same city: use Dream City's Chance."), *NameOf(Node)));
			return;
		}
		if (!Schema->IsStructAllowed(Struct))
		{
			Problem(EMessageSeverity::Error, State, &Node, TEXT("DCT0001"), FString::Printf(
				TEXT("'%s' is not for a behaviour of this kind of agent."), *NameOf(Node)));
			return;
		}
		if (Struct->GetStructPathName() == Delay)
		{
			const FProperty* Deviation = Node.Instance.GetScriptStruct() ? Node.Instance.GetScriptStruct()->FindPropertyByName(RandomDeviation) : nullptr;
			const FFloatProperty* AsFloat = CastField<FFloatProperty>(Deviation);
			if (AsFloat && AsFloat->GetPropertyValue_InContainer(Node.Instance.GetMemory()) > 0.0f)
			{
				Problem(EMessageSeverity::Error, State, &Node, TEXT("DCT0002"), FString::Printf(
					TEXT("'%s' has a random deviation, drawn from randomness of its own: use Dream City's Wait, whose deviation is the agent's."), *NameOf(Node)));
			}
		}
	};

	for (const FStateTreeEditorNode& Node : EditorData.Evaluators)
	{
		CheckNode(nullptr, Node);
	}
	for (const FStateTreeEditorNode& Node : EditorData.GlobalTasks)
	{
		CheckNode(nullptr, Node);
	}
	EditorData.VisitHierarchy([&](UStateTreeState& State, UStateTreeState* Parent)
	{
		ForEachTask(State, [&](const FStateTreeEditorNode& Task) { CheckNode(&State, Task); });
		for (const FStateTreeEditorNode& Node : State.EnterConditions)
		{
			CheckNode(&State, Node);
		}
		for (const FStateTreeEditorNode& Node : State.Considerations)
		{
			CheckNode(&State, Node);
		}
		for (const FStateTreeTransition& Transition : State.Transitions)
		{
			for (const FStateTreeEditorNode& Node : Transition.Conditions)
			{
				CheckNode(&State, Node);
			}
		}

		// A question is answered in the run it is asked in: nothing there may wait.
		const UStateTreeState* Asking = nullptr;
		for (const UStateTreeState* Each = &State; Each && !Asking; Each = Each->Parent)
		{
			if (Each->bHasRequiredEventToEnter && Each->RequiredEventToEnter.Tag.MatchesTag(DreamCity::Tags::Decide))
			{
				Asking = Each;
			}
		}
		ForEachTask(State, [&](const FStateTreeEditorNode& Task)
		{
			const UScriptStruct* Struct = Task.Node.GetScriptStruct();
			if (Asking && Struct && !HasTag(Struct, TEXT("Instant")))
			{
				Problem(EMessageSeverity::Error, &State, &Task, TEXT("DCT0003"), FString::Printf(
					TEXT("'%s' does not finish as it starts, and '%s' answers %s, which is answered at once: only tasks that do may be there."),
					*NameOf(Task), *PathOf(Asking), *Asking->RequiredEventToEnter.Tag.ToString()));
			}
			if (Struct && HasTag(Struct, TEXT("NeedsActor")) && !IsNearOnly(&State))
			{
				Problem(EMessageSeverity::Warning, &State, &Task, TEXT("DCT0004"), FString::Printf(
					TEXT("'%s' needs the agent's actor, which it has only near the players: put a Tier condition of Near or up on '%s' or a state above it."),
					*NameOf(Task), *PathOf(&State)));
			}
		});
		return EStateTreeVisitor::Continue;
	});
	return Problems;
}

bool UDreamCityAgentEditorSchema::HandlePostInternalCompile(const UE::StateTree::Compiler::FPostInternalContext& Context)
{
	FStateTreeCompilerLog& Log = Context.GetLog();
	bool bFine = true;
	for (const DreamCityEditor::FBehaviourProblem& Problem : DreamCityEditor::CheckBehaviour(*Context.GetEditorData()))
	{
		// By the state and the node it is on, for whoever shows the log to find them.
		FStateTreeCompilerLogStateScope Scope(Problem.State, Log);
		FStateTreeBindableStructDesc Item;
		if (Problem.Node)
		{
			Item.ID = Problem.Node->ID;
			Item.Struct = Problem.Node->Node.GetScriptStruct();
			Item.Name = Item.Struct ? Item.Struct->GetFName() : NAME_None;
		}
		Log.Report(Problem.Severity, Item, FString::Printf(TEXT("%s: %s"), *Problem.Code, *Problem.Message));
		bFine &= Problem.Severity != EMessageSeverity::Error;
	}
	return bFine;
}

void DreamCityEditor::RegisterBehaviourChecks()
{
	FStateTreeEditorModule& StateTree = FStateTreeEditorModule::GetModule();
	StateTree.RegisterEditorSchemaClass(UDreamCityVehicleSchema::StaticClass(), UDreamCityAgentEditorSchema::StaticClass());
	StateTree.RegisterEditorSchemaClass(UDreamCityPersonSchema::StaticClass(), UDreamCityAgentEditorSchema::StaticClass());
	StateTree.RegisterEditorSchemaClass(UDreamCityTrainSchema::StaticClass(), UDreamCityAgentEditorSchema::StaticClass());
}

void DreamCityEditor::UnregisterBehaviourChecks()
{
	// At exit the classes may be gone already, and the editor's StateTree with them.
	if (!UObjectInitialized())
	{
		return;
	}
	if (FStateTreeEditorModule* StateTree = FStateTreeEditorModule::GetModulePtr())
	{
		StateTree->UnregisterEditorSchemaClass(UDreamCityVehicleSchema::StaticClass());
		StateTree->UnregisterEditorSchemaClass(UDreamCityPersonSchema::StaticClass());
		StateTree->UnregisterEditorSchemaClass(UDreamCityTrainSchema::StaticClass());
	}
}
