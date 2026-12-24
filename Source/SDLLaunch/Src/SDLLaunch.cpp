/*=============================================================================
	SDLLaunch.cpp: the game on SDL2 (unreal2-bin): Launch.cpp's role where
	there is no Win32, the engine's startup and main loop over SDL2Drv,
	OpenGLDrv and ALAudio.

	For the retail Unreal II (U2_RETAIL) it does what the Windows launcher of
	the wine build does (Source/Launch/Src/LaunchRetail.cpp): -FLUSHLOG, the
	test run of UnLaunchTest.h with its seed before the first map, no Window.dll.
	On top, as engine-ut2004's SDLLaunch: the Windows devices the game's inis
	name are replaced by this build's (WinDrv -> SDL2Drv, D3DDrv -> OpenGLDrv;
	-NoReplaceViewport, -NoReplaceRenderDevice keep them), and
	-ini:<File>:[<Section>]:<Key>=<Value> sets an ini value for the run.

	The program is named after the game: unreal2-bin reads Unreal2.ini and
	writes Unreal2.log in its folder (System), as Unreal2.exe does
	(tools/test/scenario.py watches <stem>.log).
=============================================================================*/

#include <time.h>	// before the engine headers: UnFile.h's clock(Timer) macro
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <locale.h>
#if defined(__i386__) && !defined(__SSE2_MATH__)
#ifdef _WIN32
#include <float.h>
#else
#include <fpu_control.h>
#endif
#endif

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <emscripten/html5.h>
#include <AL/al.h>
#include "SDL.h"

// Whether the page is hidden, for the frame wait (the worker has no document of its own).
EM_JS(void, ufront_set_hidden, (int hidden), {
	globalThis.ufrontHidden = !!hidden;
});

// The listener is muted while the tab is hidden; the engine keeps ticking, from timers (a hidden page has no
// display frames).
static EM_BOOL OnVisibilityChange( int EventType, const EmscriptenVisibilityChangeEvent* Event, void* UserData )
{
	ufront_set_hidden( Event->hidden );
	alListenerf( AL_GAIN, Event->hidden ? 0.0f : 1.0f );
	return EM_TRUE;
}

#if defined(__EMSCRIPTEN_PTHREADS__)
// Yields to the worker's event loop until the next frame may start (engine-ut2004's): the worker's OffscreenCanvas
// is composited when its task ends, and browser events and console commands are dispatched between tasks. It resumes
// at the display's next frame (the worker's requestAnimationFrame) that reaches waitMs from now; while the page is
// hidden, where the worker has no requestAnimationFrame, or when frames run from timers, a timer resumes it (waitMs,
// or 0 ms); a display frame that does not come within 100 ms gives way to a timer too. EM_ASYNC_JS names the import
// __asyncjs__ufront_wait_frame, which Asyncify's default import list covers.
EM_ASYNC_JS(void, ufront_wait_frame, (int onDisplayFrame, double waitMs), {
	const end = performance.now() + Math.max(0, waitMs);
	for (;;) {
		if (!onDisplayFrame || typeof requestAnimationFrame !== 'function' || globalThis.ufrontHidden) {
			const left = end - performance.now();
			await new Promise((resolve) => { setTimeout(resolve, Math.max(0, left)); });
			return;
		}
		await new Promise((resolve) => {
			const t = setTimeout(resolve, 100);
			requestAnimationFrame(() => { clearTimeout(t); resolve(); });
		});
		if (performance.now() >= end - 1)
			return;
	}
});
#endif
#endif

#include "Engine.h"
#include "UnRender.h"
#include "UnNet.h"
#include "UnLaunchTest.h"
#include "SDLLaunchCommands.h"
#if U2_KARMA_TRACE
#include "KarmaTrace.h"
#endif

/*-----------------------------------------------------------------------------
	Global variables.
-----------------------------------------------------------------------------*/

extern "C" {TCHAR GPackage[64]=TEXT("SDLLaunch");}

