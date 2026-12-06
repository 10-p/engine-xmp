/*=============================================================================
    SDL2Viewport.cpp: USDL2Viewport, the SDL2 viewport on every target.
    Adapted from SDLDrv's SDLViewport.cpp (the UE2 interface) and UE1's NSDLViewport.cpp (the SDL2 calls).
=============================================================================*/

#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
// The worker creates and presents its own WebGL context (ResizeViewport). Included before the engine headers:
// emscripten/html5.h pulls in <time.h>, whose clock() declaration UnFile.h's clock(Timer) macro would mangle.
#include <stdint.h>
#include <emscripten/html5.h>
#include <emscripten/html5_webgl.h>
#endif

#if defined(__ANDROID__)
#include <jni.h>
#endif

#include "SDL2Drv.h"
#include "UnCon.h"
#if defined(__EMSCRIPTEN__)
#include <emscripten/em_asm.h>   // WebPadPressed (a pad's first press)
#endif

#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
#include <math.h>
// The canvas backing store follows the canvas's device-pixel size. SDL2's Emscripten backend reports the CSS size
// (its pixel_ratio is 1 without SDL_WINDOW_ALLOW_HIGHDPI); passing the device size on to SetRes -> ResizeViewport ->
// SDL_SetWindowSize makes SDL size the backing store to it, report it from SDL_GetWindowSize and rescale menu mouse
// coordinates. Both calls are proxied to the main thread. Returns false when the box reads 0x0 (display:none), so
// the caller keeps SDL's own numbers.
static UBOOL ufrontCanvasDevicePixelSize( INT& OutW, INT& OutH )
{
    double CssW = 0.0, CssH = 0.0;
    if( emscripten_get_element_css_size( "#canvas", &CssW, &CssH ) != EMSCRIPTEN_RESULT_SUCCESS )
        return 0;
    const double Dpr = emscripten_get_device_pixel_ratio();
    // lround, not floor: a 1000.8 css box at 1.25 is 1251 device pixels.
    const INT W = (INT)lround( CssW * Dpr ), H = (INT)lround( CssH * Dpr );
    if( W <= 0 || H <= 0 )
        return 0;
    OutW = W; OutH = H;
    return 1;
}
#endif

#if !defined(__EMSCRIPTEN__)
// The size borderless fullscreen gives the window: the desktop mode of its display (the first display before the
// window exists). X and Y stay as they are when SDL cannot tell.
static void BorderlessSize( SDL_Window* Window, INT& X, INT& Y )
{
    SDL_DisplayMode Desktop;
    if( SDL_GetDesktopDisplayMode( Window ? SDL_GetWindowDisplayIndex( Window ) : 0, &Desktop ) == 0 )
    {
        X = Desktop.w;
        Y = Desktop.h;
    }
}
#endif


/*-----------------------------------------------------------------------------
    Class implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(USDL2Viewport);

/*-----------------------------------------------------------------------------
    Static data.
-----------------------------------------------------------------------------*/

//
// SDL2 scancode to EInputKey translation map.
//
BYTE USDL2Viewport::KeyMap[SDL2DRV_MAX_SCANCODES];

//
// SDL_BUTTON_ -> EInputKey translation map.
// UE2 supports IK_Mouse4/IK_Mouse5 (unlike UE1 which maps to IK_None).
//
const BYTE USDL2Viewport::MouseButtonMap[6] =
{
    /* invalid           */ IK_None,
    /* SDL_BUTTON_LEFT   */ IK_LeftMouse,
    /* SDL_BUTTON_MIDDLE */ IK_MiddleMouse,
    /* SDL_BUTTON_RIGHT  */ IK_RightMouse,
    /* SDL_BUTTON_X1     */ IK_Mouse4,
    /* SDL_BUTTON_X2     */ IK_Mouse5
};

// The Enter of Alt+Enter is held: it toggled the full screen, so its auto-repeat and its release go nowhere (the
// menus and the console act on Enter).
static UBOOL GToggleEnterHeld = 0;

#if defined(__ANDROID__)
/*-----------------------------------------------------------------------------
    Android touch overlay (engine-ut2004's, for this game's bindings).

    GameActivity's overlay (a move stick on the left half, drag-look on the right, FIRE, ALTFIRE, JUMP, CROUCH,
    NEXTWEAPON, MENU) and GyroAim run on Android's UI thread and call the JNI functions below, which only store what
    they ask for; UpdateInput applies it on the engine thread once a tick:
      move stick    -> the player's aStrafe and aBaseY, as the strafe and move keys held at the stick's tilt
      drag-look     -> IK_MouseX / IK_MouseY, as the mouse
      FIRE/ALTFIRE  -> IK_LeftMouse / IK_RightMouse (Fire, AltFire)
      JUMP/CROUCH   -> IK_Space / IK_C (Jump, Duck)
      NEXTWEAPON    -> IK_RightBracket (NextWeapon), pressed and released
      MENU          -> IK_Escape (SendEvent ShowMenus)
      gyro          -> the player's aTurn and aLookUp, in whole rotation units
    The overlay stands aside while a menu is up, so a touch reaches SDL as a mouse click, and the menu's cursor is
    put under the finger (UpdateInput, SDL_MOUSEMOTION).
-----------------------------------------------------------------------------*/

// The overlay's button ids (GameActivity.TouchOverlayView).
enum EAndroidTouchButton
{
    ATB_Fire       = 0,
    ATB_AltFire    = 1,
    ATB_Jump       = 2,
    ATB_Crouch     = 3,
    ATB_NextWeapon = 4,
    ATB_Menu       = 5,
};

// What the UI thread stores, under one lock: the stick (right and down, -1 to 1), the drag and the gyro's turn since
// the last tick (pixels; degrees right and up), and the button presses and releases in order, so that a tap between
// two ticks still counts.
struct FAndroidButtonEdge { INT Key; INT Action; };
static SDL_SpinLock         GAndroidTouchLock = 0;
static FLOAT                GAndroidMove[2] = { 0.f, 0.f };
static FLOAT                GAndroidLook[2] = { 0.f, 0.f };
static FLOAT                GAndroidGyro[2] = { 0.f, 0.f };
static FAndroidButtonEdge   GAndroidEdges[64];
static INT                  GAndroidEdgeCount = 0;

// The engine thread's: whether a menu is up (read by the overlay), the gyro's degrees waiting for the player's tick and
// the fractions of a rotation unit not applied yet, the time of the last update.
static volatile bool        GAndroidMenuVisible = false;
// A touch's presses and releases on a menu, held back to the next tick: the menu finds what is under its cursor once a
// tick, after the touch has moved the cursor there.
static FAndroidButtonEdge   GAndroidTouchClicks[16];
static INT                  GAndroidTouchClickCount = 0;
static FLOAT                GAndroidGyroPending[2] = { 0.f, 0.f };
static FLOAT                GAndroidGyroCarry[2] = { 0.f, 0.f };
static DOUBLE               GAndroidGyroTickTime = 0.0;

static void AndroidQueueButton( INT Key, EInputAction Action )
{
    SDL_AtomicLock( &GAndroidTouchLock );
    if( GAndroidEdgeCount < ARRAY_COUNT(GAndroidEdges) )
    {
        GAndroidEdges[GAndroidEdgeCount].Key    = Key;
        GAndroidEdges[GAndroidEdgeCount].Action = Action;
        GAndroidEdgeCount++;
    }
    SDL_AtomicUnlock( &GAndroidTouchLock );
}

// Degrees as whole rotation units (65536 a turn, toward zero), the fraction carried to the next tick.
static INT AndroidGyroUnits( FLOAT Degrees, FLOAT& Carry )
{
    const FLOAT Units = Degrees * ( 65536.f / 360.f ) + Carry;
    const INT Whole = (INT)Units;
    Carry = Units - (FLOAT)Whole;
    return Whole;
}

// The axis value that turns exactly Units when the script turns UnitsPerAxis times the axis, cut to whole units: half
// a unit past it, so the cut lands on it.
static FLOAT AndroidGyroAxis( INT Units, FLOAT UnitsPerAxis )
{
    if( Units == 0 )
        return 0.f;
    return ( (FLOAT)Units + ( Units > 0 ? 0.5f : -0.5f ) ) / UnitsPerAxis;
}

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_unreal2_android_GameActivity_nativeIsMenuVisible( JNIEnv*, jclass )
{
    return GAndroidMenuVisible ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_unreal2_android_GameActivity_nativeTouchAxis( JNIEnv*, jclass, jint Axis, jfloat Value )
{
    // Axis 0 is the stick's right, 1 its down.
    if( Axis != 0 && Axis != 1 )
        return;
    SDL_AtomicLock( &GAndroidTouchLock );
    GAndroidMove[Axis] = Value;
    SDL_AtomicUnlock( &GAndroidTouchLock );
}

JNIEXPORT void JNICALL
Java_com_unreal2_android_GameActivity_nativeTouchLook( JNIEnv*, jclass, jfloat DX, jfloat DY )
{
    SDL_AtomicLock( &GAndroidTouchLock );
    GAndroidLook[0] += DX;
    GAndroidLook[1] += DY;
    SDL_AtomicUnlock( &GAndroidTouchLock );
}

JNIEXPORT void JNICALL
Java_com_unreal2_android_GameActivity_nativeGyroLook( JNIEnv*, jclass, jfloat YawDegrees, jfloat PitchDegrees )
{
    SDL_AtomicLock( &GAndroidTouchLock );
    GAndroidGyro[0] += YawDegrees;
    GAndroidGyro[1] += PitchDegrees;
    SDL_AtomicUnlock( &GAndroidTouchLock );
}

JNIEXPORT void JNICALL
Java_com_unreal2_android_GameActivity_nativeTouchButton( JNIEnv*, jclass, jint Button, jboolean Down )
{
    INT Key;
    switch( Button )
    {
    case ATB_Fire:       Key = IK_LeftMouse;    break;
    case ATB_AltFire:    Key = IK_RightMouse;   break;
    case ATB_Jump:       Key = IK_Space;        break;
    case ATB_Crouch:     Key = IK_C;            break;
    case ATB_NextWeapon: Key = IK_RightBracket; break;
    case ATB_Menu:       Key = IK_Escape;       break;
    default: return;
    }
    // Next weapon is one press and release on the button's down edge.
    if( Button == ATB_NextWeapon )
    {
        if( Down )
        {
            AndroidQueueButton( Key, IST_Press );
            AndroidQueueButton( Key, IST_Release );
        }
        return;
    }
    AndroidQueueButton( Key, Down ? IST_Press : IST_Release );
}

} // extern "C"
#endif

/*-----------------------------------------------------------------------------
    Game pads: SDL's game controllers, on every target (in a browser the Gamepad API's pads, the frontend's
    on-screen gamepad among them). One pad is in use, the first connected; [SDL2Drv.SDL2Client] UseGamepad turns
    pads off and on. In play a pad gives keys, which the user ini binds ([Engine.Input], DefUser.ini):
      left stick    -> JoyX (right) and JoyY (forward): out of its radial dead zone its direction at full length, as
                       the movement keys give; tilted less than PadWalkTilt it walks (a bit of the player's bRun)
      right stick   -> JoyU (right) and JoyV (up), each past its axis's dead zone, as rates
      triggers      -> Joy1 (right), Joy3 (left)
      buttons       -> GPadButtonMap; Start is Escape (the menus; it skips a cut-scene)
      D-pad         -> the digit keys 1 (up), 2 (right), 3 (down), 4 (left): the weapons the keyboard's digits
                       select, and a conversation's numbered choices (U2Dialog's player controller reads the digits)
    While a menu is up (MenuShown) the left stick moves the menu's cursor, A and the right trigger are the left mouse
    button, the left trigger the right one and B is Escape; every other button keeps its key. The sticks and triggers
    are read from the pad's state every tick, after the events: SDL's Emscripten joystick driver reports no axis
    values when a pad is opened, so SDL takes the first value an axis reports as its rest and posts no event for it.
-----------------------------------------------------------------------------*/

static const FLOAT GPadDeadZone     = 0.12f;  // the sticks' dead zone (the frontend's on-screen gamepad starts past it)
static const FLOAT GPadTriggerPress = 0.35f;  // a trigger is down past this
static const BYTE  GPadWalkBit      = 0x40;   // the move stick's bit of the player's bRun: its walk

// The retail game's joystick axis keys (its EInputKey, Engine.Console; what the stock WinDrv sends). XMP's IK_JoyX and
// IK_JoyY are at 0xF0.
enum { IK_PadJoyX = 0xE0, IK_PadJoyY = 0xE1, IK_PadJoyU = 0xE8, IK_PadJoyV = 0xE9 };

