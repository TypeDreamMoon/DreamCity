// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySeamsReport.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "Logging/MessageLog.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/UObjectToken.h"

#define LOCTEXT_NAMESPACE "DreamCitySeams"

namespace DreamCitySeamsReportPrivate
{
	/** Moves every perspective view to look down at Place from 25 m off and 18 m up. */
	void LookAt(const FVector& Place)
	{
		if (!GEditor)
		{
			return;
		}
		const FVector Eye = Place + FVector(-2500.0, -2500.0, 1800.0);
		for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
		{
			if (Client && Client->IsPerspective())
			{
				Client->SetViewLocation(Eye);
				Client->SetViewRotation((Place - Eye).Rotation());
				Client->Invalidate();
			}
		}
	}

	FText KindName(const EDreamCitySurfaceKind Kind)
	{
		return StaticEnum<EDreamCitySurfaceKind>()->GetDisplayNameTextByValue(static_cast<int64>(Kind));
	}
}

namespace DreamCityEditor
{
	TArray<FDreamCitySeamSquare> ReportSeams(const ADreamCityActor& Actor)
	{
		using namespace DreamCitySeamsReportPrivate;
		FMessageLog Log(TEXT("DreamCity"));
		const FText Label = FText::FromString(Actor.GetActorLabel());
		const UDreamCityData* City = Actor.City;
		if (!City)
		{
			Log.Error(FText::Format(LOCTEXT("NoCity", "{0}: compile the city before looking for its seams."), Label));
			Log.Open(EMessageSeverity::Error);
			return {};
		}
		const TArray<FVector2D> Ring = DreamCity::SeamsRingOf(City->Network);
		if (Ring.IsEmpty())
		{
			Log.Error(FText::Format(LOCTEXT("NoBoundary", "{0}: the city has no boundary to look for seams within."), Label));
			Log.Open(EMessageSeverity::Error);
			return {};
		}
		const FDreamCitySeams Seams = DreamCity::FindSeams(City->Surfaces, Ring, 100.0, 40.0);
		const TArray<FDreamCitySeamSquare> Squares = DreamCity::GatherSeams(Seams);
		Log.Info(FText::Format(LOCTEXT("Found", "{0}: looked at {1} places every metre: {2} holes nothing is drawn under, {3} drops of more than 40 cm nothing stands across, in {4} squares of 20 m."),
			Label, Seams.Places, Seams.Holes.Num(), Seams.Steps.Num(), Squares.Num()));
		for (int32 Index = 0; Index < Squares.Num() && Index < SeamSquaresListed; ++Index)
		{
			const FDreamCitySeamSquare& Square = Squares[Index];
			const TSharedRef<FTokenizedMessage> Message = FTokenizedMessage::Create(EMessageSeverity::Warning);
			const FVector Place = Square.At;
			Message->AddToken(FActionToken::Create(LOCTEXT("Look", "Look"), LOCTEXT("LookTip", "Move the editor's views to look at it"),
				FOnActionTokenExecuted::CreateLambda([Place]() { LookAt(Place); })));
			FText Said = FText::Format(LOCTEXT("Square", "at ({0} m, {1} m, {2} m): {3} holes, {4} steps"),
				FText::AsNumber(FMath::RoundToInt32(Place.X / 100.0)), FText::AsNumber(FMath::RoundToInt32(Place.Y / 100.0)), FText::AsNumber(FMath::RoundToInt32(Place.Z / 100.0)),
				Square.Holes, Square.Steps);
			if (Square.bStep)
			{
				Said = FText::Format(LOCTEXT("Steps", "{0}, dropping {1} cm at most, {2} over {3}"), Said, FText::AsNumber(FMath::RoundToInt32(Square.Drop)),
					KindName(Square.Higher), KindName(Square.Lower));
			}
			Message->AddToken(FTextToken::Create(Said));
			Log.AddMessage(Message);
		}
		if (Squares.Num() > SeamSquaresListed)
		{
			Log.Info(FText::Format(LOCTEXT("More", "... and {0} more squares"), Squares.Num() - SeamSquaresListed));
		}
		Log.Open(Squares.IsEmpty() ? EMessageSeverity::Info : EMessageSeverity::Warning, true);
		return Squares;
	}
}

#undef LOCTEXT_NAMESPACE
