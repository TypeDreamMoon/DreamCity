// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRemakeCommandlet.h"

#if WITH_EDITOR

#include "DreamCityActor.h"
#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityLevelSplines.h"
#include "EditorWorldUtils.h"
#include "DreamCityLog.h"
#include "DreamCityLot.h"
#include "DreamCityProject.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "Hash/xxhash.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityRemakePrivate
{
	/** What a build and its bake came to, as fingerprints: the same city made another way must say the same. */
	struct FPrints
	{
		uint64 Ways = 0;
		uint64 Surfaces = 0;
		uint64 Lots = 0;
		uint64 Pieces = 0;
		int32 Diagnostics = 0;

		bool operator==(const FPrints& Other) const
		{
			return Ways == Other.Ways && Surfaces == Other.Surfaces && Lots == Other.Lots && Pieces == Other.Pieces && Diagnostics == Other.Diagnostics;
		}

		FString ToString() const
		{
			return FString::Printf(TEXT("ways %016llx, surfaces %016llx, lots %016llx, pieces %016llx, %d diagnostics"), Ways, Surfaces, Lots, Pieces, Diagnostics);
		}
	};

	/** Each square's surfaces of each kind, as the preview draws them: a fingerprint in the order they are drawn, and one of
	 *  their triangles in any order -- the same where only the order moved. */
	using FSquarePrints = TMap<TPair<FIntPoint, uint8>, TPair<uint64, uint64>>;

	FSquarePrints SquarePrintsOf(const UDreamCityData& Data, const double CellSize)
	{
		FSquarePrints Out;
		for (const FDreamCityCell& Cell : Data.SplitIntoCells(CellSize))
		{
			for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
			{
				TPair<uint64, uint64>& Prints = Out.FindOrAdd({ Cell.Cell, static_cast<uint8>(Surface.Kind) });
				Prints.Key ^= DreamCity::SurfacesFingerprint(TConstArrayView<FDreamCitySurfaceMesh>(&Surface, 1)) * 0x9E3779B97F4A7C15ull;
				for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
				{
					float Corners[15];
					for (int32 Corner = 0; Corner < 3; ++Corner)
					{
						const int32 Vertex = Surface.Indices[Index + Corner];
						const FVector3f& P = Surface.Positions[Vertex];
						const FVector2f UV = Surface.UVs.IsValidIndex(Vertex) ? Surface.UVs[Vertex] : FVector2f::ZeroVector;
						Corners[Corner * 5 + 0] = P.X;
						Corners[Corner * 5 + 1] = P.Y;
						Corners[Corner * 5 + 2] = P.Z;
						Corners[Corner * 5 + 3] = UV.X;
						Corners[Corner * 5 + 4] = UV.Y;
					}
					Prints.Value += FXxHash64::HashBuffer(Corners, sizeof(Corners)).Hash;
				}
			}
		}
		return Out;
	}

	/** Of the squares' surfaces of each kind, how many changed what they hold, and how many only the order it is drawn in. */
	void SayChangedSquares(const FSquarePrints& Before, const FSquarePrints& After, const TCHAR* What)
	{
		TMap<uint8, TPair<int32, int32>> ByKind;
		for (const TPair<TPair<FIntPoint, uint8>, TPair<uint64, uint64>>& Each : After)
		{
			const TPair<uint64, uint64>* Was = Before.Find(Each.Key);
			TPair<int32, int32>& Count = ByKind.FindOrAdd(Each.Key.Value);
			if (!Was || Was->Value != Each.Value.Value)
			{
				++Count.Key;
			}
			else if (Was->Key != Each.Value.Key)
			{
				++Count.Value;
			}
		}
		FString Line;
		for (const TPair<uint8, TPair<int32, int32>>& Kind : ByKind)
		{
			if (Kind.Value.Key + Kind.Value.Value > 0)
			{
				Line += FString::Printf(TEXT(" %s %d/%d"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(Kind.Key), Kind.Value.Key, Kind.Value.Value);
			}
		}
		UE_LOG(LogDreamCity, Display, TEXT("Remake %s: squares changed (what they hold / only its order):%s"), What, *Line);
	}

	FPrints PrintsOf(const FDreamCityBuiltCity& Built, const UDreamCityData& Data)
	{
		FPrints Out;
		FXxHash64Builder Ways;
		for (const FDreamCityConnection& Connection : Built.Layout.Connections)
		{
			const double Values[] = { Connection.Along, Connection.To.X, Connection.To.Y, Connection.To.Z, Connection.StreetLine.X, Connection.StreetLine.Y, Connection.StreetLine.Z,
				Connection.bConnected ? 1.0 : 0.0, Connection.bRight ? 1.0 : 0.0 };
			const uint64 Ids[] = { Connection.Id.Value, static_cast<uint64>(Connection.Id.Kind), Connection.Road.Value, static_cast<uint64>(Connection.Road.Kind) };
			Ways.Update(Ids, sizeof(Ids));
			Ways.Update(Values, sizeof(Values));
		}
		Out.Ways = Ways.Finalize().Hash;
		Out.Surfaces = DreamCity::SurfacesFingerprint(Data.Surfaces);
		// The lots as cut -- identity, outline, base, grammar -- and every piece where it stands, the lots' and the streets'.
		FXxHash64Builder Lots;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			const uint64 Id[] = { Lot.Id.Value, static_cast<uint64>(Lot.Id.Kind), static_cast<uint64>(Lot.Polygon.Num()) };
			Lots.Update(Id, sizeof(Id));
			Lots.Update(Lot.Polygon.GetData(), Lot.Polygon.Num() * sizeof(FVector2D));
			Lots.Update(&Lot.BaseZ, sizeof(Lot.BaseZ));
			const FString Grammar = Lot.Grammar.ToString();
			Lots.Update(*Grammar, Grammar.Len() * sizeof(TCHAR));
		}
		Out.Lots = Lots.Finalize().Hash;
		FXxHash64Builder Pieces;
		for (const TArray<FDreamCityInstanceGroup>* Groups : { &Data.Instances, &Data.StreetPieces })
		{
			for (const FDreamCityInstanceGroup& Group : *Groups)
			{
				Pieces.Update(*Group.Mesh, Group.Mesh.Len() * sizeof(TCHAR));
				for (const FTransform& Transform : Group.Transforms)
				{
					const FVector L = Transform.GetLocation();
					const FQuat Q = Transform.GetRotation();
					const FVector S = Transform.GetScale3D();
					const double Values[] = { L.X, L.Y, L.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z };
					Pieces.Update(Values, sizeof(Values));
				}
			}
		}
		Out.Pieces = Pieces.Finalize().Hash;
		Out.Diagnostics = Built.Diagnostics.Num();
		return Out;
	}
}
#endif

