/*=============================================================================
	UnCDKey.cpp: CD Key validation
	Copyright 1997-2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Jack Porter
=============================================================================*/

// (Windows first, for the registry that holds the CD key: Core gives HANDLE and HINSTANCE stand-ins when windows.h
// has not been read.)
#ifdef _WIN32
#pragma pack(push,8)
#include <windows.h>
#pragma pack(pop)
#undef DrawText
#endif
#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Internal MD5 Stuff
-----------------------------------------------------------------------------*/

// The characters a CD key is written in: the digits of base 30.
#define CDKEY_ALPHABET TEXT("ABCDEFGHJLKMNPQRTUVWXYZ2346789")

// (CE Engine.dll 0x103ef590)
static FString GetDigestString( BYTE* Digest )
{
	FString MD5;
	for( INT i=0; i<16; i++ )
		MD5 += FString::Printf(TEXT("%02x"), Digest[i]);
	return MD5;
}

// (CE Engine.dll 0x103ef680)
static FString MD5HashAnsiString( const TCHAR* String )
{
	const ANSICHAR* AnsiChallenge = appToAnsi( String );
	BYTE Digest[16];
	FMD5Context Context;
	appMD5Init( &Context );
	appMD5Update( &Context, (unsigned char*)AnsiChallenge, appStrlen( String ) );
	appMD5Final( Digest, &Context );
	return GetDigestString( Digest );
}

// (CE Engine.dll 0x103eee20) CD key characters as the digits of base 30 that appStrtoq reads (0-9, a-t).
static FString CDKeyToDigits( const TCHAR* Key )
{
	FString Result;
	for( ; *Key; Key++ )
	{
		INT Digit = appStrchr( CDKEY_ALPHABET, *Key ) - CDKEY_ALPHABET;
		Result = Result + FString::Printf( TEXT("%c"), Digit<10 ? '0'+Digit : 'a'+Digit-10 );
	}
	return Result;
}

// (CE Engine.dll 0x103eec50) Digits of base 30 (0-9, then a-z or A-Z) as CD key characters.
static FString DigitsToCDKey( const TCHAR* Digits )
{
	FString Result;
	for( ; *Digits; Digits++ )
	{
		TCHAR C = *Digits, Ch;
		if( C>='0' && C<='9' )
			Ch = CDKEY_ALPHABET[C-'0'];
		else if( C>='A' && C<='Z' )
			Ch = CDKEY_ALPHABET[C-'A'+10];
		else if( C>='a' && C<='z' )
			Ch = CDKEY_ALPHABET[C-'a'+10];
		else
			Ch = 0;
		Result = Result + FString::Printf( TEXT("%c"), Ch );
	}
	return Result;
}

// (CE Engine.dll 0x103eef90) Whether a CD key (XXXXX-XXXXX-XXXXX-XXXXX) checks out: its first fourteen characters
// (in a shuffled order) give, through MD5, the last six.
static UBOOL CheckCDKey( const TCHAR* CDKey )
{
	FString Key = CDKey;
	FString Shuffled = Key.Mid(12,5) + Key.Mid(6,5) + Key.Mid(0,5) + Key.Mid(18,5);

	QWORD Value = appStrtoq( *CDKeyToDigits( *Shuffled.Left(14) ), NULL, appStrlen(CDKEY_ALPHABET) );

	// The value in decimal, signed (as the C runtime's _i64tow writes it), salted.
	FString Salted;
	if( (SQWORD)Value < 0 )
	{
		Salted = TEXT("-");
		Salted += appQtoa( (QWORD)0 - Value, 10 );
	}
	else
		Salted = appQtoa( Value, 10 );
	Salted += TEXT("appDebugfNoInit");

	const ANSICHAR* AnsiSalted = appToAnsi( *Salted );
	FMD5Context Context;
	BYTE Digest[16];
	appMD5Init( &Context );
	appMD5Update( &Context, (unsigned char*)AnsiSalted, Salted.Len() );
	appMD5Final( Digest, &Context );

	QWORD DigestValue;
	appMemcpy( &DigestValue, Digest, sizeof(DigestValue) );
	FString Check = DigitsToCDKey( appQtoa( DigestValue, appStrlen(CDKEY_ALPHABET) ) );
	Check = Check.Left(6);
	while( Check.Len() < 6 )
		Check = FString::Printf( TEXT("%c%s"), 'A', *Check );
	return Check == Shuffled.Mid(14);
}

#ifdef _WIN32
// (CE Engine.dll 0x103ef470) RegQueryValueEx of the TCHAR build, on Windows versions without Unicode too.
static LONG CDKeyRegQueryValueEx( HKEY hKey, LPCTSTR lpValueName, LPDWORD lpReserved, LPDWORD lpType, LPBYTE lpData, LPDWORD lpcbData )
{
#if UNICODE
	if( !GUnicodeOS )
	{
		ANSICHAR* ACh = (ANSICHAR*)appAlloca(*lpcbData);
		LONG Result = RegQueryValueExA( hKey, TCHAR_TO_ANSI(lpValueName), lpReserved, lpType, (BYTE*)ACh, lpcbData );
		if( Result==ERROR_SUCCESS )
			MultiByteToWideChar( CP_ACP, 0, ACh, -1, (TCHAR*)lpData, *lpcbData );
		return Result;
	}
	else
#endif
	{
		return RegQueryValueEx( hKey, lpValueName, lpReserved, lpType, lpData, lpcbData );
	}
}
#endif

