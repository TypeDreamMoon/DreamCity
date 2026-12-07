// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "UObject/Interface.h"
#include "DreamCityBoards.generated.h"

class UDreamCityData;

/** One line of a board: what it says, and whether a game put it there (drawn as every other is). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBoardEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	FText Text;

	/** A game's (UDreamCityBoardsSubsystem::InjectEntry), not the board's own run of lines. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	bool bInjected = false;

	/** How many beats the board stands still once this line is wholly in. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	int32 HoldBeats = 0;

	/** The how-manyth line the board has shown, from 1: what tells two lines of the same words apart. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	int32 Serial = 0;
};

/** What a board shows now: its lines top to bottom, and how far into a line's height they have crawled up. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBoardView
{
	GENERATED_BODY()

	/** Rows + 1 lines: at Scroll 0 the first Rows fill the board and the last waits under it; as Scroll goes to 1 they all go
	 *  up a line's height, the first leaving at the top and the last coming in at the bottom. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	TArray<FDreamCityBoardEntry> Lines;

	/** 0 to 1: how far into the next line the crawl is, in lines. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	float Scroll = 0.0f;

	/** How many lines fill the board. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	int32 Rows = 0;

	/** Standing still, a line held. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Boards")
	bool bHeld = false;
};

namespace DreamCity::Boards
{
	/** The tag a board's screen is marked with besides "screen": point(("screen", "board"), Size = (w, h)). */
	DREAMCITYINTERACTION_API extern const FName BoardTag;

	/**
	 * A board's run of lines: they crawl up one line a beat, every line alike, from the lines a game injects -- each as soon as
	 * the line before it is in -- and between them the board's own, round and round. A line holding beats stands the board still
	 * that many beats once it is wholly in, then the crawl goes on as before. Nothing in it is random: the same calls, the same
	 * board.
	 */
	struct DREAMCITYINTERACTION_API FFeed
	{
		explicit FFeed(int32 InRows = 6, double InBeatSeconds = 1.5);

		/** The board's own lines, shown in turn whenever no injected line is waiting. */
		void SetAmbient(TArray<FText> Lines);

		/** A game's line, to come in after those already waiting, holding the board HoldBeats beats once in. */
		void Inject(const FText& Text, int32 HoldBeats);

		/** Seconds go by. */
		void Advance(double Seconds);

		FDreamCityBoardView View() const;

		int32 Rows = 6;
		double BeatSeconds = 1.5;

		/** Injected lines not yet come in. */
		int32 Waiting() const { return Queue.Num(); }

	private:
		FDreamCityBoardEntry Next();
		void Fill();

		TArray<FDreamCityBoardEntry> Lines;
		TArray<FDreamCityBoardEntry> Queue;
		TArray<FText> Ambient;
		int32 NextAmbient = 0;
		int32 Shown = 0;
		/** Beats into the crawl to the next line, 0 to 1; and beats still to stand. */
		double Phase = 0.0;
		double Hold = 0.0;
	};

	/**
	 * The point of Data's that is the board an anchor names: of the screens marked a board (BoardTag), the nearest the anchor
	 * where its bake put it, no farther than Within (cm, in the city's space). INDEX_NONE for none, or no such anchor.
	 */
	DREAMCITYINTERACTION_API int32 FindScreen(const UDreamCityData& Data, FName Anchor, double Within = 8000.0);
}

UINTERFACE(BlueprintType, MinimalAPI)
class UDreamCityScreenContent : public UInterface
{
	GENERATED_BODY()
};

/**
 * What draws a board (Runtime.md, Boards): a DreamGUI page, a widget, an actor -- anything given a board's lines to draw as the
 * board moves (UDreamCityBoardsSubsystem::RegisterContent). Dream City draws nothing on a screen itself.
 */
class DREAMCITYINTERACTION_API IDreamCityScreenContent
{
	GENERATED_BODY()

public:
	/** The board named Board shows View now: each frame its lines move, and once as it is registered. */
	UFUNCTION(BlueprintNativeEvent, Category = "Dream City|Boards")
	void DrawBoard(FName Board, const FDreamCityBoardView& View);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDreamCityBoardEntryEvent, FName, Board, const FDreamCityBoardEntry&, Entry);

/**
 * A world's boards (Runtime.md, Boards): screens over a plaza or a street a game writes on, each named by the anchor it is
 * found at -- PLAZA_BOARD, AD_STREET -- and run as DreamCity::Boards::FFeed: the board's own lines crawling up a line a beat,
 * and a game's lines, injected, coming in between them in the same hand and at the same pace, standing a beat once in. What
 * draws a board is registered for it (IDreamCityScreenContent), and is given its lines each frame they move. Game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityBoardsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityBoardsSubsystem* Get(const UObject* Context);

	/** How many lines fill the board, and how long a line takes to crawl in, seconds. A board not yet run is made so. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards")
	void Configure(FName Board, int32 Rows = 6, float BeatSeconds = 1.5f);

	/** The board's own lines, in turn. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards")
	void SetAmbientEntries(FName Board, const TArray<FText>& Entries);

	/** A game's line on the board, coming in after any waiting and holding it HoldBeats beats once in. True where a city in the
	 *  world has the board's screen (FindBoard); the line is kept either way. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards", meta = (AdvancedDisplay = "HoldBeats"))
	bool InjectEntry(FName Board, const FText& Text, int32 HoldBeats = 1);

	/** What the board shows now. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Boards")
	FDreamCityBoardView GetBoardView(FName Board) const;

	/** Where the board's screen is in the world: its face's middle, facing out along X, and how big, cm. False for none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards")
	bool FindBoard(FName Board, FTransform& OutFace, FVector2D& OutSize) const;

	/** Content draws the board from now on (IDreamCityScreenContent): given its lines now and each frame they move. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards")
	void RegisterContent(FName Board, UObject* Content);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Boards")
	void UnregisterContent(FName Board, UObject* Content);

	/** A game's line has come in on a board. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City|Boards")
	FDreamCityBoardEntryEvent OnEntryShown;

	/** Runs the boards on by Seconds as a frame does: for tests and for a game that steps them itself. */
	void Step(float Seconds);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	struct FBoard
	{
		DreamCity::Boards::FFeed Feed;
		int32 Announced = 0;
		TArray<TWeakObjectPtr<UObject>> Contents;
	};

	FBoard& BoardOf(FName Board);

	TMap<FName, FBoard> Boards;
};
