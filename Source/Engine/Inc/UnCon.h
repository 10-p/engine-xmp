/*=============================================================================
	UnCon.h: UConsole game-specific definition
	Copyright 1997-2003 Epic Games, Inc. All Rights Reserved.

	Contains routines for: Messages, menus, status bar
=============================================================================*/
#if U2_RETAIL
#if !U2_STOCK_ABI
#pragma pack (push,4)	// script mirrors: laid out as the script (and Visual C++'s /Zp4) lays them out, 8-byte members on 4
#endif
#endif

/*------------------------------------------------------------------------------
	UConsole definition.
------------------------------------------------------------------------------*/

//
// Viewport console.
//
struct UConsole_eventMessage_Parms
{
	FString S;
	FLOAT MsgLife;
};
struct UConsole_eventConnectFailure_Parms
{
    FString FailCode;
    FString URL;
};
class ENGINE_API UConsole : public UObject, public FOutputDevice
{
	DECLARE_CLASS(UConsole,UObject,CLASS_Transient,Engine)

	// Constructor.
	UConsole();

	// UConsole interface.
	virtual void _Init( UViewport* Viewport );
	virtual void PreRender( FSceneNode* Frame );
	virtual void PostRender( FSceneNode* Frame );
	virtual void Serialize( const TCHAR* Data, EName MsgType );
	virtual UBOOL GetDrawWorld();
	virtual void SendEvent( FString EventName ) {}

#if U2_RETAIL
	virtual void Tick( float DeltaTime );	// (in UnCon.cpp: the stock Engine.dll exports it, with the name of its guard)
#else
	virtual void Tick( float DeltaTime )
	{
		guard(UConsole::Tick);
//!!MERGE		clock(Viewport->Actor->GetLevel()->ScriptTickCycles);
		eventTick( DeltaTime );
//!!MERGE		unclock(Viewport->Actor->GetLevel()->ScriptTickCycles);
		unguard;
	}
#endif
	virtual void LevelBegin(){}		// notification on start of new level.
	void Destroy();
	UBOOL HandleExec( const TCHAR* Cmd, FOutputDevice& Ar, UObject* Executor );

	// Natives.
	DECLARE_FUNCTION(execConsoleCommand);
	DECLARE_FUNCTION(execConsoleCommandEx);	//NEW (arl)
	DECLARE_FUNCTION(execTextSize);
	DECLARE_FUNCTION(execAddExecListener);
	DECLARE_FUNCTION(execRemoveExecListener);

	// Script events.
    void eventMessage(const FString& S, FLOAT MsgLife)
    {
		UConsole_eventMessage_Parms Parms;

        Parms.S=S;
		Parms.MsgLife = MsgLife;

        ProcessEvent(FindFunctionChecked(NAME_Message),&Parms);
    }
    void eventTick(FLOAT DeltaTime)
    {
        struct {FLOAT DeltaTime; } Parms;
        Parms.DeltaTime=DeltaTime;
        ProcessEvent(FindFunctionChecked(ENGINE_Tick),&Parms);
    }
    void eventVideoChange()
    {
        ProcessEvent(FindFunctionChecked(NAME_VideoChange),NULL);
    }
    void eventPostRender(class UCanvas* C)
    {
        struct {class UCanvas* C; } Parms;
        Parms.C=C;
        ProcessEvent(FindFunctionChecked(ENGINE_PostRender),&Parms);
    }
    DWORD eventKeyType(BYTE Key)
    {
        struct {BYTE Key; DWORD ReturnValue; } Parms;
        Parms.Key=Key;
        Parms.ReturnValue=0;
        ProcessEvent(FindFunctionChecked(NAME_KeyType),&Parms);
        return Parms.ReturnValue;
    }
    DWORD eventKeyEvent(BYTE Key, BYTE Action, FLOAT Delta)
    {
        struct {BYTE Key; BYTE Action; FLOAT Delta; DWORD ReturnValue; } Parms;
        Parms.Key=Key;
        Parms.Action=Action;
        Parms.Delta=Delta;
        Parms.ReturnValue=0;
        ProcessEvent(FindFunctionChecked(NAME_KeyEvent),&Parms);
        return Parms.ReturnValue;
    }
    void eventNotifyLevelChange()
    {
        ProcessEvent(FindFunctionChecked(NAME_NotifyLevelChange),NULL);
    }
    void eventConnectFailure(const FString& FailCode, const FString& URL)
    {
        UConsole_eventConnectFailure_Parms Parms;
        Parms.FailCode=FailCode;
        Parms.URL=URL;
        ProcessEvent(FindFunctionChecked(NAME_ConnectFailure),&Parms);
    }
	virtual UBOOL ConsoleCommand( const TCHAR* Command, FString* Result=NULL )
	{
		UBOOL Success=0;

		if( Result )
		{
			FStringOutputDevice StrOut;
			Success = Viewport->Exec( Command, StrOut );
			*Result = *StrOut;
		}
		else
		{
			Success = Viewport->Exec( Command, *this );
		}

		return Success;
	}
	virtual UBOOL KeyType( EInputKey Key )
	{
		return eventKeyType( Key );
	}
	virtual UBOOL KeyEvent( EInputKey iKey, EInputAction State, FLOAT Delta )
	{
		return eventKeyEvent( iKey, State, Delta );
	}
	virtual void AddExecListener( UObject* Listener );
	virtual void RemoveExecListener( UObject* Listener );
	void TextSize( UFont* Font, const TCHAR* Text, FLOAT &XL, FLOAT &YL );

