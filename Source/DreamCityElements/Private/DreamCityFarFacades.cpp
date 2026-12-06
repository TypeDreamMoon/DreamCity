// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarFacades.h"

#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"

namespace DreamCityFarFacadesPrivate
{
	/** A 32-bit integer hash (PCG's), as DreamCity::Night's and the materials' code have it. */
	uint32 Pcg(const uint32 Value)
	{
		const uint32 State = Value * 747796405u + 2891336453u;
		const uint32 Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
		return (Word >> 22u) ^ Word;
	}

	/** The random of a facade's cell, of a window no household or shop's hours say: of its building's, its face, bay, run and
	 *  storey, in one hash. */
	float CellRandom(const float BuildingRandom, const DreamCity::Far::FFacadeCell& Cell)
	{
		const uint32 Building = static_cast<uint32>(BuildingRandom * 16777216.0f);
		const uint32 Storey = static_cast<uint32>(Cell.Run) * 256u + static_cast<uint32>(Cell.Row);
		const uint32 Hash = Pcg(Building ^ (static_cast<uint32>(Cell.Face) * 2654435769u) ^ (static_cast<uint32>(Cell.Bay) * 2246822519u) ^ (Storey * 3266489917u));
		return static_cast<float>(Hash >> 8) / 16777216.0f;
	}

	/** The middle value of some, as they are sorted; 0 of none. */
	double Middle(TArray<double>& Values)
	{
		if (Values.IsEmpty())
		{
			return 0.0;
		}
		Values.Sort();
		return Values[Values.Num() / 2];
	}

	/** X in [0, Period). */
	double Wrap(const double X, const double Period)
	{
		return X - FMath::Floor(X / Period) * Period;
	}

	/** How far apart two places along a period are, the shorter way round. */
	double Apart(const double A, const double B, const double Period)
	{
		const double D = Wrap(A - B, Period);
		return FMath::Min(D, Period - D);
	}

	/** A window as it is seen on its box's face: the face, its bounds along and up it, its origin's place and depth, and its
	 *  light; and its lot's ground under it. */
	struct FSeen
	{
		int32 Face = INDEX_NONE;
		double U0 = 0.0;
		double U1 = 0.0;
		double Z0 = 0.0;
		double Z1 = 0.0;
		double PivotU = 0.0;
		double PivotZ = 0.0;
		double Depth = 0.0;
		double Ground = 0.0;
		FVector3f Light = FVector3f::ZeroVector;
		bool bShop = false;
		/** Its glass on the face, three corners a triangle, along and up it. */
		TArray<FVector2D> Glass;

		double MidU() const { return (U0 + U1) * 0.5; }
		double MidZ() const { return (Z0 + Z1) * 0.5; }
	};

	/** How near two windows' bottoms are to stand in one row, and how near two rows' storeys, windows' heights, bays and
	 *  where their bays start are to be alike, cm. */
	constexpr double RowTolerance = 40.0;
	constexpr double BayTolerance = 15.0;

	/** How far apart a run's storeys and a row's bays may be, cm. */
	constexpr double LeastStorey = 150.0;
	constexpr double MostStorey = 1200.0;
	constexpr double LeastBay = 100.0;
	constexpr double MostBay = 1200.0;

	/** A row of a box's windows, by their bottoms: its lowest bottom, its windows' height, whether they are all shops' fronts,
	 *  and how far apart they are along a face (0 where none says) and where on each face its bays start, a bit each face of
	 *  them. */
	struct FRow
	{
		double Bottom = 0.0;
		double Height = 0.0;
		bool bShops = true;
		double Bay = 0.0;
		double Phase[4] = { 0.0, 0.0, 0.0, 0.0 };
		uint8 Faces = 0;
		TArray<int32> Windows;
	};

	/** Where on each face of them the bays Bay apart round some windows' middles start: their mean on a circle of Bay. */
	uint8 PhasesOf(const TConstArrayView<FSeen> Seen, const TConstArrayView<int32> Windows, const double Bay, double (&Out)[4])
	{
		uint8 Faces = 0;
		for (int32 Face = 0; Face < 4; ++Face)
		{
			double Sin = 0.0;
			double Cos = 0.0;
			for (const int32 Index : Windows)
			{
				if (Seen[Index].Face == Face)
				{
					const double Angle = Wrap(Seen[Index].MidU(), Bay) / Bay * UE_DOUBLE_TWO_PI;
					Sin += FMath::Sin(Angle);
					Cos += FMath::Cos(Angle);
					Faces |= static_cast<uint8>(1u << Face);
				}
			}
			Out[Face] = Faces & (1u << Face) ? Wrap(Wrap(FMath::Atan2(Sin, Cos), UE_DOUBLE_TWO_PI) / UE_DOUBLE_TWO_PI * Bay - Bay * 0.5, Bay) : 0.0;
		}
		return Faces;
	}

