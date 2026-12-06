/*=============================================================================
	UnLevTic.cpp: Level timer tick function
	Copyright 1997-2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"
#include "UnPath.h"
#if U2_RETAIL
#include "FLineManager.h"
#endif
/*-----------------------------------------------------------------------------
	Helper classes.
-----------------------------------------------------------------------------*/

//
// Priority sortable list.
//
struct FActorPriority
{
	INT			    Priority;	// Update priority, higher = more important.
	AActor*			Actor;		// Actor.
	UActorChannel*	Channel;	// Actor channel.
	FActorPriority()
	{}
	// Stock 0x103b4090.
#if U2_RETAIL
	FActorPriority( FVector& ViewPos, FVector& ViewDir, UNetConnection* InConnection, AActor* InActor )
#else
	FActorPriority( FVector& ViewPos, FVector& ViewDir, UNetConnection* InConnection, UActorChannel* InChannel, AActor* InActor )
#endif
	{
		guard(FActorPriority::FActorPriority);

		Actor       = InActor;
#if U2_RETAIL
		Channel     = InConnection->ActorChannels.FindRef(Actor);
#else
		Channel     = InChannel;
#endif
		FLOAT Time  = Channel ? (InConnection->Driver->Time - Channel->LastUpdateTime) : InConnection->Driver->SpawnPrioritySeconds;
#if U2_RETAIL
		FLOAT Dot   = 0.f;
		if( !Actor->bAlwaysRelevant )
		{
			if( InConnection->Actor->Pawn && Actor->IsOwnedBy(InConnection->Actor->Pawn) )
				Dot = 1.f;
			else if( Actor->RemoteRole>ROLE_DumbProxy || Actor->Physics==PHYS_None )
#else
		if ( !Actor->bHidden )
#endif
			{
				FVector Dir = Actor->Location - ViewPos;
#if U2_RETAIL
				if( (Dir | ViewDir) >= 0.f )
					Dot = Dir.SafeNormal() | ViewDir;
				else
					Dot = -1.f;
#else
			if ( (ViewDir | Dir) < 0.f )
				Time *= 0.5f;
#endif
			}
#if U2_RETAIL
		}
		Priority = appRound( (Dot + 3.f) * Actor->GetNetPriority( (Channel && Channel->Recent.Num()) ? (AActor*)&Channel->Recent(0) : NULL, Time, InConnection->BestLag ) * 65536.f );
		if( InActor->bNetOptional )
			Priority -= 3000000;
#else
		Priority = appRound(65536.0f * Actor->NetPriority * Time);
#endif
		unguard;
	}
	friend INT Compare( const FActorPriority* A, const FActorPriority* B )
	{
		return B->Priority - A->Priority;
	}
};

/*-----------------------------------------------------------------------------
	Tick a single actor.
-----------------------------------------------------------------------------*/

UBOOL AActor::CheckOwnerUpdated()
{
	guardSlow(AActor::CheckOwnerUpdated);
	if( Owner && (INT)Owner->bTicked!=GetLevel()->Ticked )
	{
		GetLevel()->NewlySpawned = new(GEngineMem)FActorLink(this,GetLevel()->NewlySpawned);
		return 0;
	}
	return 1;
	unguardSlow;
}

UBOOL APawn::CheckOwnerUpdated()
{
	guardSlow(APawn::CheckOwnerUpdated);
	if( Owner && (INT)Owner->bTicked!=GetLevel()->Ticked )
	{
		GetLevel()->NewlySpawned = new(GEngineMem)FActorLink(this,GetLevel()->NewlySpawned);
		return 0;
	}
	// Handle controller-first updating.
	if( Controller && (INT)Controller->bTicked!=GetLevel()->Ticked )
	{
		GetLevel()->NewlySpawned = new(GEngineMem)FActorLink(this,GetLevel()->NewlySpawned);
		return 0;
	}
	return 1;
	unguardSlow;
}

void ALineOfSightTrigger::TickAuthoritative( FLOAT DeltaSeconds )
{
	guardSlow(ALineOfSightTrigger::TickAuthoritative);

	AActor::TickAuthoritative(DeltaSeconds);

	if ( bEnabled && !bTriggered && SeenActor
		&& (SeenActor->LastRenderTime >= OldTickTime) )
	{
		// find player pawn, and check if close enough
		for ( AController *C=Level->ControllerList; C; C=C->nextController )
		{
#if !U2_RETAIL
			if ( C->LocalPlayerController() )
			{
#endif
			// (stock 0x103b6470: a player with a viewport whose view target is not hidden)
			APlayerController *PC = Cast<APlayerController>(C);
#if U2_RETAIL
			if ( PC && PC->Player && !PC->ViewTarget->bHidden && PC->Player->IsA(UViewport::StaticClass()) )
			{
				if ( (PC->ViewTarget->Location - Location).SizeSquared() < MaxViewDist*MaxViewDist )
#else
				if ( (PC->GetViewTarget()->Location - Location).SizeSquared() < MaxViewDist*MaxViewDist )
#endif
				{
					// check if looking directly enough at target
					FVector Dir = (SeenActor->Location - PC->ViewTarget->Location).SafeNormal();
					if ( (PC->Rotation.Vector() | Dir) > RequiredViewDir )
					{
						FCheckResult Hit(1.f);
						GetLevel()->SingleLineCheck( Hit, this, SeenActor->Location, PC->ViewTarget->Location, TRACE_World|TRACE_StopAtFirstHit );
						if ( !Hit.Actor )
							eventPlayerSeesMe(PC);
					}
					break;
				}
			}
		}
	}
	OldTickTime = Level->TimeSeconds;

	unguardSlow;
}

// Stock 0x103b4290.
void AActor::TickAuthoritative( FLOAT DeltaSeconds )
{
	guardSlow(AActor::TickAuthoritative);

	// Tick the nonplayer.
#if U2_RETAIL
	clock(XLevel->ScriptTickCycles);
#endif
	eventTick(DeltaSeconds);
#if U2_RETAIL
	unclock(XLevel->ScriptTickCycles);
#endif

	// Update the actor's script state code.
	ProcessState( DeltaSeconds );

	UpdateTimers(DeltaSeconds );

	// Update LifeSpan.
	if( LifeSpan!=0.f )
	{
		LifeSpan -= DeltaSeconds;
		if( LifeSpan <= 0.0001f )
		{
			// Actor's LifeSpan expired.
			GetLevel()->DestroyActor( this );
			return;
		}
	}

	// Perform physics: a player's pawn is moved by its controller.
#if U2_RETAIL
	if ( !bDeleteMe && (Physics!=PHYS_None) )
	{
		APawn* P = Cast<APawn>(this);
		if( !P || !P->Controller || !P->Controller->IsA(APlayerController::StaticClass()) )
#else
	if ( !bDeleteMe && (Physics!=PHYS_None) && (Role!=ROLE_AutonomousProxy) )
#endif
			performPhysics( DeltaSeconds );
#if U2_RETAIL
	}
#endif
	unguardSlow;
}

void AActor::TickSimulated( FLOAT DeltaSeconds )
{
	guardSlow(AActor::TickSimulated);

	TickAuthoritative(DeltaSeconds);
	unguardSlow;
}

// Stock 0x103b2f50.
void APawn::TickSimulated( FLOAT DeltaSeconds )
{
	guardSlow(APawn::TickSimulated);

	// Simulated Physics for pawns
	// simulate gravity
	Acceleration = Velocity.SafeNormal();
	if ( PhysicsVolume->bWaterVolume )
		Physics = PHYS_Swimming;
	else if ( bCanClimbLadders && PhysicsVolume->IsA(ALadderVolume::StaticClass()) )
		Physics = PHYS_Ladder;
	else if ( bSimulateGravity )
		Physics = PHYS_Walking;	// set physics mode guess for use by animation
	else 
		Physics = PHYS_Flying;

	//simulated pawns just predict location, no script execution
	moveSmooth(Velocity * DeltaSeconds);

	// if simulated gravity, check if falling
#if U2_RETAIL
	if ( bSimulateGravity )
#else
	if ( bSimulateGravity && !bSimGravityDisabled )
#endif
	{
		FCheckResult Hit(1.f);
#if U2_RETAIL
		UBOOL bOnFloor = 0;
		if ( Velocity.Z <= 0.f )
		{
			FLOAT Down = (Velocity.Z == 0.f) ? 0.5f * CollisionHeight : 8.f;
			GetLevel()->SingleLineCheck(Hit, this, Location - FVector(0.f,0.f,Down), Location, TRACE_AllBlocking, GetCylinderExtent());
			bOnFloor = (Hit.Time != 1.f) && (Hit.Normal.Z >= UCONST_MINFLOORZ);
		}
		if ( !bOnFloor )
#else
		if ( Velocity.Z == 0.f )
			GetLevel()->SingleLineCheck(Hit, this, Location - FVector(0.f,0.f,1.5f * CollisionHeight), Location, TRACE_AllBlocking, FVector(CollisionRadius,CollisionRadius,4.f));
		else if ( Velocity.Z < 0.f )
			GetLevel()->SingleLineCheck(Hit, this, Location - FVector(0.f,0.f,8.f), Location, TRACE_AllBlocking, GetCylinderExtent());

		if ( (Hit.Time == 1.f) || (Hit.Normal.Z < UCONST_MINFLOORZ) )
#endif
		{
			if ( Velocity.Z == 0.f )
				Velocity.Z = 0.15f * PhysicsVolume->Gravity.Z;
			Velocity += 0.5f * PhysicsVolume->Gravity * DeltaSeconds;
			Physics = PHYS_Falling; 
		}
#if !U2_RETAIL
		else
			Velocity.Z = 0.f;
#endif
	}

#if U2_RETAIL
	if ( bPhysicsAnimUpdate && Mesh )
		UpdateMovementAnimation(DeltaSeconds);

	// Tick the nonplayer.
	clock(XLevel->ScriptTickCycles);
#endif
	eventTick(DeltaSeconds);
#if U2_RETAIL
	unclock(XLevel->ScriptTickCycles);
#endif
	unguardSlow;
}

void AActor::TickSpecial( FLOAT DeltaSeconds )
{
}

// Stock 0x103b32d0.
void APawn::TickSpecial( FLOAT DeltaSeconds )
{
	guardSlow(APawn::TickSpecial);

	if ( !bInterpolating && bPhysicsAnimUpdate && Mesh )
		UpdateMovementAnimation(DeltaSeconds);

	// update eyeheight if someone is viewing through this pawn's eyes
#if U2_RETAIL
	if ( bUpdateEyeheight )
#else
	if ( Weapon && !Weapon->bDeleteMe ) 
	{
		if ( !IsLocallyControlled() || !IsHumanControlled() 
			|| (Controller->GetViewTarget() != this) || ((APlayerController *)Controller)->bBehindView )
			GetLevel()->FarMoveActor( Weapon, Location, 0, 0, 1 ); 
	}
	// update eyeheight if someone is viewing through this pawn's eyes
	if ( bUpdateEyeheight || IsHumanControlled() )
#endif
		eventUpdateEyeHeight(DeltaSeconds);

	if( (Role==ROLE_Authority) && (BreathTime > 0.f) )
	{
		BreathTime -= DeltaSeconds;
		if (BreathTime < 0.001f)
		{
			BreathTime = 0.0f;
			eventBreathTimer();
		}
	}
	unguardSlow;
}

UBOOL AActor::PlayerControlled()
{
	return 0;
}

UBOOL APawn::PlayerControlled()
{
	return ( IsLocallyControlled() );
}

// Stock 0x103b3380. GRetailMountTickDepth is the stock 0x10642020.
#if U2_RETAIL
static INT GRetailMountTickDepth = 0;
#endif
UBOOL AActor::Tick( FLOAT DeltaSeconds, ELevelTick TickType )
{
	guard(AActor::Tick);

	// Ignore actors in stasis
	if
	(	bStasis 
	&&	((Physics==PHYS_None) || (Physics == PHYS_Rotating))
	&&	(GetLevel()->TimeSeconds - LastRenderTime > 5)
	&&	(Level->NetMode == NM_Standalone) )
	{
		bTicked = GetLevel()->Ticked;
		return 1;
	}

	// Handle owner-first updating.
	if ( !CheckOwnerUpdated() )
		return 0;

	// What the actor is mounted to is ticked before it (Legend).
#if U2_RETAIL
	if( GRetailMountTickDepth > 1000 )
		GError->Logf( TEXT("Runaway mounting loop; potentially circular MountParentActor references") );
	GRetailMountTickDepth++;
	if( MountParentActor && (INT)bTicked!=GetLevel()->Ticked && (INT)MountParentActor->bTicked!=GetLevel()->Ticked )
		MountParentActor->Tick( DeltaSeconds, TickType );
	GRetailMountTickDepth--;
#endif

	bTicked = GetLevel()->Ticked;

	// Non-player update.
	if( (TickType==LEVELTICK_ViewportsOnly) && !PlayerControlled() )
		return 1;

	// The actor's own speed of time (Legend).
#if U2_RETAIL
	DeltaSeconds *= Clamp( ActorTimeDilation, 0.1f, 255.f );

	// Update all animation, including multiple passes if necessary.
	unclock(XLevel->ActorTickCycles);
	clock(XLevel->AnimTickCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles));
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_AnimationCycles));
#endif
	UpdateAnimation(DeltaSeconds);
