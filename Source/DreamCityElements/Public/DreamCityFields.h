// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityId.h"

struct FDreamCityDefinition;
struct FDreamCityFieldDefinition;
struct FDreamCityLayout;

/**
 * Something in the city that gives one of its fields a value over a place, as a hand would paint it: a driveway opening the
 * rail along a kerb, a door the hedge along a street line. Its polygon is in the plan, counter-clockwise; it holds on the
 * road layer it says.
 */
struct FDreamCityFieldStamp
{
	FName Field;
	TArray<FVector2D> Polygon;
	double Value = 1.0;
	int32 Layer = 0;

	/** What made it, for whoever asks why a field is what it is there. */
	FDreamCityId Source;
};

/**
 * A city's fields where they are read: each field its .dct declares (FDreamCityFieldDefinition), at a point, for a road of a
 * class on a layer. From first to last: what a hand painted over it -- a paint layer of the field's name, of the Amount kind
 * for an amount and the Kind kind for kinds, at the road's layer (DreamCityPaint.h) -- then what stands there (the stamps, the
 * most of them), the road's class, the district of the lot nearest, and the field's default. A lot reads them as its own
 * (SampleLot). Read from any thread.
 */
class DREAMCITYELEMENTS_API FDreamCityFields final : public IDreamCityFields
{
public:
	FDreamCityFields(const FDreamCityDefinition& Definition, const FDreamCityLayout& Layout, TArray<FDreamCityFieldStamp> InStamps = TArray<FDreamCityFieldStamp>());

	/** Whether the city declares no field. */
	bool IsEmpty() const
	{
		return Fields.IsEmpty();
	}

	/** The field's value at Point for a road of Class on Layer: an amount, or a kind's number. False for a field the city
	 *  does not declare. */
	bool Sample(FName Field, const FVector2D& Point, FName Class, int32 Layer, double& OutValue) const;

	virtual bool Sample(const FName Field, const FVector& Point, const FName Class, const int32 Layer, double& OutValue) const override
	{
		return Sample(Field, FVector2D(Point), Class, Layer, OutValue);
	}

	/**
	 * The field's value as a lot has it, for its grammar: read once, at the centre of its footprint (as a zone asks of a
	 * lot), on the ground. What a hand painted there, over what the lot's own district gives it -- or, a lot in no district
	 * of the city's (open ground, a landmark), the district of the lot nearest, as along a road -- else the field's default.
	 * Neither a road's class nor what stands there: those are the streets'. False for a field the city does not declare.
	 */
	virtual bool SampleLot(FName Field, const FDreamCityLot& Lot, double& OutValue) const override;

	/** Every field Read names that the city declares, as the lot has it, into its FDreamCityLot::Fields, which it replaces. */
	void FillLot(FDreamCityLot& Lot, TConstArrayView<FName> Read) const;

	/** What stands somewhere and gives a field a value there, added to what it holds. */
	void AddStamps(TArray<FDreamCityFieldStamp> More);

	/** The stamps it holds, as given. */
	const TArray<FDreamCityFieldStamp>& GetStamps() const
	{
		return Stamps;
	}

private:
	struct FField
	{
		bool bKinds = false;
		double Default = 0;
	};

	/** What the city gives a field where nothing painted or standing there does: the class's, else the district's of the lot
	 *  nearest, else the default. */
	double Given(FName Field, const FField& Info, const FVector2D& Point, FName Class) const;

	/** Over what the city gives a field there, what a hand painted on Layer, where it did. */
	double Painted(FName Field, const FField& Info, const FVector2D& Point, int32 Layer, double Auto) const;

	/** The district of the lot that holds the point, else of the one nearest within NearestLot; INDEX_NONE for none. */
	int32 DistrictAt(const FVector2D& Point) const;

	TMap<FName, FField> Fields;
	TMap<FName, TMap<FName, double>> ByClass;
	TArray<TMap<FName, double>> ByDistrict;

	/** Each district of the city, by its identity: its index in ByDistrict. */
	TMap<FDreamCityId, int32> DistrictOf;

	/** The paint, where it lies; the layer of each field's name, by level. */
	const FDreamCityDefinition& Definition;
	TMap<TPair<FName, int32>, int32> PaintLayers;

	TArray<FDreamCityFieldStamp> Stamps;
	TArray<FBox2D> StampBounds;

	/** The stamps of each field, by their index in Stamps. */
	TMap<FName, TArray<int32>> StampsOf;

	/** The lots, by a square grid of their bounds: each lot's polygon, bounds and district. */
	struct FLotPlace
	{
		const TArray<FVector2D>* Polygon = nullptr;
		FBox2D Bounds;
		int32 District = INDEX_NONE;
	};
	TArray<FLotPlace> Lots;
	TMap<FIntPoint, TArray<int32>> LotGrid;
};
