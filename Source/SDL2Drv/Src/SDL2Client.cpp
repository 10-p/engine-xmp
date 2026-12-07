/*=============================================================================
    SDL2Client.cpp: USDL2Client, the SDL2 viewport manager.
=============================================================================*/

#include "SDL2Drv.h"

/*-----------------------------------------------------------------------------
    Class implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(USDL2Client);

/*-----------------------------------------------------------------------------
    USDL2Client implementation.
-----------------------------------------------------------------------------*/

//
// USDL2Client constructor.
//
USDL2Client::USDL2Client()
{
    guard(USDL2Client::USDL2Client);
    InMenuLoop = 0;
    unguard;
}

//
// Static init.
//
void USDL2Client::StaticConstructor()
{
    guard(USDL2Client::StaticConstructor);
    new(GetClass(),TEXT("StartupFullscreen"), RF_Public)UBoolProperty(CPP_PROPERTY(StartupFullscreen), TEXT("Display"), CPF_Config );
    // Native desktop fullscreen: borderless at the display's own mode, or exclusive (USDL2Viewport::ResizeViewport).
    new(GetClass(),TEXT("BorderlessFullscreen"), RF_Public)UBoolProperty(CPP_PROPERTY(BorderlessFullscreen), TEXT("Display"), CPF_Config );
    // The web's WebGL context version (USDL2Viewport::ResizeViewport); read by nothing natively.
    new(GetClass(),TEXT("WebGLVersion"),      RF_Public)UIntProperty (CPP_PROPERTY(WebGLVersion),      TEXT("Display"), CPF_Config );
    // SDL's game controllers (USDL2Viewport::UpdateInput), read every tick. Not the retail WinDrv's UseJoystick: that
    // was DirectInput's, False in the retail inis, which the launcher carries over into this section.
    new(GetClass(),TEXT("UseGamepad"),        RF_Public)UBoolProperty (CPP_PROPERTY(UseGamepad),        TEXT("Joystick"), CPF_Config );
    new(GetClass(),TEXT("PadCursorSeconds"),  RF_Public)UFloatProperty(CPP_PROPERTY(PadCursorSeconds),  TEXT("Joystick"), CPF_Config );
    new(GetClass(),TEXT("PadTiltSpeed"),      RF_Public)UBoolProperty (CPP_PROPERTY(PadTiltSpeed),      TEXT("Joystick"), CPF_Config );
    new(GetClass(),TEXT("PadWalkTilt"),       RF_Public)UFloatProperty(CPP_PROPERTY(PadWalkTilt),       TEXT("Joystick"), CPF_Config );
    UseGamepad              = 1;
    PadCursorSeconds        = 2.0f;
    PadTiltSpeed            = 1;
    PadWalkTilt             = 0.5f;

#if U2_RETAIL
    // The retail WinDrv's settings (stock UWindowsClient::StaticConstructor 0x11101090) that mean something here:
    // StartupFullscreen (above) and RemapMouseEvents. Its joystick settings (UseJoystick, DeadZoneXYZ, DeadZoneRUV,
    // InvertVertical, ScaleXYZ, ScaleRUV) are DirectInput's: SDL's game controllers have their own (UseGamepad, above).
#else
    // XMP's WinDrv's settings (Source/WinDrv/Src/WinClient.cpp) that mean something here: StartupFullscreen (above)
    // and RemapMouseEvents. Its DirectInput's (UseJoystick; MouseXMultiplier and MouseYMultiplier, which the
    // Community Edition's U2XMP.ini does not set) are not SDL's.
#endif
    new(GetClass(),TEXT("RemapMouseEvents"),  RF_Public)UBoolProperty(CPP_PROPERTY(RemapMouseEvents),  TEXT("Display"), CPF_Config );

#if U2_RETAIL
    // Compiled defaults: the retail Default.ini's [WinDrv.WindowsClient] (the launcher also copies that section of
    // the game's ini into [SDL2Drv.SDL2Client] when it replaces WinDrv, so the player's settings carry over).
    CaptureMouse            = 1;
    ScreenFlashes           = 1;
    NoLighting              = 0;
    Decals                  = 1;
    NoDynamicLights         = 0;
    BlurShadows             = 1;
    StartupFullscreen       = 1;
    RemapMouseEvents        = 0;
    BorderlessFullscreen    = 1;
    WebGLVersion            = 1;

    WindowedViewportX       = 800;
    WindowedViewportY       = 600;
    WindowedOffsetX         = -1;
    WindowedOffsetY         = -1;
    FullscreenViewportX     = 1024;
    FullscreenViewportY     = 768;

    Brightness              = 0.8f;
    Contrast                = 0.7f;
    Gamma                   = 0.8f;
    MipFactor               = 1.0f;
    MouseSpeed              = 1.5f;

    MinDesiredFrameRate     = 25.0f;
    ParticleDensity         = 255;
    ParticleSafeMode        = 0;
    StatsOffsetX            = 0;
    StatsOffsetY            = 96;
    MasterShadowDetail      = 255;
    MaxShadowsStatic        = 1;
    MaxShadowsDynamic       = 0;
    ShadowResolution        = 128;
    ShadowCullDistance      = 1024.f;
    ShadowTraceDistance     = 512;
    GoreDetailLevel         = 3;
    MaxDetailLevel          = 2;
    FluidSurfaceDetail      = 1;
#else
    // Compiled defaults for the inherited UClient settings: UClient::StaticConstructor registers its config
    // properties without values, and an ini written for WinDrv has no [SDL2Drv.SDL2Client] section. The values
    // are the ones the Community Edition's U2XMP.ini ships for [WinDrv.WindowsClient]; the ini wins wherever it sets
    // a value.
    CaptureMouse            = 1;
    ScreenFlashes           = 1;
    NoLighting              = 0;
    Decals                  = 1;
    NoDynamicLights         = 0;
    NoFractalAnim           = 0;
    Coronas                 = 1;
    DecoLayers              = 1;
    Projectors              = 1;
    PlayerShadows           = 1;
    ReportDynamicUploads    = 0;
    StartupFullscreen       = 1;
    BorderlessFullscreen    = 1;
    WebGLVersion            = 1;

    WindowedViewportX       = 1280;
    WindowedViewportY       = 720;
    WindowedOffsetX         = -1;
    WindowedOffsetY         = -1;
    FullscreenViewportX     = 1280;
    FullscreenViewportY     = 720;

    Brightness              = 0.8f;
    Contrast                = 0.7f;
    Gamma                   = 0.8f;
    MouseSpeed              = 1.5f;

    MinDesiredFrameRate     = 35.0f;
    ParticleDensity         = 255;
    ParticleSafeMode        = 0;

    // UltraHigh (0, UClient::GetTextureLODBias) for every LOD set.
    for( INT i=0; i<LODSET_MAX; i++ )
        TextureLODSet[i] = 0;
#endif

    unguard;
}

