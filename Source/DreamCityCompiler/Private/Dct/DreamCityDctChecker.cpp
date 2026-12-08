// Copyright DreamMoon. All Rights Reserved.

// The .dct front end's last pass: what each statement means where it stands, names, dimensions, and the city
// definition BuildCity takes. Names are declared before anything is read, so a district may measure from a class or
// an area declared after it. Districts keep their declaration order, which is the order zoning asks them in; a
// district's patches follow it and start from its lot rules, height, grammars and reservations.

#include "DreamCityDctCompiler.h"

#include "Algo/Find.h"
#include "Dct/DreamCityDctSyntax.h"
#include "DreamCityBrands.h"
#include "DreamCityData.h"
#include "DreamCityDecks.h"
#include "DreamCityInterchanges.h"
#include "DreamCityKit.h"
#include "DreamCityLettering.h"
#include "DreamCityMegastructures.h"
#include "DreamCityRandom.h"
#include "DreamCityRoundabouts.h"
#include "DreamCityThrough.h"
#include "DreamCityUnderground.h"
#include "DreamCityWalkways.h"
#include "Hash/xxhash.h"
#include "Misc/Optional.h"
#include "Text/DreamCityTextExpr.h"

namespace DreamCity::Dct
{
	namespace Codes = DreamCity::DctCodes;

	namespace
	{
		using namespace DreamCity::Text;

		/** A text circle cannot allocate an unbounded number of points before layout budgets apply. */
		constexpr int64 MaxCircleSegments = 4096;

		/** How far from the crossing a stack's flyovers leave and join their roads unless told, cm: room to climb two tiers. */
		constexpr double StackReach = 40000.0;

		/** What a shape is read for: the boundary and areas are closed and have no class; roads have one. */
		enum class EShapeUse : uint8
		{
			Boundary,
			Area,
			Road,
			/** A river's middle or a lake's shore: open or closed, no class. */
			Water,
			/** A wall's middle: open or closed, no class. */
			Wall,
			/** A rail line's middle: open or closed, a rail class and a level. */
			Rail,
		};

		struct FShape
		{
			/** A shape drawn in the text is one spline without a GUID. */
			TArray<FDreamCityDctSpline> Splines;
			bool bInline = false;
			FName Class;
			int32 Level = 0;

			/** A road's title, for its name plates. */
			FString Title;
		};

		const TCHAR* const WhereAllows = TEXT("in a Where, which asks about a block: block.*, noise(), dist(), near(), inside(), outside(), east(), west() and draws");
		const TCHAR* const ScoreAllows = TEXT("in a reservation's Where, which scores a block: block.*, noise(), dist(), near(), inside(), outside(), east(), west() and draws");
		const TCHAR* const HeightAllows = TEXT("in a Height, which asks about a lot: lot.*, block.*, noise(), dist(), near(), inside(), outside(), east(), west() and draws");
		const TCHAR* const FixedAllows = TEXT("in a fixed value, which takes numbers only");
		const TCHAR* const FillAngleAllows = TEXT("in a fill's Turn or Orient, which asks about a block: follow(), block.*, noise(), highest, center, dist() and draws");

		class FChecker final : public FExprCompiler
		{
		public:
			FChecker(const FDctFile& InFile, const IDreamCityDctSplines* InSplines, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FExprCompiler(InFile, TextCodeTable(), InDiagnostics)
				, File(InFile)
				, Splines(InSplines)
			{
			}

			void Run(FDreamCityDefinition& Out)
			{
				City = &Out;
				ExprOut = &Out.Expressions;

				const FDctStatement* CityBlock = nullptr;
				for (const int32 Index : File.Top)
				{
					const FDctStatement& Statement = File.Statements[Index];
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("city"))
					{
						if (CityBlock)
						{
							Error(Codes::NoCity, Statement.Pos, FString::Printf(TEXT("a .dct file holds one city, and %s is a second"), *Statement.Name));
							continue;
						}
						CityBlock = &Statement;
						continue;
					}
					Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s cannot stand at the top of a .dct file, which holds imports and one city"), *Describe(Statement)));
				}
				if (!CityBlock)
				{
					Error(Codes::NoCity, FSourcePos{ 1, 1 }, TEXT("a .dct file holds one city, as in city Harbour(Seed = 7) { ... }"));
					return;
				}
				CompileCity(*CityBlock);
			}

		private:
			const FDctFile& File;
			const IDreamCityDctSplines* Splines;

			/** Every spline read so far by its id: the actor it was read from, and its name for messages. Two actors sharing one
			 *  id are an error. */
			TMap<FGuid, TPair<FString, FString>> SourceOfId;
			FDreamCityDefinition* City = nullptr;

			/** Whether the city names its paint, and where, for paint() to read. */
			bool bPainted = false;
			FString PaintName;

			TMap<FString, FSourcePos> ClassNames;
			TMap<FString, FSourcePos> AreaNames;
			TMap<FString, FSourcePos> FieldNames;
			TMap<FString, FSourcePos> DistrictNames;
			TMap<FString, FSourcePos> RoadNames;
			TMap<FString, FSourcePos> LandmarkNames;
			TMap<FString, FSourcePos> AnchorNames;
			TMap<FString, FSourcePos> ReserveNames;
			TMap<FString, FSourcePos> VariantNames;
			TMap<FString, FSourcePos> SightlineNames;
			TMap<FString, FSourcePos> RegionNames;
			TMap<FString, FSourcePos> DeckNames;
			TMap<FString, FSourcePos> SkybridgeNames;
			TMap<FString, FSourcePos> RailClassNames;
			TMap<FString, FSourcePos> RailNames;
			TMap<FString, FSourcePos> StationNames;
			TMap<FString, FSourcePos> LineNames;

			/** Every district's statement, by index into City->Districts. */
			TArray<const FDctStatement*> DistrictBlocks;

			/** Every road and water the network declares, as the lines a tensor fill's field may follow: a road's
			 *  centreline, a river's middle, a lake's shore. */
			TMap<FString, TArray<TArray<FVector2D>>> RoadLines;

			/** The first road each road statement drew, by index into City->Roads: what an interchange names. */
			TMap<FString, int32> FirstRoads;

			/** Each road the network draws by name, by its index in the city's roads; and the rules of play, read last. */
			TMap<FString, TArray<int32>> RoadsDrawn;
			TArray<int32> PlayRules;

			/** The classes that say their own Clearance. */
			TSet<FName> ClearanceSaid;

			/** Where each rail class names the class of its stations' stairs, for that to be a way on foot the network declares;
			 *  and its escalators', for that to be one that moves. */
			TMap<FName, FSourcePos> RailStairsAt;
			TMap<FName, FSourcePos> RailEscalatorAt;
			TMap<FName, FSourcePos> RailLiftAt;

			/** The network's interchanges, made once the whole city is read: the side traffic keeps to says where their ramps go. */
			TArray<int32> Interchanges;

			/** The network's underground streets and walkways, made once the whole city is read, after the interchanges. */
			TArray<int32> Undergrounds;
			TArray<int32> Walkways;

			/** A tensor fill's Field that names a road, an area or the boundary, read once the whole city is: the district
			 *  being compiled leaves it in PendingField, and it is kept against the district's index. */
			struct FNamedField
			{
				int32 District = INDEX_NONE;
				FString Name;
				FSourcePos Pos;
			};
			TOptional<FNamedField> PendingField;
			TArray<FNamedField> NamedFields;

			/** A landmark's Facing that names a road, read once the whole city is, against the landmark's index into City->Landmarks. */
			struct FNamedFacing
			{
				int32 Landmark = INDEX_NONE;
				FString Name;
				FSourcePos Pos;
			};
			TArray<FNamedFacing> NamedFacings;

			/** inside() and outside() asked of a road, water or wall, checked once every one is read: it must close on
			 *  itself. */
			TArray<TPair<FString, FSourcePos>> InsideLines;

			// -------------------------------------------------------------- helpers

			const FDctStatement& StatementAt(const int32 Index) const
			{
				return File.Statements[Index];
			}

			static FDreamCitySourcePosition PositionOf(const FSourcePos& Pos)
			{
				return { Pos.Line, Pos.Column };
			}

			static FString Describe(const FDctStatement& Statement)
			{
				switch (Statement.Kind)
				{
				case EDctStatement::Property:
					return FString::Printf(TEXT("property %s"), *Statement.Name);
				case EDctStatement::Call:
					return FString::Printf(TEXT("%s(...)"), *Statement.Name);
				default:
					return Statement.Name.IsEmpty() ? Statement.Keyword : FString::Printf(TEXT("%s %s"), *Statement.Keyword, *Statement.Name);
				}
			}

			/** False, reported, if the block already gave this property. */
			bool Once(TSet<FString>& Given, const FDctStatement& Statement)
			{
				bool bAlready = false;
				Given.Add(Statement.Name, &bAlready);
				if (bAlready)
				{
					Error(Codes::DuplicateArgument, Statement.NamePos, FString::Printf(TEXT("%s is given twice"), *Statement.Name));
				}
				return !bAlready;
			}

			/** The value as an expression; INDEX_NONE, reported, for a braced set. */
			int32 ExprOf(const FDctStatement& Statement, const TCHAR* Expected)
			{
				if (Statement.bSet || Statement.Value == INDEX_NONE)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s, not a braced set"), *Statement.Name, Expected));
					return INDEX_NONE;
				}
				return Statement.Value;
			}

			/** The value's bare word, as in Where = else; empty if it is something else. */
			FString WordOf(const FDctStatement& Statement) const
			{
				if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Name)
				{
					return ExprAt(Statement.Value).Text;
				}
				return FString();
			}

			/** Title = "Old Town": what signs call a district or a landmark, a string with something in it. */
			void ReadTitle(const FDctStatement& Statement, const TCHAR* Of, FString& Out)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				if (Value && Value->Kind == EAstExpr::String && !Value->Text.TrimStartAndEnd().IsEmpty())
				{
					Out = Value->Text;
					return;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s's Title is what direction signs call it, as in Title = \"Old Town\""), Of));
			}

			/** SignWords = ("Ramen", "Cafe"): the words signs are written with, each a string with something in it. */
			void ReadSignWords(const FDctStatement& Statement, TArray<FString>& Out)
			{
				const TCHAR* const Usage = TEXT("SignWords are the words signs are written with, as in SignWords = (\"Ramen\", \"Cafe\", \"Books\");");
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				TArray<int32> Items;
				if (Value && Value->Kind == EAstExpr::String)
				{
					Items.Add(Statement.Value);
				}
				else if (Value && Value->Kind == EAstExpr::Tuple)
				{
					Items = Value->Children;
				}
				TArray<FString> Words;
				for (const int32 Item : Items)
				{
					const FAstExpr& Each = ExprAt(Item);
					if (Each.Kind != EAstExpr::String || Each.Text.TrimStartAndEnd().IsEmpty())
					{
						Error(Codes::WrongArgument, Each.Pos, Usage);
						return;
					}
					Words.Add(Each.Text);
				}
				if (Words.IsEmpty())
				{
					Error(Codes::WrongArgument, Statement.ValuePos, Usage);
					return;
				}
				Out = MoveTemp(Words);
			}

