// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGrammarVM.h"

#include "DreamCityPolygon.h"
#include "DreamCityRandom.h"
#include "DreamCityRoof.h"
#include "DreamCityScatter.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Optional.h"

// Scopes. A scope is a frame (origin and three unit axes in world space, a proper rotation) plus geometry in that
// frame's local coordinates, kept so that its bounding box starts at the local origin and Size is its extent:
//   - a footprint: a counter-clockwise polygon in local XY; Z is up, X runs along the lot's front anchor edge;
//   - a mass: a footprint polygon extruded along local Z by Height, optionally tapered towards the top;
//   - a face: a planar polygon in local XY with Z its outward normal; side faces have X along the footprint edge
//     and Y up the wall, so split(X) runs left to right as seen from outside and split(Y) climbs;
//   - a roof: a set of faces, from the roof operator.
// Every planar scope has its normal on local Z, so extrude always pushes along Z. A street profile's piece of road is a
// footprint too: a rectangle, X across the road and Y along it.

/** How narrow a part of a building's footprint may be, cm (Grammar.md, Lot): a part narrower -- an arm of its lot that its
 *  setbacks did not take -- is cut away before its grammar builds; 0 cuts nothing. With .Cut 0 it is said, not cut. */
static TAutoConsoleVariable<float> CVarDreamCityGrammarLeastPart(TEXT("DreamCity.Grammar.LeastPart"), 400.0f,
	TEXT("How narrow a part of a building's footprint may be, cm: narrower parts are cut away before its grammar builds (0: none)."));
static TAutoConsoleVariable<int32> CVarDreamCityGrammarLeastPartCut(TEXT("DreamCity.Grammar.LeastPart.Cut"), 1,
	TEXT("1 cuts a footprint's parts narrower than DreamCity.Grammar.LeastPart away; 0 only says where they are (DCG5104)."));

namespace DreamCityGrammarVMPrivate
{
	namespace Codes = DreamCity::GrammarCodes;

	constexpr double Tiny = 1e-6;

	/** A piece at its own size in a bend is not moved out by less than this, cm, nor by a joint this close to the end of its box. */
	constexpr double Flush = 1e-3;

	/** A scope whose normal is within half a degree of up is level: a scatter over it is laid from the world's origin, and a
	 *  decal lies on it. */
	constexpr double LevelCosine = 0.99996;

	struct FFrame
	{
		FVector Origin = FVector::ZeroVector;
		FVector X = FVector::XAxisVector;
		FVector Y = FVector::YAxisVector;
		FVector Z = FVector::ZAxisVector;

		FVector Direction(const FVector& Local) const
		{
			return X * Local.X + Y * Local.Y + Z * Local.Z;
		}

		FVector ToWorld(const FVector& Local) const
		{
			return Origin + Direction(Local);
		}

		/** A frame given in this frame's local coordinates, in world space. */
		FFrame Compose(const FFrame& Local) const
		{
			FFrame Result;
			Result.Origin = ToWorld(Local.Origin);
			Result.X = Direction(Local.X);
			Result.Y = Direction(Local.Y);
			Result.Z = Direction(Local.Z);
			return Result;
		}

		FQuat Rotation() const
		{
			return FMatrix(X, Y, Z, FVector::ZeroVector).ToQuat();
		}
	};

	enum class EShape : uint8
	{
		Footprint,
		Mass,
		Face,
		Roof,
		/** A roof's ridge, hip or valley, or an edge of a footprint or of a mass's top: X along it, Y up across it, no
		 *  extent but its length. */
		Line,
	};

	const TCHAR* ShapeName(const EShape Shape)
	{
		switch (Shape)
		{
		case EShape::Footprint:
			return TEXT("a footprint");
		case EShape::Mass:
			return TEXT("a mass");
		case EShape::Face:
			return TEXT("a face");
		case EShape::Roof:
			return TEXT("a roof");
		case EShape::Line:
			return TEXT("a line, a ridge, a hip or an edge");
		}
		return TEXT("a scope");
	}

	const TCHAR* CategoryName(const EDreamCityFaceCategory Category)
	{
		switch (Category)
		{
		case EDreamCityFaceCategory::Front:
			return TEXT("front");
		case EDreamCityFaceCategory::Side:
			return TEXT("side");
		case EDreamCityFaceCategory::Back:
			return TEXT("back");
		case EDreamCityFaceCategory::Party:
			return TEXT("party");
		case EDreamCityFaceCategory::Top:
			return TEXT("top");
		case EDreamCityFaceCategory::Bottom:
			return TEXT("bottom");
		case EDreamCityFaceCategory::Ridge:
			return TEXT("ridge");
		case EDreamCityFaceCategory::Hip:
			return TEXT("hip");
		case EDreamCityFaceCategory::Valley:
			return TEXT("valley");
		}
		return TEXT("face");
	}

	struct FRoofFaceShape
	{
		/** In the roof scope's local coordinates. */
		FFrame Frame;
		TArray<FVector2D> Polygon;
		FVector Size = FVector::ZeroVector;
		EDreamCityFaceCategory Category = EDreamCityFaceCategory::Top;
		int32 Ordinal = 0;
		int32 Count = 1;
		/** The lot edge under the face, or INDEX_NONE. */
		int32 LotEdge = INDEX_NONE;
	};

	/** A ridge or a hip, in the roof scope's local coordinates: X along it, Y up across it, Z out of the roof's slope
	 *  where it runs level. */
	struct FRoofLineShape
	{
		FFrame Frame;
		double Length = 0;
		EDreamCityFaceCategory Category = EDreamCityFaceCategory::Ridge;
		int32 Ordinal = 0;
		int32 Count = 1;
	};

	struct FRoofShape
	{
		TArray<FRoofFaceShape> Faces;
		TArray<FRoofLineShape> Lines;
	};

	/**
	 * A face that runs round a bend of its footprint -- a curved street drawn as many short edges -- is made straight,
	 * as long as the edges it stands on, and what it holds is bent back onto them: a kit piece laid on the chord
	 * between where the edges are at the two ends of its box (its mesh bent along them, where it is laid with
	 * Fit = Deform), a polygon cut where the edges meet and each part laid on its own edge. Everything under such a
	 * face is placed in its straightened space first. A piece that fills its box is the wall, and stays on its chord; one
	 * at its own size is decor in front of it, moved out of the building by as much as the edges stand out of that chord
	 * over what it fills (Outside), so that a wall bent along them, or a polygon, does not cover it. A point goes on where
	 * it stands, whatever the box of its scope: on the chord across its own width, cleared so, or onto the edge under it.
	 */
	struct FBend
	{
		/** The straightened face's frame, world space: its origin where the first edge starts at the face's foot, X
		 *  along that edge, Y up, Z out of the building. */
		FFrame Base;

		/** Where each edge starts, and where the last ends, world space at the face's foot; how far along the
		 *  straightened face each of those lies; each edge's direction. */
		TArray<FVector> Points;
		TArray<double> Along;
		TArray<FVector> Directions;

		/** The same joints as a curve for a mesh to be bent along (Fit = Deform), and the space it measures: the
		 *  straightened face's, X along it, Y to the right of the way it runs, Z up. */
		FDreamCityDeformCurve Curve;
		FTransform ToCurve;

		double AlongOf(const FVector& World) const
		{
			return FVector::DotProduct(World - Base.Origin, Base.X);
		}

		/** The edge U lies along: the first or the last past the ends. */
		int32 EdgeAt(const double U) const
		{
			int32 Edge = 0;
			while (Edge + 1 < Directions.Num() && Along[Edge + 1] <= U)
			{
				++Edge;
			}
			return Edge;
		}

		/** Where the edges are U along. */
		FVector At(const double U) const
		{
			const int32 Edge = EdgeAt(U);
			return Points[Edge] + Directions[Edge] * (U - Along[Edge]);
		}

