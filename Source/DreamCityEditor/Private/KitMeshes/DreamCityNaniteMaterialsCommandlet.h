// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityNaniteMaterialsCommandlet.generated.h"

/**
 * Another pack's materials made fit to draw the library's Nanite meshes, the pack left as it is (Kits.md, A pack's material on a
 * Nanite mesh):
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityNaniteMaterials -Materials=<material>,<material>... [-Out=/Game/DreamCity/Nanite] [-DryRun]
 *
 * A game drops a material from a Nanite mesh when it was not made to be used with Nanite -- "missing usage flag Nanite" in its
 * log, the whole component then drawn without Nanite, and a mirrored instance of it inside out. For each material, an instance
 * of it, <name>_Nanite in Out, that is the same but for its usage, which it says: Nanite, as its parent's otherwise. A kit then
 * names the instance where it named the material. A material used with Nanite already is said and left out.
 *
 * DryRun says what it would make and writes nothing. Run again, it writes the same packages over. It fails when a material
 * does not load, when an instance is not used with Nanite once made, or when a package does not save.
 */
UCLASS()
class UDreamCityNaniteMaterialsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityNaniteMaterialsCommandlet();
	virtual int32 Main(const FString& Params) override;
};
