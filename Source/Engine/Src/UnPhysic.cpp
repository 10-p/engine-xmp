/*=============================================================================
	UnPhysic.cpp: Actor physics implementation

	Copyright 1997-2001 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Steven Polge 3/97
=============================================================================*/

#include "EnginePrivate.h"

void AActor::execSetPhysics( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AActor::execSetPhysics);

	P_GET_BYTE(NewPhysics);
	P_FINISH;

	setPhysics(NewPhysics);
	unguardSlow;
}

void AActor::execAutonomousPhysics( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AActor::execAutonomousPhysics);

	P_GET_FLOAT(DeltaSeconds);
	P_FINISH;

	// round acceleration to be consistent with replicated acceleration
	Acceleration.X = 0.1f * int(10 * Acceleration.X);
	Acceleration.Y = 0.1f * int(10 * Acceleration.Y);
	Acceleration.Z = 0.1f * int(10 * Acceleration.Z);

	// Perform physics.
	if( Physics!=PHYS_None )
		performPhysics( DeltaSeconds );
	unguardSlow;
}

//======================================================================================
// smooth movement (no real physics)

void AActor::execMoveSmooth( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AActor::execMoveSmooth);

	P_GET_VECTOR(Delta);
	P_FINISH;

	bJustTeleported = 0;
	int didHit = moveSmooth(Delta);

	*(DWORD*)Result = didHit;
	unguardexecSlow;
}

// Stock 0x103e0400.
UBOOL AActor::moveSmooth(FVector Delta)
{
	guard(AActor::moveSmooth);
#if !U2_RETAIL
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif

	FCheckResult Hit(1.f);
	UBOOL didHit = GetLevel()->MoveActor( this, Delta, Rotation, Hit );
	if (Hit.Time < 1.f)
	{
		FVector GravDir = FVector(0,0,-1);
		if (PhysicsVolume->Gravity.Z > 0)
			GravDir.Z = 1;
		FVector DesiredDir = Delta.SafeNormal();

		FLOAT UpDown = GravDir | DesiredDir;
		if ( (Abs(Hit.Normal.Z) < 0.2f) && (UpDown < 0.5f) && (UpDown > -0.2f) )
		{
			stepUp(GravDir, DesiredDir, Delta * (1.f - Hit.Time), Hit);
		}
		else
		{
			FVector Adjusted = (Delta - Hit.Normal * (Delta | Hit.Normal)) * (1.f - Hit.Time);
			if( (Delta | Adjusted) >= 0 )
			{
				FVector OldHitNormal = Hit.Normal;
				FVector DesiredDir = Delta.SafeNormal();
				GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
				if (Hit.Time < 1.f)
				{
#if U2_RETAIL
					SmoothHitWall(Hit);
#else
					SmoothHitWall(Hit.Normal, Hit.Actor);
#endif
					TwoWallAdjust(DesiredDir, Adjusted, Hit.Normal, OldHitNormal, Hit.Time);
					GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
				}
			}
		}
	}
#if !U2_RETAIL
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif
	return didHit;
	unguard;
}

// Stock 0x103e5d80.
#if U2_RETAIL
void AActor::SmoothHitWall( FCheckResult& Hit )
#else
void AActor::SmoothHitWall(FVector HitNormal, AActor *HitActor)
#endif
{
	guardSlow(AActor::SmoothHitWall);
#if U2_RETAIL
	eventHitWallEx( Hit );
#else
	eventHitWall(HitNormal, HitActor); 
#endif
	unguardSlow;
}

// Stock 0x103e5dc0.
#if U2_RETAIL
void APawn::SmoothHitWall( FCheckResult& Hit )
#else
void APawn::SmoothHitWall(FVector HitNormal, AActor *HitActor)
#endif
{
	guardSlow(APawn::SmoothHitWall);
	if ( Controller )
	{
		FVector Dir = (Controller->Destination - Location).SafeNormal();
		if ( Physics == PHYS_Walking )
		{
#if U2_RETAIL
			Hit.Normal.Z = 0;
#else
			HitNormal.Z = 0;
#endif
			Dir.Z = 0;
		}
#if U2_RETAIL
		if ( Controller->eventNotifyHitWall(Hit.Normal, Hit.Actor) )
#else
		if ( Controller->eventNotifyHitWall(HitNormal, HitActor) )
#endif
			return;
	}
#if U2_RETAIL
	eventHitWallEx( Hit );
#else
	eventHitWall(HitNormal, HitActor); 
#endif
	unguardSlow;
}

//======================================================================================

void AActor::FindBase()
{
	guard(AActor::findBase);

	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck( Hit, this, Location + FVector(0,0,-8), Location, TRACE_AllBlocking, GetCylinderExtent() );
	if (Base != Hit.Actor)
		SetBase(Hit.Actor,Hit.Normal);
	unguard;
}

// Stock 0x103e5e90. The three Karma functions are empty in the stock DLL (they are folded with another empty
// function there); which of Karma's glue functions each one is follows Epic's source of the time.
void AActor::setPhysics(BYTE NewPhysics, AActor *NewFloor, FVector NewFloorV)
{
	guard(AActor::setPhysics);
	if (Physics == NewPhysics)
		return;
#if !U2_RETAIL
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif

	if ( (Physics == PHYS_RootMotion)
		&& Mesh && Mesh->IsA(USkeletalMesh::StaticClass()) )
	{				
#if !U2_RETAIL
		if( Mesh && Mesh->IsA(USkeletalMesh::StaticClass()) )
#endif
		((USkeletalMeshInstance*)Mesh->MeshGetInstance(this))->LockRootMotion(0);
	}

#if U2_RETAIL
	BYTE OldPhysics = Physics;
#else
#ifdef WITH_KARMA
    BYTE OldPhysics = Physics;
#endif
#endif
	Physics = NewPhysics;

#if U2_RETAIL
	AKConstraint* con = Cast<AKConstraint>(this);

	// (Leaving PHYS_Karma, the stock code calls an empty function with the constraint or the actor, XMP's
	// KTermConstraintKarma / KTermActorDynamics; turning a constraint's on, another, XMP's KInitConstraintKarma.
	// The retail Karma glue has no bodies for them; the linker folded them with AActor::AddMyMarker.)

	// if we are turning on Karma, do it here.
	if( Physics == PHYS_Karma && con )
	{
		// A constraint without actors stays as it was.
		if( !con->KConstraintActor1 && !con->KConstraintActor2 )
		{
			Physics = OldPhysics;
			return;
		}
	}
#else
#ifdef WITH_KARMA
    // If the new physics isn't using Karma, but the old one was, shut it down.
    if(OldPhysics == PHYS_Karma)
    {
		AKConstraint* con = Cast<AKConstraint>(this);
        if(con)
            KTermConstraintKarma(con);
        else
            KTermActorDynamics(this);
    }
	else if(OldPhysics == PHYS_KarmaRagDoll)
		KTermActorKarma(this);

	// if we are turning on Karma, do it here.
	if(Physics == PHYS_Karma || Physics == PHYS_KarmaRagDoll)
    {
		KInitActorKarma(this);
    }
#endif
#endif

	if ( (Physics == PHYS_Walking) || (Physics == PHYS_None) || (Physics == PHYS_RootMotion) 
			|| (Physics == PHYS_Rotating) || (Physics == PHYS_Spider) )
	{	
		if ( NewFloor == NULL )
			FindBase();
		else if ( Base != NewFloor )
			SetBase(NewFloor,NewFloorV);

		if ( (Physics == PHYS_RootMotion)
			&& Mesh && Mesh->IsA(USkeletalMesh::StaticClass()) )
		{				
			((USkeletalMeshInstance*)Mesh->MeshGetInstance(this))->LockRootMotion(1);
		}
	}
	else if (Base != NULL)
		SetBase(NULL);

	if ( (Physics == PHYS_None) || (Physics == PHYS_Rotating) )
	{
		Velocity = FVector(0,0,0);
		Acceleration = FVector(0,0,0);
	}
	if ( PhysicsVolume )
		PhysicsVolume->eventPhysicsChangedFor(this);
#if !U2_RETAIL
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif

	unguard;
}

// Stock 0x103ea020.
void AMover::performPhysics(FLOAT DeltaSeconds)
{
	guard(AMover::performPhysics);

#if U2_RETAIL
	clock(XLevel->PhysicsCycles);
#else
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
	FVector OldVelocity = Velocity;
#endif

	// change position
	switch (Physics)
	{
		case PHYS_Projectile: physProjectile(DeltaSeconds, 0); break;
		case PHYS_Falling: physFalling(DeltaSeconds, 0); break;
#if !U2_RETAIL
		case PHYS_Rotating: break;
#endif
		case PHYS_MovingBrush: physMovingBrush(DeltaSeconds); break;
		case PHYS_Trailer: physTrailer(DeltaSeconds); break;
#if U2_RETAIL
		case PHYS_Karma: physKarma(DeltaSeconds); break;
		case PHYS_KarmaRagDoll: physKarmaRagDoll(DeltaSeconds); break;
#else
#ifdef WITH_KARMA
        case PHYS_Karma: physKarma(DeltaSeconds); break;
        case PHYS_KarmaRagDoll: physKarmaRagDoll(DeltaSeconds); break;
#endif
#endif
	}

	// rotate
#if U2_RETAIL
	if ( !RotationRate.IsZero() && !bInterpolating ) 
#else
	if ( bOnlyDirtyReplication && (Physics != PHYS_Rotating) && (Physics != PHYS_MovingBrush) && (Physics != PHYS_None) )
		bNetDirty = true;

	// rotate
	if ( !RotationRate.IsZero() && !bInterpolating && ((Physics != PHYS_Rotating) || !bNoAIRelevance || (Level->TimeSeconds - LastRenderTime < 2.f)) ) 
#endif
		physicsRotation(DeltaSeconds);

	// follow what the mover is mounted to (Legend)
#if U2_RETAIL
	if ( MountParentActor )
		physicsMounting();
#endif

	// allow touched actors to impact physics
	if ( PendingTouch )
	{
		PendingTouch->eventPostTouch(this);
		AActor *OldTouch = PendingTouch;
		PendingTouch = PendingTouch->PendingTouch;
		OldTouch->PendingTouch = NULL;
	}

#if U2_RETAIL
	unclock(XLevel->PhysicsCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif
	unguard;
}

// Stock 0x103ea1d0.
void AActor::performPhysics(FLOAT DeltaSeconds)
{
	guard(AActor::performPhysics);

#if U2_RETAIL
	clock(XLevel->PhysicsCycles);
#else
	if ( (Physics == PHYS_Rotating) && !bInterpolating && (Level->TimeSeconds - LastRenderTime > 1.f) )
		return;
	//FLOAT OldClock = GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles);
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));

	FVector OldVelocity = Velocity;
#endif

	// change position
	switch (Physics)
	{
		case PHYS_Projectile: physProjectile(DeltaSeconds, 0); break;
		case PHYS_Falling: physFalling(DeltaSeconds, 0); break;
#if !U2_RETAIL
		case PHYS_Rotating: break;
#endif
		case PHYS_Trailer: physTrailer(DeltaSeconds); break;
		case PHYS_RootMotion: physRootMotion(DeltaSeconds); break;
#if U2_RETAIL
		case PHYS_Swinging: physSwinging(DeltaSeconds); break;
		case PHYS_Karma: physKarma(DeltaSeconds); break;
		case PHYS_KarmaRagDoll: physKarmaRagDoll(DeltaSeconds); break;
#else
#ifdef WITH_KARMA
        case PHYS_Karma: physKarma(DeltaSeconds); break;
        case PHYS_KarmaRagDoll: physKarmaRagDoll(DeltaSeconds); break;
#endif
#endif
	}

	// rotate: the ambient rotation (Legend) takes the place of the ordinary one
#if U2_RETAIL
	if ( !AmbientRotationRate.IsZero() )
		performAmbientRotation(DeltaSeconds);
	if ( AmbientRotationRate.IsZero() && !RotationRate.IsZero() && !bInterpolating ) 
#else
	if ( !RotationRate.IsZero() && !bInterpolating ) 
#endif
		physicsRotation(DeltaSeconds);

	// follow what the actor is mounted to (Legend)
#if U2_RETAIL
	if ( MountParentActor )
		physicsMounting();
#endif

	// allow touched actors to impact physics
	if ( PendingTouch )
	{
		PendingTouch->eventPostTouch(this);
		AActor *OldTouch = PendingTouch;
		PendingTouch = PendingTouch->PendingTouch;
		OldTouch->PendingTouch = NULL;
	}

#if U2_RETAIL
	unclock(XLevel->PhysicsCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif
	unguard;
}

// Stock 0x103eb3d0.
void APawn::performPhysics(FLOAT DeltaSeconds)
{
	guard(APawn::performPhysics);

#if U2_RETAIL
	clock(XLevel->PhysicsCycles);

	if ( bCollideWorld )
#else
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));

	if ( (Location.Z < ((Region.Zone->bSoftKillZ && (Physics != PHYS_Walking)) ? Region.Zone->KillZ - 2500.f : Region.Zone->KillZ)) && (Controller || (Region.Zone->KillZType != KILLZ_Suicide)) )
#endif
	{
#if U2_RETAIL
		if ( Location.Z < Region.Zone->MinZ )
#else
		eventFellOutOfWorld(Region.Zone->KillZType);
		if ( bDeleteMe )
#endif
		{
#if U2_RETAIL
			eventFellOutOfWorld();
			if ( bDeleteMe )
				return;		// (the stock code leaves the counter running here)
		}
		if ( bCollideWorld && (Region.ZoneNumber == 0) )
		{
			// not in valid spot
			if ( !Controller || !Controller->bIsPlayer )
			{
				if ( !bCanFallOutOfWorld )
					debugf( NAME_Warning, TEXT("%s fell out of the world at %f %f %f!"), GetFullName(), Location.X, Location.Y, Location.Z );
				eventFellOutOfWorld();
			}
			unclock(XLevel->PhysicsCycles);
#else
			unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif
			return;
		}
	}

#if U2_RETAIL
	if ( !AmbientRotationRate.IsZero() )
		performAmbientRotation(DeltaSeconds);
#else
	if ( bCollideWorld && (Region.ZoneNumber == 0) && !bIgnoreOutOfWorld )
	{
		// not in valid spot
		debugf( TEXT("%s fell out of the world!"), GetName());
		eventFellOutOfWorld(KILLZ_None);
		unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
		return;
	}
#endif

	FVector OldVelocity = Velocity;
	OldZ = Location.Z;	// used for eyeheight smoothing

	// The stance the navigation asks for comes before the one the pawn wants, for UncrouchTime (Legend).
#if U2_RETAIL
	if ( NavigationStance == 0 )
#else
	if ( bWantsToCrouch && bCanCrouch ) 
#endif
	{
#if U2_RETAIL
		if ( Stance != DesiredStance )
			AttemptStanceChange( DesiredStance, 0 );
	}
	else
#else
		if ( !bIsCrouched )
			Crouch();
		else if ( bTryToUncrouch )
#endif
	{
#if U2_RETAIL
		if ( Stance != NavigationStance )
			AttemptStanceChange( NavigationStance, 0 );
#endif
		UncrouchTime -= DeltaSeconds;
		if ( UncrouchTime <= 0.f )
#if U2_RETAIL
			NavigationStance = 0;
#else
			{
				bWantsToCrouch = false;
				bTryToUncrouch = false;
			}
		}
#endif
	}

	// change position
	startNewPhysics(DeltaSeconds,0);

	bSimulateGravity = ( (Physics == PHYS_Falling) || (Physics == PHYS_Walking) );
#if !U2_RETAIL
	if ( bIsCrouched && !bWantsToCrouch )
	{
		// uncrouch if bWantsToCrouch==false
		UnCrouch();
	}
#endif

	if( Controller )
	{
#if U2_RETAIL
		if ( (Stance != DesiredStance) && (Physics != PHYS_None) && (Health > 0) )
			AttemptStanceChange( DesiredStance, 0 );
#endif

		Controller->MoveTimer -= DeltaSeconds;
#if U2_RETAIL
		if ( !bInterpolating )
#else
		if ( !bInterpolating && Physics != PHYS_Karma && Physics != PHYS_KarmaRagDoll)
#endif
		{
			// rotate
#if U2_RETAIL
			if ( AmbientRotationRate.IsZero()
				&& (bCrawler || (Rotation != DesiredRotation) || (RotationRate.Roll > 0) || IsHumanControlled()) ) 
#else
			if ( bCrawler || (Rotation != DesiredRotation) || (RotationRate.Roll > 0) || IsHumanControlled() ) 
#endif
				physicsRotation(DeltaSeconds, OldVelocity);

			// whether the pawn is turning, and which way (Legend)
#if U2_RETAIL
			if ( (FLOAT)Rotation.Yaw - OldRotYaw > 32768.f )
				OldRotYaw += 65536.f;
			else if ( OldRotYaw - (FLOAT)Rotation.Yaw > 32768.f )
				OldRotYaw -= 65536.f;
			bIsTurning = ( Abs((FLOAT)Rotation.Yaw - OldRotYaw) / DeltaSeconds > MinIsTurningRate );
			bTurningLeft = ( (FLOAT)Rotation.Yaw < OldRotYaw );
			OldRotYaw = (FLOAT)(Rotation.Yaw & 65535);
#endif
		}
	}

	OldAcceleration = Acceleration;
	AvgPhysicsTime = 0.8f * AvgPhysicsTime + 0.2f * DeltaSeconds;

	if ( PendingTouch )
	{
		PendingTouch->eventPostTouch(this);
		if ( PendingTouch )
		{
			AActor *OldTouch = PendingTouch;
			PendingTouch = PendingTouch->PendingTouch;
			OldTouch->PendingTouch = NULL;
		}
	}

#if U2_RETAIL
	unclock(XLevel->PhysicsCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));
#endif
	unguard;
}

// Stock 0x103ea3e0.
void APawn::startNewPhysics(FLOAT deltaTime, INT Iterations)
{
#if U2_RETAIL
	if ( deltaTime < 0.0003f )
#else
	if ( (deltaTime < 0.0003f) || (Iterations > 7) )
#endif
		return;
	switch (Physics)
	{
		case PHYS_Walking: physWalking(deltaTime, Iterations); break;
		case PHYS_Falling: physFalling(deltaTime, Iterations); break;
		case PHYS_Flying: physFlying(deltaTime, Iterations); break;
		case PHYS_Swimming: physSwimming(deltaTime, Iterations); break;
		case PHYS_Spider: physSpider(deltaTime, Iterations); break;
		case PHYS_Ladder: physLadder(deltaTime, Iterations); break;
		case PHYS_RootMotion: physRootMotion(deltaTime); break;
#if U2_RETAIL
		case PHYS_Swinging: physSwinging(deltaTime); break;
		case PHYS_Karma: physKarma(deltaTime); break;
		case PHYS_KarmaRagDoll: physKarmaRagDoll(deltaTime); break;
#else
#ifdef WITH_KARMA
        case PHYS_Karma: physKarma(deltaTime); break;
        case PHYS_KarmaRagDoll: physKarmaRagDoll(deltaTime); break;
#endif
#endif
	}
}