//
// Initialize the platform-specific viewport manager subsystem.
//
void USDL2Client::Init( UEngine* InEngine )
{
    guard(USDL2Client::Init);

    // Init base.
    UClient::Init( InEngine );

    // The game-controller subsystem (it brings the joystick one) makes SDL send SDL_CONTROLLER* events: pads already
    // connected arrive as SDL_CONTROLLERDEVICEADDED like later ones (USDL2Viewport::UpdateInput).
    const Uint32 SDL2DrvInitFlags = SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER;
    if (SDL_Init(SDL2DrvInitFlags) == -1)
    {
        const TCHAR *err = appFromAnsi(SDL_GetError());
        appErrorf(TEXT("Couldn't initialize SDL2: %s\n"), err);
    }
    debugf( NAME_Log, TEXT("SDL2Client: game pads %s (UseGamepad)"), UseGamepad ? TEXT("on") : TEXT("off") );

    // Enable text input events for console/chat.
    SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE);

    // Initialize scancode-to-EInputKey mapping table.
    USDL2Viewport::InitKeyMap();

    // Note configuration.
    PostEditChange();

    // Default res option.
    if( ParseParam(appCmdLine(),TEXT("defaultres")) )
    {
        WindowedViewportX  = FullscreenViewportX  = 640;
        WindowedViewportY  = FullscreenViewportY  = 480;
    }

    debugf( NAME_Init, TEXT("SDL2Client initialized.") );

    unguard;
}

