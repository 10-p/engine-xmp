/*=============================================================================
	UnRoute.cpp: Unreal AI routing code.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* ...

	The routing of the retail Unreal II: Epic's of build 829 with Legend's
	changes (reach constraints, path cost multipliers of the pawn, costs and
	teams of reach specs). Written from the stock Engine.dll; each function
	names its stock address.
=============================================================================*/

#include "EnginePrivate.h"
#include "UnPath.h"

// The squared distance within which path nodes are anchors, and which the reach tests of the search allow.
#if U2_RETAIL
#define MAXANCHORDISTSQ 1440000.f
#endif

//
// The first of the nodes (nearest first) that the pawn sees and can reach. (Stock 0x10415200.)
//
ANavigationPoint* FSortedPathList::findStartAnchor(APawn *Searcher) 
{
	guard(FSortedPathList::findStartAnchor);

	// see which nodes are visible and reachable
	FCheckResult Hit(1.f);
	for ( INT i=0; i<numPoints; i++ )
	{
		Searcher->GetLevel()->SingleLineCheck( Hit, Searcher, Path[i]->Location, Searcher->Location, TRACE_World|TRACE_StopAtFirstHit );
		if ( Hit.Actor )
			Searcher->GetLevel()->SingleLineCheck( Hit, Searcher, Path[i]->Location + FVector(0.f,0.f, Path[i]->CollisionHeight), Searcher->Location + FVector(0.f,0.f, Searcher->CollisionHeight), TRACE_World|TRACE_StopAtFirstHit );
#if U2_RETAIL
		if ( !Hit.Actor && Searcher->actorReachable(Path[i], 1, 1, MAXANCHORDISTSQ) )
#else
		if ( !Hit.Actor && Searcher->actorReachable(Path[i], 1, 0) )
#endif
			return Path[i];
	}
	return NULL;
	unguard;
}

//
// The first of the nodes from which the end is seen and reached; bReachable tells that it is. With bAnyVisible,
// failing that, the first node the pawn fits at that sees the end. (Stock 0x104153f0.)
//
#if U2_RETAIL
ANavigationPoint* FSortedPathList::findEndAnchor(APawn *Searcher, AActor *GoalActor, FVector EndLocation, UBOOL bAnyVisible, UBOOL& bReachable ) 
#else
ANavigationPoint* FSortedPathList::findEndAnchor(APawn *Searcher, AActor *GoalActor, FVector EndLocation, UBOOL bAnyVisible, UBOOL bOnlyCheckVisible ) 
#endif
{
	guard(FSortedPathList::findEndAnchor);
#if !U2_RETAIL
	if ( bOnlyCheckVisible && !bAnyVisible )
		return NULL;
#endif

	ANavigationPoint* NearestVisible = NULL;
	ULevel* MyLevel = Searcher->GetLevel();
	FVector RealLoc = Searcher->Location;
#if U2_RETAIL
	bReachable = 0;
#endif

	// now see from which nodes EndLocation is visible and reachable
	FCheckResult Hit(1.f);
	for ( INT i=0; i<numPoints; i++ )
	{
		MyLevel->SingleLineCheck( Hit, Searcher, EndLocation, Path[i]->Location, TRACE_World|TRACE_StopAtFirstHit );
		if ( Hit.Actor )
		{
			if ( GoalActor )
				MyLevel->SingleLineCheck( Hit, Searcher, EndLocation + FVector(0.f,0.f,GoalActor->CollisionHeight), Path[i]->Location  + FVector(0.f,0.f, Path[i]->CollisionHeight), TRACE_World|TRACE_StopAtFirstHit );
			else
				MyLevel->SingleLineCheck( Hit, Searcher, EndLocation, Path[i]->Location  + FVector(0.f,0.f, Path[i]->CollisionHeight), TRACE_World|TRACE_StopAtFirstHit );
		}
		if ( !Hit.Actor )
		{
			// (the pawn stands on the node: lifted by its own height, less the node's when the node has a base)
#if U2_RETAIL
			FLOAT Up = Searcher->CollisionHeight;
			if ( Path[i]->Base )
				Up -= Path[i]->CollisionHeight;
			FVector AdjustedDest = Path[i]->Location + FVector(0.f,0.f,Up);
#else
			if ( bOnlyCheckVisible )
				return Path[i];
			FVector AdjustedDest = Path[i]->Location;
			AdjustedDest.Z = AdjustedDest.Z + Searcher->CollisionHeight - Path[i]->CollisionHeight;
#endif
			if ( MyLevel->FarMoveActor(Searcher,AdjustedDest,1,1) )
			{
#if U2_RETAIL
				if ( GoalActor ? Searcher->actorReachable(GoalActor,1,1,MAXANCHORDISTSQ) : Searcher->pointReachable(EndLocation,1,MAXANCHORDISTSQ) )
#else
				if ( GoalActor ? Searcher->actorReachable(GoalActor,1,0) : Searcher->pointReachable(EndLocation, 1) )
#endif
				{
					MyLevel->FarMoveActor(Searcher, RealLoc, 1, 1);
#if U2_RETAIL
					bReachable = 1;
#endif
					return Path[i];
				}
				else if ( bAnyVisible && !NearestVisible )
					NearestVisible = Path[i];
			}
		}
	}

	if ( Searcher->Location != RealLoc )
		MyLevel->FarMoveActor(Searcher, RealLoc, 1, 1);

	return NearestVisible;
	unguard;
}

