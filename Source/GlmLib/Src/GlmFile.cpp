/*=============================================================================
	GlmFile.cpp: Golem's files (part 1 of the rewrite): files on disk and in
	memory behind the IFile interfaces (GlmCore.h), finding files, and the
	one-way hashes the .gem reader checks object data with. Written from the
	stock GlmLib.dll; each function names the stock function it is.

	A file class is written whole, constructor and every function: a disk
	file holds a FILE of the C runtime it was opened with (the stock DLL's is
	MSVCR70's, ours another), so no file object may be half ours and half
	the stock's. Our DISK_OpenFileRead makes ours, with our tables; the
	stock functions that use a stock-made object's FILE stay the stock's.

	The stock DLL has no names for these classes (no RTTI, no exports): the
	names are mine. Their layouts follow from the Visual C++ rules for a
	class with a virtual base that has a constructor (a vtordisp field
	before the base) and are checked below against the stock sizes.
=============================================================================*/

#include "GlmLib.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

// The C runtime's (msvcrt.dll's, as Visual C++ 7 declares them: 32-bit times).
struct SFindData
{
	unsigned		Attrib;
	GLM::GlmLong	TimeCreate, TimeAccess, TimeWrite;
	GLM::GlmUnsignedLong Size;
	char			Name[260];
};
#if U2_STOCK_ABI
extern "C"
{
	long __cdecl _findfirst( const char* Pattern, SFindData* Data );
	int __cdecl _findnext( long Handle, SFindData* Data );
	int __cdecl _findclose( long Handle );
	int __cdecl _chdir( const char* Path );
	int* __cdecl _errno();
}
#else
// The C runtime calls of this file, natively: names as Golem has them (backslashes, any case) through the platform
// layer (GlmPlatform.h). Only what the code below reads of a find is filled: the name and the folder bit (0x10).
#include <errno.h>
static inline long _findfirst( const char* Pattern, SFindData* Data )
{
	bool Folder = false;
	long Handle = GLM::PLAT_FindFirst( Pattern, Data->Name, sizeof(Data->Name), Folder );
	Data->Attrib = Folder ? 0x10 : 0;
	return Handle;
}
static inline int _findnext( long Handle, SFindData* Data )
{
	bool Folder = false;
	if( !GLM::PLAT_FindNext( Handle, Data->Name, sizeof(Data->Name), Folder ) )
		return -1;
	Data->Attrib = Folder ? 0x10 : 0;
	return 0;
}
static inline int _findclose( long Handle ) { GLM::PLAT_FindClose( Handle ); return 0; }
static inline int _chdir( const char* Path ) { return GLM::PLAT_ChangeFolder( Path ); }
#ifndef _WIN32	// (Windows: the C runtime's own, which errno reads)
static inline int* _errno() { return &errno; }
#endif
static inline FILE* GlmOpenFile( const char* Name, const char* Mode ) { return GLM::PLAT_OpenFile( Name, Mode ); }
#define fopen GlmOpenFile
#endif

namespace GLM
{

GLM_VAR( CDatString,	GDiskLastError,		0x1029a510 )	// (DISK_GetLastError's)
GLM_VAR( char[260],		GFindFilesPath,		0x1029a730 )	// FindInFolder's name being made

// IFile's own functions (GlmCore.h; stock table 0x1021a508): what a file object answers while it is being made.
GLM_HOOK_SYM( 0x100021c0, "?FileClose@IFile@GLM@@UAE_NXZ" )
GLM_HOOK_SYM( 0x100021d0, "?FileFlush@IFile@GLM@@UAE_NXZ" )
GLM_HOOK_SYM( 0x100021e0, "?FileSeek@IFile@GLM@@UAE_NK@Z" )
GLM_HOOK_SYM( 0x100021f0, "?FileSeekRelative@IFile@GLM@@UAE_NJ@Z" )
GLM_HOOK_SYM( 0x10002200, "?FileSeekFromEnd@IFile@GLM@@UAE_NK@Z" )
GLM_HOOK_SYM( 0x10002210, "?FileTell@IFile@GLM@@UAEKXZ" )
GLM_HOOK_SYM( 0x10002220, "?FileGetSize@IFile@GLM@@UAEKXZ" )
GLM_HOOK_SYM( 0x10002230, "?FileGetData@IFile@GLM@@UAEPAXXZ" )

/*-----------------------------------------------------------------------------
	A file on disk (stock table 0x1021ad44 reading, 0x1021ad40 writing,
	0x1021ad20 the base; 28 bytes).
-----------------------------------------------------------------------------*/

class CDiskFile : public IFileReadWrite
{
public:
	FILE*	mFile;		// 0x10