#if U2_RETAIL
	unclock(XLevel->AnimTickCycles);
	clock(XLevel->ActorTickCycles);

	// This actor is tickable.
	if ( Role>ROLE_SimulatedProxy )
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_AnimationCycles));
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles));

	// This actor is tickable.
	if( RemoteRole == ROLE_AutonomousProxy ) 
	{
        APlayerController *PC = GetTopPlayerController();//Cast<APlayerController>(GetTopOwner());
		if ( (PC && PC->LocalPlayerController()) || Physics == PHYS_Karma )
			TickAuthoritative(DeltaSeconds);
		else
		{
			eventTick(DeltaSeconds);

			// Update the actor's script state code.
			ProcessState( DeltaSeconds );
			// Server handles timers for autonomous proxy.
			UpdateTimers( DeltaSeconds );

			if ( !bDeleteMe && (Physics!=PHYS_None) && PC && (Level->TimeSeconds - PC->ServerTimeStamp > 0.5f * PC->MaxResponseTime) 
				&& (PC->ServerTimeStamp != 0.f) )
			{
				// force position update
				if ( !Velocity.IsZero() )
				{
					performPhysics( Level->TimeSeconds - PC->ServerTimeStamp );
				}
				PC->ServerTimeStamp = Level->TimeSeconds;
			}
		}
	}
	else if ( Role>ROLE_SimulatedProxy )
#endif
		TickAuthoritative(DeltaSeconds);
	else if ( Role == ROLE_SimulatedProxy )
		TickSimulated(DeltaSeconds);
#if U2_RETAIL
	else
	{
		if ( bDeleteMe )
			return 1;
		if ( (Physics == PHYS_Falling) || (Physics == PHYS_Rotating) ) // dumbproxies simulate falling if client side physics set
#else
	else if ( !bDeleteMe && ((Physics == PHYS_Falling) || (Physics == PHYS_Rotating)) ) // dumbproxies simulate falling if client side physics set
#endif
			performPhysics( DeltaSeconds );
#if U2_RETAIL
	}
#endif

	if ( bDeleteMe )
		return 1;

	TickSpecial(DeltaSeconds);	// perform any tick functions unique to an actor subclass
	return 1;
	unguard;
}


/* Controller Tick
Controllers are never animated, and do not look for an owner to be ticked before them
Non-player controllers don't support being an autonomous proxy
*/
/* Controller Tick
Controllers are never animated, and do not look for an owner to be ticked before them
Non-player controllers don't support being an autonomous proxy
Stock 0x103b36a0.
*/
UBOOL AController::Tick( FLOAT DeltaSeconds, ELevelTick TickType )
{
	guard(AController::Tick);

	// Ignore controllers with no pawn, or pawn is in stasis
	if
	(	bStasis
	|| (TickType==LEVELTICK_ViewportsOnly) 
	|| (Pawn && Pawn->bStasis 
	&&	((Pawn->Physics==PHYS_None) || (Pawn->Physics == PHYS_Rotating))
	&&	(GetLevel()->TimeSeconds - Pawn->LastRenderTime > 5)
	&&	(Level->NetMode == NM_Standalone)) )
	{
		bTicked = GetLevel()->Ticked;
		return 1;
	}

	bTicked = GetLevel()->Ticked;

	// The actor's own speed of time (Legend).
#if U2_RETAIL
	DeltaSeconds *= Clamp( ActorTimeDilation, 0.1f, 255.f );
#endif

	if( Role>=ROLE_SimulatedProxy )
		TickAuthoritative(DeltaSeconds);

	// The enemy and range notifications of Legend's AI.
#if U2_RETAIL
	if( Role==ROLE_Authority && TickType==LEVELTICK_All && Pawn && Pawn->Health > 0 )
#else
	if( Role==ROLE_Authority && TickType==LEVELTICK_All )
#endif
	{
#if U2_RETAIL
		UBOOL bValidEnemy = ValidPawn( ControllerEnemy ); // note: doesn't take changes in attitude to enemy into account
#else
		if( Pawn && Pawn->Health > 0 )
		{
			UBOOL bValidEnemy = ValidPawn( Enemy ); // note: doesn't take changes in attitude to enemy into account
#endif
		if( !bValidEnemy )
		{
			// current enemy is set but isn't valid
#if U2_RETAIL
			if( ControllerEnemy && IsProbing( NAME_EnemyInvalid ) )
#else
				if( Enemy )
				{
					// current enemy is set but isn't valid
					if( IsProbing( NAME_EnemyInvalid ) )
#endif
				eventEnemyInvalid();
#if !U2_RETAIL
				}
#endif
		}
		else
		{
			// has a valid enemy
#if U2_RETAIL
			if( Pawn->MeleeOdds > 0.0 )
			{
				if( MeleeCounter < 0.0f )
				{
					if( IsProbing( NAME_EnemyInMeleeRange ) )
						CheckForEnemyInMeleeRange();
					else if( IsProbing( NAME_EnemyNotInMeleeRange ) )
						CheckForEnemyNotInMeleeRange();
					MeleeCounter += 0.25f;
				}
				MeleeCounter = MeleeCounter - DeltaSeconds;
			}

			if( Pawn->LeapOdds > 0.0 )
			{
				if( LeapCounter < 0.0f )
				{
					if( IsProbing( NAME_EnemyInLeapRange ) )
						CheckForEnemyInLeapRange();
					LeapCounter += 0.25f;
				}
				LeapCounter = LeapCounter - DeltaSeconds;
			}
#endif

			// check for other range transiton
			if( Ranges.Num() > 0 )
			{
				if( RangeCounter < 0.0f )
				{
					if( IsProbing( NAME_EnemyRangeTransition ) )
						CheckForEnemyRangeTransition();
					RangeCounter += 0.25f;
				}
				RangeCounter = RangeCounter - DeltaSeconds; 
			}
		}

#if U2_RETAIL
		if( ActorRangeCounter < 0.0f )
#else
			if( SightCounter < 0.0f )
#endif
		{
#if U2_RETAIL
			if( IsProbing( NAME_ActorRangeTransition ) )
				CheckForActorRangeTransition();
			ActorRangeCounter += 0.25f;
		}
		ActorRangeCounter = ActorRangeCounter - DeltaSeconds;

		// check for loss of LOS
		if( SightCounter < 0.0f && bValidEnemy )
#else
				if( bValidEnemy )
#endif
		{
			CheckEnemyVisible();
			SightCounter += 0.10f;
		}
#if !U2_RETAIL
			}
#endif
		SightCounter = SightCounter - DeltaSeconds; 
#if !U2_RETAIL
		}
#endif
	}

	if ( Pawn )
	{
		// rotate pawn toward focus
		if ( Pawn->bRotateToDesired )
#if !U2_RETAIL
			Pawn->rotateToward(Focus, FocalPoint);

		// face same direction as pawn
		Rotation = Pawn->Rotation;
	}
	if ( MonitoredPawn )
