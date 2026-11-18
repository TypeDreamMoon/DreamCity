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
		FDreamCityAdvert& Out, FString* OutMissing)
	{
		if (!Pick.IsSet() || !Tables.IsValidIndex(Pick.Table) || !Tables[Pick.Table].Ads.IsValidIndex(Pick.Ad) || !Tables[Pick.Table].Ads[Pick.Ad].Cells.IsValidIndex(Pick.Version))
		{
			return false;
		}
		const FDreamCityAdverts& Table = Tables[Pick.Table];
		const FDreamCityAd& Ad = Table.Ads[Pick.Ad];
		const FVector Location = Point.Transform.GetLocation();
		const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
		const FVector2D Size = Point.Size;

		// Of the picture, the part the face shows: its middle, as much of it as the face's proportions hold.
		const double Face = Size.X / Size.Y;
		const double Picture = ShapeOf(Table, Ad);
		FVector2D From(0.0, 0.0);
		FVector2D To(1.0, 1.0);
		if (Face < Picture)
		{
			From.X = 0.5 - 0.5 * Face / Picture;
			To.X = 0.5 + 0.5 * Face / Picture;
		}
		else
		{
			From.Y = 0.5 - 0.5 * Picture / Face;
			To.Y = 0.5 + 0.5 * Picture / Face;
		}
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

		// Its brand's word over it where its ad says, in its brand's face, else the face that writes every script.
		const FDreamCityBrand* Brand = FindBrand(Brands, Ad.Brand);
		FVector2D Middle = FVector2D::ZeroVector;
		FVector2D Room = FVector2D::ZeroVector;
		if (Brand && !Brand->Word.TrimStartAndEnd().IsEmpty() && WordsOnFace(Ad.Words, From, To, Size, Middle, Room))
		{
			const FString Default = Lettering::DefaultFont();
			const FString Font = DreamCity::Brands::FontFile(Brand->Font);
			TArray<FVector2D> Shape;
			FString Missing;
			bool bShaped = Lettering::ShapeSign(Brand->Word, Font, Room.X, Room.Y, Shape, &Missing);
			if (!Missing.IsEmpty() && Font != Default)
			{
				Shape.Reset();
				Missing.Reset();
				bShaped = Lettering::ShapeSign(Brand->Word, Default, Room.X, Room.Y, Shape, &Missing);
			}
			if (OutMissing)
			{
				OutMissing->Append(Missing);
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

	TArray<FDreamCityAdvert> AdvertSigns(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FDreamCityAdverts> Tables,
		const TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing)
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
			if (Draw(Points[Index], Picks[Index], Tables, Brands, Advert, OutMissing))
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
