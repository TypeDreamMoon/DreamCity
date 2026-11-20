// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLayout.h"

#include "Algo/BinarySearch.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityPCGRunner.h"
#include "DreamCityRandom.h"
#include "Misc/Optional.h"

namespace DreamCityLayoutPrivate
{
	/** Drops the records of nodes and edges the network no longer has, and of those in Remade, whose new records
	 *  follow. */
	void ForgetGone(FDreamCityLayout& Layout, const TSet<FDreamCityId>& Remade)
	{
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
		Layout.Identities.RemoveAll([&Present, &Remade](const FDreamCityIdentityRecord& Record)
		{
			return (Record.Id.Kind == EDreamCityIdKind::Node || Record.Id.Kind == EDreamCityIdKind::Edge) && (!Present.Contains(Record.Id) || Remade.Contains(Record.Id));
		});
	}

	/**
	 * Merges the junctions too near each other to be shaped apart, and runs the angle steps again where that merged any; moves
	 * the junctions a hand moved that were not moved before the pipeline ran -- those merged among them -- EditsDone keeping
	 * which were, and what that says kept in EditsSaid; finds the blocks; and shapes the streets. Returns how many identities
	 * the layout had before the blocks' were added.
	 */
	int32 MergeAndShape(const FDreamCityLayoutInput& Input, FDreamCityLayout& Layout, TSet<FDreamCityId>& EditsDone, TArray<FDreamCityDiagnostic>& EditsSaid)
	{
		if (Input.bShapeStreets && Input.bMergeJunctions)
		{
			TArray<FDreamCityIdentityRecord> Made;
			if (DreamCity::MergeNearJunctions(Layout.Network, Input.Streets, Input.bRecordRecipes, Layout.Diagnostics, Made) > 0)
			{
				// The nodes and sub-edges merged away are no longer part of the city.
				TSet<FDreamCityId> Remade;
				for (const FDreamCityIdentityRecord& Record : Made)
				{
					Remade.Add(Record.Id);
				}
				DreamCityLayoutPrivate::ForgetGone(Layout, Remade);
				Layout.Identities.Append(MoveTemp(Made));

				// A merged junction gathers roads that met apart: some may now leave it too close together, so the
				// pipeline's angle steps, and Conform, run again. What they say again is not said twice.
				FDreamCityPipeline Angles;
				for (const FDreamCityPipelineStep& Step : Input.Pipeline.Steps)
				{
					if (Step.Op == EDreamCityPipelineOp::MinAngle || Step.Op == EDreamCityPipelineOp::Realign || Step.Op == EDreamCityPipelineOp::Conform)
					{
						Angles.Steps.Add(Step);
					}
				}
				if (!Angles.Steps.IsEmpty())
				{
					const FDreamCityPipelineResult Again = DreamCity::RefineNetwork(Layout.Network, Angles, Input.Streets);
					for (const FDreamCityDiagnostic& Diagnostic : Again.Diagnostics)
					{
						if (!Layout.Diagnostics.ContainsByPredicate([&Diagnostic](const FDreamCityDiagnostic& Said) { return Said.Code == Diagnostic.Code && Said.Message == Diagnostic.Message; }))
						{
							Layout.Diagnostics.Add(Diagnostic);
						}
					}
					if (Again.Removed > 0)
					{
						DreamCityLayoutPrivate::ForgetGone(Layout, TSet<FDreamCityId>());
					}
				}
			}
		}

		// The junctions a hand moved that the network held only once merged; and what was moved of none it holds, said.
		DreamCity::RoadEdits::MoveJunctions(Layout.Network, Input.Edits, EditsDone, /*bLast=*/true, &EditsSaid);

		const int32 IdentitiesBeforeBlocks = Layout.Identities.Num();
		FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(Layout.Network, Input.bRecordRecipes);
		Layout.Blocks = MoveTemp(Blocks.Blocks);
		Layout.Diagnostics.Append(MoveTemp(Blocks.Diagnostics));
		Layout.Identities.Append(MoveTemp(Blocks.Identities));

		if (Input.bShapeStreets)
		{
			Layout.Streets = DreamCity::ShapeStreets(Layout.Network, Input.Streets);
			Layout.Diagnostics.Append(Layout.Streets.Diagnostics);
		}
		return IdentitiesBeforeBlocks;
	}

