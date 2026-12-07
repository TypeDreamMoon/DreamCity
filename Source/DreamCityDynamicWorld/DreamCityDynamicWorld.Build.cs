// Copyright DreamMoon. All Rights Reserved.

using System.Collections.Generic;
using System.IO;
using EpicGames.Core;
using UnrealBuildTool;

public class DreamCityDynamicWorld : ModuleRules
{
	public DreamCityDynamicWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The city's time, season, weather, wind and leaves from DreamDynamicWorld, where the project has it (its public
		// interface, DreamDynamicWorldInterface): the one place DreamCity knows of it (DDW_INSTALLED). Without it this module
		// builds empty, and the city keeps its own.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
			// Its bridge is the city's time source.
			"DreamCityAgents",
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"DreamCityElements",
			"GameplayTags",
		});

		bool bWithDynamicWorld = HasDynamicWorld(Target, EngineDirectory);
		PrivateDefinitions.Add("DDW_INSTALLED=" + (bWithDynamicWorld ? "1" : "0"));
		if (bWithDynamicWorld)
		{
			PrivateDependencyModuleNames.Add("DreamDynamicWorldInterface");
		}
	}

	/**
	 * Whether the project has DreamDynamicWorld: its plugin in the project's Plugins folder (or a folder there, or below
	 * that), in a folder the project adds plugins from, or among the engine's; and the project not turning it off.
	 */
	private static bool HasDynamicWorld(ReadOnlyTargetRules Target, string EngineDir)
	{
		List<string> Roots = new List<string>();
		if (Target.ProjectFile != null)
		{
			string ProjectDir = Target.ProjectFile.Directory.FullName;
			Roots.Add(Path.Combine(ProjectDir, "Plugins"));
			JsonObject Project;
			if (JsonObject.TryRead(Target.ProjectFile, out Project))
			{
				JsonObject[] Plugins;
				if (Project.TryGetObjectArrayField("Plugins", out Plugins))
				{
					foreach (JsonObject Plugin in Plugins)
					{
						string Name;
						bool bEnabled;
						if (Plugin.TryGetStringField("Name", out Name) && Name == "DreamDynamicWorld" && Plugin.TryGetBoolField("Enabled", out bEnabled) && !bEnabled)
						{
							return false;
						}
					}
				}
				string[] Additional;
				if (Project.TryGetStringArrayField("AdditionalPluginDirectories", out Additional))
				{
					foreach (string Folder in Additional)
					{
						Roots.Add(Path.GetFullPath(Path.Combine(ProjectDir, Folder)));
					}
				}
			}
		}
		Roots.Add(Path.Combine(EngineDir, "Plugins", "Marketplace"));
		foreach (string Root in Roots)
		{
			if (FindPlugin(Root, "DreamDynamicWorld.uplugin", 3))
			{
				return true;
			}
		}
		return false;
	}

	private static bool FindPlugin(string Root, string File, int Depth)
	{
		List<string> Folders = new List<string> { Root };
		for (int Level = 0; Level <= Depth && Folders.Count > 0; ++Level)
		{
			List<string> Next = new List<string>();
			foreach (string Folder in Folders)
			{
				if (!Directory.Exists(Folder))
				{
					continue;
				}
				if (System.IO.File.Exists(Path.Combine(Folder, File)))
				{
					return true;
				}
				Next.AddRange(Directory.GetDirectories(Folder));
			}
			Folders = Next;
		}
		return false;
	}
}