	/** How far apart most of some windows are along a face in a row, cm; 0 where none are two. */
	double BayOf(const TConstArrayView<FSeen> Seen, const TConstArrayView<int32> Windows)
	{
		TArray<double> Gaps;
		for (int32 Face = 0; Face < 4; ++Face)
		{
			TArray<double> Middles;
			for (const int32 Index : Windows)
			{
				if (Seen[Index].Face == Face)
				{
					Middles.Add(Seen[Index].MidU());
				}
			}
			Middles.Sort();
			for (int32 Index = 1; Index < Middles.Num(); ++Index)
			{
				const double Gap = Middles[Index] - Middles[Index - 1];
				if (Gap >= LeastBay && Gap <= MostBay)
				{
					Gaps.Add(Gap);
				}
			}
		}
		return Middle(Gaps);
	}

	TArray<FRow> RowsOf(const TConstArrayView<FSeen> Seen)
	{
		TArray<int32> Sorted;
		for (int32 Index = 0; Index < Seen.Num(); ++Index)
		{
			Sorted.Add(Index);
		}
		Sorted.Sort([&Seen](const int32 A, const int32 B) { return Seen[A].Z0 < Seen[B].Z0; });
		TArray<FRow> Rows;
		for (const int32 Index : Sorted)
		{
			if (Rows.IsEmpty() || Seen[Index].Z0 - Rows.Last().Bottom > RowTolerance)
			{
				Rows.AddDefaulted_GetRef().Bottom = Seen[Index].Z0;
			}
			Rows.Last().Windows.Add(Index);
			Rows.Last().bShops &= Seen[Index].bShop;
		}
		for (FRow& Row : Rows)
		{
			TArray<double> Heights;
			for (const int32 Index : Row.Windows)
			{
				Heights.Add(Seen[Index].Z1 - Seen[Index].Z0);
			}
			Row.Height = Middle(Heights);
			Row.Bay = BayOf(Seen, Row.Windows);
			Row.Faces = Row.Bay > 0.0 ? PhasesOf(Seen, Row.Windows, Row.Bay, Row.Phase) : 0;
		}
		return Rows;
	}

	/** Whether a row goes on in a run of rows from First, the last Last, Spacing apart so far (0, none yet). */
	bool GoesOn(const FRow& First, const FRow& Last, const FRow& Row, const double Spacing, const double Bay)
	{
		const double Gap = Row.Bottom - Last.Bottom;
		if (Row.bShops != First.bShops || FMath::Abs(Row.Height - First.Height) > RowTolerance)
		{
			return false;
		}
		if (Spacing > 0.0 ? FMath::Abs(Gap - Spacing) > RowTolerance : (Gap < LeastStorey || Gap > MostStorey))
		{
			return false;
		}
		if (Bay > 0.0 && Row.Bay > 0.0)
		{
			if (FMath::Abs(Row.Bay - Bay) > BayTolerance)
			{
				return false;
			}
			for (int32 Face = 0; Face < 4; ++Face)
			{
				if ((Row.Faces & First.Faces & (1u << Face)) && Apart(Row.Phase[Face], First.Phase[Face], Bay) > BayTolerance)
				{
					return false;
				}
			}
		}
		return true;
	}

