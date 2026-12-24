/*=============================================================================
	UnActor.cpp: AActor implementation
	Copyright 1997-2001 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/ 

#include "EnginePrivate.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	AActor object implementations.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(AActor);
IMPLEMENT_CLASS(ALight);
IMPLEMENT_CLASS(AClipMarker);
IMPLEMENT_CLASS(APolyMarker);
IMPLEMENT_CLASS(AWeapon);
IMPLEMENT_CLASS(ANote);
IMPLEMENT_CLASS(ALevelInfo);
IMPLEMENT_CLASS(AGameInfo);
IMPLEMENT_CLASS(ACamera);
IMPLEMENT_CLASS(AZoneInfo);
IMPLEMENT_CLASS(ASkyZoneInfo);
IMPLEMENT_CLASS(UReachSpec);
IMPLEMENT_CLASS(APathNode);
IMPLEMENT_CLASS(ANavigationPoint);
#if !U2_RETAIL
IMPLEMENT_CLASS(ASmallNavigationPoint);
#endif
IMPLEMENT_CLASS(AScout);
IMPLEMENT_CLASS(AInterpolationPoint);
IMPLEMENT_CLASS(ADecoration);
IMPLEMENT_CLASS(AProjectile);
IMPLEMENT_CLASS(AWarpZoneInfo);
IMPLEMENT_CLASS(ATeleporter);
IMPLEMENT_CLASS(APlayerStart);
IMPLEMENT_CLASS(AKeypoint);
IMPLEMENT_CLASS(AInventory);
IMPLEMENT_CLASS(AInventorySpot);
#if !U2_RETAIL
IMPLEMENT_CLASS(AAIMarker);
#endif
IMPLEMENT_CLASS(ATriggers);
IMPLEMENT_CLASS(ATrigger);
IMPLEMENT_CLASS(AWarpZoneMarker);
IMPLEMENT_CLASS(ASavedMove);
IMPLEMENT_CLASS(ALiftCenter);
IMPLEMENT_CLASS(ALiftExit);
IMPLEMENT_CLASS(AInfo);
IMPLEMENT_CLASS(AReplicationInfo);
IMPLEMENT_CLASS(APlayerReplicationInfo);
IMPLEMENT_CLASS(AInternetInfo);
IMPLEMENT_CLASS(AGameReplicationInfo);
IMPLEMENT_CLASS(ULevelSummary);
#if U2_RETAIL
IMPLEMENT_CLASS(AAmmo);
#endif
IMPLEMENT_CLASS(APickup);
IMPLEMENT_CLASS(APowerups);
#if U2_RETAIL
IMPLEMENT_CLASS(AAmmunition);
#endif
IMPLEMENT_CLASS(AController);
IMPLEMENT_CLASS(AAIController);
IMPLEMENT_CLASS(APlayerController);
IMPLEMENT_CLASS(AMutator);
IMPLEMENT_CLASS(AVehicle);
IMPLEMENT_CLASS(AVehiclePart);
IMPLEMENT_CLASS(ALadder);
IMPLEMENT_CLASS(ADoor);
IMPLEMENT_CLASS(ADamageType);
IMPLEMENT_CLASS(ABrush);
IMPLEMENT_CLASS(AAIScript);
IMPLEMENT_CLASS(ALineOfSightTrigger);
IMPLEMENT_CLASS(AVolume);
IMPLEMENT_CLASS(APhysicsVolume);
IMPLEMENT_CLASS(ADefaultPhysicsVolume);
IMPLEMENT_CLASS(ALadderVolume);
IMPLEMENT_CLASS(APotentialClimbWatcher);
#if !U2_RETAIL
IMPLEMENT_CLASS(ABlockingVolume);
#endif
IMPLEMENT_CLASS(AAutoLadder);
#if !U2_RETAIL
IMPLEMENT_CLASS(AAutoDoor);
#endif
IMPLEMENT_CLASS(ATeamInfo);
IMPLEMENT_CLASS(AInventoryAttachment);
IMPLEMENT_CLASS(AWeaponAttachment);
IMPLEMENT_CLASS(AAntiPortalActor);
#if !U2_RETAIL
IMPLEMENT_CLASS(AStationaryWeapons);
IMPLEMENT_CLASS(AJumpPad);
IMPLEMENT_CLASS(AJumpDest);
IMPLEMENT_CLASS(AAvoidMarker);
IMPLEMENT_CLASS(ACarriedObject);
#endif

/*-----------------------------------------------------------------------------
	Replication.
-----------------------------------------------------------------------------*/

UBOOL NEQ(BYTE A,BYTE B,UPackageMap* Map,UActorChannel* Channel) {return A!=B;}
UBOOL NEQ(INT A,INT B,UPackageMap* Map,UActorChannel* Channel) {return A!=B;}
UBOOL NEQ(BITFIELD A,BITFIELD B,UPackageMap* Map,UActorChannel* Channel) {return A!=B;}
UBOOL NEQ(FLOAT& A,FLOAT& B,UPackageMap* Map,UActorChannel* Channel) {return *(INT*)&A!=*(INT*)&B;}
UBOOL NEQ(FVector& A,FVector& B,UPackageMap* Map,UActorChannel* Channel) {return ((INT*)&A)[0]!=((INT*)&B)[0] || ((INT*)&A)[1]!=((INT*)&B)[1] || ((INT*)&A)[2]!=((INT*)&B)[2];}
UBOOL NEQ(FRotator& A,FRotator& B,UPackageMap* Map,UActorChannel* Channel) {return A.Pitch!=B.Pitch || A.Yaw!=B.Yaw || A.Roll!=B.Roll;}
UBOOL NEQ(UObject* A,UObject* B,UPackageMap* Map,UActorChannel* Channel) {if( Map->CanSerializeObject(A) )return A!=B; Channel->bActorMustStayDirty = true; 
return (B!=NULL);}
UBOOL NEQ(FName& A,FName B,UPackageMap* Map,UActorChannel* Channel) {return *(INT*)&A!=*(INT*)&B;}
UBOOL NEQ(FColor& A,FColor& B,UPackageMap* Map,UActorChannel* Channel) {return *(INT*)&A!=*(INT*)&B;}
UBOOL NEQ(FPlane& A,FPlane& B,UPackageMap* Map,UActorChannel* Channel) {return
((INT*)&A)[0]!=((INT*)&B)[0] || ((INT*)&A)[1]!=((INT*)&B)[1] ||
((INT*)&A)[2]!=((INT*)&B)[2] || ((INT*)&A)[3]!=((INT*)&B)[3];}
UBOOL NEQ(FString A,FString B,UPackageMap* Map,UActorChannel* Channel) {return A!=B;}

// Stock 0x1035f930.
UBOOL NEQ(FAnimRep A, FAnimRep B,UPackageMap* Map,UActorChannel* Channel)
{
	if ( (A.AnimSequence != B.AnimSequence)
		|| (A.AnimRate != B.AnimRate)
		|| (A.bAnimLoop != B.bAnimLoop) )
	{
		return 1;
	}

	return 0;
}

