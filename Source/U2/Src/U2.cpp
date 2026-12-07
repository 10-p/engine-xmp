//=============================================================================
// U2.cpp
//=============================================================================

#include "U2.h"
#if !U2_RETAIL
#include "UnNet.h"
#endif

// Register names.

#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) U2_API FName U2_##name;
#define AUTOGENERATE_FUNCTION(cls,idx,name) IMPLEMENT_FUNCTION(cls,idx,name)
#if U2_RETAIL
#include "Retail/U2Classes.h"
#else
#include "U2Classes.h"
#endif
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY


//-----------------------------------------------------------------------------
// package implementation
//-----------------------------------------------------------------------------

IMPLEMENT_PACKAGE_EX(U2)
{

	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name) U2_##name = FName(TEXT(#name),FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
#if U2_RETAIL
	#include "Retail/U2Classes.h"
#else
	#include "U2Classes.h"
#endif
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY

}

//-----------------------------------------------------------------------------
// intrinsic class implementations
//-----------------------------------------------------------------------------

IMPLEMENT_CLASS(ADeploySpinner);
IMPLEMENT_CLASS(ATeamMeshActor);
IMPLEMENT_CLASS(AHackTrigger);

#if !U2_RETAIL
//-----------------------------------------------------------------------------
// The UI's monkeys: the lists of the server browser, the in-game network menus and the end-of-game scores. A
// list's data native gives the UI the address of the array's first entry, as a script int (UnPointerWords.h).
//-----------------------------------------------------------------------------

void UBrowserMonkey::execGetServerData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000aea0)
{
	guard(UBrowserMonkey::execGetServerData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Servers.GetData() );
	unguardexec;
}

void UBrowserMonkey::execGetServerInfoData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000afc0)
{
	guard(UBrowserMonkey::execGetServerInfoData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( ServerInfo.GetData() );
	unguardexec;
}

void UBrowserMonkey::execGetPlayerData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000b0e0)
{
	guard(UBrowserMonkey::execGetPlayerData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Players.GetData() );
	unguardexec;
}

void UBrowserMonkey::execGetPlayerInfoData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000b200)
{
	guard(UBrowserMonkey::execGetPlayerInfoData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( PlayerInfo.GetData() );
	unguardexec;
}

void UBrowserMonkey::execGetFavoriteData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000b320)
{
	guard(UBrowserMonkey::execGetFavoriteData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Favorites.GetData() );
	unguardexec;
}

void UBrowserMonkey::execFindServer( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000db60)
{
	guard(UBrowserMonkey::execFindServer);
	P_GET_FLOAT(ServerID);
	P_FINISH;
	*(INT*)Result = FindServer(ServerID);
	unguardexec;
}

void UBrowserMonkey::execFindPendingServer( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000dce0)
{
	guard(UBrowserMonkey::execFindPendingServer);
	P_GET_FLOAT(ServerID);
	P_FINISH;
	*(INT*)Result = FindPendingServer(ServerID);
	unguardexec;
}

IMPLEMENT_CLASS(UBrowserMonkey);

void UNetMonkey::execGetServerData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000a520)
{
	guard(UNetMonkey::execGetServerData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Servers.GetData() );
	unguardexec;
}

void UNetMonkey::execGetServerInfoData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000a650)
{
	guard(UNetMonkey::execGetServerInfoData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( ServerInfo.GetData() );
	unguardexec;
}

void UNetMonkey::execGetPlayerData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000a780)
{
	guard(UNetMonkey::execGetPlayerData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Players.GetData() );
	unguardexec;
}

void UNetMonkey::execGetPlayerInfoData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000a8b0)
{
	guard(UNetMonkey::execGetPlayerInfoData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( PlayerInfo.GetData() );
	unguardexec;
}

void UNetMonkey::execGetFavoriteData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000a9e0)
{
	guard(UNetMonkey::execGetFavoriteData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Favorites.GetData() );
	unguardexec;
}

void UNetMonkey::execGetMutatorData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000ab10)
{
	guard(UNetMonkey::execGetMutatorData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( Mutators.GetData() );
	unguardexec;
}

void UNetMonkey::execGetKickPlayerData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000ac40)
{
	guard(UNetMonkey::execGetKickPlayerData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( KickPlayers.GetData() );
	unguardexec;
}

void UNetMonkey::execGetGameOverScoreData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000ad70)
{
	guard(UNetMonkey::execGetGameOverScoreData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( GameOver_Scores.GetData() );
	unguardexec;
}

// The actors the client's connection to the server has channels for, by full name, numbered from one. Without a
// server connection the list stays empty and the result is left as it was.
void UNetMonkey::execGetRelevantActorData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x10010290)
{
	guard(UNetMonkey::execGetRelevantActorData);
	P_FINISH;
	RelevantActors.Empty();
	ULevel* Level = GetPlayerOwner()->GetLevel();
	if( Level->NetDriver && Level->NetDriver->ServerConnection )
	{
		UNetConnection* Connection = Level->NetDriver->ServerConnection;
		for( TMap<AActor*,UActorChannel*>::TIterator It(Connection->ActorChannels); It; ++It )
		{
			INT Index = RelevantActors.AddZeroed();
			RelevantActors(Index).Index = Index + 1;
			RelevantActors(Index).Actor = It.Key()->GetFullName();
		}
		*(INT*)Result = ScriptIntFromPointer( RelevantActors.GetData() );
	}
	unguardexec;
}

void UNetMonkey::execFindServer( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x1000d9e0)
{
	guard(UNetMonkey::execFindServer);
	P_GET_FLOAT(ServerID);
	P_FINISH;
	*(INT*)Result = FindServer(ServerID);
	unguardexec;
}

// The connection to the server's ping in milliseconds, and its packet loss in and out; left as they were without
// a server connection.
void UNetMonkey::execGetPing( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x10006b90)
{
	guard(UNetMonkey::execGetPing);
	P_FINISH;
	UNetDriver* NetDriver = GetConsole()->Viewport->Actor->XLevel->NetDriver;
	if( NetDriver && NetDriver->ServerConnection )
		*(FLOAT*)Result = NetDriver->ServerConnection->BestLag * 1000.0f;
	unguardexec;
}

void UNetMonkey::execGetInLoss( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x10006cf0)
{
	guard(UNetMonkey::execGetInLoss);
	P_FINISH;
	UNetDriver* NetDriver = GetConsole()->Viewport->Actor->XLevel->NetDriver;
	if( NetDriver && NetDriver->ServerConnection )
		*(FLOAT*)Result = NetDriver->ServerConnection->InLoss;
	unguardexec;
}

void UNetMonkey::execGetOutLoss( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x10006e50)
{
	guard(UNetMonkey::execGetOutLoss);
	P_FINISH;
	UNetDriver* NetDriver = GetConsole()->Viewport->Actor->XLevel->NetDriver;
	if( NetDriver && NetDriver->ServerConnection )
		*(FLOAT*)Result = NetDriver->ServerConnection->OutLoss;
	unguardexec;
}

IMPLEMENT_CLASS(UNetMonkey);

void UScoreMonkey::execGetScoreStatData( FFrame& Stack, RESULT_DECL )	// (CE U2.dll 0x10006a70)
{
	guard(UScoreMonkey::execGetScoreStatData);
	P_FINISH;
	*(INT*)Result = ScriptIntFromPointer( ScoreData );
	unguardexec;
}

IMPLEMENT_CLASS(UScoreMonkey);

#endif
//-----------------------------------------------------------------------------
// end of U2.cpp
//-----------------------------------------------------------------------------