	/** A card from the windows of a run in its cells: where any is, a texel 255. */
	void Paint(const FDreamCityFarStoreys& Run, const TConstArrayView<FSeen> Seen, const TConstArrayView<int32> Windows, TArray<uint8>& Card)
	{
		using namespace DreamCity::Far;
		float Covered[CardSide * CardSide] = {};
		for (const int32 Index : Windows)
		{
			const FSeen& Each = Seen[Index];
			const double Start = Run.Phase[Each.Face] + FMath::Floor((Each.MidU() - Run.Phase[Each.Face]) / Run.Bay) * Run.Bay;
			const double Low = Run.Bottom + FMath::Max(FMath::Floor((Each.MidZ() - Run.Bottom) / Run.Height), 0.0) * Run.Height;
			// Each of its glass's triangles over the texels its middles lie in, in its cell.
			uint8 Hit[CardSide * CardSide] = {};
			for (int32 Corner = 0; Corner + 2 < Each.Glass.Num(); Corner += 3)
			{
				FVector2D At[3];
				for (int32 Each3 = 0; Each3 < 3; ++Each3)
				{
					At[Each3] = FVector2D((Each.Glass[Corner + Each3].X - Start) / Run.Bay * CardSide, (Each.Glass[Corner + Each3].Y - Low) / Run.Height * CardSide);
				}
				const double Area = FVector2D::CrossProduct(At[1] - At[0], At[2] - At[0]);
				if (FMath::Abs(Area) < 1e-6)
				{
					continue;
				}
				const int32 X0 = FMath::Clamp(FMath::FloorToInt32(FMath::Min3(At[0].X, At[1].X, At[2].X)), 0, CardSide - 1);
				const int32 X1 = FMath::Clamp(FMath::CeilToInt32(FMath::Max3(At[0].X, At[1].X, At[2].X)), 0, CardSide - 1);
				const int32 Y0 = FMath::Clamp(FMath::FloorToInt32(FMath::Min3(At[0].Y, At[1].Y, At[2].Y)), 0, CardSide - 1);
				const int32 Y1 = FMath::Clamp(FMath::CeilToInt32(FMath::Max3(At[0].Y, At[1].Y, At[2].Y)), 0, CardSide - 1);
				for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					for (int32 X = X0; X <= X1; ++X)
					{
						const FVector2D P(X + 0.5, Y + 0.5);
						const double A = FVector2D::CrossProduct(At[1] - At[0], P - At[0]) / Area;
						const double B = FVector2D::CrossProduct(At[2] - At[1], P - At[1]) / Area;
						const double C = FVector2D::CrossProduct(At[0] - At[2], P - At[2]) / Area;
						Hit[Y * CardSide + X] |= A >= 0.0 && B >= 0.0 && C >= 0.0 ? 1 : 0;
					}
				}
			}
			for (int32 Texel = 0; Texel < CardSide * CardSide; ++Texel)
			{
				Covered[Texel] += Hit[Texel];
			}
		}
		float Most = 0.0f;
		for (const float Each : Covered)
		{
			Most = FMath::Max(Most, Each);
		}
		Card.SetNumZeroed(CardTexels);
		for (int32 Texel = 0; Texel < CardTexels && Most > 0.0f; ++Texel)
		{
			Card[Texel] = Covered[Texel] >= Most * 0.5f ? 255 : 0;
		}
	}

	/** How many texels two cards differ in. */
	int32 Unlike(const uint8* A, const uint8* B)
	{
		int32 Count = 0;
		for (int32 Texel = 0; Texel < DreamCity::Far::CardTexels; ++Texel)
		{
			Count += A[Texel] != B[Texel] ? 1 : 0;
		}
		return Count;
	}

	/** The city's cards, those alike kept once. */
	struct FCards
	{
		TArray<uint8>& Texels;
		TMap<uint32, TArray<int32, TInlineAllocator<1>>> Kept;
		int32 Count = 0;

		explicit FCards(TArray<uint8>& InTexels) : Texels(InTexels) {}

		int32 Keep(const TArray<uint8>& Card)
		{
			using namespace DreamCity::Far;
			const uint32 Hash = FCrc::MemCrc32(Card.GetData(), CardTexels);
			if (const TArray<int32, TInlineAllocator<1>>* Same = Kept.Find(Hash))
			{
				for (const int32 Each : *Same)
				{
					if (FMemory::Memcmp(Texels.GetData() + static_cast<int64>(Each) * CardTexels, Card.GetData(), CardTexels) == 0)
					{
						return Each;
					}
				}
			}
			if (Count < MostCards)
			{
				Texels.Append(Card);
				Kept.FindOrAdd(Hash).Add(Count);
				return Count++;
			}
			int32 Found = 0;
			int32 Least = TNumericLimits<int32>::Max();
			for (int32 Each = 0; Each < Count; ++Each)
			{
				const int32 Differ = Unlike(Texels.GetData() + static_cast<int64>(Each) * CardTexels, Card.GetData());
				if (Differ < Least)
				{
					Least = Differ;
					Found = Each;
				}
			}
			return Found;
		}
	};

	/** Its facade and its runs of storeys, of the windows seen on a box; false where they make none. */
	bool FacadeOf(const FDreamCityFarMass& Mass, const TConstArrayView<FSeen> Seen, FCards& Cards, TArray<FDreamCityFarStoreys>& Storeys, FDreamCityFarFacade& Out)
	{
		namespace Windows = DreamCity::Windows;
		if (Seen.IsEmpty())
		{
			return false;
		}
		FDreamCityFarFacade Facade;
		Facade.Random = Seen[0].Light.Y;

		// What its storeys are for, as most of their windows say, and its shops' hours.
		TMap<int32, int32> Uses;
		TMap<uint32, int32> Codes;
		bool bShops = false;
		for (const FSeen& Each : Seen)
		{
			if (Each.bShop)
			{
				bShops = true;
				if (Each.Light.Z >= 1.0f)
				{
					++Codes.FindOrAdd(static_cast<uint32>(Each.Light.Z + 0.5f));
				}
			}
			else
			{
				++Uses.FindOrAdd(FMath::RoundToInt32(Each.Light.X));
			}
		}
		int32 Most = 0;
		Facade.Use = Windows::Home;
		for (const TPair<int32, int32>& Each : Uses)
		{
			if (Each.Value > Most || (Each.Value == Most && Each.Key < static_cast<int32>(Facade.Use)))
			{
				Most = Each.Value;
				Facade.Use = static_cast<float>(Each.Key);
			}
		}
		Most = 0;
		for (const TPair<uint32, int32>& Each : Codes)
		{
			if (Each.Value > Most || (Each.Value == Most && static_cast<float>(Each.Key) < Facade.Hours))
			{
				Most = Each.Value;
				Facade.Hours = static_cast<float>(Each.Key);
			}
		}
		if (bShops && Facade.Hours < 1.0f)
		{
			Facade.Hours = DreamCity::Far::ShopsOfNoHours;
		}
		TArray<double> Grounds;
		TArray<double> Insets;
		for (const FSeen& Each : Seen)
		{
			Grounds.Add(Each.Ground);
			Insets.Add(Each.Depth);
		}
		Facade.RiseBase = static_cast<float>(Mass.Base.Z - Middle(Grounds));
		Facade.Inset = static_cast<float>(Middle(Insets));

		// Its rows, those alike together, bottom to top.
		const TArray<FRow> Rows = RowsOf(Seen);
		Facade.First = Storeys.Num();
		TArray<uint8> Card;
		for (int32 Start = 0; Start < Rows.Num() && Facade.Runs < DreamCity::Far::MostRuns;)
		{
			const FRow& First = Rows[Start];
			double Spacing = 0.0;
			double Bay = First.Bay;
			int32 End = Start + 1;
			while (End < Rows.Num() && GoesOn(First, Rows[End - 1], Rows[End], Spacing, Bay))
			{
				Spacing = Spacing > 0.0 ? Spacing : Rows[End].Bottom - Rows[End - 1].Bottom;
				Bay = Bay > 0.0 ? Bay : Rows[End].Bay;
				++End;
			}
			TArray<int32> InRun;
			TArray<double> Bays;
			TArray<double> Widths;
			for (int32 Index = Start; Index < End; ++Index)
			{
				InRun.Append(Rows[Index].Windows);
				if (Rows[Index].Bay > 0.0)
				{
					Bays.Add(Rows[Index].Bay);
				}
			}
			for (const int32 Index : InRun)
			{
				Widths.Add(Seen[Index].U1 - Seen[Index].U0);
			}
			FDreamCityFarStoreys Run;
			Run.Count = End - Start;
			// A storey as far apart as its rows are; of one row, as far as the next is, or a little more than its windows.
			double Height = Spacing;
			if (Height <= 0.0)
			{
				const double Next = End < Rows.Num() ? Rows[End].Bottom - First.Bottom : 0.0;
				Height = Next >= LeastStorey && Next <= MostStorey ? Next : First.Height + 60.0;
			}
			Run.Height = static_cast<float>(Height);
			const double Margin = FMath::Clamp((Height - First.Height) * 0.5, 0.0, Height * 0.5);
			double Bottom = FMath::Max(First.Bottom - Margin, 0.0);
			if (Facade.Runs > 0)
			{
				Bottom = FMath::Max(Bottom, static_cast<double>(Storeys.Last().Bottom) + 1.0);
			}
			Run.Bottom = static_cast<float>(Bottom);
			Run.Bay = static_cast<float>(Bays.IsEmpty() ? FMath::Max(Middle(Widths) + 100.0, 300.0) : Middle(Bays));
			double Phases[4];
			Run.Faces = PhasesOf(Seen, InRun, Run.Bay, Phases);
			Run.Phase = FVector4f(static_cast<float>(Phases[0]), static_cast<float>(Phases[1]), static_cast<float>(Phases[2]), static_cast<float>(Phases[3]));
			// Where in their cells the windows' origins are.
			TArray<double> PivotsU;
			TArray<double> PivotsZ;
			for (const int32 Index : InRun)
			{
				const FSeen& Each = Seen[Index];
				const double Phase = Run.Phase[Each.Face];
				PivotsU.Add(Each.PivotU - (Phase + FMath::Floor((Each.MidU() - Phase) / Run.Bay) * Run.Bay));
				PivotsZ.Add(Each.PivotZ - (Run.Bottom + FMath::Max(FMath::Floor((Each.MidZ() - Run.Bottom) / Run.Height), 0.0) * Run.Height));
			}
			Run.PivotU = static_cast<float>(Middle(PivotsU));
			Run.PivotZ = static_cast<float>(Middle(PivotsZ));
			Paint(Run, Seen, InRun, Card);
			Run.Card = Cards.Keep(Card);
			Storeys.Add(Run);
			++Facade.Runs;
			Start = End;
		}
		Out = Facade;
		return Facade.Runs > 0;
	}
}

