// Copyright DreamMoon. All Rights Reserved.

#include "Dct/DreamCityDctSyntax.h"

#include "DreamCityDctCodes.h"

namespace DreamCity::Dct
{
	namespace Codes = DreamCity::DctCodes;

	const Text::FTextCodes& TextCodeTable()
	{
		static const Text::FTextCodes Table = []
		{
			Text::FTextCodes Out;
			Out.UnknownCharacter = Codes::UnknownCharacter;
			Out.UnterminatedString = Codes::UnterminatedString;
			Out.UnterminatedComment = Codes::UnterminatedComment;
			Out.BadNumber = Codes::BadNumber;
			Out.BadEscape = Codes::BadEscape;
			Out.Expected = Codes::Expected;
			Out.UnexpectedToken = Codes::UnexpectedToken;
			Out.UnknownName = Codes::UnknownName;
			Out.UnknownArgument = Codes::UnknownArgument;
			Out.MissingArgument = Codes::MissingArgument;
			Out.WrongArgument = Codes::WrongArgument;
			Out.DuplicateArgument = Codes::DuplicateArgument;
			Out.Dimension = Codes::Dimension;
			Out.NotHere = Codes::NotHere;
			return Out;
		}();
		return Table;
	}

	FDctFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		return Text::ParseStatements(MoveTemp(Tokens), TextCodeTable(), Diagnostics);
	}
}
