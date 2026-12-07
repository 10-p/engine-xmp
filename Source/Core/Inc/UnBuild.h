/*=============================================================================
	UnBuild.h: Unreal build settings.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

#define _REALLY_WANT_DEBUG
#if defined(_DEBUG) && !defined(_REALLY_WANT_DEBUG)
#error "Your active configuration is set to DEBUG.  Click here for important information!"
//
// ** IMPORTANT INFORMATION **
//
// When running in DEBUG mode, all errors intentionally trigger a breakpoint. 
// Therefore, DEBUG  builds are only suitable for running from within the debugger.  
// If you run DEBUG builds outside the debugger, you will get a GPF when an error 
// occurs instead of a useful error message.  If this is what you want, 
// define _REALLY_WANT_DEBUG and recompile.
//
// This message is here because Visual C++ sets itself to DEBUG mode when you 
// first load Unreal.dsw, which is probably not what you want.
//
// Always do a full recompile of 100% of the C++ code (all DLL's and EXE's) 
// when switching between DEBUG and RELEASE builds.  The two builds generate 
// the same named EXE's and DLL's, but they are not compatible.
// 
#endif

/*-----------------------------------------------------------------------------
	Major build options.
-----------------------------------------------------------------------------*/

// Whether to turn off all checks.
#ifndef DO_CHECK
#define DO_CHECK 1
#endif

// Whether to track call-stack errors.
#ifndef DO_GUARD
#define DO_GUARD 1
#endif

// Whether to track call-stack errors in performance critical routines.
#ifndef DO_GUARD_SLOW
#define DO_GUARD_SLOW 0
#endif

// Whether to perform CPU-intensive timing of critical loops.
#ifndef DO_CLOCK_SLOW
#define DO_CLOCK_SLOW 0
#endif

// Whether to gather performance statistics.
#ifndef STATS
#define STATS 1
#endif

// Whether to use Intel assembler code.
#ifndef ASM
#define ASM 1
#endif

// Whether to use 3DNow! assembler code.
#ifndef ASM3DNOW
#define ASM3DNOW 0
#endif

// Whether to use Katmai assembler code.
#ifndef ASMKNI
#define ASMKNI 1
#endif

// Demo version.
#ifndef DEMOVERSION
#define DEMOVERSION 0
#endif

// Whether to enable unrealscript profiling support.
#ifndef USCRIPT_PROFILE
#define USCRIPT_PROFILE 1
#endif

// Whether to use Mike Lambert's new network code.
#ifndef NEWNET
#define NEWNET 0
#endif

// Whether to use Demiurge's hardware shader code.
#ifndef DS_SHADER
#define DS_SHADER 1
#endif

/*-----------------------------------------------------------------------------
	The retail game, and the stock DLLs' binary layout.
-----------------------------------------------------------------------------*/

// U2_RETAIL: the retail Unreal II's data, scripts and behaviour, in every build of it. U2_STOCK_ABI, besides: the
// binary layout and names of the stock Windows DLLs, so that a DLL built here stands in for a stock one
// (tools/msvcabi/build.py --retail defines both). What exists only for that is under U2_STOCK_ABI: the checks of
// the stock sizes and offsets, Win32 functions declared by hand, Visual C++ names in asm labels, /alternatename
// and /export pragmas. A native build defines U2_RETAIL alone.
#if U2_STOCK_ABI && !U2_RETAIL
	#error U2_STOCK_ABI is the binary layout of the retail game: it goes with U2_RETAIL
#endif

// A check of the stock layout (the retail class headers, Retail/<Package>Classes.h: their own definition of it,
// written by tools/msvcabi/retail-structs.py, is a fallback this one leaves unused). Elsewhere the sizes are the
// compiler's and the pointer width's.
#if U2_STOCK_ABI
	#define RETAIL_LAYOUT(x) static_assert( x, "the retail layout: " #x )
#else
	#define RETAIL_LAYOUT(x)
#endif

// The game's own name for its program, ini and log (Unreal2.ini, U2XMP.ini), and its Android log tag.
#if U2_RETAIL
	#define U2_GAME_NAME "Unreal2"
#else
	#define U2_GAME_NAME "U2XMP"
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

