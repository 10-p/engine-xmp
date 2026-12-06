
////////////////
// Interfaces //
////////////////

virtual void Tick( FLOAT DeltaTime ){}

#if !U2_RETAIL
/////////////
// Helpers //
/////////////

UConsole*			GetConsole();
UUIConsole*			GetUIConsole();
APlayerController*	GetPlayerOwner();
DOUBLE				GetTimeSeconds();
UClient*			GetClient();
#endif