// Memory allocator: the C heap, which static initialisers already use before appInit.
#include "FMallocAnsi.h"
FMallocAnsi Malloc;

// Log file. With -FLUSHLOG every line reaches the file at once, so a crash leaves the whole log behind and a test
// script sees each line when it is logged (LaunchRetail.cpp's).
#include "FOutputDeviceFile.h"
static UBOOL GFlushLog = 0;
class FOutputDeviceFileFlushed : public FOutputDeviceFile
{
public:
	void Serialize( const TCHAR* Data, enum EName Event )
	{
		FOutputDeviceFile::Serialize( Data, Event );
		if( GFlushLog && LogAr )
			LogAr->Flush();
	}
};
FOutputDeviceFileFlushed Log;

// Error handler.
#include "FOutputDeviceAnsiError.h"
FOutputDeviceAnsiError Error;

// Feedback.
#include "FFeedbackContextAnsi.h"
FFeedbackContextAnsi Warn;

// File manager.
#include "FFileManagerLinux.h"
FFileManagerLinux FileManager;

// Config.
#include "FConfigCacheIni.h"

static FLaunchTestRun GTestRun;

/*-----------------------------------------------------------------------------
	The command line's ini values and the device replacement.
-----------------------------------------------------------------------------*/

//
// Every -ini:<File>:[<Section>]:<Key>=<Value> of the command line (engine-ut2004's appApplyIniOverrides, here so
// that Core keeps the stock exports): <File> is a file name or the config cache's generic System or User. Applied
// right after appInit, before any class reads its configuration.
//
static void ApplyIniOverrides()
{
	guard(ApplyIniOverrides);
	const TCHAR* Stream = appCmdLine();
	TCHAR Token[1024];
	while( ParseToken( Stream, Token, ARRAY_COUNT(Token), 0 ) )
	{
		if( appStrnicmp( Token, TEXT("-ini:"), 5 )!=0 )
			continue;
		TCHAR* File = Token + 5;
		TCHAR* Open = appStrstr( File, TEXT(":[") );
		if( !Open )
			continue;
		TCHAR* Section = Open + 2;
		TCHAR* Close = appStrstr( Section, TEXT("]:") );
		if( !Close )
			continue;
		TCHAR* Key = Close + 2;
		TCHAR* Eq = appStrstr( Key, TEXT("=") );
		if( !Eq || Eq==Key )
			continue;
		TCHAR* Value = Eq + 1;
		*Open = 0; *Close = 0; *Eq = 0;
		if( !*File || !*Section )
			continue;
		GConfig->SetString( Section, Key, Value, File );
		debugf( NAME_Init, TEXT("Ini override: [%s] %s=%s (%s)"), Section, Key, Value, File );
	}
	unguard;
}

//
// Whether an ini's device names a package only the Windows game has.
//
static UBOOL IsWindowsDevice( const TCHAR* Device, const TCHAR* Package )
{
	INT Len = appStrlen( Package );
	return appStrnicmp( Device, Package, Len )==0 && Device[Len]=='.';
}

