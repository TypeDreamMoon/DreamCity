// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

struct FDreamCityCeiling;
struct FDreamCityLayout;
struct FDreamCityRoadSurface;
struct FDreamCitySurfaceMesh;

// What holds a raised road up. A raised road is drawn as a deck: its surfaces at its own height, a slab under them, and
// piers down to the ground at a spacing along it. The ground under it is the ground of the blocks and roads there,
// left as it is; a pier standing over a road is kept off the road's lanes where it can be, a median being room enough.

/** One pier of a raised road. */
struct DREAMCITYELEMENTS_API FDreamCityPier
{
	/** The sub-edge it carries. */
	FDreamCityId SubEdge;

	/** Where it stands, at the height of the ground there, cm: under the deck's centreline, or a way on foot's column, where
	 *  its middle is walked under it, flush with one of its edges (DreamCity::PlacePiers). */
	FVector Foot = FVector::ZeroVector;

	/** The underside of the deck above it, cm. */
	double Top = 0;

	/** The way the road runs there, unit. */
	FVector2D Along = FVector2D(1.0, 0.0);

	/** The deck's width there, from street line to street line, cm. */
	double DeckWidth = 0;

	/** A way's for people on foot alone: a slender column, FootColumn square, and no cap. */
	bool bFoot = false;
};

namespace DreamCity
{
	/** How deep the slab under a raised road's surfaces is, cm. */
	inline constexpr double DeckThickness = 120.0;

	/** A raised way for people on foot alone -- a walkway, a stair, a bridge across a street -- is lighter: its slab this deep,
	 *  and it stands on columns this wide, square, cm. */
	inline constexpr double FootDeckThickness = 60.0;
	inline constexpr double FootColumn = 40.0;

	/** How deep the slab under a raised way is: a way on foot's, or a road's. */
	inline double DeckThicknessOf(const bool bFoot)
	{
		return bFoot ? FootDeckThickness : DeckThickness;
	}

	/** Whether every road that meets at a node is a way for people on foot alone, so its face stands as theirs do. */
	DREAMCITYELEMENTS_API bool OnFootOnly(const FDreamCityLayout& Layout, int32 Node);

	/** No pier is given where the underside of the deck is less than this above the ground, cm: there the road lies on it. */
	inline constexpr double LeastPierHeight = 250.0;

	/** A raised road stands on a deck on piers this high above the ground and more, cm; lower, and over no road of the ground,
	 *  it stands on a solid fill between walls. */
	inline constexpr double ElevatedHeight = 800.0;

	/** Lower than this over ground of the city's own, a raised road's fill is the ground's: the ground rises to it as an
	 *  embankment (FDreamCityFittedGround), cm. */
	inline constexpr double EmbankmentHeight = 400.0;

	/** A road's outer edges -- its street lines, or its kerbs where it has no sidewalk -- row by row at its surface's rows and
	 *  between them at most SunkenRowStep apart. */
	DREAMCITYELEMENTS_API void OuterRows(const FDreamCityRoadSurface& Road, TArray<FVector>& OutLeft, TArray<FVector>& OutRight);

	/** A raised road's outer edges, as OuterRows gives them, and what it stands on at each row. */
	struct FDreamCityRaisedRows
	{
		TArray<FVector> Left;
		TArray<FVector> Right;

		/** On a solid fill: its middle less than ElevatedHeight above the ground's own height there -- the ground the city's
		 *  .dct gives, else the land of the block, as a pier's foot is -- and the road, a row either side, over no road or
		 *  junction of the ground, which runs under a deck. Else on a deck. */
		TArray<bool> Solid;
	};

	/** For each sub-edge, in the network's order, its rows if it is a raised road; empty for one that is not. */
	DREAMCITYELEMENTS_API TArray<FDreamCityRaisedRows> RaisedRows(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ = TConstArrayView<double>());

	/**
	 * The piers of the raised roads, in the order of their sub-edges and along each. A road is given as many as its
	 * class's spacing asks (FDreamCityStreetClass::PierSpacing), evenly along the stretch of it that is drawn, the first and
	 * last half a span from its ends. BlockLandZ is the height the land of each block is drawn at, in the order of the
	 * layout's blocks, where the bake knows it; a pier outside every block stands on the ground road nearest it, and
	 * at 0 where there is none.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityPier> PlacePiers(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ = TConstArrayView<double>());

	/**
	 * Draws what holds the raised roads up into Out, a surface of the Viaduct kind: under each deck its slab, the
	 * underside and the edges, closed at a loose end, and the piers PlacePiers gives; where a road stands on a solid fill
	 * (SolidRows), a wall along each edge from the road down to the ground as it is drawn, an abutment across where the fill
	 * meets a deck, and a wall across a loose end. PlacePiers gives no pier where the road stands on a fill. Under a raised
	 * node's face, junction or taper, its underside, and along each of its edges no road carries on across, a face down to the
	 * underside. A parapet along every edge open to the air, the roads' and the nodes'.
	 */
	DREAMCITYELEMENTS_API void BakeViaducts(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out);

	/** A pier's panels of light: how far in from its column's edges and above the ground each keeps, how far below its cap
	 *  it stops, and how far proud of the column's face it stands, cm; none on a column shorter than PierLightLeast. */
	inline constexpr double PierLightInset = 25.0;
	inline constexpr double PierLightFoot = 60.0;
	inline constexpr double PierLightHead = 40.0;
	inline constexpr double PierLightProud = 2.0;
	inline constexpr double PierLightLeast = 300.0;

