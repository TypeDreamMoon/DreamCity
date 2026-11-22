// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWords.h"

#include "Async/ParallelFor.h"
#include "DreamCityLettering.h"
#include "HAL/FileManager.h"
#include "Hash/CityHash.h"
#include "Materials/MaterialInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

namespace DreamCityWordsPrivate
{
	using namespace DreamCity::Words;

	/** Far enough that nothing in a cell is farther, squared. */
	constexpr float Far = 1.0e20f;

	/**
	 * The squared distance of each of N samples to the nearest of those whose F is 0, along a line: the lower envelope of
	 * parabolas rooted at each sample (Felzenszwalb and Huttenlocher, Distance Transforms of Sampled Functions).
	 */
	void Line(const float* F, float* D, const int32 N, int32* V, float* Z)
	{
		int32 K = 0;
		V[0] = 0;
		Z[0] = -Far;
		Z[1] = Far;
		for (int32 Q = 1; Q < N; ++Q)
		{
			float S = ((F[Q] + Q * Q) - (F[V[K]] + V[K] * V[K])) / (2.0f * Q - 2.0f * V[K]);
			while (S <= Z[K])
			{
				--K;
				S = ((F[Q] + Q * Q) - (F[V[K]] + V[K] * V[K])) / (2.0f * Q - 2.0f * V[K]);
			}
			++K;
			V[K] = Q;
			Z[K] = S;
			Z[K + 1] = Far;
		}
		K = 0;
		for (int32 Q = 0; Q < N; ++Q)
		{
			while (Z[K + 1] < Q)
			{
				++K;
			}
			D[Q] = (Q - V[K]) * (Q - V[K]) + F[V[K]];
		}
	}

	/** The squared distance of each sample of a grid W by H to the nearest whose Seed is set, exact: down the columns,
	 *  then along the rows. */
	TArray<float> Distances(const TArray<bool>& Seed, const int32 W, const int32 H)
	{
		TArray<float> Grid;
		Grid.SetNumUninitialized(W * H);
		for (int32 Index = 0; Index < W * H; ++Index)
		{
			Grid[Index] = Seed[Index] ? 0.0f : Far;
		}
		const int32 Most = FMath::Max(W, H);
		TArray<float> F;
		TArray<float> D;
		TArray<int32> V;
		TArray<float> Z;
		F.SetNumUninitialized(Most);
		D.SetNumUninitialized(Most);
		V.SetNumUninitialized(Most);
		Z.SetNumUninitialized(Most + 1);
		for (int32 X = 0; X < W; ++X)
		{
			for (int32 Y = 0; Y < H; ++Y)
			{
				F[Y] = Grid[Y * W + X];
			}
			Line(F.GetData(), D.GetData(), H, V.GetData(), Z.GetData());
			for (int32 Y = 0; Y < H; ++Y)
			{
				Grid[Y * W + X] = D[Y];
			}
		}
		for (int32 Y = 0; Y < H; ++Y)
		{
			Line(Grid.GetData() + Y * W, D.GetData(), W, V.GetData(), Z.GetData());
			FMemory::Memcpy(Grid.GetData() + Y * W, D.GetData(), W * sizeof(float));
		}
		return Grid;
	}