int AActor::fixedTurn(int current, int desired, int deltaRate)
{
	guard(AActor::fixedTurn);

	if (deltaRate == 0)
		return (current & 65535);

	int result = current & 65535;
	current = result;
	desired = desired & 65535;

	if (bFixedRotationDir)
	{
		if (bRotateToDesired)
		{
			if (deltaRate > 0)
			{
				if (current > desired)
					desired += 65536;
				result += Min(deltaRate, desired - current);
			}
			else 
			{
				if (current < desired)
					current += 65536;
				result += ::Max(deltaRate, desired - current);
			}
		}
		else
			result += deltaRate;
	}
	else if (bRotateToDesired)
	{
		if (current > desired)
		{
			if (current - desired < 32768)
				result -= Min((current - desired), Abs(deltaRate));
			else
				result += Min((desired + 65536 - current), Abs(deltaRate));
		}
		else
		{
			if (desired - current < 32768)
				result += Min((desired - current), Abs(deltaRate));
			else
				result -= Min((current + 65536 - desired), Abs(deltaRate));
		}
	}
	return (result & 65535);
	unguard;
}

/* FindSlopeRotation()
return a rotation that will leave actor pointed in desired direction, and placed snugly against its floor
*/
FRotator AActor::FindSlopeRotation(FVector FloorNormal, FRotator NewRotation)
{
	guard(AActor::FindSlopeRotation);

	if ( (FloorNormal.Z < 0.95) && !FloorNormal.IsNearlyZero() ) 
	{
		FRotator TempRot = NewRotation;
		// allow yawing, but pitch and roll fixed based on wall
		TempRot.Pitch = 0;
		FVector YawDir = TempRot.Vector();
		FVector PitchDir = YawDir - FloorNormal * (YawDir | FloorNormal);
		TempRot = PitchDir.Rotation();
		NewRotation.Pitch = TempRot.Pitch;
		FVector RollDir = PitchDir ^ FloorNormal;
		TempRot = RollDir.Rotation();
		NewRotation.Roll = TempRot.Pitch;
	}
	else
		return FRotator(0,NewRotation.Yaw, 0);

	return NewRotation;
	unguard;
}

FRotator APawn::FindSlopeRotation(FVector FloorNormal, FRotator NewRotation)
{
	guard(APawn::FindSlopeRotation);

	if ( (Physics == PHYS_Spider) && Controller )
	{
		FCoords Coords( FVector(0,0,0), Controller->ViewY ^ Floor, Controller->ViewY, Floor );
		return Coords.OrthoRotation();
	}
	else
		return Super::FindSlopeRotation(FloorNormal,NewRotation);
	unguard;
}

void APawn::physicsRotation(FLOAT deltaTime, FVector OldVelocity)
{
	guard(APawn::physicsRotation);
	// Stock 0x103e0b50.

	// Accumulate a desired new rotation.
	FRotator NewRotation = Rotation;	

	// A walking pawn that cannot strafe faces the way it moves (Legend).
#if U2_RETAIL
	if ( !bCanStrafe && (Physics == PHYS_Walking) && !Acceleration.IsZero() && (Velocity.Size2D() > GroundSpeed * 0.1) )
		DesiredRotation = Velocity.Rotation();
#endif

	INT bPhysOnFloor = (Physics == PHYS_Walking) || (Physics == PHYS_RootMotion);
	bFixedRotationDir = 0;
	INT deltaYaw = 0;

	if ( IsHumanControlled() )
	{
		bRotateToDesired = Controller->bRotateToDesired;
		if ( bRotateToDesired )
		{
			// auto-rotate player to DesiredRotation (for auto-aiming)
			APlayerController *C = Cast<APlayerController>(Controller);
			deltaYaw = appRound(2 * C->EnemyTurnSpeed * deltaTime);
			DesiredRotation.Pitch = Controller->DesiredRotation.Pitch;
			DesiredRotation.Yaw = Controller->DesiredRotation.Yaw;
		}
	}
	else
	{
		bRotateToDesired = (Controller != NULL); //Pawns always have a "desired" rotation
#if U2_RETAIL
		INT YawRate = 0;
		if ( bRotateToDesired )
#else
		if ( bRotateToDesired && Controller->Enemy && (Controller->Focus == Controller->Enemy) )
#endif
		{
#if U2_RETAIL
			APawn* Enemy = Controller->ControllerEnemy;
			if ( !Enemy || (Controller->Focus != Enemy) )
				YawRate = RotationRate.Yaw;
			else if ( Controller->bEnemyAcquired && (Enemy->Visibility > 1) )
				YawRate = RotationRateYawEnemySeen;
#else
			if ( Controller->bEnemyAcquired && (Controller->Enemy->Visibility > 1) )
				deltaYaw = appRound(::Max(RotationRate.Yaw, Controller->RotationRate.Yaw) * deltaTime);
#endif
			else
#if U2_RETAIL
			{
				YawRate = RotationRateYawEnemy;
#else
				deltaYaw = appRound(Controller->AcquisitionYawRate * deltaTime);
#endif
				INT YawDiff = Abs((Rotation.Yaw & 65535) - DesiredRotation.Yaw);
				if ( (YawDiff < 2048) || (YawDiff > 63287) )
					Controller->bEnemyAcquired = true;
			}

			// Turn faster the further there is to turn (Legend).
#if U2_RETAIL
			if ( (bScaleRotationRates && !Controller->ControllerEnemy) || (bScaleRotationRatesEnemy && Controller->ControllerEnemy) )
			{
				if ( Abs((DesiredRotation.Yaw & 65535) - PreviousDesiredRotationYaw) > 100 )
#else
		else
#endif
				{
					INT YawDiff = Abs((Rotation.Yaw & 65535) - DesiredRotation.Yaw);
					if ( YawDiff > 32768 )
#if U2_RETAIL
						YawDiff = 65536 - YawDiff;
					PreviousDesiredRotationYaw = DesiredRotation.Yaw;
					YawRateMultiplier = YawDiff * (1.f/8192.f);
#else
				YawDiff -= 32768;
			deltaYaw = Clamp(2*YawDiff, RotationRate.Yaw, 2*RotationRate.Yaw);
			deltaYaw = appRound(deltaYaw * deltaTime);
#endif
				}
#if U2_RETAIL
			}
			else
				YawRateMultiplier = 1.f;
		}
		deltaYaw = appRound(YawRate * YawRateMultiplier * deltaTime);
#endif
	}

	if ( (Physics == PHYS_Ladder) && OnLadder )
	{
		// must face ladder
		NewRotation = OnLadder->WallDir;
	}
	else if ( bRotateToDesired )
	{
		//YAW 
		if ( DesiredRotation.Yaw != NewRotation.Yaw )
			NewRotation.Yaw = fixedTurn(NewRotation.Yaw, DesiredRotation.Yaw, deltaYaw);

		// PITCH
#if U2_RETAIL
		if ( bPhysOnFloor || (Physics == PHYS_Falling) )
#else
		if ( !bRollToDesired && (bPhysOnFloor || (Physics == PHYS_Falling)) )
#endif
			DesiredRotation.Pitch = 0;
		if ( (!bCrawler || !bPhysOnFloor) && (DesiredRotation.Pitch != NewRotation.Pitch) )
			NewRotation.Pitch = fixedTurn(NewRotation.Pitch, DesiredRotation.Pitch, deltaYaw);

		if ( Controller->bRotateToDesired )
		{
			Controller->Rotation.Yaw = NewRotation.Yaw;
			Controller->Rotation.Pitch = fixedTurn(Controller->Rotation.Pitch, Controller->DesiredRotation.Pitch,deltaYaw);
		}
	}

	//ROLL
#if U2_RETAIL
	if ( bCrawler  )
#else
	if ( bRollToDesired )
	{
		if ( DesiredRotation.Roll != NewRotation.Roll )
			NewRotation.Roll = fixedTurn(NewRotation.Roll, DesiredRotation.Roll, deltaYaw);
	}
	else if ( bCrawler  )
#endif

	{
		if ( !bPhysOnFloor )
		{
			// Straighten out
			INT deltaYaw = (INT) (RotationRate.Yaw * deltaTime);
			NewRotation.Pitch = fixedTurn(NewRotation.Pitch, 0, deltaYaw);
			NewRotation.Roll = fixedTurn(NewRotation.Roll, 0, deltaYaw);
		}
		else
			NewRotation = FindSlopeRotation(Floor,NewRotation);
	}
	else if ( RotationRate.Roll > 0 )
	{
#if !U2_RETAIL	// (stock 0x103e0f65, compared: the roll is not wrapped to 0..65535 nor clamped to the rate first - a
				// roll of 65536 stays 65536, as the stock saves show)
		NewRotation.Roll = NewRotation.Roll & 65535;
		if ( NewRotation.Roll < 32768 )
		{
			if ( NewRotation.Roll > RotationRate.Roll )
				NewRotation.Roll = RotationRate.Roll;
		}
		else if ( NewRotation.Roll < 65536 - RotationRate.Roll )
			NewRotation.Roll = 65536 - RotationRate.Roll;
#endif
		//pawns roll based on physics
		if ( (Physics == PHYS_Walking) && (Velocity.SizeSquared() < 40000.f) )
		{
			FLOAT SmoothRoll = Min(1.f, 8.f * deltaTime);
			if (NewRotation.Roll < 32768)
				NewRotation.Roll = (INT) (NewRotation.Roll * (1 - SmoothRoll));
			else
				NewRotation.Roll = (INT) (NewRotation.Roll + (65536 - NewRotation.Roll) * SmoothRoll);
		}
		else
		{
			FVector RealAcceleration = (Velocity - OldVelocity)/deltaTime;
			if (RealAcceleration.SizeSquared() > 10000.f) 
			{
				FLOAT MaxRoll = 28000.f;
				if ( Physics == PHYS_Walking )
					MaxRoll = 4096.f;
				NewRotation.Roll = 0;

				RealAcceleration = RealAcceleration.TransformVectorBy(GMath.UnitCoords/NewRotation); //y component will affect roll

#if U2_RETAIL	// (stock 0x103e108b: Y / AccelRate * MaxRoll, in that order)
				if (RealAcceleration.Y > 0)
					NewRotation.Roll = Min(RotationRate.Roll, (int)(RealAcceleration.Y / AccelRate * MaxRoll));
				else
					NewRotation.Roll = ::Max(65536 - RotationRate.Roll, (int)(RealAcceleration.Y / AccelRate * MaxRoll + 65536.f));
#else
				if (RealAcceleration.Y > 0)
					NewRotation.Roll = Min(RotationRate.Roll, (int)(RealAcceleration.Y * MaxRoll/AccelRate));
				else
					NewRotation.Roll = ::Max(65536 - RotationRate.Roll, (int)(65536.f + RealAcceleration.Y * MaxRoll/AccelRate));
#endif

				//smoothly change rotation
				Rotation.Roll = Rotation.Roll & 65535;
				if (NewRotation.Roll > 32768)
				{
					if (Rotation.Roll < 32768)
						Rotation.Roll += 65536;
				}
				else if (Rotation.Roll > 32768)
					Rotation.Roll -= 65536;
	
				FLOAT SmoothRoll = Min(1.f, 5.f * deltaTime);
				NewRotation.Roll = (INT) (NewRotation.Roll * SmoothRoll + Rotation.Roll * (1 - SmoothRoll));
			}
			else
			{
				FLOAT SmoothRoll = Min(1.f, 8.f * deltaTime);
				if (NewRotation.Roll < 32768)
					NewRotation.Roll = (INT) (NewRotation.Roll * (1 - SmoothRoll));
				else
					NewRotation.Roll = (INT) (NewRotation.Roll + (65536 - NewRotation.Roll) * SmoothRoll);
			}
		}
	}
	else
		NewRotation.Roll = 0;

	// Set the new rotation.
	if( NewRotation != Rotation )
	{
		FCheckResult Hit(1.f);
		GetLevel()->MoveActor( this, FVector(0,0,0), NewRotation, Hit );
	}
	unguard;
}

void AActor::physicsRotation(FLOAT deltaTime)
{
	guard(AActor::physicsRotation);
	
	if ( (!bRotateToDesired && !bFixedRotationDir)
		|| (bRotateToDesired && (Rotation == DesiredRotation)) )
		return;

	// Accumulate a desired new rotation.
	FRotator NewRotation = Rotation;	
	FRotator deltaRotation = RotationRate * deltaTime;

	//YAW
	if ( (deltaRotation.Yaw != 0) && (!bRotateToDesired || (DesiredRotation.Yaw != NewRotation.Yaw)) )
		NewRotation.Yaw = fixedTurn(NewRotation.Yaw, DesiredRotation.Yaw, deltaRotation.Yaw);
	//PITCH
	if ( (deltaRotation.Pitch != 0) && (!bRotateToDesired || (DesiredRotation.Pitch != NewRotation.Pitch)) )
		NewRotation.Pitch = fixedTurn(NewRotation.Pitch, DesiredRotation.Pitch, deltaRotation.Pitch);
	//ROLL
	if ( (deltaRotation.Roll != 0) && (!bRotateToDesired || (DesiredRotation.Roll != NewRotation.Roll)) )
		NewRotation.Roll = fixedTurn(NewRotation.Roll, DesiredRotation.Roll, deltaRotation.Roll);	

	// Set the new rotation.
	if( NewRotation != Rotation )
	{
		FCheckResult Hit(1.f);
		GetLevel()->MoveActor( this, FVector(0,0,0), NewRotation, Hit );
	}

	if ( bRotateToDesired && (Rotation == DesiredRotation) )
		eventEndedRotation(); //tell thing rotation ended

	unguard;
}

/*====================================================================================
physWalking()
*/
// if AI controlled, check for fall by doing trace forward
// try to find reasonable walk along ledge

