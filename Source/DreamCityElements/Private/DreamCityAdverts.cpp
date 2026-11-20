// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAdverts.h"

#include "DreamCityBrands.h"
#include "DreamCityLettering.h"
#include "DreamCityRandom.h"
#include "Misc/PackageName.h"

namespace DreamCity::Adverts
{
	namespace
	{
		const FDreamCityBrand* FindBrand(const TConstArrayView<FDreamCityBrand> Brands, const FName Name)
		{
			return Brands.FindByPredicate([Name](const FDreamCityBrand& Brand) { return Brand.Name == Name; });
		}

		/** The face's words of an ad's, a brand's, its rectangle of the picture (x, y, width, height) made one of the face
		 *  showing From to To of the picture: flat, X to the reader's right and Y up, its middle and its size. False where none
		 *  of it is on the face. */
		bool WordsOnFace(const FVector4f& Words, const FVector2D& From, const FVector2D& To, const FVector2D& Size, FVector2D& OutMiddle, FVector2D& OutSize)
		{
			const auto Across = [&](const double Picture, const int32 Axis) { return FMath::Clamp((Picture - From[Axis]) / FMath::Max(To[Axis] - From[Axis], UE_SMALL_NUMBER), 0.0, 1.0); };
			const double Left = Across(Words.X, 0);
			const double Right = Across(Words.X + Words.Z, 0);
			const double Top = Across(Words.Y, 1);
			const double Bottom = Across(Words.Y + Words.W, 1);
			OutSize = FVector2D((Right - Left) * Size.X, (Bottom - Top) * Size.Y);
			OutMiddle = FVector2D((0.5 * (Left + Right) - 0.5) * Size.X, (0.5 - 0.5 * (Top + Bottom)) * Size.Y);
			return OutSize.X > 1.0 && OutSize.Y > 1.0;
		}

		/** Of an ad's picture, the part a face Size big shows: its middle, as much of it as the face's proportions hold. */
		void Shown(const FDreamCityAdverts& Table, const FDreamCityAd& Ad, const FVector2D& Size, FVector2D& OutFrom, FVector2D& OutTo)
		{
			const double Face = Size.X / Size.Y;
			const double Picture = ShapeOf(Table, Ad);
			OutFrom = FVector2D(0.0, 0.0);
			OutTo = FVector2D(1.0, 1.0);
			if (Face < Picture)
			{
				OutFrom.X = 0.5 - 0.5 * Face / Picture;
				OutTo.X = 0.5 + 0.5 * Face / Picture;
			}
			else
			{
				OutFrom.Y = 0.5 - 0.5 * Picture / Face;
				OutTo.Y = 0.5 + 0.5 * Picture / Face;
			}
		}

		bool IsPicked(const FDreamCityAdPick& Pick, const TConstArrayView<FDreamCityAdverts> Tables)
		{
			return Pick.IsSet() && Tables.IsValidIndex(Pick.Table) && Tables[Pick.Table].Ads.IsValidIndex(Pick.Ad) && Tables[Pick.Table].Ads[Pick.Ad].Cells.IsValidIndex(Pick.Version);
		}

		/** The word written over a face's picture: its brand's, in the face that writes it, along a line or upright as the room
		 *  for it on the face says, its middle on the face and that room. False where it has none. */
		bool WordOnFace(const FDreamCityGrammarPoint& Point, const FDreamCityAdPick& Pick, const TConstArrayView<FDreamCityAdverts> Tables, const TConstArrayView<FDreamCityBrand> Brands,
			DreamCity::Words::FWord& Out, FVector2D& OutMiddle, FVector2D& OutRoom)
		{
			if (!IsPicked(Pick, Tables) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
			{
				return false;
			}
			const FDreamCityAdverts& Table = Tables[Pick.Table];
			const FDreamCityAd& Ad = Table.Ads[Pick.Ad];
			const FDreamCityBrand* Brand = FindBrand(Brands, Ad.Brand);
			FVector2D From;
			FVector2D To;
			Shown(Table, Ad, Point.Size, From, To);
			if (!Brand || Brand->Word.TrimStartAndEnd().IsEmpty() || !WordsOnFace(Ad.Words, From, To, Point.Size, OutMiddle, OutRoom))
			{
				return false;
			}
			// In its brand's face, else the face that writes every script.
			Out.Text = Brand->Word;
			Out.Font = Lettering::FaceFor(Brand->Word, DreamCity::Brands::FaceOf(*Brand));
			Out.bUpright = Lettering::SignUpright(Brand->Word, OutRoom.X, OutRoom.Y);
			return true;
		}
	}

