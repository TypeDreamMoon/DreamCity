// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZoneActor.h"

#include "Components/SplineComponent.h"

namespace DreamCityZoneActorPrivate
{
	/** A square 50 m on a side, the shape a zone starts with. */
	constexpr double StartingHalf = 2500.0;

	/** Splits the curve between two input keys until each piece's midpoint lies within Tolerance of its chord. */
	void Divide(const USplineComponent& Spline, const float KeyA, const FVector& A, const float KeyB, const FVector& B, const double Tolerance, const int32 Depth, TArray<FVector>& Out)
	{
		const float KeyMiddle = (KeyA + KeyB) * 0.5f;
		const FVector Middle = Spline.GetLocationAtSplineInputKey(KeyMiddle, ESplineCoordinateSpace::World);
		if (Depth >= 12 || FMath::PointDistToSegment(Middle, A, B) <= Tolerance)
		{
			return;
		}
		Divide(Spline, KeyA, A, KeyMiddle, Middle, Tolerance, Depth + 1, Out);
		Out.Add(Middle);
		Divide(Spline, KeyMiddle, Middle, KeyB, B, Tolerance, Depth + 1, Out);
	}
}

ADreamCityZoneActor::ADreamCityZoneActor()
{
	using namespace DreamCityZoneActorPrivate;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
	Spline->ClearSplinePoints(false);
	const FVector Corners[] = { FVector(-StartingHalf, -StartingHalf, 0), FVector(StartingHalf, -StartingHalf, 0), FVector(StartingHalf, StartingHalf, 0), FVector(-StartingHalf, StartingHalf, 0) };
	for (const FVector& Corner : Corners)
	{
		Spline->AddSplinePoint(Corner, ESplineCoordinateSpace::Local, false);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Corners); ++Index)
	{
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Spline->SetClosedLoop(true, false);
	Spline->UpdateSpline();
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// A city reads its zones whole: in a partitioned world they are always loaded. A game never reads them.
	bIsSpatiallyLoaded = false;
	bIsEditorOnlyActor = true;
#endif
}

TArray<FVector2D> ADreamCityZoneActor::Outline(const double Tolerance) const
{
	using namespace DreamCityZoneActorPrivate;
	TArray<FVector> Points;
	const int32 Count = Spline ? Spline->GetNumberOfSplinePoints() : 0;
	// An outline is closed: the last point joins the first by the curve, or by a straight line if the spline has been left open.
	const int32 Segments = Spline && Spline->IsClosedLoop() ? Count : Count - 1;
	for (int32 Segment = 0; Segment < Segments; ++Segment)
	{
		const FVector A = Spline->GetLocationAtSplinePoint(Segment, ESplineCoordinateSpace::World);
		const FVector B = Spline->GetLocationAtSplinePoint((Segment + 1) % Count, ESplineCoordinateSpace::World);
		Points.Add(A);
		if (Spline->GetSplinePointType(Segment) != ESplinePointType::Linear)
		{
			Divide(*Spline, static_cast<float>(Segment), A, static_cast<float>(Segment + 1), B, Tolerance, 0, Points);
		}
	}
	if (Count > 0 && !Spline->IsClosedLoop())
	{
		Points.Add(Spline->GetLocationAtSplinePoint(Count - 1, ESplineCoordinateSpace::World));
	}
	TArray<FVector2D> Ring;
	Ring.Reserve(Points.Num());
	for (const FVector& Point : Points)
	{
		Ring.Add(FVector2D(Point));
	}
	return Ring;
}

void ADreamCityZoneActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (Spline)
	{
		Spline->GetOnSplineChanged().RemoveAll(this);
		Spline->GetOnSplineChanged().AddUObject(this, &ADreamCityZoneActor::SplineChanged);
		SplineChanged();
	}
}

void ADreamCityZoneActor::UnregisterAllComponents(const bool bForReregister)
{
	if (Spline)
	{
		Spline->GetOnSplineChanged().RemoveAll(this);
	}
	Super::UnregisterAllComponents(bForReregister);
}

#if WITH_EDITOR
void ADreamCityZoneActor::PostEditUndo()
{
	Super::PostEditUndo();
	// A point, a rule or the city put back is a change to the zone, and what it belonged to before is as much to be made
	// again as what it belongs to now: the city is said to have changed.
	FPropertyChangedEvent Event(FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, City)), EPropertyChangeType::ValueSet);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(this, Event);
}
#endif

void ADreamCityZoneActor::SplineChanged()
{
	if (Spline && !Spline->IsClosedLoop())
	{
		Spline->SetClosedLoop(true, true);
	}
}
