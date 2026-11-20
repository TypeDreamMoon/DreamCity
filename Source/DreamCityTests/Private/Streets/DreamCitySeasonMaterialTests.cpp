// Copyright DreamMoon. All Rights Reserved.

// The season a city is drawn in at run time: the collection the library's materials read holding the season its plants are in
// and how many fallen leaves lie on the ground -- the middle of summer and none unless set -- each by an identity of its own;
// setting them in a world, from code and from the console, the leaves as the season leaves them unless said; the one function
// that works the season out, its weights for a material's own use, and the season and the weather in one, a ground's ambient
// occlusion through both as the season gives it; and the library's
// masters taking it from that function before the weather, a plant's colour and the fallen leaves each off unless an instance
// says.

#include "DreamCityNight.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionStaticBool.h"
#include "Materials/MaterialExpressionStaticBoolParameter.h"
#include "Materials/MaterialExpressionStaticSwitch.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySeasonMaterialTests
{
	const UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	template <typename T>
	const T* Load(const TCHAR* Path)
	{
		const FString Object = FString(Path) + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<T>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	const TCHAR* const SeasonPath = TEXT("/DreamCity/Materials/MF_DreamCitySeason");
	const TCHAR* const WeightsPath = TEXT("/DreamCity/Materials/MF_DreamCitySeasonWeights");
	const TCHAR* const NaturePath = TEXT("/DreamCity/Materials/MF_DreamCityNature");
	const TCHAR* const WeatherPath = TEXT("/DreamCity/Materials/MF_DreamCityWeather");

	/** What a function reads of the collection, by name; its inputs, by name; its outputs. */
	struct FShape
	{
		TMap<FName, FGuid> Read;
		TMap<FName, const UMaterialExpressionFunctionInput*> Inputs;
		TSet<FName> Outputs;
		TArray<const UMaterialExpressionMaterialFunctionCall*> Calls;
	};

	FShape ShapeOf(const UMaterialFunction& Function, const UMaterialParameterCollection* Held)
	{
		FShape Out;
		for (const UMaterialExpression* Expression : Function.GetExpressions())
		{
			if (const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression); Parameter && Parameter->Collection == Held)
			{
				Out.Read.Add(Parameter->ParameterName, Parameter->ParameterId);
			}
			if (const UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
			{
				Out.Inputs.Add(Input->InputName, Input);
			}
			if (const UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
			{
				Out.Outputs.Add(Output->OutputName);
			}
			if (const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
			{
				Out.Calls.Add(Call);
			}
		}
		return Out;
	}

	/** What feeds a call's input named Name, or none. */
	const UMaterialExpression* FeedOf(const UMaterialExpressionMaterialFunctionCall& Call, const FName Name)
	{
		// A call finds its function's inputs by their identities; in a function loaded on its own, not yet linked to the
		// inputs themselves, so the function's input of that name is looked up and the call's by its identity.
		FGuid Id;
		const UMaterialFunction* Function = Cast<UMaterialFunction>(Call.MaterialFunction);
		for (const UMaterialExpression* Expression : Function ? Function->GetExpressions() : TConstArrayView<TObjectPtr<UMaterialExpression>>())
		{
			const UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression);
			Id = Input && Input->InputName == Name ? Input->Id : Id;
		}
		for (const FFunctionExpressionInput& Each : Call.FunctionInputs)
		{
			if ((Each.ExpressionInput && Each.ExpressionInput->InputName == Name) || (Id.IsValid() && Each.ExpressionInputId == Id))
			{
				return Each.Input.Expression;
			}
		}
		return nullptr;
	}

	/** A material's static switch, as its instance says or its master: none for none. */
	TOptional<bool> SwitchOf(const UMaterialInterface* Material, const TCHAR* Parameter)
	{
		bool bValue = false;
		FGuid Guid;
		if (Material && Material->GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(Parameter), bValue, Guid))
		{
			return bValue;
		}
		return {};
	}

	float ScalarOf(const UMaterialInterface* Material, const TCHAR* Parameter)
	{
		float Value = -1.0f;
		if (Material)
		{
			Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Parameter), Value);
		}
		return Value;
	}

	FLinearColor VectorOf(const UMaterialInterface* Material, const TCHAR* Parameter)
	{
		FLinearColor Value(-1.0f, -1.0f, -1.0f);
		if (Material)
		{
			Material->GetVectorParameterValue(FHashedMaterialParameterInfo(Parameter), Value);
		}
		return Value;
	}
}

using namespace DreamCitySeasonMaterialTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonCollectionTest, "DreamCity.Season.TheCollectionHoldsTheSeasonSummerAndNoLitterUnlessSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonCollectionTest::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Held = Collection();
	if (!TestNotNull(TEXT("the collection the materials read"), Held))
	{
		return false;
	}
	using namespace DreamCity::Weather;
	const FCollectionScalarParameter* InSeason = Held->GetScalarParameterByName(Season);
	const FCollectionScalarParameter* Fallen = Held->GetScalarParameterByName(Litter);
	TestTrue(TEXT("the middle of summer unless set"), InSeason && InSeason->DefaultValue == DefaultSeason && DefaultSeason == 1.0f);
	TestTrue(TEXT("no fallen leaves unless set"), Fallen && Fallen->DefaultValue == 0.0f);
	TestTrue(TEXT("each with the identity it is always made with"), InSeason && Fallen && InSeason->Id == ParameterId(Season) && Fallen->Id == ParameterId(Litter)
		&& InSeason->Id.IsValid() && Fallen->Id.IsValid());
	// None another's: not the weather's, not Night's.
	TSet<FGuid> Ids;
	for (const FName Name : { Wetness, Snow, Puddles, Season, Litter })
	{
		Ids.Add(ParameterId(Name));
	}
	const FCollectionScalarParameter* Night = Held->GetScalarParameterByName(DreamCity::Night::Parameter);
	TestTrue(TEXT("each identity its own, none Night's"), Ids.Num() == 5 && Night && !Ids.Contains(Night->Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonSetTest, "DreamCity.Season.AWorldsSeasonIsSetInTheCollectionFromCodeAndTheConsole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonSetTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Weather;
	// The leaves as the season leaves them: none in summer, all by the end of autumn, fewer in winter, none in spring.
	TestEqual(TEXT("none in the middle of summer"), LitterOf(1.0f), 0.0f);
	TestEqual(TEXT("none as autumn starts"), LitterOf(1.6f), 0.0f);
	TestEqual(TEXT("half as autumn is half done"), LitterOf(2.1f), 0.5f, 1e-5f);
	TestEqual(TEXT("all by its end"), LitterOf(2.6f), 1.0f, 1e-5f);
	TestEqual(TEXT("fewer by the middle of winter"), LitterOf(3.0f), 0.4f, 1e-5f);
	TestEqual(TEXT("none by spring"), LitterOf(3.6f), 0.0f, 1e-5f);
	TestEqual(TEXT("a season round again the same"), LitterOf(6.1f), LitterOf(2.1f), 1e-5f);
	TestEqual(TEXT("seasons made 0 to 4"), WrapSeason(5.5f), 1.5f, 1e-5f);
	TestEqual(TEXT("and below 0 too"), WrapSeason(-0.5f), 3.5f, 1e-5f);

	DreamCityTests::FPhysicsWorld World;
	UWorld* Here = &World.Get();
	TestEqual(TEXT("summer unless set"), UDreamCityWeatherLibrary::GetSeason(Here), 1.0f);
	TestEqual(TEXT("no leaves unless set"), UDreamCityWeatherLibrary::GetLitter(Here), 0.0f);
	UDreamCityWeatherLibrary::SetSeason(Here, 2.1f);
	TestEqual(TEXT("as set"), UDreamCityWeatherLibrary::GetSeason(Here), 2.1f, 1e-5f);
	TestEqual(TEXT("its leaves as the season leaves them"), UDreamCityWeatherLibrary::GetLitter(Here), 0.5f, 1e-5f);
	UDreamCityWeatherLibrary::SetSeason(Here, 6.6f, false);
	TestEqual(TEXT("made 0 to 4"), UDreamCityWeatherLibrary::GetSeason(Here), 2.6f, 1e-4f);
	TestEqual(TEXT("its leaves left as they were when said"), UDreamCityWeatherLibrary::GetLitter(Here), 0.5f, 1e-5f);
	UDreamCityWeatherLibrary::SetLitter(Here, 1.5f);
	TestEqual(TEXT("leaves held to 1"), UDreamCityWeatherLibrary::GetLitter(Here), 1.0f);

	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Season 3"), *GLog, Here);
	TestTrue(TEXT("the console sets the season, and the leaves as it leaves them"), FMath::IsNearlyEqual(UDreamCityWeatherLibrary::GetSeason(Here), 3.0f)
		&& FMath::IsNearlyEqual(UDreamCityWeatherLibrary::GetLitter(Here), 0.4f, 1e-5f));
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Season 0.5 0.25"), *GLog, Here);
	TestTrue(TEXT("or the leaves as it is told"), FMath::IsNearlyEqual(UDreamCityWeatherLibrary::GetSeason(Here), 0.5f)
		&& FMath::IsNearlyEqual(UDreamCityWeatherLibrary::GetLitter(Here), 0.25f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonFunctionTest, "DreamCity.Season.TheSeasonsFunctionReadsItByItsIdentitiesForAnyMaterial",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonFunctionTest::RunTest(const FString& Parameters)
{
	// The one place the season is worked out: it reads the collection's Season and Litter by their identities, and takes what any
	// material has -- a colour at the least -- a plant's unless told, fallen leaves only where told; each input as it is when
	// not given, the tints white and every leaf kept, so a plant told nothing more is drawn as it was.
	const UMaterialParameterCollection* Held = Collection();
	const UMaterialFunction* Season = Load<UMaterialFunction>(SeasonPath);
	const UMaterialFunction* Weights = Load<UMaterialFunction>(WeightsPath);
	const UMaterialFunction* Nature = Load<UMaterialFunction>(NaturePath);
	const UMaterialFunction* Weather = Load<UMaterialFunction>(WeatherPath);
	if (!TestNotNull(TEXT("the collection"), Held) || !TestNotNull(TEXT("the season's function"), Season) || !TestNotNull(TEXT("its weights' function"), Weights)
		|| !TestNotNull(TEXT("the season and the weather in one"), Nature) || !TestNotNull(TEXT("the weather's function"), Weather))
	{
		return false;
	}
	using namespace DreamCity::Weather;
	const FShape Shape = ShapeOf(*Season, Held);
	for (const FName Name : { DreamCity::Weather::Season, Litter })
	{
		const FGuid* Id = Shape.Read.Find(Name);
		TestTrue(FString::Printf(TEXT("it reads %s by its identity"), *Name.ToString()), Id && *Id == ParameterId(Name));
	}
	TestFalse(TEXT("and none of the weather"), Shape.Read.Contains(Wetness) || Shape.Read.Contains(Snow) || Shape.Read.Contains(Puddles));
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("OpacityMask"), TEXT("Roughness"), TEXT("Normal"), TEXT("SurfaceNormal"), TEXT("Rise"), TEXT("Rel"), TEXT("Foliage"), TEXT("Ground"),
		TEXT("Seasoned"), TEXT("SpringTint"), TEXT("SummerTint"), TEXT("AutumnTint"), TEXT("WinterTint"), TEXT("SpringLeaves"), TEXT("SummerLeaves"), TEXT("AutumnLeaves"),
		TEXT("WinterLeaves"), TEXT("SeasonShift"), TEXT("SeasonSpread"), TEXT("ClumpSpread"), TEXT("ClumpSize"), TEXT("LitterAmount"), TEXT("LitterMask"), TEXT("LitterFoot"),
		TEXT("LitterTint"), TEXT("LitterRoughness"), TEXT("Gutter") })
	{
		const UMaterialExpressionFunctionInput* const* Input = Shape.Inputs.Find(Name);
		TestTrue(FString::Printf(TEXT("it takes %s, with what it is when not given"), Name), Input && (*Input)->bUsePreviewValueAsDefault);
	}
	const auto Flag = [&Shape](const TCHAR* Name)
	{
		const UMaterialExpressionFunctionInput* const* Input = Shape.Inputs.Find(Name);
		const UMaterialExpressionStaticBool* Preview = Input ? Cast<UMaterialExpressionStaticBool>((*Input)->Preview.Expression) : nullptr;
		return Input && (*Input)->InputType == FunctionInput_StaticBool && Preview ? TOptional<bool>(Preview->Value) : TOptional<bool>();
	};
	TestTrue(TEXT("a plant unless told"), Flag(TEXT("Foliage")) == TOptional<bool>(true));
	TestTrue(TEXT("fallen leaves only where told"), Flag(TEXT("Ground")) == TOptional<bool>(false));
	for (const TCHAR* Name : { TEXT("SpringTint"), TEXT("SummerTint"), TEXT("AutumnTint"), TEXT("WinterTint"), TEXT("LitterTint") })
	{
		const UMaterialExpressionFunctionInput* const* Input = Shape.Inputs.Find(Name);
		TestTrue(FString::Printf(TEXT("%s white unless given"), Name), Input && (*Input)->PreviewValue == FVector4f(1.0f, 1.0f, 1.0f, 0.0f));
	}
	for (const TCHAR* Name : { TEXT("SpringLeaves"), TEXT("SummerLeaves"), TEXT("AutumnLeaves"), TEXT("WinterLeaves"), TEXT("Seasoned") })
	{
		const UMaterialExpressionFunctionInput* const* Input = Shape.Inputs.Find(Name);
		TestTrue(FString::Printf(TEXT("%s 1 unless given"), Name), Input && (*Input)->PreviewValue.X == 1.0f);
	}
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("Roughness"), TEXT("Normal"), TEXT("OpacityMask"), TEXT("Leaves"), TEXT("Litter"), TEXT("AmbientOcclusion") })
	{
		TestTrue(FString::Printf(TEXT("it gives %s"), Name), Shape.Outputs.Contains(Name));
	}
	// A ground's ambient occlusion through it, none where fallen leaves lie over its seams; none given, none taken.
	const UMaterialExpressionFunctionInput* const* Occlusion = Shape.Inputs.Find(TEXT("AmbientOcclusion"));
	TestTrue(TEXT("it takes AmbientOcclusion, 1 unless given"), Occlusion && (*Occlusion)->PreviewValue.X == 1.0f);
	TestTrue(TEXT("in the material library"), Season->bExposeToLibrary);
	TestTrue(TEXT("it reads how far a kerb is from the second texture coordinates (DreamCity::KerbUV)"), Season->GetExpressions().ContainsByPredicate([](const UMaterialExpression* Expression)
	{
		const UMaterialExpressionTextureCoordinate* Coordinates = Cast<UMaterialExpressionTextureCoordinate>(Expression);
		return Coordinates && Coordinates->CoordinateIndex == 1;
	}));

	// Its weights: the collection's Season by its identity, the four seasons and the season itself.
	const FShape Weighed = ShapeOf(*Weights, Held);
	const FGuid* Read = Weighed.Read.Find(DreamCity::Weather::Season);
	TestTrue(TEXT("the weights read the season by its identity"), Read && *Read == ParameterId(DreamCity::Weather::Season));
	for (const TCHAR* Name : { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter"), TEXT("Season") })
	{
		TestTrue(FString::Printf(TEXT("the weights give %s"), Name), Weighed.Outputs.Contains(Name));
	}
	TestTrue(TEXT("the weights in the material library"), Weights->bExposeToLibrary);

	// The two in one: a call of each, the weather's colour, roughness and normal the season's, every input of both once.
	const FShape Both = ShapeOf(*Nature, Held);
	const UMaterialExpressionMaterialFunctionCall* const* Seasoning = Both.Calls.FindByPredicate([Season](const UMaterialExpressionMaterialFunctionCall* Call) { return Call->MaterialFunction == Season; });
	const UMaterialExpressionMaterialFunctionCall* const* Weathering = Both.Calls.FindByPredicate([Weather](const UMaterialExpressionMaterialFunctionCall* Call) { return Call->MaterialFunction == Weather; });
	if (TestTrue(TEXT("both in one: a call of each"), Both.Calls.Num() == 2 && Seasoning && Weathering))
	{
		for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("Roughness"), TEXT("Normal") })
		{
			TestTrue(FString::Printf(TEXT("the weather's %s the season's"), Name), FeedOf(**Weathering, Name) == *Seasoning);
		}
	}
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("OpacityMask"), TEXT("Foliage"), TEXT("Ground"), TEXT("AutumnTint"), TEXT("Weathered"), TEXT("PuddleMask"), TEXT("SnowColour") })
	{
		TestTrue(FString::Printf(TEXT("both in one take %s"), Name), Both.Inputs.Contains(Name));
	}
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("Roughness"), TEXT("Normal"), TEXT("OpacityMask"), TEXT("Leaves"), TEXT("Litter"), TEXT("Wet"), TEXT("Snow"), TEXT("Film"), TEXT("Puddles") })
	{
		TestTrue(FString::Printf(TEXT("both in one give %s"), Name), Both.Outputs.Contains(Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonOcclusionTest, "DreamCity.Season.BothInOneTakeAndGiveTheOcclusionAsTheSeasonDoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonOcclusionTest::RunTest(const FString& Parameters)
{
	// A ground's ambient occlusion goes into the season and the weather in one and comes out of it as the season gives it: in at
	// the season's own input, out straight from the season's own output, nothing between. The season gives back what it is given
	// with no ground, and with a ground a lerp from it to none by as much as fallen leaves cover the point -- the very cover it
	// gives as Litter -- so wherever none lie, in the middle of summer with no litter everywhere, what it is given to the bit.
	const UMaterialParameterCollection* Held = Collection();
	const UMaterialFunction* Season = Load<UMaterialFunction>(SeasonPath);
	const UMaterialFunction* Nature = Load<UMaterialFunction>(NaturePath);
	if (!TestNotNull(TEXT("the collection"), Held) || !TestNotNull(TEXT("the season's function"), Season) || !TestNotNull(TEXT("the season and the weather in one"), Nature))
	{
		return false;
	}
	const auto OutputOf = [](const UMaterialFunction& Function, const FName Name) -> const UMaterialExpressionFunctionOutput*
	{
		for (const UMaterialExpression* Expression : Function.GetExpressions())
		{
			const UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression);
			if (Output && Output->OutputName == Name)
			{
				return Output;
			}
		}
		return nullptr;
	};
	const FName Occlusion(TEXT("AmbientOcclusion"));

	// The season's own: as given with no ground; with one, a lerp from it to 1 by the cover it gives as Litter.
	const FShape Seasons = ShapeOf(*Season, Held);
	const UMaterialExpressionFunctionInput* const* SeasonsIn = Seasons.Inputs.Find(Occlusion);
	const UMaterialExpressionFunctionInput* const* Ground = Seasons.Inputs.Find(TEXT("Ground"));
	const UMaterialExpressionFunctionOutput* SeasonsOut = OutputOf(*Season, Occlusion);
	const UMaterialExpressionFunctionOutput* SeasonsLitter = OutputOf(*Season, TEXT("Litter"));
	const UMaterialExpressionStaticSwitch* Switch = SeasonsOut ? Cast<UMaterialExpressionStaticSwitch>(SeasonsOut->A.Expression) : nullptr;
	const UMaterialExpressionStaticSwitch* LitterSwitch = SeasonsLitter ? Cast<UMaterialExpressionStaticSwitch>(SeasonsLitter->A.Expression) : nullptr;
	const UMaterialExpressionLinearInterpolate* Toward = Switch ? Cast<UMaterialExpressionLinearInterpolate>(Switch->A.Expression) : nullptr;
	const UMaterialExpressionConstant* None = Toward ? Cast<UMaterialExpressionConstant>(Toward->B.Expression) : nullptr;
	if (TestTrue(TEXT("the season takes and gives it, ground or not"), SeasonsIn && Ground && Switch && LitterSwitch && Switch->Value.Expression == *Ground))
	{
		TestTrue(TEXT("with no ground, what it is given"), Switch->B.Expression == *SeasonsIn);
		TestTrue(TEXT("with a ground, a lerp from what it is given to none"), Toward && Toward->A.Expression == *SeasonsIn && None && None->R == 1.0f);
		TestTrue(TEXT("by as much as fallen leaves cover the point, as it gives Litter"), Toward && LitterSwitch->Value.Expression == *Ground
			&& Toward->Alpha.Expression && Toward->Alpha.Expression == LitterSwitch->A.Expression);
	}

	// Both in one: in at the season's input, 1 unless given; out straight from the season's output.
	const FShape Both = ShapeOf(*Nature, Held);
	const UMaterialExpressionMaterialFunctionCall* const* Seasoning = Both.Calls.FindByPredicate([Season](const UMaterialExpressionMaterialFunctionCall* Call) { return Call->MaterialFunction == Season; });
	const UMaterialExpressionFunctionInput* const* BothIn = Both.Inputs.Find(Occlusion);
	TestTrue(TEXT("both in one take it, 1 unless given"), BothIn && (*BothIn)->bUsePreviewValueAsDefault && (*BothIn)->PreviewValue.X == 1.0f);
	TestTrue(TEXT("into the season's own input"), Seasoning && BothIn && FeedOf(**Seasoning, Occlusion) == *BothIn);
	const UMaterialExpressionFunctionOutput* BothOut = OutputOf(*Nature, Occlusion);
	if (TestNotNull(TEXT("both in one give it"), BothOut) && TestNotNull(TEXT("a call of the season"), Seasoning))
	{
		// A call finds its function's outputs by their identities, as its inputs; the index of the season's own among them.
		const int32 Index = (*Seasoning)->FunctionOutputs.IndexOfByPredicate([SeasonsOut, Occlusion](const FFunctionExpressionOutput& Each)
		{
			return (Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Occlusion) || Each.Output.OutputName == Occlusion
				|| (SeasonsOut && Each.ExpressionOutputId == SeasonsOut->Id);
		});
		TestTrue(TEXT("straight from the season's own output, nothing between"), Index != INDEX_NONE && BothOut->A.Expression == *Seasoning && BothOut->A.OutputIndex == Index);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonMastersTest, "DreamCity.Season.TheLibrarysMastersTakeTheSeasonBeforeTheWeather",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonMastersTest::RunTest(const FString& Parameters)
{
	// The surfaces and a roof's tiles take the season from its function, before the weather -- the weather's colour and roughness
	// are the season's -- read none of it themselves, and follow it only as an instance says: a plant's colour and the fallen
	// leaves each a static switch, off unless said. A sign's letters follow none.
	const UMaterialParameterCollection* Held = Collection();
	const UMaterialFunction* Season = Load<UMaterialFunction>(SeasonPath);
	const UMaterialFunction* Weather = Load<UMaterialFunction>(WeatherPath);
	if (!TestNotNull(TEXT("the collection"), Held) || !TestNotNull(TEXT("the season's function"), Season) || !TestNotNull(TEXT("the weather's function"), Weather))
	{
		return false;
	}
	using namespace DreamCity::Weather;
	for (const TCHAR* Path : { TEXT("/DreamCity/Materials/M_Surface"), TEXT("/DreamCity/Materials/M_RoofTiles") })
	{
		const UMaterial* Material = Load<UMaterial>(Path);
		if (!TestNotNull(Path, Material))
		{
			continue;
		}
		const UMaterialExpressionMaterialFunctionCall* Seasoning = nullptr;
		const UMaterialExpressionMaterialFunctionCall* Weathering = nullptr;
		int32 Seasonings = 0;
		int32 Own = 0;
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			if (const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
			{
				Seasonings += Call->MaterialFunction == Season ? 1 : 0;
				Seasoning = Call->MaterialFunction == Season ? Call : Seasoning;
				Weathering = Call->MaterialFunction == Weather ? Call : Weathering;
			}
			const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression);
			Own += Parameter && Parameter->Collection == Held && (Parameter->ParameterName == DreamCity::Weather::Season || Parameter->ParameterName == Litter) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s takes the season from its function"), Path), Seasonings, 1);
		TestEqual(FString::Printf(TEXT("%s reads none of it itself"), Path), Own, 0);
		TestTrue(FString::Printf(TEXT("%s takes the weather over the season's colour and roughness"), Path), Seasoning && Weathering
			&& FeedOf(*Weathering, TEXT("BaseColor")) == Seasoning && FeedOf(*Weathering, TEXT("Roughness")) == Seasoning);
		TestTrue(FString::Printf(TEXT("%s a plant only where an instance says"), Path), SwitchOf(Material, TEXT("Seasonal")) == TOptional<bool>(false));
		TestTrue(FString::Printf(TEXT("%s fallen leaves only where an instance says"), Path), SwitchOf(Material, TEXT("Littered")) == TOptional<bool>(false));
	}
	const UMaterial* Letters = Load<UMaterial>(TEXT("/DreamCity/Materials/M_DreamCityWords"));
	TestTrue(TEXT("a sign's letters follow no season"), Letters && !Letters->GetExpressions().ContainsByPredicate([Season](const UMaterialExpression* Expression)
	{
		const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
		return Call && Call->MaterialFunction == Season;
	}));

	// The library's plants follow it; a crown dressed for autumn when the city is baked for it does not, being autumn already.
	const UMaterialInterface* Leaves = Load<UMaterialInterface>(TEXT("/DreamCity/Kits/Materials/MI_Leaves"));
	TestTrue(TEXT("a street tree's crown follows the season"), SwitchOf(Leaves, TEXT("Seasonal")) == TOptional<bool>(true));
	TestTrue(TEXT("rust in autumn"), VectorOf(Leaves, TEXT("AutumnTint")).R > 2.0f && ScalarOf(Leaves, TEXT("WinterLeaves")) == 0.0f);
	TestTrue(TEXT("its trees turning days apart, within the middle of each season"), ScalarOf(Leaves, TEXT("SeasonSpread")) > 0.0f
		&& ScalarOf(Leaves, TEXT("SeasonSpread")) + ScalarOf(Leaves, TEXT("ClumpSpread")) < 0.5f);
	TestTrue(TEXT("a hedge follows it, every leaf kept"), SwitchOf(Load<UMaterialInterface>(TEXT("/DreamCity/Kits/Materials/MI_Hedge")), TEXT("Seasonal")) == TOptional<bool>(true)
		&& ScalarOf(Load<UMaterialInterface>(TEXT("/DreamCity/Kits/Materials/MI_Hedge")), TEXT("WinterLeaves")) == 1.0f);
	TestTrue(TEXT("a crown dressed for autumn does not"), SwitchOf(Load<UMaterialInterface>(TEXT("/DreamCity/Kits/Materials/MI_LeavesAutumn")), TEXT("Seasonal")) == TOptional<bool>(false));
	const UMaterialInterface* Park = Load<UMaterialInterface>(TEXT("/DreamCity/Materials/Streets/MI_Park"));
	TestTrue(TEXT("a lawn follows it, and gathers fallen leaves"), SwitchOf(Park, TEXT("Seasonal")) == TOptional<bool>(true) && SwitchOf(Park, TEXT("Littered")) == TOptional<bool>(true));
	TestTrue(TEXT("a sidewalk's pavers gather them"), SwitchOf(Load<UMaterialInterface>(TEXT("/DreamCity/Materials/Streets/MI_Sidewalk")), TEXT("Littered")) == TOptional<bool>(true));
	for (const TCHAR* Road : { TEXT("/DreamCity/Materials/Streets/MI_Carriageway"), TEXT("/DreamCity/Materials/Streets/MI_ColourPaving") })
	{
		const UMaterialInterface* Carriageway = Load<UMaterialInterface>(Road);
		TestTrue(FString::Printf(TEXT("%s gathers them along its kerbs alone, its traffic sweeping the rest away"), Road), SwitchOf(Carriageway, TEXT("Littered")) == TOptional<bool>(true)
			&& ScalarOf(Carriageway, TEXT("LitterAmount")) == 1.0f && ScalarOf(Carriageway, TEXT("Gutter")) == 60.0f);
	}
	TestTrue(TEXT("a sidewalk anywhere on it"), ScalarOf(Load<UMaterialInterface>(TEXT("/DreamCity/Materials/Streets/MI_Sidewalk")), TEXT("Gutter")) == 0.0f);
	const UMaterialInterface* Wall = Load<UMaterialInterface>(TEXT("/DreamCity/Kits/Materials/MI_Wall"));
	TestTrue(TEXT("a wall neither"), SwitchOf(Wall, TEXT("Seasonal")) == TOptional<bool>(false) && SwitchOf(Wall, TEXT("Littered")) == TOptional<bool>(false));
	return true;
}

#endif
