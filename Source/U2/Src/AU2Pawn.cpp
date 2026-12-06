#include "U2.h"

//!! fix excessive use of Cast<AU2PlayerController>(Controller) (see also TRYINGTOMANTLE macro)

//-----------------------------------------------------------------------------
// mantling

const ETraceFlags MantleTraceFlags			= TRACE_ProjTargets;	// mantle onto anything which blocks actors for now
const FLOAT TooFastMantleLockOutTime		= 0.5f;					// re-mantled locked out for this long after mantle fails due to speed
const FLOAT StuckMantleLockOutTime			= 1.0f;					// re-mantled locked out for this long after mantle fails due to stuck
const FLOAT LandedReachUpFudgeFactor		= 8.0f;					// used to handle mantling immediately upon landing
const FLOAT MantleDestZFudgeFactor			= 5.0f;					// make CC go a bit above height of ledge before ending mantling
const FLOAT TraceLenFudgeFactor				= 5.0f;					// trace a little further than strictly necessary (5.0 should be fine)

#define TRYINGTOMANTLE (Cast<AU2PlayerController>(Controller) && Cast<AU2PlayerController>(Controller)->TryingToMantle())

//-----------------------------------------------------------------------------
// mantling support
//-----------------------------------------------------------------------------

void AU2Pawn::MantleBegin( const FCheckResult& HitLedge, UBOOL bStanding )	// (CE U2.dll 0x10004750)
{
	MantleDestination = HitLedge.Location;
	MantleDestination.Z += CollisionHeight + MantleDestZFudgeFactor;

	// determine mantle height for synching animation (Note: CC's generally float above ground by ~4.6 units?)
	MantleHeight = (  bStanding ? HitLedge.Location.Z - (Location.Z-CollisionHeight) : 9999.0f );

	bMantling = true;
	setPhysics( PHYS_Flying );
	Cast<AU2PlayerController>(Controller)->eventMantleBegin();
}

//-----------------------------------------------------------------------------

void AU2Pawn::MantleEnd()	// (CE U2.dll 0x10004890)
{
	bMantling = false;
	if( Physics == PHYS_Flying )
		setPhysics( PHYS_Falling );
	if( Cast<AU2PlayerController>(Controller) )
		Cast<AU2PlayerController>(Controller)->eventMantleEnd();
}

//-----------------------------------------------------------------------------

UBOOL AU2Pawn::ActorFits( const FVector& Destination )	// (CE U2.dll 0x10004060)
{
	UBOOL bFits = false;
	
	FVector SavedLocation = Location;

	// try to place the actor at the mantle destination (1=don't actually encroach actors, 0=check for fit)
	if( GetLevel()->FarMoveActor( this, Destination, 1, 0 ) )
	{
		// mdf-tbd: also check that actor will be able to move vertically up?
		bFits = true;
	}
					
	// restore saved location (1=don't actually encroach actors, 0=don't check for fit)
	if( !GetLevel()->FarMoveActor( this, SavedLocation, 1, 1 ) )
		debugf( NAME_Warning, TEXT("%0.3f MANTLEDEBUG: AU2Pawn::ActorFits -- couldn't restore pre-mantle test location!"), TIMESECONDS );
	
	return bFits;
}

//-----------------------------------------------------------------------------

void AU2Pawn::GetBaseHandsInfo( const FVector& BaseLocation, const FRotator& BaseRotation, FVector& BaseHandsLocation, FVector& BaseHandsVector )
{
	BaseHandsLocation = BaseLocation;
	BaseHandsLocation.Z += CollisionHeight + MantleHandsUpwardReach;

	BaseHandsVector = BaseRotation.Vector();
	BaseHandsVector.Z = 0;
	BaseHandsVector.Normalize();
}

//-----------------------------------------------------------------------------

UBOOL AU2Pawn::FindMantleSpot( FCheckResult& Hit, const FVector& Start, const FVector& End )	// (CE U2.dll 0x10004210)
{
	GetLevel()->SingleLineCheck( Hit, 0, End, Start, MantleTraceFlags );

	return( Hit.Actor != NULL &&
			Hit.Actor->bCanMantle &&
			Hit.Actor != this &&
			(Hit.Actor->IsA(ALevelInfo::StaticClass()) || 
			 Hit.Actor->IsA(ATerrainInfo::StaticClass()) || 
			 Hit.Actor->bBlockActors || Hit.Actor->bBlockPlayers) &&
			Hit.Normal.Z >= MantleMinHitNormalDeltaZ );
}

//-----------------------------------------------------------------------------
// Standing -- is there a ledge within reach?

