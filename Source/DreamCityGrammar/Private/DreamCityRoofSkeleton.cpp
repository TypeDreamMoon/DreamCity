// Copyright DreamMoon. All Rights Reserved.

#include "Algo/Reverse.h"
#include "Curve/GeneralPolygon2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "DreamCityPolygon.h"
#include "DreamCityRoof.h"

// A roof over any simple footprint, by its weighted straight skeleton. Time is height: each pitched edge's line moves in
// as the roof rises, by 1 / tan(pitch) for each unit up, and each gable stands. The wavefront -- the outline of what is
// still to be roofed at a height -- is followed from event to event: an edge shrunk to nothing (its neighbours meet), a
// reflex corner come onto another edge (the wavefront splits in two), two edges come together face to face (they zip
// into a ridge), and two edges come into one line that do not move together (a standing step between them). What each
// edge sweeps is its facet; where two facets meet, a ridge, a hip or a valley.
//
// Overhangs: the roof starts as low as the lowest eave over its overhang, every edge's line as far out as that puts it.
// That outline is grown out from the footprint as a wavefront too, edges moving out, so a notch narrower than its
// overhangs closes and an edge that turns round goes; the overhangs' outline -- each edge at its own -- is grown the same
// way, and each facet is what of it lies within that.

namespace DreamCityRoofSkeletonPrivate
{
	/** An edge of the wavefront: its line at height T is Normal . p = Line + Speed * T, Normal its inward unit normal. Face:
	 *  the footprint edge whose facet it sweeps, or Count + n for the n-th step between two that do not move together. */
	struct FWaveEdge
	{
		FVector2D Normal = FVector2D::ZeroVector;
		double Line = 0;
		double Speed = 0;
		int32 Face = INDEX_NONE;

		FVector2D Along() const
		{
			return FVector2D(Normal.Y, -Normal.X);
		}

		double LineAt(const double T) const
		{
			return Line + Speed * T;
		}
	};

	/** A corner of the wavefront: where it was when it was made, and how it moves; the wave edges ending and starting at it. */
	struct FWaveVertex
	{
		FVector2D Origin = FVector2D::ZeroVector;
		double Born = 0;
		FVector2D Velocity = FVector2D::ZeroVector;
		int32 Left = INDEX_NONE;
		int32 Right = INDEX_NONE;
		int32 Prev = INDEX_NONE;
		int32 Next = INDEX_NONE;
		int32 Node = INDEX_NONE;
		bool bAlive = true;
		bool bReflex = false;

		FVector2D At(const double T) const
		{
			return Origin + Velocity * (T - Born);
		}
	};

	/** A point of the skeleton, at the height the wavefront passed it. */
	struct FNode
	{
		FVector2D Point = FVector2D::ZeroVector;
		double Time = 0;
	};

	/** A line of the skeleton between two nodes, with the faces either side; reflex where a reflex corner traced it. */
	struct FArc
	{
		int32 From = INDEX_NONE;
		int32 To = INDEX_NONE;
		int32 Left = INDEX_NONE;
		int32 Right = INDEX_NONE;
		bool bReflex = false;
	};

	FVector2D InwardNormal(const FVector2D& From, const FVector2D& To)
	{
		const FVector2D Direction = (To - From).GetSafeNormal();
		return FVector2D(-Direction.Y, Direction.X);
	}

	bool IsGable(const FDreamCityRoofEdge& Edge)
	{
		return Edge.bGable || Edge.Pitch >= DreamCity::Roof::GablePitch;
	}

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	/** Where two wave edges' lines cross at height T; false where they are parallel. */
	bool Meet(const FWaveEdge& A, const FWaveEdge& B, const double T, FVector2D& Out)
	{
		const double Det = Cross(A.Normal, B.Normal);
		if (FMath::Abs(Det) < 1e-9)
		{
			return false;
		}
		const double Ra = A.LineAt(T);
		const double Rb = B.LineAt(T);
		Out = FVector2D((Ra * B.Normal.Y - A.Normal.Y * Rb) / Det, (A.Normal.X * Rb - Ra * B.Normal.X) / Det);
		return true;
	}

	/** How a corner between two wave edges moves; false where they are parallel and do not move together. */
	bool VelocityOf(const FWaveEdge& A, const FWaveEdge& B, FVector2D& Out)
	{
		const double Det = Cross(A.Normal, B.Normal);
		if (FMath::Abs(Det) < 1e-9)
		{
			if (FVector2D::DotProduct(A.Normal, B.Normal) > 0.0 && FMath::IsNearlyEqual(A.Speed, B.Speed, 1e-9))
			{
				Out = A.Normal * A.Speed;
				return true;
			}
			return false;
		}
		Out = FVector2D((A.Speed * B.Normal.Y - A.Normal.Y * B.Speed) / Det, (A.Normal.X * B.Speed - A.Speed * B.Normal.X) / Det);
		return true;
	}

	/** The skeleton of a wavefront, followed to its end. */
	class FSkeleton
	{
	public:
		TArray<FWaveEdge> Edges;
		TArray<FWaveVertex> Vertices;
		TArray<FNode> Nodes;
		TArray<FArc> Arcs;
		double Tolerance = 1e-6;
		/** The face the next standing step is given. */
		int32 NextFace = 0;

		int32 AddNode(const FVector2D& Point, const double Time)
		{
			// One node for one point at one height: what meets there meets at it.
			for (int32 Index = Nodes.Num() - 1; Index >= 0 && Nodes[Index].Time >= Time - Tolerance; --Index)
			{
				if (FMath::Abs(Nodes[Index].Time - Time) <= Tolerance && FVector2D::Distance(Nodes[Index].Point, Point) <= Tolerance * 10.0)
				{
					return Index;
				}
			}
			Nodes.Add({ Point, Time });
			return Nodes.Num() - 1;
		}

		/** A corner made at Point at height T between two wave edges; it stands where they do not move together. */
		int32 MakeVertex(const int32 Left, const int32 Right, const FVector2D& Point, const double T, const int32 Node)
		{
			FWaveVertex& Vertex = Vertices.AddDefaulted_GetRef();
			Vertex.Origin = Point;
			Vertex.Born = T;
			Vertex.Left = Left;
			Vertex.Right = Right;
			Vertex.Node = Node;
			Vertex.bReflex = Cross(Edges[Left].Along(), Edges[Right].Along()) < -1e-12;
			if (!VelocityOf(Edges[Left], Edges[Right], Vertex.Velocity))
			{
				Vertex.Velocity = FVector2D::ZeroVector;
			}
			return Vertices.Num() - 1;
		}

