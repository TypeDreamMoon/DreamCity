// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityKeptStreets.h"

#include "DreamCityFills.h"
#include "DreamCityGeometry.h"

namespace DreamCityKeptStreetsPrivate
{
	using namespace DreamCity::Kept;

	/** An end this near another road is on it, cm. */
	constexpr double OnRoad = 10.0;

	/** Nearer a road's own point than this the outline cuts it nowhere: the point lies on the outline, and is the road's, cm. */
	constexpr double Hair = 1.0;

	bool InRing(const TConstArrayView<FVector2D> Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& P = Ring[Index];
			const FVector2D& Q = Ring[Previous];
			if ((P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Whether a point lies in a frame's block: in its outline and in none of its holes. */
	bool InBlock(const FDreamCityFillFrame& Frame, const FVector2D& Point)
	{
		return InRing(Frame.Polygon, Point) && !Frame.Holes.ContainsByPredicate([&Point](const TArray<FVector2D>& Hole) { return InRing(Hole, Point); });
	}

	/** Every ring of a frame's block: its outline, then its holes. */
	TArray<const TArray<FVector2D>*> RingsOf(const FDreamCityFillFrame& Frame)
	{
		TArray<const TArray<FVector2D>*> Rings = { &Frame.Polygon };
		for (const TArray<FVector2D>& Hole : Frame.Holes)
		{
			Rings.Add(&Hole);
		}
		return Rings;
	}

	/** How far a point lies from the block's outline or a hole of it, and the nearest point there. */
	double ToEdge(const FDreamCityFillFrame& Frame, const FVector2D& Point, FVector2D* OutNearest = nullptr)
	{
		double Best = TNumericLimits<double>::Max();
		for (const TArray<FVector2D>* Ring : RingsOf(Frame))
		{
			for (int32 Index = 0, Previous = Ring->Num() - 1; Index < Ring->Num(); Previous = Index++)
			{
				double T = 0;
				const double Distance = DreamCityGeometry::DistanceToSegment(Point, (*Ring)[Previous], (*Ring)[Index], T);
				if (Distance < Best)
				{
					Best = Distance;
					if (OutNearest)
					{
						*OutNearest = FMath::Lerp((*Ring)[Previous], (*Ring)[Index], T);
					}
				}
			}
		}
		return Best;
	}

	/** Where a ray from From along Way first meets the block's outline or a hole, within Reach; false where it does not. */
	bool RayToEdge(const FDreamCityFillFrame& Frame, const FVector2D& From, const FVector2D& Way, const double Reach, FVector2D& OutHit)
	{
		double Best = Reach;
		bool bHit = false;
		for (const TArray<FVector2D>* Ring : RingsOf(Frame))
		{
			for (int32 Index = 0, Previous = Ring->Num() - 1; Index < Ring->Num(); Previous = Index++)
			{
				const FVector2D& C = (*Ring)[Previous];
				const FVector2D S = (*Ring)[Index] - C;
				const double Denominator = Way ^ S;
				if (FMath::Abs(Denominator) < UE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = ((C - From) ^ S) / Denominator;
				const double U = ((C - From) ^ Way) / Denominator;
				if (T > 1.0 && T < Best && U >= 0.0 && U <= 1.0)
				{
					Best = T;
					OutHit = From + Way * T;
					bHit = true;
				}
			}
		}
		return bHit;
	}

	/** A piece of a polyline cut to the block, and whether each of its ends is one of the polyline's own or a cut. */
	struct FPiece
	{
		TArray<FVector2D> Points;
		bool bStartOwn = false;
		bool bEndOwn = false;
		bool bStartHeld = false;
		bool bEndHeld = false;
	};

	/** The parts of a polyline in the block, in order along it, each cut where it crosses the block's outline or a hole more
	 *  than a hair from a point of its own: its own points are taken as they are, to the last bit, so a road kept where its
	 *  block has not moved comes back as it was laid. */
	TArray<FPiece> CutToBlock(const TConstArrayView<FVector2D> Line, const FDreamCityFillFrame& Frame)
	{
		TArray<FPiece> Pieces;
		FPiece Current;
		bool bOpen = false;
		const TArray<const TArray<FVector2D>*> Rings = RingsOf(Frame);
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D& A = Line[Index];
			const FVector2D& B = Line[Index + 1];
			const double Length = FVector2D::Distance(A, B);
			const auto At = [&A, &B](const double T) { return T == 0.0 ? A : T == 1.0 ? B : FMath::Lerp(A, B, T); };
			TArray<double> Cuts = { 0.0, 1.0 };
			for (const TArray<FVector2D>* Ring : Rings)
			{
				for (int32 Edge = 0, Previous = Ring->Num() - 1; Edge < Ring->Num(); Previous = Edge++)
				{
					const FVector2D R = B - A;
					const FVector2D S = (*Ring)[Edge] - (*Ring)[Previous];
					const double Denominator = R ^ S;
					if (FMath::Abs(Denominator) < UE_SMALL_NUMBER)
					{
						continue;
					}
					const double T = (((*Ring)[Previous] - A) ^ S) / Denominator;
					const double U = (((*Ring)[Previous] - A) ^ R) / Denominator;
					if (T * Length > Hair && (1.0 - T) * Length > Hair && U >= 0.0 && U <= 1.0)
					{
						Cuts.Add(T);
					}
				}
			}
			Cuts.Sort();
			for (int32 Cut = 0; Cut + 1 < Cuts.Num(); ++Cut)
			{
				if (Cuts[Cut + 1] - Cuts[Cut] < UE_KINDA_SMALL_NUMBER)
				{
					continue;
				}
				const bool bInside = InBlock(Frame, FMath::Lerp(A, B, (Cuts[Cut] + Cuts[Cut + 1]) * 0.5));
				if (!bInside)
				{
					if (bOpen)
					{
						Current.bEndOwn = false;
						Pieces.Add(MoveTemp(Current));
						Current = FPiece();
						bOpen = false;
					}
					continue;
				}
				if (!bOpen)
				{
					Current.Points.Add(At(Cuts[Cut]));
					Current.bStartOwn = Index == 0 && Cuts[Cut] == 0.0;
					bOpen = true;
				}
				Current.Points.Add(At(Cuts[Cut + 1]));
			}
		}
		if (bOpen)
		{
			Current.bEndOwn = true;
			Pieces.Add(MoveTemp(Current));
		}
		return Pieces;
	}

	double LengthOf(const TConstArrayView<FVector2D> Points)
	{
		double Length = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(Points[Index - 1], Points[Index]);
		}
		return Length;
	}

	FDreamCityDiagnostic Warning(const TCHAR* Code, const FString& Message, const FDreamCityId& Id)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = Message;
		Diagnostic.Ids = { Id };
		return Diagnostic;
	}
}

namespace DreamCity::Kept
{
	bool IsKept(const TConstArrayView<FDreamCityKeptArea> Areas, const int32 Pass, const FDreamCityFillFrame& Frame)
	{
		if (Frame.Polygon.Num() < 3)
		{
			return false;
		}
		const DreamCityGeometry::FPolygon Block = DreamCityGeometry::RingPolygon(Frame.Polygon);
		const double Area = DreamCityGeometry::PolygonArea(Block);
		const FBox2D Bounds(Frame.Polygon);
		TArray<DreamCityGeometry::FPolygon> Kept;
		for (const FDreamCityKeptArea& Each : Areas)
		{
			if (Each.Pass == Pass && Each.Polygon.Num() >= 3 && FBox2D(Each.Polygon).Intersect(Bounds))
			{
				Kept.Add(DreamCityGeometry::RingPolygon(Each.Polygon));
			}
		}
		if (Kept.IsEmpty() || Area <= 0.0)
		{
			return false;
		}
		double Held = 0;
		for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Intersection({ Block }, DreamCityGeometry::Union(Kept)))
		{
			Held += DreamCityGeometry::PolygonArea(Piece);
		}
		return Held >= Area * KeptShare;
	}

