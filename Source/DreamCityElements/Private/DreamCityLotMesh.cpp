// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotMesh.h"

#include "Algo/Reverse.h"
#include "DreamCityGeometry.h"

namespace DreamCityLotMeshPrivate
{
	/** Corners are found by the square of ground they stand in, this wide, cm. */
	constexpr double CornerCell = 1.0;

	/** Edges are found by the squares of ground they reach into, this wide, cm. */
	constexpr double EdgeCell = 500.0;

	/** A ring's area, measured from its first corner so that far from the origin it keeps its digits. */
	double SignedArea(const TArray<FVector2D>& Points, const TArray<int32>& Ring)
	{
		if (Ring.Num() < 3)
		{
			return 0.0;
		}
		const FVector2D& Origin = Points[Ring[0]];
		double Twice = 0;
		for (int32 Index = 1; Index + 1 < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Points[Ring[Index]] - Origin, Points[Ring[Index + 1]] - Origin);
		}
		return Twice * 0.5;
	}

	/** Whether segments AB and CD cross each other at a point that is an end of neither. */
	bool Crosses(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double ABC = FVector2D::CrossProduct(B - A, C - A);
		const double ABD = FVector2D::CrossProduct(B - A, D - A);
		const double CDA = FVector2D::CrossProduct(D - C, A - C);
		const double CDB = FVector2D::CrossProduct(D - C, B - C);
		return ABC * ABD < 0 && CDA * CDB < 0;
	}

	/** A ring with no corner twice in a row and no hair -- out from a corner and straight back to it. Empty when nothing is left. */
	void Unhair(TArray<int32>& Ring)
	{
		for (bool bChanged = true; bChanged && Ring.Num() >= 3;)
		{
			bChanged = false;
			const int32 Count = Ring.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Next = (Index + 1) % Count;
				const int32 Previous = (Index + Count - 1) % Count;
				TArray<int32> Kept;
				if (Ring[Index] == Ring[Next])
				{
					for (int32 Each = 0; Each < Count; ++Each)
					{
						if (Each != Next)
						{
							Kept.Add(Ring[Each]);
						}
					}
				}
				else if (Ring[Previous] == Ring[Next])
				{
					for (int32 Each = 0; Each < Count; ++Each)
					{
						if (Each != Index && Each != Next)
						{
							Kept.Add(Ring[Each]);
						}
					}
				}
				else
				{
					continue;
				}
				Ring = MoveTemp(Kept);
				bChanged = true;
				break;
			}
		}
		if (Ring.Num() < 3)
		{
			Ring.Reset();
		}
	}

	/** Whether no two edges of a ring cross and no corner comes twice. */
	bool IsSimple(const TArray<FVector2D>& Points, const TArray<int32>& Ring)
	{
		const int32 Count = Ring.Num();
		TSet<int32> Seen;
		for (const int32 Corner : Ring)
		{
			bool bAgain = false;
			Seen.Add(Corner, &bAgain);
			if (bAgain)
			{
				return false;
			}
		}
		for (int32 First = 0; First < Count; ++First)
		{
			const FVector2D& A = Points[Ring[First]];
			const FVector2D& B = Points[Ring[(First + 1) % Count]];
			for (int32 Second = First + 2; Second < Count; ++Second)
			{
				if (First == 0 && Second == Count - 1)
				{
					continue;
				}
				if (Crosses(A, B, Points[Ring[Second]], Points[Ring[(Second + 1) % Count]]))
				{
					return false;
				}
			}
		}
		return true;
	}

	FIntPoint CellOf(const FVector2D& Point, const double Cell)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
	}

	/** The corners round each corner, every edge of every ring once either way. */
	TArray<TArray<int32>> AroundOf(const int32 NumPoints, const TArray<FDreamCityLotMesh::FRegion>& Regions)
	{
		TArray<TArray<int32>> Around;
		Around.SetNum(NumPoints);
		for (const FDreamCityLotMesh::FRegion& Region : Regions)
		{
			const int32 Count = Region.Ring.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 From = Region.Ring[Index];
				const int32 To = Region.Ring[(Index + 1) % Count];
				Around[From].AddUnique(To);
				Around[To].AddUnique(From);
			}
		}
		return Around;
	}
}

