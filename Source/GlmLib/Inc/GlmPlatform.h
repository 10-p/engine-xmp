/*=============================================================================
	GlmPlatform.h: what Golem needs from the system it runs on, and how the
	compiler spells it. Included first by GlmLib.h.

	The stock DLL is Win32 code made by Visual C++ 7: MSVC's calling
	convention keywords, its C runtime's names (_stricmp, _finite, _findfirst)
	and a few Win32 calls (the clock, the workspace file read as an .ini, the
	process's modules, plug-in DLLs, message boxes). The stock-ABI build
	(U2_STOCK_ABI) keeps all of it as it is. Natively Golem is linked into the
	program, on Windows too:

	- off Windows the calling convention keywords are empty (one convention
	  for all) and _stricmp is strcasecmp;
	- each source declares, in place of its Win32 imports, file-local
	  functions of the same names that do the same with this layer (below),
	  so the code under them reads as the stock code does;
	- file names stay as Golem makes them (backslashes, the case the data
	  has) and are turned into this system's at the calls that reach the disk:
	  '/' for '\', and a part of the path that is not there as written is
	  looked for whatever its case (the game's data names files in any case).

	What is the stock binary layout itself (MSVC slot numbers, mangled names,
	x87 instructions as the stock code has them) is under U2_STOCK_ABI
	(Core's UnBuild.h; build.py --retail) as well.
=============================================================================*/

#ifndef _INC_GLMPLATFORM
#define _INC_GLMPLATFORM

#include <stddef.h>		// (size_t: what an operator new takes)
#include <stdint.h>

namespace GLM
{

// Golem's 32-bit integers. The stock code is Visual C++'s, where long is 32 bits wide: its unsigned long (counts,
// flags, offsets, hashes, every word of a .gem file) and long are these two. Where long is 32 bits (Windows, and
// every 32-bit system) they are long itself, so that the stock DLL's mangled names (K, J) and the 32-bit builds
// stay as they were; where long is 64 bits (LP64: 64-bit Linux, Android arm64-v8a and x86_64) they are int, so
// that layouts, file records and arithmetic stay the stock DLL's. Their constants have no l suffix (~0u: ~0ul is
// 64 bits wide there, and a 0ul meant to pick an overload taking an index is written GlmUnsignedLong( 0 )).
#if defined(__SIZEOF_LONG__) && __SIZEOF_LONG__ > 4
typedef unsigned int	GlmUnsignedLong;
typedef int				GlmLong;
#else
typedef unsigned long	GlmUnsignedLong;
typedef long			GlmLong;
#endif

// The low 32 bits of an address, where the stock code takes an address as a number: hashes, and places the result
// of a call is written over (all of the address where addresses are 32 bits).
inline GlmUnsignedLong GlmAddressBits( const void* Address ) { return (GlmUnsignedLong)(uintptr_t)Address; }

// A value at an address that may not be aligned for its type (packed records). The stock code reads it through a
// cast, which x86 allows; C++ and some processors do not.
template<class T> inline T GlmReadUnaligned( const void* At )
{
#if U2_STOCK_ABI
	return *(const T*)At;
#else
	T Value;
	__builtin_memcpy( &Value, At, sizeof(T) );
	return Value;
#endif
}

} // namespace GLM

#if !defined(_WIN32)

	// MSVC's calling conventions (x86 only): one convention for everything here.
	#define __cdecl
	#define __stdcall
	#define __thiscall
	#define __fastcall

	// The C runtime's names of Visual C++ that the code uses.
	#include <strings.h>
	#define _stricmp strcasecmp
	inline int _finite( double X ) { return __builtin_isfinite( X ); }

#endif

#if !U2_STOCK_ABI

	#include <stdio.h>

	namespace GLM
	{

	// The monotonic clock in nanoseconds (QueryPerformanceCounter's stand-in; its frequency is 1e9).
	long long PLAT_ClockNanoseconds();

	// Name as this system finds it ('/' for '\', each missing part of the path looked for whatever its case), in
	// Result (Size bytes); Result. A name that is not there at all comes back with only its separators changed.
	char* PLAT_FileName( const char* Name, char* Result, GlmUnsignedLong Size );
	FILE* PLAT_OpenFile( const char* Name, const char* Mode );
	int PLAT_ChangeFolder( const char* Path );
	char* PLAT_CurrentFolder( char* Buffer, GlmUnsignedLong Size );		// with '\' as Golem's own names have them
	char* PLAT_FullPath( char* Buffer, const char* Name, GlmUnsignedLong Size );	// the same

	// The files a pattern matches ("..\Meshes\*.gem"; "*.*" is every name, as Windows has it), sorted by name
	// whatever the case (as Windows' file system gives them). A handle, or -1 when nothing matches; Name gets each
	// name in turn (without its folder) and Folder whether it is a folder.
	GlmLong PLAT_FindFirst( const char* Pattern, char* Name, GlmUnsignedLong NameSize, bool& Folder );
	bool PLAT_FindNext( GlmLong Handle, char* Name, GlmUnsignedLong NameSize, bool& Folder );
	void PLAT_FindClose( GlmLong Handle );

	// A value of an .ini file as GetPrivateProfileStringA reads it: section and key whatever their case, spaces
	// around the value taken away, one pair of quotes around it too; Default when there is none. Its length.
	GlmUnsignedLong PLAT_ReadIniString( const char* Section, const char* Key, const char* Default, char* Result, GlmUnsignedLong Size, const char* File );

	} // namespace GLM

#endif

#endif
