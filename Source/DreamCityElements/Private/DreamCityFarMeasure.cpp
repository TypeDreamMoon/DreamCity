// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarMeasure.h"

#include "DreamCityFarQuality.h"

#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "ContentStreaming.h"
#include "Dom/JsonObject.h"
#include "DreamCityActor.h"
#include "DreamCityFarComponent.h"
#include "DreamCityLog.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "DynamicRHI.h"
#include "RHIGlobals.h"
#include "Serialization/JsonSerializer.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#endif

namespace DreamCity::Far
{
	FFarBudget BudgetOf(const int32 Quality)
	{
		constexpr int64 Megabyte = 1024 * 1024;
		switch (Quality)
		{
		case Quality::Light:
			return { 1.0, 2.5, 30 * Megabyte, 0.2 };
		// Graded draws as full does: its grades far away are not made yet, nor what they would hold.
		case Quality::Full:
		case Quality::Graded:
			return { 1.5, 3.5, 100 * Megabyte, 0.2 };
		default:
			return {};
		}
	}

	namespace Measure
	{
		bool ParsePlan(const FString& Text, FPlan& Out, FString& Error)
		{
			Out = FPlan();
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines, /*bCullEmpty*/ false);
			for (int32 Number = 0; Number < Lines.Num(); ++Number)
			{
				FString Line = Lines[Number];
				int32 Remark = INDEX_NONE;
				if (Line.FindChar(TEXT('#'), Remark))
				{
					Line.LeftInline(Remark);
				}
				Line.TrimStartAndEndInline();
				if (Line.IsEmpty())
				{
					continue;
				}
				TArray<FString> Words;
				Line.ParseIntoArrayWS(Words);
				const FString& Kind = Words[0];
				const auto Fail = [&Error, Number, &Line](const TCHAR* Why)
				{
					Error = FString::Printf(TEXT("line %d (%s): %s"), Number + 1, *Line, Why);
					return false;
				};
				if (Kind == TEXT("place"))
				{
					if (Words.Num() < 7)
					{
						return Fail(TEXT("a place is its name, x, y, z, pitch and yaw, and its field of view if it says"));
					}
					FPlace& Place = Out.Places.AddDefaulted_GetRef();
					Place.Name = Words[1];
					Place.Location = FVector(FCString::Atod(*Words[2]), FCString::Atod(*Words[3]), FCString::Atod(*Words[4]));
					Place.Rotation = FRotator(FCString::Atod(*Words[5]), FCString::Atod(*Words[6]), 0.0);
					Place.Fov = Words.Num() > 7 ? FCString::Atof(*Words[7]) : 90.0f;
				}
				else if (Kind == TEXT("hour"))
				{
					for (int32 Each = 1; Each < Words.Num(); ++Each)
					{
						Out.Hours.Add(FCString::Atof(*Words[Each]));
					}
				}
				else if (Kind == TEXT("compare"))
				{
					FString Name;
					FString States;
					FString Left;
					FString Right;
					if (!Line.Mid(7).Split(TEXT(":"), &Name, &States) || !States.Split(TEXT("|"), &Left, &Right))
					{
						return Fail(TEXT("a comparison is its name, ':', A's commands, '|', B's"));
					}
					FCompare& Compare = Out.Compares.AddDefaulted_GetRef();
					Compare.Name = Name.TrimStartAndEnd();
					const auto Commands = [](const FString& Of, TArray<FString>& Into)
					{
						TArray<FString> Each;
						Of.ParseIntoArray(Each, TEXT(","));
						for (FString& Command : Each)
						{
							Command.TrimStartAndEndInline();
							if (!Command.IsEmpty())
							{
								Into.Add(Command);
							}
						}
					};
					Commands(Left, Compare.A);
					Commands(Right, Compare.B);
					if (Compare.Name.IsEmpty() || (Compare.A.IsEmpty() && Compare.B.IsEmpty()))
					{
						return Fail(TEXT("a comparison needs a name and a command"));
					}
				}
				else if (Words.Num() == 2 && (Kind == TEXT("rounds") || Kind == TEXT("frames") || Kind == TEXT("discard") || Kind == TEXT("selfrounds") || Kind == TEXT("settle")))
				{
					const double Value = FCString::Atod(*Words[1]);
					if (Value < (Kind == TEXT("discard") ? 0.0 : 1.0))
					{
						return Fail(TEXT("too few"));
					}
					int32& Count = Kind == TEXT("rounds") ? Out.Rounds : Kind == TEXT("frames") ? Out.Frames : Kind == TEXT("discard") ? Out.Discard : Out.SelfRounds;
					if (Kind == TEXT("settle"))
					{
						Out.Settle = Value;
					}
					else
					{
						Count = static_cast<int32>(Value);
					}
				}
				else
				{
					return Fail(TEXT("not a place, hour, compare, rounds, frames, discard, selfrounds or settle"));
				}
			}
			if (Out.Places.IsEmpty() || Out.Compares.IsEmpty())
			{
				Error = TEXT("a plan needs a place and a comparison");
				return false;
			}
			return true;
		}

