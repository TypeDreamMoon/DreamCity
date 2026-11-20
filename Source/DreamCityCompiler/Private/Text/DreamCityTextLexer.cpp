// Copyright DreamMoon. All Rights Reserved.

#include "Text/DreamCityTextSyntax.h"

#include "Algo/BinarySearch.h"
#include "Misc/Parse.h"

namespace DreamCity::Text
{
	FLineTable::FLineTable(const FStringView Source)
	{
		Starts.Add(0);
		for (int32 Index = 0; Index < Source.Len(); ++Index)
		{
			if (Source[Index] == TEXT('\n'))
			{
				Starts.Add(Index + 1);
			}
		}
	}

	FSourcePos FLineTable::At(const int32 Offset) const
	{
		int32 Line = Algo::UpperBound(Starts, Offset) - 1;
		Line = FMath::Max(Line, 0);
		FSourcePos Pos;
		Pos.Line = Line + 1;
		Pos.Column = Offset - Starts[Line] + 1;
		return Pos;
	}

	void AddDiagnostic(TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FSourcePos& Pos, const FString& Message)
	{
		FDreamCityDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.Line = Pos.Line;
		Diagnostic.Column = Pos.Column;
		Diagnostic.Message = Message;
	}

	namespace
	{
		bool IsDigit(const TCHAR Character)
		{
			return Character >= TEXT('0') && Character <= TEXT('9');
		}

		bool IsLetter(const TCHAR Character)
		{
			return (Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('A') && Character <= TEXT('Z')) || Character == TEXT('_');
		}

		bool IsHex(const TCHAR Character)
		{
			return IsDigit(Character) || (Character >= TEXT('a') && Character <= TEXT('f')) || (Character >= TEXT('A') && Character <= TEXT('F'));
		}

		// Longest first, so "->" is not read as "-" then ">".
		const TCHAR* const Puncts[] =
		{
			TEXT("->"), TEXT(".."), TEXT("<="), TEXT(">="), TEXT("=="), TEXT("!="), TEXT("&&"), TEXT("||"),
			TEXT("("), TEXT(")"), TEXT("{"), TEXT("}"), TEXT("["), TEXT("]"), TEXT("<"), TEXT(">"), TEXT(","), TEXT(";"),
			TEXT(":"), TEXT("="), TEXT("."), TEXT("+"), TEXT("-"), TEXT("*"), TEXT("/"), TEXT("!"), TEXT("?"), TEXT("~"),
			// Plus-minus, U+00B1: a +/- b.
			TEXT("\x00B1"),
		};
	}

