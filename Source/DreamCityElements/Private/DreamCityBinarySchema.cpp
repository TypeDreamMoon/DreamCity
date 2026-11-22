// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBinarySchema.h"

#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/StructuredArchive.h"
#include "UObject/Class.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"

namespace DreamCityBinarySchemaPrivate
{
	/** Properties in binary, each name an index into a table kept beside them. */
	class FWriter final : public FMemoryWriter
	{
	public:
		TArray<FString> Names;

		explicit FWriter(TArray<uint8>& Bytes)
			: FMemoryWriter(Bytes)
		{
			SetWantBinaryPropertySerialization(true);
		}

		virtual FArchive& operator<<(FName& Name) override
		{
			// By the name as written, its case and number included.
			const uint64 Key = static_cast<uint64>(Name.GetDisplayIndex().ToUnstableInt()) << 32 | static_cast<uint32>(Name.GetNumber());
			int32* Found = IndexOf.Find(Key);
			if (!Found)
			{
				Found = &IndexOf.Add(Key, Names.Add(Name.ToString()));
			}
			*this << *Found;
			return *this;
		}

	private:
		TMap<uint64, int32> IndexOf;
	};

	class FReader final : public FMemoryReader
	{
	public:
		FReader(const TArray<uint8>& Bytes, const TArray<FName>& InNames)
			: FMemoryReader(Bytes)
			, Names(InNames)
		{
			SetWantBinaryPropertySerialization(true);
		}

		virtual FArchive& operator<<(FName& Name) override
		{
			int32 Index = INDEX_NONE;
			*this << Index;
			if (!Names.IsValidIndex(Index))
			{
				SetError();
				Name = NAME_None;
				return *this;
			}
			Name = Names[Index];
			return *this;
		}

	private:
		const TArray<FName>& Names;
	};

	/**
	 * How a property's value is written in binary, as a code a later build reads it back by: a number's size and kind
	 * (i8 .. i64, u8 .. u64, f32, f64), bool, name, str; enum, an enumerator written by its name; arr(<an element's>);
	 * map(<a key's>)(<a value's>); a struct with a serializer of its own, native(<its path>), else struct(<its path>), its
	 * own line telling its properties. False for what has no code: an object, a set, a delegate.
	 */
	bool CodeOf(const FProperty& Property, FString& Out, TArray<const UScriptStruct*>& Reached)
	{
		const FByteProperty* Byte = CastField<FByteProperty>(&Property);
		if (Property.IsA<FEnumProperty>() || (Byte && Byte->Enum))
		{
			Out = TEXT("enum");
			return true;
		}
		if (const FNumericProperty* Number = CastField<FNumericProperty>(&Property))
		{
			const int32 Size = Number->GetElementSize();
			if (Number->IsFloatingPoint())
			{
				Out = Size == 4 ? TEXT("f32") : TEXT("f64");
				return Size == 4 || Size == 8;
			}
			const bool bSigned = Property.IsA<FInt8Property>() || Property.IsA<FInt16Property>() || Property.IsA<FIntProperty>() || Property.IsA<FInt64Property>();
			Out = FString::Printf(TEXT("%s%d"), bSigned ? TEXT("i") : TEXT("u"), Size * 8);
			return Size == 1 || Size == 2 || Size == 4 || Size == 8;
		}
		if (Property.IsA<FBoolProperty>())
		{
			Out = TEXT("bool");
			return true;
		}
		if (Property.IsA<FNameProperty>())
		{
			Out = TEXT("name");
			return true;
		}
		if (Property.IsA<FStrProperty>())
		{
			Out = TEXT("str");
			return true;
		}
		if (const FArrayProperty* Array = CastField<FArrayProperty>(&Property))
		{
			FString Inner;
			if (!CodeOf(*Array->Inner, Inner, Reached))
			{
				return false;
			}
			Out = FString::Printf(TEXT("arr(%s)"), *Inner);
			return true;
		}
		if (const FMapProperty* Map = CastField<FMapProperty>(&Property))
		{
			FString Key;
			FString Value;
			if (!CodeOf(*Map->GetKeyProperty(), Key, Reached) || !CodeOf(*Map->GetValueProperty(), Value, Reached))
			{
				return false;
			}
			Out = FString::Printf(TEXT("map(%s)(%s)"), *Key, *Value);
			return true;
		}
		if (const FStructProperty* Struct = CastField<FStructProperty>(&Property))
		{
			if (Struct->Struct->StructFlags & STRUCT_SerializeNative)
			{
				Out = FString::Printf(TEXT("native(%s)"), *Struct->Struct->GetPathName());
				return true;
			}
			Reached.AddUnique(Struct->Struct);
			Out = FString::Printf(TEXT("struct(%s)"), *Struct->Struct->GetPathName());
			return true;
		}
		return false;
	}

