// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlotActor.h"

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityPlotComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace DreamCityPlotActorPrivate
{
	/** The points of a polyline less those that lie on the line between their neighbours: the engine cuts every segment of
	 *  a spline in two at least, and a footprint wants its corners. */
	void DropStraightPoints(TArray<FVector>& Points)
	{
		constexpr double Straight = 0.05;
		TArray<FVector> Kept;
		for (const FVector& Point : Points)
		{
			while (Kept.Num() >= 2 && FMath::PointDistToSegment(Kept.Last(), Kept[Kept.Num() - 2], Point) <= Straight)
			{
				Kept.Pop();
			}
			Kept.Add(Point);
		}
		Points = MoveTemp(Kept);
	}
}

ADreamCityPlotActor::ADreamCityPlotActor()
{
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
	// A box has no curve; a spline plot starts with the box's corners (ShapeChanged).
	Spline->ClearSplinePoints(false);
	Spline->SetClosedLoop(true, false);
	Spline->bDrawDebug = false;
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// A city reads its plots whole: in a partitioned world they are always loaded.
	bIsSpatiallyLoaded = false;
	Outline = CreateEditorOnlyDefaultSubobject<UDreamCityPlotComponent>(TEXT("Outline"));
	if (Outline)
	{
		Outline->SetupAttachment(Spline);
	}
#endif
}

ADreamCityPlotActor* ADreamCityPlotActor::FindByStory(const UObject* WorldContextObject, const FName InStory)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World || InStory.IsNone())
	{
		return nullptr;
	}
	ADreamCityPlotActor* Found = nullptr;
	for (TActorIterator<ADreamCityPlotActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		// The first by name, so which one a story finds never depends on the order the level holds them in.
		if (It->Story == InStory && (!Found || It->GetPathName() < Found->GetPathName()))
		{
			Found = *It;
		}
	}
	return Found;
}

TArray<FVector2D> ADreamCityPlotActor::GetFootprint(double& OutBaseZ) const
{
	TArray<FVector> Corners;
	if (IsClaimed() && !bReshapes)
	{
		const FTransform Where = GetActorTransform();
		for (const FVector2D& Point : LotOutline)
		{
			Corners.Add(Where.TransformPosition(FVector(Point.X, Point.Y, 0)));
		}
	}
	else if (Shape == EDreamCityPlotShape::Spline)
	{
		if (Spline && Spline->GetNumberOfSplinePoints() >= 3)
		{
			// Within 10 cm of the curve, as a spline a city reads as a road is.
			Spline->ConvertSplineToPolyLine(ESplineCoordinateSpace::World, 100.0f, Corners);
			// Closed on its first point, so that the straight run across it is seen as one; the repeat goes after.
			if (Corners.Num() > 1 && !Corners.Last().Equals(Corners[0], 0.01))
			{
				const FVector First = Corners[0];
				Corners.Add(First);
			}
			DreamCityPlotActorPrivate::DropStraightPoints(Corners);
			if (Corners.Num() > 1)
			{
				Corners.Pop();
			}
		}
	}
	else
	{
		const FTransform Where = GetActorTransform();
		const double X = FMath::Abs(Extent.X);
		const double Y = FMath::Abs(Extent.Y);
		for (const FVector& Corner : { FVector(-X, -Y, 0), FVector(X, -Y, 0), FVector(X, Y, 0), FVector(-X, Y, 0) })
		{
			Corners.Add(Where.TransformPosition(Corner));
		}
	}
	TArray<FVector2D> Ring;
	OutBaseZ = GetActorLocation().Z;
	if (Corners.Num() >= 3)
	{
		OutBaseZ = TNumericLimits<double>::Max();
		for (const FVector& Corner : Corners)
		{
			Ring.Emplace(Corner.X, Corner.Y);
			OutBaseZ = FMath::Min(OutBaseZ, Corner.Z);
		}
	}
	return Ring;
}

FName ADreamCityPlotActor::GetLandmarkName() const
{
	return FName(*FString::Printf(TEXT("Plot-%s"), *PlotId.ToString(EGuidFormats::Digits)));
}

FString ADreamCityPlotActor::GetCaption() const
{
	const FString Label = GetActorNameOrLabel();
	const FString Named = Story.IsNone() ? Label : FString::Printf(TEXT("%s [%s]"), *Label, *Story.ToString());
	if (!IsClaimed())
	{
		return Named;
	}
	if (bReshapes)
	{
		return Named + (LotState == EDreamCityLotState::Gone ? TEXT(" - its lot is gone") : TEXT(" - reshaped lot"));
	}
	switch (LotState)
	{
	case EDreamCityLotState::Gone:
		return Named + TEXT(" - its lot is gone");
	case EDreamCityLotState::Released:
		return Named + TEXT(" - its lot is not claimed any more");
	default:
		return Named + TEXT(" - claimed lot");
	}
}

bool ADreamCityPlotActor::Serves(const ADreamCityActor* Candidate) const
{
	if (!Candidate)
	{
		return true;
	}
	if (!City.IsNull())
	{
		return City.Get() == Candidate;
	}
	return Candidate->GetLevel() == GetLevel();
}

