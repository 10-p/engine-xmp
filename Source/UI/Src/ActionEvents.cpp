
#include "UI.h"
#include "ImportUI.h"

// ActionEvent serialization support.
FArchive& operator<<( FArchive &Ar, ActionEvent* &A )
{
#if U2_RETAIL
	AR_POINTER_WORD( Ar, A );
#else
	Ar << *(DWORD*)&A;
#endif
	if( A )
	{
		INT Tag;
		if( Ar.IsSaving() )
			Tag = A->GetID();
		Ar << Tag;

		if( Ar.IsLoading() )
		{
			// Messy: must be updated every time you create a new ActionEvent, but I don't feel like making meta-classes for these buggers.
			switch(Tag)
			{
			case  0: A = new ActionEvent				(); break;
			case  1: A = new EventSender				(); break;
			case  2: A = new NativeFunctionCaller		(); break;
			case  3: A = new ConsoleCommandEvent		(); break;
			case  4: A = new ScriptEvent				(); break;
			case  5: A = new PlayerEvent				(); break;
			case  6: A = new PlayerPawnEvent			(); break;
#if U2_RETAIL
			case  7: A = new OwnerEvent					(); break;
			case  8: A = new KeyframeEvent				(); break;
			case  9: A = new CutsceneTimedEvent			(); break;
#else
			case  7: A = new WeaponEvent				(); break;
			case  8: A = new PlayerIDEvent				(); break;
			case  9: A = new RadarMgrEvent				(); break;
			case 10: A = new KeyframeEvent				(); break;
			case 11: A = new ExpressionEvent			(); break;
			case 12: A = new GameFlagEvent				(); break;
			case 13: A = new GRIFlagEvent				(); break;
			case 14: A = new PlayerCommandEvent			(); break;
			case 15: A = new EventDisabler				(); break;
			case 16: A = new EventEnabler				(); break;
			case 17: A = new TriggerEvent				(); break;
			case 18: A = new DblClickEvent				(); break;
			case 19: A = new KeybindTextEvent			(); break;
#endif
#if U2_RETAIL
			case 10: A = new ExpressionEvent			(); break;
			case 11: A = new GameFlagEvent				(); break;
			case 12: A = new PlayerCommandEvent			(); break;
			case 13: A = new EventDisabler				(); break;
			case 14: A = new EventEnabler				(); break;
#endif
			default: appErrorf(TEXT("ActionEvent serialization: Invalid Tag! '%d'"),Tag);
			}
		}
		A->Serialize(Ar);
	}
	return Ar;
#if !U2_RETAIL
}

// Additional CachedEvent implementation.
UBOOL CachedEvent::NeedsUpdate()
{
	FLOAT FrameIndex = GetGConsole()->FrameIndex;
	if( FrameIndex != LastFrameIndex )
	{
		LastFrameIndex = FrameIndex;
		return true;
	}
	return false;
#endif
}

// Additional EventSender implementation.
#if U2_RETAIL
void EventSender::OnEvent( void* Parms )
{
	guard(EventSender::OnEvent);
	NOTE(debugf(TEXT("EventSender::OnEvent -- Target='%s' Event='%s'"),*GetFullNameSafe(Target),*LookupEventName(Event)));
	ActionEvent::OnEvent(Parms);
	if( Target && Event!=EVENT_None )
		Target->SendEvent( Event );
	unguard;
}
#else
// (CE UI.dll 0x1000608c)
void EventSender::OnEvent( void* Parms )
{
	guard(EventSender::OnEvent);
	NOTE(debugf(TEXT("EventSender::OnEvent -- Target='%s' Event='%s'"),*GetFullNameSafe(Target),*LookupEventName(Event)));
	ActionEvent::OnEvent(Parms);
	if( Target && Event!=EVENT_None )
		Target->SendEvent( Event );
	unguardf(( TEXT("(Target='%s' Event='%s')"), *(Target ? Target->GetFullName() : FString(TEXT("NA"))), *LookupEventName(Event) ));
}
#endif

