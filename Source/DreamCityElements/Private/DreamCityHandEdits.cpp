// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityHandEdits.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityOverrides.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"

namespace DreamCityHandEditsPrivate
{
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube");

	/** The mesh a cell's pieces are baked with, as a package path: the box for slots drawn as boxes. */
	FString BakedMesh(const FDreamCityCellPieces& Pieces)
	{
		return Pieces.Mesh.IsEmpty() ? FString(BoxMesh) : Pieces.Mesh;
	}

	FString MeshOf(const UInstancedStaticMeshComponent& Component)
	{
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		return Mesh ? Mesh->GetOutermost()->GetName() : FString();
	}

	FString PackageOf(const FString& Path)
	{
		int32 Dot = INDEX_NONE;
		return Path.FindChar(TEXT('.'), Dot) ? Path.Left(Dot) : Path;
	}

	TArray<FTransform> InstancesOf(const UInstancedStaticMeshComponent& Component)
	{
		TArray<FTransform> Transforms;
		Transforms.SetNum(Component.GetInstanceCount());
		for (int32 Index = 0; Index < Transforms.Num(); ++Index)
		{
			Component.GetInstanceTransform(Index, Transforms[Index], true);
		}
		return Transforms;
	}

	/** Past this many pairs to compare, the middle of two runs is lined up piece by piece instead. */
	constexpr int64 MaxAlignment = 40'000'000;

	/**
	 * Which of the instances now each baked piece is: its index in Now, or INDEX_NONE where it was removed. An
	 * instanced mesh keeps its order as pieces go and come, so the two run side by side. What they share at either end
	 * is matched as it is; in between, the longest run of pieces still where they were baked anchors the rest, and
	 * between two anchors baked pieces and instances pair up in order -- moved -- the baked left over removed, the
	 * instances left over added.
	 */
	TArray<int32> Match(TConstArrayView<FTransform> Now, TConstArrayView<FTransform> Baked, const double Tolerance)
	{
		TArray<int32> NowOf;
		NowOf.Init(INDEX_NONE, Baked.Num());
		const auto Same = [&](const int32 Piece, const int32 Instance) { return Now[Instance].Equals(Baked[Piece], Tolerance); };

		int32 Head = 0;
		while (Head < Baked.Num() && Head < Now.Num() && Same(Head, Head))
		{
			NowOf[Head] = Head;
			++Head;
		}
		int32 BakedEnd = Baked.Num();
		int32 NowEnd = Now.Num();
		while (BakedEnd > Head && NowEnd > Head && Same(BakedEnd - 1, NowEnd - 1))
		{
			NowOf[--BakedEnd] = --NowEnd;
		}
		const int32 Rows = BakedEnd - Head;
		const int32 Columns = NowEnd - Head;
		if (Rows == 0 || Columns == 0)
		{
			return NowOf;
		}

		// The anchors: the longest common run, by dynamic programming over the middle.
		TArray<TPair<int32, int32>> Anchors;
		if (static_cast<int64>(Rows + 1) * (Columns + 1) <= MaxAlignment)
		{
			TArray<int32> Table;
			Table.SetNumZeroed((Rows + 1) * (Columns + 1));
			const auto At = [Columns](const int32 Row, const int32 Column) { return Row * (Columns + 1) + Column; };
			for (int32 Row = Rows - 1; Row >= 0; --Row)
			{
				for (int32 Column = Columns - 1; Column >= 0; --Column)
				{
					Table[At(Row, Column)] = Same(Head + Row, Head + Column)
						? Table[At(Row + 1, Column + 1)] + 1
						: FMath::Max(Table[At(Row + 1, Column)], Table[At(Row, Column + 1)]);
				}
			}
			for (int32 Row = 0, Column = 0; Row < Rows && Column < Columns;)
			{
				if (Same(Head + Row, Head + Column))
				{
					Anchors.Emplace(Head + Row++, Head + Column++);
				}
				else if (Table[At(Row + 1, Column)] >= Table[At(Row, Column + 1)])
				{
					++Row;
				}
				else
				{
					++Column;
				}
			}
		}
		Anchors.Emplace(BakedEnd, NowEnd);

		// Between anchors, pieces and instances pair up in order.
		int32 Piece = Head;
		int32 Instance = Head;
		for (const TPair<int32, int32>& Anchor : Anchors)
		{
			while (Piece < Anchor.Key && Instance < Anchor.Value)
			{
				NowOf[Piece++] = Instance++;
			}
			Piece = Anchor.Key;
			Instance = Anchor.Value;
			if (Piece < BakedEnd)
			{
				NowOf[Piece++] = Instance++;
			}
		}
		return NowOf;
	}
}

