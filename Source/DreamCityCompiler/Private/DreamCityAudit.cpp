// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAudit.h"

#include "Async/ParallelFor.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"

namespace DreamCityAuditPrivate
{
	/** What is gathered of the city in squares this wide, cm, to find what stands near a place. */
	constexpr double Square = 1600.0;

	/** The most voxels one lot is looked into in; past it the voxels grow. */
	constexpr int64 MostVoxels = 16 << 20;

	/** How far under its ground a piece's top lies before it is hidden there, cm. */
	constexpr double UnderBy = 2.0;

	/** A mesh's triangles, its own space, three corners each, and their box. */
	struct FShape
	{
		TArray<FVector3f> Corners;
		FBox Bounds = FBox(ForceInit);

		int32 Triangles() const
		{
			return Corners.Num() / 3;
		}
	};

	/** The engine's unit cube, a metre across about its middle: a piece with no mesh, or one not there, as the bake draws it. */
	FShape Cube()
	{
		FShape Out;
		const auto Corner = [](const int32 Bits) { return FVector3f(Bits & 1 ? 50.0f : -50.0f, Bits & 2 ? 50.0f : -50.0f, Bits & 4 ? 50.0f : -50.0f); };
		static const int32 Faces[6][4] = { { 0, 2, 3, 1 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 4, 6, 2 }, { 1, 3, 7, 5 } };
		for (const int32* Face : Faces)
		{
			Out.Corners.Append({ Corner(Face[0]), Corner(Face[1]), Corner(Face[2]), Corner(Face[0]), Corner(Face[2]), Corner(Face[3]) });
		}
		Out.Bounds = FBox(FVector(-50.0), FVector(50.0));
		return Out;
	}

	/** One piece of the city, where the bake put it. */
	struct FPiece
	{
		const FShape* Shape = nullptr;
		FTransform Transform;
		FDreamCityId Instance;
		FDreamCityId Lot;
		const FString* Mesh = nullptr;
		EDreamCityAuditSource Source = EDreamCityAuditSource::Building;
		FBox Bounds = FBox(ForceInit);
	};

	/** A triangle of the city's surfaces, world space. */
	struct FTriangle
	{
		FVector A;
		FVector B;
		FVector C;
		EDreamCitySurfaceKind Kind = EDreamCitySurfaceKind::Ground;
	};

