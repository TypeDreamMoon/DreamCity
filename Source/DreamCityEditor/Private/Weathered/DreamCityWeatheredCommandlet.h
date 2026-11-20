// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityWeatheredCommandlet.generated.h"

/**
 * Another pack's materials made to take the city's season and weather, the pack itself left as it is but for the meshes it is
 * asked to hook up (DreamCity::Weathering; Environment.md, Any mesh in the weather):
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityWeathered [-Props=<mesh>,<mesh>... | -PropsFolder=/Game/<folder>] [-LeafSlots=<slot>,...]
 *       [-Look=<MI>] [-Copies] [-Ground=<MI>,<MI>... [-Carriageway=<MI>,... [-Gutter=60]]] [-Meshes=<SM>,<SM>...]
 *       [-Foliage=<MI>,<MI>...] [-Leaves=<MI> -Autumn=<Parameter>=<#RRGGBB or number>,...] [-Out=/Game/DreamCity/Weathered] [-DryRun]
 *
 * Props, or every static and skeletal mesh in PropsFolder and the folders in it: each slot's material copied -- a slot of
 * leaves (its name ending with Leaves, one of LeafSlots, or its root shaded as two-sided foliage) as a plant's, following the
 * season as Look does (unless said, the library's street tree MI_Leaves); every other as an upright piece's, taking the weather
 * as its normal faces the sky, a parameter Weathered saying how much -- and the mesh's slots given the copies, unless
 * -Copies, which leaves the meshes as they are and says each one's slots for a kit's Materials. Only the project's own
 * meshes, under /Game; a slot whose material takes the weather already is left as it is, so run again it changes nothing.
 *
 * Ground's copies take the season too, before the weather: MF_DreamCitySeason as a ground's, fallen leaves gathering on them
 * as the world's season says -- LitterAmount, LitterTint and LitterRoughness -- but a decal's, which takes the weather alone. A
 * ground also named in Carriageway is a road's: its copy sets Gutter, the leaves only within that many centimetres of a kerb.
 * Meshes: the materials on each mesh's slots copied to take the weather alone, and the copies said slot by slot, for a kit's
 * Materials. Foliage: each plant instance's chain copied as <name>_Seasoned, the instance's copy setting the season's
 * parameters as Look does. Leaves: MI_<name>_Autumn in Out, a child of the given instance but for the parameters Autumn sets,
 * a vector by its sRGB colour, a scalar by its number.
 *
 * DryRun (or Inspect): says what each would do -- each chain, what each instance sets and what the root takes; how each prop's
 * slot would be hooked up -- and writes nothing. Run again, it writes the same packages over, and saves only those. It fails
 * when the library's functions do not load, when a root draws by material attributes, or when a package does not save.
 */
UCLASS()
class UDreamCityWeatheredCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityWeatheredCommandlet();
	virtual int32 Main(const FString& Params) override;
};
