// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"

// Every identity recipe of the layout, in one place. Each recipe hashes fields only and leaves the builder's
// parent slot empty, as the pinned parent-edge recipe does: one convention for the whole layer, so a recipe
// read back from the sidecar can be rebuilt without knowing which input sat in the slot.

namespace DreamCityIds
{
	struct FMade
	{
		FDreamCityId Id;
		FString Recipe;
	};

	/** H(Source, guid). */
	FMade Source(const FGuid& Guid, bool bRecord);

	/** H(Edge, source). */
	FMade ParentEdge(const FDreamCityId& Source, bool bRecord);

	/** H(Node, edge, "start" | "end"). */
	FMade EndNode(const FDreamCityId& Edge, bool bStart, bool bRecord);

	/** H(Node, smaller, larger, k): two parent edges meet. */
	FMade CrossingNode(const FDreamCityId& A, const FDreamCityId& B, int32 Ordinal, bool bRecord);

	/** H(Node, edge, edge, k): a road crossing itself. */
	FMade SelfCrossingNode(const FDreamCityId& Edge, int32 Ordinal, bool bRecord);

	/** H(Node, {parent edges}), with k appended only when several nodes share the set (INDEX_NONE otherwise). */
	FMade JunctionNode(TConstArrayView<FDreamCityId> Parents, int32 Ordinal, bool bRecord);

	/** H(Edge, parent edge, smaller node, larger node), k appended only when the parent edge has several
	 *  sub-edges between the same two nodes. */
	FMade SubEdge(const FDreamCityId& Parent, const FDreamCityId& NodeA, const FDreamCityId& NodeB, int32 Ordinal, bool bRecord);

	/** H(Face, {boundary parent edges}), k appended only when several blocks share the set. */
	FMade Face(TConstArrayView<FDreamCityId> Parents, int32 Ordinal, bool bRecord);

	/** H(Face, {boundary parent edges}, {corner junctions}), for a block sharing its parent edges with others: told apart
	 *  by the junctions where its boundary turns from one parent edge to another; k appended only when several of them
	 *  share those too. */
	FMade Face(TConstArrayView<FDreamCityId> Parents, TConstArrayView<FDreamCityId> Corners, int32 Ordinal, bool bRecord);

	/** H(Lot, face, frontage parent edge, k). */
	FMade FrontageLot(const FDreamCityId& Face, const FDreamCityId& Edge, int32 Ordinal, bool bRecord);

	/** H(Lot, face, "inner", k). */
	FMade InnerLot(const FDreamCityId& Face, int32 Ordinal, bool bRecord);

	/** H(Lot, face, "whole", frontage parent edge, k), and H(Lot, face, "whole", "inner", k) for a part that faces no street:
	 *  a part of a block taken whole -- reserved for one grammar, or a field -- which is no lot a cut block would make. */
	FMade WholeLot(const FDreamCityId& Face, const FDreamCityId& Edge, int32 Ordinal, bool bRecord);

	/** H(Lot, building, "piece", k): a piece of a building a way passes through, cut from its lot; and H(Lot, piece, "over"),
	 *  the piece over the way of the piece under it. */
	FMade LotPiece(const FDreamCityId& Building, int32 Ordinal, bool bRecord);
	FMade LotOver(const FDreamCityId& Piece, bool bRecord);

	/** H(Lot, lot, "yard", cell, k): a yard of a lot, by the cell round its building it lies in first and its order there;
	 *  H(Lot, lot, "yard", "whole"): all of a lot nothing is built on (DreamCityYards.h). */
	FMade Yard(const FDreamCityId& Lot, int32 Cell, int32 Ordinal, bool bRecord);
	FMade WholeYard(const FDreamCityId& Lot, bool bRecord);

	/** H(Lot, point, "way"), k appended for the pieces after the first: the ground a building's way out takes. */
	FMade Way(const FDreamCityId& Point, int32 Ordinal, bool bRecord);

	/** H(Lot, block, "open land", k): a piece of a block's land no lot holds, k by its centroid quantised to a metre. */
	FMade OpenLand(const FDreamCityId& Block, int32 Ordinal, bool bRecord);

	/** H(Lot, "span", smaller lot, larger lot): the piece of a building over a street, joining two lots across it. */
	FMade LotSpan(const FDreamCityId& A, const FDreamCityId& B, bool bRecord);

	/** H(Party, smaller lot, larger lot, k). */
	FMade Party(const FDreamCityId& A, const FDreamCityId& B, int32 Ordinal, bool bRecord);

	/** H(Street, anchor): the parent edges a name runs along, by the one it is known by (DreamCityNamedStreets.h). */
	FMade Street(const FDreamCityId& Anchor, bool bRecord);

	FDreamCityIdentityRecord Record(const FMade& Made, const FDreamCityId& Parent = FDreamCityId(), bool bPositionAnchored = false);

	/** Appends an error for every identity two records share. */
	void FindCollisions(TConstArrayView<FDreamCityIdentityRecord> Records, TArray<FDreamCityDiagnostic>& Diagnostics);
}