// SDL_CONTROLLER_BUTTON_* -> the key it gives in play, with DefUser.ini's binding of it.
static const BYTE GPadButtonMap[SDL_CONTROLLER_BUTTON_MAX] =
{
    /* A             */ IK_Joy2,    // Jump
    /* B             */ IK_Joy4,    // Duck
    /* X             */ IK_Joy5,    // Use
    /* Y             */ IK_Joy6,    // Reload
    /* BACK          */ IK_Joy7,    // the objectives
    /* GUIDE         */ IK_None,
    /* START         */ IK_Escape,  // the menus
    /* LEFTSTICK     */ IK_Joy8,    // Walking (held)
    /* RIGHTSTICK    */ IK_Joy9,    // CenterView
    /* LEFTSHOULDER  */ IK_Joy11,   // PrevWeapon | ZoomIn
    /* RIGHTSHOULDER */ IK_Joy12,   // NextWeapon | ZoomOut
    /* DPAD_UP       */ IK_1,
    /* DPAD_DOWN     */ IK_3,
    /* DPAD_LEFT     */ IK_4,
    /* DPAD_RIGHT    */ IK_2,
};
static const BYTE GPadRightTrigger  = IK_Joy1;  // Fire
static const BYTE GPadLeftTrigger   = IK_Joy3;  // AltFire

static SDL_GameController* GPad = NULL;     // the pad in use
static BYTE  GPadDown[SDL_CONTROLLER_BUTTON_MAX];   // the key each held button's press gave (IK_None: up)
static BYTE  GPadRT = IK_None;              // the key the right trigger's press gave, IK_None while it is up
static BYTE  GPadLT = IK_None;              // the left trigger's
static UBOOL GPadsOn = 1;                   // UseGamepad as last seen
static UBOOL GPadWalking = 0;               // the move stick's walk bit is set
#if defined(__EMSCRIPTEN__)
// The keys a pad's held-at-connect press gave the game: SDL never reports their release (it never saw them go down),
// so they are a tap, released at the next tick. (A trigger's is a tap by itself: the next read of its state says up.)
static BYTE  GPadHeldTap[32];
static INT   GPadHeldTapNum = 0;
#endif

// A menu is up: the console does not draw the world (the game's menus hide the level and pause it) or the level is
// paused (the objectives, the Pause key).
static UBOOL MenuShown( USDL2Viewport* V )
{
    return V->bShowWindowsMouse || ( V->Console && V->Console->bNoDrawWorld )
        || ( V->Actor && V->Actor->XLevel && V->Actor->XLevel->IsPaused() );
}

static SDL_JoystickID PadInstance( SDL_GameController* Pad )
{
    return Pad ? SDL_JoystickInstanceID( SDL_GameControllerGetJoystick( Pad ) ) : -1;
}

// A pad control's key goes down or up. Escape is also the character the menus and the console read.
static void PadKey( USDL2Viewport* V, BYTE Key, EInputAction Action )
{
    V->CauseInputEvent( Key, Action );
    if( Key == IK_Escape && Action == IST_Press )
        V->TypeKey( IK_Escape );
}

// The key a pad button gives: in a menu A is the left mouse button and B is Escape, every other button its key in play.
static BYTE PadButtonKey( INT Button, UBOOL Menu )
{
    if( Menu && Button == SDL_CONTROLLER_BUTTON_A )
        return IK_LeftMouse;
    if( Menu && Button == SDL_CONTROLLER_BUTTON_B )
        return IK_Escape;
    return ( Button >= 0 && Button < SDL_CONTROLLER_BUTTON_MAX ) ? GPadButtonMap[Button] : IK_None;
}

// The key a trigger gives: in play its own, in a menu a mouse button.
static BYTE PadTriggerKey( UBOOL Right, UBOOL Menu )
{
    if( Menu )
        return Right ? IK_LeftMouse : IK_RightMouse;
    return Right ? GPadRightTrigger : GPadLeftTrigger;
}

// The pad in use leaves (removed, UseGamepad off, another taking its place): every key it holds is let go.
static void ClosePad( USDL2Viewport* V )
{
    if( GPad )
        SDL_GameControllerClose( GPad );
    GPad = NULL;
    for( INT b=0; b<SDL_CONTROLLER_BUTTON_MAX; b++ )
        if( GPadDown[b] != IK_None )
        {
            PadKey( V, GPadDown[b], IST_Release );
            GPadDown[b] = IK_None;
        }
    if( GPadRT != IK_None )
    {
        PadKey( V, GPadRT, IST_Release );
        GPadRT = IK_None;
    }
    if( GPadLT != IK_None )
    {
        PadKey( V, GPadLT, IST_Release );
        GPadLT = IK_None;
    }
}

// The game controller at this device index becomes the pad in use. (NAME_Log: the inis suppress Init once the engine
// is up, and a pad comes at any time.)
static UBOOL OpenPad( USDL2Viewport* V, INT DeviceIndex )
{
    SDL_GameController* Pad = SDL_GameControllerOpen( DeviceIndex );
    if( !Pad )
    {
        debugf( NAME_Log, TEXT("SDL2: game pad %i could not be opened: %s"), DeviceIndex, appFromAnsi(SDL_GetError()) );
        return 0;
    }
    if( GPad )
        ClosePad( V );
    GPad = Pad;
    const char* Name = SDL_GameControllerName( GPad );
    debugf( NAME_Log, TEXT("SDL2: game pad connected: %s"), Name ? appFromAnsi(Name) : TEXT("(no name)") );
    return 1;
}

// With no pad in use, the first game controller present.
static void OpenFirstPad( USDL2Viewport* V )
{
    for( INT i=0; i<SDL_NumJoysticks() && !GPad; i++ )
        if( SDL_IsGameController( i ) )
            OpenPad( V, i );
}

#if defined(__EMSCRIPTEN__)
//
// The buttons pressed right now on the browser's first listed pad named Id (bit i = Gamepad.buttons[i].pressed, the
// W3C "standard" layout), 0 if none. A browser lists a pad only at its first press, and that press is already down in
// the snapshot SDL's Emscripten driver keeps as the pad's starting state (it reports changes only), so SDL never
// reports it: it is read once at the connect, on the page's main thread (the engine runs on a worker). (In the EM_ASM
// block: no top-level commas and no // comments.)
//
static DWORD WebPadPressed( const char* Id )
{
    return (DWORD)MAIN_THREAD_EM_ASM_INT({
        if (typeof navigator === 'undefined' || !navigator.getGamepads) return 0;
        var id = UTF8ToString($0);
        var pads = navigator.getGamepads();
        for (var i = 0; i < pads.length; i++) {
            var g = pads[i];
            if (!g || g.id !== id || !g.buttons) continue;
            var m = 0;
            for (var b = 0; b < g.buttons.length && b < 31; b++)
                if (g.buttons[b] && g.buttons[b].pressed) m = m | (1 << b);
            return m;
        }
        return 0;
    }, Id );
}

// The press that made the browser list the pad, given to the game as a tap.
static void PadHeldAtConnect( USDL2Viewport* V )
{
    const char* Id = SDL_JoystickName( SDL_GameControllerGetJoystick( GPad ) );
    const DWORD Held = Id ? WebPadPressed( Id ) : 0;
    static const INT W3CToSDL[17] =
    {
        SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, -1, -1,
        SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
        SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_GUIDE,
    };
    const UBOOL Menu = MenuShown( V );
    for( INT b=0; b<17; b++ )
    {
        if( !(Held & (1u << b)) )
            continue;
        // A trigger is a button in the browser's layout, an axis in SDL's.
        const BYTE Key = ( b == 6 || b == 7 ) ? PadTriggerKey( b == 7, Menu ) : PadButtonKey( W3CToSDL[b], Menu );
        if( Key != IK_None && GPadHeldTapNum < ARRAY_COUNT(GPadHeldTap) )
        {
            PadKey( V, Key, IST_Press );
            GPadHeldTap[GPadHeldTapNum++] = Key;
        }
    }
    if( Held )
        debugf( NAME_Log, TEXT("SDL2: buttons held at the connect given to the game: 0x%x"), Held );
}
#endif

// Before the tick's events: the held-at-connect taps end, and UseGamepad is applied (read every tick, so that
// `set ini:Engine.Engine.ViewportManager UseGamepad ...` takes effect at once; back on, the first pad present opens).
static void PadTickStart( USDL2Viewport* V )
{
#if defined(__EMSCRIPTEN__)
    for( INT k=0; k<GPadHeldTapNum; k++ )
        PadKey( V, GPadHeldTap[k], IST_Release );
    GPadHeldTapNum = 0;
#endif
    const UBOOL On = V->GetOuterUSDL2Client()->UseGamepad != 0;
    if( On != GPadsOn )
    {
        GPadsOn = On;
        debugf( NAME_Log, TEXT("SDL2: game pads %s (UseGamepad)"), On ? TEXT("on") : TEXT("off") );
        if( !On )
        {
            if( GPad )
                ClosePad( V );
        }
        else
            OpenFirstPad( V );
    }
}

// A pad event of SDL's.
static void PadEvent( USDL2Viewport* V, const SDL_Event& Ev )
{
    switch( Ev.type )
    {
    case SDL_CONTROLLERDEVICEADDED:
        // (UseGamepad off: the pad stays closed, and opens when the switch comes back on.)
        if( !GPad && V->GetOuterUSDL2Client()->UseGamepad && SDL_IsGameController( Ev.cdevice.which )
            && OpenPad( V, Ev.cdevice.which ) )
        {
#if defined(__EMSCRIPTEN__)
            PadHeldAtConnect( V );
#endif
        }
        break;

    case SDL_CONTROLLERDEVICEREMOVED:
        if( !GPad || Ev.cdevice.which != PadInstance( GPad ) )
            break;
        ClosePad( V );
        debugf( NAME_Log, TEXT("SDL2: game pad disconnected") );
        if( V->GetOuterUSDL2Client()->UseGamepad )
            OpenFirstPad( V );
        break;

    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
    {
        if( !GPad || Ev.cbutton.which != PadInstance( GPad ) || Ev.cbutton.button >= SDL_CONTROLLER_BUTTON_MAX )
            break;
        // The release gives the key the press gave, whatever shows meanwhile.
        BYTE& Down = GPadDown[Ev.cbutton.button];
        if( Ev.type == SDL_CONTROLLERBUTTONDOWN && Down == IK_None )
        {
            Down = PadButtonKey( Ev.cbutton.button, MenuShown( V ) );
            if( Down != IK_None )
                PadKey( V, Down, IST_Press );
        }
        else if( Ev.type == SDL_CONTROLLERBUTTONUP && Down != IK_None )
        {
            PadKey( V, Down, IST_Release );
            Down = IK_None;
        }
        break;
    }
    }
}

// A stick axis past its dead zone, rescaled from the zone's edge: -1 to 1.
static FLOAT PadAxis( FLOAT Value )
{
    if( Abs(Value) < GPadDeadZone )
        return 0.f;
    const FLOAT S = ( Value > 0.f ? Value - GPadDeadZone : Value + GPadDeadZone ) / ( 1.f - GPadDeadZone );
    return Clamp( S, -1.f, 1.f );
}

// The menu's cursor moved by the pad for this tick (X, Y: -1 to 1, screen right and down), across the viewport's
// width in PadCursorSeconds at full tilt. The free mouse places the cursor (UMouseCursor reads WindowsMouseX/Y while
// the mouse is not captured), the captured one moves it MouseSpeed times its axes: both are moved.
static void MovePadCursor( USDL2Viewport* V, FLOAT X, FLOAT Y, FLOAT DeltaSeconds )
{
    USDL2Client* C = V->GetOuterUSDL2Client();
    const FLOAT Step = V->SizeX / Max( C->PadCursorSeconds, 0.1f ) * DeltaSeconds;
    const FLOAT DX = X * Step, DY = Y * Step;
    if( V->bWindowsMouseAvailable )
    {
        V->WindowsMouseX = Clamp( V->WindowsMouseX + DX, 0.f, (FLOAT)V->SizeX );
        V->WindowsMouseY = Clamp( V->WindowsMouseY + DY, 0.f, (FLOAT)V->SizeY );
    }
    const FLOAT Speed = C->MouseSpeed > 0.f ? C->MouseSpeed : 1.f;
    if( DX != 0.f )
        V->CauseInputEvent( IK_MouseX, IST_Axis, +DX / Speed );
    if( DY != 0.f )
        V->CauseInputEvent( IK_MouseY, IST_Axis, -DY / Speed );  // screen down is the mouse's Y negative
}

