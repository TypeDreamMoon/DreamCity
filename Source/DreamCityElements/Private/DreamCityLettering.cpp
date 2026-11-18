// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLettering.h"

#include "ConstrainedDelaunay2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "HAL/CriticalSection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

THIRD_PARTY_INCLUDES_START
#include "ft2build.h"
#include FT_FREETYPE_H
#include FT_OUTLINE_H
THIRD_PARTY_INCLUDES_END

namespace DreamCityLetteringPrivate
{
	using DreamCityGeometry::FPolygon;

	/** How far a curve of an outline may stand off the straight pieces it is drawn with, as a share of the em; and the most
	 *  pieces one is cut into: for words read close to, a name plate's, and coarser for words read from across a street, a
	 *  sign's, which are many more and much bigger. */
	constexpr double CurveTolerance = 1.0 / 300.0;
	constexpr int32 MostCurveSteps = 8;
	constexpr double CoarseCurveTolerance = 1.0 / 40.0;
	constexpr int32 MostCoarseCurveSteps = 3;

	/** A glyph as drawn: its triangles' corners, three each, counter-clockwise, and how far it moves the pen on, in the font's
	 *  units, Y up. */
	struct FGlyph
	{
		TArray<FVector2D> Corners;
		double Advance = 0.0;
	};

	/** The outline of a glyph as FreeType walks it: each contour a ring, its curves drawn as straight pieces. */
	struct FWalk
	{
		TArray<TArray<FVector2D>> Contours;
		FVector2D Pen = FVector2D::ZeroVector;

		/** How far a curve may stand off its pieces, in the font's units, and the most pieces it is cut into. */
		double Tolerance = 1.0;
		int32 MostSteps = MostCurveSteps;

