/*=============================================================================
	UnGame.cpp: Unreal game engine.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"
#include "UnLinker.h"
#include "FTimerManager.h"

#include "SafeBuild.h"	// IP_Checking support. (requires wsock32.lib)

/*-----------------------------------------------------------------------------
	Object class implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UGameEngine);

/*-----------------------------------------------------------------------------
	cleanup!!
-----------------------------------------------------------------------------*/

//
// Draws a frame while something that takes long happens, with the view dimmed. (Stock 0x1038d3c0.)
//
void UGameEngine::PaintProgress()
{
	guard(PaintProgress);
#if !U2_RETAIL
    if( !Client || Client->Viewports.Num()==0 )
        return;
#endif

	UViewport* Viewport=Client->Viewports(0);

#if U2_RETAIL
	FVector SavedFlashFog   = Viewport->Actor->FlashFog;
	Viewport->Actor->FlashFog = FVector(0.f,0.1f,0.25f);
	FVector SavedFlashScale = Viewport->Actor->FlashScale;
	Viewport->Actor->FlashScale = FVector(0.2f,0.2f,0.2f);

	Draw( Viewport, 1, NULL, NULL );
	if( FramePresentPending )
	{
#else
    if( !Viewport || !Viewport->Canvas || !Viewport->RI )
        return;

    Viewport->Canvas->Update();
	Viewport->RI->Clear(0,FColor(0,0,0),1,1.0f);

	Draw(Viewport);

    //if ( Viewport->Canvas->pCanvasUtil )
    //    Viewport->Canvas->pCanvasUtil->Flush();

	if( Viewport->PendingFrame )
#endif
		Viewport->Present();
#if U2_RETAIL
		FramePresentPending = 0;
	}

	Viewport->Actor->FlashFog   = SavedFlashFog;
	Viewport->Actor->FlashScale = SavedFlashScale;

	unguard;
}

//
// Draws the console alone, with the share of the level's actors that are loaded: the loading bar. Called for every
// actor a level loads (retail only; stock 0x1038d1d0).
//
void UGameEngine::UpdateProgress()
{
	guard(UGameEngine::UpdateProgress);

	if( Client && Client->Viewports.Num()>0 )
	{
		UViewport* Viewport = Client->Viewports(0);

		// Between levels the viewport has no player: the loading controller stands in.
		if( !Viewport->Actor )
		{
			Viewport->Actor = LevelLoadingController;
			LevelLoadingController->Player = Viewport;
		}

		if( FramePresentPending )
		{
			Viewport->Present();
			FramePresentPending = 0;
		}

		if( Viewport->Lock(NULL,NULL) )
		{
			FSimpleSceneNode SceneNode(Viewport);

			Viewport->RI->Clear(0,FColor(0,0,0),1,1.0f,1,~DEPTH_COMPLEXITY_MASK(Viewport));
			Viewport->Precaching = 0;
			Viewport->RI->PushState();

			if( Viewport->Console )
			{
				LevelLoadingActorCount++;
				Viewport->Console->LevelLoadingPct = LevelLoadingTotalActorCount>0
					? Clamp( (FLOAT)LevelLoadingActorCount / (FLOAT)LevelLoadingTotalActorCount, 0.f, 1.f )
					: 0.f;
				Viewport->Console->PreRender( &SceneNode );
				Viewport->Console->PostRender( &SceneNode );
			}

			Viewport->RI->PopState();
			Viewport->Unlock();
			FramePresentPending = 1;
		}

		if( FramePresentPending )
		{
			Viewport->Present();
			FramePresentPending = 0;
		}
	}
#endif

	unguard;
}

INT UGameEngine::ChallengeResponse( INT Challenge )
{
	guard(UGameEngine::ChallengeResponse);
	return (Challenge*237) ^ (0x93fe92Ce) ^ (Challenge>>16) ^ (Challenge<<16);
	unguard;
}

void UGameEngine::UpdateConnectingMessage()
{
	guard(UGameEngine::UpdateConnectingMessage);
	if( GPendingLevel && Client && Client->Viewports.Num() )
	{
		if( Client->Viewports(0)->Actor->ProgressTimeOut<Client->Viewports(0)->Actor->Level->TimeSeconds )
		{
			TCHAR Msg1[256], Msg2[256];
			if( GPendingLevel->DemoRecDriver )
			{
				appSprintf( Msg1, TEXT("") );
				appStrncpy( Msg2, *GPendingLevel->URL.Map, ARRAY_COUNT(Msg2) );
			}
			else
			{
				appSprintf( Msg1, LocalizeProgress(TEXT("ConnectingText"),TEXT("Engine")) );
				appStrncpy( Msg2, *FString::Printf( LocalizeProgress(TEXT("ConnectingURL"),TEXT("Engine")), *GPendingLevel->URL.Host, *GPendingLevel->URL.Map ), ARRAY_COUNT(Msg2) );
			}
			SetProgress( Msg1, Msg2, 60.f );
		}
	}
	unguard;
}
void UGameEngine::BuildServerMasterMap( UNetDriver* NetDriver, ULevel* InLevel )
{
	guard(UGameEngine::BuildServerMasterMap);
	check(NetDriver);
	check(InLevel);
	BeginLoad();
	{
		// Init LinkerMap.
		check(InLevel->GetLinker());
		NetDriver->MasterMap->AddLinker( InLevel->GetLinker() );

		// Load server-required packages.
		for( INT i=0; i<ServerPackages.Num(); i++ )
		{
			debugf( TEXT("Server Package: %s"), *ServerPackages(i) );
			ULinkerLoad* Linker = GetPackageLinker( NULL, *ServerPackages(i), LOAD_NoFail, NULL, NULL );
			if( NetDriver->MasterMap->AddLinker( Linker )==INDEX_NONE )
				debugf( TEXT("   (server-side only)") );
		}

		// Add GameInfo's package to map.
		check(InLevel->GetLevelInfo());
		check(InLevel->GetLevelInfo()->Game);
		check(InLevel->GetLevelInfo()->Game->GetClass()->GetLinker());
		NetDriver->MasterMap->AddLinker( InLevel->GetLevelInfo()->Game->GetClass()->GetLinker() );

		// Precompute linker info.
		NetDriver->MasterMap->Compute();
	}
	EndLoad();
	unguard;
}

/*-----------------------------------------------------------------------------
	Game init and exit.
-----------------------------------------------------------------------------*/

//
// Construct the game engine.
//
UGameEngine::UGameEngine()
: LastURL(TEXT(""))
{}

#if IP_CHECKING

static UBOOL s_bAuthorized=false;
static INT ValidIP [][4] = {
#if LEGEND_BUILD
	{ 66,95,39,-1 },	/* Legend subnet mask */
#endif
#if INFOGRAMES_BUILD
	{ 10,121,3,-1 },	/* Infogrames subnet mask */
#endif
#if TIM_HESS
	{ 10,121,3,38 },	/* Tim Hess */
#endif
#if ARON_DRAYER
	{ 10,121,3,x },		/* Aron Drayer */
#endif
#if MATT_POWERS
	{ 10,121,3,20 },	/* Matt Powers */
#endif
#if EPIC_BUILD
	{ 65,168,118,-1 },	/* Epic subnet mask */
#endif
#if NVIDIA_BUILD		/* nVidia developers */
	{ 172,16,194,16 },
	{ 172,16,193,173 },
	{ 172,16,194,52 },
#endif
#if ATARI_QA			/* Atari QA subnet masks */
	{ 10,21,50,-1 },
	{ 10,71,55,-1 },
#endif
};

static UBOOL GetHostIP( in_addr& HostAddr )
{
	guard(GetHostIP);
	UBOOL bSuccess=0;
	WSAData wsaData;
	char HostName[256];
	hostent* HostEnt;
	if(WSAStartup(MAKEWORD(1,1),&wsaData) != SOCKET_ERROR)
	{
		if(gethostname(HostName,sizeof(HostName)) != SOCKET_ERROR)
		{
			HostEnt = gethostbyname(HostName); 
			if(HostEnt && HostEnt->h_addrtype == PF_INET)
			{
				HostAddr = *(in_addr*)(*HostEnt->h_addr_list);
				bSuccess=1;
			}
		}
	}
	WSACleanup();
	return bSuccess;
	unguard;
}
#define IP(sin_addr,n) sin_addr.S_un.S_un_b.s_b##n
static void ValidateIP()
{
//	guard(ValidateIP);

	// s_bAuthorized=true; return; // DO NOT CHECK IN UNLESS COMMENTED OUT!

	struct in_addr Addr;
	if( GetHostIP(Addr) ){
		for(INT i=0;i<ARRAY_COUNT(ValidIP);i++)
			if
			(	(ValidIP[i][0]==-1 || ValidIP[i][0]==IP(Addr,1))
			&&	(ValidIP[i][1]==-1 || ValidIP[i][1]==IP(Addr,2))
			&&	(ValidIP[i][2]==-1 || ValidIP[i][2]==IP(Addr,3))
			&&	(ValidIP[i][3]==-1 || ValidIP[i][3]==IP(Addr,4))
			)	{ s_bAuthorized=true; return; } //valid
	}
	appErrorf(TEXT("D3D Driver: Requires newer version of DirectX."));	// diversionary tactics.  :)
//	unguard;
}
#undef IP
#endif

//
// Initialize the game engine.
//
// (0x10640d90 of the stock DLL; UGameEngine::Init reads it from the ini file and nothing of the code read so far uses it.)
#if U2_RETAIL
static FString GEngineHeader;

// The dynamic music (retail only; Src/Retail/UnMusicScript.cpp).
ENGINE_API void DMSendEvents( ULevel* Level );
ENGINE_API void DMShutdown();
#endif

void UGameEngine::Init()
{
	guard(UGameEngine::Init);

	// (The retail game's Init: stock 0x1038f460.)
#if U2_RETAIL
	check(sizeof(*this)==GetClass()->GetPropertiesSize());

	// Core's table of native function pointers.
	InitGNativeUFunctionPtrs();
#else
	if(sizeof(*this) != GetClass()->GetPropertiesSize())
		appErrorf(TEXT("GameEngine size mismatch: UScript=%i Native=%i"),GetClass()->GetPropertiesSize(),sizeof(*this));
#endif

	// Call base.
	UEngine::Init();

#if U2_RETAIL
	GEngineHeader = GConfig->GetStr( TEXT("Engine.Engine"), TEXT("Header") );
#else
#if IP_CHECKING
	// Validate user's ip address.
	ValidateIP();
#endif
#endif

	// Init variables.
	GLevel = NULL;

	// Delete temporary files in cache.
	appCleanFileCache();

	// If not a dedicated server.
	if( GIsClient )
	{	
		// Init client.
		LoadClass<UClient>( NULL, TEXT("Engine.Client"), NULL, LOAD_NoFail, NULL );
		UClass* ClientClass = StaticLoadClass( UClient::StaticClass(), NULL, TEXT("ini:Engine.Engine.ViewportManager"), NULL, LOAD_NoFail, NULL );
		Client = ConstructObject<UClient>( ClientClass );
#if !U2_RETAIL
		VERIFY_CLASS_OFFSET(U,Client,LastCurrent);
#endif
		Client->Init( this );

		// Init Render Device
		UClass* RenDevClass = StaticLoadClass( URenderDevice::StaticClass(), NULL, TEXT("ini:Engine.Engine.RenderDevice"), NULL, LOAD_NoFail, NULL );
		GRenDev = ConstructObject<URenderDevice>( RenDevClass );
		GRenDev->Init();
	}
    
#ifdef WITH_KARMA
    KInitGameKarma(); // Init Karma physics.
#endif

	// Load the entry level.
	FString Error;
#if !U2_RETAIL
	MD5Package = LoadPackage( NULL, TEXT("Packages.md5"), 0 );

	if (!MD5Package)
        appErrorf(LocalizeError(TEXT("FailedMD5Load"),TEXT("Engine")), TEXT("Packages.md5"));
    else
    {
	    // Build the PackageValidation Array for quick lookup
	    for( FObjectIterator It; It; ++It )
	    {
		    UPackageCheckInfo *Info = Cast<UPackageCheckInfo>(*It);
		    if(Info && Info->IsIn( MD5Package ) )
			    PackageValidation.AddItem(Info);
	    }
    }

	DefaultMD5();

	bCheatProtection = !(ParseParam( appCmdLine(), TEXT("nocheat") ) );	
	if (!bCheatProtection)
		GWarn->Logf(TEXT("Cheat protection disabled"));
#endif
	if( Client )
	{
		if( !LoadMap( FURL(TEXT("Entry")), NULL, NULL, Error ) )
			appErrorf( LocalizeError(TEXT("FailedBrowse"),TEXT("Engine")), TEXT("Entry"), *Error );
		Exchange( GLevel, GEntry );

		// The controller the loading screens are seen through: at the entry level's LevelLoadingView, if it has one.
#if U2_RETAIL
		if( !LevelLoadingController )
		{
			TObjectIterator<ALevelLoadingView> It;
			if( It )
				LevelLoadingController = (APlayerController*)GEntry->SpawnActor( APlayerController::StaticClass(), NAME_None, It->Location, It->Rotation );
			else
				LevelLoadingController = (APlayerController*)GEntry->SpawnActor( APlayerController::StaticClass(), NAME_None, FVector(0,0,0), FRotator(0,0,0) );
		}
#endif
	}

	// Create default URL.
	FURL DefaultURL;
	DefaultURL.LoadURLConfig( TEXT("DefaultPlayer"), TEXT("User") );

	// Enter initial world.
	TCHAR Parm[4096]=TEXT("");
	const TCHAR* Tmp = appCmdLine();
	if
	(	!ParseToken( Tmp, Parm, ARRAY_COUNT(Parm), 0 )
	||	(appStricmp(Parm,TEXT("SERVER"))==0 && !ParseToken( Tmp, Parm, ARRAY_COUNT(Parm), 0 ))
	||	Parm[0]=='-' )
		appStrcpy( Parm, *FURL::DefaultLocalMap );
	FURL URL( &DefaultURL, Parm, TRAVEL_Partial );
	if( !URL.Valid )
		appErrorf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), Parm );
	UBOOL Success = Browse( URL, NULL, Error );

	// If waiting for a network connection, go into the starting level.
	if( !Success && Error==TEXT("") && appStricmp( Parm, *FURL::DefaultLocalMap )!=0 )
		Success = Browse( FURL(&DefaultURL,*FURL::DefaultLocalMap,TRAVEL_Partial), NULL, Error );

	// Handle failure.
	if( !Success )
		appErrorf( LocalizeError(TEXT("FailedBrowse"),TEXT("Engine")), Parm, *Error );

	// Open initial Viewport.
	if( Client )
	{
		// Init input.!!Temporary
		UInput::StaticInitInput();

		// Create viewport.
		UViewport* Viewport = Client->NewViewport( NAME_None );

		// Create console.
		UClass* ConsoleClass = StaticLoadClass( UConsole::StaticClass(), NULL, TEXT("ini:Engine.Engine.Console"), NULL, LOAD_NoFail, NULL );
		Viewport->Console = ConstructObject<UConsole>( ConsoleClass );
#if !U2_RETAIL
		InitAudio();
		if( Audio )
			Audio->SetViewport( Viewport );
#endif

		// Spawn play actor.
		FString Error;
		if( !GLevel->SpawnPlayActor( Viewport, ROLE_SimulatedProxy, URL, Error ) )
			appErrorf( TEXT("%s"), *Error );
#if !U2_RETAIL
		if( Audio )
			Audio->SetViewport( Viewport );
#endif

		Viewport->Console->_Init( Viewport );
#if U2_RETAIL
		GLevel->GetLevelInfo()->Game->eventNotifyHack();
#endif

		Viewport->Input->Init( Viewport );
		Viewport->OpenWindow( 0, 0, (INT) INDEX_NONE, (INT) INDEX_NONE, (INT) INDEX_NONE, (INT) INDEX_NONE );
#if U2_RETAIL
		GLevel->DetailChange( Viewport->RenDev->HighDetailActors );

		// Initialize Audio.
		InitAudio();
		if( Audio )
			Audio->SetViewport( Viewport );
#else
		GLevel->DetailChange(
			Viewport->RenDev->SuperHighDetailActors ? DM_SuperHigh :
			Viewport->RenDev->HighDetailActors ? DM_High :
			DM_Low
			);
#endif
	}
	debugf( NAME_Init, TEXT("Game engine initialized") );

	unguard;
}

