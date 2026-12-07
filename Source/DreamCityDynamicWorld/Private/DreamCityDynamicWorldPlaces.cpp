// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDynamicWorldPlaces.h"

#include "DreamCityData.h"
#include "DreamCityNightLight.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityRooms.h"

namespace DreamCityDynamicWorldPlacesPrivate
{
	/** How far a point is off the line from A to B, level. */
	double OffLine(const FVector& Point, const FVector& A, const FVector& B)
	{
		return FMath::PointDistToSegment(FVector(Point.X, Point.Y, 0.0), FVector(A.X, A.Y, 0.0), FVector(B.X, B.Y, 0.0));
	}

	FQuat FacingLevel(const FVector2D& Way)
	{
		return FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.0).Quaternion();
	}

	/** How far View is from the box Transform and Extent make, level. */
	double LevelDistance(const FTransform& Transform, const FVector& Extent, const FVector& View)
	{
		const FVector Local = Transform.InverseTransformPositionNoScale(View);
		const double X = FMath::Max(FMath::Abs(Local.X) - Extent.X, 0.0);
		const double Y = FMath::Max(FMath::Abs(Local.Y) - Extent.Y, 0.0);
		return FMath::Sqrt(X * X + Y * Y);
	}
}

void DreamCity::DynamicWorldPlaces::AddShelters(const UDreamCityData& City, const FVector& View, const double Reach, const bool bTunnel, TArray<FPlaceBox>& Out)
{
	using namespace DreamCityDynamicWorldPlacesPrivate;
	for (const FDreamCitySubEdge& Road : City.Network.SubEdges)
	{
		if ((bTunnel ? Road.Layer >= 0 : Road.Layer <= 0) || Road.Points.Num() < 2)
		{
			continue;
		}
		const double HalfWidth = FMath::Max(Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0), 100.0);
		// Stretches as straight as StretchBend and as long as LongestStretch: one box each.
		int32 Start = 0;
		while (Start < Road.Points.Num() - 1)
		{
			int32 End = Start + 1;
			while (End + 1 < Road.Points.Num())
			{
				const int32 Next = End + 1;
				if (FVector::Dist2D(Road.Points[Start], Road.Points[Next]) > LongestStretch)
				{
					break;
				}
				bool bStraight = true;
				for (int32 Between = Start + 1; Between < Next && bStraight; ++Between)
				{
					bStraight = OffLine(Road.Points[Between], Road.Points[Start], Road.Points[Next]) <= StretchBend;
				}
				if (!bStraight)
				{
					break;
				}
				End = Next;
			}
			const int32 First = Start;
			const FVector& A = Road.Points[First];
			const FVector& B = Road.Points[End];
			Start = End;
			const FVector2D Way = FVector2D(B - A);
			const double Length = Way.Size();
			if (Length < 1.0)
			{
				continue;
			}
			const double Distance = OffLine(View, A, B);
			if (Distance - HalfWidth > Reach)
			{
				continue;
			}
			// Under a deck: from below it down; through a tunnel: from the road up. Its road's lowest and highest over the stretch.
			double Low = TNumericLimits<double>::Max();
			double High = TNumericLimits<double>::Lowest();
			for (int32 Point = First; Point <= End; ++Point)
			{
				Low = FMath::Min(Low, Road.Points[Point].Z);
				High = FMath::Max(High, Road.Points[Point].Z);
			}
			const double Bottom = bTunnel ? Low - 50.0 : Low - DeckThickness - UnderDeck;
			const double Top = bTunnel ? High + TunnelHeight : Low - DeckThickness;
			if (Top <= Bottom)
			{
				continue;
			}
			FPlaceBox& Box = Out.AddDefaulted_GetRef();
			const FVector2D Middle = (FVector2D(A) + FVector2D(B)) * 0.5;
			Box.Transform = FTransform(FacingLevel(Way / Length), FVector(Middle, (Bottom + Top) * 0.5));
			Box.Extent = FVector(Length * 0.5 + 50.0, HalfWidth, (Top - Bottom) * 0.5);
			Box.Distance = FMath::Max(Distance - HalfWidth, 0.0);
			Box.bClosed = bTunnel;
		}
	}
}

