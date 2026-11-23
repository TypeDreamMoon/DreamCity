// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelSplines.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SplineComponent.h"
#include "DreamCityPaint.h"
#include "DreamCitySplineActor.h"
#include "Engine/Level.h"
#include "Engine/World.h"

namespace DreamCityLevelSplinesPrivate
{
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

	/** The spline as a polyline: its points, and between two that a curve joins, what it takes to keep within
	 *  Tolerance of the curve; a closed spline's first point is not repeated. */
	TArray<FVector> Polyline(const USplineComponent& Spline, const double Tolerance)
	{
		TArray<FVector> Points;
		const int32 Count = Spline.GetNumberOfSplinePoints();
		const int32 Segments = Spline.IsClosedLoop() ? Count : Count - 1;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const FVector A = Spline.GetLocationAtSplinePoint(Segment, ESplineCoordinateSpace::World);
			const FVector B = Spline.GetLocationAtSplinePoint((Segment + 1) % Count, ESplineCoordinateSpace::World);
			Points.Add(A);
			if (Spline.GetSplinePointType(Segment) != ESplinePointType::Linear)
			{
				Divide(Spline, static_cast<float>(Segment), A, static_cast<float>(Segment + 1), B, Tolerance, 0, Points);
			}
		}
		if (!Spline.IsClosedLoop() && Count > 0)
		{
			Points.Add(Spline.GetLocationAtSplinePoint(Count - 1, ESplineCoordinateSpace::World));
		}
		return Points;
	}

	FString NormalizePath(FString Path)
	{
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		while (Path.StartsWith(TEXT("/")))
		{
			Path.RightChopInline(1);
		}
		while (Path.EndsWith(TEXT("/")))
		{
			Path.LeftChopInline(1);
		}
		return Path;
	}
}

FString FDreamCityLevelSplines::Normalize(const FString& Path)
{
	return DreamCityLevelSplinesPrivate::NormalizePath(Path);
}

FString FDreamCityLevelSplines::PathOf(const AActor& Actor)
{
	using namespace DreamCityLevelSplinesPrivate;
#if WITH_EDITOR
	// An actor in no folder has none, not one called None.
	const FName FolderPath = Actor.GetFolderPath();
	const FString Folder = FolderPath.IsNone() ? FString() : NormalizePath(FolderPath.ToString());
	const FString Label = Actor.GetActorLabel();
#else
	const FString Folder;
	const FString Label = Actor.GetName();
#endif
	return Folder.IsEmpty() ? Label : Folder + TEXT("/") + Label;
}

FDreamCityLevelSplines::FDreamCityLevelSplines(const UWorld& World, const double Tolerance)
{
	using namespace DreamCityLevelSplinesPrivate;
	for (const ULevel* Level : World.GetLevels())
	{
		if (!Level)
		{
			continue;
		}
		for (const AActor* Actor : Level->Actors)
		{
			if (const ADreamCityPaintActor* Painted = Cast<ADreamCityPaintActor>(Actor); Painted && IsValid(Painted))
			{
				Paints.Emplace(PathOf(*Painted), Painted->InWorld());
				continue;
			}
			const ADreamCitySplineActor* Drawn = Cast<ADreamCitySplineActor>(Actor);
			if (!Drawn || !IsValid(Drawn) || !Drawn->Spline)
			{
				continue;
			}
			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Path = PathOf(*Drawn);
			int32 Slash = INDEX_NONE;
			Entry.Folder = Entry.Path.FindLastChar(TEXT('/'), Slash) ? Entry.Path.Left(Slash) : FString();
			Entry.Spline.Guid = Drawn->SourceId;
			Entry.Spline.Source = Entry.Path;
			Entry.Spline.Actor = Drawn->GetPathName();
			Entry.Spline.bClosed = Drawn->Spline->IsClosedLoop();
			Entry.Spline.Points = Polyline(*Drawn->Spline, Tolerance);
			Entry.Spline.Road = Drawn->Road;
		}
	}
	Entries.Sort([](const FEntry& A, const FEntry& B)
	{
		return A.Path != B.Path ? A.Path < B.Path : A.Spline.Guid.ToString() < B.Spline.Guid.ToString();
	});
}

bool FDreamCityLevelSplines::Read(const FString& Path, TArray<FDreamCityDctSpline>& OutSplines) const
{
	using namespace DreamCityLevelSplinesPrivate;
	const FString Wanted = NormalizePath(Path);
	ReadPaths.Add(Wanted);
	OutSplines.Reset();
	for (const FEntry& Entry : Entries)
	{
		if (Entry.Path == Wanted)
		{
			OutSplines.Add(Entry.Spline);
		}
	}
	if (OutSplines.IsEmpty())
	{
		for (const FEntry& Entry : Entries)
		{
			if (!Wanted.IsEmpty() && (Entry.Folder == Wanted || Entry.Folder.StartsWith(Wanted + TEXT("/"))))
			{
				OutSplines.Add(Entry.Spline);
			}
		}
	}
	return !OutSplines.IsEmpty();
}

bool FDreamCityLevelSplines::ReadPaint(const FString& Path, FDreamCityPaint& OutPaint) const
{
	const FString Wanted = DreamCityLevelSplinesPrivate::NormalizePath(Path);
	ReadPaths.Add(Wanted);
	const TPair<FString, FDreamCityPaint>* Found = Paints.FindByPredicate([&Wanted](const TPair<FString, FDreamCityPaint>& Paint) { return Paint.Key == Wanted; });
	if (!Found)
	{
		return false;
	}
	OutPaint = Found->Value;
	return true;
}

FDreamCityLevelGround::FDreamCityLevelGround(const UWorld& World, const FString& Path)
{
	using namespace DreamCityLevelSplinesPrivate;
	const FString Wanted = NormalizePath(Path);
	for (const ULevel* Level : World.GetLevels())
	{
		if (!Level)
		{
			continue;
		}
		for (const AActor* Actor : Level->Actors)
		{
			if (!Actor || !IsValid(Actor))
			{
				continue;
			}
			const FString ActorPath = FDreamCityLevelSplines::PathOf(*Actor);
			if (ActorPath != Wanted && !ActorPath.StartsWith(Wanted + TEXT("/")))
			{
				continue;
			}
			Actor->ForEachComponent<UPrimitiveComponent>(false, [this](UPrimitiveComponent* Component)
			{
				if (Component->IsCollisionEnabled())
				{
					Components.Add(Component);
					Bounds += Component->Bounds.GetBox();
				}
			});
		}
	}
}

bool FDreamCityLevelGround::Height(const FVector2D& Point, double& OutZ) const
{
	const FVector Start(Point, Bounds.Max.Z + 100.0);
	const FVector End(Point, Bounds.Min.Z - 100.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityGround), true);
	bool bFound = false;
	for (const TWeakObjectPtr<UPrimitiveComponent>& Component : Components)
	{
		FHitResult Hit;
		if (Component.IsValid() && Component->LineTraceComponent(Hit, Start, End, Params) && (!bFound || Hit.ImpactPoint.Z > OutZ))
		{
			OutZ = Hit.ImpactPoint.Z;
			bFound = true;
		}
	}
	return bFound;
}
