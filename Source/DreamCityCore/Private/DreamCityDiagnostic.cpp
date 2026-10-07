// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDiagnostic.h"

const TCHAR* FDreamCityDiagnostic::SeverityName(const EDreamCityDiagnosticSeverity Severity)
{
	switch (Severity)
	{
	case EDreamCityDiagnosticSeverity::Info:
		return TEXT("info");
	case EDreamCityDiagnosticSeverity::Warning:
		return TEXT("warning");
	default:
		return TEXT("error");
	}
}

FString FDreamCityDiagnostic::ToString() const
{
	const FString Where = Line > 0 ? FString::Printf(TEXT("%s%d:%d: "), File.IsEmpty() ? TEXT("") : *(File + TEXT(":")), Line, Column)
		: (File.IsEmpty() ? FString() : File + TEXT(": "));
	return FString::Printf(TEXT("%s%s %s: %s"), *Where, SeverityName(Severity), *Code, *Message);
}