#if U2_RETAIL
//
// The settings of the class that have no script declaration of their own kind: the lists of server actors and
// server packages, in the [Engine.GameEngine] section. (Stock 0x1038ccf0.)
//
void UGameEngine::StaticConstructor()
{
	guard(UGameEngine::StaticConstructor);

	UArrayProperty* A = new(GetClass(),TEXT("ServerActors"),RF_Public)UArrayProperty( CPP_PROPERTY(ServerActors), TEXT("Settings"), CPF_Config );
	A->Inner = new(A,TEXT("StrProperty0"),RF_Public)UStrProperty;

	UArrayProperty* B = new(GetClass(),TEXT("ServerPackages"),RF_Public)UArrayProperty( CPP_PROPERTY(ServerPackages), TEXT("Settings"), CPF_Config );
	B->Inner = new(B,TEXT("StrProperty0"),RF_Public)UStrProperty;

	unguard;
}

//
// Before the engine is destroyed: the audio subsystem (UEngine::Exit), the level's net driver and the
// render device are deleted here. (Stock 0x1038cec0.)
//
void UGameEngine::Exit()
{
	guard(UGameEngine::Exit);

	Super::Exit();

	if( GLevel->NetDriver )
	{
		delete GLevel->NetDriver;
		GLevel->NetDriver = NULL;
	}

	if( GRenDev )
	{
		delete GRenDev;
		GRenDev = NULL;
	}

	unguard;
}
#endif

//
// Game exit.
//
void UGameEngine::Destroy()
{
	guard(UGameEngine::Destroy);

	// Game exit.
	if( GPendingLevel )
		CancelPending();
	GLevel = NULL;
	debugf( NAME_Exit, TEXT("Game engine shut down") );

#if U2_RETAIL
	// (Stock 0x1038cf60: Golem, Karma and the dynamic music go down here.)
	ULegendMesh::StaticShutdown( 1 );
#endif

#ifdef WITH_KARMA
    KGData->bShutdownPending = 1;
    KTermGameKarma();
#endif

#if U2_RETAIL
	DMShutdown();
#endif

	Super::Destroy();
	unguard;
}

//
// Progress text.
//
void UGameEngine::SetProgress( const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds )
{
	guard(UGameEngine::SetProgress);
	if( Client && Client->Viewports.Num() )
	{
		APlayerController* Actor = Client->Viewports(0)->Actor;
#if U2_RETAIL //(stock 0x1038df50) !!MERGE
		if( Seconds==-1.f )
		{
			// Upgrade message.
			if ( Actor->myHUD )
				Actor->myHUD->eventShowUpgradeMenu();
		}
#endif
		Actor->eventSetProgressMessage(0, Str1, FColor(255,255,255));
		Actor->eventSetProgressMessage(1, Str2, FColor(255,255,255));
		Actor->eventSetProgressTime(Seconds);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Command line executor.
-----------------------------------------------------------------------------*/

//
// This always going to be the last exec handler in the chain. It
// handles passing the command to all other global handlers.
//
#if !U2_RETAIL
// (CE Engine.dll 0x10419ac0) DISCONNECT travels to "?disconnect".
#endif
UBOOL UGameEngine::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UGameEngine::Exec);
	const TCHAR* Str=Cmd;
#if U2_RETAIL	// (Stock 0x1038fbe0: OPENMAP is OPEN.)
	if( ParseCommand( &Str, TEXT("OPEN") ) || ParseCommand( &Str, TEXT("OPENMAP") ) )
#else
	if( ParseCommand( &Str, TEXT("OPEN") ) )
#endif
	{
		FString Error;
		if( Client && Client->Viewports.Num() )
#if defined(__EMSCRIPTEN__) && !U2_RETAIL
			// WebRTC connect: "<room>?connect" travels as an absolute URL, so that Browse sees the room in place
			// of a map rather than a URL resolved against the current level's.
			SetClientTravel( Client->Viewports(0), Str, 0, appStrfind(Str,TEXT("connect")) ? TRAVEL_Absolute : TRAVEL_Partial );
#else
			SetClientTravel( Client->Viewports(0), Str, 0, TRAVEL_Partial );
#endif
		else
		if( !Browse( FURL(&LastURL,Str,TRAVEL_Partial), NULL, Error ) && Error!=TEXT("") )
			Ar.Logf( TEXT("Open failed: %s"), *Error );
		return 1;
	}
	else if( ParseCommand( &Str, TEXT("START") ) )
	{
		FString Error;
		if( Client && Client->Viewports.Num() )
			SetClientTravel( Client->Viewports(0), Str, 0, TRAVEL_Absolute );
		else
		if( !Browse( FURL(&LastURL,Str,TRAVEL_Absolute), NULL, Error ) && Error!=TEXT("") )
			Ar.Logf( TEXT("Start failed: %s"), *Error );
		return 1;
	}
	else if( ParseCommand( &Str, TEXT("SERVERTRAVEL") ) && (GIsServer && !GIsClient) )
	{
		GLevel->GetLevelInfo()->eventServerTravel(Str,0);
		return 1;
	}
	else if( (GIsServer && !GIsClient) && ParseCommand( &Str, TEXT("SAY") ) )
	{
#if U2_RETAIL
		GLevel->GetLevelInfo()->Game->eventBroadcast(NULL, Str, NAME_None);
#else
		GLevel->GetLevelInfo()->Game->eventBroadcast(NULL, Str, NAME_None, NULL);
#endif
		return 1;
	}
	else if( ParseCommand(&Str, TEXT("DISCONNECT")) )
	{
		FString Error;
		if( Client && Client->Viewports.Num() )
		{
			if( GLevel && GLevel->NetDriver && GLevel->NetDriver->ServerConnection && GLevel->NetDriver->ServerConnection->Channels[0] )
			{
				GLevel->NetDriver->ServerConnection->Channels[0]->Close();
				GLevel->NetDriver->ServerConnection->FlushNet();
			}
			if( GPendingLevel && GPendingLevel->NetDriver && GPendingLevel->NetDriver->ServerConnection && GPendingLevel->NetDriver->ServerConnection->Channels[0] )
			{
				GPendingLevel->NetDriver->ServerConnection->Channels[0]->Close();
				GPendingLevel->NetDriver->ServerConnection->FlushNet();
			}
#if U2_RETAIL
			SetClientTravel( Client->Viewports(0), TEXT("?failed"), 0, TRAVEL_Absolute );
#else
			SetClientTravel( Client->Viewports(0), TEXT("?disconnect"), 0, TRAVEL_Absolute );
#endif
		}
		else
		if( !Browse( FURL(&LastURL,TEXT("?failed"),TRAVEL_Absolute), NULL, Error ) && Error!=TEXT("") )
			Ar.Logf( TEXT("Disconnect failed: %s"), *Error );
		return 1;
	}
	else if( ParseCommand(&Str, TEXT("RECONNECT")) )
	{
		FString Error;
		if( Client && Client->Viewports.Num() )
			SetClientTravel( Client->Viewports(0), *LastURL.String(), 0, TRAVEL_Absolute );
		else
		if( !Browse( FURL(LastURL), NULL, Error ) && Error!=TEXT("") )
			Ar.Logf( TEXT("Reconnect failed: %s"), *Error );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("EXIT")) || ParseCommand(&Cmd,TEXT("QUIT")))
	{
		if( GLevel && GLevel->NetDriver && GLevel->NetDriver->ServerConnection && GLevel->NetDriver->ServerConnection->Channels[0] )
		{
			GLevel->NetDriver->ServerConnection->Channels[0]->Close();
			GLevel->NetDriver->ServerConnection->FlushNet();
		}
		if( GPendingLevel && GPendingLevel->NetDriver && GPendingLevel->NetDriver->ServerConnection && GPendingLevel->NetDriver->ServerConnection->Channels[0] )
		{
			GPendingLevel->NetDriver->ServerConnection->Channels[0]->Close();
			GPendingLevel->NetDriver->ServerConnection->FlushNet();
		}
		Ar.Log( TEXT("Closing by request") );
		appRequestExit( 0 );
		return 1;
	}
	else if( ParseCommand( &Str, TEXT("GETCURRENTTICKRATE") ) )
	{
		Ar.Logf( TEXT("%f"), CurrentTickRate );
		return 1;
	}
	else if( ParseCommand( &Str, TEXT("GETMAXTICKRATE") ) )
	{
		Ar.Logf( TEXT("%f"), GetMaxTickRate() );
		return 1;
	}
	else if( ParseCommand( &Str, TEXT("GSPYLITE") ) )
	{
		FString Error;
		appLaunchURL( TEXT("GSpyLite.exe"), TEXT(""), &Error );
		return 1;
	}
#if U2_RETAIL
	else if( ParseCommand( &Str, TEXT("OBJCLEAN") ) )
	{
		// (retail only) Take the destroyed actors out of the level's list now.
		if( GLevel )
			GLevel->CleanupDestroyed( 1 );
		return 1;
	}
#endif
	else if( ParseCommand(&Str,TEXT("SAVEGAME")) )
	{
		if( appIsDigit(Str[0]) )
			SaveGame( appAtoi(Str) );
		return 1;
	}
	else if( ParseCommand( &Cmd, TEXT("CANCEL") ) )
	{
		static UBOOL InCancel = 0;
		if( !InCancel )	
		{
			//!!Hack for broken Input subsystem.  JP.
			//!!Inside LoadMap(), ResetInput() is called,
			//!!which can retrigger an Exec call.
			InCancel = 1;
			if( GPendingLevel )
			{
				if( GPendingLevel->TrySkipFile() )
				{
					InCancel = 0;
					return 1;
				}
				SetProgress( LocalizeProgress(TEXT("CancelledConnect"),TEXT("Engine")), TEXT(""), 2.f );
			}
			else
				SetProgress( TEXT(""), TEXT(""), 0.f );
			CancelPending();
			InCancel = 0;
		}
		return 1;
	}
    else if( ParseCommand(&Cmd,TEXT("SOUND_REBOOT"))  )
    {
        if( Audio )
        {
            UViewport* Viewport = Audio->GetViewport();
            delete Audio;
            InitAudio();
            if( Audio )
                Audio->SetViewport( Viewport );
#if U2_RETAIL	// (the game is told: its sounds and music have to start again)
			GLevel->GetLevelInfo()->Game->eventNotifyAudioSystemReset();
#endif
        }
		return 1;
    }
	else if( GLevel && GLevel->Exec( Cmd, Ar ) )
	{
		return 1;
	}
	else if( GLevel && GLevel->GetLevelInfo()->Game && GLevel->GetLevelInfo()->Game->ScriptConsoleExec(Cmd,Ar,NULL) )
	{
		return 1;
	}
#if U2_RETAIL
	else
	{
		// disallow set of actor property if network game (stock: every actor class but the game infos)
		if ( GLevel && (GLevel->GetLevelInfo()->NetMode == NM_Client) )
		{
			const TCHAR *Str = Cmd;
			if ( ParseCommand(&Str,TEXT("SET")) )
			{
				TCHAR ClassName[256];
				UClass* Class;
				if
				(	ParseToken( Str, ClassName, ARRAY_COUNT(ClassName), 1 )
				&&	(Class=FindObject<UClass>( ANY_PACKAGE, ClassName))!=NULL
				&&	Class->IsChildOf(AActor::StaticClass())
				&&	!Class->IsChildOf(AGameInfo::StaticClass()) )
					return 0;
			}
		}
		if( UEngine::Exec( Cmd, Ar ) )
			return 1;
		else
			return 0;
	}
#else
	else
	{
		// disallow set of pawn property if network game
		INT AllowSet = 1;
		if ( GLevel && (GLevel->GetLevelInfo()->NetMode == NM_Client) )
		{
			const TCHAR *Str = Cmd;
			if ( ParseCommand(&Str,TEXT("SET")) )
			{
				TCHAR ClassName[256];
				UClass* Class;
				if
				(	ParseToken( Str, ClassName, ARRAY_COUNT(ClassName), 1 )
				&&	(Class=FindObject<UClass>( ANY_PACKAGE, ClassName))!=NULL )
				{
					TCHAR PropertyName[256];
					UProperty* Property;
					if
					(	ParseToken( Str, PropertyName, ARRAY_COUNT(PropertyName), 1 )
					&&	(Property=FindField<UProperty>( Class, PropertyName))!=NULL )
					{
					if ( Class->IsChildOf(AActor::StaticClass()) 
							&& !Class->IsChildOf(AGameInfo::StaticClass()) 
							&& !(Property->PropertyFlags & (CPF_Config|CPF_GlobalConfig)) )
						{
						AllowSet = 0;
							debugf(
								TEXT("Not allowing set command: %u %u %u"),
								Class->IsChildOf(AActor::StaticClass()),
								!Class->IsChildOf(AGameInfo::StaticClass()),
								!(Property->PropertyFlags & (CPF_Config|CPF_GlobalConfig))
								);
						}
					}
				}
			}
		}
		if( AllowSet && UEngine::Exec( Cmd, Ar ) )
			return 1;
		else
			return 0;
	}
#endif

	unguard;
}

/*-----------------------------------------------------------------------------
	Serialization.
-----------------------------------------------------------------------------*/

//
// Serializer.
//
void UGameEngine::Serialize( FArchive& Ar )
{
	guard(UGameEngine::Serialize);
	Super::Serialize( Ar );

	Ar << GLevel << GEntry << GPendingLevel;

	unguardobj;
}

/*-----------------------------------------------------------------------------
	Game entering.
-----------------------------------------------------------------------------*/

//
// Cancel pending level.
//
void UGameEngine::CancelPending()
{
	guard(UGameEngine::CancelPending);
	if( GPendingLevel )
	{
		if( GPendingLevel->NetDriver && GPendingLevel->NetDriver->ServerConnection && GPendingLevel->NetDriver->ServerConnection->Channels[0] )
		{
			GPendingLevel->NetDriver->ServerConnection->Channels[0]->Close();
			GPendingLevel->NetDriver->ServerConnection->FlushNet();
		}
		delete GPendingLevel;
		GPendingLevel = NULL;
	}
	unguard;
}

