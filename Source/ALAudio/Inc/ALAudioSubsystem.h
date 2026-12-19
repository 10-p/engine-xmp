/*=============================================================================
	ALAudioSubsystem.h: Unreal OpenAL Audio interface object.
	Copyright 1999-2001 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Daniel Vogel.
	* Ported to Linux by Ryan C. Gordon.
=============================================================================*/

#ifndef _INC_ALAUDIOSUBSYSTEM
#define _INC_ALAUDIOSUBSYSTEM

/*------------------------------------------------------------------------------------
	Dependencies.
------------------------------------------------------------------------------------*/

#include "altypes.h"
#include "alctypes.h"
typedef struct ALCdevice_struct ALCdevice;
typedef struct ALCcontext_struct ALCcontext;
#if __WIN32__
typedef ALenum (*EAXSet)(const GUID*, ALuint, ALuint, ALvoid*, ALuint);
typedef ALenum (*EAXGet)(const GUID*, ALuint, ALuint, ALvoid*, ALuint);
#else
//#include <AL/altypes.h>
//#include <AL/alctypes.h>
#endif

/*------------------------------------------------------------------------------------
	Helpers
------------------------------------------------------------------------------------*/

// Constants.

// Maximum number of audio channels.
#define MAX_AUDIOCHANNELS 32

// Maximum number of audio streams.
#if U2_RETAIL
#define MAX_AUDIOSTREAMS 8
#else
#define MAX_AUDIOSTREAMS 1		// (CE ALAudio.dll, Init 0x10008910: one stream, the music's)
#endif

// Maximum sound velocity in meters/ seconds.
#define MAX_SOUND_SPEED 300.f

// Amount of OpenAL buffers per stream.
#if U2_RETAIL
#define BUFFERS_PER_STREAM 2	// (the stock ALAudio.dll's: two buffers of 64 KB, RegisterSound 0x10003df0)
#else
#define BUFFERS_PER_STREAM 128	// (CE ALAudio.dll, RegisterSound 0x10007050: 8 MB of a stream queued at once)
#endif

// Size in bytes per buffer in stream.
#define STREAM_CHUNKSIZE 65536

#if U2_RETAIL
// The retail game's paths of streamed music and speech (stock PlayMusic 0x10003470, PlayVoice 0x10002460).
#define AL_MUSIC_PATH TEXT("..\\Music\\")
#define AL_VOICE_PATH TEXT("..\\Voice\\")

// Underwater (the sound's or the listener's head's volume is water): gain and pitch factors (stock Update).
#define UNDERWATER_VOLUME_FACTOR 0.9f
#define UNDERWATER_PITCH_FACTOR 0.77f

// The listener's velocity is given to OpenAL only below this (meters/second; stock Update).
#define MAX_LISTENER_SPEED 50.f

// The music stream of native builds (UAudioSubsystem::SetMusicStream, not in the stock DLL): buffers of 16-bit
// stereo frames, queued on a source of its own.
#define MUSICSTREAM_BUFFERS 4
#define MUSICSTREAM_FRAMES 4096
#endif

// Occlusion factor.
#define OCCLUSION_FACTOR 0.35f

// Priority modifier for playing sounds.
#define PLAYING_PRIORITY_MULTIPLIER 1.0f

// Conversion factor for Unreal units -> meter
#define DISTANCE_FACTOR ( 0.0254f / 2.f )


#if __WIN32__ && !U2_STOCK_ABI
// The OpenAL Soft beside the program, whatever UseDefaultDriver says: the games' inis set it, and the
// DefOpenAL32.dll they ship is OpenAL 1.0, without HRTF or EAX 3.0.
#define AL_DLL TEXT("OpenAL32.dll")
#define AL_DEFAULT_DLL TEXT("OpenAL32.dll")
#elif __WIN32__
#define AL_DLL TEXT("OpenAL32.dll")
#define AL_DEFAULT_DLL TEXT("DefOpenAL32.dll")
#elif defined(__ANDROID__)
// The APK's OpenAL Soft, as it packages it (no soname version on Android).
#define AL_DLL TEXT("libopenal.so")
#define AL_DEFAULT_DLL TEXT("libopenal.so")
#else
// The system's OpenAL (OpenAL Soft), by its soname.
#define AL_DLL TEXT("libopenal.so.1")
#define AL_DEFAULT_DLL TEXT("libopenal.so.1")
#endif
/*------------------------------------------------------------------------------------
	UGenericAudioSubsystem.
------------------------------------------------------------------------------------*/