	FIntPoint SquareOf(const FVector& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

	/** Every square a box covers, in plan. */
	template <typename FVisit>
	void ForSquares(const FBox& Box, FVisit&& Visit)
	{
		const FIntPoint Low = SquareOf(Box.Min);
		const FIntPoint High = SquareOf(Box.Max);
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				Visit(FIntPoint(X, Y));
			}
		}
	}

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** The height at Point of a triangle over it, in plan; false where it is not over it. */
	bool HeightAt(const FTriangle& Triangle, const FVector2D& Point, double& OutZ)
	{
		const FVector2D A(Triangle.A);
		const FVector2D B(Triangle.B);
		const FVector2D C(Triangle.C);
		const double Area = FVector2D::CrossProduct(B - A, C - A);
		if (FMath::Abs(Area) < 1.0)
		{
			return false;
		}
		const double U = FVector2D::CrossProduct(B - Point, C - Point) / Area;
		const double V = FVector2D::CrossProduct(C - Point, A - Point) / Area;
		const double W = 1.0 - U - V;
		if (U < -1e-6 || V < -1e-6 || W < -1e-6)
		{
			return false;
		}
		OutZ = Triangle.A.Z * U + Triangle.B.Z * V + Triangle.C.Z * W;
		return true;
	}

	/** What a piece stands on and is drawn with: the surfaces of the streets and the ground, not a building's. */
	bool IsGround(const EDreamCitySurfaceKind Kind)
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
		case EDreamCitySurfaceKind::Trackbed:
			return true;
		default:
			return false;
		}
	}

	/**
	 * Voxels over a box: 0 empty, 1 what a triangle passes through or what lies under the ground, 2 the outside, reached from
	 * the box's sides and top through what is empty.
	 */
	class FVoxels
	{
	public:
		FVoxels(const FBox& Box, double InVoxel)
			: Voxel(InVoxel)
		{
			const FVector Size = Box.GetSize();
			for (;;)
			{
				Nx = FMath::CeilToInt64(Size.X / Voxel) + 2;
				Ny = FMath::CeilToInt64(Size.Y / Voxel) + 2;
				Nz = FMath::CeilToInt64(Size.Z / Voxel) + 2;
				if (Nx * Ny * Nz <= MostVoxels)
				{
					break;
				}
				Voxel *= 1.25;
			}
			Origin = Box.Min - FVector(Voxel);
			Cells.SetNumZeroed(Nx * Ny * Nz);
		}

		/** What lies under Ground: the earth, closed. */
		void Earth(const double Ground)
		{
			const int64 Below = FMath::Clamp<int64>(FMath::FloorToInt64((Ground - Origin.Z) / Voxel), 0, Nz);
			for (int64 Z = 0; Z < Below; ++Z)
			{
				FMemory::Memset(&Cells[Nx * Ny * Z], 1, Nx * Ny);
			}
		}

		/** Each voxel a triangle passes through, sampled every half a voxel over it. */
		template <typename FVisit>
		void Raster(const FVector& A, const FVector& B, const FVector& C, FVisit&& Visit) const
		{
			const double Longest = FMath::Max3((B - A).Length(), (C - A).Length(), (C - B).Length());
			const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Longest / (Voxel * 0.5)), 1, 4096);
			for (int32 I = 0; I <= Steps; ++I)
			{
				for (int32 J = 0; I + J <= Steps; ++J)
				{
					const FVector Local = (A + (B - A) * (double(I) / Steps) + (C - A) * (double(J) / Steps) - Origin) / Voxel;
					const int64 X = FMath::FloorToInt64(Local.X);
					const int64 Y = FMath::FloorToInt64(Local.Y);
					const int64 Z = FMath::FloorToInt64(Local.Z);
					if (X >= 0 && Y >= 0 && Z >= 0 && X < Nx && Y < Ny && Z < Nz)
					{
						Visit(X + Nx * (Y + Ny * Z));
					}
				}
			}
		}

		void Fill(const FVector& A, const FVector& B, const FVector& C)
		{
			Raster(A, B, C, [this](const int64 Index) { Cells[Index] = 1; });
		}

		/** The outside: every empty voxel reached from the sides and the top. */
		void Flood()
		{
			TArray<int64> Queue;
			const auto Reach = [this, &Queue](const int64 Index)
			{
				if (Cells[Index] == 0)
				{
					Cells[Index] = 2;
					Queue.Add(Index);
				}
			};
			for (int64 Z = 0; Z < Nz; ++Z)
			{
				for (int64 Y = 0; Y < Ny; ++Y)
				{
					for (int64 X = 0; X < Nx; ++X)
					{
						if (X == 0 || Y == 0 || X == Nx - 1 || Y == Ny - 1 || Z == Nz - 1)
						{
							Reach(X + Nx * (Y + Ny * Z));
						}
					}
				}
			}
			for (int64 Head = 0; Head < Queue.Num(); ++Head)
			{
				const int64 Index = Queue[Head];
				const int64 X = Index % Nx;
				const int64 Y = (Index / Nx) % Ny;
				const int64 Z = Index / (Nx * Ny);
				if (X > 0) { Reach(Index - 1); }
				if (X + 1 < Nx) { Reach(Index + 1); }
				if (Y > 0) { Reach(Index - Nx); }
				if (Y + 1 < Ny) { Reach(Index + Nx); }
				if (Z > 0) { Reach(Index - Nx * Ny); }
				if (Z + 1 < Nz) { Reach(Index + Nx * Ny); }
			}
		}

		/** Whether a voxel is the outside's, or touches it. */
		bool Exposed(const int64 Index) const
		{
			if (Cells[Index] == 2)
			{
				return true;
			}
			const int64 X = Index % Nx;
			const int64 Y = (Index / Nx) % Ny;
			const int64 Z = Index / (Nx * Ny);
			return (X > 0 && Cells[Index - 1] == 2) || (X + 1 < Nx && Cells[Index + 1] == 2) || (Y > 0 && Cells[Index - Nx] == 2)
				|| (Y + 1 < Ny && Cells[Index + Nx] == 2) || (Z > 0 && Cells[Index - Nx * Ny] == 2) || (Z + 1 < Nz && Cells[Index + Nx * Ny] == 2);
		}

	private:
		double Voxel = 0.0;
		FVector Origin = FVector::ZeroVector;
		int64 Nx = 0;
		int64 Ny = 0;
		int64 Nz = 0;
		TArray<uint8> Cells;
	};

	/** The kit slots a mesh drawn with these materials is, by name ("Street.Leaf"), from the kits the city keeps -- those its
	 *  lots grow with; else the mesh's own name, as a piece of the dressing's is, its kit not kept; "box" for none. */
	FString SlotOf(const FDreamCityExpansion& Expansion, const FString& Mesh, const TArray<FString>& Materials)
	{
		if (Mesh.IsEmpty())
		{
			return TEXT("box");
		}
		TArray<FString> Same;
		TArray<FString> Matching;
		for (const FDreamCityKit& Kit : Expansion.Kits)
		{
			int32 Slash = INDEX_NONE;
			const FString KitName = Kit.Name.FindLastChar(TEXT('/'), Slash) ? Kit.Name.Mid(Slash + 1) : Kit.Name;
			for (const FDreamCityKitSlot& Slot : Kit.Slots)
			{
				if (Slot.Mesh == Mesh)
				{
					const FString Name = KitName + TEXT(".") + Slot.Name.ToString();
					Same.AddUnique(Name);
					if (!Materials.IsEmpty() && !Slot.Materials.IsEmpty() && Slot.Materials[0] == Materials[0])
					{
						Matching.AddUnique(Name);
					}
				}
			}
		}
		const TArray<FString>& Named = Matching.Num() == 1 ? Matching : Same;
		return Named.IsEmpty() ? FPackageName::GetShortName(Mesh) : FString::Join(Named, TEXT("/"));
	}

	FString Escaped(const FString& Text)
	{
		return Text.ReplaceCharWithEscapedChar();
	}

	FString Name(const FIntPoint& Cell)
	{
		return FString::Printf(TEXT("%d,%d"), Cell.X, Cell.Y);
	}

	/** The keys of a count by key, the most triangles first, then by key. */
	template <typename KeyType>
	TArray<KeyType> Heaviest(const TMap<KeyType, FDreamCityAuditCount>& Counts)
	{
		TArray<KeyType> Keys;
		Counts.GetKeys(Keys);
		Keys.Sort([&Counts](const KeyType& A, const KeyType& B)
		{
			const FDreamCityAuditCount& X = Counts[A];
			const FDreamCityAuditCount& Y = Counts[B];
			if (X.Triangles != Y.Triangles)
			{
				return X.Triangles > Y.Triangles;
			}
			if (X.Pieces != Y.Pieces)
			{
				return X.Pieces > Y.Pieces;
			}
			if constexpr (std::is_same_v<KeyType, FIntPoint>)
			{
				return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
			}
			else
			{
				return A < B;
			}
		});
		return Keys;
	}
}