//
// Match Viewports to actors.
//
static void MatchViewportsToActors( UClient* Client, ULevel* Level, const FURL& URL )
{
	guard(MatchViewportsToActors);

	for( INT i=0; i<Client->Viewports.Num(); i++ )
	{
		FString Error;
		UViewport* Viewport = Client->Viewports(i);
		debugf( NAME_Log, TEXT("Spawning new actor for Viewport %s"), Viewport->GetName() );
		if( !Level->SpawnPlayActor( Viewport, ROLE_SimulatedProxy, URL, Error ) )
			appErrorf( TEXT("%s"), *Error );
	}
	unguardf(( TEXT("(%s)"), *Level->URL.Map ));
}
#if !U2_RETAIL
void UGameEngine::DefaultMD5()
{
	guard(GameEngine::DefaultMD5);

	TArray<FString> EditPackages;
	TMultiMap<FString,FString>* Sec = GConfig->GetSectionPrivate(TEXT("Editor.EditorEngine"),0,1);
	Sec->MultiFind( FString(TEXT("EditPackages")), EditPackages );

	UMasterMD5Commandlet* MasterMD5 = new UMasterMD5Commandlet;

	FString MD5;
	FString GUID;

	for (INT i=0; i<EditPackages.Num(); i++)
	{
		if (MasterMD5->DoQuickMD5(*FString::Printf(TEXT("%s.u"),*EditPackages(i)), MD5, GUID) )
			AddMD5(*GUID,*MD5,0);
	}

	unguard;
}

void UGameEngine::AddMD5(const TCHAR* GUID, const TCHAR* MD5, int Revision)
{
	guard(GameEngine::AddMD5);

	for (INT i=0;i<PackageValidation.Num();i++)
	{
		if (!appStricmp(GUID, *PackageValidation(i)->PackageID) )
		{
			if (PackageValidation(i)->RevisionLevel < Revision)
			{
				debugf(TEXT("Updating Revision level for %s to %i"),GUID, Revision);
				PackageValidation(i)->RevisionLevel = Revision;
			}

			for (INT j=0;j<PackageValidation(i)->AllowedIDs.Num();j++)
			{
				if (!appStricmp(MD5, *PackageValidation(i)->AllowedIDs(j)) )
				{
					debugf(TEXT("Updating Revision level for %s to %i"),GUID, Revision);
					return;		// Already in DB
				}
			}

			debugf(TEXT("Updating MD5 for %s [%s]"),GUID,MD5);
			new(PackageValidation(i)->AllowedIDs)FString( FString::Printf(TEXT("%s"),MD5));
			return;
		}
	}

	// Add everything

	debugf(TEXT("Adding MD5 Entry for %s [%s]"),GUID,MD5);

	INT Index = PackageValidation.Num();
	PackageValidation.AddItem(ConstructObject<UPackageCheckInfo>(UPackageCheckInfo::StaticClass(),MD5Package,NAME_None,RF_Public));
	PackageValidation(Index)->PackageID = FString::Printf(TEXT("%s"),GUID);
	new(PackageValidation(Index)->AllowedIDs)FString(FString::Printf(TEXT("%s"),MD5));

	PackageValidation(Index)->Native = true;
	PackageValidation(Index)->RevisionLevel = Revision;

	unguard;
}

// 
// Save the MD5 database to disk

void UGameEngine::SaveMD5Database()
{
	guard(GameEngine::SaveMD5Database);

	if (MD5Package)
	{
		debugf(TEXT("Saving Packages.md5..."));
		SavePackage(MD5Package,NULL,RF_Public,TEXT("Packages.md5"),GWarn,NULL);
	}
	else
		debugf(TEXT("Could not save Packages.MD5"));

	unguard;
}

//
// Updates the MD5 database with any MD5's loaded in memory.

void UGameEngine::ServerUpdateMD5()
{

	guard(UGameEngine::ServerUpdateMD5);

	// Check to see if any "Non-Approved" packages are laying around

	TArray<UObject*> ObjLoaders = UObject::GetLoaderList(); 

	int Found;
	for( INT i=0; i<ObjLoaders.Num(); i++ )
	{
		ULinker* Linker = CastChecked<ULinker>( ObjLoaders(i) );
		if ( Linker->LinksToCode() )
		{
			Found=-1;
			for (INT k=0;k<PackageValidation.Num();k++)
			{
				if ( !appStricmp(Linker->Summary.Guid.String(),*PackageValidation(k)->PackageID) )
				{
					Found = k;
					break;
				}
			}

			if (Found>=0)	// Check the MD5
			{
				INT l;
				for (l=0;l<PackageValidation(Found)->AllowedIDs.Num();l++)
				{
					if ( !appStricmp(*PackageValidation(Found)->AllowedIDs(l),*Linker->QuickMD5()) )
					{
						Found=-1;
						break;
					}
				}

				if ( Found>=0 )	// We need to add this id
				{
					new(PackageValidation(Found)->AllowedIDs)FString(Linker->QuickMD5());
					debugf(TEXT("Adding temporary MD5 entry for %s"),Linker->LinkerRoot->GetFullName());
				}
			}
			else	// Create a whole new entry
			{

				Found = PackageValidation.Num();
				PackageValidation.AddItem(ConstructObject<UPackageCheckInfo>(UPackageCheckInfo::StaticClass(),MD5Package,NAME_None,RF_Public));
				PackageValidation(Found)->PackageID = FString::Printf(TEXT("%s"),Linker->Summary.Guid.String());
				new(PackageValidation(Found)->AllowedIDs)FString(Linker->QuickMD5());
				PackageValidation(Found)->Native = false;
				PackageValidation(Found)->RevisionLevel = 0;

				debugf(TEXT("Adding temporary MD5 Database record for %s [%s]"),Linker->LinkerRoot->GetFullName(),*Linker->QuickMD5());
			}
				
		}
	}

	unguard;


}
#endif

//
#if !U2_RETAIL
// (CE Engine.dll 0x1041a860) "?disconnect" and "?closed" go to the entry level like "?failed", and the console is told.
#endif
//
// Whether the level is a server's. Console commands that wait from a server's level go with it.
//
static void SetNetClient( UClient* Client, UBOOL bNetClient )
{
	guard(SetNetClient);
	if( GIsNetClient && !bNetClient && Client && !GOriginalServerScripts )
		for( INT i=0; i<Client->Viewports.Num(); i++ )
		{
			UObject* Console = Client->Viewports(i)->Console;
			UArrayProperty* Waiting = Console ? FindField<UArrayProperty>( Console->GetClass(), TEXT("BufferedConsoleCommands") ) : NULL;
			if( Waiting )
				Waiting->DestroyValue( (BYTE*)Console + Waiting->Offset );
		}
	GIsNetClient = bNetClient;
	unguard;
}

UBOOL UGameEngine::Browse( FURL URL, const TMap<FString,FString>* TravelInfo, FString& Error )
{
	guard(UGameEngine::Browse);
	Error = TEXT("");
	const TCHAR* Option;
#if !U2_RETAIL
	if( Audio )
		Audio->LeaveVoiceChat();
#endif

	// Convert .unreal link files.
	const TCHAR* LinkStr = TEXT(".unreal");//!!
	if( appStrstr(*URL.Map,LinkStr)-*URL.Map==appStrlen(*URL.Map)-appStrlen(LinkStr) )
	{
		debugf( TEXT("Link: %s"), *URL.Map );
		FString NewUrlString;
		if( GConfig->GetString( TEXT("Link")/*!!*/, TEXT("Server"), NewUrlString, *URL.Map ) )
		{
			// Go to link.
			URL = FURL( NULL, *NewUrlString, TRAVEL_Absolute );//!!
		}
		else
		{
			// Invalid link.
			guard(InvalidLink);
			Error = FString::Printf( LocalizeError(TEXT("InvalidLink"),TEXT("Engine")), *URL.Map );
			unguard;
			return 0;
		}
	}

	// Crack the URL.
	debugf( TEXT("Browse: %s"), *URL.String() );

	// Handle it.
	if( !URL.Valid )
	{
		// Unknown URL.
		guard(UnknownURL);
		Error = FString::Printf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), *URL.String() );
		unguard;
		return 0;
	}
#if U2_RETAIL
	else if( URL.HasOption(TEXT("failed")) || URL.HasOption(TEXT("entry")) )
#else
	else if( URL.HasOption(TEXT("failed")) || URL.HasOption(TEXT("disconnect")) || URL.HasOption(TEXT("closed")) || URL.HasOption(TEXT("entry")) )
#endif
	{
		// Handle failure URL.
		guard(FailedURL);
		debugf( NAME_Log, LocalizeError(TEXT("AbortToEntry"),TEXT("Engine")) );
		if( GLevel && GLevel!=GEntry )
			ResetLoaders( GLevel->GetOuter(), 1, 0 );
		NotifyLevelChange();
#if defined(__EMSCRIPTEN__) && !U2_RETAIL
		ULevel* LeftLevel = GLevel!=GEntry ? GLevel : NULL;
#endif
		GLevel = GEntry;
		SetNetClient( Client, 0 );
		GLevel->GetLevelInfo()->LevelAction = LEVACT_None;
		check(Client && Client->Viewports.Num());
		MatchViewportsToActors( Client, GLevel, URL );
#if defined(__EMSCRIPTEN__) && !U2_RETAIL
		// The level left goes without its net driver once the viewports have their actors in Entry, as LoadMap's
		// ExitLevel does: its WebRTC pipe would otherwise stay open, and its session keep reconnecting, until the
		// level is garbage collected.
		if( LeftLevel && LeftLevel->NetDriver )
		{
			delete LeftLevel->NetDriver;
			LeftLevel->NetDriver = NULL;
		}
#endif
		if( Audio )
			Audio->SetViewport( Audio->GetViewport() );
		//CollectGarbage( RF_Native ); // Causes texture corruption unless you flush.
#if U2_RETAIL
		if( URL.HasOption(TEXT("failed")) )
		{
			if( !GPendingLevel )
				SetProgress( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")), TEXT(""), 6.f );
		}
#else
		// The console hears why the connection ended: failed, disconnect or closed.
		if( !GPendingLevel )
		{
			SetProgress( LocalizeError(URL.HasOption(TEXT("failed")) ? TEXT("ConnectionFailed") : TEXT("ConnectionClosed"),TEXT("Engine")), TEXT(""), 6.f );
			FString URLString( *URL.String() );
			FString FailCode( URL.HasOption(TEXT("failed")) ? TEXT("failed") : URL.HasOption(TEXT("disconnect")) ? TEXT("disconnect") : TEXT("closed") );
			CastChecked<UConsole>(Client->Viewports(0)->Console)->eventConnectFailure( FailCode, URLString );
		}
#endif
		unguard;
		return 1;
	}
	else if( URL.HasOption(TEXT("pop")) )
	{
		// Pop the hub.
		guard(PopURL);
		if( GLevel && GLevel->GetLevelInfo()->HubStackLevel>0 )
		{
			TCHAR Filename[256], SavedPortal[256];
#if U2_RETAIL
			appSprintf( Filename, TEXT("%s\\Game%i.usa"), *GSys->SavePath, GLevel->GetLevelInfo()->HubStackLevel-1 );	// (a URL: a '/' would start its portal)
#else
			appSprintf( Filename, TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, GLevel->GetLevelInfo()->HubStackLevel-1 );
#endif
			appStrncpy( SavedPortal, *URL.Portal, ARRAY_COUNT(SavedPortal) );
			URL = FURL( &URL, Filename, TRAVEL_Partial );
			URL.Portal = SavedPortal;
		}
		else return 0;
		unguard;
	}
	else if( URL.HasOption(TEXT("restart")) )
	{
		// Handle restarting.
		guard(RestartURL);
#if U2_RETAIL
		if( GLevel->GetLevelInfo()->Game )
			GLevel->GetLevelInfo()->Game->eventNotifyLevelRestart();
#endif
		URL = LastURL;
		unguard;
	}
	else if( (Option=URL.GetOption(TEXT("load="),NULL))!=NULL )
	{
		// Handle loadgame.
		guard(LoadURL);
		FString Error, Temp=FString::Printf( TEXT("%s\\Save%i.usa?load"), *GSys->SavePath, appAtoi(Option) );	// (a URL: a '/' would start its portal)
		if( LoadMap(FURL(&LastURL,*Temp,TRAVEL_Partial),NULL,NULL,Error) )
		{
			// Copy the hub stack.
			INT i;
			for( i=0; i<GLevel->GetLevelInfo()->HubStackLevel; i++ )
			{
				TCHAR Src[256], Dest[256];//!!
				appSprintf( Src, TEXT("%s") PATH_SEPARATOR TEXT("Save%i%i.usa"), *GSys->SavePath, appAtoi(Option), i );
				appSprintf( Dest, TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, i );
				GFileManager->Copy( Src, Dest );
			}
			while( 1 )
			{
				Temp = FString::Printf( TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, i++ );
				if( GFileManager->FileSize(*Temp)<=0 )
					break;
				GFileManager->Delete( *Temp );
			}
			LastURL = GLevel->URL;
			return 1;
		}
		else return 0;
		unguard;
	}

	// Handle normal URL's.
#if defined(__EMSCRIPTEN__) && !U2_RETAIL
	// WebRTC client connect: when the URL has a "connect" travel option, the "map" name is a room
	// name. Re-interpret it as a network Host so the engine takes the UNetPendingLevel path instead
	// of LoadMap.
	if( URL.IsLocalInternal() && URL.HasOption(TEXT("connect")) && URL.Map.Len() > 0 )
	{
		debugf( NAME_Log, TEXT("[WebRTC] Browse: treating '%s' as a WebRTC room name"), *URL.Map );
		URL.Host = URL.Map;
		URL.Map = TEXT("");
	}
#endif
	if( URL.IsLocalInternal() )
	{
		// Local map file.
		guard(LocalMapURL);
#if U2_RETAIL
		return LoadMap( URL, NULL, TravelInfo, Error )!=NULL;
#else
		UBOOL MapRet = LoadMap( URL, NULL, TravelInfo, Error )!=NULL;

		//if (MapRet && GIsServer)
		//	ServerUpdateMD5();

		return MapRet;
#endif
		unguard;
	}
	else if( URL.IsInternal() && GIsClient )
	{
		// Network URL.
		guard(NetworkURL);
		if( GPendingLevel )
			CancelPending();
		GPendingLevel = new UNetPendingLevel( this, URL );
		if( !GPendingLevel->NetDriver )
		{
			SetProgress( TEXT("Networking Failed"), *GPendingLevel->Error, 6.f );
			delete GPendingLevel;
			GPendingLevel = NULL;
		}
		return 0;
		unguard;
	}
	else if( URL.IsInternal() )
	{
		// Invalid.
		guard(InvalidURL);
		Error = LocalizeError(TEXT("ServerOpen"),TEXT("Engine"));
		unguard;
		return 0;
	}
	else
	{
		// External URL.
		guard(ExternalURL);
#if U2_RETAIL
		Client->Viewports(0)->Exec(TEXT("ENDFULLSCREEN"));
#endif
		appLaunchURL( *URL.String(), TEXT(""), &Error );
		unguard;
		return 0;
	}
	unguard;
}