	/** Every struct reached from Root, Root first, each a line: its path, then each property SerializeBin writes with Ar,
	 *  in order, as |name=code*count. Empty when a property has no code. */
	TArray<FString> Describe(const UScriptStruct& Root, FArchive& Ar)
	{
		TArray<const UScriptStruct*> Reached = { &Root };
		TArray<FString> Lines;
		for (int32 Index = 0; Index < Reached.Num(); ++Index)
		{
			const UScriptStruct& Struct = *Reached[Index];
			FString Line = Struct.GetPathName();
			for (const FProperty* Property = Struct.PropertyLink; Property; Property = Property->PropertyLinkNext)
			{
				if (!Property->ShouldSerializeValue(Ar))
				{
					continue;
				}
				FString Code;
				if (!CodeOf(*Property, Code, Reached))
				{
					return {};
				}
				Line += FString::Printf(TEXT("|%s=%s*%d"), *Property->GetName(), *Code, Property->ArrayDim);
			}
			Lines.Add(MoveTemp(Line));
		}
		return Lines;
	}

	/** A schema read back: each struct's properties as written, in order, by its path. */
	struct FField
	{
		FName Name;
		FString Code;
		int32 Count = 1;
	};

	struct FSchema
	{
		FString Root;
		TMap<FString, TArray<FField>> Structs;
	};

	bool Parse(const TArray<FString>& Lines, FSchema& Out)
	{
		for (const FString& Line : Lines)
		{
			TArray<FString> Parts;
			Line.ParseIntoArray(Parts, TEXT("|"), false);
			if (Parts.IsEmpty() || Parts[0].IsEmpty())
			{
				return false;
			}
			TArray<FField>& Fields = Out.Structs.Add(Parts[0]);
			if (Out.Root.IsEmpty())
			{
				Out.Root = Parts[0];
			}
			for (int32 Index = 1; Index < Parts.Num(); ++Index)
			{
				FString Name;
				FString Rest;
				FString Code;
				FString Count;
				if (!Parts[Index].Split(TEXT("="), &Name, &Rest) || !Rest.Split(TEXT("*"), &Code, &Count, ESearchCase::CaseSensitive, ESearchDir::FromEnd))
				{
					return false;
				}
				Fields.Add({ FName(*Name), Code, FMath::Max(1, FCString::Atoi(*Count)) });
			}
		}
		return !Out.Root.IsEmpty();
	}

	/** A code's head -- before its first bracket -- and what its first and second brackets hold. */
	void SplitCode(const FStringView Code, FStringView& OutHead, FStringView& OutFirst, FStringView& OutSecond)
	{
		OutFirst = FStringView();
		OutSecond = FStringView();
		int32 Open = INDEX_NONE;
		if (!Code.FindChar(TEXT('('), Open))
		{
			OutHead = Code;
			return;
		}
		OutHead = Code.Left(Open);
		int32 Depth = 0;
		int32 Start = Open + 1;
		int32 Group = 0;
		for (int32 Index = Open; Index < Code.Len(); ++Index)
		{
			if (Code[Index] == TEXT('('))
			{
				if (Depth++ == 0)
				{
					Start = Index + 1;
				}
			}
			else if (Code[Index] == TEXT(')') && --Depth == 0)
			{
				(Group++ == 0 ? OutFirst : OutSecond) = Code.Mid(Start, Index - Start);
			}
		}
	}

