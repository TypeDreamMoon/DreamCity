// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavMarks.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "AI/NavigationModifier.h"
#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityCollision.h"
#include "DreamCityData.h"
#include "DreamCityLot.h"
#include "DreamCityTraffic.h"
#include "GameFramework/Actor.h"
#include "NavAreas/NavArea_Null.h"

namespace DreamCityNavMarksPrivate
{
	struct FAreas
	{
		TSubclassOf<UNavAreaBase> Road;
		TSubclassOf<UNavAreaBase> Crossing;
		TSubclassOf<UNavAreaBase> Lift;
	};

	FAreas& Areas()
	{
		static FAreas Instance;
		return Instance;
	}

	/** Twice the signed area of A, B, C from above: positive turning left. */
	double Turn(const FVector& A, const FVector& B, const FVector& C)
	{
		return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
	}

	/** Whether Loop, counter-clockwise from above, is convex: no corner turning right, beyond a hair. */
	bool IsConvex(const TArray<FVector>& Loop)
	{
		for (int32 Index = 0; Index < Loop.Num(); ++Index)
		{
			const FVector& A = Loop[(Index + Loop.Num() - 1) % Loop.Num()];
			const FVector& B = Loop[Index];
			const FVector& C = Loop[(Index + 1) % Loop.Num()];
			const double Length = FVector::Dist2D(A, B) * FVector::Dist2D(B, C);
			if (Turn(A, B, C) < -1e-6 * FMath::Max(Length, 1.0))
			{
				return false;
			}
		}
		return true;
	}

	/** Loop without its corners that turn by nothing. */
	void DropStraightCorners(TArray<FVector>& Loop)
	{
		for (int32 Index = 0; Loop.Num() > 3 && Index < Loop.Num();)
		{
			const FVector& A = Loop[(Index + Loop.Num() - 1) % Loop.Num()];
			const FVector& B = Loop[Index];
			const FVector& C = Loop[(Index + 1) % Loop.Num()];
			const double Length = FVector::Dist2D(A, B) * FVector::Dist2D(B, C);
			const bool bStraight = FMath::Abs(Turn(A, B, C)) <= 1e-6 * FMath::Max(Length, 1.0) && FMath::Abs(B.Z - (A.Z + C.Z) * 0.5) < 1.0;
			if (bStraight)
			{
				Loop.RemoveAt(Index);
			}
			else
			{
				++Index;
			}
		}
	}

	double Rise(const TArray<FVector>& Loop)
	{
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (const FVector& Point : Loop)
		{
			Low = FMath::Min(Low, Point.Z);
			High = FMath::Max(High, Point.Z);
		}
		return High - Low;
	}

	FDreamCityNavMark MarkOf(const TArray<FVector>& Loop, const double Under, const double Over)
	{
		FDreamCityNavMark Mark;
		Mark.MinZ = TNumericLimits<double>::Max();
		Mark.MaxZ = TNumericLimits<double>::Lowest();
		for (const FVector& Point : Loop)
		{
			Mark.Points.Add(FVector2D(Point));
			Mark.MinZ = FMath::Min(Mark.MinZ, Point.Z);
			Mark.MaxZ = FMath::Max(Mark.MaxZ, Point.Z);
		}
		Mark.MinZ -= Under;
		Mark.MaxZ += Over;
		return Mark;
	}

	/** Polygon cut to what of it is in Rect (Sutherland-Hodgman, side by side). */
	TArray<FVector2D> ClipToRect(TConstArrayView<FVector2D> Polygon, const FBox2D& Rect)
	{
		TArray<FVector2D> Kept(Polygon.GetData(), Polygon.Num());
		for (int32 Side = 0; Side < 4 && Kept.Num() >= 3; ++Side)
		{
			const auto Inside = [&Rect, Side](const FVector2D& P)
			{
				switch (Side)
				{
				case 0: return P.X >= Rect.Min.X;
				case 1: return P.X <= Rect.Max.X;
				case 2: return P.Y >= Rect.Min.Y;
				default: return P.Y <= Rect.Max.Y;
				}
			};
			const auto Cross = [&Rect, Side](const FVector2D& A, const FVector2D& B)
			{
				const double Line = Side == 0 ? Rect.Min.X : Side == 1 ? Rect.Max.X : Side == 2 ? Rect.Min.Y : Rect.Max.Y;
				const double From = Side < 2 ? A.X : A.Y;
				const double To = Side < 2 ? B.X : B.Y;
				const double T = FMath::IsNearlyEqual(From, To) ? 0.0 : (Line - From) / (To - From);
				return A + (B - A) * T;
			};
			TArray<FVector2D> Next;
			for (int32 Index = 0; Index < Kept.Num(); ++Index)
			{
				const FVector2D& A = Kept[Index];
				const FVector2D& B = Kept[(Index + 1) % Kept.Num()];
				const bool bA = Inside(A);
				const bool bB = Inside(B);
				if (bA)
				{
					Next.Add(A);
				}
				if (bA != bB)
				{
					Next.Add(Cross(A, B));
				}
			}
			Kept = MoveTemp(Next);
		}
		return Kept.Num() >= 3 ? Kept : TArray<FVector2D>();
	}