//
// The game's inis name Windows devices ([Engine.Engine] ViewportManager=WinDrv.WindowsClient,
// RenderDevice=D3DDrv.D3DRenderDevice, and XMP's software renderer PixoDrv): this build's take their place, and the
// client's settings of [WinDrv.WindowsClient] carry over to [SDL2Drv.SDL2Client] where that section does not set
// them. (ALAudio.ALAudioSubsystem is this build's too.)
//
static void ReplaceWindowsDevices()
{
	guard(ReplaceWindowsDevices);

	if( !ParseParam(appCmdLine(),TEXT("NoReplaceViewport")) )
	{
		FString Viewport = GConfig->GetStr( TEXT("Engine.Engine"), TEXT("ViewportManager"), TEXT("System") );
		if( IsWindowsDevice( *Viewport, TEXT("WinDrv") ) )
		{
			debugf( NAME_Init, TEXT("ViewportManager=%s is not in this build -> SDL2Drv.SDL2Client"), *Viewport );
			GConfig->SetString( TEXT("Engine.Engine"), TEXT("ViewportManager"), TEXT("SDL2Drv.SDL2Client"), TEXT("System") );

			// The section copied into exists first: adding a section to the ini moves the ones it holds.
			GConfig->GetSectionPrivate( TEXT("SDL2Drv.SDL2Client"), 1, 0, TEXT("System") );
			TMultiMap<FString,FString>* WinSection = GConfig->GetSectionPrivate( TEXT("WinDrv.WindowsClient"), 0, 1, TEXT("System") );
			if( WinSection )
			{
				INT Copied = 0;
				for( TMultiMap<FString,FString>::TIterator It(*WinSection); It; ++It )
				{
					FString Existing;
					if( !GConfig->GetString( TEXT("SDL2Drv.SDL2Client"), *It.Key(), Existing, TEXT("System") ) )
					{
						GConfig->SetString( TEXT("SDL2Drv.SDL2Client"), *It.Key(), *It.Value(), TEXT("System") );
						Copied++;
					}
				}
				if( Copied )
					debugf( NAME_Init, TEXT("[WinDrv.WindowsClient] -> [SDL2Drv.SDL2Client]: %i settings"), Copied );
			}
		}
	}

	if( !ParseParam(appCmdLine(),TEXT("NoReplaceRenderDevice")) )
	{
		static const TCHAR* const Keys[] = { TEXT("RenderDevice"), TEXT("GameRenderDevice"), TEXT("WindowedRenderDevice") };
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
		// OpenGL ES through gl4es (WebGL in a browser): the GL device's GLES binding, in place of Direct3D and of the
		// desktop GL device.
		static const TCHAR* const NativeDevice = TEXT("GL4ESDrv.GL4ESRenderDevice");
#else
		static const TCHAR* const NativeDevice = TEXT("OpenGLDrv.OpenGLRenderDevice");
#endif
		// A renderer switch, as the frontend's renderer choice passes it: the device for every key, logged.
		static const TCHAR* const Switches[][2] = {
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
			{ TEXT("GL4ESRENDERER"), TEXT("GL4ESDrv.GL4ESRenderDevice") },
#else
			{ TEXT("OPENGLRENDERER"), TEXT("OpenGLDrv.OpenGLRenderDevice") },
#endif
			{ TEXT("OPENGL4RENDERER"), TEXT("OpenGL4Drv.OpenGL4RenderDevice") },
		};
		for( INT s=0; s<ARRAY_COUNT(Switches); s++ )
		{
			if( !ParseParam( appCmdLine(), Switches[s][0] ) )
				continue;
			debugf( NAME_Init, TEXT("-%s selects render device %s"), Switches[s][0], Switches[s][1] );
			for( INT i=0; i<ARRAY_COUNT(Keys); i++ )
				GConfig->SetString( TEXT("Engine.Engine"), Keys[i], Switches[s][1], TEXT("System") );
		}
		for( INT i=0; i<ARRAY_COUNT(Keys); i++ )
		{
			FString Device = GConfig->GetStr( TEXT("Engine.Engine"), Keys[i], TEXT("System") );
			UBOOL Replace = IsWindowsDevice( *Device, TEXT("D3DDrv") ) || IsWindowsDevice( *Device, TEXT("PixoDrv") );
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
			Replace = Replace || IsWindowsDevice( *Device, TEXT("OpenGLDrv") );
#endif
			if( Replace )
			{
				debugf( NAME_Init, TEXT("%s=%s is not in this build -> %s"), Keys[i], *Device, NativeDevice );
				GConfig->SetString( TEXT("Engine.Engine"), Keys[i], NativeDevice, TEXT("System") );
			}
		}
	}

	unguard;
}