namespace DreamCity::Far
{
	double FaceLength(const FDreamCityFarMass& Mass, const int32 Face)
	{
		return 2.0 * (Face < 2 ? Mass.Half.Y : Mass.Half.X);
	}

	FFacePoint OnFace(const FDreamCityFarMass& Mass, const FVector& Point, const int32 Face)
	{
		const double Radians = FMath::DegreesToRadians(static_cast<double>(Mass.Yaw));
		const double Cos = FMath::Cos(Radians);
		const double Sin = FMath::Sin(Radians);
		const double DX = Point.X - Mass.Base.X;
		const double DY = Point.Y - Mass.Base.Y;
		const double X = DX * Cos + DY * Sin;
		const double Y = -DX * Sin + DY * Cos;
		const double HX = Mass.Half.X;
		const double HY = Mass.Half.Y;
		const double Depths[4] = { HX - X, HX + X, HY - Y, HY + Y };
		FFacePoint At;
		At.Face = Face;
		if (At.Face == INDEX_NONE)
		{
			At.Face = 0;
			for (int32 Each = 1; Each < 4; ++Each)
			{
				At.Face = FMath::Abs(Depths[Each]) < FMath::Abs(Depths[At.Face]) ? Each : At.Face;
			}
		}
		const double Along[4] = { Y + HY, HY - Y, HX - X, X + HX };
		At.U = Along[At.Face];
		At.Z = Point.Z - Mass.Base.Z;
		At.Depth = Depths[At.Face];
		return At;
	}

