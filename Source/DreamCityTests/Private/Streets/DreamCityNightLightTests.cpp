// Copyright DreamMoon. All Rights Reserved.

// How brightly a city gives light at night (FDreamCityNightLight): as its .dct says, given the materials by its night
// component, and the lights it stands shared between the street lamps and the shops' fronts; and, as the library lights its
// towns, the street lamps a tenth to a quarter of the light, the shops and their signs more than the windows.

#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightSettingTest, "DreamCity.Night.Light.ACityLightsItsShopsWindowsAndLampsAsItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightSettingTest::RunTest(const FString& Parameters)
{
	const auto Errors = [](const FDreamCityDctResult& Result, const TCHAR* Code)
	{
		return Result.Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Code == Code;
		}).Num();
	};
	const auto Clean = [](const FDreamCityDctResult& Result)
	{
		return !Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
	};

	// What it says, and what it does not as it was.
	const FDreamCityDctResult Said = DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Shops = 2, Windows = 0.5, Lamps = 0.25, ShopLights = 4);\n}"));
	TestTrue(TEXT("it compiles"), Clean(Said));
	TestTrue(TEXT("as it says"), Said.City.NightLight == FDreamCityNightLight{ 2.0f, 0.5f, 0.25f, 4 });
	const FDreamCityDctResult Some = DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Lamps = 0.5);\n}"));
	FDreamCityNightLight Lamps;
	Lamps.Lamps = 0.5f;
	TestTrue(TEXT("the rest as it was"), Clean(Some) && Some.City.NightLight == Lamps);
	TestTrue(TEXT("and all of it unless it says"), DreamCity::Dct::Compile(TEXT("city A {\n}")).City.NightLight == FDreamCityNightLight());

	// What it cannot say.
	TestEqual(TEXT("no less than none"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Shops = -1);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("a whole number of shops' lights"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(ShopLights = 2.5);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("up to 256"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(ShopLights = 300);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("nothing else"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Glare = 1);\n}")), DreamCity::DctCodes::UnknownArgument), 1);
	TestEqual(TEXT("night(...) and nothing else"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = 0.5;\n}")), DreamCity::DctCodes::WrongArgument), 1);

	// What each piece lit at night is lit by.
	using namespace DreamCity::Night;
	const FDreamCityNightLight Light{ 2.0f, 0.5f, 0.25f, 4 };
	TestEqual(TEXT("a lamp by the lamps"), GlowOf(Light, LampGroup, FVector3f::ZeroVector), 0.25f);
	TestEqual(TEXT("a sign by the shops"), GlowOf(Light, ShopGroup, FVector3f::ZeroVector), 2.0f);
	TestEqual(TEXT("a shop's front by the shops"), GlowOf(Light, WindowGroup, FVector3f(DreamCity::Windows::Shop, 0.5f, 0.5f)), 2.0f);
	TestEqual(TEXT("a home's window by the windows"), GlowOf(Light, WindowGroup, FVector3f(DreamCity::Windows::Home, 0.5f, 0.5f)), 0.5f);
	TestEqual(TEXT("and glass of no window's"), GlowOf(Light, WindowGroup, FVector3f::ZeroVector), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightBudgetTest, "DreamCity.Night.Light.TheNearestShopLightsShareTheBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightBudgetTest::RunTest(const FString& Parameters)
{
	// Six street lights 10 m apart along a street, and four lights over shops' fronts beside them, half a span on.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(1000.0 * Index, 0.0, 800.0);
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(500.0 + 1000.0 * Index, 600.0, 360.0);
		Point.Lot = FDreamCityId(EDreamCityIdKind::Lot, 100 + Index);
	}
	Data->NightLight = FDreamCityNightLight{ 2.0f, 1.0f, 0.5f, 2 };
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	City->City = Data;
	UDreamCityNightComponent& Night = *City->Night;
	Night.bFollowSun = false;
	Night.bFollowClock = false;
	Night.bSetMaterials = false;
	Night.Hour = 22.0f;
	Night.MaxLights = 5;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("the street's and the shops' lights read apart"), Night.StreetLights().Num() * 10 + Night.ShopLights().Num(), 64);
	TestEqual(TEXT("as many as it may"), Night.LightsShown(), 5);
	TestEqual(TEXT("of them the shops' as many as the city says"), Night.ShopLightsShown(), 2);

	TArray<UPointLightComponent*> Lights;
	City->GetComponents(Lights);
	TArray<double> Street;
	TArray<double> Shops;
	for (const UPointLightComponent* Light : Lights)
	{
		if (!Light->IsVisible())
		{
			continue;
		}
		const bool bShop = FMath::IsNearlyEqual(Light->GetComponentLocation().Y, 600.0, 1.0);
		(bShop ? Shops : Street).Add(Light->GetComponentLocation().X);
		TestEqual(TEXT("each as bright as the city has it"), Light->Intensity, bShop ? Night.ShopIntensity * 2.0f : Night.Intensity * 0.5f, 0.01f);
		TestEqual(TEXT("and reaching as far as its kind"), Light->AttenuationRadius, bShop ? Night.ShopRadius : Night.Radius);
	}
	Street.Sort();
	Shops.Sort();
	TestTrue(TEXT("the nearest shops'"), Shops == TArray<double>({ 500.0, 1500.0 }));
	TestTrue(TEXT("and the nearest street lights the rest"), Street == TArray<double>({ 0.0, 1000.0, 2000.0 }));

	// None of the shops' where the city says none: the street's all of them.
	Data->NightLight.ShopLights = 0;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("no shops' where it says none"), Night.ShopLightsShown(), 0);
	TestEqual(TEXT("the street's all of them"), Night.LightsShown(), 5);
	return true;
}

namespace DreamCityNightLightTests
{
	/** Mesh bounds from the assets. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	template <typename Type>
	Type* Load(const FString& Path)
	{
		const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<Type>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** How a material lights at night: how brightly, the share of its pieces lit where they are no window, and what it is. */
	struct FGlow
	{
		float Glow = 0.0f;
		float Share = 1.0f;
		float Group = DreamCity::Night::WindowGroup;
	};

	FGlow GlowOf(const UMaterialInterface* Material)
	{
		FGlow Out;
		if (Material)
		{
			Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGlow")), Out.Glow);
			Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightShare")), Out.Share);
			Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGroup")), Out.Group);
			// A screen, a lightbox and an advertisement's picture: AtNight times the city's shops' factor, every one of the
			// library's lit until after midnight.
			float AtNight = 0.0f;
			if (Out.Glow <= 0.0f && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("AtNight")), AtNight) && AtNight > 0.0f)
			{
				Out.Glow = AtNight;
				Out.Share = 1.0f;
				Out.Group = DreamCity::Night::ShopGroup;
			}
		}
		return Out;
	}

	/**
	 * The light a city gives at an hour of the night, lumens, as its materials and its night component give it: of each face
	 * lit, pi times its glow -- a luminance, nits -- times its area, m2, the share of it lit and the city's factor for what it
	 * is; and of each light the night stands, what its cone sends down (DreamCity::Night::SpotFlux) of its candelas times the
	 * city's factor -- every street lamp's and every shop's, as if all of them stood, as all of them are lit.
	 */
	struct FLight
	{
		double Shops = 0.0;
		double Windows = 0.0;
		double Lamps = 0.0;

		double Total() const
		{
			return Shops + Windows + Lamps;
		}

		void Add(const FDreamCityNightLight& City, const FGlow& Glow, const FVector3f& Window, const double LitArea)
		{
			const double Light = UE_DOUBLE_PI * LitArea * Glow.Glow * DreamCity::Night::GlowOf(City, Glow.Group, Window);
			(Glow.Group >= 1.5f || (Glow.Group < 0.5f && Window.X >= 1.5f && Window.X < 2.5f) ? Shops : Glow.Group >= 0.5f ? Lamps : Windows) += Light;
		}
	};

	/** Each lit material slot of Mesh, as drawn with Materials, and its triangles' corners. */
	struct FLitSection
	{
		FGlow Glow;
		TArray<FVector3f> Triangles;
	};

	TArray<FLitSection> LitSections(const UStaticMesh& Mesh, const TArray<FString>& Materials)
	{
		TArray<FLitSection> Out;
		const FMeshDescription* Description = Mesh.GetMeshDescription(0);
		if (!Description)
		{
			return Out;
		}
		const FStaticMeshConstAttributes Attributes(*Description);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		const TPolygonGroupAttributesConstRef<FName> Slots = Attributes.GetPolygonGroupMaterialSlotNames();
		TMap<int32, int32> SectionOf;
		for (const FTriangleID Triangle : Description->Triangles().GetElementIDs())
		{
			const int32 Slot = Mesh.GetMaterialIndex(Slots[Description->GetTrianglePolygonGroup(Triangle)]);
			const int32* Found = SectionOf.Find(Slot);
			if (!Found)
			{
				const FString Override = Materials.IsValidIndex(Slot) ? Materials[Slot] : FString();
				FLitSection Section;
				Section.Glow = GlowOf(!Override.IsEmpty() ? Load<UMaterialInterface>(Override) : Mesh.GetMaterial(Slot));
				Found = &SectionOf.Add(Slot, Section.Glow.Glow > 0.0f ? Out.Add(Section) : INDEX_NONE);
			}
			if (*Found != INDEX_NONE)
			{
				for (const FVertexInstanceID Corner : Description->GetTriangleVertexInstances(Triangle))
				{
					Out[*Found].Triangles.Add(Positions[Description->GetVertexInstanceVertex(Corner)]);
				}
			}
		}
		return Out;
	}

	double AreaOf(TConstArrayView<FVector> Corners)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			Area += 0.5 * FVector::CrossProduct(Corners[Index + 1] - Corners[Index], Corners[Index + 2] - Corners[Index]).Size() / 10000.0;
		}
		return Area;
	}

	FLight LightOf(const UDreamCityData& Data, const double Hour, TFunction<bool(const FVector&)> Within = nullptr,
		TFunction<bool(const FDreamCitySurfaceMesh&)> Letters = nullptr)
	{
		FLight Out;
		if (!Within)
		{
			Within = [](const FVector&) { return true; };
		}
		const FDreamCityNightLight& City = Data.NightLight;
		const auto Groups = [&Out, &City, Hour, &Within](const TArray<FDreamCityInstanceGroup>& Instances)
		{
			for (const FDreamCityInstanceGroup& Group : Instances)
			{
				const UStaticMesh* Mesh = Group.Mesh.IsEmpty() ? nullptr : Load<UStaticMesh>(Group.Mesh);
				for (const FLitSection& Section : Mesh ? LitSections(*Mesh, Group.Materials) : TArray<FLitSection>())
				{
					for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
					{
						const FVector3f Window = Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector;
						const float Rise = Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index].Y : 0.0f;
						// A window lit as the hour says, else the share of the material's pieces lit.
						const double Lit = Window.X >= 0.5f ? (DreamCity::Night::WindowLit(Window, Rise, Hour) ? 1.0 : 0.0) : Section.Glow.Share;
						if (Lit > 0.0 && Within(Group.Transforms[Index].GetLocation()))
						{
							TArray<FVector> Corners;
							for (const FVector3f& Corner : Section.Triangles)
							{
								Corners.Add(Group.Transforms[Index].TransformPosition(FVector(Corner)));
							}
							Out.Add(City, Section.Glow, Window, Lit * AreaOf(Corners));
						}
					}
				}
			}
		};
		// Letters alone, where it asks for theirs: no pieces', no lights'.
		if (!Letters)
		{
			Groups(Data.Instances);
			Groups(Data.StreetPieces);
		}
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			const FGlow Glow = GlowOf(Surface.Material.IsEmpty() ? nullptr : Load<UMaterialInterface>(Surface.Material));
			if (Glow.Glow > 0.0f && (!Letters || Letters(Surface)))
			{
				// A quad of a word's cell (its corners each with the cell, their second and third coordinates) gives light where
				// the word's glyphs are: its area over the share of the cell it shows, times the share the glyphs cover.
				const bool bQuads = Surface.ExtraUVChannels == 2 && Surface.ExtraUVs.Num() == Surface.Positions.Num() * 2;
				TArray<FVector> Corners;
				double Inked = 0.0;
				for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
				{
					if (!Within(FVector(Surface.Positions[Surface.Indices[Index]])))
					{
						continue;
					}
					const int32 First = Surface.Indices[Index];
					const FDreamCityWordCell* Cell = bQuads ? Data.Expansion.Words.FindByPredicate([&Surface, First](const FDreamCityWordCell& Each)
					{
						return Each.Origin.Equals(Surface.ExtraUVs[First * 2], 1e-5f) && Each.Size.Equals(Surface.ExtraUVs[First * 2 + 1], 1e-5f);
					}) : nullptr;
					TArray<FVector> Triangle;
					TArray<FVector2D> Local;
					for (int32 Corner = 0; Corner < 3; ++Corner)
					{
						Triangle.Add(FVector(Surface.Positions[Surface.Indices[Index + Corner]]));
						Local.Add(FVector2D(Surface.UVs[Surface.Indices[Index + Corner]]) * 0.01);
					}
					if (Cell)
					{
						Inked += DreamCity::Words::InkArea(*Cell, Triangle, Local) / 10000.0;
						continue;
					}
					Corners.Append(Triangle);
				}
				Out.Add(City, Glow, FVector3f::ZeroVector, Glow.Share * (AreaOf(Corners) + Inked));
			}
		}
		if (Letters)
		{
			return Out;
		}
		// The lights the night stands, every one, each the light its cone sends down (DreamCity::Night::SpotFlux).
		const UDreamCityNightComponent* Night = GetDefault<UDreamCityNightComponent>();
		for (const FDreamCityPoint& Point : Data.Points)
		{
			if (Point.HasTag(DreamCity::PointTags::Light) && Within(Point.Location))
			{
				const double Candelas = Point.Lot.IsValid() ? Night->ShopIntensity * City.Shops : Night->Intensity * City.Lamps;
				(Point.Lot.IsValid() ? Out.Shops : Out.Lamps) += DreamCity::Night::SpotFlux(Candelas, Night->InnerConeAngle, Night->OuterConeAngle);
			}
		}
		return Out;
	}

	/** A library city, compiled, built and baked with its meshes; with Glyphs, its words written as triangles, as if it had no
	 *  atlas of them. */
	UDreamCityData* Baked(FAutomationTestBase& Test, const TCHAR* Package, const bool bGlyphs = false)
	{
		const FAssetMeshes Meshes;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &Meshes;
		FString File;
		FDreamCityPackages::Default().Resolve(Package, TEXT(".dct"), File);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		if (City.HasErrors())
		{
			for (const FDreamCityDiagnostic& Each : City.Diagnostics)
			{
				Test.AddInfo(Each.Message);
			}
			Test.AddError(FString::Printf(TEXT("%s compiles"), Package));
			return nullptr;
		}
		FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		if (bGlyphs)
		{
			Built.Words = DreamCity::Words::FAtlas();
		}
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString& Path) { return Load<UStaticMesh>(Path) != nullptr; });
		return Data;
	}
}