		/** As few pieces as keep a curve that bows Bow off its chord within Tolerance: the bow falls as the square of the pieces. */
		int32 StepsFor(const double Bow) const
		{
			return FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(Bow / FMath::Max(Tolerance, UE_DOUBLE_SMALL_NUMBER))), 1, MostSteps);
		}

		static FVector2D At(const FT_Vector* Point)
		{
			return FVector2D(static_cast<double>(Point->x), static_cast<double>(Point->y));
		}

		static int MoveTo(const FT_Vector* To, void* User)
		{
			FWalk& Walk = *static_cast<FWalk*>(User);
			Walk.Pen = At(To);
			Walk.Contours.AddDefaulted_GetRef().Add(Walk.Pen);
			return 0;
		}

		static int LineTo(const FT_Vector* To, void* User)
		{
			FWalk& Walk = *static_cast<FWalk*>(User);
			Walk.Pen = At(To);
			if (!Walk.Contours.IsEmpty())
			{
				Walk.Contours.Last().Add(Walk.Pen);
			}
			return 0;
		}

		static int ConicTo(const FT_Vector* Control, const FT_Vector* To, void* User)
		{
			FWalk& Walk = *static_cast<FWalk*>(User);
			const FVector2D From = Walk.Pen;
			const FVector2D C = At(Control);
			const FVector2D End = At(To);
			// A quadratic curve bows half as far off its chord as its control point stands off the chord's middle.
			const int32 Steps = Walk.StepsFor(FVector2D::Distance(C, (From + End) * 0.5) * 0.5);
			for (int32 Step = 1; Step <= Steps && !Walk.Contours.IsEmpty(); ++Step)
			{
				const double T = double(Step) / Steps;
				const double S = 1.0 - T;
				Walk.Contours.Last().Add(From * (S * S) + C * (2.0 * S * T) + End * (T * T));
			}
			Walk.Pen = End;
			return 0;
		}

		static int CubicTo(const FT_Vector* Control1, const FT_Vector* Control2, const FT_Vector* To, void* User)
		{
			FWalk& Walk = *static_cast<FWalk*>(User);
			const FVector2D From = Walk.Pen;
			const FVector2D C1 = At(Control1);
			const FVector2D C2 = At(Control2);
			const FVector2D End = At(To);
			// A cubic curve bows no more than three quarters as far as its control points stand off the chord.
			const double Off = FMath::Max(FVector2D::Distance(C1, FMath::Lerp(From, End, 1.0 / 3.0)), FVector2D::Distance(C2, FMath::Lerp(From, End, 2.0 / 3.0)));
			const int32 Steps = Walk.StepsFor(Off * 0.75);
			for (int32 Step = 1; Step <= Steps && !Walk.Contours.IsEmpty(); ++Step)
			{
				const double T = double(Step) / Steps;
				const double S = 1.0 - T;
				Walk.Contours.Last().Add(From * (S * S * S) + C1 * (3.0 * S * S * T) + C2 * (3.0 * S * T * T) + End * (T * T * T));
			}
			Walk.Pen = End;
			return 0;
		}
	};

	/** The filled shapes of an outline's contours: those wound the way the font fills, each with the contours wound the other
	 *  way that the smallest of them holds as its holes, made one where they overlap. */
	TArray<FPolygon> Filled(TArray<TArray<FVector2D>> Contours, const bool bClockwiseFills)
	{
		TArray<TArray<FVector2D>> Outers;
		TArray<TArray<FVector2D>> Holes;
		for (TArray<FVector2D>& Contour : Contours)
		{
			if (Contour.Num() > 1 && Contour[0].Equals(Contour.Last()))
			{
				Contour.Pop();
			}
			const double Area = DreamCityGeometry::SignedArea(Contour);
			if (Contour.Num() < 3 || FMath::IsNearlyZero(Area))
			{
				continue;
			}
			const bool bFill = (Area < 0.0) == bClockwiseFills;
			// Every ring counter-clockwise; a hole is turned the other way as it is added.
			if (Area < 0.0)
			{
				Algo::Reverse(Contour);
			}
			(bFill ? Outers : Holes).Add(MoveTemp(Contour));
		}
		TArray<FPolygon> Shapes;
		TArray<double> Areas;
		for (const TArray<FVector2D>& Outer : Outers)
		{
			Shapes.Emplace(UE::Geometry::FPolygon2d(Outer));
			Areas.Add(DreamCityGeometry::SignedArea(Outer));
		}
		for (TArray<FVector2D>& Hole : Holes)
		{
			int32 Holder = INDEX_NONE;
			for (int32 Index = 0; Index < Outers.Num(); ++Index)
			{
				if (DreamCityGeometry::PointInRing(Hole[0], Outers[Index]) && (Holder == INDEX_NONE || Areas[Index] < Areas[Holder]))
				{
					Holder = Index;
				}
			}
			if (Holder != INDEX_NONE)
			{
				Algo::Reverse(Hole);
				Shapes[Holder].AddHole(UE::Geometry::FPolygon2d(Hole), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
			}
		}
		TArray<FPolygon> United;
		return Shapes.Num() > 1 && UE::Geometry::PolygonsUnion(Shapes, United, /*bCopyInputOnFailure=*/true) ? United : Shapes;
	}

	/** A font read once: FreeType's face over the file's bytes, and the glyphs drawn from it so far. */
	class FFont
	{
	public:
		~FFont()
		{
			if (Face)
			{
				FT_Done_Face(Face);
			}
			if (Library)
			{
				FT_Done_FreeType(Library);
			}
		}

		bool Load(const FString& File)
		{
			if (!FFileHelper::LoadFileToArray(Bytes, *File) || Bytes.IsEmpty() || FT_Init_FreeType(&Library) != 0)
			{
				return false;
			}
			return FT_New_Memory_Face(Library, Bytes.GetData(), static_cast<FT_Long>(Bytes.Num()), 0, &Face) == 0 && Face->units_per_EM > 0;
		}

		double Em() const
		{
			return Face->units_per_EM;
		}

		/** Halfway between the font's ascent and descent, over the baseline. */
		double Middle() const
		{
			return (static_cast<double>(Face->ascender) + static_cast<double>(Face->descender)) * 0.5;
		}

		/** The glyph for Code, drawn the first time it is asked for -- coarsely or not -- null where the font has none. It stays
		 *  where it is however many more are drawn after it. */
		const FGlyph* Glyph(const uint32 Code, const bool bCoarse)
		{
			TMap<uint32, TUniquePtr<FGlyph>>& Glyphs = bCoarse ? CoarseGlyphs : FineGlyphs;
			if (const TUniquePtr<FGlyph>* Kept = Glyphs.Find(Code))
			{
				return Kept->Get();
			}
			const FT_UInt Index = FT_Get_Char_Index(Face, Code);
			if (Index == 0 || FT_Load_Glyph(Face, Index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP | FT_LOAD_IGNORE_TRANSFORM) != 0)
			{
				return nullptr;
			}
			FGlyph& Glyph = *Glyphs.Add(Code, MakeUnique<FGlyph>());
			Glyph.Advance = static_cast<double>(Face->glyph->advance.x);
			FT_Outline& Outline = Face->glyph->outline;
			if (Outline.n_contours <= 0)
			{
				return &Glyph;
			}
			FT_Outline_Funcs Funcs;
			Funcs.move_to = &FWalk::MoveTo;
			Funcs.line_to = &FWalk::LineTo;
			Funcs.conic_to = &FWalk::ConicTo;
			Funcs.cubic_to = &FWalk::CubicTo;
			Funcs.shift = 0;
			Funcs.delta = 0;
			FWalk Walk;
			Walk.Tolerance = Em() * (bCoarse ? CoarseCurveTolerance : CurveTolerance);
			Walk.MostSteps = bCoarse ? MostCoarseCurveSteps : MostCurveSteps;
			if (FT_Outline_Decompose(&Outline, &Funcs, &Walk) != 0)
			{
				return &Glyph;
			}
			// TrueType fills its outer contours clockwise, PostScript counter-clockwise.
			const bool bClockwiseFills = FT_Outline_Get_Orientation(&Outline) == FT_ORIENTATION_TRUETYPE;
			for (const FPolygon& Shape : Filled(MoveTemp(Walk.Contours), bClockwiseFills))
			{
				TArray<UE::Geometry::TVector2<double>> Vertices;
				const TArray<UE::Geometry::FIndex3i> Triangles = UE::Geometry::ConstrainedDelaunayTriangulateWithVertices<double>(Shape, Vertices);
				for (const UE::Geometry::FIndex3i& Triangle : Triangles)
				{
					const FVector2D A(Vertices[Triangle.A].X, Vertices[Triangle.A].Y);
					FVector2D B(Vertices[Triangle.B].X, Vertices[Triangle.B].Y);
					FVector2D C(Vertices[Triangle.C].X, Vertices[Triangle.C].Y);
					if (FVector2D::CrossProduct(B - A, C - A) < 0.0)
					{
						Swap(B, C);
					}
					Glyph.Corners.Append({ A, B, C });
				}
			}
			return &Glyph;
		}

	private:
		TArray<uint8> Bytes;
		FT_Library Library = nullptr;
		FT_Face Face = nullptr;
		TMap<uint32, TUniquePtr<FGlyph>> FineGlyphs;
		TMap<uint32, TUniquePtr<FGlyph>> CoarseGlyphs;
	};

	FCriticalSection FontsLock;

	/** The fonts read so far, by file; a file that could not be read is kept as none. */
	TMap<FString, TUniquePtr<FFont>>& Fonts()
	{
		static TMap<FString, TUniquePtr<FFont>> Kept;
		return Kept;
	}

	/** The characters of Text, a surrogate pair as the one character it is. */
	TArray<uint32> CodesOf(const FString& Text)
	{
		TArray<uint32> Codes;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			const uint32 Char = static_cast<uint32>(Text[Index]);
			if (Char >= 0xD800 && Char <= 0xDBFF && Index + 1 < Text.Len())
			{
				const uint32 Low = static_cast<uint32>(Text[Index + 1]);
				if (Low >= 0xDC00 && Low <= 0xDFFF)
				{
					Codes.Add(0x10000 + ((Char - 0xD800) << 10) + (Low - 0xDC00));
					++Index;
					continue;
				}
			}
			Codes.Add(Char);
		}
		return Codes;
	}
}