	/**
	 * Lays Layout's network, blocks and streets out of the input's roads, up to where its lots are cut: all of it follows
	 * from the roads and the settings of the stages alone. False when the roads could not be fused into a network, which
	 * Layout then holds as far as it was made.
	 */
	bool LayStreets(const FDreamCityLayoutInput& Input, FDreamCityPCGRunner* Runner, FDreamCityLayout& Layout)
	{
		FDreamCityNetworkSettings NetworkSettings;
		NetworkSettings.FuseTolerance = Input.FuseTolerance;
		NetworkSettings.bRecordRecipes = Input.bRecordRecipes;
		FDreamCityNetworkResult Network = DreamCity::BuildRoadNetwork(Input.Roads, NetworkSettings, Runner);
		Layout.Network = MoveTemp(Network.Network);
		Layout.Diagnostics.Append(MoveTemp(Network.Diagnostics));
		Layout.Identities.Append(MoveTemp(Network.Identities));
		if (!Network.bCompleted)
		{
			return false;
		}

		// The junctions a hand moved, before the pipeline refines what the fills laid round them; the roads at each are held. What
		// moving them says is said once all is done: a round laid out again says again what it said.
		TSet<FDreamCityId> EditsDone;
		TArray<FDreamCityDiagnostic> EditsSaid;
		DreamCity::RoadEdits::MoveJunctions(Layout.Network, Input.Edits, EditsDone, /*bLast=*/false, &EditsSaid);

		// The pipeline's refinements; what they leave out is no longer part of the city.
		if (!Input.Pipeline.Steps.IsEmpty())
		{
			FDreamCityPipelineResult Refined = DreamCity::RefineNetwork(Layout.Network, Input.Pipeline, Input.Streets);
			Layout.Diagnostics.Append(MoveTemp(Refined.Diagnostics));
			if (Refined.Removed > 0)
			{
				DreamCityLayoutPrivate::ForgetGone(Layout, TSet<FDreamCityId>());
			}
		}

		// The roads' junctions merged, the blocks found and the streets shaped. Merging aims roads at where they lead, so what it
		// leaves overlapping is only known once the streets are shaped: where they say two junctions overlap, a road a fill laid at one
		// goes, if the city's pipeline has JunctionRoom, and all of it is done again of what is left.
		// Told Hand, where nothing a fill laid is left to go, a junction where roads drawn by hand meet slides along its road instead,
		// and that is said once all is done.
		const FDreamCityPipelineStep* Room = Input.Pipeline.Steps.FindByPredicate([](const FDreamCityPipelineStep& Step) { return Step.Op == EDreamCityPipelineOp::JunctionRoom; });
		constexpr int32 MaxRounds = 3;
		TArray<FDreamCityDiagnostic> Slides;
		for (int32 Round = 1;; ++Round)
		{
			const int32 DiagnosticsBefore = Layout.Diagnostics.Num();
			const int32 IdentitiesBeforeBlocks = DreamCityLayoutPrivate::MergeAndShape(Input, Layout, EditsDone, EditsSaid);
			const bool bRoom = Room && Input.bShapeStreets && Round < MaxRounds;
			const TArray<int32> Overlapping = bRoom ? DreamCity::OverlapsToPart(Layout.Network, Input.Streets, Layout.Streets, Room->Slack) : TArray<int32>();
			if (Overlapping.IsEmpty())
			{
				TArray<FDreamCityDiagnostic> Slid;
				if (bRoom && Room->bHand && DreamCity::SlideOverlaps(Layout.Network, Input.Streets, Layout.Streets, Room->Slack, Slid) > 0)
				{
					Slides.Append(MoveTemp(Slid));
					Layout.Diagnostics.SetNum(DiagnosticsBefore);
					Layout.Identities.SetNum(IdentitiesBeforeBlocks);
					continue;
				}
				Layout.Diagnostics.Append(MoveTemp(Slides));
				break;
			}
			// What the round said of the merges, the blocks and the streets is said again of the network without them.
			Layout.Diagnostics.SetNum(DiagnosticsBefore);
			Layout.Identities.SetNum(IdentitiesBeforeBlocks);
			DreamCity::RemoveSubEdges(Layout.Network, Overlapping);
			DreamCityLayoutPrivate::ForgetGone(Layout, TSet<FDreamCityId>());
		}
		// Once the streets stand as they will: two roads that do not meet lying on each other, which no junction says.
		if (Input.bShapeStreets)
		{
			DreamCity::SayRoadsLyingOnEachOther(Layout.Network, Layout.Streets, Layout.Diagnostics);
		}
		Layout.Diagnostics.Append(MoveTemp(EditsSaid));
		return true;
	}
}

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

		// Everything up to the lots follows from the roads and the settings alone, so a layout begun from those it was begun
		// from before has it already.
		FDreamCityLayoutCache* Cache = Input.LayoutCache;
		TArray<uint8> Key;
		const FDreamCityLayoutPrefix* Kept = nullptr;
		if (Cache)
		{
			Key = FDreamCityLayoutCache::LayoutKey(Input);
			Kept = Cache->FindLayout(Key);
		}
		if (Kept)
		{
			Layout.Network = Kept->Network;
			Layout.Blocks = Kept->Blocks;
			Layout.Streets = Kept->Streets;
			Layout.Diagnostics = Kept->Diagnostics;
			Layout.Identities.Append(Kept->Identities);
		}
		else
		{
			if (!DreamCityLayoutPrivate::LayStreets(Input, Runner, Layout))
			{
				return Layout;
			}
			if (Cache)
			{
				FDreamCityLayoutPrefix Made;
				Made.Network = Layout.Network;
				Made.Blocks = Layout.Blocks;
				Made.Streets = Layout.Streets;
				Made.Diagnostics = Layout.Diagnostics;
				// Past the city's own record, which a layout makes first.
				Made.Identities.Append(Layout.Identities.GetData() + 1, Layout.Identities.Num() - 1);
				Cache->KeepLayout(MoveTemp(Key), MoveTemp(Made));
			}
		}

		// What moves along the streets: made from them, as they are whether laid now or kept.
		Layout.Decks = Input.Decks;
		Layout.Platforms = Input.Platforms;
		Layout.Lifts = Input.Lifts;
		if (Input.bShapeStreets)
		{
			TArray<FName> Controlled;
			for (const TPair<FName, FDreamCityStreetClass>& Class : Input.Streets.Classes)
			{
				if (Class.Value.bControlled)
				{
					Controlled.Add(Class.Key);
				}
			}
			TArray<FDreamCityDeck> Walked = Input.Decks;
			Walked.Append(Input.Platforms);
			FDreamCityTrafficResult Traffic = DreamCity::BuildTraffic(Layout.Network, Layout.Streets, Input.Streets.bKeepRight, Controlled, Walked, Input.Lifts);
			Layout.Traffic = MoveTemp(Traffic.Traffic);
			Layout.Diagnostics.Append(MoveTemp(Traffic.Diagnostics));
		}

		const TArray<FDreamCityLotRules> Rules = RulesFor(Layout);
		FDreamCityLotsResult Lots = SubdivideBlocks(Layout.Network, Layout.Blocks, Rules, Layout.SeedRoot, Input.bRecordRecipes,
			Input.bShapeStreets ? &Layout.Streets : nullptr, Input.LotCache);
		Layout.Lots = MoveTemp(Lots.Lots);
		Layout.OpenLand = MoveTemp(Lots.OpenLand);
		Layout.BlockLand = MoveTemp(Lots.BlockLand);
		Layout.Diagnostics.Append(MoveTemp(Lots.Diagnostics));
		Layout.Identities.Append(MoveTemp(Lots.Identities));
		WriteClearances(Layout.Network, Layout.Lots);

		// The streets names belong to, once everything they could change is laid out: nothing reads them here.
		Layout.NamedStreets = DreamCity::NamedStreets::Chain(Layout.Network, Input.bRecordRecipes, &Layout.Identities);

		DreamCityIds::FindCollisions(Layout.Identities, Layout.Diagnostics);
		Layout.Identities.Sort([](const FDreamCityIdentityRecord& A, const FDreamCityIdentityRecord& B)
		{
			return A.Id != B.Id ? A.Id < B.Id : A.Recipe < B.Recipe;
		});
		Layout.bCompleted = true;
		return Layout;
	}
}
