// Copyright DreamMoon. All Rights Reserved.

#include "Weathered/DreamCityWeatheredCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityLog.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "Weathered/DreamCityWeathering.h"

namespace DreamCityWeatheredCommandletPrivate
{
	using namespace DreamCity::Weathering;

	/** The season's parameters a plant's instance takes from Look. */
	const TCHAR* const SeasonScalars[] = { TEXT("Seasoned"), TEXT("SpringLeaves"), TEXT("SummerLeaves"), TEXT("AutumnLeaves"), TEXT("WinterLeaves"),
		TEXT("SeasonShift"), TEXT("SeasonSpread"), TEXT("ClumpSpread"), TEXT("ClumpSize") };
	const TCHAR* const SeasonVectors[] = { TEXT("SpringTint"), TEXT("SummerTint"), TEXT("AutumnTint"), TEXT("WinterTint") };

	/** A material by its path, with or without the object's name after it. */
	UMaterialInterface* LoadMaterial(const FString& Path)
	{
		const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<UMaterialInterface>(nullptr, *Object);
	}

	UObject* LoadMesh(const FString& Path)
	{
		const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<UObject>(nullptr, *Object);
	}

	FString Described(const FExpressionInput& Input)
	{
		return Input.Expression ? FString::Printf(TEXT("%s[%d]"), *Input.Expression->GetClass()->GetName(), Input.OutputIndex) : FString(TEXT("none"));
	}

	/** Says what each link of a chain sets and what its root takes. */
	void Inspect(const FString& What, UMaterialInterface* Material)
	{
		const TArray<UMaterialInterface*> Chain = ChainOf(Material);
		FString Links;
		for (const UMaterialInterface* Link : Chain)
		{
			Links += (Links.IsEmpty() ? TEXT("") : TEXT(" -> ")) + Link->GetPathName();
		}
		UE_LOG(LogDreamCity, Display, TEXT("%s: %s"), *What, *Links);
		for (const UMaterialInterface* Link : Chain)
		{
			if (const UMaterialInstance* Instance = Cast<UMaterialInstance>(Link))
			{
				for (const FScalarParameterValue& Each : Instance->ScalarParameterValues)
				{
					UE_LOG(LogDreamCity, Display, TEXT("  %s sets %s = %g"), *Instance->GetName(), *Each.ParameterInfo.Name.ToString(), Each.ParameterValue);
				}
				for (const FVectorParameterValue& Each : Instance->VectorParameterValues)
				{
					UE_LOG(LogDreamCity, Display, TEXT("  %s sets %s = %s (sRGB %s)"), *Instance->GetName(), *Each.ParameterInfo.Name.ToString(), *Each.ParameterValue.ToString(),
						*Each.ParameterValue.ToFColor(true).ToHex());
				}
				for (const FTextureParameterValue& Each : Instance->TextureParameterValues)
				{
					UE_LOG(LogDreamCity, Display, TEXT("  %s sets %s = %s"), *Instance->GetName(), *Each.ParameterInfo.Name.ToString(), *GetPathNameSafe(Each.ParameterValue));
				}
			}
		}
		const UMaterial* Root = Chain.IsEmpty() ? nullptr : Cast<UMaterial>(Chain.Last());
		if (!Root)
		{
			return;
		}
		const UMaterialEditorOnlyData* Data = Root->GetEditorOnlyData();
		UE_LOG(LogDreamCity, Display, TEXT("  root %s: blend %d, attributes %d, tangent-space normal %d; base colour %s, roughness %s, normal %s; takes the weather %d"), *Root->GetName(),
			static_cast<int32>(Root->BlendMode), Root->bUseMaterialAttributes ? 1 : 0, Root->bTangentSpaceNormal ? 1 : 0, Data ? *Described(Data->BaseColor) : TEXT("?"),
			Data ? *Described(Data->Roughness) : TEXT("?"), Data ? *Described(Data->Normal) : TEXT("?"), TakesWeather(Root) ? 1 : 0);
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Root->GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			float Value = 0.0f;
			Root->GetScalarParameterDefaultValue(Info, Value);
			UE_LOG(LogDreamCity, Display, TEXT("  root scalar %s = %g"), *Info.Name.ToString(), Value);
		}
		Root->GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			FLinearColor Value;
			Root->GetVectorParameterDefaultValue(Info, Value);
			UE_LOG(LogDreamCity, Display, TEXT("  root vector %s = %s (sRGB %s)"), *Info.Name.ToString(), *Value.ToString(), *Value.ToFColor(true).ToHex());
		}
		Root->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UE_LOG(LogDreamCity, Display, TEXT("  root texture %s"), *Info.Name.ToString());
		}
	}

	/** The list a switch gives, comma-separated. */
	TArray<FString> ListOf(const FString& Params, const TCHAR* Switch)
	{
		FString Value;
		TArray<FString> List;
		if (FParse::Value(*Params, Switch, Value, /*bShouldStopOnSeparator*/ false))
		{
			Value.TrimQuotesInline();
			Value.ParseIntoArray(List, TEXT(","));
		}
		for (FString& Each : List)
		{
			Each.TrimStartAndEndInline();
		}
		return List;
	}
}

