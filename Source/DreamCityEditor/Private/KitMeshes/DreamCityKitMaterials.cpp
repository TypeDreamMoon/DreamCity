// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitMaterials.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"

namespace DreamCity::KitMeshes
{
	namespace
	{
		FSurfaceLook Look(const FColor& Colour, const float Roughness, const float Metallic = 0.0f, const float InstanceVariation = 0.0f, const float WorldVariation = 0.0f, const float Grain = 0.0f)
		{
			FSurfaceLook Out;
			Out.Colour = Colour;
			Out.Roughness = Roughness;
			Out.Metallic = Metallic;
			Out.InstanceVariation = InstanceVariation;
			Out.WorldVariation = WorldVariation;
			Out.Grain = Grain;
			return Out;
		}

		const FName BaseColorName(TEXT("BaseColor"));
		const FName RoughnessName(TEXT("Roughness"));
		const FName MetallicName(TEXT("Metallic"));
		const FName SpecularName(TEXT("Specular"));
		const FName InstanceVariationName(TEXT("InstanceVariation"));
		const FName WorldVariationName(TEXT("WorldVariation"));
		const FName GrainName(TEXT("Grain"));
	}

	FString SurfaceMaterialPath(const ESurface Surface)
	{
		return FString::Printf(TEXT("/DreamCity/Kits/Materials/MI_%s"), SurfaceName(Surface));
	}

	FSurfaceLook LookOf(const ESurface Surface)
	{
		// Muted and a little warm; glass dark and glossy, metal a dark bronze; the medieval kit's sandstone, clay and slate
		// roofs, hedges and grain as worn and dusty as the rest; the street kit's paints satin, its leaves a little fresher
		// than the hedges, its lenses a pale warm white.
		switch (Surface)
		{
		case ESurface::Wall:
			return Look(FColor(176, 168, 154), 0.85f, 0.0f, 0.0f, 0.12f, 0.06f);
		case ESurface::Stone:
			return Look(FColor(122, 118, 110), 0.7f, 0.0f, 0.0f, 0.1f, 0.1f);
		case ESurface::Trim:
			return Look(FColor(198, 192, 180), 0.7f, 0.0f, 0.0f, 0.08f, 0.04f);
		case ESurface::Glass:
		{
			FSurfaceLook Glass = Look(FColor(36, 44, 52), 0.06f, 0.4f, 0.45f, 0.1f);
			Glass.Specular = 0.6f;
			return Glass;
		}
		case ESurface::Metal:
			return Look(FColor(62, 58, 54), 0.45f, 0.9f);
		case ESurface::Roof:
			return Look(FColor(104, 102, 98), 0.9f, 0.0f, 0.06f, 0.15f, 0.12f);
		case ESurface::Wood:
			return Look(FColor(78, 56, 42), 0.75f, 0.0f, 0.15f, 0.08f, 0.08f);
		case ESurface::Plaster:
			return Look(FColor(212, 204, 186), 0.9f, 0.0f, 0.0f, 0.1f, 0.05f);
		case ESurface::Shoji:
			return Look(FColor(222, 216, 198), 0.85f);
		case ESurface::Noren:
			return Look(FColor(52, 62, 84), 0.95f, 0.0f, 0.1f);
		case ESurface::RoofTile:
			return Look(FColor(60, 62, 66), 0.62f, 0.1f, 0.0f, 0.12f, 0.05f);
		case ESurface::Shadow:
			return Look(FColor(28, 25, 22), 0.9f);
		case ESurface::Ashlar:
			return Look(FColor(164, 154, 136), 0.85f, 0.0f, 0.04f, 0.12f, 0.15f);
		case ESurface::ClayTile:
			return Look(FColor(128, 88, 70), 0.75f, 0.0f, 0.12f, 0.12f, 0.08f);
		case ESurface::Slate:
			return Look(FColor(72, 76, 82), 0.55f, 0.0f, 0.06f, 0.1f, 0.06f);
		case ESurface::Hedge:
			return Look(FColor(70, 84, 56), 0.95f, 0.0f, 0.1f, 0.15f, 0.2f);
		case ESurface::Crop:
			return Look(FColor(170, 158, 108), 0.95f, 0.0f, 0.08f, 0.2f, 0.15f);
		case ESurface::Paint:
			return Look(FColor(50, 52, 54), 0.5f, 0.0f, 0.04f, 0.0f, 0.02f);
		case ESurface::PaintGreen:
			return Look(FColor(46, 62, 54), 0.5f, 0.0f, 0.04f, 0.0f, 0.02f);
		case ESurface::Leaves:
			return Look(FColor(78, 96, 60), 0.9f, 0.0f, 0.14f, 0.12f, 0.2f);
		case ESurface::Lens:
			return Look(FColor(226, 220, 204), 0.3f);
		default:
			return FSurfaceLook();
		}
	}

