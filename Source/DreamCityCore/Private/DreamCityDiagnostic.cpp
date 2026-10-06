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
	if (Line <= 0)
	{
		return FString::Printf(TEXT("%s %s: %s"), SeverityName(Severity), *Code, *Message);
	}
	return FString::Printf(TEXT("%d:%d: %s %s: %s"), Line, Column, SeverityName(Severity), *Code, *Message);
}
