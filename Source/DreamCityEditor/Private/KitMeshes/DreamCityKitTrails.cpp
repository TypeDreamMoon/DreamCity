// Copyright DreamMoon. All Rights Reserved.

// The trodden ground's assets (Environment.md, Trodden ground): the map the materials read, the two materials its passes are
// drawn with, and the function a material reads it with.
//
// The map keeps all it has in RGB -- T, and Push's X and Y -- and its A is never used. A compute shader draws it
// (DreamCityShaders); it was drawn by the canvas once, which writes a material's A as 0, and that is why.

#include "KitMeshes/DreamCityKitMaterials.h"

#include "DreamCityTrails.h"
#include "DreamCityTrailsShaders.h"
#include "Engine/TextureRenderTarget2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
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
	/** The code MF_DreamCityTrails reads the map with at WorldPosition, one read of it: Age, Weight and Inside (X, Y, Z), and
	 *  Direction, its second output. */
	const TCHAR* const ReadCode =
		TEXT("float2 at = (WorldPosition.xy - Trails.xy) / max(Trails.z, 1.0) + 0.5;\n")
		TEXT("float edge = saturate(min(min(at.x, 1.0 - at.x), min(at.y, 1.0 - at.y)) / 0.1);\n")
		TEXT("float3 c = Texture2DSampleLevel(Map, MapSampler, WorldPosition.xy / max(Trails.z, 1.0), 0).rgb;\n")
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
		// Drawn by a compute shader, in place; kept wrapping round, a world cell at its texel, so read wrapping round too.
		Map->bSupportsUAV = true;
		Map->AddressX = TA_Wrap;
		Map->AddressY = TA_Wrap;
		Map->SRGB = false;
		Map->PostEditChange();
		return Map;
	}

	UMaterialFunction* CreateTrailBendFunction(UObject* Outer, const FName Name, UMaterialFunction* Trails)
	{
		UMaterialFunction* Function = NewObject<UMaterialFunction>(Outer, Name, RF_Public | RF_Standalone);
		Function->Description = TEXT("A plant bent over where it was trodden on (Environment.md, Trodden ground), for its World Position Offset: each vertex turned ")
			TEXT("about its root the way the ground was trodden, as far as it stands above the root, and pressed lower, springing back over ReboundTime. ")
			TEXT("Offset is what the material offsets it by already -- its wind's -- and comes out with the bend added; nothing trodden, nothing added.");
		Function->bExposeToLibrary = true;
		const auto Make = [Function](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class); };
		int32 Priority = 0;
		const auto Input = [&Make, &Priority](const FName InputName, const EFunctionInputType Type, const FVector4f& Default, const TCHAR* Description)
		{
			UMaterialExpressionFunctionInput* Expression = CastChecked<UMaterialExpressionFunctionInput>(Make(UMaterialExpressionFunctionInput::StaticClass()));
			Expression->InputName = InputName;
			Expression->InputType = Type;
			Expression->PreviewValue = Default;
			Expression->bUsePreviewValueAsDefault = true;
			Expression->Description = Description;
			Expression->SortPriority = Priority++;
			return Expression;
		};
		UMaterialExpressionFunctionInput* Offset = Input(TEXT("Offset"), FunctionInput_Vector3, FVector4f(0.0f), TEXT("What the vertex is offset by already, cm: the wind's."));
		UMaterialExpressionFunctionInput* Root = Input(TEXT("Root"), FunctionInput_Vector3, FVector4f(0.0f),
			TEXT("Where the plant stands, in the world, cm: where the ground is read. Nothing given, its piece's (an instance's) own place."));
		Root->Preview.Connect(0, Make(UMaterialExpressionObjectPositionWS::StaticClass()));
		UMaterialExpressionFunctionInput* Height = Input(TEXT("Height"), FunctionInput_Scalar, FVector4f(-1.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How high the vertex is above the root, cm: how far it swings; below 0, worked out from where it is."));
		UMaterialExpressionFunctionInput* BendMax = Input(TEXT("BendMax"), FunctionInput_Scalar, FVector4f(60.0f, 0.0f, 0.0f, 0.0f), TEXT("The most it bends, degrees, trodden on by a wheel."));
		UMaterialExpressionFunctionInput* Flatten = Input(TEXT("Flatten"), FunctionInput_Scalar, FVector4f(0.3f, 0.0f, 0.0f, 0.0f), TEXT("How much lower it is pressed, of its height, bent all the way."));
		UMaterialExpressionFunctionInput* ReboundTime = Input(TEXT("ReboundTime"), FunctionInput_Scalar, FVector4f(4.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How long it takes to stand again, s: grass about 4, a shrub about 1.5."));
		UMaterialExpressionFunctionInput* Overshoot = Input(TEXT("Overshoot"), FunctionInput_Scalar, FVector4f(0.1f, 0.0f, 0.0f, 0.0f),
			TEXT("How far it sways past upright on the way back, of BendMax."));
		UMaterialExpressionFunctionInput* BendSteps = Input(TEXT("BendSteps"), FunctionInput_Scalar, FVector4f(0.0f, 0.0f, 0.0f, 0.0f),
			TEXT("In how many steps it bends, for a toon look; 0 smoothly."));
		UMaterialExpressionFunctionInput* BendHeight = Input(TEXT("BendHeight"), FunctionInput_Scalar, FVector4f(150.0f, 0.0f, 0.0f, 0.0f),
			TEXT("How high above its root something treading bends it, cm: none above, so a tree's leaves stay where they are."));
		UMaterialExpressionMaterialFunctionCall* Trail = CastChecked<UMaterialExpressionMaterialFunctionCall>(Make(UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Trail->SetMaterialFunction(Trails);
		for (FFunctionExpressionInput& Each : Trail->FunctionInputs)
		{
			if (Each.ExpressionInput && Each.ExpressionInput->InputName == TEXT("WorldPosition"))
			{
				Each.Input.Connect(0, Root);
			}
		}
		const auto Out = [Trail](const TCHAR* OutName)
		{
			return FMath::Max(0, Trail->FunctionOutputs.IndexOfByPredicate([OutName](const FFunctionExpressionOutput& Each) { return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == OutName; }));
		};
		UMaterialExpressionWorldPosition* Here = CastChecked<UMaterialExpressionWorldPosition>(Make(UMaterialExpressionWorldPosition::StaticClass()));
		Here->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		UMaterialExpressionCustom* Bent = CastChecked<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass()));
		Bent->Code = FString(TEXT("float amount = DreamCityTrailsBend(Age, Weight * Inside, ReboundTime, Overshoot, BendSteps);\n"))
			+ TEXT("float a = amount * radians(BendMax);\n")
			TEXT("float h = Height >= 0.0 ? Height : max(Pos.z - Root.z, 0.0);\n")
			TEXT("a *= saturate((BendHeight - h) / max(BendHeight * 0.25, 1.0));\n")
			TEXT("float3 bend = float3(Direction * (sin(a) * h), (cos(a) - 1.0) * h - Flatten * saturate(amount) * h);\n")
			TEXT("return Offset + bend;");
		Bent->OutputType = CMOT_Float3;
		Bent->Description = TEXT("Trodden bend");
		Bent->IncludeFilePaths.Add(DreamCity::TrailsShaders::RulesPath);
		Bent->Inputs.Reset();
		struct FIn
		{
			const TCHAR* Name;
			UMaterialExpression* From;
			int32 Index;
		};
		const FIn Inputs[] = {
			{ TEXT("Age"), Trail, Out(TEXT("Age")) }, { TEXT("Direction"), Trail, Out(TEXT("Direction")) },
			{ TEXT("Weight"), Trail, Out(TEXT("Weight")) }, { TEXT("Inside"), Trail, Out(TEXT("Inside")) },
			{ TEXT("Offset"), Offset, 0 }, { TEXT("Root"), Root, 0 }, { TEXT("Height"), Height, 0 }, { TEXT("Pos"), Here, 0 },
			{ TEXT("BendMax"), BendMax, 0 }, { TEXT("Flatten"), Flatten, 0 }, { TEXT("ReboundTime"), ReboundTime, 0 },
			{ TEXT("Overshoot"), Overshoot, 0 }, { TEXT("BendSteps"), BendSteps, 0 }, { TEXT("BendHeight"), BendHeight, 0 },
		};
		for (const FIn& Each : Inputs)
		{
			FCustomInput& Added = Bent->Inputs.AddDefaulted_GetRef();
			Added.InputName = Each.Name;
			Added.Input.Connect(Each.Index, Each.From);
		}
		UMaterialExpressionFunctionOutput* Output = CastChecked<UMaterialExpressionFunctionOutput>(Make(UMaterialExpressionFunctionOutput::StaticClass()));
		Output->OutputName = TEXT("WorldPositionOffset");
		Output->Description = TEXT("Offset with the bend added, cm.");
		Output->A.Connect(0, Bent);
		UMaterialEditingLibrary::LayoutMaterialFunctionExpressions(Function);
		Function->PreEditChange(nullptr);
		Function->PostEditChange();
		return Function;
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
