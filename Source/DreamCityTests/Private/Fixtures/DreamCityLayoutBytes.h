// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityBuiltCity;
struct FDreamCityLayout;
struct FDreamCityStreets;

namespace DreamCityTests
{
	/** A digest of the bytes of the shaped streets, every field in order: they are not reflected, so reflection cannot
	 *  write them. */
	uint64 StreetsHash(const FDreamCityStreets& Streets);

	/** A digest of the bytes of a layout: what reflection writes of it, and its streets. Two layouts are the same to the
	 *  bit when these are. */
	uint64 LayoutHash(const FDreamCityLayout& Layout);

	/** A digest of the bytes of what a built city holds besides its layout: the buildings grown on its lots, its dressed
	 *  streets and its diagnostics. */
	uint64 BuildingsHash(const FDreamCityBuiltCity& Built);
}