#if defined(__EMSCRIPTEN__) && !U2_RETAIL
//
// A browser has no sockets: the WebRTC driver carries the game's packets over the page's data channels. An ini that
// names the TCP/IP driver (a U2XMP.ini made before the web Default.ini named WebRTCDrv) is switched to it.
//
static void ReplaceNetworkDevice()
{
	guard(ReplaceNetworkDevice);
	FString Device = GConfig->GetStr( TEXT("Engine.Engine"), TEXT("NetworkDevice"), TEXT("System") );
	if( Device==TEXT("IpDrv.TcpNetDriver") )
	{
		debugf( NAME_Init, TEXT("NetworkDevice=%s has no sockets in a browser -> WebRTCDrv.WebRTCNetDriver"), *Device );
		GConfig->SetString( TEXT("Engine.Engine"), TEXT("NetworkDevice"), TEXT("WebRTCDrv.WebRTCNetDriver"), TEXT("System") );
	}
	unguard;
}
#endif

//
// A User.ini made before the game pad had bindings: the pad's keys (the Joy ones) that DefUser.ini's [Engine.Input]
// binds and User.ini's does not have at all are added to it, so that the pad does what DefUser.ini says. A key the
// player has, bound or empty, stays as it is.
//
static void AddPadBindings()
{
	guard(AddPadBindings);
	// DefUser.ini is read into a file of its own: in the config cache it would change what the game reads later
	// (a saved game then loaded with the player at the level's start).
	TArray<FString> Keys, Values;
	FConfigFile DefUser;
	DefUser.Read( TEXT("DefUser.ini") );
	FConfigSection* Defaults = DefUser.Find( TEXT("Engine.Input") );
	if( !Defaults )
		return;
	for( FConfigSection::TIterator It(*Defaults); It; ++It )
		if( appStrnicmp( *It.Key(), TEXT("Joy"), 3 )==0 )
		{
			new(Keys) FString( It.Key() );
			new(Values) FString( It.Value() );
		}
	INT Added = 0;
	for( INT i=0; i<Keys.Num(); i++ )
	{
		FString Existing;
		if( !GConfig->GetString( TEXT("Engine.Input"), *Keys(i), Existing, TEXT("User") ) )
		{
			GConfig->SetString( TEXT("Engine.Input"), *Keys(i), *Values(i), TEXT("User") );
			Added++;
		}
	}
	if( Added )
		debugf( NAME_Init, TEXT("[Engine.Input]: %i game pad bindings of DefUser.ini added to the user ini"), Added );
	unguard;
}

/*-----------------------------------------------------------------------------
	The launcher's commands on the game's console.
-----------------------------------------------------------------------------*/

// SDL2Drv.h: asked first by the viewport's Exec, which every line typed on the game's console reaches.
extern UBOOL (*GSDL2ProgramExec)( const TCHAR* Cmd, FOutputDevice& Ar );
static UEngine* GProgramEngine = NULL;
static UBOOL ProgramExec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	return LaunchCheatExec( GProgramEngine, Cmd, Ar ) || LaunchFpsLogExec( Cmd, Ar ) || LaunchConfigExec( Cmd, Ar );
}

/*-----------------------------------------------------------------------------
	Engine startup (UnEngineWin.h's InitEngine without its Win32 dialogs).
-----------------------------------------------------------------------------*/

static UEngine* InitEngine()
{
	guard(InitEngine);
	DOUBLE LoadTime = appSeconds();

#if !U2_RETAIL	// (XMP's launcher; the retail Unreal2.exe has neither)
	// A console command from the command line, then exit.
	FString Command;
	if( Parse(appCmdLine(),TEXT("consolecommand="), Command) )
	{
		debugf(TEXT("Executing console command %s"),*Command);
		if( GExec )
			GExec->Exec( *Command, *GLog );
		return NULL;
	}

	// Create is-running semaphore file.
	FArchive* Ar = GFileManager->CreateFileWriter(TEXT("Running.ini"),0);
	if( Ar )
		delete Ar;
#endif

	ReplaceWindowsDevices();
#if defined(__EMSCRIPTEN__) && !U2_RETAIL
	ReplaceNetworkDevice();
#endif
	AddPadBindings();

	// Update first-run.
	INT FirstRun=0;
	GConfig->GetInt( TEXT("FirstRun"), TEXT("FirstRun"), FirstRun );
	if( FirstRun<ENGINE_VERSION )
		FirstRun = ENGINE_VERSION;
	GConfig->SetInt( TEXT("FirstRun"), TEXT("FirstRun"), FirstRun );

	// Create the global engine object.
	UClass* EngineClass = UObject::StaticLoadClass( UGameEngine::StaticClass(), NULL, TEXT("ini:Engine.Engine.GameEngine"), NULL, LOAD_NoFail, NULL );
	UEngine* Engine = ConstructObject<UEngine>( EngineClass );
	Engine->Init();
	debugf( TEXT("Startup time: %f seconds"), appSeconds()-LoadTime );

	return Engine;
	unguard;
}

