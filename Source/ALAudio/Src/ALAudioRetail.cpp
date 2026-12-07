/*=============================================================================
	ALAudioRetail.cpp: the retail Unreal II's OpenAL audio subsystem.

	Written from the stock ALAudio.dll of the retail game (build 829; the whole DLL
	decompiled in analysis/ghidra/ALAudio.dll.c), which is Epic's ALAudio of that
	time with Legend's changes. Each function carries its stock address. Compiled
	for the U2_RETAIL build only; XMP's subsystem is ALAudioSubsystem.cpp.

	What the native build changes, and nothing else:
	- OpenAL is the system's (or the bundled openal-soft), loaded by soname
	  (AL_DLL), on its default device; the stock opened OpenAL32.dll on
	  "DirectSound3D"/"DirectSound"/"MMSYSTEM".
	- EAX (Creative's Windows extension) only where __EAX__ is defined: never
	  natively.
	- Paths of .ogg files ("..\Music\", "..\Voice\") go through appUnixPath.
	- In a language other than int a voice file is read from
	  ..\Voice\<language>\ when it is there (VoicePath).
	- The music stream (SetMusicStream, MusicStream*), which the stock DLL does
	  not have: the portable DirectMusic replacement plays through it.
=============================================================================*/

#include "ALAudioPrivate.h"
#if U2_RETAIL

#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,8)
#endif
#include "vorbis/codec.h"
#include "vorbis/vorbisfile.h"
#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

// The UI's renderer (header only), as the engine's own statistics use it: PrintStats draws with it.
#include "../../UI/Inc/UnUIRender.h"

// OpenAL functions.
#define DYNAMIC_BIND 1
#define AL_EXT(name) static UBOOL SUPPORTS##name;
#define AL_PROC(ext,ret,func,parms) static ret (CDECL *func)parms;
#include "ALFuncs.h"
#undef AL_EXT
#undef AL_PROC

#if __WIN32__
#define __EAX__ 1
#endif

#if __EAX__
#define INITGUID 1
#undef DEFINE_GUID
#define OPENAL
//!!WARNING: relies on modified eax.h
#include <eax.h>
static EAXGet alEAXGet;
static EAXSet alEAXSet;
#else
static void* alEAXGet = NULL;
static void* alEAXSet = NULL;
#endif

// (OpenAL 1.1; the vendored headers are 1.0's.)
#ifndef AL_SAMPLE_OFFSET
#define AL_SAMPLE_OFFSET 0x1025
#endif

// The Engine's DirectMusic glue (Retail/UnMusicScript.cpp): the stock ALAudio.dll imports it.
ENGINE_API void DMShutdown();

// An .ogg file of the game opened for reading: natively the path's backslashes and case are the file system's.
static FILE* OpenOggFile( const TCHAR* Filename )
{
#if _WIN32
	return TCHAR_CALL_OS( _wfopen(Filename,TEXT("rb")), fopen(TCHAR_TO_ANSI(Filename),"rb") );
#else
	return fopen( appUnixPath(TCHAR_TO_ANSI(Filename)), "rb" );
#endif
}

// The path of a voice file of ..\Voice: in a language other than int, ..\Voice\<language>\<file> when it exists,
// else ..\Voice\<file>.
static FString VoicePath( const FString& Filename )
{
	if( appStricmp( UObject::GetLanguage(), TEXT("int") )!=0 )
	{
		FString Localized = FString::Printf( TEXT("%s%s\\%s"), AL_VOICE_PATH, UObject::GetLanguage(), *Filename );
		if( GFileManager->FileSize( *Localized ) >= 0 )
			return Localized;
	}
	return FString(AL_VOICE_PATH) + Filename;
}

/*------------------------------------------------------------------------------------
	UALAudioSubsystem.
------------------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UALAudioSubsystem);

//
// UALAudioSubsystem::UALAudioSubsystem (stock 0x10004a10).
//
UALAudioSubsystem::UALAudioSubsystem()
{
	guard(UALAudioSubsystem::UALAudioSubsystem);
	LastTime	 = appSeconds();
	LastHWUpdate = appSeconds();
	LastPosition = FVector(0,0,0);
#if !U2_STOCK_ABI
	MusicStream			= NULL;
	MusicStreamSource	= 0;
	appMemzero( MusicStreamBuffers, sizeof(MusicStreamBuffers) );
	MusicStreamRate		= 0;
	MusicStreamPlayed	= 0;
#endif
	unguard;
}

//
// UALAudioSubsystem::StaticConstructor (stock 0x10001c80).
//
void UALAudioSubsystem::StaticConstructor()
{
	guard(UALAudioSubsystem::StaticConstructor);
	new(GetClass(),TEXT("Use3DSound"),			RF_Public)UBoolProperty  (CPP_PROPERTY(Use3DSound          ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("UseEAX"),				RF_Public)UBoolProperty  (CPP_PROPERTY(UseEAX              ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("CompatibilityMode"),	RF_Public)UBoolProperty  (CPP_PROPERTY(UseMMSYSTEM         ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("UsePrecache"),			RF_Public)UBoolProperty  (CPP_PROPERTY(UsePrecache         ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("ReverseStereo"),		RF_Public)UBoolProperty  (CPP_PROPERTY(ReverseStereo       ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("UseDefaultDriver"),	RF_Public)UBoolProperty  (CPP_PROPERTY(UseDefaultDriver    ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("Channels"),			RF_Public)UIntProperty   (CPP_PROPERTY(MaxChannels         ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("MusicVolume"),			RF_Public)UFloatProperty (CPP_PROPERTY(MusicVolume         ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("SoundVolume"),			RF_Public)UFloatProperty (CPP_PROPERTY(SoundVolume         ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("DopplerFactor"),		RF_Public)UFloatProperty (CPP_PROPERTY(DopplerFactor       ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("RollOff"),				RF_Public)UFloatProperty (CPP_PROPERTY(RollOff             ), TEXT("ALAudio"), CPF_Config );
	new(GetClass(),TEXT("TimeBetweenHWUpdates"),RF_Public)UFloatProperty (CPP_PROPERTY(TimeBetweenHWUpdates), TEXT("ALAudio"), CPF_Config );
	unguard;
}

/*------------------------------------------------------------------------------------
	UObject Interface.
------------------------------------------------------------------------------------*/

//
// UALAudioSubsystem::PostEditChange (stock 0x10003d10).
//
void UALAudioSubsystem::PostEditChange()
{
	guard(UALAudioSubsystem::PostEditChange);

	// Validate configurable variables.
	SoundVolume = Clamp(SoundVolume,0.f,1.f);
	MusicVolume = Clamp(MusicVolume,0.f,1.f);

	SetVolumes();

	unguard;
}

//
// UALAudioSubsystem::Destroy (stock 0x10004ae0).
//
void UALAudioSubsystem::Destroy()
{
	guard(UALAudioSubsystem::Destroy);
	if( USound::Audio )
	{
		// Unhook.
		USound::Audio = NULL;

#if !U2_STOCK_ABI
		StopMusicStream();
#endif

		for( INT i=0; i<Sources.Num(); i++ )
		{
			StopSound( i, 0.f );
			alDeleteSources( 1, &Sources(i).Source );
		}
		Sources.Empty();

		if( Viewport )
		{
			for( TObjectIterator<USound> SoundIt; SoundIt; ++SoundIt )
				UnregisterSound( *SoundIt );
		}

		for( INT i=0; i<Buffers.Num(); i++ )
			alDeleteBuffers( 1, &Buffers(i).Buffer );
		Buffers.Empty();

		for( INT i=0; i<Streams.Num(); i++ )
			alDeleteBuffers( BUFFERS_PER_STREAM, &Streams(i).Buffer[0] );
		Streams.Empty();

		alcMakeContextCurrent( NULL );
		alcDestroyContext( SoundContext );
		alcCloseDevice( SoundDevice );

		SetViewport( NULL );

		appFreeDllHandle( DLLHandle );

		debugf( NAME_Exit, TEXT("OpenAL Audio subsystem shut down.") );
	}
	Super::Destroy();
	unguard;
}

//
// UALAudioSubsystem::ShutdownAfterError (stock 0x10002130): DirectMusic is shut down first.
//
void UALAudioSubsystem::ShutdownAfterError()
{
	guard(UALAudioSubsystem::ShutdownAfterError);

	DMShutdown();
	if( USound::Audio )
	{
		// Unhook.
		USound::Audio = NULL;

		alcMakeContextCurrent( NULL );
		alcDestroyContext( SoundContext );
		alcCloseDevice( SoundDevice );

		appFreeDllHandle( DLLHandle );

		debugf( NAME_Exit, TEXT("UALAudioSubsystem::ShutdownAfterError") );
	}

	Super::ShutdownAfterError();

	unguard;
}

//
// UALAudioSubsystem::Serialize (stock 0x100033c0).
//
void UALAudioSubsystem::Serialize( FArchive& Ar )
{
	guard(UALAudioSubsystem::Serialize);
	Super::Serialize(Ar);
	if( !Ar.IsLoading() && !Ar.IsSaving() )
	{
		for( INT i=0; i<Sources.Num(); i++ )
			Ar << Sources(i).Sound;
	}
	unguard;
}

/*------------------------------------------------------------------------------------
	UAudioSubsystem Interface.
------------------------------------------------------------------------------------*/

