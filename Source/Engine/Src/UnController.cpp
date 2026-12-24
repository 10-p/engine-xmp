/*=============================================================================
	UnController.cpp: AI implementation

  This contains both C++ methods (movement and reachability), as well as some 
  AI related natives

	Copyright 2000-2002 Epic MegaGames, Inc. This software is a trade secret.

	Revision history:
		* Created by Steven Polge 4/00

	U2_RETAIL: the retail Unreal II's controllers (Epic build 829 with Legend's AI: latent MoveToPoint /
	MoveToActor, range transitions, cover spots), written from the stock Engine.dll in its order; each
	function names its stock address.
=============================================================================*/
#include "EnginePrivate.h"
#include "UnNet.h"
#include "FConfigCacheIni.h"
#include "UnPath.h"
#if !U2_RETAIL
IMPLEMENT_CLASS(UCheatManager);
#endif

IMPLEMENT_CLASS(UPlayerInput);
#if U2_RETAIL
IMPLEMENT_CLASS(ACoverPoint);
IMPLEMENT_CLASS(ACoverSpot);
IMPLEMENT_CLASS(ACoverVolume);
#else
#define IBODEBUG(func)					
//#define GATDEBUG(func) func			// GetAttitudeTo
#define GATDEBUG(func)					
//#define SSDEBUG(func) func			// ShowSelf
#define SSDEBUG(func)					
#endif

// The latent actions of the controller natives (their native numbers).
enum EAIFunctions
{
#if U2_RETAIL
	AI_PollMoveToPoint = 501,
	AI_PollMoveToActor = 503,
#else
	AI_PollMoveTo = 501,
	AI_PollMoveToward = 503,
	AI_PollStrafeTo = 505,
	AI_PollStrafeFacing = 507,
#endif
	AI_PollFinishRotation = 509,
	AI_PollWaitForLanding = 528,
#if !U2_RETAIL
	AI_PollWaitToSeeEnemy = 511
#endif
};

/*-----------------------------------------------------------------------------
	Ledges and mantling.
-----------------------------------------------------------------------------*/

// Stock 0x10378d60: the player holds the up key.
#if U2_RETAIL
UBOOL APlayerController::TryingToMantle()
#else
UBOOL AController::LocalPlayerController()
#endif
{
#if U2_RETAIL
	return bUpPressed;
#else
	guard(AController::LocalPlayerController);
	return false;
	unguard;
}

UBOOL APlayerController::LocalPlayerController()
{
	guard(APlayerController::LocalPlayerController);

	return ( Player && Player->IsA(UViewport::StaticClass()) );
	unguard;
}

UBOOL AController::WantsLedgeCheck()
{
	guard(AController::WantsLedgeCheck);

	if ( !Pawn )
		return false;
	if ( Pawn->bCanJump )
	{
		// check if moving toward a navigation point, and not messed with
		if ( MoveTarget && (GetStateFrame()->LatentAction == AI_PollMoveToward) )
		{
			// check if still on path
			if ( CurrentPath && (CurrentPath->End == MoveTarget) )
			{
				FVector LineDir = Pawn->Location - (CurrentPath->Start->Location + (CurrentPathDir | (Pawn->Location - CurrentPath->Start->Location)) * CurrentPathDir);
				if ( LineDir.SizeSquared() < 0.5f * Pawn->CollisionRadius )
				{
					//debugf(TEXT("%s skip ledge check because on path"), Pawn->GetName());
					return false;
				}
			}
			// check if could reach by jumping
			if ( MoveTarget->Physics != PHYS_Falling )
			{
				FVector NeededJump = Pawn->SuggestFallVelocity(MoveTarget->Location, Pawn->Location, Pawn->GroundSpeed, 0.f, 2 * Pawn->JumpZ, Pawn->GroundSpeed);
				if ( NeededJump.Z < Pawn->JumpZ )
				{
					//debugf(TEXT("%s skip ledge check because jump reachable"), Pawn->GetName());
					return false;
				}
			}
		}
	}
	//debugf(TEXT("%s do ledge check"), Pawn->GetName());
	return ( !Pawn->bCanFly );
	unguard;
#endif
}

// Stock 0x10378d70: a walking player that may not walk off ledges.
UBOOL APlayerController::WantsLedgeCheck()
{
#if U2_RETAIL
	return Pawn && !Pawn->bCanWalkOffLedges && Pawn->bIsWalking;
#else
	guard(APlayerController::WantsLedgeCheck);

	return ( Pawn && (Pawn->bIsCrouched || Pawn->bIsWalking) );
	unguard;
}

UBOOL APlayerController::StopAtLedge()
{
	guard(APlayerController::StopAtLedge);

	return false;
	unguard;
#endif
}

// Stock 0x10378da0.
UBOOL AController::StopAtLedge()
{
#if U2_RETAIL
	if( Pawn->bCanJump && !Pawn->bStopAtLedges )
		return false;
#else
	guard(AController::StopAtLedge);

	if ( !Pawn->bCanJump || Pawn->bStopAtLedges )
	{
#endif
	MoveTimer = -1.f;
	return true;
}

// Stock 0x10302220 (one body, return 0, for several functions).
#if U2_RETAIL
UBOOL APlayerController::StopAtLedge()
#else
	return false;
	unguard;
}
//-------------------------------------------------------------------------------------------------
/*
Node Evaluation functions, used with APawn::BreadthPathTo()
*/

// declare type for node evaluation functions
typedef FLOAT ( *NodeEvaluator ) (ANavigationPoint*, APawn*, FLOAT);

FLOAT FindBestInventory( ANavigationPoint* CurrentNode, APawn* seeker, FLOAT bestWeight )
#endif
{
#if U2_RETAIL
	return 0;
#else
	FLOAT CacheWeight = 0;
	if ( CurrentNode->InventoryCache && (CurrentNode->visitedWeight < (8.f - CurrentNode->InventoryCache->TimerCounter) * seeker->GroundSpeed) )
	{
		FLOAT CacheDist = ::Max(1.f,CurrentNode->InventoryDist + CurrentNode->visitedWeight);
		if ( CurrentNode->InventoryCache->bDeleteMe )
			CurrentNode->InventoryCache = NULL;
		else if ( CurrentNode->InventoryCache->MaxDesireability/CacheDist > bestWeight )
			CacheWeight = seeker->Controller->eventDesireability(CurrentNode->InventoryCache)/CacheDist;
		bestWeight = ::Max(bestWeight,CacheWeight);
#endif
}

// Stock 0x10359c50: empty (the AI controller's moves the adjusting location).
#if U2_RETAIL
void AController::SetAdjustLocation( FVector NewLoc )
#else
	if ( !CurrentNode->GetAInventorySpot() || !seeker->Controller )
		return CacheWeight;

	APickup* item = ((AInventorySpot *)CurrentNode)->markedItem;
	FLOAT AdjustedWeight = ::Max(1,CurrentNode->visitedWeight);
	if ( item && !item->bDeleteMe && (item->IsProbing(NAME_Touch) || (item->bPredictRespawns && (item->LatentFloat < seeker->Controller->RespawnPredictionTime))) 
			&& (item->MaxDesireability/AdjustedWeight > bestWeight) )
#endif
{
#if !U2_RETAIL
		if ( !item->IsProbing(NAME_Touch) )
			AdjustedWeight += seeker->GroundSpeed * item->LatentFloat;
		return ::Max(CacheWeight,seeker->Controller->eventDesireability(item)/AdjustedWeight);
	}
	return CacheWeight;
}

FLOAT FindRandomPath( ANavigationPoint* CurrentNode, APawn* seeker, FLOAT bestWeight )
{
	if ( CurrentNode->bEndPoint )
		return (1000.f + appFrand());
	return appFrand();
}

//----------------------------------------------------------------------------------
void APlayerController::execSetNetSpeed( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execSetNetSpeed);

	P_GET_INT(NewSpeed);
	P_FINISH;

	UNetDriver* Driver = GetLevel()->NetDriver;
	if( Player && (NewSpeed>1800) && Driver && Driver->ServerConnection )
		Player->CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Clamp( NewSpeed, 1800, Driver->MaxClientRate );
	unguard;
#endif
}

/*-----------------------------------------------------------------------------
	Player controller natives.
-----------------------------------------------------------------------------*/

// Stock 0x10378df0.
void APlayerController::execSendEvent( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execSendEvent);
	P_GET_STR(EventName);
	P_FINISH;
	if( Player && Player->Console )
		Player->Console->SendEvent( EventName );
#if U2_RETAIL
	unguardexec;
}

// Stock 0x10378f30: no target means the pawn, or the controller itself.
void APlayerController::execSetViewTarget( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execSetViewTarget);
	P_GET_ACTOR(NewViewTarget);
	P_FINISH;
	if( !NewViewTarget )
	{
		NewViewTarget = Pawn;
		if( !NewViewTarget || NewViewTarget->bDeleteMe )
		{
			ViewTarget = this;
			return;
		}
	}
	ViewTarget = NewViewTarget;
	unguardexec;
}

/*-----------------------------------------------------------------------------
	Controller natives: enemy, target, latent moves.
-----------------------------------------------------------------------------*/

// Stock 0x10379060.
void AController::exec_SetControllerEnemy( FFrame& Stack, RESULT_DECL )
{
	guard(AController::exec_SetControllerEnemy);
	P_GET_OBJECT(APawn,NewEnemy);
	P_FINISH;
	ControllerEnemy = NewEnemy;
	unguardexec;
}

// Stock 0x10379160.
void AController::exec_SetControllerTarget( FFrame& Stack, RESULT_DECL )
{
	guard(AController::exec_SetControllerTarget);
	P_GET_ACTOR(NewTarget);
	P_FINISH;
	ControllerTarget = NewTarget;
	unguardexec;
}

// Stock 0x10379260.
void AController::execIsHandlingLatentMove( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execIsHandlingLatentMove);
	P_FINISH;
	*(DWORD*)Result = (GetStateFrame()->LatentAction == AI_PollMoveToActor) || (GetStateFrame()->LatentAction == AI_PollMoveToPoint);
	unguardexec;
}

// Stock 0x10379350: ends a latent Sleep.
void AController::execStopWaiting( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execStopWaiting);
	P_FINISH;
	if( GetStateFrame()->LatentAction == EPOLL_Sleep )
		LatentFloat = -1.f;
	unguardexec;
}

// Stock 0x103793c0.
void AController::AddController()
{
	nextController = Level->ControllerList;
	Level->ControllerList = this;
}

// Stock 0x103793e0.
void APlayerController::AddController()
{
	nextController = Level->ControllerList;
	Level->ControllerList = this;
	nextPlayerController = Level->PlayerControllerList;
	Level->PlayerControllerList = this;
}

// Stock 0x10379420.
void AController::RemoveController()
{
	AController* Next = Level->ControllerList;
	if( Next == this )
		Level->ControllerList = Next->nextController;
	else
	{
		while( Next )
		{
			if( Next->nextController == this )
			{
				Next->nextController = nextController;
				break;
			}
			Next = Next->nextController;
		}
	}
}

// Stock 0x10379460.
void APlayerController::RemoveController()
{
	AController::RemoveController();
	APlayerController* Next = Level->PlayerControllerList;
	if( Next == this )
		Level->PlayerControllerList = Next->nextPlayerController;
	else
	{
		while( Next )
		{
			if( Next->nextPlayerController == this )
			{
				Next->nextPlayerController = nextPlayerController;
				break;
			}
			Next = Next->nextPlayerController;
		}
	}
}

// Stock 0x103794b0.
void AController::execAddController( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execAddController);
	P_FINISH;
	AddController();
	unguardexec;
}

// Stock 0x10379510.
void AController::execRemoveController( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execRemoveController);
	P_FINISH;
	RemoveController();
	unguardexec;
}

// Stock 0x10379570.
INT AController::PointReachable( FVector Point, FLOAT MaxDistSq )
{
	return Pawn->pointReachable( Point, 0, MaxDistSq );
}

// Stock 0x103795b0.
void AController::execEAdjustJump( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execEAdjustJump);
	P_GET_VECTOR(TargetLocation);
	P_GET_FLOAT(BaseZ);
	P_GET_FLOAT(XYSpeed);
	P_FINISH;
	if( Pawn )
		*(FVector*)Result = Pawn->SuggestJumpVelocity( TargetLocation, XYSpeed, BaseZ );
	else
		*(FVector*)Result = FVector(0.f,0.f,0.f);
	unguardexec;
}

// Stock 0x10379730: with no distance, the test of the latent moves.
void AController::execAtDestinationPoint( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execAtDestinationPoint);
	P_GET_VECTOR(TestDestination);
	P_GET_FLOAT_OPTX(AtDestinationDistance,-1.f);
	P_FINISH;
	if( !Pawn )
	{
		*(DWORD*)Result = 0;
		return;
	}
	if( AtDestinationDistance > 0.f )
		*(DWORD*)Result = Pawn->AtDestinationPoint( TestDestination, AtDestinationDistance );
	else
		*(DWORD*)Result = Pawn->ReachedDestination( Pawn->Location - TestDestination, NULL );
	unguardexec;
}

// Stock 0x103798a0.
void AController::execAtDestinationActor( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execAtDestinationActor);
	P_GET_ACTOR(DestinationActor);
	P_GET_FLOAT_OPTX(AtDestinationDistance,-1.f);
	P_FINISH;
	if( !Pawn || !DestinationActor )
	{
		*(DWORD*)Result = 0;
		return;
	}
	if( AtDestinationDistance > 0.f )
		*(DWORD*)Result = Pawn->AtDestinationActor( DestinationActor, AtDestinationDistance );
	else
		*(DWORD*)Result = Pawn->ReachedDestination( Pawn->Location - DestinationActor->Location, DestinationActor );
	unguardexec;
}

// Stock 0x10379a20: within Range (the pawn's MeleeRange when not given) of the target, edges of the cylinders;
// a flying or swimming pawn reaches at any height.
UBOOL AController::CheckMeleeAttackRange( AActor* MeleeTarget, FLOAT Range )
{
	guard(AController::CheckMeleeAttackRange);
	if( !Pawn || !MeleeTarget )
		return 0;
	if( Range <= 0.0 )
		Range = Pawn->MeleeRange;
	if( Range <= 0.0 )
		return 0;
	FVector Delta = MeleeTarget->Location - Pawn->Location;
	if( Delta.Size2D() - MeleeTarget->CollisionRadius - Pawn->CollisionRadius > Range )
		return 0;
	FLOAT PawnBottom = Pawn->Location.Z - Pawn->CollisionHeight;
	FLOAT TargetTop = MeleeTarget->Location.Z + MeleeTarget->CollisionHeight;
	if( PawnBottom - TargetTop > Range )
		return 0;
	FLOAT TargetBottom = MeleeTarget->Location.Z - MeleeTarget->CollisionHeight;
	FLOAT PawnTop = Pawn->CollisionHeight + Pawn->Location.Z;
	if( TargetBottom - PawnTop > Range )
		return 0;
	if( Pawn->Physics == PHYS_Swimming || Pawn->Physics == PHYS_Flying )
		return 1;
	return (PawnBottom < TargetTop) && (TargetBottom <= PawnTop);
#endif
	unguard;
#if U2_RETAIL
}

// Stock 0x10379b70.
void AController::execCheckMeleeAttackRange( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execCheckMeleeAttackRange);
	P_GET_ACTOR(MeleeTarget);
	P_GET_FLOAT_OPTX(Range,0.f);
	P_FINISH;
	*(DWORD*)Result = CheckMeleeAttackRange( MeleeTarget, Range );
	unguardexec;
}

// Stock 0x10379c60: the InRangeActor and InRangeDistance when not given.
UBOOL AController::CheckActorInRange( AActor* Target, FLOAT Range )
{
	guard(AController::CheckActorInRange);
	if( !Pawn )
		return 0;
	if( !Target && !(Target = InRangeActor) )
		return 0;
	if( Range <= 0.0 )
		Range = InRangeDistance;
	if( Range <= 0.0 )
		return 0;
	return (Target->Location - Pawn->Location).Size() - Target->CollisionRadius - Pawn->CollisionRadius <= Range;
	unguard;
}

// Stock 0x10379d30.
void AController::execCheckActorInRange( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execCheckActorInRange);
	P_GET_ACTOR(Target);
	P_GET_FLOAT(Range);
	P_FINISH;
	*(DWORD*)Result = CheckActorInRange( Target, Range );
	unguardexec;
}

// Stock 0x10379e20.
void AController::EndLatentMovement()
{
	GetStateFrame()->LatentAction = 0;
	MoveTimer = -1.f;
}

// Stock 0x10379e40: the latent part of MoveToPoint; an adjustment around a wall comes first.
void AController::execPollMoveToPoint( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPollMoveToPoint);
	if( !Pawn )
		MoveResult = MR_NoPawn;
	else if( MoveTimer >= 0.f )
	{
		if( bAdjusting )
		{
			MoveResult = Pawn->moveToward( AdjustLoc, NULL );
			bAdjusting = (MoveResult == MR_Continue);
			if( bAdjusting )
				return;
		}
		MoveResult = Pawn->moveToward( Destination, NULL );
		if( MoveResult != MR_Continue )
			EndLatentMovement();
		return;
	}
	else if( MoveResult == MR_DestinationReachedPending )
		MoveResult = MR_DestinationReached;
	else
		MoveResult = (MoveResult == MR_DestinationReachedFinalPending) ? MR_DestinationReachedFinal : MR_TimeOut;
	GetStateFrame()->LatentAction = 0;
	MoveTimer = -1.f;
	unguardexec;
}
IMPLEMENT_FUNCTION( AController, AI_PollMoveToPoint, execPollMoveToPoint );

// Stock 0x10379f10.
AActor* AController::GetViewTarget()
{
	if ( Pawn )
		return Pawn;
	return this;
}

// Stock 0x10379f20.
AActor* APlayerController::GetViewTarget()
{
	return ViewTarget;
}

// Stock 0x10379f30.
UBOOL AController::ValidPawn( APawn* P )
{
	return P && !P->bDeleteMe && P->Health > 0 && !P->bHidden;
}

// Stock 0x10379f60: a controller in stasis, without a visible pawn, or of an ambient creature.
UBOOL AController::IgnoredByOthers() const
{
	if( bStasis || !Pawn || Pawn->bHidden )
		return 1;
	return Pawn->bAmbientCreature;
}

// Stock 0x1037a600.
void AController::execGetAttitudeTo( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execGetAttitudeTo);
	P_GET_OBJECT(APawn,Other);
	P_FINISH;
	*(BYTE*)Result = GetAttitudeTo( Other );
	unguardexec;
}

// Stock 0x10379f90.
EAttitude AController::GetAttitudeTo( APawn* Other )
{
	guard(AController::GetAttitudeTo);
	// pathological cases (can't/shouldn't compare)
	if( !Pawn || !Other || bStasis || Other->bStasis || Other->Health <= 0 || !Other->Controller || Other == Pawn )
		return ATTITUDE_None;
	// neutral to other if ambient
	if( Other->bAmbientCreature )
		return ATTITUDE_Neutral;
	// comparing 2 players (multiplayer)?
	if( bIsPlayer && Other->Controller->bIsPlayer )
	{
		if( Level->Game->bTeamGame && Pawn->CompareTeams( Other, -1, 0 ) == 1 )
			return ATTITUDE_Friend;
		return ATTITUDE_Enemy;
	}
	INT TeamRes = Pawn->CompareTeams( Other, -1, 0 );
	if( Pawn->bAmbientCreature )
		return (TeamRes == 1) ? ATTITUDE_Friend : ATTITUDE_Neutral;
	if( TeamRes == 1 )
		return ATTITUDE_Friend;
	if( TeamRes == 0 )
		return ATTITUDE_Neutral;
	// on different teams: an aggressive ambient that isn't attacking my friends is neutral
	if( ((APawn*)Other->GetClass()->GetDefaultObject())->bAmbientCreature && Other->Controller
		&& !Pawn->CompareTeams( Other->Controller->ControllerEnemy, -1, 0 ) )
		return ATTITUDE_Neutral;
	return ATTITUDE_Enemy;
	unguard;
}

// Stock 0x1063bd98: the paths SetPath gave since the last initial path (loop detection).
static AActor* GSavedPaths[4];

// Stock 0x1037a170.
AActor* AController::SetPath( INT bInitialPath, INT bClearSpecialColliders )
{
	guard(AController::SetPath);

	AActor * bestPath = RouteCache[0];
	if ( !Pawn->ValidAnchor() )
		return bestPath;

	if ( !bInitialPath )
	{
		// if this is a subsequent path, check to see if already have a goal list (for path following)
		for ( INT i=0; i<4; i++ )
		{
			if ( GoalList[i] == RouteGoal )
				break;
			if ( !GoalList[i] )
			{
				GoalList[i] = RouteGoal;
				break;
			}
		}
	}
	else
	{
		for ( INT i=0; i<4; i++ )
			GSavedPaths[i] = NULL;
		if ( GoalList[0] == RouteGoal )
		{
			// finished goal list
			if ( GoalList[1] )
			{
				INT i=1;
				while ( GoalList[i] )
					i++;
				AActor* RealGoal = GoalList[i-1];
				if ( Pawn->actorReachable(RealGoal) )
				{
					GoalList[i-1] = NULL;
					return RealGoal;
				}
				UBOOL bCanReachGoal = 0;
				if ( Pawn->findPathToward( RealGoal, RealGoal->Location, NULL, 1, bClearSpecialColliders, 0.f, bCanReachGoal ) > 0.f )
					bestPath = SetPath( 0, bClearSpecialColliders );
			}
		}
		else
		{
			GoalList[0] = RouteGoal;
			for ( INT i=1; i<4; i++ )
				GoalList[i] = NULL;
		}
	}
	for ( INT i=0; i<4; i++ )
	{
		if ( !GSavedPaths[i] )
		{
			GSavedPaths[i] = bestPath;
			break;
		}
		if ( GSavedPaths[i] == bestPath )
			return bestPath;
	}
	if ( bestPath && bestPath->IsProbing(NAME_SpecialHandling) )
		bestPath = HandleSpecial( bestPath, bClearSpecialColliders );
	return bestPath;
	unguard;
}

