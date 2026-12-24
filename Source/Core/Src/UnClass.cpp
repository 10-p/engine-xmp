/*=============================================================================
	UnClass.cpp: Object class implementation.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "CorePrivate.h"

/*-----------------------------------------------------------------------------
	FPropertyTag.
-----------------------------------------------------------------------------*/

//
// A tag describing a class property, to aid in serialization.
//
struct FPropertyTag
{
	// Archive for counting property sizes.
	class FArchiveCountSize : public FArchive
	{
	public:
		FArchiveCountSize( FArchive& InSaveAr )
		: Size(0), SaveAr(InSaveAr)
		{
			ArIsSaving     = InSaveAr.IsSaving();
			ArIsPersistent = InSaveAr.IsPersistent();
		}
		INT Size;
	private:
		FArchive& SaveAr;
		FArchive& operator<<( UObject*& Obj )
		{
			INT Index = SaveAr.MapObject(Obj);
			return *this << AR_INDEX(Index);
		}
		FArchive& operator<<( FName& Name )
		{
			INT Index = SaveAr.MapName(&Name);
			return *this << AR_INDEX(Index);
		}
		void Serialize( void* V, INT Length )
		{
			Size += Length;
		}
	};

	// Variables.
	BYTE	Type;		// Type of property, 0=end.
	BYTE	Info;		// Packed info byte.
	FName	Name;		// Name of property.
	FName	ItemName;	// Struct name if UStructProperty.
	INT		Size;       // Property size.
	INT		ArrayIndex;	// Index if an array; else 0.

	// Constructors.
	FPropertyTag()
	{}
	FPropertyTag( FArchive& InSaveAr, UProperty* Property, INT InIndex, BYTE* Value )
	:	Type		( Property->GetID() )
	,	Name		( Property->GetFName() )
	,	ItemName	( NAME_None     )
	,	Size		( 0             )
	,	ArrayIndex	( InIndex       )
	,	Info		( Property->GetID() )
	{
		// Handle structs.
		UStructProperty* StructProperty = Cast<UStructProperty>( Property );
		if( StructProperty )
			ItemName = StructProperty->Struct->GetFName();

		// Set size.
		FArchiveCountSize ArCount( InSaveAr );
		SerializeTaggedProperty( ArCount, Property, Value, 0 );
		Size = ArCount.Size;

		// Update info bits.
		Info |=
		(	Size==1		? 0x00
		:	Size==2     ? 0x10
		:	Size==4     ? 0x20
		:	Size==12	? 0x30
		:	Size==16	? 0x40
		:	Size<=255	? 0x50
		:	Size<=65536 ? 0x60
		:			      0x70);
		UBoolProperty* Bool = Cast<UBoolProperty>( Property );
		if( ArrayIndex || (Bool && (*(BITFIELD*)Value & Bool->BitMask)) )
			Info |= 0x80;
	}

	// Serializer.
	friend FArchive& operator<<( FArchive& Ar, FPropertyTag& Tag )
	{
		static TCHAR PrevTag[NAME_SIZE]=TEXT("");
		guard(FPropertyTag<<);
		BYTE SizeByte;
		_WORD SizeWord;
		INT SizeInt;

		// Name.
		guard(TagName);
		Ar << Tag.Name;
		if( Tag.Name == NAME_None )
			return Ar;
		appStrcpy( PrevTag, *Tag.Name );
		unguard;

		// Packed info byte:
		// Bit 0..3 = raw type.
		// Bit 4..6 = serialized size: [1 2 4 12 16 byte word int].
		// Bit 7    = array flag.
		Ar << Tag.Info;
		Tag.Type = Tag.Info & 0x0f;
		if( Tag.Type == NAME_StructProperty )
			Ar << Tag.ItemName;
		switch( Tag.Info & 0x70 )
		{
			case 0x00:
				Tag.Size = 1;
				break;
			case 0x10:
				Tag.Size = 2;
				break;
			case 0x20:
				Tag.Size = 4;
				break;
			case 0x30:
				Tag.Size = 12;
				break;
			case 0x40:
				Tag.Size = 16;
				break;
			case 0x50:
				SizeByte =  Tag.Size;
				Ar       << SizeByte;
				Tag.Size =  SizeByte;
				break;
			case 0x60:
				SizeWord =  Tag.Size;
				Ar       << SizeWord;
				Tag.Size =  SizeWord;
				break;
			case 0x70:
				SizeInt		=  Tag.Size;
				Ar          << SizeInt;
				Tag.Size    =  SizeInt;
				break;
		}
		if( (Tag.Info&0x80) && Tag.Type!=NAME_BoolProperty )
		{
			BYTE B
			=	(Tag.ArrayIndex<=127  ) ? (Tag.ArrayIndex    )
			:	(Tag.ArrayIndex<=16383) ? (Tag.ArrayIndex>>8 )+0x80
			:	                          (Tag.ArrayIndex>>24)+0xC0;
			Ar << B;
			if( (B & 0x80)==0 )
			{
				Tag.ArrayIndex = B;
			}
			else if( (B & 0xC0)==0x80 )
			{
				BYTE C = Tag.ArrayIndex & 255;
				Ar << C;
				Tag.ArrayIndex = ((INT)(B&0x7F)<<8) + ((INT)C);
			}
			else
			{
				BYTE C = Tag.ArrayIndex>>16;
				BYTE D = Tag.ArrayIndex>>8;
				BYTE E = Tag.ArrayIndex;
				Ar << C << D << E;
				Tag.ArrayIndex = ((INT)(B&0x3F)<<24) + ((INT)C<<16) + ((INT)D<<8) + ((INT)E);
			}
		}
		else Tag.ArrayIndex = 0;
		return Ar;
		unguardf(( TEXT("(After %s)"), PrevTag ));
	}

	// Property serializer.
	void SerializeTaggedProperty( FArchive& Ar, UProperty* Property, BYTE* Value, INT MaxReadBytes )
	{
		guard(FPropertyTag::SerializeTaggedProperty);
		if( Property->GetClass()==UBoolProperty::StaticClass() )
		{
			UBoolProperty* Bool = (UBoolProperty*)Property;
			check(Bool->BitMask!=0);
			if( Ar.IsLoading() )				
			{
				if( Info&0x80)	*(BITFIELD*)Value |=  Bool->BitMask;
				else			*(BITFIELD*)Value &= ~Bool->BitMask;
			}
		}
		else
		{
#if U2_RETAIL
			Property->SerializeItem( Ar, Value );
#else
			Property->SerializeItem( Ar, Value, MaxReadBytes );
#endif
		}
		unguard;
	}
};

/*-----------------------------------------------------------------------------
	UField implementation.
-----------------------------------------------------------------------------*/

UField::UField( ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UField* InSuperField )
: UObject				( EC_NativeConstructor, InClass, InName, InPackageName, InFlags )
, SuperField			( InSuperField )
, Next					( NULL )
, HashNext				( NULL )
{}
UField::UField( EStaticConstructor, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags )
: UObject				( EC_StaticConstructor, InName, InPackageName, InFlags )
, Next					( NULL )
, HashNext				( NULL )
{}
UField::UField( UField* InSuperField )
:	SuperField( InSuperField )
{}
UClass* UField::GetOwnerClass()
{
	guardSlow(UField::GetOwnerClass);
	UObject* Obj;
	for( Obj=this; Obj->GetClass()!=UClass::StaticClass(); Obj=Obj->GetOuter() );
	return (UClass*)Obj;
	unguardSlow;
}
void UField::Bind()
{
	guard(UField::Bind);
	unguard;
}
void UField::PostLoad()
{
	guard(UField::PostLoad);
	Super::PostLoad();
	Bind();
	unguard;
}
void UField::Serialize( FArchive& Ar )
{
	guard(UField::Serialize);
	Super::Serialize( Ar );

	Ar << SuperField << Next;
	if( Ar.IsLoading() )
		HashNext = NULL;

	unguardobj;
}
INT UField::GetPropertiesSize()
{
	return 0;
}
UBOOL UField::MergeBools()
{
	return 1;
}
void UField::AddCppProperty( UProperty* Property )
{
	guard(UField::AddCppProperty);
	appErrorf(TEXT("UField::AddCppProperty"));
	unguard;
}
void UField::Register()
{
	guard(UField::Register);
	Super::Register();
	if( SuperField )
		SuperField->ConditionalRegister();
	unguard;
}
IMPLEMENT_CLASS(UField)

/*-----------------------------------------------------------------------------
	UStruct implementation.
-----------------------------------------------------------------------------*/

//
// Constructors.
//
UStruct::UStruct( ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UStruct* InSuperStruct )
:	UField			( EC_NativeConstructor, UClass::StaticClass(), InName, InPackageName, InFlags, InSuperStruct )
,	ScriptText		( NULL )
,	CppText			( NULL )
,	Children		( NULL )
,	PropertiesSize	( InSize )
,	Script			()
,	TextPos			( 0 )
,	Line			( 0 )
,	RefLink			( NULL )
,	PropertyLink	( NULL )
,	ConfigLink	    ( NULL )
,	ConstructorLink	( NULL )
,	FriendlyName	( /*Uninitialized*/ )
{}
UStruct::UStruct( EStaticConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags )
:	UField			( EC_StaticConstructor, InName, InPackageName, InFlags )
,	ScriptText		( NULL )
,	CppText			( NULL )
,	Children		( NULL )
,	PropertiesSize	( InSize )
,	Script			()
,	TextPos			( 0 )
,	Line			( 0 )
,	RefLink			( NULL )
,	PropertyLink	( NULL )
,	ConfigLink	    ( NULL )
,	ConstructorLink	( NULL )
,	FriendlyName	( /*Uninitialized*/ )
{ NATIVE_STRUCT_REGISTER( this, InSize ); }
UStruct::UStruct( UStruct* InSuperStruct )
:	UField( InSuperStruct )
,	PropertiesSize( InSuperStruct ? InSuperStruct->GetPropertiesSize() : 0 )
,	FriendlyName( GetFName() )
,	RefLink( NULL )
{}

//
// Add a property.
//
void UStruct::AddCppProperty( UProperty* Property )
{
	guard(UStruct::AddCppProperty);
	Property->Next = Children;
	Children       = Property;
	unguard;
}

//
// Register.
//
void UStruct::Register()
{
	guard(UStruct::Register);
	Super::Register();

	// Friendly name.
	FriendlyName = GetFName();

	unguard;
}

