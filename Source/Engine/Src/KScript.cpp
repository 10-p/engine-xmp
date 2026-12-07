/*============================================================================
	Karma Script Interface
    
    - Karma UnrealScript native functions
============================================================================*/

#include "EnginePrivate.h"

IMPLEMENT_CLASS(UKMeshProps);
#if !U2_RETAIL
IMPLEMENT_CLASS(UKarmaParamsCollision);
#endif
IMPLEMENT_CLASS(UKarmaParams);
IMPLEMENT_CLASS(UKarmaParamsRBFull);
IMPLEMENT_CLASS(UKarmaParamsSkel);
IMPLEMENT_CLASS(AKActor);
IMPLEMENT_CLASS(AKTire);
IMPLEMENT_CLASS(AKVehicle);
#if !U2_RETAIL
IMPLEMENT_CLASS(AKRepulsor);
#endif

#ifdef WITH_KARMA
#if !U2_RETAIL
void AActor::preContactUpdate()
{
	guard(AActor::preContactUpdate);

	// Repulsors dont work on ragdolls - only actors using 1-body karma
	if(Physics != PHYS_Karma)
		return;

	if(!KParams)
	{
		debugf(TEXT("preContactUpdate on Actor with no KParams"));
		return;
	}

	UKarmaParams* kparams = Cast<UKarmaParams>(KParams);
	if(!kparams)
		return;

	McdModelID model = getKModel();
	check(model);

	MdtBodyID body = McdModelGetBody(model);
	if(!body)
		return; // If there is no body - we can't 'repulse' it!

	for(INT i=0; i<kparams->Repulsors.Num(); i++)
	{
		AKRepulsor* rep = kparams->Repulsors(i);
		if(rep)
		{
			// Do a line check and possibly create a contact with this actor.
			FVector start, end;
			start = rep->Location;
			end = start + (rep->CheckDist * rep->CheckDir);

			// Do a zero-extent trace
			FCheckResult Hit(1.f);
			GetLevel()->SingleLineCheck( Hit, this, end, start, TRACE_World );

			if(KGData->DebugDrawOpt & KDRAW_Repulsors)
			{
				// DEBUG DRAWING
				FVector mid;
				mid = start + ( Hit.Time * rep->CheckDir * rep->CheckDist );

				GTempLineBatcher->AddLine(start, mid, FColor(0, 0, 255));
				GTempLineBatcher->AddLine(mid, end, FColor(255, 0, 0));
			}

			MdtContactGroupID cg = (MdtContactGroupID)rep->KContact;

			// Hit something that is flat enough to be considered 'ground' 
			if( Hit.Time < 1.f && Hit.Normal.Z > UCONST_MINFLOORZ )
			{
				// Create a contact group and configure first (if necessary)
				if(!cg)
				{
					cg = MdtContactGroupCreate( GetLevel()->KWorld );
					MdtContactGroupSetBodies(cg, body, 0);
					MdtContactGroupEnable(cg);

					rep->KContact = (PTRINT)cg;
				}

				check(cg); // Should always have a contact group by this point

				if(MdtContactGroupGetCount(cg) == 0)
					MdtContactGroupCreateContact(cg);

				check(MdtContactGroupGetCount(cg) == 1);

				MdtContactID contact = MdtContactGroupGetFirstContact(cg);

				// Configure contact
				MeVector3 pos;
				MdtContactParamsID params = MdtContactGetParams(contact);

				// Put contact at end of line.
				KU2MEPosition(pos, end); 
				MdtContactSetPosition(contact, pos[0], pos[1], pos[2]);

				// Normal points back along line.
				MdtContactSetNormal(contact, -1.f * rep->CheckDir.X, -1.f * rep->CheckDir.Y, -1.f * rep->CheckDir.Z);

				// Penetration is distance from hit point to end of line
				MdtContactSetPenetration(contact, (1.f - Hit.Time) * K_U2MEScale * rep->CheckDist * rep->PenScale);

				// PARAMS
				MdtContactParamsSetSoftness( params, MeFabs(rep->Softness) );
				MdtContactParamsSetType( params, MdtContactTypeFrictionZero ); 

				// Contact group should be enabled
				if(!MdtContactGroupIsEnabled(cg))
					MdtContactGroupEnable(cg);
			}
			else
			{
				// Didn't hit anything - empty the contact group. Should only ever have at most one contact in!
				if(cg)
				{
					check(MdtContactGroupGetCount(cg) < 2);

					MdtContactID dynC = MdtContactGroupGetFirstContact(cg);
					if(dynC != MdtContactInvalidID)
					{
						MdtContactGroupDestroyContact(cg, dynC);
					}

					// Contact group should be disabled
					if(MdtContactGroupIsEnabled(cg))
						MdtContactGroupDisable(cg);
				}
			}
		}
	}

	unguard;
}

// // //
void AKTire::preContactUpdate()
{
	guard(AKTire::preContactUpdate);

	Super::preContactUpdate();

	GroundSlipVec = FVector(0, 0, 0);
	GroundSlipVel = 0.f;
	GroundMaterial = NULL;
	bTireOnGround = 0;

	unguard;
}
#endif

// // //

// // //

