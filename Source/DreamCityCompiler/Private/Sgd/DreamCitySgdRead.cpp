// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySgdImport.h"

#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "Misc/PackagePath.h"
#include "UObject/Linker.h"
#include "UObject/LinkerLoad.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "UObject/UObjectThreadContext.h"
#include "UObject/UnrealType.h"

namespace DreamCity::Sgd
{
	namespace
	{
		/** A field's name as the Blueprint gives it, without spaces or case: "Main Grammar" is "maingrammar". */
		FString Key(const FString& Name)
		{
			return Name.Replace(TEXT(" "), TEXT("")).ToLower();
		}

		/** The fields of one object, or of one value of a structure, found by their names. */
		class FFields
		{
		public:
			FFields() = default;

			FFields(const UStruct* InStruct, const void* InData)
				: Type(InStruct)
				, Data(InData)
			{
			}

			bool IsValid() const
			{
				return Type && Data;
			}

			bool Has(const TCHAR* Name) const
			{
				return Find(Name) != nullptr;
			}

			/** A string, a name or a text. */
			FString String(const TCHAR* Name) const
			{
				const FProperty* Property = Find(Name);
				const void* Value = Property ? Property->ContainerPtrToValuePtr<void>(Data) : nullptr;
				if (const FStrProperty* Str = CastField<FStrProperty>(Property))
				{
					return Str->GetPropertyValue(Value);
				}
				if (const FNameProperty* NameProperty = CastField<FNameProperty>(Property))
				{
					return NameProperty->GetPropertyValue(Value).ToString();
				}
				if (const FTextProperty* Text = CastField<FTextProperty>(Property))
				{
					return Text->GetPropertyValue(Value).ToString();
				}
				return FString();
			}

			bool Bool(const TCHAR* Name, const bool bDefault = false) const
			{
				const FBoolProperty* Property = CastField<FBoolProperty>(Find(Name));
				return Property ? Property->GetPropertyValue_InContainer(Data) : bDefault;
			}

			double Number(const TCHAR* Name, const double Default = 0) const
			{
				const FNumericProperty* Property = CastField<FNumericProperty>(Find(Name));
				if (!Property || Property->IsEnum())
				{
					return Default;
				}
				const void* Value = Property->ContainerPtrToValuePtr<void>(Data);
				return Property->IsFloatingPoint() ? Property->GetFloatingPointPropertyValue(Value) : static_cast<double>(Property->GetSignedIntPropertyValue(Value));
			}

			FVector Vector(const TCHAR* Name, const FVector& Default = FVector::ZeroVector) const
			{
				const FStructProperty* Property = CastField<FStructProperty>(Find(Name));
				return Property && Property->Struct == TBaseStructure<FVector>::Get() ? *Property->ContainerPtrToValuePtr<FVector>(Data) : Default;
			}

			/** An enumeration's value by the name it is shown by: "vertical", "Y". */
			FString Enum(const TCHAR* Name) const
			{
				const FProperty* Property = Find(Name);
				const void* Value = Property ? Property->ContainerPtrToValuePtr<void>(Data) : nullptr;
				if (const FByteProperty* Byte = CastField<FByteProperty>(Property); Byte && Byte->Enum)
				{
					return Byte->Enum->GetDisplayNameTextByValue(Byte->GetPropertyValue(Value)).ToString();
				}
				if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
				{
					const int64 Number = EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value);
					return EnumProperty->GetEnum()->GetDisplayNameTextByValue(Number).ToString();
				}
				return FString();
			}

			UObject* Object(const TCHAR* Name) const
			{
				const FObjectPropertyBase* Property = CastField<FObjectPropertyBase>(Find(Name));
				return Property ? Property->GetObjectPropertyValue_InContainer(Data) : nullptr;
			}

			FFields Struct(const TCHAR* Name) const
			{
				const FStructProperty* Property = CastField<FStructProperty>(Find(Name));
				return Property ? FFields(Property->Struct, Property->ContainerPtrToValuePtr<void>(Data)) : FFields();
			}

