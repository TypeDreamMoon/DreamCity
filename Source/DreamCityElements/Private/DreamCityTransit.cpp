// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTransit.h"

#include "Algo/Sort.h"
#include "DreamCityRoadNetwork.h"

#include "DreamCityCity.h"
#include "DreamCityLots.h"
#include "DreamCityStationStairs.h"
#include "DreamCityViaducts.h"

namespace DreamCityTransitPrivate
{
	/** Points of a line closer than this are one, cm. */
	constexpr double SamePoint = 1.0;

	/** A station asked for near a point further than this from its line is said to be, cm. */
	constexpr double FarFromLine = 5000.0;

	FDreamCityDiagnostic Warning(const TCHAR* Code, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = Message;
		Diagnostic.Ids = MoveTemp(Ids);
		return Diagnostic;
	}

	/** The line's points as a polyline walked from its start: a loop's with its first point again at its end. */
	TArray<FVector> Walked(const FDreamCityRail& Line)
	{
		TArray<FVector> Points = Line.Points;
		if (Line.bLoop && Points.Num() > 1)
		{
			const FVector First = Points[0];
			Points.Add(First);
		}
		return Points;
	}

	/** The right of a way, on the ground: in Unreal's frame, +Y is right of +X. */
	FVector RightOf(const FVector& Along)
	{
		return FVector(-Along.Y, Along.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
	}

	/** The segment Along falls in, and how far into it, of a walked polyline; Along taken round a loop, held otherwise. */
	int32 SegmentAt(const TArray<FVector>& Points, const bool bLoop, double& InOutAlong, double& OutT)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector::Dist(Points[Index], Points[Index + 1]);
		}
		if (bLoop && Length > 0.0)
		{
			InOutAlong = FMath::Fmod(InOutAlong, Length);
			if (InOutAlong < 0.0)
			{
				InOutAlong += Length;
			}
		}
		else
		{
			InOutAlong = FMath::Clamp(InOutAlong, 0.0, Length);
		}
		double Walked = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const double Span = FVector::Dist(Points[Index], Points[Index + 1]);
			if (InOutAlong <= Walked + Span || Index + 2 == Points.Num())
			{
				OutT = Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((InOutAlong - Walked) / Span, 0.0, 1.0) : 0.0;
				return Index;
			}
			Walked += Span;
		}
		OutT = 0.0;
		return 0;
	}
}

int32 FDreamCityTransit::FindStation(const FDreamCityId& Id) const
{
	return Stations.IndexOfByPredicate([&Id](const FDreamCityStation& Station) { return Station.Id == Id; });
}

namespace DreamCity
{
	namespace Transit
	{
		double LengthOf(const FDreamCityRail& Line)
		{
			const TArray<FVector> Points = DreamCityTransitPrivate::Walked(Line);
			double Length = 0.0;
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				Length += FVector::Dist(Points[Index], Points[Index + 1]);
			}
			return Length;
		}

		FVector PointAt(const FDreamCityRail& Line, double Along, FVector* OutDirection)
		{
			using namespace DreamCityTransitPrivate;
			const TArray<FVector> Points = Walked(Line);
			if (Points.Num() < 2)
			{
				if (OutDirection)
				{
					*OutDirection = FVector::ForwardVector;
				}
				return Points.IsEmpty() ? FVector::ZeroVector : Points[0];
			}
			double T = 0.0;
			const int32 Segment = SegmentAt(Points, Line.bLoop, Along, T);
			if (OutDirection)
			{
				*OutDirection = (Points[Segment + 1] - Points[Segment]).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			}
			return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
		}