// Stock 0x10359c60 (an empty function).
void AController::AdjustFromWall( FVector HitNormal, AActor* HitActor )
{
}

// Stock 0x1037a380.
void AAIController::SetAdjustLocation( FVector NewLoc )
{
	bAdjusting = true;
	AdjustLoc = NewLoc;
}

// Stock 0x1037a3b0: a pawn that can jump checks ledges unless it follows a path to its move target and is on
// the line of the path.
UBOOL AController::WantsLedgeCheck()
{
	guard(AController::WantsLedgeCheck);
	if ( !Pawn )
		return false;
	if ( Pawn->bCanJump && MoveTarget && (GetStateFrame()->LatentAction == AI_PollMoveToActor)
		&& CurrentPath && (CurrentPath->End == MoveTarget) )
	{
		// check if on path
		AActor* Start = CurrentPath->Start;
		FVector Dir = Pawn->Location - Start->Location;
		FVector OnPath = ((Dir | CurrentPathDir) * CurrentPathDir) + Start->Location;
		if ( (Pawn->Location - OnPath).SizeSquared() < Pawn->CollisionRadius * 0.5f )
			return false;
	}
	return !Pawn->bCanFly;
	unguard;
}

// Stock 0x1037a560: the node evaluator of FindBestInventoryPath.
static FLOAT FindBestInventory( ANavigationPoint* CurrentNode, APawn* seeker, FLOAT bestWeight )
{
	if ( CurrentNode->IsA(AInventorySpot::StaticClass()) && seeker->Controller && ((AInventorySpot*)CurrentNode)->markedItem )
	{
		APickup* item = ((AInventorySpot*)CurrentNode)->markedItem;
		if ( (item->IsProbing(NAME_Touch) || item->LatentFloat < 5.f)
			&& (item->MaxDesireability/CurrentNode->visitedWeight >= bestWeight) )
			return seeker->Controller->eventDesireability(item)/CurrentNode->visitedWeight;
	}
	return 0.f;
}

// Stock 0x1037a700.
void AController::execFindBestInventoryPath( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindBestInventoryPath);
	P_GET_ACTOR_REF(BestPath);
	P_GET_FLOAT(MinWeight);
	P_GET_UBOOL(bPredictRespawns);
	P_GET_UBOOL_OPTX(bClearSpecialColliders,1);
	P_FINISH;

	*BestPath = NULL;
	*(FLOAT*)Result = -1.f;
	if ( !Pawn || !Pawn->bCanPickupInventory )
		return;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	UBOOL bCanReachGoal = 0;
	FLOAT bestWeight = Pawn->findPathToward( NULL, FVector(0,0,0), &FindBestInventory, 1, bClearSpecialColliders, MinWeight, bCanReachGoal );
	if ( bestWeight > 0.f )
	{
		*BestPath = SetPath( 1, bClearSpecialColliders );
		*(FLOAT*)Result = bestWeight;
	}
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	unguardexec;
}

// Stock 0x1037ab70.
void AController::execWaitForLanding( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execWaitForLanding);
	P_GET_FLOAT_OPTX(MaxWaitTime,0.f);
	P_FINISH;
	if( Pawn && Pawn->Physics == PHYS_Falling )
	{
		LatentFloat = 4.f;
		FallWaitTime = (MaxWaitTime > 0.f) ? MaxWaitTime : 0.f;
		GetStateFrame()->LatentAction = AI_PollWaitForLanding;
	}
	unguardexec;
}

// Stock 0x1037ac60.
void AController::execPollWaitForLanding( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPollWaitForLanding);
	if( !Pawn )
		return;
	if( Pawn->Physics != PHYS_Falling )
	{
		GetStateFrame()->LatentAction = 0;
		return;
	}
	FLOAT DeltaSeconds = *(FLOAT*)Result;
	if( FallWaitTime > 0.f )
	{
		FallWaitTime -= DeltaSeconds;
		if( FallWaitTime <= 0.f )
			GetStateFrame()->LatentAction = 0;
	}
	if( GetStateFrame()->LatentAction )
	{
		LatentFloat -= DeltaSeconds;
		if( LatentFloat < 0.f )
			eventLongFall();
	}
	unguardexec;
}
IMPLEMENT_FUNCTION( AController, AI_PollWaitForLanding, execPollWaitForLanding );

// Stock 0x1037ad10.
void AController::execPickWallAdjust( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPickWallAdjust);
	P_GET_VECTOR(HitNormal);
	P_FINISH;
	if ( !Pawn )
		return;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	*(DWORD*)Result = Pawn->PickWallAdjust(HitNormal);
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	unguardexec;
}

// Stock 0x1037b530: a falling pawn is tested where it will land.
INT AController::ActorReachable( AActor* TargetActor, FLOAT MaxDistSq )
{
	guard(AController::ActorReachable);
	INT bReachable = Pawn->actorReachable( TargetActor, 0, 0, MaxDistSq );
	if( !bReachable && TargetActor->IsA(APawn::StaticClass()) && TargetActor->Physics == PHYS_Falling )
	{
		FVector RealLocation = TargetActor->Location;
		TargetActor->FallLanding( TargetActor->Velocity, ((APawn*)TargetActor)->MaxFallSpeed, 1 );
		bReachable = Pawn->actorReachable( TargetActor, 0, 0, 1440000.f );
		GetLevel()->FarMoveActor( TargetActor, RealLocation, 1, 1 );
	}
	return bReachable;
	unguard;
}

// Stock 0x1037b620.
void AController::execActorReachable( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execActorReachable);
	P_GET_ACTOR(TargetActor);
	P_GET_FLOAT_OPTX(MaxDistSq,1440000.f);
	P_FINISH;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	if ( !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No pawn for execactorReachable by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(DWORD*)Result = 0;
	}
	else if ( !TargetActor )
	{
		debugf(NAME_DevPath,TEXT("Warning: No goal for execactorReachable by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(DWORD*)Result = 0;
	}
	else
		*(DWORD*)Result = ActorReachable( TargetActor, MaxDistSq );
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	unguardexec;
}

// Stock 0x1037b7f0: the distance goes where pointReachable takes bKnowVisible (as in PointReachable).
void AController::execPointReachable( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPointReachable);
	P_GET_VECTOR(Point);
	P_GET_FLOAT_OPTX(MaxDistSq,1440000.f);
	P_FINISH;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	if ( !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No pawn for pointReachable by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(DWORD*)Result = 0;
	}
	else
		*(DWORD*)Result = Pawn->pointReachable( Point, (INT)MaxDistSq, 1440000.f );
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	unguardexec;
}

// Stock 0x1037b990: the special colliders of the level block only while paths are not being found.
void AController::EnableSpecialColliders( INT bEnable )
{
	guard(AController::EnableSpecialColliders);
	for( INT i=0; i<Level->SpecialColliderList.Num(); i++ )
	{
		AActor* A = Level->SpecialColliderList(i);
		if( A && !A->bDeleteMe )
		{
			A->bBlockActors = bEnable;
			A->bBlockPlayers = bEnable;
		}
	}
	unguard;
}

// Stock 0x1037ba60.
EPathResult AController::FindPathToPoint( const FVector& TargetVector, FVector* ReturnedVector, INT bIncludeDirect, INT bClearPaths, INT bClearSpecialColliders )
{
	guard(AController::FindPathToPoint);
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	MoveFinalDestinationActor = NULL;
	MoveAtFinalDestinationDistance = -1.f;
	EPathResult PathResult = PR_None;
	if( !Pawn )
		debugf(NAME_DevPath,TEXT("Warning (FindPathToPoint): no pawn (%s in %s)"),GetName(), GetStateFrame()->Describe() );
	else
	{
		if( Pawn->Physics == PHYS_Falling )
			debugf(NAME_DevPath,TEXT("Warning (FindPathToPoint): pawn is falling (%s in %s)"),GetName(), GetStateFrame()->Describe() );
		if( bClearSpecialColliders )
			EnableSpecialColliders( 0 );
		if( bIncludeDirect && Pawn->pointReachable( TargetVector, (INT)1440000.f, 1440000.f ) )
		{
			if( ReturnedVector )
				*ReturnedVector = TargetVector;
			PathResult = PR_Direct;
		}
		else
		{
			PendingMover = NULL;
			bPreparingMove = false;
			UBOOL bCanReachGoal = 0;
			FLOAT Weight = Pawn->findPathToward( NULL, TargetVector, NULL, bClearPaths, bClearSpecialColliders, 0.f, bCanReachGoal );
			AActor* Path = NULL;
			if( Weight > 0.f && (Path = SetPath( 1, bClearSpecialColliders )) != NULL )
			{
				if( ReturnedVector )
					*ReturnedVector = Path->Location;
				PathResult = bCanReachGoal ? PR_Reachable : PR_Visible;
			}
			else if( bIncludeDirect && Pawn->ConstrainedReachability() )
			{
				// try once more without the limits of the pawn's reach
				ConstrainedReachabilityT Saved;
				Pawn->SaveReachabilityConstraints( Saved );
				Pawn->ClearReachabilityConstraints();
				if( PointReachable( TargetVector, 1440000.f ) )
				{
					if( ReturnedVector )
						*ReturnedVector = TargetVector;
					PathResult = PR_Direct;
				}
				Pawn->RestoreReachabilityConstraints( Saved );
			}
		}
		if( bClearSpecialColliders )
			EnableSpecialColliders( 1 );
	}
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	return PathResult;
	unguard;
}

// Stock 0x1037bd50.
EPathResult AController::FindPathToActor( AActor* TargetActor, AActor** ReturnedActor, INT bIncludeDirect, INT bClearPaths, INT bClearSpecialColliders )
{
	guard(AController::FindPathToActor);
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	MoveFinalDestinationActor = NULL;
	MoveAtFinalDestinationDistance = -1.f;
	EPathResult PathResult = PR_None;
	AActor* Path = NULL;
	if( !TargetActor )
		debugf(NAME_DevPath,TEXT("Warning (FindPathToActor): no goal (%s in %s)"),GetName(), GetStateFrame()->Describe() );
	else if( !Pawn )
		debugf(NAME_DevPath,TEXT("Warning (FindPathToActor): no pawn (%s in %s)"),GetName(), GetStateFrame()->Describe() );
	else
	{
		if( Pawn->Physics == PHYS_Falling )
			debugf(NAME_DevPath,TEXT("Warning (FindPathToActor): pawn is falling (%s in %s)"),GetName(), GetStateFrame()->Describe() );
		if( bClearSpecialColliders )
			EnableSpecialColliders( 0 );
		if( bIncludeDirect && ActorReachable( TargetActor, 1440000.f ) )
		{
			RouteCache[0] = TargetActor;
			RouteCache[1] = NULL;
			PathResult = PR_Direct;
			Path = TargetActor;
		}
		else
		{
			PendingMover = NULL;
			bPreparingMove = false;
			UBOOL bCanReachGoal = 0;
			FLOAT Weight = Pawn->findPathToward( TargetActor, FVector(0,0,0), NULL, bClearPaths, bClearSpecialColliders, 0.f, bCanReachGoal );
			if( Weight > 0.f )
			{
				Path = SetPath( 1, bClearSpecialColliders );
				PathResult = bCanReachGoal ? PR_Reachable : PR_Visible;
			}
			if( !Path && bIncludeDirect && Pawn->ConstrainedReachability() )
			{
				// try once more without the limits of the pawn's reach
				ConstrainedReachabilityT Saved;
				Pawn->SaveReachabilityConstraints( Saved );
				Pawn->ClearReachabilityConstraints();
				if( ActorReachable( TargetActor, 1440000.f ) )
				{
					RouteCache[0] = TargetActor;
					RouteCache[1] = NULL;
					PathResult = PR_Direct;
					Path = TargetActor;
				}
				Pawn->RestoreReachabilityConstraints( Saved );
			}
		}
		if( bClearSpecialColliders )
			EnableSpecialColliders( 1 );
	}
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	if( ReturnedActor )
		*ReturnedActor = Path;
	return PathResult;
	unguard;
}

// Stock 0x1037c060.
void AController::execFindPathToPoint( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindPathToPoint);
	P_GET_VECTOR(TargetVector);
	P_GET_VECTOR_REF(ReturnedVector);
	P_GET_UBOOL_OPTX(bIncludeDirect,1);
	P_GET_UBOOL_OPTX(bClearPaths,1);
	P_GET_UBOOL_OPTX(bClearSpecialColliders,1);
	P_FINISH;
	*(BYTE*)Result = FindPathToPoint( TargetVector, ReturnedVector, bIncludeDirect, bClearPaths, bClearSpecialColliders );
	unguardexec;
}

// Stock 0x1037c240.
void AController::execFindPathToActor( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindPathToActor);
	P_GET_ACTOR(TargetActor);
	P_GET_ACTOR_REF(ReturnedActor);
	P_GET_UBOOL_OPTX(bIncludeDirect,1);
	P_GET_UBOOL_OPTX(bClearPaths,1);
	P_GET_UBOOL_OPTX(bClearSpecialColliders,1);
	P_FINISH;
	*(BYTE*)Result = FindPathToActor( TargetActor, ReturnedActor, bIncludeDirect, bClearPaths, bClearSpecialColliders );
	unguardexec;
}

// Stock 0x1037c410: the path toward the last navigation point of the class, all of which become end points.
void AController::execFindPathTowardNearest( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindPathTowardNearest);
	P_GET_OBJECT(UClass,GoalClass);
	P_GET_ACTOR_REF(ReturnedActor);
	P_GET_UBOOL_OPTX(bClearSpecialColliders,1);
	P_FINISH;
	if ( !GoalClass || !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No goal for FindPathTowardNearest by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(BYTE*)Result = PR_None;
		return;
	}
	Pawn->clearPaths();
	ANavigationPoint* Found = NULL;
	for ( ANavigationPoint* Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if ( Nav->GetClass() == GoalClass )
		{
			Nav->bEndPoint = 1;
			Found = Nav;
		}
	if ( Found )
		*(BYTE*)Result = FindPathToActor( Found, ReturnedActor, 0, 0, bClearSpecialColliders );
	else
		*(BYTE*)Result = PR_None;
	unguardexec;
}

// Stock 0x1037c600.
void AController::execClearPaths( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execClearPaths);
	P_FINISH;
	if ( !Pawn )
		return;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	Pawn->clearPaths();
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	unguardexec;
}

/*-----------------------------------------------------------------------------
	Range transitions (Legend): events when the enemy or the InRangeActor comes into or leaves a range.
-----------------------------------------------------------------------------*/