/*-----------------------------------------------------------------------------
	The web: the console command export and the frame pacing.
-----------------------------------------------------------------------------*/

#if defined(__EMSCRIPTEN__)
// The engine behind ue_exec_command and the WebRTC listen server's status (WebRTCNetDriver.cpp).
UEngine* GEngineForExec = NULL;

// ue_exec_command (vendor/glue/ue_abi.h): runs a console command and returns its captured output, valid until the next
// call; before the engine exists an empty string, never NULL. TCHAR is ANSICHAR here. The launcher's own commands
// first, then the engine's; what the engine does not take goes to the first viewport, as a line typed on the console
// does (the render device's commands, the player's exec functions), once it has a player.
extern "C" char* EMSCRIPTEN_KEEPALIVE ue_exec_command( const char* Cmd )
{
	static FString Captured;
	Captured = TEXT("");
	if( GEngineForExec && Cmd )
	{
		FStringOutputDevice Out;
		UClient* Client = GEngineForExec->Client;
		if( !LaunchCheatExec( GEngineForExec, Cmd, Out ) && !LaunchFpsLogExec( Cmd, Out ) && !LaunchConfigExec( Cmd, Out )
		&&	!GEngineForExec->Exec( Cmd, Out ) && Client && Client->Viewports.Num() && Client->Viewports(0)->Actor )
			Client->Viewports(0)->Exec( Cmd, Out );
		Captured = Out;
	}
	return (char*)(*Captured);
}

#if defined(__EMSCRIPTEN_PTHREADS__)
// -TIMERFRAMES: frames resume from timers alone, not on the display's frames.
static int OnDisplayFrame()
{
	static int Result = -1;
	if( Result < 0 )
	{
		Result = !ParseParam( appCmdLine(), TEXT("TIMERFRAMES") );
		debugf( NAME_Log, TEXT("ufront: frames start %s"), Result ? TEXT("on the display's frames") : TEXT("from timers") );
	}
	return Result;
}

// The frame-rate cap: frames start on display frames, at most one a Period on average. Each frame's due time is the
// one before plus Period, so a cap the display's rate does not divide still averages the cap; a late frame moves
// the schedule to itself.
static void WaitCapped( DOUBLE Period )
{
	static DOUBLE Due = 0.0;
	const DOUBLE Now = appSeconds();
	ufront_wait_frame( OnDisplayFrame(), Max( 0.0, Due - Now ) * 1000.0 );
	Due = Max( Due + Period, appSeconds() );
}
#endif
#endif

/*-----------------------------------------------------------------------------
	Main loop (UnEngineWin.h's CMainLoop without its message pump: SDL2Drv
	reads SDL's events in the viewport's input update).
-----------------------------------------------------------------------------*/