FVector APawn::CheckForLedges(FVector AccelDir, FVector Delta, FVector GravDir, int &bCheckedFall, int &bMustJump )
{
	guard(APawn::CheckForLedges)

	FCheckResult Hit(1.f);
	if ( !Base )
	{
		GetLevel()->SingleLineCheck(Hit, this, Location - FVector(0.f,0.f,4.f), Location, TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
		if ( Hit.Time == 1.f )
		{
			bMustJump = true;
			return Delta;
		}
	}

#if U2_RETAIL
	FVector ForwardCheck = AccelDir * 0.5f * CollisionRadius;	// (stock 0x103e16c0)
#else
	FVector ForwardCheck = AccelDir*CollisionRadius;
#endif

	// check if clear in front
	FVector Destn = Location + Delta + ForwardCheck;
	GetLevel()->SingleLineCheck(Hit, this, Destn, Location, TRACE_AllBlocking|TRACE_StopAtFirstHit);
	if (Hit.Time != 1.f)
		return Delta;

		// clear in front - see if there is footing at walk destination
		FLOAT DesiredDist = Delta.Size();
		// check down enough to catch either step or slope
#if U2_RETAIL
		FLOAT TestDown = 4.f + CollisionHeight + ::Max( MaxStepHeight, CollisionRadius + DesiredDist);
#else
		FLOAT TestDown = 4.f + CollisionHeight + ::Max( (float)UCONST_MAXSTEPHEIGHT, CollisionRadius + DesiredDist);
#endif
		// try a point trace
		GetLevel()->SingleLineCheck(Hit, this, Destn + TestDown * GravDir, Destn , TRACE_AllBlocking);
#if !U2_RETAIL
		if ( !bAvoidLedges )
#endif
		// if point trace hit nothing, or hit a steep slope, or below a normal step down, do a trace with extent
		Destn = Location + Delta;
		if ( (Hit.Time == 1.f) || (Hit.Normal.Z < UCONST_MINFLOORZ)
#if U2_RETAIL
		|| ((Hit.Time * TestDown > CollisionHeight + 4.f + Min<FLOAT>(MaxStepHeight,appSqrt(1 - Hit.Normal.Z * Hit.Normal.Z) * (CollisionRadius + DesiredDist)/Hit.Normal.Z))) )
#else
		|| ((Hit.Time * TestDown > CollisionHeight + 4.f + Min<FLOAT>(UCONST_MAXSTEPHEIGHT,appSqrt(1 - Hit.Normal.Z * Hit.Normal.Z) * (CollisionRadius + DesiredDist)/Hit.Normal.Z))) )
#endif
				{
				GetLevel()->SingleLineCheck(Hit, this, Destn, Location, TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
		if ( Hit.Time != 1.f )
			return Delta;
#if U2_RETAIL
		GetLevel()->SingleLineCheck(Hit, this, Destn + GravDir * (MaxStepHeight + 4.f), Destn , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#else
		GetLevel()->SingleLineCheck(Hit, this, Destn + GravDir * (UCONST_MAXSTEPHEIGHT + 4.f), Destn , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#endif
			}
	if ( (Hit.Time == 1.f) || (Hit.Normal.Z < UCONST_MINFLOORZ) )
				{
		// We have a ledge!
		if ( Controller && Controller->StopAtLedge() )
			return FVector(0.f,0.f,0.f);

		// check which direction ledge goes
		FVector DesiredDir = Destn - Location;
		DesiredDir = DesiredDir.SafeNormal();
		FVector SideDir(DesiredDir.Y, -1.f * DesiredDir.X, 0.f);
		
		// try left
		FVector LeftSide = Destn + DesiredDist * SideDir;
		GetLevel()->SingleLineCheck(Hit, this, LeftSide, Destn, TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
					if (Hit.Time == 1.f)
					{
#if U2_RETAIL
			GetLevel()->SingleLineCheck(Hit, this, LeftSide + GravDir * (MaxStepHeight + 4.f), LeftSide , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#else
			GetLevel()->SingleLineCheck(Hit, this, LeftSide + GravDir * (UCONST_MAXSTEPHEIGHT + 4.f), LeftSide , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#endif
			if ( (Hit.Time < 1.f) && (Hit.Normal.Z >= UCONST_MINFLOORZ) )
			{
				// go left
				FVector NewDir = (LeftSide - Location).SafeNormal();
				return NewDir * DesiredDist;
				}
			}

		// try right
		FVector RightSide = Destn - DesiredDist * SideDir;
		GetLevel()->SingleLineCheck(Hit, this, RightSide, Destn, TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
					if ( Hit.Time == 1.f )
					{
#if U2_RETAIL
			GetLevel()->SingleLineCheck(Hit, this, RightSide + GravDir * (MaxStepHeight + 4.f), RightSide , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#else
			GetLevel()->SingleLineCheck(Hit, this, RightSide + GravDir * (UCONST_MAXSTEPHEIGHT + 4.f), RightSide , TRACE_AllBlocking|TRACE_StopAtFirstHit, GetCylinderExtent());
#endif
			if ( (Hit.Time < 1.f) && (Hit.Normal.Z >= UCONST_MINFLOORZ) )
						{
				// go left
				FVector NewDir = (RightSide - Location).SafeNormal();
				return NewDir * DesiredDist;
					}
				}

		// no available direction, so try to jump
		if ( !bCheckedFall && Controller && Controller->IsProbing(NAME_MayFall) )
					{
			bCheckedFall = 1;
			Controller->eventMayFall();
			bMustJump = bCanJump;
		}
	}
	return Delta;
	unguard;
}

// Stock 0x1074dcfc: draws the moves of walking pawns while set (nothing in the stock DLL sets it).
#if U2_RETAIL
static INT GRetailDrawMoves = 0;
#endif

// Stock 0x103e6120.
#if !U2_RETAIL
// (CE Engine.dll 0x1047c590) Without a controller the pawn stops once its animation has finished.
#endif
void APawn::physWalking(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physWalking);

	if ( !Controller )
#if !U2_RETAIL
	{
		if ( !IsAnimating(0) )
		{
			Velocity = FVector(0.f,0.f,0.f);
			Acceleration = FVector(0.f,0.f,0.f);
		}
#endif
		return;
#if !U2_RETAIL
	}
#endif

	//bound acceleration
	Velocity.Z = 0.f;
	Acceleration.Z = 0.f;
	FVector AccelDir = Acceleration.IsZero() ? Acceleration : Acceleration.SafeNormal();
	calcVelocity(AccelDir, deltaTime, GroundSpeed, PhysicsVolume->GroundFriction, 0, 1, 0);   
	
	FVector DesiredMove = Velocity;
	// Add effect of velocity zone
	// Rather than constant velocity, hacked to make sure that velocity being clamped when walking doesn't 
	// cause the zone velocity to have too much of an effect at fast frame rates

	if ( (PhysicsVolume->ZoneVelocity.SizeSquared() > 0)
#if U2_RETAIL
		&& (IsHumanControlled() || (PhysicsVolume->ZoneVelocity.SizeSquared() > 90000.f)) )
#else
		&& (IsHumanControlled() || (PhysicsVolume->ZoneVelocity.SizeSquared() > 10000.f)) )
#endif
		DesiredMove = DesiredMove + PhysicsVolume->ZoneVelocity * 25 * deltaTime;

	DesiredMove.Z = 0.f;
	//Perform the move
	FVector GravDir = (PhysicsVolume->Gravity.Z > 0) ? FVector(0.f,0.f,1.f) : FVector(0.f,0.f,-1.f);
#if U2_RETAIL
	FVector Down = GravDir * (MaxStepHeight + 2.f);
#else
	FVector Down = GravDir * (UCONST_MAXSTEPHEIGHT + 2.f);
#endif
	FCheckResult Hit(1.f);
	FVector OldLocation = Location;
#if !U2_RETAIL
	FVector OldFloor = Floor;
	AActor *OldBase = Base;
#endif
	bJustTeleported = 0;
	INT bCheckedFall = 0;
	INT bMustJump = 0;

	FLOAT remainingTime = deltaTime;
	while ( (remainingTime > 0.f) && (Iterations < 8) && Controller )
	{
		Iterations++;
		// subdivide moves to be no longer than 0.05 seconds; an AI pawn's move stays whole while it is shorter
		// than its radius and its step height (Legend)
#if U2_RETAIL
		FLOAT timeTick = remainingTime;
		if ( remainingTime > 0.05f )
		{
#if U2_RETAIL
			// (Stock: both squares stored as floats; the move's squared length unrounded.)
			if ( IsHumanControlled()
				|| ((DOUBLE)DesiredMove.SizeSquared() * remainingTime * remainingTime
					> ::Max( appStoredFloat((DOUBLE)CollisionRadius*CollisionRadius), appStoredFloat((DOUBLE)MaxStepHeight*MaxStepHeight) )) )
#else
			if ( IsHumanControlled()
				|| (DesiredMove.SizeSquared() * remainingTime * remainingTime > ::Max(CollisionRadius*CollisionRadius, MaxStepHeight*MaxStepHeight)) )
#endif
				timeTick = Min(0.05f, remainingTime * 0.5f);
		}
#else
		FLOAT timeTick = (remainingTime > 0.05f) ? Min(0.05f, remainingTime * 0.5f) : remainingTime;
#endif
		remainingTime -= timeTick;
		FVector Delta = timeTick * DesiredMove;
		FVector subLoc = Location;

		if ( Delta.IsNearlyZero() )
			remainingTime = 0.f;
		else
		{
			// if AI controlled or walking player, avoid falls
			if ( Controller && Controller->WantsLedgeCheck() ) 
			{
#if !U2_RETAIL
				FVector subMove = Delta;
#endif
				Delta = CheckForLedges(AccelDir, Delta, GravDir, bCheckedFall, bMustJump);
				if ( Controller->MoveTimer == -1.f )
					remainingTime = 0.f;
			}

			// try to move forward
			GetLevel()->MoveActor(this, Delta, Rotation, Hit);

			if (Hit.Time < 1.f) 
			{
				// hit a barrier, try to step up
#if U2_RETAIL
				FVector DesiredDir = Delta.SafeNormal();
#else
				FLOAT DesiredDist = Delta.Size();
				FVector DesiredDir = Delta/DesiredDist;
#endif
#if U2_RETAIL
				// (Stock: the time left stored as a float.)
				FLOAT TimeLeft = appStoredFloat( 1.0 - Hit.Time );
				stepUp(GravDir, DesiredDir, Delta * TimeLeft, Hit);
#else
				stepUp(GravDir, DesiredDir, Delta * (1.f - Hit.Time), Hit);
#endif
				if ( Physics == PHYS_Falling ) // pawn decided to jump up
				{
#if U2_RETAIL
					FLOAT DesiredDist = Delta.Size();
#endif
					FLOAT ActualDist = (Location - subLoc).Size2D();
					remainingTime += timeTick * (1 - Min(1.f,ActualDist/DesiredDist)); 
#if U2_RETAIL
					eventBeginFalling();
#else
					eventFalling();
#endif
					if ( Physics == PHYS_Flying )
					{
						Velocity = FVector(0,0, AirSpeed);
						Acceleration = FVector(0,0,AccelRate);
					}
					startNewPhysics(remainingTime,Iterations);
#if U2_RETAIL
					goto Done;
#else
					return;
#endif
				}
			}

			if ( Physics == PHYS_Swimming ) //just entered water
			{
				startSwimming(OldLocation, Velocity, timeTick, remainingTime, Iterations);
#if U2_RETAIL
				goto Done;
#else
				return;
#endif
			}
		}
#if !U2_RETAIL
		GetLevel()->SingleLineCheck( Hit, this, Location - FVector(0.f,0.f,CollisionHeight), Location, TRACE_Level | TRACE_StopAtFirstHit );
		if ( Hit.Time < 1.f )
		{
			// raise player up
			GetLevel()->SingleLineCheck( Hit, this, Location - FVector(0.f,0.f,CollisionHeight), Location, TRACE_AllBlocking, FVector(CollisionRadius,CollisionRadius,2.f) );
			GetLevel()->MoveActor(this, FVector(0.f,0.f,2.f + CollisionHeight * (1.f - Hit.Time)),Rotation, Hit);
		}
#endif

		//drop to floor
		GetLevel()->SingleLineCheck( Hit, this, Location + Down, Location, TRACE_AllBlocking, GetCylinderExtent() );

		// Nothing under the cylinder: a line down its middle may still find terrain (Legend).
#if U2_RETAIL
		UBOOL bTerrainFloor = 0;
		if ( !Hit.Actor )
		{
			FCheckResult CylinderHit = Hit;
#if U2_RETAIL
			// (Stock: the end's Z stored before the height is taken off.)
			FVector LineEnd( appStoredFloat( (DOUBLE)Down.X + Location.X ), appStoredFloat( (DOUBLE)Down.Y + Location.Y ),
				appStoredFloat( (DOUBLE)appStoredFloat( (DOUBLE)Down.Z + Location.Z ) - CollisionHeight ) );
			GetLevel()->SingleLineCheck( Hit, this, LineEnd, Location, TRACE_AllBlocking, FVector(0.f,0.f,0.f) );
#else
			GetLevel()->SingleLineCheck( Hit, this, Location + Down - FVector(0.f,0.f,CollisionHeight), Location, TRACE_AllBlocking, FVector(0.f,0.f,0.f) );
#endif
			if ( Hit.Actor && Hit.Actor->IsA(ATerrainInfo::StaticClass()) )
				bTerrainFloor = 1;
			else
				Hit = CylinderHit;
		}

#if U2_RETAIL
		// (Stock: the floor distance stored; the slope test's dot product summed Z, Y, X; the slide's Z from the
		// stored product.)
		FLOAT FloorDist = appStoredFloat( ((DOUBLE)MaxStepHeight + 2.0) * Hit.Time );
		Floor = Hit.Normal;

		if ( (Hit.Normal.Z < UCONST_MINFLOORZ) && !Delta.IsNearlyZero()
			&& ((((DOUBLE)Delta.Z*Hit.Normal.Z + (DOUBLE)Hit.Normal.Y*Delta.Y) + (DOUBLE)Hit.Normal.X*Delta.X) < 0.0) )
		{
			// slide down slope
			DOUBLE SlopeDot = (DOUBLE)MaxStepHeight*Hit.Normal.Z;
			FVector Slide( (FLOAT)(0.0 - Hit.Normal.X*SlopeDot), (FLOAT)(0.0 - Hit.Normal.Y*SlopeDot),
				(FLOAT)((DOUBLE)MaxStepHeight - appStoredFloat( Hit.Normal.Z*SlopeDot )) );
			GetLevel()->MoveActor(this, -1 * Slide, Rotation, Hit);
#else
		FLOAT FloorDist = Hit.Time * (MaxStepHeight + 2.f);
		Floor = Hit.Normal;

		if ( (Hit.Normal.Z < UCONST_MINFLOORZ) && !Delta.IsNearlyZero() && ((Delta | Hit.Normal) < 0) )
		{
			// slide down slope
			FVector Slide = FVector(0.f,0.f,MaxStepHeight) - Hit.Normal * (FVector(0.f,0.f,MaxStepHeight) | Hit.Normal);
			GetLevel()->MoveActor(this, -1 * Slide, Rotation, Hit);
#endif
#else
		FLOAT FloorDist = Hit.Time * (UCONST_MAXSTEPHEIGHT + 2.f);
		Floor = Hit.Normal;
		if ( (Hit.Normal.Z < UCONST_MINFLOORZ) && !Delta.IsNearlyZero() && ((Delta | Hit.Normal) < 0) )
		{
			// slide down slope
			FVector Slide = FVector(0.f,0.f,UCONST_MAXSTEPHEIGHT) - Hit.Normal * (FVector(0.f,0.f,UCONST_MAXSTEPHEIGHT) | Hit.Normal);
			GetLevel()->MoveActor(this, -1 * Slide, Rotation, Hit); 
#endif
			if ( (Hit.Actor != Base) && (Physics == PHYS_Walking) )
				SetBase(Hit.Actor, Hit.Normal);
		}
		else if( Hit.Time< 1.f && (Hit.Actor!=Base || FloorDist>MAXFLOORDIST) )
		{
			// move down to correct position 
#if U2_RETAIL
			if ( bTerrainFloor )
			{
				// (the terrain under the middle stays the floor, whatever the cylinder meets on the way)
				FCheckResult TerrainHit = Hit;
				GetLevel()->MoveActor(this, Down, Rotation, Hit);
				Hit = TerrainHit;
			}
			else
#endif
				GetLevel()->MoveActor(this, Down, Rotation, Hit);
			if ( (Hit.Actor != Base) && (Physics == PHYS_Walking) )
				SetBase(Hit.Actor, Hit.Normal);
		}
		else if ( FloorDist < MINFLOORDIST )
		{
			// move up to correct position (average of MAXFLOORDIST and MINFLOORDIST above floor)
			FVector realNorm = Hit.Normal;
#if U2_RETAIL
			// (Stock 0x103e6d0c: the sum of the two distances is not rounded to a float before it is halved.)
			GetLevel()->MoveActor(this, FVector(0.f,0.f,appStoredFloat( ((DOUBLE)MINFLOORDIST + MAXFLOORDIST)*0.5 - FloorDist )), Rotation, Hit);
#else
			GetLevel()->MoveActor(this, FVector(0.f,0.f,0.5f*(MINFLOORDIST+MAXFLOORDIST) - FloorDist), Rotation, Hit);
#endif
			Hit.Time = 0.f;
			Hit.Normal = realNorm;
		}

		// check if just entered water
		if ( Physics == PHYS_Swimming ) 
		{
			startSwimming(OldLocation, Velocity, timeTick, remainingTime, Iterations);
#if U2_RETAIL
			goto Done;
#else
			return;
#endif
		}

		if( !bMustJump && Hit.Time<1.f && Hit.Normal.Z>=UCONST_MINFLOORZ )  
		{
			if( (Hit.Normal.Z < 1.f) && ((Hit.Normal.Z * PhysicsVolume->GroundFriction) < 3.3f) ) 
			{
				// slide down slope, depending on friction and gravity
#if U2_RETAIL
				// (Stock 0x103e6e89: deltaTime*Gravity and the division out of line, the slide itself unrounded; the dot
				// product summed Z, Y, X; the normal's X and Y products and Delta's X stored before the test.)
				FVector Scaled( appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.X ), appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.Y ),
					appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.Z ) );
				FVector Rate = Scaled / (2.f * ::Max(0.5f, PhysicsVolume->GroundFriction));
				DOUBLE SlideX = (DOUBLE)deltaTime*Rate.X, SlideY = (DOUBLE)deltaTime*Rate.Y, SlideZ = (DOUBLE)deltaTime*Rate.Z;
				DOUBLE SlideDot = (SlideZ*Hit.Normal.Z + Hit.Normal.Y*SlideY) + SlideX*Hit.Normal.X;
				FLOAT NormalY = appStoredFloat( Hit.Normal.Y*SlideDot );
				FLOAT NormalX = appStoredFloat( Hit.Normal.X*SlideDot );
				DOUBLE DeltaZ = SlideZ - Hit.Normal.Z*SlideDot;
				DOUBLE DeltaY = SlideY - NormalY;
				FLOAT DeltaX = appStoredFloat( SlideX - NormalX );
				Delta = FVector( DeltaX, appStoredFloat(DeltaY), appStoredFloat(DeltaZ) );
				if( (((DOUBLE)DeltaX*SlideX + DeltaY*SlideY) + DeltaZ*SlideZ) >= 0.0 )
					GetLevel()->MoveActor(this, Delta, Rotation, Hit);
#else
				FVector Slide = (deltaTime * PhysicsVolume->Gravity/(2 * ::Max(0.5f, PhysicsVolume->GroundFriction))) * deltaTime;
				Delta = Slide - Hit.Normal * (Slide | Hit.Normal);
				if( (Delta | Slide) >= 0.f )
					GetLevel()->MoveActor(this, Delta, Rotation, Hit);
#endif
				if ( Physics == PHYS_Swimming ) //just entered water
				{
					startSwimming(OldLocation, Velocity, timeTick, remainingTime, Iterations);
#if U2_RETAIL
					goto Done;
#else
					return;
#endif
				}
			}				
		}
		else
		{
			if ( !bMustJump && bCanJump && !bCheckedFall && Controller && Controller->IsProbing(NAME_MayFall) )
			{
#if !U2_RETAIL
				bCheckedFall = 1;
#endif
				// give this pawn a chance to abort its fall
				Controller->eventMayFall();
			}
#if U2_RETAIL
			if ( !bJustTeleported && !bMustJump && (!bCanJump || (bIsWalking && !bCanWalkOffLedges)) ) 
#else
			if ( !bJustTeleported && !bMustJump && (!bCanJump || (!bCanWalkOffLedges && (bIsWalking || bIsCrouched))) ) 
#endif
			{
				// this pawn shouldn't fall, so undo its move
				Velocity = FVector(0.f,0.f,0.f);
				Acceleration = FVector(0.f,0.f,0.f);
				GetLevel()->FarMoveActor(this,OldLocation,false,false);
#if !U2_RETAIL
				if ( OldBase && (OldBase->bStatic || OldBase->bWorldGeometry || !OldBase->bMovable) )
				{
					SetBase(OldBase,OldFloor);
				}
#endif
				if ( Controller )
					Controller->MoveTimer = -1.f;
#if !U2_RETAIL
				return;
#endif
			}
			else 
			{
				// falling
				FLOAT DesiredDist = Delta.Size();
				FLOAT ActualDist = (Location - subLoc).Size2D();
				if (DesiredDist == 0.f)
					remainingTime = 0.f;
				else
					remainingTime += timeTick * (1.f - Min(1.f,ActualDist/DesiredDist)); 
				Velocity.Z = 0.f;
#if U2_RETAIL
				eventBeginFalling();
#else
				eventFalling();
#endif
				if (Physics == PHYS_Walking)
					setPhysics(PHYS_Falling); //default if script didn't change physics
				startNewPhysics(remainingTime,Iterations);
#if !U2_RETAIL
				return;
#endif
			}
#if U2_RETAIL
			goto Done;
#endif
		}
	}

	// make velocity reflect actual move
	if ( !bJustTeleported && !bNoVelocityUpdate )
		Velocity = (Location - OldLocation) / deltaTime;
	bNoVelocityUpdate = 0;
	Velocity.Z = 0.f;

	// lean the mesh to the floor (Legend)
#if U2_RETAIL
	MaybeSetAlignMeshNormal( deltaTime );

Done:
	if ( GRetailDrawMoves )
		DrawMove( OldLocation, Location );
#endif
	unguard;
}

/* calcVelocity()
Calculates new velocity and acceleration for pawn for this tick
bounds acceleration and velocity, adds effects of friction and momentum
// bBrake only for walking?
*/
#if !U2_STOCK_ABI
ENGINE_API APawn*	GMoveStickPawn	= NULL;
ENGINE_API FLOAT	GMoveStickSpeed	= 1.f;
#endif

void APawn::calcVelocity(FVector AccelDir, FLOAT deltaTime, FLOAT maxSpeed, FLOAT friction, INT bFluid, INT bBrake, INT bBuoyant)
{
	guard(APawn::calcVelocity);

	// Stock 0x103e24d0.
#if U2_RETAIL
	UBOOL bWalkingPawn = IsPawnWalking();
#else
	UBOOL bWalkingPawn = bIsWalking || bIsCrouched;
	FVector OldVelocity = Velocity;
#endif

#if U2_RETAIL
	// The stock's arithmetic at the game's 53-bit x87 (DOUBLE) with its stores (appStoredFloat) and its orders of
	// the dot products.
	if ( bBrake && Acceleration.IsZero() )
	{
		FVector OldVel = Velocity;
		FVector SumVel = FVector(0,0,0);
		FLOAT RemainingTime = deltaTime;
		for( ;; )
		{
			FLOAT Step = (RemainingTime > 0.03f) ? 0.03f : RemainingTime;
			// (Z's step product is stored before the friction, X's and Y's are not.)
			FLOAT BrakeZ = appStoredFloat( (DOUBLE)appStoredFloat( 2.0*Velocity.Z*Step ) * friction );
			FLOAT BrakeY = appStoredFloat( 2.0*Velocity.Y*Step*friction );
			FLOAT BrakeX = appStoredFloat( 2.0*Velocity.X*Step*friction );
			Velocity = FVector( Velocity.X - BrakeX, Velocity.Y - BrakeY, Velocity.Z - BrakeZ );
			if( (((DOUBLE)OldVel.Y*Velocity.Y + (DOUBLE)OldVel.Z*Velocity.Z) + (DOUBLE)OldVel.X*Velocity.X) > 0.0 )
			{
				FVector Moved = FVector( Step*Velocity.X, Step*Velocity.Y, Step*Velocity.Z ) / deltaTime;
				SumVel = FVector( SumVel.X + Moved.X, SumVel.Y + Moved.Y, SumVel.Z + Moved.Z );
			}
			if( !(RemainingTime > 0.03f) )
				break;
			RemainingTime = appStoredFloat( (DOUBLE)RemainingTime - 0.03f );
		}
		Velocity = SumVel;
		if ( ((((DOUBLE)OldVel.Y*Velocity.Y + (DOUBLE)OldVel.Z*Velocity.Z) + (DOUBLE)OldVel.X*Velocity.X) < 0.0)
			|| (Velocity.SizeSquared() < 100) )//brake to a stop, not backwards
			Velocity = FVector(0,0,0);
	}
	else
	{
		FLOAT VelSize = appStoredFloat( Velocity.Size() );
		if ( bWalkingPawn )
		{
			if ( appStoredFloat(Acceleration.SizeSquared()) > (DOUBLE)WalkingPct * WalkingPct * AccelRate * AccelRate )
			{
				// (Each direction times AccelRate stored, then times WalkingPct.)
				FLOAT AccelZ = appStoredFloat( (DOUBLE)AccelDir.Z*AccelRate );
				FLOAT AccelY = appStoredFloat( (DOUBLE)AccelDir.Y*AccelRate );
				FLOAT AccelX = appStoredFloat( (DOUBLE)AccelDir.X*AccelRate );
				Acceleration = FVector( AccelX*WalkingPct, AccelY*WalkingPct, AccelZ*WalkingPct );
			}
		}
		else if ( appStoredFloat(Acceleration.SizeSquared()) > (DOUBLE)AccelRate * AccelRate )
			Acceleration = AccelDir * AccelRate;
		// (Z's difference stored, X's product stored; each term stored after deltaTime and after friction.)
		FLOAT DirX = appStoredFloat( (DOUBLE)AccelDir.X*VelSize );
		FLOAT DiffZ = appStoredFloat( Velocity.Z - (DOUBLE)AccelDir.Z*VelSize );
		DOUBLE DiffY = Velocity.Y - (DOUBLE)AccelDir.Y*VelSize;
		DOUBLE DiffX = (DOUBLE)Velocity.X - DirX;
		FLOAT TermZ = appStoredFloat( (DOUBLE)appStoredFloat( (DOUBLE)DiffZ*deltaTime ) * friction );
		FLOAT TermY = appStoredFloat( (DOUBLE)appStoredFloat( DiffY*deltaTime ) * friction );
		FLOAT TermX = appStoredFloat( DiffX*deltaTime*friction );
		Velocity = FVector( Velocity.X - TermX, Velocity.Y - TermY, Velocity.Z - TermZ );
	}

	{
		// (The acceleration's Y and X terms and the three damped velocities stored; Z's acceleration term not.)
		FLOAT AccelY = appStoredFloat( (DOUBLE)deltaTime*Acceleration.Y );
		FLOAT AccelX = appStoredFloat( (DOUBLE)deltaTime*Acceleration.X );
		DOUBLE Damping = 1.0 - (DOUBLE)bFluid*deltaTime*friction;
		FLOAT VelZ = appStoredFloat( Damping*Velocity.Z );
		FLOAT VelY = appStoredFloat( Damping*Velocity.Y );
		FLOAT VelX = appStoredFloat( Damping*Velocity.X );
		Velocity = FVector( VelX + AccelX, VelY + AccelY, (FLOAT)((DOUBLE)deltaTime*Acceleration.Z + VelZ) );
	}

	if ( !IsHumanControlled() )
		maxSpeed = appStoredFloat( (DOUBLE)maxSpeed * DesiredSpeed );
#if !U2_STOCK_ABI
	else if ( this == GMoveStickPawn )
		maxSpeed = appStoredFloat( (DOUBLE)maxSpeed * GMoveStickSpeed );
#endif

	if ( bBuoyant )
	{
		// (The buoyancy factor stored; X's gravity step stored before it.)
		FLOAT Factor = appStoredFloat( 1.0 - (DOUBLE)Buoyancy/Mass );
		FLOAT GravX = appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.X );
		FLOAT TermZ = appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.Z*Factor );
		FLOAT TermY = appStoredFloat( (DOUBLE)deltaTime*PhysicsVolume->Gravity.Y*Factor );
		FLOAT TermX = appStoredFloat( (DOUBLE)GravX*Factor );
		Velocity = FVector( Velocity.X + TermX, Velocity.Y + TermY, Velocity.Z + TermZ );
	}

	if ( bWalkingPawn && (appStoredFloat(Velocity.SizeSquared()) > (DOUBLE)WalkingPct * WalkingPct * maxSpeed * maxSpeed) )
	{
		Velocity = Velocity.SafeNormal();
		DOUBLE Speed = (DOUBLE)maxSpeed * WalkingPct;
		Velocity = FVector( (FLOAT)(Speed*Velocity.X), (FLOAT)(Speed*Velocity.Y), (FLOAT)(Speed*Velocity.Z) );
	}
	else if ( appStoredFloat(Velocity.SizeSquared()) > (DOUBLE)maxSpeed * maxSpeed )
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= maxSpeed;
	}
#else
	if ( bBrake && Acceleration.IsZero() )
	{
		FVector OldVel = Velocity;
		FVector SumVel = FVector(0,0,0);

		FLOAT RemainingTime = deltaTime;
		// subdivide braking to get reasonably consistent results at lower frame rates
		// (important for packet loss situations w/ networking)
		while( RemainingTime > 0.03f )
		{
			Velocity = Velocity - (2 * Velocity) * 0.03f * friction; //don't drift to a stop, brake
			if ( (Velocity | OldVel) > 0.f )
				SumVel += 0.03f * Velocity/deltaTime;
			RemainingTime -= 0.03f;
		}
		Velocity = Velocity - (2 * Velocity) * RemainingTime * friction; //don't drift to a stop, brake
		if ( (Velocity | OldVel) > 0.f )
			SumVel += RemainingTime * Velocity/deltaTime;
		Velocity = SumVel;
		if ( ((OldVel | Velocity) < 0.f)
			|| (Velocity.SizeSquared() < 100) )//brake to a stop, not backwards
			Velocity = FVector(0,0,0);
	}
	else
	{
		FLOAT VelSize = Velocity.Size();
		if ( bWalkingPawn )
		{
			if (Acceleration.SizeSquared() > WalkingPct * WalkingPct * AccelRate * AccelRate)
					Acceleration = AccelDir * AccelRate * WalkingPct;
		}
		else if (Acceleration.SizeSquared() > AccelRate * AccelRate)
			Acceleration = AccelDir * AccelRate;
		Velocity = Velocity - (Velocity - AccelDir * VelSize) * deltaTime * friction;  
	}

	Velocity = Velocity * (1 - bFluid * friction * deltaTime) + Acceleration * deltaTime;

	if ( !IsHumanControlled() )
		maxSpeed *= DesiredSpeed;
#if !U2_STOCK_ABI
	else if ( this == GMoveStickPawn )
		maxSpeed *= GMoveStickSpeed;
#endif

	if ( bBuoyant )
		Velocity = Velocity + PhysicsVolume->Gravity * deltaTime * (1.f - Buoyancy/Mass);
	if ( IsProbing(NAME_ModifyVelocity) )
		eventModifyVelocity(deltaTime,OldVelocity);

	if ( bWalkingPawn && (Velocity.SizeSquared() > WalkingPct * WalkingPct * maxSpeed * maxSpeed) )
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= WalkingPct * maxSpeed; 
	}
	else if (Velocity.SizeSquared() > maxSpeed * maxSpeed)
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= maxSpeed;
	}
#endif
	unguard;
}

