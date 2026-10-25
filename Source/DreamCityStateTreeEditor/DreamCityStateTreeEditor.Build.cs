// Copyright DreamMoon. All Rights Reserved.

using System.Collections.Generic;
using System.IO;
using EpicGames.Core;
using UnrealBuildTool;

public class DreamCityStateTreeEditor : ModuleRules
{
	public DreamCityStateTreeEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// DreamCity's behaviours written as DreamStateTree text, where the project has DreamStateTree: what the text needs to
		// know of them, the payloads of the questions agents' behaviours are asked. The code that says so lives beside this
		// module and is only built with DreamStateTree there; without it this module is empty, and nothing of DreamCity needs
		// it.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});

		bool bWithDreamStateTree = HasDreamStateTree(Target);
		PrivateDefinitions.Add("WITH_DREAMSTATETREE=" + (bWithDreamStateTree ? "1" : "0"));
		if (bWithDreamStateTree)
		{
			ConditionalAddModuleDirectory(new DirectoryReference(Path.Combine(ModuleDirectory, "..", "DreamCityStateTreeEditor_WithDreamStateTree")));
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"GameplayTags",
				"StateTreeModule",
				"DreamStateTreeCompiler",
				"DreamCityAgents",
				"DreamCityTraffic",
				"DreamCityCrowd",
				// Its behaviours' round trip, text to tree to text (DreamCityBehaviourRoundTripTests.cpp).
				"Projects",
				"DreamStateTreeLang",
			});
		}
	}

	/** Whether the project has DreamStateTree among its plugins: in its Plugins folder, or a folder there, or one below that. */
	private static bool HasDreamStateTree(ReadOnlyTargetRules Target)
	{
		if (Target.ProjectFile == null)
		{
			return false;
		}
		List<string> Folders = new List<string> { Path.Combine(Target.ProjectFile.Directory.FullName, "Plugins") };
		for (int Depth = 0; Depth < 3 && Folders.Count > 0; ++Depth)
		{
			List<string> Next = new List<string>();
			foreach (string Folder in Folders)
			{
				if (!Directory.Exists(Folder))
				{
					continue;
				}
				if (File.Exists(Path.Combine(Folder, "DreamStateTree.uplugin")))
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
