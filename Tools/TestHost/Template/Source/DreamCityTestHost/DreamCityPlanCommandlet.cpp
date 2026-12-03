// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlanCommandlet.h"

#if WITH_EDITOR

#include "DreamCityActor.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "EditorWorldUtils.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Hash/xxhash.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "StaticMeshAttributes.h"

namespace DreamCityPlanPrivate
{
	/**
	 * -Layout=<file.json> -City=<package> [-Map=<map>] [-Asset=<asset>]: the city compiled and built as a verify builds it --
	 * with the map's splines and plots, its city actor's overrides, else those beside its asset -- in memory, and its roads,
	 * blocks and lots written as JSON, metres: each road's identity, parent, class, layer, which fill pass laid it (-1 for
	 * none) or the name it is drawn under, and its centreline; each block's identity, district and outline; each lot's
	 * identity, block, district and outline; the lots' identities hashed as a verify's report does (lotIds); and every
	 * DCT5209 with the roads it names. It reads the map and saves nothing.
	 */
	int32 WriteLayout(const FString& Params, const FString& LayoutPath)
	{
		FString CityText;
		FString MapPath;
		FString AssetPath;
		FParse::Value(*Params, TEXT("City="), CityText);
		FParse::Value(*Params, TEXT("Map="), MapPath);
		FParse::Value(*Params, TEXT("Asset="), AssetPath);
		if (CityText.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("Layout: name the city with -City="));
			return 1;
		}
		if (AssetPath.IsEmpty() && MapPath.EndsWith(TEXT("_Map")))
		{
			AssetPath = MapPath.LeftChop(4);
		}
		TUniquePtr<FScopedEditorWorld> Opened;
		if (!MapPath.IsEmpty())
		{
			UWorld::InitializationValues Values;
			Values.RequiresHitProxies(false);
			Values.ShouldSimulatePhysics(false);
			Values.EnableTraceCollision(true);
			Values.CreateNavigation(false);
			Values.CreateAISystem(false);
			Values.AllowAudioPlayback(false);
			Values.CreatePhysicsScene(true);
			Opened = MakeUnique<FScopedEditorWorld>(MapPath, Values);
			if (!Opened->GetWorld())
			{
				UE_LOG(LogTemp, Error, TEXT("Layout: could not load %s"), *MapPath);
				return 1;
			}
		}
		UWorld* World = Opened ? Opened->GetWorld() : nullptr;
		UDreamCityOverrides* Overrides = nullptr;
		const ADreamCityActor* Placed = nullptr;
		if (World)
		{
			for (TActorIterator<ADreamCityActor> It(World); It && (!Overrides || !Placed); ++It)
			{
				if (It->Source != CityText)
				{
					continue;
				}
				Placed = Placed ? Placed : *It;
				Overrides = Overrides ? Overrides : It->Overrides.Get();
			}
		}
		if (!Overrides && !AssetPath.IsEmpty() && FPackageName::DoesPackageExist(AssetPath + TEXT("_Overrides")))
		{
			Overrides = LoadObject<UDreamCityOverrides>(nullptr, *(AssetPath + TEXT("_Overrides.") + FPackageName::GetShortName(AssetPath) + TEXT("_Overrides")));
		}
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		if (!DreamCity::Project::CompileAndBuild(DreamCity::Project::ResolveCity(CityText), World, Overrides, City, Built, false, nullptr, Placed))
		{
			UE_LOG(LogTemp, Error, TEXT("Layout: %s does not compile"), *CityText);
			return 1;
		}
		const FDreamCityLayout& Layout = Built.Layout;
		const FDreamCityNetwork& Network = Layout.Network;