//
// UALAudioSubsystem::Init (stock 0x10004d10).
//
UBOOL UALAudioSubsystem::Init()
{
	guard(UALAudioSubsystem::Init);

	if( USound::Audio )
		return 1;

	guard(DynamicBinding);
	// Find DLL's.
	DLLHandle = NULL;
	if( !UseDefaultDriver )
	{
		DLLHandle = appGetSystemDllHandle( AL_DLL );
		if( !DLLHandle )
			debugf( NAME_Init, TEXT("Couldn't locate %s - trying default next."), AL_DLL );
	}
	if( !DLLHandle )
	{
		DLLHandle = appGetSystemDllHandle( AL_DEFAULT_DLL );
		if( !DLLHandle )
		{
			debugf( NAME_Init, TEXT("Couldn't locate %s - giving up."), AL_DEFAULT_DLL );
			return 0;
		}
	}

	// Find functions.
	SUPPORTS_AL = 1;
	FindProcs( 0 );
	if( !SUPPORTS_AL )
		return 0;
	unguard;

	if( UseEAX )
		Use3DSound = true;

	// (Natively the default device: the stock asked for DirectSound's.)
	char* Device = NULL;
#if __WIN32__
	Device = (char*)(UseMMSYSTEM ? "MMSYSTEM" : Use3DSound ? "DirectSound3D" : "DirectSound");
#endif
	guard(alcOpenDevice);
	SoundDevice = alcOpenDevice( (ALubyte*)Device );
	unguard;
	if( !SoundDevice )
	{
		debugf( NAME_Init, TEXT("ALAudio: no OpenAL devices found.") );
		return 0;
	}

	INT Caps[] = { ALC_FREQUENCY, 44100, 0 };
	guard(alcCreateContext);
	SoundContext = ALAUDIO_CREATE_CONTEXT( SoundDevice, Caps );
	unguard;
	if( !SoundContext )
	{
		debugf( NAME_Init, TEXT("ALAudio: context creation failed.") );
		return 0;
	}

	guard(alcMakeContextCurrent);
	alcMakeContextCurrent( SoundContext );
	unguard;

	if( alError(TEXT("Init")) )
	{
		debugf( NAME_Init, TEXT("ALAudio: makecurrent failed.") );
		return 0;
	}

	if( !MaxChannels )
		return 0;

	// Initialize channels.
	guard(InitializingChannels);
	Sources.Empty();
	for( INT i=0; i<Min(MaxChannels, MAX_AUDIOCHANNELS); i++ )
	{
		ALuint sid;
		alGenSources( 1, &sid );
		if( alError(TEXT("Init (creating sources)"),false) )
			break;
		Sources.AddZeroed( 1 );
		Sources(i).Source = sid;
		// Initialize rolloff so DS3D wrapper can set global rolloff. (HACK)
		alSourcef( sid, AL_ROLLOFF_FACTOR, RollOff );
	}
	if( !Sources.Num() )
	{
		debugf( NAME_Init, TEXT("ALAudio: couldn't allocate sources") );
		return 0;
	}
	unguard;

	// Initialize streams.
	Streams.Empty();
	Streams.AddZeroed( MAX_AUDIOSTREAMS );

	// Adjust global rolloff factor.
	if( RollOff <= 0.0f )
		RollOff = 1.0f;

	// Use DS3D distance model.
	alDistanceModel( AL_INVERSE_DISTANCE_CLAMPED );
	alDopplerFactor( DopplerFactor );

	// Check for EAX support.
	guard(CheckingForEAX);
	OldListener = NULL;
	alEAXGet	= NULL;
	alEAXSet	= NULL;
	UBOOL SupportsEAX = alIsExtensionPresent((ALubyte*)"EAX3.0") == AL_TRUE;
#if __EAX__
	if( UseEAX && SupportsEAX )
	{
		alEAXSet	= (EAXSet) alGetProcAddress((ALubyte*)"EAXSet");
		alEAXGet	= (EAXGet) alGetProcAddress((ALubyte*)"EAXGet");

		if( alEAXSet && alEAXGet )
		{
			// Set 'plain' EAX preset.
			ALuint uEnvironment = EAX_ENVIRONMENT_PLAIN;
			alEAXSet(&DSPROPSETID_EAX30_ListenerProperties,DSPROPERTY_EAXLISTENER_ENVIRONMENT,NULL, &uEnvironment, sizeof(ALuint));
			debugf( NAME_Init, TEXT("ALAudio: using EAX") );
		}
	}
#endif
	unguard;

	LastRealtime = 0;

	// (The stock statistics' Init, 0x10002a50, is empty.)

	// Initialized.
	USound::Audio = this;

	debugf( NAME_Init, TEXT("ALAudio: subsystem initialized.") );
	return 1;

	unguard;
}

//
// UALAudioSubsystem::SetViewport (stock 0x10005250): music plays on; the level's song starts with a new viewport.
//
void UALAudioSubsystem::SetViewport( UViewport* InViewport )
{
	guard(UALAudioSubsystem::SetViewport);

	// Stop playing sounds.
	for( INT i=0; i<Sources.Num(); i++ )
		if( Sources(i).Started && !(Sources(i).Flags & SF_Music) )
			StopSound( i, 0.f );

	if( Viewport != InViewport )
	{
		// Switch viewports.
		Viewport = InViewport;

		// Set listener region to 0.
		appMemzero( &RegionListener, sizeof(RegionListener) );

		if( Viewport && UsePrecache )
		{
			// Register everything that is not streamed.
			for( TObjectIterator<USound> SoundIt; SoundIt; ++SoundIt )
				if( !(SoundIt->Flags & SF_Streaming) )
					RegisterSound( *SoundIt );
		}

		if( Viewport && Viewport->Actor && Viewport->Actor->Song!=TEXT("") )
			PlayMusic( Viewport->Actor->Song, 3.0f );
	}

	unguard;
}

//
// UALAudioSubsystem::GetViewport (stock 0x10002210).
//
UViewport* UALAudioSubsystem::GetViewport()
{
	guard(UALAudioSubsystem::GetViewport);
	return Viewport;
	unguard;
}

