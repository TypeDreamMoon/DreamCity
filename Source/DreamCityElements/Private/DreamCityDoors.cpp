// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDoors.h"

#include "Algo/BinarySearch.h"
#include "DreamCityConnections.h"
#include "DreamCityLayout.h"

namespace DreamCityDoorsPrivate
{
	double LengthOf(const TArray<FVector>& Line)
	{
		double Length = 0.0;
		for (int32 Index = 1; Index < Line.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Line[Index - 1]), FVector2D(Line[Index]));
		}
		return Length;
	}

	bool Before(const FDreamCityStreetDoors& A, const FDreamCityStreetDoors& B)
	{
		return A.Road != B.Road ? A.Road < B.Road : (!A.bRight && B.bRight);
	}
}

namespace DreamCity::Doors
{
	TArray<FDreamCityStreetDoors> Count(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityDoorsPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		TArray<FDreamCityStreetDoors> Out;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num() && SubEdge < Streets.Roads.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const FDreamCityRoadSurface& Surface = Streets.Roads[SubEdge];
			if (Edge.Layer != 0 || Surface.Carriageway.Left.Num() < 2)
			{
				continue;
			}
			for (const bool bRight : { false, true })
			{
				// The street line on that side: the sidewalk's outer edge, else the kerb.
				const FDreamCityRoadStrip& Walk = bRight ? Surface.RightSidewalk : Surface.LeftSidewalk;
				const TArray<FVector>& Line = Walk.IsEmpty() ? (bRight ? Surface.Carriageway.Right : Surface.Carriageway.Left) : (bRight ? Walk.Right : Walk.Left);
				FDreamCityStreetDoors& Side = Out.AddDefaulted_GetRef();
				Side.Road = Edge.Id;
				Side.bRight = bRight;
				Side.Length = LengthOf(Line);
			}
		}
		Out.Sort(&Before);
		for (const FDreamCityConnection& Connection : Layout.Connections)
		{
			if (!Connection.bConnected)
			{
				continue;
			}
			FDreamCityStreetDoors Key;
			Key.Road = Connection.Road;
			Key.bRight = Connection.bRight;
			const int32 At = Algo::LowerBound(Out, Key, &Before);
			if (!Out.IsValidIndex(At) || Out[At].Road != Connection.Road || Out[At].bRight != Connection.bRight)
			{
				continue;
			}
			FDreamCityStreetDoors& Side = Out[At];
			if (Connection.Kind == EDreamCityConnectionKind::Vehicle)
			{
				++Side.Drives;
				continue;
			}
			switch (Connection.Door)
			{
			case EDreamCityDoorKind::Shop:
				++Side.Shop;
				break;
			case EDreamCityDoorKind::Home:
				++Side.Home;
				break;
			default:
				++Side.Other;
				break;
			}
		}
		return Out;
	}

	const FDreamCityStreetDoors* Along(const TConstArrayView<FDreamCityStreetDoors> Doors, const FDreamCityId& Road, const bool bRight)
	{
		using namespace DreamCityDoorsPrivate;
		FDreamCityStreetDoors Key;
		Key.Road = Road;
		Key.bRight = bRight;
		const int32 At = Algo::LowerBound(Doors, Key, &Before);
		return Doors.IsValidIndex(At) && Doors[At].Road == Road && Doors[At].bRight == bRight ? &Doors[At] : nullptr;
	}
}