// (Stock 0x10414ee0.)
UBOOL APawn::ValidAnchor()
{
	guard(APawn::ValidAnchor);
#if U2_RETAIL
	if ( Anchor && !Anchor->bBlocked && ReachedDestination(Anchor->Location-Location,Anchor,0) )
#else
	if ( Anchor && !Anchor->bBlocked && ReachedDestination(Anchor->Location-Location,Anchor) )
	{
		LastValidAnchorTime = Level->TimeSeconds;
		LastAnchor = Anchor;
#endif
		return true;
#if !U2_RETAIL
	}
#endif
	return false;
	unguard;
}
#if !U2_RETAIL
typedef FLOAT ( *NodeEvaluator ) (ANavigationPoint*, APawn*, FLOAT);
#endif

// (Stock 0x10414fd0.)
static FLOAT FindEndPoint( ANavigationPoint* CurrentNode, APawn* seeker, FLOAT bestWeight )
{
	if ( CurrentNode->bEndPoint )
#if !U2_RETAIL
	{
#endif
		return 1.f;
#if !U2_RETAIL
	}
#endif
	else
		return 0.f;
}

// (Stock 0x104150e0.)
#if U2_RETAIL
void APawn::clearPath( ANavigationPoint* Node )
{
	guard(APawn::clearPath);
	Node->bEndPoint = 0;
	Node->visitedWeight = 10000000;
	Node->nextOrdered = NULL;
	Node->prevOrdered = NULL;
	Node->previousPath = NULL;
	if ( Node->bSpecialCost )
		Node->cost = Node->eventSpecialCost(this);
	else
		Node->cost = Node->ExtraCost;
	unguard;
}