#endif
		{
#if U2_RETAIL
			if( Focus )
				FocalPoint = Focus->Location;
			Pawn->rotateToward( FocalPoint );
#else
		if ( !Pawn || MonitoredPawn->bDeleteMe || !MonitoredPawn->Controller )
			eventMonitoredPawnAlert();
		else
		{
			// quit if further than max dist, moving away fast, or has moved far enough
			if ( ((MonitoredPawn->Location - Pawn->Location).SizeSquared() > MonitorMaxDistSq)
				|| ((MonitoredPawn->Location - MonitorStartLoc).SizeSquared() > 0.25f * MonitorMaxDistSq) )
				eventMonitoredPawnAlert();
			else if ( (MonitoredPawn->Velocity.SizeSquared() > 0.6f * MonitoredPawn->GroundSpeed)
				&& ((MonitoredPawn->Velocity | (MonitorStartLoc - Pawn->Location)) > 0.f)
				&& ((MonitoredPawn->Location - Pawn->Location).SizeSquared() > 0.25f * MonitorMaxDistSq) )
				eventMonitoredPawnAlert();
#endif
		}

		// face same direction as pawn
#if U2_RETAIL
		Rotation = Pawn->Rotation;
#endif
	}
	return 1;
	unguard;
}



/* 
PlayerControllers
Controllers are never animated, and do not look for an owner to be ticked before them
*/
/* 
PlayerControllers
Controllers are never animated, and do not look for an owner to be ticked before them
Stock 0x103b4580.
*/
UBOOL APlayerController::Tick( FLOAT DeltaSeconds, ELevelTick TickType )
{
	guard(APlayerController::Tick);

	bTicked = GetLevel()->Ticked;
	TimeSinceLastFogChange += DeltaSeconds;

#if U2_RETAIL
	if( !ViewTarget )
		ViewTarget = Pawn ? (AActor*)Pawn : (AActor*)this;

	// The actor's own speed of time (Legend).
	DeltaSeconds *= Clamp( ActorTimeDilation, 0.1f, 255.f );

	if( RemoteRole == ROLE_AutonomousProxy ) 
#else
	GetViewTarget();
	if( (RemoteRole == ROLE_AutonomousProxy) && !LocalPlayerController() ) 
#endif
	{
		// update viewtarget replicated info
		if( ViewTarget != Pawn )
		{
#if U2_RETAIL
			APawn* TargetPawn = Cast<APawn>(ViewTarget);
#else
            APawn* TargetPawn = (ViewTarget && ViewTarget->IsAPawn()) ? Cast<APawn>(ViewTarget) : NULL; 
#endif
			if ( TargetPawn )
			{
#if U2_RETAIL
				TargetViewRotation = Rotation;
				TargetEyeHeight = TargetPawn->EyeHeight;
#else
				if ( TargetPawn->Controller && TargetPawn->Controller->IsA(APlayerController::StaticClass()) )
					TargetViewRotation = TargetPawn->Controller->Rotation;
				else
					TargetViewRotation = TargetPawn->Rotation;
				TargetEyeHeight = TargetPawn->BaseEyeHeight;
#endif
				if ( TargetPawn->Weapon )
					TargetWeaponViewOffset = TargetPawn->Weapon->PlayerViewOffset;
			}
		}

		// Update the actor's script state code.
		ProcessState( DeltaSeconds );
		// Server handles timers for autonomous proxy.
		UpdateTimers( DeltaSeconds );
	}
	else if( Role>=ROLE_SimulatedProxy )
	{
		// Player update.
		if( IsA(ACamera::StaticClass()) && !(ShowFlags & SHOW_PlayerCtrl) )
			return 1;

		// Process PlayerTick with input.
		if ( Player )
		{
			if ( !PlayerInput )
				eventInitInputSystem();
			if ( PlayerInput )
			{
				Player->ReadInput( DeltaSeconds );
				eventPlayerTick( DeltaSeconds );
				Player->ReadInput( -1.0f );
			}
		}

		// Update the actor's script state code.
		ProcessState( DeltaSeconds );

		UpdateTimers( DeltaSeconds );

		if ( bDeleteMe )
			return 1;
#if !U2_RETAIL
		if( Physics!=PHYS_None && Role!=ROLE_AutonomousProxy )
			performPhysics( DeltaSeconds );
#endif
	}

	// During demo playback, setup view offsets for viewtarget
	if( GetLevel()->DemoRecDriver && GetLevel()->DemoRecDriver->ServerConnection )
	{
#if U2_RETAIL
		if( Role != ROLE_Authority )
			return 1;
#else
		if( Role == ROLE_Authority )
		{
#endif

		// update viewtarget replicated info
		if( !bBehindView )
		{
			APawn* TargetPawn = Cast<APawn>(ViewTarget);
			if ( TargetPawn )
			{
				TargetViewRotation = Rotation;
				TargetEyeHeight = TargetPawn->EyeHeight;
				if ( TargetPawn->Weapon )
					TargetWeaponViewOffset = TargetPawn->Weapon->PlayerViewOffset;
			}
		}
	}
#if !U2_RETAIL
	}
#endif

	if( Role==ROLE_Authority && TickType==LEVELTICK_All )
	{
		if( SightCounter < 0.0f )
			SightCounter += 0.2f;
		SightCounter = SightCounter - DeltaSeconds; 
#if !U2_RETAIL
		if( Pawn && !Pawn->bHidden )
			ShowSelf();
#endif
	}

	return 1;
	unguard;
}