#endif
#if !U2_RETAIL
void AActor::execKGetRBQuaternion( FFrame& Stack, RESULT_DECL )
{
	guardSlow(AActor::execKGetRBQuaternion);
	P_FINISH;

	FQuat Res(0, 0, 0, 1);

#ifdef WITH_KARMA
	McdModelID model = this->getKModel();
	if(!model)
	{
		*(FQuat*)Result = Res;
		return;
	}

	MdtBodyID body = McdModelGetBody(model);
	if(!body)
	{
		*(FQuat*)Result = Res;
		return;
	}

	MeVector4 q;
	MdtBodyGetQuaternion(body, q);
	Res.W = q[0];
	Res.X = q[1];
	Res.Y = q[2];
	Res.Z = q[3];
#endif

	*(FQuat*)Result = Res; 

	unguardexecSlow;
}

void AActor::execKGetRigidBodyState( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetRigidBodyState);

	P_GET_STRUCT_REF(FKRigidBodyState, RBstate);
	P_FINISH;

#ifdef WITH_KARMA
	KGetRigidBodyState(RBstate);
#else
	appMemset( RBstate, 0, sizeof(FKRigidBodyState) );
	RBstate->Quaternion.W = 1.0f;
#endif

	unguard;
}

void AActor::execKDrawRigidBodyState( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKDrawRigidBodyState);

	P_GET_STRUCT(FKRigidBodyState, RBstate);
	P_GET_UBOOL(AltColour);
	P_FINISH;

#ifdef WITH_KARMA
	KDrawRigidBodyState(&RBstate, AltColour);
#endif

	unguard;
}

void AActor::execKRBVecToVector( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKRBVecToVector);

	P_GET_STRUCT(FKRBVec, RBvec);
	P_FINISH;

	FVector vec(RBvec.X, RBvec.Y, RBvec.Z);
	*(FVector*)Result = vec;

	unguard;
}

void AActor::execKRBVecFromVector( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKRBVecFromVector);

	P_GET_VECTOR(v);
	P_FINISH;

	FKRBVec RBvec;
	RBvec.X = v.X;
	RBvec.Y = v.Y;
	RBvec.Z = v.Z;
	*(FKRBVec*)Result = RBvec;

	unguard;
}
#endif

// // //





/*** MASS ***/

void AActor::execKSetMass( FFrame& Stack, RESULT_DECL )
{
    guard(AActor::execKSetMass);

    P_GET_FLOAT(mass);
    P_FINISH;
    
    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    kparams->KMass = mass;

#ifdef WITH_KARMA
    kparams->PostEditChange(); // sync with Karma
#endif

    unguard;
}

void AActor::execKGetMass( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetMass);

	P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    *(FLOAT*)Result = kparams->KMass;

    unguard;
}

/*** (Normalized) INERTIA TENSOR ***/

void AActor::execKGetInertiaTensor( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetInertiaTensor);

    P_GET_VECTOR_REF(it2);
    P_GET_VECTOR_REF(it1);
    P_FINISH;
    
    if(!this->KParams)
        return;


	// If this actor has the full (inertia/com-pos override) KParams, return that.
	UKarmaParamsRBFull* fullParams = Cast<UKarmaParamsRBFull>(this->KParams);
	if(fullParams)
	{
		it1->X = fullParams->KInertiaTensor[0];
		it1->Y = fullParams->KInertiaTensor[1];
		it1->Z = fullParams->KInertiaTensor[2];
		
		it2->X = fullParams->KInertiaTensor[3];
		it2->Y = fullParams->KInertiaTensor[4];
		it2->Z = fullParams->KInertiaTensor[5];
	}
	else // otherwise get inertia tensor params from static mesh
	{
		UStaticMesh* smesh = this->StaticMesh;
		if(smesh && smesh->KPhysicsProps)
		{
			it1->X = smesh->KPhysicsProps->InertiaTensor[0];
			it1->Y = smesh->KPhysicsProps->InertiaTensor[1];
			it1->Z = smesh->KPhysicsProps->InertiaTensor[2];
			
			it2->X = smesh->KPhysicsProps->InertiaTensor[3];
			it2->Y = smesh->KPhysicsProps->InertiaTensor[4];
			it2->Z = smesh->KPhysicsProps->InertiaTensor[5];
		}
	}

    unguard;
}

// Inertia tensor of object, if it had a mass of 1:
// (0 1 2)
// (1 3 4)
// (2 4 5)
void AActor::execKSetInertiaTensor( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetInertiaTensor);

	P_GET_VECTOR(it1);
    P_GET_VECTOR(it2);
	P_FINISH;

    if(!this->KParams)
        return;

	// we can only do this on the fly if this actor uses a UKarmaParamsRBFull for its KParams.
	// KTODO: We could just spawn one here if its not?
	UKarmaParamsRBFull* fullParams = Cast<UKarmaParamsRBFull>(this->KParams);
	if(fullParams)
	{
		fullParams->KInertiaTensor[0] = it1.X;
		fullParams->KInertiaTensor[1] = it1.Y;
		fullParams->KInertiaTensor[2] = it1.Z;
		
		fullParams->KInertiaTensor[3] = it2.X;
		fullParams->KInertiaTensor[4] = it2.Y;
		fullParams->KInertiaTensor[5] = it2.Z;
		
#ifdef WITH_KARMA
		this->KParams->PostEditChange(); // sync with Karma
#endif
	}

    unguard;
}