		TArray<int32> Schedule(const int32 Rounds)
		{
			TArray<int32> Out;
			for (int32 Round = 0; Round < Rounds; ++Round)
			{
				Out.Add(Round % 2 == 0 ? 0 : 1);
				Out.Add(Round % 2 == 0 ? 1 : 0);
			}
			return Out;
		}

		double Quantile(TArray<double> Values, const double P)
		{
			if (Values.IsEmpty())
			{
				return 0.0;
			}
			Values.Sort();
			const double At = FMath::Clamp(P, 0.0, 1.0) * (Values.Num() - 1);
			const int32 Below = FMath::FloorToInt32(At);
			const int32 Above = FMath::Min(Below + 1, Values.Num() - 1);
			return FMath::Lerp(Values[Below], Values[Above], At - Below);
		}

		double Median(TArray<double> Values)
		{
			return Quantile(MoveTemp(Values), 0.5);
		}

		double FloorOf(const TConstArrayView<double> SelfDifferences)
		{
			TArray<double> Sizes;
			for (const double Each : SelfDifferences)
			{
				Sizes.Add(FMath::Abs(Each));
			}
			return Median(MoveTemp(Sizes));
		}

		FVerdict VerdictOf(const TConstArrayView<double> RoundDifferences, const double Floor)
		{
			const TArray<double> Differences(RoundDifferences.GetData(), RoundDifferences.Num());
			FVerdict Out;
			Out.Cost = Median(Differences);
			Out.Spread = Quantile(Differences, 0.75) - Quantile(Differences, 0.25);
			Out.Floor = Floor;
			const bool bSteady = !Differences.IsEmpty() && Out.Spread < MostSpread;
			Out.bTrusted = bSteady && FMath::Abs(Out.Cost) > 2.0 * Floor;
			Out.bBelowFloor = bSteady && !Out.bTrusted;
			return Out;
		}

		TArray<FResult>& Results()
		{
			static TArray<FResult> Measured;
			return Measured;
		}
	}
}

#if !UE_BUILD_SHIPPING
namespace DreamCityFarMeasurePrivate
{
	namespace Measure = DreamCity::Far::Measure;

	/** How long a state is shown before it is measured as the run warms each up, s; how many frames a steady view's middle is
	 *  taken over, and how little it may move between two such; how long it waits for that at most, s; for the shaders. */
	constexpr double WarmSeconds = 2.0;
	constexpr int32 SteadyFrames = 30;
	constexpr double SteadyMs = 0.1;
	constexpr double SteadySeconds = 20.0;
	constexpr double CompileSeconds = 60.0;

	/** The GPU's time of the last frame it finished, ms. */
	double GpuMs()
	{
		return FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	}

	/** Whether all its world asks for is loaded, its shaders compiled and its textures streamed. */
	bool Loaded(UWorld& World)
	{
		const UWorldPartitionSubsystem* Partition = World.GetSubsystem<UWorldPartitionSubsystem>();
		if ((Partition && !Partition->IsStreamingCompleted()) || IsAsyncLoading())
		{
			return false;
		}
#if WITH_EDITOR
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
		{
			return false;
		}
#endif
		return PipelineStateCache::NumActivePrecacheRequests() == 0 && IStreamingManager::Get().GetNumWantingResources() == 0;
	}