	TArray<FDreamCityAdverts> TablesOf(const TConstArrayView<FName> Named, const FName Brands, const TFunctionRef<const FDreamCityGrammarIR*(FName)> Find)
	{
		TArray<FDreamCityAdverts> Out;
		for (const FName Name : Named)
		{
			const FDreamCityGrammarIR* Table = Find(Name);
			if (Table && Table->bAdverts && !Brands.IsNone() && Table->Adverts.Brands == Brands)
			{
				Out.Add(Table->Adverts);
			}
		}
		return Out;
	}

	FString MaterialOf(const FDreamCityAdverts& Table, const EDreamCityAdLit Lit)
	{
		const FString Package = FPackageName::ObjectPathToPackageName(Table.Atlas);
		FString Name = FPackageName::GetShortName(Package);
		Name.RemoveFromStart(TEXT("T_"), ESearchCase::CaseSensitive);
		const TCHAR* const Ways[] = { TEXT("Paper"), TEXT("Back"), TEXT("Front") };
		return FString::Printf(TEXT("%s/MI_%s_%s"), *FPackageName::GetLongPackagePath(Package), *Name, Ways[static_cast<int32>(Lit)]);
	}

	double ShapeOf(const FDreamCityAdverts& Table, const FDreamCityAd& Ad)
	{
		if (Ad.Shape.X > 0.0f && Ad.Shape.Y > 0.0f)
		{
			return static_cast<double>(Ad.Shape.X) / Ad.Shape.Y;
		}
		const double Across = static_cast<double>(FMath::Max(Ad.Span.X, 1)) / FMath::Max(Table.Grid.X, 1);
		const double Down = static_cast<double>(FMath::Max(Ad.Span.Y, 1)) / FMath::Max(Table.Grid.Y, 1);
		return Across / Down;
	}

	TArray<FDreamCityAdPick> Choose(const TConstArrayView<FDreamCityGrammarPoint> Points, const FDreamCityBrand* Shop, const TConstArrayView<FDreamCityAdverts> Tables,
		const TConstArrayView<FDreamCityBrand> Brands)
	{
		TArray<FDreamCityAdPick> Picks;
		Picks.SetNum(Points.Num());
		struct FShown
		{
			FVector Where;
			FName Brand;
		};
		TArray<FShown> Shown;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FDreamCityGrammarPoint& Point = Points[Index];
			if (!Point.Tags.Contains(Grammar::AdTag) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
			{
				continue;
			}
			const double Face = Point.Size.X / Point.Size.Y;
			const FName Wanted = Point.Ad == EDreamCityAdChoice::Brand ? Point.AdBrand : Point.Ad == EDreamCityAdChoice::Shop && Shop ? Shop->Name : NAME_None;
			// The ads it may show: of a brand with words, a shape near its own, of the brand it wants; a shop of no ad of its own
			// shows any.
			const auto Fitting = [&](const FName Brand)
			{
				TArray<FIntPoint> Fit;
				for (int32 Table = 0; Table < Tables.Num(); ++Table)
				{
					for (int32 Ad = 0; Ad < Tables[Table].Ads.Num(); ++Ad)
					{
						const FDreamCityAd& Each = Tables[Table].Ads[Ad];
						if (!Each.Cells.IsEmpty() && FindBrand(Brands, Each.Brand) && (Brand.IsNone() || Each.Brand == Brand)
							&& FMath::Loge(Face / ShapeOf(Tables[Table], Each)) <= ShapeTolerance && FMath::Loge(Face / ShapeOf(Tables[Table], Each)) >= -NarrowTolerance)
						{
							Fit.Add(FIntPoint(Table, Ad));
						}
					}
				}
				return Fit;
			};
			TArray<FIntPoint> Fit = Fitting(Wanted);
			if (Fit.IsEmpty() && Point.Ad == EDreamCityAdChoice::Shop)
			{
				Fit = Fitting(NAME_None);
			}
			// Kept off the brands of the faces near it, while there are others.
			const FVector Where = Point.Transform.GetLocation();
			const TArray<FIntPoint> Fresh = Fit.FilterByPredicate([&](const FIntPoint& Each)
			{
				const FName Brand = Tables[Each.X].Ads[Each.Y].Brand;
				return !Shown.ContainsByPredicate([&](const FShown& Near) { return Near.Brand == Brand && FVector::DistSquared(Near.Where, Where) < FMath::Square(Neighbours); });
			});
			const TArray<FIntPoint>& From = Fresh.IsEmpty() ? Fit : Fresh;
			if (From.IsEmpty())
			{
				continue;
			}
			FDreamCityRandom Drawn(DreamCity::SeedFor(Point.Instance.Value, TEXT("ad")));
			const FIntPoint Chosen = From[Drawn.RangeInt(0, From.Num() - 1)];
			FDreamCityRandom Version(DreamCity::SeedFor(Point.Instance.Value, TEXT("ad/version")));
			FDreamCityAdPick& Pick = Picks[Index];
			Pick.Table = Chosen.X;
			Pick.Ad = Chosen.Y;
			Pick.Version = Version.RangeInt(0, Tables[Chosen.X].Ads[Chosen.Y].Cells.Num() - 1);
			Shown.Add({ Where, Tables[Chosen.X].Ads[Chosen.Y].Brand });
		}
		return Picks;
	}