//
// UALAudioSubsystem::RegisterSound (stock 0x10003df0).
//
void UALAudioSubsystem::RegisterSound( USound* Sound )
{
	guard(UALAudioSubsystem::RegisterSound);

	if( !Sound->Handle )
	{
		debugf( NAME_DevSound, TEXT("%1.3f Register sound: %s"), appSeconds(), Sound->GetPathName() );

		// Avoid recursion as USound->Load calls RegisterSound.
		Sound->Handle = 0xDEADBEEF;

		if( Sound->Flags & SF_Streaming )
		{
			BYTE* Data = (BYTE*)appMalloc( STREAM_CHUNKSIZE*BUFFERS_PER_STREAM, TEXT("ALAudioStreamInit") );
			// (Never freed, as in the stock code: the file stream's ov_clear only clears it.)
			OggVorbis_File* OggFile = (OggVorbis_File*)appMalloc( sizeof(OggVorbis_File), TEXT("ALAudioOggFile") );

			EFileStreamType Type = (Sound->Flags & SF_Music) ? ST_OggLooping : ST_Ogg;
			INT Id = GFileStream->CreateStream( *Sound->Filename, STREAM_CHUNKSIZE, BUFFERS_PER_STREAM, Data, Type, OggFile );
			if( Id < 0 )
			{
				debugf( NAME_DevSound, TEXT("Failed to register sound: %s"), *Sound->Filename );
				Sound->Handle = 0;
				return;
			}

			vorbis_info* VorbisInfo = ov_info( OggFile, -1 );

			Sound->Duration		= ov_time_total( OggFile, -1 );
			Sound->Handle		= GetNewStream() + 1;
			ALStream& Stream	= Streams(Sound->Handle-1);
			Stream.Flags		= Sound->Flags;
			Stream.Id			= Id+1;
			Stream.Counter		= 0;
			Stream.Processed	= 0;
			Stream.Alive		= 1;
			Stream.Reset		= 0;
			Stream.Rate			= VorbisInfo->rate;
			Stream.Name			= Sound->GetPathName();
			Stream.Data			= appMalloc( STREAM_CHUNKSIZE, TEXT("ALAudioStream") );

			alGenBuffers( BUFFERS_PER_STREAM, &Stream.Buffer[0] );
			alError(TEXT("Creating streaming buffer."));

			switch( VorbisInfo->channels )
			{
			case 1:
				Stream.Format = AL_FORMAT_MONO16;
				break;
			case 2:
				Stream.Format = AL_FORMAT_STEREO16;
				break;
			default:
				Stream.Format = 0;
				appErrorf( TEXT("Invalid sound data") );
				break;
			}

			for( INT i=0; i<BUFFERS_PER_STREAM; i++ )
				alBufferData( Stream.Buffer[i], Stream.Format, Data + i * STREAM_CHUNKSIZE, STREAM_CHUNKSIZE, Stream.Rate );

			// The initial request.
			GFileStream->RequestChunks( Stream.Id-1, 1, Stream.Data );

			appFree( Data );
		}
		else
		{
			// Load the data.
			Sound->Data.Load();
			check(Sound->Data.Num()>0);

			FWaveModInfo WaveInfo;
			WaveInfo.ReadWaveInfo( Sound->Data );

			ALint Format;
			if( *WaveInfo.pBitsPerSample == 8 )
			{
				debugf( NAME_DevSound, TEXT("WARNING: 8 bit sound detected [%s]"), Sound->GetPathName() );
				Format = (*WaveInfo.pChannels == 1) ? AL_FORMAT_MONO8 : AL_FORMAT_STEREO8;
			}
			else
				Format = (*WaveInfo.pChannels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;

			ALuint bid;
			alGenBuffers( 1, &bid );
			alError(TEXT("RegisterSound (generating buffer)"));

			alBufferData( bid, Format, WaveInfo.SampleDataStart, WaveInfo.SampleDataSize, *WaveInfo.pSamplesPerSec );

			// Unload the data.
			Sound->Data.Unload();

			if( alError(TEXT("RegisterSound (creating buffer)")) )
			{
				Sound->Handle = 0;
				return;
			}

			// (The stock buffer has no flags: a sound loops only when it is played with SF_Looping.)
			Sound->Handle = Buffers.AddZeroed( 1 ) + 1;
			ALBuffer& Buffer = Buffers(Sound->Handle-1);
			Buffer.Buffer	= bid;
			Buffer.Flags	= 0;
			Buffer.Name		= Sound->GetPathName();
		}
	}
	unguard;
}

//
// UALAudioSubsystem::UnregisterSound (stock 0x100041e0).
//
void UALAudioSubsystem::UnregisterSound( USound* Sound )
{
	guard(UALAudioSubsystem::UnregisterSound);

	for( INT i=0; i<Sources.Num(); i++ )
		if( Sources(i).Sound == Sound )
			StopSound( i, 0.f );

	alError(TEXT(""),false);
	if( Sound->Handle )
	{
		debugf( NAME_DevSound, TEXT("%1.3f Unregister sound: %s"), appSeconds(), Sound->GetPathName() );
		INT i = Sound->Handle - 1;
		if( Sound->Flags & SF_Streaming )
		{
			alDeleteBuffers( BUFFERS_PER_STREAM, &Streams(i).Buffer[0] );
			appMemzero( Streams(i).Buffer, sizeof(Streams(i).Buffer) );
			appFree( Streams(i).Data );
			// (The stock code zeroes the whole stream, its name included: the name's memory is dropped.)
			appMemzero( &Streams(i), sizeof(ALStream) );
		}
		else
		{
			alDeleteBuffers( 1, &Buffers(i).Buffer );
			Buffers(i).Buffer = 0;
			Buffers(i).Flags  = 0;
		}
		Sound->Handle = 0;
	}

	unguard;
}

//
// UALAudioSubsystem::PlaySound (stock 0x100053d0).
//
UBOOL UALAudioSubsystem::PlaySound( AActor* Actor, INT Id, USound* Sound, FVector Location, FLOAT Volume, FLOAT Radius, FLOAT Pitch, INT Flags, FLOAT FadeDuration, FLOAT InPriority )
{
	guard(UALAudioSubsystem::PlaySound);

	static INT FreeSlot;
	check(Radius);

	if( !Viewport || !Sound )
		return 0;
	if( !Sound->Handle )
	{
		RegisterSound( Sound );
		if( !Sound->Handle )
			return 0;
	}

	// Out of the viewport actor's earshot.
	APlayerController* ViewActor = Viewport->Actor;
	if( FDistSquared(Location,ViewActor->Location) > Square(Radius*GAudioMaxRadiusMultiplier) )
		return 0;
	if( Volume == 0.f )
		return 0;

	// Occlusion (the zone radius, and the used radius the occlusion factor shortens), then the priority.
	FLOAT	ZoneRadius		= Radius;
	FLOAT	UsedRadius		= Radius;
	UBOOL	RadiusComputed	= 0;
	FLOAT	Priority		= InPriority;
	if( !InPriority || (Id & 14) != SLOT_Ambient*2 )
	{
		if( !(Flags & SF_No3D) && Viewport && ViewActor )
		{
			guard(SoundOcclusion);
			AActor* ViewTarget = ViewActor->GetViewTarget();
			ULevel* Level = ViewTarget->XLevel;
			if( !Level->IsAudibleAt( Location, LastPosition, Actor, (ESoundOcclusion)(Actor ? Actor->SoundOcclusion : 0) ) )
			{
				FPointRegion RegionSource = Level->Model->PointRegion( ViewTarget->Level, Location );
				FLOAT RM	= Level->CalculateRadiusMultiplier( RegionSource.ZoneNumber, RegionListener.ZoneNumber );
				ZoneRadius	= RM * Radius;
				UsedRadius	= RM * Radius * OCCLUSION_FACTOR;
			}
			unguard;
		}
		RadiusComputed = 1;
		Priority = SoundPriority( Viewport, Location, Volume, UsedRadius, Flags );
	}

	// Allocate a new slot if requested.
	if( (Id&14)==2*SLOT_None )
		Id = 16 * --FreeSlot;

	// Find a voice to play the sound in: the same slot, or the lowest priority (a streamed sound never takes the
	// first voice).
	INT		Index			= -1;
	FLOAT	BestPriority	= Priority;
	guard(PlaySound::FindingVoice);
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( (Sources(i).Id&~1)==(Id&~1) )
		{
			// Skip if not interruptable.
			if( Id&1 )
				return 0;

			// Stop the sound.
			Index = i;
			break;
		}
		else if( Sources(i).Priority < BestPriority && (!(Sound->Flags & SF_Streaming) || i!=0) )
		{
			Index = i;
			BestPriority = Sources(i).Priority;
		}
	}
	unguard;

	// If no sound, or its priority is overruled, don't play it.
	if( Index==-1 )
		return 0;

	StopSound( Index, 0.f );

	Pitch  = Clamp<FLOAT>(Pitch,0.1f,2.0f);
	Volume = Clamp<FLOAT>(Volume,0.01f,1.0f);
	check( Index < Sources.Num() );

	// Calculate the radii now when the priority did not.
	guard(PlaySound::CalcRadius);
	if( !(Flags & SF_No3D) && !RadiusComputed && Viewport && ViewActor )
	{
		guard(SoundOcclusion);
		AActor* ViewTarget = ViewActor->GetViewTarget();
		ULevel* Level = ViewTarget->XLevel;
		if( !Level->IsAudibleAt( Location, LastPosition, Actor, (ESoundOcclusion)(Actor ? Actor->SoundOcclusion : 0) ) )
		{
			FPointRegion RegionSource = Level->Model->PointRegion( ViewTarget->Level, Location );
			FLOAT RM	= Level->CalculateRadiusMultiplier( RegionSource.ZoneNumber, RegionListener.ZoneNumber );
			ZoneRadius	= RM * Radius;
			UsedRadius	= RM * Radius * OCCLUSION_FACTOR;
		}
		unguard;
	}
	unguard;

	// Set up the voice.
	ALSource& Source	= Sources(Index);
	Source.ZoneRadius	= ZoneRadius;
	Source.UsedRadius	= UsedRadius;
	Source.WantedRadius	= UsedRadius;
	Source.Sound		= Sound;
	Source.Id			= Id;
	Source.Actor		= Actor;
	Source.Priority		= Priority;
	Source.Location		= (Flags & SF_No3D) ? FVector(0,0,0) : Location;
	Source.Radius		= Radius ? Radius : 10.f;
	Source.LastChange	= appSeconds();
	Source.FadeDuration	= FadeDuration;
	Source.FadeTime		= 0.f;
	Source.FadeMode		= FadeDuration > 0.f ? FADE_In : FADE_None;
	Source.Volume		= (Flags & SF_Music) ? 1.f : Volume;
	Source.Started		= 1;
	Source.Paused		= 0;
	if( Flags & SF_Streaming )
		Source.Flags	= Flags | Streams( Sound->Handle-1 ).Flags;
	else
		Source.Flags	= Flags | Buffers( Sound->Handle-1 ).Flags;

	ALuint sid = Source.Source;

#if __EAX__
	if( alEAXSet )
	{
		long Occlusion = Flags & SF_No3D ? 0 : (long) (868.589f * log( Max( Source.UsedRadius / Radius, 0.00001f) ) );
		alEAXSet(&DSPROPSETID_EAX30_BufferProperties, DSPROPERTY_EAXBUFFER_OCCLUSION, sid, &Occlusion, sizeof(Occlusion));
	}
#endif
	alSourcef( sid, AL_REFERENCE_DISTANCE, Source.UsedRadius * DISTANCE_FACTOR );

	// The gain: the sound's volume times the square of the configured one (silent while it fades in).
	FLOAT Gain   = Source.FadeMode == FADE_In ? 0.f : Source.Volume;
	FLOAT Master = (Source.Flags & SF_Music) ? MusicVolume : SoundVolume;
	alSourcef( sid, AL_GAIN, Clamp( Gain * Master * Master, 0.0f, 1.0f ) );
	alSourcef( sid, AL_PITCH, Pitch );
	alSourcei( sid, AL_LOOPING, (Source.Flags & SF_Looping) ? AL_TRUE : AL_FALSE );

	FVector ALLocation = Source.Location * DISTANCE_FACTOR;
	ALLocation.Z *= -1;
	alSourcefv( sid, AL_POSITION, (ALfloat*) &ALLocation );

	FVector Velocity = Actor ? Actor->Velocity : FVector(0,0,0);
	if( (Flags & SF_No3D) || Velocity.Size() > MAX_SOUND_SPEED )
		Velocity = FVector(0,0,0);
	else
		Velocity *= DISTANCE_FACTOR;
	alSourcefv( sid, AL_VELOCITY, (ALfloat*) &Velocity );

	//!!WARNING: DS3D doesn't support per source rolloff factor!
	alSourcef( sid, AL_ROLLOFF_FACTOR, RollOff );
	alSourcei( sid, AL_SOURCE_RELATIVE, (Flags & SF_No3D) ? AL_TRUE : AL_FALSE );

	if( Flags & SF_Streaming )
		alSourceQueueBuffers( sid, BUFFERS_PER_STREAM, &Streams( Sound->Handle-1 ).Buffer[0] );
	else
		alSourcei( sid, AL_BUFFER, Buffers( Sound->Handle-1 ).Buffer );

	alSourcePlay( sid );
	return 1;

	unguard;
}