	TArray<FDreamCityFillRoad> Adapt(const TConstArrayView<FDreamCityKeptStreet> Streets, const int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityDiagnostic>& OutDiagnostics,
		const TConstArrayView<FDreamCityKeptStreet> Beside)
	{
		using namespace DreamCityKeptStreetsPrivate;
		TArray<FDreamCityFillRoad> Out;
		if (Frame.Polygon.Num() < 3)
		{
			return Out;
		}
		const FBox2D Bounds = FBox2D(Frame.Polygon).ExpandBy(MostReach);
		for (const FDreamCityKeptStreet& Street : Streets)
		{
			if (Street.Pass != Pass || Street.Points.Num() < 2 || !FBox2D(Street.Points).Intersect(Bounds))
			{
				continue;
			}
			TArray<FVector2D> Line = Street.Points;
			if (Street.bClosed)
			{
				Line.Add(Street.Points[0]);
			}
			TArray<FPiece> Pieces = CutToBlock(Line, Frame);
			// One whole loop inside stays a loop.
			if (Street.bClosed && Pieces.Num() == 1 && Pieces[0].bStartOwn && Pieces[0].bEndOwn)
			{
				FDreamCityFillRoad& Road = Out.AddDefaulted_GetRef();
				Road.ParentEdge = Street.Id;
				Road.Class = Street.Class;
				Road.Points = Street.Points;
				Road.bClosed = true;
				Road.Along = Street.Along;
				Road.bDrawn = Street.bDrawn;
				Road.bDrawnNew = Street.bDrawn && Street.bMeetsNear;
				continue;
			}
			int32 Kept = 0;
			// A road drawn new by hand meets the edge wherever its end comes within a road's room of it.
			const double Reach = Street.bMeetsNear ? FMath::Max(Frame.Room, MetWithin) : MostReach;
			for (FPiece& Piece : Pieces)
			{
				// Where a road moved past an end the road met, what lies beyond it is cut off from the rest, in the block beside: no
				// road of that block's, not met back across itself to its edge.
				bool bBeyond = false;
				// Each own end that met the outline when it was kept, met to it again where it no longer does.
				for (const bool bStart : { true, false })
				{
					const bool bOwn = bStart ? Piece.bStartOwn : Piece.bEndOwn;
					if (!bOwn || Street.bClosed || Piece.Points.Num() < 2)
					{
						continue;
					}
					const FVector2D End = bStart ? Piece.Points[0] : Piece.Points.Last();
					const FVector2D Before = bStart ? Piece.Points[1] : Piece.Points.Last(1);
					const double Off = ToEdge(Frame, End);
					// An end drawn on another road of the hand's ends there, however near the edge it lies.
					const auto OnAnother = [&Streets, &Beside, &Street, &End]()
					{
						const auto On = [&Street, &End](const FDreamCityKeptStreet& Other)
						{
							return &Other != &Street && Other.Points.Num() >= 2 && FBox2D(Other.Points).ExpandBy(OnRoad).IsInside(End)
								&& DreamCityGeometry::ClosestOnPolyline(End, Other.Points, Other.bClosed).Distance <= OnRoad;
						};
						return Streets.ContainsByPredicate(On) || Beside.ContainsByPredicate(On);
					};
					const bool bMet = Street.bMeetsNear ? Off <= Reach && (Off <= MetWithin || !OnAnother()) : (bStart ? Street.bStartMet : Street.bEndMet);
					if (!bMet || Off <= MetWithin)
					{
						continue;
					}
					if (bStart ? Street.bStartLocked : Street.bEndLocked)
					{
						(bStart ? Piece.bStartHeld : Piece.bEndHeld) = true;
						OutDiagnostics.Add(Warning(TEXT("DCT5802"), FString::Printf(TEXT("kept road %s's locked end at (%.0f m, %.0f m) no longer meets its block's edge: it is left where it is"),
							*Street.Id.ToString(), End.X / 100.0, End.Y / 100.0), Street.Id));
						continue;
					}
					FVector2D Met;
					const FVector2D Way = (End - Before).GetSafeNormal();
					bool bReached = !Way.IsNearlyZero() && RayToEdge(Frame, End, Way, Street.bMeetsNear ? Reach * 1.5 : Reach, Met);
					if (!bReached && ToEdge(Frame, End, &Met) <= Reach)
					{
						bReached = true;
						if (!Street.bDrawn && FVector2D::DotProduct(Met - End, Way) < 0.0 && !(bStart ? Piece.bEndOwn : Piece.bStartOwn))
						{
							bBeyond = true;
							break;
						}
					}
					if (!bReached)
					{
						OutDiagnostics.Add(Warning(TEXT("DCT5803"), FString::Printf(TEXT("kept road %s's end at (%.0f m, %.0f m) is more than %.0f m from its block's edge: it is left where it is"),
							*Street.Id.ToString(), End.X / 100.0, End.Y / 100.0, Reach / 100.0), Street.Id));
						continue;
					}
					if (bStart)
					{
						Piece.Points.Insert(Met, 0);
					}
					else
					{
						Piece.Points.Add(Met);
					}
				}
				// A piece the block cut off it too short to be a road goes; a whole road, however short, stays, as its fill laid it.
				const bool bWhole = Pieces.Num() == 1 && Piece.bStartOwn && Piece.bEndOwn;
				if (bBeyond || Piece.Points.Num() < 2 || (!bWhole && LengthOf(Piece.Points) < LeastPiece))
				{
					continue;
				}
				FDreamCityFillRoad& Road = Out.AddDefaulted_GetRef();
				if (Street.bDrawn)
				{
					// Drawn across several blocks, a road keeps its identity in the one its first point lies in.
					Road.ParentEdge = Piece.bStartOwn ? Street.Id : FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(Street.Id).Text(TEXT("drawn")).Id(Frame.Face).Int(Kept).Build();
				}
				else
				{
					Road.ParentEdge = Kept == 0 ? Street.Id : FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(Street.Id).Text(TEXT("kept")).Int(Kept).Build();
				}
				Road.Class = Street.Class;
				Road.Points = MoveTemp(Piece.Points);
				Road.Along = Street.Along;
				Road.bStartHeld = Piece.bStartHeld;
				Road.bEndHeld = Piece.bEndHeld;
				Road.bDrawn = Street.bDrawn;
				Road.bDrawnNew = Street.bDrawn && Street.bMeetsNear;
				++Kept;
			}
		}
		return Out;
	}