namespace DreamCity::Project
{
	const TCHAR* AuditSourceName(const EDreamCityAuditSource Source)
	{
		switch (Source)
		{
		case EDreamCityAuditSource::Building:
			return TEXT("building");
		case EDreamCityAuditSource::Street:
			return TEXT("street");
		case EDreamCityAuditSource::Ground:
			return TEXT("ground");
		case EDreamCityAuditSource::Detached:
			return TEXT("detached");
		}
		return TEXT("?");
	}

	FDreamCityAudit AuditCity(const UDreamCityData& Data, const FDreamCityAuditOptions& Options)
	{
		using namespace DreamCityAuditPrivate;
		const double Started = FPlatformTime::Seconds();
		FDreamCityAudit Out;
		Out.City = Data.City;
		Out.CellSize = Options.CellSize;
		const FDreamCityExpansion& Expansion = Data.Expansion;

		// Each mesh's triangles, read once, as the bake reads them to draw; the engine's cube for none, or one not there.
		TMap<FString, FShape> Shapes;
		const FShape Box = Cube();
		{
			const DreamCityBakeSource::FScope Reading;
			const auto Read = [&Shapes](const TArray<FDreamCityInstanceGroup>& Groups)
			{
				for (const FDreamCityInstanceGroup& Group : Groups)
				{
					if (Group.Mesh.IsEmpty() || Shapes.Contains(Group.Mesh))
					{
						continue;
					}
					FDreamCityPlacedPiece Piece;
					Piece.Mesh = Group.Mesh;
					FShape Shape;
					DreamCityBakeSource::Read(Piece, FTransform::Identity, [&Shape](const FDreamCitySurfaceLayout&, const DreamCityBakeSource::FPlacedTriangle& Triangle)
					{
						for (const FDreamCityMeshCorner& Corner : Triangle.Corners)
						{
							Shape.Corners.Add(FVector3f(Corner.Position));
							Shape.Bounds += Corner.Position;
						}
					});
					Shapes.Add(Group.Mesh, Shape.Corners.IsEmpty() ? Cube() : MoveTemp(Shape));
				}
			};
			Read(Data.Instances);
			Read(Data.StreetPieces);
			for (const FDreamCityDetachedLot& Detached : Data.Detached)
			{
				Read(Detached.Instances);
			}
		}

		// Every piece, in the asset's order: the lots', the dressing's, the lots let go of.
		TMap<FDreamCityId, int32> LotIndex;
		for (int32 Index = 0; Index < Data.Lots.Num(); ++Index)
		{
			LotIndex.Add(Data.Lots[Index].Id, Index);
		}
		TArray<FPiece> Pieces;
		const auto Gather = [&](const TArray<FDreamCityInstanceGroup>& Groups, const TOptional<EDreamCityAuditSource> Source)
		{
			for (const FDreamCityInstanceGroup& Group : Groups)
			{
				const FShape* Shape = Group.Mesh.IsEmpty() ? &Box : Shapes.Find(Group.Mesh);
				const FString Slot = SlotOf(Expansion, Group.Mesh, Group.Materials);
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					FPiece& Piece = Pieces.AddDefaulted_GetRef();
					Piece.Shape = Shape;
					Piece.Transform = Group.Transforms[Index];
					Piece.Instance = Group.Instances.IsValidIndex(Index) ? Group.Instances[Index] : FDreamCityId();
					Piece.Lot = Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId();
					Piece.Mesh = &Group.Mesh;
					Piece.Source = Source ? *Source : LotIndex.Contains(Piece.Lot) ? EDreamCityAuditSource::Building : EDreamCityAuditSource::Ground;
					Piece.Bounds = Shape->Bounds.TransformBy(Piece.Transform);
					const int64 Triangles = Shape->Triangles();
					Out.Pieces.Add(Triangles);
					Out.ByMesh.FindOrAdd(Group.Mesh).Add(Triangles);
					Out.BySlot.FindOrAdd(Slot).Add(Triangles);
					Out.BySource.FindOrAdd(Piece.Source).Add(Triangles);
					if (Out.CellSize > 0.0)
					{
						Out.ByCell.FindOrAdd(UDreamCityData::CellOf(Piece.Transform.GetLocation(), Out.CellSize)).Add(Triangles);
					}
				}
			}
		};
		Gather(Data.Instances, TOptional<EDreamCityAuditSource>());
		Gather(Data.StreetPieces, EDreamCityAuditSource::Street);
		for (const FDreamCityDetachedLot& Detached : Data.Detached)
		{
			Gather(Detached.Instances, EDreamCityAuditSource::Detached);
		}