	/** Which samples of a grid W by H an outline fills -- its rings in ShapeSign's units, the grid's middle at the origin, Y
	 *  up, a sample PerUnit to the unit -- each sample at its middle, where the rings wind round it: row by row, where each
	 *  piece of a ring crosses the row, from its lower end to just short of its upper one. */
	TArray<bool> Covered(TConstArrayView<TArray<FVector2D>> Rings, const int32 W, const int32 H, const double PerUnit)
	{
		TArray<bool> Inside;
		Inside.SetNumZeroed(W * H);
		const auto ToGrid = [W, H, PerUnit](const FVector2D& At) { return FVector2D(At.X * PerUnit + W * 0.5, H * 0.5 - At.Y * PerUnit); };
		// Each row's crossings: where along it, and which way the ring winds there.
		TArray<TArray<TPair<double, int32>>> Rows;
		Rows.SetNum(H);
		for (const TArray<FVector2D>& Ring : Rings)
		{
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D A = ToGrid(Ring[Index]);
				const FVector2D B = ToGrid(Ring[(Index + 1) % Ring.Num()]);
				if (A.Y == B.Y)
				{
					continue;
				}
				const double Low = FMath::Min(A.Y, B.Y);
				const double High = FMath::Max(A.Y, B.Y);
				const int32 First = FMath::Max(FMath::CeilToInt32(Low - 0.5), 0);
				const int32 Last = FMath::Min(FMath::CeilToInt32(High - 0.5) - 1, H - 1);
				const int32 Way = B.Y > A.Y ? 1 : -1;
				for (int32 Y = First; Y <= Last; ++Y)
				{
					const double T = (Y + 0.5 - A.Y) / (B.Y - A.Y);
					Rows[Y].Emplace(A.X + T * (B.X - A.X), Way);
				}
			}
		}
		for (int32 Y = 0; Y < H; ++Y)
		{
			TArray<TPair<double, int32>>& Crossings = Rows[Y];
			Crossings.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
			int32 Winding = 0;
			for (int32 Index = 0; Index + 1 < Crossings.Num(); ++Index)
			{
				Winding += Crossings[Index].Value;
				if (Winding == 0)
				{
					continue;
				}
				// The samples whose middles lie from this crossing to just short of the next.
				const int32 From = FMath::Max(FMath::CeilToInt32(Crossings[Index].Key - 0.5), 0);
				const int32 To = FMath::Min(FMath::CeilToInt32(Crossings[Index + 1].Key - 0.5) - 1, W - 1);
				for (int32 X = From; X <= To; ++X)
				{
					Inside[Y * W + X] = true;
				}
			}
		}
		return Inside;
	}

	/** The line a word along a line is written by among Shaped, or none. */
	const FDreamCityShapedLine* LineOf(const FWord& Word, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		return Word.bUpright ? nullptr : FindShaped(Shaped, Word.Text, Word.Font);
	}

	/** A word's glyphs as ShapeSign writes it in its cell's box, Box -- by its line among Shaped where it has one -- its
	 *  triangles; false where its face cannot be read. */
	bool Glyphs(const FWord& Word, const FVector2D& Box, TArray<FVector2D>& OutCorners, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		return DreamCity::Lettering::ShapeSign(Word.Text, Word.Font, Box.X, Box.Y, OutCorners, nullptr, LineOf(Word, Shaped));
	}

	/** The same glyphs as their outlines, their curves drawn finely (ShapeSignOutline): what its cell's texels are drawn from. */
	bool Outline(const FWord& Word, const FVector2D& Box, TArray<TArray<FVector2D>>& OutRings, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		return DreamCity::Lettering::ShapeSignOutline(Word.Text, Word.Font, Box.X, Box.Y, OutRings, nullptr, LineOf(Word, Shaped));
	}

	/** How far a word along a line in a file face moves the pen, ems, what its cell is as wide as; 0 for every other word. */
	double AdvanceOfWord(const FWord& Word, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		return !Word.bUpright && DreamCity::Lettering::IsFileFace(Word.Font) ? DreamCity::Lettering::AdvanceOf(Word.Text, Word.Font, LineOf(Word, Shaped)) : 0.0;
	}

	/** The share of a box W by H, in ShapeSign's units, its middle at the origin, an outline fills, a sample a unit. */
	float InkOf(TConstArrayView<TArray<FVector2D>> Rings, const int32 W, const int32 H)
	{
		const TArray<bool> Inside = Covered(Rings, W, H, 1.0);
		int32 Count = 0;
		for (const bool bInside : Inside)
		{
			Count += bInside ? 1 : 0;
		}
		return Inside.IsEmpty() ? 0.0f : static_cast<float>(Count) / Inside.Num();
	}

	/** A word's texels, the cell W by H as it lies in the atlas, row by row. */
	TArray<uint8> DrawCell(TConstArrayView<TArray<FVector2D>> Rings, const int32 W, const int32 H)
	{
		const int32 FineW = W * Fine;
		const int32 FineH = H * Fine;
		const TArray<bool> Inside = Covered(Rings, FineW, FineH, Fine);
		TArray<bool> Outside;
		Outside.SetNumUninitialized(Inside.Num());
		bool bAny = false;
		for (int32 Index = 0; Index < Inside.Num(); ++Index)
		{
			Outside[Index] = !Inside[Index];
			bAny |= Inside[Index];
		}
		TArray<uint8> Texels;
		Texels.SetNumZeroed(W * H);
		if (!bAny)
		{
			return Texels;
		}
		const TArray<float> ToInside = Distances(Inside, FineW, FineH);
		const TArray<float> ToOutside = Distances(Outside, FineW, FineH);
		// The signed distance of each fine sample from the edge between, half a sample from either side's, plus inside;
		// a texel the mean of its fine ones, in texels.
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				double Sum = 0.0;
				for (int32 SY = 0; SY < Fine; ++SY)
				{
					for (int32 SX = 0; SX < Fine; ++SX)
					{
						const int32 Index = (Y * Fine + SY) * FineW + X * Fine + SX;
						Sum += Inside[Index] ? FMath::Sqrt(ToOutside[Index]) - 0.5 : 0.5 - FMath::Sqrt(ToInside[Index]);
					}
				}
				const double Distance = Sum / (Fine * Fine) / Fine;
				Texels[Y * W + X] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32((0.5 + Distance / (2.0 * Spread)) * 255.0), 0, 255));
			}
		}
		return Texels;
	}

	/** Where each word goes on a grid Width by Height of Short squares, in order, each at the first place its cell -- its box
	 *  among Boxes -- fits: along a line four squares wide on every fourth column, a wider one on any, upright as many high as
	 *  its box; INDEX_NONE where none is left. */
	TArray<FIntPoint> Place(TConstArrayView<FWord> Words, TConstArrayView<FVector2D> Boxes, const int32 Height)
	{
		const int32 Columns = Width / Short;
		const int32 Rows = Height / Short;
		const int32 Span = Long / Short;
		TArray<bool> Taken;
		Taken.SetNumZeroed(Columns * Rows);
		TArray<FIntPoint> Out;
		for (int32 Index = 0; Index < Words.Num(); ++Index)
		{
			const FWord& Word = Words[Index];
			const FIntPoint Cell(FMath::RoundToInt32(Boxes[Index].X) / Short, FMath::RoundToInt32(Boxes[Index].Y) / Short);
			const int32 Step = Word.bUpright || Cell.X != Span ? 1 : Span;
			FIntPoint Found(INDEX_NONE, INDEX_NONE);
			for (int32 Row = 0; Row + Cell.Y <= Rows && Found.X == INDEX_NONE; ++Row)
			{
				for (int32 Column = 0; Column + Cell.X <= Columns && Found.X == INDEX_NONE; Column += Step)
				{
					bool bFree = true;
					for (int32 Y = Row; Y < Row + Cell.Y && bFree; ++Y)
					{
						for (int32 X = Column; X < Column + Cell.X && bFree; ++X)
						{
							bFree = !Taken[Y * Columns + X];
						}
					}
					if (bFree)
					{
						Found = FIntPoint(Column, Row);
						for (int32 Y = Row; Y < Row + Cell.Y; ++Y)
						{
							for (int32 X = Column; X < Column + Cell.X; ++X)
							{
								Taken[Y * Columns + X] = true;
							}
						}
					}
				}
			}
			Out.Add(Found);
		}
		return Out;
	}

	/** Hash on, with a line as the engine shaped it: its glyphs, where each stands, and its advance. */
	uint64 Print(const FDreamCityShapedLine& Line, uint64 Hash)
	{
		for (const FDreamCityShapedGlyph& Glyph : Line.Glyphs)
		{
			const int32 Values[] = { Glyph.Glyph, Glyph.bFallback ? 1 : 0 };
			Hash = CityHash64WithSeed(reinterpret_cast<const char*>(Values), sizeof(Values), Hash);
			Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Glyph.At), sizeof(Glyph.At), Hash);
		}
		return CityHash64WithSeed(reinterpret_cast<const char*>(&Line.Advance), sizeof(Line.Advance), Hash);
	}

	/** A face's file as it is now: its bytes' hash, read once while its file's time stands. */
	uint64 FaceHash(const FString& Font)
	{
		static FCriticalSection Lock;
		static TMap<FString, TPair<FDateTime, uint64>> Known;
		const FString Full = FPaths::ConvertRelativePathToFull(DreamCity::Lettering::FontFileOf(Font));
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Full);
		FScopeLock Locked(&Lock);
		if (const TPair<FDateTime, uint64>* Found = Known.Find(Full); Found && Found->Key == Stamp)
		{
			return Found->Value;
		}
		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *Full, FILEREAD_Silent);
		const uint64 Hash = CityHash64(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num());
		Known.Add(Full, { Stamp, Hash });
		return Hash;
	}

	/** A city's own children of Materials, each "<City><Infix><its name>" beside the city's asset -- "_2", "_3" after a name an
	 *  earlier one took -- sorted by material. None for a city of no package. */
	TArray<FDreamCityWordMaterial> ChildrenOf(const FString& City, const TCHAR* Infix, const TConstArrayView<FString> Materials)
	{
		TArray<FDreamCityWordMaterial> Out;
		if (City.IsEmpty())
		{
			return Out;
		}
		TArray<FString> Sorted(Materials);
		Sorted.Sort();
		TSet<FString> Taken;
		for (const FString& Material : Sorted)
		{
			if (Material.IsEmpty() || Out.ContainsByPredicate([&Material](const FDreamCityWordMaterial& Each) { return Each.Material == Material; }))
			{
				continue;
			}
			const FString Base = City + Infix + FPackageName::GetShortName(FPackageName::ObjectPathToPackageName(Material));
			FString Child = Base;
			for (int32 Next = 2; Taken.Contains(Child); ++Next)
			{
				Child = FString::Printf(TEXT("%s_%d"), *Base, Next);
			}
			Taken.Add(Child);
			Out.Add({ Material, Child });
		}
		return Out;
	}
}

