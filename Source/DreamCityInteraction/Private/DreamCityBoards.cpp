// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBoards.h"

#include "DreamCityActor.h"
#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace DreamCity::Boards
{
	const FName BoardTag(TEXT("board"));

	FFeed::FFeed(const int32 InRows, const double InBeatSeconds)
		: Rows(FMath::Max(1, InRows))
		, BeatSeconds(FMath::Max(0.05, InBeatSeconds))
	{
	}

	void FFeed::SetAmbient(TArray<FText> InLines)
	{
		Ambient = MoveTemp(InLines);
		NextAmbient = 0;
	}

	void FFeed::Inject(const FText& Text, const int32 HoldBeats)
	{
		FDreamCityBoardEntry& Entry = Queue.AddDefaulted_GetRef();
		Entry.Text = Text;
		Entry.bInjected = true;
		Entry.HoldBeats = FMath::Max(0, HoldBeats);
	}

	FDreamCityBoardEntry FFeed::Next()
	{
		FDreamCityBoardEntry Out;
		if (!Queue.IsEmpty())
		{
			Out = Queue[0];
			Queue.RemoveAt(0);
		}
		else if (!Ambient.IsEmpty())
		{
			Out.Text = Ambient[NextAmbient % Ambient.Num()];
			NextAmbient = (NextAmbient + 1) % Ambient.Num();
		}
		Out.Serial = ++Shown;
		return Out;
	}

	void FFeed::Fill()
	{
		// Rows + 1 lines: the board full, and the one under it to come in.
		while (Lines.Num() < Rows + 1)
		{
			Lines.Add(Next());
		}
		while (Lines.Num() > Rows + 1)
		{
			Lines.RemoveAt(0);
		}
	}

	void FFeed::Advance(const double Seconds)
	{
		Fill();
		double Beats = FMath::Max(0.0, Seconds) / BeatSeconds;
		while (Beats > 0.0)
		{
			if (Hold > 0.0)
			{
				const double Stand = FMath::Min(Hold, Beats);
				Hold -= Stand;
				Beats -= Stand;
				continue;
			}
			const double Crawl = FMath::Min(1.0 - Phase, Beats);
			Phase += Crawl;
			Beats -= Crawl;
			if (Phase < 1.0 - UE_KINDA_SMALL_NUMBER)
			{
				break;
			}
			// A line's height gone up: the top one off, the one under the board wholly in, and the next under it.
			Phase = 0.0;
			Lines.RemoveAt(0);
			Lines.Add(Next());
			const FDreamCityBoardEntry& In = Lines[Rows - 1];
			Hold = In.HoldBeats;
		}
	}

	FDreamCityBoardView FFeed::View() const
	{
		FDreamCityBoardView Out;
		Out.Lines = Lines;
		Out.Scroll = static_cast<float>(Phase);
		Out.Rows = Rows;
		Out.bHeld = Hold > 0.0;
		return Out;
	}

	int32 FindScreen(const UDreamCityData& Data, const FName Anchor, const double Within)
	{
		const FDreamCityAnchor* Found = DreamCity::Anchors::Find(Data, Anchor);
		if (!Found)
		{
			return INDEX_NONE;
		}
		const FVector At = Found->World.GetLocation();
		int32 Best = INDEX_NONE;
		double BestSquared = Within * Within;
		for (int32 Index = 0; Index < Data.Points.Num(); ++Index)
		{
			const FDreamCityPoint& Point = Data.Points[Index];
			if (!Point.HasTag(DreamCity::PointTags::Screen) || !Point.HasTag(BoardTag))
			{
				continue;
			}
			const double Squared = FVector::DistSquared(Point.Location, At);
			// Nearest; of two as near, the one of the lower identity, so the same city always finds the same.
			if (Squared < BestSquared || (Squared == BestSquared && Best != INDEX_NONE && Point.Id < Data.Points[Best].Id))
			{
				BestSquared = Squared;
				Best = Index;
			}
		}
		return Best;
	}
}

UDreamCityBoardsSubsystem* UDreamCityBoardsSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityBoardsSubsystem>() : nullptr;
}

bool UDreamCityBoardsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDreamCityBoardsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityBoardsSubsystem, STATGROUP_Tickables);
}

