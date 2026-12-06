// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityExpr.generated.h"

class FDreamCityRandom;

/**
 * Expressions are values, the same in a city and in a building: arithmetic, comparisons, a few functions, and draws
 * from ranges and distributions. What a name means -- lot.height, scope.size.x, block.area, dist(Arterial) --
 * depends on where the expression is evaluated, so the evaluator asks the place it runs in, its host, for those, and
 * for the random stream its draws come from.
 *
 * Operands are evaluated left to right, explicitly: two draws in one expression come out of the stream in the same
 * order on every compiler.
 */
UENUM()
enum class EDreamCityExprOp : uint8
{
	/** Value. */
	Constant,
	/** Index: a grammar const. */
	Const,
	/** Name: lot.<Name>. */
	LotValue,
	/** Index: the axis of scope.size. */
	ScopeSize,
	ScopeIndex,
	ScopeCount,
	ScopeFirst,
	ScopeLast,
	ScopeLevel,
	/** Name: whether the footprint edge under the scope carries this tag. */
	EdgeTag,
	/** Index: whether the footprint edge under the scope is of this face category. */
	EdgeCategory,
	/** Name: a kit slot; Index: the axis of its size. */
	KitSize,
	Negate,
	Not,
	Add,
	Subtract,
	Multiply,
	Divide,
	Less,
	LessEqual,
	Greater,
	GreaterEqual,
	Equal,
	NotEqual,
	And,
	Or,
	/** A ? B : C. */
	Select,
	/** A uniform draw in [A, B); with C, the draw u is shaped as u^C before scaling (a skew). */
	Range,
	/** A draw with median A and log-spread B. */
	LogNormal,
	Minimum,
	Maximum,
	/** A clamped to [B, C]. */
	Clamp,
	/** A + (B - A) * C. */
	Lerp,
	Floor,
	Ceil,
	Round,
	Abs,
	/** Name: block.<Name> -- area, x, y. */
	BlockValue,
	/** The city's noise field where the expression is evaluated, in [0, 1]: A its scale, B its octaves (1 without),
	 *  C a seed of its own (0 without). */
	Noise,
	/** Name: how far it is to the nearest road of that class, or to the named line or area. */
	Distance,
	/** Name: whether it lies inside the named area, or inside a named line that closes on itself. */
	Inside,
	/** Name: whether it lies east (towards +X) of the named line: a line through it parallel to X meets the named line
	 *  to the west of it and not to the east. */
	East,
	/** Name: the same, the other way round. */
	West,
	/** Name: how far a fill's frame turns, degrees, to run along the nearest road of that class, or the named line,
	 *  where the expression is evaluated: a fill's Turn or Orient. */
	Follow,
	/** How high the ground is where it is evaluated, from 0 at the city's lowest street to 1 at its highest. */
	Highest,
	/** How near the city's centre it is, from 0 at its farthest to 1 at the centre. */
	Center,
	/** Name: road.<Name>, in a street profile -- width, sidewalk, lanes, forward, backward, median, length, layer. */
	RoadValue,
	/** Name: how much of the city's paint layer of that name lies where it is evaluated, from 0 to 1. */
	Paint,
	/** How high the bottom of the scope's box stands over the lot's base -- in a street profile, over the road. */
	ScopeElevation,
	/** How far the scope's polygon reaches in from its edges at most: the radius of the largest circle it holds. */
	ScopeInradius,
	/** Name: field.<Name>, in a street or corner profile -- the city's field there (IDreamCityFields). Index: where in
	 *  the scope's box: 0 its middle, 1 the most along its Y, 2 the least. */
	Field,
	/** Index: how far the outline turns where the face the scope is of begins (0) or ends (1), degrees: 90 at a square
	 *  outside corner, -90 at an inside one; 0 for a scope that is of no side face or edge. */
	EdgeTurn,
	/** Index: near.<what> -- how far in plan the middle of the scope's box lies from the nearest of what EDreamCityNear names
	 *  (IDreamCityNodes), cm: in a street, corner or gore profile laid on the road, in a grammar of open ground or of yards
	 *  where it stands. */
	Near,
	/** dist.<Name>, from the middle of the scope's box: in a grammar, how far in plan to the nearest edge of the lot of a
	 *  face category (Index) or carrying a tag (Name, Index INDEX_NONE); in a profile, how far across to the nearer kerb
	 *  (Name kerb) or street line (Name line). */
	ScopeDistance,
	/** Name: the field season.<Season> -- 1 where the city is dressed for that season, 0 where it is dressed for another (City.md,
	 *  Seasons) -- read as field.<Name> is; 0, unsaid, in a city dressed for none. */
	Season,
	/** vista, from the middle of the scope's box, where near.* reads: how long a straight run of street looks at it, cm
	 *  (IDreamCityNodes::Vista). */
	Vista,
	/** How far, in all, the outline under a scope on a face round a bend turns in -- at inside corners -- at its corners within
	 *  the scope's length, degrees: 0 for a scope on a straight face, or round a bend that only turns out. */
	ScopeBendIn,
	/** How far the shape of the block asked about comes to the named road class, line or area at its nearest, cm: 0 where it
	 *  reaches it, or reaches inside the named area; where there is no shape, Distance's. touches(Name, d) is it under d. */
	Reach,
};

/** One node of an expression tree. Expressions share one node array; A, B and C index into it. */
USTRUCT()
struct DREAMCITYCORE_API FDreamCityExprNode
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityExprOp Op = EDreamCityExprOp::Constant;

	UPROPERTY()
	double Value = 0;

	UPROPERTY()
	FName Name;

	UPROPERTY()
	int32 Index = 0;

	UPROPERTY()
	int32 A = INDEX_NONE;

	UPROPERTY()
	int32 B = INDEX_NONE;

	UPROPERTY()
	int32 C = INDEX_NONE;
};

/** Where an expression is evaluated: what its names mean there, and the stream its draws come from. */
class IDreamCityExprHost
{
public:
	virtual ~IDreamCityExprHost() = default;

	/** An operation the evaluator does not know by itself: a named value, a lookup, noise. Arg evaluates one of the
	 *  node's operands. Unknown operations are 0. */
	virtual double Leaf(const FDreamCityExprNode& Node, TFunctionRef<double(int32 Operand)> Arg) = 0;

	virtual FDreamCityRandom& Random() = 0;

	/** A division by zero; the evaluator goes on with 0. */
	virtual void DivisionByZero()
	{
	}
};

namespace DreamCity
{
	/** The value of the expression rooted at Index; 0 for none. */
	DREAMCITYCORE_API double Evaluate(TConstArrayView<FDreamCityExprNode> Nodes, int32 Index, IDreamCityExprHost& Host);
}

/** Builds expressions in code, for tests and for front ends: each call adds a node and returns its index. */
class DREAMCITYCORE_API FDreamCityExprBuilder
{
public:
	explicit FDreamCityExprBuilder(TArray<FDreamCityExprNode>& InNodes)
		: Nodes(InNodes)
	{
	}

	int32 Constant(double Value);
	int32 Named(EDreamCityExprOp Op, FName Name, int32 Index = 0);
	int32 Op(EDreamCityExprOp Op, int32 A, int32 B = INDEX_NONE, int32 C = INDEX_NONE);

	/** A uniform draw between two constants. */
	int32 Range(double Low, double High, double Skew = 1.0);

	/** noise(Scale, Octaves) as a value in [0, 1]. */
	int32 Noise(double Scale, int32 Octaves = 1);

private:
	TArray<FDreamCityExprNode>& Nodes;
};
