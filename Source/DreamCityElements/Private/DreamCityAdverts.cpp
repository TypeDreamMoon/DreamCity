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
			// An ad of texts writes them instead.
			if (!Brand || !Ad.Texts.IsEmpty() || Brand->Word.TrimStartAndEnd().IsEmpty() || !WordsOnFace(Ad.Words, From, To, Point.Size, OutMiddle, OutRoom))
			{
				return false;
			}
			// In its brand's face, else the face that writes every script.
			Out.Text = Brand->Word;
			Out.Font = Lettering::FaceFor(Brand->Word, DreamCity::Brands::FaceOf(*Brand));
			Out.bUpright = Lettering::SignUpright(Brand->Word, OutRoom.X, OutRoom.Y);
			return true;
		}

		/** The face an ad's text is written in: its own, else its brand's; its brand's word in the face that writes it, as a
		 *  sign of the brand writes it. */
		FString FaceOfText(const FDreamCityAdText& Text, const FDreamCityBrand& Brand)
		{
			const FString Face = Text.Font.IsEmpty() ? DreamCity::Brands::FaceOf(Brand) : Text.Font;
			return Text.bBrand ? Lettering::FaceFor(Brand.Word, Face) : Face;
		}

		/** An ad's text's lines, trimmed: its own, or its brand's word. */
		TArray<FString> LinesOf(const FDreamCityAdText& Text, const FDreamCityBrand& Brand)
		{
			TArray<FString> Out;
			for (const FString& Line : Text.bBrand ? TArray<FString>{ Brand.Word } : Text.Lines)
			{
				if (!Line.TrimStartAndEnd().IsEmpty())
				{
					Out.Add(Line.TrimStartAndEnd());
				}
			}
			return Out;
		}

		/** One line of an ad's text: its word; its cell, where the atlas has it; and how far it runs, ems -- along a line its
		 *  advance, upright its characters -- 0 where it cannot be told, a file face's the atlas has not. */
		struct FTextLine
		{
			DreamCity::Words::FWord Word;
			const FDreamCityWordCell* Cell = nullptr;
			double Run = 0.0;
		};

		TArray<FTextLine> TextLines(const FDreamCityAdText& Text, const FDreamCityBrand& Brand, const TConstArrayView<FDreamCityWordCell> Cells,
			const TConstArrayView<FDreamCityShapedLine> Shaped)
		{
			TArray<FTextLine> Out;
			const FString Face = FaceOfText(Text, Brand);
			for (const FString& Line : LinesOf(Text, Brand))
			{
				FTextLine& Each = Out.AddDefaulted_GetRef();
				Each.Word = DreamCity::Words::FWord{ Line, Face, Text.bUpright };
				Each.Cell = Cells.IsEmpty() ? nullptr : DreamCity::Words::Find(Cells, Each.Word);
				if (Text.bUpright)
				{
					Each.Run = Lettering::CharactersOf(Line);
				}
				else if (Each.Cell && Each.Cell->Advance > 0.0f)
				{
					Each.Run = Each.Cell->Advance;
				}
				else if (!Lettering::IsFileFace(Face))
				{
					Each.Run = Lettering::AdvanceOf(Line, Face, DreamCity::Words::FindShaped(Shaped, Line, Face));
				}
			}
			return Out;
		}

		/** A flat quad Middle +- Half on a face Size big, cut to it, as two triangles; false where none of it is on the face. */
		bool QuadOn(const FVector2D& Middle, const FVector2D& Half, const FVector2D& Size, TArray<FVector2D>& Out)
		{
			const FVector2D Edge = 0.5 * Size;
			const FVector2D Low(FMath::Max(Middle.X - Half.X, -Edge.X), FMath::Max(Middle.Y - Half.Y, -Edge.Y));
			const FVector2D High(FMath::Min(Middle.X + Half.X, Edge.X), FMath::Min(Middle.Y + Half.Y, Edge.Y));
			if (Low.X >= High.X || Low.Y >= High.Y)
			{
				return false;
			}
			Out = { Low, { High.X, Low.Y }, High, Low, High, { Low.X, High.Y } };
			return true;
		}

		/**
		 * One of an ad's texts over its picture, the face showing From to To of it, Size big, at Location facing Forward -- lying
		 * on the face as it leans where bLeans: each line a quad of its cell -- or, of an engine face along a line the atlas has
		 * not, its triangles -- and its rule, into Out (DreamCity::Adverts::Draw).
		 */
		void DrawText(const FDreamCityAdText& Text, const FDreamCityBrand& Brand, const FColor& AdInk, const FVector2D& From, const FVector2D& To, const FVector2D& Size,
			const FVector& Location, const FVector& Forward, const bool bLeans, const FString& Print, const TConstArrayView<FDreamCityWordCell> Cells,
			const TConstArrayView<FDreamCityShapedLine> Shaped, TArray<FDreamCityLetters>& Out, FString* OutMissing)
		{
			FVector2D Middle;
			FVector2D Room;
			if (!WordsOnFace(Text.Box, From, To, Size, Middle, Room))
			{
				return;
			}
			TArray<FTextLine> Lines = TextLines(Text, Brand, Cells, Shaped);
			Lines.RemoveAll([](const FTextLine& Line) { return Line.Run <= 0.0; });
			if (Lines.IsEmpty())
			{
				return;
			}
			// One em for them all: the largest at which every line runs within the box's length and the lines, Leading ems apart,
			// within its depth -- across for upright columns, down for lines along.
			const bool bUpright = Text.bUpright;
			const double Leading = Text.Leading;
			const double Along = bUpright ? Room.Y : Room.X;
			const double Across = bUpright ? Room.X : Room.Y;
			double Em = Across / (1.0 + Leading * (Lines.Num() - 1));
			double Longest = 0.0;
			for (const FTextLine& Line : Lines)
			{
				Em = FMath::Min(Em, Along / Line.Run);
				Longest = FMath::Max(Longest, Line.Run);
			}
			if (Em <= 0.0)
			{
				return;
			}
			Longest *= Em;
			const double Block = Em * (1.0 + Leading * (Lines.Num() - 1));
			const FColor Ink = Text.bInk ? Text.Ink : AdInk;
			// Where a run of a length stands along the box, as the text stands them: from its start -- the left, the top -- in
			// its middle, or to its end.
			const auto Placed = [&Text, Along](const double Length)
			{
				return Text.Align == EDreamCityTextAlign::Start ? -0.5 * (Along - Length) : Text.Align == EDreamCityTextAlign::End ? 0.5 * (Along - Length) : 0.0;
			};
			const auto At = [&Middle, bUpright](const double AlongAt, const double AcrossAt)
			{
				// Along a line runs right, a column down; the first line at the top, the first column at the right.
				return bUpright ? Middle + FVector2D(AcrossAt, -AlongAt) : Middle + FVector2D(AlongAt, AcrossAt);
			};
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				const FTextLine& Line = Lines[Index];
				const FVector2D Centre = At(Placed(Line.Run * Em), 0.5 * Block - Em * (0.5 + Leading * Index));
				FDreamCityLetters Letters;
				Letters.Material = Print;
				Letters.Colour = Ink;
				TArray<FVector2D> Flats;
				if (Line.Cell)
				{
					// Its cell as big as its em is to the em it is drawn at in its box.
					const FVector2D Box = DreamCity::Words::CellBox(*Line.Cell);
					const double InBox = Lettering::SignEm(bUpright, Lettering::CharactersOf(Line.Word.Text), Line.Run, Box.X, Box.Y);
					TArray<FVector2D> Quad;
					if (InBox <= 0.0 || !QuadOn(Centre, 0.5 * (Em / InBox) * Box, Size, Quad) || !Lettering::Stand(Quad, Location, Forward, WordsLift, Letters.Corners, Flats, bLeans))
					{
						continue;
					}
					for (const FVector2D& Flat : Flats)
					{
						Letters.UVs.Add(100.0 * FVector2D(DreamCity::Words::LocalAt(*Line.Cell, Em / InBox, Centre, Flat)));
					}
					Letters.Cell = FVector4f(Line.Cell->Origin.X, Line.Cell->Origin.Y, Line.Cell->Size.X, Line.Cell->Size.Y);
					Letters.Bolden = DreamCity::Words::BoldenOf(*Line.Cell);
				}
				else if (!bUpright && !Lettering::IsFileFace(Line.Word.Font))
				{
					TArray<FVector2D> Glyphs;
					FString Missing;
					if (!Lettering::Shape(Line.Word.Text, Line.Word.Font, Em, TNumericLimits<double>::Max(), Glyphs, &Missing, /*bCoarse=*/true) || Glyphs.IsEmpty())
					{
						continue;
					}
					if (OutMissing)
					{
						OutMissing->Append(Missing);
					}
					for (FVector2D& Glyph : Glyphs)
					{
						Glyph += Centre;
					}
					if (!Lettering::Stand(Glyphs, Location, Forward, WordsLift, Letters.Corners, Letters.UVs, bLeans))
					{
						continue;
					}
				}
				else
				{
					continue;
				}
				Out.Add(MoveTemp(Letters));
			}
			// Its rule: along its lines' side, as long as it says or as its longest line, standing as they do; a quad of a cell of
			// no size, solid.
			if (Text.Rule != EDreamCityTextRule::None)
			{
				const FVector2D Picture(Size.X / FMath::Max(To.X - From.X, UE_SMALL_NUMBER), Size.Y / FMath::Max(To.Y - From.Y, UE_SMALL_NUMBER));
				const double Length = Text.RuleLength > 0.0f ? Text.RuleLength * (bUpright ? Picture.Y : Picture.X) : Longest;
				const double Weight = Text.RuleWeight * Em;
				const double Off = 0.5 * Block + Text.RuleGap * Em + 0.5 * Weight;
				const bool bFirstSide = Text.Rule == EDreamCityTextRule::Above || Text.Rule == EDreamCityTextRule::Before;
				const FVector2D Centre = At(Placed(Length), bFirstSide ? Off : -Off);
				const FVector2D Half = bUpright ? FVector2D(0.5 * Weight, 0.5 * Length) : FVector2D(0.5 * Length, 0.5 * Weight);
				FDreamCityLetters Rule;
				Rule.Material = Print;
				Rule.Colour = Text.bRuleInk ? Text.RuleInk : Ink;
				Rule.Cell = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
				TArray<FVector2D> Quad;
				if (Weight > 0.0 && Length > 0.0 && QuadOn(Centre, Half, Size, Quad) && Lettering::Stand(Quad, Location, Forward, WordsLift, Rule.Corners, Rule.UVs, bLeans))
				{
					Out.Add(MoveTemp(Rule));
				}
			}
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
			// A face that says the only shape it shows takes pictures of that shape alone, uncut; any other one near its own.
			const bool bShape = Point.AdShape.X > 0.0f && Point.AdShape.Y > 0.0f;
			const auto Fits = [&](const FDreamCityAdverts& Table, const FDreamCityAd& Each)
			{
				const double Picture = ShapeOf(Table, Each);
				return bShape ? FMath::Abs(FMath::Loge(static_cast<double>(Point.AdShape.X) / Point.AdShape.Y / Picture)) <= ShapeExact
					: FMath::Loge(Face / Picture) <= ShapeTolerance && FMath::Loge(Face / Picture) >= -NarrowTolerance;
			};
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
						if (!Each.Cells.IsEmpty() && FindBrand(Brands, Each.Brand) && (Brand.IsNone() || Each.Brand == Brand) && Fits(Tables[Table], Each))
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
		if (!Lettering::Stand(Flat, Location, Forward, PictureLift, Corners, Flats, Point.bLeans))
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

		// Its texts over it, printed, in place of its brand's word.
		if (const FDreamCityBrand* Brand = Ad.Texts.IsEmpty() ? nullptr : FindBrand(Brands, Ad.Brand))
		{
			const FString Print = Point.Lit == EDreamCityAdLit::Back ? DreamCity::Words::PrintLitMaterial : DreamCity::Words::PrintMaterial;
			for (const FDreamCityAdText& Text : Ad.Texts)
			{
				DrawText(Text, *Brand, Ad.Ink, From, To, Size, Location, Forward, Point.bLeans, Print, Cells, Shaped, Out.Texts, OutMissing);
			}
			return true;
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
			if (!bShaped || Shape.IsEmpty() || !Lettering::Stand(Shape, Location, Forward, WordsLift, Out.Words.Corners, Out.Words.UVs, Point.bLeans))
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
		const TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<FString>* OutMaterials, TArray<TPair<DreamCity::Words::FWord, FString>>* OutTexts)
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
			// Its texts' lines, each with what it is printed in.
			const FDreamCityAd* Ad = IsPicked(Picks[Index], Tables) ? &Tables[Picks[Index].Table].Ads[Picks[Index].Ad] : nullptr;
			const FDreamCityBrand* Brand = Ad ? FindBrand(Brands, Ad->Brand) : nullptr;
			if (!Brand)
			{
				continue;
			}
			const FString Print = Points[Index].Lit == EDreamCityAdLit::Back ? DreamCity::Words::PrintLitMaterial : DreamCity::Words::PrintMaterial;
			for (const FDreamCityAdText& Text : Ad->Texts)
			{
				const FString Face = FaceOfText(Text, *Brand);
				for (const FString& Line : LinesOf(Text, *Brand))
				{
					const DreamCity::Words::FWord Written{ Line, Face, Text.bUpright };
					Out.AddUnique(Written);
					if (OutTexts)
					{
						OutTexts->AddUnique({ Written, Print });
					}
				}
			}
		}
	}

	FName KeyOf(const FDreamCityAd& Ad)
	{
		return Ad.Id.IsNone() ? Ad.Brand : Ad.Id;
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
