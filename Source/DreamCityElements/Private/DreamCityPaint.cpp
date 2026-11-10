// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPaint.h"

#include "Components/SceneComponent.h"

int32 FDreamCityPaint::FindLayer(const FName Name) const
{
	return Layers.IndexOfByPredicate([Name](const FDreamCityPaintLayer& Layer) { return Layer.Name == Name; });
}

FIntPoint FDreamCityPaint::CellOf(const FVector2D& Point) const
{
	const FVector2D Local = (Point - Origin) / CellSize;
	return FIntPoint(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y));
}

FVector2D FDreamCityPaint::CentreOf(const FIntPoint& Cell) const
{
	return Origin + (FVector2D(Cell) + FVector2D(0.5, 0.5)) * CellSize;
}

double FDreamCityPaint::Weight(const FName Layer, const FVector2D& Point) const
{
	return Weight(FindLayer(Layer), Point);
}

double FDreamCityPaint::Weight(const int32 Layer, const FVector2D& Point) const
{
	if (!Layers.IsValidIndex(Layer) || CellSize <= 0)
	{
		return 0;
	}
	const TMap<FIntPoint, uint8>& Cells = Layers[Layer].Cells;
	// Between the centres of the four cells nearest the point.
	const FVector2D Local = (Point - Origin) / CellSize - FVector2D(0.5, 0.5);
	const FIntPoint Low(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y));
	const double U = Local.X - Low.X;
	const double V = Local.Y - Low.Y;
	const auto At = [&Cells](const int32 X, const int32 Y) { return Cells.FindRef(FIntPoint(X, Y)) / 255.0; };
	return FMath::Lerp(FMath::Lerp(At(Low.X, Low.Y), At(Low.X + 1, Low.Y), U), FMath::Lerp(At(Low.X, Low.Y + 1), At(Low.X + 1, Low.Y + 1), U), V);
}

bool FDreamCityPaint::Dab(const int32 Layer, const FVector2D& Centre, const double Radius, const double Strength, const double Hardness)
{
	if (!Layers.IsValidIndex(Layer) || Radius <= 0 || Strength == 0 || CellSize <= 0)
	{
		return false;
	}
	TMap<FIntPoint, uint8>& Cells = Layers[Layer].Cells;
	const FIntPoint Low = CellOf(Centre - FVector2D(Radius));
	const FIntPoint High = CellOf(Centre + FVector2D(Radius));
	const double Solid = Radius * FMath::Clamp(Hardness, 0.0, 1.0);
	bool bChanged = false;
	for (int32 Y = Low.Y; Y <= High.Y; ++Y)
	{
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			const FIntPoint Cell(X, Y);
			const double Away = FVector2D::Distance(CentreOf(Cell), Centre);
			if (Away > Radius)
			{
				continue;
			}
			const double Share = Away <= Solid ? 1.0 : (Radius - Away) / FMath::Max(Radius - Solid, UE_KINDA_SMALL_NUMBER);
			const int32 Before = Cells.FindRef(Cell);
			const int32 After = FMath::Clamp(Before + FMath::RoundToInt32(Strength * Share * 255.0), 0, 255);
			if (After == Before)
			{
				continue;
			}
			bChanged = true;
			if (After == 0)
			{
				Cells.Remove(Cell);
			}
			else
			{
				Cells.Add(Cell, static_cast<uint8>(After));
			}
		}
	}
	return bChanged;
}

double FDreamCityPaint::Amount(const int32 Layer, const FVector2D& Point, const double Auto) const
{
	if (!Layers.IsValidIndex(Layer) || CellSize <= 0)
	{
		return Auto;
	}
	const TMap<FIntPoint, uint8>& Cells = Layers[Layer].Cells;
	const FVector2D Local = (Point - Origin) / CellSize - FVector2D(0.5, 0.5);
	const FIntPoint Low(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y));
	const double U = Local.X - Low.X;
	const double V = Local.Y - Low.Y;
	const auto At = [&Cells, Auto](const int32 X, const int32 Y)
	{
		const uint8* Found = Cells.Find(FIntPoint(X, Y));
		return Found ? *Found / 255.0 : Auto;
	};
	return FMath::Lerp(FMath::Lerp(At(Low.X, Low.Y), At(Low.X + 1, Low.Y), U), FMath::Lerp(At(Low.X, Low.Y + 1), At(Low.X + 1, Low.Y + 1), U), V);
}

