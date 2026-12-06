/*=============================================================================
	Vehicles.cpp: the Vehicles package's names and registration (CE 7710's
	Vehicles.dll). ASCar's functions are in ASCar.cpp.
=============================================================================*/

#include "Vehicles.h"

// Register names.

#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) VEHICLES_API FName VEHICLES_##name;
#define AUTOGENERATE_FUNCTION(cls,idx,name) IMPLEMENT_FUNCTION(cls,idx,name)
#include "VehiclesClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY

//-----------------------------------------------------------------------------
// Package implementation.
//-----------------------------------------------------------------------------

IMPLEMENT_PACKAGE_EX(Vehicles)
{
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name) VEHICLES_##name = FName(TEXT(#name),FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
	#include "VehiclesClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
}
