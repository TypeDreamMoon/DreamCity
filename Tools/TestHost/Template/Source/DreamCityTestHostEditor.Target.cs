// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

/*
 * The editor target of the DreamCity test host -- the one dcc.ps1 builds and launches.
 *
 * The shared build environment is the point of this file. An editor target is modular and shares the
 * engine's build products: the engine modules already in Engine/Binaries/Win64 are linked against as
 * they are, and only this project's module, DreamCity and the PCGEx fork (each with its Binaries and
 * Intermediate inside its own plugin folder) are compiled. Shared is already the default for a modular
 * target; it is spelled out so nobody "fixes" it to Unique, which would build the engine a second time.
 *
 * Nothing marked [RequiresUniqueBuildEnvironment] may be set here: under a shared environment that is
 * a build error. The other settings are DevTest's (DevTestEditor.Target.cs) line for line, so the
 * projects agree on every engine module being up to date and neither rebuilds the other's.
 */
public class DreamCityTestHostEditorTarget : TargetRules
{
	public DreamCityTestHostEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		BuildEnvironment = TargetBuildEnvironment.Shared;
		ExtraModuleNames.Add("DreamCityTestHost");
	}
}
