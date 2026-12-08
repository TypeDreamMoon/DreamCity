// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "DreamCityFar.generated.h"

class UDreamCityData;
enum class EDreamCitySurfaceKind : uint8;
struct FDreamCityGrammarMass;
struct FDreamCityRail;
struct FDreamCitySurfaceMesh;

// A city's far view (Far.md): out past the cells it draws, each building as a few upright boxes, its masses as its grammar
// left them -- a podium, a tower set back on it, a gatehouse -- drawn for the whole city at once, those in cells drawn now
// hidden.

/** What tops a building's mass as the far view draws it. */
UENUM()
enum class EDreamCityFarRoof : uint8
{
	Flat,
	/** A ridge along the box's X, the slopes down to its long sides. A hipped roof is drawn so too, from afar. */
	Gable,
};

/**
 * A run of a box's storeys alike as the far view draws them (Far.md, Its facades): Count storeys Height cm apart from Bottom
 * cm over the box's bottom, each Bay cm bays along its faces from where each face's first starts, each cell of them drawn as
 * its card -- where its windows are in it -- and lit at night as the window there would be.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityFarStoreys
{
	GENERATED_BODY()

	UPROPERTY()
	float Bottom = 0.0f;

	UPROPERTY()
	float Height = 0.0f;

	UPROPERTY()
	int32 Count = 0;

	/** Its card in its city's (UDreamCityData::FarCards). */
	UPROPERTY()
	int32 Card = INDEX_NONE;

	UPROPERTY()
	float Bay = 0.0f;

	/** Where along each face its first bay starts, cm, 0 to Bay. */
	UPROPERTY()
	FVector4f Phase = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);

	/** Which of the box's faces it has windows on, a bit each (DreamCity::Far::OnFace). */
	UPROPERTY()
	uint8 Faces = 0;

	/** Where in a cell a window's origin is, cm, along its face and up. */
	UPROPERTY()
	float PivotU = 0.0f;

	UPROPERTY()
	float PivotZ = 0.0f;
};

/**
 * A box's faces as the far view draws them (Far.md, Its facades), worked out by a bake from its building's windows
 * (DreamCity::Far::SetFacades): runs of storeys alike, bottom to top (UDreamCityData::FarStoreys), and what lights their
 * windows.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityFarFacade
{
	GENERATED_BODY()

	/** Its first run of storeys in its city's, and how many; INDEX_NONE where it has no window, drawn in bands. */
	UPROPERTY()
	int32 First = INDEX_NONE;

	UPROPERTY()
	int32 Runs = 0;

	/** How far in from its faces its windows' origins are, cm. */
	UPROPERTY()
	float Inset = 0.0f;

	/** How high the box's bottom stands over its lot's ground, cm: what a window's rise is from. */
	UPROPERTY()
	float RiseBase = 0.0f;

	/** What its storeys are for (DreamCity::Windows::Home, Office or Other); its shops', below ShopFront: their hours' code,
	 *  1 or more, DreamCity::Far::ShopsOfNoHours where they keep none, 0 where there are none. */
	UPROPERTY()
	float Use = 0.0f;

	UPROPERTY()
	float Hours = 0.0f;

	/** Its building's random, its windows' (their Light's Y). */
	UPROPERTY()
	float Random = 0.0f;
};

/** One box of a building's mass as the far view draws it: upright, turned about Z, world cm. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityFarMass
{
	GENERATED_BODY()

	/** The building's lot. */
	UPROPERTY()
	FDreamCityId Lot;

	/** The middle of its bottom. */
	UPROPERTY()
	FVector3f Base = FVector3f::ZeroVector;

	/** Half its size along its own X and Y. */
	UPROPERTY()
	FVector2f Half = FVector2f::ZeroVector;

	/** How far its X is turned from the world's, degrees. */
	UPROPERTY()
	float Yaw = 0.0f;

	/** From its bottom to its eaves. */
	UPROPERTY()
	float Height = 0.0f;

	UPROPERTY()
	EDreamCityFarRoof Roof = EDreamCityFarRoof::Flat;

	/** From its eaves to its ridge. */
	UPROPERTY()
	float RoofHeight = 0.0f;

	/** The cells, of the size its city's cells were baked at (UDreamCityData::FarMassCellSize), its footprint lies in: from
	 *  Cell, SpanX more along X and SpanY more along Y, 0 to DreamCity::Far::MostSpan each. Hidden where all of them are
	 *  drawn. */
	UPROPERTY()
	FIntPoint Cell = FIntPoint::ZeroValue;

	UPROPERTY()
	uint8 SpanX = 0;

	UPROPERTY()
	uint8 SpanY = 0;

	/** Its faces, as its windows say; none, of a box of no window or a city baked before they were kept. */
	UPROPERTY()
	FDreamCityFarFacade Facade;

	/** The rounds of a game it stands in (DreamCity::Rounds; Far.md, Rounds): none, every round. A building of pieces some of
	 *  which stand in some rounds alone is a box for each set of rounds it stands the same in. */
	UPROPERTY()
	uint8 Rounds = 0;
};

