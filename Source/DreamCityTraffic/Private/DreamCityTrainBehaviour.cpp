// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrainBehaviour.h"

#include "DreamCityTrains.h"
#include "DreamCityTrainsComponent.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

UDreamCityTrainSchema::UDreamCityTrainSchema()
{
	Kind = EDreamCityAgentKind::Train;
	ActorClass = ADreamCityTrainCar::StaticClass();
	UpdateActorClass();
}

bool FDreamCityAtStationCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrainsHandle);
	return true;
}

bool FDreamCityAtStationCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityTrainPlace Place;
	int32 Line = INDEX_NONE;
	int32 Train = INDEX_NONE;
	const bool bAt = Context.GetExternalData(TrainsHandle).PlaceOfTrain(Data.Agent.Number, Place, Line, Train)
		&& Place.Station != INDEX_NONE && (Data.Station < 0 || Place.Station == Data.Station);
	return bAt != bInvert;
}

bool FDreamCityTrainPlaceEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrainsHandle);
	return true;
}

void FDreamCityTrainPlaceEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityTrainPlaceEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityTrainPlace Place;
	if (!Context.GetExternalData(TrainsHandle).PlaceOfTrain(Data.Agent.Number, Place, Data.Line, Data.Train))
	{
		Data.Line = INDEX_NONE;
		Data.Train = INDEX_NONE;
		Data.Station = INDEX_NONE;
		Data.Speed = 0.0f;
		Data.Along = 0.0f;
		return;
	}
	Data.Station = Place.Station;
	Data.Speed = float(Place.Speed);
	Data.Along = float(Place.Along);
}
