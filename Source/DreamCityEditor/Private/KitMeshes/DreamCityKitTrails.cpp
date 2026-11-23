// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's assets (Environment.md, Trodden ground): the map the materials read, the two materials its passes are
// drawn with, and the function a material reads it with.
//
// What the canvas draws a material into a render target with writes only the material's colour: into an RGBA32F target an
// opaque material's RGB goes as it is, its own floats, negative ones too, and its A is always 0; a translucent or additive one
// blends A instead of writing it. So the map keeps all it has in RGB -- T, and Push's X and Y -- and its A is never used.

#include "KitMeshes/DreamCityKitMaterials.h"

#include "DreamCityTrails.h"
#include "Engine/TextureRenderTarget2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"

namespace DreamCityKitTrailsPrivate
{
	UMaterialExpressionCustom* CustomIn(UMaterial& Material, const FString& Code, const ECustomMaterialOutputType Output, const TCHAR* Description,
		const TArray<TPair<FName, UMaterialExpression*>>& Inputs)
	{
		UMaterialExpressionCustom* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&Material, UMaterialExpressionCustom::StaticClass()));
		Custom->Code = Code;
		Custom->OutputType = Output;
		Custom->Description = Description;
		Custom->Inputs.Reset();
		for (const TPair<FName, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Added = Custom->Inputs.AddDefaulted_GetRef();
			Added.InputName = Input.Key;
			Added.Input.Connect(0, Input.Value);
		}
		return Custom;
	}

	/** An unlit material the canvas draws into the map's targets, its colour what it writes. */
	UMaterial* PassMaterial(UObject* Outer, const FName Name, const EBlendMode Blend)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		Material->MaterialDomain = MD_Surface;
		Material->SetShadingModel(MSM_Unlit);
		Material->BlendMode = Blend;
		Material->bAllowNegativeEmissiveColor = true;
		return Material;
	}

	/** The code MF_DreamCityTrails reads the map with at WorldPosition, one read of it: Age, Weight and Inside (X, Y, Z), and
	 *  Direction, its second output. */
	const TCHAR* const ReadCode =
		TEXT("float2 uv = (WorldPosition.xy - Trails.xy) / max(Trails.z, 1.0) + 0.5;\n")
		TEXT("float edge = saturate(min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y)) / 0.1);\n")
		TEXT("float3 c = Texture2DSampleLevel(Map, MapSampler, saturate(uv), 0).rgb;\n")
		TEXT("float inside = edge * saturate(Trails.w);\n")
		TEXT("float w = length(c.yz);\n")
		TEXT("Direction = w > 0.0001 ? c.yz / w : float2(0.0, 0.0);\n")
		TEXT("return float3(inside > 0.0 ? TrailsNow - c.x : 1.0e6, w, inside);");
}

namespace DreamCity::KitMeshes
{
	UTextureRenderTarget2D* CreateTrailsMap(UObject* Outer, const FName Name)
	{
		UTextureRenderTarget2D* Map = NewObject<UTextureRenderTarget2D>(Outer, Name, RF_Public | RF_Standalone);
		Map->RenderTargetFormat = RTF_RGBA32f;
		Map->SizeX = DreamCity::Trails::DefaultSize;
		Map->SizeY = DreamCity::Trails::DefaultSize;
		// Nothing trodden on until a game's world draws it: T far back.
		Map->ClearColor = FLinearColor(-1.0e6f, 0.0f, 0.0f, 0.0f);
		Map->bAutoGenerateMips = false;
		Map->Filter = TF_Bilinear;
		Map->AddressX = TA_Clamp;
		Map->AddressY = TA_Clamp;
		Map->SRGB = false;
		Map->PostEditChange();
		return Map;
	}

