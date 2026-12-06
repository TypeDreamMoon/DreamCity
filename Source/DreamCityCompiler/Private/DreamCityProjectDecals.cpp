// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityProject.h"

#include "DreamCityDctCodes.h"
#include "DreamCityDecals.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace DreamCityProjectDecalsPrivate
{
	/** Whether what is drawn with it shows the decals it answers: opaque or masked, the base pass's. */
	bool IsSolid(const UMaterialInterface& Material)
	{
		const EBlendMode Blend = Material.GetBlendMode();
		return Blend == BLEND_Opaque || Blend == BLEND_Masked;
	}

	FString KindName(const EDreamCitySurfaceKind Kind)
	{
		return StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Kind));
	}
}

namespace DreamCity::Project
{
	const TCHAR* DecalProblem(const EDreamCitySurfaceKind Kind, const UMaterialInterface& Material)
	{
		using namespace DreamCityProjectDecalsPrivate;
		if (Material.IsDeferredDecal())
		{
			return nullptr;
		}
		const UMaterial* Base = Material.GetMaterial();
		const bool bAnswers = Base && Base->MaterialDecalResponse != MDR_None && IsSolid(Material);
		switch (DreamCity::Decals::OfKind(Kind))
		{
		case EDreamCityDecalTaking::Takes:
			return bAnswers ? nullptr : DreamCity::DctCodes::SurfaceTakesNoDecals;
		case EDreamCityDecalTaking::Refuses:
			return bAnswers ? DreamCity::DctCodes::FaceTakesDecals : nullptr;
		default:
			return nullptr;
		}
	}

	void CheckDecals(const FString& File, FDreamCityCompiledCity& City)
	{
		using namespace DreamCityProjectDecalsPrivate;
		const UEnum* Kinds = StaticEnum<EDreamCitySurfaceKind>();
		for (int32 Index = 0; Index < Kinds->NumEnums() - 1; ++Index)
		{
			const EDreamCitySurfaceKind Kind = static_cast<EDreamCitySurfaceKind>(Kinds->GetValueByIndex(Index));
			if (Kind == EDreamCitySurfaceKind::Building || Kind == EDreamCitySurfaceKind::StreetPiece)
			{
				continue;
			}
			const FDreamCityStreetMaterial* Own = City.Definition.StreetMaterials.Find(FName(KindName(Kind)));
			FDreamCitySurfaceMesh Surface;
			Surface.Kind = Kind;
			Surface.Material = Own ? Own->Material : FString();
			FString Path = DreamCity::SurfaceMaterialPath(Surface);
			if (Path.IsEmpty())
			{
				continue;
			}
			if (!Path.Contains(TEXT(".")))
			{
				Path += TEXT(".") + FPackageName::GetShortName(Path);
			}
			const UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			const TCHAR* Problem = Material ? DecalProblem(Kind, *Material) : nullptr;
			if (!Problem)
			{
				continue;
			}
			FDreamCityDiagnostic& Diagnostic = City.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = Problem;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.File = File;
			const FString Whose = Own ? FString(TEXT("its surfaces' ")) : FString(TEXT("the plugin's "));
			Diagnostic.Message = Problem == DreamCity::DctCodes::SurfaceTakesNoDecals
				? FString::Printf(TEXT("%s is drawn with %s%s, which takes no decal: frost, puddles and tracks a game lays over the ground do not show on it -- give it a material whose master answers DBuffer decals (MaterialDecalResponse), opaque or masked"),
					*KindName(Kind), *Whose, *Path)
				: FString::Printf(TEXT("%s is drawn with %s%s, which takes decals: one a game lays over the ground runs down its faces -- give it a material whose master answers none (MaterialDecalResponse None)"),
					*KindName(Kind), *Whose, *Path);
		}
	}
}