	CDiskFile( FILE* File );
	~CDiskFile();
	static void operator delete( void* Memory );

	// IFileRead. (Stock 0x10073170.)
	bool FileRead( void* Buffer, GlmUnsignedLong Size )
	{
		if( !Size )
			return true;
		return fread( Buffer, 1, Size, mFile )==Size;
	}
	// IFileWrite. (Stock 0x100731a0.)
	bool FileWrite( const void* Buffer, GlmUnsignedLong Size )
	{
		if( !Size )
			return true;
		return fwrite( Buffer, 1, Size, mFile )==Size;
	}
	// IFile.
	bool FileClose()									// (stock 0x10073330)
	{
		delete this;
		return true;
	}
	bool FileFlush()									// (stock 0x100731d0: nothing)
	{
		return true;
	}
	bool FileSeek( GlmUnsignedLong Position )				// (stock 0x100731f0)
	{
		return fseek( mFile, (GlmLong)Position, SEEK_SET )==0;
	}
	bool FileSeekRelative( GlmLong Offset )				// (stock 0x10073220)
	{
		return fseek( mFile, Offset, SEEK_CUR )==0;
	}
	bool FileSeekFromEnd( GlmUnsignedLong Offset )		// (stock 0x10073250: the offset as it is, to the C runtime)
	{
		return fseek( mFile, (GlmLong)Offset, SEEK_END )==0;
	}
	GlmUnsignedLong FileTell()							// (stock 0x10073280)
	{
		return (GlmUnsignedLong)ftell( mFile );
	}
	GlmUnsignedLong FileGetSize()							// (stock 0x100732a0, its body 0x100732b0)
	{
		GlmUnsignedLong Position = FileTell();
		FileSeekFromEnd( 0 );
		GlmUnsignedLong Size = FileTell();
		FileSeek( Position );
		return Size;
	}
	void* FileGetData()									// (stock 0x10073310)
	{
		return 0;
	}
};

// (Stock 0x100730d0.)
CDiskFile::CDiskFile( FILE* File )
:	mFile( File )
{
}
// (Stock 0x10073360.)
CDiskFile::~CDiskFile()
{
	fclose( mFile );
}
// (Stock 0x10072cd0.)
void CDiskFile::operator delete( void* Memory )
{
	MEM_GetAlloc()->MemFree( Memory );
}
// Hooked: only what does not touch the FILE. The stock constructor (0x100730d0), destructor (0x10073360) and the
// functions that use the FILE (0x10073170 FileRead, 0x100731a0 FileWrite, 0x10073330 FileClose, 0x100731f0,
// 0x10073220, 0x10073250 the seeks, 0x10073280 FileTell, 0x100732a0 FileGetSize) are reached only by objects the
// stock DISK_OpenFileRead/DISK_CreateFileWrite made, with a FILE of the stock C runtime: with ours hooked (group
// DISK_) there are none, and with ours not hooked these must stay the stock's (GLM_HOOKS may select either way).
GLM_HOOK_SYM( 0x10072cd0, "??3CDiskFile@GLM@@SAXPAX@Z" )
GLM_HOOK_SYM( 0x100731d0, "?FileFlush@CDiskFile@GLM@@$4PPPPPPPM@A@AE_NXZ" )
GLM_HOOK_SYM( 0x10073310, "?FileGetData@CDiskFile@GLM@@$4PPPPPPPM@A@AEPAXXZ" )

/*-----------------------------------------------------------------------------
	A file in memory the caller gives (stock tables 0x1021a64c, 0x1021a648,
	0x1021a628; 36 bytes). It cannot grow.
-----------------------------------------------------------------------------*/

class CMemFile : public IFileReadWrite
{
public:
	unsigned char*	mData;		// 0x10
	unsigned char*	mPos;		// 0x14
	GlmUnsignedLong	mSize;		// 0x18

	CMemFile( void* Data, GlmUnsignedLong Size );
	~CMemFile();
	static void operator delete( void* Memory );