	TArray<FToken> Lex(const FStringView Source, const FLineTable& Lines, const FTextCodes& Codes, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TArray<FToken> Tokens;
		const int32 Length = Source.Len();
		int32 Position = 0;
		const auto At = [&Source, Length](const int32 Index)
		{
			return Index < Length ? Source[Index] : TEXT('\0');
		};

		while (Position < Length)
		{
			const TCHAR Character = Source[Position];
			if (Character == TEXT(' ') || Character == TEXT('\t') || Character == TEXT('\r') || Character == TEXT('\n'))
			{
				++Position;
				continue;
			}
			if (Character == TEXT('/') && At(Position + 1) == TEXT('/'))
			{
				while (Position < Length && Source[Position] != TEXT('\n'))
				{
					++Position;
				}
				continue;
			}
			if (Character == TEXT('/') && At(Position + 1) == TEXT('*'))
			{
				const int32 Start = Position;
				Position += 2;
				while (Position < Length && !(Source[Position] == TEXT('*') && At(Position + 1) == TEXT('/')))
				{
					++Position;
				}
				if (Position >= Length)
				{
					AddDiagnostic(Diagnostics, Codes.UnterminatedComment, EDreamCityDiagnosticSeverity::Error, Lines.At(Start), TEXT("a /* comment is never closed"));
					break;
				}
				Position += 2;
				continue;
			}

			FToken Token;
			Token.Pos = Lines.At(Position);
			Token.Offset = Position;
			const int32 Start = Position;

			if (IsDigit(Character))
			{
				while (IsDigit(At(Position)))
				{
					++Position;
				}
				// "30..90" is a range, not a decimal point.
				if (At(Position) == TEXT('.') && IsDigit(At(Position + 1)))
				{
					++Position;
					while (IsDigit(At(Position)))
					{
						++Position;
					}
				}
				Token.Kind = ETokenKind::Number;
				Token.Number = FCString::Atod(*FString(Source.Mid(Start, Position - Start)));
				if (At(Position) == TEXT('%'))
				{
					Token.Unit = EUnit::Percent;
					++Position;
				}
				else if (IsLetter(At(Position)))
				{
					const int32 UnitStart = Position;
					while (IsLetter(At(Position)) || IsDigit(At(Position)))
					{
						++Position;
					}
					// A speed's unit runs over its slash, 25km/h or 2m/s: only those, so 4m/lot.width still divides.
					const auto Over = [&At, &Source, Position](const TCHAR* Per)
					{
						const int32 PerLength = FCString::Strlen(Per);
						return At(Position) == TEXT('/') && Source.Mid(Position + 1, PerLength).Equals(Per, ESearchCase::CaseSensitive)
							&& !IsLetter(At(Position + 1 + PerLength)) && !IsDigit(At(Position + 1 + PerLength));
					};
					FStringView Unit = Source.Mid(UnitStart, Position - UnitStart);
					if ((Unit.Equals(TEXT("m"), ESearchCase::CaseSensitive) && Over(TEXT("s"))) || (Unit.Equals(TEXT("km"), ESearchCase::CaseSensitive) && Over(TEXT("h"))))
					{
						Position += 2;
						Unit = Source.Mid(UnitStart, Position - UnitStart);
					}
					if (Unit.Equals(TEXT("m/s"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::MeterPerSecond;
					}
					else if (Unit.Equals(TEXT("km/h"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::KilometerPerHour;
					}
					else if (Unit.Equals(TEXT("s"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Second;
					}
					else if (Unit.Equals(TEXT("min"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Minute;
					}
					else if (Unit.Equals(TEXT("kg"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Kilogram;
					}
					else if (Unit.Equals(TEXT("m"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Meter;
					}
					else if (Unit.Equals(TEXT("cm"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Centimeter;
					}
					else if (Unit.Equals(TEXT("mm"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Millimeter;
					}
					else if (Unit.Equals(TEXT("deg"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::Degree;
					}
					else if (Unit.Equals(TEXT("m2"), ESearchCase::CaseSensitive))
					{
						Token.Unit = EUnit::SquareMeter;
					}
					else
					{
						AddDiagnostic(Diagnostics, Codes.BadNumber, EDreamCityDiagnosticSeverity::Error, Lines.At(UnitStart),
							FString::Printf(TEXT("unknown unit '%.*s': lengths are m, cm or mm, angles deg, areas m2, ratios %%, times s or min, masses kg, speeds m/s or km/h"), Unit.Len(), Unit.GetData()));
					}
				}
				Token.Text = FString(Source.Mid(Start, Position - Start));
				Token.EndOffset = Position;
				Tokens.Add(MoveTemp(Token));
				continue;
			}

			if (IsLetter(Character))
			{
				while (IsLetter(At(Position)) || IsDigit(At(Position)))
				{
					++Position;
				}
				Token.Kind = ETokenKind::Identifier;
				Token.Text = FString(Source.Mid(Start, Position - Start));
				Token.EndOffset = Position;
				Tokens.Add(MoveTemp(Token));
				continue;
			}

			if (Character == TEXT('"'))
			{
				++Position;
				bool bClosed = false;
				while (Position < Length)
				{
					const TCHAR Inside = Source[Position];
					if (Inside == TEXT('"'))
					{
						++Position;
						bClosed = true;
						break;
					}
					if (Inside == TEXT('\n') || Inside == TEXT('\r'))
					{
						break;
					}
					if (Inside != TEXT('\\'))
					{
						Token.Text.AppendChar(Inside);
						Token.SourceOffsets.Add(Position);
						++Position;
						continue;
					}
					const int32 Escape = Position;
					const TCHAR Next = At(Position + 1);
					TCHAR Resolved = 0;
					int32 Consumed = 2;
					switch (Next)
					{
					case TEXT('"'):
						Resolved = TEXT('"');
						break;
					case TEXT('\\'):
						Resolved = TEXT('\\');
						break;
					case TEXT('n'):
						Resolved = TEXT('\n');
						break;
					case TEXT('t'):
						Resolved = TEXT('\t');
						break;
					case TEXT('u'):
						if (IsHex(At(Position + 2)) && IsHex(At(Position + 3)) && IsHex(At(Position + 4)) && IsHex(At(Position + 5)))
						{
							Resolved = static_cast<TCHAR>(FParse::HexNumber(*FString(Source.Mid(Position + 2, 4))));
							Consumed = 6;
						}
						break;
					default:
						break;
					}
					if (Resolved == 0)
					{
						AddDiagnostic(Diagnostics, Codes.BadEscape, EDreamCityDiagnosticSeverity::Error, Lines.At(Escape),
							TEXT("unknown escape: strings take \\\", \\\\, \\n, \\t and \\uXXXX"));
						Consumed = Next == TEXT('\0') ? 1 : 2;
					}
					else
					{
						Token.Text.AppendChar(Resolved);
						Token.SourceOffsets.Add(Escape);
					}
					Position += Consumed;
				}
				if (!bClosed)
				{
					AddDiagnostic(Diagnostics, Codes.UnterminatedString, EDreamCityDiagnosticSeverity::Error, Token.Pos, TEXT("a string is not closed before the end of the line"));
				}
				Token.Kind = ETokenKind::String;
				Token.EndOffset = Position;
				Tokens.Add(MoveTemp(Token));
				continue;
			}

			bool bMatched = false;
			for (const TCHAR* Punct : Puncts)
			{
				const int32 PunctLength = FCString::Strlen(Punct);
				if (Source.Mid(Position, PunctLength).Equals(FStringView(Punct, PunctLength), ESearchCase::CaseSensitive))
				{
					Token.Kind = ETokenKind::Punct;
					Token.Text = Punct;
					Position += PunctLength;
					Token.EndOffset = Position;
					Tokens.Add(MoveTemp(Token));
					bMatched = true;
					break;
				}
			}
			if (!bMatched)
			{
				AddDiagnostic(Diagnostics, Codes.UnknownCharacter, EDreamCityDiagnosticSeverity::Error, Token.Pos,
					FString::Printf(TEXT("unexpected character '%c' (U+%04X)"), Character, static_cast<uint32>(Character)));
				++Position;
			}
		}

		FToken End;
		End.Kind = ETokenKind::End;
		End.Pos = Lines.At(Length);
		End.Offset = Length;
		End.EndOffset = Length;
		Tokens.Add(MoveTemp(End));
		return Tokens;
	}
}
