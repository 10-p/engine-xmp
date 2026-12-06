/*=============================================================================
	UnVehicle.cpp: Vehicle physics implementation

	Copyright 2000 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Steven Polge 7/00

	The retail Unreal II's AVehicle (a pawn with parts): its two functions, as
	the stock Engine.dll has them (0x1046f720 and 0x1046f910). They are Epic's
	of that time, which the Unreal Tournament 2003 source still has.
=============================================================================*/

#include "EnginePrivate.h"

#if U2_RETAIL
void AVehicle::performPhysics(FLOAT DeltaSeconds)
#else
int AVehicle::pointReachable(FVector aPoint, int bKnowVisible)
#endif
{
#if U2_RETAIL
	guard(AVehicle::performPhysics);

	clock(XLevel->PhysicsCycles);

	FVector OldVelocity = Velocity;
	OldZ = Location.Z;	// used for eyeheight smoothing

	bSimulateGravity = false;

	if ( bActivated )
	{
		// change position
		switch (Physics)
		{
			case PHYS_Falling: physFalling(DeltaSeconds, 0); bSimulateGravity = true; break;
			case PHYS_Flying: physFlying(DeltaSeconds, 0); break;
		}

		// rotate
		if ( Controller  && !bInterpolating
			&& (bCrawler || IsHumanControlled() || (Rotation != DesiredRotation) || (RotationRate.Roll > 0)) ) 
				physicsRotation(DeltaSeconds, OldVelocity);
	}
	//else if ( Physics != PHYS_None )
	//	setPhysics(PHYS_None);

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

	unclock(XLevel->PhysicsCycles);
#else
	guard(AVehicle::pointReachable);

	return true;
#endif
	unguard;
}

#if U2_RETAIL
void AVehicle::physicsRotation(FLOAT deltaTime, FVector OldVelocity)
#else
int AVehicle::actorReachable(AActor *Other, UBOOL bKnowVisible, UBOOL bNoAnchorCheck)
#endif
{
#if U2_RETAIL
	guard(AVehicle::physicsRotation);

	// Accumulate a desired new rotation.
	FRotator NewRotation = Rotation;	

	int deltaYaw = (INT) (RotationRate.Yaw * deltaTime);
	bRotateToDesired = 1; //Pawns always have a "desired" rotation
	bFixedRotationDir = 0;

	if ( !IsHumanControlled() )
#else
	guard(AVehicle::actorReachable);

	return true;
	unguard;
}