#if defined(__EMSCRIPTEN__)
// Part of main on the web: Asyncify instruments main and the functions that start it, not the loop on its own.
__attribute__((always_inline)) inline
#endif
static void MainLoop( UEngine* Engine )
{
	guard(MainLoop);
	check(Engine);

#if defined(__EMSCRIPTEN__)
	GEngineForExec = Engine;
	// Muted and on timers while the tab is hidden.
	{
		EmscriptenVisibilityChangeEvent Visibility;
		if( emscripten_get_visibility_status( &Visibility ) == EMSCRIPTEN_RESULT_SUCCESS )
			ufront_set_hidden( Visibility.hidden );
		emscripten_set_visibilitychange_callback( NULL, EM_TRUE, OnVisibilityChange );
	}
	// [Engine.Engine] FrameRateCap: the client's frame-rate limit on the web (0: none, a frame on every display frame).
	FLOAT FrameRateCap = 0.f;
	GConfig->GetFloat( TEXT("Engine.Engine"), TEXT("FrameRateCap"), FrameRateCap );
	FrameRateCap = Max( 0.f, FrameRateCap );
	debugf( NAME_Log, TEXT("ufront: client frame rate cap %.0f fps%s"), FrameRateCap, FrameRateCap > 0.f ? TEXT("") : TEXT(" (uncapped)") );
#endif

	GIsRunning = 1;
	DOUBLE	OldTime			= appSeconds();
	DOUBLE	SecondStartTime	= OldTime;
	INT		TickCount		= 0;
#if !U2_RETAIL
	DWORD	LastFrameCycles	= appCycles();

	// Benchmarking: fixed ticks, as the Windows loop (it writes no result files here).
	if( GIsBenchmarking )
		appRandInit( 0 );
#else
	// The test run starts here, as in LaunchRetail.cpp: the engine's own startup seeds the random numbers again.
	GTestRun.Init();
#endif

	while( GIsRunning && !GIsRequestingExit )
	{
#if !U2_RETAIL
		// Clear stats (will also update old stats).
		GStats.Clear();
#endif

		// Update the world.
		guard(UpdateWorld);
		DOUBLE	NewTime		= appSeconds();
#if U2_RETAIL
		FLOAT	DeltaTime	= GTestRun.DeltaTime( NewTime - OldTime );
		GTestRun.PreTick( Engine );
#else
		FLOAT	DeltaTime	= GIsBenchmarking ? 1.f/30.f : GTestRun.DeltaTime( NewTime - OldTime );
#endif
		Engine->Tick( DeltaTime );
		GTestRun.Tick( Engine );
		LaunchFpsLogTick( Engine );
		TickCount++;
		OldTime = NewTime;
		if( OldTime > SecondStartTime + 1 )
		{
			Engine->CurrentTickRate = (FLOAT)TickCount / (OldTime - SecondStartTime);
#if U2_RETAIL
			// -LOGTICKRATE: the ticks per second of each second in the log (test runs on slow software GL).
			static UBOOL LogTickRate = ParseParam( appCmdLine(), TEXT("LOGTICKRATE") );
			static DOUBLE FirstSecond = OldTime;
			if( LogTickRate )
				debugf( TEXT("TickRate: %.1f at %.0f s"), Engine->CurrentTickRate, OldTime - FirstSecond );
#endif
			SecondStartTime = OldTime;
			TickCount = 0;
		}
		unguard;

		// Enforce optional maximum tick rate.
		guard(EnforceTickRate);
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
		// Once per frame back to the worker's event loop, which presents the frame and dispatches the browser's events
		// and the console commands: at the next display frame, or the cap's next due time; a test run (fixed ticks)
		// from timers, as fast as it goes.
		{
			FLOAT MaxTickRate = GTestRun.Enabled ? 0.f : Engine->GetMaxTickRate();
			if( FrameRateCap > 0.f && (MaxTickRate <= 0.f || FrameRateCap < MaxTickRate) )
				MaxTickRate = FrameRateCap;
			if( MaxTickRate > 0.f && !GTestRun.Enabled )
				WaitCapped( 1.0/MaxTickRate );
			else
				ufront_wait_frame( OnDisplayFrame() && !GTestRun.Enabled, 0.0 );
		}
#else
		if( !GIsBenchmarking && !GTestRun.Enabled )
		{
			FLOAT MaxTickRate = Engine->GetMaxTickRate();
			if( MaxTickRate>0.0 )
			{
				FLOAT Delta = (1.0/MaxTickRate) - (appSeconds()-OldTime);
				appSleep( Max(0.f,Delta) );
			}
		}
		// -TESTREALTIME: a test run's fixed ticks at the wall clock's pace.
		else if( GTestRun.Enabled && GTestRun.RealTime )
			appSleep( Max(0.f,(FLOAT)(1.0/30.0 - (appSeconds()-OldTime))) );
#endif
		unguard;

#if !U2_RETAIL	// (the retail engine's statistics are UEngine::Stats; the retail launcher sets none)
		GStats.DWORDStats( GEngineStats.STATS_Frame_TotalCycles ) = appCycles() - LastFrameCycles;
		GStats.DWORDStats( GEngineStats.STATS_Game_ScriptCycles ) = GScriptCycles;
		GScriptCycles = 0;
		LastFrameCycles = appCycles();
#endif
	}
	GIsRunning = 0;

	unguard;
}