namespace DreamCity::Lettering
{
	using namespace DreamCityLetteringPrivate;

	FString DefaultFont()
	{
		return FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/DroidSansFallback.ttf"));
	}

	bool Shape(const FString& Text, const FString& FontFile, const double Height, const double Width, TArray<FVector2D>& OutCorners, FString* OutMissing, const bool bCoarse)
	{
		OutCorners.Reset();
		FScopeLock Lock(&FontsLock);
		TUniquePtr<FFont>& Font = Fonts().FindOrAdd(FPaths::ConvertRelativePathToFull(FontFile));
		if (!Font)
		{
			TUniquePtr<FFont> Read = MakeUnique<FFont>();
			if (!Read->Load(FontFile))
			{
				return false;
			}
			Font = MoveTemp(Read);
		}

		// The glyphs along the line, each at its pen; a character the font lacks is a space half an em wide.
		TArray<TPair<const FGlyph*, double>> Line;
		double Pen = 0.0;
		for (const uint32 Code : CodesOf(Text))
		{
			const FGlyph* Glyph = Font->Glyph(Code, bCoarse);
			if (!Glyph)
			{
				if (OutMissing && !FChar::IsWhitespace(static_cast<TCHAR>(Code)))
				{
					OutMissing->AppendChar(static_cast<TCHAR>(Code));
				}
				Pen += Font->Em() * 0.5;
				continue;
			}
			Line.Emplace(Glyph, Pen);
			Pen += Glyph->Advance;
		}
		double Scale = Height / Font->Em();
		if (Pen * Scale > Width && Pen > 0.0)
		{
			Scale = Width / Pen;
		}
		const FVector2D Middle(Pen * 0.5, Font->Middle());
		for (const TPair<const FGlyph*, double>& Placed : Line)
		{
			for (const FVector2D& Corner : Placed.Key->Corners)
			{
				OutCorners.Add((Corner + FVector2D(Placed.Value, 0.0) - Middle) * Scale);
			}
		}
		return true;
	}

