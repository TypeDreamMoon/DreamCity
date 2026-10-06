// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLayoutTypes.h"

/**
 * The identity sidecar, <city>.dcid.json: for every identity a compile made, its recipe, its kind, whether it is
 * position-anchored, and what it belongs to. The editor and CI read it to explain an identity; the cooked game
 * never sees it.
 *
 *   {
 *     "format": "dreamcity-identities",
 *     "version": 1,
 *     "city": "DC:city:4ac33122a1991084",
 *     "identities": [
 *       { "id": "DC:edge:274e34a3379ebe73", "kind": "edge", "recipe": "edge(DC:source:...)",
 *         "positionAnchored": false, "parent": "DC:source:..." },
 *       ...
 *     ]
 *   }
 *
 * Identities are written by kind, then value; "parent" only where there is one. The same records give the
 * same bytes.
 */
namespace DreamCity
{
	DREAMCITYELEMENTS_API FString WriteIdentitySidecar(const FDreamCityId& City, TConstArrayView<FDreamCityIdentityRecord> Identities);

	DREAMCITYELEMENTS_API bool SaveIdentitySidecar(const FString& Path, const FDreamCityId& City, TConstArrayView<FDreamCityIdentityRecord> Identities);
}