void ADreamCityPlotActor::FollowLot(const UDreamCityData& Data, const bool bClaimedNow)
{
	if (!IsClaimed())
	{
		return;
	}
	const int32 Found = Data.FindLotOrFollowed(ClaimedLot);
	// A plot reshaping its lot is where the hand put it: it only says whether the lot is still made.
	if (bReshapes)
	{
		const EDreamCityLotState Now = Found != INDEX_NONE ? EDreamCityLotState::Claimed : EDreamCityLotState::Gone;
		if (Now != LotState)
		{
			Modify();
			LotState = Now;
#if WITH_EDITOR
			RefreshDrawing();
#endif
		}
		return;
	}
	EDreamCityLotState State = EDreamCityLotState::Gone;
	bool bPlace = false;
	FVector Location = GetActorLocation();
	FRotator Rotation = GetActorRotation();
	TArray<FVector2D> Ring;
	if (Found != INDEX_NONE)
	{
		const FDreamCityLot& Lot = Data.Lots[Found];
		State = bClaimedNow || Lot.Values.FindRef(DreamCity::LotValues::Claimed) == 1.0 ? EDreamCityLotState::Claimed : EDreamCityLotState::Released;
		if (State == EDreamCityLotState::Claimed && Lot.Polygon.Num() >= 3)
		{
			// The lot's centre, turned along the edge its polygon starts with: its front.
			const FVector2D Middle = DreamCityGeometry::Centroid(Lot.Polygon);
			const FVector2D Front = Lot.Polygon[1] - Lot.Polygon[0];
			const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Front.Y, Front.X));
			Location = FVector(Middle.X, Middle.Y, Lot.BaseZ);
			Rotation = FRotator(0.0, Yaw, 0.0);
			for (const FVector2D& Point : Lot.Polygon)
			{
				Ring.Add((Point - Middle).GetRotated(-Yaw));
			}
			bPlace = true;
		}
	}
	bool bChanged = State != LotState;
	if (bPlace)
	{
		bChanged |= !GetActorLocation().Equals(Location, 0.01) || !GetActorRotation().Equals(Rotation, 0.001) || Ring.Num() != LotOutline.Num();
		for (int32 Index = 0; !bChanged && Index < Ring.Num(); ++Index)
		{
			bChanged = !Ring[Index].Equals(LotOutline[Index], 0.01);
		}
	}
	if (!bChanged)
	{
		return;
	}
	Modify();
	LotState = State;
	if (bPlace)
	{
		LotOutline = MoveTemp(Ring);
		SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	}
#if WITH_EDITOR
	RefreshDrawing();
#endif
}

void ADreamCityPlotActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	EnsureOwnId();
}

void ADreamCityPlotActor::PostDuplicate(const EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	if (DuplicateMode != EDuplicateMode::Normal)
	{
		return;
	}
	// Duplicated alone, the plot is a new one, drawn: the claim stays with the plot it was copied from. An identity it still
	// shares with that one it gives up when it registers. In a world duplicated whole, or for play, it is the same plot.
	ClaimedLot = FDreamCityId();
	LotState = EDreamCityLotState::Claimed;
	LotOutline.Reset();
	bReshapes = false;
}

void ADreamCityPlotActor::EnsureOwnId()
{
	UWorld* World = GetWorld();
	if (IsTemplate() || !World)
	{
		return;
	}
	if (PlotId.IsValid())
	{
		// One made in this session that comes with an identity another plot holds is a copy by some other way than the
		// editor's, which never takes it along: a new plot. Of two loaded from disk, both keep theirs.
		bool bShared = false;
		if (!HasAnyFlags(RF_WasLoaded))
		{
			for (TActorIterator<ADreamCityPlotActor> It(World); It && !bShared; ++It)
			{
				bShared = *It != this && It->PlotId == PlotId;
			}
		}
		if (!bShared)
		{
			return;
		}
	}
	Modify();
	PlotId = FGuid::NewGuid();
}

#if WITH_EDITOR
void ADreamCityPlotActor::PostEditImport()
{
	Super::PostEditImport();
	// Pasted -- which is how the editor duplicates too -- the plot came without the original's identity and was given its
	// own when it registered, before its properties were in.
	EnsureOwnId();
}

void ADreamCityPlotActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.Property && Event.Property->GetFName() == GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Shape))
	{
		ShapeChanged();
	}
	RefreshDrawing();
}

void ADreamCityPlotActor::ShapeChanged()
{
	if (!Spline)
	{
		return;
	}
	Spline->Modify();
	if (Shape == EDreamCityPlotShape::Box)
	{
		Spline->ClearSplinePoints(true);
		return;
	}
	if (Spline->GetNumberOfSplinePoints() >= 3)
	{
		return;
	}
	// A curve starts as the box was.
	Spline->ClearSplinePoints(false);
	const double X = FMath::Abs(Extent.X);
	const double Y = FMath::Abs(Extent.Y);
	const FVector Corners[] = { FVector(-X, -Y, 0), FVector(X, -Y, 0), FVector(X, Y, 0), FVector(-X, Y, 0) };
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
}

void ADreamCityPlotActor::RefreshDrawing() const
{
#if WITH_EDITORONLY_DATA
	if (Outline)
	{
		Outline->Refresh();
	}
#endif
}
#endif
