// Copyright DreamMoon. All Rights Reserved.

// Edits of .dct text (DreamCityDctPatch.h). The file is lexed and parsed by the compiler's own front end, what to change is
// found by name or by identity, and only the spans its tokens stand in are rewritten. What an edit writes follows what is
// around it: the file's line break, its neighbours' indentation, one line or several.

#include "DreamCityDctPatch.h"

#include "Dct/DreamCityDctSyntax.h"
#include "DreamCityDckPatch.h"
#include "Text/DreamCityTextStatements.h"

namespace DreamCity::Dct
{
	namespace
	{
		using namespace DreamCity::Text;

		/** A file read for editing: its tokens, its statements, and every lexing and parsing problem. */
		struct FParsed
		{
			TArray<FToken> Tokens;
			FStatementFile File;
			TArray<FDreamCityDiagnostic> Problems;
		};

		FParsed Parse(const FStringView Source)
		{
			FParsed Out;
			const FLineTable Lines(Source);
			Out.Tokens = Lex(Source, Lines, TextCodeTable(), Out.Problems);
			Out.File = ParseStatements(Out.Tokens, TextCodeTable(), Out.Problems);
			return Out;
		}

		// ------------------------------------------------------------------ lines

		bool IsBlank(const TCHAR Character)
		{
			return Character == TEXT(' ') || Character == TEXT('\t');
		}

		bool IsBlank(const FStringView Source, const int32 Begin, const int32 End)
		{
			for (int32 Index = Begin; Index < End; ++Index)
			{
				if (!IsBlank(Source[Index]))
				{
					return false;
				}
			}
			return true;
		}

		int32 LineStart(const FStringView Source, int32 Offset)
		{
			while (Offset > 0 && Source[Offset - 1] != TEXT('\n'))
			{
				--Offset;
			}
			return Offset;
		}

		/** Where the line break ending the line holding Offset starts, or the end of the text. */
		int32 LineEnd(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && Source[Offset] != TEXT('\n'))
			{
				++Offset;
			}
			if (Offset < Source.Len() && Offset > 0 && Source[Offset - 1] == TEXT('\r'))
			{
				--Offset;
			}
			return Offset;
		}