UBOOL AVehicle::moveToward(const FVector &Dest, AActor *GoalActor )
#endif
	{
		//YAW 
#if U2_RETAIL
		if ( DesiredRotation.Yaw != NewRotation.Yaw )
			NewRotation.Yaw = fixedTurn(NewRotation.Yaw, DesiredRotation.Yaw, deltaYaw);

		//PITCH

		if ( !bCrawler && (DesiredRotation.Pitch != NewRotation.Pitch) )
			NewRotation.Pitch = fixedTurn(NewRotation.Pitch, DesiredRotation.Pitch, deltaYaw);
#else
	guard(AVehicle::moveToward);

	if ( !Controller )
		return false;

	FVector Direction = Dest - Location;
	FLOAT ZDiff = Direction.Z;

	Direction.Z = 0.f;
	FLOAT Distance = Direction.Size();
	FCheckResult Hit(1.f);

	// FIXME - own version of reached destination, plus always steer prepared for next turn
	if ( ReachedDestination(Dest - Location, GoalActor) )
	{
		// FIXME - not if en route
        Throttle = 0;

		// if Pawn just reached a navigation point, set a new anchor
		ANavigationPoint *Nav = Cast<ANavigationPoint>(GoalActor);
		if ( Nav )
			SetAnchor(Nav);
		return true;
#endif
	}

	//ROLL
#if U2_RETAIL
	if ( Base )
		NewRotation = FindSlopeRotation(Floor,NewRotation);
	else if ( RotationRate.Roll > 0 ) 
#else
	else if ( (Distance < CollisionRadius)
			&& (!GoalActor || ((ZDiff > CollisionHeight + 2.f * UCONST_MAXSTEPHEIGHT)
				&& !GetLevel()->SingleLineCheck(Hit, this, Dest, Location, TRACE_World))) )
#endif
	{
#if U2_RETAIL
		FVector RealAcceleration = (Velocity - OldVelocity)/deltaTime;
		if ( bCanStrafe )
			RealAcceleration = 0.5 * (RealAcceleration + Acceleration);

		if ( RealAcceleration.SizeSquared() > 100000.f ) 
#else
		return true;
	}
	else if ( Distance > 0.f )
#endif
		{
#if U2_RETAIL
			FLOAT MaxRoll = 16384.f;
			NewRotation.Roll = 0;
			FCoords Coords = GMath.UnitCoords / Rotation;

			if ((RealAcceleration | Coords.YAxis) > 0) 
				NewRotation.Roll = Min(RotationRate.Roll, (int)((RealAcceleration | Coords.YAxis) * MaxRoll/AccelRate)); 
			else
				NewRotation.Roll = ::Max(65536 - RotationRate.Roll, (int)(65536.f + (RealAcceleration | Coords.YAxis) * MaxRoll/AccelRate));
			
			//smoothly change rotation
			Rotation.Roll = Rotation.Roll & 65535;
			if (NewRotation.Roll > 32768)
#else
		Direction = Direction/Distance;
		FVector Facing = Rotation.Vector();
		FLOAT Dot = Facing | Direction;
		Throttle = 1.f;
		if  ( Dot > 0.95f )
			Steering = 0.f;
		else if ( Dot < 0.f )
#endif
			{
#if U2_RETAIL
				if (Rotation.Roll < 32768)
					Rotation.Roll += 65536;
			}
			else if (Rotation.Roll > 32768)
				Rotation.Roll -= 65536;

			FLOAT SmoothRoll = Min(1.f, 2.f * deltaTime);
			NewRotation.Roll = (INT) (NewRotation.Roll * SmoothRoll + Rotation.Roll * (1 - SmoothRoll));
#else
			Steering = -1.f;
			Throttle = -1.f;
#endif
		}
		else
		{
#if U2_RETAIL
			FLOAT SmoothRoll = Min(1.f, deltaTime);
			if (NewRotation.Roll < 32768)
				NewRotation.Roll = (INT) (NewRotation.Roll * (1 - SmoothRoll));
#else
			FVector Cross = Facing ^ FVector(0.f,0.f,1.f);
			if ( (Cross | Direction) > 0.f )
				Steering = 1.f;
#endif
			else
#if U2_RETAIL
				NewRotation.Roll = (INT) (NewRotation.Roll + (65536 - NewRotation.Roll) * SmoothRoll);
#else
				Steering = -1.f;
#endif
		}
	}
#if U2_RETAIL
	else
		NewRotation.Roll = 0;

	// Set the new rotation.
	if( NewRotation != Rotation )
#else
	if ( Controller->MoveTarget && Controller->MoveTarget->IsA(APawn::StaticClass()) )
#endif
	{
#if U2_RETAIL
		FCheckResult Hit(1.f);
		GetLevel()->MoveActor( this, FVector(0,0,0), NewRotation, Hit );
#else
		if (Distance < CollisionRadius + Controller->MoveTarget->CollisionRadius + 0.8f * MeleeRange)
			return true;
		return false;
#endif
	}
#if !U2_RETAIL
	return false;
#endif
	unguard;
}
#if !U2_RETAIL
void AVehicle::rotateToward(AActor *Focus, FVector FocalPoint)
{
	guard(AVehicle::rotateToward);
	// fixme implement as three point turn
	unguard;
}
#endif