/*** CENTRE OF MASS OFFSET ***/

void AActor::execKSetCOMOffset( FFrame& Stack, RESULT_DECL )
{
    guard(AActor::execKSetCOMOffset);
    
    P_GET_VECTOR(offset);
    P_FINISH;

    if(!this->KParams)
        return;

	// we can only do this on the fly if this actor uses a UKarmaParamsRBFull for its KParams.
	// KTODO: We could just spawn one here if its not?
	UKarmaParamsRBFull* fullParams = Cast<UKarmaParamsRBFull>(this->KParams);
	if(fullParams)
	{
		fullParams->KCOMOffset = offset;

#ifdef WITH_KARMA
		this->KParams->PostEditChange(); // sync with Karma
#endif
	}

    unguard;
}

void AActor::execKGetCOMOffset( FFrame& Stack, RESULT_DECL )
{
    guard(AActor::execKGetCOMOffset);
    
    P_GET_VECTOR_REF(offset);
    P_FINISH;
    
    if(!this->KParams)
        return;

	// If this actor has the full (inertia/com-pos override) KParams, return that.
	UKarmaParamsRBFull* fullParams = Cast<UKarmaParamsRBFull>(this->KParams);
	if(fullParams)
	{
		*offset = fullParams->KCOMOffset;
	}
	else // otherwise get inertia tensor params from static mesh
	{
		UStaticMesh* smesh = this->StaticMesh;
		if(smesh && smesh->KPhysicsProps)
			*offset = smesh->KPhysicsProps->COMOffset;
	}
    
    unguard;
}

void AActor::execKGetCOMPosition( FFrame& Stack, RESULT_DECL )
{
    guard(AActor::execKGetCOMPosition);
    
    P_GET_VECTOR_REF(pos);
    P_FINISH;

#ifdef WITH_KARMA
	McdModelID model = this->getKModel();
    if(!model)
        return;

	MdtBodyID body = McdModelGetBody(model);
	if(!body)
		return;

	MeVector3 mePos;
	MdtBodyGetCenterOfMassPosition(body, mePos);
	KME2UPosition(pos, mePos);
#else
	pos->X = pos->Y = pos->Z = 0;
#endif

    unguard;
}


/*** DAMPING ***/

void AActor::execKSetDampingProps( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetDampingProps);

    P_GET_FLOAT(lindamp);
    P_GET_FLOAT(angdamp);
	P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    kparams->KLinearDamping = lindamp;
    kparams->KAngularDamping = angdamp;

#ifdef WITH_KARMA
    kparams->PostEditChange(); // sync with Karma
#endif

    unguard;
}

void AActor::execKGetDampingProps( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetDampingProps);

	P_GET_FLOAT_REF(lindamp);
    P_GET_FLOAT_REF(angdamp);
	P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    *lindamp = kparams->KLinearDamping;
    *angdamp = kparams->KAngularDamping;

    unguard;
}

/*** RESTITUTION ***/

void AActor::execKSetRestitution( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetRestitution);

	P_GET_FLOAT(rest);
    P_FINISH;

    if(!this->KParams)
        return;

    this->KParams->KRestitution = rest;

    unguard;
}

void AActor::execKGetRestitution( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetRestitution);

	P_FINISH;

    if(!this->KParams)
        return;

    *(FLOAT*)Result = this->KParams->KRestitution;

    unguard;
}

/*** FRICTION ***/

void AActor::execKSetFriction( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetFriction);

	P_GET_FLOAT(friction);
    P_FINISH;

    if(!this->KParams)
        return;

    this->KParams->KFriction = friction;

    unguard;
}

void AActor::execKGetFriction( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetFriction);

	P_FINISH;

    if(!this->KParams)
        return;

    *(FLOAT*)Result = this->KParams->KFriction;

    unguard;
}

/*** IMPACT THRESHOLD ***/

void AActor::execKSetImpactThreshold( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetImpactThreshold);

	P_GET_FLOAT(thresh);
    P_FINISH;

    if(!this->KParams)
        return;

    this->KParams->KImpactThreshold = thresh;

    unguard;
}

void AActor::execKGetImpactThreshold( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetImpactThreshold);

	P_FINISH;

    if(!this->KParams)
        return;

    *(FLOAT*)Result = this->KParams->KImpactThreshold;

    unguard;
}
#if !U2_RETAIL
void AActor::execKSetActorGravScale( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetActorGravScale);

	P_GET_FLOAT(ActorGravScale);
    P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    kparams->KActorGravScale = ActorGravScale;

    unguard;
}

void AActor::execKGetActorGravScale( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetActorGravScale);

	P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    *(FLOAT*)Result = kparams->KActorGravScale;

    unguard;
}

/*********************************************/

// Change the state of bBlockKarma
void AActor::execKSetBlockKarma( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetBlockKarma);

	P_GET_UBOOL(newBlock);
	P_FINISH;

