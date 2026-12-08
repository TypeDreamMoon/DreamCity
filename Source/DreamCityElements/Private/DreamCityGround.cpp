// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGround.h"

#include "Components/PrimitiveComponent.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "Engine/World.h"
#include "Misc/ScopeRWLock.h"
#include "UObject/ObjectKey.h"

namespace DreamCityGroundPrivate
{
	/** How big a square of the grid that finds a city's ground triangles is, cm. */
	constexpr double GridSize = 800.0;

	/** Layers nearer than this are one, cm. */
	constexpr double SameLayer = 1.0;

	/** How far up a triangle must face to be ground, of its normal's length: a ramp is, a kerb's face is not. */
	constexpr double FacesUp = 0.2;

	/** One city's ground triangles, by the squares of the grid their bounds reach: each its surface's index and the index
	 *  of its first corner in that surface's Indices. */
	struct FGroundGrid
	{
		int32 Surfaces = 0;
		int64 Corners = 0;
		TMap<FIntPoint, TArray<TPair<int32, int32>>> Squares;
	};

	FRWLock& GridsLock()
	{
		static FRWLock Lock;
		return Lock;
	}

	TMap<TObjectKey<UDreamCityData>, TSharedPtr<const FGroundGrid>>& Grids()
	{
		static TMap<TObjectKey<UDreamCityData>, TSharedPtr<const FGroundGrid>> Kept;
		return Kept;
	}

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / GridSize), FMath::FloorToInt32(Point.Y / GridSize));
	}

	/** How many surfaces and corners City has: a city baked again has others, and its grid is made again. */
	int64 CornersOf(const UDreamCityData& City)
	{
		int64 Corners = 0;
		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			Corners += Surface.Indices.Num();
		}
		return Corners;
	}

	TSharedPtr<const FGroundGrid> MakeGrid(const UDreamCityData& City)
	{
		TSharedPtr<FGroundGrid> Grid = MakeShared<FGroundGrid>();
		Grid->Surfaces = City.Surfaces.Num();
		for (int32 Surface = 0; Surface < City.Surfaces.Num(); ++Surface)
		{
			const FDreamCitySurfaceMesh& Mesh = City.Surfaces[Surface];
			Grid->Corners += Mesh.Indices.Num();
			if (!DreamCity::Ground::IsGround(Mesh.Kind))
			{
				continue;
			}
			for (int32 First = 0; First + 2 < Mesh.Indices.Num(); First += 3)
			{
				const FVector3f& A = Mesh.Positions[Mesh.Indices[First]];
				const FVector3f& B = Mesh.Positions[Mesh.Indices[First + 1]];
				const FVector3f& C = Mesh.Positions[Mesh.Indices[First + 2]];
				const FVector3f Normal = FVector3f::CrossProduct(B - A, C - A);
				const double Length = Normal.Size();
				if (Length <= UE_KINDA_SMALL_NUMBER || FMath::Abs(Normal.Z) < FacesUp * Length)
				{
					continue;
				}
				const FIntPoint From = SquareOf(FVector2D(FMath::Min3(A.X, B.X, C.X), FMath::Min3(A.Y, B.Y, C.Y)));
				const FIntPoint To = SquareOf(FVector2D(FMath::Max3(A.X, B.X, C.X), FMath::Max3(A.Y, B.Y, C.Y)));
				for (int32 Y = From.Y; Y <= To.Y; ++Y)
				{
					for (int32 X = From.X; X <= To.X; ++X)
					{
						Grid->Squares.FindOrAdd(FIntPoint(X, Y)).Emplace(Surface, First);
					}
				}
			}
		}
		return Grid;
	}

	/** City's grid, made the first time it is asked of and again once it is baked anew. */
	TSharedPtr<const FGroundGrid> GridOf(const UDreamCityData& City)
	{
		const int64 Corners = CornersOf(City);
		{
			FReadScopeLock Reading(GridsLock());
			if (const TSharedPtr<const FGroundGrid>* Kept = Grids().Find(TObjectKey<UDreamCityData>(&City));
				Kept && (*Kept)->Surfaces == City.Surfaces.Num() && (*Kept)->Corners == Corners)
			{
				return *Kept;
			}
		}
		TSharedPtr<const FGroundGrid> Made = MakeGrid(City);
		FWriteScopeLock Writing(GridsLock());
		// Of the cities gone, the grids let go.
		for (auto It = Grids().CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		Grids().Add(TObjectKey<UDreamCityData>(&City), Made);
		return Made;
	}

	/** Where a triangle is over Point, the height of its plane there: false where Point is outside it, in plan. */
	bool HeightOver(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector2D& Point, double& OutZ)
	{
		const FVector2D PA(A.X, A.Y);
		const FVector2D PB(B.X, B.Y);
		const FVector2D PC(C.X, C.Y);
		const double Area = FVector2D::CrossProduct(PB - PA, PC - PA);
		if (FMath::Abs(Area) <= UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		const double U = FVector2D::CrossProduct(PC - PB, Point - PB) / Area;
		const double V = FVector2D::CrossProduct(PA - PC, Point - PC) / Area;
		const double W = 1.0 - U - V;
		constexpr double Edge = -1.0e-6;
		if (U < Edge || V < Edge || W < Edge)
		{
			return false;
		}
		OutZ = U * A.Z + V * B.Z + W * C.Z;
		return true;
	}
}

namespace DreamCity::Ground
{
	EDreamCityGroundCollision CollisionAt(const UWorld& World, const FVector2D& Point)
	{
		check(IsInGameThread());
		bool bDrawn = false;
		bool bColliding = false;
		DreamCity::Drawn::ForEachDrawnNow([&](const FDreamCityDrawnCell& Cell)
		{
			if (bColliding || !Cell.Owner || Cell.Owner->GetWorld() != &World)
			{
				return;
			}
			for (const UPrimitiveComponent* Ground : Cell.Ground)
			{
				const FBox Box = Ground ? Ground->Bounds.GetBox() : FBox(ForceInit);
				if (!Box.IsValid || Point.X < Box.Min.X || Point.X > Box.Max.X || Point.Y < Box.Min.Y || Point.Y > Box.Max.Y)
				{
					continue;
				}
				bDrawn = true;
				bColliding |= Ground->IsRegistered() && Ground->IsCollisionEnabled() && Ground->BodyInstance.IsValidBodyInstance();
			}
		});
		return bColliding ? EDreamCityGroundCollision::Ready : bDrawn ? EDreamCityGroundCollision::Cooking : EDreamCityGroundCollision::NotDrawn;
	}

	bool IsGround(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Building:
		case EDreamCitySurfaceKind::StreetPiece:
		case EDreamCitySurfaceKind::Viaduct:
		case EDreamCitySurfaceKind::Rail:
		case EDreamCitySurfaceKind::Tunnel:
		case EDreamCitySurfaceKind::Retaining:
		case EDreamCitySurfaceKind::Lamp:
		case EDreamCitySurfaceKind::Cable:
		case EDreamCitySurfaceKind::Glazing:
		case EDreamCitySurfaceKind::Lettering:
		case EDreamCitySurfaceKind::LightPanel:
		case EDreamCitySurfaceKind::LiftGlass:
			return false;
		default:
			return true;
		}
	}

	void HeightsAt(const UDreamCityData& City, const FVector2D& Point, TArray<FDreamCityGroundLayer>& Out)
	{
		using namespace DreamCityGroundPrivate;
		Out.Reset();
		const TSharedPtr<const FGroundGrid> Grid = GridOf(City);
		const TArray<TPair<int32, int32>>* Square = Grid ? Grid->Squares.Find(SquareOf(Point)) : nullptr;
		if (!Square)
		{
			return;
		}
		for (const TPair<int32, int32>& Each : *Square)
		{
			const FDreamCitySurfaceMesh& Mesh = City.Surfaces[Each.Key];
			const int32 First = Each.Value;
			double Z = 0.0;
			if (HeightOver(Mesh.Positions[Mesh.Indices[First]], Mesh.Positions[Mesh.Indices[First + 1]], Mesh.Positions[Mesh.Indices[First + 2]], Point, Z))
			{
				Out.Add({ Z, Mesh.Kind });
			}
		}
		Out.Sort([](const FDreamCityGroundLayer& A, const FDreamCityGroundLayer& B) { return A.Z > B.Z; });
		// Layers nearer than a centimetre are one: the highest of them, a triangle's edge shared, paint on its road.
		for (int32 Index = Out.Num() - 1; Index > 0; --Index)
		{
			if (Out[Index - 1].Z - Out[Index].Z < SameLayer)
			{
				Out.RemoveAt(Index);
			}
		}
	}

	bool HeightAt(const UDreamCityData& City, const FVector2D& Point, double& OutZ, const double Below)
	{
		TArray<FDreamCityGroundLayer> Layers;
		HeightsAt(City, Point, Layers);
		for (const FDreamCityGroundLayer& Layer : Layers)
		{
			if (Layer.Z <= Below)
			{
				OutZ = Layer.Z;
				return true;
			}
		}
		return false;
	}

	bool Trace(const UWorld& World, const FVector2D& Point, const FDreamCityGroundTrace& Options, FHitResult& Out)
	{
		check(IsInGameThread());
		const FVector From(Point.X, Point.Y, Options.Top);
		const FVector To(Point.X, Point.Y, Options.Bottom);
		if (!Options.bGroundOnly)
		{
			FCollisionQueryParams Params(TEXT("DreamCityGroundTrace"), true);
			return World.LineTraceSingleByChannel(Out, From, To, Options.Channel, Params);
		}
		// The ground of the cells drawn there, each traced alone, down past what its surfaces draw that is no ground -- a roof,
		// a wire over the street -- to the first hit on a layer of its city's ground: the highest such below Top.
		using namespace DreamCityGroundPrivate;
		constexpr int32 MostPassed = 16;
		bool bHit = false;
		DreamCity::Drawn::ForEachDrawnNow([&](const FDreamCityDrawnCell& Cell)
		{
			if (!Cell.Owner || !Cell.City || Cell.Owner->GetWorld() != &World)
			{
				return;
			}
			TArray<FDreamCityGroundLayer> Layers;
			bool bLayers = false;
			for (const UPrimitiveComponent* Ground : Cell.Ground)
			{
				const FBox Box = Ground ? Ground->Bounds.GetBox() : FBox(ForceInit);
				if (!Box.IsValid || Point.X < Box.Min.X || Point.X > Box.Max.X || Point.Y < Box.Min.Y || Point.Y > Box.Max.Y)
				{
					continue;
				}
				if (!bLayers)
				{
					HeightsAt(*Cell.City, Point, Layers);
					bLayers = true;
				}
				FVector Start = From;
				for (int32 Passed = 0; Passed < MostPassed; ++Passed)
				{
					FHitResult Hit;
					FCollisionQueryParams Params(TEXT("DreamCityGroundTrace"), true);
					if (!const_cast<UPrimitiveComponent*>(Ground)->LineTraceComponent(Hit, Start, To, Params))
					{
						break;
					}
					const double Z = Hit.ImpactPoint.Z;
					if (Layers.ContainsByPredicate([Z](const FDreamCityGroundLayer& Layer) { return FMath::Abs(Layer.Z - Z) <= 2.0 * SameLayer; }))
					{
						Hit.Distance = From.Z - Z;
						if (!bHit || Hit.Distance < Out.Distance)
						{
							Out = Hit;
							bHit = true;
						}
						break;
					}
					Start = FVector(Point.X, Point.Y, Z - SameLayer);
				}
			}
		});
		return bHit;
	}
}