		void End(const int32 Vertex, const int32 Node)
		{
			FWaveVertex& Ended = Vertices[Vertex];
			if (Ended.Node != Node)
			{
				Arcs.Add({ Ended.Node, Node, Edges[Ended.Left].Face, Edges[Ended.Right].Face, Ended.bReflex });
			}
			Ended.bAlive = false;
		}

		void Seam(const int32 From, const int32 To, const int32 FaceA, const int32 FaceB)
		{
			if (From != To)
			{
				Arcs.Add({ From, To, FaceA, FaceB, false });
			}
		}

		TArray<int32> LoopOf(const int32 Start) const
		{
			TArray<int32> Loop;
			int32 Vertex = Start;
			do
			{
				Loop.Add(Vertex);
				Vertex = Vertices[Vertex].Next;
			}
			while (Vertex != Start && Vertex != INDEX_NONE && Loop.Num() <= Vertices.Num());
			return Loop;
		}

		static bool Parallel(const FWaveEdge& A, const FWaveEdge& B)
		{
			return FMath::Abs(Cross(A.Normal, B.Normal)) < 1e-9;
		}

		void Link(const int32 Before, const int32 Vertex, const int32 After)
		{
			Vertices[Vertex].Prev = Before;
			Vertices[Vertex].Next = After;
			Vertices[Before].Next = Vertex;
			Vertices[After].Prev = Vertex;
		}

		/**
		 * A corner between two edges in one line, the same way, that do not move together: a standing wall across the line
		 * there, each of them running along it, from the end of the one before to the start of the one after. Returns the
		 * corner where the wall starts.
		 */
		int32 Step(const int32 Vertex, const double T)
		{
			const FWaveVertex Here = Vertices[Vertex];
			const FWaveEdge& Before = Edges[Here.Left];
			const FWaveEdge& After = Edges[Here.Right];
			// The faster runs on ahead: the wall leads from the slower's end to it, or back.
			const FVector2D Across = After.Speed >= Before.Speed ? After.Normal : -After.Normal;
			FWaveEdge Wall;
			Wall.Normal = FVector2D(-Across.Y, Across.X);
			const FVector2D Point = Here.At(T);
			Wall.Line = FVector2D::DotProduct(Wall.Normal, Point);
			Wall.Face = NextFace++;
			const int32 WallEdge = Edges.Add(Wall);
			const int32 Node = AddNode(Point, T);
			End(Vertex, Node);
			const int32 First = MakeVertex(Here.Left, WallEdge, Point, T, Node);
			const int32 Second = MakeVertex(WallEdge, Here.Right, Point, T, Node);
			Link(Here.Prev, First, Second);
			Link(First, Second, Here.Next);
			return First;
		}

		/** A corner just made between two edges in one line: face to face they zip, the same way at two speeds they step. */
		int32 Settle(const int32 Vertex, const double T)
		{
			const FWaveEdge& A = Edges[Vertices[Vertex].Left];
			const FWaveEdge& B = Edges[Vertices[Vertex].Right];
			if (!Parallel(A, B))
			{
				return Vertex;
			}
			if (FVector2D::DotProduct(A.Normal, B.Normal) < 0.0)
			{
				return Zip(Vertex, T);
			}
			return FMath::IsNearlyEqual(A.Speed, B.Speed, 1e-9) ? Vertex : Step(Vertex, T);
		}

		/**
		 * A corner between two edges face to face on one line: the stretch where both run on from it is swept from both
		 * sides at once, a ridge between their facets; the corner goes on from where the shorter of them ends. Returns the
		 * corner that stands for it, or INDEX_NONE where the loop is used up.
		 */
		int32 Zip(int32 Vertex, const double T)
		{
			for (int32 Guard = 0; Guard < 1000; ++Guard)
			{
				const FWaveVertex Here = Vertices[Vertex];
				const FWaveEdge A = Edges[Here.Left];
				const FWaveEdge B = Edges[Here.Right];
				if (!Parallel(A, B))
				{
					return Vertex;
				}
				if (FVector2D::DotProduct(A.Normal, B.Normal) > 0.0)
				{
					return Settle(Vertex, T);
				}
				const int32 Before = Here.Prev;
				const int32 After = Here.Next;
				if (Before == After || Before == Vertex)
				{
					// Two corners on one line, the loop shut: what is left between them is the ridge.
					const int32 NodeA = AddNode(Vertices[Vertex].At(T), T);
					const int32 NodeB = AddNode(Vertices[Before].At(T), T);
					Seam(NodeA, NodeB, A.Face, B.Face);
					End(Vertex, NodeA);
					if (Before != Vertex)
					{
						End(Before, NodeB);
					}
					return INDEX_NONE;
				}
				const FVector2D Point = Here.At(T);
				const FVector2D Way = B.Along();
				const double ToBefore = FVector2D::DotProduct(Vertices[Before].At(T) - Point, -A.Along());
				const double ToAfter = FVector2D::DotProduct(Vertices[After].At(T) - Point, Way);
				const int32 HereNode = AddNode(Point, T);
				End(Vertex, HereNode);
				if (ToBefore <= ToAfter + Tolerance && ToAfter <= ToBefore + Tolerance)
				{
					// Both used up together: the corners at their ends meet.
					const int32 Far = AddNode(Vertices[Before].At(T), T);
					Seam(HereNode, Far, A.Face, B.Face);
					const int32 BeforeLeft = Vertices[Before].Left;
					const int32 AfterRight = Vertices[After].Right;
					const int32 Outer = Vertices[Before].Prev;
					const int32 Beyond = Vertices[After].Next;
					End(Before, Far);
					End(After, Far);
					if (Outer == After || Beyond == Before)
					{
						return INDEX_NONE;
					}
					const int32 Made = MakeVertex(BeforeLeft, AfterRight, Vertices[Before].At(T), T, Far);
					Link(Outer, Made, Beyond);
					Vertex = Made;
					continue;
				}
				if (ToBefore < ToAfter)
				{
					// The edge before is used up: its corner goes on along the one after.
					const int32 Far = AddNode(Vertices[Before].At(T), T);
					Seam(HereNode, Far, A.Face, B.Face);
					const int32 BeforeLeft = Vertices[Before].Left;
					const int32 Outer = Vertices[Before].Prev;
					End(Before, Far);
					const int32 Made = MakeVertex(BeforeLeft, Here.Right, Vertices[Before].At(T), T, Far);
					Link(Outer, Made, After);
					Vertex = Made;
				}
				else
				{
					const int32 Far = AddNode(Vertices[After].At(T), T);
					Seam(HereNode, Far, A.Face, B.Face);
					const int32 AfterRight = Vertices[After].Right;
					const int32 Beyond = Vertices[After].Next;
					End(After, Far);
					const int32 Made = MakeVertex(Here.Left, AfterRight, Vertices[After].At(T), T, Far);
					Link(Before, Made, Beyond);
					Vertex = Made;
				}
			}
			return INDEX_NONE;
		}

