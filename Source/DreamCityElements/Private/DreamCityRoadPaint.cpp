// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoadPaint.h"

#include "DreamCityBakeCache.h"

#include "Algo/Unique.h"
#include "Async/ParallelFor.h"
#include "ConstrainedDelaunay2.h"
#include "DreamCityGeometry.h"
#include "Hash/xxhash.h"

#include <atomic>

namespace DreamCityRoadPaintPrivate
{
	using DreamCityGeometry::FPolygon;
	using FRing = TArray<FVector2D, TInlineAllocator<12>>;

	/** A piece of paint smaller than this is not kept, cm2. */
	constexpr double LeastPiece = 0.01;

	/** How much of a triangle of paint may be left over once it is laid on the triangles under it, of its area, before
	 *  what is left over is kept where it was made. */
	constexpr double LeftOver = 0.002;

	/** The squares triangles are found by, cm. */
	constexpr double Square = 400.0;

	/** The squares of the world's grid paint is laid by, cm: each lays the triangles whose middles lie in it. */
	constexpr double Tile = 6400.0;

	/** What laying a square of paint reads changes when how it is laid does: a square laid another way is laid again. */
	constexpr uint64 TileFormat = 1;

	/** What welds two vertices of paint into one: within this of each other, cm, and of each other's texture coordinates. */
	constexpr double WeldSnap = 100.0;
	constexpr double WeldUVSnap = 10000.0;

	double RingArea(const TConstArrayView<FVector2D> Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}

	FVector2D RingMiddle(const TConstArrayView<FVector2D> Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Ring.IsEmpty() ? Sum : Sum / Ring.Num();
	}

	/** A triangle seen from above, its corners counter-clockwise, and what lies over its plane -- a height and texture
	 *  coordinates -- as its corners' weights at a point give them. */
	struct FFlat
	{
		FVector2D Corners[3];
		double Heights[3] = {};
		FVector2f UVs[3];
		FBox2D Bounds = FBox2D(ForceInit);
		double Area = 0.0;

