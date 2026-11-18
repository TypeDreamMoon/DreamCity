// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFields.h"

#include "DreamCityCity.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityPaint.h"
#include "DreamCityPolygon.h"

namespace DreamCityFieldsPrivate
{
	/** The side of a square of the grid the lots are found by, cm. */
	constexpr double LotCell = 5000.0;

	/** How far off a lot a place still takes its district, cm: across a sidewalk to the street line. */
	constexpr double NearestLot = 2000.0;

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double DistanceTo(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Previous];
			const FVector2D& B = Polygon[Index];
			const FVector2D AB = B - A;
			const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
		}
		return Best;
	}

	FIntPoint CellOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / LotCell), FMath::FloorToInt32(Point.Y / LotCell));
	}
}

FDreamCityFields::FDreamCityFields(const FDreamCityDefinition& InDefinition, const FDreamCityLayout& Layout, TArray<FDreamCityFieldStamp> InStamps)
	: Definition(InDefinition)
{
	using namespace DreamCityFieldsPrivate;
	for (const FDreamCityFieldDefinition& Field : Definition.Fields)
	{
		FField& Info = Fields.Add(Field.Name);
		Info.bKinds = Field.bKinds;
		Info.Default = Field.Default;
		// The layer painted for it, at each level: an Amount layer for an amount, a Kind layer for kinds.
		for (int32 Index = 0; Index < Definition.Paint.Layers.Num(); ++Index)
		{
			const FDreamCityPaintLayer& Layer = Definition.Paint.Layers[Index];
			if (Layer.Name == Field.Name && Layer.Kind == (Field.bKinds ? EDreamCityPaintKind::Kind : EDreamCityPaintKind::Amount))
			{
				PaintLayers.Add(TPair<FName, int32>(Field.Name, Layer.Level), Index);
			}
		}
	}
	// The season the city is dressed for, a field of its own the same everywhere: season.<Season> 1 for its season and 0 for
	// each other, painted, given and stood on by nothing. A city dressed for none holds none of them.
	if (!Definition.Season.IsNone())
	{
		for (const FName Season : { DreamCity::Seasons::Spring, DreamCity::Seasons::Summer, DreamCity::Seasons::Autumn, DreamCity::Seasons::Winter })
		{
			Fields.Add(DreamCity::Seasons::FieldOf(Season)).Default = Season == Definition.Season ? 1.0 : 0.0;
		}
	}
	for (const FDreamCityRoadClass& Class : Definition.Classes)
	{
		if (!Class.Fields.IsEmpty())
		{
			ByClass.Add(Class.Name, Class.Fields);
		}
	}
	for (int32 Index = 0; Index < Definition.Districts.Num(); ++Index)
	{
		ByDistrict.Add(Definition.Districts[Index].Fields);
		DistrictOf.Add(DreamCity::DistrictId(Layout.City, Definition.Districts[Index].Name), Index);
	}
	AddStamps(MoveTemp(InStamps));
	// The lots of districts that give a field something, found by where they lie.
	bool bAnyDistrict = false;
	for (const TMap<FName, double>& Given : ByDistrict)
	{
		bAnyDistrict |= !Given.IsEmpty();
	}
	if (!bAnyDistrict)
	{
		return;
	}
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const int32* District = DistrictOf.Find(Lot.District);
		if (!District || ByDistrict[*District].IsEmpty() || Lot.Polygon.Num() < 3)
		{
			continue;
		}
		const int32 Index = Lots.Num();
		FLotPlace& Place = Lots.AddDefaulted_GetRef();
		Place.Polygon = &Lot.Polygon;
		Place.Bounds = FBox2D(Lot.Polygon);
		Place.District = *District;
		const FIntPoint Low = CellOf(Place.Bounds.Min - FVector2D(NearestLot));
		const FIntPoint High = CellOf(Place.Bounds.Max + FVector2D(NearestLot));
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				LotGrid.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

int32 FDreamCityFields::DistrictAt(const FVector2D& Point) const
{
	using namespace DreamCityFieldsPrivate;
	const TArray<int32>* Near = LotGrid.Find(CellOf(Point));
	if (!Near)
	{
		return INDEX_NONE;
	}
	int32 Best = INDEX_NONE;
	double BestDistance = NearestLot;
	for (const int32 Index : *Near)
	{
		const FLotPlace& Place = Lots[Index];
		if (!Place.Bounds.ExpandBy(BestDistance).IsInside(Point))
		{
			continue;
		}
		if (Inside(*Place.Polygon, Point))
		{
			return Place.District;
		}
		const double Distance = DistanceTo(*Place.Polygon, Point);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Place.District;
		}
	}
	return Best;
}