// Stock 0x103e2b30.
void APawn::stepUp(FVector GravDir, FVector DesiredDir, FVector Delta, FCheckResult &Hit)
{
	guard(APawn::stepUp);

	// A walking pawn does not step onto an actor that blocks navigation or stepping; the real player's does
	// (Legend).
#if U2_RETAIL
#if U2_RETAIL
	// (Stock: the vector is not set in that case, and its stack slot still holds what the ULevel::MoveActor called
	// before at the same depth left in its frame: the Y and Z of its vector and the level's address, which read as a
	// float is about 1e-36 and moves nothing; here the value of the address the stock game's level has under wine.)
	extern FVector GRetailMoveActorFrame;
	FVector Down(GRetailMoveActorFrame.Y,GRetailMoveActorFrame.Z,5.59021032e-36f);
#else
	FVector Down(0.f,0.f,0.f);
#endif
	if ( bIsRealPlayer || (Physics != PHYS_Walking) || !Hit.Actor || !(Hit.Actor->bBlockNavigation || Hit.Actor->bBlockStepping) )
		Down = GravDir * MaxStepHeight;

	if ( Abs(Hit.Normal.Z) < MAXSTEPSIDEZ )
#else
	FVector Down = GravDir * UCONST_MAXSTEPHEIGHT;

	if ( (Abs(Hit.Normal.Z) < MAXSTEPSIDEZ) || (Hit.Normal.Z >= UCONST_MINFLOORZ) )
#endif
	{
		// step up - treat as vertical wall 
		GetLevel()->MoveActor(this, -1 * Down, Rotation, Hit); 
		GetLevel()->MoveActor(this, Delta, Rotation, Hit);
	}
#if U2_RETAIL
	else if ( (Hit.Normal.Z >= UCONST_MINFLOORZ) || (Physics != PHYS_Walking) )
#else
	else if ( Physics != PHYS_Walking )
#endif
	{
		 // slide up slope
#if U2_RETAIL
		FLOAT Dist = appStoredFloat( Delta.Size() );
#else
		FLOAT Dist = Delta.Size();
#endif
		GetLevel()->MoveActor(this, Delta + FVector(0,0,Dist*Hit.Normal.Z), Rotation, Hit);
	}

	if (Hit.Time < 1.f)
	{
#if U2_RETAIL
		// (Stock 0x103e2d67: the dot product summed Y, Z, X.)
		if ( IsHumanControlled() && Hit.Actor->IsA(ADecoration::StaticClass()) && ((ADecoration*)Hit.Actor)->bPushable
			&& ((((DOUBLE)DesiredDir.Y*Hit.Normal.Y + (DOUBLE)DesiredDir.Z*Hit.Normal.Z) + (DOUBLE)DesiredDir.X*Hit.Normal.X) < -0.9) )
#else
		ADecoration *PushDecor = NULL;
		if ( IsHumanControlled() )
			PushDecor = Cast<ADecoration>(Hit.Actor);
		if ( PushDecor && PushDecor->bPushable && ((Hit.Normal | DesiredDir) < -0.9) )
#endif
		{
			bNoVelocityUpdate = true;
#if U2_RETAIL
			Velocity *= Mass/(Mass + Hit.Actor->Mass);
			processHitWall(Hit);
#else
			Velocity *= Mass/(Mass + PushDecor->Mass);
			processHitWall(Hit.Normal, PushDecor);
#endif
			if ( Physics == PHYS_Falling )
				return;
		}
		else if ( (Abs(Hit.Normal.Z) < MAXSTEPSIDEZ) && (Hit.Time * Delta.SizeSquared() > 144.f) )
		{
			// try another step
			GetLevel()->MoveActor(this, Down, Rotation, Hit);
#if U2_RETAIL
			FLOAT StepLeft = appStoredFloat( 1.0 - Hit.Time );
			stepUp(GravDir, DesiredDir, Delta * StepLeft, Hit);
#else
			stepUp(GravDir, DesiredDir, Delta * (1 - Hit.Time), Hit);
#endif
			return;
		}

		// notify script that pawn ran into a wall
#if U2_RETAIL
		processHitWall(Hit);
#else
		processHitWall(Hit.Normal, Hit.Actor);
#endif
		if ( Physics == PHYS_Falling )
			return;

		//adjust and try again
		Hit.Normal.Z = 0;	// treat barrier as vertical;
		Hit.Normal = Hit.Normal.SafeNormal();
		FVector OriginalDelta = Delta;
		FVector OldHitNormal = Hit.Normal;
#if U2_RETAIL
		// (Stock 0x103e2e15: the dot product summed Y, Z, X; the normal's X and Y products, Delta's X before the time
		// factor and the time factor stored; the test sums Y, Z, X with Delta's Y unrounded.)
		DOUBLE WallDot = ((DOUBLE)Delta.Y*Hit.Normal.Y + (DOUBLE)Delta.Z*Hit.Normal.Z) + (DOUBLE)Delta.X*Hit.Normal.X;
		FLOAT NormalY = appStoredFloat( WallDot*Hit.Normal.Y );
		FLOAT NormalX = appStoredFloat( WallDot*Hit.Normal.X );
		DOUBLE SlideZ = Delta.Z - WallDot*Hit.Normal.Z;
		DOUBLE SlideY = (DOUBLE)Delta.Y - NormalY;
		FLOAT SlideX = appStoredFloat( (DOUBLE)Delta.X - NormalX );
		FLOAT TimeLeft = appStoredFloat( 1.0 - Hit.Time );
		DOUBLE DeltaY = SlideY*TimeLeft;
		Delta = FVector( appStoredFloat( (DOUBLE)SlideX*TimeLeft ), appStoredFloat( DeltaY ), appStoredFloat( SlideZ*TimeLeft ) );
		if( (((DOUBLE)OriginalDelta.Y*DeltaY + (DOUBLE)OriginalDelta.Z*Delta.Z) + (DOUBLE)Delta.X*OriginalDelta.X) >= 0.0 )
#else
		Delta = (Delta - Hit.Normal * (Delta | Hit.Normal)) * (1.f - Hit.Time);
		if( (Delta | OriginalDelta) >= 0 )
#endif
		{
			GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			if (Hit.Time < 1.f)
			{
#if U2_RETAIL
				processHitWall(Hit);
#else
				processHitWall(Hit.Normal, Hit.Actor);
#endif
				if ( Physics == PHYS_Falling )
					return;
				TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
				GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			}
		}
	}
	GetLevel()->MoveActor(this, Down, Rotation, Hit);

	unguardf(( TEXT("(controller %d)"), Controller!=NULL ));
}

/* AActor::stepUp() used by MoveSmooth() to move smoothly up steps

*/
/* AActor::stepUp() used by MoveSmooth() to move smoothly up steps
Stock 0x103e7350.
*/
void AActor::stepUp(FVector GravDir, FVector DesiredDir, FVector Delta, FCheckResult &Hit)
{
	guard(AActor::stepUp);

	// a pawn has its own step height
#if U2_RETAIL
	FLOAT StepHeight = 35.f;
	APawn* P = Cast<APawn>(this);
	if ( P )
		StepHeight = P->MaxStepHeight;
	FVector Down = GravDir * StepHeight;
#else
	FVector Down = GravDir * UCONST_MAXSTEPHEIGHT;
#endif

	if ( Abs(Hit.Normal.Z) < MAXSTEPSIDEZ )
	{
		// step up - treat as vertical wall 
		GetLevel()->MoveActor(this, -1 * Down, Rotation, Hit); 
		GetLevel()->MoveActor(this, Delta, Rotation, Hit);
	}
	else
	{
		 // slide up slope
		FLOAT Dist = Delta.Size();
		GetLevel()->MoveActor(this, Delta + FVector(0,0,Dist*Hit.Normal.Z), Rotation, Hit); 
	}

	if (Hit.Time < 1.f)
	{
		if ( (Abs(Hit.Normal.Z) < MAXSTEPSIDEZ) && (Hit.Time * Delta.SizeSquared() > 144.f) )
		{
			// try another step
			GetLevel()->MoveActor(this, Down, Rotation, Hit);
			stepUp(GravDir, DesiredDir, Delta * (1 - Hit.Time), Hit);
			return;
		}

		// notify script that actor ran into a wall
#if U2_RETAIL
		processHitWall(Hit);
#else
		processHitWall(Hit.Normal, Hit.Actor);
#endif
		if ( Physics == PHYS_Falling )
			return;

		//adjust and try again
		Hit.Normal.Z = 0;	// treat barrier as vertical;
		Hit.Normal = Hit.Normal.SafeNormal();
		FVector OriginalDelta = Delta;
		FVector OldHitNormal = Hit.Normal;
		Delta = (Delta - Hit.Normal * (Delta | Hit.Normal)) * (1.f - Hit.Time);
		if( (Delta | OriginalDelta) >= 0 )
		{
			GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			if (Hit.Time < 1.f)
			{
#if U2_RETAIL
				processHitWall(Hit);
#else
				processHitWall(Hit.Normal, Hit.Actor);
#endif
				if ( Physics == PHYS_Falling )
					return;
				TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
				GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			}
		}
	}
	GetLevel()->MoveActor(this, Down, Rotation, Hit);
	unguard;
}

// Stock 0x103e78b0.
#if U2_RETAIL
void AActor::processHitWall( FCheckResult& Hit )
#else
// (CE Engine.dll 0x10478d80) A projectile hitting a vehicle touches it as well.
void AActor::processHitWall(FVector HitNormal, AActor *HitActor)
#endif
{
	guard(AActor::processHitWall);
#if U2_RETAIL
	if ( !Hit.Actor || Hit.Actor->IsA(APawn::StaticClass()) )
#else
	if( IsA(AProjectile::StaticClass()) && HitActor->IsA(ASVehicle::StaticClass()) )
		eventTouch(HitActor);
	if ( HitActor->IsA(APawn::StaticClass()) )
#endif
		return;
#if U2_RETAIL
	eventHitWallEx( Hit );
#else
	eventHitWall(HitNormal, HitActor);
#endif
	unguard;
}

