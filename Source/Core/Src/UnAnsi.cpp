/*=============================================================================
	UnFile.cpp: ANSI C core.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

// Core includes.
#include "CorePrivate.h"

// To help ANSI out.
#undef clock
#undef unclock

// ANSI C++ includes.
#include <math.h>
#include <float.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <malloc.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <io.h>
#endif

/*-----------------------------------------------------------------------------
	Time.
-----------------------------------------------------------------------------*/

//
// String timestamp.
// !! Note to self: Move to UnVcWin32.cpp
// !! Make Linux version.
//
#if _MSC_VER
CORE_API const TCHAR* appTimestamp()
{
	guard(appTimestamp);
	static TCHAR Result[1024];
	*Result = 0;
#if UNICODE
	if( GUnicodeOS )
	{
		_wstrdate( Result );
		appStrcat( Result, TEXT(" ") );
		_wstrtime( Result + appStrlen(Result) );
	}
	else
#endif
	{
		ANSICHAR Temp[1024]="";
		_strdate( Temp );
		appStrcpy( Result, appFromAnsi(Temp) );
		appStrcat( Result, TEXT(" ") );
		_strtime( Temp );
		appStrcat( Result, appFromAnsi(Temp) );
	}
	return Result;
	unguard;
}
#endif

//
// Get a GMT Ref
//
CORE_API FString appGetGMTRef()
{
	guard(appGetGMTRef);
	struct tm *newtime;
	TCHAR* GMTRef = appStaticString1024();
	time_t ltime, gtime;
	FLOAT diff;
	time( &ltime );
	newtime = gmtime( &ltime );
	gtime = mktime(newtime);
	diff = (ltime - gtime) / 3600;
	appSprintf( GMTRef, (diff>0)?TEXT("+%1.1f"):TEXT("%1.1f"), diff );
	return GMTRef;
	unguard;
}

/*-----------------------------------------------------------------------------
	Math functions.
-----------------------------------------------------------------------------*/

CORE_API DOUBLE appExp( DOUBLE Value )
{
	return exp(Value);
}
CORE_API DOUBLE appLoge( DOUBLE Value )
{
	return log(Value);
}
CORE_API DOUBLE appFmod( DOUBLE Y, DOUBLE X )
{
	return fmod(Y,X);
}
CORE_API DOUBLE appSin( DOUBLE Value )
{
	return sin(Value);
}
CORE_API DOUBLE appAsin( DOUBLE Value )
{
	return asin(Value);
}
CORE_API DOUBLE appCos( DOUBLE Value )
{
	return cos(Value);
}
CORE_API DOUBLE appAcos( DOUBLE Value )
{
	return acos(Value);
}
CORE_API DOUBLE appTan( DOUBLE Value )
{
	return tan(Value);
}
CORE_API DOUBLE appAtan( DOUBLE Value )
{
	return atan(Value);
}
CORE_API DOUBLE appAtan2( DOUBLE Y, DOUBLE X )
{
	return atan2(Y,X);
}
CORE_API DOUBLE appSqrt( DOUBLE Value )
{
	return sqrt(Value);
}
CORE_API DOUBLE appPow( DOUBLE A, DOUBLE B )
{
	return pow(A,B);
}
CORE_API UBOOL appIsNan( DOUBLE A )
{
#if _MSC_VER
	return _isnan(A)==1;
#else
	return isnan(A)==1;
#endif
}
// The largest number appRand gives: the Microsoft C runtime's RAND_MAX on every target (the C libraries of the
// native and web builds have another RAND_MAX and generator).
#define APP_RAND_MAX 0x7fff
#if _MSC_VER
#if !U2_RETAIL
// -TESTRANDTRACE=<file> (UnLaunchTest.h): one line per random number, the module and offset of the code that drew
// it (the stock-layout build's .map files name it), and the scripts' notes (tools/test/randtrace.py compares two).
static FILE* GRandTraceFile = NULL;
CORE_API void appRandTrace( const ANSICHAR* Filename )
{
	GRandTraceFile = fopen( Filename, "w" );
}
CORE_API void appRandTraceNote( const ANSICHAR* Note )
{
	if( GRandTraceFile )
		fprintf( GRandTraceFile, "# %s\n", Note );
}
CORE_API void appRandTraceLine( FILE* File, void* Address );	// (UnVcWin32.cpp)
#define MSVC_RAND_TRACE() if( GRandTraceFile ) appRandTraceLine( GRandTraceFile, __builtin_return_address(0) )
#else
#define MSVC_RAND_TRACE()
#endif
CORE_API INT appRand()
{
	MSVC_RAND_TRACE();
	return rand();
}
CORE_API void appRandInit(INT Seed)
{
	srand( Seed );
}
CORE_API FLOAT appFrand()
{
#if U2_RETAIL
	// (Stock 0x10117070: times the float 1/RAND_MAX, not divided by RAND_MAX: at the game's 53-bit x87 the two
	// differ in the last bits, and a value on a rounding or comparison edge goes another way.)
	return (FLOAT)rand() * (1.f/RAND_MAX);
#else
	MSVC_RAND_TRACE();
	return rand() / (FLOAT)RAND_MAX;
#endif
}
#else
// The Microsoft C runtime's rand(), the generator the game shipped with: 15-bit values from a linear
// congruential sequence. Every target has it, so a seed gives the same game everywhere (glibc's rand() is another
// generator with 31-bit values).
static DWORD GRandSeed = 1;

