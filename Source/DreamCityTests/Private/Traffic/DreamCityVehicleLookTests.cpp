// Copyright DreamMoon. All Rights Reserved.

// A vehicle's look -- its paint and its lights -- as DreamCity's vehicles are made to be drawn (Traffic.md, Paint and lights):
// seven floats, float for float; a paint picked from a palette by its weights, from the vehicle's identity, or none for a
// livery; each lamp lit by its own lights, told apart by its band, an extra lamp in its vehicle's own colour, a position lamp
// facing its side amber. Carried by each vehicle of every kind wherever it is drawn -- an instance,
// another instance after it, an actor -- the same for the same vehicle; by a parked car its spot's, however often it is
// streamed in, no light on; the headlights on once night falls, all of them at once. And not a float of it on a kind that
// carries none.

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DreamCityData.h"
#include "DreamCityNight.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleLookTests
{
	using namespace DreamCity::Traffic;

	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the avenue, west of its junction, 5 m up. */
	const FVector Standing(-8000.0, -1500.0, 500.0);

	/** A palette of two paints, three of the first to one of the second. */
	TArray<FDreamCityVehiclePaint> TwoPaints()
	{
		TArray<FDreamCityVehiclePaint> Palette;
		FDreamCityVehiclePaint& First = Palette.AddDefaulted_GetRef();
		First.Colour = FLinearColor(0.9f, 0.1f, 0.1f);
		First.Weight = 3.0f;
		First.Metallic = 0.2f;
		First.Roughness = 0.3f;
		FDreamCityVehiclePaint& Second = Palette.AddDefaulted_GetRef();
		Second.Colour = FLinearColor(0.1f, 0.1f, 0.9f);
		Second.Weight = 1.0f;
		Second.Metallic = 0.7f;
		Second.Roughness = 0.4f;
		return Palette;
	}

	/** A traffic of a car painted from its palette and a taxi in its livery -- and, asked, a third kind carrying no look, given
	 *  a paint and a palette of its own all the same. */
	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City, UStaticMesh* Mesh, const bool bWithoutLook = false)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->MaxVehicles = 20;
		Traffic->Density = 10.0f;
		Traffic->SpawnRadius = 15000.0f;
		Traffic->MinSpawnDistance = 3000.0f;
		Traffic->DespawnRadius = 18000.0f;
		Traffic->ActorRadius = 4000.0f;
		Traffic->MaxActors = 8;
		Traffic->PhysicsRadius = 0.0f;
		Traffic->MaxBodies = 0;
		Traffic->MaxParkedActors = 6;
		Traffic->Paints = TwoPaints();
		// A car painted from the traffic's palette, and one of the same mesh in its own livery: a taxi. Each told to carry the
		// look, which the mesh's own material does not read.
		for (const EDreamCityVehiclePaintRule Rule : { EDreamCityVehiclePaintRule::Auto, EDreamCityVehiclePaintRule::Livery })
		{
			FDreamCityVehicleType& Type = Traffic->Vehicles.AddDefaulted_GetRef();
			Type.Mesh = Mesh;
			Type.Weight = 1.0f;
			Type.Look = EDreamCityVehicleLookRule::DreamCity;
			Type.Paint = Rule;
		}
		if (bWithoutLook)
		{
			FDreamCityVehicleType& Type = Traffic->Vehicles.AddDefaulted_GetRef();
			Type.Mesh = Mesh;
			Type.Weight = 1.0f;
			Type.Look = EDreamCityVehicleLookRule::None;
			Type.Paint = EDreamCityVehiclePaintRule::Palette;
			Type.Paints = TwoPaints();
		}
		FDreamCityViewer Viewer;
		Viewer.Location = Standing;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		return Traffic;
	}

	void Tick(DreamCityTests::FPhysicsWorld& World, UDreamCityTrafficComponent& Traffic, const int32 Frames)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Traffic.TickComponent(Frame, LEVELTICK_All, nullptr);
			World.Tick(Frame);
		}
	}

	/** Whether every primitive component of Actor carries Look. */
	bool AllCarry(const AActor& Actor, const FDreamCityVehicleLook& Look)
	{
		bool bAll = true;
		bool bAny = false;
		Actor.ForEachComponent<UPrimitiveComponent>(true, [&](const UPrimitiveComponent* Component)
		{
			const TArray<float>& Data = Component->GetCustomPrimitiveData().Data;
			bAll &= Data.Num() >= VehicleLookFloats && FDreamCityVehicleLook::FromFloats(Data) == Look;
			bAny = true;
		});
		return bAny && bAll;
	}

	/** What the vehicles and parked cars look like, by number and by spot, and whether everything that draws them carries it. */
	struct FSeen
	{
		TMap<uint32, FDreamCityVehicleLook> ByNumber;
		TMap<uint32, int32> KindOf;
		TMap<int32, FDreamCityVehicleLook> BySpot;
		int32 Instances = 0;
		int32 Actors = 0;
		int32 ParkedInstances = 0;
		int32 Wrong = 0;
	};

	FSeen Look(const UDreamCityTrafficComponent& Traffic, const int32 Spots)
	{
		FSeen Seen;
		const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Meshes = Traffic.GetMeshes();
		const auto Carries = [&Meshes](const int32 Kind, const int32 Instance, const FDreamCityVehicleLook& Look)
		{
			const UInstancedStaticMeshComponent* Mesh = Meshes[Kind];
			const int32 First = Instance * VehicleLookFloats;
			return Mesh->NumCustomDataFloats == VehicleLookFloats && Mesh->PerInstanceSMCustomData.IsValidIndex(First + VehicleLookFloats - 1)
				&& FDreamCityVehicleLook::FromFloats(MakeArrayView(Mesh->PerInstanceSMCustomData).Mid(First, VehicleLookFloats)) == Look;
		};
		const FDreamCityVehicleSim* Sim = Traffic.GetSim();
		for (int32 Slot = 0; Sim && Slot < Sim->GetVehicles().Slots(); ++Slot)
		{
			if (!Sim->GetVehicles().IsAlive(Slot))
			{
				continue;
			}
			const FDreamCityVehicle& Vehicle = Sim->GetVehicles()[Slot];
			const FDreamCityVehicleLook Looks = Traffic.GetVehicleLook(Slot);
			int32 Kind = INDEX_NONE;
			int32 Instance = INDEX_NONE;
			if (Traffic.GetDrawnInstance(Slot, Kind, Instance))
			{
				++Seen.Instances;
				Seen.Wrong += Carries(Kind, Instance, Looks) ? 0 : 1;
			}
			else if (const AActor* Actor = Traffic.GetVehicleActor(Slot))
			{
				++Seen.Actors;
				Seen.Wrong += AllCarry(*Actor, Looks) ? 0 : 1;
			}
			else
			{
				continue;
			}
			Seen.ByNumber.Add(Vehicle.Number, Looks);
			Seen.KindOf.Add(Vehicle.Number, Vehicle.Kind);
		}
		for (int32 Spot = 0; Spot < Spots; ++Spot)
		{
			int32 Kind = INDEX_NONE;
			int32 Instance = INDEX_NONE;
			if (!Traffic.GetParkedInstance(Spot, Kind, Instance))
			{
				continue;
			}
			const FDreamCityVehicleLook Looks = Traffic.GetParkedLook(Spot);
			++Seen.ParkedInstances;
			Seen.BySpot.Add(Spot, Looks);
			Seen.Wrong += Carries(Kind, Instance, Looks) ? 0 : 1;
		}
		return Seen;
	}

	/** How bright a colour is: its brightest of red, green and blue. */
	float Brightest(const FLinearColor& Colour)
	{
		return FMath::Max3(Colour.R, Colour.G, Colour.B);
	}

	/** The lights a look has on: its flags but Painted. */
	uint32 LightsOf(const FDreamCityVehicleLook& Look)
	{
		return Look.Flags & ~VehicleFlags::Painted;
	}

	/** A look but for the lamps that come and go as its vehicle drives: its brake lights and turn signals. */
	FDreamCityVehicleLook Undriven(FDreamCityVehicleLook Look)
	{
		Look.Flags &= ~(VehicleFlags::Brake | VehicleFlags::TurnLeft | VehicleFlags::TurnRight | VehicleFlags::Reversing);
		return Look;
	}
}