// Stock 0x1037c6c0: Ranges are ascending distances; the event comes when the enemy changes range.
void AController::CheckForEnemyRangeTransition()
{
	guard(AController::CheckForEnemyRangeTransition);
	clock(GetLevel()->SeeCycles);
	if( !Pawn || !ControllerEnemy )
		return;		// (the stock code leaves the counter running here)
	FLOAT Dist = (ControllerEnemy->Location - Pawn->Location).Size();
	INT Range = Ranges.Num();
	for( INT i=0; i<Ranges.Num(); i++ )
		if( Ranges(i) > Dist )
		{
			Range = i;
			break;
		}
	Range++;
	if( LastRange != Range || LastRangeEnemy != ControllerEnemy )
	{
		LastRange = Range;
		LastRangeEnemy = ControllerEnemy;
		if( Range <= Ranges.Num() )
			eventEnemyRangeTransition( Dist );
	}
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037c860.
void AController::CheckForEnemyInMeleeRange()
{
	guard(AController::CheckForEnemyInMeleeRange);
	clock(GetLevel()->SeeCycles);
	if( CheckMeleeAttackRange( ControllerEnemy, 0.f ) )
		eventEnemyInMeleeRange();
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037c950.
void AController::CheckForEnemyNotInMeleeRange()
{
	guard(AController::CheckForEnemyNotInMeleeRange);
	clock(GetLevel()->SeeCycles);
	if( !CheckMeleeAttackRange( ControllerEnemy, 0.f ) )
		eventEnemyNotInMeleeRange();
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037ca40: between the pawn's LeapMinRange and LeapMaxRange.
void AController::CheckForEnemyInLeapRange()
{
	guard(AController::CheckForEnemyInLeapRange);
	clock(GetLevel()->SeeCycles);
	if( !Pawn || !ControllerEnemy || Pawn->LeapMaxRange <= 0.0 )
		return;		// (the stock code leaves the counter running here)
	FLOAT Dist = (ControllerEnemy->Location - Pawn->Location).Size();
	if( Pawn->LeapMinRange <= Dist && Dist < Pawn->LeapMaxRange )
		eventEnemyInLeapRange( Dist );
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037cb90: the event when the InRangeActor comes within or leaves InRangeDistance.
void AController::CheckForActorRangeTransition()
{
	guard(AController::CheckForActorRangeTransition);
	clock(GetLevel()->SeeCycles);
	if( InRangeActor && InRangeDistance > 0.f )
	{
		UBOOL bInRange = 0;
		if( Pawn && InRangeDistance > 0.0 )
			bInRange = ((InRangeActor->Location - Pawn->Location).Size() - InRangeActor->CollisionRadius - Pawn->CollisionRadius <= InRangeDistance);
		if( bInRange ? !LastInRangeResult : LastInRangeResult )
		{
			eventActorRangeTransition( bInRange );
			LastInRangeResult = bInRange;
		}
	}
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037cd00: the tactical moves of build 829 (a walking pawn strafes beside its way).
void AController::ApplyBasicTacticalMoves()
{
	guard(AController::ApplyBasicTacticalMoves);
	if( StrafeTimer < Level->TimeSeconds && Pawn->Physics == PHYS_Walking )
	{
		eventUpdateTactics();
		StrafeTimer = Level->TimeSeconds + 0.5f;
	}
	if( Pawn->Physics != PHYS_Walking )
		return;
#if U2_RETAIL
	// (Stock: the distance compared unrounded and then stored; the factor (Side * Dist) * 1.2 stored; the sideways
	// direction (Dir.Y, -Dir.X, 0) times it added to the destination unrounded.)
	FVector ToDest( appStoredFloat( (DOUBLE)Destination.X - Pawn->Location.X ), appStoredFloat( (DOUBLE)Destination.Y - Pawn->Location.Y ),
		appStoredFloat( (DOUBLE)Destination.Z - Pawn->Location.Z ) );
	DOUBLE DistD = appSqrt( ((DOUBLE)ToDest.X*ToDest.X + (DOUBLE)ToDest.Y*ToDest.Y) + (DOUBLE)ToDest.Z*ToDest.Z );
	if( DistD < 120.f )
	{
		TacticalMoveType = 0;
		return;
	}
	FLOAT Dist = appStoredFloat( DistD );
	if( !bNoTact )
	{
		FLOAT Side = bTacticalDir ? 1.f : -1.f;
		FVector Dir = ToDest.SafeNormal();
		FLOAT Scale = appStoredFloat( (DOUBLE)Side * Dist * 1.2f );
		Destination = FVector( appStoredFloat( (DOUBLE)Destination.X + (DOUBLE)Dir.Y*Scale ),
			appStoredFloat( (DOUBLE)Destination.Y + (DOUBLE)-Dir.X*Scale ), Destination.Z );
	}
#else
	FLOAT Dist = (Destination - Pawn->Location).Size();
	if( Dist < 120.f )
	{
		TacticalMoveType = 0;
		return;
	}
	if( !bNoTact )
	{
		FLOAT Side = bTacticalDir ? 1.f : -1.f;
		FVector Dir = (Destination - Pawn->Location).SafeNormal();
		Destination += (Dir ^ FVector(0.f,0.f,1.f)) * (Side * Dist * 1.2f);
	}
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	Latent moves (Legend): MoveToPoint and MoveToActor set MoveResult.
-----------------------------------------------------------------------------*/

// The speed of a latent move: at or below WalkingPct the pawn walks.
static void SetMoveSpeed( APawn* Pawn, FLOAT Speed )
{
	Pawn->NavigationStance = 0;
	Pawn->bIsWalking = (Speed <= Pawn->WalkingPct);
	if( Pawn->bIsWalking )
		Speed = Speed / Pawn->WalkingPct;
	Pawn->bReducedSpeed = false;
	Pawn->DesiredSpeed = (Speed < 0.f) ? 0.f : ::Min(Speed, Pawn->MaxDesiredSpeed);
}

// Stock 0x1037cec0.
void AController::execMoveToPoint( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execMoveToPoint);
	P_GET_VECTOR(DestinationLocation);
	P_GET_FLOAT_OPTX(AtFinalDestinationDistance2D,0.f);
	P_GET_ACTOR_OPTX(ViewFocus,NULL);
	P_GET_FLOAT_OPTX(Speed,DefaultMoveSpeed);
	P_FINISH;

	if( Speed <= 0.f )
		Speed = 1.f;
	MoveResult = MR_Error;
	MoveFinalDestinationActor = NULL;
	MoveAtFinalDestinationDistance = (AtFinalDestinationDistance2D > 0.f) ? AtFinalDestinationDistance2D : -1.f;
	if( !Pawn )
		return;

	SetMoveSpeed( Pawn, Speed );
	FLOAT MoveSize = (DestinationLocation - Pawn->Location).Size();
	MoveTarget = NULL;
	Focus = ViewFocus;
	Pawn->setMoveTimer( MoveSize, NULL );
	Destination = DestinationLocation;
	if( !Focus )
		FocalPoint = Destination;
	bAdjusting = false;
	CurrentPath = NULL;
	Pawn->DestinationOffset = 0.f;
	Pawn->NextPathRadius = 0.f;
	Pawn->ClearSerpentine();
	AdjustLoc = Destination;
	TacticalMoveType = 0;
	GetStateFrame()->LatentAction = AI_PollMoveToPoint;
	MoveResult = Pawn->moveToward( Destination, NULL );
	if( MoveResult == MR_DestinationReached )
		MoveResult = MR_DestinationReachedPending;
	else if( MoveResult == MR_DestinationReachedFinal )
		MoveResult = MR_DestinationReachedFinalPending;
	unguardexec;
}

// Stock 0x1037d230.
void AController::execPollMoveToActor( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPollMoveToActor);
	if( !Pawn || !MoveTarget )
	{
		MoveResult = Pawn ? MR_DestinationLost : MR_NoPawn;
		GetStateFrame()->LatentAction = 0;
		MoveTimer = -1.f;
		return;
	}
	if( MoveTimer < 0.f && Pawn->Physics != PHYS_Falling )
	{
		if( MoveResult == MR_DestinationReachedPending )
			MoveResult = MR_DestinationReached;
		else
			MoveResult = (MoveResult == MR_DestinationReachedFinalPending) ? MR_DestinationReachedFinal : MR_TimeOut;
		EndLatentMovement();
		return;
	}
	if( bPreparingMove )
	{
		MoveResult = MR_Continue;
		return;
	}
	if( bAdjusting )
	{
		MoveResult = Pawn->moveToward( AdjustLoc, MoveTarget );
		bAdjusting = (MoveResult == MR_Continue);
	}
	if( bAdjusting )
		return;

	Destination = MoveTarget->Location;
	if( Pawn->Physics == PHYS_Flying && MoveTarget->IsA(APawn::StaticClass()) )
		Destination.Z += 0.7f * MoveTarget->CollisionHeight;
	else if( Pawn->Physics == PHYS_Spider )
		Destination = Destination - MoveTarget->CollisionRadius * Pawn->Floor;
	if( TacticalMoveType == 1 )
		ApplyBasicTacticalMoves();

	FLOAT OldDesiredSpeed = Pawn->DesiredSpeed;
	MoveResult = Pawn->moveToward( FVector(Destination), MoveTarget );
	if( MoveResult != MR_Continue )
	{
		EndLatentMovement();
		return;
	}

	// a walking pawn above a target it cannot see gives up
	if( MoveTarget && Pawn && Pawn->Physics == PHYS_Walking )
	{
		FLOAT DeltaZ = Pawn->Location.Z - Destination.Z;
		FVector Delta2D( Pawn->Location.X - Destination.X, Pawn->Location.Y - Destination.Y, 0.f );
		FLOAT Close = ((MoveAtFinalDestinationDistance <= 0.f) || (MoveTarget != MoveFinalDestinationActor)) ? Pawn->CollisionRadius : MoveAtFinalDestinationDistance;
		if( Delta2D.SizeSquared() < Close * Close )
		{
			MoveTimer -= Pawn->AvgPhysicsTime;
			if( Pawn->MaxStepHeight + Pawn->MaxStepHeight + Pawn->CollisionRadius < DeltaZ )
			{
				FCheckResult Hit(1.f);
				GetLevel()->SingleLineCheck( Hit, Pawn, Destination, Pawn->Location, TRACE_World|TRACE_StopAtFirstHit );
				if( Hit.Time < 1.f && Hit.Actor != MoveTarget )
				{
					MoveResult = MR_TimeOut;
					EndLatentMovement();
					return;
				}
			}
		}
	}
	if( MoveTarget && Pawn )
	{
		Destination = MoveTarget->Location;
		if( !MoveTarget->IsA(APawn::StaticClass()) )
			return;
		Pawn->DesiredSpeed = OldDesiredSpeed;
		if( Pawn->bCanSwim || !MoveTarget->PhysicsVolume->bWaterVolume )
			return;
		MoveTimer = -1.f;
		return;
	}
	MoveResult = MR_NoPawn;
	EndLatentMovement();
	unguardexec;
}
IMPLEMENT_FUNCTION( AController, AI_PollMoveToActor, execPollMoveToActor );

// Stock 0x1037d6a0: the threshold is clamped to 364..32768 (default 2000).
void AController::execFinishRotation( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFinishRotation);
	P_GET_INT_OPTX(Threshold,2000);
	P_FINISH;
	if( Threshold < 364 )
		Threshold = 364;
	else if( Threshold >= 32768 )
		Threshold = 32768;
	FinishRotationThreshold = Threshold;
	GetStateFrame()->LatentAction = AI_PollFinishRotation;
	unguardexec;
}

// Stock 0x1037d780.
void AController::execPollFinishRotation( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execPollFinishRotation);
	if( Pawn )
	{
		INT YawDiff = Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535);
		if( YawDiff < 0 )
			YawDiff = -YawDiff;
		if( (FLOAT)YawDiff >= FinishRotationThreshold && (FLOAT)YawDiff <= 65535.f - FinishRotationThreshold )
			return;
	}
	GetStateFrame()->LatentAction = 0;
	unguardexec;
}
IMPLEMENT_FUNCTION( AController, AI_PollFinishRotation, execPollFinishRotation );

// Stock 0x1037e800: where and when the enemy was last seen (and detected), and from where.
void AController::EnemySeen( const FVector& EnemyLocation )
{
	FLOAT Now = GetLevel()->TimeSeconds;
	LastEnemySeenLocation = EnemyLocation;
	LastEnemySeeingLocation = Pawn->Location;
	LastEnemySeenTime = Now;
	LastEnemyDetectedLocation = EnemyLocation;
	LastEnemyDetectionLocation = Pawn->Location;
	LastEnemyDetectedTime = Now;
}

// Stock 0x1037ea00.
AActor* AController::HandleSpecial( AActor* bestPath, INT bClearSpecialColliders )
{
	guard(AController::HandleSpecial);
	if ( !Pawn->bCanDoSpecial || GoalList[3] )
		return bestPath;	//limit AI special handling depth
	AActor* newGoal = bestPath->eventSpecialHandling(Pawn);
	if ( newGoal && (newGoal != bestPath) )
	{
		if ( Pawn->actorReachable(newGoal) )
			return newGoal;
		UBOOL bCanReachGoal = 0;
		if ( Pawn->findPathToward( newGoal, newGoal->Location, NULL, 1, bClearSpecialColliders, 0.f, bCanReachGoal ) > 0.f )
			bestPath = SetPath( 0, bClearSpecialColliders );
	}
	return bestPath;
	unguard;
}

// Stock 0x103064b0.
INT AController::AcceptNearbyPath( AActor* goal )
{
	return false;
}

// Stock 0x1037eb30.
INT AAIController::AcceptNearbyPath( AActor* goal )
{
	return goal && goal->IsA(APawn::StaticClass());
}

// Stock 0x103818f0: the move toward an actor, with the tactical move the script asks for (TMT_Serpentine,
// TMT_Basic) on the navigation network.
void AController::execMoveToActor( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execMoveToActor);
	P_GET_ACTOR(DestinationActor);
	P_GET_BYTE(DesiredTacticalMoveType);
	P_GET_ACTOR_OPTX(FinalDestinationActor,NULL);
	P_GET_FLOAT_OPTX(AtFinalDestinationDistance2D,0.f);
	P_GET_ACTOR_OPTX(ViewFocus,NULL);
	P_GET_FLOAT_OPTX(Speed,DefaultMoveSpeed);
	P_FINISH;

	if( Speed <= 0.f )
		Speed = 1.f;
	MoveFinalDestinationActor = FinalDestinationActor;
	MoveResult = MR_Error;
	MoveAtFinalDestinationDistance = (AtFinalDestinationDistance2D > 0.f) ? AtFinalDestinationDistance2D : -1.f;
	if( !DestinationActor || !Pawn )
		return;

	FVector Move = DestinationActor->Location - Pawn->Location;
	SetMoveSpeed( Pawn, Speed );
	MoveTarget = DestinationActor;
	Focus = ViewFocus ? ViewFocus : DestinationActor;
	Pawn->setMoveTimer( Move.Size(), DestinationActor );
	Destination = MoveTarget->Location;
	bAdjusting = false;
	GetStateFrame()->LatentAction = AI_PollMoveToActor;
	AdjustLoc = Destination;
	Pawn->ClearSerpentine();

	FLOAT NewDestinationOffset = 0.f;
	TacticalMoveType = DesiredTacticalMoveType;
	if( DesiredTacticalMoveType == 2 )
	{
		if( !Pawn->bSmoothTurns )
		{
			Pawn->bSmoothTurns = true;
			GLog->Logf( TEXT("Warning (%s/%s): execMoveToActor forced bSmoothTurns=true for NPC using TMT_Serpentine"), GetName(), Pawn->GetName() );
		}
		if( !DestinationActor->IsA(ANavigationPoint::StaticClass()) && Pawn->bResortToBasicTacticalMoves )
			TacticalMoveType = 1;
	}

	ANavigationPoint* NavGoal = DestinationActor->IsA(ANavigationPoint::StaticClass()) ? (ANavigationPoint*)DestinationActor : NULL;
	CurrentPath = NULL;
	if( NavGoal )
	{
		if( NavGoal->bSpecialMove )
			NavGoal->eventSuggestMovePreparation(Pawn);
		if( !Pawn->ValidAnchor() )
		{
			if( Pawn->bResortToBasicTacticalMoves && TacticalMoveType == 2 )
				TacticalMoveType = 1;
		}
		else
		{
			// if the reachspec isn't currently supported by the pawn
			// then give the pawn an opportunity to perform some latent preparation 
			CurrentPath = Pawn->Anchor->GetReachSpecTo(NavGoal);
			if( CurrentPath )
			{
				FVector PathDir = (CurrentPath->End->Location - CurrentPath->Start->Location).UnsafeNormal();
				if( (PathDir | Pawn->Rotation.Vector()) <= -0.707 )
					CurrentPath = NULL;		// (a path behind the pawn)
				else
				{
					if( !CurrentPath->supports( (INT)Pawn->CollisionRadius, (INT)Pawn->CollisionHeight, Pawn->calcMoveFlags(), (INT)Pawn->MaxFallSpeed ) )
						eventPrepareForMove(NavGoal, CurrentPath);
					if( TacticalMoveType == 2 )
					{
						CurrentPathDir = PathDir;
						Pawn->StartNewSerpentine( PathDir, CurrentPath->Start->Location );
					}
					else
						CurrentPathDir = FVector(0.f,0.f,0.f);
				}
			}
		}

		if( !Pawn->bSmoothTurns )
		{
			ANavigationPoint* NavTarget = MoveTarget && MoveTarget->IsA(ANavigationPoint::StaticClass()) ? (ANavigationPoint*)MoveTarget : NULL;
			if( TacticalMoveType != 0 && NavTarget && NavTarget->bNeverUseStrafing )
				TacticalMoveType = 0;
		}
		else if( !NavGoal->bNeverUseStrafing && !NavGoal->bForceNoStrafing )
		{
			if( CurrentPath && TacticalMoveType != 2 )
			{
				// round corners smoothly
				// start serpentine dir in current direction
				Pawn->SerpentineTime = 0.f;
				Pawn->SerpentineDir = Pawn->Velocity.SafeNormal();
				Pawn->SerpentineDist = Clamp((FLOAT)CurrentPath->CollisionRadius - Pawn->CollisionRadius,0.f,4.f * Pawn->CollisionRadius)
										* (appFrand() + 0.5f);
				FLOAT DP = Pawn->SerpentineDir | CurrentPathDir;
				FLOAT DistModifier = 1.f - DP*DP*DP*DP;
				if( (DP < 0.f) && (DistModifier < 0.5f) )
					Pawn->SerpentineTime = 0.8f;
				else
					Pawn->SerpentineDist *= DistModifier; 
			}
			if( NavGoal != RouteGoal )
				NewDestinationOffset = (appFrand() * 0.3f + 0.7f) * ::Max(0.f, Pawn->NextPathRadius - Pawn->CollisionRadius);
		}
	}
	Pawn->DestinationOffset = NewDestinationOffset;
	Pawn->NextPathRadius = 0.f;
	if( !bPreparingMove )
	{
		MoveResult = Pawn->moveToward( Destination, MoveTarget );
		if( MoveResult == MR_DestinationReached )
			MoveResult = MR_DestinationReachedPending;
		else if( MoveResult == MR_DestinationReachedFinal )
			MoveResult = MR_DestinationReachedFinalPending;
	}
	unguardexec;
}

/*-----------------------------------------------------------------------------
	Sight.
-----------------------------------------------------------------------------*/

// Stock 0x1037d800: from the eyes to the middle of the other actor, then to its eyes.
DWORD AController::LineOfSightToFast( AActor* Other, DWORD TraceFlags )
{
	guard(AController::LineOfSightToFast);
	if( !Other || !Pawn )
		return 0;
	FVector ViewPoint = Pawn->Location;
	ViewPoint.Z += Pawn->BaseEyeHeight;
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck( Hit, this, Other->Location, ViewPoint, TraceFlags );
	if( Hit.Actor )
	{
		if( Hit.Actor != Other )
		{
			FVector OtherEyes = Other->Location;
			if( Other->IsA(APawn::StaticClass()) )
				OtherEyes.Z += ((APawn*)Other)->BaseEyeHeight;
			else
				OtherEyes.Z += Other->CollisionHeight * 0.85;
			GetLevel()->SingleLineCheck( Hit, this, OtherEyes, ViewPoint, TraceFlags );
		}
		if( Hit.Actor && Hit.Actor != Other )
			return 0;
	}
	return 1;
	unguard;
}

// Stock 0x1037d9e0: the test of build 829 (middle, top and bottom, then the sides of the other actor); the
// enemy gets the fast test unless the checks must be robust, and then the sides are seen from the other's eyes.
DWORD AController::LineOfSightTo( AActor* Other, INT bUseLOSFlag, INT bRobustLOSChecks, DWORD TraceFlags )
{
	guard(AController::LineOfSightTo);
	if( !Other || !Pawn )
		return 0;

	FVector ViewPoint = Pawn->Location;
	ViewPoint.Z += Pawn->BaseEyeHeight;
	FCheckResult Hit(1.f);
	if( Other == ControllerEnemy && !bRobustLOSChecks )
		return LineOfSightToFast( Other, TraceFlags );

	GetLevel()->SingleLineCheck( Hit, this, Other->Location, ViewPoint, TraceFlags );
	if( !Hit.Actor || Hit.Actor == Other )
		return 1;

#if U2_RETAIL
	// (Stock: the squared distance stored as a float.)
	FLOAT distSq = appStoredFloat( (Other->Location - Pawn->Location).SizeSquared() );
#else
	FLOAT distSq = (Other->Location - Pawn->Location).SizeSquared();
#endif
	if( distSq > 64000000.f )
		return 0;
	if( (!bIsPlayer || !Other->IsA(APawn::StaticClass())) && distSq > 4000000.f )
		return 0;

	//try viewpoint to head
	if( !bUseLOSFlag || !bLOSflag )
	{
		GetLevel()->SingleLineCheck( Hit, this, Other->Location + FVector(0.f,0.f,Other->CollisionHeight), ViewPoint, TraceFlags );
		if( !Hit.Actor || Hit.Actor == Other )
			return 1;
		GetLevel()->SingleLineCheck( Hit, this, Other->Location - FVector(0.f,0.f,Other->CollisionHeight), ViewPoint, TraceFlags );
		if( !Hit.Actor || Hit.Actor == Other )
			return 1;
	}
	if( (!bUseLOSFlag || bLOSflag) && (Other->CollisionRadius / distSq * Other->CollisionRadius >= 0.0001f) )
	{
		//try checking sides - look at dist to four side points, and cull furthest and closest
		AActor* Target = Other;
		if( bRobustLOSChecks && Other->IsA(APawn::StaticClass()) )
		{
			ViewPoint = Other->Location;
			ViewPoint.Z += ((APawn*)Other)->BaseEyeHeight;
			Target = Pawn;
		}
		FVector SideDir = (ViewPoint - Target->Location) ^ FVector(0.f,0.f,1.f);
		SideDir.Normalize();
		FVector Points[2];
#if U2_RETAIL
		// (Stock: the radius times the side direction comes from an out-of-line product, stored.)
		FVector Side( appStoredFloat( (DOUBLE)Target->CollisionRadius*SideDir.X ), appStoredFloat( (DOUBLE)Target->CollisionRadius*SideDir.Y ),
			appStoredFloat( (DOUBLE)Target->CollisionRadius*SideDir.Z ) );
		Points[0] = Target->Location - Side;
		Points[1] = Target->Location + Side;
#else
		Points[0] = Target->Location - Target->CollisionRadius * SideDir;
		Points[1] = Target->Location + Target->CollisionRadius * SideDir;
#endif
		GetLevel()->SingleLineCheck( Hit, this, Points[0], ViewPoint, TraceFlags );
		if( Hit.Actor && Hit.Actor != Target )
		{
			GetLevel()->SingleLineCheck( Hit, this, Points[1], ViewPoint, TraceFlags );
			if( Hit.Actor && Hit.Actor != Target )
				return 0;
		}
		return 1;
	}
	return 0;
	unguard;
}

// Stock 0x1037e890: a pawn that loses its enemy beyond its SightRadius does so.
void AController::CheckEnemyVisible()
{
	guard(AController::CheckEnemyVisible);
	clock(GetLevel()->SeeCycles);
	if( (!Pawn->bSightRadiusLoseEnemy || (Pawn->Location - ControllerEnemy->Location).Size() <= Pawn->SightRadius)
		&& LineOfSightTo( ControllerEnemy, 0, 1, TRACE_World|TRACE_StopAtFirstHit ) )
		EnemySeen( ControllerEnemy->Location );
	else
		eventEnemyNotVisible();
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x10382140: Legend's sight: radii by attitude (SightRadius, SightRadiusFriend(Alert)), the other pawn's
// Visibility and SeenRadius, SeeOtherOdds, the field of view out of SeenRadiusNoFOV; a pawn that cannot move
// (MaxDesiredSpeed <= 0) has no limits but the radius and takes the fast line test.
DWORD AController::SeeActor( AActor* Other, INT bMaySkipChecks, INT bRobustLOSChecks, EAttitude Attitude, INT bAlert, DWORD TraceFlags )
{
	guard(AController::SeeActor);
	if( !Other || !Pawn )
		return 0;
	if( Other == ControllerEnemy )
		return LineOfSightTo( Other, 0, bRobustLOSChecks, TraceFlags );
	if( bMaySkipChecks )
		bLOSflag = !bLOSflag;

	FLOAT MaxDist;
	if( Attitude == ATTITUDE_Friend )
		MaxDist = bAlert ? Pawn->SightRadiusFriendAlert : Pawn->SightRadiusFriend;
	else
		MaxDist = Pawn->SightRadius;
	UBOOL bStationary = (Pawn->MaxDesiredSpeed <= 0.f);
	FLOAT NoFOVRadius = -1.f;
	if( Other->IsA(APawn::StaticClass()) )
	{
		APawn* OtherPawn = (APawn*)Other;
		FLOAT Radius = bStationary ? MaxDist : ::Min(MaxDist, OtherPawn->SeenRadius);
		FLOAT VisFactor = OtherPawn->Visibility * 0.0078125f;
		if( VisFactor > 1.f )
			VisFactor = 1.f;
		NoFOVRadius = OtherPawn->SeenRadiusNoFOV;
#if U2_RETAIL
		MaxDist = appStoredFloat( VisFactor * Radius );
#else
		MaxDist = VisFactor * Radius;
#endif
	}
	if( MaxDist <= 0.f )
		return 0;

#if U2_RETAIL
	// (Stock: the radius, its square and the squared distance are stored as floats before they are compared.)
	FLOAT MaxDistSq = appStoredFloat( (DOUBLE)MaxDist * MaxDist );
	FLOAT DistSq = appStoredFloat( (Other->Location - Pawn->Location).SizeSquared() );
#else
	FLOAT MaxDistSq = MaxDist * MaxDist;
	FLOAT DistSq = (Other->Location - Pawn->Location).SizeSquared();
#endif
	if( DistSq > MaxDistSq )
		return 0;
	if( !bStationary && bMaySkipChecks )
	{
		if( (DistSq > MaxDistSq * 0.25f) && (appFrand() < 0.5) )
			return 0;
		if( (Pawn->Region.Zone != Other->Region.Zone) && (MaxDistSq * 0.04f < appFrand() * DistSq) )
			return 0;
	}
	if( Pawn->SeeOtherOdds > 0.f )
	{
		if( !appFDecision(Pawn->SeeOtherOdds) )
			return 0;
		return LineOfSightToFast( Other, TraceFlags );
	}

	UBOOL bCheckedFOV = 0;
	FVector SightDir(0.f,0.f,0.f), LookDir(0.f,0.f,0.f);
	if( NoFOVRadius <= 0.f || (Other->Location - Pawn->Location).Size() > NoFOVRadius )
	{
		// check field of view
		bCheckedFOV = 1;
		SightDir = (Other->Location - Pawn->Location).SafeNormal();
		LookDir = Rotation.Vector();
		if( (SightDir | LookDir) < Pawn->PeripheralVision )
			return 0;
	}
	if( bStationary )
		return LineOfSightToFast( Other, TraceFlags );
	if( bMaySkipChecks && (appFrand() * DistSq > MaxDistSq * 0.01f) )
	{
		if( bCheckedFOV )
		{
			// lower FOV vertically
			SightDir.Z *= 2.f;
			SightDir.Normalize();
			if( (SightDir | LookDir) < Pawn->PeripheralVision )
				return 0;
		}
		// notice other pawns at very different heights less than those at same height
#if U2_RETAIL
		// (Stock: the height difference and the random number are stored as floats.)
		FLOAT heightMod = appStoredFloat( Abs( appStoredFloat( (DOUBLE)Other->Location.Z - Pawn->Location.Z ) ) );
		FLOAT HeightOdds = appStoredFloat( appFrand() );
		if( HeightOdds < (DOUBLE)heightMod/DistSq * heightMod )
			return 0;
#else
		FLOAT heightMod = Abs(Other->Location.Z - Pawn->Location.Z);
		if( appFrand() < heightMod/DistSq * heightMod )
			return 0;
#endif
	}
	return LineOfSightTo( Other, bMaySkipChecks, bRobustLOSChecks, TraceFlags );
	unguard;
}

// Stock 0x103825e0: the other controllers that wait for it (SightCounter run out) may see this pawn.
void AController::ShowSelf()
{
	guard(AController::ShowSelf);
	if( !Pawn->Visibility || IgnoredByOthers() )
		return;
	clock(GetLevel()->SeeCycles);
	for( AController *C=Level->ControllerList; C!=NULL; C=C->nextController )
	{
		if( C!=this && !C->bStasis && C->Pawn && (C->SightCounter < 0.f) )
		{
			UBOOL bAlert = (ControllerEnemy != NULL) || Pawn->bAlert;
			UBOOL bSeeEnemy = C->IsProbing(NAME_SeeEnemy);
			UBOOL bSeeFriend = C->IsProbing(NAME_SeeFriend);
			UBOOL bSeeAlertFriend = bAlert && C->IsProbing(NAME_SeeAlertFriend);
			if( bSeeEnemy || bSeeFriend || bSeeAlertFriend )
			{
				EAttitude Attitude = C->GetAttitudeTo( Pawn );
				if( ((Attitude == ATTITUDE_Enemy) && bSeeEnemy) || ((Attitude == ATTITUDE_Friend) && (bSeeFriend || bSeeAlertFriend)) )
				{
					if( C->SeeActor( Pawn, 1, 0, Attitude, bAlert, TRACE_World|TRACE_StopAtFirstHit ) )
					{
						if( Attitude == ATTITUDE_Enemy )
						{
							if( C->Pawn )
								C->EnemySeen( Pawn->Location );
							C->eventSeeEnemy( Pawn );
						}
						else if( bSeeAlertFriend )
							C->eventSeeAlertFriend( Pawn );
						else if( bSeeFriend )
							C->eventSeeFriend( Pawn );
					}
				}
			}
		}
		if( !Pawn )
			break;
	}
	unclock(GetLevel()->SeeCycles);
	unguard;
}

// Stock 0x1037f060: the pawn put at TestLocation with the test size; true when the other pawn cannot see it there.
INT AController::CheckLOSFor( const APawn& Other, const FVector& TestLocation, FLOAT TestRadius, FLOAT TestHeight )
{
	guard(AController::CheckLOSFor);
	Pawn->SetCollisionSize( TestRadius, TestHeight );
	if( GetLevel()->FarMoveActor( Pawn, TestLocation, 1, 0, 0 ) )
		return !Other.Controller->LineOfSightTo( Pawn, 0, 1, TRACE_ProjTargets|TRACE_StopAtFirstHit );
	return 0;
	unguard;
}

// Stock 0x10381700.
void AController::execLineOfSightTo( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execLineOfSightTo);
	P_GET_ACTOR(Other);
	P_GET_UBOOL_OPTX(bRobustLOSChecks,0);
	P_GET_INT_OPTX(TraceFlags,TRACE_World|TRACE_StopAtFirstHit);
	P_FINISH;
	*(DWORD*)Result = LineOfSightTo( Other, 0, bRobustLOSChecks, TraceFlags );
	unguardexec;
}