/** What a city's ground is, a square of it, as its far view draws it: nothing there, a road, a way people walk, green,
 *  water, a railway's bed, bare earth. */
UENUM()
enum class EDreamCityFarGroundKind : uint8
{
	None,
	Road,
	Walk,
	Green,
	Water,
	Track,
	Earth,
};

/**
 * A city's ground as its far view draws it (Far.md): a grid from Origin, Step cm a square, Width by Height squares; at each of
 * its corners, the height of the topmost ground there, row by row (Width + 1 by Height + 1), and of each square what that
 * ground is (EDreamCityFarGroundKind), row by row.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityFarGround
{
	GENERATED_BODY()

	UPROPERTY()
	FVector2D Origin = FVector2D::ZeroVector;

	UPROPERTY()
	double Step = 0.0;

	UPROPERTY()
	int32 Width = 0;

	UPROPERTY()
	int32 Height = 0;

	UPROPERTY()
	TArray<float> Heights;

	UPROPERTY()
	TArray<uint8> Kinds;

	bool IsEmpty() const { return Width <= 0 || Height <= 0 || Kinds.Num() != Width * Height || Heights.Num() != (Width + 1) * (Height + 1); }

	/** What a square is, by its column and row. */
	EDreamCityFarGroundKind KindAt(const int32 X, const int32 Y) const { return static_cast<EDreamCityFarGroundKind>(Kinds[Y * Width + X]); }

	/** How high a corner is, by its column and row. */
	float HeightAt(const int32 X, const int32 Y) const { return Heights[Y * (Width + 1) + X]; }
};

namespace DreamCity::Far
{
	/** How far apart the far view's ground is sampled, cm. */
	inline constexpr double GroundStep = 800.0;

	/** How many squares along a side the far view's ground has at most: a city larger is sampled more coarsely. */
	inline constexpr int32 MostGroundSide = 2048;

	/** What a surface of a kind is as ground, from afar: nothing where it is no ground -- a marking, a building, a wall, a
	 *  kerb, a lamp, words. */
	DREAMCITYELEMENTS_API EDreamCityFarGroundKind GroundKindOf(EDreamCitySurfaceKind Kind);

	/** A city's ground over Bounds, sampled every Step cm -- more coarsely where that would be more than MostGroundSide
	 *  squares along a side -- from its surfaces, world cm: the topmost ground at each corner and square's middle, a viaduct's
	 *  deck over the road under it. A corner with none is as high as the nearest that has some. */
	DREAMCITYELEMENTS_API FDreamCityFarGround GroundOf(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox2D& Bounds, double Step = GroundStep);

	/** The same, what is of a raised line of RaisedLines -- its deck, its piers, its platforms (DreamCity::Far::FRaisedLines) --
	 *  no ground: the far view draws it as it is (DreamCityFarResident.h), over the land under it. */
	DREAMCITYELEMENTS_API FDreamCityFarGround GroundOf(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox2D& Bounds, double Step, TConstArrayView<FDreamCityRail> RaisedLines);

	/** An upright box's footprint: its middle, half its size along its own X and Y, and how far its X is turned, degrees. */
	struct FFootprintBox
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D Half = FVector2D::ZeroVector;
		double Yaw = 0.0;