FDreamCityLotMesh FDreamCityLotMesh::Build(const TConstArrayView<TArray<FVector2D>> Rings, const TConstArrayView<int32> Owners, int32* OutOverlaps, const double Tolerance)
{
	using namespace DreamCityLotMeshPrivate;
	FDreamCityLotMesh Mesh;

	// Each corner once: of those within Tolerance of each other, the one that stands first, westmost then southmost, so that
	// which stays goes by where they stand, not by the order the rings came in.
	struct FGiven
	{
		FVector2D Point;
		int32 Loop = 0;
		int32 Index = 0;
	};
	TArray<FGiven> Given;
	TArray<TArray<int32>> Loops;
	for (int32 Loop = 0; Loop < Rings.Num(); ++Loop)
	{
		Loops.AddDefaulted_GetRef().Init(INDEX_NONE, Rings[Loop].Num());
		for (int32 Index = 0; Index < Rings[Loop].Num(); ++Index)
		{
			Given.Add({ Rings[Loop][Index], Loop, Index });
		}
	}
	Given.StableSort([](const FGiven& A, const FGiven& B) { return A.Point.X != B.Point.X ? A.Point.X < B.Point.X : A.Point.Y < B.Point.Y; });
	const double Cell = FMath::Max(Tolerance * 2.0, CornerCell);
	TMap<FIntPoint, TArray<int32>> Corners;
	for (const FGiven& Each : Given)
	{
		const FIntPoint At = CellOf(Each.Point, Cell);
		int32 Found = INDEX_NONE;
		for (int32 DX = -1; DX <= 1 && Found == INDEX_NONE; ++DX)
		{
			for (int32 DY = -1; DY <= 1 && Found == INDEX_NONE; ++DY)
			{
				for (const int32 Corner : Corners.FindRef(FIntPoint(At.X + DX, At.Y + DY)))
				{
					if (FVector2D::Distance(Mesh.Points[Corner], Each.Point) < Tolerance)
					{
						Found = Corner;
						break;
					}
				}
			}
		}
		if (Found == INDEX_NONE)
		{
			Found = Mesh.Points.Add(Each.Point);
			Corners.FindOrAdd(At).Add(Found);
		}
		Loops[Each.Loop][Each.Index] = Found;
	}

	// A corner on an edge splits it.
	TMap<FIntPoint, TArray<int32>> Near;
	for (int32 Corner = 0; Corner < Mesh.Points.Num(); ++Corner)
	{
		Near.FindOrAdd(CellOf(Mesh.Points[Corner], EdgeCell)).Add(Corner);
	}
	for (TArray<int32>& Loop : Loops)
	{
		TArray<int32> Split;
		for (int32 Index = 0; Index < Loop.Num(); ++Index)
		{
			const int32 From = Loop[Index];
			const int32 To = Loop[(Index + 1) % Loop.Num()];
			Split.Add(From);
			if (From == To)
			{
				continue;
			}
			const FVector2D& A = Mesh.Points[From];
			const FVector2D& B = Mesh.Points[To];
			const FIntPoint Low = CellOf(FVector2D::Min(A, B) - FVector2D(Tolerance), EdgeCell);
			const FIntPoint High = CellOf(FVector2D::Max(A, B) + FVector2D(Tolerance), EdgeCell);
			TArray<TPair<double, int32>> On;
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				for (int32 Y = Low.Y; Y <= High.Y; ++Y)
				{
					for (const int32 Corner : Near.FindRef(FIntPoint(X, Y)))
					{
						double T = 0;
						if (Corner != From && Corner != To && DreamCityGeometry::DistanceToSegment(Mesh.Points[Corner], A, B, T) < Tolerance && T > 0.0 && T < 1.0)
						{
							On.Emplace(T, Corner);
						}
					}
				}
			}
			On.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key != Y.Key ? X.Key < Y.Key : X.Value < Y.Value; });
			for (const TPair<double, int32>& Each : On)
			{
				Split.Add(Each.Value);
			}
		}
		Loop = MoveTemp(Split);
		Unhair(Loop);
	}

	// Counter-clockwise; a ring that comes by a corner twice keeps its largest loop, the other loops that are land of no lot,
	// those turned the other way -- holes -- none.
	for (int32 Index = 0; Index < Loops.Num(); ++Index)
	{
		TArray<int32> Loop = Loops[Index];
		const int32 Owner = Owners.IsValidIndex(Index) ? Owners[Index] : INDEX_NONE;
		if (SignedArea(Mesh.Points, Loop) < 0)
		{
			Algo::Reverse(Loop);
		}
		TArray<TArray<int32>> Parts;
		TArray<TArray<int32>> Pending = { MoveTemp(Loop) };
		while (!Pending.IsEmpty())
		{
			TArray<int32> Part = Pending.Pop(EAllowShrinking::No);
			int32 First = INDEX_NONE;
			int32 Second = INDEX_NONE;
			for (int32 A = 0; A < Part.Num() && First == INDEX_NONE; ++A)
			{
				for (int32 B = A + 1; B < Part.Num(); ++B)
				{
					if (Part[A] == Part[B])
					{
						First = A;
						Second = B;
						break;
					}
				}
			}
			if (First == INDEX_NONE)
			{
				Unhair(Part);
				if (Part.Num() >= 3)
				{
					Parts.Add(MoveTemp(Part));
				}
				continue;
			}
			TArray<int32> Inner(Part.GetData() + First, Second - First);
			TArray<int32> Outer(Part.GetData() + Second, Part.Num() - Second);
			Outer.Append(Part.GetData(), First);
			Pending.Add(MoveTemp(Inner));
			Pending.Add(MoveTemp(Outer));
		}
		int32 Largest = INDEX_NONE;
		double LargestArea = 0;
		for (int32 Part = 0; Part < Parts.Num(); ++Part)
		{
			const double Area = SignedArea(Mesh.Points, Parts[Part]);
			if (Area > LargestArea)
			{
				LargestArea = Area;
				Largest = Part;
			}
		}
		FRegion& Region = Mesh.Regions.AddDefaulted_GetRef();
		Region.Owner = Owner;
		if (Largest != INDEX_NONE)
		{
			Region.Ring = Parts[Largest];
		}
		for (int32 Part = 0; Part < Parts.Num(); ++Part)
		{
			if (Part != Largest && SignedArea(Mesh.Points, Parts[Part]) > 0)
			{
				Mesh.Regions.Add({ Parts[Part], INDEX_NONE });
			}
		}
	}

	int32 Overlaps = 0;
	for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
	{
		const TArray<int32>& Ring = Mesh.Regions[Region].Ring;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const uint64 Edge = Key(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
			if (Mesh.EdgeRegion.Contains(Edge))
			{
				++Overlaps;
				continue;
			}
			Mesh.EdgeRegion.Add(Edge, Region);
		}
	}
	if (OutOverlaps)
	{
		*OutOverlaps = Overlaps;
	}
	return Mesh;
}