// Stock 0x10382a40.
void AController::execCanSee( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execCanSee);
	P_GET_ACTOR(Other);
	P_GET_UBOOL_OPTX(bRobustLOSChecks,0);
	P_GET_INT_OPTX(TraceFlags,TRACE_World|TRACE_StopAtFirstHit);
	P_FINISH;
	*(DWORD*)Result = SeeActor( Other, 0, bRobustLOSChecks, ATTITUDE_None, 0, TraceFlags );
	unguardexec;
}

/*-----------------------------------------------------------------------------
	Hearing (Legend: hearing radius from HearingThreshold and Alertness; zone, line of sight, muffled and
	around-corner hearing by the pawn's flags).
-----------------------------------------------------------------------------*/

// Stock 0x1037df00.
INT AController::CanHear( FVector NoiseLoc, FLOAT Loudness, AActor* Other )
{
	guard(AController::CanHear);
	if ( !Other->Instigator || !Other->Instigator->Controller || !Pawn )
		return 0;

	FLOAT DistSq = (Pawn->Location - NoiseLoc).SizeSquared();
	FLOAT Perceived = ::Max(Pawn->Alertness + 1.f, 0.f) * Pawn->HearingThreshold * Pawn->HearingThreshold * Loudness;
	if ( DistSq > Perceived )
		return 0;

	if ( (Pawn->bSameZoneHearing || Pawn->bAdjacentZoneHearing) && (Pawn->Region.Zone == Other->Region.Zone) )
		return 1;
	if ( Pawn->bAdjacentZoneHearing && (GetLevel()->Model->Zones[Pawn->Region.ZoneNumber].Connectivity & ((QWORD)1 << Other->Region.ZoneNumber)) )
		return 1;
	if ( !Pawn->bLOSHearing )
		return 0;

	FVector ViewPoint = Pawn->Location;
	ViewPoint.Z += Pawn->BaseEyeHeight;
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck( Hit, this, NoiseLoc, ViewPoint, TRACE_Level );
	if ( Hit.Time == 1.f )
		return 1;

	if ( Pawn->bMuffledHearing && (DistSq * 4.f < Perceived) )
	{
		// the walls between muffle the noise by their thickness
		FCheckResult HitIn(1.f), HitOut(1.f);
		GetLevel()->SingleLineCheck( HitIn, this, NoiseLoc, ViewPoint, TRACE_Level );
		GetLevel()->SingleLineCheck( HitOut, this, ViewPoint, NoiseLoc, TRACE_Level );
		FLOAT Thickness = (HitIn.Location - HitOut.Location).SizeSquared();
		if ( Thickness * Thickness + DistSq * 4.f < Perceived )
			return 1;
	}

	if ( Pawn->bAroundCornerHearing )
	{
		// a path node near both, that sees both, carries the noise; the 32 closest are tried
		Perceived *= 0.125f;
		ANavigationPoint* Nodes[32];
		INT Keys[32];
		INT Num = 0;
		for ( ANavigationPoint* Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		{
			if ( !Nav->bPropagatesSound )
				continue;
			FLOAT NavDistSq = (Nav->Location - Pawn->Location).SizeSquared();
			FLOAT OtherDistSq = (Nav->Location - Other->Location).SizeSquared();
			if ( NavDistSq < Perceived && OtherDistSq < Perceived )
			{
				INT Key = (INT)(NavDistSq + OtherDistSq);
				INT i = 0;
				while ( i < Num && Keys[i] < Key )
					i++;
				if ( i < 32 )
				{
					INT Last = (Num < 32) ? Num : 31;
					for ( INT j=Last; j>i; j-- )
					{
						Nodes[j] = Nodes[j-1];
						Keys[j] = Keys[j-1];
					}
					Nodes[i] = Nav;
					Keys[i] = Key;
					if ( Num < 32 )
						Num++;
				}
			}
		}
		for ( INT i=0; i<Num; i++ )
			if ( GetLevel()->Model->FastLineCheck( Nodes[i]->Location, NoiseLoc )
				&& GetLevel()->Model->FastLineCheck( Nodes[i]->Location, ViewPoint ) )
				return 1;
	}
	return 0;
	unguard;
}

// Stock 0x1037e440: the noise goes to the controllers whose enemy its maker is (only those with the same tag,
// unless a player is involved).
void AActor::CheckNoiseHearing( FLOAT Loudness )
{
	guard(AActor::CheckNoiseHearing);

	FLOAT CurrentTime = GetLevel()->TimeSeconds;

	// allow only one noise per 0.2 seconds from a given instigator & area (within 50 units) unless much louder 
	// check the two sound slots
	if ( (Instigator->noise1time > CurrentTime - 0.2f)
		 && ((Instigator->noise1spot - Location).SizeSquared() < 2500.f) 
		 && (Instigator->noise1loudness >= 0.9f * Loudness) )
		return;
	if ( (Instigator->noise2time > CurrentTime - 0.2f)
		 && ((Instigator->noise2spot - Location).SizeSquared() < 2500.f) 
		 && (Instigator->noise2loudness >= 0.9f * Loudness) )
		return;

	// put this noise in a slot
	if ( Instigator->noise1time < CurrentTime - 0.18f )
	{
		Instigator->noise1time = CurrentTime;
		Instigator->noise1spot = Location;
		Instigator->noise1loudness = Loudness;
	}
	else if ( Instigator->noise2time < CurrentTime - 0.18f )
	{
		Instigator->noise2time = CurrentTime;
		Instigator->noise2spot = Location;
		Instigator->noise2loudness = Loudness;
	}
	else if ( (((Instigator->noise1spot - Location).SizeSquared() < 2500.f) && (Instigator->noise1loudness <= Loudness))
			|| (Instigator->noise2loudness <= Loudness) ) 
	{
		Instigator->noise1time = CurrentTime;
		Instigator->noise1spot = Location;
		Instigator->noise1loudness = Loudness;
	}

	UBOOL bOnlyTagged = !Instigator->IsPlayer()
		&& (!Instigator->Controller->ControllerEnemy || !Instigator->Controller->ControllerEnemy->IsPlayer());
	for ( AController *C=Level->ControllerList; C!=NULL; C=C->nextController )
		if ( (C->GetAttitudeTo(Instigator) == ATTITUDE_Enemy) && C->IsProbing(NAME_HearNoise)
			&& (!bOnlyTagged || (C->Tag == Tag))
			&& C->CanHear(Location, Loudness, this) )
			C->eventHearNoise(Loudness, this);

	unguard;
}

// Stock 0x10378dd0: the node evaluator of FindRandomDest; end points are worth more.
static FLOAT FindRandomPath( ANavigationPoint* CurrentNode, APawn* seeker, FLOAT bestWeight )
{
	if ( CurrentNode->bEndPoint )
		return appFrand() + 1000.f;
	return appFrand();
}

// Stock 0x10381530.
void AController::execFindRandomDest( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindRandomDest);
	P_GET_UBOOL_OPTX(bClearPaths,0);
	P_GET_UBOOL_OPTX(bClearSpecialColliders,1);
	P_FINISH;
	if ( !Pawn )
		return;
	UnClockScriptCycles();
	clock(GetLevel()->FindPathCycles);
	if ( bClearPaths )
		Pawn->clearPaths();
	ANavigationPoint* bestPath = NULL;
	UBOOL bCanReachGoal = 0;
	if ( Pawn->findPathToward( NULL, FVector(0,0,0), &FindRandomPath, 1, bClearSpecialColliders, 0.f, bCanReachGoal ) > 0.f
		&& RouteGoal && RouteGoal->IsA(ANavigationPoint::StaticClass()) )
		bestPath = (ANavigationPoint*)RouteGoal;
	unclock(GetLevel()->FindPathCycles);
	ClockScriptCycles();
	*(ANavigationPoint**)Result = bestPath; 
	unguardexec;
}

// Stock 0x10381820.
void AController::execEndClimbLadder( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execEndClimbLadder);
	P_FINISH;
	if ( (GetStateFrame()->LatentAction == AI_PollMoveToActor)
		&& Pawn && MoveTarget && MoveTarget->IsA(ALadder::StaticClass()) )
	{
		if ( Pawn->IsOverlapping(MoveTarget) )
			Pawn->Anchor = (ANavigationPoint*)MoveTarget;
		GetStateFrame()->LatentAction = 0;
	}
	unguardexec;
}

// Stock 0x10382870: a mover in the way of a navigation point is the script's business; else the pawn tries to
// get around the wall (the tactical move turns the other way).
void AAIController::AdjustFromWall( FVector HitNormal, AActor* HitActor )
{
	guard(AAIController::AdjustFromWall);
	if ( !bAdjustFromWalls )
		return;
	if ( (GetStateFrame()->LatentAction != AI_PollMoveToPoint) && (GetStateFrame()->LatentAction != AI_PollMoveToActor) )
		return;
	if ( Pawn && MoveTarget && HitActor && HitActor->IsA(AMover::StaticClass()) && MoveTarget->HasAssociatedLevelGeometry(HitActor) )
	{
		ANavigationPoint* Nav = MoveTarget->IsA(ANavigationPoint::StaticClass()) ? (ANavigationPoint*)MoveTarget : NULL;
		if ( Nav && Nav->eventSuggestMovePreparation(Pawn) )
			return;
		eventNotifyHitMover( HitNormal, (AMover*)HitActor );
		return;
	}
	if ( !bAdjusting )
	{
		if ( TacticalMoveType == 2 )
			Pawn->SerpentineDir *= -1.f;
		else if ( TacticalMoveType == 1 )
			bTacticalDir = !bTacticalDir;
		if ( Pawn->PickWallAdjust(HitNormal) )
			return;
	}
	MoveTimer = -1.f;
	unguard;
}

// Stock 0x103d7c10.
void AAIController::ClockScriptCycles()
{
	if( GScriptEntryTag > 0 )
		clock(GetLevel()->PCNPCScriptCycles);
}

// Stock 0x103d7c40.
void AAIController::UnClockScriptCycles()
{
	if( GScriptEntryTag > 0 )
		unclock(GetLevel()->PCNPCScriptCycles);
}

// Stock 0x10308b60.
FRotator AController::GetAimRotation()
{
	return AimRotation;
}

/*-----------------------------------------------------------------------------
	Cover (Legend): places where the pawn cannot be seen by the pawn it avoids.
-----------------------------------------------------------------------------*/

// Stock 0x1063bda8: the default pawn of the class whose size the cover tests take.
static APawn* GCoverPawnDefaults = NULL;

// Stock 0x1037f160: not near a place the controller fears, and out of the other pawn's sight there.
INT AController::IsSafeSpot( const FVector& TestLocation, const APawn& PawnToAvoid )
{
	guard(AController::IsSafeSpot);
	for( INT i=0; i<FearLocations.Num(); i++ )
		if( GetLevel()->TimeSeconds < FearLocations(i).ExpireTime && (FearLocations(i).Location - TestLocation).Size() < 384.f )
			return 0;
	FVector OldLocation = Pawn->Location;
	FLOAT OldRadius = Pawn->CollisionRadius;
	FLOAT OldHeight = Pawn->CollisionHeight;
	INT bSafe = CheckLOSFor( PawnToAvoid, TestLocation, GCoverPawnDefaults->CollisionRadius, GCoverPawnDefaults->CollisionHeight );
	Pawn->SetCollisionSize( OldRadius, OldHeight );
	GetLevel()->FarMoveActor( Pawn, OldLocation, 1, 1, 0 );
	return bSafe;
	unguard;
}

// Stock 0x1037f2f0: 0 not safe, 1 safe, 2 safe and reachable (close enough to test); with bPathable a place on
// the network counts.
INT AController::ValidCoverLocation( const FVector& TestLocation, const APawn& PawnToAvoid, FLOAT DistSq, INT bTestReach, INT bPathable )
{
	guard(AController::ValidCoverLocation);
	if( !IsSafeSpot( TestLocation, PawnToAvoid ) )
		return 0;
	if( !bTestReach )
		return 1;
	if( DistSq <= 1440000.0 && PointReachable( TestLocation, 1440000.f ) )
		return 2;
	if( bPathable )
		return FindPathToPoint( TestLocation, NULL, 1, 1, 0 ) == PR_Reachable;
	return 0;
	unguard;
}

// The cover actors of the level that are world geometry block while cover is tested (inline in the stock
// execValidCoverActor, which logs a bad entry with the time, and execFindCoverSpot, which logs it without).
static void SetCoverActorCollision( AController* C, UBOOL bOn, UBOOL bLogTime )
{
	for( INT i=0; i<C->Level->CoverActorList.Num(); i++ )
	{
		AActor* A = C->Level->CoverActorList(i);
		if( !A || A->bDeleteMe )
		{
			if( bLogTime )
				debugf( NAME_DevSpam, TEXT("%8.3f WARNING: CoverActorList contains invalid entry at %d!"), C->GetLevel()->TimeSeconds, i );
			else
				debugf( NAME_DevSpam, TEXT("WARNING: CoverActorList contains invalid entry at %d!"), i );
		}
		else if( A->bWorldGeometry )
			A->SetCollision( bOn, bOn, bOn );
	}
}

// Stock 0x10380230.
void AController::execValidCoverActor( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execValidCoverActor);
	P_GET_ACTOR(CoverActor);
	P_GET_OBJECT(APawn,PawnToAvoid);
	P_GET_UBOOL(bTestReach);
	P_FINISH;
	if( !Pawn || !Pawn->Controller || !PawnToAvoid || !PawnToAvoid->Controller )
	{
		*(DWORD*)Result = 1;
		return;
	}
	if( !CoverActor )
	{
		*(DWORD*)Result = 0;
		return;
	}
	GCoverPawnDefaults = (APawn*)Pawn->GetClass()->GetDefaultObject();
	SetCoverActorCollision( this, 1, 1 );
	FLOAT DistSq = (CoverActor->Location - Pawn->Location).SizeSquared();
	*(DWORD*)Result = ValidCoverLocation( CoverActor->Location, *PawnToAvoid, DistSq, bTestReach, 1 );
	SetCoverActorCollision( this, 0, 1 );
	unguardexec;
}

// Stock 0x1063c2c8 (64 entries) and 0x1063bdac (their number): the places the current cover search found,
// nearest to the pawn first.
struct FCoverCandidate
{
	FVector	Location;
	FLOAT	DistSq;		// from the pawn
	INT		Type;		// where it came from: 5 navigation point, 2 cover point, 3 cover volume, 1 other cover actor (never read)
};
static FCoverCandidate GCoverCandidates[64];
static INT GNumCoverCandidates = 0;

// Stock 0x1037f420: a found place is a destination when it is safe and directly reachable (2), or with
// bIncludePathable pathable (1), the direction to it from the pawn makes a cosine in [CosMaxAngle,
// CosMinAngle] with the direction to the pawn to avoid, and a pathable place's path (the straight distance,
// then the summed squared legs of the route cache) is not longer than MaxDistSq. MinDistSq is not used.
INT AController::ValidCoverDestination( const FVector& TestLocation, const APawn& PawnToAvoid, FLOAT DistSq, FLOAT MinDistSq, FLOAT MaxDistSq, FLOAT CosMaxAngle, FLOAT CosMinAngle, INT bIncludePathable )
{
	guard(AController::ValidCoverDestination);
	if( DistSq > 1440000.0 && !bIncludePathable )
		return 0;
	INT Valid = ValidCoverLocation( TestLocation, PawnToAvoid, DistSq, 1, bIncludePathable );
	if( !Valid )
		return 0;
	FVector ToAvoid = PawnToAvoid.Location - Pawn->Location;
	FVector ToCover = TestLocation - Pawn->Location;
	FLOAT CosAngle = ToAvoid.SafeNormal() | ToCover.SafeNormal();
	if( CosAngle < CosMaxAngle || CosAngle > CosMinAngle )
		return 0;
	if( Valid == 2 )
		return 2;
	FLOAT PathDistSq = (Pawn->Location - TestLocation).SizeSquared();
	if( PathDistSq > MaxDistSq )
		return 0;
	for( INT i=1; i<16; i++ )
	{
		if( RouteCache[i-1] )
		{
			if( !RouteCache[i] )
			{
				// The last leg: the stock computes it and does not test it.
				PathDistSq += (RouteCache[i-1]->Location - TestLocation).SizeSquared();
				break;
			}
			PathDistSq += (RouteCache[i-1]->Location - RouteCache[i]->Location).SizeSquared();
		}
		if( PathDistSq > MaxDistSq )
			return 0;
	}
	return 1;
	unguard;
}