	FVector FacePointOf(const FDreamCityFarMass& Mass, const FFacePoint& At)
	{
		const double HX = Mass.Half.X;
		const double HY = Mass.Half.Y;
		FVector2D Local;
		switch (At.Face)
		{
		case 0: Local = FVector2D(HX - At.Depth, At.U - HY); break;
		case 1: Local = FVector2D(At.Depth - HX, HY - At.U); break;
		case 2: Local = FVector2D(HX - At.U, HY - At.Depth); break;
		default: Local = FVector2D(At.U - HX, At.Depth - HY); break;
		}
		const double Radians = FMath::DegreesToRadians(static_cast<double>(Mass.Yaw));
		const double Cos = FMath::Cos(Radians);
		const double Sin = FMath::Sin(Radians);
		return FVector(Mass.Base.X + Local.X * Cos - Local.Y * Sin, Mass.Base.Y + Local.X * Sin + Local.Y * Cos, Mass.Base.Z + At.Z);
	}

	int32 SetFacades(const TArrayView<FDreamCityFarMass> Masses, const TConstArrayView<FFarWindow> Windows, TArray<FDreamCityFarStoreys>& Storeys, TArray<uint8>& Cards)
	{
		using namespace DreamCityFarFacadesPrivate;
		Storeys.Reset();
		Cards.Reset();
		TMultiMap<FDreamCityId, int32> OfLot;
		for (int32 Index = 0; Index < Masses.Num(); ++Index)
		{
			Masses[Index].Facade = FDreamCityFarFacade();
			OfLot.Add(Masses[Index].Lot, Index);
		}
		// Each window on the face of its lot's box it is nearest.
		TArray<TArray<FSeen>> Seen;
		Seen.SetNum(Masses.Num());
		TArray<int32, TInlineAllocator<8>> Candidates;
		for (const FFarWindow& Window : Windows)
		{
			if (Window.Light.X < 0.5f || Window.Light.X >= 4.5f)
			{
				continue;
			}
			const FBox Mesh = Window.Mesh.IsValid ? Window.Mesh : FBox(FVector(-10.0), FVector(10.0));
			FVector Corners[8];
			FVector Middle = FVector::ZeroVector;
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Corners[Corner] = Window.Transform.TransformPosition(FVector(Corner & 1 ? Mesh.Max.X : Mesh.Min.X, Corner & 2 ? Mesh.Max.Y : Mesh.Min.Y,
					Corner & 4 ? Mesh.Max.Z : Mesh.Min.Z));
				Middle += Corners[Corner] / 8.0;
			}
			Candidates.Reset();
			OfLot.MultiFind(Window.Lot, Candidates);
			int32 Best = INDEX_NONE;
			FFacePoint BestAt;
			for (const int32 Index : Candidates)
			{
				const FDreamCityFarMass& Mass = Masses[Index];
				const FFacePoint At = OnFace(Mass, Middle);
				if (FMath::Abs(At.Depth) > WindowReach || At.Z < -50.0 || At.Z > Mass.Height + 50.0 || At.U < -100.0 || At.U > FaceLength(Mass, At.Face) + 100.0)
				{
					continue;
				}
				if (Best == INDEX_NONE || FMath::Abs(At.Depth) < FMath::Abs(BestAt.Depth))
				{
					Best = Index;
					BestAt = At;
				}
			}
			if (Best == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityFarMass& Mass = Masses[Best];
			FSeen& Each = Seen[Best].AddDefaulted_GetRef();
			Each.Face = BestAt.Face;
			// Its glass on the face, and how far it reaches along and up it; of no glass, its bounds' front, two triangles.
			if (Window.Glass.Num() >= 3)
			{
				for (const FVector3f& Corner : Window.Glass)
				{
					const FFacePoint At = OnFace(Mass, Window.Transform.TransformPosition(FVector(Corner)), BestAt.Face);
					Each.Glass.Emplace(At.U, At.Z);
				}
			}
			else
			{
				double U0 = TNumericLimits<double>::Max();
				double U1 = TNumericLimits<double>::Lowest();
				double Z0 = U0;
				double Z1 = U1;
				for (const FVector& Corner : Corners)
				{
					const FFacePoint At = OnFace(Mass, Corner, BestAt.Face);
					U0 = FMath::Min(U0, At.U);
					U1 = FMath::Max(U1, At.U);
					Z0 = FMath::Min(Z0, At.Z);
					Z1 = FMath::Max(Z1, At.Z);
				}
				Each.Glass = { FVector2D(U0, Z0), FVector2D(U1, Z0), FVector2D(U1, Z1), FVector2D(U0, Z0), FVector2D(U1, Z1), FVector2D(U0, Z1) };
			}
			Each.U0 = Each.Z0 = TNumericLimits<double>::Max();
			Each.U1 = Each.Z1 = TNumericLimits<double>::Lowest();
			for (const FVector2D& At : Each.Glass)
			{
				Each.U0 = FMath::Min(Each.U0, At.X);
				Each.U1 = FMath::Max(Each.U1, At.X);
				Each.Z0 = FMath::Min(Each.Z0, At.Y);
				Each.Z1 = FMath::Max(Each.Z1, At.Y);
			}
			const FFacePoint Pivot = OnFace(Mass, Window.Origin, BestAt.Face);
			Each.PivotU = Pivot.U;
			Each.PivotZ = Pivot.Z;
			Each.Depth = Pivot.Depth;
			Each.Ground = Window.Origin.Z - Window.Rise;
			Each.Light = Window.Light;
			Each.bShop = FMath::RoundToInt32(Window.Light.X) == static_cast<int32>(DreamCity::Windows::Shop);
		}

		// Each box's facade, its cards kept once however many are like them.
		FCards Kept(Cards);
		for (int32 Index = 0; Index < Masses.Num(); ++Index)
		{
			FDreamCityFarFacade Facade;
			if (FacadeOf(Masses[Index], Seen[Index], Kept, Storeys, Facade))
			{
				Masses[Index].Facade = Facade;
			}
		}
		return Kept.Count;
	}