	bool Compiled()
	{
#if WITH_EDITOR
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
		{
			return false;
		}
#endif
		return PipelineStateCache::NumActivePrecacheRequests() == 0;
	}

	/** How many cells of its cities are drawn now: a change while it measures, and what it measured moved. */
	int32 DrawnCells(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (It->Far)
			{
				Count += It->Far->NumDrawnCells();
			}
		}
		return Count;
	}

	/** What its cities' far views hold, bytes, take of the game thread a frame, ms, and the highest quality they are drawn at. */
	void FarViews(UWorld& World, int64& Bytes, double& TickMs, int32& Quality)
	{
		Bytes = 0;
		TickMs = 0.0;
		Quality = INDEX_NONE;
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (const UDreamCityFarComponent* View = It->Far)
			{
				for (int32 Layer = 0; Layer < DreamCity::Far::FarLayers; ++Layer)
				{
					Bytes += View->CostOf(static_cast<DreamCity::Far::EFarLayer>(Layer)).Bytes;
				}
				TickMs += View->GetTickMs();
				Quality = FMath::Max(Quality, View->GetQuality());
			}
		}
	}

	/** A run of DreamCity.Far.Measure: its steps in turn, one or more a frame, each done when it says. */
	class FRun : public TSharedFromThis<FRun>
	{
	public:
		FRun(UWorld& InWorld, Measure::FPlan InPlan, FString InReport, const bool bInQuit)
			: World(&InWorld), Plan(MoveTemp(InPlan)), Report(MoveTemp(InReport)), bQuit(bInQuit)
		{
		}

		void Start()
		{
			// Held by its ticker alone, until it says it is done.
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self = AsShared()](const float Delta) { return Self->Tick(Delta); }));
		}

	private:
		using FStep = TFunction<bool(FRun&)>;

		/** Where it is: the place, hour and comparison measured now; its segments' frames and states; its own floor. */
		struct FNow
		{
			FString Place;
			float Hour = -1.0f;
			FString Compare;
			FString Spoilt;
			double Floor = 0.0;
			double LeastFloor = 0.0;
			TArray<double> SelfDifferences;
			TArray<double> SelfLeast;
			TArray<TArray<double>> Segments;
			TArray<int32> States;
			int32 CellsBefore = 0;
		};

		bool Tick(float)
		{
			UWorld* Into = World.Get();
			if (!Into)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("DreamCity far measure: its world is gone; stopped"));
				return false;
			}
			if (!bSetUp)
			{
				if (!Into->HasBegunPlay() || !Into->GetFirstPlayerController())
				{
					return true;
				}
				SetUp(*Into);
				bSetUp = true;
			}
			while (Steps.IsValidIndex(Next))
			{
				if (!Steps[Next](*this))
				{
					return true;
				}
				++Next;
				StepTime = FPlatformTime::Seconds();
			}
			Finish(*Into);
			return false;
		}

		double Since() const { return FPlatformTime::Seconds() - StepTime; }

		void Exec(const FString& Command) const
		{
			if (UWorld* Into = World.Get())
			{
				GEngine->Exec(Into, *Command);
			}
		}

		void Hold(const TCHAR* Name, const TCHAR* Value)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
			{
				Held.Add(Name, Variable->GetString());
				Variable->Set(Value, ECVF_SetByConsole);
			}
		}

		void SetUp(UWorld& Into)
		{
			APlayerController* Player = Into.GetFirstPlayerController();
			if (APawn* Pawn = Player->GetPawn())
			{
				Pawn->SetActorHiddenInGame(true);
				Pawn->SetActorEnableCollision(false);
				Pawn->DisableInput(Player);
			}
			Player->SetIgnoreMoveInput(true);
			Player->SetIgnoreLookInput(true);
			if (AHUD* Hud = Player->GetHUD())
			{
				Hud->bShowHUD = false;
			}
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Camera = Into.SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			Player->SetViewTarget(Camera.Get());
			// Each frame as the GPU makes it, at the screen's size, its times by pass in the CSV profile too.
			Hold(TEXT("r.VSync"), TEXT("0"));
			Hold(TEXT("t.MaxFPS"), TEXT("0"));
			Hold(TEXT("r.DynamicRes.OperationMode"), TEXT("0"));
			Hold(TEXT("r.ScreenPercentage"), TEXT("100"));
			Hold(TEXT("r.GPUCsvStatsEnabled"), TEXT("1"));
			if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Hour")))
			{
				Held.Add(TEXT("DreamCity.Hour"), Hour->GetString());
			}
#if CSV_PROFILER
			// A navigation mesh's build tasks are a stat named with a number, which crashes the profile: that category off.
			const int32 NavTasks = FCsvProfiler::GetCategoryIndex(TEXT("NavTasks"));
			if (NavTasks >= 0)
			{
				FCsvProfiler::Get()->EnableCategoryByIndex(NavTasks, false);
			}
			FCsvProfiler::Get()->BeginCapture();
#endif
			if (Plan.Hours.IsEmpty())
			{
				Plan.Hours.Add(-1.0f);
			}
			StepTime = FPlatformTime::Seconds();
			for (const Measure::FPlace& Place : Plan.Places)
			{
				for (const float Hour : Plan.Hours)
				{
					AddPlace(Place, Hour);
				}
			}
			UE_LOG(LogDreamCity, Display, TEXT("DreamCity far measure: %d places, %d hours, %d comparisons, %d steps"), Plan.Places.Num(), Plan.Hours.Num(), Plan.Compares.Num(), Steps.Num());
		}

		void Apply(const TArray<FString>& Commands) const
		{
			for (const FString& Command : Commands)
			{
				Exec(Command);
			}
		}

		/** A segment of frames: Discard thrown away, then Frames kept, of the state State. */
		void AddSegment(const int32 State)
		{
			Steps.Add([State, Skipped = 0, bOpened = false](FRun& Run) mutable
			{
				if (Skipped < Run.Plan.Discard)
				{
					++Skipped;
					return false;
				}
				if (!bOpened)
				{
					Run.Now.Segments.AddDefaulted();
					Run.Now.States.Add(State);
					bOpened = true;
					// Marked in the CSV profile, its passes' times read by the segment after.
					CSV_EVENT_GLOBAL(TEXT("DCFM %s|%g|%s|%d"), *Run.Now.Place, Run.Now.Hour, *Run.Now.Compare, State);
				}
				Run.Now.Segments.Last().Add(GpuMs());
				if (Run.Now.Segments.Last().Num() < Run.Plan.Frames)
				{
					return false;
				}
				CSV_EVENT_GLOBAL(TEXT("DCFM end"));
				return true;
			});
		}

		void AddPlace(const Measure::FPlace& Place, const float Hour)
		{
			// There, at its hour, the game going: loaded and settled; then held still.
			Steps.Add([Place, Hour](FRun& Run)
			{
				UWorld* Into = Run.World.Get();
				UGameplayStatics::SetGamePaused(Into, false);
				Run.Camera->SetActorLocationAndRotation(Place.Location, Place.Rotation);
				Run.Camera->GetCameraComponent()->SetFieldOfView(Place.Fov);
				Run.Exec(FString::Printf(TEXT("DreamCity.Hour %g"), Hour));
				Run.Now = FNow();
				Run.Now.Place = Place.Name;
				Run.Now.Hour = Hour;
				UE_LOG(LogDreamCity, Display, TEXT("DreamCity far measure: at %s, hour %g"), *Place.Name, Hour);
				return true;
			});
			Steps.Add([](FRun& Run) { return Run.Since() >= 1.0; });
			Steps.Add([](FRun& Run)
			{
				if (Loaded(*Run.World.Get()))
				{
					return Run.Since() >= 1.0;
				}
				if (Run.Since() >= Run.Plan.Settle)
				{
					Run.Now.Spoilt = TEXT("not loaded");
					return true;
				}
				return false;
			});
			Steps.Add([](FRun& Run)
			{
				UGameplayStatics::SetGamePaused(Run.World.Get(), true);
				return true;
			});
			// Every state shown once, so that its shaders are made before it is measured.
			for (const Measure::FCompare& Compare : Plan.Compares)
			{
				Steps.Add([Compare](FRun& Run) { Run.Apply(Compare.A); return true; });
				Steps.Add([](FRun& Run) { return Run.Since() >= WarmSeconds; });
				Steps.Add([Compare](FRun& Run) { Run.Apply(Compare.B); return true; });
				Steps.Add([](FRun& Run) { return Run.Since() >= WarmSeconds; });
			}
			Steps.Add([](FRun& Run)
			{
				if (Compiled())
				{
					return true;
				}
				if (Run.Since() >= CompileSeconds)
				{
					Run.Now.Spoilt = TEXT("shaders still compiling");
					return true;
				}
				return false;
			});
			// Steady: the middle of a run of frames as the one before it.
			Steps.Add([Frames = TArray<double>()](FRun& Run) mutable
			{
				Frames.Add(GpuMs());
				if (Frames.Num() >= 2 * SteadyFrames)
				{
					const TArray<double> Before(Frames.GetData() + Frames.Num() - 2 * SteadyFrames, SteadyFrames);
					const TArray<double> After(Frames.GetData() + Frames.Num() - SteadyFrames, SteadyFrames);
					if (FMath::Abs(Measure::Median(After) - Measure::Median(Before)) < SteadyMs)
					{
						return true;
					}
				}
				if (Run.Since() >= SteadySeconds)
				{
					Run.Now.Spoilt = TEXT("never steady");
					return true;
				}
				return false;
			});
			// How much the state as the game is moves against itself.
			const Measure::FCompare& First = Plan.Compares[0];
			Steps.Add([First](FRun& Run) { Run.Apply(First.B); Run.Now.Segments.Reset(); Run.Now.States.Reset(); Run.Now.Compare = TEXT("self"); return true; });
			for (int32 Round = 0; Round < Plan.SelfRounds; ++Round)
			{
				AddSegment(0);
				AddSegment(1);
			}
			Steps.Add([](FRun& Run)
			{
				for (int32 Pair = 0; Pair + 1 < Run.Now.Segments.Num(); Pair += 2)
				{
					Run.Now.SelfDifferences.Add(Measure::Median(Run.Now.Segments[Pair + 1]) - Measure::Median(Run.Now.Segments[Pair]));
					Run.Now.SelfLeast.Add(Measure::Quantile(Run.Now.Segments[Pair + 1], Measure::LeastShare) - Measure::Quantile(Run.Now.Segments[Pair], Measure::LeastShare));
				}
				Run.Now.Floor = Measure::FloorOf(Run.Now.SelfDifferences);
				Run.Now.LeastFloor = Measure::FloorOf(Run.Now.SelfLeast);
				return true;
			});
			for (const Measure::FCompare& Compare : Plan.Compares)
			{
				Steps.Add([Name = Compare.Name](FRun& Run)
				{
					Run.Now.Segments.Reset();
					Run.Now.States.Reset();
					Run.Now.Compare = Name;
					Run.Now.CellsBefore = DrawnCells(*Run.World.Get());
					return true;
				});
				for (const int32 State : Measure::Schedule(Plan.Rounds))
				{
					Steps.Add([Compare, State](FRun& Run) { Run.Apply(State == 0 ? Compare.A : Compare.B); return true; });
					AddSegment(State);
				}
				Steps.Add([Compare](FRun& Run)
				{
					Run.Apply(Compare.B);
					Run.Conclude(Compare.Name);
					return true;
				});
			}
		}

		void Conclude(const FString& Compare)
		{
			Measure::FResult Result;
			Result.Place = Now.Place;
			Result.Hour = Now.Hour;
			Result.Compare = Compare;
			Result.When = FDateTime::UtcNow();
			TArray<double> Differences;
			TArray<double> LeastDifferences;
			TArray<double> AllA;
			TArray<double> AllB;
			TArray<double> LeastA;
			TArray<double> LeastB;
			for (int32 Pair = 0; Pair + 1 < Now.Segments.Num(); Pair += 2)
			{
				const int32 A = Now.States[Pair] == 0 ? Pair : Pair + 1;
				const int32 B = A == Pair ? Pair + 1 : Pair;
				Differences.Add(Measure::Median(Now.Segments[B]) - Measure::Median(Now.Segments[A]));
				LeastA.Add(Measure::Quantile(Now.Segments[A], Measure::LeastShare));
				LeastB.Add(Measure::Quantile(Now.Segments[B], Measure::LeastShare));
				LeastDifferences.Add(LeastB.Last() - LeastA.Last());
				AllA.Append(Now.Segments[A]);
				AllB.Append(Now.Segments[B]);
			}
			Result.Least = Measure::VerdictOf(LeastDifferences, Now.LeastFloor);
			Result.Frame = Measure::VerdictOf(Differences, Now.Floor);
			Result.LeastA = Measure::Median(LeastA);
			Result.LeastB = Measure::Median(LeastB);
			Result.MedianA = Measure::Median(AllA);
			Result.MedianB = Measure::Median(AllB);
			Result.P90A = Measure::Quantile(AllA, 0.9);
			Result.P90B = Measure::Quantile(AllB, 0.9);
			Result.Spoilt = Now.Spoilt;
			if (Result.Spoilt.IsEmpty() && DrawnCells(*World.Get()) != Now.CellsBefore)
			{
				Result.Spoilt = TEXT("cells drawn changed");
			}
			Measure::Results().Add(Result);
			const auto Said = [](const Measure::FVerdict& Verdict) { return Verdict.bTrusted ? TEXT("trusted") : Verdict.bBelowFloor ? TEXT("below the floor") : TEXT("unsteady"); };
			UE_LOG(LogDreamCity, Display, TEXT("DreamCity far measure: %s, hour %g, %s: least %+.3f ms (spread %.3f, floor %.3f) %s; middle %+.3f ms (spread %.3f, floor %.3f) %s%s%s"),
				*Result.Place, Result.Hour, *Compare, Result.Least.Cost, Result.Least.Spread, Result.Least.Floor, Said(Result.Least),
				Result.Frame.Cost, Result.Frame.Spread, Result.Frame.Floor, Said(Result.Frame),
				Result.Spoilt.IsEmpty() ? TEXT("") : TEXT(", spoilt: "), *Result.Spoilt);
			const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("place"), Result.Place);
			Row->SetNumberField(TEXT("hour"), Result.Hour);
			Row->SetStringField(TEXT("compare"), Compare);
			Row->SetNumberField(TEXT("leastCost"), Result.Least.Cost);
			Row->SetNumberField(TEXT("leastSpread"), Result.Least.Spread);
			Row->SetNumberField(TEXT("leastFloor"), Result.Least.Floor);
			Row->SetBoolField(TEXT("leastTrusted"), Result.Least.bTrusted);
			Row->SetBoolField(TEXT("leastBelowFloor"), Result.Least.bBelowFloor);
			Row->SetNumberField(TEXT("leastA"), Result.LeastA);
			Row->SetNumberField(TEXT("leastB"), Result.LeastB);
			Row->SetNumberField(TEXT("cost"), Result.Frame.Cost);
			Row->SetNumberField(TEXT("spread"), Result.Frame.Spread);
			Row->SetNumberField(TEXT("floor"), Result.Frame.Floor);
			Row->SetBoolField(TEXT("trusted"), Result.Frame.bTrusted);
			Row->SetBoolField(TEXT("belowFloor"), Result.Frame.bBelowFloor);
			Row->SetNumberField(TEXT("medianA"), Result.MedianA);
			Row->SetNumberField(TEXT("medianB"), Result.MedianB);
			Row->SetNumberField(TEXT("p90A"), Result.P90A);
			Row->SetNumberField(TEXT("p90B"), Result.P90B);
			Row->SetStringField(TEXT("spoilt"), Result.Spoilt);
			Row->SetStringField(TEXT("when"), Result.When.ToIso8601());
			// What its far views hold and take of the game thread, as B left them.
			int64 Bytes = 0;
			double TickMs = 0.0;
			int32 Quality = INDEX_NONE;
			FarViews(*World.Get(), Bytes, TickMs, Quality);
			Row->SetNumberField(TEXT("farMegabytes"), Bytes / (1024.0 * 1024.0));
			Row->SetNumberField(TEXT("farTickMs"), TickMs);
			Row->SetNumberField(TEXT("quality"), Quality);
			const auto Numbers = [](TConstArrayView<double> Values)
			{
				TArray<TSharedPtr<FJsonValue>> Out;
				for (const double Value : Values)
				{
					Out.Add(MakeShared<FJsonValueNumber>(Value));
				}
				return Out;
			};
			Row->SetArrayField(TEXT("differences"), Numbers(Differences));
			Row->SetArrayField(TEXT("selfDifferences"), Numbers(Now.SelfDifferences));
			Row->SetArrayField(TEXT("leastDifferences"), Numbers(LeastDifferences));
			Row->SetArrayField(TEXT("selfLeast"), Numbers(Now.SelfLeast));
			TArray<TSharedPtr<FJsonValue>> Segments;
			for (int32 Each = 0; Each < Now.Segments.Num(); ++Each)
			{
				const TSharedRef<FJsonObject> Segment = MakeShared<FJsonObject>();
				Segment->SetNumberField(TEXT("state"), Now.States[Each]);
				Segment->SetArrayField(TEXT("frames"), Numbers(Now.Segments[Each]));
				Segments.Add(MakeShared<FJsonValueObject>(Segment));
			}
			Row->SetArrayField(TEXT("segments"), Segments);
			Rows.Add(MakeShared<FJsonValueObject>(Row));
		}

		void Finish(UWorld& Into)
		{
			UGameplayStatics::SetGamePaused(&Into, false);
			for (const TPair<FString, FString>& Each : Held)
			{
				if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Each.Key))
				{
					Variable->Set(*Each.Value, ECVF_SetByConsole);
				}
			}