// Stock 0x1037f710: the floor under TestLocation (traced 4096 down) must be world geometry; the pawn is put
// there (FarMoveActor finds the spot it fits) and back. The place it got is added to the candidates (sorted by
// distance, at most 64) when its squared distance from the pawn and its height above the pawn are in range,
// no living team mate's current cover spot is within 100 of it, the list is not full of nearer places, and
// with bTraceCheck the line from the eyes of the pawn to avoid to it is blocked.
void AController::MaybeAddCoverLocation( const FVector& TestLocation, const APawn& PawnToAvoid, FLOAT MinDistSq, FLOAT MaxDistSq, FLOAT MinDeltaZ, FLOAT MaxDeltaZ, INT bTraceCheck, INT Type )
{
	guard(AController::MaybeAddCoverLocation);
	FVector CoverLocation(0,0,0);
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck( Hit, NULL, FVector(TestLocation.X, TestLocation.Y, TestLocation.Z - 4096.f), TestLocation, TRACE_World, FVector(0,0,0) );
	if( !Hit.Actor || !Hit.Actor->bWorldGeometry )
		return;
	FVector OldLocation = Pawn->Location;
	if( !GetLevel()->FarMoveActor( Pawn, Hit.Location + FVector(0.f,0.f,1.f) * GCoverPawnDefaults->CollisionHeight, 1, 0, 0 ) )
		return;
	CoverLocation = Pawn->Location;
	if( !GetLevel()->FarMoveActor( Pawn, OldLocation, 1, 1, 0 ) )
		debugf( NAME_Warning, TEXT("(ASSERT) couldn't restore location for %s in MaybeAddCoverLocation!"), Pawn->GetName() );
	FLOAT DistSq = (Pawn->Location - CoverLocation).SizeSquared();
	if( DistSq < MinDistSq || DistSq > MaxDistSq )
		return;
	FLOAT DeltaZ = CoverLocation.Z - Pawn->Location.Z;
	if( DeltaZ < MinDeltaZ || DeltaZ > MaxDeltaZ )
		return;
	if( GNumCoverCandidates == 64 && GCoverCandidates[63].DistSq <= DistSq )
		return;
	for( AController* C=GetLevel()->GetLevelInfo()->ControllerList; C; C=C->nextController )
		if( C != this && C->Pawn && C->Pawn->Health > 0 && Pawn->CompareTeams( C->Pawn, -1, 0 ) == 1 && C->CurrentCoverSpot
			&& Abs( C->CurrentCoverSpot->Location.Z - CoverLocation.Z ) < 100.0
			&& (C->CurrentCoverSpot->Location - CoverLocation).Size2D() < 100.0 )
			return;
	if( bTraceCheck )
	{
		FVector EyeLocation( PawnToAvoid.Location.X, PawnToAvoid.Location.Y, PawnToAvoid.Location.Z + PawnToAvoid.BaseEyeHeight );
		FCheckResult EyeHit(1.f);
		GetLevel()->SingleLineCheck( EyeHit, (AActor*)&PawnToAvoid, CoverLocation, EyeLocation, TRACE_ProjTargets | TRACE_StopAtFirstHit, FVector(0,0,0) );
		if( !EyeHit.Actor )
			return;
	}
	INT i;
	for( i=0; i<GNumCoverCandidates && GCoverCandidates[i].DistSq < DistSq; i++ );
	for( INT j=Min( GNumCoverCandidates-1, 62 ); j>=i; j-- )
		GCoverCandidates[j+1] = GCoverCandidates[j];
	GCoverCandidates[i].Location = CoverLocation;
	GCoverCandidates[i].DistSq = DistSq;
	GCoverCandidates[i].Type = Type;
	if( GNumCoverCandidates < 64 )
		GNumCoverCandidates++;
	unguard;
}

// Stock 0x1037fbd0: places behind a cover actor: 50 outside each trace vertex of a cover volume (away from its
// centre, traced), 50 behind a cover volume without vertices (seen from the pawn to avoid), or behind any
// other cover actor at 4 times its radius plus 50, at the height of its top.
void AController::MaybeAddCoverLocationSpecial( const AActor& CoverActor, const APawn& PawnToAvoid, FLOAT MinDistSq, FLOAT MaxDistSq, FLOAT MinDeltaZ, FLOAT MaxDeltaZ )
{
	guard(AController::MaybeAddCoverLocationSpecial);
	FVector Spot;
	INT Type;
	if( CoverActor.IsA(ACoverVolume::StaticClass()) )
	{
		const ACoverVolume& Volume = (const ACoverVolume&)CoverActor;
		if( Volume.TraceVertices.Num() )
		{
			for( INT i=0; i<Volume.TraceVertices.Num(); i++ )
			{
				const FVector& Vertex = Volume.TraceVertices(i);
				FVector Dir = FVector( Vertex.X - CoverActor.Location.X, Vertex.Y - CoverActor.Location.Y, 0.f ).SafeNormal();
				Spot = Vertex + Dir * 50.f;
				Spot.Z += 50.0;
				MaybeAddCoverLocation( Spot, PawnToAvoid, MinDistSq, MaxDistSq, MinDeltaZ, MaxDeltaZ, 1, 3 );
			}
			return;
		}
		FVector Dir = FVector( CoverActor.Location.X - PawnToAvoid.Location.X, CoverActor.Location.Y - PawnToAvoid.Location.Y, 0.f ).SafeNormal();
		Spot = CoverActor.Location + Dir * (FLOAT)(CoverActor.CollisionRadius + 50.0);
		Spot.Z += 50.0;
		Type = 3;
	}
	else
	{
		FVector Dir = FVector( CoverActor.Location.X - PawnToAvoid.Location.X, CoverActor.Location.Y - PawnToAvoid.Location.Y, 0.f ).SafeNormal();
		Spot = FVector( CoverActor.Location.X, CoverActor.Location.Y, CoverActor.Location.Z + CoverActor.CollisionHeight )
			+ Dir * (FLOAT)((CoverActor.CollisionRadius + 50.0) * 4.0);
		Type = 1;
	}
	MaybeAddCoverLocation( Spot, PawnToAvoid, MinDistSq, MaxDistSq, MinDeltaZ, MaxDeltaZ, 0, Type );
	unguard;
}

// Stock 0x1037feb0: gathers the candidates (navigation points but doors, lift centres, ladders and teleporters;
// cover points; places behind the other cover actors) without the pawn's doors, special moves and ladders, and
// spawns a CoverSpot at the nearest one ValidCoverDestination accepts.
ACoverSpot* AController::FindCoverSpot( const APawn& PawnToAvoid, FLOAT MinDistance, FLOAT MaxDistance, FLOAT MinDeltaZ, FLOAT MaxDeltaZ, FLOAT CosMinAngle, FLOAT CosMaxAngle, INT bIncludePathable )
{
	guard(AController::FindCoverSpot);
	FLOAT MinDistSq = MinDistance * MinDistance;
	FLOAT MaxDistSq = MaxDistance * MaxDistance;
	DWORD bOldCanOpenDoors = Pawn->bCanOpenDoors;
	DWORD bOldCanDoSpecial = Pawn->bCanDoSpecial;
	DWORD bOldCanClimbLadders = Pawn->bCanClimbLadders;
	Pawn->bCanOpenDoors = 0;
	Pawn->bCanDoSpecial = 0;
	Pawn->bCanClimbLadders = 0;
	GNumCoverCandidates = 0;
	for( ANavigationPoint* Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if( !Nav->IsA(ADoor::StaticClass()) && !Nav->IsA(ALiftCenter::StaticClass())
			&& !Nav->IsA(ALadder::StaticClass()) && !Nav->IsA(ATeleporter::StaticClass()) )
			MaybeAddCoverLocation( Nav->Location, PawnToAvoid, MinDistSq, MaxDistSq, MinDeltaZ, MaxDeltaZ, 1, 5 );
	for( INT i=0; i<Level->CoverActorList.Num(); i++ )
	{
		AActor* CoverActor = Level->CoverActorList(i);
		if( !CoverActor )
			debugf( NAME_DevSpam, TEXT("%8.3f WARNING: CoverActorList is corrupt at entry %d!"), GetLevel()->TimeSeconds, i );
		else if( CoverActor->IsA(ACoverPoint::StaticClass()) )
			MaybeAddCoverLocation( CoverActor->Location, PawnToAvoid, MinDistSq, MaxDistSq, MinDeltaZ, MaxDeltaZ, 1, 2 );
		else
			MaybeAddCoverLocationSpecial( *CoverActor, PawnToAvoid, MinDistSq, MaxDistSq, MinDeltaZ, MaxDeltaZ );
	}
	INT Best = -1;
	for( INT i=0; i<GNumCoverCandidates; i++ )
	{
		if( ValidCoverDestination( GCoverCandidates[i].Location, PawnToAvoid, GCoverCandidates[i].DistSq, MinDistSq, MaxDistSq, CosMaxAngle, CosMinAngle, bIncludePathable ) )
		{
			Best = i;
			break;
		}
	}
	ACoverSpot* Spot = NULL;
	if( Best >= 0 )
		Spot = (ACoverSpot*)GetLevel()->SpawnActor( ACoverSpot::StaticClass(), NAME_None, GCoverCandidates[Best].Location, FRotator(0,0,0) );
	Pawn->bCanOpenDoors = bOldCanOpenDoors;
	Pawn->bCanDoSpecial = bOldCanDoSpecial;
	Pawn->bCanClimbLadders = bOldCanClimbLadders;
	return Spot;
	unguard;
}

// Stock 0x10380590. (The scripts: U2NPCControllerBasic's cover states, FindCoverActor, with MinDistance 0 and
// delta Z +-2048; the spot becomes CurrentCoverSpot, the destination of the move.)
void AController::execFindCoverSpot( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindCoverSpot);
	P_GET_OBJECT(APawn,PawnToAvoid);
	P_GET_FLOAT(MinDistance);
	P_GET_FLOAT(MaxDistance);
	P_GET_FLOAT(MinDeltaZ);
	P_GET_FLOAT(MaxDeltaZ);
	P_GET_FLOAT(CosMinAngle);
	P_GET_FLOAT(CosMaxAngle);
	P_GET_UBOOL(bIncludePathable);
	P_FINISH;
	*(ACoverSpot**)Result = NULL;
	if( CosMinAngle <= CosMaxAngle )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: CosMinAngle <= CosMaxAngle") );
		return;
	}
	if( MinDistance >= MaxDistance )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: MinDistance >= MaxDistance") );
		return;
	}
	if( MinDeltaZ >= MaxDeltaZ )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: MinDeltaZ >= MaxDeltaZ") );
		return;
	}
	if( bDeleteMe || !IsValid() )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: Controller is invalid") );
		return;
	}
	if( !Pawn || Pawn->bDeleteMe || !Pawn->IsValid() )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: Pawn is invalid") );
		return;
	}
	if( !PawnToAvoid || PawnToAvoid->bDeleteMe || !PawnToAvoid->IsValid()
		|| !PawnToAvoid->Controller || PawnToAvoid->Controller->bDeleteMe || !PawnToAvoid->Controller->IsValid() )
	{
		debugf( NAME_Warning, TEXT("FindCoverSpot: PawnToAvoid is invalid") );
		return;
	}
	GCoverPawnDefaults = (APawn*)Pawn->GetClass()->GetDefaultObject();
	SetCoverActorCollision( this, 1, 0 );
	*(ACoverSpot**)Result = FindCoverSpot( *PawnToAvoid, MinDistance, MaxDistance, MinDeltaZ, MaxDeltaZ, CosMinAngle, CosMaxAngle, bIncludePathable );
	SetCoverActorCollision( this, 0, 0 );
	unguardexec;
#endif
}

/*-----------------------------------------------------------------------------
	XMP's text (build 2226) of natives the stock code also has, compared with the stock code (session 3):
	APlayerController::execUpdateURL (stock 0x1037ebf0), execGetDefaultURL (0x10382b70), execGetEntryLevel
	(0x1037ee10), execResetKeyboard (0x1037ef70), execConsoleCommand (0x1037a9d0) and
	AController::execPickAnyTarget (0x10381200) do the same; execFindStairRotation (0x1037ae30) and
	execPickTarget (0x10380a70) are corrected where marked.
-----------------------------------------------------------------------------*/

void APlayerController::execUpdateURL( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execUpdateURL);

	P_GET_STR(NewOption);
	P_GET_STR(NewValue);
	P_GET_UBOOL(bSaveDefault);
	P_FINISH;

	UGameEngine* GameEngine = CastChecked<UGameEngine>( GetLevel()->Engine );
	GameEngine->LastURL.AddOption( *(NewOption + TEXT("=") + NewValue) );
	if( bSaveDefault )
		GameEngine->LastURL.SaveURLConfig( TEXT("DefaultPlayer"), *NewOption, TEXT("User") );
	unguard;
}

void APlayerController::execGetDefaultURL( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execGetDefaultURL);

	P_GET_STR(Option);
	P_FINISH;

	FURL URL;
	URL.LoadURLConfig( TEXT("DefaultPlayer"), TEXT("User") );

	*(FString*)Result = FString( URL.GetOption(*(Option + FString(TEXT("="))), TEXT("")) );
	unguard;
}
#if !U2_RETAIL

// (CE Engine.dll 0x104bf2f0) The default URL protocol ("unreal").
void APlayerController::execGetURLProtocol( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execGetURLProtocol);
	P_FINISH;
	*(FString*)Result = FURL::DefaultProtocol;
	unguard;
}
#endif

void APlayerController::execGetEntryLevel( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execGetEntryLevel);
	P_FINISH;

	check(XLevel);
	check(XLevel->Engine);
	check((UGameEngine*)(XLevel->Engine));
	check(((UGameEngine*)(XLevel->Engine))->GEntry);

	*(ALevelInfo**)Result = ((UGameEngine*)(XLevel->Engine))->GEntry->GetLevelInfo();

	unguard;
}
#if !U2_RETAIL
void APlayerController::execSetViewTarget( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execResetKeyboard);

	P_GET_ACTOR(NewViewTarget);
	P_FINISH;

	ViewTarget = NewViewTarget;
	if ( ViewTarget == this )
		RealViewTarget = NULL;
	else
		RealViewTarget = Cast<AController>(ViewTarget);
	GetViewTarget();	
	if ( ViewTarget == this )
		RealViewTarget = NULL;
	unguard;
}
#endif

void APlayerController::execResetKeyboard( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execResetKeyboard);

	P_FINISH;

	UViewport* Viewport = Cast<UViewport>(Player);
	if( Viewport && Viewport->Input )
		ResetConfig(Viewport->Input->GetClass());
#if !U2_RETAIL
	unguard;
}

void APickup::execAddToNavigation( FFrame& Stack, RESULT_DECL )
{
	guard(APickup::execAddToNavigation);

	P_FINISH;

	if ( PickupCache )
	{
		if ( PickupCache->InventoryCache == this )
			PickupCache->InventoryCache = NULL;
		PickupCache = NULL;
	}

	// find searcher
	APawn *Searcher = NULL;
	for ( AController *C=Level->ControllerList; C!=NULL; C=C->nextController )
		if ( C->bIsPlayer && C->Pawn )
		{
			Searcher = C->Pawn;
			break;
		}
	if ( !Searcher )
		return;

	// find nearest path
	FSortedPathList EndPoints;
	for ( ANavigationPoint *N=Level->NavigationPointList; N!=NULL; N=N->nextNavigationPoint )
	{
		INT dist = (INT)(Location - N->Location).SizeSquared();
		if ( (dist < MAXPATHDISTSQ) && (Location.Z - N->Location.Z < UCONST_MAXSTEPHEIGHT + MAXJUMPHEIGHT) 
			&& (!N->InventoryCache || N->InventoryCache->bDeleteMe || (N->InventoryCache->MaxDesireability <= MaxDesireability)) )
		{
			EndPoints.addPath(N, dist);
		}
	}

	if ( EndPoints.numPoints > 0 )
		PickupCache = EndPoints.findEndAnchor(Searcher,this,Location,false,false);

	if ( PickupCache )
	{
		PickupCache->InventoryCache = this;
		PickupCache->InventoryDist = (Location - PickupCache->Location).Size();
	}
	unguard;
}

void APickup::execRemoveFromNavigation( FFrame& Stack, RESULT_DECL )
{
	guard(APickup::execRemoveFromNavigation);

	P_FINISH;

	if ( !PickupCache )
		return;
	if ( PickupCache->InventoryCache == this )
		PickupCache->InventoryCache = NULL;
	unguard;
}

void AController::execFindBestInventoryPath( FFrame& Stack, RESULT_DECL )
{
	guard(AController::execFindBestInventoryPath);

	P_GET_FLOAT_REF(Weight);
	P_FINISH;

	if ( !Pawn )
	{
		*(AActor**)Result = NULL; 
		return;
	}
	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	AActor * bestPath = NULL;
	PendingMover = NULL;
	bPreparingMove = false;

	// first, look for nearby dropped inventory
	if ( Pawn->ValidAnchor() )
	{
		if ( Pawn->Anchor->InventoryCache )
		{
			if ( Pawn->Anchor->InventoryCache->bDeleteMe )
				Pawn->Anchor->InventoryCache = NULL;
			else if ( Pawn->actorReachable(Pawn->Anchor->InventoryCache) )
			{
				*(AActor**)Result = Pawn->Anchor->InventoryCache;
				return;
			}
			else
				Pawn->Anchor->InventoryCache = NULL;
		}
	}

	*Weight = Pawn->findPathToward(NULL,FVector(0,0,0),&FindBestInventory, *Weight,false);
	if ( *Weight > 0.f )
		bestPath = SetPath();
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	//debugf( TEXT("FindBestInventory Path time %f for %s Enemy %d weight %f"),GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName, (Enemy != NULL),*Weight );
	clock(GScriptCycles);

	*(AActor**)Result = bestPath; 
#endif
	unguard;
}

void APlayerController::execConsoleCommand( FFrame& Stack, RESULT_DECL )
{
	guard(APlayerController::execConsoleCommand);

	P_GET_STR(Command);
	P_FINISH;

	*(FString*)Result = TEXT("");
	FStringOutputDevice StrOut;
	if( Player )
	{

		Player->Exec( *Command, StrOut );
		*(FString*)Result = *StrOut;
	}
	else
	{
		GetLevel()->Engine->Exec( *Command, StrOut );
		*(FString*)Result = *StrOut;
	}

	unguard;
}

// Stock 0x1037ae30 (compared; two differences from XMP marked "retail").
#if U2_RETAIL
void APlayerController::execFindStairRotation( FFrame& Stack, RESULT_DECL )
#else
void AController::execStopWaiting( FFrame& Stack, RESULT_DECL )
#endif
{
#if U2_RETAIL
	guardSlow(APlayerController::execFindStairRotation);

	P_GET_FLOAT(deltaTime);
#else
	guardSlow(AController::execStopWaiting);
#endif
	P_FINISH;

	// only recommend pitch if controller has a pawn, and frame rate isn't ridiculously low

#if U2_RETAIL
	if ( !Pawn || (deltaTime > 0.33) )
#else
	if( GetStateFrame()->LatentAction == EPOLL_Sleep )
		LatentFloat = -1.f;

	unguardSlow;
}

void AController::execValidPawn( FFrame& Stack, RESULT_DECL )
#endif
	{
#if U2_RETAIL
		*(DWORD*)Result = Rotation.Pitch;
		return;
#else
	guardSlow(AController::execValidPawn);
	P_GET_OBJECT(APawn,P);
	P_FINISH;

	*(UBOOL*)Result = P && P->ValidPawn();

	unguardSlow;
#endif
	}

#if U2_RETAIL
	if (Rotation.Pitch > 32768)
		Rotation.Pitch = (Rotation.Pitch & 65535) - 65536;
	
	FCheckResult Hit(1.f);
	FRotator LookRot = Rotation;
	LookRot.Pitch = 0;
	FVector Dir = LookRot.Vector();
	FVector EyeSpot = Pawn->Location + FVector(0,0,Pawn->BaseEyeHeight);
	FLOAT height = Pawn->CollisionHeight + Pawn->BaseEyeHeight; 
	FVector CollisionSlice(Pawn->CollisionRadius,Pawn->CollisionRadius,1.f);

	GetLevel()->SingleLineCheck(Hit, this, EyeSpot + 2 * height * Dir, EyeSpot, TRACE_World, CollisionSlice);
	FLOAT Dist = 2 * height * Hit.Time;
	INT stairRot = 0;
	if (Dist > 0.8 * height)
#else
void AController::execCanSee( FFrame& Stack, RESULT_DECL )
#endif
	{
#if U2_RETAIL
		FVector Spot = EyeSpot + 0.5 * Dist * Dir;
		FLOAT Down = 3 * height;
		GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
		if (Hit.Time < 1.f)
		{
			FLOAT firstDown = Down * Hit.Time;
			if (firstDown < 0.7f * height - 6.f) // then up or level
			{
				Spot = EyeSpot + Dist * Dir;
				GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
				stairRot = ::Max(0, Rotation.Pitch);
				if ( Down * Hit.Time < firstDown - 10 ) 
					stairRot = 3600;
			}
			else if  (firstDown > 0.7f * height + 6.f) // then down or level
			{
				GetLevel()->SingleLineCheck(Hit, this, Pawn->Location + 0.9*Dist*Dir, Pawn->Location, TRACE_World|TRACE_StopAtFirstHit);
				if (Hit.Time == 1.f)
				{
					Spot = EyeSpot + Dist * Dir;
					GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
					stairRot = ::Min(0, Rotation.Pitch);	// (retail; XMP left 0)
					if (Down * Hit.Time > firstDown + 10)
						stairRot = -4000;
				}
			}
		}
	}
	INT Diff = Abs(Rotation.Pitch - stairRot);
	if( (Diff > 0) && (Level->TimeSeconds - GroundPitchTime > 0.25) )
	{
		FLOAT RotRate = 4;
		if( Diff < 1000 )
			RotRate = 4000/Diff; 

		RotRate = ::Min(1.f, RotRate * deltaTime);
		stairRot = appRound(FLOAT(Rotation.Pitch) * (1 - RotRate) + FLOAT(stairRot) * RotRate);
	}
	else
	{
		if ( (Diff < 10) && (stairRot < 10) )	// (retail: not Abs)
			GroundPitchTime = Level->TimeSeconds;
		stairRot = Rotation.Pitch;
	}
	*(DWORD*)Result = stairRot; 
#else
	guardSlow(APawn::execCanSee);

	P_GET_ACTOR(Other);
	P_FINISH;

	*(DWORD*)Result = SeePawn((APawn *)Other, false);
#endif
	unguardSlow;
}