			/** Each element of an array of structures. */
			TArray<FFields> Structs(const TCHAR* Name) const
			{
				TArray<FFields> Out;
				const FArrayProperty* Property = CastField<FArrayProperty>(Find(Name));
				const FStructProperty* Inner = Property ? CastField<FStructProperty>(Property->Inner) : nullptr;
				if (Inner)
				{
					FScriptArrayHelper Array(Property, Property->ContainerPtrToValuePtr<void>(Data));
					for (int32 Index = 0; Index < Array.Num(); ++Index)
					{
						Out.Add(FFields(Inner->Struct, Array.GetRawPtr(Index)));
					}
				}
				return Out;
			}

			/** Each element of an array of objects, none where an element is empty. */
			TArray<UObject*> Objects(const TCHAR* Name) const
			{
				TArray<UObject*> Out;
				const FArrayProperty* Property = CastField<FArrayProperty>(Find(Name));
				const FObjectPropertyBase* Inner = Property ? CastField<FObjectPropertyBase>(Property->Inner) : nullptr;
				if (Inner)
				{
					FScriptArrayHelper Array(Property, Property->ContainerPtrToValuePtr<void>(Data));
					for (int32 Index = 0; Index < Array.Num(); ++Index)
					{
						Out.Add(Inner->GetObjectPropertyValue(Array.GetRawPtr(Index)));
					}
				}
				return Out;
			}

		private:
			const FProperty* Find(const TCHAR* Name) const
			{
				if (!IsValid())
				{
					return nullptr;
				}
				const FString Wanted = Key(Name);
				for (TFieldIterator<FProperty> It(Type); It; ++It)
				{
					if (Key(It->GetAuthoredName()) == Wanted)
					{
						return *It;
					}
				}
				return nullptr;
			}

			const UStruct* Type = nullptr;
			const void* Data = nullptr;
		};