// -TESTRANDTRACE=<file> (UnLaunchTest.h): one line per random number, with the callers that asked for it. Two runs
// that should be the same game differ first where their traces do (tools/test/randtrace.py).
#if __linux__ && !__EMSCRIPTEN__ && !defined(__ANDROID__)	// (bionic has backtrace() from API 33 only)
#include <execinfo.h>
static FILE* GRandTraceFile = NULL;
CORE_API void appRandTrace( const ANSICHAR* Filename )
{
	GRandTraceFile = fopen( Filename, "w" );
}
// A line of the caller's own in the trace (the script function that is about to draw a number).
CORE_API void appRandTraceNote( const ANSICHAR* Note )
{
	if( GRandTraceFile )
		fprintf( GRandTraceFile, "# %s\n", Note );
}
static inline void RandTrace()
{
	if( GRandTraceFile )
	{
		void* Frames[6];
		INT Num = backtrace( Frames, 6 );
		for( INT i=2; i<Num; i++ )
			fprintf( GRandTraceFile, i==2 ? "%p" : " %p", Frames[i] );
		fputc( '\n', GRandTraceFile );
	}
}
#elif defined(__ANDROID__)
// Android: the callers from the unwinder, as offsets in their libraries (llvm-symbolizer --obj=libUnreal2.so).
#include <unwind.h>
#include <dlfcn.h>
static FILE* GRandTraceFile = NULL;
CORE_API void appRandTrace( const ANSICHAR* Filename )
{
	GRandTraceFile = fopen( Filename, "w" );
}
CORE_API void appRandTraceNote( const ANSICHAR* Note )
{
	if( GRandTraceFile )
		fprintf( GRandTraceFile, "# %s\n", Note );
}
struct FRandTraceFrames { void* Frames[6]; INT Num; };
static _Unwind_Reason_Code RandTraceFrame( struct _Unwind_Context* Context, void* Arg )
{
	FRandTraceFrames* F = (FRandTraceFrames*)Arg;
	if( F->Num >= (INT)ARRAY_COUNT(F->Frames) )
		return _URC_END_OF_STACK;
	F->Frames[F->Num++] = (void*)_Unwind_GetIP( Context );
	return _URC_NO_REASON;
}
static inline void RandTrace()
{
	if( GRandTraceFile )
	{
		FRandTraceFrames F;
		F.Num = 0;
		_Unwind_Backtrace( RandTraceFrame, &F );
		for( INT i=1; i<F.Num; i++ )
		{
			Dl_info Info;
			PTRINT Address = (PTRINT)F.Frames[i];
			if( dladdr( F.Frames[i], &Info ) && Info.dli_fbase )
				Address -= (PTRINT)Info.dli_fbase;
			fprintf( GRandTraceFile, i==1 ? "%p" : " %p", (void*)Address );
		}
		fputc( '\n', GRandTraceFile );
	}
}
#elif defined(__EMSCRIPTEN__)
// The web: the notes, and a line per random number with no callers (wasm code has no return address to name), so two
// traces still part at the first note whose run of numbers differs (tools/test/randtrace.py). Flushed at every note:
// the page reads the file while the engine runs.
static FILE* GRandTraceFile = NULL;
CORE_API void appRandTrace( const ANSICHAR* Filename )
{
	GRandTraceFile = fopen( Filename, "w" );
}
CORE_API void appRandTraceNote( const ANSICHAR* Note )
{
	if( GRandTraceFile )
	{
		fprintf( GRandTraceFile, "# %s\n", Note );
		fflush( GRandTraceFile );
	}
}
static inline void RandTrace()
{
	if( GRandTraceFile )
		fputs( "0\n", GRandTraceFile );
}
#else
CORE_API void appRandTrace( const ANSICHAR* Filename ) {}
CORE_API void appRandTraceNote( const ANSICHAR* Note ) {}
static inline void RandTrace() {}
#endif

