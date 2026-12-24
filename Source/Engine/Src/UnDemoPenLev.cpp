/*=============================================================================
	DemoPlayPenLev.cpp: Unreal demo playback pending level class.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Jack Porter
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	UDemoPlayPendingLevel implementation.
-----------------------------------------------------------------------------*/

//
// Constructor.
//
UDemoPlayPendingLevel::UDemoPlayPendingLevel( UEngine* InEngine, const FURL& InURL )
:	UPendingLevel( InEngine, InURL )
{
	guard(UDemoPlayPendingLevel::UDemoPlayPendingLevel);

	// Try to create demo playback driver.
#if U2_RETAIL	// (stock 0x1047b320, compared rev2: loaded and made as a net driver)
	UClass* DemoDriverClass = StaticLoadClass( UNetDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.DemoRecordingDevice"), NULL, LOAD_NoFail, NULL );
	DemoRecDriver = (UDemoRecDriver*)ConstructObject<UNetDriver>( DemoDriverClass );
#else
	UClass* DemoDriverClass = StaticLoadClass( UDemoRecDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.DemoRecordingDevice"), NULL, LOAD_NoFail, NULL );
	DemoRecDriver = ConstructObject<UDemoRecDriver>( DemoDriverClass );
#endif
	if( !DemoRecDriver->InitConnect( this, URL, Error ) )
	{
		delete DemoRecDriver;
		DemoRecDriver = NULL;
	}

	unguard;
}
//
// FNetworkNotify interface.
//
ULevel* UDemoPlayPendingLevel::NotifyGetLevel()
{
#if U2_RETAIL
	guardSlow(UDemoPlayPendingLevel::NotifyGetLevel);	// (no guard in the stock code: compared rev2)
#else
	guard(UDemoPlayPendingLevel::NotifyGetLevel);
#endif
	return NULL;
#if U2_RETAIL
	unguardSlow;
#else
	unguard;
#endif
}
void UDemoPlayPendingLevel::NotifyReceivedText( UNetConnection* Connection, const TCHAR* Text )
{
	guard(UDemoPlayPendingLevel::NotifyReceivedText);
#if U2_RETAIL	// (stock 0x1047ae80)
	debugf( NAME_DevNet, TEXT("DemoPlayPendingLevel received: %s"), Text );
#else
	debugf( TEXT("DemoPlayPendingLevel received: %s"), Text );
#endif
	if( ParseCommand( &Text, TEXT("USES") ) )
	{
		// Dependency information.
		TCHAR PackageName[NAME_SIZE]=TEXT("");
		Parse( Text, TEXT("PKG="), PackageName, ARRAY_COUNT(PackageName) );
		if( FName(PackageName)==NAME_None )
			return;
		FPackageInfo& Info = *new(Connection->PackageMap->List)FPackageInfo(NULL);
		Parse( Text, TEXT("GUID="), Info.Guid );
		Parse( Text, TEXT("GEN=" ), Info.RemoteGeneration );
		Parse( Text, TEXT("SIZE="), Info.FileSize );
#if !U2_RETAIL
		Info.DownloadSize = Info.FileSize;
#endif
		Parse( Text, TEXT("FLAGS="), Info.PackageFlags );
		Info.Parent = CreatePackage(NULL,PackageName);
	}
	else if( ParseCommand( &Text, TEXT("WELCOME") ) )
	{
		FURL URL;
	
		// Parse welcome message.
		Parse( Text, TEXT("LEVEL="), URL.Map );

#if U2_RETAIL
		// Make sure all packages we need available: without one of them there is no demo. (Stock 0x1047ae80.)
		for( INT i=0; i<Connection->PackageMap->List.Num(); i++ )
		{
			TCHAR Filename[256];
			FPackageInfo& Info = Connection->PackageMap->List(i);
			if( !appFindPackageFile( Info.Parent->GetName(), &Info.Guid, Filename ) )
			{
				debugf( TEXT("Don't have package for demo: %s"), Info.Parent->GetName() );
				return;
			}
		}

		// A demo a server recorded is watched from outside.
		FString ServerDemo;
		if( Parse( Text, TEXT("SERVERDEMO"), ServerDemo ) )
			CastChecked<UDemoRecDriver>(DemoRecDriver)->ClientThirdPerson = 1;

#else
		UBOOL HadMissing = 0;
        
		// Make sure all packages we need available
		for( INT i=0; i<Connection->PackageMap->List.Num(); i++ )
		{
			TCHAR Filename[256];
			FPackageInfo& Info = Connection->PackageMap->List(i);
			if( !appFindPackageFile( Info.Parent->GetName(), &Info.Guid, Filename ) )
			{
				if( Engine->Client->Viewports.Num() )
					Engine->Client->Viewports(0)->Actor->eventClientMessage( *FString::Printf(TEXT("Warning: missing package '%s' for demo playback"), Info.Parent->GetName()), NAME_None ); //!!localize

				if( !HadMissing )
				{
					Error = FString::Printf( TEXT("Missing package '%s' for demo playback"), Info.Parent->GetName() ); //!!localize
					Connection->State = USOCK_Closed;
					HadMissing = 1;
				}
			}
		}

		if( HadMissing )
			return;

#endif
		DemoRecDriver->Time = 0;
		Success = 1;
	}
	unguard;
}
//
// UPendingLevel interface.
//
void UDemoPlayPendingLevel::Tick( FLOAT DeltaTime )
{
	guard(UDemoPlayPendingLevel::Tick);
	check(DemoRecDriver);
	check(DemoRecDriver->ServerConnection);

	// Update demo recording driver.
#if !U2_RETAIL	// (the retail driver has no demo time of its own: stock 0x1047ad50)
	DemoRecDriver->UpdateDemoTime( &DeltaTime );
#endif
	DemoRecDriver->TickDispatch( DeltaTime );
	DemoRecDriver->TickFlush();

	unguard;
}

UNetDriver* UDemoPlayPendingLevel::GetDriver()
{
	return DemoRecDriver;
}

IMPLEMENT_CLASS(UDemoPlayPendingLevel);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

