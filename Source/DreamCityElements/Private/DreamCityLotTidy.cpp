// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotTidy.h"

#include "Algo/Reverse.h"
#include "DreamCityFootprint.h"
#include "DreamCityGeometry.h"

namespace DreamCityLotTidy
{
	namespace
	{
		using DreamCityGeometry::FPolygon;

		/** A lot corner this close to the line through its neighbours is no corner, cm. */
		constexpr double StraightDeviation = 0.05;

		/** Lots sharing less boundary than this touch at a corner, they do not border each other, cm. */
		constexpr double LeastShared = 50.0;

		/** The edge a trimmed tip ends in is about this wide, cm. */
		constexpr double TipWidth = 200.0;

		/** A run of corners folded away is this many at most: steps and notches are small things. */
		constexpr int32 MaxRun = 8;

		/** A straight edge laid in place of a run keeps this far from every other edge, cm. */
		constexpr double Clearance = 0.5;

		/** A bay or a bulge no wider than the notch size is folded away when it covers no more than this many notch sizes
		 *  squared. */
		constexpr double BayAreaInNotches = 6.0;

		/** A ring without hairline cracks, vertices closer than a centimetre, and vertices that are no corner: as the
		 *  lots' own rings are cleaned when they are cut. */
		TArray<FVector2D> Cleaned(const TArray<FVector2D>& Ring)
		{
			TArray<FVector2D> Current = Ring;
			for (int32 Pass = 0; Pass < 16; ++Pass)
			{
				TArray<FVector2D> Next = DreamCityGeometry::RemoveCracks(DreamCityGeometry::SimplifyRing(Current, MatchTolerance, StraightDeviation), MatchTolerance);
				if (Next.Num() == Current.Num())
				{
					return Next;
				}
				Current = MoveTemp(Next);
			}
			return Current;
		}

		TArray<FVector2D> OuterOf(const FPolygon& Polygon)
		{
			TArray<FVector2D> Ring = Polygon.GetOuter().GetVertices();
			if (DreamCityGeometry::SignedArea(Ring) < 0)
			{
				Algo::Reverse(Ring);
			}
			return Cleaned(Ring);
		}

		FBox2D BoundsOf(const TArray<FVector2D>& Ring)
		{
			FBox2D Box(ForceInit);
			for (const FVector2D& Point : Ring)
			{
				Box += Point;
			}
			return Box;
		}