/* 
CanCrouchWalk()
Used by AI to determine if could continue moving forward by crouching
*/
/* 
CanCrouchWalk()
Used by AI to determine if could continue moving forward by crouching
Stock 0x103e3170: the navigation asks for the crouched stance for half a second.
*/
UBOOL APawn::CanCrouchWalk( const FVector& StartLocation, const FVector& EndLocation )
{
	guard(APawn::CanCrouchWalk);

	const FVector CrouchedOffset = FVector(0.0f,0.0f,CrouchHeight-CollisionHeight);
#if !U2_RETAIL
    if( !bCanCrouch )
        return false;
#endif

	// quick zero extent trace from start location
	FCheckResult Hit(1.0f);
	GetLevel()->SingleLineCheck( 
		Hit, 
		this,
		EndLocation + CrouchedOffset,
		StartLocation + CrouchedOffset, 
#if U2_RETAIL
		TRACE_AllBlocking|TRACE_StopAtFirstHit );
#else
		TRACE_World|TRACE_StopAtFirstHit );
#endif

	if( !Hit.Actor )
	{
		// try slower extent trace
		GetLevel()->SingleLineCheck( 
			Hit, 
			this, 
			EndLocation + CrouchedOffset,
			StartLocation + CrouchedOffset,
#if U2_RETAIL
			TRACE_AllBlocking,
#else
			TRACE_World,
#endif
			FVector(CrouchRadius,CrouchRadius,CrouchHeight) );

		if( Hit.Time == 1.0f )
		{
#if U2_RETAIL
			NavigationStance = 2;	// (crouching)
#else
				bWantsToCrouch = true;
				bTryToUncrouch = true;
#endif
			UncrouchTime = 0.5f;
			return true;
		}
	}
	return false;
	unguard;
}

// Stock 0x103e7950.
#if U2_RETAIL
void APawn::processHitWall( FCheckResult& Hit )
#else
void APawn::processHitWall(FVector HitNormal, AActor *HitActor)
#endif
{
	guard(APawn::processHitWall);

#if U2_RETAIL
	AActor* HitActor = Hit.Actor;
	FVector HitNormal = Hit.Normal;
#endif
	if ( !HitActor || HitActor->IsA(APawn::StaticClass()) )
		return;

#if U2_RETAIL
	if ( Controller )
#else
	if ( !bDirectHitWall && Controller )
#endif
	{
		// a pawn that is not accelerating reports only what it hits falling, and only when it asks for that
#if U2_RETAIL
		if ( Acceleration.IsZero() && (!bFallingHitWallNotifications || (Physics != PHYS_Falling)) )
#else
		if ( Acceleration.IsZero() )
#endif
			return;
		FVector Dir = (Controller->Destination - Location).SafeNormal();
#if U2_RETAIL
		if ( bFallingHitWallNotifications )
		{
			Dir = Velocity;
			Dir.Normalize();
		}
#endif
		if ( Physics == PHYS_Walking )
		{
			HitNormal.Z = 0;
			Dir.Z = 0;
#if !U2_RETAIL
			HitNormal = HitNormal.SafeNormal();
			Dir = Dir.SafeNormal();
#endif
		}
		if ( Controller->MinHitWall < (Dir | HitNormal) )
			return;
		// give controller the opportunity to handle the hitwall event instead of the controlled pawn
		if ( Controller->eventNotifyHitWall(HitNormal, HitActor) )
			return;
		if ( Physics != PHYS_Falling )
		{
#if U2_RETAIL
			UBOOL bTryCrouch = (Physics == PHYS_Walking) && !IsHumanControlled() && bCanCrouch && !IsCrouching();
#else
			UBOOL bTryCrouch = (Physics == PHYS_Walking) && !IsHumanControlled() && bCanCrouch && !bIsCrouched;
#endif

			// try moving crouched stepped up
			if ( bTryCrouch && CanCrouchWalk( Location, Location + CollisionRadius*Dir) )
				return;

#if U2_RETAIL
			FCheckResult StepHit(1.f);
			GetLevel()->MoveActor(this,FVector(0,0,-1.f * MaxStepHeight), Rotation, StepHit);
#else
			FCheckResult Hit(1.f);
			GetLevel()->MoveActor(this,FVector(0,0,-1.f * UCONST_MAXSTEPHEIGHT), Rotation, Hit);
#endif
			if ( bTryCrouch && CanCrouchWalk( Location, Location + CollisionRadius*Dir) )
				return;

			if ( Controller )
				Controller->AdjustFromWall(HitNormal, HitActor);
		}
	}
	eventHitWall(HitNormal, HitActor);
	unguard;
}

// Stock 0x103e7ca0.
#if U2_RETAIL
void AActor::processLanded( FCheckResult& Hit, FLOAT remainingTime, INT Iterations )
#else
UBOOL AActor::ShrinkCollision(AActor *HitActor)
{
	return false;
}

UBOOL AProjectile::ShrinkCollision(AActor *HitActor)
{
	guardSlow(AProjectile::ShrinkCollision);

	if ( bSwitchToZeroCollision
		&& ((CollisionHeight != 0.f) || (CollisionRadius != 0.f))
		&& (!HitActor->bBlockZeroExtentTraces || (Cast<AStaticMeshActor>(HitActor) && (Cast<AStaticMeshActor>(HitActor))->bExactProjectileCollision)) ) 
	{
		SetCollisionSize(0.f,0.f);
		ZeroCollider = HitActor;
		return true;
	}
	return false;
	unguardSlow;
}

void AActor::processLanded(FVector HitNormal, AActor *HitActor, FLOAT remainingTime, INT Iterations)
#endif
{
	guard(AActor::processLanded);
#if !U2_RETAIL
	if ( Location.Z < Region.Zone->KillZ )
		eventFellOutOfWorld(Region.Zone->KillZType);
	if ( bDeleteMe )
		return;
#endif

	if ( PhysicsVolume->bBounceVelocity && (PhysicsVolume->ZoneVelocity != FVector(0,0,0)) )
	{
		Velocity = PhysicsVolume->ZoneVelocity + FVector(0,0,80);
		return;
	}

#if U2_RETAIL
	eventLandedEx( Hit );
	FVector HitNormal = Hit.Normal;
	AActor* HitActor = Hit.Actor;
#else
	eventLanded(HitNormal);
#endif
	if (Physics == PHYS_Falling)
	{
		setPhysics(PHYS_None, HitActor, HitNormal);
		Velocity = FVector(0,0,0);
	}
	if ( bOrientOnSlope && (Physics == PHYS_None) )
	{
		// rotate properly onto slope
#if U2_RETAIL
		FCheckResult SlopeHit(1.f);
#else
		FCheckResult Hit(1.f);
#endif
		FRotator NewRotation = FindSlopeRotation(HitNormal,Rotation);
#if U2_RETAIL
		GetLevel()->MoveActor(this, FVector(0,0,0), NewRotation, SlopeHit); 
#else
		GetLevel()->MoveActor(this, FVector(0,0,0), NewRotation, Hit); 
#endif
	}
	unguard;
}

// Stock 0x103e8000.
#if U2_RETAIL
void ADecoration::processLanded( FCheckResult& LandHit, FLOAT remainingTime, INT Iterations )
#else
void ADecoration::processLanded(FVector HitNormal, AActor *HitActor, FLOAT remainingTime, INT Iterations)
#endif
{
	guard(ADecoration::processLanded);
#if !U2_RETAIL
	if ( Location.Z < Region.Zone->KillZ )
		eventFellOutOfWorld(Region.Zone->KillZType);
	if ( bDeleteMe )
		return;
#endif

	if ( PhysicsVolume->bBounceVelocity && (PhysicsVolume->ZoneVelocity != FVector(0,0,0)) )
	{
		Velocity = PhysicsVolume->ZoneVelocity + FVector(0,0,80);
		return;
	}
	if ( numLandings < 5 ) // make sure its on a valid landing
	{
		FCheckResult Hit(1.f);
		GetLevel()->SingleLineCheck(Hit, this, Location -  FVector(0,0,(CollisionHeight + CollisionRadius + 8)),
			Location - FVector(0,0,(0.8 * CollisionHeight)) , TRACE_ProjTargets|TRACE_StopAtFirstHit);  
		if ( !Hit.Actor )
		{
			FVector partExtent = 0.5 * GetCylinderExtent();
			partExtent.Z *= 2;
			int bQuad1 = GetLevel()->SingleLineCheck(Hit, this, Location + FVector(0.5 * CollisionRadius, 0.5 * CollisionRadius, -8),
				Location + FVector(0.5 * CollisionRadius, 0.5 * CollisionRadius, 0), TRACE_AllBlocking|TRACE_StopAtFirstHit, partExtent);
			int bQuad2 = GetLevel()->SingleLineCheck(Hit, this, Location + FVector(-0.5 * CollisionRadius, 0.5 * CollisionRadius, -8),
				Location + FVector(-0.5 * CollisionRadius, 0.5 * CollisionRadius, 0), TRACE_AllBlocking|TRACE_StopAtFirstHit, partExtent);
			int bQuad3 = GetLevel()->SingleLineCheck(Hit, this, Location + FVector(-0.5 * CollisionRadius, -0.5 * CollisionRadius, -8),
				Location + FVector(-0.5 * CollisionRadius, -0.5 * CollisionRadius, 0), TRACE_AllBlocking|TRACE_StopAtFirstHit, partExtent);
			int bQuad4 = GetLevel()->SingleLineCheck(Hit, this, Location + FVector(0.5 * CollisionRadius, -0.5 * CollisionRadius, -8),
				Location + FVector(0.5 * CollisionRadius, -0.5 * CollisionRadius, 0), TRACE_AllBlocking|TRACE_StopAtFirstHit, partExtent);
			
			if ( (bQuad1 + bQuad2 + bQuad3 + bQuad4 > 1) && !(bQuad1 + bQuad3 == 0) && !(bQuad2 + bQuad4 == 0) )
			{
				numLandings++;
				Velocity = 2 * Clamp( -1.f * Velocity.Z, 30.f, 30.f + CollisionRadius) * 
							FVector((FLOAT)(bQuad1 + bQuad4 - bQuad2 - bQuad3), (FLOAT)(bQuad1 + bQuad2 - bQuad3 - bQuad4) , 0.5);
				return;
			}
		}
		numLandings = 0;
	}
	else
		numLandings = 0;

#if U2_RETAIL
	Super::processLanded(LandHit,remainingTime,Iterations);
#else
	Super::processLanded(HitNormal,HitActor,remainingTime,Iterations);
#endif
	unguard;
}

// Stock 0x103ea4a0.
#if U2_RETAIL
void APawn::processLanded( FCheckResult& LandHit, FLOAT remainingTime, INT Iterations )
#else
void APawn::processLanded(FVector HitNormal, AActor *HitActor, FLOAT remainingTime, INT Iterations)
#endif
{
	guard(APawn::processLanded);

	//Check that it is a valid landing (not a BSP cut)
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, this, Location -  FVector(0,0,0.2f * CollisionHeight + 8),
		Location, TRACE_Actors|TRACE_World|TRACE_StopAtFirstHit, 0.9f * GetCylinderExtent());  

	if ( Hit.Time == 1.f ) //Not a valid landing
	{
		FVector Adjusted = Location;
		if ( GetLevel()->FindSpot(1.1f * GetCylinderExtent(), Adjusted) && (Adjusted != Location) )
		{
			GetLevel()->FarMoveActor(this, Adjusted, 0, 0);
			Velocity.X += appFrand() * 60 - 30;
			Velocity.Y += appFrand() * 60 - 30; 
			return;
		}
	}
#if U2_RETAIL
	FVector HitNormal = LandHit.Normal;
	AActor* HitActor = LandHit.Actor;
#endif
	Floor = HitNormal;
	if ( !Controller || !Controller->eventNotifyLanded(HitNormal) )
#if U2_RETAIL
		eventLandedEx( LandHit );
#else
		eventLanded(HitNormal);
#endif
	if ( Physics == PHYS_Falling )
	{
#if U2_RETAIL
		if ( Health > 0 )
#else
		if ( Health > 0 || bCanBeRevived )
#endif
			setPhysics(PHYS_Walking, HitActor, HitNormal);
		else
			setPhysics(PHYS_None, HitActor, HitNormal);
	}
	if ( Physics == PHYS_Walking )
		Acceleration = Acceleration.SafeNormal();
	startNewPhysics(remainingTime, Iterations);

	if ( !Controller && (Physics == PHYS_None) )
	{
		// rotate properly onto slope
		FCheckResult Hit(1.f);
		FRotator NewRotation = FindSlopeRotation(HitNormal,Rotation);
		GetLevel()->MoveActor(this, FVector(0,0,0), NewRotation, Hit); 
	}

	unguard;
}

FVector APawn::NewFallVelocity(FVector OldVelocity, FVector OldAcceleration, FLOAT timeTick)
{
	guard(APawn::NewFallVelocity);

	FLOAT NetBuoyancy = 0.f;
	FLOAT NetFluidFriction = 0.f;
	GetNetBuoyancy(NetBuoyancy, NetFluidFriction);

#if U2_RETAIL
	// (Stock 0x103e8d00 at the game's 53-bit x87, with its stores: X's acceleration term and the Y and Z products
	// are stored as floats.)
	DOUBLE Buoyancy = 1.0 - (DOUBLE)NetBuoyancy/Mass;
	DOUBLE Friction = 1.0 - (DOUBLE)NetFluidFriction*timeTick;
	FLOAT AccelX = appStoredFloat( OldAcceleration.X*Buoyancy*0.5*timeTick );
	FLOAT AccelY = appStoredFloat( OldAcceleration.Y*Buoyancy );
	FLOAT AccelZ = appStoredFloat( OldAcceleration.Z*Buoyancy );
	FLOAT VelY = appStoredFloat( OldVelocity.Y*Friction );
	FLOAT VelZ = appStoredFloat( OldVelocity.Z*Friction );
	return FVector( (FLOAT)(OldVelocity.X*Friction + AccelX), (FLOAT)(VelY + AccelY*0.5*timeTick), (FLOAT)(VelZ + AccelZ*0.5*timeTick) );
#else
	FVector NewVelocity = OldVelocity * (1 - NetFluidFriction * timeTick)
			+ 0.5f * (OldAcceleration * (1.f - NetBuoyancy/Mass)) * timeTick;
	return NewVelocity;
#endif
	unguard;
}

void AActor::TwoWallAdjust(FVector &DesiredDir, FVector &Delta, FVector &HitNormal, FVector &OldHitNormal, FLOAT HitTime)
{
	guard(AActor::TwoWallAdjust);

#if U2_RETAIL
	// (Stock 0x10306e40 at the game's 53-bit x87, with its stores and its orders of the dot products.)
	if( (((DOUBLE)HitNormal.Y*OldHitNormal.Y + (DOUBLE)OldHitNormal.Z*HitNormal.Z) + (DOUBLE)HitNormal.X*OldHitNormal.X) <= 0.0 )
	{
		FVector NewDir = (HitNormal ^ OldHitNormal);
		NewDir = NewDir.SafeNormal();
		DOUBLE Along = (((DOUBLE)NewDir.X*Delta.X + (DOUBLE)NewDir.Z*Delta.Z) + (DOUBLE)NewDir.Y*Delta.Y) * (1.0 - HitTime);
		Delta = FVector( appStoredFloat(NewDir.X*Along), appStoredFloat(NewDir.Y*Along), appStoredFloat(NewDir.Z*Along) );
		if( (((DOUBLE)DesiredDir.Z*Delta.Z + (DOUBLE)DesiredDir.Y*Delta.Y) + (DOUBLE)DesiredDir.X*Delta.X) < 0.0 )
			Delta = -1 * Delta;
	}
	else
	{
		DOUBLE WallDot = ((DOUBLE)Delta.X*HitNormal.X + (DOUBLE)HitNormal.Y*Delta.Y) + (DOUBLE)Delta.Z*HitNormal.Z;
		FLOAT NormalY = appStoredFloat( HitNormal.Y*WallDot );
		FLOAT NormalZ = appStoredFloat( HitNormal.Z*WallDot );
		DOUBLE SlideX = Delta.X - HitNormal.X*WallDot;
		DOUBLE SlideY = (DOUBLE)Delta.Y - NormalY;
		FLOAT SlideZ = appStoredFloat( (DOUBLE)Delta.Z - NormalZ );
		FLOAT TimeLeft = appStoredFloat( 1.0 - HitTime );
		Delta = FVector( appStoredFloat(SlideX*TimeLeft), appStoredFloat(SlideY*TimeLeft), appStoredFloat((DOUBLE)SlideZ*TimeLeft) );
		if( (((DOUBLE)DesiredDir.Z*Delta.Z + (DOUBLE)DesiredDir.Y*Delta.Y) + (DOUBLE)DesiredDir.X*Delta.X) <= 0.0 )
			Delta = FVector(0,0,0);
	}
#else
	if ((OldHitNormal | HitNormal) <= 0) //90 or less corner, so use cross product for dir
	{
		FVector NewDir = (HitNormal ^ OldHitNormal);
		NewDir = NewDir.SafeNormal();
		Delta = (Delta | NewDir) * (1.f - HitTime) * NewDir;
		if ((DesiredDir | Delta) < 0)
			Delta = -1 * Delta;
	}
	else //adjust to new wall
	{
		Delta = (Delta - HitNormal * (Delta | HitNormal)) * (1.f - HitTime);
		if ((Delta | DesiredDir) <= 0)
			Delta = FVector(0,0,0);
	}
#endif
	unguard;
}

void APawn::physFalling(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physFalling);
	// Stock 0x103ec6e0.

	//bound acceleration, falling object has minimal ability to impact acceleration
	FLOAT BoundSpeed = 0; //Bound final 2d portion of velocity to this if non-zero
	FVector RealAcceleration = Acceleration;
	FCheckResult Hit(1.f);

	// test for slope to avoid using air control to climb walls
	FLOAT TickAirControl = AirControl;
	Acceleration.Z = 0.f;

	// The acceleration scripts add to a fall (Legend) is not air control: with it nothing is bounded.
#if U2_RETAIL
	Acceleration += FallingAddedAcceleration;
	UBOOL bAddedAcceleration = (FallingAddedAcceleration.Size() > 0.f);
