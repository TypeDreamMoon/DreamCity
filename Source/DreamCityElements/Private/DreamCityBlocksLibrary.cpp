// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlocksLibrary.h"

#include "DreamCityBlockQuery.h"
#include "DreamCityBlocks.h"
#include "DreamCityData.h"

namespace DreamCityBlocksLibraryPrivate
{
	TArray<FString> NamesOf(const TArray<FDreamCityId>& Blocks)
	{
		TArray<FString> Out;
		Out.Reserve(Blocks.Num());
		for (const FDreamCityId& Block : Blocks)
		{
			Out.Add(Block.ToString());
		}
		return Out;
	}

	const FDreamCityBlock* Named(const UDreamCityData* City, const FString& Block)
	{
		FDreamCityId Id;
		return City && FDreamCityId::Parse(Block, Id) ? DreamCity::Blocks::FindBlock(*City, Id) : nullptr;
	}
}

bool UDreamCityBlocksLibrary::BlockAt(const UDreamCityData* City, const FVector2D Point, FString& Block)
{
	const FDreamCityId Found = City ? DreamCity::Blocks::BlockAt(*City, Point) : FDreamCityId();
	Block = Found.IsValid() ? Found.ToString() : FString();
	return Found.IsValid();
}

TArray<FString> UDreamCityBlocksLibrary::BlocksWithin(const UDreamCityData* City, const FVector2D Center, const double Radius)
{
	TArray<FDreamCityId> Found;
	if (City)
	{
		DreamCity::Blocks::BlocksWithin(*City, Center, Radius, Found);
	}
	return DreamCityBlocksLibraryPrivate::NamesOf(Found);
}

TArray<FString> UDreamCityBlocksLibrary::BlocksIn(const UDreamCityData* City, const TArray<FVector2D>& Polygon)
{
	TArray<FDreamCityId> Found;
	if (City)
	{
		DreamCity::Blocks::BlocksIn(*City, Polygon, Found);
	}
	return DreamCityBlocksLibraryPrivate::NamesOf(Found);
}

bool UDreamCityBlocksLibrary::FindBlock(const UDreamCityData* City, const FString& Block, FVector2D& Centroid, double& Area, FName& Region)
{
	const FDreamCityBlock* Found = DreamCityBlocksLibraryPrivate::Named(City, Block);
	Centroid = Found ? Found->Centroid : FVector2D::ZeroVector;
	Area = Found ? Found->Area : 0.0;
	Region = Found ? Found->Region : NAME_None;
	return Found != nullptr;
}

FName UDreamCityBlocksLibrary::RegionOfBlock(const UDreamCityData* City, const FString& Block)
{
	const FDreamCityBlock* Found = DreamCityBlocksLibraryPrivate::Named(City, Block);
	return Found ? Found->Region : NAME_None;
}