//mdf-tbi: UBOOL AU2Pawn::TryToReachLedge( const FVector& HandsLocation, BaseHandsLocation )
UBOOL AU2Pawn::TryToReachLedge( const FVector& HandsLocation )	// (CE U2.dll 0x10004980)
{
	UBOOL bFoundLedge = false;

	// make sure start point not in geometry (end point can be in geometry)
	if( GetLevel()->Model->PointRegion( GetLevel()->GetLevelInfo(), HandsLocation ).ZoneNumber != 0 )
	{
		// start point is in the level

		// trace from hands position down but not far enough to hit ledge that is jumpable from base of CC
		FLOAT TraceLen = 2*CollisionHeight + MantleHandsUpwardReach - UCONST_MAXJUMPHEIGHT + TraceLenFudgeFactor;
   
   		// see if we hit an appropriate ledge
   		FCheckResult Hit(1.0f);
		if( FindMantleSpot( Hit, HandsLocation, HandsLocation - TraceLen * FVector(0,0,1) ) )
   		{
   			// make sure player can fit at that location
   			if( ActorFits( Hit.Location+CollisionHeight*FVector(0,0,1) ) )
   			{
				if( Velocity.Z < 0 && Velocity.Size() > MaxFallingMantleSpeed )
				{
					// too fast but let script code know mantle almost happened
					Cast<AU2PlayerController>(Controller)->eventMantleBegin();
			
					// slow pawn down a bit
					Velocity *= 0.67f;
			
					// lock out trying to mantle again for a bit
					NextCheckMantleTime = TIMESECONDS + TooFastMantleLockOutTime;

					bFoundLedge = true; // so doesn't try at alternate hand position
				}
				else
				{
					// start the mantle
	   				MantleBegin( Hit, true );
	   				bFoundLedge	= true;
				}
   			}
   		}
   	}
	
	return bFoundLedge;
}

//-----------------------------------------------------------------------------
// Falling (up or down) -- is there a ledge within reach?

UBOOL AU2Pawn::TryToCatchLedge( const FVector& TraceStart, const FVector& TraceEnd )	// (CE U2.dll 0x10004c00)
{
	UBOOL bFoundLedge = false;

	// make sure start point not in geometry (end point can be in geometry)
	if( GetLevel()->Model->PointRegion( GetLevel()->GetLevelInfo(), TraceStart ).ZoneNumber != 0 )
	{
		// see if we hit level or mover (mdf-tbd)
		FCheckResult Hit(1.0f);
		GetLevel()->SingleLineCheck( Hit, 0, TraceEnd, TraceStart, MantleTraceFlags );
		
		if( FindMantleSpot( Hit, TraceStart, TraceEnd ) )
		{
	   		// make sure player can fit at that location
	   		if( ActorFits( Hit.Location + CollisionHeight*FVector(0,0,1) ) )
	   		{	
	   			FLOAT VSize = Velocity.Size();
	   			
				if( (Velocity.Z  < 0.0f && VSize > MaxFallingMantleSpeed) ||
					(Velocity.Z >= 0.0f && VSize > MaxRisingMantleSpeed) )
				{
					if( Velocity.Z < 0.0f )
					{
						// too fast but let script code know mantle almost happened
						Cast<AU2PlayerController>(Controller)->eventMantleBegin();
			
						// slow pawn down a bit
						Velocity *= 0.67f;
						
					}
					
					// lock out trying to mantle again for a bit
					NextCheckMantleTime = TIMESECONDS + TooFastMantleLockOutTime;

					bFoundLedge = true; // so doesn't try at alternate hand position
				}
				else
				{
		   			// "roll" actor position back (the longer the trace, the more we roll back)
		   			FLOAT DistanceAlongTrace = (TraceEnd - Hit.Location).Size();
		
					// mdf-tbd: should we interpolate rotation (between old and new values)?
		   			FVector TraceVector = Rotation.Vector();
					TraceVector.Z = 0;
		   			TraceVector.Normalize();
		
					// move out along rotation (not along trace)
		   			FVector NewLocation = Location - DistanceAlongTrace*TraceVector;
					NewLocation.Z = Hit.Location.Z - (CollisionHeight + MantleHandsUpwardReach);
		
					// try to place an appropriate distance away from the mantle destination (1=don't actually encroach actors, 0=check for fit)
		   			if( GetLevel()->FarMoveActor( this, NewLocation, 1, 0 ) )
		   			{
	   					// try to cozy the actor up to the ledge as much as possible (otherwise
	   					// with low FPS CC will be way out from the ledge)

	   					FCheckResult Hit2(1.0f);
	   					
	   					// 2003.06.23 (mdf) first check if we need to move actor up so shift towards ledge will actually hit it
	   					if( (Location.Z + CollisionHeight) < Hit.Location.Z )
	   					{
		   					FVector ShiftVector(0.f,0.f,0.f);
		   					ShiftVector.Z = Hit.Location.Z - (Location.Z + CollisionHeight);
		   					GetLevel()->MoveActor( this, ShiftVector, Rotation, Hit2, 0 );
						}
						
						// now shift actor towards ledge	   					
	   					FVector ShiftVector = Hit.Location - Location;
	   					ShiftVector.Z = 0;
	   					ShiftVector.Normalize();
	   	
	   					// try to slide actor up to ledge -- (0=send touch notifications)
	   					GetLevel()->MoveActor( this, ShiftVector*128.0f, Rotation, Hit2, 0 );
	   	
	   	   				MantleBegin( Hit, false );
	   	   				bFoundLedge	= true;
		   			}
		   		}
			}
		}
	}
	
	return bFoundLedge;
}