#ifdef WITH_KARMA
	// Do nothing if state is already right,or is a constraint.
	if(bBlockKarma == newBlock || this->IsA(AKConstraint::StaticClass()))
		return;

	// This will do the dirty work of changing the model geometry, 
	// or creating a new one if necessary.
	KSetActorCollision(this, newBlock);

	bBlockKarma = newBlock;
#endif
	
	unguard;
}
#endif

/*** ACTOR GRAV SCALE ***/


/*********************************************/

// Change the state of bBlockKarma

// When Actors come to rest, they are automatically removed from simulation.
// This function can be called to 'force' things back into simulation.
void AActor::execKWake( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKWake);

	P_FINISH;

	// (Stock 0x103521c0.)
#if U2_RETAIL
	McdModelID model = this->getKModel();
	if( model && McdModelGetBody(model) )
		MdtBodyEnable( McdModelGetBody(model) );
#else
#ifdef WITH_KARMA
	KWake();
#endif
#endif

    unguard;
}
#if !U2_RETAIL

// (CE Engine.dll 0x103c4c60)
void AActor::execKSleep( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSleep);
	P_FINISH;
#ifdef WITH_KARMA
	KSleep();
#endif
	unguard;
}
#endif

// Add a force to the centre of mass of this actor's body. (Retail only; stock 0x10351dd0.)
#if U2_RETAIL
void AActor::execKAddForce( FFrame& Stack, RESULT_DECL )
#else
void AActor::execKIsAwake( FFrame& Stack, RESULT_DECL )
#endif
{
#if U2_RETAIL
	guard(AActor::execKAddForce);

	P_GET_VECTOR(Force);
#else
	guard(AActor::execKIsAwake);
#endif
	P_FINISH;

#if U2_RETAIL
	McdModelID model = this->getKModel();
	if( model )
		MdtBodyAddForce( McdModelGetBody(model), Force.X, Force.Y, Force.Z );
#else
#ifdef WITH_KARMA
	if( KIsAwake() )
		*(UBOOL*)Result = 1;
	else
		*(UBOOL*)Result = 0;
#else
	*(UBOOL*)Result = 0;
#endif
#endif

	unguard;
}

// Add a torque to this actor's body. (Retail only; stock 0x10351ee0.)
#if U2_RETAIL
void AActor::execKAddTorque( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKAddTorque);

	P_GET_VECTOR(Torque);
	P_FINISH;

	McdModelID model = this->getKModel();
	if( model )
		MdtBodyAddTorque( McdModelGetBody(model), Torque.X, Torque.Y, Torque.Z );

	unguard;
}

// Return if this actor's body is currently being simualted
// JTODO: Fix for ragdolls.

// GlmLib.dll's class of the "KarmaImpulse" property of an entity (the impulses a ragdoll is to get at its next
// step). Only its class object is needed here, by its exported name, and its list of impulses, as the stock code
// fills it: Retail/GlmLib.h does not declare the class.
// (Declared in Retail/GlmLib.h now; a dllimport with an asm label kept the \01 in the import name and did not link.)
static inline GLM::RClass* GlmKarmaImpulsePropStaticGetClass() { return GLM::RKarmaImpulseProp::StaticGetClass(); }
struct FGlmKarmaImpulse			// 0x14 bytes
{
	GLM::CGemRefString	Node;		// the name of the node (bone) that is hit
	FLOAT				X, Y, Z;	// the impulse, in the entity's frame
	BYTE				bSet;
};
struct FGlmKarmaImpulseArray	// (GlmLib's TDatArray, at 0x14 of the property object)
{
	FGlmKarmaImpulse*	Data;
	DWORD				Num, Max, ElementSize;

	// (Stock 0x10352910 with 0x10352540.)
	INT Add( INT Count )
	{
		INT Index = Num;
		Num += Count;
		if( Num > Max )
		{
			Max = Num + (Num>>2) + 32;
			ElementSize = sizeof(FGlmKarmaImpulse);
			if( !Data )
			{
				if( Max )
					Data = (FGlmKarmaImpulse*)GLM::MEM_GetAlloc()->MemAlloc( ElementSize * Max );
			}
			else if( Max )
				Data = (FGlmKarmaImpulse*)GLM::MEM_GetAlloc()->MemRealloc( Data, ElementSize * Max );
			else
			{
				GLM::MEM_GetAlloc()->MemFree( Data );
				Data = NULL;
			}
		}
		for( INT i=Index; i<Index+Count; i++ )
			*(DWORD*)&Data[i] = 0;		// (an empty CGemRefString)
		return Index;
	}
};
#endif

// Add an instantaneous impulse to the Karma physics off this Actor.
// This is useful for shooting stuff. (Stock 0x10353500.)
void AActor::execKAddImpulse( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKAddImpulse);

	P_GET_VECTOR(Impulse);
	P_GET_VECTOR(Position);
#if !U2_RETAIL
	P_GET_NAME_OPTX(BoneName, NAME_None);
#endif
	P_FINISH;

