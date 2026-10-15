// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlotClaims.h"

#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityPlotActor.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Logging/MessageLog.h"
#include "Misc/CoreDelegates.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "DreamCityPlotClaims"

namespace DreamCityPlotClaimsPrivate
{
	const FName OwnerName(TEXT("DreamCityPlotClaims"));
	bool bRegistered = false;
	FDelegateHandle MenusStarted;
	FDelegateHandle Compiled;
	FDelegateHandle Deleted;
	FDelegateHandle PostEngineInit;

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How far Point is from the nearest edge of the ring. */
	double DistanceToRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector(Point, 0.0), FVector(A, 0.0), FVector(B, 0.0)));
		}
		return Nearest;
	}

	/** The plot, if any, that claims Lot in World. */
	ADreamCityPlotActor* ClaimantOf(UWorld& World, const FDreamCityId& Lot)
	{
		for (TActorIterator<ADreamCityPlotActor> It(&World); It; ++It)
		{
			if (It->IsClaimed() && It->ClaimedLot == Lot)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** The city actor a selected actor is a piece of: itself, or the one drawing the asset a baked cell or a lot let go of
	 *  belongs to. */
	ADreamCityActor* CityOf(AActor* Selected)
	{
		if (ADreamCityActor* City = Cast<ADreamCityActor>(Selected))
		{
			return City;
		}
		FString Asset;
		if (const ADreamCityCellActor* Cell = Cast<ADreamCityCellActor>(Selected))
		{
			Asset = Cell->City;
		}
		else if (const ADreamCityLotActor* Apart = Cast<ADreamCityLotActor>(Selected))
		{
			Asset = Apart->City;
		}
		UWorld* World = Selected ? Selected->GetWorld() : nullptr;
		if (Asset.IsEmpty() || !World)
		{
			return nullptr;
		}
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			if (It->City && It->City->GetOutermost()->GetName() == Asset)
			{
				return *It;
			}
		}
		return nullptr;
	}

	FString ShortOf(const FDreamCityId& Lot)
	{
		return Lot.ToString().Right(7);
	}

	void ExtendContextMenu()
	{
		const FToolMenuOwnerScoped Owner(OwnerName);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.ActorContextMenu"));
		FToolMenuSection& Section = Menu->AddSection(TEXT("DreamCityPlotClaims"), LOCTEXT("Section", "Dream City"));
		Section.AddDynamicEntry(TEXT("DreamCityPlotClaimEntries"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			if (!GEditor)
			{
				return;
			}
			// The city the selection is a piece of, when it is one city's: and the lot under the cursor of the click that opened
			// the menu, on a building of the preview, a baked cell or the ground.
			TArray<TWeakObjectPtr<ADreamCityPlotActor>> Claimed;
			TSet<ADreamCityActor*> Cities;
			for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
			{
				if (ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(*It); Plot && Plot->IsClaimed())
				{
					Claimed.Add(Plot);
				}
				else if (ADreamCityActor* City = CityOf(Cast<AActor>(*It)))
				{
					Cities.Add(City);
				}
			}
			if (Cities.Num() == 1)
			{
				const TWeakObjectPtr<ADreamCityActor> City = *Cities.CreateConstIterator();
				const FDreamCityId Lot = City->City ? DreamCityEditor::LotAt(*City->City, FVector2D(GEditor->ClickLocation)) : FDreamCityId();
				if (Lot.IsValid() && DreamCityEditor::CanClaim(*City, Lot))
				{
					InSection.AddMenuEntry(TEXT("DreamCityClaimLot"),
						FText::Format(LOCTEXT("Claim", "Claim Lot {0} for a Building Made by Hand"), FText::FromString(ShortOf(Lot))),
						LOCTEXT("ClaimTip", "Keep the lot where the city put it but grow nothing on it, and stand a plot on it for a building made by hand. Undoable; deleting the plot gives the lot back."),
						FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([City, Lot]()
						{
							if (!City.IsValid())
							{
								return;
							}
							if (ADreamCityPlotActor* Plot = DreamCityEditor::ClaimLot(*City, Lot); Plot && GEditor)
							{
								GEditor->SelectNone(false, true, false);
								GEditor->SelectActor(Plot, true, true);
							}
						})));
				}
			}
			if (!Claimed.IsEmpty())
			{
				InSection.AddMenuEntry(TEXT("DreamCityUnclaimLot"),
					Claimed.Num() == 1 ? LOCTEXT("UnclaimOne", "Give the Lot Back to the City") : LOCTEXT("UnclaimMany", "Give the Lots Back to the City"),
					LOCTEXT("UnclaimTip", "Clear the claim: the city grows a building on the lot again, and the plot is removed."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Claimed]()
					{
						for (const TWeakObjectPtr<ADreamCityPlotActor>& Plot : Claimed)
						{
							if (Plot.IsValid())
							{
								DreamCityEditor::Unclaim(*Plot);
							}
						}
					})));
			}
		}));
	}

	/** A city made again: its claimed plots go to where their lots are now. */
	void FollowCompiled(ADreamCityActor& City)
	{
		UWorld* World = City.GetWorld();
		const FDreamCityCompileRecord* Record = DreamCityEditor::LastCompile(City);
		if (!World || !City.City || !Record || !Record->bBuilt)
		{
			return;
		}
		for (TActorIterator<ADreamCityPlotActor> It(World); It; ++It)
		{
			if (It->IsClaimed() && It->Serves(&City))
			{
				It->FollowLot(*City.City);
			}
		}
	}

	/** A plot deleted gives its lot back; one made again by an undo or a redo has the transaction's word for the claim. */
	void Released(AActor* Actor)
	{
		const ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(Actor);
		if (Plot && Plot->IsClaimed() && !GIsTransacting)
		{
			DreamCityEditor::ReleaseClaim(*Plot);
		}
	}

	void BindEngine()
	{
		if (bRegistered && GEngine && !Deleted.IsValid())
		{
			Deleted = GEngine->OnLevelActorDeleted().AddStatic(&Released);
		}
	}
}

