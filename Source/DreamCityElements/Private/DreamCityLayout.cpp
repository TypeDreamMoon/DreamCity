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

		FDreamCityBlocksResult Blocks = FindBlocks(Layout.Network, Input.bRecordRecipes);
		Layout.Blocks = MoveTemp(Blocks.Blocks);
		Layout.Diagnostics.Append(MoveTemp(Blocks.Diagnostics));
		Layout.Identities.Append(MoveTemp(Blocks.Identities));

		if (Input.bShapeStreets)
		{
			Layout.Streets = ShapeStreets(Layout.Network, Input.Streets);
			Layout.Diagnostics.Append(Layout.Streets.Diagnostics);
		}

		FDreamCityLotsResult Lots = SubdivideBlocks(Layout.Network, Layout.Blocks, Input.Lots, Layout.SeedRoot, Input.bRecordRecipes,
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