		/** A loop shrunk to nothing -- two corners, or no area -- ends where it is: its edges' last stretches are ridges. */
		bool CloseIfDone(const int32 Start, const double T)
		{
			if (Start == INDEX_NONE || !Vertices[Start].bAlive)
			{
				return true;
			}
			const TArray<int32> Loop = LoopOf(Start);
			double Area = 0.0;
			double Size = 0.0;
			for (int32 Index = 0; Index < Loop.Num(); ++Index)
			{
				const FVector2D A = Vertices[Loop[Index]].At(T);
				const FVector2D B = Vertices[Loop[(Index + 1) % Loop.Num()]].At(T);
				Area += Cross(A, B);
				Size = FMath::Max(Size, FVector2D::Distance(A, B));
			}
			if (Loop.Num() > 2 && FMath::Abs(Area) * 0.5 > Tolerance * FMath::Max(Size, 1.0))
			{
				return false;
			}
			TArray<int32> LoopNodes;
			for (const int32 Vertex : Loop)
			{
				LoopNodes.Add(AddNode(Vertices[Vertex].At(T), T));
			}
			// Folded flat, each edge lies on others running the other way: where two do, a ridge between their facets.
			for (int32 First = 0; First < Loop.Num(); ++First)
			{
				const FWaveEdge& A = Edges[Vertices[Loop[First]].Right];
				const FVector2D FromA = Vertices[Loop[First]].At(T);
				const FVector2D ToA = Vertices[Loop[(First + 1) % Loop.Num()]].At(T);
				const FVector2D Way = A.Along();
				const double Length = FVector2D::DotProduct(ToA - FromA, Way);
				if (Length <= Tolerance)
				{
					continue;
				}
				for (int32 Second = First + 1; Second < Loop.Num(); ++Second)
				{
					const FWaveEdge& B = Edges[Vertices[Loop[Second]].Right];
					if (!Parallel(A, B) || FVector2D::DotProduct(A.Normal, B.Normal) > 0.0)
					{
						continue;
					}
					const FVector2D FromB = Vertices[Loop[Second]].At(T);
					const FVector2D ToB = Vertices[Loop[(Second + 1) % Loop.Num()]].At(T);
					if (FMath::Abs(Cross(Way, FromB - FromA)) > Tolerance * 10.0)
					{
						continue;
					}
					const double Low = FMath::Max(0.0, FVector2D::DotProduct(ToB - FromA, Way));
					const double High = FMath::Min(Length, FVector2D::DotProduct(FromB - FromA, Way));
					if (High - Low > Tolerance)
					{
						Seam(AddNode(FromA + Way * Low, T), AddNode(FromA + Way * High, T), A.Face, B.Face);
					}
				}
			}
			for (int32 Index = 0; Index < Loop.Num(); ++Index)
			{
				End(Loop[Index], LoopNodes[Index]);
			}
			return true;
		}

		/**
		 * Follows the wavefront from height Start until every loop of it is done -- or, given Until, to there, what is left
		 * of it standing; false where it could not.
		 */
		bool Run(const double Start, const double Until = TNumericLimits<double>::Max())
		{
			const bool bToEnd = Until == TNumericLimits<double>::Max();
			double Now = Start;
			const int32 Limit = 64 * FMath::Max(Vertices.Num(), 4) * FMath::Max(Vertices.Num(), 4);
			for (int32 Step = 0; Step < Limit; ++Step)
			{
				// The first event of all: an edge shrunk away, or a reflex corner come onto another edge of its loop.
				double Best = TNumericLimits<double>::Max();
				int32 Kind = 0;
				int32 Which = INDEX_NONE;
				int32 Onto = INDEX_NONE;
				bool bAny = false;
				for (int32 Vertex = 0; Vertex < Vertices.Num(); ++Vertex)
				{
					const FWaveVertex& Here = Vertices[Vertex];
					if (!Here.bAlive)
					{
						continue;
					}
					bAny = true;
					const FWaveVertex& Next = Vertices[Here.Next];
					const FVector2D Along = Edges[Here.Right].Along();
					const double Length = FVector2D::DotProduct(Next.At(Now) - Here.At(Now), Along);
					const double Rate = FVector2D::DotProduct(Next.Velocity - Here.Velocity, Along);
					if (Rate < -1e-12)
					{
						// An edge shrinking away wins a tie with a corner coming onto an edge.
						const double When = Now + FMath::Max(Length, 0.0) / -Rate;
						if (When < Best - Tolerance || (When <= Best + Tolerance && Kind == 2))
						{
							Best = When;
							Kind = 1;
							Which = Vertex;
						}
					}
					if (!Here.bReflex)
					{
						continue;
					}
					// Each edge of its loop but its own two.
					int32 Other = Here.Next;
					for (int32 Guard = 0; Other != Vertex && Guard <= Vertices.Num(); ++Guard, Other = Vertices[Other].Next)
					{
						const FWaveVertex& From = Vertices[Other];
						const int32 Edge = From.Right;
						if (Edge == Here.Left || Edge == Here.Right || Other == Vertex || From.Next == Vertex)
						{
							continue;
						}
						const FWaveEdge& Line = Edges[Edge];
						// How fast the corner closes on the edge's line, from the inside it is on.
						const double Closing = FVector2D::DotProduct(Line.Normal, Here.Velocity) - Line.Speed;
						if (Closing >= -1e-12)
						{
							continue;
						}
						const double When = (Line.Line - FVector2D::DotProduct(Line.Normal, Here.Origin) + FVector2D::DotProduct(Line.Normal, Here.Velocity) * Here.Born) / Closing;
						if (When < Now - Tolerance || When >= Best - Tolerance)
						{
							continue;
						}
						const double At = FMath::Max(When, Now);
						const FVector2D Hit = Here.At(At);
						const FVector2D A = From.At(At);
						const FVector2D B = Vertices[From.Next].At(At);
						const double Param = FVector2D::DotProduct(Hit - A, Line.Along());
						const double Span = FVector2D::DotProduct(B - A, Line.Along());
						// Onto the edge, its ends too: a corner coming onto another corner splits there.
						if (Param < -Tolerance || Param > Span + Tolerance)
						{
							continue;
						}
						Best = At;
						Kind = 2;
						Which = Vertex;
						Onto = Other;
					}
				}
				if (!bAny)
				{
					return true;
				}
				if (Kind == 0 || Best > Until)
				{
					// Grown out as far as asked; or, followed to the end, nothing left that moves -- a loop of gables -- or
					// nothing that ever meets: no roof to be had.
					return !bToEnd;
				}
				Now = FMath::Max(Best, Now);

				if (Kind == 1)
				{
					const int32 Here = Which;
					const int32 Next = Vertices[Here].Next;
					const FVector2D Point = (Vertices[Here].At(Now) + Vertices[Next].At(Now)) * 0.5;
					const int32 Node = AddNode(Point, Now);
					const int32 Before = Vertices[Here].Prev;
					const int32 After = Vertices[Next].Next;
					const int32 Left = Vertices[Here].Left;
					const int32 Right = Vertices[Next].Right;
					End(Here, Node);
					End(Next, Node);
					if (Before == Next || After == Here)
					{
						// The last two corners met: done.
						continue;
					}
					if (Before == After)
					{
						// A triangle shrunk to its last corner.
						End(Before, Node);
						continue;
					}
					const int32 Made = MakeVertex(Left, Right, Point, Now, Node);
					Link(Before, Made, After);
					CloseIfDone(Settle(Made, Now), Now);
				}
				else
				{
					// The reflex corner splits the edge it came onto, and the loop with it.
					const int32 Here = Which;
					const int32 From = Onto;
					const int32 To = Vertices[From].Next;
					const int32 Edge = Vertices[From].Right;
					const FVector2D Point = Vertices[Here].At(Now);
					const int32 Node = AddNode(Point, Now);
					const int32 Before = Vertices[Here].Prev;
					const int32 After = Vertices[Here].Next;
					const int32 Left = Vertices[Here].Left;
					const int32 Right = Vertices[Here].Right;
					End(Here, Node);
					const int32 First = MakeVertex(Left, Edge, Point, Now, Node);
					const int32 Second = MakeVertex(Edge, Right, Point, Now, Node);
					Link(Before, First, To);
					Link(From, Second, After);
					const int32 FirstStands = Settle(First, Now);
					const int32 SecondStands = Settle(Second, Now);
					CloseIfDone(FirstStands, Now);
					CloseIfDone(SecondStands, Now);
				}
			}
			return false;
		}
	};