//
// Notify that level is changing. (Stock 0x1038e0b0.)
//
void UGameEngine::NotifyLevelChange()
{
	guard(UGameEngine::NotifyLevelChange);
#if !U2_RETAIL
	if( Client && Client->Viewports.Num() )
		for( INT x = 0 ; x < Client->Viewports.Num() ; x++ )
			Client->Viewports(x)->bRenderCinematics = 0;
#endif

	if( Client && Client->Viewports.Num() && Client->Viewports(0)->Console )
#if U2_RETAIL
	{
#endif
		Client->Viewports(0)->Console->eventNotifyLevelChange();
#if U2_RETAIL
		GLevel->GetLevelInfo()->Game->eventNotifyLevelChange();

		// Make sure cinematic view is turned off when the level changes
		Client->Viewports(0)->bRenderCinematics = 0;
	}
#else
	if ( Audio )
		Audio->Exec(TEXT("StopMusic"));
#endif

	unguard;	
}

//
// Checks the level's navigation points: their size, and that they are static and cannot be deleted. (Stock
// 0x1038e190.)
//
void UGameEngine::FixUpLevel( )
{
#if U2_RETAIL
	guard(UGameEngine::FixUpLevel);
#endif

	debugf(TEXT("Level is %s"), GLevel->GetFullName());
#if U2_RETAIL
#if U2_RETAIL
	// The stock logs the path sizes here (ULevel's slot 0xb0) and leaves the actor list as loaded: the empty
	// slots after the level info stay, so no dynamic actor ends up among the first two, which are never ticked.
	GLevel->CheckPathSizes();
#else
	GLevel->CompactActors();
#endif

	INT NumErrors = 0;
	for( ANavigationPoint* Nav=GLevel->GetLevelInfo()->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
	{
		ANavigationPoint* Default = (ANavigationPoint*)ANavigationPoint::StaticClass()->GetDefaultObject();
		if( Nav->IsA(ATeleporter::StaticClass()) )
		{
			if( Nav->CollisionRadius < Default->CollisionRadius || Nav->CollisionHeight < Default->CollisionHeight )
			{
				debugf( TEXT("Size for %s is %0.3f x %0.3f instead of at least %0.3f x %0.3f"), Nav->GetName(), Nav->CollisionRadius, Nav->CollisionHeight, Default->CollisionRadius, Default->CollisionHeight );
				NumErrors++;
			}
		}
		else if( Nav->CollisionRadius != Default->CollisionRadius || Nav->CollisionHeight != Default->CollisionHeight )
		{
			debugf( TEXT("Size for %s is %0.3f x %0.3f instead of %0.3f x %0.3f"), Nav->GetName(), Nav->CollisionRadius, Nav->CollisionHeight, Default->CollisionRadius, Default->CollisionHeight );
			NumErrors++;
		}
		if( Nav->GetClass()->GetDefaultActor()->bStatic != Nav->bStatic )
		{
			debugf( TEXT("bStatic was changed for %s"), Nav->GetName() );
			NumErrors++;
		}
		if( !Nav->bNoDelete )
		{
			debugf( TEXT("bNoDelete is false for %s"), Nav->GetName() );
			NumErrors++;
		}
	}
	if( NumErrors )
		appErrorf( TEXT("Level contains %d navigation points with errors. See log file for details."), NumErrors );

	unguard;
#endif
}
//
// Load a map.
//
#if !U2_RETAIL
// (CE Engine.dll 0x1041c060) The loading screen names the next map; the timer manager restarts with the new level.
#endif
ULevel* UGameEngine::LoadMap( const FURL& URL, UPendingLevel* Pending, const TMap<FString,FString>* TravelInfo, FString& Error )
{
	guard(UGameEngine::LoadMap);

	// (The retail game's LoadMap: stock 0x10390f00.)

	// The loading bar: how many actors the level had when it was loaded last (UpdateProgress counts them again).
#if U2_RETAIL
	FString LevelName = URL.Map.InStr(TEXT("."))>=0 ? URL.Map.Left(URL.Map.InStr(TEXT("."))) : URL.Map;
	if( LevelName==TEXT("") )
		LevelName = TEXT("Default");
	if( !GConfig->GetInt( TEXT("LevelLoadingData"), *LevelName, LevelLoadingTotalActorCount ) )
	{
		LevelLoadingTotalActorCount = -1;
		debugf( NAME_Init, TEXT("Warning: [%s] Level-loading information not found, progress bar will not function properly"), *LevelName );
	}
	LevelLoadingActorCount = 0;
#endif

	Error = TEXT("");
	debugf( NAME_Log, TEXT("LoadMap: %s"), *URL.String() );
	GInitRunaway();

	// Notify of the level change, before we dissociate Viewport actors
#if U2_RETAIL
	guard(NotifyLevelChange);
	if( GLevel )
		NotifyLevelChange();
	unguard;

	if( Audio )
		Audio->Exec( TEXT("MP3 STOP") );
#endif

	// Remember current level's stack level.
	INT SavedHubStackLevel = GLevel ? GLevel->GetLevelInfo()->HubStackLevel : 0;

	// Display loading screen.
#if U2_RETAIL
	guard(LoadingScreen);
	if( Client && Client->Viewports.Num() && GLevel )
	{
		GLevel->GetLevelInfo()->LevelAction = LEVACT_Loading;
		GLevel->GetLevelInfo()->Pauser = NULL;
		PaintProgress();
		if( Audio )
			Audio->SetViewport( Audio->GetViewport() );
		GLevel->GetLevelInfo()->LevelAction = LEVACT_None;
	}
	unguard;
#endif

	// Get network package map.
	UPackageMap* PackageMap = NULL;
	if( Pending )
		PackageMap = Pending->GetDriver()->ServerConnection->PackageMap;

	// Verify that we can load all packages we need.
	UObject* MapParent = NULL;
	guard(VerifyPackages);
	try
#if U2_RETAIL
	{ APP_THROWF_CATCHER
#else
	{
#endif
		BeginLoad();
		if( Pending )
		{
			// Verify that we can load everything needed for client in this network level.
			for( INT i=0; i<PackageMap->List.Num(); i++ )
				PackageMap->List(i).Linker = GetPackageLinker
				(
					PackageMap->List(i).Parent,
					NULL,
					LOAD_Verify | LOAD_Throw | LOAD_NoWarn | LOAD_NoVerify,
					NULL,
					&PackageMap->List(i).Guid
				);
			for( INT i=0; i<PackageMap->List.Num(); i++ )
				VerifyLinker( PackageMap->List(i).Linker );
			if( PackageMap->List.Num() )
				MapParent = PackageMap->List(0).Parent;
		}
		LoadObject<ULevel>( MapParent, TEXT("MyLevel"), *URL.Map, LOAD_Verify | LOAD_Throw | LOAD_NoWarn, NULL );
		EndLoad();
	}
	#if UNICODE
	catch( const TCHAR* CatchError )
	#else
	catch( char* CatchError )
	#endif
	{
		// Safely failed loading.
		EndLoad();
		Error = CatchError;
        #if UNICODE
        const TCHAR *e = CatchError;
        #else
        const TCHAR *e = ANSI_TO_TCHAR(CatchError);
        #endif
#if !U2_RETAIL
		debugf( TEXT("LoadMap failed: %s"), e );
#endif
		SetProgress( LocalizeError(TEXT("UrlFailed"),TEXT("Core")), e, 6.f );
		return NULL;
	}
#if !U2_RETAIL
	unguard;

	// Display loading screen.
	guard(LoadingScreen);
	if( Client && Client->Viewports.Num() && GLevel && !URL.HasOption(TEXT("quiet")) )
	{
		GLevel->GetLevelInfo()->LevelAction = LEVACT_Loading;
		GLevel->GetLevelInfo()->NextMapName = *URL.Map;
		GLevel->GetLevelInfo()->Pauser = NULL;
		PaintProgress();
		GLevel->GetLevelInfo()->LevelAction = LEVACT_None;
	}
	unguard;

	// Notify of the level change, before we dissociate Viewport actors
	guard(NotifyLevelChange);
	if( GLevel )
		NotifyLevelChange();
#endif
	unguard;

	// Dissociate Viewport actors.
	guard(DissociateViewports);
	if( Client )
	{
		for( INT i=0; i<Client->Viewports.Num(); i++ )
		{
			APlayerController* Actor    = Client->Viewports(i)->Actor;
			ULevel*      Level          = Actor->GetLevel();
			Actor->Player               = NULL;
			Client->Viewports(i)->Actor = NULL;
			if ( Actor->Pawn )
				Level->DestroyActor(Actor->Pawn);
			Level->DestroyActor( Actor );
		}
	}
	unguard;

	UObject::CleanupDeleted();

	// Clean up game state.
	guard(ExitLevel);
	if( GLevel )
	{
		// Shut down.
		ResetLoaders( GLevel->GetOuter(), 1, 0 );
		if( GLevel->NetDriver )
		{
			delete GLevel->NetDriver;
			GLevel->NetDriver = NULL;
		}
		if( GLevel->DemoRecDriver )
		{
			delete GLevel->DemoRecDriver;
			GLevel->DemoRecDriver = NULL;
		}
		if( URL.HasOption(TEXT("push")) )
		{
			// Save the current level minus players actors.
			GLevel->CleanupDestroyed( 1 );
			TCHAR Filename[256];
			appSprintf( Filename, TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, SavedHubStackLevel );
			SavePackage( GLevel->GetOuter(), GLevel, 0, Filename, GLog );
		}
#if !U2_RETAIL
#ifdef WITH_KARMA
		if(!GIsEditor) // dont need to do this in editor - no Karma runs.
		{
			// To save memory, we remove Karma from all actors before loading the new level.
			for( INT iActor=0; iActor<GLevel->Actors.Num(); iActor++ )
			{
				AActor* actor = GLevel->Actors(iActor);
				if(actor)
				{
					KTermActorKarma(actor);
				}
			}
		}
#endif
		// The timers count from zero again for the new level.
		FTimerManager::GetInstance()->Reset( 0.f );
#endif
		GLevel = NULL;
	}
	unguard;

	// The old level's timers go with it.
#if U2_RETAIL
	FTimerManager::FreeInstance();
#endif

	// Load the level and all objects under it, using the proper Guid. The entry level shows the loading message
	// meanwhile, and every actor that is loaded moves the loading bar (GIsLoadingLevel).
	guard(LoadLevel);
#if U2_RETAIL
	GIsLoadingLevel = 1;
	if( GEntry )
		GEntry->GetLevelInfo()->LevelAction = LEVACT_Loading;
#endif
	GLevel = LoadObject<ULevel>( MapParent, TEXT("MyLevel"), *URL.Map, LOAD_NoFail, NULL );
#if U2_RETAIL
	if( GEntry )
		GEntry->GetLevelInfo()->LevelAction = LEVACT_None;
	GIsLoadingLevel = 0;
#endif
	unguard;

	// Remember the count of actors for the next time's loading bar.
#if U2_RETAIL
	if( LevelLoadingActorCount )
		GConfig->SetInt( TEXT("LevelLoadingData"), *LevelName, LevelLoadingActorCount );

	if( GEntry )
		GEntry->GetLevelInfo()->LevelAction = LEVACT_Initializing;
	UpdateProgress();
#endif

	// If pending network level.
	if( Pending )
	{
		// If playing this network level alone, ditch the pending level.
		if( Pending && Pending->LonePlayer )
			Pending = NULL;

		// Setup network package info.
		PackageMap->Compute();
		for( INT i=0; i<PackageMap->List.Num(); i++ )
			if( Pending && PackageMap->List(i).LocalGeneration!=PackageMap->List(i).RemoteGeneration )
				Pending->GetDriver()->ServerConnection->Logf( TEXT("HAVE GUID=%s GEN=%i"), PackageMap->List(i).Guid.String(), PackageMap->List(i).LocalGeneration );
	}

	// Verify classes.
	guard(VerifyClasses);
	UBOOL Mismatch = false;
	#define VERIFY_CLASS_SIZES
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name)
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
#if U2_RETAIL
	#include "Retail/EngineClasses.h"
#else
	#include "EngineClasses.h"
#endif
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
	#undef VERIFY_CLASS_SIZES
	if( Mismatch )
		appErrorf(TEXT("C++/ Script class size mismatch"));

	VERIFY_CLASS_OFFSET( A, Actor,       Owner         );
	VERIFY_CLASS_OFFSET( A, Actor,       TimerCounter  );
	VERIFY_CLASS_OFFSET( A, PlayerController,  Player  );
	VERIFY_CLASS_OFFSET( A, Pawn,  Health );
  
    VERIFY_CLASS_SIZE( UCanvas );
    VERIFY_CLASS_SIZE( UCubemap );
    VERIFY_CLASS_SIZE( UEngine );
    VERIFY_CLASS_SIZE( UGameEngine );
    VERIFY_CLASS_SIZE( UPalette );
    VERIFY_CLASS_SIZE( UPlayer );
    VERIFY_CLASS_SIZE( UTexture );
	unguard;

	// Get LevelInfo.
	check(GLevel);
	ALevelInfo* Info = GLevel->GetLevelInfo();
	Info->ComputerName = appComputerName();

	// Handle pushing.
	guard(ProcessHubStack);
	Info->HubStackLevel
	=	URL.HasOption(TEXT("load")) ? Info->HubStackLevel
	:	URL.HasOption(TEXT("push")) ? SavedHubStackLevel+1
	:	URL.HasOption(TEXT("pop" )) ? Max(SavedHubStackLevel-1,0)
	:	URL.HasOption(TEXT("peer")) ? SavedHubStackLevel
	:	                              0;
	unguard;

	// Handle pending level.
	guard(ActivatePending);
	SetNetClient( Client, Pending && Pending->NetDriver );

	if( Pending )
	{
		check(Pending==GPendingLevel);

		// Hook network driver up to level.
		GLevel->NetDriver = Pending->NetDriver;
		if( GLevel->NetDriver )
			GLevel->NetDriver->Notify = GLevel;

		// Hook demo playback driver to level
		GLevel->DemoRecDriver = Pending->DemoRecDriver;
		if( GLevel->DemoRecDriver )
			GLevel->DemoRecDriver->Notify = GLevel;

		// Setup level.
		GLevel->GetLevelInfo()->NetMode = NM_Client;
	}
	else check(!GLevel->NetDriver);
	unguard;

	// Set level info.
	guard(InitLevel);
	if( !URL.GetOption(TEXT("load"),NULL) )
		GLevel->URL = URL;
	Info->EngineVersion = FString::Printf( TEXT("%i"), ENGINE_VERSION );
	Info->MinNetVersion = FString::Printf( TEXT("%i"), ENGINE_MIN_NET_VERSION );
	GLevel->Engine = this;
	if( TravelInfo )
		GLevel->TravelInfo = *TravelInfo;
	unguard;
#if !U2_RETAIL
	if( GLevel->Engine->GRenDev && GLevel->Engine->GRenDev->Is3dfx )
	{
		for( TObjectIterator<UModifier> It; It; ++It )
		{
			if( It->Material && It->Material->IsA(UCubemap::StaticClass()) )
				It->Material = NULL;
		}

		for( TObjectIterator<UCombiner> It; It; ++It )
		{
			if( It->Material1 && It->Material1->IsA(UCubemap::StaticClass()) )
			{
				It->Material1 = It->Material2;
				It->Material2 = NULL;
			}
			if( It->Material2 && It->Material2->IsA(UCubemap::StaticClass()) )
				It->Material2 = NULL;
		}

		for( TObjectIterator<UShader> It; It; ++It )
		{
			if( It->Diffuse && It->Diffuse->IsA(UCubemap::StaticClass()) )
				It->Diffuse = NULL;

			if( It->Opacity && It->Opacity->IsA(UCubemap::StaticClass()) )
				It->Opacity = NULL;

			if( It->Specular && It->Specular->IsA(UCubemap::StaticClass()) )
				It->Specular = NULL;

			if( It->SpecularityMask && It->SpecularityMask->IsA(UCubemap::StaticClass()) )
				It->SpecularityMask = NULL;

			if( It->SelfIllumination && It->SelfIllumination->IsA(UCubemap::StaticClass()) )
				It->SelfIllumination = NULL;

			if( It->SelfIlluminationMask && It->SelfIlluminationMask->IsA(UCubemap::StaticClass()) )
				It->SelfIlluminationMask = NULL;

			if( It->Detail && It->Detail->IsA(UCubemap::StaticClass()) )
				It->Detail = NULL;
		}
	}
#endif

	// Purge unused objects and flush caches.
	guard(Cleanup);
	if( appStricmp(GLevel->GetOuter()->GetName(),TEXT("Entry"))!=0 )
	{
		Flush(0);
#if !U2_RETAIL
		UViewport* Viewport = NULL;
		if ( Audio )
		{
			Viewport = Audio->GetViewport();
			Audio->SetViewport( NULL );
		}
#endif
		{for( TObjectIterator<AActor> It; It; ++It )
			if( It->IsIn(GLevel->GetOuter()) )
				It->SetFlags( RF_EliminateObject );}
		{for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) )
				GLevel->Actors(i)->ClearFlags( RF_EliminateObject );}
		CollectGarbage( RF_Native );
#if !U2_RETAIL
		if( Audio )
		{
			for( INT i=0; i<Client->Viewports.Num(); i++ )
			{
				if( Client->Viewports(i) == Viewport )
				{
					Audio->SetViewport( Viewport );
					break;
				}
			}
		}
#endif
	}
	unguard;

	// Tell the audio driver to clean up.
	if( Audio )
		Audio->CleanUp();

	// An actor that is in the list twice would be ticked and destroyed twice.
