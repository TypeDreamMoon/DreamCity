// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreets.h"

#include "Algo/Reverse.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityStreetsPrivate
{
	double Length2D(const TArray<FVector>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
		}
		return Sum;
	}

	bool IsRoad(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		return Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
	}

	/** Away from the node along the sub-edge's first stretch: the direction a road surface starts out in. */
	FVector2D LeavingDirection(const FDreamCitySubEdge& Edge, const bool bLeaves)
	{
		const TArray<FVector>& Points = Edge.Points;
		const int32 Num = Points.Num();
		if (Num < 2)
		{
			return FVector2D::ZeroVector;
		}
		const FVector2D From(bLeaves ? Points[0] : Points[Num - 1]);
		for (int32 Step = 1; Step < Num; ++Step)
		{
			const FVector2D To(bLeaves ? Points[Step] : Points[Num - 1 - Step]);
			if (!To.Equals(From, 1.0))
			{
				return (To - From).GetSafeNormal();
			}
		}
		return FVector2D::ZeroVector;
	}

	double Area(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	void AddCounterClockwise(TArray<TArray<FVector2D>>& Out, TArray<FVector2D> Ring)
	{
		const double Signed = Area(Ring);
		if (Ring.Num() < 3 || FMath::Abs(Signed) < 1.0)
		{
			return;
		}
		if (Signed < 0)
		{
			Algo::Reverse(Ring);
		}
		Out.Add(MoveTemp(Ring));
	}

	TArray<FVector2D> Outline(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		return Ring;
	}

	FDreamCityDiagnostic Diagnostic(const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Out;
		Out.Code = Code;
		Out.Severity = Severity;
		Out.Message = Message;
		Out.Ids = MoveTemp(Ids);
		return Out;
	}
}

TArray<TArray<FVector2D>> FDreamCityStreets::NodeSurface(const int32 Node) const
{
	using namespace DreamCityStreetsPrivate;

	TArray<TArray<FVector2D>> Out;
	if (!Junctions.IsValidIndex(Node))
	{
		return Out;
	}
	const FDreamCityJunction& Junction = Junctions[Node];
	// The face as a fan round the node -- each road's mouth and each corner, a piece apiece -- so a face that crosses
	// itself, where overlapping junctions were cut short, still covers what it should.
	const FVector2D Center = NodeCenters.IsValidIndex(Node) ? NodeCenters[Node] : FVector2D::ZeroVector;
	if (!Junction.Polygon.IsEmpty())
	{
		for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
		{
			AddCounterClockwise(Out, { Center, Cut.Left, Cut.Right });
		}
		for (const TArray<FVector2D>& Kerb : Junction.Kerbs)
		{
			TArray<FVector2D> Piece = { Center };
			Piece.Append(Kerb);
			AddCounterClockwise(Out, MoveTemp(Piece));
		}
	}
	for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
	{
		// The kerb runs from one road's cut to the next; the street line behind it, back again.
		TArray<FVector2D> Piece = Junction.Kerbs[Corner];
		for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
		{
			Piece.Add(Junction.StreetLines[Corner][Index]);
		}
		AddCounterClockwise(Out, MoveTemp(Piece));
	}
	return Out;
}

TArray<TArray<FVector2D>> FDreamCityStreets::RoadSurface(const int32 SubEdge) const
{
	using namespace DreamCityStreetsPrivate;

	TArray<TArray<FVector2D>> Out;
	if (!Roads.IsValidIndex(SubEdge))
	{
		return Out;
	}
	const FDreamCityRoadSurface& Road = Roads[SubEdge];
	for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
	{
		if (!Strip->IsEmpty())
		{
			AddCounterClockwise(Out, Outline(*Strip));
		}
	}
	return Out;
}

