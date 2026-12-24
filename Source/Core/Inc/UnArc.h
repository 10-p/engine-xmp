/*=============================================================================
	UnArc.h: Unreal archive class.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

/*-----------------------------------------------------------------------------
	Archive.
-----------------------------------------------------------------------------*/

//
// Archive class. Used for loading, saving, and garbage collecting
// in a byte order neutral way.
//
class CORE_API FArchive
{
public:
	// FArchive interface.
	virtual ~FArchive()
	{}
	virtual void Serialize( void* V, INT Length )
	{}
	virtual void SerializeBits( void* V, INT LengthBits )
	{
		Serialize( V, (LengthBits+7)/8 );
		if( IsLoading() )
			((BYTE*)V)[LengthBits/8] &= ((1<<(LengthBits&7))-1);
	}
	virtual void SerializeInt( DWORD& Value, DWORD Max )
	{
		ByteOrderSerialize( &Value, sizeof(Value) );
	}
	virtual void Preload( UObject* Object )
	{}
	virtual void CountBytes( SIZE_T InNum, SIZE_T InMax )
	{}
	virtual FArchive& operator<<( class FName& N )
	{
		return *this;
	}
	virtual FArchive& operator<<( class UObject*& Res )
	{
		return *this;
	}
	virtual INT MapName( FName* Name )
	{
		return 0;
	}
	virtual INT MapObject( UObject* Object )
	{
		return 0;
	}
	virtual INT Tell()
	{
		return INDEX_NONE;
	}
	virtual INT TotalSize()
	{
		return INDEX_NONE;
	}
	virtual UBOOL AtEnd()
	{
		INT Pos = Tell();
		return Pos!=INDEX_NONE && Pos>=TotalSize();
	}
	virtual UBOOL AtStopper()
	{
		INT Pos = Tell();
		return Pos!=INDEX_NONE && Stopper!=INDEX_NONE && Pos>=Stopper;
	}
	virtual void SetStopper( INT InStopper=INDEX_NONE )
	{
		Stopper = InStopper;
	}
	virtual void Seek( INT InPos )
	{}
	virtual void AttachLazyLoader( FLazyLoader* LazyLoader )
	{}
	virtual void DetachLazyLoader( FLazyLoader* LazyLoader )
	{}
	virtual void Precache( INT HintCount )
	{}
	virtual void Flush()
	{}
	virtual UBOOL Close()
	{
		return !ArIsError;
	}
	virtual UBOOL GetError()
	{
		return ArIsError;
	}

	// Hardcoded datatype routines that may not be overridden.
	FArchive& ByteOrderSerialize( void* V, INT Length )
	{
#if __INTEL_BYTE_ORDER__
		Serialize( V, Length );
#else
		if( ArIsPersistent )
		{
			// Transferring between memory and file, so flip the byte order.
			for( INT i=Length-1; i>=0; i-- )
				Serialize( (BYTE*)V + i, 1 );
		}
		else
		{
			// Transferring around within memory, so keep the byte order.
			Serialize( V, Length );
		}
#endif
		return *this;
	}

#if U2_RETAIL
	void ThisContainsCode()	{}
#else
	void SetInError()		{ArIsCriticalError = ArIsError = 1;}	// The data is bad: a server drops the client that sent it.
	// Whether Count items, a byte or more each, can come from this archive: its network limit, or the size of its file.
	UBOOL CheckCount( INT Count )
	{
		const INT Limit = ArMaxSerializeSize ? ArMaxSerializeSize : ArIsPersistent ? TotalSize() : INDEX_NONE;
		if( Count>=0 && (Limit==INDEX_NONE || Count<=Limit) )
			return 1;
		SetInError();
		return 0;
	}

	void ThisContainsCode()	{ArContainsCode=true;}	// Sets that this package contains code
#endif
	// Constructor.
#if U2_RETAIL
	// The retail game's FArchive, as its Core.dll constructs it: package version 110, net version 600, licensee
	// version 20 with licensee flags 0x31 (a package's licensee word is version<<8 | flags), no critical error
	// flag, no code flag and no size limit.
	FArchive()
	:	ArVer			(110)
	,	ArNetVer		(600)
	,	ArLicenseeVer	(20)
	,	ArLicenseeFlags	(0x31)
	,	ArIsLoading		(0)
	,	ArIsSaving		(0)
	,	ArIsTrans		(0)
	,	ArIsPersistent	(0)
	,	ArForEdit		(1)
	,	ArForClient		(1)
	,	ArForServer		(1)
	,	ArIsError		(0)
	,	Stopper			(INDEX_NONE)
	{}
#else
	FArchive()
	:	ArVer			(PACKAGE_FILE_VERSION)
	,	ArNetVer		(ENGINE_NEGOTIATION_VERSION)
	,	ArLicenseeVer	(PACKAGE_FILE_VERSION_LICENSEE)
	,	ArIsLoading		(0)
	,	ArIsSaving		(0)
	,	ArIsTrans		(0)
	,	ArIsPersistent	(0)
	,	ArIsError		(0)
	,	ArIsCriticalError(0)
	,	ArForEdit		(1)
	,	ArForClient		(1)
	,	ArForServer		(1)
	,	ArContainsCode	(0)
	,	Stopper			(INDEX_NONE)
	,	ArMaxSerializeSize(0)
	{}
#endif

