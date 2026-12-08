// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySpotUser.h"

DEFINE_LOG_CATEGORY(LogDreamCityInteraction);

FString FDreamCitySpotRef::ToString() const
{
	return FString::Printf(TEXT("%d/%d/%d"), Source, Item, Point);
}

FDreamCitySpotUser FDreamCitySpotUser::OfPlayer(const int32 Index)
{
	FDreamCitySpotUser User;
	User.Kind = EDreamCitySpotUserKind::Player;
	User.Number = Index;
	return User;
}

FDreamCitySpotUser FDreamCitySpotUser::OfCast(const FName Name)
{
	FDreamCitySpotUser User;
	User.Kind = EDreamCitySpotUserKind::CastMember;
	User.Name = Name;
	return User;
}

FDreamCitySpotUser FDreamCitySpotUser::OfNpc(const FName Id, UObject* Actor)
{
	FDreamCitySpotUser User;
	User.Kind = EDreamCitySpotUserKind::Npc;
	User.Name = Id;
	User.Object = Actor;
	return User;
}

FDreamCitySpotUser FDreamCitySpotUser::OfPerson(const UObject* Crowd, const int32 Number)
{
	FDreamCitySpotUser User;
	User.Kind = EDreamCitySpotUserKind::Person;
	User.Number = Number;
	User.Object = const_cast<UObject*>(Crowd);
	return User;
}

bool FDreamCitySpotUser::IsKept() const
{
	switch (Kind)
	{
	case EDreamCitySpotUserKind::Player:
	case EDreamCitySpotUserKind::CastMember:
		return true;
	case EDreamCitySpotUserKind::Npc:
		return !Name.IsNone();
	default:
		return false;
	}
}

bool FDreamCitySpotUser::operator==(const FDreamCitySpotUser& Other) const
{
	if (Kind != Other.Kind)
	{
		return false;
	}
	switch (Kind)
	{
	case EDreamCitySpotUserKind::Player:
		return Number == Other.Number;
	case EDreamCitySpotUserKind::CastMember:
		return Name == Other.Name;
	case EDreamCitySpotUserKind::Npc:
		// Known by its id where the game gives one -- what a save keeps -- else by its actor.
		return !Name.IsNone() || !Other.Name.IsNone() ? Name == Other.Name : Object == Other.Object;
	case EDreamCitySpotUserKind::Person:
		return Number == Other.Number && Object == Other.Object;
	default:
		return true;
	}
}

FString FDreamCitySpotUser::ToString() const
{
	switch (Kind)
	{
	case EDreamCitySpotUserKind::Player:
		return FString::Printf(TEXT("player %d"), Number);
	case EDreamCitySpotUserKind::CastMember:
		return FString::Printf(TEXT("cast %s"), *Name.ToString());
	case EDreamCitySpotUserKind::Npc:
		return !Name.IsNone() ? FString::Printf(TEXT("npc %s"), *Name.ToString()) : FString::Printf(TEXT("npc %s"), *GetNameSafe(Object.Get()));
	case EDreamCitySpotUserKind::Person:
		return FString::Printf(TEXT("person %d"), Number);
	default:
		return TEXT("nobody");
	}
}

uint32 GetTypeHash(const FDreamCitySpotUser& User)
{
	// What == tells them apart by, and nothing more: a game's character known by its id hashes alike with its actor or without.
	const uint32 Kind = ::GetTypeHash(static_cast<uint8>(User.Kind));
	switch (User.Kind)
	{
	case EDreamCitySpotUserKind::Player:
		return HashCombineFast(Kind, ::GetTypeHash(User.Number));
	case EDreamCitySpotUserKind::CastMember:
		return HashCombineFast(Kind, GetTypeHash(User.Name));
	case EDreamCitySpotUserKind::Npc:
		return HashCombineFast(Kind, !User.Name.IsNone() ? GetTypeHash(User.Name) : GetTypeHash(User.Object));
	case EDreamCitySpotUserKind::Person:
		return HashCombineFast(HashCombineFast(Kind, ::GetTypeHash(User.Number)), GetTypeHash(User.Object));
	default:
		return Kind;
	}
}
