/*=============================================================================
	GlmLog.cpp: Golem's log and clock (part 1 of the rewrite). Written from
	the stock GlmLib.dll; each function names the stock function it is.
=============================================================================*/

#include "GlmLib.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#if U2_STOCK_ABI
extern "C"
{
	__declspec(dllimport) int __stdcall MessageBoxA( void* Window, const char* Text, const char* Caption, unsigned int Type );
	__declspec(dllimport) int __stdcall QueryPerformanceFrequency( long long* Frequency );
	__declspec(dllimport) int __stdcall QueryPerformanceCounter( long long* Count );
	__declspec(dllimport) unsigned long __stdcall timeGetTime();
}
#else
// The Win32 calls of this file, natively: no message boxes (an alert line has gone to the log's targets already,
// and the engine starts the log without the alert flag); the clock is the monotonic one, in nanoseconds.
static inline int MessageBoxA( void* Window, const char* Text, const char* Caption, unsigned int Type ) { return 0; }
static inline int QueryPerformanceFrequency( long long* Frequency ) { *Frequency = 1000000000LL; return 1; }
static inline int QueryPerformanceCounter( long long* Count ) { *Count = GLM::PLAT_ClockNanoseconds(); return 1; }
static inline GLM::GlmUnsignedLong timeGetTime() { return (GLM::GlmUnsignedLong)(GLM::PLAT_ClockNanoseconds() / 1000000); }
#endif