void FDreamCityLotMesh::Index()
{
	EdgeRegion.Reset();
	for (int32 Region = 0; Region < Regions.Num(); ++Region)
	{
		const TArray<int32>& Ring = Regions[Region].Ring;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			// The first to claim a side keeps it.
			const uint64 Edge = Key(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
			if (!EdgeRegion.Contains(Edge))
			{
				EdgeRegion.Add(Edge, Region);
			}
		}
	}
}

int32 FDreamCityLotMesh::RegionAlong(const int32 From, const int32 To) const
{
	const int32* Found = EdgeRegion.Find(Key(From, To));
	return Found ? *Found : INDEX_NONE;
}

int32 FDreamCityLotMesh::RegionOf(const int32 Owner) const
{
	for (int32 Region = 0; Region < Regions.Num(); ++Region)
	{
		if (IsLive(Region) && Regions[Region].Owner == Owner)
		{
			return Region;
		}
	}
	return INDEX_NONE;
}

TArray<FVector2D> FDreamCityLotMesh::RingOf(const int32 Region) const
{
	TArray<FVector2D> Ring;
	if (Regions.IsValidIndex(Region))
	{
		for (const int32 Corner : Regions[Region].Ring)
		{
			Ring.Add(Points[Corner]);
		}
	}
	return Ring;
}