UDreamCityWeatheredCommandlet::UDreamCityWeatheredCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityWeatheredCommandlet::Main(const FString& Params)
{
	using namespace DreamCityWeatheredCommandletPrivate;

	const TArray<FString> Ground = ListOf(Params, TEXT("Ground="));
	const TArray<FString> Meshes = ListOf(Params, TEXT("Meshes="));
	const TArray<FString> Autumn = ListOf(Params, TEXT("Autumn="));
	const TArray<FString> Foliage = ListOf(Params, TEXT("Foliage="));
	const TArray<FString> PropPaths = ListOf(Params, TEXT("Props="));
	FString PropsFolder;
	FParse::Value(*Params, TEXT("PropsFolder="), PropsFolder);
	FString LookPath = DefaultLook;
	FParse::Value(*Params, TEXT("Look="), LookPath);
	FString Leaves;
	FParse::Value(*Params, TEXT("Leaves="), Leaves);
	FString Out = DefaultOut;
	FParse::Value(*Params, TEXT("Out="), Out);
	const bool bDryRun = FParse::Param(*Params, TEXT("DryRun")) || FParse::Param(*Params, TEXT("Inspect"));

	// The props: every slot of each mesh hooked up to the season and the weather.
	TArray<UObject*> Props;
	for (const FString& Path : PropPaths)
	{
		if (UObject* Mesh = LoadMesh(Path))
		{
			Props.Add(Mesh);
		}
		else
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load"), *Path);
		}
	}
	if (!PropsFolder.IsEmpty())
	{
		Props.Append(MeshesIn(PropsFolder));
	}
	bool bFailed = Props.Num() < PropPaths.Num();
	if (!Props.IsEmpty())
	{
		FPropOptions Options;
		Options.Out = Out;
		Options.Look = LookPath;
		Options.bCopies = FParse::Param(*Params, TEXT("Copies"));
		Options.bDryRun = bDryRun;
		for (const FString& Slot : ListOf(Params, TEXT("LeafSlots=")))
		{
			Options.LeafSlots.Add(*Slot);
		}
		bFailed |= HookUp(Props, Options).bFailed;
	}

	if (bDryRun)
	{
		for (const FString& Path : Ground)
		{
			Inspect(Path, LoadMaterial(Path));
		}
		for (const FString& Path : Meshes)
		{
			const UStaticMesh* Mesh = Cast<UStaticMesh>(LoadMesh(Path));
			for (int32 Slot = 0; Mesh && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Inspect(FString::Printf(TEXT("%s slot %d (%s)"), *Path, Slot, *Mesh->GetStaticMaterials()[Slot].MaterialSlotName.ToString()), Mesh->GetStaticMaterials()[Slot].MaterialInterface);
			}
		}
		if (!Leaves.IsEmpty())
		{
			Inspect(Leaves, LoadMaterial(Leaves));
		}
		for (const FString& Path : Foliage)
		{
			Inspect(Path, LoadMaterial(Path));
		}
		return bFailed ? 1 : 0;
	}
	if (Ground.IsEmpty() && Meshes.IsEmpty() && Foliage.IsEmpty() && Leaves.IsEmpty())
	{
		return bFailed ? 1 : 0;
	}

	FWeatherer Weatherer(Out);
	if (!Weatherer.LoadFunctions(/*bSeason*/ Ground.Num() + Foliage.Num() > 0))
	{
		return 1;
	}

	// The grounds: fallen leaves gathering on them from the season before the weather; on a road's (Carriageway), only along
	// its kerbs, within Gutter cm, as on the library's.
	const TArray<FString> Roads = ListOf(Params, TEXT("Carriageway="));
	float Gutter = 60.0f;
	FParse::Value(*Params, TEXT("Gutter="), Gutter);
	for (const FString& Path : Ground)
	{
		UMaterialInterface* Material = LoadMaterial(Path);
		if (!Material)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load"), *Path);
			bFailed = true;
			continue;
		}
		UMaterialInstanceConstant* Copy = Cast<UMaterialInstanceConstant>(Weatherer.Copy(Material, ECopy::Ground));
		if (Copy && Roads.Contains(Path))
		{
			Copy->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Gutter")), Gutter);
			Copy->PostEditChange();
			UE_LOG(LogDreamCity, Display, TEXT("  %s: Gutter = %g, a road's"), *Copy->GetName(), Gutter);
		}
	}
	for (const FString& Path : Meshes)
	{
		const UStaticMesh* Mesh = Cast<UStaticMesh>(LoadMesh(Path));
		if (!Mesh)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load"), *Path);
			bFailed = true;
			continue;
		}
		// Slot by slot, for a kit's Materials = (...).
		FString Slots;
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			const UMaterialInterface* Copy = Weatherer.Copy(Slot.MaterialInterface, ECopy::Weathered);
			Slots += FString::Printf(TEXT("%s\"%s\""), Slots.IsEmpty() ? TEXT("") : TEXT(", "), Copy ? *FPackageName::ObjectPathToPackageName(Copy->GetPathName()) : TEXT(""));
		}
		UE_LOG(LogDreamCity, Display, TEXT("%s: Materials = (%s);"), *Path, *Slots);
	}

	// A plant's instances: each chain copied as _Seasoned, the season before the weather, the instance's copy taking the
	// season's tints, leaves and spreads of Look's -- the library's street tree, Deciduous, unless said.
	if (Foliage.Num() > 0)
	{
		const UMaterialInterface* Look = LoadMaterial(LookPath);
		if (!Look)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load"), *LookPath);
			return 1;
		}
		for (const FString& Path : Foliage)
		{
			UMaterialInterface* Material = LoadMaterial(Path);
			UMaterialInstanceConstant* Plant = Material ? Cast<UMaterialInstanceConstant>(Weatherer.Copy(Material, ECopy::Plant)) : nullptr;
			if (!Plant)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s does not load, or is no material instance to set the season on"), *Path);
				bFailed = true;
				continue;
			}
			for (const TCHAR* Name : SeasonVectors)
			{
				FLinearColor Value;
				if (Look->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), Value))
				{
					Plant->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Name), Value);
					UE_LOG(LogDreamCity, Display, TEXT("  %s: %s = %s"), *Plant->GetName(), Name, *Value.ToString());
				}
			}
			for (const TCHAR* Name : SeasonScalars)
			{
				float Value = 0.0f;
				if (Look->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value))
				{
					Plant->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Name), Value);
					UE_LOG(LogDreamCity, Display, TEXT("  %s: %s = %g"), *Plant->GetName(), Name, Value);
				}
			}
			Plant->PostEditChange();
		}
	}

	if (!Leaves.IsEmpty())
	{
		UMaterialInterface* Standard = LoadMaterial(Leaves);
		if (!Standard)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load"), *Leaves);
			bFailed = true;
		}
		else
		{
			FString Name = Standard->GetName();
			Name.RemoveFromEnd(TEXT("_Standard"));
			Name += TEXT("_Autumn");
			UMaterialInstanceConstant* Crown = NewObject<UMaterialInstanceConstant>(Weatherer.PackageFor(Name), *Name, RF_Public | RF_Standalone);
			Crown->SetParentEditorOnly(Standard);
			for (const FString& Setting : Autumn)
			{
				FString Parameter;
				FString Value;
				if (!Setting.Split(TEXT("="), &Parameter, &Value))
				{
					UE_LOG(LogDreamCity, Error, TEXT("Autumn setting %s is no Parameter=Value"), *Setting);
					bFailed = true;
					continue;
				}
				if (Value.StartsWith(TEXT("#")))
				{
					const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(Value));
					Crown->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(*Parameter), Colour);
					UE_LOG(LogDreamCity, Display, TEXT("  %s: %s = %s (linear %s)"), *Name, *Parameter, *Value, *Colour.ToString());
				}
				else
				{
					Crown->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(*Parameter), FCString::Atof(*Value));
					UE_LOG(LogDreamCity, Display, TEXT("  %s: %s = %s"), *Name, *Parameter, *Value);
				}
			}
			Crown->PostEditChange();
			FAssetRegistryModule::AssetCreated(Crown);
			Weatherer.Keep(*Crown);
			UE_LOG(LogDreamCity, Display, TEXT("%s -> %s"), *Standard->GetPathName(), *Crown->GetPathName());
		}
	}

	// Only what it wrote is saved.
	Weatherer.Save();
	UE_LOG(LogDreamCity, Display, TEXT("Wrote %d packages under %s%s"), Weatherer.Made().Num(), *Out, bFailed || Weatherer.Failed() ? TEXT(", with errors") : TEXT(""));
	return bFailed || Weatherer.Failed() ? 1 : 0;
}
