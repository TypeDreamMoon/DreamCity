// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDirections.h"

#include "DreamCityLayout.h"
#include "DreamCityLettering.h"

namespace DreamCityDirectionsPrivate
{
	/** The way a sub-edge leaves Node, level; zero where it does not touch it or has no length there. */
	FVector2D Leaving(const FDreamCitySubEdge& Sub, const int32 Node)
	{
		const int32 Count = Sub.Points.Num();
		if (Count < 2)
		{
			return FVector2D::ZeroVector;
		}
		const bool bFromStart = Sub.StartNode == Node;
		const FVector2D At(bFromStart ? Sub.Points[0] : Sub.Points[Count - 1]);
		for (int32 Step = 1; Step < Count; ++Step)
		{
			const FVector2D Next(bFromStart ? Sub.Points[Step] : Sub.Points[Count - 1 - Step]);
			if (!Next.Equals(At, 1.0))
			{
				return (Next - At).GetSafeNormal();
			}
		}
		return FVector2D::ZeroVector;
	}

	/** How far Out turns from In, degrees: more than 0 to the right -- in Unreal's world a road along +X has +Y on its right. */
	double TurnOf(const FVector2D& In, const FVector2D& Out)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(In.X * Out.Y - In.Y * Out.X, In.Dot(Out)));
	}

	double LengthOf(const TArray<FVector>& Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Points[Index]), FVector2D(Points[Index + 1]));
		}
		return Length;
	}

	double DistanceTo(const TArray<FVector>& Points, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(FVector2D(Points[Index]), 0.0), FVector(FVector2D(Points[Index + 1]), 0.0));
			Best = FMath::Min(Best, FVector2D::Distance(FVector2D(Closest), Point));
		}
		return Best;
	}

	/** Where along Points, walked from its start or its end, the point nearest Point lies, and how far off Point is. */
	void Locate(const TArray<FVector>& Points, const bool bFromStart, const FVector2D& Point, double& OutAlong, double& OutOff)
	{
		OutAlong = 0.0;
		OutOff = TNumericLimits<double>::Max();
		double Walked = 0.0;
		const int32 Count = Points.Num();
		for (int32 Step = 0; Step + 1 < Count; ++Step)
		{
			const FVector2D A(Points[bFromStart ? Step : Count - 1 - Step]);
			const FVector2D B(Points[bFromStart ? Step + 1 : Count - 2 - Step]);
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(A, 0.0), FVector(B, 0.0));
			const double Off = FVector2D::Distance(FVector2D(Closest), Point);
			if (Off < OutOff)
			{
				OutOff = Off;
				OutAlong = Walked + FVector2D::Distance(A, FVector2D(Closest));
			}
			Walked += FVector2D::Distance(A, B);
		}
	}

	/** Whether traffic may leave Node by the sub-edge: a lane of its road runs away from it. */
	bool LeavesBy(const FDreamCityLayout& Layout, const int32 SubEdge, const int32 Node)
	{
		if (!Layout.Streets.Roads.IsValidIndex(SubEdge) || !Layout.Network.SubEdges.IsValidIndex(SubEdge))
		{
			return false;
		}
		const FDreamCitySubEdge& Sub = Layout.Network.SubEdges[SubEdge];
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		return !Road.bFoot && Road.Moving <= 0.0 && Road.Lanes.ContainsByPredicate([&Sub, Node](const FDreamCityRoadLane& Lane)
		{
			return Lane.bForward ? Sub.StartNode == Node : Sub.EndNode == Node;
		});
	}

	/** A convex ring as triangles, counter-clockwise. */
	void AddConvex(TConstArrayView<FVector2D> Ring, TArray<FVector2D>& Out)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Area += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		for (int32 Index = 1; Index + 1 < Ring.Num(); ++Index)
		{
			Out.Add(Ring[0]);
			Out.Add(Area >= 0.0 ? Ring[Index] : Ring[Index + 1]);
			Out.Add(Area >= 0.0 ? Ring[Index + 1] : Ring[Index]);
		}
	}

	/** A bar From to To, Width wide, as a ring. */
	TArray<FVector2D> Bar(const FVector2D& From, const FVector2D& To, const double Width)
	{
		const FVector2D Across = FVector2D(-(To - From).Y, (To - From).X).GetSafeNormal() * (Width * 0.5);
		return { From - Across, To - Across, To + Across, From + Across };
	}

	/** Lines written in a box Width wide and Height high about Middle, one under the other, each as big as its share holds. */
	bool AddLines(TConstArrayView<FString> Lines, const FVector2D& Middle, const double Width, const double Height, const FString& FontFile, TArray<FVector2D>& Out,
		FString* OutMissing)
	{
		if (Lines.IsEmpty())
		{
			return true;
		}
		const double Pitch = Height / Lines.Num();
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			TArray<FVector2D> Line;
			if (!DreamCity::Lettering::Shape(Lines[Index], FontFile, Pitch * 0.72, Width, Line, OutMissing, /*bCoarse=*/true))
			{
				return false;
			}
			const FVector2D At = Middle + FVector2D(0.0, (0.5 * (Lines.Num() - 1) - Index) * Pitch);
			for (const FVector2D& Corner : Line)
			{
				Out.Add(Corner + At);
			}
		}
		return true;
	}
}

