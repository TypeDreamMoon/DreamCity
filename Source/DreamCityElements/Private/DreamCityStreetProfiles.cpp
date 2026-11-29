// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreetProfiles.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "DreamCityCeilings.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDecks.h"
#include "DreamCityConnections.h"
#include "DreamCityDoors.h"
#include "DreamCityGeometry.h"
#include "DreamCityGores.h"
#include "DreamCityLayout.h"
#include "DreamCityLines.h"
#include "DreamCityRandom.h"
#include "DreamCitySkybridges.h"
#include "DreamCityTraffic.h"

namespace DreamCityStreetProfilesPrivate
{
	/** Two stations closer than this are one point, cm. */
	constexpr double SameStation = 1e-3;

	/** A piece no door opens onto -- a stop, a bridge's floor -- its doors on either side none. */
	void NoDoors(FDreamCityRoadSection& Section)
	{
		using namespace DreamCity::RoadValues;
		for (const bool bRight : { true, false })
		{
			for (const FName Name : { Doors, ShopDoors, HomeDoors, Drives })
			{
				Section.Values.Add(OnSide(Name, bRight), 0.0);
			}
		}
	}

	/** A corner opening this wide or wider, degrees, is no corner traffic turns round -- the kerb across from a road that ends
	 *  on another runs straight on -- and has no posts along it (corner.posts). */
	constexpr double PostsMostAngle = 150.0;

	/** How far a corner runs on along the kerb of a road it meets, past its end, cm: a sign stands 12 m back. */
	constexpr double KerbAwayMost = 5000.0;

	/** Over how much past a piece's end, cm, what it places eases from its end stretch carried on onto the line it runs on
	 *  along (FDreamCityStreetPiece::Bend). */
	constexpr double BeyondEase = 100.0;

	/** The road's centreline as its carriageway lies: at each row of the strip, the point where V, right of the
	 *  centreline, is 0. */
	void CentrelineOf(const FDreamCityRoadStrip& Carriageway, TArray<FVector>& OutPoints, TArray<double>& OutStations)
	{
		const int32 Rows = FMath::Min(FMath::Min(Carriageway.Left.Num(), Carriageway.Right.Num()), FMath::Min(Carriageway.LeftUV.Num(), Carriageway.RightUV.Num()));
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const double Left = Carriageway.LeftUV[Row].Y;
			const double Right = Carriageway.RightUV[Row].Y;
			const double Across = Right - Left > UE_SMALL_NUMBER ? -Left / (Right - Left) : 0.5;
			const double Station = Carriageway.LeftUV[Row].X;
			if (!OutStations.IsEmpty() && Station - OutStations.Last() <= SameStation)
			{
				continue;
			}
			OutPoints.Add(FMath::Lerp(Carriageway.Left[Row], Carriageway.Right[Row], Across));
			OutStations.Add(Station);
		}
	}

	/** The point at a station between the first and the last, along the polyline. */
	FVector PointAt(const TArray<FVector>& Points, const TArray<double>& Stations, const double Station)
	{
		int32 Segment = 0;
		while (Segment + 2 < Points.Num() && Stations[Segment + 1] <= Station)
		{
			++Segment;
		}
		const double Span = Stations[Segment + 1] - Stations[Segment];
		const double T = Span > 0 ? FMath::Clamp((Station - Stations[Segment]) / Span, 0.0, 1.0) : 0.0;
		return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
	}

	/** How steeply a piece of road climbs from its first point to its last, Length along it, per cent: road.grade. */
	double GradeOf(const TArray<FVector>& Points, const double Length)
	{
		return Points.Num() >= 2 && Length > SameStation ? (Points.Last().Z - Points[0].Z) / Length * 100.0 : 0.0;
	}

	/** What a profile placed in a piece's straightened frame, bent onto it; each point kept level, facing the way it was
	 *  turned -- but a face that leans (FDreamCityGrammarPoint::bLeans), turned with the road and leaning still. */
	void BendOnto(const FDreamCityStreetPiece& Piece, FDreamCityGrammarOutput& Output)
	{
		// What the rules said for settling: its ways turned with the road where the piece or the point it is of stands.
		if (!Output.Settles.IsEmpty())
		{
			TMap<FDreamCityId, FVector> Where;
			for (const FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				Where.Add(Instance.Instance, Instance.Transform.GetLocation());
			}
			for (const FDreamCityGrammarPoint& Point : Output.Points)
			{
				Where.Add(Point.Instance, Point.Transform.GetLocation());
			}
			for (FDreamCityGrammarSettle& Settle : Output.Settles)
			{
				if (const FVector* At = Where.Find(Settle.Of))
				{
					const FQuat Turn = Piece.Bend(FTransform(*At)).GetRotation();
					Settle.Across = Turn.RotateVector(Settle.Across);
					Settle.Along = Turn.RotateVector(Settle.Along);
				}
			}
		}
		for (FDreamCityGrammarWalk& Walk : Output.Walks)
		{
			for (TArray<FVector>* Side : { &Walk.From, &Walk.To })
			{
				for (FVector& Point : *Side)
				{
					Point = Piece.Bend(FTransform(Point)).GetLocation();
				}
			}
		}
		for (FDreamCityGrammarTerritory& Territory : Output.Territories)
		{
			for (FVector& Point : Territory.Ring)
			{
				Point = Piece.Bend(FTransform(Point)).GetLocation();
			}
		}
		for (FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			Instance.Transform = Piece.Bend(Instance.Transform);
		}
		for (FDreamCityGrammarPoint& Point : Output.Points)
		{
			const FTransform Bent = Piece.Bend(Point.Transform);
			// A face that leans keeps its lean: the road turns it level, its up the world's as it lies on the face still.
			if (Point.bLeans)
			{
				Point.Transform = FTransform(Bent.GetRotation(), Bent.GetLocation());
				continue;
			}
			FVector Level = Bent.GetUnitAxis(EAxis::X) * FVector(1.0, 1.0, 0.0);
			Point.Transform = FTransform(FRotationMatrix::MakeFromXZ(Level.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector), FVector::UpVector).ToQuat(), Bent.GetLocation());
		}
	}

	/** What a profile placed on a piece of street, as it stands before it is bent on: how far along the piece each point and
	 *  each piece stands and how far across, and the piece itself, to move what it placed along it and bend that on again. */
	void KeepStraight(FDreamCityDressedStreet& Street, const FDreamCityStreetPiece& Piece)
	{
		Street.Piece = Piece;
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			Street.PointAlong.Add(Point.Transform.GetLocation().Y);
			Street.PointAcross.Add(Point.Transform.GetLocation().X);
		}
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			Street.InstanceAlong.Add(Instance.Transform.GetLocation().Y);
			Street.InstanceAcross.Add(Instance.Transform.GetLocation().X);
		}
	}

	/**
	 * A road's kerb away from a junction, from a point of it there: the road's centreline from the node out, kept as far to
	 * the side as the point stands from it and as far above, as far as the road goes and no further than KerbAwayMost. Empty
	 * where the point is not by the road.
	 */
	TArray<FVector> KerbAway(const FDreamCitySubEdge& Road, const int32 Node, const FVector& From)
	{
		TArray<FVector> Centre = Road.Points;
		if (Centre.Num() < 2 || (Road.StartNode != Node && Road.EndNode != Node))
		{
			return {};
		}
		if (Road.StartNode != Node)
		{
			Algo::Reverse(Centre);
		}
		const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(From), Centre, false);
		if (Hit.Segment == INDEX_NONE)
		{
			return {};
		}
		const FVector Foot = FMath::Lerp(Centre[Hit.Segment], Centre[Hit.Segment + 1], Hit.T);
		const FVector2D Along = FVector2D(Centre[Hit.Segment + 1] - Centre[Hit.Segment]).GetSafeNormal();
		// Across to its left as it leaves the node, the way the point stands, and up.
		const double Side = FVector2D::CrossProduct(Along, FVector2D(From - Foot));
		const double Up = From.Z - Foot.Z;
		TArray<FVector> Out = { From };
		double Gone = 0.0;
		FVector2D Was(Foot);
		for (int32 Index = Hit.Segment + 1; Index < Centre.Num() && Gone < KerbAwayMost; ++Index)
		{
			// The way the road runs there, as its stretches before and after it go.
			const FVector2D Before2 = FVector2D(Centre[Index] - Centre[Index - 1]).GetSafeNormal();
			const FVector2D After2 = Index + 1 < Centre.Num() ? FVector2D(Centre[Index + 1] - Centre[Index]).GetSafeNormal() : Before2;
			const FVector2D Sum = Before2 + After2;
			const FVector2D Way = Sum.IsNearlyZero() ? Before2 : Sum.GetSafeNormal();
			const FVector2D Left(-Way.Y, Way.X);
			Gone += FVector2D::Distance(Was, FVector2D(Centre[Index]));
			Was = FVector2D(Centre[Index]);
			const FVector2D Kerb = FVector2D(Centre[Index]) + Left * Side;
			if (FVector2D::Distance(Kerb, FVector2D(Out.Last())) > SameStation)
			{
				Out.Add(FVector(Kerb, Centre[Index].Z + Up));
			}
		}
		return Out.Num() >= 2 ? Out : TArray<FVector>();
	}

	/** The class a sub-edge's road was built with; null for the city boundary, or a class the city does not declare. */
	const FDreamCityRoadClass* ClassOf(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityRoadClass> Classes, const int32 SubEdge)
	{
		if (!Network.SubEdges.IsValidIndex(SubEdge))
		{
			return nullptr;
		}
		const FName Name = Network.SubEdges[SubEdge].Class;
		return Classes.FindByPredicate([Name](const FDreamCityRoadClass& Each) { return Each.Name == Name; });
	}
}