	public:

	// Variables.
    class UViewport* Viewport;
    FLOAT FrameX;
    FLOAT FrameY;
    BITFIELD bNoDrawWorld:1;
	TArray<UObject*> PlugIn;
	TArray<UObject*> ExecListeners;
#if U2_RETAIL
	FLOAT LevelLoadingPct;		// (retail only)
#endif
};

#if U2_RETAIL
/*------------------------------------------------------------------------------
	UDefaultConsole (retail only).

	The script class DefaultConsole is "native noexport": the stock Engine.dll has a C++ class for it (1964 bytes,
	CLASS_Transient) that overrides only _Init and PreRender. The members follow the retail layout dump
	(analysis/layout/layout-retail.txt) and carry the script's names.
------------------------------------------------------------------------------*/

class ENGINE_API UDefaultConsole : public UConsole
{
	DECLARE_CLASS(UDefaultConsole,UConsole,CLASS_Transient,Engine)
	NO_DEFAULT_CONSTRUCTOR(UDefaultConsole)

	// Constants (DefaultConsole.uc).
	enum {MAX_BORDER     = 6};
	enum {MAX_LINES      = 64};
	enum {MAX_HISTORY    = 16};
	enum {TEXTMSG_LENGTH = 128};

	// Variables.
	INT HistoryTop, HistoryBot, HistoryCur;						// 0x58
	FStringNoInit TypedStr, History[MAX_HISTORY];				// 0x64
	INT Scrollback, numLines, TopLine, TextLines;				// 0x130 (numLines: the script's spelling)
	FLOAT MsgTime, MsgTickTime;									// 0x140
	FStringNoInit MsgText[MAX_LINES];							// 0x148
	FName MsgType[MAX_LINES];									// 0x448
	class APlayerReplicationInfo* MsgPlayer[MAX_LINES];		// 0x548
	FLOAT MsgTick[MAX_LINES];									// 0x648
	INT BorderSize;												// 0x748
	INT ConsoleLines, BorderLines, BorderPixels;				// 0x74c
	FLOAT ConsolePos, ConsoleDest;								// 0x758
	class UTexture* ConBackground;								// 0x760
	class UTexture* Border;										// 0x764
	BITFIELD bNoStuff:1 GCC_PACK(4);							// 0x768
	BITFIELD bTyping:1;
	BITFIELD bEchoToHUD:1;
	class UFont* ConsoleFont GCC_PACK(4);						// 0x76c
	FStringNoInit LoadingMessage;								// 0x770
	FStringNoInit SavingMessage;
	FStringNoInit ConnectingMessage;
	FStringNoInit PausedMessage;
	FStringNoInit PrecachingMessage;							// 0x7a0, size 0x7ac

	// UConsole interface.
	void _Init( UViewport* Viewport );
	void PreRender( FSceneNode* Frame );
};
#endif

#if U2_RETAIL
#if !U2_STOCK_ABI
#pragma pack (pop)
#endif
#endif
/*------------------------------------------------------------------------------
	The End.
------------------------------------------------------------------------------*/

