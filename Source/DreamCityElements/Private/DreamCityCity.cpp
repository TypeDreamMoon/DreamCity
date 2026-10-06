// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCity.h"

#include "DreamCityBlocks.h"
#include "DreamCityNoise.h"
#include "DreamCityPCGRunner.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/Optional.h"

namespace DreamCityCityPrivate
{
	double DistanceToPolyline(const FVector2D& Point, const TArray<FVector2D>& Line, const bool bClosed)
	{
		double Best = TNumericLimits<double>::Max();
		const int32 Segments = bClosed ? Line.Num() : Line.Num() - 1;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const FVector2D& A = Line[Index];
			const FVector2D& B = Line[(Index + 1) % Line.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Line.Num() == 1 ? FVector2D::Distance(Point, Line[0]) : Best;
	}

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return FMath::Abs(Sum * 0.5);
	}

	/** What a city's expressions measure: its noise field, its roads by class, its named lines and areas. */
	struct FMeasures
	{
		uint64 NoiseSeed = 0;
		TMap<FName, TArray<TArray<FVector2D>>> RoadsByClass;
		const TMap<FName, TArray<FVector2D>>* Areas = nullptr;

		void TakeRoads(const FDreamCityNetwork& Network)
		{
			RoadsByClass.Reset();
			for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
			{
				if (SubEdge.Layer != 0 || SubEdge.Width <= 0)
				{
					continue;
				}
				TArray<FVector2D>& Line = RoadsByClass.FindOrAdd(SubEdge.Class).AddDefaulted_GetRef();
				for (const FVector& Point : SubEdge.Points)
				{
					Line.Add(FVector2D(Point));
				}
			}
		}

		double DistanceTo(const FName Name, const FVector2D& Point) const
		{
			if (const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr)
			{
				return DistanceToPolyline(Point, *Area, true);
			}
			double Best = 1.0e12;
			if (const TArray<TArray<FVector2D>>* Roads = RoadsByClass.Find(Name))
			{
				for (const TArray<FVector2D>& Line : *Roads)
				{
					Best = FMath::Min(Best, DistanceToPolyline(Point, Line, false));
				}
			}
			return Best;
		}

		bool Inside(const FName Name, const FVector2D& Point) const
		{
			const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr;
			return Area && Area->Num() >= 3 && InRing(*Area, Point);
		}
	};

	/** A place zoning asks an expression about: a block, a patch or a lot. */
	struct FHost final : IDreamCityExprHost
	{
		const FMeasures& City;
		FVector2D Position;
		double BlockArea = 0;
		const FDreamCityLot* Lot = nullptr;
		FDreamCityRandom Stream;

		FHost(const FMeasures& InCity, const FVector2D& InPosition, const double InBlockArea, const FDreamCityLot* InLot, const uint64 Seed)
			: City(InCity)
			, Position(InPosition)
			, BlockArea(InBlockArea)
			, Lot(InLot)
			, Stream(Seed)
		{
		}

		virtual double Leaf(const FDreamCityExprNode& Node, TFunctionRef<double(int32)> Arg) override
		{
			switch (Node.Op)
			{
			case EDreamCityExprOp::BlockValue:
				if (Node.Name == TEXT("area"))
				{
					return BlockArea;
				}
				return Node.Name == TEXT("x") ? Position.X : (Node.Name == TEXT("y") ? Position.Y : 0.0);
			case EDreamCityExprOp::LotValue:
				return Lot ? Lot->Values.FindRef(Node.Name) : 0.0;
			case EDreamCityExprOp::Noise:
			{
				const double Scale = Arg(Node.A);
				const double Octaves = Node.B != INDEX_NONE ? Arg(Node.B) : 1.0;
				const double Seed = Node.C != INDEX_NONE ? Arg(Node.C) : 0.0;
				const uint64 FieldSeed = Seed == 0 ? City.NoiseSeed : DreamCity::SeedFor(City.NoiseSeed, FString::Printf(TEXT("%lld"), static_cast<int64>(Seed)));
				return FDreamCityNoise(FieldSeed).Sample(Position, Scale, FMath::Max(1, FMath::RoundToInt32(Octaves)));
			}
			case EDreamCityExprOp::Distance:
				return City.DistanceTo(Node.Name, Position);
			case EDreamCityExprOp::Inside:
				return City.Inside(Node.Name, Position) ? 1.0 : 0.0;
			default:
				return 0;
			}
		}

		virtual FDreamCityRandom& Random() override
		{
			return Stream;
		}
	};

	bool Holds(const TArray<FDreamCityExprNode>& Expressions, const int32 Where, FHost& Host)
	{
		return Where == INDEX_NONE || DreamCity::Evaluate(Expressions, Where, Host) != 0;
	}