#if U2_RETAIL
	INT NumDuplicates = 0;
	for( INT i=0; i<GLevel->Actors.Num(); i++ )
		if( GLevel->Actors(i) )
			for( INT j=i+1; j<GLevel->Actors.Num(); j++ )
				if( GLevel->Actors(i)==GLevel->Actors(j) )
				{
					NumDuplicates++;
					GWarn->Logf( TEXT("%s is in Actor list more than once!"), GLevel->Actors(i)->GetFullName(), GLevel->GetOuter()->GetName() );
				}
	if( NumDuplicates )
		appErrorf( TEXT("Actor list contains multiple entries (%d). See log file for details. Use clean command to fix."), NumDuplicates, GLevel->GetOuter()->GetName() );
#endif

	// Init collision.
	GLevel->SetActorCollision( 1 );

	// Setup zone distance table for sound damping. Fast enough: Approx 3 msec.
	guard(SetupZoneTable);
	QWORD OldConvConn[64];
	QWORD ConvConn[64];
	for( INT i=0; i<64; i++ )
	{
		for( INT j=0; j<64; j++ )
		{
			OldConvConn[i] = GLevel->Model->Zones[i].Connectivity;
			if( i == j )
				GLevel->ZoneDist[i][j] = 0;
			else
				GLevel->ZoneDist[i][j] = 255;
		}
	}
	for( INT i=1; i<64; i++ )
	{
		for( INT j=0; j<64; j++ )
			for( INT k=0; k<64; k++ )
				if( (GLevel->ZoneDist[j][k] > i) && ((OldConvConn[j] & ((QWORD)1 << k)) != 0) )
					GLevel->ZoneDist[j][k] = i;
		for( INT j=0; j<64; j++ )
			ConvConn[j] = 0;
		for( INT j=0; j<64; j++ )
			for( INT k=0; k<64; k++ )
				if( (OldConvConn[j] & ((QWORD)1 << k)) != 0 )
					ConvConn[j] = ConvConn[j] | OldConvConn[k];
		for( INT j=0; j<64; j++ )
			OldConvConn[j] = ConvConn[j];
	}
	unguard;

	// Update the LevelInfo's time.
	GLevel->UpdateTime(Info);

	// Init the game info.
	TCHAR Options[1024]=TEXT("");
	TCHAR GameClassName[256]=TEXT("");
	FString Error=TEXT("");
	guard(InitGameInfo);
	for( INT i=0; i<URL.Op.Num(); i++ )
	{
		appStrncat( Options, TEXT("?"), ARRAY_COUNT(Options) );
		appStrncat( Options, *URL.Op(i), ARRAY_COUNT(Options) );
		Parse( *URL.Op(i), TEXT("GAME="), GameClassName, ARRAY_COUNT(GameClassName) );
	}
	if( GLevel->IsServer() && !Info->Game )
	{
		// Get the GameInfo class.
		UClass* GameClass=NULL;
		if ( GameClassName[0] )
			GameClass = StaticLoadClass( AGameInfo::StaticClass(), NULL, GameClassName, NULL, LOAD_NoFail, PackageMap );
		if( !GameClass && Info->DefaultGameType.Len() > 0 )
			GameClass = StaticLoadClass( AGameInfo::StaticClass(), NULL, *(Info->DefaultGameType), NULL, LOAD_NoFail, PackageMap );
		if( !GameClass && appStricmp(GLevel->GetOuter()->GetName(),TEXT("Entry"))==0 )
			GameClass = AGameInfo::StaticClass();
		if( !GameClass ) 
			GameClass = StaticLoadClass( AGameInfo::StaticClass(), NULL, Client ? TEXT("ini:Engine.Engine.DefaultGame") : TEXT("ini:Engine.Engine.DefaultServerGame"), NULL, LOAD_NoFail, PackageMap );
        if ( !GameClass ) 
			GameClass = AGameInfo::StaticClass();

		// Spawn the GameInfo.
		debugf( NAME_Log, TEXT("Game class is '%s'"), GameClass->GetName() );
		Info->Game = (AGameInfo*)GLevel->SpawnActor( GameClass );
		check(Info->Game!=NULL);
	}
	unguard;

	// Listen for clients.
	guard(Listen);
	if( !Client || URL.HasOption(TEXT("Listen")) )
	{
		if( GPendingLevel )
		{
			guard(CancelPendingForListen);
			check(!Pending);
			delete GPendingLevel;
			GPendingLevel = NULL;
			unguard;
		}
		FString Error;
		if( !GLevel->Listen( Error ) )
			appErrorf( LocalizeError(TEXT("ServerListen"),TEXT("Engine")), *Error );
	}
	unguard;

	// Init detail.
#if U2_RETAIL
	Info->bHighDetailMode = 1;
	if(Client && Client->Viewports.Num() && Client->Viewports(0)->RenDev && !Client->Viewports(0)->RenDev->HighDetailActors)
		Info->bHighDetailMode = 0;
#else
	Info->DetailMode = DM_SuperHigh;
	if(Client && Client->Viewports.Num() && Client->Viewports(0)->RenDev)
	{
		if(Client->Viewports(0)->RenDev->SuperHighDetailActors)
			Info->DetailMode = DM_SuperHigh;
		else if(Client->Viewports(0)->RenDev->HighDetailActors)
			Info->DetailMode = DM_High;
		else
			Info->DetailMode = DM_Low;
	}

	// Clear any existing stat graphs.
	if(GStatGraph)
		GStatGraph->Reset();
#endif

	// Init level gameplay info.
	guard(BeginPlay);
	GLevel->iFirstDynamicActor = 0;
	if( !Info->bBegunPlay )
	{

		// fix up level problems
		FixUpLevel();

		// Check that paths are valid: the level's stamp against the one this build asks for.
#if U2_RETAIL
		if( Info->NavigationPointList && Info->PathsRebuiltStamp < Info->RequiredPathsRebuiltStamp )
		{
			FString MapName = URL.String().Mid( 0, URL.String().InStr(TEXT("?")) );
			if( MapName.Caps().Mid(0,4)!=TEXT("AUTO") || Info->PathsRebuiltStamp!=0 )
			{
				if( Info->NavigationPointList )
				{
					TCHAR Message[256]=TEXT("");
					if( Info->PathsRebuiltStamp==0 )
						appSprintf( Message, TEXT("Warning: Paths in '%s' should be rebuilt (level changed)!"), *MapName );
					else
						appSprintf( Message, TEXT("Error: Paths in '%s' must be rebuilt (build changed)!"), *MapName );
					debugf( TEXT("%s"), Message );

					// (The stock code makes the config property here, each time.)
					new(GetClass(),TEXT("IgnorePaths"),RF_Public)UIntProperty(CPP_PROPERTY(IgnorePaths),TEXT("Settings"),CPF_Config);
					if( IgnorePaths==0 )
					{
						appMsgf( 3, TEXT("%s Press OK to exit."), Message );
						exit(1);
					}
					else if( IgnorePaths==1 )
						appMsgf( 3, TEXT("%s Press OK to continue."), Message );
				}
			}
		}

		// Lock the level.
#if U2_RETAIL
		// The stock separator: event NAME_None, a line feed on each side (stock 0x103927c5).
		GLog->Logf( NAME_None, TEXT("\n-------------------------------------------------------------------------------\n") );
#else
		debugf( NAME_Log, TEXT("|-------------------------------------------------------------------------------") );
#endif
#endif
		debugf( NAME_Log, TEXT("Bringing %s up for play (%i)..."), GLevel->GetFullName(), appRound(GetMaxTickRate()) );
#if !U2_RETAIL
		GLevel->FinishedPrecaching = 0;
#endif
		GLevel->TimeSeconds = 0;
		GLevel->GetLevelInfo()->TimeSeconds = 0;
		GLevel->GetLevelInfo()->GetDefaultPhysicsVolume()->bNoDelete = true;

		// The level's settings of sound range and clipping planes.
#if U2_RETAIL
		GAudioMaxRadiusMultiplier	= GLevel->GetLevelInfo()->AudioMaxRadiusMultiplier;
		NEAR_CLIPPING_PLANE			= GLevel->GetLevelInfo()->NearClippingPlane;
		FAR_CLIPPING_PLANE			= GLevel->GetLevelInfo()->FarClippingPlane;
#endif

		// Kill off actors that aren't interesting to the client.
		if( !GLevel->IsServer() )
		{
			for( INT i=0; i<GLevel->Actors.Num(); i++ )
			{
				AActor* Actor = GLevel->Actors(i);
				if( Actor )
				{
					if( Actor->bStatic || Actor->bNoDelete )
						Exchange( Actor->Role, Actor->RemoteRole );
					else
						GLevel->DestroyActor( Actor );
				}
			}
		}

		// Init touching actors & clear LastRenderTime
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) )
			{
				GLevel->Actors(i)->LastRenderTime = 0.f;
				GLevel->Actors(i)->Touching.Empty();
				GLevel->Actors(i)->PhysicsVolume = GLevel->GetLevelInfo()->GetDefaultPhysicsVolume();
			}


		// Init scripting.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) )
				GLevel->Actors(i)->InitExecution();

		// Enable actor script calls.
		Info->bBegunPlay = 1;
		Info->bStartup = 1;

		// Init the game.
		if( Info->Game )
			Info->Game->eventInitGame( Options, Error );

		// Send PreBeginPlay.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
				GLevel->Actors(i)->eventPreBeginPlay();

		// Set BeginPlay.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
				GLevel->Actors(i)->eventBeginPlay();

		// Set zones.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
				GLevel->Actors(i)->SetZone( 1, 1 );

		// set appropriate volumes for each actor
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
				GLevel->Actors(i)->SetVolumes();

		// Post begin play.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
			{
				GLevel->Actors(i)->eventPostBeginPlay();

				if(GLevel->Actors(i))
					GLevel->Actors(i)->PostBeginPlay();
			}

		// Begin scripting.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
#if !U2_RETAIL
				GLevel->Actors(i)->eventPostNetBeginPlay();

		// Begin scripting.
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
			if( GLevel->Actors(i) && !GLevel->Actors(i)->bScriptInitialized )
#endif
				GLevel->Actors(i)->eventSetInitialState();

		// Find bases
		for( INT i=0; i<GLevel->Actors.Num(); i++ )
		{
			if( GLevel->Actors(i) ) 
			{
				if ( GLevel->Actors(i)->AttachTag != NAME_None )
				{
					//find actor to attach self onto: by tag, then by name
					for( INT j=0; j<GLevel->Actors.Num(); j++ )
					{
#if U2_RETAIL
						if( GLevel->Actors(j) && GLevel->Actors(j)->Tag == GLevel->Actors(i)->AttachTag )
						{
							GLevel->Actors(i)->SetBase(GLevel->Actors(j), FVector(0,0,1), 0);
							break;
						}
					}
					if( !GLevel->Actors(i)->Base )
					{
						for( INT j=0; j<GLevel->Actors.Num(); j++ )
						{
							if( GLevel->Actors(j) && GLevel->Actors(j)->GetName() == *GLevel->Actors(i)->AttachTag )
#else
						if( GLevel->Actors(j) 
							&& ((GLevel->Actors(j)->Tag == GLevel->Actors(i)->AttachTag) || (GLevel->Actors(j)->GetFName() == GLevel->Actors(i)->AttachTag))  )
#endif
							{
								GLevel->Actors(i)->SetBase(GLevel->Actors(j), FVector(0,0,1), 0);
								break;
							}
						}
					}
#if U2_RETAIL
				}
				else if( !GLevel->Actors(i)->Base && GLevel->Actors(i)->bCollideWorld
				 &&	(GLevel->Actors(i)->IsA(ADecoration::StaticClass()) || GLevel->Actors(i)->IsA(APickup::StaticClass()) || GLevel->Actors(i)->IsA(APawn::StaticClass()))
#else
				else if( GLevel->Actors(i)->bCollideWorld && GLevel->Actors(i)->bShouldBaseAtStartup
#endif
				 &&	((GLevel->Actors(i)->Physics == PHYS_None) || (GLevel->Actors(i)->Physics == PHYS_Rotating)) )
				{
					 GLevel->Actors(i)->FindBase();
				}
			}
		}

		// The master map of what the server replicates.
#if U2_RETAIL
		if( !Client || URL.HasOption(TEXT("Listen")) )
			BuildServerMasterMap( GLevel->NetDriver, GLevel );
#else
		for( INT i=0; i<GLevel->Actors.Num(); i++ ) 
		{
			if(GLevel->Actors(i))
			{
#ifdef WITH_KARMA
				AActor* actor = GLevel->Actors(i);

				if(actor->Physics != PHYS_Karma || !actor->KParams || !actor->KParams->IsA(UKarmaParams::StaticClass()))
					continue;

				UKarmaParams* kparams = Cast<UKarmaParams>(actor->KParams);

				// If running below HighDetailPhysics, turn off karma dynamics for actors with bHighDetailOnly set true.
				if(	GLevel->GetLevelInfo()->PhysicsDetailLevel < PDL_High && kparams->bHighDetailOnly )
					KTermActorDynamics(actor);

				// If dedicated server, turn off karma for actors with bHighDetailOnly or bClientsOnly
				if(	GLevel->GetLevelInfo()->NetMode == NM_DedicatedServer && (kparams->bHighDetailOnly || kparams->bClientOnly) )					
					KTermActorDynamics(actor);
#endif
			}
		}
#endif

		Info->bStartup = 0;
	}
	else GLevel->TimeSeconds = GLevel->GetLevelInfo()->TimeSeconds;
	unguard;

	// Rearrange actors: static first, then others.
	guard(Rearrange);
	TArray<AActor*> Actors;
	Actors.AddItem(GLevel->Actors(0));
	Actors.AddItem(GLevel->Actors(1));
	for( INT i=2; i<GLevel->Actors.Num(); i++ )
		if( GLevel->Actors(i) && GLevel->Actors(i)->bStatic && !GLevel->Actors(i)->bAlwaysRelevant )
			Actors.AddItem( GLevel->Actors(i) );
	GLevel->iFirstNetRelevantActor=Actors.Num();
	for( INT i=2; i<GLevel->Actors.Num(); i++ )
		if( GLevel->Actors(i) && GLevel->Actors(i)->bStatic && GLevel->Actors(i)->bAlwaysRelevant )
			Actors.AddItem( GLevel->Actors(i) );
	GLevel->iFirstDynamicActor=Actors.Num();
	for( INT i=2; i<GLevel->Actors.Num(); i++ )
		if( GLevel->Actors(i) && !GLevel->Actors(i)->bStatic )
			Actors.AddItem( GLevel->Actors(i) );
	GLevel->Actors.Empty();
	GLevel->Actors.Add( Actors.Num() );
	for( INT i=0; i<Actors.Num(); i++ )
		GLevel->Actors(i) = Actors(i);
	unguard;

	// Cleanup profiling.