namespace DreamCity
{
	FDreamCityStreets ShapeStreets(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings)
	{
		using namespace DreamCityStreetsPrivate;

		FDreamCityStreets Out;
		const int32 NumNodes = Network.Nodes.Num();
		const int32 NumEdges = Network.SubEdges.Num();
		Out.Junctions.SetNum(NumNodes);
		Out.LegLinks.SetNum(NumNodes);
		Out.Roads.SetNum(NumEdges);

		// Every node's roads, each free to reach as far as it likes.
		TArray<FDreamCityJunctionInput> Inputs;
		Inputs.SetNum(NumNodes);
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			const FDreamCityNode& Source = Network.Nodes[Node];
			FDreamCityJunctionInput& Input = Inputs[Node];
			Input.Node = Source.Id;
			Input.Center = FVector2D(Source.Position);
			int32 RoadCount = 0;
			for (const FDreamCityNodeLink& Link : Source.Links)
			{
				RoadCount += IsRoad(Network, Link.SubEdge) ? 1 : 0;
			}
			for (int32 LinkIndex = 0; LinkIndex < Source.Links.Num(); ++LinkIndex)
			{
				const FDreamCityNodeLink& Link = Source.Links[LinkIndex];
				if (!IsRoad(Network, Link.SubEdge))
				{
					continue;
				}
				const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
				const FDreamCityStreetClass& Class = Settings.ClassOf(Edge.Class);
				FDreamCityJunctionLeg& Leg = Input.Legs.AddDefaulted_GetRef();
				Leg.SubEdge = Edge.Id;
				Leg.Direction = LeavingDirection(Edge, Link.bLeaves);
				Leg.LeftHalfWidth = Edge.Width * 0.5;
				Leg.RightHalfWidth = Edge.Width * 0.5;
				Leg.LeftSidewalk = Edge.Sidewalk;
				Leg.RightSidewalk = Edge.Sidewalk;
				Leg.CornerRadius = Class.CornerRadius;
				Leg.CrossingDepth = RoadCount >= 3 ? Class.CrossingDepth : 0.0;
				Out.LegLinks[Node].Add(LinkIndex);
			}
		}