double FDreamCityLotMesh::AreaOf(const int32 Region) const
{
	return IsLive(Region) ? DreamCityLotMeshPrivate::SignedArea(Points, Regions[Region].Ring) : 0.0;
}

double FDreamCityLotMesh::SharedLength(const int32 A, const int32 B) const
{
	if (!IsLive(A) || !IsLive(B) || A == B)
	{
		return 0.0;
	}
	double Length = 0;
	const TArray<int32>& Ring = Regions[A].Ring;
	for (int32 Index = 0; Index < Ring.Num(); ++Index)
	{
		const int32 From = Ring[Index];
		const int32 To = Ring[(Index + 1) % Ring.Num()];
		if (RegionAlong(To, From) == B)
		{
			Length += FVector2D::Distance(Points[From], Points[To]);
		}
	}
	return Length;
}

TArray<TPair<int32, double>> FDreamCityLotMesh::Neighbours(const int32 Region) const
{
	TArray<TPair<int32, double>> Out;
	if (!IsLive(Region))
	{
		return Out;
	}
	const TArray<int32>& Ring = Regions[Region].Ring;
	for (int32 Index = 0; Index < Ring.Num(); ++Index)
	{
		const int32 From = Ring[Index];
		const int32 To = Ring[(Index + 1) % Ring.Num()];
		const int32 Across = RegionAlong(To, From);
		if (Across == INDEX_NONE || Across == Region || !IsLive(Across))
		{
			continue;
		}
		TPair<int32, double>* Found = Out.FindByPredicate([Across](const TPair<int32, double>& Each) { return Each.Key == Across; });
		if (!Found)
		{
			Found = &Out.Emplace_GetRef(Across, 0.0);
		}
		Found->Value += FVector2D::Distance(Points[From], Points[To]);
	}
	return Out;
}

bool FDreamCityLotMesh::JoinedRing(const int32 A, const int32 B, TArray<int32>& OutRing) const
{
	OutRing.Reset();
	if (!IsLive(A) || !IsLive(B) || A == B)
	{
		return false;
	}
	// The edges of either that the other is not across, from each corner: one each, or the two touch at a corner.
	TMap<int32, int32> NextFrom;
	bool bShared = false;
	int32 Start = INDEX_NONE;
	for (const int32 Region : { A, B })
	{
		const int32 Other = Region == A ? B : A;
		const TArray<int32>& Ring = Regions[Region].Ring;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const int32 From = Ring[Index];
			const int32 To = Ring[(Index + 1) % Ring.Num()];
			if (RegionAlong(To, From) == Other)
			{
				bShared = true;
				continue;
			}
			if (NextFrom.Contains(From))
			{
				return false;
			}
			NextFrom.Add(From, To);
			Start = Start == INDEX_NONE ? From : Start;
		}
	}
	if (!bShared || Start == INDEX_NONE)
	{
		return false;
	}
	// One loop through all of them: else there is a hole, or the two are more than one piece.
	int32 At = Start;
	do
	{
		OutRing.Add(At);
		const int32* Next = NextFrom.Find(At);
		if (!Next || OutRing.Num() > NextFrom.Num())
		{
			OutRing.Reset();
			return false;
		}
		At = *Next;
	} while (At != Start);
	if (OutRing.Num() != NextFrom.Num() || DreamCityLotMeshPrivate::SignedArea(Points, OutRing) <= 0)
	{
		OutRing.Reset();
		return false;
	}
	return true;
}

bool FDreamCityLotMesh::Join(const int32 Into, const int32 From)
{
	TArray<int32> Ring;
	if (!JoinedRing(Into, From, Ring))
	{
		return false;
	}
	Regions[Into].Ring = MoveTemp(Ring);
	Regions[From].Ring.Reset();
	Index();
	return true;
}

int32 FDreamCityLotMesh::InsertCorner(const int32 From, const int32 To, const FVector2D& Point)
{
	if (FVector2D::Distance(Points[From], Point) < Same)
	{
		return From;
	}
	if (FVector2D::Distance(Points[To], Point) < Same)
	{
		return To;
	}
	const int32 Corner = Points.Add(Point);
	for (FRegion& Region : Regions)
	{
		TArray<int32>& Ring = Region.Ring;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const int32 A = Ring[Index];
			const int32 B = Ring[(Index + 1) % Ring.Num()];
			if ((A == From && B == To) || (A == To && B == From))
			{
				Ring.Insert(Corner, Index + 1);
				break;
			}
		}
	}
	Index();
	return Corner;
}