using namespace DreamCityNightLightTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightShareTest, "DreamCity.Night.Light.AtNightTheShopsAndWindowsOutshineTheStreetLights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightShareTest::RunTest(const FString& Parameters)
{
	// At ten at night, as the library lights it: on the island as a whole, and along the night town's shopping street --
	// between the streets behind it, 50 m either side -- the street lamps a tenth to a quarter of the light, the shops and
	// their signs more than the windows, as they are over the night town as a whole. The night town's homes, as homes are, are
	// lit mostly by their street lamps: said.
	const auto Say = [this](const TCHAR* What, const FLight& Light)
	{
		const double Lamps = Light.Total() > 0.0 ? Light.Lamps / Light.Total() : 0.0;
		AddInfo(FString::Printf(TEXT("%s at 22: shops %.0f lm, windows %.0f lm, lamps %.0f lm (%.2f)"), What, Light.Shops, Light.Windows, Light.Lamps, Lamps));
		return Lamps;
	};
	const auto Held = [this](const TCHAR* What, const FLight& Light, const double Lamps)
	{
		TestTrue(FString::Printf(TEXT("%s: the street lamps a tenth to a quarter of its light (%.2f)"), What, Lamps), Lamps >= 0.10 && Lamps <= 0.25);
		TestTrue(FString::Printf(TEXT("%s: the shops and their signs more than the windows"), What), Light.Shops > Light.Windows);
	};
	if (const TStrongObjectPtr<UDreamCityData> Island(Baked(*this, TEXT("@dreamcity/cities/Island"))); Island)
	{
		const FLight Light = LightOf(*Island, 22.0);
		Held(TEXT("the island"), Light, Say(TEXT("the island"), Light));
		// Its signs' letters, quads of its atlas of words, as much light as their glyphs' triangles gave: measured by where
		// their glyphs are, not by their cells' quads.
		const auto Letters = [](const FDreamCitySurfaceMesh& Surface) { return Surface.Material.StartsWith(TEXT("/DreamCity/Kits/Materials/MI_Neon")); };
		const TStrongObjectPtr<UDreamCityData> Glyphs(Baked(*this, TEXT("@dreamcity/cities/Island"), /*bGlyphs=*/true));
		const double Quads = LightOf(*Island, 22.0, nullptr, Letters).Total();
		const double Triangles = Glyphs ? LightOf(*Glyphs, 22.0, nullptr, Letters).Total() : 0.0;
		const FLight Before = Glyphs ? LightOf(*Glyphs, 22.0) : FLight();
		Say(TEXT("the island with its words as glyphs"), Before);
		AddInfo(FString::Printf(TEXT("the island's signs' letters at 22: %.0f lm as quads, %.0f lm as glyphs"), Quads, Triangles));
		TestTrue(FString::Printf(TEXT("the island's signs' letters as bright as quads as glyphs (%.0f lm, %.0f lm)"), Quads, Triangles),
			Triangles > 0.0 && FMath::Abs(Quads - Triangles) <= 0.15 * Triangles);
	}
	if (const TStrongObjectPtr<UDreamCityData> Town(Baked(*this, TEXT("@dreamcity/cities/Night"))); Town)
	{
		const FLight Street = LightOf(*Town, 22.0, [](const FVector& At) { return FMath::Abs(At.Y) < 5000.0; });
		Held(TEXT("the night town's shopping street"), Street, Say(TEXT("the night town's shopping street"), Street));
		Say(TEXT("the night town's homes"), LightOf(*Town, 22.0, [](const FVector& At) { return FMath::Abs(At.Y) >= 5000.0; }));
		// The town as a whole, its homes lit by their lamps, still the shops' and their signs' more than the windows'.
		const FLight Whole = LightOf(*Town, 22.0);
		Say(TEXT("the night town"), Whole);
		TestTrue(TEXT("the night town: the shops and their signs more than the windows"), Whole.Shops > Whole.Windows);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightWholeTownTest, "DreamCity.Night.Light.ByDefaultATownOfAFewHundredLampsIsLitWholeFromOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightWholeTownTest::RunTest(const FString& Parameters)
{
	// The night town, 320 m by 220 m, its lights as the night stands them by default: looking down its main street from
	// its west end, and from 140 m up 260 m off its south side, every street light is within reach and has a light, and the
	// shops' fronts as many as the town says -- none left dark by the budget.
	const TStrongObjectPtr<UDreamCityData> Town(Baked(*this, TEXT("@dreamcity/cities/Night")));
	if (!Town)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	City->City = Town.Get();
	UDreamCityNightComponent& Night = *City->Night;
	Night.bFollowSun = false;
	Night.bFollowClock = false;
	Night.bSetMaterials = false;
	Night.Hour = 22.0f;
	struct FView
	{
		const TCHAR* Name;
		FVector At;
		FRotator Looking;
	};
	const FView Views[] = {
		{ TEXT("down its main street"), FVector(-12000.0, 0.0, 450.0), FRotator(-4.0, 0.0, 0.0) },
		{ TEXT("from over it"), FVector(0.0, -26000.0, 14000.0), FRotator(-28.0, 90.0, 0.0) },
	};
	for (const FView& View : Views)
	{
		Night.Refresh(View.At, View.Looking.Vector());
		AddInfo(FString::Printf(TEXT("%s: %s"), View.Name, *DreamCity::Night::Report(World.Get())));
		TestTrue(FString::Printf(TEXT("%s: the town has its street lights"), View.Name), Night.StreetLights().Num() > 50);
		TestEqual(FString::Printf(TEXT("%s: every street light within reach"), View.Name), Night.StreetLightsWithin(), Night.StreetLights().Num());
		TestEqual(FString::Printf(TEXT("%s: every one with a light"), View.Name), Night.LightsShown() - Night.ShopLightsShown(), Night.StreetLights().Num());
		TestEqual(FString::Printf(TEXT("%s: the shops' fronts as many as the town says"), View.Name), Night.ShopLightsShown(),
			FMath::Min(Night.ShopLightsWithin(), Town->NightLight.ShopLights));
	}
	return true;
}

#endif
