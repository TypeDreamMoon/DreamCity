// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoadSurface.h"

#include "Algo/Reverse.h"

namespace DreamCityRoadSurfacePrivate
{
	/** Where the road is at one station along it, and which way and how far out a point one centimetre right of
	 *  the centreline lies: on a straight stretch the right normal, at a bend the mitre of the two. */
	struct FAbreast
	{
		double Station = 0;
		FVector Point = FVector::ZeroVector;
		FVector2D Out = FVector2D::ZeroVector;

		FVector Offset(const double Right) const
		{
			return Point + FVector(Out * Right, 0.0);
		}
	};

	class FCenterline
	{
		/** A station this near a vertex is on it, cm. */
		static constexpr double VertexTolerance = 1e-3;

	public:
		FCenterline(const TArray<FVector>& InPoints, const double InMiterLimit)
			: MiterLimit(FMath::Max(InMiterLimit, 1.0))
		{
			for (const FVector& Point : InPoints)
			{
				if (Points.IsEmpty() || !FVector2D(Points.Last()).Equals(FVector2D(Point), UE_KINDA_SMALL_NUMBER))
				{
					Points.Add(Point);
				}
			}
			Stations.Add(0.0);
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				const FVector2D Along = FVector2D(Points[Index] - Points[Index - 1]);
				Stations.Add(Stations.Last() + Along.Size());
				const FVector2D Direction = Along.GetSafeNormal();
				Normals.Add(FVector2D(-Direction.Y, Direction.X));
			}
		}

		bool IsValid() const { return Points.Num() >= 2; }
		double Length() const { return Stations.Last(); }

		FAbreast At(const double Station) const
		{
			// The last segment starting at or before the station.
			int32 Segment = 0;
			while (Segment + 2 < Points.Num() && Stations[Segment + 1] <= Station)
			{
				++Segment;
			}
			FAbreast Result;
			Result.Station = Station;
			const double Span = Stations[Segment + 1] - Stations[Segment];
			const double T = Span > 0 ? FMath::Clamp((Station - Stations[Segment]) / Span, 0.0, 1.0) : 0.0;
			Result.Point = FMath::Lerp(Points[Segment], Points[Segment + 1], T);
			Result.Out = Normals[Segment];
			// On a vertex between two segments -- or a hair off one, a station measured from the road's other end -- the mitre,
			// so offset lines meet at the bend.
			const int32 Vertex = Segment > 0 && FMath::Abs(Station - Stations[Segment]) <= VertexTolerance ? Segment
				: Segment + 2 < Points.Num() && FMath::Abs(Stations[Segment + 1] - Station) <= VertexTolerance ? Segment + 1 : INDEX_NONE;
			if (Vertex != INDEX_NONE)
			{
				const FVector2D& Before = Normals[Vertex - 1];
				const FVector2D Mitre = (Before + Normals[Vertex]).GetSafeNormal();
				if (!Mitre.IsNearlyZero())
				{
					Result.Point = Points[Vertex];
					Result.Out = Mitre / FMath::Max(FVector2D::DotProduct(Mitre, Before), 1.0 / MiterLimit);
				}
			}
			return Result;
		}

		/** From, every vertex strictly between, To. */
		TArray<FAbreast> Between(const double From, const double To) const
		{
			TArray<FAbreast> Result;
			Result.Add(At(From));
			for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
			{
				if (Stations[Index] > From + VertexTolerance && Stations[Index] < To - VertexTolerance)
				{
					Result.Add(At(Stations[Index]));
				}
			}
			Result.Add(At(To));
			return Result;
		}

