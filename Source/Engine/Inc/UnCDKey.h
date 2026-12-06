/*=============================================================================
	UnCDKey.h: CD Key validation
	Copyright 1997-2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Jack Porter
=============================================================================*/

/*-----------------------------------------------------------------------------
	Global CD Key functions
-----------------------------------------------------------------------------*/

FString ENGINE_API GetCDKeyHash();
FString ENGINE_API GetCDKeyResponse( const TCHAR* Challenge );
#if !U2_RETAIL
UBOOL ENGINE_API ValidateCDKey();
FString ENGINE_API EncryptWithCDKeyHash( const TCHAR* String, const TCHAR* HashAppend );
FString ENGINE_API DecryptWithCDKeyHash( const TCHAR* String, const TCHAR* HashAppend, const TCHAR* CDKey );
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

