// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "DreamCityStory.generated.h"

class UDreamCityData;
class UDreamCityInteractionSubsystem;
class UMaterialInterface;
class UStaticMesh;

namespace DreamCity::Story
{
	/** What a story's changes to a city's pieces are owned by in the world's interaction (Interaction.md, Pieces changed). */
	inline const FName Owner(TEXT("Story"));

	/**
	 * The pieces of City on the lot of the anchor named Anchor whose tags -- their slots' and their grammar's -- have Tag, nearest
	 * where the anchor stands first (City.md, Story pieces): what the bake kept of each anchor's lot (UDreamCityData::StoryPieces).
	 * None where City has no such anchor or its lot no such piece.
	 */
	DREAMCITYINTERACTION_API TArray<FDreamCityId> FindPieces(const UDreamCityData& City, FName Anchor, FName Tag);

	/** The nearest of them; an invalid identity where there is none. */
	DREAMCITYINTERACTION_API FDreamCityId FindPiece(const UDreamCityData& City, FName Anchor, FName Tag);

	/**
	 * Opens every door of City tagged gate on the lot of the anchor named Gate, the story's lock taken off it, or shuts it and
	 * locks it, the story's (Interaction.md, Doors): each through the interaction's SetGateOpen, Owner Story. How many doors it
	 * opened or shut, as they were or not. Each leaf kept over rounds (SetPieceKept): the story's from then on.
	 */
	DREAMCITYINTERACTION_API int32 SetGateOpen(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, FName Gate, bool bOpen);
}

/** What a game's story asks of the places its cities name for it (City.md, Story pieces): their pieces, and their gates. */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityStoryLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Whether the world's cities have a piece on the anchor named Anchor's lot tagged Tag (DreamCity::Story::FindPiece): the
	 *  nearest's identity, as text, in Piece. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Story", meta = (WorldContext = "WorldContext"))
	static bool FindStoryPiece(const UObject* WorldContext, FName Anchor, FName Tag, FString& Piece);

	/** Draws that piece as Mesh made of Materials -- Materials empty, the mesh's own -- owned by the
	 *  story until it is restored or a new round begins (UDreamCityInteractionSubsystem::ReskinPiece): a shop's window a game
	 *  writes on. Whether there is one to draw so. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Story", meta = (WorldContext = "WorldContext"))
	static bool ReskinStoryPiece(const UObject* WorldContext, FName Anchor, FName Tag, UStaticMesh* Mesh, const TArray<UMaterialInterface*>& Materials);

	/** Keeps that piece as it is over rounds, or no longer (UDreamCityInteractionSubsystem::SetPieceKept): a kiosk broken that
	 *  stays broken. Whether there is one to keep so. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Story", meta = (WorldContext = "WorldContext"))
	static bool KeepStoryPiece(const UObject* WorldContext, FName Anchor, FName Tag, bool bKept);

	/** Opens the gate of the anchor named Gate, or shuts and locks it (DreamCity::Story::SetGateOpen). How many doors it moved. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Story", meta = (WorldContext = "WorldContext"))
	static int32 SetGateOpen(const UObject* WorldContext, FName Gate, bool bOpen);
};