		// What each end of each road asks for: its junction's cut, and its crossing.
		TArray<double> AskStart;
		TArray<double> AskEnd;
		AskStart.Init(0.0, NumEdges);
		AskEnd.Init(0.0, NumEdges);
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			const FDreamCityJunction Free = ShapeJunction(Inputs[Node]);
			for (int32 Leg = 0; Leg < Inputs[Node].Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Out.LegLinks[Node][Leg]];
				(Link.bLeaves ? AskStart : AskEnd)[Link.SubEdge] = Free.Cuts[Leg].Needed + Inputs[Node].Legs[Leg].CrossingDepth;
			}
		}

		// Share each road between its ends.
		TArray<double> RoomStart;
		TArray<double> RoomEnd;
		RoomStart.Init(0.0, NumEdges);
		RoomEnd.Init(0.0, NumEdges);
		for (int32 SubEdge = 0; SubEdge < NumEdges; ++SubEdge)
		{
			if (!IsRoad(Network, SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const double Length = Length2D(Edge.Points);
			const double A = AskStart[SubEdge];
			const double B = AskEnd[SubEdge];
			if (A + B <= Length)
			{
				RoomStart[SubEdge] = Length - B;
				RoomEnd[SubEdge] = Length - A;
				continue;
			}
			const double Share = A + B > 0 ? Length / (A + B) : 0.0;
			RoomStart[SubEdge] = A * Share;
			RoomEnd[SubEdge] = B * Share;
			Out.Diagnostics.Add(Diagnostic(TEXT("DCT5201"), EDreamCityDiagnosticSeverity::Warning,
				FString::Printf(TEXT("The junctions at the ends of road %s need %.0f cm of its %.0f cm: they overlap, and belong merged or moved apart."),
					*Edge.Id.ToString(), A + B, Length),
				{ Edge.Id, Network.Nodes[Edge.StartNode].Id, Network.Nodes[Edge.EndNode].Id }));
		}

		// The junctions, each road cut no further than its share.
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			FDreamCityJunctionInput& Input = Inputs[Node];
			for (int32 Leg = 0; Leg < Input.Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Out.LegLinks[Node][Leg]];
				Input.Legs[Leg].Available = (Link.bLeaves ? RoomStart : RoomEnd)[Link.SubEdge];
			}
			FDreamCityJunction& Junction = Out.Junctions[Node];
			Junction = ShapeJunction(Input);
			Out.NodeCenters.Add(Input.Center);
			for (const FDreamCityJunctionIssue& Issue : Junction.Issues)
			{
				switch (Issue.Kind)
				{
				case EDreamCityJunctionIssue::SelfIntersecting:
					// Overlapping junctions cut short are the usual cause, and their road says so too.
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5202"), EDreamCityDiagnosticSeverity::Warning, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::AcuteApproach:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5203"), EDreamCityDiagnosticSeverity::Info, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::DegenerateLeg:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5204"), EDreamCityDiagnosticSeverity::Error, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::Clamped:
					break; // the road's overlap says it
				}
			}
		}

		// Each road between its junctions' cuts.
		const auto CutOf = [&Network, &Out, &Inputs](const int32 Node, const int32 SubEdge, const bool bLeaves, double& OutCrossing) -> const FDreamCityJunctionCut*
		{
			const TArray<int32>& Legs = Out.LegLinks[Node];
			for (int32 Leg = 0; Leg < Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Legs[Leg]];
				if (Link.SubEdge == SubEdge && Link.bLeaves == bLeaves)
				{
					OutCrossing = Inputs[Node].Legs[Leg].CrossingDepth;
					return &Out.Junctions[Node].Cuts[Leg];
				}
			}
			return nullptr;
		};
		for (int32 SubEdge = 0; SubEdge < NumEdges; ++SubEdge)
		{
			if (!IsRoad(Network, SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const FDreamCityStreetClass& Class = Settings.ClassOf(Edge.Class);
			FDreamCityRoadSurfaceInput Input;
			Input.SubEdge = Edge.Id;
			Input.Centerline = Edge.Points;
			Input.Profile.LeftHalfWidth = Edge.Width * 0.5;
			Input.Profile.RightHalfWidth = Edge.Width * 0.5;
			Input.Profile.LeftSidewalk = Edge.Sidewalk;
			Input.Profile.RightSidewalk = Edge.Sidewalk;
			Input.Profile.ForwardLanes = Class.ForwardLanes;
			Input.Profile.BackwardLanes = Class.BackwardLanes;
			Input.Profile.Median = Class.Median;
			Input.Profile.bKeepRight = Settings.bKeepRight;
			double StartCrossing = 0;
			double EndCrossing = 0;
			const FDreamCityJunctionCut* Start = CutOf(Edge.StartNode, SubEdge, true, StartCrossing);
			const FDreamCityJunctionCut* End = CutOf(Edge.EndNode, SubEdge, false, EndCrossing);
			if (!Start || !End)
			{
				continue;
			}
			Input.Start = { *Start, StartCrossing, StartCrossing > 0 };
			Input.End = { *End, EndCrossing, EndCrossing > 0 };
			FDreamCityRoadSurface& Road = Out.Roads[SubEdge];
			Road = BuildRoadSurface(Input);
			for (const FDreamCityRoadIssue& Issue : Road.Issues)
			{
				switch (Issue.Kind)
				{
				case EDreamCityRoadIssue::Degenerate:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5205"), EDreamCityDiagnosticSeverity::Error, Issue.Message, { Edge.Id }));
					break;
				case EDreamCityRoadIssue::NoRoom:
					break; // the road's overlap says it
				case EDreamCityRoadIssue::CutOffCentreline:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5206"), EDreamCityDiagnosticSeverity::Warning, Issue.Message, { Edge.Id }));
					break;
				}
			}
		}
		return Out;
	}
}