void AActor::UpdateTimers(FLOAT DeltaSeconds)
{
	guardSlow(AActor::UpdateTimers);

	// Update timers.
	if( TimerRate>0.0f && (TimerCounter+=DeltaSeconds)>=TimerRate )
	{
		// Normalize the timer count.
		INT TimerTicksPassed = 1;
		if( TimerRate > 0.0f )
		{
			TimerTicksPassed     = (int)(TimerCounter/TimerRate);
			TimerCounter -= TimerRate * TimerTicksPassed;
			if( TimerTicksPassed && !bTimerLoop )
			{
				// Only want a one-shot timer message.
				TimerTicksPassed = 1;
				TimerRate = 0.0f;
			}
		}

		// Call timer routine with count of timer events that have passed.
		eventTimer();
	}

	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Network client tick.
-----------------------------------------------------------------------------*/

// Stock 0x103b3bb0.
void ULevel::TickNetClient( FLOAT DeltaSeconds )
{
	guard(ULevel::TickNetClient);
#if U2_RETAIL
	clock(NetTickCycles);
#else
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
#endif
	if( NetDriver->ServerConnection->State==USOCK_Open )
	{
		// Nothing is replicated from the client to the server.
	}
	else if( NetDriver->ServerConnection->State==USOCK_Closed )
	{
		// Server disconnected.
		check(Engine->Client->Viewports.Num());
#if U2_RETAIL
		Engine->SetClientTravel( Engine->Client->Viewports(0), TEXT("?failed"), 0, TRAVEL_Absolute );
#else
		Engine->SetClientTravel( Engine->Client->Viewports(0), TEXT("?closed"), 0, TRAVEL_Absolute );
#endif
	}
#if U2_RETAIL
	unclock(NetTickCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
#endif
	unguard;
}
#if !U2_RETAIL
static TArray<AActor*> VisitedNetDependents;
#endif

/*-----------------------------------------------------------------------------
	Network server ticking individual client.
-----------------------------------------------------------------------------*/


// Stock 0x103b3d00.
UBOOL AActor::IsNetRelevantFor( APlayerController* RealViewer, AActor* Viewer, FVector SrcLocation )
{
	guard(AActor::IsNetRelevantFor);
#if U2_RETAIL
	if( bAlwaysRelevant || IsOwnedBy(Viewer) || IsOwnedBy(RealViewer) || this==Viewer || Viewer==Instigator )
#else
	VisitedNetDependents.Empty();
	return RecurseIsNetRelevantFor( RealViewer, Viewer, SrcLocation );
	unguard;
}

// (CE Engine.dll 0x10435d90) The owner and the instigator see the actor only with bAlwaysRelevantToOwner and
// bAlwaysRelevantToInstigator.
UBOOL AActor::RecurseIsNetRelevantFor( APlayerController* RealViewer, AActor* Viewer, FVector SrcLocation )
{
	guard(AActor::RecurseIsNetRelevantFor);

	if( bAlwaysRelevant || (bAlwaysRelevantToOwner && (IsOwnedBy(Viewer) || IsOwnedBy(RealViewer))) || this==Viewer || (bAlwaysRelevantToInstigator && Viewer==Instigator) || RealViewer->bAllActorsRelevant )
#endif
		return 1;
	else if( AmbientSound 
			&& ((Location-Viewer->Location).SizeSquared() < Square(GAudioMaxRadiusMultiplier*SoundRadius)) )
		return 1;
#if U2_RETAIL
	else if( Owner && (Base == Owner) && !bOnlyOwnerSee )
		return Owner->IsNetRelevantFor( RealViewer, Viewer, SrcLocation );
	else if( ((bHidden && !bHiddenRelevant) || bOnlyOwnerSee) && !bBlockPlayers && !AmbientSound )
#else
	else if ( (Owner && (Base == Owner) && !bOnlyOwnerSee)
			|| (Base && (AttachmentBone != NAME_None) && Cast<USkeletalMesh>(Base->Mesh)) )
		return Base->RecurseIsNetRelevantFor( RealViewer, Viewer, SrcLocation );

	// check for actors that rely on us being relevant
	for( int iDependent=0; iDependent < NetDependents.Num(); iDependent++ )
		if( NetDependents(iDependent) && NetDependents(iDependent) != this && !NetDependents(iDependent)->IsPendingKill() )
		{
			bool bAlreadyVisited = false;
			for( int iVisited=0; iVisited < VisitedNetDependents.Num(); iVisited++ )
				if( NetDependents(iDependent) == VisitedNetDependents(iVisited) )
					bAlreadyVisited = true;

			if( !bAlreadyVisited )
			{
				VisitedNetDependents.AddItem( NetDependents(iDependent) );
				if( NetDependents(iDependent)->RecurseIsNetRelevantFor( RealViewer, Viewer, SrcLocation ) )
				{
					return 1;
				}
			}
		}

	if( (bHidden || bOnlyOwnerSee) && !bBlockPlayers && !AmbientSound )
#endif
		return 0;
	else
#if U2_RETAIL
		return VisibleTo( SrcLocation );
#else
	{
		// check distance fog
		if ( Region.Zone->bDistanceFog && ((Location - SrcLocation).SizeSquared() > Region.Zone->DistanceFogEnd * Region.Zone->DistanceFogEnd) )
			return 0;
		if ( GetLevel()->Model->FastLineCheck(Location,SrcLocation) )
		{
			/*
			// check against terrain
			// FIXME - Jack, it would be nice to make this faster (a linecheck that just returns whether there was a hit)
			AZoneInfo* Z = Viewer->Region.Zone;
			if( Z && Z->bTerrainZone ) 
			{
				FVector End = Location;
				End.Z += 2.f * CollisionHeight;
				FCheckResult Hit(1.f);
				for( INT t=0;t<Z->Terrains.Num();t++ )
				{
					if( Z->Terrains(t)->LineCheck( Hit, End, SrcLocation, FVector(0.f,0.f,0.f) )==0 )
					{
						FPointRegion HitRegion = GetLevel()->Model->PointRegion( GetLevel()->GetLevelInfo(), Hit.Location );
						if( HitRegion.Zone == Z )
							return 0;
					}
				}
			} */
			/*
			// check against antiportal volumes
			FCheckResult Hit(1.f);
			for ( INT i=0; i<GetLevel()->AntiPortals.Num(); i++ )
				if ( GetLevel()->AntiPortals(i) && GetLevel()->AntiPortals(i)->GetPrimitive()->LineCheck( Hit, GetLevel()->AntiPortals(i), Location, SrcLocation, FVector(0.f,0.f,0.f), 0, TRACE_StopAtFirstHit )==0 )
					return 0;
			*/
			return 1;
		}
		return 0;
	}
#endif
	unguard;
}

UBOOL APlayerController::IsNetRelevantFor( APlayerController* RealViewer, AActor* Viewer, FVector SrcLocation )
{
	guardSlow(APlayerController::IsNetRelevantFor);

	return ( this==RealViewer );
	unguardSlow;
}

// Stock 0x103b4880.
#if U2_RETAIL
INT ULevel::ServerTickClient( UNetConnection* Connection, FLOAT DeltaSeconds )
#else
UBOOL APawn::CacheNetRelevancy(UBOOL bIsRelevant, APlayerController* RealViewer, AActor* Viewer)
#endif
{
#if U2_RETAIL
	guard(ULevel::ServerTickClient);
#else
	guardSlow(APawn::CacheNetRelevancy);

	bCachedRelevant = bIsRelevant;
	NetRelevancyTime = Level->TimeSeconds;
	LastRealViewer = RealViewer;
	LastViewer = Viewer;
	return bIsRelevant;
	unguardSlow;
}

UBOOL APawn::IsNetRelevantFor( APlayerController* RealViewer, AActor* Viewer, FVector SrcLocation )
{
	guardSlow(APawn::IsNetRelevantFor);
	VisitedNetDependents.Empty();
	return RecurseIsNetRelevantFor( RealViewer, Viewer, SrcLocation );
	unguardSlow;
}

// (CE Engine.dll 0x10436250) The owner and the instigator see the pawn only with bAlwaysRelevantToOwner and
// bAlwaysRelevantToInstigator.
UBOOL APawn::RecurseIsNetRelevantFor( APlayerController* RealViewer, AActor* Viewer, FVector SrcLocation )
{
	guardSlow(APawn::RecurseIsNetRelevantFor);

	if ( (NetRelevancyTime == Level->TimeSeconds) && (RealViewer == LastRealViewer) && (Viewer == LastViewer) )
		return bCachedRelevant;
	if( bAlwaysRelevant || (bAlwaysRelevantToOwner && (IsOwnedBy(Viewer) || IsOwnedBy(RealViewer))) || this==Viewer || (bAlwaysRelevantToInstigator && Viewer==Instigator) || RealViewer->bAllActorsRelevant )
		return CacheNetRelevancy(true,RealViewer,Viewer);
	if( AmbientSound 
			&& ((Location-Viewer->Location).SizeSquared() < Square(GAudioMaxRadiusMultiplier*SoundRadius)) )
		return CacheNetRelevancy(true,RealViewer,Viewer);

	// check for actors that rely on us being relevant
	for( int iDependent=0; iDependent < NetDependents.Num(); iDependent++ )
		if( NetDependents(iDependent) && NetDependents(iDependent) != this && !NetDependents(iDependent)->IsPendingKill() )
		{
			bool bAlreadyVisited = false;
			for( int iVisited=0; iVisited < VisitedNetDependents.Num(); iVisited++ )
				if( NetDependents(iDependent) == VisitedNetDependents(iVisited) )
					bAlreadyVisited = true;

			if( !bAlreadyVisited )
			{
				VisitedNetDependents.AddItem( NetDependents(iDependent) );
				if( NetDependents(iDependent)->RecurseIsNetRelevantFor( RealViewer, Viewer, SrcLocation ) )
				{
					return CacheNetRelevancy(true,RealViewer,Viewer);
				}
			}
		}

	if( (bHidden || bOnlyOwnerSee) && !bBlockPlayers && !AmbientSound )
		return CacheNetRelevancy(false,RealViewer,Viewer);
	else
	{
		// check distance fog
		if ( Region.Zone->bDistanceFog && ((Location - SrcLocation).SizeSquared() > Region.Zone->DistanceFogEnd * Region.Zone->DistanceFogEnd) )
			return CacheNetRelevancy(false,RealViewer,Viewer);

		// check against BSP - check head and center
		//debugf(TEXT("Check relevance of %s"),*(PlayerReplicationInfo->PlayerName));
		if ( !GetLevel()->Model->FastLineCheck(Location + FVector(0.f,0.f,CollisionHeight),SrcLocation) 
			 && !GetLevel()->Model->FastLineCheck(Location,SrcLocation)  )
			return CacheNetRelevancy(false,RealViewer,Viewer);
		/*
		if ( CollisionRadius <= COMMONRADIUS )
			return 0;

		// if large collision volume, check edges
		if ( GetLevel()->Model->FastLineCheck(Location + FVector(0.f,CollisionRadius,0.f),SrcLocation) )
			return CacheNetRelevancy(true,RealViewer,Viewer);
		if ( GetLevel()->Model->FastLineCheck(Location - FVector(0.f,CollisionRadius,0.f),SrcLocation) )
			return CacheNetRelevancy(true,RealViewer,Viewer);
		if ( GetLevel()->Model->FastLineCheck(Location + FVector(CollisionRadius,0.f,0.f),SrcLocation) )
			return CacheNetRelevancy(true,RealViewer,Viewer);
		if ( GetLevel()->Model->FastLineCheck(Location - FVector(CollisionRadius,0.f,0.f),SrcLocation) )
			return CacheNetRelevancy(true,RealViewer,Viewer);
		return 0;
		*/
		/*
		// check against terrain
		// FIXME - Jack, it would be nice to make this faster (a linecheck that just returns whether there was a hit)
		AZoneInfo* Z = Viewer->Region.Zone;
		if( Z && Z->bTerrainZone ) 
		{
			FVector End = Location;
			End.Z += 2.f * CollisionHeight;
			FCheckResult Hit(1.f);
			for( INT t=0;t<Z->Terrains.Num();t++ )
			{
				if( Z->Terrains(t)->LineCheck( Hit, End, SrcLocation, FVector(0.f,0.f,0.f) )==0 )
				{
					FPointRegion HitRegion = GetLevel()->Model->PointRegion( GetLevel()->GetLevelInfo(), Hit.Location );
					if( HitRegion.Zone == Z )
					return CacheNetRelevancy(false,RealViewer,Viewer);
				}
			}
		}
		*/
		/*
		// check against antiportal volumes
		FCheckResult Hit(1.f);
		for ( INT i=0; i<GetLevel()->AntiPortals.Num(); i++ )
			if ( GetLevel()->AntiPortals(i) 
				&& GetLevel()->AntiPortals(i)->GetPrimitive()->LineCheck( Hit, GetLevel()->AntiPortals(i), Location + FVector(0.f,0.f,CollisionHeight), SrcLocation, FVector(0.f,0.f,0.f), 0, TRACE_StopAtFirstHit )==0 )
				return CacheNetRelevancy(false,RealViewer,Viewer);
		*/
		return CacheNetRelevancy(true,RealViewer,Viewer);
	}
	unguardSlow;
}

INT ULevel::ServerTickClients( FLOAT DeltaSeconds )
{
	guard(ULevel::ServerTickClients);

	if ( NetDriver->ClientConnections.Num() == 0 )
		return 0;
	INT Updated=0;

	FMemMark Mark(GMem);
	// initialize connections
	for( INT i=NetDriver->ClientConnections.Num()-1; i>=0; i-- )
{
		UNetConnection* Connection = NetDriver->ClientConnections(i);
#endif
	check(Connection);
	check(Connection->State==USOCK_Pending || Connection->State==USOCK_Open || Connection->State==USOCK_Closed);

	// Handle not ready channels.
#if U2_RETAIL
	INT Updated=0;
#endif
	if( Connection->Actor && Connection->IsNetReady(0) && Connection->State==USOCK_Open 
#if U2_RETAIL
		&& Connection->Driver->Time-Connection->LastReceiveTime<1.5 )
#else
			&& (Connection->Driver->Time - Connection->LastReceiveTime < 1.5f) )
#endif
	{
#if !U2_RETAIL
			Connection->Viewer = Connection->Actor->GetViewTarget();
			Connection->OwnedConsiderList = new(GMem,Actors.Num()-iFirstNetRelevantActor+2)AActor*;
			Connection->OwnedConsiderListSize = 0;
		}
		else
			Connection->Viewer = NULL;
	}
			
	// make list of actors to consider
	AActor **ConsiderList = new(GMem,Actors.Num()-iFirstNetRelevantActor+2)AActor*;
	INT ConsiderListSize = 0;

	// Add LevelInfo to considerlist
	if( Actors(0) && (Actors(0)->RemoteRole!=ROLE_None) )
	{
		ConsiderList[0] = Actors(0);
		ConsiderListSize++;
	}
	FLOAT ServerTickTime = Engine->GetMaxTickRate();
	if ( ServerTickTime == 0.f )
		ServerTickTime = DeltaSeconds;
	else
		ServerTickTime = 1.f/ServerTickTime;

	for( INT i=iFirstNetRelevantActor; i<Actors.Num(); i++ )
	{
		AActor* Actor = Actors(i);
		if( Actor 
			&& (Actor->RemoteRole!=ROLE_None) 
			&& (TimeSeconds > Actor->NetUpdateTime) ) 
		{
			Actor->NetUpdateTime = TimeSeconds + appFrand() * ServerTickTime + 1.f/Actor->NetUpdateFrequency; // FIXME - cache 1/netupdatefreq
			if ( Actor->bAlwaysRelevant || !Actor->bOnlyRelevantToOwner ) 
			{
				ConsiderList[ConsiderListSize] = Actor;
				ConsiderListSize++;
			}
			else
			{
				AActor* ActorOwner = Actor->Owner;
				for ( INT j=0; j<NetDriver->ClientConnections.Num(); j++ )
				{
					UNetConnection* Connection = NetDriver->ClientConnections(j);
					if ( Connection->Viewer && ((ActorOwner == Connection->Viewer) || (ActorOwner == Connection->Actor)) )
	{
						Connection->OwnedConsiderList[Connection->OwnedConsiderListSize] = Actor;
						Connection->OwnedConsiderListSize++;
					}
				}
			}
		}
	}

	for( INT i=NetDriver->ClientConnections.Num()-1; i>=0; i-- )
	{
		UNetConnection* Connection = NetDriver->ClientConnections(i);

		if( Connection->Viewer )
		{
			AActor*      Viewer    = Connection->Viewer;
			APlayerController* InViewer  = Connection->Actor;
			InViewer->Level->ReplicationViewer = InViewer;
			InViewer->Level->ReplicationViewTarget = Viewer;

		// Get list of visible/relevant actors.
		FLOAT PruneActors = 0.f;
		clock(PruneActors);
#endif
		// Get list of visible/relevant actors.
		FMemMark Mark(GMem);
		NetTag++;
		Connection->TickCount++;

		// Set up to skip all sent temporary actors.
		guard(SkipSentTemporaries);
		for( INT i=0; i<Connection->SentTemporaries.Num(); i++ )
			Connection->SentTemporaries(i)->NetTag = NetTag;
		unguard;

		// Get viewer coordinates.
#if U2_RETAIL
		APlayerController* InViewer  = Connection->Actor;
		AActor*      Viewer    = InViewer->ViewTarget;
#endif
		FVector      Location  = Viewer->Location;
		FRotator     Rotation  = InViewer->Rotation;
		InViewer->eventPlayerCalcView( Viewer, Location, Rotation );
		check(Viewer);

		// Compute ahead-vectors for prediction.
		FVector Ahead = FVector(0,0,0);
		if( Connection->TickCount & 1 )
		{
			FLOAT PredictSeconds = (Connection->TickCount&2) ? 0.4f : 0.9f;
			Ahead = PredictSeconds * Viewer->Velocity;
			if( Viewer->Base )
				Ahead += PredictSeconds * Viewer->Base->Velocity;
			FCheckResult Hit(1.0f);
			Hit.Location = Location + Ahead;
			Viewer->GetLevel()->Model->LineCheck(Hit,NULL,Hit.Location,Location,FVector(0,0,0),NF_NotVisBlocking,0);
			Location = Hit.Location;
		}

		// Make list of all actors to consider.
		INT              ConsiderCount  = 0;
#if U2_RETAIL
		FActorPriority*  PriorityList   = new(GMem,Actors.Num())FActorPriority;
		FActorPriority** PriorityActors = new(GMem,Actors.Num())FActorPriority*;
#else
		FActorPriority*  PriorityList   = new(GMem,Actors.Num()-iFirstNetRelevantActor+2)FActorPriority;
		FActorPriority** PriorityActors = new(GMem,Actors.Num()-iFirstNetRelevantActor+2)FActorPriority*;
#endif
		FVector          ViewPos        = Viewer->Location;
		FVector          ViewDir        = InViewer->Rotation.Vector();
#if U2_RETAIL
		DOUBLE			 LastTime		= Connection->LastRepTime;
		DOUBLE           ThisTime       = Connection->Driver->Time;
#endif
		guard(MakeConsiderList);

		// The level info and the level's brush.
#if U2_RETAIL
		for( INT i=0; i<2; i++ )
#else
			for( INT i=0; i<ConsiderListSize; i++ )
#endif
		{
#if U2_RETAIL
			AActor* Actor = Actors(i);
			if( Actor && (Actor->NetTag!=NetTag) && (Actor->RemoteRole!=ROLE_None) )
#else
				AActor* Actor = ConsiderList[i];
				if( Actor->NetTag!=NetTag )
#endif
			{
#if U2_RETAIL
				if( !Actor->bAlwaysRelevant )
				{
					Actor->NetTag                 = NetTag;
					PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Actor );
					PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
					ConsiderCount++;
				}
				else
				{
					if ( appRound(LastTime*Actor->NetUpdateFrequency)!=appRound(ThisTime*Actor->NetUpdateFrequency) )
					{
						UActorChannel* Channel = NULL;
						if ( Actor->bOnlyDirtyReplication ) 
							Channel = Connection->ActorChannels.FindRef(Actor);
						if ( Channel 
#else
				UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor);
				if ( Actor->bOnlyDirtyReplication 
					&& Channel 
						&& !Channel->ActorDirty
#endif
							&& Channel->Recent.Num() 
#if U2_RETAIL
							&& Channel->Dirty.Num() == 0
							&& !Channel->ActorDirty )
#else
						&& Channel->Dirty.Num() == 0 )
#endif
						{
							Channel->RelevantTime = NetDriver->Time;
						}
						else
						{
							Actor->NetTag                 = NetTag;
#if U2_RETAIL
							PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Actor );
							PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
							ConsiderCount++;
						}
					}
					LastTime += 0.023f;
					ThisTime += 0.023f;
#else
					PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Channel, Actor );
							PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
							ConsiderCount++;
#endif
				}
			}
		}