			/** SignFont = "@game/Fonts/A.otf", or Bold: the face signs of no brand are written in -- a font file of the project's
			 *  or the plugin's, or one of the engine's faces by name, as a brand's Font. */
			void ReadSignFont(const FDctStatement& Statement, FString& Out)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				const TCHAR* const Usage = TEXT("SignFont is the face signs of no brand are written in: a font file of the project's or the plugin's, as in SignFont = \"@game/Fonts/A.otf\", or one of the engine's, Sans, Bold, Condensed, Light, Black, Italic, Mono or CJK");
				if (Value && Value->Kind == EAstExpr::String)
				{
					FString Why;
					if (DreamCity::Lettering::CheckFileFace(Value->Text, Why))
					{
						Out = Value->Text;
					}
					else
					{
						Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s: %s"), Usage, *Why));
					}
					return;
				}
				const FString Word = WordOf(Statement);
				const TCHAR* const Faces[] = { TEXT("Sans"), TEXT("Bold"), TEXT("Condensed"), TEXT("Light"), TEXT("Black"), TEXT("Italic"), TEXT("Mono"), TEXT("CJK") };
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(Faces); ++Index)
				{
					if (Word == Faces[Index])
					{
						Out = DreamCity::Brands::FontFile(static_cast<EDreamCityBrandFont>(Index));
						return;
					}
				}
				Error(Codes::WrongArgument, Statement.ValuePos, Usage);
			}

			/** SignInk = "#3F3A36": the colour signs of no brand are given for a material that paints them in it. */
			void ReadSignInk(const FDctStatement& Statement, TOptional<FColor>& Out)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				const FString Hex = Value && Value->Kind == EAstExpr::String ? Value->Text : FString();
				bool bHex = Hex.Len() == 7 && Hex[0] == TEXT('#');
				for (int32 Index = 1; bHex && Index < Hex.Len(); ++Index)
				{
					bHex = FChar::IsHexDigit(Hex[Index]);
				}
				if (bHex)
				{
					Out = FColor::FromHex(Hex);
					return;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, TEXT("SignInk is the colour signs of no brand are given, as \"#RRGGBB\", as in SignInk = \"#3F3A36\""));
			}

			/** RaisedSigns = true: signs' letters stand out of their faces where a rule says how far (City.md, Raised signs). */
			void ReadRaisedSigns(const FDctStatement& Statement, TOptional<bool>& Out)
			{
				if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
				{
					Out = ExprAt(Statement.Value).bBool;
					return;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, TEXT("RaisedSigns is true, signs' letters standing out of their faces where a rule says how far (Raised), or false"));
			}

			/** The value's call, as in Fill = grid(...); null if it is something else. */
			const FAstCall* CallOf(const FDctStatement& Statement) const
			{
				if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Call)
				{
					return &Tree.Calls[ExprAt(Statement.Value).Call];
				}
				return nullptr;
			}

			/** An argument's expression; INDEX_NONE, reported, for braces. */
			int32 ArgExpr(const FAstArg& Arg, const TCHAR* What)
			{
				if (Arg.bBraced)
				{
					Error(Codes::WrongArgument, Arg.Pos, FString::Printf(TEXT("%s takes a value, not braces"), What));
					return INDEX_NONE;
				}
				return Arg.Expr;
			}

			// -------------------------------------------------------------- fixed values

			/** A value made of numbers alone, in the dimension wanted. */
			bool ReadFixed(const int32 AstIndex, const EDim Want, const TCHAR* What, double& OutValue)
			{
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				TArray<FDreamCityExprNode> Scratch;
				TArray<FDreamCityExprNode>* Kept = ExprOut;
				ExprOut = &Scratch;
				FAllowed Fixed;
				Fixed.Where = FixedAllows;
				const int32 Errors = Diagnostics.Num();
				const int32 Node = CompileAs(AstIndex, Fixed, Want, What);
				bool bFolded = Node != INDEX_NONE && FoldConstant(Node, OutValue);
				if (Node != INDEX_NONE && !bFolded)
				{
					Error(Codes::NotHere, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s is a fixed value, made of numbers alone"), What));
				}
				ExprOut = Kept;
				return bFolded && Diagnostics.Num() == Errors;
			}

			bool ReadFixedArg(const FAstArg* Arg, const EDim Want, const TCHAR* What, double& OutValue)
			{
				return Arg && ReadFixed(ArgExpr(*Arg, What), Want, What, OutValue);
			}

			/** A whole number in [Min, Max], checked before any narrowing conversion. */
			bool ReadWhole(const int32 AstIndex, const TCHAR* What, const int64 Min, int64& OutValue, const int64 Max = TNumericLimits<int64>::Max())
			{
				double Value = 0;
				if (!ReadFixed(AstIndex, EDim::Scalar, What, Value))
				{
					return false;
				}
				// INT64_MAX rounds up to 2^63 as a double, so the upper bound is exclusive.
				if (!FMath::IsFinite(Value) || Value < static_cast<double>(TNumericLimits<int64>::Min())
					|| Value >= -static_cast<double>(TNumericLimits<int64>::Min()))
				{
					Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s must fit in a signed 64-bit integer"), What));
					return false;
				}
				if (Value != FMath::RoundToDouble(Value) || Value < static_cast<double>(Min))
				{
					Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s is a whole number of at least %lld"), What, Min));
					return false;
				}
				if (Value > static_cast<double>(Max))
				{
					Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s is at most %lld"), What, Max));
					return false;
				}
				OutValue = static_cast<int64>(Value);
				return true;
			}

			/** A fixed value in [Low, High]. */
			bool ReadBetween(const FAstArg* Arg, const EDim Want, const TCHAR* What, const double Low, const double High, double& OutValue)
			{
				double Value = 0;
				if (!ReadFixedArg(Arg, Want, What, Value))
				{
					return false;
				}
				if (Value < Low || Value > High)
				{
					Error(Codes::WrongArgument, Arg->Pos, High == TNumericLimits<double>::Max()
						? FString::Printf(TEXT("%s is at least %g"), What, Low)
						: FString::Printf(TEXT("%s is between %g and %g"), What, Low, High));
					return false;
				}
				OutValue = Value;
				return true;
			}

			/** (x, y) or (x, y, z), lengths. */
			bool ReadPoint(const int32 AstIndex, const TCHAR* What, FVector& OutPoint)
			{
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Tuple = ExprAt(AstIndex);
				if (Tuple.Kind != EAstExpr::Tuple || Tuple.Children.Num() < 2 || Tuple.Children.Num() > 3)
				{
					Error(Codes::WrongArgument, Tuple.Pos, FString::Printf(TEXT("%s is a point, (x, y) or (x, y, z), as in (40m, -12m)"), What));
					return false;
				}
				FVector Point = FVector::ZeroVector;
				for (int32 Axis = 0; Axis < Tuple.Children.Num(); ++Axis)
				{
					if (!ReadFixed(Tuple.Children[Axis], EDim::Length, What, Point[Axis]))
					{
						return false;
					}
				}
				OutPoint = Point;
				return true;
			}

			/** (a, b), both of one dimension. */
			bool ReadPair(const FAstArg* Arg, const EDim Want, const TCHAR* What, FVector2D& OutPair)
			{
				const int32 AstIndex = Arg ? ArgExpr(*Arg, What) : INDEX_NONE;
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Tuple = ExprAt(AstIndex);
				if (Tuple.Kind != EAstExpr::Tuple || Tuple.Children.Num() != 2)
				{
					Error(Codes::WrongArgument, Tuple.Pos, FString::Printf(TEXT("%s takes two values, as in (60m, 90m)"), What));
					return false;
				}
				return ReadFixed(Tuple.Children[0], Want, What, OutPair.X) && ReadFixed(Tuple.Children[1], Want, What, OutPair.Y);
			}

			/** a .. b (~ skew(k)), or a single value for both ends. */
			bool ReadSpan(const FAstArg* Arg, const EDim Want, const TCHAR* What, double& OutLow, double& OutHigh, double* OutSkew)
			{
				const int32 AstIndex = Arg ? ArgExpr(*Arg, What) : INDEX_NONE;
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Span = ExprAt(AstIndex);
				if (Span.Kind != EAstExpr::Range)
				{
					if (!ReadFixed(AstIndex, Want, What, OutLow))
					{
						return false;
					}
					OutHigh = OutLow;
					return true;
				}
				if (!ReadFixed(Span.Children[0], Want, What, OutLow) || !ReadFixed(Span.Children[1], Want, What, OutHigh))
				{
					return false;
				}
				if (Span.Children.Num() > 2)
				{
					if (!OutSkew)
					{
						Error(Codes::WrongArgument, Span.Pos, FString::Printf(TEXT("%s takes no skew"), What));
						return false;
					}
					if (!ReadFixed(Span.Children[2], EDim::Scalar, TEXT("skew"), *OutSkew))
					{
						return false;
					}
				}
				if (OutLow > OutHigh)
				{
					Error(Codes::WrongArgument, Span.Pos, FString::Printf(TEXT("%s runs from low to high"), What));
					return false;
				}
				return true;
			}

			/** Along = a .. b: the stretch of a street, from and to how far along it from its first point, a way under or over it
			 *  keeps to. */
			bool ReadAlong(const int32 AstIndex, double& OutFrom, double& OutTo)
			{
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Span = ExprAt(AstIndex);
				if (Span.Kind != EAstExpr::Range || Span.Children.Num() != 2)
				{
					Error(Codes::WrongArgument, Span.Pos, TEXT("Along is a stretch of the street from its first point, as in Along = 200m .. 600m"));
					return false;
				}
				double Low = 0;
				double High = 0;
				if (!ReadFixed(Span.Children[0], EDim::Length, TEXT("Along"), Low) || !ReadFixed(Span.Children[1], EDim::Length, TEXT("Along"), High))
				{
					return false;
				}
				if (Low < 0.0 || High <= Low)
				{
					Error(Codes::WrongArgument, Span.Pos, TEXT("Along runs from low to high, from 0m"));
					return false;
				}
				OutFrom = Low;
				OutTo = High;
				return true;
			}

			/** A road class's name. */
			/** true or false. */
			bool ReadBool(const FAstArg* Arg, const TCHAR* What, bool& OutValue)
			{
				const int32 AstIndex = Arg ? ArgExpr(*Arg, What) : INDEX_NONE;
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				if (ExprAt(AstIndex).Kind != EAstExpr::Bool)
				{
					Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s is true or false"), What));
					return false;
				}
				OutValue = ExprAt(AstIndex).bBool;
				return true;
			}

			bool ReadClass(const FAstArg* Arg, FName& OutClass, const bool bRail = false)
			{
				const int32 AstIndex = Arg ? ArgExpr(*Arg, TEXT("Class")) : INDEX_NONE;
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Expr = ExprAt(AstIndex);
				if (Expr.Kind != EAstExpr::Name)
				{
					Error(Codes::WrongArgument, Expr.Pos, bRail ? TEXT("Class is the name of a rail class the transit declares") : TEXT("Class is the name of a road class the network declares"));
					return false;
				}
				if (bRail ? !RailClassNames.Contains(Expr.Text) : !ClassNames.Contains(Expr.Text))
				{
					Error(Codes::UnknownName, Expr.Pos, bRail
						? FString::Printf(TEXT("no rail class %s; the transit declares %s"), *Expr.Text, *KnownNames(RailClassNames))
						: FString::Printf(TEXT("no road class %s; the network declares %s"), *Expr.Text, *KnownClasses()));
					return false;
				}
				OutClass = FName(Expr.Text);
				return true;
			}

			/** The names a map holds, for a message: "A, B and C", or "none". */
			static FString KnownNames(const TMap<FString, FSourcePos>& Names)
			{
				TArray<FString> Sorted;
				Names.GetKeys(Sorted);
				Sorted.Sort();
				if (Sorted.IsEmpty())
				{
					return TEXT("none");
				}
				FString Out = Sorted[0];
				for (int32 Index = 1; Index < Sorted.Num(); ++Index)
				{
					Out += (Index + 1 == Sorted.Num() ? TEXT(" and ") : TEXT(", ")) + Sorted[Index];
				}
				return Out;
			}

			FString KnownClasses() const
			{
				TArray<FString> Names;
				ClassNames.GetKeys(Names);
				return Names.IsEmpty() ? FString(TEXT("none")) : FString::Join(Names, TEXT(", "));
			}

			void NotSupported(const FSourcePos& Pos, const FString& What)
			{
				Warning(Codes::NotSupported, Pos, FString::Printf(TEXT("%s is not supported yet and is left out"), *What));
			}

			// -------------------------------------------------------------- names

			bool DeclareName(TMap<FString, FSourcePos>& Names, const FString& Name, const FSourcePos& Pos, const TCHAR* What)
			{
				if (Name.IsEmpty())
				{
					Error(Codes::MissingArgument, Pos, FString::Printf(TEXT("a %s needs a name"), What));
					return false;
				}
				if (Names.Contains(Name))
				{
					Error(Codes::DuplicateName, Pos, FString::Printf(TEXT("%s %s is declared twice"), What, *Name));
					return false;
				}
				Names.Add(Name, Pos);
				return true;
			}

			void Declare(const FDctStatement& CityBlock)
			{
				for (const int32 Child : CityBlock.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Declaration && Statement.Keyword == TEXT("area"))
					{
						DeclareName(AreaNames, Statement.Name, Statement.NamePos, TEXT("area"));
					}
					else if (Statement.Kind == EDctStatement::Declaration && Statement.Keyword == TEXT("field"))
					{
						// A class or a district gives it a value by its name, so it may not be called as one of theirs is.
						static const TCHAR* const Taken[] = { TEXT("Width"), TEXT("Sidewalk"), TEXT("Lanes"), TEXT("Median"), TEXT("Corner"), TEXT("Crossing"), TEXT("Parking"),
							TEXT("Piers"), TEXT("Clearance"), TEXT("Through"), TEXT("Priority"), TEXT("Access"), TEXT("Speed"), TEXT("Control"), TEXT("BusLane"), TEXT("Foot"),
							TEXT("Profile"), TEXT("Corners"), TEXT("Gores"), TEXT("Where"), TEXT("Fill"), TEXT("Lots"), TEXT("Height"), TEXT("Setback"), TEXT("Coverage"), TEXT("Skybridges"),
							TEXT("Spans"), TEXT("Grammar"), TEXT("Use"), TEXT("Reserve"), TEXT("Party"), TEXT("Weight"), TEXT("CentreLine"), TEXT("LaneLine"), TEXT("EdgeLine"), TEXT("BikeLane"), TEXT("Diamonds"), TEXT("JunctionPaving"), TEXT("Channelize"), TEXT("Tactile"), TEXT("Humps"),
							TEXT("Directions"), TEXT("NoParking"), TEXT("KeepClear"), TEXT("CornerPosts"), TEXT("SignWords"), TEXT("SignFont"), TEXT("SignInk"), TEXT("RaisedSigns"), TEXT("Title"), TEXT("Names") };
						if (Algo::FindByPredicate(Taken, [&Statement](const TCHAR* Name) { return Statement.Name == Name; }))
						{
							Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("a field cannot be called %s: a road class or a district has a value of that name"), *Statement.Name));
						}
						else
						{
							DeclareName(FieldNames, Statement.Name, Statement.NamePos, TEXT("field"));
						}
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("network"))
					{
						for (const int32 Inner : Statement.Children)
						{
							const FDctStatement& Entry = StatementAt(Inner);
							if (Entry.Kind == EDctStatement::Block && Entry.Keyword == TEXT("class"))
							{
								DeclareName(ClassNames, Entry.Name, Entry.Name.IsEmpty() ? Entry.Pos : Entry.NamePos, TEXT("road class"));
							}
							else if (Entry.Kind == EDctStatement::Property)
							{
								DeclareName(RoadNames, Entry.Name, Entry.NamePos, TEXT("road"));
							}
							else if (Entry.Kind == EDctStatement::Block && Entry.Keyword == TEXT("interchange"))
							{
								DeclareName(RoadNames, Entry.Name, Entry.Name.IsEmpty() ? Entry.Pos : Entry.NamePos, TEXT("interchange"));
							}
							else if (Entry.Kind == EDctStatement::Block && (Entry.Keyword == TEXT("underground") || Entry.Keyword == TEXT("walkway")))
							{
								DeclareName(RoadNames, Entry.Name, Entry.Name.IsEmpty() ? Entry.Pos : Entry.NamePos, *Entry.Keyword);
							}
							else if (Entry.Kind == EDctStatement::Block && Entry.Keyword == TEXT("transit"))
							{
								for (const int32 InTransit : Entry.Children)
								{
									const FDctStatement& Item = StatementAt(InTransit);
									const FSourcePos& At = Item.Name.IsEmpty() ? Item.Pos : Item.NamePos;
									if (Item.Kind == EDctStatement::Block && Item.Keyword == TEXT("class"))
									{
										DeclareName(RailClassNames, Item.Name, At, TEXT("rail class"));
									}
									else if (Item.Kind == EDctStatement::Block && Item.Keyword == TEXT("station"))
									{
										DeclareName(StationNames, Item.Name, At, TEXT("station"));
									}
									else if (Item.Kind == EDctStatement::Block && (Item.Keyword == TEXT("bus") || Item.Keyword == TEXT("tram")))
									{
										DeclareName(LineNames, Item.Name, At, TEXT("bus or tram line"));
									}
									else if (Item.Kind == EDctStatement::Property)
									{
										DeclareName(RailNames, Item.Name, Item.NamePos, TEXT("rail line"));
									}
								}
							}
						}
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("landmark"))
					{
						DeclareName(LandmarkNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("landmark"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("anchor"))
					{
						DeclareName(AnchorNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("anchor"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("reserve"))
					{
						DeclareName(ReserveNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("reserve"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("sightline"))
					{
						DeclareName(SightlineNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("sightline"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("variant"))
					{
						DeclareName(VariantNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("variant"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("region"))
					{
						DeclareName(RegionNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("region"));
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("skybridge"))
					{
						DeclareName(SkybridgeNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("skybridge"));
					}
					else if (Statement.Kind == EDctStatement::Block && (Statement.Keyword == TEXT("deck") || Statement.Keyword == TEXT("megastructure")))
					{
						// A megastructure's roof is a deck of its name.
						DeclareName(DeckNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, *Statement.Keyword);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("district"))
					{
						DeclareName(DistrictNames, Statement.Name, Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos, TEXT("district"));
						for (const int32 Inner : Statement.Children)
						{
							const FDctStatement& Patch = StatementAt(Inner);
							if (Patch.Kind == EDctStatement::Block && Patch.Keyword == TEXT("patch"))
							{
								DeclareName(DistrictNames, Patch.Name, Patch.Name.IsEmpty() ? Patch.Pos : Patch.NamePos, TEXT("district"));
							}
						}
					}
				}
				for (const TPair<FString, FSourcePos>& Area : AreaNames)
				{
					if (ClassNames.Contains(Area.Key))
					{
						Error(Codes::DuplicateName, Area.Value, FString::Printf(TEXT("%s is both an area and a road class, so dist(%s) could mean either"), *Area.Key, *Area.Key));
					}
				}
				for (const TPair<FString, FSourcePos>& Road : RoadNames)
				{
					if (ClassNames.Contains(Road.Key) || AreaNames.Contains(Road.Key))
					{
						Error(Codes::DuplicateName, Road.Value, FString::Printf(TEXT("%s is both a road and %s, so dist(%s) could mean either"), *Road.Key,
							ClassNames.Contains(Road.Key) ? TEXT("a road class") : TEXT("an area"), *Road.Key));
					}
				}
				for (const TPair<FString, FSourcePos>& Rail : RailNames)
				{
					if (RoadNames.Contains(Rail.Key) || ClassNames.Contains(Rail.Key) || AreaNames.Contains(Rail.Key))
					{
						Error(Codes::DuplicateName, Rail.Value, FString::Printf(TEXT("%s is both a rail line and %s, so dist(%s) could mean either"), *Rail.Key,
							RoadNames.Contains(Rail.Key) ? TEXT("a road") : ClassNames.Contains(Rail.Key) ? TEXT("a road class") : TEXT("an area"), *Rail.Key));
					}
				}
			}

			// -------------------------------------------------------------- the city

			void CompileCity(const FDctStatement& Block)
			{
				City->City = Block.Name;
				if (Block.Name.IsEmpty())
				{
					Error(Codes::MissingArgument, Block.Pos, TEXT("the city needs a name, as in city Harbour(Seed = 7) { ... }"));
				}
				if (Block.Call != INDEX_NONE)
				{
					TArray<const FAstArg*> Bound;
					Bind(Tree.Calls[Block.Call], { TEXT("Seed"), TEXT("Paint") }, Bound);
					Bound.SetNumZeroed(2);
					int64 Seed = 0;
					if (Bound[0] && ReadWhole(ArgExpr(*Bound[0], TEXT("Seed")), TEXT("Seed"), TNumericLimits<int64>::Min(), Seed))
					{
						City->Seed = Seed;
					}
					FString PaintPath;
					if (Bound[1] && ReadString(Bound[1], TEXT("Paint"), PaintPath))
					{
						bPainted = true;
						if (!Splines)
						{
							Error(Codes::PaintNotFound, Bound[1]->Pos, FString::Printf(TEXT("there is nothing to read the paint %s from: compile in the level that holds it"), *PaintPath));
						}
						else if (!Splines->ReadPaint(PaintPath, City->Paint))
						{
							Error(Codes::PaintNotFound, Bound[1]->Pos, FString::Printf(TEXT("no Dream City Paint at %s"), *PaintPath));
						}
						PaintName = PaintPath;
					}
				}

				Declare(Block);
				// The fields first: a class or a district gives them values, wherever in the file it stands.
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Declaration && Statement.Keyword == TEXT("field") && FieldNames.Contains(Statement.Name))
					{
						CompileField(Statement);
					}
				}

				TSet<FString> Given;
				bool bNetwork = false;
				bool bSurfaces = false;
				const FDctStatement* LifeBlock = nullptr;
				bool bEdits = false;
				bool bStreets = false;
				TArray<int32> Megastructures;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					switch (Statement.Kind)
					{
					case EDctStatement::Property:
						if (!Once(Given, Statement))
						{
							break;
						}
						if (Statement.Name == TEXT("Boundary"))
						{
							CompileBoundary(Statement);
						}
						else if (Statement.Name == TEXT("Ground"))
						{
							CompileGround(Statement);
						}
						else if (Statement.Name == TEXT("Drive"))
						{
							CompileDrive(Statement);
						}
						else if (Statement.Name == TEXT("Outskirts"))
						{
							// How far out round its boundary the city draws its ground: a world of its own.
							const int32 Value = ExprOf(Statement, TEXT("a length"));
							double Outskirts = 0;
							if (Value != INDEX_NONE && ReadAtLeast(Value, EDim::Length, TEXT("Outskirts"), 0.0, Outskirts))
							{
								City->Outskirts = Outskirts;
							}
						}
						else if (Statement.Name == TEXT("Night"))
						{
							CompileNight(Statement);
						}
						else if (Statement.Name == TEXT("Crowd"))
						{
							CompileCrowd(Statement);
						}
						else if (Statement.Name == TEXT("PierLights"))
						{
							// A panel of light on each face of every pier holding a raised road or rail line up.
							if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
							{
								City->bPierLights = ExprAt(Statement.Value).bBool;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("PierLights is true, a panel of light on each face of every pier holding a raised road or rail line up, or false"));
							}
						}
						else if (Statement.Name == TEXT("ParkTerraces"))
						{
							// On ground of its own, how high each terrace of a park on a slope stands above the next: 50 cm at the least.
							const int32 Value = ExprOf(Statement, TEXT("a length"));
							double Step = 0;
							if (Value != INDEX_NONE && ReadAtLeast(Value, EDim::Length, TEXT("ParkTerraces"), 50.0, Step))
							{
								City->ParkTerraces = Step;
							}
						}
						else if (Statement.Name == TEXT("PlazaGrammar") || Statement.Name == TEXT("ParkGrammar"))
						{
							// The grammar each plaza, or each park, is dressed with as a lot of its own.
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is the name of the grammar the open ground is dressed with, as in %s = Gardens"), *Statement.Name, *Statement.Name));
							}
							else if (Statement.Name == TEXT("PlazaGrammar"))
							{
								City->PlazaGrammar = FName(Word);
								City->PlazaGrammarPosition = PositionOf(Statement.ValuePos);
							}
							else
							{
								City->ParkGrammar = FName(Word);
								City->ParkGrammarPosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("RoadBlockade") || Statement.Name == TEXT("WalkwayBlockade") || Statement.Name == TEXT("FenceBlockade") || Statement.Name == TEXT("GateBlockade"))
						{
							// The street profile each kind of blockade is dressed with, in EDreamCityBlockadeKind's order.
							const int32 Kind = Statement.Name == TEXT("RoadBlockade") ? 0 : Statement.Name == TEXT("WalkwayBlockade") ? 1 : Statement.Name == TEXT("FenceBlockade") ? 2 : 3;
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is the name of the street profile its blockades are dressed with, as in %s = %s"), *Statement.Name, *Statement.Name, *Statement.Name));
							}
							else
							{
								City->BlockadeProfiles[Kind] = FName(Word);
								City->BlockadeProfilePositions[Kind] = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("Settle"))
						{
							// The settle table the city's dressing is settled by.
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Settle is the name of a settle table, as in Settle = EastAsia"));
							}
							else
							{
								City->Settle = FName(Word);
								City->SettlePosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("Preset"))
						{
							// The preset the city takes what it does not say itself from.
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Preset is the name of a preset, as in Preset = Tokyo"));
							}
							else
							{
								City->Preset = FName(Word);
								City->PresetPosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("DropHidden"))
						{
							// The bake leaves out what no one can see, as an audit finds it.
							if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
							{
								City->bDropHidden = ExprAt(Statement.Value).bBool;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("DropHidden is true, the bake leaving out what no one can see -- a piece shut in a building, one sunk under the ground -- or false"));
							}
						}
						else if (Statement.Name == TEXT("Season"))
						{
							// The season the city is dressed for: what its grammars read as season.<Season>, and its kits' slots are drawn for.
							const FString Word = WordOf(Statement);
							if (!DreamCity::Seasons::IsSeason(Word))
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Season is the season the city is dressed for: Spring, Summer, Autumn or Winter"));
							}
							else
							{
								City->Season = FName(Word);
							}
						}
						else if (Statement.Name == TEXT("Names"))
						{
							// The names table its streets are named from.
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Names is the name of a names table, as in Names = Harbour"));
							}
							else
							{
								City->Names = FName(Word);
								City->NamesPosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("AddressFrom"))
						{
							// Where its streets are numbered from: each starts at its end nearer it.
							const int32 Value = Statement.bSet ? INDEX_NONE : Statement.Value;
							const FAstExpr* Tuple = Tree.Exprs.IsValidIndex(Value) ? &ExprAt(Value) : nullptr;
							double X = 0;
							double Y = 0;
							if (!Tuple || Tuple->Kind != EAstExpr::Tuple || Tuple->Children.Num() != 2)
							{
								Error(Codes::AddressFromWrong, Statement.ValuePos, TEXT("AddressFrom is a point of two lengths, where the city's streets are numbered from, as in AddressFrom = (120m, -40m)"));
							}
							else if (ReadFixed(Tuple->Children[0], EDim::Length, TEXT("AddressFrom"), X) && ReadFixed(Tuple->Children[1], EDim::Length, TEXT("AddressFrom"), Y))
							{
								City->bAddressFrom = true;
								City->AddressFrom = FVector2D(X, Y);
							}
						}
						else if (Statement.Name == TEXT("Brands"))
						{
							// The brands table its shops are of.
							const FString Word = WordOf(Statement);
							if (Word.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Brands is the name of a brands table, as in Brands = Town"));
							}
							else
							{
								City->Brands = FName(Word);
								City->BrandsPosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("Adverts"))
						{
							// The adverts tables its faces' pictures are of: one, or several in a tuple.
							const FAstExpr* Expr = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
							TArray<FName> Tables;
							bool bNames = Expr != nullptr;
							if (Expr && Expr->Kind == EAstExpr::Tuple)
							{
								for (const int32 Named : Expr->Children)
								{
									const FAstExpr& Item = ExprAt(Named);
									bNames &= Item.Kind == EAstExpr::Name && !Item.Text.IsEmpty();
									Tables.AddUnique(FName(Item.Text));
								}
							}
							else if (Expr)
							{
								bNames = Expr->Kind == EAstExpr::Name && !Expr->Text.IsEmpty();
								Tables.Add(FName(Expr->Text));
							}
							if (!bNames || Tables.IsEmpty())
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Adverts names adverts tables, as in Adverts = TownAds or Adverts = (TownAds, TownAds2)"));
							}
							else
							{
								City->Adverts = MoveTemp(Tables);
								City->AdvertsPosition = PositionOf(Statement.ValuePos);
							}
						}
						else if (Statement.Name == TEXT("Kerb"))
						{
							// How high the sidewalks stand above the carriageways: up to a step's height.
							const int32 Value = ExprOf(Statement, TEXT("a length"));
							double Kerb = 0;
							if (Value != INDEX_NONE && ReadAtLeast(Value, EDim::Length, TEXT("Kerb"), 0.0, Kerb))
							{
								if (Kerb > 30.0)
								{
									Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Kerb is how high a sidewalk stands above its road, from 0 to 30cm"));
								}
								else
								{
									City->Kerb = Kerb;
								}
							}
						}
						else if (Statement.Name == TEXT("StopWord") || Statement.Name == TEXT("BusWord"))
						{
							// What is painted before a stop line, and along a bus lane: STOP and BUS, or a city's own words for them.
							const bool bStop = Statement.Name == TEXT("StopWord");
							if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::String && !ExprAt(Statement.Value).Text.IsEmpty())
							{
								(bStop ? City->StopWord : City->BusWord) = ExprAt(Statement.Value).Text;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, bStop ? TEXT("StopWord is what is painted before a stop line, as in StopWord = \"STOP\";")
									: TEXT("BusWord is what is painted along a bus lane, as in BusWord = \"BUS\";"));
							}
						}
						else if (Statement.Name == TEXT("SignWords"))
						{
							ReadSignWords(Statement, City->SignWords);
						}
						else if (Statement.Name == TEXT("SignFont"))
						{
							ReadSignFont(Statement, City->SignFont);
						}
						else if (Statement.Name == TEXT("SignInk"))
						{
							ReadSignInk(Statement, City->SignInk);
						}
						else if (Statement.Name == TEXT("RaisedSigns"))
						{
							TOptional<bool> Raised;
							ReadRaisedSigns(Statement, Raised);
							City->bRaisedSigns = Raised.Get(false);
						}
						else if (Statement.Name == TEXT("DistanceFields"))
						{
							// How finely its cells' meshes build their distance fields: a bake of a large city spends most of its time on them.
							const FString Word = WordOf(Statement);
							if (Word == TEXT("Full") || Word == TEXT("Half") || Word == TEXT("Off"))
							{
								City->DistanceFields = Word == TEXT("Full") ? EDreamCityDistanceFields::Full : Word == TEXT("Half") ? EDreamCityDistanceFields::Half : EDreamCityDistanceFields::Off;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("DistanceFields is Full, Half or Off: how finely its cells' meshes build their distance fields"));
							}
						}
						else
						{
							Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a city has no property %s; it takes Ground, Boundary, Outskirts, Drive, Kerb, StopWord, BusWord, SignWords, SignFont, SignInk, RaisedSigns, DistanceFields, Night, Crowd, PierLights, ParkTerraces, PlazaGrammar, ParkGrammar, RoadBlockade, WalkwayBlockade, FenceBlockade, GateBlockade, Settle, Brands, Adverts, Names, AddressFrom, Preset, Season and DropHidden"), *Statement.Name));
						}
						break;

					case EDctStatement::Declaration:
						if (Statement.Keyword == TEXT("area"))
						{
							CompileArea(Statement);
						}
						else if (Statement.Keyword != TEXT("field"))
						{
							Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("unknown declaration %s: a city declares areas and fields, as in area Old = polygon(...); or field Damage = amount();"), *Statement.Keyword));
						}
						break;

					case EDctStatement::Block:
						if (Statement.Keyword == TEXT("network"))
						{
							if (bNetwork)
							{
								Error(Codes::DuplicateName, Statement.Pos, TEXT("a city has one network"));
								break;
							}
							bNetwork = true;
							CompileNetwork(Statement);
						}
						else if (Statement.Keyword == TEXT("district"))
						{
							CompileDistrict(Statement, INDEX_NONE);
						}
						else if (Statement.Keyword == TEXT("landmark"))
						{
							CompileLandmark(Statement);
						}
						else if (Statement.Keyword == TEXT("anchor"))
						{
							CompileAnchor(Statement);
						}
						else if (Statement.Keyword == TEXT("reserve"))
						{
							CompileReserve(Statement);
						}
						else if (Statement.Keyword == TEXT("sightline"))
						{
							CompileSightline(Statement);
						}
						else if (Statement.Keyword == TEXT("variant"))
						{
							CompileVariant(Statement);
						}
						else if (Statement.Keyword == TEXT("region"))
						{
							CompileRegion(Statement);
						}
						else if (Statement.Keyword == TEXT("deck"))
						{
							CompileDeck(Statement);
						}
						else if (Statement.Keyword == TEXT("skybridge"))
						{
							CompileSkybridge(Statement);
						}
						else if (Statement.Keyword == TEXT("megastructure"))
						{
							// Once the network is read: its stairs climb from the streets.
							Megastructures.Add(Child);
						}
						else if (Statement.Keyword == TEXT("surfaces") && Statement.Name.IsEmpty() && Statement.Call == INDEX_NONE)
						{
							if (bSurfaces)
							{
								Error(Codes::DuplicateName, Statement.Pos, TEXT("a city has one surfaces block"));
								break;
							}
							bSurfaces = true;
							CompileSurfaces(Statement);
						}
						else if (Statement.Keyword == TEXT("life"))
						{
							if (LifeBlock)
							{
								Error(Codes::DuplicateName, Statement.Pos, TEXT("a city has one life block"));
								break;
							}
							if (!Statement.Name.IsEmpty() || Statement.Call != INDEX_NONE)
							{
								Error(Codes::LifeUnknown, Statement.NamePos, TEXT("life takes neither a name nor arguments: life { Hours = { ... }; routine Worker { ... } }"));
							}
							LifeBlock = &Statement;
							CompileLife(Statement);
						}
						else if (Statement.Keyword == TEXT("rule"))
						{
							// Once the network and the areas are read: a rule rules them.
							PlayRules.Add(Child);
						}
						else if (Statement.Keyword == TEXT("streets") && Statement.Name.IsEmpty() && Statement.Call == INDEX_NONE)
						{
							if (bStreets)
							{
								Error(Codes::DuplicateName, Statement.Pos, TEXT("a city has one streets block"));
								break;
							}
							bStreets = true;
							CompileStreets(Statement);
						}
						else if (Statement.Keyword == TEXT("edits") && Statement.Name.IsEmpty() && Statement.Call == INDEX_NONE)
						{
							if (bEdits)
							{
								Error(Codes::DuplicateName, Statement.Pos, TEXT("a city has one edits block"));
								break;
							}
							bEdits = true;
							CompileEdits(Statement);
						}
						else
						{
							Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a city holds a network, districts, areas, landmarks, anchors, reserves, sightlines, variants, regions, decks, megastructures, skybridges, its surfaces, its rules of play, its edits and its streets, not %s"), *Describe(Statement)));
						}
						break;

					case EDctStatement::Call:
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s(...) belongs in the network's pipeline"), *Statement.Name));
						break;
					}
				}

				if (City->Districts.IsEmpty())
				{
					Warning(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("city %s has no district, so no block is zoned and no lot is made"), *Block.Name));
				}
				CheckLife(LifeBlock ? LifeBlock->Pos : Block.Pos);
				for (const int32 Interchange : Interchanges)
				{
					CompileInterchange(StatementAt(Interchange));
				}
				for (const int32 Underground : Undergrounds)
				{
					CompileUnderground(StatementAt(Underground));
				}
				for (const int32 Walkway : Walkways)
				{
					CompileWalkway(StatementAt(Walkway));
				}
				for (const int32 Rule : PlayRules)
				{
					CompileRule(StatementAt(Rule));
				}
				// The stairs a rail class names are a way on foot of the network's.
				for (const FDreamCityRailClass& Rail : City->RailClasses)
				{
					const FSourcePos* At = RailStairsAt.Find(Rail.Name);
					if (!At || Rail.Stairs.IsNone())
					{
						continue;
					}
					const FDreamCityRoadClass* Stairs = City->Classes.FindByPredicate([&Rail](const FDreamCityRoadClass& Candidate) { return Candidate.Name == Rail.Stairs; });
					if (!Stairs)
					{
						Error(Codes::UnknownName, *At, FString::Printf(TEXT("rail class %s: the network declares no class %s for its stairs"), *Rail.Name.ToString(), *Rail.Stairs.ToString()));
					}
					else if (!Stairs->Street.bFoot)
					{
						Error(Codes::WrongArgument, *At, FString::Printf(TEXT("rail class %s: its stairs are for people on foot: class %s says Foot = true"), *Rail.Name.ToString(), *Rail.Stairs.ToString()));
					}
					else if (Stairs->Street.Moving > 0.0)
					{
						Error(Codes::WrongArgument, *At, FString::Printf(TEXT("rail class %s: its stairs are walked, and class %s moves: name it as the class's Escalator"), *Rail.Name.ToString(), *Rail.Stairs.ToString()));
					}
				}
				// Its escalators are a way on foot that moves, beside its stairs.
				for (const FDreamCityRailClass& Rail : City->RailClasses)
				{
					const FSourcePos* At = RailEscalatorAt.Find(Rail.Name);
					if (!At || Rail.Escalator.IsNone())
					{
						continue;
					}
					const FDreamCityRoadClass* Escalator = City->Classes.FindByPredicate([&Rail](const FDreamCityRoadClass& Candidate) { return Candidate.Name == Rail.Escalator; });
					if (!Escalator)
					{
						Error(Codes::UnknownName, *At, FString::Printf(TEXT("rail class %s: the network declares no class %s for its escalators"), *Rail.Name.ToString(), *Rail.Escalator.ToString()));
					}
					else if (!Escalator->Street.bFoot || Escalator->Street.Moving <= 0.0)
					{
						Error(Codes::WrongArgument, *At, FString::Printf(TEXT("rail class %s: its escalators carry people on foot: class %s says Foot = true and how fast it moves, as Moving = 0.5"),
							*Rail.Name.ToString(), *Rail.Escalator.ToString()));
					}
					else if (Rail.Stairs.IsNone())
					{
						Error(Codes::WrongArgument, *At, FString::Printf(TEXT("rail class %s: an escalator stands beside a station's stairs: name its Stairs too"), *Rail.Name.ToString()));
					}
				}
				// Its lifts stand beside its stairs, their ways of the stairs' class.
				for (const FDreamCityRailClass& Rail : City->RailClasses)
				{
					const FSourcePos* At = RailLiftAt.Find(Rail.Name);
					if (At && Rail.bLift && Rail.Stairs.IsNone())
					{
						Error(Codes::WrongArgument, *At, FString::Printf(TEXT("rail class %s: a lift stands beside a station's stairs, its ways built as they are: name its Stairs too"), *Rail.Name.ToString()));
					}
				}
				for (const int32 Megastructure : Megastructures)
				{
					CompileMegastructure(StatementAt(Megastructure));
				}
				ResolveFields();
				ResolveFacings();
				for (const TPair<FString, TArray<TArray<FVector2D>>>& Named : RoadLines)
				{
					City->Lines.Add(FName(Named.Key), Named.Value);
				}
				CheckInsideLines();
				CheckReachable();
			}

			/** inside() and outside() of a road, water or wall ask whether a place lies within it: it has to close. */
			void CheckInsideLines()
			{
				for (const TPair<FString, FSourcePos>& Asked : InsideLines)
				{
					const TArray<TArray<FVector2D>>* Lines = RoadLines.Find(Asked.Key);
					if (Lines && !Lines->ContainsByPredicate([](const TArray<FVector2D>& Line) { return Line.Num() >= 4 && Line[0] == Line.Last(); }))
					{
						Error(Codes::WrongArgument, Asked.Value, FString::Printf(TEXT("%s is an open line, with no inside: inside() and outside() take an area, or a road, water or wall that closes on itself"), *Asked.Key));
					}
				}
			}

			void CompileGround(const FDctStatement& Statement)
			{
				if (WordOf(Statement) == TEXT("Flat"))
				{
					return;
				}
				if (const FAstCall* Call = CallOf(Statement); Call && Call->Name == TEXT("Project"))
				{
					TArray<const FAstArg*> Bound;
					if (!Bind(*Call, { TEXT("Actor") }, Bound))
					{
						return;
					}
					Bound.SetNumZeroed(1);
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call->Pos, TEXT("Project() needs the actor to stand on, as in Project(Actor = \"Island/Terrain\")"));
						return;
					}
					ReadString(Bound[0], TEXT("the actor"), City->Ground);
					City->GroundPosition = PositionOf(Statement.Pos);
					return;
				}
				if (const FAstCall* Call = CallOf(Statement); Call && Call->Name == TEXT("Height"))
				{
					TArray<const FAstArg*> Bound;
					if (!Bind(*Call, { TEXT("Z") }, Bound))
					{
						return;
					}
					Bound.SetNumZeroed(1);
					if (!Bound[0] || Bound[0]->Expr == INDEX_NONE)
					{
						Error(Codes::MissingArgument, Call->Pos, TEXT("Height() takes the ground's height at a place, as in Height(40m * noise(800m, 3))"));
						return;
					}
					FAllowed Allowed;
					Allowed.bPlace = true;
					Allowed.Where = TEXT("in the ground's Height, which asks about a place: block.x, block.y, noise(), dist(), near(), inside(), outside(), east(), west(), center and paint()");
					City->GroundHeight = CompileAs(Bound[0]->Expr, Allowed, EDim::Length, TEXT("the ground's Height"));
					City->GroundPosition = PositionOf(Statement.Pos);
					return;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Ground is Flat, Project(Actor = \"Folder/Label\") or Height(...), the ground's height at each place"));
			}

			/** A material per kind of street surface: a path, or material(path, Tile) to say how far its texture repeats. */
			void CompileSurfaces(const FDctStatement& Block)
			{
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, TEXT("surfaces holds a material per kind of street surface, as in Sidewalk = material(\"/Game/City/MI_Paving\", Tile = 4m);"));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const int64 Kind = StaticEnum<EDreamCitySurfaceKind>()->GetValueByNameString(Statement.Name, EGetByNameFlags::CaseSensitive);
					if (Kind == INDEX_NONE || Kind == static_cast<int64>(EDreamCitySurfaceKind::Building) || Kind == static_cast<int64>(EDreamCitySurfaceKind::StreetPiece))
					{
						// Every kind there is, but a building's and what the street profiles place, which are drawn in their own.
						const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
						TArray<FString> Names;
						for (int32 Each = 0; Each < Kinds->NumEnums() - (Kinds->ContainsExistingMax() ? 1 : 0); ++Each)
						{
							const int64 Value = Kinds->GetValueByIndex(Each);
							if (Value != static_cast<int64>(EDreamCitySurfaceKind::Building) && Value != static_cast<int64>(EDreamCitySurfaceKind::StreetPiece))
							{
								Names.Add(Kinds->GetNameStringByIndex(Each));
							}
						}
						const FString Last = Names.Num() > 1 ? Names.Pop() : FString();
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("%s is not a kind of street surface: %s%s%s"), *Statement.Name,
							*FString::Join(Names, TEXT(", ")), Last.IsEmpty() ? TEXT("") : TEXT(" or "), *Last));
						continue;
					}
					FDreamCityStreetMaterial Street;
					FSourcePos PathPos = Statement.ValuePos;
					const FAstCall* Call = CallOf(Statement);
					if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::String)
					{
						Street.Material = ExprAt(Statement.Value).Text;
					}
					else if (Call && Call->Name == TEXT("material"))
					{
						TArray<const FAstArg*> Bound;
						if (!Bind(*Call, { TEXT("Path"), TEXT("Tile") }, Bound))
						{
							continue;
						}
						if (!Bound[0])
						{
							Error(Codes::MissingArgument, Call->Pos, TEXT("material() needs the material's path, as in material(\"/Game/City/MI_Paving\", Tile = 4m)"));
							continue;
						}
						PathPos = Bound[0]->Pos;
						if (!ReadString(Bound[0], TEXT("the path"), Street.Material)
							|| (Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Tile"), 1.0, TNumericLimits<double>::Max(), Street.Tile)))
						{
							continue;
						}
					}
					else
					{
						Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is a material's path, or material(\"/Game/City/MI_Paving\", Tile = 4m)"), *Statement.Name));
						continue;
					}
					if (!Street.Material.StartsWith(TEXT("/")))
					{
						Error(Codes::WrongArgument, PathPos, TEXT("a material is its path, as in \"/Game/City/MI_Paving\""));
						continue;
					}
					City->StreetMaterials.Add(FName(Statement.Name), Street);
				}
			}

			/** Night = night(Shops = 1, Windows = 1, Lamps = 1, ShopLights = 8): how brightly the city gives light at night, each
			 *  not negative, and how many of the lights near the view are its shops', up to 256; what is not given as it was. */
			void CompileNight(const FDctStatement& Statement)
			{
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("night"))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Night is night(Shops = 1, Windows = 1, Lamps = 1, ShopLights = 8): how brightly the shops, the windows and the street lamps give light at night, and how many of the lights near the view are the shops'"));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { TEXT("Shops"), TEXT("Windows"), TEXT("Lamps"), TEXT("ShopLights") }, Bound))
				{
					return;
				}
				Bound.SetNumZeroed(4);
				FDreamCityNightLight& Light = City->NightLight;
				float* const Factors[] = { &Light.Shops, &Light.Windows, &Light.Lamps };
				const TCHAR* const Names[] = { TEXT("Shops"), TEXT("Windows"), TEXT("Lamps") };
				for (int32 Index = 0; Index < 3; ++Index)
				{
					double Value = 0;
					if (Bound[Index] && ReadBetween(Bound[Index], EDim::Scalar, Names[Index], 0.0, TNumericLimits<double>::Max(), Value))
					{
						*Factors[Index] = static_cast<float>(Value);
					}
				}
				int64 ShopLights = 0;
				if (Bound[3] && ReadWhole(ArgExpr(*Bound[3], TEXT("ShopLights")), TEXT("ShopLights"), 0, ShopLights, 256))
				{
					Light.ShopLights = static_cast<int32>(ShopLights);
				}
			}

			/** Crowd = crowd(Main = 2, ShopDoors = 0.08, HomeDoors = 0.02, Station = 1.5, Crossing = 0.3, Night = 0.6): how busy its
			 *  sidewalks are one to the next, each not negative, Night up to 1; what is not given as it was. */
			void CompileCrowd(const FDctStatement& Statement)
			{
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("crowd"))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Crowd is crowd(Main = 2, ShopDoors = 0.08, HomeDoors = 0.02, Station = 1.5, Crossing = 0.3, Night = 0.6): how much busier a main street, a door into a shop or a home to 100 m, a station's way up and a crossing make a sidewalk, and how much of a shopping street's crowd goes as its shops shut"));
					return;
				}
				const TCHAR* const Names[] = { TEXT("Main"), TEXT("ShopDoors"), TEXT("HomeDoors"), TEXT("Station"), TEXT("Crossing"), TEXT("Night") };
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { Names[0], Names[1], Names[2], Names[3], Names[4], Names[5] }, Bound))
				{
					return;
				}
				Bound.SetNumZeroed(6);
				FDreamCityCrowdLevels& Levels = City->Crowd;
				float* const Values[] = { &Levels.Main, &Levels.ShopDoors, &Levels.HomeDoors, &Levels.Station, &Levels.Crossing, &Levels.Night };
				for (int32 Index = 0; Index < 6; ++Index)
				{
					double Value = 0;
					if (Bound[Index] && ReadBetween(Bound[Index], EDim::Scalar, Names[Index], 0.0, Index == 5 ? 1.0 : TNumericLimits<double>::Max(), Value))
					{
						*Values[Index] = static_cast<float>(Value);
					}
				}
			}

			// -------------------------------------------------------------- life (Life.md)

			/** The city's life, what a district has otherwise. */
			FDreamCityLifeDistrict& LifeDistrict(const FName District)
			{
				FDreamCityLifeDistrict* Found = City->Life.Districts.FindByPredicate([District](const FDreamCityLifeDistrict& Each) { return Each.District == District; });
				if (Found)
				{
					return *Found;
				}
				FDreamCityLifeDistrict& Made = City->Life.Districts.AddDefaulted_GetRef();
				Made.District = District;
				return Made;
			}

			/** One span of hours, From .. To in hours of the day: From from 0 up to 24, To after it by less than a day or, before
			 *  it, past midnight. */
			bool ReadSpan(const int32 AstIndex, const TCHAR* What, FVector2f& OutSpan)
			{
				const FAstExpr* Range = Tree.Exprs.IsValidIndex(AstIndex) ? &ExprAt(AstIndex) : nullptr;
				if (!Range || Range->Kind != EAstExpr::Range || Range->Children.Num() < 2)
				{
					Error(Codes::LifeHours, Range ? Range->Pos : FSourcePos(), FString::Printf(TEXT("%s is a range of hours, as in 7 .. 21, or 18 .. 2 for one that shuts after midnight; half past is .5"), What));
					return false;
				}
				double From = 0.0;
				double To = 0.0;
				if (!ReadFixed(Range->Children[0], EDim::Scalar, What, From) || !ReadFixed(Range->Children[1], EDim::Scalar, What, To))
				{
					return false;
				}
				if (From < 0.0 || From >= 24.0 || To < 0.0 || To > 48.0 || To == From || To - From >= 24.0 + UE_KINDA_SMALL_NUMBER)
				{
					Error(Codes::LifeHours, Range->Pos, FString::Printf(TEXT("%s opens at an hour from 0 up to 24 and shuts at another, within a day of it"), What));
					return false;
				}
				OutSpan = FVector2f(static_cast<float>(From), static_cast<float>(To));
				return true;
			}

			/** One span or two, (a .. b, c .. d). */
			bool ReadSpans(const int32 AstIndex, const TCHAR* What, TArray<FVector2f>& OutSpans)
			{
				OutSpans.Reset();
				const FAstExpr* Value = Tree.Exprs.IsValidIndex(AstIndex) ? &ExprAt(AstIndex) : nullptr;
				if (Value && Value->Kind == EAstExpr::Tuple)
				{
					if (Value->Children.Num() > 2)
					{
						Error(Codes::LifeHours, Value->Pos, FString::Printf(TEXT("%s has two spans at most, as in (11 .. 14, 17 .. 22)"), What));
						return false;
					}
					for (const int32 Child : Value->Children)
					{
						FVector2f Span;
						if (!ReadSpan(Child, What, Span))
						{
							return false;
						}
						OutSpans.Add(Span);
					}
					return true;
				}
				FVector2f Span;
				if (!ReadSpan(AstIndex, What, Span))
				{
					return false;
				}
				OutSpans.Add(Span);
				return true;
			}

			/** Hours = { Cafe: 7 .. 21, Noodles: (11 .. 14, 17 .. 22) }: when the shops of each category are open. */
			void CompileHours(const FDctStatement& Statement, TArray<FDreamCityOpenHours>& Into)
			{
				if (!Statement.bSet)
				{
					Error(Codes::LifeHours, Statement.ValuePos, TEXT("Hours is a set of categories and their hours, as in { Cafe: 7 .. 21, Noodles: (11 .. 14, 17 .. 22), Bar: 18 .. 2 }"));
					return;
				}
				for (const FDctItem& Item : Statement.Items)
				{
					FDreamCityOpenHours Hours;
					Hours.Category = FName(Item.Name);
					if (Item.Value == INDEX_NONE || !ReadSpans(Item.Value, *Item.Name, Hours.Spans))
					{
						if (Item.Value == INDEX_NONE)
						{
							Error(Codes::LifeHours, Item.Pos, FString::Printf(TEXT("%s takes its hours, as in %s: 10 .. 21"), *Item.Name, *Item.Name));
						}
						continue;
					}
					if (FDreamCityOpenHours* Same = Into.FindByPredicate([&Hours](const FDreamCityOpenHours& Each) { return Each.Category == Hours.Category; }))
					{
						Warning(Codes::LifeTwice, Item.Pos, FString::Printf(TEXT("%s's hours are given twice: the later are taken"), *Item.Name));
						*Same = MoveTemp(Hours);
						continue;
					}
					Into.Add(MoveTemp(Hours));
				}
			}

			/** Routines = { Worker: 30%, Nightowl: 25% }: a district's shares of the routines otherwise than the city's. */
			void CompileRoutineShares(const FDctStatement& Statement, TArray<FDreamCityRoutineShare>& Into)
			{
				if (!Statement.bSet)
				{
					Error(Codes::LifeUnknown, Statement.ValuePos, TEXT("Routines is a set of routines and their shares, as in { Worker: 30%, Nightowl: 25% }"));
					return;
				}
				for (const FDctItem& Item : Statement.Items)
				{
					double Share = 0.0;
					if (Item.Value == INDEX_NONE || !ReadFixed(Item.Value, EDim::Scalar, *Item.Name, Share) || Share < 0.0 || Share > 1.0)
					{
						Error(Codes::LifeUnknown, Item.Pos, FString::Printf(TEXT("%s takes its share, 0%% to 100%%, as in %s: 30%%"), *Item.Name, *Item.Name));
						continue;
					}
					FDreamCityRoutineShare& Given = Into.AddDefaulted_GetRef();
					Given.Routine = FName(Item.Name);
					Given.Share = static_cast<float>(Share);
					RoutineSharesAt.Add({ Given.Routine, Item.Pos });
				}
			}

			/** Where a district gave a routine's share, for CheckLife to find the routine. */
			TArray<TPair<FName, FSourcePos>> RoutineSharesAt;

			/** Parking = { Home: (40%, 85%) }: how full the spots beside each use's lots are by day and by night. */
			void CompileParking(const FDctStatement& Statement)
			{
				if (!Statement.bSet)
				{
					Error(Codes::LifeParking, Statement.ValuePos, TEXT("Parking is a set of uses and how full their spots are by day and by night, as in { Home: (40%, 85%), Shop: (80%, 25%) }"));
					return;
				}
				for (const FDctItem& Item : Statement.Items)
				{
					const FAstExpr* Value = Item.Value == INDEX_NONE ? nullptr : &ExprAt(Item.Value);
					double Day = 0.0;
					double Night = 0.0;
					if (!Value || Value->Kind != EAstExpr::Tuple || Value->Children.Num() != 2 || !ReadFixed(Value->Children[0], EDim::Scalar, *Item.Name, Day)
						|| !ReadFixed(Value->Children[1], EDim::Scalar, *Item.Name, Night) || Day < 0.0 || Day > 1.0 || Night < 0.0 || Night > 1.0)
					{
						Error(Codes::LifeParking, Item.Pos, FString::Printf(TEXT("%s takes how full its spots are by day and by night, as in %s: (40%%, 85%%)"), *Item.Name, *Item.Name));
						continue;
					}
					FDreamCityParkingShare Share;
					Share.Use = FName(Item.Name);
					Share.Day = static_cast<float>(Day);
					Share.Night = static_cast<float>(Night);
					if (FDreamCityParkingShare* Same = City->Life.Parking.FindByPredicate([&Share](const FDreamCityParkingShare& Each) { return Each.Use == Share.Use; }))
					{
						Warning(Codes::LifeTwice, Item.Pos, FString::Printf(TEXT("%s's parking is given twice: the later is taken"), *Item.Name));
						*Same = Share;
						continue;
					}
					City->Life.Parking.Add(Share);
				}
			}

			/** routine Name { Share = 45%; Jitter = 40min; commute(7 .. 9, Office, Station); ... } or, a shop's staff,
			 *  routine Staff { Share = 10%; staff(Before = 45min, After = 20min); }. */
			void CompileRoutine(const FDctStatement& Block)
			{
				static const TMap<FString, EDreamCityActivity> Activities = {
					{ TEXT("home"), EDreamCityActivity::Home }, { TEXT("commute"), EDreamCityActivity::Commute }, { TEXT("work"), EDreamCityActivity::Work },
					{ TEXT("lunch"), EDreamCityActivity::Lunch }, { TEXT("errand"), EDreamCityActivity::Errand }, { TEXT("leisure"), EDreamCityActivity::Leisure },
					{ TEXT("night"), EDreamCityActivity::Night }, { TEXT("wander"), EDreamCityActivity::Wander },
				};
				FDreamCityRoutine Routine;
				Routine.Name = FName(Block.Name);
				if (Block.Name.IsEmpty() || Block.Call != INDEX_NONE)
				{
					Error(Codes::LifeUnknown, Block.Pos, TEXT("a routine is named and takes its day in braces: routine Worker { Share = 45%; commute(7 .. 9, Office); ... }"));
					return;
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Property)
					{
						if (!Once(Given, Statement))
						{
							continue;
						}
						double Value = 0.0;
						if (Statement.Name == TEXT("Share"))
						{
							if (ReadFixed(ExprOf(Statement, TEXT("a share")), EDim::Scalar, TEXT("Share"), Value))
							{
								if (Value < 0.0 || Value > 1.0)
								{
									Error(Codes::LifeUnknown, Statement.ValuePos, TEXT("Share is 0% to 100%: how many of those living somewhere keep this routine"));
								}
								Routine.Share = static_cast<float>(FMath::Clamp(Value, 0.0, 1.0));
							}
						}
						else if (Statement.Name == TEXT("Jitter"))
						{
							if (ReadFixed(ExprOf(Statement, TEXT("a time")), EDim::Time, TEXT("Jitter"), Value))
							{
								const double Minutes = Value / 60.0;
								if (Minutes < 0.0 || Minutes > 120.0)
								{
									Warning(Codes::LifeJitter, Statement.ValuePos, FString::Printf(TEXT("Jitter is 0min to 120min: %.0fmin is brought within"), Minutes));
								}
								Routine.Jitter = static_cast<float>(FMath::Clamp(Minutes, 0.0, 120.0));
							}
						}
						else
						{
							Error(Codes::LifeUnknown, Statement.NamePos, FString::Printf(TEXT("a routine takes Share and Jitter, and its day as calls such as commute(7 .. 9, Office): not %s"), *Statement.Name));
						}
						continue;
					}
					if (Statement.Kind != EDctStatement::Call || !Tree.Calls.IsValidIndex(Statement.Call))
					{
						Error(Codes::LifeUnknown, Statement.Pos, FString::Printf(TEXT("a routine holds Share, Jitter and its day as calls such as commute(7 .. 9, Office), not %s"), *Describe(Statement)));
						continue;
					}
					const FAstCall& Call = Tree.Calls[Statement.Call];
					if (Call.Name == TEXT("staff"))
					{
						Routine.bStaff = true;
						TArray<const FAstArg*> Bound;
						if (Bind(Call, { TEXT("Before"), TEXT("After") }, Bound))
						{
							Bound.SetNumZeroed(2);
							double Minutes = 0.0;
							if (Bound[0] && ReadBetween(Bound[0], EDim::Time, TEXT("Before"), 0.0, 4.0 * 3600.0, Minutes))
							{
								Routine.BeforeOpen = static_cast<float>(Minutes / 60.0);
							}
							if (Bound[1] && ReadBetween(Bound[1], EDim::Time, TEXT("After"), 0.0, 4.0 * 3600.0, Minutes))
							{
								Routine.AfterClose = static_cast<float>(Minutes / 60.0);
							}
						}
						continue;
					}
					const EDreamCityActivity* Activity = Activities.Find(Call.Name);
					if (!Activity)
					{
						Error(Codes::LifeActivity, Call.Pos, FString::Printf(TEXT("no activity %s: a routine's day is home, commute, work, lunch, errand, leisure, night and wander, or staff(...) for a shop's staff"), *Call.Name));
						continue;
					}
					FDreamCityRoutineStep Step;
					Step.Activity = *Activity;
					bool bHours = false;
					for (const FAstArg& Arg : Call.Args)
					{
						if (Arg.Name.IsEmpty() && !bHours)
						{
							FVector2f Span;
							if (!ReadSpan(ArgExpr(Arg, *Call.Name), *Call.Name, Span))
							{
								break;
							}
							Step.From = Span.X;
							Step.To = Span.Y < Span.X ? Span.Y + 24.0f : Span.Y;
							bHours = true;
						}
						else if (Arg.Name.IsEmpty())
						{
							const FAstExpr* Goal = Arg.bBraced ? nullptr : &ExprAt(Arg.Expr);
							if (!Goal || Goal->Kind != EAstExpr::Name)
							{
								Error(Codes::LifeActivity, Arg.Pos, FString::Printf(TEXT("%s goes to uses or categories by name, as in %s(12 .. 13, Cafe, Restaurant)"), *Call.Name, *Call.Name));
								continue;
							}
							Step.Goals.Add(FName(Goal->Text));
						}
						else if (Arg.Name == TEXT("Share"))
						{
							double Share = 1.0;
							if (ReadBetween(&Arg, EDim::Scalar, TEXT("Share"), 0.0, 1.0, Share))
							{
								Step.Share = static_cast<float>(Share);
							}
						}
						else if (Arg.Name == TEXT("Seats"))
						{
							const FAstExpr* Seats = Arg.bBraced ? nullptr : &ExprAt(Arg.Expr);
							const TArray<int32> Each = Seats && Seats->Kind == EAstExpr::Tuple ? Seats->Children : Seats ? TArray<int32>{ Arg.Expr } : TArray<int32>();
							for (const int32 One : Each)
							{
								if (ExprAt(One).Kind == EAstExpr::String)
								{
									Step.Seats.Add(ExprAt(One).Text);
								}
								else
								{
									Error(Codes::LifeActivity, ExprAt(One).Pos, TEXT("Seats are the tags of seats to sit at, as in Seats = \"cafe\" or (\"view\", \"shade\")"));
								}
							}
						}
						else
						{
							Error(Codes::LifeActivity, Arg.Pos, FString::Printf(TEXT("%s takes its hours, where to, Share and Seats: not %s"), *Call.Name, *Arg.Name));
						}
					}
					if (!bHours)
					{
						Error(Codes::LifeActivity, Call.Pos, FString::Printf(TEXT("%s takes its hours first, as in %s(9 .. 12)"), *Call.Name, *Call.Name));
						continue;
					}
					Routine.Day.Add(MoveTemp(Step));
				}
				if (Routine.bStaff && !Routine.Day.IsEmpty())
				{
					Warning(Codes::LifeStaff, Block.Pos, FString::Printf(TEXT("routine %s is a shop's staff, who keep their shop's hours: its own stretches of the day go unused"), *Block.Name));
					Routine.Day.Reset();
				}
				if (!Routine.bStaff)
				{
					CheckDay(Routine, Block.Pos);
				}
				if (FDreamCityRoutine* Same = City->Life.Routines.FindByPredicate([&Routine](const FDreamCityRoutine& Each) { return Each.Name == Routine.Name; }))
				{
					Warning(Codes::LifeTwice, Block.Pos, FString::Printf(TEXT("routine %s is given twice: the later is taken"), *Block.Name));
					*Same = MoveTemp(Routine);
					return;
				}
				City->Life.Routines.Add(MoveTemp(Routine));
			}

			/** A routine's day, a quarter of an hour at a time: hours no whole stretch covers, and two whole stretches at once. */
			void CheckDay(const FDreamCityRoutine& Routine, const FSourcePos& Pos)
			{
				int32 Bare = INDEX_NONE;
				int32 Doubled = INDEX_NONE;
				for (int32 Quarter = 0; Quarter < 96; ++Quarter)
				{
					const float At = Quarter * 0.25f + 0.125f;
					int32 Covering = 0;
					for (const FDreamCityRoutineStep& Step : Routine.Day)
					{
						const bool bIn = (At >= Step.From && At < Step.To) || (At + 24.0f >= Step.From && At + 24.0f < Step.To);
						Covering += bIn && Step.Share >= 1.0f ? 1 : 0;
					}
					Bare = Covering == 0 && Bare == INDEX_NONE ? Quarter : Bare;
					Doubled = Covering > 1 && Doubled == INDEX_NONE ? Quarter : Doubled;
				}
				if (Bare != INDEX_NONE)
				{
					Warning(Codes::LifeDay, Pos, FString::Printf(TEXT("routine %s has nothing to do at %d:%02d, and other hours: those of its day nothing covers it spends at home"), *Routine.Name.ToString(), Bare / 4, Bare % 4 * 15));
				}
				if (Doubled != INDEX_NONE)
				{
					Warning(Codes::LifeDay, Pos, FString::Printf(TEXT("routine %s does two things at once at %d:%02d: the stretch written later is taken; give one a Share for some to do it"), *Routine.Name.ToString(), Doubled / 4, Doubled % 4 * 15));
				}
			}

			/** life { Hours = { ... }; Parking = { ... }; routine Worker { ... } }. */
			void CompileLife(const FDctStatement& Block)
			{
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("routine"))
					{
						CompileRoutine(Statement);
					}
					else if (Statement.Kind == EDctStatement::Property && Statement.Name == TEXT("Hours") && Once(Given, Statement))
					{
						CompileHours(Statement, City->Life.Hours);
					}
					else if (Statement.Kind == EDctStatement::Property && Statement.Name == TEXT("Parking") && Once(Given, Statement))
					{
						CompileParking(Statement);
					}
					else if (Statement.Kind != EDctStatement::Property || (Statement.Name != TEXT("Hours") && Statement.Name != TEXT("Parking")))
					{
						Error(Codes::LifeUnknown, Statement.Pos, FString::Printf(TEXT("a life block holds Hours, Parking and routines, not %s"), *Describe(Statement)));
					}
				}
			}

			/** Once the whole city is read: its routines' shares over the library's come to the whole, and every routine a district
			 *  shares otherwise is the city's or the library's. */
			void CheckLife(const FSourcePos& Pos)
			{
				FDreamCityLife Whole = DreamCity::Life::LibraryDefault();
				DreamCity::Life::Over(Whole, City->Life);
				double Shares = 0.0;
				for (const FDreamCityRoutine& Routine : Whole.Routines)
				{
					Shares += Routine.Share;
				}
				if (FMath::Abs(Shares - 1.0) > 0.005)
				{
					Warning(Codes::LifeShares, Pos, FString::Printf(TEXT("the routines' shares come to %.0f%%, with the library's: each is taken as its part of the whole"), Shares * 100.0));
				}
				for (const TPair<FName, FSourcePos>& Shared : RoutineSharesAt)
				{
					if (!Whole.Routines.ContainsByPredicate([&Shared](const FDreamCityRoutine& Each) { return Each.Name == Shared.Key; }))
					{
						Error(Codes::LifeNoRoutine, Shared.Value, FString::Printf(TEXT("no routine %s: the city and the library have %s"), *Shared.Key.ToString(),
							*FString::JoinBy(Whole.Routines, TEXT(", "), [](const FDreamCityRoutine& Each) { return Each.Name.ToString(); })));
					}
				}
			}

			void CompileDrive(const FDctStatement& Statement)
			{
				const FString Word = WordOf(Statement);
				if (Word == TEXT("Right") || Word == TEXT("Left"))
				{
					City->bKeepRight = Word == TEXT("Right");
					return;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Drive is Right or Left: the side traffic keeps to"));
			}

			void CompileBoundary(const FDctStatement& Statement)
			{
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Boundary, Shape))
				{
					return;
				}
				const FDreamCityDctSpline& Spline = Shape.Splines[0];
				FDreamCityRoad& Road = City->Roads.AddDefaulted_GetRef();
				Road.Source = Shape.bInline ? InlineGuid(TEXT("Boundary")) : Spline.Guid;
				Road.Points = Spline.Points;
				Road.bClosed = true;
				Road.Kind = EDreamCityRoadKind::Boundary;
				City->DrawnAt.Add(Road.Source, PositionOf(Statement.Pos));
				City->DrawnNames.Add(Road.Source, Shape.bInline || Spline.Source.IsEmpty() ? FString(TEXT("Boundary")) : FString::Printf(TEXT("Boundary (%s)"), *Spline.Source));
			}

			/**
			 * field Name = amount(Default = d); -- an amount, 0 to 1, d where nothing gives it another (0 without) -- or
			 * field Name = kinds(A = 0, B = 1, Default = A); -- kinds, each named and numbered 0 to 255, the default the one it
			 * names (the lowest numbered without).
			 */
			void CompileField(const FDctStatement& Statement)
			{
				const FAstCall* Call = CallOf(Statement);
				if (!Call || (Call->Name != TEXT("amount") && Call->Name != TEXT("kinds")))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("field %s is amount(Default = 0) or kinds(A = 0, B = 1, Default = A)"), *Statement.Name));
					return;
				}
				FDreamCityFieldDefinition Field;
				Field.Name = FName(Statement.Name);
				Field.Position = PositionOf(Statement.NamePos);
				Field.bKinds = Call->Name == TEXT("kinds");
				const FAstArg* Default = nullptr;
				TSet<int64> Numbers;
				for (const FAstArg& Arg : Call->Args)
				{
					if (Arg.Name == TEXT("Default"))
					{
						Default = &Arg;
						continue;
					}
					if (!Field.bKinds)
					{
						Error(Codes::UnknownArgument, Arg.Pos, TEXT("amount() takes a Default, from 0 to 1, and nothing else"));
						continue;
					}
					if (Arg.Name.IsEmpty())
					{
						Error(Codes::MissingArgument, Arg.Pos, TEXT("a kind is named and numbered, as in Gravel = 2"));
						continue;
					}
					if (Field.Kinds.Contains(FName(Arg.Name)))
					{
						Error(Codes::DuplicateArgument, Arg.Pos, FString::Printf(TEXT("field %s names the kind %s twice"), *Statement.Name, *Arg.Name));
						continue;
					}
					int64 Number = 0;
					if (!ReadWhole(ArgExpr(Arg, *Arg.Name), *Arg.Name, 0, Number, 255))
					{
						continue;
					}
					if (Numbers.Contains(Number))
					{
						Error(Codes::DuplicateArgument, Arg.Pos, FString::Printf(TEXT("field %s numbers two kinds %lld: a kind's number is what is painted, so each is its own"), *Statement.Name, Number));
						continue;
					}
					Numbers.Add(Number);
					Field.Kinds.Add(FName(Arg.Name), static_cast<int32>(Number));
				}
				if (Field.bKinds)
				{
					if (Field.Kinds.IsEmpty())
					{
						Error(Codes::MissingArgument, Call->Pos, FString::Printf(TEXT("field %s names its kinds, as in kinds(None = 0, Gravel = 1)"), *Statement.Name));
						return;
					}
					int32 Lowest = TNumericLimits<int32>::Max();
					for (const TPair<FName, int32>& Kind : Field.Kinds)
					{
						Lowest = FMath::Min(Lowest, Kind.Value);
					}
					Field.Default = Lowest;
					if (Default)
					{
						const FString Word = Default->Expr != INDEX_NONE && ExprAt(Default->Expr).Kind == EAstExpr::Name ? ExprAt(Default->Expr).Text : FString();
						if (const int32* Number = Field.Kinds.Find(FName(Word)))
						{
							Field.Default = *Number;
						}
						else
						{
							Error(Codes::WrongArgument, Default->Pos, FString::Printf(TEXT("field %s's Default is one of its kinds"), *Statement.Name));
						}
					}
				}
				else if (Default)
				{
					double Value = 0;
					if (ReadFixedArg(Default, EDim::Scalar, TEXT("Default"), Value))
					{
						if (Value < 0.0 || Value > 1.0)
						{
							Error(Codes::WrongArgument, Default->Pos, FString::Printf(TEXT("field %s is an amount, from 0 to 1"), *Statement.Name));
						}
						else
						{
							Field.Default = Value;
						}
					}
				}
				// The paint a hand lays over it: a layer of its name holding amounts for an amount, kinds for kinds.
				const int32 Painted = City->Paint.FindLayer(Field.Name);
				const EDreamCityPaintKind Wanted = Field.bKinds ? EDreamCityPaintKind::Kind : EDreamCityPaintKind::Amount;
				if (Painted != INDEX_NONE && City->Paint.Layers[Painted].Kind != Wanted)
				{
					Warning(Codes::PaintNotFound, Statement.NamePos, FString::Printf(TEXT("the paint's layer %s holds %s, so field %s does not read it: make it a layer of %s"),
						*Statement.Name, City->Paint.Layers[Painted].Kind == EDreamCityPaintKind::Weight ? TEXT("weights") : Field.bKinds ? TEXT("amounts") : TEXT("kinds"),
						*Statement.Name, Field.bKinds ? TEXT("kinds") : TEXT("amounts")));
				}
				City->Fields.Add(MoveTemp(Field));
			}

			/** What a class or a district gives one of the city's fields: one of its kinds by name, or an amount from 0 to 1. */
			void CompileFieldValue(const FDctStatement& Statement, TMap<FName, double>& Out)
			{
				const FName Name(Statement.Name);
				const FDreamCityFieldDefinition* Field = City->Fields.FindByPredicate([Name](const FDreamCityFieldDefinition& Each) { return Each.Name == Name; });
				if (!Field)
				{
					// Its declaration was in error, and said so.
					return;
				}
				if (Field->bKinds)
				{
					if (const int32* Number = Field->Kinds.Find(FName(WordOf(Statement))))
					{
						Out.Add(Name, *Number);
						return;
					}
					TArray<FString> Kinds;
					for (const TPair<FName, int32>& Kind : Field->Kinds)
					{
						Kinds.Add(Kind.Key.ToString());
					}
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("field %s is one of its kinds: %s"), *Statement.Name, *FString::Join(Kinds, TEXT(", "))));
					return;
				}
				double Value = 0;
				if (ReadFixed(ExprOf(Statement, TEXT("an amount")), EDim::Scalar, *Statement.Name, Value))
				{
					if (Value < 0.0 || Value > 1.0)
					{
						Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("field %s is an amount, from 0 to 1"), *Statement.Name));
					}
					else
					{
						Out.Add(Name, Value);
					}
				}
			}

			/**
			 * rule Name { ... }: a rule of play (City.md, Rules of play), one thing it does where it says -- Open = true, its lots in
			 * an Area growing nothing; Lower = <length>, no piece of the dressing in an Area standing higher; Cover = "<tag>", a
			 * piece so tagged in every stretch Every long of each side of the road drawn as Along, the road's kit's slot Lay laid
			 * where a stretch has none.
			 */
			void CompileRule(const FDctStatement& Block)
			{
				FDreamCityPlayRule Rule;
				Rule.Name = FName(Block.Name);
				Rule.Position = PositionOf(Block.Pos);
				if (Block.Name.IsEmpty())
				{
					Error(Codes::MissingArgument, Block.Pos, TEXT("a rule of play has a name, as in rule Clear { ... }"));
				}
				int32 Does = 0;
				bool bArea = false;
				FString Along;
				TSet<FString> Given;
				const auto Words = [this](const FDctStatement& Statement, TArray<FName>& Out)
				{
					const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
					const TArray<int32> Parts = !Value ? TArray<int32>() : Value->Kind == EAstExpr::Tuple ? Value->Children : TArray<int32>{ Statement.Value };
					for (const int32 Part : Parts)
					{
						const FAstExpr& Each = ExprAt(Part);
						if ((Each.Kind != EAstExpr::String && Each.Kind != EAstExpr::Name) || Each.Text.IsEmpty())
						{
							Error(Codes::WrongArgument, Each.Pos, FString::Printf(TEXT("%s is a word or a list of them, as in (\"bench\", \"bin\")"), *Statement.Name));
							return false;
						}
						Out.Add(FName(Each.Text));
					}
					return !Parts.IsEmpty();
				};
				const auto Length = [this](const FDctStatement& Statement, const double Low, double& Out)
				{
					const int32 Value = ExprOf(Statement, TEXT("a length"));
					return Value != INDEX_NONE && ReadAtLeast(Value, EDim::Length, *Statement.Name, Low, Out);
				};
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, TEXT("a rule of play holds what it rules, Area or Along and Of, and what it does: Open, Lower, or Cover with Every, Lay, Sides and Offset"));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Area"))
					{
						// An area the city declares, by name, or a shape of its own.
						const FString Word = WordOf(Statement);
						FShape Shape;
						if (!Word.IsEmpty())
						{
							if (const TArray<FVector2D>* Ring = City->Areas.Find(FName(Word)))
							{
								Rule.Area = *Ring;
								bArea = true;
							}
							else
							{
								Error(Codes::RuleWrong, Statement.ValuePos, FString::Printf(TEXT("rule %s rules area %s, which the city does not declare"), *Block.Name, *Word));
							}
						}
						else if (ReadShape(Statement, EShapeUse::Area, Shape))
						{
							for (const FVector& Point : Shape.Splines[0].Points)
							{
								Rule.Area.Add(FVector2D(Point));
							}
							bArea = true;
						}
					}
					else if (Name == TEXT("Along"))
					{
						Along = WordOf(Statement);
						if (Along.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Along is the name a road is drawn by in the network, as in Along = Main"));
						}
						else if (const TArray<int32>* Roads = RoadsDrawn.Find(Along))
						{
							Rule.Roads = *Roads;
						}
						else
						{
							Error(Codes::RuleWrong, Statement.ValuePos, FString::Printf(TEXT("rule %s rules road %s, which the network does not draw"), *Block.Name, *Along));
						}
					}
					else if (Name == TEXT("Of"))
					{
						Words(Statement, Rule.Of);
					}
					else if (Name == TEXT("Open"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool && ExprAt(Statement.Value).bBool)
						{
							Rule.Play = EDreamCityPlay::Open;
							++Does;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Open is true: the lots of the rule's Area grow nothing"));
						}
					}
					else if (Name == TEXT("Lower"))
					{
						if (Length(Statement, 0.0, Rule.Height))
						{
							Rule.Play = EDreamCityPlay::Lower;
							++Does;
						}
					}
					else if (Name == TEXT("Cover"))
					{
						TArray<FName> Tag;
						if (Words(Statement, Tag) && Tag.Num() == 1)
						{
							Rule.Cover = Tag[0];
							Rule.Play = EDreamCityPlay::Cover;
							++Does;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Cover is the tag a piece of cover carries, as in Cover = \"bench\""));
						}
					}
					else if (Name == TEXT("Every"))
					{
						Length(Statement, 100.0, Rule.Every);
					}
					else if (Name == TEXT("Lay"))
					{
						Rule.Lay = FName(WordOf(Statement));
						if (Rule.Lay.IsNone())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Lay is a slot of the kit the road's profile draws with, as in Lay = Bench"));
						}
					}
					else if (Name == TEXT("Sides"))
					{
						const FString Word = WordOf(Statement);
						if (Word == TEXT("Both") || Word == TEXT("Right") || Word == TEXT("Left"))
						{
							Rule.bRight = Word != TEXT("Left");
							Rule.bLeft = Word != TEXT("Right");
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Sides is Both, Right or Left: the sidewalks of the road a piece of cover is kept on"));
						}
					}
					else if (Name == TEXT("Offset"))
					{
						Length(Statement, 0.0, Rule.Offset);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a rule of play has no %s; it takes Area, Along, Of, Open, Lower, Cover, Every, Lay, Sides and Offset"), *Name));
					}
				}
				if (Does != 1)
				{
					Error(Codes::RuleWrong, Block.Pos, FString::Printf(TEXT("rule %s does one thing: Open = true, Lower = <length> or Cover = \"<tag>\""), *Block.Name));
					return;
				}
				if (Rule.Play != EDreamCityPlay::Cover && !bArea)
				{
					Error(Codes::RuleWrong, Block.Pos, FString::Printf(TEXT("rule %s rules what lies in an Area: say which, as in Area = Square"), *Block.Name));
					return;
				}
				if (Rule.Play == EDreamCityPlay::Cover && (Along.IsEmpty() || Rule.Every <= 0.0 || Rule.Lay.IsNone()))
				{
					Error(Codes::RuleWrong, Block.Pos, FString::Printf(TEXT("rule %s keeps cover along a road: it says Along, Every and Lay, as in Along = Main; Every = 15m; Lay = Bench"), *Block.Name));
					return;
				}
				City->Rules.Add(MoveTemp(Rule));
			}

			void CompileArea(const FDctStatement& Statement)
			{
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Area, Shape))
				{
					return;
				}
				TArray<FVector2D>& Ring = City->Areas.FindOrAdd(FName(Statement.Name));
				Ring.Reset();
				for (const FVector& Point : Shape.Splines[0].Points)
				{
					Ring.Add(FVector2D(Point));
				}
			}

			// -------------------------------------------------------------- shapes

			/**
			 * line(points...) and polygon(points...), circle(Radius, Center, Segments), rect(Size, Center), spline("path")
			 * and splines("path"); roads also take a Class and a Level, and a road -- not a rail line -- a Title.
			 */
			bool ReadShape(const FDctStatement& Statement, const EShapeUse Use, FShape& Out, const FAstCall* Inner = nullptr)
			{
				// A road and a rail line both take a Class and a Level.
				const bool bRail = Use == EShapeUse::Rail;
				const bool bRoad = Use == EShapeUse::Road || bRail;
				const bool bOpen = bRoad || Use == EShapeUse::Water || Use == EShapeUse::Wall;
				const FAstCall* Call = Inner ? Inner : CallOf(Statement);
				if (!Call)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, bRail
						? FString::Printf(TEXT("rail line %s is line(...), polygon(...), circle(...), rect(...) or spline(\"...\")"), *Statement.Name)
						: bRoad
						? FString::Printf(TEXT("road %s is line(...), polygon(...), circle(...), rect(...), spline(\"...\") or splines(\"...\")"), *Statement.Name)
						: FString::Printf(TEXT("%s is polygon(...), circle(...), rect(...) or spline(\"...\")"), *Statement.Name));
					return false;
				}
				const FString& Kind = Call->Name;
				const FAstArg* ClassArg = nullptr;
				const FAstArg* LevelArg = nullptr;
				const FAstArg* TitleArg = nullptr;

				if (Kind == TEXT("line") || Kind == TEXT("polygon"))
				{
					if (Kind == TEXT("line") && !bOpen)
					{
						Error(Codes::BadShape, Call->Pos, FString::Printf(TEXT("%s is closed: polygon(...), circle(...), rect(...) or a closed spline"), *Statement.Name));
						return false;
					}
					FDreamCityDctSpline Drawn;
					Drawn.bClosed = Kind == TEXT("polygon");
					for (const FAstArg& Arg : Call->Args)
					{
						if (Arg.Name.IsEmpty())
						{
							FVector Point;
							if (!ReadPoint(ArgExpr(Arg, TEXT("a point")), TEXT("a point"), Point))
							{
								return false;
							}
							Drawn.Points.Add(Point);
							continue;
						}
						const FAstArg** Slot = bRoad && Arg.Name == TEXT("Class") ? &ClassArg : bRoad && Arg.Name == TEXT("Level") ? &LevelArg
							: bRoad && Arg.Name == TEXT("Title") ? &TitleArg : nullptr;
						if (!Slot)
						{
							Error(Codes::UnknownArgument, Arg.Pos, FString::Printf(TEXT("%s() takes points%s, not %s"), *Kind, bRoad ? TEXT(", a Class, a Level and a Title") : TEXT(""), *Arg.Name));
							return false;
						}
						if (*Slot)
						{
							Error(Codes::DuplicateArgument, Arg.Pos, FString::Printf(TEXT("%s's %s is given twice"), *Kind, *Arg.Name));
							return false;
						}
						*Slot = &Arg;
					}
					const int32 Needed = Drawn.bClosed ? 3 : 2;
					if (Drawn.Points.Num() < Needed)
					{
						Error(Codes::BadShape, Call->Pos, FString::Printf(TEXT("%s() needs at least %d points"), *Kind, Needed));
						return false;
					}
					Out.Splines.Add(MoveTemp(Drawn));
					Out.bInline = true;
				}
				else if (Kind == TEXT("circle"))
				{
					TArray<const FAstArg*> Bound;
					if (!(bRoad ? Bind(*Call, { TEXT("Radius"), TEXT("Center"), TEXT("Segments"), TEXT("Class"), TEXT("Level"), TEXT("Title") }, Bound)
						: Bind(*Call, { TEXT("Radius"), TEXT("Center"), TEXT("Segments") }, Bound)))
					{
						return false;
					}
					Bound.SetNumZeroed(6);
					double Radius = 0;
					FVector Center = FVector::ZeroVector;
					int64 Segments = 64;
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call->Pos, TEXT("circle() needs a Radius"));
						return false;
					}
					if (!ReadBetween(Bound[0], EDim::Length, TEXT("Radius"), 1.0, TNumericLimits<double>::Max(), Radius)
						|| (Bound[1] && !ReadPoint(ArgExpr(*Bound[1], TEXT("Center")), TEXT("Center"), Center))
						|| (Bound[2] && !ReadWhole(ArgExpr(*Bound[2], TEXT("Segments")), TEXT("Segments"), 3, Segments)))
					{
						return false;
					}
					if (Segments > MaxCircleSegments)
					{
						Error(Codes::WrongArgument, Bound[2]->Pos, FString::Printf(TEXT("Segments is at most %lld"), MaxCircleSegments));
						return false;
					}
					FDreamCityDctSpline Drawn;
					Drawn.bClosed = true;
					for (int64 Step = 0; Step < Segments; ++Step)
					{
						const double Angle = 2.0 * UE_DOUBLE_PI * static_cast<double>(Step) / static_cast<double>(Segments);
						Drawn.Points.Add(Center + FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0.0));
					}
					Out.Splines.Add(MoveTemp(Drawn));
					Out.bInline = true;
					ClassArg = Bound[3];
					LevelArg = Bound[4];
					TitleArg = Bound[5];
				}
				else if (Kind == TEXT("rect"))
				{
					TArray<const FAstArg*> Bound;
					if (!(bRoad ? Bind(*Call, { TEXT("Size"), TEXT("Center"), TEXT("Class"), TEXT("Level"), TEXT("Title") }, Bound)
						: Bind(*Call, { TEXT("Size"), TEXT("Center") }, Bound)))
					{
						return false;
					}
					Bound.SetNumZeroed(5);
					FVector2D Size = FVector2D::ZeroVector;
					FVector Center = FVector::ZeroVector;
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call->Pos, TEXT("rect() needs a Size, as in rect(Size = (400m, 300m))"));
						return false;
					}
					if (!ReadPair(Bound[0], EDim::Length, TEXT("Size"), Size) || (Bound[1] && !ReadPoint(ArgExpr(*Bound[1], TEXT("Center")), TEXT("Center"), Center)))
					{
						return false;
					}
					if (Size.X <= 0 || Size.Y <= 0)
					{
						Error(Codes::BadShape, Bound[0]->Pos, TEXT("a rectangle's sides are longer than nothing"));
						return false;
					}
					const FVector Half(Size.X * 0.5, Size.Y * 0.5, 0.0);
					FDreamCityDctSpline Drawn;
					Drawn.bClosed = true;
					Drawn.Points = { Center + FVector(-Half.X, -Half.Y, 0), Center + FVector(Half.X, -Half.Y, 0), Center + FVector(Half.X, Half.Y, 0), Center + FVector(-Half.X, Half.Y, 0) };
					Out.Splines.Add(MoveTemp(Drawn));
					Out.bInline = true;
					ClassArg = Bound[2];
					LevelArg = Bound[3];
					TitleArg = Bound[4];
				}
				else if (Kind == TEXT("spline") || Kind == TEXT("splines"))
				{
					TArray<const FAstArg*> Bound;
					if (!(bRoad ? Bind(*Call, { TEXT("Path"), TEXT("Class"), TEXT("Level"), TEXT("Title") }, Bound) : Bind(*Call, { TEXT("Path") }, Bound)))
					{
						return false;
					}
					Bound.SetNumZeroed(4);
					FString Path;
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call->Pos, FString::Printf(TEXT("%s() needs a path, as in %s(\"/Game/City/Arterials\")"), *Kind, *Kind));
						return false;
					}
					if (!ReadString(Bound[0], TEXT("the path"), Path))
					{
						return false;
					}
					if (Kind == TEXT("splines") && (!bRoad || bRail))
					{
						Error(Codes::WrongArgument, Call->Pos, FString::Printf(TEXT("splines() reads several splines; %s is one, spline(\"...\")"), *Statement.Name));
						return false;
					}
					TArray<FDreamCityDctSpline> Read;
					if (!Splines)
					{
						Error(Codes::SplineNotFound, Bound[0]->Pos, FString::Printf(TEXT("there is nothing to read %s from: compile with a spline source, or draw the shape in the text"), *Path));
						return false;
					}
					if (!Splines->Read(Path, Read) || Read.IsEmpty())
					{
						Error(Codes::SplineNotFound, Bound[0]->Pos, FString::Printf(TEXT("no spline at %s"), *Path));
						return false;
					}
					if (Kind == TEXT("spline") && Read.Num() != 1)
					{
						Error(Codes::WrongArgument, Call->Pos, FString::Printf(TEXT("spline() reads one spline, and %s holds %d; read them with splines()"), *Path, Read.Num()));
						return false;
					}
					for (const FDreamCityDctSpline& Spline : Read)
					{
						if (Spline.Points.Num() < (Spline.bClosed ? 3 : 2) || (!bOpen && !Spline.bClosed))
						{
							Error(Codes::BadShape, Bound[0]->Pos, !bOpen && !Spline.bClosed
								? FString::Printf(TEXT("the spline at %s is open, and %s is closed"), *Path, *Statement.Name)
								: FString::Printf(TEXT("a spline at %s has too few points"), *Path));
							return false;
						}
					}
					for (const FDreamCityDctSpline& Spline : Read)
					{
						const TPair<FString, FString>* Other = SourceOfId.Find(Spline.Guid);
						if (Other && Other->Key != Spline.Actor)
						{
							Error(Codes::SplineIdShared, Bound[0]->Pos, FString::Printf(TEXT("%s and %s share one identity, %s: give one of them a new one (Issue New Identity on the spline, or its context menu)"),
								*Other->Value, *Spline.Source, *Spline.Guid.ToString()));
							return false;
						}
						SourceOfId.Add(Spline.Guid, { Spline.Actor, Spline.Source });
					}
					Out.Splines = MoveTemp(Read);
					ClassArg = Bound[1];
					LevelArg = Bound[2];
					TitleArg = Bound[3];
				}
				else
				{
					Error(Codes::UnknownName, Call->Pos, FString::Printf(TEXT("unknown shape %s(): shapes are line, polygon, circle, rect, spline and splines"), *Kind));
					return false;
				}

				if (!bRoad)
				{
					return true;
				}
				if (!ClassArg)
				{
					Error(Codes::MissingArgument, Call->Pos, FString::Printf(TEXT("%s %s needs a Class"), bRail ? TEXT("rail line") : TEXT("road"), *Statement.Name));
					return false;
				}
				int64 Level = 0;
				if (!ReadClass(ClassArg, Out.Class, bRail) || (LevelArg && !ReadWhole(ArgExpr(*LevelArg, TEXT("Level")), TEXT("Level"), -16, Level, TNumericLimits<int32>::Max())))
				{
					return false;
				}
				Out.Level = static_cast<int32>(Level);
				if (TitleArg)
				{
					if (bRail)
					{
						Error(Codes::UnknownArgument, TitleArg->Pos, FString::Printf(TEXT("rail line %s takes no Title: a road's is written on its name plates"), *Statement.Name));
						return false;
					}
					if (!ReadString(TitleArg, TEXT("the Title"), Out.Title))
					{
						return false;
					}
				}
				return true;
			}

			// -------------------------------------------------------------- the network

			void CompileNetwork(const FDctStatement& Block)
			{
				if (!Block.Name.IsEmpty() || Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, TEXT("network takes no name: it is the city's one network"));
				}
				// Classes first: every road takes its widths from its class.
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("class"))
					{
						CompileClass(Statement);
					}
				}
				bool bPipeline = false;
				bool bTransit = false;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Property)
					{
						CompileRoad(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("pipeline"))
					{
						if (bPipeline)
						{
							Error(Codes::DuplicateName, Statement.Pos, TEXT("a network has one pipeline"));
							continue;
						}
						bPipeline = true;
						CompilePipeline(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("transit"))
					{
						if (bTransit)
						{
							Error(Codes::DuplicateName, Statement.Pos, TEXT("a network has one transit"));
							continue;
						}
						bTransit = true;
						CompileTransit(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("interchange"))
					{
						Interchanges.Add(Child);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("underground"))
					{
						Undergrounds.Add(Child);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("walkway"))
					{
						Walkways.Add(Child);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("junction"))
					{
						CompileJunction(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("roundabout"))
					{
						CompileRoundabout(Statement);
					}
					else if (!(Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("class")))
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a network holds roads, classes, interchanges, undergrounds, walkways, junctions, roundabouts, a pipeline and a transit, not %s"), *Describe(Statement)));
					}
				}
			}

			/** A control's word: Signals, Stop, Yield, None or Auto; false, said, for any other. */
			bool ReadControl(const FDctStatement& Statement, EDreamCityControl& OutControl)
			{
				const FString Word = WordOf(Statement);
				const TPair<const TCHAR*, EDreamCityControl> Words[] = {
					{ TEXT("Auto"), EDreamCityControl::Auto }, { TEXT("Signals"), EDreamCityControl::Signals }, { TEXT("Stop"), EDreamCityControl::Stop },
					{ TEXT("Yield"), EDreamCityControl::Yield }, { TEXT("None"), EDreamCityControl::None },
				};
				for (const TPair<const TCHAR*, EDreamCityControl>& Each : Words)
				{
					if (Word == Each.Key)
					{
						OutControl = Each.Value;
						return true;
					}
				}
				Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Control is Signals, Stop, Yield, None or Auto"));
				return false;
			}

			/** junction Name { At = (x, y); Control = Stop; }: the junction nearest At run as Control says, over its roads' classes. */
			void CompileJunction(const FDctStatement& Block)
			{
				FDreamCityJunctionControl Junction;
				Junction.Name = FName(Block.Name);
				Junction.Position = PositionOf(Block.Name.IsEmpty() ? Block.Pos : Block.NamePos);
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a junction holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					if (Statement.Name == TEXT("At"))
					{
						FVector Point = FVector::ZeroVector;
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("At"), Point))
						{
							Junction.At = FVector2D(Point);
						}
					}
					else if (Statement.Name == TEXT("Control"))
					{
						ReadControl(Statement, Junction.Control);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a junction has no %s; it takes At and Control"), *Statement.Name));
					}
				}
				if (!Given.Contains(TEXT("At")) || !Given.Contains(TEXT("Control")))
				{
					Error(Codes::MissingArgument, Block.Name.IsEmpty() ? Block.Pos : Block.NamePos, FString::Printf(TEXT("junction %s says where it is, At = (x, y), and how it is run, Control = Stop"), *Block.Name));
					return;
				}
				City->JunctionControls.Add(Junction);
			}

			/** roundabout Name { At = (x, y); Radius = 18m; Class = Avenue; Island = RoundaboutIsland; }: a ring round an island in
			 *  place of the junction nearest At (DreamCityRoundabouts.h). */
			void CompileRoundabout(const FDctStatement& Block)
			{
				FDreamCityRoundaboutDefinition Roundabout;
				Roundabout.Name = FName(Block.Name);
				const FSourcePos& At = Block.Name.IsEmpty() ? Block.Pos : Block.NamePos;
				Roundabout.Position = PositionOf(At);
				if (Block.Name.IsEmpty())
				{
					Error(Codes::MissingArgument, At, TEXT("a roundabout has a name: roundabout Circus { At = (x, y); }"));
					return;
				}
				if (City->Roundabouts.ContainsByPredicate([&Roundabout](const FDreamCityRoundaboutDefinition& Other) { return Other.Name == Roundabout.Name; }))
				{
					Error(Codes::DuplicateName, At, FString::Printf(TEXT("there is a roundabout %s already"), *Block.Name));
					return;
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a roundabout holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					if (Statement.Name == TEXT("At"))
					{
						FVector Point = FVector::ZeroVector;
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("At"), Point))
						{
							Roundabout.At = FVector2D(Point);
						}
					}
					else if (Statement.Name == TEXT("Radius"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Radius"), DreamCity::RoundaboutLeast, Roundabout.Radius);
					}
					else if (Statement.Name == TEXT("Class"))
					{
						const FString Word = WordOf(Statement);
						const FDreamCityRoadClass* Class = City->Classes.FindByPredicate([&Word](const FDreamCityRoadClass& Each) { return Each.Name == FName(Word); });
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Class is a name, as in Class = Avenue"));
						}
						else if (!Class)
						{
							Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("roundabout %s: the network declares no class %s"), *Block.Name, *Word));
						}
						else if (Class->Street.bFoot || Class->Street.bControlled)
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("roundabout %s: its ring is a street traffic drives round, not a %s"), *Block.Name,
								Class->Street.bFoot ? TEXT("way on foot") : TEXT("freeway")));
						}
						else
						{
							Roundabout.Class = Class->Name;
						}
					}
					else if (Statement.Name == TEXT("Island"))
					{
						CompileGrammar(Statement, Roundabout.Island);
						Roundabout.IslandPosition = PositionOf(Statement.Pos);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a roundabout has no %s; it takes At, Radius, Class and Island"), *Statement.Name));
					}
				}
				if (!Given.Contains(TEXT("At")))
				{
					Error(Codes::MissingArgument, At, FString::Printf(TEXT("roundabout %s says where it is, At = (x, y): at a junction of roads on the ground"), *Block.Name));
					return;
				}
				City->Roundabouts.Add(Roundabout);
			}

			// -------------------------------------------------------------- the transit

			/** transit { class Metro { ... } Ring = circle(..., Class = Metro, Level = 1); station Clock { Line = Ring; At = 25%; } } */
			void CompileTransit(const FDctStatement& Block)
			{
				if (!Block.Name.IsEmpty() || Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, TEXT("transit takes no name: it is the network's one transit"));
				}
				// Classes first: every line takes its tracks from its class.
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("class"))
					{
						CompileRailClass(Statement);
					}
				}
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Property)
					{
						CompileRail(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("station"))
					{
						CompileStation(Statement);
					}
					else if (Statement.Kind == EDctStatement::Block && (Statement.Keyword == TEXT("bus") || Statement.Keyword == TEXT("tram")))
					{
						CompileLine(Statement, Statement.Keyword == TEXT("tram"));
					}
					else if (!(Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("class")))
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a transit holds rail classes, lines, stations, and bus and tram lines, not %s"), *Describe(Statement)));
					}
				}
			}

			/** bus Name { Title = "01"; Vehicles = 3; Stop = BusStop; stop Market = (480m, 40m); ... }, or tram Name { ... }. */
			void CompileLine(const FDctStatement& Block, const bool bTram)
			{
				FDreamCityLineDefinition Line;
				Line.Name = FName(Block.Name);
				Line.bTram = bTram;
				Line.Position = PositionOf(Block.Name.IsEmpty() ? Block.Pos : Block.NamePos);
				const TCHAR* const What = bTram ? TEXT("tram line") : TEXT("bus line");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("%s %s takes its values and stops in braces"), What, *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Declaration && Statement.Keyword == TEXT("stop"))
					{
						FDreamCityLineStopDefinition& Stop = Line.Stops.AddDefaulted_GetRef();
						Stop.Name = FName(Statement.Name);
						Stop.Position = PositionOf(Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos);
						FVector Point = FVector::ZeroVector;
						if (Statement.Name.IsEmpty())
						{
							Error(Codes::MissingArgument, Statement.Pos, TEXT("a stop needs a name, as in stop Market = (480m, 40m);"));
							Line.Stops.Pop();
						}
						else if (ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("a stop"), Point))
						{
							Stop.At = FVector2D(Point);
						}
						else
						{
							Line.Stops.Pop();
						}
						continue;
					}
					// stop Market { At = (480m, 40m); Title = "市场"; }: a stop with what its timetables call it.
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("stop"))
					{
						FDreamCityLineStopDefinition Stop;
						Stop.Name = FName(Statement.Name);
						Stop.Position = PositionOf(Statement.Name.IsEmpty() ? Statement.Pos : Statement.NamePos);
						bool bGood = true;
						bool bAt = false;
						if (Statement.Name.IsEmpty() || Statement.Call != INDEX_NONE)
						{
							Error(Codes::MissingArgument, Statement.Pos, TEXT("a stop needs a name and its values in braces, as in stop Market { At = (480m, 40m); Title = \"Market\"; }"));
							bGood = false;
						}
						TSet<FString> StopGiven;
						for (const int32 Inner : Statement.Children)
						{
							const FDctStatement& Property = StatementAt(Inner);
							if (Property.Kind != EDctStatement::Property)
							{
								Error(Codes::UnknownArgument, Property.Pos, FString::Printf(TEXT("a stop holds At and Title, not %s"), *Describe(Property)));
								bGood = false;
								continue;
							}
							if (!Once(StopGiven, Property))
							{
								continue;
							}
							if (Property.Name == TEXT("At"))
							{
								FVector Point = FVector::ZeroVector;
								bAt = ReadPoint(ExprOf(Property, TEXT("a point")), TEXT("a stop"), Point);
								Stop.At = FVector2D(Point);
								bGood &= bAt;
							}
							else if (Property.Name == TEXT("Title"))
							{
								if (!Property.bSet && Tree.Exprs.IsValidIndex(Property.Value) && ExprAt(Property.Value).Kind == EAstExpr::String && !ExprAt(Property.Value).Text.IsEmpty())
								{
									Stop.Title = ExprAt(Property.Value).Text;
								}
								else
								{
									Error(Codes::WrongArgument, Property.ValuePos, TEXT("a stop's Title is what its line's timetables call it, as in Title = \"Market\";"));
								}
							}
							else
							{
								Error(Codes::UnknownArgument, Property.NamePos, FString::Printf(TEXT("a stop has no %s; it takes At and Title"), *Property.Name));
							}
						}
						if (bGood && !bAt)
						{
							Error(Codes::MissingArgument, Statement.NamePos, FString::Printf(TEXT("stop %s needs At, where it is, as in At = (480m, 40m);"), *Statement.Name));
						}
						else if (bGood)
						{
							Line.Stops.Add(MoveTemp(Stop));
						}
						continue;
					}
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a %s holds Title, Vehicles, Stop and StopBox, and its stops, as in stop Market = (480m, 40m); not %s"), What, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Title"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::String && !ExprAt(Statement.Value).Text.IsEmpty())
						{
							Line.Title = ExprAt(Statement.Value).Text;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Title is what a line's stops and vehicles show, as in Title = \"01\";"));
						}
					}
					else if (Name == TEXT("Vehicles"))
					{
						int64 Count = 0;
						if (ReadWhole(ExprOf(Statement, TEXT("a count")), TEXT("Vehicles"), 1, Count, 100))
						{
							Line.Vehicles = static_cast<int32>(Count);
						}
					}
					else if (Name == TEXT("Stop"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Stop is the name of the street profile each stop is dressed with, as in Stop = BusStop"));
						}
						else
						{
							Line.Stop = FName(Word);
							Line.StopPosition = PositionOf(Statement.ValuePos);
						}
					}
					else if (Name == TEXT("StopBox"))
					{
						// A box painted on the lane where its vehicles stand at each stop: this long, 5 m at the least.
						double Length = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("StopBox"), 500.0, Length))
						{
							Line.StopBox = Length;
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a %s has no %s; it takes Title, Vehicles, Stop and StopBox, and its stops"), What, *Name));
					}
				}
				if (Line.Stops.Num() < 2)
				{
					Error(Codes::MissingArgument, Block.Name.IsEmpty() ? Block.Pos : Block.NamePos, FString::Printf(TEXT("%s %s runs between two stops or more, as in stop Market = (480m, 40m);"), What, *Block.Name));
					return;
				}
				City->Routes.Add(MoveTemp(Line));
			}

			void CompileRailClass(const FDctStatement& Block)
			{
				FDreamCityRailClass Class;
				Class.Name = FName(Block.Name);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("class %s takes its values in braces, as in class %s { Tracks = 2; }"), *Block.Name, *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a rail class holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					const int32 Value = Name == TEXT("Through") || Name == TEXT("Stairs") || Name == TEXT("Escalator") || Name == TEXT("Hall") || Name == TEXT("Lift") ? INDEX_NONE : ExprOf(Statement, TEXT("a value"));
					double Number = 0;
					if (Name == TEXT("Tracks"))
					{
						int64 Tracks = 0;
						if (ReadWhole(Value, TEXT("Tracks"), 1, Tracks, 2))
						{
							Class.Tracks = static_cast<int32>(Tracks);
						}
					}
					else if (Name == TEXT("Spacing") || Name == TEXT("Gauge") || Name == TEXT("Width") || Name == TEXT("Platform") || Name == TEXT("PlatformWidth"))
					{
						if (ReadAtLeast(Value, EDim::Length, *Name, 1.0, Number))
						{
							double& Field = Name == TEXT("Spacing") ? Class.Spacing : Name == TEXT("Gauge") ? Class.Gauge : Name == TEXT("Width") ? Class.Width
								: Name == TEXT("Platform") ? Class.Platform : Class.PlatformWidth;
							Field = Number;
						}
					}
					else if (Name == TEXT("Piers"))
					{
						if (ReadAtLeast(Value, EDim::Length, TEXT("Piers"), 0.0, Number))
						{
							if (Number > 0 && Number < 500.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Piers is how far apart a raised line's piers stand, 5m or more, or 0 for none"));
							}
							else
							{
								Class.PierSpacing = Number;
							}
						}
					}
					else if (Name == TEXT("Speed"))
					{
						// km/h.
						if (ReadAtLeast(Value, EDim::Scalar, TEXT("Speed"), 1.0, Number))
						{
							Class.Speed = Number / 3.6 * 100.0;
						}
					}
					else if (Name == TEXT("Lift"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.bLift = ExprAt(Statement.Value).bBool;
							RailLiftAt.Add(Class.Name, Statement.ValuePos);
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Lift is true, a lift beside each of its stations' stairs, or false"));
						}
					}
					else if (Name == TEXT("Through"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.bThrough = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Through is true, a raised line that passes through the buildings along it, or false"));
						}
					}
					else if (Name == TEXT("Stairs"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Stairs is the class of a way on foot the network declares, as in Stairs = StationStair"));
						}
						else
						{
							Class.Stairs = FName(Word);
							RailStairsAt.Add(Class.Name, Statement.ValuePos);
						}
					}
					else if (Name == TEXT("Escalator"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Escalator is the class of a way on foot that moves the network declares, as in Escalator = StationEscalator"));
						}
						else
						{
							Class.Escalator = FName(Word);
							RailEscalatorAt.Add(Class.Name, Statement.ValuePos);
						}
					}
					else if (Name == TEXT("Hall"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Hall is the grammar of a raised station's hall, as in Hall = StationHall"));
						}
						else
						{
							Class.Hall = FName(Word);
							Class.HallPosition = PositionOf(Statement.ValuePos);
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a rail class has no %s; it takes Tracks, Spacing, Gauge, Width, Piers, Platform, PlatformWidth, Speed, Through, Stairs, Escalator, Hall and Lift"), *Name));
					}
				}
				// The deck holds its tracks: their spacing, and a rail's width either side.
				const double Needed = (Class.Tracks - 1) * Class.Spacing + Class.Gauge + 100.0;
				if (Class.Width < Needed)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("class %s's deck, %.0f cm wide, is narrower than its %d tracks: %.0f cm at least"),
						*Block.Name, Class.Width, Class.Tracks, Needed));
				}
				if (Class.Tracks == 2 && Class.Spacing < Class.Gauge + 100.0)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("class %s's tracks are %.0f cm apart, closer than their gauge and a rail's width either side"), *Block.Name, Class.Spacing));
				}
				City->RailClasses.Add(MoveTemp(Class));
			}

			void CompileRail(const FDctStatement& Statement)
			{
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Rail, Shape))
				{
					return;
				}
				const FDreamCityDctSpline& Spline = Shape.Splines[0];
				FDreamCityRailLine& Line = City->Rails.AddDefaulted_GetRef();
				Line.Name = FName(Statement.Name);
				Line.Class = Shape.Class;
				Line.Source = Shape.bInline ? InlineGuid(Statement.Name) : Spline.Guid;
				Line.Points = Spline.Points;
				Line.bClosed = Spline.bClosed;
				// A line drawn back to where it began is a loop.
				if (!Line.bClosed && Line.Points.Num() > 2 && FVector::Dist2D(Line.Points[0], Line.Points.Last()) < 1.0)
				{
					Line.Points.Pop();
					Line.bClosed = true;
				}
				Line.Layer = Shape.Level;
				Line.Position = PositionOf(Statement.Pos);
				RoadLines.FindOrAdd(Statement.Name).Add(LineOf(Line.Points, Line.bClosed));
			}

			void CompileStation(const FDctStatement& Block)
			{
				FDreamCityStationDefinition Station;
				Station.Name = FName(Block.Name);
				Station.Position = PositionOf(Block.Pos);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("station %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a station holds Line, At, Near and Title, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Line"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Line is the name of a rail line the transit draws, as in Line = Ring"));
						}
						else if (!RailNames.Contains(Word))
						{
							Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("no rail line %s; the transit draws %s"), *Word, *KnownNames(RailNames)));
						}
						else
						{
							Station.Line = FName(Word);
						}
					}
					else if (Name == TEXT("At"))
					{
						// A share of the line, 25%, or a distance along it, 1.2km.
						const int32 Value = ExprOf(Statement, TEXT("a share or a length"));
						if (Value == INDEX_NONE)
						{
							continue;
						}
						const FAstExpr& Expr = ExprAt(Value);
						double Number = 0;
						if (Expr.Kind == EAstExpr::Number && Expr.Unit == EUnit::Percent)
						{
							if (ReadFixed(Value, EDim::Scalar, TEXT("At"), Number))
							{
								if (Number < 0.0 || Number > 1.0)
								{
									Error(Codes::WrongArgument, Statement.ValuePos, TEXT("At is a share of the line, from 0% to 100%, or a distance along it"));
								}
								else
								{
									Station.Share = Number;
								}
							}
						}
						else if (ReadAtLeast(Value, EDim::Length, TEXT("At"), 0.0, Number))
						{
							Station.Along = Number;
						}
					}
					else if (Name == TEXT("Near"))
					{
						FVector Point;
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("Near"), Point))
						{
							Station.bNear = true;
							Station.Near = FVector2D(Point);
						}
					}
					else if (Name == TEXT("Title"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::String && !ExprAt(Statement.Value).Text.IsEmpty())
						{
							Station.Title = ExprAt(Statement.Value).Text;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a station's Title is what it is called, as in Title = \"East Gate\";"));
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a station has no %s; it takes Line, At, Near and Title"), *Name));
					}
				}
				if (!Given.Contains(TEXT("Line")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("station %s needs a Line, the rail line it stands on"), *Block.Name));
				}
				if (Given.Contains(TEXT("At")) == Given.Contains(TEXT("Near")))
				{
					Error(Given.Contains(TEXT("At")) ? Codes::WrongArgument : Codes::MissingArgument, Block.Pos,
						FString::Printf(TEXT("station %s stands At a share of its line or a distance along it, or Near a point: one of the two"), *Block.Name));
				}
				City->Stations.Add(MoveTemp(Station));
			}

			void CompileRoad(const FDctStatement& Statement)
			{
				if (Statement.Name == TEXT("Boundary"))
				{
					Error(Codes::DuplicateName, Statement.NamePos, TEXT("Boundary is the city's own; name the road something else"));
					return;
				}
				if (const FAstCall* Call = CallOf(Statement); Call && Call->Name == TEXT("water"))
				{
					CompileWater(Statement, *Call);
					return;
				}
				if (const FAstCall* Call = CallOf(Statement); Call && Call->Name == TEXT("wall"))
				{
					CompileWall(Statement, *Call);
					return;
				}
				if (const FAstCall* Call = CallOf(Statement); Call && Call->Name == TEXT("streets"))
				{
					CompileStreets(Statement, *Call);
					return;
				}
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Road, Shape))
				{
					return;
				}
				const auto ClassNamed = [this](const FName Name) { return City->Classes.FindByPredicate([Name](const FDreamCityRoadClass& Candidate) { return Candidate.Name == Name; }); };
				TArray<TArray<FVector2D>>& Lines = RoadLines.FindOrAdd(Statement.Name);
				for (const FDreamCityDctSpline& Spline : Shape.Splines)
				{
					Lines.Add(LineOf(Spline.Points, Spline.bClosed));
					FirstRoads.FindOrAdd(Statement.Name, City->Roads.Num());
					RoadsDrawn.FindOrAdd(Statement.Name).Add(City->Roads.Num());
					FDreamCityRoad& Road = City->Roads.AddDefaulted_GetRef();
					Road.Source = Shape.bInline ? InlineGuid(Statement.Name) : Spline.Guid;
					Road.Points = Spline.Points;
					Road.bClosed = Spline.bClosed;
					Road.Class = Shape.Class;
					Road.Layer = Shape.Level;
					Road.Title = Shape.Title;

					// What the spline says of itself, over the statement and the class.
					const FDreamCityRoadOverrides& Own = Spline.Road;
					if (Own.bClass)
					{
						if (ClassNamed(Own.Class))
						{
							Road.Class = Own.Class;
						}
						else
						{
							Error(Codes::UnknownName, Statement.Pos, FString::Printf(TEXT("the spline %s names the class %s, which the city does not declare"),
								*(Spline.Source.IsEmpty() ? Statement.Name : Spline.Source), *Own.Class.ToString()));
						}
					}
					const FDreamCityRoadClass* Class = ClassNamed(Road.Class);
					Road.Width = Own.bWidth ? Own.Width : Class ? Class->Width : FDreamCityRoadClass().Width;
					Road.Sidewalk = Own.bSidewalk ? Own.Sidewalk : Class ? Class->Sidewalk : FDreamCityRoadClass().Sidewalk;
					Road.bOwnWidth = Own.bWidth;
					Road.bOwnSidewalk = Own.bSidewalk;
					Road.ForwardLanes = Own.bLanes ? FMath::Max(Own.ForwardLanes, 0) : -1;
					Road.BackwardLanes = Own.bLanes ? FMath::Max(Own.BackwardLanes, 0) : -1;
					Road.Median = Own.bMedian ? FMath::Max(Own.Median, 0.0) : -1.0;
					Road.Layer = Own.bLevel ? Own.Level : Road.Layer;
					City->DrawnAt.Add(Road.Source, PositionOf(Statement.Pos));
					City->DrawnNames.Add(Road.Source, Shape.bInline || Spline.Source.IsEmpty() ? Statement.Name : FString::Printf(TEXT("%s (%s)"), *Statement.Name, *Spline.Source));
				}
			}

			/**
			 * Name = streets("path", Class = Lane, Infill = false): every spline at the path, or in that folder or below, a small
			 * road drawn by hand (FDreamCityDefinition::DrawnStreets), of the class its spline gives or else Class, and as wide as
			 * its class: a width the spline gives is not read, with a warning. Laid with the fill of the blocks it lies in, or with
			 * their Infill where Infill is true. A spline drawn from a road a fill laid keeps that road's identity, its fill and
			 * how its ends met its block (DreamCity::Kept::DrawnFrom); one drawn new is H(Edge, H(Source, guid), "street"), its ends
			 * meeting its block's edge where they come near it. A folder with nothing in it is no error: its streets are still to
			 * be drawn.
			 */
			void CompileStreets(const FDctStatement& Statement, const FAstCall& Call)
			{
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Path"), TEXT("Class"), TEXT("Infill") }, Bound))
				{
					return;
				}
				FString Path;
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("streets() needs a path, as in streets(\"City/Streets\", Class = Lane)"));
					return;
				}
				if (!Bound[1])
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("the small roads %s need a Class"), *Statement.Name));
					return;
				}
				FName Class;
				bool bInfill = false;
				if (!ReadString(Bound[0], TEXT("the path"), Path) || !ReadClass(Bound[1], Class) || (Bound[2] && !ReadBool(Bound[2], TEXT("Infill"), bInfill)))
				{
					return;
				}
				if (!Splines)
				{
					Error(Codes::SplineNotFound, Bound[0]->Pos, FString::Printf(TEXT("there is nothing to read %s from: compile with a spline source"), *Path));
					return;
				}
				TArray<FDreamCityDctSpline> Read;
				Splines->Read(Path, Read);
				const auto ClassNamed = [this](const FName Name) { return City->Classes.ContainsByPredicate([Name](const FDreamCityRoadClass& Candidate) { return Candidate.Name == Name; }); };
				for (const FDreamCityDctSpline& Spline : Read)
				{
					const FString Source = Spline.Source.IsEmpty() ? Statement.Name : Spline.Source;
					if (Spline.Points.Num() < (Spline.bClosed ? 3 : 2))
					{
						Error(Codes::BadShape, Bound[0]->Pos, FString::Printf(TEXT("the small road %s has too few points"), *Source));
						continue;
					}
					const TPair<FString, FString>* Other = SourceOfId.Find(Spline.Guid);
					if (Other && Other->Key != Spline.Actor)
					{
						Error(Codes::SplineIdShared, Bound[0]->Pos, FString::Printf(TEXT("%s and %s share one identity, %s: give one of them a new one (Issue New Identity on the spline, or its context menu)"),
							*Other->Value, *Spline.Source, *Spline.Guid.ToString()));
						continue;
					}
					SourceOfId.Add(Spline.Guid, { Spline.Actor, Spline.Source });
					FDreamCityKeptStreet& Street = City->DrawnStreets.AddDefaulted_GetRef();
					Street.bDrawn = true;
					if (!DreamCity::Kept::DrawnFrom(Spline.Guid, Street))
					{
						Street.Id = DreamCity::Kept::DrawnId(Spline.Guid);
						Street.Pass = bInfill ? 2 : 0;
						Street.bMeetsNear = true;
					}
					Street.Class = Class;
					const FDreamCityRoadOverrides& Own = Spline.Road;
					if (Own.bClass)
					{
						if (ClassNamed(Own.Class))
						{
							Street.Class = Own.Class;
						}
						else
						{
							Error(Codes::UnknownName, Statement.Pos, FString::Printf(TEXT("the spline %s names the class %s, which the city does not declare"), *Source, *Own.Class.ToString()));
						}
					}
					if (Own.bWidth || Own.bSidewalk || Own.bLanes || Own.bMedian || Own.bLevel)
					{
						Warning(Codes::StreetTakesClassWidths, Statement.Pos, FString::Printf(TEXT("the small road %s is as wide as its class, on the ground: what else its spline says of itself is not read"), *Source));
					}
					for (const FVector& Point : Spline.Points)
					{
						Street.Points.Add(FVector2D(Point));
					}
					Street.bClosed = Spline.bClosed;
					City->DrawnAt.Add(Spline.Guid, PositionOf(Statement.Pos));
					City->DrawnNames.Add(Spline.Guid, Source);
				}
			}

			/**
			 * edits { ... }: what a hand moved of the roads the city lays (FDreamCityDefinition::RoadEdits, DreamCityRoadEdits.h). Near =
			 * 8m; and Turn = 20deg; say how near where its road or junction stood, and how nearly the way its road ran, the one an
			 * edit follows must stand; then each edit, naming what it moves by its identity as its string form writes it:
			 *
			 *     junction("DC:node:...", Near = (x, y), By = (dx, dy));             a junction moved
			 *     road "DC:edge:..."(Near = (x, y), Heading = a, Fill = Block) {     a road a fill laid, bent through points,
			 *         bend(Along, Left);                                             each Along it from its first point, Left of it
			 *     }
			 *     remove("DC:edge:...", Near = (x, y), Heading = a, Fill = Block);   a road a fill laid, taken out
			 *     street Name = line(points..., Class = Lane, Infill = false);       a small road added, laid as one drawn by hand
			 *
			 * Near is where the junction stood, or the road's middle, and Heading the way the road ran there; Fill which fill laid the
			 * road: Block, the block's own, unless it says Patch, a patch's of a patchwork, or Infill. Of two edits of one road or one
			 * junction the first is kept, the other said (DCT5213).
			 */
			/**
			 * streets { street "DC:street:0123456789abcdef" { Name = "Yingqiao Road"; } street "DC:street:..." { Stem = "Yingqiao"; } }:
			 * the names given streets by their identities (City.md, Streets and names) -- one written, or a stem of the names table
			 * the street is named from kept for it, as freezing writes it.
			 */
			void CompileStreets(const FDctStatement& Block)
			{
				const TCHAR* const Usage = TEXT("the streets block names a street by its identity, as in street \"DC:street:0123456789abcdef\" { Name = \"Yingqiao Road\"; }, or keeps a stem for it, { Stem = \"Yingqiao\"; }");
				TSet<FDreamCityId> Seen;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					FDreamCityId Street;
					if (Statement.Kind != EDctStatement::Block || Statement.Keyword != TEXT("street") || !FDreamCityId::Parse(Statement.Name, Street)
						|| Street.Kind != EDreamCityIdKind::Street)
					{
						Error(Codes::WrongArgument, Statement.Pos, Usage);
						continue;
					}
					if (Seen.Contains(Street))
					{
						Error(Codes::StreetPinnedTwice, Statement.Pos, FString::Printf(TEXT("%s is named twice in the streets block: the first is kept"), *Street.ToString()));
						continue;
					}
					Seen.Add(Street);
					FDreamCityStreetPin Pin;
					Pin.Street = Street;
					Pin.Position = PositionOf(Statement.Pos);
					TSet<FString> Given;
					for (const int32 Inner : Statement.Children)
					{
						const FDctStatement& Each = StatementAt(Inner);
						if (Each.Kind != EDctStatement::Property || (Each.Name != TEXT("Name") && Each.Name != TEXT("Stem")))
						{
							Error(Codes::UnknownArgument, Each.Pos, FString::Printf(TEXT("a street of the streets block takes Name or Stem, not %s"), *Describe(Each)));
							continue;
						}
						if (!Once(Given, Each))
						{
							continue;
						}
						const int32 Value = ExprOf(Each, TEXT("a string"));
						const bool bString = Value != INDEX_NONE && ExprAt(Value).Kind == EAstExpr::String && !ExprAt(Value).Text.TrimStartAndEnd().IsEmpty();
						if (!bString)
						{
							Error(Codes::StreetPinWrong, Each.ValuePos, FString::Printf(TEXT("%s is a string with something in it"), *Each.Name));
							continue;
						}
						(Each.Name == TEXT("Name") ? Pin.Name : Pin.Stem) = ExprAt(Value).Text;
					}
					if (Pin.Name.IsEmpty() == Pin.Stem.IsEmpty())
					{
						Error(Codes::StreetPinWrong, Statement.Pos, FString::Printf(TEXT("%s gives either the name it is written as, Name = \"...\", or the stem it keeps, Stem = \"...\"; one of them"),
							*Street.ToString()));
						continue;
					}
					City->StreetPins.Add(MoveTemp(Pin));
				}
			}

			void CompileEdits(const FDctStatement& Block)
			{
				FDreamCityRoadEdits& Edits = City->RoadEdits;
				TSet<FString> Given;
				TSet<FDreamCityId> Junctions;
				TSet<FDreamCityId> Roads;
				TSet<FString> Streets;
				const TCHAR* const JunctionUsage = TEXT("junction(...) names the junction it moves by its identity, as in junction(\"DC:node:0123456789abcdef\", Near = (12m, 34m), By = (4m, 0m))");
				const TCHAR* const RoadUsage = TEXT("an edit names the road it bends or takes out by its identity, as in road \"DC:edge:0123456789abcdef\"(Near = (12m, 70m), Heading = 90deg) { bend(28m, 3.5m); }");
				const auto Identity = [this](const FString& Text, const EDreamCityIdKind Kind, const FSourcePos& Pos, const TCHAR* Usage, FDreamCityId& OutId)
				{
					if (!FDreamCityId::Parse(Text, OutId) || OutId.Kind != Kind)
					{
						Error(Codes::WrongArgument, Pos, Usage);
						return false;
					}
					return true;
				};
				const auto Twice = [this](const FSourcePos& Pos, const FDreamCityId& Id)
				{
					Warning(Codes::EditTwice, Pos, FString::Printf(TEXT("%s is edited twice: the first edit of it is kept, and this one left out"), *Id.ToString()));
				};
				// Where the road an edit names stood, the way it ran, and which fill laid it.
				const auto ReadRoad = [this](const FAstArg* NearArg, const FAstArg* HeadingArg, const FAstArg* FillArg, const FSourcePos& Pos, const FString& Of, FDreamCityRoadEdit& Edit)
				{
					if (!NearArg || !HeadingArg)
					{
						Error(Codes::MissingArgument, Pos, FString::Printf(TEXT("%s says where its road's middle stood and the way it ran there, as in Near = (12m, 70m), Heading = 90deg"), *Of));
						return false;
					}
					double Heading = 0;
					if (!ReadPair(NearArg, EDim::Length, TEXT("Near"), Edit.Near) || !ReadFixedArg(HeadingArg, EDim::Angle, TEXT("Heading"), Heading))
					{
						return false;
					}
					Edit.Heading = FMath::DegreesToRadians(Heading);
					if (FillArg)
					{
						const int32 Laid = ReadWord(FillArg, { TEXT("Block"), TEXT("Patch"), TEXT("Infill") }, TEXT("Fill, which fill laid the road,"));
						if (Laid == INDEX_NONE)
						{
							return false;
						}
						Edit.Pass = Laid;
					}
					return true;
				};
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					switch (Statement.Kind)
					{
					case EDctStatement::Property:
					{
						if (!Once(Given, Statement))
						{
							break;
						}
						double Value = 0;
						if (Statement.Name == TEXT("Near"))
						{
							if (ReadFixed(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Near"), Value))
							{
								if (Value > 0.0)
								{
									Edits.FollowNear = Value;
								}
								else
								{
									Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Near is how near where an edit's road or junction stood the one it follows must stand, more than 0m"));
								}
							}
						}
						else if (Statement.Name == TEXT("Turn"))
						{
							if (ReadFixed(ExprOf(Statement, TEXT("an angle")), EDim::Angle, TEXT("Turn"), Value))
							{
								if (Value >= 0.0 && Value <= 90.0)
								{
									Edits.FollowTurn = FMath::DegreesToRadians(Value);
								}
								else
								{
									Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Turn is how nearly the road an edit follows must run the way its own ran, between 0deg and 90deg"));
								}
							}
						}
						else
						{
							Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("edits have no property %s; they take Near and Turn"), *Statement.Name));
						}
						break;
					}
					case EDctStatement::Call:
					{
						const FAstCall& Call = Tree.Calls[Statement.Call];
						TArray<const FAstArg*> Bound;
						FString Text;
						if (Statement.Name == TEXT("junction"))
						{
							FDreamCityJunctionEdit Edit;
							if (!Bind(Call, { TEXT("Node"), TEXT("Near"), TEXT("By") }, Bound))
							{
								break;
							}
							if (!Bound[0] || !Bound[1] || !Bound[2])
							{
								Error(Codes::MissingArgument, Call.Pos, JunctionUsage);
								break;
							}
							if (!ReadString(Bound[0], TEXT("the junction"), Text) || !Identity(Text, EDreamCityIdKind::Node, Bound[0]->Pos, JunctionUsage, Edit.Node)
								|| !ReadPair(Bound[1], EDim::Length, TEXT("Near"), Edit.Near) || !ReadPair(Bound[2], EDim::Length, TEXT("By"), Edit.By))
							{
								break;
							}
							if (Junctions.Contains(Edit.Node))
							{
								Twice(Statement.Pos, Edit.Node);
								break;
							}
							Junctions.Add(Edit.Node);
							Edit.Position = PositionOf(Statement.Pos);
							Edits.Junctions.Add(Edit);
						}
						else if (Statement.Name == TEXT("remove"))
						{
							FDreamCityRoadEdit Edit;
							Edit.bRemove = true;
							if (!Bind(Call, { TEXT("Road"), TEXT("Near"), TEXT("Heading"), TEXT("Fill") }, Bound))
							{
								break;
							}
							if (!Bound[0])
							{
								Error(Codes::MissingArgument, Call.Pos, RoadUsage);
								break;
							}
							if (!ReadString(Bound[0], TEXT("the road"), Text) || !Identity(Text, EDreamCityIdKind::Edge, Bound[0]->Pos, RoadUsage, Edit.Road)
								|| !ReadRoad(Bound[1], Bound[2], Bound[3], Call.Pos, TEXT("remove(...)"), Edit))
							{
								break;
							}
							if (Roads.Contains(Edit.Road))
							{
								Twice(Statement.Pos, Edit.Road);
								break;
							}
							Roads.Add(Edit.Road);
							Edit.Position = PositionOf(Statement.Pos);
							Edits.Roads.Add(MoveTemp(Edit));
						}
						else
						{
							Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s(...) is no edit: edits hold junction(...), remove(...), road \"...\"(...) { bend(...); } and street Name = line(...)"), *Statement.Name));
						}
						break;
					}
					case EDctStatement::Block:
					{
						if (Statement.Keyword != TEXT("road") || !Statement.bQuotedName)
						{
							Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("edits hold junction(...), remove(...), road \"...\"(...) { bend(...); } and street Name = line(...), not %s"), *Describe(Statement)));
							break;
						}
						FDreamCityRoadEdit Edit;
						if (!Identity(Statement.Name, EDreamCityIdKind::Edge, Statement.NamePos, RoadUsage, Edit.Road))
						{
							break;
						}
						const FAstCall* Call = Statement.Call != INDEX_NONE ? &Tree.Calls[Statement.Call] : nullptr;
						TArray<const FAstArg*> Bound;
						if (!Call)
						{
							Error(Codes::MissingArgument, Statement.NamePos, RoadUsage);
							break;
						}
						if (!Bind(*Call, { TEXT("Near"), TEXT("Heading"), TEXT("Fill") }, Bound)
							|| !ReadRoad(Bound[0], Bound[1], Bound[2], Call->Pos, FString::Printf(TEXT("road %s"), *Statement.Name), Edit))
						{
							break;
						}
						bool bRead = true;
						for (const int32 Inner : Statement.Children)
						{
							const FDctStatement& Bend = StatementAt(Inner);
							if (Bend.Kind != EDctStatement::Call || Bend.Name != TEXT("bend"))
							{
								Error(Codes::UnknownArgument, Bend.Pos, TEXT("a road's edit holds its bends, as in bend(28m, 3.5m): 28 m along it from its first point, 3.5 m to its left"));
								bRead = false;
								continue;
							}
							TArray<const FAstArg*> Args;
							FDreamCityRoadBend Point;
							if (!Bind(Tree.Calls[Bend.Call], { TEXT("Along"), TEXT("Left") }, Args))
							{
								bRead = false;
								continue;
							}
							if (!Args[0] || !Args[1])
							{
								Error(Codes::MissingArgument, Bend.Pos, TEXT("bend(Along, Left) says how far along the road from its first point, and how far to its left, as in bend(28m, 3.5m)"));
								bRead = false;
								continue;
							}
							if (!ReadFixedArg(Args[0], EDim::Length, TEXT("Along"), Point.Along) || !ReadFixedArg(Args[1], EDim::Length, TEXT("Left"), Point.Left))
							{
								bRead = false;
								continue;
							}
							if (Point.Along < 0.0)
							{
								Error(Codes::WrongArgument, Args[0]->Pos, TEXT("Along is how far along the road from its first point, 0m or more"));
								bRead = false;
								continue;
							}
							if (Edit.Bends.ContainsByPredicate([&Point](const FDreamCityRoadBend& Each) { return FMath::Abs(Each.Along - Point.Along) < 1.0; }))
							{
								Error(Codes::DuplicateArgument, Bend.Pos, FString::Printf(TEXT("road %s is bent twice %.2fm along it"), *Statement.Name, Point.Along / 100.0));
								bRead = false;
								continue;
							}
							Edit.Bends.Add(Point);
						}
						if (!bRead)
						{
							break;
						}
						if (Edit.Bends.IsEmpty())
						{
							Warning(Codes::MissingArgument, Statement.Pos, FString::Printf(TEXT("road %s's edit bends it nowhere, and is left out"), *Statement.Name));
							break;
						}
						if (Roads.Contains(Edit.Road))
						{
							Twice(Statement.Pos, Edit.Road);
							break;
						}
						Roads.Add(Edit.Road);
						Edit.Bends.StableSort([](const FDreamCityRoadBend& A, const FDreamCityRoadBend& B) { return A.Along < B.Along; });
						Edit.Position = PositionOf(Statement.Pos);
						Edits.Roads.Add(MoveTemp(Edit));
						break;
					}
					case EDctStatement::Declaration:
					{
						if (Statement.Keyword != TEXT("street"))
						{
							Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("edits add small roads, as in street Lane1 = line((40m, 20m), (60m, 25m), Class = Lane), not %s"), *Describe(Statement)));
							break;
						}
						if (Streets.Contains(Statement.Name))
						{
							Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("street %s is added twice"), *Statement.Name));
							break;
						}
						Streets.Add(Statement.Name);
						CompileEditStreet(Statement);
						break;
					}
					}
				}
				// By identity: what applying them reads in that order.
				Edits.Junctions.StableSort([](const FDreamCityJunctionEdit& A, const FDreamCityJunctionEdit& B) { return A.Node < B.Node; });
				Edits.Roads.StableSort([](const FDreamCityRoadEdit& A, const FDreamCityRoadEdit& B) { return A.Road < B.Road; });
			}

			/**
			 * street Name = line(points..., Class = Lane, Infill = false) in a city's edits: a small road added by hand, laid as one
			 * drawn by hand is (FDreamCityDefinition::DrawnStreets) -- with the fill of the blocks it lies in, or with their Infill, its
			 * ends meeting the roads they come near -- as H(Edge, H(Source, its own identity), "street"), its own identity from its
			 * name as the edits name it.
			 */
			void CompileEditStreet(const FDctStatement& Statement)
			{
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("line"))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("street %s is line(points..., Class = Lane): a small road added by hand"), *Statement.Name));
					return;
				}
				TArray<FVector2D> Points;
				const FAstArg* ClassArg = nullptr;
				const FAstArg* InfillArg = nullptr;
				for (const FAstArg& Arg : Call->Args)
				{
					if (Arg.Name.IsEmpty())
					{
						FVector Point;
						if (!ReadPoint(ArgExpr(Arg, TEXT("a point")), TEXT("a point"), Point))
						{
							return;
						}
						Points.Add(FVector2D(Point));
						continue;
					}
					const FAstArg** Slot = Arg.Name == TEXT("Class") ? &ClassArg : Arg.Name == TEXT("Infill") ? &InfillArg : nullptr;
					if (!Slot)
					{
						Error(Codes::UnknownArgument, Arg.Pos, FString::Printf(TEXT("a street's line() takes points, a Class and Infill, not %s"), *Arg.Name));
						return;
					}
					if (*Slot)
					{
						Error(Codes::DuplicateArgument, Arg.Pos, FString::Printf(TEXT("street %s's %s is given twice"), *Statement.Name, *Arg.Name));
						return;
					}
					*Slot = &Arg;
				}
				if (Points.Num() < 2)
				{
					Error(Codes::BadShape, Call->Pos, FString::Printf(TEXT("street %s needs at least 2 points"), *Statement.Name));
					return;
				}
				if (!ClassArg)
				{
					Error(Codes::MissingArgument, Call->Pos, FString::Printf(TEXT("street %s needs a Class"), *Statement.Name));
					return;
				}
				FName Class;
				bool bInfill = false;
				if (!ReadClass(ClassArg, Class) || (InfillArg && !ReadBool(InfillArg, TEXT("Infill"), bInfill)))
				{
					return;
				}
				const FGuid Guid = InlineGuid(FString(TEXT("edits/")) + Statement.Name);
				FDreamCityKeptStreet& Street = City->DrawnStreets.AddDefaulted_GetRef();
				Street.Id = DreamCity::Kept::DrawnId(Guid);
				Street.Class = Class;
				Street.Points = MoveTemp(Points);
				Street.Pass = bInfill ? 2 : 0;
				Street.bDrawn = true;
				Street.bMeetsNear = true;
				City->DrawnAt.Add(Guid, PositionOf(Statement.Pos));
				City->DrawnNames.Add(Guid, Statement.Name);
			}

			/**
			 * interchange Name { Over = A; Under = B; Type = Diamond | Cloverleaf | Stack | Trumpet; Class = Ramp; Reach; Spread; Radius; Outer; }:
			 * the ramps between a road passing over and one under it, each a road of the ramp class, named Name/<which>, on a
			 * level of its own above both (DreamCityInterchanges.h). A stack reaches 400 m unless told.
			 */
			void CompileInterchange(const FDctStatement& Block)
			{
				FDreamCityInterchangeSpec Spec;
				Spec.bKeepRight = City->bKeepRight;
				FString OverName;
				FString UnderName;
				FName ClassName;
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("an interchange holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Over") || Name == TEXT("Under") || Name == TEXT("Type") || Name == TEXT("Class"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is a name, as in %s = %s"), *Name, *Name,
								Name == TEXT("Type") ? TEXT("Diamond") : Name == TEXT("Class") ? TEXT("Ramp") : TEXT("Avenue")));
						}
						else if (Name == TEXT("Over"))
						{
							OverName = Word;
						}
						else if (Name == TEXT("Under"))
						{
							UnderName = Word;
						}
						else if (Name == TEXT("Class"))
						{
							ClassName = FName(Word);
						}
						else if (Word == TEXT("Diamond") || Word == TEXT("Cloverleaf") || Word == TEXT("Stack") || Word == TEXT("Trumpet"))
						{
							Spec.Type = Word == TEXT("Diamond") ? EDreamCityInterchangeType::Diamond
								: Word == TEXT("Cloverleaf") ? EDreamCityInterchangeType::Cloverleaf
								: Word == TEXT("Stack") ? EDreamCityInterchangeType::Stack : EDreamCityInterchangeType::Trumpet;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Type is Diamond, Cloverleaf, Stack or Trumpet"));
						}
					}
					else if (Name == TEXT("Reach") || Name == TEXT("Spread") || Name == TEXT("Radius") || Name == TEXT("Outer"))
					{
						double Number = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, *Name, Name == TEXT("Outer") ? 0.0 : 1000.0, Number))
						{
							double& Field = Name == TEXT("Reach") ? Spec.Reach : Name == TEXT("Spread") ? Spec.Spread : Name == TEXT("Radius") ? Spec.Radius : Spec.Outer;
							Field = Number;
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("an interchange has no %s; it takes Over, Under, Type, Class, Reach, Spread, Radius and Outer"), *Name));
					}
				}
				if (Spec.Type == EDreamCityInterchangeType::Stack && !Given.Contains(TEXT("Reach")))
				{
					Spec.Reach = StackReach;
				}
				const FSourcePos& At = Block.Name.IsEmpty() ? Block.Pos : Block.NamePos;
				if (OverName.IsEmpty() || UnderName.IsEmpty() || ClassName.IsNone())
				{
					Error(Codes::MissingArgument, At, FString::Printf(TEXT("interchange %s names the road Over, the road Under and the Class of its ramps"), *Block.Name));
					return;
				}
				const int32* OverRoad = FirstRoads.Find(OverName);
				const int32* UnderRoad = FirstRoads.Find(UnderName);
				const FDreamCityRoadClass* Class = City->Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Candidate) { return Candidate.Name == ClassName; });
				if (!OverRoad || !UnderRoad || !Class)
				{
					Error(Codes::UnknownName, At, FString::Printf(TEXT("interchange %s: the city draws no road %s and declares no class %s"), *Block.Name,
						*(!OverRoad ? OverName : !UnderRoad ? UnderName : FString(TEXT("--"))), *(Class ? FString(TEXT("--")) : ClassName.ToString())));
					return;
				}
				const FDreamCityRoad Over = City->Roads[*OverRoad];
				const FDreamCityRoad Under = City->Roads[*UnderRoad];
				if (Over.Layer < 0 || Under.Layer < 0)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("interchange %s: its roads are on the ground or raised, not sunken"), *Block.Name));
					return;
				}
				if (Over.Layer == Under.Layer)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("interchange %s: %s and %s are on one level, where they cross as a junction; draw %s on a level above %s"),
						*Block.Name, *OverName, *UnderName, *OverName, *UnderName));
					return;
				}
				Spec.OverHalfWidth = Over.Width * 0.5;
				Spec.UnderHalfWidth = Under.Width * 0.5;
				Spec.RampHalfWidth = Class->Width * 0.5;
				TArray<FDreamCityRampLine> Ramps;
				FString Why;
				if (!DreamCity::MakeInterchange(Over.Points, Under.Points, Spec, Ramps, Why))
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("interchange %s: %s"), *Block.Name, *Why));
					return;
				}
				// Each ramp on a level of its own above both roads, so ramps that cross in plan never meet.
				const int32 Base = FMath::Max(Over.Layer, Under.Layer) + 1;
				TArray<TArray<FVector2D>>& Lines = RoadLines.FindOrAdd(Block.Name);
				for (int32 Index = 0; Index < Ramps.Num(); ++Index)
				{
					FDreamCityRoad& Road = City->Roads.AddDefaulted_GetRef();
					Road.Source = InlineGuid(Block.Name + TEXT("/") + Ramps[Index].Label);
					Road.Points = Ramps[Index].Points;
					Road.Class = ClassName;
					Road.Layer = Base + Index;
					Road.Width = Class->Width;
					Road.Sidewalk = Class->Sidewalk;
					City->DrawnAt.Add(Road.Source, PositionOf(Block.Pos));
					City->DrawnNames.Add(Road.Source, Block.Name + TEXT("/") + Ramps[Index].Label);
					Lines.Add(LineOf(Road.Points, false));
				}
			}

			/**
			 * underground Name { Under = A; Class = Concourse; Stairs = Stair; Depth = 7m; Entrances = 80m; Along = 0m .. 400m; }:
			 * a way for people on foot under the street A, and stairs down to it from its sidewalks, each a road of its class,
			 * sunken, on a level of its own below every other (DreamCityUnderground.h).
			 */
			void CompileUnderground(const FDctStatement& Block)
			{
				FDreamCityUndergroundSpec Spec;
				FString UnderName;
				FName ClassName;
				FName StairsName;
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("an underground holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Under") || Name == TEXT("Class") || Name == TEXT("Stairs"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is a name, as in %s = %s"), *Name, *Name,
								Name == TEXT("Under") ? TEXT("Avenue") : Name == TEXT("Class") ? TEXT("Concourse") : TEXT("Stair")));
						}
						else if (Name == TEXT("Under"))
						{
							UnderName = Word;
						}
						else if (Name == TEXT("Class"))
						{
							ClassName = FName(Word);
						}
						else
						{
							StairsName = FName(Word);
						}
					}
					else if (Name == TEXT("Depth"))
					{
						// Deep enough to be roofed over as a tunnel, and no deeper than 30 m.
						double Depth = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Depth"), 650.0, Depth))
						{
							if (Depth > 3000.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("an underground's Depth is from 6.5m, deep enough to be roofed over, to 30m"));
							}
							else
							{
								Spec.Depth = Depth;
							}
						}
					}
					else if (Name == TEXT("Entrances"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Entrances"), 3000.0, Spec.Entrances);
					}
					else if (Name == TEXT("Along"))
					{
						ReadAlong(ExprOf(Statement, TEXT("a stretch")), Spec.AlongFrom, Spec.AlongTo);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("an underground has no %s; it takes Under, Class, Stairs, Depth, Entrances and Along"), *Name));
					}
				}
				const FSourcePos& At = Block.Name.IsEmpty() ? Block.Pos : Block.NamePos;
				if (UnderName.IsEmpty() || ClassName.IsNone() || StairsName.IsNone())
				{
					Error(Codes::MissingArgument, At, FString::Printf(TEXT("underground %s names the street it is Under, the Class of its way and the class of its Stairs"), *Block.Name));
					return;
				}
				const int32* UnderRoad = FirstRoads.Find(UnderName);
				const FDreamCityRoadClass* Class = City->Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Candidate) { return Candidate.Name == ClassName; });
				const FDreamCityRoadClass* Stairs = City->Classes.FindByPredicate([StairsName](const FDreamCityRoadClass& Candidate) { return Candidate.Name == StairsName; });
				if (!UnderRoad || !Class || !Stairs)
				{
					Error(Codes::UnknownName, At, FString::Printf(TEXT("underground %s: the city draws no road %s or declares no class %s"), *Block.Name,
						*(!UnderRoad ? UnderName : FString(TEXT("--"))), *(!Class ? ClassName.ToString() : !Stairs ? StairsName.ToString() : FString(TEXT("--")))));
					return;
				}
				if (!Class->Street.bFoot || !Stairs->Street.bFoot)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("underground %s: its way and its stairs are for people on foot: classes %s and %s say Foot = true"),
						*Block.Name, *ClassName.ToString(), *StairsName.ToString()));
					return;
				}
				const FDreamCityRoad Under = City->Roads[*UnderRoad];
				if (Under.Layer != 0)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("underground %s: %s is not on the ground"), *Block.Name, *UnderName));
					return;
				}
				// Below every level the city draws on, so it meets nothing but itself.
				int32 Level = 0;
				for (const FDreamCityRoad& Road : City->Roads)
				{
					if (Road.Kind == EDreamCityRoadKind::Boundary)
					{
						for (const FVector& Point : Road.Points)
						{
							Spec.Boundary.Add(FVector2D(Point));
						}
						continue;
					}
					Level = FMath::Min(Level, Road.Layer);
					if (Road.Kind == EDreamCityRoadKind::Road && Road.Layer == 0 && Road.Source != Under.Source)
					{
						Spec.Others.Add(Road.Points);
						Spec.OtherHalfWidths.Add(Road.Width * 0.5 + Road.Sidewalk);
					}
				}
				Spec.StreetHalfWidth = Under.Width * 0.5 + Under.Sidewalk;
				Spec.Kerb = Under.Sidewalk > 0.0 ? City->Kerb : 0.0;
				Spec.StairWidth = Stairs->Width;
				TArray<FDreamCityUndergroundLine> Lines;
				FString Why;
				if (!DreamCity::MakeUnderground(Under.Points, Spec, Lines, Why))
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("underground %s: %s"), *Block.Name, *Why));
					return;
				}
				TArray<TArray<FVector2D>>& Drawn = RoadLines.FindOrAdd(Block.Name);
				for (const FDreamCityUndergroundLine& Line : Lines)
				{
					const FDreamCityRoadClass& Of = Line.bStair ? *Stairs : *Class;
					FDreamCityRoad& Road = City->Roads.AddDefaulted_GetRef();
					Road.Source = InlineGuid(Block.Name + TEXT("/") + Line.Label);
					Road.Points = Line.Points;
					Road.Class = Of.Name;
					Road.Layer = Level - 1;
					Road.Width = Of.Width;
					Road.Sidewalk = Of.Sidewalk;
					City->DrawnAt.Add(Road.Source, PositionOf(Block.Pos));
					City->DrawnNames.Add(Road.Source, Block.Name + TEXT("/") + Line.Label);
					Drawn.Add(LineOf(Road.Points, false));
				}
			}

			/**
			 * walkway Name { Over = A; Class = Deck; Stairs = Stair; Height = 6m; Entrances = 80m; Crossings = 120m; Along = 0m ..
			 * 400m; }: walkways over both of the street A's sidewalks, stairs down from them and bridges across between them, each
			 * a road of its class, raised, on a level of its own above every other (DreamCityWalkways.h).
			 */
			void CompileWalkway(const FDctStatement& Block)
			{
				FDreamCityWalkwaySpec Spec;
				FString OverName;
				FName ClassName;
				FName StairsName;
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a walkway holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Over") || Name == TEXT("Class") || Name == TEXT("Stairs"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is a name, as in %s = %s"), *Name, *Name,
								Name == TEXT("Over") ? TEXT("Avenue") : Name == TEXT("Class") ? TEXT("Deck") : TEXT("Stair")));
						}
						else if (Name == TEXT("Over"))
						{
							OverName = Word;
						}
						else if (Name == TEXT("Class"))
						{
							ClassName = FName(Word);
						}
						else
						{
							StairsName = FName(Word);
						}
					}
					else if (Name == TEXT("Height"))
					{
						// High enough to walk under, and no higher than 20 m.
						double Height = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Height"), 300.0, Height))
						{
							if (Height > 2000.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a walkway's Height is from 3m, high enough to walk under, to 20m"));
							}
							else
							{
								Spec.Height = Height;
							}
						}
					}
					else if (Name == TEXT("Entrances"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Entrances"), 3000.0, Spec.Entrances);
					}
					else if (Name == TEXT("Crossings"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Crossings"), 0.0, Spec.Crossings);
					}
					else if (Name == TEXT("Along"))
					{
						ReadAlong(ExprOf(Statement, TEXT("a stretch")), Spec.AlongFrom, Spec.AlongTo);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a walkway has no %s; it takes Over, Class, Stairs, Height, Entrances, Crossings and Along"), *Name));
					}
				}
				const FSourcePos& At = Block.Name.IsEmpty() ? Block.Pos : Block.NamePos;
				if (OverName.IsEmpty() || ClassName.IsNone() || StairsName.IsNone())
				{
					Error(Codes::MissingArgument, At, FString::Printf(TEXT("walkway %s names the street it is Over, the Class of its walkways and the class of its Stairs"), *Block.Name));
					return;
				}
				const int32* OverRoad = FirstRoads.Find(OverName);
				const FDreamCityRoadClass* Class = City->Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Candidate) { return Candidate.Name == ClassName; });
				const FDreamCityRoadClass* Stairs = City->Classes.FindByPredicate([StairsName](const FDreamCityRoadClass& Candidate) { return Candidate.Name == StairsName; });
				if (!OverRoad || !Class || !Stairs)
				{
					Error(Codes::UnknownName, At, FString::Printf(TEXT("walkway %s: the city draws no road %s or declares no class %s"), *Block.Name,
						*(!OverRoad ? OverName : FString(TEXT("--"))), *(!Class ? ClassName.ToString() : !Stairs ? StairsName.ToString() : FString(TEXT("--")))));
					return;
				}
				if (!Class->Street.bFoot || !Stairs->Street.bFoot)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("walkway %s: its walkways and its stairs are for people on foot: classes %s and %s say Foot = true"),
						*Block.Name, *ClassName.ToString(), *StairsName.ToString()));
					return;
				}
				const FDreamCityRoad Over = City->Roads[*OverRoad];
				if (Over.Layer != 0 || Over.Sidewalk <= 0.0)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("walkway %s: %s is not a street on the ground with sidewalks"), *Block.Name, *OverName));
					return;
				}
				// Above every level the city draws on, so it meets nothing but itself.
				int32 Level = 0;
				for (const FDreamCityRoad& Road : City->Roads)
				{
					if (Road.Kind == EDreamCityRoadKind::Boundary)
					{
						for (const FVector& Point : Road.Points)
						{
							Spec.Boundary.Add(FVector2D(Point));
						}
						continue;
					}
					Level = FMath::Max(Level, Road.Layer);
					if (Road.Kind == EDreamCityRoadKind::Road && Road.Layer == 0 && Road.Source != Over.Source)
					{
						Spec.Others.Add(Road.Points);
						Spec.OtherHalfWidths.Add(Road.Width * 0.5 + Road.Sidewalk);
					}
				}
				Spec.HalfWidth = Over.Width * 0.5;
				Spec.Sidewalk = Over.Sidewalk;
				Spec.Kerb = City->Kerb;
				Spec.WalkwayWidth = Class->Width;
				Spec.StairWidth = Stairs->Width;
				TArray<FDreamCityWalkwayLine> Lines;
				FString Why;
				if (!DreamCity::MakeWalkways(Over.Points, Spec, Lines, Why))
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("walkway %s: %s"), *Block.Name, *Why));
					return;
				}
				// Their piers stand on the sidewalk under them: the buildings along stand against them, keeping no ground clear,
				// unless their classes say a Clearance.
				for (FDreamCityRoadClass& Each : City->Classes)
				{
					if ((Each.Name == ClassName || Each.Name == StairsName) && !ClearanceSaid.Contains(Each.Name))
					{
						Each.Clearance = 0.0;
					}
				}
				TArray<TArray<FVector2D>>& Drawn = RoadLines.FindOrAdd(Block.Name);
				for (const FDreamCityWalkwayLine& Line : Lines)
				{
					const FDreamCityRoadClass& Of = Line.Kind == EDreamCityWalkwayLine::Stair ? *Stairs : *Class;
					FDreamCityRoad& Road = City->Roads.AddDefaulted_GetRef();
					Road.Source = InlineGuid(Block.Name + TEXT("/") + Line.Label);
					Road.Points = Line.Points;
					Road.Class = Of.Name;
					Road.Layer = Level + 1;
					Road.Width = Of.Width;
					Road.Sidewalk = Of.Sidewalk;
					City->DrawnAt.Add(Road.Source, PositionOf(Block.Pos));
					City->DrawnNames.Add(Road.Source, Block.Name + TEXT("/") + Line.Label);
					Drawn.Add(LineOf(Road.Points, false));
				}
			}

			/** River = water(spline("...") | line(...) | polygon(...), Width = 40m, Bank = 8m, Bridges = Arterial | { A, B }). */
			void CompileWater(const FDctStatement& Statement, const FAstCall& Call)
			{
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Shape"), TEXT("Width"), TEXT("Bank"), TEXT("Bridges") }, Bound))
				{
					return;
				}
				Bound.SetNumZeroed(4);
				const int32 ShapeExpr = Bound[0] ? ArgExpr(*Bound[0], TEXT("the water's shape")) : INDEX_NONE;
				if (ShapeExpr == INDEX_NONE || ExprAt(ShapeExpr).Kind != EAstExpr::Call)
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("water %s is drawn first, as in water(spline(\"Folder/River\"), Width = 40m)"), *Statement.Name));
					return;
				}
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Water, Shape, &Tree.Calls[ExprAt(ShapeExpr).Call]))
				{
					return;
				}
				double Width = 0;
				double Bank = 0;
				const bool bOpen = Shape.Splines.ContainsByPredicate([](const FDreamCityDctSpline& Spline) { return !Spline.bClosed; });
				if (bOpen && !Bound[1])
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("river %s needs a Width"), *Statement.Name));
					return;
				}
				if ((Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Width"), 100.0, TNumericLimits<double>::Max(), Width))
					|| (Bound[2] && !ReadBetween(Bound[2], EDim::Length, TEXT("Bank"), 0.0, TNumericLimits<double>::Max(), Bank)))
				{
					return;
				}
				TArray<FName> Bridges;
				if (const FAstArg* Arg = Bound[3])
				{
					if (Arg->bBraced)
					{
						for (const FAstItem& Item : Arg->Items)
						{
							if (!ClassNames.Contains(Item.Name))
							{
								Error(Codes::UnknownName, Item.Pos, FString::Printf(TEXT("no road class %s; the network declares %s"), *Item.Name, *KnownClasses()));
								return;
							}
							Bridges.AddUnique(FName(Item.Name));
						}
					}
					else
					{
						FName Class;
						if (!ReadClass(Arg, Class))
						{
							return;
						}
						Bridges.Add(Class);
					}
				}
				TArray<TArray<FVector2D>>& Lines = RoadLines.FindOrAdd(Statement.Name);
				for (const FDreamCityDctSpline& Spline : Shape.Splines)
				{
					Lines.Add(LineOf(Spline.Points, Spline.bClosed));
					FDreamCityWater& Water = City->Waters.AddDefaulted_GetRef();
					Water.Name = FName(Statement.Name);
					Water.Source = Shape.bInline ? InlineGuid(Statement.Name) : Spline.Guid;
					Water.Points = Spline.Points;
					Water.bClosed = Spline.bClosed;
					Water.Width = Width;
					Water.Bank = Bank;
					Water.Bridges = Bridges;
					City->DrawnAt.Add(Water.Source, PositionOf(Statement.Pos));
					City->DrawnNames.Add(Water.Source, Shape.bInline || Spline.Source.IsEmpty() ? Statement.Name : FString::Printf(TEXT("%s (%s)"), *Statement.Name, *Spline.Source));
				}
			}

			/** Walls = wall(polygon(...) | line(...) | spline("..."), Width = 3m, Height = 8m, Gates = Arterial | { A, B } |
			 *  where(...), Grammar = Name | { A: 3, B: 1 }, Towers = every(40m .. 60m)). */
			void CompileWall(const FDctStatement& Statement, const FAstCall& Call)
			{
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Shape"), TEXT("Width"), TEXT("Height"), TEXT("Gates"), TEXT("Grammar"), TEXT("Towers") }, Bound))
				{
					return;
				}
				// Gates = where(Arterial) is Gates = Arterial, as the proposal writes it.
				if (Bound[3] && !Bound[3]->bBraced && ExprAt(Bound[3]->Expr).Kind == EAstExpr::Call)
				{
					const FAstCall& Where = Tree.Calls[ExprAt(Bound[3]->Expr).Call];
					if (Where.Name != TEXT("where") || Where.Args.Num() != 1 || !Where.Args[0].Name.IsEmpty())
					{
						Error(Codes::WrongArgument, Where.Pos, TEXT("Gates is a road class, several in braces, or where(...) of them, as in Gates = where(Arterial)"));
						return;
					}
					Bound[3] = &Where.Args[0];
				}
				const int32 ShapeExpr = Bound[0] ? ArgExpr(*Bound[0], TEXT("the wall's shape")) : INDEX_NONE;
				if (ShapeExpr == INDEX_NONE || ExprAt(ShapeExpr).Kind != EAstExpr::Call)
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("wall %s is drawn first, as in wall(polygon(...), Width = 3m)"), *Statement.Name));
					return;
				}
				FShape Shape;
				if (!ReadShape(Statement, EShapeUse::Wall, Shape, &Tree.Calls[ExprAt(ShapeExpr).Call]))
				{
					return;
				}
				FDreamCityWall Wall;
				if ((Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Width"), 50.0, TNumericLimits<double>::Max(), Wall.Width))
					|| (Bound[2] && !ReadBetween(Bound[2], EDim::Length, TEXT("Height"), 0.0, TNumericLimits<double>::Max(), Wall.Height))
					|| (Bound[3] && !ReadClasses(*Bound[3], TEXT("Gates"), Wall.Gates))
					|| (Bound[4] && !ReadGrammars(*Bound[4], Wall.Grammars))
					|| (Bound[5] && !ReadTowers(*Bound[5], Wall)))
				{
					return;
				}
				TArray<TArray<FVector2D>>& Lines = RoadLines.FindOrAdd(Statement.Name);
				for (const FDreamCityDctSpline& Spline : Shape.Splines)
				{
					Lines.Add(LineOf(Spline.Points, Spline.bClosed));
					FDreamCityWall& Out = City->Walls.Add_GetRef(Wall);
					Out.Name = FName(Statement.Name);
					Out.Source = Shape.bInline ? InlineGuid(Statement.Name) : Spline.Guid;
					Out.Points = Spline.Points;
					Out.bClosed = Spline.bClosed;
					City->DrawnAt.Add(Out.Source, PositionOf(Statement.Pos));
					City->DrawnNames.Add(Out.Source, Shape.bInline || Spline.Source.IsEmpty() ? Statement.Name : FString::Printf(TEXT("%s (%s)"), *Statement.Name, *Spline.Source));
				}
			}

			/** Towers = every(40m .. 60m) or every(50m): how far apart a wall's towers stand. */
			bool ReadTowers(const FAstArg& Arg, FDreamCityWall& Wall)
			{
				const TCHAR* Expected = TEXT("Towers is every(spacing), as in Towers = every(40m .. 60m)");
				const int32 AstIndex = Arg.bBraced ? INDEX_NONE : Arg.Expr;
				if (AstIndex == INDEX_NONE || ExprAt(AstIndex).Kind != EAstExpr::Call || Tree.Calls[ExprAt(AstIndex).Call].Name != TEXT("every"))
				{
					Error(Codes::WrongArgument, Arg.Pos, Expected);
					return false;
				}
				const FAstCall& Every = Tree.Calls[ExprAt(AstIndex).Call];
				TArray<const FAstArg*> Bound;
				if (!Bind(Every, { TEXT("Spacing") }, Bound))
				{
					return false;
				}
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Every.Pos, Expected);
					return false;
				}
				if (!ReadSpan(Bound[0], EDim::Length, TEXT("a tower's spacing"), Wall.TowerSpacingMin, Wall.TowerSpacingMax, nullptr))
				{
					return false;
				}
				if (Wall.TowerSpacingMin < 3.0 * Wall.Width)
				{
					Error(Codes::WrongArgument, Bound[0]->Pos, FString::Printf(TEXT("towers stand at least three of the wall's widths apart, %g m"), 3.0 * Wall.Width / 100.0));
					return false;
				}
				return true;
			}

			/** A grammar's name, or a weighted set of them in braces, as an argument. */
			bool ReadGrammars(const FAstArg& Arg, TArray<TPair<FName, double>>& OutGrammars)
			{
				const TCHAR* Expected = TEXT("Grammar is a grammar's name, or a weighted set, as in { Wall: 3, Ruin: 1 }");
				if (!Arg.bBraced)
				{
					const int32 AstIndex = ArgExpr(Arg, TEXT("Grammar"));
					if (AstIndex == INDEX_NONE)
					{
						return false;
					}
					if (ExprAt(AstIndex).Kind != EAstExpr::Name)
					{
						Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, Expected);
						return false;
					}
					OutGrammars.Emplace(FName(ExprAt(AstIndex).Text), 1.0);
					return true;
				}
				if (Arg.Items.IsEmpty())
				{
					Error(Codes::MissingArgument, Arg.Pos, TEXT("a weighted set names at least one grammar"));
					return false;
				}
				for (const FAstItem& Item : Arg.Items)
				{
					double Weight = 1.0;
					if (Item.bNil)
					{
						Error(Codes::WrongArgument, Item.Pos, Expected);
						return false;
					}
					if (Item.Value != INDEX_NONE && !ReadFixed(Item.Value, EDim::Scalar, TEXT("a weight"), Weight))
					{
						return false;
					}
					if (Weight <= 0)
					{
						Error(Codes::WrongArgument, Item.Pos, TEXT("a weight is more than 0"));
						return false;
					}
					if (OutGrammars.ContainsByPredicate([&Item](const TPair<FName, double>& Grammar) { return Grammar.Key == FName(Item.Name); }))
					{
						Error(Codes::DuplicateName, Item.Pos, FString::Printf(TEXT("%s is in the set twice"), *Item.Name));
						return false;
					}
					OutGrammars.Emplace(FName(Item.Name), Weight);
				}
				return true;
			}

			void CompileClass(const FDctStatement& Block)
			{
				FDreamCityRoadClass Class;
				Class.Name = FName(Block.Name);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("class %s takes its values in braces, as in class %s { Width = 10m; }"), *Block.Name, *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a road class holds values, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (FieldNames.Contains(Name))
					{
						CompileFieldValue(Statement, Class.Fields);
						continue;
					}
					const int32 Value = Name == TEXT("Profile") || Name == TEXT("Corners") || Name == TEXT("Gores") || Name == TEXT("Access") || Name == TEXT("Foot") || Name == TEXT("Through") || Name == TEXT("Control")
						|| Name == TEXT("BusLane") || Name == TEXT("Guides") || Name == TEXT("CentreLine") || Name == TEXT("LaneLine") || Name == TEXT("Diamonds") || Name == TEXT("JunctionPaving") || Name == TEXT("Channelize") || Name == TEXT("Humps") || Name == TEXT("Directions")
						|| Name == TEXT("NoParking") || Name == TEXT("KeepClear") || Name == TEXT("CornerPosts") ? INDEX_NONE : ExprOf(Statement, TEXT("a value"));
					double Number = 0;
					if (Name == TEXT("Width"))
					{
						if (ReadAtLeast(Value, EDim::Length, TEXT("Width"), 1.0, Number))
						{
							Class.Width = Number;
						}
					}
					else if (Name == TEXT("Access"))
					{
						const FString Word = WordOf(Statement);
						if (Word == TEXT("Controlled") || Word == TEXT("Open"))
						{
							Class.Street.bControlled = Word == TEXT("Controlled");
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Access is Controlled, a freeway's, or Open, a street's"));
						}
					}
					else if (Name == TEXT("Speed"))
					{
						// km/h.
						if (ReadAtLeast(Value, EDim::Scalar, TEXT("Speed"), 1.0, Number))
						{
							Class.Street.Speed = Number;
						}
					}
					else if (Name == TEXT("Guides"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bGuides = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Guides is true, guide lines through the junctions for the lanes turning across the oncoming, or false"));
						}
					}
					else if (Name == TEXT("Diamonds"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bDiamonds = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Diamonds is true, a diamond in each lane before a crossing it comes to, or false"));
						}
					}
					else if (Name == TEXT("JunctionPaving"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bJunctionPaving = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("JunctionPaving is true, the junctions its roads come into paved in colour, or false"));
						}
					}
					else if (Name == TEXT("Channelize"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bChannelize = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Channelize is true, what no traffic crosses of the junctions its roads come into hatched, or false"));
						}
					}
					else if (Name == TEXT("Humps"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bHumps = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Humps is true, a hump across its carriageway before each stop line, or false"));
						}
					}
					else if (Name == TEXT("Directions"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bDirections = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Directions is true, a sign before each junction its roads come into showing which way leads where, or false"));
						}
					}
					else if (Name == TEXT("CornerPosts"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bCornerPosts = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("CornerPosts is true, a row of short posts along the kerb round the corners of the junctions its roads come into, or false"));
						}
					}
					else if (Name == TEXT("NoParking"))
					{
						const FString Word = WordOf(Statement);
						static const TPair<const TCHAR*, EDreamCityNoParking> Lines[] = { { TEXT("None"), EDreamCityNoParking::None }, { TEXT("Solid"), EDreamCityNoParking::Solid },
							{ TEXT("Dashed"), EDreamCityNoParking::Dashed } };
						if (const TPair<const TCHAR*, EDreamCityNoParking>* Line = Algo::FindByPredicate(Lines, [&Word](const TPair<const TCHAR*, EDreamCityNoParking>& Each) { return Word == Each.Key; }))
						{
							Class.Street.NoParking = Line->Value;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("NoParking is Solid, an unbroken yellow line along each kerb nobody stops by; Dashed, a broken one nobody stays long by; or None"));
						}
					}
					else if (Name == TEXT("KeepClear"))
					{
						const FString Word = WordOf(Statement);
						static const TPair<const TCHAR*, EDreamCityKeepClear> Boxes[] = { { TEXT("None"), EDreamCityKeepClear::None }, { TEXT("Cross"), EDreamCityKeepClear::Cross },
							{ TEXT("Grid"), EDreamCityKeepClear::Grid } };
						if (const TPair<const TCHAR*, EDreamCityKeepClear>* Box = Algo::FindByPredicate(Boxes, [&Word](const TPair<const TCHAR*, EDreamCityKeepClear>& Each) { return Word == Each.Key; }))
						{
							Class.Street.KeepClear = Box->Value;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("KeepClear is Grid, a box in the middle of the junctions its roads come into with a yellow grid across it; Cross, one with an X across it; or None"));
						}
					}
					else if (Name == TEXT("BusLane"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bBusLane = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("BusLane is true, the lane by the kerb each way for buses alone, or false"));
						}
					}
					else if (Name == TEXT("Foot"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.Street.bFoot = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Foot is true, a way for people on foot alone, or false"));
						}
					}
					else if (Name == TEXT("Moving"))
					{
						// m/s.
						if (ReadAtLeast(Value, EDim::Scalar, TEXT("Moving"), 0.1, Number))
						{
							Class.Street.Moving = Number * 100.0;
						}
					}
					else if (Name == TEXT("Through"))
					{
						if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Bool)
						{
							Class.bThrough = ExprAt(Statement.Value).bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Through is true, a raised road that passes through the buildings along it, or false"));
						}
					}
					else if (Name == TEXT("Sidewalk") || Name == TEXT("Median") || Name == TEXT("Corner") || Name == TEXT("Crossing") || Name == TEXT("Parking"))
					{
						if (ReadAtLeast(Value, EDim::Length, *Name, 0.0, Number))
						{
							double& Field = Name == TEXT("Sidewalk") ? Class.Sidewalk : Name == TEXT("Median") ? Class.Street.Median : Name == TEXT("Corner") ? Class.Street.CornerRadius
								: Name == TEXT("Crossing") ? Class.Street.CrossingDepth : Class.Street.Parking;
							Field = Number;
						}
					}
					else if (Name == TEXT("Tactile"))
					{
						// How far in from the kerb its sidewalks' guiding strips run.
						if (ReadAtLeast(Value, EDim::Length, TEXT("Tactile"), 0.0, Number))
						{
							Class.Street.Tactile = Number;
						}
					}
					else if (Name == TEXT("EdgeLine") || Name == TEXT("BikeLane"))
					{
						// A line this far in from each kerb, a shoulder outside it; a lane for bicycles inside that.
						if (ReadAtLeast(Value, EDim::Length, *Name, 0.0, Number))
						{
							(Name == TEXT("EdgeLine") ? Class.Street.Shoulder : Class.Street.BikeLane) = Number;
						}
					}
					else if (Name == TEXT("Midblock"))
					{
						// The crossings between junctions, one every so far: 10 m apart at the least.
						if (ReadAtLeast(Value, EDim::Length, TEXT("Midblock"), 1000.0, Number))
						{
							Class.Street.Midblock = Number;
						}
					}
					else if (Name == TEXT("Clearance"))
					{
						// How far past its sidewalks the lots keep from a raised road of the class.
						if (ReadAtLeast(Value, EDim::Length, TEXT("Clearance"), 0.0, Number))
						{
							Class.Clearance = Number;
						}
					}
					else if (Name == TEXT("Piers"))
					{
						// How far apart the piers of a raised road of the class stand: 0 for none.
						if (ReadAtLeast(Value, EDim::Length, TEXT("Piers"), 0.0, Number))
						{
							if (Number > 0 && Number < 500.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Piers is how far apart a raised road's piers stand, 5m or more, or 0 for none"));
							}
							else
							{
								Class.Street.PierSpacing = Number;
							}
						}
					}
					else if (Name == TEXT("Lanes"))
					{
						ReadLanes(Value, Class.Street);
					}
					else if (Name == TEXT("Priority"))
					{
						int64 Rank = 0;
						if (ReadWhole(Value, TEXT("Priority"), 0, Rank, TNumericLimits<int32>::Max()))
						{
							Class.Street.Rank = static_cast<int32>(Rank);
						}
					}
					else if (Name == TEXT("Profile"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Profile is the name of a street profile, as in Profile = Road_City"));
						}
						else
						{
							Class.Profile = FName(Word);
							Class.ProfileLine = Statement.ValuePos.Line;
							Class.ProfileColumn = Statement.ValuePos.Column;
						}
					}
					else if (Name == TEXT("Corners"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Corners is the name of a corner profile, as in Corners = Corner_City"));
						}
						else
						{
							Class.Corners = FName(Word);
							Class.CornersLine = Statement.ValuePos.Line;
							Class.CornersColumn = Statement.ValuePos.Column;
						}
					}
					else if (Name == TEXT("Gores"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Gores is the name of a gore profile, as in Gores = Gore_City"));
						}
						else
						{
							Class.Gores = FName(Word);
							Class.GoresLine = Statement.ValuePos.Line;
							Class.GoresColumn = Statement.ValuePos.Column;
						}
					}
					else if (Name == TEXT("Control"))
					{
						ReadControl(Statement, Class.Street.Control);
					}
					else if (Name == TEXT("CentreLine"))
					{
						const FString Word = WordOf(Statement);
						static const TPair<const TCHAR*, EDreamCityCentreLine> Lines[] = { { TEXT("White"), EDreamCityCentreLine::White }, { TEXT("Yellow"), EDreamCityCentreLine::Yellow },
							{ TEXT("DoubleYellow"), EDreamCityCentreLine::DoubleYellow }, { TEXT("Dashed"), EDreamCityCentreLine::Dashed } };
						if (const TPair<const TCHAR*, EDreamCityCentreLine>* Line = Algo::FindByPredicate(Lines, [&Word](const TPair<const TCHAR*, EDreamCityCentreLine>& Each) { return Word == Each.Key; }))
						{
							Class.Street.CentreLine = Line->Value;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("CentreLine is White, one unbroken line; Yellow, one nobody overtakes across; DoubleYellow, two of those; or Dashed, a white line broken into dashes"));
						}
					}
					else if (Name == TEXT("LaneLine"))
					{
						const FString Word = WordOf(Statement);
						if (Word == TEXT("Solid") || Word == TEXT("Dashed"))
						{
							Class.Street.LaneLine = Word == TEXT("Dashed") ? EDreamCityLaneLine::Dashed : EDreamCityLaneLine::Solid;
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("LaneLine is Solid, the lines between lanes unbroken, or Dashed, broken but for the last 30 m before a stop line"));
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a road class has no %s; it takes Width, Sidewalk, Lanes, Median, Corner, Crossing, Parking, Piers, Clearance, Through, Priority, Access, Speed, Control, BusLane, Guides, Midblock, Foot, Moving, CentreLine, LaneLine, EdgeLine, BikeLane, Diamonds, JunctionPaving, Channelize, Tactile, Humps, Directions, NoParking, KeepClear, CornerPosts, Profile, Corners, Gores and the city's fields"), *Name));
					}
				}
				// What moves people is a way on foot.
				if (Class.Street.Moving > 0.0 && !Class.Street.bFoot)
				{
					const FDctStatement* At = nullptr;
					for (const int32 Child : Block.Children)
					{
						At = StatementAt(Child).Name == TEXT("Moving") ? &StatementAt(Child) : At;
					}
					Error(Codes::WrongArgument, At ? At->ValuePos : Block.NamePos, FString::Printf(TEXT("class %s moves people on foot, an escalator: it says Foot = true too"), *Block.Name));
				}
				// Parking is by the kerbs, inside the carriageway: each lane beside it keeps 2 m at least.
				if (Given.Contains(TEXT("Parking")) && Class.Street.Parking > 0)
				{
					const int32 Lanes = Class.Street.ForwardLanes + Class.Street.BackwardLanes;
					const double Room = Class.Width - Class.Street.Median - 2.0 * Class.Street.Parking;
					if (Room < 200.0 * FMath::Max(Lanes, 1))
					{
						const FDctStatement* At = nullptr;
						for (const int32 Child : Block.Children)
						{
							At = StatementAt(Child).Name == TEXT("Parking") ? &StatementAt(Child) : At;
						}
						Error(Codes::WrongArgument, At ? At->ValuePos : Block.NamePos, FString::Printf(TEXT("Parking on both sides of class %s leaves its %d lanes %.0f cm in all; each lane keeps 2m at least"),
							*Block.Name, Lanes, FMath::Max(Room, 0.0)));
					}
				}
				if (Given.Contains(TEXT("Clearance")))
				{
					ClearanceSaid.Add(Class.Name);
				}
				City->Classes.Add(MoveTemp(Class));
			}

			bool ReadAtLeast(const int32 AstIndex, const EDim Want, const TCHAR* What, const double Low, double& OutValue)
			{
				double Value = 0;
				if (!ReadFixed(AstIndex, Want, What, Value))
				{
					return false;
				}
				if (Value < Low)
				{
					Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, Low > 0 ? FString::Printf(TEXT("%s is more than nothing"), What) : FString::Printf(TEXT("%s is not negative"), What));
					return false;
				}
				OutValue = Value;
				return true;
			}

			/** Lanes = 4, split between the two directions, the extra one forward; or Lanes = (forward, backward). */
			void ReadLanes(const int32 AstIndex, FDreamCityStreetClass& Street)
			{
				if (AstIndex == INDEX_NONE)
				{
					return;
				}
				const FAstExpr& Expr = ExprAt(AstIndex);
				if (Expr.Kind == EAstExpr::Tuple)
				{
					int64 Forward = 0;
					int64 Backward = 0;
					if (Expr.Children.Num() != 2)
					{
						Error(Codes::WrongArgument, Expr.Pos, TEXT("Lanes is a count, or (forward, backward)"));
						return;
					}
					if (ReadWhole(Expr.Children[0], TEXT("Lanes"), 0, Forward, TNumericLimits<int32>::Max())
						&& ReadWhole(Expr.Children[1], TEXT("Lanes"), 0, Backward, TNumericLimits<int32>::Max()))
					{
						if (Forward + Backward == 0)
						{
							Error(Codes::WrongArgument, Expr.Pos, TEXT("a road has at least one lane"));
							return;
						}
						if (Forward + Backward > TNumericLimits<int32>::Max())
						{
							Error(Codes::WrongArgument, Expr.Pos, TEXT("the total number of lanes is at most 2147483647"));
							return;
						}
						Street.ForwardLanes = static_cast<int32>(Forward);
						Street.BackwardLanes = static_cast<int32>(Backward);
					}
					return;
				}
				int64 Count = 0;
				if (ReadWhole(AstIndex, TEXT("Lanes"), 1, Count, TNumericLimits<int32>::Max()))
				{
					Street.ForwardLanes = static_cast<int32>((Count + 1) / 2);
					Street.BackwardLanes = static_cast<int32>(Count / 2);
				}
			}

			/**
			 * The network's refinements, in the order written. Fuse's Tolerance applies when the roads are fused, before
			 * any of them; its MinAngle runs where Fuse stands.
			 */
			void CompilePipeline(const FDctStatement& Block)
			{
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Call)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a pipeline holds operators, as in Fuse(Tolerance = 50cm);, not %s"), *Describe(Statement)));
						continue;
					}
					const FAstCall& Call = Tree.Calls[Statement.Call];
					TArray<const FAstArg*> Bound;
					FDreamCityPipelineStep Step;
					if (Call.Name == TEXT("Fuse"))
					{
						if (!Bind(Call, { TEXT("Tolerance"), TEXT("MinAngle") }, Bound))
						{
							continue;
						}
						double Tolerance = 0;
						if (Bound[0] && ReadBetween(Bound[0], EDim::Length, TEXT("Tolerance"), 0.0, TNumericLimits<double>::Max(), Tolerance))
						{
							City->FuseTolerance = Tolerance;
						}
						double MinAngle = 0;
						if (Bound[1] && ReadBetween(Bound[1], EDim::Angle, TEXT("MinAngle"), 0.0, 90.0, MinAngle))
						{
							Step.Op = EDreamCityPipelineOp::MinAngle;
							Step.MinAngle = FMath::DegreesToRadians(MinAngle);
							City->Pipeline.Steps.Add(Step);
						}
					}
					else if (Call.Name == TEXT("RemoveLeaves"))
					{
						if (!Bind(Call, { TEXT("MinLength"), TEXT("Recursive") }, Bound)
							|| (Bound[0] && !ReadBetween(Bound[0], EDim::Length, TEXT("MinLength"), 0.0, TNumericLimits<double>::Max(), Step.MinLength))
							|| (Bound[1] && !ReadBool(Bound[1], TEXT("Recursive"), Step.bRecursive)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::RemoveLeaves;
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Spanning"))
					{
						if (!Bind(Call, { TEXT("Keep") }, Bound) || (Bound[0] && !ReadClasses(*Bound[0], TEXT("Keep"), Step.Keep)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Spanning;
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Thin"))
					{
						if (!Bind(Call, { TEXT("Method") }, Bound) || (Bound[0] && ReadWord(Bound[0], { TEXT("Gabriel") }, TEXT("Method")) == INDEX_NONE))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Thin;
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Straighten"))
					{
						double MaxTurn = FMath::RadiansToDegrees(Step.MaxTurn);
						if (!Bind(Call, { TEXT("MaxTurn"), TEXT("Damping") }, Bound)
							|| (Bound[0] && !ReadBetween(Bound[0], EDim::Angle, TEXT("MaxTurn"), 0.0, 45.0, MaxTurn))
							|| (Bound[1] && !ReadBetween(Bound[1], EDim::Scalar, TEXT("Damping"), 0.0, 1.0, Step.Damping)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Straighten;
						Step.MaxTurn = FMath::DegreesToRadians(MaxTurn);
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Smooth"))
					{
						int64 Iterations = Step.Iterations;
						if (!Bind(Call, { TEXT("Iterations"), TEXT("Strength") }, Bound)
							|| (Bound[0] && !ReadWhole(ArgExpr(*Bound[0], TEXT("Iterations")), TEXT("Iterations"), 1, Iterations))
							|| (Bound[1] && !ReadBetween(Bound[1], EDim::Scalar, TEXT("Strength"), 0.0, 1.0, Step.Strength)))
						{
							continue;
						}
						if (Iterations > 100)
						{
							Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("Iterations is at most 100"));
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Smooth;
						Step.Iterations = static_cast<int32>(Iterations);
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("JunctionSpacing"))
					{
						if (!Bind(Call, { TEXT("Min"), TEXT("Hand") }, Bound) || (Bound[1] && !ReadBool(Bound[1], TEXT("Hand"), Step.bHand)))
						{
							continue;
						}
						if (!Bound[0])
						{
							Error(Codes::MissingArgument, Call.Pos, TEXT("JunctionSpacing() needs the least distance between two junctions, as in JunctionSpacing(Min = 25m)"));
							continue;
						}
						if (!ReadBetween(Bound[0], EDim::Length, TEXT("Min"), 0.0, TNumericLimits<double>::Max(), Step.MinSpacing))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::JunctionSpacing;
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Realign"))
					{
						double MinAngle = 30.0;
						if (!Bind(Call, { TEXT("MinAngle"), TEXT("Reach"), TEXT("Hand") }, Bound)
							|| (Bound[0] && !ReadBetween(Bound[0], EDim::Angle, TEXT("MinAngle"), 0.0, 90.0, MinAngle))
							|| (Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Reach"), 1.0, TNumericLimits<double>::Max(), Step.Reach))
							|| (Bound[2] && !ReadBool(Bound[2], TEXT("Hand"), Step.bHand)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Realign;
						Step.MinAngle = FMath::DegreesToRadians(MinAngle);
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("Conform"))
					{
						Step = DreamCity::DefaultConform();
						double MinAngle = FMath::RadiansToDegrees(Step.MinAngle);
						double MaxTurn = FMath::RadiansToDegrees(Step.MaxTurn);
						if (!Bind(Call, { TEXT("MinAngle"), TEXT("MaxTurn"), TEXT("Reach"), TEXT("Clearance"), TEXT("Stub") }, Bound)
							|| (Bound[0] && !ReadBetween(Bound[0], EDim::Angle, TEXT("MinAngle"), 0.0, 90.0, MinAngle))
							|| (Bound[1] && !ReadBetween(Bound[1], EDim::Angle, TEXT("MaxTurn"), 0.0, 45.0, MaxTurn))
							|| (Bound[2] && !ReadBetween(Bound[2], EDim::Length, TEXT("Reach"), 1.0, TNumericLimits<double>::Max(), Step.Reach))
							|| (Bound[3] && !ReadBetween(Bound[3], EDim::Length, TEXT("Clearance"), 0.0, TNumericLimits<double>::Max(), Step.Clearance))
							|| (Bound[4] && !ReadBetween(Bound[4], EDim::Length, TEXT("Stub"), 0.0, TNumericLimits<double>::Max(), Step.MinLength)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::Conform;
						Step.MinAngle = FMath::DegreesToRadians(MinAngle);
						Step.MaxTurn = FMath::DegreesToRadians(MaxTurn);
						City->Pipeline.Steps.Add(Step);
					}
					else if (Call.Name == TEXT("JunctionRoom"))
					{
						if (!Bind(Call, { TEXT("Slack"), TEXT("Hand") }, Bound) || (Bound[0] && !ReadBetween(Bound[0], EDim::Length, TEXT("Slack"), 0.0, TNumericLimits<double>::Max(), Step.Slack))
							|| (Bound[1] && !ReadBool(Bound[1], TEXT("Hand"), Step.bHand)))
						{
							continue;
						}
						Step.Op = EDreamCityPipelineOp::JunctionRoom;
						City->Pipeline.Steps.Add(Step);
					}
					else
					{
						Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown pipeline operator %s(): the operators are Fuse, RemoveLeaves, Spanning, Thin, Straighten, Smooth, JunctionSpacing, Realign, Conform and JunctionRoom"), *Call.Name));
					}
				}
			}

			/** A road class's name, or several in braces, as water's Bridges are. */
			bool ReadClasses(const FAstArg& Arg, const TCHAR* What, TArray<FName>& OutClasses)
			{
				const FString Expected = FString::Printf(TEXT("%s is a road class, or several in braces, as in %s = { Arterial, Collector }"), What, What);
				TArray<TPair<FString, FSourcePos>> Names;
				if (Arg.bBraced)
				{
					for (const FAstItem& Item : Arg.Items)
					{
						if (Item.Value != INDEX_NONE || Item.bNil)
						{
							Error(Codes::WrongArgument, Item.Pos, Expected);
							return false;
						}
						Names.Emplace(Item.Name, Item.Pos);
					}
				}
				else
				{
					const int32 AstIndex = ArgExpr(Arg, What);
					if (AstIndex == INDEX_NONE)
					{
						return false;
					}
					if (ExprAt(AstIndex).Kind != EAstExpr::Name)
					{
						Error(Codes::WrongArgument, ExprAt(AstIndex).Pos, Expected);
						return false;
					}
					Names.Emplace(ExprAt(AstIndex).Text, ExprAt(AstIndex).Pos);
				}
				for (const TPair<FString, FSourcePos>& Name : Names)
				{
					if (!ClassNames.Contains(Name.Key))
					{
						Error(Codes::UnknownName, Name.Value, FString::Printf(TEXT("no road class %s; the network declares %s"), *Name.Key, *KnownClasses()));
						return false;
					}
					OutClasses.AddUnique(FName(Name.Key));
				}
				return true;
			}

			// -------------------------------------------------------------- decks

			void CompileDeck(const FDctStatement& Block)
			{
				FDreamCityDeckDefinition Deck;
				Deck.Name = FName(Block.Name);
				Deck.Position = PositionOf(Block.Pos);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("deck %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a deck holds Area, Height and Spacing, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Area"))
					{
						FShape Shape;
						if (ReadShape(Statement, EShapeUse::Area, Shape))
						{
							Deck.BaseZ = TNumericLimits<double>::Max();
							for (const FVector& Point : Shape.Splines[0].Points)
							{
								Deck.Outline.Add(FVector2D(Point));
								Deck.BaseZ = FMath::Min(Deck.BaseZ, Point.Z);
							}
						}
					}
					else if (Name == TEXT("Height"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Height"), 1.0, Deck.Height);
					}
					else if (Name == TEXT("Spacing"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Spacing"), 100.0, Deck.Spacing);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a deck has no %s; it takes Area, Height and Spacing"), *Name));
					}
				}
				if (!Given.Contains(TEXT("Area")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("deck %s needs an Area, as in Area = rect(Size = (60m, 40m), Center = (0m, 0m));"), *Block.Name));
				}
				if (Deck.Outline.IsEmpty())
				{
					Deck.BaseZ = 0;
				}
				City->Decks.Add(MoveTemp(Deck));
			}

			/**
			 * skybridge Name { From = (x, y); To = (x, y); Floor; FloorHeight; Width; }: a bridge drawn by hand between the two
			 * buildings whose lots hold its ends (DreamCity::PlaceDrawnSkybridges).
			 */
			void CompileSkybridge(const FDctStatement& Block)
			{
				FDreamCitySkybridgeDefinition Bridge;
				Bridge.Name = FName(Block.Name);
				Bridge.Position = PositionOf(Block.Pos);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("skybridge %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a skybridge holds From, To, Floor, FloorHeight, Width and Profile, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					FVector Point = FVector::ZeroVector;
					int64 Floor = 0;
					if (Name == TEXT("From") || Name == TEXT("To"))
					{
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), *Name, Point))
						{
							(Name == TEXT("From") ? Bridge.From : Bridge.To) = FVector2D(Point);
						}
					}
					else if (Name == TEXT("Floor"))
					{
						if (ReadWhole(ExprOf(Statement, TEXT("a whole number")), TEXT("Floor"), 1, Floor, 200))
						{
							Bridge.Floor = static_cast<int32>(Floor);
						}
					}
					else if (Name == TEXT("FloorHeight"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("FloorHeight"), 200.0, Bridge.FloorHeight);
					}
					else if (Name == TEXT("Width"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Width"), 100.0, Bridge.Width);
					}
					else if (Name == TEXT("Profile"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a skybridge's Profile is the name of a street profile, as in Profile = BridgeWalk;"));
						}
						Bridge.Profile = Word.IsEmpty() ? NAME_None : FName(Word);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a skybridge has no %s; it takes From, To, Floor, FloorHeight, Width and Profile"), *Name));
					}
				}
				for (const TCHAR* Needed : { TEXT("From"), TEXT("To") })
				{
					if (!Given.Contains(Needed))
					{
						Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("skybridge %s needs %s, a point in a building's lot, as in %s = (40m, -12m);"), *Block.Name, Needed, Needed));
					}
				}
				City->Skybridges.Add(MoveTemp(Bridge));
			}

			// -------------------------------------------------------------- megastructures

			/**
			 * megastructure Name { Footprint; Podium; Arch; Grammar; Towers = towers(Count, Size, Height, Grammar) | none; Stairs;
			 * Entrances; Use; }: a deck of its name, Podium over the ground, the podium's roof; the podium, landmark Name/podium,
			 * under it and arching Arch over the streets under it; its towers, landmarks Name/tower/k, standing on the deck; and
			 * its stairs, ways on foot of the Stairs class from the sidewalks up onto the deck, Name/stair/k, on a level of their
			 * own above every other (DreamCityMegastructures.h).
			 */
			void CompileMegastructure(const FDctStatement& Block)
			{
				FDreamCityMegastructureSpec Spec;
				FDreamCityLandmark Podium;
				Podium.Name = FName(Block.Name + TEXT("/podium"));
				Podium.Position = PositionOf(Block.Pos);
				Podium.Arch = 800.0;
				Podium.bUnderDeck = true;
				TArray<TPair<FName, double>> TowerGrammars;
				int32 TowerHeight = INDEX_NONE;
				FName StairsName;
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("megastructure %s takes its values in braces"), *Block.Name));
				}
				const TCHAR* const Takes = TEXT("Footprint, Podium, Arch, Grammar, Towers, Stairs, Entrances and Use");
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a megastructure holds %s, not %s"), Takes, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Footprint"))
					{
						FShape Shape;
						if (ReadShape(Statement, EShapeUse::Area, Shape))
						{
							Spec.BaseZ = TNumericLimits<double>::Max();
							for (const FVector& Point : Shape.Splines[0].Points)
							{
								Spec.Footprint.Add(FVector2D(Point));
								Spec.BaseZ = FMath::Min(Spec.BaseZ, Point.Z);
							}
						}
					}
					else if (Name == TEXT("Podium"))
					{
						double Height = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Podium"), 600.0, Height))
						{
							if (Height > 8000.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a megastructure's Podium is how high its roof stands, from 6m to 80m"));
							}
							else
							{
								Spec.Podium = Height;
							}
						}
					}
					else if (Name == TEXT("Arch"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Arch"), 300.0, Podium.Arch);
					}
					else if (Name == TEXT("Grammar"))
					{
						CompileGrammar(Statement, Podium.Grammars);
						Podium.GrammarPosition = PositionOf(Statement.Pos);
					}
					else if (Name == TEXT("Towers"))
					{
						if (WordOf(Statement) == TEXT("none"))
						{
							continue;
						}
						const FAstCall* Call = CallOf(Statement);
						TArray<const FAstArg*> Bound;
						if (!Call || Call->Name != TEXT("towers"))
						{
							Error(Codes::WrongArgument, Call ? Call->Pos : Statement.ValuePos, TEXT("Towers is towers(Count = 2, Size = 24m..32m, Height = 60m..120m, Grammar = Office), or none"));
							continue;
						}
						if (!Bind(*Call, { TEXT("Count"), TEXT("Size"), TEXT("Height"), TEXT("Grammar") }, Bound))
						{
							continue;
						}
						Spec.Towers = 2;
						if (Bound[0])
						{
							int64 Count = 0;
							if (ReadWhole(ArgExpr(*Bound[0], TEXT("Count")), TEXT("Count"), 1, Count, 20))
							{
								Spec.Towers = static_cast<int32>(Count);
							}
						}
						if (Bound[1] && !ReadSpan(Bound[1], EDim::Length, TEXT("Size"), Spec.MinSize, Spec.MaxSize, nullptr))
						{
							continue;
						}
						if (Spec.MinSize < 800.0)
						{
							Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("a tower is 8m wide or more"));
						}
						if (Bound[2])
						{
							FAllowed Allowed;
							Allowed.bPlace = true;
							Allowed.bLot = true;
							Allowed.bRandom = true;
							Allowed.Where = HeightAllows;
							const int32 Value = ArgExpr(*Bound[2], TEXT("Height"));
							TowerHeight = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Length, TEXT("Height"));
						}
						if (Bound[3])
						{
							const int32 Value = ArgExpr(*Bound[3], TEXT("Grammar"));
							if (Value != INDEX_NONE && ExprAt(Value).Kind == EAstExpr::Name)
							{
								TowerGrammars.Emplace(FName(ExprAt(Value).Text), 1.0);
							}
							else if (Value != INDEX_NONE)
							{
								Error(Codes::WrongArgument, ExprAt(Value).Pos, TEXT("a tower's Grammar is a grammar's name"));
							}
						}
					}
					else if (Name == TEXT("Stairs"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Stairs is the class of its stairs, a way on foot, as in Stairs = Stair"));
						}
						StairsName = FName(Word);
					}
					else if (Name == TEXT("Entrances"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Entrances"), 2000.0, Spec.Entrances);
					}
					else if (Name == TEXT("Use"))
					{
						const FString Word = Statement.bSet ? FString() : WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a megastructure's Use is what its podium is for, a word, as in Use = Shop"));
						}
						else
						{
							Podium.Use = FName(Word);
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a megastructure has no %s; it takes %s"), *Name, Takes));
					}
				}
				const FSourcePos& At = Block.Name.IsEmpty() ? Block.Pos : Block.NamePos;
				if (Spec.Footprint.Num() < 3)
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("megastructure %s needs a Footprint, as in Footprint = rect(Size = (160m, 120m), Center = (0m, 0m));"), *Block.Name));
					return;
				}
				if (Podium.Arch + LeastPiece + DeckSlab > Spec.Podium)
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("megastructure %s arches %.1f m over its streets under a roof %.1f m up: its Podium stands 3.3 m over its Arch at least"),
						*Block.Name, Podium.Arch / 100.0, Spec.Podium / 100.0));
					return;
				}
				const FDreamCityRoadClass* Stairs = nullptr;
				if (!StairsName.IsNone())
				{
					Stairs = City->Classes.FindByPredicate([StairsName](const FDreamCityRoadClass& Class) { return Class.Name == StairsName; });
					if (!Stairs || !Stairs->Street.bFoot)
					{
						Error(Codes::WrongArgument, At, FString::Printf(TEXT("megastructure %s: its Stairs are ways on foot: a class %s that says Foot = true"), *Block.Name, *StairsName.ToString()));
						return;
					}
					Spec.StairWidth = Stairs->Width;
				}

				// Its roof, a deck; the podium under it; the towers on it.
				FDreamCityDeckDefinition Deck;
				Deck.Name = FName(Block.Name);
				Deck.Outline = Spec.Footprint;
				Deck.BaseZ = Spec.BaseZ;
				Deck.Height = Spec.Podium;
				Deck.Position = PositionOf(Block.Pos);
				City->Decks.Add(MoveTemp(Deck));
				Podium.Footprint = Spec.Footprint;
				Podium.BaseZ = Spec.BaseZ;
				Spec.Seed = DreamCity::SeedFor(static_cast<uint64>(City->Seed), FString(TEXT("megastructure/")) + Block.Name);
				// Its stairs stand on a level above every road's; they are laid once the streets are, the fills' too (below).
				int32 Level = 0;
				for (const FDreamCityRoad& Road : City->Roads)
				{
					Level = FMath::Max(Level, Road.Layer);
				}
				Spec.Kerb = City->Kerb;
				FDreamCityMegastructurePlan Plan;
				FString Why;
				if (!DreamCity::MakeMegastructure(Spec, Plan, Why))
				{
					Error(Codes::WrongArgument, At, FString::Printf(TEXT("megastructure %s: %s"), *Block.Name, *Why));
					return;
				}
				for (int32 Index = 0; Index < Plan.Towers.Num(); ++Index)
				{
					FDreamCityLandmark& Tower = City->Landmarks.AddDefaulted_GetRef();
					Tower.Name = FName(FString::Printf(TEXT("%s/tower/%d"), *Block.Name, Index));
					Tower.Position = PositionOf(Block.Pos);
					Tower.Footprint = Plan.Towers[Index];
					Tower.BaseZ = Spec.BaseZ;
					Tower.Grammars = TowerGrammars.IsEmpty() ? Podium.Grammars : TowerGrammars;
					Tower.GrammarPosition = Podium.GrammarPosition;
					Tower.Height = TowerHeight;
				}
				if (Plan.Towers.Num() < Spec.Towers)
				{
					Warning(Codes::WrongArgument, At, FString::Printf(TEXT("megastructure %s has room on its roof for %d of its %d towers"), *Block.Name, Plan.Towers.Num(), Spec.Towers));
				}
				City->Landmarks.Add(MoveTemp(Podium));

				// Its stairs, on a level of their own above every other: laid by the city once every street is, those its districts'
				// fills lay too -- a megastructure stands along a grid's streets as often as along drawn ones -- each said where the
				// megastructure is, as many as its edges could hold.
				if (Stairs)
				{
					FDreamCityMegastructureStairs& Asked = City->MegastructureStairs.AddDefaulted_GetRef();
					Asked.Name = Block.Name;
					Asked.Spec = Spec;
					Asked.Class = Stairs->Name;
					Asked.Sidewalk = Stairs->Sidewalk;
					Asked.Layer = Level + 1;
					int32 Most = 0;
					for (int32 Edge = 0; Edge < Spec.Footprint.Num(); ++Edge)
					{
						Most += FMath::FloorToInt32(FVector2D::Distance(Spec.Footprint[Edge], Spec.Footprint[(Edge + 1) % Spec.Footprint.Num()]) / Spec.Entrances) + 1;
					}
					for (int32 Index = 0; Index < Most; ++Index)
					{
						const FGuid Source = DreamCity::MegastructureStairSource(Block.Name, Index);
						City->DrawnAt.Add(Source, PositionOf(Block.Pos));
						City->DrawnNames.Add(Source, FString::Printf(TEXT("%s/stair/%d"), *Block.Name, Index));
					}
				}
			}

			/** Yard = Name, one yard grammar by name, or none. */
			void ReadYard(const FDctStatement& Statement, FName& OutYard, FDreamCitySourcePosition& OutPosition)
			{
				const FString Word = WordOf(Statement);
				if (Word.IsEmpty() || (!FChar::IsUpper(Word[0]) && Word != TEXT("none")))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Yard is the name of a yard grammar, as in Yard = Gardens, or none"));
					return;
				}
				OutYard = Word == TEXT("none") ? NAME_None : FName(Word);
				OutPosition = PositionOf(Statement.Pos);
			}

			// -------------------------------------------------------------- anchors

			/** anchor Name { At = (x, y); | Landmark = L; | Lot = A; | Street = S; Near = (x, y); Offset; Facing; Tags; Tolerance; } */
			void CompileAnchor(const FDctStatement& Block)
			{
				if (Block.Name.IsEmpty())
				{
					return;
				}
				FDreamCityAnchorDefinition Anchor;
				Anchor.Id = FName(Block.Name);
				Anchor.Position = PositionOf(Block.Pos);
				const TCHAR* const Usage = TEXT("an anchor is bound by At = (x, y), Landmark = <landmark>, Lot = <anchor>, Street = <road> with Near = (x, y) or Gate = <wall>, Near = (x, y) if it has more than one, and takes Offset, Facing, Tags and Tolerance");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("anchor %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				int32 Bound = 0;
				bool bNear = false;
				FString Facing;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s, not %s"), Usage, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("At") || Name == TEXT("Near"))
					{
						FVector Point;
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), *Name, Point))
						{
							Anchor.At = FVector2D(Point);
						}
						if (Name == TEXT("At"))
						{
							Anchor.Kind = EDreamCityAnchorKind::Lot;
							++Bound;
						}
						bNear = bNear || Name == TEXT("Near");
					}
					else if (Name == TEXT("Landmark") || Name == TEXT("Lot") || Name == TEXT("Street") || Name == TEXT("Gate"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("an anchor's %s is a name, as in %s = Plaza"), *Name, *Name));
							continue;
						}
						Anchor.Of = FName(Word);
						Anchor.Kind = Name == TEXT("Landmark") ? EDreamCityAnchorKind::Landmark : Name == TEXT("Lot") ? EDreamCityAnchorKind::Shared
							: Name == TEXT("Gate") ? EDreamCityAnchorKind::Gate : EDreamCityAnchorKind::Street;
						++Bound;
						if (Anchor.Kind == EDreamCityAnchorKind::Shared && !AnchorNames.Contains(Word))
						{
							Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("the city has no anchor %s to share a lot with"), *Word));
						}
						else if (Anchor.Kind == EDreamCityAnchorKind::Shared && Word == Block.Name)
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("an anchor shares the lot of another anchor, not its own"));
						}
						else if (Anchor.Kind == EDreamCityAnchorKind::Street && !RoadNames.Contains(Word))
						{
							Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("the city's network has no road %s"), *Word));
						}
						else if (Anchor.Kind == EDreamCityAnchorKind::Gate && !RoadNames.Contains(Word))
						{
							Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("the city's network has no wall %s"), *Word));
						}
					}
					else if (Name == TEXT("Offset"))
					{
						FVector Point;
						if (ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("Offset"), Point))
						{
							Anchor.Offset = Point;
						}
					}
					else if (Name == TEXT("Facing"))
					{
						const FAstCall* Toward = CallOf(Statement);
						if (Toward && Toward->Name == TEXT("toward") && Toward->Args.Num() == 1 && Toward->Args[0].Name.IsEmpty() && !Toward->Args[0].bBraced
							&& ExprAt(Toward->Args[0].Expr).Kind == EAstExpr::Name)
						{
							Facing = ExprAt(Toward->Args[0].Expr).Text;
							Anchor.FacingTarget = FName(Facing);
							if (!AnchorNames.Contains(Facing))
							{
								Error(Codes::UnknownName, Toward->Args[0].Pos, FString::Printf(TEXT("the city has no anchor %s to face"), *Facing));
							}
							else if (Facing == Block.Name)
							{
								Error(Codes::WrongArgument, Toward->Args[0].Pos, TEXT("an anchor faces another anchor, not itself"));
							}
						}
						else
						{
							double Yaw = 0;
							if (ReadFixed(ExprOf(Statement, TEXT("an angle")), EDim::Angle, TEXT("Facing"), Yaw))
							{
								Anchor.Yaw = Yaw;
							}
						}
					}
					else if (Name == TEXT("Tags"))
					{
						const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
						TArray<int32> Items;
						if (Value && (Value->Kind == EAstExpr::Name || Value->Kind == EAstExpr::String))
						{
							Items.Add(Statement.Value);
						}
						else if (Value && Value->Kind == EAstExpr::Tuple)
						{
							Items = Value->Children;
						}
						for (const int32 Item : Items)
						{
							const FAstExpr& Each = ExprAt(Item);
							if ((Each.Kind == EAstExpr::Name || Each.Kind == EAstExpr::String) && !Each.Text.TrimStartAndEnd().IsEmpty())
							{
								Anchor.Tags.AddUnique(FName(Each.Text));
							}
							else
							{
								Error(Codes::WrongArgument, Each.Pos, TEXT("an anchor's Tags are words, as in Tags = (Story, Shop)"));
							}
						}
						if (Items.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("an anchor's Tags are words, as in Tags = (Story, Shop)"));
						}
					}
					else if (Name == TEXT("Tolerance"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Tolerance"), 0.0, Anchor.Tolerance);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("an anchor has no %s: %s"), *Name, Usage));
					}
				}
				if (Bound != 1)
				{
					Error(Bound == 0 ? Codes::MissingArgument : Codes::WrongArgument, Block.Pos, FString::Printf(TEXT("anchor %s is bound one way: %s"), *Block.Name, Usage));
				}
				if (Anchor.Kind == EDreamCityAnchorKind::Street ? !bNear : bNear && Anchor.Kind != EDreamCityAnchorKind::Gate)
				{
					Error(Anchor.Kind == EDreamCityAnchorKind::Street ? Codes::MissingArgument : Codes::UnknownArgument, Block.Pos,
						FString::Printf(TEXT("anchor %s: a street's anchor says Near = (x, y), where along the street it stands, a gate's may say which of its wall's gates, and no other does"), *Block.Name));
				}
				Anchor.bNear = bNear;
				// What it says, as one number: written anew, it stands where it says now, not held to where it stood.
				const FString Said = FString::Printf(TEXT("%d|%.3f|%.3f|%s|%.3f|%.3f|%.3f|%s|%.6f"), static_cast<int32>(Anchor.Kind), Anchor.At.X, Anchor.At.Y, *Anchor.Of.ToString(),
					Anchor.Offset.X, Anchor.Offset.Y, Anchor.Offset.Z, *Anchor.FacingTarget.ToString(), Anchor.Yaw);
				Anchor.Definition = FXxHash64::HashBuffer(*Said, Said.Len() * sizeof(TCHAR)).Hash;
				City->Anchors.Add(MoveTemp(Anchor));
			}

			/** The anchor a reserve or a sightline names, said by its property Name: its name, or empty where it names none the
			 *  city has. */
			FString AnchorOf(const FDctStatement& Statement, const TCHAR* Of)
			{
				const FString Word = WordOf(Statement);
				if (Word.IsEmpty())
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s's %s is an anchor's name, as in %s = RIN_WINDOW"), Of, *Statement.Name, *Statement.Name));
					return FString();
				}
				if (!AnchorNames.Contains(Word))
				{
					Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("the city has no anchor %s"), *Word));
					return FString();
				}
				return Word;
			}

			/** reserve Name { Anchor = A; Height; Level = "/Game/..."; Offset; Facing; Outline = rect(Size, Center); } */
			void CompileReserve(const FDctStatement& Block)
			{
				if (Block.Name.IsEmpty())
				{
					return;
				}
				FDreamCityReserveDefinition Reserve;
				Reserve.Id = FName(Block.Name);
				Reserve.Position = PositionOf(Block.Pos);
				const TCHAR* const Usage = TEXT("a reserve names its Anchor, and takes Height, Level, Offset, Facing and Outline");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("reserve %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s, not %s"), Usage, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Anchor"))
					{
						Reserve.Anchor = FName(AnchorOf(Statement, TEXT("a reserve")));
					}
					else if (Name == TEXT("Height"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Height"), 0.0, Reserve.Height);
					}
					else if (Name == TEXT("Level"))
					{
						const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
						if (Value && Value->Kind == EAstExpr::String && Value->Text.StartsWith(TEXT("/")))
						{
							Reserve.Level = Value->Text.TrimStartAndEnd();
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a reserve's Level is a level's package, as in Level = \"/Game/Levels/LI_Apartment\""));
						}
					}
					else if (Name == TEXT("Offset"))
					{
						ReadPoint(ExprOf(Statement, TEXT("a point")), TEXT("Offset"), Reserve.Offset);
					}
					else if (Name == TEXT("Facing"))
					{
						ReadFixed(ExprOf(Statement, TEXT("an angle")), EDim::Angle, TEXT("Facing"), Reserve.Yaw);
					}
					else if (Name == TEXT("Outline"))
					{
						const FAstCall* Rect = CallOf(Statement);
						TArray<const FAstArg*> Bound;
						if (!Rect || Rect->Name != TEXT("rect"))
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a reserve's Outline is a rectangle in its lot's frame, as in Outline = rect(Size = (30m, 14m), Center = (0m, 7m))"));
							continue;
						}
						if (!Bind(*Rect, { TEXT("Size"), TEXT("Center") }, Bound))
						{
							continue;
						}
						Bound.SetNumZeroed(2);
						FVector2D Size = FVector2D::ZeroVector;
						FVector Center = FVector::ZeroVector;
						if (!Bound[0])
						{
							Error(Codes::MissingArgument, Rect->Pos, TEXT("rect() needs a Size, as in rect(Size = (30m, 14m))"));
							continue;
						}
						if (!ReadPair(Bound[0], EDim::Length, TEXT("Size"), Size) || (Bound[1] && !ReadPoint(ArgExpr(*Bound[1], TEXT("Center")), TEXT("Center"), Center)))
						{
							continue;
						}
						if (Size.X <= 0 || Size.Y <= 0)
						{
							Error(Codes::BadShape, Bound[0]->Pos, TEXT("a rectangle's sides are longer than nothing"));
							continue;
						}
						Reserve.OutlineSize = Size;
						Reserve.OutlineCenter = FVector2D(Center);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a reserve has no %s: %s"), *Name, Usage));
					}
				}
				if (!Given.Contains(TEXT("Anchor")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("reserve %s names the anchor whose lot it is: Anchor = <anchor>"), *Block.Name));
				}
				else if (!Reserve.Anchor.IsNone())
				{
					if (const FDreamCityReserveDefinition* Other = City->Reserves.FindByPredicate([&Reserve](const FDreamCityReserveDefinition& Each) { return Each.Anchor == Reserve.Anchor; }))
					{
						Error(Codes::DuplicateName, Block.Pos, FString::Printf(TEXT("reserve %s: reserve %s already reserves anchor %s's lot"), *Block.Name, *Other->Id.ToString(),
							*Reserve.Anchor.ToString()));
					}
				}
				City->Reserves.Add(MoveTemp(Reserve));
			}

			/** variant Name { Anchor = A; Rounds = R3 | (R3, RF); Grammar = G; Overlay = O; } */
			void CompileVariant(const FDctStatement& Block)
			{
				if (Block.Name.IsEmpty())
				{
					return;
				}
				FDreamCityVariantDefinition Variant;
				Variant.Id = FName(Block.Name);
				Variant.Position = PositionOf(Block.Pos);
				const TCHAR* const Usage = TEXT("a variant names its Anchor and its Rounds, and a Grammar laid in place of its lot's, an Overlay laid over it, or both");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("variant %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s, not %s"), Usage, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Anchor"))
					{
						Variant.Anchor = FName(AnchorOf(Statement, TEXT("a variant")));
					}
					else if (Name == TEXT("Rounds"))
					{
						Variant.Rounds = RoundsOf(Statement);
					}
					else if (Name == TEXT("Grammar") || Name == TEXT("Overlay"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("a variant's %s is a grammar's name, as in %s = XinduVacant"), *Name, *Name));
							continue;
						}
						(Name == TEXT("Grammar") ? Variant.Grammar : Variant.Overlay) = FName(Word);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a variant has no %s: %s"), *Name, Usage));
					}
				}
				if (!Given.Contains(TEXT("Anchor")) || !Given.Contains(TEXT("Rounds")) || (!Given.Contains(TEXT("Grammar")) && !Given.Contains(TEXT("Overlay"))))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("variant %s: %s"), *Block.Name, Usage));
				}
				City->Variants.Add(MoveTemp(Variant));
			}

			/** Rounds = R2 or Rounds = (R3, RF): a bit for each round named, of R1, R2, R3 and RF; none where it says none. */
			uint8 RoundsOf(const FDctStatement& Statement)
			{
				static const TCHAR* const Usage = TEXT("Rounds names rounds of R1, R2, R3 and RF, as in Rounds = R3 or Rounds = (R3, RF)");
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				TArray<const FAstExpr*> Names;
				if (Value && Value->Kind == EAstExpr::Tuple)
				{
					for (const int32 Child : Value->Children)
					{
						Names.Add(&ExprAt(Child));
					}
				}
				else if (Value)
				{
					Names.Add(Value);
				}
				uint8 Mask = 0;
				for (const FAstExpr* Each : Names)
				{
					static const TCHAR* const Words[] = { TEXT("R1"), TEXT("R2"), TEXT("R3"), TEXT("RF") };
					int32 Round = INDEX_NONE;
					for (int32 Index = 0; Each->Kind == EAstExpr::Name && Index < UE_ARRAY_COUNT(Words); ++Index)
					{
						Round = Each->Text.Equals(Words[Index], ESearchCase::CaseSensitive) ? Index : Round;
					}
					if (Round == INDEX_NONE)
					{
						Error(Codes::WrongArgument, Each->Pos, Usage);
						return 0;
					}
					Mask |= DreamCity::Rounds::Bit(static_cast<EDreamCityRound>(Round));
				}
				if (Names.IsEmpty())
				{
					Error(Codes::WrongArgument, Statement.ValuePos, Usage);
				}
				return Mask;
			}

			/** region Name { Where = <block expression> | Outline = polygon(...); Opens = <round>; } */
			void CompileRegion(const FDctStatement& Block)
			{
				if (Block.Name.IsEmpty())
				{
					return;
				}
				FDreamCityRegionDefinition Region;
				Region.Id = FName(Block.Name);
				Region.Position = PositionOf(Block.Pos);
				const TCHAR* const Usage = TEXT("a region takes its blocks by a Where or an Outline, and says the round it Opens in");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("region %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s, not %s"), Usage, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Where"))
					{
						Region.Where = CompileWhere(Statement);
					}
					else if (Name == TEXT("Outline"))
					{
						FShape Shape;
						if (ReadShape(Statement, EShapeUse::Area, Shape))
						{
							for (const FVector& Point : Shape.Splines[0].Points)
							{
								Region.Outline.Add(FVector2D(Point));
							}
						}
					}
					else if (Name == TEXT("Opens"))
					{
						int64 Round = 0;
						if (ReadWhole(ExprOf(Statement, TEXT("a round, 1 the first")), TEXT("Opens"), 1, Round, 1000))
						{
							Region.Opens = int32(Round);
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a region has no %s: %s"), *Name, Usage));
					}
				}
				if (Given.Contains(TEXT("Where")) == Given.Contains(TEXT("Outline")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("region %s takes its blocks by a Where or by an Outline, one of the two: Where = inside(Core), or Outline = polygon(...)"), *Block.Name));
				}
				City->Regions.Add(MoveTemp(Region));
			}

			/** sightline Name { From = A; To = B; Down; Width; Margin; } */
			void CompileSightline(const FDctStatement& Block)
			{
				if (Block.Name.IsEmpty())
				{
					return;
				}
				FDreamCitySightlineDefinition Sightline;
				Sightline.Id = FName(Block.Name);
				Sightline.Position = PositionOf(Block.Pos);
				const TCHAR* const Usage = TEXT("a sightline runs From one anchor To another, and takes Down, Width and Margin");
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("sightline %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s, not %s"), Usage, *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("From"))
					{
						Sightline.From = FName(AnchorOf(Statement, TEXT("a sightline")));
					}
					else if (Name == TEXT("To"))
					{
						Sightline.To = FName(AnchorOf(Statement, TEXT("a sightline")));
					}
					else if (Name == TEXT("Down"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Down"), 0.0, Sightline.Down);
					}
					else if (Name == TEXT("Width"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Width"), 0.0, Sightline.Width);
					}
					else if (Name == TEXT("Margin"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Margin"), 0.0, Sightline.Margin);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a sightline has no %s: %s"), *Name, Usage));
					}
				}
				if (!Given.Contains(TEXT("From")) || !Given.Contains(TEXT("To")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("sightline %s runs From one anchor To another"), *Block.Name));
				}
				else if (!Sightline.From.IsNone() && Sightline.From == Sightline.To)
				{
					Error(Codes::WrongArgument, Block.Pos, FString::Printf(TEXT("sightline %s runs from one anchor to another, not to itself"), *Block.Name));
				}
				City->Sightlines.Add(MoveTemp(Sightline));
			}

			// -------------------------------------------------------------- landmarks

			void CompileLandmark(const FDctStatement& Block)
			{
				FDreamCityLandmark Landmark;
				Landmark.Name = FName(Block.Name);
				Landmark.Position = PositionOf(Block.Pos);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("landmark %s takes its values in braces"), *Block.Name));
				}
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a landmark holds Footprint, Grammar, Yard, Height, Setback, Arch, Use, Title and Facing, not %s"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Footprint"))
					{
						FShape Shape;
						if (ReadShape(Statement, EShapeUse::Area, Shape))
						{
							Landmark.BaseZ = TNumericLimits<double>::Max();
							for (const FVector& Point : Shape.Splines[0].Points)
							{
								Landmark.Footprint.Add(FVector2D(Point));
								Landmark.BaseZ = FMath::Min(Landmark.BaseZ, Point.Z);
							}
						}
					}
					else if (Name == TEXT("Grammar"))
					{
						CompileGrammar(Statement, Landmark.Grammars);
						Landmark.GrammarPosition = PositionOf(Statement.Pos);
					}
					else if (Name == TEXT("Yard"))
					{
						ReadYard(Statement, Landmark.Yard, Landmark.YardPosition);
					}
					else if (Name == TEXT("Height"))
					{
						FAllowed Allowed;
						Allowed.bPlace = true;
						Allowed.bLot = true;
						Allowed.bRandom = true;
						Allowed.Where = HeightAllows;
						const int32 Value = ExprOf(Statement, TEXT("a length"));
						Landmark.Height = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Length, TEXT("Height"));
					}
					else if (Name == TEXT("Setback"))
					{
						ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Setback"), 0.0, Landmark.Setback);
					}
					else if (Name == TEXT("Arch"))
					{
						// High enough over the streets under it to walk under, and no higher than 100 m.
						double Arch = 0;
						if (ReadAtLeast(ExprOf(Statement, TEXT("a length")), EDim::Length, TEXT("Arch"), 300.0, Arch))
						{
							if (Arch > 10000.0)
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a landmark's Arch is how high it stands over the streets under it, from 3m to 100m"));
							}
							else
							{
								Landmark.Arch = Arch;
							}
						}
					}
					else if (Name == TEXT("Use"))
					{
						const FString Word = Statement.bSet ? FString() : WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a landmark's Use is what its lot is for, a word, as in Use = Station"));
						}
						else
						{
							Landmark.Use = FName(Word);
						}
					}
					else if (Name == TEXT("Title"))
					{
						ReadTitle(Statement, TEXT("a landmark"), Landmark.Title);
					}
					else if (Name == TEXT("Facing"))
					{
						const FString Word = Statement.bSet ? FString() : WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a landmark's Facing is the road its front faces, by name, or N, E, S or W, as in Facing = NorthAve"));
						}
						else
						{
							NamedFacings.Add({ City->Landmarks.Num(), Word, Statement.ValuePos });
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a landmark has no %s; it takes Footprint, Grammar, Yard, Height, Setback, Arch, Use, Title and Facing"), *Name));
					}
				}
				if (!Given.Contains(TEXT("Footprint")))
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("landmark %s needs a Footprint, as in Footprint = spline(\"/Game/City/%s\");"), *Block.Name, *Block.Name));
				}
				if (Landmark.Footprint.IsEmpty())
				{
					Landmark.BaseZ = 0;
				}
				City->Landmarks.Add(MoveTemp(Landmark));
			}

			// -------------------------------------------------------------- districts

			/** A district, or a patch of the district at Parent; its index into City->Districts. */
			int32 CompileDistrict(const FDctStatement& Block, const int32 Parent)
			{
				const bool bPatch = Parent != INDEX_NONE;
				FDreamCityDistrictRules Rules;
				if (bPatch)
				{
					const FDreamCityDistrictRules& From = City->Districts[Parent];
					Rules.Lots = From.Lots;
					Rules.Height = From.Height;
					Rules.StreetSetback = From.StreetSetback;
					Rules.SideSetback = From.SideSetback;
					Rules.RearSetback = From.RearSetback;
					Rules.Coverage = From.Coverage;
					Rules.Skybridges = From.Skybridges;
					Rules.Spans = From.Spans;
					Rules.Grammars = From.Grammars;
					Rules.Uses = From.Uses;
					Rules.Shops = From.Shops;
					Rules.ShopsPosition = From.ShopsPosition;
					Rules.Names = From.Names;
					Rules.NamesPosition = From.NamesPosition;
					Rules.Reserve = From.Reserve;
					Rules.ReserveScores = From.ReserveScores;
					Rules.Fields = From.Fields;
					Rules.LotsPosition = From.LotsPosition;
					Rules.GrammarPosition = From.GrammarPosition;
					Rules.Yard = From.Yard;
					Rules.YardPosition = From.YardPosition;
				}
				Rules.Name = FName(Block.Name);
				Rules.Position = PositionOf(Block.Pos);
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("%s %s takes its rules in braces"), *Block.Keyword, *Block.Name));
				}

				TSet<FString> Given;
				TArray<const FDctStatement*> Patches;
				TOptional<bool> Party;
				const FDctStatement* LotsStatement = nullptr;
				for (const int32 Child : Block.Children)
				{
					const FDctStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EDctStatement::Block && Statement.Keyword == TEXT("patch"))
					{
						if (bPatch)
						{
							Error(Codes::UnknownArgument, Statement.Pos, TEXT("a patch holds no patches"));
							continue;
						}
						Patches.Add(&Statement);
						continue;
					}
					if (Statement.Kind != EDctStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a %s holds Where, Fill, Lots, Height, Setback, Coverage, Skybridges, Spans, Grammar, Use, Reserve and Party%s, not %s"),
							*Block.Keyword, bPatch ? TEXT("") : TEXT(", and patches"), *Describe(Statement)));
						continue;
					}
					if (!Once(Given, Statement))
					{
						continue;
					}
					const FString& Name = Statement.Name;
					if (FieldNames.Contains(Name))
					{
						CompileFieldValue(Statement, Rules.Fields);
					}
					else if (Name == TEXT("Where"))
					{
						Rules.Where = CompileWhere(Statement);
					}
					else if (Name == TEXT("Fill"))
					{
						CompileFill(Statement, Rules.Fill);
						Rules.FillPosition = PositionOf(Statement.Pos);
					}
					else if (Name == TEXT("Infill"))
					{
						// Laid in the blocks the fill closes: streets of a grid, an old town's lanes or lanes in a U, nothing that makes
						// districts or fields or follows a field of its own.
						const FAstCall* Call = CallOf(Statement);
						if (WordOf(Statement) != TEXT("none") && !(Call && (Call->Name == TEXT("grid") || Call->Name == TEXT("organic") || Call->Name == TEXT("loop"))))
						{
							Error(Codes::WrongArgument, Call ? Call->Pos : Statement.ValuePos, TEXT("Infill is grid(...), organic(...), loop(...) or none"));
						}
						else
						{
							CompileFill(Statement, Rules.Infill);
						}
					}
					else if (Name == TEXT("Lots"))
					{
						CompileLots(Statement, Rules.Lots);
						Rules.LotsPosition = PositionOf(Statement.Pos);
						LotsStatement = &Statement;
					}
					else if (Name == TEXT("Height"))
					{
						FAllowed Allowed;
						Allowed.bPlace = true;
						Allowed.bLot = true;
						Allowed.bRandom = true;
						Allowed.Where = HeightAllows;
						const int32 Value = ExprOf(Statement, TEXT("a length"));
						Rules.Height = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Length, TEXT("Height"));
					}
					else if (Name == TEXT("Setback"))
					{
						CompileSetback(Statement, Rules);
					}
					else if (Name == TEXT("Coverage"))
					{
						FAllowed Allowed;
						Allowed.bPlace = true;
						Allowed.bLot = true;
						Allowed.bRandom = true;
						Allowed.Where = HeightAllows;
						const int32 Value = ExprOf(Statement, TEXT("a share"));
						Rules.Coverage = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Scalar, TEXT("Coverage"));
					}
					else if (Name == TEXT("Skybridges"))
					{
						CompileSkybridges(Statement, Rules.Skybridges);
					}
					else if (Name == TEXT("Spans"))
					{
						CompileSpans(Statement, Rules.Spans);
					}
					else if (Name == TEXT("Grammar"))
					{
						CompileGrammar(Statement, Rules.Grammars);
						Rules.GrammarPosition = PositionOf(Statement.Pos);
					}
					else if (Name == TEXT("Use"))
					{
						CompileWeighted(Statement, Rules.Uses, TEXT("Use"), TEXT("use"), TEXT("Use is what the lots are for, as in Home, or a weighted set, as in { Home: 3, Shop: 1 }"));
					}
					else if (Name == TEXT("Yard"))
					{
						// None: a patch that keeps none of its district's yards.
						ReadYard(Statement, Rules.Yard, Rules.YardPosition);
					}
					else if (Name == TEXT("SignWords"))
					{
						ReadSignWords(Statement, Rules.SignWords);
					}
					else if (Name == TEXT("SignFont"))
					{
						ReadSignFont(Statement, Rules.SignFont);
					}
					else if (Name == TEXT("SignInk"))
					{
						ReadSignInk(Statement, Rules.SignInk);
					}
					else if (Name == TEXT("RaisedSigns"))
					{
						ReadRaisedSigns(Statement, Rules.RaisedSigns);
					}
					else if (Name == TEXT("Names"))
					{
						const FString Word = WordOf(Statement);
						if (Word.IsEmpty())
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Names is the name of a names table, as in Names = Harbour"));
						}
						else
						{
							Rules.Names = FName(Word);
							Rules.NamesPosition = PositionOf(Statement.ValuePos);
						}
					}
					else if (Name == TEXT("Shops"))
					{
						CompileWeighted(Statement, Rules.Shops, TEXT("Shops"), TEXT("category"), TEXT("Shops is what the shops sell, as in Cafe, or a weighted set, as in { Cafe: 3, Florist: 1 }"));
						Rules.ShopsPosition = PositionOf(Statement.Pos);
					}
					else if (Name == TEXT("Hours"))
					{
						CompileHours(Statement, LifeDistrict(Rules.Name).Hours);
					}
					else if (Name == TEXT("Routines"))
					{
						CompileRoutineShares(Statement, LifeDistrict(Rules.Name).Shares);
					}
					else if (Name == TEXT("Title"))
					{
						ReadTitle(Statement, *FString::Printf(TEXT("a %s"), *Block.Keyword), Rules.Title);
					}
					else if (Name == TEXT("Reserve"))
					{
						CompileReserve(Statement, Rules.Reserve, Rules.ReserveScores);
					}
					else if (Name == TEXT("Party"))
					{
						const FString Word = WordOf(Statement);
						if (Word == TEXT("Shared") || Word == TEXT("None"))
						{
							Party = Word == TEXT("Shared");
						}
						else
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Party is Shared, for lots built against each other, or None"));
						}
					}
					else if (bPatch && Name == TEXT("Weight"))
					{
						double Weight = 1.0;
						const int32 Value = ExprOf(Statement, TEXT("a share"));
						if (ReadFixed(Value, EDim::Scalar, TEXT("Weight"), Weight))
						{
							if (Weight <= 0 || Weight > 1)
							{
								Error(Codes::WrongArgument, ExprAt(Value).Pos, TEXT("a patch's Weight is a share, more than 0% and at most 100%"));
							}
							else
							{
								Rules.Weight = Weight;
							}
						}
					}
					else if (Name == TEXT("AddressFrom"))
					{
						Error(Codes::AddressFromWrong, Statement.NamePos, FString::Printf(TEXT("AddressFrom is the city's alone: a %s's streets are numbered from where the city's are"), *Block.Keyword));
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a %s has no %s; it takes Where, Fill, Infill, Lots, Height, Setback, Coverage, Skybridges, Spans, Grammar, Use, Yard, SignWords, SignFont, SignInk, RaisedSigns, Shops, Title, Names, Reserve%s, Party and the city's fields"), *Block.Keyword, *Name,
							bPatch ? TEXT(", Weight") : TEXT("")));
					}
				}
				if (Party.IsSet())
				{
					Rules.Lots.bPartyWalls = Party.GetValue();
				}
				if (LotsStatement && Rules.Fill.Kind == EDreamCityFillKind::Fields)
				{
					Warning(Codes::NotHere, LotsStatement->NamePos, FString::Printf(TEXT("%s %s's fields are each one lot, and its Lots are left out"), *Block.Keyword, *Block.Name));
				}

				const int32 Index = City->Districts.Add(MoveTemp(Rules));
				DistrictBlocks.Add(&Block);
				if (PendingField.IsSet())
				{
					PendingField->District = Index;
					NamedFields.Add(PendingField.GetValue());
					PendingField.Reset();
				}
				TArray<int32> PatchDistricts;
				for (const FDctStatement* Patch : Patches)
				{
					if (City->Districts[Index].Fill.Kind != EDreamCityFillKind::Patchwork)
					{
						Warning(Codes::Unreachable, Patch->Pos, FString::Printf(TEXT("patch %s is never used: district %s's Fill is not a patchwork"), *Patch->Name, *Block.Name));
					}
					PatchDistricts.Add(CompileDistrict(*Patch, Index));
				}
				City->Districts[Index].PatchDistricts = MoveTemp(PatchDistricts);
				return Index;
			}

			int32 CompileWhere(const FDctStatement& Statement)
			{
				if (WordOf(Statement) == TEXT("else"))
				{
					return INDEX_NONE;
				}
				const int32 Value = ExprOf(Statement, TEXT("a condition"));
				if (Value == INDEX_NONE)
				{
					return INDEX_NONE;
				}
				FAllowed Allowed;
				Allowed.bPlace = true;
				Allowed.bRandom = true;
				Allowed.Where = WhereAllows;
				return CompileAs(Value, Allowed, EDim::Bool, TEXT("Where"));
			}

			void CompileFill(const FDctStatement& Statement, FDreamCityFillRules& Fill)
			{
				const TCHAR* Expected = TEXT("grid(...), organic(...), patchwork(...), tensor(...), fields(...), loop(...) or none");
				Fill = FDreamCityFillRules();
				if (WordOf(Statement) == TEXT("none"))
				{
					return;
				}
				const FAstCall* Call = CallOf(Statement);
				if (!Call)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("Fill is %s"), Expected));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (Call->Name == TEXT("grid"))
				{
					if (!Bind(*Call, { TEXT("Cell"), TEXT("Turn"), TEXT("Jitter"), TEXT("Merge"), TEXT("MinGap"), TEXT("Alley"), TEXT("Class") }, Bound))
					{
						return;
					}
					FDreamCityGridSettings& Grid = Fill.Grid;
					if ((Bound[0] && !ReadPair(Bound[0], EDim::Length, TEXT("Cell"), Grid.Cell))
						|| !ReadFillAngle(Bound[1], TEXT("Turn"), Grid.Turn, Grid.TurnExpr)
						|| (Bound[2] && !ReadBetween(Bound[2], EDim::Scalar, TEXT("Jitter"), 0, 1, Grid.Jitter))
						|| (Bound[3] && !ReadBetween(Bound[3], EDim::Scalar, TEXT("Merge"), 0, 1, Grid.Merge))
						|| (Bound[4] && !ReadBetween(Bound[4], EDim::Scalar, TEXT("MinGap"), 0, 1, Grid.MinGap))
						|| (Bound[5] && !ReadBetween(Bound[5], EDim::Scalar, TEXT("Alley"), 0, 1, Grid.Alley))
						|| !ReadFillClass(*Call, Bound[6], Grid.Class))
					{
						return;
					}
					if (Grid.Cell.X <= 0 || Grid.Cell.Y <= 0)
					{
						Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("a grid's cells are larger than nothing"));
						return;
					}
					// A turn the city gives is the grid's; without one it squares to its block's main road.
					Grid.bSquare = Bound[1] == nullptr;
					Fill.Kind = EDreamCityFillKind::Grid;
				}
				else if (Call->Name == TEXT("organic"))
				{
					if (!Bind(*Call, { TEXT("Spacing"), TEXT("Jitter"), TEXT("Drop"), TEXT("MinRoad"), TEXT("Class") }, Bound))
					{
						return;
					}
					FDreamCityOrganicSettings& Organic = Fill.Organic;
					if ((Bound[0] && !ReadBetween(Bound[0], EDim::Length, TEXT("Spacing"), 1.0, TNumericLimits<double>::Max(), Organic.Spacing))
						|| (Bound[1] && !ReadBetween(Bound[1], EDim::Scalar, TEXT("Jitter"), 0, 1, Organic.Jitter))
						|| (Bound[2] && !ReadBetween(Bound[2], EDim::Scalar, TEXT("Drop"), 0, 1, Organic.Drop))
						|| (Bound[3] && !ReadBetween(Bound[3], EDim::Scalar, TEXT("MinRoad"), 0, 1, Organic.MinRoad))
						|| !ReadFillClass(*Call, Bound[4], Organic.Class))
					{
						return;
					}
					Fill.Kind = EDreamCityFillKind::Organic;
				}
				else if (Call->Name == TEXT("patchwork"))
				{
					if (!Bind(*Call, { TEXT("Size"), TEXT("Jitter"), TEXT("MinRoad"), TEXT("Class"), TEXT("Room") }, Bound))
					{
						return;
					}
					FDreamCityPatchworkSettings& Patchwork = Fill.Patchwork;
					if ((Bound[0] && !ReadBetween(Bound[0], EDim::Length, TEXT("Size"), 1.0, TNumericLimits<double>::Max(), Patchwork.Spacing))
						|| (Bound[1] && !ReadBetween(Bound[1], EDim::Scalar, TEXT("Jitter"), 0, 1, Patchwork.Jitter))
						|| (Bound[2] && !ReadBetween(Bound[2], EDim::Scalar, TEXT("MinRoad"), 0, 1, Patchwork.MinRoad))
						|| !ReadFillClass(*Call, Bound[3], Patchwork.Class)
						|| (Bound[4] && !ReadBool(Bound[4], TEXT("Room"), Patchwork.bRoom)))
					{
						return;
					}
					Fill.Kind = EDreamCityFillKind::Patchwork;
				}
				else if (Call->Name == TEXT("tensor"))
				{
					if (!Bind(*Call, { TEXT("Field"), TEXT("Spacing"), TEXT("Class") }, Bound))
					{
						return;
					}
					FDreamCityTensorSettings& Tensor = Fill.Tensor;
					if ((Bound[0] && !ReadField(*Bound[0], Tensor.Field))
						|| (Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Spacing"), 500.0, TNumericLimits<double>::Max(), Tensor.Spacing))
						|| !ReadFillClass(*Call, Bound[2], Tensor.Class))
					{
						return;
					}
					Fill.Kind = EDreamCityFillKind::Tensor;
				}
				else if (Call->Name == TEXT("fields"))
				{
					if (!Bind(*Call, { TEXT("Size"), TEXT("Hedge"), TEXT("Class"), TEXT("Orient") }, Bound))
					{
						return;
					}
					FDreamCityFieldSettings& Fields = Fill.Fields;
					if ((Bound[0] && !ReadSpan(Bound[0], EDim::Length, TEXT("Size"), Fields.SizeMin, Fields.SizeMax, nullptr))
						|| (Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Hedge"), 0.0, TNumericLimits<double>::Max(), Fields.Hedge))
						|| !ReadFillClass(*Call, Bound[2], Fields.Class)
						|| !ReadFillAngle(Bound[3], TEXT("Orient"), Fields.Orient, Fields.OrientExpr))
					{
						return;
					}
					Fields.bOriented = Bound[3] != nullptr;
					if (Fields.SizeMin < 1000.0)
					{
						Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("a field is at least 10 m long"));
						return;
					}
					Fill.Kind = EDreamCityFillKind::Fields;
				}
				else if (Call->Name == TEXT("loop"))
				{
					if (!Bind(*Call, { TEXT("Depth"), TEXT("Span"), TEXT("MinSpan"), TEXT("Radius"), TEXT("Class") }, Bound))
					{
						return;
					}
					FDreamCityLoopSettings& Loop = Fill.Loop;
					if ((Bound[0] && !ReadBetween(Bound[0], EDim::Length, TEXT("Depth"), 500.0, TNumericLimits<double>::Max(), Loop.Depth))
						|| (Bound[1] && !ReadBetween(Bound[1], EDim::Length, TEXT("Span"), 500.0, TNumericLimits<double>::Max(), Loop.Span))
						|| (Bound[2] && !ReadBetween(Bound[2], EDim::Length, TEXT("MinSpan"), 500.0, TNumericLimits<double>::Max(), Loop.MinSpan))
						|| (Bound[3] && !ReadBetween(Bound[3], EDim::Length, TEXT("Radius"), 0.0, TNumericLimits<double>::Max(), Loop.Radius))
						|| !ReadFillClass(*Call, Bound[4], Loop.Class))
					{
						return;
					}
					if (Loop.MinSpan > Loop.Span)
					{
						Error(Codes::WrongArgument, (Bound[2] ? Bound[2] : Bound[1])->Pos, TEXT("a loop's MinSpan is at most its Span"));
						return;
					}
					Fill.Kind = EDreamCityFillKind::Loop;
				}
				else
				{
					Error(Codes::UnknownName, Call->Pos, FString::Printf(TEXT("unknown fill %s(): Fill is %s"), *Call->Name, Expected));
				}
			}

			/**
			 * A tensor fill's Field: spline("path") or splines("path"), read now, or the name of a road, water or wall the
			 * network declares, of an area, or Boundary, read once the whole city is, since it may be declared after the
			 * district.
			 */
			bool ReadField(const FAstArg& Arg, TArray<TArray<FVector2D>>& OutLines)
			{
				const int32 AstIndex = ArgExpr(Arg, TEXT("Field"));
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				const FAstExpr& Expr = ExprAt(AstIndex);
				if (Expr.Kind == EAstExpr::Name)
				{
					if (!RoadNames.Contains(Expr.Text) && !RailNames.Contains(Expr.Text) && !AreaNames.Contains(Expr.Text) && Expr.Text != TEXT("Boundary"))
					{
						Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("no road, water or area %s for the field to follow: Field is a road, water or wall the network declares, an area, Boundary, or spline(\"...\")"), *Expr.Text));
						return false;
					}
					PendingField = FNamedField{ INDEX_NONE, Expr.Text, Expr.Pos };
					return true;
				}
				const FAstCall* Call = Expr.Kind == EAstExpr::Call ? &Tree.Calls[Expr.Call] : nullptr;
				if (!Call || (Call->Name != TEXT("spline") && Call->Name != TEXT("splines")))
				{
					Error(Codes::WrongArgument, Expr.Pos, TEXT("Field is a road, water or wall the network declares, an area, Boundary, or spline(\"...\")"));
					return false;
				}
				TArray<const FAstArg*> Bound;
				FString Path;
				if (!Bind(*Call, { TEXT("Path") }, Bound))
				{
					return false;
				}
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Call->Pos, FString::Printf(TEXT("%s() needs a path, as in %s(\"/Game/City/River\")"), *Call->Name, *Call->Name));
					return false;
				}
				if (!ReadString(Bound[0], TEXT("the path"), Path))
				{
					return false;
				}
				TArray<FDreamCityDctSpline> Read;
				if (!Splines)
				{
					Error(Codes::SplineNotFound, Bound[0]->Pos, FString::Printf(TEXT("there is nothing to read %s from: compile with a spline source"), *Path));
					return false;
				}
				if (!Splines->Read(Path, Read) || Read.IsEmpty())
				{
					Error(Codes::SplineNotFound, Bound[0]->Pos, FString::Printf(TEXT("no spline at %s"), *Path));
					return false;
				}
				if (Call->Name == TEXT("spline") && Read.Num() != 1)
				{
					Error(Codes::WrongArgument, Call->Pos, FString::Printf(TEXT("spline() reads one spline, and %s holds %d; read them with splines()"), *Path, Read.Num()));
					return false;
				}
				for (const FDreamCityDctSpline& Spline : Read)
				{
					OutLines.Add(LineOf(Spline.Points, Spline.bClosed));
				}
				return true;
			}

			/** Each tensor fill's Field that names a road, water, an area or the boundary, now that every one has been
			 *  read. */
			void ResolveFields()
			{
				for (const FNamedField& Named : NamedFields)
				{
					FDreamCityFillRules& Fill = City->Districts[Named.District].Fill;
					if (Fill.Kind != EDreamCityFillKind::Tensor)
					{
						continue;
					}
					if (const TArray<TArray<FVector2D>>* Lines = RoadLines.Find(Named.Name))
					{
						Fill.Tensor.Field = *Lines;
					}
					else if (AreaNames.Contains(Named.Name))
					{
						if (const TArray<FVector2D>* Area = City->Areas.Find(FName(Named.Name)))
						{
							Fill.Tensor.Field = { LineOf2D(*Area, true) };
						}
					}
					else if (Named.Name == TEXT("Boundary"))
					{
						const FDreamCityRoad* Boundary = City->Roads.FindByPredicate([](const FDreamCityRoad& Road) { return Road.Kind == EDreamCityRoadKind::Boundary; });
						if (!Boundary)
						{
							Error(Codes::UnknownName, Named.Pos, TEXT("Field = Boundary, and the city has no Boundary"));
							continue;
						}
						Fill.Tensor.Field = { LineOf(Boundary->Points, Boundary->bClosed) };
					}
				}
			}

			/** A landmark faces the road its Facing names, the lines the network draws it with; or, no road of that name, the way a
			 *  compass word says, N up the world's Y and E along its X. */
			void ResolveFacings()
			{
				for (const FNamedFacing& Named : NamedFacings)
				{
					const TArray<TArray<FVector2D>>* Lines = RoadLines.Find(Named.Name);
					if (!Lines || Lines->IsEmpty())
					{
						static const TPair<const TCHAR*, FVector2D> Compass[] = {
							{ TEXT("N"), FVector2D(0, 1) }, { TEXT("E"), FVector2D(1, 0) }, { TEXT("S"), FVector2D(0, -1) }, { TEXT("W"), FVector2D(-1, 0) } };
						const TPair<const TCHAR*, FVector2D>* Way = Algo::FindByPredicate(Compass, [&Named](const TPair<const TCHAR*, FVector2D>& Word) { return Named.Name == Word.Key; });
						if (Way)
						{
							City->Landmarks[Named.Landmark].FacingDirection = Way->Value;
							continue;
						}
						Error(Codes::UnknownName, Named.Pos, FString::Printf(TEXT("Facing = %s: the network draws no road of that name; a landmark faces a road the network names, or N, E, S or W"), *Named.Name));
						continue;
					}
					City->Landmarks[Named.Landmark].FacingLines = *Lines;
				}
			}

			/** A line in the plane, closed by repeating its first point. */
			static TArray<FVector2D> LineOf2D(const TArray<FVector2D>& Points, const bool bClosed)
			{
				TArray<FVector2D> Line = Points;
				if (bClosed && !Points.IsEmpty())
				{
					Line.Add(Points[0]);
				}
				return Line;
			}

			static TArray<FVector2D> LineOf(const TArray<FVector>& Points, const bool bClosed)
			{
				TArray<FVector2D> Line;
				for (const FVector& Point : Points)
				{
					Line.Add(FVector2D(Point));
				}
				return LineOf2D(Line, bClosed);
			}

			bool ReadFillClass(const FAstCall& Call, const FAstArg* Arg, FName& OutClass)
			{
				if (!Arg)
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("%s() needs the Class of the roads it lays"), *Call.Name));
					return false;
				}
				return ReadClass(Arg, OutClass);
			}

			/** Setback = 3m, all round, or setback(Street = 3m, Sides = 2m, Rear = 6m): each a length asked of each lot. */
			/** Skybridges = bridges(Chance, Floors, FloorHeight, Width, Spacing, Profile): every value fixed, Floors a span of whole
			 *  floors, Profile a street profile's name; none at all for a district whose lots are not bridged. */
			void CompileSkybridges(const FDctStatement& Statement, FDreamCitySkybridgeRules& Bridges)
			{
				Bridges = FDreamCitySkybridgeRules();
				if (WordOf(Statement) == TEXT("none"))
				{
					return;
				}
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("bridges"))
				{
					Error(Codes::WrongArgument, Call ? Call->Pos : Statement.ValuePos, TEXT("Skybridges is bridges(Chance = 20%, Floors = 2..6, Width = 4m, Spacing = 60m), or none"));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { TEXT("Chance"), TEXT("Floors"), TEXT("FloorHeight"), TEXT("Width"), TEXT("Spacing"), TEXT("Profile") }, Bound))
				{
					return;
				}
				FDreamCitySkybridgeRules Read;
				Read.Chance = 0.2;
				bool bGood = true;
				if (Bound[0])
				{
					bGood &= ReadBetween(Bound[0], EDim::Scalar, TEXT("Chance"), 0, 1, Read.Chance);
				}
				if (Bound[1])
				{
					double Low = 0;
					double High = 0;
					if (ReadSpan(Bound[1], EDim::Scalar, TEXT("Floors"), Low, High, nullptr))
					{
						if (Low < 1 || Low != FMath::RoundToDouble(Low) || High != FMath::RoundToDouble(High) || High > 200)
						{
							Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("a bridge's Floors are whole floors over the ground floor, from 1 up to 200, as in 2..6"));
							bGood = false;
						}
						else
						{
							Read.MinFloor = static_cast<int32>(Low);
							Read.MaxFloor = static_cast<int32>(High);
						}
					}
					else
					{
						bGood = false;
					}
				}
				if (Bound[2])
				{
					bGood &= ReadBetween(Bound[2], EDim::Length, TEXT("FloorHeight"), 250, 1000, Read.FloorHeight);
				}
				if (Bound[3])
				{
					bGood &= ReadBetween(Bound[3], EDim::Length, TEXT("Width"), 150, 2000, Read.Width);
				}
				if (Bound[4])
				{
					bGood &= ReadBetween(Bound[4], EDim::Length, TEXT("Spacing"), 0, TNumericLimits<double>::Max(), Read.Spacing);
				}
				if (Bound[5])
				{
					const int32 Value = ArgExpr(*Bound[5], TEXT("Profile"));
					if (Value != INDEX_NONE && ExprAt(Value).Kind == EAstExpr::Name)
					{
						Read.Profile = FName(ExprAt(Value).Text);
					}
					else
					{
						Error(Codes::WrongArgument, Bound[5]->Pos, TEXT("a bridge's Profile is the name of a street profile, as in Profile = BridgeWalk"));
						bGood = false;
					}
				}
				if (bGood)
				{
					Bridges = Read;
				}
			}

			/** Spans = spans(Chance, Floors, FloorHeight, Width, Spacing): every value fixed, Floors a span of whole floors; none at
			 *  all for a district whose buildings are not joined over their streets. */
			void CompileSpans(const FDctStatement& Statement, FDreamCitySpanRules& Spans)
			{
				Spans = FDreamCitySpanRules();
				if (WordOf(Statement) == TEXT("none"))
				{
					return;
				}
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("spans"))
				{
					Error(Codes::WrongArgument, Call ? Call->Pos : Statement.ValuePos, TEXT("Spans is spans(Chance = 10%, Floors = 2..4, Width = 12m, Spacing = 80m), or none"));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { TEXT("Chance"), TEXT("Floors"), TEXT("FloorHeight"), TEXT("Width"), TEXT("Spacing") }, Bound))
				{
					return;
				}
				FDreamCitySpanRules Read;
				Read.Chance = 0.1;
				bool bGood = true;
				if (Bound[0])
				{
					bGood &= ReadBetween(Bound[0], EDim::Scalar, TEXT("Chance"), 0, 1, Read.Chance);
				}
				if (Bound[1])
				{
					double Low = 0;
					double High = 0;
					if (ReadSpan(Bound[1], EDim::Scalar, TEXT("Floors"), Low, High, nullptr))
					{
						if (Low < 1 || Low != FMath::RoundToDouble(Low) || High != FMath::RoundToDouble(High) || High > 200)
						{
							Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("the Floors a building over a street stands from are whole floors over the ground floor, from 1 up to 200, as in 2..4"));
							bGood = false;
						}
						else
						{
							Read.MinFloor = static_cast<int32>(Low);
							Read.MaxFloor = static_cast<int32>(High);
						}
					}
					else
					{
						bGood = false;
					}
				}
				if (Bound[2])
				{
					bGood &= ReadBetween(Bound[2], EDim::Length, TEXT("FloorHeight"), 250, 1000, Read.FloorHeight);
				}
				if (Bound[3])
				{
					bGood &= ReadBetween(Bound[3], EDim::Length, TEXT("Width"), 300, 10000, Read.Width);
				}
				if (Bound[4])
				{
					bGood &= ReadBetween(Bound[4], EDim::Length, TEXT("Spacing"), 0, TNumericLimits<double>::Max(), Read.Spacing);
				}
				if (bGood)
				{
					Spans = Read;
				}
			}

			void CompileSetback(const FDctStatement& Statement, FDreamCityDistrictRules& Rules)
			{
				FAllowed Allowed;
				Allowed.bPlace = true;
				Allowed.bLot = true;
				Allowed.bRandom = true;
				Allowed.Where = HeightAllows;
				const FAstCall* Call = CallOf(Statement);
				if (!Call)
				{
					const int32 Value = ExprOf(Statement, TEXT("a length, or setback(Street, Sides, Rear)"));
					const int32 Node = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Length, TEXT("Setback"));
					Rules.StreetSetback = Node;
					Rules.SideSetback = Node;
					Rules.RearSetback = Node;
					return;
				}
				if (Call->Name != TEXT("setback"))
				{
					Error(Codes::WrongArgument, Call->Pos, TEXT("Setback is a length, the same all round, or setback(Street = a, Sides = b, Rear = c)"));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { TEXT("Street"), TEXT("Sides"), TEXT("Rear") }, Bound))
				{
					return;
				}
				int32* const Targets[] = { &Rules.StreetSetback, &Rules.SideSetback, &Rules.RearSetback };
				const TCHAR* const Names[] = { TEXT("Street"), TEXT("Sides"), TEXT("Rear") };
				for (int32 Index = 0; Index < 3; ++Index)
				{
					if (Bound[Index])
					{
						const int32 Value = ArgExpr(*Bound[Index], Names[Index]);
						*Targets[Index] = Value == INDEX_NONE ? INDEX_NONE : CompileAs(Value, Allowed, EDim::Length, Names[Index]);
					}
				}
			}

			void CompileLots(const FDctStatement& Statement, FDreamCityLotRules& Lots)
			{
				const bool bParty = Lots.bPartyWalls;
				Lots = FDreamCityLotRules();
				Lots.bPartyWalls = bParty;
				if (WordOf(Statement) == TEXT("whole"))
				{
					Lots.bWhole = true;
					return;
				}
				const FAstCall* Call = CallOf(Statement);
				if (!Call || Call->Name != TEXT("subdivide"))
				{
					Error(Codes::WrongArgument, Call ? Call->Pos : Statement.ValuePos, TEXT("Lots is subdivide(...), or whole for a block that is one lot"));
					return;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(*Call, { TEXT("Frontage"), TEXT("Wide"), TEXT("MaxDepth"), TEXT("Angle"), TEXT("MinArea"), TEXT("MaxArea"), TEXT("Flag"), TEXT("Inner"), TEXT("MinWidth"), TEXT("Notch"), TEXT("MinCorner") }, Bound))
				{
					return;
				}
				if (Bound[0])
				{
					double Low = 0;
					double High = 0;
					double Skew = 1.0;
					if (ReadSpan(Bound[0], EDim::Length, TEXT("Frontage"), Low, High, &Skew))
					{
						if (Low <= 0 || Skew <= 0)
						{
							Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("a lot's frontage is longer than nothing, and its skew more than 0"));
						}
						else
						{
							Lots.FrontageMin = Low;
							Lots.FrontageMax = High;
							Lots.FrontageSkew = Skew;
						}
					}
				}
				// The narrowest a lot may be, unless the rules say: a quarter of the narrowest frontage, at least 4 m.
				Lots.MinWidth = FMath::Max(Lots.MinWidth, Lots.FrontageMin * 0.25);
				if (Bound[1])
				{
					ReadBetween(Bound[1], EDim::Scalar, TEXT("Wide"), 0, 1, Lots.Wide);
				}
				if (Bound[2])
				{
					ReadBetween(Bound[2], EDim::Length, TEXT("MaxDepth"), 0, TNumericLimits<double>::Max(), Lots.MaxDepth);
				}
				if (Bound[3])
				{
					ReadBetween(Bound[3], EDim::Angle, TEXT("Angle"), 0, 45, Lots.Angle);
				}
				if (Bound[4])
				{
					ReadBetween(Bound[4], EDim::Area, TEXT("MinArea"), 0, TNumericLimits<double>::Max(), Lots.MinArea);
				}
				if (Bound[5] && ReadBetween(Bound[5], EDim::Area, TEXT("MaxArea"), 0, TNumericLimits<double>::Max(), Lots.MaxArea) && Lots.MaxArea > 0 && Lots.MaxArea < Lots.MinArea)
				{
					Error(Codes::WrongArgument, Bound[5]->Pos, TEXT("MaxArea is no smaller than MinArea"));
				}
				const auto WordArg = [this](const FAstArg* Arg)
				{
					return !Arg->bBraced && Tree.Exprs.IsValidIndex(Arg->Expr) && ExprAt(Arg->Expr).Kind == EAstExpr::Name ? ExprAt(Arg->Expr).Text : FString();
				};
				if (Bound[6])
				{
					// A flag lot's pole is 3 m wide unless its width is given.
					const FString Word = WordArg(Bound[6]);
					if (Word == TEXT("Allow") || Word == TEXT("Deny"))
					{
						Lots.Flag = Word == TEXT("Allow") ? 300.0 : 0.0;
					}
					else if (!Word.IsEmpty())
					{
						Error(Codes::WrongArgument, Bound[6]->Pos, TEXT("Flag is Allow, Deny, or the width of a flag lot's pole, as in Flag = 4m"));
					}
					else
					{
						ReadBetween(Bound[6], EDim::Length, TEXT("Flag"), 0, TNumericLimits<double>::Max(), Lots.Flag);
					}
				}
				if (Bound[7])
				{
					const int32 Inner = ReadWord(Bound[7], { TEXT("Lots"), TEXT("Courtyard"), TEXT("Merge") }, TEXT("Inner"));
					if (Inner != INDEX_NONE)
					{
						Lots.Inner = static_cast<EDreamCityInnerLand>(Inner);
					}
				}
				if (Bound[8])
				{
					ReadBetween(Bound[8], EDim::Length, TEXT("MinWidth"), 0, TNumericLimits<double>::Max(), Lots.MinWidth);
				}
				if (Bound[9])
				{
					ReadBetween(Bound[9], EDim::Length, TEXT("Notch"), 0, TNumericLimits<double>::Max(), Lots.Notch);
				}
				if (Bound[10])
				{
					ReadBetween(Bound[10], EDim::Angle, TEXT("MinCorner"), 0, 90, Lots.MinCorner);
				}
			}

			void CompileGrammar(const FDctStatement& Statement, TArray<TPair<FName, double>>& Grammars)
			{
				CompileWeighted(Statement, Grammars, TEXT("Grammar"), TEXT("grammar"), TEXT("Grammar is a grammar's name, or a weighted set, as in { Kyoto: 3, Modern: 1 }"));
			}

			/** A name, or a weighted set of names, as in { Kyoto: 3, Modern: 1 }: Key's value, each a What; Usage says how it
			 *  is written. */
			void CompileWeighted(const FDctStatement& Statement, TArray<TPair<FName, double>>& Grammars, const TCHAR* Key, const TCHAR* What, const TCHAR* Usage)
			{
				Grammars.Reset();
				if (!Statement.bSet)
				{
					const FString Word = WordOf(Statement);
					if (Word.IsEmpty())
					{
						Error(Codes::WrongArgument, Statement.ValuePos, Usage);
						return;
					}
					Grammars.Emplace(FName(Word), 1.0);
					return;
				}
				if (Statement.Items.IsEmpty())
				{
					Error(Codes::MissingArgument, Statement.ValuePos, FString::Printf(TEXT("a weighted set names at least one %s"), What));
					return;
				}
				TSet<FString> Seen;
				for (const FDctItem& Item : Statement.Items)
				{
					bool bAlready = false;
					Seen.Add(Item.Name, &bAlready);
					if (bAlready)
					{
						Error(Codes::DuplicateName, Item.Pos, FString::Printf(TEXT("%s is in the set twice"), *Item.Name));
						continue;
					}
					if (Item.Args != INDEX_NONE || Item.ValueArgs != INDEX_NONE)
					{
						Error(Codes::WrongArgument, Item.Pos, FString::Printf(TEXT("%s takes a weight, as in %s: 3"), *Item.Name, *Item.Name));
						continue;
					}
					double Weight = 1.0;
					if (Item.Value != INDEX_NONE && !ReadFixed(Item.Value, EDim::Scalar, TEXT("a weight"), Weight))
					{
						continue;
					}
					if (Weight <= 0)
					{
						Error(Codes::WrongArgument, ExprAt(Item.Value).Pos, TEXT("a weight is more than 0"));
						continue;
					}
					Grammars.Emplace(FName(Item.Name), Weight);
				}
			}

			void CompileReserve(const FDctStatement& Statement, TArray<FDreamCityReservation>& Reserve, TArray<int32>& Scores)
			{
				Reserve.Reset();
				Scores.Reset();
				if (!Statement.bSet)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Reserve is a set, as in { Plaza: 10%, Market: 1(Where = block.area) }"));
					return;
				}
				TSet<FString> Seen;
				for (const FDctItem& Item : Statement.Items)
				{
					bool bAlready = false;
					Seen.Add(Item.Name, &bAlready);
					if (bAlready)
					{
						Error(Codes::DuplicateName, Item.Pos, FString::Printf(TEXT("%s is reserved twice"), *Item.Name));
						continue;
					}
					FDreamCityReservation Reservation;
					Reservation.Name = FName(Item.Name);
					if (Item.Args != INDEX_NONE)
					{
						TArray<const FAstArg*> Bound;
						const FAstCall& Call = Tree.Calls[Item.Args];
						if (!Bind(Call, { TEXT("Area") }, Bound))
						{
							continue;
						}
						if (Bound[0] && !ReadSpan(Bound[0], EDim::Area, TEXT("Area"), Reservation.MinArea, Reservation.MaxArea, nullptr))
						{
							continue;
						}
					}
					if (Item.Value == INDEX_NONE)
					{
						Error(Codes::MissingArgument, Item.Pos, FString::Printf(TEXT("%s needs a share, as in %s: 10%%, or a count, as in %s: 1"), *Item.Name, *Item.Name, *Item.Name));
						continue;
					}
					double Amount = 0;
					if (!ReadFixed(Item.Value, EDim::Scalar, TEXT("a share or a count"), Amount))
					{
						continue;
					}
					const FAstExpr& Written = ExprAt(Item.Value);
					int32 Score = INDEX_NONE;
					if (Written.Kind == EAstExpr::Number && Written.Unit == EUnit::Percent)
					{
						if (Amount <= 0 || Amount > 1)
						{
							Error(Codes::WrongArgument, Written.Pos, TEXT("a share is more than 0% and at most 100%"));
							continue;
						}
						if (Item.ValueArgs != INDEX_NONE)
						{
							Error(Codes::WrongArgument, Tree.Calls[Item.ValueArgs].Pos, TEXT("a share is drawn by lot; only a count chooses its blocks by Where"));
							continue;
						}
						Reservation.Share = Amount;
					}
					else if (FMath::IsFinite(Amount) && Amount >= 1 && Amount <= TNumericLimits<int32>::Max() && Amount == FMath::RoundToDouble(Amount))
					{
						Reservation.Count = static_cast<int32>(Amount);
						if (Item.ValueArgs != INDEX_NONE)
						{
							TArray<const FAstArg*> Bound;
							const FAstCall& Call = Tree.Calls[Item.ValueArgs];
							if (!Bind(Call, { TEXT("Where") }, Bound) || !Bound[0])
							{
								continue;
							}
							FAllowed Allowed;
							Allowed.bPlace = true;
							Allowed.bRandom = true;
							Allowed.Where = ScoreAllows;
							EDim Dim = EDim::Error;
							const int32 Value = ArgExpr(*Bound[0], TEXT("Where"));
							Score = Value == INDEX_NONE ? INDEX_NONE : CompileExpr(Value, Allowed, Dim);
							if (Score != INDEX_NONE && !IsNumeric(Dim) && Dim != EDim::Bool)
							{
								DimensionError(ExprAt(Value).Pos, FString::Printf(TEXT("a reservation's Where is a score or a condition, not %s"), DimName(Dim)));
							}
						}
					}
					else
					{
						Error(Codes::WrongArgument, Written.Pos, TEXT("write a share as a percentage, as in 10%, or a count as a whole number from 1 through 2147483647"));
						continue;
					}
					Reserve.Add(Reservation);
					Scores.Add(Score);
				}
			}

			/** A district after one whose Where is else is never asked; so is a patch after such a patch. */
			void CheckReachable()
			{
				TSet<int32> Patches;
				for (const FDreamCityDistrictRules& Rules : City->Districts)
				{
					Patches.Append(Rules.PatchDistricts);
				}
				const auto Check = [this](const TArray<int32>& Order)
				{
					const FDctStatement* Else = nullptr;
					for (const int32 Index : Order)
					{
						const FDctStatement& Block = *DistrictBlocks[Index];
						if (Else)
						{
							Warning(Codes::Unreachable, Block.Pos, FString::Printf(TEXT("%s %s is never chosen: %s %s before it takes everything"), *Block.Keyword, *Block.Name, *Else->Keyword, *Else->Name));
						}
						else if (City->Districts[Index].Where == INDEX_NONE && City->Districts[Index].Weight >= 1.0)
						{
							Else = &Block;
						}
					}
				};
				TArray<int32> Primary;
				for (int32 Index = 0; Index < City->Districts.Num(); ++Index)
				{
					if (!Patches.Contains(Index))
					{
						Primary.Add(Index);
					}
				}
				Check(Primary);
				for (const FDreamCityDistrictRules& Rules : City->Districts)
				{
					Check(Rules.PatchDistricts);
				}
			}

			// -------------------------------------------------------------- expressions

			virtual int32 CompileName(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim) override
			{
				const FString& Name = Expr.Text;
				if (Name == TEXT("highest") || Name == TEXT("center"))
				{
					if (!Allow(Allowed.bPlace, Expr.Pos, *Name, Allowed))
					{
						return INDEX_NONE;
					}
					Dim = EDim::Scalar;
					return Emit(Name == TEXT("highest") ? EDreamCityExprOp::Highest : EDreamCityExprOp::Center);
				}
				if (Name == TEXT("else"))
				{
					Error(Codes::WrongArgument, Expr.Pos, TEXT("else stands alone, as in Where = else;"));
				}
				else if (Name == TEXT("block") || Name == TEXT("lot"))
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s needs a member, as in block.area or lot.frontage"), *Name));
				}
				else if (ClassNames.Contains(Name))
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s is a road class, not a value: dist(%s) measures to its roads"), *Name, *Name));
				}
				else if (AreaNames.Contains(Name))
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s is an area, not a value: inside(%s) and dist(%s) ask about it"), *Name, *Name, *Name));
				}
				else if (RoadNames.Contains(Name) || RailNames.Contains(Name))
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s is a line of the network, not a value: dist(%s), near(%s, d), east(%s) and west(%s) ask about it"), *Name, *Name, *Name, *Name, *Name));
				}
				else
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("unknown name %s"), *Name));
				}
				return INDEX_NONE;
			}

			virtual const TCHAR* MemberRoots() const override
			{
				return TEXT("block and lot");
			}

			virtual int32 CompileMember(const TConstArrayView<FString> Parts, const FSourcePos& Pos, const FAllowed& Allowed, EDim& Dim) override
			{
				const FString& Root = Parts[0];
				const FString Joined = FString::Join(Parts, TEXT("."));
				if (Root.Equals(TEXT("block"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bPlace, Pos, TEXT("block.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2 || !(Parts[1] == TEXT("area") || Parts[1] == TEXT("x") || Parts[1] == TEXT("y")))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a block has area, x and y"), *Joined));
						return INDEX_NONE;
					}
					Dim = Parts[1] == TEXT("area") ? EDim::Area : EDim::Length;
					const int32 Node = Emit(EDreamCityExprOp::BlockValue);
					(*ExprOut)[Node].Name = FName(Parts[1]);
					return Node;
				}
				if (Root.Equals(TEXT("lot"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot, Pos, TEXT("lot.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a lot value is lot.<name>"), *Joined));
						return INDEX_NONE;
					}
					Dim = LotValueDim(Parts[1]);
					const int32 Node = Emit(EDreamCityExprOp::LotValue);
					(*ExprOut)[Node].Name = FName(Parts[1]);
					return Node;
				}
				Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: only block and lot have members"), *Joined));
				return INDEX_NONE;
			}

			/**
			 * What a place is asked about the city's lines and areas: dist(Name) and near(Name, d) of a road class, of a
			 * road, water or wall the network names, or of an area; inside(Name) and outside(Name) of an area, or of such a
			 * line that closes on itself; east(Name) and west(Name) of such a line or an area.
			 */
			/** follow(Name): the turn, degrees, that brings a fill's frame along the nearest road of the class, or the
			 *  named line or area, at the block's centre. */
			int32 CompileFollow(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim)
			{
				if (!Allow(Allowed.bFollow, Call.Pos, TEXT("follow()"), Allowed))
				{
					return INDEX_NONE;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Name") }, Bound))
				{
					return INDEX_NONE;
				}
				const FAstExpr* Target = Bound[0] && !Bound[0]->bBraced ? &ExprAt(Bound[0]->Expr) : nullptr;
				if (!Target || Target->Kind != EAstExpr::Name
					|| !(ClassNames.Contains(Target->Text) || RoadNames.Contains(Target->Text) || RailNames.Contains(Target->Text) || AreaNames.Contains(Target->Text)))
				{
					Error(Target && Target->Kind == EAstExpr::Name ? Codes::UnknownName : Codes::WrongArgument, Target ? Target->Pos : Call.Pos,
						TEXT("follow() takes a road class, a road, water or wall the network names, or an area"));
					return INDEX_NONE;
				}
				const int32 Node = Emit(EDreamCityExprOp::Follow);
				(*ExprOut)[Node].Name = FName(Target->Text);
				Dim = EDim::Angle;
				return Node;
			}

			/** A fill's Turn or Orient: an angle fixed for every block, or asked of each block -- follow(), a draw,
			 *  block.* -- radians; OutExpr is then the city's expression that says it, degrees, else INDEX_NONE. */
			bool ReadFillAngle(const FAstArg* Arg, const TCHAR* What, double& OutAngle, int32& OutExpr)
			{
				OutExpr = INDEX_NONE;
				if (!Arg)
				{
					return true;
				}
				const int32 AstIndex = ArgExpr(*Arg, What);
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				FAllowed Allowed;
				Allowed.bPlace = true;
				Allowed.bRandom = true;
				Allowed.bFollow = true;
				Allowed.Where = FillAngleAllows;
				const int32 Node = CompileAs(AstIndex, Allowed, EDim::Angle, What);
				if (Node == INDEX_NONE)
				{
					return false;
				}
				double Degrees = 0;
				if (FoldConstant(Node, Degrees))
				{
					OutAngle = FMath::DegreesToRadians(Degrees);
				}
				else
				{
					OutExpr = Node;
				}
				return true;
			}

			int32 CompilePlace(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim)
			{
				const FString& Name = Call.Name;
				// touches(Name, d): as near(), measured from the shape of the block asked about (EDreamCityExprOp::Reach).
				const bool bTouches = Name == TEXT("touches");
				const bool bNear = Name == TEXT("near") || bTouches;
				const bool bMeasure = bNear || Name == TEXT("dist");
				const bool bInside = Name == TEXT("inside") || Name == TEXT("outside");
				const FString What = Name + TEXT("()");
				if (!Allow(Allowed.bPlace, Call.Pos, *What, Allowed))
				{
					return INDEX_NONE;
				}
				TArray<const FAstArg*> Bound;
				if (!(bNear ? Bind(Call, { TEXT("Name"), TEXT("Distance") }, Bound) : Bind(Call, { TEXT("Name") }, Bound)))
				{
					return INDEX_NONE;
				}
				const FAstExpr* Target = Bound[0] && !Bound[0]->bBraced ? &ExprAt(Bound[0]->Expr) : nullptr;
				const bool bName = Target && Target->Kind == EAstExpr::Name;
				const bool bKnown = bName && (AreaNames.Contains(Target->Text) || RoadNames.Contains(Target->Text) || RailNames.Contains(Target->Text) || (bMeasure && ClassNames.Contains(Target->Text)));
				if (!bKnown)
				{
					const TCHAR* Takes = bMeasure ? TEXT("a road class, a road, water or wall the network names, or an area")
						: bInside ? TEXT("an area, or a road, water or wall the network names that closes on itself")
						: TEXT("a road, water or wall the network names, or an area");
					const FString Why = !bName ? FString()
						: ClassNames.Contains(Target->Text) ? FString::Printf(TEXT(", and %s is a road class"), *Target->Text)
						: FString::Printf(TEXT(", and the city declares no %s"), *Target->Text);
					Error(bName ? Codes::UnknownName : Codes::WrongArgument, Target ? Target->Pos : Call.Pos, FString::Printf(TEXT("%s takes %s%s"), *What, Takes, *Why));
					return INDEX_NONE;
				}
				if (bNear && !Bound[1])
				{
					Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("%s needs a distance, as in %s(%s, 50m)"), *What, *Name, *Target->Text));
					return INDEX_NONE;
				}
				const int32 Within = bNear ? ReadValue(Bound[1], Allowed, EDim::Length, *(What + TEXT("'s distance"))) : INDEX_NONE;
				if (bNear && Within == INDEX_NONE)
				{
					return INDEX_NONE;
				}
				if (bInside && !AreaNames.Contains(Target->Text))
				{
					InsideLines.Emplace(Target->Text, Target->Pos);
				}

				const EDreamCityExprOp Op = bTouches ? EDreamCityExprOp::Reach : bMeasure ? EDreamCityExprOp::Distance : bInside ? EDreamCityExprOp::Inside
					: Name == TEXT("east") ? EDreamCityExprOp::East : EDreamCityExprOp::West;
				int32 Node = Emit(Op);
				(*ExprOut)[Node].Name = FName(Target->Text);
				Dim = Name == TEXT("dist") ? EDim::Length : EDim::Bool;
				if (bNear)
				{
					Node = Emit(EDreamCityExprOp::Less, Node, Within);
				}
				else if (Name == TEXT("outside"))
				{
					Node = Emit(EDreamCityExprOp::Not, Node);
				}
				return Node;
			}

			/** paint(Layer): how much of the city's paint layer lies where it is evaluated, 0 to 1. */
			int32 CompilePaint(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim)
			{
				if (!Allow(Allowed.bPlace, Call.Pos, TEXT("paint()"), Allowed))
				{
					return INDEX_NONE;
				}
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Layer") }, Bound))
				{
					return INDEX_NONE;
				}
				const FAstExpr* Layer = Bound[0] && !Bound[0]->bBraced ? &ExprAt(Bound[0]->Expr) : nullptr;
				if (!Layer || Layer->Kind != EAstExpr::Name)
				{
					Error(Codes::WrongArgument, Layer ? Layer->Pos : Call.Pos, TEXT("paint() takes a layer of the city's paint by name, as in paint(Shops)"));
					return INDEX_NONE;
				}
				if (!bPainted)
				{
					Error(Codes::NotHere, Call.Pos, TEXT("paint() reads the city's paint: name it, as in city Town(Paint = \"Town/Zoning\")"));
					return INDEX_NONE;
				}
				if (City->Paint.FindLayer(FName(Layer->Text)) == INDEX_NONE && !Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Said) { return Said.Code == Codes::PaintNotFound; }))
				{
					Warning(Codes::UnknownName, Layer->Pos, FString::Printf(TEXT("the paint at %s has no layer %s yet: it reads 0 everywhere"), *PaintName, *Layer->Text));
				}
				const int32 Node = Emit(EDreamCityExprOp::Paint);
				(*ExprOut)[Node].Name = FName(Layer->Text);
				Dim = EDim::Scalar;
				return Node;
			}

			virtual int32 CompileOtherCall(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim) override
			{
				const FString& Name = Call.Name;
				if (Name == TEXT("noise"))
				{
					if (!Allow(Allowed.bPlace, Call.Pos, TEXT("noise()"), Allowed))
					{
						return INDEX_NONE;
					}
					TArray<const FAstArg*> Bound;
					if (!Bind(Call, { TEXT("Scale"), TEXT("Octaves"), TEXT("Seed") }, Bound))
					{
						return INDEX_NONE;
					}
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call.Pos, TEXT("noise() needs a Scale, the size of its features, as in noise(240m)"));
						return INDEX_NONE;
					}
					const int32 Scale = ReadValue(Bound[0], Allowed, EDim::Length, TEXT("Scale"));
					const int32 Octaves = Bound[1] ? ReadValue(Bound[1], Allowed, EDim::Scalar, TEXT("Octaves")) : INDEX_NONE;
					const int32 Seed = Bound[2] ? ReadValue(Bound[2], Allowed, EDim::Scalar, TEXT("Seed")) : INDEX_NONE;
					if (Scale == INDEX_NONE || (Bound[1] && Octaves == INDEX_NONE) || (Bound[2] && Seed == INDEX_NONE))
					{
						return INDEX_NONE;
					}
					Dim = EDim::Scalar;
					return Emit(EDreamCityExprOp::Noise, Scale, Octaves, Seed);
				}
				if (Name == TEXT("dist") || Name == TEXT("near") || Name == TEXT("touches") || Name == TEXT("inside") || Name == TEXT("outside") || Name == TEXT("east")
					|| Name == TEXT("west"))
				{
					return CompilePlace(Call, Allowed, Dim);
				}
				if (Name == TEXT("follow"))
				{
					return CompileFollow(Call, Allowed, Dim);
				}
				if (Name == TEXT("paint"))
				{
					return CompilePaint(Call, Allowed, Dim);
				}
				if (Name == TEXT("highest") || Name == TEXT("center"))
				{
					Error(Codes::WrongArgument, Call.Pos, FString::Printf(TEXT("%s is a value, written without brackets"), *Name));
					return INDEX_NONE;
				}
				if (Name == TEXT("every") || Name == TEXT("where"))
				{
					Error(Codes::WrongArgument, Call.Pos, Name == TEXT("every") ? TEXT("every() is a wall's Towers, as in wall(..., Towers = every(40m .. 60m))")
						: TEXT("where() is a wall's Gates, as in wall(..., Gates = where(Arterial))"));
					return INDEX_NONE;
				}
				if (Name == TEXT("palette"))
				{
					Error(Codes::WrongArgument, Call.Pos, TEXT("palette() is a mesh's Tint in a grammar, as in mesh(Kit.Wall, Tint = palette(Rust, Slate)), with the colours in its kit"));
					return INDEX_NONE;
				}
				static const TCHAR* const NotValues[] = { TEXT("line"), TEXT("polygon"), TEXT("circle"), TEXT("rect"), TEXT("spline"), TEXT("splines"), TEXT("grid"), TEXT("organic"),
					TEXT("patchwork"), TEXT("tensor"), TEXT("fields"), TEXT("loop"), TEXT("streets"), TEXT("subdivide"), TEXT("water"), TEXT("wall") };
				for (const TCHAR* Word : NotValues)
				{
					if (Name.Equals(Word, ESearchCase::CaseSensitive))
					{
						Error(Codes::WrongArgument, Call.Pos, FString::Printf(TEXT("%s() is not a value here"), *Name));
						return INDEX_NONE;
					}
				}
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown function %s()"), *Name));
				return INDEX_NONE;
			}
		};
	}

	FDreamCityDctResult Compile(const FStringView Source, const IDreamCityDctSplines* Splines)
	{
		FDreamCityDctResult Result;
		const FLineTable Lines(Source);
		TArray<FToken> Tokens = Text::Lex(Source, Lines, TextCodeTable(), Result.Diagnostics);
		const FDctFile File = Parse(MoveTemp(Tokens), Result.Diagnostics);

		for (const FDctImport& Import : File.Imports)
		{
			Result.Imports.Add({ Import.Path, { Import.Pos.Line, Import.Pos.Column } });
			AddDiagnostic(Result.Diagnostics, Codes::ImportNotResolved, EDreamCityDiagnosticSeverity::Warning, Import.Pos,
				FString::Printf(TEXT("imports are recorded but not resolved yet: %s"), *Import.Path));
		}

		// Meaning is checked once the text parses: a statement that failed to parse would make every use of its names
		// an error of its own.
		if (!Result.HasErrors())
		{
			FChecker Checker(File, Splines, Result.Diagnostics);
			Checker.Run(Result.City);
		}

		Result.Diagnostics.StableSort([](const FDreamCityDiagnostic& A, const FDreamCityDiagnostic& B)
		{
			return A.Line != B.Line ? A.Line < B.Line : A.Column < B.Column;
		});
		return Result;
	}

	FGuid InlineGuid(const FStringView Name)
	{
		const FTCHARToUTF8 Utf8(Name.GetData(), Name.Len());
		const FXxHash128 Hash = FXxHash128::HashBuffer(Utf8.Get(), Utf8.Length());
		return FGuid(static_cast<uint32>(Hash.HashHigh >> 32), static_cast<uint32>(Hash.HashHigh), static_cast<uint32>(Hash.HashLow >> 32), static_cast<uint32>(Hash.HashLow));
	}
}

bool FDreamCityDctResult::HasErrors() const
{
	for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			return true;
		}
	}
	return false;
}
