// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLayoutCache.h"

#include "DreamCityLayout.h"
#include "DreamCityPCGRunner.h"
#include "Hash/xxhash.h"

namespace DreamCityLayoutCachePrivate
{
	// The keys write the fields of these by hand. A field added to one changes its size: write it in the key below, and
	// then the size here.
	static_assert(sizeof(FDreamCityPipelineStep) == 120, "write the new field of FDreamCityPipelineStep in PutPipeline");
	static_assert(sizeof(FDreamCityStreetClass) == 136, "write the new field of FDreamCityStreetClass in PutStreetClass");
	static_assert(sizeof(FDreamCityStreetSettings) == 232, "write the new field of FDreamCityStreetSettings in PutStreets");
	static_assert(sizeof(FDreamCityNetworkSettings) == 24, "write the new field of FDreamCityNetworkSettings in PutNetworkSettings");
	static_assert(sizeof(FDreamCityJunctionEdit) == 56, "write the new field of FDreamCityJunctionEdit in PutEdits");
	static_assert(sizeof(FVector) == 3 * sizeof(double), "points are written as they lie in memory");

	/** The bytes of what a stage reads, field by field: an identity's bytes after its kind are padding, and a name is
	 *  written as the index it compares by, which holds for as long as the cache does. */
	class FKey
	{
	public:
		template <typename T>
		void Put(const T Item)
		{
			static_assert(TIsArithmetic<T>::Value || TIsEnum<T>::Value, "write any other type by hand");
			Append(&Item, sizeof(T));
		}

		void Put(const FDreamCityId& Id)
		{
			Put(Id.Value);
			Put(Id.Kind);
		}

		void Put(const FName Name)
		{
			Put(Name.GetComparisonIndex().ToUnstableInt());
			Put(Name.GetNumber());
		}

		void Put(const FString& Text)
		{
			Put(Text.Len());
			Append(*Text, Text.Len() * sizeof(TCHAR));
		}

		void Put(const FGuid& Guid)
		{
			Put(Guid.A);
			Put(Guid.B);
			Put(Guid.C);
			Put(Guid.D);
		}

		void Put(const TArray<FVector>& Points)
		{
			Put(Points.Num());
			Append(Points.GetData(), Points.Num() * sizeof(FVector));
		}

		void Put(const TArray<FName>& Names)
		{
			Put(Names.Num());
			for (const FName Name : Names)
			{
				Put(Name);
			}
		}

		TArray<uint8> Bytes;

	private:
		void Append(const void* Data, const SIZE_T Size)
		{
			if (Size > 0)
			{
				const int32 At = Bytes.AddUninitialized(static_cast<int32>(Size));
				FMemory::Memcpy(&Bytes[At], Data, Size);
			}
		}
	};

	void PutRoads(FKey& Key, const TConstArrayView<FDreamCityRoad> Roads)
	{
		Key.Put(Roads.Num());
		for (const FDreamCityRoad& Road : Roads)
		{
			Key.Put(Road.Source);
			Key.Put(Road.ParentEdge);
			Key.Put(Road.ParentRecipe);
			Key.Put(Road.bHeld);
			Key.Put(Road.bDrawnNew);
			Key.Put(Road.Points);
			Key.Put(Road.bClosed);
			Key.Put(Road.Class);
			Key.Put(Road.Width);
			Key.Put(Road.Sidewalk);
			Key.Put(Road.bOwnWidth);
			Key.Put(Road.bOwnSidewalk);
			Key.Put(Road.ForwardLanes);
			Key.Put(Road.BackwardLanes);
			Key.Put(Road.Median);
			Key.Put(Road.Layer);
			Key.Put(Road.Kind);
			Key.Put(Road.Title);
			Key.Put(Road.bRoundabout);
		}
	}

	void PutNetworkSettings(FKey& Key, const FDreamCityNetworkSettings& Settings)
	{
		Key.Put(Settings.FuseTolerance);
		Key.Put(Settings.JoinHeight);
		Key.Put(Settings.bRecordRecipes);
	}

	void PutPipeline(FKey& Key, const FDreamCityPipeline& Pipeline)
	{
		Key.Put(Pipeline.Steps.Num());
		for (const FDreamCityPipelineStep& Step : Pipeline.Steps)
		{
			Key.Put(Step.Op);
			Key.Put(Step.MinAngle);
			Key.Put(Step.Reach);
			Key.Put(Step.MinLength);
			Key.Put(Step.bRecursive);
			Key.Put(Step.Keep);
			Key.Put(Step.MaxTurn);
			Key.Put(Step.Damping);
			Key.Put(Step.Iterations);
			Key.Put(Step.Strength);
			Key.Put(Step.MinSpacing);
			Key.Put(Step.Clearance);
			Key.Put(Step.Slack);
			Key.Put(Step.bHand);
		}
	}

	/** The junctions a hand moved, which the layout moves once the roads are fused; what a hand did to the roads themselves is
	 *  in the roads. Where each edit stands in the text is written too: what the layout says of it is said there. */
	void PutEdits(FKey& Key, const FDreamCityRoadEdits& Edits)
	{
		Key.Put(Edits.Junctions.Num());
		for (const FDreamCityJunctionEdit& Edit : Edits.Junctions)
		{
			Key.Put(Edit.Node);
			Key.Put(Edit.Near.X);
			Key.Put(Edit.Near.Y);
			Key.Put(Edit.By.X);
			Key.Put(Edit.By.Y);
			Key.Put(Edit.Position.Line);
			Key.Put(Edit.Position.Column);
		}
		Key.Put(Edits.FollowNear);
		Key.Put(Edits.FollowTurn);
	}

