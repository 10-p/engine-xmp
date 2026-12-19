/*=============================================================================
	GL4ESDrv.cpp: the GL4ES binding of OpenGLDrv.

	SDL2Drv creates the window and, from the attributes set here, an OpenGL ES 2.0 context (EGL on
	Android). gl4es is handed SDL's lookup of the OpenGL ES functions and initialised once, when the
	first context is current; the driver's OpenGL entry points are gl4es's.
=============================================================================*/

#if defined(__ANDROID__)
#include <string.h>
#include <sys/system_properties.h>	// __system_property_get: is this the emulator
#endif
#if defined(__EMSCRIPTEN__)
// The web: the viewport made the WebGL context on this worker (SDL2Viewport.cpp); its entry points and the frame's
// present are Emscripten's. Before the engine headers: <time.h> meets UnFile.h's clock(Timer) macro otherwise.
#include <emscripten/html5_webgl.h>
#endif

#include "GL4ESDrv.h"
#include <stdlib.h>

// gl4es (include/gl4esinit.h, include/gl4estranscode.h), declared by hand: its GL headers must not meet the driver's.
extern "C"
{
	void set_getprocaddress( void* (*NewProcAddress)( const char* ) );
	void initialize_gl4es( void );
	void* gl4es_GetProcAddress( const char* Name );
	unsigned int gl4es_dxt_upload_format( unsigned int DXTFormat );
	void gl4es_drawName( unsigned long long Name );
}

// OpenGLRenderInterface.cpp and OpenGLGolem.cpp name each draw through it.
extern void (*GOpenGLDrawName)( unsigned long long Name );

/*-----------------------------------------------------------------------------
	Package and class.
-----------------------------------------------------------------------------*/

IMPLEMENT_PACKAGE(GL4ESDrv);
IMPLEMENT_CLASS(UGL4ESRenderDevice);

UGL4ESRenderDevice::UGL4ESRenderDevice()
{
}

void UGL4ESRenderDevice::StaticConstructor()
{
	guard(UGL4ESRenderDevice::StaticConstructor);
	// UOpenGLRenderDevice::StaticConstructor declared the properties on its class and set the compiled defaults,
	// which this class's default object starts from. No multisampling: an OpenGL ES configuration with samples is
	// rare on phones and absent on the emulator, and the mode set would fail without one.
	NumAASamples = 0;
	// Frames on the display's refresh: none the screen never shows (heat, battery).
	UseVSync = 1;
#if U2_RETAIL
	// The driver exchanges red and blue of vertex colours itself: gl4es offers BGRA vertex arrays only with
	// LIBGL_VABGRA, and its conversion of colours in buffer objects loses translucent surfaces.
	UseBGRAVertexArrays = 0;
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	Binding.
-----------------------------------------------------------------------------*/

UBOOL UGL4ESRenderDevice::Init()
{
	guard(UGL4ESRenderDevice::Init);
	debugf( NAME_Init, TEXT("GL4ESDrv: OpenGLDrv through gl4es on OpenGL ES 2.0") );
	// SDL loads the OpenGL ES library itself when it makes the window: no desktop libGL to bind.
	GLLoaded = 1;
	return Super::Init();
	unguard;
}

#if U2_RETAIL
UBOOL UGL4ESRenderDevice::SetRes(UViewport* Viewport,INT NewX,INT NewY,UBOOL Fullscreen,INT ColorBytes)
#else
UBOOL UGL4ESRenderDevice::SetRes(UViewport* Viewport,INT NewX,INT NewY,UBOOL Fullscreen,INT ColorBytes,UBOOL bSaveSize)
#endif
{
	guard(UGL4ESRenderDevice::SetRes);
	// The context SDL2Drv makes for the mode set (the base class sets the buffer sizes).
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 2 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 0 );
#if U2_RETAIL
	return Super::SetRes( Viewport, NewX, NewY, Fullscreen, ColorBytes );
#else
	return Super::SetRes( Viewport, NewX, NewY, Fullscreen, ColorBytes, bSaveSize );
#endif
	unguard;
}

// The library under gl4es.
static void* GL4ES_RawGetProcAddress( const char* Name )
{
	return SDL_GL_GetProcAddress( Name );
}

