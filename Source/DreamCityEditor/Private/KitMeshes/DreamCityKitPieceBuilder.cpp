// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitPieceBuilder.h"

#include "StaticMeshAttributes.h"

namespace DreamCity::KitMeshes
{
	const TCHAR* SurfaceName(const ESurface Surface)
	{
		switch (Surface)
		{
		case ESurface::Wall:
			return TEXT("Wall");
		case ESurface::Stone:
			return TEXT("Stone");
		case ESurface::Trim:
			return TEXT("Trim");
		case ESurface::Glass:
			return TEXT("Glass");
		case ESurface::Metal:
			return TEXT("Metal");
		case ESurface::Roof:
			return TEXT("Roof");
		case ESurface::Wood:
			return TEXT("Wood");
		case ESurface::Plaster:
			return TEXT("Plaster");
		case ESurface::Shoji:
			return TEXT("Shoji");
		case ESurface::Noren:
			return TEXT("Noren");
		case ESurface::RoofTile:
			return TEXT("RoofTile");
		case ESurface::Shadow:
			return TEXT("Shadow");
		case ESurface::Ashlar:
			return TEXT("Ashlar");
		case ESurface::ClayTile:
			return TEXT("ClayTile");
		case ESurface::Slate:
			return TEXT("Slate");
		case ESurface::Hedge:
			return TEXT("Hedge");
		case ESurface::Crop:
			return TEXT("Crop");
		case ESurface::Paint:
			return TEXT("Paint");
		case ESurface::PaintGreen:
			return TEXT("PaintGreen");
		case ESurface::Leaves:
			return TEXT("Leaves");
		case ESurface::Lens:
			return TEXT("Lens");
		case ESurface::Ceramic:
			return TEXT("Ceramic");
		case ESurface::PaleGlass:
			return TEXT("PaleGlass");
		case ESurface::Aluminium:
			return TEXT("Aluminium");
		case ESurface::SignalLens:
			return TEXT("SignalLens");
		case ESurface::SignPlate:
			return TEXT("SignPlate");
		case ESurface::SignRed:
			return TEXT("SignRed");
		case ESurface::SignWhite:
			return TEXT("SignWhite");
		case ESurface::Stain:
			return TEXT("Stain");
		case ESurface::Hazard:
			return TEXT("Hazard");
		case ESurface::GuideBlue:
			return TEXT("GuideBlue");
		case ESurface::Timetable:
			return TEXT("Timetable");
		case ESurface::Lightbox:
			return TEXT("Lightbox");
		case ESurface::LightStrip:
			return TEXT("LightStrip");
		case ESurface::Litter:
			return TEXT("Litter");
		case ESurface::LeavesAutumn:
			return TEXT("LeavesAutumn");
		case ESurface::Snow:
			return TEXT("Snow");
		case ESurface::Pane:
			return TEXT("Pane");
		case ESurface::Showcase:
			return TEXT("Showcase");
		case ESurface::Shutter:
			return TEXT("Shutter");
		case ESurface::ShutterDown:
			return TEXT("ShutterDown");
		case ESurface::LedWrap:
			return TEXT("LedWrap");
		case ESurface::Hologram:
			return TEXT("Hologram");
		default:
			return TEXT("Surface");
		}
	}

	FPieceBuilder::FPieceBuilder(const FVector& Forward, const FVector& Up, const FVector& InPivot)
		: Pivot(InPivot)
	{
		// The same turn a .dck slot makes from the mesh's axes to the scope's, undone.
		const FVector Out = FVector::CrossProduct(Forward, Up);
		const FQuat MeshToSlot(FMatrix(FVector(Forward.X, Up.X, Out.X), FVector(Forward.Y, Up.Y, Out.Y), FVector(Forward.Z, Up.Z, Out.Z), FVector::ZeroVector));
		ToMesh = MeshToSlot.Inverse();
	}

	void FPieceBuilder::Add(const FCorner& A, const FCorner& B, const FCorner& C, const ESurface Surface)
	{
		FTriangle& Triangle = Triangles.AddDefaulted_GetRef();
		Triangle.Corners[0] = A;
		Triangle.Corners[1] = B;
		Triangle.Corners[2] = C;
		Triangle.Surface = Surface;
	}