#if U2_RETAIL
	guard(CleanupProfiling);
	for( TObjectIterator<UFunction> It; It; ++It )
		It->Calls = It->Cycles=0;
	GTicks=1;
	unguard;
#else
#if USCRIPT_PROFILE
	guard(CleanupProfiling);
	for( TObjectIterator<UFunction> It; It; ++It )
		It->Calls = It->Cycles=0;
	GTicks=1;
	unguard;
#endif
#endif

	// Client init.
	guard(ClientInit);
	if( Client )
	{
		// Match Viewports to actors.
		MatchViewportsToActors( Client, GLevel->IsServer() ? GLevel : GEntry, URL );

		// Set up audio.
		if( Audio )
			Audio->SetViewport( Audio->GetViewport() );

		// Reset viewports.
		for( INT i=0; i<Client->Viewports.Num(); i++ )
		{
			UViewport* Viewport = Client->Viewports(i);
			Viewport->Input->ResetInput();
			if( Viewport->RenDev )
				Viewport->RenDev->Flush(Viewport);
		}
	}
	unguard;

	// Reset console.
	if( Client && Client->Viewports.Num() && Client->Viewports(0)->Console )
#if U2_RETAIL
	{
#endif
		Client->Viewports(0)->Console->LevelBegin();
#if U2_RETAIL
		GLevel->GetLevelInfo()->Game->eventNotifyHack();
	}

	// Init detail.
	GLevel->DetailChange( Info->bHighDetailMode );
#else
	GLevel->DetailChange( (EDetailMode)Info->DetailMode );
#endif

	// Remember the URL.
	guard(RememberURL);
#if U2_RETAIL
	if( !URL.GetOption(TEXT("load"),NULL) )
		LastURL = GLevel->URL;
	else
#endif
		LastURL = URL;
	unguard;

	// Remember DefaultPlayer options.
	if( GIsClient )
	{
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Name" ), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Team" ), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Class"), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Skin" ), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Face" ), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("Voice" ), TEXT("User") );
		URL.SaveURLConfig( TEXT("DefaultPlayer"), TEXT("OverrideClass" ), TEXT("User") );
	}
#if !U2_RETAIL
#ifdef WITH_KARMA
	// Pre-allocate pool of KarmaTriListData structs
	// Don't bother if bKNoInit is false
	ALevelInfo* lInfo = GLevel->GetLevelInfo();
	if(!lInfo->bKNoInit)
	{
		for(INT i=0; i<lInfo->MaxRagdolls; i++)
		{
			KarmaTriListData* list = (KarmaTriListData*)appMalloc(sizeof(KarmaTriListData), TEXT("RAGDOLL TRILIST"));
			KarmaTriListDataInit(list);
			GLevel->TriListPool.AddItem(list);
		}
	}
#endif
#endif

#if U2_RETAIL
	// Stock 0x103935f1 (the end of LoadMap, 0x10390f00): the game is told the level change is over (U2's game
	// infos start the level's DirectMusic script there).
	GLevel->GetLevelInfo()->Game->eventNotifyLevelChangeEnd();
#endif

	// Successfully started local level.
	return GLevel;
	unguard;
}

/*-----------------------------------------------------------------------------
	Game Viewport functions.
-----------------------------------------------------------------------------*/

//
// Draw a global view.
//
#if !U2_RETAIL
// (CE Engine.dll 0x104176f0)
#endif
void UGameEngine::Draw( UViewport* Viewport, UBOOL Blit, BYTE* HitData, INT* HitSize )
{
	guard(UGameEngine::Draw);

	// (The retail game's Draw: stock 0x1038ed60.)

	// If not up and running yet, don't draw.
	if(!GIsRunning)
		return;
#if !U2_RETAIL
	clock(GStats.DWORDStats( GEngineStats.STATS_Frame_RenderCycles ));
#endif

	// Determine the camera actor, location and rotation.
	AActor*		CameraActor		= Viewport->Actor;
	FVector		CameraLocation	= CameraActor->Location;
	FRotator	CameraRotation	= CameraActor->Rotation;

	Viewport->Actor->eventPlayerCalcView(CameraActor,CameraLocation,CameraRotation);
#if !U2_RETAIL
	if(!CameraActor)
	{
		debugf(TEXT("Warning: NULL CameraActor returned from PlayerCalcView for %s"),Viewport->Actor->GetPathName());
		CameraActor = Viewport->Actor;
	}

	if(Viewport->Actor->XLevel != GLevel)
		return;
#endif

	// Render the level.
	UpdateConnectingMessage();

	BYTE SavedAction = Viewport->Actor->Level->LevelAction;

#if U2_RETAIL
	if( Viewport->RenDev->PrecacheOnFlip && !Viewport->bSuspendPrecaching )
#else
	if( Viewport->RenDev->PrecacheOnFlip ) // && !Viewport->Actor->Level->bNeverPrecache )
		Viewport->Actor->Level->LevelAction = LEVACT_Precaching;

	// Present the last frame.
	if( Viewport->PendingFrame && (!(Viewport->RenDev->PrecacheOnFlip) )  )  // && (!Viewport->Actor->Level->bNeverPrecache) )
			Viewport->Present();

	// Precache now if desired.
	if( Viewport->RenDev->PrecacheOnFlip )//&& !Viewport->Actor->Level->bNeverPrecache )
#endif
	{
		// Show the precaching message while it happens, without the sounds of the level before.
#if U2_RETAIL
		if( Audio )
			Audio->Exec( TEXT("STOPSOUNDS") );
		Viewport->Actor->Level->LevelAction = LEVACT_Precaching;
		UpdateProgress();
	}

	// Present the last frame.
	if( FramePresentPending )
	{
		clock(Stats->Render_PresentCycles);
		Viewport->Present();
		unclock(Stats->Render_PresentCycles);
		FramePresentPending = 0;
	}

	if( Viewport->RenDev->PrecacheOnFlip && !Viewport->bSuspendPrecaching )
	{
#else
		debugf(TEXT("Precaching: %s"), Viewport->Actor->Level->GetPathName() );
#endif
		// Precache now.
		Viewport->RenDev->PrecacheOnFlip = 0;
#if U2_RETAIL
		if( !Viewport->Actor->Level->bNeverPrecache )
		{
#else
		Viewport->Actor->Level->eventFillPrecacheMaterialsArray();
		Viewport->Actor->Level->eventFillPrecacheStaticMeshesArray();
#endif
			Viewport->Precaching = 1;
#if !U2_RETAIL
		DOUBLE StartTime = appSeconds();
#endif

			// The level's geometry, as seen from the player.
			if(Viewport->Lock(HitData,HitSize))
			{
#if U2_RETAIL
				FPlayerSceneNode	SceneNode(Viewport,CameraActor,CameraLocation,CameraRotation,ufrontEffectiveFov(Viewport->Actor->FovAngle,Viewport->SizeX,Viewport->SizeY));
#else
			FPlayerSceneNode	SceneNode(Viewport,&Viewport->RenderTarget,CameraActor,CameraLocation,CameraRotation,ufrontEffectiveFov(Viewport->Actor->FovAngle,Viewport->SizeX,Viewport->SizeY));

			Viewport->LodSceneNode = &SceneNode;
#endif
				Viewport->RI->SetPrecacheMode( PRECACHE_VertexBuffers );
				SceneNode.Render(Viewport->RI);
#if !U2_RETAIL
			for( INT i=0; i<Viewport->Actor->Level->PrecacheStaticMeshes.Num(); i++ )
			{
				// Set vertex and index buffers.
				UStaticMesh*	StaticMesh = Viewport->Actor->Level->PrecacheStaticMeshes(i);
				if( !StaticMesh )
					continue;

				FVertexStream*	VertexStreams[9] = { &StaticMesh->VertexStream };
				INT				NumVertexStreams = 1;

				if( !StaticMesh->VertexStream.Vertices.Num() )
					continue;

				if( StaticMesh->UseVertexColor )
				{
					if( StaticMesh->ColorStream.Colors.Num() )
						VertexStreams[NumVertexStreams++] = &StaticMesh->ColorStream;
				}
				else
				{
					if( StaticMesh->AlphaStream.Colors.Num() )
						VertexStreams[NumVertexStreams++] = &StaticMesh->AlphaStream;
				}

				for(INT UVIndex=0; UVIndex<StaticMesh->UVStreams.Num(); UVIndex++ )
					VertexStreams[NumVertexStreams++] = &StaticMesh->UVStreams(UVIndex);

				if(StaticMesh->TBStream.TBs.Num() > 0)
					VertexStreams[NumVertexStreams++] = &StaticMesh->TBStream;

				Viewport->RI->SetVertexStreams(VS_FixedFunction,VertexStreams,NumVertexStreams);
				Viewport->RI->SetIndexBuffer(&StaticMesh->IndexBuffer,0);

				for( INT MatIndex=0; MatIndex<StaticMesh->Materials.Num(); MatIndex++ )		
					Viewport->Actor->Level->PrecacheMaterials.AddItem( StaticMesh->Materials(MatIndex).Material );
			}
			Viewport->Actor->Level->PrecacheStaticMeshes.Empty();

			Viewport->LodSceneNode = NULL;
#endif
				Viewport->Unlock();
			}

			// Every material that is loaded, drawn once.
#if U2_RETAIL
			Viewport->RI->SetPrecacheMode( PRECACHE_All );
#else
		debugf(TEXT("Finished precaching geometry in %5.3f seconds"), (FLOAT) (appSeconds() - StartTime));
		StartTime = appSeconds();
#endif
			if(Viewport->Lock(HitData,HitSize))
			{
#if U2_RETAIL
				for( TObjectIterator<UShadowBitmapMaterial> It; It; ++It )
					FCanvasUtil(Viewport,Viewport->RI).DrawTile(0,0,1,1,0,0,1,1,1,*It,FColor(255,255,255,255));

				for( TObjectIterator<UMaterial> It; It; ++It )
					if( !It->IsIn(UObject::GetTransientPackage()) )
						FCanvasUtil(Viewport,Viewport->RI).DrawTile(0,0,1,1,0,0,1,1,1,*It,FColor(255,255,255,255));
#else
			FPlayerSceneNode SceneNode(Viewport,&Viewport->RenderTarget,CameraActor,CameraLocation,CameraRotation,ufrontEffectiveFov(Viewport->Actor->FovAngle,Viewport->SizeX,Viewport->SizeY));

			Viewport->LodSceneNode = &SceneNode;
			Viewport->RI->SetPrecacheMode( PRECACHE_All );
			SceneNode.Render(Viewport->RI);

			// Precache dynamic materials (e.g. player skins).
			for( INT i=0; i<Viewport->Actor->Level->PrecacheMaterials.Num(); i++ )
				Viewport->RI->SetMaterial( Viewport->Actor->Level->PrecacheMaterials(i) );
			Viewport->Actor->Level->PrecacheMaterials.Empty();

			Viewport->LodSceneNode = NULL;
#endif

				Viewport->Unlock();
			}
#if !U2_RETAIL
		debugf(TEXT("Finished precaching textures in %5.3f seconds"), (FLOAT) (appSeconds() - StartTime));
#endif

			Viewport->Precaching = 0;
#if U2_RETAIL
			FramePresentPending = 0;
		}
#else
		Viewport->PendingFrame	= 0;

		Viewport->Actor->GetLevel()->FinishedPrecaching = 1;
#endif
	}
	else if(Viewport->Lock(HitData,HitSize))
	{
#if U2_RETAIL
		// AutoFOV: the view is drawn with the FOV widened for the viewport's aspect; the player's FovAngle stays.
		FPlayerSceneNode	SceneNode(Viewport,CameraActor,CameraLocation,CameraRotation,ufrontEffectiveFov(Viewport->Actor->FovAngle,Viewport->SizeX,Viewport->SizeY,1));
#else
		if( Viewport->Actor->UseFixedVisibility )
		{
			FMatrix& WorldToCamera = Viewport->Actor->RenderWorldToCamera;
			WorldToCamera = FTranslationMatrix(-CameraLocation);

			if(!Viewport->IsOrtho())
				WorldToCamera = WorldToCamera * FInverseRotationMatrix(CameraRotation);

			if(Viewport->Actor->RendMap == REN_OrthXY)
				WorldToCamera = WorldToCamera * FMatrix(
											FPlane(Viewport->ScaleX,	0,					0,					0),
											FPlane(0,					-Viewport->ScaleY,	0,					0),
											FPlane(0,					0,					-1,					0),
											FPlane(0,					0,					-CameraLocation.Z,	1));
			else if(Viewport->Actor->RendMap == REN_OrthXZ)
				WorldToCamera = WorldToCamera * FMatrix(
											FPlane(Viewport->ScaleX,	0,					0,					0),
											FPlane(0,					0,					-1,					0),
											FPlane(0,					Viewport->ScaleY,	0,					0),
											FPlane(0,					0,					-CameraLocation.Y,	1));
			else if(Viewport->Actor->RendMap == REN_OrthYZ)
				WorldToCamera = WorldToCamera * FMatrix(
											FPlane(0,					0,					1,					0),
											FPlane(Viewport->ScaleX,	0,					0,					0),
											FPlane(0,					Viewport->ScaleY,	0,					0),
											FPlane(0,					0,					CameraLocation.X,	1));
			else
				WorldToCamera = WorldToCamera * FMatrix(
											FPlane(0,					0,					1,	0),
											FPlane(Viewport->ScaleX,	0,					0,	0),
											FPlane(0,					Viewport->ScaleY,	0,	0),
											FPlane(0,					0,					0,	1));

			CameraLocation = Viewport->Actor->FixedLocation;
			CameraRotation = Viewport->Actor->FixedRotation;

			Viewport->RI->Clear();
		}

		// AutoFOV: the view is drawn with the FOV widened for the viewport's aspect; the player's FovAngle stays.
		FPlayerSceneNode	SceneNode(Viewport,&Viewport->RenderTarget,CameraActor,CameraLocation,CameraRotation,ufrontEffectiveFov(Viewport->Actor->FovAngle,Viewport->SizeX,Viewport->SizeY,1));
	
		Viewport->LodSceneNode = &SceneNode;
#endif

		Viewport->RI->Clear(0,FColor(0,0,0),1,1.0f,1,~DEPTH_COMPLEXITY_MASK(Viewport));

		// Update level audio.
		if(Audio)
		{
#if U2_RETAIL
			clock(GLevel->AudioTickCycles);
#else
			clock(GStats.DWORDStats(GEngineStats.STATS_Game_AudioTickCycles));
#endif
			Audio->Update(&SceneNode);
#if U2_RETAIL
			unclock(GLevel->AudioTickCycles);
#else
			unclock(GStats.DWORDStats(GEngineStats.STATS_Game_AudioTickCycles));
#endif
		}
#if !U2_RETAIL
		// Actors destroyed while the scene is drawn are destroyed after it (ULevel::PostRender).
		check(!(GUglyHackFlags & 64));
		GUglyHackFlags |= 64;
		SceneNode.Render(Viewport->RI);
		GUglyHackFlags &= ~64;
		Viewport->Actor->GetLevel()->PostRender();

		if ( Viewport->Canvas->pCanvasUtil )
            Viewport->Canvas->pCanvasUtil->Flush();

		Viewport->Precaching = 1;

		// Precache "dynamic" static meshes (e.g. weapon effects).
		for( INT i=0; i<Viewport->Actor->Level->PrecacheStaticMeshes.Num(); i++ )
		{
			// Set vertex and index buffers.
			UStaticMesh*	StaticMesh = Viewport->Actor->Level->PrecacheStaticMeshes(i);
			if( !StaticMesh )
				continue;

			FVertexStream*	VertexStreams[9] = { &StaticMesh->VertexStream };
			INT				NumVertexStreams = 1;

			if( !StaticMesh->VertexStream.Vertices.Num() )
				continue;

			if( StaticMesh->UseVertexColor )
			{
				if( StaticMesh->ColorStream.Colors.Num() )
					VertexStreams[NumVertexStreams++] = &StaticMesh->ColorStream;
			}
			else
			{
				if( StaticMesh->AlphaStream.Colors.Num() )
					VertexStreams[NumVertexStreams++] = &StaticMesh->AlphaStream;
			}

			for(INT UVIndex = 0;UVIndex < StaticMesh->UVStreams.Num();UVIndex++)
				VertexStreams[NumVertexStreams++] = &StaticMesh->UVStreams(UVIndex);

			if(StaticMesh->TBStream.TBs.Num())
				VertexStreams[NumVertexStreams++] = &StaticMesh->TBStream;

			Viewport->RI->SetVertexStreams(VS_FixedFunction,VertexStreams,NumVertexStreams);
			Viewport->RI->SetIndexBuffer(&StaticMesh->IndexBuffer,0);

			for( INT MatIndex=0; MatIndex<StaticMesh->Materials.Num(); MatIndex++ )
				Viewport->Actor->Level->PrecacheMaterials.AddItem( StaticMesh->Materials(MatIndex).Material );
		}
		Viewport->Actor->Level->PrecacheStaticMeshes.Empty();

		// Precache dynamic materials (e.g. player skins).
		for( INT i=0; i<Viewport->Actor->Level->PrecacheMaterials.Num(); i++ )
			Viewport->RI->SetMaterial( Viewport->Actor->Level->PrecacheMaterials(i) );
		Viewport->Actor->Level->PrecacheMaterials.Empty();		
#endif

		Viewport->Precaching = 0;
#if U2_RETAIL
		SceneNode.Render(Viewport->RI);

		check(Viewport->Actor==NULL || Viewport->Actor->Pawn==NULL || Viewport->Actor->Pawn->Region.Zone->ZoneBrightness == 255);
#else
		Viewport->LodSceneNode = NULL;
#endif

		Viewport->Unlock();
#if U2_RETAIL
		FramePresentPending = Blit ? 1 : 0;
#else
		Viewport->PendingFrame = Blit ? 1 : 0;
#endif
	}

	Viewport->Actor->Level->LevelAction = SavedAction;
#if !U2_RETAIL
	Viewport->RenDev->RenderMovie(Viewport); // Added by Demiurge Studios (Movie)

	unclock(GStats.DWORDStats( GEngineStats.STATS_Frame_RenderCycles ));
#endif

	unguard;
}