		/**
		 * A rule read again from its file into a package of its own. A mesh a rule names that is not in the project
		 * loads as nothing, and with it its path; here it is held by a stand-in instead, a mesh made for the purpose,
		 * which StandIns maps back to the path. The copy is let go of with this.
		 */
		class FRuleCopy
		{
		public:
			explicit FRuleCopy(const UObject& Rule)
			{
				static int32 Copies = 0;
				const FString PackageName = Rule.GetPackage()->GetName();
				Package = CreatePackage(*FString::Printf(TEXT("/Temp/DreamCitySgd/%s_%d"), *FPackageName::GetShortName(PackageName), Copies++));
				Package->SetFlags(RF_Transient);

				// The file's imports, listed before any is resolved.
				FLinkerLoad* Linker = nullptr;
				{
					TRefCountPtr<FUObjectSerializeContext> Context(FUObjectThreadContext::Get().GetSerializeContext());
					BeginLoad(Context, TEXT("DreamCitySgd"));
					Linker = GetPackageLinker(Package, FPackagePath::FromPackageNameChecked(PackageName), LOAD_NoVerify | LOAD_NoWarn | LOAD_Quiet, nullptr);
					EndLoad(Context);
				}
				if (!Linker)
				{
					return;
				}

				// Each mesh as it is in the project, or a stand-in.
				static const FName StaticMeshName(TEXT("StaticMesh"));
				for (int32 Index = 0; Index < Linker->ImportMap.Num(); ++Index)
				{
					FObjectImport& Import = Linker->ImportMap[Index];
					if (Import.ClassName != StaticMeshName || !Import.OuterIndex.IsImport())
					{
						continue;
					}
					const FString Path = Linker->GetPathName(FPackageIndex::FromImport(Index));
					const FString MeshPackage = Linker->GetPathName(Import.OuterIndex);
					UObject* Mesh = StaticFindObject(UStaticMesh::StaticClass(), nullptr, *Path);
					if (!Mesh && FPackageName::DoesPackageExist(MeshPackage))
					{
						Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
					}
					if (!Mesh)
					{
						Mesh = NewObject<UStaticMesh>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), TEXT("DreamCitySgdStandIn")), RF_Transient);
						StandIns.Add(Mesh, MeshPackage);
					}
					Import.XObject = Mesh;
				}
				{
					TRefCountPtr<FUObjectSerializeContext> Context(FUObjectThreadContext::Get().GetSerializeContext());
					BeginLoad(Context, TEXT("DreamCitySgd"));
					Linker->LoadAllObjects(true);
					EndLoad(Context);
				}
				Copy = FindObject<UObject>(Package, *Rule.GetName());
			}

			~FRuleCopy()
			{
				ResetLoaders(Package);
				ForEachObjectWithPackage(Package, [](UObject* Object)
				{
					Object->ClearFlags(RF_Standalone | RF_Public);
					Object->MarkAsGarbage();
					return true;
				});
				Package->MarkAsGarbage();
				for (const TPair<const UObject*, FString>& StandIn : StandIns)
				{
					const_cast<UObject*>(StandIn.Key)->MarkAsGarbage();
				}
			}

			/** The rule as its file says, or null when the file could not be read again. */
			const UObject* Copy = nullptr;

			/** Each stand-in, and the package path of the mesh it stands for. */
			TMap<const UObject*, FString> StandIns;

		private:
			UPackage* Package = nullptr;
		};

		bool ReadRule(const UObject& Rule, FDreamCitySgdRule& Out, FString& OutError)
		{
			const FRuleCopy Copy(Rule);
			const UObject& Source = Copy.Copy ? *Copy.Copy : Rule;
			const FFields Data = FFields(Source.GetClass(), &Source).Struct(TEXT("Rule"));
			if (!Data.IsValid() || !Data.Has(TEXT("Modules Infos")))
			{
				OutError = FString::Printf(TEXT("%s, a %s, is not a shape grammar rule: it has no Rule with Modules Infos"), *Rule.GetPathName(), *Rule.GetClass()->GetName());
				return false;
			}

			Out.Path = Rule.GetPathName();
			Out.Grammar = Data.String(TEXT("grammar"));
			Out.bOverrideGrammar = Data.Bool(TEXT("Override profile grammar"), true);
			Out.PositionOnSlot = Data.Number(TEXT("position on slot"), 0.5);
			Out.bUseUpVector = Data.Bool(TEXT("Use up vector"));
			Out.RandomPosition = Data.Vector(TEXT("Rand Pos Range"));
			Out.RandomRotation = Data.Vector(TEXT("Rand Rot Range"));
			Out.RandomScale = Data.Vector(TEXT("Rand Scale Range"));
			Out.PositionOffset = Data.Vector(TEXT("Pos Offset"));
			Out.Scale = Data.Vector(TEXT("override scale"), FVector::OneVector);
			Out.bSplineMesh = Data.Bool(TEXT("Spawn Spline Mesh"));

			for (const FFields& Module : Data.Structs(TEXT("Modules Infos")))
			{
				FDreamCitySgdModule& Each = Out.Modules.AddDefaulted_GetRef();
				Each.Symbol = Module.String(TEXT("Symbol"));
				if (const UObject* Mesh = Module.Object(TEXT("Mesh")))
				{
					if (const FString* Path = Copy.StandIns.Find(Mesh))
					{
						Each.Mesh = *Path;
					}
					else if (const UStaticMesh* StaticMesh = Cast<UStaticMesh>(Mesh))
					{
						Each.Mesh = StaticMesh->GetPackage()->GetName();
						Each.bMeshFound = true;
						Each.Bounds = StaticMesh->GetBoundingBox();
					}
				}
				Each.Size = Module.Number(TEXT("Size"));
				Each.bGuessSize = Module.Bool(TEXT("GuessSize"));
				Each.bScalable = Module.Bool(TEXT("Scalable"));
				Each.PivotOffset = Module.Vector(TEXT("PivotOffset"));
				Each.bGuessPivotOffset = Module.Bool(TEXT("GuessPivotOffset"));
				const FString Axis = Module.Enum(TEXT("MeshForwardAxis"));
				Each.ForwardAxis = Axis == TEXT("Y") ? EAxis::Y : Axis == TEXT("Z") ? EAxis::Z : EAxis::X;
				Each.bFlipForward = Module.Bool(TEXT("FlipForwardAxis"));
			}
			return true;
		}
	}

	bool Read(const FStringView Definition, FDreamCitySgdDefinition& Out, FString& OutError)
	{
		Out = FDreamCitySgdDefinition();
		FString ObjectPath(Definition);
		if (!ObjectPath.Contains(TEXT(".")))
		{
			ObjectPath += TEXT(".") + FPackageName::GetShortName(ObjectPath);
		}
		const FString PackageName = FPackageName::ObjectPathToPackageName(ObjectPath);
		if (!FPackageName::IsValidLongPackageName(PackageName) || !FPackageName::DoesPackageExist(PackageName))
		{
			OutError = FString::Printf(TEXT("there is no asset at %s"), *ObjectPath);
			return false;
		}
		const UObject* Asset = LoadObject<UObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("%s does not load: the PCG Primitives plugin, whose classes it is made of, must be enabled"), *ObjectPath);
			return false;
		}
		const FFields Fields(Asset->GetClass(), Asset);
		if (!Fields.Has(TEXT("Slots")) || !Fields.Has(TEXT("Main Grammar")))
		{
			OutError = FString::Printf(TEXT("%s, a %s, is not a shape grammar definition: it has no Slots and Main Grammar"), *ObjectPath, *Asset->GetClass()->GetName());
			return false;
		}

		Out.Path = Asset->GetPathName();
		Out.Description = Fields.String(TEXT("Description"));
		const FString Orientation = Fields.Enum(TEXT("orientation"));
		if (Orientation.Contains(TEXT("horizontal")))
		{
			Out.Orientation = EDreamCitySgdOrientation::Horizontal;
		}
		else if (!Orientation.IsEmpty() && !Orientation.Contains(TEXT("vertical")))
		{
			OutError = FString::Printf(TEXT("%s's orientation, %s, is neither vertical nor horizontal"), *ObjectPath, *Orientation);
			return false;
		}
		Out.MainGrammar = Fields.String(TEXT("Main Grammar"));
		Out.RuleGrammar = Fields.String(TEXT("Rule Grammar"));
		Out.bUseGrammar = Fields.Bool(TEXT("Use Grammar"), true);
		Out.bReverseSpline = Fields.Bool(TEXT("Reverse Spline"));
		Out.MinimumSize = Fields.Number(TEXT("Minimum Size"));

		TMap<const UObject*, int32> Rules;
		for (const FFields& Slot : Fields.Structs(TEXT("Slots")))
		{
			FDreamCitySgdSlot& Each = Out.Slots.AddDefaulted_GetRef();
			Each.Symbol = Slot.String(TEXT("Symbol"));
			Each.Size = Slot.Number(TEXT("size"));
			Each.bScalable = Slot.Bool(TEXT("scalable"));
			Each.bMirror = Slot.Bool(TEXT("Mirror"));
			Each.Offset = Slot.Vector(TEXT("offset"));
			Each.bCorner = Slot.Bool(TEXT("is corner"));
			for (const UObject* Rule : Slot.Objects(TEXT("Shape Grammar Rules")))
			{
				if (!Rule)
				{
					Each.Rules.Add(INDEX_NONE);
					continue;
				}
				if (const int32* Known = Rules.Find(Rule))
				{
					Each.Rules.Add(*Known);
					continue;
				}
				FDreamCitySgdRule Parsed;
				if (!ReadRule(*Rule, Parsed, OutError))
				{
					return false;
				}
				const int32 Index = Out.Rules.Add(MoveTemp(Parsed));
				Rules.Add(Rule, Index);
				Each.Rules.Add(Index);
			}
		}
		return true;
	}
}