	/** The block of Blocks most of Block's corners lie in, each pulled a tenth of the way to its centroid so none sits
	 *  on the road between two blocks. */
	int32 ContainingBlock(const TArray<FDreamCityBlock>& Blocks, const FDreamCityBlock& Block)
	{
		if (Block.Shape.IsEmpty())
		{
			return INDEX_NONE;
		}
		TMap<int32, int32> Votes;
		for (const FVector2D& Corner : Block.Shape[0].Outer.Points)
		{
			const FVector2D Probe = Corner + (Block.Centroid - Corner) * 0.1;
			for (int32 Index = 0; Index < Blocks.Num(); ++Index)
			{
				if (!Blocks[Index].Shape.IsEmpty() && InRing(Blocks[Index].Shape[0].Outer.Points, Probe))
				{
					++Votes.FindOrAdd(Index);
					break;
				}
			}
		}
		int32 Best = INDEX_NONE;
		int32 BestVotes = 0;
		for (const TPair<int32, int32>& Vote : Votes)
		{
			if (Vote.Value > BestVotes || (Vote.Value == BestVotes && Vote.Key < Best))
			{
				Best = Vote.Key;
				BestVotes = Vote.Value;
			}
		}
		return Best;
	}

	struct FPatchOf
	{
		FDreamCityPatch Patch;
		int32 Primary = INDEX_NONE;
		int32 District = INDEX_NONE;
	};
}