//
// UALAudioSubsystem::StopSound (stock 0x100043c0): without an actor and a sound, every voice, music too.
//
UBOOL UALAudioSubsystem::StopSound( AActor* Actor, USound* Sound, FLOAT FadeOutTime )
{
	if( !Actor && !Sound )
	{
		for( INT i=0; i<Sources.Num(); i++ )
			StopSound( i, FadeOutTime );
		return 1;
	}

	UBOOL Stopped = 0;
	for( INT i=0; i<Sources.Num(); i++ )
	{
		UBOOL Match;
		if( Sound )
			Match = (!Actor || Actor == Sources(i).Actor) && Sound == Sources(i).Sound;
		else
			Match = Actor == Sources(i).Actor;
		if( Match )
		{
			StopSound( i, FadeOutTime );
			Stopped = 1;
		}
	}
	return Stopped;
}

//
// UALAudioSubsystem::StopSoundSlot (stock 0x10004470): the actor's (or anyone's) voices in that slot; the ones
// played as not interruptable only with bStopNoOverrideSounds.
//
UBOOL UALAudioSubsystem::StopSoundSlot( AActor* Actor, INT Slot, INT bStopNoOverrideSounds )
{
	guard(UALAudioSubsystem::StopSoundSlot);
	UBOOL Stopped = 0;
	for( INT i=0; i<Sources.Num(); i++ )
	{
		INT Id = Sources(i).Id;
		if( Id > 0
		&&	((Id ^ (Slot*2)) & 14) == 0
		&&	(!Actor || Actor == Sources(i).Actor)
		&&	(bStopNoOverrideSounds || !(Id & 1)) )
		{
			StopSound( i, 0.f );
			Stopped = 1;
		}
	}
	return Stopped;
	unguard;
}

//
// UALAudioSubsystem::NoteDestroy (stock 0x10004530).
//
void UALAudioSubsystem::NoteDestroy( AActor* Actor )
{
	guard(UALAudioSubsystem::NoteDestroy);
	check(Actor);
	check(Actor->IsValid());

	// Stop the actor's ambient sound, and dereference owned sounds.
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Actor == Actor )
		{
			if( (Sources(i).Id & 14) == SLOT_Ambient * 2 )
				StopSound( i, 0.f );
			else
				Sources(i).Actor = NULL; // Not interruptable sound.
		}
	}

	unguard;
}

//
// UALAudioSubsystem::PlayMusic (stock 0x10003470): Song is a file of ..\Music, extension included; the voice
// number + 1 is the song's handle.
//
INT UALAudioSubsystem::PlayMusic( FString Song, FLOAT FadeInTime )
{
	guard(UALAudioSubsystem::PlayMusic);

	if( Song != TEXT("") )
	{
		FString Filename = FString(AL_MUSIC_PATH) + Song;
		USound* Music = new( UObject::GetTransientPackage() )USound( *Filename, SF_Streaming | SF_Music );
		RegisterSound( Music );

		PlaySound( NULL, 2*SLOT_None | 1, Music, FVector(0,0,0), 1.f, 1000000.f, 1.f, SF_Streaming | SF_Music | SF_No3D | SF_NoUpdates, FadeInTime, 100.f );

		for( INT i=0; i<Sources.Num(); i++ )
			if( Sources(i).Sound == Music )
				return i+1;
	}

	return 0;
	unguard;
}

//
// UALAudioSubsystem::StopMusic (stock 0x10003630).
//
UBOOL UALAudioSubsystem::StopMusic( INT SongHandle, FLOAT FadeOutTime )
{
	guard(UALAudioSubsystem::StopMusic);

	SongHandle--;
	if( SongHandle < Sources.Num() && SongHandle >= 0 && Sources(SongHandle).Sound )
	{
		if( FadeOutTime > 0.f )
		{
			Sources(SongHandle).FadeTime		= 0.f;
			Sources(SongHandle).FadeDuration	= FadeOutTime;
			Sources(SongHandle).FadeMode		= FADE_Out;
		}
		else
			UnregisterSound( Sources(SongHandle).Sound );
		return 1;
	}
	return 0;
	unguard;
}

//
// UALAudioSubsystem::StopAllMusic (stock 0x10003730).
//
INT UALAudioSubsystem::StopAllMusic( FLOAT FadeOutTime )
{
	guard(UALAudioSubsystem::StopAllMusic);
	for( INT i=0; i<Sources.Num(); i++ )
		if( Sources(i).Flags & SF_Music )
			StopMusic( i+1, FadeOutTime );
	return 0;
	unguard;
}

//
// UALAudioSubsystem::GetOggDuration (stock 0x10002220): the length in seconds of an .ogg of ..\Voice, 0 when it
// cannot be read.
//
FLOAT UALAudioSubsystem::GetOggDuration( FString Filename )
{
	guard(UALAudioSubsystem::GetOggDuration);
	if( Filename != TEXT("") )
	{
		FString Path = VoicePath( Filename );
		FILE* File = OpenOggFile( *Path );
		if( !File )
			debugf( NAME_DevSound, TEXT("Failed to open Ogg File: %s"), *Path );
		else
		{
			OggVorbis_File* OggFile = (OggVorbis_File*)appMalloc( sizeof(OggVorbis_File), TEXT("ALAudioOggFile") );
			if( ov_open( File, OggFile, NULL, 0 ) == 0 )
			{
				// (ov_clear closes the file.)
				FLOAT Duration = ov_time_total( OggFile, -1 );
				ov_clear( OggFile );
				appFree( OggFile );
				return Duration;
			}
			debugf( NAME_DevSound, TEXT("Failed to read OggFile: %s"), *Path );
			fclose( File );
			// (The stock code keeps the OggVorbis_File's memory here.)
		}
	}
	return 0.f;
	unguard;
}

//
// UALAudioSubsystem::PlayVoice (stock 0x10002460): a streamed .ogg of ..\Voice at the actor, after its last voice.
//
USound* UALAudioSubsystem::PlayVoice( FString Filename, AActor* Actor, FLOAT Volume, FLOAT Radius, FLOAT Pitch )
{
	guard(UALAudioSubsystem::PlayVoice);
	StopVoice( Actor );
	if( Filename != TEXT("") )
	{
		FString Path = VoicePath( Filename );
		USound* Voice = new( UObject::GetTransientPackage() )USound( *Path, SF_Streaming );
		RegisterSound( Voice );
		PlaySound( Actor, 2*SLOT_None | 1, Voice, Actor->Location, Volume, Radius, Pitch, SF_Streaming, 0.f, 100.f );
		return Voice;
	}
	return NULL;
	unguard;
}

//
// UALAudioSubsystem::StopVoice (stock 0x100037d0): the first voice playing at the actor.
//
void UALAudioSubsystem::StopVoice( AActor* Actor )
{
	guard(UALAudioSubsystem::StopVoice);
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Actor == Actor )
		{
			UnregisterSound( Sources(i).Sound );
			return;
		}
	}
	unguard;
}

//
// UALAudioSubsystem::StopVoiceFile (stock 0x10003870): the first voice playing that file.
//
void UALAudioSubsystem::StopVoiceFile( FString Filename )
{
	guard(UALAudioSubsystem::StopVoiceFile);
	FString Path = VoicePath( Filename );
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Sound && Path == Sources(i).Sound->Filename )
		{
			UnregisterSound( Sources(i).Sound );
			return;
		}
	}
	unguard;
}

//
// UALAudioSubsystem::PauseAudio (stock 0x10003a40): music too with bPauseMusic.
//
void UALAudioSubsystem::PauseAudio( INT bPauseMusic )
{
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Id && (bPauseMusic || !(Sources(i).Flags & SF_Music)) )
		{
			Sources(i).Paused = 1;
			alSourcePause( Sources(i).Source );
		}
	}
}

//
// UALAudioSubsystem::UnPauseAudio (stock 0x10003aa0).
//
void UALAudioSubsystem::UnPauseAudio()
{
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Id )
		{
			Sources(i).Paused = 0;
			if( Sources(i).Started )
				alSourcePlay( Sources(i).Source );
		}
	}
}