#endif
	if( TickAirControl > 0.05f )
	{
#if U2_RETAIL
		// (Stock: the control's X stored before the velocity is added, its Y not.)
		FVector AccelDir = Acceleration.SafeNormal();
		DOUBLE Control = (DOUBLE)TickAirControl * AccelRate;
		FVector TestWalk( appStoredFloat( ((DOUBLE)appStoredFloat(Control*AccelDir.X) + Velocity.X)*deltaTime ), appStoredFloat( (Control*AccelDir.Y + Velocity.Y)*deltaTime ), 0.f );
#else
		FVector TestWalk = ( TickAirControl * AccelRate * Acceleration.SafeNormal() + Velocity ) * deltaTime;
		TestWalk.Z = 0;
#endif
		GetLevel()->SingleLineCheck( Hit, this, Location + TestWalk, Location, TRACE_World|TRACE_StopAtFirstHit, FVector( CollisionRadius, CollisionRadius, CollisionHeight ) );
		if( Hit.Actor )
			TickAirControl = 0.f;
	}

	// boost maxAccel to increase player's control when falling
#if U2_RETAIL
	// (Stock: maxAccel and the bound speed stored as floats, the 2D speed itself used unrounded.)
	FLOAT maxAccel = appStoredFloat( (DOUBLE)AccelRate * TickAirControl );
	FVector Velocity2D = Velocity;
	Velocity2D.Z = 0;
	DOUBLE speed2d = Velocity2D.Size2D();
	if ( (speed2d < 10.0) && (TickAirControl > 0.f) ) //allow initial burst
		maxAccel = appStoredFloat( maxAccel + (10.0 - speed2d)/deltaTime );
	else if ( speed2d >= GroundSpeed )
	{
		if ( TickAirControl <= 0.05f )
			maxAccel = 1.f;
		else
			BoundSpeed = appStoredFloat( speed2d );
	}

	if ( !bAddedAcceleration && (appStoredFloat(Acceleration.SizeSquared()) > (DOUBLE)maxAccel * maxAccel) )
#else
	FLOAT maxAccel = AccelRate * TickAirControl;
	FVector Velocity2D = Velocity;
	Velocity2D.Z = 0;
	FLOAT speed2d = Velocity2D.Size2D();
	if ( (speed2d < 10.f) && (TickAirControl > 0.f) ) //allow initial burst
		maxAccel = maxAccel + (10 - speed2d)/deltaTime;
	else if ( speed2d >= GroundSpeed )
	{
		if ( TickAirControl <= 0.05f )
			maxAccel = 1.f;
		else
			BoundSpeed = speed2d;
	}

	if ( Acceleration.SizeSquared() > maxAccel * maxAccel )
#endif
	{
		Acceleration = Acceleration.SafeNormal();
		Acceleration *= maxAccel;
	}

	FLOAT remainingTime = deltaTime;
	FLOAT timeTick = 0.1f;
	FVector OldLocation = Location;

	while ( (remainingTime > 0.f) && (Iterations < 8) )
	{
		Iterations++;
		if (remainingTime > 0.05f)
			timeTick = Min(0.05f, remainingTime * 0.5f);
		else timeTick = remainingTime;

		remainingTime -= timeTick;
		OldLocation = Location;
		bJustTeleported = 0;

		FVector OldVelocity = Velocity;
#if U2_RETAIL
		Velocity = NewFallVelocity(OldVelocity,Acceleration + PhysicsVolume->Gravity,timeTick);
		if ( !bAddedAcceleration && (BoundSpeed != 0) )
#else
		Velocity = NewFallVelocity(OldVelocity,Acceleration + PhysicsVolume->Gravity + ConstantAcceleration,timeTick);
		if ( IsProbing(NAME_ModifyVelocity) )
			eventModifyVelocity(timeTick,OldVelocity);
		if ( Controller && Controller->bNotifyApex && (Velocity.Z <= 0.f) )
		{
			bJustTeleported = true;
			Controller->bNotifyApex = false;
			Controller->eventNotifyJumpApex();
			Controller->bJumpOverWall = false;
		}
		if ( BoundSpeed != 0 )
#endif
		{
			// using air control, so make sure not exceeding acceptable speed
			FVector Vel2D = Velocity;
			Vel2D.Z = 0;
#if U2_RETAIL
			if ( appStoredFloat(Vel2D.SizeSquared()) > (DOUBLE)BoundSpeed * BoundSpeed )
#else
			if ( Vel2D.SizeSquared() > BoundSpeed * BoundSpeed )
#endif
			{
				Vel2D = Vel2D.SafeNormal();
				Vel2D = Vel2D * BoundSpeed;
				Vel2D.Z = Velocity.Z;
				Velocity = Vel2D;
			}
		}
#if U2_RETAIL
		CapFallingVelocity( Velocity );
#endif

		FVector Adjusted = (Velocity + PhysicsVolume->ZoneVelocity) * timeTick;

		GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
		if ( bDeleteMe )
			return;
		else if ( Physics == PHYS_Swimming ) //just entered water
		{
			remainingTime = remainingTime + timeTick * (1.f - Hit.Time);
			startSwimming(OldLocation, OldVelocity, timeTick, remainingTime, Iterations);
			return;
		}
		else if ( Hit.Time < 1.f )
		{
			if (Hit.Normal.Z >= UCONST_MINFLOORZ)
			{
				remainingTime += timeTick * (1.f - Hit.Time);
				if (!bJustTeleported && (Hit.Time > 0.1f) && (Hit.Time * timeTick > 0.003f) )
					Velocity = (Location - OldLocation)/(timeTick * Hit.Time);
#if U2_RETAIL
				processLanded(Hit, remainingTime, Iterations);
#else
				processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
				return;
			}
			else
			{
				//check(!Hit.Normal.IsZero());
#if U2_RETAIL
				processHitWall(Hit);
#else
				if ( RealAcceleration.IsZero() && Cast<AAIController>(Controller) )
				{
					// try aircontrol push
					Acceleration = Velocity;
					Acceleration.Z = 0.f;
					Acceleration = Acceleration.SafeNormal();
					Acceleration *= AccelRate;
					RealAcceleration = Acceleration;
				}
				else
					processHitWall(Hit.Normal, Hit.Actor);
#endif
				FVector OldHitNormal = Hit.Normal;
#if U2_RETAIL
				// (Stock 0x103ecdd5: the dot product summed X, Z, Y; the normal's X and Y products, Delta's X before
				// the time factor and the time factor stored; the test sums Z, Y, X with Delta's Y unrounded.)
				DOUBLE WallDot = ((DOUBLE)Hit.Normal.X*Adjusted.X + (DOUBLE)Adjusted.Z*Hit.Normal.Z) + (DOUBLE)Hit.Normal.Y*Adjusted.Y;
				FLOAT NormalY = appStoredFloat( Hit.Normal.Y*WallDot );
				FLOAT NormalX = appStoredFloat( Hit.Normal.X*WallDot );
				DOUBLE SlideZ = Adjusted.Z - Hit.Normal.Z*WallDot;
				DOUBLE SlideY = (DOUBLE)Adjusted.Y - NormalY;
				FLOAT SlideX = appStoredFloat( (DOUBLE)Adjusted.X - NormalX );
				FLOAT TimeLeft = appStoredFloat( 1.0 - Hit.Time );
				DOUBLE DeltaY = SlideY*TimeLeft;
				FVector Delta( appStoredFloat( (DOUBLE)SlideX*TimeLeft ), appStoredFloat( DeltaY ), appStoredFloat( SlideZ*TimeLeft ) );

				if( (((DOUBLE)Adjusted.Z*Delta.Z + Adjusted.Y*DeltaY) + (DOUBLE)Delta.X*Adjusted.X) >= 0.0 )
#else
				FVector Delta = (Adjusted - Hit.Normal * (Adjusted | Hit.Normal)) * (1.f - Hit.Time);

				if( (Delta | Adjusted) >= 0.f )
#endif
				{
					//if ( Delta.Z > 0 ) // friction slows sliding up slopes
					//	Delta *= 0.5f;	// FIXME should this be gone forever?
					GetLevel()->MoveActor(this, Delta, Rotation, Hit);
					if (Hit.Time < 1.f) //hit second wall
					{
#if !U2_RETAIL
						if ( Hit.Normal.IsZero() )
							debugf(TEXT("Zero normal from hit actor %s"),Hit.Actor->GetName());
#endif
						//check(!Hit.Normal.IsZero());
						if ( Hit.Normal.Z >= UCONST_MINFLOORZ )
						{
							remainingTime = 0.f;
#if U2_RETAIL
							processLanded(Hit, remainingTime, Iterations);
#else
							processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
							return;
						}
#if U2_RETAIL
						processHitWall(Hit);
#else
						processHitWall(Hit.Normal, Hit.Actor);
#endif
						FVector DesiredDir = Adjusted.SafeNormal();
						TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
#if U2_RETAIL
						// (Stock: the normals' dot product summed Z, Y, X.)
						int bDitch = ( (OldHitNormal.Z > 0.f) && (Hit.Normal.Z > 0.f) && (Delta.Z == 0.f)
							&& ((((DOUBLE)OldHitNormal.Z*Hit.Normal.Z + (DOUBLE)OldHitNormal.Y*Hit.Normal.Y) + (DOUBLE)OldHitNormal.X*Hit.Normal.X) < 0.0) );
#else
						int bDitch = ( (OldHitNormal.Z > 0.f) && (Hit.Normal.Z > 0.f) && (Delta.Z == 0.f) && ((Hit.Normal | OldHitNormal) < 0.f) );
#endif
						GetLevel()->MoveActor(this, Delta, Rotation, Hit);
						if ( bDitch || (Hit.Normal.Z >= UCONST_MINFLOORZ) )
						{
							remainingTime = 0.f;
#if U2_RETAIL
							processLanded(Hit, remainingTime, Iterations);
#else
							processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
							return;
						}
					}
				}
				FLOAT OldZ = OldVelocity.Z;
				OldVelocity = (Location - OldLocation)/timeTick;
				OldVelocity.Z = OldZ;
			}
		}

		if ( !bJustTeleported )
		{
			// refine the velocity by figuring out the average actual velocity over the tick, and then the final velocity.
			// This particularly corrects for situations where level geometry affected the fall.
			Velocity = (Location - OldLocation)/timeTick - PhysicsVolume->ZoneVelocity; //actual average velocity
			if ( (Velocity.Z < OldVelocity.Z) || (OldVelocity.Z >= 0.f) )
				Velocity = 2 * Velocity - OldVelocity; //end velocity has 2* accel of avg
#if U2_RETAIL
			// (Stock: the squared speed stored as a float.)
			if (appStoredFloat(Velocity.SizeSquared()) > (DOUBLE)PhysicsVolume->TerminalVelocity * PhysicsVolume->TerminalVelocity)
#else
			if (Velocity.SizeSquared() > PhysicsVolume->TerminalVelocity * PhysicsVolume->TerminalVelocity)
#endif
			{
				Velocity = Velocity.SafeNormal();
				Velocity *= PhysicsVolume->TerminalVelocity;
			}
		}
	}

	Acceleration = RealAcceleration;
	unguard;
}

void AActor::physFalling(FLOAT deltaTime, INT Iterations)
{
	guard(AActor::physFalling);
	// Stock 0x103e8e30.

#if U2_RETAIL
	if ( Location.Z < Region.Zone->MinZ )
#else
	if ( Location.Z < (Region.Zone->bSoftKillZ ? Region.Zone->KillZ - 2500.f : Region.Zone->KillZ) )
#endif
	{
#if U2_RETAIL
		eventFellOutOfWorld();
#else
		eventFellOutOfWorld(Region.Zone->KillZType);
#endif
		return;
	}
#if U2_RETAIL
	if ( Region.ZoneNumber == 0 )
#else
	if ( (Region.ZoneNumber == 0) && !bIgnoreOutOfWorld )
#endif
	{
		// not in valid spot
		if ( (Role == ROLE_Authority)
#if U2_RETAIL
			&& (IsA(APickup::StaticClass()) || IsA(ADecoration::StaticClass()))
			&& !bCanFallOutOfWorld )
			debugf( NAME_Warning, TEXT("%s fell out of the world at %f %f %f!"), GetFullName(), Location.X, Location.Y, Location.Z );
		eventFellOutOfWorld();
#else
			&& (IsA(APickup::StaticClass()) || IsA(ADecoration::StaticClass())) )
			debugf( TEXT("%s fell out of the world at %f %f %f!"), GetFullName(), Location.X, Location.Y, Location.Z );
		eventFellOutOfWorld(KILLZ_None);
#endif
		return;
	}

	//bound acceleration, falling object has minimal ability to impact acceleration
	FVector RealAcceleration = Acceleration;
#if U2_RETAIL
	Acceleration += FallingAddedAcceleration;	// (what scripts add to a fall, Legend)
#endif
	FCheckResult Hit(1.f);
	FLOAT remainingTime = deltaTime;
	FLOAT timeTick = 0.1f;
	int numBounces = 0;
	FVector OldLocation = Location;

	while ( (remainingTime > 0.f) && (Iterations < 8) )
	{
		Iterations++;
		if (remainingTime > 0.05f)
			timeTick = Min(0.05f, remainingTime * 0.5f);
		else timeTick = remainingTime;

		remainingTime -= timeTick;
		OldLocation = Location;
		bJustTeleported = 0;

		FVector OldVelocity = Velocity;
		FLOAT NetBuoyancy = 0.f;
		FLOAT NetFluidFriction = 0.f;
		GetNetBuoyancy(NetBuoyancy, NetFluidFriction);

#if U2_RETAIL
		// (Stock 0x103e90a4 at the 53-bit x87, with its stores: each term and each velocity product stored.)
		DOUBLE Buoyancy = 1.0 - (DOUBLE)NetBuoyancy/Mass;
		FLOAT GravY = appStoredFloat( PhysicsVolume->Gravity.Y*Buoyancy );
		FLOAT GravX = appStoredFloat( PhysicsVolume->Gravity.X*Buoyancy );
		FLOAT SumX = appStoredFloat( (DOUBLE)GravX + Acceleration.X );
		FLOAT TermZ = appStoredFloat( (DOUBLE)appStoredFloat( (PhysicsVolume->Gravity.Z*Buoyancy + Acceleration.Z)*0.5 ) * timeTick );
		FLOAT TermY = appStoredFloat( ((DOUBLE)GravY + Acceleration.Y)*0.5*timeTick );
		FLOAT TermX = appStoredFloat( (DOUBLE)SumX*0.5*timeTick );
		DOUBLE Friction = 1.0 - (DOUBLE)NetFluidFriction*timeTick;
		FLOAT VelZ = appStoredFloat( OldVelocity.Z*Friction );
		FLOAT VelY = appStoredFloat( OldVelocity.Y*Friction );
		FLOAT VelX = appStoredFloat( OldVelocity.X*Friction );
		Velocity = FVector( VelX + TermX, VelY + TermY, VelZ + TermZ );
#else
		Velocity = OldVelocity * (1 - NetFluidFriction * timeTick)
				+ 0.5f * (Acceleration + PhysicsVolume->Gravity * (1.f - NetBuoyancy/Mass)) * timeTick;
#endif

#if U2_RETAIL
		CapFallingVelocity( Velocity );
#endif

		FVector Adjusted = (Velocity + PhysicsVolume->ZoneVelocity) * timeTick;

		GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
		if ( bDeleteMe )
			return;
#if !U2_RETAIL
		if ( (Hit.Time < 1.f) && ShrinkCollision(Hit.Actor) )
		{
			timeTick = timeTick * (1.f - Hit.Time);
			Adjusted = (Velocity + PhysicsVolume->ZoneVelocity) * timeTick;
			GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
		}
#endif
		if ( Hit.Time < 1.f )
		{
			ADecoration *D = Cast<ADecoration>(this);
			if ( D && Hit.Actor->IsA(APawn::StaticClass()) )
				D->numLandings = ::Max(0, D->numLandings - 1); 
			if (bBounce)
			{
#if U2_RETAIL
				eventHitWallEx( Hit );
#else
				eventHitWall(Hit.Normal, Hit.Actor);
#endif
				if ( Physics == PHYS_None )
					return;
				else if ( numBounces < 2 )
					remainingTime += timeTick * (1.f - Hit.Time);
				numBounces++;
			}
			else
			{
				if (Hit.Normal.Z >= UCONST_MINFLOORZ)
				{
					remainingTime += timeTick * (1.f - Hit.Time);
					if (!bJustTeleported && (Hit.Time > 0.1f) && (Hit.Time * timeTick > 0.003f) )
						Velocity = (Location - OldLocation)/(timeTick * Hit.Time);
#if U2_RETAIL
					processLanded(Hit, remainingTime, Iterations);
#else
					processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
					return;
				}
				else
				{
#if U2_RETAIL
					processHitWall(Hit);
#else
					processHitWall(Hit.Normal, Hit.Actor);
#endif
					FVector OldHitNormal = Hit.Normal;
#if U2_RETAIL
					// (Stock 0x103e93c9: the dot product summed X, Z, Y; the normal's X and Y products, Delta's X before
					// the time factor and the time factor stored; the test sums X, Z, Y.)
					DOUBLE WallDot = ((DOUBLE)Hit.Normal.X*Adjusted.X + (DOUBLE)Adjusted.Z*Hit.Normal.Z) + (DOUBLE)Hit.Normal.Y*Adjusted.Y;
					FLOAT NormalY = appStoredFloat( Hit.Normal.Y*WallDot );
					FLOAT NormalX = appStoredFloat( Hit.Normal.X*WallDot );
					DOUBLE SlideZ = Adjusted.Z - Hit.Normal.Z*WallDot;
					DOUBLE SlideY = (DOUBLE)Adjusted.Y - NormalY;
					FLOAT SlideX = appStoredFloat( (DOUBLE)Adjusted.X - NormalX );
					FLOAT TimeLeft = appStoredFloat( 1.0 - Hit.Time );
					FVector Delta( appStoredFloat( (DOUBLE)SlideX*TimeLeft ), appStoredFloat( SlideY*TimeLeft ), appStoredFloat( SlideZ*TimeLeft ) );
					if( (((DOUBLE)Delta.X*Adjusted.X + (DOUBLE)Adjusted.Z*Delta.Z) + (DOUBLE)Adjusted.Y*Delta.Y) >= 0.0 )
#else
					FVector Delta = (Adjusted - Hit.Normal * (Adjusted | Hit.Normal)) * (1.f - Hit.Time);
					if( (Delta | Adjusted) >= 0 )
#endif
					{
						if ( Delta.Z > 0 ) // friction slows sliding up slopes
							Delta *= 0.5;
						GetLevel()->MoveActor(this, Delta, Rotation, Hit);
						if (Hit.Time < 1.f) //hit second wall
						{
							if ( Hit.Normal.Z >= UCONST_MINFLOORZ )
							{
								remainingTime = 0.f;
#if U2_RETAIL
								processLanded(Hit, remainingTime, Iterations);
#else
								processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
								return;
							}
							else 
#if U2_RETAIL
								processHitWall(Hit);
#else
								processHitWall(Hit.Normal, Hit.Actor);
#endif
		
							FVector DesiredDir = Adjusted.SafeNormal();
							TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
							int bDitch = ( (OldHitNormal.Z > 0) && (Hit.Normal.Z > 0) && (Delta.Z == 0) && ((Hit.Normal | OldHitNormal) < 0) );
							GetLevel()->MoveActor(this, Delta, Rotation, Hit);
							if ( bDitch || (Hit.Normal.Z >= UCONST_MINFLOORZ) )
							{
								remainingTime = 0.f;
#if U2_RETAIL
								processLanded(Hit, remainingTime, Iterations);
#else
								processLanded(Hit.Normal, Hit.Actor, remainingTime, Iterations);
#endif
								return;
							}
						}
					}
					FLOAT OldZ = OldVelocity.Z;
					OldVelocity = (Location - OldLocation)/timeTick;
					OldVelocity.Z = OldZ;

					// (stock: the velocity is refined only after a wall was met, see 0x103e96d2)
#if U2_RETAIL
					if ( !bJustTeleported )
#else
				}
			}
		}

		if (!bBounce && !bJustTeleported)
#endif
					{
						// refine the velocity by figuring out the average actual velocity over the tick, and then the final velocity.
						// This particularly corrects for situations where level geometry affected the fall.
						Velocity = (Location - OldLocation)/timeTick - PhysicsVolume->ZoneVelocity; //actual average velocity
						if ( (Velocity.Z < OldVelocity.Z) || (OldVelocity.Z >= 0) )
							Velocity = 2 * Velocity - OldVelocity; //end velocity has 2* accel of avg
#if U2_RETAIL
						// (Stock: the squared speed stored as a float.)
						if (appStoredFloat(Velocity.SizeSquared()) > (DOUBLE)PhysicsVolume->TerminalVelocity * PhysicsVolume->TerminalVelocity)
#else
						if (Velocity.SizeSquared() > PhysicsVolume->TerminalVelocity * PhysicsVolume->TerminalVelocity)
#endif
						{
							Velocity = Velocity.SafeNormal();
							Velocity *= PhysicsVolume->TerminalVelocity;
#if U2_RETAIL
						}
					}
				}