	// Status accessors.
	INT Ver()				{return ArVer;}
	INT NetVer()			{return ArNetVer&0x7fffffff;}
	INT LicenseeVer()		{return ArLicenseeVer;}
	UBOOL IsLoading()		{return ArIsLoading;}
	UBOOL IsSaving()		{return ArIsSaving;}
	UBOOL IsTrans()			{return ArIsTrans;}
	UBOOL IsNet()			{return (ArNetVer&0x80000000)!=0;}
	UBOOL IsPersistent()    {return ArIsPersistent;}
	UBOOL IsError()         {return ArIsError;}
#if U2_RETAIL
	UBOOL IsCriticalError() {return 0;}
#else
	UBOOL IsCriticalError() {return ArIsCriticalError;}
#endif
	UBOOL ForEdit()			{return ArForEdit;}
	UBOOL ForClient()		{return ArForClient;}
	UBOOL ForServer()		{return ArForServer;}
#if U2_RETAIL
	UBOOL ContainsCode()	{return 0;}
	INT LicenseeFlags()		{return ArLicenseeFlags;}
#else
	UBOOL ContainsCode()	{return ArContainsCode;}
#endif

	// Friend archivers.
	friend FArchive& operator<<( FArchive& Ar, ANSICHAR& C )
	{
		Ar.Serialize( &C, 1 );
		return Ar;
	}
#if defined(UNICODE) && !defined(__clang__)	// UNICHAR is _WORD: Visual C++ 7 takes the second definition below, clang takes neither
	friend FArchive& operator<<( FArchive& Ar, UNICHAR& C )
	{
		Ar.Serialize( &C, sizeof(C) );
		return Ar;
	}
#endif
	friend FArchive& operator<<( FArchive& Ar, BYTE& B )
	{
		Ar.Serialize( &B, 1 );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, SBYTE& B )
	{
		Ar.Serialize( &B, 1 );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, _WORD& W )
	{
		Ar.ByteOrderSerialize( &W, sizeof(W) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, SWORD& S )
	{
		Ar.ByteOrderSerialize( &S, sizeof(S) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, DWORD& D )
	{
		Ar.ByteOrderSerialize( &D, sizeof(D) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, INT& I )
	{
		Ar.ByteOrderSerialize( &I, sizeof(I) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, FLOAT& F )
	{
		Ar.ByteOrderSerialize( &F, sizeof(F) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, DOUBLE& F )
	{
		Ar.ByteOrderSerialize( &F, sizeof(F) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive &Ar, QWORD& Q )
	{
		Ar.ByteOrderSerialize( &Q, sizeof(Q) );
		return Ar;
	}
	friend FArchive& operator<<( FArchive& Ar, SQWORD& S )
	{
		Ar.ByteOrderSerialize( &S, sizeof(S) );
		return Ar;
	}
	CORE_API friend FArchive& operator<<( FArchive& Ar, FString& A );

protected:
	// Status variables.
	INT ArVer;
	INT ArNetVer;
	INT ArLicenseeVer;
#if U2_RETAIL
	INT ArLicenseeFlags;
#endif
	UBOOL ArIsLoading;
	UBOOL ArIsSaving;
	UBOOL ArIsTrans;
	UBOOL ArIsPersistent;
	UBOOL ArForEdit;
	UBOOL ArForClient;
	UBOOL ArForServer;
	UBOOL ArIsError;
#if !U2_RETAIL
	UBOOL ArIsCriticalError;
	UBOOL ArContainsCode;			// Quickly tell if an archive contains script code
	INT ArMaxSerializeSize;
#endif

	// Prevent archive passing a set stopper position
	INT Stopper;
};

/*-----------------------------------------------------------------------------
	FArchive macros.
-----------------------------------------------------------------------------*/

//
// Class for serializing objects in a compactly, mapping small values
// to fewer bytes.
//
class CORE_API FCompactIndex
{
public:
	INT Value;
	CORE_API friend FArchive& operator<<( FArchive& Ar, FCompactIndex& I );
};

//
// Archive constructor.
//
template <class T> T Arctor( FArchive& Ar )
{
	T Tmp;
	Ar << Tmp;
	return Tmp;
}

// Macro to serialize an integer as a compact index.
#define AR_INDEX(intref) \
	(*(FCompactIndex*)&(intref))

// A pointer archived as a 32-bit word that only says whether an object follows (the stock code archives
// *(DWORD*)&Pointer). Natively the word is the pointer's low 32 bits, 1 where those are 0, and a loaded word becomes
// the pointer's whole value, which the caller only tests and replaces.
#if U2_STOCK_ABI
#define AR_POINTER_WORD(Ar,Pointer) ((Ar) << *(DWORD*)&(Pointer))
#else
template< class T > inline FArchive& ArPointerWord( FArchive& Ar, T*& Pointer )
{
	DWORD Word = !Pointer ? 0 : (DWORD)(PTRINT)Pointer ? (DWORD)(PTRINT)Pointer : 1;
	Ar << Word;
	if( Ar.IsLoading() )
		Pointer = (T*)(PTRINT)Word;
	return Ar;
}
#define AR_POINTER_WORD(Ar,Pointer) ArPointerWord( Ar, Pointer )
#endif

/*----------------------------------------------------------------------------
	The End.
----------------------------------------------------------------------------*/