namespace DreamCityVehicleLookTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleLookFloatsTest, "DreamCity.Traffic.Look.ALookIsSevenFloatsAndBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleLookFloatsTest::RunTest(const FString& Parameters)
{
	// The convention as Traffic.md gives it, for a vehicle's own materials to read: where each float is, what each bit is.
	TestTrue(TEXT("paint red, green, blue, metallic, roughness, random, flags: 0 to 6"), VehicleLookFloats == 7 && PaintRedFloat == 0 && PaintGreenFloat == 1
		&& PaintBlueFloat == 2 && MetallicFloat == 3 && RoughnessFloat == 4 && RandomFloat == 5 && FlagsFloat == 6);
	const uint32 Bits[] = { VehicleFlags::FrontPosition, VehicleFlags::RearPosition, VehicleFlags::Headlights, VehicleFlags::Brake, VehicleFlags::TurnLeft,
		VehicleFlags::TurnRight, VehicleFlags::Reversing, VehicleFlags::Extra, VehicleFlags::Painted };
	bool bInOrder = true;
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Bits)); ++Index)
	{
		bInOrder &= Bits[Index] == 1u << Index;
	}
	TestTrue(TEXT("the flags' bits: front and rear position, headlights, brake, turn left and right, reversing, extra, painted -- 0 to 8"), bInOrder);

	FDreamCityVehicleLook Look;
	Look.Paint = FLinearColor(0.1f, 0.2f, 0.3f);
	Look.Metallic = 0.4f;
	Look.Roughness = 0.5f;
	Look.Random = 0.6f;
	Look.Flags = VehicleFlags::Painted | VehicleFlags::Headlights | VehicleFlags::FrontPosition;
	const TStaticArray<float, VehicleLookFloats> Floats = Look.ToFloats();
	TestTrue(TEXT("each float where it is said to be"), Floats[0] == 0.1f && Floats[1] == 0.2f && Floats[2] == 0.3f && Floats[3] == 0.4f && Floats[4] == 0.5f
		&& Floats[5] == 0.6f);
	TestEqual(TEXT("the flags a whole number: 256 + 4 + 1"), Floats[FlagsFloat], 261.0f);
	TestTrue(TEXT("and read back"), FDreamCityVehicleLook::FromFloats(MakeArrayView(Floats.GetData(), Floats.Num())) == Look);
	float Few[3] = { 1.0f, 1.0f, 1.0f };
	TestTrue(TEXT("fewer than seven floats are no look"), FDreamCityVehicleLook::FromFloats(Few) == FDreamCityVehicleLook());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehiclePaletteTest, "DreamCity.Traffic.Look.APaintIsPickedFromItsPaletteByItsIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehiclePaletteTest::RunTest(const FString& Parameters)
{
	const TArray<FDreamCityVehiclePaint> Palette = TwoPaints();
	TestTrue(TEXT("a seed's paint the same every time"), PaintFor(42, Palette, false) == PaintFor(42, Palette, false));
	const FDreamCityVehicleLook Painted = PaintFor(42, Palette, false);
	TestTrue(TEXT("painted, its random between 0 and 1, no light on"), Painted.Flags == VehicleFlags::Painted && Painted.Random >= 0.0f && Painted.Random < 1.0f);
	int32 First = 0;
	int32 Neither = 0;
	constexpr int32 Seeds = 4000;
	for (int32 Seed = 0; Seed < Seeds; ++Seed)
	{
		const FDreamCityVehicleLook Each = PaintFor(Seed, Palette, false);
		const bool bFirst = Each.Paint == Palette[0].Colour && Each.Metallic == Palette[0].Metallic && Each.Roughness == Palette[0].Roughness;
		const bool bSecond = Each.Paint == Palette[1].Colour && Each.Metallic == Palette[1].Metallic && Each.Roughness == Palette[1].Roughness;
		First += bFirst ? 1 : 0;
		Neither += bFirst || bSecond ? 0 : 1;
	}
	TestEqual(TEXT("each a paint of the palette, its finish with it"), Neither, 0);
	const double Share = static_cast<double>(First) / Seeds;
	TestTrue(FString::Printf(TEXT("by their weights: three in four the first (%.3f)"), Share), FMath::Abs(Share - 0.75) < 0.03);

	TArray<FDreamCityVehiclePaint> Unwanted = Palette;
	Unwanted[1].Weight = 0.0f;
	bool bNever = true;
	for (int32 Seed = 0; Seed < 200; ++Seed)
	{
		bNever &= PaintFor(Seed, Unwanted, false).Paint == Unwanted[0].Colour;
	}
	TestTrue(TEXT("a paint of no weight never comes"), bNever);

	const FDreamCityVehicleLook Livery = PaintFor(42, Palette, true);
	TestTrue(TEXT("in its livery: not painted, its random the same as painted"), Livery.Flags == 0u && Livery.Random == Painted.Random && Livery.Paint == FLinearColor::Black);
	TestTrue(TEXT("and with an empty palette"), PaintFor(42, TArray<FDreamCityVehiclePaint>(), false).Flags == 0u);

	const TArray<FDreamCityVehiclePaint> Default = DefaultPalette();
	float Weights = 0.0f;
	for (const FDreamCityVehiclePaint& Each : Default)
	{
		Weights += Each.Weight;
	}
	TestTrue(FString::Printf(TEXT("the default palette: ten paints, their weights 100 (%.1f)"), Weights), Default.Num() == 10 && FMath::IsNearlyEqual(Weights, 100.0f));
	TestTrue(TEXT("its first white, #E8E8E4 made linear"), Default.Num() > 0 && Default[0].Colour == FLinearColor::FromSRGBColor(FColor(0xE8, 0xE8, 0xE4)));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleLampsTest, "DreamCity.Traffic.Look.EachLampIsLitByItsOwnLights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleLampsTest::RunTest(const FString& Parameters)
{
	// Each band's middle, and as far from it as a red may stray and still be its lamp.
	const uint8 Bands[] = { LampBand::Housing, LampBand::Position, LampBand::Headlight, LampBand::Tail, LampBand::TurnLeft, LampBand::TurnRight,
		LampBand::Reversing, LampBand::Extra };
	bool bBands = true;
	for (int32 Band = 0; Band < static_cast<int32>(UE_ARRAY_COUNT(Bands)); ++Band)
	{
		bBands &= Bands[Band] == 16 + 32 * Band && LampBandOf(Bands[Band]) == Band && LampBandOf(Bands[Band] - 16) == Band && LampBandOf(Bands[Band] + 15) == Band;
	}
	TestTrue(TEXT("eight bands, 16 to 240 in steps of 32, each red within 16 of one its lamp"), bBands);

	const FLampIntensities Is;
	const auto Glow = [](const uint8 Red, const uint32 Flags, const double Seconds = 0.1) { return Brightest(LampGlow(Red, Flags, Seconds)); };
	const uint32 All = 0xFFu;
	TestEqual(TEXT("a headlight with the headlights on: full"), Glow(LampBand::Headlight, VehicleFlags::Headlights), Is.Headlight);
	TestEqual(TEXT("with the front position lights alone: as a position lamp"), Glow(LampBand::Headlight, VehicleFlags::FrontPosition), Is.Position);
	TestEqual(TEXT("with neither: dark"), Glow(LampBand::Headlight, VehicleFlags::RearPosition | VehicleFlags::Brake), 0.0f);
	TestEqual(TEXT("a position lamp with the front position lights"), Glow(LampBand::Position, VehicleFlags::FrontPosition), Is.Position);
	TestEqual(TEXT("a tail lamp with the rear position lights"), Glow(LampBand::Tail, VehicleFlags::RearPosition), Is.Tail);
	TestEqual(TEXT("and braking, brighter"), Glow(LampBand::Tail, VehicleFlags::RearPosition | VehicleFlags::Brake), Is.Brake);
	TestEqual(TEXT("a left turn signal on, in the first half of its blink"), Glow(LampBand::TurnLeft, VehicleFlags::TurnLeft, 0.1), Is.Indicator);
	TestEqual(TEXT("and off in the second"), Glow(LampBand::TurnLeft, VehicleFlags::TurnLeft, 0.5), 0.0f);
	TestEqual(TEXT("a right one not lit by the left's flag"), Glow(LampBand::TurnRight, VehicleFlags::TurnLeft), 0.0f);
	TestEqual(TEXT("a reversing lamp reversing"), Glow(LampBand::Reversing, VehicleFlags::Reversing), Is.Reversing);
	TestEqual(TEXT("an extra lamp with Extra"), Glow(LampBand::Extra, VehicleFlags::Extra), Is.Extra);
	TestEqual(TEXT("a housing never, whatever is on"), Glow(LampBand::Housing, All), 0.0f);
	const FLinearColor Tail = LampGlow(LampBand::Tail, VehicleFlags::Brake, 0.0);
	const FLinearColor Signal = LampGlow(LampBand::TurnLeft, VehicleFlags::TurnLeft, 0.0);
	TestTrue(TEXT("a tail lamp red, a turn signal amber"), Tail.R > 10.0f * Tail.G && Signal.R > Signal.G && Signal.G > 5.0f * Signal.B);
	FLampIntensities Brighter;
	Brighter.Headlight = 100.0f;
	TestEqual(TEXT("as bright as it is given"), Brightest(LampGlow(LampBand::Headlight, VehicleFlags::Headlights, 0.0, Brighter)), 100.0f);

	const FLinearColor Clear(0.3f, 0.6f, 0.9f);
	TestTrue(TEXT("a clear lens the colour given, a tail lamp's red, a turn signal's amber"), LampLens(LampBand::Headlight, Clear) == Clear
		&& LampLens(LampBand::Reversing, Clear) == Clear && LampLens(LampBand::Tail, Clear).R > 10.0f * LampLens(LampBand::Tail, Clear).G
		&& LampLens(LampBand::TurnRight, Clear).R > LampLens(LampBand::TurnRight, Clear).B);
	TestTrue(TEXT("a housing dark"), Brightest(LampLens(LampBand::Housing, Clear)) < 0.1f);

	// A vehicle's own extra colour, a beacon's blue: its extra lamps shine it, and their lens is the clear lens's colour times
	// it; no other lamp is tinted by it. Unsaid, white: the extra lamps as they were.
	const FLinearColor Blue = FLinearColor::FromSRGBColor(FColor(109, 165, 242));
	TestTrue(TEXT("an extra lamp in its vehicle's extra colour"), LampGlow(LampBand::Extra, VehicleFlags::Extra, 0.0, Is, Blue).Equals(Blue * Is.Extra, 1.0e-4f));
	TestTrue(TEXT("unsaid, white"), LampGlow(LampBand::Extra, VehicleFlags::Extra, 0.0).Equals(FLinearColor::White * Is.Extra, 1.0e-4f)
		&& LampLens(LampBand::Extra, Clear) == Clear);
	TestTrue(TEXT("its lens the clear one's colour times it"), LampLens(LampBand::Extra, Clear, Blue).Equals(Clear * Blue, 1.0e-6f));
	bool bOthers = true;
	for (const uint8 Band : Bands)
	{
		if (Band != LampBand::Extra)
		{
			bOthers &= LampGlow(Band, All, 0.1, Is, Blue) == LampGlow(Band, All, 0.1, Is) && LampLens(Band, Clear, Blue) == LampLens(Band, Clear);
		}
	}
	TestTrue(TEXT("no other lamp tinted by it, lit or unlit"), bOthers);

	// A position lamp's face turned to the vehicle's side, a side marker: amber, as a turn signal's light and lens are; facing
	// ahead, white with a clear lens as before. No other lamp lit otherwise for facing sideways.
	const FLinearColor Side = LampGlow(LampBand::Position, VehicleFlags::FrontPosition, 0.0, Is, FLinearColor::White, true);
	const FLinearColor Ahead = LampGlow(LampBand::Position, VehicleFlags::FrontPosition, 0.0, Is, FLinearColor::White, false);
	const FLinearColor SignalLit = LampGlow(LampBand::TurnLeft, VehicleFlags::TurnLeft, 0.0);
	TestTrue(FString::Printf(TEXT("a side marker lit amber, as a turn signal's light, as bright as a position lamp: %s"), *Side.ToString()),
		Side.Equals(SignalLit / Is.Indicator * Is.Position, 1.0e-4f));
	TestTrue(FString::Printf(TEXT("facing ahead, white as before: %s"), *Ahead.ToString()), Ahead == LampGlow(LampBand::Position, VehicleFlags::FrontPosition, 0.0)
		&& Ahead.B > 0.8f * Ahead.R);
	TestTrue(TEXT("its lens amber, as a turn signal's; facing ahead, clear"), LampLens(LampBand::Position, Clear, FLinearColor::White, true) == LampLens(LampBand::TurnLeft, Clear)
		&& LampLens(LampBand::Position, Clear, FLinearColor::White, false) == Clear);
	bool bAhead = true;
	for (const uint8 Band : Bands)
	{
		if (Band != LampBand::Position)
		{
			bAhead &= LampGlow(Band, All, 0.1, Is, Blue, true) == LampGlow(Band, All, 0.1, Is, Blue) && LampLens(Band, Clear, Blue, true) == LampLens(Band, Clear, Blue);
		}
	}
	TestTrue(TEXT("no other lamp lit otherwise facing sideways, lit or unlit"), bAhead);

	// The material's code reads the same inputs it is given.
	const FString Code = LampGlowCode();
	bool bReads = Code.Contains(TEXT("Red")) && Code.Contains(TEXT("Flags")) && Code.Contains(TEXT("Seconds")) && Code.Contains(ExtraColourName)
		&& Code.Contains(TEXT("Sideways"));
	for (const TPair<FName, float>& Input : LampIntensityInputs())
	{
		bReads &= Code.Contains(Input.Key.ToString());
	}
	TestTrue(TEXT("the glow's code reads the red, the flags, the time, every intensity, the extra colour and the facing"), bReads && LampIntensityInputs().Num() == 7);
	TestTrue(TEXT("the lens's code the red, the clear lens's colour, the extra colour and the facing"), LampLensCode().Contains(TEXT("LampColour"))
		&& LampLensCode().Contains(TEXT("Red")) && LampLensCode().Contains(ExtraColourName) && LampLensCode().Contains(TEXT("Sideways")));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleLookCarriedTest, "DreamCity.Traffic.Look.EachVehicleCarriesItsLookWhereverItIsDrawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleLookCarriedTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	const int32 Spots = City->Traffic.Parking.Num();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City, Cube);
	Tick(World, *Traffic, 90);
	const TArray<FDreamCityVehiclePaint> Palette = TwoPaints();

	// Each vehicle and parked car carries its own look, wherever it is drawn: the car painted from the palette, the taxi in
	// its livery.
	const FSeen First = Look(*Traffic, Spots);
	TestTrue(FString::Printf(TEXT("vehicles drawn as instances (%d), as actors (%d), parked cars (%d)"), First.Instances, First.Actors, First.ParkedInstances),
		First.Instances > 0 && First.Actors > 0 && First.ParkedInstances > 0);
	TestEqual(TEXT("each carries its look"), First.Wrong, 0);
	int32 Cars = 0;
	int32 Taxis = 0;
	int32 Wrongly = 0;
	TSet<float> Randoms;
	bool bLit = true;
	for (const TPair<uint32, FDreamCityVehicleLook>& Each : First.ByNumber)
	{
		const bool bCar = First.KindOf[Each.Key] == 0;
		const bool bPainted = (Each.Value.Flags & VehicleFlags::Painted) != 0u;
		const bool bOfPalette = Each.Value.Paint == Palette[0].Colour || Each.Value.Paint == Palette[1].Colour;
		Cars += bCar ? 1 : 0;
		Taxis += bCar ? 0 : 1;
		Wrongly += bCar == (bPainted && bOfPalette) ? 0 : 1;
		Randoms.Add(Each.Value.Random);
		bLit &= LightsOf(Undriven(Each.Value)) == (VehicleFlags::FrontPosition | VehicleFlags::RearPosition);
	}
	TestTrue(FString::Printf(TEXT("cars (%d) and taxis (%d)"), Cars, Taxis), Cars > 0 && Taxis > 0);
	TestEqual(TEXT("each car painted from the palette, each taxi in its livery"), Wrongly, 0);
	TestTrue(FString::Printf(TEXT("each its own random (%d of %d)"), Randoms.Num(), First.ByNumber.Num()), Randoms.Num() > First.ByNumber.Num() / 2);
	TestTrue(TEXT("by day, the position lights on and the headlights off, its other lamps as it drives"), bLit);
	bool bParkedDark = true;
	for (const TPair<int32, FDreamCityVehicleLook>& Each : First.BySpot)
	{
		bParkedDark &= LightsOf(Each.Value) == 0u;
	}
	TestTrue(TEXT("a parked car no light"), bParkedDark);

	// Later, vehicles drawn by other instances, or made actors, or drawn again: each still its own look.
	Tick(World, *Traffic, 600);
	const FSeen Later = Look(*Traffic, Spots);
	int32 Kept = 0;
	int32 Changed = 0;
	for (const TPair<uint32, FDreamCityVehicleLook>& Each : Later.ByNumber)
	{
		if (const FDreamCityVehicleLook* Before = First.ByNumber.Find(Each.Key))
		{
			++Kept;
			Changed += Undriven(*Before) == Undriven(Each.Value) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("vehicles still about (%d)"), Kept), Kept > 0);
	TestEqual(TEXT("each the look it had, but for the lamps it drives with"), Changed, 0);
	TestEqual(TEXT("and carried by what draws it now"), Later.Wrong, 0);

	// Parked cars streamed away and back: each its spot's look again.
	FDreamCityViewer Away;
	Away.Location = Standing + FVector(1.0e6, 0.0, 0.0);
	Traffic->SetViewers({ Away });
	Tick(World, *Traffic, 30);
	FDreamCityViewer Back;
	Back.Location = Standing;
	Back.Forward = FVector::ForwardVector;
	Back.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Traffic->SetViewers({ Back });
	Tick(World, *Traffic, 30);
	const FSeen Again = Look(*Traffic, Spots);
	int32 SpotsAgain = 0;
	int32 SpotsChanged = 0;
	for (const TPair<int32, FDreamCityVehicleLook>& Each : Again.BySpot)
	{
		if (const FDreamCityVehicleLook* Before = First.BySpot.Find(Each.Key))
		{
			++SpotsAgain;
			SpotsChanged += *Before == Each.Value ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("parked cars drawn again (%d)"), SpotsAgain), SpotsAgain > 0);
	TestEqual(TEXT("each its spot's look"), SpotsChanged, 0);
	TestEqual(TEXT("carried by its instance"), Again.Wrong, 0);

	// Night falls: every vehicle's headlights on at once, its paint as it was; the parked cars' none.
	UDreamCityShownSubsystem* Switch = World.Get().GetSubsystem<UDreamCityShownSubsystem>();
	if (!TestNotNull(TEXT("the world's night switch"), Switch))
	{
		return false;
	}
	const FSeen Dusk = Look(*Traffic, Spots);
	Switch->SetNight(1.0);
	Tick(World, *Traffic, 1);
	const FSeen Night = Look(*Traffic, Spots);
	bool bHeadlights = !Night.ByNumber.IsEmpty();
	int32 Repainted = 0;
	for (const TPair<uint32, FDreamCityVehicleLook>& Each : Night.ByNumber)
	{
		bHeadlights &= (Each.Value.Flags & VehicleFlags::Headlights) != 0u;
		if (const FDreamCityVehicleLook* Before = Dusk.ByNumber.Find(Each.Key))
		{
			FDreamCityVehicleLook Lit = Undriven(*Before);
			Lit.Flags |= VehicleFlags::Headlights;
			Repainted += Lit == Undriven(Each.Value) ? 0 : 1;
		}
	}
	TestTrue(TEXT("at night every vehicle's headlights on"), bHeadlights);
	TestEqual(TEXT("and nothing else of its look changed"), Repainted, 0);
	TestEqual(TEXT("carried by what draws each, instance or actor"), Night.Wrong, 0);
	bool bStillDark = true;
	for (const TPair<int32, FDreamCityVehicleLook>& Each : Night.BySpot)
	{
		bStillDark &= LightsOf(Each.Value) == 0u;
	}
	TestTrue(TEXT("the parked cars still dark"), bStillDark);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleWithoutLookTest, "DreamCity.Traffic.Look.AKindThatCarriesNoLookHasNotAFloatOfIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleWithoutLookTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	const int32 Spots = City->Traffic.Parking.Num();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City, Cube, true);
	constexpr int32 Without = 2;
	const FDreamCityVehicleLook None;

	// What draws the kind without a look carries none of it -- its instances no custom data, its actors' components none
	// written -- and it is given none; the other two kinds in the same traffic carry theirs.
	struct FCount
	{
		int32 Instances = 0;
		int32 Actors = 0;
		int32 Parked = 0;
		int32 Wrong = 0;
	};
	const auto Count = [&]()
	{
		FCount Out;
		const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Meshes = Traffic->GetMeshes();
		if (!Meshes.IsValidIndex(Without))
		{
			++Out.Wrong;
			return Out;
		}
		const UInstancedStaticMeshComponent* Mesh = Meshes[Without];
		Out.Wrong += Mesh->NumCustomDataFloats == 0 && Mesh->PerInstanceSMCustomData.IsEmpty() ? 0 : 1;
		const FDreamCityVehicleSim* Sim = Traffic->GetSim();
		for (int32 Slot = 0; Sim && Slot < Sim->GetVehicles().Slots(); ++Slot)
		{
			if (!Sim->GetVehicles().IsAlive(Slot) || Sim->GetVehicles()[Slot].Kind != Without)
			{
				continue;
			}
			int32 Kind = INDEX_NONE;
			int32 Instance = INDEX_NONE;
			if (Traffic->GetDrawnInstance(Slot, Kind, Instance))
			{
				++Out.Instances;
			}
			else if (const AActor* Actor = Traffic->GetVehicleActor(Slot))
			{
				++Out.Actors;
				Actor->ForEachComponent<UPrimitiveComponent>(true, [&Out](const UPrimitiveComponent* Component)
				{
					Out.Wrong += Component->GetCustomPrimitiveData().Data.IsEmpty() ? 0 : 1;
				});
			}
			Out.Wrong += Traffic->GetVehicleLook(Slot) == None ? 0 : 1;
		}
		for (int32 Spot = 0; Spot < Spots; ++Spot)
		{
			int32 Kind = INDEX_NONE;
			int32 Instance = INDEX_NONE;
			if (Traffic->GetParkedInstance(Spot, Kind, Instance) && Kind == Without)
			{
				++Out.Parked;
				Out.Wrong += Traffic->GetParkedLook(Spot) == None ? 0 : 1;
			}
		}
		return Out;
	};
	const auto Others = [&]()
	{
		int32 Carried = 0;
		const FSeen Seen = Look(*Traffic, Spots);
		for (const TPair<uint32, int32>& Each : Seen.KindOf)
		{
			Carried += Each.Value != Without && (Seen.ByNumber[Each.Key].Flags & VehicleFlags::FrontPosition) != 0u ? 1 : 0;
		}
		return Carried;
	};

	Tick(World, *Traffic, 90);
	const FCount Day = Count();
	TestTrue(FString::Printf(TEXT("vehicles of the kind without a look drawn as instances (%d), as actors (%d), parked (%d)"), Day.Instances, Day.Actors, Day.Parked),
		Day.Instances > 0 && Day.Actors > 0 && Day.Parked > 0);
	TestEqual(TEXT("not a float of a look on what draws them, and none given them"), Day.Wrong, 0);
	TestTrue(TEXT("the other kinds carry theirs"), Others() > 0);

	// Night falls, and every look is sent again with the headlights: still not a float on them.
	UDreamCityShownSubsystem* Switch = World.Get().GetSubsystem<UDreamCityShownSubsystem>();
	if (!TestNotNull(TEXT("the world's night switch"), Switch))
	{
		return false;
	}
	Switch->SetNight(1.0);
	Tick(World, *Traffic, 2);
	const FCount Night = Count();
	TestEqual(TEXT("at night not a float on them either"), Night.Wrong, 0);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleAutoLookTest, "DreamCity.Traffic.Look.AKindLeftToItselfCarriesTheLookWhereItsMaterialsReadIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleAutoLookTest::RunTest(const FString& Parameters)
{
	// A box drawn in the library's vehicle paint, whose material draws with the vehicle function; and the engine's cube, whose
	// own does not.
	const DreamCityTests::Grammar::FTestBoxMesh Box;
	UStaticMesh* Painted = LoadObject<UStaticMesh>(nullptr, *(Box.Path() + TEXT(".") + FPackageName::GetShortName(Box.Path())));
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, *(FString(VehiclePaintMasterPath) + TEXT(".") + FPackageName::GetShortName(VehiclePaintMasterPath)));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the box"), Painted) || !TestNotNull(TEXT("the vehicle paint"), Paint) || !TestNotNull(TEXT("the cube"), Cube))
	{
		return false;
	}
	// Drawn in the library's glass alone, near or far, the box reads the look too: the glass reads each vehicle's Random.
	for (const TCHAR* Path : { VehicleGlassMasterPath, VehicleGlassFarMasterPath })
	{
		UMaterialInterface* Glass = LoadObject<UMaterialInterface>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)));
		if (!TestNotNull(FString::Printf(TEXT("the glass %s"), Path), Glass))
		{
			continue;
		}
		Painted->GetStaticMaterials()[0].MaterialInterface = Glass;
		Painted->Build(/*bInSilent*/ true);
		TestTrue(FString::Printf(TEXT("the box drawn in %s alone reads the look"), Path), ReadsVehicleLook(*Painted));
	}
	Painted->GetStaticMaterials()[0].MaterialInterface = Paint;
	Painted->Build(/*bInSilent*/ true);
	TestTrue(TEXT("the painted box's material reads the look"), ReadsVehicleLook(*Painted));
	TestFalse(TEXT("the cube's does not"), ReadsVehicleLook(*Cube));

	// Three kinds left to themselves or told: the painted box left to itself carries the look; the cube left to itself carries
	// none; the painted box told None carries none, whatever its material.
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City, Cube);
	Traffic->Vehicles.Reset();
	const TPair<UStaticMesh*, EDreamCityVehicleLookRule> Kinds[] = { { Painted, EDreamCityVehicleLookRule::Auto }, { Cube, EDreamCityVehicleLookRule::Auto },
		{ Painted, EDreamCityVehicleLookRule::None } };
	for (const TPair<UStaticMesh*, EDreamCityVehicleLookRule>& Kind : Kinds)
	{
		FDreamCityVehicleType& Type = Traffic->Vehicles.AddDefaulted_GetRef();
		Type.Mesh = Kind.Key;
		Type.Weight = 1.0f;
		Type.Look = Kind.Value;
	}
	Traffic->Restart();
	Tick(World, *Traffic, 90);
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Meshes = Traffic->GetMeshes();
	if (!TestTrue(TEXT("a mesh for each kind"), Meshes.Num() >= 3))
	{
		return false;
	}
	TestEqual(TEXT("the painted box left to itself: its instances carry the look"), Meshes[0]->NumCustomDataFloats, VehicleLookFloats);
	TestEqual(TEXT("the cube left to itself: not a float"), Meshes[1]->NumCustomDataFloats, 0);
	TestEqual(TEXT("the painted box told None: not a float"), Meshes[2]->NumCustomDataFloats, 0);
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	int32 Lit = 0;
	int32 Wrong = 0;
	for (int32 Slot = 0; Sim && Slot < Sim->GetVehicles().Slots(); ++Slot)
	{
		if (!Sim->GetVehicles().IsAlive(Slot))
		{
			continue;
		}
		const bool bCarries = Sim->GetVehicles()[Slot].Kind == 0;
		const bool bLook = (Traffic->GetVehicleLook(Slot).Flags & VehicleFlags::FrontPosition) != 0u;
		Lit += bCarries && bLook ? 1 : 0;
		Wrong += bCarries == bLook ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("vehicles of the painted box left to itself given a look (%d)"), Lit), Lit > 0);
	TestEqual(TEXT("and only they"), Wrong, 0);
	return !HasAnyErrors();
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
