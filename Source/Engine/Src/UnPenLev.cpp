/*=============================================================================
	UnPenLev.cpp: Unreal pending level class.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	UPendingLevel implementation.
-----------------------------------------------------------------------------*/

//
// Constructor.
//
UPendingLevel::UPendingLevel( UEngine* InEngine, const FURL& InURL )
:	ULevelBase( InEngine, InURL )
{}
IMPLEMENT_CLASS(UPendingLevel);


/*-----------------------------------------------------------------------------
	UNetPendingLevel implementation.
-----------------------------------------------------------------------------*/

//
// Constructor.
//
UNetPendingLevel::UNetPendingLevel( UEngine* InEngine, const FURL& InURL )
:	UPendingLevel( InEngine, InURL )
{
	guard(UNetPendingLevel::UNetPendingLevel);

	// Init.
	Error     = TEXT("");
	NetDriver = NULL;

	// Try to create network driver.
	UClass* NetDriverClass = StaticLoadClass( UNetDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.NetworkDevice"), NULL, LOAD_NoFail, NULL );
	NetDriver = ConstructObject<UNetDriver>( NetDriverClass );
	if( NetDriver->InitConnect( this, URL, Error ) )
	{
		// Send initial message.
		NetDriver->ServerConnection->Logf( TEXT("HELLO REVISION=0 MINVER=%i VER=%i"), ENGINE_MIN_NET_VERSION, ENGINE_VERSION );
		NetDriver->ServerConnection->FlushNet();
	}
	else
	{
		delete NetDriver;
		NetDriver=NULL;
	}

	unguard;
}

//
// FNetworkNotify interface.
//
EAcceptConnection UNetPendingLevel::NotifyAcceptingConnection()
{
	guard(UNetPendingLevel::NotifyAcceptingConnection);
	return ACCEPTC_Reject;
	unguard;
}
void UNetPendingLevel::NotifyAcceptedConnection( class UNetConnection* Connection )
{
	guard(UNetPendingLevel::NotifyAcceptedConnection);
	unguard;
}
UBOOL UNetPendingLevel::NotifyAcceptingChannel( class UChannel* Channel )
{
	guard(UNetPendingLevel::NotifyAcceptingChannel);
	return 0;
	unguard;
}
ULevel* UNetPendingLevel::NotifyGetLevel()
{
	guard(UNetPendingLevel::NotifyGetLevel);
	return NULL;
	unguard;
}
#if !U2_RETAIL
// (CE Engine.dll 0x10551cf0) The console hears why a connection failed; the challenge is answered with AUTH (the CD
// key hash, and the stats login when the server keeps stats).
#endif
void UNetPendingLevel::NotifyReceivedText( UNetConnection* Connection, const TCHAR* Text )
{
	guard(UNetPendingLevel::NotifyReceivedText);
	check(Connection==NetDriver->ServerConnection);
	debugf( NAME_DevNet, TEXT("PendingLevel received: %s"), Text );

	// This client got a response from the server.
	if( ParseCommand(&Text,TEXT("UPGRADE")) )
	{
		// Report mismatch.
		INT RemoteMinVer=0, RemoteVer=0;
		Parse( Text, TEXT("MINVER="), RemoteMinVer );
		Parse( Text, TEXT("VER="),    RemoteVer    );
		if( ENGINE_VERSION < RemoteMinVer )
		{
			// Upgrade message.
			Engine->SetProgress( TEXT(""), TEXT(""), -1.f );
		}
		else
		{
			// Downgrade message.
			Engine->SetProgress( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")), LocalizeError(TEXT("ServerOutdated"),TEXT("Engine")), 6.f );
#if !U2_RETAIL
			FString URLString( *URL.String() );
			CastChecked<UConsole>(Engine->Client->Viewports(0)->Console)->eventConnectFailure( FString(Text), URLString );
#endif
		}
	}
	else if( ParseCommand(&Text,TEXT("FAILURE")) )
	{
		// Report problem to user.
#if U2_RETAIL
		Engine->SetProgress( TEXT("Rejected By Server"), Text, 10.f );
#else
		Engine->SetProgress( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")), Text, 10.f );
		FString URLString( *URL.String() );
		CastChecked<UConsole>(Engine->Client->Viewports(0)->Console)->eventConnectFailure( FString(Text), URLString );
#endif
	}
	else if( ParseCommand(&Text,TEXT("FAILCODE")) )
	{
		// Notify console.
		if( Engine->Client &&
			Engine->Client->Viewports(0) &&
			Engine->Client->Viewports(0)->Console )
		{
			FURL NewURL(URL);

			for( INT i=NewURL.Op.Num()-1; i>=0; i-- )
				if( NewURL.Op(i).Left(9).Caps() ==TEXT("PASSWORD=") )
					NewURL.Op.Remove( i );
#if !U2_RETAIL
			FString URLString( *NewURL.String() );
			CastChecked<UConsole>(Engine->Client->Viewports(0)->Console)->eventConnectFailure( FString(Text), URLString );
#endif
		}
	}
	else if( ParseCommand( &Text, TEXT("USES") ) && !Success )
	{
		// Dependency information.
		TCHAR PackageName[NAME_SIZE]=TEXT("");
		Parse( Text, TEXT("PKG="), PackageName, ARRAY_COUNT(PackageName) );
		if( FName(PackageName)==NAME_None )
			return;
		FPackageInfo& Info = *new(Connection->PackageMap->List)FPackageInfo(NULL);
		Parse( Text, TEXT("GUID=" ), Info.Guid );
		Parse( Text, TEXT("GEN=" ),  Info.RemoteGeneration );
		Parse( Text, TEXT("SIZE="),  Info.FileSize );
#if !U2_RETAIL	// (the retail FPackageInfo has no DownloadSize)
		Info.DownloadSize = Info.FileSize;
#endif
		Parse( Text, TEXT("FLAGS="), Info.PackageFlags );
		Parse( Text, TEXT("FNAME="), Info.URL );
		Info.Parent = CreatePackage(NULL,PackageName);
	}
	else if( ParseCommand(&Text,TEXT("USERFLAG")) )
	{
		Connection->UserFlags = appAtoi(Text);
	}
	else if( ParseCommand( &Text, TEXT("CHALLENGE") ) )
	{
		// Challenged by server.
		INT i=0;
		INT RemoteStats = 0;
#if U2_RETAIL
		// Stock 0x10480030: no SEC; with STATS=1 the URL gets the ngWorldStats checksum, the MD5 of the player's
		// name and ngWorldSecret.
		Parse( Text, TEXT("VER="), Connection->NegotiatedVer );
		Parse( Text, TEXT("CHALLENGE="), Connection->Challenge );
		Parse( Text, TEXT("STATS="), RemoteStats );
		if( RemoteStats==1 )
		{
			APlayerController* Actor = Engine->Client->Viewports(0)->Actor;
			FString Checksum;
			if( Actor->ngWorldSecret!=TEXT("") )
			{
				FMD5Context Context;
				BYTE Digest[16];
				appMD5Init( &Context );
				appMD5Update( &Context, (BYTE*)*Actor->PlayerReplicationInfo->PlayerName, Actor->PlayerReplicationInfo->PlayerName.Len()*sizeof(TCHAR) );
				appMD5Update( &Context, (BYTE*)*Actor->ngWorldSecret, Actor->ngWorldSecret.Len()*sizeof(TCHAR) );
				appMD5Final( Digest, &Context );
				Checksum += FString::Printf( TEXT("Checksum=") );
				for( INT j=0; j<16; j++ )
					Checksum += FString::Printf( TEXT("%02x"), Digest[j] );
			}
			else Checksum += FString::Printf( TEXT("Checksum=NoChecksum") );
			URL.AddOption( *Checksum );
		}
#else
		INT Sec=1;

		Parse( Text, TEXT("VER="), Connection->NegotiatedVer );
		Parse( Text, TEXT("CHALLENGE="), Connection->Challenge );
		Parse( Text, TEXT("STATS="), RemoteStats );
		Parse( Text, TEXT("SEC="),Sec);
		CastChecked<UGameEngine>( Engine )->bCheatProtection = UBOOL(Sec);

		// Authenticate: the CD key's hash, and the stats login (its password encrypted with the CD key's hash).
		APlayerController* PC = Engine->Client->Viewports(0)->Actor;
		if( RemoteStats==1 && PC->StatsUsername.Len()>0 && PC->StatsPassword.Len()>0 )
			NetDriver->ServerConnection->Logf( TEXT("AUTH HASH=%s USERNAME=%s PASSWORD=%s"), *GetCDKeyHash(), *PC->StatsUsername, *EncryptWithCDKeyHash(*PC->StatsPassword,TEXT("STATS")) );
		else
			NetDriver->ServerConnection->Logf( TEXT("AUTH HASH=%s USERNAME= PASSWORD="), *GetCDKeyHash() );
#endif

		FURL PartialURL(URL);
		PartialURL.Host = TEXT("");
		for( i=URL.Op.Num()-1; i>=0; i-- )
			if( URL.Op(i).Left(5)==TEXT("game=") )
				URL.Op.Remove( i );
		NetDriver->ServerConnection->Logf( TEXT("NETSPEED %i"), Connection->CurrentNetSpeed );
		NetDriver->ServerConnection->Logf( TEXT("LOGIN RESPONSE=%i URL=%s"), Engine->ChallengeResponse(Connection->Challenge), *PartialURL.String() );
		NetDriver->ServerConnection->FlushNet();
	}
	else if( ParseCommand( &Text, TEXT("DLMGR") ) )
	{
		INT i = Connection->DownloadInfo.AddZeroed();
		Parse( Text, TEXT("CLASS="), Connection->DownloadInfo(i).ClassName );
		Parse( Text, TEXT("PARAMS="), Connection->DownloadInfo(i).Params );
		ParseUBOOL( Text, TEXT("COMPRESSION="), Connection->DownloadInfo(i).Compression );
		Connection->DownloadInfo(i).Class = StaticLoadClass( UDownload::StaticClass(), NULL, *Connection->DownloadInfo(i).ClassName, NULL, LOAD_NoWarn | LOAD_Quiet, NULL );
		if( !Connection->DownloadInfo(i).Class )
			Connection->DownloadInfo.Remove(i);
	}
	else if( ParseCommand( &Text, TEXT("WELCOME") ) )
	{
		// Server accepted connection.
		debugf( NAME_DevNet, TEXT("Welcomed by server: %s"), Text );

		// Parse welcome message.
		Parse( Text, TEXT("LEVEL="), URL.Map );
		ParseUBOOL( Text, TEXT("LONE="), LonePlayer );
		Parse( Text, TEXT("CHALLENGE="), Connection->Challenge );

		// Make sure all packages we need are downloadable.
		for( INT i=0; i<Connection->PackageMap->List.Num(); i++ )
		{
			TCHAR Filename[256];
			FPackageInfo& Info = Connection->PackageMap->List(i);
			if( !appFindPackageFile( Info.Parent->GetName(), &Info.Guid, Filename ) )
			{
				appSprintf( Filename, TEXT("%s%s"), Info.Parent->GetName(), DLLEXT );
				if( GFileManager->FileSize(Filename) <= 0 )
				{
					// We need to download this package.
					FilesNeeded++;
					Info.PackageFlags |= PKG_Need;
					if( !NetDriver->AllowDownloads || !(Info.PackageFlags & PKG_AllowDownload) )
					{
						Error = FString::Printf( TEXT("Downloading '%s' not allowed"), Info.Parent->GetName() );
						NetDriver->ServerConnection->State = USOCK_Closed;
						return;
					}
				}
			}
		}

		// Send first download request.
		ReceiveNextFile( Connection );

		// We have successfully connected.
		Success = 1;
	}
	else
	{
		// Other command.
	}
	unguard;
}
UBOOL UNetPendingLevel::TrySkipFile()
{
	guard(UNetPendingLevel::TrySkipFile);
	return NetDriver->ServerConnection->Download && NetDriver->ServerConnection->Download->TrySkipFile();
	unguard;
}
void UNetPendingLevel::NotifyReceivedFile( UNetConnection* Connection, INT PackageIndex, const TCHAR* InError, UBOOL Skipped )
{
	guard(UNetPendingLevel::NotifyReceivedFile);
	check(Connection->PackageMap->List.IsValidIndex(PackageIndex));

	// Map pack to package.
	FPackageInfo& Info = Connection->PackageMap->List(PackageIndex);
	if( *InError )
	{
		if( Connection->DownloadInfo.Num() > 1 )
		{
			// Try with the next download method.
			Connection->DownloadInfo.Remove(0);
			ReceiveNextFile( Connection );
		}
		else
		{
			// If transfer failed, so propagate error.
			if( Error==TEXT("") )
				Error = FString::Printf( LocalizeError(TEXT("DownloadFailed"),TEXT("Engine")), Info.Parent->GetName(), InError );
		}
	}
	else
	{
		// Now that a file has been successfully received, mark its package as downloaded.
		check(Connection==NetDriver->ServerConnection);
		check(Info.PackageFlags&PKG_Need);
		Info.PackageFlags &= ~PKG_Need;
		FilesNeeded--;
		if( Skipped )
			Connection->PackageMap->List.Remove( PackageIndex );
		// Send next download request.
		ReceiveNextFile( Connection );
	}
	unguard;
}
#if !U2_RETAIL
// (CE Engine.dll 0x10551990) No file is asked for while garbage is being purged.
#endif
void UNetPendingLevel::ReceiveNextFile( UNetConnection* Connection )
{
	guard(UNetPendingLevel::ReceiveNextFile);
#if !U2_RETAIL
	if( !UObject::PurgingGarbage() )
#endif
	for( INT i=0; i<Connection->PackageMap->List.Num(); i++ )
		if( Connection->PackageMap->List(i).PackageFlags & PKG_Need )
			{Connection->ReceiveFile( i ); return;}
	if( Connection->Download )
		delete Connection->Download;
	unguard;
}

UBOOL UNetPendingLevel::NotifySendingFile( UNetConnection* Connection, FGuid Guid )
{
	guard(UNetPendingLevel::NotifySendingFile);

	// Server has requested a file from this client.
	debugf( NAME_DevNet, LocalizeError(TEXT("RequestDenied"),TEXT("Engine")) );
	return 0;

	unguard;
}

//
// Update the pending level's status.
//
void UNetPendingLevel::Tick( FLOAT DeltaTime )
{
	guard(UNetPendingLevel::Tick);
	check(NetDriver);
	check(NetDriver->ServerConnection);

	// Handle timed out or failed connection.
#if U2_RETAIL	// (stock 0x1047fbc0: a closed connection is not ticked any more, error or not)
	if( NetDriver->ServerConnection->State==USOCK_Closed )
	{
		if( Error==TEXT("") )
			Error = LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine"));
		return;
	}
#else
	if( NetDriver->ServerConnection->State==USOCK_Closed && Error==TEXT("") )
	{
		Error = LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine"));
		return;
	}
#endif

	// Update network driver.
	NetDriver->TickDispatch( DeltaTime );
	NetDriver->TickFlush();

	unguard;
}
//
// Send JOIN to other end
//
void UNetPendingLevel::SendJoin()
{
	guard(UNetPendingLevel::SendJoin);
	SentJoin = 1;
	NetDriver->ServerConnection->Logf( TEXT("JOIN") );
	NetDriver->ServerConnection->FlushNet();
	unguard;
}
IMPLEMENT_CLASS(UNetPendingLevel);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