namespace DreamCityEditor
{
	using namespace DreamCityPlotClaimsPrivate;

	FDreamCityId LotAt(const UDreamCityData& Data, const FVector2D& Point, const double Reach)
	{
		FDreamCityId Nearest;
		double Best = Reach;
		for (const FDreamCityLot& Lot : Data.Lots)
		{
			if (Lot.Polygon.Num() < 3 || Lot.Values.FindRef(DreamCity::LotValues::Landmark) == 1.0)
			{
				continue;
			}
			if (InRing(Lot.Polygon, Point))
			{
				return Lot.Id;
			}
			const double Distance = DistanceToRing(Lot.Polygon, Point);
			if (Distance <= Best)
			{
				Best = Distance;
				Nearest = Lot.Id;
			}
		}
		return Nearest;
	}

	bool CanClaim(const ADreamCityActor& City, const FDreamCityId& Lot)
	{
		const int32 Index = City.City ? City.City->FindLot(Lot) : INDEX_NONE;
		UWorld* World = City.GetWorld();
		if (Index == INDEX_NONE || !World)
		{
			return false;
		}
		const FDreamCityLot& Found = City.City->Lots[Index];
		return Found.Values.FindRef(DreamCity::LotValues::Landmark) != 1.0 && Found.Values.FindRef(DreamCity::LotValues::Claimed) != 1.0
			&& !ClaimantOf(*World, Lot);
	}

	ADreamCityPlotActor* ClaimLot(ADreamCityActor& City, const FDreamCityId& Lot)
	{
		UWorld* World = City.GetWorld();
		if (!World || !CanClaim(City, Lot))
		{
			FMessageLog(TEXT("DreamCity")).Warning(FText::Format(LOCTEXT("CannotClaim", "{0} cannot claim lot {1}: it is not made by the city's asset, is a landmark's, or is claimed already"),
				FText::FromString(City.GetActorNameOrLabel()), FText::FromString(Lot.ToString())));
			return nullptr;
		}
		FScopedTransaction Transaction(LOCTEXT("Claim", "Claim a Lot for a Building Made by Hand"));
		UDreamCityOverrides* Overrides = OverridesOf(City);
		if (!Overrides)
		{
			Transaction.Cancel();
			return nullptr;
		}
		// The claim is kept in the overrides, by the lot's identity, as any hand edit is; the city is made again without the
		// building when the end of the frame comes (Overrides.md).
		Overrides->SetFlags(RF_Transactional);
		Overrides->Modify();
		Overrides->FindOrAddLot(Lot).bClaimed = true;
		Overrides->MarkPackageDirty();
		DreamCity::Reevaluation::MarkDirty(*Overrides);

		FActorSpawnParameters Spawn;
		Spawn.OverrideLevel = City.GetLevel();
		Spawn.ObjectFlags |= RF_Transactional;
		ADreamCityPlotActor* Plot = World->SpawnActor<ADreamCityPlotActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
		if (!Plot)
		{
			Transaction.Cancel();
			return nullptr;
		}
		Plot->Modify();
		Plot->ClaimedLot = Lot;
		Plot->City = &City;
		Plot->SetActorLabel(FString::Printf(TEXT("Claimed Lot %s"), *ShortOf(Lot)));
		Plot->FollowLot(*City.City, true);
		return Plot;
	}