	bool ShapeSign(const FString& Text, const FString& FontFile, const double Width, const double Height, TArray<FVector2D>& OutCorners, FString* OutMissing)
	{
		OutCorners.Reset();
		if (Width <= 0.0 || Height <= 0.0)
		{
			return true;
		}
		TArray<FString> Characters;
		for (const uint32 Code : CodesOf(Text.TrimStartAndEnd()))
		{
			FString Character;
			if (Code >= 0x10000)
			{
				Character.AppendChar(static_cast<TCHAR>(0xD800 + ((Code - 0x10000) >> 10)));
				Character.AppendChar(static_cast<TCHAR>(0xDC00 + ((Code - 0x10000) & 0x3FF)));
			}
			else
			{
				Character.AppendChar(static_cast<TCHAR>(Code));
			}
			Characters.Add(MoveTemp(Character));
		}
		if (Characters.IsEmpty())
		{
			return true;
		}
		const double Across = Width * (1.0 - 2.0 * SignMargin);
		const double Up = Height * (1.0 - 2.0 * SignMargin);
		// Across a face half again as high as it is wide, a character a line, down from the top.
		if (SignUpright(Text, Width, Height))
		{
			const double Em = FMath::Min(Across, Up / Characters.Num());
			for (int32 Index = 0; Index < Characters.Num(); ++Index)
			{
				TArray<FVector2D> One;
				if (!Shape(Characters[Index], FontFile, Em, Across, One, OutMissing, /*bCoarse=*/true))
				{
					return false;
				}
				const double Middle = (0.5 * (Characters.Num() - 1) - Index) * Em;
				for (const FVector2D& Corner : One)
				{
					OutCorners.Add(Corner + FVector2D(0.0, Middle));
				}
			}
			return true;
		}
		return Shape(Text.TrimStartAndEnd(), FontFile, Up * SignLine, Across, OutCorners, OutMissing, /*bCoarse=*/true);
	}

	bool SignUpright(const FString& Text, const double Width, const double Height)
	{
		return Width > 0.0 && Height >= Width * 1.5 && CodesOf(Text.TrimStartAndEnd()).Num() > 1;
	}

	int32 CharactersOf(const FString& Text)
	{
		return CodesOf(Text).Num();
	}

	FString FaceFor(const FString& Text, const FString& FontFile)
	{
		const FString Default = DefaultFont();
		if (FontFile == Default)
		{
			return FontFile;
		}
		TArray<FVector2D> Corners;
		FString Missing;
		const bool bRead = Shape(Text.TrimStartAndEnd(), FontFile, 1.0, UE_DOUBLE_BIG_NUMBER, Corners, &Missing, /*bCoarse=*/true);
		return !bRead || Missing.IsEmpty() ? FontFile : Default;
	}

