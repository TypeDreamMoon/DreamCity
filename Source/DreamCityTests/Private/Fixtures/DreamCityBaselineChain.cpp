// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityBaselineChain.h"

#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPointArrayData.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Elements/PCGExClipper2Offset.h"
#include "Elements/PCGExPathfindingFindAllCells.h"
#include "Elements/Paths/PCGExPathToClusters.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Paths/PCGExPathsCommon.h"
#include "Paths/PCGExPathsHelpers.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityTests
{
	namespace
	{
		TArray<FPolygon2> ReadPolygons(const TArray<const UPCGBasePointData*>& Paths)
		{
			TArray<FPolygon2> Polygons;
			for (const UPCGBasePointData* Path : Paths)
			{
				FPolygon2& Polygon = Polygons.AddDefaulted_GetRef();
				const TConstPCGValueRange<FTransform> Transforms = Path->GetConstTransformValueRange();
				Polygon.Reserve(Transforms.Num());
				for (const FTransform& Transform : Transforms)
				{
					const FVector Location = Transform.GetLocation();
					Polygon.Emplace(Location.X, Location.Y);
				}
			}
			return Polygons;
		}

		bool LessVertex(const FVector2D& A, const FVector2D& B)
		{
			return A.X < B.X || (A.X == B.X && A.Y < B.Y);
		}

		FPolygon2 StartAtSmallestVertex(const FPolygon2& Polygon)
		{
			if (Polygon.IsEmpty())
			{
				return Polygon;
			}
			int32 Start = 0;
			for (int32 Index = 1; Index < Polygon.Num(); ++Index)
			{
				if (LessVertex(Polygon[Index], Polygon[Start]))
				{
					Start = Index;
				}
			}
			FPolygon2 Rotated;
			Rotated.Reserve(Polygon.Num());
			for (int32 Offset = 0; Offset < Polygon.Num(); ++Offset)
			{
				Rotated.Add(Polygon[(Start + Offset) % Polygon.Num()]);
			}
			return Rotated;
		}

		void SortCanonical(TArray<FPolygon2>& Polygons)
		{
			for (FPolygon2& Polygon : Polygons)
			{
				Polygon = StartAtSmallestVertex(Polygon);
			}
			Polygons.Sort([](const FPolygon2& A, const FPolygon2& B)
			{
				if (A.IsEmpty() || B.IsEmpty())
				{
					return A.Num() < B.Num();
				}
				if (A[0] != B[0])
				{
					return LessVertex(A[0], B[0]);
				}
				if (A.Num() != B.Num())
				{
					return A.Num() < B.Num();
				}
				return SignedArea(A) < SignedArea(B);
			});
		}

		bool CompareBitwise(const TCHAR* What, const TArray<FPolygon2>& A, const TArray<FPolygon2>& B, FString& OutDifference)
		{
			if (A.Num() != B.Num())
			{
				OutDifference = FString::Printf(TEXT("%s: %d polygons against %d"), What, A.Num(), B.Num());
				return false;
			}
			for (int32 Index = 0; Index < A.Num(); ++Index)
			{
				if (A[Index].Num() != B[Index].Num())
				{
					OutDifference = FString::Printf(TEXT("%s %d: %d vertices against %d"), What, Index, A[Index].Num(), B[Index].Num());
					return false;
				}
				if (A[Index].Num() > 0 && FMemory::Memcmp(A[Index].GetData(), B[Index].GetData(), A[Index].Num() * sizeof(FVector2D)) != 0)
				{
					for (int32 Vertex = 0; Vertex < A[Index].Num(); ++Vertex)
					{
						if (FMemory::Memcmp(&A[Index][Vertex], &B[Index][Vertex], sizeof(FVector2D)) != 0)
						{
							OutDifference = FString::Printf(TEXT("%s %d vertex %d: (%.17g, %.17g) against (%.17g, %.17g)"), What, Index, Vertex,
								A[Index][Vertex].X, A[Index][Vertex].Y, B[Index][Vertex].X, B[Index][Vertex].Y);
							return false;
						}
					}
				}
			}
			return true;
		}

		bool CompareWithin(const TCHAR* What, const TArray<FPolygon2>& Expected, const TArray<FPolygon2>& Actual, const double Tolerance, FString& OutDifference)
		{
			if (Expected.Num() != Actual.Num())
			{
				OutDifference = FString::Printf(TEXT("%s: expected %d polygons, got %d"), What, Expected.Num(), Actual.Num());
				return false;
			}
			for (int32 Index = 0; Index < Expected.Num(); ++Index)
			{
				if (Expected[Index].Num() != Actual[Index].Num())
				{
					OutDifference = FString::Printf(TEXT("%s %d: expected %d vertices, got %d"), What, Index, Expected[Index].Num(), Actual[Index].Num());
					return false;
				}
				for (int32 Vertex = 0; Vertex < Expected[Index].Num(); ++Vertex)
				{
					const double Distance = FVector2D::Distance(Expected[Index][Vertex], Actual[Index][Vertex]);
					if (Distance > Tolerance)
					{
						OutDifference = FString::Printf(TEXT("%s %d vertex %d: expected (%.3f, %.3f), got (%.3f, %.3f), %.4f cm apart"), What, Index, Vertex,
							Expected[Index][Vertex].X, Expected[Index][Vertex].Y, Actual[Index][Vertex].X, Actual[Index][Vertex].Y, Distance);
						return false;
					}
				}
			}
			return true;
		}

		TArray<TSharedPtr<FJsonValue>> PolygonsToJson(const TArray<FPolygon2>& Polygons)
		{
			TArray<TSharedPtr<FJsonValue>> Values;
			for (const FPolygon2& Polygon : Polygons)
			{
				TArray<TSharedPtr<FJsonValue>> Vertices;
				for (const FVector2D& Vertex : Polygon)
				{
					// Seventeen significant digits: a double read back from the text is the same double.
					Vertices.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%.17g %.17g"), Vertex.X, Vertex.Y)));
				}
				Values.Add(MakeShared<FJsonValueArray>(Vertices));
			}
			return Values;
		}

		bool PolygonsFromJson(const TArray<TSharedPtr<FJsonValue>>& Values, TArray<FPolygon2>& OutPolygons, FString& OutError)
		{
			for (const TSharedPtr<FJsonValue>& Value : Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Vertices = nullptr;
				if (!Value.IsValid() || !Value->TryGetArray(Vertices))
				{
					OutError = TEXT("a polygon is not an array");
					return false;
				}
				FPolygon2& Polygon = OutPolygons.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& VertexValue : *Vertices)
				{
					FString Text;
					FString Left;
					FString Right;
					if (!VertexValue.IsValid() || !VertexValue->TryGetString(Text) || !Text.Split(TEXT(" "), &Left, &Right))
					{
						OutError = TEXT("a vertex is not an \"x y\" string");
						return false;
					}
					Polygon.Emplace(FCString::Atod(*Left), FCString::Atod(*Right));
				}
			}
			return true;
		}
	}

	double SignedArea(const FPolygon2& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	FString BaselineDirectory()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		return Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Baseline")) : FString();
	}

	FBaselineResult RunBaselineChain(const FBaselineInput& Input)
	{
		FBaselineResult Result;
		const double Started = FPlatformTime::Seconds();

		// Roads become open (or closed) paths, one point per centreline vertex.
		TArray<TStrongObjectPtr<UPCGBasePointData>> Roads;
		FPCGDataCollection RoadInputs;
		for (int32 RoadIndex = 0; RoadIndex < Input.Roads.Num(); ++RoadIndex)
		{
			const FPolygon2& Road = Input.Roads[RoadIndex];
			UPCGBasePointData* Path = NewObject<UPCGPointArrayData>();
			Path->SetNumPoints(Road.Num());
			TPCGValueRange<FTransform> Transforms = Path->GetTransformValueRange();
			for (int32 Vertex = 0; Vertex < Road.Num(); ++Vertex)
			{
				Transforms[Vertex] = FTransform(FVector(Road[Vertex].X, Road[Vertex].Y, 0.0));
			}
			PCGExPaths::Helpers::SetClosedLoop(Path, Input.ClosedRoads.IsValidIndex(RoadIndex) && Input.ClosedRoads[RoadIndex]);
			Roads.Emplace(Path);
			AddInput(RoadInputs, PCGExPaths::Labels::SourcePathsLabel, Path);
		}

		// One graph out of every road: ends fuse, touching ends join, crossings split both roads.
		const TStrongObjectPtr<UPCGExPathToClustersSettings> ToClusters(NewObject<UPCGExPathToClustersSettings>());
		ToClusters->bFusePaths = true;
		ToClusters->PointPointIntersectionDetails.FuseDetails.Tolerance = Input.FuseTolerance;
		ToClusters->bFindPointEdgeIntersections = true;
		ToClusters->PointEdgeIntersectionDetails.FuseDetails.Tolerance = Input.FuseTolerance;
		ToClusters->bFindEdgeEdgeIntersections = true;
		const FPCGElementRun Clusters = RunPCGElement(ToClusters.Get(), RoadInputs);
		if (!Clusters.bCompleted)
		{
			Result.Failure = TEXT("Path : To Clusters did not finish");
			return Result;
		}

		// The blocks: every bounded face of that graph. The outside is left out by default.
		FPCGDataCollection ClusterInputs;
		for (const FPCGTaggedData& Tagged : Clusters.Output.TaggedData)
		{
			if (Tagged.Pin == PCGExClusters::Labels::OutputVerticesLabel || Tagged.Pin == PCGExClusters::Labels::OutputEdgesLabel)
			{
				ClusterInputs.TaggedData.Add(Tagged);
			}
		}
		const TStrongObjectPtr<UPCGExFindAllCellsSettings> FindCells(NewObject<UPCGExFindAllCellsSettings>());
		const FPCGElementRun Cells = RunPCGElement(FindCells.Get(), ClusterInputs);
		if (!Cells.bCompleted)
		{
			Result.Failure = TEXT("Pathfinding : Find All Cells did not finish");
			return Result;
		}
		const TArray<const UPCGBasePointData*> CellPaths = Cells.PointsOn(PCGExPaths::Labels::OutputPathsLabel);
		Result.Blocks = ReadPolygons(CellPaths);

		// The lots, for now: each block inset by half a road width with mitred corners.
		FPCGDataCollection BlockInputs;
		for (const UPCGBasePointData* CellPath : CellPaths)
		{
			AddInput(BlockInputs, PCGExPaths::Labels::SourcePathsLabel, CellPath);
		}
		const TStrongObjectPtr<UPCGExClipper2OffsetSettings> Inset(NewObject<UPCGExClipper2OffsetSettings>());
		Inset->Offset.Constant = -Input.RoadHalfWidth;
		Inset->JoinType = EPCGExClipper2JoinType::Miter;
		const FPCGElementRun Offsets = RunPCGElement(Inset.Get(), BlockInputs);
		if (!Offsets.bCompleted)
		{
			Result.Failure = TEXT("Clipper2 : Offset did not finish");
			return Result;
		}
		Result.Lots = ReadPolygons(Offsets.PointsOn(PCGExPaths::Labels::OutputPathsLabel));

		Result.bCompleted = true;
		Result.Seconds = FPlatformTime::Seconds() - Started;
		return Result;
	}

	FBaselineResult Canonical(const FBaselineResult& Result)
	{
		FBaselineResult Copy = Result;
		SortCanonical(Copy.Blocks);
		SortCanonical(Copy.Lots);
		return Copy;
	}

	bool AreBitIdentical(const FBaselineResult& A, const FBaselineResult& B, FString& OutDifference)
	{
		return CompareBitwise(TEXT("block"), A.Blocks, B.Blocks, OutDifference) && CompareBitwise(TEXT("lot"), A.Lots, B.Lots, OutDifference);
	}

	bool AreWithinTolerance(const FBaselineResult& Expected, const FBaselineResult& Actual, const double Tolerance, FString& OutDifference)
	{
		const FBaselineResult A = Canonical(Expected);
		const FBaselineResult B = Canonical(Actual);
		return CompareWithin(TEXT("block"), A.Blocks, B.Blocks, Tolerance, OutDifference)
			&& CompareWithin(TEXT("lot"), A.Lots, B.Lots, Tolerance, OutDifference);
	}

	FString ToJson(const FBaselineResult& Result)
	{
		const FBaselineResult Sorted = Canonical(Result);
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetArrayField(TEXT("blocks"), PolygonsToJson(Sorted.Blocks));
		Root->SetArrayField(TEXT("lots"), PolygonsToJson(Sorted.Lots));
		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		return Text;
	}

	bool FromJson(const FString& Json, FBaselineResult& OutResult, FString& OutError)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OutError = TEXT("not valid JSON");
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Lots = nullptr;
		if (!Root->TryGetArrayField(TEXT("blocks"), Blocks) || !Root->TryGetArrayField(TEXT("lots"), Lots))
		{
			OutError = TEXT("missing \"blocks\" or \"lots\"");
			return false;
		}
		OutResult = FBaselineResult();
		OutResult.bCompleted = true;
		return PolygonsFromJson(*Blocks, OutResult.Blocks, OutError) && PolygonsFromJson(*Lots, OutResult.Lots, OutError);
	}
}
