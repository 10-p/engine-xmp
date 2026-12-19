/*=============================================================================
	GlmCore.cpp: Golem's library core (part 1 of the rewrite): the application
	object, the allocator, and the string helpers. Written from the stock
	GlmLib.dll; each function names the stock function it is (image base
	0x10000000).
=============================================================================*/

#include "GlmLib.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>

#if U2_STOCK_ABI
extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA( const char* Name );
#else
// (Natively there are no module handles: Golem is linked into the program. The handles are only passed on, to the
// editor's image lists; 0 is "none".)
static inline void* GetModuleHandleA( const char* Name ) { return 0; }
#endif

namespace GLM
{

/*-----------------------------------------------------------------------------
	Variables.
-----------------------------------------------------------------------------*/

GLM_VAR( ILibApp*,			GApp,				0x10276260 )	// the application (LIB_SetApp)
GLM_VAR( ILibApp*,			GDefaultApp,		0x10276264 )	// the one made when nobody gives one
GLM_VAR( void*,				GLibraryHandle,		0x10276268 )
GLM_VAR( void*,				GApplicationHandle,	0x1027626c )
GLM_VAR( ILibProgressSpy*[16], GProgressSpies,	0x10276220 )
GLM_VAR( GlmUnsignedLong,		GProgressPercent,	0x10276284 )
GLM_VAR( CDatString,		GProgressTitle,		0x10276288 )
GLM_VAR( CDatString,		GProgressText,		0x10276298 )
GLM_VAR( IMemAlloc*,		GAlloc,				0x102762a8 )	// the allocator (MEM_SetAlloc)
GLM_VAR( IMemAlloc*,		GDefaultAlloc,		0x102762ac )
GLM_VAR( char[5120],		GVaBuffer,			0x102763c8 )	// STR_Va's own buffer
GLM_VAR( char[4096],		GTrimBuffer,		0x102777c8 )	// STR_TrimWhitespace's result

/*-----------------------------------------------------------------------------
	The application.
-----------------------------------------------------------------------------*/

// The application object of a program that gives none (stock table 0x1021a4b0).
class CLibStdApp : public ILibApp
{
public:
	char* AppGetName( bool Long )			{ return (char*)(Long ? "Unknown Application" : "Unknown"); }	// 0x100013f0
	float AppGetVersion()					{ return 0.f; }			// 0x10001410
	void AppQuit()							{ exit( 1 ); }			// 0x10001420
	void AppError( char* Text )				{ exit( 1 ); }			// 0x10001430
	GlmUnsignedLong AppArgc()					{ return 0; }			// 0x10001440
	char* AppArgv( GlmUnsignedLong Index )	{ return 0; }			// 0x10001450
};
GLM_HOOK_SYM( 0x100013f0, "?AppGetName@CLibStdApp@GLM@@UAEPAD_N@Z" )
GLM_HOOK_SYM( 0x10001410, "?AppGetVersion@CLibStdApp@GLM@@UAEMXZ" )
GLM_HOOK_SYM( 0x10001420, "?AppQuit@CLibStdApp@GLM@@UAEXXZ" )
GLM_HOOK_SYM( 0x10001430, "?AppError@CLibStdApp@GLM@@UAEXPAD@Z" )
GLM_HOOK_SYM( 0x10001440, "?AppArgc@CLibStdApp@GLM@@UAEKXZ" )
GLM_HOOK_SYM( 0x10001450, "?AppArgv@CLibStdApp@GLM@@UAEPADK@Z" )

// (Stock 0x10001050.)
void* LIB_GetApplicationHandle()
{
	if( !GApplicationHandle() )
		GApplicationHandle() = GetModuleHandleA( 0 );
	return GApplicationHandle();
}
GLM_HOOK( 0x10001050, LIB_GetApplicationHandle )

// (Stock 0x10001070. Not hooked in the hybrid build: there "GlmLib.dll" is this DLL, and the stock code's
// resources are in the stock one.)
void* LIB_GetLibraryHandle()
{
	if( GLibraryHandle() )
		return GLibraryHandle();
	return GetModuleHandleA( "GlmLib.dll" );
}

// (Stock 0x100016e0.)
void LIB_SetApp( ILibApp* App )
{
	if( !App && !(App = GDefaultApp()) )
	{
		// (The stock allocates it with operator new; one is enough.)
		static CLibStdApp StdApp;
		App = GDefaultApp() = &StdApp;
	}
	GApp() = App;
}
GLM_HOOK( 0x100016e0, LIB_SetApp )

// (Stock 0x100017a0.)
static ILibApp* GetApp()
{
	if( !GApp() )
		LIB_SetApp( 0 );
	return GApp();
}
GLM_HOOK( 0x100017a0, GetApp )

// (Stock 0x100017c0.)
char* LIB_GetAppName( bool Long )
{
	return GetApp()->AppGetName( Long );
}
GLM_HOOK( 0x100017c0, LIB_GetAppName )

// (Stock 0x10001800. The stock formats with STR_Va into STR_Va's own buffer.)
void LIB_Errorf( char* Fmt, ... )
{
	ILibApp* App = GetApp();
	char* Text = 0;
	if( Fmt )
	{
		va_list Args;
		va_start( Args, Fmt );
		vsprintf( GVaBuffer(), Fmt, Args );
		va_end( Args );
		Text = GVaBuffer();
	}
	App->AppError( Text );
}
GLM_HOOK( 0x10001800, LIB_Errorf )

// (Stock 0x10001830.)
GlmUnsignedLong LIB_Argc()
{
	return GetApp()->AppArgc();
}
GLM_HOOK( 0x10001830, LIB_Argc )

// (Stock 0x10001840.)
char* LIB_Argv( GlmUnsignedLong Index )
{
	return GetApp()->AppArgv( Index );
}
GLM_HOOK( 0x10001840, LIB_Argv )

//
// The index of the argument "-Name" or "/Name", 0 when there is none. The last Reserve arguments (and one
// more) are not looked at: an option that takes values needs them after it. (Stock 0x10001860.)
//
GlmUnsignedLong LIB_ArgOption( const char* Name, GlmUnsignedLong Reserve )
{
	if( !Name )
		return 0;
	for( GlmUnsignedLong i=1; (int)i < (int)(LIB_Argc()-Reserve); i++ )
		if( (LIB_Argv(i)[0]=='-' || LIB_Argv(i)[0]=='/') && _stricmp( LIB_Argv(i)+1, Name )==0 )
			return i;
	return 0;
}
GLM_HOOK( 0x10001860, LIB_ArgOption )

// (Stock 0x100018e0.)
void LIB_SetProgress( GlmUnsignedLong Percent, const char* Title, const char* Text )
{
	GProgressPercent() = Percent;
	if( Title )
		GProgressTitle() = Title;
	if( Text )
		GProgressText() = Text;
	for( int i=0; i<16; i++ )
		if( GProgressSpies()[i] )
			GProgressSpies()[i]->ProgressSet( Percent, Title, Text );
}
GLM_HOOK( 0x100018e0, LIB_SetProgress )

#if !U2_STOCK_ABI
//
// The library's random numbers, natively (GlmCore.h): the engine's generator once it is set, so that Golem's
// draws and the engine's interleave in one sequence as they did in the stock game (both used MSVCR70's rand);
// before that, a copy of the Visual C++ runtime's own generator with its first seed, 1 (what a Windows build's
// rand gives a program that never seeds it).
//
static int (*GLibRandom)() = 0;
static unsigned int GLibRandomSeed = 1;
void LIB_SetRandom( int (*Rand)() )
{
	GLibRandom = Rand;
}
int LIB_Random()
{
	if( GLibRandom )
		return GLibRandom();
	GLibRandomSeed = GLibRandomSeed * 214013 + 2531011;
	return (int)((GLibRandomSeed >> 16) & 0x7fff);
}
#endif

//
// A state of progress (36 bytes: GProgressPercent, GProgressTitle, GProgressText above are one of them, made by a
// static initialiser with the constructor 0x10001b10) and the stack LIB_PushProgress keeps them on (0x10276270,
// made by 0x10002110). The percent is left as it is.
//
struct SLibProgress
{
	GlmUnsignedLong	mPercent;	// 0x00
	CDatString		mTitle;		// 0x04
	CDatString		mText;		// 0x14
	SLibProgress();
};
struct SLibProgressStack
{
	TDatArray<SLibProgress>	mStack;	// 0x00
	GlmUnsignedLong			mTop;	// 0x10
	SLibProgressStack( GlmUnsignedLong Num );
};
GLM_LAYOUT( sizeof(SLibProgress)==0x24 && sizeof(SLibProgressStack)==0x14 );

// (Stock 0x10001b10.)
SLibProgress::SLibProgress()
{
}
GLM_HOOK_SYM( 0x10001b10, "??0SLibProgress@GLM@@QAE@XZ" )

// (Stock 0x10002110.)
SLibProgressStack::SLibProgressStack( GlmUnsignedLong Num )
:	mStack( Num ), mTop( 0 )
{
}
GLM_HOOK_SYM( 0x10002110, "??0SLibProgressStack@GLM@@QAE@K@Z" )
template TDatArray<SLibProgress>::TDatArray( GlmUnsignedLong );
GLM_HOOK_SYM( 0x10001c10, "??0?$TDatArray@USLibProgress@GLM@@@GLM@@QAE@K@Z" )

/*-----------------------------------------------------------------------------
	Memory.
-----------------------------------------------------------------------------*/

#if !GLM_HYBRID
#if !defined(_WIN32)
} // namespace GLM
#include <malloc.h>
namespace GLM
{
// (Visual C++'s size of a block of malloc's, natively the C library's: at least what was asked for.)
static inline GlmUnsignedLong _msize( void* Memory ) { return (GlmUnsignedLong)malloc_usable_size( Memory ); }
#endif
// The allocator of a program that gives none: the C runtime's, counted (stock "CMemStdAlloc", table 0x1021a580).
// In the hybrid build the stock DLL's own is used (0x100024e0): memory it has handed out is freed through it.
class CMemStdAlloc : public IMemAlloc
{
public:
	GlmUnsignedLong	mBytes, mCount;
	CMemStdAlloc() : mBytes( 0 ), mCount( 0 ) {}
	void* MemMalloc( GlmUnsignedLong Size )						// 0x100022f0
	{
		void* Memory = malloc( Size );
		if( !Memory )
			LIB_Errorf( (char*)"CMemStdAlloc::MemMalloc: Out of memory" );
		mCount++;
		mBytes += _msize( Memory );
		return Memory;
	}
	void* MemRealloc( void* Memory, GlmUnsignedLong Size )		// 0x10002340
	{
		mBytes -= _msize( Memory );
		Memory = realloc( Memory, Size );
		if( !Memory )
			LIB_Errorf( (char*)"CMemStdAlloc::MemRealloc: Out of memory" );
		mBytes += _msize( Memory );
		return Memory;
	}
	void MemFree( void* Memory )								// 0x100023a0
	{
		if( Memory )
		{
			mBytes -= _msize( Memory );
			mCount--;
			free( Memory );
		}
	}
	GlmUnsignedLong MemSize( void* Memory )	{ return Memory ? _msize( Memory ) : 0; }	// 0x100023e0
	GlmUnsignedLong MemGetBytes()				{ return mBytes; }							// 0x10002400
	GlmUnsignedLong MemGetCount()				{ return mCount; }							// 0x10002410
	bool MemSetOption( GlmUnsignedLong Option, GlmUnsignedLong Value )	{ return false; }	// 0x10002420
	GlmUnsignedLong MemGetOption( GlmUnsignedLong Option )				{ return 0; }		// 0x10002430
};
#endif

// (Stock 0x100024e0.)
static IMemAlloc* GetStdAlloc()
{
#if GLM_HYBRID
	return ((IMemAlloc* (__cdecl*)())GlmStock( 0x100024e0 ))();
#else
	static CMemStdAlloc StdAlloc;
	return &StdAlloc;
#endif
}

// (Stock 0x10002780.)
void MEM_SetAlloc( IMemAlloc* Alloc )
{
	if( !Alloc && !(Alloc = GDefaultAlloc()) )
		Alloc = GDefaultAlloc() = GetStdAlloc();
	GAlloc() = Alloc;
}
GLM_HOOK( 0x10002780, MEM_SetAlloc )

// (Stock 0x100027b0.)
IMemAlloc* MEM_GetAlloc()
{
	if( !GAlloc() )
		MEM_SetAlloc( 0 );
	return GAlloc();
}
GLM_HOOK( 0x100027b0, MEM_GetAlloc )

/*-----------------------------------------------------------------------------
	Strings.
-----------------------------------------------------------------------------*/

//
// Formats what follows Fmt among the arguments of the function Fmt is the last named argument of (so Fmt is
// passed by its place on that function's stack) into Buffer, or into a buffer of its own. (Stock 0x10003e80.)
//
char* STR_Va( char*& Fmt, char* Buffer )
{
	if( !Fmt )
		return 0;
	if( !Buffer )
		Buffer = GVaBuffer();
#if defined(__i386__) || defined(_M_IX86)
	vsprintf( Buffer, Fmt, (va_list)(&Fmt + 1) );
#else
	// (Only 32-bit x86 passes a variadic function's arguments on the stack behind the last named one. Golem's own
	// callers format with a va_list natively, GlmAgent.cpp.)
	LOG_Logf( (char*)"!!NOT PORTED STR_Va off 32-bit x86: \"%s\" left unformatted", Fmt );
	strncpy( Buffer, Fmt, 5119 );
	Buffer[5119] = 0;
#endif
	return Buffer;
}
GLM_HOOK( 0x10003e80, STR_Va )

//
// Text without the blanks, tabs and line ends around it, in a buffer of its own. (Stock 0x10003f00.)
//
char* STR_TrimWhitespace( const char* Text )
{
	if( !Text )
		return 0;
	while( *Text==' ' || *Text=='\t' || *Text=='\n' || *Text=='\r' )
		Text++;
	if( !*Text )
		return (char*)"";
	char* Buffer = GTrimBuffer();
	char* Dest = Buffer;
	do { *Dest++ = *Text; } while( *Text++ );
	char* End = Buffer;
	while( End[1] )
		End++;
	// (End is the last character. The first is kept whatever it is.)
	for( ; End!=Buffer; End-- )
		if( *End!=' ' && *End!='\t' && *End!='\n' && *End!='\r' )
			break;
	End[1] = 0;
	return Buffer;
}
GLM_HOOK( 0x10003f00, STR_TrimWhitespace )

//
// The hash of a name, whatever its case. (Stock 0x10004130.)
//
GlmUnsignedLong STR_Hashi( const char* Text )
{
	if( !Text )
		return 0;
	GlmUnsignedLong Hash = (GlmUnsignedLong)strlen( Text ) ^ 0x55555555;
	for( ; *Text; Text++ )
	{
		GlmUnsignedLong C = (GlmUnsignedLong)toupper( *Text );
		GlmUnsignedLong X = ((C ^ 0x65) + 5) ^ Hash ^ 0x11;
		GlmUnsignedLong Shift = Hash & 0x1f;
		Hash = ((X << Shift) | (Shift ? X >> (32 - Shift) : 0)) + C;
	}
	return Hash;
}
GLM_HOOK( 0x10004130, STR_Hashi )

/*-----------------------------------------------------------------------------
	CDatString (GlmCore.h): the stock DLL's out-of-line copies.
-----------------------------------------------------------------------------*/

// (Stock 0x10001a00.)
CDatString::CDatString()
:	mData( 0 ), mCount( 0 ), mAlloc( 0 ), mElemSize( 1 )
{
}
GLM_HOOK_SYM( 0x10001a00, "??0CDatString@GLM@@QAE@XZ" )

// (Stock 0x10071be0.)
CDatString::CDatString( const char* Text )
:	mData( 0 ), mCount( 0 ), mAlloc( 0 ), mElemSize( 1 )
{
	*this = Text;
}
GLM_HOOK_SYM( 0x10071be0, "??0CDatString@GLM@@QAE@PBD@Z" )

// (Stock 0x10001a20.)
CDatString::CDatString( const CDatString& Other )
:	mData( 0 ), mCount( 0 ), mAlloc( 0 ), mElemSize( 1 )
{
	*this = *Other;
}
GLM_HOOK_SYM( 0x10001a20, "??0CDatString@GLM@@QAE@ABV01@@Z" )

// Emptied, then the array's own destructor (0x10001980: nothing left to free). (Stock 0x10001a80; 0x1006e560 and
// 0x10088ac0 are jumps to it, the destructors of structs whose only member is a string.)
CDatString::~CDatString()
{
	if( mCount || mAlloc )
	{
		mAlloc = 0;
		mCount = 0;
		mElemSize = 1;
		if( mData )
			MEM_GetAlloc()->MemFree( mData );
		mData = 0;
	}
	((TDatArray<char>*)this)->~TDatArray();
}
GLM_HOOK_SYM( 0x10001a80, "??1CDatString@GLM@@QAE@XZ" )

// (Stock 0x10001650.)
CDatString& CDatString::operator=( const char* Text )
{
	if( Text && *Text )
	{
		GlmUnsignedLong Len = 0;
		while( Text[Len] )
			Len++;
		SetCountExact( Len+1 );
		char* Dest = mData;
		do { *Dest++ = *Text; } while( *Text++ );
	}
	else if( mCount || mAlloc )
	{
		mAlloc = 0;
		mCount = 0;
		mElemSize = 1;
		if( mData )
			MEM_GetAlloc()->MemFree( mData );
		mData = 0;
	}
	return *this;
}
GLM_HOOK_SYM( 0x10001650, "??4CDatString@GLM@@QAEAAV01@PBD@Z" )

// (Stock 0x10001760.)
CDatString& CDatString::operator=( const CDatString& Other )
{
	return *this = *Other;
}
GLM_HOOK_SYM( 0x10001760, "??4CDatString@GLM@@QAEAAV01@ABV01@@Z" )

// (Stock 0x10001580.)
void CDatString::SetCountExact( GlmUnsignedLong Num )
{
	if( mCount!=Num || mAlloc!=Num )
	{
		mAlloc = Num;
		mCount = Num;
		mElemSize = 1;
		if( !mData )
		{
			if( Num )
				mData = (char*)MEM_GetAlloc()->MemMalloc( mElemSize * mAlloc );
		}
		else if( Num )
			mData = (char*)MEM_GetAlloc()->MemRealloc( mData, mElemSize * mAlloc );
		else
		{
			MEM_GetAlloc()->MemFree( mData );
			mData = 0;
		}
	}
}
GLM_HOOK( 0x10001580, CDatString::SetCountExact )

// Text after the string's own (into the room the array makes, 0x1006df00). (Stock 0x1006e240.)
CDatString& CDatString::operator+=( const char* Text )
{
	if( Text && *Text )
	{
		if( !mCount || mCount-1==0 )
			return *this = Text;
		GlmUnsignedLong Len = mCount-1;
		((TDatArray<char>*)this)->AddUninitialized( (GlmUnsignedLong)strlen( Text ) );
		strcpy( mData+Len, Text );
	}
	return *this;
}
GLM_HOOK_SYM( 0x1006e240, "??YCDatString@GLM@@QAEAAV01@PBD@Z" )

// (Stock 0x1006e2a0. The text is formatted in STR_Va's buffer, as there.)
CDatString& CDatString::Printf( char* Fmt, ... )
{
	char* Text = 0;
	if( Fmt )
	{
		va_list Args;
		va_start( Args, Fmt );
		vsprintf( GVaBuffer(), Fmt, Args );
		va_end( Args );
		Text = GVaBuffer();
	}
	return *this = Text;
}
GLM_HOOK( 0x1006e2a0, CDatString::Printf )

// (Stock 0x1006e2c0.)
CDatString& CDatString::Appendf( char* Fmt, ... )
{
	char* Text = 0;
	if( Fmt )
	{
		va_list Args;
		va_start( Args, Fmt );
		vsprintf( GVaBuffer(), Fmt, Args );
		va_end( Args );
		Text = GVaBuffer();
	}
	return *this += Text;
}
GLM_HOOK( 0x1006e2c0, CDatString::Appendf )

// (Stock 0x10080480.)
CDatString operator+( const CDatString& A, const char* B )
{
	CDatString Result( A );
	Result += B;
	return Result;
}
GLM_HOOK_SYM( 0x10080480, "??HGLM@@YA?AVCDatString@0@ABV10@PBD@Z" )

// (Stock 0x10088710.)
CDatString operator+( const CDatString& A, const CDatString& B )
{
	CDatString Result( A );
	Result += *B;
	return Result;
}
GLM_HOOK_SYM( 0x10088710, "??HGLM@@YA?AVCDatString@0@ABV10@0@Z" )

// The array a string is (stock: the out-of-line copies of TDatArray<char>'s functions).
template TDatArray<char>::TDatArray( GlmUnsignedLong );
GLM_HOOK_SYM( 0x10001530, "??0?$TDatArray@D@GLM@@QAE@K@Z" )
template TDatArray<char>::~TDatArray();
GLM_HOOK_SYM( 0x10001980, "??1?$TDatArray@D@GLM@@QAE@XZ" )
GLM_HOOK( 0x10001220, TDatArray<char>::Shrink )
GLM_HOOK( 0x1006df00, TDatArray<char>::AddUninitialized )

/*-----------------------------------------------------------------------------
	File names.
-----------------------------------------------------------------------------*/

GLM_VAR( char[264],	GFilePathBuffer,	0x10277bc8 )
GLM_VAR( char[264],	GFileRootBuffer,	0x10277cd0 )
GLM_VAR( char[264],	GFullPathBuffer,	0x1029a520 )
GLM_VAR( char[260],	GCurrentFolderBuffer, 0x1029a628 )

//
// The folder of a file name, with its last backslash when WithSlash; of "c:name", the drive's root
// ("c:\" or "c:\."); nothing when the name has no folder. In a buffer of its own. (Stock 0x10004250.)
//
char* STR_FilePath( const char* Name, bool WithSlash )
{
	char* Buffer = GFilePathBuffer();
	strcpy( Buffer, Name );
	char* At = strrchr( Buffer, '\\' );
	if( At )
	{
		if( WithSlash )
			At[1] = 0;
		else
			At[0] = 0;
		return Buffer;
	}
	At = strrchr( Buffer, ':' );
	if( !At )
	{
		Buffer[0] = 0;
		return Buffer;
	}
	At[1] = '\\';
	if( WithSlash )
		At[2] = 0;
	else
	{
		At[3] = 0;
		At[2] = '.';
	}
	return Buffer;
}
GLM_HOOK( 0x10004250, STR_FilePath )

//
// A file name without its folder, and with NoExt without its extension. In a buffer of its own.
// (Stock 0x100042e0.)
//
char* STR_FileRoot( const char* Name, bool NoExt )
{
	const char* At = strrchr( Name, '\\' );
	if( !At && !(At = strrchr( Name, ':' )) )
		At = Name - 1;
	char* Buffer = GFileRootBuffer();
	strcpy( Buffer, At+1 );
	if( NoExt )
	{
		char* Dot = strrchr( Buffer, '.' );
		if( Dot )
			*Dot = 0;
	}
	return Buffer;
}
GLM_HOOK( 0x100042e0, STR_FileRoot )

// What follows the last dot of a name (inside the name itself), or an empty text. (Stock 0x10004340.)
char* STR_FileExt( const char* Name )
{
	const char* Dot = strrchr( Name, '.' );
	return (char*)(Dot ? Dot+1 : "");
}
GLM_HOOK( 0x10004340, STR_FileExt )

/*-----------------------------------------------------------------------------
	Disk: the two that only ask the C runtime. (The file objects - DISK_OpenFileRead,
	DISK_CreateFileWrite, MEM_CreateMemoryFile - hold the stock C runtime's FILE and have to be written as
	whole classes, constructor and every function, before any of them is hooked.)
-----------------------------------------------------------------------------*/

#if U2_STOCK_ABI
extern "C" char* _fullpath( char* Buffer, const char* Path, unsigned int Size );
extern "C" char* _getcwd( char* Buffer, int Size );
#else
// (Natively the platform layer's, with backslashes in the names it gives, as Golem's own names have them.)
static inline char* _fullpath( char* Buffer, const char* Path, unsigned int Size ) { return PLAT_FullPath( Buffer, Path, Size ); }
static inline char* _getcwd( char* Buffer, int Size ) { return PLAT_CurrentFolder( Buffer, Size ); }
#endif

// (Stock 0x10072cf0.)
const char* DISK_GetFullPath( const char* Name )
{
	_fullpath( GFullPathBuffer(), Name, 0x104 );
	return GFullPathBuffer();
}
GLM_HOOK( 0x10072cf0, DISK_GetFullPath )

// (Stock 0x10072d10.)
const char* DISK_GetCurrentFolder()
{
	_getcwd( GCurrentFolderBuffer(), 0x104 );
	return GCurrentFolderBuffer();
}
GLM_HOOK( 0x10072d10, DISK_GetCurrentFolder )

/*-----------------------------------------------------------------------------
	Plug-ins: DLLs named *.gpi in a folder and the folders below it (the
	editor's importers), loaded at PLG_Init and let go at PLG_Shutdown.
-----------------------------------------------------------------------------*/

#if U2_STOCK_ABI
extern "C"
{
	__declspec(dllimport) void* __stdcall LoadLibraryA( const char* Name );
	__declspec(dllimport) int __stdcall FreeLibrary( void* Module );
}
#else
// (Natively no plug-ins: the only one, Plugins/UnrImp.gpi, is a Windows DLL of the editor's. One is logged when found.)
static inline void* LoadLibraryA( const char* Name )
{
	LOG_Logf( (char*)"PLG_Init: plug-in \"%s\" not loaded (no plug-ins natively)", Name );
	return 0;
}
static inline int FreeLibrary( void* Module ) { return 0; }
#endif

// (PLG_Init, PLG_Shutdown: GlmCore.h.)

GLM_VAR( TDatArray<void*>, GPlugins, 0x1029c174 )

// (Stock 0x1008a5c0. Always true.)
bool PLG_Init( const char* Folder )
{
	if( !Folder )
		Folder = ".";
	CDatString Pattern = CDatString( Folder ) + CDatString( "\\*." ) + CDatString( "gpi" );
	TDatArray<CDatString> Files;
	if( DISK_FindFiles( *Pattern, Files, false, true ) )
		for( GlmUnsignedLong i=0; i<Files.mCount; i++ )
		{
			void* Module = LoadLibraryA( *Files[i] );
			if( Module )
				GPlugins()[GPlugins().AddUninitialized( 1 )] = Module;
		}
	return true;
}
GLM_HOOK( 0x1008a5c0, PLG_Init )

// (Stock 0x100886a0. Always true.)
bool PLG_Shutdown()
{
	for( GlmUnsignedLong i=0; i<GPlugins().mCount; i++ )
		if( GPlugins()[i] )
		{
			FreeLibrary( GPlugins()[i] );
			GPlugins()[i] = 0;
		}
	GPlugins().Empty();
	return true;
}
GLM_HOOK( 0x100886a0, PLG_Shutdown )

GLM_HOOK( 0x10085ca0, TDatArray<void*>::AddUninitialized )
GLM_HOOK( 0x10085c30, TDatArray<void*>::Shrink )

/*-----------------------------------------------------------------------------
	The modules of the process.
-----------------------------------------------------------------------------*/

// A module (24 bytes; stock 0x1006e760 fills it from a MODULEENTRY32).
struct SSysModuleInfo
{
	CDatString		mName;		// 0x00: the file name, without its folder
	void*			mBase;		// 0x10
	GlmUnsignedLong	mSize;		// 0x14
};
GLM_LAYOUT( sizeof(SSysModuleInfo)==0x18 );

struct SToolModuleEntry		// MODULEENTRY32
{
	GlmUnsignedLong	dwSize, th32ModuleID, th32ProcessID, GlblcntUsage, ProccntUsage;
	unsigned char*	modBaseAddr;
	GlmUnsignedLong	modBaseSize;
	void*			hModule;
	char			szModule[256];
	char			szExePath[260];
};
struct SOsVersionInfo		// OSVERSIONINFOA
{
	GlmUnsignedLong	dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
	char			szCSDVersion[128];
};
#if U2_STOCK_ABI
extern "C"
{
	__declspec(dllimport) int __stdcall GetVersionExA( SOsVersionInfo* Info );
	__declspec(dllimport) void* __stdcall CreateToolhelp32Snapshot( GlmUnsignedLong Flags, GlmUnsignedLong ProcessId );
	__declspec(dllimport) int __stdcall Module32First( void* Snapshot, SToolModuleEntry* Entry );
	__declspec(dllimport) int __stdcall Module32Next( void* Snapshot, SToolModuleEntry* Entry );
	__declspec(dllimport) int __stdcall CloseHandle( void* Handle );
	__declspec(dllimport) GlmUnsignedLong __stdcall GetCurrentProcessId();
}
#else
// (Natively no module list: Golem is linked into the program, and the list served the editor's plug-ins. The
// version query fails, so AddProcessModules adds none.)
static inline int GetVersionExA( SOsVersionInfo* Info ) { return 0; }
static inline void* CreateToolhelp32Snapshot( GlmUnsignedLong Flags, GlmUnsignedLong ProcessId ) { return (void*)-1; }
static inline int Module32First( void* Snapshot, SToolModuleEntry* Entry ) { return 0; }
static inline int Module32Next( void* Snapshot, SToolModuleEntry* Entry ) { return 0; }
static inline int CloseHandle( void* Handle ) { return 0; }
static inline GlmUnsignedLong GetCurrentProcessId() { return 0; }
#endif

GLM_API GlmUnsignedLong SYS_GetCurrentProcessModules( TDatArray<SSysModuleInfo>& Modules );

// The modules of a process added to Modules. (Stock 0x1006e760, called with the array in EDI: not hooked.)
static void AddProcessModules( TDatArray<SSysModuleInfo>& Modules, GlmUnsignedLong ProcessId )
{
	SOsVersionInfo Version;
	Version.dwOSVersionInfoSize = sizeof(SOsVersionInfo);
	if( !GetVersionExA( &Version ) )
		return;
	void* Snapshot = CreateToolhelp32Snapshot( 8 /*TH32CS_SNAPMODULE*/, ProcessId );
	if( Snapshot==(void*)-1 )
		return;
	SToolModuleEntry Entry;
	Entry.dwSize = sizeof(SToolModuleEntry);
	for( int More = Module32First( Snapshot, &Entry ); More; More = Module32Next( Snapshot, &Entry ) )
	{
		SSysModuleInfo& Module = Modules[Modules.Add( 1 )];
		Module.mName = Entry.szModule;
		Module.mBase = Entry.modBaseAddr;
		Module.mSize = Entry.modBaseSize;
		Entry.dwSize = sizeof(SToolModuleEntry);
	}
	CloseHandle( Snapshot );
}

// The modules of this process, in place of what Modules held; how many. (Stock 0x1006f080.)
GlmUnsignedLong SYS_GetCurrentProcessModules( TDatArray<SSysModuleInfo>& Modules )
{
	Modules.Remove( 0, Modules.mCount );
	Modules.Shrink();
	AddProcessModules( Modules, GetCurrentProcessId() );
	return Modules.mCount;
}
GLM_HOOK( 0x1006f080, SYS_GetCurrentProcessModules )

GLM_HOOK( 0x1006e6c0, TDatArray<SSysModuleInfo>::Remove )
GLM_HOOK( 0x1006e0d0, TDatArray<SSysModuleInfo>::Shrink )
GLM_HOOK( 0x1006e630, TDatArray<SSysModuleInfo>::Add )
GLM_HOOK( 0x1006e140, TDatArray<SSysModuleInfo>::AddUninitialized )

} // namespace GLM

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
