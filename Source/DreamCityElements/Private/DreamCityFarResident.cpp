// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarResident.h"

#include "DreamCityAnchors.h"
#include "DreamCityFar.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"

namespace DreamCityFarResidentPrivate
{
	/** How wide a square of the grid a raised line's stretches are found by is, cm. */
	constexpr double Square = 3200.0;

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

	bool IsRaisedKind(const EDreamCitySurfaceKind Kind)
	{
		return Kind == EDreamCitySurfaceKind::Viaduct || Kind == EDreamCitySurfaceKind::Trackbed || Kind == EDreamCitySurfaceKind::Rail
			|| Kind == EDreamCitySurfaceKind::Sidewalk;
	}
}

namespace DreamCity::Far
{
	FRaisedLines::FRaisedLines(const TConstArrayView<FDreamCityRail> Lines)
	{
		using namespace DreamCityFarResidentPrivate;
		for (const FDreamCityRail& Line : Lines)
		{
			if (Line.Layer <= 0 || Line.Points.Num() < 2)
			{
				continue;
			}
			double Inner = 0.0;
			double Outer = 0.0;
			DreamCity::Transit::PlatformReach(Line, Inner, Outer);
			const double Reach = FMath::Max(Line.Width * 0.5, FMath::Max(FMath::Abs(Inner), FMath::Abs(Outer))) + RaisedSlack;
			const int32 Count = Line.bLoop ? Line.Points.Num() : Line.Points.Num() - 1;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FSegment Segment{ Line.Points[Index], Line.Points[(Index + 1) % Line.Points.Num()], Reach };
				const int32 At = Segments.Add(Segment);
				const FVector2D Low = FVector2D::Min(FVector2D(Segment.A), FVector2D(Segment.B)) - FVector2D(Reach);
				const FVector2D High = FVector2D::Max(FVector2D(Segment.A), FVector2D(Segment.B)) + FVector2D(Reach);
				const FIntPoint From = SquareOf(Low);
				const FIntPoint To = SquareOf(High);
				for (int32 X = From.X; X <= To.X; ++X)
				{
					for (int32 Y = From.Y; Y <= To.Y; ++Y)
					{
						In.FindOrAdd(FIntPoint(X, Y)).Add(At);
					}
				}
			}
		}
	}

	bool FRaisedLines::Holds(const EDreamCitySurfaceKind Kind, const FVector& Middle) const
	{
		using namespace DreamCityFarResidentPrivate;
		if (!IsRaisedKind(Kind))
		{
			return false;
		}
		const TArray<int32>* Here = In.Find(SquareOf(FVector2D(Middle)));
		if (!Here)
		{
			return false;
		}
		const FVector2D Point(Middle);
		for (const int32 Index : *Here)
		{
			const FSegment& Segment = Segments[Index];
			const FVector2D A(Segment.A);
			const FVector2D Way = FVector2D(Segment.B) - A;
			const double Length2 = Way.SizeSquared();
			const double T = Length2 > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, Way) / Length2, 0.0, 1.0) : 0.0;
			if (FVector2D::DistSquared(Point, A + Way * T) > FMath::Square(Segment.Reach))
			{
				continue;
			}
			const double Deck = FMath::Lerp(Segment.A.Z, Segment.B.Z, T);
			// Its platforms stand on its deck, their sides down to its underside; what pavement is lower is a street under it.
			if (Kind == EDreamCitySurfaceKind::Sidewalk ? Middle.Z >= Deck - DreamCity::DeckThickness - RaisedSlack : Middle.Z <= Deck + 2.0 * DreamCity::Transit::PlatformHeight + RaisedSlack)
			{
				return true;
			}
		}
		return false;
	}

	TArray<FDreamCityId> LandmarkLotsOf(const UDreamCityData& City, const double Height)
	{
		TSet<FDreamCityId> Lots;
		for (const FDreamCityFarMass& Mass : City.FarMasses)
		{
			if (Mass.Height + Mass.RoofHeight >= Height)
			{
				Lots.Add(Mass.Lot);
			}
		}
		for (const FDreamCityAnchor& Anchor : City.Anchors)
		{
			if (Anchor.Kind == EDreamCityAnchorKind::Landmark && Anchor.Lot.IsValid())
			{
				Lots.Add(Anchor.Lot);
			}
		}
		for (const FDreamCityStation& Station : City.Transit.Stations)
		{
			for (const FDreamCityId& Hall : Station.HallLots)
			{
				if (Hall.IsValid())
				{
					Lots.Add(Hall);
				}
			}
		}
		TArray<FDreamCityId> Out = Lots.Array();
		Out.Sort();
		return Out;
	}

	FResident ResidentOf(const UDreamCityData& City, const double CellSize, const double Height, const EDreamCityRound Round)
	{
		FResident Out;
		Out.Lots = LandmarkLotsOf(City, Height);
		const TSet<FDreamCityId> Lots(Out.Lots);
		const auto ByCell = [](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; };

		// The landmarks' pieces, a group's in each cell their origins lie in, of the groups shown in the round.
		for (int32 GroupIndex = 0; GroupIndex < City.Instances.Num() && !Lots.IsEmpty(); ++GroupIndex)
		{
			const FDreamCityInstanceGroup& Group = City.Instances[GroupIndex];
			if (!DreamCity::Rounds::ShownIn(Group.Rounds, Round))
			{
				continue;
			}
			TMap<FIntPoint, TArray<int32>> Cells;
			for (int32 Index = 0; Index < Group.Transforms.Num() && Index < Group.Lots.Num(); ++Index)
			{
				if (Lots.Contains(Group.Lots[Index]))
				{
					Cells.FindOrAdd(UDreamCityData::CellOf(Group.Transforms[Index].GetLocation(), CellSize)).Add(Index);
				}
			}
			TArray<FIntPoint> Keys;
			Cells.GetKeys(Keys);
			Keys.Sort(ByCell);
			for (const FIntPoint& Key : Keys)
			{
				FResidentPieces& Pieces = Out.Pieces.AddDefaulted_GetRef();
				Pieces.Group = GroupIndex;
				Pieces.Cell = Key;
				Pieces.Indices = MoveTemp(Cells[Key]);
			}
		}

		// The raised lines' triangles, each surface's in each cell their middles lie in, the vertices each uses in the order they
		// are first used.
		const FRaisedLines Raised(City.Transit.Lines);
		if (Raised.IsEmpty())
		{
			return Out;
		}
		TMap<FIntPoint, TArray<FDreamCitySurfaceMesh>> Cells;
		TMap<int32, int32> Remap;
		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			if (!DreamCityFarResidentPrivate::IsRaisedKind(Surface.Kind))
			{
				continue;
			}
			TMap<FIntPoint, TArray<int32>> Here;
			for (int32 Triangle = 0; Triangle * 3 + 2 < Surface.Indices.Num(); ++Triangle)
			{
				const FVector Middle = FVector(Surface.Positions[Surface.Indices[Triangle * 3]] + Surface.Positions[Surface.Indices[Triangle * 3 + 1]]
					+ Surface.Positions[Surface.Indices[Triangle * 3 + 2]]) / 3.0;
				if (Raised.Holds(Surface.Kind, Middle))
				{
					Here.FindOrAdd(UDreamCityData::CellOf(Middle, CellSize)).Add(Triangle);
				}
			}
			for (const TPair<FIntPoint, TArray<int32>>& Each : Here)
			{
				FDreamCitySurfaceMesh& Piece = Cells.FindOrAdd(Each.Key).AddDefaulted_GetRef();
				Piece.Kind = Surface.Kind;
				Piece.Material = Surface.Material;
				Piece.bLetters = Surface.bLetters;
				Piece.ExtraUVChannels = Surface.ExtraUVChannels;
				Remap.Reset();
				Piece.Indices.Reserve(Each.Value.Num() * 3);
				for (const int32 Triangle : Each.Value)
				{
					for (int32 Corner = 0; Corner < 3; ++Corner)
					{
						const int32 Vertex = Surface.Indices[Triangle * 3 + Corner];
						int32* Mapped = Remap.Find(Vertex);
						if (!Mapped)
						{
							Piece.Positions.Add(Surface.Positions[Vertex]);
							Piece.UVs.Add(Surface.UVs.IsValidIndex(Vertex) ? Surface.UVs[Vertex] : FVector2f::ZeroVector);
							if (!Surface.Normals.IsEmpty())
							{
								Piece.Normals.Add(Surface.Normals[Vertex]);
							}
							if (!Surface.Tangents.IsEmpty())
							{
								Piece.Tangents.Add(Surface.Tangents[Vertex]);
							}
							if (!Surface.Colors.IsEmpty())
							{
								Piece.Colors.Add(Surface.Colors[Vertex]);
							}
							if (!Surface.ExtraUVs.IsEmpty())
							{
								Piece.ExtraUVs.Append(Surface.ExtraUVs.GetData() + Vertex * Surface.ExtraUVChannels, Surface.ExtraUVChannels);
							}
							Mapped = &Remap.Add(Vertex, Piece.Positions.Num() - 1);
						}
						Piece.Indices.Add(*Mapped);
					}
				}
			}
		}
		TArray<FIntPoint> Keys;
		Cells.GetKeys(Keys);
		Keys.Sort(ByCell);
		for (const FIntPoint& Key : Keys)
		{
			FResidentSurfaces& Each = Out.Raised.AddDefaulted_GetRef();
			Each.Cell = Key;
			Each.Surfaces = MoveTemp(Cells[Key]);
		}
		return Out;
	}
}
