// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarCells.h"

#include "Async/ParallelFor.h"
#include "Async/TaskGraphInterfaces.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityRuntimeComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "Generators/MarchingCubes.h"
#include "MeshSimplification.h"

namespace DreamCityFarCellsPrivate
{
	using UE::Geometry::FDynamicMesh3;

	/** A shell's voxels: a cell's size over this, a metre at least. */
	constexpr double VoxelsAcross = 96.0;
	constexpr double LeastVoxel = 100.0;

	/** Adds a surface of triangles to Mesh, its corners welded where they lie at one place: one piece of the city. Wound as
	 *  the asset winds them, (b - a) x (c - a) out. */
	class FPiece
	{
	public:
		explicit FPiece(FDynamicMesh3& InMesh)
			: Mesh(InMesh)
		{
		}

		void Triangle(const FVector& A, const FVector& B, const FVector& C)
		{
			if (FVector::CrossProduct(B - A, C - A).SizeSquared() <= UE_SMALL_NUMBER)
			{
				return;
			}
			// One that would make an edge three triangles share, or lie on one there already facing the other way -- the
			// two faces of a piece flattened to nothing -- gets corners of its own: the simplifier takes two at most.
			if (Mesh.AppendTriangle(Vertex(A), Vertex(B), Vertex(C)) < 0)
			{
				Mesh.AppendTriangle(Mesh.AppendVertex(FVector3d(A)), Mesh.AppendVertex(FVector3d(B)), Mesh.AppendVertex(FVector3d(C)));
			}
		}

		void Surface(const FDreamCitySurfaceMesh& Surface)
		{
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				Triangle(FVector(Surface.Positions[Surface.Indices[Index]]), FVector(Surface.Positions[Surface.Indices[Index + 1]]), FVector(Surface.Positions[Surface.Indices[Index + 2]]));
			}
		}

	private:
		FDynamicMesh3& Mesh;
		TMap<FVector, int32> Vertices;