	/** An outline grown out of a footprint: its corners counter-clockwise, the edges ending and starting at each, and every
	 *  edge it had, those it made between two that moved apart in one line last, as seen from outside. */
	struct FGrown
	{
		TArray<FVector2D> Points;
		TArray<int32> Before;
		TArray<int32> After;
		TArray<FWaveEdge> Edges;
	};

	/**
	 * Grows a loop of edges out, each by its own distance, as a wavefront: Starts[i] is where edge i starts, its line through
	 * it. It is the wavefront of what lies outside, followed until each edge has gone its distance -- an edge that turns
	 * round goes, a notch whose sides come together closes, a step stands between two edges in a line that move apart --
	 * and the loop round all of it is the outline. False where nothing is left of it.
	 */
	bool GrowOut(const TArray<FWaveEdge>& Edges, const TArray<FVector2D>& Starts, const TArray<double>& Distances, const double Tolerance, int32& NextFace, FGrown& Out)
	{
		const int32 Num = Edges.Num();
		FSkeleton Outside;
		Outside.Tolerance = Tolerance;
		Outside.NextFace = NextFace;
		// Seen from outside each edge runs the other way, moving in as it moves out from the footprint, over the time 0 to 1.
		for (int32 Edge = 0; Edge < Num; ++Edge)
		{
			FWaveEdge Turned = Edges[Edge];
			Turned.Normal = -Edges[Edge].Normal;
			Turned.Line = -FVector2D::DotProduct(Edges[Edge].Normal, Starts[Edge]);
			Turned.Speed = Distances[Edge];
			Outside.Edges.Add(Turned);
		}
		for (int32 Edge = 0; Edge < Num; ++Edge)
		{
			const int32 Node = Outside.AddNode(Starts[Edge], 0.0);
			Outside.MakeVertex(Edge, (Edge + Num - 1) % Num, Starts[Edge], 0.0, Node);
		}
		for (int32 Edge = 0; Edge < Num; ++Edge)
		{
			Outside.Vertices[Edge].Next = (Edge + Num - 1) % Num;
			Outside.Vertices[Edge].Prev = (Edge + 1) % Num;
		}
		for (int32 Edge = 0; Edge < Num; ++Edge)
		{
			const FWaveVertex& Corner = Outside.Vertices[Edge];
			if (FSkeleton::Parallel(Outside.Edges[Corner.Left], Outside.Edges[Corner.Right]))
			{
				// Turning round on itself is a needle, not a footprint; in one line, two that move apart step.
				if (FVector2D::DotProduct(Outside.Edges[Corner.Left].Normal, Outside.Edges[Corner.Right].Normal) < 0.0)
				{
					return false;
				}
				Outside.Settle(Edge, 0.0);
			}
		}
		if (!Outside.Run(0.0, 1.0))
		{
			return false;
		}

		// The loop round all of it: of what is left, the largest, counter-clockwise as the footprint goes.
		TSet<int32> Seen;
		TArray<int32> Best;
		double BestArea = 0.0;
		for (int32 Vertex = 0; Vertex < Outside.Vertices.Num(); ++Vertex)
		{
			if (!Outside.Vertices[Vertex].bAlive || Seen.Contains(Vertex))
			{
				continue;
			}
			const TArray<int32> Loop = Outside.LoopOf(Vertex);
			Seen.Append(Loop);
			double Area = 0.0;
			for (int32 Index = 0; Index < Loop.Num(); ++Index)
			{
				Area -= Cross(Outside.Vertices[Loop[Index]].At(1.0), Outside.Vertices[Loop[(Index + 1) % Loop.Num()]].At(1.0)) * 0.5;
			}
			if (Area > BestArea)
			{
				BestArea = Area;
				Best = Loop;
			}
		}
		if (Best.Num() < 3)
		{
			return false;
		}
		Out = FGrown();
		for (int32 Index = Best.Num() - 1; Index >= 0; --Index)
		{
			const FWaveVertex& Corner = Outside.Vertices[Best[Index]];
			Out.Points.Add(Corner.At(1.0));
			Out.Before.Add(Corner.Right);
			Out.After.Add(Corner.Left);
		}
		Out.Edges = Outside.Edges;
		NextFace = Outside.NextFace;
		return true;
	}