		double AlongNearest(const FDreamCityRail& Line, const FVector2D& Point)
		{
			const TArray<FVector> Points = DreamCityTransitPrivate::Walked(Line);
			double Best = TNumericLimits<double>::Max();
			double BestAlong = 0.0;
			double Walked = 0.0;
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				const FVector2D A(Points[Index]);
				const FVector2D B(Points[Index + 1]);
				const FVector2D AB = B - A;
				const double Span = FVector::Dist(Points[Index], Points[Index + 1]);
				const double T = AB.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
				const double Off = FVector2D::DistSquared(A + AB * T, Point);
				if (Off < Best)
				{
					Best = Off;
					BestAlong = Walked + Span * T;
				}
				Walked += Span;
			}
			return BestAlong;
		}

		bool CrossingClosed(const FDreamCityRail& Line, const FDreamCityLevelCrossing& Crossing, const double Along, const int32 Direction,
			const double TrainLength, const double Speed, const double WarnTime)
		{
			const double Warning = FMath::Max(Speed * WarnTime, CrossingLeastWarning);
			const double Behind = (Crossing.To - Crossing.From) + TrainLength + CrossingClearance;
			// How far the front is short of the crossing's near edge, the way it runs: less than nothing once over it.
			double Short = Direction >= 0 ? Crossing.From - Along : Along - Crossing.To;
			const double Length = Line.bLoop ? LengthOf(Line) : 0.0;
			if (Length > 0.0)
			{
				Short = FMath::Fmod(Short + Behind, Length);
				Short = (Short < 0.0 ? Short + Length : Short) - Behind;
			}
			return Short <= Warning && Short >= -Behind;
		}

		double CorridorHalfWidth(const FDreamCityRail& Line)
		{
			return Line.Width * 0.5 + Line.PlatformWidth + CorridorWallThickness;
		}

		double MarginOf(const FDreamCityRail& Line)
		{
			return Line.Margin > 0.0f ? double(Line.Margin) : RailMargin;
		}

		TArray<FDreamCityLevelCrossing> LevelCrossings(const FDreamCityTransit& Transit, const FDreamCityNetwork& Network, const TFunctionRef<double(const FVector2D&)> GroundAt)
		{
			// The sharpest a road may cross a line at before its street lines are taken as that far along it.
			const double LeastSine = FMath::Sin(UE_DOUBLE_PI / 8.0);
			TArray<FDreamCityLevelCrossing> Out;
			for (int32 Index = 0; Index < Transit.Lines.Num(); ++Index)
			{
				const FDreamCityRail& Line = Transit.Lines[Index];
				if (Line.Layer > 0 || Line.Points.Num() < 2)
				{
					continue;
				}
				// The line's segments, a loop's way back too, each with how far along the line it starts.
				TArray<FVector> Points = Line.Points;
				if (Line.bLoop)
				{
					Points.Add(Line.Points[0]);
				}
				TArray<double> Starts;
				double Walked = 0.0;
				for (int32 Point = 0; Point < Points.Num(); ++Point)
				{
					Starts.Add(Walked);
					Walked += Point + 1 < Points.Num() ? FVector::Dist(Points[Point], Points[Point + 1]) : 0.0;
				}
				const int32 First = Out.Num();
				for (const FDreamCitySubEdge& Edge : Network.SubEdges)
				{
					if (Edge.Layer != 0 || Edge.Width <= 0.0 || Edge.Points.Num() < 2 || !Network.ParentEdges.IsValidIndex(Edge.ParentIndex)
						|| Network.ParentEdges[Edge.ParentIndex].Kind != EDreamCityRoadKind::Road)
					{
						continue;
					}
					for (int32 A = 0; A + 1 < Points.Num(); ++A)
					{
						for (int32 B = 0; B + 1 < Edge.Points.Num(); ++B)
						{
							const FVector P0(Points[A].X, Points[A].Y, 0.0);
							const FVector P1(Points[A + 1].X, Points[A + 1].Y, 0.0);
							const FVector Q0(Edge.Points[B].X, Edge.Points[B].Y, 0.0);
							const FVector Q1(Edge.Points[B + 1].X, Edge.Points[B + 1].Y, 0.0);
							FVector Hit;
							if (!FMath::SegmentIntersection2D(P0, P1, Q0, Q1, Hit))
							{
								continue;
							}
							// An underground line meets a road at the ground only where it has come up onto it.
							const double Share = FVector2D::Distance(FVector2D(P0), FVector2D(Hit)) / FMath::Max(FVector2D::Distance(FVector2D(P0), FVector2D(P1)), UE_DOUBLE_SMALL_NUMBER);
							if (Line.Layer < 0 && GroundAt(FVector2D(Hit)) - FMath::Lerp(Points[A].Z, Points[A + 1].Z, Share) > LeastCutDepth)
							{
								continue;
							}
							const FVector2D LineWay = FVector2D(P1 - P0).GetSafeNormal();
							const FVector2D RoadWay = FVector2D(Q1 - Q0).GetSafeNormal();
							const double Sine = FMath::Max(FMath::Abs(FVector2D::CrossProduct(LineWay, RoadWay)), LeastSine);
							const double Half = (Edge.Width * 0.5 + FMath::Max(Edge.Sidewalk, 0.0)) / Sine;
							const double RoadShare = FVector2D::Distance(FVector2D(Q0), FVector2D(Hit)) / FMath::Max(FVector2D::Distance(FVector2D(Q0), FVector2D(Q1)), UE_DOUBLE_SMALL_NUMBER);
							FDreamCityLevelCrossing& Crossing = Out.AddDefaulted_GetRef();
							Crossing.Line = Index;
							Crossing.Along = static_cast<float>(Starts[A] + FVector2D::Distance(FVector2D(P0), FVector2D(Hit)));
							Crossing.From = static_cast<float>(Crossing.Along - Half);
							Crossing.To = static_cast<float>(Crossing.Along + Half);
							Crossing.Road = Edge.Id;
							Crossing.Point = FVector(Hit.X, Hit.Y, FMath::Lerp(Edge.Points[B].Z, Edge.Points[B + 1].Z, RoadShare));
						}
					}
				}
				Algo::Sort(MakeArrayView(Out.GetData() + First, Out.Num() - First), [](const FDreamCityLevelCrossing& A, const FDreamCityLevelCrossing& B)
				{
					return A.Along != B.Along ? A.Along < B.Along : A.Road < B.Road;
				});
			}
			return Out;
		}

		FVector OffsetAt(const FDreamCityRail& Line, double Along, const double Across, FVector* OutDirection)
		{
			using namespace DreamCityTransitPrivate;
			const TArray<FVector> Points = Walked(Line);
			if (Points.Num() < 2)
			{
				return PointAt(Line, Along, OutDirection);
			}
			double T = 0.0;
			const int32 Segment = SegmentAt(Points, Line.bLoop, Along, T);
			const int32 Last = Points.Num() - 1;
			const auto RightOfStretch = [&Points](const int32 From) { return RightOf(Points[From + 1] - Points[From]); };
			// At each bend the side is out along its bisector, as far as keeps it Across from both stretches; a loop bends at its
			// start too.
			const auto SideAt = [&](const int32 Point)
			{
				int32 Before = Point - 1;
				int32 After = Point;
				if (Point == 0 || Point == Last)
				{
					if (!Line.bLoop)
					{
						return RightOfStretch(Point == 0 ? 0 : Last - 1);
					}
					Before = Last - 1;
					After = 0;
				}
				const FVector In = RightOfStretch(Before);
				const FVector Out = RightOfStretch(After);
				const FVector Bisector = (In + Out).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, Out);
				return Bisector / FMath::Max(FVector::DotProduct(Bisector, Out), 0.5);
			};
			if (OutDirection)
			{
				*OutDirection = (Points[Segment + 1] - Points[Segment]).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			}
			return FMath::Lerp(Points[Segment] + SideAt(Segment) * Across, Points[Segment + 1] + SideAt(Segment + 1) * Across, T);
		}

		double TrackOffset(const FDreamCityRail& Line, const int32 Track)
		{
			return Line.Tracks < 2 ? 0.0 : (Track == 0 ? 0.5 : -0.5) * Line.Spacing;
		}

		int32 ForwardTrack(const FDreamCityTransit& Transit, const FDreamCityRail& Line)
		{
			return Line.Tracks < 2 || Transit.bKeepRight ? 0 : 1;
		}

		void PlatformReach(const FDreamCityRail& Line, double& OutInner, double& OutOuter)
		{
			OutInner = FMath::Abs(TrackOffset(Line, 0)) + PlatformEdge;
			OutOuter = FMath::Max(Line.Width * 0.5 + Line.PlatformWidth, OutInner + Line.PlatformWidth);
		}

		FDreamCityId StationId(const FDreamCityId& City, const FName Name)
		{
			return FDreamCityIdBuilder(EDreamCityIdKind::Station, City).Text(Name.ToString()).Build();
		}

		bool PlaceStation(const FDreamCityTransit& Transit, FDreamCityStation& Station, const double Along)
		{
			if (!Transit.Lines.IsValidIndex(Station.Line))
			{
				return false;
			}
			const FDreamCityRail& Line = Transit.Lines[Station.Line];
			const double Length = LengthOf(Line);
			double At = Along;
			if (Line.bLoop)
			{
				At = Length > 0.0 ? FMath::Fmod(FMath::Fmod(At, Length) + Length, Length) : 0.0;
			}
			else
			{
				// Its platforms on the line: half a platform in from either end, or at the middle of a line shorter than one.
				const double Half = Line.Platform * 0.5;
				At = Length < Line.Platform ? Length * 0.5 : FMath::Clamp(At, Half, Length - Half);
			}
			Station.Along = float(At);
			return FMath::Abs(At - Along) < 1.0;
		}

		TArray<TArray<FVector>> OpenStretches(const FDreamCityRail& Line, const TFunctionRef<double(const FVector2D&)> GroundAt, const EOpen Which)
		{
			TArray<TArray<FVector>> Out;
			if (Line.Layer > 0 || Line.Points.Num() < 2)
			{
				return Out;
			}
			const TArray<FVector> Points = DreamCityTransitPrivate::Walked(Line);
			if (Line.Layer == 0)
			{
				if (EnumHasAnyFlags(Which, EOpen::Ground))
				{
					Out.Add(Points);
				}
				return Out;
			}
			// Its rows, and whether each is covered over.
			TArray<FVector> Rows;
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(Points[Index], Points[Index + 1]) / SunkenRowStep));
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					Rows.Add(FMath::Lerp(Points[Index], Points[Index + 1], double(Step) / Steps));
				}
			}
			Rows.Add(Points.Last());
			// Each stretch from a row to the next: roofed over where it is covered at both ends, in a cutting where it is below the
			// ground at either, else on the ground.
			TArray<double> Depth;
			for (const FVector& Row : Rows)
			{
				Depth.Add(GroundAt(FVector2D(Row)) - Row.Z);
			}
			const auto KindOf = [&Depth](const int32 Row)
			{
				if (Depth[Row] >= TunnelHeadroom + TunnelRoof && Depth[Row + 1] >= TunnelHeadroom + TunnelRoof)
				{
					return EOpen(0);
				}
				return Depth[Row] > LeastCutDepth || Depth[Row + 1] > LeastCutDepth ? EOpen::Cutting : EOpen::Ground;
			};
			// Each run of stretches of a kind asked for.
			for (int32 Row = 0; Row + 1 < Rows.Num();)
			{
				const EOpen Kind = KindOf(Row);
				if (!EnumHasAnyFlags(Which, Kind))
				{
					++Row;
					continue;
				}
				TArray<FVector>& Stretch = Out.AddDefaulted_GetRef();
				Stretch.Add(Rows[Row]);
				while (Row + 1 < Rows.Num() && EnumHasAnyFlags(Which, KindOf(Row)))
				{
					Stretch.Add(Rows[++Row]);
				}
			}
			return Out;
		}

		TArray<TPair<int32, TArray<FVector>>> OpenPlatforms(const FDreamCityTransit& Transit, const TFunctionRef<double(const FVector2D&)> GroundAt)
		{
			TArray<TPair<int32, TArray<FVector>>> Out;
			for (const FDreamCityStation& Station : Transit.Stations)
			{
				if (!Transit.Lines.IsValidIndex(Station.Line))
				{
					continue;
				}
				const FDreamCityRail& Line = Transit.Lines[Station.Line];
				const FVector Middle = PointAt(Line, Station.Along);
				if (Line.Layer > 0 || (Line.Layer < 0 && GroundAt(FVector2D(Middle)) - Middle.Z >= TunnelHeadroom + TunnelRoof))
				{
					continue;
				}
				TPair<int32, TArray<FVector>>& Platform = Out.Emplace_GetRef(Station.Line, TArray<FVector>());
				const double From = Station.Along - Line.Platform * 0.5;
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Line.Platform / SunkenRowStep));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					Platform.Value.Add(PointAt(Line, From + Line.Platform * Step / Steps));
				}
			}
			return Out;
		}

		TArray<FDreamCityDiagnostic> CrossingsAtStations(const FDreamCityTransit& Transit)
		{
			TArray<FDreamCityDiagnostic> Out;
			for (const FDreamCityLevelCrossing& Crossing : Transit.Crossings)
			{
				for (const FDreamCityStation& Station : Transit.Stations)
				{
					if (Station.Line != Crossing.Line || !Transit.Lines.IsValidIndex(Station.Line))
					{
						continue;
					}
					const FDreamCityRail& Line = Transit.Lines[Station.Line];
					if (Crossing.To > Station.Along - Line.Platform * 0.5 && Crossing.From < Station.Along + Line.Platform * 0.5)
					{
						Out.Add(DreamCityTransitPrivate::Warning(TEXT("DCT5705"), FString::Printf(TEXT("a road crosses station %s's platforms on the ground, %.0f m along line %s: move the station or the road"),
							*Station.Name.ToString(), Crossing.Along / 100.0, *Line.Name.ToString()), { Station.Id, Crossing.Road }));
					}
				}
			}
			return Out;
		}

		TArray<FDreamCityOverhead> OverheadOf(const FDreamCityTransit& Transit, const TFunctionRef<double(const FVector2D&)> GroundAt)
		{
			TArray<FDreamCityOverhead> Out;
			for (const FDreamCityRail& Line : Transit.Lines)
			{
				if (Line.Points.Num() < 2)
				{
					continue;
				}
				if (Line.Layer < 0)
				{
					for (TArray<FVector>& Stretch : OpenStretches(Line, GroundAt))
					{
						FDreamCityOverhead& Over = Out.AddDefaulted_GetRef();
						Over.Line = MoveTemp(Stretch);
						Over.HalfWidth = CorridorHalfWidth(Line);
						Over.Margin = CorridorMargin;
					}
					continue;
				}
				FDreamCityOverhead& Over = Out.AddDefaulted_GetRef();
				Over.Line = Line.Points;
				Over.bClosed = Line.bLoop;
				// The platforms reach out from the deck at the stations: the deck and both platforms along all of it; on the ground,
				// out to its walls.
				Over.HalfWidth = Line.Layer == 0 ? CorridorHalfWidth(Line) : Line.Width * 0.5 + Line.PlatformWidth;
				Over.Margin = Line.Layer == 0 ? CorridorMargin : MarginOf(Line);
				Over.bThrough = Line.bThrough && Line.Layer > 0;
			}
			return Out;
		}
	}

	FDreamCityTransitResult BuildTransit(const FDreamCityDefinition& Definition, const FDreamCityId& City)
	{
		using namespace DreamCityTransitPrivate;
		FDreamCityTransitResult Out;
		FDreamCityTransit& Transit = Out.Transit;
		Transit.bKeepRight = Definition.bKeepRight;
		for (const FDreamCityRailLine& Drawn : Definition.Rails)
		{
			const FDreamCityRailClass* Found = Definition.RailClasses.FindByPredicate([&Drawn](const FDreamCityRailClass& Class) { return Class.Name == Drawn.Class; });
			const FDreamCityRailClass Class = Found ? *Found : FDreamCityRailClass();
			FDreamCityRail& Line = Transit.Lines.AddDefaulted_GetRef();
			Line.Id = FDreamCityIdBuilder(EDreamCityIdKind::Rail, City).Guid(Drawn.Source).Build();
			Line.Name = Drawn.Name;
			Line.Class = Drawn.Class;
			for (const FVector& Point : Drawn.Points)
			{
				if (Line.Points.IsEmpty() || FVector::Dist(Line.Points.Last(), Point) >= SamePoint)
				{
					Line.Points.Add(Point);
				}
			}
			Line.bLoop = Drawn.bClosed && Line.Points.Num() > 2;
			if (Line.bLoop && FVector::Dist(Line.Points[0], Line.Points.Last()) < SamePoint)
			{
				Line.Points.Pop();
			}
			Line.Layer = Drawn.Layer;
			Line.Tracks = Class.Tracks;
			Line.Spacing = float(Class.Spacing);
			Line.Gauge = float(Class.Gauge);
			Line.Width = float(Class.Width);
			Line.PierSpacing = float(Class.PierSpacing);
			Line.Platform = float(Class.Platform);
			Line.PlatformWidth = float(Class.PlatformWidth);
			Line.Speed = float(Class.Speed);
			Line.bThrough = Class.bThrough;
			// The ground kept open beside a raised line: room for its piers, and for a station's stair and the escalator beside it
			// to come down through, with as much again as the stair keeps off the platform.
			Line.Margin = float(RailMargin);
			const FDreamCityRoadClass* Stair = Definition.Classes.FindByPredicate([&Class](const FDreamCityRoadClass& Each) { return Each.Name == Class.Stairs; });
			const FDreamCityRoadClass* Escalator = Definition.Classes.FindByPredicate([&Class](const FDreamCityRoadClass& Each) { return Each.Name == Class.Escalator; });
			if (Line.Layer > 0 && Stair)
			{
				const double Escalators = Escalator && !Class.Escalator.IsNone() ? EscalatorGap + Escalator->Width : 0.0;
				const double Lifts = Class.bLift ? LiftGap + Stair->Width : 0.0;
				Line.Margin = float(FMath::Max(RailMargin, 2.0 * StationStairGap + Stair->Width + Escalators + Lifts));
			}
			const double Length = Transit::LengthOf(Line);
			if (Length < Line.Platform)
			{
				Out.Diagnostics.Add(Warning(TEXT("DCT5704"), FString::Printf(TEXT("rail line %s is %.0f m long, shorter than a platform of class %s: its stations stand at its middle"),
					*Line.Name.ToString(), Length / 100.0, *Line.Class.ToString()), { Line.Id }));
			}
		}

		for (const FDreamCityStationDefinition& Drawn : Definition.Stations)
		{
			const int32 LineIndex = Transit.Lines.IndexOfByPredicate([&Drawn](const FDreamCityRail& Line) { return Line.Name == Drawn.Line; });
			if (LineIndex == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityRail& Line = Transit.Lines[LineIndex];
			FDreamCityStation& Station = Transit.Stations.AddDefaulted_GetRef();
			Station.Id = Transit::StationId(City, Drawn.Name);
			Station.Name = Drawn.Name;
			Station.Title = Drawn.Title.IsEmpty() ? Drawn.Name.ToString() : Drawn.Title;
			Station.Line = LineIndex;
			const double Length = Transit::LengthOf(Line);
			double Asked = 0.0;
			if (Drawn.bNear)
			{
				Asked = Transit::AlongNearest(Line, Drawn.Near);
				const double Off = FVector2D::Distance(FVector2D(Transit::PointAt(Line, Asked)), Drawn.Near);
				if (Off > FarFromLine)
				{
					Out.Diagnostics.Add(Warning(TEXT("DCT5703"), FString::Printf(TEXT("station %s is asked for %.0f m from its line %s: it stands on the line where it comes nearest"),
						*Drawn.Name.ToString(), Off / 100.0, *Line.Name.ToString()), { Station.Id, Line.Id }));
				}
			}
			else
			{
				Asked = Drawn.Share >= 0.0 ? Drawn.Share * Length : FMath::Max(Drawn.Along, 0.0);
			}
			if (!Transit::PlaceStation(Transit, Station, Asked) && !Line.bLoop && Length >= Line.Platform)
			{
				Out.Diagnostics.Add(Warning(TEXT("DCT5701"), FString::Printf(TEXT("station %s's platforms would run off the end of line %s: it stands %.0f m along it instead of %.0f m"),
					*Drawn.Name.ToString(), *Line.Name.ToString(), Station.Along / 100.0, Asked / 100.0), { Station.Id, Line.Id }));
			}
		}

		// No two stations' platforms on a line meet.
		for (int32 LineIndex = 0; LineIndex < Transit.Lines.Num(); ++LineIndex)
		{
			const FDreamCityRail& Line = Transit.Lines[LineIndex];
			const double Length = Transit::LengthOf(Line);
			TArray<int32> On;
			for (int32 Index = 0; Index < Transit.Stations.Num(); ++Index)
			{
				if (Transit.Stations[Index].Line == LineIndex)
				{
					On.Add(Index);
				}
			}
			On.Sort([&Transit](const int32 A, const int32 B) { return Transit.Stations[A].Along != Transit.Stations[B].Along ? Transit.Stations[A].Along < Transit.Stations[B].Along : A < B; });
			for (int32 Index = 0; Index + 1 < On.Num() + (Line.bLoop && On.Num() > 1 ? 1 : 0); ++Index)
			{
				const FDreamCityStation& A = Transit.Stations[On[Index]];
				const FDreamCityStation& B = Transit.Stations[On[(Index + 1) % On.Num()]];
				double Apart = B.Along - A.Along;
				if (Apart < 0.0)
				{
					Apart += Length;
				}
				if (Apart < Line.Platform)
				{
					Out.Diagnostics.Add(Warning(TEXT("DCT5702"), FString::Printf(TEXT("stations %s and %s on line %s stand %.0f m apart, and their platforms are %.0f m long: they meet"),
						*A.Name.ToString(), *B.Name.ToString(), *Line.Name.ToString(), Apart / 100.0, Line.Platform / 100.0), { A.Id, B.Id }));
				}
			}
		}
		return Out;
	}
}