	bool FileRead( void* Buffer, GlmUnsignedLong Size )			// (stock 0x100025c0)
	{
		if( !Size )
			return true;
		if( (GlmUnsignedLong)(mPos - mData) + Size > mSize )
			return false;
		memcpy( Buffer, mPos, Size );
		mPos += Size;
		return true;
	}
	bool FileWrite( const void* Buffer, GlmUnsignedLong Size )	// (stock 0x10002610)
	{
		if( !Size )
			return true;
		if( (GlmUnsignedLong)(mPos - mData) + Size > mSize )
			return false;
		memcpy( mPos, Buffer, Size );
		mPos += Size;
		return true;
	}
	bool FileClose()									// (stock 0x100039a0)
	{
		delete this;
		return true;
	}
	bool FileFlush()									// (stock 0x10002660)
	{
		return true;
	}
	bool FileSeek( GlmUnsignedLong Position )				// (stock 0x10002680)
	{
		if( Position > mSize )
			return false;
		mPos = mData + Position;
		return true;
	}
	bool FileSeekRelative( GlmLong Offset )				// (stock 0x100026b0)
	{
		return FileSeek( (GlmUnsignedLong)(mPos - mData) + Offset );
	}
	bool FileSeekFromEnd( GlmUnsignedLong Offset )		// (stock 0x100026f0)
	{
		return FileSeek( mSize - Offset );
	}
	GlmUnsignedLong FileTell()							// (stock 0x10002720)
	{
		return (GlmUnsignedLong)(mPos - mData);
	}
	GlmUnsignedLong FileGetSize()							// (stock 0x10002740)
	{
		return mSize;
	}
	void* FileGetData()									// (stock 0x10002760)
	{
		return mData;
	}
};

// (Stock 0x10002520.)
CMemFile::CMemFile( void* Data, GlmUnsignedLong Size )
:	mData( (unsigned char*)Data ), mPos( (unsigned char*)Data ), mSize( Size )
{
}
// (Stock 0x100039d0: nothing of its own.)
CMemFile::~CMemFile()
{
}
// (Stock 0x100027f0.)
void CMemFile::operator delete( void* Memory )
{
	MEM_GetAlloc()->MemFree( Memory );
}
GLM_HOOK_SYM( 0x10002520, "??0CMemFile@GLM@@QAE@PAXK@Z" )
GLM_HOOK_SYM( 0x100039d0, "??1CMemFile@GLM@@QAE@XZ" )
GLM_HOOK_SYM( 0x100027f0, "??3CMemFile@GLM@@SAXPAX@Z" )
GLM_HOOK_SYM( 0x100025c0, "?FileRead@CMemFile@GLM@@UAE_NPAXK@Z" )
GLM_HOOK_SYM( 0x10002610, "?FileWrite@CMemFile@GLM@@UAE_NPBXK@Z" )
GLM_HOOK_SYM( 0x100039a0, "?FileClose@CMemFile@GLM@@$4PPPPPPPM@A@AE_NXZ" )
GLM_HOOK_SYM( 0x10002660, "?FileFlush@CMemFile@GLM@@$4PPPPPPPM@A@AE_NXZ" )
GLM_HOOK_SYM( 0x10002680, "?FileSeek@CMemFile@GLM@@$4PPPPPPPM@A@AE_NK@Z" )
GLM_HOOK_SYM( 0x100026b0, "?FileSeekRelative@CMemFile@GLM@@$4PPPPPPPM@A@AE_NJ@Z" )
GLM_HOOK_SYM( 0x100026f0, "?FileSeekFromEnd@CMemFile@GLM@@$4PPPPPPPM@A@AE_NK@Z" )
GLM_HOOK_SYM( 0x10002720, "?FileTell@CMemFile@GLM@@$4PPPPPPPM@A@AEKXZ" )
GLM_HOOK_SYM( 0x10002740, "?FileGetSize@CMemFile@GLM@@$4PPPPPPPM@A@AEKXZ" )
GLM_HOOK_SYM( 0x10002760, "?FileGetData@CMemFile@GLM@@$4PPPPPPPM@A@AEPAXXZ" )

/*-----------------------------------------------------------------------------
	A file in memory of its own, that grows as it is written (stock tables
	0x1021a684, 0x1021a680, 0x1021a660; 44 bytes).
-----------------------------------------------------------------------------*/

class CMemGrowingFile : public IFileReadWrite
{
public:
	TDatArray<unsigned char>	mData;	// 0x10
	GlmUnsignedLong				mPos;	// 0x20

