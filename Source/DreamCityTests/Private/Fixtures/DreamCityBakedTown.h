// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "UObject/StrongObjectPtr.h"

class FAutomationTestBase;

namespace DreamCityTests
{
	/** The mesh the town's panels have, another one hands give a piece, and one that is not there. */
	extern const TCHAR* const PanelMesh;
	extern const TCHAR* const OtherMesh;
	extern const TCHAR* const GoneMesh;

	/**
	 * The small test town (DreamCityProjectFixture.h) baked with its panels meshed and what hands change: a lot let go
	 * of, one grown taller, a piece hidden, one moved, one given another mesh and one given a mesh that is not there.
	 */
	struct FBakedTown
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		TStrongObjectPtr<UDreamCityOverrides> Overrides;
		TStrongObjectPtr<UDreamCityData> Data;

		/** False, with the reason reported on the test, when the town does not compile. */
		bool Make(FAutomationTestBase& Test);
	};

	/** The same bits: rotation, translation and scale. */
	bool SameBits(const FTransform& A, const FTransform& B);

	/** Mesh for mesh, piece for piece: identities, lots and transforms to the bit. */
	bool SameGroups(TConstArrayView<FDreamCityInstanceGroup> A, TConstArrayView<FDreamCityInstanceGroup> B);

	/** Surface for surface: kind, material, and every vertex, texture coordinate and index. */
	bool SameSurfaces(TConstArrayView<FDreamCitySurfaceMesh> A, TConstArrayView<FDreamCitySurfaceMesh> B);
}