void DreamCity::DynamicWorldPlaces::AddRooms(const UDreamCityData& City, const FVector& View, const double Reach, TArray<FPlaceRoom>& Out)
{
	using namespace DreamCityDynamicWorldPlacesPrivate;
	for (const FDreamCityRoom& Room : City.Rooms)
	{
		const int32 Corners = Room.Polygon.Num();
		if (Corners < 3 || Room.Height <= 0.0f)
		{
			continue;
		}
		// Along its longest wall: a shop's room is its front's width and as deep as it goes in.
		int32 Longest = 0;
		double LongestLength = 0.0;
		for (int32 Wall = 0; Wall < Corners; ++Wall)
		{
			const double Length = FVector2D::Distance(FVector2D(Room.Polygon[Wall]), FVector2D(Room.Polygon[(Wall + 1) % Corners]));
			if (Length > LongestLength)
			{
				LongestLength = Length;
				Longest = Wall;
			}
		}
		if (LongestLength < 1.0)
		{
			continue;
		}
		const FVector2D Origin(Room.Polygon[Longest]);
		const FVector2D AxisX = (FVector2D(Room.Polygon[(Longest + 1) % Corners]) - Origin) / LongestLength;
		const FVector2D AxisY(-AxisX.Y, AxisX.X);
		FVector2D Min(TNumericLimits<double>::Max());
		FVector2D Max(TNumericLimits<double>::Lowest());
		for (const FVector2f& Corner : Room.Polygon)
		{
			const FVector2D Local(FVector2D::DotProduct(FVector2D(Corner) - Origin, AxisX), FVector2D::DotProduct(FVector2D(Corner) - Origin, AxisY));
			Min = Min.ComponentMin(Local);
			Max = Max.ComponentMax(Local);
		}
		const FVector2D MiddleLocal = (Min + Max) * 0.5;
		const FVector2D Middle = Origin + AxisX * MiddleLocal.X + AxisY * MiddleLocal.Y;
		const FTransform Transform(FacingLevel(AxisX), FVector(Middle, Room.Base + Room.Height * 0.5));
		const FVector Extent((Max.X - Min.X) * 0.5, (Max.Y - Min.Y) * 0.5, Room.Height * 0.5);
		const double Distance = LevelDistance(Transform, Extent, View);
		if (Distance > Reach)
		{
			continue;
		}
		FPlaceRoom& Placed = Out.AddDefaulted_GetRef();
		Placed.Box.Transform = Transform;
		Placed.Box.Extent = Extent;
		Placed.Box.Distance = Distance;
		// Its holes, each in its wall facing out: the outline counter-clockwise, out is to each wall's right.
		for (const FDreamCityRoomHole& Hole : Room.Holes)
		{
			if (Hole.Wall >= Corners)
			{
				continue;
			}
			const FVector2D From(Room.Polygon[Hole.Wall]);
			const FVector2D To(Room.Polygon[(Hole.Wall + 1) % Corners]);
			const FVector2D Way = (To - From).GetSafeNormal();
			if (Way.IsNearlyZero())
			{
				continue;
			}
			const FVector2f Along = Hole.Along();
			const FVector2f Rise = Hole.Rise();
			FPlaceOpening& Opening = Placed.Openings.AddDefaulted_GetRef();
			const FVector2D At = From + Way * (0.5 * (Along.X + Along.Y));
			Opening.Transform = FTransform(FacingLevel(FVector2D(Way.Y, -Way.X)), FVector(At, Room.Base + 0.5 * (Rise.X + Rise.Y)));
			Opening.Width = FMath::Max(Along.Y - Along.X, 1.0f);
			Opening.Height = FMath::Max(Rise.Y - Rise.X, 1.0f);
			Opening.bDoor = Hole.Kind != EDreamCityRoomOpening::Window;
		}
	}
}

void DreamCity::DynamicWorldPlaces::KeepNearest(TArray<FPlaceBox>& Boxes, const int32 Most)
{
	Boxes.StableSort([](const FPlaceBox& A, const FPlaceBox& B) { return A.Distance < B.Distance; });
	if (Boxes.Num() > Most)
	{
		Boxes.SetNum(FMath::Max(Most, 0));
	}
}

void DreamCity::DynamicWorldPlaces::KeepNearest(TArray<FPlaceRoom>& Rooms, const int32 Most)
{
	Rooms.StableSort([](const FPlaceRoom& A, const FPlaceRoom& B) { return A.Box.Distance < B.Box.Distance; });
	if (Rooms.Num() > Most)
	{
		Rooms.SetNum(FMath::Max(Most, 0));
	}
}

float DreamCity::DynamicWorldPlaces::SkyGlow(const float Night, const FDreamCityNightLight& Light)
{
	const float Lit = (FMath::Max(Light.Shops, 0.0f) + FMath::Max(Light.Windows, 0.0f) + FMath::Max(Light.Lamps, 0.0f)) / 3.0f;
	return FMath::Clamp(FMath::Clamp(Night, 0.0f, 1.0f) * Lit, 0.0f, 1.0f);
}