	bool Draw(const FDreamCityGrammarPoint& Point, const FDreamCityAdPick& Pick, const TConstArrayView<FDreamCityAdverts> Tables, const TConstArrayView<FDreamCityBrand> Brands,
		FDreamCityAdvert& Out, FString* OutMissing, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		if (!IsPicked(Pick, Tables))
		{
			return false;
		}
		const FDreamCityAdverts& Table = Tables[Pick.Table];
		const FDreamCityAd& Ad = Table.Ads[Pick.Ad];
		const FVector Location = Point.Transform.GetLocation();
		const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
		const FVector2D Size = Point.Size;

		// Of the picture, the part the face shows: its middle, as much of it as the face's proportions hold.
		FVector2D From;
		FVector2D To;
		Shown(Table, Ad, Size, From, To);
		const FVector2D Half = 0.5 * Size;
		const FVector2D Flat[] = { { -Half.X, -Half.Y }, { Half.X, -Half.Y }, { Half.X, Half.Y }, { -Half.X, -Half.Y }, { Half.X, Half.Y }, { -Half.X, Half.Y } };
		TArray<FVector> Corners;
		TArray<FVector2D> Flats;
		if (!Lettering::Stand(Flat, Location, Forward, PictureLift, Corners, Flats))
		{
			return false;
		}
		Out = FDreamCityAdvert();
		Out.Pick = Pick;
		Out.Material = MaterialOf(Table, Point.Lit);
		Out.Corners = MoveTemp(Corners);
		Out.UVs.Reserve(Flats.Num());
		for (const FVector2D& Each : Flats)
		{
			// cm, as a surface keeps its first texture coordinates: 100 the picture's whole width or height.
			Out.UVs.Emplace(100.0 * FMath::Lerp(From.X, To.X, (Each.X + Half.X) / Size.X), 100.0 * FMath::Lerp(From.Y, To.Y, (Half.Y - Each.Y) / Size.Y));
		}
		const int32 Versions = Ad.Cells.Num();
		Out.Cells = FVector2f(static_cast<float>(Ad.Cells[Pick.Version]), static_cast<float>(Ad.Cells[(Pick.Version + 1) % Versions]));
		FDreamCityRandom Turn(DreamCity::SeedFor(Point.Instance.Value, TEXT("ad/turn")));
		Out.Span = FVector2f(static_cast<float>(FMath::Max(Ad.Span.X, 1)), static_cast<float>(Turn.Fraction()));
		// A city that lays its words in an atlas: every face keeps where its corners fall in its word's cell, none by default.
		if (!Cells.IsEmpty())
		{
			Out.bWordsLaid = true;
			Out.WordUVs.Init(FVector2f(-1.0f, -1.0f), Out.Corners.Num());
			Out.Ink = Ad.Ink;
		}

		// Its brand's word over it where its ad says, in its brand's face, else the face that writes every script.
		DreamCity::Words::FWord Word;
		FVector2D Middle = FVector2D::ZeroVector;
		FVector2D Room = FVector2D::ZeroVector;
		if (WordOnFace(Point, Pick, Tables, Brands, Word, Middle, Room))
		{
			// A file face's word from its cell alone, its font never read (DreamCity::Words::ScaleOnFace); none where the atlas
			// has it not.
			if (Lettering::IsFileFace(Word.Font))
			{
				const FDreamCityWordCell* Cell = Cells.IsEmpty() ? nullptr : DreamCity::Words::Find(Cells, Word);
				const double Scale = Cell ? DreamCity::Words::ScaleOnFace(*Cell, Room) : 0.0;
				if (Cell && Scale > 0.0)
				{
					for (int32 Index = 0; Index < Flats.Num(); ++Index)
					{
						Out.WordUVs[Index] = DreamCity::Words::LocalAt(*Cell, Scale, Middle, Flats[Index]);
					}
					Out.WordCell = FVector4f(Cell->Origin.X, Cell->Origin.Y, Cell->Size.X, Cell->Size.Y);
				}
				return true;
			}
			TArray<FVector2D> Shape;
			FString Missing;
			const bool bShaped = Lettering::ShapeSign(Word.Text, Word.Font, Room.X, Room.Y, Shape, &Missing, DreamCity::Words::FindShaped(Shaped, Word.Text, Word.Font));
			if (OutMissing)
			{
				OutMissing->Append(Missing);
			}
			// Drawn from the atlas where it has the word: the picture's corners where they fall in the word's cell.
			const FDreamCityWordCell* Cell = Cells.IsEmpty() || !bShaped || Shape.IsEmpty() ? nullptr : DreamCity::Words::Find(Cells, Word);
			const double Scale = Cell ? DreamCity::Words::ScaleOf(*Cell, Shape) : 0.0;
			if (Cell && Scale > 0.0)
			{
				for (int32 Index = 0; Index < Flats.Num(); ++Index)
				{
					Out.WordUVs[Index] = DreamCity::Words::LocalAt(*Cell, Scale, Middle, Flats[Index]);
				}
				Out.WordCell = FVector4f(Cell->Origin.X, Cell->Origin.Y, Cell->Size.X, Cell->Size.Y);
				return true;
			}
			for (FVector2D& Each : Shape)
			{
				Each += Middle;
			}
			Out.Words.Material = Point.Lit == EDreamCityAdLit::Back ? LitWordsMaterial : WordsMaterial;
			Out.Words.Colour = Ad.Ink;
			if (!bShaped || Shape.IsEmpty() || !Lettering::Stand(Shape, Location, Forward, WordsLift, Out.Words.Corners, Out.Words.UVs))
			{
				Out.Words = FDreamCityLetters();
			}
		}
		return true;
	}

