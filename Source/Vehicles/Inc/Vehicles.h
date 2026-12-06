/*=============================================================================
	Vehicles.h: the Vehicles package of XMP's Community Edition (build 7710): the
	C++ of its native class SCar, an SVehicle car (the 3239 drop has no
	Vehicles DLL and no source for it; written from CE's Vehicles.dll).
=============================================================================*/

#ifndef _INC_Vehicles
#define _INC_Vehicles

#ifndef VEHICLES_API
	#define VEHICLES_API DLL_IMPORT
#endif

/*-----------------------------------------------------------------------------
	Dependencies.
-----------------------------------------------------------------------------*/

#include "Core.h"
#include "Engine.h"

/*-----------------------------------------------------------------------------
	The class header, written by CE's own exporter (tools/msvcabi/xmp-dump.sh).
-----------------------------------------------------------------------------*/

// The script structs the DLL exports (their constructors and assignment): the header declares them without the API.
struct VEHICLES_API FSCarState;

#include "VehiclesClasses.h"

#endif