		// Names: each district's identity, and each road source drawn in the .dct.
		TMap<FDreamCityId, FString> Districts;
		const FDreamCityId CityId = DreamCity::CityId(City.Definition.City);
		for (const FDreamCityDistrictRules& Rules : City.Definition.Districts)
		{
			Districts.Add(DreamCity::DistrictId(CityId, Rules.Name), Rules.Name.ToString());
		}
		TMap<FDreamCityId, FString> Drawn;
		for (const TPair<FGuid, FString>& Name : City.Definition.DrawnNames)
		{
			Drawn.Add(DreamCity::SourceId(Name.Key), Name.Value);
		}
		TMap<FDreamCityId, int32> Passes;
		for (const FDreamCityKeptStreet& Kept : Layout.Filled)
		{
			Passes.Add(Kept.Id, Kept.Pass);
		}
		const auto Metres = [](const double Value) { return FMath::RoundToDouble(Value) / 100.0; };
		const auto Ring = [&Metres](const auto& Points)
		{
			TArray<TSharedPtr<FJsonValue>> Out;
			for (const auto& Point : Points)
			{
				Out.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(Metres(Point.X)), MakeShared<FJsonValueNumber>(Metres(Point.Y)) }));
			}
			return Out;
		};

		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("city"), CityText);
		Root->SetStringField(TEXT("map"), MapPath);
		Root->SetBoolField(TEXT("overrides"), Overrides != nullptr);
		TArray<TSharedPtr<FJsonValue>> Roads;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
			const TSharedRef<FJsonObject> Road = MakeShared<FJsonObject>();
			Road->SetStringField(TEXT("id"), Edge.Id.ToString());
			Road->SetStringField(TEXT("parent"), Parent.Id.ToString());
			Road->SetStringField(TEXT("class"), Parent.Class.ToString());
			Road->SetNumberField(TEXT("kind"), static_cast<int32>(Parent.Kind));
			Road->SetNumberField(TEXT("layer"), Edge.Layer);
			Road->SetNumberField(TEXT("pass"), Passes.Contains(Parent.Id) ? Passes[Parent.Id] : -1);
			const FString* Name = Drawn.Find(Parent.Source);
			Road->SetStringField(TEXT("drawn"), Name ? *Name : FString());
			Road->SetArrayField(TEXT("pts"), Ring(Edge.Points));
			Roads.Add(MakeShared<FJsonValueObject>(Road));
		}
		Root->SetArrayField(TEXT("roads"), Roads);
		TMap<FDreamCityId, FString> BlockDistrict;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (const FString* Name = Districts.Find(Lot.District))
			{
				BlockDistrict.FindOrAdd(Lot.Face, *Name);
			}
		}
		TArray<TSharedPtr<FJsonValue>> Blocks;
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
			Each->SetStringField(TEXT("id"), Block.Id.ToString());
			Each->SetStringField(TEXT("district"), BlockDistrict.Contains(Block.Id) ? BlockDistrict[Block.Id] : FString());
			Each->SetArrayField(TEXT("pts"), Block.Shape.IsEmpty() ? TArray<TSharedPtr<FJsonValue>>() : Ring(Block.Shape[0].Outer.Points));
			Blocks.Add(MakeShared<FJsonValueObject>(Each));
		}
		Root->SetArrayField(TEXT("blocks"), Blocks);
		TArray<TSharedPtr<FJsonValue>> Lots;
		FXxHash64Builder LotIds;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const FString Id = Lot.Id.ToString();
			LotIds.Update(*Id, Id.Len() * sizeof(TCHAR));
			const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
			Each->SetStringField(TEXT("id"), Id);
			Each->SetStringField(TEXT("block"), Lot.Face.ToString());
			const FString* Name = Districts.Find(Lot.District);
			Each->SetStringField(TEXT("district"), Name ? *Name : FString());
			Each->SetArrayField(TEXT("pts"), Ring(Lot.Polygon));
			Lots.Add(MakeShared<FJsonValueObject>(Each));
		}
		Root->SetArrayField(TEXT("lots"), Lots);
		const uint64 LotIdsHash = LotIds.Finalize().Hash;
		Root->SetStringField(TEXT("lotIds"), FString::Printf(TEXT("%016llx"), LotIdsHash));
		TArray<TSharedPtr<FJsonValue>> Overlaps;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code != TEXT("DCT5209"))
			{
				continue;
			}
			const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
			Each->SetStringField(TEXT("message"), Diagnostic.Message);
			TArray<TSharedPtr<FJsonValue>> Ids;
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				Ids.Add(MakeShared<FJsonValueString>(Id.ToString()));
			}
			Each->SetArrayField(TEXT("ids"), Ids);
			Overlaps.Add(MakeShared<FJsonValueObject>(Each));
		}
		Root->SetArrayField(TEXT("dct5209"), Overlaps);
		// The junctions' faces and the roads' carriageways, outlines in metres.
		TArray<TSharedPtr<FJsonValue>> Faces;
		for (int32 Node = 0; Node < Layout.Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const TArray<FVector2D>& Face = Layout.Streets.Junctions[Node].Polygon;
			if (Face.Num() >= 3)
			{
				const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
				Each->SetStringField(TEXT("id"), Network.Nodes[Node].Id.ToString());
				Each->SetArrayField(TEXT("pts"), Ring(Face));
				Faces.Add(MakeShared<FJsonValueObject>(Each));
			}
		}
		Root->SetArrayField(TEXT("faces"), Faces);
		TArray<TSharedPtr<FJsonValue>> Ways;
		for (int32 SubEdge = 0; SubEdge < Layout.Streets.Roads.Num() && SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCityRoadStrip& Strip = Layout.Streets.Roads[SubEdge].Carriageway;
			if (Strip.Left.Num() < 2 || Strip.Right.Num() < 2)
			{
				continue;
			}
			TArray<FVector> Outline = Strip.Left;
			for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
			{
				Outline.Add(Strip.Right[Index]);
			}
			const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
			Each->SetStringField(TEXT("id"), Network.SubEdges[SubEdge].Id.ToString());
			Each->SetArrayField(TEXT("pts"), Ring(Outline));
			Ways.Add(MakeShared<FJsonValueObject>(Each));
		}
		Root->SetArrayField(TEXT("ways"), Ways);
		// Each line's stops: the line, the stop, where it is drawn, the road it stands by -- its name as drawn, its parent's
		// identity and class -- the side of the road its kerb is, its vehicle's front, and the round; and what DCT5706 says.
		{
			const auto PointAlong = [](const TArray<FVector>& Points, const double Along)
			{
				double Travelled = 0.0;
				for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
				{
					const double Span = FVector::Dist(Points[Index], Points[Index + 1]);
					if (Along <= Travelled + Span || Index + 2 == Points.Num())
					{
						return FMath::Lerp(Points[Index], Points[Index + 1], Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((Along - Travelled) / Span, 0.0, 1.0) : 0.0);
					}
					Travelled += Span;
				}
				return Points.IsEmpty() ? FVector::ZeroVector : Points[0];
			};
			const auto Compass = [](const FVector2D& Way)
			{
				return FString(FMath::Abs(Way.X) >= FMath::Abs(Way.Y) ? (Way.X >= 0.0 ? TEXT("east") : TEXT("west")) : (Way.Y >= 0.0 ? TEXT("north") : TEXT("south")));
			};
			const auto Pair = [&Metres](const FVector2D& Point)
			{
				return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(Metres(Point.X)), MakeShared<FJsonValueNumber>(Metres(Point.Y)) });
			};
			TArray<TSharedPtr<FJsonValue>> Lines;
			for (const FDreamCityLine& Line : Layout.Traffic.Lines)
			{
				const FDreamCityLineDefinition* Definition = City.Definition.Routes.FindByPredicate([&Line](const FDreamCityLineDefinition& Each) { return Each.Name == Line.Name; });
				const TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
				Each->SetStringField(TEXT("line"), Line.Name.ToString());
				Each->SetBoolField(TEXT("tram"), Line.bTram);
				double Round = 0.0;
				TArray<TSharedPtr<FJsonValue>> Stops;
				for (int32 S = 0; S < Line.Stops.Num(); ++S)
				{
					const FDreamCityLineStop& Stop = Line.Stops[S];
					const FDreamCityLane& Lane = Layout.Traffic.Lanes[Stop.Lane];
					const int32 SubEdge = Network.FindSubEdge(Lane.SubEdge);
					const FDreamCityParentEdge* Parent = Network.SubEdges.IsValidIndex(SubEdge) && Network.ParentEdges.IsValidIndex(Network.SubEdges[SubEdge].ParentIndex)
						? &Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex] : nullptr;
					const FDreamCityLineStopDefinition* At = Definition ? Definition->Stops.FindByPredicate([&Stop](const FDreamCityLineStopDefinition& Def) { return Def.Name == Stop.Name; }) : nullptr;
					const FVector2D Direction = FVector2D(Stop.Direction).GetSafeNormal();
					const FVector2D Out = City.Definition.bKeepRight ? FVector2D(-Direction.Y, Direction.X) : FVector2D(Direction.Y, -Direction.X);
					const FString* Name = Parent ? Drawn.Find(Parent->Source) : nullptr;
					const double Leg = Line.Legs.IsValidIndex(S) ? Line.Legs[S].Length : 0.0;
					Round += Leg;
					const TSharedRef<FJsonObject> Standing = MakeShared<FJsonObject>();
					Standing->SetStringField(TEXT("stop"), Stop.Name.ToString());
					Standing->SetField(TEXT("drawn"), Pair(At ? At->At : FVector2D::ZeroVector));
					Standing->SetStringField(TEXT("road"), Name ? *Name : FString());
					Standing->SetStringField(TEXT("parent"), Parent ? Parent->Id.ToString() : FString());
					Standing->SetStringField(TEXT("class"), Parent ? Parent->Class.ToString() : FString());
					Standing->SetStringField(TEXT("side"), Compass(Out));
					Standing->SetField(TEXT("front"), Pair(FVector2D(PointAlong(Lane.Points, Stop.Distance))));
					Standing->SetField(TEXT("waiting"), Pair(FVector2D(Stop.Waiting)));
					Standing->SetNumberField(TEXT("legOn"), Metres(Leg));
					Stops.Add(MakeShared<FJsonValueObject>(Standing));
				}
				Each->SetArrayField(TEXT("stops"), Stops);
				Each->SetNumberField(TEXT("round"), Metres(Round));
				Lines.Add(MakeShared<FJsonValueObject>(Each));
			}
			Root->SetArrayField(TEXT("lines"), Lines);
			TArray<TSharedPtr<FJsonValue>> Said;
			for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
			{
				if (Diagnostic.Code == TEXT("DCT5706") || Diagnostic.Code == TEXT("DCT5510") || Diagnostic.Code == TEXT("DCT5511"))
				{
					Said.Add(MakeShared<FJsonValueString>(Diagnostic.Code + TEXT(": ") + Diagnostic.Message));
				}
			}
			Root->SetArrayField(TEXT("linesSaid"), Said);
		}
		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		if (!FFileHelper::SaveStringToFile(Text, *LayoutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogTemp, Error, TEXT("Layout: could not write %s"), *LayoutPath);
			return 1;
		}
		UE_LOG(LogTemp, Display, TEXT("Layout: %s: %d roads, %d blocks, %d lots, lotIds %016llx, %d DCT5209%s -> %s"), *CityText, Network.SubEdges.Num(), Layout.Blocks.Num(),
			Layout.Lots.Num(), LotIdsHash, Overlaps.Num(), Overrides ? TEXT(", with overrides") : TEXT(""), *LayoutPath);
		return 0;
	}

	FLinearColor ColourOf(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Ground:      return FLinearColor(FColor(206, 200, 184));
		case EDreamCitySurfaceKind::Carriageway: return FLinearColor(FColor(72, 72, 78));
		case EDreamCitySurfaceKind::Sidewalk:    return FLinearColor(FColor(178, 176, 170));
		case EDreamCitySurfaceKind::Crossing:    return FLinearColor(FColor(232, 232, 232));
		case EDreamCitySurfaceKind::Median:      return FLinearColor(FColor(122, 140, 104));
		case EDreamCitySurfaceKind::Marking:     return FLinearColor(FColor(240, 240, 236));
		case EDreamCitySurfaceKind::Water:       return FLinearColor(FColor(64, 112, 158));
		case EDreamCitySurfaceKind::Wall:        return FLinearColor(FColor(150, 122, 92));
		case EDreamCitySurfaceKind::Plaza:       return FLinearColor(FColor(218, 192, 150));
		case EDreamCitySurfaceKind::Park:        return FLinearColor(FColor(112, 158, 92));
		case EDreamCitySurfaceKind::Viaduct:     return FLinearColor(FColor(140, 142, 152));
		case EDreamCitySurfaceKind::Trackbed:    return FLinearColor(FColor(112, 96, 82));
		case EDreamCitySurfaceKind::Rail:        return FLinearColor(FColor(92, 92, 92));
		case EDreamCitySurfaceKind::Tunnel:      return FLinearColor(FColor(186, 96, 62));
		case EDreamCitySurfaceKind::BusLane:     return FLinearColor(FColor(120, 70, 62));
		case EDreamCitySurfaceKind::MarkingYellow: return FLinearColor(FColor(226, 176, 48));
		case EDreamCitySurfaceKind::BikeLane:    return FLinearColor(FColor(168, 92, 76));
		case EDreamCitySurfaceKind::ColourPaving: return FLinearColor(FColor(140, 76, 70));
		case EDreamCitySurfaceKind::Tactile:     return FLinearColor(FColor(230, 196, 60));
		case EDreamCitySurfaceKind::Hump:        return FLinearColor(FColor(30, 30, 32));
		default:                                 return FLinearColor(FColor(168, 170, 180));
		}
	}

	/** A top-down picture: the highest thing drawn at each pixel wins. */
	struct FPicture
	{
		int32 Width = 0;
		int32 Height = 0;
		FBox2D Frame;
		double Scale = 1.0;
		double LowZ = 0;
		double HighZ = 1;
		TArray<FLinearColor> Colours;
		TArray<float> Depth;

		FVector2D ToPixel(const FVector3f& Point) const
		{
			return FVector2D((Point.X - Frame.Min.X) * Scale, (Frame.Max.Y - Point.Y) * Scale);
		}

		/** A line drawn over everything, Thick pixels wide. */
		void Line(const FVector& From, const FVector& To, const FLinearColor& Colour, const int32 Thick = 1)
		{
			const FVector2D A = ToPixel(FVector3f(From));
			const FVector2D B = ToPixel(FVector3f(To));
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B)));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const FVector2D P = FMath::Lerp(A, B, double(Step) / Steps);
				for (int32 DY = -(Thick / 2); DY <= Thick / 2; ++DY)
				{
					for (int32 DX = -(Thick / 2); DX <= Thick / 2; ++DX)
					{
						const int32 X = FMath::FloorToInt32(P.X) + DX;
						const int32 Y = FMath::FloorToInt32(P.Y) + DY;
						if (X >= 0 && Y >= 0 && X < Width && Y < Height)
						{
							Colours[Y * Width + X] = Colour;
						}
					}
				}
			}
		}

		void Polyline(TConstArrayView<FVector> Points, const FLinearColor& Colour, const int32 Thick = 1)
		{
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				Line(Points[Index - 1], Points[Index], Colour, Thick);
			}
		}

		void Triangle(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FLinearColor& Base)
		{
			const FVector3f Normal = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
			if (FMath::Abs(Normal.Z) < 0.05f)
			{
				return;
			}
			const FVector3f Up = Normal.Z < 0 ? -Normal : Normal;
			const FVector3f Light = FVector3f(-0.5f, 0.6f, 1.0f).GetSafeNormal();
			const float Shade = 0.55f + 0.45f * FMath::Max(0.0f, FVector3f::DotProduct(Up, Light));
			const FVector2D P0 = ToPixel(A);
			const FVector2D P1 = ToPixel(B);
			const FVector2D P2 = ToPixel(C);
			const int32 X0 = FMath::Max(0, FMath::FloorToInt32(FMath::Min3(P0.X, P1.X, P2.X)));
			const int32 X1 = FMath::Min(Width - 1, FMath::CeilToInt32(FMath::Max3(P0.X, P1.X, P2.X)));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt32(FMath::Min3(P0.Y, P1.Y, P2.Y)));
			const int32 Y1 = FMath::Min(Height - 1, FMath::CeilToInt32(FMath::Max3(P0.Y, P1.Y, P2.Y)));
			const double Area = (P1.X - P0.X) * (P2.Y - P0.Y) - (P2.X - P0.X) * (P1.Y - P0.Y);
			if (FMath::Abs(Area) < 1e-9)
			{
				return;
			}
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					const FVector2D P(X + 0.5, Y + 0.5);
					const double W0 = ((P1.X - P.X) * (P2.Y - P.Y) - (P2.X - P.X) * (P1.Y - P.Y)) / Area;
					const double W1 = ((P2.X - P.X) * (P0.Y - P.Y) - (P0.X - P.X) * (P2.Y - P.Y)) / Area;
					const double W2 = 1.0 - W0 - W1;
					if (W0 < -1e-6 || W1 < -1e-6 || W2 < -1e-6)
					{
						continue;
					}
					const float Z = static_cast<float>(W0 * A.Z + W1 * B.Z + W2 * C.Z);
					const int32 At = Y * Width + X;
					if (Z <= Depth[At])
					{
						continue;
					}
					Depth[At] = Z;
					const float Lift = 0.8f + 0.35f * FMath::Clamp(static_cast<float>((Z - LowZ) / (HighZ - LowZ)), 0.0f, 1.0f);
					Colours[At] = Base * Shade * Lift;
				}
			}
		}
	};
}
#endif