		int32 Vertex(const FVector& Place)
		{
			if (const int32* Found = Vertices.Find(Place))
			{
				return *Found;
			}
			return Vertices.Add(Place, Mesh.AppendVertex(FVector3d(Place)));
		}
	};

	/** The engine's unit cube (DreamCity::BoxMesh, a metre across about its middle) where Transform puts it: a piece with
	 *  no mesh, as the bake draws it. */
	void Box(FDynamicMesh3& Mesh, const FTransform& Transform)
	{
		FPiece Piece(Mesh);
		const bool bMirrored = DreamCityBakeSource::IsMirrored(Transform);
		const auto Corner = [&Transform](const int32 Bits)
		{
			return Transform.TransformPosition(FVector(Bits & 1 ? 50.0 : -50.0, Bits & 2 ? 50.0 : -50.0, Bits & 4 ? 50.0 : -50.0));
		};
		static const int32 Faces[6][4] = { { 0, 2, 3, 1 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 4, 6, 2 }, { 1, 3, 7, 5 } };
		for (const int32* Face : Faces)
		{
			const int32 B = bMirrored ? 3 : 1;
			const int32 D = bMirrored ? 1 : 3;
			Piece.Triangle(Corner(Face[0]), Corner(Face[B]), Corner(Face[2]));
			Piece.Triangle(Corner(Face[0]), Corner(Face[2]), Corner(Face[D]));
		}
	}

	/** A cell's lots' buildings, every polygon and piece, into Mesh: grown again from the asset as the bake grew them. */
	void Gather(const UDreamCityData& Data, const FDreamCityExpansion& Expansion, TConstArrayView<int32> Lots, FDynamicMesh3& Mesh)
	{
		for (const int32 Index : Lots)
		{
			const FDreamCityBuilding Building = DreamCity::GrowBuilding(Data.Lots[Index], Expansion);
			// Its polygons, as the bake gathers them.
			TArray<FDreamCitySurfaceMesh> Polygons;
			TArray<FDreamCityInstanceGroup> None;
			FDreamCityBuildingTarget Gathered(Polygons, None);
			for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
			{
				Gathered.AddPolygon(Polygon);
			}
			for (const FDreamCitySurfaceMesh& Surface : Polygons)
			{
				FPiece(Mesh).Surface(Surface);
			}
			// Its pieces: as the bake made them of triangles, else their meshes placed, or the box of one without.
			for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
			{
				FPiece Into(Mesh);
				if (const TArray<FDreamCitySurfaceMesh>* Made = Data.FindMadePiece(Piece.Instance))
				{
					for (const FDreamCitySurfaceMesh& Surface : *Made)
					{
						Into.Surface(Surface);
					}
					continue;
				}
				if (Piece.Mesh.IsEmpty())
				{
					Box(Mesh, Piece.Transform);
					continue;
				}
				// A mesh with no source to read -- one not there -- is drawn nowhere, so not here either.
				DreamCityBakeSource::Read(Piece, Piece.Transform, [&Into](const FDreamCitySurfaceLayout&, const DreamCityBakeSource::FPlacedTriangle& Triangle)
				{
					// Turned to wind as the asset does, out the way the triangle faces.
					const FVector& A = Triangle.Corners[0].Position;
					const FVector* B = &Triangle.Corners[1].Position;
					const FVector* C = &Triangle.Corners[2].Position;
					if (FVector::DotProduct(FVector::CrossProduct(*B - A, *C - A), Triangle.Facing) < 0.0)
					{
						Swap(B, C);
					}
					Into.Triangle(A, *B, *C);
				});
			}
		}
	}

	/** The most voxels a shell is found in; past it the voxels grow. */
	constexpr int64 MostVoxels = 16 << 20;

	/**
	 * A cell's buildings as one closed shell, whatever they are made of: the voxels Voxel cm across their triangles pass
	 * through, and every voxel the outside cannot reach past those -- the rooms behind a building's walls, made of panels or
	 * of polygons alike -- solid; its surface found by marching cubes midway between solid and not, and turned to face out,
	 * as the asset winds. Many pieces a few centimetres apart are one surface, as they look from far away.
	 */
	FDynamicMesh3 Shell(const FDynamicMesh3& Gathered, double Voxel)
	{
		const UE::Geometry::FAxisAlignedBox3d Bounds = Gathered.GetBounds();
		FVector3d Size = Bounds.Max - Bounds.Min;
		int64 Nx = 0;
		int64 Ny = 0;
		int64 Nz = 0;
		for (;;)
		{
			Nx = FMath::CeilToInt64(Size.X / Voxel) + 4;
			Ny = FMath::CeilToInt64(Size.Y / Voxel) + 4;
			Nz = FMath::CeilToInt64(Size.Z / Voxel) + 4;
			if (Nx * Ny * Nz <= MostVoxels)
			{
				break;
			}
			Voxel *= 1.25;
		}
		const FVector3d Origin = Bounds.Min - FVector3d(2.0 * Voxel);
		const auto IndexOf = [Nx, Ny](const int64 X, const int64 Y, const int64 Z) { return X + Nx * (Y + Ny * Z); };
		// 0 nothing yet, 1 what the triangles pass through, 2 outside.
		TArray<uint8> Cells;
		Cells.SetNumZeroed(Nx * Ny * Nz);
		for (const int32 Triangle : Gathered.TriangleIndicesItr())
		{
			FVector3d A, B, C;
			Gathered.GetTriVertices(Triangle, A, B, C);
			const double Longest = FMath::Max3((B - A).Length(), (C - A).Length(), (C - B).Length());
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Longest / (Voxel * 0.5)));
			for (int32 I = 0; I <= Steps; ++I)
			{
				for (int32 J = 0; I + J <= Steps; ++J)
				{
					const FVector3d Point = A + (B - A) * (double(I) / Steps) + (C - A) * (double(J) / Steps);
					const FVector3d Local = (Point - Origin) / Voxel;
					const int64 X = FMath::Clamp<int64>(FMath::FloorToInt64(Local.X), 0, Nx - 1);
					const int64 Y = FMath::Clamp<int64>(FMath::FloorToInt64(Local.Y), 0, Ny - 1);
					const int64 Z = FMath::Clamp<int64>(FMath::FloorToInt64(Local.Z), 0, Nz - 1);
					Cells[IndexOf(X, Y, Z)] = 1;
				}
			}
		}
		// The outside: every empty voxel reached from the edge of the grid.
		TArray<int64> Queue;
		const auto Reach = [&Cells, &Queue](const int64 Index)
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
					if (X == 0 || Y == 0 || Z == 0 || X == Nx - 1 || Y == Ny - 1 || Z == Nz - 1)
					{
						Reach(IndexOf(X, Y, Z));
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
		Queue.Empty();

		// Its surface, the corners of the cubes at the voxels' middles.
		UE::Geometry::FMarchingCubes Cubes;
		Cubes.CubeSize = Voxel;
		Cubes.Bounds = UE::Geometry::FAxisAlignedBox3d(Origin + FVector3d(Voxel * 0.5), Origin + FVector3d((Nx - 0.5) * Voxel, (Ny - 0.5) * Voxel, (Nz - 0.5) * Voxel));
		Cubes.IsoValue = 0.5;
		Cubes.bEnableValueCaching = false;
		// One thread: the cubes found in one order, so the same cell is the same shell, and simplifies the same, every time.
		Cubes.bParallelCompute = false;
		Cubes.Implicit = [&Cells, IndexOf, Origin, Voxel, Nx, Ny, Nz](const FVector3d& Point)
		{
			const FVector3d Local = (Point - Origin) / Voxel - FVector3d(0.5);
			const int64 X = FMath::Clamp<int64>(FMath::RoundToInt64(Local.X), 0, Nx - 1);
			const int64 Y = FMath::Clamp<int64>(FMath::RoundToInt64(Local.Y), 0, Ny - 1);
			const int64 Z = FMath::Clamp<int64>(FMath::RoundToInt64(Local.Z), 0, Nz - 1);
			return Cells[IndexOf(X, Y, Z)] == 2 ? 0.0 : 1.0;
		};
		FDynamicMesh3 Out(&Cubes.Generate());
		// Facing out as the asset winds, (b - a) x (c - a): what it holds, measured so, is more than nothing.
		double Volume = 0;
		for (const int32 Triangle : Out.TriangleIndicesItr())
		{
			FVector3d A, B, C;
			Out.GetTriVertices(Triangle, A, B, C);
			Volume += FVector3d::DotProduct(A, FVector3d::CrossProduct(B, C));
		}
		if (Volume < 0.0)
		{
			Out.ReverseOrientation(false);
		}
		return Out;
	}

	/** Mesh's triangles as a surface of the asset's, each with corners of its own: drawn flat, as a building's sides
	 *  are, not rounded over its corners. */
	void Store(const FDynamicMesh3& Mesh, FDreamCitySurfaceMesh& Out)
	{
		Out.Kind = EDreamCitySurfaceKind::Building;
		Out.Positions.Reserve(Mesh.TriangleCount() * 3);
		Out.UVs.Init(FVector2f::ZeroVector, Mesh.TriangleCount() * 3);
		Out.Indices.Reserve(Mesh.TriangleCount() * 3);
		for (const int32 Triangle : Mesh.TriangleIndicesItr())
		{
			const UE::Geometry::FIndex3i Corners = Mesh.GetTriangle(Triangle);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Out.Indices.Add(Out.Positions.Add(FVector3f(Mesh.GetVertex(Corners[Corner]))));
			}
		}
	}
}