FTransform FDreamCityStreetPiece::Bend(const FTransform& Straight) const
{
	const FVector Local = Straight.GetTranslation();
	if (Points.Num() < 2)
	{
		return Straight;
	}
	// The section's frame where its Y comes to Point on a line running Ahead there: X across from the right street line,
	// so that with Y along the road and Z up the frame is a rotation. A driver's right, in Unreal's world: along +X, +Y is
	// on the right; the section's X runs the other way, towards the left.
	const auto FrameAt = [&Straight, &Local](const FVector& Point, const FVector2D& Ahead, const double Out)
	{
		const FVector ToRight(-Ahead.Y, Ahead.X, 0.0);
		const FQuat Turn = FMatrix(-ToRight, FVector(Ahead, 0.0), FVector::UpVector, FVector::ZeroVector).ToQuat();
		return FTransform(Turn * Straight.GetRotation(), Point + ToRight * Out + FVector(0.0, 0.0, Local.Z), Straight.GetScale3D());
	};

	// The stretch the station falls in; before the first or past the last, the end stretch carried on.
	int32 Segment = 0;
	while (Segment + 2 < Points.Num() && Stations[Segment + 1] <= Local.Y)
	{
		++Segment;
	}
	const double Span = Stations[Segment + 1] - Stations[Segment];
	const FVector OnPoints = Points[Segment] + (Points[Segment + 1] - Points[Segment]) * (Span > 0 ? (Local.Y - Stations[Segment]) / Span : 0.0);
	// Across a piece that narrows, in proportion to how wide it is there.
	double Out = Right - Local.X;
	if (Widths.Num() == Points.Num() && Wide > 0.0)
	{
		const double Wider = FMath::Lerp(Widths[Segment], Widths[Segment + 1], Span > 0 ? FMath::Clamp((Local.Y - Stations[Segment]) / Span, 0.0, 1.0) : 0.0);
		Out = (Wide * 0.5 - Local.X) * Wider / Wide;
	}
	const FTransform Carried = FrameAt(OnPoints, FVector2D(Points[Segment + 1] - Points[Segment]).GetSafeNormal(), Out);

	// Past an end with a line to carry on along -- back along Before, on along After -- as far along it as past the end, its
	// ahead the way the piece runs; over the first metre past the end easing from the end stretch carried on onto the line,
	// so that what stands at the end stands as it did and nothing jumps across it.
	const bool bBefore = Local.Y < Stations[0] && Before.Num() >= 2;
	const bool bAfter = Local.Y > Stations.Last() && After.Num() >= 2;
	if (!bBefore && !bAfter)
	{
		return Carried;
	}
	const TArray<FVector>& Line = bBefore ? Before : After;
	const double Past = bBefore ? Stations[0] - Local.Y : Local.Y - Stations.Last();
	double Left = Past;
	int32 On = 0;
	while (On + 2 < Line.Num() && Left > FVector2D::Distance(FVector2D(Line[On]), FVector2D(Line[On + 1])))
	{
		Left -= FVector2D::Distance(FVector2D(Line[On]), FVector2D(Line[On + 1]));
		++On;
	}
	const double Stretch = FVector2D::Distance(FVector2D(Line[On]), FVector2D(Line[On + 1]));
	const FVector OnLine = Line[On] + (Line[On + 1] - Line[On]) * (Stretch > 0 ? Left / Stretch : 0.0);
	const FTransform Beyond = FrameAt(OnLine, FVector2D(Line[On + 1] - Line[On]).GetSafeNormal() * (bBefore ? -1.0 : 1.0), Right - Local.X);
	const double Onto = FMath::Clamp(Past / DreamCityStreetProfilesPrivate::BeyondEase, 0.0, 1.0);
	if (Onto >= 1.0)
	{
		return Beyond;
	}
	return FTransform(FQuat::Slerp(Carried.GetRotation(), Beyond.GetRotation(), Onto), FMath::Lerp(Carried.GetLocation(), Beyond.GetLocation(), Onto), Straight.GetScale3D());
}

bool FDreamCityDressingGround::Holds(const FVector2D& Point) const
{
	// Even-odd, each ring alone.
	const auto InRing = [&Point](const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	};
	return Rings.ContainsByPredicate(InRing) && !Holes.ContainsByPredicate(InRing);
}

namespace DreamCity
{
	bool StreetPiece(const FDreamCityLayout& Layout, const int32 SubEdge, const FDreamCityRoadClass& Class, const bool bReverse, FDreamCityStreetPiece& OutPiece)
	{
		using namespace DreamCityStreetProfilesPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		if (!Network.SubEdges.IsValidIndex(SubEdge) || !Layout.Streets.Roads.IsValidIndex(SubEdge))
		{
			return false;
		}
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		const FDreamCityRoadStrip& Carriageway = Road.Carriageway;
		TArray<FVector> Line;
		TArray<double> Along;
		CentrelineOf(Carriageway, Line, Along);
		if (Line.Num() < 2)
		{
			return false;
		}

		// After the crossings, whose strips carry their stations: what is left between them is the road's own.
		const double From = Road.StartCrossing.LeftUV.IsEmpty() ? Along[0] : Road.StartCrossing.LeftUV.Last().X;
		const double To = Road.EndCrossing.LeftUV.IsEmpty() ? Along.Last() : Road.EndCrossing.LeftUV[0].X;
		if (To - From <= SameStation)
		{
			return false;
		}
		FDreamCityStreetPiece Piece;
		Piece.SubEdge = SubEdge;
		Piece.Points.Add(PointAt(Line, Along, From));
		Piece.Stations.Add(0.0);
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			if (Along[Index] - From > SameStation && To - Along[Index] > SameStation)
			{
				Piece.Points.Add(Line[Index]);
				Piece.Stations.Add(Along[Index] - From);
			}
		}
		Piece.Points.Add(PointAt(Line, Along, To));
		Piece.Stations.Add(To - From);
		const double Length = To - From;

