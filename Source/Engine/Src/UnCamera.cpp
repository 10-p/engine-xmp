/*=============================================================================
	UnViewport.cpp: Generic Unreal viewport code
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"
#if !U2_RETAIL
// A fixed-tick test run (-TESTRUN, UnLaunchTest.h) moves the viewports' clock by its tick, as benchmarking does: what
// is drawn by that clock (corona and light fades, which draw random numbers) is the same in every run.
static UBOOL FixedTestTime()
{
	static const UBOOL Fixed = ParseParam( appCmdLine(), TEXT("TESTRUN") );
	return Fixed;
}
#endif

/*-----------------------------------------------------------------------------
	URenderDevice.
-----------------------------------------------------------------------------*/

#define LINE_NEAR_CLIP_Z 1.f

//
// Init URenderDevice class.
//
void URenderDevice::StaticConstructor()
{
	guard(URenderDevice::StaticConstructor);

#if U2_RETAIL
	// (Stock 0x103718c0: these eight.)
	new(GetClass(),TEXT("HighDetailActors"),		RF_Public)UBoolProperty(CPP_PROPERTY(HighDetailActors		), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("Description"),				RF_Public)UStrProperty (CPP_PROPERTY(Description			), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("DescFlags"),				RF_Public)UIntProperty (CPP_PROPERTY(DescFlags				), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("DetailTextures"),			RF_Public)UBoolProperty(CPP_PROPERTY(DetailTextures			), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("UseCompressedLightmaps"),	RF_Public)UBoolProperty(CPP_PROPERTY(UseCompressedLightmaps ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("UseStencil"),				RF_Public)UBoolProperty(CPP_PROPERTY(UseStencil				), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("Use16bit"),				RF_Public)UBoolProperty(CPP_PROPERTY(Use16bit				), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("Use16bitTextures"),		RF_Public)UBoolProperty(CPP_PROPERTY(Use16bitTextures		), TEXT("Client"), CPF_Config );
#else
	new(GetClass(),TEXT("HighDetailActors"),		RF_Public)UBoolProperty(CPP_PROPERTY(HighDetailActors		), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("SuperHighDetailActors"),RF_Public)UBoolProperty(CPP_PROPERTY(SuperHighDetailActors), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("DetailTextures"),			RF_Public)UBoolProperty(CPP_PROPERTY(DetailTextures			), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("UseCompressedLightmaps"),	RF_Public)UBoolProperty(CPP_PROPERTY(UseCompressedLightmaps ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("UseStencil"),        RF_Public)UBoolProperty(CPP_PROPERTY(UseStencil        ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("Use16bit"),          RF_Public)UBoolProperty(CPP_PROPERTY(Use16bit          ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("Use16bitTextures"),  RF_Public)UBoolProperty(CPP_PROPERTY(Use16bitTextures  ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("LowQualityTerrain"),		RF_Public)UBoolProperty(CPP_PROPERTY(LowQualityTerrain		), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("SkyboxHack"),				RF_Public)UBoolProperty(CPP_PROPERTY(SkyboxHack				), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("TerrainLOD"),				RF_Public)UIntProperty (CPP_PROPERTY(TerrainLOD				), TEXT("Client"), CPF_Config );
#endif
	DecompFormat = TEXF_P8;

	unguard;
}

/*-----------------------------------------------------------------------------
	UViewport object implementation.
-----------------------------------------------------------------------------*/

void UViewport::Serialize( FArchive& Ar )
{
	guard(UViewport::Serialize);
	Super::Serialize( Ar );
	Ar << Console << MiscRes << Canvas << RenDev << Input;
	unguard;
}
void* UViewport::GetServer()
{
	guard(UViewport::GetServer);
	return NULL;
	unguard;
}
IMPLEMENT_CLASS(UViewport);

/*-----------------------------------------------------------------------------
	Dragging.
-----------------------------------------------------------------------------*/

//
// Set mouse dragging.
// The mouse is dragging when and only when one or more button is held down.
//
UBOOL UViewport::SetDrag( UBOOL NewDrag )
{
	guard(UViewport::SetDrag);
	UBOOL Result = Dragging;
	Dragging = NewDrag;
	if( GIsRunning )
	{
		if( Dragging && !Result )
		{
			// First hit.
			GetOuterUClient()->Engine->MouseDelta( this, MOUSE_FirstHit, 0, 0 );
		}
		else if( Result && !Dragging )
		{
			// Last release.
			GetOuterUClient()->Engine->MouseDelta( this, MOUSE_LastRelease, 0, 0 );
		}
	}
	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	Custom viewport creation and destruction.
-----------------------------------------------------------------------------*/

//
// UViewport constructor.  Creates the viewport object but doesn't open its window.
//
#if U2_RETAIL
// (Stock 0x10372530.)
UViewport::UViewport()
{
	guard(UViewport::UViewport);

	// Update viewport array.
	GetOuterUClient()->Viewports.AddItem( this );

	// Create canvas.
	UClass* CanvasClass = StaticLoadClass( UCanvas::StaticClass(), NULL, TEXT("ini:Engine.Engine.Canvas"), NULL, LOAD_NoFail, NULL );
	Canvas = CastChecked<UCanvas>(StaticConstructObject( CanvasClass ));
	Canvas->Init( this );

	// Create input system.
	UClass* InputClass = StaticLoadClass( UInput::StaticClass(), NULL, TEXT("ini:Engine.Engine.Input"), NULL, LOAD_NoFail, NULL );
	Input = (UInput*)StaticConstructObject( InputClass );

	// Set initial time.
	LastUpdateTime			= appSeconds();

	TerrainPointAtLocation	= FVector(0,0,0);
	MouseScreenPos			= FVector(0,0,0);
	MouseClientPos			= FVector(0,0,0);
	ScaleX	= ScaleY		= 1.f;
	UseSoftwareRasterizer	= 0;
	bLockOnSelectedActors	= 0;
	bShowLargeVertices		= 0;
	LockedActor				= NULL;
	RetailUnknown80			= 0;
	RetailUnknown7c			= 0;
	bRenderCinematics		= 0;
	ColorBytes				= 4; //!!HARDCODED - Engine only supports 32 bit at the moment - vogel
	CinematicsRatio			= 1.66f;

	unguard;
}
#else
UViewport::UViewport() : RenderTarget(this)
{
	guard(UViewport::UViewport);

	// Update viewport array.
	GetOuterUClient()->Viewports.AddItem( this );

	// Create canvas.
	UClass* CanvasClass = StaticLoadClass( UCanvas::StaticClass(), NULL, TEXT("ini:Engine.Engine.Canvas"), NULL, LOAD_NoFail, NULL );
	Canvas = CastChecked<UCanvas>(StaticConstructObject( CanvasClass ));
	Canvas->Init( this );

	// Create input system.
	UClass* InputClass = StaticLoadClass( UInput::StaticClass(), NULL, TEXT("ini:Engine.Engine.Input"), NULL, LOAD_NoFail, NULL );
	Input = (UInput*)StaticConstructObject( InputClass );

	// Set initial time.
#if U2_RETAIL
	CurrentTime				= GIsBenchmarking ? 0 : appSeconds();
#else
	CurrentTime				= GIsBenchmarking || FixedTestTime() ? 0 : appSeconds();
#endif
	LastUpdateTime			= CurrentTime;

	UseSoftwareRasterizer	= 0;

	TerrainPointAtLocation	= FVector(0,0,0);
	MouseScreenPos			= FVector(0,0,0);
	MouseClientPos			= FVector(0,0,0);
	bLockOnSelectedActors	= 0;
	bShowLargeVertices		= 0;
	LockedActor				= NULL;
	ColorBytes				= 4; //!!HARDCODED - Engine only supports 32 bit at the moment - vogel

	ScaleX	= ScaleY		= 1.f;

	bRenderCinematics		= 0;
	CinematicsRatio			= 1.66f;

	DirtyViewport			= 0;

	unguard;
}
#endif

//
// Close a viewport.
//warning: Lots of interrelated stuff is happening here between the viewport code,
// object code, platform-specific viewport manager code, and Windows.
//
void UViewport::Destroy()
{
	guard(UViewport::Destroy);

	// Temporary for editor!!
	if( GetOuterUClient()->Engine->Audio && GetOuterUClient()->Engine->Audio->GetViewport()==this )
		GetOuterUClient()->Engine->Audio->SetViewport( NULL );

	// Close the viewport window.
	guard(CloseWindow);
	CloseWindow();
	unguard;

	// Delete the input subsystem.
	guard(ExitInput);
#if U2_RETAIL
	if( Input )
#endif
		delete Input;
	unguard;

	// Delete the console.
	guard(DeleteConsole);
	if( Console )
		delete Console;
	unguard;

	// Delete the canvas.
	guard(DeleteCanvas);
#if U2_RETAIL
	if( Canvas )
#endif
		delete Canvas;
	unguard;

	// Shut down rendering.
	guard(DeleteRenDev);
#if U2_RETAIL	// (Stock 0x10372e90: the device leaves every viewport; only one that is not the engine's is deleted.)
	if( RenDev )
	{
		RenDev->Exit(this);
		if( RenDev != GetOuterUClient()->Engine->GRenDev )
			delete RenDev;
		RenDev = NULL;
	}
#else
	if( RenDev )
	{
		if( RenDev != GetOuterUClient()->Engine->GRenDev )
		{
			RenDev->Exit(this);
			delete RenDev;
		}
		else
		RenDev->Flush(this);
		RenDev = NULL;
	}
#endif
	unguard;

	// Remove from viewport list.
	GetOuterUClient()->Viewports.RemoveItem( this );

	Super::Destroy();
	unguardobj;
}

/*---------------------------------------------------------------------------------------
	Viewport information functions.
---------------------------------------------------------------------------------------*/

//
// Is this camera a wireframe view?
//
UBOOL UViewport::IsWire()
{
	guard(UViewport::IsWire);
	return
		Actor &&
		(	(Actor->GetLevel()->Model->Nodes.Num()==0
			||	Actor->RendMap==REN_OrthXY
			||	Actor->RendMap==REN_OrthXZ
			||	Actor->RendMap==REN_OrthYZ
			||	Actor->RendMap==REN_Wire 
			)
			&&  ( Actor->RendMap!=REN_StaticMeshBrowser
			&&	Actor->RendMap!=REN_Prefab
			&&	Actor->RendMap!=REN_MeshView
			&&	Actor->RendMap!=REN_Animation
#if U2_RETAIL	// (Stock 0x103720f0 tests 32 where XMP has REN_MaterialEditor, 31.)
			&&	Actor->RendMap!=32
#else
			&&	Actor->RendMap!=REN_MaterialEditor
#endif
			&&	Actor->RendMap!=REN_PrefabCompiled
			&&	Actor->RendMap!=REN_MatineePreview
			&&	Actor->RendMap!=REN_TexView )
		);

	unguard;
}

/*-----------------------------------------------------------------------------
	Viewport locking & unlocking.
-----------------------------------------------------------------------------*/

//
// Lock the viewport for rendering.
//
UBOOL UViewport::Lock( BYTE* HitData, INT* HitSize )
{
	guard(UViewport::Lock);
	check(RenDev);

	// Set info.
#if U2_RETAIL	// (Stock 0x103721f0.)
	CurrentTime = appSeconds();
	HitTesting = HitData!=NULL;
	ExtraPolyFlags = (Actor->RendMap==REN_PolyCuts || Actor->RendMap==REN_Zones) ? PF_NoMerge : 0;
#else
	if( GIsBenchmarking || FixedTestTime() )
		CurrentTime += 1.f / 30.f;
	else
		CurrentTime = appSeconds();
	HitTesting = HitData!=NULL;
#endif
	FrameCount++;

	// Lock rendering device.
	RI = RenDev->Lock( this, HitData, HitSize );

	NextStencilMask = 1 << DEPTH_COMPLEXITY_BITS(this);

	return (RI != NULL);

	unguard;
}

//
// Unlock the viewport.
//
void UViewport::Unlock()
{
	guard(UViewport::Unlock);
	check(Actor);
	check(RenDev);
	check(HitSizes.Num()==0);

	// Unlock rendering device.
	RenDev->Unlock( RI );

#if !U2_RETAIL
	PendingFrame = 1;
#endif

	unguard;
}

//
// Present the contents of the framebuffer in the viewport.
//
void UViewport::Present()
{
#if !U2_RETAIL
	check(PendingFrame);
	PendingFrame = 0;
#endif

	RenDev->Present( this );

	// Update time.

	LastUpdateTime = CurrentTime;
	DirtyViewport = 0;
}

/*-----------------------------------------------------------------------------
	Command line.
-----------------------------------------------------------------------------*/

//
// UViewport command line.
//
#if U2_RETAIL
// What PATHS SHOW draws (the stock DLL's byte at 0x10639ee0).
static BYTE GPathsShowFlags = 0;

// Where "TEXTURE IMPORT" puts the texture it made (the UI's textures from files).
ENGINE_API UTexture** GNewTexturePtr = NULL;

//
// TEXTURE IMPORT: make a texture from a file. Returns whether a texture of that name was there before.
// (Stock 0x10372740; the editor's command of the same name in XMP.)
//
INT UViewport::ParseTexture( ULevel* Level, const TCHAR* Str, FName PkgName, FOutputDevice& Ar )
{
	guard(UViewport::ParseTexture);

	TCHAR TempFname[256], TempName[NAME_SIZE];
	Parse( Str, TEXT("Package="), PkgName );
	if( PkgName==NAME_None || !Parse( Str, TEXT("File="), TempFname, ARRAY_COUNT(TempFname) ) )
	{
		Ar.Logf( NAME_ExecWarning, TEXT("Missing file or name") );
		return 0;
	}

	UPackage* Pkg = CreatePackage(NULL,*PkgName);
	Pkg->bDirty = 1;
	if( !Parse( Str, TEXT("Name="), TempName, NAME_SIZE ) )
	{
		// Deduce package name from filename.
		TCHAR* End = TempFname + appStrlen(TempFname);
		while( End>TempFname && End[-1]!=PATH_SEPARATOR[0] && End[-1]!='/' )
			End--;
		appStrncpy( TempName, End, NAME_SIZE );
		if( appStrchr(TempName,'.') )
			*appStrchr(TempName,'.') = 0;
	}

	GWarn->BeginSlowTask( TEXT("Importing texture"), 1 );
	UBOOL DoMips=1;
	ParseUBOOL( Str, TEXT("Mips="), DoMips );
	FName GroupName = NAME_None;
	if( Parse( Str, TEXT("GROUP="), GroupName ) && GroupName!=NAME_None )
		Pkg = CreatePackage(Pkg,*GroupName);

	// If the texture already exists, remember it.
	UTexture* ExistingTexture = Cast<UTexture>(StaticFindObject( UTexture::StaticClass(), Pkg, TempName ));
	UBOOL bTextureExists = (ExistingTexture != NULL);

	UTexture* Texture = ImportObject<UTexture>( Level, Pkg, TempName, RF_Public|RF_Standalone, TempFname );
	if( Texture )
	{
		// If the texture is not powers of two in each direction, abort the import.
		if( (Texture->USize & (Texture->USize-1)) || (Texture->VSize & (Texture->VSize-1)) )
		{
			appMsgf(0,TEXT("\"%s\" cannot be imported because it's dimensions are not powers of two (%dx%d)"),
				Texture->GetPathName(), Texture->USize, Texture->VSize );
			delete Texture;
			GWarn->EndSlowTask();
			return 0;
		}

		DWORD TexFlags=0;
		Parse( Str, TEXT("LODSet="), Texture->LODSet );
		Parse( Str, TEXT("TexFlags="), TexFlags );
		UBOOL bMasked=0, bAlphaTexture=0;
		ParseUBOOL( Str, TEXT("MASKED="), bMasked );		
		ParseUBOOL( Str, TEXT("ALPHATEXTURE="), bAlphaTexture );
		Texture->bMasked = bMasked ? 1 : 0;
		Texture->bAlphaTexture = bAlphaTexture ? 1 : 0;
		ParseObject<UTexture>( Str, TEXT("NEXT="), Texture->AnimNext, ANY_PACKAGE );
		Texture->CreateMips( DoMips, 1 );
		Texture->CreateColorRange();
		UBOOL AlphaTrick=0;
		ParseUBOOL( Str, TEXT("ALPHATRICK="), AlphaTrick );
		if( AlphaTrick )
			for( INT i=0; i<256; i++ )
				Texture->Palette->Colors(i).A = Texture->Palette->Colors(i).B;

		FString UClampMode;
		if( Parse( Str, TEXT("UCLAMPMODE="), UClampMode ) )
		{
			if( UClampMode.Caps() == TEXT("CLAMP") )
				Texture->UClampMode = TC_Clamp;
			else
			if( UClampMode.Caps() == TEXT("WRAP") )
				Texture->UClampMode = TC_Wrap;
		}

		FString VClampMode;
		if( Parse( Str, TEXT("VCLAMPMODE="), VClampMode ) )
		{
			if( VClampMode.Caps() == TEXT("CLAMP") )
				Texture->VClampMode = TC_Clamp;
			else
			if( VClampMode.Caps() == TEXT("WRAP") )
				Texture->VClampMode = TC_Wrap;
		}

		// Give it to whoever asked for it.
		if( GNewTexturePtr )
			*GNewTexturePtr = Texture;

		if( GIsEditor )
			debugf( NAME_Log, TEXT("Imported %s"), Texture->GetFullName() );
	}
	else 
		Ar.Logf( NAME_ExecWarning, TEXT("Import texture %s from %s failed"), TempName, TempFname ); 
	GWarn->EndSlowTask();
	GCache.Flush( 0, ~0, 1 );

	return bTextureExists;
	unguard;
}

//
// UViewport command line: the retail game's. (Stock 0x103730b0.)
//
UBOOL UViewport::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UViewport::Exec);
	check(Actor);
	if( Input && Input->Exec(Cmd,Ar) )
	{
		return 1;
	}
	else if( RenDev && RenDev->Exec(Cmd,Ar) )
	{
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("GETPING")) )
	{
		Ar.Log( TEXT("0") );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("INJECT")) )
	{
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		if( Driver && Driver->ServerConnection )
		{
			Ar.Logf(TEXT("Injecting: %s"),Cmd);
			Driver->ServerConnection->Logf( TEXT("%s"), Cmd );
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("NETSPEED")) )
	{
		INT Rate = appAtoi(Cmd);
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		if( Rate>=2000 && Driver && Driver->ServerConnection )
		{
			GetDefault<UPlayer>()->ConfiguredInternetSpeed = Rate;
			GetDefault<UPlayer>()->SaveConfig();
			if( !Driver->ServerConnection->URL.HasOption(TEXT("LAN")) )
			{
				CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Min( Rate, Driver->MaxClientRate );
				Driver->ServerConnection->Logf( TEXT("NETSPEED %i"), Rate );
			}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("LANSPEED")) )
	{
		// (As in the stock DLL: this too writes ConfiguredInternetSpeed, and before the rate is tested.)
		INT Rate = appAtoi(Cmd);
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		GetDefault<UPlayer>()->ConfiguredInternetSpeed = Rate;
		GetDefault<UPlayer>()->SaveConfig();
		if( Rate>=2000 && Driver && Driver->ServerConnection )
		{
			if( Driver->ServerConnection->URL.HasOption(TEXT("LAN")) )
			{
				CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Min( Rate, Driver->MaxClientRate );
				Driver->ServerConnection->Logf( TEXT("NETSPEED %i"), Rate );
			}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOWALL")) )
	{
		for( INT i=0; i<Actor->GetLevel()->Actors.Num(); i++ )
		{
			if( Actor->GetLevel()->Actors(i) )
			{
				Actor->GetLevel()->Actors(i)->bHidden = 0;
				Actor->GetLevel()->Actors(i)->StaticFilterState = FS_Maybe;
			}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("REPORT")) )
	{
		FStringOutputDevice Str;
		Str.Logf( TEXT("Report: %s\r\n"), Cmd );
		Str.Logf( TEXT("   Version: %s %s\r\n"), appFromAnsi(__DATE__), appFromAnsi(__TIME__) );
		Str.Logf( TEXT("   Player class: %s\r\n"), Actor->GetClass()->GetName() );
		Str.Logf( TEXT("   URL: %s\r\n"), *Actor->GetLevel()->URL.String() );
		Str.Logf( TEXT("   Location: %i %i %i\r\n"), (INT)Actor->Location.X, (INT)Actor->Location.Y, (INT)Actor->Location.Z );
		if( Actor->Level->Game==NULL )
		{
			Str.Logf( TEXT("   Network client\r\n") );
		}
		else
		{
			Str.Logf( TEXT("   Game class: %s\r\n"), Actor->Level->Game->GetClass()->GetName() );
			Str.Logf( TEXT("   Difficulty: %i\r\n"), Actor->Level->Game->Difficulty );
		}
		Ar.Logf( TEXT("%s"), *Str );
		appClipboardCopy( *Str );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOT")) )
	{
		if( SizeX % 4 )
		{
			// (Three beeps and a warning.)
			FStringOutputDevice Str;
			appSound();
			appSound();
			appSound();
			Str.Logf( TEXT("horizontal resolution not a multiple of 4 -- screenshot will likely be corrupted") );
			Ar.Logf( TEXT("%s"), *Str );
		}
		else
		{
			debugf( TEXT("%0.3f screenshot taken at %0.3f,%0.3f,%0.3f in %s"), (DOUBLE)Actor->GetLevel()->TimeSeconds, Actor->Location.X, Actor->Location.Y, Actor->Location.Z, *Actor->GetLevel()->URL.String() );
		}
		FMemMark Mark(GMem);
		FColor* Buf = new(GMem,SizeX*SizeY)FColor;
		RenDev->ReadPixels( this, Buf );
		appCreateBitmap( TEXT("Shot"), SizeX, SizeY, (DWORD*) Buf, GFileManager );
		Mark.Pop();
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOWACTORS")) )
	{
		Actor->ShowFlags |= SHOW_Actors;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("HIDEACTORS")) )
	{
		Actor->ShowFlags &= ~SHOW_Actors;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("RMODE")) )
	{
		INT Mode = appAtoi(Cmd);
		if( Mode>REN_None )
			Actor->RendMap = Mode;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("REND")) )
	{
		if( ParseCommand(&Cmd,TEXT("BLEND")) || ParseCommand(&Cmd,TEXT("NORMALS")))
		{
			bShowNormals = !bShowNormals;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("BONE")) )
		{		
			bShowBones = !bShowBones;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("SKIN")) )
		{		
			bHideSkin = !bHideSkin;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("BOUND")) )
		{
			bShowBounds = !bShowBounds;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("DEFAULT")) || ParseCommand(&Cmd,TEXT("RESET")))
		{
			bShowBounds = false;
			bShowNormals = false;
			bShowBones = false;
			return 1;
		}
		return 0;
	}
	else if( ParseCommand(&Cmd,TEXT("PATHS SHOW")) )
	{
		// Which reach specs are drawn: 1 the active ones, 2 the proscribed, 4 the pruned; 8 clips them.
		UBOOL bActive = ParseCommand(&Cmd,TEXT("ACTIVE"));
		if( bActive )
			GPathsShowFlags ^= 1;
		UBOOL bProscribed = ParseCommand(&Cmd,TEXT("PROSCRIBED"));
		if( bProscribed )
			GPathsShowFlags ^= 2;
		UBOOL bPruned = ParseCommand(&Cmd,TEXT("PRUNED"));
		if( bPruned )
			GPathsShowFlags ^= 4;
		if( ParseCommand(&Cmd,TEXT("CLIP")) )
			GPathsShowFlags ^= 8;
		else if( !bActive && !bProscribed && !bPruned )
		{
			if( GPathsShowFlags==0 )
				GPathsShowFlags = 9;
			else
				GPathsShowFlags = (GPathsShowFlags & 8) >> 3;
		}
		UReachSpec::DrawReachSpecs( Actor->GetLevel(), GPathsShowFlags );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("PATHS REFRESH")) )
	{
		UReachSpec::DrawReachSpecs( Actor->GetLevel(), GPathsShowFlags );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("Texture")) )
	{
		if( ParseCommand(&Cmd,TEXT("Import")) )
		{
			ParseTexture( Actor->GetLevel(), Cmd, NAME_Transient, Ar );
			return 1;
		}
		return 0;
	}
	else if( ParseCommand(&Cmd,TEXT("NEW")) )
	{
		// Generalized object importing.
		DWORD   Flags         = RF_Public|RF_Standalone;
		if( ParseCommand(&Cmd,TEXT("STANDALONE")) )
			Flags = RF_Public|RF_Standalone;
		else if( ParseCommand(&Cmd,TEXT("PUBLIC")) )
			Flags = RF_Public;
		else if( ParseCommand(&Cmd,TEXT("PRIVATE")) )
			Flags = 0;
		FString ClassName     = ParseToken(Cmd,0);
		UClass* Class         = FindObject<UClass>( ANY_PACKAGE, *ClassName );
		if( !Class )
		{
			Ar.Logf( NAME_ExecWarning, TEXT("Unrecognized or missing factor class %s"), *ClassName );
			return 1;
		}
		FString  PackageName  = TEXT("");
		FString  FileName     = TEXT("");
		FString  ObjectName   = TEXT("");
		UClass*  ContextClass = NULL;
		UObject* Context      = NULL;
		Parse( Cmd, TEXT("Package="), PackageName );
		Parse( Cmd, TEXT("File="), FileName );
		ParseObject( Cmd, TEXT("ContextClass="), UClass::StaticClass(), *(UObject**)&ContextClass, NULL );
		ParseObject( Cmd, TEXT("Context="), ContextClass, Context, NULL );
		if
		(	!Parse( Cmd, TEXT("Name="), ObjectName )
		&&	FileName!=TEXT("") )
		{
			// Deduce object name from filename.
			ObjectName = FileName;
			for( ; ; )
			{
				INT i=ObjectName.InStr(PATH_SEPARATOR);
				if( i==-1 )
					i=ObjectName.InStr(TEXT("/"));
				if( i==-1 )
					break;
				ObjectName = ObjectName.Mid( i+1 );
			}
			if( ObjectName.InStr(TEXT("."))>=0 )
				ObjectName = ObjectName.Left( ObjectName.InStr(TEXT(".")) );
		}
		UFactory* Factory = NULL;
		if( Class->IsChildOf(UFactory::StaticClass()) )
			Factory = ConstructObject<UFactory>( Class );
		UObject* Object = UFactory::StaticImportObject
		(
			Actor->GetLevel(),
			Factory ? Factory->SupportedClass : Class,
			CreatePackage(NULL,*PackageName),
			*ObjectName,
			Flags,
			*FileName,
			Context,
			Factory,
			Cmd,
			GWarn
		);
		if( !Object )
			Ar.Logf( NAME_ExecWarning, TEXT("Failed factoring: %s"), Cmd );
		else
			debugf( NAME_Progress, TEXT("Created font: %s"), Object->GetFullName() );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOW")) )
	{
		if( ParseCommand(&Cmd,TEXT("ACTORS")) )
			Actor->ShowFlags ^= SHOW_Actors;
		else if( ParseCommand(&Cmd,TEXT("ACTORINFO")) )
			Actor->ShowFlags ^= SHOW_ActorInfo;
		else if( ParseCommand(&Cmd,TEXT("STATICMESHES")) )
			Actor->ShowFlags ^= SHOW_StaticMeshes;
		else if( ParseCommand(&Cmd,TEXT("TERRAIN")) )
			Actor->ShowFlags ^= SHOW_Terrain;
		else if( ParseCommand(&Cmd,TEXT("FOG")) )
			Actor->ShowFlags ^= SHOW_DistanceFog;
		else if( ParseCommand(&Cmd,TEXT("SKY")) )
			Actor->ShowFlags ^= SHOW_Backdrop;
		else if( ParseCommand(&Cmd,TEXT("CORONAS")) )
			Actor->ShowFlags ^= SHOW_Coronas;
		else if( ParseCommand(&Cmd,TEXT("PARTICLES")) )
			Actor->ShowFlags ^= SHOW_Particles;
		else if( ParseCommand(&Cmd,TEXT("BSP")) )
			Actor->ShowFlags ^= SHOW_BSP;
		else if( ParseCommand(&Cmd,TEXT("RADII")) )
			Actor->ShowFlags ^= SHOW_ActorRadii;
		else if( ParseCommand(&Cmd,TEXT("COLLISION")) )
			Actor->ShowFlags ^= 0x00002000;	// (the retail game's collision flag: XMP's SHOW_KarmaMassProps bit)
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("ZBUFFERSPECIAL")) )
	{
		Actor->ShowFlags ^= 0x40000000;	// (XMP's SHOW_NoFallbackMaterials bit)
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("CINEMATICS")) )		// CINEMATICS [0/1]
	{
		// If 0 or 1 is specified, use that as the resulting bool.  Otherwise just toggle.
		if( ::appStrlen( Cmd ) )
			bRenderCinematics = appAtoi(Cmd);
		else
			bRenderCinematics = !bRenderCinematics;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("CINEMATICSRATIO")) )
	{
		CinematicsRatio = appAtof(Cmd);
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("TOGGLEREFRAST")) )
	{
		UseSoftwareRasterizer = !UseSoftwareRasterizer;
		RenDev->SetRes( this, SizeX, SizeY, IsFullscreen(), 0 );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("EXEC")) )
	{
		TCHAR Filename[64];
		if( ParseToken( Cmd, Filename, ARRAY_COUNT(Filename), 0 ) )
		{
			if( appRefusedPath( Filename ) )
				Ar.Logf( TEXT("EXEC: refused, a file outside the game's folders") );
			else ExecMacro( Filename, Ar );
		}
		return 1;
	}
	else if( Console && Console->HandleExec(Cmd,Ar,Actor->Pawn) )
	{
		return 1;
	}
	else if( UPlayer::Exec(Cmd,Ar) )
	{
		return 1;
	}
	else return 0;
	unguard;
}
#else
UBOOL UViewport::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UViewport::Exec);
	check(Actor);
	if( Input && Input->Exec(Cmd,Ar) )
	{
		return 1;
	}
	else if( RenDev && RenDev->Exec(Cmd,Ar) )
	{
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("ISFULLSCREEN")) )
	{
		Ar.Log( IsFullscreen() ? TEXT("true") : TEXT("false"));
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("GETPING")) )
	{
		Ar.Logf( TEXT("0") );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("INJECT")) )
	{
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		if( Driver && Driver->ServerConnection )
		{
			Ar.Logf(TEXT("Injecting: %s"),Cmd);
			Driver->ServerConnection->Logf( TEXT("%s"), Cmd );
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("NETSPEED")) )
	{
		INT Rate = appAtoi(Cmd);
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		if ( (Rate >= 1800) && (Actor->Level->TimeSeconds > Actor->NextSpeedChange) )
		{
			if ( Actor->Level->NetMode != NM_Standalone )
				Actor->NextSpeedChange = Actor->Level->TimeSeconds + 15;
		GetDefault<UPlayer>()->ConfiguredInternetSpeed = Rate;
		GetDefault<UPlayer>()->SaveConfig();
			if( Driver && Driver->ServerConnection )
		{
			if( !Driver->ServerConnection->URL.HasOption(TEXT("LAN")) )
			{
					CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Clamp( Rate, 1800, Driver->MaxClientRate );
				Driver->ServerConnection->Logf( TEXT("NETSPEED %i"), Rate );
			}
		}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("LANSPEED")) )
	{
		INT Rate = appAtoi(Cmd);
		UNetDriver* Driver = Actor->GetLevel()->NetDriver;
		if ( (Rate >= 1800) && (Actor->Level->TimeSeconds > Actor->NextSpeedChange) )
		{
			if ( Actor->Level->NetMode != NM_Standalone )
				Actor->NextSpeedChange = Actor->Level->TimeSeconds + 15;
		GetDefault<UPlayer>()->ConfiguredInternetSpeed = Rate;
		GetDefault<UPlayer>()->SaveConfig();
			if( Driver && Driver->ServerConnection )
		{
			if( Driver->ServerConnection->URL.HasOption(TEXT("LAN")) )
			{
					CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Clamp( Rate, 1800, Driver->MaxClientRate );
				Driver->ServerConnection->Logf( TEXT("NETSPEED %i"), Rate );
			}
		}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOWALL")) )
	{
		for( INT i=0; i<Actor->GetLevel()->Actors.Num(); i++ )
			if( Actor->GetLevel()->Actors(i) )
#if 1 //NEW (mdf) fix
			{
				Actor->GetLevel()->Actors(i)->bHidden = 0;
				Actor->GetLevel()->Actors(i)->StaticFilterState = FS_Maybe;
			}
#else			
				Actor->GetLevel()->Actors(i)->bHidden = 0;
#endif
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("REPORT")) )
	{
		FStringOutputDevice Str;
		Str.Log ( TEXT("Report:\r\n") );
		Str.Logf( TEXT("   Version: %s %s\r\n"), appFromAnsi(__DATE__), appFromAnsi(__TIME__) );
		Str.Logf( TEXT("   Player class: %s\r\n"), Actor->GetClass()->GetName() );
		Str.Logf( TEXT("   URL: %s\r\n"), *Actor->GetLevel()->URL.String() );
		Str.Logf( TEXT("   Location: %i %i %i\r\n"), (INT)Actor->Location.X, (INT)Actor->Location.Y, (INT)Actor->Location.Z );
		if( Actor->Level->Game==NULL )
		{
			Str.Logf( TEXT("   Network client\r\n") );
		}
		else
		{
			Str.Logf( TEXT("   Game class: %s\r\n"), Actor->Level->Game->GetClass()->GetName() );
			Str.Logf( TEXT("   Difficulty: %i\r\n"), Actor->Level->Game->GameDifficulty );
		}
		appClipboardCopy( *Str );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOT")) )
	{
		FMemMark Mark(GMem);
		FColor* Buf = new(GMem,SizeX*SizeY)FColor;
		RenDev->ReadPixels( this, Buf );
		appCreateBitmap( TEXT("Shot"), SizeX, SizeY, (DWORD*) Buf, GFileManager );
		Mark.Pop();
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOWACTORS")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		Actor->ShowFlags |= SHOW_Actors;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("HIDEACTORS")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		Actor->ShowFlags &= ~SHOW_Actors;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("RMODE")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		INT Mode = appAtoi(Cmd);
		if( Mode>REN_None )
			Actor->RendMap = Mode;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("REND")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		if( ParseCommand(&Cmd,TEXT("BLEND")) || ParseCommand(&Cmd,TEXT("NORMALS")))
		{
			bShowNormals = !bShowNormals;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("BONE")) )
		{		
			bShowBones = !bShowBones;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("SKIN")) )
		{		
			bHideSkin = !bHideSkin;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("BOUND")) )
		{
			bShowBounds = !bShowBounds;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("COLLISION")) )
		{
			bShowCollision = !bShowCollision;
			return 1;
		}
		if( ParseCommand(&Cmd,TEXT("DEFAULT")) || ParseCommand(&Cmd,TEXT("RESET")))
		{
			bShowBounds = false;
			bShowNormals = false;
			bShowBones = false;
			bShowCollision = false;
			return 1;
		}
				
		return 0;
	}
	else if( ParseCommand(&Cmd,TEXT("SHOW")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		if( ParseCommand(&Cmd,TEXT("ACTORS")) )
			Actor->ShowFlags ^= SHOW_Actors;
		else if( ParseCommand(&Cmd,TEXT("ACTORINFO")) )
			Actor->ShowFlags ^= SHOW_ActorInfo;
		else if( ParseCommand(&Cmd,TEXT("STATICMESHES")) )
			Actor->ShowFlags ^= SHOW_StaticMeshes;
		else if( ParseCommand(&Cmd,TEXT("TERRAIN")) )
			Actor->ShowFlags ^= SHOW_Terrain;
		else if( ParseCommand(&Cmd,TEXT("FOG")) )
			Actor->ShowFlags ^= SHOW_DistanceFog;
		else if( ParseCommand(&Cmd,TEXT("SKY")) )
			Actor->ShowFlags ^= SHOW_Backdrop;
		else if( ParseCommand(&Cmd,TEXT("CORONAS")) )
			Actor->ShowFlags ^= SHOW_Coronas;
		else if( ParseCommand(&Cmd,TEXT("PARTICLES")) )
			Actor->ShowFlags ^= SHOW_Particles;
		else if( ParseCommand(&Cmd,TEXT("BSP")) )
			Actor->ShowFlags ^= SHOW_BSP;
		else if( ParseCommand(&Cmd,TEXT("RADII")) )
			Actor->ShowFlags ^= SHOW_ActorRadii;
		else if( ParseCommand(&Cmd,TEXT("FLUID")) )
			Actor->ShowFlags ^= SHOW_FluidSurfaces;
		else if( ParseCommand(&Cmd,TEXT("PROJECTORS")) )
			Actor->ShowFlags ^= SHOW_Projectors;
		else if( ParseCommand(&Cmd,TEXT("FALLBACKMATERIALS")) )
			Actor->ShowFlags ^= SHOW_NoFallbackMaterials;
		else if( ParseCommand(&Cmd,TEXT("COLLISION")) )
			Actor->ShowFlags ^= SHOW_Collision;
		else if( ParseCommand(&Cmd,TEXT("VOLUMES")) )
			Actor->ShowFlags ^= SHOW_Volumes;

		if(!GIsEditor)
		{
			// Invalidate all actors' static filter state.

			for(INT ActorIndex = 0;ActorIndex < Actor->XLevel->Actors.Num();ActorIndex++)
			{
				AActor*	RenderActor = Actor->XLevel->Actors(ActorIndex);

				if(RenderActor && RenderActor->bStatic)
					RenderActor->StaticFilterState = FS_Maybe;
			}
		}

		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("CINEMATICS")) )		// CINEMATICS [0/1]
	{
		// If 0 or 1 is specified, use that as the resulting bool.  Otherwise just toggle.
		if( ::appStrlen( Cmd ) )
			bRenderCinematics = appAtoi(Cmd);
		else
			bRenderCinematics = !bRenderCinematics;
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("CINEMATICSRATIO")) )
	{
		CinematicsRatio = appAtof(Cmd);
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("FIXEDVISIBILITY")) )
	{
		if( Actor->Level->NetMode != NM_Standalone )
			return 0;

		Actor->UseFixedVisibility = !Actor->UseFixedVisibility;
		if( Actor->UseFixedVisibility )
		{
			AActor*	CameraActor		= Actor;
			Actor->FixedLocation	= Actor->Location;
			Actor->FixedRotation	= Actor->Rotation;
			Actor->eventPlayerCalcView(CameraActor,Actor->FixedLocation,Actor->FixedRotation);
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("TOGGLEREFRAST")) )
	{
		UseSoftwareRasterizer = !UseSoftwareRasterizer;
		RenDev->SetRes( this, SizeX, SizeY, IsFullscreen(), 0 );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("EXEC")) )
	{
		TCHAR Filename[1024];
		if( ParseToken( Cmd, Filename, ARRAY_COUNT(Filename), 0 ) )
		{
			if( appRefusedPath( Filename ) )
				Ar.Logf( TEXT("EXEC: refused, a file outside the game's folders") );
			else ExecMacro( Filename, Ar );
		}
		return 1;
	}
	else if( Console && Console->ScriptConsoleExec(Cmd,Ar,Actor->Pawn) )
	{
		return 1;
	}
	else if( UPlayer::Exec(Cmd,Ar) )
	{
		return 1;
	}
	else return 0;
	unguard;
}
#endif

