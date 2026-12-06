// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityId.h"

#include "Hash/xxhash.h"

namespace DreamCityIdPrivate
{
	struct FKindName
	{
		EDreamCityIdKind Kind;
		const TCHAR* Name;
	};

	// The string form's names. Like the byte encoding, these are persisted (override files, the sidecar).
	constexpr FKindName KindNames[] =
	{
		{ EDreamCityIdKind::None, TEXT("none") },
		{ EDreamCityIdKind::City, TEXT("city") },
		{ EDreamCityIdKind::Source, TEXT("source") },
		{ EDreamCityIdKind::Edge, TEXT("edge") },
		{ EDreamCityIdKind::Node, TEXT("node") },
		{ EDreamCityIdKind::Face, TEXT("face") },
		{ EDreamCityIdKind::Lot, TEXT("lot") },
		{ EDreamCityIdKind::Building, TEXT("building") },
		{ EDreamCityIdKind::Scope, TEXT("scope") },
		{ EDreamCityIdKind::Instance, TEXT("instance") },
		{ EDreamCityIdKind::District, TEXT("district") },
		{ EDreamCityIdKind::Class, TEXT("class") },
		{ EDreamCityIdKind::Grammar, TEXT("grammar") },
		{ EDreamCityIdKind::Rule, TEXT("rule") },
		{ EDreamCityIdKind::KitSlot, TEXT("kitslot") },
		{ EDreamCityIdKind::Party, TEXT("party") },
		{ EDreamCityIdKind::Seed, TEXT("seed") },
		{ EDreamCityIdKind::Lane, TEXT("lane") },
		{ EDreamCityIdKind::Movement, TEXT("movement") },
		{ EDreamCityIdKind::Rail, TEXT("rail") },
		{ EDreamCityIdKind::Station, TEXT("station") },
		{ EDreamCityIdKind::Street, TEXT("street") },
		{ EDreamCityIdKind::Room, TEXT("room") },
		{ EDreamCityIdKind::Address, TEXT("address") },
		{ EDreamCityIdKind::Blockade, TEXT("blockade") },
	};
}

const TCHAR* FDreamCityId::KindName(const EDreamCityIdKind InKind)
{
	for (const DreamCityIdPrivate::FKindName& Entry : DreamCityIdPrivate::KindNames)
	{
		if (Entry.Kind == InKind)
		{
			return Entry.Name;
		}
	}
	return TEXT("unknown");
}

FString FDreamCityId::ToString() const
{
	return FString::Printf(TEXT("DC:%s:%016llx"), KindName(Kind), static_cast<unsigned long long>(Value));
}

bool FDreamCityId::Parse(const FStringView Text, FDreamCityId& OutId)
{
	if (!Text.StartsWith(TEXT("DC:")))
	{
		return false;
	}
	const FStringView Rest = Text.RightChop(3);
	int32 Colon = INDEX_NONE;
	if (!Rest.FindChar(TEXT(':'), Colon))
	{
		return false;
	}
	const FStringView Name = Rest.Left(Colon);
	const FStringView Hex = Rest.RightChop(Colon + 1);
	if (Hex.Len() != 16)
	{
		return false;
	}

	EDreamCityIdKind Kind = EDreamCityIdKind::None;
	bool bKnown = false;
	for (const DreamCityIdPrivate::FKindName& Entry : DreamCityIdPrivate::KindNames)
	{
		if (Name.Equals(Entry.Name, ESearchCase::CaseSensitive))
		{
			Kind = Entry.Kind;
			bKnown = true;
			break;
		}
	}
	if (!bKnown || Kind == EDreamCityIdKind::None)
	{
		return false;
	}

	uint64 Value = 0;
	for (const TCHAR Character : Hex)
	{
		Value <<= 4;
		if (Character >= TEXT('0') && Character <= TEXT('9'))
		{
			Value |= static_cast<uint64>(Character - TEXT('0'));
		}
		else if (Character >= TEXT('a') && Character <= TEXT('f'))
		{
			Value |= static_cast<uint64>(Character - TEXT('a') + 10);
		}
		else
		{
			return false;
		}
	}
	OutId = FDreamCityId(Kind, Value);
	return true;
}