// After the tick's events: the triggers and the sticks from the pad's state. The sticks are rates: the bindings'
// SpeedBase times this tick's DeltaSeconds and the stick, which ReadInput turns into the tick's axis (x 20 / dt), so
// full tilt is a movement key's Speed=300 and the same at any frame rate.
static void PadAxes( USDL2Viewport* V, FLOAT DeltaSeconds )
{
    UBOOL Walk = 0;
    if( GPad )
    {
        const UBOOL Menu = MenuShown( V );
        const FLOAT Scale = 1.f / 32767.f;
        const UBOOL RT = SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT ) * Scale > GPadTriggerPress;
        const UBOOL LT = SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_TRIGGERLEFT ) * Scale > GPadTriggerPress;
        if( RT && GPadRT == IK_None )
        {
            GPadRT = PadTriggerKey( 1, Menu );
            PadKey( V, GPadRT, IST_Press );
        }
        else if( !RT && GPadRT != IK_None )
        {
            PadKey( V, GPadRT, IST_Release );
            GPadRT = IK_None;
        }
        if( LT && GPadLT == IK_None )
        {
            GPadLT = PadTriggerKey( 0, Menu );
            PadKey( V, GPadLT, IST_Press );
        }
        else if( !LT && GPadLT != IK_None )
        {
            PadKey( V, GPadLT, IST_Release );
            GPadLT = IK_None;
        }

        // The move stick's dead zone is radial.
        const FLOAT SX = Clamp( SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_LEFTX ) * Scale, -1.f, 1.f );
        const FLOAT SY = Clamp( SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_LEFTY ) * Scale, -1.f, 1.f );
        const FLOAT Length = appSqrt( SX * SX + SY * SY );
        const FLOAT Tilt = Min( Length, 1.f );
        const UBOOL Out = Length > 0.f && Tilt >= GPadDeadZone;
        if( DeltaSeconds > 0.f && Menu )
        {
            if( Out )
            {
                const FLOAT S = ( Tilt - GPadDeadZone ) / ( 1.f - GPadDeadZone ) / Length;
                MovePadCursor( V, SX * S, SY * S, DeltaSeconds );
            }
        }
        else if( DeltaSeconds > 0.f )
        {
            if( Out )
            {
                V->CauseInputEvent( IK_PadJoyX, IST_Axis, SX / Length * DeltaSeconds );
                V->CauseInputEvent( IK_PadJoyY, IST_Axis, -SY / Length * DeltaSeconds );   // stick up is forward
                Walk = Tilt < V->GetOuterUSDL2Client()->PadWalkTilt;
            }
            const FLOAT Yaw   = PadAxis( SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_RIGHTX ) * Scale );
            const FLOAT Pitch = PadAxis( SDL_GameControllerGetAxis( GPad, SDL_CONTROLLER_AXIS_RIGHTY ) * Scale );
            if( Yaw != 0.f )
                V->CauseInputEvent( IK_PadJoyU, IST_Axis, Yaw * DeltaSeconds );
            if( Pitch != 0.f )
                V->CauseInputEvent( IK_PadJoyV, IST_Axis, -Pitch * DeltaSeconds );          // stick up looks up
        }
    }
    // The walk is one bit of the player's walk button (bRun), apart from the 1 the Walking key sets: that key's press
    // and release overwrite the byte, and the stick sets its bit again at the next tick.
    if( V->Actor && ( Walk || GPadWalking ) )
    {
        if( Walk )
            V->Actor->bRun |= GPadWalkBit;
        else
            V->Actor->bRun &= ~GPadWalkBit;
    }
    GPadWalking = Walk;
}

#if !defined(__EMSCRIPTEN__)
/*-----------------------------------------------------------------------------
    VIRTUALPAD: a virtual game controller (SDL's virtual joystick) as the pad in use, for a test with no pad attached
    (a test run's -TESTEXEC). Everything from SDL's game controller on is the real path.
      VIRTUALPAD ATTACH | DETACH
      VIRTUALPAD BUTTON <SDL button name> <0|1>   a b x y back guide start leftstick rightstick leftshoulder
                                                  rightshoulder dpup dpdown dpleft dpright
      VIRTUALPAD AXIS <SDL axis name> <value>     leftx lefty rightx righty: -32768..32767 (y down is +);
                                                  lefttrigger righttrigger: 0..32767
-----------------------------------------------------------------------------*/

// Every SDL controller button and axis, in SDL's own order: with these masks SDL's mapping for a virtual controller
// makes joystick button/axis i controller button/axis i.
enum
{
    VPAD_BUTTONS    = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1,
    VPAD_AXES       = SDL_CONTROLLER_AXIS_MAX,
};
static SDL_Joystick*  GVirtualPad   = NULL;
static SDL_JoystickID GVirtualPadID = -1;

static void VirtualPadCommand( USDL2Viewport* V, const TCHAR* Cmd, FOutputDevice& Ar )
{
    if( ParseCommand(&Cmd,TEXT("ATTACH")) )
    {
        if( GVirtualPad )
        {
            Ar.Log( TEXT("VIRTUALPAD: attached already") );
            return;
        }
        SDL_VirtualJoystickDesc Desc;
        SDL_zero( Desc );
        Desc.version     = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        Desc.type        = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        Desc.naxes       = VPAD_AXES;
        Desc.nbuttons    = VPAD_BUTTONS;
        Desc.button_mask = (1u << VPAD_BUTTONS) - 1;
        Desc.axis_mask   = (1u << VPAD_AXES) - 1;
        Desc.name        = "VIRTUALPAD virtual pad";
        const INT Index = SDL_JoystickAttachVirtualEx( &Desc );
        if( Index < 0 )
        {
            Ar.Logf( TEXT("VIRTUALPAD: attach failed: %s"), appFromAnsi(SDL_GetError()) );
            return;
        }
        GVirtualPad   = SDL_JoystickOpen( Index );
        GVirtualPadID = GVirtualPad ? SDL_JoystickInstanceID( GVirtualPad ) : -1;
        // A trigger rests at the bottom of its raw range, which the controller reads as 0.
        if( GVirtualPad )
        {
            SDL_JoystickSetVirtualAxis( GVirtualPad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768 );
            SDL_JoystickSetVirtualAxis( GVirtualPad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768 );
        }
        Ar.Logf( TEXT("VIRTUALPAD: joystick %i, game controller %i"), Index, (INT)SDL_IsGameController(Index) );
        // It takes the place of the pad in use (its arrival, still queued, then opens nothing).
        if( V->GetOuterUSDL2Client()->UseGamepad )
            OpenPad( V, Index );
        return;
    }
    if( ParseCommand(&Cmd,TEXT("DETACH")) )
    {
        if( GVirtualPad )
        {
            SDL_JoystickClose( GVirtualPad );
            GVirtualPad = NULL;
            for( INT i=0; i<SDL_NumJoysticks(); i++ )
                if( SDL_JoystickGetDeviceInstanceID( i ) == GVirtualPadID )
                {
                    SDL_JoystickDetachVirtual( i );
                    break;
                }
            GVirtualPadID = -1;
        }
        Ar.Log( TEXT("VIRTUALPAD: detached") );
        return;
    }
    const UBOOL IsButton = ParseCommand(&Cmd,TEXT("BUTTON"));
    if( IsButton || ParseCommand(&Cmd,TEXT("AXIS")) )
    {
        FString Name;
        ParseToken( Cmd, Name, 0 );
        INT Value = appAtoi( Cmd );
        if( !GVirtualPad )
        {
            Ar.Log( TEXT("VIRTUALPAD: not attached") );
            return;
        }
        if( IsButton )
        {
            const SDL_GameControllerButton B = SDL_GameControllerGetButtonFromString( TCHAR_TO_ANSI(*Name) );
            if( B == SDL_CONTROLLER_BUTTON_INVALID || (INT)B >= (INT)VPAD_BUTTONS )
            {
                Ar.Logf( TEXT("VIRTUALPAD: no button %s"), *Name );
                return;
            }
            SDL_JoystickSetVirtualButton( GVirtualPad, B, Value ? SDL_PRESSED : SDL_RELEASED );
        }
        else
        {
            const SDL_GameControllerAxis A = SDL_GameControllerGetAxisFromString( TCHAR_TO_ANSI(*Name) );
            if( A == SDL_CONTROLLER_AXIS_INVALID )
            {
                Ar.Logf( TEXT("VIRTUALPAD: no axis %s"), *Name );
                return;
            }
            // SDL maps a trigger's whole raw range onto the controller's 0..32767.
            if( A == SDL_CONTROLLER_AXIS_TRIGGERLEFT || A == SDL_CONTROLLER_AXIS_TRIGGERRIGHT )
                Value = appRound( -32768.f + Clamp( Value, 0, 32767 ) * (65535.f / 32767.f) );
            SDL_JoystickSetVirtualAxis( GVirtualPad, A, (Sint16)Clamp( Value, -32768, 32767 ) );
        }
        return;
    }
    Ar.Log( TEXT("VIRTUALPAD: ATTACH, DETACH, BUTTON <name> <0|1> or AXIS <name> <value>") );
}
#endif


/*-----------------------------------------------------------------------------
    Key map initialization.
    Uses SDL2 scancodes (physical key positions) for layout-independent mapping.
    Adapted from NSDLViewport.cpp InitKeyMap, using UE2 EInputKey values.
-----------------------------------------------------------------------------*/

void USDL2Viewport::InitKeyMap()
{
    #define INIT_KEY_RANGE( AStart, AEnd, BStart, BEnd ) \
        for( DWORD Key = AStart; Key <= AEnd; ++Key ) KeyMap[Key] = BStart + ( Key - AStart )

    appMemset( KeyMap, 0, sizeof( KeyMap ) );

#if U2_RETAIL
    // Modifiers -- the retail WinDrv passes Windows' virtual keys: VK_SHIFT, VK_CONTROL, VK_MENU for either side, so
    // the game's bindings name Shift (Walking), Ctrl (Duck) and Alt.
    KeyMap[SDL_SCANCODE_LSHIFT] = IK_Shift;
    KeyMap[SDL_SCANCODE_RSHIFT] = IK_Shift;
    KeyMap[SDL_SCANCODE_LCTRL]  = IK_Ctrl;
    KeyMap[SDL_SCANCODE_RCTRL]  = IK_Ctrl;
#else
    // Modifiers -- UE2 has distinct IK_LShift/IK_RShift/IK_LControl/IK_RControl.
    KeyMap[SDL_SCANCODE_LSHIFT] = IK_LShift;
    KeyMap[SDL_SCANCODE_RSHIFT] = IK_RShift;
    KeyMap[SDL_SCANCODE_LCTRL]  = IK_LControl;
    KeyMap[SDL_SCANCODE_RCTRL]  = IK_RControl;
#endif
    KeyMap[SDL_SCANCODE_LALT]   = IK_Alt;
    KeyMap[SDL_SCANCODE_RALT]   = IK_Alt;

    // TTY / Navigation keys.
    KeyMap[SDL_SCANCODE_ESCAPE]    = IK_Escape;
    KeyMap[SDL_SCANCODE_RETURN]    = IK_Enter;
    KeyMap[SDL_SCANCODE_TAB]       = IK_Tab;
    KeyMap[SDL_SCANCODE_BACKSPACE] = IK_Backspace;
    KeyMap[SDL_SCANCODE_SPACE]     = IK_Space;
    KeyMap[SDL_SCANCODE_GRAVE]     = IK_Tilde;  // Console toggle key (backtick/tilde).

    // Arrow keys.
    KeyMap[SDL_SCANCODE_LEFT]  = IK_Left;
    KeyMap[SDL_SCANCODE_RIGHT] = IK_Right;
    KeyMap[SDL_SCANCODE_UP]    = IK_Up;
    KeyMap[SDL_SCANCODE_DOWN]  = IK_Down;

    // Navigation cluster.
    KeyMap[SDL_SCANCODE_HOME]     = IK_Home;
    KeyMap[SDL_SCANCODE_END]      = IK_End;
    KeyMap[SDL_SCANCODE_PAGEUP]   = IK_PageUp;
    KeyMap[SDL_SCANCODE_PAGEDOWN] = IK_PageDown;
    KeyMap[SDL_SCANCODE_INSERT]   = IK_Insert;
    KeyMap[SDL_SCANCODE_DELETE]   = IK_Delete;

    // Letters A-Z (range macro).
    INIT_KEY_RANGE( SDL_SCANCODE_A, SDL_SCANCODE_Z, IK_A, IK_Z );

    // Numbers 1-9 (range macro) and 0 (special case).
    INIT_KEY_RANGE( SDL_SCANCODE_1, SDL_SCANCODE_9, IK_1, IK_9 );
    KeyMap[SDL_SCANCODE_0] = IK_0;

    // Function keys F1-F12 (range macro).
    INIT_KEY_RANGE( SDL_SCANCODE_F1, SDL_SCANCODE_F12, IK_F1, IK_F12 );

    // Punctuation.
    KeyMap[SDL_SCANCODE_SEMICOLON]    = IK_Semicolon;
    KeyMap[SDL_SCANCODE_EQUALS]       = IK_Equals;
    KeyMap[SDL_SCANCODE_COMMA]        = IK_Comma;
    KeyMap[SDL_SCANCODE_MINUS]        = IK_Minus;
    KeyMap[SDL_SCANCODE_PERIOD]       = IK_Period;
    KeyMap[SDL_SCANCODE_SLASH]        = IK_Slash;
    KeyMap[SDL_SCANCODE_BACKSLASH]    = IK_Backslash;
    KeyMap[SDL_SCANCODE_LEFTBRACKET]  = IK_LeftBracket;
    KeyMap[SDL_SCANCODE_RIGHTBRACKET] = IK_RightBracket;
    KeyMap[SDL_SCANCODE_APOSTROPHE]   = IK_SingleQuote;

    // Numpad 1-9 (range macro), 0 and extras.
    INIT_KEY_RANGE( SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_9, IK_NumPad1, IK_NumPad9 );
    KeyMap[SDL_SCANCODE_KP_0]        = IK_NumPad0;
    KeyMap[SDL_SCANCODE_KP_PERIOD]   = IK_NumPadPeriod;
    KeyMap[SDL_SCANCODE_KP_ENTER]    = IK_Enter;
    KeyMap[SDL_SCANCODE_KP_MULTIPLY] = IK_GreyStar;
    KeyMap[SDL_SCANCODE_KP_PLUS]     = IK_GreyPlus;
    KeyMap[SDL_SCANCODE_KP_MINUS]    = IK_GreyMinus;
    KeyMap[SDL_SCANCODE_KP_DIVIDE]   = IK_GreySlash;

    // Lock keys and misc.
    KeyMap[SDL_SCANCODE_CAPSLOCK]     = IK_CapsLock;
    KeyMap[SDL_SCANCODE_NUMLOCKCLEAR] = IK_NumLock;
    KeyMap[SDL_SCANCODE_SCROLLLOCK]   = IK_ScrollLock;
    KeyMap[SDL_SCANCODE_PAUSE]        = IK_Pause;
    KeyMap[SDL_SCANCODE_PRINTSCREEN]  = IK_PrintScrn;

    #undef INIT_KEY_RANGE
}

