// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrafficDrawingComponent.h"

#include "DebugRenderSceneProxy.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityTransit.h"
#include "Engine/CollisionProfile.h"
#include "SceneView.h"

namespace DreamCityTrafficDrawingComponentPrivate
{
	// Muted, yet seen on asphalt and on a crossing's white: lanes a slate blue, the ways through the junctions a paler one,
	// the walkways a sage green, a darker one over the crossings, the parking spots a dusty violet; the rail lines' tracks a
	// warm grey, their stations an amber.
	const FColor LaneColour(100, 130, 180);
	const FColor MovementColour(124, 148, 196);
	const FColor UTurnColour(184, 144, 96);
	const FColor StopColour(190, 92, 80);
	const FColor WalkColour(112, 156, 104);
	const FColor CrossingColour(84, 124, 80);
	const FColor ParkingColour(150, 128, 166);
	const FColor TrackColour(150, 140, 128);
	const FColor StationColour(196, 156, 92);

	/** Above the street, so the lines do not sink into it, cm. */
	constexpr double Lift = 30.0;

	FVector Up(const FVector& Point)
	{
		return Point + FVector(0.0, 0.0, Lift);
	}

	class FTrafficSceneProxy final : public FDebugRenderSceneProxy
	{
	public:
		explicit FTrafficSceneProxy(const UDreamCityTrafficDrawingComponent* Component)
			: FDebugRenderSceneProxy(Component)
		{
			// Its words -- the stations' names -- in the editor's viewports, as its lines are.
			ViewFlagName = TEXT("Editor");
			ViewFlagIndex = uint32(FEngineShowFlags::FindIndexByName(*ViewFlagName));
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bDynamicRelevance = true;
			Result.bSeparateTranslucency = Result.bNormalTranslucency = true;
			return Result;
		}

		void AddPolyline(TConstArrayView<FVector> Points, const FColor& Colour, const float Thickness)
		{
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				Lines.Emplace(Up(Points[Index - 1]), Up(Points[Index]), Colour, Thickness);
			}
		}
	};
}

UDreamCityTrafficDrawingComponent::UDreamCityTrafficDrawingComponent()
{
	bIsEditorOnly = true;
	bHiddenInGame = true;
	SetGenerateOverlapEvents(false);
	// Lines to look at, nothing to hit: no body in the physics scene.
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimaryComponentTick.bCanEverTick = false;
}

void UDreamCityTrafficDrawingComponent::Refresh()
{
	UpdateBounds();
	MarkRenderStateDirty();
}

FBoxSphereBounds UDreamCityTrafficDrawingComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	const ADreamCityActor* City = Cast<ADreamCityActor>(GetOwner());
	if (City && City->City && City->City->Bounds.IsValid)
	{
		return FBoxSphereBounds(City->City->Bounds.ExpandBy(FVector(1000.0)));
	}
	return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector(100.0), 100.0);
}