namespace GLM
{

/*-----------------------------------------------------------------------------
	The log: lines go to up to 32 targets, and the last 256 are kept.
-----------------------------------------------------------------------------*/

// (ILogTarget, ELogLevel, the line flags, LOG_Init, LOG_SetLevel, LOG_Write, LOG_Shutdown, LOG_AddTarget: GlmCore.h.)

GLM_VAR( char,				GLogRecentWrapped,	0x10280bf0 )
GLM_VAR( GlmUnsignedLong,		GLogFlags,			0x10280bf4 )
GLM_VAR( ILogTarget*[32],	GLogTargets,		0x10280bf8 )
GLM_VAR( char[256][256],	GLogRecent,			0x10280c78 )
GLM_VAR( int,				GLogLevel,			0x10290c78 )
GLM_VAR( GlmUnsignedLong,		GLogRecentIndex,	0x10290c7c )
GLM_VAR( char,				GLogInitialized,	0x10290c80 )
GLM_VAR( char[16384],		GLogLine,			0x10290c88 )

// (Stock 0x1006c440.)
void LOG_SetLevel( ELogLevel Level, GlmUnsignedLong Flags )
{
	GLogLevel() = Level;
	GLogFlags() = Flags;
}
GLM_HOOK( 0x1006c440, LOG_SetLevel )

// (Stock 0x1006ca40.)
void LOG_Init( ELogLevel Level, GlmUnsignedLong Flags )
{
	if( !GLogInitialized() )
	{
		for( int i=0; i<32; i++ )
			GLogTargets()[i] = 0;
		GLogRecentIndex() = 0;
		GLogRecentWrapped() = 0;
		LOG_SetLevel( Level, Flags );
		GLogInitialized() = 1;
	}
}
GLM_HOOK( 0x1006ca40, LOG_Init )

// (Stock 0x1006c2e0.)
void LOG_Shutdown()
{
	if( GLogInitialized() )
	{
		for( int i=0; i<32; i++ )
			if( GLogTargets()[i] )
				GLogTargets()[i]->LogClose();
		GLogInitialized() = 0;
	}
}
GLM_HOOK( 0x1006c2e0, LOG_Shutdown )

//
// Adds a target in the first free place; its number (from 1), or 0 when all 32 are taken. (Stock 0x1006c320.)
//
GlmUnsignedLong LOG_AddTarget( ILogTarget* Target )
{
	GlmUnsignedLong i = 0;
	while( i<32 && GLogTargets()[i] )
		i++;
	if( i==32 )
		return 0;
	GLogTargets()[i] = Target;
	if( Target )
		Target->LogOpen();
	return i+1;
}
GLM_HOOK( 0x1006c320, LOG_AddTarget )

// Keeps a line among the last 256 (255 characters of it). (Stock 0x1006c280.)
static void LogRemember( const char* Line )
{
	if( !Line )
		GLogRecent()[GLogRecentIndex()][0] = 0;
	else
		strncpy( GLogRecent()[GLogRecentIndex()], Line, 0xff );
	if( ++GLogRecentIndex()==0x100 )
	{
		GLogRecentIndex() = 0;
		GLogRecentWrapped() = 1;
	}
}

//
// One line to the log: "[Log] text", to every target. (Stock 0x1006c460.)
//
void LOG_Write( ELogLevel Level, GlmUnsignedLong Flags, const char* Text )
{
	if( (int)Level > GLogLevel() || ((Flags & LOGFLAG_Dev) && !(GLogFlags() & LOGFLAG_Dev)) )
		return;
	if( !Text )
		Text = "";
	char* Line = GLogLine();
	if( !((GLogFlags() | Flags) & LOGFLAG_NoPrefix) || (int)Level < 2 )
	{
		switch( Level )
		{
			case LOGLEVEL_Error:	strcpy( Line, "[Error]" );		break;
			case LOGLEVEL_Warning:	strcpy( Line, "[Warning]" );	break;
			case LOGLEVEL_Log:		strcpy( Line, "[Log]" );		break;
			case LOGLEVEL_Verbose:	strcpy( Line, "[Verbose]" );	break;
			case LOGLEVEL_Debug:	strcpy( Line, "[Debug]" );		break;
			default:				strcpy( Line, "[?]" );			break;
		}
		if( Flags & LOGFLAG_Dev )
			strcat( Line, "[Dev]" );
		strcat( Line, " " );
	}
	else
		Line[0] = 0;
	strcat( Line, Text );
	strcat( Line, "\n" );
	for( int i=0; i<32; i++ )
		if( GLogTargets()[i] )
			GLogTargets()[i]->LogWrite( Line );
	LogRemember( Line );
	if( (Flags & LOGFLAG_Alert) && (GLogFlags() & LOGFLAG_Alert) )
	{
		char Title[256];
		sprintf( Title, "%s - Alert", LIB_GetAppName( true ) );
		MessageBoxA( 0, Line, Title, 0 );
	}
}
GLM_HOOK( 0x1006c460, LOG_Write )

// (The two below format in a buffer of their own where the stock uses STR_Va's shared one: va_list is the
// portable way to the arguments, and the text is used at once.)
// (Stock 0x1006c740: a warning, with the alert flag.)
void LOG_Warnf( char* Fmt, ... )
{
	static char Buffer[5120];
	char* Text = 0;
	if( Fmt )
	{
		va_list Args;
		va_start( Args, Fmt );
		vsprintf( Buffer, Fmt, Args );
		va_end( Args );
		Text = Buffer;
	}
	LOG_Write( LOGLEVEL_Warning, LOGFLAG_Alert, Text );
}
GLM_HOOK( 0x1006c740, LOG_Warnf )

// (Stock 0x1006c760.)
void LOG_Logf( char* Fmt, ... )
{
	static char Buffer[5120];
	char* Text = 0;
	if( Fmt )
	{
		va_list Args;
		va_start( Args, Fmt );
		vsprintf( Buffer, Fmt, Args );
		va_end( Args );
		Text = Buffer;
	}
	LOG_Write( LOGLEVEL_Log, 0, Text );
}
GLM_HOOK( 0x1006c760, LOG_Logf )

/*-----------------------------------------------------------------------------
	The clock.
-----------------------------------------------------------------------------*/

// (TIME_Init, TIME_Shutdown, TIME_GetTimeRaw: GlmCore.h.)

GLM_VAR( long long,		GTimeFrequency,		0x10294c90 )
GLM_VAR( GlmUnsignedLong,	GTimeStartMs,		0x10294c98 )
GLM_VAR( float,			GTimeBase,			0x10294c9c )	// (TIME_Reset's)
GLM_VAR( double,		GTimeSecondsPerTick, 0x10294ca0 )
GLM_VAR( long long,		GTimeStart,			0x10294cb0 )
GLM_VAR( char,			GTimeIsPerformance,	0x10294cb8 )

// (Stock 0x1006cb00.)
void TIME_Init()
{
	if( !QueryPerformanceFrequency( &GTimeFrequency() ) )
	{
		GTimeStartMs() = timeGetTime();
		GTimeSecondsPerTick() = 0.001;
		GTimeIsPerformance() = 0;
		return;
	}
	QueryPerformanceCounter( &GTimeStart() );
	GTimeIsPerformance() = 1;
	GTimeSecondsPerTick() = 1.0 / (double)GTimeFrequency();
}
GLM_HOOK( 0x1006cb00, TIME_Init )

// Seconds since TIME_Init. (Stock 0x1006ca90.)
static long double TimeNow()
{
	if( GTimeIsPerformance() )
	{
		long long Now;
		QueryPerformanceCounter( &Now );
		return (long double)(Now - GTimeStart()) * GTimeSecondsPerTick();
	}
	int Ms = (int)(timeGetTime() - GTimeStartMs());
	long double Value = Ms;
	if( Ms < 0 )
		Value += 4294967296.0;
	return Value * GTimeSecondsPerTick();
}
GLM_HOOK( 0x1006ca90, TimeNow )

// (Stock 0x1006cba0.)
float TIME_GetTimeRaw()
{
	return (float)(TimeNow() - GTimeBase());
}
GLM_HOOK( 0x1006cba0, TIME_GetTimeRaw )

// (Stock 0x1006cb60: nothing.)
void TIME_Shutdown()
{
}
GLM_HOOK( 0x1006cb60, TIME_Shutdown )

} // namespace GLM

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