double FDreamCityFields::Given(const FName Field, const FField& Info, const FVector2D& Point, const FName Class) const
{
	if (const TMap<FName, double>* OfClass = ByClass.Find(Class))
	{
		if (const double* Value = OfClass->Find(Field))
		{
			return *Value;
		}
	}
	const int32 District = DistrictAt(Point);
	if (District != INDEX_NONE)
	{
		if (const double* Value = ByDistrict[District].Find(Field))
		{
			return *Value;
		}
	}
	return Info.Default;
}

void FDreamCityFields::AddStamps(TArray<FDreamCityFieldStamp> More)
{
	Stamps.Reserve(Stamps.Num() + More.Num());
	for (FDreamCityFieldStamp& Stamp : More)
	{
		StampsOf.FindOrAdd(Stamp.Field).Add(Stamps.Num());
		StampBounds.Add(FBox2D(Stamp.Polygon));
		Stamps.Add(MoveTemp(Stamp));
	}
}

double FDreamCityFields::Painted(const FName Field, const FField& Info, const FVector2D& Point, const int32 Layer, const double Auto) const
{
	const int32* Painted = PaintLayers.Find(TPair<FName, int32>(Field, Layer));
	if (!Painted)
	{
		return Auto;
	}
	if (Info.bKinds)
	{
		int32 Kind = 0;
		return Definition.Paint.KindAt(*Painted, Point, Kind) ? Kind : Auto;
	}
	return Definition.Paint.Amount(*Painted, Point, Auto);
}

bool FDreamCityFields::Sample(const FName Field, const FVector2D& Point, const FName Class, const int32 Layer, double& OutValue) const
{
	using namespace DreamCityFieldsPrivate;
	const FField* Info = Fields.Find(Field);
	if (!Info)
	{
		return false;
	}
	// What stands there: the most of the stamps that hold the place, else what the city gives it.
	bool bStamped = false;
	double Auto = 0;
	if (const TArray<int32>* OfField = StampsOf.Find(Field))
	{
		for (const int32 Index : *OfField)
		{
			const FDreamCityFieldStamp& Stamp = Stamps[Index];
			if (Stamp.Layer == Layer && StampBounds[Index].IsInside(Point) && Inside(Stamp.Polygon, Point))
			{
				Auto = bStamped ? FMath::Max(Auto, Stamp.Value) : Stamp.Value;
				bStamped = true;
			}
		}
	}
	if (!bStamped)
	{
		Auto = Given(Field, *Info, Point, Class);
	}
	// What a hand painted over it, where it did.
	OutValue = Painted(Field, *Info, Point, Layer, Auto);
	return true;
}

bool FDreamCityFields::SampleLot(const FName Field, const FDreamCityLot& Lot, double& OutValue) const
{
	const FField* Info = Fields.Find(Field);
	if (!Info)
	{
		return false;
	}
	if (Lot.Polygon.Num() < 3)
	{
		OutValue = Info->Default;
		return true;
	}
	const FVector2D Centre = DreamCity::Polygon::Centroid(Lot.Polygon);
	const int32* Own = DistrictOf.Find(Lot.District);
	const int32 District = Own ? *Own : DistrictAt(Centre);
	const double* Given = District != INDEX_NONE ? ByDistrict[District].Find(Field) : nullptr;
	OutValue = Painted(Field, *Info, Centre, 0, Given ? *Given : Info->Default);
	return true;
}

void FDreamCityFields::FillLot(FDreamCityLot& Lot, const TConstArrayView<FName> Read) const
{
	Lot.Fields.Reset();
	for (const FName& Field : Read)
	{
		double Value = 0;
		if (SampleLot(Field, Lot, Value))
		{
			Lot.Fields.Add(Field, Value);
		}
	}
}