/*-----------------------------------------------------------------------------
    USDL2Viewport Init/Exit.
-----------------------------------------------------------------------------*/

//
// Constructor.
//
USDL2Viewport::USDL2Viewport()
:   UViewport()
{
    guard(USDL2Viewport::USDL2Viewport);
    Window              = NULL;
    GLContext           = NULL;
    BlitFlags           = 0;
    ViewportButtonFlags = 0;
#if U2_RETAIL
    MouseCaptured       = 0;
#endif
    unguard;
}

//
// Destroy.
//
#if defined(__EMSCRIPTEN__)
// SHOT on the web: the viewport whose next finished frame is read, before the browser shows the WebGL drawing buffer
// and clears it (Unlock).
static USDL2Viewport* GPendingShot = NULL;
#endif

SDL2DRV_API UBOOL (*GSDL2ProgramExec)( const TCHAR* Cmd, FOutputDevice& Ar ) = NULL;

void USDL2Viewport::Destroy()
{
    guard(USDL2Viewport::Destroy);
#if defined(__EMSCRIPTEN__)
    if( GPendingShot == this )
        GPendingShot = NULL;
#endif
    // The pad in use is closed with the viewport, its keys let go of with the input system.
    if( GPad )
    {
        SDL_GameControllerClose( GPad );
        GPad = NULL;
        appMemzero( GPadDown, sizeof(GPadDown) );
        GPadRT = GPadLT = IK_None;
    }
    // The render device leaves while the window's GL context exists (UViewport::Destroy would make it leave after
    // CloseWindow): its textures are deleted through GL, and gl4es looks the OpenGL ES functions up through SDL then.
    if( RenDev )
    {
        RenDev->Exit( this );
        if( RenDev != GetOuterUClient()->Engine->GRenDev )
            delete RenDev;
        RenDev = NULL;
    }
    CloseWindow();
    Super::Destroy();
    unguard;
}

//
// Error shutdown.
//
void USDL2Viewport::ShutdownAfterError()
{
    guard(USDL2Viewport::ShutdownAfterError);
    // The client's SDL_Quit closes the window and releases the mouse; no renderer or script call runs here.
    Super::ShutdownAfterError();
    unguard;
}

/*-----------------------------------------------------------------------------
    Locking.
-----------------------------------------------------------------------------*/

UBOOL USDL2Viewport::Lock( BYTE* HitData, INT* HitSize )
{
    guard(USDL2Viewport::Lock);
    return UViewport::Lock(HitData, HitSize);
    unguard;
}

void USDL2Viewport::Unlock()
{
    guard(USDL2Viewport::Unlock);
    UViewport::Unlock();
#if defined(__EMSCRIPTEN__)
    if( GPendingShot == this )
    {
        GPendingShot = NULL;
        UViewport::Exec( TEXT("SHOT"), *GLog );
    }
#endif
    unguard;
}

/*-----------------------------------------------------------------------------
    Command line.
-----------------------------------------------------------------------------*/

UBOOL USDL2Viewport::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
    guard(USDL2Viewport::Exec);
#if defined(__EMSCRIPTEN__)
    // SHOT waits for the next finished frame.
    {
        const TCHAR* Shot = Cmd;
        if( ParseCommand(&Shot,TEXT("SHOT")) )
        {
            GPendingShot = this;
            return 1;
        }
    }
#else
    {
        const TCHAR* Pad = Cmd;
        if( ParseCommand(&Pad,TEXT("VIRTUALPAD")) )
        {
            VirtualPadCommand( this, Pad, Ar );
            return 1;
        }
    }
#endif
    if( GSDL2ProgramExec && GSDL2ProgramExec( Cmd, Ar ) )
    {
        return 1;
    }
    if( UViewport::Exec( Cmd, Ar ) )
    {
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("ENDFULLSCREEN")) )
    {
        if( BlitFlags & BLIT_Fullscreen )
            EndFullscreen();
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("TOGGLEFULLSCREEN")) )
    {
        ToggleFullscreen();
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("GETCURRENTRES")) )
    {
        Ar.Logf( TEXT("%ix%i"), SizeX, SizeY );
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("GETCURRENTCOLORDEPTH")) )
    {
        Ar.Logf( TEXT("%i"), (ColorBytes?ColorBytes:2)*8 );
        return 1;
    }
#if !U2_RETAIL
    else if( ParseCommand(&Cmd,TEXT("GETCOLORDEPTH")) )
    {
        // (CE WinDrv.dll UWindowsViewport::Exec 0x111078d0) The depth the render device is set to.
        Ar.Log( (RenDev && RenDev->Use16bit) ? TEXT("16") : TEXT("32") );
        return 1;
    }
#endif
    else if( ParseCommand(&Cmd,TEXT("GETCOLORDEPTHS")) )
    {
        Ar.Log( TEXT("32") );
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("GETCURRENTRENDERDEVICE")) )
    {
        Ar.Log( RenDev ? RenDev->GetClass()->GetPathName() : TEXT("") );
        return 1;
    }
    else if( ParseCommand(&Cmd,TEXT("SUPPORTEDRESOLUTION")) )
    {
        INT     Width = 0,
                Height = 0,
                BitDepth = 0;
        UBOOL   Supported = 0;

        if(Parse(Cmd,TEXT("WIDTH="),Width) && Parse(Cmd,TEXT("HEIGHT="),Height) && Parse(Cmd,TEXT("BITDEPTH="),BitDepth))
        {
            // SDL2: window manager handles mode validation.
            Supported = 1;
        }

        Ar.Logf(TEXT("%u"),Supported);

        return 1;
    }

    else if( ParseCommand(&Cmd,TEXT("SETRES")) )
    {
        INT X=appAtoi(Cmd);
        const TCHAR* CmdTemp = appStrchr(Cmd,'x') ? appStrchr(Cmd,'x')+1 : appStrchr(Cmd,'X') ? appStrchr(Cmd,'X')+1 : TEXT("");
        INT Y=appAtoi(CmdTemp);
        Cmd = CmdTemp;
        CmdTemp = appStrchr(Cmd,'x') ? appStrchr(Cmd,'x')+1 : appStrchr(Cmd,'X') ? appStrchr(Cmd,'X')+1 : TEXT("");
        INT BPP=appAtoi(CmdTemp);
        Cmd = CmdTemp;
#if U2_RETAIL
        UBOOL   Fullscreen = IsFullscreen() || FullscreenOnly;
        if(appStrchr(Cmd,'w') || appStrchr(Cmd,'W'))
            Fullscreen = 0;
        else if(appStrchr(Cmd,'f') || appStrchr(Cmd,'F'))
            Fullscreen = 1;
#else
        // (CE WinDrv.dll UWindowsViewport::Exec 0x111078d0) The depth given is kept in the render device's settings
        // (no depth: the one set); FULLSCREEN= picks the mode.
        if( BPP == 16 )
            RenDev->Use16bit = 1;
        else if( BPP == 32 )
            RenDev->Use16bit = 0;
        else
            BPP = RenDev->Use16bit ? 16 : 32;
        RenDev->SaveConfig();
        UBOOL   Fullscreen = IsFullscreen();
        ParseUBOOL( Cmd, TEXT("FULLSCREEN="), Fullscreen );
        Fullscreen = Fullscreen || FullscreenOnly;
#endif
        if( X && Y )
        {
            INT ColorBytes = 0;
            switch( BPP )
            {
            case 16:
                ColorBytes = 2;
                break;
            case 24:
            case 32:
                ColorBytes = 4;
                break;
            }
            UBOOL Borderless = 0;
            INT DeviceX = X, DeviceY = Y;
#if !defined(__EMSCRIPTEN__)
            USDL2Client* C = GetOuterUSDL2Client();
            Borderless = Fullscreen && C->BorderlessFullscreen;
            if( Borderless )
                BorderlessSize( Window, DeviceX, DeviceY );
            else if( IsFullscreen() && C->BorderlessFullscreen && X == SizeX && Y == SizeY )
            {
                // Leaving borderless fullscreen at its own size (the Display page's Full Screen box) gives the
                // window back its size, as Alt+Enter does.
                DeviceX = X = C->WindowedViewportX;
                DeviceY = Y = C->WindowedViewportY;
            }
#endif
            // Borderless fullscreen keeps the display's size, and the GUI gets that size.
            if( Borderless && IsFullscreen() )
                debugf( NAME_Log, TEXT("SETRES %ix%i not applied: borderless fullscreen stays at %ix%i"), X, Y, SizeX, SizeY );
            else if( !RenDev->SetRes( this, DeviceX, DeviceY, Fullscreen || FullscreenOnly, ColorBytes ) )
                EndFullscreen();

        }
        return 1;
    }
#if !U2_RETAIL
    else if( ParseCommand(&Cmd,TEXT("TEMPSETRES")) )
    {
        // (CE WinDrv.dll UWindowsViewport::Exec 0x111078d0) SETRES that leaves the client's saved viewport size as
        // it was.
        INT X=appAtoi(Cmd);
        const TCHAR* CmdTemp = appStrchr(Cmd,'x') ? appStrchr(Cmd,'x')+1 : appStrchr(Cmd,'X') ? appStrchr(Cmd,'X')+1 : TEXT("");
        INT Y=appAtoi(CmdTemp);
        Cmd = CmdTemp;
        CmdTemp = appStrchr(Cmd,'x') ? appStrchr(Cmd,'x')+1 : appStrchr(Cmd,'X') ? appStrchr(Cmd,'X')+1 : TEXT("");
        INT BPP=appAtoi(CmdTemp);
        Cmd = CmdTemp;
        UBOOL   Fullscreen = IsFullscreen() || FullscreenOnly;
        if(appStrchr(Cmd,'w') || appStrchr(Cmd,'W'))
            Fullscreen = 0;
        else if(appStrchr(Cmd,'f') || appStrchr(Cmd,'F'))
            Fullscreen = 1;

        USDL2Client* Client = GetOuterUSDL2Client();
        INT SavedX = Fullscreen ? Client->FullscreenViewportX : Client->WindowedViewportX;
        INT SavedY = Fullscreen ? Client->FullscreenViewportY : Client->WindowedViewportY;
        if( X && Y )
        {
            INT ColorBytes = 0;
            switch( BPP )
            {
            case 16:
                ColorBytes = 2;
                break;
            case 24:
            case 32:
                ColorBytes = 4;
                break;
            }
            INT DeviceX = X, DeviceY = Y;
#if !defined(__EMSCRIPTEN__)
            // Borderless fullscreen keeps the display's size.
            if( Fullscreen && Client->BorderlessFullscreen )
                BorderlessSize( Window, DeviceX, DeviceY );
#endif
            if( !RenDev->SetRes( this, DeviceX, DeviceY, Fullscreen || FullscreenOnly, ColorBytes, 0 ) )
                EndFullscreen();
        }
        if( Fullscreen )
        {
            Client->FullscreenViewportX = SavedX;
            Client->FullscreenViewportY = SavedY;
        }
        else
        {
            Client->WindowedViewportX = SavedX;
            Client->WindowedViewportY = SavedY;
        }
        Client->SaveConfig();
        return 1;
    }
#endif

    else if( ParseCommand(&Cmd,TEXT("SETMOUSE")) )
    {
        const TCHAR* CmdTemp = Cmd;
        INT X, Y;

        X = appAtoi(CmdTemp);

        while( appIsDigit( *CmdTemp) )
            CmdTemp++;

        while( appIsSpace( *CmdTemp) )
            CmdTemp++;

        Y = appAtoi(CmdTemp);

        WindowsMouseX = X;
        WindowsMouseY = Y;
        if( Window )
            SDL_WarpMouseInWindow(Window, X, Y);
        return 1;
    }

    else return 0;
    unguard;
}

/*-----------------------------------------------------------------------------
    Window management.
-----------------------------------------------------------------------------*/