CORE_API INT appRand()
{
	RandTrace();
	GRandSeed = GRandSeed * 214013 + 2531011;
	return (GRandSeed >> 16) & 0x7fff;
}
CORE_API void appRandInit(INT Seed)
{
	GRandSeed = Seed;
}
// The generator's state, without advancing it.
CORE_API INT appRandPeek()
{
	return (INT)GRandSeed;
}
CORE_API FLOAT appFrand()
{
#if U2_RETAIL
	// (Stock 0x10117070: rand() times the float 1/RAND_MAX; the product is exact in a DOUBLE.)
	return (FLOAT)((DOUBLE)appRand() * (DOUBLE)(1.f/APP_RAND_MAX));
#else
	return appRand() / (FLOAT)0x7fff;
#endif
}

// The Microsoft C runtime's qsort (MSVCR70.dll 0x7c00317f), under the C library's name so that every statically
// linked caller has it: elements that compare equal come out in its order, which the game's behaviour follows.
static inline void MsvcQsortSwap( char* A, char* B, size_t Width )
{
	if( A != B )
		while( Width-- )
		{
			char T = *A;
			*A++ = *B;
			*B++ = T;
		}
}
static void MsvcQsortShort( char* Lo, char* Hi, size_t Width, int (*Compare)(const void*, const void*) )
{
	while( Hi > Lo )
	{
		char* Max = Lo;
		for( char* P=Lo+Width; P<=Hi; P+=Width )
			if( Compare( P, Max ) > 0 )
				Max = P;
		MsvcQsortSwap( Max, Hi, Width );
		Hi -= Width;
	}
}
extern "C" void qsort( void* Base, size_t Num, size_t Width, int (*Compare)(const void*, const void*) )
{
	enum { STACK_SIZE = 8*sizeof(void*) - 2 };
	char*	LoStack[STACK_SIZE];
	char*	HiStack[STACK_SIZE];
	INT		StackPtr = 0;
	if( Num < 2 || Width == 0 )
		return;
	char*	Lo = (char*)Base;
	char*	Hi = (char*)Base + Width*(Num - 1);
	for( ;; )
	{
		size_t Size = (Hi - Lo)/Width + 1;
		if( Size <= 8 )
			MsvcQsortShort( Lo, Hi, Width, Compare );
		else
		{
			char* Mid = Lo + (Size/2)*Width;
			if( Compare( Lo, Mid ) > 0 )
				MsvcQsortSwap( Lo, Mid, Width );
			if( Compare( Lo, Hi ) > 0 )
				MsvcQsortSwap( Lo, Hi, Width );
			if( Compare( Mid, Hi ) > 0 )
				MsvcQsortSwap( Mid, Hi, Width );
			char*	LoGuy = Lo;
			char*	HiGuy = Hi;
			for( ;; )
			{
				if( Mid > LoGuy )
				{
					do LoGuy += Width; while( LoGuy < Mid && Compare( LoGuy, Mid ) <= 0 );
				}
				if( Mid <= LoGuy )
				{
					do LoGuy += Width; while( LoGuy <= Hi && Compare( LoGuy, Mid ) <= 0 );
				}
				do HiGuy -= Width; while( HiGuy > Mid && Compare( HiGuy, Mid ) > 0 );
				if( HiGuy < LoGuy )
					break;
				MsvcQsortSwap( LoGuy, HiGuy, Width );
				if( Mid == HiGuy )
					Mid = LoGuy;
			}
			HiGuy += Width;
			if( Mid < HiGuy )
			{
				do HiGuy -= Width; while( HiGuy > Mid && Compare( HiGuy, Mid ) == 0 );
			}
			if( Mid >= HiGuy )
			{
				do HiGuy -= Width; while( HiGuy > Lo && Compare( HiGuy, Mid ) == 0 );
			}
			// The smaller part next, the larger one onto the stack.
			if( HiGuy - Lo >= Hi - LoGuy )
			{
				if( Lo < HiGuy )
				{
					LoStack[StackPtr] = Lo;
					HiStack[StackPtr] = HiGuy;
					StackPtr++;
				}
				if( LoGuy < Hi )
				{
					Lo = LoGuy;
					continue;
				}
			}
			else
			{
				if( LoGuy < Hi )
				{
					LoStack[StackPtr] = LoGuy;
					HiStack[StackPtr] = Hi;
					StackPtr++;
				}
				if( Lo < HiGuy )
				{
					Hi = HiGuy;
					continue;
				}
			}
		}
		if( --StackPtr < 0 )
			return;
		Lo = LoStack[StackPtr];
		Hi = HiStack[StackPtr];
	}
}
#endif
static INT		SRandSeed = 0;
static FLOAT	SRandTemp = 1.f;
#if !DEFINED_appSRandInit
CORE_API void appSRandInit( INT Seed )
{
	SRandSeed = Seed;
}
#endif
#if !DEFINED_appSRand
CORE_API FLOAT appSRand() 
{ 
	SRandSeed = (SRandSeed * 196314165) + 907633515; 
	FLOAT Result;
	*(INT*)&Result = (*(INT*)&SRandTemp & 0xff800000) | (SRandSeed & 0x007fffff);
	return appFractional(Result); 
} 
#endif
CORE_API UBOOL appFDecision( float Odds )
{
	if( Odds <= 0.0f )
	{
		return false;
	}
	else
	{
#if U2_RETAIL
		// (Stock 0x101170a0: rand() * (1/RAND_MAX) compared unrounded, i.e. at the x87's 53 bits = DOUBLE.)
		DOUBLE R = (DOUBLE)appRand() * (DOUBLE)(1.f/APP_RAND_MAX);
#else
		FLOAT R = appFrand();
#endif
		return ( R > 0.0 && R <= Odds );
	}
}
CORE_API FLOAT appRandRange( FLOAT Min, FLOAT Max )
{
#if U2_RETAIL
	// (Stock 0x101170f0: rand() * (Max - Min) * (1/RAND_MAX) + Min, in this order.)
	return (FLOAT)appRand() * (Max - Min) * (1.f/APP_RAND_MAX) + Min;
#else
	return Min + (Max - Min) * appFrand();
#endif
}
CORE_API INT appRandRange( INT Min, INT Max )
{
	INT Range = Max - Min;
	INT R = Range>0 ? appRand() % Range : 0;
	return R + Min;
}
CORE_API FLOAT appBlend( FLOAT A, FLOAT B, FLOAT Pct )
{
	return A + (B-A)*Pct;
}
CORE_API DOUBLE appBlend( DOUBLE A, DOUBLE B, DOUBLE Pct )
{
	return A + (B-A)*Pct;
}
CORE_API FLOAT appAblend( FLOAT A, FLOAT B, FLOAT Result )
{
	return (Result-A)/(B-A);
}
CORE_API DOUBLE appAblend( DOUBLE A, DOUBLE B, DOUBLE Result )
{
	return (Result-A)/(B-A);
}

