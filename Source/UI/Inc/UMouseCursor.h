
#define MOUSECURSOR_PARTICLESYSTEMS 0


//////////////////////
// Native variables //
//////////////////////

friend FArchive& operator<<( FArchive& Ar, EMouseAction &A )
{
	return Ar << *(BYTE*)A;
}


#if U2_RETAIL
UClient* Client;		// (retail: the engine's client, kept by SetConsole for its MouseSpeed; at 0xac of the stock class)
#endif
TMap<EMouseAction,NotifyList>* MouseActionListenerTable;
TArray<UComponent*>* LastRelevantComponents;

static FPoint MousePos;


///////////////////////
// UObject overrides //
///////////////////////

void Constructed();
void Destroy();
void Serialize( FArchive &Ar );


////////////////
// Interfaces //
////////////////

void Tick( FLOAT DeltaTime );
void AddMouseActionListener( EMouseAction Action, UComponent* C, ActionEvent* NotifyObj );
void RemoveMouseActionListener( EMouseAction Action, UComponent* C, ActionEvent* NotifyObj );
void RemoveAllMouseActionListeners( EMouseAction Action, UComponent* C );

void DispatchMousePress();
void DispatchMouseRelease();

INT GetMouseIndex();


/////////////
// Helpers //
/////////////

void FindRelevantListeners();


///////////////
// Interface //
///////////////

virtual void SetConsole( UUIConsole* C );


/////////////////////////
// Component overrides //
/////////////////////////

UComponent* GetComponentAtI( const FPoint& P );
FPoint GetScreenCoordsI();
void Update(UPDATE_DEF);
void Import( SectionData Section );

UBOOL ContainsI( const FPoint& P ){ return false; }
UBOOL ContainsAbsI( const FPoint& P ){ return false; }


/////////////////
// MouseEvents //
/////////////////

void UI_CALLBACK MouseMove_Event( void* Parms );
void UI_CALLBACK MousePress_Event( void* Parms );
void UI_CALLBACK MouseRelease_Event( void* Parms );

virtual void MouseAction();
#if !U2_RETAIL

// (A mouse cursor made enabled takes its input actions first.)
void SetEnabledI( UBOOL bEnabled );
#endif


#if MOUSECURSOR_PARTICLESYSTEMS

////////////////////////////
// ParticleSystem support //
////////////////////////////

void SetEnabledI( UBOOL bEnabled );
FVector CalcMouseTrailLocation();

#endif


