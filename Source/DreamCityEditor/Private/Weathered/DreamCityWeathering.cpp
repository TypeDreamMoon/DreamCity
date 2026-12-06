// Copyright DreamMoon. All Rights Reserved.

#include "Weathered/DreamCityWeathering.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityLog.h"
#include "DreamCityTrails.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "MaterialEditingLibrary.h"
#include "MaterialCachedData.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionStaticBool.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityWeatheringPrivate
{
	const TCHAR* const WeatherPath = TEXT("/DreamCity/Materials/MF_DreamCityWeather.MF_DreamCityWeather");
	const TCHAR* const SeasonPath = TEXT("/DreamCity/Materials/MF_DreamCitySeason.MF_DreamCitySeason");
	const TCHAR* const WeatherPackage = TEXT("/DreamCity/Materials/MF_DreamCityWeather");
	const TCHAR* const NaturePackage = TEXT("/DreamCity/Materials/MF_DreamCityNature");

	/** The season's function's inputs a plant's instance sets, as the library's masters name them, and what each is unless set. */
	struct FSeasonInput
	{
		const TCHAR* Name;
		bool bVector;
		float Default;
	};
	const FSeasonInput SeasonInputs[] = {
		{ TEXT("Seasoned"), false, 1.0f },
		{ TEXT("SpringTint"), true, 1.0f },
		{ TEXT("SummerTint"), true, 1.0f },
		{ TEXT("AutumnTint"), true, 1.0f },
		{ TEXT("WinterTint"), true, 1.0f },
		{ TEXT("SpringLeaves"), false, 1.0f },
		{ TEXT("SummerLeaves"), false, 1.0f },
		{ TEXT("AutumnLeaves"), false, 1.0f },
		{ TEXT("WinterLeaves"), false, 1.0f },
		{ TEXT("SeasonShift"), false, 0.0f },
		{ TEXT("SeasonSpread"), false, 0.0f },
		{ TEXT("ClumpSpread"), false, 0.0f },
		{ TEXT("ClumpSize"), false, 40.0f },
	};

	/** The season's function's inputs a ground's instance sets: how many fallen leaves gather on it, their tint and roughness,
	 *  and on a road, within how many centimetres of a kerb (0: anywhere). */
	const FSeasonInput GroundInputs[] = {
		{ TEXT("LitterAmount"), false, 1.0f },
		{ TEXT("LitterTint"), true, 1.0f },
		{ TEXT("LitterRoughness"), false, 0.85f },
		{ TEXT("Gutter"), false, 0.0f },
	};

	/** The trodden bend's inputs a plant's copy takes as parameters of the same names, and what each is unless set: grass's,
	 *  a shrub's instance setting its own. */
	const FSeasonInput BendInputs[] = {
		{ TEXT("BendMax"), false, 60.0f },
		{ TEXT("Flatten"), false, 0.3f },
		{ TEXT("ReboundTime"), false, 4.0f },
		{ TEXT("Overshoot"), false, 0.1f },
		{ TEXT("BendSteps"), false, 0.0f },
		{ TEXT("BendHeight"), false, 150.0f },
	};

	const TCHAR* SuffixOf(const DreamCity::Weathering::ECopy Kind)
	{
		return Kind == DreamCity::Weathering::ECopy::Plant ? TEXT("_Seasoned") : TEXT("_Weathered");
	}

	/** Feeds a function call's input named Name from what fed a material's output. */
	void Feed(UMaterialExpressionMaterialFunctionCall* Call, const FName Name, const FExpressionInput& From)
	{
		for (FFunctionExpressionInput& Input : Call->FunctionInputs)
		{
			if (Input.ExpressionInput && Input.ExpressionInput->InputName == Name)
			{
				Input.Input.Expression = From.Expression;
				Input.Input.OutputIndex = From.OutputIndex;
				Input.Input.Mask = From.Mask;
				Input.Input.MaskR = From.MaskR;
				Input.Input.MaskG = From.MaskG;
				Input.Input.MaskB = From.MaskB;
				Input.Input.MaskA = From.MaskA;
			}
		}
	}

	/** A parameter of the copy's, fed to an input of the season's. */
	void FeedParameter(UMaterial* Copy, UMaterialExpressionMaterialFunctionCall* Seasoning, const FSeasonInput& Input)
	{
		FExpressionInput Parameter;
		if (Input.bVector)
		{
			UMaterialExpressionVectorParameter* Vector = CastChecked<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionVectorParameter::StaticClass()));
			Vector->ParameterName = Input.Name;
			Vector->DefaultValue = FLinearColor(Input.Default, Input.Default, Input.Default);
			Parameter.Expression = Vector;
		}
		else
		{
			UMaterialExpressionScalarParameter* Scalar = CastChecked<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionScalarParameter::StaticClass()));
			Scalar->ParameterName = Input.Name;
			Scalar->DefaultValue = Input.Default;
			Parameter.Expression = Scalar;
		}
		Feed(Seasoning, Input.Name, Parameter);
	}

	/** A static bool of the copy's, fed to an input of the season's. */
	void FeedFlag(UMaterial* Copy, UMaterialExpressionMaterialFunctionCall* Seasoning, const FName Name, const bool bValue)
	{
		UMaterialExpressionStaticBool* Flag = CastChecked<UMaterialExpressionStaticBool>(UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionStaticBool::StaticClass()));
		Flag->Value = bValue;
		FExpressionInput Input;
		Input.Expression = Flag;
		Feed(Seasoning, Name, Input);
	}

	/** What a function call's output named Name gives, to feed another input from. */
	FExpressionInput OutputOf(UMaterialExpressionMaterialFunctionCall* Call, const FName Name)
	{
		FExpressionInput Input;
		Input.Expression = Call;
		Input.OutputIndex = FMath::Max(0, Call->FunctionOutputs.IndexOfByPredicate([Name](const FFunctionExpressionOutput& Each) { return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Name; }));
		return Input;
	}

	/** Connects a material's output to a function call's output named Name. */
	void Take(FExpressionInput& To, UMaterialExpressionMaterialFunctionCall* Call, const FName Name)
	{
		const int32 Index = Call->FunctionOutputs.IndexOfByPredicate([Name](const FFunctionExpressionOutput& Each) { return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == Name; });
		To.Connect(Index, Call);
	}

	/** A mesh's slots: their names and materials. */
	TArray<TPair<FName, UMaterialInterface*>> SlotsOf(const UObject& Mesh)
	{
		TArray<TPair<FName, UMaterialInterface*>> Slots;
		if (const UStaticMesh* Static = Cast<UStaticMesh>(&Mesh))
		{
			for (const FStaticMaterial& Slot : Static->GetStaticMaterials())
			{
				Slots.Emplace(Slot.MaterialSlotName, Slot.MaterialInterface);
			}
		}
		else if (const USkeletalMesh* Skeletal = Cast<USkeletalMesh>(&Mesh))
		{
			for (const FSkeletalMaterial& Slot : Skeletal->GetMaterials())
			{
				Slots.Emplace(Slot.MaterialSlotName, Slot.MaterialInterface);
			}
		}
		return Slots;
	}

	/** Gives a mesh's slot a material. */
	void SetSlot(UObject& Mesh, const int32 Slot, UMaterialInterface* Material)
	{
		Mesh.Modify();
		if (UStaticMesh* Static = Cast<UStaticMesh>(&Mesh))
		{
			Static->GetStaticMaterials()[Slot].MaterialInterface = Material;
		}
		else if (USkeletalMesh* Skeletal = Cast<USkeletalMesh>(&Mesh))
		{
			Skeletal->GetMaterials()[Slot].MaterialInterface = Material;
		}
	}
}