	void FPieceBuilder::Polygon(const TConstArrayView<FVector> Corners, const FVector& Out, const ESurface Surface)
	{
		if (Corners.Num() < 3)
		{
			return;
		}
		// Newell's normal: right-handed about the corners' order.
		FVector Normal = FVector::ZeroVector;
		for (int32 Index = 0; Index < Corners.Num(); ++Index)
		{
			const FVector& A = Corners[Index];
			const FVector& B = Corners[(Index + 1) % Corners.Num()];
			Normal.X += (A.Y - B.Y) * (A.Z + B.Z);
			Normal.Y += (A.Z - B.Z) * (A.X + B.X);
			Normal.Z += (A.X - B.X) * (A.Y + B.Y);
		}
		if (Normal.SizeSquared() < 1e-8)
		{
			return;
		}
		const bool bReverse = FVector::DotProduct(Normal, Out) < 0.0;
		Normal = (bReverse ? -Normal : Normal).GetSafeNormal();
		const auto At = [&Corners, bReverse](const int32 Index) { return Corners[bReverse ? Corners.Num() - 1 - Index : Index]; };
		for (int32 Index = 1; Index + 1 < Corners.Num(); ++Index)
		{
			Add({ At(0), Normal }, { At(Index), Normal }, { At(Index + 1), Normal }, Surface);
		}
	}