#endif
			}
		}

	}

	Acceleration = RealAcceleration;
	unguard;
}

void APawn::startSwimming(FVector OldLocation, FVector OldVelocity, FLOAT timeTick, FLOAT remainingTime, INT Iterations)
{
	guard(APawn::startSwimming);
	if (!bBounce && !bJustTeleported)
	{
		if ( timeTick > 0.f )
			Velocity = (Location - OldLocation)/timeTick; //actual average velocity
		Velocity = 2 * Velocity - OldVelocity; //end velocity has 2* accel of avg
		if (Velocity.SizeSquared() > PhysicsVolume->TerminalVelocity * PhysicsVolume->TerminalVelocity)
		{
			Velocity = Velocity.SafeNormal();
			Velocity *= PhysicsVolume->TerminalVelocity;
		}
	}
	FVector End = findWaterLine(Location, OldLocation);
	FLOAT waterTime = 0.f;
	if (End != Location)
	{	
		waterTime = timeTick * (End - Location).Size()/(Location - OldLocation).Size();
		remainingTime += waterTime;
		FCheckResult Hit(1.f);
		GetLevel()->MoveActor(this, End - Location, Rotation, Hit);
	}
	if ((Velocity.Z > -160.f) && (Velocity.Z < 0)) //allow for falling out of water
		Velocity.Z = -80.f - Velocity.Size2D() * 0.7; //smooth bobbing
	if ( (remainingTime > 0.01f) && (Iterations < 8) )
		physSwimming(remainingTime, Iterations);

	unguard;
}

void APawn::physFlying(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physFlying);

	FVector AccelDir;

	// Stock 0x103e3440.
#if U2_RETAIL
	if ( bCollideWorld && (Region.ZoneNumber == 0) )
#else
	if ( bCollideWorld && (Region.ZoneNumber == 0) && !bIgnoreOutOfWorld )
#endif
	{
		// not in valid spot
		if ( !Controller || !Controller->bIsPlayer )
		{
#if U2_RETAIL
			if ( !bCanFallOutOfWorld )
				debugf( NAME_Warning, TEXT("%s flew out of the world at %f %f %f!"), GetFullName(), Location.X, Location.Y, Location.Z );
#else
			debugf( TEXT("%s flew out of the world!"), GetName());
#endif
			GetLevel()->DestroyActor( this );
		}
		return;
	}
	if ( Acceleration.IsZero() )
		AccelDir = Acceleration;
	else
		AccelDir = Acceleration.SafeNormal();

	calcVelocity(AccelDir, deltaTime, AirSpeed, 0.5f * PhysicsVolume->FluidFriction, 1, 0, 0);  

	Iterations++;
	FVector OldLocation = Location;
	bJustTeleported = 0;
	FVector ZoneVel;
	if ( IsHumanControlled() || (PhysicsVolume->ZoneVelocity.SizeSquared() > 90000) )
		ZoneVel = PhysicsVolume->ZoneVelocity;
	else
		ZoneVel = FVector(0,0,0);
	FVector Adjusted = (Velocity + ZoneVel) * deltaTime; 
	FCheckResult Hit(1.f);
	GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
	if (Hit.Time < 1.f) 
	{
		Floor = Hit.Normal;
		FVector GravDir = FVector(0,0,-1);
		if (PhysicsVolume->Gravity.Z > 0)
			GravDir.Z = 1;
		FVector DesiredDir = Adjusted.SafeNormal();
		FVector VelDir = Velocity.SafeNormal();
		FLOAT UpDown = GravDir | VelDir;
		if ( (Abs(Hit.Normal.Z) < 0.2f) && (UpDown < 0.5f) && (UpDown > -0.2f) )
		{
			FLOAT stepZ = Location.Z;
			stepUp(GravDir, DesiredDir, Adjusted * (1.f - Hit.Time), Hit);
			OldLocation.Z = Location.Z + (OldLocation.Z - stepZ);
		}
		else
		{
#if U2_RETAIL
			processHitWall(Hit);
#else
			processHitWall(Hit.Normal, Hit.Actor);
#endif
			//adjust and try again
			FVector OldHitNormal = Hit.Normal;
			FVector Delta = (Adjusted - Hit.Normal * (Adjusted | Hit.Normal)) * (1.f - Hit.Time);
			if( (Delta | Adjusted) >= 0 )
			{
				GetLevel()->MoveActor(this, Delta, Rotation, Hit);
				if (Hit.Time < 1.f) //hit second wall
				{
#if U2_RETAIL
					processHitWall(Hit);
#else
					processHitWall(Hit.Normal, Hit.Actor);
#endif
					TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
					GetLevel()->MoveActor(this, Delta, Rotation, Hit);
				}
			}
		}
	}
	else
		Floor = FVector(0.f,0.f,1.f);

	if ( !bJustTeleported && !bNoVelocityUpdate )
		Velocity = (Location - OldLocation) / deltaTime;
	bNoVelocityUpdate = 0;
	unguard;
}

/* Swimming uses gravity - but scaled by (mass - buoyancy)/mass
This is used only by pawns 
*/
FLOAT APawn::Swim(FVector Delta, FCheckResult &Hit)
{
	guard(APawn::Swim);
	FVector Start = Location;
	FLOAT airTime = 0.f;
	GetLevel()->MoveActor(this, Delta, Rotation, Hit);

	if ( !PhysicsVolume->bWaterVolume ) //then left water
	{
		FVector End = findWaterLine(Start, Location);
		if (End != Location)
		{
			airTime = (End - Location).Size()/Delta.Size();
			if ( ((Location - Start) | (End - Location)) > 0.f )
				airTime = 0.f;
			GetLevel()->MoveActor(this, End - Location, Rotation, Hit);
		}
	}
	return airTime;
	unguard;
}

//get as close to waterline as possible, staying on same side as currently
FVector APawn::findWaterLine(FVector InWater, FVector OutofWater)
{
	guard(APawn::findWaterLine);

	FCheckResult Hit(1.f);
	FMemMark Mark(GMem);
	FCheckResult* FirstHit = GetLevel()->MultiLineCheck
	(
		GMem,
		InWater,
		OutofWater,
		FVector(0,0,0),
		Level,
		TRACE_Volumes | TRACE_World,
		this
	);

	// Skip owned actors and return the one nearest actor.
	for( FCheckResult* Check = FirstHit; Check!=NULL; Check=Check->GetNext() )
	{
		if( !IsOwnedBy( Check->Actor ) )
		{
			if( Check->Actor->bWorldGeometry )
				return OutofWater;		// never hit a water volume
			else 
			{
				APhysicsVolume *W = Cast<APhysicsVolume>(Check->Actor);
				if ( W && W->bWaterVolume )
				{
					FVector Dir = InWater - OutofWater;
					Dir = Dir.SafeNormal();
					if ( W == PhysicsVolume )
						return Check->Location + 0.1f * Dir;
					else
						return Check->Location - 0.1f * Dir;
				}
			}
		}
	}
	Mark.Pop();
	return OutofWater;
	unguard;
}

/*
GetNetBuoyancy()
determine how deep in water actor is standing:
0 = not in water,
1 = fully in water
*/
void AActor::GetNetBuoyancy(FLOAT &NetBuoyancy, FLOAT &NetFluidFriction)
{
	guard(AActor::GetNetBuoyancy);

#if U2_RETAIL
	// As the stock (0x103e3ad0): in a water volume the immersed part of the collision height; elsewhere half of the
	// most immersed part in any touched physics volume's brush (a line down the collision height from its top), with
	// that volume's fluid friction. Nothing is set when no such volume is touched.
	FCheckResult Hit(1.f);
	APhysicsVolume* FrictionVolume = NULL;
	DOUBLE Depth;
	FVector Top( Location.X, Location.Y, Location.Z + CollisionHeight ),
			Bottom( Location.X, Location.Y, Location.Z - CollisionHeight );
	if( !PhysicsVolume->bWaterVolume )
	{
		FLOAT MinTime = 1.f;
		for( INT i=0; i<Touching.Num(); i++ )
		{
			APhysicsVolume* Volume = Cast<APhysicsVolume>(Touching(i));
			if( Volume && Volume->Brush )
			{
				// (The stock passes the actor's own physics volume as the owner.)
				Volume->Brush->LineCheck( Hit, PhysicsVolume, Bottom, Top, FVector(0,0,0), 0, 0 );
				if( Hit.Time < MinTime )
				{
					FrictionVolume = Volume;
					MinTime = Hit.Time;
				}
			}
		}
		Depth = (1.0 - MinTime) * 0.5;
	}
	else
	{
		FrictionVolume = PhysicsVolume;
		Depth = 1.0;
		if( PhysicsVolume->Brush )
		{
			PhysicsVolume->Brush->LineCheck( Hit, PhysicsVolume, Bottom, Top, FVector(0,0,0), 0, 0 );
			if( Hit.Time != 1.f )
				Depth = 1.0 - Hit.Time;
		}
	}
	if( FrictionVolume )
	{
		NetBuoyancy = Depth * Buoyancy;
		NetFluidFriction = Depth * FrictionVolume->FluidFriction;
	}
#else
	APhysicsVolume *WaterVolume = NULL;
	FLOAT depth = 0.f;

	if ( PhysicsVolume->bWaterVolume )
	{
		WaterVolume = PhysicsVolume;
		if ( (CollisionHeight == 0.f) || (Buoyancy == 0.f) )
			depth = 1.f;
		else
		{
			FCheckResult Hit(1.f);
		    if ( PhysicsVolume->Brush )
			    PhysicsVolume->Brush->LineCheck(Hit,PhysicsVolume,
									    Location - FVector(0.f,0.f,CollisionHeight),
									    Location + FVector(0.f,0.f,CollisionHeight),
									    FVector(0.f,0.f,0.f),
									    0, 0);
		    if ( Hit.Time == 1.f )
			    depth = 1.f;
		    else
			    depth = (1.f - Hit.Time);
		}
	}
	if ( WaterVolume )
	{
		NetBuoyancy = Buoyancy * depth;
		NetFluidFriction = WaterVolume->FluidFriction * depth;
	}
	else if ( PhysicsVolume->Gravity.Z != Level->GetDefaultPhysicsVolume()->Gravity.Z )// FIXME THIS IS A BUG LEFT IN TO KEEP FALLING BEHAVIOUR CONSISTENT WITH PREVIOUS VERSIONS
	{
		NetBuoyancy = 0.5f * Buoyancy;
		NetFluidFriction = 0.5f * PhysicsVolume->FluidFriction;
	}
#endif
	unguard;
}

/* 
Encompasses()
returns true if point is within the volume
*/
INT AVolume::Encompasses(FVector point)
{
	guard(AVolume::Encompasses);

	if ( !Brush )
		return 0;
	FCheckResult Hit(1.f);
//	debugf(TEXT("%s brush pointcheck %d at %f %f %f"),GetName(),!Brush->PointCheck(Hit,this,	point, FVector(0.f,0.f,0.f), 0), point.X, point.Y,point.Z);
	return !Brush->PointCheck(Hit,this,	point, FVector(0.f,0.f,0.f), 0); 
	unguard;
}

void APawn::physSwimming(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physSwimming);

	FLOAT NetBuoyancy = 0.f;
	FLOAT NetFluidFriction  = 0.f;
	GetNetBuoyancy(NetBuoyancy, NetFluidFriction);
	if ( (Velocity.Z > 100.f) && (Buoyancy != 0.f) )
	{
		//damp positive Z out of water
		Velocity.Z = Velocity.Z * NetBuoyancy/Buoyancy;
	}

	Iterations++;
	FVector OldLocation = Location;
	bJustTeleported = 0;
	FVector AccelDir;
	if ( Acceleration.IsZero() )
		AccelDir = Acceleration;
	else
		AccelDir = Acceleration.SafeNormal();
	calcVelocity(AccelDir, deltaTime, WaterSpeed, 0.5f * PhysicsVolume->FluidFriction, 1, 0, 1);  
	FLOAT velZ = Velocity.Z;
	FVector ZoneVel;
	if ( IsHumanControlled() || (PhysicsVolume->ZoneVelocity.SizeSquared() > 90000) )
	{
		// Add effect of velocity zone
		// Rather than constant velocity, hacked to make sure that velocity being clamped when swimming doesn't 
		// cause the zone velocity to have too much of an effect at fast frame rates

		ZoneVel = PhysicsVolume->ZoneVelocity * 25 * deltaTime;
	}
	else
		ZoneVel = FVector(0,0,0);
	FVector Adjusted = (Velocity + ZoneVel) * deltaTime; 
	FCheckResult Hit(1.f);
	FLOAT remainingTime = deltaTime * Swim(Adjusted, Hit);

	if (Hit.Time < 1.f)
	{
		Floor = Hit.Normal;
		FVector GravDir = FVector(0,0,-1);
		if (PhysicsVolume->Gravity.Z > 0)
			GravDir.Z = 1;
		FVector DesiredDir = Adjusted.SafeNormal();
		FVector VelDir = Velocity.SafeNormal();
		FLOAT UpDown = GravDir | VelDir;
		if ( (Abs(Hit.Normal.Z) < 0.2f) && (UpDown < 0.5f) && (UpDown > -0.2f) )
		{
			FLOAT stepZ = Location.Z;
			stepUp(GravDir, DesiredDir, Adjusted * (1.f - Hit.Time), Hit);
			OldLocation.Z = Location.Z + (OldLocation.Z - stepZ);
		}
		else
		{
#if U2_RETAIL
			processHitWall(Hit);
#else
			processHitWall(Hit.Normal, Hit.Actor);
#endif
			//adjust and try again
			FVector OldHitNormal = Hit.Normal;
			FVector Delta = (Adjusted - Hit.Normal * (Adjusted | Hit.Normal)) * (1.f - Hit.Time);
			if( (Delta | Adjusted) >= 0 )
			{
				remainingTime = remainingTime * (1.f - Hit.Time) * Swim(Delta, Hit);
				if(Hit.Time < 1.f) //hit second wall
				{
#if U2_RETAIL
					processHitWall(Hit);
#else
					processHitWall(Hit.Normal, Hit.Actor);
#endif
					TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
					remainingTime = remainingTime * (1.f - Hit.Time) * Swim(Delta, Hit);
				}
			}
		}
	}
	else 
		Floor = FVector(0.f,0.f,1.f);

	if (!bJustTeleported && (remainingTime < deltaTime))
	{
		int bWaterJump = !PhysicsVolume->bWaterVolume; 
		if (bWaterJump)
			velZ = Velocity.Z;
		if ( !bNoVelocityUpdate )
			Velocity = (Location - OldLocation) / (deltaTime - remainingTime);
		bNoVelocityUpdate = 0;
		if (bWaterJump)
			Velocity.Z = velZ;
	}

	if ( !PhysicsVolume->bWaterVolume )
	{
		if (Physics == PHYS_Swimming)
			setPhysics(PHYS_Falling); //in case script didn't change it (w/ zone change)
		if ((Velocity.Z < 160.f) && (Velocity.Z > 0)) //allow for falling out of water
			Velocity.Z = 40.f + Velocity.Size2D() * 0.4; //smooth bobbing
	}

	//may have left water - if so, script might have set new physics mode
	if ( Physics != PHYS_Swimming )
		startNewPhysics(remainingTime, Iterations);

	unguard;
}