	struct FContext
	{
		FReader& Ar;
		const FSchema& Schema;
		/** Of a struct written by one path, read into a struct as it is now: the property each field goes into, or none.
		 *  Each list kept apart from the map, so that one in use stays where it is while the structs within are read and
		 *  theirs added. */
		TMap<TPair<FString, const UScriptStruct*>, TUniquePtr<TArray<const FProperty*>>> Fields;
	};

	/** A number written as Head, into Property at Value when it holds a number -- an integer into an integer or a floating
	 *  point, a floating point into a floating point -- else past it. */
	bool ReadNumber(FReader& Ar, const FStringView Head, const FProperty* Property, void* Value)
	{
		int64 Integer = 0;
		double Real = 0.0;
		bool bReal = false;
		if (Head == TEXT("i8")) { int8 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("u8")) { uint8 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("i16")) { int16 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("u16")) { uint16 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("i32")) { int32 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("u32")) { uint32 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("i64")) { int64 V = 0; Ar << V; Integer = V; }
		else if (Head == TEXT("u64")) { uint64 V = 0; Ar << V; Integer = static_cast<int64>(V); }
		else if (Head == TEXT("f32")) { float V = 0.0f; Ar << V; Real = V; bReal = true; }
		else if (Head == TEXT("f64")) { double V = 0.0; Ar << V; Real = V; bReal = true; }
		else
		{
			return false;
		}
		if (!Value || !Property)
		{
			return true;
		}
		// Not into an enum: an enumerator is written by its name, not its number.
		const FNumericProperty* Number = CastField<FNumericProperty>(Property);
		const FByteProperty* Byte = CastField<FByteProperty>(Property);
		if (!Number || (Byte && Byte->Enum))
		{
			return true;
		}
		if (Number->IsFloatingPoint())
		{
			Number->SetFloatingPointPropertyValue(Value, bReal ? Real : static_cast<double>(Integer));
		}
		else if (!bReal)
		{
			Number->SetIntPropertyValue(Value, Integer);
		}
		return true;
	}

	/** An enumerator written by its name, into Property at Value when it is of an enum that has it -- by the name as
	 *  written, else without the enum's prefix -- else past it. */
	bool ReadEnum(FReader& Ar, const FProperty* Property, void* Value)
	{
		FName Name;
		Ar << Name;
		const FEnumProperty* AsEnum = CastField<FEnumProperty>(Property);
		const FByteProperty* AsByte = CastField<FByteProperty>(Property);
		const UEnum* Enum = AsEnum ? AsEnum->GetEnum() : AsByte ? AsByte->Enum.Get() : nullptr;
		if (!Enum || Name.IsNone())
		{
			return !Ar.IsError();
		}
		int64 Number = INDEX_NONE;
		if (Enum->HasAnyEnumFlags(EEnumFlags::Flags))
		{
			Number = Enum->GetValueOrBitfieldFromString(*Name.ToString());
		}
		else
		{
			int32 Index = Enum->GetIndexByName(Name);
			if (Index == INDEX_NONE)
			{
				FString Short = Name.ToString();
				int32 Colon = INDEX_NONE;
				if (Short.FindLastChar(TEXT(':'), Colon))
				{
					Short.RightChopInline(Colon + 1);
				}
				Index = Enum->GetIndexByNameString(Short);
			}
			Number = Index == INDEX_NONE ? INDEX_NONE : Enum->GetValueByIndex(Index);
		}
		if (Number != INDEX_NONE)
		{
			if (AsEnum)
			{
				AsEnum->GetUnderlyingProperty()->SetIntPropertyValue(Value, Number);
			}
			else
			{
				AsByte->SetIntPropertyValue(Value, Number);
			}
		}
		return !Ar.IsError();
	}

	bool ReadStruct(FContext& Context, const FString& Path, const UScriptStruct* Into, void* Value);