	/** Polygon as triangles' corners at height Z, for ConvexPieces. */
	void TrianglesOf(const TArray<FVector2D>& Polygon, const double Z, TArray<FVector>& OutCorners)
	{
		TArray<UE::Geometry::FIndex3i> Triangles;
		TArray<UE::Geometry::TVector2<double>> Flat;
		for (const FVector2D& Point : Polygon)
		{
			Flat.Emplace(Point.X, Point.Y);
		}
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				OutCorners.Add(FVector(Polygon[Triangle[Corner]], Z));
			}
		}
	}

	/** The surfaces a way people walk or drive goes over: what keeps open what is closed above a lot round it. */
	bool IsWay(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Ground:
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::Sidewalk:
		case EDreamCitySurfaceKind::Crossing:
		case EDreamCitySurfaceKind::Median:
		case EDreamCitySurfaceKind::Plaza:
		case EDreamCitySurfaceKind::Park:
		case EDreamCitySurfaceKind::Viaduct:
		case EDreamCitySurfaceKind::BusLane:
		case EDreamCitySurfaceKind::BikeLane:
		case EDreamCitySurfaceKind::ColourPaving:
		case EDreamCitySurfaceKind::Tactile:
		case EDreamCitySurfaceKind::Hump:
			return true;
		default:
			return false;
		}
	}

	bool IsRoad(const EDreamCitySurfaceKind Kind)
	{
		return Kind == EDreamCitySurfaceKind::Carriageway || Kind == EDreamCitySurfaceKind::BusLane || Kind == EDreamCitySurfaceKind::BikeLane
			|| Kind == EDreamCitySurfaceKind::ColourPaving;
	}

	/** A railway's track: its bed, which keeps people off it -- its rails on it with it. Rails with no bed under them, a tram
	 *  line's in the road or a railway's flush across an avenue, are walked over as what they lie in: they close nothing,
	 *  or a tram line round a ring road would cut the city in two, inside and out. */
	bool IsTrackbed(const EDreamCitySurfaceKind Kind)
	{
		return Kind == EDreamCitySurfaceKind::Trackbed;
	}

	void AddPieces(TConstArrayView<FVector> Corners, const double Under, const double Over, TArray<FDreamCityNavMark>& Out)
	{
		TArray<TArray<FVector>> Pieces;
		DreamCity::Navigation::ConvexPieces(Corners, Pieces);
		for (const TArray<FVector>& Piece : Pieces)
		{
			Out.Add(MarkOf(Piece, Under, Over));
		}
	}

	void CornersOf(const FDreamCitySurfaceMesh& Surface, TArray<FVector>& Out)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			if (Surface.Positions.IsValidIndex(Surface.Indices[Index]) && Surface.Positions.IsValidIndex(Surface.Indices[Index + 1])
				&& Surface.Positions.IsValidIndex(Surface.Indices[Index + 2]))
			{
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					Out.Add(FVector(Surface.Positions[Surface.Indices[Index + Corner]]));
				}
			}
		}
	}
}

bool FDreamCityCellNavigation::IsEmpty() const
{
	return Num() == 0;
}

int32 FDreamCityCellNavigation::Num() const
{
	int32 Count = Lifts.Num();
	for (const TArray<FDreamCityNavMark>& Each : Marks)
	{
		Count += Each.Num();
	}
	return Count;
}