namespace DreamCity::Words
{
	const FDreamCityShapedLine* FindShaped(const TConstArrayView<FDreamCityShapedLine> Shaped, const FString& Text, const FString& Font)
	{
		using namespace DreamCityWordsPrivate;
		if (Shaped.IsEmpty())
		{
			return nullptr;
		}
		const FString Line = Text.TrimStartAndEnd();
		return Shaped.FindByPredicate([&Line, &Font](const FDreamCityShapedLine& Each)
		{
			return Each.Text.Equals(Line, ESearchCase::CaseSensitive) && Each.Font.Equals(Font, ESearchCase::CaseSensitive);
		});
	}

	const FDreamCityWordCell* Find(const TConstArrayView<FDreamCityWordCell> Cells, const FWord& Word)
	{
		return Cells.FindByPredicate([&Word](const FDreamCityWordCell& Cell)
		{
			return Cell.bUpright == Word.bUpright && Cell.Text.Equals(Word.Text, ESearchCase::CaseSensitive) && Cell.Font.Equals(Word.Font, ESearchCase::CaseSensitive);
		});
	}

	TArray<FDreamCityWordMaterial> MaterialsOf(const FString& City, const TConstArrayView<FString> Materials)
	{
		return DreamCityWordsPrivate::ChildrenOf(City, TEXT("_Words_"), Materials);
	}