		/** Moves the straightened space so that what of it lies U along is at To, its X turned to Direction, level:
		 *  a turn about the face's up. */
		FTransform Move(const double U, const FVector& To, const FVector& Direction) const
		{
			const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Base.X, Direction), Base.Y), FVector::DotProduct(Base.X, Direction));
			const FQuat Turn(Base.Y, Angle);
			return FTransform(Turn, To - Turn.RotateVector(Base.Origin + Base.X * U));
		}

		/** What lies along edge Edge of the straightened face, laid on that edge. */
		FTransform OntoEdge(const int32 Edge) const
		{
			return Move(Along[Edge], Points[Edge], Directions[Edge]);
		}

		/** What lies from U0 to U1 along the straightened face, laid on the chord between where the edges are there. */
		FTransform OntoChord(const double U0, const double U1) const
		{
			const FVector From = At(U0);
			FVector Chord = At(U1) - From;
			Chord -= Base.Y * FVector::DotProduct(Chord, Base.Y);
			const FVector Direction = Chord.SizeSquared() > 1e-6 ? Chord.GetUnsafeNormal() : Directions[EdgeAt(U0)];
			return Move(U0, From, Direction);
		}

		/**
		 * How far the edges stand out of the building from the chord OntoChord(U0, U1) lays a piece on, over what the
		 * piece fills of it, from A to B along (both between U0 and U1): the most of them at the ends of that stretch and
		 * at every joint inside it. Zero on the inside of a turn, where the edges lie behind the chord, on a stretch that
		 * runs straight, and where they stand out by less than Flush.
		 */
		double Outside(const double U0, const double U1, const double A, const double B) const
		{
			int32 Joint = EdgeAt(U0) + 1;
			while (Joint < Directions.Num() && Along[Joint] <= U0 + Flush)
			{
				++Joint;
			}
			if (Joint >= Directions.Num() || Along[Joint] >= U1 - Flush)
			{
				return 0.0;
			}
			const FVector From = At(U0);
			FVector Chord = At(U1) - From;
			Chord -= Base.Y * FVector::DotProduct(Chord, Base.Y);
			if (Chord.SizeSquared() <= Tiny)
			{
				return 0.0;
			}
			const FVector Out = FVector::CrossProduct(Chord.GetUnsafeNormal(), Base.Y);
			double Most = FMath::Max(FVector::DotProduct(At(A) - From, Out), FVector::DotProduct(At(B) - From, Out));
			for (; Joint < Directions.Num() && Along[Joint] < U1 - Flush; ++Joint)
			{
				if (Along[Joint] > A && Along[Joint] < B)
				{
					Most = FMath::Max(Most, FVector::DotProduct(Points[Joint] - From, Out));
				}
			}
			return Most > Flush ? Most : 0.0;
		}

		/** What lies from U0 to U1 along the straightened face, laid on the chord between where the edges are there and moved
		 *  out of the building by as much as they stand out of it over A to B (Outside): decor in front of a wall. From U to U,
		 *  the edge U lies along. */
		FTransform OntoChordClear(const double U0, const double U1, const double A, const double B) const
		{
			FTransform Onto = OntoChord(U0, U1);
			const double Out = Outside(U0, U1, A, B);
			if (Out > 0.0)
			{
				Onto.AddToTranslation(Onto.GetRotation().RotateVector(Base.Z) * Out);
			}
			return Onto;
		}

		/** A point of the straightened space, laid on the edge it lies along. */
		FVector Bent(const FVector& World) const
		{
			return OntoEdge(EdgeAt(AlongOf(World))).TransformPosition(World);
		}
	};

	struct FGeometry
	{
		EShape Shape = EShape::Footprint;
		FFrame Frame;
		FVector Size = FVector::ZeroVector;
		TArray<FVector2D> Polygon;
		/** Per polygon edge: the lot edge it derives from, or INDEX_NONE for a cut. */
		TArray<int32> Edges;
		double Height = 0;
		/** A mass's top is its base scaled by Taper about TaperCenter. */
		double Taper = 1;
		FVector2D TaperCenter = FVector2D::ZeroVector;
		TSharedPtr<const FRoofShape> Roof;
		/** A face: the lot edge it stands on, and its category, for edge.* and the roof's gable sets. */
		int32 FaceEdge = INDEX_NONE;
		/** A side face or an edge's line, and what is under it: how far the outline turns where it begins and where it ends,
		 *  degrees, for edge.start_turn and edge.end_turn. */
		double StartTurn = 0.0;
		double EndTurn = 0.0;
		EDreamCityFaceCategory FaceCategory = EDreamCityFaceCategory::Side;
		bool bHasFaceCategory = false;
		/** Set on a face round a bend of its footprint and on everything under it: its frame is in the bend's
		 *  straightened space. */
		TSharedPtr<const FBend> Bend;
	};

	struct FScope
	{
		FGeometry Geo;
		int32 Symbol = INDEX_NONE;
		FString Path;
		/** The building, or the shared wall a party face hangs off. */
		FDreamCityId Root;
		uint64 RootSeed = 0;
		int32 Index = 0;
		int32 Count = 1;
		int32 Level = 0;
		bool bFirst = true;
		bool bLast = true;
		int32 Depth = 0;
		int32 Record = INDEX_NONE;
		int32 ParentRecord = INDEX_NONE;
		TOptional<FDreamCityRandom> Random;
		/** The way the row it stands in runs, world space: the axis of the split whose cell it is or is in; zero in none.
		 *  What is laid in it moves along it to make room as the city settles its dressing (FDreamCityGrammarSettle). */
		FVector Row = FVector::ZeroVector;
		/** It is a place a scatter strewed, or in one: what is laid in it is settled as clutter, or last as a decal, unless its
		 *  terminal says when. */
		bool bScattered = false;
		/** The ground an occupant holds that it is, or is in (occupy), by its index in the output's Territories: what is laid
		 *  in it says so, and is settled there. */
		int32 Territory = INDEX_NONE;
		/** On ground a door holds, or in it: what lot.* reads there, the lot the door leads out of (FDreamCitySectionWay). */
		const TMap<FName, double>* DoorLot = nullptr;
		/** Under a room's keep: the ground it keeps clear, each a convex polygon in the world -- no piece laid in it stands on any. */
		TSharedPtr<const TArray<TArray<FVector2D>>> Kept;
		/** The mass it is, or is built of, by its index in the output's Masses: a roof on its top says what tops it there. */
		int32 Mass = INDEX_NONE;
	};

	/** What a lot measures from its footprint, as lot.* reads it where zoning set none. */
	struct FLotMeasures
	{
		double Area = 0;
		double Frontage = 0;
		double Depth = 0;
		bool bCorner = false;
	};

	FLotMeasures MeasureOf(const FDreamCityLot& Lot)
	{
		FLotMeasures Out;
		const int32 Count = Lot.Polygon.Num();
		if (Count < 3 || Lot.Edges.Num() != Count)
		{
			return Out;
		}
		Out.Area = DreamCity::Polygon::SignedArea(Lot.Polygon);
		const FVector2D Along = (Lot.Polygon[1] - Lot.Polygon[0]).GetSafeNormal();
		const FVector2D Inward(-Along.Y, Along.X);
		TArray<FDreamCityId> Roads;
		int32 FrontEdges = 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Out.Depth = FMath::Max(Out.Depth, FVector2D::DotProduct(Lot.Polygon[Index] - Lot.Polygon[0], Inward));
			const FDreamCityLotEdge& Edge = Lot.Edges[Index];
			if (Edge.Category == EDreamCityEdgeCategory::Front)
			{
				Out.Frontage += FVector2D::Distance(Lot.Polygon[Index], Lot.Polygon[(Index + 1) % Count]);
				++FrontEdges;
				if (Edge.Neighbor.IsValid())
				{
					Roads.AddUnique(Edge.Neighbor);
				}
			}
		}
		Out.bCorner = Roads.Num() >= 2 || (Roads.IsEmpty() && FrontEdges >= 2);
		return Out;
	}

	/** What the city marks only the lots it is so of with -- a piece over a way, a lot along a walkway or a bridge, a field, a
	 *  gate -- is 0 on every other: no lot need say it is not. */
	bool IsLotMark(const FName Name)
	{
		namespace Values = DreamCity::LotValues;
		static const FName Marks[] = { Values::Over, Values::Walkway, Values::Bridges, Values::BridgeFloor, Values::Through, Values::Claimed, Values::Reserved,
			Values::Landmark, Values::Field, Values::Hedge, Values::Wall, Values::Gate, Values::Opening, Values::Tower, Values::Flag, Values::Shops,
			Values::Brand, Values::SignBand, Values::Advertising };
		for (const FName& Mark : Marks)
		{
			if (Name == Mark)
			{
				return true;
			}
		}
		return false;
	}

	struct FEdgeContext
	{
		int32 LotEdge = INDEX_NONE;
		EDreamCityFaceCategory Category = EDreamCityFaceCategory::Side;
		bool bValid = false;
	};

	/** A place a terminal puts something: a box in a frame, and the polygon inside it when there is one; and how high the
	 *  ground it stands on is -- its lot's base, along a road the carriageway or a sidewalk -- for how high what it lays
	 *  stands over it. */
	struct FTarget
	{
		FFrame Frame;
		FVector Size = FVector::ZeroVector;
		TArray<FVector2D> Polygon;
		double Ground = 0.0;
	};

	/** Less of a tiled cell than this, cm², is not cut off it, and a cut piece smaller is not drawn. */
	constexpr double CutArea = 1.0;

	/** Whether a polygon whose box starts at the origin fills that box, Size across. */
	bool FillsItsBox(const TArray<FVector2D>& Polygon, const FVector& Size)
	{
		return FMath::Abs(DreamCity::Polygon::SignedArea(Polygon) - Size.X * Size.Y) <= CutArea;
	}

	/** Whether a polygon holds a box's four corners. */
	bool HoldsCorners(const TArray<FVector2D>& Polygon, const FBox2D& Box)
	{
		return DreamCity::Polygon::Contains(Polygon, Box.Min) && DreamCity::Polygon::Contains(Polygon, Box.Max)
			&& DreamCity::Polygon::Contains(Polygon, FVector2D(Box.Max.X, Box.Min.Y)) && DreamCity::Polygon::Contains(Polygon, FVector2D(Box.Min.X, Box.Max.Y));
	}

	/** Shifts the frame so the polygon's bounding box starts at the local origin and sets Size from it. An axis being
	 *  split keeps its origin and size, which the caller sets. */
	void NormalizeBounds(FGeometry& Geo, const bool bKeepX = false, const bool bKeepY = false)
	{
		if (Geo.Polygon.IsEmpty())
		{
			return;
		}
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Geo.Polygon)
		{
			Bounds += Point;
		}
		FVector2D Shift = Bounds.Min;
		if (bKeepX)
		{
			Shift.X = 0;
		}
		if (bKeepY)
		{
			Shift.Y = 0;
		}
		for (FVector2D& Point : Geo.Polygon)
		{
			Point -= Shift;
		}
		Geo.TaperCenter -= Shift;
		Geo.Frame.Origin += Geo.Frame.X * Shift.X + Geo.Frame.Y * Shift.Y;
		if (!bKeepX)
		{
			Geo.Size.X = Bounds.Max.X - Bounds.Min.X;
		}
		if (!bKeepY)
		{
			Geo.Size.Y = Bounds.Max.Y - Bounds.Min.Y;
		}
		Geo.Size.Z = Geo.Shape == EShape::Mass ? Geo.Height : 0.0;
	}

	EDreamCityFaceCategory FromLotCategory(const EDreamCityEdgeCategory Category)
	{
		switch (Category)
		{
		case EDreamCityEdgeCategory::Front:
			return EDreamCityFaceCategory::Front;
		case EDreamCityEdgeCategory::Back:
			return EDreamCityFaceCategory::Back;
		case EDreamCityEdgeCategory::Party:
			return EDreamCityFaceCategory::Party;
		default:
			return EDreamCityFaceCategory::Side;
		}
	}

	/** A piece laid under a room's keep, as the keep keeps the next clear of it: its box's corners seen from above, the lines
	 *  its box's edges run along there, how low and high it reaches and what it covers. */
	struct FKeptBox
	{
		FVector2D Corners[8];
		TArray<FVector2D, TInlineAllocator<3>> Axes;
		double Low = 0.0;
		double High = 0.0;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	class FExpander
	{
	public:
		FExpander(const FDreamCityLot& InLot, const FDreamCityGrammarIR& InGrammar, const FDreamCityKit& InKit, const FDreamCityExpandOptions& InOptions)
			: Lot(InLot)
			, Grammar(InGrammar)
			, Kit(InKit)
			, Options(InOptions)
			, Building(InOptions.Room && InOptions.Room->Id.IsValid() ? InOptions.Room->Id : FDreamCityId(EDreamCityIdKind::Building, InLot.Id.Value))
			, Fallback(InLot.Seed)
		{
		}

		/** A piece of road for a profile: Lot is its section as a rectangle, and its scopes hang off the road. */
		FExpander(const FDreamCityLot& InLot, const FDreamCityRoadSection& InSection, const FDreamCityGrammarIR& InGrammar, const FDreamCityKit& InKit,
			const FDreamCityExpandOptions& InOptions)
			: Lot(InLot)
			, Grammar(InGrammar)
			, Kit(InKit)
			, Options(InOptions)
			, Building(InSection.Id)
			, Section(&InSection)
			, Fallback(InLot.Seed)
		{
		}

		FDreamCityGrammarOutput Run()
		{
			SymbolNames.Reserve(Grammar.Symbols.Num());
			for (const FDreamCityGrammarSymbol& Symbol : Grammar.Symbols)
			{
				SymbolNames.Add(Symbol.Name.ToString());
			}

			if (Grammar.bProfile != (Section != nullptr))
			{
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Error, 0, 0, Grammar.bProfile
					? FString::Printf(TEXT("%s is a street profile: it dresses roads, not lots"), *Grammar.Name.ToString())
					: FString::Printf(TEXT("%s is a grammar: it builds on lots, not roads"), *Grammar.Name.ToString()));
				return MoveTemp(Output);
			}
			// A room grammar furnishes a room, its floor the lot it is given; any other grammar builds on lots.
			if (Grammar.bRoom != (Options.Room != nullptr))
			{
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Error, 0, 0, Grammar.bRoom
					? FString::Printf(TEXT("%s is a room grammar: it furnishes a shop's room, not a lot"), *Grammar.Name.ToString())
					: FString::Printf(TEXT("%s is no room grammar: it builds on lots, and furnishes no room"), *Grammar.Name.ToString()));
				return MoveTemp(Output);
			}
			int32 Start = Grammar.Start;
			if (!Options.Start.IsNone())
			{
				Start = Grammar.FindSymbol(Options.Start);
			}
			if (!Grammar.Symbols.IsValidIndex(Start))
			{
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Error, 0, 0, FString::Printf(TEXT("grammar %s has no start symbol %s"),
					*Grammar.Name.ToString(), Options.Start.IsNone() ? TEXT("Lot") : *Options.Start.ToString()));
				return MoveTemp(Output);
			}

			FScope Root;
			FString Problem;
			if (!MakeRoot(Root.Geo, Problem))
			{
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Error, 0, 0, FString::Printf(TEXT("%s %s: %s"), Section ? TEXT("road") : TEXT("lot"), *Lot.Id.ToString(), *Problem));
				return MoveTemp(Output);
			}
			MeasureLot();
			// A district places its buildings on their lots; a yard is the ground they leave, dressed as it is.
			if (!Section && !Grammar.bYard && !Grammar.bRoom && !ApplyEnvelope(Root.Geo))
			{
				// A lot its district placed a building on too narrow to hold one: left open.
				return MoveTemp(Output);
			}
			if (!Section && !Grammar.bYard && !Grammar.bRoom)
			{
				CutNarrowParts(Root.Geo);
			}

			if (Section && Grammar.MinWidth > 0 && Section->Width < Grammar.MinWidth)
			{
				const FDreamCityGrammarSymbol& Symbol = Grammar.Symbols[Start];
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Warning, Symbol.Line, Symbol.Column, FString::Printf(TEXT("road %s is %.1f cm wide, narrower than profile %s's MinWidth (%.1f cm): skipped"),
					*Section->Id.ToString(), Section->Width, *Grammar.Name.ToString(), Grammar.MinWidth));
				return MoveTemp(Output);
			}
			if (!Section && !Grammar.bYard && !Grammar.bRoom && Grammar.MinFrontage > 0 && LotNumber(NameFrontage, nullptr, 0, 0) < Grammar.MinFrontage)
			{
				Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Warning, 0, 0, FString::Printf(TEXT("lot %s is narrower at the front than the grammar's MinFrontage (%.1f cm): skipped"),
					*Lot.Id.ToString(), Grammar.MinFrontage));
				return MoveTemp(Output);
			}

			// Consts depend on the kit only, so they are the same for every scope.
			ConstValues.Reserve(Grammar.Consts.Num());
			for (const FDreamCityGrammarConst& Const : Grammar.Consts)
			{
				ConstValues.Add(Eval(Const.Value, nullptr, FEdgeContext(), 0, 0));
			}

			Root.Symbol = Start;
			Root.Path = SymbolNames[Start];
			Root.Root = Building;
			Root.RootSeed = Lot.Seed;
			ExpandScope(Root);
			Output.KeptOff = KeptOff;
			if (bAborted)
			{
				Output.Instances.Reset();
				Output.Deforms.Reset();
				Output.Polygons.Reset();
				Output.RoofLines.Reset();
			}
			return MoveTemp(Output);
		}

	private:
		const FDreamCityLot& Lot;
		const FDreamCityGrammarIR& Grammar;
		const FDreamCityKit& Kit;
		const FDreamCityExpandOptions& Options;
		/** What every scope's identity hangs off: the building, the road a profile dresses, or the room a room grammar furnishes. */
		const FDreamCityId Building;
		/** The piece of road a profile dresses; null for a lot. */
		const FDreamCityRoadSection* Section = nullptr;

		FDreamCityGrammarOutput Output;
		TArray<FString> SymbolNames;
		TArray<double> ConstValues;
		TMap<FString, int32> Reported;
		/** Each palette the building has drawn from, and what it drew: none when the kit has no such palette. */
		TMap<FName, FName> PaletteChoices;
		bool bAborted = false;
		/** How many pieces a room's keep kept off where they would stand; and what it laid, in the order it laid it. */
		int32 KeptOff = 0;
		TArray<FKeptBox> KeptLaid;

		/** What a palette gives the building, drawn once from a stream of its own, H(seed, building seed,
		 *  "palette/<name>"), so a piece's draws never move it and every piece naming it agrees. */
		FName PaletteChoice(const FName PaletteName)
		{
			if (const FName* Drawn = PaletteChoices.Find(PaletteName))
			{
				return *Drawn;
			}
			FName Choice;
			const int32 Index = Kit.FindPalette(PaletteName);
			if (Index != INDEX_NONE && !Kit.Palettes[Index].Materials.IsEmpty())
			{
				const FDreamCityKitPalette& Palette = Kit.Palettes[Index];
				TArray<double, TInlineAllocator<8>> Weights;
				for (int32 Entry = 0; Entry < Palette.Materials.Num(); ++Entry)
				{
					Weights.Add(Palette.Weights.IsValidIndex(Entry) ? Palette.Weights[Entry] : 1.0);
				}
				FDreamCityRandom Random(DreamCity::SeedFor(Lot.Seed, FString(TEXT("palette/")) + PaletteName.ToString()));
				const int32 Pick = Random.Weighted(Weights);
				Choice = Pick == INDEX_NONE ? NAME_None : FName(*Palette.Materials[Pick]);
			}
			PaletteChoices.Add(PaletteName, Choice);
			return Choice;
		}

		/** A piece's tint: one of its rule's colours, by weight, drawn from a stream of the piece's own identity, so no
		 *  other draw of the building moves it and changing the colours moves no piece. False when the kit has none of
		 *  them. */
		bool TintOf(const FDreamCityId& Piece, const FDreamCityGrammarTerminal& Terminal, FLinearColor& OutTint) const
		{
			TArray<double, TInlineAllocator<8>> Weights;
			for (int32 Entry = 0; Entry < Terminal.Tints.Num(); ++Entry)
			{
				const bool bKnown = Kit.FindColor(Terminal.Tints[Entry]) != INDEX_NONE;
				Weights.Add(bKnown ? (Terminal.TintWeights.IsValidIndex(Entry) ? Terminal.TintWeights[Entry] : 1.0) : 0.0);
			}
			FDreamCityRandom Random(DreamCity::SeedFor(DreamCity::SeedFor(Lot.Seed, Piece), TEXT("tint")));
			const int32 Pick = Random.Weighted(Weights);
			if (Pick == INDEX_NONE)
			{
				return false;
			}
			OutTint = Kit.Colors[Kit.FindColor(Terminal.Tints[Pick])].Color;
			return true;
		}

		/** A piece's materials, per material slot of its mesh: its kit slot's, each palette drawn for the building, the
		 *  rule's Material -- a path, or one of the kit's palettes -- over the first. Empty when none of them changes the
		 *  mesh's own. */
		TArray<FName> MaterialsOf(const FDreamCityKitSlot* Slot, const FName RuleMaterial)
		{
			TArray<FName> Out;
			if (Slot)
			{
				for (const FString& Entry : Slot->Materials)
				{
					Out.Add(Entry.IsEmpty() ? FName() : Entry.StartsWith(TEXT("/")) ? FName(*Entry) : PaletteChoice(FName(*Entry)));
				}
			}
			if (!RuleMaterial.IsNone())
			{
				const FName First = Kit.FindPalette(RuleMaterial) != INDEX_NONE ? PaletteChoice(RuleMaterial) : RuleMaterial;
				if (Out.IsEmpty())
				{
					Out.Add(First);
				}
				else
				{
					Out[0] = First;
				}
			}
			if (!Out.ContainsByPredicate([](const FName& Material) { return !Material.IsNone(); }))
			{
				Out.Reset();
			}
			return Out;
		}

		/** Only for an expression evaluated outside any scope, which the compiler does not allow to draw. */
		FDreamCityRandom Fallback;

		const FName NameArea = DreamCity::LotValues::Area;
		const FName NameFrontage = DreamCity::LotValues::Frontage;
		const FName NameDepth = DreamCity::LotValues::Depth;
		const FName NameCorner = DreamCity::LotValues::Corner;
		const FName NameInner = DreamCity::LotValues::Inner;
		const FName NameStreetSetback = DreamCity::LotValues::StreetSetback;
		const FName NameSideSetback = DreamCity::LotValues::SideSetback;
		const FName NameRearSetback = DreamCity::LotValues::RearSetback;
		const FName NameCoverage = DreamCity::LotValues::Coverage;
		FLotMeasures Measures;

		// ------------------------------------------------------------------ diagnostics

		void Report(const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const int32 Line, const int32 Column, const FString& Message)
		{
			// Once per code and source position: a split that leaves a gap on every floor says so once, with a count.
			const FString Key = FString::Printf(TEXT("%s:%d:%d"), Code, Line, Column);
			if (const int32* Existing = Reported.Find(Key))
			{
				++Output.Diagnostics[*Existing].Count;
				return;
			}
			FDreamCityDiagnostic& Diagnostic = Output.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = Code;
			Diagnostic.Severity = Severity;
			Diagnostic.Line = Line;
			Diagnostic.Column = Column;
			Diagnostic.Message = Message;
			Reported.Add(Key, Output.Diagnostics.Num() - 1);
		}

		void NotApplicable(const FScope& Scope, const TCHAR* What, const int32 Line, const int32 Column)
		{
			Report(Codes::NotApplicable, EDreamCityDiagnosticSeverity::Error, Line, Column,
				FString::Printf(TEXT("%s cannot apply to %s (at %s)"), What, ShapeName(Scope.Geo.Shape), *Scope.Path));
		}

		// ------------------------------------------------------------------ the lot

		bool MakeRoot(FGeometry& Geo, FString& OutProblem) const
		{
			const int32 Count = Lot.Polygon.Num();
			if (Count < 3)
			{
				OutProblem = TEXT("the footprint has fewer than three points");
				return false;
			}
			if (Lot.Edges.Num() != Count)
			{
				OutProblem = FString::Printf(TEXT("the footprint has %d points but %d edges"), Count, Lot.Edges.Num());
				return false;
			}
			if (DreamCity::Polygon::SignedArea(Lot.Polygon) <= Tiny)
			{
				OutProblem = TEXT("the footprint has no area or runs clockwise");
				return false;
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (FVector2D::Distance(Lot.Polygon[Index], Lot.Polygon[(Index + 1) % Count]) < 1e-3)
				{
					OutProblem = FString::Printf(TEXT("edge %d has no length"), Index);
					return false;
				}
			}

			const FVector2D Anchor = Lot.Polygon[0];
			const FVector2D Along = (Lot.Polygon[1] - Anchor).GetSafeNormal();
			const FVector2D Inward(-Along.Y, Along.X);
			Geo.Shape = EShape::Footprint;
			Geo.Frame.Origin = FVector(Anchor.X, Anchor.Y, Lot.BaseZ);
			Geo.Frame.X = FVector(Along.X, Along.Y, 0.0);
			Geo.Frame.Y = FVector(Inward.X, Inward.Y, 0.0);
			Geo.Frame.Z = FVector::UpVector;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector2D Relative = Lot.Polygon[Index] - Anchor;
				Geo.Polygon.Emplace(FVector2D::DotProduct(Relative, Along), FVector2D::DotProduct(Relative, Inward));
				Geo.Edges.Add(Index);
			}
			NormalizeBounds(Geo);
			return true;
		}

		void MeasureLot()
		{
			Measures = MeasureOf(Lot);
		}

		/** lot.<Name>: the value zoning set, or one measured from the footprint; on ground a door holds, the lot the door leads
		 *  out of has them. */
		double LotNumber(const FName Name, const FScope* Scope, const int32 Line, const int32 Column)
		{
			if (Scope && Scope->DoorLot)
			{
				if (const double* Found = Scope->DoorLot->Find(Name))
				{
					return *Found;
				}
				if (!IsLotMark(Name))
				{
					Report(Codes::MissingLotValue, EDreamCityDiagnosticSeverity::Warning, Line, Column, Scope->DoorLot->IsEmpty()
						? FString::Printf(TEXT("lot.%s: the door whose ground %s is leads out of no lot: 0 is used"), *Name.ToString(), *Scope->Path)
						: FString::Printf(TEXT("lot.%s is not set on the lot the door whose ground %s is leads out of: 0 is used"), *Name.ToString(), *Scope->Path));
				}
				return 0;
			}
			if (const double* Found = Lot.Values.Find(Name))
			{
				return *Found;
			}
			if (Name == NameArea)
			{
				return Measures.Area;
			}
			if (Name == NameFrontage)
			{
				return Measures.Frontage;
			}
			if (Name == NameDepth)
			{
				return Measures.Depth;
			}
			if (Name == NameCorner)
			{
				return Measures.bCorner ? 1.0 : 0.0;
			}
			if (Name == NameInner)
			{
				return Lot.bInner ? 1.0 : 0.0;
			}
			if (IsLotMark(Name))
			{
				return 0;
			}
			Report(Codes::MissingLotValue, EDreamCityDiagnosticSeverity::Warning, Line, Column,
				FString::Printf(TEXT("lot.%s is not set on lot %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString()));
			return 0;
		}

		/** road.<Name>: what the piece of road says of itself. */
		double RoadNumber(const FName Name, const FScope* Scope, const int32 Line, const int32 Column)
		{
			// How far the city lets the street advertise: its field where the scope lies, as field.Advertising reads it, and 0 --
			// with nothing said -- where the city has no such field.
			if (Section && !Grammar.bYard && Name == DreamCity::RoadValues::Advertising)
			{
				double Value = 0;
				return Scope && Options.Fields && Options.Fields->Sample(DreamCity::Grammar::AdvertisingField, OnRoad(Scope->Geo.Frame.ToWorld(Scope->Geo.Size * 0.5)),
					Section->Class, Section->Layer, Value) ? Value : 0.0;
			}
			// A yard grammar's yard.<name>, from the yard it dresses; a profile's road.*, corner.* or gore.*, from its piece.
			const TMap<FName, double>* Values = Section ? &Section->Values : Grammar.bYard || Grammar.bRoom ? Options.Values : nullptr;
			if (const double* Found = Values ? Values->Find(Name) : nullptr)
			{
				return *Found;
			}
			// One the piece gives each of its sides apart: the side the middle of the scope's box is on, across the carriageway's
			// middle -- the section's where it has none.
			if (Section && Scope)
			{
				const double X = MiddleOf(*Scope).X;
				const double Middle = Section->RoadTo > Section->RoadFrom ? (Section->RoadFrom + Section->RoadTo) * 0.5 : Section->Width * 0.5;
				if (const double* Found = Values->Find(DreamCity::RoadValues::OnSide(Name, X < Middle)))
				{
					return *Found;
				}
			}
			Report(Codes::MissingLotValue, EDreamCityDiagnosticSeverity::Warning, Line, Column, Grammar.bYard
				? FString::Printf(TEXT("yard.%s is not set on the yard %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString())
				: Grammar.bRoom
				? FString::Printf(TEXT("room.%s is not set on the room %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString())
				: Grammar.bCorner
				? FString::Printf(TEXT("corner.%s is not set on the corner of %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString())
				: Grammar.bGore ? FString::Printf(TEXT("gore.%s is not set on the gore %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString())
				: FString::Printf(TEXT("road.%s is not set on road %s: 0 is used"), *Name.ToString(), *Lot.Id.ToString()));
			return 0;
		}

		/** How far apart along a scope field.<Name>.max and .min look, cm: an opening narrower than this may be missed. */
		static constexpr double FieldStep = 10.0;

		/**
		 * field.<Name>: on a lot, the city's field as the lot has it (FDreamCityLot::Fields), its most and least alike; along a
		 * road, where the scope lies, its straightened place carried onto the road -- at the middle of its box, or the most or
		 * the least of it along the box's Y, every FieldStep and at both ends. 0, with a warning, where the city has no such
		 * field or the piece of road no fields at all.
		 */
		/** season.<Season>: the city's field of that name, as a lot keeps it or a profile reads it where it is -- the same
		 *  everywhere -- and 0, unsaid, in a city dressed for no season, which holds none. */
		double SeasonNumber(const FDreamCityExprNode& Node, const FScope* Scope) const
		{
			if (!Section)
			{
				const double* Found = Lot.Fields.Find(Node.Name);
				return Found ? *Found : 0.0;
			}
			double Value = 0;
			return Scope && Options.Fields && Options.Fields->Sample(Node.Name, OnRoad(Scope->Geo.Frame.ToWorld(Scope->Geo.Size * 0.5)), Section->Class, Section->Layer, Value) ? Value : 0.0;
		}

		double FieldNumber(const FDreamCityExprNode& Node, const FScope* Scope, const int32 Line, const int32 Column)
		{
			if (!Section)
			{
				if (const double* Found = Lot.Fields.Find(Node.Name))
				{
					return *Found;
				}
				Report(Codes::MissingField, EDreamCityDiagnosticSeverity::Warning, Line, Column,
					FString::Printf(TEXT("field.%s: the city has no field %s: 0 is used"), *Node.Name.ToString(), *Node.Name.ToString()));
				return 0;
			}
			const IDreamCityFields* Fields = Options.Fields;
			if (!Scope)
			{
				return 0;
			}
			const FFrame& Frame = Scope->Geo.Frame;
			const FVector& Size = Scope->Geo.Size;
			const auto Read = [&](const double Along, double& OutValue)
			{
				return Fields && Fields->Sample(Node.Name, OnRoad(Frame.ToWorld(FVector(Size.X * 0.5, Along, Size.Z * 0.5))), Section->Class, Section->Layer, OutValue);
			};
			double Value = 0;
			if (!Read(Size.Y * 0.5, Value))
			{
				Report(Codes::MissingField, EDreamCityDiagnosticSeverity::Warning, Line, Column,
					FString::Printf(TEXT("field.%s: the city has no field %s: 0 is used"), *Node.Name.ToString(), *Node.Name.ToString()));
				return 0;
			}
			if (Node.Index != 1 && Node.Index != 2)
			{
				return Value;
			}
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Size.Y / FieldStep));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				double At = 0;
				if (Read(Size.Y * Step / Steps, At))
				{
					Value = Node.Index == 1 ? FMath::Max(Value, At) : FMath::Min(Value, At);
				}
			}
			return Value;
		}

		/** Where near.* and vista read: the middle of the scope's box in plan -- along a road laid on it, on a lot where it
		 *  stands -- and the layer it is on; a lot's ground is the ground's. */
		FVector NodesAt(const FScope& Scope, int32& OutLayer) const
		{
			OutLayer = Section ? Section->Layer : 0;
			return Section ? OnRoad(Scope.Geo.Frame.ToWorld(Scope.Geo.Size * 0.5)) : MiddleOf(Scope);
		}

		/** near.<what>: how far in plan the middle of the scope's box lies from the nearest of it; as far as NearReach, which it
		 *  reads where the city made none -- and in a building's grammar, its building built before the city knows its ways out. */
		double NearNumber(const FDreamCityExprNode& Node, const FScope* Scope) const
		{
			if (!Scope || !Options.Nodes)
			{
				return DreamCity::NearReach;
			}
			const int32 What = FMath::Clamp(Node.Index, 0, static_cast<int32>(EDreamCityNear::Station));
			int32 Layer = 0;
			const FVector At = NodesAt(*Scope, Layer);
			return Options.Nodes->Near(static_cast<EDreamCityNear>(What), At, Layer);
		}

		/** vista: how long a straight run of street looks at the middle of the scope's box, cm; 0 where none does. */
		double VistaNumber(const FScope* Scope) const
		{
			if (!Scope || !Options.Nodes)
			{
				return 0.0;
			}
			int32 Layer = 0;
			const FVector At = NodesAt(*Scope, Layer);
			return Options.Nodes->Vista(At, Layer);
		}

		/** What dist.<Name> reads where there is nothing of the kind to be near: 10 km. */
		static constexpr double Afar = 1e6;

		/** The middle of a scope's box, in the world -- along a road, in its straightened frame -- carried onto its bend. */
		static FVector MiddleOf(const FScope& Scope)
		{
			const FVector Middle = Scope.Geo.Frame.ToWorld(Scope.Geo.Size * 0.5);
			return Scope.Geo.Bend ? Scope.Geo.Bend->Bent(Middle) : Middle;
		}

		/**
		 * dist.<Name>, from the middle of the scope's box. On a lot: how far in plan to the nearest edge of the lot's footprint
		 * of the face category Index, or carrying the tag Name where Index is INDEX_NONE. Along a road: how far across to the
		 * nearer kerb -- the carriageway's edges, or, on a piece with none that runs along a kerb, a corner's or a stop's, its
		 * line -- or to the nearer street line. Afar where there is none.
		 */
		double DistanceNumber(const FDreamCityExprNode& Node, const FScope* Scope) const
		{
			if (!Scope)
			{
				return Afar;
			}
			const FVector Middle = MiddleOf(*Scope);
			if (Section)
			{
				const double X = Middle.X;
				if (Node.Name == DreamCity::ScopeDistances::Line)
				{
					return FMath::Max(0.0, FMath::Min(X, Section->Width - X));
				}
				if (Section->RoadTo > Section->RoadFrom)
				{
					return FMath::Min(FMath::Abs(X - Section->RoadFrom), FMath::Abs(X - Section->RoadTo));
				}
				return Section->Kerb > 0.0 ? FMath::Abs(X - Section->Width) : Afar;
			}
			const FVector2D Point(Middle.X, Middle.Y);
			double Least = Afar;
			for (int32 Edge = 0; Edge < Lot.Polygon.Num() && Edge < Lot.Edges.Num(); ++Edge)
			{
				const FDreamCityLotEdge& Of = Lot.Edges[Edge];
				const bool bOfKind = Node.Index == INDEX_NONE ? Of.Tags.Contains(Node.Name) : static_cast<int32>(FromLotCategory(Of.Category)) == Node.Index;
				if (bOfKind)
				{
					const FVector2D& A = Lot.Polygon[Edge];
					const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
					const FVector Nearest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(A, 0.0), FVector(B, 0.0));
					Least = FMath::Min(Least, FVector2D::Distance(Point, FVector2D(Nearest)));
				}
			}
			return Least;
		}

		/**
		 * How grimy a piece is that says no Grime: as its place is let go, 1 - field.Upkeep -- on a lot as the lot has the field,
		 * along a road where the middle of the scope's box lies -- and clean, with nothing said, where the city has no Upkeep.
		 */
		double UpkeepGrime(const FScope& Scope) const
		{
			double Upkeep = 1.0;
			if (!Section)
			{
				const double* Found = Lot.Fields.Find(DreamCity::Grammar::UpkeepField);
				Upkeep = Found ? *Found : 1.0;
			}
			else if (!Options.Fields || !Options.Fields->Sample(DreamCity::Grammar::UpkeepField, OnRoad(Scope.Geo.Frame.ToWorld(Scope.Geo.Size * 0.5)),
				Section->Class, Section->Layer, Upkeep))
			{
				Upkeep = 1.0;
			}
			return FMath::IsFinite(Upkeep) ? FMath::Clamp(1.0 - Upkeep, 0.0, 1.0) : 0.0;
		}

		/** A place of a road's straightened frame, on the road. */
		FVector OnRoad(const FVector& Straight) const
		{
			return Section->Road.IsEmpty() ? Straight : Section->Road.Map(FVector(Straight.Y, Section->Right - Straight.X, Straight.Z));
		}

		/** Less of its lot than this a building does not shrink to for its district's setbacks. */
		static constexpr double SmallestEnvelope = 0.1;

		/** Narrower than this, cm, a district's building is no building but a wall: its footprint holds no circle this wide. */
		static constexpr double LeastWidth = 500.0;

		/**
		 * The footprint a grammar starts from, as its district places the building on the lot (lot.street_setback,
		 * lot.side_setback, lot.rear_setback and lot.coverage, which zoning keeps on the lot): back from the lot's street
		 * edges, its open sides and its back by those -- a side built against a neighbour stays on the line -- and, while
		 * it would cover more of the lot than its coverage, its back and open sides further in, the street line kept; never
		 * narrower than LeastWidth. A lot too small for its setbacks takes half of them, then a quarter, and one too small
		 * even for that is built to its lines -- or, narrower than LeastWidth itself, not built on at all: false. Without any
		 * of those values the footprint is the lot's.
		 */
		bool ApplyEnvelope(FGeometry& Geo)
		{
			const double* Street = Lot.Values.Find(NameStreetSetback);
			const double* Sides = Lot.Values.Find(NameSideSetback);
			const double* Rear = Lot.Values.Find(NameRearSetback);
			const double* CoverageValue = Lot.Values.Find(NameCoverage);
			if (!Street && !Sides && !Rear && !CoverageValue)
			{
				return true;
			}
			const double StreetDistance = Street ? FMath::Max(0.0, *Street) : 0.0;
			const double SideDistance = Sides ? FMath::Max(0.0, *Sides) : 0.0;
			const double RearDistance = Rear ? FMath::Max(0.0, *Rear) : 0.0;
			const double Coverage = CoverageValue ? FMath::Clamp(*CoverageValue, 0.0, 1.0) : 1.0;

			FDreamCityTrackedPolygon In;
			In.Points = Geo.Polygon;
			In.Edges = Geo.Edges;
			const double Whole = DreamCity::Polygon::SignedArea(In.Points);
			// How far each edge comes in: Extra more at the back and the open sides, for the coverage.
			const auto Inward = [&](const double Scale, const double Extra)
			{
				TArray<double> Distances;
				Distances.Reserve(In.Num());
				for (int32 Index = 0; Index < In.Num(); ++Index)
				{
					switch (CategoryOfLotEdge(In.Edges[Index]))
					{
					case EDreamCityFaceCategory::Front:
						Distances.Add(StreetDistance * Scale);
						break;
					case EDreamCityFaceCategory::Party:
						Distances.Add(0.0);
						break;
					case EDreamCityFaceCategory::Back:
						Distances.Add(RearDistance * Scale + Extra);
						break;
					default:
						Distances.Add(SideDistance * Scale + Extra);
						break;
					}
				}
				return Distances;
			};
			// Whether a footprint holds a circle LeastWidth across: whether it is left anything moved in by half that.
			const auto Wide = [](const FDreamCityTrackedPolygon& Footprint)
			{
				TArray<double> Half;
				Half.Init(LeastWidth * 0.5, Footprint.Num());
				FDreamCityTrackedPolygon Core;
				return DreamCity::Polygon::Offset(Footprint, Half, Core) && Core.Num() >= 3;
			};
			const auto Place = [&](const double Scale, const double Extra, FDreamCityTrackedPolygon& Out)
			{
				return DreamCity::Polygon::Offset(In, Inward(Scale, Extra), Out) && Out.Num() >= 3
					&& DreamCity::Polygon::SignedArea(Out.Points) >= Whole * SmallestEnvelope && Wide(Out);
			};

			FDreamCityTrackedPolygon Placed;
			double Scale = 0.0;
			for (const double Try : { 1.0, 0.5, 0.25 })
			{
				if (Place(Try, 0.0, Placed))
				{
					Scale = Try;
					break;
				}
			}
			if (Scale == 0.0)
			{
				return Wide(In);
			}
			const double Most = Whole * Coverage;
			if (DreamCity::Polygon::SignedArea(Placed.Points) > Most + 1.0)
			{
				// The least extra that brings it within the coverage, to a centimetre, or as near as the lot allows.
				double Low = 0.0;
				double High = FMath::Max(Geo.Size.X, Geo.Size.Y);
				FDreamCityTrackedPolygon Tried;
				FDreamCityTrackedPolygon Within;
				for (int32 Step = 0; Step < 24 && High - Low > 1.0; ++Step)
				{
					const double Middle = (Low + High) * 0.5;
					if (!Place(Scale, Middle, Tried))
					{
						High = Middle;
					}
					else if (DreamCity::Polygon::SignedArea(Tried.Points) > Most)
					{
						Low = Middle;
						Placed = Tried;
					}
					else
					{
						High = Middle;
						Within = Tried;
					}
				}
				if (Within.Num() >= 3)
				{
					Placed = MoveTemp(Within);
				}
			}
			DreamCity::Polygon::StartAtSmallestTag(Placed);
			Geo.Polygon = MoveTemp(Placed.Points);
			Geo.Edges = MoveTemp(Placed.Edges);
			NormalizeBounds(Geo);
			return true;
		}

		/** The most of a footprint cutting its narrow parts may take, of its area: more is no arm but a part of the building
		 *  joined to the rest by a neck -- Offset keeps the largest piece -- and is left as it is. */
		static constexpr double MostCutAway = 0.25;

		/**
		 * A building's footprint less its parts narrower than DreamCity.Grammar.LeastPart: an arm its lot's outline left between
		 * two of its edges -- running almost alongside each other, its setbacks taking less than the arm's width, as on a lot
		 * too small for all of them -- that the building would fill, a front along each side, back to back. Opened: each edge
		 * moved in by half that and out again, the edges coming back to their lines, tags and all, and the arm gone; its ground
		 * is the lot's yard. Kept only where what it leaves lies within the footprint and takes no more than MostCutAway of it;
		 * a landmark's footprint, drawn by hand, is its own. Said, DCG5104, with how much went.
		 */
		void CutNarrowParts(FGeometry& Geo)
		{
			const double Least = CVarDreamCityGrammarLeastPart.GetValueOnAnyThread();
			// A landmark's footprint is drawn by hand, and a plaza's, a park's or a square's is open ground, dressed whole.
			const bool bOpenGround = Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Park") || Lot.Use == TEXT("Square");
			if (Least <= 0.0 || bOpenGround || Lot.Values.Contains(DreamCity::LotValues::Landmark) || Geo.Polygon.Num() < 3)
			{
				return;
			}
			FDreamCityTrackedPolygon Footprint;
			Footprint.Points = Geo.Polygon;
			Footprint.Edges = Geo.Edges;
			TArray<double> In;
			In.Init(Least * 0.5, Footprint.Num());
			FDreamCityTrackedPolygon Core;
			if (!DreamCity::Polygon::Offset(Footprint, In, Core) || Core.Num() < 3)
			{
				return;
			}
			TArray<double> Out;
			Out.Init(-Least * 0.5, Core.Num());
			FDreamCityTrackedPolygon Opened;
			if (!DreamCity::Polygon::Offset(Core, Out, Opened) || Opened.Num() < 3)
			{
				return;
			}
			const double Whole = DreamCity::Polygon::SignedArea(Footprint.Points);
			const double Cut = Whole - DreamCity::Polygon::SignedArea(Opened.Points);
			// Less than a square metre: the mitres of a corner, nothing narrow.
			if (Cut < 1.0e4 || Cut > Whole * MostCutAway)
			{
				return;
			}
			for (const FVector2D& Point : Opened.Points)
			{
				if (!DreamCity::Polygon::Contains(Footprint.Points, Point) && DistanceToRing(Footprint.Points, Point) > 1.0)
				{
					return;
				}
			}
			const bool bCut = CVarDreamCityGrammarLeastPartCut.GetValueOnAnyThread() != 0;
			Report(Codes::NarrowPartCut, EDreamCityDiagnosticSeverity::Info, 0, 0, FString::Printf(
				TEXT("lot %s: %.0f m2 of its footprint narrower than %.1f m %s"), *Lot.Id.ToString(), Cut * 1.0e-4, Least * 0.01,
				bCut ? TEXT("cut away before its building grows") : TEXT("found, left (DreamCity.Grammar.LeastPart.Cut 0)")));
			if (!bCut)
			{
				return;
			}
			DreamCity::Polygon::Clean(Opened);
			DreamCity::Polygon::StartAtSmallestTag(Opened);
			Geo.Polygon = MoveTemp(Opened.Points);
			Geo.Edges = MoveTemp(Opened.Edges);
			NormalizeBounds(Geo);
		}

		static double DistanceToRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
		{
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector(Point, 0.0), FVector(Ring[Index], 0.0), FVector(Ring[(Index + 1) % Ring.Num()], 0.0)));
			}
			return Nearest;
		}

		EDreamCityFaceCategory CategoryOfLotEdge(const int32 LotEdge) const
		{
			return Lot.Edges.IsValidIndex(LotEdge) ? FromLotCategory(Lot.Edges[LotEdge].Category) : EDreamCityFaceCategory::Side;
		}

		FEdgeContext EdgeOf(const int32 LotEdge) const
		{
			FEdgeContext Context;
			Context.LotEdge = LotEdge;
			Context.Category = CategoryOfLotEdge(LotEdge);
			Context.bValid = true;
			return Context;
		}

		static FEdgeContext EdgeOf(const FScope& Scope)
		{
			FEdgeContext Context;
			Context.LotEdge = Scope.Geo.FaceEdge;
			Context.Category = Scope.Geo.FaceCategory;
			Context.bValid = Scope.Geo.bHasFaceCategory;
			return Context;
		}

		// ------------------------------------------------------------------ expressions

		FDreamCityRandom& RandomOf(FScope* Scope)
		{
			if (!Scope)
			{
				return Fallback;
			}
			if (!Scope->Random.IsSet())
			{
				Scope->Random.Emplace(DreamCity::SeedFor(Scope->RootSeed, Scope->Path));
			}
			return Scope->Random.GetValue();
		}

		double Eval(const int32 Index, FScope* Scope, const FEdgeContext& Edge, const int32 Line, const int32 Column)
		{
			// What only a building knows: its consts, its lot, its scopes, its footprint's edges and its kit.
			struct FHost final : IDreamCityExprHost
			{
				FExpander& Self;
				FScope* Scope;
				const FEdgeContext& Edge;
				int32 Line;
				int32 Column;

				FHost(FExpander& InSelf, FScope* InScope, const FEdgeContext& InEdge, const int32 InLine, const int32 InColumn)
					: Self(InSelf)
					, Scope(InScope)
					, Edge(InEdge)
					, Line(InLine)
					, Column(InColumn)
				{
				}

				virtual double Leaf(const FDreamCityExprNode& Node, TFunctionRef<double(int32)> Arg) override
				{
					switch (Node.Op)
					{
					case EDreamCityExprOp::Const:
						return Self.ConstValues.IsValidIndex(Node.Index) ? Self.ConstValues[Node.Index] : 0.0;
					case EDreamCityExprOp::LotValue:
						return Self.LotNumber(Node.Name, Scope, Line, Column);
					case EDreamCityExprOp::RoadValue:
						return Self.RoadNumber(Node.Name, Scope, Line, Column);
					case EDreamCityExprOp::Field:
						return Self.FieldNumber(Node, Scope, Line, Column);
					case EDreamCityExprOp::Season:
						return Self.SeasonNumber(Node, Scope);
					case EDreamCityExprOp::Near:
						return Self.NearNumber(Node, Scope);
					case EDreamCityExprOp::Vista:
						return Self.VistaNumber(Scope);
					case EDreamCityExprOp::ScopeSize:
						return Scope ? Scope->Geo.Size[FMath::Clamp(Node.Index, 0, 2)] : 0.0;
					case EDreamCityExprOp::ScopeIndex:
						return Scope ? Scope->Index : 0.0;
					case EDreamCityExprOp::ScopeCount:
						return Scope ? Scope->Count : 0.0;
					case EDreamCityExprOp::ScopeFirst:
						return Scope && Scope->bFirst ? 1.0 : 0.0;
					case EDreamCityExprOp::ScopeLast:
						return Scope && Scope->bLast ? 1.0 : 0.0;
					case EDreamCityExprOp::ScopeLevel:
						return Scope ? Scope->Level : 0.0;
					case EDreamCityExprOp::ScopeElevation:
					{
						if (!Scope)
						{
							return 0.0;
						}
						// The lowest corner of its box.
						const FFrame& Frame = Scope->Geo.Frame;
						const FVector& Size = Scope->Geo.Size;
						return Frame.Origin.Z + FMath::Min(0.0, Frame.X.Z * Size.X) + FMath::Min(0.0, Frame.Y.Z * Size.Y) + FMath::Min(0.0, Frame.Z.Z * Size.Z) - Self.Lot.BaseZ;
					}
					case EDreamCityExprOp::ScopeInradius:
						return Scope ? DreamCity::Polygon::Inradius(Scope->Geo.Polygon) : 0.0;
					case EDreamCityExprOp::ScopeBendIn:
						return Scope ? BendIn(*Scope) : 0.0;
					case EDreamCityExprOp::EdgeTag:
						return Self.Lot.Edges.IsValidIndex(Edge.LotEdge) && Self.Lot.Edges[Edge.LotEdge].Tags.Contains(Node.Name) ? 1.0 : 0.0;
					case EDreamCityExprOp::EdgeCategory:
						return Edge.bValid && static_cast<int32>(Edge.Category) == Node.Index ? 1.0 : 0.0;
					case EDreamCityExprOp::EdgeTurn:
						return Scope ? (Node.Index == 0 ? Scope->Geo.StartTurn : Scope->Geo.EndTurn) : 0.0;
					case EDreamCityExprOp::ScopeDistance:
						return Self.DistanceNumber(Node, Scope);
					case EDreamCityExprOp::KitSize:
					{
						const int32 Slot = Self.Kit.FindSlot(Node.Name);
						if (Slot == INDEX_NONE)
						{
							Self.Report(Codes::MissingKitSlot, EDreamCityDiagnosticSeverity::Error, Line, Column,
								FString::Printf(TEXT("kit %s has no slot %s"), *Self.Kit.Name, *Node.Name.ToString()));
							return 0;
						}
						return Self.Kit.Slots[Slot].Size[FMath::Clamp(Node.Index, 0, 2)];
					}
					default:
						return 0;
					}
				}

				virtual FDreamCityRandom& Random() override
				{
					return Self.RandomOf(Scope);
				}

				virtual void DivisionByZero() override
				{
					Self.Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Line, Column, TEXT("division by zero: 0 is used"));
				}
			};
			FHost Host(*this, Scope, Edge, Line, Column);
			return DreamCity::Evaluate(Grammar.Expressions, Index, Host);
		}

		double EvalArg(const FDreamCityGrammarOp& Op, const int32 Slot, FScope& Scope, const FEdgeContext& Edge, const double Default)
		{
			const int32 Expression = Op.Args.IsValidIndex(Slot) ? Op.Args[Slot] : INDEX_NONE;
			return Expression == INDEX_NONE ? Default : Eval(Expression, &Scope, Edge, Op.Line, Op.Column);
		}

		// ------------------------------------------------------------------ scopes

		FScope MakeChild(const FScope& Parent, const int32 Symbol, const FStringView Selector, FGeometry&& Geo) const
		{
			FScope Child;
			Child.Geo = MoveTemp(Geo);
			if (!Child.Geo.Bend)
			{
				// What a face round a bend holds is placed straight, as the face is, and bent with it.
				Child.Geo.Bend = Parent.Geo.Bend;
			}
			Child.Symbol = Symbol;
			Child.Path.Reserve(Parent.Path.Len() + SymbolNames[Symbol].Len() + Selector.Len() + 1);
			Child.Path = Parent.Path;
			Child.Path.AppendChar(TEXT('/'));
			Child.Path.Append(SymbolNames[Symbol]);
			Child.Path.Append(Selector.GetData(), Selector.Len());
			Child.Root = Parent.Root;
			Child.RootSeed = Parent.RootSeed;
			Child.Index = Parent.Index;
			Child.Count = Parent.Count;
			Child.Level = Parent.Level;
			Child.bFirst = Parent.bFirst;
			Child.bLast = Parent.bLast;
			Child.Depth = Parent.Depth + 1;
			Child.ParentRecord = Parent.Record;
			Child.Row = Parent.Row;
			Child.bScattered = Parent.bScattered;
			Child.Territory = Parent.Territory;
			Child.DoorLot = Parent.DoorLot;
			Child.Kept = Parent.Kept;
			Child.Mass = Parent.Mass;
			return Child;
		}

		void ExpandScope(FScope& Scope)
		{
			if (bAborted)
			{
				return;
			}
			const FDreamCityGrammarSymbol& Symbol = Grammar.Symbols[Scope.Symbol];
			if (Scope.Depth > Grammar.MaxDepth)
			{
				Report(Codes::DepthExceeded, EDreamCityDiagnosticSeverity::Error, Symbol.Line, Symbol.Column,
					FString::Printf(TEXT("scopes nest deeper than %d at %s: expansion stops there"), Grammar.MaxDepth, *Scope.Path));
				return;
			}
			if (++Output.ScopeCount > Options.MaxScopes)
			{
				Report(Codes::BudgetExceeded, EDreamCityDiagnosticSeverity::Error, Symbol.Line, Symbol.Column,
					FString::Printf(TEXT("the lot expands to more than %d scopes: expansion stopped, nothing is built"), Options.MaxScopes));
				bAborted = true;
				return;
			}
			if (Options.bRecordScopes)
			{
				FDreamCityGrammarScopeRecord& Record = Output.Scopes.AddDefaulted_GetRef();
				Record.Id = DreamCity::Grammar::ScopeId(Scope.Root, Scope.Path);
				Record.Path = Scope.Path;
				Record.Symbol = Symbol.Name;
				Record.Parent = Scope.ParentRecord;
				Scope.Record = Output.Scopes.Num() - 1;
			}

			const FDreamCityGrammarRule* Rule = nullptr;
			for (const int32 RuleIndex : Symbol.Rules)
			{
				const FDreamCityGrammarRule& Candidate = Grammar.Rules[RuleIndex];
				if (Candidate.Condition == INDEX_NONE || Eval(Candidate.Condition, &Scope, EdgeOf(Scope), Candidate.Line, Candidate.Column) != 0)
				{
					Rule = &Candidate;
					break;
				}
			}
			if (!Rule)
			{
				return;
			}
			for (const FDreamCityGrammarOp& Op : Rule->Ops)
			{
				if (!ApplyOp(Op, Scope))
				{
					return;
				}
			}
			RunTail(*Rule, Scope);
		}

		// ------------------------------------------------------------------ operators

		bool ApplyOp(const FDreamCityGrammarOp& Op, FScope& Scope)
		{
			FGeometry& Geo = Scope.Geo;
			switch (Op.Kind)
			{
			case EDreamCityOpKind::Setback:
			case EDreamCityOpKind::Offset:
				return ApplyOffset(Op, Scope);

			case EDreamCityOpKind::Extrude:
			{
				if (Geo.Shape != EShape::Footprint && Geo.Shape != EShape::Face)
				{
					NotApplicable(Scope, TEXT("extrude"), Op.Line, Op.Column);
					return false;
				}
				const double Height = EvalArg(Op, 0, Scope, EdgeOf(Scope), 0.0);
				if (!(Height > Tiny))
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
						FString::Printf(TEXT("extrude needs a positive height, got %g cm (at %s): nothing is built"), Height, *Scope.Path));
					return false;
				}
				Geo.Shape = EShape::Mass;
				Geo.Height = Height;
				Geo.Size.Z = Height;
				Geo.Taper = 1;
				Geo.TaperCenter = DreamCity::Polygon::Centroid(Geo.Polygon);
				return true;
			}

			case EDreamCityOpKind::Translate:
			{
				const FEdgeContext Edge = EdgeOf(Scope);
				const double X = EvalArg(Op, 0, Scope, Edge, 0.0);
				const double Y = EvalArg(Op, 1, Scope, Edge, 0.0);
				const double Z = EvalArg(Op, 2, Scope, Edge, 0.0);
				Geo.Frame.Origin += Geo.Frame.Direction(FVector(X, Y, Z));
				return true;
			}

			case EDreamCityOpKind::Size:
			{
				if (Geo.Shape == EShape::Roof)
				{
					NotApplicable(Scope, TEXT("size"), Op.Line, Op.Column);
					return false;
				}
				const FEdgeContext Edge = EdgeOf(Scope);
				FVector Wanted = Geo.Size;
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					const int32 Expression = Op.Args.IsValidIndex(Axis) ? Op.Args[Axis] : INDEX_NONE;
					if (Expression == INDEX_NONE)
					{
						continue;
					}
					const double Value = Eval(Expression, &Scope, Edge, Op.Line, Op.Column);
					Wanted[Axis] = (Op.Flags & (1 << Axis)) ? Geo.Size[Axis] * Value : Value;
					if (!(Wanted[Axis] >= 0))
					{
						Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
							FString::Printf(TEXT("size cannot be negative (at %s): nothing is built"), *Scope.Path));
						return false;
					}
				}
				const double ScaleX = Geo.Size.X > Tiny ? Wanted.X / Geo.Size.X : 1.0;
				const double ScaleY = Geo.Size.Y > Tiny ? Wanted.Y / Geo.Size.Y : 1.0;
				for (FVector2D& Point : Geo.Polygon)
				{
					Point.X *= ScaleX;
					Point.Y *= ScaleY;
				}
				Geo.TaperCenter.X *= ScaleX;
				Geo.TaperCenter.Y *= ScaleY;
				Geo.Size.X = Wanted.X;
				Geo.Size.Y = Wanted.Y;
				if (Geo.Shape == EShape::Mass)
				{
					Geo.Height = Wanted.Z;
					Geo.Size.Z = Wanted.Z;
				}
				return true;
			}

			case EDreamCityOpKind::Taper:
			{
				if (Geo.Shape != EShape::Mass)
				{
					NotApplicable(Scope, TEXT("taper"), Op.Line, Op.Column);
					return false;
				}
				const double Factor = EvalArg(Op, 0, Scope, EdgeOf(Scope), 1.0);
				if (!(Factor >= 0))
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
						FString::Printf(TEXT("taper needs a factor of 0 or more, got %g (at %s)"), Factor, *Scope.Path));
					return false;
				}
				Geo.Taper *= Factor;
				return true;
			}

			case EDreamCityOpKind::Rotate:
			{
				const double Radians = FMath::DegreesToRadians(EvalArg(Op, 0, Scope, EdgeOf(Scope), 0.0));
				const double Cos = FMath::Cos(Radians);
				const double Sin = FMath::Sin(Radians);
				const FVector Center = Geo.Size * 0.5;
				const FVector WorldCenter = Geo.Frame.ToWorld(Center);
				FFrame& Frame = Geo.Frame;
				const FVector X = Frame.X;
				const FVector Y = Frame.Y;
				const FVector Z = Frame.Z;
				// Right-handed turns about the scope's own axis through its centre.
				switch (static_cast<EDreamCityAxis>(Op.Flags))
				{
				case EDreamCityAxis::X:
					Frame.Y = Y * Cos + Z * Sin;
					Frame.Z = Z * Cos - Y * Sin;
					break;
				case EDreamCityAxis::Y:
					Frame.Z = Z * Cos + X * Sin;
					Frame.X = X * Cos - Z * Sin;
					break;
				default:
					Frame.X = X * Cos + Y * Sin;
					Frame.Y = Y * Cos - X * Sin;
					break;
				}
				Frame.Origin = WorldCenter - Frame.Direction(Center);
				return true;
			}

			case EDreamCityOpKind::Roof:
				return ApplyRoof(Op, Scope);

			case EDreamCityOpKind::Fillet:
				return ApplyFillet(Op, Scope);

			case EDreamCityOpKind::Keep:
				ApplyKeep(Op, Scope);
				return true;
			}
			return true;
		}

		/**
		 * keep(Door, Aisle), in a room grammar: what is laid under the scope keeps off the ground before each door of the room --
		 * Door deep, the door's hole and KeepBeside to either side of it wide -- and an aisle Aisle wide from its main door to its
		 * floor's middle, straight in as deep as the middle and then across to it, besides what keep above it kept clear; and
		 * within the room's walls. Either left out keeps what DreamCity::GrammarIR says.
		 */
		void ApplyKeep(const FDreamCityGrammarOp& Op, FScope& Scope)
		{
			const FDreamCityGrammarRoomSpace* Room = Options.Room;
			if (!Room)
			{
				return;
			}
			using namespace DreamCity::GrammarIR;
			const FEdgeContext Edge = EdgeOf(Scope);
			const auto Arg = [&](const int32 Index, const double Default)
			{
				const int32 Expression = Op.Args.IsValidIndex(Index) ? Op.Args[Index] : INDEX_NONE;
				return FMath::Clamp(Expression == INDEX_NONE ? Default : Eval(Expression, &Scope, Edge, Op.Line, Op.Column), 0.0, KeepMost);
			};
			const double Door = Arg(0, KeepDoor);
			const double Aisle = Arg(1, KeepAisle);
			TSharedRef<TArray<TArray<FVector2D>>> Zones = MakeShared<TArray<TArray<FVector2D>>>(Scope.Kept ? *Scope.Kept : TArray<TArray<FVector2D>>());
			const int32 Count = Lot.Polygon.Num();
			for (const FDreamCityGrammarHole& Hole : Room->Holes)
			{
				if (Hole.Kind == EDreamCityGrammarHoleKind::Window || !Lot.Polygon.IsValidIndex(Hole.Edge) || Door <= Tiny)
				{
					continue;
				}
				const FVector2D Start = Lot.Polygon[Hole.Edge];
				const FVector2D Way = (Lot.Polygon[(Hole.Edge + 1) % Count] - Start).GetSafeNormal();
				const FVector2D In(-Way.Y, Way.X);
				const FVector2D From = Start + Way * (Hole.Along.X - KeepBeside);
				const FVector2D To = Start + Way * (Hole.Along.Y + KeepBeside);
				Zones->Add({ From, To, To + In * Door, From + In * Door });
			}
			// The aisle as someone walks it: straight in from the door as deep as the middle, then across to it.
			const FVector2D In = Room->Inward.GetSafeNormal();
			const FVector2D Turn = Room->Door + In * FMath::Max(FVector2D::DotProduct(Room->Middle - Room->Door, In), 0.0);
			const auto AddAisle = [&Zones, Aisle](const FVector2D& From, const FVector2D& To)
			{
				const FVector2D Run = To - From;
				if (Aisle > Tiny && Run.Size() > Tiny)
				{
					// Each leg reaches half the aisle on past where it ends, so where they meet nothing stands in the corner.
					const FVector2D Way = Run.GetSafeNormal() * (Aisle * 0.5);
					const FVector2D Side(-Way.Y, Way.X);
					Zones->Add({ From - Side, To + Way - Side, To + Way + Side, From + Side });
				}
			};
			AddAisle(Room->Door, Turn);
			AddAisle(Turn, Room->Middle);
			Scope.Kept = Zones;
		}

		/** How far two outlines -- points round convex shapes -- reach into each other across the lines Axes run along and theirs;
		 *  at most 0 where one of them parts them. */
		static double Reach(TConstArrayView<FVector2D> A, TConstArrayView<FVector2D> AxesA, TConstArrayView<FVector2D> B, TConstArrayView<FVector2D> AxesB)
		{
			double Least = TNumericLimits<double>::Max();
			for (const TConstArrayView<FVector2D> Axes : { AxesA, AxesB })
			{
				for (const FVector2D& Axis : Axes)
				{
					FVector2D SpanA(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
					FVector2D SpanB = SpanA;
					for (const FVector2D& Point : A)
					{
						SpanA = FVector2D(FMath::Min(SpanA.X, Point | Axis), FMath::Max(SpanA.Y, Point | Axis));
					}
					for (const FVector2D& Point : B)
					{
						SpanB = FVector2D(FMath::Min(SpanB.X, Point | Axis), FMath::Max(SpanB.Y, Point | Axis));
					}
					Least = FMath::Min(Least, FMath::Min(SpanA.Y, SpanB.Y) - FMath::Max(SpanA.X, SpanB.X));
				}
			}
			return Least;
		}

		/** The lines a convex outline's edges run along, as the normals across them. */
		static TArray<FVector2D, TInlineAllocator<8>> AxesOf(TConstArrayView<FVector2D> Outline)
		{
			TArray<FVector2D, TInlineAllocator<8>> Axes;
			for (int32 Index = 0; Index < Outline.Num(); ++Index)
			{
				const FVector2D Along = Outline[(Index + 1) % Outline.Num()] - Outline[Index];
				if (Along.Size() > Tiny)
				{
					Axes.Add(FVector2D(-Along.Y, Along.X).GetSafeNormal());
				}
			}
			return Axes;
		}

		/**
		 * Whether a piece laid so is kept off where it would stand, under the scope's keep: its box -- its slot's, or else the box
		 * it was laid in -- reaching more than KeepSlack into one of the kept polygons, a corner of it more than that past the
		 * room's walls, or more than that into a piece laid under a keep before it, unless it lies wholly below KeepFloor over the
		 * floor, as a rug does, or wholly above KeepHeight, as a lamp does. A piece not kept off is laid, and what comes after keeps
		 * clear of it: so what stands against the walls, laid first, keeps what stands on the floor off it.
		 */
		bool StandsInKept(const TArray<TArray<FVector2D>>& Zones, const FDreamCityKitSlot* Own, const FTransform& Placed, const FFrame& Frame,
			const FVector& BoxOrigin, const FVector& BoxSize, const FTransform* Onto)
		{
			using namespace DreamCity::GrammarIR;
			FKeptBox Box;
			Box.Low = TNumericLimits<double>::Max();
			Box.High = TNumericLimits<double>::Lowest();
			FVector Corners[8];
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Pick(Corner & 1 ? 1.0 : 0.0, Corner & 2 ? 1.0 : 0.0, Corner & 4 ? 1.0 : 0.0);
				if (Own)
				{
					Corners[Corner] = Placed.TransformPosition(Pick * Own->Size - Own->Pivot);
				}
				else
				{
					const FVector World = Frame.ToWorld(BoxOrigin + Pick * BoxSize);
					Corners[Corner] = Onto ? Onto->TransformPosition(World) : World;
				}
				Box.Corners[Corner] = FVector2D(Corners[Corner]);
				Box.Bounds += Box.Corners[Corner];
				Box.Low = FMath::Min(Box.Low, Corners[Corner].Z);
				Box.High = FMath::Max(Box.High, Corners[Corner].Z);
			}
			if (Box.High <= Lot.BaseZ + KeepFloor || Box.Low >= Lot.BaseZ + KeepHeight)
			{
				return false;
			}
			// The box seen from above is bounded by lines along its own edges.
			for (const int32 Step : { 1, 2, 4 })
			{
				const FVector2D Along = Box.Corners[Step] - Box.Corners[0];
				if (Along.Size() > Tiny)
				{
					Box.Axes.Add(FVector2D(-Along.Y, Along.X).GetSafeNormal());
				}
			}
			const TConstArrayView<FVector2D> Points(Box.Corners, 8);

			// Off the ground before the doors and the aisle.
			for (const TArray<FVector2D>& Zone : Zones)
			{
				if (Reach(Points, Box.Axes, Zone, AxesOf(Zone)) > KeepSlack)
				{
					return true;
				}
			}
			// Within the room's walls: a corner more than KeepSlack past them, as a counter's against a wall the next meets at a
			// sharp corner would be, is kept off.
			const int32 Sides = Lot.Polygon.Num();
			for (const FVector2D& Point : Box.Corners)
			{
				if (DreamCity::Polygon::Contains(Lot.Polygon, Point))
				{
					continue;
				}
				double Nearest = TNumericLimits<double>::Max();
				for (int32 Index = 0; Index < Sides; ++Index)
				{
					const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(Lot.Polygon[Index], 0.0), FVector(Lot.Polygon[(Index + 1) % Sides], 0.0));
					Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, FVector(Point, 0.0)));
				}
				if (Nearest > KeepSlack)
				{
					return true;
				}
			}
			// Clear of what was laid before it.
			for (const FKeptBox& Before : KeptLaid)
			{
				if (FMath::Min(Box.High, Before.High) - FMath::Max(Box.Low, Before.Low) > KeepSlack && Box.Bounds.Intersect(Before.Bounds)
					&& Reach(Points, Box.Axes, TConstArrayView<FVector2D>(Before.Corners, 8), Before.Axes) > KeepSlack)
				{
					return true;
				}
			}
			KeptLaid.Add(MoveTemp(Box));
			return false;
		}

		/** fillet(Radius) rounds a corner in steps that turn by no more than this, degrees: less than comp(Faces)'s Bend, so
		 *  a face runs on round it. */
		static constexpr double FilletStep = 10.0;

		/**
		 * fillet(Radius): each convex corner of a footprint or an untapered mass rounded to an arc of Radius -- less where
		 * the arc would take more than half of either edge -- in steps of at most FilletStep, the arc's first half its
		 * incoming edge's and its second half its outgoing edge's, so each face runs on round its half of the corner. A
		 * concave corner, and one that hardly turns, is left as it is.
		 */
		bool ApplyFillet(const FDreamCityGrammarOp& Op, FScope& Scope)
		{
			FGeometry& Geo = Scope.Geo;
			if ((Geo.Shape != EShape::Footprint && Geo.Shape != EShape::Mass) || (Geo.Shape == EShape::Mass && Geo.Taper != 1.0))
			{
				NotApplicable(Scope, TEXT("fillet"), Op.Line, Op.Column);
				return false;
			}
			const double Radius = EvalArg(Op, 0, Scope, EdgeOf(Scope), 0.0);
			const int32 Count = Geo.Polygon.Num();
			if (Radius <= Tiny || Count < 3)
			{
				return true;
			}
			FDreamCityTrackedPolygon Out;
			for (int32 Corner = 0; Corner < Count; ++Corner)
			{
				const FVector2D& Before = Geo.Polygon[(Corner + Count - 1) % Count];
				const FVector2D& At = Geo.Polygon[Corner];
				const FVector2D& After = Geo.Polygon[(Corner + 1) % Count];
				const int32 In = Geo.Edges.IsValidIndex((Corner + Count - 1) % Count) ? Geo.Edges[(Corner + Count - 1) % Count] : INDEX_NONE;
				const int32 OutEdge = Geo.Edges.IsValidIndex(Corner) ? Geo.Edges[Corner] : INDEX_NONE;
				const FVector2D Incoming = At - Before;
				const FVector2D Outgoing = After - At;
				const double InLength = Incoming.Size();
				const double OutLength = Outgoing.Size();
				const FVector2D InWay = Incoming.GetSafeNormal();
				const FVector2D OutWay = Outgoing.GetSafeNormal();
				// The turn, counter-clockwise; a convex corner of a counter-clockwise polygon turns left.
				const double Turn = FMath::Atan2(FVector2D::CrossProduct(InWay, OutWay), FVector2D::DotProduct(InWay, OutWay));
				if (Turn <= FMath::DegreesToRadians(1.0) || InLength <= Tiny || OutLength <= Tiny)
				{
					Out.Points.Add(At);
					Out.Edges.Add(OutEdge);
					continue;
				}
				const double Half = FMath::Tan(Turn * 0.5);
				const double Reach = FMath::Min(Radius * Half, 0.5 * FMath::Min(InLength, OutLength));
				const double Bent = Reach / Half;
				const FVector2D Start = At - InWay * Reach;
				const FVector2D Centre = Start + FVector2D(-InWay.Y, InWay.X) * Bent;
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::RadiansToDegrees(Turn) / FilletStep - 1e-6));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					const double Angle = Turn * Step / Steps;
					const FVector2D From = Start - Centre;
					const double Cos = FMath::Cos(Angle);
					const double Sin = FMath::Sin(Angle);
					const FVector2D Point = Centre + FVector2D(From.X * Cos - From.Y * Sin, From.X * Sin + From.Y * Cos);
					// The arc's steps: the first half the incoming edge's, the rest the outgoing's; from its end, the outgoing edge.
					const int32 Tag = Step < Steps && 2 * Step < Steps ? In : OutEdge;
					// Where two arcs each took half an edge they meet: one point.
					if (!Out.Points.IsEmpty() && FVector2D::Distance(Out.Points.Last(), Point) <= Tiny)
					{
						Out.Edges.Last() = Tag;
						continue;
					}
					Out.Points.Add(Point);
					Out.Edges.Add(Tag);
				}
			}
			if (Out.Points.Num() > 1 && FVector2D::Distance(Out.Points.Last(), Out.Points[0]) <= Tiny)
			{
				Out.Points.Pop();
				Out.Edges.Pop();
			}
			DreamCity::Polygon::StartAtSmallestTag(Out);
			Geo.Polygon = MoveTemp(Out.Points);
			Geo.Edges = MoveTemp(Out.Edges);
			if (Geo.Shape == EShape::Mass)
			{
				Geo.TaperCenter = DreamCity::Polygon::Centroid(Geo.Polygon);
			}
			NormalizeBounds(Geo);
			return true;
		}

		bool ApplyOffset(const FDreamCityGrammarOp& Op, FScope& Scope)
		{
			FGeometry& Geo = Scope.Geo;
			const bool bSetback = Op.Kind == EDreamCityOpKind::Setback;
			const bool bShapeOk = bSetback ? (Geo.Shape == EShape::Footprint || Geo.Shape == EShape::Mass) : Geo.Shape != EShape::Roof;
			if (!bShapeOk || (Geo.Shape == EShape::Mass && Geo.Taper != 1.0))
			{
				NotApplicable(Scope, bSetback ? TEXT("setback") : TEXT("offset"), Op.Line, Op.Column);
				return false;
			}

			FDreamCityTrackedPolygon In;
			In.Points = Geo.Polygon;
			In.Edges = Geo.Edges;
			TArray<double> Inward;
			Inward.Reserve(In.Num());
			if (bSetback)
			{
				// Each edge's distance is evaluated with that edge as edge.*, so it can depend on a tag.
				for (int32 Index = 0; Index < In.Num(); ++Index)
				{
					const FEdgeContext Edge = EdgeOf(In.Edges[Index]);
					const int32 Slot = Edge.Category == EDreamCityFaceCategory::Front ? 0 : Edge.Category == EDreamCityFaceCategory::Back ? 2 : 1;
					const double Distance = EvalArg(Op, Slot, Scope, Edge, 0.0);
					if (Edge.Category == EDreamCityFaceCategory::Party && FMath::Abs(Distance) > Tiny)
					{
						Report(Codes::PartySetBack, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
							FString::Printf(TEXT("a shared edge is set back by %g cm (at %s): the lots no longer build against each other"), Distance, *Scope.Path));
					}
					Inward.Add(Distance);
				}
			}
			else
			{
				const double Outward = EvalArg(Op, 0, Scope, EdgeOf(Scope), 0.0);
				Inward.Init(-Outward, In.Num());
			}

			FDreamCityTrackedPolygon Out;
			if (!DreamCity::Polygon::Offset(In, Inward, Out))
			{
				Report(Codes::PolygonCollapsed, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
					FString::Printf(TEXT("%s leaves nothing of %s (at %s): nothing is built"), bSetback ? TEXT("setback") : TEXT("offset"), ShapeName(Geo.Shape), *Scope.Path));
				return false;
			}
			DreamCity::Polygon::StartAtSmallestTag(Out);
			Geo.Polygon = MoveTemp(Out.Points);
			Geo.Edges = MoveTemp(Out.Edges);
			if (Geo.Shape == EShape::Mass)
			{
				Geo.TaperCenter = DreamCity::Polygon::Centroid(Geo.Polygon);
			}
			NormalizeBounds(Geo);
			return true;
		}

		static bool IsGableCategory(const EDreamCityFaceCategory Category, const int32 Mask)
		{
			// In a gable set Side also covers shared edges: a row house's party walls are its gable ends.
			return (Mask & (1 << static_cast<int32>(Category))) != 0
				|| (Category == EDreamCityFaceCategory::Party && (Mask & (1 << static_cast<int32>(EDreamCityFaceCategory::Side))) != 0);
		}

		bool ApplyRoof(const FDreamCityGrammarOp& Op, FScope& Scope)
		{
			FGeometry& Geo = Scope.Geo;
			FFrame Base = Geo.Frame;
			FDreamCityTrackedPolygon Footprint;
			if (Geo.Shape == EShape::Footprint || Geo.Shape == EShape::Face)
			{
				Footprint.Points = Geo.Polygon;
				Footprint.Edges = Geo.Edges;
			}
			else if (Geo.Shape == EShape::Mass)
			{
				for (const FVector2D& Point : Geo.Polygon)
				{
					Footprint.Points.Add(Geo.TaperCenter + (Point - Geo.TaperCenter) * Geo.Taper);
				}
				Footprint.Edges = Geo.Edges;
				Base.Origin = Geo.Frame.ToWorld(FVector(0, 0, Geo.Height));
			}
			if (Geo.Shape == EShape::Roof || FVector::DotProduct(Base.Z, FVector::UpVector) < 1.0 - 1e-6 || Footprint.Num() < 3)
			{
				NotApplicable(Scope, TEXT("roof (it needs a level footprint, top face or mass)"), Op.Line, Op.Column);
				return false;
			}

			const auto RoofEdgesOf = [this, &Op, &Scope](const FDreamCityTrackedPolygon& Polygon)
			{
				TArray<FDreamCityRoofEdge> Edges;
				for (int32 Index = 0; Index < Polygon.Num(); ++Index)
				{
					const FEdgeContext Edge = EdgeOf(Polygon.Edges.IsValidIndex(Index) ? Polygon.Edges[Index] : INDEX_NONE);
					FDreamCityRoofEdge& RoofEdge = Edges.AddDefaulted_GetRef();
					RoofEdge.bGable = IsGableCategory(Edge.Category, Op.Flags);
					RoofEdge.Pitch = EvalArg(Op, 0, Scope, Edge, 0.0);
					RoofEdge.Overhang = EvalArg(Op, 1, Scope, Edge, 0.0);
					if (!(RoofEdge.Pitch >= 0))
					{
						Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
							FString::Printf(TEXT("a roof pitch cannot be negative (at %s): 0 is used"), *Scope.Path));
						RoofEdge.Pitch = 0;
					}
				}
				return Edges;
			};

			const FDreamCityRoofResult Solved = DreamCity::Roof::Solve(Footprint.Points, RoofEdgesOf(Footprint));
			switch (Solved.Fallback)
			{
			case EDreamCityRoofFallback::Concave:
				Report(Codes::RoofConcave, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
					FString::Printf(TEXT("the concave footprint's skeleton could not be had, so the roof is flat (at %s)"), *Scope.Path));
				break;
			case EDreamCityRoofFallback::NoPitchedEdge:
				Report(Codes::RoofNoPitch, EDreamCityDiagnosticSeverity::Warning, Op.Line, Op.Column,
					FString::Printf(TEXT("every edge stands at 90 degrees or more, so the roof is flat (at %s)"), *Scope.Path));
				break;
			case EDreamCityRoofFallback::Degenerate:
				NotApplicable(Scope, TEXT("roof (the footprint has no area)"), Op.Line, Op.Column);
				return false;
			default:
				break;
			}

			TSharedRef<FRoofShape> Shape = MakeShared<FRoofShape>();
			int32 Counts[2] = { 0, 0 };
			FBox Bounds(ForceInit);
			for (const FDreamCityRoofFace& Face : Solved.Faces)
			{
				FRoofFaceShape& Out = Shape->Faces.AddDefaulted_GetRef();
				Out.Category = Face.bGable ? EDreamCityFaceCategory::Side : EDreamCityFaceCategory::Top;
				Out.Ordinal = Counts[Face.bGable ? 1 : 0]++;
				Out.LotEdge = Footprint.Edges.IsValidIndex(Face.Edge) ? Footprint.Edges[Face.Edge] : INDEX_NONE;

				FVector X = FVector::XAxisVector;
				if (Footprint.Points.IsValidIndex(Face.Edge))
				{
					const FVector2D Along = (Footprint.Points[(Face.Edge + 1) % Footprint.Num()] - Footprint.Points[Face.Edge]).GetSafeNormal();
					X = FVector(Along.X, Along.Y, 0.0);
				}
				else if (Face.bGable)
				{
					// A step, on no edge of the footprint: along it, its outside to the right.
					X = FVector(-Face.Normal.Y, Face.Normal.X, 0.0).GetSafeNormal();
				}
				FFrame& Frame = Out.Frame;
				Frame.X = X;
				if (Face.bGable)
				{
					Frame.Y = FVector::UpVector;
					Frame.Z = FVector::CrossProduct(X, Frame.Y);
				}
				else
				{
					Frame.Z = Face.Normal;
					Frame.Y = FVector::CrossProduct(Frame.Z, X).GetSafeNormal();
				}
				Frame.Origin = Face.Points[0];
				FBox2D Local(ForceInit);
				for (const FVector& Point : Face.Points)
				{
					const FVector Relative = Point - Frame.Origin;
					Out.Polygon.Emplace(FVector::DotProduct(Relative, Frame.X), FVector::DotProduct(Relative, Frame.Y));
					Local += Out.Polygon.Last();
					Bounds += Point;
				}
				for (FVector2D& Point : Out.Polygon)
				{
					Point -= Local.Min;
				}
				Frame.Origin += Frame.X * Local.Min.X + Frame.Y * Local.Min.Y;
				Out.Size = FVector(Local.Max.X - Local.Min.X, Local.Max.Y - Local.Min.Y, 0.0);
			}
			for (FRoofFaceShape& Face : Shape->Faces)
			{
				Face.Count = Counts[Face.Category == EDreamCityFaceCategory::Side ? 1 : 0];
			}
			// The mass it tops, the first roof on it: what the far view draws over it.
			if (Output.Masses.IsValidIndex(Scope.Mass) && Output.Masses[Scope.Mass].Roof == EDreamCityGrammarRoof::Flat && Output.Masses[Scope.Mass].RoofHeight == 0.0)
			{
				FDreamCityGrammarMass& Mass = Output.Masses[Scope.Mass];
				const double Rise = Bounds.IsValid ? Bounds.Max.Z - Bounds.Min.Z : 0.0;
				Mass.Roof = !Solved.bFlat && Rise > 1.0 ? EDreamCityGrammarRoof::Pitched : EDreamCityGrammarRoof::Flat;
				Mass.RoofHeight = Mass.Roof == EDreamCityGrammarRoof::Pitched ? Rise : 0.0;
			}

			// The ridges, hips and valleys, as lines for comp to hand on: X along each, Y up across it.
			int32 LineCounts[3] = { 0, 0, 0 };
			for (const FDreamCityRoofLine& Line : Solved.Lines)
			{
				const FVector Along = Line.B - Line.A;
				const double Length = Along.Size();
				const FVector X = Length > Tiny ? Along / Length : FVector::ZeroVector;
				const FVector Up = FVector::UpVector - X * FVector::DotProduct(FVector::UpVector, X);
				if (X.IsZero() || Up.Size() <= Tiny)
				{
					continue;
				}
				const int32 Kind = Line.Kind == EDreamCityRoofLineKind::Ridge ? 0 : Line.Kind == EDreamCityRoofLineKind::Hip ? 1 : 2;
				FRoofLineShape& Out = Shape->Lines.AddDefaulted_GetRef();
				Out.Category = Kind == 0 ? EDreamCityFaceCategory::Ridge : Kind == 1 ? EDreamCityFaceCategory::Hip : EDreamCityFaceCategory::Valley;
				Out.Ordinal = LineCounts[Kind]++;
				Out.Length = Length;
				Out.Frame.Origin = Line.A;
				Out.Frame.X = X;
				Out.Frame.Y = Up.GetSafeNormal();
				Out.Frame.Z = FVector::CrossProduct(X, Out.Frame.Y);
			}
			for (FRoofLineShape& Line : Shape->Lines)
			{
				Line.Count = LineCounts[Line.Category == EDreamCityFaceCategory::Ridge ? 0 : Line.Category == EDreamCityFaceCategory::Hip ? 1 : 2];
			}

			// The roof scope's box is the roof's bounds, overhang included.
			const FVector Min = Bounds.IsValid ? Bounds.Min : FVector::ZeroVector;
			for (FRoofFaceShape& Face : Shape->Faces)
			{
				Face.Frame.Origin -= Min;
			}
			for (FRoofLineShape& Line : Shape->Lines)
			{
				Line.Frame.Origin -= Min;
			}
			Geo.Frame = Base;
			Geo.Frame.Origin = Base.ToWorld(Min);
			Geo.Size = Bounds.IsValid ? Bounds.Max - Bounds.Min : FVector::ZeroVector;
			Geo.Shape = EShape::Roof;
			Geo.Roof = Shape;
			Geo.Polygon.Reset();
			Geo.Edges.Reset();
			Geo.Height = 0;
			Geo.Taper = 1;

			const FDreamCityId RoofScope = DreamCity::Grammar::ScopeId(Scope.Root, Scope.Path);
			for (const FDreamCityRoofLine& Line : Solved.Lines)
			{
				FDreamCityGrammarRoofLine& Out = Output.RoofLines.AddDefaulted_GetRef();
				Out.A = Base.ToWorld(Line.A);
				Out.B = Base.ToWorld(Line.B);
				if (Scope.Geo.Bend)
				{
					Out.A = Scope.Geo.Bend->Bent(Out.A);
					Out.B = Scope.Geo.Bend->Bent(Out.B);
				}
				Out.Kind = Line.Kind;
				Out.Scope = RoofScope;
			}
			return true;
		}

		// ------------------------------------------------------------------ tails

		void RunTail(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			switch (Rule.Tail)
			{
			case EDreamCityRuleTail::Successors:
				for (const FDreamCityGrammarSuccessor& Successor : Rule.Successors)
				{
					if (Grammar.Symbols.IsValidIndex(Successor.Symbol))
					{
						FGeometry Copy = Scope.Geo;
						FScope Child = MakeChild(Scope, Successor.Symbol, FStringView(), MoveTemp(Copy));
						ExpandScope(Child);
					}
				}
				break;

			case EDreamCityRuleTail::Weighted:
			{
				TArray<double, TInlineAllocator<8>> Weights;
				for (const FDreamCityGrammarSuccessor& Successor : Rule.Successors)
				{
					Weights.Add(Eval(Successor.Weight, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn));
				}
				const int32 Pick = RandomOf(&Scope).Weighted(Weights);
				if (Pick != INDEX_NONE && Grammar.Symbols.IsValidIndex(Rule.Successors[Pick].Symbol))
				{
					// The chosen symbol is the next path segment: a pick moves only what lies below it.
					FGeometry Copy = Scope.Geo;
					FScope Child = MakeChild(Scope, Rule.Successors[Pick].Symbol, FStringView(), MoveTemp(Copy));
					ExpandScope(Child);
				}
				break;
			}

			case EDreamCityRuleTail::Comp:
				if (Rule.Comp.bEdges)
				{
					if (Scope.Geo.Shape == EShape::Footprint || Scope.Geo.Shape == EShape::Mass)
					{
						CompEdges(Rule, Scope);
					}
					else
					{
						NotApplicable(Scope, TEXT("comp(Edges)"), Rule.TailLine, Rule.TailColumn);
					}
				}
				else if (Scope.Geo.Shape == EShape::Mass)
				{
					NoteFootprint(Scope);
					NoteMass(Scope);
					CompMass(Rule, Scope);
				}
				else if (Scope.Geo.Shape == EShape::Roof)
				{
					CompRoof(Rule, Scope);
				}
				else
				{
					NotApplicable(Scope, TEXT("comp(Faces)"), Rule.TailLine, Rule.TailColumn);
				}
				break;

			case EDreamCityRuleTail::Split:
				RunSplit(Rule, Scope);
				break;

			case EDreamCityRuleTail::Terminal:
				RunTerminal(Rule, Scope);
				break;

			case EDreamCityRuleTail::Scatter:
				RunScatter(Rule, Scope);
				break;

			case EDreamCityRuleTail::Occupy:
				RunOccupy(Rule, Scope);
				break;

			case EDreamCityRuleTail::Lining:
				RunLining(Rule, Scope);
				break;

			default:
				break;
			}
		}

		// ------------------------------------------------------------------ lining

		/**
		 * lining() Symbol, in a room grammar: a face of the room less the holes in its wall -- its shop's windows' glass and doors,
		 * its staff door -- as upright strips side by side, each cut where a hole begins or ends along the wall and the strip
		 * then cut round the holes in it, strips of the same cuts one, each piece a scope of Symbol's on the face, set back as far
		 * as the room's lining lies behind the wall (FDreamCityGrammarRoomSpace::Behind): a front wall's meets its facade. Then
		 * each hole a scope of the symbol lining names for its kind -- Window, Door, Staff -- set back as far, where it names one.
		 * A face that is no wall of the room, or one without holes, is lined whole. What is laid in the lining or its holes keeps
		 * off no ground keep keeps clear: it is the wall.
		 */
		void RunLining(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const int32 Symbol = Rule.Successors.IsEmpty() ? INDEX_NONE : Rule.Successors[0].Symbol;
			if (!Grammar.Symbols.IsValidIndex(Symbol))
			{
				return;
			}
			const FGeometry& Face = Scope.Geo;
			if (Face.Shape != EShape::Face)
			{
				NotApplicable(Scope, TEXT("lining"), Rule.TailLine, Rule.TailColumn);
				return;
			}
			const FDreamCityGrammarRoomSpace* Room = Options.Room;
			const int32 Wall = Face.FaceEdge;
			const int32 Count = Lot.Polygon.Num();
			const bool bWall = Room && Lot.Polygon.IsValidIndex(Wall) && !Face.Bend && Face.bHasFaceCategory
				&& Face.FaceCategory != EDreamCityFaceCategory::Top && Face.FaceCategory != EDreamCityFaceCategory::Bottom;
			const double Behind = bWall && Room->Behind.IsValidIndex(Wall) ? FMath::Max(Room->Behind[Wall], 0.0) : 0.0;

			// The holes in it, in the face's own axes, clipped to its box, and what each grows.
			TArray<FBox2D, TInlineAllocator<8>> Holes;
			TArray<int32, TInlineAllocator<8>> HoleSymbols;
			if (bWall)
			{
				const FVector2D Start = Lot.Polygon[Wall];
				const FVector2D Way = (Lot.Polygon[(Wall + 1) % Count] - Start).GetSafeNormal();
				for (const FDreamCityGrammarHole& Hole : Room->Holes)
				{
					if (Hole.Edge != Wall)
					{
						continue;
					}
					FBox2D Box(ForceInit);
					for (const double Run : { Hole.Along.X, Hole.Along.Y })
					{
						for (const double Rise : { Hole.Rise.X, Hole.Rise.Y })
						{
							const FVector Relative = FVector(Start + Way * Run, Lot.BaseZ + Rise) - Face.Frame.Origin;
							Box += FVector2D(FVector::DotProduct(Relative, Face.Frame.X), FVector::DotProduct(Relative, Face.Frame.Y));
						}
					}
					Box.Min = FVector2D(FMath::Max(Box.Min.X, 0.0), FMath::Max(Box.Min.Y, 0.0));
					Box.Max = FVector2D(FMath::Min(Box.Max.X, Face.Size.X), FMath::Min(Box.Max.Y, Face.Size.Y));
					if (Box.Max.X - Box.Min.X > Tiny && Box.Max.Y - Box.Min.Y > Tiny)
					{
						Holes.Add(Box);
						const int32 Grows = 1 + static_cast<int32>(Hole.Kind);
						HoleSymbols.Add(Rule.Successors.IsValidIndex(Grows) ? Rule.Successors[Grows].Symbol : INDEX_NONE);
					}
				}
			}

			// Strips across the face, each the runs up it its holes leave; a strip of the same runs as the one before is one with it.
			struct FStrip
			{
				double From = 0.0;
				double To = 0.0;
				TArray<FVector2D, TInlineAllocator<4>> Runs;
			};
			TArray<double, TInlineAllocator<16>> Cuts = { 0.0, Face.Size.X };
			for (const FBox2D& Hole : Holes)
			{
				Cuts.Add(Hole.Min.X);
				Cuts.Add(Hole.Max.X);
			}
			Cuts.Sort();
			TArray<FStrip, TInlineAllocator<8>> Strips;
			for (int32 Index = 0; Index + 1 < Cuts.Num(); ++Index)
			{
				const double From = Cuts[Index];
				const double To = Cuts[Index + 1];
				if (To - From <= Tiny)
				{
					continue;
				}
				const double Middle = (From + To) * 0.5;
				TArray<FVector2D, TInlineAllocator<4>> Covered;
				for (const FBox2D& Hole : Holes)
				{
					if (Hole.Min.X < Middle && Middle < Hole.Max.X)
					{
						Covered.Add(FVector2D(Hole.Min.Y, Hole.Max.Y));
					}
				}
				Covered.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
				FStrip Strip;
				Strip.From = From;
				Strip.To = To;
				double Up = 0.0;
				for (const FVector2D& Hole : Covered)
				{
					if (Hole.X - Up > Tiny)
					{
						Strip.Runs.Add(FVector2D(Up, Hole.X));
					}
					Up = FMath::Max(Up, Hole.Y);
				}
				if (Face.Size.Y - Up > Tiny)
				{
					Strip.Runs.Add(FVector2D(Up, Face.Size.Y));
				}
				if (!Strips.IsEmpty() && FMath::IsNearlyEqual(Strips.Last().To, From, Tiny) && Strips.Last().Runs == Strip.Runs)
				{
					Strips.Last().To = To;
					continue;
				}
				Strips.Add(MoveTemp(Strip));
			}

			TArray<FGeometry, TInlineAllocator<16>> Pieces;
			for (const FStrip& Strip : Strips)
			{
				FGeometry Column;
				if (!CutCell(Face, 0, Strip.From, Strip.To, Column))
				{
					continue;
				}
				for (const FVector2D& Run : Strip.Runs)
				{
					FGeometry Piece;
					if (CutCell(Column, 1, Run.X, Run.Y, Piece))
					{
						Piece.Frame.Origin -= Piece.Frame.Z * Behind;
						Pieces.Add(MoveTemp(Piece));
					}
				}
			}
			for (int32 Index = 0; Index < Pieces.Num() && !bAborted; ++Index)
			{
				TStringBuilder<32> Selector;
				Selector << TEXT("[lining.") << Index << TEXT(']');
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Pieces[Index]));
				Child.Index = Index;
				Child.Count = Pieces.Num();
				Child.bFirst = Index == 0;
				Child.bLast = Index == Pieces.Num() - 1;
				Child.Kept.Reset();
				ExpandScope(Child);
			}
			// What each hole grows, in it, as far back as the lining round it: a staff door's door.
			for (int32 Index = 0; Index < Holes.Num() && !bAborted; ++Index)
			{
				FGeometry Column;
				FGeometry Opening;
				if (!Grammar.Symbols.IsValidIndex(HoleSymbols[Index]) || !CutCell(Face, 0, Holes[Index].Min.X, Holes[Index].Max.X, Column)
					|| !CutCell(Column, 1, Holes[Index].Min.Y, Holes[Index].Max.Y, Opening))
				{
					continue;
				}
				Opening.Frame.Origin -= Opening.Frame.Z * Behind;
				TStringBuilder<32> Selector;
				Selector << TEXT("[hole.") << Index << TEXT(']');
				FScope Child = MakeChild(Scope, HoleSymbols[Index], Selector.ToView(), MoveTemp(Opening));
				Child.Index = Index;
				Child.Count = Holes.Num();
				Child.bFirst = Index == 0;
				Child.bLast = Index == Holes.Num() - 1;
				Child.Kept.Reset();
				ExpandScope(Child);
			}
		}

		// ------------------------------------------------------------------ scatter

		/** More places than this in the box of a scope scattered over and it is not scattered over (DCG5023). */
		static constexpr int32 MaxScatterPlaces = 1 << 16;

		/**
		 * scatter(Spacing, Density, Margin) Symbol: the pattern of DreamCity::Scatter laid over the scope's plane -- a level
		 * scope's from the world's origin, a profile's from where the road starts (road.u along its Y), an upright one's from its
		 * own -- and each place of it in the scope, Margin or more in from its outline, a square scope of the symbol's, Spacing
		 * across, its middle on the place and its axes the scope's, named Symbol[tile x.tile y.index]. A place is kept where its
		 * rank is under Density evaluated in its own scope. The places kept are expanded in order, by tile and index.
		 */
		void RunScatter(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FGeometry& Geo = Scope.Geo;
			if (Geo.Shape != EShape::Footprint && Geo.Shape != EShape::Face)
			{
				NotApplicable(Scope, TEXT("scatter"), Rule.TailLine, Rule.TailColumn);
				return;
			}
			const int32 Symbol = Rule.Successors.IsEmpty() ? INDEX_NONE : Rule.Successors[0].Symbol;
			if (!Grammar.Symbols.IsValidIndex(Symbol))
			{
				return;
			}
			const FDreamCityGrammarScatter& Scatter = Rule.Scatter;
			const double Spacing = Eval(Scatter.Spacing, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
			if (!(Spacing > Tiny) || !FMath::IsFinite(Spacing))
			{
				Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("a scatter's Spacing is a length over 0, got %g (first at %s): nothing is scattered"), Spacing, *Scope.Path));
				return;
			}
			double Margin = 0.0;
			if (Scatter.Margin != INDEX_NONE)
			{
				Margin = Eval(Scatter.Margin, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Margin = FMath::IsFinite(Margin) ? FMath::Max(Margin, 0.0) : 0.0;
			}

			// The scope's outline in its own axes, and the plane the pattern is laid over: a level scope's the world's ground
			// plan -- along a road, its straightened plan, Y from where the road starts -- an upright scope's its own axes.
			const TArray<FVector2D> Outline = Geo.Polygon.Num() >= 3 ? Geo.Polygon
				: TArray<FVector2D>{ FVector2D::ZeroVector, FVector2D(Geo.Size.X, 0.0), FVector2D(Geo.Size.X, Geo.Size.Y), FVector2D(0.0, Geo.Size.Y) };
			const bool bLevel = Geo.Frame.Z.Z > LevelCosine;
			const double* RoadU = Section ? Section->Values.Find(DreamCity::RoadValues::U) : nullptr;
			const FVector2D Along(0.0, RoadU ? *RoadU : 0.0);
			const FVector2D Origin(Geo.Frame.Origin.X, Geo.Frame.Origin.Y);
			const FVector2D AxisX(Geo.Frame.X.X, Geo.Frame.X.Y);
			const FVector2D AxisY(Geo.Frame.Y.X, Geo.Frame.Y.Y);
			const auto ToPlane = [&](const FVector2D& Local)
			{
				return bLevel ? Origin + AxisX * Local.X + AxisY * Local.Y + Along : Local;
			};
			const auto FromPlane = [&](const FVector2D& Plane)
			{
				const FVector2D Flat = Plane - Along - Origin;
				return bLevel ? FVector2D(FVector2D::DotProduct(Flat, AxisX), FVector2D::DotProduct(Flat, AxisY)) : Plane;
			};
			FBox2D Bounds(ForceInit);
			for (const FVector2D& Point : Outline)
			{
				Bounds += ToPlane(Point);
			}
			TArray<DreamCity::Scatter::FPlace> Places;
			const uint64 Seed = DreamCity::SeedFor(Scope.RootSeed, Scope.Path + TEXT("/scatter"));
			if (!DreamCity::Scatter::Places(Bounds, Spacing, Seed, MaxScatterPlaces, Places))
			{
				Report(Codes::TooManyRepeats, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("a scatter %g cm apart would try more than %d places (first at %s): nothing is scattered"), Spacing, MaxScatterPlaces, *Scope.Path));
				return;
			}

			// Each place in the outline and Margin in from it, as a square scope of its own.
			// A level scope's place is where the pattern puts it in the world, whatever its scope's frame: a scope changed
			// elsewhere, its frame moved with its box, lays it to the bit where it lay.
			const auto MakePlace = [&](const DreamCity::Scatter::FPlace& Place, const FVector2D& Local)
			{
				FGeometry Square = Geo;
				const double Half = Spacing * 0.5;
				const FVector Middle = bLevel ? FVector(Place.At - Along, Geo.Frame.ToWorld(FVector(Local, 0.0)).Z) : Geo.Frame.ToWorld(FVector(Local, 0.0));
				Square.Frame.Origin = Middle - Geo.Frame.X * Half - Geo.Frame.Y * Half;
				Square.Size = FVector(Spacing, Spacing, 0.0);
				Square.Polygon = { FVector2D::ZeroVector, FVector2D(Spacing, 0.0), FVector2D(Spacing, Spacing), FVector2D(0.0, Spacing) };
				Square.Edges.Init(INDEX_NONE, 4);
				Square.Height = 0.0;
				Square.Taper = 1.0;
				Square.TaperCenter = FVector2D::ZeroVector;
				TStringBuilder<32> Selector;
				Selector << TEXT('[') << Place.Tile.X << TEXT('.') << Place.Tile.Y << TEXT('.') << Place.Index << TEXT(']');
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Square));
				Child.Row = FVector::ZeroVector;
				Child.bScattered = true;
				return Child;
			};
			struct FKept
			{
				int32 Place = INDEX_NONE;
				FVector2D Local = FVector2D::ZeroVector;
			};
			TArray<FKept> Kept;
			for (int32 Index = 0; Index < Places.Num() && !bAborted; ++Index)
			{
				const DreamCity::Scatter::FPlace& Place = Places[Index];
				const FVector2D Local = FromPlane(Place.At);
				if (!DreamCity::Polygon::Contains(Outline, Local) || (Margin > 0.0 && DistanceToOutline(Outline, Local) < Margin))
				{
					continue;
				}
				double Density = 1.0;
				if (Scatter.Density != INDEX_NONE)
				{
					// In a scope of the place's own, which is thrown away: what Density draws does not move what its rule draws.
					FScope Trial = MakePlace(Place, Local);
					Density = Eval(Scatter.Density, &Trial, EdgeOf(Trial), Rule.TailLine, Rule.TailColumn);
					Density = FMath::IsFinite(Density) ? Density : 0.0;
				}
				if (Place.Rank < Density)
				{
					Kept.Add({ Index, Local });
				}
			}
			for (int32 Index = 0; Index < Kept.Num() && !bAborted; ++Index)
			{
				FScope Child = MakePlace(Places[Kept[Index].Place], Kept[Index].Local);
				Child.Index = Index;
				Child.Count = Kept.Num();
				Child.bFirst = Index == 0;
				Child.bLast = Index == Kept.Num() - 1;
				ExpandScope(Child);
			}
		}

		/**
		 * occupy(Of, Reach) Symbol: ground an occupant holds, Symbol growing in it. Of the scope: the scope itself, held by it,
		 * Symbol[held]. Of a street's doors (a street profile's band along its road): either side of each way out on foot of
		 * that kind whose path crosses the street line along the band, on the band's side of the road -- from the door's own
		 * way out to the next way out each way, halfway to a door, to a driveway's edge, Reach at most -- each a scope of its
		 * own held by the door, Symbol[<door>.0] before it along the road and Symbol[<door>.1] after, scope.index 0 and 1.
		 * The ground held is the output's (Territories), and what is laid on it says whose it is.
		 */
		void RunOccupy(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FGeometry& Geo = Scope.Geo;
			const int32 Symbol = Rule.Successors.IsEmpty() ? INDEX_NONE : Rule.Successors[0].Symbol;
			if (!Grammar.Symbols.IsValidIndex(Symbol))
			{
				return;
			}
			if (Geo.Shape != EShape::Footprint || !(Geo.Frame.Z.Z > LevelCosine) || Geo.Bend)
			{
				Report(Codes::OccupyNotLevel, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("occupy holds ground, a level scope's -- a lot, a yard, a band of a street -- not %s (at %s): nothing is held"), ShapeName(Geo.Shape), *Scope.Path));
				return;
			}
			const auto Box = [](const FVector& Size)
			{
				return TArray<FVector2D>{ FVector2D::ZeroVector, FVector2D(Size.X, 0.0), FVector2D(Size.X, Size.Y), FVector2D(0.0, Size.Y) };
			};
			// Its outline where the scope stands, a point every metre along an edge at most, so that along a road it bends on
			// as the road does.
			const auto RingOf = [](const FGeometry& Ground, const TArray<FVector2D>& Outline)
			{
				TArray<FVector> Ring;
				for (int32 Index = 0; Index < Outline.Num(); ++Index)
				{
					const FVector2D& From = Outline[Index];
					const FVector2D& To = Outline[(Index + 1) % Outline.Num()];
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 100.0));
					for (int32 Step = 0; Step < Steps; ++Step)
					{
						Ring.Add(Ground.Frame.ToWorld(FVector(FMath::Lerp(From, To, double(Step) / Steps), 0.0)));
					}
				}
				return Ring;
			};
			const auto Hold = [this](const FDreamCityId& Owner, const EDreamCityTerritoryKind Kind, TArray<FVector> Ring)
			{
				FDreamCityGrammarTerritory& Held = Output.Territories.AddDefaulted_GetRef();
				Held.Owner = Owner;
				Held.Kind = Kind;
				Held.Ring = MoveTemp(Ring);
				return Output.Territories.Num() - 1;
			};
			const FDreamCityGrammarOccupy& Occupy = Rule.Occupy;
			if (Occupy.Of == EDreamCityOccupyOf::Scope)
			{
				const int32 Held = Hold(DreamCity::Grammar::ScopeId(Scope.Root, Scope.Path), EDreamCityTerritoryKind::Ground, RingOf(Geo, Geo.Polygon.Num() >= 3 ? Geo.Polygon : Box(Geo.Size)));
				FScope Child = MakeChild(Scope, Symbol, TEXT("[held]"), FGeometry(Geo));
				Child.Territory = Held;
				ExpandScope(Child);
				return;
			}
			if (!Section)
			{
				return;
			}
			// The band in its section, X across from the street line on a driver's right and Y along the road, its own axes
			// the section's.
			if (!(Geo.Frame.X.X > LevelCosine && Geo.Frame.Y.Y > LevelCosine))
			{
				Report(Codes::OccupyNotLevel, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("occupy holds ground by a street's doors in a band laid along the road, its axes the section's (at %s): nothing is held"), *Scope.Path));
				return;
			}
			double Reach = 600.0;
			if (Occupy.Reach != INDEX_NONE)
			{
				const double Given = Eval(Occupy.Reach, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Reach = FMath::IsFinite(Given) ? FMath::Max(Given, 0.0) : 0.0;
			}
			const double Y0 = Geo.Frame.Origin.Y;
			const double Y1 = Geo.Frame.Origin.Y + Geo.Size.Y;
			const bool bRight = Geo.Frame.Origin.X + Geo.Size.X * 0.5 < Section->Width * 0.5;
			TArray<const FDreamCitySectionWay*> Side;
			for (const FDreamCitySectionWay& Way : Section->Ways)
			{
				if (Way.bRight == bRight)
				{
					Side.Add(&Way);
				}
			}
			Side.Sort([](const FDreamCitySectionWay& A, const FDreamCitySectionWay& B) { return A.Along != B.Along ? A.Along < B.Along : A.Id < B.Id; });
			const auto Holds = [&Occupy](const FDreamCitySectionWay& Way)
			{
				return Occupy.Of == EDreamCityOccupyOf::Door ? Way.Kind != EDreamCityWayKind::Drive
					: Occupy.Of == EDreamCityOccupyOf::Shop ? Way.Kind == EDreamCityWayKind::Shop : Way.Kind == EDreamCityWayKind::Home;
			};
			for (int32 Index = 0; Index < Side.Num() && !bAborted; ++Index)
			{
				const FDreamCitySectionWay& Way = *Side[Index];
				if (!Holds(Way) || Way.Along < Y0 || Way.Along >= Y1)
				{
					continue;
				}
				// To the next way out each way: halfway to a door, to a driveway's edge, never over a way's own ground.
				double From = FMath::Max(Y0, Way.Along - Reach);
				if (Index > 0)
				{
					const FDreamCitySectionWay& Before = *Side[Index - 1];
					const double Edge = Before.Along + Before.Width * 0.5;
					From = FMath::Max(From, Before.Kind == EDreamCityWayKind::Drive ? Edge : FMath::Max(Edge, (Before.Along + Way.Along) * 0.5));
				}
				double To = FMath::Min(Y1, Way.Along + Reach);
				if (Index + 1 < Side.Num())
				{
					const FDreamCitySectionWay& After = *Side[Index + 1];
					const double Edge = After.Along - After.Width * 0.5;
					To = FMath::Min(To, After.Kind == EDreamCityWayKind::Drive ? Edge : FMath::Min(Edge, (After.Along + Way.Along) * 0.5));
				}
				const double Cells[2][2] = { { From, Way.Along - Way.Width * 0.5 }, { Way.Along + Way.Width * 0.5, To } };
				for (int32 Cell = 0; Cell < 2 && !bAborted; ++Cell)
				{
					const double A = Cells[Cell][0];
					const double B = Cells[Cell][1];
					if (B - A < LeastHeld)
					{
						continue;
					}
					FGeometry Ground = Geo;
					Ground.Frame.Origin = Geo.Frame.ToWorld(FVector(0.0, A - Y0, 0.0));
					Ground.Size = FVector(Geo.Size.X, B - A, Geo.Size.Z);
					Ground.Polygon = Box(Ground.Size);
					Ground.Edges.Init(INDEX_NONE, 4);
					const int32 Held = Hold(Way.Id, EDreamCityTerritoryKind::Door, RingOf(Ground, Ground.Polygon));
					TStringBuilder<48> Selector;
					Selector << TEXT('[') << Way.Id.ToString() << TEXT('.') << Cell << TEXT(']');
					FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Ground));
					Child.Index = Cell;
					Child.Count = 2;
					Child.bFirst = Cell == 0;
					Child.bLast = Cell == 1;
					Child.Territory = Held;
					Child.DoorLot = &Way.LotValues;
					ExpandScope(Child);
				}
			}
		}

		/** The least length along a street a door's ground is held at, cm: less is none. */
		static constexpr double LeastHeld = 10.0;

		/** How steeply a sign's or an ad's face may look up or down and still lean (FDreamCityGrammarPoint::bLeans): the up of the
		 *  way it looks, sin 87 degrees. Steeper, it stands level. */
		static constexpr double MostLean = 0.9986;

		/** How far a point is from the nearest edge of an outline. */
		static double DistanceToOutline(const TArray<FVector2D>& Outline, const FVector2D& Point)
		{
			double Least = TNumericLimits<double>::Max();
			for (int32 Index = 0, Previous = Outline.Num() - 1; Index < Outline.Num(); Previous = Index++)
			{
				const FVector2D& A = Outline[Previous];
				const FVector2D Edge = Outline[Index] - A;
				const double Length2 = Edge.SizeSquared();
				const double T = Length2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Edge) / Length2, 0.0, 1.0) : 0.0;
				Least = FMath::Min(Least, FVector2D::Distance(Point, A + Edge * T));
			}
			return Least;
		}

		// ------------------------------------------------------------------ comp

		/** The side face over polygon edge Edge of a mass, between local heights From and To; carried on past the edge's
		 *  end by Past along it. */
		static bool MakeSideFace(const FGeometry& Mass, const int32 Edge, const double From, const double To, FGeometry& Out, const double Past = 0.0)
		{
			const int32 Count = Mass.Polygon.Num();
			const auto At = [&Mass](const FVector2D& Point, const double Height)
			{
				const double Scale = 1.0 + (Mass.Taper - 1.0) * (Mass.Height > 0 ? Height / Mass.Height : 0.0);
				const FVector2D Scaled = Mass.TaperCenter + (Point - Mass.TaperCenter) * Scale;
				return FVector(Scaled.X, Scaled.Y, Height);
			};
			const FVector2D& Start = Mass.Polygon[Edge];
			const FVector2D End = Mass.Polygon[(Edge + 1) % Count] + (Mass.Polygon[(Edge + 1) % Count] - Start).GetSafeNormal() * Past;
			const FVector BottomStart = At(Start, From);
			const FVector BottomEnd = At(End, From);
			const FVector TopEnd = At(End, To);
			const FVector TopStart = At(Start, To);

			FFrame Local;
			Local.Origin = BottomStart;
			Local.X = (BottomEnd - BottomStart).GetSafeNormal();
			if (Local.X.IsZero())
			{
				return false;
			}
			Local.Z = FVector::CrossProduct(Local.X, TopStart - BottomStart).GetSafeNormal();
			if (Local.Z.IsZero())
			{
				return false;
			}
			Local.Y = FVector::CrossProduct(Local.Z, Local.X);

			Out = FGeometry();
			Out.Shape = EShape::Face;
			Out.Frame = Mass.Frame.Compose(Local);
			for (const FVector& Corner : { BottomStart, BottomEnd, TopEnd, TopStart })
			{
				const FVector Relative = Corner - Local.Origin;
				const FVector2D Point(FVector::DotProduct(Relative, Local.X), FVector::DotProduct(Relative, Local.Y));
				if (Out.Polygon.IsEmpty() || FVector2D::Distance(Out.Polygon.Last(), Point) > Tiny)
				{
					Out.Polygon.Add(Point);
				}
			}
			if (Out.Polygon.Num() >= 2 && FVector2D::Distance(Out.Polygon.Last(), Out.Polygon[0]) <= Tiny)
			{
				Out.Polygon.Pop();
			}
			if (Out.Polygon.Num() < 3)
			{
				return false;
			}
			Out.Edges.Init(INDEX_NONE, Out.Polygon.Num());
			Out.FaceEdge = Mass.Edges.IsValidIndex(Edge) ? Mass.Edges[Edge] : INDEX_NONE;
			NormalizeBounds(Out);
			return true;
		}

		/** The side face over Edges polygon edges of an upright, untapered mass from edge First on, between local heights
		 *  From and To: one face round their bend, straightened. */
		static bool MakeBentFace(const FGeometry& Mass, const int32 First, const int32 Edges, const double From, const double To, FGeometry& Out, const double Past = 0.0)
		{
			const int32 Count = Mass.Polygon.Num();
			const TSharedRef<FBend> Bend = MakeShared<FBend>();
			double Along = 0;
			for (int32 Step = 0; Step <= Edges; ++Step)
			{
				const FVector2D& Point = Mass.Polygon[(First + Step) % Count];
				const FVector World = Mass.Frame.ToWorld(FVector(Point.X, Point.Y, From));
				if (Step > 0)
				{
					const FVector Run = World - Bend->Points.Last();
					const double Length = Run.Size();
					if (Length <= Tiny)
					{
						return false;
					}
					Bend->Directions.Add(Run / Length);
					Along += Length;
				}
				Bend->Points.Add(World);
				Bend->Along.Add(Along);
			}
			if (To - From <= Tiny)
			{
				return false;
			}
			// Carried on past the last edge's end along it, and the straightened face with it.
			Bend->Points.Last() += Bend->Directions.Last() * Past;
			Bend->Along.Last() += Past;
			Along += Past;
			FFrame& Base = Bend->Base;
			Base.Origin = Bend->Points[0];
			Base.X = Bend->Directions[0];
			Base.Z = FVector::CrossProduct(Base.X, Mass.Frame.Z).GetSafeNormal();
			Base.Y = FVector::CrossProduct(Base.Z, Base.X);

			// The bend as a curve, and the space it measures: the face's frame with the way the face runs turned a
			// right angle about up for Y -- the face's outward Z points to the left of it.
			Bend->Curve = FDreamCityDeformCurve::Through(Bend->Points, Bend->Along);
			FFrame Measure;
			Measure.Origin = Base.Origin;
			Measure.X = FVector(FVector2D(Base.X).GetSafeNormal(), 0.0);
			Measure.Z = FVector::UpVector;
			Measure.Y = FVector::CrossProduct(Measure.Z, Measure.X);
			Bend->ToCurve = FTransform(Measure.Rotation(), Measure.Origin).Inverse();

			Out = FGeometry();
			Out.Shape = EShape::Face;
			Out.Frame = Base;
			Out.Polygon = { FVector2D::ZeroVector, FVector2D(Along, 0.0), FVector2D(Along, To - From), FVector2D(0.0, To - From) };
			Out.Edges.Init(INDEX_NONE, Out.Polygon.Num());
			Out.FaceEdge = Mass.Edges.IsValidIndex(First) ? Mass.Edges[First] : INDEX_NONE;
			Out.Bend = Bend;
			NormalizeBounds(Out);
			return true;
		}

		static bool MakeTopFace(const FGeometry& Mass, FGeometry& Out)
		{
			if (Mass.Taper <= Tiny)
			{
				return false;
			}
			Out = FGeometry();
			Out.Shape = EShape::Face;
			Out.Frame = Mass.Frame;
			Out.Frame.Origin = Mass.Frame.ToWorld(FVector(0, 0, Mass.Height));
			for (const FVector2D& Point : Mass.Polygon)
			{
				Out.Polygon.Add(Mass.TaperCenter + (Point - Mass.TaperCenter) * Mass.Taper);
			}
			Out.Edges = Mass.Edges;
			NormalizeBounds(Out);
			return true;
		}

		/** A face turned half round to look the other way -- about its X, a top or a bottom, its X kept; else about its Y, a side,
		 *  its up kept -- the polygon mirrored and reversed to stay counter-clockwise: what a room's faces are, looking into it. */
		static void TurnFace(FGeometry& Face, const bool bAboutX)
		{
			const int32 Count = Face.Polygon.Num();
			TArray<FVector2D> Points;
			TArray<int32> Edges;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector2D& Point = Face.Polygon[Count - 1 - Index];
				Points.Add(bAboutX ? FVector2D(Point.X, -Point.Y) : FVector2D(-Point.X, Point.Y));
				const int32 Old = (2 * Count - 2 - Index) % Count;
				Edges.Add(Face.Edges.IsValidIndex(Old) ? Face.Edges[Old] : INDEX_NONE);
			}
			(bAboutX ? Face.Frame.Y : Face.Frame.X) *= -1.0;
			Face.Frame.Z *= -1.0;
			Face.Polygon = MoveTemp(Points);
			Face.Edges = MoveTemp(Edges);
			if (!bAboutX)
			{
				Swap(Face.StartTurn, Face.EndTurn);
			}
			NormalizeBounds(Face);
		}

		static void MakeBottomFace(const FGeometry& Mass, FGeometry& Out)
		{
			// Seen from below: X stays, Y and Z flip, and the polygon is mirrored and reversed to stay
			// counter-clockwise; edge j of the result is edge (n - 2 - j) of the base.
			const int32 Count = Mass.Polygon.Num();
			Out = FGeometry();
			Out.Shape = EShape::Face;
			Out.Frame = Mass.Frame;
			Out.Frame.Y = -Mass.Frame.Y;
			Out.Frame.Z = -Mass.Frame.Z;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector2D& Point = Mass.Polygon[Count - 1 - Index];
				Out.Polygon.Emplace(Point.X, -Point.Y);
				Out.Edges.Add(Mass.Edges.IsValidIndex((2 * Count - 2 - Index) % Count) ? Mass.Edges[(2 * Count - 2 - Index) % Count] : INDEX_NONE);
			}
			NormalizeBounds(Out);
		}

		struct FCompFace
		{
			FGeometry Geo;
			EDreamCityFaceCategory Category = EDreamCityFaceCategory::Side;
			int32 Ordinal = 0;
			/** A shared wall built by its owner: hangs off the party identity. */
			bool bParty = false;
			/** The additional exposed face below a raised neighbour; the upper face keeps its existing path. */
			bool bBelowParty = false;
			int32 LotEdge = INDEX_NONE;
		};

		/** How far neighbouring edges may turn and still be one face round a bend, degrees, unless comp says. */
		static constexpr double DefaultBend = 20.0;

		/**
		 * A mass's side faces, each its first polygon edge and how many edges it stands on, in the order comp numbers
		 * them. Neighbouring edges are one face when they are of one category other than Party, face the same road or
		 * neighbour with the same tags, and turn by no more than comp's Bend where they meet: a street's curve, drawn as
		 * many short edges, is one facade. A mass that leans or tapers, or stands under a bend already, has a face per
		 * edge; so has one whose edges all turn too far, in polygon order as before.
		 */
		TArray<TPair<int32, int32>> RunsRoundBends(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FGeometry& Mass = Scope.Geo;
			const int32 Count = Mass.Polygon.Num();
			TArray<TPair<int32, int32>> Runs;
			const bool bUpright = FVector::DotProduct(Mass.Frame.Z, FVector::UpVector) > 1.0 - 1e-6;
			double Limit = 0.0;
			// A room's walls are each a face of their own.
			if (!Mass.Bend && bUpright && Mass.Taper == 1.0 && !Grammar.bRoom)
			{
				Limit = Rule.Comp.Bend == INDEX_NONE ? DefaultBend : Eval(Rule.Comp.Bend, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
			}
			const double CosLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Limit, 0.0, 89.0)));
			TArray<bool> Joins;
			Joins.Init(false, Count);
			bool bAnyJoins = false;
			for (int32 Edge = 0; Edge < Count && Limit > 0.0; ++Edge)
			{
				const int32 Next = (Edge + 1) % Count;
				const int32 A = Mass.Edges.IsValidIndex(Edge) ? Mass.Edges[Edge] : INDEX_NONE;
				const int32 B = Mass.Edges.IsValidIndex(Next) ? Mass.Edges[Next] : INDEX_NONE;
				const EDreamCityFaceCategory Category = CategoryOfLotEdge(A);
				if (Category == EDreamCityFaceCategory::Party || CategoryOfLotEdge(B) != Category || Lot.Edges.IsValidIndex(A) != Lot.Edges.IsValidIndex(B))
				{
					continue;
				}
				if (Lot.Edges.IsValidIndex(A) && (!(Lot.Edges[A].Neighbor == Lot.Edges[B].Neighbor) || Lot.Edges[A].Tags != Lot.Edges[B].Tags))
				{
					continue;
				}
				const FVector2D In = (Mass.Polygon[Next] - Mass.Polygon[Edge]).GetSafeNormal();
				const FVector2D Out = (Mass.Polygon[(Next + 1) % Count] - Mass.Polygon[Next]).GetSafeNormal();
				Joins[Edge] = FVector2D::DotProduct(In, Out) >= CosLimit;
				bAnyJoins |= Joins[Edge];
			}
			if (!bAnyJoins)
			{
				for (int32 Edge = 0; Edge < Count; ++Edge)
				{
					Runs.Emplace(Edge, 1);
				}
				return Runs;
			}

			// From an edge the one before does not join, so no run is cut in two; edges that all join round are one run.
			int32 Start = INDEX_NONE;
			for (int32 Edge = 0; Edge < Count && Start == INDEX_NONE; ++Edge)
			{
				Start = Joins[(Edge + Count - 1) % Count] ? INDEX_NONE : Edge;
			}
			if (Start == INDEX_NONE)
			{
				Runs.Emplace(0, Count);
				return Runs;
			}
			for (int32 Step = 0; Step < Count;)
			{
				const int32 First = (Start + Step) % Count;
				int32 Length = 1;
				while (Step + Length < Count && Joins[(First + Length - 1) % Count])
				{
					++Length;
				}
				Runs.Emplace(First, Length);
				Step += Length;
			}
			Runs.Sort([Count](const TPair<int32, int32>& A, const TPair<int32, int32>& B)
			{
				const int32 KeyA = A.Key + A.Value > Count ? -1 : A.Key;
				const int32 KeyB = B.Key + B.Value > Count ? -1 : B.Key;
				return KeyA < KeyB;
			});
			return Runs;
		}

		/** How far, in all, the outline under a scope on a face round a bend turns in at the corners within the scope's length,
		 *  degrees (scope.bend_in): each inside corner's turn, as TurnAt measures it, of those the scope's box reaches past. */
		static double BendIn(const FScope& Scope)
		{
			const FBend* Bend = Scope.Geo.Bend.Get();
			if (!Bend)
			{
				return 0.0;
			}
			const FFrame& Frame = Scope.Geo.Frame;
			const double A = Bend->AlongOf(Frame.ToWorld(FVector::ZeroVector));
			const double B = Bend->AlongOf(Frame.ToWorld(FVector(Scope.Geo.Size.X, 0.0, 0.0)));
			const double From = FMath::Min(A, B) + Tiny;
			const double To = FMath::Max(A, B) - Tiny;
			double In = 0.0;
			for (int32 Corner = 1; Corner < Bend->Directions.Num(); ++Corner)
			{
				if (Bend->Along[Corner] <= From || Bend->Along[Corner] >= To)
				{
					continue;
				}
				const FVector2D Before(Bend->Directions[Corner - 1]);
				const FVector2D After(Bend->Directions[Corner]);
				const double Turn = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(Before, After), FVector2D::DotProduct(Before, After)));
				In += FMath::Max(-Turn, 0.0);
			}
			return In;
		}

		/** How far a counter-clockwise outline turns at its Vertex, degrees: positive where it turns out, at a convex corner. */
		static double TurnAt(const TArray<FVector2D>& Polygon, const int32 Vertex)
		{
			const int32 Count = Polygon.Num();
			const FVector2D In = (Polygon[(Vertex + Count) % Count] - Polygon[(Vertex + Count - 1) % Count]).GetSafeNormal();
			const FVector2D Out = (Polygon[(Vertex + 1) % Count] - Polygon[(Vertex + Count) % Count]).GetSafeNormal();
			return FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
		}

		void CompMass(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarComp& Comp = Rule.Comp;
			const FGeometry& Mass = Scope.Geo;
			const int32 Count = Mass.Polygon.Num();
			const double Height = Mass.Height;
			const bool bUpright = FVector::DotProduct(Mass.Frame.Z, FVector::UpVector) > 1.0 - 1e-6;

			TArray<FCompFace> Faces;
			int32 Counters[6] = { 0, 0, 0, 0, 0, 0 };
			const auto Add = [&](const int32 Edge, const double From, const double To, const EDreamCityFaceCategory Category, const int32 Ordinal, const bool bParty,
				const bool bBelowParty = false, const double Past = 0.0)
			{
				FCompFace Face;
				if (!MakeSideFace(Mass, Edge, From, To, Face.Geo, Past))
				{
					return;
				}
				Face.Category = Category;
				Face.Ordinal = Ordinal;
				Face.bParty = bParty;
				Face.bBelowParty = bBelowParty;
				Face.LotEdge = Mass.Edges[Edge];
				Face.Geo.FaceCategory = Category;
				Face.Geo.bHasFaceCategory = true;
				Face.Geo.StartTurn = TurnAt(Mass.Polygon, Edge);
				Face.Geo.EndTurn = TurnAt(Mass.Polygon, Edge + 1);
				Faces.Add(MoveTemp(Face));
			};
			const auto AddBent = [&](const int32 First, const int32 Edges, const EDreamCityFaceCategory Category, const int32 Ordinal, const double Past)
			{
				FCompFace Face;
				if (!MakeBentFace(Mass, First, Edges, 0, Height, Face.Geo, Past))
				{
					return;
				}
				Face.Category = Category;
				Face.Ordinal = Ordinal;
				Face.LotEdge = Mass.Edges[First];
				Face.Geo.FaceCategory = Category;
				Face.Geo.bHasFaceCategory = true;
				Face.Geo.StartTurn = TurnAt(Mass.Polygon, First);
				Face.Geo.EndTurn = TurnAt(Mass.Polygon, First + Edges);
				Faces.Add(MoveTemp(Face));
			};

			// Ordinals count counter-clockwise from the polygon's first edge, within each category; a run of edges round
			// a bend is one face, counted where it starts, the run holding the first edge first. A shared edge always
			// takes a Side ordinal too, whether or not anything of it is built as Side, so how tall the neighbour is
			// never renumbers this building's other side faces.
			// A face turning a convex corner onto another built side face is carried on past it by Wrap, closing the
			// notch that pieces standing out of both faces would leave there.
			const TArray<TPair<int32, int32>> Runs = RunsRoundBends(Rule, Scope);
			const double Wrap = Comp.Wrap == INDEX_NONE || !bUpright || Mass.Taper != 1.0 ? 0.0 : FMath::Max(Eval(Comp.Wrap, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn), 0.0);
			const auto Built = [&Comp, this](const int32 LotEdge)
			{
				const EDreamCityFaceCategory Category = CategoryOfLotEdge(LotEdge);
				return Category != EDreamCityFaceCategory::Party && Grammar.Symbols.IsValidIndex(Comp.Successors.IsValidIndex(static_cast<int32>(Category)) ? Comp.Successors[static_cast<int32>(Category)] : INDEX_NONE);
			};
			const auto PastOf = [&](const TPair<int32, int32>& Run)
			{
				const int32 Last = (Run.Key + Run.Value - 1) % Count;
				const int32 Next = (Last + 1) % Count;
				if (Wrap <= 0.0 || !Built(Mass.Edges[Last]) || !Built(Mass.Edges[Next]))
				{
					return 0.0;
				}
				const FVector2D In = (Mass.Polygon[Next] - Mass.Polygon[Last]).GetSafeNormal();
				const FVector2D Out = (Mass.Polygon[(Next + 1) % Count] - Mass.Polygon[Next]).GetSafeNormal();
				return FVector2D::CrossProduct(In, Out) > 1e-3 ? Wrap : 0.0;
			};
			for (const TPair<int32, int32>& Run : Runs)
			{
				const int32 Edge = Run.Key;
				const int32 LotEdge = Mass.Edges[Edge];
				if (Run.Value > 1)
				{
					const EDreamCityFaceCategory Category = CategoryOfLotEdge(LotEdge);
					AddBent(Edge, Run.Value, Category, Counters[static_cast<int32>(Category)]++, PastOf(Run));
					continue;
				}
				const EDreamCityFaceCategory Category = CategoryOfLotEdge(LotEdge);
				if (Category != EDreamCityFaceCategory::Party)
				{
					Add(Edge, 0, Height, Category, Counters[static_cast<int32>(Category)]++, false, false, PastOf(Run));
					continue;
				}

				const int32 SideOrdinal = Counters[static_cast<int32>(EDreamCityFaceCategory::Side)]++;
				const int32 PartyOrdinal = Counters[static_cast<int32>(EDreamCityFaceCategory::Party)]++;
				if (!Comp.bPartyMentioned || !bUpright)
				{
					if (!Comp.bPartyMentioned)
					{
						Report(Codes::PartyBuiltTwice, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
							FString::Printf(TEXT("comp(Faces) has no Party entry, so a shared edge is built as Side by both lots (at %s)"), *Scope.Path));
					}
					Add(Edge, 0, Height, EDreamCityFaceCategory::Side, SideOrdinal, false);
					continue;
				}

				// The owner builds the common vertical interval; exposed faces below and above it belong to each building.
				const FDreamCityLotEdge& Shared = Lot.Edges[LotEdge];
				const double Bottom = FMath::Clamp(Lot.BaseZ + Shared.PartyBottom - Mass.Frame.Origin.Z, 0.0, Height);
				const double Top = FMath::Clamp(Lot.BaseZ + Shared.PartyTop - Mass.Frame.Origin.Z, 0.0, Height);
				if (Top - Bottom <= Tiny)
				{
					Add(Edge, 0, Height, EDreamCityFaceCategory::Side, SideOrdinal, false);
					continue;
				}
				if (Bottom > Tiny)
				{
					Add(Edge, 0, Bottom, EDreamCityFaceCategory::Side, SideOrdinal, false, true);
				}
				if (Shared.bOwnsParty)
				{
					Add(Edge, Bottom, Top, EDreamCityFaceCategory::Party, PartyOrdinal, true);
				}
				if (Height - Top > Tiny)
				{
					Add(Edge, Top, Height, EDreamCityFaceCategory::Side, SideOrdinal, false);
				}
			}
			{
				FCompFace Face;
				if (MakeTopFace(Mass, Face.Geo))
				{
					Face.Category = EDreamCityFaceCategory::Top;
					Face.Geo.FaceCategory = EDreamCityFaceCategory::Top;
					Face.Geo.bHasFaceCategory = true;
					Faces.Add(MoveTemp(Face));
				}
				Counters[static_cast<int32>(EDreamCityFaceCategory::Top)] = 1;
			}
			{
				FCompFace Face;
				MakeBottomFace(Mass, Face.Geo);
				Face.Category = EDreamCityFaceCategory::Bottom;
				Face.Geo.FaceCategory = EDreamCityFaceCategory::Bottom;
				Face.Geo.bHasFaceCategory = true;
				Faces.Add(MoveTemp(Face));
				Counters[static_cast<int32>(EDreamCityFaceCategory::Bottom)] = 1;
			}
			// A room is the inside of its mass: its walls, its floor and its ceiling look into it. A face round a bend stays as it is.
			if (Grammar.bRoom)
			{
				for (FCompFace& Face : Faces)
				{
					if (!Face.Geo.Bend)
					{
						TurnFace(Face.Geo, Face.Category == EDreamCityFaceCategory::Top || Face.Category == EDreamCityFaceCategory::Bottom);
					}
				}
			}

			for (FCompFace& Face : Faces)
			{
				const int32 Symbol = Comp.Successors.IsValidIndex(static_cast<int32>(Face.Category)) ? Comp.Successors[static_cast<int32>(Face.Category)] : INDEX_NONE;
				if (!Grammar.Symbols.IsValidIndex(Symbol))
				{
					continue;
				}
				const int32 Total = Counters[static_cast<int32>(Face.Category)];
				TStringBuilder<32> Selector;
				if (Face.bParty)
				{
					Selector << TEXT("[party]");
				}
				else
				{
					Selector << TEXT('[') << CategoryName(Face.Category) << TEXT('.') << Face.Ordinal;
					if (Face.bBelowParty)
					{
						Selector << TEXT(".below");
					}
					Selector << TEXT(']');
				}
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Face.Geo));
				Child.Index = Face.Ordinal;
				Child.Count = Total;
				Child.bFirst = Face.Ordinal == 0;
				Child.bLast = Face.Ordinal == Total - 1;
				if (Face.bParty)
				{
					// The shared wall's identity and randomness hang off the party edge, not off this building: when
					// ownership flips, the other lot builds the same wall under the same identities.
					const FDreamCityId Party = Lot.Edges[Face.LotEdge].Party;
					if (Party.IsValid())
					{
						Child.Root = Party;
						Child.RootSeed = Lot.Edges[Face.LotEdge].PartySeed;
					}
					else
					{
						Report(Codes::BadLot, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
							FString::Printf(TEXT("a shared edge of lot %s has no party identity: its wall hangs off the building"), *Lot.Id.ToString()));
					}
				}
				ExpandScope(Child);
				if (bAborted)
				{
					return;
				}
			}
		}

		/**
		 * comp(Edges): each edge of a footprint, or of a mass round its top -- scaled by its taper -- a line in its edge's
		 * category, X along it counter-clockwise, Z out of the building as a side face's, Y up across it (up the wall, on a
		 * mass), its length the edge's. Ordinals count counter-clockwise from the polygon's first edge within each category;
		 * a shared edge is Party, built only where the comp names Party. A cut edge counts as Side.
		 */
		void CompEdges(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FGeometry& Shape = Scope.Geo;
			const int32 Count = Shape.Polygon.Num();
			const bool bMass = Shape.Shape == EShape::Mass;
			const double Height = bMass ? Shape.Height : 0.0;
			const auto At = [&Shape, Height](const FVector2D& Point, const double Z)
			{
				const double Scale = 1.0 + (Shape.Taper - 1.0) * (Shape.Height > 0 ? Z / Shape.Height : 0.0);
				const FVector2D Scaled = Shape.TaperCenter + (Point - Shape.TaperCenter) * Scale;
				return FVector(Scaled.X, Scaled.Y, Z);
			};
			struct FEdgeLine
			{
				FFrame Frame;
				double Length = 0;
				EDreamCityFaceCategory Category = EDreamCityFaceCategory::Side;
				int32 Ordinal = 0;
				int32 LotEdge = INDEX_NONE;
				double StartTurn = 0.0;
				double EndTurn = 0.0;
			};
			TArray<FEdgeLine> Lines;
			int32 Counters[4] = { 0, 0, 0, 0 };
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const int32 LotEdge = Shape.Edges.IsValidIndex(Edge) ? Shape.Edges[Edge] : INDEX_NONE;
				const EDreamCityFaceCategory Category = CategoryOfLotEdge(LotEdge);
				const int32 Ordinal = Counters[static_cast<int32>(Category)]++;
				const FVector Start = At(Shape.Polygon[Edge], Height);
				const FVector End = At(Shape.Polygon[(Edge + 1) % Count], Height);
				// Up the wall where it stands -- a tapered mass's leans -- else up.
				const FVector Up = bMass ? At(Shape.Polygon[Edge], Height) - At(Shape.Polygon[Edge], 0.0) : FVector::UpVector;
				FFrame Local;
				Local.Origin = Start;
				Local.X = (End - Start).GetSafeNormal();
				Local.Z = FVector::CrossProduct(Local.X, Up).GetSafeNormal();
				if (Local.X.IsZero() || Local.Z.IsZero())
				{
					continue;
				}
				Local.Y = FVector::CrossProduct(Local.Z, Local.X);
				FEdgeLine& Line = Lines.AddDefaulted_GetRef();
				Line.Frame = Local;
				Line.Length = FVector::Dist(Start, End);
				Line.Category = Category;
				Line.Ordinal = Ordinal;
				Line.LotEdge = LotEdge;
				Line.StartTurn = TurnAt(Shape.Polygon, Edge);
				Line.EndTurn = TurnAt(Shape.Polygon, Edge + 1);
			}
			for (const FEdgeLine& Line : Lines)
			{
				const int32 Symbol = Rule.Comp.Successors.IsValidIndex(static_cast<int32>(Line.Category)) ? Rule.Comp.Successors[static_cast<int32>(Line.Category)] : INDEX_NONE;
				if (!Grammar.Symbols.IsValidIndex(Symbol))
				{
					continue;
				}
				FGeometry Geo;
				Geo.Shape = EShape::Line;
				Geo.Frame = Shape.Frame.Compose(Line.Frame);
				Geo.Size = FVector(Line.Length, 0.0, 0.0);
				Geo.FaceEdge = Line.LotEdge;
				Geo.FaceCategory = Line.Category;
				Geo.bHasFaceCategory = true;
				Geo.Bend = Shape.Bend;
				Geo.StartTurn = Line.StartTurn;
				Geo.EndTurn = Line.EndTurn;
				TStringBuilder<32> Selector;
				Selector << TEXT("[edge.") << CategoryName(Line.Category) << TEXT('.') << Line.Ordinal << TEXT(']');
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Geo));
				const int32 Total = Counters[static_cast<int32>(Line.Category)];
				Child.Index = Line.Ordinal;
				Child.Count = Total;
				Child.bFirst = Line.Ordinal == 0;
				Child.bLast = Line.Ordinal == Total - 1;
				ExpandScope(Child);
				if (bAborted)
				{
					return;
				}
			}
		}

		void CompRoof(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const TSharedPtr<const FRoofShape> Roof = Scope.Geo.Roof;
			if (!Roof.IsValid())
			{
				return;
			}
			for (const FRoofFaceShape& Face : Roof->Faces)
			{
				const int32 Symbol = Rule.Comp.Successors.IsValidIndex(static_cast<int32>(Face.Category)) ? Rule.Comp.Successors[static_cast<int32>(Face.Category)] : INDEX_NONE;
				if (!Grammar.Symbols.IsValidIndex(Symbol))
				{
					continue;
				}
				FGeometry Geo;
				Geo.Shape = EShape::Face;
				Geo.Frame = Scope.Geo.Frame.Compose(Face.Frame);
				Geo.Polygon = Face.Polygon;
				Geo.Edges.Init(INDEX_NONE, Face.Polygon.Num());
				Geo.Size = Face.Size;
				Geo.FaceEdge = Face.LotEdge;
				Geo.FaceCategory = Face.Category;
				Geo.bHasFaceCategory = true;
				TStringBuilder<32> Selector;
				Selector << TEXT('[') << CategoryName(Face.Category) << TEXT('.') << Face.Ordinal << TEXT(']');
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Geo));
				Child.Index = Face.Ordinal;
				Child.Count = Face.Count;
				Child.bFirst = Face.Ordinal == 0;
				Child.bLast = Face.Ordinal == Face.Count - 1;
				ExpandScope(Child);
				if (bAborted)
				{
					return;
				}
			}
			for (const FRoofLineShape& Line : Roof->Lines)
			{
				const int32 Symbol = Rule.Comp.Successors.IsValidIndex(static_cast<int32>(Line.Category)) ? Rule.Comp.Successors[static_cast<int32>(Line.Category)] : INDEX_NONE;
				if (!Grammar.Symbols.IsValidIndex(Symbol))
				{
					continue;
				}
				FGeometry Geo;
				Geo.Shape = EShape::Line;
				Geo.Frame = Scope.Geo.Frame.Compose(Line.Frame);
				Geo.Size = FVector(Line.Length, 0.0, 0.0);
				Geo.FaceCategory = Line.Category;
				Geo.bHasFaceCategory = true;
				TStringBuilder<32> Selector;
				Selector << TEXT('[') << CategoryName(Line.Category) << TEXT('.') << Line.Ordinal << TEXT(']');
				FScope Child = MakeChild(Scope, Symbol, Selector.ToView(), MoveTemp(Geo));
				Child.Index = Line.Ordinal;
				Child.Count = Line.Count;
				Child.bFirst = Line.Ordinal == 0;
				Child.bLast = Line.Ordinal == Line.Count - 1;
				ExpandScope(Child);
				if (bAborted)
				{
					return;
				}
			}
		}

		// ------------------------------------------------------------------ split

		/** The part of the scope between From and To along Axis; false when nothing of it is there. */
		static bool CutCell(const FGeometry& Geo, const int32 Axis, const double From, const double To, FGeometry& Cell)
		{
			Cell = Geo;
			if (Geo.Shape == EShape::Mass && Axis == 2)
			{
				// A floor: the footprint at that height (scaled by the taper), From to To up the mass.
				const double Height = Geo.Height;
				const double ScaleFrom = 1.0 + (Geo.Taper - 1.0) * (Height > 0 ? From / Height : 0.0);
				const double ScaleTo = 1.0 + (Geo.Taper - 1.0) * (Height > 0 ? To / Height : 0.0);
				if (ScaleFrom <= Tiny)
				{
					return false;
				}
				for (FVector2D& Point : Cell.Polygon)
				{
					Point = Geo.TaperCenter + (Point - Geo.TaperCenter) * ScaleFrom;
				}
				Cell.Taper = ScaleTo / ScaleFrom;
				Cell.Height = To - From;
				Cell.Frame.Origin = Geo.Frame.ToWorld(FVector(0, 0, From));
				NormalizeBounds(Cell);
				return true;
			}

			FDreamCityTrackedPolygon Piece;
			Piece.Points = Geo.Polygon;
			Piece.Edges = Geo.Edges;
			const FVector2D Normal = Axis == 0 ? FVector2D(1, 0) : FVector2D(0, 1);
			DreamCity::Polygon::ClipHalfPlane(Piece, Normal, From, INDEX_NONE);
			DreamCity::Polygon::ClipHalfPlane(Piece, -Normal, -To, INDEX_NONE);
			if (Piece.IsEmpty() || DreamCity::Polygon::SignedArea(Piece.Points) <= Tiny)
			{
				return false;
			}
			DreamCity::Polygon::StartAtSmallestTag(Piece);
			for (FVector2D& Point : Piece.Points)
			{
				// Cuts land exactly on the cell's ends, so neighbouring cells share their edge to the bit.
				double& Along = Axis == 0 ? Point.X : Point.Y;
				if (FMath::Abs(Along - From) <= 1e-7)
				{
					Along = From;
				}
				else if (FMath::Abs(Along - To) <= 1e-7)
				{
					Along = To;
				}
				Along -= From;
			}
			Cell.Polygon = MoveTemp(Piece.Points);
			Cell.Edges = MoveTemp(Piece.Edges);
			if (Geo.Shape == EShape::Mass)
			{
				Cell.TaperCenter = DreamCity::Polygon::Centroid(Cell.Polygon);
			}
			Cell.Frame.Origin = Geo.Frame.Origin + (Axis == 0 ? Geo.Frame.X : Geo.Frame.Y) * From;
			Cell.Size[Axis] = To - From;
			NormalizeBounds(Cell, Axis == 0, Axis == 1);
			return true;
		}

		void RunSplit(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarSplit& Split = Rule.Split;
			const int32 Axis = static_cast<int32>(Split.Axis);
			const FGeometry& Geo = Scope.Geo;
			if (Geo.Shape == EShape::Roof || Geo.Shape == EShape::Line || (Geo.Shape != EShape::Mass && Axis == 2) || (Geo.Shape == EShape::Mass && Axis != 2 && Geo.Taper != 1.0))
			{
				NotApplicable(Scope, Axis == 2 ? TEXT("split(Z)") : Geo.Shape == EShape::Mass ? TEXT("split(X|Y) of a tapered mass") : TEXT("split"),
					Rule.TailLine, Rule.TailColumn);
				return;
			}

			const FEdgeContext Edge = EdgeOf(Scope);
			TArray<FDreamCityFitSymbol, TInlineAllocator<16>> Sizes;
			for (int32 Index = 0; Index < Split.Pattern.Symbols.Num(); ++Index)
			{
				const int32 SymbolIndex = Split.Symbols.IsValidIndex(Index) ? Split.Symbols[Index] : INDEX_NONE;
				if (!Grammar.Symbols.IsValidIndex(SymbolIndex))
				{
					return;
				}
				const FDreamCityGrammarSymbol& Symbol = Grammar.Symbols[SymbolIndex];
				const int32 Override = Split.Overrides.IsValidIndex(Index) ? Split.Overrides[Index] : INDEX_NONE;
				double Size = 0;
				// The kit slot the size is taken from, whose Scalable the symbol follows unless its rule says otherwise.
				const FDreamCityKitSlot* SizedBy = nullptr;
				if (Override != INDEX_NONE)
				{
					Size = Eval(Override, &Scope, Edge, Rule.TailLine, Rule.TailColumn);
				}
				else if (Symbol.Size != INDEX_NONE)
				{
					Size = Eval(Symbol.Size, &Scope, Edge, Symbol.Line, Symbol.Column);
					const FDreamCityExprNode& Node = Grammar.Expressions[Symbol.Size];
					const int32 SizeSlot = Node.Op == EDreamCityExprOp::KitSize ? Kit.FindSlot(Node.Name) : INDEX_NONE;
					SizedBy = SizeSlot != INDEX_NONE ? &Kit.Slots[SizeSlot] : nullptr;
				}
				else if (Symbol.bSizeAuto)
				{
					int32 Slot = Kit.FindSlot(Symbol.AutoSlot);
					if (Slot == INDEX_NONE)
					{
						// A category's size is its first slot's.
						const int32 Category = Kit.FindCategory(Symbol.AutoSlot);
						if (Category != INDEX_NONE && !Kit.Categories[Category].Slots.IsEmpty())
						{
							Slot = Kit.FindSlot(Kit.Categories[Category].Slots[0]);
						}
					}
					if (Slot == INDEX_NONE)
					{
						Report(Codes::MissingKitSlot, EDreamCityDiagnosticSeverity::Error, Symbol.Line, Symbol.Column,
							FString::Printf(TEXT("Size = auto for %s needs kit slot %s, which kit %s does not have"), *Symbol.Name.ToString(), *Symbol.AutoSlot.ToString(), *Kit.Name));
						return;
					}
					Size = Kit.Slots[Slot].Size[Axis];
					SizedBy = &Kit.Slots[Slot];
				}
				if (!(Size > Tiny) || !FMath::IsFinite(Size))
				{
					Report(Codes::BadSize, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("%s has no positive size along the split axis (%g cm) (at %s): nothing is placed"), *Symbol.Name.ToString(), Size, *Scope.Path));
					return;
				}
				FDreamCityFitSymbol& Fit = Sizes.AddDefaulted_GetRef();
				Fit.Size = Size;
				Fit.bScalable = Symbol.bScalable || (!Symbol.bScalableGiven && SizedBy && SizedBy->bScalable);
			}

			const double Length = Geo.Size[Axis];
			// Unless told otherwise, storeys stand on the ground: a split whose axis points up runs from the bottom. Across a
			// road, a profile's strips stand where its Align says; the section's X starts on a driver's right.
			EDreamCityFitMode Mode = Split.Fit;
			if (!Split.bFitGiven && Grammar.bProfile && Axis == 0)
			{
				Mode = Grammar.Align == EDreamCityProfileAlign::Right ? EDreamCityFitMode::Start
					: Grammar.Align == EDreamCityProfileAlign::Left ? EDreamCityFitMode::End : EDreamCityFitMode::Center;
			}
			else if (!Split.bFitGiven)
			{
				const FVector Along = Axis == 0 ? Geo.Frame.X : (Axis == 1 ? Geo.Frame.Y : Geo.Frame.Z);
				Mode = Along.GetSafeNormal().Z > UE_DOUBLE_HALF_SQRT_2 ? EDreamCityFitMode::Start : EDreamCityFitMode::Center;
			}
			const FDreamCityFitResult Fitted = DreamCity::Fit::Solve(Split.Pattern, Sizes, Length, Mode, RandomOf(&Scope));
			if (Fitted.bTooManyRepeats)
			{
				Report(Codes::TooManyRepeats, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("a repetition stopped after %d pieces (at %s)"), DreamCity::Fit::MaxIterations, *Scope.Path));
			}
			switch (Fitted.Status)
			{
			case EDreamCityFitStatus::Invalid:
				Report(Codes::BadSize, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("the split cannot be fitted (at %s)"), *Scope.Path));
				return;
			case EDreamCityFitStatus::TooShort:
				Report(Codes::SplitTooShort, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("\"%s\" needs %.1f cm but has %.1f cm, so nothing is placed (first at %s)"), *Split.Pattern.Text, Fitted.Required, Length, *Scope.Path));
				return;
			case EDreamCityFitStatus::Gap:
				Report(Codes::SplitGap, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("\"%s\" has no Scalable symbol and leaves %.1f cm unfilled (first at %s)"), *Split.Pattern.Text, Fitted.Leftover, *Scope.Path));
				break;
			case EDreamCityFitStatus::Empty:
				return;
			default:
				break;
			}

			const bool bVertical = Geo.Shape == EShape::Mass ? Axis == 2 : Axis == 1;
			const FVector Row = (Axis == 0 ? Geo.Frame.X : Axis == 1 ? Geo.Frame.Y : Geo.Frame.Z).GetSafeNormal();
			const int32 Count = Fitted.Pieces.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FDreamCityFitPiece& Piece = Fitted.Pieces[Index];
				FGeometry Cell;
				if (!CutCell(Geo, Axis, Piece.Start, Piece.Start + Piece.Size, Cell))
				{
					continue;
				}
				TStringBuilder<16> Selector;
				Selector << TEXT('[') << Index << TEXT(']');
				FScope Child = MakeChild(Scope, Split.Symbols[Piece.Symbol], Selector.ToView(), MoveTemp(Cell));
				Child.Index = Index;
				Child.Count = Count;
				Child.bFirst = Index == 0;
				Child.bLast = Index == Count - 1;
				Child.Row = Row;
				if (bVertical)
				{
					Child.Level = Index;
				}
				ExpandScope(Child);
				if (bAborted)
				{
					return;
				}
			}
		}

		// ------------------------------------------------------------------ terminals

		TArray<FTarget> TargetsOf(const FScope& Scope, const bool bFaces) const
		{
			TArray<FTarget> Targets;
			const FGeometry& Geo = Scope.Geo;
			switch (Geo.Shape)
			{
			case EShape::Footprint:
			case EShape::Face:
			case EShape::Line:
			{
				FTarget& Target = Targets.AddDefaulted_GetRef();
				Target.Frame = Geo.Frame;
				Target.Size = Geo.Size;
				Target.Polygon = Geo.Polygon;
				break;
			}
			case EShape::Mass:
				if (!bFaces)
				{
					FTarget& Target = Targets.AddDefaulted_GetRef();
					Target.Frame = Geo.Frame;
					Target.Size = Geo.Size;
					break;
				}
				for (int32 Edge = 0; Edge < Geo.Polygon.Num(); ++Edge)
				{
					FGeometry Face;
					if (MakeSideFace(Geo, Edge, 0, Geo.Height, Face))
					{
						Targets.Add({ Face.Frame, Face.Size, Face.Polygon });
					}
				}
				{
					FGeometry Face;
					if (MakeTopFace(Geo, Face))
					{
						Targets.Add({ Face.Frame, Face.Size, Face.Polygon });
					}
					MakeBottomFace(Geo, Face);
					Targets.Add({ Face.Frame, Face.Size, Face.Polygon });
				}
				break;
			case EShape::Roof:
				if (Geo.Roof.IsValid())
				{
					for (const FRoofFaceShape& Face : Geo.Roof->Faces)
					{
						Targets.Add({ Geo.Frame.Compose(Face.Frame), Face.Size, Face.Polygon });
					}
				}
				break;
			}
			for (FTarget& Target : Targets)
			{
				Target.Ground = Lot.BaseZ;
			}
			// Along a road, what stands off its carriageway stands on a sidewalk, a kerb above it.
			if (Section && Section->Kerb > 0.0)
			{
				for (FTarget& Target : Targets)
				{
					const double Middle = Target.Frame.ToWorld(Target.Size * 0.5).X;
					if (!(Middle > Section->RoadFrom && Middle < Section->RoadTo))
					{
						Target.Frame.Origin.Z += Section->Kerb;
						Target.Ground += Section->Kerb;
					}
				}
			}
			return Targets;
		}

		/** Where a terminal puts a piece across its scope and how it moves it: mesh(..., Place, Offset). */
		struct FPlacing
		{
			/** From 0 to 1 across the scope, the piece at its own size along X; unset leaves X to the fit. */
			TOptional<double> Across;
			FVector Offset = FVector::ZeroVector;
		};

		static FTransform Place(const FFrame& Frame, const FVector& BoxOrigin, const FVector& BoxSize, const FDreamCityKitSlot* Slot, const EDreamCityMeshFit Fit, const bool bMirror,
			const FPlacing& Placing = FPlacing())
		{
			const FTransform Local = DreamCity::Grammar::PlaceInBox(BoxOrigin, BoxSize, Slot, Fit, bMirror, Placing.Across, Placing.Offset);
			return FTransform(Frame.Rotation(), Frame.ToWorld(Local.GetTranslation()), Local.GetScale3D());
		}

		/** Whether a piece at its own size, in a target whose polygon does not fill its box, reaches past the polygon
		 *  inside that box. What reaches past the box is the rule's to say, as it always was. */
		static bool CrossesOutline(const FTarget& Target, const FVector& Start, const FDreamCityKitSlot& Slot, const EDreamCityMeshFit Fit, const bool bMirror,
			const FPlacing& Placing)
		{
			if (Target.Polygon.Num() < 3 || FillsItsBox(Target.Polygon, Target.Size))
			{
				return false;
			}
			const FTransform Local = DreamCity::Grammar::PlaceInBox(Start, Target.Size, &Slot, Fit, bMirror, Placing.Across, Placing.Offset);
			const FVector A = Local.TransformPosition(-Slot.Pivot);
			const FVector B = Local.TransformPosition(Slot.Size - Slot.Pivot);
			const FBox2D Piece(FVector2D(FMath::Max(FMath::Min(A.X, B.X), 0.0), FMath::Max(FMath::Min(A.Y, B.Y), 0.0)),
				FVector2D(FMath::Min(FMath::Max(A.X, B.X), Target.Size.X), FMath::Min(FMath::Max(A.Y, B.Y), Target.Size.Y)));
			if (Piece.Min.X >= Piece.Max.X || Piece.Min.Y >= Piece.Max.Y)
			{
				return false;
			}
			double Inside = 0;
			for (const TArray<FVector2D>& Part : DreamCity::Polygon::InsideBox(Target.Polygon, Piece))
			{
				Inside += DreamCity::Polygon::SignedArea(Part);
			}
			return Inside < Piece.GetArea() - CutArea;
		}

		/**
		 * Where what is placed in a box of a scope goes: nowhere else in a straight scope; in a bent one, from its
		 * straightened space onto the chord between where the bend's edges are at the two ends of the box. A piece at its
		 * own size (bClears) is moved out of the building besides, by as much as the edges stand out of that chord over
		 * what it fills (Slot is its mesh's size: none, the whole box), so that it stands clear of them and of any wall,
		 * which fills its box and stays on its chord.
		 */
		static FTransform OntoBend(const FScope& Scope, const FFrame& Frame, const FVector& BoxOrigin, const FVector& BoxSize, const FTransform& Placed, const FDreamCityKitSlot* Slot,
			const bool bClears)
		{
			const FBend* Bend = Scope.Geo.Bend.Get();
			if (!Bend)
			{
				return FTransform::Identity;
			}
			double From = TNumericLimits<double>::Max();
			double To = TNumericLimits<double>::Lowest();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Local = BoxOrigin + FVector(Corner & 1 ? BoxSize.X : 0.0, Corner & 2 ? BoxSize.Y : 0.0, Corner & 4 ? BoxSize.Z : 0.0);
				const double Along = Bend->AlongOf(Frame.ToWorld(Local));
				From = FMath::Min(From, Along);
				To = FMath::Max(To, Along);
			}
			if (!bClears)
			{
				return Bend->OntoChord(From, To);
			}
			double PieceFrom = From;
			double PieceTo = To;
			if (Slot)
			{
				double Least = TNumericLimits<double>::Max();
				double Most = TNumericLimits<double>::Lowest();
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FVector Local = Slot->Size * FVector(Corner & 1, (Corner >> 1) & 1, (Corner >> 2) & 1) - Slot->Pivot;
					const double Along = Bend->AlongOf(Placed.TransformPosition(Local));
					Least = FMath::Min(Least, Along);
					Most = FMath::Max(Most, Along);
				}
				PieceFrom = FMath::Clamp(Least, From, To);
				PieceTo = FMath::Clamp(Most, From, To);
			}
			return Bend->OntoChordClear(From, To, PieceFrom, PieceTo);
		}

		/**
		 * What a piece laid with Fit = Deform is bent along, and where it stands in the space that curve measures: the
		 * bend of its scope, or the road of a street profile's section. Nothing, and the piece a stretched one on its
		 * chord, where there is neither or the part of the curve it stands on runs straight and level. A piece of a
		 * kit slot carries only the stretches its box reaches; one of an asset path, whose size is not known, all. What it
		 * is bent by goes in the output's table, for the instance to name.
		 */
		bool DeformOf(const FScope& Scope, const FTransform& Placed, const FDreamCityKitSlot* Slot, FDreamCityGrammarInstance& Instance)
		{
			const FDreamCityDeformCurve* Whole = nullptr;
			FTransform ToCurve;
			if (Section)
			{
				// The road's space: along it is the section's Y, to its right from where the section's X starts back
				// towards the centreline. A bend of the section's own footprint is the profile's to place on the road.
				if (Scope.Geo.Bend)
				{
					return false;
				}
				Whole = &Section->Road;
				ToCurve = FTransform(FQuat(FVector::ZAxisVector, -UE_DOUBLE_HALF_PI), FVector(0.0, Section->Right, 0.0));
			}
			else if (Scope.Geo.Bend)
			{
				Whole = &Scope.Geo.Bend->Curve;
				ToCurve = Scope.Geo.Bend->ToCurve;
			}
			if (!Whole || Whole->IsEmpty())
			{
				return false;
			}
			const FTransform Straight = Placed * ToCurve;
			FDreamCityDeformCurve Part;
			if (Slot)
			{
				double From = TNumericLimits<double>::Max();
				double To = TNumericLimits<double>::Lowest();
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FVector Local = Slot->Size * FVector(Corner & 1, (Corner >> 1) & 1, (Corner >> 2) & 1) - Slot->Pivot;
					const double Along = Straight.TransformPosition(Local).X;
					From = FMath::Min(From, Along);
					To = FMath::Max(To, Along);
				}
				Part = Whole->Slice(From, To);
			}
			else
			{
				Part = *Whole;
			}
			if (Part.IsRigid())
			{
				return false;
			}
			Instance.Deform = Output.Deforms.Num();
			FDreamCityGrammarDeform& Deform = Output.Deforms.AddDefaulted_GetRef();
			Deform.Curve = MoveTemp(Part);
			Deform.Straight = Straight;
			return true;
		}

		/** Cuts Points to where U along the bend is at least At (Keep 1) or at most At (Keep -1). */
		static void CutAlong(TArray<FVector>& Points, const FBend& Bend, const double At, const double Keep)
		{
			TArray<FVector> Kept;
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector& A = Points[Index];
				const FVector& B = Points[(Index + 1) % Points.Num()];
				const double SideA = (Bend.AlongOf(A) - At) * Keep;
				const double SideB = (Bend.AlongOf(B) - At) * Keep;
				if (SideA >= 0.0)
				{
					Kept.Add(A);
				}
				if ((SideA >= 0.0) != (SideB >= 0.0) && SideA != SideB)
				{
					Kept.Add(A + (B - A) * (SideA / (SideA - SideB)));
				}
			}
			Points = MoveTemp(Kept);
		}

		/** The polygons from First on, made in a bent scope's straightened space: cut where the bend's edges meet, and
		 *  each part laid on its edge, its texture running on as it did. */
		void BendPolygons(const FBend& Bend, const int32 First)
		{
			if (First >= Output.Polygons.Num())
			{
				return;
			}
			TArray<FDreamCityGrammarPolygon> Straight;
			Straight.Append(Output.Polygons.GetData() + First, Output.Polygons.Num() - First);
			Output.Polygons.SetNum(First);
			const int32 Edges = Bend.Directions.Num();
			for (const FDreamCityGrammarPolygon& Polygon : Straight)
			{
				for (int32 Edge = 0; Edge < Edges; ++Edge)
				{
					TArray<FVector> Part = Polygon.Points;
					if (Edge > 0)
					{
						CutAlong(Part, Bend, Bend.Along[Edge], 1.0);
					}
					if (Edge + 1 < Edges)
					{
						CutAlong(Part, Bend, Bend.Along[Edge + 1], -1.0);
					}
					FVector Twice = FVector::ZeroVector;
					for (int32 Index = 1; Index + 1 < Part.Num(); ++Index)
					{
						Twice += FVector::CrossProduct(Part[Index] - Part[0], Part[Index + 1] - Part[0]);
					}
					if (Part.Num() < 3 || Twice.Size() * 0.5 <= CutArea)
					{
						continue;
					}
					const FTransform Onto = Bend.OntoEdge(Edge);
					FDreamCityGrammarPolygon& Laid = Output.Polygons.Add_GetRef(Polygon);
					for (FVector& Point : Part)
					{
						Point = Onto.TransformPosition(Point);
					}
					Laid.Points = MoveTemp(Part);
					Laid.Normal = Onto.TransformVectorNoScale(Polygon.Normal);
					Laid.UAxis = Onto.TransformVectorNoScale(Polygon.UAxis);
					Laid.VAxis = Onto.TransformVectorNoScale(Polygon.VAxis);
					Laid.UVOrigin = Onto.TransformPosition(Polygon.UVOrigin);
				}
			}
		}

		/** How far off its lot's base a mass may stand and still stand on the ground, cm. */
		static constexpr double OnGround = 1.0;

		/** Keeps a mass something is built of as ground the building stands on, where it stands upright on the lot's ground: its
		 *  bottom, in the world. A street profile's road is no lot's ground, nor is a face round a bend. */
		void NoteFootprint(const FScope& Scope)
		{
			const FGeometry& Mass = Scope.Geo;
			if (Section || Mass.Shape != EShape::Mass || Mass.Bend || Mass.Polygon.Num() < 3 || FVector::DotProduct(Mass.Frame.Z, FVector::UpVector) <= 1.0 - 1e-6
				|| FMath::Abs(Mass.Frame.Origin.Z - Lot.BaseZ) > OnGround)
			{
				return;
			}
			FDreamCityGrammarFootprint& Footprint = Output.Footprints.AddDefaulted_GetRef();
			Footprint.Points.Reserve(Mass.Polygon.Num());
			for (const FVector2D& Point : Mass.Polygon)
			{
				Footprint.Points.Add(FVector2D(Mass.Frame.ToWorld(FVector(Point.X, Point.Y, 0.0))));
			}
		}

		/** How large a mass built of another -- a tower on a podium's top -- must be to be kept as one of the building's, m²:
		 *  what stands on a roof smaller than this is its gear, no mass of the building's. */
		static constexpr double LeastNestedMass = 20.0;

		/** A mass something is built of, wherever it stands, kept for the far view (FDreamCityGrammarMass): what it is built of
		 *  knows it by its index, so a roof on its top says what tops it. None round a bend, nor of a street's profile or a room;
		 *  of one built of another, only as large as LeastNestedMass. */
		void NoteMass(FScope& Scope)
		{
			const FGeometry& Mass = Scope.Geo;
			if (Section || Grammar.bRoom || Mass.Shape != EShape::Mass || Mass.Bend || Mass.Polygon.Num() < 3
				|| FVector::DotProduct(Mass.Frame.Z, FVector::UpVector) <= 1.0 - 1e-6)
			{
				return;
			}
			if (Scope.Mass != INDEX_NONE && FMath::Abs(DreamCity::Polygon::SignedArea(Mass.Polygon)) < LeastNestedMass * 1e4)
			{
				return;
			}
			FDreamCityGrammarMass Noted;
			Noted.Points.Reserve(Mass.Polygon.Num());
			for (const FVector2D& Point : Mass.Polygon)
			{
				Noted.Points.Add(FVector2D(Mass.Frame.ToWorld(FVector(Point.X, Point.Y, 0.0))));
			}
			Noted.Base = Mass.Frame.Origin.Z;
			Noted.Height = Mass.Height;
			Noted.Taper = Mass.Taper;
			Noted.TaperCenter = FVector2D(Mass.Frame.ToWorld(FVector(Mass.TaperCenter.X, Mass.TaperCenter.Y, 0.0)));
			// One the building noted already, where it stands as high on the same outline: two rules of one mass -- its storeys,
			// and its signs laid on its faces -- that each comp it, as one, so the far view draws it once and a roof on either tops it.
			int32 Same = INDEX_NONE;
			for (int32 Index = 0; Index < Output.Masses.Num(); ++Index)
			{
				const FDreamCityGrammarMass& Was = Output.Masses[Index];
				if (Was.Base == Noted.Base && Was.Height == Noted.Height && Was.Taper == Noted.Taper && Was.Points == Noted.Points)
				{
					Same = Index;
					break;
				}
			}
			if (Same != INDEX_NONE)
			{
				Scope.Mass = Same;
				return;
			}
			Scope.Mass = Output.Masses.Add(MoveTemp(Noted));
		}

		void RunTerminal(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			if (Rule.Terminal.Kind == EDreamCityTerminalKind::Mesh || Rule.Terminal.Kind == EDreamCityTerminalKind::Poly)
			{
				NoteFootprint(Scope);
				NoteMass(Scope);
			}
			const int32 Polygons = Output.Polygons.Num();
			LayTerminal(Rule, Scope);
			if (Scope.Geo.Bend && !bAborted)
			{
				BendPolygons(*Scope.Geo.Bend, Polygons);
			}
		}

		/**
		 * What a mesh or a point says for the city to settle its dressing by -- a mesh's Tags, a Footprint, a Stage, a Slide,
		 * its Limits, a Rank, what it Takes -- evaluated in its scope, for each piece or point it lays to take with its identity
		 * and its ways; false where it says none of it, which is nearly every terminal.
		 */
		bool SettleOf(const FDreamCityGrammarRule& Rule, FScope& Scope, FDreamCityGrammarSettle& Out)
		{
			const FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
			const bool bPoint = Terminal.Kind == EDreamCityTerminalKind::Point;
			if ((bPoint || Terminal.Tags.IsEmpty()) && Terminal.Footprint.IsEmpty() && Terminal.Stage == EDreamCitySettleStage::Unset
				&& Terminal.Slide == INDEX_NONE && Terminal.Limits.IsEmpty() && Terminal.Rank == INDEX_NONE && Terminal.Takes.IsEmpty())
			{
				return false;
			}
			Out.bPoint = bPoint;
			if (!bPoint)
			{
				Out.Tags = Terminal.Tags;
			}
			for (int32 Axis = 0; Axis < 2 && Terminal.Footprint.Num() == 2; ++Axis)
			{
				const double Given = Terminal.Footprint[Axis] == INDEX_NONE ? 0.0 : Eval(Terminal.Footprint[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Out.Footprint[Axis] = FMath::IsFinite(Given) ? FMath::Max(Given, 0.0) : 0.0;
			}
			Out.Stage = Terminal.Stage;
			if (Terminal.Slide != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Slide, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Out.Slide = FMath::IsFinite(Given) ? FMath::Max(Given, 0.0) : 0.0;
			}
			Out.Limits = Terminal.Limits;
			Out.Takes = Terminal.Takes;
			if (Terminal.Rank != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Rank, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Out.Rank = FMath::IsFinite(Given) ? Given : 0.0;
			}
			return true;
		}

		/** A terminal's settling for one piece or point it laid in Frame -- carried onto the bend by Onto where its scope is
		 *  bent -- its row the scope's, else the frame's X. */
		void AddSettle(const FDreamCityGrammarSettle& Said, const FDreamCityId& Of, const FScope& Scope, const FFrame& Frame, const FTransform* Onto)
		{
			FDreamCityGrammarSettle& Settle = Output.Settles.Add_GetRef(Said);
			Settle.Of = Of;
			const FVector Along = Scope.Row.IsNearlyZero() ? Frame.X : Scope.Row;
			Settle.Across = Onto ? Onto->TransformVectorNoScale(Frame.X) : Frame.X;
			Settle.Along = Onto ? Onto->TransformVectorNoScale(Along) : Along;
		}

		/**
		 * point(...): a point on the ground of each box of the scope -- at the foot of a side face, at the middle of a level
		 * one -- Place of the way across it (the middle where none is given), moved by Offset along the scope's axes, facing
		 * out of a side face or along a level scope's Y unless Facing says otherwise; upright, its way made level -- but a sign's
		 * or an ad's face that Facing leans up or down, which keeps the lean (FDreamCityGrammarPoint::bLeans). In a bent scope
		 * it goes onto the bend as a piece at its own size does.
		 */
		void LayPoints(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
			double Across = 0.5;
			if (Terminal.Place != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Place, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				if (!(Given >= 0.0 && Given <= 1.0))
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("Place runs from 0 to 1, got %g (first at %s): it is clamped"), Given, *Scope.Path));
				}
				Across = FMath::Clamp(FMath::IsFinite(Given) ? Given : 0.0, 0.0, 1.0);
			}
			FVector Offset = FVector::ZeroVector;
			FVector Facing = FVector::ZeroVector;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (Terminal.Offset.IsValidIndex(Axis) && Terminal.Offset[Axis] != INDEX_NONE)
				{
					Offset[Axis] = Eval(Terminal.Offset[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				}
				if (Terminal.Facing.IsValidIndex(Axis) && Terminal.Facing[Axis] != INDEX_NONE)
				{
					Facing[Axis] = Eval(Terminal.Facing[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				}
			}
			// A sign's words: how big, which, in what -- a palette drawn for the building.
			FVector2D Size = FVector2D::ZeroVector;
			for (int32 Axis = 0; Axis < 2 && Axis < Terminal.Size.Num(); ++Axis)
			{
				if (Terminal.Size[Axis] != INDEX_NONE)
				{
					const double Given = Eval(Terminal.Size[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
					Size[Axis] = FMath::IsFinite(Given) ? FMath::Max(Given, 0.0) : 0.0;
				}
			}
			int32 Word = 0;
			if (Terminal.Word != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Word, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Word = FMath::IsFinite(Given) ? static_cast<int32>(FMath::Clamp(FMath::RoundToDouble(Given), -1e9, 1e9)) : 0;
			}
			const FName Material = Terminal.Material.IsNone() || Kit.FindPalette(Terminal.Material) == INDEX_NONE ? Terminal.Material : PaletteChoice(Terminal.Material);
			// A light's: how it shines, as said -- a value out of what a light can be made what it can, and said.
			FDreamCityLampLight Light;
			if (Terminal.bShines)
			{
				Light.bSaid = true;
				Light.Shine = Terminal.Shine;
				const auto Given = [&](const int32 Expr)
				{
					const double Value = Eval(Expr, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
					return FMath::IsFinite(Value) ? Value : 0.0;
				};
				const auto Within = [&](const TCHAR* What, const double Value, const double Low, const double High)
				{
					if (!(Value >= Low && Value <= High))
					{
						Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
							FString::Printf(TEXT("%s runs from %g to %g, got %g (first at %s): it is clamped"), What, Low, High, Value, *Scope.Path));
					}
					return FMath::Clamp(Value, Low, High);
				};
				if (Terminal.Shine == EDreamCityShine::Down && Terminal.Cone.Num() == 2)
				{
					Light.OuterCone = static_cast<float>(Within(TEXT("A Cone's outer angle"), Given(Terminal.Cone[1]), 1.0, 80.0));
					Light.InnerCone = static_cast<float>(Within(TEXT("A Cone's inner angle"), Given(Terminal.Cone[0]), 0.0, Light.OuterCone));
				}
				if (Terminal.Reach != INDEX_NONE)
				{
					Light.Reach = static_cast<float>(Within(TEXT("Reach"), Given(Terminal.Reach), 1.0, 1e6));
				}
				if (Terminal.Bright != INDEX_NONE)
				{
					Light.Bright = static_cast<float>(Within(TEXT("Bright"), Given(Terminal.Bright), 0.0, 1e3));
				}
				if (Terminal.Source != INDEX_NONE)
				{
					Light.Source = static_cast<float>(Within(TEXT("Source"), Given(Terminal.Source), 0.0, 1e4));
				}
			}
			const FName RuleName = Grammar.Symbols[Scope.Symbol].Name;
			FDreamCityGrammarSettle Settle;
			bool bSettle = SettleOf(Rule, Scope, Settle);
			// What is marked on ground an occupant holds is the occupant's.
			if (Scope.Territory != INDEX_NONE)
			{
				Settle.bPoint = true;
				Settle.Territory = Scope.Territory;
				bSettle = true;
			}
			// How someone uses it, where it is used: the sides it is come to from, how much room it takes, where a hand touches.
			const auto Measure = [&](const int32 Expr)
			{
				if (Expr == INDEX_NONE)
				{
					return 0.0;
				}
				const double Value = Eval(Expr, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				return FMath::IsFinite(Value) ? FMath::Max(Value, 0.0) : 0.0;
			};
			TArray<FVector, TInlineAllocator<4>> Enters;
			for (int32 Index = 0; Index + 2 < Terminal.Enter.Num(); Index += 3)
			{
				FVector Way;
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					Way[Axis] = Terminal.Enter[Index + Axis] == INDEX_NONE ? 0.0 : Eval(Terminal.Enter[Index + Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				}
				if (Way.Normalize())
				{
					Enters.Add(Way);
				}
			}
			FVector Touch = FVector::ZeroVector;
			for (int32 Axis = 0; Axis < 3 && Terminal.Touch.Num() == 3; ++Axis)
			{
				Touch[Axis] = Terminal.Touch[Axis] == INDEX_NONE ? 0.0 : Eval(Terminal.Touch[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
			}
			const double Every = Measure(Terminal.Every);
			const float Width = static_cast<float>(Measure(Terminal.Width));
			const float Length = static_cast<float>(Measure(Terminal.Length));
			int32 Ordinal = 0;
			for (const FTarget& Target : TargetsOf(Scope, false))
			{
				// Laid again every Every along the box's X, as many as fit, half a step in from each end: none where none fits.
				TArray<double, TInlineAllocator<8>> Acrosses;
				if (Every > 0.0)
				{
					const int32 Count = FMath::FloorToInt32(Target.Size.X / Every + 1e-6);
					if (Count <= 0)
					{
						Report(Codes::EveryTooShort, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
							FString::Printf(TEXT("a point laid every %gcm along a box %gcm long: none is laid there (first at %s)"), Every, Target.Size.X, *Scope.Path));
					}
					for (int32 Each = 0; Each < Count; ++Each)
					{
						Acrosses.Add((Each + 0.5) / Count);
					}
				}
				else
				{
					Acrosses.Add(Across);
				}
				for (int32 Row = 0; Row < Acrosses.Num(); ++Row)
				{
					const bool bLevel = FMath::Abs(Target.Frame.Z.Z) > 0.7;
					const FVector Local = FVector(Acrosses[Row] * Target.Size.X, bLevel ? 0.5 * Target.Size.Y : 0.0, 0.0) + Offset;
					const FVector Way = Facing.IsNearlyZero() ? (bLevel ? FVector::YAxisVector : FVector::ZAxisVector) : Facing.GetSafeNormal();
					FVector Where = Target.Frame.ToWorld(Local);
					FVector Forward = Target.Frame.Direction(Way);
					FVector Hand = Target.Frame.ToWorld(Local + Touch);
					TArray<FVector, TInlineAllocator<4>> Sides;
					for (const FVector& Enter : Enters)
					{
						Sides.Add(Target.Frame.Direction(Enter));
					}
					TOptional<FTransform> Onto;
					if (const FBend* Bend = Scope.Geo.Bend.Get())
					{
						// Onto the bend where it stands, not on the chord of its scope's box, which a long face's bend turns and
						// moves out from the edges it holds: as wide as its Size -- a sign's, an ad's, a screen's face -- on the chord
						// between where the edges are at its two ends, moved out by as much as they stand out of it there; of no
						// width -- a door, a light -- onto the edge under it.
						const FVector Up = Bend->Base.Y;
						FVector Sideways = FVector::CrossProduct(Up, Forward - Up * FVector::DotProduct(Forward, Up));
						const double Half = Sideways.Normalize() ? 0.5 * Size.X : 0.0;
						const double A = Bend->AlongOf(Where - Sideways * Half);
						const double B = Bend->AlongOf(Where + Sideways * Half);
						Onto = Bend->OntoChordClear(FMath::Min(A, B), FMath::Max(A, B), FMath::Min(A, B), FMath::Max(A, B));
						Where = Onto->TransformPosition(Where);
						Forward = Onto->TransformVectorNoScale(Forward);
						Hand = Onto->TransformPosition(Hand);
						for (FVector& Side : Sides)
						{
							Side = Onto->TransformVectorNoScale(Side);
						}
					}
					FVector Level(Forward.X, Forward.Y, 0.0);
					if (!Level.Normalize())
					{
						Level = FVector(Target.Frame.X.X, Target.Frame.X.Y, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
					}
					// A sign's or an ad's face its Facing leans out of the scope's level -- up or down a level scope's Z, an upright
					// one's Y -- keeps the lean: X the way it looks, Z the world's up as it lies on the face; one that looks all but
					// straight up or down has no up on it, and stands level as every other point does.
					const FVector Looks = Forward.GetSafeNormal();
					const bool bFace = Terminal.Tags.Contains(DreamCity::Grammar::SignTag) || Terminal.Tags.Contains(DreamCity::Grammar::AdTag);
					const bool bLeans = bFace && (bLevel ? Way.Z : Way.Y) != 0.0 && FMath::Abs(Looks.Z) < MostLean;
					FDreamCityGrammarPoint& Point = Output.Points.AddDefaulted_GetRef();
					Point.Tags = Terminal.Tags;
					Point.Transform = FTransform(FRotationMatrix::MakeFromXZ(bLeans ? Looks : Level, FVector::UpVector).ToQuat(), Where);
					Point.bLeans = bLeans;
					Point.Rule = RuleName;
					Point.Size = Size;
					Point.Word = Word;
					Point.Material = Material;
					Point.Ad = Terminal.Ad;
					Point.AdBrand = Terminal.AdBrand;
					Point.Lit = Terminal.Lit;
					Point.Light = Light;
					Point.AdShape = Terminal.AdShape;
					Point.Raised = Terminal.Raised;
					Point.Bevel = Terminal.Bevel;
					Point.BevelSteps = Terminal.BevelSteps;
					for (const FVector& Side : Sides)
					{
						FVector Flat(Side.X, Side.Y, 0.0);
						if (Flat.Normalize())
						{
							Point.Enter.AddUnique(Flat);
						}
					}
					Point.Width = Width;
					Point.Length = Length;
					Point.bTouch = Terminal.Touch.Num() == 3;
					Point.Touch = Point.bTouch ? Hand : FVector::ZeroVector;
					Point.Users = Terminal.Users;
					Point.Event = Terminal.Event;
					Point.Anim = Terminal.Anim;
					// One of a row laid every so far is the row's, by where it stands in it; a point alone is as it always was.
					const FString Path = Every > 0.0 ? FString::Printf(TEXT("%s/point[%d]/%d"), *Scope.Path, Ordinal, Row) : FString::Printf(TEXT("%s/point[%d]"), *Scope.Path, Ordinal);
					Point.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Path);
					Point.Instance = DreamCity::Grammar::InstanceId(Point.Scope);
					if (Options.bRecordPaths)
					{
						Point.Path = Path;
					}
					if (bSettle)
					{
						AddSettle(Settle, Point.Instance, Scope, Target.Frame, Onto.GetPtrOrNull());
					}
				}
				++Ordinal;
			}
		}

		/** walk(Min): along each box of the scope a way people walk, looked across every WalkStep along its Y, from where its X
		 *  starts to where it ends, at its foot. Nothing is drawn. */
		void LayWalk(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
			double Min = DreamCity::GrammarIR::WalkMin;
			if (Terminal.Min != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Min, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				Min = FMath::IsFinite(Given) && Given > 0.0 ? Given : Min;
			}
			for (const FTarget& Target : TargetsOf(Scope, false))
			{
				FDreamCityGrammarWalk& Walk = Output.Walks.AddDefaulted_GetRef();
				Walk.Min = Min;
				Walk.Line = Rule.TailLine;
				Walk.Column = Rule.TailColumn;
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Target.Size.Y / DreamCity::GrammarIR::WalkStep - 1e-6));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					const double Y = Target.Size.Y * Step / Steps;
					Walk.From.Add(Target.Frame.ToWorld(FVector(0.0, Y, 0.0)));
					Walk.To.Add(Target.Frame.ToWorld(FVector(Target.Size.X, Y, 0.0)));
				}
			}
		}

		/** interior(Kind, Height, Wall): the polygon of a level scope -- a footprint, a mass's bottom, a level face -- kept as the
		 *  floor of a room of Kind, Height high, its walls Wall in from its outline (City.md, Rooms); one room of a kind to a
		 *  building, the first kept. Nothing is drawn, and a street profile's road holds no room. */
		void LayInterior(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
			const FGeometry& Geo = Scope.Geo;
			const bool bLevel = Geo.Shape == EShape::Mass || ((Geo.Shape == EShape::Footprint || Geo.Shape == EShape::Face) && FMath::Abs(Geo.Frame.Z.Z) > 0.7);
			if (Section || !bLevel || Geo.Polygon.Num() < 3)
			{
				Report(Codes::InteriorNotLevel, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("interior() keeps a level scope's polygon as a room's floor, and its scope is no level one: no room is kept (first at %s)"), *Scope.Path));
				return;
			}
			if (Terminal.RoomKind.IsNone())
			{
				return;
			}
			if (Output.Rooms.ContainsByPredicate([&Terminal](const FDreamCityGrammarRoom& Room) { return Room.Kind == Terminal.RoomKind; }))
			{
				Report(Codes::InteriorTwice, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("a second room of a %s on one building: the first is kept (first at %s)"), *Terminal.RoomKind.ToString(), *Scope.Path));
				return;
			}
			FDreamCityGrammarRoom& Room = Output.Rooms.AddDefaulted_GetRef();
			Room.Kind = Terminal.RoomKind;
			Room.Polygon.Reserve(Geo.Polygon.Num());
			double Base = TNumericLimits<double>::Max();
			for (const FVector2D& Point : Geo.Polygon)
			{
				const FVector Straight = Geo.Frame.ToWorld(FVector(Point.X, Point.Y, 0.0));
				const FVector World = Geo.Bend ? Geo.Bend->Bent(Straight) : Straight;
				Room.Polygon.Add(FVector2D(World));
				Base = FMath::Min(Base, World.Z);
			}
			// Seen from above whichever way its scope looks: a mass's bottom looks down.
			if (DreamCity::Polygon::SignedArea(Room.Polygon) < 0.0)
			{
				for (int32 Low = 0, High = Room.Polygon.Num() - 1; Low < High; ++Low, --High)
				{
					Swap(Room.Polygon[Low], Room.Polygon[High]);
				}
			}
			// How high and how thick, as written: a value out of what a room can be is made what it can, and said.
			const auto Length = [&](const int32 Expr, const double Unsaid, const double Low, const double High, const TCHAR* What)
			{
				const double Value = Expr == INDEX_NONE ? Unsaid : Eval(Expr, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				if (!(Value >= Low && Value <= High))
				{
					Report(Codes::InteriorOutOfRange, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("a room's %s runs from %gcm to %gcm, got %g (first at %s): it is clamped"), What, Low, High, Value, *Scope.Path));
				}
				return FMath::IsFinite(Value) ? FMath::Clamp(Value, Low, High) : Unsaid;
			};
			Room.Base = Base;
			Room.Height = Length(Terminal.RoomHeight, DreamCity::GrammarIR::RoomHeight, DreamCity::GrammarIR::LowestRoom, DreamCity::GrammarIR::HighestRoom, TEXT("Height"));
			Room.Wall = Length(Terminal.RoomWall, DreamCity::GrammarIR::RoomWall, 0.0, DreamCity::GrammarIR::ThickestWall, TEXT("Wall"));
			Room.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Scope.Path);
			Room.Line = Rule.TailLine;
			Room.Column = Rule.TailColumn;
		}

		void LayTerminal(const FDreamCityGrammarRule& Rule, FScope& Scope)
		{
			const FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
			const FName RuleName = Grammar.Symbols[Scope.Symbol].Name;

			if (Terminal.Kind == EDreamCityTerminalKind::Poly)
			{
				int32 Ordinal = 0;
				for (const FTarget& Target : TargetsOf(Scope, true))
				{
					if (Target.Polygon.Num() < 3)
					{
						continue;
					}
					FDreamCityGrammarPolygon& Polygon = Output.Polygons.AddDefaulted_GetRef();
					for (const FVector2D& Point : Target.Polygon)
					{
						Polygon.Points.Add(Target.Frame.ToWorld(FVector(Point.X, Point.Y, 0.0)));
					}
					Polygon.Normal = Target.Frame.Z;
					Polygon.UAxis = Target.Frame.X;
					Polygon.VAxis = Target.Frame.Y;
					Polygon.UVOrigin = Target.Frame.Origin;
					Polygon.Material = Terminal.Material;
					Polygon.Rule = RuleName;
					const FString Path = FString::Printf(TEXT("%s/poly[%d]"), *Scope.Path, Ordinal++);
					Polygon.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Path);
					Polygon.Instance = DreamCity::Grammar::InstanceId(Polygon.Scope);
					if (Options.bRecordPaths)
					{
						Polygon.Path = Path;
					}
				}
				return;
			}

			if (Terminal.Kind == EDreamCityTerminalKind::Point)
			{
				LayPoints(Rule, Scope);
				return;
			}

			if (Terminal.Kind == EDreamCityTerminalKind::Walk)
			{
				LayWalk(Rule, Scope);
				return;
			}

			if (Terminal.Kind == EDreamCityTerminalKind::Interior)
			{
				LayInterior(Rule, Scope);
				return;
			}

			int32 SlotIndex = INDEX_NONE;
			if (!Terminal.Slot.IsNone())
			{
				SlotIndex = Kit.FindSlot(Terminal.Slot);
				if (SlotIndex == INDEX_NONE)
				{
					const int32 Category = Kit.FindCategory(Terminal.Slot);
					if (Category != INDEX_NONE)
					{
						const FDreamCityKitCategory& Members = Kit.Categories[Category];
						TArray<double, TInlineAllocator<8>> Weights;
						for (int32 Member = 0; Member < Members.Slots.Num(); ++Member)
						{
							Weights.Add(Members.Weights.IsValidIndex(Member) ? Members.Weights[Member] : 1.0);
						}
						const int32 Pick = RandomOf(&Scope).Weighted(Weights);
						SlotIndex = Pick == INDEX_NONE ? INDEX_NONE : Kit.FindSlot(Members.Slots[Pick]);
					}
				}
				if (SlotIndex == INDEX_NONE)
				{
					Report(Codes::MissingKitSlot, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("kit %s has no slot or category %s"), *Kit.Name, *Terminal.Slot.ToString()));
					return;
				}
			}
			const FDreamCityKitSlot* Slot = SlotIndex == INDEX_NONE ? nullptr : &Kit.Slots[SlotIndex];
			// A pack is laid whole, at its own size.
			if (Slot && Slot->IsPack() && Terminal.Fit != EDreamCityMeshFit::None && Terminal.Fit != EDreamCityMeshFit::Center)
			{
				Report(Codes::PackNotWhole, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
					FString::Printf(TEXT("%s is a pack, laid whole at its own size: give it Fit = None or Center"), *Slot->Name.ToString()));
				return;
			}
			const bool bMirror = Terminal.Mirror != INDEX_NONE && Eval(Terminal.Mirror, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn) != 0;
			FPlacing Placing;
			if (Terminal.Place != INDEX_NONE)
			{
				const double Across = Eval(Terminal.Place, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				if (!(Across >= 0.0 && Across <= 1.0))
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("Place runs from 0 to 1, got %g (first at %s): it is clamped"), Across, *Scope.Path));
				}
				Placing.Across = FMath::Clamp(FMath::IsFinite(Across) ? Across : 0.0, 0.0, 1.0);
			}
			for (int32 Axis = 0; Axis < 3 && Axis < Terminal.Offset.Num(); ++Axis)
			{
				if (Terminal.Offset[Axis] != INDEX_NONE)
				{
					Placing.Offset[Axis] = Eval(Terminal.Offset[Axis], &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				}
			}
			double Scale = 1.0;
			if (Terminal.Scale != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Scale, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				if (Given > 0.0 && FMath::IsFinite(Given))
				{
					Scale = Given;
				}
				else
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("Scale is a factor over 0, got %g (first at %s): the piece is laid at the size it is placed"), Given, *Scope.Path));
				}
			}
			// A decal takes no dirt: what it draws is the dirt.
			double Grime = 0.0;
			if (Terminal.Grime != INDEX_NONE)
			{
				const double Given = Eval(Terminal.Grime, &Scope, EdgeOf(Scope), Rule.TailLine, Rule.TailColumn);
				if (!(Given >= 0.0 && Given <= 1.0))
				{
					Report(Codes::BadValue, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("Grime runs from 0 to 1, got %g (first at %s): it is clamped"), Given, *Scope.Path));
				}
				Grime = FMath::Clamp(FMath::IsFinite(Given) ? Given : 0.0, 0.0, 1.0);
			}
			else if (!(Slot && Slot->bDecal))
			{
				Grime = UpkeepGrime(Scope);
			}
			if (Slot && Slot->bDecal)
			{
				Grime = 0.0;
			}

			int32 Ordinal = 0;
			int32 Cuts = 0;
			// The ground under the target a piece is laid in, for how high it stands over it.
			double Ground = 0.0;
			// A piece placed in a box of the scope; one given a Clip is a piece laid offline in a cell its tiling's edge
			// cuts, counted with the cuts. In a bent scope the box goes onto the bend, the clip with it, and a piece at its
			// own size stands clear of the bend; a piece laid with Fit = Deform carries the bend's curve besides, for its
			// mesh to be bent along. A Scale makes it bigger about its own origin where it is placed.
			const bool bClears = Terminal.Fit == EDreamCityMeshFit::None || Terminal.Fit == EDreamCityMeshFit::Center;
			FDreamCityGrammarSettle Settle;
			bool bSettle = SettleOf(Rule, Scope, Settle);
			// What is laid on ground an occupant holds is the occupant's.
			if (Scope.Territory != INDEX_NONE)
			{
				if (!bSettle)
				{
					Settle.Tags = Terminal.Tags;
				}
				Settle.Territory = Scope.Territory;
				bSettle = true;
			}
			// What a pack is tagged, each piece of it is.
			if (Slot && Slot->IsPack() && !Slot->Tags.IsEmpty())
			{
				if (!bSettle)
				{
					Settle.Tags = Terminal.Tags;
				}
				for (const FString& Tag : Slot->Tags)
				{
					Settle.Tags.AddUnique(FName(Tag));
				}
				bSettle = true;
			}
			// What a scatter strews is settled as clutter, a decal last, unless its terminal says when.
			if (Scope.bScattered && Settle.Stage == EDreamCitySettleStage::Unset)
			{
				if (!bSettle)
				{
					Settle.Tags = Terminal.Tags;
				}
				Settle.Stage = Slot && Slot->bDecal ? EDreamCitySettleStage::Decal : EDreamCitySettleStage::Clutter;
				bSettle = true;
			}
			const auto Emit = [&](const FFrame& Frame, const FVector& BoxOrigin, const FVector& BoxSize, const FTransform& AsPlaced, TArray<FVector> Clip = {})
			{
				FTransform Placed = AsPlaced;
				if (Scale != 1.0)
				{
					Placed.SetScale3D(AsPlaced.GetScale3D() * Scale);
				}
				const FTransform Onto = OntoBend(Scope, Frame, BoxOrigin, BoxSize, Placed, Slot, bClears);
				const FTransform Transform = Scope.Geo.Bend ? Placed * Onto : Placed;
				for (FVector& Point : Clip)
				{
					Point = Onto.TransformPosition(Point);
				}
				if (bAborted)
				{
					return;
				}
				if (Output.Instances.Num() >= Options.MaxInstances)
				{
					Report(Codes::BudgetExceeded, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("the lot expands to more than %d kit pieces (at %s): expansion stopped, nothing is built"), Options.MaxInstances, *Scope.Path));
					bAborted = true;
					return;
				}
				// A pack lays each of its pieces where it stands in it, the pack placed as a slot of its box is -- the same
				// cell of the dressing, a piece each of its own identity; a slot of one mesh, itself.
				const bool bPack = Slot && Slot->IsPack();
				const FString Laid = Clip.IsEmpty() ? FString::Printf(TEXT("%s/mesh[%d]"), *Scope.Path, Ordinal++) : FString::Printf(TEXT("%s/cut[%d]"), *Scope.Path, Cuts++);
				for (int32 Piece = 0; Piece < (bPack ? Slot->Members.Num() : 1) && !bAborted; ++Piece)
				{
					if (bPack && Piece > 0 && Output.Instances.Num() >= Options.MaxInstances)
					{
						Report(Codes::BudgetExceeded, EDreamCityDiagnosticSeverity::Error, Rule.TailLine, Rule.TailColumn,
							FString::Printf(TEXT("the lot expands to more than %d kit pieces (at %s): expansion stopped, nothing is built"), Options.MaxInstances, *Scope.Path));
						bAborted = true;
						return;
					}
					const FDreamCityKitPackMember* Member = bPack ? &Slot->Members[Piece] : nullptr;
					const int32 MemberSlot = Member && !Member->Slot.IsNone() ? Kit.FindSlot(Member->Slot) : INDEX_NONE;
					const FDreamCityKitSlot* Own = Member ? (MemberSlot == INDEX_NONE ? nullptr : &Kit.Slots[MemberSlot]) : Slot;
					const FTransform PieceTransform = Member ? Member->Transform() * Transform : Transform;
					// Not laid on ground a room's keep keeps clear; the rest keep their identities.
					if (Scope.Kept && !Scope.Kept->IsEmpty() && StandsInKept(*Scope.Kept, Own, PieceTransform, Frame, BoxOrigin, BoxSize, Scope.Geo.Bend ? &Onto : nullptr))
					{
						++KeptOff;
						continue;
					}
					FDreamCityGrammarInstance& Instance = Output.Instances.AddDefaulted_GetRef();
					Instance.Slot = Own ? Own->Name : NAME_None;
					Instance.Asset = Own ? Own->Mesh : Member ? Member->Mesh : Terminal.Asset;
					Instance.Transform = PieceTransform;
					Instance.Shown = Member && Member->Shown != EDreamCityShown::Always ? Member->Shown : Terminal.Shown;
					Instance.Rounds = Terminal.Rounds;
					Instance.Rule = RuleName;
					Instance.Material = Terminal.Material;
					Instance.Materials = MaterialsOf(Own, Terminal.Material);
					Instance.Clip = Member ? TArray<FVector>() : MoveTemp(Clip);
					if (Terminal.Fit == EDreamCityMeshFit::Deform)
					{
						DeformOf(Scope, Placed, Slot, Instance);
					}
					const FString Path = Member ? FString::Printf(TEXT("%s.%d"), *Laid, Piece) : Laid;
					Instance.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Path);
					Instance.Instance = DreamCity::Grammar::InstanceId(Instance.Scope);
					if (!Terminal.Tints.IsEmpty())
					{
						Instance.bTinted = TintOf(Instance.Instance, Terminal, Instance.Tint);
					}
					// A bend turns about the upright, so the height placed is the height laid.
					Instance.Grime = static_cast<float>(Own && Own->bDecal ? 0.0 : Grime);
					Instance.Rise = static_cast<float>((Member ? Member->Transform() * Placed : Placed).GetLocation().Z - Ground);
					// A building's window, lit at night as what it is in is used: its own slot's, a pack's, or its rule's.
					const FString WindowTag = DreamCity::Windows::Tag.ToString();
					if (!Section && !Grammar.bYard && !Grammar.bRoom && ((Own && Own->Tags.Contains(WindowTag)) || (Slot && Slot->Tags.Contains(WindowTag)) || Terminal.Tags.Contains(DreamCity::Windows::Tag)))
					{
						Instance.Light = DreamCity::Windows::LightOf(Lot, Instance.Instance, Instance.Rise, Instance.Transform.GetLocation());
					}
					// A piece shown by its lot's shop's hours, marked so: the hours given it as the bake makes the shop
					// (DreamCity::Life::StampHours); none, a shutter of no shop stays rolled up.
					if (Instance.Shown == EDreamCityShown::Closed || Instance.Shown == EDreamCityShown::Open)
					{
						Instance.Light = FVector3f(Instance.Shown == EDreamCityShown::Closed ? DreamCity::Windows::WhileShut : DreamCity::Windows::WhileOpen, 0.0f, 0.0f);
					}
					if (Options.bRecordPaths)
					{
						Instance.Path = Path;
					}
					if (bSettle)
					{
						AddSettle(Settle, Instance.Instance, Scope, Frame, Scope.Geo.Bend ? &Onto : nullptr);
					}
				}
			};

			// A polygon in the scope's plane, lifted by Lift in its axes, its texture running along them from the lifted
			// origin.
			const auto AddPolygon = [&](const FFrame& Frame, const TArray<FVector2D>& Outline, const FVector& Lift) -> FDreamCityGrammarPolygon&
			{
				FDreamCityGrammarPolygon& Polygon = Output.Polygons.AddDefaulted_GetRef();
				for (const FVector2D& Point : Outline)
				{
					Polygon.Points.Add(Frame.ToWorld(FVector(Point.X, Point.Y, 0.0) + Lift));
				}
				Polygon.Normal = Frame.Z;
				Polygon.UAxis = Frame.X;
				Polygon.VAxis = Frame.Y;
				Polygon.UVOrigin = Frame.ToWorld(Lift);
				Polygon.Rule = RuleName;
				return Polygon;
			};

			// A flat part of the piece textured as the piece's top would be there: the cell the piece fills starts at Corner
			// and is Cell across, the piece stretched to it and mirrored in it as it would be laid. A slot whose top
			// could not be read leaves the texture along the scope, cm.
			const auto TexturePiece = [&](FDreamCityGrammarPolygon& Polygon, const FFrame& Frame, const FVector& Corner, const FVector2D& Cell, const bool bMirrored)
			{
				if (!Slot || !Slot->bTopTexture || Slot->Size.X <= Tiny || Slot->Size.Y <= Tiny)
				{
					return;
				}
				// The slot's own x and y per cm along the scope, and its texture per cm along the world, a metre to a unit.
				const FVector AlongX = Frame.X * ((bMirrored ? -1.0 : 1.0) * Slot->Size.X / Cell.X);
				const FVector AlongY = Frame.Y * (Slot->Size.Y / Cell.Y);
				Polygon.UAxis = (AlongX * Slot->TopU.X + AlongY * Slot->TopU.Y) * 100.0;
				Polygon.VAxis = (AlongX * Slot->TopV.X + AlongY * Slot->TopV.Y) * 100.0;
				Polygon.UVOrigin = Frame.ToWorld(Corner);
				FVector2D Offset = Slot->TopOrigin;
				if (bMirrored)
				{
					Offset += FVector2D(Slot->TopU.X, Slot->TopV.X) * Slot->Size.X;
				}
				Polygon.UVOffset = Offset * 100.0;
			};

			// What a tiling's edge cuts off a piece, for a game: the part of its cell inside the polygon, drawn flat in
			// the piece's first material -- its rule's or its slot's, else its mesh's own.
			const auto EmitCut = [&](const FFrame& Frame, const TArray<FVector2D>& Part, const FVector& Lift) -> FDreamCityGrammarPolygon&
			{
				FDreamCityGrammarPolygon& Polygon = AddPolygon(Frame, Part, Lift);
				const TArray<FName> Materials = MaterialsOf(Slot, Terminal.Material);
				if (!Materials.IsEmpty() && !Materials[0].IsNone())
				{
					Polygon.Material = Materials[0];
				}
				else if (Slot)
				{
					Polygon.Mesh = Slot->Mesh;
				}
				const FString Path = FString::Printf(TEXT("%s/cut[%d]"), *Scope.Path, Cuts++);
				Polygon.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Path);
				Polygon.Instance = DreamCity::Grammar::InstanceId(Polygon.Scope);
				if (Options.bRecordPaths)
				{
					Polygon.Path = Path;
				}
				return Polygon;
			};

			// On a ridge or a hip a piece stands on the line, the line running through the middle of its depth.
			const FVector Start(0.0, 0.0, Scope.Geo.Shape == EShape::Line && Slot ? -Slot->Size.Z * 0.5 : 0.0);
			for (const FTarget& Target : TargetsOf(Scope, false))
			{
				// A decal lies on level ground: up a wall or a roof's slope it is not laid at all.
				if (Slot && Slot->bDecal && !(Target.Frame.Z.Z > LevelCosine))
				{
					Report(Codes::DecalNotLevel, EDreamCityDiagnosticSeverity::Warning, Rule.TailLine, Rule.TailColumn,
						FString::Printf(TEXT("%s is a decal and lies on level ground only: none is laid on a scope that is not level (first at %s)"),
							*Slot->Name.ToString(), *Scope.Path));
					continue;
				}
				Ground = Target.Ground;
				if (Terminal.Fit != EDreamCityMeshFit::Tile || !Slot)
				{
					// A piece at its own size stands only where its cell's outline holds it: on a roof that is not its
					// own box, plant set out in rows across the box does not stand on the roof's edge.
					if (Slot && Terminal.Fit != EDreamCityMeshFit::Stretch && Terminal.Fit != EDreamCityMeshFit::Deform
							&& CrossesOutline(Target, Start, *Slot, Terminal.Fit, bMirror, Placing))
					{
						continue;
					}
					Emit(Target.Frame, Start, Target.Size, Place(Target.Frame, Start, Target.Size, Slot, Terminal.Fit, bMirror, Placing));
					continue;
				}
				// Equal division along X and Y. On a polygon that is not its own box, a cell wholly inside it is a piece,
				// and a cell its edge crosses is cut to it and drawn flat at the pieces' depth, as they are drawn: the
				// tiling ends where the polygon does instead of stepping round it.
				const FDreamCityTileResult Across = DreamCity::Fit::Tile(Target.Size.X, Slot->Size.X);
				FDreamCityTileResult Up = DreamCity::Fit::Tile(Target.Size.Y, Slot->Size.Y);
				if (Up.Count == 0)
				{
					Up.Count = 1;
					Up.Spacing = Target.Size.Y;
				}
				const double Depth = Target.Size.Z > Tiny && Slot->Size.Z > Tiny ? Target.Size.Z : Slot->Size.Z;
				const FVector Lift(Placing.Offset.X, Placing.Offset.Y, Placing.Offset.Z + Depth);

				// A slot with a Flat material is drawn as the surface it tiles, for a game: one polygon in it.
				if (!Slot->Flat.IsEmpty() && !Options.bOffline)
				{
					const TArray<FVector2D> Outline = Target.Polygon.Num() >= 3 ? Target.Polygon
						: TArray<FVector2D>{ FVector2D::ZeroVector, FVector2D(Target.Size.X, 0.0), FVector2D(Target.Size.X, Target.Size.Y), FVector2D(0.0, Target.Size.Y) };
					FDreamCityGrammarPolygon& Polygon = AddPolygon(Target.Frame, Outline, Lift);
					const FName FlatMaterial(*Slot->Flat);
					Polygon.Material = Kit.FindPalette(FlatMaterial) != INDEX_NONE ? PaletteChoice(FlatMaterial) : FlatMaterial;
					// One piece's texture after the next from where the tiling starts, at the piece's own size.
					TexturePiece(Polygon, Target.Frame, Lift, FVector2D(Slot->Size), false);
					const FString Path = FString::Printf(TEXT("%s/flat[%d]"), *Scope.Path, Ordinal++);
					Polygon.Scope = DreamCity::Grammar::ScopeId(Scope.Root, Path);
					Polygon.Instance = DreamCity::Grammar::InstanceId(Polygon.Scope);
					if (Options.bRecordPaths)
					{
						Polygon.Path = Path;
					}
					continue;
				}

				const bool bCut = Target.Polygon.Num() >= 3 && !FillsItsBox(Target.Polygon, Target.Size);
				const bool bConvex = bCut && DreamCity::Polygon::IsConvex(Target.Polygon);
				for (int32 Row = 0; Row < Up.Count && !bAborted; ++Row)
				{
					for (int32 Column = 0; Column < Across.Count && !bAborted; ++Column)
					{
						const FVector Corner = Start + FVector(Column * Across.Spacing, Row * Up.Spacing, 0.0);
						const FVector Cell(Across.Spacing, Up.Spacing, Target.Size.Z);
						if (bCut)
						{
							const FBox2D Box(FVector2D(Corner.X, Corner.Y), FVector2D(Corner.X + Cell.X, Corner.Y + Cell.Y));
							// A convex polygon holds the whole cell when it holds its corners; else the cut says.
							if (!bConvex || !HoldsCorners(Target.Polygon, Box))
							{
								const TArray<TArray<FVector2D>> Parts = DreamCity::Polygon::InsideBox(Target.Polygon, Box);
								double Inside = 0;
								for (const TArray<FVector2D>& Part : Parts)
								{
									Inside += DreamCity::Polygon::SignedArea(Part);
								}
								if (Inside < Box.GetArea() - CutArea)
								{
									for (const TArray<FVector2D>& Part : Parts)
									{
										if (DreamCity::Polygon::SignedArea(Part) <= CutArea)
										{
											continue;
										}
										if (!Options.bOffline)
										{
											TexturePiece(EmitCut(Target.Frame, Part, Lift), Target.Frame, Corner + Lift, FVector2D(Cell), bMirror);
											continue;
										}
										// Offline, the whole piece, and the part of its cell it is cut to.
										TArray<FVector> Clip;
										for (const FVector2D& Point : Part)
										{
											Clip.Add(Target.Frame.ToWorld(FVector(Point.X, Point.Y, 0.0)));
										}
										FPlacing Moved;
										Moved.Offset = Placing.Offset;
										Emit(Target.Frame, Corner, Cell, Place(Target.Frame, Corner, Cell, Slot, EDreamCityMeshFit::Tile, bMirror, Moved), MoveTemp(Clip));
									}
									continue;
								}
							}
						}
						FPlacing Moved;
						Moved.Offset = Placing.Offset;
						Emit(Target.Frame, Corner, Cell, Place(Target.Frame, Corner, Cell, Slot, EDreamCityMeshFit::Tile, bMirror, Moved));
					}
				}
			}
		}
	};
}