int32 FDreamCityLotMesh::Split(const int32 Region, const int32 A, const int32 B, const int32 NewOwner)
{
	using namespace DreamCityLotMeshPrivate;
	if (!IsLive(Region) || A == B)
	{
		return INDEX_NONE;
	}
	const TArray<int32> Ring = Regions[Region].Ring;
	const int32 Count = Ring.Num();
	const int32 AtA = Ring.Find(A);
	const int32 AtB = Ring.Find(B);
	if (AtA == INDEX_NONE || AtB == INDEX_NONE || (AtA + 1) % Count == AtB || (AtB + 1) % Count == AtA)
	{
		return INDEX_NONE;
	}
	const FVector2D& PA = Points[A];
	const FVector2D& PB = Points[B];
	// Inside the region from end to end: its middle inside, no edge of the ring crossed, no corner on the way.
	if (!DreamCityGeometry::PointInRing((PA + PB) * 0.5, RingOf(Region)))
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 U = Ring[Index];
		const int32 V = Ring[(Index + 1) % Count];
		if (U != A && U != B)
		{
			double T = 0;
			if (DreamCityGeometry::DistanceToSegment(Points[U], PA, PB, T) < Same)
			{
				return INDEX_NONE;
			}
		}
		if (U == A || U == B || V == A || V == B)
		{
			continue;
		}
		if (Crosses(PA, PB, Points[U], Points[V]))
		{
			return INDEX_NONE;
		}
	}
	TArray<int32> Kept;
	TArray<int32> Given;
	for (int32 Step = 0; Step <= (AtB - AtA + Count) % Count; ++Step)
	{
		Kept.Add(Ring[(AtA + Step) % Count]);
	}
	for (int32 Step = 0; Step <= (AtA - AtB + Count) % Count; ++Step)
	{
		Given.Add(Ring[(AtB + Step) % Count]);
	}
	if (SignedArea(Points, Kept) <= 0 || SignedArea(Points, Given) <= 0)
	{
		return INDEX_NONE;
	}
	Regions[Region].Ring = MoveTemp(Kept);
	const int32 Made = Regions.Add({ MoveTemp(Given), NewOwner });
	Index();
	return Made;
}

void FDreamCityLotMesh::RemoveCorners(const TSet<int32>& Corners)
{
	if (Corners.IsEmpty())
	{
		return;
	}
	for (FRegion& Region : Regions)
	{
		Region.Ring.RemoveAll([&Corners](const int32 Corner) { return Corners.Contains(Corner); });
		if (Region.Ring.Num() < 3)
		{
			Region.Ring.Reset();
		}
	}
	Index();
}