bool FDreamCityPaint::KindAt(const int32 Layer, const FVector2D& Point, int32& OutKind) const
{
	if (!Layers.IsValidIndex(Layer) || CellSize <= 0)
	{
		return false;
	}
	const uint8* Found = Layers[Layer].Cells.Find(CellOf(Point));
	if (!Found)
	{
		return false;
	}
	OutKind = *Found;
	return true;
}

bool FDreamCityPaint::Set(const int32 Layer, const FVector2D& Centre, const double Radius, const double Value, const double Hardness, const bool bErase)
{
	if (!Layers.IsValidIndex(Layer) || Radius <= 0 || CellSize <= 0)
	{
		return false;
	}
	FDreamCityPaintLayer& Painted = Layers[Layer];
	const bool bKind = Painted.Kind == EDreamCityPaintKind::Kind;
	const uint8 Wanted = static_cast<uint8>(bKind ? FMath::Clamp(FMath::RoundToInt32(Value), 0, 255) : FMath::Clamp(FMath::RoundToInt32(Value * 255.0), 0, 255));
	const FIntPoint Low = CellOf(Centre - FVector2D(Radius));
	const FIntPoint High = CellOf(Centre + FVector2D(Radius));
	const double Solid = Radius * FMath::Clamp(Hardness, 0.0, 1.0);
	bool bChanged = false;
	for (int32 Y = Low.Y; Y <= High.Y; ++Y)
	{
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			const FIntPoint Cell(X, Y);
			const double Away = FVector2D::Distance(CentreOf(Cell), Centre);
			if (Away > Radius)
			{
				continue;
			}
			if (bErase)
			{
				bChanged |= Painted.Cells.Remove(Cell) > 0;
				continue;
			}
			const double Share = bKind || Away <= Solid ? 1.0 : (Radius - Away) / FMath::Max(Radius - Solid, UE_KINDA_SMALL_NUMBER);
			const uint8* Before = Painted.Cells.Find(Cell);
			if (!Before && Share < 0.5)
			{
				continue;
			}
			const uint8 After = !Before || Share >= 1.0 ? Wanted : static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(FMath::Lerp(static_cast<double>(*Before), static_cast<double>(Wanted), Share)), 0, 255));
			if (!Before || *Before != After)
			{
				Painted.Cells.Add(Cell, After);
				bChanged = true;
			}
		}
	}
	return bChanged;
}

FBox2D FDreamCityPaint::Bounds() const
{
	FBox2D Box(ForceInit);
	for (const FDreamCityPaintLayer& Layer : Layers)
	{
		for (const TPair<FIntPoint, uint8>& Cell : Layer.Cells)
		{
			Box += Origin + FVector2D(Cell.Key) * CellSize;
			Box += Origin + (FVector2D(Cell.Key) + FVector2D(1, 1)) * CellSize;
		}
	}
	return Box;
}

ADreamCityPaintActor::ADreamCityPaintActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// A city reads its paint whole: in a partitioned world it is always loaded.
	bIsSpatiallyLoaded = false;
#endif
}

#if WITH_EDITOR
void ADreamCityPaintActor::PostEditUndo()
{
	Super::PostEditUndo();
	Undone();
}

void ADreamCityPaintActor::PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation)
{
	// An actor undone with an annotation is not told the other way.
	Super::PostEditUndo(TransactionAnnotation);
	Undone();
}

void ADreamCityPaintActor::Undone()
{
	// A stroke undone or done again is a change to the paint: what follows it follows.
	FPropertyChangedEvent Event(FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityPaintActor, Paint)), EPropertyChangeType::ValueSet);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(this, Event);
}
#endif

FDreamCityPaint ADreamCityPaintActor::InWorld() const
{
	FDreamCityPaint Placed = Paint;
	Placed.Origin = FVector2D(GetActorLocation());
	return Placed;
}