#if U2_RETAIL
		FLOAT ServerTickRate = Engine->GetMaxTickRate();
		for( INT i=iFirstNetRelevantActor; i<Actors.Num(); i++ )
#else
			for( INT i=0; i<Connection->OwnedConsiderListSize; i++ )
#endif
		{
#if U2_RETAIL
			AActor* Actor = Actors(i);
			if( Actor && (Actor->NetTag!=NetTag) && (Actor->RemoteRole!=ROLE_None) )
#else
				AActor* Actor = Connection->OwnedConsiderList[i];
				if( Actor->NetTag!=NetTag )
#endif
			{
#if U2_RETAIL
				if( !Actor->bAlwaysRelevant )
				{
					// An optional actor that has lived for a while is no longer worth sending.
					if( Actor->bNetOptional && Actor->LifeSpan <= Actor->GetClass()->GetDefaultActor()->LifeSpan - 0.15f )
						continue;
					if ( (Actor->NetUpdateFrequency >= ServerTickRate)
						|| appRound(LastTime*Actor->NetUpdateFrequency)!=appRound(ThisTime*Actor->NetUpdateFrequency) )
					{
						Actor->NetTag                 = NetTag;
						PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Actor );
						PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
						ConsiderCount++;
					}
				}
				else if ( appRound(LastTime*Actor->NetUpdateFrequency)!=appRound(ThisTime*Actor->NetUpdateFrequency) )
				{
					UActorChannel* Channel = NULL;
					if ( Actor->bOnlyDirtyReplication ) 
						Channel = Connection->ActorChannels.FindRef(Actor);
					if ( Channel 
#else
						UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor);
						if ( Actor->bOnlyDirtyReplication 
							&& Channel
						&& !Channel->ActorDirty
#endif
						&& Channel->Recent.Num() 
#if U2_RETAIL
						&& Channel->Dirty.Num() == 0
						&& !Channel->ActorDirty )
#else
						&& Channel->Dirty.Num() == 0 )
#endif
					{
						Channel->RelevantTime = NetDriver->Time;
					}
					else
					{
						Actor->NetTag                 = NetTag;
#if U2_RETAIL
						PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Actor );
						PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
						ConsiderCount++;
#else
							PriorityList  [ConsiderCount] = FActorPriority( ViewPos, ViewDir, Connection, Channel, Actor );
							PriorityActors[ConsiderCount] = PriorityList + ConsiderCount;
							ConsiderCount++;
#endif
					}
				}