// Stock 0x10380a70 (compared): the retail native has no MaxRange parameter (XMP's had); its range is 4000.
void AController::execPickTarget( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPickTarget);

	P_GET_FLOAT_REF(bestAim);
	P_GET_FLOAT_REF(bestDist);
	P_GET_VECTOR(FireDir);
	P_GET_VECTOR(projStart);
#if !U2_RETAIL
	P_GET_FLOAT(MaxRange);
#endif
	P_FINISH;
	APawn *pick = NULL;
	FLOAT VerticalAim = *bestAim * 3.f - 2.f;
	FCheckResult Hit(1.f);
#if U2_RETAIL
	const FLOAT MaxRange = 16000000.f;
#else
    MaxRange *= MaxRange;
#endif

	for ( AController *next=GetLevel()->GetLevelInfo()->ControllerList; next!=NULL; next=next->nextController )
	{
		// look for best controlled pawn target which is on same team
		if ( (next != this) && next->Pawn && (next->Pawn->Health > 0) && next->Pawn->bProjTarget
			&& (!PlayerReplicationInfo || !next->PlayerReplicationInfo
				|| !Level->Game->bTeamGame
				|| (PlayerReplicationInfo->Team != next->PlayerReplicationInfo->Team)) )
		{
			FVector AimDir = next->Pawn->Location - projStart;
			FLOAT newAim = FireDir | AimDir;
			FVector FireDir2D = FireDir;
			FireDir2D.Z = 0;
			FireDir2D.Normalize();
			FLOAT newAim2D = FireDir2D | AimDir;
			if ( newAim > 0 )
			{
				FLOAT FireDist = AimDir.SizeSquared();
				// only find targets which are < MaxRange units away
				if ( ((FireDist < MaxRange) 
					|| (IsAPlayerController() && (FovAngle != ((APlayerController*)this)->DefaultFOV))) )
				{
					FireDist = appSqrt(FireDist);
					newAim = newAim/FireDist;
					if ( newAim > *bestAim )
					{
						// target is more in line than current best - see if target is visible
						GetLevel()->SingleLineCheck( Hit, this, next->Pawn->Location, Pawn->Location + FVector(0,0,Pawn->EyeHeight), TRACE_World|TRACE_StopAtFirstHit );
						if( Hit.Actor ) 
							GetLevel()->SingleLineCheck( Hit, this, next->Pawn->Location + FVector(0,0,next->Pawn->EyeHeight), Pawn->Location + FVector(0,0,Pawn->EyeHeight), TRACE_World|TRACE_StopAtFirstHit );
						if ( !Hit.Actor )
						{
							pick = next->Pawn;
							*bestAim = newAim;
							*bestDist = FireDist;
						}
					}
					else if ( !pick )
					{
						// no target yet, so be more liberal about up/down error (more vertical autoaim help)
						newAim2D = newAim2D/FireDist;
						if ( (newAim2D > *bestAim) && (newAim > VerticalAim) )
						{
							GetLevel()->SingleLineCheck( Hit, this, next->Pawn->Location, Pawn->Location + FVector(0,0,Pawn->EyeHeight), TRACE_World|TRACE_StopAtFirstHit );
							if( Hit.Actor ) 
								GetLevel()->SingleLineCheck( Hit, this, next->Pawn->Location + FVector(0,0,next->Pawn->EyeHeight), Pawn->Location + FVector(0,0,Pawn->EyeHeight), TRACE_World|TRACE_StopAtFirstHit );
							if ( !Hit.Actor )
							{
								pick = next->Pawn;
								*bestDist = FireDist;
							}
						}
					}
				}
			}
		}
	}

	*(APawn**)Result = pick; 
	unguardSlow;
}

// Stock 0x10381200 (compared: the same).
void AController::execPickAnyTarget( FFrame& Stack, RESULT_DECL )
{
	guardSlow(APawn::execPickAnyTarget);

	P_GET_FLOAT_REF(bestAim);
	P_GET_FLOAT_REF(bestDist);
	P_GET_VECTOR(FireDir);
	P_GET_VECTOR(projStart);
	P_FINISH;
	AActor *pick = NULL;

	for( INT iActor=0; iActor<GetLevel()->Actors.Num(); iActor++ )
		if( GetLevel()->Actors(iActor) )
		{
			AActor* next = GetLevel()->Actors(iActor);
			if ( next->bProjTarget && !next->IsA(APawn::StaticClass()) )
			{
				FLOAT newAim = FireDir | (next->Location - projStart);
				if ( newAim > 0 )
				{
					FLOAT FireDist = (next->Location - projStart).SizeSquared();
					// only allow targets <2000 units away
					if ( FireDist < 4000000.f )
					{
						FireDist = appSqrt(FireDist);
						newAim = newAim/FireDist;
						// check if target is more in line and visible
#if U2_RETAIL
						if ( (newAim > *bestAim) && LineOfSightTo(next, 0, 0, TRACE_World|TRACE_StopAtFirstHit) )
#else
						if ( (newAim > *bestAim) && LineOfSightTo(next) )
#endif
						{
							pick = next;
							*bestAim = newAim;
							*bestDist = FireDist;
						}
					}
				}
			}
		}

	*(AActor**)Result = pick; 
	unguardSlow;
}
#if !U2_RETAIL
void AController::execAddController( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execAddController);

	P_FINISH;

	nextController = Level->ControllerList;
	Level->ControllerList = this;
	unguardSlow;
}

/* RemoveController()
Remove a controller from the controller list.  Called when controller is destroyed
*/
void AController::execRemoveController( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execRemoveController);

	P_FINISH;

	AController *next = Level->ControllerList;
	if ( next == this )
		Level->ControllerList = next->nextController;
	else
	{
		while ( next )
		{
			if ( next->nextController == this )
			{
				next->nextController = nextController;
				break;
			}
			next = next->nextController;
		}
	}

	unguardSlow;
}

/* execWaitForLanding()
wait until physics is not PHYS_Falling
*/
void AController::execWaitForLanding( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execWaitForLanding);

	P_FINISH;

	LatentFloat = 4.f;
	if ( Pawn && (Pawn->Physics == PHYS_Falling) )
		GetStateFrame()->LatentAction = AI_PollWaitForLanding;
	unguardSlow;
}

void AController::execPollWaitForLanding( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPollWaitForLanding);
	if( Pawn && (Pawn->Physics != PHYS_Falling) )
	{
		GetStateFrame()->LatentAction = 0;
	}
	else
	{
		FLOAT DeltaSeconds = *(FLOAT*)Result;
		LatentFloat -= DeltaSeconds;
		if ( LatentFloat < 0 )
			eventLongFall();
	}
	unguardSlow;
}
IMPLEMENT_FUNCTION( AController, AI_PollWaitForLanding, execPollWaitForLanding);

void AController::execPickWallAdjust( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPickWallAdjust);

	P_GET_VECTOR(HitNormal);
	P_FINISH;
	if ( !Pawn )
		return;
	//debugf(TEXT("Start walladjust at %d"),GetLevel()->FindPathCycles);
	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	*(DWORD*)Result = Pawn->PickWallAdjust(HitNormal);
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	//debugf( TEXT("PickWallAdjust Path time %f for %s"),GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName );
	clock(GScriptCycles);
	//debugf(TEXT("End walladjust at %d"),GetLevel()->FindPathCycles);
	unguardSlow;
}

/* FindStairRotation()
returns an integer to use as a pitch to orient player view along current ground (flat, up, or down)
*/
void APlayerController::execFindStairRotation( FFrame& Stack, RESULT_DECL )
{
	guardSlow(APlayerController::execFindStairRotation);

	P_GET_FLOAT(deltaTime);
	P_FINISH;

	// only recommend pitch if controller has a pawn, and frame rate isn't ridiculously low

	if ( !Pawn || (deltaTime > 0.33) )
	{
		*(DWORD*)Result = Rotation.Pitch;
		return;
	}

	if (Rotation.Pitch > 32768)
		Rotation.Pitch = (Rotation.Pitch & 65535) - 65536;
	
	FCheckResult Hit(1.f);
	FRotator LookRot = Rotation;
	LookRot.Pitch = 0;
	FVector Dir = LookRot.Vector();
	FVector EyeSpot = Pawn->Location + FVector(0,0,Pawn->BaseEyeHeight);
	FLOAT height = Pawn->CollisionHeight + Pawn->BaseEyeHeight; 
	FVector CollisionSlice(Pawn->CollisionRadius,Pawn->CollisionRadius,1.f);

	GetLevel()->SingleLineCheck(Hit, this, EyeSpot + 2 * height * Dir, EyeSpot, TRACE_World, CollisionSlice);
	FLOAT Dist = 2 * height * Hit.Time;
	INT stairRot = 0;
	if (Dist > 0.8 * height)
	{
		FVector Spot = EyeSpot + 0.5 * Dist * Dir;
		FLOAT Down = 3 * height;
		GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
		if (Hit.Time < 1.f)
		{
			FLOAT firstDown = Down * Hit.Time;
			if (firstDown < 0.7f * height - 6.f) // then up or level
			{
				Spot = EyeSpot + Dist * Dir;
				GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
				stairRot = ::Max(0, Rotation.Pitch);
				if ( Down * Hit.Time < firstDown - 10 ) 
					stairRot = 3600;
			}
			else if  (firstDown > 0.7f * height + 6.f) // then down or level
			{
				GetLevel()->SingleLineCheck(Hit, this, Pawn->Location + 0.9*Dist*Dir, Pawn->Location, TRACE_World|TRACE_StopAtFirstHit);
				if (Hit.Time == 1.f)
				{
					Spot = EyeSpot + Dist * Dir;
					GetLevel()->SingleLineCheck(Hit, this, Spot - FVector(0,0,Down), Spot, TRACE_World, CollisionSlice);
					if (Down * Hit.Time > firstDown + 10)
						stairRot = -4000;
				}
			}
		}
	}
	INT Diff = Abs(Rotation.Pitch - stairRot);
	if( (Diff > 0) && (Level->TimeSeconds - GroundPitchTime > 0.25) )
	{
		FLOAT RotRate = 4;
		if( Diff < 1000 )
			RotRate = 4000/Diff; 

		RotRate = ::Min(1.f, RotRate * deltaTime);
		stairRot = appRound(FLOAT(Rotation.Pitch) * (1 - RotRate) + FLOAT(stairRot) * RotRate);
	}
	else
	{
		if ( (Diff < 10) && (Abs(stairRot) < 10) )
			GroundPitchTime = Level->TimeSeconds;
		stairRot = Rotation.Pitch;
	}
	*(DWORD*)Result = stairRot; 
	unguardSlow;
}

void AActor::execSuggestFallVelocity( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AActor::execSuggestFallVelocity);

	P_GET_VECTOR(Destination);
	P_GET_VECTOR(Start);
	P_GET_FLOAT(MaxZ);
	P_GET_FLOAT(MaxXYSpeed);
	P_FINISH;

	*(FVector*)Result = SuggestFallVelocity(Destination, Start, MaxXYSpeed, 0.f, MaxZ, MaxXYSpeed);
	unguardSlow;
}

void AController::execEAdjustJump( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execEAdjustJump);

	P_GET_FLOAT(BaseZ);
	P_GET_FLOAT(XYSpeed);
	P_FINISH;

	if ( Pawn )
		*(FVector*)Result = Pawn->SuggestJumpVelocity(Destination, XYSpeed,BaseZ);
	else
		*(FVector*)Result = FVector(0.f,0.f,0.f);
	unguardSlow;
}

void AController::execactorReachable( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execActorReachable);

	P_GET_ACTOR(actor);
	P_FINISH;

	if ( !actor || !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No pawn or goal for ActorReachable by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(DWORD*)Result = 0; 
		return;
	}

	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));

	// check if cached failed reach
	if ( (LastFailedReach == actor) && (FailedReachTime == Level->TimeSeconds)
		&& (FailedReachLocation == Pawn->Location) )
	{
		*(DWORD*)Result = 0;  
	}
	else
	{
		INT Reach = Pawn->actorReachable(actor);
		if ( !Reach )
		{
			LastFailedReach = actor;
			FailedReachTime = Level->TimeSeconds;
			FailedReachLocation = Pawn->Location;
		}
		*(DWORD*)Result = Reach;
	}
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	//debugf( TEXT("ActorReachable Path time %f for %s to %s physics %d goal physics %d"),GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName, actor->GetName(), Pawn->Physics, actor->Physics );
	clock(GScriptCycles);
	unguardSlow;
}

void AController::execpointReachable( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPointReachable);

	P_GET_VECTOR(point);
	P_FINISH;

	if ( !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No pawn for pointReachable by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(DWORD*)Result = 0;  
		return;
	}

	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	*(DWORD*)Result = Pawn->pointReachable(point);  
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	//debugf( TEXT("PointReachable Path time %f for %s"),GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName );
	clock(GScriptCycles);
	unguardSlow;
}

/* FindPathTo() and FindPathToward()
returns the best pathnode toward a point or actor - even if it is directly reachable
If there is no path, returns None
By default clears paths.  If script wants to preset some path weighting, etc., then
it can explicitly clear paths using execClearPaths before presetting the values and 
calling FindPathTo with clearpath = 0
*/
AActor* AController::FindPath(FVector point, AActor* goal, UBOOL bWeightDetours)
{
	guard(AController::FindPath);
	
	if ( !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No pawn for FindPath by %s in %s"),GetName(), GetStateFrame()->Describe() );
		return NULL;
	}
	//debugf(TEXT("%s FindPath"),GetName());
	//debugf(TEXT("Start find path at %d"),GetLevel()->FindPathCycles);
	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	LastRouteFind = Level->TimeSeconds;
	AActor * bestPath = NULL;
	PendingMover = NULL;
	bPreparingMove = false;
	if ( Pawn->findPathToward(goal,point,NULL,0.f, bWeightDetours) > 0.f )
		bestPath = SetPath();
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
/*
	if ( goal )
		debugf( TEXT("At %f FindPath Path time %f for %s to %s"),Level->TimeSeconds,GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName,goal->GetName() );
	else
		debugf( TEXT("At %f FindPath Path time %f for %s"),Level->TimeSeconds,GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName );
*/
	clock(GScriptCycles);
	//debugf(TEXT("Find path to time was %d"), GetLevel()->FindPathCycles);
	return bestPath;
	unguard;
}

void AController::execFindPathTo( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFindPathTo);

	P_GET_VECTOR(point);
	P_FINISH;

	*(AActor**)Result = FindPath(point, NULL, false);
	unguardSlow;
}

void AController::execFindPathToward( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFindPathToward);

	P_GET_ACTOR(goal);
	P_GET_UBOOL_OPTX(bWeightDetours, false);
	P_FINISH;

	if ( !goal )
	{
		debugf(NAME_DevPath,TEXT("Warning: No goal for FindPathToward by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(AActor**)Result = NULL; 
		return;
	}
	*(AActor**)Result = FindPath(FVector(0,0,0), goal, bWeightDetours);
	unguardSlow;
}

void AController::execFindPathToIntercept( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFindPathToIntercept);

	P_GET_ACTOR(goal);
	P_GET_ACTOR(OtherRouteGoal);
	P_GET_UBOOL_OPTX(bWeightDetours, false);
	P_FINISH;

    APawn *goalPawn = (goal && goal->IsAPawn()) ? Cast<APawn>(goal) : NULL;
	if ( !goalPawn || !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No goal for FindPathToIntercept by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(AActor**)Result = NULL; 
		return;
	}
	// debugf(TEXT("%s Find path to intercept %s going to %s"),Pawn->GetName(),goal->GetName(),OtherRouteGoal->GetName());
	if ( !Pawn->ValidAnchor() || !goalPawn->Controller || !OtherRouteGoal )
	{
		AActor *ResultPath = FindPath(FVector(0,0,0), goalPawn, bWeightDetours);
		*(AActor**)Result = ResultPath;
		return;
	}
	UBOOL bFindDirectPath = true;
	UBOOL bHumanPathed = false;
	if ( goalPawn->IsHumanControlled() )
	{
		APlayerController *GoalPC = Cast<APlayerController>(goalPawn->Controller);
		if ( GoalPC && (goalPawn->Location != GoalPC->FailedPathStart) )
		{	
			bHumanPathed = (goalPawn->Controller->FindPath(FVector(0.f,0.f,0.f), OtherRouteGoal, false)!= NULL);
			if ( !bHumanPathed )
				GoalPC->FailedPathStart = goalPawn->Location;
		}
	}

	if ( ((goalPawn->Controller->GetStateFrame()->LatentAction == AI_PollMoveToward) || (Level->TimeSeconds - goalPawn->Controller->LastRouteFind < 0.75f))
		|| bHumanPathed )
	{
		// if already on path, movetoward goalPawn
		for (INT i=0; i<16; i++ )
		{
			if ( !goalPawn->Controller->RouteCache[i] )
				break;
			else
			{	
				bFindDirectPath = false;
				if ( goalPawn->Controller->RouteCache[i] == Pawn->Anchor )
				{
//						debugf(TEXT("Already on path"));
					bFindDirectPath = true;
					break;
				}
			}
		}
	}
	AActor *ResultActor = NULL;

	if ( bFindDirectPath )
	{
		ResultActor = FindPath(FVector(0.f,0.f,0.f), goalPawn, bWeightDetours);
	}
	else
	{
		ANavigationPoint* Nav = Cast<ANavigationPoint>(goalPawn->Controller->MoveTarget);
		if ( Nav )
			Nav->bTransientEndPoint = true;
		for (INT i=0; i<16; i++ )
		{
			Nav = Cast<ANavigationPoint>(goalPawn->Controller->RouteCache[i]);
			if ( Nav )
			{
				Nav->bTransientEndPoint = true;
//					debugf(TEXT("Mark %s"),Nav->GetName());
			}
			else if ( !goalPawn->Controller->RouteCache[i] )
				break;
		}
		ResultActor = FindPath(FVector(0.f,0.f,0.f), goalPawn, bWeightDetours);
	}
	*(AActor**)Result = ResultActor;
	unguardSlow;
}

void AController::execFindPathTowardNearest( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFindPathTowardNearest);

	P_GET_OBJECT(UClass,GoalClass);
	P_GET_UBOOL_OPTX(bWeightDetours, false);
	P_FINISH;

	if ( !GoalClass || !Pawn )
	{
		debugf(NAME_DevPath,TEXT("Warning: No goal for FindPathTowardNearest by %s in %s"),GetName(), GetStateFrame()->Describe() );
		*(AActor**)Result = NULL; 
		return;
	}
	ANavigationPoint* Found = NULL;

	// mark appropriate Navigation points
	for ( ANavigationPoint* Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if ( Nav->GetClass() == GoalClass )
		{
			Nav->bTransientEndPoint = true;
			Found = Nav;
		}
	if ( Found )
		*(AActor**)Result = FindPath(FVector(0,0,0), Found, bWeightDetours);
	else
		*(AActor**)Result = NULL;
	unguardSlow;
}

/* FindRandomDest()
returns a random pathnode which is reachable from the creature's location.  Note that the path to
this destination is in the RouteCache.
*/
void AController::execFindRandomDest( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFindPathTo);

	P_FINISH;

	if ( !Pawn )
		return;

	unclock(GScriptCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	ANavigationPoint * bestPath = NULL;
	PendingMover = NULL;
	bPreparingMove = false;
	if ( Pawn->findPathToward(NULL,FVector(0,0,0),&FindRandomPath,0.f,false) > 0 )
		bestPath = Cast<ANavigationPoint>(RouteGoal);

	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles));
	//debugf( TEXT("FindRandomDest Path time %f for %s"),GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f,  *PlayerReplicationInfo->PlayerName );
	clock(GScriptCycles);

	*(ANavigationPoint**)Result = bestPath; 
	unguardSlow;
}

void AController::execLineOfSightTo( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execLineOfSightTo);

	P_GET_ACTOR(Other);
	P_FINISH;

	*(DWORD*)Result = LineOfSightTo(Other);
	unguardSlow;
}

void AAIController::execWaitToSeeEnemy( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AAIController::execWaitToSeeEnemy);

	P_GET_VECTOR(dest);
	P_GET_ACTOR_OPTX(viewfocus, NULL);
	P_GET_FLOAT_OPTX(speed, 1.f);
	P_FINISH;

	if ( !Pawn || !Enemy )
		return;
	Focus = Enemy;
	GetStateFrame()->LatentAction = AI_PollWaitToSeeEnemy;
	unguardSlow;
}

void AAIController::execPollWaitToSeeEnemy( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AAIController::execPollWaitToSeeEnemy);
	if( !Pawn || !Enemy )
	{
		GetStateFrame()->LatentAction = 0; 
		return;
	}
	if ( Level->TimeSeconds - LastSeenTime > 0.1f )
		return;
	//check if facing enemy 
	UBOOL success = (Abs(Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535)) < 2000);
	if (!success) //check if on opposite sides of zero
		success = (Abs(Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535)) > 63535);
	if ( !success )
		return;
	GetStateFrame()->LatentAction = 0; 
	unguardSlow;
}
IMPLEMENT_FUNCTION( AAIController, AI_PollWaitToSeeEnemy, execPollWaitToSeeEnemy);