// The retail replication index of a property is its entry in the class's NetPropertyMap (Legend's net code).
// (The stock macro looks up the name "v" for every property, TEXT(#v) gone wrong; replication never runs in the
// single player game. Here the property's own name is looked up.)
#if U2_RETAIL
#define DOREP(c,v) \
	if( NEQ(v,((A##c*)Recent)->v,Map,Channel) ) \
	{ \
		static FRepRecord* sp##v = GetClass()->NetPropertyMap->Find(FName(TEXT(#v))); \
		*Ptr++ = sp##v->Index; \
	}

#define DOREPARRAY(c,v) \
	{static FRepRecord* sp##v = GetClass()->NetPropertyMap->Find(FName(TEXT(#v))); \
		for( INT i=0; i<ARRAY_COUNT(v); i++ ) \
			if( NEQ(v[i],((A##c*)Recent)->v[i],Map,Channel) ) \
				*Ptr++ = sp##v->Index+i;}
#else
UBOOL NEQ(FCompressedPosition A, FCompressedPosition B,UPackageMap* Map,UActorChannel* Channel)
{
		return 1; // only try to replicate in compressed form if already know location has changed
}

#define DOREP(c,v) \
	if( NEQ(v,((A##c*)Recent)->v,Map,Channel) ) \
	{ \
		static UProperty* sp##v = FindObjectChecked<UProperty>(A##c::StaticClass(),TEXT(#v)); \
		*Ptr++ = sp##v->RepIndex; \
	}

#define DOREPARRAY(c,v) \
	{static UProperty* sp##v = FindObjectChecked<UProperty>(A##c::StaticClass(),TEXT(#v)); \
		for( INT i=0; i<ARRAY_COUNT(v); i++ ) \
			if( NEQ(v[i],((A##c*)Recent)->v[i],Map,Channel) ) \
				*Ptr++ = sp##v->RepIndex+i;}
#endif

// Stock 0x10360d80: a change of a replicated property marks the actor dirty (and says so to GNull).
void AActor::NetDirty(UProperty* property) 
{ 
#if U2_RETAIL
	if( property && GetClass()->NetPropertyMap && GetClass()->NetPropertyMap->Find(property->GetFName()) )
#else
	guardSlow(AActor::Dirty);
	if ( property && (property->PropertyFlags & CPF_Net) )
#endif
	{
#if U2_RETAIL
		GNull->Logf( NAME_DevNet, TEXT("%s Net dirtied by property %s!"), GetName(), property->GetName() );
#endif
		bNetDirty = true;
	}
#if U2_RETAIL
}

// The script replication (Legend): the actor's Replication event names the properties to send with DOREP and
// FORCEREP; these hold the parameters of the GetOptimizedRepList call meanwhile.
static UActorChannel*	GRepChannel;	// stock 0x10621858
static UPackageMap*		GRepMap;		// stock 0x1062185c
static INT*				GRepPtr;		// stock 0x10621860
static BYTE*			GRepRecent;		// stock 0x10621864

// Stock 0x10360e00.
INT* AActor::UCReplication( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AActor::UCReplication);
	GRepPtr = Ptr;
	GRepRecent = Recent;
	GRepMap = Map;
	GRepChannel = Channel;
	ProcessEvent( FindFunctionChecked(ENGINE_Replication), NULL );
	return GRepPtr;
	unguard;
}

// Stock 0x10360ec0: sends every element of the property.
void AActor::NativeFORCEREP( FName VarName )
{
	guard(AActor::NativeFORCEREP);
	check(GetClass()->NetPropertyMap);
	FRepRecord* Rep = GetClass()->NetPropertyMap->Find( VarName );
	UProperty* Prop = Rep->Property;
	UObjectProperty* ObjProp = Cast<UObjectProperty>(Prop);
	for( INT i=0; i<Prop->ArrayDim; i++ )
	{
		if( ObjProp && !GRepMap->CanSerializeObject( *(UObject**)((BYTE*)this + Prop->Offset + i*Prop->ElementSize) ) )
			GRepChannel->bActorMustStayDirty = true;
		*GRepPtr++ = Rep->Index + i;
	}
	unguard;
}

// Stock 0x10360f90: sends the elements of the property that changed.
void AActor::NativeDOREP( FName VarName )
{
	guard(AActor::NativeDOREP);
	check(GetClass()->NetPropertyMap);
	FRepRecord* Rep = GetClass()->NetPropertyMap->Find( VarName );
	UProperty* Prop = Rep->Property;
	UObjectProperty* ObjProp = Cast<UObjectProperty>(Prop);
	for( INT i=0; i<Prop->ArrayDim; i++ )
	{
		INT Offset = Prop->Offset + i*Prop->ElementSize;
		BYTE* Data = (BYTE*)this + Offset;
		if( ObjProp && !GRepMap->CanSerializeObject( *(UObject**)Data ) )
		{
			GRepChannel->bActorMustStayDirty = true;
			Data = NULL;
		}
		if( !Prop->Identical( GRepRecent + Offset, Data ) )
			*GRepPtr++ = Rep->Index + i;
	}
	unguard;
}

// Stock 0x10361090.
void AActor::execFORCEREP( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execFORCEREP);
	P_GET_NAME(VarName);
	P_FINISH;
	NativeFORCEREP( VarName );
	unguardexec;
}

// Stock 0x103611c0.
void AActor::execDOREP( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execDOREP);
	P_GET_NAME(VarName);
	P_FINISH;
	NativeDOREP( VarName );
	unguardexec;
#else
	unguardSlow;
#endif
}

// Stock 0x103612f0.
#if !U2_RETAIL
// (CE Engine.dll 0x103dc2a0)
#endif
INT* AActor::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AActor::GetOptimizedRepList);
#if U2_RETAIL
	if( !(StaticClass()->ClassFlags & CLASS_NativeReplication) )
		return Ptr;
#else
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
#endif
	if ( bSkipActorPropertyReplication && !bNetInitial )
		return Ptr;
#if U2_RETAIL
	if( Role!=ROLE_Authority )
		return Ptr;
#else
		if( Role==ROLE_Authority )
		{
#endif
	if ( bReplicateMovement )
	{
#if U2_RETAIL
		if ( RemoteRole == ROLE_AutonomousProxy )
#else
				if ( RemoteRole != ROLE_AutonomousProxy )
#endif
		{
#if U2_RETAIL
			if ( bNetInitial )
#else
					UBOOL bAlreadyLoc = false;
                   // If the actor was based and is no longer, send the location!
                    if ( !bCompressedPosition && !Base && ((AActor*)Recent)->Base )
#endif
			{
#if U2_RETAIL
				DOREP(Actor,Location);
				if( DrawType==DT_Mesh || DrawType==DT_StaticMesh )
					DOREP(Actor,Rotation);
#else
		                static UProperty* spLocation = FindObjectChecked<UProperty>(AActor::StaticClass(),TEXT("Location"));
		                *Ptr++ = spLocation->RepIndex;
						bAlreadyLoc = true;
#endif
			}
#if U2_RETAIL
		}
		else if ( RemoteRole == ROLE_SimulatedProxy )
		{
#endif
			DOREP(Actor,Base);
#if U2_RETAIL
			if ( bNetInitial || bUpdateSimulatedPosition )
				DOREP(Actor,Velocity);
			if( !Base || Base->bWorldGeometry )
			{
				if ( bNetInitial || bUpdateSimulatedPosition )
				{
					DOREP(Actor,Location);
					if( DrawType==DT_Mesh || DrawType==DT_StaticMesh )
						DOREP(Actor,Rotation);
				}
			}
			else
#else
					DOREP(Actor,bOnlyDrawIfAttached);
					if( Base && !Base->bWorldGeometry )
#endif
			{
				DOREP(Actor,RelativeLocation);
				DOREP(Actor,RelativeRotation);
				DOREP(Actor,AttachmentBone);
#if !U2_RETAIL
						if ( !bCompressedPosition && !((AActor*)Recent)->Base )
							DOREP(Actor,Location);
#endif
			}
#if U2_RETAIL
			if( bNetInitial )
				DOREP(Actor,Physics);
#else
					else if( !bCompressedPosition && ((RemoteRole < ROLE_SimulatedProxy) || bNetInitial || bUpdateSimulatedPosition) )
					{
						if ( !bNetInitial && !bAlreadyLoc )
						DOREP(Actor,Location);
						if( (DrawType==DT_Mesh || DrawType==DT_StaticMesh) && (!bNetInitial || !bNetInitialRotation) )
							DOREP(Actor,Rotation);
					}
#endif
			if( Physics==PHYS_Rotating )
			{
				DOREP(Actor,bFixedRotationDir);
				DOREP(Actor,bRotateToDesired);
				DOREP(Actor,RotationRate);
				DOREP(Actor,DesiredRotation);
			}
#if !U2_RETAIL
					if ( RemoteRole == ROLE_SimulatedProxy )
					{
						if ( !bCompressedPosition && (bNetInitial || bUpdateSimulatedPosition) )
							DOREP(Actor,Velocity);
						if( bNetInitial )
						{
							DOREP(Actor,Physics);
							DOREP(Actor,bBounce);
						}
#endif
		}
		else // dumb proxy
		{
#if U2_RETAIL
			if( !Base || Base->bWorldGeometry )
#else
						DOREP(Actor,Physics);
						if ( Physics == PHYS_Falling )
							DOREP(Actor,Velocity);
					}
				}
				else if ( bNetInitial )
#endif
			{
#if U2_RETAIL
				DOREP(Actor,Location);
#endif
				if( DrawType==DT_Mesh || DrawType==DT_StaticMesh )
					DOREP(Actor,Rotation);
			}
#if U2_RETAIL
			else
			{
				DOREP(Actor,RelativeLocation);
				DOREP(Actor,RelativeRotation);
				DOREP(Actor,AttachmentBone);
#endif
			}
#if U2_RETAIL
			DOREP(Actor,Base);
			DOREP(Actor,Physics);
			if ( Physics == PHYS_Falling )
			{
				DOREP(Actor,Velocity);
			}
			else if( Physics==PHYS_Rotating )
			{
				DOREP(Actor,bFixedRotationDir);
				DOREP(Actor,bRotateToDesired);
				DOREP(Actor,RotationRate);
				DOREP(Actor,DesiredRotation);
			}
		}
	}
	if  ( !bNetOwner || !bClientAnim )
#else
			if  ( !bNetOwner || !bClientAnim || bDemoRecording )
#endif
	{
		DOREP(Actor,AmbientSound);
		if( AmbientSound )
		{
			DOREP(Actor,SoundRadius);
			DOREP(Actor,SoundVolume);
			DOREP(Actor,SoundPitch);
			DOREP(Actor,SoundOcclusion);
		}
	}
	if ( bNetDirty ) 
	{
#if U2_RETAIL
		DOREP(Actor,Owner);
#else
				DOREP(Actor,ConglomerateID);
#endif
		DOREP(Actor,DrawScale);
		DOREP(Actor,DrawScale3D);
		DOREP(Actor,DrawType);
		DOREP(Actor,bCollideActors);
		DOREP(Actor,bCollideWorld);
		DOREP(Actor,bOnlyOwnerSee);
		DOREP(Actor,Texture);
#if !U2_RETAIL
				DOREP(Actor,RepSkin);
				DOREP(Actor,RepSkinIndex);
#endif
		DOREP(Actor,Style);
		if ( (DrawType == DT_Mesh) || (DrawType == DT_StaticMesh) )
			DOREP(Actor,PrePivot);
		if( bCollideActors || bCollideWorld )
		{
			DOREP(Actor,bProjTarget);
			DOREP(Actor,bBlockActors);
			DOREP(Actor,bBlockPlayers);
			DOREP(Actor,CollisionRadius);
			DOREP(Actor,CollisionHeight);
#if !U2_RETAIL
			DOREP(Actor,bIgnoreEncroachers);
#endif
		}
#if !U2_RETAIL
				if ( !bSkipActorPropertyReplication )
				{
#endif
		if( bNetOwner )
#if !U2_RETAIL
					{
						DOREP(Actor,Owner);
#endif
			DOREP(Actor,Inventory);
#if !U2_RETAIL
					}
                    else if ( Physics == PHYS_Trailer ) 
                    {
                        DOREP(Actor,Owner);
                    }
#endif
		if( bReplicateInstigator )
			DOREP(Actor,Instigator);
#if !U2_RETAIL
				}
#endif
		if( DrawType==DT_Mesh )
		{
			DOREP(Actor,AmbientGlow);
			DOREP(Actor,ScaleGlow);
			DOREP(Actor,bUnlit);
#if !U2_RETAIL
					if ( !bNoRepMesh )
#endif
			DOREP(Actor,Mesh);
#if !U2_RETAIL
					if( bReplicateAnimations )
						DOREP(Actor,SimAnim);
#endif
		}
		else if( DrawType==DT_StaticMesh )
			DOREP(Actor,StaticMesh);
		DOREP(Actor,LightType);
		if( LightType!=LT_None )
		{
			DOREP(Actor,LightEffect);
			DOREP(Actor,LightBrightness);
			DOREP(Actor,LightHue);
			DOREP(Actor,LightSaturation);
			DOREP(Actor,LightRadius);
			DOREP(Actor,LightPeriod);
			DOREP(Actor,LightPhase);
#if U2_RETAIL
			DOREP(Actor,VolumeBrightness);
			DOREP(Actor,VolumeRadius);
#endif
			DOREP(Actor,bSpecialLit);
		}
	}
#if U2_RETAIL
	if( bReplicateAnimations && DrawType==DT_Mesh )
		DOREP(Actor,SimAnim);
#endif
	DOREP(Actor,bHidden);
	DOREP(Actor,Role);
#if !U2_RETAIL
			if( !(bClientDemoRecording && bTearOff) )
#endif
	DOREP(Actor,RemoteRole);
	DOREP(Actor,bNetOwner);
	DOREP(Actor,bTearOff);
#if !U2_RETAIL
			DOREP(Actor,bHardAttach);
			DOREP(Actor,bUsable);
			DOREP(Actor,bShowUseReticle);
 		}
	}
#endif
	return Ptr;
	unguard;
}

// Stock 0x10363410.
#if !U2_RETAIL
// (CE Engine.dll 0x103de4f0)
#endif
INT* APawn::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(APawn::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( !(StaticClass()->ClassFlags & CLASS_NativeReplication) || Role!=ROLE_Authority || !bNetDirty )
#else
	bCompressedPosition = false;
	if ( !bNetOwner || bDemoRecording )
	{
		if (  bUseCompressedPosition 
			&& (Base ? Base->bWorldGeometry : !((AActor*)Recent)->Base) 
			&& ((Location != ((AActor*)Recent)->Location) || (Velocity != ((AActor*)Recent)->Velocity)) )
		{
			bCompressedPosition = true;
			PawnPosition.Location = Location;
			PawnPosition.Rotation = Rotation;
			PawnPosition.Velocity = Velocity;
			DOREP(Pawn,PawnPosition);
			((APawn*)Recent)->Location = Location;
			((APawn*)Recent)->Rotation = Rotation;
			((APawn*)Recent)->Velocity = Velocity;
		}
		
		if ( !bTearOff && (Level->TimeSeconds - Channel->LastFullUpdateTime < 0.09f) )
		{
			DOREP(Pawn,PlayerReplicationInfo); 
#endif
		return Ptr;
#if !U2_RETAIL
		}
	}
	Channel->LastFullUpdateTime = Level->TimeSeconds;

	if ( bTearOff
		&& (StaticClass()->ClassFlags & CLASS_NativeReplication)
		&& (Role==ROLE_Authority) && bNetDirty )
	{
		DOREP(Pawn,TearOffMomentum);
	}

	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( (Role==ROLE_Authority) && bNetDirty )
		{
#endif
	DOREP(Pawn,PlayerReplicationInfo);
#if !U2_RETAIL
			DOREP(Pawn,Health);
			DOREP(Pawn,bCanBeRevived);
			DOREP(Pawn,TeamIndex);
			if ( (bNetOwner || ((APawn*)Recent)->Controller) && (!Controller || Map->CanSerializeObject(Controller)) )
			{
#endif
	DOREP(Pawn,Controller);
#if U2_RETAIL
	if( !bNetOwner )
#else
			}
			if( bNetOwner )
#endif
	{
#if U2_RETAIL
		DOREP(Pawn,bSteadyFiring);
	}
	else
	{
		DOREP(Pawn,Health);
#endif
		DOREP(Pawn,SelectedItem);
		DOREP(Pawn,GroundSpeed);
		DOREP(Pawn,WaterSpeed);
		DOREP(Pawn,AirSpeed);
		DOREP(Pawn,AccelRate);
		DOREP(Pawn,JumpZ);
		DOREP(Pawn,AirControl);
#if !U2_RETAIL
				DOREP(Pawn,DamageIndicatorAngle);
			}
			else
			{
				DOREP(Pawn,bSteadyFiring);
				DOREP(Pawn,ViewPitch);
#endif
	}
	DOREP(Pawn,HitDamageType);
	DOREP(Pawn,TakeHitLocation);
#if U2_RETAIL
	DOREP(Pawn,AnimStatus);
#endif
	DOREP(Pawn,AnimAction);
	DOREP(Pawn,bSimulateGravity);
#if U2_RETAIL
	DOREP(Pawn,Stance);
	DOREP(Pawn,DesiredStance);
#else
			DOREP(Pawn,bIsCrouched);
#endif
	DOREP(Pawn,bIsWalking);
#if U2_RETAIL
	if( bTearOff )
#else
			DOREP(Pawn,bIsTyping);
			DOREP(Pawn,HeadScale);
			if ( !bTearOff )
			{
#endif
		DOREP(Pawn,TearOffMomentum);
#if !U2_RETAIL
			}
			if( Health <= 0 )
				DOREP(Pawn,DeathAnim);
		}
	}
#endif
	return Ptr;
	unguard;
}

// Stock 0x10363db0.
INT* AController::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AController::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetDirty && Role==ROLE_Authority )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( bNetDirty && (Role==ROLE_Authority) )
#endif
	{
		DOREP(Controller,PlayerReplicationInfo);
		DOREP(Controller,Pawn);
		if( bNetOwner )
#if !U2_RETAIL
			{
#endif
			DOREP(Controller,PawnClass);
#if !U2_RETAIL
			}
		}
		if( bDemoRecording )
		{
			DOREP(Actor,Rotation);
			DOREP(Controller,Pawn); 
			if( RemoteRole==ROLE_AutonomousProxy )
				DOREP(Actor,Location);
		}
#endif
	}
	return Ptr;
	unguard;
}

// Stock 0x10363fe0.
#if !U2_RETAIL
// (CE Engine.dll 0x103df920)
#endif
INT* APlayerController::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(APlayerController::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AController::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetOwner && Role==ROLE_Authority )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( bNetOwner && (Role==ROLE_Authority) )
#endif
	{
		if( bNetDirty )
		{
#if U2_RETAIL
			DOREP(PlayerController,ViewTarget);
#endif
			DOREP(PlayerController,GameReplicationInfo);
#if !U2_RETAIL
			DOREP(PlayerController,bPendingVote);
			DOREP(PlayerController,CameraDist);
#endif
		}
#if U2_RETAIL
		if( (ViewTarget != Pawn) && ViewTarget->IsA(APawn::StaticClass()) )
#else
			if ( (GetViewTarget() != Pawn) && ViewTarget->IsA(APawn::StaticClass()) )
#endif
		{
			DOREP(PlayerController,TargetViewRotation);
			DOREP(PlayerController,TargetEyeHeight);
			DOREP(PlayerController,TargetWeaponViewOffset);
#if !U2_RETAIL
			}
#endif
		}
	}
	return Ptr;
	unguard;
}

// Stock 0x10364330.
INT* AMover::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AMover::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
#endif
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( Role==ROLE_Authority )
		{
			DOREP(Mover,SimOldPos);
			DOREP(Mover,SimOldRotPitch);
			DOREP(Mover,SimOldRotYaw);
			DOREP(Mover,SimOldRotRoll);
			DOREP(Mover,SimInterpolate);
			DOREP(Mover,RealPosition);
			DOREP(Mover,RealRotation);
		}
		DOREP(Actor,Velocity);
	}
	return Ptr;
	unguard;
}

// Stock 0x103647b0.
INT* APhysicsVolume::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(APhysicsVolume::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && Role==ROLE_Authority && bSkipActorPropertyReplication && !bNetInitial )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( (Role==ROLE_Authority) && bSkipActorPropertyReplication && !bNetInitial )
#endif
	{
		DOREP(Actor,Location);
		DOREP(Actor,Rotation);
		DOREP(Actor,Base);
		if( Base && !Base->bWorldGeometry )
		{
			DOREP(Actor,RelativeLocation);
			DOREP(Actor,RelativeRotation);
			DOREP(Actor,AttachmentBone);
		}
	}
#if !U2_RETAIL
		if ( (Role==ROLE_Authority) && bNetDirty )
		{
			DOREP(PhysicsVolume,Gravity);
		}
	}
#endif
	return Ptr;
	unguard;
}

// Stock 0x10364b60.
INT* ALevelInfo::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(ALevelInfo::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( (Role==ROLE_Authority) && bNetDirty )
#endif
	{
		DOREP(LevelInfo,Pauser);
		DOREP(LevelInfo,TimeDilation);
#if !U2_RETAIL
			DOREP(LevelInfo,DefaultGravity);
#endif
	}
#if !U2_RETAIL
		if( (Role==ROLE_Authority) && bNetInitial )
		{
			DOREP(LevelInfo,KarmaTimeScale);
			DOREP(LevelInfo,RagdollTimeScale);
			DOREP(LevelInfo,KarmaGravScale);
		}
	}
	return Ptr;
	unguard;
}

INT* AReplicationInfo::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AReplicationInfo::GetOptimizedRepList);
	if ( !bSkipActorPropertyReplication )
		Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
#endif
	return Ptr;
	unguard;
}

// Stock 0x10364cf0.
#if !U2_RETAIL
// (CE Engine.dll 0x103e0ba0)
#endif
INT* APlayerReplicationInfo::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(APlayerReplicationInfo::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( (Role==ROLE_Authority) && bNetDirty )
#endif
	{
		DOREP(PlayerReplicationInfo,Score);
		DOREP(PlayerReplicationInfo,Deaths);
#if U2_RETAIL
		DOREP(PlayerReplicationInfo,HasFlag);
#else
			DOREP(PlayerReplicationInfo,bHasArtifact);
			DOREP(PlayerReplicationInfo,HasArtifact);
			DOREP(PlayerReplicationInfo,bArtifactOnRadar);
			DOREP(PlayerReplicationInfo,RadarArtifactIconBase);

			if ( !bNetOwner || bDemoRecording )
			{
#endif
		DOREP(PlayerReplicationInfo,Ping);
#if U2_RETAIL
		DOREP(PlayerReplicationInfo,PlayerLocation);
#else
			}
 			DOREP(PlayerReplicationInfo,PlayerVolume);
			DOREP(PlayerReplicationInfo,PlayerZone);
#endif
		DOREP(PlayerReplicationInfo,PlayerName);
		DOREP(PlayerReplicationInfo,Team);
		DOREP(PlayerReplicationInfo,TeamID);
#if !U2_RETAIL
			DOREP(PlayerReplicationInfo,PawnClass);
#endif
		DOREP(PlayerReplicationInfo,VoiceType);
#if !U2_RETAIL
			DOREP(PlayerReplicationInfo,bAdmin);
#endif
		DOREP(PlayerReplicationInfo,bIsFemale);
#if U2_RETAIL
		DOREP(PlayerReplicationInfo,bFeigningDeath);
#endif
		DOREP(PlayerReplicationInfo,bIsSpectator);
#if !U2_RETAIL
			DOREP(PlayerReplicationInfo,bOnlySpectator);
#endif
		DOREP(PlayerReplicationInfo,bWaitingPlayer);
		DOREP(PlayerReplicationInfo,bReadyToPlay);
#if U2_RETAIL
		DOREP(PlayerReplicationInfo,TalkTexture);
#endif
		DOREP(PlayerReplicationInfo,bOutOfLives);
#if !U2_RETAIL
			DOREP(PlayerReplicationInfo,bWaitingToRespawn);
			DOREP(PlayerReplicationInfo,bLockedIn);
			DOREP(PlayerReplicationInfo,CharacterName);
			DOREP(PlayerReplicationInfo,RespawnPoint);
			DOREP(PlayerReplicationInfo,AmmoEquipedPct);
			DOREPARRAY(PlayerReplicationInfo,StatPlrScore);
			DOREPARRAY(PlayerReplicationInfo,StatMVPScore);
			DOREPARRAY(PlayerReplicationInfo,StatMVPName);
#endif
		if ( bNetInitial )
		{
			DOREP(PlayerReplicationInfo,bBot);
			DOREP(PlayerReplicationInfo,StartTime);
#if !U2_RETAIL
			}
#endif
		}
	}
	return Ptr;
	unguard;
}