UDreamCityRemakeCommandlet::UDreamCityRemakeCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityRemakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace DreamCityRemakePrivate;
	FString Source;
	if (!FParse::Value(*Params, TEXT("City="), Source))
	{
		UE_LOG(LogDreamCity, Error, TEXT("-City= names the city to make again"));
		return 1;
	}
	FString ClassName = TEXT("Collector");
	FParse::Value(*Params, TEXT("Class="), ClassName);
	double Nudge = 300.0;
	FParse::Value(*Params, TEXT("Nudge="), Nudge);
	int32 Rounds = 1;
	FParse::Value(*Params, TEXT("Rounds="), Rounds);
	// -Check: each round made again from nothing too, with caches of its own, and the two compared.
	const bool bCheck = FParse::Param(*Params, TEXT("Check"));

	const FString File = DreamCity::Project::ResolveCity(Source);
	double Started = FPlatformTime::Seconds();
	// -Map=<path>: the city's splines read from that map, as a city drawn there is compiled.
	FString MapPath;
	TUniquePtr<FScopedEditorWorld> Map;
	TUniquePtr<FDreamCityLevelSplines> Splines;
	FDreamCityProjectSources Sources;
	if (FParse::Value(*Params, TEXT("Map="), MapPath))
	{
		UWorld::InitializationValues Values;
		Values.RequiresHitProxies(false).ShouldSimulatePhysics(false).EnableTraceCollision(false).CreateNavigation(false).CreateAISystem(false).AllowAudioPlayback(false).CreatePhysicsScene(false);
		Map = MakeUnique<FScopedEditorWorld>(MapPath, Values);
		if (!Map->GetWorld())
		{
			UE_LOG(LogDreamCity, Error, TEXT("Could not load %s"), *MapPath);
			return 1;
		}
		Splines = MakeUnique<FDreamCityLevelSplines>(*Map->GetWorld());
		Sources.Splines = Splines.Get();
	}
	FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	UE_LOG(LogDreamCity, Display, TEXT("Remake: compiled %s in %.2f s"), *File, FPlatformTime::Seconds() - Started);
	if (City.HasErrors())
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s does not compile"), *File);
		return 1;
	}

	// The road moved: of the class, the one with the most points, its middle point.
	int32 Road = INDEX_NONE;
	for (int32 Index = 0; Index < City.Definition.Roads.Num(); ++Index)
	{
		const FDreamCityRoad& Each = City.Definition.Roads[Index];
		if (Each.Class.ToString() == ClassName && Each.Points.Num() >= 3 && (Road == INDEX_NONE || Each.Points.Num() > City.Definition.Roads[Road].Points.Num()))
		{
			Road = Index;
		}
	}

	FDreamCityBuildCache Cache;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	// The city drawn as the editor previews it, in a world of its own: each round draws again what changed.
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
	Actor->City = Data.Get();
	int32 Differs = 0;
	// -Squares: which squares' surfaces each round changed, and whether in what they hold or only in order.
	const bool bSquares = FParse::Param(*Params, TEXT("Squares"));
	FSquarePrints LastSquares;
	const auto Round = [&City, &Cache, &Data, bCheck, &Differs, Actor, bSquares, &LastSquares](const TCHAR* What)
	{
		const double Began = FPlatformTime::Seconds();
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Cache);
		const double Baking = FPlatformTime::Seconds();
		DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); }, nullptr, &Cache);
		const double Ended = FPlatformTime::Seconds();
		Actor->Redraw();
		const double Drawn = FPlatformTime::Seconds();
		const FDreamCityPreviewDraw& Draw = Actor->GetLastDraw();
		UE_LOG(LogDreamCity, Display, TEXT("Remake %s: %.2f s -- built %.2f s (laid out %.2f, buildings %.2f, streets %.2f), baked %.2f s, drawn %.2f s (%d of %d squares' surfaces, %d pieces added, %d removed); %d lots"),
			What, Drawn - Began, Baking - Began, Built.LayoutSeconds, Built.BuildingsSeconds, Built.StreetsSeconds, Ended - Baking, Drawn - Ended, Draw.Surfaces, Draw.Squares, Draw.Added, Draw.Removed,
			Built.Layout.Lots.Num());
		const FPrints Made = PrintsOf(Built, *Data);
		if (bSquares)
		{
			FSquarePrints Squares = SquarePrintsOf(*Data, FMath::Max(Actor->PreviewCellSize, 1000.0));
			SayChangedSquares(LastSquares, Squares, What);
			LastSquares = MoveTemp(Squares);
		}
		UE_LOG(LogDreamCity, Display, TEXT("Remake %s: %s"), What, *Made.ToString());
		if (bCheck)
		{
			FDreamCityBuildCache Fresh;
			const TStrongObjectPtr<UDreamCityData> FreshData(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
			const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Fresh);
			DreamCity::Project::Bake(City, Again, *FreshData, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); }, nullptr, &Fresh);
			const FPrints FromNothing = PrintsOf(Again, *FreshData);
			if (FromNothing == Made)
			{
				UE_LOG(LogDreamCity, Display, TEXT("Remake %s: the same as from nothing"), What);
			}
			else
			{
				++Differs;
				UE_LOG(LogDreamCity, Error, TEXT("Remake %s differs from nothing: %s"), What, *FromNothing.ToString());
			}
		}
	};
	// -DumpLots=<file>: every lot of the city built from nothing, a line each -- identity, block, middle, corners -- to compare.
	FString DumpLots;
	if (FParse::Value(*Params, TEXT("DumpLots="), DumpLots))
	{
		FDreamCityBuildCache None;
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &None);
		TArray<FString> Lines;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Middle += Corner / FMath::Max(Lot.Polygon.Num(), 1);
			}
			Lines.Add(FString::Printf(TEXT("%016llx face %016llx at %.0f %.0f corners %d area %.0f"), Lot.Id.Value, Lot.Face.Value, Middle.X / 100.0, Middle.Y / 100.0, Lot.Polygon.Num(),
				FMath::Abs(Lot.Values.FindRef(DreamCity::LotValues::Area)) / 10000.0));
		}
		FFileHelper::SaveStringArrayToFile(Lines, *DumpLots);
		UE_LOG(LogDreamCity, Display, TEXT("Remake: %d lots written to %s"), Lines.Num(), *DumpLots);
		return 0;
	}
	Round(TEXT("from nothing"));
	Round(TEXT("unchanged"));
	if (Road == INDEX_NONE)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("No road of class %s with three points or more to move"), *ClassName);
		return Differs > 0 ? 1 : 0;
	}
	FVector& Point = City.Definition.Roads[Road].Points[City.Definition.Roads[Road].Points.Num() / 2];
	UE_LOG(LogDreamCity, Display, TEXT("Remake: moving a point of road %d (%s, %d points) at %s by %.0f cm"), Road, *ClassName, City.Definition.Roads[Road].Points.Num(), *Point.ToString(), Nudge);
	for (int32 Each = 0; Each < Rounds; ++Each)
	{
		Point.X += Nudge;
		Round(TEXT("a road moved"));
		Point.X -= Nudge;
		Round(TEXT("moved back"));
	}
	return Differs > 0 ? 1 : 0;
#else
	// The editor's and the compiler's to do: nothing in a game.
	return 1;
#endif
}
