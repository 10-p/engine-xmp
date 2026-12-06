/*=============================================================================
	APickup.h.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

	// Constructors.
	APickup() {}

	// AActor interface.
	INT* GetOptimizedRepList( BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel );
#if U2_RETAIL
	virtual ADDMYMARKER_RESULT AddMyMarker(AActor *S);
#else
	virtual INT AddMyMarker(AActor *S);
#endif
	XMP_VIRTUAL void ClearMarker();
	virtual void CheckForErrors();
/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