#if U2_RETAIL
	UMeshInstance* Inst = Mesh ? Mesh->MeshGetInstance(this) : NULL;
	if( !Inst || !Inst->IsA(ULegendMeshInstance::StaticClass()) )
	{
		// Not a Golem mesh: a Karma actor's body, or the bone of a skeletal ragdoll that was hit last.
		if( KGData->bAutoEvolve )
		{
			MdtBodyID body = NULL;
			UBOOL isRagdoll = 0;
			if( getKModel() && Physics == PHYS_Karma )
				body = McdModelGetBody( getKModel() );
			else
			{
				if( Physics != PHYS_KarmaRagDoll || !MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()) )
					return;
				USkeletalMeshInstance* SkelInst = (USkeletalMeshInstance*)MeshInstance;
				if( SkelInst->KLastTraceHit == -1 || SkelInst->KSkelModels.Num() < SkelInst->KLastTraceHit )
					return;
				McdModelID model = SkelInst->KSkelModels( SkelInst->KLastTraceHit );
				if( !model )
					return;
				body = McdModelGetBody( model );
				isRagdoll = 1;
			}
			if( body )
			{
				MeVector3 mePos, meImp;
				KU2MEPosition( mePos, Position );
				KU2MEPosition( meImp, Impulse );
				MeVector3Scale( meImp, K_U2MEMassScale * 2 );	// (stock: times 0.02)
				MdtBodyEnable( body );
				if( isRagdoll )
					MdtBodyAddImpulse( body, meImp[0], meImp[1], meImp[2] );
				else
					MdtBodyAddImpulseAtPosition( body, meImp[0], meImp[1], meImp[2], mePos[0], mePos[1], mePos[2] );
			}
		}
		return;
#else
#ifdef WITH_KARMA

    MdtBodyID body = 0;
	UBOOL isSkel = 0;
	
    if(KGData && !KGData->bAutoEvolve)
        return;

	USkeletalMeshInstance* inst = 0;
	if(this->MeshInstance)
		inst = Cast<USkeletalMeshInstance>(this->MeshInstance);

    // If this is a basic, one-body Actor
    if(this->getKModel() && this->Physics == PHYS_Karma)
    {
        body = McdModelGetBody(this->getKModel());
    }
    // If this is a rag-doll, find the right bone.
    else if(this->Physics == PHYS_KarmaRagDoll && inst)
    {
		// If we have a specific name for the bone we want to set the velocity of,
		// find that bone.
		if(BoneName != NAME_None)
		{
			INT boneIx = inst->MatchRefBone(BoneName);
			
			McdModelID model = inst->KSkelModels(boneIx);
			if(model)
				body = McdModelGetBody(model);
		}
		else if (inst->KLastTraceHit != -1)// Otherwise, use bone from last ray check.
		{
			// If the hack isn't valid for some reason... bail out
			if(inst->KLastTraceHit < inst->KSkelModels.Num() && inst->KLastTraceHit >= 0 &&
				inst->KSkelModels(inst->KLastTraceHit) != 0)
			{
				body = McdModelGetBody(inst->KSkelModels(inst->KLastTraceHit));
				//debugf(TEXT("Hit Bone: %s Impulse: <%f %f %f>"), 
				//	*((USkeletalMesh*)inst->GetMesh())->RefSkeleton(inst->KLastTraceHit).Name,
				//	Impulse[0], Impulse[1], Impulse[2]);
			}
		}

		inst->KLastTraceHit = -1;
		isSkel = 1;

		//debugf(TEXT("Impulse: %f %f %f"), Impulse.X, Impulse.Y, Impulse.Z);
    }
    
    // Scale both to ME sizes - for both mass AND velocity!
    MeVector3 kpos, kimpulse;
    KU2MEPosition(kpos, Position);
    KU2MEPosition(kimpulse, Impulse);
    MeVector3Scale(kimpulse, K_U2MEMassScale);
    

	// for skeleton shots - just apply impulse to centre-of-mass
	if(isSkel)
	{
		// If we hit an actual bone - apply full impulse to it.
		if(body)
		{
			MdtBodyAddImpulse(body, kimpulse[0], kimpulse[1], kimpulse[2]);
			MdtBodyEnable(body);
		}

	}
	else
	{
		if(body)
		{
		MdtBodyAddImpulseAtPosition(body, 
			kimpulse[0], kimpulse[1], kimpulse[2],
			kpos[0], kpos[1], kpos[2]);

			MdtBodyEnable(body);
		}
	}

#endif
    unguard;
#endif
	}

	// A Golem mesh: the impulse is left with the entity, for the node nearest to the line of the hit.
#if U2_RETAIL
	GLM::REntEntity* Entity = ((ULegendMeshInstance*)Inst)->GetEntity( 0 );
	if( !Entity || !Entity->EntityGetNodeCount() )
		return;
	GLM::IEntProperty* Prop = Entity->EntityGetProperty( "KarmaImpulse" );	// REntEntity +0x94
	if( !Prop )
		return;
	GLM::RObject* PropObject = Prop->PropertyGetObject();					// IEntProperty +0x08
	BYTE* ImpulseProp = PropObject ? (BYTE*)PropObject->Cast( GlmKarmaImpulsePropStaticGetClass() ) : NULL;
	if( !ImpulseProp )
		return;

	// The hit in the actor's own frame, then in Golem's axes (x, y, z of the engine are z, -x, y there).
	FCoords ToLocal = (GMath.UnitCoords * (Location + PrePivot) * Rotation * FScale(FVector(DrawScale,DrawScale,DrawScale),0.f,SHEER_None)).Inverse();
	FVector V = Impulse.TransformVectorBy( ToLocal );
	GLM::VVec3 Dir( -V.Y, V.Z, V.X );
	V = Position.TransformPointBy( ToLocal );
	GLM::VVec3 Pos( -V.Y, V.Z, V.X );

	GLM::REntNode* Nearest = NULL;
	FLOAT NearestDist = 3.4028235e+38f;
	for( DWORD i=0; i<Entity->EntityGetNodeCount(); i++ )
