// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotTidy.h"

#include "DreamCityFootprint.h"
#include "DreamCityGeometry.h"
#include "DreamCityLotMesh.h"

namespace DreamCityLotTidy
{
	namespace
	{
		/** Lots sharing less boundary than this touch at a corner, they do not border each other, cm. */
		constexpr double LeastShared = 50.0;

		/** The edge a trimmed tip ends in is about this wide, cm. */
		constexpr double TipWidth = 200.0;

		/** A lot takes a tip cut off another only if it stays at least this share of its convex hull (as a scrap). */
		constexpr double TipHullShare = 0.85;

		/** A notch a lot taking a tip may not gain, where the rules name no notch size, cm. */
		constexpr double TipNotch = 200.0;

		/** A run of corners folded away is this many at most: steps and notches are small things. */
		constexpr int32 MaxRun = 8;

		/** A straight edge laid in place of a run keeps this far from every other edge, cm. */
		constexpr double Clearance = 0.5;

		/** A bay or a bulge no wider than the notch size is folded away when it covers no more than this many notch sizes
		 *  squared. */
		constexpr double BayAreaInNotches = 6.0;

		/** A corner of a lot that turns less than this, degrees, is hardly a corner: a short wall between two that turn more,
		 *  into the lot at one, is a notch's. */
		constexpr double NotchTurn = 5.0;

