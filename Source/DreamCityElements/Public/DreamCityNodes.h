// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarVM.h"

struct FDreamCityLayout;
struct FDreamCityRoadClass;

/**
 * What a profile or a grammar of open ground or of yards reads as near.<what> (IDreamCityNodes): how far a place is from the
 * city's ways out of its buildings, its crossings, its stops, its junctions and its stations' ways down, all made before its
 * streets are dressed; and as vista, how long a straight run of street looks at it. Built once for a city; read from any
 * thread.
 *
 * The ends of the views down the streets: where each road ends at a junction or a dead end, its straight run back from
 * there -- as long as its way turns no more than VistaTurn, up to VistaRun -- looks on along that way, and the first outline
 * of a lot it meets within VistaReach -- a building's, a square's, a park's -- is the end of that view, weighted by the run:
 * the frontage across a T, beyond a bend, at a dead end's foot, a square at a street's end. A road that goes on through the
 * junction as straight ends no view there. And each corner of a junction, where its two street lines meet, is seen across
 * it, weighted half the longest run that comes to that junction (the Classes give the corners; with none there are none).
 */
class DREAMCITYELEMENTS_API FDreamCityNodes final : public IDreamCityNodes
{
public:
	FDreamCityNodes(const FDreamCityLayout& Layout, bool bKeepRight, TConstArrayView<FDreamCityRoadClass> Classes = {});

	virtual double Near(EDreamCityNear What, const FVector& Point, int32 Layer) const override;
	virtual double Vista(const FVector& Point, int32 Layer) const override;

	bool IsEmpty() const;

	/** How far back a street's straight run is measured, cm; how far on from its end its view looks for an outline, cm; how
	 *  far its way may turn and still run straight on, degrees. */
	static constexpr double VistaRun = 30000.0;
	static constexpr double VistaReach = 6000.0;
	static constexpr double VistaTurn = 10.0;

private:
	/** One thing near which a place is measured: a line or a ring, on a layer. */
	struct FThing
	{
		TArray<FVector2D> Points;
		bool bRing = false;
		int32 Layer = 0;
		FBox2D Box = FBox2D(ForceInit);
	};

	struct FKind
	{
		TArray<FThing> Things;
		TMap<FIntPoint, TArray<int32>> Squares;
	};

	void Add(EDreamCityNear What, TArray<FVector2D> Points, bool bRing, int32 Layer);

	/** The end of a view down a street: where, its weight, its layer. */
	struct FVistaEnd
	{
		FVector2D At = FVector2D::ZeroVector;
		double Weight = 0.0;
		int32 Layer = 0;
	};

	void AddVistas(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes);

	FKind Kinds[static_cast<int32>(EDreamCityNear::Station) + 1];
	TArray<FVistaEnd> Vistas;
	TMap<FIntPoint, TArray<int32>> VistaSquares;
};