namespace DreamCity::Weathering
{
	FWeatherer::FWeatherer(const FString& InOut)
		: Out(InOut)
	{
	}

	bool FWeatherer::LoadFunctions(const bool bSeason)
	{
		using namespace DreamCityWeatheringPrivate;
		Weather = LoadObject<UMaterialFunction>(nullptr, WeatherPath);
		if (!Weather)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s does not load: the plugin's content is older than the weather's function"), WeatherPath);
			return false;
		}
		if (bSeason)
		{
			Season = LoadObject<UMaterialFunction>(nullptr, SeasonPath);
			if (!Season)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s does not load: the plugin's content is older than the season's function"), SeasonPath);
				return false;
			}
			Bend = LoadObject<UMaterialFunction>(nullptr, DreamCity::Trails::BendFunctionPath);
			if (!Bend)
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s does not load: the plugin's content is older than the trodden bend's function"), DreamCity::Trails::BendFunctionPath);
				return false;
			}
		}
		return true;
	}

	UPackage* FWeatherer::PackageFor(const FString& Name)
	{
		const FString Path = Out / Name;
		UPackage* Package = FPackageName::DoesPackageExist(Path) ? LoadPackage(nullptr, *Path, LOAD_None) : nullptr;
		Package = Package ? Package : CreatePackage(*Path);
		if (UObject* Old = StaticFindObject(UObject::StaticClass(), Package, *Name))
		{
			Old->Rename(*MakeUniqueObjectName(GetTransientPackage(), Old->GetClass(), *(Name + TEXT("_Old"))).ToString(), GetTransientPackage(),
				REN_DontCreateRedirectors | REN_NonTransactional);
			Old->ClearFlags(RF_Public | RF_Standalone);
		}
		return Package;
	}

	void FWeatherer::Keep(UObject& Object)
	{
		Written.AddUnique(&Object);
	}

	UMaterial* FWeatherer::CopyRoot(UMaterial& Root, const ECopy Kind)
	{
		using namespace DreamCityWeatheringPrivate;
		if (Root.bUseMaterialAttributes)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s draws by material attributes: not copied"), *Root.GetPathName());
			bFailed = true;
			return nullptr;
		}
		const FString Name = Root.GetName() + SuffixOf(Kind);
		UMaterial* Copy = DuplicateObject<UMaterial>(&Root, PackageFor(Name), *Name);
		Copy->SetFlags(RF_Public | RF_Standalone);
		UMaterialEditorOnlyData* Data = Copy->GetEditorOnlyData();
		UMaterialExpressionMaterialFunctionCall* Call = CastChecked<UMaterialExpressionMaterialFunctionCall>(
			UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Call->SetMaterialFunction(Weather);
		// Its colour: what fed it, or the colour it was set to, or black, as a material with nothing there is drawn.
		FExpressionInput Colour = Data->BaseColor;
		if (!Colour.Expression)
		{
			UMaterialExpressionConstant3Vector* Constant = CastChecked<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionConstant3Vector::StaticClass()));
			Constant->Constant = Data->BaseColor.UseConstant ? FLinearColor(Data->BaseColor.Constant) : FLinearColor::Black;
			Colour = FExpressionInput();
			Colour.Expression = Constant;
		}
		Feed(Call, TEXT("BaseColor"), Colour);
		// Its roughness: what fed it, or the number it was set to; with neither, the function's own, a material's own too.
		FExpressionInput Rough = Data->Roughness;
		if (!Rough.Expression && Data->Roughness.UseConstant)
		{
			UMaterialExpressionConstant* Constant = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionConstant::StaticClass()));
			Constant->R = Data->Roughness.Constant;
			Rough = FExpressionInput();
			Rough.Expression = Constant;
		}
		FExpressionInput Bump = (Data->Normal.Expression && Copy->bTangentSpaceNormal) ? Data->Normal : FExpressionInput();
		const FExpressionInput Occlusion = Data->AmbientOcclusion;
		// A plant's or a ground's: the season first, so the weather lies over it -- its colour, its roughness and its normal
		// through MF_DreamCitySeason. A plant's opacity too, its tints, leaves and spreads parameters of the library's names;
		// a ground's fallen leaves, as much of them as its LitterAmount, in its LitterTint, only along a kerb on a road where
		// its Gutter says (the library's carriageway's). A decal takes the weather alone.
		const bool bPlant = Kind == ECopy::Plant;
		if (bPlant || (Kind == ECopy::Ground && Copy->MaterialDomain == MD_Surface))
		{
			UMaterialExpressionMaterialFunctionCall* Seasoning = CastChecked<UMaterialExpressionMaterialFunctionCall>(
				UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionMaterialFunctionCall::StaticClass()));
			Seasoning->SetMaterialFunction(Season);
			Feed(Seasoning, TEXT("BaseColor"), Colour);
			if (Rough.Expression)
			{
				Feed(Seasoning, TEXT("Roughness"), Rough);
			}
			if (Bump.Expression)
			{
				Feed(Seasoning, TEXT("Normal"), Bump);
			}
			if (bPlant && Data->OpacityMask.Expression)
			{
				Feed(Seasoning, TEXT("OpacityMask"), Data->OpacityMask);
				Take(Data->OpacityMask, Seasoning, TEXT("OpacityMask"));
			}
			if (!bPlant)
			{
				FeedFlag(Copy, Seasoning, TEXT("Foliage"), false);
				FeedFlag(Copy, Seasoning, TEXT("Ground"), true);
				// A ground's ambient occlusion -- its seams' -- none where fallen leaves lie over them.
				if (Occlusion.Expression)
				{
					Feed(Seasoning, TEXT("AmbientOcclusion"), Occlusion);
					Take(Data->AmbientOcclusion, Seasoning, TEXT("AmbientOcclusion"));
				}
			}
			for (const FSeasonInput& Input : bPlant ? TConstArrayView<FSeasonInput>(SeasonInputs) : TConstArrayView<FSeasonInput>(GroundInputs))
			{
				FeedParameter(Copy, Seasoning, Input);
			}
			// A plant's: bent over where something treads (MF_DreamCityTrailBend), after what offsets it already -- its wind.
			if (bPlant && Bend)
			{
				UMaterialExpressionMaterialFunctionCall* Bending = CastChecked<UMaterialExpressionMaterialFunctionCall>(
					UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionMaterialFunctionCall::StaticClass()));
				Bending->SetMaterialFunction(Bend);
				if (Data->WorldPositionOffset.Expression)
				{
					Feed(Bending, TEXT("Offset"), Data->WorldPositionOffset);
				}
				for (const FSeasonInput& Input : BendInputs)
				{
					FeedParameter(Copy, Bending, Input);
				}
				Take(Data->WorldPositionOffset, Bending, TEXT("WorldPositionOffset"));
			}
			Colour = OutputOf(Seasoning, TEXT("BaseColor"));
			Rough = OutputOf(Seasoning, TEXT("Roughness"));
			if (Bump.Expression)
			{
				Bump = OutputOf(Seasoning, TEXT("Normal"));
			}
			Feed(Call, TEXT("BaseColor"), Colour);
		}
		// A prop's: how much of the weather it takes, a parameter of its own -- 0 on an instance for a slot no rain reaches.
		if (Kind == ECopy::Prop)
		{
			UMaterialExpressionScalarParameter* Weathered = CastChecked<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Copy, UMaterialExpressionScalarParameter::StaticClass()));
			Weathered->ParameterName = WeatheredParameter;
			Weathered->DefaultValue = 1.0f;
			FExpressionInput Amount;
			Amount.Expression = Weathered;
			Feed(Call, WeatheredParameter, Amount);
		}
		if (Rough.Expression)
		{
			Feed(Call, TEXT("Roughness"), Rough);
		}
		Take(Data->BaseColor, Call, TEXT("BaseColor"));
		Take(Data->Roughness, Call, TEXT("Roughness"));
		// Its normal, a normal map's in tangent space, flattened under water and snow; one it has not, it still has not.
		if (Bump.Expression)
		{
			Feed(Call, TEXT("Normal"), Bump);
			Take(Data->Normal, Call, TEXT("Normal"));
		}
		UMaterialEditingLibrary::LayoutMaterialExpressions(Copy);
		Copy->PreEditChange(nullptr);
		Copy->PostEditChange();
		FAssetRegistryModule::AssetCreated(Copy);
		Written.Add(Copy);
		UE_LOG(LogDreamCity, Display, TEXT("%s -> %s"), *Root.GetPathName(), *Copy->GetPathName());
		return Copy;
	}

	UMaterialInterface* FWeatherer::Copy(UMaterialInterface* Material, const ECopy Kind)
	{
		using namespace DreamCityWeatheringPrivate;
		if (!Material)
		{
			return nullptr;
		}
		const FString Key = FString(SuffixOf(Kind)) + Material->GetPathName();
		if (UMaterialInterface* const* Done = Copies.Find(Key))
		{
			return *Done;
		}
		UMaterialInterface* Made = nullptr;
		if (UMaterial* Root = Cast<UMaterial>(Material))
		{
			Made = CopyRoot(*Root, Kind);
		}
		else if (UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Material))
		{
			UMaterialInterface* Parent = Copy(Instance->Parent, Kind);
			if (Parent)
			{
				const FString Name = Instance->GetName() + SuffixOf(Kind);
				UMaterialInstanceConstant* Child = DuplicateObject<UMaterialInstanceConstant>(Instance, PackageFor(Name), *Name);
				Child->SetFlags(RF_Public | RF_Standalone);
				Child->SetParentEditorOnly(Parent);
				Child->PostEditChange();
				FAssetRegistryModule::AssetCreated(Child);
				Written.Add(Child);
				UE_LOG(LogDreamCity, Display, TEXT("%s -> %s"), *Instance->GetPathName(), *Child->GetPathName());
				Made = Child;
			}
		}
		else
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s is neither a material nor a material instance constant: not copied"), *Material->GetPathName());
			bFailed = true;
		}
		Copies.Add(Key, Made);
		return Made;
	}

	bool FWeatherer::Save(const TConstArrayView<UObject*> Others)
	{
		TArray<UObject*> All = Written;
		for (UObject* Other : Others)
		{
			All.AddUnique(Other);
		}
		bool bSaved = true;
		for (UObject* Asset : All)
		{
			UPackage* Package = Asset->GetPackage();
			const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			Args.Error = GError;
			if (!UPackage::SavePackage(Package, Asset, *Filename, Args))
			{
				UE_LOG(LogDreamCity, Error, TEXT("%s did not save"), *Filename);
				bSaved = false;
			}
		}
		bFailed |= !bSaved;
		return bSaved;
	}

	TArray<UMaterialInterface*> ChainOf(UMaterialInterface* Material)
	{
		TArray<UMaterialInterface*> Chain;
		while (Material)
		{
			Chain.Add(Material);
			const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
			Material = Instance ? Instance->Parent.Get() : nullptr;
		}
		return Chain;
	}

	bool TakesWeather(const UMaterialInterface* Material)
	{
		using namespace DreamCityWeatheringPrivate;
		const UMaterial* Root = Material ? Material->GetMaterial() : nullptr;
		if (!Root)
		{
			return false;
		}
		const auto IsOurs = [](const UObject* Function)
		{
			const FString Package = Function ? Function->GetPackage()->GetName() : FString();
			return Package == WeatherPackage || Package == NaturePackage;
		};
		for (const FMaterialFunctionInfo& Info : Root->GetCachedExpressionData().FunctionInfos)
		{
			if (IsOurs(Info.Function))
			{
				return true;
			}
		}
		for (const UMaterialExpression* Expression : Root->GetExpressions())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			if (Call && IsOurs(Call->MaterialFunction))
			{
				return true;
			}
		}
		return false;
	}

	bool IsLeafSlot(const FName Slot, const UMaterialInterface* Material, const TConstArrayView<FName> LeafSlots)
	{
		if (Slot.ToString().EndsWith(TEXT("Leaves"), ESearchCase::IgnoreCase) || LeafSlots.Contains(Slot))
		{
			return true;
		}
		const UMaterial* Root = Material ? Material->GetMaterial() : nullptr;
		return Root && Root->GetShadingModels().HasShadingModel(MSM_TwoSidedFoliage);
	}

	FPropResult HookUp(const TConstArrayView<UObject*> Meshes, const FPropOptions& Options)
	{
		using namespace DreamCityWeatheringPrivate;
		FPropResult Result;
		FWeatherer Weatherer(Options.Out);
		bool bLoaded = false;
		const UMaterialInterface* Look = nullptr;
		const auto Say = [&Result](const FString& Line)
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s"), *Line);
			Result.Lines.Add(Line);
		};
		for (UObject* Mesh : Meshes)
		{
			if (!Mesh || (!Mesh->IsA<UStaticMesh>() && !Mesh->IsA<USkeletalMesh>()))
			{
				continue;
			}
			const FString Package = Mesh->GetPackage()->GetName();
			if (!Options.Roots.ContainsByPredicate([&Package](const FString& Root) { return Package.StartsWith(Root); }))
			{
				Say(FString::Printf(TEXT("%s: left alone, not the project's own content"), *Package));
				++Result.Skipped;
				continue;
			}
			++Result.Meshes;
			const TArray<TPair<FName, UMaterialInterface*>> Slots = SlotsOf(*Mesh);
			FString Kit;
			bool bChanged = false;
			for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
			{
				UMaterialInterface* Material = Slots[Slot].Value;
				const FString Where = FString::Printf(TEXT("%s slot %d (%s)"), *Package, Slot, *Slots[Slot].Key.ToString());
				UMaterialInterface* Hooked = Material;
				if (!Material)
				{
					Say(Where + TEXT(": no material, left as it is"));
				}
				else if (TakesWeather(Material))
				{
					Say(FString::Printf(TEXT("%s: %s takes the weather already"), *Where, *Material->GetPathName()));
				}
				else
				{
					const bool bLeaves = IsLeafSlot(Slots[Slot].Key, Material, Options.LeafSlots);
					if (Options.bDryRun)
					{
						Say(FString::Printf(TEXT("%s: %s would be copied as %s"), *Where, *Material->GetPathName(),
							bLeaves ? TEXT("leaves, following the season (_Seasoned)") : TEXT("an upright piece taking the weather (_Weathered)")));
					}
					else
					{
						if (!bLoaded)
						{
							bLoaded = Weatherer.LoadFunctions(/*bSeason*/ true);
							if (!bLoaded)
							{
								Result.bFailed = true;
								return Result;
							}
						}
						Hooked = Weatherer.Copy(Material, bLeaves ? ECopy::Plant : ECopy::Prop);
						// Leaves take the season's tints, leaves and spreads as the plant Look has them, on an instance of their own.
						if (Hooked && bLeaves)
						{
							Look = Look ? Look : LoadObject<UMaterialInterface>(nullptr, *(Options.Look.Contains(TEXT(".")) ? Options.Look : Options.Look + TEXT(".") + FPackageName::GetShortName(Options.Look)));
							UMaterialInstanceConstant* Leaves = Cast<UMaterialInstanceConstant>(Hooked);
							if (!Leaves)
							{
								const FString Name = TEXT("MI_") + Hooked->GetName();
								Leaves = NewObject<UMaterialInstanceConstant>(Weatherer.PackageFor(Name), *Name, RF_Public | RF_Standalone);
								Leaves->SetParentEditorOnly(Hooked);
								FAssetRegistryModule::AssetCreated(Leaves);
								Weatherer.Keep(*Leaves);
							}
							for (const FSeasonInput& Input : SeasonInputs)
							{
								const FHashedMaterialParameterInfo Info(Input.Name);
								FLinearColor Colour;
								float Value = 0.0f;
								if (Look && Input.bVector && Look->GetVectorParameterValue(Info, Colour))
								{
									Leaves->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Input.Name), Colour);
								}
								else if (Look && !Input.bVector && Look->GetScalarParameterValue(Info, Value))
								{
									Leaves->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Input.Name), Value);
								}
							}
							Leaves->PostEditChange();
							Hooked = Leaves;
						}
						if (!Hooked)
						{
							Result.bFailed = true;
							Hooked = Material;
						}
						Say(FString::Printf(TEXT("%s: %s -> %s"), *Where, *Material->GetPathName(), *Hooked->GetPathName()));
					}
				}
				Kit += FString::Printf(TEXT("%s\"%s\""), Kit.IsEmpty() ? TEXT("") : TEXT(", "), Hooked ? *FPackageName::ObjectPathToPackageName(Hooked->GetPathName()) : TEXT(""));
				if (Hooked != Material && !Options.bCopies && !Options.bDryRun)
				{
					SetSlot(*Mesh, Slot, Hooked);
					bChanged = true;
				}
			}
			if (bChanged)
			{
				Mesh->PostEditChange();
				Mesh->MarkPackageDirty();
				Result.Changed.Add(Mesh);
			}
			if (Options.bCopies && !Options.bDryRun)
			{
				Say(FString::Printf(TEXT("%s: Materials = (%s);"), *Package, *Kit));
			}
		}
		if (Options.bSave && !Options.bDryRun && !Weatherer.Save(Result.Changed))
		{
			Result.bFailed = true;
		}
		Result.bFailed |= Weatherer.Failed();
		Say(FString::Printf(TEXT("%d meshes hooked up, %d changed, %d left alone; %d packages made"), Result.Meshes, Result.Changed.Num(), Result.Skipped, Weatherer.Made().Num()));
		return Result;
	}

	TArray<UObject*> MeshesIn(const FString& Folder)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		FString Path = Folder;
		Path.RemoveFromEnd(TEXT("/"));
		Registry.ScanPathsSynchronous({ Path }, /*bForceRescan*/ false);
		FARFilter Filter;
		Filter.PackagePaths.Add(*Path);
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
		TArray<UObject*> Meshes;
		for (const FAssetData& Asset : Assets)
		{
			if (UObject* Mesh = Asset.GetAsset())
			{
				Meshes.Add(Mesh);
			}
		}
		return Meshes;
	}
}