	UMaterial* CreateTrailsStampMaterial(UObject* Outer, const FName Name)
	{
		using namespace DreamCityKitTrailsPrivate;
		// Added up: where two pieces cover a cell, both weigh on it.
		UMaterial* Material = PassMaterial(Outer, Name, BLEND_Additive);
		UMaterialExpression* Uv = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass());
		UMaterialExpression* Colour = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexColor::StaticClass());
		UMaterialExpressionCustom* Stamp = CustomIn(*Material, DreamCity::Trails::StampCode(), CMOT_Float3, TEXT("Stamp"), { { TEXT("Uv"), Uv }, { TEXT("Colour"), Colour } });
		Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Stamp);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterial* CreateTrailsMergeMaterial(UObject* Outer, const FName Name, UTexture* Map)
	{
		using namespace DreamCityKitTrailsPrivate;
		using namespace DreamCity::Trails;
		UMaterial* Material = PassMaterial(Outer, Name, BLEND_Opaque);
		const auto Texture = [Material, Map](const FName Named)
		{
			UMaterialExpressionTextureObjectParameter* Expression = CastChecked<UMaterialExpressionTextureObjectParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass()));
			Expression->ParameterName = Named;
			Expression->Texture = Map;
			Expression->SamplerType = SAMPLERTYPE_LinearColor;
			return Expression;
		};
		const auto Scalar = [Material](const FName Named)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Named;
			return Expression;
		};
		UMaterialExpressionVectorParameter* Shift = CastChecked<UMaterialExpressionVectorParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass()));
		Shift->ParameterName = ShiftParameter;
		UMaterialExpressionComponentMask* ShiftXY = CastChecked<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass()));
		ShiftXY->R = true;
		ShiftXY->G = true;
		ShiftXY->B = false;
		ShiftXY->A = false;
		ShiftXY->Input.Connect(0, Shift);
		UMaterialExpressionCustom* Merged = CustomIn(*Material, MergeCode(), CMOT_Float3, TEXT("Merge"), {
			{ TEXT("History"), Texture(HistoryParameter) }, { TEXT("Stamps"), Texture(StampsParameter) }, { TEXT("Shift"), ShiftXY },
			{ TEXT("Cells"), Scalar(CellsParameter) }, { TEXT("Now"), Scalar(NowMergeParameter) }, { TEXT("Floor"), Scalar(FloorParameter) } });
		Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Merged);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialFunction* CreateTrailsFunction(UObject* Outer, const FName Name, UMaterialParameterCollection* Parameters, UTexture* Map)
	{
		using namespace DreamCityKitTrailsPrivate;
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("The trodden ground at a point (Environment.md, Trodden ground): Age, how long ago it was last trodden on, s; Direction, ")
			TEXT("which way, on the ground; Weight, how heavily, 0 to 1 (a person about 0.5, a wheel 1); Inside, 0 to 1, how much the map is there -- 0 ")
			TEXT("beyond it, fading over its edge's tenth, and everywhere with MPC_DreamCity's Trails W 0. Multiply what it does by Inside.");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		const auto Collected = [&Make, Parameters](const FName Parameter)
		{
			UMaterialExpressionCollectionParameter* Expression = CastChecked<UMaterialExpressionCollectionParameter>(Make(UMaterialExpressionCollectionParameter::StaticClass()));
			Expression->Collection = Parameters;
			Expression->ParameterName = Parameter;
			Expression->ParameterId = Parameters->GetParameterId(Parameter);
			return Expression;
		};
		UMaterialExpressionFunctionInput* Position = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
		Position->InputName = TEXT("WorldPosition");
		Position->InputType = FunctionInput_Vector3;
		Position->Description = TEXT("Where, in the world, cm; nothing given, the pixel's (or the vertex's) own.");
		Position->SortPriority = 0;
		UMaterialExpressionWorldPosition* Own = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Position->Preview.Connect(0, Own);
		Position->bUsePreviewValueAsDefault = true;
		UMaterialExpressionTextureObject* Read = CastChecked<UMaterialExpressionTextureObject>(Make(UMaterialExpressionTextureObject::StaticClass()));
		Read->Texture = Map;
		Read->SamplerType = SAMPLERTYPE_LinearColor;
		UMaterialExpression* Trails = Collected(DreamCity::Trails::Parameter);
		UMaterialExpression* Now = Collected(DreamCity::Trails::NowParameter);
		const auto Custom = [&Make, Position, Read, Trails, Now](const TCHAR* Code, const ECustomMaterialOutputType Output, const TCHAR* Description)
		{
			UMaterialExpressionCustom* Expression = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
			Expression->Code = Code;
			Expression->OutputType = Output;
			Expression->Description = Description;
			Expression->Inputs.Reset();
			for (const TPair<FName, UMaterialExpression*>& Each : { TPair<FName, UMaterialExpression*>(TEXT("WorldPosition"), Position),
				TPair<FName, UMaterialExpression*>(TEXT("Map"), Read), TPair<FName, UMaterialExpression*>(TEXT("Trails"), Trails),
				TPair<FName, UMaterialExpression*>(TEXT("TrailsNow"), Now) })
			{
				FCustomInput& Added = Expression->Inputs.AddDefaulted_GetRef();
				Added.InputName = Each.Key;
				Added.Input.Connect(0, Each.Value);
			}
			return Expression;
		};
		UMaterialExpressionCustom* Trodden = Custom(ReadCode, CMOT_Float3, TEXT("Trodden"));
		FCustomOutput& Direction = Trodden->AdditionalOutputs.AddDefaulted_GetRef();
		Direction.OutputName = TEXT("Direction");
		Direction.OutputType = CMOT_Float2;
		Trodden->RebuildOutputs();
		const auto Channel = [&Make, Trodden](const int32 Index)
		{
			UMaterialExpressionComponentMask* Mask = CastChecked<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass()));
			Mask->R = Index == 0;
			Mask->G = Index == 1;
			Mask->B = Index == 2;
			Mask->A = false;
			Mask->Input.Connect(0, Trodden);
			return Mask;
		};
		struct FOut
		{
			const TCHAR* Name;
			UMaterialExpression* From;
			int32 Index;
			const TCHAR* Description;
		};
		const FOut Outputs[] = {
			{ TEXT("Age"), Channel(0), 0, TEXT("How long ago the point was last trodden on, s; a million where the map is not.") },
			{ TEXT("Direction"), Trodden, 1, TEXT("Which way it was trodden on, a unit vector on the ground (X, Y); none where it never was.") },
			{ TEXT("Weight"), Channel(1), 0, TEXT("How heavily, 0 to 1: a person about 0.5, a wheel 1; less at a footprint's edge.") },
			{ TEXT("Inside"), Channel(2), 0, TEXT("How much the map is at the point, 0 to 1: 0 beyond it or with the trails off, fading over its edge.") },
		};
		int32 Priority = 0;
		for (const FOut& Each : Outputs)
		{
			UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
			Output->OutputName = Each.Name;
			Output->Description = Each.Description;
			Output->SortPriority = Priority++;
			Output->A.Connect(Each.Index, Each.From);
		}
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
	}
}