UDreamCityCellNavComponent::UDreamCityCellNavComponent()
{
	// An element of the navigation of its own, whatever its actor's root.
	bAttachToOwnersRoot = false;
}

void UDreamCityCellNavComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	const TSubclassOf<UNavAreaBase> Area = DreamCity::Navigation::AreaOf(Kind);
	if (!Area)
	{
		return;
	}
	if (Kind == EDreamCityNavMarkKind::Lift)
	{
		TArray<FNavigationLink> Lifts;
		for (const FDreamCityNavLink& Each : Links)
		{
			FNavigationLink& Link = Lifts.Emplace_GetRef(Each.Left, Each.Right);
			Link.Direction = ENavLinkDirection::BothWays;
			Link.SetAreaClass(Area);
		}
		if (!Lifts.IsEmpty())
		{
			Data.Modifiers.Add(FSimpleLinkNavModifier(Lifts, FTransform::Identity));
		}
		return;
	}
	const TSubclassOf<UNavAreaBase> Road = DreamCity::Navigation::AreaOf(EDreamCityNavMarkKind::Road);
	for (const FDreamCityNavMark& Mark : Marks)
	{
		TArray<FVector, TInlineAllocator<16>> Points;
		for (const FVector2D& Point : Mark.Points)
		{
			Points.Add(FVector(Point, Mark.MinZ));
			Points.Add(FVector(Point, Mark.MaxZ));
		}
		FAreaNavModifier Modifier(TConstArrayView<FVector>(Points), ENavigationCoordSystem::Unreal, FTransform::Identity, Area);
		// A crossing is the sidewalks' way over the road, not over a pavement beside it.
		if (Kind == EDreamCityNavMarkKind::Crossing && Road)
		{
			Modifier.SetAreaClassToReplace(Road);
		}
		Data.Modifiers.Add(Modifier);
	}
}

void UDreamCityCellNavComponent::CalcAndCacheBounds() const
{
	Bounds = FBox(ForceInit);
	for (const FDreamCityNavMark& Mark : Marks)
	{
		for (const FVector2D& Point : Mark.Points)
		{
			Bounds += FVector(Point, Mark.MinZ);
			Bounds += FVector(Point, Mark.MaxZ);
		}
	}
	for (const FDreamCityNavLink& Link : Links)
	{
		Bounds += Link.Left;
		Bounds += Link.Right;
	}
	bBoundsInitialized = true;
}

namespace DreamCity::Navigation
{
	void ConvexPieces(const TConstArrayView<FVector> Corners, TArray<TArray<FVector>>& OutPieces)
	{
		using namespace DreamCityNavMarksPrivate;
		// Corners at the same place, to a centimetre, are one corner: what tells two triangles share an edge.
		TArray<FVector> Points;
		TMap<FIntVector, int32> PointAt;
		const auto PointOf = [&Points, &PointAt](const FVector& Corner)
		{
			const FIntVector Key(FMath::RoundToInt(Corner.X), FMath::RoundToInt(Corner.Y), FMath::RoundToInt(Corner.Z));
			if (const int32* Found = PointAt.Find(Key))
			{
				return *Found;
			}
			return PointAt.Add(Key, Points.Add(Corner));
		};
		TArray<TArray<int32>> Pieces;
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			int32 A = PointOf(Corners[Index]);
			int32 B = PointOf(Corners[Index + 1]);
			const int32 C = PointOf(Corners[Index + 2]);
			const double Area = Turn(Points[A], Points[B], Points[C]);
			if (A == B || B == C || A == C || FMath::Abs(Area) < 1.0)
			{
				continue;
			}
			if (Area < 0.0)
			{
				Swap(A, B);
			}
			Pieces.Add({ A, B, C });
		}
		const auto LoopOf = [&Points](const TArray<int32>& Piece)
		{
			TArray<FVector> Loop;
			for (const int32 Point : Piece)
			{
				Loop.Add(Points[Point]);
			}
			return Loop;
		};