#else
void AActor::execKSetSkelVel( FFrame& Stack, RESULT_DECL )
#endif
	{
#if U2_RETAIL
		GLM::REntNode* Node = Entity->EntityGetNode( i, 0 );
		if( !Node )
			continue;

		FLOAT Scale = 1.f / appSqrt( Dir.x*Dir.x + Dir.y*Dir.y + Dir.z*Dir.z );
		GLM::VVec3 N( Dir.x*Scale, Dir.y*Scale, Dir.z*Scale );

		// Where the node is, in the entity's frame.
		GLM::VCoords3 Origin = Entity->EntityGetOriginCoords();
		GLM::VVec3 P = Node->NodeGetCoords(1).t << Origin;

		// The point of the hit's line nearest to it.
		FLOAT Len = 1.f / appSqrt( N.x*N.x + N.y*N.y + N.z*N.z );
		GLM::VVec3 U( N.x*Len, N.y*Len, N.z*Len );
		FLOAT Dot = U.x*N.x + U.y*N.y + U.z*N.z;
		FLOAT T = 3.4028235e+38f;
		if( Abs(Dot) >= 0.001f )
			T = -(( (U.x*Pos.x + U.y*Pos.y + U.z*Pos.z) - (U.x*P.x + U.y*P.y + U.z*P.z) ) / Dot);
		FLOAT DX = (N.x*T + Pos.x) - P.x, DY = (N.y*T + Pos.y) - P.y, DZ = (N.z*T + Pos.z) - P.z;
		FLOAT Dist = appSqrt( DX*DX + DY*DY + DZ*DZ );
		if( Dist < NearestDist )
#else
	guard(AActor::execKSetSkelVel);

	P_GET_VECTOR(Velocity);
	P_GET_VECTOR_OPTX(AngVelocity, FVector(0, 0, 0));
	P_GET_UBOOL_OPTX(AddToCurrent, 0);
	P_FINISH;

#ifdef WITH_KARMA
	RTN_WITH_ERR_IF(!MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()), 
		"(Karma:) execKSetSkelVel: No skeletal mesh.");

	USkeletalMeshInstance* inst = Cast<USkeletalMeshInstance>(MeshInstance);

	KSetSkelVel(inst, Velocity, AngVelocity);
	
#endif

	unguard;
}

// Apply a constant force to a particular bone, until turned off.
// RampTime indicates the time taken for force to reach full strength.
void AActor::execKAddBoneLifter( FFrame& Stack, RESULT_DECL )
#endif
		{
#if U2_RETAIL
			NearestDist = Dist;
			Nearest = Node;
		}
	}
	if( !Nearest )
		Nearest = Entity->EntityGetNode( 0, 0 );

	FGlmKarmaImpulseArray* Impulses = (FGlmKarmaImpulseArray*)&((GLM::RKarmaImpulseProp*)ImpulseProp)->mImpulses;
	INT ImpulseIndex = Impulses->Add(1);	// (before reading Data: Add may move it, and clang reads Data[] left to right)
	FGlmKarmaImpulse* Item = &Impulses->Data[ ImpulseIndex ];
	Item->Node = Nearest->NodeGetName();
	Item->X = Dir.x;
	Item->Y = Dir.y;
	Item->Z = Dir.z;
	Item->bSet = 1;
#else
	guard(AActor::execKAddBoneLifter);

	P_GET_NAME(BoneName);
	P_GET_STRUCT(FInterpCurve, LiftVel);
	P_GET_FLOAT(LateralFriction);
	P_GET_STRUCT(FInterpCurve, Softness);
	P_FINISH;

#ifdef WITH_KARMA
	RTN_WITH_ERR_IF(!MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()), 
		"(Karma:) execKAddBoneLifter: No skeletal mesh.");

	USkeletalMeshInstance* inst = Cast<USkeletalMeshInstance>(this->MeshInstance);
	RTN_WITH_ERR_IF(!inst->KSkelIsInitialised, "(Karma:) execKAddBoneLifter: Ragdoll not initialised.");

	INT boneIx = inst->MatchRefBone(BoneName);
	RTN_WITH_ERR_IF(boneIx == INDEX_NONE, "(Karma:) execKAddBoneLifter: Bone not found.");

	McdModelID model = inst->KSkelModels(boneIx);
	RTN_WITH_ERR_IF(!model, "(Karma:) execKAddBoneLifter: Bone has no Karma model.");

	MdtBodyID body = McdModelGetBody(model);
	RTN_WITH_ERR_IF(!body, "(Karma:) execKAddBoneLifter: Bone has no dynamics.");

	// Ok - so the bone is fine, add a new contact-powered bone lifter.
	FKBoneLifter* lifter = new(inst->KBoneLifters)FKBoneLifter(boneIx, &LiftVel, LateralFriction, &Softness);

	// Create contact group for lifting.
	ULevel* level = GetLevel();
	MdtContactGroupID cg = MdtContactGroupCreate(level->KWorld);
	MdtContactGroupSetBodies(cg, body, 0);
	MdtContactGroupEnable(cg);
	lifter->LiftContact = cg;
