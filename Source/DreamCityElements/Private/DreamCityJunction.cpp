// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityJunction.h"

namespace DreamCityJunctionPrivate
{
	struct FLeg
	{
		int32 Input = INDEX_NONE;
		FVector2D D = FVector2D::ZeroVector;
		FVector2D N = FVector2D::ZeroVector; // right normal: (-D.Y, D.X), +Y for a road along +X
		double Angle = 0;
		double Hl = 0;
		double Hr = 0;
		double Wl = 0; // sidewalks
		double Wr = 0;
		double Available = 0;
		double Radius = 0;
		double Crossing = 0;
		double NeedLeft = 0;  // what the corner on the road's left asks of its cut
		double NeedRight = 0; // what the corner on its right asks
		double Setback = 0;
	};

	enum class ECorner : uint8
	{
		Convex,   // the kerbs converge: a fillet
		Straight, // the kerb carries straight on
		Reflex,   // the outside of a bend: wrap round the node
	};

	/** Where the right side of one road meets the left side of the next, at given distances from the centrelines. */
	struct FCorner
	{
		ECorner Kind = ECorner::Straight;
		double Theta = 0;
		double OffsetI = 0;                  // the first road's centreline to this line
		double OffsetJ = 0;                  // and the next road's
		FVector2D K = FVector2D::ZeroVector; // where the two lines meet
		double AlongI = 0;                   // K's distance along the road on the corner's right
		double AlongJ = 0;                   // and along the road on its left
		double Radius = 0;
		double Tau = 0;                      // tangent length from K to each end of the fillet
		FVector2D Ti = FVector2D::ZeroVector;
		FVector2D Tj = FVector2D::ZeroVector;
		FVector2D ArcCenter = FVector2D::ZeroVector;
	};

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	double AngleOf(const FVector2D& V)
	{
		double Angle = FMath::Atan2(V.Y, V.X);
		if (Angle < 0)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return Angle;
	}

	void AppendPoint(TArray<FVector2D>& Points, const FVector2D& Point)
	{
		if (Points.IsEmpty() || !Points.Last().Equals(Point, 1e-6))
		{
			Points.Add(Point);
		}
	}

	/** Ends a corner's line exactly on the next road's cut, so lines and cuts share their vertices bit for bit;
	 *  a last point within tolerance of it gives way to it, the first point never does. */
	void EndAt(TArray<FVector2D>& Line, const FVector2D& Point)
	{
		if (Line.Num() > 1 && Line.Last().Equals(Point, 1e-6))
		{
			Line.Last() = Point;
		}
		else
		{
			Line.Add(Point);
		}
	}

	/** The points strictly between the ends of an arc, a quarter turn in PerQuarter steps; the radius moves linearly from one
	 *  end to the other. They stand at bearings fixed for every arc -- multiples of the step -- not counted out from where this
	 *  one begins: an arc a hair longer gains or loses a point by its end and keeps the rest where they were, where steps
	 *  counted out from its start would each move along it, and every edge cut from it with them. None stands within a
	 *  hundredth of a step of an end. */
	void AppendArc(TArray<FVector2D>& Points, const FVector2D& Center, const double RadiusFrom, const double RadiusTo,
		const double AngleFrom, const double Sweep, const int32 PerQuarter)
	{
		if (FMath::Abs(Sweep) <= UE_DOUBLE_SMALL_NUMBER)
		{
			return;
		}
		const double Step = UE_DOUBLE_HALF_PI / FMath::Max(PerQuarter, 1);
		const double Clear = Step * 0.01;
		const double Low = FMath::Min(AngleFrom, AngleFrom + Sweep);
		const double High = FMath::Max(AngleFrom, AngleFrom + Sweep);
		const int64 First = FMath::FloorToInt64((Low + Clear) / Step) + 1;
		const int64 Last = FMath::CeilToInt64((High - Clear) / Step) - 1;
		for (int64 Index = 0; Index <= Last - First; ++Index)
		{
			// In the order the arc runs.
			const double Angle = static_cast<double>(Sweep > 0 ? First + Index : Last - Index) * Step;
			const double T = (Angle - AngleFrom) / Sweep;
			if (T <= 0.0 || T >= 1.0)
			{
				continue;
			}
			AppendPoint(Points, Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * FMath::Lerp(RadiusFrom, RadiusTo, T));
		}
	}