FDebugRenderSceneProxy* UDreamCityTrafficDrawingComponent::CreateDebugSceneProxy()
{
	using namespace DreamCityTrafficDrawingComponentPrivate;
	const ADreamCityActor* City = Cast<ADreamCityActor>(GetOwner());
#if WITH_EDITORONLY_DATA
	const bool bShown = City && City->bShowTraffic;
#else
	const bool bShown = false;
#endif
	if (!bShown || !City->City)
	{
		return nullptr;
	}
	const FDreamCityTraffic& Traffic = City->City->Traffic;
	FTrafficSceneProxy* Proxy = new FTrafficSceneProxy(this);
	for (const FDreamCityLane& Lane : Traffic.Lanes)
	{
		if (Lane.Points.Num() < 2)
		{
			continue;
		}
		Proxy->AddPolyline(Lane.Points, LaneColour, 2.0f);
		// Which way it runs, at its end.
		const FVector End = Lane.Points.Last();
		const FVector Back = Lane.Points[Lane.Points.Num() - 2];
		const FVector Direction = (End - Back).GetSafeNormal();
		Proxy->ArrowLines.Emplace(Up(End - Direction * FMath::Min(400.0, FVector::Dist(End, Back))), Up(End), LaneColour, 120.0f);
		// Where it stops: across the lane, the crossing and the gap before the junction.
		if (Lane.StopBack >= 0.0f)
		{
			const FVector Side = FVector::CrossProduct(Direction, FVector::UpVector) * (Lane.Width * 0.4);
			const FVector Stop = End - Direction * Lane.StopBack;
			Proxy->Lines.Emplace(Up(Stop - Side), Up(Stop + Side), StopColour, 3.0f);
		}
	}
	for (const FDreamCityMovement& Movement : Traffic.Movements)
	{
		Proxy->AddPolyline(Traffic.PathOf(Movement), Movement.Turn == EDreamCityTurn::UTurn ? UTurnColour : MovementColour, 1.5f);
	}
	for (const FDreamCityWalkway& Walk : Traffic.Walkways)
	{
		const bool bCrossing = Walk.Kind == EDreamCityWalkwayKind::Crossing;
		Proxy->AddPolyline(Walk.Points, bCrossing ? CrossingColour : WalkColour, bCrossing ? 2.0f : 1.5f);
	}
	// Each parking spot's outline, a little inside it, and the way a car parked there faces.
	for (const FDreamCityParkingSpot& Spot : Traffic.Parking)
	{
		const FVector Along = Spot.Direction * (Spot.Length * 0.45);
		const FVector Across = FVector::CrossProduct(Spot.Direction, FVector::UpVector) * (Spot.Width * 0.4);
		const FVector Corners[] = { Spot.Location - Along - Across, Spot.Location + Along - Across, Spot.Location + Along + Across, Spot.Location - Along + Across, Spot.Location - Along - Across };
		Proxy->AddPolyline(Corners, ParkingColour, 1.5f);
		Proxy->ArrowLines.Emplace(Up(Spot.Location - Along * 0.5), Up(Spot.Location + Along * 0.5), ParkingColour, 60.0f);
	}
	// Each rail line's tracks, their middles at its points, and the way the line is drawn; each station's stretch of it, out
	// to its platforms' far edges.
	const FDreamCityTransit& Transit = City->City->Transit;
	for (const FDreamCityRail& Line : Transit.Lines)
	{
		if (Line.Points.Num() < 2)
		{
			continue;
		}
		TArray<double> Alongs;
		double Walked = 0.0;
		for (int32 Index = 0; Index < Line.Points.Num() + (Line.bLoop ? 1 : 0); ++Index)
		{
			Walked += Index > 0 ? FVector::Dist(Line.Points[Index - 1], Line.Points[Index % Line.Points.Num()]) : 0.0;
			Alongs.Add(Walked);
		}
		for (int32 Track = 0; Track < Line.Tracks; ++Track)
		{
			TArray<FVector> Points;
			for (const double At : Alongs)
			{
				Points.Add(DreamCity::Transit::OffsetAt(Line, At, DreamCity::Transit::TrackOffset(Line, Track)));
			}
			Proxy->AddPolyline(Points, TrackColour, 2.0f);
		}
		FVector Direction;
		const FVector Start = DreamCity::Transit::PointAt(Line, 0.0, &Direction);
		Proxy->ArrowLines.Emplace(Up(Start), Up(Start + Direction * 600.0), TrackColour, 160.0f);
	}
	for (const FDreamCityStation& Station : Transit.Stations)
	{
		if (!Transit.Lines.IsValidIndex(Station.Line))
		{
			continue;
		}
		const FDreamCityRail& Line = Transit.Lines[Station.Line];
		const double Out = Line.Width * 0.5 + Line.PlatformWidth;
		TArray<FVector> Left;
		TArray<FVector> Right;
		constexpr int32 Steps = 8;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const double At = Station.Along + Line.Platform * (double(Step) / Steps - 0.5);
			Left.Add(DreamCity::Transit::OffsetAt(Line, At, -Out));
			Right.Add(DreamCity::Transit::OffsetAt(Line, At, Out));
		}
		Proxy->AddPolyline(Left, StationColour, 2.5f);
		Proxy->AddPolyline(Right, StationColour, 2.5f);
		Proxy->Lines.Emplace(Up(Left[0]), Up(Right[0]), StationColour, 2.5f);
		Proxy->Lines.Emplace(Up(Left.Last()), Up(Right.Last()), StationColour, 2.5f);
		const FVector Middle = DreamCity::Transit::PointAt(Line, Station.Along);
		Proxy->Texts.Emplace(Station.Name.ToString(), Up(Middle) + FVector(0.0, 0.0, 300.0), StationColour);
	}
	return Proxy;
}
