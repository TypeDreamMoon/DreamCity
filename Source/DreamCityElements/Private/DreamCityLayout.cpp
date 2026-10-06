// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLayout.h"

#include "Algo/BinarySearch.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityPCGRunner.h"
#include "DreamCityRandom.h"
#include "Misc/Optional.h"

int32 FDreamCityLayout::FindBlock(const FDreamCityId& Id) const
{
	const int32 Index = Algo::LowerBound(Blocks, Id, [](const FDreamCityBlock& Block, const FDreamCityId& Value) { return Block.Id < Value; });
	return Blocks.IsValidIndex(Index) && Blocks[Index].Id == Id ? Index : INDEX_NONE;
}

int32 FDreamCityLayout::FindLot(const FDreamCityId& Id) const
{
	const int32 Index = Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Lot, const FDreamCityId& Value) { return Lot.Id < Value; });
	return Lots.IsValidIndex(Index) && Lots[Index].Id == Id ? Index : INDEX_NONE;
}

bool FDreamCityLayout::HasErrors() const
{
	return Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
}

namespace DreamCity
{
	FDreamCityId CityId(const FStringView Name)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::City).Text(Name).Build();
	}

	FDreamCityLayout BuildLayout(const FDreamCityLayoutInput& Input, FDreamCityPCGRunner* Runner)
	{
		return BuildLayout(Input, [&Input](const FDreamCityLayout& Layout)
		{
			TArray<FDreamCityLotRules> Rules;
			Rules.Init(Input.Lots, Layout.Blocks.Num());
			return Rules;
		}, Runner);
	}

	FDreamCityLayout BuildLayout(const FDreamCityLayoutInput& Input, const TFunctionRef<TArray<FDreamCityLotRules>(const FDreamCityLayout& Layout)> RulesFor,
		FDreamCityPCGRunner* Runner)
	{
		FDreamCityLayout Layout;
		const FDreamCityIdBuilder CityBuilder = FDreamCityIdBuilder(EDreamCityIdKind::City, FDreamCityId(), Input.bRecordRecipes).Text(Input.City);
		Layout.City = CityBuilder.Build();
		Layout.SeedRoot = SeedRoot(Layout.City, Input.Seed);
		Layout.Identities.Add(DreamCityIds::Record({ Layout.City, CityBuilder.Recipe() }));

		TOptional<FDreamCityPCGRunner> OwnRunner;
		if (!Runner)
		{
			OwnRunner.Emplace();
			Runner = &OwnRunner.GetValue();
		}

		FDreamCityNetworkSettings NetworkSettings;
		NetworkSettings.FuseTolerance = Input.FuseTolerance;
		NetworkSettings.bRecordRecipes = Input.bRecordRecipes;
		FDreamCityNetworkResult Network = BuildRoadNetwork(Input.Roads, NetworkSettings, Runner);
		Layout.Network = MoveTemp(Network.Network);
		Layout.Diagnostics.Append(MoveTemp(Network.Diagnostics));
		Layout.Identities.Append(MoveTemp(Network.Identities));
		if (!Network.bCompleted)
		{
			return Layout;
		}

		if (Input.bShapeStreets && Input.bMergeJunctions)
		{
			TArray<FDreamCityIdentityRecord> Made;
			if (MergeNearJunctions(Layout.Network, Input.Streets, Input.bRecordRecipes, Layout.Diagnostics, Made) > 0)
			{
				// The nodes and sub-edges merged away are no longer part of the city.
				TSet<FDreamCityId> Present;
				for (const FDreamCityNode& Node : Layout.Network.Nodes)
				{
					Present.Add(Node.Id);
				}
				for (const FDreamCitySubEdge& SubEdge : Layout.Network.SubEdges)
				{
					Present.Add(SubEdge.Id);
				}
				for (const FDreamCityParentEdge& Parent : Layout.Network.ParentEdges)
				{
					Present.Add(Parent.Id);
				}
				TSet<FDreamCityId> Remade;
				for (const FDreamCityIdentityRecord& Record : Made)
				{
					Remade.Add(Record.Id);
				}
				Layout.Identities.RemoveAll([&Present, &Remade](const FDreamCityIdentityRecord& Record)
				{
					return (Record.Id.Kind == EDreamCityIdKind::Node || Record.Id.Kind == EDreamCityIdKind::Edge) && (!Present.Contains(Record.Id) || Remade.Contains(Record.Id));
				});
				Layout.Identities.Append(MoveTemp(Made));
			}
		}

		FDreamCityBlocksResult Blocks = FindBlocks(Layout.Network, Input.bRecordRecipes);
		Layout.Blocks = MoveTemp(Blocks.Blocks);
		Layout.Diagnostics.Append(MoveTemp(Blocks.Diagnostics));
		Layout.Identities.Append(MoveTemp(Blocks.Identities));

		if (Input.bShapeStreets)
		{
			Layout.Streets = ShapeStreets(Layout.Network, Input.Streets);
			Layout.Diagnostics.Append(Layout.Streets.Diagnostics);
		}

		const TArray<FDreamCityLotRules> Rules = RulesFor(Layout);
		FDreamCityLotsResult Lots = SubdivideBlocks(Layout.Network, Layout.Blocks, Rules, Layout.SeedRoot, Input.bRecordRecipes,
			Input.bShapeStreets ? &Layout.Streets : nullptr);
		Layout.Lots = MoveTemp(Lots.Lots);
		Layout.Diagnostics.Append(MoveTemp(Lots.Diagnostics));
		Layout.Identities.Append(MoveTemp(Lots.Identities));
		WriteClearances(Layout.Network, Layout.Lots);

		DreamCityIds::FindCollisions(Layout.Identities, Layout.Diagnostics);
		Layout.Identities.Sort([](const FDreamCityIdentityRecord& A, const FDreamCityIdentityRecord& B)
		{
			return A.Id != B.Id ? A.Id < B.Id : A.Recipe < B.Recipe;
		});
		Layout.bCompleted = true;
		return Layout;
	}
}