		/** False for one with no area seen from above. */
		bool Make(const FDreamCitySurfaceMesh& Mesh, const int32 First)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const int32 Vertex = Mesh.Indices[First + Corner];
				const FVector3f& Position = Mesh.Positions[Vertex];
				Corners[Corner] = FVector2D(Position.X, Position.Y);
				Heights[Corner] = Position.Z;
				UVs[Corner] = Mesh.UVs.IsValidIndex(Vertex) ? Mesh.UVs[Vertex] : FVector2f::ZeroVector;
			}
			Area = FVector2D::CrossProduct(Corners[1] - Corners[0], Corners[2] - Corners[0]) * 0.5;
			if (Area < 0.0)
			{
				Swap(Corners[1], Corners[2]);
				Swap(Heights[1], Heights[2]);
				Swap(UVs[1], UVs[2]);
				Area = -Area;
			}
			Bounds = FBox2D(ForceInit);
			for (const FVector2D& Corner : Corners)
			{
				Bounds += Corner;
			}
			return Area > 1e-6;
		}

		FVector Weights(const FVector2D& Point) const
		{
			const double A = FVector2D::CrossProduct(Corners[1] - Point, Corners[2] - Point) * 0.5 / Area;
			const double B = FVector2D::CrossProduct(Corners[2] - Point, Corners[0] - Point) * 0.5 / Area;
			return FVector(A, B, 1.0 - A - B);
		}

		double HeightAt(const FVector2D& Point) const
		{
			const FVector W = Weights(Point);
			return W.X * Heights[0] + W.Y * Heights[1] + W.Z * Heights[2];
		}

		FVector2f UVAt(const FVector2D& Point) const
		{
			const FVector W = Weights(Point);
			return UVs[0] * static_cast<float>(W.X) + UVs[1] * static_cast<float>(W.Y) + UVs[2] * static_cast<float>(W.Z);
		}

		FRing Ring() const
		{
			return FRing({ Corners[0], Corners[1], Corners[2] });
		}

		FPolygon Polygon() const
		{
			return DreamCityGeometry::RingPolygon({ Corners[0], Corners[1], Corners[2] });
		}
	};

	/** Triangles by the squares their bounds cover. */
	struct FGrid
	{
		TArray<FFlat> Flats;
		TMap<FIntPoint, TArray<int32>> Squares;

		static FIntPoint SquareOf(const FVector2D& Point)
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
		}

		void Add(const FFlat& Flat)
		{
			const int32 Index = Flats.Add(Flat);
			const FIntPoint Min = SquareOf(Flat.Bounds.Min);
			const FIntPoint Max = SquareOf(Flat.Bounds.Max);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					Squares.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}

		/** Those whose bounds meet Box, each once, in the order they were added. */
		void Find(const FBox2D& Box, TArray<int32>& Out) const
		{
			Out.Reset();
			const FIntPoint Min = SquareOf(Box.Min);
			const FIntPoint Max = SquareOf(Box.Max);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					if (const TArray<int32>* In = Squares.Find(FIntPoint(X, Y)))
					{
						for (const int32 Index : *In)
						{
							if (Flats[Index].Bounds.Intersect(Box))
							{
								Out.Add(Index);
							}
						}
					}
				}
			}
			Out.Sort();
			Out.SetNum(Algo::Unique(Out));
		}
	};

	/** What of a convex ring, counter-clockwise, lies within a triangle. */
	FRing Clip(const TConstArrayView<FVector2D> Ring, const FFlat& By)
	{
		FRing Out(Ring.GetData(), Ring.Num());
		for (int32 Edge = 0; Edge < 3 && Out.Num() >= 3; ++Edge)
		{
			const FVector2D& A = By.Corners[Edge];
			const FVector2D Along = By.Corners[(Edge + 1) % 3] - A;
			const FRing In = MoveTemp(Out);
			Out.Reset();
			for (int32 Index = 0; Index < In.Num(); ++Index)
			{
				const FVector2D& P = In[Index];
				const FVector2D& Q = In[(Index + 1) % In.Num()];
				const double AtP = FVector2D::CrossProduct(Along, P - A);
				const double AtQ = FVector2D::CrossProduct(Along, Q - A);
				if (AtP >= 0.0)
				{
					Out.Add(P);
				}
				if ((AtP >= 0.0) != (AtQ >= 0.0))
				{
					Out.Add(P + (Q - P) * (AtP / (AtP - AtQ)));
				}
			}
		}
		return Out;
	}

	/** Adds a convex ring, counter-clockwise, as a fan of triangles facing up. */
	void AddFan(FDreamCitySurfaceMesh& Mesh, const TConstArrayView<FVector2D> Ring, const TFunctionRef<double(const FVector2D&)> HeightAt, const FFlat& UVsOf)
	{
		const int32 First = Mesh.Positions.Num();
		for (const FVector2D& Point : Ring)
		{
			Mesh.Positions.Add(FVector3f(FVector(Point, HeightAt(Point))));
			Mesh.UVs.Add(UVsOf.UVAt(Point));
		}
		for (int32 Index = 1; Index + 1 < Ring.Num(); ++Index)
		{
			Mesh.Indices.Append({ First, First + Index, First + Index + 1 });
		}
	}

	/** A ring without points repeating the one before or spikes going back on themselves, as a triangulation wants it. */
	TArray<FVector2D> Cleaned(const TArray<FVector2D>& Ring)
	{
		TArray<FVector2D> Out;
		for (const FVector2D& Point : Ring)
		{
			if (Out.IsEmpty() || FVector2D::DistSquared(Out.Last(), Point) > 1e-6)
			{
				Out.Add(Point);
			}
		}
		while (Out.Num() >= 2 && FVector2D::DistSquared(Out[0], Out.Last()) <= 1e-6)
		{
			Out.Pop();
		}
		return Out.Num() >= 3 ? DreamCityGeometry::RemoveCracks(Out, 1e-4) : TArray<FVector2D>();
	}

	/** Adds shapes, holes and all, triangulated, their triangles facing up. */
	void AddShapes(FDreamCitySurfaceMesh& Mesh, const TConstArrayView<FPolygon> Shapes, const TFunctionRef<double(const FVector2D&)> HeightAt, const FFlat& UVsOf)
	{
		for (const FPolygon& Shape : Shapes)
		{
			const TArray<FVector2D> Outer = Cleaned(Shape.GetOuter().GetVertices());
			if (Outer.Num() < 3 || FMath::Abs(RingArea(Outer)) < LeastPiece)
			{
				continue;
			}
			FPolygon Polygon{ UE::Geometry::FPolygon2d(Outer) };
			for (const UE::Geometry::FPolygon2d& Hole : Shape.GetHoles())
			{
				const TArray<FVector2D> Kept = Cleaned(Hole.GetVertices());
				if (Kept.Num() >= 3)
				{
					Polygon.AddHole(UE::Geometry::FPolygon2d(Kept), false, false);
				}
			}
			TArray<UE::Geometry::TVector2<double>> Vertices;
			const TArray<UE::Geometry::FIndex3i> Triangles = UE::Geometry::ConstrainedDelaunayTriangulateWithVertices<double>(Polygon, Vertices);
			const int32 First = Mesh.Positions.Num();
			for (const UE::Geometry::TVector2<double>& Vertex : Vertices)
			{
				const FVector2D Point(Vertex.X, Vertex.Y);
				Mesh.Positions.Add(FVector3f(FVector(Point, HeightAt(Point))));
				Mesh.UVs.Add(UVsOf.UVAt(Point));
			}
			for (const UE::Geometry::FIndex3i& Triangle : Triangles)
			{
				const FVector2D A(Vertices[Triangle.A].X, Vertices[Triangle.A].Y);
				const FVector2D B(Vertices[Triangle.B].X, Vertices[Triangle.B].Y);
				const FVector2D C(Vertices[Triangle.C].X, Vertices[Triangle.C].Y);
				const double Twice = FVector2D::CrossProduct(B - A, C - A);
				if (FMath::Abs(Twice) * 0.5 < 1e-6)
				{
					continue;
				}
				Mesh.Indices.Append(Twice > 0.0 ? TArray<int32>{ First + Triangle.A, First + Triangle.B, First + Triangle.C } : TArray<int32>{ First + Triangle.A, First + Triangle.C, First + Triangle.B });
			}
		}
	}

	/** A vertex snapped for welding: its position and texture coordinates as whole steps of WeldSnap and WeldUVSnap. */
	struct FWeldKey
	{
		int64 X = 0;
		int64 Y = 0;
		int64 Z = 0;
		int64 U = 0;
		int64 V = 0;

		bool operator==(const FWeldKey& Other) const
		{
			return X == Other.X && Y == Other.Y && Z == Other.Z && U == Other.U && V == Other.V;
		}
	};

	uint32 GetTypeHash(const FWeldKey& Key)
	{
		uint32 Hash = ::GetTypeHash(Key.X);
		for (const int64 Part : { Key.Y, Key.Z, Key.U, Key.V })
		{
			Hash = HashCombineFast(Hash, ::GetTypeHash(Part));
		}
		return Hash;
	}

	/** One vertex for every vertex within WeldSnap and WeldUVSnap of another, and no triangle that welding leaves with no
	 *  area. */
	void Weld(FDreamCitySurfaceMesh& Mesh)
	{
		using FKey = FWeldKey;
		TMap<FKey, int32> Seen;
		Seen.Reserve(Mesh.Positions.Num());
		TArray<int32> Remap;
		Remap.SetNumUninitialized(Mesh.Positions.Num());
		TArray<FVector3f> Positions;
		TArray<FVector2f> UVs;
		Positions.Reserve(Mesh.Positions.Num());
		UVs.Reserve(Mesh.Positions.Num());
		for (int32 Index = 0; Index < Mesh.Positions.Num(); ++Index)
		{
			const FVector3f& Position = Mesh.Positions[Index];
			const FVector2f UV = Mesh.UVs.IsValidIndex(Index) ? Mesh.UVs[Index] : FVector2f::ZeroVector;
			const FKey Key{ FMath::RoundToInt64(Position.X * WeldSnap), FMath::RoundToInt64(Position.Y * WeldSnap), FMath::RoundToInt64(Position.Z * WeldSnap),
				FMath::RoundToInt64(UV.X * WeldUVSnap), FMath::RoundToInt64(UV.Y * WeldUVSnap) };
			if (const int32* Found = Seen.Find(Key))
			{
				Remap[Index] = *Found;
				continue;
			}
			Remap[Index] = Positions.Add(Position);
			UVs.Add(UV);
			Seen.Add(Key, Remap[Index]);
		}
		TArray<int32> Indices;
		Indices.Reserve(Mesh.Indices.Num());
		for (int32 Index = 0; Index + 2 < Mesh.Indices.Num(); Index += 3)
		{
			const int32 A = Remap[Mesh.Indices[Index]];
			const int32 B = Remap[Mesh.Indices[Index + 1]];
			const int32 C = Remap[Mesh.Indices[Index + 2]];
			if (A != B && B != C && A != C)
			{
				Indices.Append({ A, B, C });
			}
		}
		Mesh.Positions = MoveTemp(Positions);
		Mesh.UVs = MoveTemp(UVs);
		Mesh.Indices = MoveTemp(Indices);
	}
}