		/** Whether two segments cross each other, at a point that is an end of neither. */
		bool Crosses(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
		{
			const double ABC = FVector2D::CrossProduct(B - A, C - A);
			const double ABD = FVector2D::CrossProduct(B - A, D - A);
			const double CDA = FVector2D::CrossProduct(D - C, A - C);
			const double CDB = FVector2D::CrossProduct(D - C, B - C);
			return ABC * ABD < 0 && CDA * CDB < 0;
		}

		double SegmentDistance(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
		{
			if (Crosses(A, B, C, D))
			{
				return 0.0;
			}
			double T = 0;
			return FMath::Min(FMath::Min(DreamCityGeometry::DistanceToSegment(A, C, D, T), DreamCityGeometry::DistanceToSegment(B, C, D, T)),
				FMath::Min(DreamCityGeometry::DistanceToSegment(C, A, B, T), DreamCityGeometry::DistanceToSegment(D, A, B, T)));
		}

		/** The interior angle at a corner of a counter-clockwise ring, degrees: 180 or more where it is straight or reflex. */
		double CornerAngle(const TArray<FVector2D>& Ring, const int32 Index)
		{
			const int32 Count = Ring.Num();
			const FVector2D In = Ring[Index] - Ring[(Index + Count - 1) % Count];
			const FVector2D Out = Ring[(Index + 1) % Count] - Ring[Index];
			if (In.Size() < MatchTolerance || Out.Size() < MatchTolerance)
			{
				return 180.0;
			}
			return 180.0 - FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
		}

		/** The lot a region is, or INDEX_NONE for land no lot holds. */
		int32 LotOf(const FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const int32 Region)
		{
			if (!Mesh.IsLive(Region))
			{
				return INDEX_NONE;
			}
			const int32 Owner = Mesh.Regions[Region].Owner;
			return Lots.IsValidIndex(Owner) ? Owner : INDEX_NONE;
		}

		/** The region of a lot whose ring runs from corner From to corner To, or INDEX_NONE where that is land of no lot. */
		int32 LotRegionAlong(const FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const int32 From, const int32 To)
		{
			const int32 Region = Mesh.RegionAlong(From, To);
			return LotOf(Mesh, Lots, Region) != INDEX_NONE ? Region : INDEX_NONE;
		}

		// ---------------------------------------------------------------------------------------------------------
		// The mesh as straightening boundaries reads it: where a boundary ends, and every edge once.

		struct FView
		{
			TArray<TArray<int32>> Around;

			/** The lots' regions at each corner. */
			TArray<TArray<int32>> Holders;

			/** Corners where a boundary ends: more than two edges meet, or the edges are no ordinary boundary, or a lot that
			 *  is left as it is holds the corner. */
			TArray<bool> Pinned;

			/** Every edge once, from the smaller corner to the larger. */
			TArray<TPair<int32, int32>> Segments;

			void Build(const FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FAlongStreet AlongStreet)
			{
				const int32 Count = Mesh.Points.Num();
				Around.SetNum(Count);
				Holders.SetNum(Count);
				TSet<uint64> Seen;
				for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
				{
					if (!Mesh.IsLive(Region))
					{
						continue;
					}
					const bool bLot = LotOf(Mesh, Lots, Region) != INDEX_NONE;
					const TArray<int32>& Ring = Mesh.Regions[Region].Ring;
					for (int32 Index = 0; Index < Ring.Num(); ++Index)
					{
						const int32 From = Ring[Index];
						const int32 To = Ring[(Index + 1) % Ring.Num()];
						Around[From].AddUnique(To);
						Around[To].AddUnique(From);
						if (bLot)
						{
							Holders[From].AddUnique(Region);
						}
						const int32 Low = FMath::Min(From, To);
						const int32 High = FMath::Max(From, To);
						bool bAgain = false;
						Seen.Add((static_cast<uint64>(static_cast<uint32>(Low)) << 32) | static_cast<uint32>(High), &bAgain);
						if (!bAgain)
						{
							Segments.Emplace(Low, High);
						}
					}
				}
				Pinned.Init(false, Count);
				for (int32 Corner = 0; Corner < Count; ++Corner)
				{
					const TArray<int32>& Ends = Around[Corner];
					if (Ends.IsEmpty())
					{
						continue;
					}
					bool bPin = Ends.Num() != 2 || Holders[Corner].Num() > 2;
					for (int32 Index = 0; !bPin && Index < Holders[Corner].Num(); ++Index)
					{
						bPin = Lots[Mesh.Regions[Holders[Corner][Index]].Owner].bFrozen;
					}
					if (!bPin)
					{
						const int32 A = Ends[0];
						const int32 B = Ends[1];
						const bool AV = LotRegionAlong(Mesh, Lots, A, Corner) != INDEX_NONE;
						const bool VA = LotRegionAlong(Mesh, Lots, Corner, A) != INDEX_NONE;
						const bool VB = LotRegionAlong(Mesh, Lots, Corner, B) != INDEX_NONE;
						const bool BV = LotRegionAlong(Mesh, Lots, B, Corner) != INDEX_NONE;
						const bool bShared = AV && VA && VB && BV;
						const bool bAlone = (AV && VB && !VA && !BV) || (BV && VA && !AV && !VB);
						// A boundary with no lot across is only an ordinary one where no street runs along it.
						bPin = !(bShared || bAlone)
							|| (bAlone && (AlongStreet(Mesh.Points[A], Mesh.Points[Corner]) || AlongStreet(Mesh.Points[Corner], Mesh.Points[B])));
					}
					Pinned[Corner] = bPin;
				}
			}
		};

		/** A run of a lot's boundary from one pinned corner to the next, in the lot's order, with nothing between but
		 *  corners that only it and what lies across share. */
		struct FChain
		{
			int32 Lot = INDEX_NONE;
			int32 Other = INDEX_NONE;
			TArray<int32> Corners;
		};

		TArray<FChain> ChainsOf(const FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FView& View)
		{
			TArray<FChain> Chains;
			for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
			{
				if (LotOf(Mesh, Lots, Region) == INDEX_NONE)
				{
					continue;
				}
				const TArray<int32>& Ring = Mesh.Regions[Region].Ring;
				const int32 Count = Ring.Num();
				TArray<int32> Ends;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					if (View.Pinned[Ring[Index]])
					{
						Ends.Add(Index);
					}
				}
				if (Ends.IsEmpty())
				{
					// Nothing holds the lot's boundary: it is one chain, from its first corner round to it again.
					Ends.Add(0);
				}
				for (int32 End = 0; End < Ends.Num(); ++End)
				{
					const int32 From = Ends[End];
					const int32 To = Ends[(End + 1) % Ends.Num()];
					FChain Chain;
					Chain.Lot = Region;
					int32 Index = From;
					Chain.Corners.Add(Ring[Index]);
					do
					{
						Index = (Index + 1) % Count;
						Chain.Corners.Add(Ring[Index]);
					} while (Index != To);
					if (Chain.Corners.Num() < 3)
					{
						continue;
					}
					Chain.Other = LotRegionAlong(Mesh, Lots, Chain.Corners[1], Chain.Corners[0]);
					// A boundary two lots share is looked at once, from the lot that comes first.
					if (Chain.Other == INDEX_NONE || Chain.Other > Region)
					{
						Chains.Add(MoveTemp(Chain));
					}
				}
			}
			return Chains;
		}

		/** A run of corners of a chain that a straight edge between its ends may take the place of. */
		struct FRun
		{
			int32 Chain = INDEX_NONE;
			int32 From = 0;
			int32 To = 0;
			double Area = 0;
		};

		/** Whether a straight edge from the chain's corner From to its corner To touches nothing: no other edge, no
		 *  corner inside what it closes off with the chain. */
		bool IsClear(const FDreamCityLotMesh& Mesh, const FView& View, const FChain& Chain, const int32 From, const int32 To)
		{
			const int32 Start = Chain.Corners[From];
			const int32 End = Chain.Corners[To];
			const FVector2D& P = Mesh.Points[Start];
			const FVector2D& Q = Mesh.Points[End];
			const int32 FirstInside = Chain.Corners[From + 1];
			const int32 LastInside = Chain.Corners[To - 1];
			double T = 0;
			for (const TPair<int32, int32>& Segment : View.Segments)
			{
				const int32 U = Segment.Key;
				const int32 V = Segment.Value;
				if ((U == Start && V == FirstInside) || (V == Start && U == FirstInside) || (U == End && V == LastInside) || (V == End && U == LastInside))
				{
					continue;
				}
				const bool bUEnd = U == Start || U == End;
				const bool bVEnd = V == Start || V == End;
				if (bUEnd && bVEnd)
				{
					return false;
				}
				if (bUEnd || bVEnd)
				{
					// Joined to the chord at one end: it must not run along it.
					if (DreamCityGeometry::DistanceToSegment(Mesh.Points[bUEnd ? V : U], P, Q, T) < Clearance)
					{
						return false;
					}
					continue;
				}
				if (SegmentDistance(P, Q, Mesh.Points[U], Mesh.Points[V]) < Clearance)
				{
					return false;
				}
			}
			TArray<FVector2D> Loop;
			FBox2D Box(ForceInit);
			for (int32 Index = From; Index <= To; ++Index)
			{
				Loop.Add(Mesh.Points[Chain.Corners[Index]]);
				Box += Loop.Last();
			}
			for (int32 Corner = 0; Corner < Mesh.Points.Num(); ++Corner)
			{
				if (!View.Around[Corner].IsEmpty() && Box.IsInside(Mesh.Points[Corner]) && !Chain.Corners.Contains(Corner)
					&& DreamCityGeometry::PointInRing(Mesh.Points[Corner], Loop))
				{
					return false;
				}
			}
			return true;
		}

		/** The mesh of lots given as rings, region I lot I. */
		FDreamCityLotMesh MeshOf(const TArray<FLot>& Lots)
		{
			TArray<TArray<FVector2D>> Rings;
			TArray<int32> Owners;
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				Rings.Add(Lots[Index].bGone ? TArray<FVector2D>() : Lots[Index].Ring);
				Owners.Add(Index);
			}
			return FDreamCityLotMesh::Build(Rings, Owners, nullptr, MatchTolerance);
		}

