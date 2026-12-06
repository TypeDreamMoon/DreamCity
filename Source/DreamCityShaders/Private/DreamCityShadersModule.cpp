// Copyright DreamMoon. All Rights Reserved.

#include "DataDrivenShaderPlatformInfo.h"
#include "DreamCityTrailsShaders.h"
#include "GlobalShader.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "ShaderCompilerCore.h"
#include "ShaderCore.h"
#include "ShaderParameterStruct.h"

namespace DreamCityShadersPrivate
{
	/** The trodden ground's frame (DreamCityTrails.usf). */
	class FDreamCityTrailsCS : public FGlobalShader
	{
	public:
		DECLARE_GLOBAL_SHADER(FDreamCityTrailsCS);
		SHADER_USE_PARAMETER_STRUCT(FDreamCityTrailsCS, FGlobalShader);

		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Map)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FDreamCityTrailsStamp>, Stamps)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>, TileRanges)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, TileStamps)
			SHADER_PARAMETER(FIntPoint, WindowStart)
			SHADER_PARAMETER(FIntPoint, PreviousStart)
			SHADER_PARAMETER(uint32, HasPrevious)
			SHADER_PARAMETER(uint32, Reset)
			SHADER_PARAMETER(int32, Size)
			SHADER_PARAMETER(int32, TilesAcross)
			SHADER_PARAMETER(int32, TileCells)
			SHADER_PARAMETER(int32, SweepBands)
			SHADER_PARAMETER(int32, Sweep)
			SHADER_PARAMETER(float, Now)
			SHADER_PARAMETER(float, Floor)
		END_SHADER_PARAMETER_STRUCT()

		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
		{
			return DreamCity::TrailsShaders::IsSupported(Parameters.Platform);
		}

		static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& Environment)
		{
			FGlobalShader::ModifyCompilationEnvironment(Parameters, Environment);
			// The map is read and written in place, RGBA32F: a typed UAV load, which SM5 on D3D11 does not promise every device.
			// The game asks the device first and draws no trodden ground where it cannot (DCR1002, UDreamCityTrailsSubsystem::Ready).
			Environment.CompilerFlags.Add(CFLAG_AllowTypedUAVLoads);
		}
	};

	IMPLEMENT_GLOBAL_SHADER(FDreamCityTrailsCS, "/Plugin/DreamCity/Private/DreamCityTrails.usf", "MainCS", SF_Compute);

	DECLARE_GPU_STAT_NAMED(DreamCityTrails, TEXT("DreamCityTrails"));

	class FDreamCityShadersModule final : public IModuleInterface
	{
	public:
		virtual void StartupModule() override
		{
			// Before any shader is compiled: the global one here, the materials' Custom nodes that include the rules.
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
			if (Plugin.IsValid())
			{
				AddShaderSourceDirectoryMapping(DreamCity::TrailsShaders::VirtualDirectory, FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders")));
			}
		}
	};
}

IMPLEMENT_MODULE(DreamCityShadersPrivate::FDreamCityShadersModule, DreamCityShaders)

namespace DreamCity::TrailsShaders
{
	bool IsSupported(const EShaderPlatform Platform)
	{
		return IsFeatureLevelSupported(Platform, ERHIFeatureLevel::SM5);
	}

	void AddPass(FRDGBuilder& Graph, const FDreamCityTrailsPassInputs& Inputs)
	{
		using namespace DreamCityShadersPrivate;
		RDG_EVENT_SCOPE_STAT(Graph, DreamCityTrails, "DreamCityTrails");
		const int32 TilesAcross = FMath::DivideAndRoundUp(Inputs.Size, TileCells);
		FDreamCityTrailsCS::FParameters* Parameters = Graph.AllocParameters<FDreamCityTrailsCS::FParameters>();
		Parameters->Map = Graph.CreateUAV(Inputs.Map);
		Parameters->Stamps = Graph.CreateSRV(CreateStructuredBuffer(Graph, TEXT("DreamCityTrails.Stamps"), Inputs.Stamps));
		Parameters->TileRanges = Graph.CreateSRV(CreateStructuredBuffer(Graph, TEXT("DreamCityTrails.TileRanges"), Inputs.TileRanges));
		Parameters->TileStamps = Graph.CreateSRV(CreateStructuredBuffer(Graph, TEXT("DreamCityTrails.TileStamps"), Inputs.TileStamps));
		Parameters->WindowStart = Inputs.WindowStart;
		Parameters->PreviousStart = Inputs.PreviousStart;
		Parameters->HasPrevious = Inputs.bHasPrevious ? 1u : 0u;
		Parameters->Reset = Inputs.bReset ? 1u : 0u;
		Parameters->Size = Inputs.Size;
		Parameters->TilesAcross = TilesAcross;
		Parameters->TileCells = TileCells;
		Parameters->SweepBands = SweepBands;
		Parameters->Sweep = Inputs.Sweep;
		Parameters->Now = Inputs.Now;
		Parameters->Floor = Inputs.Floor;
		const TShaderMapRef<FDreamCityTrailsCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("DreamCityTrails %dx%d", Inputs.Size, Inputs.Size), Shader, Parameters,
			FComputeShaderUtils::GetGroupCount(FIntPoint(Inputs.Size, Inputs.Size), 8));
	}
}