struct ALSource
{
	USound*		Sound;
	ALuint		Source;
	AActor*		Actor;
	FVector		Location;
	FLOAT		Priority;
	FLOAT		Radius;
	FLOAT		ZoneRadius;
	FLOAT		UsedRadius;
	FLOAT		WantedRadius;
	DOUBLE		LastChange;
	FLOAT		Volume;
	FLOAT		FadeDuration;
	FLOAT		FadeTime;
	EFadeMode	FadeMode;
	INT			Flags;
	INT			Id;
	UBOOL		Started;
	UBOOL		Paused;
};

struct ALBuffer
{
	ALuint		Buffer;
	INT			Flags;
	FString		Name;
};

struct ALStream
{
	ALuint		Buffer[BUFFERS_PER_STREAM];
	INT			Id;
	INT			Flags;
	INT			Counter;
	INT			Processed;
	INT			Rate;
#if !U2_RETAIL	// (the stock ALStream is 0x38 bytes: no Looped)
	INT			Looped;
#endif
	UBOOL		Alive;
	UBOOL		Reset;
	ALuint		Format;
	void*		Data;
	FString		Name;
};

struct ALAmbient
{
	AActor*		Actor;
	FLOAT		Priority;
	DWORD		Flags;
	INT			Id;
};

#if U2_RETAIL
//
// The OpenAL implementation of the retail game's UAudioSubsystem: the stock ALAudio.dll (0xec bytes, 21 virtuals
// of its own after UObject's; analysis/ghidra/ALAudio.dll.c), written in ALAudioRetail.cpp. Natively the layout is
// ours (nothing outside this package reads its members); the stock offsets are noted where they explain the code.
//
class ALAUDIO_API UALAudioSubsystem : public UAudioSubsystem
{
	DECLARE_CLASS(UALAudioSubsystem,UAudioSubsystem,CLASS_Config,ALAudio)

	// Variables.
	UViewport*			Viewport;			// 0x2c
	DOUBLE				LastTime;			// 0x34: appSeconds of the last Update
	DOUBLE				LastHWUpdate;		// 0x3c: the viewport's CurrentTime of the last context commit
	FVector				LastPosition;		// 0x44
	UBOOL				LastRealtime;		// 0x50
	UI3DL2Listener*		OldListener;		// 0x54
	FPointRegion		RegionListener;		// 0x58

	// Channels.
	TArray<ALSource>	Sources;			// 0x64
	TArray<ALBuffer>	Buffers;			// 0x70
	TArray<ALStream>	Streams;			// 0x7c

	// AL specific
	ALCdevice*			SoundDevice;		// 0x88
	ALCcontext*			SoundContext;		// 0x8c
	void*				DLLHandle;			// 0x90

	// Configuration ([ALAudio.ALAudioSubsystem]; the stock StaticConstructor's properties).
	FLOAT				DopplerFactor,		// 0x94
						MusicVolume,		// 0x98
						SoundVolume,		// 0x9c
						TimeBetweenHWUpdates,	// 0xa0
						RollOff;			// 0xa4
	INT					MaxChannels;		// 0xa8 ("Channels")
	UBOOL				ReverseStereo,		// 0xac
						UsePrecache,		// 0xb0
						UseEAX,				// 0xb4
						Use3DSound,			// 0xb8
						UseMMSYSTEM,		// 0xbc ("CompatibilityMode")
						UseDefaultDriver;	// 0xc0
	// (0xc4 to 0xeb: ten statistics indices that the stock code never sets or reads.)

#if !U2_STOCK_ABI
	// The music stream (native builds only: SetMusicStream), on an AL source of its own.
	FAudioStreamSource*	MusicStream;
	ALuint				MusicStreamSource;
	ALuint				MusicStreamBuffers[MUSICSTREAM_BUFFERS];
	INT					MusicStreamRate;
	QWORD				MusicStreamPlayed;	// frames of the buffers played out
	SWORD				MusicStreamData[MUSICSTREAM_FRAMES*2];
#endif