//
// UALAudioSubsystem::Update (stock 0x10005d10).
//
static INT Compare( ALAmbient& A, ALAmbient& B )
{
	// (Stock 0x100025f0.)
	return (B.Priority - A.Priority >= 0) ? 1 : -1;
}
void UALAudioSubsystem::Update( FSceneNode* SceneNode )
{
	guard(UALAudioSubsystem::Update);

#if !U2_STOCK_ABI
	// (Native: the music stream is fed whatever the viewport.)
	UpdateMusicStream();
#endif
#if defined(__EMSCRIPTEN__)
	// The streams' requested chunks are read here, on the engine thread: the web runs no file streaming thread.
	appServiceFileStreams();
#endif

	if( !Viewport )
		return;

	// Projection/ Orientation.
	FVector ViewLocation = SceneNode->ViewOrigin;
	FVector ProjUp		 = SceneNode->CameraToWorld.TransformNormal(FVector(0,1000,0));
	ProjUp.Z = Abs( ProjUp.Z ); // Don't allow flipping "up".
	FVector ProjRight	 = SceneNode->CameraToWorld.TransformNormal(FVector(ReverseStereo ? -1000 : 1000,0,0));
	FVector ProjFront	 = ProjRight ^ ProjUp;

	ProjUp.Normalize();
	ProjRight.Normalize();
	ProjFront.Normalize();

	// Find out which zone the listener is in.
	ULevel* Level = Viewport->Actor->GetViewTarget()->XLevel;
	RegionListener = Level->Model->PointRegion( Viewport->Actor->GetViewTarget()->Level, ViewLocation );

	// Time passes...
	DOUBLE	Now			= appSeconds();
	FLOAT	DeltaTime	= Now - LastTime;
	LastTime			= Now;
	DeltaTime			= Clamp(DeltaTime,0.0001f,1.0f);

	UBOOL Realtime = Viewport->Actor && Viewport->IsRealtime() && !Level->IsPaused();

	// Stop the sounds if transitioning out of realtime. (The stock code calls XMP's StopSound(NULL,NULL), which
	// the retail overloads turn into StopSound(INT,FLOAT): only the first voice stops.)
	if( !Realtime && LastRealtime )
		StopSound( 0, 0.f );

	LastRealtime = Realtime;

	// Check for finished sounds.
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if(	Sources(i).Id && Sources(i).Sound && !(Sources(i).Flags & SF_Looping) )
		{
			ALint State;
			alGetSourcei( Sources(i).Source, AL_SOURCE_STATE, &State );
			if( State == AL_STOPPED )
			{
				if( !(Sources(i).Flags & SF_Streaming) )
					StopSound( i, 0.f );
				else if( Streams(Sources(i).Sound->Handle-1).Alive )
				{
					// Stream ran out of buffers.
					debugf( TEXT("WARNING: audio buffer underrun") );
					Streams(Sources(i).Sound->Handle-1).Reset = 1;
				}
				else
				{
					// Stream is finished.
					UnregisterSound( Sources(i).Sound );
				}
			}
		}
	}

	// See if any new ambient sounds need to be started: every actor of the level (the player's own weapon's
	// without 3D).
	guard(HandleAmbience);
	if( Realtime )
	{
		TArray<ALAmbient> AmbientSounds;
		for( INT i=0; i<Level->Actors.Num(); i++ )
		{
			AActor* Actor = Level->Actors(i);
			if( !Actor || !Actor->AmbientSound )
				continue;
			INT Id = Actor->GetIndex()*16 + SLOT_Ambient*2;
			INT j;
			for( j=0; j<Sources.Num(); j++ )
				if( Sources(j).Id==Id )
					break;
			if( j<Sources.Num() )
				continue;
			if( Actor->IsA(AWeapon::StaticClass()) && Actor->IsOwnedBy( Viewport->Actor->ViewTarget ) )
			{
				INT iAmbient = AmbientSounds.Add( 1 );
				AmbientSounds(iAmbient).Actor		= Actor;
				AmbientSounds(iAmbient).Priority	= SoundPriority( Viewport, Actor->Location, Actor->SoundVolume/255.f, Actor->SoundRadius, SF_Looping | SF_No3D | SF_UpdatePitch );
				AmbientSounds(iAmbient).Flags		= SF_Looping | SF_No3D | SF_UpdatePitch;
				AmbientSounds(iAmbient).Id			= Id;
			}
			else if( FDistSquared(Actor->Location,ViewLocation) <= Square(Actor->SoundRadius*GAudioMaxRadiusMultiplier) )
			{
				INT iAmbient = AmbientSounds.Add( 1 );
				AmbientSounds(iAmbient).Actor		= Actor;
				AmbientSounds(iAmbient).Priority	= SoundPriority( Viewport, Actor->Location, Actor->SoundVolume/255.f, Actor->SoundRadius, SF_Looping | SF_UpdatePitch );
				AmbientSounds(iAmbient).Flags		= SF_Looping | SF_UpdatePitch;
				AmbientSounds(iAmbient).Id			= Id;
			}
		}
		// Sort ambient sounds by priority to avoid thrashing of channels.
		if( AmbientSounds.Num() )
		{
			Sort( &AmbientSounds(0), AmbientSounds.Num() );
			for( INT iAmbient=0; iAmbient<AmbientSounds.Num(); iAmbient++ )
			{
				AActor* Actor = AmbientSounds(iAmbient).Actor;
				FLOAT Pitch = Clamp<FLOAT>( Actor->SoundPitch/64.f, 0.1f, 2.0f );
				// Early out if sound couldn't be played because of priority.
				if( !PlaySound( Actor, AmbientSounds(iAmbient).Id, Actor->AmbientSound, Actor->Location, Actor->SoundVolume/255.f, Actor->SoundRadius, Pitch, AmbientSounds(iAmbient).Flags, 0.f, AmbientSounds(iAmbient).Priority ) )
					break;
			}
		}
	}
	unguard;

	// Update all playing ambient sounds.
	guard(UpdateAmbience);
	for( INT i=0; i<Sources.Num(); i++ )
	{
		AActor* Actor = Sources(i).Actor;
		if( (Sources(i).Id&14) == SLOT_Ambient*2 && Actor )
		{
			if(	FDistSquared(ViewLocation,Actor->Location) > Square(Sources(i).ZoneRadius*GAudioMaxRadiusMultiplier)
			||	Actor->AmbientSound != Sources(i).Sound
			||	(GIsEditor && Actor->SoundRadius != Sources(i).Radius) )
				StopSound( i, 0.f );
		}
	}
	unguard;

	// Update all active sounds.
	guard(UpdateSounds);
	for( INT i=0; i<Sources.Num(); i++ )
	{
		if( Sources(i).Actor )
			check(Sources(i).Actor->IsValid());

		if( !Sources(i).Id || Sources(i).Paused )
			continue;

		// Manage streaming sounds.
		if( Sources(i).Flags & SF_Streaming )
		{
			guard(UpdateStreamingSounds);
			INT		Processed		= 0;
			INT		ChunksWaiting	= 0;
			UBOOL	Alive			= 0;

			ALStream& Stream = Streams(Sources(i).Sound->Handle - 1);
			alGetSourcei( Sources(i).Source, AL_BUFFERS_PROCESSED, &Processed );

			if( Stream.Alive )
				Alive = GFileStream->QueryStream( Stream.Id-1, ChunksWaiting );

			alError(TEXT("Before queueing."),false);
			if( Processed && !ChunksWaiting )
			{
				if( Stream.Alive )
				{
					alSourceUnqueueBuffers( Sources(i).Source, 1, &Stream.Buffer[Stream.Counter] );
					alBufferData( Stream.Buffer[Stream.Counter], Stream.Format, Stream.Data, STREAM_CHUNKSIZE, Stream.Rate );
					alSourceQueueBuffers( Sources(i).Source, 1, &Stream.Buffer[Stream.Counter] );

					GFileStream->RequestChunks( Stream.Id-1, 1, Stream.Data );
					++Stream.Counter %= BUFFERS_PER_STREAM;
				}

				if( !Alive )
				{
					GFileStream->DestroyStream( Stream.Id-1, false );
					Stream.Alive = 0;
				}
			}

			if( Stream.Reset )
			{
				// Start playing again as source was stopped because it ran out of buffers.
				alSourcePlay( Sources(i).Source );
				Stream.Reset = 0;
			}
			unguard;
		}

		// Update position, velocity, pitch and volume from the actor (if wanted).
		ALSource& Source	= Sources(i);
		FVector Velocity	= FVector(0,0,0);
		FLOAT	Volume		= Source.Volume;
		if( Source.Actor && !(Source.Flags & SF_NoUpdates) )
		{
			AActor* Actor = Source.Actor;
			Source.Location = Actor->Location;
			if( !(Source.Flags & SF_No3D) )
				Velocity = Actor->Velocity * DISTANCE_FACTOR;

			FLOAT Pitch = Actor->SoundPitch;
			if( (Source.Id&14) == SLOT_Ambient*2 )
			{
				Volume = Actor->SoundVolume / 255.f;
				Source.Volume = Volume;
			}
			if( Actor->LightType!=LT_None )
				Volume = Actor->LightBrightness * Volume / 255.f;

			// Under water (the sound's volume, or the listener's head): muffled.
			APawn* ViewPawn = Viewport->Actor->Pawn;
			if( Realtime && !(Source.Flags & SF_Streaming)
			&&	(Actor->PhysicsVolume->bWaterVolume || (ViewPawn && ViewPawn->HeadVolume->bWaterVolume)) )
			{
				Volume	*= UNDERWATER_VOLUME_FACTOR;
				Pitch	*= UNDERWATER_PITCH_FACTOR;
			}

			// Set pitch (every sound at an actor whose pitch is not the default 64).
			if( Pitch != 64.f )
				alSourcef( Source.Source, AL_PITCH, Clamp<FLOAT>( Pitch/64.f, 0.1f, 2.0f ) );
		}

		if( Source.FadeMode == FADE_In )
		{
			// Disregard initial loading time.
			if( DeltaTime < 1.f )
				Source.FadeTime += DeltaTime;
			if( Source.FadeTime < Source.FadeDuration )
				Volume = Volume / Source.FadeDuration * Source.FadeTime;
			else
				Source.FadeMode = FADE_None;
		}

		if( Source.FadeMode == FADE_Out )
		{
			// Disregard initial loading time.
			if( DeltaTime < 1.f )
				Source.FadeTime += DeltaTime;
			if( Source.FadeTime < Source.FadeDuration )
				Volume *= (1.f - Source.FadeTime / Source.FadeDuration);
			else
			{
				// Stop sound.
				if( Source.Flags & SF_Streaming )
					UnregisterSound( Source.Sound );
				else
					StopSound( i, 0.f );
				continue;
			}
		}

		// The gain: the square of the configured volume.
		FLOAT Master = (Source.Flags & SF_Music) ? MusicVolume : SoundVolume;
		alSourcef( Source.Source, AL_GAIN, Clamp( Master * Master * Volume, 0.0f, 1.0f ) );

		if( !(Source.Flags & SF_No3D) )
		{
			// Sound occlusion.
			FLOAT Radius = Source.Radius;
			if( !Level->IsAudibleAt( Source.Location, ViewLocation, Source.Actor, (ESoundOcclusion)(Source.Actor ? Source.Actor->SoundOcclusion : 0) ) )
			{
				FPointRegion RegionSource = Level->Model->PointRegion( Viewport->Actor->Level, Source.Location );
				FLOAT RM = Level->CalculateRadiusMultiplier( RegionSource.ZoneNumber, RegionListener.ZoneNumber );
				Source.ZoneRadius = RM * Radius;
				Radius = RM * Radius * OCCLUSION_FACTOR;
			}
			else
				Source.ZoneRadius = Radius;

			// Smooth transition between radii.
			if( Source.WantedRadius != Radius )
			{
				Source.LastChange	= Now;
				Source.WantedRadius	= Radius;
			}
			if( (Now - Source.LastChange) < 1.0 )
				Radius = Lerp( Source.UsedRadius, Radius, (FLOAT)(Now - Source.LastChange) );
			else
				Source.UsedRadius = Radius;

			Radius = Max( Radius, 1.f );

			// Set Radius.
#if __EAX__
			if( alEAXSet )
			{
				long Occlusion = (long) (868.589f * log( Max( Radius / Source.Radius, 0.00001f) ) );
				alEAXSet(&DSPROPSETID_EAX30_BufferProperties, DSPROPERTY_EAXBUFFER_OCCLUSION, Source.Source, &Occlusion, sizeof(Occlusion));
			}
#endif
			alSourcef( Source.Source, AL_REFERENCE_DISTANCE, Radius * DISTANCE_FACTOR );
		}

		// Update the priority.
		Source.Priority = SoundPriority( Viewport, Source.Location, Source.Volume, Source.ZoneRadius, Source.Flags );

		// Set position & velocity. (The velocity gets the distance factor twice, as in the stock code and XMP's.)
		if( !(Source.Flags & SF_No3D) )
		{
			FVector ALLocation = Source.Location * DISTANCE_FACTOR;
			if( Velocity.Size() > MAX_SOUND_SPEED )
				Velocity = FVector(0,0,0);
			else
				Velocity *= DISTANCE_FACTOR;
			ALLocation.Z *= -1;
			alSourcefv( Source.Source, AL_POSITION, (ALfloat*) &ALLocation );
			alSourcefv( Source.Source, AL_VELOCITY, (ALfloat*) &Velocity );
		}
	}
	unguard;

	// Set the listener's position, orientation and velocity. (The stock code's orientation: "at" is the camera's
	// up, "up" its front with Z turned; left and right come out as in XMP's at=front, up=up.)
	FLOAT Orientation[6] =
		{ ProjUp.X
		, ProjUp.Y
		, ProjUp.Z
		, ProjFront.X
		, ProjFront.Y
		, -ProjFront.Z };

	FVector ListenerVelocity = (ViewLocation - LastPosition) * (1.f / DeltaTime) * DISTANCE_FACTOR;
	LastPosition		= ViewLocation;
	ViewLocation		*= DISTANCE_FACTOR;
	ViewLocation.Z		*= -1;

	alListenerfv( AL_POSITION, (ALfloat *) &ViewLocation );
	alListenerfv( AL_ORIENTATION, (ALfloat *) Orientation );
	if( ListenerVelocity.Size() < MAX_LISTENER_SPEED )
		alListenerfv( AL_VELOCITY, (ALfloat *) &ListenerVelocity );

	// Set I3DL2 listener zone effect.
	SetI3DL2Listener( RegionListener.Zone->ZoneEffect );

	// Deferred commit (enforce min time between updates).
	if( Viewport->CurrentTime < LastHWUpdate )
		LastHWUpdate = Viewport->CurrentTime;
	if( (Viewport->CurrentTime - LastHWUpdate) >= (TimeBetweenHWUpdates * 0.001f) )
	{
		LastHWUpdate = Viewport->CurrentTime;
		alcProcessContext( SoundContext );
		alcSuspendContext( SoundContext );
	}

	unguard;
}