#if !DEFINED_appFloor
CORE_API INT appFloor( FLOAT Value )
{
	return (INT)floor(Value);
}
#endif

#if !DEFINED_appCeil
CORE_API INT appCeil( FLOAT Value )
{
	return (INT)ceil(Value);
}
#endif

#if !DEFINED_appRound
CORE_API INT appRound( FLOAT Value )
{
	return (INT)floor(Value + 0.5);
}
#endif

#if !DEFINED_appFractional
CORE_API FLOAT appFractional( FLOAT Value )
{
	return Value - appFloor( Value );
}
#endif

/*-----------------------------------------------------------------------------
	Memory functions.
-----------------------------------------------------------------------------*/

CORE_API INT appMemcmp( const void* Buf1, const void* Buf2, INT Count )
{
	return memcmp( Buf1, Buf2, Count );
}

CORE_API UBOOL appMemIsZero( const void* V, int Count )
{
	guardSlow(appMemIsZero);
	BYTE* B = (BYTE*)V;
	while( Count-- > 0 )
		if( *B++ != 0 )
			return 0;
	return 1;
	unguardSlow;
}

CORE_API void* appMemmove( void* Dest, const void* Src, INT Count )
{
	return memmove( Dest, Src, Count );
}

CORE_API void appMemset( void* Dest, INT C, INT Count )
{
	memset( Dest, C, Count );
}