#if U2_RETAIL
				LastTime += 0.023f;
				ThisTime += 0.023f;
#endif
			}
#if U2_RETAIL
		}
#else
			Connection->OwnedConsiderList = NULL;
			Connection->OwnedConsiderListSize = 0;
#endif
		Connection->LastRepTime = Connection->Driver->Time;
		unguard;
#if !U2_RETAIL
		FLOAT RelevantTime = 0.f;
#endif

		// Sort by priority.
		guard(SortConsiderList);
		Sort( PriorityActors, ConsiderCount );
		unguard;
#if !U2_RETAIL
			unclock(PruneActors);
#endif

		// Update all relevant actors in sorted order.
		guard(UpdateRelevant);
#if !U2_RETAIL
			clock(RelevantTime);
#endif
		for( INT j=0; j<ConsiderCount; j++ )
		{
#if !U2_RETAIL
			UActorChannel* Channel     = PriorityActors[j]->Channel;
			if ( !Channel || Channel->Actor ) //make sure didn't just close this channel
			{
#endif
			AActor*        Actor       = PriorityActors[j]->Actor;
#if U2_RETAIL
			UActorChannel* Channel     = PriorityActors[j]->Channel;
#endif
			UBOOL          CanSee      = 0;

			// only check visibility on already visible actors every 0.7 + 0.3R seconds
			// bTearOff actors should never be checked
#if U2_RETAIL
			if ( !Actor->bTearOff && (!Channel || NetDriver->Time-Channel->RelevantTime>0.7f) )
#else
				if ( !Actor->bTearOff && (!Channel || NetDriver->Time-Channel->RelevantTime>1.f) )
#endif
				CanSee = Actor->IsNetRelevantFor( InViewer, Viewer, Location );
			if( CanSee || (Channel && NetDriver->Time-Channel->RelevantTime<NetDriver->RelevantTimeout) )
			{
				// Find or create the channel for this actor.
#if U2_RETAIL
				Actor->XLevel->NumPV++;
				if( !Channel )
#else
				GStats.DWORDStats(GEngineStats.STATS_Net_NumPV)++;
				if( !Channel && Connection->PackageMap->ObjectToIndex(Actor->GetClass())!=INDEX_NONE )
#endif
				{
#if U2_RETAIL
					if( Connection->PackageMap->ObjectToIndex(Actor->GetClass())==INDEX_NONE )
						continue;
#endif
					// Create a new channel for this actor.
					Channel = (UActorChannel*)Connection->CreateChannel( CHTYPE_Actor, 1 );
#if U2_RETAIL
					if( !Channel )
						continue;
#else
					if( Channel )
#endif
					Channel->SetChannelActor( Actor );
				}
#if !U2_RETAIL
				if( Channel )
				{
#endif
				if ( !Connection->IsNetReady(0) )
					break;
				if( CanSee )
#if U2_RETAIL
					Channel->RelevantTime = NetDriver->Time + 0.3f * appFrand();
#else
							Channel->RelevantTime = NetDriver->Time + 0.5f * appFrand();
#endif
				if( Channel->IsNetReady(0) )
				{
					Channel->ReplicateActor();
					Updated++;
				}
				if ( !Connection->IsNetReady(0) )
					break;
			}
#if !U2_RETAIL
			}
#endif
			else if( Channel )
			{
				Channel->Close();
#if !U2_RETAIL
					if ( Cast<USkeletalMesh>(Actor->Mesh) )
					{
						for ( INT k=0; k<Actor->Attached.Num(); k++ )
							if ( Actor->Attached(k) && !Actor->Attached(k)->bAlwaysRelevant 
								&& (Actor->Attached(k)->AttachmentBone != NAME_None) )
							{
								UChannel *AttachedChannel = Connection->ActorChannels.FindRef(Actor->Attached(k));
								if ( AttachedChannel )
									AttachedChannel->Close();
							}
					}
				}
#endif
			}
		}
		unguard;
		Mark.Pop();
#if !U2_RETAIL
		unclock(RelevantTime);
#endif
	}
#if !U2_RETAIL
	}
	Mark.Pop();
#endif
	return Updated;
	unguard;
}

/*-----------------------------------------------------------------------------
	Network server tick.
-----------------------------------------------------------------------------*/

void UNetConnection::SetActorDirty(AActor* DirtyActor )
{
	guardSlow(UNetConnection::SetActorDirty);
	if( Actor && State==USOCK_Open )
	{
		UActorChannel* Channel = ActorChannels.FindRef(DirtyActor);
		if ( Channel )
			Channel->ActorDirty = true;
	}
	unguardSlow;
}

// Stock 0x103b5270.
void ULevel::TickNetServer( FLOAT DeltaSeconds )
{
	guard(ULevel::TickNetServer);

	// Update all clients.
	INT Updated=0;

	// first, set which channels have dirty actors (need replication)
#if U2_RETAIL
	for( INT i=0; i<2; i++ )
	{
		AActor* Actor = Actors(i);
#else
	AActor* Actor = Actors(0);
#endif
		if( Actor && Actor->bNetDirty )
		{
			for( INT j=NetDriver->ClientConnections.Num()-1; j>=0; j-- )
				NetDriver->ClientConnections(j)->SetActorDirty(Actor);
			Actor->bNetDirty = 0;
#if U2_RETAIL
		}
#endif
	}
	for( INT i=iFirstNetRelevantActor; i<Actors.Num(); i++ )
	{
		AActor* Actor = Actors(i);
		if( Actor && Actor->bNetDirty )
		{
			for( INT j=NetDriver->ClientConnections.Num()-1; j>=0; j-- )
				NetDriver->ClientConnections(j)->SetActorDirty(Actor);
			Actor->bNetDirty = 0;
		}
	}
#if U2_RETAIL
	clock(NetTickCycles);
	for( INT i=NetDriver->ClientConnections.Num()-1; i>=0; i-- )
		Updated += ServerTickClient( NetDriver->ClientConnections(i), DeltaSeconds );
	unclock(NetTickCycles);
#else
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
	Updated = ServerTickClients( DeltaSeconds );
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
#endif

	// Log message.
	if( (INT)(TimeSeconds-DeltaSeconds)!=(INT)(TimeSeconds) )
		debugf( NAME_Title, LocalizeProgress(TEXT("RunningNet"),TEXT("Engine")), *GetLevelInfo()->Title, *URL.Map, NetDriver->ClientConnections.Num() );

	// Stats.
	if( Updated )
	{
#if U2_RETAIL
		FString Stats;
#endif
		for( INT i=0; i<NetDriver->ClientConnections.Num(); i++ )
		{
			UNetConnection* Connection = NetDriver->ClientConnections(i);
			if( Connection->Actor && Connection->State==USOCK_Open )
			{
				if( Connection->UserFlags&1 )
				{
					// Send stats (made once for all the clients).
#if U2_RETAIL
					if( Stats==TEXT("") )
					{
#endif
						INT NumActors=0;
						for( INT i=0; i<Actors.Num(); i++ )
							NumActors += Actors(i)!=NULL;

#if U2_RETAIL
						Stats = FString::Printf
#else
					FString Stats = FString::Printf
#endif
						(
							TEXT("r=%i cli=%i act=%03.1f (%i) net=%03.1f pv/c=%i rep/c=%i rpc/c=%i"),
							appRound(Engine->GetMaxTickRate()),
							NetDriver->ClientConnections.Num(),
#if U2_RETAIL
							GSecondsPerCycle*1000*ActorTickCycles,
#else
						GSecondsPerCycle*1000*GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles),
#endif
							NumActors,
#if U2_RETAIL
							GSecondsPerCycle*1000*NetTickCycles,
							NumPV   / NetDriver->ClientConnections.Num(),
							NumReps / NetDriver->ClientConnections.Num(),
							NumRPC  / NetDriver->ClientConnections.Num()
#else
						GSecondsPerCycle*1000*GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles),
						GStats.DWORDStats(GEngineStats.STATS_Net_NumPV)   / NetDriver->ClientConnections.Num(),
						GStats.DWORDStats(GEngineStats.STATS_Net_NumReps) / NetDriver->ClientConnections.Num(),
						GStats.DWORDStats(GEngineStats.STATS_Net_NumRPC)  / NetDriver->ClientConnections.Num()
#endif
						);
#if U2_RETAIL
					}
#endif
					Connection->Actor->eventClientMessage( *Stats, NAME_None );
				}
				if( Connection->UserFlags&2 )
				{
					FString Stats = FString::Printf
					(
						TEXT("snd=%02.1f recv=%02.1f"),
						GSecondsPerCycle*1000*Connection->Driver->SendCycles,
						GSecondsPerCycle*1000*Connection->Driver->RecvCycles
					);
					Connection->Actor->eventClientMessage( *Stats, NAME_None );
				}
			}
		}