//
// Link offsets.
//
void UStruct::Link( FArchive& Ar, UBOOL Props )
{
	guard(UStruct::Link);

	// Link the properties.
	guard(LinkProperties);
	if( Props )
	{
		// The sizeof() of a native class's C++ class (NATIVE_STRUCT_SIZE, UnClass.h); the script layout computed
		// below must come out the same, or script and C++ disagree about where members are.
		INT NativeSize = NATIVE_STRUCT_SIZE( this );
		PropertiesSize = 0;
		if( GetInheritanceSuper() )
		{
			Ar.Preload( GetInheritanceSuper() );
			PropertiesSize = Align(GetInheritanceSuper()->GetPropertiesSize(),4);
		}
		UProperty* Prev = NULL;
		for( UField* Field=Children; Field; Field=Field->Next )
		{
			Ar.Preload( Field );
			if( Field->GetOuter()!=this )
				break;
			UProperty* Property = Cast<UProperty>( Field );
			if( Property )
			{
				if( Prev && (Prev->PropertyFlags & CPF_NoExport) && !(Property->PropertyFlags & CPF_NoExport) )
					appThrowf( TEXT("NoExport variables must be defined last: %s"), Property->GetName() );
				Property->Link( Ar, Prev );
				PropertiesSize = Property->Offset + LINKED_PROPERTY_SIZE( this, Property );
				Prev = Property;
			}
		}
		PropertiesSize = Align(PropertiesSize,4);
		if( NativeSize && NativeSize!=PropertiesSize )
			NATIVE_LAYOUT_MISMATCH( this, PropertiesSize, NativeSize );
	}
	else
	{
		UProperty* Prev = NULL;
		for( UField* Field=Children; Field && Field->GetOuter()==this; Field=Field->Next )
		{
			UProperty* Property = Cast<UProperty>( Field );
			if( Property )
			{
				UBoolProperty*	BoolProperty = Cast<UBoolProperty>(Property);
				INT				SavedOffset = Property->Offset;
				BITFIELD		SavedBitMask = BoolProperty ? BoolProperty->BitMask : 0;

				Property->Link( Ar, Prev );
				Property->Offset = SavedOffset;
				Prev = Property;

				if(Cast<UBoolProperty>(Property))
					Cast<UBoolProperty>(Property)->BitMask = SavedBitMask;
			}
		}
	}
	unguard;

	// Link the references, structs, and arrays for optimized cleanup.
	// Note: Could optimize further by adding UProperty::NeedsDynamicRefCleanup, excluding things like arrays of ints.
	guard(LinkRefs);
	UProperty** RefLinkPtr = (UProperty**)&RefLink;
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It; ++It)
	{
		if( Cast<UObjectProperty>(*It) || Cast<UStructProperty>(*It) || Cast<UArrayProperty>(*It) || Cast<UDelegateProperty>(*It) )
		{
			*RefLinkPtr = *It;
			RefLinkPtr=&(*RefLinkPtr)->NextRef;
		}
	}
	*RefLinkPtr = NULL;
	unguard;

	// Link the cleanup.
	guard(LinkCleanup);
	TMap<UProperty*,INT> Map;
	UProperty** PropertyLinkPtr    = &PropertyLink;
	UProperty** ConfigLinkPtr      = &ConfigLink;
	UProperty** ConstructorLinkPtr = &ConstructorLink;
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> ItC(this); ItC; ++ItC )
	{
		if( (ItC->PropertyFlags & CPF_Net) && !GIsEditor )
		{
			ItC->RepOwner = *ItC;
			FArchive TempAr;
			INT iCode = ItC->RepOffset;
			ItC->GetOwnerClass()->SerializeExpr( iCode, TempAr );
			Map.Set( *ItC, iCode );
			for( TFieldIterator<UProperty,CLASS_IsAUProperty> ItD(this); *ItD!=*ItC; ++ItD )
			{
				if( ItD->PropertyFlags & CPF_Net )
				{
					INT* iCodePtr = Map.Find( *ItD );
					check(iCodePtr);
					if
					(	iCode-ItC->RepOffset==*iCodePtr-ItD->RepOffset
					&&	appMemcmp(&ItC->GetOwnerClass()->Script(ItC->RepOffset),&ItD->GetOwnerClass()->Script(ItD->RepOffset),iCode-ItC->RepOffset)==0 )
					{
						ItD->RepOwner = ItC->RepOwner;
					}
				}
			}
		}
		if( ItC->PropertyFlags & CPF_NeedCtorLink )
		{
			*ConstructorLinkPtr = *ItC;
			ConstructorLinkPtr  = &(*ConstructorLinkPtr)->ConstructorLinkNext;
		}
		if( ItC->PropertyFlags & CPF_Config )
		{
			*ConfigLinkPtr = *ItC;
			ConfigLinkPtr  = &(*ConfigLinkPtr)->ConfigLinkNext;
		}
		*PropertyLinkPtr = *ItC;
		PropertyLinkPtr  = &(*PropertyLinkPtr)->PropertyLinkNext;
	}
	*PropertyLinkPtr    = NULL;
	*ConfigLinkPtr      = NULL;
	*ConstructorLinkPtr = NULL;
	unguard;

	unguard;
}

//
// Serialize all of the class's data that belongs in a particular
// bin and resides in Data.
//
#if U2_RETAIL
// (The retail function: stock Core.dll 0x1011aa80. A value is read only while the archive is not at its stopper:
// the tagged property loader sets the stopper at the end of the struct in the file, so a struct that was saved
// with fewer members is read as far as it goes.)
void UStruct::SerializeBin( FArchive& Ar, BYTE* Data )
{
	FName PropertyName(NAME_None);
	INT Index=0;
	guard(UStruct::SerializeBin);
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It; ++It )
	{
		PropertyName = It->GetFName();
		if( It->ShouldSerializeValue(Ar) )
			for( Index=0; Index<It->ArrayDim; Index++ )
				if( !Ar.AtStopper() )
					It->SerializeItem( Ar, Data + It->Offset + Index*It->ElementSize );
	}
	unguardf(( TEXT("(%s %s[%i])"), GetFullName(), *PropertyName, Index ));
}
#else
void UStruct::SerializeBin( FArchive& Ar, BYTE* Data, INT MaxReadBytes )
{
	FName PropertyName(NAME_None);
	INT MaxReadPos = Ar.Tell() + MaxReadBytes;
	INT Index=0;

	//!!OLDVER - before structs were serialized by tagged properties.
	UBOOL DecoHack = Ar.Ver() < 115 && !appStrcmp( GetName(), TEXT("DecorationLayer") );

	guard(UStruct::SerializeBin);
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It; ++It )
	{
		PropertyName = It->GetFName();
		
		//!!OLDVER
		if( DecoHack && (!appStrcmp(*PropertyName, TEXT("LitDirectional")) || !appStrcmp(*PropertyName, TEXT("DisregardTerrainLighting"))) )
		{
			debugf( NAME_Warning, TEXT("DecoHack: skipping property %s"), *PropertyName );
			continue;
		}

		if( It->ShouldSerializeValue(Ar) )
			for( Index=0; Index<It->ArrayDim; Index++ )
			{	
				if( Ar.Ver() >= 118 || !MaxReadBytes || !Ar.IsLoading() || Ar.Tell() < MaxReadPos )
					It->SerializeItem( Ar, Data + It->Offset + Index*It->ElementSize, 0 );
				else
					debugf( NAME_Warning, TEXT("Binary-serialized struct property %s of %s does not exist on disk.  Skipping."), It->GetName(), GetName() );
			}
	}
	unguardf(( TEXT("(%s %s[%i])"), GetFullName(), *PropertyName, Index ));
}
#endif
void UStruct::SerializeTaggedProperties( FArchive& Ar, BYTE* Data, UClass* DefaultsClass )
{
	FName PropertyName(NAME_None);
	INT Index=-1;
	guard(UStruct::SerializeTaggedProperties);
	check(Ar.IsLoading() || Ar.IsSaving());

	// (The retail game renames properties as it loads them: [PropRemap] in the configuration, "Class.Old=New"
	// or "Old=New". Stock Core.dll 0x1011b140 for the whole function.)
#if U2_RETAIL
	TMultiMap<FString,FString>* PropRemap = GConfig->GetSectionPrivate(TEXT("PropRemap"),0,1);
#endif

	// Find defaults.
	BYTE* Defaults      = NULL;
	INT   DefaultsCount = 0;
	if( DefaultsClass )
	{
		Defaults      = &DefaultsClass->Defaults(0);
		DefaultsCount =  DefaultsClass->Defaults.Num();
	}

	// Load/save.
#if VF_HASH_VARIABLES
	UClass* C = Cast<UClass>(this);
#endif
	if( Ar.IsLoading() )
	{
		// Load all stored properties.
		INT Count=0;
		guard(LoadStream);
		while( 1 )
		{
			FPropertyTag Tag;
			Ar << Tag;
			if( Tag.Name == NAME_None )
				break;
			PropertyName = Tag.Name;
#if U2_RETAIL
			FString* Rename = PropRemap ? PropRemap->Find( FString::Printf(TEXT("%s.%s"),GetName(),*Tag.Name) ) : NULL;
			if( Rename )
			{
				Tag.Name = FName(**Rename,FNAME_Intrinsic);
				debugf( NAME_Log, TEXT("Renaming property %s of %s to %s"), *PropertyName, GetFullName(), *Tag.Name );
				PropertyName = Tag.Name;
			}
			else
			{
				// try it again, this time without the class name specifier.
				Rename = PropRemap ? PropRemap->Find( *Tag.Name ) : NULL;
				if( Rename )
				{
					Tag.Name = FName(**Rename,FNAME_Intrinsic);
					debugf( NAME_Log, TEXT("Renaming property %s of %s to %s"), *PropertyName, GetFullName(), *Tag.Name );
					PropertyName = Tag.Name;
				}
			}
#endif
			UProperty* Property=NULL;
#if VF_HASH_VARIABLES
			if( C )
				for( UField* Node=C->VfHash[Tag.Name.GetIndex() & (UField::HASH_COUNT-1)]; Node; Node=Node->HashNext )
					if( Node->GetFName()==Tag.Name )
						{Property = Cast<UProperty>(Node); break;}
#else
			for( Property=PropertyLink; Property; Property=Property->PropertyLinkNext )
				if( Property->GetFName()==Tag.Name )
					break;
#endif
			if( !Property )
			{
#if U2_RETAIL
				debugf( NAME_DevLoad, TEXT("Property %s of %s not found"), *Tag.Name, GetFullName() );
			}
			else if( Tag.Type==NAME_StringProperty && Property->GetID()==NAME_StrProperty )
			{
				//oldver: Convert fixed-length strings: the characters up to a zero, at most Tag.Size of them.
				TCHAR Temp[256];
				INT   Max = Tag.Size ? Tag.Size+1 : 255, Num = 0;
				while( Num<Max-1 )
				{
					BYTE B;
					Ar << B;
					Temp[Num] = B;
					if( !B )
						break;
					Num++;
				}
				Temp[Num] = 0;
				*(FString*)(Data + Property->Offset + Tag.ArrayIndex * Property->ElementSize ) = Temp;
				continue;
			}
			else if( Tag.Type==NAME_ByteProperty && Property->GetID()==NAME_FloatProperty )
			{
				//oldver: Convert bytes to floats.
				BYTE B;
				Ar << B;
				*(FLOAT*)(Data + Property->Offset + Tag.ArrayIndex * Property->ElementSize ) = (FLOAT) B;
				debugf( NAME_Warning, TEXT("Converting BYTE to FLOAT for property %s of %s of value %f"), *Tag.Name, GetFullName(), (FLOAT)B );
				continue;
#else
				debugf( NAME_Warning, TEXT("Property %s of %s not found (%s)"), *Tag.Name, GetFullName(), DefaultsClass ? DefaultsClass->GetFullName() : TEXT("?") );
				check( !GIsStrict);
#endif
			}
			else if( Cast<UArrayProperty>(Property) && Tag.Type!=NAME_ArrayProperty && Cast<UArrayProperty>(Property)->Inner->GetID()==Tag.Type )
			{
				//oldver: Convert fixed-length arrays into dynamic arrays
				debugf( NAME_Warning, TEXT("Converting in %s of %s to dynamic array."), *Tag.Name, GetName() );
				UProperty* InnerProp = Cast<UArrayProperty>(Property)->Inner;
				FArray* Arr = (FArray*)(Data + Property->Offset);
				if( Arr->Num() <= Tag.ArrayIndex )
					Arr->AddZeroed( InnerProp->ElementSize, 1+Tag.ArrayIndex-Arr->Num() );
				Tag.SerializeTaggedProperty( Ar, InnerProp, (BYTE*)Arr->GetData()+Tag.ArrayIndex * InnerProp->ElementSize, 0 );
#if !U2_RETAIL
				continue;
			}
			else if( Tag.Type==NAME_ByteProperty && Property->GetID()==NAME_FloatProperty )
			{
				//oldver: Convert bytes to floats.
				BYTE B;
				Ar << B;
				*(FLOAT*)(Data + Property->Offset + Tag.ArrayIndex * Property->ElementSize ) = (FLOAT) B;
#endif
				continue;
			}
			else if( Tag.Type!=Property->GetID() )
			{
				debugf( NAME_Warning, TEXT("Type mismatch in %s of %s: file %i, class %i"), *Tag.Name, GetName(), Tag.Type, Property->GetID() );
			}
			else if( Tag.ArrayIndex>=Property->ArrayDim )
			{
				debugf( NAME_Warning, TEXT("Array bounds in %s of %s: %i/%i"), *Tag.Name, GetName(), Tag.ArrayIndex, Property->ArrayDim );
			}
			else if( Tag.Type==NAME_StructProperty && Tag.ItemName!=CastChecked<UStructProperty>(Property)->Struct->GetFName() )
			{
				debugf( NAME_Warning, TEXT("Property %s of %s struct type mismatch %s/%s"), *Tag.Name, GetName(), *Tag.ItemName, CastChecked<UStructProperty>(Property)->Struct->GetName() );
			}
			else if( !Property->ShouldSerializeValue(Ar) )
			{
				if( appStricmp(*Tag.Name,TEXT("XLevel"))!=0 )
					debugf( NAME_Warning, TEXT("Property %s of %s is not serializable"), *Tag.Name, GetName() );
			}
			else
			{
				// This property is ok: it may read no further than the tag says, and what it leaves is skipped.
				INT StartPos = Ar.Tell();
#if U2_RETAIL
				Ar.SetStopper( StartPos + Tag.Size );
#endif
				Tag.SerializeTaggedProperty( Ar, Property, Data + Property->Offset + Tag.ArrayIndex*Property->ElementSize, Tag.Size );
#if U2_RETAIL
				Ar.SetStopper( INDEX_NONE );
#else
				if( Ar.Ver() < 118 )
				{
#endif
				INT BytesSerialized = Ar.Tell() - StartPos;
#if U2_RETAIL
				check(BytesSerialized <= Tag.Size);
				if( BytesSerialized < Tag.Size )
#else
					if( BytesSerialized != Tag.Size )
#endif
				{
					// This can happen if a struct has items removed from it.
					debugf( NAME_Warning, TEXT("Tag %s of %s size mismatch.  Serialized %d but expected %d"), *Tag.Name, GetName(), BytesSerialized, Tag.Size );
					Ar.Seek( StartPos + Tag.Size );
				}
#if !U2_RETAIL
				}
#endif
				continue;
			}

			// Skip unknown or bad property.
			if( appStricmp(*Tag.Name,TEXT("XLevel"))!=0 )
#if U2_RETAIL
				debugf( NAME_DevLoad, TEXT("Skipping %i bytes of type %i"), Tag.Size, Tag.Type );
#else
				debugf( NAME_Warning, TEXT("Skipping %i bytes of type %i"), Tag.Size, Tag.Type );
#endif
			BYTE B;
			for( INT i=0; i<Tag.Size; i++ )
				Ar << B;
		}
		unguardf(( TEXT("(Count %i)"), Count ));
		Count = 0;
	}
	else
	{
		// Save tagged properties.
		guard(SaveStream);
		for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It; ++It )
		{
			if( It->ShouldSerializeValue(Ar) )
			{
				PropertyName = It->GetFName();
				for( Index=0; Index<It->ArrayDim; Index++ )
				{
					INT Offset = It->Offset + Index*It->ElementSize;
					if( (!IsA(UClass::StaticClass())&&!Defaults) || !It->Matches( Data, (Offset+It->ElementSize<=DefaultsCount) ? Defaults : NULL, Index) )
					{
 						FPropertyTag Tag( Ar, *It, Index, Data + Offset );
						Ar << Tag;
						Tag.SerializeTaggedProperty( Ar, *It, Data + Offset, 0 );
					}
				}
			}
		}
		FName Temp(NAME_None);
		Ar << Temp;
		unguard;
	}
	unguardf(( TEXT("(%s[%i])"), *PropertyName, Index ));
}
void UStruct::Destroy()
{
	guard(UStruct::Destroy);
	Script.Empty();
	Super::Destroy();
	unguard;
}