//
// Execute a macro on this viewport.
//
void UViewport::ExecMacro( const TCHAR* Filename, FOutputDevice& Ar )
{
	guard(UViewport::ExecMacro);

	// Create text buffer and prevent garbage collection.
	UTextBuffer* Text = ImportObject<UTextBuffer>( Actor->GetLevel(), GetTransientPackage(), NAME_None, 0, Filename );
	if( Text )
	{
		Text->AddToRoot();
		debugf( TEXT("Execing %s"), Filename );
		TCHAR Temp[256];
		const TCHAR* Data = *Text->Text;
		while( ParseLine( &Data, Temp, ARRAY_COUNT(Temp) ) )
			Exec( Temp, Ar );
		Text->RemoveFromRoot();
		delete Text;
	}
	else Ar.Logf( NAME_ExecWarning, LocalizeError("FileNotFound",TEXT("Core")), Filename );

	unguard;
}

/*-----------------------------------------------------------------------------
	UViewport FArchive interface.
-----------------------------------------------------------------------------*/

//
// Output a message on the viewport's console.
//

void UViewport::Serialize( const TCHAR* Data, EName MsgType )
{
	guard(UViewport::Serialize);

	// Pass to console.
	if( Console )
		Console->Serialize( Data, MsgType );

	unguard;
}

