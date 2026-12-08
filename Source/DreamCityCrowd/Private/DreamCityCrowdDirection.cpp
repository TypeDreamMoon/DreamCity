// Copyright DreamMoon. All Rights Reserved.

// What a game directs of a crowd (Life.md, Profiles): its profile, where none of it comes, who fades from sight, who drops frames.

#include "DreamCityCrowdComponent.h"

#include "DreamCityAgents.h"
#include "DreamCityAgentsStats.h"
#include "DreamCityLaneGraph.h"
#include "Algo/Compare.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"

namespace DreamCityCrowdDirectionPrivate
{
	/** Of a walk edge, whether any of it is in Volume, or near enough to come into it, by its points and the middles between. */
	bool Touches(const FDreamCityFadeOut& Volume, const FDreamCityWalkEdge& Edge)
	{
		for (int32 Index = 0; Index < Edge.Points.Num(); ++Index)
		{
			if (Volume.Touches(Edge.Points[Index], 100.0)
				|| (Index > 0 && Volume.Touches((Edge.Points[Index - 1] + Edge.Points[Index]) * 0.5, FVector::Dist(Edge.Points[Index - 1], Edge.Points[Index]) * 0.5)))
			{
				return true;
			}
		}
		return false;
	}

	/** Frames dropped are counted at 30 a second. */
	constexpr double GlitchFrameRate = 30.0;
}

void UDreamCityCrowdComponent::SetProfile(const FDreamCityCrowdProfile& Profile)
{
	OwnProfile = Profile;
	bProfileNew = true;
}

void UDreamCityCrowdComponent::ClearProfile()
{
	OwnProfile.Reset();
	bProfileNew = true;
}

FDreamCityCrowdProfile UDreamCityCrowdComponent::GetProfile() const
{
	if (OwnProfile)
	{
		return *OwnProfile;
	}
	const UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(this);
	return Direction ? Direction->GetCrowdProfile() : FDreamCityCrowdProfile();
}

bool UDreamCityCrowdComponent::TakesStimuli() const
{
	return ProfileNow.bReactToStimuli && !bReactionsOff;
}

double UDreamCityCrowdComponent::GaitDistance() const
{
	return Sim && ProfileNow.bSyncedGait ? double(ProfileNow.SyncedPace) * Sim->GetTime() : -1.0;
}

FVector2f UDreamCityCrowdComponent::FadeOf(const uint32 Number) const
{
	const FFading* Is = Sim ? Fading.Find(Number) : nullptr;
	if (!Is)
	{
		return FVector2f::ZeroVector;
	}
	const double Since = Sim->GetTime() - Is->From;
	const float Whiten = Is->WhitenTime > 0.0f ? float(FMath::Clamp(Since / Is->WhitenTime, 0.0, 1.0)) : 0.0f;
	const float Fade = Since < Is->WhitenTime ? 0.0f : Is->FadeTime > 0.0f ? float(FMath::Clamp((Since - Is->WhitenTime) / Is->FadeTime, 0.0, 1.0)) : 1.0f;
	return FVector2f(Whiten, Fade);
}