/* execMoveTo()
start moving to a point -does not use routing
Destination is set to a point
*/
void AController::execMoveTo( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execMoveTo);

	P_GET_VECTOR(dest);
	P_GET_ACTOR_OPTX(viewfocus, NULL);
	P_GET_UBOOL_OPTX(bShouldWalk, false);
	P_FINISH;

	if ( !Pawn )
		return;

	if ( bShouldWalk != Pawn->bIsWalking )
		Pawn->eventSetWalking(bShouldWalk);
	FVector MoveDir = dest - Pawn->Location;
	FLOAT MoveSize = MoveDir.Size();
	MoveTarget = NULL;
	Pawn->bReducedSpeed = false;
	Pawn->DesiredSpeed = Pawn->MaxDesiredSpeed;
	Pawn->DestinationOffset = 0.f;
	Pawn->NextPathRadius = 0.f;
	Focus = viewfocus;
	Pawn->setMoveTimer(MoveSize); 
	GetStateFrame()->LatentAction = AI_PollMoveTo;
	Destination = dest;
	if ( !Focus )
		FocalPoint = Destination;
	bAdjusting = false;
	CurrentPath = NULL;
	Pawn->ClearSerpentine();
	AdjustLoc = Destination;
	bAdvancedTactics = false;
	Pawn->moveToward(Destination, NULL);
	unguardSlow;
}

void AController::execPollMoveTo( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPollMoveTo);
	if( !Pawn || ((MoveTimer < 0.f) && (Pawn->Physics != PHYS_Falling)) )
	{
		GetStateFrame()->LatentAction = 0; 
		return;
	}
	if ( bAdjusting )
		bAdjusting = !Pawn->moveToward(AdjustLoc, NULL);
	if( !bAdjusting && (!Pawn || Pawn->moveToward(Destination, NULL)) )
		GetStateFrame()->LatentAction = 0; 
	else
		CheckFears();
	unguardSlow;
}
IMPLEMENT_FUNCTION( AController, AI_PollMoveTo, execPollMoveTo);

/* CheckFears()
Adjust pawn movement to avoid active FearSpots
*/
void AController::CheckFears()
{
	guard(AController::CheckFears);

	if ( Pawn->Acceleration.IsZero() )
		return;

	FVector FearAdjust(0.f,0.f,0.f);
	for ( INT i=0; i<2; i++ )
	{
		if ( FearSpots[i] )
		{
			if ( FearSpots[i]->bDeleteMe )
				FearSpots[i] = NULL;
			else if ( (Square(Pawn->Location.Z - FearSpots[i]->Location.Z) > Square(Pawn->CollisionHeight + FearSpots[i]->CollisionHeight))
					||	(Square(Pawn->Location.X - FearSpots[i]->Location.X) + Square(Pawn->Location.Y - FearSpots[i]->Location.Y)
						> Square(Pawn->CollisionRadius + FearSpots[i]->CollisionRadius)) )
				FearSpots[i] = NULL;
			else
				FearAdjust += (Pawn->Location - FearSpots[i]->Location)/FearSpots[i]->CollisionRadius;
		}
	}

	if ( FearAdjust.IsZero() )
		return;

	FearAdjust.Normalize();
	FLOAT PawnAccelRate = Pawn->Acceleration.Size();
	FVector PawnDir = Pawn->Acceleration/PawnAccelRate;

	if ( (FearAdjust | PawnDir) > 0.7f )
		return;

	if ( (FearAdjust | PawnDir) < -0.7f )
	{
		FVector LeftDir = PawnDir ^ FVector(0.f,0.f,1.f);	
		LeftDir = LeftDir.SafeNormal();
		FearAdjust = 2.f * LeftDir;
		if ( (LeftDir | FearAdjust) < 0.f )
			FearAdjust *= -1.f;
	}

	Pawn->Acceleration = (PawnDir + FearAdjust).SafeNormal();
	Pawn->Acceleration *= PawnAccelRate;
	unguard;
}

void AController::execEndClimbLadder( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execEndClimbLadder);

	P_FINISH;

	if ( (GetStateFrame()->LatentAction == AI_PollMoveToward)
		&& Pawn && MoveTarget && MoveTarget->IsA(ALadder::StaticClass()) )
	{
		if ( Pawn->IsOverlapping(MoveTarget) )
			Pawn->SetAnchor(Cast<ANavigationPoint>(MoveTarget));
		GetStateFrame()->LatentAction = 0;
	}
	unguardSlow;
}

/* execInLatentExecution()
returns true if controller currently performing latent execution with 
passed in LatentAction value
*/
void AController::execInLatentExecution( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execInLatentExecution);
	P_GET_INT(LatentActionNumber);
	P_FINISH;

	*(DWORD*)Result = ( GetStateFrame()->LatentAction == LatentActionNumber );
	unguardSlow;
}

/* execMoveToward()
start moving toward a goal actor -does not use routing
MoveTarget is set to goal
*/
void AController::execMoveToward( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execMoveToward);

	P_GET_ACTOR(goal);
	P_GET_ACTOR_OPTX(viewfocus, goal);
	P_GET_FLOAT_OPTX(DesiredOffset,0.f);
	P_GET_UBOOL_OPTX(bStrafe, false);
	P_GET_UBOOL_OPTX(bShouldWalk, false);
	P_FINISH;

	if ( !goal || !Pawn )
	{
		//Stack.Log("MoveToward with no goal");
		return;
	}

	if ( bShouldWalk != Pawn->bIsWalking )
		Pawn->eventSetWalking(bShouldWalk);
	FVector Move = goal->Location - Pawn->Location;	
	Pawn->bReducedSpeed = false;
	Pawn->DesiredSpeed = Pawn->MaxDesiredSpeed;
	MoveTarget = goal;
	Focus = viewfocus;
	if ( goal->IsA(APawn::StaticClass()) )
		MoveTimer = 1.2f; //max before re-assess movetoward
	else
	{
		FLOAT MoveSize = Move.Size();
		Pawn->setMoveTimer(MoveSize);
	}
	Destination = MoveTarget->Location; 
	GetStateFrame()->LatentAction = AI_PollMoveToward;
	bAdjusting = false;
	AdjustLoc = Destination;
	Pawn->ClearSerpentine();
	bAdvancedTactics = bStrafe && ( (Level->NetMode != NM_Standalone) || (Level->TimeSeconds - Pawn->LastRenderTime < 5.f) || bSoaking );

	// if necessary, allow the pawn to prepare for this move
	// give pawn the opportunity if its a navigation network move,
	// based on the reachspec
	ANavigationPoint *NavGoal = Cast<ANavigationPoint>(goal);

	FLOAT NewDestinationOffset = 0.f;
	CurrentPath = NULL;
	if ( NavGoal )
	{
		if ( NavGoal->bSpecialMove )
			NavGoal->eventSuggestMovePreparation(Pawn);			
		if ( Pawn->ValidAnchor() )
		{
			// if the reachspec isn't currently supported by the pawn
			// then give the pawn an opportunity to perform some latent preparation 
			// (Controller will set its bPreparingMove=true if it needs latent preparation)
			CurrentPath = Pawn->Anchor->GetReachSpecTo(NavGoal);
			if ( CurrentPath )
			{
				if ( CurrentPath->bForced && NavGoal->bSpecialForced )
					NavGoal->eventSuggestMovePreparation(Pawn);
				else if ( !CurrentPath->supports(Pawn->CollisionRadius,Pawn->CollisionHeight,Pawn->calcMoveFlags(),Pawn->MaxFallSpeed) )
					eventPrepareForMove(NavGoal, CurrentPath);
			    CurrentPathDir = CurrentPath->End->Location - CurrentPath->Start->Location;
			    CurrentPathDir = CurrentPathDir.SafeNormal();
			}
		}

		// (A dodge may have picked a target that is no navigation point.)
		if ( NavGoal && !NavGoal->bNeverUseStrafing && !NavGoal->bForceNoStrafing )
		{
			if ( CurrentPath )
			{
				// round corners smoothly
				// start serpentine dir in current direction
				Pawn->SerpentineTime = 0.f;
				Pawn->SerpentineDir = Pawn->Velocity.SafeNormal();
				Pawn->SerpentineDist = Clamp(CurrentPath->CollisionRadius - Pawn->CollisionRadius,0.f,4.f * Pawn->CollisionRadius)
										* (0.5f + 1.f * appFrand());
			    FLOAT DP = CurrentPathDir | Pawn->SerpentineDir;
				FLOAT DistModifier = 1.f - DP*DP*DP*DP;
				if ( (DP < 0) && (DistModifier < 0.5f) )
					Pawn->SerpentineTime = 0.8f;
				else
					Pawn->SerpentineDist *= DistModifier; 
			}
			if ( NavGoal != RouteGoal )
				NewDestinationOffset = (0.7f + 0.3f * appFrand()) * ::Max(0.f, Pawn->NextPathRadius - Pawn->CollisionRadius);
		}
	}
	Pawn->DestinationOffset = (DesiredOffset == 0.f) ? NewDestinationOffset : DesiredOffset;
	Pawn->NextPathRadius = 0.f;
	if ( !bPreparingMove )
		Pawn->moveToward(Destination, MoveTarget);
	unguardSlow;
}

void AController::execPollMoveToward( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPollMoveToward);

	if( !MoveTarget || !Pawn || ((MoveTimer < 0.f) && (Pawn->Physics != PHYS_Falling)) )
	{
/*		if ( (MoveTimer < 0.f) && MoveTarget && PlayerReplicationInfo )
		{
			debugf(TEXT("%s movetimer %f moving toward %s"),*(PlayerReplicationInfo->PlayerName),MoveTimer,MoveTarget->GetName());
			if ( Pawn )
				debugf(TEXT("distance remaining %f"),(Pawn->Location - MoveTarget->Location).Size());
		}
*/
		//Stack.Log("MoveTarget cleared during movetoward");
		GetStateFrame()->LatentAction = 0;
		return;
	}
	// check that pawn is ready to go
	if ( bPreparingMove )
		return;
	// check if adjusting around an obstacle
	if ( bAdjusting )
		bAdjusting = !Pawn->moveToward(AdjustLoc, MoveTarget);
	if ( !MoveTarget || !Pawn )
	{
		GetStateFrame()->LatentAction = 0;
		return;
	}
	if ( !bAdjusting )
	{
		// set destination to current movetarget location
		Destination = MoveTarget->Location;
		if( Pawn->Physics==PHYS_Flying )
		{
			if ( MoveTarget->IsA(APawn::StaticClass()) )
			Destination.Z += 0.7 * MoveTarget->CollisionHeight;
			else if (MoveTarget->IsA(ANavigationPoint::StaticClass()) )
			{
				if ( MoveTarget->IsA(ALiftExit::StaticClass()) && CurrentPath && CurrentPath->Start->IsA(ALiftCenter::StaticClass()) )
				{
					Destination = Pawn->Location;
					Destination.Z = MoveTarget->Location.Z;
				}
				else if ( Pawn->Location.Z < Destination.Z )
					Destination.Z = Destination.Z + 500.f;
			}
		}
		else if( Pawn->Physics == PHYS_Spider )
			Destination = Destination - MoveTarget->CollisionRadius * Pawn->Floor;

		FLOAT oldDesiredSpeed = Pawn->DesiredSpeed;
		FVector CurrentDest = Destination;

		// move to movetarget
		if( Pawn->moveToward(CurrentDest, MoveTarget) )
			GetStateFrame()->LatentAction = 0;
		else if ( MoveTarget && Pawn && (Pawn->Physics == PHYS_Walking) )
		{
			FVector Diff = Pawn->Location - Destination;
			FLOAT DiffZ = Diff.Z;
			Diff.Z = 0.f;
			// reduce timer if seem to be stuck above or below
			if ( Diff.SizeSquared() < Pawn->CollisionRadius * Pawn->CollisionRadius )
			{
				MoveTimer -= Pawn->AvgPhysicsTime;
				if ( DiffZ > Pawn->CollisionRadius + 2 * UCONST_MAXSTEPHEIGHT )
				{
					// check if visible below
					FCheckResult Hit(1.f);
					GetLevel()->SingleLineCheck(Hit, Pawn, Destination, Pawn->Location, TRACE_World|TRACE_StopAtFirstHit);
					if ( (Hit.Time < 1.f) && (Hit.Actor != MoveTarget) )
						GetStateFrame()->LatentAction = 0;
				}
			}
		}
		if ( !MoveTarget || !Pawn )
		{
			GetStateFrame()->LatentAction = 0;
			return;
		}
		if ( GetStateFrame()->LatentAction != 0 )
			CheckFears();

		Destination = MoveTarget->Location;
		if( MoveTarget->IsA(APawn::StaticClass()) )
		{
			Pawn->DesiredSpeed = oldDesiredSpeed; //don't slow down when moving toward a pawn
			if ( !Pawn->bCanSwim && MoveTarget->PhysicsVolume->bWaterVolume )
				MoveTimer = -1.f; //give up
		}
	}
	unguardSlow;
}
IMPLEMENT_FUNCTION( AController, AI_PollMoveToward, execPollMoveToward);

/* execTurnToward()
turn toward Focus
*/
void AController::execFinishRotation( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execFinishRotation);

	P_FINISH;

	GetStateFrame()->LatentAction = AI_PollFinishRotation;
	unguardSlow;
}

void AController::execPollFinishRotation( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AController::execPollFinishRotation);

	if( !Pawn )
	{
		GetStateFrame()->LatentAction = 0;
		return;
	}

	//only base success on Yaw 
	int success = (Abs(Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535)) < 2000);
	if (!success) //check if on opposite sides of zero
		success = (Abs(Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535)) > 63535);	
	if( success )
		GetStateFrame()->LatentAction = 0;  

	unguardSlow;
}
IMPLEMENT_FUNCTION( AController, AI_PollFinishRotation, execPollFinishRotation);

/* 
SeePawn()

returns true if Other was seen by this controller's pawn.  Chance of seeing other pawn decreases with increasing 
distance or angle in peripheral vision
*/
DWORD AController::SeePawn(APawn *Other, UBOOL bMaySkipChecks)
{
	guard(AController::SeePawn);
	if ( !Other || !Pawn )
		return 0;

	if (Other != Enemy)
		bLOSflag = !bLOSflag;
	else
		return LineOfSightTo(Other);

	FLOAT maxdist = Pawn->SightRadius * Min(1.f, (FLOAT)(Other->Visibility * 0.0078125f)); // * 1/128

	// fixed max sight distance
	if ( (Other->Location - Pawn->Location).SizeSquared() > maxdist * maxdist )
		return 0;

	FLOAT dist = (Other->Location - Pawn->Location).Size();

	// may skip if more than 1/5 of maxdist away (longer time to acquire)
	if ( bMaySkipChecks && (appFrand() * dist > 0.1f * maxdist) )
			return 0;

	// check field of view 
	FVector SightDir = (Other->Location - Pawn->Location).SafeNormal();
	FVector LookDir = Rotation.Vector();
	Stimulus = (SightDir | LookDir); 
	if ( Stimulus < Pawn->PeripheralVision )
		return 0;

	// need to make this only have effect at edge of vision
	//if ( bMaySkipChecks && (appFrand() * (1.f - Pawn->PeripheralVision) < 1.f - Stimulus) )
	//	return 0;
	if ( bMaySkipChecks && (appFrand() * dist > 0.1f * maxdist) )
	{
		// lower FOV vertically
		SightDir.Z *= 2.f;
		SightDir.Normalize();
		if ( (SightDir | LookDir) < Pawn->PeripheralVision )
			return 0;

		// notice other pawns at very different heights more slowly
		FLOAT heightMod = Abs(Other->Location.Z - Pawn->Location.Z);
		if ( appFrand() * dist < heightMod )
			return 0;
	}

	Stimulus = 1;
	return LineOfSightTo(Other, bMaySkipChecks);

	unguard;
}

AActor* AController::GetViewTarget()
{
	guard(AController::GetViewTarget);

	if ( Pawn )
		return Pawn;
	return this;
	unguard;
}

AActor* APlayerController::GetViewTarget()
{
	guard(APlayerController::GetViewTarget);

	if ( RealViewTarget )
	{
		AActor *OldViewTarget = ViewTarget;
		if ( RealViewTarget->Pawn )
		{
			if ( RealViewTarget->Pawn->bDeleteMe )
				ViewTarget = RealViewTarget;
			else
				ViewTarget = RealViewTarget->Pawn;
		}
		else if ( RealViewTarget->IsAPlayerController() && (Cast<APlayerController>(RealViewTarget))->ViewTarget )
			ViewTarget = (Cast<APlayerController>(RealViewTarget))->ViewTarget;
		else if ( !ViewTarget )
			ViewTarget = RealViewTarget;
		if ( (OldViewTarget != ViewTarget) 
			&& !LocalPlayerController() )
		{
			eventClientSetViewTarget(ViewTarget);
		}
	}
	else if ( !ViewTarget )
	{
		if ( Pawn && !Pawn->bDeleteMe && !Pawn->bPendingDelete )
			ViewTarget = Pawn;
		else
			ViewTarget = this;
	}
	return ViewTarget;
	unguard;
}

/* 
LineOfSightTo()
returns true if controller's pawn can see Other actor.
Checks line to center of other actor, and possibly to head or box edges depending on distance
*/
DWORD AController::LineOfSightTo(AActor *Other, INT bUseLOSFlag)
{
	guard(AController::LineOfSightTo);
	if ( !Other )
		return 0;

	AActor* ViewTarg = GetViewTarget();

	FVector ViewPoint = ViewTarg->Location;
	if ( ViewTarg == Pawn )
		ViewPoint.Z += Pawn->BaseEyeHeight; //look from eyes

	FCheckResult Hit(1.f);
	if (Other == Enemy)
	{
		GetLevel()->SingleLineCheck( Hit, this, Other->Location, ViewPoint, TRACE_World|TRACE_StopAtFirstHit );
		if ( Hit.Actor && (Hit.Actor != Other) )
			GetLevel()->SingleLineCheck( Hit, this, Enemy->Location + FVector(0,0,Enemy->BaseEyeHeight), ViewPoint, TRACE_World|TRACE_StopAtFirstHit );

		if ( !Hit.Actor || (Hit.Actor == Other) )
		{
			// update enemy info 
			// NOTE that controllers update this info even if the enemy is behind them
			LastSeenTime = Level->TimeSeconds;
			LastSeeingPos = GetViewTarget()->Location;
			LastSeenPos = Enemy->Location;
			bEnemyInfoValid = true;
			return 1; 
		}
		// only check sides if width of other is significant compared to distance
		if ( Other->CollisionRadius * Other->CollisionRadius/(Other->Location - ViewTarg->Location).SizeSquared() < 0.0001f )
			return 0;
	}
	else
	{
		GetLevel()->SingleLineCheck( Hit, this, Other->Location, ViewPoint, TRACE_World|TRACE_StopAtFirstHit );
		if ( !Hit.Actor || (Hit.Actor == Other) )
			return 1;

		FLOAT distSq = (Other->Location - ViewTarg->Location).SizeSquared();
		if ( distSq > 64000000.f )
			return 0;
		if ( (!bIsPlayer || !Other->IsAPawn()) && (distSq > 4000000.f) ) 
			return 0;
		
		//try viewpoint to head
		if ( !bUseLOSFlag || !bLOSflag ) 
		{
			GetLevel()->SingleLineCheck( Hit, this, Other->Location + FVector(0,0,Other->CollisionHeight * 0.8), ViewPoint, TRACE_World|TRACE_StopAtFirstHit );
			if ( !Hit.Actor || (Hit.Actor == Other) )
				return 1;
		}

		// bLOSFlag used by SeePawn to reduce visibility checks
		if ( bUseLOSFlag && !bLOSflag )
			return 0;
		// only check sides if width of other is significant compared to distance
		if ( Other->CollisionRadius * Other->CollisionRadius/distSq < 0.00015f )
			return 0;
	}

	//try checking sides - look at dist to four side points, and cull furthest and closest
	FVector Points[4];
	Points[0] = Other->Location - FVector(Other->CollisionRadius, -1 * Other->CollisionRadius, 0);
	Points[1] = Other->Location + FVector(Other->CollisionRadius, Other->CollisionRadius, 0);
	Points[2] = Other->Location - FVector(Other->CollisionRadius, Other->CollisionRadius, 0);
	Points[3] = Other->Location + FVector(Other->CollisionRadius, -1 * Other->CollisionRadius, 0);
	int imin = 0;
	int imax = 0;
	FLOAT currentmin = Points[0].SizeSquared(); 
	FLOAT currentmax = currentmin; 
	for ( INT i=1; i<4; i++ )
	{
		FLOAT nextsize = Points[i].SizeSquared(); 
		if (nextsize > currentmax)
		{
			currentmax = nextsize;
			imax = i;
		}
		else if (nextsize < currentmin)
		{
			currentmin = nextsize;
			imin = i;
		}
	}

	for ( INT i=0; i<3; i++ )
		if	( (i != imin) && (i != imax) )
		{
			GetLevel()->SingleLineCheck( Hit, this, Points[i], ViewPoint, TRACE_World|TRACE_StopAtFirstHit );
			if ( !Hit.Actor || (Hit.Actor == Other) )
				return 1;
		}
	return 0;
	unguard;
}