	double SignedArea(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			Sum += Cross(Polygon[Index], Polygon[(Index + 1) % Polygon.Num()]);
		}
		return Sum * 0.5;
	}

	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double D1 = Cross(B - A, C - A);
		const double D2 = Cross(B - A, D - A);
		const double D3 = Cross(D - C, A - C);
		const double D4 = Cross(D - C, B - C);
		return ((D1 > 1e-9 && D2 < -1e-9) || (D1 < -1e-9 && D2 > 1e-9)) && ((D3 > 1e-9 && D4 < -1e-9) || (D3 < -1e-9 && D4 > 1e-9));
	}

	bool IsSelfIntersecting(const TArray<FVector2D>& Polygon)
	{
		const int32 Num = Polygon.Num();
		for (int32 First = 0; First < Num; ++First)
		{
			for (int32 Second = First + 2; Second < Num; ++Second)
			{
				if (First == 0 && Second == Num - 1)
				{
					continue; // neighbours across the closing edge
				}
				if (SegmentsCross(Polygon[First], Polygon[(First + 1) % Num], Polygon[Second], Polygon[(Second + 1) % Num]))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** The corner between a road and the next one counter-clockwise, for lines OffsetI right of the first road's
	 *  centreline and OffsetJ left of the next one's, rounded at Radius. */
	FCorner MakeCorner(const FVector2D& Center, const FLeg& I, const FLeg& J, const double OffsetI, const double OffsetJ, const double Radius,
		const double StraightTolerance)
	{
		FCorner Corner;
		Corner.OffsetI = OffsetI;
		Corner.OffsetJ = OffsetJ;
		Corner.Theta = J.Angle - I.Angle;
		if (Corner.Theta <= 0)
		{
			Corner.Theta += UE_DOUBLE_TWO_PI;
		}
		if (FMath::Abs(Corner.Theta - UE_DOUBLE_PI) <= StraightTolerance)
		{
			Corner.Kind = ECorner::Straight;
			return Corner;
		}
		if (Corner.Theta > UE_DOUBLE_PI)
		{
			Corner.Kind = ECorner::Reflex;
			return Corner;
		}

		Corner.Kind = ECorner::Convex;
		// Each line passes abreast of the node at its offset; solve Pi + a Di = Pj + b Dj.
		const FVector2D Pi = Center + I.N * OffsetI;
		const FVector2D Pj = Center - J.N * OffsetJ;
		const FVector2D W = Pj - Pi;
		const double Denominator = Cross(I.D, J.D);
		Corner.AlongI = Cross(W, J.D) / Denominator;
		Corner.AlongJ = Cross(W, I.D) / Denominator;
		Corner.K = Pi + I.D * Corner.AlongI;
		Corner.Radius = FMath::Max(Radius, 0.0);
		Corner.Tau = Corner.Radius / FMath::Tan(Corner.Theta * 0.5);
		Corner.Ti = Corner.K + I.D * Corner.Tau;
		Corner.Tj = Corner.K + J.D * Corner.Tau;
		Corner.ArcCenter = Corner.K + (I.D + J.D).GetSafeNormal() * (Corner.Radius / FMath::Sin(Corner.Theta * 0.5));
		return Corner;
	}

	/** How a convex corner's line turned. */
	enum class ETurn : uint8
	{
		Fillet,
		Sharp,
		Across,
		None,
	};

	/** The points of a corner's line strictly between the two roads' cuts. bSharpAnyway turns a corner whose lines meet
	 *  beyond the cuts at their meeting point rather than straight across: a street line must not cut inside a kerb
	 *  that does turn there. */
	ETurn AppendCorner(TArray<FVector2D>& Line, const FCorner& Corner, const FVector2D& Center, const FLeg& I, const FLeg& J, const int32 PerQuarter,
		const bool bSharpAnyway = false)
	{
		switch (Corner.Kind)
		{
		case ECorner::Convex:
			if (Corner.Radius > 0 && I.Setback >= Corner.AlongI + Corner.Tau - 1e-6 && J.Setback >= Corner.AlongJ + Corner.Tau - 1e-6)
			{
				// Back along the first road to the fillet, round it the short way, out along the next road.
				AppendPoint(Line, Corner.Ti);
				const double From = AngleOf(Corner.Ti - Corner.ArcCenter);
				double Sweep = AngleOf(Corner.Tj - Corner.ArcCenter) - From;
				if (Sweep > UE_DOUBLE_PI)
				{
					Sweep -= UE_DOUBLE_TWO_PI;
				}
				else if (Sweep < -UE_DOUBLE_PI)
				{
					Sweep += UE_DOUBLE_TWO_PI;
				}
				AppendArc(Line, Corner.ArcCenter, Corner.Radius, Corner.Radius, From, Sweep, PerQuarter);
				AppendPoint(Line, Corner.Tj);
				return ETurn::Fillet;
			}
			if (bSharpAnyway || (Corner.AlongI <= I.Setback && Corner.AlongJ <= J.Setback))
			{
				// No room for the fillet, or none asked for: the lines meet at their sharp corner.
				AppendPoint(Line, Corner.K);
				return ETurn::Sharp;
			}
			// Otherwise the cuts stop before the lines even meet, and the corner closes straight from cut to cut.
			return ETurn::Across;

		case ECorner::Reflex:
			// Back along the first road to abreast of the node, round the node, out along the next road.
			AppendPoint(Line, Center + I.N * Corner.OffsetI);
			AppendArc(Line, Center, Corner.OffsetI, Corner.OffsetJ, AngleOf(I.N), Corner.Theta - UE_DOUBLE_PI, PerQuarter);
			AppendPoint(Line, Center - J.N * Corner.OffsetJ);
			return ETurn::None;

		case ECorner::Straight:
			return ETurn::None;
		}
		return ETurn::None;
	}

	/** A road's surface turns at a bend by the mitre of the stretches either side, its rows no sharper than this
	 *  (FDreamCityRoadSurfaceInput::MiterLimit): a ring's cut lies as its surface's row does. */
	constexpr double RingMitreLimit = 4.0;

	/** The kerbs of a ring are drawn with a point at least every this along them, cm. */
	constexpr double RingArcStep = 100.0;

	/** A leg round a roundabout's ring: its centreline from the node, as the road's surface takes it -- a point a hair from
	 *  the last dropped -- and how far along each point lies. */
	struct FRingLine
	{
		TArray<FVector2D> Points;
		TArray<double> Stations;

		explicit FRingLine(const TArray<FVector2D>& Line)
		{
			for (const FVector2D& Point : Line)
			{
				if (Points.IsEmpty() || !Points.Last().Equals(Point, UE_KINDA_SMALL_NUMBER))
				{
					Stations.Add(Points.IsEmpty() ? 0.0 : Stations.Last() + (Point - Points.Last()).Size());
					Points.Add(Point);
				}
			}
		}

		FVector2D NormalOf(const int32 Segment) const
		{
			const FVector2D Direction = (Points[Segment + 1] - Points[Segment]).GetSafeNormal();
			return FVector2D(-Direction.Y, Direction.X);
		}

		/** One centimetre right of the line at a point between two of its stretches, as the road's surface lies there. */
		FVector2D MitreAt(const int32 Vertex) const
		{
			const FVector2D Before = NormalOf(Vertex - 1);
			const FVector2D Mitre = (Before + NormalOf(Vertex)).GetSafeNormal();
			return Mitre.IsNearlyZero() ? NormalOf(Vertex) : Mitre / FMath::Max(FVector2D::DotProduct(Mitre, Before), 1.0 / RingMitreLimit);
		}
	};

	/** The fillet of Radius between the circle round Middle of radius Around, outside it, and the line Offset to one side of
	 *  a straight road leaving Center along D (Side 1 right, -1 left), outside the road: its centre, how far along the road it
	 *  touches the line, and where it touches the circle. False where the line never reaches the circle that way. */
	bool CircleFillet(const FVector2D& Middle, const double Around, const FVector2D& Center, const FLeg& Leg, const double Side, const double Offset,
		const double Radius, FVector2D& OutCentre, double& OutAlong, FVector2D& OutOnCircle)
	{
		const FVector2D From = Center + Leg.N * (Side * (Offset + Radius)) - Middle;
		const double Half = FVector2D::DotProduct(From, Leg.D);
		const double Discriminant = Half * Half - From.SizeSquared() + FMath::Square(Around + Radius);
		if (Discriminant < 0.0)
		{
			return false;
		}
		OutAlong = -Half + FMath::Sqrt(Discriminant);
		OutCentre = Middle + From + Leg.D * OutAlong;
		OutOnCircle = Middle + (OutCentre - Middle).GetSafeNormal() * Around;
		return true;
	}

	/** The short way round from one angle to another, radians. */
	double ShortSweep(const double From, const double To)
	{
		double Sweep = To - From;
		while (Sweep > UE_DOUBLE_PI)
		{
			Sweep -= UE_DOUBLE_TWO_PI;
		}
		while (Sweep <= -UE_DOUBLE_PI)
		{
			Sweep += UE_DOUBLE_TWO_PI;
		}
		return Sweep;
	}

	/** Round a circle about Middle from one point to another the short way, the radius moving from the one's to the other's:
	 *  the points strictly between, at least every RingArcStep. */
	void AppendRound(TArray<FVector2D>& Points, const FVector2D& Middle, const FVector2D& From, const FVector2D& To)
	{
		const double RadiusFrom = FVector2D::Distance(From, Middle);
		const double RadiusTo = FVector2D::Distance(To, Middle);
		const double AngleFrom = AngleOf(From - Middle);
		const double Sweep = ShortSweep(AngleFrom, AngleOf(To - Middle));
		const double Quarter = UE_DOUBLE_HALF_PI * FMath::Max(RadiusFrom, RadiusTo);
		AppendArc(Points, Middle, RadiusFrom, RadiusTo, AngleFrom, Sweep, FMath::Max(1, FMath::CeilToInt32(Quarter / RingArcStep)));
	}

	/**
	 * A junction a roundabout's ring runs through: two of its legs round the ring, every other one coming in from outside.
	 * The island's side runs round the circle from the one ring leg's cut to the other's; each road coming in meets the
	 * ring's outer kerb round a fillet, and the ring's outer kerb runs round the circle from there to the ring leg's cut;
	 * two roads coming in side by side meet as at any junction. A ring leg is cut at the first of its points past where
	 * its fillet leaves the circle, square to it as the ring's surface lies there. False, and nothing done, where the node
	 * is not one of those or a road coming in never reaches the circle.
	 */
	bool ShapeRing(const FDreamCityJunctionInput& Input, TArray<FLeg>& Legs, FDreamCityJunction& Out)
	{
		const int32 NumLegs = Legs.Num();
		const auto IsRing = [&Input, &Legs](const int32 K) { return Input.Legs[Legs[K].Input].Ring.Num() >= 3; };
		TArray<int32> Rings;
		for (int32 K = 0; K < NumLegs; ++K)
		{
			if (IsRing(K))
			{
				Rings.Add(K);
			}
		}
		if (Rings.Num() != 2 || NumLegs < 3)
		{
			return false;
		}
		const FVector2D Middle = Input.Legs[Legs[Rings[0]].Input].RingCenter;
		const FVector2D& Center = Input.Center;
		if (FVector2D::Distance(Center, Middle) <= 1.0)
		{
			return false;
		}
		// The island's corner: from one ring leg on to the other, counter-clockwise, toward the circle's middle.
		int32 Island = INDEX_NONE;
		for (const int32 K : Rings)
		{
			const int32 Next = (K + 1) % NumLegs;
			double Sweep = Legs[Next].Angle - Legs[K].Angle;
			Sweep += Sweep <= 0 ? UE_DOUBLE_TWO_PI : 0.0;
			double Inward = AngleOf(Middle - Center) - Legs[K].Angle;
			Inward += Inward < 0 ? UE_DOUBLE_TWO_PI : 0.0;
			if (IsRing(Next) && Inward < Sweep)
			{
				Island = K;
			}
		}
		if (Island == INDEX_NONE)
		{
			return false;
		}
		const double Radius = FVector2D::Distance(Center, Middle);
		// Each ring leg's line, and its outer kerb's and street line's radii round the circle: the side away from the island.
		TMap<int32, FRingLine> Lines;
		TMap<int32, double> OuterKerb;
		TMap<int32, double> OuterStreet;
		for (const int32 K : Rings)
		{
			const FLeg& Leg = Legs[K];
			Lines.Add(K, FRingLine(Input.Legs[Leg.Input].Ring));
			const bool bIslandRight = FVector2D::DotProduct(Leg.N, Middle - Center) > 0.0;
			OuterKerb.Add(K, Radius + (bIslandRight ? Leg.Hl : Leg.Hr));
			OuterStreet.Add(K, Radius + (bIslandRight ? Leg.Hl + Leg.Wl : Leg.Hr + Leg.Wr));
		}
		// How far round a ring leg a point on its circle lies from the node, along its centreline.
		const auto RoundTo = [&Center, &Middle, Radius, &Legs](const int32 K, const FVector2D& Point)
		{
			const FVector2D From = Center - Middle;
			const FVector2D To = Point - Middle;
			const double Way = FVector2D::CrossProduct(From, Legs[K].D) >= 0.0 ? 1.0 : -1.0;
			return Way * FMath::Atan2(FVector2D::CrossProduct(From, To), FVector2D::DotProduct(From, To)) * Radius;
		};

		// Each corner: where its kerb leaves each road, and what it asks of their cuts.
		struct FRingCorner
		{
			bool bIsland = false;
			bool bPlain = false;
			FCorner Plain;
			FCorner PlainStreet;
			// Round a ring leg and a road coming in: the fillet's centre, where it touches the road's kerb and the ring's, and
			// the street lines' corner, sharp or round.
			double Fillet = 0;
			FVector2D FilletCentre = FVector2D::ZeroVector;
			FVector2D OnRoad = FVector2D::ZeroVector;
			FVector2D OnRing = FVector2D::ZeroVector;
			double StreetFillet = 0;
			FVector2D StreetCentre = FVector2D::ZeroVector;
			FVector2D StreetOnRoad = FVector2D::ZeroVector;
			FVector2D StreetOnRing = FVector2D::ZeroVector;
		};
		TArray<FRingCorner> Corners;
		Corners.SetNum(NumLegs);
		for (int32 K = 0; K < NumLegs; ++K)
		{
			FLeg& I = Legs[K];
			FLeg& J = Legs[(K + 1) % NumLegs];
			FRingCorner& Corner = Corners[K];
			if (K == Island)
			{
				Corner.bIsland = true;
				continue;
			}
			const bool bRingI = IsRing(K);
			const bool bRingJ = IsRing((K + 1) % NumLegs);
			if (!bRingI && !bRingJ)
			{
				// Two roads coming in side by side, as at any junction.
				Corner.bPlain = true;
				Corner.Plain = MakeCorner(Center, I, J, I.Hr, J.Hl, FMath::Min(I.Radius, J.Radius), Input.StraightTolerance);
				Corner.PlainStreet = MakeCorner(Center, I, J, I.Hr + I.Wr, J.Hl + J.Wl, Input.StreetCornerRadius, Input.StraightTolerance);
				if (Corner.Plain.Kind == ECorner::Convex)
				{
					I.NeedRight = FMath::Max(Corner.Plain.AlongI + Corner.Plain.Tau, 0.0);
					J.NeedLeft = FMath::Max(Corner.Plain.AlongJ + Corner.Plain.Tau, 0.0);
				}
				continue;
			}
			if (bRingI && bRingJ)
			{
				return false;
			}
			// A ring leg and a road coming in: the road's kerb on that side, and the ring's outer kerb.
			const int32 RingK = bRingI ? K : (K + 1) % NumLegs;
			FLeg& Road = bRingI ? J : I;
			const double Side = bRingI ? -1.0 : 1.0;
			const double Kerb = bRingI ? Road.Hl : Road.Hr;
			const double Walk = bRingI ? Road.Wl : Road.Wr;
			const double RingWalk = OuterStreet[RingK] - OuterKerb[RingK];
			Corner.Fillet = FMath::Min(I.Radius, J.Radius);
			double Along = 0.0;
			if (!CircleFillet(Middle, OuterKerb[RingK], Center, Road, Side, Kerb, Corner.Fillet, Corner.FilletCentre, Along, Corner.OnRing))
			{
				return false;
			}
			Along = FMath::Max(Along, 0.0);
			Corner.OnRoad = Center + Road.D * Along + Road.N * (Side * Kerb);
			// The street lines meet square behind the kerb, unless the kerb's fillet bulges past that corner: then round it, a
			// sidewalk's width out.
			double StreetAlong = 0.0;
			FVector2D Unused;
			if (!CircleFillet(Middle, OuterStreet[RingK], Center, Road, Side, Kerb + Walk, 0.0, Unused, StreetAlong, Corner.StreetOnRing))
			{
				return false;
			}
			Corner.StreetOnRoad = Corner.StreetOnRing;
			if (Corner.Fillet > 0.0 && FVector2D::Distance(Corner.StreetOnRing, Corner.FilletCentre) <= Corner.Fillet)
			{
				Corner.StreetFillet = FMath::Max(Corner.Fillet - 0.5 * (Walk + RingWalk), 0.0);
				if (!CircleFillet(Middle, OuterStreet[RingK], Center, Road, Side, Kerb + Walk, Corner.StreetFillet, Corner.StreetCentre, StreetAlong, Corner.StreetOnRing))
				{
					return false;
				}
				Corner.StreetOnRoad = Center + Road.D * FMath::Max(StreetAlong, 0.0) + Road.N * (Side * (Kerb + Walk));
			}
			double& RoadNeed = bRingI ? Road.NeedLeft : Road.NeedRight;
			RoadNeed = FMath::Max(RoadNeed, Along);
			double& RingNeed = bRingI ? I.NeedRight : J.NeedLeft;
			RingNeed = FMath::Max(RingNeed, RoundTo(RingK, Corner.OnRing));
		}

		// The cuts. A road coming in is cut where its corners need, as at any junction; a ring leg at the first of its points
		// past what its corners need, where its surface's row lies square to the circle.
		for (int32 K = 0; K < NumLegs; ++K)
		{
			FLeg& Leg = Legs[K];
			FDreamCityJunctionCut& Cut = Out.Cuts[Leg.Input];
			const double Room = FMath::Max(Leg.Available - Leg.Crossing, 0.0);
			if (!IsRing(K))
			{
				const double Needed = FMath::Max(Leg.NeedLeft, Leg.NeedRight);
				Cut.bClamped = Needed > Room + UE_KINDA_SMALL_NUMBER;
				Leg.Setback = Cut.bClamped ? Room : Needed;
				Cut.Setback = Leg.Setback;
				Cut.Needed = Needed;
				const FVector2D At = Center + Leg.D * Leg.Setback;
				Cut.Left = At - Leg.N * Leg.Hl;
				Cut.Right = At + Leg.N * Leg.Hr;
				Cut.StreetLeft = At - Leg.N * (Leg.Hl + Leg.Wl);
				Cut.StreetRight = At + Leg.N * (Leg.Hr + Leg.Wr);
			}
			else
			{
				const FRingLine& Line = Lines[K];
				const double Need = FMath::Max(Leg.NeedLeft, Leg.NeedRight);
				int32 Vertex = INDEX_NONE;
				for (int32 Index = 1; Index + 1 < Line.Points.Num() && Vertex == INDEX_NONE; ++Index)
				{
					Vertex = Line.Stations[Index] >= Need - UE_KINDA_SMALL_NUMBER ? Index : INDEX_NONE;
				}
				const double Needed = Vertex != INDEX_NONE ? Line.Stations[Vertex] : Need;
				Cut.bClamped = Needed > Room + UE_KINDA_SMALL_NUMBER;
				if (Cut.bClamped)
				{
					Vertex = INDEX_NONE;
					for (int32 Index = 1; Index + 1 < Line.Points.Num() && Line.Stations[Index] <= Room; ++Index)
					{
						Vertex = Index;
					}
				}
				Cut.Needed = Needed;
				FVector2D At;
				FVector2D Across;
				if (Vertex != INDEX_NONE)
				{
					Leg.Setback = Line.Stations[Vertex];
					At = Line.Points[Vertex];
					Across = Line.MitreAt(Vertex);
				}
				else
				{
					// No point of its own short of the next junction: where its room ends, square to that stretch.
					Leg.Setback = FMath::Min(Need, Room);
					int32 Segment = 0;
					while (Segment + 2 < Line.Points.Num() && Line.Stations[Segment + 1] <= Leg.Setback)
					{
						++Segment;
					}
					const double Span = Line.Stations[Segment + 1] - Line.Stations[Segment];
					At = FMath::Lerp(Line.Points[Segment], Line.Points[Segment + 1], Span > 0.0 ? FMath::Clamp((Leg.Setback - Line.Stations[Segment]) / Span, 0.0, 1.0) : 0.0);
					Across = Line.NormalOf(Segment);
				}
				Cut.Setback = Leg.Setback;
				Cut.Left = At - Across * Leg.Hl;
				Cut.Right = At + Across * Leg.Hr;
				Cut.StreetLeft = At - Across * (Leg.Hl + Leg.Wl);
				Cut.StreetRight = At + Across * (Leg.Hr + Leg.Wr);
			}
			if (Cut.bClamped)
			{
				Out.Issues.Add({ EDreamCityJunctionIssue::Clamped, Leg.Input, FString::Printf(TEXT("Road %s needs %.0f cm of the junction but has %.0f cm before the next one."),
					*Input.Legs[Leg.Input].SubEdge.ToString(), Cut.Needed + Leg.Crossing, Leg.Available) });
			}
		}

		// The face, counter-clockwise: each road's cut from its left kerb to its right, then the corner to the next road.
		Out.Kerbs.SetNum(NumLegs);
		Out.StreetLines.SetNum(NumLegs);
		for (int32 K = 0; K < NumLegs; ++K)
		{
			const FLeg& I = Legs[K];
			const FLeg& J = Legs[(K + 1) % NumLegs];
			const FDreamCityJunctionCut& CutI = Out.Cuts[I.Input];
			const FDreamCityJunctionCut& CutJ = Out.Cuts[J.Input];
			const FRingCorner& Corner = Corners[K];
			AppendPoint(Out.Polygon, CutI.Left);
			AppendPoint(Out.Polygon, CutI.Right);

			TArray<FVector2D>& Kerb = Out.Kerbs[K];
			TArray<FVector2D>& StreetLine = Out.StreetLines[K];
			Kerb.Add(CutI.Right);
			StreetLine.Add(CutI.StreetRight);
			if (Corner.bIsland)
			{
				// Round the island from the one ring leg's cut to the other's.
				AppendRound(Kerb, Middle, CutI.Right, CutJ.Left);
				AppendRound(StreetLine, Middle, CutI.StreetRight, CutJ.StreetLeft);
			}
			else if (Corner.bPlain)
			{
				const ETurn Turn = AppendCorner(Kerb, Corner.Plain, Center, I, J, Input.ArcPointsPerQuarter);
				AppendCorner(StreetLine, Corner.PlainStreet, Center, I, J, Input.ArcPointsPerQuarter, Turn == ETurn::Fillet || Turn == ETurn::Sharp);
			}
			else
			{
				const bool bRingI = IsRing(K);
				// Along a line, round a fillet onto the other: from the ring's cut round its circle to the fillet, or from the
				// road's kerb to it, round it, and on the other way.
				const auto Turn = [&Middle, &Input](TArray<FVector2D>& Line, const FVector2D& From, const FVector2D& OnFrom, const double Fillet, const FVector2D& Centre,
					const FVector2D& OnTo, const bool bFromRing)
				{
					if (bFromRing)
					{
						AppendRound(Line, Middle, From, OnFrom);
					}
					AppendPoint(Line, OnFrom);
					if (Fillet > 0.0)
					{
						const double AngleFrom = AngleOf(OnFrom - Centre);
						AppendArc(Line, Centre, Fillet, Fillet, AngleFrom, ShortSweep(AngleFrom, AngleOf(OnTo - Centre)), Input.ArcPointsPerQuarter);
					}
					AppendPoint(Line, OnTo);
				};
				if (bRingI)
				{
					Turn(Kerb, CutI.Right, Corner.OnRing, Corner.Fillet, Corner.FilletCentre, Corner.OnRoad, true);
					Turn(StreetLine, CutI.StreetRight, Corner.StreetOnRing, Corner.StreetFillet, Corner.StreetCentre, Corner.StreetOnRoad, true);
				}
				else
				{
					Turn(Kerb, CutI.Right, Corner.OnRoad, Corner.Fillet, Corner.FilletCentre, Corner.OnRing, false);
					AppendRound(Kerb, Middle, Corner.OnRing, CutJ.Left);
					Turn(StreetLine, CutI.StreetRight, Corner.StreetOnRoad, Corner.StreetFillet, Corner.StreetCentre, Corner.StreetOnRing, false);
					AppendRound(StreetLine, Middle, Corner.StreetOnRing, CutJ.StreetLeft);
				}
			}
			EndAt(Kerb, CutJ.Left);
			EndAt(StreetLine, CutJ.StreetLeft);
			for (int32 Point = 1; Point < Kerb.Num() - 1; ++Point)
			{
				AppendPoint(Out.Polygon, Kerb[Point]);
			}
		}
		if (Out.Polygon.Num() > 1 && Out.Polygon.Last().Equals(Out.Polygon[0], 1e-6))
		{
			Out.Polygon.Pop();
		}
		if (Out.Polygon.Num() < 3 || SignedArea(Out.Polygon) <= 0 || IsSelfIntersecting(Out.Polygon))
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::SelfIntersecting, INDEX_NONE, FString::Printf(TEXT("The face of junction %s crosses itself: its roads are too wide for the room between them."),
				*Input.Node.ToString()) });
		}
		return true;
	}
}

