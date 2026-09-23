// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// The baseline chain: road centrelines in, blocks and lots out, built only from stock PCGEx elements --
// Path : To Clusters (fusing the roads and splitting them where they cross or touch), Pathfinding : Find
// All Cells (the blocks), Clipper2 : Offset (each block inset by half a road width, the crudest lot). It is
// the reference DreamCity's own layout stages are measured against, and the harness the junction cases run
// through before DreamCity shapes junctions itself.

namespace DreamCityTests
{
	using FPolygon2 = TArray<FVector2D>;

	struct FBaselineInput
	{
		/** Names the golden file: Tests/Baseline/<Name>.json under the plugin. */
		FString Name;

		/** Road centrelines as drawn, in centimetres, world XY; nothing fused or split yet. */
		TArray<FPolygon2> Roads;

		/** Per road, whether it is a closed loop. Missing entries mean open. */
		TArray<bool> ClosedRoads;

		/** Blocks are inset by this to make lots. */
		double RoadHalfWidth = 600.0;

		/** Road ends closer than this fuse, and a road end this close to another road joins it. */
		double FuseTolerance = 50.0;
	};

	struct FBaselineResult
	{
		bool bCompleted = false;
		FString Failure;
		TArray<FPolygon2> Blocks;
		TArray<FPolygon2> Lots;
		double Seconds = 0;
	};

	FBaselineResult RunBaselineChain(const FBaselineInput& Input);

	/** Each polygon rotated to start at its smallest vertex (X, then Y), and the polygons sorted by that
	 *  vertex, then by size: the same shapes compare equal whatever order they came out in. Winding is kept. */
	FBaselineResult Canonical(const FBaselineResult& Result);

	/** Bit-for-bit equality, polygon order and starting vertices included. */
	bool AreBitIdentical(const FBaselineResult& A, const FBaselineResult& B, FString& OutDifference);

	/** Equality within a distance tolerance in centimetres, after both sides are made canonical. */
	bool AreWithinTolerance(const FBaselineResult& Expected, const FBaselineResult& Actual, double Tolerance, FString& OutDifference);

	FString ToJson(const FBaselineResult& Result);
	bool FromJson(const FString& Json, FBaselineResult& OutResult, FString& OutError);

	/** Shoelace area in X/Y terms. Find All Cells returns blocks with a positive area, the opposite winding
	 *  to the enumerator's raw faces (see the planar face tests); Clipper2 keeps it. */
	double SignedArea(const FPolygon2& Polygon);

	/** Tests/Baseline under the plugin's directory. */
	FString BaselineDirectory();
}