namespace DreamCity::HandEdits
{
	using namespace DreamCityHandEditsPrivate;

	TArray<FDreamCityHandEdit> Find(UWorld& World, const FString& CityPath, const double Tolerance)
	{
		TArray<FDreamCityHandEdit> Edits;
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			ADreamCityCellActor* Cell = *It;
			if (Cell->City != CityPath)
			{
				continue;
			}
			for (int32 PiecesIndex = 0; PiecesIndex < Cell->Pieces.Num(); ++PiecesIndex)
			{
				const FDreamCityCellPieces& Pieces = Cell->Pieces[PiecesIndex];
				if (!Pieces.Component)
				{
					continue;
				}
				const auto Edit = [&](const EDreamCityHandEdit Kind, const int32 Piece, const FTransform& Now)
				{
					FDreamCityHandEdit& Added = Edits.AddDefaulted_GetRef();
					Added.Cell = Cell;
					Added.Pieces = PiecesIndex;
					Added.Piece = Piece;
					Added.Kind = Kind;
					Added.Now = Now;
					if (Pieces.Baked.IsValidIndex(Piece))
					{
						Added.Baked = Pieces.Baked[Piece];
						Added.Instance = Pieces.Instances.IsValidIndex(Piece) ? Pieces.Instances[Piece] : FDreamCityId();
						Added.Lot = Pieces.Lots.IsValidIndex(Piece) ? Pieces.Lots[Piece] : FDreamCityId();
					}
					return &Added;
				};

				const TArray<FTransform> Now = InstancesOf(*Pieces.Component);
				const TArray<int32> NowOf = Match(Now, Pieces.Baked, Tolerance);
				const FString Mesh = MeshOf(*Pieces.Component);
				const bool bMeshChanged = Mesh != PackageOf(BakedMesh(Pieces));
				TBitArray<> Matched(false, Now.Num());
				for (int32 Piece = 0; Piece < Pieces.Baked.Num(); ++Piece)
				{
					if (NowOf[Piece] == INDEX_NONE)
					{
						Edit(EDreamCityHandEdit::Removed, Piece, Pieces.Baked[Piece]);
						continue;
					}
					Matched[NowOf[Piece]] = true;
					if (!Now[NowOf[Piece]].Equals(Pieces.Baked[Piece], Tolerance))
					{
						Edit(EDreamCityHandEdit::Moved, Piece, Now[NowOf[Piece]]);
					}
					if (bMeshChanged)
					{
						Edit(EDreamCityHandEdit::MeshChanged, Piece, Now[NowOf[Piece]])->Mesh = Mesh;
					}
				}
				for (int32 Extra = 0; Extra < Now.Num(); ++Extra)
				{
					if (!Matched[Extra])
					{
						Edit(EDreamCityHandEdit::Added, INDEX_NONE, Now[Extra]);
					}
				}
			}
		}
		return Edits;
	}

	int32 Adopt(const TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides)
	{
		Overrides.Modify();
		int32 Kept = 0;
		TSet<ADreamCityCellActor*> Cells;
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (Edit.Cell.IsValid())
			{
				Cells.Add(Edit.Cell.Get());
			}
			if (!Edit.Instance.IsValid() || Edit.Kind == EDreamCityHandEdit::Added)
			{
				continue;
			}
			FDreamCityInstanceOverride& Override = Overrides.FindOrAddInstance(Edit.Instance, Edit.Lot);
			switch (Edit.Kind)
			{
			case EDreamCityHandEdit::Moved:
				// The city grows it at Generated and baked it at Old * Generated; it should be at New * Generated = Now.
				Override.Offset = Edit.Now.GetRelativeTransform(Edit.Baked) * Override.Offset;
				break;
			case EDreamCityHandEdit::Removed:
				Override.bHidden = true;
				break;
			case EDreamCityHandEdit::MeshChanged:
				Override.Mesh = Edit.Mesh;
				break;
			default:
				break;
			}
			++Kept;
		}

		// What the cells hold now is what a bake with these overrides would put there: each instance that is a baked
		// piece is baked where it stands now, under its identity. An added one stays out, still an edit.
		for (ADreamCityCellActor* Cell : Cells)
		{
			Cell->Modify();
			for (FDreamCityCellPieces& Pieces : Cell->Pieces)
			{
				if (!Pieces.Component)
				{
					continue;
				}
				const TArray<FTransform> Now = InstancesOf(*Pieces.Component);
				const TArray<int32> NowOf = Match(Now, Pieces.Baked, 0.1);
				TArray<FDreamCityId> Instances;
				TArray<FDreamCityId> Lots;
				TArray<FTransform> Baked;
				TArray<FVector3f> Tints;
				for (int32 Piece = 0; Piece < NowOf.Num(); ++Piece)
				{
					if (NowOf[Piece] != INDEX_NONE)
					{
						Instances.Add(Pieces.Instances.IsValidIndex(Piece) ? Pieces.Instances[Piece] : FDreamCityId());
						Lots.Add(Pieces.Lots.IsValidIndex(Piece) ? Pieces.Lots[Piece] : FDreamCityId());
						Baked.Add(Now[NowOf[Piece]]);
						if (!Pieces.Tints.IsEmpty())
						{
							Tints.Add(Pieces.Tints.IsValidIndex(Piece) ? Pieces.Tints[Piece] : FVector3f::OneVector);
						}
					}
				}
				Pieces.Instances = MoveTemp(Instances);
				Pieces.Lots = MoveTemp(Lots);
				Pieces.Baked = MoveTemp(Baked);
				Pieces.Tints = MoveTemp(Tints);
				const FString Mesh = MeshOf(*Pieces.Component);
				if (Mesh != PackageOf(BakedMesh(Pieces)))
				{
					// A mesh given by hand is drawn with its own materials.
					Pieces.Mesh = Mesh;
					Pieces.Materials.Reset();
				}
			}
			Cell->MarkPackageDirty();
		}
		return Kept;
	}

	void Revert(const TConstArrayView<FDreamCityHandEdit> Edits)
	{
		TSet<ADreamCityCellActor*> Cells;
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (Edit.Cell.IsValid())
			{
				Cells.Add(Edit.Cell.Get());
			}
		}
		for (ADreamCityCellActor* Cell : Cells)
		{
			Cell->Modify();
			for (FDreamCityCellPieces& Pieces : Cell->Pieces)
			{
				if (!Pieces.Component)
				{
					continue;
				}
				Pieces.Component->Modify();
				if (MeshOf(*Pieces.Component) != PackageOf(BakedMesh(Pieces)))
				{
					const FString Path = BakedMesh(Pieces);
					Pieces.Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path))));
				}
				Pieces.Component->ClearInstances();
				Pieces.Component->AddInstances(Pieces.Baked, false, true);
				DreamCity::ApplyTints(*Pieces.Component, 0, Pieces.Tints);
			}
			Cell->MarkPackageDirty();
		}
	}

	void LetGo(const TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides)
	{
		Adopt(Edits, Overrides);
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (Edit.Lot.IsValid())
			{
				Overrides.FindOrAddLot(Edit.Lot).bDetached = true;
			}
		}
	}
}
