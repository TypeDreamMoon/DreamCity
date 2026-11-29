// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's compute shader compiled for each platform a game is packaged for, not the editor's alone. The editor
// draws with D3D12 and SM6 and never compiles it for SM5 on D3D11, which a cook does -- where a typed UAV load not opted into
// is an error and an integer divided signed a warning, and either is fatal to the cook (ShaderCompilerEditor.cpp). Compiled
// here in the editor's own process by the shader formats a cook uses, as a cook prepares a global shader, its messages read
// and nothing kept: no job goes to the shader compiling manager, no shader map is written.

#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Misc/AutomationTest.h"
#include "RHIStrings.h"
#include "ShaderCompiler.h"
#include "ShaderCompilerCore.h"
#include "ShaderCompilerJobTypes.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityTrailsShaderPlatformsTests
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailsShaderPlatformsTest, "DreamCity.Trails.Shader.CompilesCleanForEveryPlatformAGameIsPackagedFor",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityTrailsShaderPlatformsTest::RunTest(const FString& Parameters)
	{
		const FShaderType* Type = FShaderType::GetShaderTypeByName(TEXT("FDreamCityTrailsCS"));
		const FGlobalShaderType* Global = Type ? Type->GetGlobalShaderType() : nullptr;
		if (!TestNotNull(TEXT("the trodden ground's compute shader"), Global))
		{
			return false;
		}
		const TArray<const IShaderFormat*>& Formats = GetTargetPlatformManagerRef().GetShaderFormats();
		int32 Compiled = 0;
		bool bSM5 = false;
		for (const EShaderPlatform Platform : { SP_PCD3D_SM5, SP_PCD3D_SM6, SP_VULKAN_SM5, SP_VULKAN_SM6 })
		{
			const FName Format = LegacyShaderPlatformToShaderFormat(Platform);
			if (!FindShaderFormat(Format, Formats))
			{
				AddInfo(FString::Printf(TEXT("%s: no compiler for it here"), *Format.ToString()));
				continue;
			}
			// As a cook prepares a global shader (FGlobalShaderTypeCompiler::BeginCompileShader), on a job of this test's own.
			FShaderCommonCompileJobPtr Owned = new FShaderCompileJob(0u, 0u, EShaderCompileJobPriority::High, FShaderCompileJobKey(Global, Platform, nullptr, 0));
			FShaderCompileJob& Job = *Owned->GetSingleShaderJob();
			Global->SetupCompileEnvironment(Platform, 0, EShaderPermutationFlags::None, Job.Input.Environment);
			Job.bErrorsAreLikelyToBeCode = true;
			Job.bIsGlobalShader = true;
			GlobalBeginCompileShader(FString(TEXT("Global")), nullptr, Global, nullptr, 0, Global->GetShaderFilename(), Global->GetFunctionName(),
				FShaderTarget(Global->GetFrequency(), Platform), Job.Input);
			PreprocessShader(&Job);
			CompileShader(Formats, Job);
			++Compiled;
			bSM5 = bSM5 || Platform == SP_PCD3D_SM5;
			// Any message at all: a cook lists a warning with the errors, and a warning of this shader's is one to clear.
			for (const FShaderCompilerError& Message : Job.Output.Errors)
			{
				AddError(FString::Printf(TEXT("%s: %s"), *Format.ToString(), *Message.GetErrorString()));
			}
			TestTrue(FString::Printf(TEXT("%s: compiled"), *Format.ToString()), Job.Output.bSucceeded);
		}
		TestTrue(TEXT("compiled for D3D11's SM5, a cook's for Windows"), bSM5);
		TestTrue(TEXT("compiled for a platform at least"), Compiled > 0);
		return true;
	}
}

#endif