//
// Open this viewport's window.
//
void USDL2Viewport::OpenWindow( DWORD InParentWindow, UBOOL IsTemporary, INT NewX, INT NewY, INT OpenX, INT OpenY )
{
    guard(USDL2Viewport::OpenWindow);

    check(Actor);
    UBOOL DoRepaint=0, DoSetActive=0;
    USDL2Client* C = GetOuterUSDL2Client();

#if !defined(__EMSCRIPTEN__)
    // Not on the web: Align rounds up, and a backing store 1 px wider than the canvas box is a fractional
    // rescale in the browser (blur). PixoDrv, the only even-width consumer, is not in the web build.
    if( NewX!=INDEX_NONE )
        NewX = Align( NewX, 2 );
#endif

    // Create frame buffer.
    if( IsTemporary )
    {
        BlitFlags     = BLIT_Temporary;
        ColorBytes    = 2;
        SizeX         = NewX;
        SizeY         = NewY;
        ScreenPointer = (BYTE*)appMalloc( 2 * NewX * NewY, TEXT("TemporaryViewportData") );
    }

    // Create rendering device.
    if( !RenDev && !GIsEditor && ParseParam(appCmdLine(),TEXT("windowed")) )
        TryRenderDevice( TEXT("ini:Engine.Engine.RenderDevice"), NewX, NewY, 0 );
    if( !RenDev )
        TryRenderDevice( TEXT("ini:Engine.Engine.RenderDevice"), NewX, NewY, GIsEditor ? 0 : C->StartupFullscreen );

    // A render device that gets no window or GL context ends the game with its name rather than running without one.
    if( !RenDev )
        appErrorf( TEXT("Render device %s could not start: no window or GL context for it"),
            GConfig->GetStr( TEXT("Engine.Engine"), TEXT("RenderDevice"), TEXT("System") ) );
    RenDev->UpdateGamma( this );
    UpdateWindowFrame();

    unguard;
}

//
// Close a viewport window.
//
void USDL2Viewport::CloseWindow()
{
    guard(USDL2Viewport::CloseWindow);
    if( GLContext )
    {
        SDL_GL_DeleteContext( GLContext );
        GLContext = NULL;
    }
    if( Window )
    {
        SDL_DestroyWindow( Window );
        Window = NULL;
    }
    unguard;
}

/*-----------------------------------------------------------------------------
    USDL2Viewport operations.
-----------------------------------------------------------------------------*/

//
// Repaint the viewport.
//
void USDL2Viewport::Repaint( UBOOL Blit )
{
    guard(USDL2Viewport::Repaint);
    GetOuterUSDL2Client()->Engine->Draw( this, Blit );
    unguard;
}

//
// Return whether fullscreen.
//
UBOOL USDL2Viewport::IsFullscreen()
{
    guard(USDL2Viewport::IsFullscreen);
    return (BlitFlags & BLIT_Fullscreen) ? 1 : 0;
    unguard;
}

//
// Set the mouse cursor.
//
void USDL2Viewport::SetModeCursor()
{
    guard(USDL2Viewport::SetModeCursor);
    /* no-op stub */
    unguard;
}

//
// Update window title bar.
//
void USDL2Viewport::UpdateWindowFrame()
{
    guard(USDL2Viewport::UpdateWindowFrame);

    if( !Window || (BlitFlags&BLIT_Fullscreen) || (BlitFlags&BLIT_Temporary) || !Actor)
        return;

    SDL_SetWindowTitle( Window, appToAnsi( LocalizeGeneral(TEXT("Product"),appPackage()) ) );

    unguard;
}

//
// Return the viewport's window.
//
void* USDL2Viewport::GetWindow()
{
    guard(USDL2Viewport::GetWindow);
    return (void*)Window;
    unguard;
}

/*-----------------------------------------------------------------------------
    Viewport modes.
-----------------------------------------------------------------------------*/

//
// Try switching to a new rendering device.
//
void USDL2Viewport::TryRenderDevice( const TCHAR* ClassName, INT NewX, INT NewY, UBOOL Fullscreen )
{
    guard(USDL2Viewport::TryRenderDevice);

    // Shut down current rendering device.
    guard(ShutdownOldRenDev);
    if( RenDev && RenDev != GetOuterUSDL2Client()->Engine->GRenDev )
    {
        RenDev->Exit(this);
        delete RenDev;
        RenDev = NULL;
    }
    unguard;

    // Use appropriate defaults.
    USDL2Client* C = GetOuterUSDL2Client();
    if( NewX==INDEX_NONE )
        NewX = (Fullscreen || FullscreenOnly) ? C->FullscreenViewportX : C->WindowedViewportX;
    if( NewY==INDEX_NONE )
        NewY = (Fullscreen || FullscreenOnly) ? C->FullscreenViewportY : C->WindowedViewportY;
#if !defined(__EMSCRIPTEN__)
    // A borderless fullscreen device is made at the size the window will have.
    if( Fullscreen && C->BorderlessFullscreen )
        BorderlessSize( Window, NewX, NewY );
#endif

    // Find device driver.
    UClass* RenderClass = UObject::StaticLoadClass( URenderDevice::StaticClass(), NULL, ClassName, NULL, 0, NULL );
    if( RenderClass )
    {
        if( RenderClass == GetOuterUSDL2Client()->Engine->GRenDev->GetClass() )
        {
            RenDev = GetOuterUSDL2Client()->Engine->GRenDev;
        }
        else
        {
            RenDev = ConstructObject<URenderDevice>( RenderClass, this );
            RenDev->Init();
        }

        if( RenDev->SetRes( this, NewX, NewY, Fullscreen | FullscreenOnly, ColorBytes ) )
        {
            if( GIsRunning )
#if U2_RETAIL	// (stock WinDrv TryRenderDevice 0x111049b0: the retail level has two detail modes)
                Actor->GetLevel()->DetailChange( RenDev->HighDetailActors );
#else
                Actor->GetLevel()->DetailChange(
                    RenDev->SuperHighDetailActors ? DM_SuperHigh :
                    RenDev->HighDetailActors ? DM_High :
                    DM_Low
                    );
#endif
        }
        else
        {
            debugf( NAME_Log, LocalizeError(TEXT("Failed3D"),TEXT("SDL2Drv")) );
            if( RenDev != GetOuterUSDL2Client()->Engine->GRenDev )
                delete RenDev;
            RenDev = NULL;
        }
    }

    if( !GIsEditor )
    {
        if ( Input )
            Input->ResetInput();
    }

    unguard;
}

//
// If in fullscreen mode, end it and return to windowed.
//
void USDL2Viewport::EndFullscreen()
{
    guard(USDL2Viewport::EndFullscreen);
    USDL2Client* Client = GetOuterUSDL2Client();
    debugf(TEXT("EndFullscreen"));
    if( RenDev && (BlitFlags & (BLIT_Direct3D|BLIT_OpenGL)) && !FullscreenOnly )
    {
        RenDev->SetRes( this, Client->WindowedViewportX, Client->WindowedViewportY, 0 );
    }
    else if( RenDev && (BlitFlags & BLIT_OpenGL) )
    {
        RenDev->SetRes( this, INDEX_NONE, INDEX_NONE, FullscreenOnly );
    }
    UpdateWindowFrame();


    if ( Input )
        Input->ResetInput();

    unguard;
}

//
// Toggle fullscreen.
//
void USDL2Viewport::ToggleFullscreen()
{
    guard(USDL2Viewport::ToggleFullscreen);
    if( BlitFlags & BLIT_Fullscreen )
    {
        EndFullscreen();
        SetMouseCapture(1,1,0);
    }
    else if( !(Actor->ShowFlags & SHOW_ChildWindow) )
    {
        debugf(TEXT("AttemptFullscreen"));
        TryRenderDevice( TEXT("ini:Engine.Engine.RenderDevice"), INDEX_NONE, INDEX_NONE, 1 );
    }
    unguard;
}

/*-----------------------------------------------------------------------------
    Resize viewport.
    Called by the render device's SetRes via TryRenderDevice.
    Creates the SDL2 window and the GL context.
-----------------------------------------------------------------------------*/

UBOOL USDL2Viewport::ResizeViewport( DWORD NewBlitFlags, INT InNewX, INT InNewY, UBOOL bSaveSize )
{
    guard(USDL2Viewport::ResizeViewport);
    USDL2Client* Client = GetOuterUSDL2Client();

    // Remember viewport for audio.
    UViewport* SavedViewport = NULL;
    if( Client->Engine->Audio && !GIsEditor && !(GetFlags() & RF_Destroyed) )
        SavedViewport = Client->Engine->Audio->GetViewport();

    // Accept default parameters.
    INT NewX = InNewX!=INDEX_NONE ? InNewX : (NewBlitFlags&BLIT_Fullscreen) ? Client->FullscreenViewportX : Client->WindowedViewportX;
    INT NewY = InNewX!=INDEX_NONE ? InNewY : (NewBlitFlags&BLIT_Fullscreen) ? Client->FullscreenViewportY : Client->WindowedViewportY;

    // Align NewX.
    check(NewX>=0);
    check(NewY>=0);
#if !defined(__EMSCRIPTEN__)
    NewX = Align(NewX,2); // not on the web (see OpenWindow)
#endif

    if( !(NewBlitFlags & BLIT_Temporary) )
    {
        ScreenPointer = NULL;
    }

    // Set new info.
    DWORD OldBlitFlags = BlitFlags;
    BlitFlags          = NewBlitFlags & ~BLIT_ParameterFlags;
    SizeX              = NewX;
    SizeY              = NewY;

#if !U2_RETAIL	// (the retail WinDrv sets it in SetMouseCapture only: available while the mouse is not captured)
    // Enable the engine's absolute Windows-mouse path (as WinViewport does:
    // bWindowsMouseAvailable = !(NewBlitFlags & BLIT_Fullscreen)). The browser canvas is
    // always "windowed", so this is on there. The GUI then drives bShowWindowsMouse on menu
    // open/close (GUIController::SetControllerStatus), which releases pointer-lock and
    // makes the GUI hit-test WindowsMouseX/Y as an absolute position (Scale==1.0).
    bWindowsMouseAvailable = !(NewBlitFlags & BLIT_Fullscreen);
#endif

    // SDL2 window creation.
    if( !Window )
    {
        INT OpenX = NewX, OpenY = NewY;
#if !defined(__EMSCRIPTEN__)
        // A window opened for fullscreen opens at the windowed size, the one it returns to.
        if( (NewBlitFlags & BLIT_Fullscreen) && Client->WindowedViewportX > 0 && Client->WindowedViewportY > 0 )
        {
            OpenX = Client->WindowedViewportX;
            OpenY = Client->WindowedViewportY;
        }
#endif
        // The window's place: the client's WindowedOffsetX/Y where set (not -1), else centred.
        INT PosX = SDL_WINDOWPOS_CENTERED, PosY = SDL_WINDOWPOS_CENTERED;
#if U2_RETAIL && !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
        if( Client->WindowedOffsetX >= 0 && Client->WindowedOffsetY >= 0 )
        {
            PosX = Client->WindowedOffsetX;
            PosY = Client->WindowedOffsetY;
        }
#endif
#if defined(__ANDROID__)
        // Landscape only: SDLActivity sets the activity's orientation from this hint and the window's shape.
        SDL_SetHint( SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight" );
#endif
        Window = SDL_CreateWindow(
            appToAnsi( LocalizeGeneral(TEXT("Product"),appPackage()) ),
            PosX,
            PosY,
            OpenX,
            OpenY,
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
            // No SDL GL window: SDL_WINDOW_OPENGL brings up SDL's EGL path, Emscripten proxies EGL to the
            // browser main thread, and the canvas has been transferred to this worker, so getContext() there
            // throws InvalidStateError (Emscripten #24792). The WebGL context is created below; SDL is here
            // for the window and input only.
            SDL_WINDOW_RESIZABLE
#else
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
#endif
        );
#if !(defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__))
        // The window fails when no EGL/GLX/WGL config has the multisampling the render device asked for (an
        // emulator, some GPUs). Antialiasing is a request, so the window is made once more without it.
        if( !Window )
        {
            debugf( NAME_Warning, TEXT("SDL_CreateWindow failed (%s); creating it without multisampling"),
                appFromAnsi(SDL_GetError()) );
            SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0 );
            SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0 );
            Window = SDL_CreateWindow( appToAnsi( LocalizeGeneral(TEXT("Product"),appPackage()) ), PosX, PosY,
                OpenX, OpenY, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE );
        }
#endif
        if( !Window )
        {
            appErrorf( TEXT("SDL_CreateWindow failed: %s"), appFromAnsi(SDL_GetError()) );
            return 0;
        }
        // On Emscripten, if resolution was 0x0, query the actual canvas size.
        // SDL2's Emscripten backend maps the window to the HTML canvas element.
        if( NewX == 0 || NewY == 0 )
        {
            SDL_GetWindowSize( Window, &NewX, &NewY );
            SizeX = NewX;
            SizeY = NewY;
        }
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
        // Adopt the canvas's device-pixel size here: SDL sends its create-time RESIZED(css) only when the CSS
        // box differs from the requested size, so an ini size equal to the box would never reach the RESIZED
        // handler and the backing store would stay in CSS pixels. SDL_SetWindowSize sizes it exactly.
        {
            INT DevX = 0, DevY = 0;
            if( ufrontCanvasDevicePixelSize( DevX, DevY ) && ( DevX != NewX || DevY != NewY ) )
            {
                NewX = DevX;
                NewY = DevY;
                SDL_SetWindowSize( Window, NewX, NewY );
                SizeX = NewX;
                SizeY = NewY;
            }
        }
#endif
    }