		int32 NextLineStart(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && Source[Offset] != TEXT('\n'))
			{
				++Offset;
			}
			return FMath::Min(Offset + 1, Source.Len());
		}

		FString IndentOf(const FStringView Source, const int32 Offset)
		{
			const int32 Start = LineStart(Source, Offset);
			int32 End = Start;
			while (End < Source.Len() && IsBlank(Source[End]))
			{
				++End;
			}
			return FString(Source.Mid(Start, End - Start));
		}

		bool StartsLine(const FStringView Source, const int32 Offset)
		{
			return IsBlank(Source, LineStart(Source, Offset), Offset);
		}

		/** Whether nothing but blanks, and perhaps a // comment, follows Offset on its line. */
		bool EndsLine(const FStringView Source, int32 Offset)
		{
			while (Offset < Source.Len() && IsBlank(Source[Offset]))
			{
				++Offset;
			}
			return Offset >= Source.Len() || Source[Offset] == TEXT('\r') || Source[Offset] == TEXT('\n') || Source.Mid(Offset).StartsWith(TEXT("//"));
		}

		/** Whether the line holding Offset holds nothing but blanks. */
		bool IsBlankLine(const FStringView Source, const int32 Offset)
		{
			return IsBlank(Source, LineStart(Source, Offset), LineEnd(Source, Offset));
		}

		FString LineBreakOf(const FStringView Source)
		{
			int32 Index = INDEX_NONE;
			if (Source.FindChar(TEXT('\n'), Index) && Index > 0 && Source[Index - 1] == TEXT('\r'))
			{
				return TEXT("\r\n");
			}
			return TEXT("\n");
		}

		/** One step of indentation: the first indented line's tab or run of spaces; four spaces in a file with none. */
		FString IndentStepOf(const FStringView Source)
		{
			int32 Start = 0;
			while (Start < Source.Len())
			{
				int32 End = Start;
				while (End < Source.Len() && IsBlank(Source[End]))
				{
					++End;
				}
				if (End > Start && End < Source.Len() && Source[End] != TEXT('\r') && Source[End] != TEXT('\n'))
				{
					return Source[Start] == TEXT('\t') ? FString(TEXT("\t")) : FString(Source.Mid(Start, End - Start));
				}
				const int32 Next = NextLineStart(Source, Start);
				if (Next <= Start || Next >= Source.Len())
				{
					break;
				}
				Start = Next;
			}
			return TEXT("    ");
		}

		/** Text that replaces [Begin, End) of the source. */
		struct FSplice
		{
			int32 Begin = 0;
			int32 End = 0;
			FString Text;
		};

		FString Apply(const FStringView Source, TArray<FSplice> Splices)
		{
			Splices.Sort([](const FSplice& A, const FSplice& B) { return A.Begin < B.Begin; });
			FString Out;
			Out.Reserve(Source.Len() + 256);
			int32 At = 0;
			for (const FSplice& Splice : Splices)
			{
				Out.Append(Source.GetData() + At, Splice.Begin - At);
				Out.Append(Splice.Text);
				At = Splice.End;
			}
			Out.Append(Source.GetData() + At, Source.Len() - At);
			return Out;
		}

		// ------------------------------------------------------------------ results

		FDreamCityDctEdit Unchanged(const FStringView Source)
		{
			FDreamCityDctEdit Edit;
			Edit.Text = FString(Source);
			return Edit;
		}

		FDreamCityDctEdit Refused(const FStringView Source, const FString& Why)
		{
			FDreamCityDctEdit Edit = Unchanged(Source);
			Edit.Error = Why;
			return Edit;
		}

		FDreamCityDctEdit Written(FString Text)
		{
			FDreamCityDctEdit Edit;
			Edit.Text = MoveTemp(Text);
			return Edit;
		}

		/** Why a file that does not lex and parse cleanly is not edited: its first problem. */
		bool Clean(const FParsed& Parsed, FString& OutWhy)
		{
			for (const FDreamCityDiagnostic& Problem : Parsed.Problems)
			{
				if (Problem.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					OutWhy = FString::Printf(TEXT("the file does not parse, and is not edited: %s"), *Problem.ToString());
					return false;
				}
			}
			return true;
		}

		// ------------------------------------------------------------------ finding things

		const FStatement* FindCity(const FStatementFile& File)
		{
			for (const int32 Index : File.Top)
			{
				const FStatement& Statement = File.Statements[Index];
				if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("city"))
				{
					return &Statement;
				}
			}
			return nullptr;
		}

		const FStatement* FindChild(const FStatementFile& File, const FStatement& Block, const TFunctionRef<bool(const FStatement&)> Is)
		{
			for (const int32 Index : Block.Children)
			{
				if (Is(File.Statements[Index]))
				{
					return &File.Statements[Index];
				}
			}
			return nullptr;
		}

		const FStatement* FindEdits(const FStatementFile& File, const FStatement& City)
		{
			return FindChild(File, City, [](const FStatement& Each) { return Each.Kind == EStatement::Block && Each.Keyword == TEXT("edits") && Each.Name.IsEmpty(); });
		}

		/** The tokens a statement's value stands in: [First, Last). */
		void ValueTokens(const FParsed& Parsed, const FStatement& Statement, int32& OutFirst, int32& OutLast)
		{
			OutFirst = 0;
			while (OutFirst < Parsed.Tokens.Num() && Parsed.Tokens[OutFirst].Offset < Statement.ValueBegin)
			{
				++OutFirst;
			}
			OutLast = OutFirst;
			while (OutLast < Parsed.Tokens.Num() && Parsed.Tokens[OutLast].Kind != ETokenKind::End && Parsed.Tokens[OutLast].Offset < Statement.ValueEnd)
			{
				++OutLast;
			}
		}

		bool IsPunct(const FToken& Token, const TCHAR* Punct)
		{
			return Token.Kind == ETokenKind::Punct && Token.Text == Punct;
		}

		/** One number of a point as written: where it stands, its minus sign included, and its unit. */
		struct FNumber
		{
			int32 Begin = 0;
			int32 End = 0;
			double Centimetres = 0;
			EUnit Unit = EUnit::None;
		};

		/** A point of a line(...) as written, and its numbers where it is numbers alone. */
		struct FWrittenPoint
		{
			FDreamCityDctLinePoint Read;
			TArray<FNumber> Numbers;
		};

		double PerUnit(const EUnit Unit)
		{
			return Unit == EUnit::Meter ? 100.0 : Unit == EUnit::Centimeter ? 1.0 : Unit == EUnit::Millimeter ? 0.1 : 0.0;
		}

		const TCHAR* UnitText(const EUnit Unit)
		{
			return Unit == EUnit::Centimeter ? TEXT("cm") : Unit == EUnit::Millimeter ? TEXT("mm") : TEXT("m");
		}

		/** A number with its unit, nought too: 0m, never a bare 0, which is no length. */
		FString WithUnit(const double Value, const TCHAR* Unit)
		{
			// + 0.0 makes a negative nought a nought.
			const double Written = Value + 0.0;
			return Written == 0.0 ? FString(TEXT("0")) + Unit : DreamCity::Dck::NumberText(Written, Unit);
		}

		/** A length in Unit, to the centimetre. */
		FString InUnit(const double Centimetres, const EUnit Unit)
		{
			const double Rounded = FMath::RoundToDouble(Centimetres);
			const EUnit Written = PerUnit(Unit) > 0.0 ? Unit : EUnit::Meter;
			return WithUnit(Rounded / PerUnit(Written), UnitText(Written));
		}

		/** The road Road = line(...) of the city's network, and its points as written. */
		bool FindLine(const FParsed& Parsed, const FStringView Road, const FStatement*& OutStatement, TArray<FWrittenPoint>& OutPoints, FString& OutWhy)
		{
			const FStatement* City = FindCity(Parsed.File);
			const FStatement* Network = City ? FindChild(Parsed.File, *City, [](const FStatement& Each) { return Each.Kind == EStatement::Block && Each.Keyword == TEXT("network"); }) : nullptr;
			const FStatement* Statement = Network ? FindChild(Parsed.File, *Network, [Road](const FStatement& Each)
			{
				return Each.Kind == EStatement::Property && FStringView(Each.Name).Equals(Road, ESearchCase::CaseSensitive);
			}) : nullptr;
			if (!Statement)
			{
				OutWhy = FString::Printf(TEXT("the city's network draws no road %s"), *FString(Road));
				return false;
			}
			int32 First = 0;
			int32 Last = 0;
			ValueTokens(Parsed, *Statement, First, Last);
			const TArray<FToken>& Tokens = Parsed.Tokens;
			if (Last - First < 3 || Tokens[First].Kind != ETokenKind::Identifier || Tokens[First].Text != TEXT("line") || !IsPunct(Tokens[First + 1], TEXT("(")))
			{
				OutWhy = FString::Printf(TEXT("road %s is not drawn with line(...) in the text, so its points are not written there to move"), *FString(Road));
				return false;
			}
			OutStatement = Statement;
			OutPoints.Reset();
			int32 At = First + 2;
			while (At < Last && !IsPunct(Tokens[At], TEXT(")")))
			{
				// One argument: to the comma or the bracket that ends it, whatever it holds.
				int32 Depth = 0;
				int32 End = At;
				while (End < Last && !(Depth == 0 && (IsPunct(Tokens[End], TEXT(",")) || IsPunct(Tokens[End], TEXT(")")))))
				{
					Depth += IsPunct(Tokens[End], TEXT("(")) ? 1 : IsPunct(Tokens[End], TEXT(")")) ? -1 : 0;
					++End;
				}
				const bool bNamed = Tokens[At].Kind == ETokenKind::Identifier && At + 1 < End && IsPunct(Tokens[At + 1], TEXT("="));
				if (!bNamed && End > At)
				{
					FWrittenPoint& Point = OutPoints.AddDefaulted_GetRef();
					Point.Read.Begin = Tokens[At].Offset;
					Point.Read.End = Tokens[End - 1].EndOffset;
					// Numbers alone: ( [-]n , [-]n [, [-]n] ), each a length.
					bool bNumbers = IsPunct(Tokens[At], TEXT("(")) && IsPunct(Tokens[End - 1], TEXT(")"));
					int32 Inner = At + 1;
					while (bNumbers && Inner < End - 1)
					{
						FNumber Number;
						Number.Begin = Tokens[Inner].Offset;
						double Sign = 1.0;
						if (IsPunct(Tokens[Inner], TEXT("-")))
						{
							Sign = -1.0;
							++Inner;
						}
						if (Inner >= End - 1 || Tokens[Inner].Kind != ETokenKind::Number || PerUnit(Tokens[Inner].Unit) <= 0.0)
						{
							bNumbers = false;
							break;
						}
						Number.Centimetres = Sign * Tokens[Inner].Number * PerUnit(Tokens[Inner].Unit);
						Number.Unit = Tokens[Inner].Unit;
						Number.End = Tokens[Inner].EndOffset;
						Point.Numbers.Add(Number);
						++Inner;
						if (Inner < End - 1)
						{
							bNumbers = IsPunct(Tokens[Inner], TEXT(","));
							++Inner;
						}
					}
					bNumbers &= Point.Numbers.Num() == 2 || Point.Numbers.Num() == 3;
					Point.Read.bNumbers = bNumbers;
					if (bNumbers)
					{
						Point.Read.Point = FVector(Point.Numbers[0].Centimetres, Point.Numbers[1].Centimetres, Point.Numbers.Num() == 3 ? Point.Numbers[2].Centimetres : 0.0);
						Point.Read.bHeight = Point.Numbers.Num() == 3;
					}
					else
					{
						Point.Numbers.Reset();
					}
				}
				At = End < Last && IsPunct(Tokens[End], TEXT(",")) ? End + 1 : End;
			}
			return true;
		}

		bool OpenLine(const FStringView Source, const FStringView Road, FParsed& Parsed, const FStatement*& OutStatement, TArray<FWrittenPoint>& OutPoints, FString& OutWhy)
		{
			Parsed = Parse(Source);
			return Clean(Parsed, OutWhy) && FindLine(Parsed, Road, OutStatement, OutPoints, OutWhy);
		}

		/** A point as a line(...) writes it, in the units of the point beside it, with a height where it has one. */
		FString PointText(const FVector2D& At, const FWrittenPoint* Beside, const TOptional<double> Height, const EUnit HeightUnit)
		{
			const EUnit X = Beside && Beside->Numbers.Num() >= 2 ? Beside->Numbers[0].Unit : EUnit::Meter;
			const EUnit Y = Beside && Beside->Numbers.Num() >= 2 ? Beside->Numbers[1].Unit : EUnit::Meter;
			FString Text = FString::Printf(TEXT("(%s, %s"), *InUnit(At.X, X), *InUnit(At.Y, Y));
			if (Height.IsSet())
			{
				Text += TEXT(", ") + InUnit(Height.GetValue(), HeightUnit);
			}
			return Text + TEXT(")");
		}

		// ------------------------------------------------------------------ the edits block

		/** The identity a statement of the edits block edits: a junction's or a removal's first argument, a road's name. */
		bool EditsOf(const FStatementFile& File, const FStatement& Statement, FDreamCityId& OutId)
		{
			FString Text;
			if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("road") && Statement.bQuotedName)
			{
				Text = Statement.Name;
			}
			else if (Statement.Kind == EStatement::Call && (Statement.Name == TEXT("junction") || Statement.Name == TEXT("remove")) && File.Calls.IsValidIndex(Statement.Call))
			{
				const FAstCall& Call = File.Calls[Statement.Call];
				for (const FAstArg& Arg : Call.Args)
				{
					if ((Arg.Name.IsEmpty() || Arg.Name == TEXT("Node") || Arg.Name == TEXT("Road")) && File.Exprs.IsValidIndex(Arg.Expr) && File.Exprs[Arg.Expr].Kind == EAstExpr::String)
					{
						Text = File.Exprs[Arg.Expr].Text;
						break;
					}
				}
			}
			return !Text.IsEmpty() && FDreamCityId::Parse(Text, OutId);
		}

		/** Where an edit stands to be written over: the statement, and the // note after it where nothing else follows it on its line. */
		void SpanOf(const FStringView Source, const FStatement& Statement, int32& OutBegin, int32& OutEnd)
		{
			OutBegin = Statement.Begin;
			OutEnd = Statement.End;
			if (EndsLine(Source, Statement.End))
			{
				OutEnd = LineEnd(Source, Statement.End);
				while (OutEnd > Statement.End && IsBlank(Source[OutEnd - 1]))
				{
					--OutEnd;
				}
			}
		}

		/** A note as it follows what it is about: on one line. */
		FString NoteText(const FStringView Note)
		{
			FString Text = FString(Note).Replace(TEXT("\r"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" ")).TrimStartAndEnd();
			return Text.IsEmpty() ? FString() : TEXT("  // ") + Text;
		}

		/** The indentation of a block's statements: that of the first one starting a line, or the block's one step in. */
		FString ChildIndentOf(const FStringView Source, const FStatementFile& File, const FStatement& Block)
		{
			for (const int32 Index : Block.Children)
			{
				const FStatement& Child = File.Statements[Index];
				if (StartsLine(Source, Child.Begin))
				{
					return IndentOf(Source, Child.Begin);
				}
			}
			return IndentOf(Source, Block.Begin) + IndentStepOf(Source);
		}

		/**
		 * Writes Text, with Note after it, into the city's edits -- or the city's block of another Keyword: over Existing where it
		 * is given -- the note after it with it -- else after the block's last statement, on a line of its own where that ends its
		 * line; into an empty block, on lines of its own; the block made before the city's closing brace where there is none.
		 */
		FDreamCityDctEdit WriteIntoEdits(const FStringView Source, const FParsed& Parsed, const FStatement& City, const FStatement* Edits, const FStatement* Existing,
			const FString& Text, const FStringView Note, const TCHAR* const Keyword = TEXT("edits"))
		{
			const FString Break = LineBreakOf(Source);
			const FString Noted = NoteText(Note);
			if (Existing)
			{
				int32 Begin = 0;
				int32 End = 0;
				SpanOf(Source, *Existing, Begin, End);
				const bool bNote = EndsLine(Source, Existing->End);
				return Written(Apply(Source, { FSplice{ Begin, End, Text + (bNote ? Noted : FString()) } }));
			}
			if (Edits && Edits->CloseBrace != INDEX_NONE)
			{
				const FString Indent = ChildIndentOf(Source, Parsed.File, *Edits);
				if (!Edits->Children.IsEmpty())
				{
					const FStatement& Last = Parsed.File.Statements[Edits->Children.Last()];
					if (EndsLine(Source, Last.End))
					{
						const int32 At = LineEnd(Source, Last.End);
						return Written(Apply(Source, { FSplice{ At, At, Break + Indent + Text + Noted } }));
					}
					return Written(Apply(Source, { FSplice{ Last.End, Last.End, TEXT(" ") + Text } }));
				}
				if (StartsLine(Source, Edits->CloseBrace) && Edits->CloseBrace > Edits->OpenBrace)
				{
					const int32 At = LineStart(Source, Edits->CloseBrace);
					return Written(Apply(Source, { FSplice{ At, At, Indent + Text + Noted + Break } }));
				}
				// edits { } on one line: opened out over lines of its own.
				return Written(Apply(Source, { FSplice{ Edits->OpenBrace + 1, Edits->CloseBrace, Break + Indent + Text + Noted + Break + IndentOf(Source, Edits->Begin) } }));
			}
			if (City.CloseBrace == INDEX_NONE)
			{
				return Refused(Source, TEXT("the city's block is not closed"));
			}
			const FString Indent = ChildIndentOf(Source, Parsed.File, City);
			const FString Step = IndentStepOf(Source);
			if (!StartsLine(Source, City.CloseBrace))
			{
				return Written(Apply(Source, { FSplice{ City.CloseBrace, City.CloseBrace, FString(Keyword) + TEXT(" { ") + Text + TEXT(" } ") } }));
			}
			const int32 At = LineStart(Source, City.CloseBrace);
			// A blank line before it, where the city's last line has none after it.
			const bool bGap = At > 0 && !IsBlankLine(Source, At - 1);
			const FString Block = (bGap ? Break : FString()) + Indent + Keyword + TEXT(" {") + Break + Indent + Step + Text + Noted + Break + Indent + TEXT("}") + Break;
			return Written(Apply(Source, { FSplice{ At, At, Block } }));
		}

		/** The city and its edits block, in a file that parses cleanly. */
		bool OpenEdits(const FStringView Source, FParsed& Parsed, const FStatement*& OutCity, const FStatement*& OutEdits, FString& OutWhy)
		{
			Parsed = Parse(Source);
			if (!Clean(Parsed, OutWhy))
			{
				return false;
			}
			OutCity = FindCity(Parsed.File);
			if (!OutCity)
			{
				OutWhy = TEXT("the file holds no city");
				return false;
			}
			OutEdits = FindEdits(Parsed.File, *OutCity);
			return true;
		}

		/** Takes a statement of the edits block out -- its line, its note with it, where it stands alone on it -- and the block
		 *  with it where nothing else is left in it. */
		FDreamCityDctEdit RemoveFromEdits(const FStringView Source, const FParsed& Parsed, const FStatement& Edits, const FStatement& Statement)
		{
			const FStatement& Taken = Edits.Children.Num() == 1 ? Edits : Statement;
			if (StartsLine(Source, Taken.Begin) && EndsLine(Source, Taken.End))
			{
				int32 Begin = LineStart(Source, Taken.Begin);
				const int32 End = NextLineStart(Source, Taken.End);
				if (Begin > 0 && (End == 0 || Source[End - 1] != TEXT('\n')))
				{
					// The file's last line, with no line break of its own: the one before it goes instead.
					Begin = LineEnd(Source, Begin - 1);
				}
				return Written(Apply(Source, { FSplice{ Begin, End, FString() } }));
			}
			int32 End = Taken.End;
			while (End < Source.Len() && IsBlank(Source[End]))
			{
				++End;
			}
			return Written(Apply(Source, { FSplice{ Taken.Begin, End, FString() } }));
		}

		FString Pair(const FVector2D& Value)
		{
			return FString::Printf(TEXT("(%s, %s)"), *LengthText(Value.X), *LengthText(Value.Y));
		}

		FString HeadingText(const double Radians)
		{
			double Degrees = FMath::RadiansToDegrees(Radians);
			Degrees = FMath::Fmod(Degrees, 360.0);
			Degrees = Degrees > 180.0 ? Degrees - 360.0 : Degrees <= -180.0 ? Degrees + 360.0 : Degrees;
			return WithUnit(FMath::RoundToDouble(Degrees * 100.0) / 100.0, TEXT("deg"));
		}

		FString FillText(const int32 Pass)
		{
			return Pass == 1 ? TEXT(", Fill = Patch") : Pass == 2 ? TEXT(", Fill = Infill") : TEXT("");
		}
	}

	FString LengthText(const double Centimetres)
	{
		return WithUnit(FMath::RoundToDouble(Centimetres) / 100.0, TEXT("m"));
	}

	FString EditText(const FDreamCityJunctionEdit& Edit)
	{
		return FString::Printf(TEXT("junction(\"%s\", Near = %s, By = %s);"), *Edit.Node.ToString(), *Pair(Edit.Near), *Pair(Edit.By));
	}

	FString EditText(const FDreamCityRoadEdit& Edit)
	{
		const FString Where = FString::Printf(TEXT("Near = %s, Heading = %s%s"), *Pair(Edit.Near), *HeadingText(Edit.Heading), *FillText(Edit.Pass));
		if (Edit.bRemove)
		{
			return FString::Printf(TEXT("remove(\"%s\", %s);"), *Edit.Road.ToString(), *Where);
		}
		FString Bends;
		for (const FDreamCityRoadBend& Bend : Edit.Bends)
		{
			Bends += FString::Printf(TEXT(" bend(%s, %s);"), *LengthText(Bend.Along), *LengthText(Bend.Left));
		}
		return FString::Printf(TEXT("road \"%s\"(%s) {%s }"), *Edit.Road.ToString(), *Where, *Bends);
	}

	bool ReadLine(const FStringView Source, const FStringView Road, TArray<FDreamCityDctLinePoint>& OutPoints, FString& OutError)
	{
		FParsed Parsed;
		const FStatement* Statement = nullptr;
		TArray<FWrittenPoint> Points;
		if (!OpenLine(Source, Road, Parsed, Statement, Points, OutError))
		{
			return false;
		}
		OutPoints.Reset();
		for (const FWrittenPoint& Point : Points)
		{
			OutPoints.Add(Point.Read);
		}
		return true;
	}

	FDreamCityDctEdit SetLinePoint(const FStringView Source, const FStringView Road, const int32 Point, const FVector2D& At)
	{
		FParsed Parsed;
		const FStatement* Statement = nullptr;
		TArray<FWrittenPoint> Points;
		FString Why;
		if (!OpenLine(Source, Road, Parsed, Statement, Points, Why))
		{
			return Refused(Source, Why);
		}
		if (!Points.IsValidIndex(Point))
		{
			return Refused(Source, FString::Printf(TEXT("road %s has %d points, and no point %d"), *FString(Road), Points.Num(), Point));
		}
		const FWrittenPoint& Moved = Points[Point];
		if (!Moved.Read.bNumbers)
		{
			return Refused(Source, FString::Printf(TEXT("point %d of road %s is not written as numbers alone, and is moved by hand in the text"), Point, *FString(Road)));
		}
		return Written(Apply(Source, {
			FSplice{ Moved.Numbers[0].Begin, Moved.Numbers[0].End, InUnit(At.X, Moved.Numbers[0].Unit) },
			FSplice{ Moved.Numbers[1].Begin, Moved.Numbers[1].End, InUnit(At.Y, Moved.Numbers[1].Unit) } }));
	}

	FDreamCityDctEdit InsertLinePoint(const FStringView Source, const FStringView Road, const int32 Before, const FVector2D& At)
	{
		FParsed Parsed;
		const FStatement* Statement = nullptr;
		TArray<FWrittenPoint> Points;
		FString Why;
		if (!OpenLine(Source, Road, Parsed, Statement, Points, Why))
		{
			return Refused(Source, Why);
		}
		if (Before < 0 || Before > Points.Num() || Points.IsEmpty())
		{
			return Refused(Source, FString::Printf(TEXT("road %s has %d points: a point goes before one of them, or after the last"), *FString(Road), Points.Num()));
		}
		const FWrittenPoint* Previous = Points.IsValidIndex(Before - 1) ? &Points[Before - 1] : nullptr;
		const FWrittenPoint* Next = Points.IsValidIndex(Before) ? &Points[Before] : nullptr;
		const FWrittenPoint* Beside = Previous && Previous->Read.bNumbers ? Previous : Next && Next->Read.bNumbers ? Next : nullptr;
		// Its height between its neighbours', as it lies between them; or theirs.
		TOptional<double> Height;
		EUnit HeightUnit = EUnit::Meter;
		const bool bFromPrevious = Previous && Previous->Read.bNumbers && Previous->Read.bHeight;
		const bool bFromNext = Next && Next->Read.bNumbers && Next->Read.bHeight;
		if (bFromPrevious && bFromNext)
		{
			const FVector2D A(Previous->Read.Point);
			const FVector2D AB = FVector2D(Next->Read.Point) - A;
			const double T = AB.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(At - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			Height = FMath::Lerp(Previous->Read.Point.Z, Next->Read.Point.Z, T);
			HeightUnit = Previous->Numbers[2].Unit;
		}
		else if (bFromPrevious || bFromNext)
		{
			const FWrittenPoint& From = bFromPrevious ? *Previous : *Next;
			Height = From.Read.Point.Z;
			HeightUnit = From.Numbers[2].Unit;
		}
		const FString Text = PointText(At, Beside, Height, HeightUnit);
		const FString Break = LineBreakOf(Source);
		if (Next)
		{
			// Before the point after it: on a line of its own where that point has one.
			if (StartsLine(Source, Next->Read.Begin))
			{
				const int32 Line = LineStart(Source, Next->Read.Begin);
				return Written(Apply(Source, { FSplice{ Line, Line, IndentOf(Source, Next->Read.Begin) + Text + TEXT(",") + Break } }));
			}
			return Written(Apply(Source, { FSplice{ Next->Read.Begin, Next->Read.Begin, Text + TEXT(", ") } }));
		}
		// After the last point: on a line of its own where it ends its line with its comma.
		int32 Comma = Previous->Read.End;
		while (Comma < Source.Len() && IsBlank(Source[Comma]))
		{
			++Comma;
		}
		if (StartsLine(Source, Previous->Read.Begin) && Comma < Source.Len() && Source[Comma] == TEXT(',') && EndsLine(Source, Comma + 1))
		{
			const int32 Line = NextLineStart(Source, Comma);
			return Written(Apply(Source, { FSplice{ Line, Line, IndentOf(Source, Previous->Read.Begin) + Text + TEXT(",") + Break } }));
		}
		return Written(Apply(Source, { FSplice{ Previous->Read.End, Previous->Read.End, TEXT(", ") + Text } }));
	}

	FDreamCityDctEdit RemoveLinePoint(const FStringView Source, const FStringView Road, const int32 Point)
	{
		FParsed Parsed;
		const FStatement* Statement = nullptr;
		TArray<FWrittenPoint> Points;
		FString Why;
		if (!OpenLine(Source, Road, Parsed, Statement, Points, Why))
		{
			return Refused(Source, Why);
		}
		if (!Points.IsValidIndex(Point))
		{
			return Refused(Source, FString::Printf(TEXT("road %s has %d points, and no point %d"), *FString(Road), Points.Num(), Point));
		}
		if (Points.Num() <= 2)
		{
			return Refused(Source, FString::Printf(TEXT("road %s would be left with fewer than two points"), *FString(Road)));
		}
		const FDreamCityDctLinePoint& Taken = Points[Point].Read;
		// Alone on its line with its comma: the line goes.
		int32 After = Taken.End;
		while (After < Source.Len() && IsBlank(Source[After]))
		{
			++After;
		}
		const bool bComma = After < Source.Len() && Source[After] == TEXT(',');
		if (StartsLine(Source, Taken.Begin) && bComma && EndsLine(Source, After + 1))
		{
			return Written(Apply(Source, { FSplice{ LineStart(Source, Taken.Begin), NextLineStart(Source, After), FString() } }));
		}
		// Else with the comma before it, or, the first, the comma after it.
		if (Point > 0)
		{
			return Written(Apply(Source, { FSplice{ Points[Point - 1].Read.End, Taken.End, FString() } }));
		}
		return Written(Apply(Source, { FSplice{ Taken.Begin, Points[1].Read.Begin, FString() } }));
	}

	FDreamCityDctEdit SetStreetName(const FStringView Source, const FDreamCityId& Street, const FStringView Name, const FStringView Stem)
	{
		FParsed Parsed = Parse(Source);
		FString Why;
		if (!Clean(Parsed, Why))
		{
			return Refused(Source, Why);
		}
		const FStatement* City = FindCity(Parsed.File);
		if (!City)
		{
			return Refused(Source, TEXT("the file holds no city"));
		}
		if (Name.IsEmpty() == Stem.IsEmpty())
		{
			return Refused(Source, TEXT("a street of the streets block is given a name or a stem, one of them"));
		}
		const FString Id = Street.ToString();
		const FStatement* Streets = FindChild(Parsed.File, *City, [](const FStatement& Each)
		{
			return Each.Kind == EStatement::Block && Each.Keyword == TEXT("streets") && Each.Name.IsEmpty();
		});
		const FStatement* Existing = Streets ? FindChild(Parsed.File, *Streets, [&Id](const FStatement& Each)
		{
			return Each.Kind == EStatement::Block && Each.Keyword == TEXT("street") && Each.Name == Id;
		}) : nullptr;
		const FString Value = FString(Name.IsEmpty() ? Stem : Name).Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
		const FString Text = FString::Printf(TEXT("street \"%s\" { %s = \"%s\"; }"), *Id, Name.IsEmpty() ? TEXT("Stem") : TEXT("Name"), *Value);
		return WriteIntoEdits(Source, Parsed, *City, Streets, Existing, Text, FStringView(), TEXT("streets"));
	}

	FDreamCityDctEdit SetEdit(const FStringView Source, const FDreamCityJunctionEdit& Edit, const FStringView Note)
	{
		FParsed Parsed;
		const FStatement* City = nullptr;
		const FStatement* Edits = nullptr;
		FString Why;
		if (!OpenEdits(Source, Parsed, City, Edits, Why))
		{
			return Refused(Source, Why);
		}
		const FStatement* Existing = Edits ? FindChild(Parsed.File, *Edits, [&Parsed, &Edit](const FStatement& Each)
		{
			FDreamCityId Id;
			return EditsOf(Parsed.File, Each, Id) && Id == Edit.Node;
		}) : nullptr;
		return WriteIntoEdits(Source, Parsed, *City, Edits, Existing, EditText(Edit), Note);
	}

	FDreamCityDctEdit SetEdit(const FStringView Source, const FDreamCityRoadEdit& Edit, const FStringView Note)
	{
		if (!Edit.bRemove && Edit.Bends.IsEmpty())
		{
			return Refused(Source, FString::Printf(TEXT("the edit of road %s bends it nowhere"), *Edit.Road.ToString()));
		}
		FParsed Parsed;
		const FStatement* City = nullptr;
		const FStatement* Edits = nullptr;
		FString Why;
		if (!OpenEdits(Source, Parsed, City, Edits, Why))
		{
			return Refused(Source, Why);
		}
		const FStatement* Existing = Edits ? FindChild(Parsed.File, *Edits, [&Parsed, &Edit](const FStatement& Each)
		{
			FDreamCityId Id;
			return EditsOf(Parsed.File, Each, Id) && Id == Edit.Road;
		}) : nullptr;
		return WriteIntoEdits(Source, Parsed, *City, Edits, Existing, EditText(Edit), Note);
	}

	FDreamCityDctEdit RemoveEdit(const FStringView Source, const FDreamCityId& Id)
	{
		FParsed Parsed;
		const FStatement* City = nullptr;
		const FStatement* Edits = nullptr;
		FString Why;
		if (!OpenEdits(Source, Parsed, City, Edits, Why))
		{
			return Refused(Source, Why);
		}
		const FStatement* Existing = Edits ? FindChild(Parsed.File, *Edits, [&Parsed, &Id](const FStatement& Each)
		{
			FDreamCityId Of;
			return EditsOf(Parsed.File, Each, Of) && Of == Id;
		}) : nullptr;
		if (!Existing)
		{
			return Refused(Source, FString::Printf(TEXT("the city's edits hold no edit of %s"), *Id.ToString()));
		}
		return RemoveFromEdits(Source, Parsed, *Edits, *Existing);
	}

	FDreamCityDctEdit SetStreet(const FStringView Source, const FStringView Name, const TConstArrayView<FVector2D> Points, const FName Class, const bool bInfill, const FStringView Note)
	{
		const FString Street(Name);
		if (!DreamCity::Dck::IsName(Street))
		{
			return Refused(Source, FString::Printf(TEXT("%s is no name a street can have: a letter, then letters, digits and _"), *Street));
		}
		if (Points.Num() < 2)
		{
			return Refused(Source, FString::Printf(TEXT("street %s needs at least 2 points"), *Street));
		}
		if (Class.IsNone() || !DreamCity::Dck::IsName(Class.ToString()))
		{
			return Refused(Source, FString::Printf(TEXT("street %s needs a class"), *Street));
		}
		FParsed Parsed;
		const FStatement* City = nullptr;
		const FStatement* Edits = nullptr;
		FString Why;
		if (!OpenEdits(Source, Parsed, City, Edits, Why))
		{
			return Refused(Source, Why);
		}
		TArray<FString> Texts;
		for (const FVector2D& Point : Points)
		{
			Texts.Add(Pair(Point));
		}
		const FString Text = FString::Printf(TEXT("street %s = line(%s, Class = %s%s);"), *Street, *FString::Join(Texts, TEXT(", ")), *Class.ToString(),
			bInfill ? TEXT(", Infill = true") : TEXT(""));
		const FStatement* Existing = Edits ? FindChild(Parsed.File, *Edits, [&Street](const FStatement& Each)
		{
			return Each.Kind == EStatement::Declaration && Each.Keyword == TEXT("street") && Each.Name == Street;
		}) : nullptr;
		return WriteIntoEdits(Source, Parsed, *City, Edits, Existing, Text, Note);
	}

	FDreamCityDctEdit RemoveStreet(const FStringView Source, const FStringView Name)
	{
		const FString Street(Name);
		FParsed Parsed;
		const FStatement* City = nullptr;
		const FStatement* Edits = nullptr;
		FString Why;
		if (!OpenEdits(Source, Parsed, City, Edits, Why))
		{
			return Refused(Source, Why);
		}
		const FStatement* Existing = Edits ? FindChild(Parsed.File, *Edits, [&Street](const FStatement& Each)
		{
			return Each.Kind == EStatement::Declaration && Each.Keyword == TEXT("street") && Each.Name == Street;
		}) : nullptr;
		if (!Existing)
		{
			return Refused(Source, FString::Printf(TEXT("the city's edits add no street %s"), *Street));
		}
		return RemoveFromEdits(Source, Parsed, *Edits, *Existing);
	}
}