	TArray<FDreamCityWordMaterial> PlateMaterialsOf(const FString& City, const TConstArrayView<FString> Materials)
	{
		return DreamCityWordsPrivate::ChildrenOf(City, *(FString(PlatesSuffix) + TEXT("_")), Materials);
	}

	TArray<FDreamCityWordMaterial> MaterialsOf(const FString& City, const TConstArrayView<FDreamCityWordMaterial> Wanted)
	{
		using namespace DreamCityWordsPrivate;
		TArray<FDreamCityWordMaterial> Out;
		if (City.IsEmpty())
		{
			return Out;
		}
		TArray<FDreamCityWordMaterial> Sorted;
		for (const FDreamCityWordMaterial& Each : Wanted)
		{
			if (!Each.Material.IsEmpty() && !Sorted.ContainsByPredicate([&Each](const FDreamCityWordMaterial& Other)
			{
				return Other.Material == Each.Material && Other.Bolden == Each.Bolden && Other.bNear == Each.bNear;
			}))
			{
				Sorted.Add(Each);
			}
		}
		Sorted.Sort([](const FDreamCityWordMaterial& A, const FDreamCityWordMaterial& B)
		{
			return A.Material != B.Material ? A.Material < B.Material : A.Bolden != B.Bolden ? A.Bolden < B.Bolden : !A.bNear && B.bNear;
		});
		TSet<FString> Taken;
		for (const FDreamCityWordMaterial& Each : Sorted)
		{
			FString Base = City + TEXT("_Words_") + FPackageName::GetShortName(FPackageName::ObjectPathToPackageName(Each.Material));
			if (Each.Bolden >= 0.0f)
			{
				Base += FString::Printf(TEXT("_B%d"), FMath::RoundToInt32(Each.Bolden * 1000.0f));
			}
			if (Each.bNear)
			{
				Base += TEXT("_Near");
			}
			FString Child = Base;
			for (int32 Next = 2; Taken.Contains(Child); ++Next)
			{
				Child = FString::Printf(TEXT("%s_%d"), *Base, Next);
			}
			Taken.Add(Child);
			FDreamCityWordMaterial& Made = Out.AddDefaulted_GetRef();
			Made.Material = Each.Material;
			Made.Words = Child;
			Made.Bolden = Each.Bolden;
			Made.bNear = Each.bNear;
		}
		return Out;
	}

	const FString& MaterialFor(const TConstArrayView<FDreamCityWordMaterial> Materials, const FString& Material, const float Bold, const bool bNear)
	{
		const FDreamCityWordMaterial* Found = Materials.FindByPredicate([&Material, Bold, bNear](const FDreamCityWordMaterial& Each)
		{
			return Each.Material == Material && Each.Bolden == Bold && Each.bNear == bNear;
		});
		// One only far it has no child for, its child drawing at any distance: never Material, which reads no atlas.
		return Found ? Found->Words : bNear ? MaterialFor(Materials, Material, Bold, false) : Material;
	}

	bool CastsNoShadow(const UMaterialInterface* Material)
	{
		for (int32 Depth = 0; Material && Depth < 16; ++Depth)
		{
			const FString Package = Material->GetOutermost()->GetName();
			if (Package == PrintMaterial || Package == PrintLitMaterial || Package == ChalkMaterial)
			{
				return true;
			}
			const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
			Material = Instance ? Instance->Parent.Get() : nullptr;
		}
		return false;
	}

	float BoldenOf(const FDreamCityWordCell& Cell)
	{
		if (!Lettering::IsFileFace(Cell.Font))
		{
			return -1.0f;
		}
		// Mostly of the scripts whose characters are an em of close strokes each.
		int32 Dense = 0;
		int32 All = 0;
		for (const TCHAR Char : Cell.Text)
		{
			if (FChar::IsWhitespace(Char))
			{
				continue;
			}
			++All;
			const uint32 Code = static_cast<uint32>(Char);
			Dense += (Code >= 0x2E80 && Code <= 0x9FFF) || (Code >= 0xAC00 && Code <= 0xD7AF) || (Code >= 0xF900 && Code <= 0xFAFF) || (Code >= 0xFF00 && Code <= 0xFFEF) ? 1 : 0;
		}
		if (All == 0 || Dense * 2 <= All)
		{
			return -1.0f;
		}
		const FVector2D Box = CellBox(Cell);
		const double Em = Lettering::SignEm(Cell.bUpright, Lettering::CharactersOf(Cell.Text.TrimStartAndEnd()), Cell.Advance, Box.X, Box.Y);
		const double Share = FMath::Clamp(FMath::RoundToDouble(FMath::Clamp((Em - FinestEm) / (BoldEm - FinestEm), 0.0, 1.0) * 4.0) / 4.0, LeastBoldShare, 1.0);
		return Share >= 1.0 ? -1.0f : static_cast<float>(Bolden * Share);
	}