int32 DreamCity::RoadPaint::CoatOf(const EDreamCitySurfaceKind Kind)
{
	switch (Kind)
	{
	case EDreamCitySurfaceKind::Median:
	case EDreamCitySurfaceKind::BusLane:
	case EDreamCitySurfaceKind::BikeLane:
		return 0;
	case EDreamCitySurfaceKind::Marking:
	case EDreamCitySurfaceKind::Crossing:
		return 1;
	case EDreamCitySurfaceKind::MarkingYellow:
		return 2;
	default:
		return INDEX_NONE;
	}
}

bool DreamCity::RoadPaint::IsPaintedOn(const EDreamCitySurfaceKind Kind)
{
	return Kind == EDreamCitySurfaceKind::Carriageway || Kind == EDreamCitySurfaceKind::ColourPaving;
}

namespace DreamCityRoadPaintPrivate
{
	/** A triangle of paint: the surface it is in, its coat, and it seen from above. */
	struct FPaintTriangle
	{
		int32 Surface = INDEX_NONE;
		int32 Coat = INDEX_NONE;
		FFlat Flat;
	};

	/** The triangle laid on the triangles under it, each piece on the plane of the one under it, Lift above; what lies over
	 *  none of them where it was made, Lift above. True where it was cut. */
	bool Drape(const FFlat& Made, const FGrid& Under, FDreamCitySurfaceMesh& Into)
	{
		using namespace DreamCity::RoadPaint;
		TArray<int32> Found;
		Under.Find(Made.Bounds, Found);
		const FRing Ring = Made.Ring();
		TArray<FPolygon> Pieces;
		double Covered = 0.0;
		for (const int32 Each : Found)
		{
			const FFlat& On = Under.Flats[Each];
			const FRing Piece = Clip(Ring, On);
			if (Piece.Num() < 3 || RingArea(Piece) < LeastPiece)
			{
				continue;
			}
			const FVector2D Middle = RingMiddle(Piece);
			if (FMath::Abs(On.HeightAt(Middle) - Made.HeightAt(Middle)) > Reach)
			{
				continue;
			}
			AddFan(Into, Piece, [&On](const FVector2D& Point) { return On.HeightAt(Point) + Lift; }, Made);
			Covered += RingArea(Piece);
			Pieces.Add(DreamCityGeometry::RingPolygon(Piece));
		}
		if (Made.Area - Covered > FMath::Max(LeastPiece, Made.Area * LeftOver))
		{
			const TArray<FPolygon> Rest = Pieces.IsEmpty() ? TArray<FPolygon>{ Made.Polygon() } : DreamCityGeometry::Difference({ Made.Polygon() }, Pieces);
			AddShapes(Into, Rest, [&Made](const FVector2D& Point) { return Made.HeightAt(Point) + Lift; }, Made);
		}
		return Pieces.Num() != 1 || Covered < Made.Area * (1.0 - LeftOver);
	}

