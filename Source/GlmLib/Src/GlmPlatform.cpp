/*=============================================================================
	GlmPlatform.cpp: what Golem needs from the system, natively (POSIX:
	Linux, Android, the web; MinGW-w64's C runtime on Windows). Declarations
	and the reasons: GlmPlatform.h. Not stock code: the stock DLL asks Win32
	and Visual C++'s C runtime for these, and the stock-ABI build still does
	(this file compiles to nothing there).

	Memory here is the C library's (malloc), never Golem's allocator: none of
	it is handed to Golem's objects.
=============================================================================*/

#include "GlmLib.h"

#if !U2_STOCK_ABI

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

namespace GLM
{

/*-----------------------------------------------------------------------------
	The clock.
-----------------------------------------------------------------------------*/

long long PLAT_ClockNanoseconds()
{
	timespec Now;
	clock_gettime( CLOCK_MONOTONIC, &Now );
	return (long long)Now.tv_sec * 1000000000LL + Now.tv_nsec;
}

/*-----------------------------------------------------------------------------
	File names.
-----------------------------------------------------------------------------*/

static bool PlatExists( const char* Name )
{
	struct stat Info;
	return stat( Name, &Info )==0;
}

// Copies Text to Result (Size bytes, always terminated).
static void PlatCopy( char* Result, const char* Text, GlmUnsignedLong Size )
{
	if( !Size )
		return;
	strncpy( Result, Text, Size-1 );
	Result[Size-1] = 0;
}

char* PLAT_FileName( const char* Name, char* Result, GlmUnsignedLong Size )
{
	char Path[1024];
	PlatCopy( Path, Name ? Name : "", sizeof(Path) );
	for( char* At = Path; *At; At++ )
		if( *At=='\\' )
			*At = '/';
	if( !Path[0] || PlatExists( Path ) )
	{
		PlatCopy( Result, Path, Size );
		return Result;
	}

	// Part by part: a part that is not there as written is looked for in its folder whatever its case.
	char Found[1024];
	char* Part = Path;
	if( Path[0]=='/' )
	{
		strcpy( Found, "/" );
		Part++;
	}
	else
		Found[0] = 0;
	bool Missing = false;
	while( *Part )
	{
		char* End = strchr( Part, '/' );
		if( End )
			*End = 0;
		size_t Length = strlen( Found );
		if( *Part )
		{
			char Try[1024];
			snprintf( Try, sizeof(Try), "%s%s", Found, Part );
			if( !Missing && strcmp( Part, "." )!=0 && strcmp( Part, ".." )!=0 && !PlatExists( Try ) )
			{
				DIR* Folder = opendir( Length ? Found : "." );
				const char* Match = 0;
				if( Folder )
				{
					while( dirent* Entry = readdir( Folder ) )
						if( strcasecmp( Entry->d_name, Part )==0 )
						{
							snprintf( Try, sizeof(Try), "%s%s", Found, Entry->d_name );
							Match = Entry->d_name;
							break;
						}
					closedir( Folder );
				}
				if( !Match )
					Missing = true;		// (the rest as written: a file about to be made, or nothing there)
			}
			snprintf( Found, sizeof(Found), "%s%s", Try, End ? "/" : "" );
		}
		else if( End )
			snprintf( Found + Length, sizeof(Found) - Length, "/" );		// (a doubled separator kept)
		if( !End )
			break;
		Part = End+1;
	}
	PlatCopy( Result, Found, Size );
	return Result;
}

FILE* PLAT_OpenFile( const char* Name, const char* Mode )
{
	char Path[1024];
	return fopen( PLAT_FileName( Name, Path, sizeof(Path) ), Mode );
}

int PLAT_ChangeFolder( const char* Path )
{
	char Folder[1024];
	return chdir( PLAT_FileName( Path, Folder, sizeof(Folder) ) );
}

// '/' made '\' (Golem's own names).
static char* PlatBackslashes( char* Name )
{
	for( char* At = Name; *At; At++ )
		if( *At=='/' )
			*At = '\\';
	return Name;
}

char* PLAT_CurrentFolder( char* Buffer, GlmUnsignedLong Size )
{
	if( !getcwd( Buffer, Size ) )
		return 0;
	return PlatBackslashes( Buffer );
}

// As Visual C++'s _fullpath: the name from the root, "." and ".." taken out; nothing looked up on the disk.
char* PLAT_FullPath( char* Buffer, const char* Name, GlmUnsignedLong Size )
{
#ifdef _WIN32
	// (Windows: the C runtime's own, with its drive letters.)
	if( !_fullpath( Buffer, Name && *Name ? Name : ".", Size ) )
		return 0;
	return PlatBackslashes( Buffer );
#else
	char Path[2048];
	if( !Name || !*Name )
		Name = ".";
	if( Name[0]=='/' || Name[0]=='\\' )
		PlatCopy( Path, Name, sizeof(Path) );
	else
	{
		char Current[1024];
		if( !getcwd( Current, sizeof(Current) ) )
			return 0;
		snprintf( Path, sizeof(Path), "%s/%s", Current, Name );
	}
	for( char* At = Path; *At; At++ )
		if( *At=='\\' )
			*At = '/';
	// The parts, with "." dropped and ".." taking the one before away.
	char* Parts[256];
	int Count = 0;
	for( char* Part = strtok( Path, "/" ); Part; Part = strtok( 0, "/" ) )
	{
		if( strcmp( Part, "." )==0 )
			continue;
		if( strcmp( Part, ".." )==0 )
		{
			if( Count )
				Count--;
			continue;
		}
		if( Count < 256 )
			Parts[Count++] = Part;
	}
	char Result[2048] = "";
	for( int i=0; i<Count; i++ )
	{
		size_t Length = strlen( Result );
		snprintf( Result + Length, sizeof(Result) - Length, "/%s", Parts[i] );
	}
	if( !Count )
		strcpy( Result, "/" );
	if( strlen( Result ) >= Size )
		return 0;
	strcpy( Buffer, Result );
	return PlatBackslashes( Buffer );
#endif
}

/*-----------------------------------------------------------------------------
	Finding files.
-----------------------------------------------------------------------------*/

// Whether Name matches Wild ('*' any characters, '?' one), whatever the case.
static bool PlatWildMatch( const char* Wild, const char* Name )
{
	if( !*Wild )
		return !*Name;
	if( *Wild=='*' )
		return PlatWildMatch( Wild+1, Name ) || (*Name && PlatWildMatch( Wild, Name+1 ));
	if( !*Name )
		return false;
	if( *Wild!='?' && tolower( (unsigned char)*Wild )!=tolower( (unsigned char)*Name ) )
		return false;
	return PlatWildMatch( Wild+1, Name+1 );
}

struct SPlatFind
{
	char**			mNames;
	bool*			mFolders;
	GlmUnsignedLong	mCount;
	GlmUnsignedLong	mNext;
};
enum { PLAT_MaxFinds = 32 };
static SPlatFind GPlatFinds[PLAT_MaxFinds];

static int PlatCompareNames( const void* A, const void* B )
{
	int Result = strcasecmp( *(char* const*)A, *(char* const*)B );
	return Result ? Result : strcmp( *(char* const*)A, *(char* const*)B );
}

static void PlatFindFree( SPlatFind& Find )
{
	for( GlmUnsignedLong i=0; i<Find.mCount; i++ )
		free( Find.mNames[i] );
	free( Find.mNames );
	free( Find.mFolders );
	Find.mNames = 0;
	Find.mFolders = 0;
	Find.mCount = Find.mNext = 0;
}

static bool PlatFindGive( GlmLong Handle, char* Name, GlmUnsignedLong NameSize, bool& Folder )
{
	SPlatFind& Find = GPlatFinds[Handle];
	if( Find.mNext >= Find.mCount )
		return false;
	PlatCopy( Name, Find.mNames[Find.mNext], NameSize );
	Folder = Find.mFolders[Find.mNext];
	Find.mNext++;
	return true;
}

GlmLong PLAT_FindFirst( const char* Pattern, char* Name, GlmUnsignedLong NameSize, bool& Folder )
{
	if( !Pattern )
		return -1;
	GlmLong Handle = 0;
	while( Handle<PLAT_MaxFinds && GPlatFinds[Handle].mNames )
		Handle++;
	if( Handle==PLAT_MaxFinds )
		return -1;

	// The folder and the pattern of names in it ("*.*" is every name, as Windows has it).
	char Path[1024], FolderName[1024];
	PlatCopy( Path, Pattern, sizeof(Path) );
	char* Slash = 0;
	for( char* At = Path; *At; At++ )
		if( *At=='\\' || *At=='/' )
			Slash = At;
	const char* Wild = Path;
	if( Slash )
	{
		*Slash = 0;
		PLAT_FileName( Path[0] ? Path : "/", FolderName, sizeof(FolderName) );
		Wild = Slash+1;
	}
	else
		strcpy( FolderName, "." );
	if( strcmp( Wild, "*.*" )==0 )
		Wild = "*";

	DIR* Folder2 = opendir( FolderName );
	if( !Folder2 )
		return -1;
	SPlatFind& Find = GPlatFinds[Handle];
	GlmUnsignedLong Alloc = 0;
	while( dirent* Entry = readdir( Folder2 ) )
	{
		if( !PlatWildMatch( Wild, Entry->d_name ) )
			continue;
		if( Find.mCount==Alloc )
		{
			Alloc = Alloc*2 + 16;
			Find.mNames = (char**)realloc( Find.mNames, Alloc*sizeof(char*) );
		}
		Find.mNames[Find.mCount++] = strdup( Entry->d_name );
	}
	closedir( Folder2 );
	if( !Find.mCount )
	{
		PlatFindFree( Find );
		return -1;
	}
	qsort( Find.mNames, Find.mCount, sizeof(char*), PlatCompareNames );
	Find.mFolders = (bool*)malloc( Find.mCount*sizeof(bool) );
	for( GlmUnsignedLong i=0; i<Find.mCount; i++ )
	{
		char Full[2048];
		struct stat Info;
		snprintf( Full, sizeof(Full), "%s/%s", FolderName, Find.mNames[i] );
		Find.mFolders[i] = stat( Full, &Info )==0 && S_ISDIR( Info.st_mode );
	}
	PlatFindGive( Handle, Name, NameSize, Folder );
	return Handle;
}

bool PLAT_FindNext( GlmLong Handle, char* Name, GlmUnsignedLong NameSize, bool& Folder )
{
	if( Handle<0 || Handle>=PLAT_MaxFinds || !GPlatFinds[Handle].mNames )
		return false;
	return PlatFindGive( Handle, Name, NameSize, Folder );
}

void PLAT_FindClose( GlmLong Handle )
{
	if( Handle>=0 && Handle<PLAT_MaxFinds )
		PlatFindFree( GPlatFinds[Handle] );
}

/*-----------------------------------------------------------------------------
	.ini files.
-----------------------------------------------------------------------------*/

// Text without the spaces (and tabs, line ends) around it, in place.
static char* PlatTrim( char* Text )
{
	while( *Text==' ' || *Text=='\t' )
		Text++;
	char* End = Text + strlen( Text );
	while( End>Text && (End[-1]==' ' || End[-1]=='\t' || End[-1]=='\r' || End[-1]=='\n') )
		*--End = 0;
	return Text;
}

GlmUnsignedLong PLAT_ReadIniString( const char* Section, const char* Key, const char* Default, char* Result, GlmUnsignedLong Size, const char* File )
{
	if( !Result || !Size )
		return 0;
	const char* Value = Default ? Default : "";
	char Found[4096];
	FILE* In = Section && Key ? PLAT_OpenFile( File, "rb" ) : 0;
	if( In )
	{
		char Line[4096];
		bool InSection = false;
		while( fgets( Line, sizeof(Line), In ) )
		{
			char* Text = PlatTrim( Line );
			if( Text[0]=='[' )
			{
				char* Close = strchr( Text, ']' );
				if( Close )
					*Close = 0;
				InSection = strcasecmp( PlatTrim( Text+1 ), Section )==0;
				continue;
			}
			char* Equals = strchr( Text, '=' );
			if( !InSection || Text[0]==';' || !Equals )
				continue;
			*Equals = 0;
			if( strcasecmp( PlatTrim( Text ), Key )!=0 )
				continue;
			char* Data = PlatTrim( Equals+1 );
			size_t Length = strlen( Data );
			if( Length>=2 && (Data[0]=='"' || Data[0]=='\'') && Data[Length-1]==Data[0] )
			{
				Data[Length-1] = 0;
				Data++;
			}
			PlatCopy( Found, Data, sizeof(Found) );
			Value = Found;
			break;
		}
		fclose( In );
	}
	PlatCopy( Result, Value, Size );
	return (GlmUnsignedLong)strlen( Result );
}

} // namespace GLM

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