	/** A value written as Code, into Property at Value when it can take it, else past it. */
	bool ReadValue(FContext& Context, const FStringView Code, const FProperty* Property, void* Value)
	{
		FReader& Ar = Context.Ar;
		if (!Value)
		{
			Property = nullptr;
		}
		FStringView Head;
		FStringView First;
		FStringView Second;
		SplitCode(Code, Head, First, Second);
		if (Head == TEXT("bool"))
		{
			uint8 Byte = 0;
			Ar << Byte;
			if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
			{
				Bool->SetPropertyValue(Value, Byte != 0);
			}
			return !Ar.IsError();
		}
		if (Head == TEXT("name"))
		{
			FName Name;
			Ar << Name;
			if (const FNameProperty* AsName = CastField<FNameProperty>(Property))
			{
				AsName->SetPropertyValue(Value, Name);
			}
			else if (const FStrProperty* AsText = CastField<FStrProperty>(Property))
			{
				AsText->SetPropertyValue(Value, Name.ToString());
			}
			return !Ar.IsError();
		}
		if (Head == TEXT("str"))
		{
			FString Text;
			Ar << Text;
			if (const FStrProperty* AsText = CastField<FStrProperty>(Property))
			{
				AsText->SetPropertyValue(Value, Text);
			}
			else if (const FNameProperty* AsName = CastField<FNameProperty>(Property))
			{
				AsName->SetPropertyValue(Value, FName(*Text));
			}
			return !Ar.IsError();
		}
		if (Head == TEXT("enum"))
		{
			return ReadEnum(Ar, Property, Value);
		}
		if (Head == TEXT("arr"))
		{
			int32 Count = 0;
			Ar << Count;
			if (Ar.IsError() || Count < 0 || Count > Ar.TotalSize() - Ar.Tell())
			{
				return false;
			}
			if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
			{
				FScriptArrayHelper Helper(Array, Value);
				Helper.EmptyAndAddValues(Count);
				for (int32 Index = 0; Index < Count; ++Index)
				{
					if (!ReadValue(Context, First, Array->Inner, Helper.GetRawPtr(Index)))
					{
						return false;
					}
				}
				return true;
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (!ReadValue(Context, First, nullptr, nullptr))
				{
					return false;
				}
			}
			return true;
		}
		if (Head == TEXT("map"))
		{
			int32 Removed = 0;
			Ar << Removed;
			for (int32 Index = 0; Index < Removed; ++Index)
			{
				if (!ReadValue(Context, First, nullptr, nullptr))
				{
					return false;
				}
			}
			int32 Count = 0;
			Ar << Count;
			if (Ar.IsError() || Count < 0 || Count > Ar.TotalSize() - Ar.Tell())
			{
				return false;
			}
			const FMapProperty* Map = CastField<FMapProperty>(Property);
			TOptional<FScriptMapHelper> Helper;
			if (Map)
			{
				Helper.Emplace(Map, Value);
				Helper->EmptyValues(Count);
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Pair = Helper ? Helper->AddDefaultValue_Invalid_NeedsRehash() : INDEX_NONE;
				if (!ReadValue(Context, First, Map ? Map->GetKeyProperty() : nullptr, Helper ? Helper->GetKeyPtr(Pair) : nullptr)
					|| !ReadValue(Context, Second, Map ? Map->GetValueProperty() : nullptr, Helper ? Helper->GetValuePtr(Pair) : nullptr))
				{
					if (Helper)
					{
						Helper->Rehash();
					}
					return false;
				}
			}
			if (Helper)
			{
				Helper->Rehash();
			}
			return true;
		}
		if (Head == TEXT("native"))
		{
			const UScriptStruct* Native = FindObject<UScriptStruct>(nullptr, *FString(First));
			if (!Native)
			{
				return false;
			}
			FStructuredArchiveFromArchive Adapter(Ar);
			const FStructProperty* Struct = CastField<FStructProperty>(Property);
			if (Struct && Struct->Struct == Native)
			{
				const_cast<UScriptStruct*>(Native)->SerializeItem(Adapter.GetSlot(), Value, nullptr);
			}
			else
			{
				void* Temporary = FMemory::Malloc(Native->GetStructureSize(), Native->GetMinAlignment());
				Native->InitializeStruct(Temporary);
				const_cast<UScriptStruct*>(Native)->SerializeItem(Adapter.GetSlot(), Temporary, nullptr);
				Native->DestroyStruct(Temporary);
				FMemory::Free(Temporary);
			}
			return !Ar.IsError();
		}
		if (Head == TEXT("struct"))
		{
			const FStructProperty* Struct = CastField<FStructProperty>(Property);
			return ReadStruct(Context, FString(First), Struct ? Struct->Struct.Get() : nullptr, Struct ? Value : nullptr);
		}
		return ReadNumber(Ar, Head, Property, Value) && !Ar.IsError();
	}