		/** How much boundary two rings share: where an edge of one runs the other way along an edge of the other. */
		double SharedLength(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
		{
			double Total = 0;
			for (int32 Index = 0; Index < A.Num(); ++Index)
			{
				const FVector2D& From = A[Index];
				const FVector2D Along = A[(Index + 1) % A.Num()] - From;
				const double Length = Along.Size();
				if (Length < MatchTolerance)
				{
					continue;
				}
				const FVector2D Direction = Along / Length;
				for (int32 Other = 0; Other < B.Num(); ++Other)
				{
					const FVector2D ToStart = B[Other] - From;
					const FVector2D ToEnd = B[(Other + 1) % B.Num()] - From;
					if (FMath::Abs(FVector2D::CrossProduct(Direction, ToStart)) > MatchTolerance || FMath::Abs(FVector2D::CrossProduct(Direction, ToEnd)) > MatchTolerance)
					{
						continue;
					}
					const double Start = FVector2D::DotProduct(Direction, ToStart);
					const double End = FVector2D::DotProduct(Direction, ToEnd);
					if (End < Start)
					{
						Total += FMath::Max(0.0, FMath::Min(Length, Start) - FMath::Max(0.0, End));
					}
				}
			}
			return Total;
		}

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

		/** Whether no two edges of a ring cross each other. */
		bool IsSimple(const TArray<FVector2D>& Ring)
		{
			const int32 Count = Ring.Num();
			for (int32 First = 0; First < Count; ++First)
			{
				for (int32 Second = First + 2; Second < Count; ++Second)
				{
					if (First == 0 && Second == Count - 1)
					{
						continue;
					}
					if (Crosses(Ring[First], Ring[(First + 1) % Count], Ring[Second], Ring[(Second + 1) % Count]))
					{
						return false;
					}
				}
			}
			return true;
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

		// ---------------------------------------------------------------------------------------------------------
		// The lots as one mesh: every distinct corner once, every lot a ring of corners, so what two lots share can be
		// found, and moved for both.

		struct FMesh
		{
			TArray<FVector2D> Points;

			/** By lot, parallel to the lot's ring. */
			TArray<TArray<int32>> Rings;

			/** The lot an edge from one corner to another belongs to. */
			TMap<uint64, int32> EdgeLot;
			TArray<TArray<int32>> Neighbours;
			TArray<TArray<int32>> Holders;

			/** Corners where a boundary ends: more than two edges meet, or the edges are no ordinary boundary, or a lot
			 *  that is left as it is holds the corner. */
			TArray<bool> Pinned;

			/** Every edge once, from the smaller corner to the larger. */
			TArray<TPair<int32, int32>> Segments;

			static uint64 Key(const int32 From, const int32 To)
			{
				return (static_cast<uint64>(static_cast<uint32>(From)) << 32) | static_cast<uint32>(To);
			}

			bool HasEdge(const int32 From, const int32 To) const
			{
				return EdgeLot.Contains(Key(From, To));
			}

			int32 CornerAt(const FVector2D& Point, TMap<FIntPoint, TArray<int32>>& Grid)
			{
				constexpr double Cell = 2.0;
				const FIntPoint At(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					for (int32 DY = -1; DY <= 1; ++DY)
					{
						if (const TArray<int32>* Found = Grid.Find(FIntPoint(At.X + DX, At.Y + DY)))
						{
							for (const int32 Corner : *Found)
							{
								if (FVector2D::Distance(Points[Corner], Point) <= MatchTolerance)
								{
									return Corner;
								}
							}
						}
					}
				}
				Grid.FindOrAdd(At).Add(Points.Num());
				return Points.Add(Point);
			}

			void Build(const TArray<FLot>& Lots, const FAlongStreet AlongStreet)
			{
				TMap<FIntPoint, TArray<int32>> Grid;
				Rings.SetNum(Lots.Num());
				for (int32 Lot = 0; Lot < Lots.Num(); ++Lot)
				{
					if (!Lots[Lot].bGone)
					{
						for (const FVector2D& Point : Lots[Lot].Ring)
						{
							Rings[Lot].Add(CornerAt(Point, Grid));
						}
					}
				}
				Neighbours.SetNum(Points.Num());
				Holders.SetNum(Points.Num());
				// A ring that comes by the same corner twice, or an edge two lots both walk the same way, is no tiling of
				// land: cutting has left one lot round another. Whatever corner it touches is left as it is.
				TArray<bool> Unsound;
				Unsound.Init(false, Points.Num());
				TSet<uint64> Seen;
				for (int32 Lot = 0; Lot < Lots.Num(); ++Lot)
				{
					const TArray<int32>& Ring = Rings[Lot];
					for (int32 Index = 0; Index < Ring.Num(); ++Index)
					{
						const int32 From = Ring[Index];
						const int32 To = Ring[(Index + 1) % Ring.Num()];
						if (Holders[From].Contains(Lot))
						{
							Unsound[From] = true;
						}
						Holders[From].AddUnique(Lot);
						if (From == To)
						{
							continue;
						}
						if (EdgeLot.Contains(Key(From, To)))
						{
							Unsound[From] = true;
							Unsound[To] = true;
						}
						EdgeLot.Add(Key(From, To), Lot);
						Neighbours[From].AddUnique(To);
						Neighbours[To].AddUnique(From);
						bool bAgain = false;
						Seen.Add(Key(FMath::Min(From, To), FMath::Max(From, To)), &bAgain);
						if (!bAgain)
						{
							Segments.Emplace(FMath::Min(From, To), FMath::Max(From, To));
						}
					}
				}

				Pinned.Init(false, Points.Num());
				for (int32 Corner = 0; Corner < Points.Num(); ++Corner)
				{
					const TArray<int32>& Around = Neighbours[Corner];
					bool bPin = Around.Num() != 2 || Holders[Corner].Num() > 2 || Unsound[Corner];
					for (int32 Index = 0; !bPin && Index < Holders[Corner].Num(); ++Index)
					{
						bPin = Lots[Holders[Corner][Index]].bFrozen;
					}
					if (!bPin)
					{
						const int32 A = Around[0];
						const int32 B = Around[1];
						const bool AV = HasEdge(A, Corner);
						const bool VA = HasEdge(Corner, A);
						const bool VB = HasEdge(Corner, B);
						const bool BV = HasEdge(B, Corner);
						const bool bShared = AV && VA && VB && BV;
						const bool bAlone = (AV && VB && !VA && !BV) || (BV && VA && !AV && !VB);
						// A boundary with nothing across is only an ordinary one where no street runs along it.
						bPin = !(bShared || bAlone) || (bAlone && (AlongStreet(Points[A], Points[Corner]) || AlongStreet(Points[Corner], Points[B])));
					}
					Pinned[Corner] = bPin;
				}
			}
		};

		/** A run of a lot's boundary from one pinned corner to the next, in the lot's order, with nothing between but
		 *  corners that only it and the lot across share. */
		struct FChain
		{
			int32 Lot = INDEX_NONE;
			int32 Other = INDEX_NONE;
			TArray<int32> Corners;
		};

		TArray<FChain> ChainsOf(const TArray<FLot>& Lots, const FMesh& Mesh)
		{
			TArray<FChain> Chains;
			for (int32 Lot = 0; Lot < Lots.Num(); ++Lot)
			{
				const TArray<int32>& Ring = Mesh.Rings[Lot];
				const int32 Count = Ring.Num();
				if (Count < 3)
				{
					continue;
				}
				TArray<int32> Ends;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					if (Mesh.Pinned[Ring[Index]])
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
					Chain.Lot = Lot;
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
					if (const int32* Across = Mesh.EdgeLot.Find(FMesh::Key(Chain.Corners[1], Chain.Corners[0])))
					{
						Chain.Other = *Across;
					}
					// A boundary two lots share is looked at once, from the lot that comes first.
					if (Chain.Other == INDEX_NONE || Chain.Other > Lot)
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
		bool IsClear(const FMesh& Mesh, const FChain& Chain, const int32 From, const int32 To)
		{
			const int32 Start = Chain.Corners[From];
			const int32 End = Chain.Corners[To];
			const FVector2D& P = Mesh.Points[Start];
			const FVector2D& Q = Mesh.Points[End];
			const int32 FirstInside = Chain.Corners[From + 1];
			const int32 LastInside = Chain.Corners[To - 1];
			double T = 0;
			for (const TPair<int32, int32>& Segment : Mesh.Segments)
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
				if (Box.IsInside(Mesh.Points[Corner]) && !Chain.Corners.Contains(Corner) && DreamCityGeometry::PointInRing(Mesh.Points[Corner], Loop))
				{
					return false;
				}
			}
			return true;
		}
	}

	bool JoinSlivers(TArray<FLot>& Lots, const FRules& Rules, const FBox2D& Frame)
	{
		if (Rules.MinWidth <= 0)
		{
			return false;
		}
		const int32 Count = Lots.Num();
		TArray<double> Width;
		Width.Init(TNumericLimits<double>::Max(), Count);
		TArray<FBox2D> Bounds;
		Bounds.Init(FBox2D(ForceInit), Count);
		const auto Measure = [&](const int32 Index)
		{
			Width[Index] = DreamCity::FootprintWidth(Lots[Index].Ring);
			Bounds[Index] = BoundsOf(Lots[Index].Ring).ExpandBy(MatchTolerance);
		};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!Lots[Index].bGone && Lots[Index].Ring.Num() >= 3)
			{
				Measure(Index);
			}
		}

		bool bChanged = false;
		for (int32 Guard = 0; Guard < 4 * Count + 8; ++Guard)
		{
			// The thinnest first, and of equally thin lots the one with the smaller identity.
			int32 Thin = INDEX_NONE;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (Lots[Index].bGone || Lots[Index].bFrozen || Lots[Index].Ring.Num() < 3 || Width[Index] >= Rules.MinWidth)
				{
					continue;
				}
				if (Thin == INDEX_NONE)
				{
					Thin = Index;
					continue;
				}
				const int64 Mine = FMath::RoundToInt64(Width[Index]);
				const int64 Theirs = FMath::RoundToInt64(Width[Thin]);
				if (Mine != Theirs ? Mine < Theirs : Lots[Index].Id < Lots[Thin].Id)
				{
					Thin = Index;
				}
			}
			if (Thin == INDEX_NONE)
			{
				break;
			}

			// The lot it joins: one that, together with it, is wide enough; of those one on its own street, then the one
			// it shares the most boundary with.
			const FPolygon Sliver = DreamCityGeometry::RingPolygon(Lots[Thin].Ring);
			int32 Best = INDEX_NONE;
			bool bBestSame = false;
			double BestShared = 0;
			double BestWidth = 0;
			TArray<FVector2D> BestRing;
			for (int32 Other = 0; Other < Count; ++Other)
			{
				if (Other == Thin || Lots[Other].bGone || Lots[Other].bFrozen || Lots[Other].Ring.Num() < 3 || !Bounds[Other].Intersect(Bounds[Thin]))
				{
					continue;
				}
				const double Shared = SharedLength(Lots[Thin].Ring, Lots[Other].Ring);
				if (Shared < LeastShared)
				{
					continue;
				}
				const TArray<FPolygon> Joined = DreamCityGeometry::Union({ Sliver, DreamCityGeometry::RingPolygon(Lots[Other].Ring) }, Frame);
				if (Joined.Num() != 1 || Joined[0].HasHoles())
				{
					continue;
				}
				TArray<FVector2D> Ring = OuterOf(Joined[0]);
				const double Wide = DreamCity::FootprintWidth(Ring);
				if (Wide < Rules.MinWidth)
				{
					continue;
				}
				const bool bSame = Lots[Thin].Street != INDEX_NONE && Lots[Other].Street == Lots[Thin].Street;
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
						bBetter = Lots[Other].Id < Lots[Best].Id;
					}
				}
				if (bBetter)
				{
					Best = Other;
					bBestSame = bSame;
					BestShared = Shared;
					BestWidth = Wide;
					BestRing = MoveTemp(Ring);
				}
			}
			Lots[Thin].bGone = true;
			if (Best != INDEX_NONE)
			{
				Lots[Best].Ring = MoveTemp(BestRing);
				Measure(Best);
				Width[Best] = BestWidth;
			}
			bChanged = true;
		}
		return bChanged;
	}

	bool Regularise(TArray<FLot>& Lots, const FRules& Rules, const FAlongStreet AlongStreet)
	{
		if (Rules.Notch <= 0)
		{
			return false;
		}
		const double Shallow = Rules.Notch;
		const double BayArea = BayAreaInNotches * Rules.Notch * Rules.Notch;
		TArray<double> Widths;
		Widths.Init(-1.0, Lots.Num());
		const auto WidthOf = [&](const int32 Lot)
		{
			if (Widths[Lot] < 0)
			{
				Widths[Lot] = DreamCity::FootprintWidth(Lots[Lot].Ring);
			}
			return Widths[Lot];
		};

		bool bChanged = false;
		for (int32 Round = 0; Round < 512; ++Round)
		{
			FMesh Mesh;
			Mesh.Build(Lots, AlongStreet);
			const TArray<FChain> Chains = ChainsOf(Lots, Mesh);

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
							Twice += FVector2D::CrossProduct(A, B);
							if (Step > From && Step < To)
							{
								double T = 0;
								Deviation = FMath::Max(Deviation, DreamCityGeometry::DistanceToSegment(A, P, Q, T));
							}
						}
						const double Area = FMath::Abs(Twice) * 0.5;
						// A run already straight to within a centimetre has nothing to fold: it is the booleans' arithmetic.
						if (Deviation < MatchTolerance)
						{
							continue;
						}
						if (Deviation > Shallow && !(Chord <= Rules.Notch && Area <= BayArea))
						{
							continue;
						}
						// Which lot gives land up: the lot the chain bulges out of. A boundary with nothing across may only
						// give land up, never take it.
						const int32 Giving = Twice > 0 ? Chain.Lot : Chain.Other;
						if (Giving == INDEX_NONE)
						{
							continue;
						}
						const int32 Removed = To - From - 1;
						if (Mesh.Rings[Chain.Lot].Num() - Removed < 3 || (Chain.Other != INDEX_NONE && Mesh.Rings[Chain.Other].Num() - Removed < 3))
						{
							continue;
						}
						// A lot just wide enough does not give up land that would make it thin.
						if (Rules.MinWidth > 0 && WidthOf(Giving) < Rules.MinWidth + Deviation)
						{
							continue;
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
				if (!IsClear(Mesh, Chain, Run.From, Run.To))
				{
					continue;
				}
				TSet<int32> Gone;
				for (int32 Step = Run.From + 1; Step < Run.To; ++Step)
				{
					Gone.Add(Chain.Corners[Step]);
				}
				for (const int32 Lot : { Chain.Lot, Chain.Other })
				{
					if (Lot == INDEX_NONE)
					{
						continue;
					}
					for (int32 Index = Lots[Lot].Ring.Num() - 1; Index >= 0; --Index)
					{
						if (Gone.Contains(Mesh.Rings[Lot][Index]))
						{
							Lots[Lot].Ring.RemoveAt(Index);
						}
					}
					Widths[Lot] = -1.0;
				}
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

	bool TrimSpikes(TArray<FLot>& Lots, const FRules& Rules)
	{
		if (Rules.MinCorner <= 0)
		{
			return false;
		}
		bool bChanged = false;
		for (FLot& Lot : Lots)
		{
			if (Lot.bGone || Lot.bFrozen)
			{
				continue;
			}
			for (int32 Guard = 0; Guard < 32 && Lot.Ring.Num() >= 3; ++Guard)
			{
				const TArray<FVector2D>& Ring = Lot.Ring;
				const int32 Count = Ring.Num();
				int32 Sharpest = INDEX_NONE;
				double Angle = Rules.MinCorner;
				for (int32 Index = 0; Index < Count; ++Index)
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

				// Across the tip, square to the corner's bisector, where the tip is about TipWidth wide; if an edge
				// ends before that, the corner is cut off whole, to the corners beside it.
				const FVector2D& Tip = Ring[Sharpest];
				const FVector2D& Before = Ring[(Sharpest + Count - 1) % Count];
				const FVector2D& After = Ring[(Sharpest + 1) % Count];
				const double LengthBefore = FVector2D::Distance(Tip, Before);
				const double LengthAfter = FVector2D::Distance(Tip, After);
				const double Reach = TipWidth * 0.5 / FMath::Sin(FMath::DegreesToRadians(Angle * 0.5));
				TArray<FVector2D> Trimmed;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					if (Index != Sharpest)
					{
						Trimmed.Add(Ring[Index]);
						continue;
					}
					if (Reach < FMath::Min(LengthBefore, LengthAfter) - MatchTolerance)
					{
						Trimmed.Add(Tip + (Before - Tip) / LengthBefore * Reach);
						Trimmed.Add(Tip + (After - Tip) / LengthAfter * Reach);
					}
				}
				if (Trimmed.Num() < 3 || !IsSimple(Trimmed) || DreamCityGeometry::SignedArea(Trimmed) <= 0)
				{
					break;
				}
				Lot.Ring = Cleaned(Trimmed);
				bChanged = true;
			}
		}
		return bChanged;
	}
}