	private:
		TArray<FVector> Points;
		TArray<double> Stations;
		TArray<FVector2D> Normals;
		double MiterLimit = 4.0;
	};

	FDreamCityRoadStrip MakeStrip(const TArray<FAbreast>& Stations, const double LeftAt, const double RightAt)
	{
		FDreamCityRoadStrip Strip;
		for (const FAbreast& At : Stations)
		{
			Strip.Left.Add(At.Offset(LeftAt));
			Strip.Right.Add(At.Offset(RightAt));
			Strip.LeftUV.Add(FVector2D(At.Station, LeftAt));
			Strip.RightUV.Add(FVector2D(At.Station, RightAt));
		}
		return Strip;
	}

	TArray<FVector> MakeLine(const TArray<FAbreast>& Stations, const double Right)
	{
		TArray<FVector> Line;
		for (const FAbreast& At : Stations)
		{
			Line.Add(At.Offset(Right));
		}
		return Line;
	}

	/** Moves one end of a strip onto a junction's cut points, if they are where the strip put that end. */
	bool SnapEnd(FDreamCityRoadStrip& Strip, const bool bFirst, const FVector2D& Left, const FVector2D& Right, const double Tolerance)
	{
		if (Strip.IsEmpty())
		{
			return true;
		}
		FVector& StripLeft = bFirst ? Strip.Left[0] : Strip.Left.Last();
		FVector& StripRight = bFirst ? Strip.Right[0] : Strip.Right.Last();
		if (FVector2D::Distance(FVector2D(StripLeft), Left) > Tolerance || FVector2D::Distance(FVector2D(StripRight), Right) > Tolerance)
		{
			return false;
		}
		StripLeft.X = Left.X;
		StripLeft.Y = Left.Y;
		StripRight.X = Right.X;
		StripRight.Y = Right.Y;
		return true;
	}

	/** A lane beside parking keeps this much of the road at least, cm. */
	constexpr double MinLaneWidth = 200.0;

	/** No crossing between the junctions nearer the crossing at either end than this, clear of the turn arrows, cm. */
	constexpr double MidblockClear = 4000.0;

	/** A broken centre line's dashes and the gaps between them; a broken lane line's, and how far before a stop line its lanes
	 *  come to it runs unbroken, cm. */
	constexpr double CentreDash = 500.0;
	constexpr double CentreDashGap = 500.0;
	constexpr double LaneDash = 600.0;
	constexpr double LaneDashGap = 900.0;
	constexpr double LaneSolidReach = 3000.0;

	/** Two yellow centre lines' middles apart, cm: a line's width between them. */
	constexpr double DoubleLinesApart = 30.0;

	/** A crossing ahead: how far before it a lane coming to it is painted with a diamond -- behind the turn arrows 3 m and 30 m
	 *  before its stop line (DreamCityArrows.h) -- and the diamond's length along the lane
	 *  and width across it, cm. */
	constexpr double DiamondsBefore[] = { 3800.0, 5800.0 };
	constexpr double DiamondLength = 300.0;
	constexpr double DiamondWidth = 150.0;

	/** Tactile paving: a guiding strip's width, how deep the tiles warning of a crossing lie in from the kerb, how much of the
	 *  sidewalk outside a guiding strip it keeps clear at least, and how far apart its rows are along the road, cm. */
	constexpr double TactileWidth = 30.0;
	constexpr double TactileWarning = 60.0;
	constexpr double TactileClear = 15.0;
	constexpr double TactileStep = 100.0;

	/** A hump before a stop line: how far before the line its near side is -- between the line and the turn arrows 3 m before
	 *  it (DreamCityArrows.h) -- and how deep it is along the road, cm. */
	constexpr double HumpBeforeStop = 100.0;
	constexpr double HumpDepth = 40.0;

	/** A line along a kerb nobody parks by: how far in from the kerb its middle runs, and a broken one's dashes and the gaps
	 *  between them, cm. */
	constexpr double NoParkingIn = 20.0;
	constexpr double NoParkingDash = 100.0;
	constexpr double NoParkingDashGap = 100.0;

	/** The span across the road, right of the centreline, that the lanes going one way take. */
	struct FBand
	{
		double From = 0;
		double To = 0;
		int32 Lanes = 0;
	};
}