		// The surfaces' triangles, counted by kind and gathered by where they lie.
		TArray<FTriangle> Triangles;
		const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
		const auto AddSurface = [&](const FDreamCitySurfaceMesh& Surface)
		{
			const int32 Count = Surface.Indices.Num() / 3;
			Out.SurfaceTriangles += Count;
			Out.SurfacesByKind.FindOrAdd(Kinds->GetNameStringByValue(static_cast<int64>(Surface.Kind))) += Count;
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				Triangles.Add({ FVector(Surface.Positions[Surface.Indices[Index]]), FVector(Surface.Positions[Surface.Indices[Index + 1]]),
					FVector(Surface.Positions[Surface.Indices[Index + 2]]), Surface.Kind });
			}
		};
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			AddSurface(Surface);
		}
		for (const FDreamCityMadePiece& Made : Data.MadePieces)
		{
			for (const FDreamCitySurfaceMesh& Surface : Made.Surfaces)
			{
				AddSurface(Surface);
			}
		}
		for (const FDreamCityDetachedLot& Detached : Data.Detached)
		{
			for (const FDreamCitySurfaceMesh& Surface : Detached.Surfaces)
			{
				AddSurface(Surface);
			}
		}

		if (!Options.bHidden)
		{
			Out.Seconds = FPlatformTime::Seconds() - Started;
			return Out;
		}

		// What lies in each square: pieces by their boxes, triangles by theirs.
		TMap<FIntPoint, TArray<int32>> PiecesIn;
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			ForSquares(Pieces[Index].Bounds, [&PiecesIn, Index](const FIntPoint& At) { PiecesIn.FindOrAdd(At).Add(Index); });
		}
		TMap<FIntPoint, TArray<int32>> TrianglesIn;
		for (int32 Index = 0; Index < Triangles.Num(); ++Index)
		{
			const FTriangle& Each = Triangles[Index];
			FBox Bounds(ForceInit);
			Bounds += Each.A;
			Bounds += Each.B;
			Bounds += Each.C;
			ForSquares(Bounds, [&TrianglesIn, Index](const FIntPoint& At) { TrianglesIn.FindOrAdd(At).Add(Index); });
		}

		// Under the ground: a lot's piece under the lot's base, else under the surface of the streets or the ground at its foot
		// nearest its origin.
		TArray<uint8> Under;
		Under.SetNumZeroed(Pieces.Num());
		ParallelFor(Pieces.Num(), [&](const int32 Index)
		{
			const FPiece& Piece = Pieces[Index];
			const int32* Lot = Piece.Source == EDreamCityAuditSource::Building || Piece.Source == EDreamCityAuditSource::Detached ? LotIndex.Find(Piece.Lot) : nullptr;
			double Ground = 0.0;
			bool bGround = false;
			if (Lot)
			{
				Ground = Data.Lots[*Lot].BaseZ;
				bGround = true;
			}
			else
			{
				const FVector Foot = Piece.Transform.GetLocation();
				double Nearest = TNumericLimits<double>::Max();
				if (const TArray<int32>* Near = TrianglesIn.Find(SquareOf(Foot)))
				{
					for (const int32 Each : *Near)
					{
						double Z = 0.0;
						if (IsGround(Triangles[Each].Kind) && HeightAt(Triangles[Each], FVector2D(Foot), Z) && FMath::Abs(Z - Foot.Z) < Nearest)
						{
							Nearest = FMath::Abs(Z - Foot.Z);
							Ground = Z;
							bGround = true;
						}
					}
				}
			}
			Under[Index] = bGround && Piece.Bounds.Max.Z < Ground - UnderBy ? 1 : 0;
		});

		// In a building: each lot with a building looked into with what stands about it; what of its own, or what stands on its
		// ground, reaches no voxel the outside does is hidden there. A piece of the dressing is looked into in the first lot it
		// stands in.
		TArray<TArray<int32>> OwnPieces;
		OwnPieces.SetNum(Data.Lots.Num());
		TMap<FIntPoint, TArray<int32>> LotsIn;
		for (int32 Index = 0; Index < Data.Lots.Num(); ++Index)
		{
			FBox Bounds(ForceInit);
			for (const FVector2D& Corner : Data.Lots[Index].Polygon)
			{
				Bounds += FVector(Corner, 0.0);
			}
			if (Bounds.IsValid)
			{
				ForSquares(Bounds, [&LotsIn, Index](const FIntPoint& At) { LotsIn.FindOrAdd(At).Add(Index); });
			}
		}
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			const FPiece& Piece = Pieces[Index];
			if (Under[Index])
			{
				continue;
			}
			if (Piece.Source == EDreamCityAuditSource::Building)
			{
				OwnPieces[LotIndex[Piece.Lot]].Add(Index);
				continue;
			}
			const FVector Foot = Piece.Transform.GetLocation();
			if (const TArray<int32>* Near = LotsIn.Find(SquareOf(Foot)))
			{
				int32 First = INDEX_NONE;
				for (const int32 Lot : *Near)
				{
					if ((First == INDEX_NONE || Lot < First) && Inside(Data.Lots[Lot].Polygon, FVector2D(Foot)))
					{
						First = Lot;
					}
				}
				if (First != INDEX_NONE)
				{
					OwnPieces[First].Add(Index);
				}
			}
		}
		TArray<uint8> InBuilding;
		InBuilding.SetNumZeroed(Pieces.Num());
		ParallelFor(Data.Lots.Num(), [&](const int32 LotNumber)
		{
			const TArray<int32>& Own = OwnPieces[LotNumber];
			if (!Own.ContainsByPredicate([&Pieces](const int32 Index) { return Pieces[Index].Source == EDreamCityAuditSource::Building; }))
			{
				return;
			}
			FBox Region(ForceInit);
			for (const int32 Index : Own)
			{
				Region += Pieces[Index].Bounds;
			}
			Region = Region.ExpandBy(2.0 * Options.Voxel);
			FVoxels Voxels(Region, Options.Voxel);
			Voxels.Earth(Data.Lots[LotNumber].BaseZ);
			// Every piece and triangle about it.
			TSet<int32> Pieced;
			TSet<int32> Seen;
			ForSquares(Region, [&](const FIntPoint& At)
			{
				if (const TArray<int32>* Near = PiecesIn.Find(At))
				{
					for (const int32 Index : *Near)
					{
						bool bAlready = false;
						Pieced.Add(Index, &bAlready);
						if (bAlready || !Pieces[Index].Bounds.Intersect(Region))
						{
							continue;
						}
						const FPiece& Piece = Pieces[Index];
						const TArray<FVector3f>& Corners = Piece.Shape->Corners;
						for (int32 Corner = 0; Corner + 2 < Corners.Num(); Corner += 3)
						{
							Voxels.Fill(Piece.Transform.TransformPosition(FVector(Corners[Corner])), Piece.Transform.TransformPosition(FVector(Corners[Corner + 1])),
								Piece.Transform.TransformPosition(FVector(Corners[Corner + 2])));
						}
					}
				}
				if (const TArray<int32>* Near = TrianglesIn.Find(At))
				{
					for (const int32 Index : *Near)
					{
						bool bAlready = false;
						Seen.Add(Index, &bAlready);
						if (!bAlready)
						{
							Voxels.Fill(Triangles[Index].A, Triangles[Index].B, Triangles[Index].C);
						}
					}
				}
			});
			Voxels.Flood();
			for (const int32 Index : Own)
			{
				const FPiece& Piece = Pieces[Index];
				const TArray<FVector3f>& Corners = Piece.Shape->Corners;
				bool bExposed = false;
				for (int32 Corner = 0; Corner + 2 < Corners.Num() && !bExposed; Corner += 3)
				{
					Voxels.Raster(Piece.Transform.TransformPosition(FVector(Corners[Corner])), Piece.Transform.TransformPosition(FVector(Corners[Corner + 1])),
						Piece.Transform.TransformPosition(FVector(Corners[Corner + 2])), [&Voxels, &bExposed](const int64 Voxel) { bExposed |= Voxels.Exposed(Voxel); });
				}
				// A piece that reaches past what was looked into reaches the outside too.
				InBuilding[Index] = !bExposed && Region.IsInside(Piece.Bounds) ? 1 : 0;
			}
		});

		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			const FPiece& Piece = Pieces[Index];
			Out.Looked += 1;
			if (Under[Index] || InBuilding[Index])
			{
				FDreamCityAuditHidden& Hidden = Out.Hidden.AddDefaulted_GetRef();
				Hidden.Why = Under[Index] ? EDreamCityAuditHiding::UnderGround : EDreamCityAuditHiding::InBuilding;
				Hidden.Source = Piece.Source;
				Hidden.Instance = Piece.Instance;
				Hidden.Lot = Piece.Lot;
				Hidden.Mesh = *Piece.Mesh;
				Hidden.Location = Piece.Transform.GetLocation();
			}
		}
		Out.Seconds = FPlatformTime::Seconds() - Started;
		return Out;
	}
}