#endif

	unguard;
}

// Remove all constant forces from a particular bone.
void AActor::execKRemoveLifterFromBone( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKRemoveLifterFromBone);

	P_GET_NAME(BoneName);
	P_FINISH;

#ifdef WITH_KARMA
	RTN_WITH_ERR_IF(!MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()), 
		"(Karma:) execKRemoveLifterFromBone: No skeletal mesh.");

	USkeletalMeshInstance* inst = Cast<USkeletalMeshInstance>(this->MeshInstance);

	DWORD boneIx = inst->MatchRefBone(BoneName);
	RTN_WITH_ERR_IF(boneIx == INDEX_NONE, "(Karma:) execKRemoveLifterFromBone: Bone not found.");

	// Go through list, removing any forces that apply to this bone.
	INT i=0;
	while(i < inst->KBoneLifters.Num())
	{
		FKBoneLifter* f = &inst->KBoneLifters(i);
		if(f->BoneIndex == boneIx)
		{
			MdtContactGroupID cg = inst->KBoneLifters(i).LiftContact;
			check(cg);
			MdtContactGroupDisable(cg);
			MdtContactGroupDestroy(cg);

			inst->KBoneLifters.Remove(i);
		}
		else
			i++;
	}
#endif

	unguard;
}

// Remove all constant forces from all bones.
void AActor::execKRemoveAllBoneLifters( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKRemoveAllBoneLifters);

	P_FINISH;

#ifdef WITH_KARMA
	RTN_WITH_ERR_IF(!MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()), 
		"(Karma:) execKRemoveAllBoneLifters: No skeletal mesh.");

	USkeletalMeshInstance* inst = Cast<USkeletalMeshInstance>(this->MeshInstance);

	for(INT i=0; i<inst->KBoneLifters.Num(); i++)
	{
		MdtContactGroupID cg = inst->KBoneLifters(i).LiftContact;
		check(cg);
		MdtContactGroupDisable(cg);
		MdtContactGroupDestroy(cg);
	}
	inst->KBoneLifters.Empty(); // This calls MdtContactGroupDestroy from the destructor.
#endif

	unguard;
}

// Get entire mass of skeleton physics
void AActor::execKGetSkelMass( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKGetSkelMass);

	P_FINISH;

	*(FLOAT*)Result = 0.f;

#ifdef WITH_KARMA
	RTN_WITH_ERR_IF(!MeshInstance || !MeshInstance->IsA(USkeletalMeshInstance::StaticClass()), 
		"(Karma:) execKGetSkelMass: No skeletal mesh.");

	USkeletalMeshInstance* inst = Cast<USkeletalMeshInstance>(this->MeshInstance);
	RTN_WITH_ERR_IF(!inst->KSkelIsInitialised, 
		"(Karma:) execKGetSkelMass: Ragdoll not initialised.");

	FLOAT totalMass = 0.f;
	for(INT i=0; i<inst->KSkelModels.Num(); i++)
	{
		McdModelID model = inst->KSkelModels(i);
		if(model)
		{
			MdtBodyID body = McdModelGetBody(model);
			if(body)
			{
				totalMass += MdtBodyGetMass(body);
			}
		}
	}

	RTN_WITH_ERR_IF(totalMass == 0.f, 
		"(Karma:) execKGetSkelMass: Total mass of zero.");

	*(FLOAT*)Result = totalMass;
#endif

	unguard;
}

// Turn off physics for this ragdoll (doesn't change Physics from PHYS_KarmaRagdoll though), 
// but keep it in its current pose.
void AActor::execKFreezeRagdoll( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKFreezeRagdoll);

	P_FINISH;

#ifdef WITH_KARMA
	this->KFreezeRagdoll();
#endif

	unguard;
}

// Find if there is a free ragdoll
void AActor::execKIsRagdollAvailable( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKIsRagdollAvailable);

	P_FINISH;

#ifdef WITH_KARMA
	if(XLevel && Level && (XLevel->Ragdolls.Num() < Level->MaxRagdolls) )
		*(DWORD*)Result = 1;
	else
		*(DWORD*)Result = 0;
#else
	*(DWORD*)Result = 0;
#endif

	unguard;
}

// Try and free up a ragdoll.
// If there is not a ragdoll 'slot' available, it will take the oldest ragdoll and 
// freeze it, freeing up a slot. 
void AActor::execKMakeRagdollAvailable( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKMakeRagdollAvailable);

	P_FINISH;