FDreamCityRoadSurface BuildRoadSurface(const FDreamCityRoadSurfaceInput& Input)
{
	using namespace DreamCityRoadSurfacePrivate;

	FDreamCityRoadSurface Out;
	Out.SubEdge = Input.SubEdge;

	const FCenterline Line(Input.Centerline, Input.MiterLimit);
	if (!Line.IsValid())
	{
		Out.Issues.Add({ EDreamCityRoadIssue::Degenerate, FString::Printf(TEXT("Road %s has no length."), *Input.SubEdge.ToString()) });
		return Out;
	}

	const double From = FMath::Max(Input.Start.Cut.Setback, 0.0);
	const double To = Line.Length() - FMath::Max(Input.End.Cut.Setback, 0.0);
	if (To - From <= UE_KINDA_SMALL_NUMBER)
	{
		Out.Issues.Add({ EDreamCityRoadIssue::NoRoom, FString::Printf(TEXT("Road %s is %.0f cm long but its junctions take %.0f cm of it."),
			*Input.SubEdge.ToString(), Line.Length(), Input.Start.Cut.Setback + Input.End.Cut.Setback) });
		return Out;
	}

	const FDreamCityRoadProfile& Profile = Input.Profile;
	const double Left = -FMath::Max(Profile.LeftHalfWidth, 0.0);
	const double Right = FMath::Max(Profile.RightHalfWidth, 0.0);
	const double LeftStreet = Left - FMath::Max(Profile.LeftSidewalk, 0.0);
	const double RightStreet = Right + FMath::Max(Profile.RightSidewalk, 0.0);

	const TArray<FAbreast> Whole = Line.Between(From, To);
	Out.Carriageway = MakeStrip(Whole, Left, Right);
	if (LeftStreet < Left)
	{
		Out.LeftSidewalk = MakeStrip(Whole, LeftStreet, Left);
	}
	if (RightStreet > Right)
	{
		Out.RightSidewalk = MakeStrip(Whole, Right, RightStreet);
	}

	const double StartCrossing = FMath::Clamp(Input.Start.Crossing, 0.0, To - From);
	const double EndCrossing = FMath::Clamp(Input.End.Crossing, 0.0, To - From - StartCrossing);
	if (StartCrossing > 0)
	{
		Out.StartCrossing = MakeStrip(Line.Between(From, From + StartCrossing), Left, Right);
	}
	if (EndCrossing > 0)
	{
		Out.EndCrossing = MakeStrip(Line.Between(To - EndCrossing, To), Left, Right);
	}

	// Join the junctions: at the start the cut is seen driving the same way as the road, at the end the other way.
	const FDreamCityJunctionCut& StartCut = Input.Start.Cut;
	const FDreamCityJunctionCut& EndCut = Input.End.Cut;
	const double Tolerance = Input.SnapTolerance;
	bool bStartJoined = SnapEnd(Out.Carriageway, true, StartCut.Left, StartCut.Right, Tolerance);
	bStartJoined &= SnapEnd(Out.LeftSidewalk, true, StartCut.StreetLeft, StartCut.Left, Tolerance);
	bStartJoined &= SnapEnd(Out.RightSidewalk, true, StartCut.Right, StartCut.StreetRight, Tolerance);
	bStartJoined &= SnapEnd(Out.StartCrossing, true, StartCut.Left, StartCut.Right, Tolerance);
	bool bEndJoined = SnapEnd(Out.Carriageway, false, EndCut.Right, EndCut.Left, Tolerance);
	bEndJoined &= SnapEnd(Out.LeftSidewalk, false, EndCut.StreetRight, EndCut.Right, Tolerance);
	bEndJoined &= SnapEnd(Out.RightSidewalk, false, EndCut.Left, EndCut.StreetLeft, Tolerance);
	bEndJoined &= SnapEnd(Out.EndCrossing, false, EndCut.Right, EndCut.Left, Tolerance);
	const auto ReportUnjoined = [&Out, &Input](const TCHAR* End)
	{
		Out.Issues.Add({ EDreamCityRoadIssue::CutOffCentreline, FString::Printf(TEXT("Road %s: the junction at its %s cut it away from its centreline, as if the road ran straight from the node."),
			*Input.SubEdge.ToString(), End) });
	};
	if (!bStartJoined)
	{
		ReportUnjoined(TEXT("start"));
	}
	if (!bEndJoined)
	{
		ReportUnjoined(TEXT("end"));
	}

	// The lanes: each direction keeps to its side of the centreline, or of the median, unless the road is one-way.
	const int32 Forward = FMath::Max(Profile.ForwardLanes, 0);
	const int32 Backward = FMath::Max(Profile.BackwardLanes, 0);
	const bool bTwoWay = Forward > 0 && Backward > 0;
	const double HalfMedian = bTwoWay ? FMath::Clamp(Profile.Median * 0.5, 0.0, FMath::Min(-Left, Right)) : 0.0;
	// By each kerb, from the kerb in: a shoulder, a lane for bicycles, parking -- as wide as asked where that leaves each lane
	// beside them 2 m; where it does not, each narrower in proportion.
	const double Shoulder = FMath::Max(Profile.Shoulder, 0.0);
	const double Bike = FMath::Max(Profile.BikeLane, 0.0);
	double LeftParking = FMath::Max(Profile.LeftParking, 0.0);
	double RightParking = FMath::Max(Profile.RightParking, 0.0);
	double LeftShare = 1.0;
	double RightShare = 1.0;
	const double LeftAsked = Shoulder + Bike + LeftParking;
	const double RightAsked = Shoulder + Bike + RightParking;
	if (bTwoWay)
	{
		const int32 RightLanes = Profile.bKeepRight ? Forward : Backward;
		const int32 LeftLanes = Profile.bKeepRight ? Backward : Forward;
		RightShare = RightAsked > 0.0 ? FMath::Min(FMath::Max(Right - HalfMedian - MinLaneWidth * RightLanes, 0.0) / RightAsked, 1.0) : 1.0;
		LeftShare = LeftAsked > 0.0 ? FMath::Min(FMath::Max(-Left - HalfMedian - MinLaneWidth * LeftLanes, 0.0) / LeftAsked, 1.0) : 1.0;
	}
	else if (LeftAsked + RightAsked > 0.0)
	{
		const double Spare = FMath::Max(Right - Left - MinLaneWidth * (Forward + Backward), 0.0);
		LeftShare = RightShare = FMath::Min(Spare / (LeftAsked + RightAsked), 1.0);
	}
	LeftParking *= LeftShare;
	RightParking *= RightShare;
	const double LeftShoulderTo = Left + Shoulder * LeftShare;
	const double LeftBikeTo = LeftShoulderTo + Bike * LeftShare;
	const double RightShoulderFrom = Right - Shoulder * RightShare;
	const double RightBikeFrom = RightShoulderFrom - Bike * RightShare;
	const double LeftLanesFrom = LeftBikeTo + LeftParking;
	const double RightLanesTo = RightBikeFrom - RightParking;
	FBand ForwardBand;
	FBand BackwardBand;
	if (bTwoWay)
	{
		const FBand RightBand{ HalfMedian, RightLanesTo, 0 };
		const FBand LeftBand{ LeftLanesFrom, -HalfMedian, 0 };
		ForwardBand = Profile.bKeepRight ? RightBand : LeftBand;
		BackwardBand = Profile.bKeepRight ? LeftBand : RightBand;
	}
	else
	{
		ForwardBand = BackwardBand = FBand{ LeftLanesFrom, RightLanesTo, 0 };
	}
	ForwardBand.Lanes = Forward;
	BackwardBand.Lanes = Backward;

	// The lanes' middles, cut to cut, where the markings divide them. Kept right, a lane's ordinal counts from the leftmost the
	// way it runs: from the middle of a two-way road out to the kerb.
	const double Gap = FMath::Max(Input.MarkingGap, 0.0);
	const auto AddLanes = [&](const FBand& Band, const bool bForwardLanes)
	{
		const double Width = Band.Lanes > 0 ? (Band.To - Band.From) / Band.Lanes : 0.0;
		for (int32 Across = 0; Across < Band.Lanes; ++Across)
		{
			const double Offset = Band.From + Width * (Across + 0.5);
			FDreamCityRoadLane& Lane = Out.Lanes.AddDefaulted_GetRef();
			Lane.bForward = bForwardLanes;
			Lane.Ordinal = bForwardLanes == Profile.bKeepRight ? Across : Band.Lanes - 1 - Across;
			Lane.Width = Width;
			Lane.bBus = Profile.bBusLanes && Band.Lanes >= 2 && Lane.Ordinal == Band.Lanes - 1;
			Lane.Points = MakeLine(Whole, Offset);
			// On the cuts, as the carriageway's ends are: the start cut runs from the left kerb to the right, the end cut the
			// other way, seen from its own node.
			const double Across01 = Right > Left ? (Offset - Left) / (Right - Left) : 0.5;
			if (bStartJoined && Lane.Points.Num() >= 2)
			{
				const FVector2D At = FMath::Lerp(StartCut.Left, StartCut.Right, Across01);
				Lane.Points[0] = FVector(At, Lane.Points[0].Z);
			}
			if (bEndJoined && Lane.Points.Num() >= 2)
			{
				const FVector2D At = FMath::Lerp(EndCut.Right, EndCut.Left, Across01);
				Lane.Points.Last() = FVector(At, Lane.Points.Last().Z);
			}
			const FDreamCityRoadEnd& Reached = bForwardLanes ? Input.End : Input.Start;
			Lane.StopBack = Reached.bStop ? (bForwardLanes ? EndCrossing : StartCrossing) + Gap : -1.0;
			if (!bForwardLanes)
			{
				Algo::Reverse(Lane.Points);
			}
		}
	};
	AddLanes(BackwardBand, false);
	AddLanes(ForwardBand, true);
	// Each way from the middle outwards.
	Out.Lanes.StableSort([](const FDreamCityRoadLane& A, const FDreamCityRoadLane& B)
	{
		return A.bForward != B.bForward ? !A.bForward : A.Ordinal < B.Ordinal;
	});

	// The paint stops short of a junction; where the road runs straight on into the next one, its cut taking nothing, it
	// runs on to the end.
	const double PaintFrom = From + StartCrossing + (StartCut.Setback > UE_KINDA_SMALL_NUMBER ? FMath::Max(Input.MarkingGap, 0.0) : 0.0);
	const double PaintTo = To - EndCrossing - (EndCut.Setback > UE_KINDA_SMALL_NUMBER ? FMath::Max(Input.MarkingGap, 0.0) : 0.0);
	if (PaintTo <= PaintFrom || Forward + Backward == 0)
	{
		return Out;
	}
	const TArray<FAbreast> Painted = Line.Between(PaintFrom, PaintTo);

	// The crossings between the junctions: spread evenly between the crossings at its ends, as few as leave no two of them --
	// nor one and an end's -- further apart than Midblock; one that would come within MidblockClear of an end's is left out,
	// clear of the turn arrows there. The paint stops short of each -- its lines, the median, the bus and bicycle lanes, all
	// laid along PaintedPieces -- so none of it lies under the crossing's bars; the parking runs on.
	TArray<TPair<double, double>> PaintedPieces = { { PaintFrom, PaintTo } };
	// Each crossing between the junctions, from its near side to its far side along the road.
	TArray<TPair<double, double>> MidSpans;
	if (Profile.Midblock > 0.0 && Profile.MidblockDepth > 0.0)
	{
		const double First = From + StartCrossing;
		const double Last = To - EndCrossing;
		const int32 Count = Last > First ? FMath::CeilToInt32((Last - First) / Profile.Midblock - UE_KINDA_SMALL_NUMBER) - 1 : 0;
		const double Half = Profile.MidblockDepth * 0.5;
		const double PaintGap = FMath::Max(Input.MarkingGap, 0.0);
		for (int32 Index = 1; Index <= Count; ++Index)
		{
			const double At = First + (Last - First) * Index / (Count + 1);
			if (At - First < MidblockClear || Last - At < MidblockClear)
			{
				continue;
			}
			Out.MidCrossings.Add(MakeStrip(Line.Between(At - Half, At + Half), Left, Right));
			MidSpans.Emplace(At - Half, At + Half);
			TPair<double, double>& Before = PaintedPieces.Last();
			const double Was = Before.Value;
			Before.Value = At - Half - PaintGap;
			PaintedPieces.Emplace(At + Half + PaintGap, Was);
		}
		PaintedPieces.RemoveAll([](const TPair<double, double>& Piece) { return Piece.Value <= Piece.Key; });
	}
	// A line Offset right of the centreline along every piece of the road that is painted: unbroken, or broken into dashes Dash
	// long and Gap apart -- but unbroken over SolidAtStart from where the paint starts and SolidAtEnd up to where it ends.
	// A strip from Offset to Over right of the centreline along every piece of the road that is painted, in order along it.
	const auto PaintStrips = [&Line, &PaintedPieces](const double Offset, const double Over)
	{
		TArray<FDreamCityRoadStrip> Strips;
		for (const TPair<double, double>& Piece : PaintedPieces)
		{
			Strips.Add(MakeStrip(Line.Between(Piece.Key, Piece.Value), Offset, Over));
		}
		return Strips;
	};
	const auto PaintLine = [&Line, &PaintedPieces, &Out, PaintFrom, PaintTo](const EDreamCityRoadMarking Kind, const double Offset, const bool bYellow = false,
		const double Dash = 0.0, const double DashGap = 0.0, const double SolidAtStart = 0.0, const double SolidAtEnd = 0.0)
	{
		const auto Paint = [&](const double A, const double B)
		{
			if (B - A > UE_KINDA_SMALL_NUMBER)
			{
				Out.Markings.Add({ Kind, MakeLine(Line.Between(A, B), Offset), bYellow });
			}
		};
		for (const TPair<double, double>& Piece : PaintedPieces)
		{
			const double BrokenFrom = FMath::Max(Piece.Key, PaintFrom + SolidAtStart);
			const double BrokenTo = FMath::Min(Piece.Value, PaintTo - SolidAtEnd);
			if (Dash <= 0.0 || BrokenTo <= BrokenFrom)
			{
				Paint(Piece.Key, Piece.Value);
				continue;
			}
			Paint(Piece.Key, BrokenFrom);
			for (double At = BrokenFrom; At < BrokenTo; At += Dash + DashGap)
			{
				Paint(At, FMath::Min(At + Dash, BrokenTo));
			}
			Paint(BrokenTo, Piece.Value);
		}
	};
	if (HalfMedian > 0)
	{
		Out.Median = PaintStrips(-HalfMedian, HalfMedian);
	}
	else if (bTwoWay)
	{
		switch (Profile.CentreLine)
		{
		case EDreamCityCentreLine::Yellow:
			PaintLine(EDreamCityRoadMarking::Centre, 0.0, true);
			break;
		case EDreamCityCentreLine::DoubleYellow:
			PaintLine(EDreamCityRoadMarking::Centre, -DoubleLinesApart * 0.5, true);
			PaintLine(EDreamCityRoadMarking::Centre, DoubleLinesApart * 0.5, true);
			break;
		case EDreamCityCentreLine::Dashed:
			PaintLine(EDreamCityRoadMarking::Centre, 0.0, false, CentreDash, CentreDashGap);
			break;
		default:
			PaintLine(EDreamCityRoadMarking::Centre, 0.0);
			break;
		}
	}
	if (LeftParking > 0)
	{
		Out.LeftParking = MakeStrip(Painted, LeftBikeTo, LeftLanesFrom);
		PaintLine(EDreamCityRoadMarking::Parking, LeftLanesFrom);
	}
	if (RightParking > 0)
	{
		Out.RightParking = MakeStrip(Painted, RightLanesTo, RightBikeFrom);
		PaintLine(EDreamCityRoadMarking::Parking, RightLanesTo);
	}
	// A shoulder's line along its inside; a bicycle lane painted, and a line along its inside.
	if (LeftShoulderTo > Left)
	{
		PaintLine(EDreamCityRoadMarking::Edge, LeftShoulderTo);
	}
	if (RightShoulderFrom < Right)
	{
		PaintLine(EDreamCityRoadMarking::Edge, RightShoulderFrom);
	}
	if (LeftBikeTo > LeftShoulderTo)
	{
		Out.LeftBikeLane = PaintStrips(LeftShoulderTo, LeftBikeTo);
		PaintLine(EDreamCityRoadMarking::Edge, LeftBikeTo);
	}
	if (RightBikeFrom < RightShoulderFrom)
	{
		Out.RightBikeLane = PaintStrips(RightBikeFrom, RightShoulderFrom);
		PaintLine(EDreamCityRoadMarking::Edge, RightBikeFrom);
	}
	// Nobody parks by the kerb: a yellow line along each kerb with no parking beside it, unbroken or in dashes, over a shoulder
	// or a bicycle lane there.
	if (Profile.NoParking != EDreamCityNoParking::None)
	{
		const bool bDashed = Profile.NoParking == EDreamCityNoParking::Dashed;
		const double Dash = bDashed ? NoParkingDash : 0.0;
		const double DashGap = bDashed ? NoParkingDashGap : 0.0;
		if (LeftParking <= 0.0)
		{
			PaintLine(EDreamCityRoadMarking::NoParking, Left + NoParkingIn, true, Dash, DashGap);
		}
		if (RightParking <= 0.0)
		{
			PaintLine(EDreamCityRoadMarking::NoParking, Right - NoParkingIn, true, Dash, DashGap);
		}
	}
	// The bus lanes, by the kerb each way that has two lanes or more: on the right of a band its traffic keeps right on, or
	// on its left.
	if (Profile.bBusLanes)
	{
		const auto BusLane = [&](const FBand& Band, const bool bForwardLanes)
		{
			if (Band.Lanes < 2)
			{
				return;
			}
			const double Width = (Band.To - Band.From) / Band.Lanes;
			const bool bOnRight = bForwardLanes == Profile.bKeepRight;
			(bOnRight ? Out.RightBusLane : Out.LeftBusLane) = bOnRight ? PaintStrips(Band.To - Width, Band.To) : PaintStrips(Band.From, Band.From + Width);
		};
		if (Forward > 0)
		{
			BusLane(ForwardBand, true);
		}
		if (Backward > 0 && (bTwoWay || Forward == 0))
		{
			BusLane(BackwardBand, false);
		}
	}

	// The lines between lanes going the same way, and which way that is.
	TArray<TPair<double, bool>> Dividers;
	const auto Divide = [&Dividers](const FBand& Band, const bool bForwardLanes)
	{
		for (int32 Lane = 1; Lane < Band.Lanes; ++Lane)
		{
			Dividers.Emplace(Band.From + (Band.To - Band.From) * Lane / Band.Lanes, bForwardLanes);
		}
	};
	if (bTwoWay)
	{
		Divide(BackwardBand, false);
		Divide(ForwardBand, true);
	}
	else
	{
		Divide(Forward > 0 ? ForwardBand : BackwardBand, Forward > 0); // a one-way road's lanes share the one band
	}
	Dividers.Sort([](const TPair<double, bool>& A, const TPair<double, bool>& B) { return A.Key < B.Key; });
	for (const TPair<double, bool>& Divider : Dividers)
	{
		if (Profile.LaneLine == EDreamCityLaneLine::Dashed)
		{
			// Unbroken over the last stretch before the stop line its lanes come to.
			const bool bForwardLanes = Divider.Value;
			PaintLine(EDreamCityRoadMarking::Lane, Divider.Key, false, LaneDash, LaneDashGap, !bForwardLanes && Input.Start.bStop ? LaneSolidReach : 0.0,
				bForwardLanes && Input.End.bStop ? LaneSolidReach : 0.0);
		}
		else
		{
			PaintLine(EDreamCityRoadMarking::Lane, Divider.Key);
		}
	}

	if (Input.Start.bStop && Backward > 0)
	{
		const FAbreast At = Line.At(PaintFrom);
		Out.Markings.Add({ EDreamCityRoadMarking::Stop, { At.Offset(BackwardBand.From), At.Offset(BackwardBand.To) } });
	}
	if (Input.End.bStop && Forward > 0)
	{
		const FAbreast At = Line.At(PaintTo);
		Out.Markings.Add({ EDreamCityRoadMarking::Stop, { At.Offset(ForwardBand.From), At.Offset(ForwardBand.To) } });
	}

	// A hump before each stop line, kerb to kerb -- either side of a median -- where it lies wholly on a piece of the road that
	// is painted.
	if (Profile.bHumps)
	{
		const auto Hump = [&](const double Stop, const double Way)
		{
			const double A = FMath::Min(Stop - Way * HumpBeforeStop, Stop - Way * (HumpBeforeStop + HumpDepth));
			const double B = A + HumpDepth;
			if (!PaintedPieces.ContainsByPredicate([A, B](const TPair<double, double>& Piece) { return Piece.Key <= A && B <= Piece.Value; }))
			{
				return;
			}
			const TArray<FAbreast> Across = Line.Between(A, B);
			if (HalfMedian > 0)
			{
				Out.Humps.Add(MakeStrip(Across, Left, -HalfMedian));
				Out.Humps.Add(MakeStrip(Across, HalfMedian, Right));
			}
			else
			{
				Out.Humps.Add(MakeStrip(Across, Left, Right));
			}
		};
		if (Input.Start.bStop && Backward > 0)
		{
			Hump(PaintFrom, -1.0);
		}
		if (Input.End.bStop && Forward > 0)
		{
			Hump(PaintTo, 1.0);
		}
	}

	// A crossing ahead: a diamond in the middle of each lane coming to a crossing, DiamondsBefore before its near side, where it
	// lies wholly on a piece of the road that is painted.
	if (Profile.bDiamonds)
	{
		const auto Diamonds = [&](const FBand& Band, const double Near, const double Way)
		{
			const double LaneWidth = Band.Lanes > 0 ? (Band.To - Band.From) / Band.Lanes : 0.0;
			const double HalfWide = FMath::Min(DiamondWidth * 0.5, LaneWidth * 0.3);
			for (const double Before : DiamondsBefore)
			{
				const double Middle = Near - Way * Before;
				const double Back = Middle - DiamondLength * 0.5;
				const double Front = Middle + DiamondLength * 0.5;
				if (!PaintedPieces.ContainsByPredicate([Back, Front](const TPair<double, double>& Piece) { return Piece.Key <= Back && Front <= Piece.Value; }))
				{
					continue;
				}
				for (int32 Across = 0; Across < Band.Lanes; ++Across)
				{
					const double Offset = Band.From + LaneWidth * (Across + 0.5);
					const FVector Tip = Line.At(Middle + Way * DiamondLength * 0.5).Offset(Offset);
					const FVector Tail = Line.At(Middle - Way * DiamondLength * 0.5).Offset(Offset);
					const FAbreast Abreast = Line.At(Middle);
					const FVector OneSide = Abreast.Offset(Offset - HalfWide);
					const FVector OtherSide = Abreast.Offset(Offset + HalfWide);
					for (const TPair<FVector, FVector>& Side : { TPair<FVector, FVector>(Tail, OneSide), TPair<FVector, FVector>(OneSide, Tip),
						TPair<FVector, FVector>(Tip, OtherSide), TPair<FVector, FVector>(OtherSide, Tail) })
					{
						Out.Markings.Add({ EDreamCityRoadMarking::Diamond, { Side.Key, Side.Value } });
					}
				}
			}
		};
		// The lanes going towards the end come to its crossing and to each crossing between from the start's side; the lanes
		// going back, the other way.
		if (Forward > 0)
		{
			if (EndCrossing > 0)
			{
				Diamonds(ForwardBand, To - EndCrossing, 1.0);
			}
			for (const TPair<double, double>& Mid : MidSpans)
			{
				Diamonds(ForwardBand, Mid.Key, 1.0);
			}
		}
		if (Backward > 0)
		{
			if (StartCrossing > 0)
			{
				Diamonds(BackwardBand, From + StartCrossing, -1.0);
			}
			for (const TPair<double, double>& Mid : MidSpans)
			{
				Diamonds(BackwardBand, Mid.Value, -1.0);
			}
		}
	}

	// Tactile paving on each sidewalk wide enough for it: a guiding strip Tactile in from the kerb, from the middle of the crossing
	// at one end to the middle of the one at the other -- the road's whole length where it has none -- and at each crossing, by the
	// kerb as wide as the crossing, tiles warning of it, and a guiding piece across from them to the strip at the crossing's middle.
	// A row every TactileStep along, so that a driveway can leave out what lies over it.
	const double Tactile = FMath::Max(Profile.Tactile, 0.0);
	if (Tactile > 0.0)
	{
		TArray<TPair<double, double>> Crossings;
		if (StartCrossing > 0)
		{
			Crossings.Emplace(From, From + StartCrossing);
		}
		Crossings.Append(MidSpans);
		if (EndCrossing > 0)
		{
			Crossings.Emplace(To - EndCrossing, To);
		}
		const auto Rows = [&Line](const double A, const double B)
		{
			TArray<FAbreast> Result = Line.Between(A, B);
			for (double At = A + TactileStep; At < B - TactileStep * 0.5; At += TactileStep)
			{
				Result.Add(Line.At(At));
			}
			Result.Sort([](const FAbreast& X, const FAbreast& Y) { return X.Station < Y.Station; });
			return Result;
		};
		const double Half = TactileWidth * 0.5;
		const auto Pave = [&](TArray<FDreamCityRoadStrip>& Into, const double Kerb, const double StreetLine, const double Outward)
		{
			if ((StreetLine - Kerb) * Outward < Tactile + Half + TactileClear)
			{
				return;
			}
			const auto Strip = [&](const double A, const double B, const double OffA, const double OffB)
			{
				if (B - A > 1.0)
				{
					Into.Add(MakeStrip(Rows(A, B), FMath::Min(OffA, OffB), FMath::Max(OffA, OffB)));
				}
			};
			const double GuideIn = Kerb + Outward * (Tactile - Half);
			const double GuideOut = Kerb + Outward * (Tactile + Half);
			Strip(StartCrossing > 0 ? From + StartCrossing * 0.5 : From, EndCrossing > 0 ? To - EndCrossing * 0.5 : To, GuideIn, GuideOut);
			for (const TPair<double, double>& Crossing : Crossings)
			{
				const double Middle = (Crossing.Key + Crossing.Value) * 0.5;
				Strip(Crossing.Key, Crossing.Value, Kerb, Kerb + Outward * TactileWarning);
				if (Tactile - Half > TactileWarning)
				{
					Strip(Middle - Half, Middle + Half, Kerb + Outward * TactileWarning, GuideIn);
				}
			}
		};
		if (LeftStreet < Left)
		{
			Pave(Out.LeftTactile, Left, LeftStreet, -1.0);
		}
		if (RightStreet > Right)
		{
			Pave(Out.RightTactile, Right, RightStreet, 1.0);
		}
	}
	return Out;
}