	/** One facet's outline walked round from its eave: the arcs either side of it, the facet kept on the left. Points in the
	 *  plane it is walked in -- plan for a slope, along the eave and up for a wall. */
	bool WalkFace(const FSkeleton& Skeleton, const int32 Face, const int32 StartNode, const int32 GoalNode, const TFunctionRef<FVector2D(int32)> Project, TArray<int32>& OutNodes)
	{
		TArray<int32> Candidates;
		for (int32 Arc = 0; Arc < Skeleton.Arcs.Num(); ++Arc)
		{
			const FArc& Each = Skeleton.Arcs[Arc];
			if (Each.Left == Face || Each.Right == Face)
			{
				Candidates.Add(Arc);
			}
		}
		TArray<bool> Used;
		Used.Init(false, Candidates.Num());
		OutNodes.Reset();
		OutNodes.Add(GoalNode);
		OutNodes.Add(StartNode);
		int32 Previous = GoalNode;
		int32 Current = StartNode;
		for (int32 Guard = 0; Guard <= Candidates.Num() && Current != GoalNode; ++Guard)
		{
			const FVector2D Back = (Project(Previous) - Project(Current)).GetSafeNormal();
			int32 Pick = INDEX_NONE;
			double PickAngle = TNumericLimits<double>::Max();
			int32 PickNode = INDEX_NONE;
			for (int32 Index = 0; Index < Candidates.Num(); ++Index)
			{
				if (Used[Index])
				{
					continue;
				}
				const FArc& Arc = Skeleton.Arcs[Candidates[Index]];
				const int32 Other = Arc.From == Current ? Arc.To : Arc.To == Current ? Arc.From : INDEX_NONE;
				if (Other == INDEX_NONE)
				{
					continue;
				}
				const FVector2D Out = (Project(Other) - Project(Current)).GetSafeNormal();
				// Clockwise from the way back: the facet on the left.
				double Angle = FMath::Atan2(Cross(Out, Back), FVector2D::DotProduct(Back, Out));
				if (Angle <= 1e-9)
				{
					Angle += 2.0 * UE_DOUBLE_PI;
				}
				if (Angle < PickAngle)
				{
					PickAngle = Angle;
					Pick = Index;
					PickNode = Other;
				}
			}
			if (Pick == INDEX_NONE)
			{
				return false;
			}
			Used[Pick] = true;
			Previous = Current;
			Current = PickNode;
			if (Current != GoalNode)
			{
				OutNodes.Add(Current);
			}
		}
		return Current == GoalNode;
	}

	/** Where a segment from A to B is inside a polygon: the parameter intervals, in order. */
	TArray<TPair<double, double>> InsideOf(TArrayView<const FVector2D> Polygon, const FVector2D& A, const FVector2D& B)
	{
		TArray<double> Cuts = { 0.0, 1.0 };
		const FVector2D Way = B - A;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D P = Polygon[Index];
			const FVector2D Q = Polygon[(Index + 1) % Polygon.Num()];
			const double Denominator = Cross(Way, Q - P);
			if (FMath::Abs(Denominator) < 1e-12)
			{
				continue;
			}
			const double Along = Cross(P - A, Q - P) / Denominator;
			const double Across = Cross(P - A, Way) / Denominator;
			if (Along > 0.0 && Along < 1.0 && Across >= 0.0 && Across <= 1.0)
			{
				Cuts.Add(Along);
			}
		}
		Cuts.Sort();
		TArray<TPair<double, double>> Inside;
		for (int32 Index = 0; Index + 1 < Cuts.Num(); ++Index)
		{
			if (Cuts[Index + 1] - Cuts[Index] < 1e-9)
			{
				continue;
			}
			const FVector2D Middle = A + Way * ((Cuts[Index] + Cuts[Index + 1]) * 0.5);
			if (DreamCity::Polygon::Contains(Polygon, Middle))
			{
				if (!Inside.IsEmpty() && FMath::IsNearlyEqual(Inside.Last().Value, Cuts[Index], 1e-9))
				{
					Inside.Last().Value = Cuts[Index + 1];
				}
				else
				{
					Inside.Emplace(Cuts[Index], Cuts[Index + 1]);
				}
			}
		}
		return Inside;
	}

	/** What of a polygon lies within another: its pieces, counter-clockwise. */
	TArray<TArray<FVector2D>> Within(const TArray<FVector2D>& Polygon, const TArray<FVector2D>& Bound)
	{
		const auto General = [](TArray<FVector2D> Points)
		{
			if (DreamCity::Polygon::SignedArea(Points) < 0.0)
			{
				Algo::Reverse(Points);
			}
			return UE::Geometry::FGeneralPolygon2d(UE::Geometry::FPolygon2d(Points));
		};
		const UE::Geometry::FGeneralPolygon2d Subject = General(Polygon);
		const UE::Geometry::FGeneralPolygon2d Clip = General(Bound);
		TArray<UE::Geometry::FGeneralPolygon2d> Pieces;
		UE::Geometry::PolygonsIntersection(MakeArrayView(&Subject, 1), MakeArrayView(&Clip, 1), Pieces);
		TArray<TArray<FVector2D>> Out;
		for (const UE::Geometry::FGeneralPolygon2d& Each : Pieces)
		{
			TArray<FVector2D>& Part = Out.AddDefaulted_GetRef();
			for (const FVector2D& Point : Each.GetOuter().GetVertices())
			{
				Part.Emplace(Point.X, Point.Y);
			}
			if (DreamCity::Polygon::SignedArea(Part) < 0.0)
			{
				Algo::Reverse(Part);
			}
		}
		return Out;
	}

	void DropCollinear(TArray<FVector>& Points)
	{
		for (int32 Index = 1; Index + 1 < Points.Num();)
		{
			const FVector In = Points[Index] - Points[Index - 1];
			const FVector Out = Points[Index + 1] - Points[Index];
			const bool bRepeated = In.SizeSquared() < 1e-18;
			if (bRepeated || (FVector::CrossProduct(In, Out).Size() <= 1e-9 * FMath::Max(1.0, In.Size() * Out.Size()) && FVector::DotProduct(In, Out) > 0))
			{
				Points.RemoveAt(Index);
			}
			else
			{
				++Index;
			}
		}
	}
}

namespace DreamCity::Roof
{
	using namespace DreamCityRoofSkeletonPrivate;

