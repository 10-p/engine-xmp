/*=============================================================================
	AWarpZoneInfo.h: Class functions residing in the AWarpZoneInfo class.
	Copyright 2000 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

#if U2_RETAIL
	virtual ADDMYMARKER_RESULT AddMyMarker(AActor *S);
#else
	virtual INT AddMyMarker(AActor *S);
#endif