/* PhysProjectile is tailored for projectiles 
*/
// Stock 0x103e9af0.
void AActor::physProjectile(FLOAT deltaTime, INT Iterations)
{
	guard(AActor::physProjectile);

#if U2_RETAIL
	if ( Location.Z < Region.Zone->MinZ )
#else
	if ( Location.Z < (Region.Zone->bSoftKillZ ? Region.Zone->KillZ - 2500.f : Region.Zone->KillZ) )
#endif
	{
#if U2_RETAIL
		eventFellOutOfWorld();
#else
		eventFellOutOfWorld(Region.Zone->KillZType);
#endif
		return;
	}

	FLOAT remainingTime = deltaTime;
	INT numBounces = 0;

#if U2_RETAIL
	if ( (Region.ZoneNumber == 0) && !bAllowClipping )
#else
	if ( (Region.ZoneNumber == 0) && !bIgnoreOutOfWorld )
#endif
	{
		GetLevel()->DestroyActor( this );
		return;
	}

	FVector OldLocation = Location;
	bJustTeleported = 0;
	FCheckResult Hit(1.f);
#if !U2_RETAIL
	if ( bCollideActors )
	{
		AProjectile *Proj = Cast<AProjectile>(this);
		if ( Proj && Proj->ZeroCollider )
		{
			UBOOL bStillTouching = false;
			for ( INT i=0; i<Touching.Num(); i++ )
				if ( Touching(i) == Proj->ZeroCollider )
				{
					bStillTouching = true;
					break;
				}
			if ( !bStillTouching )
			{
				Proj->ZeroCollider = NULL;
				SetCollisionSize(GetClass()->GetDefaultActor()->CollisionRadius,GetClass()->GetDefaultActor()->CollisionHeight);
			}

		}
	}
#endif

	while ( remainingTime > 0.f )
	{
		Iterations++;

		// (the stock code multiplies by a fluid friction that is the constant 0)
#if U2_RETAIL
		Velocity = Velocity * (1.f - 0.f * remainingTime) + Acceleration * remainingTime;
#else
		if ( !Acceleration.IsZero() )
		{
			//debugf(TEXT("%s has acceleration!"),GetName());
			Velocity = Velocity	+ Acceleration * remainingTime;
#endif
		BoundProjectileVelocity();
#if !U2_RETAIL
		}
#endif

		FLOAT timeTick = remainingTime;
		remainingTime = 0.f;
		FVector Adjusted = Velocity * deltaTime; 
		Hit.Time = 1.f;
		GetLevel()->MoveActor(this, Adjusted, Rotation, Hit);
		
		if( Hit.Time<1.f && !bDeleteMe && !bJustTeleported )
		{
#if U2_RETAIL
			eventHitWallEx( Hit );
#else
			if ( ShrinkCollision(Hit.Actor) )
				remainingTime = timeTick * (1.f - Hit.Time);
			else
			{
				eventHitWall(Hit.Normal, Hit.Actor);
#endif
			if (bBounce)
			{
				if (numBounces < 2)
					remainingTime = timeTick * (1.f - Hit.Time);
				numBounces++;
				if (Physics == PHYS_Falling)
					physFalling(remainingTime, Iterations);
			}
		}
	}

#if U2_RETAIL
	if ( !bBounce && !bJustTeleported )
		Velocity = (Location - OldLocation) / deltaTime;
#else
	}
#endif

	unguard;
}

void AActor::BoundProjectileVelocity()
{
	guard(AActor::BoundProjectileVelocity);

	if ( !Acceleration.IsZero() && (Velocity.SizeSquared() > Acceleration.SizeSquared()) )
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= Acceleration.Size();
	}
	unguard;
}
void AProjectile::BoundProjectileVelocity()
{
	guard(AProjectile::BoundProjectileVelocity);

	if ( Velocity.SizeSquared() > MaxSpeed * MaxSpeed )
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= MaxSpeed;
	}
	unguard;
}

/*
Move only in ClimbDir or -1 * ClimbDir, but also push into LookDir.
If leave ladder volume, then step pawn up onto ledge.
If hit ground, then change to walking
*/
void APawn::physLadder(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physLadder);

	Iterations++;
	FLOAT remainingTime = deltaTime;
	ALadderVolume *OldLadder = OnLadder;
	Velocity = FVector(0.f,0.f,0.f);

	if ( OnLadder && Controller && !Acceleration.IsZero() )
	{
		FCheckResult Hit(1.f);
		UBOOL bClimbUp = ((Acceleration | (OnLadder->ClimbDir + OnLadder->LookDir)) > 0.f);
		// First, push into ladder
		if ( !OnLadder->bNoPhysicalLadder && bClimbUp )
		{
			Velocity = OnLadder->LookDir * GroundSpeed;
			GetLevel()->MoveActor(this, OnLadder->LookDir * remainingTime * GroundSpeed, Rotation, Hit); 
			remainingTime = remainingTime * (1.f - Hit.Time);
			if ( !OnLadder )
			{
				if ( PhysicsVolume->bWaterVolume )
					setPhysics(PHYS_Swimming);
				else
					setPhysics(PHYS_Walking);
				startNewPhysics(remainingTime, Iterations);
				return;
			}
			if ( remainingTime == 0.f )
				return;
		}

		Velocity = OnLadder->ClimbDir * LadderSpeed;
		if ( !bClimbUp )
			Velocity *= -1.f;
		FVector MoveDir = Velocity * remainingTime;

		// move along ladder
		GetLevel()->MoveActor(this, MoveDir, Rotation, Hit);
		remainingTime = remainingTime * (1.f - Hit.Time);

		if ( !OnLadder )
		{
			//Moved out of ladder, try to step onto ledge
			if ( (MoveDir | PhysicsVolume->Gravity) > 0.f )
			{
				setPhysics(PHYS_Falling);
				return;
			}
			FVector Out = MoveDir.SafeNormal();
			Out *= 1.1f * CollisionHeight;
			GetLevel()->MoveActor(this, Out, Rotation, Hit);
			GetLevel()->MoveActor(this, 0.5f * OldLadder->LookDir * CollisionRadius, Rotation, Hit);
			GetLevel()->MoveActor(this, -1.f * (Out + MoveDir), Rotation, Hit);
			GetLevel()->MoveActor(this, (-0.5f * CollisionRadius + 3.f) * OldLadder->LookDir , Rotation, Hit);
			Velocity = FVector(0,0,0);
			if ( PhysicsVolume->bWaterVolume )
				setPhysics(PHYS_Swimming);
			else
				setPhysics(PHYS_Walking);
			startNewPhysics(remainingTime, Iterations);
			return;
		}	
		else if ( (Hit.Time < 1.f) && Hit.Actor->bWorldGeometry )
		{
			// hit ground
			FVector OldLocation = Location;
			MoveDir = OnLadder->LookDir * GroundSpeed * remainingTime;
			if ( !bClimbUp )
				MoveDir *= -1.f;

			// try to move along ground
			GetLevel()->MoveActor(this, MoveDir, Rotation, Hit);
			if ( Hit.Time < 1.f )
			{
				FVector GravDir = FVector(0,0,-1);
				if (PhysicsVolume->Gravity.Z > 0)
					GravDir.Z = 1;
				FVector DesiredDir = MoveDir.SafeNormal();
				stepUp(GravDir, DesiredDir, MoveDir, Hit);
				if ( OnLadder && (Physics != PHYS_Ladder) )
					setPhysics(PHYS_Ladder);
			}
			Velocity = (Location - OldLocation)/remainingTime;
		}
		else if ( !OnLadder->bNoPhysicalLadder && !bClimbUp )
		{
			FVector ClimbDir = OnLadder->ClimbDir;
			FVector PushDir = OnLadder->LookDir;
			GetLevel()->MoveActor(this, -1.f * ClimbDir * UCONST_MAXSTEPHEIGHT, Rotation, Hit); 
			FLOAT Dist = Hit.Time * UCONST_MAXSTEPHEIGHT;
			if ( Hit.Time == 1.f )
				GetLevel()->MoveActor(this, PushDir * deltaTime * GroundSpeed, Rotation, Hit); 
			GetLevel()->MoveActor(this, ClimbDir * Dist, Rotation, Hit); 
			if ( !OnLadder )
			{
				if ( PhysicsVolume->bWaterVolume )
					setPhysics(PHYS_Swimming);
				else
					setPhysics(PHYS_Walking);
			}
		}
	}
	
	if ( !Controller )
		setPhysics(PHYS_Falling);

	unguard;
}

/*
physSpider()

*/
#ifdef __GNUG__
int APawn::checkFloor(FVector Dir, FCheckResult &Hit)
#else
inline int APawn::checkFloor(FVector Dir, FCheckResult &Hit)
#endif
{
	GetLevel()->SingleLineCheck(Hit, 0, Location - UCONST_MAXSTEPHEIGHT * Dir, Location, TRACE_World, GetCylinderExtent());
	if (Hit.Time < 1.f)
	{
		SetBase(Hit.Actor, Hit.Normal);
		return 1;
	}
	return 0;
}

/* findNewFloor()
Helper function used by PHYS_Spider for determining what wall or floor to crawl on
*/
int APawn::findNewFloor(FVector OldLocation, FLOAT deltaTime, FLOAT remainingTime, int Iterations)
{
	guard(APawn::findNewFloor);

	//look for floor
	FCheckResult Hit(1.f);
	//debugf("Find new floor for %s", GetFullName());
	if ( checkFloor(FVector(0,0,1), Hit) )
		return 1;
	if ( checkFloor(FVector(0,1,0), Hit) )
		return 1;
	if ( checkFloor(FVector(0,-1,0), Hit) )
		return 1;
	if ( checkFloor(FVector(1,0,0), Hit) )
		return 1;
	if ( checkFloor(FVector(-1,0,0), Hit) )
		return 1;
	if ( checkFloor(FVector(0,0,-1), Hit) )
		return 1;

	// Fall
#if U2_RETAIL
	eventBeginFalling();
#else
	eventFalling();
#endif
	if (Physics == PHYS_Spider)
		setPhysics(PHYS_Falling); //default if script didn't change physics
	if (Physics == PHYS_Falling)
	{
		FLOAT velZ = Velocity.Z;
		if (!bJustTeleported && (deltaTime > remainingTime))
			Velocity = (Location - OldLocation)/(deltaTime - remainingTime);
		Velocity.Z = velZ;
		if (remainingTime > 0.005f)
			physFalling(remainingTime, Iterations);
	}

	return 0;

	unguard;
}

void APawn::SpiderstepUp(FVector DesiredDir, FVector Delta, FCheckResult &Hit)
{
	guard(APawn::SpiderstepUp);

	FVector Down = -1.f * Floor * UCONST_MAXSTEPHEIGHT;

	if ( (Floor | Hit.Normal) < 0.1 )
	{
		// step up - treat as vertical wall 
		GetLevel()->MoveActor(this, -1 * Down, Rotation, Hit); 
		GetLevel()->MoveActor(this, Delta, Rotation, Hit);
	}
	else // walk up slope
	{
		Floor = Hit.Normal;
		Down = -1.f * Floor * UCONST_MAXSTEPHEIGHT;
		FLOAT Dist = Delta.Size();
		GetLevel()->MoveActor(this, Delta + FVector(0,0,Dist*Hit.Normal.Z), Rotation, Hit); 
	}

	if (Hit.Time < 1.f)
	{
		if ( ((Floor | Hit.Normal) < 0.1) && (Hit.Time * Delta.SizeSquared() > 144.f) )
		{
			// try another step
			GetLevel()->MoveActor(this, Down, Rotation, Hit);
			SpiderstepUp(DesiredDir, Delta * (1 - Hit.Time), Hit);
			return;
		}

		// Found a new floor
		FVector OldFloor = Floor;
		Floor = Hit.Normal;
		Down = -1.f * Floor * UCONST_MAXSTEPHEIGHT;

		//adjust and try again
		Hit.Normal.Z = 0;	// treat barrier as vertical;
		Hit.Normal = Hit.Normal.SafeNormal();
		FVector OriginalDelta = Delta;
		FVector OldHitNormal = Hit.Normal;

		FVector CrossY = Floor ^ OldFloor;
		CrossY.Normalize();
		FVector VecX = CrossY ^ OldFloor;
		VecX.Normalize();
		FLOAT X = VecX | Delta;
		FLOAT Y = CrossY | Delta;
		FLOAT Z = OldFloor | Delta;
		VecX = CrossY ^ Floor;
		Delta = X * VecX + Y * CrossY + Z * Floor;

		if( (Delta | OriginalDelta) >= 0 )
		{
			GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			if (Hit.Time < 1.f)
			{
#if U2_RETAIL
				processHitWall(Hit);
#else
				processHitWall(Hit.Normal, Hit.Actor);
#endif
				if ( Physics == PHYS_Falling )
					return;
				TwoWallAdjust(DesiredDir, Delta, Hit.Normal, OldHitNormal, Hit.Time);
				GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			}
		}
	}
	GetLevel()->MoveActor(this, Down, Rotation, Hit);
	unguard;
}

void APawn::physSpider(FLOAT deltaTime, INT Iterations)
{
	guard(APawn::physSpider);

	if ( !Controller )
		return;
	if ( Floor.IsNearlyZero() && !findNewFloor(Location, deltaTime, deltaTime, Iterations) )
		return;

	// calculate velocity
	FVector AccelDir;
	if ( Acceleration.IsZero() ) 
	{
		AccelDir = Acceleration;
		FVector OldVel = Velocity;
		Velocity = Velocity - (2 * Velocity) * deltaTime * PhysicsVolume->GroundFriction; //don't drift to a stop, brake
		if ((OldVel | Velocity) < 0.f) //brake to a stop, not backwards
			Velocity = Acceleration;
	}
	else
	{
		AccelDir = Acceleration.SafeNormal();
		FLOAT VelSize = Velocity.Size();
		if (Acceleration.SizeSquared() > AccelRate * AccelRate)
			Acceleration = AccelDir * AccelRate;
		Velocity = Velocity - (Velocity - AccelDir * VelSize) * deltaTime * PhysicsVolume->GroundFriction;  
	}

	Velocity = Velocity + Acceleration * deltaTime;
	// only move along plane of floor
	Velocity = Velocity - Floor * (Floor | Velocity);

	FLOAT maxSpeed = GroundSpeed * DesiredSpeed;
	Iterations++;

	if (Velocity.SizeSquared() > maxSpeed * maxSpeed)
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= maxSpeed;
	}
	FVector DesiredMove = Velocity;

	//-------------------------------------------------------------------------------------------
	//Perform the move
	FCheckResult Hit(1.f);
	FVector OldLocation = Location;
	bJustTeleported = 0;

	FLOAT remainingTime = deltaTime;
	FLOAT timeTick;
	FLOAT MaxStepHeightSq = UCONST_MAXSTEPHEIGHT * UCONST_MAXSTEPHEIGHT;
	while ( (remainingTime > 0.f) && (Iterations < 8) )
	{
		Iterations++;
		// subdivide moves to be no longer than 0.05 seconds for players, or no longer than the collision radius for non-players
		if ( (remainingTime > 0.05f) && (IsHumanControlled() ||
			(DesiredMove.SizeSquared() * remainingTime * remainingTime > Min(CollisionRadius * CollisionRadius, MaxStepHeightSq))) )
				timeTick = Min(0.05f, remainingTime * 0.5f);
		else timeTick = remainingTime;
		remainingTime -= timeTick;
		FVector Delta = timeTick * DesiredMove;
		FVector subLoc = Location;
		int bZeroMove = Delta.IsNearlyZero();

		if ( bZeroMove )
		{
			remainingTime = 0;
			// if not moving, quick check if still on valid floor
			FVector Foot = Location - CollisionHeight * Floor;
			GetLevel()->SingleLineCheck( Hit, this, Foot - 20 * Floor, Foot, TRACE_World );
			FLOAT FloorDist = Hit.Time * 20;
			bZeroMove = ((Base == Hit.Actor) && (FloorDist <= MAXFLOORDIST + CYLINDERREPULSION) && (FloorDist >= MINFLOORDIST + CYLINDERREPULSION));
		}
		else
		{
			// try to move forward
			GetLevel()->MoveActor(this, Delta, Rotation, Hit);
			if (Hit.Time < 1.f) 
			{
				// hit a barrier, try to step up
				FVector DesiredDir = Delta.SafeNormal();
				SpiderstepUp(DesiredDir, Delta * (1.f - Hit.Time), Hit);
			}

			if ( Physics == PHYS_Swimming ) //just entered water
			{
				startSwimming(OldLocation, Velocity, timeTick, remainingTime, Iterations);
				return;
			}
		}

		if ( !bZeroMove )
		{
			//drop to floor
			GetLevel()->SingleLineCheck( Hit, this, Location - Floor * (UCONST_MAXSTEPHEIGHT + 2.f), Location, TRACE_AllBlocking, GetCylinderExtent() );
			if ( Hit.Time == 1.f )
			{
				GetLevel()->MoveActor(this, -8.f * Floor, Rotation, Hit);
				// find new floor or fall
				if ( !findNewFloor(Location, deltaTime, deltaTime, Iterations) )
					return;
			}
			else
			{
				Floor = Hit.Normal;
				GetLevel()->MoveActor(this, -1.f * Floor * (UCONST_MAXSTEPHEIGHT + 2.f), Rotation, Hit);
				if ( Hit.Actor != Base )
					SetBase(Hit.Actor, Hit.Normal);
			}
		}
	}

	// make velocity reflect actual move
	if (!bJustTeleported)
		Velocity = (Location - OldLocation) / deltaTime;
 	unguard;
}

void AActor::physTrailer(FLOAT deltaTime)
{
	guard(AActor::physTrailer);

	FRotator trailRot;

	if ( !Owner )
		return;
#if !U2_RETAIL
	if( Base ) 
		return;
#endif

	// Stock 0x103e5590.
	if ( DrawType == DT_Sprite )
	{
		if ( bTrailerPrePivot )
			GetLevel()->FarMoveActor(this, Owner->Location + PrePivot, 0, 1);
		else if (bTrailerSameRotation )
			GetLevel()->FarMoveActor(this, Owner->Location - Mass * Owner->Rotation.Vector(), 0, 1);
		else
			GetLevel()->FarMoveActor(this, Owner->Location, 0, 1);
		return;
	}
	GetLevel()->FarMoveActor(this, Owner->Location, 0, 1);
	FCheckResult Hit(1.f);
#if !U2_RETAIL
	if (bTrailerAllowRotation)
        return;
#endif

	if ( bTrailerSameRotation )
		trailRot = Owner->Rotation;
	else if ( Owner->Velocity.IsNearlyZero() )
		trailRot = FRotator(16384,0,0);
	else
		trailRot = (-1 * Owner->Velocity).Rotation();

	GetLevel()->MoveActor(this, FVector(0,0,0), trailRot, Hit);
	unguard;
}

void AActor::physRootMotion(FLOAT deltaTime)
{
	guard(AActor::physRootMotion);

	USkeletalMesh *SkM = Cast<USkeletalMesh>(Mesh);
	if ( !SkM )
	{
		Velocity = FVector(0,0,0);
		Acceleration = Velocity;
		return;
	}
	SkM->MeshGetInstance(this);
	USkeletalMeshInstance *SkMInstance = Cast<USkeletalMeshInstance>(MeshInstance);

	if ( !SkMInstance )
	{
		Velocity = FVector(0,0,0);
		Acceleration = Velocity;
		return;
	}
	FVector OldLocation = Location;
	INT OldbCollideWorld = bCollideWorld;
	bCollideWorld = 0;
	FCheckResult Hit(1.f);

	//GetLevel()->MoveActor(this, SkMInstance->GetRootLocationDelta(), Rotation + SkMInstance->GetRootRotationDelta(), Hit);

	if (!bJustTeleported)
		Velocity = (Location - OldLocation) / deltaTime;
	bCollideWorld = OldbCollideWorld;
	
	unguard;
}