void FDreamCityLotMesh::Clean(const double MinEdge, const double StraightDeviation)
{
	using namespace DreamCityLotMeshPrivate;
	// Which of two corners comes first goes by where they stand, never by their indices: those follow the order the booleans
	// happened to list corners in, which a point moved by a hair can change.
	const auto Before = [this](const int32 A, const int32 B)
	{
		const FVector2D& PA = Points[A];
		const FVector2D& PB = Points[B];
		return PA.X != PB.X ? PA.X < PB.X : (PA.Y != PB.Y ? PA.Y < PB.Y : A < B);
	};

	// Corners that are no corner: two edges, straight on, the same regions either side of both. The straightest first, and
	// none beside one already taken out in the same round, so each is judged against the corners that stay.
	for (int32 Round = 0; Round < 64; ++Round)
	{
		const TArray<TArray<int32>> Around = AroundOf(Points.Num(), Regions);
		struct FStraight
		{
			int32 Corner = INDEX_NONE;
			double Deviation = 0;
		};
		TArray<FStraight> Straight;
		for (int32 Corner = 0; Corner < Points.Num(); ++Corner)
		{
			if (Around[Corner].Num() != 2)
			{
				continue;
			}
			const int32 U = Around[Corner][0];
			const int32 V = Around[Corner][1];
			if (RegionAlong(U, Corner) != RegionAlong(Corner, V) || RegionAlong(Corner, U) != RegionAlong(V, Corner))
			{
				continue;
			}
			double T = 0;
			const double Deviation = DreamCityGeometry::DistanceToSegment(Points[Corner], Points[U], Points[V], T);
			if (Deviation <= StraightDeviation && T > 0.0 && T < 1.0)
			{
				Straight.Add({ Corner, Deviation });
			}
		}
		Straight.Sort([&Before](const FStraight& A, const FStraight& B) { return A.Deviation != B.Deviation ? A.Deviation < B.Deviation : Before(A.Corner, B.Corner); });
		TSet<int32> Gone;
		TMap<int32, int32> Left;
		for (const FStraight& Each : Straight)
		{
			const int32 U = Around[Each.Corner][0];
			const int32 V = Around[Each.Corner][1];
			if (Gone.Contains(U) || Gone.Contains(V))
			{
				continue;
			}
			// Every ring through it keeps three corners.
			bool bRoom = true;
			for (const int32 Region : { RegionAlong(U, Each.Corner), RegionAlong(Each.Corner, U) })
			{
				if (Region != INDEX_NONE)
				{
					bRoom = bRoom && Left.FindOrAdd(Region, Regions[Region].Ring.Num()) > 3;
				}
			}
			if (!bRoom)
			{
				continue;
			}
			for (const int32 Region : { RegionAlong(U, Each.Corner), RegionAlong(Each.Corner, U) })
			{
				if (Region != INDEX_NONE)
				{
					--Left[Region];
				}
			}
			Gone.Add(Each.Corner);
		}
		if (Gone.IsEmpty())
		{
			break;
		}
		RemoveCorners(Gone);
	}

	// Edges shorter than MinEdge: one corner, the shortest first, where every ring through it stays sound. Of the two
	// corners, the one more edges meet at stays, else the one on the land's edge, else the one that stands first.
	TSet<uint64> Tried;
	for (int32 Round = 0; Round < 4096; ++Round)
	{
		const TArray<TArray<int32>> Around = AroundOf(Points.Num(), Regions);
		const auto OnLandEdge = [this, &Around](const int32 Corner)
		{
			for (const int32 Other : Around[Corner])
			{
				if (RegionAlong(Corner, Other) == INDEX_NONE || RegionAlong(Other, Corner) == INDEX_NONE)
				{
					return true;
				}
			}
			return false;
		};
		struct FShort
		{
			int32 U = INDEX_NONE;
			int32 V = INDEX_NONE;
			double Length = 0;
		};
		TArray<FShort> Short;
		for (int32 U = 0; U < Points.Num(); ++U)
		{
			for (const int32 V : Around[U])
			{
				const double Length = FVector2D::Distance(Points[U], Points[V]);
				if (V > U && Length < MinEdge && !Tried.Contains(Key(U, V)))
				{
					Short.Add({ Before(U, V) ? U : V, Before(U, V) ? V : U, Length });
				}
			}
		}
		Short.Sort([&Before](const FShort& A, const FShort& B)
		{
			if (A.Length != B.Length)
			{
				return A.Length < B.Length;
			}
			return A.U != B.U ? Before(A.U, B.U) : Before(A.V, B.V);
		});
		bool bCollapsed = false;
		for (const FShort& Edge : Short)
		{
			const int32 U = Edge.U;
			const int32 V = Edge.V;
			Tried.Add(Key(FMath::Min(U, V), FMath::Max(U, V)));
			int32 Keep = U;
			if (Around[V].Num() != Around[U].Num())
			{
				Keep = Around[V].Num() > Around[U].Num() ? V : U;
			}
			else if (OnLandEdge(V) != OnLandEdge(U))
			{
				Keep = OnLandEdge(V) ? V : U;
			}
			const int32 Gone = Keep == U ? V : U;
			// Tried on the rings through the corner that goes; undone if any comes out unsound.
			TArray<TPair<int32, TArray<int32>>> Saved;
			bool bSound = true;
			for (int32 Region = 0; Region < Regions.Num() && bSound; ++Region)
			{
				TArray<int32>& Ring = Regions[Region].Ring;
				if (!Ring.Contains(Gone))
				{
					continue;
				}
				Saved.Emplace(Region, Ring);
				for (int32& Corner : Ring)
				{
					Corner = Corner == Gone ? Keep : Corner;
				}
				Unhair(Ring);
				bSound = Ring.IsEmpty() || (IsSimple(Points, Ring) && SignedArea(Points, Ring) > 0);
			}
			if (!bSound)
			{
				for (const TPair<int32, TArray<int32>>& Each : Saved)
				{
					Regions[Each.Key].Ring = Each.Value;
				}
				continue;
			}
			Index();
			bCollapsed = true;
			break;
		}
		if (!bCollapsed)
		{
			break;
		}
	}
}