void UDreamCityCrowdComponent::TendDirection()
{
	using namespace DreamCityCrowdDirectionPrivate;
	UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(this);
	const int32 Revision = Direction ? Direction->GetRevision() : 0;
	if (!Sim || (Revision == DirectionSeen && !bProfileNew))
	{
		return;
	}
	DirectionSeen = Revision;
	bProfileNew = false;
	ProfileNow = GetProfile();
	bReactionsOff = Direction && Direction->AreReactionsOff();
	Sim->SetSyncedPace(ProfileNow.bSyncedGait ? double(FMath::Max(ProfileNow.SyncedPace, 1.0f)) : 0.0);
	Sim->SetJaywalkShare(ProfileNow.JaywalkShare >= 0.0f ? double(ProfileNow.JaywalkShare) : double(JaywalkShare));
	if (ProfileNow.GlitchEvery <= 0.0f)
	{
		Glitching.Reset();
		GlitchOwed = 0.0;
	}

	// Where none comes: the game's areas, those kept out of shut to them; and where they fade, every edge any of it is near.
	TArray<FDreamCityNoCrowdArea> Areas;
	FadeOuts.Reset();
	if (Direction)
	{
		Direction->GetNoCrowdAreas(Areas);
		Direction->GetFadeOuts(FadeOuts);
	}
	const FDreamCityWalkGraph& Walks = Sim->GetWalks();
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	TBitArray<> None(false, Edges.Num());
	TArray<FDreamCityShutEdge> KeptOut;
	for (const FDreamCityNoCrowdArea& Area : Areas)
	{
		for (const int32 Edge : Walks.EdgesNear(Area.Center, Area.Radius))
		{
			None[Edge] = true;
			// Shut where it comes nearest the middle: off it, away from the middle, never through it.
			if (Area.bKeepOut)
			{
				KeptOut.Add({ Edge, Walks.NearestAlong(Edge, Area.Center) });
			}
		}
		if (Area.bClearNow)
		{
			FDreamCityFadeOut& Clear = FadeOuts.AddDefaulted_GetRef();
			Clear.Shape = EDreamCityFadeShape::Sphere;
			Clear.Center = Area.Center;
			Clear.Radius = Area.Radius;
			Clear.bVehiclesToo = false;
		}
	}
	for (const FDreamCityFadeOut& Volume : FadeOuts)
	{
		for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
		{
			None[Edge] = None[Edge] || Touches(Volume, Edges[Edge]);
		}
	}
	Sim->SetNoneCome(MoveTemp(None));
	if (Direction)
	{
		KeptOut.StableSort([](const FDreamCityShutEdge& A, const FDreamCityShutEdge& B) { return A.Edge < B.Edge; });
		const TArray<FDreamCityShutEdge>* Was = ShutBySource.Find(Direction);
		const bool bSame = Was ? Was->Num() == KeptOut.Num() && Algo::Compare(*Was, KeptOut, [](const FDreamCityShutEdge& A, const FDreamCityShutEdge& B) { return A.Edge == B.Edge && A.At == B.At; })
			: KeptOut.IsEmpty();
		if (!bSame)
		{
			SetClosedWalkEdges(Direction, MoveTemp(KeptOut));
		}
	}
}

void UDreamCityCrowdComponent::TendPlayersMet()
{
	TArray<FDreamCityPasser> Passers;
	TArray<APawn*> OnFoot;
	if (ProfileNow.PlayerContact == EDreamCityPlayerContact::StepAround)
	{
		for (APawn* Pawn : PlayerPawns())
		{
			if (!Cast<ACharacter>(Pawn))
			{
				continue;
			}
			OnFoot.Add(Pawn);
			const FBox Extent = Pawn->GetComponentsBoundingBox();
			if (!Extent.IsValid)
			{
				continue;
			}
			FDreamCityPasser& Passer = Passers.AddDefaulted_GetRef();
			Passer.Location = FVector(Extent.GetCenter().X, Extent.GetCenter().Y, Extent.Min.Z);
			Passer.Velocity = Pawn->GetVelocity();
			Passer.Radius = FMath::Max(FMath::Min(Extent.GetExtent().X, Extent.GetExtent().Y), 20.0);
		}
	}
	if (!Passers.IsEmpty() || bPassersTold)
	{
		bPassersTold = !Passers.IsEmpty();
		Sim->SetPassers(MoveTemp(Passers));
	}
	TendPassingThrough(OnFoot);
}

void UDreamCityCrowdComponent::TendPassingThrough(const TConstArrayView<APawn*> Players)
{
	// No longer so -- not StepAround, the player or the actor gone -- told again.
	for (auto It = PassingThrough.CreateIterator(); It; ++It)
	{
		APawn* Player = It.Value().Key.Get();
		AActor* Made = It.Value().Value.Get();
		if (!Player || !Made || !Players.Contains(Player) || !MadeActors.Contains(Made))
		{
			if (Player && Made)
			{
				Player->MoveIgnoreActorRemove(Made);
			}
			It.RemoveCurrent();
		}
	}
	// Each player's moves through each of the crowd's actors; the actors themselves still pawns to everyone else, and to the
	// doors that look for anyone in their way.
	for (APawn* Player : Players)
	{
		for (AActor* Made : MadeActors)
		{
			const TPair<TObjectKey<APawn>, TObjectKey<AActor>> Key(Player, Made);
			if (IsValid(Made) && !PassingThrough.Contains(Key))
			{
				Player->MoveIgnoreActorAdd(Made);
				PassingThrough.Add(Key, { Player, Made });
			}
		}
	}
}