FDreamCityIdBuilder::FDreamCityIdBuilder(const EDreamCityIdKind InKind, const FDreamCityId& Parent, const bool bInRecordRecipe)
	: Kind(InKind)
	, bRecordRecipe(bInRecordRecipe)
{
	Bytes.Reserve(64);
	const uint8 KindByte = static_cast<uint8>(Kind);
	WriteBytes(&KindByte, 1);
	WriteUInt64(Parent.IsValid() ? Parent.Value : 0);
	if (bRecordRecipe)
	{
		RecipeText = FString(FDreamCityId::KindName(Kind)) + TEXT("(");
		if (Parent.IsValid())
		{
			AppendRecipe(Parent.ToString());
		}
	}
}

void FDreamCityIdBuilder::WriteBytes(const void* Data, const int32 Size)
{
	Bytes.Append(static_cast<const uint8*>(Data), Size);
}

void FDreamCityIdBuilder::WriteUInt64(const uint64 Value)
{
	uint8 Little[8];
	for (int32 Index = 0; Index < 8; ++Index)
	{
		Little[Index] = static_cast<uint8>(Value >> (8 * Index));
	}
	WriteBytes(Little, 8);
}

void FDreamCityIdBuilder::WriteIdBytes(const FDreamCityId& Value)
{
	const uint8 KindByte = static_cast<uint8>(Value.Kind);
	WriteBytes(&KindByte, 1);
	WriteUInt64(Value.Value);
}

void FDreamCityIdBuilder::AppendRecipe(const FString& Part)
{
	if (RecipeFields++ > 0)
	{
		RecipeText += TEXT(", ");
	}
	RecipeText += Part;
}

FDreamCityIdBuilder& FDreamCityIdBuilder::Int(const int64 Value)
{
	WriteUInt64(static_cast<uint64>(Value));
	if (bRecordRecipe)
	{
		AppendRecipe(LexToString(Value));
	}
	return *this;
}

FDreamCityIdBuilder& FDreamCityIdBuilder::Id(const FDreamCityId& Value)
{
	WriteIdBytes(Value);
	if (bRecordRecipe)
	{
		AppendRecipe(Value.ToString());
	}
	return *this;
}

FDreamCityIdBuilder& FDreamCityIdBuilder::Text(const FStringView Value)
{
	const FTCHARToUTF8 Utf8(Value.GetData(), Value.Len());
	WriteUInt64(static_cast<uint64>(Utf8.Length()));
	WriteBytes(Utf8.Get(), Utf8.Length());
	if (bRecordRecipe)
	{
		AppendRecipe(FString::Printf(TEXT("\"%.*s\""), Value.Len(), Value.GetData()));
	}
	return *this;
}

FDreamCityIdBuilder& FDreamCityIdBuilder::Guid(const FGuid& Value)
{
	for (const uint32 Part : { Value.A, Value.B, Value.C, Value.D })
	{
		uint8 Little[4];
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Little[Index] = static_cast<uint8>(Part >> (8 * Index));
		}
		WriteBytes(Little, 4);
	}
	if (bRecordRecipe)
	{
		AppendRecipe(Value.ToString(EGuidFormats::DigitsWithHyphensLower));
	}
	return *this;
}

FDreamCityIdBuilder& FDreamCityIdBuilder::IdSet(const TArrayView<const FDreamCityId> Values)
{
	TArray<FDreamCityId> Sorted(Values.GetData(), Values.Num());
	Sorted.Sort();
	WriteUInt64(static_cast<uint64>(Sorted.Num()));
	for (const FDreamCityId& Value : Sorted)
	{
		WriteIdBytes(Value);
	}
	if (bRecordRecipe)
	{
		TArray<FString> Parts;
		for (const FDreamCityId& Value : Sorted)
		{
			Parts.Add(Value.ToString());
		}
		AppendRecipe(TEXT("{") + FString::Join(Parts, TEXT(", ")) + TEXT("}"));
	}
	return *this;
}

FDreamCityId FDreamCityIdBuilder::Build() const
{
	return FDreamCityId(Kind, FXxHash64::HashBuffer(Bytes.GetData(), Bytes.Num()).Hash);
}