static void ExportTravel( FOutputDevice& Out, AActor* Actor )
{
	guard(ExportTravel);
#if U2_RETAIL	// (stock 0x1038e41e: logged as DevSpam, which the ini suppresses)
	debugf( NAME_DevSpam, TEXT("Exporting travelling actor of class %s"), Actor->GetClass()->GetPathName() );
#else
	debugf( TEXT("Exporting travelling actor of class %s"), Actor->GetClass()->GetPathName() );//!!xyzzy
#endif
	check(Actor);
	if( !Actor->bTravel )
		return;
	Out.Logf( TEXT("Class=%s Name=%s\r\n{\r\n"), Actor->GetClass()->GetPathName(), Actor->GetName() );
	for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(Actor->GetClass()); It; ++It )
	{
		for( INT Index=0; Index<It->ArrayDim; Index++ )
		{
			TCHAR Value[1024];
			if
			(	(It->PropertyFlags & CPF_Travel)
			&&	It->ExportText( Index, Value, (BYTE*)Actor, &Actor->GetClass()->Defaults(0), 0 ) )
			{
				Out.Log( It->GetName() );
				if( It->ArrayDim!=1 )
					Out.Logf( TEXT("[%i]"), Index );
				Out.Log( TEXT("=") );
				UObjectProperty* Ref = Cast<UObjectProperty>( *It );
				if( Ref && Ref->PropertyClass->IsChildOf(AActor::StaticClass()) )
				{
					UObject* Obj = *(UObject**)( (BYTE*)Actor + It->Offset + Index*It->ElementSize );
					Out.Logf( TEXT("%s\r\n"), Obj ? Obj->GetName() : TEXT("None") );
				}
				Out.Logf( TEXT("%s\r\n"), Value );
			}
		}
	}
	Out.Logf( TEXT("}\r\n") );
	unguard;
}

//
// Jumping viewport.
//
void UGameEngine::SetClientTravel( UPlayer* Player, const TCHAR* NextURL, UBOOL bItems, ETravelType TravelType )
{
	guard(UGameEngine::SetClientTravel);
	check(Player);

	UViewport* Viewport    = CastChecked<UViewport>( Player );
	Viewport->TravelURL    = NextURL;
	Viewport->TravelType   = TravelType;
	Viewport->bTravelItems = bItems;

	unguard;
}

/*-----------------------------------------------------------------------------
	Tick.
-----------------------------------------------------------------------------*/

//
// Get tick rate limitor.
//
FLOAT UGameEngine::GetMaxTickRate()
{
	guard(UGameEngine::GetMaxTickRate);
	// (Stock 0x1038d8a0.)
	static UBOOL LanPlay = ParseParam(appCmdLine(),TEXT("lanplay"));
#if !U2_RETAIL
	if( GLevel && GLevel->DemoRecDriver && !GLevel->DemoRecDriver->ServerConnection && GLevel->NetDriver && !GIsClient )
	{
		// We're a dedicated server recording a demo, use the high framerate demo tick.
		return Clamp( LanPlay ? GLevel->DemoRecDriver->LanServerMaxTickRate : GLevel->DemoRecDriver->NetServerMaxTickRate, 20, 60 );
	}
	else
#endif
	if( GLevel && GLevel->NetDriver && !GIsClient )
	{
		// We're a dedicated server, use the LAN or Net tick rate.
		return Clamp( LanPlay ? GLevel->NetDriver->LanServerMaxTickRate : GLevel->NetDriver->NetServerMaxTickRate, 10, 120 );
	}
#if U2_RETAIL
	else if( GLevel && GLevel->NetDriver && GLevel->NetDriver->ServerConnection )
#else
	else
	if( GLevel && GLevel->NetDriver && GLevel->NetDriver->ServerConnection && GLevel->GetLevelInfo()->bCapFramerate )
#endif
	{
		// We're a network client: the connection's rate, or the client's own cap when that is lower.
#if U2_RETAIL
		FLOAT Rate = GLevel->NetDriver->ServerConnection->CurrentNetSpeed/64;
		if( Client->MaxClientTickRate>0 && Client->MaxClientTickRate<=Rate )
			return Client->MaxClientTickRate;
		return Rate;
	}
	else if( GLevel && GLevel->DemoRecDriver && !GLevel->DemoRecDriver->ServerConnection )
	{
		// Recording a demo. (The LAN rate is read from the net driver, as in the stock code.)
		return Clamp( LanPlay ? GLevel->NetDriver->LanServerMaxTickRate : GLevel->DemoRecDriver->NetServerMaxTickRate, 10, 120 );
#else
		return ::Min(90.f,GLevel->NetDriver->ServerConnection->CurrentNetSpeed/GLevel->GetLevelInfo()->MoveRepSize);
#endif
	}
	else
		return 0;
	unguard;
}

//
// @@Cheat Protection - Check a given GUID/MD5 against the PackageValidation database and return if it's ok
//

// Exec variables of the tick (stock: "FastForward" at 0x10640358, "GolemFlushTimeSeconds" at 0x105c92bc).
#if U2_RETAIL
EXECVAR( UBOOL, FastForward, 0 );
EXECVAR( FLOAT, GolemFlushTimeSeconds, 120.0f );
#else
UBOOL UGameEngine::ValidatePackage(const TCHAR* GUID, const TCHAR* MD5)
{
	guard(UGameEngine::ValidatePackage);

	UPackageCheckInfo *Info;
	
	TCHAR Decrypt[33];
	INT O,I=0;

	for (O=16;O<32;O++)
		Decrypt[O] = GUID[I++];

	for (O=8;O<16;O++)
		Decrypt[O] = GUID[I++];

	for (O=0;O<8;O++)
		Decrypt[O] = GUID[I++];

	Decrypt[32]=0x00;
	
	for (INT i=0;i<PackageValidation.Num();i++)
	{
		Info = PackageValidation(i);

		if ( !appStricmp(Decrypt,*Info->PackageID) )
		{
			for (INT j=0;j<Info->AllowedIDs.Num();j++)
			{
				if ( !appStricmp(MD5,*Info->AllowedIDs(j)) )
				{
					return 0;
				}
			}
			break;
			return 1;
		}
	}
	
	return 2;

	unguard;
}

//
// @@Cheat Protection - check all loaded packages against the package map in GPendingLevel.  If they are not allowed, try to clean
// them up
//

UBOOL UGameEngine::CheckForRogues()
{

	guard(UGameEngine::CheckForRogues);

	// Check to see if any "Non-Approved" packages are laying around

	TArray<UObject*> ObjLoaders = UObject::GetLoaderList(); 

	UPackageMap* ServerPackageMap = NULL;

	if( GLevel )
		ServerPackageMap = GLevel->NetDriver->ServerConnection->PackageMap;

	UBOOL bNeedsGC=false;	// By default, we don't need collection
	UBOOL bRemovePackage;
	for( INT i=0; i<ObjLoaders.Num(); i++ )
	{

		ULinker* Linker = CastChecked<ULinker>( ObjLoaders(i) );

		if ( Linker->LinksToCode() )
		{
			bRemovePackage = true;

			for( TArray<FPackageInfo>::TIterator It(ServerPackageMap->List); It; ++It )
			{
				if (Linker->Summary.Guid == It->Guid)
				{
					bRemovePackage = false;
					break;
				}
			}
		}
		else
			bRemovePackage=false;

		if (bRemovePackage)
		{
			debugf(TEXT("There is a need to remove %s"),Linker->LinkerRoot->GetName());
			bNeedsGC = true;
		}
	}

	return bNeedsGC;
	unguard;

}

// 
// @@Cheat Protection - Grab all of the client's MD5's and add them to the list.
//

void UGameEngine::AuthorizeClient(ULevel* Level)
{

	guard(UGameEngine::AuthorizeClient);

	if( !Level->NetDriver )
		return;

	// Check to see if any "Non-Approved" packages are laying around

	TArray<UObject*> ObjLoaders = UObject::GetLoaderList(); 

	FGuid Tester;
	INT Cnt = 0;

	for( INT i=0; i<ObjLoaders.Num(); i++ )
	{
		ULinker* Linker = CastChecked<ULinker>( ObjLoaders(i) );
		if ( Linker->LinksToCode() )
			Cnt++;
	}

	Level->NetDriver->ServerConnection->Logf( TEXT("CRITOBJCNT %i"),Cnt);

	for( INT i=0; i<ObjLoaders.Num(); i++ )
	{
		ULinker* Linker = CastChecked<ULinker>( ObjLoaders(i) );
		if ( Linker->LinksToCode() )
		{
			Tester = Linker->Summary.Guid;
			Tester.A = Linker->Summary.Guid.C;
			Tester.B = Linker->Summary.Guid.D;
			Tester.C = Linker->Summary.Guid.B;
			Tester.D = Linker->Summary.Guid.A;

			Level->NetDriver->ServerConnection->Logf( TEXT("GAMESTATE %s%s"),Tester.String(),*Linker->QuickMD5());
		}
	}
	unguard;
}

//
//@@Cheat Protection - Figure out the highest revision level of the packages in the database

int UGameEngine::PackageRevisionLevel()
{
	guard(UGameEngine::PackageRevisionLevel);

	INT Best=-1;
	for (INT i=0;i<PackageValidation.Num();i++)
	{
		if (PackageValidation(i)->RevisionLevel > Best)
			Best = PackageValidation(i)->RevisionLevel;
	}
		
	return Best;

	unguard;
}
#endif