//-----------------------------------------------------------------------------

void AU2Pawn::CheckForLedge( UBOOL bStanding, const FVector& OldLocation, const FRotator& OldRotation )
{
	if( bStanding )
	{
		if( MaxRisingMantleSpeed >= 0.0f )
		{
			// actor is standing -- can he reach up & mantle?

			// trace down from location in front and above of player's CC
			FVector BaseHandsLocation, BaseHandsVector;

			// special case: if we just landed (velocity.Z is still -ve) physics tends to
			// overshoot final resting Z location somewhat so let player reach a bit higher
			// than usual.
			if( Velocity.Z < 0 )
				MantleHandsUpwardReach += LandedReachUpFudgeFactor;

			GetBaseHandsInfo( Location, Rotation, BaseHandsLocation, BaseHandsVector );

			FVector MinStartLocation = BaseHandsLocation + (CollisionRadius + MantleHandsForwardReachMin)*BaseHandsVector;

			// mdf-tbd: not worth the overhead -- should happen very, very rarely (only with fairly thin walls)?
			// mdf-tbd: do the point check first to see if start in geometry (fast)
			// make sure min location not obstructed from base location (so can't grab ledge through a wall)
			FCheckResult Hit(1.f);
			GetLevel()->SingleLineCheck( Hit, this, MinStartLocation, BaseHandsLocation, TRACE_World|TRACE_StopAtFirstHit );

			if( !Hit.Actor )
			{
				// try at min forward reach
				if( !TryToReachLedge( MinStartLocation ) )
				{
					// try at max forward reach
					TryToReachLedge( BaseHandsLocation + (CollisionRadius + MantleHandsForwardReachMax)*BaseHandsVector );
				}
			}

			if( Velocity.Z < 0 )
				MantleHandsUpwardReach -= LandedReachUpFudgeFactor;
		}
	}
	else
	{
		FVector OldBaseHandsLocation, OldBaseHandsVector;
		FVector NewBaseHandsLocation, NewBaseHandsVector;

		GetBaseHandsInfo( OldLocation, OldRotation, OldBaseHandsLocation, OldBaseHandsVector );
		GetBaseHandsInfo( Location, Rotation, NewBaseHandsLocation, NewBaseHandsVector );

		if( Velocity.Z>=0 )
		{
			// player is rising -- swap trace points
			FVector Temp( NewBaseHandsLocation );
			NewBaseHandsLocation = OldBaseHandsLocation;
			OldBaseHandsLocation = Temp;
		}

		FVector HandsVector = (CollisionRadius + MantleHandsForwardReachMin)*OldBaseHandsVector;

		FVector OldMinStartLocation = OldBaseHandsLocation + HandsVector;

		// mdf-tbd: not worth the overhead -- should only happen rarely (only with fairly thin walls)?
		// mdf-tbd: do the point check first to see if start in geometry (fast)
		// make sure old min location not obstructed from old base location (so can't grab ledge through a wall)
		FCheckResult Hit(1.f);
		GetLevel()->SingleLineCheck( Hit, this, OldMinStartLocation, OldBaseHandsLocation, TRACE_World|TRACE_StopAtFirstHit );

		if( !Hit.Actor )
		{
			// try at min forward reach
			if( !TryToCatchLedge( OldMinStartLocation, NewBaseHandsLocation + HandsVector ) )
			{
				// try at max forward reach
				HandsVector = (CollisionRadius + MantleHandsForwardReachMax)*OldBaseHandsVector;
				TryToCatchLedge( OldBaseHandsLocation + HandsVector, NewBaseHandsLocation + HandsVector );
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Caller can check bMantling to determine if this results in mantling.

void AU2Pawn::MantleCheck( UBOOL bStanding, const FVector& OldLocation, const FRotator& OldRotation )	// (CE U2.dll 0x100056f0)
{
	guard(AU2Pawn::MantleCheck);

	// make sure mantling not blocked out
	if( TIMESECONDS >= NextCheckMantleTime )
	{
		// mdf-tbd: (waterzone stuff) -- could possibly use mantling as a better way to get out of water
		// mdf-tbd: currently you can dodge-mantle (e.g. flip forward / dodge left into a mantle) any reason to disable this?

		if( TRYINGTOMANTLE &&
			(bStanding || (PhysicsVolume && !PhysicsVolume->bWaterVolume) ) )	// standing or not in a water zone
		{
			// see if there is an appropriate ledge in front of the player
			CheckForLedge( bStanding, OldLocation, OldRotation );
		}
	}

	unguard;
}

//-----------------------------------------------------------------------------

// A living pawn stops mantling when it leaves flying, checks for a ledge when it jumps or lands, and its jump jet's
// thrust ends with any change of physics.
void AU2Pawn::setPhysics( BYTE NewPhysics, AActor *NewFloor, FVector NewFloorV )	// (CE U2.dll 0x10005830)
{
	BYTE OldPhysics	= Physics;

	Super::setPhysics( NewPhysics, NewFloor );

	if( Health > 0 )
	{
		if( bMantling && NewPhysics != PHYS_Flying )
		{
			// abort mantling since physics no longer appropriate
			MantleEnd();
		}

		if( OldPhysics == PHYS_Walking && NewPhysics == PHYS_Falling && Velocity.Z>0 )
		{
			// jumping -- check for mantling situation
			MantleCheck( true );
		}

		else if( OldPhysics == PHYS_Falling && NewPhysics == PHYS_Walking && Velocity.Z<0 )
		{
			// NOTE: Pawn's Z location is generally somewhat lower on landing vs standing
			MantleCheck( true );
		}

		JumpJetTimer = 0;
	}
}

//-----------------------------------------------------------------------------

void AU2Pawn::physFlying( FLOAT deltaTime, INT Iterations )	// (CE U2.dll 0x100059c0)
{		
	if( bMantling )
	{
		if( !TRYINGTOMANTLE )
		{
			// player no longer trying to mantle
		 	MantleEnd();
		}
		else
		{
			FVector OldLocation = Location;
	
    		Super::physFlying( deltaTime, Iterations );
	
			// see if vertical limit reached or player stuck
			UBOOL bEndMantle = false;
			if( Location.Z >= MantleDestination.Z && (Location - MantleDestination).Size2D() < 5.0f )
				bEndMantle = true;
			else if( (Location.Z - MantleDestination.Z) > CollisionRadius )
				bEndMantle = true;
			if( (Location - OldLocation).Size() < 0.001f )
				bEndMantle = true;
			
			if( bEndMantle )
			{
				// lock out trying to mantle again for a bit
				NextCheckMantleTime = TIMESECONDS + StuckMantleLockOutTime;
				MantleEnd();
			}
		}
	}
	else
		Super::physFlying( deltaTime, Iterations );
}

//-----------------------------------------------------------------------------

// A living pawn's jump jet thrusts upwards once its delay has run out, for what is left of its time; then the
// falling, and a check for a ledge while still falling.
void AU2Pawn::physFalling( FLOAT deltaTime, INT Iterations )	// (CE U2.dll 0x10005bc0)
{
	guard(AU2Pawn::physFalling);

	FVector  OldLocation = Location;
	FRotator OldRotation = Rotation;

	if( Health > 0 )
	{
		DelayJumpJetTimer -= deltaTime;
		if( DelayJumpJetTimer <= 0.0f && JumpJetTimer > 0.0f )
		{
			Velocity.Z += JumpJetZ / JumpJetDuration * Min( deltaTime, JumpJetTimer );
			JumpJetTimer -= deltaTime;
		}
	}

	Super::physFalling( deltaTime, Iterations );

	// NOTE: physics might have changed in call to Super, e.g. if Pawn landed, so make sure still falling
	if( Health > 0 && Physics == PHYS_Falling )
		MantleCheck( false, OldLocation, OldRotation );
	
	unguard;
}

//-----------------------------------------------------------------------------

void AU2Pawn::performPhysics(FLOAT DeltaSeconds)
{
	guard(AU2Pawn::performPhysics);
	Super::performPhysics(DeltaSeconds);
	UDestroyOnDamage::StaticNotify(this);
	unguard;
}

//-----------------------------------------------------------------------------

IMPLEMENT_CLASS(AU2Pawn);