//
// UALAudioSubsystem::Exec (stock 0x10004620).
//
UBOOL UALAudioSubsystem::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UALAudioSubsystem::Exec);
	const TCHAR* Str = Cmd;
	if( ParseCommand(&Str,TEXT("PAUSESOUNDS")) )
	{
		PauseAudio( 1 );
		return 1;
	}
	else if( ParseCommand(&Str,TEXT("UNPAUSESOUNDS")) )
	{
		UnPauseAudio();
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("STOPSOUNDS")) )
	{
		// Stop all playing sounds except music.
		for( INT i=0; i<Sources.Num(); i++ )
			if( !(Sources(i).Flags & SF_Music) )
				StopSound( i, 0.f );
		alcProcessContext( SoundContext );
		alcSuspendContext( SoundContext );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("WEAPONRADIUS")) )
	{
		if( appStrcmp(Cmd,TEXT("")) != 0 )
			GAudioDefaultRadius = appAtof(Cmd);
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("ROLLOFF")) )
	{
		if( appStrcmp(Cmd,TEXT("")) != 0 )
		{
			RollOff = appAtof(Cmd);
			// (Stock: XMP's StopSound(NULL,NULL) turned into StopSound(INT,FLOAT), the first voice only.)
			StopSound( 0, 0.f );
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("AUDIOCHANNELSUSED")) )
	{
		INT NumChannels=0;
		for( INT i=0; i<Sources.Num(); i++ )
			if( Sources(i).Sound || Sources(i).Actor )
				NumChannels++;
		Ar.Logf( TEXT("%d"), NumChannels );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("AUDIOCHANNELSTOTAL")) )
	{
		Ar.Logf( TEXT("%d"), Sources.Num() );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SOUNDVOLUME")) )
	{
		Ar.Logf( TEXT("%f"), SoundVolume );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("MUSICVOLUME")) )
	{
		Ar.Logf( TEXT("%f"), MusicVolume );
		return 1;
	}
	return 0;
	unguard;
}

//
// UALAudioSubsystem::PrintStats (stock 0x10007150): two lines per voice on the viewport's canvas.
//
void UALAudioSubsystem::PrintStats()
{
	guard(UALAudioSubsystem::PrintStats);
	FDefaultUIRenderer Ren( Viewport );
	INT X = 8, Y = 8;
	TCHAR Text[1024];
	for( INT i=0; i<Sources.Num(); i++ )
	{
		ALSource& S = Sources(i);
		FColor Color = (!S.Sound && !S.Actor) ? FColor(0x80,0x80,0x80,0xff) : FColor(0xff,0xff,0xff,0xff);
		const TCHAR* ActorName = S.Actor ? S.Actor->GetName() : TEXT("None");
		const TCHAR* SoundName = S.Sound ? S.Sound->GetName() : TEXT("None");
		FLOAT Dist = (S.Location - Viewport->Actor->GetViewTarget()->Location).Size();
		appSprintf( Text, TEXT("Sound=%20s Actor=%32s Loc=%6i,%6i,%6i Pri=%5.3f Dist=%6.1f Rad=%6.1f ZoneRad=%6.1f UsedRad=%6.1f WantRad=%6.1f"),
			SoundName, ActorName, appRound(S.Location.X), appRound(S.Location.Y), appRound(S.Location.Z),
			S.Priority, Dist, S.Radius, S.ZoneRadius, S.UsedRadius, S.WantedRadius );
		Ren.DrawString( Text, X, Y, Viewport->Canvas->DebugFont, 0.f, PF_AlphaTexture, Color );
		Y += 8;
		const TCHAR* FadeMode = S.FadeMode==FADE_None ? TEXT("None") : S.FadeMode==FADE_In ? TEXT("In") : S.FadeMode==FADE_Out ? TEXT("Out") : TEXT("Unknown");
		appSprintf( Text, TEXT("    Vol=%1.1f FadeDur=%2.1f FadeTime=%2.1f FadeMode=%4s Loop=%d Stream=%d Music=%d No3D=%d UpdatePitch=%d NoUpdate=%d HiPri=%d Started=%d Paused=%d LastCng=%6.1f"),
			S.Volume, S.FadeDuration, S.FadeTime, FadeMode, S.Flags & SF_Looping, S.Flags & SF_Streaming, S.Flags & SF_Music,
			S.Flags & SF_No3D, S.Flags & SF_UpdatePitch, S.Flags & SF_NoUpdates, S.Flags & 0x80, S.Started, S.Paused, S.LastChange );
		Ren.DrawString( Text, X, Y, Viewport->Canvas->DebugFont, 0.f, PF_AlphaTexture, Color );
		Y += 12;
	}
	Ren.Flush();
	unguard;
}