		// Neighbours that share an edge merged, the longest edges first, while what they make is convex and rises no more
		// than MostRise; again over what was merged, until nothing more merges.
		for (bool bMerged = true; bMerged;)
		{
			bMerged = false;
			TMap<TPair<int32, int32>, int32> EdgeOf;
			struct FShared { int32 P; int32 Q; int32 A; int32 B; double Length; };
			TArray<FShared> Shared;
			for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
			{
				const TArray<int32>& Loop = Pieces[Piece];
				for (int32 Index = 0; Index < Loop.Num(); ++Index)
				{
					const int32 A = Loop[Index];
					const int32 B = Loop[(Index + 1) % Loop.Num()];
					if (const int32* Other = EdgeOf.Find(TPair<int32, int32>(B, A)))
					{
						Shared.Add({ *Other, Piece, B, A, FVector::Dist2D(Points[A], Points[B]) });
					}
					else
					{
						EdgeOf.Add(TPair<int32, int32>(A, B), Piece);
					}
				}
			}
			Shared.Sort([](const FShared& X, const FShared& Y) { return X.Length > Y.Length; });
			TSet<int32> Touched;
			TSet<int32> Gone;
			for (const FShared& Edge : Shared)
			{
				// Each piece merged once a round: the edges found are of the pieces as they were.
				if (Touched.Contains(Edge.P) || Touched.Contains(Edge.Q))
				{
					continue;
				}
				// P runs A to B, Q runs B to A. What they make: P from B round to A, then Q from after A to before B.
				const TArray<int32>& P = Pieces[Edge.P];
				const TArray<int32>& Q = Pieces[Edge.Q];
				const int32 AtB = P.IndexOfByKey(Edge.B);
				const int32 InQ = Q.IndexOfByKey(Edge.A);
				if (AtB == INDEX_NONE || InQ == INDEX_NONE)
				{
					continue;
				}
				TArray<int32> Made;
				for (int32 Step = 0; Step < P.Num(); ++Step)
				{
					Made.Add(P[(AtB + Step) % P.Num()]);
				}
				for (int32 Step = 1; Step < Q.Num() - 1; ++Step)
				{
					Made.Add(Q[(InQ + Step) % Q.Num()]);
				}
				TArray<FVector> Loop = LoopOf(Made);
				if (!IsConvex(Loop) || Rise(Loop) > MostRise)
				{
					continue;
				}
				Pieces[Edge.P] = MoveTemp(Made);
				Gone.Add(Edge.Q);
				Touched.Add(Edge.P);
				Touched.Add(Edge.Q);
				bMerged = true;
			}
			if (!Gone.IsEmpty())
			{
				TArray<TArray<int32>> Kept;
				for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
				{
					if (!Gone.Contains(Piece))
					{
						Kept.Add(MoveTemp(Pieces[Piece]));
					}
				}
				Pieces = MoveTemp(Kept);
			}
		}
		for (const TArray<int32>& Piece : Pieces)
		{
			TArray<FVector> Loop = LoopOf(Piece);
			DropStraightCorners(Loop);
			OutPieces.Add(MoveTemp(Loop));
		}
	}

	FDreamCityCellNavigation MarksOf(const UDreamCityData& City, const FDreamCityCell& Cell, const FBox2D& Rect,
		const TConstArrayView<FDreamCityLotBody> Bodies, const FTransform& BodiesToWorld)
	{
		using namespace DreamCityNavMarksPrivate;
		FDreamCityCellNavigation Out;

		// Its roads, its railways' tracks.
		TArray<FVector> Roads;
		TArray<FVector> Railways;
		for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
		{
			if (IsRoad(Surface.Kind))
			{
				CornersOf(Surface, Roads);
			}
			else if (IsTrackbed(Surface.Kind))
			{
				CornersOf(Surface, Railways);
			}
		}
		AddPieces(Roads, Reach, Reach, Out.Of(EDreamCityNavMarkKind::Road));
		AddPieces(Railways, Reach, Reach, Out.Of(EDreamCityNavMarkKind::Closed));

		// Its crossings over them, each whole, in the cell its middle is in: its walkway's line from one sidewalk to the
		// other, as wide as it is, a mark each straight piece of it -- not its painted bars, between which the road would
		// stay and the crossing be cut into a row of slivers.
		for (const FDreamCityWalkway& Walkway : City.Traffic.Walkways)
		{
			if (Walkway.Kind != EDreamCityWalkwayKind::Crossing || Walkway.Points.Num() < 2 || Walkway.Width <= 0.0f)
			{
				continue;
			}
			const FVector Middle = (Walkway.Points[0] + Walkway.Points.Last()) * 0.5;
			if (Middle.X < Rect.Min.X || Middle.X >= Rect.Max.X || Middle.Y < Rect.Min.Y || Middle.Y >= Rect.Max.Y)
			{
				continue;
			}
			for (int32 Index = 0; Index + 1 < Walkway.Points.Num(); ++Index)
			{
				const FVector& A = Walkway.Points[Index];
				const FVector& B = Walkway.Points[Index + 1];
				const FVector2D Along = FVector2D(B - A).GetSafeNormal();
				if (Along.IsNearlyZero())
				{
					continue;
				}
				const FVector2D Side = FVector2D(-Along.Y, Along.X) * (Walkway.Width * 0.5);
				FDreamCityNavMark& Mark = Out.Of(EDreamCityNavMarkKind::Crossing).AddDefaulted_GetRef();
				Mark.Points = { FVector2D(A) - Side, FVector2D(B) - Side, FVector2D(B) + Side, FVector2D(A) + Side };
				Mark.MinZ = FMath::Min(A.Z, B.Z) - Reach;
				Mark.MaxZ = FMath::Max(A.Z, B.Z) + Reach;
			}
		}

		// Each lot with bodies here closed over its ground floor to over its top, but round a way that goes over it.
		TMap<FDreamCityId, double> TopOf;
		for (const FDreamCityLotBody& Body : Bodies)
		{
			const FBox Box = Body.Shapes.CalcAABB(BodiesToWorld);
			if (Box.IsValid)
			{
				double& Top = TopOf.FindOrAdd(Body.Table.Lot, TNumericLimits<double>::Lowest());
				Top = FMath::Max(Top, Box.Max.Z);
			}
		}
		if (!TopOf.IsEmpty())
		{
			TArray<FVector> Ways;
			for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
			{
				if (IsWay(Surface.Kind))
				{
					CornersOf(Surface, Ways);
				}
			}
			for (const FDreamCityLot& Lot : City.Lots)
			{
				const double* Top = TopOf.Find(Lot.Id);
				if (!Top)
				{
					continue;
				}
				const TArray<FVector2D> Part = ClipToRect(Lot.Polygon, Rect);
				const double From = Lot.BaseZ + GroundFloor;
				const double To = *Top + ClosedOverTop;
				if (Part.Num() < 3 || To <= From)
				{
					continue;
				}
				// What is kept open: round each way over the part, above its ground floor and below its top.
				FBox2D Over(Part);
				TArray<TPair<double, double>> Open;
				for (int32 Index = 0; Index + 2 < Ways.Num(); Index += 3)
				{
					const FBox2D Triangle(TArray<FVector2D>{ FVector2D(Ways[Index]), FVector2D(Ways[Index + 1]), FVector2D(Ways[Index + 2]) });
					const double Z = (Ways[Index].Z + Ways[Index + 1].Z + Ways[Index + 2].Z) / 3.0;
					if (Z > From && Z < To && Triangle.Intersect(Over))
					{
						Open.Add(TPair<double, double>(Z - UnderWay, Z + OverWay));
					}
				}
				Open.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
				TArray<TPair<double, double>> Closed;
				double Below = From;
				for (const TPair<double, double>& Gap : Open)
				{
					if (Gap.Key > Below)
					{
						Closed.Add(TPair<double, double>(Below, Gap.Key));
					}
					Below = FMath::Max(Below, Gap.Value);
				}
				if (To > Below)
				{
					Closed.Add(TPair<double, double>(Below, To));
				}
				TArray<FVector> Corners;
				TrianglesOf(Part, 0.0, Corners);
				TArray<TArray<FVector>> Pieces;
				ConvexPieces(Corners, Pieces);
				for (const TPair<double, double>& Span : Closed)
				{
					if (Span.Value - Span.Key < 50.0)
					{
						continue;
					}
					for (const TArray<FVector>& Piece : Pieces)
					{
						FDreamCityNavMark Mark = MarkOf(Piece, 0.0, 0.0);
						Mark.MinZ = Span.Key;
						Mark.MaxZ = Span.Value;
						Out.Of(EDreamCityNavMarkKind::Closed).Add(MoveTemp(Mark));
					}
				}
			}
		}

		// Its lifts: a link from one end of each to the other, in the cell its middle is in.
		for (const FDreamCityWalkway& Walkway : City.Traffic.Walkways)
		{
			if (Walkway.Kind != EDreamCityWalkwayKind::Lift || Walkway.Points.Num() < 2)
			{
				continue;
			}
			const FVector Middle = (Walkway.Points[0] + Walkway.Points.Last()) * 0.5;
			if (Middle.X >= Rect.Min.X && Middle.X < Rect.Max.X && Middle.Y >= Rect.Min.Y && Middle.Y < Rect.Max.Y)
			{
				Out.Lifts.Add({ Walkway.Points[0], Walkway.Points.Last() });
			}
		}
		return Out;
	}

	bool HasMarks(const TConstArrayView<TObjectPtr<UDreamCityCellNavComponent>> Components, const FDreamCityCellNavigation& Navigation)
	{
		int32 Kinds = 0;
		for (uint8 Kind = 0; Kind < 4; ++Kind)
		{
			const EDreamCityNavMarkKind Each = static_cast<EDreamCityNavMarkKind>(Kind);
			const bool bLift = Each == EDreamCityNavMarkKind::Lift;
			if (bLift ? Navigation.Lifts.IsEmpty() : Navigation.Of(Each).IsEmpty())
			{
				continue;
			}
			++Kinds;
			const TObjectPtr<UDreamCityCellNavComponent>* Found = Components.FindByPredicate([Each](const TObjectPtr<UDreamCityCellNavComponent>& Component)
			{
				return Component && Component->Kind == Each;
			});
			if (!Found || (bLift ? (*Found)->Links != Navigation.Lifts : (*Found)->Marks != Navigation.Of(Each)))
			{
				return false;
			}
		}
		return Kinds == Components.Num();
	}

	void SetMarks(AActor& Owner, USceneComponent* Parent, TArray<TObjectPtr<UDreamCityCellNavComponent>>& Components, const FDreamCityCellNavigation& Navigation)
	{
		if (HasMarks(Components, Navigation))
		{
			return;
		}
		for (const TObjectPtr<UDreamCityCellNavComponent>& Old : Components)
		{
			if (Old)
			{
				Old->DestroyComponent();
			}
		}
		Components.Reset();
		for (uint8 Kind = 0; Kind < 4; ++Kind)
		{
			const EDreamCityNavMarkKind Each = static_cast<EDreamCityNavMarkKind>(Kind);
			const bool bLift = Each == EDreamCityNavMarkKind::Lift;
			if (bLift ? Navigation.Lifts.IsEmpty() : Navigation.Of(Each).IsEmpty())
			{
				continue;
			}
			const FString Name = FString::Printf(TEXT("Navigation%s"), *StaticEnum<EDreamCityNavMarkKind>()->GetNameStringByValue(Kind));
			UDreamCityCellNavComponent* Component = NewObject<UDreamCityCellNavComponent>(&Owner,
				MakeUniqueObjectName(&Owner, UDreamCityCellNavComponent::StaticClass(), FName(*Name)), RF_Transactional);
			Component->Kind = Each;
			if (bLift)
			{
				Component->Links = Navigation.Lifts;
			}
			else
			{
				Component->Marks = Navigation.Of(Each);
			}
			Owner.AddInstanceComponent(Component);
			Component->RegisterComponent();
			Components.Add(Component);
		}
	}

	void SetAreas(const TSubclassOf<UNavAreaBase> Road, const TSubclassOf<UNavAreaBase> Crossing, const TSubclassOf<UNavAreaBase> Lift)
	{
		DreamCityNavMarksPrivate::FAreas& Areas = DreamCityNavMarksPrivate::Areas();
		Areas.Road = Road;
		Areas.Crossing = Crossing;
		Areas.Lift = Lift;
	}

	TSubclassOf<UNavAreaBase> AreaOf(const EDreamCityNavMarkKind Kind)
	{
		const DreamCityNavMarksPrivate::FAreas& Areas = DreamCityNavMarksPrivate::Areas();
		switch (Kind)
		{
		case EDreamCityNavMarkKind::Road: return Areas.Road;
		case EDreamCityNavMarkKind::Crossing: return Areas.Crossing;
		case EDreamCityNavMarkKind::Lift: return Areas.Lift;
		default: return UNavArea_Null::StaticClass();
		}
	}
}