#if CSV_PROFILER
			FCsvProfiler::Get()->EndCapture();
#endif
			const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
			Out->SetStringField(TEXT("rhi"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT(""));
			Out->SetStringField(TEXT("adapter"), GRHIAdapterName);
			Out->SetArrayField(TEXT("results"), Rows);
			FString Text;
			FJsonSerializer::Serialize(Out, TJsonWriterFactory<>::Create(&Text));
			FFileHelper::SaveStringToFile(Text, *Report);
			UE_LOG(LogDreamCity, Display, TEXT("DreamCity far measure: done, %d results, written to %s"), Rows.Num(), *Report);
			if (bQuit)
			{
				FPlatformMisc::RequestExit(false);
			}
		}

		TWeakObjectPtr<UWorld> World;
		Measure::FPlan Plan;
		FString Report;
		bool bQuit = false;
		bool bSetUp = false;
		FTSTicker::FDelegateHandle Ticker;
		TArray<FStep> Steps;
		int32 Next = 0;
		double StepTime = 0.0;
		FNow Now;
		TWeakObjectPtr<ACameraActor> Camera;
		TMap<FString, FString> Held;
		TArray<TSharedPtr<FJsonValue>> Rows;
	};

	FAutoConsoleCommandWithWorldAndArgs MeasureCommand(TEXT("DreamCity.Far.Measure"),
		TEXT("DreamCity.Far.Measure <plan> [report.json] [quit]: in a game, at each place and hour of the plan (Far.md, How it is measured), loaded, held still and warmed up, each comparison's B against its A in turns, against how much B moves against itself; the GPU's frame time's verdicts logged and written to the report (Saved/DreamCityFar/measure-<time>.json where it says none), shown by the gameplay debugger. Quits after, if it says."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.IsEmpty() || !World)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("DreamCity far measure: DreamCity.Far.Measure <plan> [report.json] [quit], in a game"));
				return;
			}
			FString Text;
			Measure::FPlan Plan;
			FString Error;
			if (!FFileHelper::LoadFileToString(Text, *Args[0]) || !Measure::ParsePlan(Text, Plan, Error))
			{
				UE_LOG(LogDreamCity, Warning, TEXT("DreamCity far measure: %s: %s"), *Args[0], Error.IsEmpty() ? TEXT("not read") : *Error);
				return;
			}
			const bool bQuit = Args.Contains(TEXT("quit"));
			const FString Report = Args.Num() > 1 && Args[1] != TEXT("quit") ? Args[1]
				: FPaths::ProjectSavedDir() / TEXT("DreamCityFar") / FString::Printf(TEXT("measure-%s.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
			MakeShared<FRun>(*World, MoveTemp(Plan), Report, bQuit)->Start();
		}));
}
#endif