FString FDreamCityAudit::ToJson() const
{
	using namespace DreamCityAuditPrivate;
	const auto Count = [](const FDreamCityAuditCount& Each) { return FString::Printf(TEXT("{ \"pieces\": %lld, \"triangles\": %lld }"), Each.Pieces, Each.Triangles); };
	TArray<FString> Lines;
	Lines.Add(TEXT("{"));
	Lines.Add(FString::Printf(TEXT("  \"city\": \"%s\","), *Escaped(City)));
	Lines.Add(FString::Printf(TEXT("  \"cellSize\": %.1f,"), CellSize));
	Lines.Add(FString::Printf(TEXT("  \"pieces\": %s,"), *Count(Pieces)));
	Lines.Add(FString::Printf(TEXT("  \"surfaceTriangles\": %lld,"), SurfaceTriangles));
	const auto Block = [&Lines](const TCHAR* Name, const TArray<FString>& Entries, const bool bLast)
	{
		Lines.Add(FString::Printf(TEXT("  \"%s\": {"), Name));
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			Lines.Add(TEXT("    ") + Entries[Index] + (Index + 1 < Entries.Num() ? TEXT(",") : TEXT("")));
		}
		Lines.Add(bLast ? TEXT("  }") : TEXT("  },"));
	};
	TArray<FString> Entries;
	for (const EDreamCityAuditSource Source : { EDreamCityAuditSource::Building, EDreamCityAuditSource::Street, EDreamCityAuditSource::Ground, EDreamCityAuditSource::Detached })
	{
		if (const FDreamCityAuditCount* Each = BySource.Find(Source))
		{
			Entries.Add(FString::Printf(TEXT("\"%s\": %s"), DreamCity::Project::AuditSourceName(Source), *Count(*Each)));
		}
	}
	Block(TEXT("bySource"), Entries, false);
	Entries.Reset();
	for (const FString& Mesh : Heaviest(ByMesh))
	{
		Entries.Add(FString::Printf(TEXT("\"%s\": %s"), *Escaped(Mesh), *Count(ByMesh[Mesh])));
	}
	Block(TEXT("byMesh"), Entries, false);
	Entries.Reset();
	for (const FString& Slot : Heaviest(BySlot))
	{
		Entries.Add(FString::Printf(TEXT("\"%s\": %s"), *Escaped(Slot), *Count(BySlot[Slot])));
	}
	Block(TEXT("bySlot"), Entries, false);
	Entries.Reset();
	TArray<FString> KindNames;
	SurfacesByKind.GetKeys(KindNames);
	KindNames.Sort();
	for (const FString& Kind : KindNames)
	{
		Entries.Add(FString::Printf(TEXT("\"%s\": %lld"), *Kind, SurfacesByKind[Kind]));
	}
	Block(TEXT("surfacesByKind"), Entries, false);
	Entries.Reset();
	for (const FIntPoint& Cell : Heaviest(ByCell))
	{
		Entries.Add(FString::Printf(TEXT("\"%s\": %s"), *Name(Cell), *Count(ByCell[Cell])));
	}
	Block(TEXT("byCell"), Entries, false);
	Lines.Add(FString::Printf(TEXT("  \"looked\": %lld,"), Looked));
	Lines.Add(TEXT("  \"hidden\": ["));
	for (int32 Index = 0; Index < Hidden.Num(); ++Index)
	{
		const FDreamCityAuditHidden& Each = Hidden[Index];
		Lines.Add(FString::Printf(TEXT("    { \"why\": \"%s\", \"source\": \"%s\", \"instance\": \"%s\", \"lot\": \"%s\", \"mesh\": \"%s\", \"at\": [%.1f, %.1f, %.1f] }%s"),
			Each.Why == EDreamCityAuditHiding::InBuilding ? TEXT("in building") : TEXT("under ground"), DreamCity::Project::AuditSourceName(Each.Source),
			*Each.Instance.ToString(), *Each.Lot.ToString(), *Escaped(Each.Mesh), Each.Location.X, Each.Location.Y, Each.Location.Z,
			Index + 1 < Hidden.Num() ? TEXT(",") : TEXT("")));
	}
	Lines.Add(TEXT("  ],"));
	Lines.Add(FString::Printf(TEXT("  \"seconds\": %.2f"), Seconds));
	Lines.Add(TEXT("}"));
	return FString::Join(Lines, TEXT("\n")) + TEXT("\n");
}