FDreamCityJunction ShapeJunction(const FDreamCityJunctionInput& Input)
{
	using namespace DreamCityJunctionPrivate;

	FDreamCityJunction Out;
	Out.Node = Input.Node;
	Out.Cuts.SetNum(Input.Legs.Num());

	TArray<FLeg> Legs;
	for (int32 Index = 0; Index < Input.Legs.Num(); ++Index)
	{
		const FDreamCityJunctionLeg& In = Input.Legs[Index];
		FDreamCityJunctionCut& Cut = Out.Cuts[Index];
		Cut.SubEdge = In.SubEdge;
		Cut.Left = Input.Center;
		Cut.Right = Input.Center;
		Cut.StreetLeft = Input.Center;
		Cut.StreetRight = Input.Center;

		const FVector2D Direction = In.Direction.GetSafeNormal();
		if (Direction.IsNearlyZero())
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::DegenerateLeg, Index, FString::Printf(TEXT("Road %s leaves the junction in no direction; it is ignored."), *In.SubEdge.ToString()) });
			continue;
		}
		FLeg& Leg = Legs.AddDefaulted_GetRef();
		Leg.Input = Index;
		Leg.D = Direction;
		Leg.N = FVector2D(-Direction.Y, Direction.X);
		Leg.Angle = AngleOf(Direction);
		Leg.Hl = FMath::Max(In.LeftHalfWidth, 0.0);
		Leg.Hr = FMath::Max(In.RightHalfWidth, 0.0);
		Leg.Wl = FMath::Max(In.LeftSidewalk, 0.0);
		Leg.Wr = FMath::Max(In.RightSidewalk, 0.0);
		Leg.Available = FMath::Max(In.Available, 0.0);
		Leg.Radius = FMath::Max(In.CornerRadius, 0.0);
		Leg.Crossing = FMath::Max(In.CrossingDepth, 0.0);
	}

	// Counter-clockwise. Two roads leaving in exactly the same direction are ordered by identity, then by input
	// position, so the input's order never decides anything that identities can.
	Legs.Sort([&Input](const FLeg& A, const FLeg& B)
	{
		if (A.Angle != B.Angle)
		{
			return A.Angle < B.Angle;
		}
		const FDreamCityId& IdA = Input.Legs[A.Input].SubEdge;
		const FDreamCityId& IdB = Input.Legs[B.Input].SubEdge;
		if (IdA != IdB)
		{
			return IdA < IdB;
		}
		return A.Input < B.Input;
	});

	const auto SetCut = [&Input, &Out](const FLeg& Leg, const double Setback, const double Needed, const bool bClamped)
	{
		FDreamCityJunctionCut& Cut = Out.Cuts[Leg.Input];
		Cut.Setback = Setback;
		Cut.Needed = Needed;
		Cut.bClamped = bClamped;
		const FVector2D At = Input.Center + Leg.D * Setback;
		Cut.Left = At - Leg.N * Leg.Hl;
		Cut.Right = At + Leg.N * Leg.Hr;
		Cut.StreetLeft = At - Leg.N * (Leg.Hl + Leg.Wl);
		Cut.StreetRight = At + Leg.N * (Leg.Hr + Leg.Wr);
	};

	const int32 NumLegs = Legs.Num();
	if (NumLegs <= 1)
	{
		// A dead end: the road simply stops.
		for (const FLeg& Leg : Legs)
		{
			SetCut(Leg, 0, 0, false);
		}
		return Out;
	}

	// A roundabout's ring through the node.
	if (ShapeRing(Input, Legs, Out))
	{
		return Out;
	}

	// Ramps meeting a freeway they run along: two freeway legs carrying straight on, every other leg -- one or two -- at an
	// acute angle to one of them. The freeway is cut at the node, each ramp at its nose, and each paved by a taper outside
	// the freeway's kerb.
	if (NumLegs == 3 || NumLegs == 4)
	{
		TArray<int32> Through;
		for (int32 Index = 0; Index < NumLegs; ++Index)
		{
			if (Input.Legs[Legs[Index].Input].bControlled)
			{
				Through.Add(Index);
			}
		}
		struct FRamp
		{
			int32 Leg = INDEX_NONE;
			int32 Far = INDEX_NONE;
			double Nose = 0;
			FVector2D Taper[3];
			TArray<FVector2D> Paved;
		};
		TArray<FRamp> Ramps;
		bool bTaper = Through.Num() == 2 && FVector2D::DotProduct(Legs[Through[0]].D, Legs[Through[1]].D) <= -FMath::Cos(Input.StraightTolerance);
		for (int32 Index = 0; bTaper && Index < NumLegs; ++Index)
		{
			if (Through.Contains(Index))
			{
				continue;
			}
			const FLeg& R = Legs[Index];
			// The freeway leg it runs along, and the other.
			const int32 Along = FVector2D::DotProduct(R.D, Legs[Through[0]].D) > FVector2D::DotProduct(R.D, Legs[Through[1]].D) ? Through[0] : Through[1];
			const FLeg& T = Legs[Along];
			const double Sin = FMath::Abs(FVector2D::DotProduct(R.D, T.N));
			if (FVector2D::DotProduct(R.D, T.D) < FMath::Cos(Input.AcuteAngle) || Sin < UE_KINDA_SMALL_NUMBER)
			{
				bTaper = false;
				break;
			}
			// Which side of the freeway it lies on, how far out the freeway's kerb is there, and the ramp's two kerbs as
			// offsets from its middle: the one nearer the freeway, and the other.
			const double Side = FVector2D::DotProduct(R.D, T.N) >= 0.0 ? 1.0 : -1.0;
			const double Kerb = Side > 0 ? T.Hr : T.Hl;
			const bool bRightNearer = FVector2D::DotProduct(R.N, T.N) * Side < 0.0;
			const FVector2D Nearer = bRightNearer ? R.N * R.Hr : -R.N * R.Hl;
			const FVector2D Other = bRightNearer ? -R.N * R.Hl : R.N * R.Hr;
			// How far out along the ramp each kerb is the freeway's kerb's distance from its middle.
			FRamp& Ramp = Ramps.AddDefaulted_GetRef();
			Ramp.Leg = Index;
			Ramp.Far = Along == Through[0] ? Through[1] : Through[0];
			Ramp.Nose = (Kerb - Side * FVector2D::DotProduct(Nearer, T.N)) / Sin;
			const double Enters = FMath::Max((Kerb - Side * FVector2D::DotProduct(Other, T.N)) / Sin, 0.0);
			if (Ramp.Nose <= Enters || Ramp.Nose > R.Available)
			{
				bTaper = false;
				break;
			}
			const FVector2D AtNose = Input.Center + R.D * Ramp.Nose;
			Ramp.Taper[0] = AtNose + Other;
			Ramp.Taper[1] = AtNose + Nearer;
			Ramp.Taper[2] = Input.Center + R.D * Enters + Other;
			// A lane of its own beside the freeway past the node, as wide as the ramp, then easing into the freeway's kerb: for
			// a ramp merging on, the lane it speeds up in before it joins; for one leaving, the lane it slows down in. Where the
			// freeway beyond has no room for it, the taper alone.
			const FLeg& F = Legs[Ramp.Far];
			const double FarSide = FVector2D::DotProduct(Ramp.Taper[0] - Input.Center, F.N) >= 0.0 ? 1.0 : -1.0;
			const double FarKerb = FarSide > 0 ? F.Hr : F.Hl;
			const double Parallel = FMath::Min(Input.AuxiliaryLength, F.Available - Input.AuxiliaryTaper);
			if (Parallel > 0)
			{
				const double Width = R.Hl + R.Hr;
				Ramp.Paved = { Ramp.Taper[0], Ramp.Taper[1], Input.Center + F.D * (Parallel + Input.AuxiliaryTaper) + F.N * (FarSide * FarKerb),
					Input.Center + F.D * Parallel + F.N * (FarSide * (FarKerb + Width)) };
			}
			else
			{
				Ramp.Paved = { Ramp.Taper[0], Ramp.Taper[1], Ramp.Taper[2] };
			}
		}
		if (bTaper && !Ramps.IsEmpty())
		{
			Out.bMerge = true;
			for (const int32 Index : Through)
			{
				SetCut(Legs[Index], 0, 0, false);
			}
			for (const FRamp& Ramp : Ramps)
			{
				SetCut(Legs[Ramp.Leg], Ramp.Nose, Ramp.Nose, false);
				TArray<FVector2D>& Taper = Out.Tapers.Add_GetRef(Ramp.Paved);
				if (SignedArea(Taper) < 0)
				{
					Algo::Reverse(Taper);
				}
			}
			// The kerbs between the roads, cut end to cut end; the one round a ramp's far side, between it and the freeway leg
			// it does not run along, runs by where its other kerb meets the freeway's.
			Out.Kerbs.SetNum(NumLegs);
			Out.StreetLines.SetNum(NumLegs);
			for (int32 K = 0; K < NumLegs; ++K)
			{
				const int32 Next = (K + 1) % NumLegs;
				const FDreamCityJunctionCut& CutI = Out.Cuts[Legs[K].Input];
				const FDreamCityJunctionCut& CutJ = Out.Cuts[Legs[Next].Input];
				Out.Kerbs[K] = { CutI.Right };
				Out.StreetLines[K] = { CutI.StreetRight };
				for (const FRamp& Ramp : Ramps)
				{
					if ((K == Ramp.Leg && Next == Ramp.Far) || (K == Ramp.Far && Next == Ramp.Leg))
					{
						Out.Kerbs[K].Add(Ramp.Taper[2]);
						Out.StreetLines[K].Add(Ramp.Taper[2]);
					}
				}
				Out.Kerbs[K].Add(CutJ.Left);
				Out.StreetLines[K].Add(CutJ.StreetLeft);
			}
			return Out;
		}
	}

	// Kerbs[k] lies between Legs[k], on its right, and Legs[k + 1], on its left: Legs[k]'s right kerb meets
	// Legs[k + 1]'s left kerb there. Behind it, Streets[k]: the same corner for lines pushed out by the sidewalks,
	// sharp unless asked to be round. Only the kerbs decide the cuts.
	TArray<FCorner> Kerbs;
	TArray<FCorner> Streets;
	Kerbs.SetNum(NumLegs);
	Streets.SetNum(NumLegs);
	for (int32 K = 0; K < NumLegs; ++K)
	{
		FLeg& I = Legs[K];
		FLeg& J = Legs[(K + 1) % NumLegs];
		FCorner& Corner = Kerbs[K];
		Corner = MakeCorner(Input.Center, I, J, I.Hr, J.Hl, FMath::Min(I.Radius, J.Radius), Input.StraightTolerance);
		const double Nose = FMath::Max(Input.NoseRadius, 0.0);
		if (Corner.Kind == ECorner::Convex && Corner.Theta < 2.0 * Input.AcuteAngle && Corner.Radius > Nose)
		{
			// The fillet's tangents run out as 1 / tan(theta / 2): a Y's nose is rounded tight instead, and from there to
			// twice the acute angle the radius grows evenly to the roads' own, so that two roads parting a degree wider
			// do not push the junction a dozen metres further down both.
			const double Opening = Input.AcuteAngle > 0 ? FMath::Clamp((Corner.Theta - Input.AcuteAngle) / Input.AcuteAngle, 0.0, 1.0) : 1.0;
			Corner = MakeCorner(Input.Center, I, J, I.Hr, J.Hl, FMath::Lerp(Nose, Corner.Radius, Opening), Input.StraightTolerance);
		}
		// A square street corner must stay behind the kerb. Where the kerb's fillet bulges past it -- a round kerb
		// and a narrow sidewalk -- the street line follows the fillet instead, a sidewalk's width out.
		double StreetRadius = Input.StreetCornerRadius;
		if (Corner.Kind == ECorner::Convex && Corner.Radius > 0)
		{
			const FCorner Square = MakeCorner(Input.Center, I, J, I.Hr + I.Wr, J.Hl + J.Wl, 0.0, Input.StraightTolerance);
			if (FVector2D::Distance(Square.K, Corner.ArcCenter) > Corner.Radius)
			{
				StreetRadius = FMath::Max(StreetRadius, Corner.Radius - 0.5 * (I.Wr + J.Wl));
			}
		}
		Streets[K] = MakeCorner(Input.Center, I, J, I.Hr + I.Wr, J.Hl + J.Wl, StreetRadius, Input.StraightTolerance);
		if (Corner.Kind != ECorner::Convex)
		{
			continue;
		}
		I.NeedRight = FMath::Max(Corner.AlongI + Corner.Tau, 0.0);
		J.NeedLeft = FMath::Max(Corner.AlongJ + Corner.Tau, 0.0);

		if (Corner.Theta < Input.AcuteAngle)
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::AcuteApproach, I.Input, FString::Printf(TEXT("Roads %s and %s meet at %.1f degrees; their kerbs part only %.0f cm out."),
				*Input.Legs[I.Input].SubEdge.ToString(), *Input.Legs[J.Input].SubEdge.ToString(), FMath::RadiansToDegrees(Corner.Theta), Corner.AlongI) });
		}
	}

	// A road carrying straight on at the same width needs no face; one that changes width tapers.
	double TaperSetback = 0;
	if (NumLegs == 2 && Kerbs[0].Kind == ECorner::Straight)
	{
		// The first road's right kerb continues as the second road's left kerb, and the other way round.
		const double Change = FMath::Max(FMath::Abs(Legs[0].Hr - Legs[1].Hl), FMath::Abs(Legs[0].Hl - Legs[1].Hr));
		if (Change <= Input.WidthTolerance)
		{
			for (const FLeg& Leg : Legs)
			{
				SetCut(Leg, 0, 0, false);
			}
			return Out;
		}
		TaperSetback = Change * Input.TaperRatio * 0.5;
	}

	for (FLeg& Leg : Legs)
	{
		const double Needed = FMath::Max3(Leg.NeedLeft, Leg.NeedRight, TaperSetback);
		const double Room = FMath::Max(Leg.Available - Leg.Crossing, 0.0);
		const bool bClamped = Needed > Room + UE_KINDA_SMALL_NUMBER;
		Leg.Setback = bClamped ? Room : Needed;
		SetCut(Leg, Leg.Setback, Needed, bClamped);
		if (bClamped)
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::Clamped, Leg.Input, FString::Printf(TEXT("Road %s needs %.0f cm of the junction but has %.0f cm before the next one."),
				*Input.Legs[Leg.Input].SubEdge.ToString(), Needed + Leg.Crossing, Leg.Available) });
		}
	}

	// The face, counter-clockwise: each road's cut from its left kerb to its right, then the corner to the next road.
	Out.Kerbs.SetNum(NumLegs);
	Out.StreetLines.SetNum(NumLegs);
	for (int32 K = 0; K < NumLegs; ++K)
	{
		const FLeg& I = Legs[K];
		const FLeg& J = Legs[(K + 1) % NumLegs];
		const FDreamCityJunctionCut& CutI = Out.Cuts[I.Input];
		const FDreamCityJunctionCut& CutJ = Out.Cuts[J.Input];

		AppendPoint(Out.Polygon, CutI.Left);
		AppendPoint(Out.Polygon, CutI.Right);

		TArray<FVector2D>& Kerb = Out.Kerbs[K];
		Kerb.Add(CutI.Right);
		const ETurn KerbTurn = AppendCorner(Kerb, Kerbs[K], Input.Center, I, J, Input.ArcPointsPerQuarter);
		EndAt(Kerb, CutJ.Left);
		for (int32 Point = 1; Point < Kerb.Num() - 1; ++Point)
		{
			AppendPoint(Out.Polygon, Kerb[Point]);
		}

		TArray<FVector2D>& StreetLine = Out.StreetLines[K];
		StreetLine.Add(CutI.StreetRight);
		AppendCorner(StreetLine, Streets[K], Input.Center, I, J, Input.ArcPointsPerQuarter, /*bSharpAnyway=*/KerbTurn == ETurn::Fillet || KerbTurn == ETurn::Sharp);
		EndAt(StreetLine, CutJ.StreetLeft);
	}
	if (Out.Polygon.Num() > 1 && Out.Polygon.Last().Equals(Out.Polygon[0], 1e-6))
	{
		Out.Polygon.Pop();
	}

	if (Out.Polygon.Num() < 3 || SignedArea(Out.Polygon) <= 0 || IsSelfIntersecting(Out.Polygon))
	{
		Out.Issues.Add({ EDreamCityJunctionIssue::SelfIntersecting, INDEX_NONE, FString::Printf(TEXT("The face of junction %s crosses itself: its roads are too wide for the room between them."),
			*Input.Node.ToString()) });
	}
	return Out;
}