	FDreamCityRoofResult SolveBySkeleton(const TArrayView<const FVector2D> Polygon, const TArrayView<const FDreamCityRoofEdge> RoofEdges)
	{
		FDreamCityRoofResult Result;
		const int32 Count = Polygon.Num();
		if (Count < 3 || RoofEdges.Num() != Count || DreamCity::Polygon::SignedArea(Polygon) <= 1e-6)
		{
			Result.Fallback = EDreamCityRoofFallback::Degenerate;
			return Result;
		}
		FDreamCityTrackedPolygon Footprint;
		Footprint.Points = TArray<FVector2D>(Polygon.GetData(), Count);
		TArray<double> Inward;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			Footprint.Edges.Add(Edge);
			Inward.Add(-RoofEdges[Edge].Overhang);
		}
		FDreamCityTrackedPolygon FlatDomain;
		if (!DreamCity::Polygon::Offset(Footprint, Inward, FlatDomain))
		{
			FlatDomain = Footprint;
		}
		const auto Flat = [&Result, &FlatDomain](const EDreamCityRoofFallback Why)
		{
			Result = FDreamCityRoofResult();
			Result.Fallback = Why;
			Result.bFlat = true;
			FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
			for (const FVector2D& Point : FlatDomain.Points)
			{
				Face.Points.Emplace(Point.X, Point.Y, 0.0);
			}
			Face.Normal = FVector::UpVector;
			return Result;
		};