	/** A laid triangle with what the coats over it cover of it, nearer than Reach, taken out. True where any is. */
	bool CutAway(const FFlat& Lower, const TConstArrayView<const FFlat*> Over, FDreamCitySurfaceMesh& Into)
	{
		using namespace DreamCity::RoadPaint;
		const FRing Ring = Lower.Ring();
		TArray<FPolygon> Above;
		for (const FFlat* Upper : Over)
		{
			if (!Upper->Bounds.Intersect(Lower.Bounds))
			{
				continue;
			}
			const FRing Shared = Clip(Ring, *Upper);
			if (Shared.Num() < 3 || RingArea(Shared) < LeastPiece)
			{
				continue;
			}
			const FVector2D Middle = RingMiddle(Shared);
			if (FMath::Abs(Upper->HeightAt(Middle) - Lower.HeightAt(Middle)) <= Reach)
			{
				Above.Add(Upper->Polygon());
			}
		}
		const auto OnIt = [&Lower](const FVector2D& Point) { return Lower.HeightAt(Point); };
		if (Above.IsEmpty())
		{
			AddFan(Into, Ring, OnIt, Lower);
			return false;
		}
		AddShapes(Into, DreamCityGeometry::Difference({ Lower.Polygon() }, Above), OnIt, Lower);
		return true;
	}

