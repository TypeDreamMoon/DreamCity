// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "DreamCityId.h"
#include "DreamCityBlockadeCollision.generated.h"

class UBodySetup;
class UDreamCityData;
struct FDreamCityBlockade;
struct FKBoxElem;

/**
 * What keeps the player out of a city's blockades closed (City.md, Regions): a box for each blockade its world's region state
 * keeps closed (DreamCity::Regions::IsBlockadeClosed), the boxes of one body of its own, made again as the regions open and
 * shut (DreamCity::Regions::OnChanged). A blockade's props collide with nothing -- hidden, they would still -- so this is what
 * stops a pawn there.
 *
 * The boxes are of the channel DreamCity::Blockades::Channel and block pawns alone: what a pawn's capsule says to that channel
 * says whether it is stopped. A project naming an object channel DreamCityBlockade can have the player block it and the
 * game's other characters ignore it; without one they are of WorldDynamic, and stop every pawn that blocks that. The city's
 * own crowd keeps to the walk edges its blockades leave open (bBlockadesStopCrowd), and its people's capsules block nothing
 * but pawns: the boxes stop none of them either way. A Gate blockade with pieces -- a row of fare gates -- has no box: its
 * gates, locked, stop the way.
 *
 * It stands at the world's origin wherever it is attached, its boxes where the blockades are. It draws nothing, and takes no
 * part in the navigation: what is shut there is the navigation's own to mark.
 */
UCLASS(NotBlueprintable, ClassGroup = DreamCity, meta = (BlueprintSpawnableComponent = false))
class DREAMCITYELEMENTS_API UDreamCityBlockadeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UDreamCityBlockadeComponent();

	/** The city whose blockades it keeps; where none, its owning city actor's (ADreamCityActor::City). */
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityData> City;

	/** Its boxes made again: one for each of its city's blockades closed now in its world. In a game's world alone. */
	void Refresh();

	/** The blockades it has a box for now, in its city's order. */
	const TArray<FDreamCityId>& GetBoxed() const
	{
		return Boxed;
	}

	//~ UPrimitiveComponent
	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual bool ShouldCreatePhysicsState() const override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	UDreamCityData* CityOf() const;

	UPROPERTY(Transient)
	TObjectPtr<UBodySetup> Body;

	TArray<FDreamCityId> Boxed;
	FDelegateHandle Hearing;
};

namespace DreamCity::Blockades
{
	/** The name of the object channel a project may add for its blockades' boxes. */
	inline constexpr const TCHAR* ChannelName = TEXT("DreamCityBlockade");

	/** The object channel a project names ChannelName; WorldDynamic where it names none. */
	DREAMCITYELEMENTS_API ECollisionChannel Channel();

	/** Whether Blockade is stopped by a box of its own while closed: not a Gate with pieces, and with a width and a way across. */
	DREAMCITYELEMENTS_API bool HasBox(const FDreamCityBlockade& Blockade);

	/** Blockade's box, world cm as the blockade is: BlockadeDepth along its way, its Width across it, from its MinZ to its MaxZ. */
	DREAMCITYELEMENTS_API FKBoxElem BoxOf(const FDreamCityBlockade& Blockade);
}