/* CanHear()

Returns 1 if controller can hear this noise
Several types of hearing are supported

Noises must be perceptible (based on distance, loudness, and the alerntess of the controller

  Options for hearing are: (assuming the noise is perceptible

  bSameZoneHearing = Hear any perceptible noise made in the same zone 
  bAdjacentZoneHearing = Hear any perceptible noise made in the same or an adjacent zone
  bLOSHearing = Hear any perceptible noise which is not blocked by geometry
  bAroundCornerHearing = Hear any noise around one corner (bLOSHearing must also be true)

*/
INT AController::CanHear(FVector NoiseLoc, FLOAT Loudness, AActor *Other)
{
	guard(AController::CanHear);

	if ( bUsePlayerHearing || !Other->Instigator || !Other->Instigator->Controller || !Pawn )
		return 0; //ignore sounds from uncontrolled (dead) pawns, or if don't have a pawn to control

	FLOAT DistSq = (Pawn->Location - NoiseLoc).SizeSquared();
	FLOAT Perceived = Loudness * Pawn->HearingThreshold * Pawn->HearingThreshold;

	// take pawn alertness into account (it ranges from -1 to 1 normally)
	Perceived *= ::Max(0.f,(Pawn->Alertness + 1.f));

	// check if sound is too quiet to hear
	if ( Perceived < DistSq )
		return 0;

	// check if in same zone 
	if ( (Pawn->bSameZoneHearing || Pawn->bAdjacentZoneHearing) && (Pawn->Region.Zone == Other->Region.Zone) )
		return 1;

	// check if in adjacent zone 
	if ( Pawn->bAdjacentZoneHearing 
		&& (GetLevel()->Model->Zones[Pawn->Region.ZoneNumber].Connectivity & (1<<Other->Region.ZoneNumber)) )
		return 1;

	if ( !Pawn->bLOSHearing )
		return 0;

	// check if Line of Sight
	// NOTE - still using FastTrace, so terrain and static meshes won't block
	FVector ViewLoc = Pawn->Location + FVector(0,0,Pawn->BaseEyeHeight);
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, this, NoiseLoc, ViewLoc, TRACE_Level);
	if ( Hit.Time == 1.f )
		return 1;

	if ( Pawn->bMuffledHearing )
	{
		// sound distance increased to double plus 4x the distance through BSP walls
		if ( Perceived > 4 * DistSq )
		{
			// check dist inside of walls
			FVector FirstHit = Hit.Location;
			GetLevel()->SingleLineCheck(Hit, this, ViewLoc, NoiseLoc, TRACE_Level);
			FLOAT WallDistSq = (FirstHit - Hit.Location).SizeSquared();

			if ( Perceived > 4 * DistSq + WallDistSq * WallDistSq )
				return 1;
		}
	}

	if ( !Pawn->bAroundCornerHearing )
		return 0;

	// check if around corner 
	// using navigation network
	Perceived *= 0.125f; // distance to corner must be < 0.7 * max distance
	FSortedPathList SoundPoints;

	// find potential waypoints for sound propagation
	for ( ANavigationPoint *Nav=Level->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if ( Nav->bPropagatesSound )
		{
			FLOAT D1 = (Nav->Location - Pawn->Location).SizeSquared();
			FLOAT D2 = (Nav->Location - Other->Location).SizeSquared();
			if ( (D1 < Perceived) && (D2 < Perceived) )
				SoundPoints.addPath(Nav, D1+D2);
		}

	if ( SoundPoints.numPoints == 0 )
		return 0;

	for ( INT i=0; i<SoundPoints.numPoints; i++ )
		if ( GetLevel()->Model->FastLineCheck(SoundPoints.Path[i]->Location, NoiseLoc) 
			&& GetLevel()->Model->FastLineCheck(SoundPoints.Path[i]->Location, ViewLoc) )
			return 1;
	return 0;
	unguard;
}

/* Send a HearNoise() message to all Controllers which could possibly hear this noise
*/
void AActor::CheckNoiseHearing(FLOAT Loudness)
{
	guard(AActor::CheckNoiseHearing);

	if ( !Instigator || !Instigator->Controller )
		return;

	FLOAT CurrentTime = GetLevel()->TimeSeconds;

	// allow only one noise per 0.2 seconds from a given instigator & area (within 50 units) unless much louder 
	// check the two sound slots
	if ( (Instigator->noise1time > CurrentTime - 0.2f)
		 && ((Instigator->noise1spot - Location).SizeSquared() < 2500.f) 
		 && (Instigator->noise1loudness >= 0.9f * Loudness) )
	{
		return;
	}

	if ( (Instigator->noise2time > CurrentTime - 0.2f)
		 && ((Instigator->noise2spot - Location).SizeSquared() < 2500.f) 
		 && (Instigator->noise2loudness >= 0.9f * Loudness) )
	{
		return;
	}

	// put this noise in a slot
	if ( Instigator->noise1time < CurrentTime - 0.18f )
	{
		Instigator->noise1time = CurrentTime;
		Instigator->noise1spot = Location;
		Instigator->noise1loudness = Loudness;
	}
	else if ( Instigator->noise2time < CurrentTime - 0.18f )
	{
		Instigator->noise2time = CurrentTime;
		Instigator->noise2spot = Location;
		Instigator->noise2loudness = Loudness;
	}
	else if ( ((Instigator->noise1spot - Location).SizeSquared() < 2500) 
			  && (Instigator->noise1loudness <= Loudness) ) 
	{
		Instigator->noise1time = CurrentTime;
		Instigator->noise1spot = Location;
		Instigator->noise1loudness = Loudness;
	}
	else if ( Instigator->noise2loudness <= Loudness ) 
	{
		Instigator->noise1time = CurrentTime;
		Instigator->noise1spot = Location;
		Instigator->noise1loudness = Loudness;
	}

	// if the noise is not made by a player or an AI with a player as an enemy, then only send it to
	// other AIs with the same tag
	if ( !Instigator->IsPlayer() 
		&& (!Instigator->Controller->Enemy || !Instigator->Controller->Enemy->IsPlayer()) )
	{
		for ( AController *next=Level->ControllerList; next!=NULL; next=next->nextController )
			if ( (next->Pawn != Instigator) && next->IsProbing(NAME_HearNoise)
				&& (next->Tag == Tag) 
				&& next->CanHear(Location, Loudness, this) )
				next->eventHearNoise(Loudness, this);
		return;
	}

	// all pawns can hear this noise
	for ( AController *P=Level->ControllerList; P!=NULL; P=P->nextController )
		if ( (P->Pawn != Instigator) && P->IsProbing(NAME_HearNoise)
			 && P->CanHear(Location, Loudness, this) )
			 P->eventHearNoise(Loudness, this);

	unguard;
}

void AController::CheckEnemyVisible()
{
	guard(AController::CheckEnemyVisible);

	clock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles));
	if ( !LineOfSightTo(Enemy) )
		eventEnemyNotVisible();
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles));

	unguard;
}

UBOOL AController::ValidPawn( APawn* P )
{
	return( P && !P->bDeleteMe && P->Health > 0 && !P->bHidden && P->Controller );
}

// Return true if I should be ignored by others (optimization to prevent iterating all NPCs).
UBOOL AController::IgnoredByOthers() const
{
	guard(AController::IgnoredByOthers);

	IBODEBUG( debugf( TEXT("    IBO: checking whether %s ignored by others"), GetNameSafe( Pawn ) ) );

	if( bStasis || !Pawn )
	{
		IBODEBUG( debugf( TEXT("    IBO (true): bStasis or !Pawn") ) );
		return true;
	}

	if( Pawn->Visibility == 0 )
	{
		IBODEBUG( debugf( TEXT("    IBO (true): Visibility == 0") ) );
		return true;
	}

	// optimization for invisibility cheat
	if( Pawn->bHidden )
	{
		IBODEBUG( debugf( TEXT("    IBO (true): bHidden") ) );
		return true;
	}

	// ignore if ambient
	if( Pawn->bAmbientCreature )
	{
		IBODEBUG( debugf( TEXT("    IBO (true): ambient") ) );
		return true;
	}

/* nope: otherwise how will NPC aquire an enemy...
	// ignore if normally ambient and no enemy
	if( ((APawn*)Pawn->GetClass()->GetDefaultObject())->bAmbientCreature && !Enemy )
		return true;
*/

	// others might react to me
	IBODEBUG( debugf( TEXT("    IBO (false)") ) );
	return false;
	unguard;
}

// Return 1 if Pawns are on the same team (or are on teams that should be 
// to each other), -1 if they are on a different team, 0 if both NPCs are 
// ambients and are not subclasses of each other. OtherTeam can be passed
// in when comparing Pawn's team to a team number that doesn't originate 
// from another Pawn.

INT AController::CompareTeams( AController* Other, INT OtherTeam/*=-1*/ )
{
	guard(APawn::CompareTeams)

	if( !Other )
		return -1;
		
	INT Team1, Team2;

	if( PlayerReplicationInfo && PlayerReplicationInfo->Team )
		Team1 = PlayerReplicationInfo->Team->TeamIndex;
	else if( Pawn )
		Team1 = Pawn->TeamIndex;
	else
		Team1 = 255;
		
	//debugf( L"Comparing %s with %s", GetName(), GetNameSafe( Other ) );

	if( OtherTeam >= 0 )
		Team2 = OtherTeam;
	else if( !Other )
		Team2 = Team1; // pathological case (no Other): assume same team
	else if( Other->PlayerReplicationInfo && Other->PlayerReplicationInfo->Team )
		Team2 = Other->PlayerReplicationInfo->Team->TeamIndex;
	else if( Other->Pawn )
		Team2 = Other->Pawn->TeamIndex;
	else
		Team2 = 255;

	//debugf( L"Team1: %d Team2: %d", Team1, Team2 );

	if( Team1 == Team2 )
		return 1;
	else
		return -1;

	unguard;
}

// Return NPC's attitude to Other (enemy/friend/neutral). See comments in Controller.uc.
EAttitude AController::GetAttitudeTo( APawn* Other )
{
	guard(AController::GetAttitudeTo);

	GATDEBUG( debugf( TEXT("    GAT: checking attitude for %s to %s"), GetNameSafe( Pawn ), GetNameSafe( Other ) ) );

	// pathological cases (can't/shouldn't compare)
	if( !Pawn || !Other || bStasis || Other->bStasis || Other->Health <= 0 || !Other->Controller )
	{
		GATDEBUG( debugf( TEXT("    GAT: pathological case: ATTITUDE_None") ) );
    	return ATTITUDE_None;
	}

	// other is me (note: this can happen from falling or other self damage
	if( Other == Pawn )
	{
		GATDEBUG( debugf( TEXT("    GAT: other is me: ATTITUDE_None") ) );
		return ATTITUDE_None;
	}

	// neutral to other if ambient
	if( Other->bAmbientCreature )
	{
		GATDEBUG( debugf( TEXT("    GAT: other is ambient: ATTITUDE_Neutral") ) );
	 	return ATTITUDE_Neutral;
	}

	// comparing 2 players (multiplayer)?
	if( bIsPlayer && Other->Controller && Other->Controller->bIsPlayer )
	{
		// comparing 2 players -- could possibly be friends iff teamgame
		if( Level->Game->bTeamGame && CompareTeams( Other->Controller ) == 1 )
		{
			GATDEBUG( debugf( TEXT("    GAT: 2 players on same team: ATTITUDE_Friend") ) );
			return ATTITUDE_Friend; // on same team in a team game
		}

		GATDEBUG( debugf( TEXT("    GAT: 2 players on different team: ATTITUDE_Enemy") ) );
		return ATTITUDE_Enemy;
	}

	INT TeamRes = CompareTeams( Other->Controller );
	if( Pawn->bAmbientCreature )
	{
		if( TeamRes == 1 )
		{
			GATDEBUG( debugf( TEXT("    GAT: I'm an ambient and Other is my friend: ATTITUDE_Friend") ) );
			return ATTITUDE_Friend;
		}

		GATDEBUG( debugf( TEXT("    GAT: I'm an ambient and other isn't my friend: ATTITUDE_Neutral") ) );
		return ATTITUDE_Neutral;
	}

	if( TeamRes == 1 )
	{
		GATDEBUG( debugf( TEXT("    GAT: other is on same team: ATTITUDE_Friend") ) );
		return ATTITUDE_Friend;
	}
	else if( TeamRes == 0 )
	{
		GATDEBUG( debugf( TEXT("    GAT: other is ambient of different class: ATTITUDE_Neutral") ) );
		return ATTITUDE_Neutral;
	}

	// on different teams

//NEW
	if( ((APawn*)Other->GetClass()->GetDefaultObject())->bAmbientCreature && Other->Controller && Other->Controller->Enemy && !CompareTeams( Other->Controller->Enemy->Controller ) )
	{
		GATDEBUG( debugf( TEXT("    GAT: other is aggressive ambient which isn't aggresive towards me or my team: ATTITUDE_Neutral") ) );
/*OLD
	if( ((APawn*)Other->GetClass()->GetDefaultObject())->bAmbientCreature && Other->Controller && Other->Controller->Enemy != Pawn )
	{
		GATDEBUG( debugf( L"    GAT: other is aggressive ambient which isn't aggresive towards me: ATTITUDE_Neutral" ) );
*/
		GATDEBUG( debugf( TEXT("    GAT: other is aggressive ambient which isn't aggresive towards me or my team: ATTITUDE_Neutral") ) );
		return ATTITUDE_Neutral; // other is an aggressive ambient that isn't attacking me
	}

	GATDEBUG( debugf( TEXT("    GAT: other is an enemy: ATTITUDE_Enemy") ) );
	return ATTITUDE_Enemy;

	unguard;
}

void AController::ShowSelf()
{
	guard(AController::ShowSelf);

	clock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles));

/*
	for ( AController *C=Level->ControllerList; C!=NULL; C=C->nextController )
		if( C!=this  && (bIsPlayer || C->bIsPlayer || bShowSelf) && C->SightCounter<0.f ) //!!mdf: see U2 optimizations (e.g. check team here)
		{
			//check visibility
			if ( (bIsPlayer ? C->IsProbing(NAME_SeePlayer) : C->IsProbing(NAME_SeeMonster))
				&& C->SeePawn(Pawn) )
			{
				if ( bIsPlayer )
					C->eventSeePlayer(Pawn);
				else
					C->eventSeeMonster(Pawn);
			}
		}

*/

//debugf( L"ShowSelf (%s)", GetNameSafe( Pawn ) );

	SSDEBUG( debugf( TEXT("ShowSelf called for %s"), Pawn->GetName() ) );

	SSDEBUG( debugf( TEXT("  ShowSelf looking at all controllers") ) );

	if( !IgnoredByOthers() )
	{
	for( AController* C=Level->ControllerList; C!=NULL; C=C->nextController )
	{
		if( C != this && !C->bStasis && C->Pawn && C->SightCounter < 0.0f )
		{
			SSDEBUG( debugf( TEXT("  ShowSelf checking whether %s (%s) should show self to %s (%s)"), Pawn->GetName(), GetName(), C->Pawn ? C->Pawn->GetName() : TEXT("NA"), C->GetName() ) );

			// make sure that we only call C->SeeActor if necessary
			if( C->IsProbing(NAME_SeeEnemy) )
			{
				EAttitude OtherAttitudeToMe = C->GetAttitudeTo( Pawn );

				if( OtherAttitudeToMe == ATTITUDE_Enemy )
				{
					SSDEBUG( debugf( TEXT("   ShowSelf calling SeeActor (expensive)") ) );
					if( C->SeePawn( Pawn ) )
					{
						SSDEBUG( debugf( TEXT("    Sending SeeEnemy %s to %s"), Pawn->GetName(), GetNameSafe( C->Pawn ) ) );
						C->eventSeeEnemy( Pawn );
					}
				}
			}
		}
		
		// NOTE(mdf) I think that maybe Pawn can get cleared due to above events
		if( !Pawn )
			break;
	}
	}
	
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles));
	unguard;
}

void AController::CheckForEnemyRangeTransition()
{
	guard(AController::CheckForEnemyRangeTransition);

	if( !Pawn || !Enemy )
		return;

	clock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles)); // just lump this in with "see" time for now

	FLOAT EnemyDistance = (Enemy->Location - Pawn->Location).Size();

	INT ThisRange = Ranges.Num(); // assume outside of any specified ranges
	for( INT ii=0; ii<Ranges.Num(); ii++ )
	{
		if( EnemyDistance < Ranges(ii) )
		{
			ThisRange = ii;
			break;
		}
	}

	if( LastRange != ThisRange || LastRangeEnemy != Enemy )
	{
		LastRange = ThisRange;
		LastRangeEnemy = Enemy;
		if( ThisRange <= Ranges.Num() )
			eventEnemyRangeTransition( EnemyDistance );
	}

	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles));
	unguard;
}

/* 
SetPath()
Based on the results of the navigation network (which are stored in RouteCache[],
return the desired path.  Check if there are any intermediate goals (such as hitting a 
switch) which must be completed before continuing toward the main goal
*/
AActor* AController::SetPath(INT bInitialPath)
{
	guard(AController::SetPath);

	static AActor* ChosenPaths[4];

	AActor * bestPath = RouteCache[0];

	if ( !Pawn->ValidAnchor() )
		return bestPath;	// make sure on network before trying to find complex routes

	if ( bInitialPath )
	{
		for ( INT i=0; i<4; i++ )
			ChosenPaths[i] = NULL;
		// if this is setting the path toward the main (final) goal
		// make sure still same goal as before
		if ( RouteGoal == GoalList[0] )
		{
			// check for existing intermediate goals
			if ( GoalList[1] )
			{
				INT i = 1;
				while ( GoalList[i] )
					i++;
				AActor* RealGoal = GoalList[i-1];
				if ( Pawn->actorReachable(RealGoal) )
				{
					// I can reach the intermediate goal, so 
					GoalList[i-1] = NULL;
					PendingMover = NULL;
					bPreparingMove = false;
					return RealGoal;
				}
				// find path to new goal
				AMover * OldPend = PendingMover;
				UBOOL bOldPrep = bPreparingMove;
				PendingMover = NULL;
				bPreparingMove = false;
				if ( Pawn->findPathToward(RealGoal,RealGoal->Location,NULL, 0.f,false) > 0.f )
				{
					bestPath = SetPath(0);
				}
				else
				{
					PendingMover = OldPend;
					bPreparingMove = bOldPrep;
				}
			}
		}
		else
		{
			GoalList[0] = RouteGoal;
			for ( INT i=1; i<4; i++ )
				GoalList[i] = NULL;
		}
	}
	else
	{
		// add new goal to goal list
		for ( INT i=0; i<4; i++ )
		{
			if ( GoalList[i] == RouteGoal )
				break;
			if ( !GoalList[i] )
			{
				GoalList[i] = RouteGoal;
				break;
			}
		}
	}
	for ( INT i=0; i<4; i++ )
	{
		if ( ChosenPaths[i] == NULL )
		{
			ChosenPaths[i] = bestPath;
			break;
		}
		else if ( ChosenPaths[i] == bestPath )
			return bestPath;
	}
	if ( bestPath && bestPath->IsProbing(NAME_SpecialHandling) )
		bestPath = HandleSpecial(bestPath);
	return bestPath;
	unguard;
}


AActor* AController::HandleSpecial(AActor *bestPath)
{
	guard(AController::HandleSpecial);

	if ( !bCanDoSpecial || GoalList[3] )
		return bestPath;	//limit AI intermediate goal depth to 4

	AActor * newGoal = bestPath->eventSpecialHandling(Pawn);

	if ( newGoal && (newGoal != bestPath) )
	{
		AMover * OldPend = PendingMover;
		UBOOL bOldPrep = bPreparingMove;
		PendingMover = NULL;
		bPreparingMove = false;
		// if can reach intermediate goal directly, return it
		if ( Pawn->actorReachable(newGoal) )
			return newGoal;

		// find path to new goal
		if ( Pawn->findPathToward(newGoal,newGoal->Location,NULL, 0.f,false) > 0.f )
		{
			bestPath = SetPath(0);
		}
		else
		{
			PendingMover = OldPend;
			bPreparingMove = bOldPrep;
		}
	}
	return bestPath;

	unguard;
}

/* AcceptNearbyPath() returns true if the controller will accept a path which gets close to
and withing sight of the destination if no reachable path can be found.
*/
INT AController::AcceptNearbyPath(AActor *goal)
{
	return 0;
}

INT AAIController::AcceptNearbyPath(AActor *goal)
{
	return (goal && (goal->IsA(APawn::StaticClass()) || (goal->Physics == PHYS_Falling)) );
}

/* AdjustFromWall()
Gives controller a chance to adjust around an obstacle and keep moving
*/

void AController::AdjustFromWall(FVector HitNormal, AActor* HitActor)
{
}

void AAIController::AdjustFromWall(FVector HitNormal, AActor* HitActor)
{
	guard(AAIController::AdjustFromWall);

	if ( bAdjustFromWalls 
		&& ((GetStateFrame()->LatentAction == AI_PollMoveTo)
			|| (GetStateFrame()->LatentAction == AI_PollMoveToward)) )
	{
		if ( Pawn && MoveTarget && HitActor->IsAMover() )
		{
            AMover *HitMover = Cast<AMover>(HitActor);
			if ( HitMover && MoveTarget->HasAssociatedLevelGeometry(HitMover) )
			{
				ANavigationPoint *Nav = Cast<ANavigationPoint>(MoveTarget);
				if ( !Nav || !Nav->bSpecialMove || !Nav->eventSuggestMovePreparation(Pawn) )
					eventNotifyHitMover(HitNormal,HitMover);
				return;
			}
		}
		if ( bAdjusting )
		{
			MoveTimer = -1.f;
		}
		else
		{
			Pawn->SerpentineDir *= -1.f;
			if ( !Pawn->PickWallAdjust(HitNormal) )
				MoveTimer = -1.f;
		}
	}
	unguard;
}

void AController::SetAdjustLocation(FVector NewLoc)
{
}

void AAIController::SetAdjustLocation(FVector NewLoc)
{
	guard(AAIController::SetAdjustLocation);

	bAdjusting = true;
	AdjustLoc = NewLoc;

	unguard;
}

void APlayerController::PostScriptDestroyed()
{
	guard(APlayerController::Destroy);

	// cheatmanager, adminmanager, and playerinput cleaned up in C++ PostScriptDestroyed()
	if ( PlayerInput )
		delete PlayerInput;
	PlayerInput = NULL;
	if ( CheatManager )
		delete CheatManager;
	CheatManager = NULL;
	Super::PostScriptDestroyed();
	unguard;
}
#endif


/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