	bool WordOf(const FDreamCityGrammarPoint& Point, const FDreamCityAdPick& Pick, const TConstArrayView<FDreamCityAdverts> Tables, const TConstArrayView<FDreamCityBrand> Brands,
		DreamCity::Words::FWord& Out)
	{
		FVector2D Middle;
		FVector2D Room;
		return WordOnFace(Point, Pick, Tables, Brands, Out, Middle, Room);
	}

	void WordsOf(const TConstArrayView<FDreamCityGrammarPoint> Points, const FDreamCityBrand* Shop, const TConstArrayView<FDreamCityAdverts> Tables,
		const TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<FString>* OutMaterials)
	{
		if (Tables.IsEmpty())
		{
			return;
		}
		const TArray<FDreamCityAdPick> Picks = Choose(Points, Shop, Tables, Brands);
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (OutMaterials && IsPicked(Picks[Index], Tables))
			{
				OutMaterials->AddUnique(MaterialOf(Tables[Picks[Index].Table], Points[Index].Lit));
			}
			DreamCity::Words::FWord Word;
			if (WordOf(Points[Index], Picks[Index], Tables, Brands, Word))
			{
				Out.AddUnique(MoveTemp(Word));
			}
		}
	}

	TArray<FDreamCityAdvert> AdvertSigns(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FDreamCityAdverts> Tables,
		const TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		TArray<FDreamCityAdvert> Out;
		if (Tables.IsEmpty())
		{
			return Out;
		}
		const TArray<FDreamCityAdPick> Picks = Choose(Points, DreamCity::Brands::BrandOf(Lot, Brands), Tables, Brands);
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			FDreamCityAdvert Advert;
			if (Draw(Points[Index], Picks[Index], Tables, Brands, Advert, OutMissing, Cells, Shaped))
			{
				Out.Add(MoveTemp(Advert));
			}
		}
		return Out;
	}

	const FDreamCityBrand* BrandOf(const TConstArrayView<FDreamCityAdverts> Tables, const TConstArrayView<FDreamCityBrand> Brands, const int32 Table, const int32 Ad)
	{
		return Tables.IsValidIndex(Table) && Tables[Table].Ads.IsValidIndex(Ad) ? FindBrand(Brands, Tables[Table].Ads[Ad].Brand) : nullptr;
	}
}