		/** A lot corner this close to the line through its neighbours is no corner, cm: as cut lots are cleaned. */
		constexpr double StraightDeviation = 0.05;

		/** Each lot's ring as the mesh has it now, cleaned as cut lots are, or gone. */
		void ReadBack(FDreamCityLotMesh& Mesh, TArray<FLot>& Lots)
		{
			Mesh.Clean(MatchTolerance, StraightDeviation);
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				const int32 Region = Mesh.RegionOf(Index);
				Lots[Index].bGone = Region == INDEX_NONE;
				Lots[Index].Ring = Mesh.RingOf(Region);
			}
		}
	}

	bool JoinSlivers(FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FRules& Rules)
	{
		if (Rules.MinWidth <= 0)
		{
			return false;
		}
		TMap<int32, double> Widths;
		const auto WidthOf = [&Mesh, &Widths](const int32 Region)
		{
			if (const double* Known = Widths.Find(Region))
			{
				return *Known;
			}
			return Widths.Add(Region, DreamCity::FootprintWidth(Mesh.RingOf(Region)));
		};
		const auto IsLot = [&Mesh, &Lots](const int32 Region)
		{
			const int32 Lot = LotOf(Mesh, Lots, Region);
			return Lot != INDEX_NONE && !Lots[Lot].bFrozen;
		};

		bool bChanged = false;
		for (int32 Guard = 0; Guard < 4 * Mesh.Regions.Num() + 8; ++Guard)
		{
			// The thinnest first, and of equally thin lots the one with the smaller identity.
			int32 Thin = INDEX_NONE;
			for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
			{
				if (!IsLot(Region) || WidthOf(Region) >= Rules.MinWidth)
				{
					continue;
				}
				if (Thin == INDEX_NONE)
				{
					Thin = Region;
					continue;
				}
				const int64 Mine = FMath::RoundToInt64(WidthOf(Region));
				const int64 Theirs = FMath::RoundToInt64(WidthOf(Thin));
				if (Mine != Theirs ? Mine < Theirs : Lots[Mesh.Regions[Region].Owner].Id < Lots[Mesh.Regions[Thin].Owner].Id)
				{
					Thin = Region;
				}
			}
			if (Thin == INDEX_NONE)
			{
				break;
			}

			// The lot it joins: one that, together with it, is wide enough; of those one on its own street, then the one
			// it shares the most boundary with.
			const FLot& ThinLot = Lots[Mesh.Regions[Thin].Owner];
			int32 Best = INDEX_NONE;
			bool bBestSame = false;
			double BestShared = 0;
			for (const TPair<int32, double>& Across : Mesh.Neighbours(Thin))
			{
				const int32 Other = Across.Key;
				const double Shared = Across.Value;
				if (!IsLot(Other) || Shared < LeastShared)
				{
					continue;
				}
				TArray<int32> Joined;
				if (!Mesh.JoinedRing(Other, Thin, Joined))
				{
					continue;
				}
				TArray<FVector2D> Ring;
				for (const int32 Corner : Joined)
				{
					Ring.Add(Mesh.Points[Corner]);
				}
				if (DreamCity::FootprintWidth(Ring) < Rules.MinWidth)
				{
					continue;
				}
				const FLot& OtherLot = Lots[Mesh.Regions[Other].Owner];
				const bool bSame = ThinLot.Street != INDEX_NONE && OtherLot.Street == ThinLot.Street;
				bool bBetter = Best == INDEX_NONE;
				if (!bBetter)
				{
					if (bSame != bBestSame)
					{
						bBetter = bSame;
					}
					else if (FMath::Abs(Shared - BestShared) > 1.0)
					{
						bBetter = Shared > BestShared;
					}
					else
					{
						bBetter = OtherLot.Id < Lots[Mesh.Regions[Best].Owner].Id;
					}
				}
				if (bBetter)
				{
					Best = Other;
					bBestSame = bSame;
					BestShared = Shared;
				}
			}
			if (Best != INDEX_NONE && Mesh.Join(Best, Thin))
			{
				Widths.Remove(Best);
			}
			else
			{
				// Given up to open ground.
				Mesh.Regions[Thin].Owner = INDEX_NONE;
			}
			Widths.Remove(Thin);
			bChanged = true;
		}
		return bChanged;
	}

	bool Regularise(FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FRules& Rules, const FAlongStreet AlongStreet)
	{
		if (Rules.Notch <= 0)
		{
			return false;
		}
		const double Shallow = Rules.Notch;
		const double BayArea = BayAreaInNotches * Rules.Notch * Rules.Notch;
		TMap<int32, double> Widths;
		const auto WidthOf = [&Mesh, &Widths](const int32 Region)
		{
			if (const double* Known = Widths.Find(Region))
			{
				return *Known;
			}
			return Widths.Add(Region, DreamCity::FootprintWidth(Mesh.RingOf(Region)));
		};

		bool bChanged = false;
		for (int32 Round = 0; Round < 512; ++Round)
		{
			FView View;
			View.Build(Mesh, Lots, AlongStreet);
			const TArray<FChain> Chains = ChainsOf(Mesh, Lots, View);

			TArray<FRun> Runs;
			for (int32 Index = 0; Index < Chains.Num(); ++Index)
			{
				const FChain& Chain = Chains[Index];
				const int32 Last = Chain.Corners.Num() - 1;
				for (int32 From = 0; From + 2 <= Last; ++From)
				{
					for (int32 To = From + 2; To <= Last && To <= From + MaxRun; ++To)
					{
						if (Chain.Corners[From] == Chain.Corners[To])
						{
							continue;
						}
						const FVector2D& P = Mesh.Points[Chain.Corners[From]];
						const FVector2D& Q = Mesh.Points[Chain.Corners[To]];
						const double Chord = FVector2D::Distance(P, Q);
						if (Chord < MatchTolerance)
						{
							continue;
						}
						double Deviation = 0;
						double Twice = 0;
						for (int32 Step = From; Step <= To; ++Step)
						{
							const FVector2D& A = Mesh.Points[Chain.Corners[Step]];
							const FVector2D& B = Mesh.Points[Chain.Corners[Step == To ? From : Step + 1]];
							Twice += FVector2D::CrossProduct(A - P, B - P);
							if (Step > From && Step < To)
							{
								double T = 0;
								Deviation = FMath::Max(Deviation, DreamCityGeometry::DistanceToSegment(A, P, Q, T));
							}
						}
						const double Area = FMath::Abs(Twice) * 0.5;
						// A run already straight to within a centimetre has nothing to fold.
						if (Deviation < MatchTolerance)
						{
							continue;
						}
						if (Deviation > Shallow && !(Chord <= Rules.Notch && Area <= BayArea))
						{
							continue;
						}
						// Which lot gives land up: the lot the chain bulges out of. A boundary with no lot across may only
						// give land up, never take it.
						const int32 Giving = Twice > 0 ? Chain.Lot : Chain.Other;
						if (Giving == INDEX_NONE)
						{
							continue;
						}
						const int32 Removed = To - From - 1;
						if (Mesh.Regions[Chain.Lot].Ring.Num() - Removed < 3 || (Chain.Other != INDEX_NONE && Mesh.Regions[Chain.Other].Ring.Num() - Removed < 3))
						{
							continue;
						}
						// A lot just wide enough does not give up land that would make it thin. One less wide than MinWidth and the
						// fold's depth gives land up only to fold away a notch of its own -- a wall shorter than the notch size that
						// turns at both ends, into the lot at one -- and only where it is still MinWidth wide as the fold leaves it:
						// the notch is as often at its wide end, or beside its narrowest, as across it. A square corner it keeps.
						if (Rules.MinWidth > 0 && WidthOf(Giving) < Rules.MinWidth + Deviation)
						{
							const auto IsFolded = [&Chain, From, To](const int32 Corner)
							{
								for (int32 Step = From + 1; Step < To; ++Step)
								{
									if (Chain.Corners[Step] == Corner)
									{
										return true;
									}
								}
								return false;
							};
							// Whether the fold takes away a notch of the lot's.
							const auto FoldsNotchOf = [&Mesh, &Rules, &IsFolded](const int32 Region)
							{
								const TArray<int32>& Ids = Mesh.Regions[Region].Ring;
								TArray<FVector2D> Ring;
								for (const int32 Corner : Ids)
								{
									Ring.Add(Mesh.Points[Corner]);
								}
								for (int32 At = 0; At < Ids.Num(); ++At)
								{
									const int32 Next = (At + 1) % Ids.Num();
									const double TurnAt = 180.0 - CornerAngle(Ring, At);
									const double TurnNext = 180.0 - CornerAngle(Ring, Next);
									if ((IsFolded(Ids[At]) || IsFolded(Ids[Next])) && FVector2D::Distance(Ring[At], Ring[Next]) < Rules.Notch
										&& FMath::Abs(TurnAt) >= NotchTurn && FMath::Abs(TurnNext) >= NotchTurn && (TurnAt < 0 || TurnNext < 0))
									{
										return true;
									}
								}
								return false;
							};
							TArray<FVector2D> Left;
							for (const int32 Corner : Mesh.Regions[Giving].Ring)
							{
								if (!IsFolded(Corner))
								{
									Left.Add(Mesh.Points[Corner]);
								}
							}
							if (!FoldsNotchOf(Giving) || DreamCity::FootprintWidth(Left) < Rules.MinWidth)
							{
								continue;
							}
						}
						FRun& Run = Runs.AddDefaulted_GetRef();
						Run.Chain = Index;
						Run.From = From;
						Run.To = To;
						Run.Area = Area;
					}
				}
			}
			// The smallest first; where equally small, the first in the order the lots and their corners come.
			Runs.StableSort([](const FRun& A, const FRun& B) { return A.Area < B.Area; });

			bool bFolded = false;
			for (const FRun& Run : Runs)
			{
				const FChain& Chain = Chains[Run.Chain];
				if (!IsClear(Mesh, View, Chain, Run.From, Run.To))
				{
					continue;
				}
				TSet<int32> Gone;
				for (int32 Step = Run.From + 1; Step < Run.To; ++Step)
				{
					Gone.Add(Chain.Corners[Step]);
				}
				// For whatever lies on either side of the run, at once.
				Mesh.RemoveCorners(Gone);
				Widths.Remove(Chain.Lot);
				Widths.Remove(Chain.Other);
				bFolded = true;
				break;
			}
			if (!bFolded)
			{
				break;
			}
			bChanged = true;
		}
		return bChanged;
	}

	/** The area of the convex hull round a ring. */
	double HullArea(TArray<FVector2D> Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		TArray<FVector2D> Hull;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Start = Hull.Num();
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& Point = Points[Pass == 0 ? Index : Points.Num() - 1 - Index];
				while (Hull.Num() >= Start + 2 && FVector2D::CrossProduct(Hull.Last() - Hull.Last(1), Point - Hull.Last(1)) <= 0.0)
				{
					Hull.Pop(EAllowShrinking::No);
				}
				Hull.Add(Point);
			}
			Hull.Pop(EAllowShrinking::No);
		}
		return FMath::Abs(DreamCityGeometry::SignedArea(Hull));
	}

	/** How many notches or steps a counter-clockwise ring has: an edge shorter than Size between corners that really turn,
	 *  one of them reflex. */
	int32 NotchesOf(const TArray<FVector2D>& Ring, const double Size)
	{
		return NotchEdgesOf(Ring, Size).Num();
	}

	TArray<int32> NotchEdgesOf(const TArray<FVector2D>& Ring, const double Size)
	{
		TArray<int32> Notches;
		for (int32 At = 0; At < Ring.Num(); ++At)
		{
			const int32 Next = (At + 1) % Ring.Num();
			if (FVector2D::Distance(Ring[At], Ring[Next]) >= Size)
			{
				continue;
			}
			const double TurnAt = 180.0 - CornerAngle(Ring, At);
			const double TurnNext = 180.0 - CornerAngle(Ring, Next);
			if (FMath::Abs(TurnAt) >= NotchTurn && FMath::Abs(TurnNext) >= NotchTurn && (TurnAt < 0 || TurnNext < 0))
			{
				Notches.Add(At);
			}
		}
		return Notches;
	}

	/**
	 * What a spike cut off a lot whole, at Cut, becomes. Open ground where it lies along a street or open ground; but one that runs in
	 * between other lots, whatever lies across its edges a lot and the street reached at its point alone, is the land between
	 * them: it joins the one sharing the most of it -- half a metre at least -- as a scrap joins a lot (the block cutter's
	 * leftovers), where that lot keeps a shape a building fits: no less of its convex hull than a scrap's lot keeps, no corner
	 * sharper than Rules.MinCorner and no notch it did not have. Else it stays open ground. Not back into the lot it came off.
	 */
	void GiveTipAway(FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FRules& Rules, const int32 Region, const int32 Cut)
	{
		const TArray<FVector2D> Ring = Mesh.RingOf(Cut);
		double Perimeter = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Perimeter += FVector2D::Distance(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		double AlongLots = 0.0;
		int32 Best = INDEX_NONE;
		double BestShared = LeastShared;
		for (const TPair<int32, double>& Across : Mesh.Neighbours(Cut))
		{
			const int32 Lot = LotOf(Mesh, Lots, Across.Key);
			if (Lot == INDEX_NONE)
			{
				continue;
			}
			AlongLots += Across.Value;
			if (Across.Key != Region && !Lots[Lot].bFrozen && Across.Value > BestShared)
			{
				Best = Across.Key;
				BestShared = Across.Value;
			}
		}
		TArray<int32> Joined;
		if (Best == INDEX_NONE || AlongLots < Perimeter - MatchTolerance || !Mesh.JoinedRing(Best, Cut, Joined))
		{
			return;
		}
		TArray<FVector2D> Together;
		for (const int32 Corner : Joined)
		{
			Together.Add(Mesh.Points[Corner]);
		}
		const double NotchSize = Rules.Notch > 0 ? Rules.Notch : TipNotch;
		if (FMath::Abs(DreamCityGeometry::SignedArea(Together)) >= TipHullShare * HullArea(Together) && DreamCity::SharpestCorner(Together) >= Rules.MinCorner
			&& NotchesOf(Together, NotchSize) <= NotchesOf(Mesh.RingOf(Best), NotchSize))
		{
			Mesh.Join(Best, Cut);
		}
	}

	bool TrimSpikes(FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FRules& Rules)
	{
		if (Rules.MinCorner <= 0)
		{
			return false;
		}
		bool bChanged = false;
		const int32 Count = Mesh.Regions.Num();
		for (int32 Region = 0; Region < Count; ++Region)
		{
			const int32 Lot = LotOf(Mesh, Lots, Region);
			if (Lot == INDEX_NONE || Lots[Lot].bFrozen)
			{
				continue;
			}
			for (int32 Guard = 0; Guard < 32 && Mesh.IsLive(Region); ++Guard)
			{
				const TArray<FVector2D> Ring = Mesh.RingOf(Region);
				const int32 Corners = Ring.Num();
				int32 Sharpest = INDEX_NONE;
				double Angle = Rules.MinCorner;
				for (int32 Index = 0; Index < Corners; ++Index)
				{
					const double Here = CornerAngle(Ring, Index);
					if (Here < Angle)
					{
						Angle = Here;
						Sharpest = Index;
					}
				}
				if (Sharpest == INDEX_NONE)
				{
					break;
				}

				// Across the tip, square to the corner's bisector, where the tip is about TipWidth wide; if an edge ends
				// before that, the corner is cut off whole, to the corners beside it. What is cut off is open ground, and so
				// is what lies across the cut from whatever shares the corner's edges.
				const TArray<int32> Ids = Mesh.Regions[Region].Ring;
				const int32 Tip = Ids[Sharpest];
				const int32 Before = Ids[(Sharpest + Corners - 1) % Corners];
				const int32 After = Ids[(Sharpest + 1) % Corners];
				const FVector2D& TipPoint = Ring[Sharpest];
				const FVector2D& BeforePoint = Ring[(Sharpest + Corners - 1) % Corners];
				const FVector2D& AfterPoint = Ring[(Sharpest + 1) % Corners];
				const double LengthBefore = FVector2D::Distance(TipPoint, BeforePoint);
				const double LengthAfter = FVector2D::Distance(TipPoint, AfterPoint);
				const double Reach = TipWidth * 0.5 / FMath::Sin(FMath::DegreesToRadians(Angle * 0.5));
				int32 Made = INDEX_NONE;
				bool bWhole = false;
				if (Reach < FMath::Min(LengthBefore, LengthAfter) - MatchTolerance)
				{
					const int32 Near = Mesh.InsertCorner(Before, Tip, TipPoint + (BeforePoint - TipPoint) / LengthBefore * Reach);
					const int32 Far = Mesh.InsertCorner(Tip, After, TipPoint + (AfterPoint - TipPoint) / LengthAfter * Reach);
					Made = Mesh.Split(Region, Far, Near, INDEX_NONE);
				}
				else
				{
					Made = Mesh.Split(Region, After, Before, INDEX_NONE);
					bWhole = true;
				}
				if (Made == INDEX_NONE)
				{
					break;
				}
				// A spike cut off whole, to the corners beside its tip, can be the land between two lots.
				if (bWhole)
				{
					GiveTipAway(Mesh, Lots, Rules, Region, Made);
				}
				bChanged = true;
			}
		}
		return bChanged;
	}

	bool Tidy(FDreamCityLotMesh& Mesh, const TConstArrayView<FLot> Lots, const FRules& Rules, const FAlongStreet AlongStreet)
	{
		bool bChanged = JoinSlivers(Mesh, Lots, Rules);
		bChanged |= Regularise(Mesh, Lots, Rules, AlongStreet);
		if (TrimSpikes(Mesh, Lots, Rules))
		{
			// The steps the cuts across the tips leave.
			Regularise(Mesh, Lots, Rules, AlongStreet);
			bChanged = true;
		}
		return bChanged;
	}

	bool JoinSlivers(TArray<FLot>& Lots, const FRules& Rules)
	{
		FDreamCityLotMesh Mesh = MeshOf(Lots);
		const bool bChanged = JoinSlivers(Mesh, Lots, Rules);
		ReadBack(Mesh, Lots);
		return bChanged;
	}

	bool Regularise(TArray<FLot>& Lots, const FRules& Rules, const FAlongStreet AlongStreet)
	{
		FDreamCityLotMesh Mesh = MeshOf(Lots);
		const bool bChanged = Regularise(Mesh, Lots, Rules, AlongStreet);
		ReadBack(Mesh, Lots);
		return bChanged;
	}

	bool TrimSpikes(TArray<FLot>& Lots, const FRules& Rules)
	{
		FDreamCityLotMesh Mesh = MeshOf(Lots);
		const bool bChanged = TrimSpikes(Mesh, Lots, Rules);
		ReadBack(Mesh, Lots);
		return bChanged;
	}

	bool Tidy(TArray<FLot>& Lots, const FRules& Rules, const FAlongStreet AlongStreet)
	{
		FDreamCityLotMesh Mesh = MeshOf(Lots);
		const bool bChanged = Tidy(Mesh, Lots, Rules, AlongStreet);
		ReadBack(Mesh, Lots);
		return bChanged;
	}
}