	FVector2D CellBox(const bool bUpright, const FString& Text, const double Advance)
	{
		if (!bUpright)
		{
			if (Advance <= 0.0)
			{
				return FVector2D(Long, Short);
			}
			// A file face's word an em LineTexels wide: as wide as that and its margins, in steps of Short.
			const int32 Needed = FMath::CeilToInt32(Advance * LineTexels / (1.0 - 2.0 * Lettering::SignMargin));
			return FVector2D(FMath::Clamp(FMath::DivideAndRoundUp(Needed, Short) * Short, Long, MostWide), Short);
		}
		const int32 Characters = Lettering::CharactersOf(Text.TrimStartAndEnd());
		const int32 High = FMath::Clamp(FMath::DivideAndRoundUp(Characters * LineTexels, Short) * Short, Long, MostLong);
		return FVector2D(Short, High);
	}

	FVector2D CellBox(const FDreamCityWordCell& Cell)
	{
		return CellBox(Cell.bUpright, Cell.Text, Cell.Advance);
	}

	double ScaleOnFace(const FDreamCityWordCell& Cell, const FVector2D& Face)
	{
		const FVector2D Box = CellBox(Cell);
		const int32 Characters = Lettering::CharactersOf(Cell.Text.TrimStartAndEnd());
		const double InBox = Lettering::SignEm(Cell.bUpright, Characters, Cell.Advance, Box.X, Box.Y);
		return InBox > 0.0 ? Lettering::SignEm(Cell.bUpright, Characters, Cell.Advance, Face.X, Face.Y) / InBox : 0.0;
	}

	bool FitsACell(const FWord& Word)
	{
		return !Word.bUpright || Lettering::CharactersOf(Word.Text.TrimStartAndEnd()) * LineTexels <= MostLong;
	}

