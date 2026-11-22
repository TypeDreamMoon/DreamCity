// Copyright DreamMoon. All Rights Reserved.

// Identities and seeds are saved -- in compiled cities, in override files, in the identity sidecar -- so their
// encoding is pinned here: the bytes hashed are rebuilt by hand from the documented layout, and a few recipes
// keep known values. A test here going red means every saved identity would change.

#include "DreamCityId.h"
#include "DreamCityRandom.h"
#include "Hash/xxhash.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityIdTests
{
	void AppendLittle(TArray<uint8>& Bytes, const uint64 Value, const int32 Count)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Bytes.Add(static_cast<uint8>(Value >> (8 * Index)));
		}
	}

	void AppendId(TArray<uint8>& Bytes, const EDreamCityIdKind Kind, const uint64 Value)
	{
		Bytes.Add(static_cast<uint8>(Kind));
		AppendLittle(Bytes, Value, 8);
	}

	uint64 HashOf(const TArray<uint8>& Bytes)
	{
		return FXxHash64::HashBuffer(Bytes.GetData(), Bytes.Num()).Hash;
	}
}

namespace DreamCityIdTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdBytesTest, "DreamCity.Core.Ids.TheBytesHashedAreTheDocumentedOnes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdBytesTest::RunTest(const FString& Parameters)
{
	// face( 7, "Core", edge 0x1122, {edge 3, edge 1} ) with no parent.
	{
		TArray<uint8> Bytes;
		Bytes.Add(static_cast<uint8>(EDreamCityIdKind::Face));
		AppendLittle(Bytes, 0, 8);
		AppendLittle(Bytes, 7, 8);
		AppendLittle(Bytes, 4, 8);
		Bytes.Append({ 'C', 'o', 'r', 'e' });
		AppendId(Bytes, EDreamCityIdKind::Edge, 0x1122);
		AppendLittle(Bytes, 2, 8);
		AppendId(Bytes, EDreamCityIdKind::Edge, 1);
		AppendId(Bytes, EDreamCityIdKind::Edge, 3);

		const FDreamCityId Edge1(EDreamCityIdKind::Edge, 1);
		const FDreamCityId Edge3(EDreamCityIdKind::Edge, 3);
		const FDreamCityId Built = FDreamCityIdBuilder(EDreamCityIdKind::Face)
			.Int(7)
			.Text(TEXT("Core"))
			.Id(FDreamCityId(EDreamCityIdKind::Edge, 0x1122))
			.IdSet({ Edge3, Edge1 })
			.Build();
		TestEqual(TEXT("kind"), Built.Kind, EDreamCityIdKind::Face);
		TestEqual(TEXT("value"), Built.Value, HashOf(Bytes));
	}