	/** Hashes a triangle of paint as laying it reads it: its corners, their heights and texture coordinates, and its coat. */
	uint64 PrintOf(const FPaintTriangle& Triangle, const uint64 SurfaceKey)
	{
		double Values[20];
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			Values[Corner * 5 + 0] = Triangle.Flat.Corners[Corner].X;
			Values[Corner * 5 + 1] = Triangle.Flat.Corners[Corner].Y;
			Values[Corner * 5 + 2] = Triangle.Flat.Heights[Corner];
			Values[Corner * 5 + 3] = Triangle.Flat.UVs[Corner].X;
			Values[Corner * 5 + 4] = Triangle.Flat.UVs[Corner].Y;
		}
		Values[15] = Triangle.Coat;
		Values[16] = static_cast<double>(SurfaceKey & 0xFFFFFFFFull);
		Values[17] = static_cast<double>(SurfaceKey >> 32);
		Values[18] = 0.0;
		Values[19] = 0.0;
		return FXxHash64::HashBuffer(Values, sizeof(Values)).Hash;
	}

	uint64 PrintOf(const FFlat& Flat)
	{
		const double Values[] = { Flat.Corners[0].X, Flat.Corners[0].Y, Flat.Heights[0], Flat.Corners[1].X, Flat.Corners[1].Y, Flat.Heights[1],
			Flat.Corners[2].X, Flat.Corners[2].Y, Flat.Heights[2] };
		return FXxHash64::HashBuffer(Values, sizeof(Values)).Hash;
	}

	uint64 Mix(uint64 Value)
	{
		Value ^= Value >> 31;
		Value *= 0x7FB5D329728EA185ull;
		Value ^= Value >> 27;
		Value *= 0x81DADEF4BC2DD44Dull;
		return Value ^ (Value >> 33);
	}
}