#if !U2_RETAIL	// (The retail UStruct keeps no digest of its code.)
FString UStruct::FunctionMD5()
{
	int i;
	FString MD5;

	for (i=0; i<16; i++)
		MD5 += FString::Printf(TEXT("%02x"), FunctionMD5Digest[i]);	

	return MD5;
}
#endif

void UStruct::Serialize( FArchive& Ar )
{
	guard(UStruct::Serialize);
	Super::Serialize( Ar );

	// Serialize stuff.
	Ar << ScriptText << Children;
	Ar << FriendlyName;
	check(FriendlyName!=NAME_None);

	if( Ar.Ver() >= 120 )
		Ar << CppText;

	// Compiler info.
	Ar << Line << TextPos;
#if U2_RETAIL
	if( Ar.LicenseeVer() >= 2 )		// (retail; read from the stock Core.dll)
		Ar << StructFlags;
#endif

	// Script code.
	INT ScriptSize = Script.Num();
	Ar << ScriptSize;
	if( Ar.IsLoading() )
	{
		Script.Empty();
		Script.Add( ScriptSize );
	}
	INT iCode = 0;
#if U2_RETAIL
	if( ScriptSize && Ar.IsSaving() && ParseParam( appCmdLine(), TEXT("disasm") ) )
	{
		// (retail) "-disasm": a listing of the code goes to ..\Disasm\<package>\<class>\<function>.ucd as the
		// function is saved. (Stock Core.dll 0x1011ba90.)
		FBufferArchive Listing;
		while( iCode < ScriptSize )
			SerializeExprDisasm( iCode, Ar, FDisasmInfo( &Script(0), &Listing, 0 ) );
		if( iCode != ScriptSize )
			appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode, ScriptSize );
		TCHAR  Path[512], File[256];
		TCHAR* Part = Path;
		GetPathName( NULL, Path );
		appStrcpy( File, TEXT("..\\Disasm") );
		for( TCHAR* Dot; (Dot=appStrchr(Part,'.'))!=NULL; Part=Dot+1 )
		{
			*Dot = 0;
			appStrcat( File, TEXT("\\") );
			appStrcat( File, Part );
		}
		GFileManager->MakeDirectory( File, 1 );
		appStrcat( File, TEXT("\\") );
		appStrcat( File, Part );
		appStrcat( File, TEXT(".ucd") );
		appSaveArrayToFile( Listing, File );
	}
	else
	{
#endif
		while( iCode < ScriptSize )
			SerializeExpr( iCode, Ar );
		if( iCode != ScriptSize )
			appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode, ScriptSize );
#if U2_RETAIL
	}
#endif

	// Caculate the Code MD5 for this function

#if !U2_RETAIL
	FMD5Context PContext;
	appMD5Init( &PContext );
	appMD5Update( &PContext, (unsigned char*) Script.GetData(), Script.Num() );
	appMD5Final( FunctionMD5Digest, &PContext );

	Ar.ThisContainsCode();
#endif
	// Link the properties.
	if( Ar.IsLoading() )
		Link( Ar, 1 );

	unguardobj;
}

//
// Actor reference cleanup.
//
void UStruct::CleanupDestroyed( BYTE* Data )
{
	guard(UStruct::CleanupDestroyed);
	if( GIsEditor )
	{
		// Slow cleanup in editor where optimized structures don't exist.
		for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It; ++It )
			(*It)->CleanupDestroyed(Data+It->Offset);
	}
	else
	{
		// Optimal cleanup during gameplay.
		for( UProperty* Ref=RefLink; Ref; Ref=Ref->NextRef )
			Ref->CleanupDestroyed(Data+Ref->Offset);
	}
	unguardobj;
}

#if 1 //NEW (mdf) tbd: object refs validation
UBOOL UStruct::ValidateRefs( BYTE* Data )
{
	guard(UStruct::ValidateRefs);
	
	UBOOL bResult = true;
	for( UProperty* Ref=RefLink; Ref; Ref=Ref->NextRef )
		if( !Ref->ValidateRefs( Data+Ref->Offset) )
			bResult = false;
	return bResult;
	
	unguardobj;		
}
#endif

IMPLEMENT_CLASS(UStruct);

/*-----------------------------------------------------------------------------
	UState.
-----------------------------------------------------------------------------*/

UState::UState( UState* InSuperState )
: UStruct( InSuperState )
{}
UState::UState( ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UState* InSuperState )
:	UStruct			( EC_NativeConstructor, InSize, InName, InPackageName, InFlags, InSuperState )
,	ProbeMask		( 0 )
,	IgnoreMask		( 0 )
,	StateFlags		( 0 )
,	LabelTableOffset( 0 )
{}
UState::UState( EStaticConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags )
:	UStruct			( EC_StaticConstructor, InSize, InName, InPackageName, InFlags )
,	ProbeMask		( 0 )
,	IgnoreMask		( 0 )
,	StateFlags		( 0 )
,	LabelTableOffset( 0 )
{}
void UState::Destroy()
{
	guard(UState::Destroy);
	Super::Destroy();
	unguard;
}
void UState::Serialize( FArchive& Ar )
{
	guard(UState::Serialize);
	Super::Serialize( Ar );

	// Class/State-specific union info.
	Ar << ProbeMask << IgnoreMask;
	Ar << LabelTableOffset << StateFlags;

	unguard;
}
void UState::Link( FArchive& Ar, UBOOL Props )
{
	guard(UState::Link);
	Super::Link( Ar, Props );

	// Initialize hash.
	if( GetSuperState() )
		appMemcpy( VfHash, GetSuperState()->VfHash, sizeof(VfHash) );
	else
		appMemzero( VfHash, sizeof(VfHash) );

	// Add all stuff at this node to the hash.
#if VF_HASH_VARIABLES
	for( TFieldIterator<UField> It(this); It && It->GetOuter()==this; ++It )
#else
	for( TFieldIterator<UStruct> It(this); It && It->GetOuter()==this; ++It )
#endif
	{
		INT iHash          = It->GetFName().GetIndex() & (UField::HASH_COUNT-1);
		It->HashNext       = VfHash[iHash];
		VfHash[iHash]      = *It;
	}

	unguard;
}
IMPLEMENT_CLASS(UState);

/*-----------------------------------------------------------------------------
	UClass implementation.
-----------------------------------------------------------------------------*/

//
// Register the native class.
//
void UClass::Register()
{
	guard(UClass::Register);
	Super::Register();

	// Get stashed registration info.
	const TCHAR* InClassConfigName = *(TCHAR**)&ClassConfigName;
	ClassConfigName = InClassConfigName;

	// Init default object.
	Defaults.Empty( GetPropertiesSize() );
	Defaults.Add( GetPropertiesSize() );
	GetDefaultObject()->InitClassDefaultObject( this );

	// Perform static construction.
	if( !GetSuperClass() || GetSuperClass()->ClassStaticConstructor!=ClassStaticConstructor )
		(GetDefaultObject()->*ClassStaticConstructor)();

	// Propagate inhereted flags.
	if( SuperField )
		ClassFlags |= (GetSuperClass()->ClassFlags & CLASS_Inherit);

	// Link the cleanup.
	FArchive ArDummy;
	Link( ArDummy, 0 );

	// Load defaults.
	GetDefaultObject()->LoadConfig();
	GetDefaultObject()->LoadLocalized();

	unguardf(( TEXT("(%s)"), GetName() ));
}