// (CE Engine.dll 0x103efa20) The CD key, read once from the registry (the installed product's CDKey value) and
// written as XXXXX-XXXXX-XXXXX-XXXXX. Without a registry (natively) it stays empty.
static FString GetCDKey()
{
	static FString CDKey;
	if( CDKey != TEXT("") )
		return CDKey;

	FString Product;
	TCHAR ProductName[256];
	if( GConfig->GetString( TEXT("Engine.Engine"), TEXT("Product"), ProductName, ARRAY_COUNT(ProductName) ) )
		Product = ProductName;

#ifdef _WIN32
	HKEY hKey = NULL;
	UBOOL Opened = TCHAR_CALL_OS
	(
		RegOpenKeyW( HKEY_LOCAL_MACHINE, *FString::Printf(TEXT("Software\\Unreal Technology\\Installed Apps\\%s"), *Product), &hKey ),
		RegOpenKeyA( HKEY_LOCAL_MACHINE, TCHAR_TO_ANSI(*FString::Printf(TEXT("Software\\Unreal Technology\\Installed Apps\\%s"), *Product)), &hKey )
	)==ERROR_SUCCESS;
	if( Opened )
	{
		TCHAR Key[4096];
		appMemzero( Key, sizeof(Key) );
		DWORD Type = REG_SZ;
		DWORD Size = sizeof(Key);
		if( CDKeyRegQueryValueEx( hKey, TEXT("CDKey"), NULL, &Type, (BYTE*)Key, &Size )==ERROR_SUCCESS && Type==REG_SZ )
		{
			if( appStrlen(Key) > 22 )
			{
				Key[5] = '-';
				Key[11] = '-';
				Key[17] = '-';
			}
			CDKey = Key;
			CDKey = CDKey.Left(23).Caps();
		}
	}
#endif

	CDKey = CDKey.Caps();
	if( CDKey.InStr(TEXT("-")) == -1 )
	{
		FString Dashed = CDKey.Left(5);
		Dashed += TEXT("-");
		Dashed += CDKey.Mid(5,5);
		Dashed += TEXT("-");
		Dashed += CDKey.Mid(10,5);
		Dashed += TEXT("-");
		Dashed += CDKey.Mid(15,5);
		CDKey = Dashed;
	}
	return CDKey;
}

/*-----------------------------------------------------------------------------
	Global CD Key functions
-----------------------------------------------------------------------------*/

// (CE Engine.dll 0x103f00a0)
UBOOL ValidateCDKey()
{
	return CheckCDKey( *GetCDKey() );
}

// (CE Engine.dll 0x103f0130)
FString GetCDKeyHash()
{
	return MD5HashAnsiString( *GetCDKey() );
}

// (CE Engine.dll 0x103f01d0)
FString GetCDKeyResponse( const TCHAR* Challenge )
{
	return MD5HashAnsiString( *(GetCDKey() + Challenge) );
}

// (CE Engine.dll 0x103f02a0) Each character of String xor a character of the MD5 of the CD key and HashAppend, in hex.
FString EncryptWithCDKeyHash( const TCHAR* String, const TCHAR* HashAppend )
{
	FString Result;
	FString Hash = MD5HashAnsiString( *FString::Printf( TEXT("%s%s"), *GetCDKey(), HashAppend ) );
	for( INT i=0; *String; String++, i++ )
		Result = Result + FString::Printf( TEXT("%02x"), (*Hash)[i%16] ^ *String );
	return Result;
}

// (CE Engine.dll 0x103ef750) EncryptWithCDKeyHash undone: the hash is that of CDKey and HashAppend, or without a
// CDKey HashAppend itself.
FString DecryptWithCDKeyHash( const TCHAR* String, const TCHAR* HashAppend, const TCHAR* CDKey )
{
	FString Result;
	FString Hash;
	if( !CDKey )
		Hash = HashAppend;
	else
		Hash = MD5HashAnsiString( *FString::Printf( TEXT("%s%s"), CDKey, HashAppend ) );
	for( INT i=0; String[0] && String[1]; String+=2, i+=2 )
	{
		INT Digits[2];
		for( INT j=0; j<2; j++ )
		{
			TCHAR C = String[j];
			Digits[j] = (C>='0' && C<='9') ? C-'0' : (C>='a' && C<='f') ? C-'a'+10 : (C>='A' && C<='F') ? C-'A'+10 : 0;
		}
		Result = Result + FString::Printf( TEXT("%c"), (*Hash)[(i/2)%16] ^ (Digits[0]*16 + Digits[1]) );
	}
	return Result;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