// (Stock 0x10415170.)
void APawn::clearPaths()
{
	guard(APawn::clearPaths);
	for ( ANavigationPoint* Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		clearPath(Nav);
	unguard;
}

//
// What a node costs this pawn: its cost, and what the pawn's SpecialNavigationList adds for nodes that are not
// of the listed classes. (Stock 0x104157d0.)
//
INT APawn::GetNodeCost( ANavigationPoint* Node )
{
	guard(APawn::GetNodeCost);
	if ( bSpecialNavigation && SpecialNavigationList.Num() > 0 )
	{
		INT Extra = 0;
		for ( INT i=0; i<SpecialNavigationList.Num(); i++ )
			if ( !Node->GetClass()->IsChildOf(SpecialNavigationList(i).NPClass) )
				Extra += SpecialNavigationList(i).NPCost;
		return Node->cost + Extra;
	}
	return Node->cost;
	unguard;
}

/* findPathToward()
The path to an actor or a point (NodeEval NULL), or to the best node by NodeEval. Returns the distance (or the
weight of the node found), 0 when there is no path; the path is in the controller's RouteCache.
bClearPaths: the nodes still carry an earlier search. bCanReachGoal (out, stock's last parameter) says that the
end anchor reaches the goal itself.
(Stock 0x10416090.)
*/
FLOAT APawn::findPathToward(AActor *goal, FVector GoalLocation, NodeEvaluator NodeEval, UBOOL bClearPaths, UBOOL bUseSpecialCollisionPaths, FLOAT BestWeight, UBOOL& bCanReachGoal)
#else
FLOAT APawn::findPathToward(AActor *goal, FVector GoalLocation, NodeEvaluator NodeEval, FLOAT BestWeight, UBOOL bWeightDetours)
#endif
{
	guard(APawn::findPathToward);

#if U2_RETAIL
	bCanReachGoal = 1;
#endif
	NextPathRadius = 0.f;
#if U2_RETAIL
	if ( !Level->NavigationPointList )
	{
		debugf( NAME_Warning, TEXT("APawn::findPathToward -- Level (%s) has no paths in it!?"), Level->GetFullName() );
#else
	if ( !Level->NavigationPointList || (FindAnchorFailedTime == Level->TimeSeconds) || !Controller )
#endif
		return 0.f;
#if U2_RETAIL
	}
#endif

	int bSpecifiedEnd = (NodeEval == NULL);

	// a falling pawn is sought where it will land
#if U2_RETAIL
	if ( goal && (Physics != PHYS_Flying) && goal->IsA(APawn::StaticClass()) && (goal->Physics == PHYS_Falling) )
	{
		FVector GoalRealLocation = goal->Location;
		goal->FallLanding( goal->Velocity, ((APawn*)goal)->MaxFallSpeed, 1 );
		GoalLocation = goal->Location;
		GetLevel()->FarMoveActor( goal, GoalRealLocation, 1, 1 );
		if ( (GoalLocation - Location).Size2D() < 2.f * CollisionRadius + goal->CollisionRadius )
			GoalLocation = Location;
		goal = NULL;
	}
#else
	UBOOL bOnlyCheckVisible = false;
#endif

	FVector RealLocation = Location;
#if U2_RETAIL
	ANavigationPoint * EndAnchor = NULL;
#else
	ANavigationPoint * EndAnchor = Cast<ANavigationPoint>(goal);
#endif
	FLOAT EndDist=0, StartDist=0;

	if ( goal )
#if !U2_RETAIL
		GoalLocation = goal->Location;

	// find EndAnchor (destination path on navigation network)
	if ( goal && !EndAnchor )
#endif
	{
#if U2_RETAIL
		GoalLocation = goal->Location;

		// a walking pawn goes for the place under the goal where it stands
		if ( Physics == PHYS_Walking )
#else
		if ( goal->IsAPawn() )
#endif
		{
#if U2_RETAIL
			FLOAT Up = CollisionHeight;
			if ( goal->Base )
				Up -= goal->CollisionHeight;
			if ( GetLevel()->FarMoveActor( this, GoalLocation + FVector(0.f,0.f,Up), 1, 0 ) )
#else
			APawn* PawnGoal = Cast<APawn>(goal);
			if ( PawnGoal->ValidAnchor() )
#endif
			{
#if U2_RETAIL
				if ( !goal->Base )
#else
				EndAnchor = PawnGoal->Anchor;
				EndDist = (EndAnchor->Location - GoalLocation).Size();
			}
			else
#endif
				{
#if U2_RETAIL
					FCheckResult Hit(1.f);
					GetLevel()->MoveActor( this, FVector(0.f,0.f,-1000.f), Rotation, Hit, 1, 1 );
#else
				AAIController *AI = Cast<AAIController>(PawnGoal->Controller);
				if ( AI && (AI->GetStateFrame()->LatentAction == UCONST_LATENT_MOVETOWARD) )  
					EndAnchor = Cast<ANavigationPoint>(AI->MoveTarget);
#endif
				}
#if U2_RETAIL
				GoalLocation = Location;
				GetLevel()->FarMoveActor( this, RealLocation, 1, 1 );
#else
			if ( !EndAnchor && PawnGoal->LastAnchor && (Anchor != PawnGoal->LastAnchor) && (Level->TimeSeconds - PawnGoal->LastValidAnchorTime < 0.25f) 
				&& PawnGoal->Controller && PawnGoal->Controller->LineOfSightTo(PawnGoal->LastAnchor) )
			{
				EndAnchor = PawnGoal->LastAnchor;
				EndDist = (EndAnchor->Location - GoalLocation).Size();
			}
			
			if ( !EndAnchor && (PawnGoal->Physics == PHYS_Falling) )
			{
				if ( PawnGoal->LastAnchor && (Anchor != PawnGoal->LastAnchor) && (Level->TimeSeconds - PawnGoal->LastValidAnchorTime < 1.f) 
					 && PawnGoal->Controller && PawnGoal->Controller->LineOfSightTo(PawnGoal->LastAnchor) )
				{
					EndAnchor = PawnGoal->LastAnchor;
					EndDist = (EndAnchor->Location - GoalLocation).Size();
				}
				else
					bOnlyCheckVisible = true;
			}
			if ( !EndAnchor )
			{
				APlayerController *PC = Cast<APlayerController>(PawnGoal->Controller);
				if ( PC && (PawnGoal->Location == PC->FailedPathStart) )
					bOnlyCheckVisible = true;
#endif
			}
		}

		// find EndAnchor (destination path on navigation network)
#if U2_RETAIL
		if ( goal->IsA(ANavigationPoint::StaticClass()) )
			EndAnchor = Cast<ANavigationPoint>(goal);
		else if ( goal->IsA(APawn::StaticClass()) && ((APawn*)goal)->ValidAnchor() )
#else
		else
#endif
		{
#if U2_RETAIL
			EndAnchor = ((APawn*)goal)->Anchor;
#else
			ACarriedObject *Flag = Cast<ACarriedObject>(goal); 
			if ( Flag )
			{
				if ( Flag->LastAnchor && (Level->TimeSeconds - Flag->LastValidAnchorTime < 0.25f) )
				{
					EndAnchor = Flag->LastAnchor;
#endif
			EndDist = (EndAnchor->Location - GoalLocation).Size();
#if !U2_RETAIL
				}
				else if ( Flag->Physics == PHYS_Falling )
					bOnlyCheckVisible = true;
			}
			else if ( goal->Physics == PHYS_Falling )
				bOnlyCheckVisible = true;
#endif
		}
	}

	if ( !ValidAnchor() )
		Anchor = NULL;

	if ( !Anchor || (!EndAnchor && bSpecifiedEnd) )
	{
#if !U2_RETAIL
		FCheckResult Hit(1.f);
#endif
		// find anchors (and clear the nodes on the way)
		FSortedPathList StartPoints, DestPoints;
#if !U2_RETAIL
		int dist;
#endif
		for ( ANavigationPoint *Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		{
#if U2_RETAIL
			if ( bClearPaths )
				clearPath(Nav);
#else
			Nav->ClearForPathFinding();
#endif
			if ( !Nav->bBlocked )
			{
#if U2_RETAIL
				if ( !Anchor && (Nav->PathOutCount > 0) )
#else
				if ( !Anchor )
#endif
				{
#if U2_RETAIL
					FLOAT DistSq = (Location - Nav->Location).SizeSquared();
					if ( DistSq < MAXANCHORDISTSQ )
						StartPoints.addPath(Nav, (INT)DistSq);
#else
					dist = appRound((Location - Nav->Location).SizeSquared());
					if ( dist < MAXPATHDISTSQ ) 
						StartPoints.addPath(Nav, dist);
#endif
				}
#if U2_RETAIL
				if ( !EndAnchor && bSpecifiedEnd && (Nav->PathInCount > 0) )
#else
				if ( !EndAnchor && bSpecifiedEnd )
#endif
				{
#if U2_RETAIL
					FLOAT DistSq = (GoalLocation - Nav->Location).SizeSquared();
					if ( DistSq < MAXANCHORDISTSQ )
						DestPoints.addPath(Nav, (INT)DistSq);
#else
					dist = appRound((GoalLocation - Nav->Location).SizeSquared());
					if ( dist < MAXPATHDISTSQ )  
						DestPoints.addPath(Nav, dist);
#endif
				}
			}
		}

		if ( !Anchor )
		{
			if ( StartPoints.numPoints > 0 )
#if !U2_RETAIL
				Anchor = StartPoints.findStartAnchor(this);
			if ( !Anchor )
#endif
			{
#if U2_RETAIL
				Anchor = StartPoints.findStartAnchor(this);
				if ( !Anchor && ConstrainedReachability() )
#else
				FindAnchorFailedTime = Level->TimeSeconds;
				return 0.f;
			}
			LastValidAnchorTime = Level->TimeSeconds;
			LastAnchor = Anchor;
			StartDist = (Anchor->Location - Location).Size();
			if ( Abs(Anchor->Location.Z - Location.Z) < ::Max(CollisionHeight,Anchor->CollisionHeight) )
#endif
				{
					// (Legend) once more without the limits on the pawn's jumps
#if U2_RETAIL
					ConstrainedReachabilityT Saved;
					SaveReachabilityConstraints( Saved );
					ClearReachabilityConstraints();
					Anchor = StartPoints.findStartAnchor(this);
					RestoreReachabilityConstraints( Saved );
#else
				FLOAT StartDist2D = (Anchor->Location - Location).Size2D();
				if ( StartDist2D <= CollisionRadius + Anchor->CollisionRadius )
				StartDist = 0.f;
#endif
				}
#if U2_RETAIL
			}
			if ( !Anchor )
				return 0.f;
			StartDist = (Anchor->Location - Location).Size();
			if ( StartDist <= Anchor->CollisionRadius + CollisionRadius )
				StartDist = 0.f;
#endif
		}

		if ( !EndAnchor && bSpecifiedEnd )
		{
#if U2_RETAIL
			if ( DestPoints.numPoints <= 0 )
				return 0.f;
			UBOOL bAnyVisible = (goal && Controller->AcceptNearbyPath(goal)) ? 1 : 0;
			EndAnchor = DestPoints.findEndAnchor( this, goal, GoalLocation, bAnyVisible, bCanReachGoal );
#else
			if ( DestPoints.numPoints > 0 )
				EndAnchor = DestPoints.findEndAnchor(this, goal, GoalLocation, (goal && Controller->AcceptNearbyPath(goal)), bOnlyCheckVisible );
#endif
			if ( !EndAnchor )
				return 0.f;
#if !U2_RETAIL
			if ( goal )
			{
				if ( goal->IsAPawn() )
				{
					APawn* PawnGoal = Cast<APawn>(goal);
					PawnGoal->LastValidAnchorTime = Level->TimeSeconds;
					PawnGoal->LastAnchor = EndAnchor;
				}
				else
				{
					ACarriedObject *Flag = Cast<ACarriedObject>(goal); 
					if ( Flag )
					{
						Flag->LastValidAnchorTime = Level->TimeSeconds;
						Flag->LastAnchor = EndAnchor;
					}
				}
			}
#endif
			EndDist = (EndAnchor->Location - GoalLocation).Size();
		}

		if ( EndAnchor == Anchor )
		{
			// no way needed: go to the goal itself, or to the anchor first
#if U2_RETAIL
			UBOOL bGoToGoal = 0;
			if ( ReachedDestination( Anchor->Location - Location, Anchor, 0 ) )
#else
			INT PassedAnchor = 0;

			if ( ReachedDestination(Anchor->Location - Location, goal) )
#endif
			{
#if U2_RETAIL
				bGoToGoal = 1;
#else
				PassedAnchor = 1;
#endif
				if ( !goal )
					return 0.f;
			}
#if U2_RETAIL
			else if ( bCanReachGoal )
#else
			else
#endif
			{
				// the anchor is not on the way when the goal lies on our side of it
#if U2_RETAIL
				FVector ToGoal = (GoalLocation - Anchor->Location).SafeNormal();
				FVector ToUs = (Location - Anchor->Location).SafeNormal();
				if ( (ToUs | ToGoal) > 0.9f )
					bGoToGoal = 1;
#else
				FVector GoalAnchor = GoalLocation - Anchor->Location;
				GoalAnchor = GoalAnchor.SafeNormal();
				FVector ThisAnchor = Location - Anchor->Location;
				ThisAnchor = ThisAnchor.SafeNormal();
				if ( (ThisAnchor | GoalAnchor) > 0.9 )
					PassedAnchor = 1;
#endif
			}
#if U2_RETAIL
			if ( bCanReachGoal && bGoToGoal )
#else
			if ( PassedAnchor )
#endif
				Controller->RouteCache[0] = goal;
			else
				Controller->RouteCache[0] = Anchor;
			return (GoalLocation - Location).Size();
		}
	}
#if U2_RETAIL
	else if ( bClearPaths )
		clearPaths();

	clearPath(Anchor);
#else
	else
	{
		for ( ANavigationPoint *Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
			Nav->ClearForPathFinding();
	}
#endif
	if ( EndAnchor )
		EndAnchor->bEndPoint = 1;

	GetLevel()->FarMoveActor(this, RealLocation, 1, 1);
#if U2_RETAIL
	Anchor->visitedWeight = (INT)StartDist;
#else
	Anchor->visitedWeight = appRound(StartDist);
#endif
	if ( bSpecifiedEnd )
		NodeEval = &FindEndPoint;
#if U2_RETAIL
	ANavigationPoint* BestDest = breadthPathTo( NodeEval, Anchor, calcMoveFlags(), bUseSpecialCollisionPaths, &BestWeight );
	if ( !BestDest )
		return 0.f;
#else
	ANavigationPoint* BestDest = breadthPathTo(NodeEval,Anchor,calcMoveFlags(),&BestWeight, bWeightDetours);
	if ( BestDest )
	{
#endif
	Controller->SetRouteCache( BestDest, StartDist, EndDist );
	return BestWeight;
#if !U2_RETAIL
	}
	return 0.f;
#endif
	unguard;
}

// (Stock 0x10414ff0.)
void FSortedPathList::addPath(ANavigationPoint *node, INT dist)
{
	guard(FSortedPathList::addPath);
	int n=0; 
	if ( numPoints > 8 )
	{
		if ( dist > Dist[numPoints/2] )
		{
			n = numPoints/2;
			if ( (numPoints > 16) && (dist > Dist[n + numPoints/4]) )
				n += numPoints/4;
		}
		else if ( (numPoints > 16) && (dist > Dist[numPoints/4]) )
			n = numPoints/4;
	}

	while ((n < numPoints) && (dist > Dist[n]))
		n++;

	if (n < MAXSORTED)
	{
		ANavigationPoint *nextPath = Path[n];
		FLOAT nextDist = Dist[n];
		Path[n] = node;
		Dist[n] = dist;
		if (numPoints < MAXSORTED)
			numPoints++;
		n++;
		while (n < numPoints) 
		{
			ANavigationPoint *afterPath = Path[n];
			FLOAT afterDist = Dist[n];
			Path[n] = nextPath;
			Dist[n] = appRound(nextDist);
			nextPath = afterPath;
			nextDist = afterDist;
			n++;
		}
	}
	unguard;
}

//-------------------------------------------------------------------------------------------------
/* breadthPathTo()
Breadth First Search through navigation network
starting from path bot is on.

Return when NodeEval function returns 1
*/

/* FindBestPathToward() assumes the desired destination is not directly reachable. 
It tries to set Destination to the location of the best waypoint, and returns true if successful
(Stock 0x10415850. bUseSpecialCollisionPaths lets reach specs marked bSpecialCollision through.)
*/
#if U2_RETAIL
ANavigationPoint* APawn::breadthPathTo(NodeEvaluator NodeEval, ANavigationPoint *start, int moveFlags, UBOOL bUseSpecialCollisionPaths, FLOAT *Weight)
#else
ANavigationPoint* APawn::breadthPathTo(NodeEvaluator NodeEval, ANavigationPoint *start, int moveFlags, FLOAT *Weight, UBOOL bWeightDetours)
#endif
{
	guard(APawn::breadthPathTo);

	ANavigationPoint* currentnode = start;
	ANavigationPoint* nextnode = NULL;
	ANavigationPoint* BinTree = currentnode;
	ANavigationPoint* BestDest = NULL;

#if U2_RETAIL
	INT iRadius = (INT)CollisionRadius;
	INT iHeight = (INT)CollisionHeight;
	INT iMaxFallSpeed = (INT)MaxFallSpeed;
#else
	INT iRadius = appFloor(CollisionRadius);
	INT iHeight = appFloor(CollisionHeight);
	INT iMaxFallSpeed = appFloor(MaxFallSpeed);
	FLOAT CrouchMultiplier = CROUCHCOSTMULTIPLIER * 1.f/WalkingPct;
#endif
	if ( bCanCrouch )
	{
#if U2_RETAIL
		iHeight = (INT)CrouchHeight;
		iRadius = (INT)CrouchRadius;
#else
		iHeight = appFloor(CrouchHeight);
		iRadius = appFloor(CrouchRadius);
#endif
	}
	int p = 0;
	int n = 0;
	int realSplit = 1;
#if !U2_RETAIL
	if ( Controller )
		Controller->eventSetupSpecialPathAbilities();
#endif

	while ( currentnode )
	{
		FLOAT thisWeight = (*NodeEval)(currentnode, this, *Weight);
		if ( thisWeight > *Weight )
		{
			*Weight = thisWeight;
			BestDest = currentnode;
		}
		if ( *Weight >= 1.f )
#if U2_RETAIL
			return BestDest;
#else
			return CheckDetour(BestDest, start, bWeightDetours);
#endif
		if ( n++ > 250 )
		{
			if ( *Weight > 0 )
#if U2_RETAIL
				return BestDest;
#else
				return CheckDetour(BestDest, start, bWeightDetours);
#endif
			else
				n = 200;
		}
#if !U2_RETAIL
		INT nextweight = 0;
#endif
		if ( !currentnode->bBlocked && !HurtByVolume(currentnode) )
		{
			for ( INT i=0; i<currentnode->PathList.Num(); i++ )
			{
#if !U2_RETAIL
				ANavigationPoint* endnode = NULL;
#endif
				UReachSpec *spec = currentnode->PathList(i);
#if U2_RETAIL
				if ( spec->DisabledCount > 0 )
					continue;
				if ( spec->DisabledCount < 0 )
#else
				if ( spec && spec->supports(iRadius, iHeight, moveFlags, iMaxFallSpeed) && spec->End )
#endif
				{
#if U2_RETAIL
					debugf( TEXT("Warning: spec between %s and %s has DisabledCount=%d (ExtraCost=%d)"), spec->Start ? spec->Start->GetName() : TEXT("NA"), spec->End ? spec->End->GetName() : TEXT("NA"), spec->DisabledCount, spec->ExtraCost );
					spec->DisabledCount = 0;
				}
				if ( spec->ExtraCost < 0 )
				{
					debugf( TEXT("Warning: spec between %s and %s has ExtraCost=%d (DisabledCount=%d )"), spec->Start ? spec->Start->GetName() : TEXT("NA"), spec->End ? spec->End->GetName() : TEXT("NA"), spec->ExtraCost, spec->DisabledCount );
					spec->ExtraCost = 0;
				}
				if ( spec->bSpecialCollision && !bUseSpecialCollisionPaths )
					continue;

				// (Legend) the spec's extra cost: not for pawns that ignore it, a quarter for the spec's own team
				INT CostAdjust = 0;
				if ( bIgnoreExtraCosts )
					CostAdjust = -spec->ExtraCost;
				else if ( (spec->SpecialTeamNumber >= 0) && CompareTeams( NULL, spec->SpecialTeamNumber, 0 ) )
					CostAdjust = (INT)(spec->ExtraCost * -0.75);

				INT SpecialCost = 0;
				if ( spec->bSpecialPath && !Controller->eventSpecialPathing( spec, SpecialCost ) )
					continue;

				if ( spec->supports(iRadius, iHeight, moveFlags, iMaxFallSpeed) )
				{
					ANavigationPoint* endnode = spec->End;

					// (Legend) the pawn's cost multipliers for the kinds of path
					FLOAT Multiplier = 1.f;
					if ( spec->CollisionHeight <= GetClass()->GetDefaultActor()->CollisionHeight )
						Multiplier = CrouchCostMultiplier / Max( WalkingPct, 0.01f );
					if ( spec->reachFlags & R_FLY )
						Multiplier *= FlyCostMultiplier;
					if ( spec->reachFlags & R_JUMP )
						Multiplier *= JumpCostMultiplier;
					if ( spec->reachFlags & R_LADDER )
						Multiplier *= LadderCostMultiplier;
					if ( spec->reachFlags & R_SWIM )
						Multiplier *= SwimCostMultiplier;
					if ( spec->reachFlags & R_DOOR )
						Multiplier *= DoorCostMultiplier;

					INT NodeCost = GetNodeCost(endnode);
					INT nextweight = (INT)( spec->Distance * Multiplier + spec->ExtraCost + NodeCost + SpecialCost + CostAdjust );
#else
					endnode = spec->End;
					if ( spec->bForced && endnode->bSpecialForced )
						nextweight = spec->Distance + endnode->eventSpecialCost(this,spec);
					else if( spec->CollisionHeight >= GetClass()->GetDefaultActor()->CollisionHeight )
						nextweight = spec->Distance + endnode->cost;
					else
						nextweight = CrouchMultiplier * spec->Distance + endnode->cost;
#endif
					
					int newVisit = nextweight + currentnode->visitedWeight; 
					if ( endnode->visitedWeight > newVisit )
					{
						endnode->previousPath = currentnode;
						if ( endnode->prevOrdered ) //remove from old position
						{
							endnode->prevOrdered->nextOrdered = endnode->nextOrdered;
							if (endnode->nextOrdered)
								endnode->nextOrdered->prevOrdered = endnode->prevOrdered;
							if ( BinTree == endnode )
							{
								if ( endnode->prevOrdered->visitedWeight > newVisit )
									BinTree = endnode->prevOrdered;
							}
							else if ( (endnode->visitedWeight > BinTree->visitedWeight)
								&& (newVisit < BinTree->visitedWeight) )
								realSplit--;	
						}
						else if ( newVisit > BinTree->visitedWeight )
							realSplit++;
						else
							realSplit--;
						endnode->visitedWeight = newVisit;
						if (  BinTree->visitedWeight < endnode->visitedWeight )
							nextnode = BinTree;
						else
							nextnode = currentnode;
						int numList = 0;
						while ( nextnode->nextOrdered && (nextnode->nextOrdered->visitedWeight < endnode->visitedWeight) )
						{
							if ( numList++ > 500 )
#if !U2_RETAIL
							{
#endif
								return NULL;
#if !U2_RETAIL
							}
#endif
							nextnode = nextnode->nextOrdered;
						}
						if (nextnode->nextOrdered != endnode)
						{
							if (nextnode->nextOrdered)
								nextnode->nextOrdered->prevOrdered = endnode;
							endnode->nextOrdered = nextnode->nextOrdered;
							nextnode->nextOrdered = endnode;
							endnode->prevOrdered = nextnode;
						}
					}
				}
			}
		}
		realSplit++;
#if U2_RETAIL
		int move = (INT)(0.5 * realSplit);
#else
		int move = appFloor(0.5f * realSplit);
#endif
		while ( p < move )
		{
			p++;
			if (BinTree->nextOrdered)
				BinTree = BinTree->nextOrdered;
		}
		currentnode = currentnode->nextOrdered;
#if !U2_RETAIL
	}
	return CheckDetour(BestDest, start, bWeightDetours);
	unguard;
}

ANavigationPoint* APawn::CheckDetour(ANavigationPoint* BestDest, ANavigationPoint* Start, UBOOL bWeightDetours)
{
	guard(APawn::CheckDetour);

	if ( !bWeightDetours || !Start || !BestDest || (Start == BestDest) || !Anchor )
		return BestDest;

	ANavigationPoint* DetourDest = NULL;
	FLOAT DetourWeight = 0.f;

	// FIXME - mark list to ignore (if already in route)
	for ( INT i=0; i<Anchor->PathList.Num(); i++ )
	{
		UReachSpec *spec = Anchor->PathList(i);
		if ( spec->End->visitedWeight < 2.f * MAXPATHDIST )
		{
			UReachSpec *Return = spec->End->GetReachSpecTo(Anchor);
			if ( Return && !Return->bForced )
			{
				FLOAT NewDetourWeight = spec->End->eventDetourWeight(this,spec->End->visitedWeight);
				if ( NewDetourWeight > DetourWeight )
					DetourDest = spec->End;
			}
		}
	}
	if ( !DetourDest )
	return BestDest;

	ANavigationPoint *FirstPath = BestDest;
	// check that detourdest doesn't occur in route
	for ( ANavigationPoint *Path=BestDest; Path!=NULL; Path=Path->previousPath )
	{
		FirstPath = Path;
		if ( Path == DetourDest )
			return BestDest;
	}

	// check that AI really wants to detour
	if ( !Controller )
		return BestDest;
	Controller->RouteGoal = BestDest;
	Controller->RouteDist = BestDest->visitedWeight;
	if ( !Controller->eventAllowDetourTo(DetourDest) )
		return BestDest;

	// add detourdest to start of route
	if ( FirstPath != Anchor )
	{
		FirstPath->previousPath = Anchor;
		Anchor->previousPath = DetourDest;
		DetourDest->previousPath = NULL;
	}
	else 
	{
		for ( ANavigationPoint *Path=BestDest; Path!=NULL; Path=Path->previousPath )
			if ( Path->previousPath == Anchor )
			{
				Path->previousPath = DetourDest;
				DetourDest->previousPath = Anchor;
				break;
			}
#endif
	}
	return BestDest;
	unguard;
}

// (Stock 0x10415d70.)
void AController::SetRouteCache(ANavigationPoint *EndPath, FLOAT StartDist, FLOAT EndDist)
{
	guard(AController::SetRouteCache);

	RouteGoal = EndPath;
	if ( !EndPath )
		return;
	RouteDist = EndPath->visitedWeight + EndDist;

	// reverse order of linked node list
	EndPath->nextOrdered = NULL;
	while ( EndPath->previousPath )
	{
		EndPath->previousPath->nextOrdered = EndPath;
		EndPath = EndPath->previousPath;
	}
	// if the pawn is on the start node, then the first node in the path should be the next one

	if ( Pawn && (StartDist > 0.f) )
	{
		// check if second node on path is a better destination
		if ( EndPath->nextOrdered )
		{
			FLOAT TwoDist = (Pawn->Location - EndPath->nextOrdered->Location).Size();
			FLOAT PathDist = (EndPath->Location - EndPath->nextOrdered->Location).Size();
			if ( (TwoDist < 0.75f * MAXPATHDIST) && (TwoDist < PathDist) 
				&& ((Level->NetMode != NM_Standalone) || (Level->TimeSeconds - Pawn->LastRenderTime < 5.f) || (StartDist > 250.f)) )
			{
				FCheckResult Hit(1.f);
				GetLevel()->SingleLineCheck( Hit, this, EndPath->nextOrdered->Location, Pawn->Location, TRACE_World|TRACE_StopAtFirstHit );
#if U2_RETAIL
				if ( !Hit.Actor	&& Pawn->actorReachable(EndPath->nextOrdered, 1, 1, MAXANCHORDISTSQ) )
#else
				if ( !Hit.Actor	&& Pawn->actorReachable(EndPath->nextOrdered, 1, 1) )
#endif
					EndPath = EndPath->nextOrdered;
			}
		}

	}
	else if ( EndPath->nextOrdered )
		EndPath = EndPath->nextOrdered;

	// put first 16 nodes of path into the Controller's RouteCache
	for ( int i=0; i<16; i++ )
	{
		if ( EndPath )
		{
			RouteCache[i] = EndPath;
			EndPath = EndPath->nextOrdered;
		}
		else
			RouteCache[i] = NULL;
	}
	if ( Pawn && RouteCache[1] )
	{
		ANavigationPoint *FirstPath = Cast<ANavigationPoint>(RouteCache[0]);
		UReachSpec* NextSpec = NULL;
		if ( FirstPath )
		{
			ANavigationPoint *SecondPath = Cast<ANavigationPoint>(RouteCache[1]);
			if ( SecondPath )
				NextSpec = FirstPath->GetReachSpecTo(SecondPath);
		}
		if ( NextSpec )
			Pawn->NextPathRadius = NextSpec->CollisionRadius;
		else
			Pawn->NextPathRadius = 0.f;
	}
	unguard;
}