namespace DreamCity::Grammar
{
	FDreamCityGrammarOutput Expand(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, const FDreamCityExpandOptions& Options)
	{
		DreamCityGrammarVMPrivate::FExpander Expander(Lot, Grammar, Kit, Options);
		FDreamCityGrammarOutput Output = Expander.Run();
		// The piece of a building under a way passing through it has the way over its roof: nothing stands on it, nor rises
		// over it.
		if (Lot.Values.Contains(DreamCity::LotValues::Through) && !Lot.Values.Contains(DreamCity::LotValues::Over))
		{
			const double Top = Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height);
			const auto Over = [Top](const FVector& Point) { return Point.Z > Top + 1.0; };
			Output.Instances.RemoveAll([Top](const FDreamCityGrammarInstance& Instance) { return Instance.Transform.GetLocation().Z >= Top - 1.0; });
			Output.Polygons.RemoveAll([&Over](const FDreamCityGrammarPolygon& Polygon) { return Polygon.Points.ContainsByPredicate(Over); });
			Output.Points.RemoveAll([Top](const FDreamCityGrammarPoint& Point) { return Point.Transform.GetLocation().Z >= Top - 1.0; });
			Output.RoofLines.RemoveAll([&Over](const FDreamCityGrammarRoofLine& Line) { return Over(Line.A) || Over(Line.B); });
		}
		return Output;
	}

	FDreamCityGrammarOutput ExpandLot(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const TFunctionRef<const FDreamCityGrammarIR*(FName)> FindGrammar, const FDreamCityExpandOptions& Options)
	{
		FDreamCityGrammarOutput Output = Expand(Lot, Grammar, Kit, Options);
		const FDreamCityGrammarIR* Variant = Lot.VariantGrammar.IsNone() || (Lot.VariantRounds & DreamCity::Rounds::All) == 0 ? nullptr : FindGrammar(Lot.VariantGrammar);
		const FDreamCityGrammarIR* Overlay = Lot.OverlayGrammar.IsNone() || (Lot.OverlayRounds & DreamCity::Rounds::All) == 0 ? nullptr : FindGrammar(Lot.OverlayGrammar);
		if (!Variant && !Overlay)
		{
			return Output;
		}
		// Its own pieces in the rounds the variant leaves it; one shown in none of them is not laid.
		if (Variant)
		{
			for (FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				Instance.Rounds = DreamCity::Rounds::Within(Instance.Rounds, Lot.VariantRounds, false);
			}
			Output.Instances.RemoveAll([](const FDreamCityGrammarInstance& Instance) { return Instance.Rounds == DreamCity::Rounds::Never; });
		}
		// What the variant and the overlay lay, each grown on the lot as its own grammar is but under an identity of its own, so
		// that no piece of theirs takes the name of one of the lot's.
		const auto Lay = [&Lot, &Kit, &Options, &Output](const FDreamCityGrammarIR& Laid, const TCHAR* const As, const uint8 Rounds)
		{
			FDreamCityLot Under = Lot;
			Under.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot, Lot.Id).Text(As).Build();
			Under.VariantGrammar = NAME_None;
			Under.OverlayGrammar = NAME_None;
			FDreamCityGrammarOutput Grown = Expand(Under, Laid, Kit, Options);
			for (FDreamCityGrammarInstance& Instance : Grown.Instances)
			{
				Instance.Rounds = DreamCity::Rounds::Within(Instance.Rounds, Rounds, true);
				if (Instance.Rounds != DreamCity::Rounds::Never)
				{
					Output.Instances.Add(MoveTemp(Instance));
				}
			}
			Output.Diagnostics.Append(MoveTemp(Grown.Diagnostics));
		};
		if (Variant)
		{
			Lay(*Variant, TEXT("variant"), Lot.VariantRounds);
		}
		if (Overlay)
		{
			Lay(*Overlay, TEXT("overlay"), Lot.OverlayRounds);
		}
		return Output;
	}

	TMap<FName, double> LotValuesOf(const FDreamCityLot& Lot)
	{
		TMap<FName, double> Values = Lot.Values;
		const DreamCityGrammarVMPrivate::FLotMeasures Measures = DreamCityGrammarVMPrivate::MeasureOf(Lot);
		const TPair<FName, double> Measured[] = { { DreamCity::LotValues::Area, Measures.Area }, { DreamCity::LotValues::Frontage, Measures.Frontage },
			{ DreamCity::LotValues::Depth, Measures.Depth }, { DreamCity::LotValues::Corner, Measures.bCorner ? 1.0 : 0.0 }, { DreamCity::LotValues::Inner, Lot.bInner ? 1.0 : 0.0 } };
		for (const TPair<FName, double>& Each : Measured)
		{
			if (!Values.Contains(Each.Key))
			{
				Values.Add(Each.Key, Each.Value);
			}
		}
		return Values;
	}

	FDreamCityGrammarOutput ExpandProfile(const FDreamCityRoadSection& Section, const FDreamCityGrammarIR& Profile, const FDreamCityKit& Kit, const FDreamCityExpandOptions& Options)
	{
		// The section as a footprint: X along its first edge, across the road; Y, inward of it, along the road.
		FDreamCityLot Piece;
		Piece.Id = Section.Id;
		Piece.Seed = Section.Seed;
		Piece.Polygon = { FVector2D(0, 0), FVector2D(Section.Width, 0), FVector2D(Section.Width, Section.Length), FVector2D(0, Section.Length) };
		Piece.Edges.SetNum(Piece.Polygon.Num());
		DreamCityGrammarVMPrivate::FExpander Expander(Piece, Section, Profile, Kit, Options);
		return Expander.Run();
	}

	TArray<FName> FieldsRead(const FDreamCityGrammarIR& Grammar)
	{
		TArray<FName> Read;
		for (const FDreamCityExprNode& Node : Grammar.Expressions)
		{
			if (Node.Op == EDreamCityExprOp::Field || Node.Op == EDreamCityExprOp::Season)
			{
				Read.AddUnique(Node.Name);
			}
		}
		const bool bGrimedByUpkeep = Grammar.Rules.ContainsByPredicate([](const FDreamCityGrammarRule& Rule)
		{
			return Rule.Tail == EDreamCityRuleTail::Terminal && Rule.Terminal.Kind == EDreamCityTerminalKind::Mesh && Rule.Terminal.Grime == INDEX_NONE;
		});
		if (bGrimedByUpkeep)
		{
			Read.AddUnique(UpkeepField);
		}
		Read.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		return Read;
	}

	bool ReadsNodes(const FDreamCityGrammarIR& Grammar)
	{
		return Grammar.Expressions.ContainsByPredicate([](const FDreamCityExprNode& Node)
		{
			return Node.Op == EDreamCityExprOp::Near || Node.Op == EDreamCityExprOp::Vista;
		});
	}

	FDreamCityId ScopeId(const FDreamCityId& Root, const FStringView Path)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Scope, Root).Text(Path).Build();
	}

	FDreamCityId InstanceId(const FDreamCityId& Scope)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Instance, Scope).Build();
	}

	FTransform PlaceInBox(const FVector& BoxOrigin, const FVector& BoxSize, const FDreamCityKitSlot* Slot, const EDreamCityMeshFit Fit, const bool bMirror,
		const TOptional<double> Across, const FVector& Offset)
	{
		using DreamCityGrammarVMPrivate::Tiny;
		const FVector Piece = Slot ? Slot->Size : FVector::ZeroVector;
		const FVector Pivot = Slot ? Slot->Pivot : FVector::ZeroVector;
		FVector Scale = FVector::OneVector;
		FVector Corner = BoxOrigin;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Axis == 0 && Across.IsSet())
			{
				Corner.X += (BoxSize.X - Piece.X) * Across.GetValue();
				continue;
			}
			if ((Fit == EDreamCityMeshFit::Stretch || Fit == EDreamCityMeshFit::Tile || Fit == EDreamCityMeshFit::Deform) && BoxSize[Axis] > Tiny && Piece[Axis] > Tiny)
			{
				Scale[Axis] = BoxSize[Axis] / Piece[Axis];
			}
			if (Fit == EDreamCityMeshFit::Center && BoxSize[Axis] > Tiny)
			{
				Corner[Axis] += (BoxSize[Axis] - Piece[Axis]) * 0.5;
			}
		}
		Corner += Offset;
		FVector Local = Corner + Scale * Pivot;
		FVector Scale3D = Scale;
		if (bMirror)
		{
			// Flipped along X within the same box: the mesh origin moves to the mirror image of the pivot.
			Local.X = Corner.X + Piece.X * Scale.X - Scale.X * Pivot.X;
			Scale3D.X = -Scale.X;
		}
		return FTransform(FQuat::Identity, Local, Scale3D);
	}
}