namespace DreamCity
{
	FDreamCityId DistrictId(const FDreamCityId& City, const FName Name)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::District, City).Text(Name.ToString()).Build();
	}

	FDreamCityLayout BuildCity(const FDreamCityDefinition& Definition, FDreamCityPCGRunner* Runner)
	{
		using namespace DreamCityCityPrivate;

		TOptional<FDreamCityPCGRunner> OwnRunner;
		if (!Runner)
		{
			OwnRunner.Emplace();
			Runner = &OwnRunner.GetValue();
		}
		const FDreamCityId City = CityId(Definition.City);
		const uint64 Root = SeedRoot(City, Definition.Seed);
		const TArray<FDreamCityExprNode>& Expressions = Definition.Expressions;

		// Road classes give the roads their cross-sections and the streets what they add.
		const auto ClassOf = [&Definition](const FName Name) { return Definition.Classes.FindByPredicate([Name](const FDreamCityRoadClass& Class) { return Class.Name == Name; }); };
		const auto Dress = [&ClassOf](FDreamCityRoad& Road)
		{
			if (const FDreamCityRoadClass* Class = Road.Kind == EDreamCityRoadKind::Road ? ClassOf(Road.Class) : nullptr)
			{
				Road.Width = Class->Width;
				Road.Sidewalk = Class->Sidewalk;
			}
		};
		const auto Laid = [&Dress](const FDreamCityFillRoad& Fill)
		{
			FDreamCityRoad Road;
			Road.ParentEdge = Fill.ParentEdge;
			Road.ParentRecipe = Fill.Recipe;
			Road.Class = Fill.Class;
			Road.Width = 800;
			Road.Sidewalk = 200;
			for (const FVector2D& Point : Fill.Points)
			{
				Road.Points.Add(FVector(Point, 0.0));
			}
			Dress(Road);
			return Road;
		};
		TArray<FDreamCityRoad> Roads = Definition.Roads;
		for (FDreamCityRoad& Road : Roads)
		{
			Dress(Road);
		}
		FDreamCityStreetSettings Streets;
		Streets.bKeepRight = Definition.bKeepRight;
		for (const FDreamCityRoadClass& Class : Definition.Classes)
		{
			Streets.Classes.Add(Class.Name, Class.Street);
		}

		const int32 NumDistricts = Definition.Districts.Num();
		TArray<FDreamCityId> Ids;
		TArray<uint64> Seeds;
		TArray<bool> bPatchOnly;
		bPatchOnly.Init(false, NumDistricts);
		for (int32 District = 0; District < NumDistricts; ++District)
		{
			Ids.Add(DistrictId(City, Definition.Districts[District].Name));
			Seeds.Add(SeedFor(Root, Ids.Last()));
			for (const int32 Patch : Definition.Districts[District].PatchDistricts)
			{
				if (Definition.Districts.IsValidIndex(Patch))
				{
					bPatchOnly[Patch] = true;
				}
			}
		}

		FMeasures Measures;
		Measures.NoiseSeed = SeedFor(Root, TEXT("noise"));
		Measures.Areas = &Definition.Areas;
		FDreamCityNetworkSettings NetworkSettings;
		NetworkSettings.FuseTolerance = Definition.FuseTolerance;

		// The primary blocks, and the district each one is.
		const FDreamCityNetworkResult Primary = BuildRoadNetwork(Roads, NetworkSettings, Runner);
		const FDreamCityBlocksResult PrimaryBlocks = FindBlocks(Primary.Network);
		Measures.TakeRoads(Primary.Network);
		TArray<int32> DistrictOfPrimary;
		for (const FDreamCityBlock& Block : PrimaryBlocks.Blocks)
		{
			int32& Chosen = DistrictOfPrimary.Add_GetRef(INDEX_NONE);
			for (int32 District = 0; District < NumDistricts && Chosen == INDEX_NONE; ++District)
			{
				FHost Host(Measures, Block.Centroid, Block.Area, nullptr, SeedFor(Root, Block.Id));
				if (!bPatchOnly[District] && Holds(Expressions, Definition.Districts[District].Where, Host))
				{
					Chosen = District;
				}
			}
		}

		// Each district's fill in its blocks; a patchwork's patches each choose a district of their own.
		const auto Fill = [&Laid](const FDreamCityFillRules& Rules, const FDreamCityFillFrame& Frame, TArray<FDreamCityRoad>& Out, FDreamCityFillResult* Patchwork)
		{
			FDreamCityFillResult Result;
			switch (Rules.Kind)
			{
			case EDreamCityFillKind::Grid:
				Result = FillGrid(Frame, Rules.Grid);
				break;
			case EDreamCityFillKind::Organic:
				Result = FillOrganic(Frame, Rules.Organic);
				break;
			case EDreamCityFillKind::Patchwork:
				Result = FillPatchwork(Frame, Rules.Patchwork);
				break;
			case EDreamCityFillKind::None:
				break;
			}
			for (const FDreamCityFillRoad& Road : Result.Roads)
			{
				Out.Add(Laid(Road));
			}
			if (Patchwork)
			{
				*Patchwork = MoveTemp(Result);
			}
		};
		TArray<FDreamCityRoad> Filled = Roads;
		TArray<FPatchOf> Patches;
		for (int32 Index = 0; Index < PrimaryBlocks.Blocks.Num(); ++Index)
		{
			const int32 District = DistrictOfPrimary[Index];
			if (District == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityDistrictRules& Rules = Definition.Districts[District];
			const FDreamCityBlock& Block = PrimaryBlocks.Blocks[Index];
			FDreamCityFillResult Patchwork;
			Fill(Rules.Fill, FillFrameOf(Primary.Network, Block, Ids[District], Seeds[District], Definition.bRecordRecipes), Filled, &Patchwork);
			for (const FDreamCityPatch& Patch : Patchwork.Patches)
			{
				FPatchOf& Of = Patches.AddDefaulted_GetRef();
				Of.Patch = Patch;
				Of.Primary = Index;
				Of.District = District;
				for (const int32 Candidate : Rules.PatchDistricts)
				{
					FHost Host(Measures, Patch.Site, RingArea(Patch.Polygon), nullptr, Patch.Seed);
					if (Definition.Districts.IsValidIndex(Candidate) && Holds(Expressions, Definition.Districts[Candidate].Where, Host))
					{
						Of.District = Candidate;
						break;
					}
				}
			}
		}

		// The blocks a patchwork made, each filled as its patch's district says.
		const auto PatchOf = [&Patches](const int32 PrimaryIndex, const FVector2D& Point) -> const FPatchOf*
		{
			const FPatchOf* Nearest = nullptr;
			for (const FPatchOf& Of : Patches)
			{
				if (Of.Primary == PrimaryIndex && (!Nearest || FVector2D::DistSquared(Point, Of.Patch.Site) < FVector2D::DistSquared(Point, Nearest->Patch.Site)))
				{
					Nearest = &Of;
				}
			}
			return Nearest;
		};
		if (!Patches.IsEmpty())
		{
			const FDreamCityNetworkResult Middle = BuildRoadNetwork(Filled, NetworkSettings, Runner);
			const FDreamCityBlocksResult MiddleBlocks = FindBlocks(Middle.Network);
			TArray<FDreamCityRoad> Streets2;
			for (const FDreamCityBlock& Block : MiddleBlocks.Blocks)
			{
				const FPatchOf* Of = PatchOf(ContainingBlock(PrimaryBlocks.Blocks, Block), Block.Centroid);
				if (Of && Of->District != DistrictOfPrimary[Of->Primary])
				{
					Fill(Definition.Districts[Of->District].Fill, FillFrameOf(Middle.Network, Block, Of->Patch.Id, Of->Patch.Seed, Definition.bRecordRecipes), Streets2, nullptr);
				}
			}
			Filled.Append(Streets2);
		}

		// The layout, every block cut by its district's rules; reserved blocks whole.
		FDreamCityLayoutInput Input;
		Input.City = Definition.City;
		Input.Seed = Definition.Seed;
		Input.Roads = MoveTemp(Filled);
		Input.Streets = Streets;
		Input.FuseTolerance = Definition.FuseTolerance;
		Input.bRecordRecipes = Definition.bRecordRecipes;
		TArray<int32> DistrictOfBlock;
		TArray<FName> ReservedFor;
		FDreamCityLayout Layout = BuildLayout(Input, [&](const FDreamCityLayout& Partial)
		{
			const int32 NumBlocks = Partial.Blocks.Num();
			DistrictOfBlock.Init(INDEX_NONE, NumBlocks);
			ReservedFor.Init(NAME_None, NumBlocks);
			for (int32 Index = 0; Index < NumBlocks; ++Index)
			{
				const FDreamCityBlock& Block = Partial.Blocks[Index];
				const int32 PrimaryIndex = ContainingBlock(PrimaryBlocks.Blocks, Block);
				if (PrimaryIndex == INDEX_NONE)
				{
					continue;
				}
				const FPatchOf* Of = PatchOf(PrimaryIndex, Block.Centroid);
				DistrictOfBlock[Index] = Of ? Of->District : DistrictOfPrimary[PrimaryIndex];
			}

			// Each district's reservations over its own blocks.
			Measures.TakeRoads(Partial.Network);
			for (int32 District = 0; District < NumDistricts; ++District)
			{
				const FDreamCityDistrictRules& Zone = Definition.Districts[District];
				if (Zone.Reserve.IsEmpty())
				{
					continue;
				}
				TArray<int32> Members;
				TArray<FDreamCityReserveCandidate> Candidates;
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					if (DistrictOfBlock[Index] != District)
					{
						continue;
					}
					const FDreamCityBlock& Block = Partial.Blocks[Index];
					Members.Add(Index);
					FDreamCityReserveCandidate& Candidate = Candidates.AddDefaulted_GetRef();
					Candidate.Block = Block.Id;
					Candidate.Area = Block.Area;
					for (int32 Reservation = 0; Reservation < Zone.Reserve.Num(); ++Reservation)
					{
						if (Zone.Reserve[Reservation].Count > 0)
						{
							const int32 Score = Zone.ReserveScores.IsValidIndex(Reservation) ? Zone.ReserveScores[Reservation] : INDEX_NONE;
							FHost Host(Measures, Block.Centroid, Block.Area, nullptr, SeedFor(Seeds[District], Block.Id));
							Candidate.Scores.Add(Score == INDEX_NONE ? 0.0 : Evaluate(Expressions, Score, Host));
						}
					}
				}
				const TArray<FName> Reserved = ReserveBlocks(Candidates, Zone.Reserve, Seeds[District]);
				for (int32 Member = 0; Member < Members.Num(); ++Member)
				{
					ReservedFor[Members[Member]] = Reserved[Member];
				}
			}

			TArray<FDreamCityLotRules> Rules;
			for (int32 Index = 0; Index < NumBlocks; ++Index)
			{
				const int32 District = DistrictOfBlock[Index];
				FDreamCityLotRules& BlockRules = Rules.Add_GetRef(District != INDEX_NONE ? Definition.Districts[District].Lots : FDreamCityLotRules());
				BlockRules.District = District != INDEX_NONE ? Ids[District] : FDreamCityId();
				BlockRules.bWhole = !ReservedFor[Index].IsNone();
			}
			return Rules;
		}, Runner);

		// Every lot's height and grammar; lots of no district are left open.
		Measures.TakeRoads(Layout.Network);
		Layout.Lots.RemoveAll([&Layout, &DistrictOfBlock](const FDreamCityLot& Lot)
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			return Block == INDEX_NONE || !DistrictOfBlock.IsValidIndex(Block) || DistrictOfBlock[Block] == INDEX_NONE;
		});
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			const FDreamCityDistrictRules& Rules = Definition.Districts[DistrictOfBlock[Block]];
			FVector2D Centroid = FVector2D::ZeroVector;
			for (const FVector2D& Point : Lot.Polygon)
			{
				Centroid += Point / FMath::Max(Lot.Polygon.Num(), 1);
			}
			if (!ReservedFor[Block].IsNone())
			{
				Lot.Grammar = ReservedFor[Block];
				Lot.Values.Add(LotValues::Reserved, 1.0);
			}
			else if (!Rules.Grammars.IsEmpty())
			{
				TArray<double> Weights;
				for (const TPair<FName, double>& Grammar : Rules.Grammars)
				{
					Weights.Add(Grammar.Value);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zoning/grammar")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Grammar = Pick != INDEX_NONE ? Rules.Grammars[Pick].Key : NAME_None;
			}
			if (Rules.Height != INDEX_NONE)
			{
				FHost Host(Measures, Centroid, Layout.Blocks[Block].Area, &Lot, SeedFor(Lot.Seed, TEXT("zoning/height")));
				Lot.Values.Add(LotValues::Height, Evaluate(Expressions, Rules.Height, Host));
			}
		}
		ResolvePartyTops(Layout.Lots);
		return Layout;
	}
}