	bool CellAt(const FDreamCityFarMass& Mass, const TConstArrayView<FDreamCityFarStoreys> Storeys, const FFacePoint& At, FFacadeCell& Out)
	{
		const FDreamCityFarFacade& Facade = Mass.Facade;
		if (Facade.First == INDEX_NONE || Facade.Runs <= 0 || Facade.First + Facade.Runs > Storeys.Num() || At.Face < 0 || At.Face > 3)
		{
			return false;
		}
		// The last run starting under it.
		int32 Found = INDEX_NONE;
		for (int32 Run = 0; Run < Facade.Runs && Storeys[Facade.First + Run].Bottom <= At.Z; ++Run)
		{
			Found = Run;
		}
		if (Found == INDEX_NONE)
		{
			return false;
		}
		const FDreamCityFarStoreys& Run = Storeys[Facade.First + Found];
		if (!(Run.Faces & (1u << At.Face)) || Run.Bay <= 0.0f || Run.Height <= 0.0f)
		{
			return false;
		}
		Out.Face = At.Face;
		Out.Run = Found;
		Out.Row = FMath::FloorToInt32((At.Z - Run.Bottom) / Run.Height);
		Out.Bay = FMath::FloorToInt32((At.U - Run.Phase[At.Face]) / Run.Bay);
		return Out.Row < Run.Count;
	}