namespace DreamCity::Project
{
	int32 MakeFarCells(UDreamCityData& Data, const double CellSize, const int32 Triangles)
	{
		using namespace DreamCityFarCellsPrivate;
		Data.FarCells.Reset();
		Data.FarCellSize = CellSize;
		if (CellSize <= 0.0)
		{
			return 0;
		}
		const TSharedRef<const FDreamCityExpansion> Expansion = Data.GetExpansionSnapshot();
		TMap<FIntPoint, TArray<int32>> LotsByCell;
		for (int32 Index = 0; Index < Data.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = Data.Lots[Index];
			if (!Lot.Polygon.IsEmpty() && Expansion->FindGrammar(Lot.Grammar) && !Data.IsDetached(Lot.Id))
			{
				LotsByCell.FindOrAdd(UDreamCityRuntimeComponent::CellOfLot(Lot, CellSize)).Add(Index);
			}
		}
		LotsByCell.KeySort([](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });

		// A few cells at a time: gathered here, where meshes' sources are read, then simplified side by side.
		const DreamCityBakeSource::FScope Reading;
		TArray<TPair<FIntPoint, TArray<int32>>> Cells = LotsByCell.Array();
		const int32 Batch = FMath::Max(1, FTaskGraphInterface::Get().GetNumWorkerThreads() + 1);
		for (int32 First = 0; First < Cells.Num(); First += Batch)
		{
			const int32 Count = FMath::Min(Batch, Cells.Num() - First);
			TArray<FDynamicMesh3> Meshes;
			Meshes.SetNum(Count);
			for (int32 Each = 0; Each < Count; ++Each)
			{
				Gather(Data, *Expansion, Cells[First + Each].Value, Meshes[Each]);
			}
			// More than the cell may have: its shell, simplified.
			const double Voxel = FMath::Max(LeastVoxel, CellSize / VoxelsAcross);
			ParallelFor(Count, [&Meshes, Triangles, Voxel](const int32 Each)
			{
				if (Meshes[Each].TriangleCount() > Triangles)
				{
					const UE::Geometry::FAxisAlignedBox3d Held = Meshes[Each].GetBounds();
					Meshes[Each] = Shell(Meshes[Each], Voxel);
					UE::Geometry::FQEMSimplification Simplifier(&Meshes[Each]);
					Simplifier.SimplifyToTriangleCount(Triangles);
					// A vertex a collapse put past what the cell holds, a voxel round it, taken back to it.
					const FVector3d Low = Held.Min - FVector3d(Voxel);
					const FVector3d High = Held.Max + FVector3d(Voxel);
					for (const int32 Vertex : Meshes[Each].VertexIndicesItr())
					{
						const FVector3d At = Meshes[Each].GetVertex(Vertex);
						Meshes[Each].SetVertex(Vertex, FVector3d(FMath::Clamp(At.X, Low.X, High.X), FMath::Clamp(At.Y, Low.Y, High.Y), FMath::Clamp(At.Z, Low.Z, High.Z)));
					}
				}
			});
			for (int32 Each = 0; Each < Count; ++Each)
			{
				if (Meshes[Each].TriangleCount() > 0)
				{
					FDreamCityFarCell& Far = Data.FarCells.AddDefaulted_GetRef();
					Far.Cell = Cells[First + Each].Key;
					Store(Meshes[Each], Far.Mesh);
				}
			}
		}
		return Data.FarCells.Num();
	}
}
