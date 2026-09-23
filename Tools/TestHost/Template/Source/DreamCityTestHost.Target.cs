// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

/*
 * The game target of the DreamCity test host.
 *
 * Nothing builds this one: dcc.ps1 only ever builds DreamCityTestHostEditor, and a runtime check runs
 * that editor binary with -game. It is here so the host is an ordinary, complete project.
 *
 * Building it is expensive: a game target against a source engine is monolithic and defaults to a
 * unique build environment, which compiles the whole engine again into this project.
 */
public class DreamCityTestHostTarget : TargetRules
{
	public DreamCityTestHostTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("DreamCityTestHost");
	}
}