	TArray<TPair<FString, FSurfaceLook>> StreetLooks()
	{
		// One per EDreamCitySurfaceKind but Building: dark asphalt, warm grey paving, off-white paint, grey-green ground,
		// water a dark blue-grey, smooth and a little more specular, so it reads as water from above, and a town wall's
		// weathered sandstone.
		FSurfaceLook Water = Look(FColor(46, 56, 64), 0.08f, 0.0f, 0.0f, 0.12f);
		Water.Specular = 0.65f;
		return {
			{ TEXT("/DreamCity/Materials/Streets/MI_Ground"), Look(FColor(98, 104, 88), 0.95f, 0.0f, 0.0f, 0.25f, 0.1f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Carriageway"), Look(FColor(52, 53, 55), 0.85f, 0.0f, 0.0f, 0.1f, 0.25f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Sidewalk"), Look(FColor(150, 146, 138), 0.85f, 0.0f, 0.0f, 0.1f, 0.1f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Crossing"), Look(FColor(200, 198, 188), 0.7f, 0.0f, 0.0f, 0.05f, 0.08f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Median"), Look(FColor(86, 98, 74), 0.95f, 0.0f, 0.0f, 0.25f, 0.12f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Marking"), Look(FColor(205, 203, 192), 0.7f, 0.0f, 0.0f, 0.05f, 0.08f) },
			{ TEXT("/DreamCity/Materials/Streets/MI_Water"), Water },
			{ TEXT("/DreamCity/Materials/Streets/MI_Wall"), Look(FColor(150, 140, 124), 0.9f, 0.0f, 0.0f, 0.15f, 0.12f) },
		};
	}

	UMaterial* CreateMaster(UObject* Outer, const FName Name)
	{
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone);
		const auto Make = [Material](UClass* Class) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class); };
		const auto Scalar = [&Make](const FName Parameter, const float Default)
		{
			UMaterialExpressionScalarParameter* Expression = CastChecked<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass()));
			Expression->ParameterName = Parameter;
			Expression->DefaultValue = Default;
			return Expression;
		};
		const auto Connect = [](UMaterialExpression* From, UMaterialExpression* To, const TCHAR* Input)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(From, FString(), To, Input);
		};
		const auto Product = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionMultiply::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		const auto Sum = [&Make, &Connect](UMaterialExpression* A, UMaterialExpression* B)
		{
			UMaterialExpression* Expression = Make(UMaterialExpressionAdd::StaticClass());
			Connect(A, Expression, TEXT("A"));
			Connect(B, Expression, TEXT("B"));
			return Expression;
		};
		// Gradient noise over the world, from -1 to 1, with features about 1 / Scale cm across.
		const auto Noise = [&Make](const float Scale, const int32 Levels)
		{
			UMaterialExpressionNoise* Expression = CastChecked<UMaterialExpressionNoise>(Make(UMaterialExpressionNoise::StaticClass()));
			Expression->Scale = Scale;
			Expression->Levels = Levels;
			Expression->NoiseFunction = NOISEFUNCTION_GradientTex;
			Expression->OutputMin = -1.0f;
			Expression->OutputMax = 1.0f;
			return Expression;
		};

		UMaterialExpressionVectorParameter* Colour = CastChecked<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass()));
		Colour->ParameterName = BaseColorName;
		Colour->DefaultValue = FLinearColor(0.5f, 0.5f, 0.5f);

		// Brightness: 1, give or take each variation.
		UMaterialExpressionSubtract* Centred = CastChecked<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass()));
		Connect(Make(UMaterialExpressionPerInstanceRandom::StaticClass()), Centred, TEXT("A"));
		Centred->ConstB = 0.5f;
		UMaterialExpressionMultiply* Doubled = CastChecked<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass()));
		Connect(Centred, Doubled, TEXT("A"));
		Doubled->ConstB = 2.0f;
		UMaterialExpression* PerInstance = Product(Doubled, Scalar(InstanceVariationName, 0.0f));
		UMaterialExpression* OverWorld = Product(Noise(0.0005f, 2), Scalar(WorldVariationName, 0.0f));
		UMaterialExpression* Mottle = Product(Noise(0.05f, 3), Scalar(GrainName, 0.0f));
		UMaterialExpressionAdd* Brightness = CastChecked<UMaterialExpressionAdd>(Make(UMaterialExpressionAdd::StaticClass()));
		Connect(Sum(Sum(PerInstance, OverWorld), Mottle), Brightness, TEXT("A"));
		Brightness->ConstB = 1.0f;

		// A grammar's Tint, as the instance's custom data 0 to 2; white for a piece without one.
		UMaterialExpressionPerInstanceCustomData3Vector* Tint = CastChecked<UMaterialExpressionPerInstanceCustomData3Vector>(Make(UMaterialExpressionPerInstanceCustomData3Vector::StaticClass()));
		Tint->DataIndex = 0;
		Tint->ConstDefaultValue = FLinearColor::White;

		UMaterialEditingLibrary::ConnectMaterialProperty(Product(Product(Colour, Brightness), Tint), FString(), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(RoughnessName, 0.8f), FString(), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(MetallicName, 0.0f), FString(), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Scalar(SpecularName, 0.5f), FString(), MP_Specular);
		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);

		// What draws it: kit pieces are instanced and Nanite. A game cannot add a usage to a material it loads, and
		// draws the default material instead.
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->SetUsageByFlag(MATUSAGE_Nanite, true);
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		return Material;
	}

	UMaterialInstanceConstant* CreateInstance(UObject* Outer, const FName Name, UMaterialInterface* Master, const FSurfaceLook& Look)
	{
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(Outer, Name, RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Master);
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(BaseColorName), FLinearColor::FromSRGBColor(Look.Colour));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(RoughnessName), Look.Roughness);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(MetallicName), Look.Metallic);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(SpecularName), Look.Specular);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(InstanceVariationName), Look.InstanceVariation);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(WorldVariationName), Look.WorldVariation);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(GrainName), Look.Grain);
		Instance->PostEditChange();
		return Instance;
	}
}