/*------------------------------------------------------------------------------------
	Internals.
------------------------------------------------------------------------------------*/

//
// UALAudioSubsystem::SetVolumes (stock 0x10003960): music voices get the square of the music volume.
//
void UALAudioSubsystem::SetVolumes()
{
	guard(UALAudioSubsystem::SetVolumes);
	for( INT i=0; i<Sources.Num(); i++ )
		if( Sources(i).Flags & SF_Music )
			alSourcef( Sources(i).Source, AL_GAIN, Clamp( MusicVolume * MusicVolume, 0.f, 1.f ) );
	unguard;
}

//
// UALAudioSubsystem::StopSound (stock 0x10003af0): a voice, at once or fading out.
//
void UALAudioSubsystem::StopSound( INT i, FLOAT FadeOutTime )
{
	guard(UALAudioSubsystem::StopSound);

	ALSource& Source = Sources(i);
	if( Source.Id != 0 )
	{
		if( FadeOutTime > 0.f )
		{
			Source.FadeTime		= 0.f;
			Source.FadeDuration	= FadeOutTime;
			Source.FadeMode		= FADE_Out;
			return;
		}

		if( Source.Flags & SF_Streaming )
			GFileStream->DestroyStream( Streams(Source.Sound->Handle-1).Id-1, false );

		if( Source.Source )
		{
			alSourceStop( Source.Source );
			alSourcei( Source.Source, AL_BUFFER, 0 );
		}

		Source.Sound	= NULL;
		Source.Actor	= NULL;
		Source.Flags	= 0;
		Source.Priority	= 0;
		Source.Id		= 0;
		Source.Started	= 0;
		Source.Paused	= 0;
	}
	unguard;
}

//
// UALAudioSubsystem::SoundPriority (stock 0x100048c0): the volume scaled down with the squared distance, plus
// 3 for music, 2 streamed, 1 without 3D, 1 for flag 0x80 (PrintStats calls it HiPri).
//
FLOAT UALAudioSubsystem::SoundPriority( UViewport* Viewport, FVector Location, FLOAT Volume, FLOAT Radius, INT Flags )
{
	guard(UALAudioSubsystem::SoundPriority);
	FLOAT RadiusFactor = 1.f;
	if( Radius != 0.f )
	{
		AActor* ViewTarget = Viewport->Actor->GetViewTarget();
		RadiusFactor = 1.f - FDistSquared(ViewTarget->Location,Location) / Square(Radius*GAudioMaxRadiusMultiplier);
		RadiusFactor = Clamp( RadiusFactor, 0.01f, 1.f );
	}
	return RadiusFactor * Volume
		+ ((Flags & SF_Music)		? 3 : 0)
		+ ((Flags & 0x80)			? 1 : 0)
		+ ((Flags & SF_No3D)		? 1 : 0)
		+ ((Flags & SF_Streaming)	? 2 : 0);
	unguard;
}

//
// UALAudioSubsystem::GetNewStream (stock 0x10003c30).
//
INT UALAudioSubsystem::GetNewStream()
{
	guard(UALAudioSubsystem::GetNewStream);
	for( INT i=0; i<Streams.Num(); i++ )
	{
		if( Streams(i).Id == 0 )
		{
			appMemzero( &Streams(i), sizeof(ALStream) );
			return i;
		}
	}
	appErrorf( TEXT("More than %i streams in use"), MAX_AUDIOSTREAMS );
	return -1;
	unguard;
}

//
// UALAudioSubsystem::SetI3DL2Listener (stock 0x10002630): EAX's environment from the zone's listener; nothing
// without EAX (natively always).
//
void UALAudioSubsystem::SetI3DL2Listener( UI3DL2Listener* Listener )
{
	guard(SetI3DL2Listener);

#if __EAX__
	// Do nothing if EAX isn't supported.
	if( !UseEAX || !alEAXSet || !alEAXGet )
		return;

	// Check whether update is necessary.
	if( (OldListener == Listener) && (!Listener || !Listener->Updated) )
		return;

	OldListener	= Listener;

	_EAXLISTENERPROPERTIES EAXProperties;
	if( !Listener )
	{
		// Set 'plain' EAX preset.
		appMemzero(&EAXProperties, sizeof(EAXProperties));
		EAXProperties.ulEnvironment				= EAX_ENVIRONMENT_GENERIC;
		EAXProperties.flEnvironmentSize			= 7.5f;
		EAXProperties.flEnvironmentDiffusion	= 1.0;
		EAXProperties.lRoom						= -10000;
		EAXProperties.flDecayTime				= 1.49f;
		EAXProperties.flDecayHFRatio			= 0.83f;
		EAXProperties.flDecayLFRatio			= 1.00f;
		EAXProperties.lReflections				= -2602;
		EAXProperties.flReflectionsDelay		= 0.007f;
		EAXProperties.lReverb					= 200;
		EAXProperties.flReverbDelay				= 0.011f;
		EAXProperties.flEchoTime				= 0.25f;
		EAXProperties.flModulationTime			= 0.25f;
		EAXProperties.flHFReference				= 5000.f;
		EAXProperties.flLFReference				= 250.f;
		EAXProperties.flRoomRolloffFactor		= RollOff;
		EAXProperties.ulFlags					= EAXLISTENERFLAGS_DECAYTIMESCALE | EAXLISTENERFLAGS_REFLECTIONSSCALE
												| EAXLISTENERFLAGS_REFLECTIONSDELAYSCALE | EAXLISTENERFLAGS_REVERBSCALE
												| EAXLISTENERFLAGS_REVERBDELAYSCALE | EAXLISTENERFLAGS_DECAYHFLIMIT;
	}
	else
	{
		DWORD Flags = 0;
		if( Listener->bDecayTimeScale )			Flags |= EAXLISTENERFLAGS_DECAYTIMESCALE;
		if( Listener->bReflectionsScale )		Flags |= EAXLISTENERFLAGS_REFLECTIONSSCALE;
		if( Listener->bReflectionsDelayScale )	Flags |= EAXLISTENERFLAGS_REFLECTIONSDELAYSCALE;
		if( Listener->bReverbScale )			Flags |= EAXLISTENERFLAGS_REVERBSCALE;
		if( Listener->bReverbDelayScale )		Flags |= EAXLISTENERFLAGS_REVERBDELAYSCALE;
		if( Listener->bEchoTimeScale )			Flags |= EAXLISTENERFLAGS_ECHOTIMESCALE;
		if( Listener->bModulationTimeScale )	Flags |= EAXLISTENERFLAGS_MODULATIONTIMESCALE;
		if( Listener->bDecayHFLimit )			Flags |= EAXLISTENERFLAGS_DECAYHFLIMIT;

		EAXProperties.ulEnvironment				= EAX_ENVIRONMENT_GENERIC;
		EAXProperties.flEnvironmentSize			= Listener->EnvironmentSize;
		EAXProperties.flEnvironmentDiffusion	= Listener->EnvironmentDiffusion;
		EAXProperties.lRoom						= Listener->Room;
		EAXProperties.lRoomHF					= Listener->RoomHF;
		EAXProperties.lRoomLF					= Listener->RoomLF;
		EAXProperties.flDecayTime				= Listener->DecayTime;
		EAXProperties.flDecayHFRatio			= Listener->DecayHFRatio;
		EAXProperties.flDecayLFRatio			= Listener->DecayLFRatio;
		EAXProperties.lReflections				= Listener->Reflections;
		EAXProperties.flReflectionsDelay		= Listener->ReflectionsDelay;
		EAXProperties.vReflectionsPan			= *((EAXVECTOR*)&Listener->ReflectionsPan);
		EAXProperties.lReverb					= Listener->Reverb;
		EAXProperties.flReverbDelay				= Listener->ReverbDelay;
		EAXProperties.vReverbPan				= *((EAXVECTOR*)&Listener->ReverbPan);
		EAXProperties.flEchoTime				= Listener->EchoTime;
		EAXProperties.flEchoDepth				= Listener->EchoDepth;
		EAXProperties.flModulationTime			= Listener->ModulationTime;
		EAXProperties.flModulationDepth			= Listener->ModulationDepth;
		EAXProperties.flAirAbsorptionHF			= Listener->AirAbsorptionHF;
		EAXProperties.flHFReference				= Listener->HFReference;
		EAXProperties.flLFReference				= Listener->LFReference;
		EAXProperties.flRoomRolloffFactor		= Listener->RoomRolloffFactor ? Listener->RoomRolloffFactor : RollOff;
		EAXProperties.ulFlags					= Flags;

		// Change has been commited.
		Listener->Updated = false;
	}
	alEAXSet(&DSPROPSETID_EAX30_ListenerProperties,DSPROPERTY_EAXLISTENER_ALLPARAMETERS, NULL, &EAXProperties, sizeof(EAXProperties));
#endif  // __EAX__

	unguard;
}