	/**
	 * Where the layout says PierLights, a panel of light on each of the four faces of the column of every pier holding a raised
	 * road (PlacePiers) or rail line (PlaceRailPiers) up, into Out, a surface of the LightPanel kind: PierLightInset in from
	 * the face's edges, from PierLightFoot above the ground to PierLightHead below the cap, PierLightProud proud of the face.
	 * None on a way on foot's slender column.
	 */
	DREAMCITYELEMENTS_API void BakePierLights(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out);

	/** How high a tunnel is from a sunken road's surface to the underside of its roof, and how thick the roof is, cm. A sunken
	 *  road this much and more below the ground is covered over; one less, but more than LeastCutDepth, is open to the sky
	 *  between walls; one less than that lies on the ground. */
	inline constexpr double TunnelHeadroom = 550.0;
	inline constexpr double TunnelRoof = 100.0;
	inline constexpr double LeastCutDepth = 30.0;

	/** How thick the walls of a sunken road are, cm. */
	inline constexpr double TunnelWall = 50.0;

	/** A sunken road is measured below the ground along its length at most this far apart, cm, and not only where its line
	 *  bends: a long straight one would otherwise be measured at its ends alone. */
	inline constexpr double SunkenRowStep = 500.0;

	/**
	 * Where the sunken roads are open to the sky: each stretch of a road below the ground by less than a tunnel's headroom and
	 * roof, as the ring of what it takes, its surface out to the outsides of its walls; and each cutting an underground rail
	 * line comes up through, out to the outsides of its walls (BakeRails). Each corner stands at the height of the floor
	 * there: the road's edge, or the line's middle. The ground is drawn without them. The ground is the ground as drawn:
	 * fitted to the streets on ground of the city's own, else BlockLandZ's.
	 */
	DREAMCITYELEMENTS_API TArray<TArray<FVector>> OpenCuts(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ);

	/**
	 * Draws what the sunken roads run between into Out, a surface of the Tunnel kind: along both edges of a road below the
	 * ground, a wall TunnelWall thick, up to the ground beside it where it is open to the sky -- its coping meeting the ground
	 * where OpenCuts cut it, its outside down to the ground where the ground is lower, a railing along it where it drops to
	 * the road -- and up to a roof where it is covered, closed outside; the roof's underside and its top; a portal over each
	 * mouth, from the roof up to the ground; a wall across where a road ends below the ground; and the roof over a covered
	 * junction and a wall round each of its corners, from the floor up to the roof. Into Lamps, where given, a surface of the Lamp kind: a row of lamps along the middle of each covered roof.
	 */
	DREAMCITYELEMENTS_API void BakeTunnels(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out,
		FDreamCitySurfaceMesh* Lamps = nullptr);

	/** The lamps along a tunnel's roof: how far apart they are, how long and how wide each is, and how far under the roof it
	 *  hangs, cm. */
	inline constexpr double LampSpacing = 600.0;
	inline constexpr double LampLength = 150.0;
	inline constexpr double LampWidth = 40.0;
	inline constexpr double LampDrop = 5.0;

	/**
	 * The columns under the decks: on a square grid the deck's spacing apart, centred on it, each a column's width and more within
	 * its edge, kept off the lanes and junction faces of the ground roads under it, and none where the deck's underside is less
	 * than LeastPierHeight above the ground. SubEdge is the deck; Top the underside of its slab.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityPier> PlaceDeckColumns(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ = TConstArrayView<double>());

	/**
	 * Draws what holds the decks up into Out, a surface of the Viaduct kind: each deck's slab, its underside and its edge; a
	 * parapet along the edge, open where a way on foot comes onto the deck across it; and the columns PlaceDeckColumns gives.
	 * The floor is the bake's to pave.
	 */
	DREAMCITYELEMENTS_API void BakeDecks(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out);

	/** The piers of the raised rail lines, as PlacePiers gives a raised road's, by the line's spacing; SubEdge is the line. */
	DREAMCITYELEMENTS_API TArray<FDreamCityPier> PlaceRailPiers(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ = TConstArrayView<double>());

	/** The surfaces a raised rail line is drawn into. */
	struct FDreamCityRailSurfaces
	{
		/** Its deck, the platforms' sides and its piers. */
		FDreamCitySurfaceMesh& Viaduct;

		/** Each track's bed, and its rails. */
		FDreamCitySurfaceMesh& Trackbed;
		FDreamCitySurfaceMesh& Rail;

		/** The stations' platforms' paving. */
		FDreamCitySurfaceMesh& Platform;

		/** An underground line's tunnel, and the lamps along its roof. */
		FDreamCitySurfaceMesh& Tunnel;
		FDreamCitySurfaceMesh& Lamp;
	};

	/**
	 * Draws the raised rail lines: each deck, its top, edges and underside, closed at an open line's ends; each track's bed
	 * and two rails on it, their tops DreamCity::RailTop above the deck; the stations' platforms along both sides of the
	 * deck; and the piers PlaceRailPiers gives.
	 */
	DREAMCITYELEMENTS_API void BakeRails(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, const FDreamCityRailSurfaces& Out);

	/**
	 * Into Out, what the raised ways and the tunnels make over the streets (DreamCityCeilings.h): each raised road's deck,
	 * row to row, DeckThickness deep under its surface, and each piece of a raised node's face under its lowest corner; each
	 * raised rail line's deck and its stations' platforms, likewise under the line's middle; and each tunnel's roof where it
	 * is covered, TunnelRoof deep from TunnelHeadroom over the road, a covered junction's too. BlockLandZ as BakeTunnels has it.
	 */
	DREAMCITYELEMENTS_API void AddCeilings(const FDreamCityLayout& Layout, TConstArrayView<double> BlockLandZ, TArray<FDreamCityCeiling>& Out);
}