#if defined(__EMSCRIPTEN__)
    else
    {
        SDL_SetWindowSize( Window, NewX, NewY );
    }
#endif

    // Handle fullscreen.
#if defined(__ANDROID__)
    // Always the whole display: SDL hides the status and navigation bars (immersive mode), and the surface's
    // new size comes back as SDL_WINDOWEVENT_RESIZED.
    SDL_SetWindowFullscreen( Window, SDL_WINDOW_FULLSCREEN_DESKTOP );
#elif defined(__EMSCRIPTEN__)
    if( NewBlitFlags & BLIT_Fullscreen )
    {
        SDL_SetWindowFullscreen( Window, SDL_WINDOW_FULLSCREEN_DESKTOP );
    }
    else
    {
        SDL_SetWindowFullscreen( Window, 0 );
    }
#else
    if( !(NewBlitFlags & BLIT_Fullscreen) )
    {
        // Windowed: out of fullscreen first, so the size is the window's and no display mode follows it.
        SDL_SetWindowFullscreen( Window, 0 );
        SDL_SetWindowSize( Window, NewX, NewY );
    }
    else if( Client->BorderlessFullscreen )
    {
        // Borderless: SDL's desktop fullscreen. The display keeps its mode and the viewport takes the window's
        // size; the size asked for and the profile's fullscreen size are left as they are.
        SDL_SetWindowFullscreen( Window, SDL_WINDOW_FULLSCREEN_DESKTOP );
        SDL_GetWindowSize( Window, &NewX, &NewY );
        SizeX     = NewX;
        SizeY     = NewY;
        bSaveSize = 0;
        debugf( NAME_Log, TEXT("SDL2Viewport: borderless fullscreen at %ix%i"), SizeX, SizeY );
    }
    else
    {
        // Exclusive: the display changes to the mode nearest the window's size.
        SDL_SetWindowSize( Window, NewX, NewY );
        SDL_SetWindowFullscreen( Window, SDL_WINDOW_FULLSCREEN );
    }
#endif

    // GL context creation.
    // GL4ESDrv: GLES 2.0 context for GL4ES output.
    // OpenGLDrv: Compatibility profile for fixed-function pipeline.
    if( !GLContext )
    {
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
        // Create the WebGL context directly, not through SDL2: SDL2's Emscripten GL path is EGL, which
        // Emscripten proxies to the browser main thread, and the canvas belongs to this worker
        // (-sPROXY_TO_PTHREAD), so SDL_GL_CreateContext would fail with InvalidStateError (Emscripten
        // #24792). The worker renders on its own context, with no per-call proxying.
        //
        // SDL2 still owns the window and all input. The SDL_GL_SetAttribute hints in the #else below (and in
        // GL4ESRenderDevice::SetRes) do not apply here, so their equivalents are Emscripten attributes. One
        // context serves every web device: GL4ESDrv renders into it, Engine.NullRenderDevice never draws.
        EmscriptenWebGLContextAttributes Attrs;
        emscripten_webgl_init_context_attributes( &Attrs );
        // WebGL 1 (OpenGL ES 2, what the SDL path requests via CONTEXT_PROFILE_ES 2.0) by default;
        // [SDL2Drv.SDL2Client] WebGLVersion=2 or -WEBGL=2 asks for WebGL 2 (OpenGL ES 3), on which GL4ES runs its
        // OpenGL ES 3 back end (LIBGL_ES=3, GL4ESRenderDevice::SetRes). A browser without WebGL 2 gets WebGL 1.
        INT WebGLVersion = GetOuterUSDL2Client()->WebGLVersion;
        Parse( appCmdLine(), TEXT("WEBGL="), WebGLVersion );
        Attrs.majorVersion              = ( WebGLVersion == 2 ) ? 2 : 1;
        Attrs.minorVersion              = 0;
        Attrs.alpha                     = 0;
        Attrs.depth                     = 1;
        // GL4ESRenderDevice::SetRes never asks SDL for a stencil buffer, so the web context has none
        // either: the same pixel format as the native path.
        Attrs.stencil                   = 0;
        // MSAA is decided here on the threaded web build (SDL never creates the context, so
        // GL4ESRenderDevice::SetRes's SDL_GL_MULTISAMPLE* hints do not apply). WebGL exposes a boolean and picks
        // the sample count itself, so the configured count only decides on/off. NumAASamples (0 = off) is read
        // from the active render device's ini section, through the old MultisampleBuffers/MultisampleSamples
        // pair when it is absent; the default is UGL4ESRenderDevice::StaticConstructor's.
        {
#if U2_RETAIL
            INT AASamples = 0;  // UGL4ESRenderDevice::StaticConstructor's NumAASamples
#else
            INT AASamples = 4;
#endif
            const TCHAR* RenDevStr = GConfig->GetStr( TEXT("Engine.Engine"), TEXT("RenderDevice"), TEXT("System") );
            if( RenDevStr && *RenDevStr && !GConfig->GetInt( RenDevStr, TEXT("NumAASamples"), AASamples, TEXT("System") ) )
            {
                INT MsBuffers = 1, MsSamples = 4;
                UBOOL HaveOld = GConfig->GetInt( RenDevStr, TEXT("MultisampleBuffers"), MsBuffers, TEXT("System") );
                HaveOld = GConfig->GetInt( RenDevStr, TEXT("MultisampleSamples"), MsSamples, TEXT("System") ) || HaveOld;
                if( HaveOld )
                    AASamples = ( MsBuffers > 0 && MsSamples > 1 ) ? MsSamples : 0;
            }
            Attrs.antialias = AASamples > 1 ? 1 : 0;
            // NAME_Log: the inis suppress Init once the engine is up, and the viewport comes after. The
            // buffers/samples wording is the one the host's antialiasing check matches.
            debugf( NAME_Log, TEXT("WebGL antialias=%i (buffers=%i samples=%i from [%s])"),
                (INT)Attrs.antialias, AASamples > 1 ? 1 : 0, AASamples > 1 ? AASamples : 0, RenDevStr ? RenDevStr : TEXT("<none>") );
        }
        // explicitSwapControl + renderViaOffscreenBackBuffer make the frame ours to present: without them
        // the browser composites at its own cadence and commit_frame() does nothing on a worker.
        Attrs.explicitSwapControl       = 1;
        Attrs.renderViaOffscreenBackBuffer = 1;
        EMSCRIPTEN_WEBGL_CONTEXT_HANDLE WebGLCtx = emscripten_webgl_create_context( "#canvas", &Attrs );
        if( WebGLCtx <= 0 && Attrs.majorVersion == 2 )
        {
            debugf( NAME_Init, TEXT("No WebGL 2 context on the worker (handle %i): WebGL 1"), (INT)WebGLCtx );
            Attrs.majorVersion = 1;
            WebGLCtx = emscripten_webgl_create_context( "#canvas", &Attrs );
        }
        if( WebGLCtx <= 0 )
        {
            debugf( NAME_Init, TEXT("Could not create WebGL context on the worker (handle %i)"), (INT)WebGLCtx );
            return 0;
        }
        if( emscripten_webgl_make_context_current( WebGLCtx ) != EMSCRIPTEN_RESULT_SUCCESS )
        {
            debugf( NAME_Init, TEXT("Could not make the worker WebGL context current") );
            return 0;
        }
        // Stash it where the rest of the viewport already tests for "do we have GL".
        GLContext = (SDL_GLContext)(intptr_t)WebGLCtx;
        debugf( NAME_Init, TEXT("Created WebGL %i.0 context on the worker (handle %i)"), (INT)Attrs.majorVersion, (INT)WebGLCtx );
#else
        // Check which render device is active.
        const TCHAR* RenDevStr = GConfig->GetStr(TEXT("Engine.Engine"), TEXT("RenderDevice"), TEXT("System"));
        if( appStrfind(RenDevStr, TEXT("GL4ESDrv")) )
        {
            // GL4ESDrv: create GLES2 context for GL4ES output.
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES );
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 2 );
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 0 );
        }
        else
        {
#ifdef __EMSCRIPTEN__
            // Emscripten has no desktop/compatibility GL, only GLES2/WebGL. A device with no GL pipeline of
            // its own (Engine.NullRenderDevice) still needs a context for the viewport to size and present, so
            // request GLES2 like GL4ESDrv; the null device draws nothing into it. A compatibility request
            // returns no context on the web, and ResizeViewport would fail.
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES );
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 2 );
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 0 );
#else
            SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY );
#endif
        }
        GLContext = SDL_GL_CreateContext( Window );
        if( !GLContext )
        {
            debugf( NAME_Warning, TEXT("SDL_GL_CreateContext failed: %s"), appFromAnsi(SDL_GetError()) );
            return 0;
        }
        SDL_GL_MakeCurrent( Window, GLContext );
#endif
    }

#if defined(__ANDROID__)
    // The window is the full-screen surface whatever size was asked for: the viewport takes the surface's size.
    {
        int DrawW = 0, DrawH = 0;
        SDL_GL_GetDrawableSize( Window, &DrawW, &DrawH );
        if( DrawW <= 0 || DrawH <= 0 )
            SDL_GetWindowSize( Window, &DrawW, &DrawH );
        if( DrawW > 0 && DrawH > 0 )
        {
            NewX  = DrawW;
            NewY  = DrawH;
            SizeX = DrawW;
            SizeY = DrawH;
        }
    }
#endif

    // Make this viewport current and update its title bar.
    GetOuterUClient()->MakeCurrent( this );

    // Update audio.
    if( SavedViewport && SavedViewport!=Client->Engine->Audio->GetViewport() )
        Client->Engine->Audio->SetViewport( SavedViewport );

    UpdateWindowFrame();

    // Save info.
    //
    // A degenerate size is never persisted: the size read back on the next launch lays out the GUI, and a
    // small enough one leaves the game unable to draw a menu (UGUITabControl::PreDraw divides by the number of
    // tab buttons in a row, zero at a two-pixel width; FCanvasUtil::Vertices grows until REALLOC FAILED).
    // The floor applies to the save only: the live viewport keeps its real size. 320x240 is UT2004's own
    // minimum supported mode.
    if( RenDev && !GIsEditor && bSaveSize )
    {
        const INT MinSaveX = 320, MinSaveY = 240;
        if( NewX >= MinSaveX && NewY >= MinSaveY )
        {
            if( NewBlitFlags & BLIT_Fullscreen )
            {
                Client->FullscreenViewportX  = NewX;
                Client->FullscreenViewportY  = NewY;
            }
            else
            {
                Client->WindowedViewportX  = NewX;
                Client->WindowedViewportY  = NewY;
            }
            Client->SaveConfig();
        }
        else if( NewX || NewY )
        {
            debugf( NAME_Log,
                    TEXT("[SDL2Viewport] NOT saving a %ix%i viewport - below the %ix%i floor. The ini keeps %ix%i so the next launch can still draw a menu."),
                    NewX, NewY, MinSaveX, MinSaveY,
                    Client->WindowedViewportX, Client->WindowedViewportY );
        }
    }

    return 1;
    unguard;
}

/*-----------------------------------------------------------------------------
    Input.
-----------------------------------------------------------------------------*/

//
// Input event router.
//
UBOOL USDL2Viewport::CauseInputEvent( INT iKey, EInputAction Action, FLOAT Delta )
{
    guard(USDL2Viewport::CauseInputEvent);
    return GetOuterUSDL2Client()->Engine->InputEvent( this, (EInputKey)iKey, Action, Delta );
    unguard;
}

#if U2_RETAIL
/*-----------------------------------------------------------------------------
    Input of the retail game: the stock WinDrv.dll's (analysis/ghidra/WinDrv.dll.c) on SDL2.

    The stock viewport reads the mouse through DirectInput, so the game always gets
    relative IK_MouseX/IK_MouseY axis events (the menu's own cursor moves by
    them, times MouseSpeed, while the mouse is captured), and keys as Windows'
    virtual keys from WM_KEYDOWN/WM_KEYUP, typed characters from WM_CHAR. SDL's
    relative motion and text input stand in for them.
-----------------------------------------------------------------------------*/

//
// Shift, Ctrl or Alt with F1..F12 are keys of their own: F13..F24, IK_Unknown92..9D, IK_UnknownA4..AF
// (stock UWindowsViewport::MaybeRemapFunctionKey 0x11102bf0; the game binds them in User.ini).
//
void USDL2Viewport::MaybeRemapFunctionKey( EInputKey& Key )
{
    if( Key < IK_F1 || Key > IK_F12 )
        return;
    if( Input->KeyDown(IK_Shift) )
        Key = (EInputKey)(Key + 0x0c);
    else if( Input->KeyDown(IK_Ctrl) )
        Key = (EInputKey)(Key + 0x22);
    else if( Input->KeyDown(IK_Alt) )
        Key = (EInputKey)(Key + 0x34);
}