#if U2_RETAIL
		if( Stats!=TEXT("") )
			debugf( TEXT("%s"), *Stats );
#endif
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Demo Recording tick.
-----------------------------------------------------------------------------*/

// Stock 0x103b57e0.
INT ULevel::TickDemoRecord( FLOAT DeltaSeconds )
{
#if U2_RETAIL
	guard(ULevel::TickDemo);
#else
	guard(ULevel::TickDemoRecord);
#endif
	// All replicatable actors are assumed to be relevant for demo recording.
	UNetConnection* Connection = DemoRecDriver->ClientConnections(0);
#if U2_RETAIL
	for( INT i=0; i<Actors.Num(); i++ )
#else
	for( INT i=iFirstNetRelevantActor; i<Actors.Num(); i++ )
#endif
	{
		AActor* Actor = Actors(i);
		UBOOL IsNetClient = (GetLevelInfo()->NetMode == NM_Client);
		if
		(	Actor
#if U2_RETAIL
		&&	(Actor->RemoteRole!=ROLE_None || (IsNetClient && Actor->Role!=ROLE_None && Actor->Role != ROLE_Authority))
		&&  (i>=iFirstDynamicActor || Actor->IsA(AZoneInfo::StaticClass()))
#else
		&&	( (IsNetClient && Actor->bTearOff) || Actor->RemoteRole!=ROLE_None || (IsNetClient && Actor->Role!=ROLE_None && Actor->Role != ROLE_Authority))
#endif
		&&  (!Actor->bNetTemporary || Connection->SentTemporaries.FindItemIndex(Actor)==INDEX_NONE)
		&&  (Actor->bStatic || !Actor->GetClass()->GetDefaultActor()->bStatic))
		{
			// Create a new channel for this actor.
			UActorChannel* Channel = Connection->ActorChannels.FindRef( Actor );
			if( !Channel && Connection->PackageMap->ObjectToIndex(Actor->GetClass())!=INDEX_NONE )
			{
				// Check we haven't run out of actor channels.
				Channel = (UActorChannel*)Connection->CreateChannel( CHTYPE_Actor, 1 );
				check(Channel);
				Channel->SetChannelActor( Actor );
			}
			if( Channel )
			{
				// Send it out!
				check(!Channel->Closing);
				if( Channel->IsNetReady(0) )
				{
					Actor->bDemoRecording = 1;
#if !U2_RETAIL
					Actor->bNetDirty = 1;
#endif
					Actor->bClientDemoRecording = IsNetClient;
#if !U2_RETAIL
					UBOOL TornOff = 0;
#endif
					if(IsNetClient)
#if !U2_RETAIL
					{
						if( Actor->bTearOff && Actor->Role==ROLE_Authority && Actor->RemoteRole==ROLE_None )
						{
							TornOff = 1;
							Actor->RemoteRole = ROLE_SimulatedProxy;
						}
						else
#endif
						Exchange(Actor->RemoteRole, Actor->Role);
#if !U2_RETAIL
					}
#endif
					Channel->ReplicateActor();
					if(IsNetClient)
#if !U2_RETAIL
					{
						if( TornOff )
							Actor->RemoteRole = ROLE_None;
						else
#endif
						Exchange(Actor->RemoteRole, Actor->Role);
#if !U2_RETAIL
					}
#endif
					Actor->bDemoRecording = 0;
					Actor->bClientDemoRecording = 0;
				}
			}
		}
	}
	return 1;
	unguard;
}
// Stock 0x103b5a90.
INT ULevel::TickDemoPlayback( FLOAT DeltaSeconds )
{
	guard(ULevel::TickDemoPlayback);
	if
	(	GetLevelInfo()->LevelAction==LEVACT_Connecting 
	&&	DemoRecDriver->ServerConnection->State!=USOCK_Pending )
	{
		GetLevelInfo()->LevelAction = LEVACT_None;
		Engine->SetProgress( TEXT(""), TEXT(""), 0.0f );
	} 
#if U2_RETAIL
	if( DemoRecDriver->ServerConnection->State==USOCK_Closed )
#else
	if( DemoRecDriver->ServerConnection->State==USOCK_Closed && !DemoRecDriver->Loop )
#endif
	{
		// Demo stopped playing
		check(Engine->Client->Viewports.Num());
		Engine->SetClientTravel( Engine->Client->Viewports(0), TEXT("?entry"), 0, TRAVEL_Absolute );
	}
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Main level timer tick handler.
-----------------------------------------------------------------------------*/
UBOOL ULevel::IsPaused()
{
	guardSlow(ULevel::IsPaused);
	
	return ( GetLevelInfo()->Pauser && (TimeSeconds >= GetLevelInfo()->PauseDelay) );
	unguardSlow;
}

#if U2_RETAIL
// Stock 0x103b6db0: the level's counters of the frame, and the script's.
void ULevel::ClearStats()
{
	TraceCycles[3] = 0;
	TraceCycles[2] = 0;
	TraceCycles[1] = 0;
	TraceCycles[0] = 0;
	Temp3Cycles = 0;
	Temp2Cycles = 0;
	Temp1Cycles = 0;
	SeeCycles = 0;
	ScriptTickCycles = 0;
	PhysicsCycles = 0;
	PCNPCScriptCycles = 0;
	ParticleTickCycles = 0;
	NumRPC = 0;
	NumReps = 0;
	NumPV = 0;
	NumMoves = 0;
	NetTickCycles = 0;
	MoveCycles = 0;
	HearCycles = 0;
	GScriptEntryTag = 0;
	GScriptCycles = 0;
	FindPathCycles = 0;
	CanvasCycles = 0;
	AudioTickCycles = 0;
	AnimTickCycles = 0;
	ActorTickCycles = 0;
}

// Stock 0x103b6e60: the counters as milliseconds, each times Scale (NumMoves too); zeroed after unless bKeep.
FString ULevel::GetStats( INT bKeep, FLOAT Scale )
{
	guard(ULevel::GetStats);
	#define LEVEL_STAT_MS(Cycles) ((Cycles) * Scale * GSecondsPerCycle * 1000.0)
	FString Result = FString::Printf
	(
		TEXT("ActorTick=%04.1f Anim=%04.1f ScriptTick=%04.1f Script=%05.1f PCNPCScript=%05.1f Path=%04.1f Hear=%04.1f See=%04.1f Physics=%04.1f Audio=%04.1f Move=%04.1f (%d) Net=%04.1f Canvas=%04.1f T1=%04.1f T2=%04.1f T3=%04.1f"),
		LEVEL_STAT_MS(ActorTickCycles),
		LEVEL_STAT_MS(AnimTickCycles),
		LEVEL_STAT_MS(ScriptTickCycles),
		LEVEL_STAT_MS(GScriptCycles),
		LEVEL_STAT_MS(PCNPCScriptCycles),
		LEVEL_STAT_MS(FindPathCycles),
		LEVEL_STAT_MS(HearCycles),
		LEVEL_STAT_MS(SeeCycles),
		LEVEL_STAT_MS(PhysicsCycles),
		LEVEL_STAT_MS(AudioTickCycles),
		LEVEL_STAT_MS(MoveCycles),
		(INT)(NumMoves * Scale),
		LEVEL_STAT_MS(NetTickCycles),
		LEVEL_STAT_MS(CanvasCycles),
		LEVEL_STAT_MS(Temp1Cycles),
		LEVEL_STAT_MS(Temp2Cycles),
		LEVEL_STAT_MS(Temp3Cycles)
	);
	#undef LEVEL_STAT_MS
	if( !bKeep )
		ClearStats();
	GScriptEntryTag = 0;
	return Result;
	unguard;
}
#endif

#if 1 //NEW (mdf) randomize order in which controllers show themselves
void ULevel::ShowControllers()
{
	guard(ULevel::ShowControllers)

	// start in the controller list at a random offset
	INT NumControllers = 0;
	for ( AController* C=GetLevelInfo()->ControllerList; C; C=C->nextController )
		NumControllers++;

	INT StartOffset = appRandRange( 0, NumControllers );

	AController* StartController = GetLevelInfo()->ControllerList;
	for ( INT ii=0; ii<StartOffset; ii++ )
		StartController = StartController->nextController;

	for( INT ii=0; ii<NumControllers; ii++ )
	{
		if( StartController->Role==ROLE_Authority )
		{
			if( StartController->Pawn && !StartController->Pawn->bHidden )
			{
				//debugf( L"%0.3f calling ShowSelf #1", TimeSeconds );
				StartController->ShowSelf(); 
			}
		}
		StartController = StartController->nextController;
		if( !StartController )
			StartController = GetLevelInfo()->ControllerList; //wrap
	}

	unguard;
}
#endif

// Stock 0x10642000 (see ULevel::Tick).
#if U2_RETAIL
static INT GRetailDrawActorBounds = 0;
#endif

//
// Update the level after a variable amount of time, DeltaSeconds, has passed.
// All child actors are ticked after their owners have been ticked.
//
void ULevel::Tick( ELevelTick TickType, FLOAT DeltaSeconds )
{
	guard(ULevel::Tick);
	// Stock 0x103b5be0.
	ALevelInfo* Info = GetLevelInfo();

	FMemMark Mark(GMem);
	FMemMark EngineMark(GEngineMem);
	GInitRunaway();
	InTick=1;
#if !U2_RETAIL
	UBOOL RecordDemoFrame = 0;
	guard(UpdateDemo);
	if( DemoRecDriver )
	{
		RecordDemoFrame = DemoRecDriver->UpdateDemoTime( &DeltaSeconds );
		DemoRecDriver->TickDispatch( DeltaSeconds );

		// Fetch demo playback packets from demo file.
		if( DemoRecDriver->ServerConnection )
			TickDemoPlayback( DeltaSeconds );
	}
	unguard;
#endif

	// Update the net code and fetch all incoming packets.
	guard(UpdatePreNet);
	if( NetDriver )
	{
		NetDriver->TickDispatch( DeltaSeconds );
		if( NetDriver->ServerConnection )
			TickNetClient( DeltaSeconds );
	}
	unguard;

	// Fetch demo playback packets from demo file.
#if U2_RETAIL
	guard(UpdatePreDemoRec);
	if( DemoRecDriver )
	{
		DemoRecDriver->TickDispatch( DeltaSeconds );
		if( DemoRecDriver->ServerConnection )
			TickDemoPlayback( DeltaSeconds );
	}
	unguard;
#endif

	// Update collision.
	guard(UpdateCollision);
	if( Hash )
		Hash->Tick();
	unguard;

	// Update time.
	guard(UpdateTime);
#if !U2_RETAIL
	if( !GIsBenchmarking )
#endif
	DeltaSeconds *= Info->TimeDilation;
	if ( !IsPaused() )
		TimeSeconds += DeltaSeconds;
	Info->TimeSeconds = TimeSeconds;
	UpdateTime(Info);
	if( Info->bPlayersOnly )
		TickType = LEVELTICK_ViewportsOnly;
	unguard;

	// Clamp time between 1000 fps and 2.5 fps.
#if U2_RETAIL
	DeltaSeconds = Clamp(DeltaSeconds,Info->TimeDilation*0.001f,0.40f);

	// Draws the render bounds of the visible mesh actors while the flag is set (1: for one tick). Nothing in the
	// stock DLL sets the flag (0x10642000).
	if( GRetailDrawActorBounds )
	{
		for( INT iActor=iFirstDynamicActor; iActor<Actors.Num(); iActor++ )
		{
			AActor* Actor = Actors(iActor);
			if( Actor && !Actor->bDeleteMe && !Actor->bHidden && Actor->DrawType!=DT_None && (Actor->Mesh || Actor->StaticMesh) && Actor->GetPrimitive() )
			{
				FMatrix LocalToWorld = Actor->LocalToWorld();
				FBox Box = Actor->GetPrimitive()->GetRenderBoundingBox( Actor ).TransformBy( LocalToWorld );
				FLineManager::GetInstance()->AddFBox0( Box, FPlane(1,0,0,0) );
			}
		}
		if( GRetailDrawActorBounds==1 )
			GRetailDrawActorBounds = 0;
	}

	// If caller wants time update only, or we are paused, skip the rest.
	clock(ActorTickCycles);
#else
	DeltaSeconds = Clamp(DeltaSeconds,0.0005f,0.40f);

	// If caller wants time update only, or we are paused, skip the rest.
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles));
#endif
	if
	(	(TickType!=LEVELTICK_TimeOnly)
	&&	!IsPaused()
	&&	(!NetDriver || !NetDriver->ServerConnection || NetDriver->ServerConnection->State==USOCK_Open) )
	{
		// Tick all actors, owners before owned.
		guard(TickAllActors);
		NewlySpawned = NULL;
#if U2_RETAIL
		INT Updated  = 0;

		// Karma's step is not counted among the actors' time.
		unclock(ActorTickCycles);
		KTickLevelKarma(this, DeltaSeconds);
		clock(ActorTickCycles);

		clock(Temp1Cycles);
#else
		INT Updated  = 1;

#ifdef WITH_KARMA
        /* KTODO: Should we do this _after_ actor physics? */
        KTickLevelKarma(this, DeltaSeconds);
#endif
#endif
		for( INT iActor=iFirstDynamicActor; iActor<Actors.Num(); iActor++ )
			if( Actors( iActor ) && !Actors(iActor)->bDeleteMe )
				Updated += Actors( iActor )->Tick(DeltaSeconds,TickType);
#if U2_RETAIL
		unclock(Temp1Cycles);

		clock(Temp2Cycles);
#endif
		while( NewlySpawned && Updated )
		{
			FActorLink* Link = NewlySpawned;
			NewlySpawned     = NULL;
			Updated          = 0;
			for( Link; Link; Link=Link->Next )
				if( Link->Actor->bTicked!=(DWORD)Ticked && !Link->Actor->bDeleteMe )
					Updated += Link->Actor->Tick( DeltaSeconds, TickType );
		}
#if U2_RETAIL
		unclock(Temp2Cycles);

		if(KGData)
			KGData->bDoTick = 0;
#else
#ifdef WITH_KARMA
		if(KGData)
			KGData->bDoTick = 0;
#endif
		ShowControllers(); //NEW (mdf)
#endif
		unguard;
	}
	else if( IsPaused() )
	{
		// Absorb input if paused.
		guard(AbsorbedPaused);
#if !U2_RETAIL
		NewlySpawned = NULL;
		INT Updated  = 1;
#endif
		for( INT iActor=iFirstDynamicActor; iActor<Actors.Num(); iActor++ )
		{
			APlayerController* PC=Cast<APlayerController>(Actors(iActor));
#if U2_RETAIL
			if( PC && PC->Player )
#else
			if( PC && Cast<UViewport>(PC->Player) )
#endif
			{
				PC->Player->ReadInput( DeltaSeconds );
				PC->PlayerInput->eventPlayerInput( DeltaSeconds );
				for( TFieldIterator<UFloatProperty> It(PC->GetClass()); It; ++It )
					if( It->PropertyFlags & CPF_Input )
						*(FLOAT*)((BYTE*)PC + It->Offset) = 0.f;
#if !U2_RETAIL
				PC->bTicked = (DWORD)Ticked;
#endif
			}
#if U2_RETAIL
			else if( Actors(iActor) && Actors(iActor)->bAlwaysTick && !Actors(iActor)->bDeleteMe )
#else
			else if( Actors(iActor) )
			{
				if ( Actors(iActor)->bAlwaysTick && !Actors(iActor)->bDeleteMe )
#endif
				Actors(iActor)->Tick(DeltaSeconds,TickType);
#if !U2_RETAIL
				else
					Actors(iActor)->bTicked = (DWORD)Ticked;
			}
		}
		while( NewlySpawned && Updated )
		{
			FActorLink* Link = NewlySpawned;
			NewlySpawned     = NULL;
			Updated          = 0;
			for( Link; Link; Link=Link->Next )
				if( Link->Actor->bTicked!=(DWORD)Ticked && !Link->Actor->bDeleteMe )
				{
					if ( Link->Actor->bAlwaysTick )
						Updated += Link->Actor->Tick( DeltaSeconds, TickType );
					else
						Link->Actor->bTicked = (DWORD)Ticked;
				}
#endif
		}
		unguard;
	}