// gl4es is configured through its environment only, before it is initialised; every value it reads is set here.
static void InitGL4ES()
{
	static UBOOL Initialized = 0;
	if( Initialized )
		return;
	Initialized = 1;

#if defined(__EMSCRIPTEN__)
	// The viewport's WebGL 2 context: gl4es's OpenGL ES 3 back end.
	setenv( "LIBGL_ES",				"3", 1 );
#else
	setenv( "LIBGL_ES",				"2", 1 );
#endif
	setenv( "LIBGL_NOBANNER",		"1", 1 );
	setenv( "LIBGL_NOERROR",		"0", 1 );	// glGetError keeps working (GLError)
	// Real buffer objects: tiled OpenGL ES drivers prefer them to client-side arrays.
	setenv( "LIBGL_USEVBO",			"1", 1 );
	setenv( "LIBGL_BATCH",			"0", 1 );	// no draw-call merging
	setenv( "LIBGL_AVOID16BITS",	"1", 1 );	// no 16-bit downsampling of textures
	setenv( "LIBGL_MIPMAP",			"0", 1 );
	setenv( "LIBGL_FPS",			"0", 1 );
	setenv( "LIBGL_SILENTSTUB",		"1", 1 );
	setenv( "LIBGL_NPOT",			"2", 1 );	// full non-power-of-two support advertised
	setenv( "LIBGL_NOTEXRECT",		"1", 1 );
	// No precompiled shader archive (gl4es would write one into $HOME).
	setenv( "LIBGL_NOPSA",			"1", 1 );
	// Some OpenGL ES drivers reject the int overloads gl4es inserts into converted shaders.
	setenv( "LIBGL_NOINTOVLHACK",	"1", 1 );
	// No framebuffer unbind and rebind around a draw that samples a texture of the bound framebuffer: gl4es turns that
	// workaround on by itself for ARM and Imagination GPUs, and its check can index the bound textures out of range.
	setenv( "LIBGL_FBOUNBIND",		"0", 1 );
#if defined(__EMSCRIPTEN__)
	// A new fixed-function program is built in the background instead of the frame waiting on the browser's GPU process
	// for each one (the lit meshes' light combinations make new programs all through a level). Until it is, a draw that
	// needs it uses the last ready program of its name (OpenGLDrv names each draw), else of the identity gl4es infers,
	// and is skipped with none (gl4es' USAGE.md, LIBGL_ASYNCPROGRAMS).
	setenv( "LIBGL_ASYNCPROGRAMS", "1", 1 );
	GOpenGLDrawName = gl4es_drawName;
#endif
#if defined(__ANDROID__)
	// The Android emulator's OpenGL ES translator advertises GL_EXT_texture_format_BGRA8888 and then uploads BGRA
	// textures with the channels and alpha wrong: there gl4es swizzles BGRA to RGBA itself.
	{
		char Qemu[PROP_VALUE_MAX] = { 0 }, Hardware[PROP_VALUE_MAX] = { 0 };
		__system_property_get( "ro.kernel.qemu", Qemu );
		__system_property_get( "ro.hardware", Hardware );
		if( Qemu[0] == '1' || strstr( Hardware, "goldfish" ) || strstr( Hardware, "ranchu" ) )
		{
			setenv( "LIBGL_NOBGRA", "1", 1 );
			debugf( NAME_Init, TEXT("GL4ESDrv: the Android emulator: gl4es converts BGRA textures itself (LIBGL_NOBGRA)") );
		}
	}
#endif

#if defined(__EMSCRIPTEN__)
	// The context is not SDL's: Emscripten's lookup knows the worker's current context.
	set_getprocaddress( emscripten_webgl_get_proc_address );
#else
	set_getprocaddress( GL4ES_RawGetProcAddress );
#endif
	initialize_gl4es();
	unsigned int DXT = gl4es_dxt_upload_format( GL_COMPRESSED_RGBA_S3TC_DXT5_EXT );
	debugf( NAME_Init, TEXT("GL4ESDrv: gl4es initialised; %s"),
		DXT == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT ? TEXT("DXT goes to the GPU as it is (S3TC)")
		: DXT == 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */ ? TEXT("DXT is transcoded to ASTC 4x4 by gl4es")
		: DXT ? TEXT("DXT is transcoded to ETC2 by gl4es")
		: TEXT("DXT is decoded to RGBA8 by gl4es (the GPU has no S3TC, ASTC or ETC2)") );
}

void UGL4ESRenderDevice::MakeCurrent()
{
	guard(UGL4ESRenderDevice::MakeCurrent);
	Super::MakeCurrent();
	// The first current context: gl4es reads the OpenGL ES library and the hardware's abilities through it.
	InitGL4ES();
	unguard;
}

void UGL4ESRenderDevice::FindProc( void*& ProcAddress, char* Name, char* SupportName, UBOOL& Supports, UBOOL AllowExt )
{
	guard(UGL4ESRenderDevice::FindProc);
	if( !ProcAddress )
		ProcAddress = gl4es_GetProcAddress( Name );
	if( !ProcAddress )
	{
		if( Supports )
			debugf( TEXT("GL4ESDrv: Missing function '%s' for '%s' support"), appFromAnsi(Name), appFromAnsi(SupportName) );
		Supports = 0;
	}
	unguard;
}

#if defined(__EMSCRIPTEN__)
void UGL4ESRenderDevice::Present( UViewport* Viewport )
{
	guard(UGL4ESRenderDevice::Present);
	// The context has explicit swap control (SDL2Viewport.cpp): this is the present.
	emscripten_webgl_commit_frame();
	unguard;
}
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