	void FPieceBuilder::SmoothQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
		const FVector& NormalA, const FVector& NormalB, const FVector& NormalC, const FVector& NormalD, const ESurface Surface)
	{
		Add({ A, NormalA.GetSafeNormal() }, { B, NormalB.GetSafeNormal() }, { C, NormalC.GetSafeNormal() }, Surface);
		Add({ A, NormalA.GetSafeNormal() }, { C, NormalC.GetSafeNormal() }, { D, NormalD.GetSafeNormal() }, Surface);
	}

	void FPieceBuilder::Box(const FVector& Min, const FVector& Max, const ESurface Surface, const uint8 Skip)
	{
		if (Max.X - Min.X <= UE_KINDA_SMALL_NUMBER || Max.Y - Min.Y <= UE_KINDA_SMALL_NUMBER || Max.Z - Min.Z <= UE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const double X = Side ? Max.X : Min.X;
			const double Y = Side ? Max.Y : Min.Y;
			const double Z = Side ? Max.Z : Min.Z;
			const double Sign = Side ? 1.0 : -1.0;
			if (!(Skip & (Side ? Faces::Right : Faces::Left)))
			{
				Polygon({ FVector(X, Min.Y, Min.Z), FVector(X, Max.Y, Min.Z), FVector(X, Max.Y, Max.Z), FVector(X, Min.Y, Max.Z) }, FVector(Sign, 0, 0), Surface);
			}
			if (!(Skip & (Side ? Faces::Top : Faces::Bottom)))
			{
				Polygon({ FVector(Min.X, Y, Min.Z), FVector(Max.X, Y, Min.Z), FVector(Max.X, Y, Max.Z), FVector(Min.X, Y, Max.Z) }, FVector(0, Sign, 0), Surface);
			}
			if (!(Skip & (Side ? Faces::Front : Faces::Back)))
			{
				Polygon({ FVector(Min.X, Min.Y, Z), FVector(Max.X, Min.Y, Z), FVector(Max.X, Max.Y, Z), FVector(Min.X, Max.Y, Z) }, FVector(0, 0, Sign), Surface);
			}
		}
	}

	void FPieceBuilder::Prism(const TConstArrayView<FVector2D> Profile, const FVector& U, const FVector& V, const FVector& W, const double From, const double To, const ESurface Surface)
	{
		if (Profile.Num() < 3)
		{
			return;
		}
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Point : Profile)
		{
			Centre += Point / Profile.Num();
		}
		const auto At = [&U, &V, &W](const FVector2D& Point, const double Along) { return U * Point.X + V * Point.Y + W * Along; };
		TArray<FVector> Start;
		TArray<FVector> End;
		for (int32 Index = 0; Index < Profile.Num(); ++Index)
		{
			const FVector2D& A = Profile[Index];
			const FVector2D& B = Profile[(Index + 1) % Profile.Num()];
			const FVector2D Away = (A + B) * 0.5 - Centre;
			Polygon({ At(A, From), At(B, From), At(B, To), At(A, To) }, U * Away.X + V * Away.Y, Surface);
			Start.Add(At(A, From));
			End.Add(At(A, To));
		}
		const double Sign = To >= From ? 1.0 : -1.0;
		Polygon(Start, -W * Sign, Surface);
		Polygon(End, W * Sign, Surface);
	}

	int32 FPieceBuilder::NumTriangles() const
	{
		return Triangles.Num();
	}

	TArray<ESurface> FPieceBuilder::SurfacesUsed() const
	{
		TArray<ESurface> Used;
		for (int32 Surface = 0; Surface < static_cast<int32>(ESurface::Num); ++Surface)
		{
			if (Triangles.ContainsByPredicate([Surface](const FTriangle& Triangle) { return static_cast<int32>(Triangle.Surface) == Surface; }))
			{
				Used.Add(static_cast<ESurface>(Surface));
			}
		}
		return Used;
	}

	FMeshDescription FPieceBuilder::MakeMeshDescription() const
	{
		FMeshDescription Mesh;
		FStaticMeshAttributes Attributes(Mesh);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(1);

		TMap<ESurface, FPolygonGroupID> Groups;
		for (const ESurface Surface : SurfacesUsed())
		{
			const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
			SlotNames[Group] = FName(SurfaceName(Surface));
			Groups.Add(Surface, Group);
		}

		// Corners at the same place share a vertex; each keeps its own normal and texture coordinate.
		TMap<FIntVector, FVertexID> Welded;
		const auto VertexAt = [&](const FVector& Position)
		{
			const FIntVector Key(FMath::RoundToInt(Position.X * 100.0), FMath::RoundToInt(Position.Y * 100.0), FMath::RoundToInt(Position.Z * 100.0));
			if (const FVertexID* Found = Welded.Find(Key))
			{
				return *Found;
			}
			const FVertexID Vertex = Mesh.CreateVertex();
			Positions[Vertex] = FVector3f(Position);
			return Welded.Add(Key, Vertex);
		};

		for (const FTriangle& Triangle : Triangles)
		{
			// Texture coordinates: the corners projected along the face's main axis, in metres.
			const FVector& A = Triangle.Corners[0].Position;
			const FVector Flat = FVector::CrossProduct(Triangle.Corners[1].Position - A, Triangle.Corners[2].Position - A).GetAbs();
			// UE winds a front face the other way round: (C - A) x (B - A) faces out.
			const FCorner* Ordered[3] = { &Triangle.Corners[0], &Triangle.Corners[2], &Triangle.Corners[1] };
			FVertexID Vertices[3];
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Vertices[Corner] = VertexAt(ToMesh.RotateVector(Ordered[Corner]->Position - Pivot));
			}
			if (Vertices[0] == Vertices[1] || Vertices[1] == Vertices[2] || Vertices[2] == Vertices[0])
			{
				continue;
			}
			FVertexInstanceID Instances[3];
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FCorner& Each = *Ordered[Corner];
				const FVector& At = Each.Position;
				FVector2D UV;
				if (Flat.Z >= Flat.X && Flat.Z >= Flat.Y)
				{
					UV = FVector2D(At.X, -At.Y);
				}
				else if (Flat.X >= Flat.Y)
				{
					UV = FVector2D(At.Z, -At.Y);
				}
				else
				{
					UV = FVector2D(At.X, At.Z);
				}
				const FVertexInstanceID Instance = Mesh.CreateVertexInstance(Vertices[Corner]);
				Normals[Instance] = FVector3f(ToMesh.RotateVector(Each.Normal));
				UVs.Set(Instance, 0, FVector2f(UV * 0.01));
				Instances[Corner] = Instance;
			}
			Mesh.CreateTriangle(Groups[Triangle.Surface], Instances);
		}
		return Mesh;
	}
}