#ifndef DEFINED_appMemzero
CORE_API void appMemzero( void* Dest, INT Count )
{
	memset( Dest, 0, Count );
}
#endif

#ifndef DEFINED_appMemcpy
CORE_API void appMemcpy( void* Dest, const void* Src, INT Count )
{
	memcpy( Dest, Src, Count );
}
#endif

/*-----------------------------------------------------------------------------
	String functions.
-----------------------------------------------------------------------------*/

//
// Copy a string with length checking.
//warning: Behavior differs from strncpy; last character is zeroed.
//
TCHAR* appStrncpy( TCHAR* Dest, const TCHAR* Src, INT MaxLen )
{
	guard(appStrncpy);

#if UNICODE
	wcsncpy( Dest, Src, MaxLen );
#else
	strncpy( Dest, Src, MaxLen );
#endif
	Dest[MaxLen-1]=0;
	return Dest;

	unguard;
}

//
// Concatenate a string with length checking
//
TCHAR* appStrncat( TCHAR* Dest, const TCHAR* Src, INT MaxLen )
{
	guard(appStrncat);
	INT Len = appStrlen(Dest);
	TCHAR* NewDest = Dest + Len;
	if( (MaxLen-=Len) > 0 )
	{
		appStrncpy( NewDest, Src, MaxLen );
		NewDest[MaxLen-1] = 0;
	}
	return Dest;
	unguard;
}

//
// Standard string functions.
//
CORE_API INT appSprintf( TCHAR* Dest, const TCHAR* Fmt, ... )
{
#if _MSC_VER
	return GET_VARARGS(Dest,1024/*!!*/,Fmt,Fmt);
#else
	int Result;
	GET_VARARGS_RESULT(Dest,1024/*!!*/,Fmt,Fmt,Result);
	return Result;
#endif
}

#if _MSC_VER
// The caller's variable arguments, found behind the caller's own format parameter (Fmt refers to it). Visual C++
// takes va_start of such a reference; clang only in a variadic function, so there the address is taken by hand.
#if __clang__
	#define VARARGS_BEHIND(ArgPtr,Fmt) ArgPtr = (va_list)((BYTE*)&Fmt + sizeof(Fmt))
#else
	#define VARARGS_BEHIND(ArgPtr,Fmt) va_start( ArgPtr, Fmt )
#endif
CORE_API INT appGetVarArgs( TCHAR* Dest, INT Count, const TCHAR*& Fmt )
{
	va_list ArgPtr;
	VARARGS_BEHIND( ArgPtr, Fmt );
#if UNICODE
	INT Result = _vsnwprintf( Dest, Count, Fmt, ArgPtr );
#else
	INT Result = _vsnprintf( Dest, Count, Fmt, ArgPtr );
#endif
	va_end( ArgPtr );
	return Result;
}

CORE_API INT appGetVarArgsAnsi( ANSICHAR* Dest, INT Count, const ANSICHAR*& Fmt )
{
	va_list ArgPtr;
	VARARGS_BEHIND( ArgPtr, Fmt );
	INT Result = _vsnprintf( Dest, Count, Fmt, ArgPtr );
	va_end( ArgPtr );
	return Result;
}

#endif