#if U2_RETAIL
	unclock(ActorTickCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles));
#endif

	// Update net server and flush networking.
	guard(UpdateNetServer);
	if( NetDriver )
	{
		if( !NetDriver->ServerConnection )
			TickNetServer( DeltaSeconds );
		NetDriver->TickFlush();
	}
	unguard;

	// Demo Recording.
	guard(UpdatePostDemoRec);
	if( DemoRecDriver )
	{
#if U2_RETAIL
		if( !DemoRecDriver->ServerConnection )
#else
		if( !DemoRecDriver->ServerConnection && RecordDemoFrame )
#endif
			TickDemoRecord( DeltaSeconds );
		DemoRecDriver->TickFlush();
#if U2_RETAIL
	}
	unguard;

	// The scripted lights (Legend).
	guard(TickScriptedLights);
	if( TickType!=LEVELTICK_TimeOnly )
	{
		TArray<AActor*>* Lights = GetLevelInfo()->GetList( FName(TEXT("ActorScriptedLight"),FNAME_Add) );
		if( Lights )
			for( INT i=0; i<Lights->Num(); i++ )
				CastChecked<AScriptedLight>( (*Lights)(i) )->SL_Tick( DeltaSeconds );
#endif
	}
	unguard;

	// Finish up.
	Ticked = !Ticked;
	InTick = 0;
	Mark.Pop();
	EngineMark.Pop();
#if !U2_RETAIL
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
#endif

	CleanupDestroyed( 0 );
#if !U2_RETAIL
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
#endif

	unguardf(( TEXT("(NetMode=%i)"), GetLevelInfo()->NetMode ));
}


// Stock 0x103b3cb0: the last test of AActor::IsNetRelevantFor, a virtual of its own in the retail game.
#if U2_RETAIL
UBOOL AActor::VisibleTo( FVector ViewLocation )
{
	return GetLevel()->Model->FastLineCheck( Location, ViewLocation );
}
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

