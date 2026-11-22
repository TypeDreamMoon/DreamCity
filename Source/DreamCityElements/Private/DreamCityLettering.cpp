// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLettering.h"

#include "ConstrainedDelaunay2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityWords.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "HAL/CriticalSection.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Optional.h"
#include "Misc/ScopeLock.h"
#include "Templates/Function.h"

THIRD_PARTY_INCLUDES_START
#include "ft2build.h"
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H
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

	/** And finer than either for an atlas of words, which draws a glyph's outline into its texels, where pieces cost nothing
	 *  on screen: within a thousandth of the em, sixteen pieces at most. */
	constexpr double OutlineCurveTolerance = 1.0 / 1000.0;
	constexpr int32 MostOutlineCurveSteps = 16;

	/** How a glyph is drawn: filled with triangles, its curves as a name plate's or as a sign's; or its outline alone, its
	 *  curves as an atlas of words draws them. */
	enum class EDetail : uint8
	{
		Fine,
		Coarse,
		Outline,
	};

	/** A glyph as drawn: its triangles' corners, three each, counter-clockwise -- or, drawn as its outline, its contours, each
	 *  a ring -- and how far it moves the pen on, in the font's units, Y up. */
	struct FGlyph
	{
		TArray<FVector2D> Corners;
		TArray<TArray<FVector2D>> Rings;
		double Advance = 0.0;
	};

	/** Where a glyph goes on a line: a point P of it stands at (P * Ratio + (Pen, Rise) - Middle) * Scale, and Shift on from
	 *  there where it has one -- the line's place on an upright sign. Ratio is 1 and Rise 0 but for a glyph the engine shaped,
	 *  of another face than the line's (its em over the line's face's) or set off the line. */
	struct FPlace
	{
		double Pen = 0.0;
		double Rise = 0.0;
		double Ratio = 1.0;
		FVector2D Middle = FVector2D::ZeroVector;
		double Scale = 1.0;
		TOptional<FVector2D> Shift;

		FVector2D At(const FVector2D& P) const
		{
			const FVector2D Out = (P * Ratio + FVector2D(Pen, Rise) - Middle) * Scale;
			return Shift.IsSet() ? Out + Shift.GetValue() : Out;
		}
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

	/** Contours as rings: the last point dropped where it closes the ring on the first, none of fewer than three points or of
	 *  no area. */
	TArray<TArray<FVector2D>> Rings(TArray<TArray<FVector2D>> Contours)
	{
		TArray<TArray<FVector2D>> Out;
		for (TArray<FVector2D>& Contour : Contours)
		{
			if (Contour.Num() > 1 && Contour[0].Equals(Contour.Last()))
			{
				Contour.Pop();
			}
			if (Contour.Num() >= 3 && !FMath::IsNearlyZero(DreamCityGeometry::SignedArea(Contour)))
			{
				Out.Add(MoveTemp(Contour));
			}
		}
		return Out;
	}

	/**
	 * The filled shapes of an outline's contours as the font fills them: wherever they wind round a point, either way, however
	 * they overlap -- each contour a polygon wound as it is, all made one by the non-zero rule (UE::Geometry::PolygonsUnion),
	 * each shape an outer ring and the holes in it. Should that fail, those wound the way the font fills, each with the
	 * contours wound the other way that the smallest of them holds as its holes, made one where they overlap.
	 */
	TArray<FPolygon> Filled(TArray<TArray<FVector2D>> Contours, const bool bClockwiseFills)
	{
		Contours = Rings(MoveTemp(Contours));
		TArray<FPolygon> Wound;
		for (const TArray<FVector2D>& Contour : Contours)
		{
			Wound.Emplace(UE::Geometry::FPolygon2d(Contour));
		}
		TArray<FPolygon> United;
		if (!Wound.IsEmpty() && UE::Geometry::PolygonsUnion(Wound, United, /*bCopyInputOnFailure=*/false))
		{
			return United;
		}
		TArray<TArray<FVector2D>> Outers;
		TArray<TArray<FVector2D>> Holes;
		for (TArray<FVector2D>& Contour : Contours)
		{
			const double Area = DreamCityGeometry::SignedArea(Contour);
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
		return Shapes.Num() > 1 && UE::Geometry::PolygonsUnion(Shapes, United, /*bCopyInputOnFailure=*/true) ? United : Shapes;
	}

	/** Characters that run along a line -- the long vowel mark, dashes, tildes, brackets -- an upright sign writes turned a
	 *  quarter clockwise where its face has no form of its own for upright text. */
	bool Turned(const uint32 Code)
	{
		return Code == 0x30FC || Code == 0xFF70 || Code == 0x301C || Code == 0xFF5E || Code == 0xFF0D || Code == 0x2025 || Code == 0x2026
			|| (Code >= 0x2010 && Code <= 0x2015) || (Code >= 0x3008 && Code <= 0x3011) || (Code >= 0x3014 && Code <= 0x301B)
			|| Code == '-' || Code == '~' || Code == '(' || Code == ')' || Code == '[' || Code == ']' || Code == '{' || Code == '}' || Code == '<' || Code == '>'
			|| Code == 0xFF08 || Code == 0xFF09 || Code == 0xFF3B || Code == 0xFF3D || Code == 0xFF5B || Code == 0xFF5D || Code == 0xFF1C || Code == 0xFF1E;
	}

	/** A table's bytes read big-endian, as OpenType keeps them; a read past their end marks them unreadable. */
	struct FBytes
	{
		TConstArrayView<uint8> Data;
		bool bGood = true;

		uint32 U16(const int64 At)
		{
			if (At < 0 || At + 2 > Data.Num())
			{
				bGood = false;
				return 0;
			}
			return (static_cast<uint32>(Data[static_cast<int32>(At)]) << 8) | Data[static_cast<int32>(At + 1)];
		}

		uint32 U32(const int64 At)
		{
			const uint32 High = U16(At);
			return (High << 16) | U16(At + 2);
		}
	};

	/**
	 * The glyphs a face writes upright text with in place of others, by glyph: the single substitutions of the vert and vrt2
	 * features of its GSUB table (OpenType), as their lookups come, the first a glyph meets kept. None where it has no such
	 * table, or one that cannot be read whole.
	 */
	TMap<uint32, uint32> VerticalForms(FT_Face Face)
	{
		TMap<uint32, uint32> Out;
		FT_ULong Length = 0;
		if (FT_Load_Sfnt_Table(Face, TTAG_GSUB, 0, nullptr, &Length) != 0 || Length < 10 || Length > 64u * 1024u * 1024u)
		{
			return Out;
		}
		TArray<uint8> Table;
		Table.SetNumUninitialized(static_cast<int32>(Length));
		if (FT_Load_Sfnt_Table(Face, TTAG_GSUB, 0, Table.GetData(), &Length) != 0)
		{
			return Out;
		}
		FBytes Bytes{ Table };
		const int64 FeatureList = Bytes.U16(6);
		const int64 LookupList = Bytes.U16(8);
		TArray<uint32> Lookups;
		const uint32 Features = Bytes.U16(FeatureList);
		for (uint32 Index = 0; Index < Features && Bytes.bGood; ++Index)
		{
			const int64 Record = FeatureList + 2 + 6 * Index;
			if (Record + 6 > Table.Num())
			{
				Bytes.bGood = false;
				break;
			}
			const uint8* Tag = Table.GetData() + Record;
			if (FMemory::Memcmp(Tag, "vert", 4) != 0 && FMemory::Memcmp(Tag, "vrt2", 4) != 0)
			{
				continue;
			}
			const int64 Feature = FeatureList + Bytes.U16(Record + 4);
			const uint32 Count = Bytes.U16(Feature + 2);
			for (uint32 Each = 0; Each < Count && Bytes.bGood; ++Each)
			{
				Lookups.AddUnique(Bytes.U16(Feature + 4 + 2 * Each));
			}
		}
		Lookups.Sort();
		const uint32 LookupCount = Bytes.U16(LookupList);
		for (const uint32 Lookup : Lookups)
		{
			if (Lookup >= LookupCount || !Bytes.bGood)
			{
				continue;
			}
			const int64 At = LookupList + Bytes.U16(LookupList + 2 + 2 * Lookup);
			const uint32 Type = Bytes.U16(At);
			const uint32 Subtables = Bytes.U16(At + 4);
			for (uint32 Sub = 0; Sub < Subtables && Bytes.bGood; ++Sub)
			{
				int64 Subtable = At + Bytes.U16(At + 6 + 2 * Sub);
				uint32 SubType = Type;
				// An extension lookup points on to the subtable it stands for.
				if (SubType == 7)
				{
					SubType = Bytes.U16(Subtable + 2);
					Subtable += Bytes.U32(Subtable + 4);
				}
				if (SubType != 1)
				{
					continue;
				}
				// The glyphs its coverage table names, each with its index in it.
				TArray<TPair<uint32, uint32>> Covered;
				const int64 Coverage = Subtable + Bytes.U16(Subtable + 2);
				const uint32 CoverageFormat = Bytes.U16(Coverage);
				const uint32 Entries = Bytes.U16(Coverage + 2);
				for (uint32 Entry = 0; Entry < Entries && Bytes.bGood; ++Entry)
				{
					if (CoverageFormat == 1)
					{
						Covered.Emplace(Bytes.U16(Coverage + 4 + 2 * Entry), Entry);
						continue;
					}
					const int64 Range = Coverage + 4 + 6 * Entry;
					const uint32 First = Bytes.U16(Range);
					const uint32 Last = Bytes.U16(Range + 2);
					const uint32 Start = Bytes.U16(Range + 4);
					if (CoverageFormat != 2 || Last < First)
					{
						Bytes.bGood = false;
						break;
					}
					for (uint32 Glyph = First; Glyph <= Last; ++Glyph)
					{
						Covered.Emplace(Glyph, Start + (Glyph - First));
					}
				}
				const uint32 Format = Bytes.U16(Subtable);
				const uint32 Delta = Bytes.U16(Subtable + 4);
				for (const TPair<uint32, uint32>& Each : Covered)
				{
					if (!Bytes.bGood || Out.Contains(Each.Key))
					{
						continue;
					}
					if (Format == 1)
					{
						Out.Add(Each.Key, (Each.Key + Delta) & 0xFFFF);
					}
					else if (Format == 2 && Each.Value < Delta)
					{
						Out.Add(Each.Key, Bytes.U16(Subtable + 6 + 2 * Each.Value));
					}
				}
			}
		}
		return Bytes.bGood ? Out : TMap<uint32, uint32>();
	}

	/** What a glyph is kept by besides its character: written upright in its face's form for it, or turned. */
	constexpr uint32 UprightForm = 1u << 30;
	constexpr uint32 UprightTurned = 1u << 31;
	/** And a glyph asked for by its index (FFont::GlyphAt), not its character. */
	constexpr uint32 ByIndex = 1u << 29;

	/** A font read once: FreeType's face over the file's bytes, its forms for upright text, and the glyphs drawn from it so far. */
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
			if (FT_New_Memory_Face(Library, Bytes.GetData(), static_cast<FT_Long>(Bytes.Num()), 0, &Face) != 0 || Face->units_per_EM <= 0)
			{
				return false;
			}
			Vertical = VerticalForms(Face);
			return true;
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

		/** The box of the outline of the glyph at Index, its control points', in the font's units; none where it cannot be
		 *  loaded. It loads the glyph: what was loaded before is gone. */
		TOptional<FBox2D> BoxOf(const FT_UInt Index) const
		{
			if (FT_Load_Glyph(Face, Index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP | FT_LOAD_IGNORE_TRANSFORM) != 0)
			{
				return {};
			}
			FT_BBox Box;
			FT_Outline_Get_CBox(&Face->glyph->outline, &Box);
			return FBox2D(FVector2D(static_cast<double>(Box.xMin), static_cast<double>(Box.yMin)), FVector2D(static_cast<double>(Box.xMax), static_cast<double>(Box.yMax)));
		}

		/** How finely Holds compares a form's shape with its base's -- each filled on a grid of this many points a side of its
		 *  own box -- and the share of the points either fills that both must. */
		static constexpr int32 ShapeGrid = 32;
		static constexpr double ShapeAlike = 0.7;

		/**
		 * Whether the glyph Form its table gives for Base in upright text is a form of it: of Base's box, moved or turned a quarter,
		 * each side within a fifth of itself or a twentieth of the em, and of its shape (ShapeHolds). A table that names other
		 * glyphs -- DroidSansFallback's gives a ring for the long vowel mark, two bars for a comma, a comma for a full stop, which
		 * is as big as one, and for a closing bracket the opening one's form -- is not believed, glyph by glyph.
		 */
		bool Holds(const FT_UInt Base, const FT_UInt Form)
		{
			if (const bool* Known = Checked.Find(Base))
			{
				return *Known;
			}
			const bool bHolds = BoxHolds(Base, Form) && ShapeHolds(Base, Form);
			Checked.Add(Base, bHolds);
			return bHolds;
		}

		/** Whether Form is of Base's box, moved or turned a quarter (Holds). */
		bool BoxHolds(const FT_UInt Base, const FT_UInt Form) const
		{
			const TOptional<FBox2D> Was = BoxOf(Base);
			const TOptional<FBox2D> Is = BoxOf(Form);
			if (!Was.IsSet() || !Is.IsSet())
			{
				return false;
			}
			const FVector2D A = Was->GetSize();
			const FVector2D B = Is->GetSize();
			const auto Near = [this](const double X, const double Y) { return FMath::Abs(X - Y) <= FMath::Max(0.2 * FMath::Max(X, Y), 0.05 * Em()); };
			return (Near(A.X, B.X) && Near(A.Y, B.Y)) || (Near(A.X, B.Y) && Near(A.Y, B.X));
		}

		/**
		 * Whether Form is of Base's shape (Holds): each filled on a grid of ShapeGrid points a side of its own box, at least
		 * ShapeAlike of the points either fills filled by both -- Form as it stands, moved, or turned a quarter clockwise back, as
		 * a form for upright text is turned. A face draws many of its forms afresh, a point more or less, a stroke's end shaped
		 * for running down; another glyph is of another shape, a closing bracket's form the opening one's turned the other way.
		 */
		bool ShapeHolds(const FT_UInt Base, const FT_UInt Form)
		{
			const TOptional<FBox2D> WasBox = BoxOf(Base);
			const TOptional<FBox2D> IsBox = BoxOf(Form);
			const FGlyph* Was = GlyphAt(Base, EDetail::Outline);
			const FGlyph* Is = GlyphAt(Form, EDetail::Outline);
			if (!WasBox.IsSet() || !IsBox.IsSet() || !Was || !Is)
			{
				return false;
			}
			// Point (I, J) of a grid, I across and J up, at Index I * ShapeGrid + J.
			const auto FilledOf = [](const FGlyph& Glyph, const FBox2D& Box)
			{
				TBitArray<> Out(false, ShapeGrid * ShapeGrid);
				const FVector2D Size = Box.GetSize();
				for (int32 I = 0; I < ShapeGrid; ++I)
				{
					for (int32 J = 0; J < ShapeGrid; ++J)
					{
						const FVector2D At = Box.Min + FVector2D((I + 0.5) / ShapeGrid * Size.X, (J + 0.5) / ShapeGrid * Size.Y);
						Out[I * ShapeGrid + J] = DreamCity::Lettering::Fills(Glyph.Rings, At);
					}
				}
				return Out;
			};
			const TBitArray<> A = FilledOf(*Was, *WasBox);
			const TBitArray<> B = FilledOf(*Is, *IsBox);
			// Turned a quarter clockwise, Base's point (u, v) of its box stands at (v, 1 - u) of the turned one's.
			const auto Alike = [&A, &B](const bool bTurned)
			{
				int32 Both = 0;
				int32 Either = 0;
				for (int32 I = 0; I < ShapeGrid; ++I)
				{
					for (int32 J = 0; J < ShapeGrid; ++J)
					{
						const bool bWas = bTurned ? A[(ShapeGrid - 1 - J) * ShapeGrid + I] : A[I * ShapeGrid + J];
						const bool bIs = B[I * ShapeGrid + J];
						Both += bWas && bIs ? 1 : 0;
						Either += bWas || bIs ? 1 : 0;
					}
				}
				return Either == 0 ? 1.0 : static_cast<double>(Both) / Either;
			};
			return Alike(false) >= ShapeAlike || Alike(true) >= ShapeAlike;
		}

		/** Whether the face's table names a form for upright text of Code's box but not of its shape: one a table believed by its
		 *  box alone would have written. */
		bool RefusesByShape(const uint32 Code)
		{
			const FT_UInt Index = FT_Get_Char_Index(Face, Code);
			const uint32* Form = Index == 0 ? nullptr : Vertical.Find(Index);
			return Form && BoxHolds(Index, *Form) && !ShapeHolds(Index, *Form);
		}

		/** The glyph for Code, drawn the first time it is asked for at Detail, null where the font has none. Upright, the face's
		 *  own form of it for upright text where it has one, else, where it runs along a line, turned a quarter clockwise about
		 *  the middle of its square; any other as it stands. It stays where it is however many more are drawn after it. */
		const FGlyph* Glyph(const uint32 Code, const EDetail Detail, const bool bUpright)
		{
			FT_UInt Index = FT_Get_Char_Index(Face, Code);
			if (Index == 0)
			{
				return nullptr;
			}
			uint32 Key = Code;
			bool bTurn = false;
			if (bUpright)
			{
				const uint32* Form = Vertical.Find(Index);
				if (Form && Holds(Index, *Form))
				{
					Index = *Form;
					Key = Code | UprightForm;
				}
				else if (Turned(Code))
				{
					bTurn = true;
					Key = Code | UprightTurned;
				}
			}
			return Draw(Index, Key, Detail, bTurn);
		}

		/** The glyph at Index of the face -- as the engine's shaping names glyphs -- drawn the first time it is asked for at
		 *  Detail, null for none. */
		const FGlyph* GlyphAt(const FT_UInt Index, const EDetail Detail)
		{
			return Index == 0 || Index >= static_cast<FT_UInt>(Face->num_glyphs) ? nullptr : Draw(Index, Index | ByIndex, Detail, /*bTurn=*/false);
		}

		/** Whether it has a glyph for Code. */
		bool Has(const uint32 Code) const
		{
			return FT_Get_Char_Index(Face, Code) != 0;
		}

		/** The glyph at Index, kept by Key, drawn the first time it is asked for at Detail -- turned a quarter clockwise about
		 *  the middle of its square where bTurn says -- null where it cannot be loaded. */
		const FGlyph* Draw(const FT_UInt Index, const uint32 Key, const EDetail Detail, const bool bTurn)
		{
			TMap<uint32, TUniquePtr<FGlyph>>& Glyphs = Drawn[static_cast<int32>(Detail)];
			if (const TUniquePtr<FGlyph>* Kept = Glyphs.Find(Key))
			{
				return Kept->Get();
			}
			if (FT_Load_Glyph(Face, Index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP | FT_LOAD_IGNORE_TRANSFORM) != 0)
			{
				return nullptr;
			}
			FGlyph& Glyph = *Glyphs.Add(Key, MakeUnique<FGlyph>());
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
			Walk.Tolerance = Em() * (Detail == EDetail::Coarse ? CoarseCurveTolerance : Detail == EDetail::Outline ? OutlineCurveTolerance : CurveTolerance);
			Walk.MostSteps = Detail == EDetail::Coarse ? MostCoarseCurveSteps : Detail == EDetail::Outline ? MostOutlineCurveSteps : MostCurveSteps;
			if (FT_Outline_Decompose(&Outline, &Funcs, &Walk) != 0)
			{
				return &Glyph;
			}
			// Turned a quarter clockwise about the middle of its square, which keeps how its contours wind.
			if (bTurn)
			{
				const FVector2D Centre(Glyph.Advance * 0.5, Middle());
				for (TArray<FVector2D>& Contour : Walk.Contours)
				{
					for (FVector2D& Point : Contour)
					{
						const FVector2D Off = Point - Centre;
						Point = Centre + FVector2D(Off.Y, -Off.X);
					}
				}
			}
			// Its outline as it is: filled where it winds round a point, however its contours overlap.
			if (Detail == EDetail::Outline)
			{
				for (TArray<FVector2D>& Contour : Walk.Contours)
				{
					if (Contour.Num() > 1 && Contour[0].Equals(Contour.Last()))
					{
						Contour.Pop();
					}
					if (Contour.Num() >= 3)
					{
						Glyph.Rings.Add(MoveTemp(Contour));
					}
				}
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
		/** Its forms for upright text, by glyph (VerticalForms), and whether each one asked for so far is believed (Holds). */
		TMap<uint32, uint32> Vertical;
		TMap<uint32, bool> Checked;
		/** The glyphs drawn so far, by detail. */
		TMap<uint32, TUniquePtr<FGlyph>> Drawn[3];
	};

	FCriticalSection FontsLock;

	/** The fonts read so far, by file; a file that could not be read is kept as none. */
	TMap<FString, TUniquePtr<FFont>>& Fonts()
	{
		static TMap<FString, TUniquePtr<FFont>> Kept;
		return Kept;
	}

	/** The font of a face, read from its file (DreamCity::Lettering::FontFileOf) the first time it is asked for; null where
	 *  it cannot be read. With FontsLock held. */
	FFont* FontOf(const FString& Face)
	{
		const FString File = DreamCity::Lettering::FontFileOf(Face);
		TUniquePtr<FFont>& Font = Fonts().FindOrAdd(FPaths::ConvertRelativePathToFull(File));
		if (!Font)
		{
			TUniquePtr<FFont> Read = MakeUnique<FFont>();
			if (!Read->Load(File))
			{
				return nullptr;
			}
			Font = MoveTemp(Read);
		}
		return Font.Get();
	}

	/** The engine's DroidSansFallback, which writes every script. */
	FString DefaultFace()
	{
		return FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/DroidSansFallback.ttf"));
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

	/** A character the font writes neither in its own face nor in the other one -- whitespace aside -- gathered in OutMissing. */
	void Miss(const uint32 Code, FString* OutMissing)
	{
		if (OutMissing && !FChar::IsWhitespace(static_cast<TCHAR>(Code)))
		{
			OutMissing->AppendChar(static_cast<TCHAR>(Code));
		}
	}

	/**
	 * Text's glyphs along a line as Shape writes it, each drawn at Detail and handed to Emit with where it goes, Shift on from
	 * there where it is given: the em Height high, all of it smaller where it would run wider than Width; a character the font
	 * has no glyph for a space half an em wide, gathered in OutMissing; upright, each in its form for upright text
	 * (FFont::Glyph). With bFallBack, a character the font lacks is written in the default face's glyph, at the font's em --
	 * the line about the default face's middle where it writes all of it. Along a line, as Shaped places its glyphs where it is
	 * given: as the engine shaped it, kerned, a ligature's characters one glyph. False where the font cannot be read.
	 */
	bool Layout(const FString& Text, const FString& FontFile, const double Height, const double Width, const EDetail Detail, FString* OutMissing,
		const TOptional<FVector2D>& Shift, const TFunctionRef<void(const FGlyph&, const FPlace&)> Emit, const bool bUpright = false, const bool bFallBack = false,
		const FDreamCityShapedLine* Shaped = nullptr)
	{
		FScopeLock Lock(&FontsLock);
		FFont* Font = FontOf(FontFile);
		if (!Font)
		{
			return false;
		}
		FFont* Other = bFallBack ? FontOf(DefaultFace()) : nullptr;
		Other = Other == Font ? nullptr : Other;
		const double Ratio = Other ? Font->Em() / Other->Em() : 1.0;

		// The glyphs along the line, each at its pen and its rise off the line, and whether it is the other face's.
		struct FPlaced
		{
			const FGlyph* Glyph = nullptr;
			FVector2D At = FVector2D::ZeroVector;
			bool bOther = false;
		};
		TArray<FPlaced> Line;
		double Pen = 0.0;
		bool bAllOther = Other != nullptr;
		if (Shaped)
		{
			for (const FDreamCityShapedGlyph& Each : Shaped->Glyphs)
			{
				FFont* Face = Each.bFallback ? Other : Font;
				if (const FGlyph* Glyph = Face && Each.Glyph > 0 ? Face->GlyphAt(static_cast<FT_UInt>(Each.Glyph), Detail) : nullptr)
				{
					Line.Add({ Glyph, FVector2D(Each.At), Each.bFallback });
					bAllOther &= Each.bFallback;
				}
			}
			Pen = Shaped->Advance;
			for (const uint32 Code : CodesOf(Text))
			{
				if (!Font->Has(Code) && !(Other && Other->Has(Code)))
				{
					Miss(Code, OutMissing);
				}
			}
		}
		else
		{
			for (const uint32 Code : CodesOf(Text))
			{
				const FGlyph* Glyph = Font->Glyph(Code, Detail, bUpright);
				const bool bOther = !Glyph && Other && (Glyph = Other->Glyph(Code, Detail, bUpright)) != nullptr;
				if (!Glyph)
				{
					Miss(Code, OutMissing);
					Pen += Font->Em() * 0.5;
					continue;
				}
				Line.Add({ Glyph, FVector2D(Pen, 0.0), bOther });
				bAllOther &= bOther;
				Pen += bOther ? Glyph->Advance * Ratio : Glyph->Advance;
			}
		}
		FPlace Place;
		Place.Scale = Height / Font->Em();
		if (Pen * Place.Scale > Width && Pen > 0.0)
		{
			Place.Scale = Width / Pen;
		}
		Place.Middle = FVector2D(Pen * 0.5, bAllOther && !Line.IsEmpty() ? Other->Middle() * Ratio : Font->Middle());
		Place.Shift = Shift;
		for (const FPlaced& Placed : Line)
		{
			Place.Pen = Placed.At.X;
			Place.Rise = Placed.At.Y;
			Place.Ratio = Placed.bOther ? Ratio : 1.0;
			Emit(*Placed.Glyph, Place);
		}
		return true;
	}

	/**
	 * Text on a sign's face Width wide and Height high as ShapeSign writes it, each glyph drawn at Detail and handed to Emit with
	 * where it goes: along one line -- as Shaped places its glyphs where it is given for the line -- or, on a face half again as
	 * high as it is wide, a character a line down from the top; a character the font lacks in the default face.
	 */
	bool LayoutSign(const FString& Text, const FString& FontFile, const double Width, const double Height, const EDetail Detail, FString* OutMissing,
		const TFunctionRef<void(const FGlyph&, const FPlace&)> Emit, const FDreamCityShapedLine* Shaped = nullptr)
	{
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
		const double Across = Width * (1.0 - 2.0 * DreamCity::Lettering::SignMargin);
		const double Up = Height * (1.0 - 2.0 * DreamCity::Lettering::SignMargin);
		// What the font lacks in the default face, but for a file face's, which stands alone.
		const bool bFallBack = !DreamCity::Lettering::IsFileFace(FontFile);
		// Across a face half again as high as it is wide, a character a line, down from the top.
		if (DreamCity::Lettering::SignUpright(Text, Width, Height))
		{
			const double Em = FMath::Min(Across, Up / Characters.Num());
			for (int32 Index = 0; Index < Characters.Num(); ++Index)
			{
				const double Middle = (0.5 * (Characters.Num() - 1) - Index) * Em;
				if (!Layout(Characters[Index], FontFile, Em, Across, Detail, OutMissing, FVector2D(0.0, Middle), Emit, /*bUpright=*/true, bFallBack))
				{
					return false;
				}
			}
			return true;
		}
		const FString Line = Text.TrimStartAndEnd();
		const bool bShaped = Shaped && Shaped->Text.Equals(Line, ESearchCase::CaseSensitive) && Shaped->Font.Equals(FontFile, ESearchCase::CaseSensitive);
		return Layout(Line, FontFile, Up * DreamCity::Lettering::SignLine, Across, Detail, OutMissing, {}, Emit, /*bUpright=*/false, bFallBack, bShaped ? Shaped : nullptr);
	}

	/** The engine's way of writing a line of text: Slate's font cache, which shapes with HarfBuzz, never asked to draw -- an atlas
	 *  of its own it is given, from a maker of atlases that draw nothing, is never asked for one while it shapes. */
	class FNoAtlas final : public FSlateFontAtlas
	{
	public:
		explicit FNoAtlas(const ESlateFontAtlasContentType Content)
			: FSlateFontAtlas(16, 16, Content, ESlateTextureAtlasPaddingStyle::NoPadding)
		{
		}

		virtual FSlateShaderResource* GetSlateTexture() const override
		{
			return nullptr;
		}

		virtual FTextureResource* GetEngineTexture() override
		{
			return nullptr;
		}

		virtual void ConditionalUpdateTexture() override
		{
		}

		virtual void ReleaseResources() override
		{
		}
	};

	class FNoAtlases final : public ISlateFontAtlasFactory
	{
	public:
		virtual FIntPoint GetAtlasSize(ESlateFontAtlasContentType) const override
		{
			return FIntPoint(16, 16);
		}

		virtual TSharedRef<FSlateFontAtlas> CreateFontAtlas(const ESlateFontAtlasContentType Content) const override
		{
			return MakeShared<FNoAtlas>(Content);
		}

		virtual TSharedPtr<ISlateFontTexture> CreateNonAtlasedTexture(const uint32, const uint32, ESlateFontAtlasContentType, const TArray<uint8>&) const override
		{
			return nullptr;
		}
	};

	/** The most units to the em of a face the engine shapes in: it gives back whole pixels, as small as two bytes hold, and a
	 *  line is shaped an em to the pixel, so a glyph's advance is the face's own, whole. */
	constexpr double MostShapedEm = 8192.0;

	/**
	 * Text, trimmed, along a line in FontFile as the engine shapes it (ShapeWithEngine): its characters in runs, each of the
	 * face that has them -- the font's own, or, for those it lacks, the default face -- each run shaped in its face alone,
	 * the default face's at the font's em; a character neither has a space half an em wide. False where a face cannot be
	 * read, is too fine (MostShapedEm), or is still loading.
	 */
	bool ShapeLine(const FSlateFontCache& Cache, TMap<FString, TSharedPtr<const FCompositeFont>>& Composites, const FString& Text, const FString& FontFile,
		FDreamCityShapedLine& Out)
	{
		Out = FDreamCityShapedLine();
		Out.Text = Text.TrimStartAndEnd();
		Out.Font = FontFile;
		// Each run its characters and its face: 0 the font's, 1 the default one, none for a character neither has.
		struct FRun
		{
			FString Text;
			int32 Face = INDEX_NONE;
		};
		TArray<FRun> Runs;
		double Em = 1.0;
		double OtherEm = 1.0;
		{
			FScopeLock Lock(&FontsLock);
			FFont* Font = FontOf(FontFile);
			if (!Font)
			{
				return false;
			}
			// A file face stands alone: what it lacks is a space, as its signs leave it.
			FFont* Other = DreamCity::Lettering::IsFileFace(FontFile) ? nullptr : FontOf(DefaultFace());
			Other = Other == Font ? nullptr : Other;
			Em = Font->Em();
			OtherEm = Other ? Other->Em() : Em;
			for (const uint32 Code : CodesOf(Out.Text))
			{
				const int32 Face = Font->Has(Code) ? 0 : Other && Other->Has(Code) ? 1 : INDEX_NONE;
				if (Runs.IsEmpty() || Runs.Last().Face != Face || Face == INDEX_NONE)
				{
					Runs.AddDefaulted_GetRef().Face = Face;
				}
				FString& Characters = Runs.Last().Text;
				if (Code >= 0x10000)
				{
					Characters.AppendChar(static_cast<TCHAR>(0xD800 + ((Code - 0x10000) >> 10)));
					Characters.AppendChar(static_cast<TCHAR>(0xDC00 + ((Code - 0x10000) & 0x3FF)));
				}
				else
				{
					Characters.AppendChar(static_cast<TCHAR>(Code));
				}
			}
		}
		if (Em > MostShapedEm || OtherEm > MostShapedEm)
		{
			return false;
		}
		double Pen = 0.0;
		for (const FRun& Run : Runs)
		{
			if (Run.Face == INDEX_NONE)
			{
				Pen += Em * 0.5;
				continue;
			}
			const FString File = DreamCity::Lettering::FontFileOf(Run.Face == 0 ? FontFile : DefaultFace());
			TSharedPtr<const FCompositeFont>& Composite = Composites.FindOrAdd(FPaths::ConvertRelativePathToFull(File));
			if (!Composite)
			{
				Composite = MakeShared<FCompositeFont>(NAME_None, File, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
			}
			// An em to the pixel: what HarfBuzz gives back, in whole pixels, is in the face's own units.
			const double FaceEm = Run.Face == 0 ? Em : OtherEm;
			const FSlateFontInfo Info(Composite, static_cast<float>(FaceEm * 72.0 / FontConstants::RenderDPI));
			TArray<TWeakPtr<FFreeTypeFace>> Loading;
			const FShapedGlyphSequenceRef Sequence = Cache.ShapeUnidirectionalText(Run.Text, Info, 1.0f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping, &Loading);
			if (!Loading.IsEmpty())
			{
				return false;
			}
			const double Ratio = Em / FaceEm;
			double Along = 0.0;
			for (const FShapedGlyphEntry& Entry : Sequence->GetGlyphsToRender())
			{
				if (Entry.bIsVisible && Entry.GlyphIndex != 0)
				{
					FDreamCityShapedGlyph& Glyph = Out.Glyphs.AddDefaulted_GetRef();
					Glyph.Glyph = static_cast<int32>(Entry.GlyphIndex);
					Glyph.bFallback = Run.Face == 1;
					// Its offset down in Slate's, up in ours.
					Glyph.At = FVector2f(static_cast<float>(Pen + (Along + Entry.XOffset) * Ratio), static_cast<float>(-Entry.YOffset * Ratio));
				}
				Along += Entry.XAdvance;
			}
			Pen += Along * Ratio;
		}
		Out.Advance = static_cast<float>(Pen);
		return true;
	}
}

namespace DreamCity::Lettering
{
	FString DefaultFont()
	{
		using namespace DreamCityLetteringPrivate;
		return DefaultFace();
	}

	bool IsFileFace(const FString& Face)
	{
		return Face.StartsWith(TEXT("@game/"), ESearchCase::CaseSensitive) || Face.StartsWith(TEXT("@dreamcity/"), ESearchCase::CaseSensitive);
	}

	FString FontFileOf(const FString& Face)
	{
		if (Face.StartsWith(TEXT("@game/"), ESearchCase::CaseSensitive))
		{
			return FPaths::Combine(FPaths::ProjectDir(), Face.RightChop(6));
		}
		if (Face.StartsWith(TEXT("@dreamcity/"), ESearchCase::CaseSensitive))
		{
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
			return Plugin ? FPaths::Combine(Plugin->GetBaseDir(), Face.RightChop(11)) : Face;
		}
		return Face;
	}

	bool CanRead(const FString& Face)
	{
		using namespace DreamCityLetteringPrivate;
		FScopeLock Lock(&FontsLock);
		return FontOf(Face) != nullptr;
	}

	bool CheckFileFace(const FString& Face, FString& OutWhy)
	{
		if (!IsFileFace(Face))
		{
			OutWhy = FString::Printf(TEXT("\"%s\" starts neither with @game/, the project, nor with @dreamcity/, the plugin"), *Face);
			return false;
		}
		const FString Extension = FPaths::GetExtension(Face).ToLower();
		if (Extension != TEXT("ttf") && Extension != TEXT("otf") && Extension != TEXT("ttc"))
		{
			OutWhy = FString::Printf(TEXT("\"%s\" is no .ttf, .otf or .ttc"), *Face);
			return false;
		}
		if (!FPaths::FileExists(FontFileOf(Face)))
		{
			OutWhy = FString::Printf(TEXT("there is no file \"%s\""), *Face);
			return false;
		}
		if (!CanRead(Face))
		{
			OutWhy = FString::Printf(TEXT("\"%s\" holds no font that can be read"), *Face);
			return false;
		}
		return true;
	}

	FString UprightFormsRefused(const FString& Text, const FString& Face)
	{
		using namespace DreamCityLetteringPrivate;
		FString Out;
		FScopeLock Lock(&FontsLock);
		FFont* Font = FontOf(Face);
		for (const uint32 Code : Font ? CodesOf(Text) : TArray<uint32>())
		{
			const TCHAR Char = static_cast<TCHAR>(Code);
			if (Font->RefusesByShape(Code) && !Out.Contains(FString(1, &Char), ESearchCase::CaseSensitive))
			{
				Out.AppendChar(Char);
			}
		}
		return Out;
	}

	FString MissingOf(const FString& Text, const FString& Face)
	{
		using namespace DreamCityLetteringPrivate;
		FString Out;
		FScopeLock Lock(&FontsLock);
		const FFont* Font = FontOf(Face);
		for (const uint32 Code : CodesOf(Text))
		{
			const TCHAR Char = static_cast<TCHAR>(Code);
			if (!FChar::IsWhitespace(Char) && (!Font || !Font->Has(Code)) && !Out.Contains(FString(1, &Char), ESearchCase::CaseSensitive))
			{
				Miss(Code, &Out);
			}
		}
		return Out;
	}

	TArray<FDreamCityShapedLine> ShapeWithEngine(const TConstArrayView<TPair<FString, FString>> Lines)
	{
		using namespace DreamCityLetteringPrivate;
		TArray<FDreamCityShapedLine> Out;
#if WITH_EDITOR
		if (!IsInGameThread() || Lines.IsEmpty())
		{
			return Out;
		}
		// The engine's font cache, and the faces it is given -- which it knows by where they are -- made once and kept: it leaves
		// behind it a sink of console variables (its distance-field glyphs' pool) that nothing takes back, which calls into it
		// whenever a console variable changes.
		struct FShaper
		{
			TMap<FString, TSharedPtr<const FCompositeFont>> Composites;
			TUniquePtr<FSlateFontCache> Cache;
		};
		static FShaper* Kept = nullptr;
		if (!Kept)
		{
			Kept = new FShaper();
			Kept->Cache = MakeUnique<FSlateFontCache>(MakeShared<FNoAtlases>(), ESlateTextureAtlasThreadId::Game);
		}
		TMap<FString, TSharedPtr<const FCompositeFont>>& Composites = Kept->Composites;
		const FSlateFontCache* Cache = Kept->Cache.Get();
		TSet<TPair<FString, FString>> Done;
		for (const TPair<FString, FString>& Line : Lines)
		{
			const TPair<FString, FString> Trimmed(Line.Key.TrimStartAndEnd(), Line.Value);
			if (Trimmed.Key.IsEmpty() || Done.Contains(Trimmed))
			{
				continue;
			}
			Done.Add(Trimmed);
			FDreamCityShapedLine Shaped;
			if (ShapeLine(*Cache, Composites, Trimmed.Key, Trimmed.Value, Shaped))
			{
				Out.Add(MoveTemp(Shaped));
			}
		}
#endif
		return Out;
	}

	bool Shape(const FString& Text, const FString& FontFile, const double Height, const double Width, TArray<FVector2D>& OutCorners, FString* OutMissing, const bool bCoarse)
	{
		using namespace DreamCityLetteringPrivate;
		OutCorners.Reset();
		return Layout(Text, FontFile, Height, Width, bCoarse ? EDetail::Coarse : EDetail::Fine, OutMissing, {}, [&OutCorners](const FGlyph& Glyph, const FPlace& Place)
		{
			for (const FVector2D& Corner : Glyph.Corners)
			{
				OutCorners.Add(Place.At(Corner));
			}
		});
	}

	bool ShapeSign(const FString& Text, const FString& FontFile, const double Width, const double Height, TArray<FVector2D>& OutCorners, FString* OutMissing,
		const FDreamCityShapedLine* Shaped)
	{
		using namespace DreamCityLetteringPrivate;
		OutCorners.Reset();
		return LayoutSign(Text, FontFile, Width, Height, EDetail::Coarse, OutMissing, [&OutCorners](const FGlyph& Glyph, const FPlace& Place)
		{
			for (const FVector2D& Corner : Glyph.Corners)
			{
				OutCorners.Add(Place.At(Corner));
			}
		}, Shaped);
	}

	bool ShapeSignOutline(const FString& Text, const FString& FontFile, const double Width, const double Height, TArray<TArray<FVector2D>>& OutRings, FString* OutMissing,
		const FDreamCityShapedLine* Shaped)
	{
		using namespace DreamCityLetteringPrivate;
		OutRings.Reset();
		return LayoutSign(Text, FontFile, Width, Height, EDetail::Outline, OutMissing, [&OutRings](const FGlyph& Glyph, const FPlace& Place)
		{
			for (const TArray<FVector2D>& Ring : Glyph.Rings)
			{
				TArray<FVector2D>& Placed = OutRings.AddDefaulted_GetRef();
				Placed.Reserve(Ring.Num());
				for (const FVector2D& Point : Ring)
				{
					Placed.Add(Place.At(Point));
				}
			}
		}, Shaped);
	}

	bool ShapeSignFilled(const FString& Text, const FString& FontFile, const double Width, const double Height, TArray<TArray<TArray<FVector2D>>>& OutShapes, FString* OutMissing,
		const FDreamCityShapedLine* Shaped)
	{
		using namespace DreamCityLetteringPrivate;
		OutShapes.Reset();
		return LayoutSign(Text, FontFile, Width, Height, EDetail::Outline, OutMissing, [&OutShapes](const FGlyph& Glyph, const FPlace& Place)
		{
			TArray<TArray<FVector2D>> Placed;
			int32 Largest = INDEX_NONE;
			double Most = 0.0;
			for (const TArray<FVector2D>& Ring : Glyph.Rings)
			{
				TArray<FVector2D>& Each = Placed.AddDefaulted_GetRef();
				Each.Reserve(Ring.Num());
				for (const FVector2D& Point : Ring)
				{
					Each.Add(Place.At(Point));
				}
				const double Area = FMath::Abs(DreamCityGeometry::SignedArea(Each));
				if (Area > Most)
				{
					Most = Area;
					Largest = Placed.Num() - 1;
				}
			}
			if (Largest == INDEX_NONE)
			{
				return;
			}
			// The largest contour is an outer one: the way it winds is the way the font fills, should the non-zero union fail.
			const bool bClockwiseFills = DreamCityGeometry::SignedArea(Placed[Largest]) < 0.0;
			for (const FPolygon& Shape : Filled(MoveTemp(Placed), bClockwiseFills))
			{
				TArray<TArray<FVector2D>>& Out = OutShapes.AddDefaulted_GetRef();
				const auto Add = [&Out](const UE::Geometry::FPolygon2d& Ring, const bool bCounter)
				{
					TArray<FVector2D>& Points = Out.AddDefaulted_GetRef();
					Points = Ring.GetVertices();
					if ((DreamCityGeometry::SignedArea(Points) > 0.0) != bCounter)
					{
						Algo::Reverse(Points);
					}
				};
				Add(Shape.GetOuter(), /*bCounter=*/true);
				for (const UE::Geometry::FPolygon2d& Hole : Shape.GetHoles())
				{
					Add(Hole, /*bCounter=*/false);
				}
			}
		}, Shaped);
	}

	bool Fills(const TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& At)
	{
		using namespace DreamCityLetteringPrivate;
		int32 Winding = 0;
		for (const TArray<FVector2D>& Ring : Rings)
		{
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
				// Crossed going up or going down, each piece counting from its lower end to just short of its upper one.
				if ((A.Y <= At.Y) != (B.Y <= At.Y))
				{
					const double Side = FVector2D::CrossProduct(B - A, At - A);
					Winding += B.Y > A.Y ? (Side > 0.0 ? 1 : 0) : (Side < 0.0 ? -1 : 0);
				}
			}
		}
		return Winding != 0;
	}

	bool SignUpright(const FString& Text, const double Width, const double Height)
	{
		using namespace DreamCityLetteringPrivate;
		return Width > 0.0 && Height >= Width * 1.5 && CodesOf(Text.TrimStartAndEnd()).Num() > 1;
	}

	int32 CharactersOf(const FString& Text)
	{
		using namespace DreamCityLetteringPrivate;
		return CodesOf(Text).Num();
	}

	double SignEm(const bool bUpright, const int32 Characters, const double Advance, const double Width, const double Height)
	{
		const double Across = Width * (1.0 - 2.0 * SignMargin);
		const double Up = Height * (1.0 - 2.0 * SignMargin);
		if (bUpright)
		{
			return Characters > 0 ? FMath::Min(Across, Up / Characters) : 0.0;
		}
		const double Em = Up * SignLine;
		return Advance > 0.0 ? FMath::Min(Em, Across / Advance) : Em;
	}

	double AdvanceOf(const FString& Text, const FString& Face, const FDreamCityShapedLine* Shaped)
	{
		using namespace DreamCityLetteringPrivate;
		const FString Line = Text.TrimStartAndEnd();
		FScopeLock Lock(&FontsLock);
		FFont* Font = FontOf(Face);
		if (!Font)
		{
			return 0.0;
		}
		if (Shaped && Shaped->Text.Equals(Line, ESearchCase::CaseSensitive) && Shaped->Font.Equals(Face, ESearchCase::CaseSensitive))
		{
			return Shaped->Advance / Font->Em();
		}
		double Pen = 0.0;
		for (const uint32 Code : CodesOf(Line))
		{
			const FGlyph* Glyph = Font->Glyph(Code, EDetail::Coarse, /*bUpright=*/false);
			Pen += Glyph ? Glyph->Advance : Font->Em() * 0.5;
		}
		return Pen / Font->Em();
	}

	TArray<FString> CharactersIn(const FString& Text)
	{
		TArray<FString> Out;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			const uint32 Char = static_cast<uint32>(Text[Index]);
			const bool bPair = Char >= 0xD800 && Char <= 0xDBFF && Index + 1 < Text.Len() && static_cast<uint32>(Text[Index + 1]) >= 0xDC00
				&& static_cast<uint32>(Text[Index + 1]) <= 0xDFFF;
			Out.Add(Text.Mid(Index, bPair ? 2 : 1));
			Index += bPair ? 1 : 0;
		}
		return Out;
	}

	double CharacterAdvance(const FString& Character, const FString& Face)
	{
		using namespace DreamCityLetteringPrivate;
		const TArray<uint32> Codes = CodesOf(Character);
		FScopeLock Lock(&FontsLock);
		FFont* Font = Codes.Num() == 1 ? FontOf(Face) : nullptr;
		if (!Font)
		{
			return 0.0;
		}
		const FGlyph* Glyph = Font->Glyph(Codes[0], EDetail::Coarse, /*bUpright=*/false);
		return (Glyph ? Glyph->Advance : Font->Em() * 0.5) / Font->Em();
	}

	FString FaceFor(const FString& Text, const FString& FontFile)
	{
		using namespace DreamCityLetteringPrivate;
		const FString Default = DefaultFont();
		if (FontFile == Default || IsFileFace(FontFile))
		{
			return FontFile;
		}
		FScopeLock Lock(&FontsLock);
		const FFont* Font = FontOf(FontFile);
		if (!Font)
		{
			return FontFile;
		}
		bool bAny = false;
		for (const uint32 Code : CodesOf(Text.TrimStartAndEnd()))
		{
			if (FChar::IsWhitespace(static_cast<TCHAR>(Code)))
			{
				continue;
			}
			if (Font->Has(Code))
			{
				return FontFile;
			}
			bAny = true;
		}
		return bAny ? Default : FontFile;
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

	bool Stand(TConstArrayView<FVector2D> Corners, const FVector& Location, const FVector& Forward, const double Lift, TArray<FVector>& OutWorld, TArray<FVector2D>& OutUVs,
		const bool bLeans)
	{
		const FVector Facing = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal();
		if (Facing.IsZero())
		{
			return false;
		}
		// Read from in front: the reader's right is Facing x Up. A triangle counter-clockwise in (Right, Up) faces away from
		// the reader, so each is laid the other way round.
		const FVector Right = FVector::CrossProduct(Facing, FVector::UpVector);
		// A face that leans lies square to the way it looks, its up the world's as it lies on it: the reader's right as level,
		// and its up Right x Way, the world's up less what of it runs along the way.
		const FVector Way = bLeans ? Forward.GetSafeNormal() : Facing;
		const FVector Up = bLeans ? FVector::CrossProduct(Right, Way) : FVector::UpVector;
		const FVector Origin = Location + Way * Lift;
		OutWorld.Reserve(OutWorld.Num() + Corners.Num());
		OutUVs.Reserve(OutUVs.Num() + Corners.Num());
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			for (const int32 Corner : { 0, 2, 1 })
			{
				const FVector2D& Flat = Corners[Index + Corner];
				OutWorld.Add(Origin + Right * Flat.X + Up * Flat.Y);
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
		TArray<FVector>& OutCorners, TArray<FVector2D>& OutUVs, FString* OutMissing, const FDreamCityShapedLine* Shaped, const bool bLeans)
	{
		TArray<FVector2D> Corners;
		if (FVector(Forward.X, Forward.Y, 0.0).IsNearlyZero() || !ShapeSign(Text, FontFile, Width, Height, Corners, OutMissing, Shaped))
		{
			return false;
		}
		return Stand(Corners, Location, Forward, SignWordsLift, OutCorners, OutUVs, bLeans);
	}
}
