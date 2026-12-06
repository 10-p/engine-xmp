/*=============================================================================
	ANavigationPoint.h: Class functions residing in the ANavigationPoint class.
	Copyright 2000 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

	virtual INT ProscribedPathTo(ANavigationPoint *Dest);
	virtual void addReachSpecs(APawn * Scout, UBOOL bOnlyChanged=false);
	virtual void PostaddReachSpecs(APawn * Scout) {};
	virtual void InitForPathFinding() {};
	XMP_VIRTUAL void SetupForcedPath(APawn* Scout, UReachSpec* Path) {};
	virtual void ClearPaths();
	virtual void FindBase();
	void PostEditMove();
	void Spawned();
	void Destroy();
	void CleanUpPruned();
	INT PrunePaths();
	UBOOL FindAlternatePath(UReachSpec* StraightPath, INT AccumulatedDistance);
	UReachSpec* GetReachSpecTo(ANavigationPoint *Nav);
	UBOOL ShouldBeBased();
	void CheckForErrors();
	XMP_VIRTUAL UBOOL IsIdentifiedAs(FName ActorName);
	XMP_VIRTUAL UBOOL ReviewPath(APawn* Scout);
	UBOOL CanReach(ANavigationPoint *Dest, FLOAT Dist);
	XMP_VIRTUAL void CheckSymmetry(ANavigationPoint* Other) {};
	XMP_VIRTUAL void ClearForPathFinding();
#if U2_RETAIL
	virtual ADDMYMARKER_RESULT AddMyMarker(AActor *S);
#else
	virtual INT AddMyMarker(AActor *S);
#endif
    XMP_VIRTUAL class AInventorySpot* GetAInventorySpot() { return NULL; } 


