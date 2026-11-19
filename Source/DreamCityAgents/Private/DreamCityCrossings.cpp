// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrossings.h"

#include "DreamCityLaneGraph.h"

namespace DreamCityCrossingsPrivate
{
	/** A track over a crossing this far above or below it is on another level, cm. */
	constexpr double OtherLevel = 300.0;

	/** Where two segments cross on the ground: how far along each, from 0 to 1. False when they do not. */
	bool Cross(const FVector& A0, const FVector& A1, const FVector& B0, const FVector& B1, double& OutA, double& OutB)
	{
		const FVector2D P(A0), R = FVector2D(A1) - FVector2D(A0);
		const FVector2D Q(B0), S = FVector2D(B1) - FVector2D(B0);
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		const FVector2D QP = Q - P;
		OutA = FVector2D::CrossProduct(QP, S) / Denominator;
		OutB = FVector2D::CrossProduct(QP, R) / Denominator;
		return OutA >= 0.0 && OutA <= 1.0 && OutB >= 0.0 && OutB <= 1.0;
	}
}

FDreamCityCrossings::FDreamCityCrossings(const FDreamCityTraffic& Traffic, const FDreamCityLaneGraph& Lanes, const FDreamCityWalkGraph& Walks)
{
	using namespace DreamCityCrossingsPrivate;
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	OfEdge.Init(INDEX_NONE, Edges.Num());

	TMap<FDreamCityId, TArray<int32>> LanesOfRoad;
	for (int32 Lane = 0; Lane < Traffic.Lanes.Num(); ++Lane)
	{
		LanesOfRoad.FindOrAdd(Traffic.Lanes[Lane].SubEdge).Add(Lane);
	}

	for (int32 EdgeIndex = 0; EdgeIndex < Edges.Num(); ++EdgeIndex)
	{
		const FDreamCityWalkEdge& Edge = Edges[EdgeIndex];
		const bool bJaywalk = Edge.Kind == EDreamCityWalkwayKind::Jaywalk;
		if ((bJaywalk ? !Walks.JaywalkOf(EdgeIndex) : Edge.Kind != EDreamCityWalkwayKind::Crossing || !Traffic.Walkways.IsValidIndex(Edge.Walkway)) || Edge.Points.Num() < 2)
		{
			continue;
		}
		FDreamCityCrossing Crossing;
		Crossing.Edge = EdgeIndex;
		const FVector Middle = Walks.PointAt(EdgeIndex, Edge.Length * 0.5);

		// The junction it is at is the end of its road's lanes nearest it.
		// A crossing between the junctions is at none: no lights for it.
		if (const TArray<int32>* OfRoad = bJaywalk || Traffic.Walkways[Edge.Walkway].bMidblock ? nullptr : LanesOfRoad.Find(Traffic.Walkways[Edge.Walkway].SubEdge))
		{
			double Best = TNumericLimits<double>::Max();
			for (const int32 Lane : *OfRoad)
			{
				const FDreamCityLane& Data = Traffic.Lanes[Lane];
				if (Data.Points.Num() < 2)
				{
					continue;
				}
				const double ToEnd = FVector::Dist2D(Middle, Data.Points.Last());
				const double ToStart = FVector::Dist2D(Middle, Data.Points[0]);
				if (FMath::Min(ToEnd, ToStart) < Best)
				{
					Best = FMath::Min(ToEnd, ToStart);
					Crossing.Node = ToEnd <= ToStart ? Data.ToNode : Data.FromNode;
					Crossing.Road = ToEnd <= ToStart ? Data.FromNode : Data.ToNode;
				}
			}
		}

		// The tracks over it: where each first crosses it, on its level.
		for (const int32 TrackIndex : Lanes.TracksNear(Middle, Edge.Length * 0.5 + 500.0))
		{
			const FDreamCityTrack& Track = Lanes.GetTrack(TrackIndex);
			TOptional<FDreamCityConflict> First;
			for (int32 Segment = 0; Segment + 1 < Track.Points.Num(); ++Segment)
			{
				for (int32 Over = 0; Over + 1 < Edge.Points.Num(); ++Over)
				{
					double AlongTrack = 0.0, AlongOver = 0.0;
					if (!Cross(Track.Points[Segment], Track.Points[Segment + 1], Edge.Points[Over], Edge.Points[Over + 1], AlongTrack, AlongOver))
					{
						continue;
					}
					const FVector OnTrack = FMath::Lerp(Track.Points[Segment], Track.Points[Segment + 1], AlongTrack);
					const FVector OnCrossing = FMath::Lerp(Edge.Points[Over], Edge.Points[Over + 1], AlongOver);
					if (FMath::Abs(OnTrack.Z - OnCrossing.Z) > OtherLevel)
					{
						continue;
					}
					FDreamCityConflict Conflict;
					Conflict.Track = TrackIndex;
					Conflict.AlongTrack = FMath::Lerp(Track.Distances[Segment], Track.Distances[Segment + 1], AlongTrack);
					Conflict.AlongCrossing = FMath::Lerp(Edge.Distances[Over], Edge.Distances[Over + 1], AlongOver);
					if (!First || Conflict.AlongTrack < First->AlongTrack)
					{
						First = Conflict;
					}
				}
				if (First)
				{
					break;
				}
			}
			if (First)
			{
				Crossing.Conflicts.Add(*First);
				Crossing.Lanes += Track.IsLane() ? 1 : 0;
			}
		}
		OfEdge[EdgeIndex] = Crossings.Add(MoveTemp(Crossing));
	}
}

const FDreamCityCrossing* FDreamCityCrossings::Find(const int32 Edge) const
{
	return OfEdge.IsValidIndex(Edge) && OfEdge[Edge] != INDEX_NONE ? &Crossings[OfEdge[Edge]] : nullptr;
}

TArray<FDreamCityTrackSpan> FDreamCityCrossings::KeepClear(const FDreamCityWalkGraph& Walks) const
{
	TArray<FDreamCityTrackSpan> Out;
	for (const FDreamCityCrossing& Crossing : Crossings)
	{
		if (Crossing.Node == INDEX_NONE || !Walks.GetEdges().IsValidIndex(Crossing.Edge))
		{
			continue;
		}
		const double Half = Walks.GetEdges()[Crossing.Edge].Width * 0.5 + Spill;
		for (const FDreamCityConflict& Conflict : Crossing.Conflicts)
		{
			Out.Add({ Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half });
		}
	}
	return Out;
}