// Stock 0x103655d0.
#if !U2_RETAIL
// (CE Engine.dll 0x103e1c60)
#endif
INT* AGameReplicationInfo::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AGameReplicationInfo::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
#endif
	{
#if !U2_RETAIL
		if( (Role==ROLE_Authority) && bNetDirty )
		{
			DOREP(GameReplicationInfo,RemainingTime);
#endif
		DOREP(GameReplicationInfo,RemainingMinute);
		DOREP(GameReplicationInfo,bStopCountDown);
#if !U2_RETAIL
			DOREP(GameReplicationInfo,bMatchHasBegun);
#endif
		DOREP(GameReplicationInfo,Winner);
#if !U2_RETAIL
			DOREP(GameReplicationInfo,FlagPos);
			DOREP(GameReplicationInfo,MatchID);
			DOREP(GameReplicationInfo,PendingKick);
			DOREP(GameReplicationInfo,PollOwner);
			DOREP(GameReplicationInfo,VoteTimeRemaining);
			DOREP(GameReplicationInfo,NumVotes);
			DOREP(GameReplicationInfo,NumVotesRequired);
			DOREP(GameReplicationInfo,bKickBan);
			DOREPARRAY(GameReplicationInfo,CarriedObjectState);
#endif
		DOREPARRAY(GameReplicationInfo,Teams);
		if ( bNetInitial )
		{
			DOREP(GameReplicationInfo,GameName);
			DOREP(GameReplicationInfo,GameClass);
			DOREP(GameReplicationInfo,bTeamGame);
#if U2_RETAIL
			DOREP(GameReplicationInfo,RemainingTime);
#endif
			DOREP(GameReplicationInfo,ElapsedTime);
			DOREP(GameReplicationInfo,ServerName);
			DOREP(GameReplicationInfo,ShortName);
			DOREP(GameReplicationInfo,AdminName);
			DOREP(GameReplicationInfo,AdminEmail);
#if U2_RETAIL
			DOREP(GameReplicationInfo,Region);
#else
				DOREP(GameReplicationInfo,ServerRegion);
#endif
			DOREP(GameReplicationInfo,MOTDLine1);
			DOREP(GameReplicationInfo,MOTDLine2);
			DOREP(GameReplicationInfo,MOTDLine3);
			DOREP(GameReplicationInfo,MOTDLine4);
			DOREP(GameReplicationInfo,GoalScore);
			DOREP(GameReplicationInfo,TimeLimit);
#if !U2_RETAIL
				DOREP(GameReplicationInfo,MaxLives);
			}
			DOREPARRAY(GameReplicationInfo,ReplicatedActorIDs);
			DOREPARRAY(GameReplicationInfo,ReplicatedActorTeams);
			DOREPARRAY(GameReplicationInfo,ReplicatedActorLocs);
			DOREPARRAY(GameReplicationInfo,ReplicatedActorIcons);
			DOREPARRAY(GameReplicationInfo,ReplicatedActorServerChanges);
			DOREP(GameReplicationInfo,ReplicatedActorTotalServerChanges);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Red_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Red_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Red_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Red_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Red_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Red_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Red_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Red_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Red_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Red_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Red_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Red_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Blue_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Blue_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot0_Blue_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Blue_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Blue_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot1_Blue_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Blue_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Blue_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot2_Blue_Carried);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Blue_Dropped);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Blue_Stored);
			DOREP(GameReplicationInfo,bArtBG_Slot3_Blue_Carried);
			DOREP(GameReplicationInfo,bArt_Defense_Slot0);
			DOREP(GameReplicationInfo,bArt_Health_Slot0);
			DOREP(GameReplicationInfo,bArt_Shield_Slot0);
			DOREP(GameReplicationInfo,bArt_Skill_Slot0);
			DOREP(GameReplicationInfo,bArt_Stamina_Slot0);
			DOREP(GameReplicationInfo,bArt_WeaponDamage_Slot0);
			DOREP(GameReplicationInfo,bArt_Defense_Slot1);
			DOREP(GameReplicationInfo,bArt_Health_Slot1);
			DOREP(GameReplicationInfo,bArt_Shield_Slot1);
			DOREP(GameReplicationInfo,bArt_Skill_Slot1);
			DOREP(GameReplicationInfo,bArt_Stamina_Slot1);
			DOREP(GameReplicationInfo,bArt_WeaponDamage_Slot1);
			DOREP(GameReplicationInfo,bArt_Defense_Slot2);
			DOREP(GameReplicationInfo,bArt_Health_Slot2);
			DOREP(GameReplicationInfo,bArt_Shield_Slot2);
			DOREP(GameReplicationInfo,bArt_Skill_Slot2);
			DOREP(GameReplicationInfo,bArt_Stamina_Slot2);
			DOREP(GameReplicationInfo,bArt_WeaponDamage_Slot2);
			DOREP(GameReplicationInfo,bArt_Defense_Slot3);
			DOREP(GameReplicationInfo,bArt_Health_Slot3);
			DOREP(GameReplicationInfo,bArt_Shield_Slot3);
			DOREP(GameReplicationInfo,bArt_Skill_Slot3);
			DOREP(GameReplicationInfo,bArt_Stamina_Slot3);
			DOREP(GameReplicationInfo,bArt_WeaponDamage_Slot3);
			DOREP(GameReplicationInfo,bEnergySource0);
			DOREP(GameReplicationInfo,bEnergySource1);
			DOREP(GameReplicationInfo,bEnergySource2);
			DOREP(GameReplicationInfo,bEnergySource3);
			DOREP(GameReplicationInfo,bEnergySource4);
			DOREP(GameReplicationInfo,bEnergySource5);
			DOREP(GameReplicationInfo,bEnergySource6);
			DOREP(GameReplicationInfo,bEnergySource7);
			DOREP(GameReplicationInfo,bEnergySource8);
			DOREP(GameReplicationInfo,bEnergySource9);
			DOREP(GameReplicationInfo,bEnergySource10);
			DOREP(GameReplicationInfo,bEnergySource11);
			DOREP(GameReplicationInfo,bEnergySource12);
			DOREP(GameReplicationInfo,bEnergySource13);
			DOREP(GameReplicationInfo,bEnergySource14);
			DOREP(GameReplicationInfo,bEnergySource15);
			DOREP(GameReplicationInfo,bEnergySourceRed0);
			DOREP(GameReplicationInfo,bEnergySourceRed1);
			DOREP(GameReplicationInfo,bEnergySourceRed2);
			DOREP(GameReplicationInfo,bEnergySourceRed3);
			DOREP(GameReplicationInfo,bEnergySourceRed4);
			DOREP(GameReplicationInfo,bEnergySourceRed5);
			DOREP(GameReplicationInfo,bEnergySourceRed6);
			DOREP(GameReplicationInfo,bEnergySourceRed7);
			DOREP(GameReplicationInfo,bEnergySourceBlue0);
			DOREP(GameReplicationInfo,bEnergySourceBlue1);
			DOREP(GameReplicationInfo,bEnergySourceBlue2);
			DOREP(GameReplicationInfo,bEnergySourceBlue3);
			DOREP(GameReplicationInfo,bEnergySourceBlue4);
			DOREP(GameReplicationInfo,bEnergySourceBlue5);
			DOREP(GameReplicationInfo,bEnergySourceBlue6);
			DOREP(GameReplicationInfo,bEnergySourceBlue7);
			DOREP(GameReplicationInfo,bEnergySourceRed8);
			DOREP(GameReplicationInfo,bEnergySourceRed9);
			DOREP(GameReplicationInfo,bEnergySourceRed10);
			DOREP(GameReplicationInfo,bEnergySourceRed11);
			DOREP(GameReplicationInfo,bEnergySourceRed12);
			DOREP(GameReplicationInfo,bEnergySourceRed13);
			DOREP(GameReplicationInfo,bEnergySourceRed14);
			DOREP(GameReplicationInfo,bEnergySourceRed15);
			DOREP(GameReplicationInfo,bEnergySourceBlue8);
			DOREP(GameReplicationInfo,bEnergySourceBlue9);
			DOREP(GameReplicationInfo,bEnergySourceBlue10);
			DOREP(GameReplicationInfo,bEnergySourceBlue11);
			DOREP(GameReplicationInfo,bEnergySourceBlue12);
			DOREP(GameReplicationInfo,bEnergySourceBlue13);
			DOREP(GameReplicationInfo,bEnergySourceBlue14);
			DOREP(GameReplicationInfo,bEnergySourceBlue15);
			DOREPARRAY(GameReplicationInfo,ConsumerClassListCountsRed);
			DOREPARRAY(GameReplicationInfo,ConsumerClassListCountsBlue);
			DOREPARRAY(GameReplicationInfo,ConsumerClassListEnergyRed);
			DOREPARRAY(GameReplicationInfo,ConsumerClassListEnergyBlue);
			DOREP(GameReplicationInfo,EnergyConsumptionPerSecRed);
			DOREP(GameReplicationInfo,EnergyConsumptionPerSecBlue);
#endif
		}
	}
	return Ptr;
	unguard;
}

// Stock 0x103661d0.
INT* ATeamInfo::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(ATeamInfo::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && Role==ROLE_Authority )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( Role==ROLE_Authority )
#endif
	{
		if ( bNetDirty )
		{
			DOREP(TeamInfo,Score);
#if U2_RETAIL
			DOREP(TeamInfo,Flag);
#else
				DOREP(TeamInfo,HomeBase);
				DOREP(TeamInfo,EnergyLevel);
#endif
		}
		if ( bNetInitial )
		{
			DOREP(TeamInfo,TeamName);
			DOREP(TeamInfo,TeamIndex);
#if !U2_RETAIL
				DOREP(TeamInfo,TeamIcon);
#endif
			DOREP(TeamInfo,TeamColor);
			DOREP(TeamInfo,AltTeamColor);
#if U2_RETAIL
			DOREP(TeamInfo,TeamIcon);
#else
			}
#endif
		}
	}
	return Ptr;
	unguard;
}

// Stock 0x103665e0.
INT* APickup::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(APickup::GetOptimizedRepList);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
#if U2_RETAIL
		if ( !bOnlyReplicateHidden )
			return AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
		DOREP(Actor,bHidden)
#else
		if ( bOnlyReplicateHidden )
		{
			DOREP(Actor,bHidden);
		}
		else
			Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
#endif
	}
	return Ptr;
	unguard;
}

// Stock 0x10366710.
INT* AInventory::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AInventory::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetOwner && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( bNetOwner && (Role==ROLE_Authority) && bNetDirty )
#endif
	{
		DOREP(Inventory,ThirdPersonActor);
#if U2_RETAIL
		DOREP(Inventory,StatusIcon);
#endif
		DOREP(Inventory,Charge);
#if !U2_RETAIL
		}
#endif
	}
	return Ptr;
	unguard;
}

// Stock 0x10366930.
#if !U2_RETAIL
// (CE Engine.dll 0x103e6aa0)
#endif
INT* AWeapon::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AWeapon::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AInventory::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetOwner && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if ( bNetOwner && (Role == ROLE_Authority) && bNetDirty )
#endif
	{
#if U2_RETAIL
		DOREP(Weapon,AmmoType);
#else
			DOREP(Weapon,AmmoIndex);
			DOREPARRAY(Weapon,AmmoAmount);
			DOREPARRAY(Weapon,ClipRoundsRemaining);
#endif
		DOREP(Weapon,Affector);
#if U2_RETAIL
		DOREP(Weapon,ReloadCount);
#else
		}
	}
	return Ptr;
	unguard;
}

INT* ACarriedObject::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(ACarriedObject::GetOptimizedRepList);

	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if ( Role == ROLE_Authority )
		{
			DOREP(CarriedObject,bHome);
			DOREP(CarriedObject,bHeld);
			DOREP(CarriedObject,HolderPRI);
		}
#endif
	}
	return Ptr;
	unguard;
}

// Stock 0x10366b50.
INT* AWeaponAttachment::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AWeaponAttachment::GetOptimizedRepList);
#if U2_RETAIL
	Ptr = AActor::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && !bNetOwner && Role==ROLE_Authority && bNetDirty )
#else
	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if ( bNetDirty && (!bNetOwner  || bDemoRecording || bRepClientDemo) && (Role == ROLE_Authority) )
#endif
	{
		DOREP(WeaponAttachment,FlashCount);
		DOREP(WeaponAttachment,FiringMode);
#if !U2_RETAIL
			DOREP(WeaponAttachment,bAutoFire);
		}
#endif
	}
	return Ptr;
	unguard;
}

#if U2_RETAIL
// Stock 0x10366ce0.
INT* AAmmunition::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
	guard(AAmmunition::GetOptimizedRepList);
	Ptr = AInventory::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetOwner && Role==ROLE_Authority && bNetDirty )
		DOREP(Ammunition,AmmoAmount);
	return Ptr;
	unguard;
}

#endif
// Stock 0x10366df0.
INT* APowerups::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
{
#if U2_RETAIL
	guard(APowerups::GetOptimizedRepList);
	Ptr = AInventory::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( (StaticClass()->ClassFlags & CLASS_NativeReplication) && bNetOwner && Role==ROLE_Authority && bNetDirty )
#else
	guard(APowerup::GetOptimizedRepList);

	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if( bNetOwner && (Role==ROLE_Authority) && bNetDirty )
#endif
	{
		DOREP(Powerups,bActivatable);
		DOREP(Powerups,bActive);
#if !U2_RETAIL
			DOREP(Powerups,NumCopies);
		}
#endif
	}
	return Ptr;
	unguard;
}

void AActor::ReplicateAnim(INT channel, FName SequenceName, FLOAT Rate, FLOAT Frame, FLOAT TweenR, FLOAT Last, UBOOL bLoop)
{
	guard(AActor::ReplicateAnim);

	// only replicate animations on channel 0 
	if ( !bReplicateAnimations || (channel != 0) )
		return;

	FLOAT NewRate = (Last == 0.f) ? 124.f : 31 * (4.f + Clamp(Rate,-4.f,4.f));

	if ( (SimAnim.AnimSequence != SequenceName)
		|| (SimAnim.AnimRate != NewRate)
		|| (SimAnim.bAnimLoop != bLoop) )
		bNetDirty = true;

	SimAnim.AnimSequence = SequenceName;
	SimAnim.bAnimLoop = bLoop;
	SimAnim.AnimRate = NewRate;
	SimAnim.AnimFrame = 127 * (1.f + Clamp(Frame,-1.f,1.f));
	SimAnim.TweenRate = 4 * Clamp(TweenR,0.f,63.f);
	unguard;
}

/* PlayReplicatedAnim()
Play the animation represented by the current value of SimAnim
*/
void AActor::PlayReplicatedAnim()
{
	guard(AActor::PlayReplicatedAnim);

	Mesh->MeshGetInstance(this);
	MeshInstance->PlayAnim(	0,
							SimAnim.AnimSequence,
							(FLOAT(SimAnim.AnimRate) - 124.f)/31.f,
							4.f/SimAnim.TweenRate,
							SimAnim.bAnimLoop);
	MeshInstance->SetAnimFrame( 0, (FLOAT(SimAnim.AnimFrame) - 127.f)/127.f );
	unguard;
}

UBOOL AActor::IsAnimating(int Channel) const
{
	if( DrawType == DT_Mesh && Mesh )
	{
		// (Stock 0x1035fa80: the instance MeshGetInstance returns, which for an inventory item drawn with its third
		// person mesh is AInventory::ThirdPersonMeshInstance, not MeshInstance.)
#if U2_RETAIL
		return Mesh->MeshGetInstance(this)->IsAnimating( Channel );
#else
		Mesh->MeshGetInstance(this);
		return MeshInstance->IsAnimating( Channel );
#endif
	}
	return false;
}

void AActor::UpdateAnimation(FLOAT DeltaSeconds)
{
	guardSlow(AActor::UpdateAnimation);

	if( Mesh && DrawType==DT_Mesh )	
		Mesh->MeshGetInstance(this)->UpdateAnimation(DeltaSeconds);

	unguardSlow;
}

void AActor::NotifyAnimEnd( int Channel )
{
	eventAnimEnd(Channel);
}

/*-----------------------------------------------------------------------------
	AActor networking implementation.
-----------------------------------------------------------------------------*/