	FFarWindowLight WindowAt(const FDreamCityFarMass& Mass, const TConstArrayView<FDreamCityFarStoreys> Storeys, const FFacadeCell& Cell)
	{
		using namespace DreamCityFarFacadesPrivate;
		namespace Windows = DreamCity::Windows;
		const FDreamCityFarFacade& Facade = Mass.Facade;
		FFarWindowLight Out;
		if (Facade.First == INDEX_NONE || !Storeys.IsValidIndex(Facade.First + Cell.Run))
		{
			return Out;
		}
		const FDreamCityFarStoreys& Run = Storeys[Facade.First + Cell.Run];
		FFacePoint At;
		At.Face = Cell.Face;
		At.U = Run.Phase[FMath::Clamp(Cell.Face, 0, 3)] + Cell.Bay * Run.Bay + Run.PivotU;
		At.Z = Run.Bottom + Cell.Row * Run.Height + Run.PivotZ;
		At.Depth = Facade.Inset;
		Out.Pivot = FacePointOf(Mass, At);
		Out.Rise = static_cast<float>(At.Z) + Facade.RiseBase;
		const float Use = Facade.Hours > 0.25f && Out.Rise < Windows::ShopFront ? Windows::Shop : Facade.Use;
		float Own = 0.0f;
		if (Use == Windows::Home)
		{
			Own = Windows::HouseholdRandom(Facade.Random, Out.Rise, Out.Pivot);
		}
		else if (Use == Windows::Shop && Facade.Hours >= 1.0f)
		{
			Own = Facade.Hours;
		}
		else
		{
			Own = CellRandom(Facade.Random, Cell);
		}
		Out.Light = FVector3f(Use, Facade.Random, Own);
		return Out;
	}