FDreamCityWaysOutReading::FDreamCityWaysOutReading(const FDreamCityLayout& InLayout, const TMap<FDreamCityId, FString>& InTitles)
	: Layout(InLayout)
	, Titles(InTitles)
{
	Middles.SetNum(Layout.Lots.Num());
	for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Layout.Lots[Index];
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Middle += Point;
		}
		Middles[Index] = Lot.Polygon.IsEmpty() ? Middle : Middle / Lot.Polygon.Num();
		if (Lot.FrontageEdge.IsValid())
		{
			Facing.FindOrAdd(Lot.FrontageEdge).Add(Index);
		}
		if (const FString* Title = Titles.Find(Lot.Id); Title && !Lot.Polygon.IsEmpty())
		{
			Landmarks.Emplace(Middles[Index], *Title);
		}
	}
}

namespace DreamCity::Directions
{
	FDreamCityDirections WaysOut(const FDreamCityLayout& Layout, const int32 Node, const int32 Arriving, const TMap<FDreamCityId, FString>& Titles)
	{
		return WaysOut(FDreamCityWaysOutReading(Layout, Titles), Node, Arriving);
	}

	FDreamCityDirections WaysOut(const FDreamCityWaysOutReading& Reading, const int32 Node, const int32 Arriving)
	{
		using namespace DreamCityDirectionsPrivate;
		FDreamCityDirections Out;
		const FDreamCityLayout& Layout = Reading.Layout;
		const TMap<FDreamCityId, FString>& Titles = Reading.Titles;
		const FDreamCityNetwork& Network = Layout.Network;
		if (!Network.Nodes.IsValidIndex(Node) || !Network.SubEdges.IsValidIndex(Arriving))
		{
			return Out;
		}
		const FVector2D In = -Leaving(Network.SubEdges[Arriving], Node);
		if (In.IsNearlyZero())
		{
			return Out;
		}
		const auto TitleOf = [&Network](const int32 SubEdge) -> FString
		{
			const int32 Parent = Network.SubEdges.IsValidIndex(SubEdge) ? Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
			return Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Title : FString();
		};
		const auto ParentId = [&Network](const int32 SubEdge)
		{
			const int32 Parent = Network.SubEdges[SubEdge].ParentIndex;
			return Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Id : FDreamCityId();
		};

		const TMap<FDreamCityId, TArray<int32>>& Facing = Reading.Facing;
		const TArray<FVector2D>& Middles = Reading.Middles;
		const TArray<TPair<FVector2D, FString>>& Landmarks = Reading.Landmarks;
		// The district the traffic comes in from: the one most of the lots along the road it comes by are in, those facing its
		// road and lying beside this stretch of it.
		FDreamCityId From;
		if (const TArray<int32>* Here = Facing.Find(ParentId(Arriving)))
		{
			TMap<FDreamCityId, int32> Count;
			int32 Most = 0;
			for (const int32 Lot : *Here)
			{
				double Along = 0.0;
				double Off = 0.0;
				Locate(Network.SubEdges[Arriving].Points, true, Middles[Lot], Along, Off);
				if (Off > DistrictNear)
				{
					continue;
				}
				const int32 Now = ++Count.FindOrAdd(Layout.Lots[Lot].District);
				if (Now > Most)
				{
					Most = Now;
					From = Layout.Lots[Lot].District;
				}
			}
		}

		// Where a way out leads: followed from the junction, carrying on as straight as the roads let it; the first landmark along
		// it, else the first district other than the one coming in, each by how far along the way it lies -- past the corners of
		// the junction itself, whose lots face every way out of it.
		const auto LeadsTo = [&](int32 Current) -> FString
		{
			int32 At = Node;
			double Walked = 0.0;
			TSet<int32> Seen;
			double LandmarkAt = TNumericLimits<double>::Max();
			double DistrictAt = TNumericLimits<double>::Max();
			FString Landmark;
			FString District;
			while (Network.SubEdges.IsValidIndex(Current) && Walked < Reach && !Seen.Contains(Current))
			{
				Seen.Add(Current);
				const FDreamCitySubEdge& Sub = Network.SubEdges[Current];
				const bool bFromStart = Sub.StartNode == At;
				const double Clear = Walked > 0.0 ? 0.0 : PastTheJunction;
				for (const TPair<FVector2D, FString>& Each : Landmarks)
				{
					double Along = 0.0;
					double Off = 0.0;
					Locate(Sub.Points, bFromStart, Each.Key, Along, Off);
					if (Off <= LandmarkNear && Along > Clear && Walked + Along < LandmarkAt)
					{
						LandmarkAt = Walked + Along;
						Landmark = Each.Value;
					}
				}
				if (const TArray<int32>* Lots = Facing.Find(ParentId(Current)); Lots && District.IsEmpty())
				{
					for (const int32 Lot : *Lots)
					{
						const FDreamCityId& Of = Layout.Lots[Lot].District;
						const FString* Title = Of != From ? Titles.Find(Of) : nullptr;
						if (!Title)
						{
							continue;
						}
						double Along = 0.0;
						double Off = 0.0;
						Locate(Sub.Points, bFromStart, Middles[Lot], Along, Off);
						if (Off <= DistrictNear && Along > Clear && Walked + Along < DistrictAt)
						{
							DistrictAt = Walked + Along;
							District = *Title;
						}
					}
				}
				if (!Landmark.IsEmpty())
				{
					return Landmark;
				}
				Walked += LengthOf(Sub.Points);
				const int32 Next = Sub.StartNode == At ? Sub.EndNode : Sub.StartNode;
				if (!Network.Nodes.IsValidIndex(Next))
				{
					break;
				}
				const FVector2D Going = -Leaving(Sub, Next);
				int32 Best = INDEX_NONE;
				double Least = CarryOnWithin;
				for (const FDreamCityNodeLink& Link : Network.Nodes[Next].Links)
				{
					if (Link.SubEdge == Current || !LeavesBy(Layout, Link.SubEdge, Next))
					{
						continue;
					}
					const double Turn = FMath::Abs(TurnOf(Going, Leaving(Network.SubEdges[Link.SubEdge], Next)));
					if (Turn < Least)
					{
						Least = Turn;
						Best = Link.SubEdge;
					}
				}
				At = Next;
				Current = Best;
			}
			return Landmark.IsEmpty() ? District : Landmark;
		};

		// The ways out: nearest straight on, and on each side nearest square.
		double Straightest = StraightWithin;
		double SquarestLeft = TNumericLimits<double>::Max();
		double SquarestRight = TNumericLimits<double>::Max();
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			if (Link.SubEdge == Arriving || !LeavesBy(Layout, Link.SubEdge, Node))
			{
				continue;
			}
			const FVector2D Way = Leaving(Network.SubEdges[Link.SubEdge], Node);
			if (Way.IsNearlyZero())
			{
				continue;
			}
			const double Turn = TurnOf(In, Way);
			if (FMath::Abs(Turn) <= Straightest)
			{
				Straightest = FMath::Abs(Turn);
				Out.Straight.SubEdge = Link.SubEdge;
			}
			else if (Turn > StraightWithin && Turn <= Back && FMath::Abs(Turn - 90.0) < SquarestRight)
			{
				SquarestRight = FMath::Abs(Turn - 90.0);
				Out.Right.SubEdge = Link.SubEdge;
			}
			else if (Turn < -StraightWithin && Turn >= -Back && FMath::Abs(Turn + 90.0) < SquarestLeft)
			{
				SquarestLeft = FMath::Abs(Turn + 90.0);
				Out.Left.SubEdge = Link.SubEdge;
			}
		}
		const FString ComingIn = TitleOf(Arriving);
		TArray<FString> Leads;
		for (FDreamCityWayOut* Way : { &Out.Left, &Out.Straight, &Out.Right })
		{
			if (!Way->IsSet())
			{
				continue;
			}
			const FString Title = TitleOf(Way->SubEdge);
			if (!Title.IsEmpty() && !(Way == &Out.Straight && Title == ComingIn))
			{
				Way->Words.Add(Title);
			}
			const FString Where = LeadsTo(Way->SubEdge);
			if (!Where.IsEmpty() && !Way->Words.Contains(Where))
			{
				Way->Words.Add(Where);
				Leads.Add(Where);
			}
		}
		// Where every way out leads to one place, saying so tells nobody which way to take.
		const int32 Ways = (Out.Left.IsSet() ? 1 : 0) + (Out.Straight.IsSet() ? 1 : 0) + (Out.Right.IsSet() ? 1 : 0);
		if (Ways > 1 && Leads.Num() == Ways && !Leads.ContainsByPredicate([&Leads](const FString& Each) { return Each != Leads[0]; }))
		{
			for (FDreamCityWayOut* Way : { &Out.Left, &Out.Straight, &Out.Right })
			{
				Way->Words.Remove(Leads[0]);
			}
		}
		return Out;
	}

	bool ShapeSign(const FDreamCityDirections& Ways, const double Width, const double Height, const FString& FontFile, TArray<FVector2D>& OutCorners, FString* OutMissing)
	{
		using namespace DreamCityDirectionsPrivate;
		OutCorners.Reset();
		if (Ways.IsEmpty() || Width <= 0.0 || Height <= 0.0)
		{
			return true;
		}
		// The arrow: up the middle from near the bottom to the junction a little under the middle, on up to a head, and out to
		// a head either side; its arms no longer than a fifth of the face each, its heads a ninth of its height across.
		const double Shaft = Height * 0.07;
		const double HeadHalf = Height * 0.1;
		const double HeadLength = Height * 0.13;
		const FVector2D Junction(0.0, -Height * 0.08);
		const double Arm = FMath::Min(Width * 0.2, Height * 0.55);
		AddConvex(Bar(FVector2D(0.0, -Height * 0.42), Junction - FVector2D(0.0, Shaft * 0.5), Shaft), OutCorners);
		if (Ways.Straight.IsSet())
		{
			const double Tip = Height * 0.24;
			AddConvex(Bar(Junction - FVector2D(0.0, Shaft * 0.5), FVector2D(0.0, Tip - HeadLength), Shaft), OutCorners);
			AddConvex({ FVector2D(-HeadHalf, Tip - HeadLength), FVector2D(HeadHalf, Tip - HeadLength), FVector2D(0.0, Tip) }, OutCorners);
		}
		for (const double Side : { -1.0, 1.0 })
		{
			if (!(Side < 0.0 ? Ways.Left : Ways.Right).IsSet())
			{
				continue;
			}
			const FVector2D Tip = Junction + FVector2D(Side * Arm, 0.0);
			const FVector2D Neck = Tip - FVector2D(Side * HeadLength, 0.0);
			AddConvex(Bar(Junction - FVector2D(Side * Shaft * 0.5, 0.0), Neck, Shaft), OutCorners);
			AddConvex({ Neck + FVector2D(0.0, HeadHalf), Neck - FVector2D(0.0, HeadHalf), Tip }, OutCorners);
		}
		// What each way says: above the head straight on, beside the head of each turn, out to the face's edge.
		const double Margin = Width * 0.03;
		bool bRead = AddLines(Ways.Straight.Words, FVector2D(0.0, Height * 0.37), Width * 0.56, Height * 0.24, FontFile, OutCorners, OutMissing);
		const double Beside = Width * 0.5 - Margin - (Arm + Margin);
		for (const double Side : { -1.0, 1.0 })
		{
			const FDreamCityWayOut& Way = Side < 0.0 ? Ways.Left : Ways.Right;
			if (Way.IsSet() && bRead)
			{
				bRead = AddLines(Way.Words, Junction + FVector2D(Side * (Arm + Margin + Beside * 0.5), 0.0), Beside, Height * 0.4, FontFile, OutCorners, OutMissing);
			}
		}
		return bRead;
	}
}