//
// With RemapMouseEvents, Shift/Ctrl/Alt with the left, middle or right button are IK_UnknownB1..B9; returns whether
// the event was remapped (and sent). (Stock UWindowsViewport::RemappedMouseEvent 0x11104310: Delta is not passed on.)
//
UBOOL USDL2Viewport::RemappedMouseEvent( EInputKey Key, EInputAction Action, FLOAT Delta )
{
    guard(USDL2Viewport::RemappedMouseEvent);
    if( GIsEditor || !GetOuterUSDL2Client()->RemapMouseEvents )
        return 0;
    INT Base;
    if( Input->KeyDown(IK_Shift) )
        Base = IK_UnknownB1;
    else if( Input->KeyDown(IK_Ctrl) )
        Base = IK_UnknownB4;
    else if( Input->KeyDown(IK_Alt) )
        Base = IK_UnknownB7;
    else
        return 0;
    INT NewKey;
    if( Key == IK_LeftMouse )
        NewKey = Base;
    else if( Key == IK_MiddleMouse )
        NewKey = Base + 1;
    else if( Key == IK_RightMouse )
        NewKey = Base + 2;
    else
        return 0;
    CauseInputEvent( NewKey, Action, Delta );
    return 1;
    unguard;
}

//
// Stock UWindowsViewport::CauseMaybeRemappedMouseEvent 0x11104400.
//
void USDL2Viewport::CauseMaybeRemappedMouseEvent( EInputKey Key, EInputAction Action, FLOAT Delta )
{
    if( !RemappedMouseEvent( Key, Action, 0.f ) )
        CauseInputEvent( Key, Action, Delta );
}

//
// A typed character for the console and the text fields, as WM_CHAR gives it to UEngine::Key (Enter is not one:
// the stock WndProc skips it).
//
void USDL2Viewport::TypeKey( INT Char )
{
    guard(USDL2Viewport::TypeKey);
    if( Char > 0 && Char < 0x100 && Char != 0x0d )
        GetOuterUSDL2Client()->Engine->Key( this, (EInputKey)Char );
    unguard;
}

//
// Update input: SDL's events (stock UWindowsViewport::UpdateInput 0x11104430 reads DirectInput's mouse; the keys
// come through the window procedure, 0x11105c60).
//
void USDL2Viewport::UpdateInput( UBOOL Reset, FLOAT DeltaSeconds )
{
    guard(USDL2Viewport::UpdateInput);

#if defined(__ANDROID__)
    // The touch clicks held back from the last tick.
    for( INT i=0; i<GAndroidTouchClickCount; i++ )
        CauseMaybeRemappedMouseEvent( (EInputKey)GAndroidTouchClicks[i].Key, (EInputAction)GAndroidTouchClicks[i].Action, 0.f );
    GAndroidTouchClickCount = 0;
#endif

    PadTickStart( this );

    SDL_Event Ev;
    while( SDL_PollEvent(&Ev) )
    {
        switch( Ev.type )
        {
        case SDL_QUIT:
            GIsRequestingExit = 1;
            break;

        case SDL_CONTROLLERDEVICEADDED:
        case SDL_CONTROLLERDEVICEREMOVED:
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            PadEvent( this, Ev );
            break;

        case SDL_WINDOWEVENT:
            switch( Ev.window.event )
            {
            case SDL_WINDOWEVENT_RESIZED:
                SizeX = Ev.window.data1;
                SizeY = Ev.window.data2;
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
                // The canvas's device-pixel size, not the CSS size SDL reports.
                ufrontCanvasDevicePixelSize( SizeX, SizeY );
#endif
                if( RenDev && SizeX > 0 && SizeY > 0 )
                    RenDev->SetRes( this, SizeX, SizeY, BlitFlags & BLIT_Fullscreen );
                break;
            case SDL_WINDOWEVENT_FOCUS_LOST:
                // (WM_ACTIVATE, inactive.)
                SetMouseCapture( 0, 0, 0 );
                break;
            }
            break;

        case SDL_TEXTINPUT:
        {
            // The characters, UTF-8 decoded; those of Latin-1 reach the game, as WM_CHAR's code units did.
            const BYTE* p = (const BYTE*)Ev.text.text;
            const BYTE* End = p + sizeof(Ev.text.text);
            while( p < End && *p )
            {
                INT Char = *p++;
                if( Char >= 0xc0 && Char < 0xe0 && p < End && (*p & 0xc0) == 0x80 )
                    Char = ((Char & 0x1f) << 6) | (*p++ & 0x3f);
                else if( Char >= 0x80 )
                {
                    // Outside Latin-1 (or malformed): skip the sequence.
                    while( p < End && (*p & 0xc0) == 0x80 )
                        p++;
                    continue;
                }
                TypeKey( Char );
            }
            break;
        }

        case SDL_KEYDOWN:
        {
            if( Ev.key.keysym.scancode >= SDL2DRV_MAX_SCANCODES )
                break;
            EInputKey Key = (EInputKey)KeyMap[Ev.key.keysym.scancode];
            if( Key == IK_None )
                break;

            // A key press captures the mouse (stock WM_KEYDOWN: SetMouseCapture(1,1,0) while it is not).
            if( !GIsEditor && !MouseCaptured )
                SetMouseCapture( 1, 1, 0 );

            // Alt+Enter toggles fullscreen, once per press: the key's auto-repeat while it is held toggles nothing.
            if( (Ev.key.keysym.mod & KMOD_ALT) && Key == IK_Enter )
            {
                if( !Ev.key.repeat )
                {
                    GToggleEnterHeld = 1;
                    ToggleFullscreen();
                }
                break;
            }
            if( Key == IK_Enter && GToggleEnterHeld )
            {
                if( Ev.key.repeat )
                    break;
                GToggleEnterHeld = 0;
            }

            MaybeRemapFunctionKey( Key );
            CauseInputEvent( Key, IST_Press );

            // The control characters WM_CHAR follows these keys with (SDL's text input has only printable ones).
            if( Key == IK_Backspace || Key == IK_Tab || Key == IK_Escape )
                TypeKey( Key );
            break;
        }

        case SDL_KEYUP:
        {
            if( Ev.key.keysym.scancode >= SDL2DRV_MAX_SCANCODES )
                break;
            EInputKey Key = (EInputKey)KeyMap[Ev.key.keysym.scancode];
            if( Key == IK_None )
                break;
            if( Key == IK_Enter && GToggleEnterHeld )
            {
                GToggleEnterHeld = 0;
                break;
            }
            MaybeRemapFunctionKey( Key );
            CauseInputEvent( Key, IST_Release );
            break;
        }

        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        {
            // The left, right and middle buttons (DirectInput's first three: the stock code reads no other).
            EInputKey Key;
            DWORD Flag;
            if( Ev.button.button == SDL_BUTTON_LEFT )			{ Key = IK_LeftMouse;   Flag = MOUSE_Left;   }
            else if( Ev.button.button == SDL_BUTTON_RIGHT )		{ Key = IK_RightMouse;  Flag = MOUSE_Right;  }
            else if( Ev.button.button == SDL_BUTTON_MIDDLE )	{ Key = IK_MiddleMouse; Flag = MOUSE_Middle; }
            else
                break;
#if defined(__ANDROID__)
            if( Ev.button.which == SDL_TOUCH_MOUSEID && GAndroidMenuVisible )
            {
                if( GAndroidTouchClickCount < ARRAY_COUNT(GAndroidTouchClicks) )
                {
                    GAndroidTouchClicks[GAndroidTouchClickCount].Key    = Key;
                    GAndroidTouchClicks[GAndroidTouchClickCount].Action = Ev.type == SDL_MOUSEBUTTONDOWN ? IST_Press : IST_Release;
                    GAndroidTouchClickCount++;
                }
                break;
            }
#endif
            if( Ev.type == SDL_MOUSEBUTTONDOWN )
            {
                // A click captures the mouse (stock WM_LBUTTONDOWN/WM_RBUTTONDOWN/WM_MBUTTONDOWN).
                if( !GIsEditor && !MouseCaptured )
                    SetMouseCapture( 1, 1, 0 );
                ViewportButtonFlags |= Flag;
                CauseMaybeRemappedMouseEvent( Key, IST_Press, 0.f );
            }
            else
            {
                ViewportButtonFlags &= ~Flag;
                CauseMaybeRemappedMouseEvent( Key, IST_Release, 0.f );
            }
            break;
        }

        case SDL_MOUSEWHEEL:
        {
            // DirectInput's Z: an IK_MouseW axis event in its units (120 a notch), then a wheel key.
            INT Notches = Ev.wheel.y;
            if( Ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED )
                Notches = -Notches;
            if( Notches )
            {
                CauseMaybeRemappedMouseEvent( IK_MouseW, IST_Axis, Notches * 120 );
                EInputKey WheelKey = Notches > 0 ? IK_MouseWheelUp : IK_MouseWheelDown;
                CauseMaybeRemappedMouseEvent( WheelKey, IST_Press, 0.f );
                CauseMaybeRemappedMouseEvent( WheelKey, IST_Release, 0.f );
            }
            break;
        }

        case SDL_MOUSEMOTION:
        {
#if defined(__ANDROID__)
            // A touch on a menu: the menu's cursor is under the finger (it takes the Windows mouse's place while the
            // mouse is not captured, as on a menu; UpdateInput's touch overlay part).
            if( Ev.motion.which == SDL_TOUCH_MOUSEID && GAndroidMenuVisible )
            {
                WindowsMouseX = Ev.motion.x;
                WindowsMouseY = Ev.motion.y;
                break;
            }
#endif
            // The pointer within the window (WM_MOUSEMOVE sets the first viewport's WindowsMouseX/Y) while it is
            // not captured; and always the relative motion, as DirectInput's X and Y axes.
            if( !SDL_GetRelativeMouseMode() )
            {
                WindowsMouseX = Ev.motion.x;
                WindowsMouseY = Ev.motion.y;
            }
            if( Ev.motion.xrel )
                CauseMaybeRemappedMouseEvent( IK_MouseX, IST_Axis, +Ev.motion.xrel );
            if( Ev.motion.yrel )
                CauseMaybeRemappedMouseEvent( IK_MouseY, IST_Axis, -Ev.motion.yrel );
            break;
        }

        default:
            break;
        }
    }

    PadAxes( this, DeltaSeconds );

#if defined(__ANDROID__)
    // The touch overlay's input since the last tick.
    {
        FLOAT Move[2], Look[2], Gyro[2];
        FAndroidButtonEdge Edges[ARRAY_COUNT(GAndroidEdges)];
        INT EdgeCount;
        SDL_AtomicLock( &GAndroidTouchLock );
        Move[0] = GAndroidMove[0];  Move[1] = GAndroidMove[1];
        Look[0] = GAndroidLook[0];  Look[1] = GAndroidLook[1];
        Gyro[0] = GAndroidGyro[0];  Gyro[1] = GAndroidGyro[1];
        GAndroidLook[0] = GAndroidLook[1] = GAndroidGyro[0] = GAndroidGyro[1] = 0.f;
        EdgeCount = GAndroidEdgeCount;
        appMemcpy( Edges, GAndroidEdges, EdgeCount * sizeof(FAndroidButtonEdge) );
        GAndroidEdgeCount = 0;
        SDL_AtomicUnlock( &GAndroidTouchLock );

        // While a menu is up the overlay passes touches on to SDL.
        GAndroidMenuVisible = MenuShown( this ) ? true : false;
        // On a menu the mouse is not captured: SDL's relative mode drops a touch's position, and the menu's cursor
        // follows the Windows mouse only while it is free.
        if( GAndroidMenuVisible && ( MouseCaptured || !bWindowsMouseAvailable ) )
            SetMouseCapture( 0, 0, 0 );

        // The buttons, as their keys; Escape is also the character the menus and the console read.
        for( INT i=0; i<EdgeCount; i++ )
        {
            CauseInputEvent( Edges[i].Key, (EInputAction)Edges[i].Action );
            if( Edges[i].Key == IK_Escape && Edges[i].Action == IST_Press )
                TypeKey( IK_Escape );
        }

        // The drag as the mouse's motion (right, and up for a drag upward).
        if( Look[0] != 0.f )
            CauseInputEvent( IK_MouseX, IST_Axis, +Look[0] );
        if( Look[1] != 0.f )
            CauseInputEvent( IK_MouseY, IST_Axis, -Look[1] );

        // The stick as the movement keys held at its tilt: Axis aStrafe/aBaseY Speed=300 for the tick (ReadInput then
        // scales every axis by 20 / DeltaSeconds).
        if( Actor && DeltaSeconds > 0.f )
        {
            Actor->aStrafe += 300.f * DeltaSeconds * Move[0];
            Actor->aBaseY  -= 300.f * DeltaSeconds * Move[1];
        }

        // The gyro in play (no menu, the game ticking): whole rotation units as the turn and look-up axes, times the
        // zoom the mouse's turn has (DesiredFOV / DefaultFOV). The player turns 32 * DeltaTime * aTurn units a tick
        // (PlayerController.UpdateRotation) after ReadInput's 20 / DeltaSeconds and PlayerInput's FOV scale
        // (DesiredFOV * 0.01111) and 0.24, aLookUp the same. A turn sent while the game did not tick for half a
        // second (a load) is dropped.
        GAndroidGyroPending[0] += Gyro[0];
        GAndroidGyroPending[1] += Gyro[1];
        const DOUBLE Now = appSeconds();
        const UBOOL Ticking = Now - GAndroidGyroTickTime < 0.5;
        GAndroidGyroTickTime = Now;
        if( !Ticking || !Actor || GAndroidMenuVisible || Actor->DesiredFOV <= 0.f )
        {
            GAndroidGyroPending[0] = GAndroidGyroPending[1] = 0.f;
            GAndroidGyroCarry[0] = GAndroidGyroCarry[1] = 0.f;
        }
        else if( DeltaSeconds > 0.f )
        {
            const FLOAT UnitsPerAxis = 32.f * 20.f * Actor->DesiredFOV * 0.01111f * 0.24f;
            const FLOAT Zoom = Actor->DefaultFOV > 0.f ? Actor->DesiredFOV / Actor->DefaultFOV : 1.f;
            const INT YawUnits = AndroidGyroUnits( GAndroidGyroPending[0] * Zoom, GAndroidGyroCarry[0] );
            const INT PitchUnits = AndroidGyroUnits( GAndroidGyroPending[1] * Zoom, GAndroidGyroCarry[1] );
            GAndroidGyroPending[0] = GAndroidGyroPending[1] = 0.f;
            Actor->aTurn   += AndroidGyroAxis( YawUnits, UnitsPerAxis );
            Actor->aLookUp += AndroidGyroAxis( PitchUnits, UnitsPerAxis );
        }
    }
#endif

    unguard;
}