//
// UALAudioSubsystem::alError (stock 0x10002930).
//
UBOOL UALAudioSubsystem::alError( TCHAR* Text, UBOOL Log )
{
	ALint Error = alGetError();
	if( Error == AL_NO_ERROR )
		return false;
	if( Log )
	{
		switch( Error )
		{
		case AL_INVALID_NAME:
			debugf( TEXT("ALAudio: AL_INVALID_NAME in %s"), Text );
			break;
		case AL_INVALID_ENUM:
			debugf( TEXT("ALAudio: AL_INVALID_ENUM in %s"), Text );
			break;
		case AL_INVALID_VALUE:
			debugf( TEXT("ALAudio: AL_INVALID_VALUE in %s"), Text );
			break;
		case AL_INVALID_OPERATION:
			debugf( TEXT("ALAudio: AL_INVALID_OPERATION in %s"), Text );
			break;
		case AL_OUT_OF_MEMORY:
			debugf( TEXT("ALAudio: AL_OUT_OF_MEMORY in %s"), Text );
			break;
		default:
			debugf( TEXT("ALAudio: Unknown error in %s"), Text );
		}
	}
	return true;
}

//
// UALAudioSubsystem::FindExt (stock 0x10002a60).
//
UBOOL UALAudioSubsystem::FindExt( const TCHAR* Name )
{
	guard(UALAudioSubsystem::FindExt);
	UBOOL Result = appStrfind(appFromAnsi((char*)alGetString(AL_EXTENSIONS)),Name)!=NULL;
	if( Result )
		debugf( NAME_Init, TEXT("Device supports: %s"), Name );
	return Result;
	unguard;
}

//
// UALAudioSubsystem::FindProc (stock 0x10002b20).
//
void UALAudioSubsystem::FindProc( void*& ProcAddress, char* Name, char* SupportName, UBOOL& Supports, UBOOL AllowExt )
{
	guard(UALAudioSubsystem::FindProc);
#if defined(__EMSCRIPTEN__)
	// The web links openal-soft into the program (ALAudioWeb.cpp).
	ProcAddress = ALAudioWebProcAddress( Name );
#else
	ProcAddress = appGetDllExport( DLLHandle, appFromAnsi(Name) );
	if( !ProcAddress && Supports && AllowExt )
		ProcAddress = alGetProcAddress( (ALubyte*) Name );
#endif
	if( !ProcAddress )
	{
		if( Supports )
			debugf( TEXT("   Missing function '%s' for '%s' support"), appFromAnsi(Name), appFromAnsi(SupportName) );
		Supports = 0;
	}
	unguard;
}

//
// UALAudioSubsystem::FindProcs (stock 0x10002c20).
//
void UALAudioSubsystem::FindProcs( UBOOL AllowExt )
{
	guard(UALAudioSubsystem::FindProcs);
	#define AL_EXT(name) if( AllowExt ) SUPPORTS##name = FindExt( TEXT(#name)+1 );
	#define AL_PROC(ext,ret,func,parms) FindProc( *(void**)&func, #func, #ext, SUPPORTS##ext, AllowExt );
	#include "ALFuncs.h"
	#undef AL_EXT
	#undef AL_PROC
	unguard;
}

/*------------------------------------------------------------------------------------
	The music stream (native builds only; not in the stock ALAudio.dll).

	The portable DirectMusic replacement hands its player over as an FAudioStreamSource
	(UnAudio.h). Its PCM, 16-bit stereo, goes through MUSICSTREAM_BUFFERS buffers of
	MUSICSTREAM_FRAMES frames queued on an AL source of its own, beside the 32 voices
	and untouched by PauseAudio, StopSound and the music volume (the source applies
	that itself, as DirectMusic did). The buffers are refilled in Update, on the game
	thread: when Update does not run (a level loads) the stream runs dry and starts
	again with the next Update, the player's time stopped meanwhile.
------------------------------------------------------------------------------------*/

#if !U2_STOCK_ABI

void UALAudioSubsystem::SetMusicStream( FAudioStreamSource* Source )
{
	guard(UALAudioSubsystem::SetMusicStream);
	if( Source == MusicStream )
		return;
	StopMusicStream();
	if( !Source || !USound::Audio )
		return;

	alGenSources( 1, &MusicStreamSource );
	if( alError(TEXT("SetMusicStream (creating source)")) )
	{
		MusicStreamSource = 0;
		return;
	}
	alGenBuffers( MUSICSTREAM_BUFFERS, MusicStreamBuffers );
	if( alError(TEXT("SetMusicStream (creating buffers)")) )
	{
		alDeleteSources( 1, &MusicStreamSource );
		MusicStreamSource = 0;
		return;
	}

	// Heard as it is: no position, no distance, unity gain.
	alSourcei( MusicStreamSource, AL_SOURCE_RELATIVE, AL_TRUE );
	ALfloat Zero[3] = { 0.f, 0.f, 0.f };
	alSourcefv( MusicStreamSource, AL_POSITION, Zero );
	alSourcefv( MusicStreamSource, AL_VELOCITY, Zero );
	alSourcef( MusicStreamSource, AL_ROLLOFF_FACTOR, 0.f );
	alSourcef( MusicStreamSource, AL_GAIN, 1.f );
	alSourcef( MusicStreamSource, AL_PITCH, 1.f );
	alSourcei( MusicStreamSource, AL_LOOPING, AL_FALSE );

	MusicStream			= Source;
	MusicStreamRate		= Source->StreamRate();
	MusicStreamPlayed	= 0;

	// The first buffers, and play.
	for( INT i=0; i<MUSICSTREAM_BUFFERS; i++ )
	{
		MusicStream->StreamRender( MusicStreamData, MUSICSTREAM_FRAMES );
		alBufferData( MusicStreamBuffers[i], AL_FORMAT_STEREO16, MusicStreamData, sizeof(MusicStreamData), MusicStreamRate );
	}
	alSourceQueueBuffers( MusicStreamSource, MUSICSTREAM_BUFFERS, MusicStreamBuffers );
	alSourcePlay( MusicStreamSource );
	alError(TEXT("SetMusicStream"));
	debugf( NAME_Init, TEXT("ALAudio: music stream at %i Hz"), MusicStreamRate );
	unguard;
}

void UALAudioSubsystem::UpdateMusicStream()
{
	guard(UALAudioSubsystem::UpdateMusicStream);
	if( !MusicStream || !MusicStreamSource )
		return;

	// Refill what has been played.
	INT Processed = 0;
	alGetSourcei( MusicStreamSource, AL_BUFFERS_PROCESSED, &Processed );
	while( Processed-- > 0 )
	{
		ALuint Buffer = 0;
		alSourceUnqueueBuffers( MusicStreamSource, 1, &Buffer );
		MusicStreamPlayed += MUSICSTREAM_FRAMES;
		MusicStream->StreamRender( MusicStreamData, MUSICSTREAM_FRAMES );
		alBufferData( Buffer, AL_FORMAT_STEREO16, MusicStreamData, sizeof(MusicStreamData), MusicStreamRate );
		alSourceQueueBuffers( MusicStreamSource, 1, &Buffer );
	}

	// Ran dry (no update for longer than the queue lasts): play on.
	ALint State = 0;
	alGetSourcei( MusicStreamSource, AL_SOURCE_STATE, &State );
	if( State != AL_PLAYING )
		alSourcePlay( MusicStreamSource );

	ALint Offset = 0;
	alGetSourcei( MusicStreamSource, AL_SAMPLE_OFFSET, &Offset );
	MusicStream->StreamHeard( MusicStreamPlayed + Max(Offset,0) );
	alError(TEXT("UpdateMusicStream"),false);
	unguard;
}

void UALAudioSubsystem::StopMusicStream()
{
	guard(UALAudioSubsystem::StopMusicStream);
	if( MusicStreamSource )
	{
		alSourceStop( MusicStreamSource );
		alSourcei( MusicStreamSource, AL_BUFFER, 0 );
		alDeleteSources( 1, &MusicStreamSource );
		alDeleteBuffers( MUSICSTREAM_BUFFERS, MusicStreamBuffers );
		alError(TEXT("StopMusicStream"),false);
	}
	MusicStream			= NULL;
	MusicStreamSource	= 0;
	appMemzero( MusicStreamBuffers, sizeof(MusicStreamBuffers) );
	MusicStreamPlayed	= 0;
	unguard;
}

#include "ALAudioContext.h"

#endif // !U2_STOCK_ABI

#endif // U2_RETAIL

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