	void DropAlongside(TArray<FDreamCityFillRoad>& Filled, const TConstArrayView<FDreamCityFillRoad> Kept, const double Within)
	{
		using namespace DreamCityKeptStreetsPrivate;
		if (Kept.IsEmpty())
		{
			return;
		}
		constexpr double Step = 200.0;
		Filled.RemoveAll([&Kept, Within](const FDreamCityFillRoad& Road)
		{
			int32 Samples = 0;
			int32 Near = 0;
			for (int32 Index = 0; Index + 1 < Road.Points.Num(); ++Index)
			{
				const FVector2D& A = Road.Points[Index];
				const FVector2D& B = Road.Points[Index + 1];
				const int32 Count = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / Step));
				for (int32 Sample = 0; Sample < Count; ++Sample)
				{
					const FVector2D Point = FMath::Lerp(A, B, (Sample + 0.5) / Count);
					++Samples;
					for (const FDreamCityFillRoad& Other : Kept)
					{
						if (DreamCityGeometry::ClosestOnPolyline(Point, Other.Points, Other.bClosed).Distance < Within)
						{
							++Near;
							break;
						}
					}
				}
			}
			return Samples > 0 && Near * 3 > Samples;
		});
	}

	FDreamCityKeptStreet Keep(const FDreamCityFillRoad& Road, const int32 Pass, const FDreamCityFillFrame& Frame)
	{
		using namespace DreamCityKeptStreetsPrivate;
		FDreamCityKeptStreet Street;
		Street.Id = Road.ParentEdge;
		Street.Class = Road.Class;
		Street.Points = Road.Points;
		Street.bClosed = Road.bClosed;
		Street.Along = Road.Along;
		Street.Pass = Pass;
		if (!Road.bClosed && Road.Points.Num() >= 2)
		{
			Street.bStartMet = ToEdge(Frame, Road.Points[0]) <= MetWithin;
			Street.bEndMet = ToEdge(Frame, Road.Points.Last()) <= MetWithin;
		}
		return Street;
	}

	TArray<FDreamCityPatch> PatchesIn(const TConstArrayView<FDreamCityKeptArea> Areas, const int32 Pass, const FDreamCityFillFrame& Frame)
	{
		using namespace DreamCityKeptStreetsPrivate;
		TArray<FDreamCityPatch> Out;
		for (const FDreamCityKeptArea& Area : Areas)
		{
			if (Area.Pass != Pass)
			{
				continue;
			}
			for (const FDreamCityKeptPatch& Kept : Area.Patches)
			{
				if (InRing(Frame.Polygon, Kept.Site))
				{
					FDreamCityPatch& Patch = Out.AddDefaulted_GetRef();
					Patch.Id = Kept.Id;
					Patch.Lattice = Kept.Lattice;
					Patch.Site = Kept.Site;
					Patch.Polygon = Kept.Polygon;
					Patch.Seed = Kept.Seed;
				}
			}
		}
		return Out;
	}

	FDreamCityKeptPatch KeepPatch(const FDreamCityPatch& Patch)
	{
		FDreamCityKeptPatch Kept;
		Kept.Id = Patch.Id;
		Kept.Lattice = Patch.Lattice;
		Kept.Site = Patch.Site;
		Kept.Polygon = Patch.Polygon;
		Kept.Seed = Patch.Seed;
		return Kept;
	}

	/** What marks a spline's identity as a small road's a fill laid: "DCSR". */
	constexpr uint32 DrawnMark = 0x44435352;

	// B holds the kind, the pass, and which ends met: kind | pass << 8 | start met << 16 | end met << 17.
	FGuid DrawnGuid(const FDreamCityKeptStreet& Street)
	{
		const uint32 Shape = static_cast<uint32>(Street.Id.Kind) | (static_cast<uint32>(FMath::Clamp(Street.Pass, 0, 255)) << 8)
			| (Street.bStartMet ? 1u << 16 : 0u) | (Street.bEndMet ? 1u << 17 : 0u);
		return FGuid(DrawnMark, Shape, static_cast<uint32>(Street.Id.Value >> 32), static_cast<uint32>(Street.Id.Value & 0xffffffffu));
	}

	bool DrawnFrom(const FGuid& Guid, FDreamCityKeptStreet& OutStreet)
	{
		if (Guid.A != DrawnMark || (Guid.B >> 18) != 0 || (Guid.B & 0xff) != static_cast<uint32>(EDreamCityIdKind::Edge))
		{
			return false;
		}
		OutStreet.Id = FDreamCityId(EDreamCityIdKind::Edge, (static_cast<uint64>(Guid.C) << 32) | Guid.D);
		OutStreet.Pass = static_cast<int32>((Guid.B >> 8) & 0xff);
		OutStreet.bStartMet = (Guid.B & (1u << 16)) != 0;
		OutStreet.bEndMet = (Guid.B & (1u << 17)) != 0;
		return true;
	}

	FDreamCityId DrawnId(const FGuid& Guid)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(FDreamCityIdBuilder(EDreamCityIdKind::Source).Guid(Guid).Build()).Text(TEXT("street")).Build();
	}

	FDreamCityDiagnostic Frozen(const int32 Streets, const int32 Areas)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = TEXT("DCT5214");
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = FString::Printf(TEXT("the city's overrides keep %d small road%s in %d block%s as an older DreamCity kept them: those blocks are frozen, not filled again ")
			TEXT("whatever moves round them, and the tools that kept them are retired -- let them go with Let Kept Small Roads Go on the city actor, and move its roads ")
			TEXT("with edits { } from then on"), Streets, Streets == 1 ? TEXT("") : TEXT("s"), Areas, Areas == 1 ? TEXT("") : TEXT("s"));
		return Diagnostic;
	}

	int32 Replan(TArray<FDreamCityKeptStreet>& Streets, TArray<FDreamCityKeptArea>& Areas, const FBox2D& Box)
	{
		const int32 Before = Streets.Num() + Areas.Num();
		Areas.RemoveAll([&Box](const FDreamCityKeptArea& Area) { return Area.Polygon.Num() >= 3 && FBox2D(Area.Polygon).Intersect(Box); });
		Streets.RemoveAll([&Box](const FDreamCityKeptStreet& Street)
		{
			return !Street.Points.IsEmpty() && !Street.Points.ContainsByPredicate([&Box](const FVector2D& Point) { return !Box.IsInside(Point); });
		});
		return Before - Streets.Num() - Areas.Num();
	}
}