UDreamCityBoardsSubsystem::FBoard& UDreamCityBoardsSubsystem::BoardOf(const FName Board)
{
	return Boards.FindOrAdd(Board);
}

void UDreamCityBoardsSubsystem::Configure(const FName Board, const int32 Rows, const float BeatSeconds)
{
	FBoard& Each = BoardOf(Board);
	Each.Feed.Rows = FMath::Max(1, Rows);
	Each.Feed.BeatSeconds = FMath::Max(0.05, static_cast<double>(BeatSeconds));
}

void UDreamCityBoardsSubsystem::SetAmbientEntries(const FName Board, const TArray<FText>& Entries)
{
	BoardOf(Board).Feed.SetAmbient(Entries);
}

bool UDreamCityBoardsSubsystem::InjectEntry(const FName Board, const FText& Text, const int32 HoldBeats)
{
	BoardOf(Board).Feed.Inject(Text, HoldBeats);
	FTransform Face;
	FVector2D Size;
	return FindBoard(Board, Face, Size);
}

FDreamCityBoardView UDreamCityBoardsSubsystem::GetBoardView(const FName Board) const
{
	const FBoard* Each = Boards.Find(Board);
	if (!Each)
	{
		// A board no one has run yet shows what it would first.
		DreamCity::Boards::FFeed Fresh;
		Fresh.Advance(0.0);
		return Fresh.View();
	}
	return Each->Feed.View();
}

bool UDreamCityBoardsSubsystem::FindBoard(const FName Board, FTransform& OutFace, FVector2D& OutSize) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		const UDreamCityData* City = It->City;
		const int32 Index = City ? DreamCity::Boards::FindScreen(*City, Board) : INDEX_NONE;
		if (Index != INDEX_NONE)
		{
			const FDreamCityPoint& Point = City->Points[Index];
			OutFace = FTransform(FRotationMatrix::MakeFromX(Point.Forward).ToQuat(), Point.Location) * It->GetActorTransform();
			OutSize = Point.Size;
			return true;
		}
	}
	return false;
}

void UDreamCityBoardsSubsystem::RegisterContent(const FName Board, UObject* Content)
{
	if (!Content || !Content->GetClass()->ImplementsInterface(UDreamCityScreenContent::StaticClass()))
	{
		return;
	}
	FBoard& Each = BoardOf(Board);
	Each.Contents.AddUnique(Content);
	Each.Feed.Advance(0.0);
	IDreamCityScreenContent::Execute_DrawBoard(Content, Board, Each.Feed.View());
}

void UDreamCityBoardsSubsystem::UnregisterContent(const FName Board, UObject* Content)
{
	if (FBoard* Each = Boards.Find(Board))
	{
		Each->Contents.Remove(Content);
	}
}

void UDreamCityBoardsSubsystem::Step(const float Seconds)
{
	for (TPair<FName, FBoard>& Pair : Boards)
	{
		FBoard& Each = Pair.Value;
		const FDreamCityBoardView Before = Each.Feed.View();
		Each.Feed.Advance(Seconds);
		const FDreamCityBoardView Now = Each.Feed.View();
		// A game's line wholly in: said once.
		for (int32 Row = 0; Row < FMath::Min(Now.Rows, Now.Lines.Num()); ++Row)
		{
			const FDreamCityBoardEntry& Line = Now.Lines[Row];
			if (Line.bInjected && Line.Serial > Each.Announced)
			{
				Each.Announced = Line.Serial;
				OnEntryShown.Broadcast(Pair.Key, Line);
			}
		}
		const bool bMoved = Before.Scroll != Now.Scroll || Before.bHeld != Now.bHeld || Before.Lines.Num() != Now.Lines.Num()
			|| (!Now.Lines.IsEmpty() && Before.Lines[0].Serial != Now.Lines[0].Serial);
		Each.Contents.RemoveAll([](const TWeakObjectPtr<UObject>& Content) { return !Content.IsValid(); });
		if (bMoved)
		{
			for (const TWeakObjectPtr<UObject>& Content : Each.Contents)
			{
				IDreamCityScreenContent::Execute_DrawBoard(Content.Get(), Pair.Key, Now);
			}
		}
	}
}

void UDreamCityBoardsSubsystem::Tick(const float DeltaTime)
{
	Step(DeltaTime);
}