	// Constructor.
	UALAudioSubsystem();
	void StaticConstructor();

	// UObject interface.
	void Destroy();
	void PostEditChange();
	void ShutdownAfterError();
	void Serialize(FArchive& Ar);

	// UAudioSubsystem interface.
	UBOOL Init();
	void SetViewport( UViewport* Viewport );
	UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar=*GLog );
	void Update( FSceneNode* SceneNode );
	void RegisterSound( USound* Sound );
	void UnregisterSound( USound* Sound );
	UBOOL PlaySound( AActor* Actor, INT Id, USound* Sound, FVector Location, FLOAT Volume, FLOAT Radius, FLOAT Pitch, INT Flags, FLOAT FadeDuration, FLOAT Priority = 0.f );
	void PauseAudio( INT bPauseMusic );
	void UnPauseAudio();
	UBOOL StopSound( AActor* Actor, USound* Sound, FLOAT FadeOutTime );
	UBOOL StopSoundSlot( AActor* Actor, INT Slot, INT bStopNoOverrideSounds );
	INT PlayMusic( FString Song, FLOAT FadeInTime );
	UBOOL StopMusic( INT SongHandle, FLOAT FadeOutTime );
	INT StopAllMusic( FLOAT FadeOutTime );
	FLOAT GetOggDuration( FString Filename );
	USound* PlayVoice( FString Filename, AActor* Actor, FLOAT Volume, FLOAT Radius, FLOAT Pitch );
	void StopVoice( AActor* Actor );
	void StopVoiceFile( FString Filename );
	void NoteDestroy( AActor* Actor );
	UViewport* GetViewport();
	void PrintStats();
#if !U2_STOCK_ABI
	void SetMusicStream( FAudioStreamSource* Source );
#endif

	// Internal functions.
	void SetVolumes();
	void StopSound( INT Index, FLOAT FadeOutTime );
	FLOAT SoundPriority( UViewport* Viewport, FVector Location, FLOAT Volume, FLOAT Radius, INT Flags );
	INT GetNewStream();
	void SetI3DL2Listener( UI3DL2Listener* Listener );
	UBOOL alError( TCHAR* Text, UBOOL Log = true );
#if !U2_STOCK_ABI
	void UpdateMusicStream();
	void StopMusicStream();
	ALCcontext* CreateContext( ALCdevice* Device, INT* Caps );
#endif

	// Dynamic binding.
	void FindProc( void*& ProcAddress, char* Name, char* SupportName, UBOOL& Supports, UBOOL AllowExt );
	void FindProcs( UBOOL AllowExt );
	UBOOL FindExt( const TCHAR* Name );
};
#else
//
// The Generic implementation of UAudioSubsystem.
//
class ALAUDIO_API UALAudioSubsystem : public UAudioSubsystem
{
	DECLARE_CLASS(UALAudioSubsystem,UAudioSubsystem,CLASS_Config,ALAudio)

	// Variables.
	UViewport*			Viewport;
	UViewport*			DummyViewport;
	DOUBLE				LastTime;
	DOUBLE		LastHWUpdate;
	FVector				LastPosition;
	UBOOL				LastRealtime;
	FString		PendingSong;
	UI3DL2Listener*		OldListener;
	FPointRegion		RegionListener;
	TArray<AActor*>		StaticAmbientSounds;

	// Channels.
	TArray<ALSource>	Sources;
	TArray<ALBuffer>	Buffers;
	TArray<ALStream>	Streams;

	// AL specific
	ALCdevice*			SoundDevice;
	ALCcontext*			SoundContext;
	void*		DLLHandle;