//
// Find the class's native constructor.
//
void UClass::Bind()
{
	guard(UClass::Bind);
	UStruct::Bind();
	check(GIsEditor || GetSuperClass() || this==UObject::StaticClass());
	if( !ClassConstructor && (GetFlags() & RF_Native) )
	{
		// Find the native implementation.
		TCHAR ProcName[256];
		appSprintf( ProcName, TEXT("autoclass%s"), GetNameCPP() );

		// Find export from the DLL.
		UPackage* ClassPackage = GetOuterUPackage();
		UClass** ClassPtr = (UClass**)ClassPackage->GetDllExport( ProcName, 0 );
		if( ClassPtr )
		{
			check(*ClassPtr);
			check(*ClassPtr==this);
			ClassConstructor = (*ClassPtr)->ClassConstructor;
		}
		else if( !GIsEditor )
		{
			// A class that the other machine named acts as its parent instead.
			if( GIsNetObjectLoad )
				debugf( NAME_Warning, TEXT("Can't bind to native class %s"), GetPathName() );
			else
				appErrorf( TEXT("Can't bind to native class %s"), GetPathName() );
		}
	}
	if( !ClassConstructor && GetSuperClass() )
	{
		// Chase down constructor in parent class.
		GetSuperClass()->Bind();
		ClassConstructor = GetSuperClass()->ClassConstructor;
	}
	check(GIsEditor || ClassConstructor);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	UClass UObject implementation.
-----------------------------------------------------------------------------*/

static INT Compare( UField* A, UField* B )
{
	if( !A->GetLinker() || !B->GetLinker() )
		return 0;
#if ENGINE_VERSION<230
	INT Diff = CompareGuids( &A->GetLinker()->Summary.Guid, &B->GetLinker()->Summary.Guid );
	if( Diff )
		return Diff;
#endif
	return A->GetLinkerIndex() - B->GetLinkerIndex();
}

void UClass::Destroy()
{
	guard(UClass::Destroy);

	// Empty arrays.
	//warning: Must be emptied explicitly in order for intrinsic classes
	// to not show memory leakage on exit.
	NetFields.Empty();
	Dependencies.Empty();
	PackageImports.Empty();
	ExitProperties( &Defaults(0), this );
	Defaults.Empty();
	DefaultPropText=TEXT("");
	if( NetPropertyMap )
	{
		delete NetPropertyMap;
		NetPropertyMap = NULL;
	}
	Super::Destroy();
	unguard;
}
void UClass::PostLoad()
{
	guard(UClass::PostLoad);
	check(ClassWithin);
	Super::PostLoad();

	// Postload super.
	if( GetSuperClass() )
		GetSuperClass()->ConditionalPostLoad();

	unguardobj;
}
void UClass::Link( FArchive& Ar, UBOOL Props )
{
	guard(UClass::Link);
	Super::Link( Ar, Props );
	if( !GIsEditor )
	{
		NetFields.Empty();
#if ENGINE_VERSION<230
		ClassReps.Empty();
		for( TFieldIterator<UField> It(this); It; ++It )
#else
		ClassReps = SuperField ? GetSuperClass()->ClassReps : TArray<FRepRecord>();
		for( TFieldIterator<UField> It(this); It && It->GetOwnerClass()==this; ++It )
#endif
		{
#if NEWNET // no old var-rep
			UFunction* F;
			if( (F=Cast<UFunction>(*It))!=NULL )
#else
			UProperty* P;
			UFunction* F;
			if( (P=Cast<UProperty>(*It))!=NULL )
			{
				if( P->PropertyFlags&CPF_Net )
				{
					NetFields.AddItem( *It );
					if( P->GetOuter()==this )
					{
						P->RepIndex = ClassReps.Num();
						for( INT i=0; i<P->ArrayDim; i++ )
							new(ClassReps)FRepRecord(P,i);
					}
				}
			}
			else if( (F=Cast<UFunction>(*It))!=NULL )
#endif
			{
				if( (F->FunctionFlags&FUNC_Net) && !F->GetSuperFunction() )
					NetFields.AddItem( *It );
			}
		}
#if NEWNET // add in our NetProperties as well
		//mjl-tbd: speed up and optimize the storage of NetPropertyMap
		NetPropertyMap = NULL;
		if( SuperField && ( GetSuperClass()->NetPropertyMap || GetSuperClass() == UObject::StaticClass() ) )
			NetPropertyMap = new THashTable<FName,FRepRecord,6>( GetSuperClass()->NetPropertyMap );
		for( INT i=0; i<NetProperties.Num(); i++ )
		{
			UProperty* Prop = NetProperties(i);
			if( !NetPropertyMap->Find( Prop->GetFName() ) )
			{
				NetPropertyMap->Set( Prop->GetFName(), FRepRecord( Prop, ClassReps.Num() ) );
				NetFields.AddItem(Prop);
				for( INT i=0; i<Prop->ArrayDim; i++ )
					new(ClassReps)FRepRecord(Prop,i);
			}
		}
		NetProperties.Empty();
#endif

		NetFields.Shrink();
		Sort( &NetFields(0), NetFields.Num() );
	}
	unguard;
}
void UClass::Serialize( FArchive& Ar )
{
	guard(UClass::Serialize);

	//needs to go before Super::Serialize, so that when it calls Link, NetProperties will be available
#if U2_RETAIL
	if( Ar.LicenseeVer() >= 7 )		// (retail; read from the stock Core.dll. XMP has it under NEWNET.)
		Ar << NetProperties;
#else
#if NEWNET
	//needs to go before Super::Serialize, so that when it calls Link, NetProperties will be available
	Ar << NetProperties;
#endif
#endif
	Super::Serialize( Ar );

	// Variables.
	if( Ar.Ver() <= 61 )//oldver
	{
		INT OldClassRecordSize=0;
		Ar << OldClassRecordSize; 
		SetFlags( RF_Public | RF_Standalone );
	}
	Ar << ClassFlags << ClassGuid;
	Ar << Dependencies << PackageImports;
	if( Ar.Ver()>=62 )
	{
		Ar << ClassWithin << ClassConfigName;
		// A settings file is named, never placed.
		if( appStrchr(*ClassConfigName,'/') || appStrchr(*ClassConfigName,'\\') || appStrchr(*ClassConfigName,':') )
			ClassConfigName = NAME_System;
	}
	else
		ClassConfigName = FName(TEXT("System"));

	if( Ar.Ver() >= 99 )
		Ar << HideCategories;

	// Defaults.
	if( Ar.IsLoading() )
	{
		check(GetPropertiesSize()>=sizeof(UObject));
		check(!GetSuperClass() || !(GetSuperClass()->GetFlags()&RF_NeedLoad));
		Defaults.Empty( GetPropertiesSize() );
		Defaults.Add( GetPropertiesSize() );
		GetDefaultObject()->InitClassDefaultObject( this );
		SerializeTaggedProperties( Ar, &Defaults(0), GetSuperClass() );
		GetDefaultObject()->LoadConfig();
		GetDefaultObject()->LoadLocalized();
		ClassUnique = 0;
		if( Ar.Ver()<=61 )//oldver
			ClassWithin = UObject::StaticClass();
	}
	else if( Ar.IsSaving() )
	{
		check(Defaults.Num()==GetPropertiesSize());
		SerializeTaggedProperties( Ar, &Defaults(0), GetSuperClass() );
	}
	else
	{
		check(Defaults.Num()==GetPropertiesSize());
		Defaults.CountBytes( Ar );
		SerializeBin( Ar, &Defaults(0), 0 );
	}
	unguardobj;
}

/*-----------------------------------------------------------------------------
	UClass constructors.
-----------------------------------------------------------------------------*/

//
// Internal constructor.
//
UClass::UClass()
:	ClassWithin( UObject::StaticClass() )
{}

//
// Create a new UClass given its superclass.
//
UClass::UClass( UClass* InBaseClass )
:	UState( InBaseClass )
,	ClassWithin( UObject::StaticClass() )
{
	guard(UClass::UClass);
	if( GetSuperClass() )
	{
		ClassWithin = GetSuperClass()->ClassWithin;
		Defaults = GetSuperClass()->Defaults;
		Bind();		
	}
	unguardobj;
}

//
// UClass autoregistry constructor.
//warning: Called at DLL init time.
//
UClass::UClass
(
	ENativeConstructor,
	DWORD			InSize,
	DWORD			InClassFlags,
	UClass*			InSuperClass,
	UClass*			InWithinClass,
	FGuid			InGuid,
	const TCHAR*	InNameStr,
	const TCHAR*    InPackageName,
	const TCHAR*    InConfigName,
	DWORD			InFlags,
	void			(*InClassConstructor)(void*),
	void			(UObject::*InClassStaticConstructor)()
)
:	UState					( EC_NativeConstructor, InSize, InNameStr, InPackageName, InFlags, InSuperClass!=this ? InSuperClass : NULL )
,	ClassFlags				( InClassFlags | CLASS_Parsed | CLASS_Compiled )
,	ClassUnique				( 0 )
,	ClassGuid				( InGuid )
,	ClassWithin				( InWithinClass )
,	ClassConfigName			()
,	Dependencies			()
,	PackageImports			()
,	Defaults				()
,	NetFields				()
,	ClassConstructor		( InClassConstructor )
,	ClassStaticConstructor	( InClassStaticConstructor )
{
	*(const TCHAR**)&ClassConfigName = InConfigName;
}

// Called when statically linked.
UClass::UClass
(
	EStaticConstructor,
	DWORD			InSize,
	DWORD			InClassFlags,
	FGuid			InGuid,
	const TCHAR*	InNameStr,
	const TCHAR*    InPackageName,
	const TCHAR*    InConfigName,
	DWORD			InFlags,
	void			(*InClassConstructor)(void*),
	void			(UObject::*InClassStaticConstructor)()
)
:	UState					( EC_StaticConstructor, InSize, InNameStr, InPackageName, InFlags )
,	ClassFlags				( InClassFlags | CLASS_Parsed | CLASS_Compiled )
,	ClassUnique				( 0 )
,	ClassGuid				( InGuid )
,	ClassConfigName			()
,	Dependencies			()
,	PackageImports			()
,	Defaults				()
,	NetFields				()
,	ClassConstructor		( InClassConstructor )
,	ClassStaticConstructor	( InClassStaticConstructor )
{
	*(const TCHAR**)&ClassConfigName = InConfigName;
}

IMPLEMENT_CLASS(UClass);

/*-----------------------------------------------------------------------------
	FDependency.
-----------------------------------------------------------------------------*/

//
// FDepdendency inlines.
//
FDependency::FDependency()
{}
FDependency::FDependency( UClass* InClass, UBOOL InDeep )
:	Class( InClass )
,	Deep( InDeep )
,	ScriptTextCRC( Class ? Class->GetScriptTextCRC() : 0 )
{}
UBOOL FDependency::IsUpToDate()
{
	guard(FDependency::IsUpToDate);
	check(Class!=NULL);
	return Class->GetScriptTextCRC()==ScriptTextCRC;
	unguard;
}
CORE_API FArchive& operator<<( FArchive& Ar, FDependency& Dep )
{
	return Ar << Dep.Class << Dep.Deep << Dep.ScriptTextCRC;
}

/*-----------------------------------------------------------------------------
	FLabelEntry.
-----------------------------------------------------------------------------*/

FLabelEntry::FLabelEntry( FName InName, INT iInCode )
:	Name	(InName)
,	iCode	(iInCode)
{}
CORE_API FArchive& operator<<( FArchive& Ar, FLabelEntry &Label )
{
	Ar << Label.Name;
	Ar << Label.iCode;
	return Ar;
}

/*-----------------------------------------------------------------------------
	UStruct implementation.
-----------------------------------------------------------------------------*/

#if U2_RETAIL
#if SERIAL_POINTER_INDEX
// A bytecode object slot holds the object's index (UnObjBas.h): the disassembler below reads and writes it as
// SerializeExpr does.
#define SCRIPT_OBJECT(iCode) SerialIndexPointer( *(INT*)&Script(iCode) )
#define DXFERPTR(T) \
    { \
        T x = NULL; \
        if (iCode + (INT)sizeof(INT) > Script.Num()) \
            appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode+(INT)sizeof(INT), Script.Num() ); \
        if (!Ar.IsLoading()) \
            x = (T) SCRIPT_OBJECT(iCode); \
        Ar << x; \
        *(INT*)&Script(iCode) = SerialPointerIndex(x); \
        iCode += sizeof (INT); \
    }
#else
#define SCRIPT_OBJECT(iCode) (*(UObject**)&Script(iCode))
#define DXFERPTR(T) DXFER(T)
#endif