		// Each edge's line, slope and speed: a pitched edge moves in as the roof rises; a gable stands at its overhang.
		TArray<FVector2D> Normals;
		TArray<double> Lines;
		TArray<double> Tans;
		bool bPitched = false;
		double Start = 0.0;
		FBox2D Bounds(ForceInit);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			Bounds += Polygon[Edge];
			Normals.Add(InwardNormal(Polygon[Edge], Polygon[(Edge + 1) % Count]));
			Lines.Add(FVector2D::DotProduct(Normals.Last(), Polygon[Edge]));
			const bool bGable = IsGable(RoofEdges[Edge]);
			Tans.Add(bGable ? 0.0 : FMath::Tan(FMath::DegreesToRadians(RoofEdges[Edge].Pitch)));
			if (!bGable)
			{
				if (Tans.Last() <= 0.0)
				{
					// A level edge holds the whole roof at the eave.
					return Flat(EDreamCityRoofFallback::None);
				}
				bPitched = true;
				Start = FMath::Min(Start, -RoofEdges[Edge].Overhang * Tans.Last());
			}
		}
		if (!bPitched)
		{
			return Flat(EDreamCityRoofFallback::NoPitchedEdge);
		}
		const double Scale = FMath::Max(Bounds.GetSize().GetMax(), 1.0);

		FSkeleton Skeleton;
		Skeleton.Tolerance = Scale * 1e-9 + 1e-7;
		Skeleton.NextFace = Count;
		const auto WaveOf = [&](const int32 Edge)
		{
			FWaveEdge Wave;
			Wave.Normal = Normals[Edge];
			const bool bGable = IsGable(RoofEdges[Edge]);
			Wave.Speed = bGable ? 0.0 : 1.0 / Tans[Edge];
			Wave.Line = bGable ? Lines[Edge] - RoofEdges[Edge].Overhang : Lines[Edge];
			Wave.Face = Edge;
			return Wave;
		};
		const auto MovesWith = [&](const FWaveEdge& A, const FWaveEdge& B)
		{
			return FVector2D::DotProduct(A.Normal, B.Normal) > 1.0 - 1e-12 && FMath::IsNearlyEqual(A.Speed, B.Speed, 1e-12)
				&& FMath::IsNearlyEqual(A.Line, B.Line, Skeleton.Tolerance);
		};

		// The wave edges in order round the footprint: one for each run of edges in a line that move together, named after
		// its smallest edge, and where it starts on the footprint.
		int32 First = 0;
		while (First < Count && MovesWith(WaveOf((First + Count - 1) % Count), WaveOf(First)))
		{
			++First;
		}
		if (First == Count)
		{
			return Flat(EDreamCityRoofFallback::Degenerate);
		}
		TArray<FVector2D> WaveStarts;
		for (int32 Step = 0; Step < Count; ++Step)
		{
			const int32 Edge = (First + Step) % Count;
			const FWaveEdge Wave = WaveOf(Edge);
			if (!Skeleton.Edges.IsEmpty() && MovesWith(Skeleton.Edges.Last(), Wave))
			{
				Skeleton.Edges.Last().Face = FMath::Min(Skeleton.Edges.Last().Face, Edge);
				continue;
			}
			Skeleton.Edges.Add(Wave);
			WaveStarts.Add(Polygon[Edge]);
		}
		const int32 NumWaves = Skeleton.Edges.Num();
		if (NumWaves < 3)
		{
			return Flat(EDreamCityRoofFallback::Degenerate);
		}

		// The outline the roof starts from, each wave edge as far out as Start puts it -- a gable at its overhang -- grown
		// out from the footprint; and the overhangs' outline, each edge at its own, that the roof is cut to.
		TArray<FWaveEdge> AtFootprint;
		TArray<double> ToStart;
		for (const FWaveEdge& Wave : Skeleton.Edges)
		{
			FWaveEdge& Each = AtFootprint.Add_GetRef(Wave);
			Each.Line = Lines[Wave.Face];
			ToStart.Add(FMath::Max(Each.Line - Wave.LineAt(Start), 0.0));
		}
		FGrown Started;
		if (!GrowOut(AtFootprint, WaveStarts, ToStart, Skeleton.Tolerance, Skeleton.NextFace, Started))
		{
			return Flat(EDreamCityRoofFallback::Concave);
		}
		TArray<FWaveEdge> Eaves;
		TArray<double> ToEave;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			FWaveEdge& Eave = Eaves.AddDefaulted_GetRef();
			Eave.Normal = Normals[Edge];
			Eave.Line = Lines[Edge];
			Eave.Face = Edge;
			ToEave.Add(FMath::Max(RoofEdges[Edge].Overhang, 0.0));
		}
		FGrown Eaved;
		int32 EaveFaces = Count;
		if (!GrowOut(Eaves, Footprint.Points, ToEave, Skeleton.Tolerance, EaveFaces, Eaved))
		{
			return Flat(EDreamCityRoofFallback::Concave);
		}
		const TArray<FVector2D>& Domain = Eaved.Points;
		const double DomainArea = DreamCity::Polygon::SignedArea(Domain);
		if (DomainArea <= 1e-6)
		{
			return Flat(EDreamCityRoofFallback::Concave);
		}

		// The steps the growing made stand in the wavefront too.
		for (int32 Extra = NumWaves; Extra < Started.Edges.Num(); ++Extra)
		{
			FWaveEdge Wall = Started.Edges[Extra];
			Wall.Normal = -Wall.Normal;
			Wall.Line = -Wall.Line;
			Wall.Speed = 0.0;
			Skeleton.Edges.Add(Wall);
		}
		const int32 NumCorners = Started.Points.Num();
		TArray<int32> CornerNodes;
		for (int32 Corner = 0; Corner < NumCorners; ++Corner)
		{
			const int32 Node = Skeleton.AddNode(Started.Points[Corner], Start);
			CornerNodes.Add(Node);
			Skeleton.MakeVertex(Started.Before[Corner], Started.After[Corner], Started.Points[Corner], Start, Node);
		}
		for (int32 Corner = 0; Corner < NumCorners; ++Corner)
		{
			Skeleton.Vertices[Corner].Prev = (Corner + NumCorners - 1) % NumCorners;
			Skeleton.Vertices[Corner].Next = (Corner + 1) % NumCorners;
		}
		for (int32 Corner = 0; Corner < NumCorners; ++Corner)
		{
			if (Skeleton.Vertices[Corner].bAlive)
			{
				Skeleton.Settle(Corner, Start);
			}
		}
		if (!Skeleton.Run(Start))
		{
			return Flat(EDreamCityRoofFallback::Concave);
		}

		// The facets: each walked from the end of its stretch of the outline round to its start, and what of it lies
		// within the overhangs.
		const auto SlopeHeight = [&](const int32 Edge, const FVector2D& Point)
		{
			return Tans[Edge] * (FVector2D::DotProduct(Normals[Edge], Point) - Lines[Edge]);
		};
		struct FFacet
		{
			FDreamCityRoofFace Face;
			TArray<FVector2D> Plan;
		};
		TArray<FFacet> Facets;
		double Covered = 0.0;
		const auto Plan = [&Skeleton](const int32 Node) { return Skeleton.Nodes[Node].Point; };
		for (int32 Corner = 0; Corner < NumCorners; ++Corner)
		{
			const int32 Face = Skeleton.Edges[Started.After[Corner]].Face;
			if (Face >= Count || IsGable(RoofEdges[Face]))
			{
				continue;
			}
			TArray<int32> Walked;
			if (!WalkFace(Skeleton, Face, CornerNodes[(Corner + 1) % NumCorners], CornerNodes[Corner], Plan, Walked))
			{
				return Flat(EDreamCityRoofFallback::Concave);
			}
			TArray<FVector2D> Swept;
			for (const int32 Node : Walked)
			{
				Swept.Add(Skeleton.Nodes[Node].Point);
			}
			if (Swept.Num() < 3 || DreamCity::Polygon::SignedArea(Swept) <= 1e-6)
			{
				continue;
			}
			for (TArray<FVector2D>& Piece : Within(Swept, Domain))
			{
				FDreamCityTrackedPolygon Kept;
				Kept.Points = MoveTemp(Piece);
				Kept.Edges.Init(INDEX_NONE, Kept.Points.Num());
				DreamCity::Polygon::Clean(Kept);
				const double Area = Kept.Num() >= 3 ? DreamCity::Polygon::SignedArea(Kept.Points) : 0.0;
				if (Area <= 1e-6)
				{
					continue;
				}
				Covered += Area;
				FFacet& Out = Facets.AddDefaulted_GetRef();
				Out.Face.Edge = Face;
				Out.Face.Normal = FVector(-Tans[Face] * Normals[Face].X, -Tans[Face] * Normals[Face].Y, 1.0).GetSafeNormal();
				for (const FVector2D& Point : Kept.Points)
				{
					Out.Face.Points.Emplace(Point.X, Point.Y, SlopeHeight(Face, Point));
				}
				Out.Plan = MoveTemp(Kept.Points);
			}
		}
		// The facets cover the overhangs' outline, or the skeleton went wrong.
		if (Facets.IsEmpty() || FMath::Abs(Covered - DomainArea) > 0.005 * DomainArea + 1.0)
		{
			return Flat(EDreamCityRoofFallback::Concave);
		}
		Facets.StableSort([](const FFacet& A, const FFacet& B) { return A.Face.Edge < B.Face.Edge; });
		for (const FFacet& Facet : Facets)
		{
			Result.Faces.Add(Facet.Face);
		}

		// The lines where two facets meet, within the overhangs: ridges level, hips over convex corners, valleys over reflex.
		const auto IsSlope = [&](const int32 Face) { return Face >= 0 && Face < Count && !IsGable(RoofEdges[Face]); };
		for (const FArc& Arc : Skeleton.Arcs)
		{
			if (!IsSlope(Arc.Left) || !IsSlope(Arc.Right) || Arc.Left == Arc.Right)
			{
				continue;
			}
			const int32 EdgeA = FMath::Min(Arc.Left, Arc.Right);
			const int32 EdgeB = FMath::Max(Arc.Left, Arc.Right);
			if (FVector2D::DotProduct(Normals[EdgeA], Normals[EdgeB]) > 1.0 - 1e-12 && FMath::IsNearlyEqual(Tans[EdgeA], Tans[EdgeB], 1e-12)
				&& FMath::IsNearlyEqual(Lines[EdgeA], Lines[EdgeB], Skeleton.Tolerance))
			{
				continue;
			}
			const FVector2D A = Skeleton.Nodes[Arc.From].Point;
			const FVector2D B = Skeleton.Nodes[Arc.To].Point;
			for (const TPair<double, double>& Span : InsideOf(Domain, A, B))
			{
				const FVector2D From = A + (B - A) * Span.Key;
				const FVector2D To = A + (B - A) * Span.Value;
				FDreamCityRoofLine& Line = Result.Lines.AddDefaulted_GetRef();
				Line.A = FVector(From.X, From.Y, SlopeHeight(EdgeA, From));
				Line.B = FVector(To.X, To.Y, SlopeHeight(EdgeA, To));
				Line.EdgeA = EdgeA;
				Line.EdgeB = EdgeB;
				const double Rise = FMath::Abs(Line.A.Z - Line.B.Z);
				Line.Kind = Rise <= 1e-6 * FMath::Max(1.0, FVector::Distance(Line.A, Line.B)) ? EDreamCityRoofLineKind::Ridge
					: Arc.bReflex ? EDreamCityRoofLineKind::Valley : EDreamCityRoofLineKind::Hip;
			}
		}

		// Steps: where the roof stands at two heights either side of a standing wall, the wall between them, facing the
		// lower side, from it up to the higher.
		const double Hair = Skeleton.Tolerance * 100.0 + 1e-3;
		for (const FWaveEdge& Wall : Skeleton.Edges)
		{
			if (Wall.Face < Count)
			{
				continue;
			}
			// Its stretch: as far along its line as the corners on it went.
			const FVector2D Way = Wall.Along();
			const FVector2D Base = Wall.Normal * Wall.Line;
			double Low = TNumericLimits<double>::Max();
			double High = TNumericLimits<double>::Lowest();
			for (const FArc& Arc : Skeleton.Arcs)
			{
				if (Arc.Left != Wall.Face && Arc.Right != Wall.Face)
				{
					continue;
				}
				for (const int32 Node : { Arc.From, Arc.To })
				{
					const double At = FVector2D::DotProduct(Skeleton.Nodes[Node].Point - Base, Way);
					Low = FMath::Min(Low, At);
					High = FMath::Max(High, At);
				}
			}
			if (!(High - Low > Hair))
			{
				continue;
			}
			const FVector2D From = Base + Way * Low;
			const FVector2D To = Base + Way * High;
			// The facets either side, a hair off the line, each as a stretch of it and its heights at either end.
			struct FSpan
			{
				double A;
				double B;
				double HeightA;
				double HeightB;
			};
			TArray<FSpan> Sides[2];
			TArray<double> Params = { 0.0, 1.0 };
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector2D Off = Wall.Normal * (Side == 0 ? Hair : -Hair);
				for (const FFacet& Facet : Facets)
				{
					for (const TPair<double, double>& Span : InsideOf(Facet.Plan, From + Off, To + Off))
					{
						Sides[Side].Add({ Span.Key, Span.Value, SlopeHeight(Facet.Face.Edge, From + (To - From) * Span.Key),
							SlopeHeight(Facet.Face.Edge, From + (To - From) * Span.Value) });
						Params.Add(Span.Key);
						Params.Add(Span.Value);
					}
				}
			}
			Params.Sort();
			// Over each stretch between those ends, both sides' heights at its ends, from the facet over its middle.
			const auto HeightOn = [](const TArray<FSpan>& Spans, const double Middle, const double At, double& Out)
			{
				for (const FSpan& Span : Spans)
				{
					if (Middle >= Span.A && Middle <= Span.B && Span.B - Span.A > 1e-12)
					{
						Out = Span.HeightA + (Span.HeightB - Span.HeightA) * (At - Span.A) / (Span.B - Span.A);
						return true;
					}
				}
				return false;
			};
			// Runs of stretches where one side stands higher all along: a wall each.
			TArray<FVector> Bottom;
			TArray<FVector> Top;
			int32 Facing = 0;
			const auto Close = [&]()
			{
				if (Bottom.Num() >= 2)
				{
					FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
					Face.bGable = true;
					// Facing the lower side, its bottom along the way that keeps it counter-clockwise from there.
					const FVector2D Out = Facing > 0 ? -Wall.Normal : Wall.Normal;
					Face.Normal = FVector(Out.X, Out.Y, 0.0);
					const bool bAlong = FVector2D::DotProduct(FVector2D(-Out.Y, Out.X), Way) > 0.0;
					if (!bAlong)
					{
						Algo::Reverse(Bottom);
						Algo::Reverse(Top);
					}
					Face.Points = Bottom;
					for (int32 Index = Top.Num() - 1; Index >= 0; --Index)
					{
						Face.Points.Add(Top[Index]);
					}
				}
				Bottom.Reset();
				Top.Reset();
				Facing = 0;
			};
			for (int32 Index = 0; Index + 1 < Params.Num(); ++Index)
			{
				const double A = Params[Index];
				const double B = Params[Index + 1];
				if (B - A < 1e-9)
				{
					continue;
				}
				const double Middle = (A + B) * 0.5;
				double PlusA = 0.0;
				double PlusB = 0.0;
				double MinusA = 0.0;
				double MinusB = 0.0;
				const bool bBoth = HeightOn(Sides[0], Middle, A, PlusA) && HeightOn(Sides[0], Middle, B, PlusB)
					&& HeightOn(Sides[1], Middle, A, MinusA) && HeightOn(Sides[1], Middle, B, MinusB);
				const double Rise = bBoth ? (PlusA + PlusB) - (MinusA + MinusB) : 0.0;
				const int32 Sign = !bBoth || FMath::Max(FMath::Abs(PlusA - MinusA), FMath::Abs(PlusB - MinusB)) <= 1e-6 ? 0 : Rise > 0.0 ? 1 : -1;
				if (Sign == 0 || (Facing != 0 && Sign != Facing))
				{
					Close();
				}
				if (Sign == 0)
				{
					continue;
				}
				Facing = Sign;
				const FVector2D PointA = From + (To - From) * A;
				const FVector2D PointB = From + (To - From) * B;
				if (Bottom.IsEmpty())
				{
					Bottom.Emplace(PointA.X, PointA.Y, FMath::Min(PlusA, MinusA));
					Top.Emplace(PointA.X, PointA.Y, FMath::Max(PlusA, MinusA));
				}
				Bottom.Emplace(PointB.X, PointB.Y, FMath::Min(PlusB, MinusB));
				Top.Emplace(PointB.X, PointB.Y, FMath::Max(PlusB, MinusB));
			}
			Close();
		}

		// Gable ends: the wall above each gable edge, up to the roof over it -- the facets it passes under, in order.
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (!IsGable(RoofEdges[Edge]))
			{
				continue;
			}
			const FVector2D& From = Polygon[Edge];
			const FVector2D& To = Polygon[(Edge + 1) % Count];
			// Which facets it passes under, found a hair inside it: with no overhang the wall is their very edge.
			const FVector2D Inside = Normals[Edge] * (Skeleton.Tolerance * 100.0 + 1e-3);
			TArray<TPair<double, double>> Profile;
			for (const FFacet& Facet : Facets)
			{
				for (const TPair<double, double>& Span : InsideOf(Facet.Plan, From + Inside, To + Inside))
				{
					for (const double Param : { Span.Key, Span.Value })
					{
						Profile.Emplace(Param, SlopeHeight(Facet.Face.Edge, From + (To - From) * Param));
					}
				}
			}
			Profile.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
			TArray<FVector> Points;
			for (const TPair<double, double>& Each : Profile)
			{
				const FVector2D Point = From + (To - From) * Each.Key;
				Points.Emplace(Point.X, Point.Y, FMath::Max(Each.Value, 0.0));
			}
			DropCollinear(Points);
			bool bHasHeight = false;
			for (const FVector& Point : Points)
			{
				bHasHeight |= Point.Z > 1e-6;
			}
			if (!bHasHeight)
			{
				continue;
			}
			FDreamCityRoofFace& Face = Result.Faces.AddDefaulted_GetRef();
			Face.Edge = Edge;
			Face.bGable = true;
			const FVector2D Direction = (To - From).GetSafeNormal();
			Face.Normal = FVector(Direction.Y, -Direction.X, 0.0);
			Face.Points.Emplace(From.X, From.Y, 0.0);
			Face.Points.Emplace(To.X, To.Y, 0.0);
			for (int32 Index = Points.Num() - 1; Index >= 0; --Index)
			{
				if (Points[Index].Z > 1e-6)
				{
					Face.Points.Add(Points[Index]);
				}
			}
		}
		return Result;
	}
}