bool FDreamCityLotMesh::IsSound(FString* OutWhy) const
{
	using namespace DreamCityLotMeshPrivate;
	const auto Fail = [OutWhy](const FString& Why)
	{
		if (OutWhy)
		{
			*OutWhy = Why;
		}
		return false;
	};
	TSet<uint64> Claimed;
	TMap<FIntPoint, TArray<TPair<int32, int32>>> Cells;
	for (int32 Region = 0; Region < Regions.Num(); ++Region)
	{
		const TArray<int32>& Ring = Regions[Region].Ring;
		if (Ring.IsEmpty())
		{
			continue;
		}
		if (Ring.Num() < 3)
		{
			return Fail(FString::Printf(TEXT("region %d has %d corners"), Region, Ring.Num()));
		}
		if (!IsSimple(Points, Ring))
		{
			return Fail(FString::Printf(TEXT("region %d crosses itself or comes by a corner twice"), Region));
		}
		if (SignedArea(Points, Ring) <= 0)
		{
			return Fail(FString::Printf(TEXT("region %d has no area or runs clockwise"), Region));
		}
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const int32 From = Ring[Index];
			const int32 To = Ring[(Index + 1) % Ring.Num()];
			bool bAgain = false;
			Claimed.Add(Key(From, To), &bAgain);
			if (bAgain)
			{
				return Fail(FString::Printf(TEXT("the edge from corner %d to %d is claimed twice"), From, To));
			}
			const FVector2D& A = Points[From];
			const FVector2D& B = Points[To];
			const FIntPoint Low = CellOf(FVector2D::Min(A, B), EdgeCell);
			const FIntPoint High = CellOf(FVector2D::Max(A, B), EdgeCell);
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				for (int32 Y = Low.Y; Y <= High.Y; ++Y)
				{
					Cells.FindOrAdd(FIntPoint(X, Y)).Emplace(Region, Index);
				}
			}
		}
	}
	// No corner on another edge, no two edges crossing.
	for (const TPair<FIntPoint, TArray<TPair<int32, int32>>>& Cell : Cells)
	{
		const TArray<TPair<int32, int32>>& Edges = Cell.Value;
		for (int32 First = 0; First < Edges.Num(); ++First)
		{
			const TArray<int32>& RingA = Regions[Edges[First].Key].Ring;
			const int32 A0 = RingA[Edges[First].Value];
			const int32 A1 = RingA[(Edges[First].Value + 1) % RingA.Num()];
			for (int32 Second = 0; Second < Edges.Num(); ++Second)
			{
				if (First == Second)
				{
					continue;
				}
				const TArray<int32>& RingB = Regions[Edges[Second].Key].Ring;
				const int32 B0 = RingB[Edges[Second].Value];
				const int32 B1 = RingB[(Edges[Second].Value + 1) % RingB.Num()];
				for (const int32 Corner : { B0, B1 })
				{
					double T = 0;
					if (Corner != A0 && Corner != A1 && DreamCityGeometry::DistanceToSegment(Points[Corner], Points[A0], Points[A1], T) < Same && T > 0.0 && T < 1.0)
					{
						return Fail(FString::Printf(TEXT("corner %d lies on the edge from %d to %d"), Corner, A0, A1));
					}
				}
				if (A0 == B0 || A0 == B1 || A1 == B0 || A1 == B1)
				{
					continue;
				}
				if (Crosses(Points[A0], Points[A1], Points[B0], Points[B1]))
				{
					return Fail(FString::Printf(TEXT("the edges %d-%d and %d-%d cross"), A0, A1, B0, B1));
				}
			}
		}
	}
	return true;
}