	// Configuration.
	FLOAT				DopplerFactor,
						MusicVolume,
						AmbientVolume,
						SoundVolume,
						TimeBetweenHWUpdates,
						RollOff;
	INT					MaxChannels;
	UBOOL				ReverseStereo,
						UsePrecache,
						UseEAX,
						Use3DSound,
						UseMMSYSTEM,
						UseDefaultDriver,
						DisablePitch,
						UseLowQualitySound;
    

	// Stats.
	class FALAudioStats
	{
	public:

		INT		STATS_FirstEntry,
				STATS_PlaySoundCycles,
				STATS_UpdateCycles,
				STATS_OcclusionCycles,
				STATS_PlaySoundCalls,
				STATS_OccludedSounds,
				STATS_ActiveStreamingSounds,
				STATS_ActiveRegularSounds,
				STATS_StoppedSounds,
				STATS_LastEntry;
		FALAudioStats();
		void Init();
	} ALAudioStats;

	// Constructor.
	UALAudioSubsystem();
	void StaticConstructor();

	// UObject interface.
	void Destroy();
	void PostEditChange();
	void ShutdownAfterError();
	void Serialize(FArchive& Ar);
	
	// UAudioSubsystem interface.
	UBOOL Init();
	void SetViewport( UViewport* Viewport );
	UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar=*GLog );
	void Update( FSceneNode* SceneNode );
	void RegisterSound( USound* Sound );
	void UnregisterSound( USound* Sound );
	UBOOL PlaySound( AActor* Actor, INT Id, USound* Sound, FVector Location, FLOAT Volume, FLOAT Radius, FLOAT Pitch, INT Flags, FLOAT FadeDuration, FLOAT Priority = 0.f );
	UBOOL StopSound( AActor* Actor, USound* Sound );
	void PauseAudio( UBOOL bPauseMusic );
	void UnPauseAudio();

	INT PlayMusic( FString Song, FLOAT FadeInTime );
	UBOOL StopMusic( INT SongHandle, FLOAT FadeOutTime );
	INT StopAllMusic( FLOAT FadeOutTime );

	UBOOL LowQualitySound() { return UseLowQualitySound; }

	void ChangeVoiceChatter( DWORD IpAddr, DWORD ControllerPort, UBOOL Add );
	void EnterVoiceChat();
	void LeaveVoiceChat();

	void NoteDestroy( AActor* Actor );
	UViewport* GetViewport();

	// Internal functions.
	void UpdateAmbientSounds( TArray<ALAmbient>& AmbientSounds, AActor* Actor, ULevel* Level, FVector& ViewLocation );
	void SetVolumes();
	void StopSound( INT Index );
	FLOAT SoundPriority( UViewport* Viewport, FVector Location, FLOAT Volume, FLOAT Radius, INT Flags );
	INT GetNewStream();
	INT NumStreamsAvailable();
	void SetI3DL2Listener( UI3DL2Listener* Listener );
	UBOOL alError( TCHAR* Text, UBOOL Log = true );
#if !U2_STOCK_ABI
	ALCcontext* CreateContext( ALCdevice* Device, INT* Caps );
#endif

	// Dynamic binding.
	void FindProc( void*& ProcAddress, char* Name, char* SupportName, UBOOL& Supports, UBOOL AllowExt );
	void FindProcs( UBOOL AllowExt );
	UBOOL FindExt( const TCHAR* Name );
};
#endif

#define AUTO_INITIALIZE_REGISTRANTS_ALAUDIO	\
	UALAudioSubsystem::StaticClass();

// The audio context Init makes: with OpenAL Soft's HRTF as the ini says (CreateContext, ALAudio.cpp).
#if !U2_STOCK_ABI
#define ALAUDIO_CREATE_CONTEXT(Device,Caps) CreateContext( Device, Caps )
#else
#define ALAUDIO_CREATE_CONTEXT(Device,Caps) alcCreateContext( Device, Caps )
#endif

#if defined(__EMSCRIPTEN__)
// openal-soft's own lookup of its entry points, every al* and alc* one (ALAudioWeb.cpp).
void* ALAudioWebProcAddress( const char* Name );
#endif

#endif