UDreamCityPlanCommandlet::UDreamCityPlanCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityPlanCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace DreamCityPlanPrivate;
	FString DataPath;
	FString OutPath;
	FString BoxText;
	FString OnlyText;
	int32 Size = 2400;
	FString LayoutPath;
	if (FParse::Value(*Params, TEXT("Layout="), LayoutPath))
	{
		return WriteLayout(Params, LayoutPath);
	}
	FParse::Value(*Params, TEXT("Data="), DataPath);
	FParse::Value(*Params, TEXT("Out="), OutPath);
	FParse::Value(*Params, TEXT("Box="), BoxText, /*bShouldStopOnSeparator=*/ false);
	FParse::Value(*Params, TEXT("Size="), Size);
	FParse::Value(*Params, TEXT("Only="), OnlyText, /*bShouldStopOnSeparator=*/ false);
	// The kinds of surface to draw, and Pieces for the buildings; all when none are named.
	TArray<FString> Only;
	OnlyText.ParseIntoArray(Only, TEXT(","));
	const auto Drawn = [&Only](const FString& Kind) { return Only.IsEmpty() || Only.Contains(Kind); };

	// -Meshes=/Game/Some/Folder: every static mesh under it, its bounds and material slots, for writing a kit's slots.
	FString MeshFolder;
	if (FParse::Value(*Params, TEXT("Meshes="), MeshFolder))
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.SearchAllAssets(true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*MeshFolder), Assets, /*bRecursive=*/true);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
		for (const FAssetData& Asset : Assets)
		{
			const UStaticMesh* Mesh = Asset.IsInstanceOf(UStaticMesh::StaticClass()) ? Cast<UStaticMesh>(Asset.GetAsset()) : nullptr;
			if (!Mesh)
			{
				continue;
			}
			const FBox Box = Mesh->GetBoundingBox();
			TArray<FString> Slots;
			for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
			{
				Slots.Add(FString::Printf(TEXT("%s=%s"), *Material.MaterialSlotName.ToString(), Material.MaterialInterface ? *Material.MaterialInterface->GetName() : TEXT("-")));
			}
			UE_LOG(LogTemp, Display, TEXT("Mesh %s min (%.0f, %.0f, %.0f) max (%.0f, %.0f, %.0f) size (%.0f, %.0f, %.0f) slots [%s]"), *Asset.PackageName.ToString(),
				Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z, Box.GetSize().X, Box.GetSize().Y, Box.GetSize().Z, *FString::Join(Slots, TEXT(", ")));
			// -Parts: where each material slot's triangles lie, to find a lamp's lens in a mesh.
			const FMeshDescription* Description = FParse::Param(*Params, TEXT("Parts")) ? Mesh->GetMeshDescription(0) : nullptr;
			if (Description)
			{
				const FStaticMeshConstAttributes Attributes(*Description);
				const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
				const TPolygonGroupAttributesConstRef<FName> Names = Attributes.GetPolygonGroupMaterialSlotNames();
				for (const FPolygonGroupID Group : Description->PolygonGroups().GetElementIDs())
				{
					FBox Part(ForceInit);
					for (const FTriangleID Triangle : Description->GetPolygonGroupTriangles(Group))
					{
						for (const FVertexID Vertex : Description->GetTriangleVertices(Triangle))
						{
							Part += FVector(Positions[Vertex]);
						}
					}
					UE_LOG(LogTemp, Display, TEXT("  Part %s min (%.0f, %.0f, %.0f) max (%.0f, %.0f, %.0f)"), *Names[Group].ToString(),
						Part.Min.X, Part.Min.Y, Part.Min.Z, Part.Max.X, Part.Max.Y, Part.Max.Z);
				}
			}
		}
		return 0;
	}

	if (DataPath.IsEmpty() || OutPath.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityPlan needs -Data=/Game/... and -Out=<file.png>"));
		return 1;
	}
	const FString ObjectPath = DataPath.Contains(TEXT(".")) ? DataPath : DataPath + TEXT(".") + FPackageName::GetShortName(DataPath);
	const UDreamCityData* Data = LoadObject<UDreamCityData>(nullptr, *ObjectPath);
	if (!Data)
	{
		UE_LOG(LogTemp, Error, TEXT("%s is no baked city"), *DataPath);
		return 1;
	}

	// -Pieces=<mesh name part>: where the street profiles placed each piece whose mesh names it; with -Lots, the lots' pieces
	// too, each with its materials, which way it faces and whether it is mirrored.
	FString PieceName;
	if (FParse::Value(*Params, TEXT("Pieces="), PieceName))
	{
		if (FParse::Param(*Params, TEXT("Lots")))
		{
			for (const TArray<FDreamCityInstanceGroup>* Groups : { &Data->StreetPieces, &Data->Instances })
			{
				for (const FDreamCityInstanceGroup& Group : *Groups)
				{
					if (!Group.Mesh.Contains(PieceName))
					{
						continue;
					}
					TArray<FString> Names;
					for (const FString& Material : Group.Materials)
					{
						Names.Add(Material.IsEmpty() ? TEXT("(mesh's own)") : FPackageName::GetShortName(Material));
					}
					int32 Mirrored = 0;
					for (const FTransform& Transform : Group.Transforms)
					{
						Mirrored += Transform.GetDeterminant() < 0.0f ? 1 : 0;
					}
					UE_LOG(LogTemp, Display, TEXT("Pieces %s of the %s, %s: %d, %d mirrored"), *FPackageName::GetShortName(Group.Mesh),
						Groups == &Data->StreetPieces ? TEXT("streets") : TEXT("lots"), *FString::Join(Names, TEXT(",")), Group.Transforms.Num(), Mirrored);
					for (const FTransform& Transform : Group.Transforms)
					{
						UE_LOG(LogTemp, Display, TEXT("Piece %s at %s yaw %.1f scale %s%s, %s"), *FPackageName::GetShortName(Group.Mesh), *Transform.GetLocation().ToString(),
							Transform.Rotator().Yaw, *Transform.GetScale3D().ToString(), Transform.GetDeterminant() < 0.0f ? TEXT(" mirrored") : TEXT(""),
							*FString::Join(Names, TEXT(",")));
					}
				}
			}
			return 0;
		}
		for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
		{
			if (Group.Mesh.Contains(PieceName))
			{
				// With -Parts, where its material slot Light lies from it: how far out in plan, how high.
				FBox Light(ForceInit);
				const UStaticMesh* Mesh = FParse::Param(*Params, TEXT("Parts")) ? LoadObject<UStaticMesh>(nullptr, *(Group.Mesh + TEXT(".") + FPackageName::GetShortName(Group.Mesh))) : nullptr;
				if (const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr)
				{
					const FStaticMeshConstAttributes Attributes(*Description);
					for (const FPolygonGroupID Part : Description->PolygonGroups().GetElementIDs())
					{
						for (const FTriangleID Triangle : Attributes.GetPolygonGroupMaterialSlotNames()[Part] == TEXT("Light") ? Description->GetPolygonGroupTriangles(Part) : TArray<FTriangleID>())
						{
							for (const FVertexID Vertex : Description->GetTriangleVertices(Triangle))
							{
								Light += FVector(Attributes.GetVertexPositions()[Vertex]);
							}
						}
					}
				}
				for (const FTransform& Transform : Group.Transforms)
				{
					const FVector Lens = Light.IsValid ? Transform.TransformPosition(Light.GetCenter()) : FVector::ZeroVector;
					UE_LOG(LogTemp, Display, TEXT("Piece %s at %s light %s out %.1f up %.1f"), *FPackageName::GetShortName(Group.Mesh), *Transform.GetLocation().ToString(), *Lens.ToString(),
						Light.IsValid ? FVector::Dist2D(Lens, Transform.GetLocation()) : 0.0, Light.IsValid ? Lens.Z - Transform.GetLocation().Z : 0.0);
				}
			}
		}
	}

	// -Tris=x,y in metres: every triangle of every surface over that point, its kind and material and its corners in cm.
	FString TrisText;
	FParse::Value(*Params, TEXT("Tris="), TrisText, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> TrisParts;
	if (TrisText.ParseIntoArray(TrisParts, TEXT(",")) == 2)
	{
		const FVector2D At = FVector2D(FCString::Atod(*TrisParts[0]), FCString::Atod(*TrisParts[1])) * 100.0;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
				if (FMath::Abs(Area) < 1e-6)
				{
					continue;
				}
				const double W0 = ((B.X - At.X) * (C.Y - At.Y) - (C.X - At.X) * (B.Y - At.Y)) / Area;
				const double W1 = ((C.X - At.X) * (A.Y - At.Y) - (A.X - At.X) * (C.Y - At.Y)) / Area;
				if (W0 >= 0 && W1 >= 0 && 1.0 - W0 - W1 >= 0)
				{
					UE_LOG(LogTemp, Display, TEXT("Tris: %s %s (%.0f,%.0f,%.1f) (%.0f,%.0f,%.1f) (%.0f,%.0f,%.1f)"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Surface.Kind)),
						*DreamCity::SurfaceMaterialPath(Surface), A.X, A.Y, A.Z, B.X, B.Y, B.Z, C.X, C.Y, C.Z);
				}
			}
		}
	}

	// The groups of the city's pieces, the lots' and then the streets', for -Find and -Near.
	TArray<FDreamCityInstanceGroup> AllGroups = Data->Instances;
	AllGroups.Append(Data->StreetPieces);

	// -Groups: each group of the city's pieces, its mesh, materials and how many.
	if (FParse::Param(*Params, TEXT("Groups")))
	{
		for (const FDreamCityInstanceGroup& Group : Data->Instances)
		{
			UE_LOG(LogTemp, Display, TEXT("Group %s [%s]: %d"), Group.Mesh.IsEmpty() ? TEXT("(box)") : *Group.Mesh, *FString::Join(Group.Materials, TEXT(", ")), Group.Transforms.Num());
		}
	}

	// -Find=<text> [-FindMinZ=<scale>]: where the pieces stand of each group whose mesh or materials hold the text, those at least
	// FindMinZ tall in scale, the first 30.
	FString Find;
	if (FParse::Value(*Params, TEXT("Find="), Find))
	{
		float MinZ = 0.f;
		FParse::Value(*Params, TEXT("FindMinZ="), MinZ);
		int32 Shown = 0;
		for (const FDreamCityInstanceGroup& Group : AllGroups)
		{
			const bool bMatch = Group.Mesh.Contains(Find) || Group.Materials.ContainsByPredicate([&Find](const FString& Material) { return Material.Contains(Find); });
			for (int32 Index = 0; bMatch && Index < Group.Transforms.Num() && Shown < 30; ++Index)
			{
				const FTransform& At = Group.Transforms[Index];
				if (At.GetScale3D().Z >= MinZ)
				{
					++Shown;
					UE_LOG(LogTemp, Display, TEXT("Find %s [%s]: at %s scale %s yaw %.0f"), Group.Mesh.IsEmpty() ? TEXT("(box)") : *Group.Mesh, *FString::Join(Group.Materials, TEXT(", ")),
						*At.GetLocation().ToString(), *At.GetScale3D().ToString(), At.Rotator().Yaw);
				}
			}
		}
	}

	// -Near=<x>,<y>,<r> (metres): each group with pieces within r of the point, how many, and where the nearest stands.
	FString NearAt;
	if (FParse::Value(*Params, TEXT("Near="), NearAt, false))
	{
		TArray<FString> Parts;
		NearAt.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() == 3)
		{
			const FVector2D Point(FCString::Atod(*Parts[0]) * 100.0, FCString::Atod(*Parts[1]) * 100.0);
			const double Reach = FCString::Atod(*Parts[2]) * 100.0;
			for (const FDreamCityInstanceGroup& Group : AllGroups)
			{
				int32 Count = 0;
				double Best = TNumericLimits<double>::Max();
				FTransform Nearest;
				for (const FTransform& At : Group.Transforms)
				{
					const double Distance = FVector2D::Distance(FVector2D(At.GetLocation()), Point);
					if (Distance <= Reach)
					{
						++Count;
						if (Distance < Best)
						{
							Best = Distance;
							Nearest = At;
						}
					}
				}
				if (Count > 0)
				{
					UE_LOG(LogTemp, Display, TEXT("Near %s [%s]: %d, nearest at %s scale %s yaw %.0f"), Group.Mesh.IsEmpty() ? TEXT("(box)") : *Group.Mesh,
						*FString::Join(Group.Materials, TEXT(", ")), Count, *Nearest.GetLocation().ToString(), *Nearest.GetScale3D().ToString(), Nearest.Rotator().Yaw);
				}
			}
		}
	}

	// -Surfaces: each surface of the city, its kind, material, triangles and bounds.
	if (FParse::Param(*Params, TEXT("Surfaces")))
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			FBox Bounds(ForceInit);
			for (const FVector3f& Position : Surface.Positions)
			{
				Bounds += FVector(Position);
			}
			UE_LOG(LogTemp, Display, TEXT("Surface %s %s: %d triangles, %s"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)),
				*DreamCity::SurfaceMaterialPath(Surface), Surface.Indices.Num() / 3, *Bounds.ToString());
			// A cable's rings, every few: where its wires run.
			if (Surface.Kind == EDreamCitySurfaceKind::Cable)
			{
				const int32 Ring = DreamCity::WireSides + 1;
				for (int32 First = 0; First + Ring <= Surface.Positions.Num() && First < Ring * 40; First += Ring * 4)
				{
					FVector Middle = FVector::ZeroVector;
					for (int32 Corner = 0; Corner < DreamCity::WireSides; ++Corner)
					{
						Middle += FVector(Surface.Positions[First + Corner]) / DreamCity::WireSides;
					}
					UE_LOG(LogTemp, Display, TEXT("Cable ring %d at %s"), First / Ring, *Middle.ToString());
				}
			}
		}
	}

	// -EnvOut=<file.png>: the city's environment, a pixel a cell, north up: red how built, green how far from what is built
	// (0 to 100 m), blue the city's edge (dark inside, light outside, mid-grey on it), and its ground darkened where it has none.
	FString EnvOut;
	if (FParse::Value(*Params, TEXT("EnvOut="), EnvOut) && Data->Environment.IsSet())
	{
		const FDreamCityEnvironment& Environment = Data->Environment;
		TArray<FColor> EnvPixels;
		EnvPixels.SetNumUninitialized(Environment.Columns * Environment.Rows);
		for (int32 Row = 0; Row < Environment.Rows; ++Row)
		{
			for (int32 Column = 0; Column < Environment.Columns; ++Column)
			{
				const int32 Index = Row * Environment.Columns + Column;
				const double ToBuilt = Environment.ToBuilt[Index] * 10.0;
				const double ToEdge = Environment.ToEdge[Index] * 10.0;
				FColor Color(Environment.Occupancy[Index], uint8(FMath::Clamp(ToBuilt / 10000.0, 0.0, 1.0) * 255.0),
					uint8(FMath::Clamp(0.5 + ToEdge / 20000.0, 0.0, 1.0) * 255.0), 255);
				if (!Environment.Ground[Index])
				{
					Color = FColor(Color.R / 2, Color.G / 2, Color.B / 2, 255);
				}
				EnvPixels[(Environment.Rows - 1 - Row) * Environment.Columns + Column] = Color;
			}
		}
		TArray64<uint8> EnvPng;
		FImageUtils::PNGCompressImageArray(Environment.Columns, Environment.Rows, EnvPixels, EnvPng);
		FFileHelper::SaveArrayToFile(EnvPng, *EnvOut);
		UE_LOG(LogTemp, Display, TEXT("Environment: %d by %d cells of %.0f cm from (%.0f, %.0f), into %s"), Environment.Columns, Environment.Rows, Environment.Cell,
			Environment.Origin.X, Environment.Origin.Y, *EnvOut);
	}

	// -Junctions=x,y in metres with -City=<city>: compiles the city again and prints each node within 40 m of there -- its
	// face, tapers and cuts, and where each road meeting it begins.
	FString JunctionsText;
	FString CityText;
	FParse::Value(*Params, TEXT("Junctions="), JunctionsText, /*bShouldStopOnSeparator=*/ false);
	FParse::Value(*Params, TEXT("City="), CityText);
	TArray<FString> JunctionParts;
	if (JunctionsText.ParseIntoArray(JunctionParts, TEXT(",")) == 2 && !CityText.IsEmpty())
	{
		const FVector2D At = FVector2D(FCString::Atod(*JunctionParts[0]), FCString::Atod(*JunctionParts[1])) * 100.0;
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		if (!DreamCity::Project::CompileAndBuild(DreamCity::Project::ResolveCity(CityText), nullptr, nullptr, City, Built))
		{
			UE_LOG(LogTemp, Error, TEXT("Junctions: %s does not compile"), *CityText);
			return 1;
		}
		const FDreamCityNetwork& Network = Built.Layout.Network;
		const FDreamCityStreets& Streets = Built.Layout.Streets;
		const auto Ring = [](TConstArrayView<FVector2D> Points)
		{
			FString Text;
			for (const FVector2D& Point : Points)
			{
				Text += FString::Printf(TEXT(" (%.0f,%.0f)"), Point.X, Point.Y);
			}
			return Text;
		};
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityNode& Each = Network.Nodes[Node];
			if (FVector2D::Distance(FVector2D(Each.Position), At) > 4000.0)
			{
				continue;
			}
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			UE_LOG(LogTemp, Display, TEXT("Junctions: node %d at (%.0f, %.0f, %.0f) layer %d, %d links%s, tilt (%.4f, %.4f), face%s"), Node, Each.Position.X, Each.Position.Y,
				Each.Position.Z, Each.Layer, Each.Links.Num(), Junction.bMerge ? TEXT(", a merge") : TEXT(""), Junction.Tilt.X, Junction.Tilt.Y, *Ring(Junction.Polygon));
			for (int32 Taper = 0; Taper < Junction.Tapers.Num(); ++Taper)
			{
				UE_LOG(LogTemp, Display, TEXT("Junctions:   taper%s"), *Ring(Junction.Tapers[Taper]));
			}
			for (int32 CutIndex = 0; CutIndex < Junction.Cuts.Num(); ++CutIndex)
			{
				const FDreamCityJunctionCut& Cut = Junction.Cuts[CutIndex];
				UE_LOG(LogTemp, Display, TEXT("Junctions:   cut %d at %.0f (needed %.0f%s), left (%.0f,%.0f) right (%.0f,%.0f), street left (%.0f,%.0f) right (%.0f,%.0f)"), CutIndex, Cut.Setback, Cut.Needed,
					Cut.bClamped ? TEXT(", clamped") : TEXT(""), Cut.Left.X, Cut.Left.Y, Cut.Right.X, Cut.Right.Y, Cut.StreetLeft.X, Cut.StreetLeft.Y, Cut.StreetRight.X, Cut.StreetRight.Y);
			}
			for (int32 Corner = 0; Corner < Junction.Kerbs.Num(); ++Corner)
			{
				UE_LOG(LogTemp, Display, TEXT("Junctions:   kerb %d%s"), Corner, *Ring(Junction.Kerbs[Corner]));
				if (Junction.StreetLines.IsValidIndex(Corner))
				{
					UE_LOG(LogTemp, Display, TEXT("Junctions:   street line %d%s"), Corner, *Ring(Junction.StreetLines[Corner]));
				}
			}
			for (const FDreamCityNodeLink& Link : Each.Links)
			{
				if (!Network.SubEdges.IsValidIndex(Link.SubEdge) || !Streets.Roads.IsValidIndex(Link.SubEdge))
				{
					continue;
				}
				const FDreamCitySubEdge& Sub = Network.SubEdges[Link.SubEdge];
				const FDreamCityRoadStrip& Strip = Streets.Roads[Link.SubEdge].Carriageway;
				if (Strip.IsEmpty())
				{
					UE_LOG(LogTemp, Display, TEXT("Junctions:   road %d %s layer %d %s: no carriageway"), Link.SubEdge, *Sub.Class.ToString(), Sub.Layer, Link.bLeaves ? TEXT("leaves") : TEXT("arrives"));
					continue;
				}
				const int32 End = Link.bLeaves ? 0 : Strip.Left.Num() - 1;
				const FVector& L = Strip.Left[End];
				const FVector& R = Strip.Right[FMath::Min(End, Strip.Right.Num() - 1)];
				UE_LOG(LogTemp, Display, TEXT("Junctions:   road %d %s layer %d %s, begins left (%.0f,%.0f,%.0f) right (%.0f,%.0f,%.0f), %d rows"), Link.SubEdge, *Sub.Class.ToString(), Sub.Layer,
					Link.bLeaves ? TEXT("leaves") : TEXT("arrives"), L.X, L.Y, L.Z, R.X, R.Y, R.Z, Strip.Left.Num());
				TArray<FVector2D> FromNode;
				double Length = 0;
				for (int32 Point = 0; Point < Sub.Points.Num(); ++Point)
				{
					FromNode.Add(FVector2D(Sub.Points[Link.bLeaves ? Point : Sub.Points.Num() - 1 - Point]));
					Length += Point > 0 ? FVector2D::Distance(FromNode[Point - 1], FromNode[Point]) : 0.0;
				}
				UE_LOG(LogTemp, Display, TEXT("Junctions:     %.0f long from node %d to node %d, from the node:%s"), Length, Sub.StartNode, Sub.EndNode, *Ring(FromNode));
			}
		}
	}

	// -Overlaps with -City=<city>: compiles the city again and prints each road whose junctions overlap on it (DCT5201) --
	// how long it is and how much they ask, and at each end where the node is and the classes of the roads meeting there.
	if (FParse::Param(*Params, TEXT("Overlaps")) && !CityText.IsEmpty())
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		if (!DreamCity::Project::CompileAndBuild(DreamCity::Project::ResolveCity(CityText), nullptr, nullptr, City, Built))
		{
			UE_LOG(LogTemp, Error, TEXT("Overlaps: %s does not compile"), *CityText);
			return 1;
		}
		const FDreamCityNetwork& Network = Built.Layout.Network;
		const FDreamCityStreets& Streets = Built.Layout.Streets;
		const auto Classes = [&Network](const int32 Node)
		{
			FString Text;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				Text += FString::Printf(TEXT(" %s"), *Network.SubEdges[Link.SubEdge].Class.ToString());
			}
			return Text;
		};
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num() && SubEdge < Streets.Overlaps.Num(); ++SubEdge)
		{
			if (Streets.Overlaps[SubEdge] <= 10.0)
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[SubEdge];
			const FVector& Start = Network.Nodes[Sub.StartNode].Position;
			const FVector& End = Network.Nodes[Sub.EndNode].Position;
			UE_LOG(LogTemp, Display, TEXT("Overlaps: road %d %s, %.0f cm over; from (%.1f, %.1f) m [%s ] to (%.1f, %.1f) m [%s ]"), SubEdge, *Sub.Class.ToString(),
				Streets.Overlaps[SubEdge], Start.X / 100.0, Start.Y / 100.0, *Classes(Sub.StartNode), End.X / 100.0, End.Y / 100.0, *Classes(Sub.EndNode));
		}
	}

	// -Lines: every bus and tram line's stops -- the kerb beside where its vehicles' doors stand, the way they face there -- in metres.
	if (FParse::Param(*Params, TEXT("Lines")))
	{
		for (const FDreamCityLine& Line : Data->Traffic.Lines)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				UE_LOG(LogTemp, Display, TEXT("Lines: %s %s stop %s, kerb (%.1f, %.1f, %.2f) m, facing (%.2f, %.2f), lane %d at %.0f cm"), *Line.Name.ToString(),
					Line.bTram ? TEXT("tram") : TEXT("bus"), *Stop.Name.ToString(), Stop.Kerb.X / 100.0, Stop.Kerb.Y / 100.0, Stop.Kerb.Z / 100.0, Stop.Direction.X,
					Stop.Direction.Y, Stop.Lane, Stop.Distance);
			}
		}
	}

	// -Edge=<part of an identity>: where the roads of that parent edge run.
	FString EdgeText;
	if (FParse::Value(*Params, TEXT("Edge="), EdgeText))
	{
		for (const FDreamCitySubEdge& Sub : Data->Network.SubEdges)
		{
			if (Sub.Parent.ToString().Contains(EdgeText))
			{
				FString Points;
				for (const FVector& Point : Sub.Points)
				{
					Points += FString::Printf(TEXT(" (%.0f,%.0f)"), Point.X, Point.Y);
				}
				UE_LOG(LogTemp, Display, TEXT("Edge %s class %s layer %d:%s"), *Sub.Parent.ToString(), *Sub.Class.ToString(), Sub.Layer, *Points);
			}
		}
	}

	// -Probe=x,y in metres: what of the network passes within 15 m of there, its layer and heights.
	FString ProbeText;
	FParse::Value(*Params, TEXT("Probe="), ProbeText, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> ProbeParts;
	if (ProbeText.ParseIntoArray(ProbeParts, TEXT(",")) == 2)
	{
		const FVector2D Probe = FVector2D(FCString::Atod(*ProbeParts[0]), FCString::Atod(*ProbeParts[1])) * 100.0;
		for (const FDreamCitySubEdge& Sub : Data->Network.SubEdges)
		{
			for (int32 Index = 0; Index + 1 < Sub.Points.Num(); ++Index)
			{
				const FVector Closest = FMath::ClosestPointOnSegment(FVector(Probe, 0.0), FVector(FVector2D(Sub.Points[Index]), 0.0), FVector(FVector2D(Sub.Points[Index + 1]), 0.0));
				if (FVector2D::Distance(FVector2D(Closest), Probe) < 1500.0)
				{
					UE_LOG(LogTemp, Display, TEXT("Probe: class %s layer %d, %d points, z %.0f .. %.0f, from (%.0f, %.0f) to (%.0f, %.0f)"), *Sub.Class.ToString(), Sub.Layer,
						Sub.Points.Num(), Sub.Points[0].Z, Sub.Points.Last().Z, Sub.Points[0].X, Sub.Points[0].Y, Sub.Points.Last().X, Sub.Points.Last().Y);
					break;
				}
			}
		}
		{
			float Low = TNumericLimits<float>::Max();
			float High = TNumericLimits<float>::Lowest();
			int32 Count = 0;
			for (const FDreamCityLane& Lane : Data->Traffic.Lanes)
			{
				for (const FVector& Point : Lane.Points)
				{
					if (FVector2D::Distance(FVector2D(Point), Probe) < 1500.0)
					{
						Low = FMath::Min(Low, float(Point.Z));
						High = FMath::Max(High, float(Point.Z));
						++Count;
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("Probe: lanes z %.0f .. %.0f (%d points)"), Low, High, Count);
		}
		// The blocks and lots the point lies in.
		const auto InRing = [](const FVector2D& Point, const TArray<FVector2D>& Ring)
		{
			bool bIn = false;
			for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
			{
				if ((Ring[Index].Y > Point.Y) != (Ring[Last].Y > Point.Y) && Point.X < (Ring[Last].X - Ring[Index].X) * (Point.Y - Ring[Index].Y) / (Ring[Last].Y - Ring[Index].Y) + Ring[Index].X)
				{
					bIn = !bIn;
				}
			}
			return bIn;
		};
		for (int32 Block = 0; Block < Data->Blocks.Num(); ++Block)
		{
			for (const FDreamCityArea& Area : Data->Blocks[Block].Shape)
			{
				if (InRing(Probe, Area.Outer.Points))
				{
					FString Near;
					for (const FVector2D& Corner : Area.Outer.Points)
					{
						Near += FVector2D::Distance(Corner, Probe) < 2000.0 ? FString::Printf(TEXT(" (%.0f,%.0f)"), Corner.X, Corner.Y) : FString();
					}
					UE_LOG(LogTemp, Display, TEXT("Probe: in block %d, %d sides, %d spikes, corners within 20 m:%s"), Block, Data->Blocks[Block].Sides.Num(), Data->Blocks[Block].Spikes.Num(), *Near);
				}
			}
		}
		for (const FDreamCityLot& Lot : Data->Lots)
		{
			if (InRing(Probe, Lot.Polygon))
			{
				FString Corners;
				for (const FVector2D& Corner : Lot.Polygon)
				{
					Corners += FString::Printf(TEXT(" (%.0f,%.0f)"), Corner.X, Corner.Y);
				}
				UE_LOG(LogTemp, Display, TEXT("Probe: in a lot, base %.0f, %s, %d corners:%s"), Lot.BaseZ, Lot.Face.IsValid() ? TEXT("facing a block") : TEXT("in no block"), Lot.Polygon.Num(), *Corners);
			}
		}
		// What covers the very point, and how high there.
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector3f& A = Surface.Positions[Surface.Indices[Index]];
				const FVector3f& B = Surface.Positions[Surface.Indices[Index + 1]];
				const FVector3f& C = Surface.Positions[Surface.Indices[Index + 2]];
				const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
				if (FMath::Abs(Area) < 1e-3)
				{
					continue;
				}
				const double W0 = ((B.X - Probe.X) * (C.Y - Probe.Y) - (C.X - Probe.X) * (B.Y - Probe.Y)) / Area;
				const double W1 = ((C.X - Probe.X) * (A.Y - Probe.Y) - (A.X - Probe.X) * (C.Y - Probe.Y)) / Area;
				const double W2 = 1.0 - W0 - W1;
				if (W0 >= 0 && W1 >= 0 && W2 >= 0)
				{
					UE_LOG(LogTemp, Display, TEXT("Probe: covered by %s at %.1f, triangle (%.0f,%.0f,%.0f) (%.0f,%.0f,%.0f) (%.0f,%.0f,%.0f)"),
						*StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)), W0 * A.Z + W1 * B.Z + W2 * C.Z,
						A.X, A.Y, A.Z, B.X, B.Y, B.Z, C.X, C.Y, C.Z);
				}
			}
		}
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			float Low = TNumericLimits<float>::Max();
			float High = TNumericLimits<float>::Lowest();
			for (const FVector3f& Point : Surface.Positions)
			{
				if (FVector2D::Distance(FVector2D(Point.X, Point.Y), Probe) < 1500.0)
				{
					Low = FMath::Min(Low, Point.Z);
					High = FMath::Max(High, Point.Z);
				}
			}
			if (Low <= High)
			{
				UE_LOG(LogTemp, Display, TEXT("Probe: surface %s z %.0f .. %.0f"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)), Low, High);
			}
		}
	}

	FPicture Picture;
	FBox Bounds(ForceInit);
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (const FVector3f& Point : Surface.Positions)
		{
			Bounds += FVector(Point);
		}
	}
	TArray<FString> Parts;
	if (BoxText.ParseIntoArray(Parts, TEXT(",")) == 4)
	{
		Picture.Frame = FBox2D(FVector2D(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1])) * 100.0, FVector2D(FCString::Atod(*Parts[2]), FCString::Atod(*Parts[3])) * 100.0);
	}
	else
	{
		Picture.Frame = FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
	}
	const FVector2D Extent = Picture.Frame.GetSize();
	Picture.Scale = Size / FMath::Max(Extent.X, Extent.Y);
	Picture.Width = FMath::Max(1, FMath::RoundToInt32(Extent.X * Picture.Scale));
	Picture.Height = FMath::Max(1, FMath::RoundToInt32(Extent.Y * Picture.Scale));
	Picture.LowZ = Bounds.Min.Z;
	Picture.HighZ = FMath::Max(Bounds.Max.Z, Bounds.Min.Z + 1.0);
	Picture.Colours.Init(FLinearColor(FColor(40, 52, 66)), Picture.Width * Picture.Height);
	Picture.Depth.Init(-TNumericLimits<float>::Max(), Picture.Width * Picture.Height);

	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		if (!Drawn(StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind))))
		{
			continue;
		}
		const FLinearColor Base = ColourOf(Surface.Kind);
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			Picture.Triangle(Surface.Positions[Surface.Indices[Index]], Surface.Positions[Surface.Indices[Index + 1]], Surface.Positions[Surface.Indices[Index + 2]], Base);
		}
	}
	// The buildings: each piece the top of its mesh's bounds.
	int32 Pieces = 0;
	for (const FDreamCityInstanceGroup& Group : Drawn(TEXT("Pieces")) ? TConstArrayView<FDreamCityInstanceGroup>(Data->Instances) : TConstArrayView<FDreamCityInstanceGroup>())
	{
		// A kit slot with no mesh of its own is the engine's unit cube made the slot's box.
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Group.Mesh.IsEmpty() ? TEXT("/Engine/BasicShapes/Cube.Cube") : *Group.Mesh);
		if (!Mesh)
		{
			continue;
		}
		const FBox Box = Mesh->GetBoundingBox();
		const FLinearColor Base(FColor(196, 198, 210));
		for (const FTransform& Transform : Group.Transforms)
		{
			const FVector3f C0(Transform.TransformPosition(FVector(Box.Min.X, Box.Min.Y, Box.Max.Z)));
			const FVector3f C1(Transform.TransformPosition(FVector(Box.Max.X, Box.Min.Y, Box.Max.Z)));
			const FVector3f C2(Transform.TransformPosition(FVector(Box.Max.X, Box.Max.Y, Box.Max.Z)));
			const FVector3f C3(Transform.TransformPosition(FVector(Box.Min.X, Box.Max.Y, Box.Max.Z)));
			Picture.Triangle(C0, C1, C2, Base);
			Picture.Triangle(C0, C2, C3, Base);
			++Pieces;
		}
	}

	// -Traffic: the lane graph drawn over it -- lanes, turns back at dead ends, walkways -- and checked: the parts of it that
	// cannot reach the rest, and every dead end.
	// -Seams: where the surfaces fail to meet inside the boundary, looked for every metre -- holes nothing is drawn under, and
	// drops of more than 40 cm nothing stands across -- gathered by the 20 m squares they lie in, the most first.
	if (FParse::Param(*Params, TEXT("Seams")))
	{
		TArray<FVector2D> Ring;
		for (const FDreamCityParentEdge& Parent : Data->Network.ParentEdges)
		{
			if (Parent.Kind == EDreamCityRoadKind::Boundary && Parent.Points.Num() >= 3 && Ring.IsEmpty())
			{
				for (const FVector& Point : Parent.Points)
				{
					Ring.Add(FVector2D(Point));
				}
			}
		}
		const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, Ring, 100.0, 40.0);
		UE_LOG(LogTemp, Display, TEXT("Seams: %d places, %d holes, %d steps"), Seams.Places, Seams.Holes.Num(), Seams.Steps.Num());
		struct FSquare { int32 Holes = 0; int32 Steps = 0; double Drop = 0; FVector At = FVector::ZeroVector; FString Kinds; };
		TMap<FIntPoint, FSquare> Squares;
		const auto SquareOf = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / 2000.0), FMath::FloorToInt32(Point.Y / 2000.0)); };
		for (const FVector2D& Hole : Seams.Holes)
		{
			FSquare& Square = Squares.FindOrAdd(SquareOf(Hole));
			Square.At = Square.Holes + Square.Steps == 0 ? FVector(Hole, 0.0) : Square.At;
			++Square.Holes;
		}
		for (int32 Index = 0; Index < Seams.Steps.Num(); ++Index)
		{
			FSquare& Square = Squares.FindOrAdd(SquareOf(FVector2D(Seams.Steps[Index])));
			if (Square.Holes + Square.Steps == 0)
			{
				Square.At = Seams.Steps[Index];
				Square.Kinds = FString::Printf(TEXT(", %s over %s"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Seams.Higher[Index])),
					*StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Seams.Lower[Index])));
			}
			++Square.Steps;
			Square.Drop = FMath::Max(Square.Drop, Seams.Drops[Index]);
		}
		// With -Box, each step within it, one by one.
		TArray<FString> BoxParts;
		if (BoxText.ParseIntoArray(BoxParts, TEXT(",")) == 4)
		{
			const FBox2D Box(FVector2D(FCString::Atod(*BoxParts[0]), FCString::Atod(*BoxParts[1])) * 100.0, FVector2D(FCString::Atod(*BoxParts[2]), FCString::Atod(*BoxParts[3])) * 100.0);
			for (int32 Index = 0; Index < Seams.Steps.Num(); ++Index)
			{
				if (Box.IsInside(FVector2D(Seams.Steps[Index])))
				{
					UE_LOG(LogTemp, Display, TEXT("Seams: step at (%.2f, %.2f) m, %s at %.0f over %s %.0f cm lower"), Seams.Steps[Index].X / 100.0, Seams.Steps[Index].Y / 100.0,
						*StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Seams.Higher[Index])), Seams.Steps[Index].Z,
						*StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Seams.Lower[Index])), Seams.Drops[Index]);
				}
			}
		}
		TArray<FSquare> Sorted;
		Squares.GenerateValueArray(Sorted);
		Sorted.Sort([](const FSquare& A, const FSquare& B) { return A.Holes + A.Steps > B.Holes + B.Steps; });
		for (int32 Index = 0; Index < Sorted.Num() && Index < 60; ++Index)
		{
			const FSquare& Square = Sorted[Index];
			UE_LOG(LogTemp, Display, TEXT("Seams: at (%.0f, %.0f, %.0f) m: %d holes, %d steps, dropping %.0f cm at most%s"), Square.At.X / 100.0, Square.At.Y / 100.0, Square.At.Z / 100.0,
				Square.Holes, Square.Steps, Square.Drop, *Square.Kinds);
		}
	}
	// -Profile=x0,y0,x1,y1 in metres: every 10 cm along the line, the highest floor over it, its kind and height; and every
	// standing face the line passes within 5 cm of, where and from what height to what.
	FString ProfileText;
	FParse::Value(*Params, TEXT("Profile="), ProfileText, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> ProfileParts;
	if (ProfileText.ParseIntoArray(ProfileParts, TEXT(",")) == 4)
	{
		const FVector2D From = FVector2D(FCString::Atod(*ProfileParts[0]), FCString::Atod(*ProfileParts[1])) * 100.0;
		const FVector2D To = FVector2D(FCString::Atod(*ProfileParts[2]), FCString::Atod(*ProfileParts[3])) * 100.0;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 10.0));
		const auto Skipped = [](const FDreamCitySurfaceMesh& Surface)
		{
			return Surface.Kind == EDreamCitySurfaceKind::Building || Surface.Kind == EDreamCitySurfaceKind::StreetPiece || Surface.Kind == EDreamCitySurfaceKind::Marking
				|| Surface.Kind == EDreamCitySurfaceKind::Lamp;
		};
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector2D At = FMath::Lerp(From, To, double(Step) / Steps);
			double Top = TNumericLimits<double>::Lowest();
			FString Kind = TEXT("nothing");
			for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
			{
				if (Skipped(Surface))
				{
					continue;
				}
				for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
				{
					const FVector A(Surface.Positions[Surface.Indices[Index]]);
					const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
					const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
					if (FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z <= 0.2)
					{
						continue;
					}
					const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
					const double W0 = ((B.X - At.X) * (C.Y - At.Y) - (C.X - At.X) * (B.Y - At.Y)) / Area;
					const double W1 = ((C.X - At.X) * (A.Y - At.Y) - (A.X - At.X) * (C.Y - At.Y)) / Area;
					if (W0 >= 0 && W1 >= 0 && 1.0 - W0 - W1 >= 0)
					{
						const double Z = W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z;
						if (Z > Top)
						{
							Top = Z;
							Kind = StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Surface.Kind));
						}
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("Profile: (%.2f, %.2f) %s %.1f"), At.X / 100.0, At.Y / 100.0, *Kind, Top);
		}
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Skipped(Surface))
			{
				continue;
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				if (FMath::Abs(FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z) >= 0.2)
				{
					continue;
				}
				for (const TPair<FVector, FVector>& Side : { TPair<FVector, FVector>(A, B), TPair<FVector, FVector>(B, C), TPair<FVector, FVector>(C, A) })
				{
					FVector Near;
					FVector Other;
					FMath::SegmentDistToSegmentSafe(FVector(From, 0.0), FVector(To, 0.0), FVector(FVector2D(Side.Key), 0.0), FVector(FVector2D(Side.Value), 0.0), Near, Other);
					if (FVector::Dist(Near, Other) < 5.0 && FVector2D::Distance(FVector2D(Side.Key), FVector2D(Side.Value)) > 1.0)
					{
						UE_LOG(LogTemp, Display, TEXT("Profile: face %s at (%.2f, %.2f) from %.1f to %.1f"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(int64(Surface.Kind)),
							Near.X / 100.0, Near.Y / 100.0, FMath::Min3(A.Z, B.Z, C.Z), FMath::Max3(A.Z, B.Z, C.Z));
						break;
					}
				}
			}
		}
	}

	// -DeadEnds: every node on the ground one road leaves, where it is and what road.
	if (FParse::Param(*Params, TEXT("DeadEnds")))
	{
		const FDreamCityNetwork& Network = Data->Network;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityNode& Each = Network.Nodes[Node];
			if (Each.Layer != 0 || Each.Links.Num() != 1 || !Network.SubEdges.IsValidIndex(Each.Links[0].SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Each.Links[0].SubEdge];
			double Length = 0;
			for (int32 Point = 1; Point < Sub.Points.Num(); ++Point)
			{
				Length += FVector2D::Distance(FVector2D(Sub.Points[Point - 1]), FVector2D(Sub.Points[Point]));
			}
			const bool bLaid = Network.ParentEdges.IsValidIndex(Sub.ParentIndex) && !Network.ParentEdges[Sub.ParentIndex].Source.IsValid();
			UE_LOG(LogTemp, Display, TEXT("DeadEnd: node %d at (%.1f, %.1f) m, %s %s, %.0f m long"), Node, Each.Position.X / 100.0, Each.Position.Y / 100.0, *Sub.Class.ToString(),
				bLaid ? TEXT("laid") : TEXT("drawn"), Length / 100.0);
		}
	}
	if (FParse::Param(*Params, TEXT("Traffic")))
	{
		const FDreamCityTraffic& Traffic = Data->Traffic;
		const FDreamCityNetwork& Network = Data->Network;
		for (const FDreamCityWalkway& Walk : Traffic.Walkways)
		{
			Picture.Polyline(Walk.Points, FLinearColor(FColor(112, 196, 104)));
		}
		for (const FDreamCityLane& Lane : Traffic.Lanes)
		{
			Picture.Polyline(Lane.Points, FLinearColor(FColor(90, 140, 230)), 2);
		}
		for (const FDreamCityMovement& Movement : Traffic.Movements)
		{
			if (Movement.Turn == EDreamCityTurn::UTurn && Traffic.Lanes.IsValidIndex(Movement.From) && Traffic.Lanes.IsValidIndex(Movement.To))
			{
				Picture.Line(Traffic.Lanes[Movement.From].Points.Last(), Traffic.Lanes[Movement.To].Points[0], FLinearColor(FColor(240, 150, 40)), 5);
			}
		}
		const auto ClassOf = [&Network](const FDreamCityId& SubEdge)
		{
			const int32 Found = Network.FindSubEdge(SubEdge);
			return Found != INDEX_NONE ? Network.SubEdges[Found].Class : NAME_None;
		};
		const auto HandDrawn = [&Network](const FDreamCityId& SubEdge)
		{
			const int32 Found = Network.FindSubEdge(SubEdge);
			const int32 Parent = Found != INDEX_NONE ? Network.SubEdges[Found].ParentIndex : INDEX_NONE;
			return Network.ParentEdges.IsValidIndex(Parent) && Network.ParentEdges[Parent].Source.IsValid();
		};
		// Strongly connected parts of the lane graph, the world outside the boundary one more lane, joined both ways to the lanes
		// that come in and go out across it.
		const int32 Outside = Traffic.Lanes.Num();
		TArray<TArray<int32>> Next;
		Next.SetNum(Outside + 1);
		for (const FDreamCityMovement& Movement : Traffic.Movements)
		{
			if (Next.IsValidIndex(Movement.From) && Next.IsValidIndex(Movement.To))
			{
				Next[Movement.From].Add(Movement.To);
			}
		}
		for (int32 Lane = 0; Lane < Traffic.Lanes.Num(); ++Lane)
		{
			if (Traffic.Lanes[Lane].bToBoundary)
			{
				Next[Lane].Add(Outside);
			}
			if (Traffic.Lanes[Lane].bFromBoundary)
			{
				Next[Outside].Add(Lane);
			}
		}
		// Tarjan's, without recursion.
		TArray<int32> Index, Low, Part;
		Index.Init(-1, Outside + 1);
		Low.Init(0, Outside + 1);
		Part.Init(-1, Outside + 1);
		TArray<bool> OnStack;
		OnStack.Init(false, Outside + 1);
		TArray<int32> Stack;
		int32 Counter = 0;
		int32 PartCount = 0;
		for (int32 Root = 0; Root <= Outside; ++Root)
		{
			if (Index[Root] != -1)
			{
				continue;
			}
			TArray<TPair<int32, int32>> Work = { { Root, 0 } };
			while (!Work.IsEmpty())
			{
				TPair<int32, int32>& Top = Work.Last();
				const int32 V = Top.Key;
				if (Top.Value == 0)
				{
					Index[V] = Low[V] = Counter++;
					Stack.Add(V);
					OnStack[V] = true;
				}
				if (Top.Value < Next[V].Num())
				{
					const int32 W = Next[V][Top.Value++];
					if (Index[W] == -1)
					{
						Work.Add({ W, 0 });
					}
					else if (OnStack[W])
					{
						Low[V] = FMath::Min(Low[V], Index[W]);
					}
					continue;
				}
				if (Low[V] == Index[V])
				{
					int32 W;
					do
					{
						W = Stack.Pop();
						OnStack[W] = false;
						Part[W] = PartCount;
					} while (W != V);
					++PartCount;
				}
				Work.Pop();
				if (!Work.IsEmpty())
				{
					Low[Work.Last().Key] = FMath::Min(Low[Work.Last().Key], Low[V]);
				}
			}
		}
		TArray<int32> Sizes;
		Sizes.Init(0, PartCount);
		for (int32 Lane = 0; Lane < Outside; ++Lane)
		{
			++Sizes[Part[Lane]];
		}
		const int32 Main = Part[Outside];
		UE_LOG(LogTemp, Display, TEXT("Traffic: %d lanes, %d movements, %d strongly connected parts; the one reaching the boundary has %d lanes"),
			Traffic.Lanes.Num(), Traffic.Movements.Num(), PartCount, Sizes[Main]);
		// The lanes cut off from it, by part: where, how many, of what class, drawn by hand or laid by a fill.
		TMap<int32, TArray<int32>> Cut;
		for (int32 Lane = 0; Lane < Outside; ++Lane)
		{
			if (Part[Lane] != Main)
			{
				Cut.FindOrAdd(Part[Lane]).Add(Lane);
			}
		}
		for (const TPair<int32, TArray<int32>>& Piece : Cut)
		{
			FBox Box(ForceInit);
			TSet<FName> Classes;
			bool bHand = false;
			for (const int32 Lane : Piece.Value)
			{
				for (const FVector& Point : Traffic.Lanes[Lane].Points)
				{
					Box += Point;
				}
				Classes.Add(ClassOf(Traffic.Lanes[Lane].SubEdge));
				bHand |= HandDrawn(Traffic.Lanes[Lane].SubEdge);
				Picture.Polyline(Traffic.Lanes[Lane].Points, FLinearColor(FColor(230, 40, 200)), 4);
			}
			FString Names;
			for (const FName& Class : Classes)
			{
				Names += Class.ToString() + TEXT(" ");
			}
			UE_LOG(LogTemp, Display, TEXT("Traffic: cut off: %d lanes about (%.0f, %.0f, %.0f) m, %.0f x %.0f m, %s%s"), Piece.Value.Num(), Box.GetCenter().X / 100.0, Box.GetCenter().Y / 100.0,
				Box.GetCenter().Z / 100.0, Box.GetSize().X / 100.0, Box.GetSize().Y / 100.0, *Names, bHand ? TEXT("(drawn by hand)") : TEXT("(laid by a fill)"));
		}
		// Dead ends: where traffic turns back.
		TMap<int32, FName> DeadEnds;
		for (const FDreamCityMovement& Movement : Traffic.Movements)
		{
			if (Movement.Turn == EDreamCityTurn::UTurn && Traffic.Lanes.IsValidIndex(Movement.From))
			{
				DeadEnds.Add(Movement.Node, ClassOf(Traffic.Lanes[Movement.From].SubEdge));
			}
		}
		UE_LOG(LogTemp, Display, TEXT("Traffic: %d dead ends"), DeadEnds.Num());
		for (const TPair<int32, FName>& DeadEnd : DeadEnds)
		{
			const FVector Where = Network.Nodes.IsValidIndex(DeadEnd.Key) ? Network.Nodes[DeadEnd.Key].Position : FVector::ZeroVector;
			UE_LOG(LogTemp, Display, TEXT("Traffic: dead end at (%.0f, %.0f, %.0f) m, %s"), Where.X / 100.0, Where.Y / 100.0, Where.Z / 100.0, *DeadEnd.Value.ToString());
		}
	}

	TArray<FColor> Pixels;
	Pixels.Reserve(Picture.Colours.Num());
	for (const FLinearColor& Colour : Picture.Colours)
	{
		Pixels.Add(Colour.GetClamped().ToFColor(false));
	}
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Picture.Width, Picture.Height, Pixels, Png);
	if (!FFileHelper::SaveArrayToFile(Png, *OutPath))
	{
		UE_LOG(LogTemp, Error, TEXT("could not write %s"), *OutPath);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("Drew %s, %d surfaces and %d pieces, %dx%d px at %.2f px/m, heights %.0f to %.0f cm, into %s"), *DataPath, Data->Surfaces.Num(), Pieces,
		Picture.Width, Picture.Height, Picture.Scale * 100.0, Picture.LowZ, Picture.HighZ, *OutPath);
	return 0;
#else
	// The editor's and the compiler's to do: nothing in a game.
	return 1;
#endif
}