	bool ShapeTimetable(const FString& Title, const TConstArrayView<FString> Stops, const int32 Here, const FString& FontFile, const double Width, const double Height,
		TArray<FVector2D>& OutCorners, FString* OutMissing)
	{
		OutCorners.Reset();
		if (Width <= 0.0 || Height <= 0.0)
		{
			return true;
		}
		const double Across = Width * (1.0 - 2.0 * SignMargin);
		const double Up = Height * (1.0 - 2.0 * SignMargin);
		// How wide a line is written an em high, so all are written at one size: the widest that fits.
		TArray<FVector2D> Shaped;
		const auto WidthAtEm = [&FontFile, &Shaped](const FString& Text)
		{
			if (Text.IsEmpty() || !Shape(Text, FontFile, 1.0, TNumericLimits<float>::Max(), Shaped, nullptr, /*bCoarse=*/true) || Shaped.IsEmpty())
			{
				return 0.0;
			}
			double Low = TNumericLimits<double>::Max();
			double High = TNumericLimits<double>::Lowest();
			for (const FVector2D& Corner : Shaped)
			{
				Low = FMath::Min(Low, Corner.X);
				High = FMath::Max(High, Corner.X);
			}
			return High - Low;
		};
		double Widest = 0.0;
		for (const FString& Stop : Stops)
		{
			Widest = FMath::Max(Widest, WidthAtEm(Stop.TrimStartAndEnd()));
		}
		const double TitleWidth = WidthAtEm(Title.TrimStartAndEnd()) * TimetableHead;
		// The stops' em: all the lines within the face, and the widest of them and the title across it.
		double Em = Up / (TimetableHeadLine + Stops.Num() * TimetableLine);
		Em = Widest > 0.0 ? FMath::Min(Em, Across / (TimetableIndent + Widest)) : Em;
		Em = TitleWidth > 0.0 ? FMath::Min(Em, Across / TitleWidth) : Em;
		const auto Add = [&OutCorners](const TArray<FVector2D>& Lines, const FVector2D& Offset)
		{
			for (const FVector2D& Corner : Lines)
			{
				OutCorners.Add(Corner + Offset);
			}
		};
		if (!Title.TrimStartAndEnd().IsEmpty())
		{
			if (!Shape(Title.TrimStartAndEnd(), FontFile, Em * TimetableHead, Across, Shaped, OutMissing, /*bCoarse=*/true))
			{
				return false;
			}
			Add(Shaped, FVector2D(0.0, Up * 0.5 - Em * TimetableHeadLine * 0.5));
		}
		// Each stop's name from the left, after the room for the mark.
		const double Indent = Em * TimetableIndent;
		for (int32 Index = 0; Index < Stops.Num(); ++Index)
		{
			const double Middle = Up * 0.5 - Em * TimetableHeadLine - (Index + 0.5) * Em * TimetableLine;
			if (Index == Here)
			{
				if (!Shape(TimetableHere, FontFile, Em, Indent, Shaped, OutMissing, /*bCoarse=*/true))
				{
					return false;
				}
				Add(Shaped, FVector2D(-Across * 0.5 + Indent * 0.4, Middle));
			}
			const FString Name = Stops[Index].TrimStartAndEnd();
			if (Name.IsEmpty())
			{
				continue;
			}
			if (!Shape(Name, FontFile, Em, Across - Indent, Shaped, OutMissing, /*bCoarse=*/true))
			{
				return false;
			}
			double Left = TNumericLimits<double>::Max();
			for (const FVector2D& Corner : Shaped)
			{
				Left = FMath::Min(Left, Corner.X);
			}
			Add(Shaped, FVector2D(Shaped.IsEmpty() ? 0.0 : -Across * 0.5 + Indent - Left, Middle));
		}
		return true;
	}

	bool Stand(TConstArrayView<FVector2D> Corners, const FVector& Location, const FVector& Forward, const double Lift, TArray<FVector>& OutWorld, TArray<FVector2D>& OutUVs)
	{
		const FVector Facing = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal();
		if (Facing.IsZero())
		{
			return false;
		}
		// Read from in front: the reader's right is Facing x Up. A triangle counter-clockwise in (Right, Up) faces away from
		// the reader, so each is laid the other way round.
		const FVector Right = FVector::CrossProduct(Facing, FVector::UpVector);
		const FVector Origin = Location + Facing * Lift;
		OutWorld.Reserve(OutWorld.Num() + Corners.Num());
		OutUVs.Reserve(OutUVs.Num() + Corners.Num());
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			for (const int32 Corner : { 0, 2, 1 })
			{
				const FVector2D& Flat = Corners[Index + Corner];
				OutWorld.Add(Origin + Right * Flat.X + FVector::UpVector * Flat.Y);
				OutUVs.Add(Flat);
			}
		}
		return true;
	}

	bool AddLettering(FDreamCitySurfaceMesh& Mesh, const FString& Text, const FVector& Location, const FVector& Forward, const double Height, const double Width,
		const double Lift, const FString& FontFile, FString* OutMissing)
	{
		TArray<FVector2D> Corners;
		if (FVector(Forward.X, Forward.Y, 0.0).IsNearlyZero() || !Shape(Text, FontFile, Height, Width, Corners, OutMissing))
		{
			return false;
		}
		TArray<FVector> World;
		TArray<FVector2D> UVs;
		Stand(Corners, Location, Forward, Lift, World, UVs);
		Mesh.AddWeldedTriangles(World, UVs);
		return true;
	}

	bool StandSign(const FString& Text, const FVector& Location, const FVector& Forward, const double Width, const double Height, const FString& FontFile,
		TArray<FVector>& OutCorners, TArray<FVector2D>& OutUVs, FString* OutMissing)
	{
		TArray<FVector2D> Corners;
		if (FVector(Forward.X, Forward.Y, 0.0).IsNearlyZero() || !ShapeSign(Text, FontFile, Width, Height, Corners, OutMissing))
		{
			return false;
		}
		return Stand(Corners, Location, Forward, SignWordsLift, OutCorners, OutUVs);
	}
}
