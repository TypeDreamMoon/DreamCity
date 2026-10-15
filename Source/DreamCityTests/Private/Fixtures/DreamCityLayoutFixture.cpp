// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityLayoutFixture.h"

#include "Fixtures/DreamCitySvg.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace DreamCityTests
{
	namespace
	{
		/** Goldens hold coordinates to a thousandth of a centimetre and are compared within this, plus a
		 *  millionth of the value for areas. */
		constexpr double GoldenTolerance = 0.05;

		FString Number(const double Value, const int32 Precision)
		{
			return Precision <= 0 ? FString::Printf(TEXT("%.17g"), Value) : FString::Printf(TEXT("%.*f"), Precision, Value);
		}

		FString Points2(TConstArrayView<FVector2D> Points, const int32 Precision)
		{
			TArray<FString> Parts;
			for (const FVector2D& Point : Points)
			{
				Parts.Add(Number(Point.X, Precision) + TEXT(" ") + Number(Point.Y, Precision));
			}
			return FString::Join(Parts, TEXT("; "));
		}

		FString Points3(TConstArrayView<FVector> Points, const int32 Precision)
		{
			TArray<FString> Parts;
			for (const FVector& Point : Points)
			{
				Parts.Add(Number(Point.X, Precision) + TEXT(" ") + Number(Point.Y, Precision) + TEXT(" ") + Number(Point.Z, Precision));
			}
			return FString::Join(Parts, TEXT("; "));
		}

		TArray<TSharedPtr<FJsonValue>> Strings(TConstArrayView<FString> Values)
		{
			TArray<TSharedPtr<FJsonValue>> Out;
			for (const FString& Value : Values)
			{
				Out.Add(MakeShared<FJsonValueString>(Value));
			}
			return Out;
		}

		TArray<TSharedPtr<FJsonValue>> Ids(TConstArrayView<FDreamCityId> Values)
		{
			TArray<FString> Texts;
			for (const FDreamCityId& Value : Values)
			{
				Texts.Add(Value.ToString());
			}
			return Strings(Texts);
		}

		const TCHAR* NodeKindName(const EDreamCityNodeKind Kind)
		{
			switch (Kind)
			{
			case EDreamCityNodeKind::End: return TEXT("end");
			case EDreamCityNodeKind::Crossing: return TEXT("crossing");
			case EDreamCityNodeKind::Junction: return TEXT("junction");
			case EDreamCityNodeKind::SelfCrossing: return TEXT("self");
			}
			return TEXT("?");
		}

		const TCHAR* CategoryName(const EDreamCityEdgeCategory Category)
		{
			switch (Category)
			{
			case EDreamCityEdgeCategory::Side: return TEXT("side");
			case EDreamCityEdgeCategory::Front: return TEXT("front");
			case EDreamCityEdgeCategory::Back: return TEXT("back");
			case EDreamCityEdgeCategory::Party: return TEXT("party");
			}
			return TEXT("?");
		}

		FIdDiff Diff(TArray<FDreamCityId> Before, TArray<FDreamCityId> After)
		{
			Before.Sort();
			After.Sort();
			FIdDiff Result;
			int32 I = 0;
			int32 J = 0;
			while (I < Before.Num() || J < After.Num())
			{
				if (J >= After.Num() || (I < Before.Num() && Before[I] < After[J]))
				{
					Result.Removed.Add(Before[I++]);
				}
				else if (I >= Before.Num() || After[J] < Before[I])
				{
					Result.Added.Add(After[J++]);
				}
				else
				{
					Result.Kept.Add(Before[I]);
					++I;
					++J;
				}
			}
			return Result;
		}

		bool IsNumberToken(const FString& Token)
		{
			bool bDigit = false;
			for (const TCHAR Character : Token)
			{
				if (FChar::IsDigit(Character))
				{
					bDigit = true;
				}
				else if (Character != TEXT('-') && Character != TEXT('+') && Character != TEXT('.') && Character != TEXT('e') && Character != TEXT('E'))
				{
					return false;
				}
			}
			return bDigit;
		}

		/** Equal strings, or strings whose numeric tokens agree within the tolerance and whose others agree. */
		bool SameText(const FString& Expected, const FString& Actual)
		{
			if (Expected == Actual)
			{
				return true;
			}
			TArray<FString> ExpectedTokens;
			TArray<FString> ActualTokens;
			Expected.Replace(TEXT(";"), TEXT(" ")).ParseIntoArrayWS(ExpectedTokens);
			Actual.Replace(TEXT(";"), TEXT(" ")).ParseIntoArrayWS(ActualTokens);
			if (ExpectedTokens.Num() != ActualTokens.Num())
			{
				return false;
			}
			for (int32 Index = 0; Index < ExpectedTokens.Num(); ++Index)
			{
				const FString& A = ExpectedTokens[Index];
				const FString& B = ActualTokens[Index];
				if (A == B)
				{
					continue;
				}
				if (!IsNumberToken(A) || !IsNumberToken(B))
				{
					return false;
				}
				const double X = FCString::Atod(*A);
				const double Y = FCString::Atod(*B);
				if (FMath::Abs(X - Y) > GoldenTolerance + 1e-6 * FMath::Max(FMath::Abs(X), FMath::Abs(Y)))
				{
					return false;
				}
			}
			return true;
		}

		bool SameJson(const TSharedPtr<FJsonValue>& Expected, const TSharedPtr<FJsonValue>& Actual, const FString& Path, FString& OutDifference)
		{
			if (!Expected.IsValid() || !Actual.IsValid() || Expected->Type != Actual->Type)
			{
				OutDifference = FString::Printf(TEXT("%s: different kinds of value"), *Path);
				return false;
			}
			switch (Expected->Type)
			{
			case EJson::String:
				if (!SameText(Expected->AsString(), Actual->AsString()))
				{
					OutDifference = FString::Printf(TEXT("%s: expected \"%s\", got \"%s\""), *Path, *Expected->AsString().Left(300), *Actual->AsString().Left(300));
					return false;
				}
				return true;
			case EJson::Number:
				if (FMath::Abs(Expected->AsNumber() - Actual->AsNumber()) > GoldenTolerance)
				{
					OutDifference = FString::Printf(TEXT("%s: expected %.6f, got %.6f"), *Path, Expected->AsNumber(), Actual->AsNumber());
					return false;
				}
				return true;
			case EJson::Boolean:
				if (Expected->AsBool() != Actual->AsBool())
				{
					OutDifference = FString::Printf(TEXT("%s: expected %s"), *Path, Expected->AsBool() ? TEXT("true") : TEXT("false"));
					return false;
				}
				return true;
			case EJson::Array:
			{
				const TArray<TSharedPtr<FJsonValue>>& A = Expected->AsArray();
				const TArray<TSharedPtr<FJsonValue>>& B = Actual->AsArray();
				if (A.Num() != B.Num())
				{
					OutDifference = FString::Printf(TEXT("%s: expected %d entries, got %d"), *Path, A.Num(), B.Num());
					return false;
				}
				for (int32 Index = 0; Index < A.Num(); ++Index)
				{
					if (!SameJson(A[Index], B[Index], FString::Printf(TEXT("%s[%d]"), *Path, Index), OutDifference))
					{
						return false;
					}
				}
				return true;
			}
			case EJson::Object:
			{
				const TSharedPtr<FJsonObject> A = Expected->AsObject();
				const TSharedPtr<FJsonObject> B = Actual->AsObject();
				TArray<FString> KeysA;
				TArray<FString> KeysB;
				for (const auto& Pair : A->Values)
				{
					KeysA.Add(FString(*Pair.Key));
				}
				for (const auto& Pair : B->Values)
				{
					KeysB.Add(FString(*Pair.Key));
				}
				KeysA.Sort();
				KeysB.Sort();
				if (KeysA != KeysB)
				{
					OutDifference = FString::Printf(TEXT("%s: expected the fields %s, got %s"), *Path, *FString::Join(KeysA, TEXT(",")), *FString::Join(KeysB, TEXT(",")));
					return false;
				}
				for (const FString& Key : KeysA)
				{
					if (!SameJson(A->TryGetField(Key), B->TryGetField(Key), Path + TEXT(".") + Key, OutDifference))
					{
						return false;
					}
				}
				return true;
			}
			default:
				return true;
			}
		}
	}

	FDreamCityRoad* FindRoad(FDreamCityLayoutInput& Input, const FStringView Name)
	{
		const FGuid Guid = NameGuid(Name);
		return Input.Roads.FindByPredicate([&Guid](const FDreamCityRoad& Road) { return Road.Source == Guid; });
	}

	FDreamCityLotRules TownLotRules()
	{
		FDreamCityLotRules Rules;
		Rules.FrontageMin = 800.0;
		Rules.FrontageMax = 1400.0;
		Rules.FrontageSkew = 1.2;
		Rules.Wide = 0.08;
		Rules.WideFactor = 2.1;
		Rules.MaxDepth = 3000.0;
		Rules.Angle = 2.0;
		Rules.MinArea = 60.0 * 1.0e4;
		return Rules;
	}

	FDreamCityLayoutInput TownInput()
	{
		FDreamCityLayoutInput Input;
		Input.City = TEXT("Town");
		Input.Seed = 7;
		Input.bRecordRecipes = true;
		Input.Lots = TownLotRules();
		Input.Roads = TownRoads();
		return Input;
	}

	FDreamCityLayoutInput MixedInput()
	{
		FDreamCityLayoutInput Input = TownInput();
		Input.City = TEXT("Mixed");
		Input.Lots.bPartyWalls = true;
		Input.Roads.Add(MakeRoad(TEXT("Diagonal"), { FVector2D(-15, 10), FVector2D(315, 190) }, 14.0, 3.0));
		TArray<FVector2D> Curve;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double X = -15.0 + Step * 330.0 / 24.0;
			Curve.Emplace(X, 150.0 + 25.0 * FMath::Sin(X / 40.0));
		}
		Input.Roads.Add(MakeRoad(TEXT("Curve"), Curve, 8.0, 2.0));
		Input.Roads.Add(MakeRoad(TEXT("Lane"), { FVector2D(250, 0), FVector2D(250, 35) }, 6.0, 1.0));
		Input.Roads.Add(MakeRoad(TEXT("Plaza"), { FVector2D(30, 125), FVector2D(60, 125), FVector2D(60, 140), FVector2D(30, 140) }, 6.0, 1.0, /*bClosed=*/true));
		Input.Roads.Add(MakeRoad3D(TEXT("Viaduct"), { FVector(150, -40, 8), FVector(160, 240, 9) }, 14.0, 0.0, 1));
		Input.Roads.Add(MakeBoundary(TEXT("Shore"), { FVector2D(-10, -10), FVector2D(310, -10), FVector2D(310, 210), FVector2D(-10, 210) }));
		return Input;
	}

	FString FIdDiff::Describe() const
	{
		return FString::Printf(TEXT("%d kept, %d removed, %d added"), Kept.Num(), Removed.Num(), Added.Num());
	}

	FSurvival CompareLayouts(const FDreamCityLayout& Before, const FDreamCityLayout& After)
	{
		const auto Collect = [](const auto& Items)
		{
			TArray<FDreamCityId> Out;
			for (const auto& Item : Items)
			{
				Out.Add(Item.Id);
			}
			return Out;
		};
		FSurvival Survival;
		Survival.ParentEdges = Diff(Collect(Before.Network.ParentEdges), Collect(After.Network.ParentEdges));
		Survival.Nodes = Diff(Collect(Before.Network.Nodes), Collect(After.Network.Nodes));
		Survival.SubEdges = Diff(Collect(Before.Network.SubEdges), Collect(After.Network.SubEdges));
		Survival.Blocks = Diff(Collect(Before.Blocks), Collect(After.Blocks));
		Survival.Lots = Diff(Collect(Before.Lots), Collect(After.Lots));
		return Survival;
	}

	TArray<FDreamCityId> LotsOfBlock(const FDreamCityLayout& Layout, const FDreamCityId& Block)
	{
		TArray<FDreamCityId> Out;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Face == Block)
			{
				Out.Add(Lot.Id);
			}
		}
		return Out;
	}

	double ClosestApproachToDecks(const FDreamCityLayout& Layout, const FDreamCityLot& Lot)
	{
		constexpr double Step = 50.0;
		double Closest = TNumericLimits<double>::Max();
		for (const FDreamCitySubEdge& SubEdge : Layout.Network.SubEdges)
		{
			if (SubEdge.Layer <= 0 || SubEdge.Width <= 0)
			{
				continue;
			}
			const double Half = SubEdge.Width * 0.5 + SubEdge.Sidewalk;
			for (int32 Edge = 0; Edge < Lot.Polygon.Num(); ++Edge)
			{
				const FVector2D& A = Lot.Polygon[Edge];
				const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
				const int32 Samples = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / Step));
				for (int32 Sample = 0; Sample <= Samples; ++Sample)
				{
					const FVector2D At = FMath::Lerp(A, B, static_cast<double>(Sample) / Samples);
					for (int32 Point = 0; Point + 1 < SubEdge.Points.Num(); ++Point)
					{
						const FVector From(SubEdge.Points[Point].X, SubEdge.Points[Point].Y, 0.0);
						const FVector To(SubEdge.Points[Point + 1].X, SubEdge.Points[Point + 1].Y, 0.0);
						Closest = FMath::Min(Closest, FMath::PointDistToSegment(FVector(At, 0.0), From, To) - Half);
					}
				}
			}
		}
		return Closest;
	}

	bool OnlyTrailingLotsDiffer(const FDreamCityLayout& Before, const FDreamCityLayout& After, FString& OutWhy)
	{
		const auto Count = [](const FDreamCityLayout& Layout, const FDreamCityLot& Lot)
		{
			int32 Number = 0;
			for (const FDreamCityLot& Other : Layout.Lots)
			{
				Number += Other.Face == Lot.Face && Other.FrontageEdge == Lot.FrontageEdge && Other.bInner == Lot.bInner ? 1 : 0;
			}
			return Number;
		};
		const FIdDiff Lots = CompareLayouts(Before, After).Lots;
		for (const FDreamCityId& Id : Lots.Removed)
		{
			const FDreamCityLot& Lot = Before.Lots[Before.FindLot(Id)];
			const int32 Remaining = Count(After, Lot);
			if (Lot.bInner || After.FindBlock(Lot.Face) == INDEX_NONE || Lot.Ordinal < Remaining)
			{
				OutWhy = FString::Printf(TEXT("%s (ordinal %d of a street that still has %d) disappeared"), *Id.ToString(), Lot.Ordinal, Remaining);
				return false;
			}
		}
		for (const FDreamCityId& Id : Lots.Added)
		{
			const FDreamCityLot& Lot = After.Lots[After.FindLot(Id)];
			const int32 Before_ = Count(Before, Lot);
			if (Lot.bInner || Before.FindBlock(Lot.Face) == INDEX_NONE || Lot.Ordinal < Before_)
			{
				OutWhy = FString::Printf(TEXT("%s (ordinal %d of a street that had %d) appeared"), *Id.ToString(), Lot.Ordinal, Before_);
				return false;
			}
		}
		return true;
	}

	FDreamCityLayout RunLayout(FAutomationTestBase& Test, const FDreamCityLayoutInput& Input, const bool bAllowErrors)
	{
		FDreamCityLayout Layout = DreamCity::BuildLayout(Input);
		if (!Layout.bCompleted)
		{
			Test.AddError(TEXT("The layout did not complete."));
		}
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && !bAllowErrors)
			{
				Test.AddError(FString::Printf(TEXT("%s: %s"), *Diagnostic.Code, *Diagnostic.Message));
			}
		}
		return Layout;
	}

	FString LayoutToJson(const FDreamCityLayout& Layout, const int32 Precision)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

		TArray<TSharedPtr<FJsonValue>> Nodes;
		for (const FDreamCityNode& Node : Network.Nodes)
		{
			const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			Object->SetStringField(TEXT("id"), Node.Id.ToString());
			Object->SetStringField(TEXT("kind"), NodeKindName(Node.Kind));
			Object->SetStringField(TEXT("layer"), FString::FromInt(Node.Layer));
			Object->SetStringField(TEXT("at"), Points3({ Node.Position }, Precision));
			Object->SetArrayField(TEXT("parents"), Ids(Node.Parents));
			TArray<FString> Links;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				Links.Add(Network.SubEdges[Link.SubEdge].Id.ToString() + (Link.bLeaves ? TEXT(" out ") : TEXT(" in ")) + Number(Link.Angle, Precision));
			}
			Object->SetArrayField(TEXT("links"), Strings(Links));
			Nodes.Add(MakeShared<FJsonValueObject>(Object));
		}
		Root->SetArrayField(TEXT("nodes"), Nodes);

		TArray<TSharedPtr<FJsonValue>> SubEdges;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			Object->SetStringField(TEXT("id"), SubEdge.Id.ToString());
			Object->SetStringField(TEXT("parent"), SubEdge.Parent.ToString());
			Object->SetStringField(TEXT("start"), Network.Nodes[SubEdge.StartNode].Id.ToString());
			Object->SetStringField(TEXT("end"), Network.Nodes[SubEdge.EndNode].Id.ToString());
			Object->SetStringField(TEXT("layer"), FString::FromInt(SubEdge.Layer));
			Object->SetStringField(TEXT("params"), Number(SubEdge.StartParam, Precision) + TEXT(" ") + Number(SubEdge.EndParam, Precision));
			Object->SetStringField(TEXT("points"), Points3(SubEdge.Points, Precision));
			SubEdges.Add(MakeShared<FJsonValueObject>(Object));
		}
		Root->SetArrayField(TEXT("subEdges"), SubEdges);

		TArray<TSharedPtr<FJsonValue>> Blocks;
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			Object->SetStringField(TEXT("id"), Block.Id.ToString());
			Object->SetArrayField(TEXT("parents"), Ids(Block.Parents));
			Object->SetBoolField(TEXT("positionAnchored"), Block.bPositionAnchored);
			Object->SetStringField(TEXT("ordinal"), FString::FromInt(Block.Ordinal));
			Object->SetStringField(TEXT("area"), Number(Block.Area, Precision));
			TArray<FString> Shape;
			for (const FDreamCityArea& Area : Block.Shape)
			{
				Shape.Add(TEXT("outer ") + Points2(Area.Outer.Points, Precision));
				for (const FDreamCityRing& Hole : Area.Holes)
				{
					Shape.Add(TEXT("hole ") + Points2(Hole.Points, Precision));
				}
			}
			Object->SetArrayField(TEXT("shape"), Strings(Shape));
			TArray<FString> Sides;
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				Sides.Add(Network.SubEdges[Side.SubEdge].Id.ToString() + (Side.bRight ? TEXT(" right") : TEXT(" left")));
			}
			Object->SetArrayField(TEXT("sides"), Strings(Sides));
			TArray<FDreamCityId> Spikes;
			for (const int32 Spike : Block.Spikes)
			{
				Spikes.Add(Network.SubEdges[Spike].Id);
			}
			Object->SetArrayField(TEXT("spikes"), Ids(Spikes));
			Blocks.Add(MakeShared<FJsonValueObject>(Object));
		}
		Root->SetArrayField(TEXT("blocks"), Blocks);

		TArray<TSharedPtr<FJsonValue>> Lots;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			Object->SetStringField(TEXT("id"), Lot.Id.ToString());
			Object->SetStringField(TEXT("face"), Lot.Face.ToString());
			Object->SetStringField(TEXT("frontageEdge"), Lot.FrontageEdge.IsValid() ? Lot.FrontageEdge.ToString() : FString());
			Object->SetStringField(TEXT("ordinal"), FString::FromInt(Lot.Ordinal));
			Object->SetBoolField(TEXT("inner"), Lot.bInner);
			Object->SetBoolField(TEXT("positionAnchored"), Lot.bPositionAnchored);
			Object->SetStringField(TEXT("seed"), FString::Printf(TEXT("%016llx"), static_cast<unsigned long long>(Lot.Seed)));
			Object->SetStringField(TEXT("baseZ"), Number(Lot.BaseZ, Precision));
			Object->SetStringField(TEXT("polygon"), Points2(Lot.Polygon, Precision));
			TArray<FString> Edges;
			for (const FDreamCityLotEdge& Edge : Lot.Edges)
			{
				FString Text = CategoryName(Edge.Category);
				if (Edge.Neighbor.IsValid())
				{
					Text += TEXT(" ") + Edge.Neighbor.ToString();
				}
				if (Edge.Party.IsValid())
				{
					Text += FString::Printf(TEXT(" wall %s %s %s"), *Edge.Party.ToString(), Edge.bOwnsParty ? TEXT("owner") : TEXT("other"), *Number(Edge.PartyTop, Precision));
				}
				for (const FName& Tag : Edge.Tags)
				{
					Text += TEXT(" #") + Tag.ToString();
				}
				Edges.Add(Text);
			}
			Object->SetArrayField(TEXT("edges"), Strings(Edges));
			TArray<FName> Keys;
			Lot.Values.GetKeys(Keys);
			Keys.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
			const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
			for (const FName& Key : Keys)
			{
				Values->SetStringField(Key.ToString(), Number(Lot.Values[Key], Precision));
			}
			Object->SetObjectField(TEXT("values"), Values);
			Lots.Add(MakeShared<FJsonValueObject>(Object));
		}
		Root->SetArrayField(TEXT("lots"), Lots);

		TArray<FString> Diagnostics;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			TArray<FString> Texts = { Diagnostic.Code };
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				Texts.Add(Id.ToString());
			}
			Diagnostics.Add(FString::Join(Texts, TEXT(" ")));
		}
		Root->SetArrayField(TEXT("diagnostics"), Strings(Diagnostics));

		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		return Text;
	}

	FString FirstDifference(const FString& A, const FString& B)
	{
		TArray<FString> LinesA;
		TArray<FString> LinesB;
		A.ParseIntoArrayLines(LinesA, /*InCullEmpty=*/false);
		B.ParseIntoArrayLines(LinesB, /*InCullEmpty=*/false);
		for (int32 Line = 0; Line < FMath::Max(LinesA.Num(), LinesB.Num()); ++Line)
		{
			const FString Left = LinesA.IsValidIndex(Line) ? LinesA[Line] : FString(TEXT("<end>"));
			const FString Right = LinesB.IsValidIndex(Line) ? LinesB[Line] : FString(TEXT("<end>"));
			if (Left != Right)
			{
				return FString::Printf(TEXT("line %d: \"%s\" against \"%s\""), Line + 1, *Left.TrimStartAndEnd().Left(240), *Right.TrimStartAndEnd().Left(240));
			}
		}
		return FString();
	}

	FString TestsDirectory()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		return Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests")) : FString();
	}

	bool CheckLayoutGolden(FAutomationTestBase& Test, const FString& Relative, const FDreamCityLayout& Layout)
	{
		const FString Directory = TestsDirectory();
		if (Directory.IsEmpty())
		{
			Test.AddError(TEXT("The DreamCity plugin directory is unknown, so there is nowhere to look for goldens."));
			return false;
		}
		const FString GoldenPath = FPaths::Combine(Directory, Relative + TEXT(".json"));
		const FString ActualPath = GoldenPath + TEXT(".actual");
		const FString Actual = LayoutToJson(Layout, 3);
		const auto WriteActual = [&Actual, &ActualPath]()
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(ActualPath), /*Tree=*/true);
			FFileHelper::SaveStringToFile(Actual, *ActualPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		};

		FString Golden;
		if (!FFileHelper::LoadFileToString(Golden, *GoldenPath))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("No golden at %s. Wrote %s: review it and rename it over the golden."), *GoldenPath, *ActualPath));
			return false;
		}
		TSharedPtr<FJsonValue> GoldenRoot;
		TSharedPtr<FJsonValue> ActualRoot;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Golden), GoldenRoot) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Actual), ActualRoot))
		{
			Test.AddError(FString::Printf(TEXT("%s is not valid JSON."), *GoldenPath));
			return false;
		}
		FString Difference;
		if (!SameJson(GoldenRoot, ActualRoot, TEXT("layout"), Difference))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("%s differs from its golden: %s. Wrote %s."), *Relative, *Difference, *ActualPath));
			return false;
		}
		IFileManager::Get().Delete(*ActualPath, /*RequireExists=*/false, /*EvenReadOnly=*/false, /*Quiet=*/true);
		return true;
	}

	void DrawLayout(FAutomationTestBase& Test, const FString& Name, const FDreamCityLayout& Layout)
	{
		FSvgLayer Walks;
		Walks.Fill = TEXT("#d8d3c6");
		Walks.Stroke = TEXT("none");
		FSvgLayer Asphalt;
		Asphalt.Fill = TEXT("#5d636b");
		Asphalt.Stroke = TEXT("none");
		FSvgLayer Faces;
		Faces.Fill = TEXT("#4d535b");
		Faces.Stroke = TEXT("#c0392b");
		Faces.StrokeWidth = 0.6;
		FSvgLayer Lots;
		Lots.Fill = TEXT("#c9b79c");
		Lots.Stroke = TEXT("#6b5d48");
		Lots.StrokeWidth = 0.6;
		FSvgLayer Fronts;
		Fronts.Stroke = TEXT("#2e7d4f");
		Fronts.StrokeWidth = 1.5;
		FSvgLayer Paint;
		Paint.Stroke = TEXT("#f2f2f2");
		Paint.StrokeWidth = 0.5;

		const FDreamCityStreets& Streets = Layout.Streets;
		for (const FDreamCityJunction& Junction : Streets.Junctions)
		{
			if (!Junction.Polygon.IsEmpty())
			{
				Faces.Polygons.Add(Junction.Polygon);
			}
			for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
			{
				TArray<FVector2D> Piece = Junction.Kerbs[Corner];
				for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
				{
					Piece.Add(Junction.StreetLines[Corner][Index]);
				}
				Walks.Polygons.Add(MoveTemp(Piece));
			}
		}
		for (int32 SubEdge = 0; SubEdge < Streets.Roads.Num(); ++SubEdge)
		{
			const TArray<TArray<FVector2D>> Surface = Streets.RoadSurface(SubEdge);
			for (int32 Index = 0; Index < Surface.Num(); ++Index)
			{
				(Index == 0 ? Asphalt : Walks).Polygons.Add(Surface[Index]);
			}
			for (const FDreamCityRoadMarking& Marking : Streets.Roads[SubEdge].Markings)
			{
				TArray<FVector2D>& Line = Paint.Lines.AddDefaulted_GetRef();
				for (const FVector& Point : Marking.Points)
				{
					Line.Add(FVector2D(Point));
				}
			}
		}
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			Lots.Polygons.Add(Lot.Polygon);
			for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
			{
				if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front)
				{
					Fronts.Lines.Add({ Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()] });
				}
			}
		}
		Test.TestTrue(FString::Printf(TEXT("%s drawn"), *Name), WriteSvg(DrawingPath(Name), { Walks, Asphalt, Faces, Paint, Lots, Fronts }, 1600.0, 500.0));
	}

}