		// From street line to street line: the sidewalks' outer edges, or the kerbs where there are none.
		const double LeftLine = Road.LeftSidewalk.LeftUV.IsEmpty() ? Carriageway.LeftUV[0].Y : Road.LeftSidewalk.LeftUV[0].Y;
		const double RightLine = Road.RightSidewalk.RightUV.IsEmpty() ? Carriageway.RightUV[0].Y : Road.RightSidewalk.RightUV[0].Y;
		Piece.Right = RightLine;
		int32 Forward = Class.Street.ForwardLanes;
		int32 Backward = Class.Street.BackwardLanes;
		if (bReverse)
		{
			Algo::Reverse(Piece.Points);
			Algo::Reverse(Piece.Stations);
			for (double& Station : Piece.Stations)
			{
				Station = Length - Station;
			}
			Piece.Right = -LeftLine;
			Swap(Forward, Backward);
		}

		FDreamCityRoadSection& Section = Piece.Section;
		Section.Id = Edge.Id;
		Section.Class = Edge.Class;
		Section.Layer = Edge.Layer;
		Section.Seed = SeedFor(Layout.SeedRoot, Edge.Id);
		Section.Width = RightLine - LeftLine;
		Section.Length = Length;
		Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
		Section.Right = Piece.Right;
		Section.Values.Add(RoadValues::Width, Carriageway.RightUV[0].Y - Carriageway.LeftUV[0].Y);
		Section.Values.Add(RoadValues::Sidewalk, Edge.Sidewalk);
		Section.Values.Add(RoadValues::Lanes, Forward + Backward);
		Section.Values.Add(RoadValues::Forward, Forward);
		Section.Values.Add(RoadValues::Backward, Backward);
		Section.Values.Add(RoadValues::Median, Class.Street.Median);
		Section.Values.Add(RoadValues::Length, Length);
		Section.Values.Add(RoadValues::Layer, Edge.Layer);
		Section.Values.Add(RoadValues::Titled, Layout.Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && !Layout.Network.ParentEdges[Edge.ParentIndex].Title.IsEmpty() ? 1.0 : 0.0);
		Section.Values.Add(RoadValues::Parking, Class.Street.Parking);
		Section.Values.Add(RoadValues::Grade, GradeOf(Piece.Points, Length));
		// From where the carriageway starts the way the profile runs, to where the piece does.
		Section.Values.Add(RoadValues::U, bReverse ? Along.Last() - To : From - Along[0]);
		// The doors along each side, to 100 m of its street line: the profile's right is the road's own as it runs from its
		// start node, its left where the profile runs the other way.
		for (const bool bProfileRight : { true, false })
		{
			const FDreamCityStreetDoors* Side = DreamCity::Doors::Along(Layout.StreetDoors, Edge.Id, bReverse ? !bProfileRight : bProfileRight);
			Section.Values.Add(RoadValues::OnSide(RoadValues::Doors, bProfileRight), Side ? Side->Per100m(Side->Doors()) : 0.0);
			Section.Values.Add(RoadValues::OnSide(RoadValues::ShopDoors, bProfileRight), Side ? Side->Per100m(Side->Shop) : 0.0);
			Section.Values.Add(RoadValues::OnSide(RoadValues::HomeDoors, bProfileRight), Side ? Side->Per100m(Side->Home) : 0.0);
			Section.Values.Add(RoadValues::OnSide(RoadValues::Drives, bProfileRight), Side ? Side->Per100m(Side->Drives) : 0.0);
		}
		// Its ways out, connected, as occupy reads them: how far along the piece each path crosses the street line, on which
		// side of it as the profile runs, and what each opens from.
		for (const FDreamCityConnection& Connection : Layout.Connections)
		{
			if (!Connection.bConnected || Connection.Road != Edge.Id)
			{
				continue;
			}
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(Connection.StreetLine), Piece.Points, false);
			if (Hit.Segment == INDEX_NONE || !Piece.Stations.IsValidIndex(Hit.Segment + 1))
			{
				continue;
			}
			FDreamCitySectionWay& Way = Section.Ways.AddDefaulted_GetRef();
			Way.Id = Connection.Id;
			Way.Along = FMath::Lerp(Piece.Stations[Hit.Segment], Piece.Stations[Hit.Segment + 1], Hit.T);
			Way.Width = Connection.Width;
			Way.bRight = bReverse ? !Connection.bRight : Connection.bRight;
			Way.Kind = Connection.Kind == EDreamCityConnectionKind::Vehicle ? EDreamCityWayKind::Drive
				: Connection.Door == EDreamCityDoorKind::Shop ? EDreamCityWayKind::Shop : Connection.Door == EDreamCityDoorKind::Home ? EDreamCityWayKind::Home
				: EDreamCityWayKind::Other;
			const int32 LotIndex = Layout.FindLot(Connection.Lot);
			if (Layout.Lots.IsValidIndex(LotIndex))
			{
				Way.LotValues = Grammar::LotValuesOf(Layout.Lots[LotIndex]);
			}
		}
		// The carriageway across the section, its sidewalks a kerb above it.
		const double RightKerb = bReverse ? -Carriageway.LeftUV[0].Y : Carriageway.RightUV[0].Y;
		const double LeftKerb = bReverse ? -Carriageway.RightUV[0].Y : Carriageway.LeftUV[0].Y;
		Section.Kerb = FMath::Max(Layout.Streets.KerbOf(SubEdge, false), Layout.Streets.KerbOf(SubEdge, true));
		Section.RoadFrom = Piece.Right - RightKerb;
		Section.RoadTo = Piece.Right - LeftKerb;
		OutPiece = MoveTemp(Piece);
		return true;
	}

	FDreamCityGrammarOutput DressStreet(const FDreamCityStreetPiece& Piece, const FDreamCityGrammarIR& Profile, const FDreamCityKit& Kit, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		FDreamCityGrammarOutput Output = Grammar::ExpandProfile(Piece.Section, Profile, Kit, Options);
		BendOnto(Piece, Output);
		return Output;
	}

	TArray<FDreamCityDressedStreet> DressStreets(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		static const FDreamCityKit NoKit;

		// What dresses each road, found here, so the roads can be dressed on any thread.
		struct FWork
		{
			int32 SubEdge = INDEX_NONE;
			const FDreamCityRoadClass* Class = nullptr;
			const FDreamCityGrammarIR* Profile = nullptr;
			const FDreamCityKit* Kit = nullptr;
		};
		TArray<FWork> Work;
		for (int32 SubEdge = 0; SubEdge < Layout.Network.SubEdges.Num(); ++SubEdge)
		{
			const FName ClassName = Layout.Network.SubEdges[SubEdge].Class;
			const FDreamCityRoadClass* Class = Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Each) { return Each.Name == ClassName; });
			const FDreamCityGrammarIR* Profile = Class && !Class->Profile.IsNone() ? ProfileOf(Class->Profile) : nullptr;
			if (Profile && Profile->bProfile && !Profile->bCorner)
			{
				const FDreamCityKit* Kit = KitOf(Profile->Kit);
				Work.Add({ SubEdge, Class, Profile, Kit ? Kit : &NoKit });
			}
		}

		TArray<FDreamCityDressedStreet> Dressed;
		Dressed.SetNum(Work.Num());
		ParallelFor(Work.Num(), [&Layout, &Work, &Dressed, &Options](const int32 Index)
		{
			const FWork& Each = Work[Index];
			FDreamCityStreetPiece Piece;
			if (StreetPiece(Layout, Each.SubEdge, *Each.Class, Each.Profile->bReverse, Piece))
			{
				FDreamCityDressedStreet& Street = Dressed[Index];
				Street.Source = EDreamCityDressingSource::Street;
				Street.SubEdge = Each.SubEdge;
				Street.Profile = Each.Profile->Name;
				Street.Output = Grammar::ExpandProfile(Piece.Section, *Each.Profile, *Each.Kit, Options);
				KeepStraight(Street, Piece);
				BendOnto(Piece, Street.Output);
			}
		});
		Dressed.RemoveAll([](const FDreamCityDressedStreet& Street) { return Street.SubEdge == INDEX_NONE; });
		return Dressed;
	}

	TArray<FDreamCityDressedStreet> DressSkybridges(const FDreamCityLayout& Layout, TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf,
		TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		static const FDreamCityKit NoKit;
		TArray<FDreamCityDressedStreet> Dressed;
		for (int32 Index = 0; Index < Layout.Skybridges.Num(); ++Index)
		{
			const FDreamCitySkybridge& Bridge = Layout.Skybridges[Index];
			const FDreamCityGrammarIR* Profile = Bridge.Profile.IsNone() ? nullptr : ProfileOf(Bridge.Profile);
			const double Length = FVector::Dist(Bridge.From, Bridge.To);
			if (!Profile || !Profile->bProfile || Profile->bCorner || Length <= SameStation)
			{
				continue;
			}
			const FDreamCityKit* Kit = KitOf(Profile->Kit);
			// The floor straightened: from the first end to the second, its walk all of it, no kerb.
			FDreamCityStreetPiece Piece;
			Piece.Points = { Bridge.From, Bridge.To };
			Piece.Stations = { 0.0, Length };
			Piece.Right = Bridge.Width * 0.5;
			FDreamCityRoadSection& Section = Piece.Section;
			Section.Id = Bridge.Id;
			// A floor high over the streets: no road's class, and no paint of the ground's.
			Section.Layer = 1;
			Section.Seed = SeedFor(Layout.SeedRoot, Bridge.Id);
			Section.Width = Bridge.Width;
			Section.Length = Length;
			Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
			Section.Right = Piece.Right;
			Section.Values.Add(RoadValues::Width, Bridge.Width);
			Section.Values.Add(RoadValues::Sidewalk, 0.0);
			Section.Values.Add(RoadValues::Lanes, 0.0);
			Section.Values.Add(RoadValues::Forward, 0.0);
			Section.Values.Add(RoadValues::Backward, 0.0);
			Section.Values.Add(RoadValues::Median, 0.0);
			Section.Values.Add(RoadValues::Length, Length);
			Section.Values.Add(RoadValues::Layer, 1.0);
			Section.Values.Add(RoadValues::Titled, 0.0);
			Section.Values.Add(RoadValues::Parking, 0.0);
			Section.Values.Add(RoadValues::Grade, GradeOf(Piece.Points, Length));
			Section.Values.Add(RoadValues::U, 0.0);
			NoDoors(Section);
			FDreamCityDressedStreet& Street = Dressed.AddDefaulted_GetRef();
			Street.Source = EDreamCityDressingSource::Bridge;
			Street.Bridge = Index;
			Street.Profile = Profile->Name;
			Street.Output = Grammar::ExpandProfile(Section, *Profile, Kit ? *Kit : NoKit, Options);
			KeepStraight(Street, Piece);
			BendOnto(Piece, Street.Output);
		}
		return Dressed;
	}

	bool StopPiece(const FDreamCityLayout& Layout, const int32 LineIndex, const int32 StopIndex, const bool bKeepRight, FDreamCityStreetPiece& OutPiece)
	{
		using namespace DreamCityStreetProfilesPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		if (!Traffic.Lines.IsValidIndex(LineIndex) || !Traffic.Lines[LineIndex].Stops.IsValidIndex(StopIndex))
		{
			return false;
		}
		const FDreamCityLineStop& Stop = Traffic.Lines[LineIndex].Stops[StopIndex];
		if (!Traffic.Lanes.IsValidIndex(Stop.Lane))
		{
			return false;
		}
		const FDreamCityLane& Lane = Traffic.Lanes[Stop.Lane];
		const int32 SubEdge = Network.FindSubEdge(Lane.SubEdge);
		const bool bRightSide = Lane.bForward == bKeepRight;
		if (SubEdge == INDEX_NONE || !Layout.Streets.Roads.IsValidIndex(SubEdge) || Network.SubEdges[SubEdge].Sidewalk <= 0.0
			|| (bRightSide ? Layout.Streets.Roads[SubEdge].RightSidewalk : Layout.Streets.Roads[SubEdge].LeftSidewalk).IsEmpty())
		{
			return false;
		}
		const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
		const TArray<FVector>& Edge = bRightSide ? Carriageway.Right : Carriageway.Left;
		if (Edge.Num() < 2)
		{
			return false;
		}
		// The kerb beside the lane, a point every metre or so from StopLength behind the vehicle's front to abreast of it.
		TArray<double> LaneStations;
		LaneStations.Add(0.0);
		for (int32 Index = 1; Index < Lane.Points.Num(); ++Index)
		{
			LaneStations.Add(LaneStations.Last() + FVector::Dist(Lane.Points[Index - 1], Lane.Points[Index]));
		}
		const double Front = FMath::Clamp<double>(Stop.Distance, 0.0, LaneStations.Last());
		const double Back = FMath::Max(Front - DreamCity::Lines::StopLength, 0.0);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32((Front - Back) / 100.0));
		FDreamCityStreetPiece Piece;
		Piece.SubEdge = SubEdge;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector OnLane = PointAt(Lane.Points, LaneStations, FMath::Lerp(Back, Front, double(Step) / Steps));
			FVector Best = Edge[0];
			double BestGap = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 1 < Edge.Num(); ++Index)
			{
				const FVector2D A(Edge[Index]);
				const FVector2D Ab = FVector2D(Edge[Index + 1]) - A;
				const double T = Ab.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(FVector2D(OnLane) - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
				const double Gap = FVector2D::Distance(FVector2D(OnLane), A + Ab * T);
				if (Gap < BestGap)
				{
					BestGap = Gap;
					Best = FMath::Lerp(Edge[Index], Edge[Index + 1], T);
				}
			}
			if (Piece.Points.IsEmpty() || FVector::Dist2D(Piece.Points.Last(), Best) > SameStation)
			{
				Piece.Points.Add(Best);
			}
		}
		if (Piece.Points.Num() < 2)
		{
			return false;
		}
		// The sidewalk on its right: with the traffic where it keeps right, against it where it keeps left.
		if (!bKeepRight)
		{
			Algo::Reverse(Piece.Points);
		}
		Piece.Stations.Add(0.0);
		for (int32 Index = 1; Index < Piece.Points.Num(); ++Index)
		{
			Piece.Stations.Add(Piece.Stations.Last() + FVector::Dist2D(Piece.Points[Index - 1], Piece.Points[Index]));
		}
		const double Sidewalk = Network.SubEdges[SubEdge].Sidewalk;
		const double Length = Piece.Stations.Last();
		Piece.Right = Sidewalk;
		FDreamCityRoadSection& Section = Piece.Section;
		Section.Id = Stop.Id;
		Section.Class = Network.SubEdges[SubEdge].Class;
		Section.Layer = Lane.Layer;
		Section.Seed = SeedFor(Layout.SeedRoot, Stop.Id);
		Section.Width = Sidewalk;
		Section.Length = Length;
		Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
		Section.Right = Sidewalk;
		Section.Kerb = Layout.Streets.KerbOf(SubEdge, bRightSide);
		Section.Values.Add(RoadValues::Width, Sidewalk);
		Section.Values.Add(RoadValues::Sidewalk, Sidewalk);
		Section.Values.Add(RoadValues::Lanes, 1.0);
		Section.Values.Add(RoadValues::Forward, bKeepRight ? 1.0 : 0.0);
		Section.Values.Add(RoadValues::Backward, bKeepRight ? 0.0 : 1.0);
		Section.Values.Add(RoadValues::Median, 0.0);
		Section.Values.Add(RoadValues::Length, Length);
		Section.Values.Add(RoadValues::Layer, Lane.Layer);
		Section.Values.Add(RoadValues::Titled, 1.0);
		// Nobody parks at a stop.
		Section.Values.Add(RoadValues::Parking, 0.0);
		Section.Values.Add(RoadValues::Grade, GradeOf(Piece.Points, Length));
		Section.Values.Add(RoadValues::U, 0.0);
		NoDoors(Section);
		OutPiece = MoveTemp(Piece);
		return true;
	}

	TArray<FVector2D> StopGround(const FDreamCityStreetPiece& Piece)
	{
		// The kerb, then back along the street line: the sidewalk on the piece's right.
		TArray<FVector2D> Ring;
		for (const FVector& Point : Piece.Points)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Piece.Points.Num() - 1; Index >= 0; --Index)
		{
			const FVector2D Ahead = FVector2D(Piece.Points[FMath::Min(Index + 1, Piece.Points.Num() - 1)] - Piece.Points[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Ring.Add(FVector2D(Piece.Points[Index]) + FVector2D(-Ahead.Y, Ahead.X) * Piece.Right);
		}
		return Ring;
	}

	TArray<FDreamCityDressedStreet> DressStops(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityLineDefinition> Routes, const bool bKeepRight,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		static const FDreamCityKit NoKit;
		TArray<FDreamCityDressedStreet> Dressed;
		for (int32 LineIndex = 0; LineIndex < Layout.Traffic.Lines.Num(); ++LineIndex)
		{
			const FDreamCityLine& Line = Layout.Traffic.Lines[LineIndex];
			const FDreamCityLineDefinition* Drawn = Routes.FindByPredicate([&Line](const FDreamCityLineDefinition& Each) { return Each.Name == Line.Name; });
			const FDreamCityGrammarIR* Profile = Drawn && !Drawn->Stop.IsNone() ? ProfileOf(Drawn->Stop) : nullptr;
			if (!Profile || !Profile->bProfile || Profile->bCorner)
			{
				continue;
			}
			const FDreamCityKit* Kit = KitOf(Profile->Kit);
			for (int32 StopIndex = 0; StopIndex < Line.Stops.Num(); ++StopIndex)
			{
				FDreamCityStreetPiece Piece;
				if (!StopPiece(Layout, LineIndex, StopIndex, bKeepRight, Piece))
				{
					continue;
				}
				FDreamCityDressedStreet& Street = Dressed.AddDefaulted_GetRef();
				Street.Source = EDreamCityDressingSource::Stop;
				Street.SubEdge = Piece.SubEdge;
				Street.Line = LineIndex;
				Street.Stop = StopIndex;
				Street.Profile = Profile->Name;
				Street.Output = Grammar::ExpandProfile(Piece.Section, *Profile, Kit ? *Kit : NoKit, Options);
				KeepStraight(Street, Piece);
				BendOnto(Piece, Street.Output);
			}
		}
		return Dressed;
	}

	TArray<FDreamCityCornerPiece> CornerPieces(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes, const TMap<int32, TArray<int32>>& Signalled)
	{
		FDreamCityJunctionRules Rules;
		Rules.Signalled = Signalled;
		return CornerPieces(Layout, Classes, Rules);
	}

	FDreamCityJunctionRules JunctionRulesOf(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes)
	{
		using namespace DreamCityStreetProfilesPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		TArray<FDreamCityLaneRule> Lanes;
		Lanes.SetNum(Layout.Traffic.Lanes.Num());
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			const int32 SubEdge = Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
			if (const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge))
			{
				Lanes[Lane].bFreeway = Class->Street.bControlled;
				Lanes[Lane].Control = Class->Street.Control;
				Lanes[Lane].Rank = Class->Street.Rank;
			}
			Lanes[Lane].bRing = Network.SubEdges.IsValidIndex(SubEdge) && Network.SubEdges[SubEdge].bRoundabout;
		}
		return JunctionRules(Layout.Traffic, Lanes, Layout.JunctionControls);
	}

	TArray<FDreamCityCornerPiece> CornerPieces(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes, const FDreamCityJunctionRules& Rules)
	{
		using namespace DreamCityStreetProfilesPrivate;
		const TMap<int32, TArray<int32>>& Signalled = Rules.Signalled;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;

		// Each road's lanes, by its sub-edge: those arriving by a corner tell where traffic comes in beside it.
		TMap<FDreamCityId, TArray<int32>> LanesOf;
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			LanesOf.FindOrAdd(Layout.Traffic.Lanes[Lane].SubEdge).Add(Lane);
		}
		// The lanes of a road that come into the node and end nearer the corner's kerb than the road's other kerb.
		const auto ArrivingBy = [&](const int32 SubEdge, const int32 Node, const FVector2D& Near, const FVector2D& Far)
		{
			int32 Count = 0;
			if (const TArray<int32>* Lanes = LanesOf.Find(Network.SubEdges[SubEdge].Id))
			{
				for (const int32 Index : *Lanes)
				{
					const FDreamCityLane& Lane = Layout.Traffic.Lanes[Index];
					if (Lane.ToNode == Node && !Lane.Points.IsEmpty())
					{
						const FVector2D End(Lane.Points.Last());
						Count += FVector2D::DistSquared(End, Near) < FVector2D::DistSquared(End, Far) ? 1 : 0;
					}
				}
			}
			return Count;
		};
		const auto RankOf = [&Network, &Classes](const int32 SubEdge)
		{
			const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge);
			return Class ? Class->Street.Rank : 1;
		};

		// How long each road runs between its junctions' crossings, as its street piece is: road.length there. A road the city
		// has no class for, or no piece of -- its junctions' crossings meet, nothing of it between them -- none.
		TMap<int32, double> RoadLengths;
		const auto RoadLength = [&Layout, &Network, &Classes, &RoadLengths](const int32 SubEdge)
		{
			if (const double* Known = RoadLengths.Find(SubEdge))
			{
				return *Known;
			}
			FDreamCityStreetPiece Road;
			const FDreamCityRoadClass* Class = DreamCityStreetProfilesPrivate::ClassOf(Network, Classes, SubEdge);
			const double Length = Class && DreamCity::StreetPiece(Layout, SubEdge, *Class, false, Road) ? Road.Section.Length : 0.0;
			RoadLengths.Add(SubEdge, Length);
			return Length;
		};

		TArray<FDreamCityCornerPiece> Out;
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			const TArray<int32>* LegLinks = Streets.LegLinks.IsValidIndex(Node) ? &Streets.LegLinks[Node] : nullptr;
			if (Junction.bMerge || Junction.Kerbs.IsEmpty() || !LegLinks)
			{
				continue;
			}
			const FDreamCityNode& At = Network.Nodes[Node];
			const double Z = At.Position.Z;
			const TArray<FVector> Cuts = JunctionCuts(Layout, Node);
			const auto FaceAt = [&Streets, Node, Z](const FVector2D& Point) { return Streets.FaceHeight(Node, Z, Point); };
			for (int32 Kerb = 0; Kerb < Junction.Kerbs.Num(); ++Kerb)
			{
				const TArray<FVector2D>& Line = Junction.Kerbs[Kerb];
				if (Line.Num() < 2)
				{
					continue;
				}
				// The kerb runs from one road's right cut end to the next road's left, with the face, counter-clockwise.
				const int32 LegI = Junction.Cuts.IndexOfByPredicate([&Line](const FDreamCityJunctionCut& Cut) { return Cut.Right.Equals(Line[0], 1e-3); });
				const int32 LegJ = Junction.Cuts.IndexOfByPredicate([&Line](const FDreamCityJunctionCut& Cut) { return Cut.Left.Equals(Line.Last(), 1e-3); });
				if (!LegLinks->IsValidIndex(LegI) || !LegLinks->IsValidIndex(LegJ))
				{
					continue;
				}
				const FDreamCityNodeLink& LinkI = At.Links[(*LegLinks)[LegI]];
				const FDreamCityNodeLink& LinkJ = At.Links[(*LegLinks)[LegJ]];
				if (!Network.SubEdges.IsValidIndex(LinkI.SubEdge) || !Network.SubEdges.IsValidIndex(LinkJ.SubEdge))
				{
					continue;
				}

				// At the heights its sidewalk is drawn at: the corner's ring, kerb and street line, graded between the cuts.
				TArray<FVector2D> Ring = Line;
				if (Junction.StreetLines.IsValidIndex(Kerb))
				{
					for (int32 Index = Junction.StreetLines[Kerb].Num() - 1; Index >= 0; --Index)
					{
						Ring.Add(Junction.StreetLines[Kerb][Index]);
					}
				}
				TArray<double> Heights;
				if (Ring.Num() >= 3)
				{
					Heights = GradedRingHeights(Ring, Cuts, FaceAt);
				}
				for (int32 Index = Heights.Num(); Index < Line.Num(); ++Index)
				{
					Heights.Add(FaceAt(Line[Index]));
				}

				// Run the other way, from the next road's cut back to the first's: the face is then on its left and the sidewalk on
				// its right, as a street piece's right sidewalk is.
				FDreamCityCornerPiece Corner;
				Corner.Node = Node;
				Corner.Corner = Kerb;
				Corner.First = LinkJ.SubEdge;
				Corner.Last = LinkI.SubEdge;
				FDreamCityStreetPiece& Piece = Corner.Piece;
				Piece.SubEdge = Corner.First;
				for (int32 Index = Line.Num() - 1; Index >= 0; --Index)
				{
					const FVector Point(Line[Index], Heights[Index]);
					const double Station = Piece.Points.IsEmpty() ? 0.0 : Piece.Stations.Last() + FVector2D::Distance(FVector2D(Piece.Points.Last()), Line[Index]);
					if (!Piece.Points.IsEmpty() && Station - Piece.Stations.Last() <= SameStation)
					{
						continue;
					}
					Piece.Points.Add(Point);
					Piece.Stations.Add(Station);
				}
				const double Length = Piece.Stations.Last();
				if (Piece.Points.Num() < 2 || Length <= SameStation)
				{
					continue;
				}
				const FDreamCitySubEdge& First = Network.SubEdges[Corner.First];
				const FDreamCitySubEdge& Last = Network.SubEdges[Corner.Last];
				// A corner by a road with no sidewalk on it has nothing to stand on.
				const double Sidewalk = FMath::Max(FMath::Min(First.Sidewalk, Last.Sidewalk), 0.0);
				if (Sidewalk <= 0.0)
				{
					continue;
				}
				Piece.Right = Sidewalk;
				// Past its ends, along the kerbs of the roads it meets there.
				Piece.Before = DreamCityStreetProfilesPrivate::KerbAway(First, Node, Piece.Points[0]);
				Piece.After = DreamCityStreetProfilesPrivate::KerbAway(Last, Node, Piece.Points.Last());

				// How wide the corner opens between its roads, by the ways they leave the node, as the junction measured it from
				// the kerb's one road round to the next; all the way round a dead end.
				double Opening = FMath::Fmod(LinkJ.Angle - LinkI.Angle + 4.0 * UE_DOUBLE_PI, 2.0 * UE_DOUBLE_PI);
				Opening = LegI == LegJ || Opening <= UE_DOUBLE_KINDA_SMALL_NUMBER ? 2.0 * UE_DOUBLE_PI : Opening;

				FDreamCityRoadSection& Section = Piece.Section;
				Section.Id = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(At.Id).Text(TEXT("corner")).Id(First.Id).Id(Last.Id).Build();
				// As the fields see it, the higher-ranked of its two roads, as its profile is.
				Section.Class = RankOf(Corner.Last) > RankOf(Corner.First) ? Last.Class : First.Class;
				Section.Layer = First.Layer;
				Section.Seed = SeedFor(Layout.SeedRoot, Section.Id);
				Section.Width = Sidewalk;
				Section.Length = Length;
				Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
				Section.Right = Sidewalk;
				Section.Kerb = Layout.Streets.CornerKerb(Network, Node);
				Section.Values.Add(CornerValues::Length, Length);
				Section.Values.Add(CornerValues::Sidewalk, Sidewalk);
				Section.Values.Add(CornerValues::Legs, Junction.Cuts.Num());
				// Which corner it is, by its first road's place round the junction.
				Section.Values.Add(CornerValues::Number, LegI);
				Section.Values.Add(CornerValues::Signals, Signalled.Contains(Node) ? 1.0 : 0.0);
				Section.Values.Add(CornerValues::Angle, FMath::RadiansToDegrees(Opening));
				Section.Values.Add(CornerValues::FirstRank, RankOf(Corner.First));
				Section.Values.Add(CornerValues::LastRank, RankOf(Corner.Last));
				const FDreamCityJunctionCut& CutI = Junction.Cuts[LegI];
				const FDreamCityJunctionCut& CutJ = Junction.Cuts[LegJ];
				Section.Values.Add(CornerValues::FirstIn, ArrivingBy(Corner.First, Node, CutJ.Left, CutJ.Right));
				Section.Values.Add(CornerValues::LastIn, ArrivingBy(Corner.Last, Node, CutI.Right, CutI.Left));
				const auto Titled = [&Network](const FDreamCitySubEdge& Road)
				{
					return Network.ParentEdges.IsValidIndex(Road.ParentIndex) && !Network.ParentEdges[Road.ParentIndex].Title.IsEmpty() ? 1.0 : 0.0;
				};
				Section.Values.Add(CornerValues::FirstTitled, Titled(First));
				Section.Values.Add(CornerValues::LastTitled, Titled(Last));
				// How each road comes in: by lights, else as the junction's rule has it, by the junction it comes from.
				const auto ControlOf = [&Rules, &Signalled, Node](const FDreamCitySubEdge& Road)
				{
					if (Signalled.Contains(Node))
					{
						return 3.0;
					}
					const int32 From = Road.StartNode == Node ? Road.EndNode : Road.StartNode;
					switch (Rules.ApproachOf(Node, From))
					{
					case EDreamCityApproach::Stop: return 2.0;
					case EDreamCityApproach::Yield: return 1.0;
					default: return 0.0;
					}
				};
				Section.Values.Add(CornerValues::FirstControl, ControlOf(First));
				Section.Values.Add(CornerValues::LastControl, ControlOf(Last));
				// Where traffic coming in by each road is shown which way leads where: its class says so, it comes in by the
				// corner, and the junction has three roads or more.
				const auto Directed = [&Network, &Classes, &Junction](const int32 SubEdge, const double In)
				{
					const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge);
					return Class && Class->Street.bDirections && In > 0.0 && Junction.Cuts.Num() >= 3 ? 1.0 : 0.0;
				};
				Section.Values.Add(CornerValues::FirstDirections, Directed(Corner.First, Section.Values[CornerValues::FirstIn]));
				Section.Values.Add(CornerValues::LastDirections, Directed(Corner.Last, Section.Values[CornerValues::LastIn]));
				Section.Values.Add(CornerValues::FirstLength, RoadLength(Corner.First));
				Section.Values.Add(CornerValues::LastLength, RoadLength(Corner.Last));
				// A row of posts along its kerb where either road's class says so, round a corner of a junction of three roads
				// or more that traffic turns round: not along the straight kerb across from a road ending on another, nor round
				// a bend or a dead end.
				const auto Posted = [&Network, &Classes](const int32 SubEdge)
				{
					const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge);
					return Class && Class->Street.bCornerPosts;
				};
				const bool bTurns = FMath::RadiansToDegrees(Opening) < PostsMostAngle;
				Section.Values.Add(CornerValues::Posts, Junction.Cuts.Num() >= 3 && bTurns && (Posted(Corner.First) || Posted(Corner.Last)) ? 1.0 : 0.0);
				Out.Add(MoveTemp(Corner));
			}
		}
		return Out;
	}

	TArray<FDreamCityDressedStreet> DressCorners(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		static const FDreamCityKit NoKit;
		const FDreamCityNetwork& Network = Layout.Network;

		// The corner profile a class names, if the city holds it.
		const auto CornersOf = [&ProfileOf](const FDreamCityRoadClass* Class) -> const FDreamCityGrammarIR*
		{
			const FDreamCityGrammarIR* Profile = Class && !Class->Corners.IsNone() ? ProfileOf(Class->Corners) : nullptr;
			return Profile && Profile->bProfile && Profile->bCorner ? Profile : nullptr;
		};
		bool bAny = false;
		for (const FDreamCityRoadClass& Class : Classes)
		{
			bAny |= CornersOf(&Class) != nullptr;
		}
		if (!bAny)
		{
			return {};
		}

		// How the junctions are run, as the traffic will find them: lights, and where there are none who gives way.
		const TArray<FDreamCityCornerPiece> Corners = CornerPieces(Layout, Classes, JunctionRulesOf(Layout, Classes));

		// What dresses each corner, found here, so the corners can be dressed on any thread: the higher-ranked road's class's
		// profile, of those that name one.
		struct FWork
		{
			int32 Corner = INDEX_NONE;
			const FDreamCityGrammarIR* Profile = nullptr;
			const FDreamCityKit* Kit = nullptr;
		};
		TArray<FWork> Work;
		for (int32 Index = 0; Index < Corners.Num(); ++Index)
		{
			const FDreamCityRoadClass* Chosen = nullptr;
			for (const int32 SubEdge : { Corners[Index].First, Corners[Index].Last })
			{
				const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge);
				if (CornersOf(Class) && (!Chosen || Class->Street.Rank > Chosen->Street.Rank
					|| (Class->Street.Rank == Chosen->Street.Rank && Class->Name.ToString() < Chosen->Name.ToString())))
				{
					Chosen = Class;
				}
			}
			if (const FDreamCityGrammarIR* Profile = CornersOf(Chosen))
			{
				const FDreamCityKit* Kit = KitOf(Profile->Kit);
				Work.Add({ Index, Profile, Kit ? Kit : &NoKit });
			}
		}

		TArray<FDreamCityDressedStreet> Dressed;
		Dressed.SetNum(Work.Num());
		ParallelFor(Work.Num(), [&Corners, &Work, &Dressed, &Options](const int32 Index)
		{
			const FWork& Each = Work[Index];
			const FDreamCityCornerPiece& Corner = Corners[Each.Corner];
			FDreamCityDressedStreet& Street = Dressed[Index];
			Street.Source = EDreamCityDressingSource::Corner;
			Street.SubEdge = Corner.First;
			Street.Node = Corner.Node;
			Street.LastSubEdge = Corner.Last;
			Street.Profile = Each.Profile->Name;
			Street.Output = Grammar::ExpandProfile(Corner.Piece.Section, *Each.Profile, *Each.Kit, Options);
			// Each point by the road whose end it stands nearer, along the kerb, before it is bent round the corner.
			const double Half = Corner.Piece.Section.Length * 0.5;
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				Street.PointRoads.Add(Point.Transform.GetLocation().Y < Half ? Corner.First : Corner.Last);
			}
			KeepStraight(Street, Corner.Piece);
			BendOnto(Corner.Piece, Street.Output);
		});
		return Dressed;
	}

	TArray<FDreamCityGorePiece> GorePieces(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes)
	{
		using namespace DreamCityStreetProfilesPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		const auto RankOf = [&Network, &Classes](const int32 SubEdge)
		{
			const FDreamCityRoadClass* Class = ClassOf(Network, Classes, SubEdge);
			return Class ? Class->Street.Rank : 1;
		};
		const auto NameOf = [&Network](const int32 SubEdge) { return Network.SubEdges[SubEdge].Class.ToString(); };
		TArray<FDreamCityGorePiece> Out;
		for (const FDreamCityGore& Gore : Gores(Layout))
		{
			FDreamCityGorePiece& Each = Out.AddDefaulted_GetRef();
			Each.Node = Gore.Node;
			// The road whose class's profile would dress it first: the higher-ranked, of two as high the class named first.
			const bool bFarFirst = RankOf(Gore.Far) > RankOf(Gore.Near) || (RankOf(Gore.Far) == RankOf(Gore.Near) && NameOf(Gore.Far) < NameOf(Gore.Near));
			Each.First = bFarFirst ? Gore.Far : Gore.Near;
			Each.Last = bFarFirst ? Gore.Near : Gore.Far;
			FDreamCityStreetPiece& Piece = Each.Piece;
			Piece.SubEdge = Each.First;
			Piece.Points = Gore.Middle();
			Piece.Stations = Gore.Stations();
			for (int32 Rib = 0; Rib < Piece.Points.Num(); ++Rib)
			{
				Piece.Widths.Add(FVector::Dist2D(Gore.Right[Rib], Gore.Left[Rib]));
			}
			Piece.Wide = Gore.Width();
			Piece.Right = Piece.Wide * 0.5;
			// On a deck the parapet across its nose stands on its last stretch.
			const double Length = FMath::Max(Gore.Length() - (Gore.bDecked ? DeckParapetThickness : 0.0), 0.0);

			const FDreamCityNode& At = Network.Nodes[Gore.Node];
			FDreamCityRoadSection& Section = Piece.Section;
			Section.Id = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(At.Id).Text(TEXT("gore")).Id(Network.SubEdges[Each.First].Id).Id(Network.SubEdges[Each.Last].Id).Build();
			Section.Class = Network.SubEdges[Each.First].Class;
			Section.Layer = At.Layer;
			Section.Seed = SeedFor(Layout.SeedRoot, Section.Id);
			Section.Width = Piece.Wide;
			Section.Length = Length;
			Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
			Section.Right = Piece.Right;
			// All of it paved as the roads are: nothing stands a kerb up on it.
			Section.RoadFrom = 0.0;
			Section.RoadTo = Piece.Wide;
			Section.Values.Add(GoreValues::Length, Length);
			Section.Values.Add(GoreValues::Width, Piece.Wide);
			Section.Values.Add(GoreValues::Angle, FMath::RadiansToDegrees(2.0 * FMath::Atan2(Piece.Wide * 0.5, FMath::Max(Gore.Length(), 1.0))));
			Section.Values.Add(GoreValues::Faced, Gore.bFaced ? 1.0 : 0.0);
			Section.Values.Add(GoreValues::Layer, At.Layer);
		}
		return Out;
	}

	TArray<FDreamCityDressedStreet> DressGores(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityStreetProfilesPrivate;
		static const FDreamCityKit NoKit;
		const FDreamCityNetwork& Network = Layout.Network;

		// The gore profile a class names, if the city holds it.
		const auto GoresOf = [&ProfileOf](const FDreamCityRoadClass* Class) -> const FDreamCityGrammarIR*
		{
			const FDreamCityGrammarIR* Profile = Class && !Class->Gores.IsNone() ? ProfileOf(Class->Gores) : nullptr;
			return Profile && Profile->bProfile && Profile->bGore ? Profile : nullptr;
		};
		if (!Classes.ContainsByPredicate([&GoresOf](const FDreamCityRoadClass& Class) { return GoresOf(&Class) != nullptr; }))
		{
			return {};
		}
		const TArray<FDreamCityGorePiece> Pieces = GorePieces(Layout, Classes);

		// What dresses each gore: the higher-ranked road's class's profile, of those that name one.
		struct FWork
		{
			int32 Piece = INDEX_NONE;
			int32 SubEdge = INDEX_NONE;
			const FDreamCityGrammarIR* Profile = nullptr;
			const FDreamCityKit* Kit = nullptr;
		};
		TArray<FWork> Work;
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			// First's class before Last's: GorePieces put the one that would dress it first.
			for (const int32 SubEdge : { Pieces[Index].First, Pieces[Index].Last })
			{
				if (const FDreamCityGrammarIR* Profile = GoresOf(ClassOf(Network, Classes, SubEdge)))
				{
					const FDreamCityKit* Kit = KitOf(Profile->Kit);
					Work.Add({ Index, SubEdge, Profile, Kit ? Kit : &NoKit });
					break;
				}
			}
		}

		TArray<FDreamCityDressedStreet> Dressed;
		Dressed.SetNum(Work.Num());
		ParallelFor(Work.Num(), [&Pieces, &Work, &Dressed, &Options](const int32 Index)
		{
			const FWork& Each = Work[Index];
			const FDreamCityGorePiece& Gore = Pieces[Each.Piece];
			FDreamCityDressedStreet& Street = Dressed[Index];
			Street.Source = EDreamCityDressingSource::Gore;
			Street.SubEdge = Each.SubEdge;
			Street.LastSubEdge = Each.SubEdge == Gore.First ? Gore.Last : Gore.First;
			Street.GoreNode = Gore.Node;
			Street.Profile = Each.Profile->Name;
			Street.Output = Grammar::ExpandProfile(Gore.Piece.Section, *Each.Profile, *Each.Kit, Options);
			KeepStraight(Street, Gore.Piece);
			BendOnto(Gore.Piece, Street.Output);
		});
		return Dressed;
	}

	TArray<FDreamCityWire> HangWires(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityDressedStreet> Streets)
	{
		const FDreamCityNetwork& Network = Layout.Network;

		// Each piece's lines: the points tagged as a wire's, by the rest of their tags and by the metre across the piece they
		// stand at, in the order they stand along it.
		struct FLine
		{
			int32 Piece = INDEX_NONE;
			FName Name;
			TArray<TPair<double, FVector>> Points;
		};
		TArray<FLine> Lines;
		TMap<TTuple<int32, FName, int32>, int32> LineOf;
		for (int32 Piece = 0; Piece < Streets.Num(); ++Piece)
		{
			// Ground dressed by a grammar of its own hangs none: it lies along no street.
			const FDreamCityDressedStreet& Street = Streets[Piece];
			if (Street.IsGround())
			{
				continue;
			}
			for (int32 Index = 0; Index < Street.Output.Points.Num(); ++Index)
			{
				const FDreamCityGrammarPoint& Point = Street.Output.Points[Index];
				if (!Point.Tags.Contains(PointTags::Wire))
				{
					continue;
				}
				TArray<FString> Others;
				for (const FName& Tag : Point.Tags)
				{
					if (Tag != PointTags::Wire)
					{
						Others.Add(Tag.ToString());
					}
				}
				Others.Sort();
				const FName Name(FString::Join(Others, TEXT(" ")));
				const int32 Across = Street.PointAcross.IsValidIndex(Index) ? FMath::RoundToInt32(Street.PointAcross[Index] / 100.0) : 0;
				const TTuple<int32, FName, int32> Key(Piece, Name, Across);
				const int32* Found = LineOf.Find(Key);
				const int32 Line = Found ? *Found : Lines.Num();
				if (!Found)
				{
					LineOf.Add(Key, Line);
					Lines.Add({ Piece, Name, {} });
				}
				Lines[Line].Points.Emplace(Street.PointAlong.IsValidIndex(Index) ? Street.PointAlong[Index] : 0.0, Point.Transform.GetLocation());
			}
		}

		TArray<FDreamCityWire> Out;
		const FDreamCityCeilings Ceilings = DreamCity::Ceilings(Layout);
		const auto Hang = [&Out, &Ceilings](const FVector& From, const FVector& To, const FName Line)
		{
			const double Span = FVector::Dist(From, To);
			if (Span <= 1.0 || Span > Wires::MaxSpan)
			{
				return false;
			}
			FDreamCityWire Wire;
			Wire.From = From;
			Wire.To = To;
			Wire.Line = Line;
			Wire.Sag = Span * Wires::Sag;
			// None through what is over the street, or just under it.
			const int32 Steps = FMath::CeilToInt32(Span / Wires::CeilingStep);
			for (int32 Step = 0; !Ceilings.IsEmpty() && Step <= Steps; ++Step)
			{
				if (Ceilings.Holds(Wire.At(double(Step) / Steps)))
				{
					return false;
				}
			}
			Out.Add(Wire);
			return true;
		};

		// Along each piece, one point to the next.
		for (FLine& Line : Lines)
		{
			Line.Points.StableSort([](const TPair<double, FVector>& A, const TPair<double, FVector>& B) { return A.Key < B.Key; });
			for (int32 Index = 0; Index + 1 < Line.Points.Num(); ++Index)
			{
				Hang(Line.Points[Index].Value, Line.Points[Index + 1].Value, Line.Name);
			}
		}

		// Each line's ends, each at the junction it lies towards: a road's first end at the node nearer it than the last, a
		// corner's both at its own.
		struct FEnd
		{
			int32 Line = INDEX_NONE;
			int32 Node = INDEX_NONE;
			FVector Where = FVector::ZeroVector;
		};
		TArray<FEnd> Ends;
		const auto NodeAt = [&Network](const int32 Node)
		{
			return FVector2D(Network.Nodes[Node].Position);
		};
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			const FLine& Line = Lines[Index];
			const FDreamCityDressedStreet& Street = Streets[Line.Piece];
			const FVector First = Line.Points[0].Value;
			const FVector Last = Line.Points.Last().Value;
			if (Street.IsCorner() || Street.IsGore())
			{
				const int32 Node = Street.IsCorner() ? Street.Node : Street.GoreNode;
				Ends.Add({ Index, Node, First });
				Ends.Add({ Index, Node, Last });
				continue;
			}
			if (!Network.SubEdges.IsValidIndex(Street.SubEdge))
			{
				continue;
			}
			int32 A = Network.SubEdges[Street.SubEdge].StartNode;
			int32 B = Network.SubEdges[Street.SubEdge].EndNode;
			if (!Network.Nodes.IsValidIndex(A) || !Network.Nodes.IsValidIndex(B))
			{
				continue;
			}
			if (FVector2D::Distance(FVector2D(First), NodeAt(A)) + FVector2D::Distance(FVector2D(Last), NodeAt(B))
				> FVector2D::Distance(FVector2D(First), NodeAt(B)) + FVector2D::Distance(FVector2D(Last), NodeAt(A)))
			{
				Swap(A, B);
			}
			Ends.Add({ Index, A, First });
			Ends.Add({ Index, B, Last });
		}

		// Across each junction, the nearest ends of a line on two pieces that meet there, each end once.
		struct FJoin
		{
			int32 A = INDEX_NONE;
			int32 B = INDEX_NONE;
			double Distance = 0.0;
		};
		TArray<FJoin> Joins;
		for (int32 A = 0; A < Ends.Num(); ++A)
		{
			for (int32 B = A + 1; B < Ends.Num(); ++B)
			{
				const FLine& LineA = Lines[Ends[A].Line];
				const FLine& LineB = Lines[Ends[B].Line];
				if (Ends[A].Node != Ends[B].Node || LineA.Piece == LineB.Piece || LineA.Name != LineB.Name)
				{
					continue;
				}
				const double Distance = FVector::Dist(Ends[A].Where, Ends[B].Where);
				if (Distance <= Wires::MaxSpan)
				{
					Joins.Add({ A, B, Distance });
				}
			}
		}
		Joins.StableSort([](const FJoin& A, const FJoin& B) { return A.Distance < B.Distance; });
		TArray<bool> Used;
		Used.Init(false, Ends.Num());
		for (const FJoin& Join : Joins)
		{
			if (!Used[Join.A] && !Used[Join.B] && Hang(Ends[Join.A].Where, Ends[Join.B].Where, Lines[Ends[Join.A].Line].Name))
			{
				Used[Join.A] = true;
				Used[Join.B] = true;
			}
		}
		return Out;
	}
}