//
// Shut down the platform-specific viewport manager subsystem.
//
void USDL2Client::Destroy()
{
    guard(USDL2Client::Destroy);

    // Make sure to shut down Viewports first.
    for( INT i=0; i<Viewports.Num(); i++ )
        Viewports(i)->ConditionalDestroy();

    // Shut down GRenDev.
    Engine->GRenDev->Exit(NULL);

    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);

    debugf( NAME_Exit, TEXT("SDL2 client shut down") );
    Super::Destroy();
    unguard;
}

void USDL2Client::TeardownSR()
{
    guard(USDL2Client::TeardownSR);
    // no-op, currently.
    unguard;
}

//
// Failsafe routine to shut down viewport manager subsystem
// after an error has occurred. Not guarded.
//
void USDL2Client::ShutdownAfterError()
{
    debugf( NAME_Exit, TEXT("Executing USDL2Client::ShutdownAfterError") );
    SDL_Quit();

    if (Engine && Engine->Audio)
    {
        Engine->Audio->ConditionalShutdownAfterError();
    }

    for (INT i = Viewports.Num() - 1; i >= 0; i--)
    {
        USDL2Viewport *Viewport = (USDL2Viewport *) Viewports(i);
        Viewport->ConditionalShutdownAfterError();
    }

    Super::ShutdownAfterError();
}

void USDL2Client::NotifyDestroy( void* Src )
{
    guard(USDL2Client::NotifyDestroy);
    unguard;
}

//
// Command line.
//
UBOOL USDL2Client::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
    guard(USDL2Client::Exec);
    if( UClient::Exec( Cmd, Ar ) )
    {
        return 1;
    }
    return 0;
    unguard;
}

//
// Perform timer-tick processing on all visible viewports.
//
void USDL2Client::Tick()
{
    guard(USDL2Client::Tick);

    // Blit any viewports that need blitting.
    for( INT i=0; i<Viewports.Num(); i++ )
    {
        USDL2Viewport* Viewport = CastChecked<USDL2Viewport>(Viewports(i));
        if ((Viewport->IsRealtime() || (Viewport->DirtyViewport != 0)) && Viewport->SizeX && Viewport->SizeY )
            Viewport->Repaint( (Viewport->DirtyViewport == -1) ? 0 : 1 );
    }

    unguard;
}

//
// Create a new viewport.
//
UViewport* USDL2Client::NewViewport( const FName Name )
{
    guard(USDL2Client::NewViewport);
    return new( this, Name )USDL2Viewport();
    unguard;
}

//
// Configuration change.
//
void USDL2Client::PostEditChange()
{
    guard(USDL2Client::PostEditChange);
    Super::PostEditChange();
    unguard;
}

//
// Enable or disable all viewport windows that have ShowFlags set (or all if ShowFlags=0).
//
void USDL2Client::EnableViewportWindows( DWORD ShowFlags, int DoEnable )
{
    guard(USDL2Client::EnableViewportWindows);
    /* no-op for SDL2 */
    unguard;
}

//
// Show or hide all viewport windows that have ShowFlags set (or all if ShowFlags=0).
//
void USDL2Client::ShowViewportWindows( DWORD ShowFlags, int DoShow )
{
    guard(USDL2Client::ShowViewportWindows);
    /* no-op for SDL2 */
    unguard;
}

//
// Make this viewport the current one.
// If Viewport=0, makes no viewport the current one.
//
void USDL2Client::MakeCurrent( UViewport* InViewport )
{
    guard(USDL2Client::MakeCurrent);
    for( INT i=0; i<Viewports.Num(); i++ )
    {
        UViewport* OldViewport = Viewports(i);
        if( OldViewport->Current && OldViewport!=InViewport )
        {
            OldViewport->Current = 0;
            OldViewport->UpdateWindowFrame();
        }
    }
    if( InViewport )
    {
        LastCurrent = InViewport;
        InViewport->Current = 1;
        InViewport->UpdateWindowFrame();
    }
    unguard;
}

// Returns a pointer to the viewport that was last current.
UViewport* USDL2Client::GetLastCurrent()
{
    guard(USDL2Client::GetLastCurrent);
    return LastCurrent;
    unguard;
}

/*-----------------------------------------------------------------------------
    The End.
-----------------------------------------------------------------------------*/