FString FDreamCityAudit::Summary(const int32 Top) const
{
	using namespace DreamCityAuditPrivate;
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("%s: %lld pieces, %lld triangles of their meshes, %lld triangles of surfaces"), *City, Pieces.Pieces, Pieces.Triangles, SurfaceTriangles));
	for (const EDreamCityAuditSource Source : { EDreamCityAuditSource::Building, EDreamCityAuditSource::Street, EDreamCityAuditSource::Ground, EDreamCityAuditSource::Detached })
	{
		if (const FDreamCityAuditCount* Each = BySource.Find(Source))
		{
			Lines.Add(FString::Printf(TEXT("  %-9s %8lld pieces %11lld triangles"), DreamCity::Project::AuditSourceName(Source), Each->Pieces, Each->Triangles));
		}
	}
	const auto Table = [&Lines, Top](const TCHAR* Title, const TArray<FString>& Keys, TFunctionRef<const FDreamCityAuditCount&(int32)> CountOf)
	{
		Lines.Add(FString::Printf(TEXT("%s (%d), the most triangles first:"), Title, Keys.Num()));
		for (int32 Index = 0; Index < FMath::Min(Top, Keys.Num()); ++Index)
		{
			const FDreamCityAuditCount& Each = CountOf(Index);
			Lines.Add(FString::Printf(TEXT("  %8lld pieces %11lld triangles  %s"), Each.Pieces, Each.Triangles, Keys[Index].IsEmpty() ? TEXT("(the engine's cube)") : *Keys[Index]));
		}
	};
	const TArray<FString> Meshes = Heaviest(ByMesh);
	Table(TEXT("Meshes"), Meshes, [this, &Meshes](const int32 Index) -> const FDreamCityAuditCount& { return ByMesh[Meshes[Index]]; });
	const TArray<FString> Slots = Heaviest(BySlot);
	Table(TEXT("Kit slots"), Slots, [this, &Slots](const int32 Index) -> const FDreamCityAuditCount& { return BySlot[Slots[Index]]; });
	const TArray<FIntPoint> Cells = Heaviest(ByCell);
	TArray<FString> CellNames;
	for (const FIntPoint& Cell : Cells)
	{
		CellNames.Add(FString::Printf(TEXT("cell %s (%.0f m)"), *Name(Cell), CellSize / 100.0));
	}
	Table(TEXT("Cells"), CellNames, [this, &Cells](const int32 Index) -> const FDreamCityAuditCount& { return ByCell[Cells[Index]]; });
	int32 InBuilding = 0;
	for (const FDreamCityAuditHidden& Each : Hidden)
	{
		InBuilding += Each.Why == EDreamCityAuditHiding::InBuilding ? 1 : 0;
	}
	Lines.Add(FString::Printf(TEXT("Hidden: %d of %lld pieces looked into -- %d in a building, %d under the ground"), Hidden.Num(), Looked, InBuilding, Hidden.Num() - InBuilding));
	for (int32 Index = 0; Index < FMath::Min(Top, Hidden.Num()); ++Index)
	{
		const FDreamCityAuditHidden& Each = Hidden[Index];
		Lines.Add(FString::Printf(TEXT("  %-12s %-8s %s at (%.0f, %.0f, %.0f), lot %s"), Each.Why == EDreamCityAuditHiding::InBuilding ? TEXT("in building") : TEXT("under ground"),
			DreamCity::Project::AuditSourceName(Each.Source), Each.Mesh.IsEmpty() ? TEXT("(the engine's cube)") : *Each.Mesh, Each.Location.X, Each.Location.Y, Each.Location.Z,
			*Each.Lot.ToString()));
	}
	Lines.Add(FString::Printf(TEXT("(%.2f s)"), Seconds));
	return FString::Join(Lines, TEXT("\n")) + TEXT("\n");
}