	double InkArea(const FDreamCityWordCell& Cell, const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> Local)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			Area += 0.5 * FVector::CrossProduct(Corners[Index + 1] - Corners[Index], Corners[Index + 2] - Corners[Index]).Size();
		}
		FBox2D Shown(ForceInit);
		for (const FVector2D& At : Local)
		{
			Shown += At;
		}
		const double Share = Shown.bIsValid ? Shown.GetSize().X * Shown.GetSize().Y : 0.0;
		return Share > UE_DOUBLE_SMALL_NUMBER ? Area / Share * Cell.Ink : 0.0;
	}

	FAtlas Lay(const TConstArrayView<FWord> Words, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		using namespace DreamCityWordsPrivate;
		// Each word once, along a line first, each sorted; those whose face cannot be read left out.
		TArray<FWord> Order;
		TMap<FWord, TPair<FVector2f, float>> Extents;
		TMap<FWord, double> Advances;
		bool bFileFaces = false;
		for (const FWord& Word : Words)
		{
			if (Extents.Contains(Word))
			{
				continue;
			}
			// A file face's word along a line as wide as its advance; its extent the triangles', which a face measures its own
			// by (ScaleOf); its ink its outline's, as its texels draw it.
			// As its cell keeps it, so its box is the same laid and read back.
			const double Advance = static_cast<float>(AdvanceOfWord(Word, Shaped));
			const FVector2D Box = CellBox(Word.bUpright, Word.Text, Advance);
			TArray<FVector2D> Corners;
			TArray<TArray<FVector2D>> Rings;
			if (!Glyphs(Word, Box, Corners, Shaped) || !Outline(Word, Box, Rings, Shaped))
			{
				continue;
			}
			FBox2D Bounds(ForceInit);
			for (const FVector2D& Corner : Corners)
			{
				Bounds += Corner;
			}
			Extents.Add(Word, { Bounds.bIsValid ? FVector2f(Bounds.GetSize()) : FVector2f::ZeroVector,
				InkOf(Rings, FMath::RoundToInt32(Box.X), FMath::RoundToInt32(Box.Y)) });
			Advances.Add(Word, Advance);
			bFileFaces |= Lettering::IsFileFace(Word.Font);
			Order.Add(Word);
		}
		Order.Sort([](const FWord& A, const FWord& B)
		{
			if (A.bUpright != B.bUpright)
			{
				return !A.bUpright;
			}
			const int32 ByText = A.Text.Compare(B.Text, ESearchCase::CaseSensitive);
			return ByText != 0 ? ByText < 0 : A.Font.Compare(B.Font, ESearchCase::CaseSensitive) < 0;
		});

		FAtlas Out;
		Out.Width = Width;
		Out.Height = FirstHeight;
		Out.Shaped = Shaped;
		// What no cell holds, an upright word of too many characters, left first: written as triangles.
		for (int32 Index = Order.Num() - 1; Index >= 0; --Index)
		{
			if (!FitsACell(Order[Index]))
			{
				Out.Left.Insert(Order[Index], 0);
				Order.RemoveAt(Index);
			}
		}
		TArray<FVector2D> Boxes;
		for (const FWord& Word : Order)
		{
			Boxes.Add(CellBox(Word.bUpright, Word.Text, Advances.FindChecked(Word)));
		}
		// As high as holds them all: the first height, then the most, then -- a city that writes in a file face, whose words
		// are never written as triangles -- higher yet.
		TArray<FIntPoint> Places = Place(Order, Boxes, FirstHeight);
		for (const int32 Higher : { MostHeight, MostFileHeight })
		{
			if (!Places.ContainsByPredicate([](const FIntPoint& At) { return At.X == INDEX_NONE; }) || (Higher == MostFileHeight && !bFileFaces))
			{
				break;
			}
			Out.Height = Higher;
			Places = Place(Order, Boxes, Higher);
		}
		for (int32 Index = 0; Index < Order.Num(); ++Index)
		{
			const FWord& Word = Order[Index];
			if (Places[Index].X == INDEX_NONE)
			{
				Out.Left.Add(Word);
				continue;
			}
			const FVector2D Box = Boxes[Index];
			FDreamCityWordCell& Cell = Out.Cells.AddDefaulted_GetRef();
			Cell.Text = Word.Text;
			Cell.Font = Word.Font;
			Cell.bUpright = Word.bUpright;
			Cell.Extent = Extents.FindChecked(Word).Key;
			Cell.Ink = Extents.FindChecked(Word).Value;
			Cell.Advance = static_cast<float>(Advances.FindChecked(Word));
			const FIntPoint Corner = Places[Index] * Short;
			Cell.Origin = FVector2f(static_cast<float>(Corner.X) / Out.Width, static_cast<float>(Corner.Y) / Out.Height);
			Cell.Size = FVector2f(static_cast<float>(Box.X) / Out.Width, static_cast<float>(Box.Y) / Out.Height);
		}
		return Out;
	}

	void Draw(FAtlas& Atlas)
	{
		using namespace DreamCityWordsPrivate;
		Atlas.Texels.Reset();
		Atlas.Texels.SetNumZeroed(Atlas.Width * Atlas.Height);
		// Each word's outline again, then each cell drawn apart from the others, into its own texels: the same whatever runs them.
		TArray<TArray<TArray<FVector2D>>> Shapes;
		Shapes.SetNum(Atlas.Cells.Num());
		for (int32 Index = 0; Index < Atlas.Cells.Num(); ++Index)
		{
			const FDreamCityWordCell& Cell = Atlas.Cells[Index];
			Outline(FWord{ Cell.Text, Cell.Font, Cell.bUpright }, CellBox(Cell), Shapes[Index], Atlas.Shaped);
		}
		ParallelFor(Atlas.Cells.Num(), [&Atlas, &Shapes](const int32 Index)
		{
			const FDreamCityWordCell& Cell = Atlas.Cells[Index];
			const FIntPoint Box(FMath::RoundToInt32(Cell.Size.X * Atlas.Width), FMath::RoundToInt32(Cell.Size.Y * Atlas.Height));
			const FIntPoint Corner(FMath::RoundToInt32(Cell.Origin.X * Atlas.Width), FMath::RoundToInt32(Cell.Origin.Y * Atlas.Height));
			const TArray<uint8> Texels = DrawCell(Shapes[Index], Box.X, Box.Y);
			for (int32 Y = 0; Y < Box.Y; ++Y)
			{
				FMemory::Memcpy(Atlas.Texels.GetData() + (Corner.Y + Y) * Atlas.Width + Corner.X, Texels.GetData() + Y * Box.X, Box.X);
			}
		});
	}

	FAtlas MakeAtlas(const TConstArrayView<FWord> Words, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		using namespace DreamCityWordsPrivate;
		FAtlas Out = Lay(Words, Shaped);
		Draw(Out);
		return Out;
	}

	double ScaleOf(const FDreamCityWordCell& Cell, const TConstArrayView<FVector2D> Glyphs)
	{
		using namespace DreamCityWordsPrivate;
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Corner : Glyphs)
		{
			Bounds += Corner;
		}
		if (!Bounds.bIsValid)
		{
			return 0.0;
		}
		// By its longer side, the one known the finer.
		const FVector2D Size = Bounds.GetSize();
		return Cell.Extent.X >= Cell.Extent.Y ? (Cell.Extent.X > 0.0f ? Size.X / Cell.Extent.X : 0.0) : Size.Y / Cell.Extent.Y;
	}

	FVector2f LocalAt(const FDreamCityWordCell& Cell, const double Scale, const FVector2D& Middle, const FVector2D& At)
	{
		const FVector2D Box = CellBox(Cell);
		const FVector2D In = Scale > 0.0 ? (At - Middle) / Scale : FVector2D(-Box.X, Box.Y);
		return FVector2f(static_cast<float>((In.X + Box.X * 0.5) / Box.X), static_cast<float>((Box.Y * 0.5 - In.Y) / Box.Y));
	}

	uint64 Fingerprint(const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		using namespace DreamCityWordsPrivate;
		uint64 Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Drawer), sizeof(Drawer), static_cast<uint64>(Long * 31 + Short * 7 + Spread * 3 + Fine));
		// The default face too, which writes what a word's own face lacks.
		TSet<FString> Faces;
		if (!Cells.IsEmpty())
		{
			Faces.Add(Lettering::DefaultFont());
		}
		for (const FDreamCityWordCell& Cell : Cells)
		{
			// A file face's advance too, which its cell is as wide as: none for every other word, its line as it was.
			FString Line = FString::Printf(TEXT("%s|%s|%d|%g,%g|%g,%g|%g,%g"), *Cell.Text, *Cell.Font, Cell.bUpright ? 1 : 0, Cell.Extent.X, Cell.Extent.Y,
				Cell.Origin.X, Cell.Origin.Y, Cell.Size.X, Cell.Size.Y);
			if (Cell.Advance > 0.0f)
			{
				Line += FString::Printf(TEXT("|%g"), Cell.Advance);
			}
			const FTCHARToUTF8 Utf8(*Line);
			Hash = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), Hash);
			Faces.Add(Cell.Font);
			if (const FDreamCityShapedLine* Written = LineOf(FWord{ Cell.Text, Cell.Font, Cell.bUpright }, Shaped))
			{
				Hash = Print(*Written, Hash);
			}
		}
		TArray<FString> Sorted = Faces.Array();
		Sorted.Sort();
		for (const FString& Face : Sorted)
		{
			const uint64 Bytes = FaceHash(Face);
			Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Bytes), sizeof(Bytes), Hash);
		}
		return Hash;
	}

	FPlateAtlas LayPlates(const TConstArrayView<FString> Texts)
	{
		const FString Face = Lettering::DefaultFont();
		// Each character once, sorted as their units run: the digits, then the letters, then the rest.
		TSet<FString> Seen;
		TArray<FString> Characters;
		for (const FString& Text : Texts)
		{
			for (const FString& Character : Lettering::CharactersIn(Text.TrimStartAndEnd()))
			{
				if (!Seen.Contains(Character))
				{
					Seen.Add(Character);
					Characters.Add(Character);
				}
			}
		}
		Characters.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });

		FPlateAtlas Out;
		Out.Width = PlateWidth;
		int32 Cells = 0;
		for (const FString& Character : Characters)
		{
			const double Advance = Lettering::CharacterAdvance(Character, Face);
			if (Advance <= 0.0)
			{
				continue;
			}
			const bool bSpace = FChar::IsWhitespace(Character[0]);
			if (!bSpace && Cells == MostPlateGlyphs)
			{
				Out.Left.Add(Character);
				continue;
			}
			FDreamCityPlateGlyph& Glyph = Out.Glyphs.AddDefaulted_GetRef();
			Glyph.Character = Character;
			Glyph.Advance = static_cast<float>(Advance);
			Glyph.Em = static_cast<float>(Lettering::SignEm(/*bUpright=*/false, 1, Advance, PlateCell, PlateCell));
			Cells += bSpace ? 0 : 1;
		}
		// As high as holds them, in rows of cells from the top.
		const int32 Columns = PlateWidth / PlateCell;
		Out.Height = FMath::Clamp(static_cast<int32>(FMath::RoundUpToPowerOfTwo(static_cast<uint32>(FMath::DivideAndRoundUp(FMath::Max(Cells, 1), Columns) * PlateCell))),
			PlateCell, MostPlateHeight);
		int32 Next = 0;
		for (FDreamCityPlateGlyph& Glyph : Out.Glyphs)
		{
			if (FChar::IsWhitespace(Glyph.Character[0]))
			{
				continue;
			}
			const FIntPoint Corner((Next % Columns) * PlateCell, (Next / Columns) * PlateCell);
			Glyph.Origin = FVector2f(static_cast<float>(Corner.X) / Out.Width, static_cast<float>(Corner.Y) / Out.Height);
			Glyph.Size = FVector2f(static_cast<float>(PlateCell) / Out.Width, static_cast<float>(PlateCell) / Out.Height);
			++Next;
		}
		return Out;
	}

	void Draw(FPlateAtlas& Atlas)
	{
		Atlas.Texels.Reset();
		Atlas.Texels.SetNumZeroed(Atlas.Width * Atlas.Height);
		// Each character's outline, then each cell drawn apart from the others, as an atlas of words's.
		const FString Face = Lettering::DefaultFont();
		TArray<const FDreamCityPlateGlyph*> Drawn;
		TArray<TArray<TArray<FVector2D>>> Shapes;
		for (const FDreamCityPlateGlyph& Glyph : Atlas.Glyphs)
		{
			if (Glyph.Size.X > 0.0f && Glyph.Size.Y > 0.0f)
			{
				Drawn.Add(&Glyph);
				Lettering::ShapeSignOutline(Glyph.Character, Face, PlateCell, PlateCell, Shapes.AddDefaulted_GetRef());
			}
		}
		ParallelFor(Drawn.Num(), [&Atlas, &Drawn, &Shapes](const int32 Index)
		{
			const FIntPoint Corner(FMath::RoundToInt32(Drawn[Index]->Origin.X * Atlas.Width), FMath::RoundToInt32(Drawn[Index]->Origin.Y * Atlas.Height));
			const TArray<uint8> Texels = DreamCityWordsPrivate::DrawCell(Shapes[Index], PlateCell, PlateCell);
			for (int32 Y = 0; Y < PlateCell; ++Y)
			{
				FMemory::Memcpy(Atlas.Texels.GetData() + (Corner.Y + Y) * Atlas.Width + Corner.X, Texels.GetData() + Y * PlateCell, PlateCell);
			}
		});
	}

	const FDreamCityPlateGlyph* FindGlyph(const TConstArrayView<FDreamCityPlateGlyph> Glyphs, const FString& Character)
	{
		return Glyphs.FindByPredicate([&Character](const FDreamCityPlateGlyph& Glyph) { return Glyph.Character.Equals(Character, ESearchCase::CaseSensitive); });
	}

	bool PlateQuads(const FString& Text, const TConstArrayView<FDreamCityPlateGlyph> Glyphs, const FVector2D& Face, TArray<FPlateQuad>& Out)
	{
		Out.Reset();
		if (Glyphs.IsEmpty())
		{
			return false;
		}
		TArray<const FDreamCityPlateGlyph*> Line;
		double Advance = 0.0;
		for (const FString& Character : Lettering::CharactersIn(Text.TrimStartAndEnd()))
		{
			const FDreamCityPlateGlyph* Glyph = FindGlyph(Glyphs, Character);
			if (!Glyph)
			{
				return false;
			}
			Line.Add(Glyph);
			Advance += Glyph->Advance;
		}
		if (Line.IsEmpty() || Advance <= 0.0)
		{
			return false;
		}
		// The em ShapeSign writes the line at, the pen from the left of the line, which is about the face's middle.
		const double Em = Lettering::SignEm(/*bUpright=*/false, Line.Num(), Advance, Face.X, Face.Y);
		const FVector2D Half = 0.5 * Face;
		double Pen = -0.5 * Advance * Em;
		for (const FDreamCityPlateGlyph* Glyph : Line)
		{
			const double Middle = Pen + 0.5 * Glyph->Advance * Em;
			Pen += Glyph->Advance * Em;
			if (Glyph->Size.X <= 0.0f || Glyph->Size.Y <= 0.0f || Glyph->Em <= 0.0f)
			{
				continue;
			}
			FPlateQuad& Quad = Out.AddDefaulted_GetRef();
			Quad.Glyph = Glyph;
			Quad.Scale = Em / Glyph->Em;
			Quad.Middle = FVector2D(Middle, 0.0);
			const double Side = 0.5 * PlateCell * Quad.Scale;
			Quad.Low = FVector2D(FMath::Max(-Half.X, Middle - Side), FMath::Max(-Half.Y, -Side));
			Quad.High = FVector2D(FMath::Min(Half.X, Middle + Side), FMath::Min(Half.Y, Side));
			if (Quad.Low.X >= Quad.High.X || Quad.Low.Y >= Quad.High.Y)
			{
				Out.Pop();
			}
		}
		return !Out.IsEmpty();
	}

	FVector2f PlateLocalAt(const FPlateQuad& Quad, const FVector2D& At)
	{
		const double Side = PlateCell * Quad.Scale;
		return Side > 0.0 ? FVector2f(static_cast<float>((At.X - Quad.Middle.X) / Side + 0.5), static_cast<float>(0.5 - (At.Y - Quad.Middle.Y) / Side)) : FVector2f(-1.0f, -1.0f);
	}

	uint64 PlateFingerprint(const TConstArrayView<FDreamCityPlateGlyph> Glyphs)
	{
		uint64 Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&PlateDrawer), sizeof(PlateDrawer), static_cast<uint64>(PlateCell * 31 + PlateWidth * 7 + Spread * 3 + Fine));
		for (const FDreamCityPlateGlyph& Glyph : Glyphs)
		{
			const FString Line = FString::Printf(TEXT("%s|%g|%g|%g,%g|%g,%g"), *Glyph.Character, Glyph.Advance, Glyph.Em, Glyph.Origin.X, Glyph.Origin.Y, Glyph.Size.X, Glyph.Size.Y);
			const FTCHARToUTF8 Utf8(*Line);
			Hash = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), Hash);
		}
		if (!Glyphs.IsEmpty())
		{
			const uint64 Bytes = DreamCityWordsPrivate::FaceHash(Lettering::DefaultFont());
			Hash = CityHash64WithSeed(reinterpret_cast<const char*>(&Bytes), sizeof(Bytes), Hash);
		}
		return Hash;
	}

	uint64 FaceFingerprint(const FString& Face)
	{
		return DreamCityWordsPrivate::FaceHash(Face);
	}

	uint64 LineFingerprint(const FDreamCityShapedLine& Line, const uint64 Hash)
	{
		return DreamCityWordsPrivate::Print(Line, Hash);
	}
}
