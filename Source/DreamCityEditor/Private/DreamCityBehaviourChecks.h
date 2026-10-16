// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/TokenizedMessage.h"
#include "StateTreeEditorSchema.h"
#include "DreamCityBehaviourChecks.generated.h"

class UStateTreeEditorData;
class UStateTreeState;
struct FStateTreeEditorNode;

/**
 * How a behaviour of the city's agents is edited (DreamCityAgentSchema.h): compiled, it is checked for what the engine lets
 * through and a behaviour of the city's may not do, and fails to compile where it does it (DreamCityEditor::CheckBehaviour).
 */
UCLASS()
class UDreamCityAgentEditorSchema : public UStateTreeEditorSchema
{
	GENERATED_BODY()

public:
	virtual bool HandlePostInternalCompile(const UE::StateTree::Compiler::FPostInternalContext& Context) override;
};

namespace DreamCityEditor
{
	/** Something wrong with a behaviour: how wrong, in which state and on which node, where it is one's -- none for a
	 *  global one -- its code, DCT and a number, and what. */
	struct FBehaviourProblem
	{
		EMessageSeverity::Type Severity = EMessageSeverity::Error;
		const UStateTreeState* State = nullptr;
		const FStateTreeEditorNode* Node = nullptr;
		FString Code;
		FString Message;
	};

	/**
	 * What is wrong with a behaviour of the city's: a node its kind of agent may not use -- another kind's, or the engine's
	 * Random condition (DCT0001); a Delay with a random deviation (DCT0002); in a state that answers a question,
	 * DreamCity.Decide.*, or under one, a task that does not finish as it starts (DCT0003); and, a warning, a task that needs
	 * the agent's actor in a state without a Tier condition of Near or up on it or above it (DCT0004). Nothing for a tree of
	 * another schema.
	 */
	TArray<FBehaviourProblem> CheckBehaviour(const UStateTreeEditorData& EditorData);

	/** The behaviours of the city's agents are edited as UDreamCityAgentEditorSchema has them, while the editor runs. */
	void RegisterBehaviourChecks();
	void UnregisterBehaviourChecks();
}