//
// Static variables for networking (Legend: kept per received variable, PreVarReceive / PostVarReceive).
//
static FVector   SavedLocation;				// stock 0x10638210
static FVector   SavedRelativeLocation;		// stock 0x1063821c
static FRotator  SavedRotation;				// stock 0x10638228
static FRotator  SavedRelativeRotation;		// stock 0x10638234
static AActor*   SavedBase;					// stock 0x10621854
static DWORD     SavedCollision;			// stock 0x10621850
static FLOAT	 SavedRadius;				// stock 0x1062184c
static FLOAT     SavedHeight;				// stock 0x10621848
static FAnimRep  SavedSimAnim;				// stock 0x10638240
static FVector	 SavedSimInterpolate;		// stock 0x1063824c
static FLOAT	 SavedDrawScale;			// stock 0x10621844
static FVector	 SavedDrawScale3D;			// stock 0x10638258
static BYTE		 SavedPhysics;
static BYTE		 SavedDrawType;				// stock 0x10621840
#if !U2_RETAIL
static FName	 SavedAnimAction;
static FLOAT	 SavedHeadScale;
static FCompressedPosition SavedPawnPosition;
static UMaterial*  SavedRepSkin;
static FLOAT	SavedGravity;
static UBOOL	SavedHardAttach;
#endif

//
// Skins.
//
// Stock 0x10367170.
UMaterial* AActor::GetSkin( INT Index )
{
	if( Index < Skins.Num() )
		return Skins(Index);
	return NULL;
}

#if U2_RETAIL
// Stock 0x10302930 (inline in the stock headers): the material a line check that hit the actor hit - its first
// skin, else its texture.
UMaterial* AActor::GetHitTexture( const FCheckResult& Hit )
{
	for( INT i=0; i<Skins.Num(); i++ )
		if( Skins(i) )
			return Skins(i);
	return Texture;
}

// Stock 0x10301e80 (inline in the stock headers).
FPlane AActor::Light( FSceneNode* SceneNode, FTransSample& Sample, DWORD Flags )
{
	return FPlane(0,0,0,0);
}

// Stock 0x103602d0: a world trace straight down from TestLocation; whether it hit world geometry.
UBOOL AActor::GetHitBelowLocation( ULevel* InLevel, FCheckResult& Hit, const FVector& TestLocation, FLOAT TraceDist )
{
	InLevel->SingleLineCheck( Hit, NULL, TestLocation + FVector(0.f,0.f,-1.f) * TraceDist, TestLocation, TRACE_World, FVector(0.f,0.f,0.f) );
	if( !Hit.Actor )
		return 0;
	return Hit.Actor->bWorldGeometry;
}

// Stock 0x10367540: how far a floor of the slope hit rises within the actor's collision radius; -1 (and the
// details logged) for a floor steeper than 85 degrees. (The third parameter is not used.)
FLOAT AActor::GetFloatHeightAtCenter( const AActor* Actor, const FCheckResult& Hit, INT bUnused )
{
	FLOAT CosTheta = Hit.Normal | FVector(0.f,0.f,1.f);
	FLOAT Theta = appAcos( CosTheta );
	FLOAT TanTheta = appTan( Theta );
	if( Abs(Theta) > 1.4835298f )
	{
		GLog->Logf( NAME_Log, TEXT("WARNING: GetFloatHeightAtCenter -- floor is too steep below %s (%f)!"), Actor->GetName(), Theta * 180.f * 0.3183098861837907 );
		GLog->Logf( NAME_Log, TEXT("         costheta: %f  theta: %f  tantheta: %f  Offset: %f"), CosTheta, Theta, TanTheta, -1.0 );
		GLog->Logf( NAME_Log, TEXT("         Location:   %f,%f,%f"), Actor->Location.X, Actor->Location.Y, Actor->Location.Z );
		GLog->Logf( NAME_Log, TEXT("         Hit.Location:  %f,%f,%f"), Hit.Location.X, Hit.Location.Y, Hit.Location.Z );
		GLog->Logf( NAME_Log, TEXT("         Hit.Normal:    %f,%f,%f"), Hit.Normal.X, Hit.Normal.Y, Hit.Normal.Z );
		GLog->Logf( NAME_Log, TEXT("         Hit.Primitive: %s"), Hit.Primitive->GetName() );
		GLog->Logf( NAME_Log, TEXT("         Hit.Actor: %s"), Hit.Actor->GetName() );
		return -1.f;
	}
	return Abs(TanTheta) * Actor->CollisionRadius;
}

// Stock 0x10367740: the height of the actor's location over the world geometry below it (at most MaxDist down,
// 65535 for none), less the floor's rise at the centre with bAtCenter; -10000000 when there is none.
FLOAT AActor::GetHeightAboveFloor( ULevel* InLevel, INT bAtCenter, FLOAT MaxDist, INT bUnused )
{
	guard(AActor::GetHeightAboveFloor);
	if( MaxDist <= 0.f )
		MaxDist = 65535.f;
	FCheckResult Hit(1.f);
	if( !GetHitBelowLocation( InLevel, Hit, Location, MaxDist ) )
		GLog->Logf( NAME_Log, TEXT("WARNING: GetHeightAboveFloor -- failed to hit anything < %0.3f units below %s!"), MaxDist, GetName() );
	else
	{
		if( Hit.Normal.Z < 0.f )
		{
			GLog->Logf( NAME_Log, TEXT("WARNING: GetHeightAboveFloor -- hit normal is facing down below %s!"), GetName() );
			GLog->Logf( NAME_Log, TEXT("  HitNormal: %f,%f,%f  HitLocation: %f,%f,%f"), Hit.Normal.X, Hit.Normal.Y, Hit.Normal.Z, Hit.Location.X, Hit.Location.Y, Hit.Location.Z );
		}
		if( !bAtCenter )
			return (Location - Hit.Location).Size();
		FLOAT Offset = GetFloatHeightAtCenter( this, Hit, bUnused );
		if( Offset >= 0.f )
			return (Location - Hit.Location).Size() - Offset;
	}
	return -10000000.f;
	unguard;
}

// Stock 0x10367990: moves the actor straight up or down to Height over the floor (a static actor too); logs a
// height or an X/Y it did not end up at. Whether it moved.
UBOOL AActor::PlaceAboveFloor( ULevel* InLevel, FLOAT Height, INT bAtCenter, FLOAT MaxDist )
{
	guard(AActor::PlaceAboveFloor);
	UBOOL bMoved = 0;
	if( MaxDist <= 0.f )
		MaxDist = 65535.f;
	FLOAT OldHeight = GetHeightAboveFloor( InLevel, bAtCenter, MaxDist, 0 );
	if( OldHeight != -10000000.f && (bAtCenter || OldHeight != Height) )
	{
		UBOOL bWasStatic = bStatic;
		FLOAT OldX = Location.X;
		FLOAT OldY = Location.Y;
		bStatic = 0;
		FCheckResult Hit(1.f);
		if( !InLevel->MoveActor( this, FVector(0.f,0.f,Height - OldHeight), Rotation, Hit, 1, 1, 0, 0 ) )
			GLog->Logf( NAME_Log, TEXT("WARNING: PlaceAboveFloor -- failed to set location for %s"), GetName() );
		else
			bMoved = 1;
		bStatic = bWasStatic;
		FLOAT NewHeight = GetHeightAboveFloor( InLevel, bAtCenter, MaxDist, 1 );
		if( Abs(NewHeight - Height) > 0.002f )
			GLog->Logf( NAME_Log, TEXT("WARNING: PlaceAboveFloor -- %s ended up %0.3f units above floor instead of %0.3f!"), GetName(), NewHeight, Height );
		if( Location.X != OldX || Location.Y != OldY )
			GLog->Logf( NAME_Log, TEXT("WARNING: PlaceAboveFloor -- %s X/Y position changed: %0.3f,%0.3f --> %0.3f,%0.3f"), GetName(), OldX, OldY, Location.X, Location.Y );
	}
	return bMoved;
	unguard;
}

// Stock 0x10306df0 (inline in the stock headers).
FLOAT AActor::WorldVolumetricRadius() const
{
	return 25.f * ((INT)VolumeRadius + 1);
}

// Stock 0x10309d20 (inline in the stock headers): a weapon's projectors follow its owner.
AActor* AWeapon::GetProjectorBase()
{
	return Owner;
}

// Stock 0x103b2de0.
INT AWeapon::PlayerControlled()
{
	return Owner ? Owner->PlayerControlled() : 0;
}
#endif

//
// Net priority.
//
// Stock 0x103671a0.
#if U2_RETAIL
FLOAT AActor::GetNetPriority( AActor* Sent, FLOAT Time, FLOAT Lag )
#else
FLOAT AActor::GetNetPriority( FVector& ViewPos, FVector& ViewDir, AActor* Sent, FLOAT Time, FLOAT Lag )
#endif
{
#if !U2_RETAIL
	guardSlow(AActor::GetNetPriority);
#endif
	if ( bAlwaysRelevant )
		return NetPriority * Time * ::Min(NetUpdateFrequency * 0.1f, 1.f);
	else
		return NetPriority * Time;
#if !U2_RETAIL
	unguardSlow;
#endif
}

//
// The variables whose arrival PreVarReceive / PostVarReceive handle.
//
// Stock 0x1035fbc0.
#if U2_RETAIL
bool AActor::GoodFName( FName Name )
#else
FLOAT AActor::GetAmbientVolume(FLOAT Attenuation)
#endif
{
#if U2_RETAIL
	static FName NAME_RepLocation(TEXT("Location"), FNAME_Add);
	static FName NAME_RepRotation(TEXT("Rotation"), FNAME_Add);
	static FName NAME_RepRelativeLocation(TEXT("RelativeLocation"), FNAME_Add);
	static FName NAME_RepRelativeRotation(TEXT("RelativeRotation"), FNAME_Add);
	static FName NAME_RepBase(TEXT("Base"), FNAME_Add);
	static FName NAME_RepSimAnim(TEXT("SimAnim"), FNAME_Add);
	static FName NAME_RepCollideActors(TEXT("bCollideActors"), FNAME_Add);
	static FName NAME_RepCollisionRadius(TEXT("CollisionRadius"), FNAME_Add);
	static FName NAME_RepCollisionHeight(TEXT("CollisionHeight"), FNAME_Add);
	return Name == NAME_RepLocation || Name == NAME_RepRotation || Name == NAME_RepRelativeLocation
		|| Name == NAME_RepRelativeRotation || Name == NAME_RepBase || Name == NAME_RepSimAnim
		|| Name == NAME_RepCollideActors || Name == NAME_RepCollisionRadius || Name == NAME_RepCollisionHeight;
#else
	guardSlow(AActor::GetAmbientVolume);

	if( bFullVolume )
		return SoundVolume / 255.f;
	else
		return Attenuation * SoundVolume / 255.f;

	unguardSlow;
#endif
}

// Stock 0x1035fe60.
#if U2_RETAIL
bool AMover::GoodFName( FName Name )
#else
void AActor::PreNetReceive()
#endif
{
#if U2_RETAIL
	static FName NAME_RepSimInterpolate(TEXT("SimInterpolate"), FNAME_Add);
	return Name == NAME_RepSimInterpolate || AActor::GoodFName( Name );
}

//
// Called immediately before a variable is received from the remote.
//
// Stock 0x1035ff00.
void AActor::PreVarReceive( FName VarName )
{
	if( !GoodFName(VarName) )
		return;
#else
	guard(AActor::PreNetReceive);
#endif
	SavedLocation   = Location;
	SavedRotation   = Rotation;
	SavedRelativeLocation   = RelativeLocation;
	SavedRelativeRotation   = RelativeRotation;
	SavedBase       = Base;
#if !U2_RETAIL
	SavedCollision  = bCollideActors;
#endif
	SavedRadius     = CollisionRadius;
	SavedHeight     = CollisionHeight;
#if U2_RETAIL
	SavedCollision  = bCollideActors;
#endif
	SavedSimAnim    = SimAnim;
	SavedDrawScale	= DrawScale;
	SavedDrawScale3D = DrawScale3D;
	SavedDrawType	= DrawType;
#if !U2_RETAIL
	SavedPhysics = Physics;
	SavedRepSkin = RepSkin;
	SavedHardAttach	= bHardAttach;
	if( bCollideActors )
		GetLevel()->Hash->RemoveActor( this );
	unguard;
#endif
}

// Stock 0x10360090.
#if U2_RETAIL
void AMover::PreVarReceive( FName VarName )
#else
void APawn::PreNetReceive()
#endif
{
#if U2_RETAIL
	if( !GoodFName(VarName) )
		return;
#else
	guard(AActor::PreNetReceive);

	SavedPawnPosition = PawnPosition;
	SavedAnimAction = AnimAction;
	SavedHeadScale = HeadScale;
	AActor::PreNetReceive();
	unguard;
}

void AMover::PreNetReceive()
{
	guard(AMover::PreNetReceive);
#endif
	SavedSimInterpolate = SimInterpolate;
#if U2_RETAIL
	AActor::PreVarReceive( VarName );
#else
	AActor::PreNetReceive();
	unguard;
#endif
}

//
// Called immediately after a variable is received from the remote.
//
// Stock 0x1036bf80.
#if U2_RETAIL
void AActor::PostVarReceive( FName VarName )
#else
void ALevelInfo::PreNetReceive()
#endif
{
#if U2_RETAIL
	guard(AActor::PostVarReceive);
	if( !GoodFName(VarName) )
		return;
#else
	guard(ALevelInfo::PreNetReceive);

	SavedGravity = DefaultGravity;
	AActor::PreNetReceive();
	unguard;
}