void UDreamCityCrowdComponent::TendFades()
{
	if (!Sim || (FadeOuts.IsEmpty() && Fading.IsEmpty()))
	{
		return;
	}
	const double Now = Sim->GetTime();
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	TSet<uint32> Present;
	TArray<TPair<FDreamCityAgentHandle, uint32>> Gone;
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		// The cast and those a game keeps are the game's: never faded.
		if (Person.bKept || CastNumbers.Contains(Person.Number))
		{
			return;
		}
		Present.Add(Person.Number);
		FFading* Is = Fading.Find(Person.Number);
		if (!Is && !FadeOuts.IsEmpty())
		{
			const AActor* Actor = Near.IsValidIndex(Slot) && Near[Slot].Number == Person.Number ? Near[Slot].Actor.Get() : nullptr;
			const FVector Here = Actor ? Actor->GetActorLocation() : Sim->LocationOf(Person.Place);
			for (const FDreamCityFadeOut& Volume : FadeOuts)
			{
				if (Volume.Contains(Here))
				{
					Is = &Fading.Add(Person.Number, { Now, FMath::Max(Volume.WhitenTime, 0.0f), FMath::Max(Volume.FadeTime, 0.0f) });
					break;
				}
			}
		}
		if (Is && Now - Is->From >= double(Is->WhitenTime + Is->FadeTime))
		{
			Gone.Emplace(Crowd.HandleOf(Slot), Person.Number);
		}
	});
	for (auto It = Fading.CreateIterator(); It; ++It)
	{
		if (!Present.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	// Faded: gone from the crowd, what they held let go of, nothing told of it.
	for (const TPair<FDreamCityAgentHandle, uint32>& Each : Gone)
	{
		LetGoOf(Each.Value);
		Reactions.Remove(Each.Value);
		Glitching.Remove(Each.Value);
		Fading.Remove(Each.Value);
		Sim->Remove(Each.Key);
		++FadedAway;
	}
}

void UDreamCityCrowdComponent::TendGlitches(const TConstArrayView<FDreamCityViewer> Viewers)
{
	using namespace DreamCityCrowdDirectionPrivate;
	if (!Sim || ProfileNow.GlitchEvery <= 0.0f)
	{
		return;
	}
	const double Now = Sim->GetTime();
	for (auto It = Glitching.CreateIterator(); It; ++It)
	{
		if (Now >= It.Value().Until)
		{
			It.RemoveCurrent();
		}
	}
	if (Viewers.IsEmpty())
	{
		return;
	}
	// As many as the time says, however many are seen: one owed, one of those seen, by the count so far.
	const UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(this);
	const double Every = Direction && !OwnProfile ? double(Direction->GlitchEveryOf(Viewers[0].Location)) : double(ProfileNow.GlitchEvery);
	if (Every <= 0.0)
	{
		return;
	}
	GlitchOwed += Clock.Step / Every;
	if (GlitchOwed < 1.0)
	{
		return;
	}
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	TArray<int32> Seen;
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		if (!Glitching.Contains(Person.Number) && !Fading.Contains(Person.Number)
			&& DreamCity::Agents::IsSeen(Sim->LocationOf(Person.Place), Sim->GetKinds()[Person.Kind].Radius, Viewers, ViewDistance))
		{
			Seen.Add(Slot);
		}
	});
	if (Seen.IsEmpty())
	{
		GlitchOwed = FMath::Min(GlitchOwed, 1.0);
		return;
	}
	GlitchOwed -= 1.0;
	const uint32 Hash = HashCombineFast(GetTypeHash(GlitchesBegun), 0x6c697665u);
	const int32 Slot = Seen[int32(Hash % uint32(Seen.Num()))];
	const int32 Least = FMath::Max(ProfileNow.GlitchFrames.Min, 1);
	const int32 Most = FMath::Max(ProfileNow.GlitchFrames.Max, Least);
	const int32 Frames = Least + int32(HashCombineFast(Hash, 0x66u) % uint32(Most - Least + 1));
	Glitching.Add(Crowd[Slot].Number, { Now + Frames / GlitchFrameRate, Sim->TransformOf(Slot, 1.0) });
	++GlitchesBegun;
}