//
// Serialize an expression to an archive.
// Returns expression token.
//
// The retail UStruct's script disassembler: SerializeExpr that also writes a line per token to Info, with the
// expressions inside an expression indented. "ucc make -disasm" lists every function it saves this way
// (UStruct::Serialize). Written from the stock Core.dll (0x1011c8e0): its texts in its order, on the frame of
// SerializeExpr below. As in the stock function, debug information tokens are not handled: they end the listing
// with the error for a bad token.
EExprToken UStruct::SerializeExprDisasm( INT& iCode, FArchive& Ar, FDisasmInfo Info )
{
	EExprToken Expr=(EExprToken)0;
	guard(SerializeExprDisasm);
	#define DXFER(T) {Ar << *(T*)&Script(iCode); iCode += sizeof(T); }
	#define DSUB()   SerializeExprDisasm( iCode, Ar, Info )

	// Get expr token.
	DXFER(BYTE);
	Expr = (EExprToken)Script(iCode-1);
	if( Expr >= EX_FirstNative )
	{
		// Native final function with id 1-127.
		UFunction* Function = NULL;
		for( TObjectIterator<UFunction> It; It && !Function; ++It )
			if( It->iNative==Expr )
				Function = *It;
		if( Function )
			Info.Logf( iCode, TEXT("Native(%d) %s"), Expr, Function->GetPathName() );
		else
			Info.Logf( iCode, TEXT("Native(%d) (Unknown)"), Expr );
		while( DSUB() != EX_EndFunctionParms );
	}
	else if( Expr >= EX_ExtendedNative )
	{
		// Native final function with id 256-16383.
		INT iNative = (Expr - EX_ExtendedNative)*0x100 + Script(iCode);
		UFunction* Function = NULL;
		for( TObjectIterator<UFunction> It; It && !Function; ++It )
			if( It->iNative==iNative )
				Function = *It;
		if( Function )
			Info.Logf( iCode, TEXT("Native(%d) %s"), iNative, Function->GetPathName() );
		else
			Info.Logf( iCode, TEXT("Native(%d) (Unknown)"), iNative );
		DXFER(BYTE);
		while( DSUB() != EX_EndFunctionParms );
	}
	else switch( Expr )
	{
		case EX_PrimitiveCast:
		{
			// A type conversion.
			DXFER(BYTE); //which kind of conversion
			const TCHAR* What = NULL;
			switch( Script(iCode-1) )
			{
				case CST_BoolToByte:		What = TEXT("Conversion Bool->Byte");		break;
				case CST_BoolToInt:			What = TEXT("Conversion Bool->Int");		break;
				case CST_BoolToFloat:		What = TEXT("Conversion Bool->Float");		break;
				case CST_BoolToString:		What = TEXT("Conversion Bool->String");		break;
				case CST_ByteToBool:		What = TEXT("Conversion Byte->Bool");		break;
				case CST_ByteToInt:			What = TEXT("Conversion Byte->Int");		break;
				case CST_ByteToFloat:		What = TEXT("Conversion Byte->Float");		break;
				case CST_ByteToString:		What = TEXT("Conversion Byte->String");		break;
				case CST_IntToBool:			What = TEXT("Conversion Int->Bool");		break;
				case CST_IntToByte:			What = TEXT("Conversion Int->Byte");		break;
				case CST_IntToFloat:		What = TEXT("Conversion Int->Float");		break;
				case CST_IntToString:		What = TEXT("Conversion Int->String");		break;
				case CST_FloatToBool:		What = TEXT("Conversion Float->Bool");		break;
				case CST_FloatToByte:		What = TEXT("Conversion Float->Byte");		break;
				case CST_FloatToInt:		What = TEXT("Conversion Float->Int");		break;
				case CST_FloatToString:		What = TEXT("Conversion Float->String");	break;
				case CST_ObjectToBool:		What = TEXT("Conversion Object->Bool");		break;
				case CST_ObjectToString:	What = TEXT("Conversion Object->String");	break;
				case CST_NameToBool:		What = TEXT("Conversion Name->Bool");		break;
				case CST_NameToString:		What = TEXT("Conversion Name->String");		break;
				case CST_VectorToBool:		What = TEXT("Conversion Vector->Bool");		break;
				case CST_VectorToRotator:	What = TEXT("Conversion Vector->Rotation");	break;
				case CST_VectorToString:	What = TEXT("Conversion Vector->String");	break;
				case CST_RotatorToBool:		What = TEXT("Conversion Rotation->Bool");	break;
				case CST_RotatorToVector:	What = TEXT("Conversion Rotation->Vector");	break;
				case CST_RotatorToString:	What = TEXT("Conversion Rotation->String");	break;
				case CST_StringToBool:		What = TEXT("Conversion String->Bool");		break;
				case CST_StringToByte:		What = TEXT("Conversion String->Byte");		break;
				case CST_StringToInt:		What = TEXT("Conversion String->Int");		break;
				case CST_StringToFloat:		What = TEXT("Conversion String->Float");	break;
				case CST_StringToVector:	What = TEXT("Conversion String->Vector");	break;
				case CST_StringToRotator:	What = TEXT("Conversion String->Rotation");	break;
			}
			if( What )
				Info.Logf( iCode, What );
			else
				Info.Logf( iCode, TEXT("Conversion Unknown(0x%02x)"), Script(iCode-1) );
			DSUB();
			break;
		}
		case EX_Let:
		{
			Info.Logf( iCode, TEXT("Let VariableExpr") );
			DSUB(); // Variable expr.
			Info.Logf( iCode, TEXT("Let AssignmentExpr") );
			DSUB(); // Assignment expr.
			break;
		}
		case EX_LetBool:
		{
			Info.Logf( iCode, TEXT("LetBool VariableExpr") );
			DSUB(); // Variable expr.
			Info.Logf( iCode, TEXT("LetBool AssignmentExpr") );
			DSUB(); // Assignment expr.
			break;
		}
		case EX_Jump:
		{
			Info.Logf( iCode, TEXT("Jump 0x%04X"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset.
			break;
		}
		case EX_LocalVariable:
		{
			Info.Logf( iCode, TEXT("LocalVariable %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UProperty*);
			break;
		}
		case EX_InstanceVariable:
		{
			Info.Logf( iCode, TEXT("InstanceVariable %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UProperty*);
			break;
		}
		case EX_DefaultVariable:
		{
			Info.Logf( iCode, TEXT("DefaultVariable %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UProperty*);
			break;
		}
		case EX_BoolVariable:		Info.Logf( iCode, TEXT("BoolVariable") );		break;
		case EX_Nothing:			Info.Logf( iCode, TEXT("Nothing") );			break;
		case EX_EndFunctionParms:	Info.Logf( iCode, TEXT("EndFunctionParms") );	break;
		case EX_IntZero:			Info.Logf( iCode, TEXT("IntZero") );			break;
		case EX_IntOne:				Info.Logf( iCode, TEXT("IntOne") );				break;
		case EX_True:				Info.Logf( iCode, TEXT("True") );				break;
		case EX_False:				Info.Logf( iCode, TEXT("False") );				break;
		case EX_NoObject:			Info.Logf( iCode, TEXT("NoObject") );			break;
		case EX_Self:				Info.Logf( iCode, TEXT("Self") );				break;
		case EX_IteratorPop:		Info.Logf( iCode, TEXT("IteratorPop") );		break;
		case EX_Stop:				Info.Logf( iCode, TEXT("Stop") );				break;
		case EX_IteratorNext:		Info.Logf( iCode, TEXT("IteratorNext") );		break;
		case EX_EatString:
		{
			Info.Logf( iCode, TEXT("EatString") );
			DSUB(); // String expression.
			break;
		}
		case EX_Return:
		{
			Info.Logf( iCode, TEXT("Return") );
			DSUB(); // Return expression.
			break;
		}
		case EX_FinalFunction:
		{
			Info.Logf( iCode, TEXT("FinalFunction %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UStruct*); // Stack node.
			while( DSUB() != EX_EndFunctionParms ); // Parms.
			break;
		}
		case EX_VirtualFunction:
		{
			Info.Logf( iCode, TEXT("VirtualFunction %s"), **(FName*)&Script(iCode) );
			DXFER(FName); // Virtual function name.
			while( DSUB() != EX_EndFunctionParms ); // Parms.
			break;
		}
		case EX_GlobalFunction:
		{
			Info.Logf( iCode, TEXT("GlobalFunction %s"), **(FName*)&Script(iCode) );
			DXFER(FName); // Global function name.
			while( DSUB() != EX_EndFunctionParms ); // Parms.
			break;
		}
		case EX_NativeParm:
		{
			Info.Logf( iCode, TEXT("NativeParm %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UProperty*);
			break;
		}
		case EX_ClassContext:
		{
			Info.Logf( iCode, TEXT("ClassContext ObjectExpression") );
			DSUB(); // Object expression.
			Info.Logf( iCode, TEXT("ClassContext NullExprOffset %d"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset for NULL expressions.
			Info.Logf( iCode, TEXT("ClassContext ZeroFillSizeIfSkipped %d"), Script(iCode) );
			DXFER(BYTE); // Zero-fill size if skipped.
			Info.Logf( iCode, TEXT("ClassContext ContextExpression") );
			DSUB(); // Context expression.
			break;
		}
		case EX_Context:
		{
			Info.Logf( iCode, TEXT("Context ObjectExpression") );
			DSUB(); // Object expression.
			Info.Logf( iCode, TEXT("Context NullExprOffset %d"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset for NULL expressions.
			Info.Logf( iCode, TEXT("Context ZeroFillSizeIfSkipped %d"), Script(iCode) );
			DXFER(BYTE); // Zero-fill size if skipped.
			Info.Logf( iCode, TEXT("Context ContextExpression") );
			DSUB(); // Context expression.
			break;
		}
		case EX_ArrayElement:
		{
			Info.Logf( iCode, TEXT("ArrayElement IndexExpression") );
			DSUB(); // Index expression.
			Info.Logf( iCode, TEXT("ArrayElement BaseExpression") );
			DSUB(); // Base expression.
			break;
		}
		case EX_DynArrayElement:
		{
			Info.Logf( iCode, TEXT("DynArrayElement IndexExpression") );
			DSUB(); // Index expression.
			Info.Logf( iCode, TEXT("DynArrayElement BaseExpression") );
			DSUB(); // Base expression.
			break;
		}
		case EX_DynArrayLength:
		{
			Info.Logf( iCode, TEXT("DynArrayElement BaseExpression") );
			DSUB(); // Base expression.
			break;
		}
		case EX_DynArrayInsert:
		case EX_DynArrayRemove:
		{
			Info.Logf( iCode, TEXT("DynArrayElement BaseExpression") );
			DSUB(); // Base expression
			Info.Logf( iCode, TEXT("DynArrayElement IndexExpression") );
			DSUB(); // Index
			Info.Logf( iCode, TEXT("DynArrayElement AmountExpression") );
			DSUB(); // Count
			break;
 		}
		case EX_New:
		{
			Info.Logf( iCode, TEXT("New ParentExpression") );
			DSUB(); // Parent expression.
			Info.Logf( iCode, TEXT("New NameExpression") );
			DSUB(); // Name expression.
			Info.Logf( iCode, TEXT("New FlagsExpression") );
			DSUB(); // Flags expression.
			Info.Logf( iCode, TEXT("New ClassExpression") );
			DSUB(); // Class expression.
			break;
		}
		case EX_IntConst:
		{
			Info.Logf( iCode, TEXT("IntConst %d"), *(INT*)&Script(iCode) );
			DXFER(INT);
			break;
		}
		case EX_FloatConst:
		{
			Info.Logf( iCode, TEXT("FloatConst %f"), *(FLOAT*)&Script(iCode) );
			DXFER(FLOAT);
			break;
		}
		case EX_StringConst:
		{
			Info.Logf( iCode, TEXT("StringConst \"%s\""), appFromAnsi( (ANSICHAR*)&Script(iCode) ) );
			do DXFER(BYTE) while( Script(iCode-1) );
			break;
		}
		case EX_UnicodeStringConst:
		{
			Info.Logf( iCode, TEXT("UnicodeStringConst \"%s\""), (TCHAR*)&Script(iCode) );
			do DXFER(_WORD) while( Script(iCode-1) );
			break;
		}
		case EX_ObjectConst:
		{
			Info.Logf( iCode, TEXT("ObjectConst %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UObject*);
			break;
		}
		case EX_NameConst:
		{
			Info.Logf( iCode, TEXT("NameConst %s"), **(FName*)&Script(iCode) );
			DXFER(FName);
			break;
		}
		case EX_RotationConst:
		{
			Info.Logf( iCode, TEXT("RotationConst %d %d %d"), *(INT*)&Script(iCode), *(INT*)&Script(iCode+4), *(INT*)&Script(iCode+8) );
			DXFER(INT); DXFER(INT); DXFER(INT);
			break;
		}
		case EX_RangeConst:
		{
			Info.Logf( iCode, TEXT("RangeConst %f %f"), *(FLOAT*)&Script(iCode), *(FLOAT*)&Script(iCode+4) );
			DXFER(FLOAT); DXFER(FLOAT);
			break;
		}
		case EX_VectorConst:
		{
			Info.Logf( iCode, TEXT("VectorConst %f %f %f"), *(FLOAT*)&Script(iCode), *(FLOAT*)&Script(iCode+4), *(FLOAT*)&Script(iCode+8) );
			DXFER(FLOAT); DXFER(FLOAT); DXFER(FLOAT);
			break;
		}
		case EX_ByteConst:
		{
			Info.Logf( iCode, TEXT("ByteConst %d"), Script(iCode) );
			DXFER(BYTE);
			break;
		}
		case EX_IntConstByte:
		{
			Info.Logf( iCode, TEXT("IntConstByte %d"), Script(iCode) );
			DXFER(BYTE);
			break;
		}
		case EX_MetaCast:
		{
			Info.Logf( iCode, TEXT("Metacast %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UClass*);
			DSUB();
			break;
		}
		case EX_DynamicCast:
		{
			Info.Logf( iCode, TEXT("DynamicCast %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UClass*);
			DSUB();
			break;
		}
		case EX_JumpIfNot:
		{
			Info.Logf( iCode, TEXT("JumpIfNot 0x%04X"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset.
			DSUB(); // Boolean expr.
			break;
		}
		case EX_Iterator:
		{
			Info.Logf( iCode, TEXT("Iterator") );
			DSUB(); // Iterator expr.
			Info.Logf( iCode, TEXT("IteratorOffset 0x%04X"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset.
			break;
		}
		case EX_Switch:
		{
			Info.Logf( iCode, TEXT("SwitchSize %d"), Script(iCode) );
			DXFER(BYTE); // Value size.
			DSUB(); // Switch expr.
			break;
		}
		case EX_Assert:
		{
			Info.Logf( iCode, TEXT("AssertLine %d"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Line number.
			DSUB(); // Assert expr.
			break;
		}
		case EX_LineNumber:
		{
			Info.Logf( iCode, TEXT("LineNumber %d"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Line number.
			DSUB();
			break;
		}
		case EX_Case:
		{
			_WORD W;
			Info.Logf( iCode, TEXT("CaseOffset 0x%04X"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Code offset.
			appMemcpy(&W, &Script(iCode-sizeof(_WORD)), sizeof(_WORD));
			if( W != MAXWORD )
				DSUB(); // Boolean expr.
			break;
		}
		case EX_LabelTable:
		{
			Info.Logf( iCode, TEXT("LabelTable") );
			check((iCode&3)==0);
			for( ; ; )
			{
				FLabelEntry* E = (FLabelEntry*)&Script(iCode);
				Info.Logf( iCode, TEXT("  LabelEntry %s"), *E->Name );
				DXFER(FLabelEntry);
				if( E->Name == NAME_None )
					break;
			}
			break;
		}
		case EX_GotoLabel:
		{
			Info.Logf( iCode, TEXT("GotoLabel") );
			DSUB(); // Label name expr.
			break;
		}
		case EX_Skip:
		{
			Info.Logf( iCode, TEXT("SkipSize %d"), *(_WORD*)&Script(iCode) );
			DXFER(_WORD); // Skip size.
			DSUB(); // Expression to possibly skip.
			break;
		}
		case EX_StructCmpEq:
		{
			Info.Logf( iCode, TEXT("StructCmpEq %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UStruct*); // Struct.
			Info.Logf( iCode, TEXT("StructCmpEq LeftExpression") );
			DSUB(); // Left expr.
			Info.Logf( iCode, TEXT("StructCmpEq RightExpression") );
			DSUB(); // Right expr.
			break;
		}
		case EX_StructCmpNe:
		{
			Info.Logf( iCode, TEXT("StructCmpNe %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UStruct*); // Struct.
			Info.Logf( iCode, TEXT("StructCmpNe LeftExpression") );
			DSUB(); // Left expr.
			Info.Logf( iCode, TEXT("StructCmpNe RightExpression") );
			DSUB(); // Right expr.
			break;
		}
		case EX_StructMember:
		{
			Info.Logf( iCode, TEXT("StructMember %s"), SCRIPT_OBJECT(iCode)->GetFullName() );
			DXFERPTR(UProperty*); // Property.
			DSUB(); // Inner expr.
			break;
		}
		default:
		{
			// This should never occur.
			appErrorf( TEXT("Bad expr token %02x -- check for missing .u files"), Expr );
			break;
		}
	}
	return Expr;
	#undef DXFER
	#undef DSUB
	unguardf(( TEXT("(%02X)"), Expr ));
}
#else
// A bytecode object slot holds the object's index at 64 bits (UnObjBas.h), as in the retail game.
#if SERIAL_POINTER_INDEX
#define SCRIPT_OBJECT(iCode) SerialIndexPointer( *(INT*)&Script(iCode) )
#else
#define SCRIPT_OBJECT(iCode) (*(UObject**)&Script(iCode))
#endif
#endif

// Where the skip offset of the last object context lies; of nested ones the outermost ends last.
static INT GContextSkipCode = 0;

EExprToken UStruct::SerializeExpr( INT& iCode, FArchive& Ar )
{
	EExprToken Expr=(EExprToken)0;
	guard(SerializeExpr);
	#define XFER(T) \
	{ \
		if( iCode+(INT)sizeof(T)>Script.Num() ) \
			appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode+(INT)sizeof(T), Script.Num() ); \
		Ar << *(T*)&Script(iCode); \
		iCode += sizeof(T); \
	}

#if !SERIAL_POINTER_INDEX
    #define XFERPTR(T) XFER(T)
#else
    #define XFERPTR(T) \
    { \
        T x = NULL; \
        if (iCode + (INT)sizeof(INT) > Script.Num()) \
            appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode+(INT)sizeof(INT), Script.Num() ); \
        if (!Ar.IsLoading()) \
            x = (T) SCRIPT_OBJECT(iCode); \
        Ar << x; \
        *(INT*)&Script(iCode) = SerialPointerIndex(x); \
        iCode += sizeof (INT); \
    }
#endif

	// To mantain compatability between debug and non-debug clases
	#define HANDLE_OPTIONAL_DEBUG_INFO() \
    if (iCode < Script.Num()) \
    { \
	    int RemPos = Ar.Tell(); \
	    int OldiCode = iCode;	\
	    XFER(BYTE); \
	    int NextCode = Script(iCode-1); \
	    int GVERSION = -1;	\
	    if ( NextCode == EX_DebugInfo ) \
	    {	\
		    XFER(INT); \
		    GVERSION = *(INT*)&Script(iCode-sizeof(INT));	\
	    }	\
	    iCode = OldiCode;	\
	    Ar.Seek( RemPos );	\
	    if ( GVERSION == 100 )	\
		    SerializeExpr( iCode, Ar );	\
    } \

	// Get expr token.
	XFER(BYTE);
	Expr = (EExprToken)Script(iCode-1);
	if( Expr >= EX_FirstNative )
	{
		// Native final function with id 1-127.
		while( SerializeExpr( iCode, Ar ) != EX_EndFunctionParms );
		HANDLE_OPTIONAL_DEBUG_INFO();
	}
	else if( Expr >= EX_ExtendedNative )
	{
		// Native final function with id 256-16383.
		XFER(BYTE);
		while( SerializeExpr( iCode, Ar ) != EX_EndFunctionParms );
		HANDLE_OPTIONAL_DEBUG_INFO();
	}
	else switch( Expr )
	{
		case EX_PrimitiveCast:
		{
			// A type conversion.
			XFER(BYTE); //which kind of conversion
			SerializeExpr( iCode, Ar );
			break;
		}
		case EX_Let:
		case EX_LetBool:
		case EX_LetDelegate:
		{
			SerializeExpr( iCode, Ar ); // Variable expr.
			SerializeExpr( iCode, Ar ); // Assignment expr.
			break;
		}
		case EX_Jump:
		{
			XFER(_WORD); // Code offset.
			break;
		}
		case EX_LocalVariable:
		case EX_InstanceVariable:
		case EX_DefaultVariable:
		{
			XFERPTR(UProperty*);
			break;
		}
		case EX_DebugInfo:
		{
			XFER(INT);	// Version
			XFER(INT);	// Line number
			XFER(INT);	// Character pos
			do XFER(BYTE) while( Script(iCode-1) );	// String identifier
			break;
		}
		case EX_BoolVariable:
		case EX_Nothing:
		case EX_EndFunctionParms:
		case EX_IntZero:
		case EX_IntOne:
		case EX_True:
		case EX_False:
		case EX_NoObject:
		case EX_Self:
		case EX_IteratorPop:
		case EX_Stop:
		case EX_IteratorNext:
		{
			break;
		}
		case EX_EatString:
		{
			SerializeExpr( iCode, Ar ); // String expression.
			break;
		}
		case EX_Return:
		{
			SerializeExpr( iCode, Ar ); // Return expression.
			break;
		}
		case EX_FinalFunction:
		{
			XFERPTR(UStruct*); // Stack node.
			while( SerializeExpr( iCode, Ar ) != EX_EndFunctionParms ); // Parms.
			HANDLE_OPTIONAL_DEBUG_INFO();
			break;
		}
		case EX_VirtualFunction:
		case EX_GlobalFunction:
		{
			XFER(FName); // Virtual function name.
			while( SerializeExpr( iCode, Ar ) != EX_EndFunctionParms ); // Parms.
			HANDLE_OPTIONAL_DEBUG_INFO();
			break;
		}
		case EX_DelegateFunction:
		{
			XFERPTR(UProperty*);	// Delegate property
			XFER(FName);		// Delegate function name (in case the delegate is NULL)
			break;
		}
		case EX_NativeParm:
		{
			XFERPTR(UProperty*);
			break;
		}
		case EX_ClassContext:
		case EX_Context:
		{
			SerializeExpr( iCode, Ar ); // Object expression.
			const INT SkipCode = iCode;
			XFER(_WORD); // Code offset for NULL expressions.
			XFER(BYTE); // Zero-fill size if skipped.
			SerializeExpr( iCode, Ar ); // Context expression.
			GContextSkipCode = SkipCode;
			break;
		}
		case EX_ArrayElement:
		case EX_DynArrayElement:
		{
			SerializeExpr( iCode, Ar ); // Index expression.
			SerializeExpr( iCode, Ar ); // Base expression.
			break;
		}
		case EX_DynArrayLength:
		{
			SerializeExpr( iCode, Ar ); // Base expression.
			break;
		}
		case EX_DynArrayInsert:
		case EX_DynArrayRemove:
		{
			SerializeExpr( iCode, Ar ); // Base expression
			SerializeExpr( iCode, Ar ); // Index
			SerializeExpr( iCode, Ar ); // Count
			break;
 		}
		case EX_New:
		{
			SerializeExpr( iCode, Ar ); // Parent expression.
			SerializeExpr( iCode, Ar ); // Name expression.
			SerializeExpr( iCode, Ar ); // Flags expression.
			SerializeExpr( iCode, Ar ); // Class expression.
			break;
		}
		case EX_IntConst:
		{
			XFER(INT);
			break;
		}
		case EX_FloatConst:
		{
			XFER(FLOAT);
			break;
		}
		case EX_StringConst:
		{
			do XFER(BYTE) while( Script(iCode-1) );
			break;
		}
		case EX_UnicodeStringConst:
		{
			do XFER(_WORD) while( Script(iCode-1) );
			break;
		}
		case EX_ObjectConst:
		{
			XFERPTR(UObject*);
			break;
		}
		case EX_NameConst:
		{
			XFER(FName);
			break;
		}
		case EX_RotationConst:
		{
			XFER(INT); XFER(INT); XFER(INT);
			break;
		}
		case EX_RangeConst:
		{
			XFER(FLOAT); XFER(FLOAT);
			break;
		}
		case EX_VectorConst:
		{
			XFER(FLOAT); XFER(FLOAT); XFER(FLOAT);
			break;
		}
		case EX_ByteConst:
		case EX_IntConstByte:
		{
			XFER(BYTE);
			break;
		}
		case EX_MetaCast:
		{
			XFERPTR(UClass*);
			SerializeExpr( iCode, Ar );
			break;
		}
		case EX_DynamicCast:
		{
			XFERPTR(UClass*);
			SerializeExpr( iCode, Ar );
			break;
		}
		case EX_JumpIfNot:
		{
			XFER(_WORD); // Code offset.
			SerializeExpr( iCode, Ar ); // Boolean expr.
			break;
		}
		case EX_Iterator:
		{
			const INT ExprCode = iCode;
			SerializeExpr( iCode, Ar ); // Iterator expr.
			const INT CallEnd = iCode;
			XFER(_WORD); // Code offset.
			if( Ar.IsLoading() && (Script(ExprCode)==EX_Context || Script(ExprCode)==EX_ClassContext) )
			{
				// The compiler lets a None object skip the iterator's call alone, and the end offset behind it would run
				// as code. There is nothing to iterate over, so it leaves the loop.
				_WORD Skip, EndCode;
				appMemcpy( &Skip, &Script(GContextSkipCode), sizeof(Skip) );
				appMemcpy( &EndCode, &Script(CallEnd), sizeof(EndCode) );
				const INT SkipFrom  = GContextSkipCode + sizeof(_WORD) + sizeof(BYTE);
				const INT LeaveLoop = EndCode + 1 - SkipFrom;
				if( SkipFrom+Skip==CallEnd && LeaveLoop>Skip && LeaveLoop<=MAXWORD )
				{
					Skip = LeaveLoop;
					appMemcpy( &Script(GContextSkipCode), &Skip, sizeof(Skip) );
				}
			}
			break;
		}
		case EX_Switch:
		{
			XFER(BYTE); // Value size.
			SerializeExpr( iCode, Ar ); // Switch expr.
			break;
		}
		case EX_Assert:
		{
			XFER(_WORD); // Line number.
			SerializeExpr( iCode, Ar ); // Assert expr.
			break;
		}
#if 1 //NEW: CDH... line numbers
		case EX_LineNumber:
		{
			XFER(_WORD); // Line number.
			SerializeExpr( iCode, Ar );
			break;
		}
#endif // ...CDH line numbers
		case EX_Case:
		{
			_WORD W;
//			_WORD* W=(_WORD*)&Script(iCode);
			XFER(_WORD); // Code offset.
			appMemcpy(&W, &Script(iCode-sizeof(_WORD)), sizeof(_WORD));
			if( W != MAXWORD )
				SerializeExpr( iCode, Ar ); // Boolean expr.
			break;
		}
		case EX_LabelTable:
		{
			check((iCode&3)==0);
			for( ; ; )
			{
				FLabelEntry* E = (FLabelEntry*)&Script(iCode);
				XFER(FLabelEntry);
				if( E->Name == NAME_None )
					break;
			}
			break;
		}
		case EX_GotoLabel:
		{
			SerializeExpr( iCode, Ar ); // Label name expr.
			break;
		}
		case EX_Skip:
		{
			XFER(_WORD); // Skip size.
			SerializeExpr( iCode, Ar ); // Expression to possibly skip.
			break;
		}
		case EX_StructCmpEq:
		case EX_StructCmpNe:
		{
			XFERPTR(UStruct*); // Struct.
			SerializeExpr( iCode, Ar ); // Left expr.
			SerializeExpr( iCode, Ar ); // Right expr.
			break;
		}
		case EX_StructMember:
		{
			XFERPTR(UProperty*); // Property.
			SerializeExpr( iCode, Ar ); // Inner expr.
			break;
		}
		case EX_DelegateProperty:
		{
			XFER(FName);	// Name of function we're assigning to the delegate.
			break;
		}
		default:
		{
			// This should never occur.
			appErrorf( TEXT("Bad expr token %02x -- check for missing .u files"), Expr );
			break;
		}
	}
	return Expr;
	#undef XFER
	#undef XFERPTR
	unguardf(( TEXT("(%02X)"), Expr ));
}

void UStruct::PostLoad()
{
	guard(UStruct::PostLoad);
	Super::PostLoad();
	unguard;
}

/*-----------------------------------------------------------------------------
	UFunction.
-----------------------------------------------------------------------------*/

UFunction::UFunction( UFunction* InSuperFunction )
: UStruct( InSuperFunction )
{}
void UFunction::Serialize( FArchive& Ar )
{
	guard(UFunction::Serialize);
	Super::Serialize( Ar );

	// Function info.
	if( Ar.Ver()<=63 )
		Ar << ParmsSize;//oldver
	Ar << iNative;
	if( Ar.Ver()<=63 )
		Ar << NumParms;//oldver
	Ar << OperPrecedence;
	if( Ar.Ver()<=63 )
		Ar << ReturnValueOffset;//oldver
	Ar << FunctionFlags;

	// Replication info.
	if( FunctionFlags & FUNC_Net )
		Ar << RepOffset;

	// Precomputation.
	if( Ar.IsLoading() )
	{
		NumParms          = 0;
		ParmsSize         = 0;
		ReturnValueOffset = MAXWORD;
		for( UProperty* Property=Cast<UProperty>(Children); Property && (Property->PropertyFlags & CPF_Parm); Property=Cast<UProperty>(Property->Next) )
		{
			NumParms++;
			ParmsSize = Property->Offset + Property->GetSize();
			if( Property->PropertyFlags & CPF_ReturnParm )
				ReturnValueOffset = Property->Offset;
		}
	}

	unguard;
}
void UFunction::PostLoad()
{
	guard(UFunction::PostLoad);
	Super::PostLoad();
	unguard;
}
UProperty* UFunction::GetReturnProperty()
{
	guard(UFunction::GetReturnProperty);
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(this); It && (It->PropertyFlags & CPF_Parm); ++It )
		if( It->PropertyFlags & CPF_ReturnParm )
			return *It;
	return NULL;
	unguard;
}
void UFunction::Bind()
{
	guard(UFunction::Bind);
	if( !(FunctionFlags & FUNC_Native) )
	{
		// Use UnrealScript processing function.
		check(iNative==0);
		Func = &UObject::ProcessInternal;
	}
	else if( iNative != 0 )
	{
		// Find hardcoded native.
		check(iNative<EX_Max);
		check(GNatives[iNative]!=0);
		Func = GNatives[iNative];
	}
	else
	{
		// Find dynamic native.
		TCHAR Proc[256];
		appSprintf( Proc, TEXT("int%sexec%s"), GetOwnerClass()->GetNameCPP(), GetName() );
		UPackage* ClassPackage = GetOwnerClass()->GetOuterUPackage();
		Native* Ptr = (Native*)ClassPackage->GetDllExport( Proc, 1 );
		Func = Ptr ? *Ptr : &UObject::execUndefined;
	}
	unguard;
}
void UFunction::Link( FArchive& Ar, UBOOL Props )
{
	guard(UFunction::Link);
	Super::Link( Ar, Props );
	unguard;
}
IMPLEMENT_CLASS(UFunction);

/*-----------------------------------------------------------------------------
	UConst.
-----------------------------------------------------------------------------*/

UConst::UConst( UConst* InSuperConst, const TCHAR* InValue )
:	UField( InSuperConst )
,	Value( InValue )
{}
void UConst::Serialize( FArchive& Ar )
{
	guard(UConst::Serialize);
	Super::Serialize( Ar );
	Ar << Value;
	unguard;
}
IMPLEMENT_CLASS(UConst);

/*-----------------------------------------------------------------------------
	Native placeholders.
-----------------------------------------------------------------------------*/

#if !U2_STOCK_ABI
//
// The game's packages were compiled for 32-bit pointers and declare as `int` the script variables that stand in for
// C++ data script never touches: the object header, the tables of secondary C++ bases, pointers, maps. Where a
// pointer is 8 bytes the C++ data is bigger than its stand-in, so UStruct::Link gives each one the size of its C++
// counterpart (the property itself stays a 4-byte int). PH_Member advances the layout by Size; PH_ArrayElement makes
// Size the element stride of an array<int> that C++ fills with pointers. CppType is the C++ spelling of one element
// that tools/msvcabi/retail-ptrint.py writes for INT in the generated class headers (`PTRINT KarmaData`), NULL where
// the C++ declaration is written by hand. At 32 bits every Size is the stand-in's own. Matched by name (property,
// struct, package); checked by `ucc-bin verifyclasses` and tools/dev/layout-check.py.
//
struct FNativePlaceholder
{
	const TCHAR* Package;
	const TCHAR* Struct;
	const TCHAR* Property;
	INT Size;
	INT Kind;
	const TCHAR* CppType;
	const TCHAR* SizeOf;	// a native class whose C++ size the stand-in has (a byte array), Size unused
};
static const FNativePlaceholder GNativePlaceholders[] =
{
	// vtable, Index, HashNext, StateFrame, _Linker, _LinkerIndex: everything before Outer.
	{ TEXT("Core"),   TEXT("Object"),    TEXT("ObjectInternal"), (INT)(sizeof(UObject) - sizeof(UObject*) - sizeof(DWORD) - sizeof(FName) - sizeof(UClass*)), PH_Member, NULL },
	{ TEXT("Core"),   TEXT("Subsystem"), TEXT("ExecVtbl"),       (INT)sizeof(FExec),         PH_Member, NULL },
	{ TEXT("Engine"), TEXT("Player"),    TEXT("vfOut"),          (INT)sizeof(FOutputDevice), PH_Member, NULL },
	{ TEXT("Engine"), TEXT("Player"),    TEXT("vfExec"),         (INT)sizeof(FExec),         PH_Member, NULL },
	{ TEXT("Engine"), TEXT("Console"),   TEXT("vtblOut"),        (INT)sizeof(FOutputDevice), PH_Member, NULL },
	// Pointers kept in members of the generated headers.
	{ TEXT("Engine"), TEXT("Actor"),          TEXT("CollisionTag"),    (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },
#if U2_RETAIL
	{ TEXT("Engine"), TEXT("Actor"),          TEXT("LightingTag"),     (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// appMalloc'd block
	{ TEXT("Engine"), TEXT("Actor"),          TEXT("ActorTag"),        (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// appMalloc'd block
	{ TEXT("Engine"), TEXT("KarmaParams"),    TEXT("KarmaData"),       (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// McdModelID
#endif
	{ TEXT("Engine"), TEXT("KarmaParams"),    TEXT("KAng3"),           (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// MdtConstraintID
	{ TEXT("Engine"), TEXT("KConstraint"),    TEXT("KConstraintData"), (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// MdtConstraintID
#if U2_RETAIL
	{ TEXT("Engine"), TEXT("StatLog"),        TEXT("Context"),         (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FMD5Context*
	{ TEXT("Engine"), TEXT("StatLogFile"),    TEXT("LogAr"),           (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FArchive*
#endif
	{ TEXT("Engine"), TEXT("ShadowBitmapMaterial"), TEXT("TextureInterfaces"), (INT)(2*sizeof(void*)), PH_Member, TEXT("PTRINT") },	// FAuxRenderTarget*[2]
	{ TEXT("IpDrv"),  TEXT("InternetLink"),   TEXT("PrivateResolveInfo"), (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FResolveInfo*
#if !U2_RETAIL
	// XMP's, as UT2004's headers have them.
	{ TEXT("Engine"), TEXT("KarmaParamsCollision"), TEXT("KarmaData"), (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// McdModelID
	{ TEXT("Engine"), TEXT("Actor"),          TEXT("OctreeNodes"),     (INT)sizeof(void*), PH_ArrayElement, TEXT("PTRINT") },	// TArray<FOctreeNode*>
	{ TEXT("Engine"), TEXT("FileLog"),        TEXT("LogAr"),           (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FArchive*
	{ TEXT("Engine"), TEXT("KarmaParams"),    TEXT("KTriList"),        (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// KarmaTriListData*
	{ TEXT("Engine"), TEXT("KRepulsor"),      TEXT("KContact"),        (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// MdtContactGroupID
	{ TEXT("Engine"), TEXT("SVehicleWheel"),  TEXT("KContact"),        (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// MdtContactGroupID
	{ TEXT("IpDrv"),  TEXT("MasterServerLink"),   TEXT("LinkPtr"),     (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FServerQueryLink*, FMasterServerUplinkLink*
	{ TEXT("IpDrv"),  TEXT("MasterServerClient"), TEXT("MSLinkPtr"),   (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FMasterServerClientLink*
	{ TEXT("Engine"), TEXT("ScriptedTexture"), TEXT("RenderTarget"),   (INT)sizeof(void*), PH_Member, TEXT("PTRINT") },	// FScriptedRenderTarget*
#endif
	// Pointers and maps in hand-written declarations (noexport classes and members, typedef'd structs).
	{ TEXT("Core"),   TEXT("ComponentHandle"), TEXT("buffer"),         (INT)sizeof(void*), PH_Member, NULL },	// FComponentHandle: UComponent*
	{ TEXT("Core"),   TEXT("ParticleHandle"),  TEXT("buffer"),         (INT)sizeof(void*), PH_Member, NULL },	// FParticleHandle: UParticle*
#if U2_RETAIL
	{ TEXT("Core"),   TEXT("NotifyInfo"),      TEXT("Target"),         (INT)sizeof(void*), PH_Member, NULL },	// FNotifyInfo: UObject*
	{ TEXT("Core"),   TEXT("NotifyInfo"),      TEXT("NotifyFunc"),     (INT)sizeof(void*), PH_Member, NULL },	// UFunction*
#endif
	{ TEXT("Engine"), TEXT("ActorRenderDataPtr"),               TEXT("Ptr"), (INT)sizeof(void*), PH_Member, NULL },	// FDynamicActor*
	{ TEXT("Engine"), TEXT("LightRenderDataPtr"),               TEXT("Ptr"), (INT)sizeof(void*), PH_Member, NULL },	// FDynamicLight*
	{ TEXT("Engine"), TEXT("ProjectorRenderInfoPtr"),           TEXT("Ptr"), (INT)sizeof(void*), PH_Member, NULL },	// FProjectorRenderInfo*
	{ TEXT("Engine"), TEXT("StaticMeshProjectorRenderInfoPtr"), TEXT("Ptr"), (INT)sizeof(void*), PH_Member, NULL },	// FStaticProjectorInfo*
	{ TEXT("Engine"), TEXT("Orientation"),    TEXT("MA"),              (INT)sizeof(void*), PH_Member, NULL },	// UMatSubAction* (FOrientation, Engine.h)
	{ TEXT("Fire"),   TEXT("WaterTexture"),   TEXT("SourceFields"),    (INT)sizeof(void*), PH_Member, NULL },	// BYTE* (UnFractal.h)
	{ TEXT("Fire"),   TEXT("WetTexture"),     TEXT("LocalSourceBitmap"), (INT)sizeof(void*), PH_Member, NULL },	// BYTE*
	{ TEXT("Fire"),   TEXT("IceTexture"),     TEXT("LocalSource"),     (INT)sizeof(void*), PH_Member, NULL },	// BYTE* LocalSourceBitmap
#if U2_RETAIL
	// Room for a copy of an actor (RenderIterator.uc: byte Padding[sizeof(Actor)], 32-bit), FActorBuffer.
	{ TEXT("Engine"), TEXT("ActorBuffer"),    TEXT("Padding"),         0, PH_Member, NULL, TEXT("Engine.Actor") },
	{ TEXT("Engine"), TEXT("Engine"),         TEXT("Stats"),           (INT)sizeof(void*), PH_Member, NULL },	// FStats*
#endif
	{ TEXT("Engine"), TEXT("Texture"),        TEXT("RenderInterface"), (INT)sizeof(void*), PH_Member, NULL },	// FStaticTexture*
	{ TEXT("Engine"), TEXT("Cubemap"),        TEXT("CubemapRenderInterface"), (INT)sizeof(void*), PH_Member, NULL },	// FStaticCubemap*
#if !U2_RETAIL
	{ TEXT("Engine"), TEXT("Canvas"),         TEXT("pCanvasUtil"),     (INT)sizeof(void*), PH_Member, NULL },	// FCanvasUtil*
	{ TEXT("Engine"), TEXT("HardwareShader"), TEXT("PixelShader"),     (INT)(4*sizeof(void*)), PH_Member, NULL },	// FPixelShader*[MAX_PASSES]
	{ TEXT("Engine"), TEXT("HardwareShader"), TEXT("VertexShader"),    (INT)(4*sizeof(void*)), PH_Member, NULL },	// FVertexShader*[MAX_PASSES]
	{ TEXT("Engine"), TEXT("MotionBlur"),     TEXT("RenderTargets"),   (INT)(2*sizeof(void*)), PH_Member, NULL },	// FAuxRenderTarget*[2]
	{ TEXT("Engine"), TEXT("Movie"),          TEXT("FMovie"),          (INT)sizeof(void*), PH_Member, NULL },	// FMovie*
#endif
	{ TEXT("UWeb"),   TEXT("WebResponse"),    TEXT("ReplacementMap"),  (INT)sizeof(TMap<FString,FString>),      PH_Member, NULL },
	{ TEXT("UWeb"),   TEXT("WebRequest"),     TEXT("VariableMap"),     (INT)sizeof(TMultiMap<FString,FString>), PH_Member, NULL },
	{ TEXT("ParticleSystems"), TEXT("ParticleTemplate"), TEXT("ParticleClass"), (INT)sizeof(void*), PH_Member, NULL },	// particleClass*
#if U2_RETAIL
	{ TEXT("U2Dialog"), TEXT("DialogNode"), TEXT("Condition"),                   (INT)sizeof(void*), PH_Member, NULL },	// DialogCondition*
#endif
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("InputActionListenerTable"),  (INT)sizeof(void*), PH_Member, NULL },	// TMap<...>*
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("MessageAreas"),        (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<UTextArea*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("Incinerator"),         (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<UComponent*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("TickListeners"),       (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<UComponent*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("HelperTickListeners"), (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<UUIHelper*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("ActionTickListeners"), (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<ActionEvent*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("KeyListeners"),        (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<ActionEvent*>
	{ TEXT("UI"),     TEXT("UIConsole"),      TEXT("KeyEventListeners"),   (INT)sizeof(void*), PH_ArrayElement, NULL },	// TArray<ActionEvent*>
};
static const FNativePlaceholder* FindNativePlaceholder( UStruct* Owner, UProperty* Property )
{
	UIntProperty* Int = Cast<UIntProperty>( Property );
	UByteProperty* Byte = Int ? NULL : Cast<UByteProperty>( Property );
	UArrayProperty* Array = Int || Byte ? NULL : Cast<UArrayProperty>( Property );
	if( !Int && !Byte && !(Array && Cast<UIntProperty>(Array->Inner)) )
		return NULL;
	// Script structs are outered to their class; the package is the outermost object.
	UObject* Package = Owner;
	while( Package->GetOuter() )
		Package = Package->GetOuter();
	for( INT i=0; i<ARRAY_COUNT(GNativePlaceholders); i++ )
	{
		const FNativePlaceholder& P = GNativePlaceholders[i];
		if
		(	(P.Kind==PH_ArrayElement ? Array!=NULL : P.SizeOf ? Byte!=NULL : Int!=NULL)
		&&	appStricmp( Property->GetName(), P.Property )==0
		&&	appStricmp( Owner->GetName(), P.Struct )==0
		&&	appStricmp( Package->GetName(), P.Package )==0 )
			return &P;
	}
	return NULL;
}
static INT NativePlaceholderSize( const FNativePlaceholder& P )
{
	if( !P.SizeOf )
		return P.Size;
	UClass* Class = FindObject<UClass>( NULL, P.SizeOf );
	INT Size = Class ? GetNativeStructSize( Class ) : 0;
	if( !Size )
		appErrorf( TEXT("Native placeholder %s.%s.%s: no native class %s"), P.Package, P.Struct, P.Property, P.SizeOf );
	return Size;
}
// The stand-ins in script structs (not classes) that are wider than their property: CopyNativePlaceholders copies them.
struct FWideStructPlaceholder
{
	UStruct* Struct;
	UProperty* Property;
	INT Size;
};
enum { MAX_WIDE_STRUCT_PLACEHOLDERS = 64 };
static FWideStructPlaceholder GWideStructPlaceholders[MAX_WIDE_STRUCT_PLACEHOLDERS];
INT GWideStructPlaceholderCount = 0;
static void RecordWideStructPlaceholder( UStruct* Owner, UProperty* Property, INT Size )
{
	if( Owner->GetClass()!=UStruct::StaticClass() || Size<=Property->GetSize() )
		return;
	for( INT i=0; i<GWideStructPlaceholderCount; i++ )
		if( GWideStructPlaceholders[i].Property==Property )
		{
			GWideStructPlaceholders[i].Size = Size;
			return;
		}
	if( GWideStructPlaceholderCount>=MAX_WIDE_STRUCT_PLACEHOLDERS )
		appErrorf( TEXT("More than %i wide native placeholders in script structs"), (INT)MAX_WIDE_STRUCT_PLACEHOLDERS );
	FWideStructPlaceholder& W = GWideStructPlaceholders[GWideStructPlaceholderCount++];
	W.Struct = Owner;
	W.Property = Property;
	W.Size = Size;
}
void CopyNativePlaceholders( UStruct* Struct, void* Dest, void* Src )
{
	for( INT i=0; i<GWideStructPlaceholderCount; i++ )
	{
		const FWideStructPlaceholder& W = GWideStructPlaceholders[i];
		for( UStruct* S=Struct; S; S=S->GetSuperStruct() )
			if( S==W.Struct )
			{
				appMemcpy( (BYTE*)Dest + W.Property->Offset, (BYTE*)Src + W.Property->Offset, W.Size );
				break;
			}
	}
}
INT LinkedPropertySize( UStruct* Owner, UProperty* Property )
{
	const FNativePlaceholder* P = Owner->GetOuter() ? FindNativePlaceholder( Owner, Property ) : NULL;
	if( !P )
		return Property->GetSize();
	if( P->Kind==PH_ArrayElement )
	{
		((UArrayProperty*)Property)->Inner->ElementSize = P->Size;
		return Property->GetSize();
	}
	INT Size = NativePlaceholderSize( *P );
	RecordWideStructPlaceholder( Owner, Property, Size );
	return Size;
}
UBOOL IsNativePlaceholder( UProperty* Property )
{
	UStruct* Owner = Cast<UStruct>( Property->GetOuter() );
	return Owner && Owner->GetOuter() && FindNativePlaceholder( Owner, Property )!=NULL;
}
INT GetNativePlaceholderCount()
{
	return ARRAY_COUNT(GNativePlaceholders);
}
void GetNativePlaceholder( INT i, const TCHAR*& Package, const TCHAR*& Struct, const TCHAR*& Property, INT& Size, INT& Kind, const TCHAR*& CppType )
{
	const FNativePlaceholder& P = GNativePlaceholders[i];
	Package = P.Package; Struct = P.Struct; Property = P.Property; Size = NativePlaceholderSize( P ); Kind = P.Kind; CppType = P.CppType;
}

// The C++ size of each native class, as its static constructor was given it (a loaded class's PropertiesSize no
// longer holds it when UStruct::Link compares). Plain storage: static constructors run before any other.
enum { MAX_NATIVE_STRUCTS = 4096 };
static UStruct* GNativeStructs[MAX_NATIVE_STRUCTS];
static INT GNativeStructSizes[MAX_NATIVE_STRUCTS];
static INT GNativeStructCount;
void RegisterNativeStructSize( UStruct* Struct, INT Size )
{
	if( GNativeStructCount<MAX_NATIVE_STRUCTS )
	{
		GNativeStructs[GNativeStructCount] = Struct;
		GNativeStructSizes[GNativeStructCount] = Size;
		GNativeStructCount++;
	}
}
INT GetNativeStructSize( UStruct* Struct )
{
	if( !(Struct->GetFlags() & RF_Native) || Struct->GetClass()!=UClass::StaticClass() )
		return 0;
	for( INT i=GNativeStructCount-1; i>=0; i-- )
		if( GNativeStructs[i]==Struct )
			return GNativeStructSizes[i];
	return 0;
}

// A native class whose script layout is not its C++ layout is read through two layouts: every member after the first
// difference is silent corruption, and its objects are allocated at the script size. At 64 bits that stops the
// program, but while `ucc-bin verifyclasses` lists every mismatch.
UBOOL GLayoutWarnOnly = 0;
INT GLayoutMismatches = 0;
void NativeLayoutMismatch( UStruct* Struct, INT ScriptSize, INT NativeSize )
{
	GLayoutMismatches++;
	debugf( NAME_Warning, TEXT("Native class layout: %s is %i bytes in script, %i in C++"), Struct->GetFullName(), ScriptSize, NativeSize );
	if( GIsNetObjectLoad )
	{
		// The other machine only named the class: an object of it is as large as both layouts need.
		Struct->PropertiesSize = Max( ScriptSize, NativeSize );
		return;
	}
#if PLATFORM_64BITS
	if( !GLayoutWarnOnly )
		appErrorf( TEXT("Native class %s is %i bytes in script, %i in C++ (ucc-bin verifyclasses lists every such class)"), Struct->GetPathName(), ScriptSize, NativeSize );
#endif
}
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