void ALevelInfo::PostNetReceive()
{
	guard(ALevelInfo::PostNetReceive);

	if ( DefaultGravity != SavedGravity )
		GetDefaultPhysicsVolume()->Gravity.Z = DefaultGravity;

	AActor::PostNetReceive();
	unguard;
}
//
// Always called immediately after properties are received from the remote.
//
// (CE Engine.dll 0x103eb8f0) A replicated skin that leaves every skin slot empty empties the skin array.
void AActor::PostNetReceive()
{
	guard(AActor::PostNetReceive);
#endif

	// A physics mode that this actor cannot have is not taken over.
	if
	(	Physics!=SavedPhysics && Physics!=PHYS_Karma
	&&	(Physics>=PHYS_MAX || IsA(AKVehicle::StaticClass()) || IsA(ASVehicle::StaticClass())) )
		Physics = SavedPhysics;

	Exchange ( Location,        SavedLocation  );
	Exchange ( Rotation,        SavedRotation  );
	Exchange ( RelativeLocation,        SavedRelativeLocation  );
	Exchange ( RelativeRotation,        SavedRelativeRotation  );
	Exchange ( Base,            SavedBase      );
	ExchangeB( bCollideActors,  SavedCollision );
	Exchange ( CollisionRadius, SavedRadius    );
	Exchange ( CollisionHeight, SavedHeight    );
	Exchange ( DrawScale, SavedDrawScale       );
	Exchange ( DrawScale3D, SavedDrawScale3D   );
	Exchange ( DrawType, SavedDrawType       );
#if !U2_RETAIL
	Exchange ( RepSkin, SavedRepSkin	       );
	ExchangeB( bHardAttach, SavedHardAttach );

	if( bCollideActors )
		GetLevel()->Hash->AddActor( this );
#endif

	if( Mesh && NEQ(SimAnim,SavedSimAnim, NULL, NULL) )
		PlayReplicatedAnim();
#if !U2_RETAIL
	if( CollisionRadius!=SavedRadius || CollisionHeight!=SavedHeight )
		SetCollisionSize( SavedRadius, SavedHeight );
	if( bCollideActors!=SavedCollision )
		SetCollision( SavedCollision, bBlockActors, bBlockPlayers );
#endif
	if( Location!=SavedLocation )
		PostNetReceiveLocation();
	if( Rotation!=SavedRotation )
	{
		FCheckResult Hit;
		GetLevel()->MoveActor( this, FVector(0,0,0), SavedRotation, Hit, 0, 0, 0, 1 );
	}
#if U2_RETAIL
	if( CollisionRadius!=SavedRadius || CollisionHeight!=SavedHeight )
		SetCollisionSize( SavedRadius, SavedHeight );
	if( bCollideActors!=SavedCollision )
		SetCollision( SavedCollision, bBlockActors, bBlockPlayers );
#endif
	if ( DrawScale!=SavedDrawScale )
		SetDrawScale(SavedDrawScale);
	if ( DrawScale3D!=SavedDrawScale3D )
		SetDrawScale3D(SavedDrawScale3D);
	if ( DrawType != SavedDrawType )
		SetDrawType(EDrawType(SavedDrawType));
#if U2_RETAIL
	if( Base!=SavedBase )
#else
	UBOOL bBaseChanged = ( Base!=SavedBase );
	if( bBaseChanged )
#endif
	{
#if !U2_RETAIL
		bHardAttach = SavedHardAttach;
#endif
		// Base changed.
		if( SavedBase )
		{
#if U2_RETAIL
			AActor::NotifyBump( SavedBase );
			SavedBase->AActor::NotifyBump( this );
#else
			eventBump( SavedBase );
			SavedBase->eventBump( this );
#endif
		}
		UBOOL bRelativeLocationChanged = (SavedRelativeLocation != RelativeLocation);
		UBOOL bRelativeRotationChanged = (SavedRelativeRotation != RelativeRotation);
		SetBase( SavedBase );
		if ( !bRelativeLocationChanged )
			SavedRelativeLocation = RelativeLocation;
		if ( !bRelativeRotationChanged )
			SavedRelativeRotation = RelativeRotation;
	}
#if !U2_RETAIL
	else
	{
		// If the base didn't change, but the 'hard attach' flag did, re-base this actor.
		if(SavedHardAttach != bHardAttach)
		{
			bHardAttach = SavedHardAttach;

			SetBase( NULL );
			SetBase( Base );
		}
	}
#endif
	if ( Base && !Base->bWorldGeometry )
	{
#if U2_RETAIL
		if ( AttachmentBone == NAME_None )
#else
		if ( bAlwaysZeroBoneOffset && Base->Mesh && Base->Mesh->IsA(USkeletalMesh::StaticClass()) )
			SavedRelativeLocation = FVector(0.f,0.f,0.f);
		if ( AttachmentBone != NAME_None )
#endif
		{
#if U2_RETAIL
			if ( RelativeLocation != SavedRelativeLocation )
#else
			RelativeLocation = SavedRelativeLocation;
			RelativeRotation = SavedRelativeRotation;
		}
		else
		{
			if ( bBaseChanged || (RelativeLocation != SavedRelativeLocation) )
			{
#endif
				GetLevel()->FarMoveActor( this, Base->Location + SavedRelativeLocation, 0, 1, 1 );
#if U2_RETAIL
			if ( RelativeRotation != SavedRelativeRotation )
#else
				RelativeLocation = SavedRelativeLocation;
			}
			if ( bBaseChanged || (RelativeRotation != SavedRelativeRotation) )
#endif
			{
				FCheckResult Hit;
				FCoords Coords = GMath.UnitCoords / Base->Rotation;
				FCoords PartCoords = GMath.UnitCoords / SavedRelativeRotation;
				PartCoords = PartCoords * Coords.Transpose();
				FRotator NewRotation = PartCoords.OrthoRotation();
				GetLevel()->MoveActor( this, FVector(0,0,0), NewRotation, Hit, 0, 0, 0, 1 );
			}
		}
#if !U2_RETAIL
	}
	bJustTeleported = 0;

	// (no mesh has 256 skins)
	if ( SavedRepSkin != RepSkin && RepSkinIndex>=0 && RepSkinIndex<256 )
	{


		// request to add a skin entry
		if ( RepSkinIndex >= Skins.Num() )
		{
			// Expand the array and zero out new entries
			INT OldCount = Skins.Num();
			Skins.Reserve( RepSkinIndex+1 );
			for( int i=OldCount; i < Skins.Num(); i++ )
				Skins(i) = NULL;
		}

		if( RepSkinIndex < Skins.Num() )
			Skins(RepSkinIndex) = SavedRepSkin;

		UBOOL bHasSkin = 0;
		for( INT i=0; i<Skins.Num(); i++ )
			if( Skins(i) )
				bHasSkin = 1;
		if( !bHasSkin )
			Skins.Empty();

		RepSkin = SavedRepSkin;
	}

    if ( bNetNotify )
        eventPostNetReceive();
	unguard;
}

void AActor::PostNetReceiveLocation()
{
	guardSlow(AActor::PostNetReceiveLocation);

	GetLevel()->FarMoveActor( this, SavedLocation, 0, 1, 1 );
	unguardSlow;
}

void APawn::PostNetReceive()
{
	guardSlow(APawn::PostNetReceive);

	if ( (SavedPawnPosition.Location != PawnPosition.Location)
		|| (SavedPawnPosition.Rotation != PawnPosition.Rotation)
		|| (SavedPawnPosition.Velocity != PawnPosition.Velocity) )
	{
		Location = PawnPosition.Location;
		Rotation = PawnPosition.Rotation;
		Velocity = PawnPosition.Velocity;
	}
	AActor::PostNetReceive();
	if ( SavedAnimAction != AnimAction && AnimAction != NAME_None )
		eventSetAnimAction(AnimAction);
	if ( SavedHeadScale != HeadScale )
		eventSetHeadScale(HeadScale);
	unguardSlow;
}

void APawn::PostNetReceiveLocation()
{
	guardSlow(APawn::PostNetReceiveLocation);

	if( Role == ROLE_SimulatedProxy )
	{
		FCheckResult Hit(1.f);
		if ( GetLevel()->EncroachingWorldGeometry(Hit,SavedLocation,GetCylinderExtent(),0,Level) )
		{
			if ( CollisionRadius == GetClass()->GetDefaultActor()->CollisionRadius )
				SetCollisionSize(CollisionRadius - 1.f, CollisionHeight - 1.f);
			bSimGravityDisabled = true;
		}
		else if ( Velocity.IsZero() )
			bSimGravityDisabled = true;
#endif
		else
		{
#if U2_RETAIL
			RelativeLocation = SavedRelativeLocation;
			RelativeRotation = SavedRelativeRotation;
#else
			SavedLocation.Z += 2.f;
			bSimGravityDisabled = false;
		}
		FVector OldLocation = Location;
		GetLevel()->FarMoveActor( this, SavedLocation, 0, 1, 1 );
		if ( !bSimGravityDisabled )
	{
		// smooth out movement of other players to account for frame rate induced jitter
		// look at whether location is a reasonable approximation already 
		// if so only partially correct
			FVector Dir = OldLocation - Location;
			FLOAT StartError = Dir.Size();
			if ( StartError > 4.f )
		{
				StartError = ::Min(0.5f * StartError,CollisionRadius);
				Dir.Normalize();
				moveSmooth(StartError * Dir);
#endif
		}
	}
#if U2_RETAIL
	bJustTeleported = 0;
	// (The stock code makes this test twice.)
	if ( bTearOff && (Level->NetMode == NM_Client) )
#else
	}
	else
		AActor::PostNetReceiveLocation();
	unguardSlow;
}

void AMover::PostNetReceive()
#endif
	{
#if U2_RETAIL
		Role = ROLE_Authority;
		RemoteRole = ROLE_None;
	}
	unguard;
}

// Stock 0x1036c6d0.
void AMover::PostVarReceive( FName VarName )
{
	guard(AMover::PostVarReceive);
	if( !GoodFName(VarName) )
		return;
	AActor::PostVarReceive( VarName );
#else
	guard(AMover::PostNetReceive);

	AActor::PostNetReceive();
#endif
	if( SavedSimInterpolate != SimInterpolate )
	{
#if U2_RETAIL
		FLOAT Alpha = SimInterpolate.X * 0.01f;
#endif
		OldPos = SimOldPos;
#if U2_RETAIL
		PhysAlpha = Alpha;
		PhysRate = SimInterpolate.Y * 0.01f;
#endif
		OldRot.Yaw = SimOldRotYaw;
		OldRot.Pitch = SimOldRotPitch;
		OldRot.Roll = SimOldRotRoll;
#if !U2_RETAIL
		PhysAlpha = SimInterpolate.X * 0.01f;
		PhysRate = SimInterpolate.Y * 0.01f;
#endif
		INT keynums = (INT) SimInterpolate.Z;
		KeyNum = keynums & 255;
		PrevKeyNum = keynums >> 8;
		setPhysics( PHYS_MovingBrush );
		bInterpolating = true;
	}
	unguard;
}

