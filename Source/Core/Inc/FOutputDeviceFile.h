/*=============================================================================
	FOutputDeviceFile.h: ANSI file output device.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#if defined(__ANDROID__)
#include <android/log.h>	// every line to logcat as well (WriteLogcat)
#endif

//
// ANSI file output device.
//
class FOutputDeviceFile : public FOutputDevice
{
public:
	FOutputDeviceFile()
	: LogAr( NULL )
	, Opened( 0 )
	, Dead( 0 )
	{
		Filename[0]=0;
	}
	~FOutputDeviceFile()
	{
		if( LogAr )
		{
			Logf( NAME_Log, TEXT("Log file closed, %s"), appTimestamp() );
			delete LogAr;
			LogAr = NULL;

			// Copy crash log to file server
			if( GCrashLogFilename[0] != 0 )
			{
				GFileManager->Copy( GCrashLogFilename, TEXT("u2xmp.log"), 0, 0, 0, 0 );
			}
		}
	}
	void Flush()
	{
		if( LogAr )
			LogAr->Flush();
	}
	void Serialize( const TCHAR* Data, enum EName Event )
	{
		static UBOOL Entry=0;
		if( !GIsCriticalError || Entry )
		{
			if( !FName::SafeSuppressed(Event) )
			{
				if( !LogAr && !Dead )
				{
					// Make log filename.
					if( !Filename[0] )
					{
                        // engine-ut2004 2.33: the base-dir prefix belongs to the Windows FILE MANAGER; a MinGW build
                        // uses FFileManagerUnix, which resolves relative paths itself.
                        #if WIN32 && defined(_MSC_VER)
                        // Unix systems handle this in FFileManager* classes. --ryan.
						appStrcpy( Filename, appBaseDir() );
                        #endif

						if
						(	!Parse(appCmdLine(), TEXT("LOG="), Filename+appStrlen(Filename), ARRAY_COUNT(Filename)-appStrlen(Filename) )
						&&	!Parse(appCmdLine(), TEXT("ABSLOG="), Filename, ARRAY_COUNT(Filename) ) )
						{
							appStrcat( Filename, appPackage() );
							appStrcat( Filename, TEXT(".log") );
						}
					}

					// Open log file.
					LogAr = GFileManager->CreateFileWriter( Filename, FILEWRITE_AllowRead|FILEWRITE_Unbuffered|(Opened?FILEWRITE_Append:0));
					if( LogAr )
					{
						Opened = 1;
#if UNICODE && !FORCE_ANSI_LOG
                        #if __LINUX__
                        if (GUnicodeOS) {
                        #endif
						_WORD UnicodeBOM = UNICODE_BOM;
						LogAr->Serialize( &UnicodeBOM, 2 );
                        #if __LINUX__
                        }
                        #endif
#endif
						Logf( NAME_Log, TEXT("Log file open, %s"), appTimestamp() );
					}
					else Dead = 1;
				}
				if( LogAr && Event!=NAME_Title )
				{
#if ((FORCE_ANSI_LOG && UNICODE) || (__LINUX__))
                    #if __LINUX__
                    if (!GUnicodeOS) {
                    #endif

					TCHAR Ch[1024];
					ANSICHAR ACh[1024];
					appSprintf( Ch, TEXT("%s: %s%s"), FName::SafeString(Event), Data, LINE_TERMINATOR );
					INT i;
					for( i=0; Ch[i]; i++ )
						ACh[i] = ToAnsi(Ch[i] );
					ACh[i] = 0;
					LogAr->Serialize( ACh, i );

                    #if __LINUX__
                    } else {
					WriteRaw( FName::SafeString(Event) );
					WriteRaw( TEXT(": ") );
					WriteRaw( Data );
					WriteRaw( LINE_TERMINATOR );
                    }
                    #endif
#else
					WriteRaw( FName::SafeString(Event) );
					WriteRaw( TEXT(": ") );
					WriteRaw( Data );
					WriteRaw( LINE_TERMINATOR );
#endif
#ifdef _DEBUG
#if _MSC_VER
					TCHAR Temp[1024];
					appSprintf( Temp, TEXT("%s: %s%s"), FName::SafeString(Event), Data, LINE_TERMINATOR );
					OutputDebugString(Temp);
#endif
#endif
				}
#if defined(__ANDROID__)
				if( Event!=NAME_Title )
					WriteLogcat( FName::SafeString(Event), Data );
#elif defined(__EMSCRIPTEN__)
				// The web: every line to stdout too, which the page shows in its console.
				if( Event!=NAME_Title )
				{
					fputs( FName::SafeString(Event), stdout );
					fputs( ": ", stdout );
					fputs( Data, stdout );
					fputc( '\n', stdout );
					fflush( stdout );
				}
#endif
				if( GLogHook )
					GLogHook->Serialize( Data, Event );
			}
		}
		else
		{
			Entry=1;
			try
			{
				// Ignore errors to prevent infinite-recursive exception reporting.
				Serialize( Data, Event );
			}
			catch( ... )
			{}
			Entry=0;
		}
	}
	FArchive* LogAr;
	TCHAR Filename[1024];
private:
	UBOOL Opened, Dead;
	void WriteRaw( const TCHAR* C )
	{
		LogAr->Serialize( const_cast<TCHAR*>(C), appStrlen(C)*sizeof(TCHAR) );
	}
#if defined(__ANDROID__)
	// "Event: Data" as logcat entries of tag Unreal2 (adb logcat -s Unreal2); a line longer than an entry continues in
	// the next one.
	static void WriteLogcat( const TCHAR* Event, const TCHAR* Data )
	{
		ANSICHAR Entry[1024];
		INT Len = 0;
		const TCHAR* Parts[] = { Event, TEXT(": "), Data };
		for( INT p=0; p<ARRAY_COUNT(Parts); p++ )
		{
			for( const TCHAR* C=Parts[p]; *C; C++ )
			{
				if( Len == ARRAY_COUNT(Entry)-1 )
				{
					Entry[Len] = 0;
					__android_log_write( ANDROID_LOG_INFO, U2_GAME_NAME, Entry );
					Len = 0;
				}
				Entry[Len++] = ToAnsi( *C );
			}
		}
		Entry[Len] = 0;
		__android_log_write( ANDROID_LOG_INFO, U2_GAME_NAME, Entry );
	}
#endif
};

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