bool FDreamCityGrammarOutput::HasErrors() const
{
	for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			return true;
		}
	}
	return false;
}

namespace DreamCity::RoadValues
{
	FName OnSide(const FName Name, const bool bRight)
	{
		return FName(*FString::Printf(TEXT("%s.%s"), *Name.ToString(), bRight ? TEXT("right") : TEXT("left")));
	}
}

namespace DreamCity::Windows
{
	namespace
	{
		/** A seed's top 24 bits as a float from 0 to just under 1: exact, the same on every machine. */
		float Unit(const uint64 Seed)
		{
			return static_cast<float>(static_cast<double>(Seed >> 40) / 16777216.0);
		}
	}

	float UseOf(const FDreamCityLot& Lot, const double Rise)
	{
		const bool bShops = Lot.Use == ShopUse || Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0;
		if (bShops && Rise < ShopFront)
		{
			return Shop;
		}
		return Lot.Use == HomeUse || Lot.Use == ShopUse ? Home : Lot.Use == OfficeUse ? Office : Other;
	}

	float HouseholdRandom(const float BuildingRandom, const double Rise, const FVector& Location)
	{
		// As the header writes it, for a shader to write the same.
		const auto Hash = [](const uint32 Value)
		{
			const uint32 S = Value * 747796405u + 2891336453u;
			const uint32 W = ((S >> ((S >> 28u) + 4u)) ^ S) * 277803737u;
			return (W >> 22u) ^ W;
		};
		const uint32 B = static_cast<uint32>(BuildingRandom * 16777216.0f);
		const uint32 F = static_cast<uint32>(FMath::FloorToDouble(FMath::Max(Rise, 0.0) / HouseholdStorey));
		const uint32 X = static_cast<uint32>(static_cast<int32>(FMath::FloorToDouble(Location.X / HouseholdWidth)));
		const uint32 Y = static_cast<uint32>(static_cast<int32>(FMath::FloorToDouble(Location.Y / HouseholdWidth)));
		uint32 H = Hash(B ^ (F * 2654435769u));
		H = Hash(H ^ (X * 2246822519u));
		H = Hash(H ^ (Y * 3266489917u));
		return static_cast<float>(H >> 8u) / 16777216.0f;
	}

	float HouseholdOf(const FDreamCityLot& Lot, const double Rise, const FVector& Location)
	{
		const FDreamCityId& Building = Lot.Building.IsValid() ? Lot.Building : Lot.Id;
		return HouseholdRandom(Unit(DreamCity::SeedFor(Building.Value, TEXT("night/building"))), Rise, Location);
	}

	FVector3f LightOf(const FDreamCityLot& Lot, const FDreamCityId& Instance, const double Rise, const FVector& Location)
	{
		const FDreamCityId& Building = Lot.Building.IsValid() ? Lot.Building : Lot.Id;
		const float Use = UseOf(Lot, Rise);
		const float Own = Use == Home ? HouseholdOf(Lot, Rise, Location) : Unit(DreamCity::SeedFor(Instance.Value, TEXT("night/window")));
		return FVector3f(Use, Unit(DreamCity::SeedFor(Building.Value, TEXT("night/building"))), Own);
	}
}