	CMemGrowingFile();
	~CMemGrowingFile();
	static void operator delete( void* Memory );

	bool FileRead( void* Buffer, GlmUnsignedLong Size )			// (stock 0x10003ba0)
	{
		if( !Size )
			return true;
		if( mPos + Size > mData.mCount )
			return false;
		memcpy( Buffer, mData.mData + mPos, Size );
		mPos += Size;
		return true;
	}
	bool FileWrite( const void* Buffer, GlmUnsignedLong Size )	// (stock 0x10003c90)
	{
		if( Size )
		{
			if( mPos + Size > mData.mCount )
				mData.AddUninitialized( mPos - mData.mCount + Size );
			memcpy( mData.mData + mPos, Buffer, Size );
			mPos += Size;
		}
		return true;
	}
	bool FileClose()									// (stock 0x10003e20)
	{
		delete this;
		return true;
	}
	bool FileFlush()									// (stock 0x10003b30)
	{
		return true;
	}
	bool FileSeek( GlmUnsignedLong Position )				// (stock 0x10003bf0)
	{
		if( Position > mData.mCount )
			return false;
		mPos = Position;
		return true;
	}
	bool FileSeekRelative( GlmLong Offset )				// (stock 0x10003b50)
	{
		return FileSeek( mPos + Offset );
	}
	bool FileSeekFromEnd( GlmUnsignedLong Offset )		// (stock 0x10003c20)
	{
		return FileSeek( mData.mCount - Offset );
	}
	GlmUnsignedLong FileTell()							// (stock 0x10003b80)
	{
		return mPos;
	}
	GlmUnsignedLong FileGetSize()							// (stock 0x10003c50)
	{
		return mData.mCount;
	}
	void* FileGetData()									// (stock 0x10003c70)
	{
		return mData.mCount ? mData.mData : 0;
	}
};

// (Stock 0x10003a80.)
CMemGrowingFile::CMemGrowingFile()
:	mPos( 0 )
{
}
// (Stock 0x10003e50: the array's destructor, 0x10003a00.)
CMemGrowingFile::~CMemGrowingFile()
{
}
// (Stock 0x10002830.)
void CMemGrowingFile::operator delete( void* Memory )
{
	MEM_GetAlloc()->MemFree( Memory );
}
GLM_HOOK_SYM( 0x10003a80, "??0CMemGrowingFile@GLM@@QAE@XZ" )
GLM_HOOK_SYM( 0x10003e50, "??1CMemGrowingFile@GLM@@QAE@XZ" )
GLM_HOOK_SYM( 0x10002830, "??3CMemGrowingFile@GLM@@SAXPAX@Z" )
GLM_HOOK_SYM( 0x10003ba0, "?FileRead@CMemGrowingFile@GLM@@UAE_NPAXK@Z" )
GLM_HOOK_SYM( 0x10003c90, "?FileWrite@CMemGrowingFile@GLM@@UAE_NPBXK@Z" )
GLM_HOOK_SYM( 0x10003e20, "?FileClose@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AE_NXZ" )
GLM_HOOK_SYM( 0x10003b30, "?FileFlush@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AE_NXZ" )
GLM_HOOK_SYM( 0x10003bf0, "?FileSeek@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AE_NK@Z" )
GLM_HOOK_SYM( 0x10003b50, "?FileSeekRelative@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AE_NJ@Z" )
GLM_HOOK_SYM( 0x10003c20, "?FileSeekFromEnd@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AE_NK@Z" )
GLM_HOOK_SYM( 0x10003b80, "?FileTell@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AEKXZ" )
GLM_HOOK_SYM( 0x10003c50, "?FileGetSize@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AEKXZ" )
GLM_HOOK_SYM( 0x10003c70, "?FileGetData@CMemGrowingFile@GLM@@$4PPPPPPPM@A@AEPAXXZ" )

GLM_LAYOUT( sizeof(CDiskFile)==0x1c && sizeof(CMemFile)==0x24 && sizeof(CMemGrowingFile)==0x2c );
GLM_LAYOUT( sizeof(IFileReadWrite)==0x14 && sizeof(IFileRead)==0xc );

/*-----------------------------------------------------------------------------
	Making files.
-----------------------------------------------------------------------------*/

//
// A file to read from disk, or nothing. (Stock 0x100733a0.)
//
IFileRead* DISK_OpenFileRead( const char* Name )
{
	if( !Name )
		return 0;
	FILE* File = fopen( Name, "rb" );
	if( File )
	{
		void* Memory = MEM_GetAlloc()->MemMalloc( sizeof(CDiskFile) );
		if( Memory )
			return ::new( Memory, GlmPlacement ) CDiskFile( File );
	}
	return 0;
}
GLM_HOOK( 0x100733a0, DISK_OpenFileRead )

//
// A new file on disk to write, or nothing. (Stock 0x100733e0.)
//
IFileWrite* DISK_CreateFileWrite( const char* Name )
{
	if( !Name )
		return 0;
	FILE* File = fopen( Name, "wb" );
	if( File )
	{
		void* Memory = MEM_GetAlloc()->MemMalloc( sizeof(CDiskFile) );
		if( Memory )
			return ::new( Memory, GlmPlacement ) CDiskFile( File );
	}
	return 0;
}
GLM_HOOK( 0x100733e0, DISK_CreateFileWrite )

//
// A file over Size bytes at Memory; with no memory given, an empty file that grows as it is written.
// (Stock 0x10003d80.)
//
IFileReadWrite* MEM_CreateMemoryFile( void* Memory, GlmUnsignedLong Size )
{
	if( !Memory )
	{
		void* Object = MEM_GetAlloc()->MemMalloc( sizeof(CMemGrowingFile) );
		if( Object )
			return ::new( Object, GlmPlacement ) CMemGrowingFile;
	}
	else if( Size )
	{
		void* Object = MEM_GetAlloc()->MemMalloc( sizeof(CMemFile) );
		if( Object )
			return ::new( Object, GlmPlacement ) CMemFile( Memory, Size );
	}
	return 0;
}
GLM_HOOK( 0x10003d80, MEM_CreateMemoryFile )

/*-----------------------------------------------------------------------------
	One-way hashes (MEM_OneWayHash): every object of a .gem file carries the
	MD5 of its data, which RGemObject::GemObjGetData checks when it loads it.
-----------------------------------------------------------------------------*/

// (Declared here: part 2 has the same in GlmGemPrivate.h, without the second kind.)
enum EMemOneWayHash { MEMHASH_MD5 = 1, MEMHASH_Sum = 2 };
GLM_API bool MEM_OneWayHash( EMemOneWayHash Kind, void* Data, GlmUnsignedLong Size, TDatArray<unsigned char>& Result );

// MD5 (RFC 1321). The stock pads in buffers of its own (0x10276300, 0x10276380); the result is the same.
static inline GlmUnsignedLong Md5Rotate( GlmUnsignedLong X, int N ) { return (X << N) | (X >> (32-N)); }
static void Md5Block( GlmUnsignedLong State[4], const unsigned char* Block )
{
	static const GlmUnsignedLong K[64] =
	{
		0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
		0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
		0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
		0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
		0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
		0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
		0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
		0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
	};
	static const int R[64] =
	{
		7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
		5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20,
		4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
		6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
	};
	GlmUnsignedLong X[16];
	for( int i=0; i<16; i++ )
		X[i] = Block[i*4] | (Block[i*4+1] << 8) | (Block[i*4+2] << 16) | ((GlmUnsignedLong)Block[i*4+3] << 24);
	GlmUnsignedLong A = State[0], B = State[1], C = State[2], D = State[3];
	for( int i=0; i<64; i++ )
	{
		GlmUnsignedLong F;
		int G;
		if( i<16 )		{ F = (B & C) | (~B & D);	G = i; }
		else if( i<32 )	{ F = (D & B) | (~D & C);	G = (5*i + 1) & 15; }
		else if( i<48 )	{ F = B ^ C ^ D;			G = (3*i + 5) & 15; }
		else			{ F = C ^ (B | ~D);			G = (7*i) & 15; }
		GlmUnsignedLong T = D;
		D = C;
		C = B;
		B = B + Md5Rotate( A + F + K[i] + X[G], R[i] );
		A = T;
	}
	State[0] += A;
	State[1] += B;
	State[2] += C;
	State[3] += D;
}

// The 16-byte MD5 of Size bytes at Data. (Stock 0x10002990.)
static bool Md5( void* Data, GlmUnsignedLong Size, TDatArray<unsigned char>& Result )
{
	if( !Data )
		return false;
	GlmUnsignedLong State[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	const unsigned char* At = (const unsigned char*)Data;
	GlmUnsignedLong Blocks = Size >> 6;
	for( GlmUnsignedLong i=0; i<Blocks; i++ )
		Md5Block( State, At + i*64 );
	// The rest, the bit 0x80, zeros, and the length in bits: one block or two.
	unsigned char Tail[128];
	GlmUnsignedLong Rest = Size & 0x3f;
	memset( Tail, 0, sizeof(Tail) );
	memcpy( Tail, At + Blocks*64, Rest );
	Tail[Rest] = 0x80;
	GlmUnsignedLong TailSize = Rest < 56 ? 64 : 128;
	GlmUnsignedLong Low = Size << 3, High = Size >> 29;
	for( int i=0; i<4; i++ )
	{
		Tail[TailSize-8+i] = (unsigned char)(Low >> (8*i));
		Tail[TailSize-4+i] = (unsigned char)(High >> (8*i));
	}
	for( GlmUnsignedLong i=0; i<TailSize; i+=64 )
		Md5Block( State, Tail + i );
	Result.SetCountExact( 16 );
	for( int i=0; i<4; i++ )
		*(GlmUnsignedLong*)&Result[i*4] = State[i];
	return true;
}
GLM_HOOK( 0x10002990, Md5 )

// (Stock 0x10003920. Type 2, inline there (0x100038a0, registers for arguments): the sum of the bytes, 4 bytes.)
bool MEM_OneWayHash( EMemOneWayHash Type, void* Data, GlmUnsignedLong Size, TDatArray<unsigned char>& Result )
{
	if( Type==MEMHASH_MD5 )
		return Md5( Data, Size, Result );
	if( Type!=MEMHASH_Sum )
		return false;
	if( !Data )
		return false;
	GlmUnsignedLong Sum = 0;
	for( GlmUnsignedLong i=0; i<Size; i++ )
		Sum += ((unsigned char*)Data)[i];
	Result.SetCountExact( 4 );
	*(GlmUnsignedLong*)Result.mData = Sum;
	return true;
}
GLM_HOOK( 0x10003920, MEM_OneWayHash )

/*-----------------------------------------------------------------------------
	Folders and names.
-----------------------------------------------------------------------------*/

// (Stock 0x10073590. Why it failed is kept for DISK_GetLastError.)
bool DISK_SetCurrentFolder( const char* Path )
{
	if( _chdir( Path )==0 )
		return true;
	if( *_errno()==2 /*ENOENT*/ )
		GDiskLastError() = "Invalid path";
	else
		GDiskLastError() = "Unknown error";
	return false;
}
GLM_HOOK( 0x10073590, DISK_SetCurrentFolder )

//
// Whether Name matches the wild card pattern Wild ('*' any characters, '?' one), whatever the case.
// (Stock 0x10004190.)
//
static bool WildMatch( const char* Wild, const char* Name )
{
	if( !*Wild )
		return *Name==0;
	if( *Wild=='*' )
	{
		if( WildMatch( Wild+1, Name ) )
			return true;
		if( !*Name )
			return false;
		return WildMatch( Wild, Name+1 );
	}
	if( *Wild=='?' )
	{
		if( !*Name )
			return false;
		return WildMatch( Wild+1, Name+1 );
	}
	return tolower( *Wild )==tolower( *Name ) && WildMatch( Wild+1, Name+1 );
}
GLM_HOOK( 0x10004190, WildMatch )

//
// Whether a file name matches a wild card pattern; a name without an extension is given a dot, so that "*.*"
// matches it. (Stock 0x100046b0.)
//
bool STR_FileWild( const char* Wild, const char* Name )
{
	if( !Wild || !Name )
		return false;
	char Buffer[256];
	strcpy( Buffer, Name );
	if( !strchr( Buffer, '.' ) )
		strcat( Buffer, "." );
	return WildMatch( Wild, Buffer );
}
GLM_HOOK( 0x100046b0, STR_FileWild )

//
// The files (or with Folders the folders) Pattern matches, each with the folder of the pattern in front, added to
// Files; whether there was one. (Stock 0x10073760.)
//
static bool FindInFolder( const char* Pattern, TDatArray<CDatString>& Files, bool Folders )
{
	bool Found = false;
	SFindData Data;
	GlmLong Handle = _findfirst( Pattern, &Data );
	if( Handle!=-1 )
	{
		do
		{
			if( ((Data.Attrib >> 4) & 1)==(unsigned)Folders && _stricmp( Data.Name, "." )!=0 && _stricmp( Data.Name, ".." )!=0 )
			{
				strcpy( GFindFilesPath(), STR_FilePath( Pattern, true ) );
				strcat( GFindFilesPath(), Data.Name );
				Files[Files.Add( 1 )] = GFindFilesPath();
				Found = true;
			}
		}
		while( _findnext( Handle, &Data )!=-1 );
		_findclose( Handle );
	}
	return Found;
}
GLM_HOOK( 0x10073760, FindInFolder )

//
// The same in the pattern's folder and every folder below it. (Stock 0x10074340.)
//
static void FindInFolders( const char* Pattern, TDatArray<CDatString>& Files, bool Folders )
{
	FindInFolder( Pattern, Files, Folders );
	char All[264];
	sprintf( All, "%s*.*", STR_FilePath( Pattern, true ) );
	TDatArray<CDatString> Below;
	FindInFolder( All, Below, true );
	for( GlmUnsignedLong i=0; i<Below.mCount; i++ )
	{
		Below[i].Appendf( (char*)"\\%s", STR_FileRoot( Pattern, false ) );
		FindInFolders( *Below[i], Files, Folders );
	}
}
GLM_HOOK( 0x10074340, FindInFolders )

//
// The files (or folders) a pattern ("..\Meshes\*.gem") matches, in its folder or with Recursive in the folders
// below too: Files is emptied first. Whether there is one. (Stock 0x100745f0.)
//
bool DISK_FindFiles( const char* Pattern, TDatArray<CDatString>& Files, bool Folders, bool Recursive )
{
	if( !Pattern )
		return false;
	Files.Remove( 0, Files.mCount );
	Files.Shrink();
	if( !Recursive )
		return FindInFolder( Pattern, Files, Folders );
	FindInFolders( Pattern, Files, Folders );
	return Files.mCount!=0;
}
GLM_HOOK( 0x100745f0, DISK_FindFiles )

/*-----------------------------------------------------------------------------
	The out-of-line array functions of the stock code for the arrays above.
-----------------------------------------------------------------------------*/

template TDatArray<unsigned char>::TDatArray( GlmUnsignedLong );
template TDatArray<unsigned char>::~TDatArray();
template unsigned char& TDatArray<unsigned char>::operator[]( GlmUnsignedLong );
template TDatArray<CDatString>::TDatArray( GlmUnsignedLong );
template TDatArray<CDatString>::~TDatArray();
GLM_HOOK_SYM( 0x10002850, "??0?$TDatArray@E@GLM@@QAE@K@Z" )
GLM_HOOK_SYM( 0x10003a00, "??1?$TDatArray@E@GLM@@QAE@XZ" )
GLM_HOOK( 0x10002920, TDatArray<unsigned char>::Shrink )
GLM_HOOK( 0x10003cf0, TDatArray<unsigned char>::AddUninitialized )
GLM_HOOK( 0x100028a0, TDatArray<unsigned char>::SetCountExact )
GLM_HOOK_SYM( 0x10002280, "??A?$TDatArray@E@GLM@@QAEAAEK@Z" )
GLM_HOOK_SYM( 0x100735e0, "??0?$TDatArray@VCDatString@GLM@@@GLM@@QAE@K@Z" )
GLM_HOOK_SYM( 0x10073c70, "??1?$TDatArray@VCDatString@GLM@@@GLM@@QAE@XZ" )
GLM_HOOK( 0x10072fb0, TDatArray<CDatString>::AddUninitialized )
GLM_HOOK( 0x10073670, TDatArray<CDatString>::Add )
GLM_HOOK( 0x10073a40, TDatArray<CDatString>::Remove )
GLM_HOOK( 0x10072f40, TDatArray<CDatString>::Shrink )

} // namespace GLM

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