DreamCity::RoadPaint::FLaid DreamCity::RoadPaint::Lay(TArray<FDreamCitySurfaceMesh>& Surfaces, FDreamCityBakeCache* Cache)
{
	using namespace DreamCityRoadPaintPrivate;
	FLaid Laid;

	// What the paint is painted on, triangle by triangle; and the paint.
	FGrid Under;
	TArray<int32> Paint;
	for (int32 Index = 0; Index < Surfaces.Num(); ++Index)
	{
		const FDreamCitySurfaceMesh& Surface = Surfaces[Index];
		// The city's own carriageway, which keeps how far its kerbs are in its second texture coordinates (DreamCity::KerbUV) or
		// nothing, not a mesh's that keeps the normals it was authored with: the paint reads its triangles alone.
		if (IsPaintedOn(Surface.Kind) && Surface.Normals.IsEmpty() && Surface.Tangents.IsEmpty() && Surface.Colors.IsEmpty())
		{
			for (int32 First = 0; First + 2 < Surface.Indices.Num(); First += 3)
			{
				FFlat Flat;
				if (Flat.Make(Surface, First))
				{
					Under.Add(Flat);
				}
			}
		}
		else if (CoatOf(Surface.Kind) != INDEX_NONE && Surface.Layout().IsPlain() && !Surface.Indices.IsEmpty())
		{
			Paint.Add(Index);
			Laid.Before += Surface.Indices.Num() / 3;
		}
	}
	if (Paint.IsEmpty())
	{
		return Laid;
	}

	// Each surface of paint by its kind and material -- the nth of those alike -- so what a square laid is put back where it
	// belongs whatever else the city holds.
	TArray<uint64> Keys;
	TMap<uint64, int32> SurfaceOfKey;
	for (const int32 Index : Paint)
	{
		const FDreamCitySurfaceMesh& Surface = Surfaces[Index];
		uint64 Key = FXxHash64::HashBuffer(*Surface.Material, Surface.Material.Len() * sizeof(TCHAR)).Hash ^ (static_cast<uint64>(Surface.Kind) << 56);
		while (SurfaceOfKey.Contains(Key))
		{
			Key = Mix(Key + 1);
		}
		SurfaceOfKey.Add(Key, Index);
		Keys.Add(Key);
	}

	// Every triangle of paint, found by where it lies, and in the square its middle lies in.
	TArray<FPaintTriangle> Triangles;
	TArray<uint64> TrianglePrints;
	FGrid Painted;
	TMap<FIntPoint, TArray<int32>> Squares;
	for (int32 Each = 0; Each < Paint.Num(); ++Each)
	{
		const FDreamCitySurfaceMesh& Surface = Surfaces[Paint[Each]];
		const int32 Coat = CoatOf(Surface.Kind);
		for (int32 First = 0; First + 2 < Surface.Indices.Num(); First += 3)
		{
			FPaintTriangle Triangle;
			Triangle.Surface = Each;
			Triangle.Coat = Coat;
			if (!Triangle.Flat.Make(Surface, First))
			{
				continue;
			}
			const FVector2D Middle = (Triangle.Flat.Corners[0] + Triangle.Flat.Corners[1] + Triangle.Flat.Corners[2]) / 3.0;
			Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(Middle.X / Tile), FMath::FloorToInt32(Middle.Y / Tile))).Add(Triangles.Num());
			Painted.Add(Triangle.Flat);
			TrianglePrints.Add(PrintOf(Triangle, Keys[Each]));
			Triangles.Add(MoveTemp(Triangle));
		}
	}
	TArray<FIntPoint> Order;
	Squares.GetKeys(Order);
	Order.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });

	// Each square laid by itself, on every thread: its triangles draped on what they are painted on, each cut away under the
	// coats over it -- the triangles of every coat that lie over it, draped as they are -- or taken from the cache where its
	// triangles and all it reads are as they were.
	struct FSquare
	{
		uint64 Fingerprint = 0;
		TArray<FDreamCitySurfaceMesh> Laid;
		bool bKept = false;
	};
	TArray<FSquare> Done;
	Done.SetNum(Order.Num());
	if (Cache)
	{
		for (int32 Index = 0; Index < Order.Num(); ++Index)
		{
			FDreamCityBakeCache::FPaint* Kept = Cache->Paint.Find(Order[Index]);
			Done[Index].Fingerprint = Kept ? Kept->Fingerprint : 0;
		}
	}
	std::atomic<int32> Draped = 0;
	std::atomic<int32> Covered = 0;
	ParallelFor(Order.Num(), [&](const int32 Index)
	{
		const TArray<int32>& Own = Squares[Order[Index]];
		FBox2D Reached(ForceInit);
		for (const int32 Each : Own)
		{
			Reached += Triangles[Each].Flat.Bounds;
		}
		TArray<int32> Near;
		Painted.Find(Reached, Near);
		// Of the paint near it, what can lie over it: its own, and the coats over the lowest of its own.
		const TSet<int32> Mine(Own);
		int32 Lowest = TNumericLimits<int32>::Max();
		for (const int32 Each : Own)
		{
			Lowest = FMath::Min(Lowest, Triangles[Each].Coat);
		}
		Near.RemoveAll([&Mine, &Triangles, Lowest](const int32 Each) { return !Mine.Contains(Each) && Triangles[Each].Coat <= Lowest; });
		FBox2D Wide = Reached;
		for (const int32 Each : Near)
		{
			Wide += Triangles[Each].Flat.Bounds;
		}
		TArray<int32> Below;
		Under.Find(Wide, Below);
		// What laying it reads: its own triangles in order, those near it and what lies under them in any order.
		uint64 Fingerprint = Mix(TileFormat);
		for (const int32 Each : Own)
		{
			Fingerprint = Mix(Fingerprint ^ TrianglePrints[Each]);
		}
		uint64 Around = 0;
		for (const int32 Each : Near)
		{
			Around += Mix(TrianglePrints[Each]);
		}
		for (const int32 Each : Below)
		{
			Around += Mix(PrintOf(Under.Flats[Each]) ^ 0x5555555555555555ull);
		}
		Fingerprint = Mix(Fingerprint ^ Around);
		FSquare& Laying = Done[Index];
		if (Cache && Laying.Fingerprint == Fingerprint)
		{
			Laying.bKept = true;
			return;
		}
		Laying.Fingerprint = Fingerprint;

		// Draped, every triangle near it, its own among them.
		TMap<int32, FDreamCitySurfaceMesh> DrapedOf;
		for (const int32 Each : Near)
		{
			FDreamCitySurfaceMesh& Into = DrapedOf.Add(Each);
			const bool bCut = Drape(Triangles[Each].Flat, Under, Into);
			if (bCut && Mine.Contains(Each))
			{
				++Draped;
			}
		}
		// What the coats over each of its own triangles lie as.
		TArray<FFlat> Over;
		TArray<int32> OverCoat;
		for (const int32 Each : Near)
		{
			const FDreamCitySurfaceMesh& Mesh = DrapedOf[Each];
			for (int32 First = 0; First + 2 < Mesh.Indices.Num(); First += 3)
			{
				FFlat Flat;
				if (Flat.Make(Mesh, First))
				{
					Over.Add(Flat);
					OverCoat.Add(Triangles[Each].Coat);
				}
			}
		}
		Laying.Laid.SetNum(Paint.Num());
		for (const int32 Each : Own)
		{
			const FPaintTriangle& Triangle = Triangles[Each];
			FDreamCitySurfaceMesh& Into = Laying.Laid[Triangle.Surface];
			const FDreamCitySurfaceMesh& Mesh = DrapedOf[Each];
			TArray<const FFlat*> Upper;
			for (int32 Other = 0; Other < Over.Num(); ++Other)
			{
				if (OverCoat[Other] > Triangle.Coat)
				{
					Upper.Add(&Over[Other]);
				}
			}
			if (Upper.IsEmpty())
			{
				Into.Append(Mesh);
				continue;
			}
			bool bCut = false;
			for (int32 First = 0; First + 2 < Mesh.Indices.Num(); First += 3)
			{
				FFlat Lower;
				if (Lower.Make(Mesh, First))
				{
					bCut |= CutAway(Lower, Upper, Into);
				}
			}
			Covered += bCut ? 1 : 0;
		}
		// Kept by the key of each surface it laid: its kind and material.
		for (int32 Each = 0; Each < Laying.Laid.Num(); ++Each)
		{
			Laying.Laid[Each].Material = FString::Printf(TEXT("%016llx"), Keys[Each]);
		}
	});
	Laid.Draped = Draped.load();
	Laid.Covered = Covered.load();

	// Put back together, square by square in order, each surface what every square laid of it.
	for (const int32 Index : Paint)
	{
		Surfaces[Index].Positions.Reset();
		Surfaces[Index].UVs.Reset();
		Surfaces[Index].Indices.Reset();
	}
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		FSquare& Laying = Done[Index];
		FDreamCityBakeCache::FPaint* Kept = Cache ? Cache->Paint.Find(Order[Index]) : nullptr;
		if (Laying.bKept && Kept)
		{
			Kept->Bake = Cache->Bake;
			++Cache->PaintKept;
		}
		else if (Cache)
		{
			Kept = &Cache->Paint.FindOrAdd(Order[Index]);
			Kept->Fingerprint = Laying.Fingerprint;
			Kept->Laid = MoveTemp(Laying.Laid);
			Kept->Bake = Cache->Bake;
			++Cache->PaintMade;
		}
		const TArray<FDreamCitySurfaceMesh>& Pieces = Kept ? Kept->Laid : Laying.Laid;
		for (const FDreamCitySurfaceMesh& Piece : Pieces)
		{
			const uint64 Key = FCString::Strtoui64(*Piece.Material, nullptr, 16);
			if (const int32* Surface = SurfaceOfKey.Find(Key))
			{
				FDreamCitySurfaceMesh& Into = Surfaces[*Surface];
				const int32 First = Into.Positions.Num();
				Into.Positions.Append(Piece.Positions);
				Into.UVs.Append(Piece.UVs);
				for (const int32 Vertex : Piece.Indices)
				{
					Into.Indices.Add(First + Vertex);
				}
			}
		}
	}

	for (const int32 Index : Paint)
	{
		Weld(Surfaces[Index]);
		Laid.After += Surfaces[Index].Indices.Num() / 3;
	}
	Paint.Sort();
	for (int32 Index = Paint.Num() - 1; Index >= 0; --Index)
	{
		if (Surfaces[Paint[Index]].Indices.IsEmpty())
		{
			Surfaces.RemoveAt(Paint[Index]);
		}
	}
	return Laid;
}