/*-----------------------------------------------------------------------------
	Main.
-----------------------------------------------------------------------------*/

int main( int argc, char* argv[] )
{
	INT ErrorLevel = 0;
	GIsStarted     = 1;

#if defined(__i386__) && !defined(__SSE2_MATH__)
	// The x87 as Windows sets it for a process, and so as the stock game computes: 53-bit precision, round to
	// nearest, every exception masked (0x27f; its Direct3D device keeps it, D3DCREATE_FPU_PRESERVE). Linux starts
	// at 64 bits. Threads made later inherit it.
	{
#ifdef _WIN32
		// MinGW's start-up code leaves 64 bits as well.
		_controlfp( _PC_53 | _RC_NEAR | _MCW_EM, _MCW_PC | _MCW_RC | _MCW_EM );
#else
		fpu_control_t Cw = 0x27f;
		_FPU_SETCW( Cw );
#endif
	}
#endif

	// The program's name without its extension or "-bin": the ini and log names (appPackage).
	{
		const char* Base = argv[0];
		for( const char* P=argv[0]; *P; P++ )
			if( *P=='/' || *P=='\\' )
				Base = P+1;
		strncpy( GModule, Base, sizeof(GModule)-1 );
		char* Dash = strrchr( GModule, '-' );	// unreal2-bin
		if( Dash && !strcmp( Dash, "-bin" ) )
			*Dash = 0;
		char* Dot = strrchr( GModule, '.' );
		if( Dot )
			*Dot = 0;
#if U2_RETAIL
		// The game's own spelling, as Unreal2.exe has it: Unreal2.ini, Unreal2.log, the files the game ships.
		if( !strcasecmp( GModule, "unreal2" ) )
			strcpy( GModule, "Unreal2" );
#if defined(__EMSCRIPTEN__)
		// The web's program is Emscripten's "this.program": the game's name all the same.
		strcpy( GModule, "Unreal2" );
#endif
#else
		// As U2XMP.exe has it: U2XMP.ini, U2XMP.log, the files the game ships.
		if( !strcasecmp( GModule, "u2xmp" ) )
			strcpy( GModule, "U2XMP" );
#if defined(__EMSCRIPTEN__)
		strcpy( GModule, "U2XMP" );
#endif
#endif
	}
	appStrcpy( GPackage, appPackage() );

	// The decimal point stays a point whatever the user's locale: the inis and the script text are parsed with it.
	setlocale( LC_ALL, "C" );

#if defined(__EMSCRIPTEN__)
	// SDL's waits block the engine's thread: Asyncify instruments the frame yield's path alone.
	SDL_SetHint( SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0" );
#endif

	try
	{
		GIsGuarded = 1;

		// The arguments as one command line.
		TCHAR CmdLine[4096] = TEXT("");
		for( INT i=1; i<argc; i++ )
		{
			if( i>1 )
				appStrcat( CmdLine, TEXT(" ") );
			if( appStrlen(CmdLine) + strlen(argv[i]) + 2 < ARRAY_COUNT(CmdLine) )
				appStrcat( CmdLine, ANSI_TO_TCHAR(argv[i]) );
		}
		GFlushLog = appStrfind( CmdLine, TEXT("FLUSHLOG") ) != NULL;
#if defined(__EMSCRIPTEN__)
		// The web: the page reads the log file while the game runs, and a crash ends the module at once.
		GFlushLog = 1;
#endif

		// Init core.
		GIsClient = 1;
		appInit( GPackage, CmdLine, &Malloc, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1 );
		ApplyIniOverrides();
#if U2_KARMA_TRACE
		// -KARMATRACE=<file>: every call the engine and Golem make into Karma, with the test run's tick (KarmaTrace.h).
		{
			FString KarmaTrace;
			if( Parse( appCmdLine(), TEXT("KARMATRACE="), KarmaTrace ) )
				debugf( TEXT("KarmaTrace: %i functions traced into %s"), KarmaTraceInit( TCHAR_TO_ANSI(*KarmaTrace), &GTestRun.Frame ), *KarmaTrace );
		}
#endif

		// The language again, now with the overrides (appInit read it before them), and the line that says which.
		{
			TCHAR Language[256];
			if( GConfig->GetString( TEXT("Engine.Engine"), TEXT("Language"), Language, ARRAY_COUNT(Language) ) )
				UObject::SetLanguage( Language );
			debugf( NAME_Init, TEXT("Language: %s"), UObject::GetLanguage() );
		}

#if U2_RETAIL
		// A test run (UnLaunchTest.h) starts the random numbers from the fixed seed before the first map loads
		// as well (appInit seeds them from the clock), so the actors a map sets up at random are the same in
		// every run; the main loop seeds again at its first tick. (LaunchRetail.cpp's.)
		if( ParseParam(appCmdLine(),TEXT("TESTRUN")) )
			appRandInit( 0 );
#endif

		// Init mode.
		GIsServer		= 1;
		GIsClient		= !ParseParam(appCmdLine(),TEXT("SERVER"));
		GIsEditor		= 0;
		GIsScriptable	= 1;
		GLazyLoad		= !GIsClient || ParseParam(appCmdLine(),TEXT("LAZY"));

#if !U2_RETAIL
		// Benchmarking.
		GIsBenchmarking	= ParseParam(appCmdLine(),TEXT("BENCHMARK"));
		if( GIsBenchmarking )
		{
			GConfig->Detach( GIni );
			GConfig->Detach( GUserIni );
		}
#endif

		// Init engine.
#if !U2_RETAIL
		UBOOL TestRunStartup = FLaunchTestRun::StartupSeedBegin();
#endif
		UEngine* Engine = InitEngine();
#if !U2_RETAIL
		FLaunchTestRun::StartupSeedEnd( TestRunStartup );
#endif
		if( Engine )
		{
			GProgramEngine = Engine;
			GSDL2ProgramExec = ProgramExec;

			// Optionally Exec an exec file.
			FString Temp;
			if( Parse(appCmdLine(), TEXT("EXEC="), Temp) )
			{
				Temp = FString(TEXT("exec ")) + Temp;
				if( Engine->Client && Engine->Client->Viewports.Num() && Engine->Client->Viewports(0) )
					Engine->Client->Viewports(0)->Exec( *Temp, *GLog );
			}

#if !U2_RETAIL
			// The test run starts here, as in the Windows loop: the engine's own startup seeds the random number
			// generator from the clock.
			GTestRun.Init();
#endif

			// Start main engine loop.
			if( !GIsRequestingExit )
				MainLoop( Engine );
		}

		// Clean shutdown.
#if !U2_RETAIL
		GFileManager->Delete(TEXT("Running.ini"),0,0);
#endif
		appPreExit();
		GIsGuarded = 0;
	}
	catch( ... )
	{
		// Crashed.
		ErrorLevel = 1;
		GIsGuarded = 0;
		Error.HandleError();
	}

	// Final shut down.
	appExit();
	GIsStarted = 0;
	return ErrorLevel;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