	void PutStreetClass(FKey& Key, const FDreamCityStreetClass& Class)
	{
		Key.Put(Class.ForwardLanes);
		Key.Put(Class.BackwardLanes);
		Key.Put(Class.Median);
		Key.Put(Class.CornerRadius);
		Key.Put(Class.CrossingDepth);
		Key.Put(Class.PierSpacing);
		Key.Put(Class.Rank);
		Key.Put(Class.Parking);
		Key.Put(Class.bControlled);
		Key.Put(Class.bFoot);
		Key.Put(Class.Moving);
		Key.Put(Class.bBusLane);
		Key.Put(Class.bGuides);
		Key.Put(Class.Midblock);
		Key.Put(Class.Control);
		Key.Put(Class.Speed);
		Key.Put(Class.CentreLine);
		Key.Put(Class.LaneLine);
		Key.Put(Class.Shoulder);
		Key.Put(Class.BikeLane);
		Key.Put(Class.bDiamonds);
		Key.Put(Class.bJunctionPaving);
		Key.Put(Class.bChannelize);
		Key.Put(Class.Tactile);
		Key.Put(Class.bHumps);
		Key.Put(Class.bDirections);
		Key.Put(Class.NoParking);
		Key.Put(Class.KeepClear);
		Key.Put(Class.bCornerPosts);
	}

	void PutStreets(FKey& Key, const FDreamCityStreetSettings& Settings)
	{
		// A map is walked in no order that means anything: by name.
		TArray<FName> Names;
		Settings.Classes.GetKeys(Names);
		Names.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		Key.Put(Names.Num());
		for (const FName Name : Names)
		{
			Key.Put(Name);
			PutStreetClass(Key, Settings.Classes.FindChecked(Name));
		}
		PutStreetClass(Key, Settings.Default);
		Key.Put(Settings.bKeepRight);
		Key.Put(Settings.Kerb);
	}

	uint64 HashOf(const TArray<uint8>& Bytes)
	{
		return FXxHash64::HashBuffer(Bytes.GetData(), Bytes.Num()).Hash;
	}
}

void FDreamCityLayoutCache::BeginBuild()
{
	++Build;
	NetworksKept = 0;
	NetworksMade = 0;
	LayoutsKept = 0;
	LayoutsMade = 0;
	Levels.BeginBuild();
}

void FDreamCityLayoutCache::EndBuild()
{
	Levels.EndBuild();
	for (auto It = Networks.CreateIterator(); It; ++It)
	{
		if (It.Value().Build != Build)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Layouts.CreateIterator(); It; ++It)
	{
		if (It.Value().Build != Build)
		{
			It.RemoveCurrent();
		}
	}
}

int32 FDreamCityLayoutCache::Num() const
{
	return Networks.Num() + Layouts.Num();
}

FDreamCityNetworkResult FDreamCityLayoutCache::RoadNetwork(const TConstArrayView<FDreamCityRoad> Roads, const FDreamCityNetworkSettings& Settings, FDreamCityPCGRunner* Runner)
{
	using namespace DreamCityLayoutCachePrivate;

	DreamCityLayoutCachePrivate::FKey Key;
	PutRoads(Key, Roads);
	PutNetworkSettings(Key, Settings);
	const uint64 Hash = HashOf(Key.Bytes);
	if (TEntry<FDreamCityNetworkResult>* Found = Networks.Find(Hash))
	{
		if (Found->Key == Key.Bytes)
		{
			Found->Build = Build;
			++NetworksKept;
			return Found->Value;
		}
	}
	FDreamCityNetworkResult Made = DreamCity::BuildRoadNetwork(Roads, Settings, Runner, &Levels);
	++NetworksMade;
	if (Made.bCompleted)
	{
		TEntry<FDreamCityNetworkResult>& Entry = Networks.FindOrAdd(Hash);
		Entry.Key = MoveTemp(Key.Bytes);
		Entry.Value = Made;
		Entry.Build = Build;
	}
	return Made;
}

TArray<uint8> FDreamCityLayoutCache::LayoutKey(const FDreamCityLayoutInput& Input)
{
	using namespace DreamCityLayoutCachePrivate;

	DreamCityLayoutCachePrivate::FKey Key;
	PutRoads(Key, Input.Roads);
	FDreamCityNetworkSettings Network;
	Network.FuseTolerance = Input.FuseTolerance;
	Network.bRecordRecipes = Input.bRecordRecipes;
	PutNetworkSettings(Key, Network);
	PutPipeline(Key, Input.Pipeline);
	PutEdits(Key, Input.Edits);
	PutStreets(Key, Input.Streets);
	Key.Put(Input.bShapeStreets);
	Key.Put(Input.bMergeJunctions);
	return MoveTemp(Key.Bytes);
}

const FDreamCityLayoutPrefix* FDreamCityLayoutCache::FindLayout(const TArray<uint8>& Key)
{
	if (TEntry<FDreamCityLayoutPrefix>* Found = Layouts.Find(DreamCityLayoutCachePrivate::HashOf(Key)))
	{
		if (Found->Key == Key)
		{
			Found->Build = Build;
			++LayoutsKept;
			return &Found->Value;
		}
	}
	return nullptr;
}

void FDreamCityLayoutCache::KeepLayout(TArray<uint8>&& Key, FDreamCityLayoutPrefix&& Prefix)
{
	++LayoutsMade;
	TEntry<FDreamCityLayoutPrefix>& Entry = Layouts.FindOrAdd(DreamCityLayoutCachePrivate::HashOf(Key));
	Entry.Key = MoveTemp(Key);
	Entry.Value = MoveTemp(Prefix);
	Entry.Build = Build;
}