void EventSender::Serialize( FArchive &Ar )
{
	guard(EventSender::Serialize);
	Ar << Event;
	SERIALIZE_PATHED_COMPONENT(EventSender,Target);
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional EventDisabler implementation.
void EventDisabler::OnEvent( void* Parms )
{
	guard(EventDisabler::OnEvent);
	NOTE(debugf(TEXT("EventDisabler::OnEvent -- Target='%s' Event='%s'"),*GetFullNameSafe(Target),*LookupEventName(Event)));
	ActionEvent::OnEvent(Parms);
	if( Target && Event!=EVENT_None )
		Target->DisableEvent( Event );
	unguard;
}

void EventDisabler::Serialize( FArchive &Ar )
{
	guard(EventDisabler::Serialize);
	Ar << Event;
	SERIALIZE_PATHED_COMPONENT(EventDisabler,Target);
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional EventEnabler implementation.
void EventEnabler::OnEvent( void* Parms )
{
	guard(EventEnabler::OnEvent);
	NOTE(debugf(TEXT("EventEnabler::OnEvent -- Target='%s' Event='%s'"),*GetFullNameSafe(Target),*LookupEventName(Event)));
	ActionEvent::OnEvent(Parms);
	if( Target && Event!=EVENT_None )
		Target->EnableEvent( Event );
	unguard;
}

void EventEnabler::Serialize( FArchive &Ar )
{
	guard(EventEnabler::Serialize);
	Ar << Event;
	SERIALIZE_PATHED_COMPONENT(EventEnabler,Target);
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional NativeFunctionCaller implementation.
#if U2_RETAIL
void NativeFunctionCaller::Serialize( FArchive &Ar )
{
	guard(NativeFunctionCaller::Serialize);
	//ARL Function
	SERIALIZE_PATHED_COMPONENT(NativeFunctionCaller,Target);
	ActionEvent::Serialize(Ar);
	unguard;
}
#else
// (CE UI.dll 0x10003c29) The function is kept as its offset from the module of the console's package.
void NativeFunctionCaller::Serialize( FArchive &Ar )
{
	guard(NativeFunctionCaller::Serialize);
	BYTE* Base = (BYTE*)CastChecked<UPackage>(GetGConsole()->GetOuter())->DllHandle;
	INT Offset=0;
	if( Ar.IsSaving() )
		Offset = (BYTE*)*(void**)&Function - Base;
	Ar << Offset;
	if( Ar.IsLoading() )
		*(BYTE**)&Function = Base + Offset;
	SERIALIZE_PATHED_COMPONENT(NativeFunctionCaller,Target);
	ActionEvent::Serialize(Ar);
	unguard;
}
#endif

// Additional ConsoleCommandEvent implementation.
void ConsoleCommandEvent::OnEvent( void* Parms )
{
	guard(ConsoleCommandEvent::OnEvent);
	NOTE(debugf(TEXT("ConsoleCommandEvent::OnEvent: %s"),*Command));
	ActionEvent::OnEvent(Parms);
	if( Parms )
	{
		FString FullCommand=Command;
		FString Left=TEXT("");
		FString Right=TEXT("");
		if( FullCommand.Split(TEXT("%s"),&Left,&Right) )
			FullCommand = Left + *(FString*)Parms + Right;
		GetGConsole()->ConsoleCommand( *FullCommand );
	}
	else
	{
		GetGConsole()->ConsoleCommand( *Command );
	}
	unguard;
}

// Additional PlayerEvent implementation.
void PlayerEvent::OnEvent( void* Parms )
{
	guard(PlayerEvent::OnEvent);
	NOTE(debugf(TEXT("PlayerEvent::OnEvent -- FuncName='%s'"),*FuncName));
	ActionEvent::OnEvent(Parms);
#if U2_RETAIL
	FNotifyInfo(GetGConsole()->Viewport->Actor,FuncName).SendNotification(Parms);
#else
	FInterfaceNotifyInfo(GetGConsole()->Viewport->Actor,FuncName).SendNotification(Parms);
#endif
	unguard;
}

// Additional PlayerPawnEvent implementation.
void PlayerPawnEvent::OnEvent( void* Parms )
{
	guard(PlayerPawnEvent::OnEvent);
	NOTE(debugf(TEXT("PlayerPawnEvent::OnEvent -- FuncName='%s'"),*FuncName));
	ActionEvent::OnEvent(Parms);
	if( GetGConsole() && GetGConsole()->Viewport->Actor->Pawn )
#if U2_RETAIL
		FNotifyInfo(GetGConsole()->Viewport->Actor->Pawn,FuncName).SendNotification(Parms);
#else
		FInterfaceNotifyInfo(GetGConsole()->Viewport->Actor->Pawn,FuncName).SendNotification(Parms);
#endif
	unguard;
}

// Additional OwnerEvent implementation.
#if U2_RETAIL
void OwnerEvent::OnEvent( void* Parms )
#else
void WeaponEvent::OnEvent( void* Parms )
#endif
{
#if U2_RETAIL
	guard(OwnerEvent::OnEvent);
	NOTE(debugf(TEXT("OwnerEvent::OnEvent -- FuncName='%s'"),*FuncName));
#else
	guard(WeaponEvent::OnEvent);
	NOTE(debugf(TEXT("WeaponEvent::OnEvent -- FuncName='%s'"),*FuncName));
#endif
	ActionEvent::OnEvent(Parms);
#if U2_RETAIL
	UObject* Target = Owner->GetOwner();
	if( Target )
		FNotifyInfo(Target,FuncName).SendNotification(Parms);
#else
	if (!GetGConsole()) return;
	APawn* Pawn = GetGConsole()->Viewport->Actor->Pawn;
	if (!Pawn) return;
	AWeapon* Weapon = Pawn->Weapon;
	if (!Weapon) return;
	FInterfaceNotifyInfo(Weapon,FuncName).SendNotification(Parms);
#endif
	unguard;
}

#if U2_RETAIL
void OwnerEvent::Serialize( FArchive &Ar )
#else
void WeaponEvent::Serialize( FArchive &Ar )
#endif
{
#if U2_RETAIL
	guard(OwnerEvent::Serialize);
	SERIALIZE_PATHED_COMPONENT(OwnerEvent,Owner);
#else
	guard(WeaponEvent::Serialize);
#endif
	Ar << FuncName;
#if !U2_RETAIL
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional PlayerIDEvent implementation.
void PlayerIDEvent::OnEvent( void* Parms )
{
	guard(PlayerIDEvent::OnEvent);
	NOTE(debugf(TEXT("PlayerIDEvent::OnEvent -- FuncName='%s'"),*FuncName));
	ActionEvent::OnEvent(Parms);
	if (!Owner) return;
	UPlayerID* Parent = Owner->GetParentType<UPlayerID>();
	if (!Parent) return;
	APawn* Pawn = Parent->CurrentPawn;
	if (!Pawn) return;
	FInterfaceNotifyInfo(Pawn,FuncName).SendNotification(Parms);
	unguard;
}

void PlayerIDEvent::Serialize( FArchive &Ar )
{
	guard(PlayerIDEvent::Serialize);
	Ar << FuncName;
	SERIALIZE_PATHED_COMPONENT(PlayerIDEvent,Owner);
#endif
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional KeyframeEvent implementation.
void KeyframeEvent::OnEvent( void* Parms )
{
	if(!Parms || Keyframes.Num()==0) return;

	// Once a frame: however many accessors ask, the clock moves once.
#if U2_RETAIL
	INT FrameIndex = GetGConsole()->FrameIndex;
	if( FrameIndex != LastFrameIndex )
	{
#endif
		// Fix ARL: Optimize!
		if( KeyframeDeltaSum < 0.f )
			for( INT i=0; i<Keyframes.Num(); i++ )
				KeyframeDeltaSum += Keyframes(i).Delta;
		if( KeyframeDeltaSum < 0.f )
			return;
		// Note: GRealDeltaTime has been seen as high as 19 seconds just after level transitions
		Delta += appFmod( GRealDeltaTime, KeyframeDeltaSum );	//can use GGameDeltaTime to test with slomo.

		#define NEXT_KEYFRAME ((iCurrent+1)%Keyframes.Num())
		#define PREV_KEYFRAME ((iCurrent+Keyframes.Num()-1)%Keyframes.Num())
		while(Delta>Keyframes(iCurrent).Delta)
			{ Delta-=Keyframes(iCurrent).Delta; iCurrent=NEXT_KEYFRAME; }
#if U2_RETAIL
		Value=appBlend(Keyframes(PREV_KEYFRAME).Value,Keyframes(iCurrent).Value,((FLOAT)Delta)/Keyframes(iCurrent).Delta);
		LastFrameIndex = FrameIndex;
#else
	*(FLOAT*)Parms=appBlend(Keyframes(PREV_KEYFRAME).Value,Keyframes(iCurrent).Value,((FLOAT)Delta)/Keyframes(iCurrent).Delta);
#endif
	}
#if U2_RETAIL
	*(FLOAT*)Parms=Value;
}

// CutsceneTimedEvent implementation.
CutsceneTimedEvent::CutsceneTimedEvent( DWORD Type, FString Sound, FString Text, FLOAT MinDuration )
: ActionEvent(Type), TimeLeft(0.f), Events(NULL)
{
	GetGConsole()->AddActionTickListener(this);

	// Long enough to read the text...
	Duration = Text.Len() * 0.05f + 1.f;

	// ...and to hear the sound (a sound is named Package.Name).
	FString Left=TEXT("");
	FString Right=TEXT("");
	Sound.Split(TEXT("."),&Left,&Right);
	if( Right!=TEXT("") )
	{
		USound* S = Cast<USound>(UObject::StaticLoadObject( USound::StaticClass(), NULL, *Sound, NULL, LOAD_NoWarn, NULL ));
		if( S )
			Duration = Max<FLOAT>( S->GetDuration() + 1.5f, Duration );
		else
			debugf( NAME_Warning, TEXT("Failed to load sound %s"), *Sound );
	}

	Duration = Max( Duration, MinDuration );
}

CutsceneTimedEvent::~CutsceneTimedEvent()
{
	GetGConsole()->RemoveActionTickListener(this);
}

void CutsceneTimedEvent::Tick( float DeltaTime )
{
	if( TimeLeft > 0.f )
	{
		TimeLeft -= DeltaTime;
		if( TimeLeft <= 0.f )
		{
			// (No sound: this stops what the player's interface slot was playing.)
			GetGConsole()->Viewport->Actor->PlaySound( NULL, SLOT_None, 0.f, 1, -1.f, 1.f, 1, 1 );
			TimeLeft = 0.f;
			if( Events )
				Events->OnEvent( NULL );
		}
	}
}

// ExpressionEvent implementation.
// FEAST (Chris Hargrove's lexer/parser library): the drop's MSVC libraries (feast*.lib), or ours (Source/Feast,
// portable) in the retail game. Elsewhere (XMP off MSVC) an expression parses to nothing and leaves its value unchanged.
#if _MSC_VER || U2_RETAIL
#define WITH_FEAST 1
#else
#define WITH_FEAST 0
#endif
#else
// FEAST: the drop's MSVC libraries in the stock-layout build, ours (Source/Feast, portable) elsewhere.
#define WITH_FEAST 1
#endif
#if WITH_FEAST
#include "FeastExpressions.h"
#if U2_RETAIL
#include "StandardFeastNodes.h"
#endif
#include "UIFeastNodes.h"
#else
static FEAST::IPrsNode* ParseExpression( const char* Expression )
{
	static UBOOL Told = 0;
	if( !Told )
	{
		Told = 1;
		debugf( NAME_Warning, TEXT("UI: Exp() expressions are not evaluated in this build (no FEAST parser); first one: %s"), appFromAnsi(Expression) );
	}
	return NULL;
}
#endif
ExpressionEvent::ExpressionEvent( DWORD Type, FString InExpression, UComponent* InOwner )
#if U2_RETAIL
: ActionEvent(Type), Owner(InOwner)
#else
: CachedEvent(Type), Owner(InOwner)
#endif
{
	strcpy(Expression,appToAnsi(*InExpression));
	root = ParseExpression(Expression);
}
#if U2_RETAIL
void ExpressionEvent::OnEvent( void* Parms )
{
#if WITH_FEAST
	DataType Result = *(FLOAT*)Parms;
	if(Parms) EvaluateExpression( root, Result, Owner );
	Result.AsFloat( *(FLOAT*)Parms );
#endif
}
UBOOL ExpressionEvent::NeedsUpdate()
{
	FLOAT FrameIndex = GetGConsole()->FrameIndex;
	if( FrameIndex != LastFrameIndex )
	{
		LastFrameIndex = FrameIndex;
		return true;
	}
	return false;
}
#else
// (CE UI.dll 0x10007dd3) Counts the evaluation in the UI stats.
void ExpressionEvent::OnEvent( void* Parms )
{
	GStats.DWORDStats(GEngineStats.STATS_UI_NumExpressions)++;
#if WITH_FEAST
	DataType Result = *(FLOAT*)Parms;
	EvaluateExpression( root, Result, Owner );
	Result.AsFloat( *(FLOAT*)Parms );
#endif
}
#endif
void ExpressionEvent::Serialize( FArchive &Ar )
{
	SERIALIZE_PATHED_COMPONENT(ExpressionEvent,Owner);

	INT Length;
	if( Ar.IsSaving() )
		Length = strlen( Expression );
	Ar << Length;

	Ar.Serialize( Expression, Length );

	if( Ar.IsLoading() )
		root = ParseExpression(Expression);

	ActionEvent::Serialize(Ar);
}

// Additional GameFlagEvent implementation.
void GameFlagEvent::OnEvent( void* Parms )
{
	// (The stock code never keeps the GameInfo it found in Game, so the flag is looked up at every call.)
	if(!Game)
	{
#if U2_RETAIL
		AGameInfo* G = GetGConsole()->Viewport->Actor->GetLevel()->GetLevelInfo()->Game;
		UProperty* Property = G ? FindField<UProperty>( G->GetClass(), *FlagName ) : NULL;
		if( Property && Property->IsA(UBoolProperty::StaticClass()) )
#else
		Game = GetGConsole()->GetLevel()->Game;
		if(Game)
		{
			UBoolProperty* Property = Cast<UBoolProperty>(FindField<UProperty>( Game->GetClass(), *FlagName ));
			if(Property)
#endif
		{
			FlagOffset = Property->Offset;
#if U2_RETAIL
			FlagMask = ((UBoolProperty*)Property)->BitMask;
#else
				FlagMask = Property->BitMask;
				NOTE(debugf(TEXT("GameFlagEvent: Property=%s Game=%s FlagOffset=%d FlagMask=%d"),Property->GetName(),Game->GetName(),FlagOffset,FlagMask));
			}
			else
			{
				//debugf(NAME_Warning,TEXT("GameFlagEvent: BoolProperty %s not found in %s!"),*FlagName,Game->GetName());
				FlagOffset = -1;
			}
#endif
		}
		else
		{
			FlagOffset = -1;
		}
	}

	if(FlagOffset>=0)
#if U2_RETAIL
		*(UBOOL*)Parms = *(BITFIELD*)((BYTE*)GetGConsole()->Viewport->Actor->GetLevel()->GetLevelInfo()->Game + FlagOffset) & FlagMask;
#else
		*(UBOOL*)Parms = *(BITFIELD*)((BYTE*)Game + FlagOffset) & FlagMask;
#endif
	else
		*(UBOOL*)Parms = Default;
#if !U2_RETAIL
	NOTE(debugf(TEXT("GameFlagEvent: %s"),*(UBOOL*)Parms?TEXT("True"):TEXT("False")));
}

// Additional GRIFlagEvent implementation.
void GRIFlagEvent::OnEvent( void* Parms )
{
	if(!GRI)
	{
		GRI = GetGConsole()->Viewport->Actor->GameReplicationInfo;
		if(GRI)
		{
			UBoolProperty* Property = Cast<UBoolProperty>(FindField<UProperty>( GRI->GetClass(), *FlagName ));
			if(Property)
			{
				FlagOffset = Property->Offset;
				FlagMask = Property->BitMask;
				NOTE(debugf(TEXT("GRIFlagEvent: Property=%s GRI=%s FlagOffset=%d FlagMask=%d"),Property->GetName(),GRI->GetName(),FlagOffset,FlagMask));
			}
			else
			{
				//debugf(NAME_Warning,TEXT("GRIFlagEvent: BoolProperty %s not found in %s!"),*FlagName,GRI->GetName());
				FlagOffset = -1;
			}
		}
		else
		{
			//debugf(NAME_Warning,TEXT("GRIFlagEvent: GameReplicationInfo not found!!"));
			FlagOffset = -1;
		}
	}

	if(FlagOffset>=0)
		*(UBOOL*)Parms = *(BITFIELD*)((BYTE*)GRI + FlagOffset) & FlagMask;
	else
		*(UBOOL*)Parms = Default;

	NOTE(debugf(TEXT("GRIFlagEvent: %s"),*(UBOOL*)Parms?TEXT("True"):TEXT("False")));
#endif
}

// Additional ConsoleCommandEvent implementation.
void PlayerCommandEvent::OnEvent( void* Parms )
{
	guard(PlayerCommandEvent::OnEvent);
	NOTE(debugf(TEXT("PlayerCommandEvent::OnEvent: %s"),*Command));
	ActionEvent::OnEvent(Parms);
	UPlayer* Player = GetGConsole()->Viewport->Actor->Player;
	if (!Player) return;
	FStringOutputDevice StrOut;
//	FString FullCommand = Parms ? FString::Printf(TEXT("%s %s"),*Command,**(FString*)Parms) : Command;
//	Player->Exec( *FullCommand, StrOut );
	Player->Exec( *Command, StrOut );
	if (Parms) *(FString*)Parms = *StrOut;
	unguard;
}
#if !U2_RETAIL
void TriggerEvent::OnEvent( void* Parms )
{
	guard(TriggerEvent::OnEvent);
	NOTE(debugf(TEXT("TriggerEvent::OnEvent: %s"),*Name));
	ActionEvent::OnEvent(Parms);
	APlayerController* PlayerOwner = GetGConsole()->Viewport->Actor;
	if (PlayerOwner)
		PlayerOwner->eventTriggerEvent(Event, PlayerOwner, PlayerOwner->Pawn);
	unguard;
}
#endif

// Additional ComponentNotifyInfo implementation.
UBOOL ComponentNotifyInfo::IsLessThan( const ComponentNotifyInfo* Other ) const
{
	return IsValid() && Other->IsValid() ? GetTarget()->GetAbsDrawOrder() < Other->GetTarget()->GetAbsDrawOrder() : false;
}

void ComponentNotifyInfo::Serialize( FArchive& Ar )
{
	guard(ComponentNotifyInfo::Serialize);
	SERIALIZE_PATHED_COMPONENT(ComponentNotifyInfo,C);
	Ar << A;
	unguard;
}


#if !U2_RETAIL

// Additional RadarMgrEvent implementation.
// (CE UI.dll 0x1000614f)
void RadarMgrEvent::OnEvent( void* Parms )
{
	guard(RadarMgrEvent::OnEvent);
	ActionEvent::OnEvent(Parms);
	if( Owner && ((URadarMgr*)Owner)->CurrentActor )
		FInterfaceNotifyInfo(((URadarMgr*)Owner)->CurrentActor,FuncName).SendNotification(Parms);
	unguard;
}

// (CE UI.dll 0x1000a597)
void RadarMgrEvent::Serialize( FArchive &Ar )
{
	guard(RadarMgrEvent::Serialize);
	Ar << FuncName;
	SERIALIZE_PATHED_COMPONENT(RadarMgrEvent,Owner);
	ActionEvent::Serialize(Ar);
	unguard;
}

// Additional DblClickEvent implementation.
// (CE UI.dll 0x1000884b)
void DblClickEvent::OnEvent( void* Parms )
{
	ActionEvent::OnEvent(Parms);
	if( appSeconds()-LastClickTime < 0.25f )
	{
		Event->OnEvent(Parms);
		LastClickTime = 0.f;
	}
	else LastClickTime = appSeconds();
}

// Additional KeybindTextEvent implementation.
// (CE UI.dll 0x10002392)
void KeybindTextEvent::OnEvent( void* Parms )
{
	guard(KeybindTextEvent::OnEvent);
	ActionEvent::OnEvent(Parms);
	*(FString*)Parms = FString::Printf( *Format, GetGConsole()->Viewport->Input->GetBoundKey(*Binding,0) );
	unguard;
}
#endif
