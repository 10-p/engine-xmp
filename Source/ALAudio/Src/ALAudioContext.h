/*=============================================================================
	ALAudioContext.h: the audio context with OpenAL Soft's HRTF, for both games' subsystems.
	Included by the game's subsystem file (ALAudioRetail.cpp, ALAudioSubsystem.cpp), where its
	OpenAL entry points are.
=============================================================================*/

/*------------------------------------------------------------------------------------
	The context with OpenAL Soft's HRTF (Init's ALAUDIO_CREATE_CONTEXT).

	[ALAudio.ALAudioSubsystem] UseHRTF, off by default (the frontend's "Headphone audio"
	switch: a browser cannot tell headphones from speakers, and HRTF over speakers sounds
	wrong), is asked of the library on or off wherever it has ALC_SOFT_HRTF, with the
	stereo HRTF output mode when on (a surround device renders none). What the library
	did is logged. The numbers are openal-soft's alext.h: ALC_HRTF_SOFT 0x1992,
	ALC_OUTPUT_MODE_SOFT 0x19AC, ALC_STEREO_HRTF_SOFT 0x19B2 (the vendored headers are
	OpenAL 1.0's).
------------------------------------------------------------------------------------*/

ALCcontext* UALAudioSubsystem::CreateContext( ALCdevice* Device, INT* Caps )
{
	guard(UALAudioSubsystem::CreateContext);
	UBOOL UseHRTF = 0;
	GConfig->GetBool( TEXT("ALAudio.ALAudioSubsystem"), TEXT("UseHRTF"), UseHRTF );
	typedef ALboolean (*FIsExtensionPresent)( ALCdevice* Device, const char* Name );
#if defined(__EMSCRIPTEN__)
	FIsExtensionPresent IsExtensionPresent = (FIsExtensionPresent)ALAudioWebProcAddress( "alcIsExtensionPresent" );
#else
	FIsExtensionPresent IsExtensionPresent = (FIsExtensionPresent)appGetDllExport( DLLHandle, TEXT("alcIsExtensionPresent") );
#endif
	const UBOOL HasHRTF = IsExtensionPresent && IsExtensionPresent( Device, "ALC_SOFT_HRTF" );
	INT Attributes[16];
	INT n = 0;
	for( INT i=0; Caps[i] && n<10; i+=2 )
	{
		Attributes[n++] = Caps[i];
		Attributes[n++] = Caps[i+1];
	}
	if( HasHRTF )
	{
		Attributes[n++] = 0x1992;
		Attributes[n++] = UseHRTF ? 1 : 0;
		if( UseHRTF && IsExtensionPresent( Device, "ALC_SOFT_output_mode" ) )
		{
			Attributes[n++] = 0x19AC;
			Attributes[n++] = 0x19B2;
		}
	}
	Attributes[n] = 0;
	debugf( TEXT("ALAudio: HRTF %s"), !HasHRTF ? TEXT("not supported by this OpenAL")
		: UseHRTF ? TEXT("requested (UseHRTF=True)") : TEXT("off (UseHRTF=False)") );
	ALCcontext* Context = alcCreateContext( Device, Attributes );
	if( Context && HasHRTF )
	{
		ALint Active = 0;
		alcGetIntegerv( Device, 0x1992, 1, &Active );
		debugf( TEXT("ALAudio: HRTF is %s"), Active ? TEXT("ACTIVE") : TEXT("inactive") );
	}
	return Context;
	unguard;
}