#if !U2_RETAIL
// (CE Engine.dll 0x10421df0) A failed connection is reported to the console too.
#endif
void UGameEngine::Tick( FLOAT DeltaSeconds )
{
	guard(UGameEngine::Tick);
	INT LocalTickCycles=0;
	clock(LocalTickCycles);

	// (The retail game's Tick: stock 0x103938f0.)

	// Golem lets go of what was not used for a while.
#if U2_RETAIL
	if( ULegendMesh::StaticWorkspace )
	{
		ULegendMesh::StaticWorkspace->mTime += DeltaSeconds;
		ULegendMesh::StaticWorkspace->GemWorkspaceFlush( GolemFlushTimeSeconds );
	}

	// Fast forward: the game runs in steps of a tenth of a second at least, and nothing is drawn.
	if( FastForward && DeltaSeconds < 0.1f )
		DeltaSeconds = 0.1f;
#else
    if( DeltaSeconds < 0.0f )
        appErrorf(TEXT("Negative delta time!"));
#endif

	GRealDeltaTime = DeltaSeconds;
	GGameDeltaTime = GRealDeltaTime*GLevel->GetLevelInfo()->TimeDilation;

	// If all viewports closed, time to exit.
	if( Client && Client->Viewports.Num()==0 )
	{
		debugf( TEXT("All Windows Closed") );
		appRequestExit( 0 );
		return;
	}

	// If game is paused, release the cursor.
	static UBOOL WasPaused=1;
	if
	(	Client
	&&	Client->Viewports.Num()==1
	&&	GLevel
	&&	!Client->Viewports(0)->IsFullscreen() )
	{
		UBOOL IsPaused
		=	GLevel->IsPaused()
		||	Client->Viewports(0)->bShowWindowsMouse;
		if( IsPaused && !WasPaused )
			Client->Viewports(0)->SetMouseCapture( 0, 0, 0 );
		else if( WasPaused && !IsPaused && Client->CaptureMouse )
			Client->Viewports(0)->SetMouseCapture( 1, 1, 1 );
		WasPaused = IsPaused;
	}
	else WasPaused=0;

	// Update subsystems.
	UObject::StaticTick();				
	GCache.Tick();

	// Update the level.
	guard(TickLevel);
	GameCycles=0;
	clock(GameCycles);
	if( GLevel )
	{
		// Decide whether to drop high detail because of frame rate
		if ( Client )
		{
#if U2_RETAIL
			GLevel->GetLevelInfo()->bDropDetail = (DeltaSeconds > 1.f/Clamp(Client->MinDesiredFrameRate,1.f,100.f));
			GLevel->GetLevelInfo()->bAggressiveLOD = (DeltaSeconds > 1.f/Clamp(Client->MinDesiredFrameRate - 5.f,1.f,100.f));
#else
			GLevel->GetLevelInfo()->bDropDetail = (DeltaSeconds > 1.f/Clamp(Client->MinDesiredFrameRate,1.f,100.f)) && !GIsBenchmarking;
			GLevel->GetLevelInfo()->bAggressiveLOD = (DeltaSeconds > 1.f/Clamp(Client->MinDesiredFrameRate - 5.f,1.f,100.f)) && !GIsBenchmarking;
#endif
		}

		// The dynamic music's events of the frame.
#if U2_RETAIL
		if( !GLevel->GetLevelInfo()->bPlayersOnly && !GLevel->IsPaused() )
			DMSendEvents( GLevel );
#endif

		// tick the level
		GLevel->Tick( LEVELTICK_All, DeltaSeconds );

		// tick timers using current slomo setting unless playersonly is in effect or paused
		if( !GLevel->GetLevelInfo()->bPlayersOnly && !GLevel->IsPaused() )
#if U2_RETAIL
		{
#endif
			FTimerManager::GetInstance()->Tick( DeltaSeconds*GLevel->GetLevelInfo()->TimeDilation );
#if U2_RETAIL
			GLevel->ShowControllers();
		}
#endif
	}
	if( GEntry && GEntry!=GLevel )
		GEntry->Tick( LEVELTICK_All, DeltaSeconds );
	if( Client && Client->Viewports.Num() && Client->Viewports(0)->Actor->GetLevel()!=GLevel )
		Client->Viewports(0)->Actor->GetLevel()->Tick( LEVELTICK_All, DeltaSeconds );
	unclock(GameCycles);
	unguard;

	// Handle server travelling.
	guard(ServerTravel);
	if( GLevel && GLevel->GetLevelInfo()->NextURL!=TEXT("") )
	{
		if( (GLevel->GetLevelInfo()->NextSwitchCountdown-=DeltaSeconds) <= 0.f )
		{
			// Travel to new level, and exit.
			TMap<FString,FString> TravelInfo;
			if( GLevel->GetLevelInfo()->NextURL==TEXT("?RESTART") )
			{
				TravelInfo = GLevel->TravelInfo;
			}
			else if( GLevel->GetLevelInfo()->bNextItems )
			{
				TravelInfo = GLevel->TravelInfo;
				for( INT i=0; i<GLevel->Actors.Num(); i++ )
				{
					APlayerController* P = Cast<APlayerController>( GLevel->Actors(i) );
					if( P && P->Player && P->Pawn )
					{
						// Export items and self.
						FStringOutputDevice PlayerTravelInfo;
						ExportTravel( PlayerTravelInfo, P->Pawn );
						for( AActor* Inv=P->Pawn->Inventory; Inv; Inv=Inv->Inventory )
							ExportTravel( PlayerTravelInfo, Inv );
						TravelInfo.Set( *P->PlayerReplicationInfo->PlayerName, *PlayerTravelInfo );

						// Prevent local ClientTravel from taking place, since it will happen automatically.
						if( Cast<UViewport>( P->Player ) )
							Cast<UViewport>( P->Player )->TravelURL = TEXT("");
					}
				}
			}
			debugf( TEXT("Server switch level: %s"), *GLevel->GetLevelInfo()->NextURL );
			FString Error;
			Browse( FURL(&LastURL,*GLevel->GetLevelInfo()->NextURL,TRAVEL_Relative), &TravelInfo, Error );
			GLevel->GetLevelInfo()->NextURL = TEXT("");
			return;
		}
	}
	unguard;

	// Handle client travelling.
	guard(ClientTravel);
	if( Client && Client->Viewports.Num() && Client->Viewports(0)->TravelURL!=TEXT("") )
	{
		// Travel to new level, and exit.
		UViewport* Viewport = Client->Viewports( 0 );
		TMap<FString,FString> TravelInfo;

		// Export items.
		if( appStricmp(*Viewport->TravelURL,TEXT("?RESTART"))==0 )
		{
			TravelInfo = GLevel->TravelInfo;
		}
		else if( Viewport->bTravelItems )
		{
			debugf( TEXT("Export travel for: %s"), *Viewport->Actor->PlayerReplicationInfo->PlayerName );
			FStringOutputDevice PlayerTravelInfo;
			ExportTravel( PlayerTravelInfo, Viewport->Actor->Pawn );
			for( AActor* Inv=Viewport->Actor->Pawn->Inventory; Inv; Inv=Inv->Inventory )
				ExportTravel( PlayerTravelInfo, Inv );
			TravelInfo.Set( *Viewport->Actor->PlayerReplicationInfo->PlayerName, *PlayerTravelInfo );
		}
		FString Error;
		Browse( FURL(&LastURL,*Viewport->TravelURL,Viewport->TravelType), &TravelInfo, Error );
		Viewport->TravelURL=TEXT("");

		return;
	}
	unguard;

	// Update the pending level.
	guard(TickPending);
	if( GPendingLevel )
	{
		GPendingLevel->Tick( DeltaSeconds );
		if( GPendingLevel->Error!=TEXT("") )
		{
			// Pending connect failed.
			guard(PendingFailed);
			SetProgress( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")), *GPendingLevel->Error, 4.f );
#if !U2_RETAIL
			FString URLString( *GPendingLevel->URL.String() );
			CastChecked<UConsole>(Client->Viewports(0)->Console)->eventConnectFailure( FString(TEXT("failed")), URLString );
#endif
			debugf( NAME_Log, LocalizeError(TEXT("Pending"),TEXT("Engine")), *GPendingLevel->URL.String(), *GPendingLevel->Error );
			delete GPendingLevel;
			GPendingLevel = NULL;
			unguard;
		}
		else if( GPendingLevel->Success && !GPendingLevel->FilesNeeded && !GPendingLevel->SentJoin )
		{
			// Attempt to load the map.
			FString Error;
			guard(AttemptLoadPending);
			LoadMap( GPendingLevel->URL, GPendingLevel, NULL, Error );
			if( Error!=TEXT("") )
			{
				SetProgress( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")), *Error, 4.f );
#if !U2_RETAIL
				FString URLString( *GPendingLevel->URL.String() );
				CastChecked<UConsole>(Client->Viewports(0)->Console)->eventConnectFailure( FString(TEXT("failed")), URLString );
#endif
			}
			else if( !GPendingLevel->LonePlayer )
			{
#if !U2_RETAIL
				if (bCheatProtection)					
				AuthorizeClient(GLevel);
#endif
				// Show connecting message, cause precaching to occur.
				GLevel->GetLevelInfo()->LevelAction = LEVACT_Connecting;
				GEntry->GetLevelInfo()->LevelAction = LEVACT_Connecting;
				if( Client )
					Client->Tick();

				// Send join.
				GPendingLevel->SendJoin();
				GPendingLevel->NetDriver = NULL;
				GPendingLevel->DemoRecDriver = NULL;
			}
			unguard;

			// Kill the pending level.
			guard(KillPending);
			delete GPendingLevel;
			GPendingLevel = NULL;
			unguard;
		}
	}
	unguard;

	// Render everything.
	guard(ClientTick);
	// (Counted in the member itself: FStats::Render, called while the client draws, takes its own time out of it.)
#if U2_RETAIL
	ClientCycles=0;
	if( Client && !FastForward )
#else
	INT LocalClientCycles=0;
	if( Client )
#endif
	{
#if U2_RETAIL
		clock(ClientCycles);
#else
		clock(LocalClientCycles);
#endif
		Client->Tick();
#if U2_RETAIL
		unclock(ClientCycles);
#else
		unclock(LocalClientCycles);
#endif
	}
#if !U2_RETAIL
	ClientCycles=LocalClientCycles;
#endif
	unguard;

	unclock(LocalTickCycles);
	TickCycles=LocalTickCycles;
	GTicks++;
	unguard;
}

/*-----------------------------------------------------------------------------
	Saving the game.
-----------------------------------------------------------------------------*/

//
// Save the current game state to a file.
//
void UGameEngine::SaveGame( INT Position )
{
	guard(UGameEngine::SaveGame);
	if( !GOriginalServerSaves && (GIsNetClient || (GIsClient && (CastChecked<UPackage>(GLevel->GetOuter())->PackageFlags & PKG_Unsecure))) )
	{
		debugf( NAME_Warning, TEXT("SaveGame: a server's level is not saved") );
		return;
	}

	TCHAR Filename[256];
	GFileManager->MakeDirectory( *GSys->SavePath, 0 );
	appSprintf( Filename, TEXT("%s") PATH_SEPARATOR TEXT("Save%i.usa"), *GSys->SavePath, Position );
	GLevel->GetLevelInfo()->LevelAction=LEVACT_Saving;
	PaintProgress();
	GWarn->BeginSlowTask( LocalizeProgress(TEXT("Saving"),TEXT("Engine")), 1);
	GLevel->CleanupDestroyed( 1 );
#if U2_RETAIL
	// (Stock 0x1038e6d0.) Position 0 is the quick save: the one before it is kept, as position 1, when the new
	// one is written; and a save that fails says so on the console.
	if( Position==0 )
	{
		TCHAR Backup[256];
		appSprintf( Backup, TEXT("%s") PATH_SEPARATOR TEXT("Backup.tmp"), *GSys->SavePath );
		GFileManager->Copy( Backup, Filename, 1, 0, 0, NULL );
	}
	if( !SavePackage( GLevel->GetOuter(), GLevel, 0, Filename, GLog ) )
	{
		if( Client && Client->Viewports.Num() && Client->Viewports(0) && Client->Viewports(0)->Console )
			Client->Viewports(0)->Console->Logf( LocalizeError("SaveWarning",TEXT("Core")), Filename );
	}
	else
	{
		if( Position==0 )
		{
			TCHAR Backup[256], Previous[256];
			appSprintf( Backup, TEXT("%s") PATH_SEPARATOR TEXT("Backup.tmp"), *GSys->SavePath );
			appSprintf( Previous, TEXT("%s") PATH_SEPARATOR TEXT("Save%i.usa"), *GSys->SavePath, 1 );
			GFileManager->Move( Previous, Backup, 1, 0, 0 );
		}

		// Copy the hub stack.
		INT i;
#else
	if( SavePackage( GLevel->GetOuter(), GLevel, 0, Filename, GLog ) )
	{
		// Copy the hub stack.
		INT i;
#endif
		for( i=0; i<GLevel->GetLevelInfo()->HubStackLevel; i++ )
		{
			TCHAR Src[256], Dest[256];
			appSprintf( Src, TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, i );
			appSprintf( Dest, TEXT("%s") PATH_SEPARATOR TEXT("Save%i%i.usa"), *GSys->SavePath, Position, i );
			GFileManager->Copy( Src, Dest );
		}
		while( 1 )
		{
			appSprintf( Filename, TEXT("%s") PATH_SEPARATOR TEXT("Save%i%i.usa"), *GSys->SavePath, Position, i++ );
			if( GFileManager->FileSize(Filename)<=0 )
				break;
			GFileManager->Delete( Filename );
		}
	}
	for( INT i=0; i<GLevel->Actors.Num(); i++ )
		if( Cast<AMover>(GLevel->Actors(i)) )
			Cast<AMover>(GLevel->Actors(i))->SavedPos = FVector(-1,-1,-1);
	GWarn->EndSlowTask();
	GLevel->GetLevelInfo()->LevelAction=LEVACT_None;
	GCache.Flush();

	unguard;
}

/*-----------------------------------------------------------------------------
	Mouse feedback.
-----------------------------------------------------------------------------*/

void UGameEngine::MouseWheel( UViewport* Viewport, DWORD Buttons, INT Delta )
{
}

//
// Mouse delta while dragging.
//
void UGameEngine::MouseDelta( UViewport* Viewport, DWORD ClickFlags, FLOAT DX, FLOAT DY )
{
	guard(UGameEngine::MouseDelta);
	if
	(	(ClickFlags & MOUSE_FirstHit)
	&&	Client
	&&	Client->Viewports.Num()==1
	&&	GLevel
	&&	!Client->Viewports(0)->IsFullscreen()
	&&	!GLevel->IsPaused()
	&&  !Viewport->bShowWindowsMouse )
	{
		Viewport->SetMouseCapture( 1, 1, 1 );
	}
	else if( (ClickFlags & MOUSE_LastRelease) && !Client->CaptureMouse )
	{
		Viewport->SetMouseCapture( 0, 0, 0 );
	}
	unguard;
}

//
// Absolute mouse position.
//
void UGameEngine::MousePosition( UViewport* Viewport, DWORD ClickFlags, FLOAT X, FLOAT Y )
{
#if !U2_RETAIL	// (stock 0x1038d100 has no guard)
	guard(UGameEngine::MousePosition);
#endif

	if( Viewport )
	{
		Viewport->WindowsMouseX = X;
		Viewport->WindowsMouseY = Y;
	}

#if !U2_RETAIL
	unguard;
#endif
}

//
// Mouse clicking.
//
void UGameEngine::Click( UViewport* Viewport, DWORD ClickFlags, FLOAT X, FLOAT Y )
{
	guard(UGameEngine::Click);
	unguard;
}

void UGameEngine::UnClick( UViewport* Viewport, DWORD ClickFlags, INT MouseX, INT MouseY )
{
	guard(UGameEngine::UnClick);
	unguard;
}
#if !U2_RETAIL
FString UGameEngine::InitSpecial(const TCHAR* Special)
{

	guard(UGameEngine::InitSpecial);

	FArchive* Sp = GFileManager->CreateFileReader( Special );
	int BytesToRead;
	if( !Sp )
	{
		return TEXT("");
	}

	BYTE* SpBuffer = (BYTE*)appMalloc(65535, TEXT(""));

	FMD5Context SpC;
	appMD5Init( &SpC );

	while ( Sp->Tell() < Sp->TotalSize() )
	{
		BytesToRead = Sp->TotalSize() - Sp->Tell();
		if (BytesToRead>65535)
			BytesToRead=65535;

		Sp->Serialize(SpBuffer, BytesToRead);
		appMD5Update( &SpC, SpBuffer, BytesToRead);
	}
	BYTE S[16];
	appMD5Final( S, &SpC );

	// Convert to a string

	FString InitResult;
	for (int i=0; i<16; i++)
		InitResult += FString::Printf(TEXT("%02x"), S[i]);	

	// Free the buffer

	appFree(SpBuffer);

	delete Sp;

	return InitResult;
	unguard;
}
#endif

//
// InitSpecial - Performs a full MD5 on a given filename
//


/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