	FString HouseholdInline()
	{
		// Its one return, its last statement, made what it keeps.
		const FString Code = DreamCity::Night::HouseholdCode();
		const int32 Return = Code.Find(TEXT("return "), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (Return == INDEX_NONE || Code.Find(TEXT("return ")) != Return)
		{
			return FString();
		}
		return Code.Left(Return) + TEXT("fcHome = ") + Code.Mid(Return + 7);
	}

	FString FacadeCode()
	{
		// As CellAt and WindowAt, in floats and 32-bit integers; the window lit as DreamCity::Night::WindowLit, its colour as
		// WindowColour.
		FString Code = FString::Printf(TEXT(
			"Emissive = float3(0.0, 0.0, 0.0);\n"
			"float3 fcColour = Tint;\n"
			// Which face: the side its place is on; on its top or bottom, none.
			"float fcAX = abs(Local.x);\n"
			"float fcAY = abs(Local.y);\n"
			"int fcRuns = (int)(Runs + 0.5);\n"
			"if (First < -0.5 || fcRuns <= 0 || max(fcAX, fcAY) < 49.9) { return fcColour; }\n"
			// Its place on the box, cm from the middle of its bottom, as the box is large (the instance's own scale is not the
			// pixel shader's to read).
			"float fcHX = HalfX;\n"
			"float fcHY = HalfY;\n"
			"float3 fcP = float3(Local.x * HalfX / 50.0, Local.y * HalfY / 50.0, Local.z * Height / 100.0);\n"
			"uint fcFace = 0u;\n"
			"float fcU = 0.0;\n"
			"if (fcAX >= fcAY) { fcFace = Local.x > 0.0 ? 0u : 1u; fcU = Local.x > 0.0 ? fcP.y + fcHY : fcHY - fcP.y; }\n"
			"else { fcFace = Local.y > 0.0 ? 2u : 3u; fcU = Local.y > 0.0 ? fcHX - fcP.x : fcP.x + fcHX; }\n"
			// The last of its runs starting under it.
			"int fcFirst = (int)(First + 0.5);\n"
			"if (Storeys.Load(int3((fcFirst %% %d) * 3, fcFirst / %d, 0)).x > fcP.z) { return fcColour; }\n"
			"int fcLo = 0;\n"
			"int fcHi = fcRuns - 1;\n"
			"[unroll] for (int fcStep = 0; fcStep < 6; ++fcStep)\n"
			"{\n"
			"    int fcMid = (fcLo + fcHi + 1) >> 1;\n"
			"    int fcAt = fcFirst + fcMid;\n"
			"    bool fcUnder = Storeys.Load(int3((fcAt %% %d) * 3, fcAt / %d, 0)).x <= fcP.z;\n"
			"    fcLo = fcUnder ? fcMid : fcLo;\n"
			"    fcHi = fcUnder ? fcHi : fcMid - 1;\n"
			"}\n"
			"int fcRun = fcFirst + fcLo;\n"
			"int3 fcTexel = int3((fcRun %% %d) * 3, fcRun / %d, 0);\n"
			"float4 fcA = Storeys.Load(fcTexel);\n"
			"float4 fcB = Storeys.Load(fcTexel + int3(1, 0, 0));\n"
			"float4 fcPhases = Storeys.Load(fcTexel + int3(2, 0, 0));\n"
			"float fcStorey = max(fcA.y, 1.0);\n"
			"float fcJ = floor((fcP.z - fcA.x) / fcStorey);\n"
			"if (fcJ >= fcA.z || ((((uint)(fcB.w + 0.5)) >> fcFace) & 1u) == 0u) { return fcColour; }\n"
			"float fcPhase = fcFace == 0u ? fcPhases.x : fcFace == 1u ? fcPhases.y : fcFace == 2u ? fcPhases.z : fcPhases.w;\n"
			"float fcBay = max(fcB.x, 1.0);\n"
			"float fcI = floor((fcU - fcPhase) / fcBay);\n"
			"float fcCu = (fcU - fcPhase - fcI * fcBay) / fcBay;\n"
			"float fcCv = (fcP.z - fcA.x - fcJ * fcStorey) / fcStorey;\n"
			"uint fcCard = (uint)(fcA.w + 0.5);\n"
			"float2 fcCardAt = float2(fcCard %% %du, fcCard / %du) * %d.0 + clamp(float2(fcCu, fcCv) * %d.0, 0.5, %d.5);\n"
			"float fcMask = Texture2DSampleLevel(Cards, CardsSampler, fcCardAt / max(CardsSize.xy, 1.0), 0).r;\n"
			"fcColour = lerp(fcColour, float3(0.045, 0.055, 0.07) + 0.05 * Tint, fcMask);\n"
			"if (Night <= 0.0 || fcMask <= 0.0) { return fcColour; }\n"
			// Where the window of this cell has its origin, and so what lights it.
			"float fcPivotU = fcPhase + fcI * fcBay + fcB.y;\n"
			"float fcPivotZ = fcA.x + fcJ * fcStorey + fcB.z;\n"
			"float3 fcPivot = fcFace == 0u ? float3(fcHX - Inset, fcPivotU - fcHY, fcPivotZ)\n"
			"    : fcFace == 1u ? float3(Inset - fcHX, fcHY - fcPivotU, fcPivotZ)\n"
			"    : fcFace == 2u ? float3(fcHX - fcPivotU, fcHY - Inset, fcPivotZ)\n"
			"    : float3(fcPivotU - fcHX, Inset - fcHY, fcPivotZ);\n"
			"float3 fcD = fcPivot - fcP;\n"
			"float fcCos = cos(Yaw);\n"
			"float fcSin = sin(Yaw);\n"
			"float3 fcWorld = WorldPos + float3(fcD.x * fcCos - fcD.y * fcSin, fcD.x * fcSin + fcD.y * fcCos, fcD.z);\n"
			"float Rise = fcPivotZ + RiseBase;\n"
			"float fcUse = Hours > 0.25 && Rise < %.9g ? %.9g : Use;\n"
			// The cell's own random, as CellRandom.
			"uint fcV = ((uint)(Random * 16777216.0)) ^ (fcFace * 2654435769u) ^ (asuint((int)fcI) * 2246822519u) ^ (((uint)(fcRun - fcFirst) * 256u + (uint)fcJ) * 3266489917u);\n"
			"uint fcS = fcV * 747796405u + 2891336453u;\n"
			"uint fcW = ((fcS >> ((fcS >> 28u) + 4u)) ^ fcS) * 277803737u;\n"
			"uint fcH = (fcW >> 22u) ^ fcW;\n"
			"float fcOwn = fcUse >= 1.5 && fcUse < 2.5 && Hours >= 1.0 ? Hours : (float)(fcH >> 8u) / 16777216.0;\n"),
			RunsPerRow, RunsPerRow, RunsPerRow, RunsPerRow, RunsPerRow, RunsPerRow, CardsPerRow, CardsPerRow, CardSide, CardSide, CardSide - 1,
			DreamCity::Windows::ShopFront, DreamCity::Windows::Shop);
		// A home's, its household's: DreamCity::Night::HouseholdCode as it is, what it returns kept.
		Code += TEXT("if (fcUse < 1.5)\n{\nfloat BuildingRandom = Random;\nfloat3 Location = fcWorld;\nfloat fcHome = 0.0;\n");
		Code += HouseholdInline();
		Code += TEXT("fcOwn = fcHome;\n}\nfloat3 Light = float3(fcUse, Random, fcOwn);\n");
		Code += DreamCity::Night::WindowLitCode();
		Code += TEXT("float3 NightColour = float3(1.0, 1.0, 1.0);\n");
		Code += DreamCity::Night::WindowColourCode();
		// As DreamCity::Night::GlowOf a window.
		Code += TEXT(
			"float fcGlow = Light.x >= 1.5 && Light.x < 2.5 ? ShopGlow : WindowGlow;\n"
			"Emissive = WindowColour * (Night * max(WindowLit, 0.0) * fcGlow * Glow * fcMask);\n"
			"return fcColour;\n");
		return Code;
	}
}