CORE_API INT appStrlen( const TCHAR* String )
{
#if UNICODE
	return wcslen( String );
#else
	return strlen( String );
#endif
}

CORE_API TCHAR* appStrstr( const TCHAR* String, const TCHAR* Find )
{
#if UNICODE
	return wcsstr( String, Find );
#else
	return (TCHAR*) strstr( String, Find );
#endif
}

CORE_API TCHAR* appStrchr( const TCHAR* String, int c )
{
#if UNICODE
	return wcschr( String, c );
#else
	return (TCHAR*) strchr( String, c );
#endif
}

CORE_API TCHAR* appStrcat( TCHAR* Dest, const TCHAR* Src )
{
#if UNICODE
	return wcscat( Dest, Src );
#else
	return strcat( Dest, Src );
#endif
}

CORE_API INT appStrcmp( const TCHAR* String1, const TCHAR* String2 )
{
#if UNICODE
	return wcscmp( String1, String2 );
#else
	return strcmp( String1, String2 );
#endif
}

CORE_API INT appStricmp( const TCHAR* String1, const TCHAR* String2 )
{
#if UNICODE
	return _wcsicmp( String1, String2 );
#else
	return stricmp( String1, String2 );
#endif
}

CORE_API TCHAR* appStrcpy( TCHAR* Dest, const TCHAR* Src )
{
#if UNICODE
	return wcscpy( Dest, Src );
#else
	return (TCHAR*)memmove( Dest, Src, strlen(Src)+1 );	// (copies forward over itself as MSVC's does: AUtil::StripSpaces relies on it)
#endif
}

CORE_API TCHAR* appStrupr( TCHAR* String )
{
#if UNICODE
	return _wcsupr( String );
#else
	return strupr( String );
#endif
}

CORE_API INT appAtoi( const TCHAR* Str )
{
#if UNICODE
	return _wtoi( Str );
#else
	return atoi( Str );
#endif
}

CORE_API FLOAT appAtof( const TCHAR* Str )
{
	return atof( appToAnsi(Str) );
}

CORE_API INT appStrtoi( const TCHAR* Start, TCHAR** End, INT Base )
{
#if UNICODE
	return wcstoul( Start, End, Base );
#else
	return strtoul( Start, End, Base );
#endif
}

CORE_API INT appStrncmp( const TCHAR* A, const TCHAR* B, INT Count )
{
#if UNICODE
	return wcsncmp( A, B, Count );
#else
	return strncmp( A, B, Count );
#endif
}

CORE_API INT appStrnicmp( const TCHAR* A, const TCHAR* B, INT Count )
{
#if UNICODE
	return _wcsnicmp( A, B, Count );
#else
	return strnicmp( A, B, Count );
#endif
}
#if !U2_RETAIL

// (CE Core.dll 0x1012f910: the C runtime's _wcstoui64)
CORE_API QWORD appStrtoq( const TCHAR* Start, TCHAR** End, INT Base )
{
#if UNICODE
	return _wcstoui64( Start, End, Base );
#else
	return strtoull( Start, End, Base );
#endif
}

// (CE Core.dll 0x1012f930) Num written in Base (digits 0-9 then a-z), in a static buffer.
CORE_API TCHAR* appQtoa( QWORD Num, INT Base )
{
	static TCHAR Buffer[30];
	appMemzero( Buffer, sizeof(Buffer) );
#if UNICODE
	return _ui64tow( Num, Buffer, Base );
#else
	// _ui64toa's digits, which the C library here does not have.
	TCHAR Digits[64];
	INT Count = 0;
	do
	{
		INT Digit = (INT)(Num % Base);
		Digits[Count++] = Digit<10 ? '0'+Digit : 'a'+Digit-10;
		Num /= Base;
	} while( Num );
	for( INT i=0; i<Count; i++ )
		Buffer[i] = Digits[Count-1-i];
	Buffer[Count] = 0;
	return Buffer;
#endif
}
#endif

/*-----------------------------------------------------------------------------
	Sorting.
-----------------------------------------------------------------------------*/

CORE_API void appQsort( void* Base, INT Num, INT Width, int(CDECL *Compare)(const void* A, const void* B ) )
{
	qsort( Base, Num, Width, Compare );
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