/*-----------------------------------------------------------------------------
	Input.
-----------------------------------------------------------------------------*/

//
// Read input from the viewport.
//
void UViewport::ReadInput( FLOAT DeltaSeconds )
{
	guard(UViewport::ReadInput);
	check(Input);

	// Update input.
	if( DeltaSeconds!=-1.f )
		UpdateInput( 0, DeltaSeconds );

	// Get input from input system.
	Input->ReadInput( DeltaSeconds, *GLog );

	unguard;
}

/*-----------------------------------------------------------------------------
	Viewport hit testing.
-----------------------------------------------------------------------------*/

//
// Viewport hit-test pushing.
//
void UViewport::PushHit( const HHitProxy& Hit, INT Size )
{
	guard(UViewport::PushHit);

	Hit.Size = Size;
	HitSizes.AddItem(Size);
	RI->PushHit( (BYTE*)&Hit, Size );

	unguard;
}

//
// Pop the most recently pushed hit.
//
void UViewport::PopHit( UBOOL bForce )
{
	guard(UViewport::PopHit);
	checkSlow(RenDev);
	checkSlow(HitTesting);
	check(HitSizes.Num());

	RI->PopHit( HitSizes.Pop(), bForce );

	unguard;
}

//
// Execute all hits in the hit buffer.
//
void UViewport::ExecuteHits( const FHitCause& Cause, BYTE* HitData, INT HitSize, TCHAR* HitOverrideClass, FColor* HitColor, AActor** HitActor )
{
	guard(UViewport::ExecuteHits);

	// String together the hit stack.
	HHitProxy* TopHit=NULL, *BestHit=NULL;
	while( HitSize>0 )
	{
		HHitProxy* ThisHit = (HHitProxy*)HitData;
		HitData           += ThisHit->Size;
		HitSize           -= ThisHit->Size;
		ThisHit->Parent    = TopHit;
		TopHit			   = ThisHit;
		
		if( !HitOverrideClass || ThisHit->IsA(HitOverrideClass) )
			BestHit = ThisHit;
	}
	//!! FIXME for Direct3D editor.
	if( HitSize != 0 )
		return;

	// Call the innermost hit.
	if( BestHit )
	{
		if( HitColor )
			*HitColor = BestHit->HitColor;
		else
			if( HitActor )
				*HitActor = BestHit->GetActor();
			else
				BestHit->Click( Cause );
	}

	unguard;
}

#if !U2_RETAIL	// (The retail viewport has no render target object.)
//
//	FViewportRenderTarget::GetWidth
//

INT FViewportRenderTarget::GetWidth()
{
	return Viewport->SizeX;
}

//
//	FViewportRenderTarget::GetHeight
//

INT FViewportRenderTarget::GetHeight()
{
	return Viewport->SizeY;
}

//
//	FViewportRenderTarget::GetFormat
//

ETextureFormat FViewportRenderTarget::GetFormat()
{
	if(Viewport->ColorBytes == 2)
		return TEXF_RGB16;
	else
		return TEXF_RGBA8;
}

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

