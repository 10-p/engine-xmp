/*=============================================================================
    SDL2Drv.h: SDL2 viewport and input driver.
=============================================================================*/

#ifndef _INC_SDL2DRV
#define _INC_SDL2DRV

/*----------------------------------------------------------------------------
    API.
----------------------------------------------------------------------------*/

#ifndef SDL2DRV_API
    #define SDL2DRV_API DLL_IMPORT
#endif

/*----------------------------------------------------------------------------
    Dependencies.
----------------------------------------------------------------------------*/

// SDL2DRV_REGISTRATION_ONLY (SDLLaunch's static registration): stand-ins for
// the SDL types, without the SDL headers.
#ifdef SDL2DRV_REGISTRATION_ONLY
    struct SDL_Window;
    typedef void* SDL_GLContext;
    enum { SDL2DRV_MAX_SCANCODES = 512 };
#else
    #include "SDL.h"
    enum { SDL2DRV_MAX_SCANCODES = SDL_NUM_SCANCODES };
#endif

// Unreal includes.
#include "Engine.h"
#include "UnRender.h"

/*-----------------------------------------------------------------------------
    Declarations.
-----------------------------------------------------------------------------*/

// The program's own console commands (the launcher's WHEREAMI, TELEPORT, FPSLOG, FLUSHCONFIG), set by the program and
// asked first by the viewport's Exec, so a line typed on the game's console reaches them too.
extern SDL2DRV_API UBOOL (*GSDL2ProgramExec)( const TCHAR* Cmd, FOutputDevice& Ar );

// Classes.
class USDL2Viewport;
class USDL2Client;

/*-----------------------------------------------------------------------------
    USDL2Client.
-----------------------------------------------------------------------------*/

//
// SDL2 implementation of the client.
//
class USDL2Client : public UClient, public FNotifyHook
{
    DECLARE_CLASS(USDL2Client,UClient,CLASS_Transient|CLASS_Config,SDL2Drv)

    // Configuration.
    BITFIELD            StartupFullscreen;
    BITFIELD            BorderlessFullscreen; // fullscreen is the display's own mode at its size; off: a mode change to FullscreenViewportX/Y
    INT                 WebGLVersion;       // the web's WebGL context: 1 (default) or 2; -WEBGL=<n> overrides it
    BITFIELD            UseGamepad;         // game pads on (default) or off; read every tick (USDL2Viewport::UpdateInput)
    FLOAT               PadCursorSeconds;   // a menu's cursor moved by the pad: seconds across the viewport at full tilt
    BITFIELD            PadTiltSpeed;       // the move stick's tilt past its dead zone is that share of full speed
    FLOAT               PadWalkTilt;        // with PadTiltSpeed off, the move stick out of its dead zone but below this tilt walks; 0: never
#if U2_RETAIL
    BITFIELD            RemapMouseEvents;   // the retail WinDrv's: Shift/Ctrl/Alt + a mouse button is a key of its own (IK_UnknownB1..B9)
#else
    BITFIELD            RemapMouseEvents;   // XMP's WinDrv's: Shift/Ctrl/Alt + a mouse button is a key of its own (IK_UnknownB0..B8)
#endif

    // Variables.
    UBOOL               InMenuLoop;

    // Constructors.
    USDL2Client();
    void StaticConstructor();

    // FNotifyHook interface.
    void NotifyDestroy( void* Src );

    // UObject interface.
    void Destroy();
    void PostEditChange();
    void ShutdownAfterError();

    // UClient interface.
    void Init( UEngine* InEngine );
    void ShowViewportWindows( DWORD ShowFlags, INT DoShow );
    void EnableViewportWindows( DWORD ShowFlags, INT DoEnable );
    UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar=*GLog );
    void Tick();
    void MakeCurrent( UViewport* InViewport );
    UViewport* GetLastCurrent();
    class UViewport* NewViewport( const FName Name );
    void TeardownSR();
};

/*-----------------------------------------------------------------------------
    USDL2Viewport.
-----------------------------------------------------------------------------*/

//
// An SDL2 viewport.
//
class USDL2Viewport : public UViewport
{
    DECLARE_CLASS(USDL2Viewport,UViewport,CLASS_Transient,SDL2Drv)
    DECLARE_WITHIN(USDL2Client)

    // Variables.
    SDL_Window*         Window;
    SDL_GLContext       GLContext;
    DWORD               BlitFlags;
    DWORD               ViewportButtonFlags;
#if U2_RETAIL
    UBOOL               MouseCaptured;      // (the stock WinDrv's 0x188: SetMouseCapture's last Capture)
#else
    UBOOL               MouseCaptured;      // (CE WinDrv's Captured, 0x19c: SetMouseCapture's last Capture; a focus loss keeps it)
#endif

    // SDL2 scancode to EInputKey translation map (static, shared across all viewports).
    static BYTE         KeyMap[SDL2DRV_MAX_SCANCODES];
    static const BYTE   MouseButtonMap[6];
    static void         InitKeyMap();

    // Constructor.
    USDL2Viewport();

    // UObject interface.
    void Destroy();
    void ShutdownAfterError();

    // UViewport interface.
    UBOOL Lock( BYTE* HitData=NULL, INT* HitSize=0 );
    UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar );
    UBOOL ResizeViewport( DWORD BlitFlags, INT NewX=INDEX_NONE, INT NewY=INDEX_NONE, UBOOL bSaveSize=true );
    UBOOL IsFullscreen();
    void Unlock();
    void Repaint( UBOOL Blit );
    void SetModeCursor();
    void UpdateWindowFrame();
    void OpenWindow( DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY );
    void CloseWindow();
    void UpdateInput( UBOOL Reset, FLOAT DeltaSeconds );
    void* GetWindow();
    void SetMouseCapture( UBOOL Capture, UBOOL Clip, UBOOL FocusOnly );

    // USDL2Viewport interface.
    void ToggleFullscreen();
    void EndFullscreen();

    UBOOL CauseInputEvent( INT iKey, EInputAction Action, FLOAT Delta=0.0 );
    void TryRenderDevice( const TCHAR* ClassName, INT NewX, INT NewY, UBOOL Fullscreen );
    void TypeKey( INT Char );
#if U2_RETAIL
    // The retail WinDrv's key and mouse remapping (Legend's).
#else
    // XMP's WinDrv's key and mouse remapping (Legend's).
#endif
    void MaybeRemapFunctionKey( EInputKey& Key );
    UBOOL RemappedMouseEvent( EInputKey Key, EInputAction Action, FLOAT Delta );
    void CauseMaybeRemappedMouseEvent( EInputKey Key, EInputAction Action, FLOAT Delta );
#if !U2_RETAIL
    TCHAR* GetLocalizedKeyName( EInputKey Key );
#endif
};


#define AUTO_INITIALIZE_REGISTRANTS_SDL2DRV \
    USDL2Viewport::StaticClass(); \
    USDL2Client::StaticClass();

#endif //_INC_SDL2DRV
/*-----------------------------------------------------------------------------
    The End.
-----------------------------------------------------------------------------*/