	bool ReleaseClaim(const ADreamCityPlotActor& Plot)
	{
		UWorld* World = Plot.GetWorld();
		if (!World || !Plot.IsClaimed())
		{
			return false;
		}
		// Another plot claiming the same lot -- one copied some other way than the editor copies -- keeps the claim.
		for (TActorIterator<ADreamCityPlotActor> It(World); It; ++It)
		{
			if (*It != &Plot && It->IsClaimed() && It->ClaimedLot == Plot.ClaimedLot)
			{
				return false;
			}
		}
		bool bCleared = false;
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			UDreamCityOverrides* Overrides = Plot.Serves(*It) ? It->Overrides.Get() : nullptr;
			const int32 Index = Overrides ? Overrides->Lots.IndexOfByPredicate([&Plot](const FDreamCityLotOverride& Override) { return Override.Lot == Plot.ClaimedLot; }) : INDEX_NONE;
			if (Index == INDEX_NONE || !Overrides->Lots[Index].bClaimed)
			{
				continue;
			}
			Overrides->SetFlags(RF_Transactional);
			Overrides->Modify();
			FDreamCityLotOverride& Override = Overrides->Lots[Index];
			Override.bClaimed = false;
			// An override that holds nothing else is no override.
			if (!Override.bDetached && Override.Grammar.IsNone() && Override.Values.IsEmpty())
			{
				Overrides->Lots.RemoveAt(Index);
			}
			Overrides->MarkPackageDirty();
			DreamCity::Reevaluation::MarkDirty(*Overrides);
			bCleared = true;
		}
		return bCleared;
	}

	bool Unclaim(ADreamCityPlotActor& Plot)
	{
		UWorld* World = Plot.GetWorld();
		if (!World || !Plot.IsClaimed())
		{
			return false;
		}
		const FScopedTransaction Transaction(LOCTEXT("Unclaim", "Give a Lot Back to the City"));
		ReleaseClaim(Plot);
		World->EditorDestroyActor(&Plot, true);
		return true;
	}

	bool RegisterPlotClaims()
	{
		if (bRegistered)
		{
			return false;
		}
		bRegistered = true;
		ADreamCityPlotActor::UnclaimHandler = [](ADreamCityPlotActor& Plot) { Unclaim(Plot); };
		Compiled = OnCityCompiled().AddStatic(&FollowCompiled);
		MenusStarted = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendContextMenu));
		if (GEngine)
		{
			BindEngine();
		}
		else
		{
			PostEngineInit = FCoreDelegates::GetOnPostEngineInit().AddStatic(&BindEngine);
		}
		return true;
	}

	void UnregisterPlotClaims()
	{
		if (!bRegistered)
		{
			return;
		}
		bRegistered = false;
		ADreamCityPlotActor::UnclaimHandler = nullptr;
		OnCityCompiled().Remove(Compiled);
		Compiled.Reset();
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInit);
		PostEngineInit.Reset();
		if (GEngine)
		{
			GEngine->OnLevelActorDeleted().Remove(Deleted);
		}
		Deleted.Reset();
		if (UToolMenus::TryGet())
		{
			UToolMenus::UnRegisterStartupCallback(MenusStarted);
			UToolMenus::UnregisterOwner(OwnerName);
		}
	}
}

#undef LOCTEXT_NAMESPACE