#ifdef WITH_KARMA
	if(!Level || !XLevel)
		return;

	// We can never make a ragdoll available if the max is zero.
	if(Level->MaxRagdolls == 0)
		return;

	// If there is already one available, we don't need to do anything.
	if(XLevel->Ragdolls.Num() < Level->MaxRagdolls)
		return;

	check(XLevel->Ragdolls.Num() > 0);

	// Freeze the oldest, non-'important' ragdoll. Array is in age order (oldest first)
	UBOOL doneFrozen = 0;
	for(INT i=0; i<XLevel->Ragdolls.Num() && !doneFrozen; i++)
	{
		AActor* ragdoll = XLevel->Ragdolls(i);
		check(ragdoll->KParams);
		UKarmaParamsSkel* skelParams = Cast<UKarmaParamsSkel>(ragdoll->KParams);
		check(skelParams);
		if(!skelParams->bKImportantRagdoll)
		{
			ragdoll->KFreezeRagdoll();
			doneFrozen = 1;
		}
	}

	// If we still dont have a free ragdoll - warn
	if(XLevel->Ragdolls.Num() >= Level->MaxRagdolls)
		debugf(TEXT("execKMakeRagdollAvailable: No Ragdoll Available."));
#endif
#endif

	unguard;
}

// Set the velocity (in world ref frame) of all bones in the ragdoll to Velocity.
// AddToCurrent indicates whether to add the linear part to the current linear velocity of ragdoll.

// Apply a constant force to a particular bone, until turned off.
// RampTime indicates the time taken for force to reach full strength.

// Remove all constant forces from a particular bone.

// Remove all constant forces from all bones.

// Get entire mass of skeleton physics

// Turn off physics for this ragdoll (doesn't change Physics from PHYS_KarmaRagdoll though), 
// but keep it in its current pose.

// Find if there is a free ragdoll

// Try and free up a ragdoll.
// If there is not a ragdoll 'slot' available, it will take the oldest ragdoll and 
// freeze it, freeing up a slot. 

// Disable Karma contact generation between this actor, and another actor.
void AActor::execKDisableCollision( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKDisableCollision);	// (the stock guard name of both functions)

	P_GET_ACTOR(Other);
	P_FINISH;

	// (Stock: the pair is switched in the level's collision space, ULevel+0x11ac.)
#if U2_RETAIL
	if( Other && XLevel && XLevel->KSpace )
	{
		McdModelID m1 = this->getKModel();
		McdModelID m2 = Other->getKModel();
		if( m1 && m2 && m1 != m2 )
			McdSpaceDisablePair( m1, m2 );
	}
#else
	if(!Other)
		return;

#ifdef WITH_KARMA
	ULevel* level = this->GetLevel();

	if(!level)
		return;

	McdModelID m1 = this->getKModel();
	McdModelID m2 = Other->getKModel();

	if(m1 && m2 && m1 != m2)
		KDisablePairCollision(m1, m2, level);
#endif
#endif

	unguard;
}

// Enable Karma contact generation between this actor, and another actor.
// By default, collision detection is on between all Karma actors.
void AActor::execKEnableCollision( FFrame& Stack, RESULT_DECL )
{
#if U2_RETAIL
	guard(AActor::execKDisableCollision);	// (the stock guard name of both functions)
#else
	guard(AActor::execKEnableCollision);
#endif

	P_GET_ACTOR(Other);
	P_FINISH;

	// (Stock: the pair is switched in the level's collision space, ULevel+0x11ac.)
#if U2_RETAIL
	if( Other && XLevel && XLevel->KSpace )
	{
		McdModelID m1 = this->getKModel();
		McdModelID m2 = Other->getKModel();
		if( m1 && m2 && m1 != m2 )
			McdSpaceEnablePair( m1, m2 );
	}
#else
	if(!Other)
		return;

#ifdef WITH_KARMA
	ULevel* level = this->GetLevel();

	if(!level)
		return;

	McdModelID m1 = this->getKModel();
	McdModelID m2 = Other->getKModel();

	if(m1 && m2 && m1 != m2)
		KEnablePairCollision(m1, m2, level);
#endif
#endif

	unguard;
}

// 
void AActor::execKSetStayUpright( FFrame& Stack, RESULT_DECL )
{
#if U2_RETAIL
	guard(AActor::execKDisableCollision);	// (the stock function carries this guard name)
#else
	guard(AActor::execKSetStayUpright);
#endif

	P_GET_UBOOL(stayUpright);
	P_GET_UBOOL(allowRotate);
	P_FINISH;

	// (Stock 0x103522a0.)
#if U2_RETAIL
	if( KParams )
	{
		KParams->KStayUpright = stayUpright;
		KParams->KAllowRotate = allowRotate;
		KParams->PostEditChange(); // sync with Karma
	}
#else
    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

    kparams->bKStayUpright = stayUpright;
    kparams->bKAllowRotate = allowRotate;
	
#ifdef WITH_KARMA
    kparams->PostEditChange(); // sync with Karma
#endif
#endif

	unguard;
}
#if !U2_RETAIL
void AActor::execKSetStayUprightParams( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execKSetStayUprightParams);

	P_GET_FLOAT(stiffness);
	P_GET_FLOAT(damping);
	P_FINISH;

    if(!this->KParams)
        return;

	UKarmaParams* kparams = Cast<UKarmaParams>(this->KParams);
	if(!kparams)
		return;

	kparams->StayUprightStiffness = stiffness;
	kparams->StayUprightDamping = damping;

#ifdef WITH_KARMA
    kparams->PostEditChange(); // sync with Karma
#endif

	unguard;
}
#endif

//
