// Copyright DreamMoon. All Rights Reserved.

// What six cities bake, to the bit, against Tests/Settle/CityDigests.txt: the island, settled by its table; the medieval town,
// which no profile dresses; three pieces of open ground dressed by a grammar -- a terraced park, a park on a slope and a flat
// plaza -- and the dressed test town, none of which names a table. The five that name none bake as they did before the
// city's dressing was settled at all: the built-in table is the filters it took the place of. A difference writes
// CityDigests.txt.actual beside the golden for review.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Hash/xxhash.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleDigestTests
{
	/** Ground of its own sloping away from a point far to the west, four streets round a block reserved whole. */
	const TCHAR* const Slope = TEXT(R"DCT(import "@dreamcity/grammars/Grove.dcg";

city Terraced(Seed = 7)
{
    Boundary = rect(Size = (320m, 220m));
    area Foot = circle(Radius = 1m, Center = (-2000m, 0m), Segments = 8);
    Ground = Height(dist(Foot) * 0.08);
    {Terraces}
    {Dress}

    network {
        South = line((-150m, -50m), (150m, -50m), Class = Street);
        North = line((-150m, 50m), (150m, 50m), Class = Street);
        West  = line((-110m, -100m), (-110m, 100m), Class = Street);
        East  = line((110m, -100m), (110m, 100m), Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Corner = 4m; Crossing = 3m; }
    }

    district Green {
        Fill    = none;
        Reserve = { {Kind}: 100% };
    }
}
)DCT");

	/** A lawn, a bench and a seat on it. */
	const TCHAR* const Grove = TEXT(R"DCG(grammar Grove(Kit = "@dreamcity/kits/Box")
{
    Lot   -> Lawn Bench Seat
    Lawn  -> offset(-2m) Grass
    Grass -> poly(Material = "/Game/M_Grass")
    Bench -> mesh(Kit.Panel, Fit = Center, Place = 0.5)
    Seat  -> point("seat")
}
)DCG");

	struct FDigest
	{
		FXxHash64Builder Hash;

		template <typename T>
		void Add(const T& Value)
		{
			Hash.Update(&Value, sizeof(T));
		}

		void Add(const FString& Text)
		{
			Hash.Update(*Text, Text.Len() * sizeof(TCHAR));
		}

		void Add(const FTransform& Transform)
		{
			Add(Transform.GetTranslation());
			Add(Transform.GetRotation());
			Add(Transform.GetScale3D());
		}

		void Add(const FDreamCityId& Id)
		{
			Add(Id.ToString());
		}

		uint64 Done()
		{
			return Hash.Finalize().Hash;
		}
	};

	/** What the bake made of a city: its pieces along the streets, its places and its surfaces, each as a count and a hash. */
	FString DigestOf(const UDreamCityData& Data)
	{
		FDigest Pieces;
		int32 PieceCount = 0;
		for (const FDreamCityInstanceGroup& Group : Data.StreetPieces)
		{
			Pieces.Add(Group.Mesh);
			for (const FString& Material : Group.Materials)
			{
				Pieces.Add(Material);
			}
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				Pieces.Add(Group.Transforms[Index]);
				Pieces.Add(Group.Instances[Index]);
				Pieces.Add(Group.Lots[Index]);
				++PieceCount;
			}
			for (const FVector3f& Tint : Group.Tints)
			{
				Pieces.Add(Tint);
			}
		}
		FDigest Points;
		for (const FDreamCityPoint& Point : Data.Points)
		{
			Points.Add(Point.Id);
			for (const FName& Tag : Point.Tags)
			{
				Points.Add(Tag.ToString());
			}
			Points.Add(Point.Location);
			Points.Add(Point.Forward);
			Points.Add(Point.Lot);
			Points.Add(Point.Road);
			Points.Add(Point.Junction);
		}
		FDigest Surfaces;
		int32 Vertices = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			Surfaces.Add(static_cast<int32>(Surface.Kind));
			Surfaces.Add(Surface.Material);
			Surfaces.Hash.Update(Surface.Positions.GetData(), Surface.Positions.Num() * sizeof(FVector3f));
			Surfaces.Hash.Update(Surface.Indices.GetData(), Surface.Indices.Num() * sizeof(int32));
			Surfaces.Hash.Update(Surface.UVs.GetData(), Surface.UVs.Num() * sizeof(FVector2f));
			Vertices += Surface.Positions.Num();
		}
		// And how its pieces are used: each item, where it stands, what kind it is and what of the city's is its own.
		FDigest Items;
		const FDreamCityInteractionItems& Used = Data.Interaction.Items;
		for (int32 Item = 0; Item < Used.Num(); ++Item)
		{
			Items.Add(Used.Pieces[Item]);
			Items.Add(Used.Locations[Item]);
			Items.Add(Used.Rotations[Item]);
			Items.Add(Used.Scales[Item]);
			const FDreamCityInteractionTemplate& Template = Data.Interaction.Templates[Used.Templates[Item]];
			Items.Add(Template.Kit + TEXT(".") + Template.Slot.ToString());
			Items.Add(Template.Interaction.Points.Num());
			Items.Add(Used.Flags[Item]);
			Items.Add(Used.Owners[Item]);
			for (int32 Link = 0; Link < Used.LinkCounts[Item]; ++Link)
			{
				Items.Add(Used.Links[Used.FirstLinks[Item] + Link]);
			}
		}
		return FString::Printf(TEXT("street pieces %d %016llx\npoints %d %016llx\nsurfaces %d %d %016llx\nitems %d %016llx\n"), PieceCount, Pieces.Done(), Data.Points.Num(),
			Points.Done(), Data.Surfaces.Num(), Vertices, Surfaces.Done(), Used.Num(), Items.Done());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleDigestTest, "DreamCity.Settle.SixCitiesBakeAsTheyDidToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleDigestTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySettleDigestTests;
	FString Digests;
	const auto Write = [&](const FString& Name, const FDreamCityCompiledCity& City)
	{
		if (City.HasErrors())
		{
			AddError(FString::Printf(TEXT("%s does not compile"), *Name));
			return;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		Digests += FString::Printf(TEXT("== %s\n%s"), *Name, *DigestOf(*Data.Get()));
	};
	Write(TEXT("Island"), DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island"))));
	Write(TEXT("Medieval"), DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval"))));
	const auto Park = [](const FString& Terraces, const FString& Dress, const FString& Kind, const bool bFlat)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Text = FString(Slope).Replace(TEXT("{Terraces}"), *Terraces).Replace(TEXT("{Dress}"), *Dress).Replace(TEXT("{Kind}"), *Kind);
		if (bFlat)
		{
			Text = Text.Replace(TEXT("Ground = Height(dist(Foot) * 0.08);"), TEXT(""));
		}
		Files.Texts.Add(TEXT("Cities/Terraced.dct"), Text);
		Files.Texts.Add(TEXT("Lib/grammars/Grove.dcg"), Grove);
		return DreamCity::Project::CompileCity(TEXT("Cities/Terraced.dct"), DreamCityTests::SmallSources(Files));
	};
	Write(TEXT("Terraced"), Park(TEXT("ParkTerraces = 1.5m;"), TEXT("ParkGrammar = Grove;"), TEXT("Park"), false));
	Write(TEXT("Sloped"), Park(TEXT(""), TEXT("ParkGrammar = Grove;"), TEXT("Park"), false));
	Write(TEXT("Plaza"), Park(TEXT(""), TEXT("PlazaGrammar = Grove;"), TEXT("Plaza"), true));
	Write(TEXT("Dressed"), DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(DreamCityTests::DressedFiles())));

	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	if (!TestTrue(TEXT("the plugin is found"), Plugin.IsValid()))
	{
		return false;
	}
	const FString GoldenPath = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Settle"), TEXT("CityDigests.txt"));
	const FString ActualPath = GoldenPath + TEXT(".actual");
	FString Golden;
	FFileHelper::LoadFileToString(Golden, *GoldenPath);
	Golden.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	if (Golden != Digests)
	{
		FFileHelper::SaveStringToFile(Digests, *ActualPath);
		AddError(FString::Printf(TEXT("the cities bake otherwise than %s: wrote %s, to review and rename over it if it is right"), *GoldenPath, *ActualPath));
		return false;
	}
	IFileManager::Get().Delete(*ActualPath, false, false, true);
	return true;
}

#endif