		/** Its corners, counter-clockwise. */
		void Corners(FVector2D (&Out)[4]) const;
	};

	/** How far a box may stand out of the footprint it draws, cm, before it is drawn as more than one. */
	inline constexpr double MostOvershoot = 200.0;

	/** How many boxes one footprint is drawn as at most. */
	inline constexpr int32 MostBoxes = 4;

	/** How many more cells along each axis a box may lie in than its first: its footprint over four cells at most. */
	inline constexpr int32 MostSpan = 3;

	/** How high a mass must stand, to its ridge, to be drawn far away, cm: lower, a hedge, a field's crop, a garden wall. */
	inline constexpr double LeastHeight = 200.0;

	/** How wide a box is at least, cm: a narrower piece of a footprint, a sliver along a crooked edge, is joined to its
	 *  neighbour; a mass's box narrower still is drawn with no roof. */
	inline constexpr double LeastWidth = 100.0;

	/** The smallest box round a footprint, of any turn. */
	DREAMCITYELEMENTS_API FFootprintBox SmallestBox(TConstArrayView<FVector2D> Points);

	/** How far a box stands out of a footprint at most, cm: the farthest of its corners from it; 0 where it lies inside. */
	DREAMCITYELEMENTS_API double Overshoot(const FFootprintBox& Box, TConstArrayView<FVector2D> Polygon);

	/**
	 * A footprint -- a simple polygon, either way round -- as the boxes the far view draws it with: the one round it where it
	 * stands out no more than MostOvershoot, else one round each of its convex pieces, those that make the fewest worse
	 * joined until there are no more than MostBoxes, and each narrower than LeastWidth joined to the one it makes least worse.
	 */
	DREAMCITYELEMENTS_API TArray<FFootprintBox> BoxesOf(TConstArrayView<FVector2D> Polygon);

	/** The cells, of CellSize, a box's footprint lies in: the first, and how many more along each axis, MostSpan at most;
	 *  false where it lies in more, the span cut to MostSpan. */
	DREAMCITYELEMENTS_API bool CellsOf(const FFootprintBox& Box, double CellSize, FIntPoint& OutCell, FIntPoint& OutSpan);

	/** A box of a lot's building, its footprint, base, height and roof given, with the cells it lies in. */
	DREAMCITYELEMENTS_API FDreamCityFarMass MassOf(const FDreamCityId& Lot, const FFootprintBox& Footprint, double Base, double Height,
		EDreamCityFarRoof Roof, double RoofHeight, double CellSize);

	/**
	 * Each lot's building that has pieces as one box round them, turned as the lot's smallest box is, from its base to its
	 * highest piece: what a city baked before its masses were kept is drawn with -- no setback, no tower. A building whose pieces
	 * stand in some of a game's rounds alone (FDreamCityInstanceGroup::Rounds) is a box for each set of rounds it stands the
	 * same in (FDreamCityFarMass::Rounds). MeshBoxes: each of
	 * City's groups' mesh's bounds, by the group's index; a group with none there is taken by its pieces' places alone. Reads
	 * City and nothing else, on any thread.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityFarMass> MassesRoundPieces(const UDreamCityData& City, TConstArrayView<FBox> MeshBoxes, double CellSize);

	/** Whether any of Masses stands in some of a game's rounds alone (FDreamCityFarMass::Rounds). */
	DREAMCITYELEMENTS_API bool AnyByRound(TConstArrayView<FDreamCityFarMass> Masses);

	/** Those of Masses standing in Round. */
	DREAMCITYELEMENTS_API TArray<FDreamCityFarMass> MassesIn(TConstArrayView<FDreamCityFarMass> Masses, EDreamCityRound Round);

	/** A lot's building's masses as its grammar left them, each as the boxes of its bottom (BoxesOf) -- a pitched roof's ridge
	 *  along each box's longer side, as steep as the mass's roof over its narrower side, no higher than it; none on a box
	 *  narrower than LeastWidth -- appended to Out, their cells none yet: a city's cell bake says them (SetCells). */
	DREAMCITYELEMENTS_API void AddMassesOf(const FDreamCityId& Lot, TConstArrayView<FDreamCityGrammarMass> Masses, TArray<FDreamCityFarMass>& Out);

	/** Each mass's cells, of CellSize (CellsOf): how many lie in more than MostSpan along an axis, their span cut short. */
	DREAMCITYELEMENTS_API int32 SetCells(TArrayView<FDreamCityFarMass> Masses, double CellSize);

	/** Each mass in the one cell its lot is grown in, as a city grown at run time grows each lot whole in the cell LotCells
	 *  says (UDreamCityRuntimeComponent::CellOfLot); a mass of a lot it does not say keeps its cells. */
	DREAMCITYELEMENTS_API void SetLotCells(TArrayView<FDreamCityFarMass> Masses, const TMap<FDreamCityId, FIntPoint>& LotCells);
}
