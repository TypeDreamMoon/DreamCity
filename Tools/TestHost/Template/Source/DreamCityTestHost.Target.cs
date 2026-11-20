// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

/*
 * The game target of the DreamCity test host.
 *
 * dcc.ps1 builds DreamCityTestHostEditor, and a runtime check runs that editor binary with -game. This
 * one is built only to package the host for a packaged game's smoke run -- Shipping, or Development to look
 * into it (Tools/TestHost/README.md, "A packaged game") -- with BuildCookRun.
 *
 * Building it is expensive against a source engine: a game target there is monolithic and defaults to
 * a unique build environment, which compiles the whole engine again into this project. Against an
 * installed engine it links the engine's own prebuilt libraries.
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
