//=============================================================================
// U2.h: U2-specific package header
//=============================================================================

#ifndef _INC_U2
#define _INC_U2

/*----------------------------------------------------------------------------
	API.
----------------------------------------------------------------------------*/

#ifndef U2_API
	#define U2_API DLL_IMPORT
#endif

/*-----------------------------------------------------------------------------
	Dependencies.
-----------------------------------------------------------------------------*/

#include "Core.h"
#include "Engine.h"
#include "UI.h"
#include "Legend.h"
#include "ParticleSystems.h"

/*-----------------------------------------------------------------------------
	Debugging.
-----------------------------------------------------------------------------*/

//#define NOTE(func) func
#define NOTE(func)
#define NOTE0(func)
#define NOTE1(func) func

/*-----------------------------------------------------------------------------
	Includes.
-----------------------------------------------------------------------------*/

#if U2_RETAIL
#include "Retail/U2Classes.h"
#else
// The script structs the DLL exports (their constructors, destructors and assignment): the header declares them
// without the API.
struct U2_API FWeaponInfo;
struct U2_API FUserInfoT;
struct U2_API FPlayerEntry;
struct U2_API FServerEntry;
struct U2_API FGameOverScore;
struct U2_API FKickEntry;
struct U2_API FMutatorEntry;
struct U2_API FPlayerEntryLAN;
struct U2_API FRelevantActorEntry;
struct U2_API FServerEntryLAN;
struct U2_API FTeamEntry;
struct U2_API FScoreInfoT;
#include "U2Classes.h"
#endif

#endif //_INC_U2

//-----------------------------------------------------------------------------
//	end of U2.h
//-----------------------------------------------------------------------------