//
// Mouse capture (stock UWindowsViewport::SetMouseCapture 0x11103fd0): the engine's Windows mouse is available
// exactly while the mouse is not captured; capturing hides the pointer and keeps it in the window (SDL's relative
// mode). With FocusOnly nothing but that flag changes unless the window has the focus.
//
void USDL2Viewport::SetMouseCapture( UBOOL Capture, UBOOL Clip, UBOOL FocusOnly )
{
    guard(USDL2Viewport::SetMouseCapture);

    bWindowsMouseAvailable = !Capture;
    if( FocusOnly && !(Window && (SDL_GetWindowFlags(Window) & (SDL_WINDOW_INPUT_FOCUS|SDL_WINDOW_MOUSE_FOCUS))) )
        return;

    SDL_SetRelativeMouseMode( Capture ? SDL_TRUE : SDL_FALSE );
    MouseCaptured = Capture;

    unguard;
}

#else
//
// A typed character for the console and the text fields (XMP's UEngine::Key takes the character too).
//
void USDL2Viewport::TypeKey( INT Char )
{
    guard(USDL2Viewport::TypeKey);
    if( Char > 0 && Char < 0x100 && Char != 0x0d )
        GetOuterUSDL2Client()->Engine->Key( this, (EInputKey)Char, (TCHAR)Char );
    unguard;
}

//
// Update input -- full SDL2 event loop.
// Handles keyboard (scancode-based), mouse (relative + absolute),
// text input, and window events.
//
void USDL2Viewport::UpdateInput( UBOOL Reset, FLOAT DeltaSeconds )
{
    guard(USDL2Viewport::UpdateInput);

    USDL2Client* Client = GetOuterUSDL2Client();

    SDL_Event Ev;
    while( SDL_PollEvent(&Ev) )
    {
        switch( Ev.type )
        {
        case SDL_QUIT:
            GIsRequestingExit = 1;
            break;

        case SDL_WINDOWEVENT:
            switch( Ev.window.event )
            {
            case SDL_WINDOWEVENT_RESIZED:
                SizeX = Ev.window.data1;
                SizeY = Ev.window.data2;
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
                // The canvas's device-pixel size, not the CSS size SDL reports.
                ufrontCanvasDevicePixelSize( SizeX, SizeY );
#endif
                // Resize the GL framebuffer to match the new window size.
                if( RenDev && SizeX > 0 && SizeY > 0 )
                    RenDev->SetRes( this, SizeX, SizeY, BlitFlags & BLIT_Fullscreen );
                break;
            case SDL_WINDOWEVENT_FOCUS_LOST:
                SetMouseCapture(0, 0, 0);
                break;
            }
            break;

        case SDL_TEXTINPUT:
            // Route printable characters to Engine->Key for console/chat text entry.
            // Iterate bytes for ASCII range only.
            for( const char* p = Ev.text.text; *p && p < Ev.text.text + sizeof(Ev.text.text); ++p )
            {
                if( *p < 0 )
                    break;  // Non-ASCII (high bit set), stop.
                // Pass the character as both the EInputKey and the Unicode arg. The
                // UnrealScript console KeyType handler (Console.uc / ExtendedConsole.uc)
                // gates character insertion behind `if( Key >= 0x20 )`, so passing
                // IK_None (0) would drop every printable character, as SDLDrv's
                // SDLViewport.cpp passed keysym.unicode as the Key.
                Client->Engine->Key( this, (EInputKey)(BYTE)*p, (TCHAR)*p );
            }
            break;

        case SDL_KEYDOWN:
        {
            // Bounds check scancode.
            if( Ev.key.keysym.scancode >= SDL2DRV_MAX_SCANCODES )
                break;
            BYTE Key = KeyMap[Ev.key.keysym.scancode];
            if( Key == 0 )
                break;

            // Alt+Enter toggles fullscreen, once per press: the key's auto-repeat while it is held toggles nothing.
            if( (Ev.key.keysym.mod & KMOD_ALT) && Key == IK_Enter )
            {
                if( !Ev.key.repeat )
                {
                    GToggleEnterHeld = 1;
                    ToggleFullscreen();
                }
                break;
            }
            if( Key == IK_Enter && GToggleEnterHeld )
            {
                // The toggle's Enter still held (Alt let go first) repeats nothing; a fresh press is a press.
                if( Ev.key.repeat )
                    break;
                GToggleEnterHeld = 0;
            }

            CauseInputEvent( Key, IST_Press );
            break;
        }

        case SDL_KEYUP:
        {
            // Bounds check scancode.
            if( Ev.key.keysym.scancode >= SDL2DRV_MAX_SCANCODES )
                break;
            BYTE Key = KeyMap[Ev.key.keysym.scancode];
            if( Key == 0 )
                break;
            if( Key == IK_Enter && GToggleEnterHeld )
            {
                GToggleEnterHeld = 0;
                break;
            }

            CauseInputEvent( Key, IST_Release );
            break;
        }

        case SDL_MOUSEBUTTONDOWN:
        {
            // Bounds check button index.
            if( Ev.button.button >= ARRAY_COUNT(MouseButtonMap) )
                break;
            BYTE Key = MouseButtonMap[Ev.button.button];
            if( Key == IK_None )
                break;

            // Track held mouse button state for MouseDelta.
            if( Ev.button.button == SDL_BUTTON_LEFT )   ViewportButtonFlags |= MOUSE_Left;
            if( Ev.button.button == SDL_BUTTON_RIGHT )  ViewportButtonFlags |= MOUSE_Right;
            if( Ev.button.button == SDL_BUTTON_MIDDLE ) ViewportButtonFlags |= MOUSE_Middle;

            CauseInputEvent( Key, IST_Press );
            break;
        }

        case SDL_MOUSEBUTTONUP:
        {
            // Bounds check button index.
            if( Ev.button.button >= ARRAY_COUNT(MouseButtonMap) )
                break;
            BYTE Key = MouseButtonMap[Ev.button.button];
            if( Key == IK_None )
                break;

            // Clear held mouse button state.
            if( Ev.button.button == SDL_BUTTON_LEFT )   ViewportButtonFlags &= ~MOUSE_Left;
            if( Ev.button.button == SDL_BUTTON_RIGHT )  ViewportButtonFlags &= ~MOUSE_Right;
            if( Ev.button.button == SDL_BUTTON_MIDDLE ) ViewportButtonFlags &= ~MOUSE_Middle;

            CauseInputEvent( Key, IST_Release );
            break;
        }

        case SDL_MOUSEWHEEL:
            if( Ev.wheel.y > 0 )
            {
                CauseInputEvent( IK_MouseWheelUp, IST_Press );
                CauseInputEvent( IK_MouseWheelUp, IST_Release );
            }
            else if( Ev.wheel.y < 0 )
            {
                CauseInputEvent( IK_MouseWheelDown, IST_Press );
                CauseInputEvent( IK_MouseWheelDown, IST_Release );
            }
            break;

        case SDL_MOUSEMOTION:
        {
            // The UE2 GUI reads WindowsMouseX/Y for cursor position and depends on
            // IK_MouseX/Y axis events for hover tracking. Two regimes, switched by the
            // GUI-owned bShowWindowsMouse flag (set on menu open/close once
            // bWindowsMouseAvailable is on -- see ResizeViewport):
            //   * Menu   (bShowWindowsMouse): ABSOLUTE -- track the OS cursor so the GUI
            //     (Scale==1.0) hit-tests under the visible browser cursor. SDL's
            //     Emscripten backend already scales motion.x/y into canvas (SizeX/SizeY).
            //   * In-game (!bShowWindowsMouse): RELATIVE -- accumulate deltas for
            //     pointer-locked mouse-look.
            INT DX = Ev.motion.xrel;
            INT DY = Ev.motion.yrel;

            if( bShowWindowsMouse )
            {
                WindowsMouseX = Ev.motion.x;
                WindowsMouseY = Ev.motion.y;
            }
            else
            {
                WindowsMouseX += DX;
                WindowsMouseY += DY;
            }

            // Clamp to viewport bounds.
            if( WindowsMouseX > (INT)SizeX ) WindowsMouseX = SizeX;
            if( WindowsMouseX < 0 )          WindowsMouseX = 0;
            if( WindowsMouseY > (INT)SizeY ) WindowsMouseY = SizeY;
            if( WindowsMouseY < 0 )          WindowsMouseY = 0;

            // Send axis events (drives both GUI hover re-eval and in-game look).
            if( DX )
                CauseInputEvent( IK_MouseX, IST_Axis, +DX );
            if( DY )
                CauseInputEvent( IK_MouseY, IST_Axis, -DY );

            // MouseDelta drives click-to-capture only; suppress it while a menu is up so
            // clicking a menu never re-grabs the pointer (UGameEngine also guards capture
            // on !bShowWindowsMouse).
            if( !bShowWindowsMouse && (DX || DY) )
                Client->Engine->MouseDelta( this, ViewportButtonFlags, DX, -DY );

            break;
        }

        // --- Game pads (one pad, the first connected). DefUser.ini binds every IK_Joy* target. ---
        default:
            break;
        }
    }

    unguard;
}

//
// Mouse capture for FPS mode.
// Uses SDL2 relative mouse mode (cursor hidden + pointer locked + raw input).
//
void USDL2Viewport::SetMouseCapture( UBOOL Capture, UBOOL Clip, UBOOL FocusOnly )
{
    guard(USDL2Viewport::SetMouseCapture);

    SDL_SetRelativeMouseMode( Capture ? SDL_TRUE : SDL_FALSE );

    // On release (entering a menu) seed the cursor to the viewport centre so the GUI
    // has a sane absolute position until the first motion event refreshes it.
    if( !Capture )
    {
        WindowsMouseX = SizeX / 2;
        WindowsMouseY = SizeY / 2;
    }

    unguard;
}

//
// Get localized key name via SDL2 API.
// Reverse-looks up KeyMap to find the SDL scancode for a given EInputKey,
// then uses SDL_GetKeyName to get the OS-localized name.
//
TCHAR* USDL2Viewport::GetLocalizedKeyName( EInputKey Key )
{
    guard(USDL2Viewport::GetLocalizedKeyName);

    static TCHAR Result[64];
    Result[0] = 0;

    // Reverse lookup: find the SDL scancode that maps to this EInputKey.
    SDL_Scancode FoundScancode = SDL_SCANCODE_UNKNOWN;
    for( INT i = 0; i < SDL2DRV_MAX_SCANCODES; i++ )
    {
        if( KeyMap[i] == (BYTE)Key )
        {
            FoundScancode = (SDL_Scancode)i;
            break;
        }
    }

    if( FoundScancode != SDL_SCANCODE_UNKNOWN )
    {
        // Get the localized key name from SDL2.
        const char* Name = SDL_GetKeyName( SDL_GetKeyFromScancode(FoundScancode) );
        if( Name && Name[0] )
        {
            // Convert from char* to TCHAR*.
            const TCHAR* WName = appFromAnsi(Name);
            appStrncpy( Result, WName, ARRAY_COUNT(Result) );
            return Result;
        }
    }

    // Fallback: return empty string.
    Result[0] = 0;
    return Result;

    unguard;
}
#endif // U2_RETAIL

/*-----------------------------------------------------------------------------
    The End.
-----------------------------------------------------------------------------*/