// Stock 0x103671f0.
#if U2_RETAIL
void AActor::PostNetReceiveLocation()
#else
void APlayerReplicationInfo::PostNetReceive()
#endif
{
#if U2_RETAIL
	GetLevel()->FarMoveActor( this, SavedLocation, 0, 1, 1 );
#else
	guard(APlayerReplicationInfo::PostNetReceive);

	AActor::PostNetReceive();
	if ( Level->NetMode == NM_Client )
	{
		if( GetLevel()->NetDriver &&
			GetLevel()->Engine->Client->Viewports(0)->Actor->PlayerReplicationInfo == this )
			Ping -= (INT) ((GetLevel()->NetDriver->ServerConnection->AverageFrameTime * 1000) / 2);
		if( Ping < 0 )
			Ping = 0;

		if ( PreviousName != PlayerName )
		{
			OldName = PreviousName;
			PreviousName = PlayerName;
			eventClientNameChange();
#endif
}

// Stock 0x10367230: a simulated pawn that moves is only partly corrected toward the received place.
#if U2_RETAIL
void APawn::PostNetReceiveLocation()
#else
		if ( CharacterName != OldCharacterName )
#endif
{
#if U2_RETAIL
	guard(APawn::PostNetReceiveLocation);

	if( Role == ROLE_SimulatedProxy && !Velocity.IsNearlyZero() && ((Location - SavedLocation).SizeSquared() < 10000.f) )
	{
		FLOAT StartErrorSq = (Location - SavedLocation).SizeSquared();
		FVector TestLocation = Location;
		if ( StartErrorSq <= 4.f * CollisionRadius * CollisionRadius )
		{
			TestLocation.X += (SavedLocation.X - Location.X) * 0.15f;
			TestLocation.Y += (SavedLocation.Y - Location.Y) * 0.15f;
		}
		else
		{
			moveSmooth( (SavedLocation - Location) * 0.35f );
			if ( (Location - SavedLocation).SizeSquared() > StartErrorSq * 0.75f )
			{
				TestLocation.X += (SavedLocation.X - Location.X) * 0.5f;
				TestLocation.Y += (SavedLocation.Y - Location.Y) * 0.5f;
#else
			OldCharacterName = CharacterName;
			eventUpdateCharacter();
#endif
			}
		}
#if U2_RETAIL
		TestLocation.Z = SavedLocation.Z;
		FCheckResult Hit(1.f);
		// (stock: SinglePointCheck without actors, slot 0xdc: 1 = the place is free)
		if ( GetLevel()->SinglePointCheck( Hit, TestLocation, FVector(CollisionRadius,CollisionRadius,CollisionHeight), 0, Level, 0 ) == 1 )
#else
	unguard;
}

void AWeaponAttachment::PostNetReceive()
#endif
		{
#if U2_RETAIL
			GetLevel()->FarMoveActor( this, TestLocation, 0, 1, 1 );
			return;
#else
	guard(AWeaponAttachment::PostNetReceive);


	// If FlashCount changes, or bAutoFire changes state,
	// Trigger the ThirdPersonEffects

	AActor::PostNetReceive();

	if ( Instigator && (Instigator == Base || Instigator->ConglomerateID) && !Instigator->bDeleteMe 
		&& (!Instigator->IsLocallyControlled() || (Instigator->Controller && Instigator->Controller->bDemoOwner)) )
	{
		if (Instigator->FlashCount != FlashCount) 
		{
			Instigator->FlashCount = FlashCount;
			eventThirdPersonEffects();
		}
		
		if (Instigator->bAutoFire != bAutoFire)
		{
			Instigator->bAutoFire = bAutoFire;
			eventThirdPersonEffects();
#endif
		}
	}
#if U2_RETAIL
	GetLevel()->FarMoveActor( this, SavedLocation, 0, 1, 1 );
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	APlayerPawn implementation.
-----------------------------------------------------------------------------*/

//
// Set the player.
//
// Stock 0x10368f70.
void APlayerController::SetPlayer( UPlayer* InPlayer )
{
	guard(APlayerController::SetPlayer);
	check(InPlayer!=NULL);

	// Detach old player.
	if( InPlayer->Actor )
		InPlayer->Actor->Player = NULL;

	// Set the viewport.
	Player = InPlayer;
	InPlayer->Actor = this;

	// initialize the input system only if local player
#if U2_RETAIL
	if ( InPlayer->IsA(UViewport::StaticClass()) )
#else
	UNetDriver* Driver = GetLevel()->NetDriver;
	if( (ClientCap>1800) && Driver && Driver->ServerConnection )
		Player->CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Clamp( ClientCap, 1800, Driver->MaxClientRate );

	// initialize the input system only if local player
	if ( Cast<UViewport>(InPlayer) )
#endif
		eventInitInputSystem();

	// Debug message.
#if U2_RETAIL
	debugf( NAME_Log, TEXT("Possessed PlayerPawn: %s"), GetFullName() );

	unguard;
#else
	if( Level->NetMode == NM_Client && GetLevel()->Engine->Audio )
	{
		GetLevel()->Engine->Audio->SetViewport(CastChecked<UViewport>(InPlayer));
		GetLevel()->Engine->Audio->EnterVoiceChat();
#endif
}

// Stock 0x1036aa60: the exec managers go with the controller.
#if U2_RETAIL
void APlayerController::Destroy()
{
	guard(APlayerController::Destroy);
	for( INT i=0; i<ExecManagers.Num(); i++ )
		ExecManagers(i)->DeleteUObject();
	ExecManagers.Empty();
	AActor::Destroy();
#else
	eventInitPlayer();
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	AZoneInfo.
-----------------------------------------------------------------------------*/

void AZoneInfo::PostEditChange()
{
	guard(AZoneInfo::PostEditChange);
	Super::PostEditChange();
	if( GIsEditor )
	{
		XLevel->Engine->Flush(0);
		AmbientVector = FGetHSV(AmbientHue,AmbientSaturation,AmbientBrightness);

		for(INT ActorIndex = 0;ActorIndex < XLevel->Actors.Num();ActorIndex++)
			if(XLevel->Actors(ActorIndex))
				XLevel->Actors(ActorIndex)->ClearRenderData();
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	AActor.
-----------------------------------------------------------------------------*/

// Stock 0x10369070.
void AActor::Destroy()
{
	guard(AActor::Destroy);

#if U2_RETAIL
	if( RenderInterface )
	{
		RenderInterface->DeleteUObject();
		RenderInterface = NULL;
	}
#endif

	INT i;
	while( (i=Projectors.Num()) > 0)
	{
		Projectors(i-1)->RemoveReference();
		Projectors.Remove(i-1);		
	}

	// (The stock code frees what LightingTag and ActorTag point at, a plain block and a block of two matrices;
	// nothing in this tree stores pointers there.)
#if U2_RETAIL
	if( LightingTag )
#else
	for(INT ProjectorIndex = 0;ProjectorIndex < StaticMeshProjectors.Num();ProjectorIndex++)
#endif
	{
#if U2_RETAIL
		appFree( (void*)(PTRINT)LightingTag );
		LightingTag = 0;
#else
		StaticMeshProjectors(ProjectorIndex)->RenderInfo->RemoveReference();
		delete StaticMeshProjectors(ProjectorIndex);
#endif
	}
#if U2_RETAIL
	if( ActorTag )
#else
	StaticMeshProjectors.Empty();

	if(LightRenderData)
#endif
	{
#if U2_RETAIL
		appFree( (void*)(PTRINT)ActorTag );
		ActorTag = 0;
#else
		delete LightRenderData;
		LightRenderData = NULL;
#endif
	}

	// (Here the stock code calls an empty function with the actor, XMP's KTermActorKarma.)

#if U2_RETAIL
	if( KParams )
	{
		delete KParams;
		KParams = NULL;
	}
	if( MeshInstance )
#else
	if(ActorRenderData)
	{
		delete ActorRenderData;
		ActorRenderData = NULL;
	}

#ifdef WITH_KARMA
    KTermActorKarma(this);
	if(XLevel)
		XLevel->KContactGenActors.RemoveItem( this );

	// If this is not a garbage-collection destroy, manually destroy the KParams.
	if( KParams && !PurgingGarbage() ) 
	{
		delete KParams;
		KParams = NULL;
	}
#endif

    if( this->IsInOctree() )
#endif
	{
#if U2_RETAIL
		MeshInstance->DeleteUObject();
		MeshInstance = NULL;
#else
		if(XLevel && XLevel->Hash)
			XLevel->Hash->RemoveActor(this);
		else
			debugf( TEXT("Destroying Actor (%s) that is in Octree - but can't find Octree."), this->GetName() );
#endif
	}

	UObject::Destroy();

#if U2_RETAIL
	unguard;
}

// Stock 0x103691c0.
void AInventory::Destroy()
{
	guard(AInventory::Destroy);
	if( ThirdPersonMeshInstance )
	{
		ThirdPersonMeshInstance->DeleteUObject();
		ThirdPersonMeshInstance = NULL;
	}
	AActor::Destroy();
#endif
	unguard;
}

// Stock 0x103601d0.
void AActor::PostLoad()
{
	guard(AActor::PostLoad);
	Super::PostLoad();

	if( GetClass()->ClassFlags & CLASS_Localized )
#if U2_RETAIL
		LoadLocalized( 0 );	// (the retail Core's LoadLocalized(Propagate, Class=NULL); the stock passes 0, NULL)
#else
		LoadLocalized();
#endif
	if( Brush )
		Brush->SetFlags( RF_Transactional );
	if( Brush && Brush->Polys )
		Brush->Polys->SetFlags( RF_Transactional );
	// (Here the stock code calls an empty function with the actor, XMP's KInitActorKarma.)

#if U2_RETAIL
	unguard;
#else
	for ( INT i=0; i<Attached.Num(); i++ )
		if ( (Attached(i) == NULL) || (Attached(i)->Base != this) )
		{
			Attached.Remove(i);
			i--;
#endif
}

// Stock 0x10360140: actors are destroyed through the level, never deleted as objects.
#if U2_RETAIL
void AActor::DeleteUObject()
{
	guard(AActor::DeleteUObject);
	check(0);
#else
#ifdef WITH_KARMA
    KInitActorKarma(this);
#endif
#endif
	unguard;
}

#if 1 //NEW (mdf)
#ifdef WITH_KARMA
#if !U2_RETAIL
void AActor::InitActorKarma()
{
    KInitActorKarma( this );
}
#endif
#endif
#endif

// Stock 0x103602a0.
void AActor::ProcessEvent( UFunction* Function, void* Parms, void* Result )
{
	guardSlow(AActor::ProcessEvent);
#if U2_RETAIL
	if( Level->bBegunPlay || (GIsEditor && GIsScriptable) )
#else
	if( Level->bBegunPlay && !PurgingGarbage() )
#endif
		Super::ProcessEvent( Function, Parms, Result );
	unguardSlow;
}

// Stock 0x1036ba10.
void AActor::PostEditChange()
{
	guard(AActor::PostEditChange);
	Super::PostEditChange();
#if !U2_RETAIL
	for ( INT i=0; i<Attached.Num(); i++ )
		if ( Attached(i) == NULL )
		{
			Attached.Remove(i);
			i--;
		}
#endif
	if( GIsEditor )
		bLightChanged = 1;
	ClearRenderData();
	unguard;
}






// Stock 0x10367c50.
#if U2_RETAIL
void AActor::SetCollision( UBOOL NewCollideActors, UBOOL NewBlockActors, UBOOL NewBlockPlayers )
#else
void AActor::PreEditUndo()
{
	guard(AActor::PreEditUndo);

	// Before we do undo things to the actor, we remove it from the octree.

	// Don't bother doing anything if we dont have collision on.
	if(bCollideActors)
	{
		ULevel* level = GetLevel();
		if( !level || !level->Hash )
			return;

		level->Hash->RemoveActor(this);
	}

	unguard;
}

// Called after we have done undo things.
void AActor::PostEditUndo()
{
	guard(AActor::PostEditUndo);

	// After we have done undo things to the actor, we put it back in to the octree.
	// The undo stuff may have messed with the actors octree info, but we know for sure
	// it isn't in there because we removed it in PreEditUndo, so we reset it here.
	ClearOctreeData();

	if(bCollideActors)
	{
		ULevel* level = GetLevel();
		if( !level || !level->Hash )
			return;

		level->Hash->AddActor(this);
	}

	unguard;
}

// WARNING: This does NOT remove the Actor from the Octree. Almost always you should use Hash->RemoveActor.
// This is just to re-zero the data if you are sure the actor is not in the octree.
void AActor::ClearOctreeData()
{
	guard(AActor::ClearOctreeData);

	OctreeNodes.Empty();

	unguard;
}


//
// Set the actor's collision properties.
//
void AActor::SetCollision
(
	UBOOL NewCollideActors,
	UBOOL NewBlockActors,
	UBOOL NewBlockPlayers
)
#endif
{
	guard(AActor::SetCollision);
#if !U2_RETAIL
	UBOOL OldCollideActors = bCollideActors;
#endif
	if( bCollideActors && GetLevel()->Hash )
#if !U2_RETAIL
	{
#endif
		GetLevel()->Hash->RemoveActor( this );
#if !U2_RETAIL
	}
	
	// Untouch everything if we're turning collision off.
	if( bCollideActors && !NewCollideActors )
	{
		for( int i=0; i<Touching.Num(); )
		{
			if( Touching(i) )
				Touching(i)->EndTouch( this, 0 );
			else
				i++;
		}
	}
#endif
	bCollideActors = NewCollideActors;
	bBlockActors   = NewBlockActors;
	bBlockPlayers  = NewBlockPlayers;
	if( bCollideActors && GetLevel()->Hash )
#if !U2_RETAIL
	{
#endif
		GetLevel()->Hash->AddActor( this );
#if !U2_RETAIL
	}
	
	// Touch.
	if( NewCollideActors && !OldCollideActors )
	{
		FMemMark Mark(GMem);
		FCheckResult* FirstHit = GetLevel()->Hash ? GetLevel()->Hash->ActorEncroachmentCheck( GMem, this, Location, Rotation, TRACE_AllColliding, 0 ) : NULL;	
		for( FCheckResult* Test = FirstHit; Test; Test=Test->GetNext() )
			if(	Test->Actor!=this &&
				!Test->Actor->IsJoinedTo(this) &&
				Test->Actor != Level )
			{ 
				if( !IsBlockedBy(Test->Actor) ) 
					BeginTouch( Test->Actor );
			}						
		Mark.Pop();
	}
#endif
	bNetDirty = true;	// for network replication
#if !U2_RETAIL
#ifdef WITH_KARMA
	if(bBlockKarma && !GIsEditor) // Never generate contacts in the editor
	{
		// If turning on bCollideActors for an actor with bBlockKarma true and in a Karma physics mode,
		// add it to the KActorContactGen list.
		if(bCollideActors && !OldCollideActors && (Physics == PHYS_KarmaRagDoll || Physics == PHYS_Karma) )
			KActorContactGen(this, 1);
		// If turning off bCollideActors, ensure it is no longer in the contact gen list, and remove any existing pairs.
		else if(!bCollideActors && OldCollideActors)
		{
			KActorContactGen(this, 0);
			KGoodbyeActorAffectedPairs(this);
		}
	}
#endif
#endif
	unguard;
}

//
// Set collision size.
//
// Stock 0x1036baa0.
void AActor::SetCollisionSize( FLOAT NewRadius, FLOAT NewHeight )
{
	guard(AActor::SetCollisionSize);
#if U2_RETAIL
	if( bCollideActors && GetLevel()->Hash )
#else
	if( bCollideActors && GetLevel() && GetLevel()->Hash )
#endif
		GetLevel()->Hash->RemoveActor( this );
	CollisionRadius = NewRadius;
	CollisionHeight = NewHeight;
#if U2_RETAIL
	if( bCollideActors && GetLevel()->Hash )
#else
	if( bCollideActors && GetLevel() && GetLevel()->Hash )
#endif
		GetLevel()->Hash->AddActor( this );
	bNetDirty = true;	// for network replication
#if U2_RETAIL
	ClearRenderData();
#endif
	unguard;
}


// Stock 0x1036bb80.
void AActor::SetDrawScale( FLOAT NewScale )
{
	guard(AActor::SetDrawScale);
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->RemoveActor( this );
	DrawScale = NewScale;
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->AddActor( this );
	bNetDirty = true;	// for network replication
	ClearRenderData();
	unguard;
}
#if !U2_RETAIL
void AActor::SetStaticMesh( UStaticMesh* NewStaticMesh)
{
	guard(AActor::SetStaticMesh);

	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->RemoveActor( this );

	StaticMesh = NewStaticMesh;

	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->AddActor( this );

	bNetDirty = true;
	ClearRenderData();

	unguard;
}
#endif


// Stock 0x1036bc50.
void AActor::SetDrawType( EDrawType NewDrawType )
{
#if U2_RETAIL
	guard(AActor::SetDrawType);
#else
	guard(AActor::SetDrawScale);
#endif
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->RemoveActor( this );
	DrawType = NewDrawType;
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->AddActor( this );
	bNetDirty = true;	// for network replication
	ClearRenderData();
	unguard;
}

// Stock 0x1036bd20.
void AActor::SetDrawScale3D( FVector NewScale3D )
{
	guard(AActor::SetDrawScale3D);
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->RemoveActor( this );
	DrawScale3D = NewScale3D;
	if( bCollideActors && GetLevel()->Hash )
		GetLevel()->Hash->AddActor( this );
	bNetDirty = true;	// for network replication
	ClearRenderData();
	unguard;
}

/* Update relative rotation - called by ULevel::MoveActor()
 don't update RelativeRotation if attached to a bone -
 if attached to a bone, only update RelativeRotation directly
*/
void AActor::UpdateRelativeRotation()
{
	guard(AActor::UpdateRelativeRotation);

	if ( !Base || Base->bWorldGeometry || (AttachmentBone != NAME_None) )
		return;

	// update RelativeRotation which is the rotation relative to the base's rotation
	FCoords BaseCoords = GMath.UnitCoords * Base->Rotation;
	FCoords Coords = GMath.UnitCoords / Rotation;

	FCoords RelativeCoords = Coords/BaseCoords.OrthoRotation();
	RelativeRotation = RelativeCoords.OrthoRotation();

	unguard;
}



//
// Return whether this actor overlaps another.
// Called normally from MoveActor, to see if we should 'untouch' things.
// Normally - the only things that can overlap an actor are:
// Volumes, Projectors and FluidSurfaces
// However, we also use this test during ActorEncroachmentCheck, so we support
// Encroachers (ie. Movers and Karma actors) overlapping actors.
//
// Stock 0x10367d30.
UBOOL AActor::IsOverlapping( AActor* Other, FCheckResult* Hit )
{
	guardSlow(AActor::IsOverlapping);
	checkSlow(Other!=NULL);

	if ( (this->IsBrush() && Other->IsBrush()) || (Other == Level) )
	{
		// We cannot detect whether these actors are overlapping so we say they aren't.
		return 0;
	}

	// Things dont overlap themselves
	if(this == Other)
		return 0;

	// Things that do encroaching (movers, karma actors etc.) can't encroach each other!
	if(this->IsEncroacher() && Other->IsEncroacher())
#if !U2_RETAIL
		return 0;

	// Things that are joined together dont overlap.
	if( this->IsJoinedTo(Other) || Other->IsJoinedTo(this) )
		return 0;

	// If one only affects pawns, and the other isn't a pawn, dont check.
	if(this->bOnlyAffectPawns && !Other->IsA(APawn::StaticClass()))
		return 0;

	if(Other->bOnlyAffectPawns && !this->IsA(APawn::StaticClass()))
#endif
		return 0;

	// If one thing doesn't block non-zero traces, they can't overlap
	if(!this->bBlockNonZeroExtentTraces || !Other->bBlockNonZeroExtentTraces)
		return 0;

	AActor* PrimitiveActor = this;
	AActor* BoxActor = Other;
	
	// Projectors should always use their primitive - fastest option.
	if( this->IsA(AProjector::StaticClass()) )
	{
		PrimitiveActor = this;
		BoxActor = Other;	
	}
	else
	if( Other->IsA(AProjector::StaticClass()) )
	{
		BoxActor = this;
		PrimitiveActor = Other;	
	}
	// If one is a volume or fluid surface- make sure you us its primitive.
	else if( this->IsVolumeBrush() || this->IsA(AFluidSurfaceInfo::StaticClass()) )
	{
		PrimitiveActor = this;
		BoxActor = Other;	
	}
	else 
	if( Other->IsVolumeBrush() || Other->IsA(AFluidSurfaceInfo::StaticClass()) )
	{
		BoxActor = this;
		PrimitiveActor = Other;	
	}
	// If one is an encroacher, use its primitive.
	// This is quite expensive, but should only happen for pushing pawns around,
	// where you need the accuracy.
	else 
	if(this->IsEncroacher())
	{
		PrimitiveActor = this;
		BoxActor = Other;	
	}
	else
	if(Other->IsEncroacher())
	{
		BoxActor = this;
		PrimitiveActor = Other;	
	}
	else
	{
		// See if cylinder actors are overlapping.
		return
			( (Square(Location.Z - Other->Location.Z) < Square(CollisionHeight + Other->CollisionHeight))
			&&	(Square(Location.X - Other->Location.X) + Square(Location.Y - Other->Location.Y)
				< Square(CollisionRadius + Other->CollisionRadius)) );
	}

	// PointCheck primitive with box
	// (The stock code passes *Hit as it is, which a caller's NULL would break.)
	FCheckResult TestHit;
	if(Hit==NULL)
		Hit = &TestHit;
	
#if 1
	return PrimitiveActor->GetPrimitive()->PointCheck( *Hit, PrimitiveActor, 
			BoxActor->GetPrimitive()->GetEncroachCenter(BoxActor), 
			BoxActor->GetPrimitive()->GetEncroachExtent(BoxActor), 0 )==0;
#else
	// DEBUGGING! Print point check if it takes too long.
	DWORD Time=0;
	clock(Time);

	UBOOL pCheck = PrimitiveActor->GetPrimitive()->PointCheck( *Hit, PrimitiveActor, 
			BoxActor->GetPrimitive()->GetEncroachCenter(BoxActor), 
			BoxActor->GetPrimitive()->GetEncroachExtent(BoxActor), 0 )==0;

	unclock(Time);
	FLOAT mSec = Time * GSecondsPerCycle * 1000.f;
	if(mSec > 1.f)
		debugf(TEXT("IOL: Testing: P:%s - B:%s Time: %f"), PrimitiveActor->GetName(), BoxActor->GetName(), mSec );

	return pCheck;
#endif

	unguardSlow;
}

//
// Get the actor's primitive.
//
UPrimitive* AActor::GetPrimitive()
{
	guardSlow(AActor::GetPrimitive);

	if		( Mesh				)	return Mesh;
	else if ( StaticMesh )			return (UPrimitive*) StaticMesh;
	else if	( AntiPortal		)	return AntiPortal;
	else if	( GetLevel()->Engine)	return GetLevel()->Engine->Cylinder;
	else							return NULL;
	unguardSlow;
}

UPrimitive* ABrush::GetPrimitive()
{
	guardSlow(ABrush::GetPrimitive);
	if		( Brush				)	return Brush;
	else if	( GetLevel()->Engine)	return GetLevel()->Engine->Cylinder;
	else							return NULL;
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Movement
-----------------------------------------------------------------------------*/

UBOOL AActor::Move( FVector Delta, UBOOL bTest )
{
	guardSlow(AActor::Move);
	FCheckResult Hit(1.0);
	return GetLevel()->MoveActor( this, Delta, Rotation, Hit, bTest );
	unguardSlow;
}

UBOOL AActor::SetLocation( FVector NewLocation )
{
	guardSlow(AActor::SetLocation);
	return GetLevel()->FarMoveActor( this, NewLocation );
	unguardSlow;
}

UBOOL AActor::SetRotation( FRotator NewRotation )
{
	guardSlow(AActor::SetRotation);
	FCheckResult Hit(1.0);
	return GetLevel()->MoveActor( this, FVector(0,0,0), NewRotation, Hit );
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Actor touch minions.
-----------------------------------------------------------------------------*/

static UBOOL TouchTo( AActor* Actor, AActor* Other )
{
	guard(TouchTo);
	check(Actor);
	check(Other);
	check(Actor!=Other);

	for ( INT j=0; j<Actor->Touching.Num(); j++ )
	  if ( Actor->Touching(j) == Other )
		return 1;
 
	// Make Actor touch TouchActor.
	Actor->Touching.AddItem(Other);
	Actor->eventTouch( Other );

	// See if first actor did something that caused an UnTouch.
	INT i = 0;
	return ( Actor->Touching.FindItem(Other,i) );

	unguard;
}

//
// Note that TouchActor has begun touching Actor.
//
// This routine is reflexive.
//
// Handles the case of the first-notified actor changing its touch status.
//
// Stock 0x1036be00: when the other actor's touch undoes this one, the touch ends.
void AActor::BeginTouch( AActor* Other )
{
	guard(AActor::BeginTouch);

	// Perform reflective touch.
#if U2_RETAIL
	if( TouchTo( this, Other ) && !TouchTo( Other, this ) )
		EndTouch( Other, 0 );
#else
	if( TouchTo( this, Other ) )
		TouchTo( Other, this );
#endif

	unguard;
}

//
// Note that TouchActor is no longer touching Actor.
//
// If NoNotifyActor is specified, Actor is not notified but
// TouchActor is (this happens during actor destruction).
//
void AActor::EndTouch( AActor* Other, UBOOL bNoNotifySelf )
{
	guard(AActor::EndTouch);
	check(Other!=this);

	// Notify Actor.
	INT i=0;
	if ( !bNoNotifySelf && Touching.FindItem(Other,i) )
	{
		eventUnTouch( Other );
	}
	Touching.RemoveItem(Other);

	if ( Other->Touching.FindItem(this,i) )
	{
		Other->eventUnTouch( this );
		Other->Touching.RemoveItem(this);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	AActor member functions.
-----------------------------------------------------------------------------*/

//
// Destroy the actor.
//
// Stock 0x1036ac10: a level that loads moves the loading bar; the state of the mesh instance is saved with
// the actor (Legend, licensee version 19 on).
void AActor::Serialize( FArchive& Ar )
{
	guard(AActor::Serialize);
	Super::Serialize( Ar );
#if U2_RETAIL
	if( GIsLoadingLevel )
	{
		TObjectIterator<UGameEngine> It;
		if( *It )
			It->UpdateProgress();
	}
	if( Ar.LicenseeVer() > 18 && Ar.IsPersistent() )
	{
		if( Ar.IsSaving() )
		{
			INT SizePos = Ar.Tell();
			INT Size = 0;
			Ar << Size;
			INT Start = Ar.Tell();
			if( !GIsEditor && MeshInstance )
				MeshInstance->SerializeState( Ar );
			INT End = Ar.Tell();
			Size = End - Start;
			Ar.Seek( SizePos );
			Ar << Size;
			Ar.Seek( End );
		}
		else if( Ar.IsLoading() )
		{
			INT Size = 0;
			Ar << Size;
			INT Start = Ar.Tell();
			if( Size > 0 )
			{
				if( !GIsEditor && Mesh )
				{
					Mesh->MeshGetInstance( this );
					if( MeshInstance )
						MeshInstance->SerializeState( Ar );
				}
				Ar.Seek( Start + Size );
			}
		}
	}
#endif
	if(!Ar.IsLoading() && !Ar.IsSaving())
		Ar	<< Projectors
			<< StaticMeshProjectors;
	unguard;
}

void AActor::ClearRenderData()
{
	RenderRevision++;

	// Remove antiportals from the old zones they touch.

	if(!GIsEditor && AntiPortal)
	{
		for(INT LeafIndex = 0;LeafIndex < Leaves.Num();LeafIndex++)
		{
			FLeaf&	Leaf = XLevel->Model->Leaves(Leaves(LeafIndex));

			XLevel->ZoneRenderInfo(Leaf.iZone).AntiPortals.RemoveItem(this);
		}
	}
}

static bool ContainsBox( const FBox& a, const FBox& b )
{
    if( !a.IsValid )
        return false;
	if (!FPointBoxIntersection(b.Min,a))
		return false;
	if (!FPointBoxIntersection(b.Max,a))
		return false;
	return true;
}

float const PredictedBoxTweak = 128.0f;
// Stock 0x103696c0: an actor that does not predict its bounds (bRenderNoPredict) has its box taken at a small
// RenderBoundFactor; the actor's own AmbientColor adds to the light of its zones.
void AActor::UpdateRenderData()
{
	guard(AActor::UpdateRenderData);

#if U2_RETAIL
	clock(GRetailStats->Visibility_UpdateCycles);
#else
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_UpdateRenderData));	
#endif

	if( bDeleteMe ) // touch events dispatched from moveactor can cause this
#if !U2_RETAIL
	{
		unclock(GStats.DWORDStats(GEngineStats.STATS_Game_UpdateRenderData));	
#endif
		return;		// (the stock code leaves the counter running here)
#if !U2_RETAIL
	}
#endif

	check(ActorRenderData);
#if U2_RETAIL
	FBox OldBox;
	if( !bRenderNoPredict )
#else
	ActorRenderData->Update();

    if( !GIsEditor && ContainsBox( ActorRenderData->PredictedBox, ActorRenderData->BoundingBox ) ) 
#endif
	{
#if U2_RETAIL
		ActorRenderData->Update();
		OldBox = ActorRenderData->BoundingBox;
	}
#else
        FLOAT	AmbientGlow;       
	    if(GetAmbientLightingActor()->AmbientGlow == 255)
		    AmbientGlow = 0.25f + 0.2f * appSin(8.0f * Level->TimeSeconds);
#endif
	else
#if U2_RETAIL
	{
		FLOAT SavedRenderBoundFactor = RenderBoundFactor;
		RenderBoundFactor = 0.01f;
		ActorRenderData->Update();
		OldBox = ActorRenderData->BoundingBox;
		RenderBoundFactor = SavedRenderBoundFactor;
		ActorRenderData->Update();
	}

	if( !bRenderNoPredict && !GIsEditor && ContainsBox( ActorRenderData->PredictedBox, ActorRenderData->BoundingBox ) )
	{
		FLOAT	Glow;
		if( AmbientGlow == 255 )
			Glow = 0.25f + 0.2f * appSin(8.0f * Level->TimeSeconds);
		else
			Glow = AmbientGlow / 255.0;
		ActorRenderData->AmbientColor = FColor(FPlane(ActorRenderData->AmbientVector.X + Glow,ActorRenderData->AmbientVector.Y + Glow,ActorRenderData->AmbientVector.Z + Glow,0.f));
#else
		    AmbientGlow = GetAmbientLightingActor()->AmbientGlow / 255.0;
        ActorRenderData->AmbientColor = FColor(ActorRenderData->AmbientVector + FVector(AmbientGlow,AmbientGlow,AmbientGlow));
#endif

		// Add antiportals to the zones they touch.
		if( !GIsEditor && DrawType == DT_AntiPortal && AntiPortal )
		{
			for(INT LeafIndex = 0;LeafIndex < Leaves.Num();LeafIndex++)
			{
				FLeaf&	Leaf = XLevel->Model->Leaves(Leaves(LeafIndex));
				XLevel->ZoneRenderInfo(Leaf.iZone).AntiPortals.AddUniqueItem(this);
			}
		}

#if U2_RETAIL
		unclock(GRetailStats->Visibility_UpdateCycles);
#else
		unclock(GStats.DWORDStats(GEngineStats.STATS_Game_UpdateRenderData));
#endif
		return;
	}

	if ( Physics == PHYS_Rotating )
	{
		FVector center, extents;
		ActorRenderData->BoundingBox.GetCenterAndExtents(center, extents);
		ActorRenderData->PredictedBox.IsValid = 1;
		ActorRenderData->PredictedBox.Min = ActorRenderData->PredictedBox.Max = center;
		ActorRenderData->PredictedBox = ActorRenderData->PredictedBox.ExpandBy(extents.Size()*1.2f);
	}
#if !U2_RETAIL
    else if ( Physics == PHYS_None )
    {
        ActorRenderData->PredictedBox = ActorRenderData->BoundingBox;
    }
#endif
	else
	{
#if U2_RETAIL
		ActorRenderData->PredictedBox = OldBox;
		if ( Physics != PHYS_None && !bRenderNoPredict )
			ActorRenderData->PredictedBox = ActorRenderData->PredictedBox.ExpandBy(32.f);	// (stock 0x105171a0)
#else
        ActorRenderData->PredictedBox = ActorRenderData->BoundingBox;
        //ActorRenderData->PredictedBox += (ActorRenderData->BoundingBox.Min + Velocity * 1.5f);
        //ActorRenderData->PredictedBox += (ActorRenderData->BoundingBox.Max + Velocity * 1.5f);
        ActorRenderData->PredictedBox = ActorRenderData->PredictedBox.ExpandBy(PredictedBoxTweak);
#endif
	}

	Leaves.Empty(Leaves.Num());
	(TArray<INT>&)Leaves = XLevel->Model->BoxLeaves(ActorRenderData->PredictedBox);
#if !U2_RETAIL
	if(ForcedVisibilityZoneTag != NAME_None)
	{
		for(INT LeafIndex = 0;LeafIndex < Leaves.Num();LeafIndex++)
		{
			FLeaf&		Leaf = XLevel->Model->Leaves(Leaves(LeafIndex));
			AZoneInfo*	ZoneInfo = XLevel->GetZoneActor(Leaf.iZone);

			if(ZoneInfo->Tag != ForcedVisibilityZoneTag)
				Leaves.Remove(LeafIndex--);
		}
	}
#endif

	// Calculate the ambient lighting.
	FVector	AmbientVector(0,0,0);
	for(INT LeafIndex = 0;LeafIndex < Leaves.Num();LeafIndex++)
	{
		FLeaf&		Leaf = XLevel->Model->Leaves(Leaves(LeafIndex));
		AZoneInfo*	ZoneInfo = XLevel->GetZoneActor(Leaf.iZone);
		FVector&	ZoneAmbientVector = ZoneInfo->AmbientVector;

		AmbientVector.X = Max(AmbientVector.X,ZoneAmbientVector.X);
		AmbientVector.Y = Max(AmbientVector.Y,ZoneAmbientVector.Y);
		AmbientVector.Z = Max(AmbientVector.Z,ZoneAmbientVector.Z);
	}
	ActorRenderData->AmbientVector = AmbientVector;

#if U2_RETAIL
	FLOAT	Glow;
	if( AmbientGlow == 255 )
		Glow = 0.25f + 0.2f * appSin(4.0f * GetLevel()->GetLevelInfo()->TimeSeconds);
#else
	FLOAT	AmbientGlow;

	if(GetAmbientLightingActor()->AmbientGlow == 255)
		AmbientGlow = 0.25f + 0.2f * appSin(8.0f * Level->TimeSeconds);
#endif
	else
#if U2_RETAIL
		Glow = AmbientGlow / 255.f;
	ActorRenderData->AmbientColor = FColor(FPlane(
		AmbientColor.R / 255.f + AmbientVector.X + Glow,
		AmbientColor.G / 255.f + AmbientVector.Y + Glow,
		AmbientColor.B / 255.f + AmbientVector.Z + Glow,
		0.f));
#else
		AmbientGlow = GetAmbientLightingActor()->AmbientGlow / 255.0;

	ActorRenderData->AmbientColor = FColor(ActorRenderData->AmbientVector + FVector(AmbientGlow,AmbientGlow,AmbientGlow));
#endif

	// Add antiportals to the zones they touch.
	if( !GIsEditor && DrawType == DT_AntiPortal && AntiPortal )
	{
		for(INT LeafIndex = 0;LeafIndex < Leaves.Num();LeafIndex++)
		{
			FLeaf&	Leaf = XLevel->Model->Leaves(Leaves(LeafIndex));
			XLevel->ZoneRenderInfo(Leaf.iZone).AntiPortals.AddUniqueItem(this);
		}
	}

#if U2_RETAIL
	unclock(GRetailStats->Visibility_UpdateCycles);
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_UpdateRenderData));
#endif

	unguardf((TEXT("%s"),GetFullName()));
}

/*-----------------------------------------------------------------------------
	Relations.
-----------------------------------------------------------------------------*/

//
// Change the actor's owner.
//
void AActor::SetOwner( AActor *NewOwner )
{
	guard(AActor::SetOwner);

	// Sets this actor's parent to the specified actor.
	if( Owner != NULL )
		Owner->eventLostChild( this );

	Owner = NewOwner;

	if( Owner != NULL )
		Owner->eventGainedChild( this );
	bNetDirty = true;
	unguard;
}

//
// Change the actor's base.
//
// Stock 0x1036afa0.
void AActor::SetBase( AActor* NewBase, FVector NewFloor, int bNotifyActor )
{
	guard(AActor::SetBase);

	// Verify no recursion.
	for( AActor* Loop=NewBase; Loop!=NULL; Loop=Loop->Base )
		if ( Loop == this ) 
			return;

	if( NewBase != Base )
	{
		// Notify old base, unless it's the level or terrain (but not movers).
		if( Base && !Base->bWorldGeometry )
		{
			Base->Attached.RemoveItem(this);
			Base->eventDetach( this );
		}

		// Set base.
		Base = NewBase;
#if U2_RETAIL
		if ( Base && (AttachmentBone == NAME_None) ) 
#else
		if ( Base && !Base->bWorldGeometry && (AttachmentBone == NAME_None) && !bOnlyDrawIfAttached ) 
		{
			if ( !bHardAttach || (Role == ROLE_Authority) )
#endif
		{
			RelativeLocation = Location - Base->Location;
			UpdateRelativeRotation();
#if !U2_RETAIL
			}

			// Calculate the transform of this actor relative to its base.
			if(bHardAttach)
			{
				FMatrix BaseInvTM = FTranslationMatrix(-Base->Location) * FInverseRotationMatrix(Base->Rotation);
				FMatrix ChildTM = FRotationMatrix(Rotation) * FTranslationMatrix(Location);

				HardRelMatrix =  ChildTM * BaseInvTM;
			}
#endif
		}

		// Notify new base, unless it's the level.
		if( Base && !Base->bWorldGeometry )
		{
			Base->Attached.AddItem(this);
			Base->eventAttach( this );
		}

		// Notify this actor of his new floor.
		if ( bNotifyActor )
			eventBaseChange();
	}
#if U2_RETAIL
	if ( !Base || Base->bWorldGeometry )
#else
	if ( (!Base || Base->bWorldGeometry) && (Level->NetMode != NM_Client) )
#endif
		AttachmentBone = NAME_None;

	unguard;
}

//
//	Same as IsBasedOn - except that this function also returns True if Other is connected
//	to something that This is based on by a KConstraint.
//
// (Not in the stock Engine.dll: the retail actor has no JoinedTag, so this is IsBasedOn; UnActCol.cpp and
// UnOctree.cpp ask it.)
UBOOL AActor::IsJoinedTo( const AActor* Other) const
{
	guard(AActor::IsJoinedTo);
	for( const AActor* Test=this; Test!=NULL; Test=Test->Base )
#if U2_RETAIL
		if( Test == Other )
#else
		if( Test == Other || (Test && Other && Test->JoinedTag == Other->JoinedTag && Test->JoinedTag != 0) )
#endif
			return 1;
	return 0;
	unguard;
}

//
// Determine if BlockingActor should block actors of the given class.
// This routine needs to be reflexive or else it will create funky
// results, i.e. A->IsBlockedBy(B) <-> B->IsBlockedBy(A).
//
#if U2_RETAIL
inline // Stock 0x1031a110: a pawn that can encroach on players passes through the player and its friends; the
// actors on the CanEncroachList are not blocking.
UBOOL AActor::IsBlockedBy( const AActor* Other ) const
#else
// (CE Engine.dll 0x103e8530) The parts of one conglomerate, and a projectile and what its instigator rides, do not
// block each other.
inline UBOOL AActor::IsBlockedBy( const AActor* Other ) const
#endif
{
	guardSlow(AActor::IsBlockedBy);
	checkSlow(this!=NULL);
	checkSlow(Other!=NULL);

	if( Other->bWorldGeometry )
#if !U2_RETAIL
		return bCollideWorld;
	else if(IsEncroacher() && Other->bIgnoreEncroachers)
		return false;
	else if(Other->IsEncroacher() && bIgnoreEncroachers)
		return false;
	else if( ((AActor*)this)->IsAProjectile() && Instigator && Instigator->ConglomerateID && Other->ConglomerateID
		&& (Instigator->ConglomerateID == Other->ConglomerateID) )
		return false;
	else if( ConglomerateID && (Other->ConglomerateID == ConglomerateID) )
		return false;
	else if( Other->IsBrush() || Other->IsEncroacher() )
#endif
	{
#if U2_RETAIL
		if( !bCollideWorld )
			return 0;
		if( !(Other->Brush && Other->IsA(AVolume::StaticClass())) )
#else
		if ( Other->IsMovingBrush() && ((AActor*)this)->IsAPlayerController() )
			return false;
		return bCollideWorld && (GetPlayerPawn() ? Other->bBlockPlayers : Other->bBlockActors);
	}
	else if ( IsBrush() || IsEncroacher() ) 
	{
		if ( IsMovingBrush() && ((AActor*)Other)->IsAPlayerController() )
			return false;
		return Other->bCollideWorld && (Other->GetPlayerPawn() ? bBlockPlayers : bBlockActors);
	}
	else
		return ( (GetPlayerPawn() || ((AActor*)this)->IsAProjectile()) ? Other->bBlockPlayers : Other->bBlockActors)
		&&	   ( (Other->GetPlayerPawn() || ((AActor*)Other)->IsAProjectile()) ? bBlockPlayers : bBlockActors);

	unguardSlow;
}

UBOOL AActor::AttachToBone( AActor* Attachment, FName BoneName )
{
	guardSlow(AActor::AttachToBone);
	if( Mesh && Mesh->IsA(USkeletalMesh::StaticClass()) )
	{				
		INT BoneIndex = -1;

		// Verify that the bone exists in the aliases or bones list.
		BoneIndex = ((USkeletalMeshInstance*) Mesh->MeshGetInstance(this))->MatchRefBone( BoneName );

		if( BoneIndex > -1 && Attachment && Attachment->IsValid() )
		{
			// No checks for previous..
			Attachment->AttachmentBone = BoneName;
			// Attach to base
			Attachment->SetBase( this, FVector(0,0,1) );			
#endif
			return 1;
#if U2_RETAIL
		return GetPlayerPawn() ? Other->bBlockPlayers : Other->bBlockActors;
	}
	if( bCanEncroachPlayer && ((AActor*)Other)->IsPlayer() )
	{
		if( ((APawn*)this)->bFriendlyToPlayerTeam )
			return 0;
		if( ((APawn*)this)->CompareTeams( (APawn*)Other, -1, 0 ) )
			return 0;
	}
	if( CanEncroachList.Num() > 0 && CanEncroach( Other ) )
		return 0;
	if( (Other->Brush && Other->IsA(ABrush::StaticClass())) || Other->IsEncroacher() )
	{
		if( !bCollideWorld )
			return 0;
		return GetPlayerPawn() ? Other->bBlockPlayers : Other->bBlockActors;
	}
	else if( IsBrush() || Other->IsEncroacher() )	// (sic: the stock code tests the other actor again)
	{
		if( !Other->bCollideWorld )
			return 0;
		return Other->GetPlayerPawn() ? bBlockPlayers : bBlockActors;
#endif
	}
	else
	{
#if U2_RETAIL
		if( !((GetPlayerPawn() || IsA(AProjectile::StaticClass())) ? Other->bBlockPlayers : Other->bBlockActors) )
#else
			if( Attachment && Attachment->IsValid() )
				debugf( NAME_Warning, TEXT("AttachToBone: no bone or socket named [%s] found in actor [%s]'s skeleton."), *BoneName, GetName());
			else
				debugf( NAME_Warning, TEXT("AttachToBone: Invalid attachment for bone [%s] in actor [%s]'s skeleton."), *BoneName, GetName());
		}
	}
#endif
			return 0;
#if U2_RETAIL
		return (Other->GetPlayerPawn() || Other->IsA(AProjectile::StaticClass())) ? bBlockPlayers : bBlockActors;
#else
	unguardSlow;
#endif
	}
#if !U2_RETAIL
UBOOL AActor::DetachFromBone( AActor* Attachment )
{
	guardSlow(AActor::DetachFromBone);
	if( Mesh && Mesh->IsA(USkeletalMesh::StaticClass()) )
	{				
		// Remove it..
		Attachment->SetBase( NULL, FVector(0,0,1) );
		Attachment->AttachmentBone = NAME_None;
		return 1; // Add more useful success/fail reporting ?
	}
	return 0;
#endif
	unguardSlow;
}



// Stock 0x1036b160.
void APawn::SetBase( AActor* NewBase, FVector NewFloor, int bNotifyActor )
{
	guard(APawn::SetBase);

	Floor = NewFloor;
	Super::SetBase(NewBase,NewFloor,bNotifyActor);
	unguard;
}

/*-----------------------------------------------------------------------------
	Special editor support.
-----------------------------------------------------------------------------*/
AActor* AActor::GetHitActor()
{
	return this;
}

/*---------------------------------------------------------------------------------------
	Brush class implementation.
---------------------------------------------------------------------------------------*/

void ABrush::InitPosRotScale()
{
	guard(ABrush::InitPosRotScale);
	check(Brush);
	
	MainScale = GMath.UnitScale;
	PostScale = GMath.UnitScale;
	Location  = FVector(0,0,0);
	Rotation  = FRotator(0,0,0);
	PrePivot  = FVector(0,0,0);

	unguard;
}
void ABrush::PostLoad()
{
	guard(ABrush::PostLoad);
	Super::PostLoad();
	unguard;
}

/*---------------------------------------------------------------------------------------
	Tracing check implementation.
	ShouldTrace() returns true if actor should be checked for collision under the conditions 
	specified by traceflags
---------------------------------------------------------------------------------------*/

// Stock 0x10369d40.
UBOOL AActor::ShouldTrace(AActor *SourceActor, DWORD TraceFlags)
{
#if U2_RETAIL
	guardSlow(AActor::ShouldTrace);
	if( bHidden && (TraceFlags & TRACE_Usable) )
		return bHiddenUsable;
#else
	guard(AActor::ShouldTrace);

	// Skip actors without bShadowCast when raytracing for shadows.
	if( Level && this!=Level && (!this->bShadowCast) && (TraceFlags & TRACE_ShadowCast) )
		return false;

	// Check bOnlyAffectPawns flag. APawn has its own ShouldTrace, so this actor can't be one.
	if( SourceActor && SourceActor->bOnlyAffectPawns )
		return false;

	if( this->bOnlyAffectPawns && SourceActor && !SourceActor->IsAPawn() )
		return false;

	if(TraceFlags & TRACE_AcceptProjectors)
		return bAcceptsProjectors;

	if((TraceFlags & TRACE_Corona) && 
		((StaticMesh && DrawType == DT_StaticMesh) || (Mesh && DrawType == DT_Mesh)) )
		return true;
#endif
	if( TraceFlags & TRACE_ShadowCast )
		return bShadowCast;
#if U2_RETAIL
	if( bWorldGeometry )
#else
	else if ( bWorldGeometry )
#endif
		return (TraceFlags & TRACE_LevelGeometry);
#if U2_RETAIL
	if( !(TraceFlags & TRACE_Others) )
		return false;
#else
	else if( TraceFlags & TRACE_Others )
	{
#endif
	if( TraceFlags & TRACE_OnlyProjActor )
	{
#if U2_RETAIL
		if( !bProjTarget && !(bBlockActors && bBlockPlayers) )
			return false;
#else
			if(bProjTarget || (bBlockActors && bBlockPlayers) )
				return true;
#endif
	}
	else if( TraceFlags & TRACE_Blocking )
#if U2_RETAIL
		return SourceActor && SourceActor->IsBlockedBy(this);
#else
		{
			if ( SourceActor && SourceActor->IsBlockedBy(this) )
#endif
	return true;
#if U2_RETAIL
	unguardSlow;
#else
		}
		else
			return true;
	}
		
	return false;
	unguard;
#endif
}

// Stock 0x10369e90.
UBOOL AVolume::ShouldTrace(AActor *SourceActor, DWORD TraceFlags)
{
#if U2_RETAIL
	guardSlow(AVolume::ShouldTrace);
	if( bHidden && (TraceFlags & TRACE_Usable) )
		return bHiddenUsable;
#else
	guard(AVolume::ShouldTrace);

	// Skip actors without bShadowCast when raytracing for shadows.
	if( !this->bShadowCast && (TraceFlags & TRACE_ShadowCast) )
		return false;

	if( SourceActor && SourceActor->bOnlyAffectPawns )
		return false;

	if( this->bOnlyAffectPawns && SourceActor && !SourceActor->IsAPawn() )
		return false;
#endif
	if( bWorldGeometry && (TraceFlags & TRACE_LevelGeometry) )
		return true;
#if U2_RETAIL
	if( !(TraceFlags & TRACE_Volumes) )
		return false;
#else
	if ( TraceFlags & TRACE_Volumes )
	{
#endif
	if( TraceFlags & TRACE_OnlyProjActor )
	{
#if U2_RETAIL
		if( !bProjTarget && !(bBlockActors && bBlockPlayers) )
			return false;
#else
			if( bProjTarget || (bBlockActors && bBlockPlayers) )
				return true;
#endif
	}
	else if( TraceFlags & TRACE_Blocking )
#if U2_RETAIL
		return SourceActor && SourceActor->IsBlockedBy(this);
#else
		{
			if ( SourceActor && SourceActor->IsBlockedBy(this) )
#endif
	return true;
#if U2_RETAIL
	unguardSlow;
}


/*-----------------------------------------------------------------------------
	The end.
-----------------------------------------------------------------------------*/


/*-----------------------------------------------------------------------------
	Retail functions of the stock UnActor.cpp.
-----------------------------------------------------------------------------*/

// Stock 0x10369250: 1 when the actor draws translucent materials (it is sorted), -1 for one that draws later on
// its own, else its Style's (anything but STY_Normal sorts).
UBOOL AActor::RequiresSorting()
{
	guard(AActor::RequiresSorting);
	UBOOL bStyleSorts = (Style != STY_Normal);
	if( DrawType == DT_StaticMesh && StaticMesh )
	{
		if( bRenderLater )
			return -1;
		for( INT i=0; i<StaticMesh->Materials.Num(); i++ )
		{
			UMaterial* Material = GetSkin(i);
			if( !Material )
				Material = StaticMesh->Materials(i).Material;
			if( !Material )
				Material = GetDefault<UMaterial>()->DefaultMaterial;
			if( Material && Material->RequiresSorting() )
				return 1;
		}
	}
	else if( DrawType == DT_Mesh && Mesh && Mesh->IsA(ULodMesh::StaticClass()) )
	{
		ULodMesh* LodMesh = (ULodMesh*)Mesh;
		for( INT i=0; i<LodMesh->Materials.Num(); i++ )
			if( LodMesh->Materials(i) && LodMesh->Materials(i)->RequiresSorting() )
				return 1;
	}
	else if( DrawType == DT_Mesh && Mesh && Mesh->IsA(ULegendMesh::StaticClass()) )
	{
		ULegendMesh* LegendMesh = (ULegendMesh*)Mesh;
		if( LegendMesh->ParticleAttachments.Num() )
			return 1;
		if( bStyleSorts )
			return bStyleSorts;
		for( INT i=0; i<Skins.Num(); i++ )
			if( Skins(i) && Skins(i)->RequiresSorting() )
				return 1;
		ULegendMeshInstance* Instance = CastChecked<ULegendMeshInstance>( Mesh->MeshGetInstance(this) );
		GLM::REntEntity* Entity = Instance->GetEntity(0);
		DWORD Count = Entity->EntityGetMaterialCount();
		for( DWORD i=0; i<Count; i++ )
		{
			GLM::REntMaterial* Material = Entity->EntityGetMaterial( i, 0 );
			if( Material && Material->MaterialGetBlendMode() == 4 )
				return 1;
		}
		goto CheckSkins;
#endif
	}
	else
#if U2_RETAIL
	{
		if( DrawType == DT_Custom )
		{
			// (Stock 0x1036949c compares the style with 2, STY_Masked, not STY_Translucent: a translucent particle
			// system draws later on its own (-1). With STY_Translucent sorted with the translucent surfaces, TutB's
			// haze sprites round the lift's lamps were not seen.)
			if( Style == STY_Masked )
				return 1;
			if( Style != STY_Normal )
				return -1;
#else
			return true;
#endif
		}
#if U2_RETAIL
		if( DrawType == DT_Sprite && Texture && Texture->RequiresSorting() )
			return 1;
		if( DrawType == DT_Brush || DrawType == DT_AntiPortal )
			return 1;
	}
	if( bStyleSorts )
		return bStyleSorts;
CheckSkins:
	if( DrawType != DT_StaticMesh && DrawType != DT_Mesh && DrawType != DT_FluidSurface )
		return bStyleSorts;
	for( INT i=0; i<Skins.Num(); i++ )
		if( Skins(i) && Skins(i)->RequiresSorting() )
			return 1;
	return bStyleSorts;
#else
	return false;
#endif
	unguard;
}

// Stock 0x10368e90: the actor is sent again on every connection as if new.
#if U2_RETAIL
void AActor::RedoBNetInitial()
#else
void AStationaryWeapons::PostNetReceive()
#endif
{
#if U2_RETAIL
	guard(AActor::RedoBNetInitial);
	UNetDriver* NetDriver = GetLevel()->NetDriver;
	if( !NetDriver )
		return;
	for( INT i=0; i<NetDriver->ClientConnections.Num(); i++ )
#else
	guard(AStationaryWeapons::PostNetReceive);
	
	AActor::PostNetReceive();

	if (bActive!=bLastActive)
#endif
	{
#if U2_RETAIL
		UActorChannel* Channel = NetDriver->ClientConnections(i)->ActorChannels.FindRef(this);
		if( Channel )
			Channel->bActorStillInitial = 1;
#else
		if (bActive)
			eventActivated();
		else
			eventDeactivated();

		bLastActive = bActive;
#endif
	}
	unguard;
}

// Stock 0x10368f10.
#if U2_RETAIL
void AActor::execRedoBNetInitial( FFrame& Stack, RESULT_DECL )
#else
INT* AStationaryWeapons::GetOptimizedRepList( BYTE* Recent, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel )
#endif
{
#if U2_RETAIL
	guard(AActor::execRedoBNetInitial);
	P_FINISH;
	RedoBNetInitial();
	unguardexec;
#else
	guard(AStationaryWeapons::GetOptimizedRepList);

	Ptr = Super::GetOptimizedRepList(Recent,Retire,Ptr,Map,Channel);
	if( StaticClass()->ClassFlags & CLASS_NativeReplication )
	{
		if ( Role == ROLE_Authority) 
		{
			DOREP(StationaryWeapons,bActive);
			DOREP(StationaryWeapons,TeamIndex);  
#endif
}

// Stock 0x10313cf0: movers (unless they only crush or ignore), and Karma bodies but constraints.
#if U2_RETAIL
UBOOL AActor::IsEncroachingMover() const
{
	if( StaticMesh && IsA(AMover::StaticClass()) && ((AMover*)this)->MoverEncroachType != 3 && ((AMover*)this)->MoverEncroachType != 4 )
		return 1;
	if( Physics == PHYS_KarmaRagDoll )
		return 1;
	if( Physics == PHYS_Karma && !IsA(AKConstraint::StaticClass()) )
		return 1;
	return 0;
#endif
}

// Stock 0x1031a0b0: the other actor is of a class on the CanEncroachList.
#if U2_RETAIL
UBOOL AActor::CanEncroach( const AActor* Other ) const
{
	for( INT i=0; i<CanEncroachList.Num(); i++ )
		if( Other->IsA(CanEncroachList(i)) )
			return 1;
	return 0;
#else
	return Ptr;
	unguard;
#endif
}

// Stock 0x103604b0: the box of VisibilityRadius and VisibilityHeight (one unit more) around the actor.
#if U2_RETAIL
FBox AActor::GetVisibilityBox()
{
	FVector Extent( VisibilityRadius + 1.f, VisibilityRadius + 1.f, VisibilityHeight + 1.f );
	return FBox( Location - Extent, Location + Extent );
}

// Stock 0x1041b8d0.
INT AActor::GetAnimCount()
{
	if( !Mesh )
		return 0;
	return Mesh->MeshGetInstance(this)->GetAnimCount();
}
#endif