	bool ReadStruct(FContext& Context, const FString& Path, const UScriptStruct* Into, void* Value)
	{
		const TArray<FField>* Fields = Context.Schema.Structs.Find(Path);
		if (!Fields)
		{
			return false;
		}
		// Each field's property in the struct as it is now: by name, of as many as were written.
		TUniquePtr<TArray<const FProperty*>>& Found = Context.Fields.FindOrAdd({ Path, Into });
		if (!Found)
		{
			Found = MakeUnique<TArray<const FProperty*>>();
			for (const FField& Field : *Fields)
			{
				const FProperty* Property = Into ? Into->FindPropertyByName(Field.Name) : nullptr;
				Found->Add(Property && Property->ArrayDim == Field.Count ? Property : nullptr);
			}
		}
		const TArray<const FProperty*>& Properties = *Found;
		for (int32 Index = 0; Index < Fields->Num(); ++Index)
		{
			const FField& Field = (*Fields)[Index];
			const FProperty* Property = Properties[Index];
			for (int32 Element = 0; Element < Field.Count; ++Element)
			{
				if (!ReadValue(Context, Field.Code, Property, Property ? Property->ContainerPtrToValuePtr<void>(Value, Element) : nullptr))
				{
					return false;
				}
			}
		}
		return !Context.Ar.IsError();
	}
}

namespace DreamCity::BinarySchema
{
	void Write(const UScriptStruct& Struct, const void* Value, TArray<uint8>& OutBytes, TArray<FString>& OutNames, TArray<FString>& OutSchema)
	{
		using namespace DreamCityBinarySchemaPrivate;
		OutBytes.Reset();
		FWriter Writer(OutBytes);
		Struct.SerializeBin(Writer, const_cast<void*>(Value));
		OutNames = MoveTemp(Writer.Names);
		OutSchema = Describe(Struct, Writer);
	}

	TArray<FString> SchemaOf(const UScriptStruct& Struct)
	{
		using namespace DreamCityBinarySchemaPrivate;
		TArray<uint8> Bytes;
		FWriter Writer(Bytes);
		return Describe(Struct, Writer);
	}

	bool Read(const UScriptStruct& Struct, void* Value, const TArray<uint8>& Bytes, const TArray<FString>& Names, const TArray<FString>& Schema)
	{
		using namespace DreamCityBinarySchemaPrivate;
		TArray<FName> NameTable;
		NameTable.Reserve(Names.Num());
		for (const FString& Name : Names)
		{
			NameTable.Add(FName(*Name));
		}
		FReader Reader(Bytes, NameTable);
		// As it was written: straight back.
		if (Schema.IsEmpty() || Schema == SchemaOf(Struct))
		{
			Struct.SerializeBin(Reader, Value);
			return !Reader.IsError() && Reader.AtEnd();
		}
		FSchema Written;
		if (!Parse(Schema, Written))
		{
			return false;
		}
		FContext Context{ Reader, Written, {} };
		return ReadStruct(Context, Written.Root, &Struct, Value) && !Reader.IsError() && Reader.AtEnd();
	}
}