	// lot( parent face 0xAABB, guid 1-2-3-4, -1 ): the parent's value, then a GUID's four parts, then a negative
	// integer as its two's complement.
	{
		TArray<uint8> Bytes;
		Bytes.Add(static_cast<uint8>(EDreamCityIdKind::Lot));
		AppendLittle(Bytes, 0xAABB, 8);
		for (const uint32 Part : { 1u, 2u, 3u, 4u })
		{
			AppendLittle(Bytes, Part, 4);
		}
		AppendLittle(Bytes, static_cast<uint64>(-1), 8);

		const FDreamCityId Built = FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(EDreamCityIdKind::Face, 0xAABB))
			.Guid(FGuid(1, 2, 3, 4))
			.Int(-1)
			.Build();
		TestEqual(TEXT("value with a parent"), Built.Value, HashOf(Bytes));
	}

	// Non-ASCII names go in as UTF-8, length in bytes. ("Old town", written with escapes so the encoding the
	// source file is read in cannot matter.)
	{
		TArray<uint8> Bytes;
		Bytes.Add(static_cast<uint8>(EDreamCityIdKind::District));
		AppendLittle(Bytes, 0, 8);
		const FTCHARToUTF8 Utf8(TEXT("\u8001\u57CE"));
		AppendLittle(Bytes, static_cast<uint64>(Utf8.Length()), 8);
		Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		TestEqual(TEXT("six UTF-8 bytes"), Utf8.Length(), 6);

		const FDreamCityId Built = FDreamCityIdBuilder(EDreamCityIdKind::District).Text(TEXT("\u8001\u57CE")).Build();
		TestEqual(TEXT("value of a UTF-8 name"), Built.Value, HashOf(Bytes));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdKnownValuesTest, "DreamCity.Core.Ids.KnownRecipesKeepTheirValues",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdKnownValuesTest::RunTest(const FString& Parameters)
{
	// These values are what every saved identity rests on. If one changes -- a new engine hashing differently,
	// a change to the encoding -- saved cities and overrides no longer match; that needs a migration, not a new
	// expected value.
	const FDreamCityId City = FDreamCityIdBuilder(EDreamCityIdKind::City).Text(TEXT("Demo_Island")).Build();
	const FDreamCityId Edge = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(FDreamCityIdBuilder(EDreamCityIdKind::Source).Guid(FGuid(1, 2, 3, 4)).Build()).Build();
	const uint64 Root = DreamCity::SeedRoot(City, 1337);

	const uint64 ExpectedCity = 0x4ac33122a1991084ull;
	const uint64 ExpectedEdge = 0x274e34a3379ebe73ull;
	const uint64 ExpectedRoot = 0x26e9a0d29f2c2850ull;
	TestEqual(FString::Printf(TEXT("city Demo_Island is 0x%016llx"), static_cast<unsigned long long>(City.Value)), City.Value, ExpectedCity);
	TestEqual(FString::Printf(TEXT("edge of source 1-2-3-4 is 0x%016llx"), static_cast<unsigned long long>(Edge.Value)), Edge.Value, ExpectedEdge);
	TestEqual(FString::Printf(TEXT("seed root of Demo_Island at 1337 is 0x%016llx"), static_cast<unsigned long long>(Root)), Root, ExpectedRoot);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdSetsTest, "DreamCity.Core.Ids.ASetIsTheSameInAnyOrder",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdSetsTest::RunTest(const FString& Parameters)
{
	const FDreamCityId A(EDreamCityIdKind::Edge, 0x30);
	const FDreamCityId B(EDreamCityIdKind::Edge, 0x10);
	const FDreamCityId C(EDreamCityIdKind::Edge, 0x20);
	const FDreamCityId One = FDreamCityIdBuilder(EDreamCityIdKind::Face).IdSet({ A, B, C }).Build();
	const FDreamCityId Two = FDreamCityIdBuilder(EDreamCityIdKind::Face).IdSet({ C, A, B }).Build();
	const FDreamCityId Fewer = FDreamCityIdBuilder(EDreamCityIdKind::Face).IdSet({ A, B }).Build();
	TestEqual(TEXT("the same set in another order"), One, Two);
	TestNotEqual(TEXT("a different set"), One, Fewer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdKindsTest, "DreamCity.Core.Ids.EachKindIsANamespaceOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdKindsTest::RunTest(const FString& Parameters)
{
	const FDreamCityId Face = FDreamCityIdBuilder(EDreamCityIdKind::Face).Text(TEXT("same")).Build();
	const FDreamCityId Lot = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("same")).Build();
	TestNotEqual(TEXT("the same recipe under two kinds gives two values"), Face.Value, Lot.Value);
	TestNotEqual(TEXT("and two identities"), Face, Lot);

	// An identity field carries its kind, so the same value under another kind is another field.
	const FDreamCityId ViaEdge = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(FDreamCityId(EDreamCityIdKind::Edge, 5)).Build();
	const FDreamCityId ViaFace = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(FDreamCityId(EDreamCityIdKind::Face, 5)).Build();
	TestNotEqual(TEXT("an identity field includes its kind"), ViaEdge, ViaFace);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdStringTest, "DreamCity.Core.Ids.TheStringFormReadsBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdStringTest::RunTest(const FString& Parameters)
{
	const FDreamCityId Face(EDreamCityIdKind::Face, 0x9f3a2c0000000001ull);
	TestEqual(TEXT("written"), Face.ToString(), FString(TEXT("DC:face:9f3a2c0000000001")));

	FDreamCityId Read;
	TestTrue(TEXT("read"), FDreamCityId::Parse(Face.ToString(), Read));
	TestEqual(TEXT("read back"), Read, Face);

	FDreamCityId Unused;
	TestFalse(TEXT("not an identity"), FDreamCityId::Parse(TEXT("face:9f3a2c0000000001"), Unused));
	TestFalse(TEXT("unknown kind"), FDreamCityId::Parse(TEXT("DC:road:9f3a2c0000000001"), Unused));
	TestFalse(TEXT("too short"), FDreamCityId::Parse(TEXT("DC:face:9f3a"), Unused));
	TestFalse(TEXT("upper case hex"), FDreamCityId::Parse(TEXT("DC:face:9F3A2C0000000001"), Unused));
	TestFalse(TEXT("none is not an identity"), FDreamCityId::Parse(TEXT("DC:none:0000000000000000"), Unused));

	// The kinds kept for traffic come after the seeds' marker, whose byte every random draw hashes, and read back as any do.
	TestEqual(TEXT("the seeds' marker keeps its byte"), static_cast<int32>(EDreamCityIdKind::Seed), 16);
	TestTrue(TEXT("a lane and a movement come after it"), static_cast<int32>(EDreamCityIdKind::Lane) == 17 && static_cast<int32>(EDreamCityIdKind::Movement) == 18);
	for (const EDreamCityIdKind Kind : { EDreamCityIdKind::Lane, EDreamCityIdKind::Movement })
	{
		const FDreamCityId Written(Kind, 0x0123456789abcdefull);
		FDreamCityId Back;
		TestTrue(FString::Printf(TEXT("%s reads back"), *Written.ToString()), FDreamCityId::Parse(Written.ToString(), Back) && Back == Written);
	}

	// A street, written with its byte: 21, whatever is merged before it.
	TestEqual(TEXT("a street's kind is byte 21"), static_cast<int32>(EDreamCityIdKind::Street), 21);
	const FDreamCityId Street(EDreamCityIdKind::Street, 0x0123456789abcdefull);
	TestEqual(TEXT("a street is written as one"), Street.ToString(), FString(TEXT("DC:street:0123456789abcdef")));
	FDreamCityId StreetBack;
	TestTrue(TEXT("and reads back"), FDreamCityId::Parse(Street.ToString(), StreetBack) && StreetBack == Street);

	// A room, written with its byte: 23.
	TestEqual(TEXT("a room's kind is byte 23"), static_cast<int32>(EDreamCityIdKind::Room), 23);
	const FDreamCityId Room(EDreamCityIdKind::Room, 0x0123456789abcdefull);
	TestEqual(TEXT("a room is written as one"), Room.ToString(), FString(TEXT("DC:room:0123456789abcdef")));
	FDreamCityId RoomBack;
	TestTrue(TEXT("and reads back too"), FDreamCityId::Parse(Room.ToString(), RoomBack) && RoomBack == Room);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdRecipeTest, "DreamCity.Core.Ids.ARecipeCanBeReadBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdRecipeTest::RunTest(const FString& Parameters)
{
	const FDreamCityId Face(EDreamCityIdKind::Face, 0xAB);
	const FDreamCityId Edge(EDreamCityIdKind::Edge, 0xCD);
	const FDreamCityIdBuilder Recorded = FDreamCityIdBuilder(EDreamCityIdKind::Lot, Face, /*bRecordRecipe=*/true).Id(Edge).Int(2);
	TestEqual(TEXT("recipe"), Recorded.Recipe(), FString(TEXT("lot(DC:face:00000000000000ab, DC:edge:00000000000000cd, 2)")));

	const FDreamCityIdBuilder Unrecorded = FDreamCityIdBuilder(EDreamCityIdKind::Lot, Face).Id(Edge).Int(2);
	TestTrue(TEXT("no recipe unless asked for"), Unrecorded.Recipe().IsEmpty());
	TestEqual(TEXT("recording does not change the identity"), Recorded.Build(), Unrecorded.Build());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeedsTest, "DreamCity.Core.Random.SeedsComeFromIdentityAlone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeedsTest::RunTest(const FString& Parameters)
{
	const FDreamCityId City = FDreamCityIdBuilder(EDreamCityIdKind::City).Text(TEXT("Town")).Build();
	const uint64 Root = DreamCity::SeedRoot(City, 7);
	TestEqual(TEXT("the same city and seed give the same root"), DreamCity::SeedRoot(City, 7), Root);
	TestNotEqual(TEXT("another seed gives another root"), DreamCity::SeedRoot(City, 8), Root);

	const FDreamCityId LotA(EDreamCityIdKind::Lot, 1);
	const FDreamCityId LotB(EDreamCityIdKind::Lot, 2);
	TestEqual(TEXT("a building's seed depends on its lot alone"), DreamCity::SeedFor(Root, LotA), DreamCity::SeedFor(Root, LotA));
	TestNotEqual(TEXT("neighbours get their own seeds"), DreamCity::SeedFor(Root, LotA), DreamCity::SeedFor(Root, LotB));

	const uint64 Building = DreamCity::SeedFor(Root, LotA);
	TestNotEqual(TEXT("scopes get their own seeds"), DreamCity::SeedFor(Building, TEXT("Mass/Facade[front.0]")), DreamCity::SeedFor(Building, TEXT("Mass/Facade[front.1]")));
	TestNotEqual(TEXT("a path is not an identity"), DreamCity::SeedFor(Root, TEXT("x")), DreamCity::SeedFor(Root, FDreamCityId(EDreamCityIdKind::Lot, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRandomTest, "DreamCity.Core.Random.AStreamRepeatsAndHonoursWeights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRandomTest::RunTest(const FString& Parameters)
{
	FDreamCityRandom First(0x1234567890ABCDEFull);
	FDreamCityRandom Second(0x1234567890ABCDEFull);
	for (int32 Draw = 0; Draw < 100; ++Draw)
	{
		if (First.Fraction() != Second.Fraction())
		{
			AddError(FString::Printf(TEXT("Two streams with one seed differ at draw %d"), Draw));
			return false;
		}
	}

	FDreamCityRandom Stream(42);
	int32 Counts[3] = { 0, 0, 0 };
	const double Weights[] = { 3.0, 0.0, 1.0 };
	for (int32 Draw = 0; Draw < 8000; ++Draw)
	{
		const int32 Index = Stream.Weighted(Weights);
		if (!TestTrue(TEXT("an index is drawn"), Index >= 0 && Index < 3))
		{
			return false;
		}
		++Counts[Index];
	}
	TestEqual(TEXT("a zero weight is never drawn"), Counts[1], 0);
	TestTrue(FString::Printf(TEXT("3 : 1 comes out near 6000 : 2000 (%d : %d)"), Counts[0], Counts[2]), FMath::Abs(Counts[0] - 6000) < 300);

	const double None[] = { 0.0, -1.0 };
	TestEqual(TEXT("nothing to draw from"), Stream.Weighted(None), INDEX_NONE);

	for (int32 Draw = 0; Draw < 1000; ++Draw)
	{
		const int32 Value = Stream.RangeInt(2, 4);
		if (Value < 2 || Value > 4)
		{
			AddError(FString::Printf(TEXT("RangeInt(2, 4) gave %d"), Value));
			return false;
		}
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
