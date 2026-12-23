/*=============================================================================
	UnSkeletalMesh.cpp: the retail Unreal II's skeletal mesh (build 829's).

	Legacy in the retail game: it ships no skeletal meshes (its characters,
	creatures and weapons are Golem meshes, UnLegendMesh.cpp), so nothing of
	this file runs in it. The classes have the stock layout, table and exports,
	and every function is written from the stock code (each with its stock
	address): the animation channels, the bone controllers, the pose, the
	software skinning and the rendering of build 829 - older than UT2003's
	(Epic's source of that is the closest guide): linked animation objects
	with bone links of their own, notifies as script functions, no LOD models,
	no skin stream, no mesh-space blending, no animation that follows its owner's pose.
	XMP's implementation (Epic's later skeletal system) is not the retail one
	and is gone; it is in the repository's history.
=============================================================================*/

#include "EnginePrivate.h"

#if U2_RETAIL
IMPLEMENT_CLASS(USkeletalMesh);
IMPLEMENT_CLASS(USkeletalMeshInstance);

// Local functions of the stock code (not exported), written further down.
static void ComputeSkinVerts( FLevelSceneNode* SceneNode, USkeletalMesh* Mesh, USkeletalMeshInstance* MInst, void* Destination, INT Size, INT& LODRequest, DWORD TaskFlag );	// 0x104332c0
static void DrawStat( UCanvas* Canvas, FColor Color, INT X, const TCHAR* Format, ... );	// 0x1042d340
#else
#include "UnRender.h"
#include "UnRenderPrivate.h"

// Additional / special-case math code.

// Literally corner-cutting spherical interpolation. Does complete alignment and renormalization.
void FastSlerpNormQuat(const FQuat *quat1,const FQuat *quat2, float slerp, FQuat *result)
{	
	FLOAT Cosom,RawCosom,scale0,scale1;

	// Get cosine of angle between quats.
	Cosom = RawCosom = 
		quat1->X * quat2->X +
		quat1->Y * quat2->Y +
		quat1->Z * quat2->Z +
		quat1->W * quat2->W;

	// Unaligned quats - compensate, results in taking shorter route.
	if( RawCosom < 0.0f )  
	{
		Cosom = -RawCosom;
	}

	// Linearly interpolatable ?
	if( Cosom < 0.55f ) // Arbitrary cutoff for linear interpolation. // .55 seems useful.
	{	
		FLOAT omega = appAcos(Cosom);
		FLOAT sininv = 1.f/appSin(omega);
		scale0 = appSin( ( 1.f - slerp ) * omega ) * sininv;
		scale1 = appSin( slerp * omega ) * sininv;
	}
	else
	{
		// Use linear interpolation.
		scale0 = 1.0f - slerp;
		scale1 = slerp;	
	}

	// In keeping with our flipped Cosom:
	if( RawCosom < 0.0f)
	{		
		scale1= -scale1;
	}

	result->X = scale0 * quat1->X + scale1 * quat2->X;
	result->Y = scale0 * quat1->Y + scale1 * quat2->Y;
	result->Z = scale0 * quat1->Z + scale1 * quat2->Z;
	result->W = scale0 * quat1->W + scale1 * quat2->W;	
	
	// Normalize:
	FLOAT SquareSum = result->X*result->X + 
			          result->Y*result->Y + 
					  result->Z*result->Z + 
					  result->W*result->W; 

	if( SquareSum >= 0.00001f )
	{
		FLOAT Scale = 1.0f/(FLOAT)appSqrt(SquareSum);
		result->X *= Scale; 
		result->Y *= Scale; 
		result->Z *= Scale;
		result->W *= Scale;
	}	
	else  // Avoid divide by (nearly) zero.
	{	
		result->X = 0.0f;
		result->Y = 0.0f;
		result->Z = 0.0f;
		result->W = 1.0f;
	}	

	return;
}

// Fast float comparison for animation keys.
FORCEINLINE UBOOL SmallerEqPositiveFloat(FLOAT& F1,FLOAT& F2)
{
	return ( (*(DWORD*)&(F1)) <= (*(DWORD*)&(F2)));
}

FORCEINLINE UBOOL SmallerPositiveFloat(FLOAT& F1,FLOAT& F2)
{
	return ( (*(DWORD*)&(F1)) < (*(DWORD*)&(F2)));
}
#endif

/*-----------------------------------------------------------------------------
	UMeshAnimation object implementation (as in the stock DLL: Serialize
	0x10439610, PostLoad 0x1042ce00, MemFootprint 0x10319df0).
-----------------------------------------------------------------------------*/

INT MotionChunk::CalculateMemFootprint( UBOOL RenderDataOnly )
{
	guard(MotionChunk::CalculateMemFootprint);
	INT TotalMem = 0;

	for(INT j=0;j< AnimTracks.Num(); j++)
	{
		TotalMem += sizeof(DWORD); // Flags
		TotalMem += sizeof(FQuat)* AnimTracks(j).KeyQuat.Num();
		TotalMem += sizeof(FVector)* AnimTracks(j).KeyPos.Num();
		TotalMem += sizeof(FLOAT)* AnimTracks(j).KeyTime.Num();				
	}
	TotalMem += sizeof(FQuat)* RootTrack.KeyQuat.Num();
	TotalMem += sizeof(FVector)* RootTrack.KeyPos.Num();
	TotalMem += sizeof(FLOAT)* RootTrack.KeyTime.Num();

	TotalMem += sizeof(AnalogTrack)* AnimTracks.Num();

	return TotalMem;
	unguard;
}

UMeshAnimation::UMeshAnimation()
{
	guard(UMeshAnimation::UMeshAnimation);
	
	unguardobj;
}

void UMeshAnimation::PostLoad()
{
	guard(UMeshAnimation::PostLoad);
	Super::PostLoad();
#if !U2_RETAIL
	for( INT i=0;i<AnimSeqs.Num();i++ )
		AnimSeqs(i).UpdateOldNotifies(GetOuter());
#endif
	unguard;
}

// Memory footprint 
INT UMeshAnimation::MemFootprint()
{
	guard(UMeshAnimation::MemFootprint);

	INT TotalMem = 0;
	for(INT i=0;i<Moves.Num();i++)
	{
		TotalMem += Moves(i).CalculateMemFootprint();
	}
	return TotalMem;
#if !U2_RETAIL
	unguard;
}

// Footprint for one particular sequence (if it can be found)
INT UMeshAnimation::SequenceMemFootprint( FName SeqName)
{
	guard(UMeshAnimation::SequenceMemFootprint);

	INT TotalMem = 0;
	INT SeqIdx= -1;

	// Find sequence.
	for( INT i=0; i<AnimSeqs.Num(); i++ )
	{
		if( SeqName == AnimSeqs(i).Name )
		{
			SeqIdx = i;
		}
	}
	if( SeqIdx >= 0 )
	{
		TotalMem = Moves(SeqIdx).CalculateMemFootprint(0);
	}	
	return TotalMem;
	unguard;
}

// Modify the root orientation/translation for a certain sequence in this UMeshAnimation
UBOOL UMeshAnimation::AdjustMovement( FName SeqName, FCoords AdjustCoords )
{
	guard(UMeshAnimation::AdjustMovement);
	MotionChunk* MoveData = NULL;
	for( INT i=0; i<AnimSeqs.Num(); i++ )
	{
		if( SeqName == AnimSeqs(i).Name )
			MoveData = &( Moves(i) );
	}	
	if( MoveData )
	{
		// Apply the AdjustCoordsto all the root's keys.
		for( INT i=0; i< MoveData->AnimTracks(0).KeyTime.Num(); i++)
		{
			// Add the offset, if applicable.
			if( AdjustCoords.Origin != FVector(0,0,0) )
				MoveData->AnimTracks(0).KeyPos(i) += AdjustCoords.Origin;

			// Add the rotation to the quaternion by 'appending' the quaternion...?			
			FQuat& MoveQuat = MoveData->AnimTracks(0).KeyQuat(i);
			if( MoveQuat.W != 0.f )
			{			
				FCoords OrigRot = FQuaternionCoords( MoveQuat);
				OrigRot *= AdjustCoords;
				MoveQuat = FCoordsQuaternion(OrigRot);
			}
		}
		return true;
	}
	return false;
	unguard;
}

// Conforminging - detect bone matches, re-order bones accordingly, patch missing ones in from the reference skeleton if available.								
void UMeshAnimation::ConformBones( UMeshAnimation* DestAnimObject, USkeletalMesh* ReferenceMesh )
{
	guard(UMeshAnimation::ConformBones)
	UBOOL BonesChanged = false;

	if(!DestAnimObject)
		return;

	if( DestAnimObject->RefBones.Num() != RefBones.Num() )
		BonesChanged = true;

	INT OriginalBoneCount = RefBones.Num();

	TArray <INT> BoneRemap;
	BoneRemap.AddZeroed( DestAnimObject->RefBones.Num());

	INT LinkedBoneCount = 0;
	for( INT b=0; b<BoneRemap.Num(); b++)
	{
		BoneRemap(b) = -1;
		for( INT j=0; j< RefBones.Num(); j++)
		{
			if( DestAnimObject->RefBones(b).Name == RefBones(j).Name )
			{
				BoneRemap(b) = j;
				LinkedBoneCount++;
				if( b != j )
				{
					BonesChanged = true;
				}
			}
		}				
	}

	if( LinkedBoneCount != RefBones.Num() )
		BonesChanged = true;
		
	// Any difference in total bone numbers or non-perfect bonenames-match triggers animation reconstruction.
	if( !BonesChanged )
		return;

	// With newly mapped bones, recreate all animation tracks.
	TArray<MotionChunk> NewMoves;	

	// Remap Moves.Num() sequences.
	for( INT i=0; i< Moves.Num(); i++)
	{
		INT NewIdx = NewMoves.AddZeroed();
		MotionChunk* NewMove = &NewMoves(NewIdx);		

		NewMove->AnimTracks.AddZeroed( BoneRemap.Num() );

		NewMove->RootSpeed3D = Moves(i).RootSpeed3D;
		NewMove->StartBone = Moves(i).StartBone;
		NewMove->TrackTime = Moves(i).TrackTime;
		NewMove->Flags = Moves(i).Flags;
		
		// Fill all animtracks in new-bone order.
		for( INT b=0; b< NewMove->AnimTracks.Num(); b++)
		{
			INT SourceBoneIdx = BoneRemap(b);
			// Try get reference skeleton position/rotation if remapping was not possible.			
			if( SourceBoneIdx < 0 )
			{
				FQuat RefQuat = FQuat(0,0,0,0);
				FVector RefVector = FVector(0,0,0);
				// If the bone exists in our currently liked mesh, retrieve the angle/offset from it.
				if( ReferenceMesh )
				{
					INT RefBoneIdx = ((USkeletalMeshInstance*) ReferenceMesh->MeshGetInstance(NULL))->MatchRefBone( DestAnimObject->RefBones(b).Name );
					if( RefBoneIdx > 0 )
					{
						RefQuat = ReferenceMesh->RefSkeleton(RefBoneIdx).BonePos.Orientation;
						RefVector = ReferenceMesh->RefSkeleton(RefBoneIdx).BonePos.Position;
					}				
				}
				// Add first and only item - static track.
				NewMove->AnimTracks(b).KeyQuat.AddItem(RefQuat);
				NewMove->AnimTracks(b).KeyPos.AddItem(RefVector);
				NewMove->AnimTracks(b).KeyTime.AddItem( 0.0f );			
			}
			else
			{
				//Get the motion data for this track however many keys there are - from the source BoneRemap(b) bone.
				for( int m=0; m< Moves(i).AnimTracks( SourceBoneIdx ).KeyQuat.Num(); m++)
					NewMove->AnimTracks(b).KeyQuat.AddItem( Moves(i).AnimTracks( SourceBoneIdx ).KeyQuat(m) );				
				for( int m=0; m< Moves(i).AnimTracks( SourceBoneIdx ).KeyPos.Num(); m++)
					NewMove->AnimTracks(b).KeyPos.AddItem(  Moves(i).AnimTracks( SourceBoneIdx ).KeyPos(m) );				
				for( int m=0; m< Moves(i).AnimTracks( SourceBoneIdx ).KeyTime.Num(); m++)
					NewMove->AnimTracks(b).KeyTime.AddItem( Moves(i).AnimTracks( SourceBoneIdx ).KeyTime(m) );				
			}
		}
	}

	// Replace 'refbones'.
	RefBones.Empty();
	RefBones.Add( DestAnimObject->RefBones.Num());
	for( INT b=0; b< DestAnimObject->RefBones.Num(); b++)
	{
		RefBones(b)= DestAnimObject->RefBones(b);
	}

	// Replace moves with 'newmoves'.
	if( NewMoves.Num() > 0 )
	{
		for( INT m=0; m< Moves.Num(); m++)
			Moves(m).Erase();

		Moves.Empty();
		Moves.AddZeroed( NewMoves.Num() );

		for( INT i=0; i< NewMoves.Num(); i++)
		{			
			Moves(i) = NewMoves(i);
			NewMoves(i).Erase();
			
			// BoneIndices (never used..)
			Moves(i).BoneIndices.Empty();
			Moves(i).BoneIndices.Add(RefBones.Num());
			for(INT b=0; b< RefBones.Num(); b++)
			{
				Moves(i).BoneIndices(b) = b;
			}
		}
		debugf(TEXT("Conformed %i animation sequence(s). Original bone count: %i conformed to %i bones."), NewMoves.Num(), OriginalBoneCount, RefBones.Num() );
	}	
#endif
	unguard;
}

void UMeshAnimation::Serialize( FArchive& Ar )
{
	guard(UMeshAnimation::Serialize);
	Super::Serialize(Ar);
	Ar << InternalVersion;
	Ar << RefBones;	
	Ar << Moves;
	Ar << AnimSeqs;
	if( !Ar.IsPersistent())
	{
	}
	unguardobj;
}
IMPLEMENT_CLASS(UMeshAnimation);

// Stub legacy object
void UAnimation::Serialize( FArchive& Ar )
{
	guard(UAnimation::Serialize);
	//Super::Serialize(Ar);
	unguardobj;
}
IMPLEMENT_CLASS(UAnimation);
#if !U2_RETAIL
void FSkinVertexStream::GetStreamData(void* Dest)
{
	guard(FSkinVertexStream::GetStreamData);
	if( bStreamCallback && MeshInstance )
		((USkeletalMeshInstance*)MeshInstance)->MeshSkinVertsCallback( Dest );	
	else
		appMemcpy( Dest, &Vertices(0), Vertices.Num() * sizeof(FAnimMeshVertex) );		
	unguard;
}

void FSkinVertexStream::GetRawStreamData(void ** Dest, INT FirstVertex )
{
	if( bStreamCallback)
	{
		//debugf(TEXT("WARNING!!!! Getrawstreamdata called. "));
		*Dest = NULL;
	}
	else
		*Dest = &Vertices(FirstVertex);	
}

INT FSkinVertexStream::GetSize()
{	
	if( bStreamCallback )
	{
		INT CurrentVertexBufferSize = ((USkeletalMeshInstance*)MeshInstance)->ActiveVertStreamSize();
		//debugf(TEXT("Vertex size reporting - %i"),CurrentVertexBufferSize);
		return sizeof(FAnimMeshVertex) * CurrentVertexBufferSize;	
	}
	else
	{
		//debugf(TEXT("Vertex size reporting (regular stream) - %i"), Vertices.Num());
		return sizeof(FAnimMeshVertex) * Vertices.Num(); 
	}
}

INT FSkinVertexStream::GetStride()
{
	return sizeof(FAnimMeshVertex);	
}


/*-----------------------------------------------------------------------------
	USkeletalMesh /-Instance implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(USkeletalMesh);
IMPLEMENT_CLASS(USkeletalMeshInstance);



// Forward decl. for local functions.
void ComputeSkinVerts( USkeletalMesh* Mesh, USkeletalMeshInstance* MInst, void* Destination,INT Size, INT& LODRequest );
#endif

/*-----------------------------------------------------------------------------
	USkeletalMesh.
-----------------------------------------------------------------------------*/

// (Stock 0x104396e0.)
void USkeletalMesh::Serialize( FArchive& Ar )
{
	guard(USkeletalMesh::Serialize);
	Super::Serialize(Ar);

#if U2_RETAIL
	if( Ar.IsSaving() )
		InternalVersion = 1;
#endif

	Ar << Points;
	Ar << RefSkeleton;
	Ar << DefaultAnim;
	Ar << SkeletalDepth;
	Ar << MultiBlends;
	Ar << Weights;
	Ar << TagAliases;
	Ar << TagNames;
	Ar << TagCoords;
#if !U2_RETAIL
	if( InternalVersion < 2 ) 
	{
		// Dummy equivalents.
		TArray<FLODMeshSection> SmoothSections;
		TArray<FLODMeshSection> StaticSections;
#endif
	Ar << SmoothSections;
	Ar << StaticSections;
#if !U2_RETAIL
		TArray<_WORD> CollapseRemap;
#endif
	Ar << CollapseRemap;
#if !U2_RETAIL
	}
	
	if( InternalVersion >= 2 ) 
	{	
		// Explicitly enable Lazyloading for the raw data in LODModels and the Raw* arrays below.
		UBOOL SavedLazyLoad = GLazyLoad;
		GLazyLoad = 1;
		Ar << LODModels;
		Ar << DefaultRefMesh;	
		Ar << RawVerts;
		Ar << RawWedges;
		Ar << RawFaces;		
		Ar << RawInfluences;
		Ar << RawCollapseWedges;
		Ar << RawFaceLevel;
		GLazyLoad = SavedLazyLoad;
	}
#endif

	// Serialize - only for garbage collection.
	if( !Ar.IsPersistent() )
	{
		Ar << InfluenceIndex;
#if U2_RETAIL
		Ar << NormalPoints;
#endif
		Ar << LODChunks[0]; // FMeshLODChunk fixed-size array.
		Ar << LODChunks[1];
		Ar << LODChunks[2];
		Ar << LODChunks[3];
		Ar << RefBasesInverse;
#if U2_RETAIL
		Ar << InfluenceIndex;
#else
	}	

	// Content authentication.
	if( Ar.Ver() >= 120 )
	{
		Ar << AuthenticationKey;
	}

	// Collision
	if( Ar.Ver() >= 124 )
	{
		Ar << KPhysicsProps;
		Ar << BoneCollisionSpheres;
		Ar << BoneCollisionBoxes;
	}

	if( Ar.Ver() >= 125 )
	{
		Ar << BoneCollisionBoxModels;
#endif
	}
	unguardobj;
}

#if U2_RETAIL
UClass* USkeletalMesh::MeshGetInstanceClass()
#else
void USkeletalMesh::PostLoad()
#endif
{
#if U2_RETAIL
	return USkeletalMeshInstance::StaticClass();
#else
	guard(UStaticMesh::PostLoad);

	Super::PostLoad();

	// Only if it wasn't already present, reconstruct the raw mesh...
	if( this->InternalVersion < 2 )  // Version 2 starts using static LOD's and Raw-data lazyarrays.
	{		
		// debugf(TEXT("Converting from older mesh data for skeletal mesh [%s] internal version [%i]"),this->GetName(),this->InternalVersion); 
		ReconstructRawMesh();
#endif
}

/*-----------------------------------------------------------------------------
	USkeletalMeshInstance: the animation handle queries (a handle is a
	FMeshAnimSeq).
-----------------------------------------------------------------------------*/

// (Stock 0x1042cec0 on.)
#if U2_RETAIL
FName USkeletalMeshInstance::AnimGetName( HMeshAnim InAnim )
#else
	if( LODModels.Num() == 0)
#endif
{
#if U2_RETAIL
	return InAnim ? ((FMeshAnimSeq*)InAnim)->Name : FName(NAME_None);
#else
		debugf(TEXT("Postload-generating LOD models for mesh [%s]"),this->GetName()); 
		GenerateLodModel( 0, 1.00f, 1.00f, 4, false );  
		GenerateLodModel( 1, 0.70f, 0.50f, 1, false );
		GenerateLodModel( 2, 0.35f, 0.30f, 1, false );
		GenerateLodModel( 3, 0.10f, 0.17f, 1, false );		
#endif
}
#if U2_RETAIL
FLOAT USkeletalMeshInstance::AnimGetFrameCount( HMeshAnim InAnim )
#else
	unguard;
}

//
// Destroy.
//
void USkeletalMesh::Destroy()
#endif
{
#if U2_RETAIL
	return InAnim ? ((FMeshAnimSeq*)InAnim)->NumFrames : 0.f;
#else
	guard(UStaticMesh::Destroy);
	//
	//
	//

	// Destroy any inner's of this skeletal mesh. This should only happen in the editor i think.
	if(!PurgingGarbage())
	{
		if(BoneCollisionBoxModels.Num() > 0)
		{
			for(INT i=0; i<BoneCollisionBoxModels.Num(); i++)
				delete BoneCollisionBoxModels(i);

			BoneCollisionBoxModels.Empty();
#endif
}
#if U2_RETAIL
FLOAT USkeletalMeshInstance::AnimGetRate( HMeshAnim InAnim )
#else
		if(KPhysicsProps)
#endif
{
#if U2_RETAIL
	return InAnim ? ((FMeshAnimSeq*)InAnim)->Rate : 0.f;
#else
			delete KPhysicsProps;
			KPhysicsProps = NULL;
#endif
}
#if U2_RETAIL
INT USkeletalMeshInstance::AnimGetNotifyCount( HMeshAnim InAnim )
{
	return InAnim ? ((FMeshAnimSeq*)InAnim)->Notifys.Num() : 0;
}
// (Stock 0x1042e970, 0x1042e990, 0x1042e9c0.)
FLOAT USkeletalMeshInstance::AnimGetNotifyTime( HMeshAnim InAnim, INT InNotifyIndex )
#else
	}

	Super::Destroy();	
	unguard;
}



#ifdef WITH_KARMA
/* Destroy dynamics/collision for this Skeletal Mesh instance. */
void USkeletalMeshInstance::Destroy()
{
	guard(USkeletalMeshInstance::Destroy);

    KTermSkeletonKarma(this);
    Super::Destroy();

	unguard;
}
#endif




//
//  Checks bone hierarchy of one mesh against another.
//  TODO: expand to cull dummies/ reorder bones.
//
UBOOL USkeletalMesh::ConformSkeletonTo( USkeletalMesh* SrcMesh )
#endif
{
#if U2_RETAIL
	return InAnim ? ((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).Time : 0.f;
#else
	guard(USkeletalMesh::ConformSkeletonTo);

	TArray<INT> NewBoneIndices;
	NewBoneIndices.Add( RefSkeleton.Num() );
	
	// Only writes for now.
	debugf(TEXT(" ConformSkeletonTo:  %s to %s "),this->GetName(),SrcMesh->GetName());
	for( INT p=0; p< RefSkeleton.Num(); p++)			
	{
		NewBoneIndices(p) = -1;
		for( INT b=0; b< SrcMesh->RefSkeleton.Num(); b++)
		{				
			if( SrcMesh->RefSkeleton(b).Name == RefSkeleton(p).Name ) 
			{
				NewBoneIndices(p) = b;				
				debugf(TEXT(" Matched bone [%s], mesh index %i source mesh index %i "),*(RefSkeleton(p).Name),p,b);
				break;
#endif
}
#if U2_RETAIL
const TCHAR* USkeletalMeshInstance::AnimGetNotifyText( HMeshAnim InAnim, INT InNotifyIndex )
#else
		}	
		if( NewBoneIndices(p) == -1 )
#endif
{
#if U2_RETAIL
	return InAnim ? *((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).Function : NULL;
#else
			debugf( TEXT(" Unmatched bone [%s] index %i not found in mesh [%s]"),*(RefSkeleton(p).Name),p,SrcMesh->GetName() );
#endif
}
#if U2_RETAIL
FName USkeletalMeshInstance::AnimGetNotifyFunction( HMeshAnim InAnim, INT InNotifyIndex )
{
	return InAnim ? ((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).Function : FName(NAME_None);
#endif
}
// (Stock 0x10470bf0, 0x10430f40: the first group, and membership of any.)
#if U2_RETAIL
FName USkeletalMeshInstance::AnimGetGroup( HMeshAnim InAnim )
{
	FMeshAnimSeq* Seq = (FMeshAnimSeq*)InAnim;
	return (Seq && Seq->Groups.Num()) ? Seq->Groups(0) : FName(NAME_None);
}
UBOOL USkeletalMeshInstance::AnimIsInGroup( HMeshAnim InAnim, FName Group )
{
	FMeshAnimSeq* Seq = (FMeshAnimSeq*)InAnim;
	return Seq && Seq->Groups.FindItemIndex(Group)!=INDEX_NONE;
}
// (Stock 0x1042d0f0-ish, 12 bytes.)
INT USkeletalMeshInstance::GetAnimChannelCount()
{
	return Blends.Num();
}
// The mesh's own box and sphere (UPrimitive's members). (Stock 0x1042cf50, 0x1042cf80. The mesh's functions of
// the same name ask the instance, so these must not ask the mesh's functions back.)
FBox USkeletalMeshInstance::GetRenderBoundingBox( const AActor* Owner )
{
	return GetMesh()->BoundingBox;
}
FSphere USkeletalMeshInstance::GetRenderBoundingSphere( const AActor* Owner )
{
	return GetMesh()->BoundingSphere;
#else
    return true;
	unguard;
#endif
}

// (Stock 0x10438520.)
void USkeletalMeshInstance::Serialize( FArchive& Ar )
{
	guard(USkeletalMeshInstance::Serialize);
	Super::Serialize( Ar );
	if( !Ar.IsPersistent() )
	{
#if U2_RETAIL
		Ar << Blends << Scalers << Directors;
		Ar << CurrentLODVerts;
		Ar << SectionLODs;
		Ar << CachedOrientations << CachedPositions << CachedLinks;
		Ar << DebugPivots << DebugParents << DebugInfluences;
		Ar << SpaceBases << CachedSpaceBases;
#else
		Ar << Blends;
		Ar << Scalers;
		Ar << Directors;
		Ar << CurrentLODLevel;
		Ar << LastLodFactor;
		
		Ar << CachedOrientations;
		Ar << CachedPositions;
		Ar << CachedLinks;

		Ar << DebugPivots;
		Ar << DebugParents;

		Ar << SpaceBases;
#endif
	}
	unguard;
}

// (Stock 0x1042ce90. The call it makes first - Epic's KTermSkeletonKarma - is an empty function in the retail
// game: Karma ragdolls of skeletal meshes are gone, Golem has its own.)
#if U2_RETAIL
void USkeletalMeshInstance::Destroy()
#else
INT USkeletalMeshInstance::MatchRefBone( FName StartBoneName)
#endif
{
#if U2_RETAIL
	Super::Destroy();
#else
	guardSlow(USkeletalMeshInstance::MatchRefBone);
	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();
	INT Bone = -1;
	if ( StartBoneName != NAME_None) 
	{
		// Match possible 'attachtag' bone names first.
		for( INT t=0; t< Mesh.TagAliases.Num(); t++)
		{
			if( StartBoneName == Mesh.TagAliases(t) )
			{
				StartBoneName = Mesh.TagNames(t);
				break;
#endif
}

// (Stock 0x1042ce70: for an actor in PHYS_KarmaRagDoll it calls the same kind of empty function - Epic's
// KInitSkeletonKarma - first.)
#if U2_RETAIL
void USkeletalMeshInstance::PostLoad()
#else
		}	
		// Search though regular bone names.
		for( INT p=0; p< ((USkeletalMesh*)GetMesh())->RefSkeleton.Num(); p++)
#endif
{
#if U2_RETAIL
	Super::PostLoad();
#else
			if( ((USkeletalMesh*)GetMesh())->RefSkeleton(p).Name == StartBoneName )
			{
				Bone = p;
				break;
#endif
}

/*-----------------------------------------------------------------------------
	Local helpers of the stock code.
-----------------------------------------------------------------------------*/

// The statistics the stock code counts into: it reaches them through the scene node's viewport each time.
#if U2_RETAIL
#define SKEL_RENDER_STATS (SceneNode->Viewport->Actor->XLevel->Engine->Stats)

// One bone's rotation and position from one channel, blended in GetFrame (the stock's 0x28-byte items).
struct Twitch
#else
		}	
	}
	return Bone;
	unguardSlow;
}

void USkeletalMeshInstance::SetScale( FVector NewScale )
#endif
{
#if U2_RETAIL
	FQuat   Rot;
	FVector Pos;
	INT     Bone;
	INT     Channel;
	DWORD   Flags;		// (never set by the retail code)
};

// Bone states during GetFrame.
enum EBoneBlendFlags
{
	BBONE_RefPose    = 0,	// Bone wants to be initialized from the reference skeletal pose.
	BBONE_Normal     = 1,	// Properly assigned with rotation/translation.
	BBONE_CachedPose = 2,	// Bone wants to be initialized from the cached previous pose.
};

// The retail Core's SlerpQuat, of which the stock Engine has an out-of-line copy (0x1042d510): no alignment, and the
// first quaternion itself when the two are (nearly) equal. (Our UnMath.h has XMP's, which aligns the quaternions and
// blends linearly near 1.)
static FQuat RetailSlerpQuat( const FQuat& quat1, const FQuat& quat2, FLOAT slerp )
{
	FQuat result;
	FLOAT cosom = quat1.X*quat2.X + quat1.Y*quat2.Y + quat1.Z*quat2.Z + quat1.W*quat2.W;
	if( cosom < 0.99999999f )
	{
		FLOAT omega  = appAcos(cosom);
		FLOAT sininv = 1.f/appSin(omega);
		FLOAT scale0 = appSin((1.f - slerp) * omega) * sininv;
		FLOAT scale1 = appSin(slerp * omega) * sininv;
		result.X = scale0 * quat1.X + scale1 * quat2.X;
		result.Y = scale0 * quat1.Y + scale1 * quat2.Y;
		result.Z = scale0 * quat1.Z + scale1 * quat2.Z;
		result.W = scale0 * quat1.W + scale1 * quat2.W;
		return result;
	}
	return quat1;
}

// A bone's coordinate system from its rotation and position the way the stock code builds it: through a matrix
// (FQuaternionMatrix, out of line at 0x1042d640, with the position as its last row; then FMatrix::Coords).
static FCoords QuatPosCoords( const FQuat& Q, const FVector& P )
{
	FMatrix M = FQuaternionMatrix( Q );
	M.M[3][0] = P.X;
	M.M[3][1] = P.Y;
	M.M[3][2] = P.Z;
	M.M[3][3] = 0.f;
	return M.Coords();
}

// (Stock 0x1042d340.) One line of animation statistics on the canvas.
static void DrawStat( UCanvas* Canvas, FColor Color, INT X, const TCHAR* Format, ... )
{
	guard(USkeletalMesh.cpp DrawStat);
	TCHAR TempStr[4096];
	GET_VARARGS( TempStr, ARRAY_COUNT(TempStr), Format, Format );
	Canvas->CurX  = X;
	Canvas->Color = Color;
	Canvas->WrappedPrintf( Canvas->SmallFont, 0, TempStr );
	Canvas->CurY -= 4;
#else
	guard(USkeletalMeshInstance::SetScale);
	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();

	Mesh->Scale = NewScale;
	// debugf(TEXT("Setting scale for mesh [%s]  %f %f %f"),Mesh->GetName(),NewScale.X,NewScale.Y,NewScale.Z );
	// Maximum mesh scaling dimension for LOD gauging. Somewhat arbitrary.
	Mesh->MeshScaleMax = ( 5.0f * 1.0f / 128.0f ) * Mesh->BoundingSphere.W * Max(Abs(Mesh->Scale.X), Max(Abs(Mesh->Scale.Y), Abs(Mesh->Scale.Z)));
#endif
	unguard;
}

// (Stock 0x10430e10.) Links the mesh's bones by name to an animation's tracks.
#if U2_RETAIL
static INT LinkAnimBonesToMesh( USkeletalMesh* Mesh, const UMeshAnimation* MeshAnim, TArray<INT>& CachedLinks )
#else
UBOOL USkeletalMeshInstance::ValidateAnimChannel( INT TestChannel )
#endif
{
#if !U2_RETAIL
	guardSlow(USkeletalMeshInstance::ValidateAnimChannel);
	// Note: channel 0 is default, channel 1 is Blends(0) 
	if( TestChannel > MAXSKELANIMCHANNELS || TestChannel < 0 ) return false; // Arbitrary limit. 

	// Make sure up to TestChannel channels are allocated but no more.
	if( Blends.Num() <= TestChannel )
	{
		while( Blends.Num() <= TestChannel ) 
		{
			Blends.AddZeroed(1);
		}
		Blends.Shrink();
	}
	return true;
	unguardSlow;
}

INT USkeletalMeshInstance::GetAnimChannelCount()
{
	guardSlow(USkeletalMeshInstance::GetAnimChannelCount);
	return ( Blends.Num() ); // Blends plus the default channel..
	unguardSlow;
}


UBOOL USkeletalMeshInstance::IsAnimating(INT Channel)
{
	guardSlow(USkeletalMeshInstance::IsAnimating);
	// Status of nonzero channel:
	if( (Blends.Num() > Channel) && ( Channel >= 0) )
	{
		
		return( Blends(Channel).AnimSequence != NAME_None )
			&&( Blends(Channel).AnimFrame >=0 ? Blends(Channel).AnimRate!=0.f : Blends(Channel).TweenRate!=0.f );
	}
	return 0;
	unguardSlow;
}

//
// End all animation on all channels - optionally clean up all controllers.
//
UBOOL USkeletalMeshInstance::StopAnimating( UBOOL ClearAll )
{
	guardSlow(USkeletalMeshInstance::StopAnimating);

	// Freeze status of channel 0 - note: no animend callbacks..
	for( INT BlendIdx = 0; BlendIdx<Blends.Num(); BlendIdx++)
	{
		//Blends(BlendIdx).AnimSequence = NAME_None;
		//Blends(BlendIdx).AnimFrame = 0.0f;
		Blends(BlendIdx).AnimRate = 0.0f;				
		Blends(BlendIdx).TweenRate = 0.0f;
	}	

	// Disable controllers and nozero channels.
	if( ClearAll )
	{
		// Clear controllers.
		Directors.Empty();
		WorldSpacers.Empty();

		// Don't erase scalers - not necessary for Ragdoll, and they
		// are needed for rendering while in ragdoll mode.
	 	// Scalers.Empty();

		// Clear activity all nonzero channels too.
		for( INT BlendIdx = 1; BlendIdx<Blends.Num(); BlendIdx++)
		{
			Blends(BlendIdx).BlendAlpha = 0.0f;
			Blends(BlendIdx).AnimSequence = NAME_None;
		}
	}
	return 1;

	unguardSlow;
}


UBOOL USkeletalMeshInstance::FreezeAnimAt( FLOAT Time, INT Channel )
{
	guardSlow( USkeletalMeshInstance::FreezeAnimAt);

	// Freeze frame in channel - note: no animend callbacks..
	if( (Channel >= 0) && (Channel < Blends.Num()) )
	{

		// Scale with frame count for this animation..
		HMeshAnim InAnim = GetAnimNamed( Blends(Channel).AnimSequence );
		FLOAT FrameCount = AnimGetFrameCount( InAnim );

		if( FrameCount > 0.0001f )
			Time = Time / FrameCount;

		// Whatever current animsequence is, freeze it at 'Time'.
		Time = Max( Min( Time, 1.0f ), 0.0f );

		Blends(Channel).AnimFrame = Time;
		Blends(Channel).AnimRate  = 0.0f;				
		Blends(Channel).TweenRate = 0.0f;
		//Blends(Channel).bAnimLoop = false;
		return 1;
	}
	return 0;

	unguardSlow;
}


UBOOL USkeletalMeshInstance::IsAnimTweening(INT Channel)
{ 
	guard(USkeletalMeshInstance::IsAnimTweening);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
	{
		if( (Blends(Channel).AnimFrame < 0.0)  && IsAnimating(Channel) )
			return true;
	}
	return false; 
	unguard;
}

UBOOL USkeletalMeshInstance::IsAnimLooping(INT Channel)
{ 
	guard(USkeletalMeshInstance::IsAnimLooping);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
	{		
		return Blends(Channel).bAnimLoop; 
	}
	return false; 
	unguard;
}

UBOOL USkeletalMeshInstance::IsAnimPastLastFrame(INT Channel)
{ 
	guard(USkeletalMeshInstance::IsAnimPastLastFrame);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
	{		
		return ( Blends(Channel).AnimFrame >= Blends(Channel).AnimLast );
	}
	return false; 
	unguard;
}

UBOOL USkeletalMeshInstance::AnimStopLooping( INT Channel )
{ 
	guard(USkeletalMeshInstance::AnimStopLooping);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
	{
		Blends(Channel).bAnimLoop = 0;
		Blends(Channel).bAnimFinished = 0;
		return true;
	}
	return false; 
	unguard;
}


FName USkeletalMeshInstance::GetActiveAnimSequence(INT Channel)
{ 
	guard(USkeletalMeshInstance::GetActiveAnimSequence);
	if( (Blends.Num() > Channel) && (Channel >= 0))
	{
		return Blends(Channel).AnimSequence;
	}	
	return NAME_None; 
	unguard;
}

FLOAT USkeletalMeshInstance::GetActiveAnimRate(INT Channel)
{ 
	guard(USkeletalMeshInstance::GetActiveAnimRate);
	if( (Blends.Num() > Channel) && (Channel >= 0))
	{
		return Blends(Channel).AnimRate;
	}		
	return 0.f; 
	unguard;
}

FLOAT USkeletalMeshInstance::GetActiveAnimFrame(INT Channel)
{ 
	guard(USkeletalMeshInstance::GetActiveAnimFrame);
	if( (Blends.Num() > Channel) && (Channel >= 0))
	{
		return Blends(Channel).AnimFrame;
	}		
	return 0.f; 
	unguard;
}


UBOOL USkeletalMeshInstance::SetBoneScale( INT Slot, FLOAT BoneScale, FName BoneName )
{
	guard(USkeletalMeshInstance::SetBoneScale);

	if( (Slot<0) || (Slot > MAXSKELBONESCALERS) ) return false; // arbitrary limit
	
	if( Scalers.Num() <= Slot )
	{
		while( Scalers.Num() <= Slot)
		{
			// Add empty scalers.
			Scalers.AddZeroed(1);
			Scalers(Scalers.Num()-1).Bone = -1;
		}
		Scalers.Shrink();
	}
	
	// Set or clear the bone scaler:
	if( (BoneScale == 1.0f) || (BoneName == NAME_None) )
	{
		// Erase scaler...
		Scalers(Slot).Bone = -1;
		Scalers(Slot).BoneName = NAME_None;
	}
	else 
	{
		INT StartBone = MatchRefBone( BoneName );		
		if( StartBone >= 0 )
		{
			// Located bone.
			Scalers(Slot).Bone = StartBone;
			Scalers(Slot).BoneName = BoneName;
			Scalers(Slot).ScaleUniform = BoneScale;
		}
	}

	return true;
	unguard;
}

UBOOL USkeletalMeshInstance::SetBoneLocation( FName BoneName, FVector BoneTrans, FLOAT Alpha )
{
	guardSlow(USkeletalMeshInstance::SetBoneLocation);

	if( Directors.Num() >= MAXSKELBONEMOVERS ) return false; // arbitrary limit

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		for(INT t=0; t< Directors.Num(); t++)
		{
			if( Directors(t).BoneName == BoneName )
			{
				ThisDir=t;
				break;
			}
		}
		if( ThisDir < 0)
		{
			// New bone controller.
			ThisDir = Directors.Num();
			Directors.Add();			
			Directors(ThisDir).BoneName = BoneName;
			Directors(ThisDir).TurnAlpha = 0.0f;
			Directors(ThisDir).Bone = StartBone;
		}
		
		Directors(ThisDir).TransAlpha = Alpha;
		Directors(ThisDir).Trans      = BoneTrans;		
		return true;
	}
	return false;
	unguardSlow;
}

UBOOL USkeletalMeshInstance::SetBoneRotation( FName BoneName, FRotator BoneTurn, INT Space, FLOAT Alpha )
{
	guardSlow(USkeletalMeshInstance::SetBoneRotation);

	if( Directors.Num() >= MAXSKELBONEMOVERS ) return false; // arbitrary limit

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		for(INT t=0; t< Directors.Num(); t++)
		{
			if( Directors(t).BoneName == BoneName )
			{
				ThisDir=t;
				break;
			}
		}
		if( ThisDir < 0)
		{
			// New bone controller.
			ThisDir = Directors.Num();
			Directors.Add();			
			Directors(ThisDir).BoneName = BoneName;
			Directors(ThisDir).TransAlpha = 0.0f;
			Directors(ThisDir).Bone = StartBone;			
		}

		Directors(ThisDir).Flags = Space; // 0=local 1=global 2=refpose  space.
		Directors(ThisDir).TurnAlpha = Alpha;
		Directors(ThisDir).Turn      = BoneTurn;
		return true;
	}
	return false;
	unguardSlow;
}

// Set a bone direction in worldspace.
UBOOL USkeletalMeshInstance::SetBoneDirection( FName BoneName, FRotator BoneTurn, FVector BoneTrans, FLOAT Alpha, INT Space )
{
	guardSlow(USkeletalMeshInstance::SetBoneDirection);

	if( WorldSpacers.Num() >= MAXSKELBONEMOVERS ) return false; // arbitrary limit

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		// Existing controller?
		for(INT t=0; t< WorldSpacers.Num(); t++)
		{
			if( WorldSpacers(t).BoneName == BoneName )
			{
				ThisDir=t;
				break;
			}
		}

		if( ThisDir < 0)
		{
			// New bone controller.
			ThisDir = WorldSpacers.Num();
			WorldSpacers.Add();			
			WorldSpacers(ThisDir).BoneName = BoneName;
			WorldSpacers(ThisDir).TransAlpha = 0.0f;
			WorldSpacers(ThisDir).Bone = StartBone;
		}
		
		WorldSpacers(ThisDir).Flags = Space;         
		WorldSpacers(ThisDir).TurnAlpha  = Alpha;
		WorldSpacers(ThisDir).TransAlpha = Alpha; 
		WorldSpacers(ThisDir).Turn      = BoneTurn;
		WorldSpacers(ThisDir).Trans     = BoneTrans;
		return true;
	}	
	return false;
	unguardSlow;
}


INT LinkAnimBonesToMesh( USkeletalMesh* Mesh,const UMeshAnimation* MeshAnim, TArray<INT>& CachedLinks)
{
	guardSlow( USkeletalMeshInstance::LinkAnimBonesToMesh );
#endif
	INT LinksFound = 0;
	CachedLinks.Empty();
	CachedLinks.Add( Mesh->RefSkeleton.Num() );

	for( INT p=0; p<Mesh->RefSkeleton.Num(); p++ )
	{
		CachedLinks(p) = -1;
		for( INT b=0; b<MeshAnim->RefBones.Num(); b++ )
		{
			if( Mesh->RefSkeleton(p).Name == MeshAnim->RefBones(b).Name )
			{
				CachedLinks(p) = b;
				LinksFound++;
				break;
			}
		}
	}
	if( LinksFound == 0 )
	{
		debugf( TEXT("Warning: Unable to match any animation tracks from [%s] to skeletal mesh [%s]."), MeshAnim->GetName(), Mesh->GetName() );
	}
	return LinksFound;
#if !U2_RETAIL
	unguardSlow;
#endif
}

// (Stock 0x10430f70.) A track's interpolated rotation and position at a time. Build 829's: a linear key search only,
// no early out, and wrap handling for the root track when only the root is evaluated.
#if U2_RETAIL
static void GetTrackRotPos( const MotionChunk* ThisMove, INT Bone, FLOAT Time, FQuat& OutRot, FVector& OutPos, USkeletalMeshInstance* Inst, INT bRootTrafoOnly )
#else
INT LinkMeshBonesToMesh( USkeletalMesh& Mesh,const USkeletalMesh& OwnerMesh, MeshAnimLinkup* AnimLinkup)
#endif
{
#if U2_RETAIL
	AnalogTrack& Track = (AnalogTrack&) ThisMove->AnimTracks( Bone );

	INT KeyA = -1, KeyB;
	UBOOL WrapTime = 0;
	for( INT t=1; t<Track.KeyTime.Num(); t++ )
#else
	guard( USkeletalMeshInstance::LinkMeshBonesToMesh );
	INT LinksFound = 0;

	guard(TESTLINKS);
	AnimLinkup->CachedLinks.Empty();
	unguard;
	guard(TESTLINKS2);
	AnimLinkup->CachedLinks.Add(Mesh.RefSkeleton.Num());
	unguard;
	

	for( INT p=0; p< Mesh.RefSkeleton.Num(); p++)			
#endif
	{
#if U2_RETAIL
		if( Time < Track.KeyTime(t) )
#else
		AnimLinkup->CachedLinks(p) = -1;
		for( INT b=0; b< OwnerMesh.RefSkeleton.Num(); b++)
#endif
		{
#if U2_RETAIL
			KeyA = t-1;
			break;
		}
	}
	if( KeyA == -1 && Time < ThisMove->TrackTime )
		KeyA = Track.KeyTime.Num()-1;

	// KeyB.
	UBOOL Wrap;
	if( KeyA < Track.KeyTime.Num()-1 )
#else
			if( OwnerMesh.RefSkeleton(b).Name == Mesh.RefSkeleton(p).Name ) 
#endif
	{
#if U2_RETAIL
		KeyB = KeyA+1;
		Wrap = 0;
	}
	else
	{
		KeyB = 0;
		Wrap = 1;
	}
	if( Track.KeyTime.Num() == 1 )
	{
		KeyA = 0;
		KeyB = 0;
	}

	if( bRootTrafoOnly )
	{
		WrapTime = ( Time < Inst->PrevFrame );
		Inst->PrevFrame = Time;
	}

	FLOAT IntervalSize = Wrap ? ThisMove->TrackTime - Track.KeyTime(KeyA) : Abs( Track.KeyTime(KeyB) - Track.KeyTime(KeyA) );
	FLOAT KeyAlpha = (IntervalSize > 0.0001f) ? (Time - Track.KeyTime(KeyA)) / IntervalSize : 1.0f;

	FQuat Quat1 = Track.KeyQuat(KeyA);
	FQuat Quat2 = Track.KeyQuat(KeyB);

	// Schedule re-locking to help append root translations over loop.
	if( bRootTrafoOnly && WrapTime )
		Inst->bRelockRoot = 1;

	if( Wrap )
		AlignFQuatWith( Quat2, Quat1 );

	if( bRootTrafoOnly )
	{
		if( Wrap )
		{
			Quat2 = Track.KeyQuat(Track.KeyQuat.Num()-1);
			AlignFQuatWith( Quat2, Quat1 );
		}
		else if( WrapTime ) // Both keys must have wrapped.
		{
			Quat1 = Track.KeyQuat(Track.KeyQuat.Num()-1);
			Quat2 = Track.KeyQuat(Track.KeyQuat.Num()-1);
			AlignFQuatWith( Quat2, Quat1 );
		}
	}

	OutRot = RetailSlerpQuat( Quat1, Quat2, KeyAlpha );
	OutRot.Normalize();

	// Lerp the positions - default case: single position.
	if( Track.KeyPos.Num() < 2 )
	{
		OutPos = Track.KeyPos(0);
		return;
	}
	FVector ThisPos1 = Track.KeyPos(KeyA);
	FVector ThisPos2 = Track.KeyPos(KeyB);
	if( bRootTrafoOnly )
	{
		if( Wrap )
		{
			ThisPos2 += Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0);	// Don't jump back; keep the start-end position delta.
		}
		else if( WrapTime ) // Both keys must have wrapped.
		{
			ThisPos1 += Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0);
			ThisPos2 += Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0);
		}
	}
	OutPos = ThisPos1 + (ThisPos2 - ThisPos1)*KeyAlpha;
}

/*-----------------------------------------------------------------------------
	USkeletalMeshInstance: animation.
-----------------------------------------------------------------------------*/

// (Stock 0x1042ec40.) Moves all channels forward and calls the notifies of their sequences. Build 829's: no
// bAnimByOwner hand-off; notifies are script functions called by name; channel 0 is replicated.
UBOOL USkeletalMeshInstance::UpdateAnimation( FLOAT DeltaSeconds )
{
	guard(UpdateAnimation);

	SetStatus( MINST_InUse );
	bRootTrafoStale = 1;

	// Verify instance validity.
	if( !( GetStatus() & MINST_DeleteMe ) )
	{
		// Ticking of all channels.
		for( INT channel=0; channel<Blends.Num(); channel++ )
		{
			MeshAnimChannel* Blend = &Blends( channel );
			FLOAT WorkSeconds = DeltaSeconds;
			INT Iterations = 0;

			// Update blend-to-target alpha.
			if( Blend->bTimedBlend && (Blend->MeshAnimIndex > -1) && (DeltaSeconds > 0.0f) )
			{
				// Timed blend: proceed from current alpha to Blend->BlendTargetAlpha over Blend->BlendTargetInterval.
				FLOAT TimeDelta = Min( 1.0f, DeltaSeconds / Blend->BlendTargetInterval );
				Blend->BlendAlpha += (Blend->BlendTargetAlpha - Blend->BlendAlpha) * TimeDelta;
				Blend->BlendTargetInterval = Max( Blend->BlendTargetInterval - DeltaSeconds, 0.f );
				// Done with target-alpha blending?
				if( Blend->BlendTargetInterval == 0.f )
					Blend->bTimedBlend = false;
			}

			while
			(	(Blend->MeshAnimIndex > -1)
			&&	OurActor->IsAnimating(channel)
			&&	(WorkSeconds > 0.0f)
			&&	(++Iterations <= 4) )
			{
				// Remember the old frame.
				FLOAT OldAnimFrame = Blend->AnimFrame;

				// Update animation, and possibly overflow it.
				if( Blend->AnimFrame >= 0.0f )
				{
					// Update regular or velocity-scaled animation.
					if( Blend->AnimRate >= 0.0f )
						Blend->AnimFrame += Blend->AnimRate * WorkSeconds;
					else
						Blend->AnimFrame += ::Max( 0.3f, OurActor->Velocity.Size() * -Blend->AnimRate ) * WorkSeconds;

					// Handle all animation sequence notifys.
					if( Blend->bAnimNotify && OurActor->Mesh && !Blend->bNotifyIgnore )
					{
						HMeshAnim Seq = GetAnimNamed( Blend->AnimSequence );
						if( Seq )
						{
							FLOAT BestElapsedFrames = 100000.0f;
							INT BestNotifyIdx = -1;
							for( INT i=0; i<AnimGetNotifyCount(Seq); i++ )
							{
								FLOAT NotifyTime = AnimGetNotifyTime( Seq, i );
								if( OldAnimFrame < NotifyTime && Blend->AnimFrame >= NotifyTime )
								{
									FLOAT ElapsedFrames = NotifyTime - OldAnimFrame;
									if( BestNotifyIdx == -1 || ElapsedFrames < BestElapsedFrames )
									{
										BestElapsedFrames = ElapsedFrames;
										BestNotifyIdx     = i;
									}
								}
							}
							if( BestNotifyIdx >= 0 )
							{
								// Update workseconds: remaining stretch of seconds we're still evaluating.
								WorkSeconds = WorkSeconds * ( Blend->AnimFrame - AnimGetNotifyTime( Seq, BestNotifyIdx ) ) / (Blend->AnimFrame - OldAnimFrame);

								// Enter script with an intermediate animframe - the actual notify time.
								Blend->AnimFrame = AnimGetNotifyTime( Seq, BestNotifyIdx );

								UFunction* Function = OurActor->FindFunction( AnimGetNotifyFunction( Seq, BestNotifyIdx ) );
								if( Function )
								{
									LastNotifyStage = channel;
									OurActor->ProcessEvent( Function, NULL );
								}
								continue;
							}
						}
					}

					// Handle end of animation sequence.
					if( Blend->AnimFrame < Blend->AnimLast )
					{
						// We have finished the animation updating for this tick.
						break;
					}
					else if( Blend->bAnimLoop )
					{
						if( Blend->AnimFrame < 1.0f )
						{
							// Still looping.
							WorkSeconds = 0.0f;
						}
						else
						{
							// Just passed end, so loop it.
							WorkSeconds = WorkSeconds * (Blend->AnimFrame - 1.0f) / (Blend->AnimFrame - OldAnimFrame);
							Blend->AnimFrame = 0.0f;
						}
						if( OldAnimFrame < Blend->AnimLast )
						{
							LastAnimEndStage = channel;
							if( !Blend->bNotifyIgnore )
								OurActor->NotifyAnimEnd( channel );
						}
					}
					else
					{
						// Just passed end-minus-one frame, not-looping.
						WorkSeconds = WorkSeconds * (Blend->AnimFrame - Blend->AnimLast) / (Blend->AnimFrame - OldAnimFrame);
						Blend->AnimFrame = Blend->AnimLast;
						LastAnimEndStage = channel;
						if( !Blend->bNotifyIgnore && (Blend->AnimRate > 0.0f) ) // No notifies for zero animrate either.
						{
							Blend->AnimRate = 0.0f;
							OurActor->NotifyAnimEnd( LastAnimEndStage );
						}
						else
						{
							Blend->AnimRate = 0.0f;
						}
					}
				}
				else
				{
					// Update tweening.
					Blend->AnimFrame += Blend->TweenRate * WorkSeconds;
					if( Blend->AnimFrame >= 0.0f )
					{
						// Finished tweening.
						WorkSeconds = WorkSeconds * (Blend->AnimFrame - 0.0f) / (Blend->AnimFrame - OldAnimFrame);
						Blend->AnimFrame = 0.0f;
						if( Blend->AnimRate == 0.0f )
						{
							LastAnimEndStage = channel;
							if( !Blend->bNotifyIgnore )
								OurActor->NotifyAnimEnd( channel );
						}
					}
					else
					{
#else
				AnimLinkup->CachedLinks(p) = b;
				LinksFound++;
#endif
						// Still tweening. Done with this channel's update.
						break;
					}
				}
			}

#if U2_RETAIL
			if( channel == 0 )
#else
	if( LinksFound == 0)
#endif
			{
#if U2_RETAIL
				OurActor->ReplicateAnim( 0, Blend->AnimSequence, Blend->AnimRate, Blend->AnimFrame, Blend->TweenRate, Blend->AnimLast, Blend->bAnimLoop );
#else
		debugf(TEXT("Warning: Unable to match any reference pose bones from mesh [%s] to mesh [%s]."),Mesh.GetName(),OwnerMesh.GetName());
#endif
			}
#if U2_RETAIL
		}
	}

	// Check deletion status.
	if( GetStatus() & MINST_DeleteMe )
		delete this;
	else
		SetStatus( 0 );
	return 1;
#else
	return LinksFound;
#endif
	unguard;
}

// (Stock 0x10438680.) Starts a sequence on a channel: played once (rate > 0), looped, or tweened to (rate 0).
#if U2_RETAIL
UBOOL USkeletalMeshInstance::PlayAnim( INT Channel,FName SequenceName, FLOAT InRate, FLOAT InTweenTime, UBOOL InLooping )
#else
INT FindLinkedAnimIndex(TArray<MeshAnimLinkup>& AnimLinkups,UMeshAnimation* OurAnimObj )
{
	for(INT i=0; i< AnimLinkups.Num(); i++)
	{
		if( AnimLinkups(i).Anim == OurAnimObj )
			return i;
	}
	return -1;
}


//
// PlayAnim lets the meshinstance take over control of animation from the actor.
//
UBOOL USkeletalMeshInstance::PlayAnim(INT channel,FName SequenceName, FLOAT InRate, FLOAT InTweenTime, UBOOL InLooping) 
#endif
{
	guard(USkeletalMeshInstance::PlayAnim);

#if U2_RETAIL
	if( (Channel < 0) || !ValidateAnimChannel( Channel ) )
#else
	if ( (channel < 0) || !ValidateAnimChannel( channel ) )
#endif
	{
#if U2_RETAIL
		debugf( TEXT("Invalid active channel: [%i] for MeshInstance [%s]"), Channel, GetName() );
		return 0;
#else
		debugf(TEXT("Invalid active channel: [%i] for MeshInstance [%s]"), channel, GetName());
		return false;
#endif
	}

	HMeshAnim InAnim = GetAnimNamed( SequenceName );
	if( !InAnim )
	{
#if U2_RETAIL
		debugf( TEXT("PlayAnim: Sequence '%s' not found for mesh '%s'"), *SequenceName, OurMesh->GetName() );
#else
		debugf( TEXT("PlayAnim: Sequence '%s' not found for mesh '%s'"), *SequenceName, GetMesh()->GetName() );
		return false;
	}

	AActor* Actor = GetActor();
	if ( !Actor )
#endif
		return 0;
#if U2_RETAIL
	}

	if( !GetActor() )
		return 0;

	MeshAnimChannel* Blend = &Blends( Channel );
#else
	MeshAnimChannel* Blend = &Blends( channel );		
#endif
	UMeshAnimation* OurAnimObj = FindAnimObjectForSequence( SequenceName );
	if( !OurAnimObj )
	{
		debugf( TEXT("No animation object found which contains sequence [%s]"), *SequenceName );
		return 0;
	}
#if U2_RETAIL
	Blend->MeshAnimIndex = AnimObjects.FindItemIndex( OurAnimObj );

	// Regular LoopAnim.
	if( InLooping )
	{
		FLOAT SeqFrameCount = AnimGetFrameCount( InAnim );
		if( SeqFrameCount <= 0.f ) // Valid frame count ?
			return 0;

		FLOAT SeqRate = AnimGetRate( InAnim );
		if( (Blend->AnimSequence == SequenceName) && Blend->bAnimLoop && OurActor->IsAnimating(Channel) )
		{
			Blend->bAnimFinished = 0;
			Blend->OrigRate      = SeqRate / SeqFrameCount;
			Blend->AnimRate      = InRate * Blend->OrigRate;
			Blend->OldAnimRate   = Blend->AnimRate;
			return 1;
		}

		Blend->AnimSequence  = SequenceName;
		Blend->OrigRate      = SeqRate / SeqFrameCount;
		Blend->AnimRate      = InRate * Blend->OrigRate;
		Blend->AnimLast      = 1.0f - 1.0f / SeqFrameCount;
		Blend->bAnimNotify   = AnimGetNotifyCount( InAnim ) != 0;
		Blend->bAnimFinished = 0;
		Blend->bAnimLoop     = 1;
		if( Blend->AnimLast == 0.0f )
		{
			Blend->bAnimNotify = 0;
			Blend->OldAnimRate = 0;
			if( InTweenTime > 0.0f )
				Blend->TweenRate = 1.0f / InTweenTime;
			else
				Blend->TweenRate = 10.0f; //tween in 0.1 sec
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			Blend->AnimRate  = 0;
		}
		else if( InTweenTime > 0.0f )
		{
			Blend->TweenRate = 1.0f / (InTweenTime * SeqFrameCount);
			Blend->AnimFrame = -1.0f/SeqFrameCount;
		}
		else if( InTweenTime == -1.0f )
		{
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			if( Blend->OldAnimRate > 0 )
				Blend->TweenRate = Blend->OldAnimRate;
			else if( Blend->OldAnimRate < 0 ) //was velocity based looping
				Blend->TweenRate = ::Max( 0.5f * Blend->AnimRate, -1 * OurActor->Velocity.Size() * Blend->OldAnimRate );
			else
				Blend->TweenRate = 1.0f/(0.025f * SeqFrameCount);
		}
		else
		{
			Blend->TweenRate = 0.0f;
			Blend->AnimFrame = 0.0001f;
		}
		Blend->OldAnimRate = Blend->AnimRate;
		return 1;
	}

	// Regular PlayAnim.
	if( InRate > 0.f )
#else
	Blend->MeshAnimIndex = FindLinkedAnimIndex( AnimLinkups, OurAnimObj );	

	// Regular playBlend->Anim.
	if( !InLooping && (InRate > 0.f) )	
#endif
	{
		if( Blend->AnimSequence == NAME_None )
			InTweenTime = 0.0f;

		FLOAT SeqFrameCount = AnimGetFrameCount( InAnim );
		if( SeqFrameCount <= 0.f ) // Valid frame count ?
			return 0;
		Blend->AnimSequence  = SequenceName;
		Blend->OrigRate      = AnimGetRate( InAnim ) / SeqFrameCount;
		Blend->AnimRate      = InRate * Blend->OrigRate;
		Blend->AnimLast      = 1.0f - 1.0f / SeqFrameCount; // AnimFrame at the last frame.
		Blend->bAnimNotify   = AnimGetNotifyCount( InAnim ) != 0;
		Blend->bAnimFinished = 0;
		Blend->bAnimLoop     = 0;
		if( Blend->AnimLast == 0.0f )
		{
			Blend->bAnimNotify = 0;
			Blend->OldAnimRate = 0.0f;
			if( InTweenTime > 0.0f )
				Blend->TweenRate = 1.0f / InTweenTime;
			else
				Blend->TweenRate = 10.0f; //tween in 0.1 sec
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			Blend->AnimRate  = 0.f;
		}
		else if( InTweenTime > 0.0f )
		{
			Blend->TweenRate = 1.0f / (InTweenTime * SeqFrameCount);
			Blend->AnimFrame = -1.0f/SeqFrameCount;
		}
		else if( InTweenTime == -1.0f )
		{
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			if( Blend->OldAnimRate > 0.0f )
				Blend->TweenRate = Blend->OldAnimRate;
			else if( Blend->OldAnimRate < 0.0f ) //was velocity based looping
#if U2_RETAIL
				Blend->TweenRate = ::Max( 0.5f * Blend->AnimRate, -1 * OurActor->Velocity.Size() * Blend->OldAnimRate );
#else
				Blend->TweenRate = ::Max(0.5f * Blend->AnimRate, -1 * GetActor()->Velocity.Size() * Blend->OldAnimRate );
#endif
			else
				Blend->TweenRate = 1.0f/(0.025f * SeqFrameCount);
		}
		else
		{
			Blend->TweenRate = 0.0f;
			Blend->AnimFrame = 0.001f;
#if !U2_RETAIL
		}

		Blend->OldAnimRate = Blend->AnimRate;

		return 1;
	}

	// Regular LoopBlend->Anim
	if( InLooping )	
	{
		FLOAT SeqFrameCount = AnimGetFrameCount( InAnim );
		if ( SeqFrameCount <= 0.f  ) // Valid frame count ?
			return 0;		

		FLOAT SeqRate = AnimGetRate( InAnim );

		if ( (Blend->AnimSequence == SequenceName) && Blend->bAnimLoop && GetActor()->IsAnimating(channel) )
		{
			Blend->OrigRate      = SeqRate / SeqFrameCount;
			Blend->AnimRate      = InRate * Blend->OrigRate;			
			Blend->bAnimFinished = 0;
			Blend->OldAnimRate   = Blend->AnimRate;		
			return 1;
		}

		//if( Blend->AnimSequence == NAME_None )
		//	InTweenTime = 0.0f;

		Blend->AnimSequence  = SequenceName;
		Blend->OrigRate      = SeqRate / SeqFrameCount;
		Blend->AnimRate      = InRate * Blend->OrigRate;		
		Blend->AnimLast      = 1.0f - 1.0f / SeqFrameCount;
		Blend->bAnimNotify   = AnimGetNotifyCount( InAnim ) != 0;
		Blend->bAnimFinished = 0;
		Blend->bAnimLoop     = 1;
		if ( Blend->AnimLast == 0.0f )
		{
			Blend->bAnimNotify   = 0;
			Blend->OldAnimRate   = 0;
			if ( InTweenTime > 0.0f )
				Blend->TweenRate = 1.0f / InTweenTime;
			else
				Blend->TweenRate = 10.0f; //tween in 0.1 sec
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			Blend->AnimRate = 0;
		}
		else if( InTweenTime>0.0f )
		{
			Blend->TweenRate = 1.0f / (InTweenTime * SeqFrameCount);
			Blend->AnimFrame = -1.0f/SeqFrameCount;
		}
		else if ( InTweenTime == -1.0f )
		{
			Blend->AnimFrame = -1.0f/SeqFrameCount;
			if ( Blend->OldAnimRate > 0 )
				Blend->TweenRate = Blend->OldAnimRate;
			else if ( Blend->OldAnimRate < 0 ) //was velocity based looping
				Blend->TweenRate = ::Max(0.5f * Blend->AnimRate, -1 * GetActor()->Velocity.Size() * Blend->OldAnimRate );
			else
				Blend->TweenRate =  1.0f/(0.025f * SeqFrameCount);
		}
		else
		{
			Blend->TweenRate = 0.0f;
			Blend->AnimFrame = 0.0001f;
#endif
		}
		Blend->OldAnimRate = Blend->AnimRate;
		return 1;
	}

	// Regular TweenAnim.
	if( InRate == 0.0f )
	{
		FLOAT SeqFrameCount = AnimGetFrameCount( InAnim );
		FLOAT SeqRate = AnimGetRate( InAnim );
		if( SeqFrameCount <= 0.f ) // Valid frame count ?
			return 0;
		Blend->AnimSequence  = SequenceName;
		Blend->AnimLast      = 0.0f;
		Blend->bAnimNotify   = 0;
		Blend->bAnimFinished = 0;
		Blend->bAnimLoop     = 0;
		Blend->AnimRate      = 0.f;
		Blend->OldAnimRate   = 0.f;
		Blend->OrigRate      = SeqRate / SeqFrameCount;
		if( InTweenTime > 0.0f )
		{
			Blend->TweenRate = 1.0f/(InTweenTime * SeqFrameCount);
			Blend->AnimFrame = -1.0f/SeqFrameCount;
		}
		else
		{
			Blend->TweenRate = 0.0f;
			Blend->AnimFrame = 0.0f;
		}
		return 1;
	}

	// Unknown combination of rates and flags.
	return 0;
	unguard;
#if !U2_RETAIL
};


//
// Refresh mesh skeleton - to - animdata skeleton linkups-by-name if required.
//
void USkeletalMeshInstance::ActualizeAnimLinkups()
{		
	for( int a=0; a<AnimLinkups.Num(); a++)
	{
		if( AnimLinkups(a).Anim )
		{
			if( AnimLinkups(a).Mesh != GetMesh()  )
			{
				LinkAnimBonesToMesh((USkeletalMesh*)GetMesh(), AnimLinkups(a).Anim, AnimLinkups(a).CachedLinks );
				AnimLinkups(a).Mesh = GetMesh();				
#endif
}

// (Stock 0x1042e7d0.) Retail: no bGlobalPose, and a timed blend in progress is left alone.
#if U2_RETAIL
UBOOL USkeletalMeshInstance::SetBlendParams( INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName )
#else
		}
	}
}

//
// Ensure bones have been updated/set up at least once using GetFrame ( useful for first->3rd person switches on death or end-of-game that used to still be in T-poses )
//
void USkeletalMeshInstance::ForceBoneRefresh()
#endif
{
#if !U2_RETAIL
	guard(USkeletalMeshInstance::ForceBoneRefresh);
	AActor* Owner = GetActor();		
	if( Owner )
	{
		INT DummyVerts;
		GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_BonesOnly); 		
	}		
	unguard;
}

//
// Allow setting of mesh without erasing current animation channel states.
//
void USkeletalMeshInstance::SetMesh(UMesh* InMesh)
{	
	OurMesh = (USkeletalMesh*)InMesh;

	// Mesh-specific persistent animation arrays have to be refreshed - i.e., not possible to swap meshes during a tween.
	CachedOrientations.Empty();
	CachedPositions.Empty();	
	SpaceBases.Empty();	

	Scalers.Empty();
	Directors.Empty();
	WorldSpacers.Empty();		

	// Clear bone-to-bone linkups (so animation states can continue on new mesh.)
	if( OurMesh )
		ActualizeAnimLinkups();	
}

//
// Setting channel-specific animation object.
//

UBOOL USkeletalMeshInstance::SetSkelAnim( UMeshAnimation* NewAnimation, USkeletalMesh* NewMesh )
{
	guardSlow( USkeletalMeshInstance::SetSkelAnim);

	if( NewAnimation )
	{
		INT Index = FindLinkedAnimIndex( AnimLinkups, NewAnimation );
		if (Index == -1) // add new one
		{
			Index = AnimLinkups.Num();
			AnimLinkups.AddZeroed();
			AnimLinkups(Index).Anim = NewAnimation;
			AnimLinkups(Index).Mesh = NewMesh;
		}		
		ActualizeAnimLinkups();
	}	

	return true;
	unguardSlow;
}

void USkeletalMeshInstance::ClearSkelAnims()
{
	guardSlow( USkeletalMeshInstance::ClearSkelAnims);	

	for(INT i=0; i<AnimLinkups.Num(); i++)
	{
		AnimLinkups(i).CachedLinks.Empty();
		//AnimLinkups(i).RefBoneAdjusts.Empty();
	}
	AnimLinkups.Empty();
	unguardSlow;
}


void VerifyAnimationPresent(USkeletalMeshInstance* MInst)
{
	// Linking up default animation necessary ?  
	if( MInst && MInst->AnimLinkups.Num() == 0  && MInst->GetMesh() && ((USkeletalMesh*)MInst->GetMesh())->DefaultAnim )
	{
		MInst->SetSkelAnim( ((USkeletalMesh*)MInst->GetMesh())->DefaultAnim, ((USkeletalMesh*)MInst->GetMesh())->DefaultRefMesh );
	}
}

//
// Setting channel-specific animation parameters.
//
UBOOL USkeletalMeshInstance::SetBlendParams(INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose )
{
	guardSlow( USkeletalMeshInstance::SetBlendParams );
#endif
	// Ensure the channel is allocated.
	if( !ValidateAnimChannel(Channel) )
#if U2_RETAIL
		return 0;
#else
	{
		return false;
	}
#endif

	if( Channel == 0 )
	{
		debugf( TEXT("Warning: attempt to set blending parameters for base stage in meshinstance [%s]"), GetName() );
#if U2_RETAIL
		return 0;
#else
		return false;
#endif
	}

	INT StartBone = MatchRefBone( StartBoneName );
	if( StartBone < 0 ) // Default to the rootbone.
#if !U2_RETAIL
	{
#endif
		StartBone = 0;
#if !U2_RETAIL
	}
#endif

	MeshAnimChannel& Blend = Blends( Channel );
	Blend.BlendAlpha   = BlendAlpha;
	Blend.BlendInTime  = Min( InTime, 1.0f );
	Blend.BlendOutTime = Min( OutTime, 1.0f );
	Blend.StartBone    = StartBone;
#if U2_RETAIL
	return 1;
#else
	Blend.bGlobalPose = bGlobalPose?1:0;
	// Disable any timed blending in progress.  
	Blend.bTimedBlend = false;

	return true;
	unguardSlow;
#endif
}

// (Stock 0x10432480.) Links an animation object to the instance (once); its bone links follow in GetFrame.
#if U2_RETAIL
UBOOL USkeletalMeshInstance::SetSkelAnim( UMeshAnimation* NewAnimation )
#else
UMeshAnimation* USkeletalMeshInstance::CurrentSkelAnim( INT channel )
#endif
{
#if U2_RETAIL
	if( NewAnimation )
#else
	guardSlow( USkeletalMeshInstance::CurrentSkelAnim);

	VerifyAnimationPresent(this);	
	
	if( (channel >= 0) && (channel < Blends.Num())  )
#endif
	{
#if U2_RETAIL
		AnimObjects.AddUniqueItem( NewAnimation );
		if( AnimLinkups.Num() < AnimObjects.Num() )
			AnimLinkups.AddZeroed();
#else
		if( ( Blends(channel).MeshAnimIndex > -1 ) && 
			( AnimLinkups.Num() > Blends(channel).MeshAnimIndex ) &&  
			  AnimLinkups( Blends(channel).MeshAnimIndex ).Anim )			  
			return AnimLinkups( Blends(channel).MeshAnimIndex ).Anim;
		else 
			return ((USkeletalMesh*)GetMesh())->DefaultAnim;		
#endif
	}
#if U2_RETAIL
	return 1;
#else
	else 
	{	
		
		return ((USkeletalMesh*)GetMesh())->DefaultAnim;
#endif
}

// (Stock 0x10438e00.)
#if U2_RETAIL
void USkeletalMeshInstance::ClearSkelAnims()
{
	AnimObjects.Empty();
	AnimLinkups.Empty();
#else
	unguardSlow;
#endif
}

// (Stock 0x104324d0.) The sequences of all linked animation objects; the mesh's default animation is linked when
// none is.
INT USkeletalMeshInstance::GetAnimCount()
{
#if U2_RETAIL
	if( AnimObjects.Num() == 0 && ((USkeletalMesh*)GetMesh())->DefaultAnim )
		SetSkelAnim( ((USkeletalMesh*)GetMesh())->DefaultAnim );
#else
	guardSlow( USkeletalMeshInstance::GetAnimCount );

	VerifyAnimationPresent(this);	
#endif

	INT TotalSequences = 0;
#if U2_RETAIL
	for( INT i=0; i<AnimObjects.Num(); i++ )
		TotalSequences += AnimObjects(i)->AnimSeqs.Num();
#else
	for(INT i=0; i< AnimLinkups.Num(); i++)
	{
		if( AnimLinkups(i).Anim )
			TotalSequences += AnimLinkups(i).Anim->AnimSeqs.Num();
	}
#endif
	return TotalSequences;
#if !U2_RETAIL
	unguardSlow;
}


FLOAT USkeletalMeshInstance::GetAnimRateOnChannel(INT Channel)
{
	guardSlow( USkeletalMeshInstance::GetAnimRateOnChannel );
	if( !ValidateAnimChannel( Channel ))
		return 30.f;
	FLOAT Result = AnimGetRate(GetAnimNamed(GetAnimSequence(Channel)));
	if ( Result == 0.f )
		return 30.f;
	return Result;
	unguardSlow;
#endif
}

// (Stock 0x1042e920.) Only the first channel's animation object.
HMeshAnim USkeletalMeshInstance::GetAnimIndexed( INT InIndex )
{
#if U2_RETAIL
	if( CurrentSkelAnim(0) && InIndex < CurrentSkelAnim(0)->AnimSeqs.Num() )
		return &CurrentSkelAnim(0)->AnimSeqs(InIndex);
	return NULL;
#else
	guardSlow( USkeletalMeshInstance::GetAnimIndexed );

	//#FIXME - allow indexing beyond SkelAnim(0)!!
    if( CurrentSkelAnim(0) && (CurrentSkelAnim(0)->AnimSeqs.Num() > InIndex) )
	{
		return (HMeshAnim) &(CurrentSkelAnim(0)->AnimSeqs( InIndex));
	}
	else
	return (HMeshAnim) NULL;

	unguardSlow;
#endif
}

// (Stock 0x10432550.)
HMeshAnim USkeletalMeshInstance::GetAnimNamed( FName InName )
{
#if U2_RETAIL
	if( AnimObjects.Num() == 0 && ((USkeletalMesh*)GetMesh())->DefaultAnim )
		SetSkelAnim( ((USkeletalMesh*)GetMesh())->DefaultAnim );

	for( INT a=0; a<AnimObjects.Num(); a++ )
#else
	guardSlow(USkeletalMeshInstance::GetAnimNamed);

	VerifyAnimationPresent(this);	
	
	for(INT a=0; a< AnimLinkups.Num(); a++)
#endif
	{
#if U2_RETAIL
		if( AnimObjects(a) )
#else
		if( AnimLinkups(a).Anim )
#endif
		{
#if U2_RETAIL
			for( INT i=0; i<AnimObjects(a)->AnimSeqs.Num(); i++ )
			{
				if( InName == AnimObjects(a)->AnimSeqs(i).Name )
					return &AnimObjects(a)->AnimSeqs(i);
			}
#else
			for( INT i=0; i<AnimLinkups(a).Anim->AnimSeqs.Num(); i++ )
				if( InName == AnimLinkups(a).Anim->AnimSeqs(i).Name )
					return (HMeshAnim) &(AnimLinkups(a).Anim->AnimSeqs(i)); // return a disguised FmeshAnimSeq pointer.		
#endif
		}
	}
	return NULL;
#if !U2_RETAIL
	unguardSlow;
}

// Get the name of a given animation
FName USkeletalMeshInstance::AnimGetName(HMeshAnim InAnim)
{
	guardSlow( USkeletalMeshInstance::AnimGetName );
	if( InAnim) 
		return ((FMeshAnimSeq*)InAnim)->Name;
	else
		return NAME_None;
	unguardSlow;
}
// Get the group of a given animation
FName USkeletalMeshInstance::AnimGetGroup(HMeshAnim InAnim)
{
	guardSlow( USkeletalMeshInstance::AnimGetGroup );
	if( ((FMeshAnimSeq*)InAnim)->Groups.Num() )
		return ((FMeshAnimSeq*)InAnim)->Groups(0);
	else
		return NAME_None;
	unguardSlow;
}

// See if an animation has this particular group tag.
UBOOL USkeletalMeshInstance::AnimIsInGroup(HMeshAnim InAnim, FName Group)
{
	guardSlow( USkeletalMeshInstance::AnimIsInGroup );
	INT i=0;
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->Groups.FindItem(Group,i) ;
	else
		return false;
	unguardSlow;
}
// Get the number of frames in an animation
FLOAT USkeletalMeshInstance::AnimGetFrameCount(HMeshAnim InAnim)
{
	guardSlow( USkeletalMeshInstance::AnimGetFrameCount );
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->NumFrames;
	else
		return 0.0f;
	unguardSlow;
}
// Get the play rate of the animation in frames per second
FLOAT USkeletalMeshInstance::AnimGetRate(HMeshAnim InAnim)
{
	guardSlow( USkeletalMeshInstance::AnimGetRate );
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->Rate;
	else
		return 0.0f;
	unguardSlow;
}
// Get the number of notifications associated with this animation.
INT USkeletalMeshInstance::AnimGetNotifyCount(HMeshAnim InAnim)
{
	guardSlow( USkeletalMeshInstance::AnimGetNotifyCount );
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->Notifys.Num();
	else
		return 0;
	unguardSlow;
}
// Get the time of a particular notification.
FLOAT USkeletalMeshInstance::AnimGetNotifyTime(HMeshAnim InAnim, INT InNotifyIndex)
{
	guardSlow( USkeletalMeshInstance::AnimGetNotifyTime );
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).Time;
	else
		return 0.0f;
	unguardSlow;
}
// Get text associated with a given notify.
const TCHAR* USkeletalMeshInstance::AnimGetNotifyText(HMeshAnim InAnim, INT InNotifyIndex)
{
	guardSlow( USkeletalMeshInstance::AnimGetNotifyText );
	if( InAnim )
		return *(((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).Function); // FName to string
	else
		return NULL;
	unguardSlow;
}
// Get UAnimNotify function associated with a given notify.
UAnimNotify* USkeletalMeshInstance::AnimGetNotifyObject(HMeshAnim InAnim, INT InNotifyIndex)
{
	guardSlow( USkeletalMeshInstance::AnimGetNotifyObject );
	if( InAnim )
		return ((FMeshAnimSeq*)InAnim)->Notifys(InNotifyIndex).NotifyObject;
	else
		return NULL;
	unguardSlow;
#endif
}

// (Stock 0x10432620.)
UMeshAnimation* USkeletalMeshInstance::FindAnimObjectForSequence( FName SeqName )
{
#if U2_RETAIL
	if( AnimObjects.Num() == 0 && ((USkeletalMesh*)GetMesh())->DefaultAnim )
		SetSkelAnim( ((USkeletalMesh*)GetMesh())->DefaultAnim );

	// Go over all linked animations to find one containing SeqName.
	for( INT a=0; a<AnimObjects.Num(); a++ )
#else
	guardSlow( USkeletalMeshInstance::FindAnimObjectForSequence);

	VerifyAnimationPresent(this);	

	// Go over all linked animations to find one containing SeqName..
	for(INT a=0; a< AnimLinkups.Num(); a++)
#endif
	{
#if U2_RETAIL
		if( AnimObjects(a)->GetAnimSeq( SeqName ) )
			return AnimObjects(a);
#else
		FMeshAnimSeq* ResultSeq = NULL;

		if( AnimLinkups(a).Anim )
			ResultSeq = AnimLinkups(a).Anim->GetAnimSeq( SeqName );					
		if( ResultSeq )		
			return  AnimLinkups(a).Anim;
#endif
	}
	return NULL;
#if !U2_RETAIL
	unguardSlow;
#endif
}

// (Stock 0x104326b0.) Typically called from the editor. Retail: no delta, no notifies.
#if U2_RETAIL
UBOOL USkeletalMeshInstance::AnimForcePose( FName SeqName, FLOAT AnimFrame, INT Channel )
#else
UBOOL USkeletalMeshInstance::AnimForcePose( FName SeqName, FLOAT AnimFrame, FLOAT Delta, INT Channel)
#endif
{
#if !U2_RETAIL
	guardSlow( USkeletalMeshInstance::AnimForcePose);
#endif
	if( !ValidateAnimChannel( Channel ) )
#if !U2_RETAIL
	{
#endif
		return 0;
#if !U2_RETAIL
	}
#endif

	if( (Blends.Num() > Channel) && (Channel >= 0) )
	{
		UMeshAnimation* FoundAnimObject = FindAnimObjectForSequence( SeqName );
		if( FoundAnimObject )
		{
#if U2_RETAIL
			Blends(Channel).MeshAnimIndex = AnimObjects.FindItemIndex( FoundAnimObject );
#else
			FMeshAnimSeq* Seq = FoundAnimObject->GetAnimSeq( SeqName );
			if( Seq )
			{
				for( INT i=0; i< AnimGetNotifyCount(Seq) ; i++ )
				{
					FLOAT NotifyTime = AnimGetNotifyTime(Seq, i);

					FLOAT OldFrame = AnimFrame-Delta;
					if( (Delta > 0.f && ((NotifyTime <= AnimFrame && NotifyTime > OldFrame) || (NotifyTime > OldFrame+1.f))) ||
						(Delta < 0.f && NotifyTime >= AnimFrame && NotifyTime < OldFrame) )
					{
						UAnimNotify* AnimNotify = AnimGetNotifyObject(Seq, i);
						if( AnimNotify )					
							AnimNotify->Notify( this, GetActor() );
					}
				}
			}

			//Blends(Channel).SkelAnim  = FoundAnimObject;			
			Blends(Channel).MeshAnimIndex = FindLinkedAnimIndex ( AnimLinkups, FoundAnimObject );
#endif
			Blends(Channel).AnimFrame     = AnimFrame;
			Blends(Channel).AnimSequence  = SeqName;
			return 1;
		}
#if !U2_RETAIL
		else
		{
			// debugf(TEXT("Animation sequence not found in any of the linked animation objects."));
			return 0;
		}
#endif
	}
	else
	{
#if U2_RETAIL
		debugf( TEXT("Invalid active channel: [%i] for MeshInstance [%s]"), Channel, GetName() );
	}
#else
		debugf(TEXT("Invalid active channel: [%i] for MeshInstance [%s]"), Channel, this->GetName());
#endif
	return 0;
}

// (Stock 0x1042e890.) The animation object active on a channel; the mesh's default one otherwise.
#if U2_RETAIL
UMeshAnimation* USkeletalMeshInstance::CurrentSkelAnim( INT Channel )
#else
	unguardSlow;
}

//
// UpdateAnimation. Moves forward all animation channels, and calls notifies tied to the active sequences.
//
UBOOL USkeletalMeshInstance::UpdateAnimation(FLOAT DeltaSeconds) 
#endif
{
#if U2_RETAIL
	if( (Channel >= 0) && (Channel < Blends.Num()) )
#else
	guard(UpdateAnimation);

	if( GetActor()->bAnimByOwner && GetActor()->Owner && GetActor()->Owner->Mesh && GetActor()->Owner->Mesh->IsA(USkeletalMesh::StaticClass()) )
#endif
	{
#if U2_RETAIL
		if( ( Blends(Channel).MeshAnimIndex > -1 ) &&
			( AnimObjects.Num() > Blends(Channel).MeshAnimIndex ) &&
			  AnimObjects( Blends(Channel).MeshAnimIndex ) )
			return AnimObjects( Blends(Channel).MeshAnimIndex );
		return ((USkeletalMesh*)GetMesh())->DefaultAnim;
#else
		if( GetStatus() & MINST_DeleteMe )
			delete this;				
		return true;
#endif
	}
#if U2_RETAIL
	return ((USkeletalMesh*)GetMesh())->DefaultAnim;
#else
	SetStatus( MINST_InUse );	
	FLOAT WorkSeconds = DeltaSeconds;
	bRootTrafoStale = 1;
	INT Iterations = 0;

	// Verify instance validity.
	if( !( GetStatus() & MINST_DeleteMe ) )
	{
		// Ticking of all channels.
		for( INT channel =0; channel< Blends.Num(); channel++)
		{
			Iterations = 0;
			WorkSeconds = DeltaSeconds;
			MeshAnimChannel* Blend = &Blends( channel );

			// Update blend-to-target alpha.
			if (   Blend->bTimedBlend 
				&& (Blend->MeshAnimIndex > -1)
				//&&  GetActor()->IsAnimating(channel)
				&&	(WorkSeconds>0.0f))
			{				
				// Timed blend: proceed from current alpha to Blend->BlendTargetAlpha over  Blend->BlendTargetInterval.
				FLOAT TimeDelta = Min( 1.0f,  DeltaSeconds / Blend->BlendTargetInterval );
				FLOAT AlphaDelta = (Blend->BlendTargetAlpha - Blend->BlendAlpha) * TimeDelta;
				Blend->BlendAlpha += AlphaDelta;
				Blend->BlendTargetInterval = Max( Blend->BlendTargetInterval - DeltaSeconds, 0.f );
				// Done with target-alpha blending ?
				if( Blend->BlendTargetInterval == 0.f )
					Blend->bTimedBlend = false;					
#endif
}

// (Stock 0x1042dd60.)
#if U2_RETAIL
UBOOL USkeletalMeshInstance::IsAnimating( INT Channel )
#else
			while
			(   (Blend->MeshAnimIndex > -1)
			&&  GetActor()->IsAnimating(channel)
			&&	(WorkSeconds>0.0f)
			&&	(++Iterations <= 4) )
#endif
{
#if U2_RETAIL
	if( (Blends.Num() > Channel) && (Channel >= 0) )
#else
				FLOAT OldAnimFrame = Blend->AnimFrame;

				// Update animation, and possibly overflow it.
				if( Blend->AnimFrame >= 0.0f )
#endif
	{
#if U2_RETAIL
		return ( Blends(Channel).AnimSequence != NAME_None )
			&& ( Blends(Channel).AnimFrame >= 0 ? Blends(Channel).AnimRate != 0.f : Blends(Channel).TweenRate != 0.f );
#else
					if( Blend->AnimRate >= 0.0f )
						Blend->AnimFrame += Blend->AnimRate * WorkSeconds;
					else
						Blend->AnimFrame += ::Max( 0.3f, GetActor()->Velocity.Size() * -Blend->AnimRate ) * WorkSeconds;
					//FIXME - instead of fixed 0.3, make it an animation attribute?

					// Handle all animation sequence notifys.
					if( Blend->bAnimNotify && GetActor()->Mesh && !Blend->bNotifyIgnore ) 
					{				
						HMeshAnim Seq = GetAnimNamed( Blend->AnimSequence );
						if( Seq )
						{
							FLOAT BestElapsedFrames = 100000.0f;
							INT BestNotifyIdx = -1;

							for( INT i=0; i< AnimGetNotifyCount(Seq) ; i++ )
							{
								FLOAT NotifyTime = AnimGetNotifyTime( Seq, i);

								if( OldAnimFrame < NotifyTime && Blend->AnimFrame >= NotifyTime )
								{
									FLOAT ElapsedFrames = NotifyTime - OldAnimFrame;
									if( BestNotifyIdx == -1 || ElapsedFrames<BestElapsedFrames )
									{
										BestElapsedFrames = ElapsedFrames;
										BestNotifyIdx        = i;
#endif
	}
#if U2_RETAIL
	return 0;
#endif
}

// (Stock 0x1042ddf0.) Freezes all channels (no animend notifies).
#if U2_RETAIL
UBOOL USkeletalMeshInstance::StopAnimating()
#else
							}
							if( BestNotifyIdx > -1 )
#endif
{
#if U2_RETAIL
	for( INT BlendIdx=0; BlendIdx<Blends.Num(); BlendIdx++ )
#else
								WorkSeconds = WorkSeconds * ( Blend->AnimFrame - AnimGetNotifyTime( Seq, BestNotifyIdx)  ) / (Blend->AnimFrame - OldAnimFrame);
								
								// Enter script with an intermediate animframe - the actual notify time.
								Blend->AnimFrame = AnimGetNotifyTime( Seq, BestNotifyIdx); 

								UAnimNotify* AnimNotify = AnimGetNotifyObject(Seq, BestNotifyIdx);
								if( AnimNotify )
#endif
	{
#if U2_RETAIL
		Blends(BlendIdx).AnimRate  = 0.0f;
		Blends(BlendIdx).TweenRate = 0.0f;
#else
									LastNotifyStage = channel;
									AnimNotify->Notify( this, GetActor() );
#endif
	}
#if U2_RETAIL
	return 1;
#else
								continue;
#endif
}

// (Stock 0x1042de40.)
#if U2_RETAIL
UBOOL USkeletalMeshInstance::IsAnimTweening( INT Channel )
#else
						}
					}

					// Handle end of animation sequence.
					if( Blend->AnimFrame<Blend->AnimLast )
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::IsAnimTweening);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
#else
						break;
					}
					else if( Blend->bAnimLoop )
#endif
	{
#if U2_RETAIL
		if( (Blends(Channel).AnimFrame < 0.0) && IsAnimating(Channel) )
#else
						if( Blend->AnimFrame < 1.0f )
						{
							// Still looping.
							WorkSeconds = 0.0f;
						}
						else
						{
							// Just passed end, so loop it.
							WorkSeconds = WorkSeconds * (Blend->AnimFrame - 1.0f) / (Blend->AnimFrame - OldAnimFrame);
							Blend->AnimFrame = 0.0f;
						}
						if( OldAnimFrame < Blend->AnimLast )
						{
							LastAnimEndStage = channel;
							if( !Blend->bNotifyIgnore ) 
							{
								//debugf(TEXT("End-anim notify 1 (looping animation) for mesh %s  anim %s channel %i"),GetActor()->Mesh->GetName(), *Blend->AnimSequence, channel );
								GetActor()->NotifyAnimEnd(LastAnimEndStage);														
							}
						}
					}
					else 
					{
						// Just passed end-minus-one frame, not-looping.
						WorkSeconds = WorkSeconds * (Blend->AnimFrame - Blend->AnimLast) / (Blend->AnimFrame - OldAnimFrame);						
						Blend->AnimFrame	 = Blend->AnimLast; 
						LastAnimEndStage = channel;

						if( !Blend->bNotifyIgnore && (Blend->AnimRate > 0.0f) ) // No notifies for zero animrate either.
						{
							//debugf(TEXT("End-anim notify 2 for mesh %s  anim %s channel %i"),GetActor()->Mesh->GetName(), *Blend->AnimSequence, channel );
							Blend->AnimRate = 0.0f; 
							GetActor()->NotifyAnimEnd(LastAnimEndStage);												
						}
						else						
						{
							Blend->AnimRate = 0.0f; 
						}								
					}
				}
				else   
				//
				//	Update tweening.
				//
				{					
					Blend->AnimFrame += Blend->TweenRate * WorkSeconds;
					if( Blend->AnimFrame >= 0.0f )
					{
						// Finished tweening.
						WorkSeconds          = WorkSeconds * (Blend->AnimFrame - 0.0f) / (Blend->AnimFrame - OldAnimFrame);
						Blend->AnimFrame = 0.0f;
						if( Blend->AnimRate == 0.0f )
						{
							LastAnimEndStage = channel;
							if( !Blend->bNotifyIgnore ) 
							{
								// debugf(TEXT("End-anim notify 3 for mesh %s  anim %s channel %i"),GetActor()->Mesh->GetName(), *Blend->AnimSequence, channel );
								GetActor()->NotifyAnimEnd(LastAnimEndStage);														
							}
						}
					}
					else
					{
						// Still tweening. Done with this channel's update.
						break;
					}
				}
			} // Iteration.
			
						
			if( channel == 0 )
			{                                      			
				GetActor()->ReplicateAnim(0,Blend->AnimSequence, Blend->AnimRate, Blend->AnimFrame, Blend->TweenRate, Blend->AnimLast, Blend->bAnimLoop);
			}
		}				
	}

	// Check deletion status.
	if( GetStatus() & MINST_DeleteMe )
	{
		//debugf(TEXT("Skeletal mesh instance deleting itself: [%s]"),this->GetName()); 
		delete this;		
	}
	else
	{
		SetStatus(0);
	}
	return true;
	unguard;
}



UBOOL USkeletalMesh::SetAttachAlias( FName TagName, FName BoneName, FCoords& AdjustCoords )
{
	guard(USkeletalMesh::SetAttachAlias);
	// Add to or replace in list of bone aliases.
	if( (TagName != NAME_None) && (BoneName != NAME_None ))
	{
		INT TagNum = TagAliases.Num();
		INT TagNewIdx = TagAliases.AddUniqueItem(TagName);
		if( TagNum == TagAliases.Num() ) // no change -> replace item.
		{
			// Replace.
			if( (TagCoords.Num() == TagAliases.Num()) && (TagNames.Num() == TagAliases.Num()) )
			{
				TagNames(TagNewIdx) = BoneName;
				TagCoords(TagNewIdx) = AdjustCoords;
			}
		}
		else
		{
			// Add.
			TagNames.AddItem(BoneName);		
			TagCoords.AddItem(AdjustCoords);
		}
#endif
			return 1;
	}
	return 0;
	unguard;
}

// (Stock 0x1042df10.)
#if U2_RETAIL
UBOOL USkeletalMeshInstance::IsAnimLooping( INT Channel )
#else
INT USkeletalMesh::MatchRefBone( FName StartBoneName)
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::IsAnimLooping);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
		return Blends(Channel).bAnimLoop;
	return 0;
#else
	guardSlow(USkeletalMesh::MatchRefBone);
	INT Bone = -1;
	if ( StartBoneName != NAME_None) 
	{
		// Match possible 'attachtag' bone names first.
		for( INT t=0; t< TagAliases.Num(); t++)
		{
			if( StartBoneName == TagAliases(t) )
			{
				StartBoneName = TagNames(t);
				break;
			}
		}	
		// Search though regular bone names.
		for( INT p=0; p< RefSkeleton.Num(); p++)
		{	
			if( RefSkeleton(p).Name == StartBoneName )
			{
				Bone = p;
				break;
			}
		}	
	}
	return Bone;
	unguardSlow;
}

FSkelBoneSphere* USkeletalMesh::FindBoneCollisionSphere(FName BoneName)
{
	guard(USkeletalMesh::FindBoneCollisionSphere);

	for(INT i=0; i<BoneCollisionSpheres.Num(); i++)
	{
		if(BoneCollisionSpheres(i).BoneName == BoneName)
			return &BoneCollisionSpheres(i);
	}

	return NULL;
#endif
	unguard;
}

// (Stock 0x1042dfc0.)
#if U2_RETAIL
UBOOL USkeletalMeshInstance::IsAnimPastLastFrame( INT Channel )
#else
FBox USkeletalMesh::GetRenderBoundingBox( const AActor* Owner )
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::IsAnimPastLastFrame);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
		return ( Blends(Channel).AnimFrame >= Blends(Channel).AnimLast );
	return 0;
#else
	guardSlow(USkeletalMesh::GetRenderBoundingBox );
	return ((USkeletalMeshInstance*)MeshGetInstance(Owner))->GetRenderBoundingBox( Owner );
	unguardSlow;
}

FSphere USkeletalMesh::GetRenderBoundingSphere( const AActor* Owner )
{
	guardSlow(USkeletalMesh::GetRenderBoundingSphere );
	return ((USkeletalMeshInstance*)MeshGetInstance(Owner))->GetRenderBoundingSphere( Owner );
	unguardSlow;
}

//
// Get the untransformed ( in mesh-space ) visibility bounding box for this primitive, as owned by Owner.
//
FBox USkeletalMeshInstance::GetRenderBoundingBox( const AActor* Owner )
{
	guardSlow(USkeletalMeshInstance::GetRenderBoundingBox);	

	// NOTE: Avoid confusion with the Instance's own boundingbox .
	//return ((USkeletalMesh*)GetMesh())->BoundingBox;
	return GetMesh()->BoundingBox;

	unguardSlow;
}

//
// Get the rendering bounding sphere for this primitive.
//
FSphere USkeletalMeshInstance::GetRenderBoundingSphere( const AActor* Owner )
{
	guardSlow(USkeletalMeshInstance::GetRenderBoundingSphere);
	return GetMesh()->BoundingSphere;
	unguardSlow;
}

// Getbonerotation/location
FCoords USkeletalMeshInstance::GetBoneCoords( DWORD BoneIdx )
{
	guardSlow(USkeletalMeshInstance::GetBoneCoords);

	// Evaluate skeleton if not already present / updated #debug - use instance's last game GTicks
	if(! SpaceBases.Num() || (LastGTicks < GTicks) )
	{
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_BonesOnly); 
		}		
	}

	if( SpaceBases.Num() && BoneIdx < (DWORD)SpaceBases.Num() )
	{
		FMatrix MeshToWorldMatrix = MeshToWorld();	
		FMatrix JointMatrix =  SpaceBases(BoneIdx).Matrix();
		JointMatrix = JointMatrix * MeshToWorldMatrix;

		FVector Origin, XAxis, YAxis, ZAxis, Axis = FVector(1.0f,0.0f,0.0f);
		XAxis = JointMatrix.TransformNormal( Axis );
		XAxis.Normalize();									

		Axis = FVector(0.0f,1.0f,0.0f);
		YAxis = JointMatrix.TransformNormal( Axis );				
		YAxis.Normalize();	

		Axis = FVector(0.0f,0.0f,1.0f);
		ZAxis = JointMatrix.TransformNormal( Axis );				
		ZAxis.Normalize();	

		Origin = MeshToWorldMatrix.TransformFVector( SpaceBases(BoneIdx).Origin );

		return FCoords(Origin, XAxis, YAxis, ZAxis);
	}
	else
		return GMath.UnitCoords;
	unguardSlow;
}


// Rotation: separate since it needs special handling that's cumbersome in script.
FRotator USkeletalMeshInstance::GetBoneRotation( DWORD BoneIdx, INT Space )
{
	 guardSlow(USkeletalMeshInstance::GetBoneRotation);
	 // Evaluate skeleton if not already present / updated #debug - use instance's last game GTicks
	 if(! SpaceBases.Num() || (LastGTicks < GTicks ) )
	 {
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_BonesOnly); 
		}		
	 }
	 if( SpaceBases.Num() && BoneIdx < (DWORD)SpaceBases.Num() )
	 {
		// Construct global
		FCoords Cached = SpaceBases(BoneIdx).Transpose();
		FCoords LocalSpace = Cached * CachedMeshTrafo;
		FRotator Orientation = LocalSpace.OrthoRotation();
		return Orientation;
	 }
	 else
	 {
		return FRotator(0,0,0);		
	 }
	 unguardSlow;
}

FRotator USkeletalMeshInstance::GetBoneRotation( FName BoneName, INT Space )
{
	 guardSlow(USkeletalMeshInstance::GetBoneRotation);
	 INT BoneIdx = MatchRefBone( BoneName);
	 if( BoneIdx < 0 )
	 {
		 debugf(TEXT("GetBoneRotation: Bone [%s] not found in skeleton."),*BoneName);
		 return FRotator(0,0,0);
	 }
	 return GetBoneRotation( BoneIdx, Space );
	 unguardSlow;
}


// General - get coords for tagname.
FCoords USkeletalMeshInstance::GetTagCoords( FName TagAlias )
{
	guardSlow(USkeletalMeshInstance::GetTagCoords);
	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();

	FName BoneName = NAME_None;

	for(INT i=0;i<Mesh.TagAliases.Num();i++)
	{
		if( Mesh.TagAliases(i) ==  TagAlias )
		{
			BoneName = Mesh.TagNames(i);
			break;
		}
	}	
	INT BoneIdx = MatchRefBone( BoneName );

	if( (BoneIdx > -1) && SpaceBases.Num() && BoneIdx < SpaceBases.Num() )
	{
		return (SpaceBases(BoneIdx) * CachedMeshTrafo);
	}
	else
		return GMath.UnitCoords;
	unguardSlow;
}


// Retrieve relative rotation/location since last lock directly from the root bone animation.
FVector USkeletalMeshInstance::GetRootLocation()
{
	guardSlow(USkeletalMeshInstance::GetRootLocation);
	// Update RootLocation directly from root track via calling GetFrame
	if( bRootTrafoStale )
	{		
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly); 
		}		
	}
	return RootLocation;
	unguardSlow;
}

FRotator USkeletalMeshInstance::GetRootRotation()
{
	guardSlow(USkeletalMeshInstance::GetRootRotation);
	// Update RootRotation directly from root track via calling GetFrame
	if( bRootTrafoStale )
	{		
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly); 
		}		
	}
	return RootRotation;
	unguardSlow;
}

// Retrieve location since last retrieval OR lock.
FVector  USkeletalMeshInstance::GetRootLocationDelta()
{	
	guard(USkeletalMeshInstance::GetRootLocationDelta);
	// Update RootLocation directly from root track via calling GetFrame
	if( bRootTrafoStale )
	{
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly); 
		}						
	}
	
	FVector OutLoc = RootLocation - LastRootLocation;
	LastRootLocation = RootLocation;

	if( bRelockRoot )
	{
		LockRootMotion(1);
	}

	return OutLoc;
#endif
	unguard;
}

// (Stock 0x1042e080.)
#if U2_RETAIL
UBOOL USkeletalMeshInstance::AnimStopLooping( INT Channel )
#else
FRotator USkeletalMeshInstance::GetRootRotationDelta()
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::AnimStopLooping);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
#else
	guard(USkeletalMeshInstance::GetRootRotationDelta);
	// Update RootRotation directly from root track via calling GetFrame
	if( bRootTrafoStale )
#endif
	{
#if U2_RETAIL
		Blends(Channel).bAnimLoop = 0;
		Blends(Channel).bAnimFinished = 0;
		return 1;
#else
		AActor* Owner = GetActor();		
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly); 
#endif
	}
#if U2_RETAIL
	return 0;
#else
	}
	
	// Assume always called in tandem with GetRootLocationDelta()?
	// #TODO: both rotation and location need to be actor-centric.
	/*
	FRotator OutRot = LastRootRotation - RootRotation; //RootRotation = NewRoot.OrthoRotation() - LockedRootTrafo.OrthoRotation();
	LastRootRotation = RootRotation;

	OutRot.Yaw = 65535 - OutRot.Yaw;
	OutRot.Pitch = 0; 
	OutRot.Roll = 0;
	*/

	FRotator OutRot = FRotator(0,0,0);
	return OutRot;
#endif
	unguard;
}

// (Stock 0x1042e130.)
#if U2_RETAIL
FName USkeletalMeshInstance::GetActiveAnimSequence( INT Channel )
#else
void USkeletalMeshInstance::GetMeshVerts
( 	
	AActor*		Owner,
	FVector*	ResultVerts,
	INT			Size,
	INT&		LODRequest	
)
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::GetActiveAnimSequence);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
		return Blends(Channel).AnimSequence;
	return NAME_None;
	unguard;
}

// (Stock 0x1042e1f0.)
FLOAT USkeletalMeshInstance::GetActiveAnimRate( INT Channel )
#else
	guard(USkeletalMeshInstance::GetMeshVerts);
	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();		

	if( Mesh->LODModels.Num() )
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::GetActiveAnimRate);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
		return Blends(Channel).AnimRate;
	return 0.f;
	unguard;
}

// (Stock 0x1042e2a0.)
FLOAT USkeletalMeshInstance::GetActiveAnimFrame( INT Channel )
#else
		TArray <FAnimMeshVertex> NewVerts;
		NewVerts.AddZeroed( Mesh->LODModels(0).SmoothStreamWedges );

		// GetFrame will return a renderable vertex buffer from which we'll pick the first LODRequest number of 3d vertices (not the normals) to store into ResultVerts.				
		INT DummyVerts = 0;
		GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RawVerts ); // Position the bones.

		LODRequest = Min( LODRequest, NewVerts.Num());
		CurrentLODLevel = 0; 
		ComputeSkinVerts( Mesh, this, &NewVerts(0), sizeof(FAnimMeshVertex), DummyVerts );		
		
		FVector* OutVert = ResultVerts;
		for( INT v=0; v<LODRequest; v++)
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::GetActiveAnimFrame);
	if( (Blends.Num() > Channel) && (Channel >= 0) )
		return Blends(Channel).AnimFrame;
	return 0.f;
	unguard;
}

// (Stock 0x10319f50: one function with UVertMeshInstance::GetMaterial.)
UMaterial* USkeletalMeshInstance::GetTexture( INT Count, AActor* Owner )
{
	if( Owner && Owner->GetSkin( Count ) )
		return Owner->GetSkin( Count );
	else if( Count!=0 && ((ULodMesh*)GetMesh())->Materials.Num() > Count )
		return ((ULodMesh*)GetMesh())->Materials(Count);
	else if( Owner && Owner->Skins.Num() )
		return Owner->Skins(0);
	else if( Count>=0 &&((ULodMesh*)GetMesh())->Materials.Num() > Count )
		return ((ULodMesh*)GetMesh())->Materials(Count);
	else if( Count >= ((ULodMesh*)GetMesh())->Materials.Num() && ((ULodMesh*)GetMesh())->Materials.Num()>0 )
		return ((ULodMesh*)GetMesh())->Materials(0);
	else
		return NULL;
}

/*-----------------------------------------------------------------------------
	USkeletalMeshInstance: the pose and the skin.
-----------------------------------------------------------------------------*/

// (Stock 0x104328f0.) The SSE variant of the skinning below: 16-byte aligned 4x4 matrices and four-wide points
// and normals. The stock ComputeSkinVerts reaches it only from a branch that is never taken (written below as
// it is there); its maths is written here lane by lane.
static void SSESkeletalSkinning( FLevelSceneNode* SceneNode, USkeletalMesh* Mesh, TArray<FCoords>& SpaceBases, INT VertexNum, void* ResultVerts, INT Size, DWORD TaskFlag )
{
	guard(SSESkeletalSkinning);
	DWORD Cycles=0; clock(Cycles);

	// The final transforms as matrices: each one's columns are the axes, its last row the origin.
	TArray<FMatrix> MatrixBuffer;
	MatrixBuffer.Add( SpaceBases.Num()+1 );
	FLOAT* Matrices = (FLOAT*)(((PTRINT)MatrixBuffer.GetData() + 0x40) & ~0xf);
	for( INT s=0; s<SpaceBases.Num(); s++ )
	{
		FCoords& SpaceBaseRef = SpaceBases(s);
		FCoords& SpaceCopy    = Mesh->RefBasesInverse(s);
		FLOAT*   M            = Matrices + s*16;
		M[ 0] = SpaceBaseRef.XAxis.Y*SpaceCopy.YAxis.X + SpaceBaseRef.XAxis.X*SpaceCopy.XAxis.X + SpaceBaseRef.XAxis.Z*SpaceCopy.ZAxis.X;
		M[ 4] = SpaceBaseRef.XAxis.X*SpaceCopy.XAxis.Y + SpaceBaseRef.XAxis.Y*SpaceCopy.YAxis.Y + SpaceBaseRef.XAxis.Z*SpaceCopy.ZAxis.Y;
		M[ 8] = SpaceBaseRef.XAxis.X*SpaceCopy.XAxis.Z + SpaceBaseRef.XAxis.Y*SpaceCopy.YAxis.Z + SpaceBaseRef.XAxis.Z*SpaceCopy.ZAxis.Z;
		M[ 1] = SpaceBaseRef.YAxis.Y*SpaceCopy.YAxis.X + SpaceBaseRef.YAxis.X*SpaceCopy.XAxis.X + SpaceBaseRef.YAxis.Z*SpaceCopy.ZAxis.X;
		M[ 5] = SpaceBaseRef.YAxis.X*SpaceCopy.XAxis.Y + SpaceBaseRef.YAxis.Y*SpaceCopy.YAxis.Y + SpaceBaseRef.YAxis.Z*SpaceCopy.ZAxis.Y;
		M[ 9] = SpaceBaseRef.YAxis.X*SpaceCopy.XAxis.Z + SpaceBaseRef.YAxis.Y*SpaceCopy.YAxis.Z + SpaceBaseRef.YAxis.Z*SpaceCopy.ZAxis.Z;
		M[ 2] = SpaceBaseRef.ZAxis.Y*SpaceCopy.YAxis.X + SpaceBaseRef.ZAxis.X*SpaceCopy.XAxis.X + SpaceBaseRef.ZAxis.Z*SpaceCopy.ZAxis.X;
		M[ 6] = SpaceBaseRef.ZAxis.X*SpaceCopy.XAxis.Y + SpaceBaseRef.ZAxis.Y*SpaceCopy.YAxis.Y + SpaceBaseRef.ZAxis.Z*SpaceCopy.ZAxis.Y;
		M[10] = SpaceBaseRef.ZAxis.X*SpaceCopy.XAxis.Z + SpaceBaseRef.ZAxis.Y*SpaceCopy.YAxis.Z + SpaceBaseRef.ZAxis.Z*SpaceCopy.ZAxis.Z;
		M[12] = SpaceCopy.Origin.X*SpaceBaseRef.XAxis.X + SpaceBaseRef.XAxis.Z*SpaceCopy.Origin.Z + SpaceBaseRef.XAxis.Y*SpaceCopy.Origin.Y + SpaceBaseRef.Origin.X;
		M[13] = SpaceBaseRef.YAxis.X*SpaceCopy.Origin.X + SpaceBaseRef.YAxis.Z*SpaceCopy.Origin.Z + SpaceBaseRef.YAxis.Y*SpaceCopy.Origin.Y + SpaceBaseRef.Origin.Y;
		M[14] = SpaceCopy.Origin.X*SpaceBaseRef.ZAxis.X + SpaceBaseRef.ZAxis.Z*SpaceCopy.Origin.Z + SpaceBaseRef.ZAxis.Y*SpaceCopy.Origin.Y + SpaceBaseRef.Origin.Z;
		M[15] = 0.0f;
		// (M[3], M[7] and M[11] are not set; only the fourth lanes of the results read them.)
	}

	// Per point: its position and its normal endpoint minus it, four floats each.
	TArray<FPlane> DupBuffer;
	DupBuffer.Add( VertexNum*2+1 );
	FLOAT* Dups = (FLOAT*)(((PTRINT)DupBuffer.GetData() + 0x20) & ~0xf);

	for( INT Group=0; Group<Mesh->MultiBlends.Num(); Group++ )
	{
		VWeightIndex& WIndex = Mesh->MultiBlends(Group);
		_WORD* PointIndex = &WIndex.PointIndices(0);
		INT    NumPoints  = WIndex.PointIndices.Num();
		_WORD* Weight     = (_WORD*)&Mesh->Weights(0) + WIndex.WeightBase*2;
		if( Group == 0 )
		{
			// One influence.
			for( INT i=0; i<NumPoints; i++ )
			{
				INT Point = *PointIndex++;
				if( Point >= VertexNum )
					break;
				FLOAT*   M  = Matrices + Weight[1]*16;
				FVector& P  = Mesh->Points(Point);
				FVector& NP = Mesh->NormalPoints(Point);
				FLOAT    T[4];
				for( INT l=0; l<4; l++ )
					T[l] = P.X*M[l] + P.Y*M[4+l] + P.Z*M[8+l] + M[12+l];
				FLOAT* D = Dups + Point*8;
				for( INT l=0; l<4; l++ )
				{
					D[l]   = T[l];
					D[4+l] = (NP.X*M[l] + NP.Y*M[4+l] + NP.Z*M[8+l] + M[12+l]) - T[l];
				}
				Weight += 2;
#else
			*OutVert = NewVerts(v).Position; // Copy vector.			
			*(BYTE**)&OutVert += Size;
#endif
			}
		}
		else
		{
			// Group+1 influences.
#if U2_RETAIL
			for( INT i=0; i<NumPoints; i++ )
#else
		LODRequest = 0;
		debugf(TEXT("Error - no prepared LOD model data available to extract vertices from."));
	}
	unguard;
}

// Get Verts & Normals for the current pose (interleaved.)
INT USkeletalMeshInstance::GetMeshVertsAndNormals( AActor* Owner, TArray<FVector>* Result )
#endif
			{
#if U2_RETAIL
				INT Point = *PointIndex++;
				if( Point >= VertexNum )
					break;
				FVector& P  = Mesh->Points(Point);
				FVector& NP = Mesh->NormalPoints(Point);
				FLOAT    Pos[3] = { 0.f, 0.f, 0.f };
				FLOAT    Nrm[3] = { 0.f, 0.f, 0.f };
				for( INT k=0; k<=Group; k++ )
#else
	guard(USkeletalMeshInstance::GetMeshVertsAndNormals);

	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();		

	if( Mesh->LODModels.Num() )
#endif
				{
#if U2_RETAIL
					FLOAT  W = Weight[0] * (1.f/65535.f);
					FLOAT* M = Matrices + Weight[1]*16;
					for( INT l=0; l<3; l++ )
#else
		TArray <FAnimMeshVertex> NewVerts;
		NewVerts.AddZeroed( Mesh->LODModels(0).SmoothStreamWedges );

		// GetFrame will return a renderable vertex buffer from which we'll pick the first LODRequest number of 3d vertices (not the normals) to store into ResultVerts.		
		
		INT DummyVerts = 0;
		GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RawVerts );

		// Use whatever's the current LOD level.
		ComputeSkinVerts( Mesh, this, &NewVerts(0), sizeof(FAnimMeshVertex), DummyVerts );
		INT LODRequest = Mesh->LODModels( CurrentLODLevel).SmoothVerts.Num();  

		Result->Empty( LODRequest*2 );
		Result->Add( LODRequest*2 );
		for( INT v=0; v<LODRequest; v++)
#endif
					{
#if U2_RETAIL
						FLOAT T = (P.X*M[l] + P.Y*M[4+l] + P.Z*M[8+l] + M[12+l]) * W;
						Pos[l] = T + Pos[l];
						Nrm[l] = ((NP.X*M[l] + NP.Y*M[4+l] + NP.Z*M[8+l] + M[12+l]) * W - T) + Nrm[l];
#else
			(*Result)( v+v + 0 ) = NewVerts(v).Position;
			(*Result)( v+v + 1 ) = NewVerts(v).Normal;
#endif
					}
#if U2_RETAIL
					Weight += 2;
#else
		return( LODRequest );
#endif
				}
#if U2_RETAIL
				FLOAT* D = Dups + Point*8;
				D[0] = Pos[0]; D[1] = Pos[1]; D[2] = Pos[2]; D[3] = 0.f;
				D[4] = Nrm[0]; D[5] = Nrm[1]; D[6] = Nrm[2]; D[7] = 0.f;
#else
	else
	{		
		Result->Empty();
		debugf(TEXT("Error - no prepared LOD model data available to extract vertices from."));
		return 0;
	}
	
	unguard;
}

// Get Bones & Normals for the current pose (interleaved.) - skips root in output.
INT USkeletalMeshInstance::GetMeshJointsAndNormals( AActor* Owner, TArray<FVector>* Result, INT BoneDepth)
{
	guard(USkeletalMeshInstance::GetMeshJointsAndNormals);
	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();

	if( Mesh->LODModels.Num() )
	{			
		// GetFrame will return a renderable vertex buffer from which we'll pick the first LODRequest number of 3d vertices (not the normals) to store into ResultVerts.		
		INT DummyVerts = 0;
		GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RawVerts );

		INT TotalBones = Min( Mesh->RefSkeleton.Num() , SpaceBases.Num() );

		INT StartBone = 0;
		// Skip root bone but only if more available.
		if( TotalBones > 1 )
		{			
			TotalBones--;
			StartBone = 1;
		}		
		Result->Empty( TotalBones*2 );
		Result->Add( TotalBones*2 );
		for( INT b=0; b< TotalBones; b++)
		{			
			INT DestIdx = b*2;
			INT SourceIdx = b+StartBone;
			(*Result)(DestIdx + 0) = SpaceBases(SourceIdx).Origin;
			// get bone normal-'direction' vector by going down to child; otherwise, forced normal.
			INT ParentIndex = Mesh->RefSkeleton(SourceIdx).ParentIndex;
			if( ParentIndex != SourceIdx)
			{
				(*Result)(DestIdx + 1) = SpaceBases(ParentIndex).Origin - SpaceBases(SourceIdx).Origin;
				(*Result)(DestIdx + 1).Normalize();
			}
			else
			{
				(*Result)(DestIdx + 1) = FVector( 1.0f,0.0f,0.0f );
#endif
			}
		}
#if !U2_RETAIL
		return( TotalBones );
#endif
	}
#if U2_RETAIL
	unclock(Cycles);
	SKEL_RENDER_STATS->Mesh_SkinCycles += Cycles;

	Cycles=0; clock(Cycles);
	if( TaskFlag == GF_RawVerts )
#else
	else
#endif
	{
		// The points alone.
#if U2_RETAIL
		for( INT i=0; i<DupBuffer.Num(); i++ )
#else
		Result->Empty();
		debugf(TEXT("Error - no prepared LOD model data available to extract joint positions from."));
		return 0;
	}

	unguard;
}


UBOOL USkeletalMeshInstance::LockRootMotion( INT Lock )
#endif
		{
#if U2_RETAIL
			*(FVector*)ResultVerts = *(FVector*)(Dups + i*8);
			*(BYTE**)&ResultVerts += Size;
#else
	guard(USkeletalMeshInstance::LockRootMotion);
	
	bRootTrafoStale = 1;
	RootMotionMode = Lock;
	PrevFrame = 0.0f;

	// Lock current setup of turning raw motion into world motion, and keep with it.	
	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();
	AActor* Owner = GetActor();
	if( !Owner )
		return 0;

	FScale SkeletalScale	= FScale( Mesh.Scale * Owner->DrawScale * Owner->DrawScale3D, 0.0f, SHEER_None);		
	if(bIgnoreMeshOffset)
		LockedLocalTrafo = GMath.UnitCoords * ( Owner->Location ) * Owner->Rotation * SkeletalScale;
	else
		LockedLocalTrafo = GMath.UnitCoords * ( Owner->Location + Owner->PrePivot) * Owner->Rotation * Mesh.RotOrigin * SkeletalScale;

	// Get and lock current location.
	if( 1 )
	{
		GetRootLocation();
		LastRootLocation = RootLocation; // current actor pos is 'relative 0' again.
		LockedRootTrafo = NewRootRaw;    // raw root bone FCoords
		PrevRootTrafo = NewRootTrafo;	 // Cooked root trafo		
		LastRootRotation = RootRotation; // rotation update
	}
	// Lock cinematic rootmotion.
	if( 2 )
	{
		// LOCKEDlocal trafo: now also includes the move-actor-back-to-root.
		// Cinematics mode: needs subtracting the relative-to-actor root location too, since it might be locked at any time in a cinematic
		GetRootLocation(); // location of root, using GetFrame.		
		LastRootLocation = GetActor()->Location;		
		LockedRootTrafo = NewRootRaw;    // raw root bone FCoords  - MESH space.
		PrevRootTrafo   = NewRootTrafo;	 // Cooked root trafo - same as newrootraw but in world space..		
	}

	bRelockRoot = 0;
	return 1;
	unguard;
}

UBOOL USkeletalMeshInstance::EnableChannelNotify( INT Channel, INT Switch )
{
	guard(USkeletalMeshInstance::EnableChannelNotify);
	if( !ValidateAnimChannel(Channel) ) 
	{
		return false;
	}
	
	Blends( Channel ).bNotifyIgnore = !Switch;

	return true;
	unguard;
}


//
// Get properly interpolated rotation/position pair for a track and time.
//
void GetTrackRotPos(const MotionChunk* ThisMove, INT Bone, FLOAT Time, FQuat& OutRot, FVector& OutPos , USkeletalMeshInstance* Inst, INT bRootTrafoOnly )
{
	guardSlow(USkeletalMeshInstance::GetTrackRotPos);

	AnalogTrack& Track = (AnalogTrack&) ThisMove->AnimTracks( Bone );

	INT KeyA,KeyB,Wrap=0,WrapTime=0;

	// Find the right time into our animation.
	// Time should be no larger than Track.TrackTime.
	// If the time overruns the last timed key, wrap if necessary.
	//
	// Optimizations:
	// - Dec 2001: added 'binary' search.
	// - Other optimizations: caching the key or even the to/from quats or quat increment ?
	//

	INT TotalKeys = Track.KeyTime.Num();
	INT LastKey   = Track.KeyTime.Num()-1;

	// Single key case:
	if( TotalKeys <= 1)
	{
		KeyA = 0;
	}
	else if( TotalKeys > 30 )  // Somewhat arbitrary breakeven point.
	{
		// Important cycle-saver: binary search for key position.
		// First check for overrun.
		if( SmallerPositiveFloat( Time, Track.KeyTime(1) ) )//( Time < Track.KeyTime(1) ) // Time usually == 0.f or so
		{
			KeyA = 0;
		}
		else
		{
			// Looking for a KeyA so that KeyTime(KeyA)<= Time < KeyTime(KeyA+1)
			
			// First look whether it's the end key, otherwise start in the middle.
			INT Estimate = LastKey;
			
			if( SmallerEqPositiveFloat( Track.KeyTime(Estimate), Time) )//if( Track.KeyTime(Estimate) <= Time )
			{
				KeyA=Estimate;
			}
			else
			{
				// Start at approximate middle.
				Estimate = LastKey >> 1;
				INT SearchStep = LastKey >> 1;
				INT SearchIter = 0;
				UBOOL FoundKey = false;

				do 
				{
					SearchIter++;
					if( SearchStep > 1)
					{
						SearchStep = (SearchStep >> 1);
					}
					
					// Looking for a KeyA so that KeyTime(KeyA)<= Time < KeyTime(KeyA+1)
					if ( Estimate >= LastKey) 
					{
						Estimate = LastKey;
						FoundKey= true;
					}
					else
					if( SmallerPositiveFloat(Time,Track.KeyTime(Estimate) ) ) //( Time < Track.KeyTime(Estimate) )
					{
						Estimate -= SearchStep;
						//debugf(TEXT("Down: SearchStep:%i  Estimate: %i Totalkeys: %i "),SearchStep,Estimate,TotalKeys);
						if( Estimate < 0)
						{
							Estimate = 0;
#endif
		}
	}
#if U2_RETAIL
	else if( VertexNum == Mesh->Points.Num() )
#else
					else
					if( SmallerEqPositiveFloat( Track.KeyTime(Estimate+1),Time) )//( Time >= Track.KeyTime(Estimate+1) )
#endif
	{
		// Into each smooth section's vertex stream, wedge by wedge.
#if U2_RETAIL
		for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
#else
						Estimate +=SearchStep;
						//debugf(TEXT("Up: SearchStep:%i  Estimate: %i Totalkeys: %i "),SearchStep,Estimate,TotalKeys);
						if( Estimate > LastKey )
#endif
		{
#if U2_RETAIL
			FLODMeshSection& Section = Mesh->SmoothSections(s);
			FAnimMeshVertex* Vert    = &Section.VertexStream.Vertices(0);
			INT              NumVerts= Section.VertexStream.Vertices.Num();
			FMeshWedge*      Wedge   = &Mesh->Wedges(Section.MinIndex);
			for( INT v=0; v<NumVerts; v++, Wedge++, Vert++ )
#else
							Estimate = LastKey;
						}
					}
					else
#endif
			{
#if U2_RETAIL
				FLOAT* D = Dups + Wedge->iVertex*8;
				Vert->Position = FVector( D[0], D[1], D[2] );
				Vert->Normal   = FVector( D[4], D[5], D[6] );
#else
						FoundKey = true;
					}
				}
				while( (!FoundKey) && (SearchIter < 32) );

				KeyA = Estimate;							
#endif
			}
		}
	}
	else
	{
#if U2_RETAIL
		for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
#else
		KeyA = -1;
		for( INT t=1;t< TotalKeys; t++)
#endif
		{
#if U2_RETAIL
			FLODMeshSection& Section = Mesh->SmoothSections(s);
			FAnimMeshVertex* Vert    = &Section.VertexStream.Vertices(0);
			INT              NumVerts= Section.VertexStream.Vertices.Num();
			FMeshWedge*      Wedge   = &Mesh->Wedges(Section.MinIndex);
			for( INT v=0; v<NumVerts && Wedge->iVertex<VertexNum; v++, Wedge++, Vert++ )
#else
			if( SmallerPositiveFloat(Time,Track.KeyTime(t)) )//( Time < Track.KeyTime(t) )
#endif
			{
#if U2_RETAIL
				FLOAT* D = Dups + Wedge->iVertex*8;
				Vert->Position = FVector( D[0], D[1], D[2] );
				Vert->Normal   = FVector( D[4], D[5], D[6] );
#else
				KeyA = t-1;
				break;
#endif
			}
		}
#if !U2_RETAIL
		if( KeyA == -1 )
		{
			// if( Time < ThisMove->TrackTime ) //- implied..
			KeyA = TotalKeys - 1;
#endif
	}
#if U2_RETAIL
	unclock(Cycles);
	SKEL_RENDER_STATS->Mesh_ResultCycles += Cycles;
	unguard;
#endif
}

// (Stock 0x104332c0.) Software skinning of the reference-pose points (and of the points moved along their normals,
// whose difference is the normal) by the bones GetFrame set up: per number of influences (MultiBlends), into a
// buffer, then either the points alone (GF_RawVerts) or each smooth section's vertex stream, wedge by wedge.
#if U2_RETAIL
static void ComputeSkinVerts( FLevelSceneNode* SceneNode, USkeletalMesh* Mesh, USkeletalMeshInstance* MInst, void* Destination, INT Size, INT& LODRequest, DWORD TaskFlag )
#else
	KeyB = KeyA+1;
	if( KeyB >= TotalKeys )
#endif
{
#if U2_RETAIL
	guard(ComputeSkinVerts);
#else
		KeyB = 0;
		Wrap = 1;
	}			

	if( bRootTrafoOnly)
	{
		if (Inst->PrevFrame > Time)
		{
			WrapTime = 1;
		}
		Inst->PrevFrame = Time;			
	}

	// Construct new Alpha if necessary.
	FLOAT IntervalSize;
	FLOAT KeyAlpha = 0.0f;
	if( KeyA != KeyB)
	{
		IntervalSize = Wrap ? ThisMove->TrackTime - Track.KeyTime(KeyA) : Abs(Track.KeyTime(KeyB)-Track.KeyTime(KeyA));
		KeyAlpha = (IntervalSize > 0.0001f) ? (Time - Track.KeyTime(KeyA)) / IntervalSize : 1.0f;
	}


	// Schedule re-locking to help append root translations over loop.
	if ( bRootTrafoOnly && WrapTime ) 
	{
		Inst->bRelockRoot = 1; 
	}

	// Early-out: for majority of cases.
	if( (KeyA == KeyB) || (KeyAlpha == 0.0f) )
	{
		OutRot = Track.KeyQuat(KeyA);
		if(Track.KeyPos.Num() <= 1) // Default case - single position.
			OutPos = Track.KeyPos(0);
		else
			OutPos = Track.KeyPos(KeyA);

		return;
	}
		
	FQuat* pQuat1 = &Track.KeyQuat(KeyA);
	FQuat* pQuat2 = &Track.KeyQuat(KeyB);	

	if( bRootTrafoOnly )
	{
		if( Wrap )
		{
			pQuat2 = &(Track.KeyQuat(Track.KeyQuat.Num()-1));
		}
		else
		if( WrapTime ) // BOTH keys must've wrapped.
		{
			pQuat1 = &(Track.KeyQuat(Track.KeyQuat.Num()-1));
			pQuat2 = &(Track.KeyQuat(Track.KeyQuat.Num()-1));			
		}
	}

	// Slerp the orientations.
	FastSlerpNormQuat( pQuat1,pQuat2,KeyAlpha,&OutRot );
	
	// Lerp the positions - default case: single position.
	if ( Track.KeyPos.Num() <= 1  )
	{
		OutPos = Track.KeyPos(0);						
		return;
	}
	else
	{
		FVector ThisPos1 = Track.KeyPos(KeyA);
		FVector ThisPos2 = Track.KeyPos(KeyB);

		if( bRootTrafoOnly )
		{
			if ( Wrap )
			{
				ThisPos2 +=  Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0) ;   // Don't jump back; keep the start-end position delta.
			}
			else
			if (WrapTime) // BOTH keys must've wrapped..
			{
				ThisPos1 += Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0); // Don't jump back..
				ThisPos2 += Track.KeyPos(Track.KeyPos.Num()-1) - Track.KeyPos(0); // Don't jump back..
			}
		}
		OutPos = ThisPos1 + (ThisPos2 - ThisPos1)*KeyAlpha;
	}
	
	unguardSlow;
}



// Set up a single-channel pose - to get one particular mesh-space rotation (as opposed to parent-bone space) 
// for more useful blends at the start-blend-bone.

void SetupChannelPose( USkeletalMesh& Mesh, FCoords& PivotJoint, INT PivotIndex, TArray<FQuat>& ChannelSkelRot, TArray<FVector>& ChannelSkelPos, const MotionChunk* ThisMove, MeshAnimLinkup* ThisLinkup, FLOAT Time,  USkeletalMeshInstance* MInst )
{
	//debugf(TEXT("Evaluating channel-specific pose for mesh: [%s]"),Mesh.GetName() ); 

	INT TotalBones = ThisLinkup->CachedLinks.Num();

	ChannelSkelRot.Empty(TotalBones);
	ChannelSkelRot.Add(  TotalBones);
	ChannelSkelPos.Empty(TotalBones);
	ChannelSkelPos.Add(  TotalBones);

	TArray<FCoords> SkelCoords;
	SkelCoords.Empty(TotalBones);
	SkelCoords.Add(TotalBones);

	// Get all keys
	for( INT b = 0; b<TotalBones; b++ )
	{		
		// CachedLinks contains actual anim bone num for the bone-index - OR:
		if( ThisLinkup->CachedLinks(b) < 0 )
		{
			// Use mesh's reference pose.
			ChannelSkelPos(b) = Mesh.RefSkeleton(b).BonePos.Position;
			ChannelSkelRot(b) = Mesh.RefSkeleton(b).BonePos.Orientation;
		}
		else
		{
			GetTrackRotPos( ThisMove, b, Time, ChannelSkelRot(b), ChannelSkelPos(b), MInst, 0);	
		}
	}

	//
	// Build hierarchy (#skel up to startbone only necessary ) - and put resulting global rotation in StartBone.
	//
	// Digest bones into the spacebases.
	for( INT bone=0; bone < Mesh.RefSkeleton.Num(); bone ++ )
	{			
		SkelCoords(bone) =  FQuaternionCoords( ChannelSkelRot(bone) );
		SkelCoords(bone).Origin = ChannelSkelPos(bone);
	}
	for(INT s=1; s<TotalBones; s++ )
	{					
		SkelCoords(s) = SkelCoords(s).ApplyPivot(SkelCoords(Mesh.RefSkeleton(s).ParentIndex));
	}		

	// Final global 'pivot' = rotation to use when grafting the animation onto the skeleton.
	PivotJoint = SkelCoords(PivotIndex);	
}




//
// SSE equivalent of FPU based skinning.
//
/*

#if !__LINUX__
void SSESkeletalSkinning( USkeletalMesh* Mesh, TArray<FCoords>& SpaceBases,INT VertexNum, FVector* ResultVerts,INT Size, DWORD TaskFlag )
{	
	guard(SSESkeletalSkinning);

	DWORD Cycles=0;clock(Cycles);

	// SpaceBases are left intact for fast recalculation of these; the raw spacebases themselves no longer have a 'hardware bone' function. 
	TArray<FMatrix> FinalMatrices;
	FinalMatrices.Add(SpaceBases.Num()+1); // One extra to allow for alignment
	FMatrix* FinalMatrixStart = (FMatrix*)( (DWORD) &(FinalMatrices(1)) & (DWORD) 0xFFFFFFF0); // Alignment hack - 16-byte aligned...

	// Prepare transforms to deform skin vertices directly from reference pose into end pose. - make sure it works for SSE...
	for( INT s=0; s<SpaceBases.Num(); s++ ) 
	{
		// Perform the transform recombine that effectively accomplishes: NewCopy = SpaceBases(s).ApplyPivot(Mesh->RefBases(s).PivotInverse());
		FCoords& SpaceBaseRef   = SpaceBases(s);
		FCoords& SpaceCopy      = Mesh->RefBasesInverse(s);   
		FMatrix& FinalCopy      = FinalMatrixStart[s];
				
		FVector XPlane = SpaceCopy.XAxis * SpaceBaseRef.XAxis.X + SpaceCopy.YAxis * SpaceBaseRef.XAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.XAxis.Z;
		FVector YPlane = SpaceCopy.XAxis * SpaceBaseRef.YAxis.X + SpaceCopy.YAxis * SpaceBaseRef.YAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.YAxis.Z;
		FVector ZPlane = SpaceCopy.XAxis * SpaceBaseRef.ZAxis.X + SpaceCopy.YAxis * SpaceBaseRef.ZAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.ZAxis.Z;		
		// Copy as transpose => Todo: do this implied by altering the math above.
		FinalCopy.M[0][0]=XPlane.X;
		FinalCopy.M[1][0]=XPlane.Y;
		FinalCopy.M[2][0]=XPlane.Z;
		FinalCopy.M[0][1]=YPlane.X;
		FinalCopy.M[1][1]=YPlane.Y;
		FinalCopy.M[2][1]=YPlane.Z;
		FinalCopy.M[0][2]=ZPlane.X;
		FinalCopy.M[1][2]=ZPlane.Y;
		FinalCopy.M[2][2]=ZPlane.Z;
		
		FinalCopy.M[3][0] = SpaceBaseRef.Origin.X;
		FinalCopy.M[3][1] = SpaceBaseRef.Origin.Y;
		FinalCopy.M[3][2] = SpaceBaseRef.Origin.Z;
		FinalCopy.M[3][3] = 0.f;
		FinalCopy.M[3][0] += ( SpaceBaseRef.XAxis | SpaceCopy.Origin );
		FinalCopy.M[3][1] += ( SpaceBaseRef.YAxis | SpaceCopy.Origin );
		FinalCopy.M[3][2] += ( SpaceBaseRef.ZAxis | SpaceCopy.Origin );

		// "PivotTransform" - works as:
		//  Coords.Origin + FVector( *this | Coords.XAxis, *this | Coords.YAxis, *this | Coords.ZAxis );
	}
	


	// Final multi-bone vertex deformation. Ordering: vertices and normals interleaved.
	TArray <FPlane> OutVerts;
	OutVerts.Add(VertexNum*2+1);
	FPlane* OutVertsAligned = (FPlane*)( (DWORD) &(OutVerts(2)) & (DWORD) 0xFFFFFFF0); // Alignment hack - 16-byte aligned...
	//
	// Skinning.
	//
	for( INT m=0; m< Mesh->MultiBlends.Num(); m++ )
	{
		if( m==0 ) // All single-influence vertices.
		{
			_WORD* PointsIdx = &(Mesh->MultiBlends(m).PointIndices(0));
			INT    PointNum  = Mesh->MultiBlends(m).PointIndices.Num();
			VBoneInfluence* WeightStruc = &Mesh->Weights(Mesh->MultiBlends(m).WeightBase);

			for( INT v=0; v<PointNum; v++) // All points with a single influence.
			{
				INT VIndex = *PointsIdx++;
				if( VIndex < VertexNum )
				{					
					// INT BoneIdx        =  Mesh->Weights(WeightIdx).BoneIndex;					
					// OutVerts  (VIndex) =  Mesh->Points (VIndex).PivotTransform(FinalTrafos(BoneIdx));					
					// OutNormals(VIndex) =  Mesh->Normals(VIndex).PivotTransform(FinalTrafos(BoneIdx)) - OutVerts(VIndex);
					// WeightIdx++;

					FMatrix* MatSSE = &( FinalMatrixStart[ WeightStruc->BoneIndex ] );										
					__declspec(align(16)) FVector VectSSEIn = Mesh->Points (VIndex);  //#DEBUG - convert to nonaligned SSE loads ?
					__declspec(align(16)) FVector NormSSEIn = Mesh->Normals(VIndex);
			
					// Note: don't us EBX, EBP.
					__asm
					{//|regs|Vert|Norm											
							movaps xmm0,VectSSEIn 	  //
								movaps xmm4,NormSSEIn //						
						mov ecx, MatSSE     // Matrix address
							movaps xmm1,xmm0		  //						
								movaps xmm5,xmm4	  //
							movaps xmm2,xmm0		  //													
								movaps xmm6,xmm4   //						 

							shufps xmm0,xmm2,0x00  // expand all 0th members to xmm0
							shufps xmm1,xmm2,0x55  // expand all 1st members to xmm1						
							shufps xmm2,xmm2,0xAA  // expand all 2nd members to xmm2																		

								shufps xmm4,xmm6,0x00  //
							mulps  xmm0,[ecx]    // xmm4 //  result in xmm0: FinalMatrix.XPlane X,Y,Z times input  XXX 										    
								shufps xmm5,xmm6,0x55  // 							
							mulps  xmm1,[ecx+16] // xmm5 //  result in xmm1: FinalMatrix.YPlane X,Y,Z times input  YYY
								shufps xmm6,xmm6,0xAA  //												
							mulps  xmm2,[ecx+32] // xmm6 //  result in xmm20: FinalMatrix.ZPlane X,Y,Z times input ZZZ												

								mulps  xmm4,[ecx] //xmm4 //	
								mulps  xmm5,[ecx+16] //xmm5 //
								mulps  xmm6,[ecx+32] //xmm6 //
											
							addps xmm0,xmm1 //  																			
						mov esi,OutVertsAligned  // Output address
								addps  xmm4,xmm5 											
							addps xmm0,xmm2 //
						mov eax, VIndex				
							addps xmm0,[ecx+48]// xmm7 // First float holds: X* Xplane.X+ Y * Yplane.X + Z * ZPlane.X => ik wil: Xaxis.X*X + Xaxis.Y*Y + XAxis.Z*Z etc							
								addps  xmm4,xmm6 //													
						shl eax,5 // *32 - 4 dwords per vector/ 4dwords per normal.
								addps  xmm4,[ecx+48] 					
							movaps xmm7,xmm0 // copy to subtract from normal later								
								subps  xmm4, xmm7    // minus VectSSEOut -> normal was calculated with a displaced vertex.																								
							movaps [esi+eax],xmm0																									
								movaps [esi+eax+16],xmm4
					}
					WeightStruc++;
				}
				else break; // Early out
			}
		}
		//
		// Todo - special-case for 2 influences ?
		//
		else if (m>0) // Multiple weights. For speed, inner loop can be written out for specific cases (m=1,2,3) - or just keep the vert/norm in xmm registers.
		{
			_WORD* PointsIdx = &(Mesh->MultiBlends(m).PointIndices(0));
			INT PointNum  = Mesh->MultiBlends(m).PointIndices.Num();
			VBoneInfluence* WeightStruc = &Mesh->Weights(Mesh->MultiBlends(m).WeightBase);

			for( INT v=0; v<PointNum; v++)
			{					
				INT VIndex = *PointsIdx++;
				if( VIndex < VertexNum ) // This particular VIndex repeated m times..
				{
					__declspec(align(16)) FVector OutVert = FVector(0.f,0.f,0.f);
					__declspec(align(16)) FVector OutNorm = FVector(0.f,0.f,0.f);
					__declspec(align(16)) FVector VectSSEIn = Mesh->Points (VIndex);  //#DEBUG - convert to nonaligned SSE loads ?
					__declspec(align(16)) FVector NormSSEIn = Mesh->Normals(VIndex);		
					
					for( INT n=0; n<=m; n++) // 2,3 or more influences.
					{
						//INT BoneIdx  = Mesh->Weights(WeightIdx).BoneIndex;
						//FLOAT Weight = (FLOAT) Mesh->Weights(WeightIdx).BoneWeight*( 1.0f/65535.f );
						//OutVert  += Weight * Mesh->Points(VIndex).PivotTransform(FinalTrafos(BoneIdx));
						//OutNorm  += Weight * Mesh->Normals(VIndex).PivotTransform(FinalTrafos(BoneIdx));
						//WeightIdx++;					

						FLOAT  Weight = (1.0f/65535.f)*(FLOAT) WeightStruc->BoneWeight;
						FMatrix* MatSSE = &( FinalMatrixStart[ WeightStruc->BoneIndex ] );					
						// Note: don't us EBX, EBP.
						__asm
						{//|regs|Vert|Norm											

								movaps xmm0,VectSSEIn 	  //
									movaps xmm4,NormSSEIn //						
							mov ecx, MatSSE     // Matrix address
								movaps xmm1,xmm0		  //						
									movaps xmm5,xmm4	  //
								movaps xmm2,xmm0		  //													
									movaps xmm6,xmm4   //						 

								shufps xmm0,xmm2,0x00  // expand all 0th members to xmm0
								shufps xmm1,xmm2,0x55  // expand all 1st members to xmm1						
								shufps xmm2,xmm2,0xAA  // expand all 2nd members to xmm2																		

									shufps xmm4,xmm6,0x00  //
								mulps  xmm0,[ecx]    // xmm4 //  result in xmm0: FinalMatrix.XPlane X,Y,Z times input  XXX 										    
									shufps xmm5,xmm6,0x55  // 							
								mulps  xmm1,[ecx+16] // xmm5 //  result in xmm1: FinalMatrix.YPlane X,Y,Z times input  YYY
									shufps xmm6,xmm6,0xAA  //												
								mulps  xmm2,[ecx+32] // xmm6 //  result in xmm20: FinalMatrix.ZPlane X,Y,Z times input ZZZ												

									mulps  xmm4,[ecx] //xmm4 //	
							movss  xmm3,Weight  // Single float
									mulps  xmm5,[ecx+16] //xmm5 //
							shufps xmm3,xmm3,0x00    // Weight - expand 0th member 4 times into xmm4												
									mulps  xmm6,[ecx+32] //xmm6 //
												
								addps xmm0,xmm1 //  																			
									addps  xmm4,xmm5 											
								addps xmm0,xmm2 //
								addps xmm0,[ecx+48]// xmm7 // First float holds: X* Xplane.X+ Y * Yplane.X + Z * ZPlane.X => ik wil: Xaxis.X*X + Xaxis.Y*Y + XAxis.Z*Z etc							
									
									addps  xmm4,xmm6 //						
								mulps xmm0,xmm3    // weight
									addps  xmm4,[ecx+48] 					
								movaps xmm7,xmm0 // copy to subtract from normal later													
									mulps  xmm4, xmm3    // mul by weights..

									subps  xmm4, xmm7    // minus VectSSEOut -> normal was calculated with a displaced vertex.																		
								addps xmm0, OutVert
									addps  xmm4,OutNorm
								movaps OutVert,xmm0
									movaps OutNorm,xmm4									
						}
						WeightStruc++; 
					} // repeat m+1 times.
					OutVertsAligned[VIndex*2  ] = OutVert;
					OutVertsAligned[VIndex*2+1] = OutNorm;					
				}//valid LOD.
				else break; // Early out
			}// all with M+1 influences.
		}//all with M>0.
	}

	unclock(Cycles);
	GStats.DWORDStats( GEngineStats.STATS_Mesh_SkinCycles ) += Cycles;

	//
	// Update the vertex buffer with the results.
	//
	if( TaskFlag == GF_RawVerts )  
	{
		// Called from UnStaticMesh - only 3d FVectors requested. Oblivious to sections and vertex buffers.
		for( INT v=0; v<OutVerts.Num(); v++)
		{				
			*ResultVerts = OutVertsAligned[v*2];			
			*(BYTE**)&ResultVerts += Size;
		}
	}
	else		
	{	// Duplicate vertices and normals into their vertex stream locations, per material section.

		// Full-LOD special case:
		if( VertexNum == Mesh->Points.Num() )
		{
			for( INT s=0; s<Mesh->SmoothSections.Num();s++)
			{				
				FVector* StreamPtr = &(Mesh->SmoothSections(s).VertexStream.Vertices(0).Position);
				INT WedgeBase = Mesh->SmoothSections(s).MinIndex;			
				INT VertCount = Mesh->SmoothSections(s).VertexStream.Vertices.Num();								
				FMeshWedge*  IVertPtr = &(Mesh->Wedges(WedgeBase));
				for( INT v=0; v<VertCount; v++)
				{															
					INT Index = IVertPtr->iVertex;
					StreamPtr[0] = OutVertsAligned[Index*2+0];
					StreamPtr[1] = OutVertsAligned[Index*2+1];
					IVertPtr++;
					*(BYTE**)&StreamPtr += sizeof( FAnimMeshVertex );							
				}				
			}
		}
		else
		{
		// LOD-aware copy.
			for( INT s=0; s<Mesh->SmoothSections.Num();s++)
			{				
				FVector* StreamPtr = &(Mesh->SmoothSections(s).VertexStream.Vertices(0).Position);
				INT WedgeBase = Mesh->SmoothSections(s).MinIndex;				
				INT VertCount = Mesh->SmoothSections(s).VertexStream.Vertices.Num();
				FMeshWedge*  IVertPtr = &(Mesh->Wedges(WedgeBase));				
				for( INT v=0; v<VertCount; v++)
				{		
					INT Index = IVertPtr->iVertex;
					if( Index < VertexNum ) //LOD check
					{							
						StreamPtr[0] = OutVertsAligned[Index*2+0];
						StreamPtr[1] = OutVertsAligned[Index*2+1];						
						IVertPtr++;
						*(BYTE**)&StreamPtr += sizeof( FAnimMeshVertex );
					}
					else break;
				}				
			}
		}
	}	

	unguard;
}
#endif

*/

/*-----------------------------------------------------------------------------
	USkeletalMesh animation interface.
-----------------------------------------------------------------------------*/

struct Twitch
{
	FQuat   Rot;
	FVector Pos;
	INT     Bone;
	INT     Channel;
	DWORD   Flags;
};

struct Bend
{
	FCoords Coords;	
	INT     Bone;
	INT     Channel;
	DWORD   Flags;
	FLOAT   Alpha;
};

enum TwitchFlags
{
	TWITCH_Normal = 0,
	TWITCH_Global = 1,
};
enum BendFlags
{
	PH_Blend = 0,
	PH_Tween = 1,
};

// Enumeration for finding name.
enum BBoneWants
{	
	BBONE_RefPose    = 0,		// Bone wants to be initialized from the reference skeletal pose.
	BBONE_Normal     = 1,		// Default - properly assigned with rotation/translation.
	BBONE_CachedPose = 2,		// Bone wants to be initialized from cached _previous_ pose
};


// Return vertex stream size of currently active LOD model.
INT USkeletalMeshInstance::ActiveVertStreamSize()
{
	guardSlow(USkeletalMeshInstance::ActiveVertStreamSize);
	return( ((USkeletalMesh*)GetMesh())->LODModels(CurrentLODLevel).SmoothStreamWedges );
	unguardSlow;
}

//Callback from GetStreamData to transform and copy skin vertices; after GetFrame has been called.
void USkeletalMeshInstance::MeshSkinVertsCallback( void* Dest )
{	
	guardSlow( MeshSkinVertsCallback );

	INT Dummy = 0;
	ComputeSkinVerts( (USkeletalMesh*)GetMesh(), this, Dest, 0, Dummy);

	unguardSlow;
}


// Transform Normal and vertex simultaneously with the same matrix.
FORCEINLINE void TransformSkinnedVertex( FCoords& Bone, FSkinPoint* Vertex, FVector& VertexOut, FVector& NormalOut )
{
	// Allows the compiler to combine the matrix row loads.		
	FVector TempNorm;
	TempNorm.X = ((INT)Vertex->Normal.X - 511);
	TempNorm.Y = ((INT)Vertex->Normal.Y - 511);				
	TempNorm.Z = ((INT)Vertex->Normal.Z - 511);
	VertexOut.X = (Vertex->Point | Bone.XAxis) + Bone.Origin.X;			
	NormalOut.X = (TempNorm | Bone.XAxis);		
	VertexOut.Y = (Vertex->Point | Bone.YAxis) + Bone.Origin.Y;	
	NormalOut.Y = (TempNorm | Bone.YAxis);	
	VertexOut.Z = (Vertex->Point | Bone.ZAxis) + Bone.Origin.Z;
	NormalOut.Z = (TempNorm | Bone.ZAxis);	
}

FORCEINLINE FVector TransformPackedNormal( FMeshNorm& Norm, FCoords& Coords )
{	
	FVector NewNorm( (INT)Norm.X -511, (INT)Norm.Y-511, (INT)Norm.Z-511 );  // ANY other conversion is slower...
	return FVector(	NewNorm | Coords.XAxis, NewNorm | Coords.YAxis, NewNorm | Coords.ZAxis );		
}

// Bones: assumed premultiplied with 6 ; *8 = 48 = FCoords size.
#define BONEMATRIX(b) ( *(FCoords*) ( *(BYTE**)&BoneBase + ((b)*8) )  ) 
// Weight: when converting from integers, problems with unnecessary Quadword loading by compiler ??!
#define CREATEWEIGHT(w)  ( ((FLOAT)(1.f/(65535.f * 4096.0f))) * ((INT)(w) & (INT)0x0FFFFFFF) )  // Ignore the lower bits; does the >>12 shift in the fp factor.

//
// Local function to compute the smooth skinned mesh vertex positions when rendering, using bones set by GetFrame.
//
// Get a single, complete LOD level (MInst->CurrentLODIdx) to the vertex buffer.
//
void ComputeSkinVerts( USkeletalMesh* Mesh, USkeletalMeshInstance* MInst, void* Destination,INT Size, INT& LODRequest )
{
	guardSlow(ComputeSkinVerts);
#endif
	DWORD Cycles=0; clock(Cycles);

#if U2_RETAIL
	INT VertexNum = Min( LODRequest, Mesh->Points.Num() );
#else
	TArray<FLOAT> Duplicates; // Temp buffer for all 3d points to be copied into multiple vertices.
#endif

	// Prepare transforms to deform skin vertices directly from reference pose.
	TArray<FCoords> FinalTrafos;
#if !U2_RETAIL
	FStaticLODModel* LODModel = &Mesh->LODModels( MInst->CurrentLODLevel );	 // Draw this particular level...
#endif
	FinalTrafos.Add( MInst->SpaceBases.Num() );
#if !U2_RETAIL
	Duplicates.Add( LODModel->DupVertCount * 2 * 3 ); // Duplicates-buffer - for vertices that need to be expanded into multiple 'wedges' (vertices with different UV's)
#endif
	for( INT s=0; s<MInst->SpaceBases.Num(); s++ )
	{
		// Perform the transform recombine that effectively accomplishes: NewCopy = MInst->SpaceBases(s).ApplyPivot(Mesh->RefBases(s).PivotInverse());
		FCoords& SpaceBaseRef = MInst->SpaceBases(s);
		FCoords& SpaceCopy    = Mesh->RefBasesInverse(s);
		FCoords& FinalCopy    = FinalTrafos(s);
		FinalCopy.Origin = SpaceBaseRef.Origin;
		FinalCopy.Origin.X += ( SpaceBaseRef.XAxis | SpaceCopy.Origin );
		FinalCopy.Origin.Y += ( SpaceBaseRef.YAxis | SpaceCopy.Origin );
		FinalCopy.Origin.Z += ( SpaceBaseRef.ZAxis | SpaceCopy.Origin );
		FinalCopy.XAxis = SpaceCopy.XAxis * SpaceBaseRef.XAxis.X + SpaceCopy.YAxis * SpaceBaseRef.XAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.XAxis.Z;
		FinalCopy.YAxis = SpaceCopy.XAxis * SpaceBaseRef.YAxis.X + SpaceCopy.YAxis * SpaceBaseRef.YAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.YAxis.Z;
		FinalCopy.ZAxis = SpaceCopy.XAxis * SpaceBaseRef.ZAxis.X + SpaceCopy.YAxis * SpaceBaseRef.ZAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.ZAxis.Z;
	}

	// Per point: its position and its normal.
#if U2_RETAIL
	TArray<FVector> Duplicates;
	Duplicates.Add( VertexNum*2 );

	for( INT Group=0; Group<Mesh->MultiBlends.Num(); Group++ )
#else
	FVector*	StreamPtr		= (FVector*)Destination;		
	FCoords*	BoneBase		= &FinalTrafos(0);
	FSkinPoint* SkinVertPtr		= &(LODModel->SmoothVerts(0));
	DWORD*		InStream		= &(LODModel->SkinningStream(0)); 	
	FVector*    DupDestination	= (FVector*)&Duplicates(0);
	DWORD		InDW = *InStream;	

	while( InDW < 0xFFFFFFFF ) // End marker...
#endif
	{
#if U2_RETAIL
		if( Group == 0 )
#else
		if(!( InDW & (DWORD)0xF0000000)) // No marker- default transform.
#endif
		{
			// One influence.
#if U2_RETAIL
			_WORD* PointIndex  = &Mesh->MultiBlends(0).PointIndices(0);
			INT    NumPoints   = Mesh->MultiBlends(0).PointIndices.Num();
			INT    WeightIndex = Mesh->MultiBlends(0).WeightBase;
			for( INT i=0; i<NumPoints; i++ )
#else
			FCoords& Bone = BONEMATRIX(InDW & 0x0FFF);
			//StreamPtr[0] = SkinVertPtr->Point.PivotTransform( Bone ); // Does the compiler catch this though ???
			//StreamPtr[1] = TransformPackedNormal( SkinVertPtr->Normal, Bone );			
			FVector TempNorm;			
			TempNorm.X = ((INT)SkinVertPtr->Normal.X - 511);			
			StreamPtr[0].X  = (SkinVertPtr->Point | Bone.XAxis) + Bone.Origin.X;																		
			TempNorm.Y = ((INT)SkinVertPtr->Normal.Y - 511);
			StreamPtr[0].Y  = (SkinVertPtr->Point | Bone.YAxis) + Bone.Origin.Y;															
			TempNorm.Z = ((INT)SkinVertPtr->Normal.Z - 511);
			StreamPtr[0].Z  = (SkinVertPtr->Point | Bone.ZAxis) + Bone.Origin.Z;												
			StreamPtr[1].X  = (TempNorm | Bone.XAxis);
			StreamPtr[1].Y  = (TempNorm | Bone.YAxis);
			StreamPtr[1].Z  = (TempNorm | Bone.ZAxis);			
			SkinVertPtr++; // Advance vertex.
			
			((FLOAT*)StreamPtr)[6] = ((FLOAT*)InStream)[1]; // U texture coordinate.
			((FLOAT*)StreamPtr)[7] = ((FLOAT*)InStream)[2]; // V texture coordinate.
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex); // Advance Output stream pointer.
			InStream += 3; // Advance input stream pointer.				
		}
		else 		
		if( InDW >= (DWORD)0xF0000000 ) // Copy from duplicates buffer.
#endif
			{
#if U2_RETAIL
				INT Point = *PointIndex++;
				if( Point >= VertexNum )
					break;
				FCoords& Bone   = FinalTrafos( Mesh->Weights(WeightIndex).BoneIndex );
				FVector  NewPos = Mesh->Points(Point).PivotTransform( Bone );
				FVector  NewEnd = Mesh->NormalPoints(Point).PivotTransform( Bone );
				Duplicates(Point*2)   = NewPos;
				Duplicates(Point*2+1) = NewEnd - NewPos;
				WeightIndex++;
#else
			INT DupIndex = InDW & 0x0FFFFFFF;
			StreamPtr[0] = *(FVector*)&(Duplicates( DupIndex   ));
			StreamPtr[1] = *(FVector*)&(Duplicates( DupIndex+3 ));
			((FLOAT*)StreamPtr)[6] = ((FLOAT*)InStream)[1];  // U texture coordinate.
			((FLOAT*)StreamPtr)[7] = ((FLOAT*)InStream)[2];  // V texture coordinate.						
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex);  // Advance output stream pointer.
			InStream += 3;   // Advance input stream pointer.			
#endif
			}
#if !U2_RETAIL
		else
		if(!(InDW & (DWORD)0xE0000000)) // 2 influences special case.
		{
			DWORD InDW2 = ((DWORD*)InStream)[1];
			FLOAT Weight1  = CREATEWEIGHT(InDW);
			FLOAT Weight2  = CREATEWEIGHT(InDW2);			
			FCoords& Bone1 = BONEMATRIX(InDW & 0x0FFF);
			FCoords& Bone2 = BONEMATRIX(InDW2 & 0x0FFF);
			//FVector NewVertex = Weight1 * SkinVertPtr->Point.PivotTransform( Bone1 );
			//FVector NewNormal = Weight1 * TransformPackedNormal( SkinVertPtr->Normal, Bone1 );						
			//StreamPtr[0] = NewVertex + Weight2 * SkinVertPtr->Point.PivotTransform( Bone2 ); 
			//StreamPtr[1] = NewNormal + Weight2 * TransformPackedNormal( SkinVertPtr->Normal, Bone2 ); 			 

			FVector TempNorm;
			TempNorm.X = ((INT)SkinVertPtr->Normal.X - 511);
			TempNorm.Y = ((INT)SkinVertPtr->Normal.Y - 511);
			TempNorm.Z = ((INT)SkinVertPtr->Normal.Z - 511);
			FVector NewVertex;
			FVector NewNormal;			
			NewVertex.X  = Weight1*((Bone1.XAxis | SkinVertPtr->Point) + Bone1.Origin.X);
			NewVertex.Y  = Weight1*((Bone1.YAxis | SkinVertPtr->Point) + Bone1.Origin.Y);
			NewVertex.Z  = Weight1*((Bone1.ZAxis | SkinVertPtr->Point) + Bone1.Origin.Z);														
			NewNormal.X  = Weight1*(TempNorm | Bone1.XAxis);
			NewNormal.Y  = Weight1*(TempNorm | Bone1.YAxis);
			NewNormal.Z  = Weight1*(TempNorm | Bone1.ZAxis);											
			StreamPtr[0].X = NewVertex.X + Weight2*((SkinVertPtr->Point | Bone2.XAxis) + Bone2.Origin.X);
			StreamPtr[0].Y = NewVertex.Y + Weight2*((SkinVertPtr->Point | Bone2.YAxis) + Bone2.Origin.Y);
			StreamPtr[0].Z = NewVertex.Z + Weight2*((SkinVertPtr->Point | Bone2.ZAxis) + Bone2.Origin.Z);
			StreamPtr[1].X = NewNormal.X + Weight2*(TempNorm | Bone2.XAxis);
			StreamPtr[1].Y = NewNormal.Y + Weight2*(TempNorm | Bone2.YAxis);
			StreamPtr[1].Z = NewNormal.Z + Weight2*(TempNorm | Bone2.ZAxis);			
			SkinVertPtr++; // Advance vertex.
									
			((FLOAT*)StreamPtr)[6] = ((FLOAT*)InStream)[2]; // U texture coordinate.
			((FLOAT*)StreamPtr)[7] = ((FLOAT*)InStream)[3]; // V texture coordinate.						
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex); // Advance Output stream pointer.
			InStream += 4;	
#endif
		}
#if U2_RETAIL
		else if( Group == 1 )
#else
		else // Single-influence+storage case.
		if(( InDW & (DWORD)0xF0000000) == 0x80000000 ) // default transform.
#endif
		{
			// Two influences.
#if U2_RETAIL
			_WORD*          PointIndex = &Mesh->MultiBlends(1).PointIndices(0);
			INT             NumPoints  = Mesh->MultiBlends(1).PointIndices.Num();
			VBoneInfluence* Weight     = &Mesh->Weights( Mesh->MultiBlends(1).WeightBase );
			for( INT i=0; i<NumPoints; i++ )
#else
			FCoords& Bone = BONEMATRIX(InDW & 0x0FFF);
			//StreamPtr[0] = DupDestination[0] = SkinVertPtr->Point.PivotTransform(Bone); // Does the compiler catch this though ???
			//StreamPtr[1] = DupDestination[1] = TransformPackedNormal( SkinVertPtr->Normal, Bone); 									
			FVector TempNorm;						
			TempNorm.X = ((INT)SkinVertPtr->Normal.X - 511);
			TempNorm.Y = ((INT)SkinVertPtr->Normal.Y - 511);				
			TempNorm.Z = ((INT)SkinVertPtr->Normal.Z - 511);
			StreamPtr[0].X = DupDestination[0].X = (SkinVertPtr->Point | Bone.XAxis) + Bone.Origin.X;						
			StreamPtr[0].Y = DupDestination[0].Y = (SkinVertPtr->Point | Bone.YAxis) + Bone.Origin.Y;				
			StreamPtr[0].Z = DupDestination[0].Z = (SkinVertPtr->Point | Bone.ZAxis) + Bone.Origin.Z;
			StreamPtr[1].X = DupDestination[1].X = (TempNorm | Bone.XAxis);		
			StreamPtr[1].Y = DupDestination[1].Y = (TempNorm | Bone.YAxis);	
			StreamPtr[1].Z = DupDestination[1].Z = (TempNorm | Bone.ZAxis);	
			DupDestination+=2;			
			SkinVertPtr++; // Advance vertex.								

			((FLOAT*)StreamPtr)[6] = ((FLOAT*)InStream)[1]; // U texture coordinate.
			((FLOAT*)StreamPtr)[7] = ((FLOAT*)InStream)[2]; // V texture coordinate.									
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex);   // Advance Output stream pointer.
			InStream += 3; // Advance input stream pointer.				
		}
		else // 2-influences-and-storage case.
		if( (InDW & (DWORD)0xF0000000) == 0x90000000 ) // 2 influences special case.
#endif
			{
#if U2_RETAIL
				INT Point = *PointIndex++;
				if( Point >= VertexNum )
					break;
				FLOAT    Weight1 = Weight[0].BoneWeight * (1.f/65535.f);
				FVector& Pos     = Duplicates(Point*2);
				FVector& Normal  = Duplicates(Point*2+1);
				Pos    = Mesh->Points(Point).PivotTransform( FinalTrafos(Weight[0].BoneIndex) ) * Weight1;
				Normal = Mesh->NormalPoints(Point).PivotTransform( FinalTrafos(Weight[0].BoneIndex) ) * Weight1;
				FLOAT Weight2 = Weight[1].BoneWeight * (1.f/65535.f);
				Weight += 2;
				Pos    += Mesh->Points(Point).PivotTransform( FinalTrafos(Weight[-1].BoneIndex) ) * Weight2;
				FVector End2 = Mesh->NormalPoints(Point).PivotTransform( FinalTrafos(Weight[-1].BoneIndex) );
				Normal.X += Weight2 * End2.X - Pos.X;
				Normal.Y += Weight2 * End2.Y - Pos.Y;
				Normal.Z += Weight2 * End2.Z - Pos.Z;
#else
			DWORD InDW2 = ((DWORD*)InStream)[1];
			FCoords& Bone1 = BONEMATRIX(InDW  & 0x0FFF);
			FCoords& Bone2 = BONEMATRIX(InDW2 & 0x0FFF);
			FLOAT Weight1  = CREATEWEIGHT(InDW);
			FLOAT Weight2  = CREATEWEIGHT(InDW2);
			//FVector NewVertex = Weight1 * SkinVertPtr->Point.PivotTransform( Bone1 );
			//FVector NewNormal = Weight1 * TransformPackedNormal( SkinVertPtr->Normal, Bone1 );
			//StreamPtr[0] = DupDestination[0] = NewVertex + Weight2 * SkinVertPtr->Point.PivotTransform( Bone2 ); 
			//StreamPtr[1] = DupDestination[1] = NewNormal + Weight2 * TransformPackedNormal( SkinVertPtr->Normal, Bone2 ); 

			FVector TempNorm;			
			TempNorm.X = ((INT)SkinVertPtr->Normal.X - 511);						
			TempNorm.Y = ((INT)SkinVertPtr->Normal.Y - 511);				
			TempNorm.Z = ((INT)SkinVertPtr->Normal.Z - 511);
			FVector NewVertex;
			FVector NewNormal;			
			NewVertex.X  = Weight1*((SkinVertPtr->Point | Bone1.XAxis) + Bone1.Origin.X);												
			NewVertex.Y  = Weight1*((SkinVertPtr->Point | Bone1.YAxis) + Bone1.Origin.Y);												
			NewVertex.Z  = Weight1*((SkinVertPtr->Point | Bone1.ZAxis) + Bone1.Origin.Z);															
			NewNormal.Z  = Weight1*(TempNorm | Bone1.ZAxis);	
			NewNormal.X  = Weight1*(TempNorm | Bone1.XAxis);
			NewNormal.Y  = Weight1*(TempNorm | Bone1.YAxis);				
			StreamPtr[0].X = DupDestination[0].X = NewVertex.X + Weight2*((SkinVertPtr->Point | Bone2.XAxis) + Bone2.Origin.X);
			StreamPtr[0].Y = DupDestination[0].Y = NewVertex.Y + Weight2*((SkinVertPtr->Point | Bone2.YAxis) + Bone2.Origin.Y);
			StreamPtr[0].Z = DupDestination[0].Z = NewVertex.Z + Weight2*((SkinVertPtr->Point | Bone2.ZAxis) + Bone2.Origin.Z);
			StreamPtr[1].X = DupDestination[1].X = NewNormal.X + Weight2*(TempNorm | Bone2.XAxis);
			StreamPtr[1].Y = DupDestination[1].Y = NewNormal.Y + Weight2*(TempNorm | Bone2.YAxis);
			StreamPtr[1].Z = DupDestination[1].Z = NewNormal.Z + Weight2*(TempNorm | Bone2.ZAxis);
			DupDestination+=2;
			SkinVertPtr++; // Advance vertex.									

			((FLOAT*)StreamPtr)[6] = ((FLOAT*)InStream)[2]; // U texture coordinate.
			((FLOAT*)StreamPtr)[7] = ((FLOAT*)InStream)[3]; // V texture coordinate.						
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex); // Advance Output stream pointer.
			InStream += 4;	
#endif
			}
#if !U2_RETAIL
		else 
		if( (InDW & (DWORD)0x70000000) > 0x10000000 ) // 3-8 influences queued up in the DWORD stream - with OR without storage.
		{	
			INT InfluenceCount = ( (InDW & 0x70000000) >> (32-4)) + 1;				
			FCoords& Bone = BONEMATRIX(InDW & 0x0FFF);
			FLOAT Weight  = CREATEWEIGHT(InDW);
			//FVector NewVertex = Weight * SkinVertPtr->Point.PivotTransform( Bone );
			//FVector NewNormal = Weight * TransformPackedNormal( SkinVertPtr->Normal, Bone );
			FVector TempNorm;			
			TempNorm.X = ((INT)SkinVertPtr->Normal.X - 511);						
			TempNorm.Y = ((INT)SkinVertPtr->Normal.Y - 511);				
			TempNorm.Z = ((INT)SkinVertPtr->Normal.Z - 511);			
			FVector NewVertex;
			FVector NewNormal;
			NewNormal.X  = Weight*(TempNorm | Bone.XAxis);
			NewVertex.X  = Weight*((SkinVertPtr->Point | Bone.XAxis) + Bone.Origin.X);												
			NewNormal.Y  = Weight*(TempNorm | Bone.YAxis);	
			NewVertex.Y  = Weight*((SkinVertPtr->Point | Bone.YAxis) + Bone.Origin.Y);									
			NewNormal.Z  = Weight*(TempNorm | Bone.ZAxis);	
			NewVertex.Z  = Weight*((SkinVertPtr->Point | Bone.ZAxis) + Bone.Origin.Z);												

			
			for( INT i=1; i<InfluenceCount; i++)
			{
				DWORD InDW2 = ((DWORD*)InStream)[i];
				FCoords& Bone2 = BONEMATRIX(InDW2 & 0x0FFF);
				FLOAT Weight2  = CREATEWEIGHT(InDW2);
				//NewVertex += Weight2 * SkinVertPtr->Point.PivotTransform( Bone2 );
				//NewNormal += Weight2 * TransformPackedNormal( SkinVertPtr->Normal, Bone2 );				
				NewVertex.X  += Weight2*((SkinVertPtr->Point | Bone2.XAxis) + Bone2.Origin.X);																
				NewVertex.Y  += Weight2*((SkinVertPtr->Point | Bone2.YAxis) + Bone2.Origin.Y);													
				NewVertex.Z  += Weight2*((SkinVertPtr->Point | Bone2.ZAxis) + Bone2.Origin.Z);												
				NewNormal.X  += Weight2*(TempNorm | Bone2.XAxis);
				NewNormal.Y  += Weight2*(TempNorm | Bone2.YAxis);	
				NewNormal.Z  += Weight2*(TempNorm | Bone2.ZAxis);	
			}
			
			SkinVertPtr++; // Advance vertex.
									
			// Forward duplication requested?
			if( InDW & 0x80000000 )
			{
				StreamPtr[0] = DupDestination[0] = NewVertex;
				StreamPtr[1] = DupDestination[1] = NewNormal;
				DupDestination+=2;
#endif
		}
		else
		{
			// Group+1 influences.
#if U2_RETAIL
			_WORD*          PointIndex = &Mesh->MultiBlends(Group).PointIndices(0);
			INT             NumPoints  = Mesh->MultiBlends(Group).PointIndices.Num();
			VBoneInfluence* Weight     = &Mesh->Weights( Mesh->MultiBlends(Group).WeightBase );
			for( INT i=0; i<NumPoints; i++ )
#else
				StreamPtr[0] = NewVertex;
				StreamPtr[1] = NewNormal;
			}

			((FLOAT*)StreamPtr)[6]  = ((FLOAT*)InStream)[InfluenceCount+0]; // U texture coordinate.
			((FLOAT*)StreamPtr)[7]  = ((FLOAT*)InStream)[InfluenceCount+1]; // V texture coordinate.							
			*(BYTE**)&StreamPtr += sizeof(FAnimMeshVertex); // Advance Output stream pointer.
			InStream += InfluenceCount + 1 + 1;			
		}
		InDW = *InStream;
	}	

	unclock(Cycles);
	GStats.DWORDStats( GEngineStats.STATS_Mesh_SkinCycles ) += Cycles;

	//
	// Expensive but debugging-only render mode: read back normals, vertices 
	// and number-of-influences from this LOD's raw data.
	// Fresh every time (LOD level may even have changed)
	//
	if( MInst->bDisplayNormals )
#endif
			{
#if U2_RETAIL
				INT Point = *PointIndex++;
				if( Point >= VertexNum )
					break;
				FVector NewPos(0.f,0.f,0.f), NewEnd(0.f,0.f,0.f);
				for( INT k=0; k<=Group; k++ )
#else
		if( MInst->DebugInfluences.Num() != LODModel->SmoothVerts.Num() )
#endif
				{
#if U2_RETAIL
					FLOAT W = Weight->BoneWeight * (1.f/65535.f);
					NewPos += Mesh->Points(Point).PivotTransform( FinalTrafos(Weight->BoneIndex) ) * W;
					NewEnd += Mesh->NormalPoints(Point).PivotTransform( FinalTrafos(Weight->BoneIndex) ) * W;
					Weight++;
#else
			LODModel->Influences.Load(); 
			LODModel->Wedges.Load(); 

			MInst->DebugInfluences.Empty();
			MInst->DebugInfluences.Add( LODModel->SmoothVerts.Num() );

			// Gather influences...
			TArray<INT> TempInfs;
			TArray<INT> TempBoneIdxs;
			TempInfs.AddZeroed( LODModel->SmoothVerts.Num() );
			TempBoneIdxs.AddZeroed( LODModel->SmoothVerts.Num() );
			
            for( INT i=0; i<LODModel->Influences.Num(); i++ )
			{				
				INT VIdx = LODModel->Influences(i).VertIndex;
				TempInfs(VIdx)++;
				if( TempBoneIdxs(VIdx) == 0)
				{
					// First encountered bone index is the main index.
					TempBoneIdxs(VIdx) = LODModel->Influences(i).BoneIndex + 1;
#endif
				}
#if U2_RETAIL
				Duplicates(Point*2)   = NewPos;
				Duplicates(Point*2+1) = NewEnd - NewPos;
#else
			}

			for( INT i=0; i< MInst->DebugInfluences.Num(); i++ )
			{
				INT VIdx = LODModel->Wedges(i).iVertex;
				if( VIdx < LODModel->SmoothVerts.Num() ) //Safeguard..
				{
					MInst->DebugInfluences(i).InfluenceCount = TempInfs(VIdx);
					MInst->DebugInfluences(i).MainBoneIndex = TempBoneIdxs(VIdx)-1;
#endif
			}
		}
	}
#if U2_RETAIL
	unclock(Cycles);
	SKEL_RENDER_STATS->Mesh_SkinCycles += Cycles;

	Cycles=0; clock(Cycles);
	if( TaskFlag == GF_RawVerts )
#else
		if( Destination )
#endif
	{
		// The points alone. (The stock loop runs over the whole buffer's count, twice the points, stepping a point
		// and its normal at a time.)
#if U2_RETAIL
		FVector* Dup = (FVector*)Duplicates.GetData();
		for( INT i=0; i<Duplicates.Num(); i++ )
#else
			for( INT i=0; i< LODModel->SmoothVerts.Num(); i++)
#endif
		{
#if U2_RETAIL
			*(FVector*)Destination = Dup[i*2];
			*(BYTE**)&Destination += Size;
		}
	}
	else
	{
		// Into each smooth section's vertex stream, wedge by wedge.
		for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
		{
			FLODMeshSection& Section = Mesh->SmoothSections(s);
			FAnimMeshVertex* Vert    = (FAnimMeshVertex*)Section.VertexStream.Vertices.GetData();
			FMeshWedge*      Wedge   = &Mesh->Wedges(Section.MinIndex);
			for( INT v=0; v<Section.VertexStream.Vertices.Num() && Wedge->iVertex<VertexNum; v++, Wedge++, Vert++ )
			{
				Vert->Position = Duplicates(Wedge->iVertex*2);
				Vert->Normal   = Duplicates(Wedge->iVertex*2+1);
#else
				MInst->DebugInfluences(i).Vertex = ((FAnimMeshVertex*)Destination)[i].Position;
				MInst->DebugInfluences(i).Normal = ((FAnimMeshVertex*)Destination)[i].Normal;
#endif
			}
		}
	}
#if U2_RETAIL
	LODRequest = VertexNum;
	unclock(Cycles);
	SKEL_RENDER_STATS->Mesh_ResultCycles += Cycles;

	// (The stock keeps the SSE variant behind a test that is always false.)
	UBOOL bSSESkinning = 0;
	if( bSSESkinning )
#else
	unguardSlow;
};

// Stat drawing
void DrawStat(UCanvas* Canvas,FColor Color,INT X,const TCHAR* Format,...)
#endif
	{
#if U2_RETAIL
		SSESkeletalSkinning( SceneNode, Mesh, MInst->SpaceBases, VertexNum, Destination, Size, TaskFlag );
		LODRequest = VertexNum;
	}
#else
	guard(DrawStat);
	TCHAR	TempStr[4096];
	GET_VARARGS(TempStr,ARRAY_COUNT(TempStr),Format,Format);
	Canvas->Color = Color;
	Canvas->CurX = X;
	Canvas->WrappedPrintf(Canvas->SmallFont,0,TempStr);
	Canvas->CurY -= 4;	
#endif
	unguard;
}

// (Stock 0x10433d70.) Poses the skeleton: per channel the bone keys (or a tween towards the sequence's first key)
// into a heap, blended into the cached rotations and positions, then the bone coordinate systems (SpaceBases, and
// a copy in CachedSpaceBases) with the scalers and controllers. Build 829's: no animation that follows its owner's pose, no
// mesh-space (bGlobalPose) blending; a channel flag (MeshAnimChannel 0x38) plays the sequence backwards.
#if U2_RETAIL
void USkeletalMeshInstance::GetFrame( AActor* Owner, FLevelSceneNode* SceneNode, FVector* ResultVerts, INT Size, INT& LODRequest, DWORD TaskFlag )
#else
FORCEINLINE FCoords UndoPivot(const FCoords& Base, const FCoords& CoordsB )
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::GetFrame);
#else
	FCoords BaseInv = Base.Transpose();
	FCoords Result;
	Result.XAxis = BaseInv.XAxis.TransformVectorByTranspose(CoordsB);
	Result.YAxis = BaseInv.YAxis.TransformVectorByTranspose(CoordsB);
	Result.ZAxis = BaseInv.ZAxis.TransformVectorByTranspose(CoordsB);		
	Result.Origin = ( Base.Origin - CoordsB.Origin ).TransformVectorByTranspose(CoordsB); // Checked: correct!	
	return Result;
}

//
// GetFrame updates the skeletal bones.
//
void USkeletalMeshInstance::GetFrame
(
	AActor*		Owner,
	FLevelSceneNode* SceneNode,
	FVector*	ResultVerts,
	INT			Size,
	INT&		LODRequest,
	DWORD       TaskFlag
)   
{
	guardSlow(USkeletalMeshInstance::GetFrame);	
	DWORD Cycles=0;clock(Cycles);
#endif

	// Ensure that always at least the base channel is allocated.
	ValidateAnimChannel(0);
#if !U2_RETAIL
	AActor*	AnimOwner = NULL;
	if ((Owner->bAnimByOwner) && (Owner->Owner != NULL))
		AnimOwner = Owner->Owner;
	else
		AnimOwner = Owner;
#endif

	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();
#if !U2_RETAIL
	// The actor's own instance keeps its own mesh, also when the actor has been given another one since.
	USkeletalMesh& OwnerMesh = ( AnimOwner->MeshInstance!=this && AnimOwner->Mesh && AnimOwner->Mesh->IsA(USkeletalMesh::StaticClass()) ) ? *(USkeletalMesh*)(AnimOwner->Mesh) : Mesh;
	USkeletalMeshInstance* OwnerInstance = AnimOwner->MeshInstance==this ? this : (USkeletalMeshInstance*) OwnerMesh.MeshGetInstance( AnimOwner );	
	UBOOL bOwnerDrivenAnim = (AnimOwner != Owner); // If true, we're animating from the Owner. 
	
	// GetFrame satisfied as long as Owner of a bAnimByOwner-mesh is up-to-date.
	FLOAT CurrentAnimFrame = OwnerInstance->Blends.Num() ? OwnerInstance->Blends(0).AnimFrame : -1.0f;
	UBOOL SamePose = ( OwnerInstance->LastGTicks == GTicks && OwnerInstance->LastAnimFrame == CurrentAnimFrame );

	// If owner driven, ensure owner's pose determination for this tick is performed first.
	if( bOwnerDrivenAnim && !SamePose )
	{
		GetFrame( AnimOwner, SceneNode,  ResultVerts, Size, LODRequest, TaskFlag );		
	}
#endif

	// Evaluate bones or root motion ?
	UBOOL bRootTrafoOnly = ( TaskFlag == GF_RootOnly );
#if U2_RETAIL
	UBOOL SamePose = ( LastGTicks == GTicks );
#else
	if( !bRootTrafoOnly ) 
	{
		LastAnimFrame = CurrentAnimFrame;
#endif
	LastGTicks = GTicks;

	// (The owner whose animation is shown in the statistics.)
#if U2_RETAIL
	AActor* AnimOwner = ( Owner->bAnimByOwner && Owner->Owner ) ? Owner->Owner : Owner;
#else
	}
#endif

	if( !CachedOrientations.Num() )
	{
#if !U2_RETAIL
		SamePose = false;
#endif
		CachedOrientations.Empty();
		CachedPositions.Empty();
		CachedOrientations.Add( Mesh.RefSkeleton.Num() );
		CachedPositions.Add( Mesh.RefSkeleton.Num() );
		for( INT Channel=0; Channel<Blends.Num(); Channel++ )
#if !U2_RETAIL
		{
#endif
			Blends(Channel).CachedFrame = 0.0f;
	}

	// Refresh the bone links of the linked animations when necessary.
#if U2_RETAIL
	while( AnimLinkups.Num() <= AnimObjects.Num() )
		AnimLinkups.AddZeroed();
	for( INT a=0; a<AnimObjects.Num(); a++ )
#else
	}	
	
	// Check whether the right amount of spacebases have been allocated yet.
	if( SpaceBases.Num() != Mesh.RefSkeleton.Num() )
#endif
	{
#if U2_RETAIL
		if( AnimObjects(a) )
		{
			if( AnimLinkups(a).Mesh != &Mesh || AnimLinkups(a).Anim != AnimObjects(a) )
			{
				LinkAnimBonesToMesh( &Mesh, AnimObjects(a), AnimLinkups(a).CachedLinks );
				AnimLinkups(a).Mesh = &Mesh;
				AnimLinkups(a).Anim = AnimObjects(a);
			}
		}
#else
		SamePose = false;
		SpaceBases.Empty();
		SpaceBases.Add( Mesh.RefSkeleton.Num() );
#endif
	}

	// Mesh->World space trafo, for bone-position retrieval functions.
	FScale SkeletalScale = FScale( Mesh.Scale * Owner->DrawScale * Owner->DrawScale3D, 0.0f, SHEER_None );
#if !U2_RETAIL
	if(bIgnoreMeshOffset)
	{
		CachedMeshTrafo = GMath.UnitCoords * (Owner->Location) * Owner->Rotation * SkeletalScale;
	}
	else
	{
#endif
	CachedMeshTrafo = GMath.UnitCoords * (Owner->Location + Owner->PrePivot) * Owner->Rotation * Mesh.RotOrigin * SkeletalScale;
	CachedMeshTrafo.Origin += Mesh.Origin;

	// Check whether spacebases are allocated yet.
#if U2_RETAIL
	if( SpaceBases.Num() == 0 )
	{
		SamePose = 0;
		SpaceBases.Add( Mesh.RefSkeleton.Num() );
		CachedSpaceBases.Add( Mesh.RefSkeleton.Num() );
#endif
	}

	// Check whether Mesh.RefBasesInverse have been allocated and precomputed yet.
	if( Mesh.RefBasesInverse.Num() == 0 )
	{
#if U2_RETAIL
		SamePose = 0;
#else
		SamePose = false;
#endif
		TArray<FCoords> RefBases;
		RefBases.Add( Mesh.RefSkeleton.Num() );
		Mesh.RefBasesInverse.Add( Mesh.RefSkeleton.Num() );
		for( INT b=0; b<Mesh.RefSkeleton.Num(); b++ )
#if U2_RETAIL
			RefBases(b) = QuatPosCoords( Mesh.RefSkeleton(b).BonePos.Orientation, Mesh.RefSkeleton(b).BonePos.Position );
		// Construct mesh-space skeletal hierarchy.
		for( INT b=1; b<SpaceBases.Num(); b++ )
			RefBases(b) = RefBases(b).ApplyPivot( RefBases(Mesh.RefSkeleton(b).ParentIndex) );
		// Precompute inverse so we can use from-refpose-skin vertices.
		for( INT b=0; b<SpaceBases.Num(); b++ )
#else
		{
			// Render the default pose.
			FQuatToFCoordsFast( Mesh.RefSkeleton(b).BonePos.Orientation, Mesh.RefSkeleton(b).BonePos.Position, RefBases(b));
			// Construct mesh-space skeletal hierarchy.
			if( b>0 )
			{
				INT Parent = Mesh.RefSkeleton(b).ParentIndex;
				RefBases(b) = RefBases(b).ApplyPivot(RefBases(Parent));
			}
#endif
			Mesh.RefBasesInverse(b) = RefBases(b).PivotInverse();
	}
#if !U2_RETAIL
	}

	//
	// Special-case anim by owner - reuses owner's SpaceBases when valid.
	//
	if( bOwnerDrivenAnim && OwnerInstance && OwnerInstance->SpaceBases.Num()  )
	{		
		if( ! &OwnerMesh ) //#SKEL
			appErrorf(TEXT("No OWNERMESH for mesh%s! "),Mesh.GetName() );

		if( (AnimLinkups.Num() != 1) || (USkeletalMesh*)AnimLinkups(0).Mesh != &OwnerMesh  )
		{
			// Empty AnimLinkups and associated bone matchings.
			for(INT a=0; a<AnimLinkups.Num(); a++)
			{
				AnimLinkups(a).CachedLinks.Empty();
			}
			AnimLinkups.Empty();
			AnimLinkups.AddZeroed();
			AnimLinkups(0).Mesh = &OwnerMesh;
			AnimLinkups(0).Anim = NULL;
			// Actualize linkups of this mesh ONLY to the mesh of the owner.			
			LinkMeshBonesToMesh( Mesh, OwnerMesh, &AnimLinkups(0) );
		}

		// Copy bone positions from owner or refpose, depending on name match.
		// if( AnimLinkups(0).CachedLinks.Num() >= Mesh.RefSkeleton.Num()) )

		if( AnimLinkups.Num() )
		{
			for( INT b=0; b< Mesh.RefSkeleton.Num(); b++)
			{
				INT bone = -1;			

				if( AnimLinkups(0).CachedLinks.Num() > b)
					bone = AnimLinkups(0).CachedLinks(b);

				if( bone >= 0 && ( OwnerInstance->SpaceBases.Num() > bone ) )
				{				
					SpaceBases(b) = OwnerInstance->SpaceBases(bone);		
				}
				else
				{
					// If no bone matches, revert to reference pose.
					SpaceBases(b) = GMath.UnitCoords;				
				}
			}

			// Early-out, we've used the owner's bone pose.
			return;
		}				
	}

	// Refresh linkups when necessary. 
	ActualizeAnimLinkups();
#endif

	if( !SamePose || GIsEditor )
	{
		// If there is no dynamically assigned animation, the mesh's default one is used.
		CurrentSkelAnim(0);

		// Orientation/position setters for arbitrary bones on the entire skeleton.
		TArray<Twitch> TrafoHeap;
#if !U2_RETAIL
		TArray<Bend>       PivotHeap;
#endif
		TArray<BYTE>   BoneFlags;
#if U2_RETAIL
		BoneFlags.AddZeroed( SpaceBases.Num() );
#else
		BoneFlags.AddZeroed( Mesh.RefSkeleton.Num());	

		// Temporary single-channel skeleton for special 'global-mesh-space' blending.
		INT CheckChannelSkelSetup = -1;
		TArray <FQuat>   ChannelSkelRot;
		TArray <FVector> ChannelSkelPos;
#endif

		//
		// Blended- and main channels.
		//
		if( Blends.Num() && !bRootTrafoOnly )
		{
			// Partial-hierarchy marker assistance.
			TArray<INT> BoneGraph;
			BoneGraph.Add( Mesh.RefSkeleton.Num() );

			for( INT Channel=0; Channel<Blends.Num(); Channel++ )
			{
				MeshAnimChannel& Blend = Blends( Channel );
#if !U2_RETAIL
				FCoords PivotJoint = GMath.UnitCoords; // Possible global joint rotation for partial blending.
#endif

				// Channel 0 is the non-blending base layer.
				FLOAT Alpha = (Channel==0) ? 1.0f : Blend.BlendAlpha;

				// Channel considered inactive if no animation object linked in or alpha == 0.
#if U2_RETAIL
				if( (Blend.MeshAnimIndex > -1) && AnimLinkups(Blend.MeshAnimIndex).CachedLinks.Num() && (Alpha > 0.0f) )
#else
				INT CachedLinksForChannel = ( (Blend.MeshAnimIndex > -1) && AnimLinkups.Num() ) ? AnimLinkups(Blend.MeshAnimIndex).CachedLinks.Num() : 0;

				if( CachedLinksForChannel && ( Alpha > 0.0f )  ) // Channel considered inactive if no animation object linked in or alpha == 0)
#endif
				{
					MeshAnimLinkup* BlendLinkup = &AnimLinkups( Blend.MeshAnimIndex );
#if !U2_RETAIL
					UMeshAnimation* SkelAnim = AnimLinkups( Blend.MeshAnimIndex ).Anim;
#endif
					UBOOL blendTweening = ( (Blend.AnimFrame < 0.0f) && CacheActive ); // Tween ?
#if U2_RETAIL
					UMeshAnimation* SkelAnim = AnimObjects( Blend.MeshAnimIndex );
					MotionChunk* BlendMove = SkelAnim->GetMovement( Blend.AnimSequence );
					FMeshAnimSeq* BlendSeq = SkelAnim->GetAnimSeq( Blend.AnimSequence );
#else
					MotionChunk* BlendMove = SkelAnim ? SkelAnim->GetMovement( Blend.AnimSequence ): NULL;
					FMeshAnimSeq* BlendSeq = SkelAnim ? SkelAnim->GetAnimSeq( Blend.AnimSequence ): NULL;
#endif

					FLOAT BlendFrameTime = 0.0f;
					if( BlendSeq )
					{
#if U2_RETAIL
						FLOAT Frame = Blend.RetailUnknown38 ? 1.0f - Blend.AnimFrame : Blend.AnimFrame;
						BlendFrameTime = Min( 1.f, Max( Frame, 0.0f ) ) * BlendMove->TrackTime;
#else
						BlendFrameTime = Min(1.f,Max( Blend.AnimFrame, 0.0f)) * BlendMove->TrackTime; 						
#endif
					}

					// See if there is anything to blend.
					if( Blend.MeshAnimIndex == -1 || (BlendMove == NULL && !blendTweening) )
					{
						// Nothing to animate.
					}
					else if( !blendTweening ) // We have animation keys to slerp between, no tweening needed.
					{
						if( BlendMove->AnimTracks.Num() )
						{
							for( INT b=0; b<Mesh.RefSkeleton.Num(); b++ )
							{
								// These need to be applied from a startbone up, only - even if some bones aren't present in the animation.
								if( Blend.StartBone == b )
									BoneGraph(b) = 1;
								else
									BoneGraph(b) = ( (b != 0) && (BoneGraph( Mesh.RefSkeleton(b).ParentIndex ) == 1) ) ? 1 : 0;

#if U2_RETAIL
								if( BoneGraph(b) && BlendLinkup->CachedLinks(b) >= 0 )
#else
								if ( BoneGraph(b) )
								{																					
									if( BlendLinkup->CachedLinks(b) < 0 ) 
									{
										// Ignore setup for all unmatched bones.
									}
									else
									{
										// Get lerped rot/pos for this move, bone, time.
										if( !Blend.bGlobalPose )
#endif
								{
									// Get lerped rot/pos for this move, bone, time.
									INT Idx = TrafoHeap.Add();
#if !U2_RETAIL
											TrafoHeap(Idx).Flags = TWITCH_Normal;
#endif
									GetTrackRotPos( BlendMove, BlendLinkup->CachedLinks(b), BlendFrameTime, TrafoHeap(Idx).Rot, TrafoHeap(Idx).Pos, this, bRootTrafoOnly );
									TrafoHeap(Idx).Channel = Channel;
									TrafoHeap(Idx).Bone    = b;
#if !U2_RETAIL
										}
										else
										{
											// Global (mesh-space) orientation override if it's the start-of-partial-hierarchy bone only.											
											// Set up the pose using only this channel, to retrieve a 'global' rotation for the pivot point.
											if( CheckChannelSkelSetup !=Channel )
											{														
												SetupChannelPose( Mesh, PivotJoint, Blend.StartBone, ChannelSkelRot, ChannelSkelPos, BlendMove, BlendLinkup, BlendFrameTime, this );
												CheckChannelSkelSetup = Channel;
											}

											// Non-rootbone partial blending.
											if( ( b>0 ) && ( Blend.StartBone == b) ) 
											{												
												// Store startbone's global (mesh-space) orientation.
												INT Idx = PivotHeap.Add();
												PivotHeap(Idx).Coords = PivotJoint;
												PivotHeap(Idx).Channel = Channel;
												PivotHeap(Idx).Bone = b;
												PivotHeap(Idx).Flags = PH_Blend;												
												PivotHeap(Idx).Alpha = Alpha;
												//debugf(TEXT("Global orientation blend - alpha: %f "),Alpha); 
											} 
											else 
											{
												// Use key from the already set-up pose for this one.
												INT Idx = TrafoHeap.Add();												
												TrafoHeap(Idx).Flags = TWITCH_Normal;
												TrafoHeap(Idx).Rot = ChannelSkelRot(BlendLinkup->CachedLinks(b));
												TrafoHeap(Idx).Pos = ChannelSkelPos(BlendLinkup->CachedLinks(b));											
												TrafoHeap(Idx).Channel = Channel;			
												TrafoHeap(Idx).Bone = b;			
											}											
										}										
									}
#endif
								}
							}
						}
					}
					else // Tweening.
					{
						if( BlendSeq == NULL )
						{
							// No sequence - render cached pose.
							if( CacheActive )
							{
								for( INT b=0; b<Mesh.RefSkeleton.Num(); b++ )
#if !U2_RETAIL
								{		
#endif
									BoneFlags(b) = BBONE_CachedPose;
#if !U2_RETAIL
								}	
#endif
							}
						}
						else
						{
							// Calculate overall tweening alpha.
#if U2_RETAIL
							FLOAT TweenAlpha = 1.0f - ( Blend.AnimFrame / Blend.CachedFrame );
							FLOAT StartFrame = -1.0f / BlendSeq->NumFrames;

							// Detect start of a tween...
							if( Blend.CachedSeq != Blend.AnimSequence || TweenAlpha < 0.0f || TweenAlpha > 1.0f )
#else
							FLOAT Alpha = 1.0f - ( Blend.AnimFrame / Blend.CachedFrame );
							FLOAT StartFrame = BlendSeq ? (-1.0f / BlendSeq->NumFrames) : 0.0f;

							// Detect start of a tween...
							if( Blend.CachedSeq!=Blend.AnimSequence || Alpha<0.0f || Alpha>1.0f)
#endif
							{
								Blend.CachedFrame = StartFrame;
#if U2_RETAIL
								TweenAlpha = 0.0f;
#else
								Alpha = 0.0f;
#endif
								Blend.CachedSeq = Blend.AnimSequence;
#if !U2_RETAIL
								Blend.TweenProgress = 0.f;
#endif
							}
							else
							{
								Blend.CachedFrame = Blend.AnimFrame;
#if !U2_RETAIL
								Blend.TweenProgress += (1.f-Blend.TweenProgress) * Alpha;
#endif
							}

							// Sequence available, tween into it.
							for( INT b=0; b<Mesh.RefSkeleton.Num(); b++ )
							{
								// These need to be applied from the startbone up, only.
								if( Blend.StartBone == b )
									BoneGraph(b) = 1;
								else
									BoneGraph(b) = ( (b != 0) && (BoneGraph( Mesh.RefSkeleton(b).ParentIndex ) == 1) ) ? 1 : 0;

								if( BoneGraph(b) )
								{
#if U2_RETAIL
									FQuat ThisQuat, PrevQuat;
									// Does this bone link up at all - if not, assumes cached position.
									if( BlendLinkup->CachedLinks(b) >= 0 )
#else
									const FQuat   *ThisQuat, *PrevQuat;
									FVector ThisPos,  PrevPos;

									// Does this bone link up at all - if not, assumes cached position.
									if( BlendLinkup->CachedLinks(b) < 0 )
#endif
									{
										// We'll just tween to the start of the track (its end when played backwards).
#if U2_RETAIL
										const AnalogTrack& Track = BlendMove->AnimTracks( BlendLinkup->CachedLinks(b) );
										FVector ThisPos;
										if( !Blend.RetailUnknown38 )
										{
											ThisQuat = Track.KeyQuat(0);
											ThisPos  = Track.KeyPos(0);
#endif
										}
										else
										{
#if U2_RETAIL
											ThisQuat = Track.KeyQuat(Track.KeyQuat.Num()-1);
											ThisPos  = Track.KeyPos(Track.KeyPos.Num()-1);
										}
										FVector PrevPos = CachedPositions(b);
										PrevQuat = CachedOrientations(b);

										AlignFQuatWith( ThisQuat, PrevQuat );
										FQuat NewQuat = RetailSlerpQuat( PrevQuat, ThisQuat, TweenAlpha );
										NewQuat.Normalize();

										FVector NewPos = PrevPos + (ThisPos - PrevPos)*TweenAlpha;
#else
										if( !Blend.bGlobalPose || (Blend.StartBone != b) || (b==0) ) // Regular tween
										{
											// We'll just tween to the start of a track.
											const AnalogTrack& Track = BlendMove->AnimTracks( BlendLinkup->CachedLinks(b) );
											ThisQuat = &(Track.KeyQuat(0));
											ThisPos  = Track.KeyPos(0);
											PrevPos  = CachedPositions(b);
											PrevQuat = &CachedOrientations(b);

										        FQuat NewQuat;
											FastSlerpNormQuat( PrevQuat, ThisQuat, Alpha, &NewQuat );  											

											FVector NewPos = PrevPos + (ThisPos - PrevPos)*Alpha;
#endif

										INT Idx = TrafoHeap.Add();
										TrafoHeap(Idx).Rot     = NewQuat;
										TrafoHeap(Idx).Pos     = NewPos;
										TrafoHeap(Idx).Channel = Channel;
										TrafoHeap(Idx).Bone    = b;
#if !U2_RETAIL
										}
										else // Special global-pivot usage.
										{	
											// if( ( b>0 ) && ( Blend.StartBone == b) && Blend.bGlobalPose )
											// Non-rootbone partial blend tween required.	
											// Note: all global-pivot code only handles rotation, not translation.
											
											// Setup the pose using only this channel, to retrieve a 'global' rotation for the pivot point.
											if( CheckChannelSkelSetup !=Channel )
											{														
												SetupChannelPose( Mesh, PivotJoint, Blend.StartBone, ChannelSkelRot, ChannelSkelPos, BlendMove, BlendLinkup, 0, this );
												CheckChannelSkelSetup = Channel;
											}

											// Store startbone's global (mesh-space) orientation.
											INT Idx = PivotHeap.Add();
											PivotHeap(Idx).Coords = PivotJoint;
											PivotHeap(Idx).Channel = Channel;
											PivotHeap(Idx).Bone = b;	
											PivotHeap(Idx).Flags = PH_Tween;										
											PivotHeap(Idx).Alpha = Blend.TweenProgress; //Alpha;
											//debugf(TEXT("Global orientation TWEEN - alpha: %f  BAF  %f Tp %f "),Alpha, Blend.AnimFrame, Blend.TweenProgress ); 
										}																				
#endif
									}
								}
							}
						}
					}
				}
				// If no animation at all for any bone: will snap into base pose by default.
			}
			BoneGraph.Empty();
		}
#if !U2_RETAIL
		Twitch *TrafoStart, *Trafo;
		TrafoStart = &TrafoHeap(0);
#endif

		//
		//  Pull everything together; including blending and retrieving the non-updated
		//  default trafos from the cached state. The TrafoHeap entries _are_ order-sensitive.
		//
		for( INT a=0; a<TrafoHeap.Num(); a++ )
		{
#if U2_RETAIL
			guard(FinalBlending);
			Twitch* Trafo = &TrafoHeap(a);
#else
			Trafo = TrafoStart++;
#endif
			INT bone    = Trafo->Bone;
#if U2_RETAIL
			INT channel = Trafo->Channel;
#else
			INT channel = ( Trafo->Channel ); 
#endif
			if( channel == 0 ) // Simply copy if it's the base channel.
			{
				CachedOrientations(bone) = Trafo->Rot;
				CachedPositions(bone)    = Trafo->Pos;
				BoneFlags(bone) = BBONE_Normal;
			}
			else
			{
				// Blending - or replacing. Any tween action has already taken place between the cached trafos and the animations.
				FLOAT KeyAlpha = Blends(channel).BlendAlpha;
				// Lead-in alpha ramping?
				if( Blends(channel).BlendInTime > 0.f )
				{
					if( Blends(channel).AnimFrame < 0.0f )
#if !U2_RETAIL
					{
#endif
						KeyAlpha = 0.0f;
#if !U2_RETAIL
					}
#endif
					else if( Blends(channel).AnimFrame < Blends(channel).BlendInTime )
#if !U2_RETAIL
					{
#endif
						KeyAlpha *= ( Blends(channel).AnimFrame / Blends(channel).BlendInTime );
#if !U2_RETAIL
					}
#endif
				}

				// May need to be initialized with reference pose before starting any blending;
				// unless the animation is being totally replaced.
				if( ((KeyAlpha < 1.0f) && (BoneFlags(bone) == BBONE_RefPose)) || bForceRefpose )
				{
					CachedOrientations(bone) = Mesh.RefSkeleton(bone).BonePos.Orientation;
					CachedPositions(bone)    = Mesh.RefSkeleton(bone).BonePos.Position;
					BoneFlags(bone) = BBONE_Normal;
				}

				if( KeyAlpha != 0.0f ) // Skip inactive blend.
				{
					if( KeyAlpha >= 1.0f )
					{
						// Take over entire pose.
						CachedOrientations(bone) = Trafo->Rot;
						CachedPositions(bone)    = Trafo->Pos;
						BoneFlags(bone) = BBONE_Normal;
					}
					else
					{
						// Blend partial animation with the main one.
#if U2_RETAIL
						FQuat Quat1 = CachedOrientations(bone);
						FQuat Quat2 = Trafo->Rot;
						AlignFQuatWith( Quat2, Quat1 );
						FQuat ThisQuat = RetailSlerpQuat( Quat1, Quat2, KeyAlpha );
						ThisQuat.Normalize();
#else
						const FQuat *Quat1 = &CachedOrientations(bone);
						const FQuat *Quat2 = &Trafo->Rot;
						
						FQuat ThisQuat;
						FastSlerpNormQuat( Quat1, Quat2, KeyAlpha, &ThisQuat );
#endif
						CachedOrientations(bone) = ThisQuat;

						FVector Pos1 = CachedPositions(bone);
						FVector Pos2 = Trafo->Pos;
#if U2_RETAIL
						CachedPositions(bone) = Pos1 + (Pos2 - Pos1)*KeyAlpha;
#else
						FVector ThisPos = Pos1 + (Pos2 - Pos1)*KeyAlpha;
						CachedPositions(bone) = ThisPos;									
#endif
					}
				}
			}
#if U2_RETAIL
			unguard;
#endif
		}
		TrafoHeap.Empty();

		// Only retrieve the root.
		if( bRootTrafoOnly )
		{
#if U2_RETAIL
			FCoords TempSpaceBase = QuatPosCoords( CachedOrientations(0), CachedPositions(0) );
#else
			FCoords TempSpaceBase = FQuaternionCoords( CachedOrientations(0));
			TempSpaceBase.Origin = CachedPositions(0);
#endif
			FCoords NewRoot = TempSpaceBase * LockedLocalTrafo;

			NewRootRaw   = TempSpaceBase;
			NewRootTrafo = NewRoot;

			RootLocation = NewRoot.Origin;
			RootRotation = NewRoot.OrthoRotation();
			bRootTrafoStale = 0;
#if !U2_RETAIL
			bRootTrafoOnly  = 0;

			unclock(Cycles);
			GStats.DWORDStats( GEngineStats.STATS_Mesh_PoseCycles ) += Cycles;
#endif
			return; // Skip the rest of the skin & skeleton setup.
		}

		// Digest bones into the spacebases.
		for( INT bone=0; bone<Mesh.RefSkeleton.Num(); bone++ )
		{
#if U2_RETAIL
			if( BoneFlags(bone) == BBONE_RefPose || bForceRefpose )
			{
				if( NoRefPose.Num() && NoRefPose(bone) )
				{
					CachedOrientations(bone) = FQuat(0, 0, 0, 1);
					CachedPositions(bone)    = FVector(0, 0, 0);
				}
				else
				{
					CachedOrientations(bone) = Mesh.RefSkeleton(bone).BonePos.Orientation;
					CachedPositions(bone)    = Mesh.RefSkeleton(bone).BonePos.Position;
				}
			}

			// Final transformation of quaternion/position to FCoords representation.
			SpaceBases(bone) = QuatPosCoords( CachedOrientations(bone), CachedPositions(bone) );

			// Locked root-motion implies total take-over, so clamp it to what it was at lock-time.
			if( bone==0 && RootMotionMode )
				SpaceBases(0).Origin = LockedRootTrafo.Origin;
#else
#ifdef WITH_KARMA
            if( BoneFlags(bone) == BBONE_RefPose || bForceRefpose )
            {
                if(NoRefPose.Num() && NoRefPose(bone))
                {
                    CachedOrientations(bone) = FQuat(0, 0, 0, 1);
                    CachedPositions(bone) = FVector(0, 0, 0);
                }
                else
                {
                    CachedOrientations(bone) = Mesh.RefSkeleton(bone).BonePos.Orientation;
                    CachedPositions(bone) = Mesh.RefSkeleton(bone).BonePos.Position;
                }
            }
#else
			if( BoneFlags(bone) == BBONE_RefPose || bForceRefpose )
			{
				CachedOrientations(bone) = Mesh.RefSkeleton(bone).BonePos.Orientation;
				CachedPositions(bone) = Mesh.RefSkeleton(bone).BonePos.Position;
			}
#endif
						
			// Final transformation of quaternion/position to FCoords representation.
			FQuatToFCoordsFast( CachedOrientations(bone),CachedPositions(bone), SpaceBases(bone));
			// SpaceBases(bone) = FQuaternionCoords( CachedOrientations(bone));
			// SpaceBases(bone).Origin = CachedPositions(bone);
			
			// Locked root-motion implies total take-over, so clamp it to what it was at lock-time.
			if( bone==0 )
			{
				if( RootMotionMode )
				{
					FCoords& Root = SpaceBases(0);
					Root.Origin = LockedRootTrafo.Origin; 
					//#Todo - rotation locking
				}		
			}
#endif
		}

		CacheActive = true;

		// Apply any active (uniform) scalers before applying the hierarchical transformation chaining.
		for( INT s=0; s<Scalers.Num(); s++ )
		{
			if( Scalers(s).Bone >= 0 )
			{
				INT Bone = Scalers(s).Bone;
				FLOAT Scale = Scalers(s).ScaleUniform;
				if( SpaceBases.Num() > Bone )
				{
					SpaceBases(Bone).XAxis *= Scale;
					SpaceBases(Bone).YAxis *= Scale;
					SpaceBases(Bone).ZAxis *= Scale;
				}
			}
		}

		// Apply any active (non-worldspace) controllers.
#if U2_RETAIL
		for( INT t=0; t<Directors.Num(); t++ )
#else
		{for(INT t=0; t<Directors.Num(); t++ )
		{
			if( Directors(t).Bone >= 0)
#endif
		{
			INT Bone = Directors(t).Bone;
#if U2_RETAIL
			if( Bone >= 0 && SpaceBases.Num() > Bone )
#else
				if( SpaceBases.Num() > Bone)
#endif
			{
				// Apply local rotation.
				if( Directors(t).TurnAlpha > 0.0f )
				{
					FCoords NewRotCoords = GMath.UnitCoords / ( Directors(t).Turn * Directors(t).TurnAlpha );
					NewRotCoords = GMath.UnitCoords * NewRotCoords;

					FVector OldOrigin = SpaceBases(Bone).Origin;
					SpaceBases(Bone) = NewRotCoords * SpaceBases(Bone).Transpose();
					SpaceBases(Bone).Origin = OldOrigin;  // Saved original translation.
				}
				// Apply local translation.
				if( Directors(t).TransAlpha > 0.0f )
				{
#if U2_RETAIL
					SpaceBases(Bone).Origin += Directors(t).TransAlpha * Directors(t).Trans;
#else
						SpaceBases(Bone).Origin += Directors(t).TransAlpha*( Directors(t).Trans );
#endif
				}
			}
		}

		//
		// Run down all transformations through the hierarchy, with the 'worldspace' direction controllers applied
		// during the chaining; each finished bone is copied to CachedSpaceBases.
		//
#if U2_RETAIL
		CachedSpaceBases(0) = SpaceBases(0);
#else
		}}
#endif
		for( INT s=1; s<SpaceBases.Num(); s++ )
		{
#if U2_RETAIL
			SpaceBases(s) = SpaceBases(s).ApplyPivot( SpaceBases(Mesh.RefSkeleton(s).ParentIndex) );
#else
			INT Parent = Mesh.RefSkeleton(s).ParentIndex;			
			SpaceBases(s) = SpaceBases(s).ApplyPivot(SpaceBases(Parent)); // CPU-costly..
			
			// 'Global' (meshspace) blend-pivot action. Assumes that only
			// rotation changes for that particular joint (position not
			// blended.)
			for(INT p=0; p<PivotHeap.Num(); p++)
			{
				if( PivotHeap(p).Bone == s )
				{					
					// Generate quaternions from Coordinate matrices, to facilitate blending at this late stage.				
					MeshAnimChannel& Blend = Blends( PivotHeap(p).Channel );												
					FLOAT KeyAlpha;
					
					if( PivotHeap(p).Flags == PH_Blend ) // Blended pivot
					{
						// Alpha (must be as used above in blending exactly...)
						KeyAlpha = Blend.BlendAlpha;
						// Lead-in alpha ramping?
						if( Blend.BlendInTime > 0.f )
						{
							if( Blend.AnimFrame < 0.0f)
							{
								KeyAlpha = 0.0f;  
							}
							else if( Blend.AnimFrame < Blend.BlendInTime )
							{
								KeyAlpha *= ( Blend.AnimFrame / Blend.BlendInTime );
							}
						}									
						//debugf(TEXT("#Pivot BLEND alpha:[%f]"),KeyAlpha); 
					}
					else // 'Tweened' pivot with stored Alpha.
					{
						// Alpha (must be as used above in blending exactly...)
						FLOAT PreAlpha = Blend.BlendAlpha;
						// Lead-in alpha ramping?
						if( Blend.BlendInTime > 0.f )
						{
							if( Blend.AnimFrame < 0.0f)
							{
								PreAlpha = 0.0f;  
							}
							else if( Blend.AnimFrame < Blend.BlendInTime )
							{
								PreAlpha *= ( Blend.AnimFrame / Blend.BlendInTime );
							}
						}									
						KeyAlpha = PivotHeap(p).Alpha * PreAlpha; 
						//debugf(TEXT("#Pivot TWEEN alpha:[%f]  pre: [%f]"), KeyAlpha, PreAlpha);
					}
					
					if( KeyAlpha > 0.0f)
					{						
						FQuat BlendPivotQuat = FCoordsQuaternion( PivotHeap(p).Coords );
						FQuat OriginalQuat   = FCoordsQuaternion( SpaceBases(s) );

						// Blend PivotQuat into Original quat, and translate back to 
						// the rotation part of the SpaceBases coordinate system...					
						FQuat ThisQuat;
						FastSlerpNormQuat( &OriginalQuat, &BlendPivotQuat, KeyAlpha, &ThisQuat ); 						

						// Ensure it is normalized also ? 
						FCoords Base = FQuaternionCoords( ThisQuat );
						Base.Origin  = SpaceBases(s).Origin;
						SpaceBases(s) = Base;
						
						// Construct the resultant local in-parent-space quaternion and store in CachedOrientations,
						// so that tweening will work correctly.												
						CachedOrientations(s) = FCoordsQuaternion( UndoPivot( SpaceBases(s),SpaceBases(Mesh.RefSkeleton(s).ParentIndex) ) );
						CachedOrientations(s).Normalize();
						//debugf(TEXT("#Spine global applied and stored - using alpha: %7.5f GTicks %i Bone: %i"),KeyAlpha,(INT)GTicks,(INT)s); 
					}
				}
			} // PivotHeap.Num()
#endif

			for( INT c=0; c<WorldSpacers.Num(); c++ )
			{
				if( WorldSpacers(c).Bone == s )
				{
					if( WorldSpacers(c).TurnAlpha > 0.0f )
					{
						FRotator Turn = WorldSpacers(c).Turn;
						FCoords NewRotCoords = GMath.UnitCoords / ( Turn * WorldSpacers(c).TurnAlpha );
						// Inverse-transform with world-to-local before application.
#if U2_RETAIL
						NewRotCoords = CachedMeshTrafo.Transpose() * NewRotCoords;
#endif
						NewRotCoords.XAxis.Normalize();
						NewRotCoords.YAxis.Normalize();
						NewRotCoords.ZAxis.Normalize();
#if !U2_RETAIL
						if( WorldSpacers(c).Flags == 0 )
						{
							// Apply the controller orientation in local mesh space, using the inverse of the local bone space transform.
							NewRotCoords = NewRotCoords * SpaceBases(s).Transpose();
						}
						else
						{
							// Apply the controller in global world space using the inverse of the mesh->world rotation (and normalize away any scaling.)
							FCoords InverseMeshTrafo = CachedMeshTrafo.Transpose();
							InverseMeshTrafo.XAxis.Normalize();
							InverseMeshTrafo.YAxis.Normalize();
							InverseMeshTrafo.ZAxis.Normalize();
							NewRotCoords = InverseMeshTrafo * NewRotCoords;
						}
#endif
						NewRotCoords.Origin = SpaceBases(s).Origin;
						SpaceBases(s) = NewRotCoords;
					}
					// Apply global translation.
					if( WorldSpacers(c).TransAlpha > 0.0f )
					{
						FVector TransVect = WorldSpacers(c).Trans;
						TransVect = TransVect.TransformVectorBy( CachedMeshTrafo.Inverse() );
						SpaceBases(s).Origin += TransVect * WorldSpacers(c).TransAlpha;
					}
				}
			}
#if U2_RETAIL
			CachedSpaceBases(s) = SpaceBases(s);
#endif
		}
	}
	// End of pose determination.

	// For debugging mode: prepare the wireframe bone line drawing data.
	if( SceneNode && SceneNode->Viewport->bShowBones )
	{
		DebugPivots.Empty();
		DebugPivots.Add( SpaceBases.Num() );
		DebugParents.Empty();
		DebugParents.Add( SpaceBases.Num() );
		for( INT s=0; s<SpaceBases.Num(); s++ )
		{
			DebugParents(s) = Mesh.RefSkeleton(s).ParentIndex;
			DebugPivots(s)  = SpaceBases(s).Origin;
		}
	}

	// For the normals display: the number of influences of each point, once.
#if U2_RETAIL
	if( SceneNode && SceneNode->Viewport->bShowNormals )
	{
		if( !DebugInfluences.Num() )
		{
			DebugInfluences.Add( Mesh.Points.Num() );
			for( INT g=0; g<Mesh.MultiBlends.Num(); g++ )
			{
				INT NumPoints = Mesh.MultiBlends(g).PointIndices.Num();
				for( INT i=0; i<NumPoints; i++ )
					DebugInfluences( Mesh.MultiBlends(g).PointIndices(i) ) = g+1;
			}
		}
	}

	// ">stat anim": a line for every channel of any animated mesh.
	if( SceneNode && SceneNode->Viewport && SceneNode->Viewport->Actor->XLevel->Engine->bShowAnimStats )
#else
	unclock(Cycles);
	GStats.DWORDStats( GEngineStats.STATS_Mesh_PoseCycles ) += Cycles;
			
	// STAT ANIM
	// ">Stat anim" logging  - assume only one mesh being animated (player in behindview ?) 
	// Optional extra animation statistics - print single line for every channel of any animated mesh.
	if( SceneNode && SceneNode->Viewport && (SceneNode->Viewport->Actor->GetLevel()->Engine->StatFlags & STAT_ShowAnimStats) )
#endif
	{
		if( Blends.Num() && SceneNode->Viewport->Canvas )
		{
			UCanvas* Canvas = SceneNode->Viewport->Canvas;
			FString AnimString;
#if U2_RETAIL
			AnimString = FString::Printf( TEXT(" Animation - mesh:%s actor:%s  instance:%s channels:"), Mesh.GetName(), AnimOwner->GetName(), GetName() );
#else
			AnimString = FString::Printf(TEXT(" Animation - mesh:%s actor:%s  instance:%s channels:"),Mesh.GetName(),  AnimOwner->GetName(), this->GetName() );
#endif
			Canvas->CurY += 6;
#if !U2_RETAIL
			DrawStat(Canvas, FColor(255,255,0),4,TEXT("%s"),*AnimString); // Title string
			Canvas->CurY += 3;

			if( Owner->bAnimByOwner )
			{
				DrawStat(Canvas, FColor(255,255,0),4,TEXT(" AnimByOwner: %s"),AnimOwner->GetName() ); 
				Canvas->CurY += 3;
			}
#endif
			for( INT c=0; c<Blends.Num(); c++ )
			{
				if( Blends(c).AnimSequence != NAME_None )
				{
					HMeshAnim Seq = GetAnimNamed( Blends(c).AnimSequence );
					FLOAT NumFrames = Seq ? AnimGetFrameCount(Seq) : 1.0;
					AnimString = FString::Printf( TEXT("[%i] (%s) Seq:{%s} animframe: %4.2f frames: %i tweening %i alpha %f rate %f"), c, AnimOwner->GetName(), *Blends(c).AnimSequence, Blends(c).AnimFrame, (INT)NumFrames, IsAnimTweening(c), Blends(c).BlendAlpha, Blends(c).AnimRate );
					// (The stock passes the FString itself through the "..."; its first member is the text.)
					DrawStat( Canvas, FColor(255,255,0), 4, TEXT(" Anim: [%s]"), *AnimString );
				}
			}
		}
	}
#if U2_RETAIL
	unguard;
}

// (Stock 0x10438e20.) The skinned points for conversion to other primitives. As in the stock code, the skinning is
// asked with no scene node and no destination: it counts its statistics through the scene node and writes the
// points to the destination, so this fails the same way the stock one does; the points copied out are the ones
// GetFrame left in the buffer.
void USkeletalMeshInstance::GetMeshVerts( AActor* Owner, FVector* ResultVerts, INT Size, INT& LODRequest )
{
	guard(USkeletalMeshInstance::GetMeshVerts);
	TArray<FVector> Verts;
	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();
	Verts.AddZeroed( Mesh->Points.Num() );
	GetFrame( Owner, NULL, (FVector*)Verts.GetData(), sizeof(FVector), LODRequest, GF_RawVerts );
	ComputeSkinVerts( NULL, Mesh, this, NULL, 0, LODRequest, GF_RawVerts );
	for( INT i=0; i<LODRequest; i++ )
	{
		*ResultVerts = ((FVector*)Verts.GetData())[i];
		*(BYTE**)&ResultVerts += Size;
	}
	unguard;
#else
	unguardSlow;
#endif
}

// (Stock 0x1042fb50.) Mesh-to-world matrix, for rendering and visibility bounding boxes.
FMatrix USkeletalMeshInstance::MeshToWorld()
{
#if U2_RETAIL
	FMatrix NewMatrix =
		FScaleMatrix( OurActor->DrawScale3D * OurActor->DrawScale * OurMesh->Scale ) *
		FRotationMatrix( OurMesh->RotOrigin ) *
		FRotationMatrix( OurActor->Rotation ) *
		FTranslationMatrix( OurActor->Location + OurActor->PrePivot );
#else
	USkeletalMesh* ThisMesh = (USkeletalMesh*)GetMesh();

	FMatrix NewMatrix;

    //if( GetActor()->IsA(AInventory::StaticClass()) && ((AInventory*)GetActor())->bDrawingFirstPerson )
    //   ThisMesh->RotOrigin = ((AInventory*)GetActor())->PlayerViewPivot;

	if(bIgnoreMeshOffset)
		NewMatrix = //FTranslationMatrix( ThisMesh->Origin  ) *
		         FScaleMatrix( GetActor()->DrawScale3D * GetActor()->DrawScale * ThisMesh->Scale ) * 
				 FRotationMatrix( GetActor()->Rotation ) *
				 FTranslationMatrix( GetActor()->Location );
	else
		NewMatrix = //FTranslationMatrix( ThisMesh->Origin  ) *
			FScaleMatrix( GetActor()->DrawScale3D * GetActor()->DrawScale * ThisMesh->Scale ) * 
			FRotationMatrix( ThisMesh->RotOrigin ) *			 
			FRotationMatrix( GetActor()->Rotation ) *
			FTranslationMatrix( GetActor()->Location + GetActor()->PrePivot );
#endif

	FVector XAxis( NewMatrix.M[0][0], NewMatrix.M[1][0], NewMatrix.M[2][0] );
	FVector YAxis( NewMatrix.M[0][1], NewMatrix.M[1][1], NewMatrix.M[2][1] );
	FVector ZAxis( NewMatrix.M[0][2], NewMatrix.M[1][2], NewMatrix.M[2][2] );

#if U2_RETAIL
	if( !bForceRawOffset )
#else
	if( !bForceRawOffset && !bIgnoreMeshOffset )
#endif
	{
#if U2_RETAIL
		NewMatrix.M[3][0] += - OurMesh->Origin | XAxis;
		NewMatrix.M[3][1] += - OurMesh->Origin | YAxis;
		NewMatrix.M[3][2] += - OurMesh->Origin | ZAxis;
#else
		NewMatrix.M[3][0] += - ThisMesh->Origin | XAxis;
		NewMatrix.M[3][1] += - ThisMesh->Origin | YAxis;
		NewMatrix.M[3][2] += - ThisMesh->Origin | ZAxis;
#endif
	}
	return NewMatrix;
#if !U2_RETAIL
};


// Try and get a basic texture out of the given material. May return none.
static UTexture* GetTextureFromMaterial(UMaterial* material)
{
	UTexture* skelTexture;
	UFinalBlend* skelFinalBlend;
	UShader* skelShader;
	UCombiner* skelCombiner;

	if(!material)
	{
		return NULL;
#endif
}

// (Stock 0x10435dc0.) Build 829's: software skinning into each smooth section's own dynamic vertex stream, a
// per-section index list for the LOD level (SectionLODs, rebuilt only when the vertex count moves by more than
// 12% / 11%), no impostors, overlays or LOD models, and projectors drawn through a TexMatrix and FinalBlend of
// its own rather than FProjectorRenderInfo::GetMaterial.
#if U2_RETAIL
void USkeletalMeshInstance::Render( FDynamicActor* Owner,FLevelSceneNode* SceneNode,TList<FDynamicLight*>* Lights,FRenderInterface* RI )
#else
	else if( (skelTexture = Cast<UTexture>(material)) != NULL )
	{
		return skelTexture;
	}
	else if( (skelFinalBlend = Cast<UFinalBlend>(material)) != NULL )
	{
		return GetTextureFromMaterial(skelFinalBlend->Material);
	}
	else if( (skelShader = Cast<UShader>(material)) != NULL )
	{
		return GetTextureFromMaterial(skelShader->Diffuse);		
	}
	else if( (skelCombiner = Cast<UCombiner>(material)) != NULL )
	{
		return GetTextureFromMaterial(skelCombiner->Material2);
	}

	return NULL;
}


//
//	DrawSprite - special-case sprite drawing for LOD purposes.
//  TODO: - for more speed the sprite vertices could be stored (per instance or per mesh) and re-rendered quickly.
//        - not all rotation/pivot modes make sense with the RelativeRotation
//        - Experiment with alpha fading. 
//
void DrawSkelImpostor( FDynamicActor* Owner, FVector* Origin, FLevelSceneNode* SceneNode,FRenderInterface* RI, TList<FDynamicLight*>* Lights)
{
	guard(DrawImpostor);

	AActor* Actor = Owner->Actor;
	USkeletalMesh*  SkelMesh = (USkeletalMesh*)Owner->Actor->Mesh;

	// Calculate the sprite's location, right and down vectors (world)
	FVector	SpriteBase = Actor->Location + SkelMesh->ImpostorProps.RelativeLocation * Actor->DrawScale;			
	FVector SpriteX = FVector( 1.0f,0.0f,0.0f);
	FVector SpriteY = FVector( 0.0f,1.0f,0.0f);		
	
	// Rotation and non-uniform scaling.
	FCoords RotCoords = GMath.UnitCoords / SkelMesh->ImpostorProps.RelativeRotation;
	
	if( SkelMesh->ImpostorProps.ImpSpaceMode == ISM_Sprite )
	{
		// Default sprite mode		
		SpriteX =  SceneNode->CameraX.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.X * Actor->Texture->MaterialUSize();
		SpriteX = 0.5f * SkelMesh->ImpostorProps.Scale3D.X * ( SpriteX.TransformVectorBy( RotCoords ) );
		SpriteY = -SceneNode->CameraY.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.Y * Actor->Texture->MaterialUSize();
		SpriteY = 0.5f * SkelMesh->ImpostorProps.Scale3D.Y * ( SpriteY.TransformVectorBy( RotCoords ) );
	}
	else
	if( SkelMesh->ImpostorProps.ImpSpaceMode == ISM_Fixed )
	{		
		SpriteX =  FVector(0.f,1.f, 0.f) * Actor->DrawScale * Actor->DrawScale3D.X * Actor->Texture->MaterialUSize();
		SpriteX = 0.5f * SkelMesh->ImpostorProps.Scale3D.X * ( SpriteX.TransformVectorBy( RotCoords ) );
		SpriteY =  FVector(0.f,0.f,-1.f) * Actor->DrawScale * Actor->DrawScale3D.Y * Actor->Texture->MaterialUSize();		
		SpriteY = 0.5f * SkelMesh->ImpostorProps.Scale3D.Y * ( SpriteY.TransformVectorBy( RotCoords ) );
	}
	else if( SkelMesh->ImpostorProps.ImpSpaceMode == ISM_PivotVertical )
	{		
		SpriteX =  SceneNode->CameraX.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.X * Actor->Texture->MaterialUSize();
		SpriteX = 0.5f * SkelMesh->ImpostorProps.Scale3D.X * SpriteX;
		SpriteY =  FVector(0.f,0.f,-1.f) * Actor->DrawScale * Actor->DrawScale3D.Y * Actor->Texture->MaterialUSize();				
		SpriteY = 0.5f * SkelMesh->ImpostorProps.Scale3D.Y * ( SpriteY.TransformVectorBy( RotCoords ) );
	}
	else if( SkelMesh->ImpostorProps.ImpSpaceMode == ISM_PivotHorizontal )
	{		
		SpriteX =  FVector(0.f,1.f, 0.f) * Actor->DrawScale * Actor->DrawScale3D.X * Actor->Texture->MaterialUSize();
		SpriteX = 0.5f * SkelMesh->ImpostorProps.Scale3D.X * ( SpriteX.TransformVectorBy( RotCoords ) );		
		SpriteY = -SceneNode->CameraY.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.Y * Actor->Texture->MaterialUSize();		
		SpriteY = 0.5f * SkelMesh->ImpostorProps.Scale3D.Y * SpriteY;
	}

	
		
	// Vertex color - always from impostor settings.
	FPlane	ColorPlane = SkelMesh->ImpostorProps.ImpColor;
	ColorPlane.W = 1.0f;
	// Selection highlight
	if(GIsEditor)
	{
		if(SceneNode->Viewport->Actor->ShowFlags & SHOW_SelectionHighlight && Actor->bSelected)
			ColorPlane = FPlane(0.5f,0.9f,0.5f,1.0f);
		// else if( Actor->LightType != LT_None )
		// 	ColorPlane = FGetHSV(Actor->LightHue,Actor->LightSaturation,255);
	}
	FColor Color = FColor(ColorPlane);

	// Setup the (3d worldspace) sprite vertices.
	FLitSpriteVertexStream	SpriteVertices;	
	UMaterial* Material = SkelMesh->ImpostorProps.Material ? SkelMesh->ImpostorProps.Material : Actor->Texture;
	UTexture* Texture = Cast<UTexture>(Material);

	// If 'raw' texture, set blending modes explicitly:
	if( Texture )
	{
		DECLARE_STATIC_UOBJECT( UFinalBlend, FinalBlend, {} );
		FinalBlend->Material = Texture;
		FinalBlend->TwoSided = 1;

		if( Texture->bMasked || Actor->Style==STY_Masked )
		{
			FinalBlend->FrameBufferBlending = FB_Overwrite;
			FinalBlend->ZWrite				= 1;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 1;
			FinalBlend->AlphaRef			= 127;
		}
		else
		if( Texture->bAlphaTexture )
		{
			FinalBlend->FrameBufferBlending = FB_AlphaBlend;
			FinalBlend->ZWrite				= 0;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 1;
			FinalBlend->AlphaRef			= 0;
		}
		else
		if( Actor->Style==STY_Translucent )
		{
			FinalBlend->FrameBufferBlending = FB_Translucent;
			FinalBlend->ZWrite				= 0;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 0;
		}
		else
		if( Actor->Style==STY_Modulated )
		{
			FinalBlend->FrameBufferBlending = FB_Modulate;
			FinalBlend->ZWrite				= 0;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 0;
		}
		
		Material = FinalBlend;		
	}

	SpriteVertices.Vertices[0].Position = SpriteBase - SpriteX - SpriteY;
	SpriteVertices.Vertices[0].U = 0.0f;
	SpriteVertices.Vertices[0].V = 0.0f;
	SpriteVertices.Vertices[0].Diffuse = Color;

	SpriteVertices.Vertices[1].Position = SpriteBase + SpriteX - SpriteY;
	SpriteVertices.Vertices[1].U = 1.0f;
	SpriteVertices.Vertices[1].V = 0.0f;
	SpriteVertices.Vertices[1].Diffuse = Color;

	SpriteVertices.Vertices[2].Position = SpriteBase + SpriteX + SpriteY;
	SpriteVertices.Vertices[2].U = 1.0f;
	SpriteVertices.Vertices[2].V = 1.0f;
	SpriteVertices.Vertices[2].Diffuse = Color;

	SpriteVertices.Vertices[3].Position = SpriteBase - SpriteX + SpriteY;
	SpriteVertices.Vertices[3].U = 0.0f;
	SpriteVertices.Vertices[3].V = 1.0f;
	SpriteVertices.Vertices[3].Diffuse = Color;

	if( SkelMesh->ImpostorProps.ImpLightMode == ILM_PseudoShaded )
	{
		// Make each normal point outward diagonally. All in world space.
		SpriteVertices.Vertices[0].Normal = 0.5f * (SpriteVertices.Vertices[0].Position - SpriteVertices.Vertices[2].Position);
		SpriteVertices.Vertices[1].Normal = 0.5f * (SpriteVertices.Vertices[1].Position - SpriteVertices.Vertices[3].Position);
		SpriteVertices.Vertices[2].Normal = -SpriteVertices.Vertices[0].Normal;
		SpriteVertices.Vertices[3].Normal = -SpriteVertices.Vertices[1].Normal;
	}
	else
	// ILM_Uniform, or even unlit.
	{
		// Make all normals aligned, straight forward...
		SpriteVertices.Vertices[0].Normal = (SpriteX ^ SpriteY).SafeNormal();
		SpriteVertices.Vertices[1].Normal = SpriteVertices.Vertices[0].Normal;
		SpriteVertices.Vertices[2].Normal = SpriteVertices.Vertices[0].Normal;
		SpriteVertices.Vertices[3].Normal = SpriteVertices.Vertices[0].Normal;
	}
		
	// Draw the sprite.
	INT BaseVertexIndex = RI->SetDynamicStream(VS_FixedFunction,&SpriteVertices);
	RI->SetTransform(TT_LocalToWorld,FMatrix::Identity);
	
	if( SkelMesh->ImpostorProps.ImpLightMode != ILM_Unlit )
	{
		// Enable lights.
		INT LightsLimit = Actor->MaxLights; 
		INT	NumHardwareLights = 0;
		// Set lights.
		//RI->EnableLighting(1,0,1,NULL,SceneNode->Viewport->Actor->RendMap == REN_LightingOnly, Owner->BoundingSphere);
		RI->EnableLighting(1,1,1,NULL,SceneNode->Viewport->Actor->RendMap == REN_LightingOnly, Owner->BoundingSphere);
		for(TList<FDynamicLight*>* LightList = Lights;LightList && NumHardwareLights < LightsLimit;LightList = LightList->Next)
			RI->SetLight(NumHardwareLights++,LightList->Element);
		RI->SetAmbientLight(Owner->AmbientColor);
	}
	else
	{
		// unlit
		RI->EnableLighting(0,1);  // 2nd parameter = use the static color in vertices.
	}
	
	RI->SetMaterial(Material);
	RI->SetIndexBuffer(NULL,0);
	RI->DrawPrimitive(PT_TriangleFan,BaseVertexIndex,2);

	unguard;
}

//
//	USkeletalMeshInstance::Render
//

void USkeletalMeshInstance::Render( FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, TList<FProjectorRenderInfo*>* Projectors,FRenderInterface* RI )
#endif
{
	guard(USkeletalMeshInstance::Render);

	DWORD RenderCycles=0; clock(RenderCycles);
#if !U2_RETAIL
	DWORD AuxCycles=RenderCycles; 	

	// Allow owner-driven animations.
	AActor*	AnimOwner = NULL;
	if( (Owner->Actor) && (Owner->Actor->bAnimByOwner) && (Owner->Actor->Owner != NULL) )
		AnimOwner = Owner->Actor->Owner;
	else
		AnimOwner = Owner->Actor;
#endif

	AActor*			Actor	= Owner->Actor;
#if U2_RETAIL
	USkeletalMesh*	Mesh	= (USkeletalMesh*)Actor->Mesh;

	// Normals (as displaced points) and the sections' vertex streams.
	Mesh->RenderPreProcess();

	if( SectionLODs.Num() == 0 )
#else
	USkeletalMesh* SkelMesh = (USkeletalMesh*)GetMesh();		
	
	// Verify render data availability.
	if( ! SkelMesh->LODModels.Num() ) 
#endif
	{
#if U2_RETAIL
		SectionLODs.AddZeroed( Mesh->SmoothSections.Num() );
		CurrentLODVerts = -1000;
#else
		debugf(TEXT("No renderable data available for mesh [%f]"),SkelMesh->GetName());
		return;
#endif
	}

	// Vertex count for the level of detail.
#if U2_RETAIL
	FLOAT FovBias			= appTan( SceneNode->Viewport->Actor->FovAngle*(PI/360.0) );
	FLOAT CpxBias			= Mesh->Points.Num() * 0.003f + 0.25f;	// (0.25 + 0.75*Points/250)
	FLOAT ResolutionBias	= SceneNode->Viewport->SizeX * 0.00109375f + 0.3f;	// (0.3 + 0.7*SizeX/640)
	FLOAT Z					= Max( SceneNode->Project(Actor->Location).W - Mesh->LODZDisplace, 1.0f );
	FLOAT DetailDiv			= Z * Mesh->LODStrength * CpxBias * FovBias;
	FLOAT MeshVertLOD		= Actor->DrawScale / DetailDiv * Mesh->MeshScaleMax * Actor->LODBias * Actor->DrawScale3D.GetMax() * ResolutionBias * 420.f;
	FLOAT TargetSubset		= Max( Mesh->Points.Num() * MeshVertLOD, (FLOAT)Mesh->LODMinVerts );
	INT   LODRequest		= Min( appRound(TargetSubset), Mesh->Points.Num() );

	// Wireframe shading?
	UBOOL bWire = SceneNode->Viewport->IsWire() || bForceWireframe;
	DWORD ExtraFlags = 0;
	if( bWire )
		ExtraFlags = PF_Wireframe | PF_FlatShaded;
	if( SceneNode->Viewport->Actor->RendMap == REN_LightingOnly )
		ExtraFlags |= PF_FlatShaded;

	// Rebuild the sections' index lists when the vertex count moved enough (or reached the full mesh).
	DWORD LODCycles=0; clock(LODCycles);
	if( LODRequest >= (INT)(CurrentLODVerts * 1.12f) || LODRequest <= (INT)(CurrentLODVerts * 0.89f)
	||	(LODRequest == Mesh->Points.Num() && CurrentLODVerts < LODRequest) )
#else
	UBOOL bRootSensitiveLOD = SkelMesh->bImpostorPresent ? true: false;
	
	// Currently unused for PC.
	SkelMesh->RenderPreProcess(); 	

	// Requested debug drawing modes.
	bDisplayNormals = ( SceneNode && SceneNode->Viewport->bShowNormals);
		
	//
	// GETFRAME - Get all bone trafos & global scaler trafo.
	// This initializes/updates the SkelMesh->SpaceBases and 
	// the 3d FVectors in the vertex stream.
	//
	INT DummyVerts = 0;
	if( bRootSensitiveLOD )
#endif
	{
#if U2_RETAIL
		CurrentLODVerts = LODRequest;
		if( LODRequest < Mesh->Points.Num() )
#else
		GetFrame( Actor, SceneNode ,NULL, 0, DummyVerts, GF_FullSkin );
	}	

	FMatrix MeshToWorldMatrix = MeshToWorld();
	
	FVector MeshLODOrigin;
	// If root bone available and we're not using 'rootoffset-sensitive-lod', 
	// use its world location to determine LOD rather than actor center.
	if( bRootSensitiveLOD && SpaceBases.Num())
#endif
		{
			// The faces of this level, their wedges collapsed down to it.
#if U2_RETAIL
			for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
			{
				FLODMeshSection& Section	= Mesh->SmoothSections(s);
				INT MinIndex				= Section.MinIndex;
				INT FirstFace				= Section.FirstFace;
				INT LodFaces				= 0;
				INT MaxIndex				= 0;
				SectionLODs(s).IndexBuffer.Indices.Empty( 0x80 );
				for( INT f=0; f<Mesh->SmoothSections(s).TotalFaces; f++ )
				{
					INT FaceIndex = f + FirstFace;
					if( Mesh->FaceLevel(FaceIndex) <= LODRequest )
					{
						FMeshFace Face = Mesh->Faces(FaceIndex);
						for( INT v=0; v<3; v++ )
						{
							_WORD WedgeIndex = Face.iWedge[v];
							while( Mesh->Wedges(WedgeIndex).iVertex >= LODRequest && WedgeIndex != 0 )
								WedgeIndex = Mesh->CollapseWedgeThus(WedgeIndex);
							INT Index = WedgeIndex - MinIndex;
							if( Index < 0 )
								Index = 0;
							if( MaxIndex < Index )
								MaxIndex = Index;
							_WORD SectionIndex = Index;
							SectionLODs(s).IndexBuffer.Indices.AddItem( SectionIndex );
						}
						LodFaces++;
					}
				}
				SectionLODs(s).NumFaces = LodFaces;
				SectionLODs(s).NumVerts = MaxIndex + 1;
			}
#else
		MeshLODOrigin = MeshToWorldMatrix.TransformFVector( SpaceBases(0).Origin ); // Root bone position in world.
#endif
		}
		else
		{
			// All faces.
#if U2_RETAIL
			for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
#else
		MeshLODOrigin = Actor->Location; // Actor position in world.
	}

	// Determine desired VertexSubset for LOD
	FSceneNode*	LodSceneNode = SceneNode->GetLodSceneNode();
	FLOAT FovBias  = appTan( LodSceneNode->Viewport->Actor->FovAngle*(PI/360.f) );
	// Complexity bias: effectively, stronger LOD for more complex meshes. Assume 0th lod is representative.
	FLOAT CpxBias =  0.25f + 0.75f * SkelMesh->LODModels(0).SmoothStreamWedges / 250.f; // About even for 250-vertex meshes.
	FLOAT ResolutionX = Max( 820, LodSceneNode->RenderTarget->GetWidth() ); // Prevent too strong LOD at lower/around 800x600 resolutons.
	FLOAT ResolutionBias = 0.3f + 0.7f* ResolutionX/640.f; // Moderated resolution influence.
	// Z coordinate :in units. 60 units is about the player's height. 
	FLOAT Z = (LodSceneNode->Project( MeshLODOrigin ) ).W - SkelMesh->LODZDisplace;
	FLOAT DetailDiv = SkelMesh->LODStrength * FovBias * Max(1.f,Z) * CpxBias;  	
	FLOAT MeshVertLODFactor  = 420.0f * ResolutionBias * Actor->DrawScale3D.GetMax() * Actor->DrawScale * Actor->LODBias * SkelMesh->MeshScaleMax / DetailDiv;   
	// 530.0f seems reasonable LOD factor ( early Warfare portal-based build )

	LastLodFactor = MeshVertLODFactor;

	UBOOL bDrawImpostor = false;

	// Old  smooth-lod vertex count determination.
	// FLOAT TargetSubset    = Max( (FLOAT)SkelMesh->LODMinVerts, (FLOAT)SkelMesh->Points.Num() * MeshVertLODFactor  );
	// INT VertexSubset      = Min( appRound(TargetSubset), SkelMesh->Points.Num() );

	//
	// Choose Static LOD level depending on MeshVertLODFactor, or use forced LOD level.
	//
	INT NewLODLevel = 0;
	if( (ForcedLodModel > 0 ) && (ForcedLodModel <= SkelMesh->LODModels.Num()) )
#endif
			{
#if U2_RETAIL
				INT MinIndex	= Mesh->SmoothSections(s).MinIndex;
				INT FirstFace	= Mesh->SmoothSections(s).FirstFace;
				INT i			= 0;
				SectionLODs(s).IndexBuffer.Indices.Empty( 0 );
				SectionLODs(s).IndexBuffer.Indices.Add( Mesh->SmoothSections(s).TotalFaces * 3 );
				for( INT f=0; f<Mesh->SmoothSections(s).TotalFaces; f++ )
#else
		CurrentLODLevel = ForcedLodModel-1;
	}
	else if( SkelMesh->LODModels.Num()>1)
#endif
				{
#if U2_RETAIL
					FMeshFace Face = Mesh->Faces(f + FirstFace);
					SectionLODs(s).IndexBuffer.Indices(i  ) = Face.iWedge[0] - MinIndex;
					SectionLODs(s).IndexBuffer.Indices(i+1) = Face.iWedge[1] - MinIndex;
					SectionLODs(s).IndexBuffer.Indices(i+2) = Face.iWedge[2] - MinIndex;
					i += 3;
#else
		while( NewLODLevel < (SkelMesh->LODModels.Num()-1) &&  (SkelMesh->LODModels(NewLODLevel).DisplayFactor >= MeshVertLODFactor  ) )
		{
			NewLODLevel++;
#endif
				}
#if U2_RETAIL
				SectionLODs(s).NumFaces = Mesh->SmoothSections(s).TotalFaces;
				SectionLODs(s).NumVerts = Mesh->SmoothSections(s).TotalVerts;
#else
		INT OldLODLevel = CurrentLODLevel;
		if( ( OldLODLevel < NewLODLevel ) )
		{
			FLOAT Hysteresis = SkelMesh->LODModels(OldLODLevel).LODHysteresis;			
			FLOAT OldFactor = SkelMesh->LODModels(OldLODLevel).DisplayFactor;
			// If  MeshVertLODFactor still within allowed hysteresis range, don't change the LOD level.
			if(  OldFactor <= (MeshVertLODFactor + Hysteresis) ) 				
			{	
				NewLODLevel = OldLODLevel;				
#endif
			}
		}
#if !U2_RETAIL
		CurrentLODLevel = NewLODLevel;
#endif
	}
#if U2_RETAIL
	LODRequest = CurrentLODVerts;
	unclock(LODCycles);
	SKEL_RENDER_STATS->Mesh_LODCycles += LODCycles;

	// The pose, and the skin from it.
	INT LODVerts = LODRequest;
	DWORD FrCycles=0; clock(FrCycles);
	GetFrame( Actor, SceneNode, NULL, 0, LODVerts, GF_FullSkin );
	unclock(FrCycles);
	SKEL_RENDER_STATS->Mesh_FrCycles += FrCycles;
	ComputeSkinVerts( SceneNode, Mesh, this, NULL, 0, LODVerts, GF_FullSkin );

	UBOOL bShowBones = SceneNode && SceneNode->Viewport->bShowBones && DebugPivots.Num();
	UBOOL bDrawSkin  = SceneNode && !SceneNode->Viewport->bHideSkin;

	FMatrix LocalToWorld = MeshToWorld();
	RI->SetTransform( TT_LocalToWorld, LocalToWorld );

	if( bDrawSkin )
#else
	if( (ForcedLodModel == 0) && 
		 SkelMesh->bImpostorPresent && 
		(NewLODLevel == (SkelMesh->LODModels.Num()-1)) &&  
		(SkelMesh->LODModels(NewLODLevel).DisplayFactor >= MeshVertLODFactor ) )
#endif
	{
#if U2_RETAIL
		INT NumWedges = 0, NumTriangles = 0, NumSections = 0, NumLights = 0;
		FSphere LitSphere( FVector(0,0,0), 0 );

		// Lighting.
		if( bWire )
#else
		bDrawImpostor = true;
	}		

	// Sort out rendering flags.
	UBOOL  bDrawWireframe = SceneNode->Viewport->IsWire() || bForceWireframe;	
	DWORD  ExtraFlags = 0;
	if( bDrawWireframe )
		ExtraFlags |= (PF_Wireframe | PF_FlatShaded);
	if( SceneNode->Viewport->Actor->RendMap == REN_LightingOnly )
		ExtraFlags |= PF_FlatShaded;

	if( bDrawImpostor ) 
#endif
		{
#if U2_RETAIL
			FColor WireColor = SceneNode->Viewport->GetOuterUClient()->Engine->C_AnimMesh;
			FColor Color;
#else
		DrawSkelImpostor( Owner, &MeshLODOrigin, SceneNode, RI, Lights );
		unclock(RenderCycles); 
		GStats.DWORDStats( GEngineStats.STATS_Mesh_SkelCycles ) += RenderCycles;
		return;
	}

	// No root-sensitive LOD ( i.e. potential impostor drawing ) - GetFrame after  LOD determination...
	if( ! bRootSensitiveLOD )
	{
		GetFrame( Actor, SceneNode ,NULL, 0, DummyVerts, GF_FullSkin );
	}
		
	//
    // Start actual drawing - send lights, buffers, and draw primitives.
	//	
			
	UBOOL DrawBones = ( SceneNode && SceneNode->Viewport->bShowBones &&  DebugPivots.Num() );
	UBOOL DrawSkin  = ( SceneNode && ! SceneNode->Viewport->bHideSkin );
		
	RI->SetTransform(TT_LocalToWorld,MeshToWorldMatrix);
	
	unclock(AuxCycles);
	GStats.DWORDStats( GEngineStats.STATS_Mesh_LODCycles ) += AuxCycles; // All preparations, excl. buffer-setting.

	INT	NumHardwareLights = 0;
	FSphere	LightSphere( FVector(0,0,0),0.f); 

		
	// Set light if there's anything to render.
	if( DrawSkin && ( ( SkelMesh->LODModels(CurrentLODLevel).SmoothSections.Num() > 0 ) || ( SkelMesh->LODModels(CurrentLODLevel).RigidSections.Num() > 0 ) ) ) 
	{
		// Lighting.		
		if( bDrawWireframe )
		{			
			RI->EnableLighting(1,0,0,NULL,SceneNode->Viewport->Actor->RendMap == REN_LightingOnly,Owner->BoundingSphere);
			// Determine the wireframe color.
			UEngine*	Engine = SceneNode->Viewport->GetOuterUClient()->Engine;
			FColor		WireColor = Engine->C_AnimMesh ;
#endif
			if( Actor->bSelected && (SceneNode->Viewport->Actor->ShowFlags & SHOW_SelectionHighlight) )
#if U2_RETAIL
				Color = FColor(120,255,75,255);
#else
				RI->SetAmbientLight(FColor(120,255,75,255)); // higlight wire with a yellowish green.
#endif
			else
#if U2_RETAIL
				Color = FColor( WireColor.Plane() );
			RI->SetAmbientLight( Color );
			RI->EnableLighting( 1, 1, 0, NULL, 0, FSphere(FVector(0,0,0),0) );
#else
				RI->SetAmbientLight(FColor(WireColor.Plane())); 
#endif
		}
		else if( Actor->bSelected && (SceneNode->Viewport->Actor->ShowFlags & SHOW_SelectionHighlight) )
		{
#if !U2_RETAIL
			RI->EnableLighting(1,0,0,NULL,SceneNode->Viewport->Actor->RendMap == REN_LightingOnly,Owner->BoundingSphere);
#endif
			// Green selection highlight.
			RI->SetAmbientLight( FColor(128,255,128,255) );
#if U2_RETAIL
			RI->EnableLighting( 1, 1, 0, NULL, 0, FSphere(FVector(0,0,0),0) );
#endif
		}
#if U2_RETAIL
		else if( !Actor->bUnlit && SceneNode->Viewport->IsLit() )
#else
		else if( Actor->GetAmbientLightingActor()->bUnlit || !SceneNode->Viewport->IsLit() )
#endif
		{
			// Lit around the root bone: the actor's bounding sphere, moved by where the root is from the actor.
#if U2_RETAIL
			FVector RootLocation = LocalToWorld.TransformFPlane( FPlane(SpaceBases(0).Origin,1.f) );
			FVector RootDelta = RootLocation - Actor->Location;
			LitSphere = FSphere( Owner->BoundingSphere + FPlane(RootDelta,0.f), Owner->BoundingSphere.W );
			RI->EnableLighting( 1, 0, 1, NULL, SceneNode->Viewport->Actor->RendMap == REN_LightingOnly, LitSphere );
			INT LightsLimit = 8;
			for( TList<FDynamicLight*>* LightList = Lights; LightList && NumLights < LightsLimit; LightList = LightList->Next )
				RI->SetLight( NumLights++, LightList->Element, 1.f );
			RI->SetAmbientLight( Owner->AmbientColor );
		}
		else RI->SetAmbientLight( FColor(255,255,255,255) );

		// Draw the sections.
		DWORD DrawCycles=0; clock(DrawCycles);
		for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
		{
			FLODMeshSection& Section = Mesh->SmoothSections(s);
			Section.VertexStream.SetPartialSize( SectionLODs(s).NumVerts );
			if( SectionLODs(s).NumFaces && Section.VertexStream.GetPartialSize() )
			{
				DWORD MountingCycles=0; clock(MountingCycles);
				INT BaseVertexIndex = RI->SetDynamicStream( VS_FixedFunction, &Section.VertexStream );
				unclock(MountingCycles);
				SKEL_RENDER_STATS->Mesh_MountingCycles += MountingCycles;

				DWORD IbCycles=0; clock(IbCycles);
				INT BaseIndex;
				{
					FRawIndexBuffer IndexBuffer = SectionLODs(s).IndexBuffer;	// (a copy: the array's own items have no table)
					BaseIndex = RI->SetDynamicIndexBuffer( &IndexBuffer, BaseVertexIndex );
				}
				unclock(IbCycles);
				SKEL_RENDER_STATS->Mesh_IbCycles += IbCycles;

				if( !SceneNode->Viewport->IsWire() && !bForceWireframe )
				{
					if( SceneNode->Viewport->Actor->RendMap == REN_LightingOnly )
					{
						DECLARE_STATIC_UOBJECT( UShader, MeshFlatShader, {} );
						RI->SetMaterial( MeshFlatShader );
					}
					else
						RI->SetMaterial( ((USkeletalMeshInstance*)Mesh->MeshGetInstance(Actor))->GetTexture( Mesh->MeshMaterials(Section.MaterialIndex).MaterialIndex, Actor ) );
#else
			RI->EnableLighting(0,0);
#endif
				}
				else
				{
#if U2_RETAIL
					DECLARE_STATIC_UOBJECT( UShader, MeshWireframeShader, { MeshWireframeShader->Wireframe = 1; } );
#else
			INT LightsLimit = Actor->MaxLights; 

			// Set lights.
			FSphere	LightingSphere(Owner->BoundingSphere + (MeshToWorldMatrix.TransformFVector( SpaceBases(0).Origin ) - Owner->Actor->Location),Owner->BoundingSphere.W);
			LightSphere = LightingSphere;
			RI->EnableLighting(1,0,1,NULL,SceneNode->Viewport->Actor->RendMap == REN_LightingOnly,LightingSphere);
			for(TList<FDynamicLight*>* LightList = Lights;LightList && NumHardwareLights < LightsLimit;LightList = LightList->Next)
			{				
				RI->SetLight(NumHardwareLights++,LightList->Element);			
			}
			RI->SetAmbientLight(Owner->AmbientColor);		
		}
	}

			
	// Render smooth (software-skinned) parts.	
	if( DrawSkin && ( SkelMesh->LODModels(CurrentLODLevel).SmoothSections.Num() > 0 )  )
	{	
		DWORD IdxCycles=0;clock(IdxCycles);			
		//  Calling the SetDynamicStream causes ComputeSkinVerts to generate the vertices directly into stream buffer memory.
		SkinStream.bStreamCallback = true; // Indicate software-skinning callback required.
		SkinStream.MeshInstance = this; // Make aware of current mesh/Instance				

		// Get a vertex pool to render this skeletal mesh from.

		FVertexPool*	VertexPool = GetVertexPool(&SkinStream);

		if(VertexPool->GetClient() != &SkinStream)
			VertexPool->SetClient(&SkinStream);

		VertexPool->LifeTimeFrames = 500;

		FVertexStream*	VertexStreams[] = { VertexPool };
		
		RI->SetVertexStreams( VS_FixedFunction, VertexStreams, 1 ); 
		if( SkelMesh->SkinTesselationFactor > 1.0f )
			RI->SetNPatchTesselation( SkelMesh->SkinTesselationFactor);
		unclock(IdxCycles);
		GStats.DWORDStats( GEngineStats.STATS_Mesh_RigidCycles ) += IdxCycles;
		
		DWORD ResultCycles=0;clock(ResultCycles);					
		// Force valid revision index for static index buffer ( older versions left Revision at 0 which crashes. )
		if( SkelMesh->LODModels(CurrentLODLevel).SmoothIndexBuffer.Revision <= 0)
			SkelMesh->LODModels(CurrentLODLevel).SmoothIndexBuffer.Revision = 1;

		INT BaseIdxIndex = 0; 				
		RI->SetIndexBuffer( &SkelMesh->LODModels(CurrentLODLevel).SmoothIndexBuffer, 0 ); 		
		unclock(ResultCycles);
		GStats.DWORDStats( GEngineStats.STATS_Mesh_ResultCycles ) += ResultCycles; // Indexbuffer upload time.
		
		DWORD DrawCycles=0;clock(DrawCycles); //Time draw cycles including light setting.
		
		
		//
		// Smooth sections: draw the active level of detail.
		//
		for( INT SectionIndex = 0; SectionIndex < SkelMesh->LODModels(CurrentLODLevel).SmoothSections.Num(); SectionIndex++ )
		{			
			FSkelMeshSection& Section = SkelMesh->LODModels(CurrentLODLevel).SmoothSections(SectionIndex);

			if( Section.TotalFaces )  
			{						
				UMaterial*	Material = GetMaterial( SkelMesh->MeshMaterials(Section.MaterialIndex).MaterialIndex, Actor );
				if( bDrawWireframe ) 
				{
					DECLARE_STATIC_UOBJECT(
						UShader,
						MeshWireframeShader,
						{
							MeshWireframeShader->Wireframe = 1;
						}
						);
#endif
					RI->SetMaterial( MeshWireframeShader );
				}

#if U2_RETAIL
				RI->DrawPrimitive( PT_TriangleList, BaseIndex, SectionLODs(s).NumFaces, 0, SectionLODs(s).NumVerts - 1 );

				// Projectors on the actor.
				if( Actor->Projectors.Num() )
#else
				else // Regular textured.
				{
					RI->SetMaterial( Material );
				}
			
			
				/*
				// Fun 'stripper'....gradually erase polygons to verify the drawing sequence. Use DrawFaceNum instead of Section.TotalFaces to make it work.
				static INT StripSection = 0;				
				static INT StripIndex = 0;				
				StripIndex--; 
				if( StripIndex<0 )
				{					
					StripSection--;
					if( StripSection < 0 ) StripSection = SkelMesh->LODModels(CurrentLODLevel).SmoothSections.Num()-1;
					StripIndex = SkelMesh->LODModels(CurrentLODLevel).SmoothSections(StripSection).TotalFaces * 7;					
				}
				INT DrawFaceNum = (StripSection < SectionIndex) ? 0 : (StripSection == SectionIndex) ? Min((INT)Section.TotalFaces, StripIndex/7 ) : Section.TotalFaces ;
				DrawFaceNum =  Max(Min((INT)DrawFaceNum,(INT)Section.TotalFaces),1);				
				*/												
														
				// Draw the section.
				RI->DrawPrimitive
				( 
					PT_TriangleList,                              // 
					BaseIdxIndex,						          //  First index of this section in the index buffer.
					Section.TotalFaces,                           //  Total faces to be drawn. 
					Section.MinIndex,							  //  Lowest used index into the vertex buffer for this section.
					Section.MaxIndex                              //  Highest used index into the vertex buffer for this section.
				);
				
				// Draw projectors for the section.
				AActor* ProjectorBase = Owner->Actor->GetProjectorBase();
				if( (ProjectorBase->Projectors.Num() || Projectors) && !SceneNode->Viewport->IsWire() && (SceneNode->Viewport->Actor->ShowFlags & SHOW_Projectors) )
#endif
				{
					RI->PushState();
					RI->SetZBias( 1 );
#if U2_RETAIL
					for( INT p=0; p<Actor->Projectors.Num(); p++ )
#else
					RI->EnableLighting(0,0);
					for( INT i=0;i<ProjectorBase->Projectors.Num();i++ )
#endif
					{
#if U2_RETAIL
						FProjectorRenderInfo* ProjectorInfo = Actor->Projectors(p);
						if( !ProjectorInfo->Render( Actor->Level->TimeSeconds ) )
#else
						FProjectorRenderInfo* P = ProjectorBase->Projectors(i);
						if( !P->Render( Owner->Actor->Level->TimeSeconds ) )
#endif
						{
#if U2_RETAIL
							Actor->Projectors.Remove( p-- );
#else
							ProjectorBase->Projectors.Remove(i--);
#endif
							continue;
						}
#if U2_RETAIL
						if( (ExtraFlags & PF_Unlit) && !(ProjectorInfo->ProjectorFlags & PRF_ProjectOnUnlit) )
#else
						if( (ExtraFlags&PF_Unlit) && !(P->ProjectorFlags&PRF_ProjectOnUnlit) )
#endif
							continue;

#if U2_RETAIL
						UFinalBlend* FinalBlend = Cast<UFinalBlend>( ProjectorInfo->Material );
						DECLARE_STATIC_UOBJECT( UTexMatrix, ProjectorTexMatrix,
#else
						RI->SetMaterial(P->GetMaterial(SceneNode,ProjectorBase,Material));

						RI->DrawPrimitive
						( 
							PT_TriangleList,
							BaseIdxIndex,						          //  First index of this section in the index buffer.
							Section.TotalFaces,                           //  Total faces to be drawn. 							
							Section.MinIndex,							  //  Lowest used index into the vertex buffer for this section.
							Section.MaxIndex                              //  Highest used index into the vertex buffer for this section.							
						);
					}					
					for(TList<FProjectorRenderInfo*>* ProjectorList = Projectors;ProjectorList;ProjectorList = ProjectorList->Next)
#endif
						{
#if U2_RETAIL
							ProjectorTexMatrix->TexCoordSource = TCS_WorldCoords;
							ProjectorTexMatrix->TexCoordCount = TCN_3DCoords;
						} );
						DECLARE_STATIC_UOBJECT( UFinalBlend, ProjectorFinalBlend,
						{
							ProjectorFinalBlend->Material = ProjectorTexMatrix;
							ProjectorFinalBlend->ZWrite = 0;
						} );
						ProjectorTexMatrix->Material = FinalBlend ? FinalBlend->Material : ProjectorInfo->Material;
						ProjectorTexMatrix->Matrix = ProjectorInfo->Matrix;
						ProjectorTexMatrix->TexCoordProjected = (ProjectorInfo->ProjectorFlags & PRF_Projected) != 0;
						ProjectorFinalBlend->FrameBufferBlending = FinalBlend ? FinalBlend->FrameBufferBlending : (BYTE)FB_Modulate;

						RI->EnableLighting( 0, 0, 0, NULL, 0, FSphere(FVector(0,0,0),0) );
						RI->SetMaterial( ProjectorFinalBlend );
						RI->DrawPrimitive( PT_TriangleList, BaseIndex, SectionLODs(s).NumFaces, 0, SectionLODs(s).NumVerts - 1 );
#else
						FProjectorRenderInfo*	Projector = ProjectorList->Element;

						if(!Projector->Render( Owner->Actor->Level->TimeSeconds ) || ((ExtraFlags & PF_Unlit) && !(Projector->ProjectorFlags & PRF_ProjectOnUnlit)))
							continue;

						// Render the projector.

						RI->SetMaterial(Projector->GetMaterial(SceneNode,ProjectorBase,Material));

						RI->DrawPrimitive(
							PT_TriangleList,
							BaseIdxIndex,
							Section.TotalFaces,
							Section.MinIndex,
							Section.MaxIndex
							);
#endif
					}
					RI->PopState();
				}

#if U2_RETAIL
				NumTriangles += SectionLODs(s).NumFaces;
				NumSections++;
				NumWedges += SectionLODs(s).NumVerts;
#else
				BaseIdxIndex += Section.TotalFaces * 3;		
#endif
			}
		}
		unclock(DrawCycles);
#if U2_RETAIL
		RETAIL_STAT(SKEL_RENDER_STATS,0x12c) += DrawCycles;
		SKEL_RENDER_STATS->Mesh_Wedges += NumWedges;
		SKEL_RENDER_STATS->Mesh_Sections += NumSections;
		SKEL_RENDER_STATS->Mesh_Triangles += NumTriangles;

		// Lights off again.
		for( INT l=0; l<NumLights; l++ )
			RI->SetLight( l, NULL, 1.f );
		RI->EnableLighting( 0, 1, 0, NULL, 0, FSphere(FVector(0,0,0),0) );
#else
		GStats.DWORDStats( GEngineStats.STATS_Mesh_DrawCycles ) += DrawCycles;
#endif
	}

	// The skeleton (debugging).
#if U2_RETAIL
	if( bShowBones )
#else
	if( DrawSkin && SkelMesh->LODModels(CurrentLODLevel).RigidSections.Num() )
#endif
	{
#if U2_RETAIL
		FLineBatcher LineBatcher( RI, 1 );
		FVector*	Pivots		= (FVector*)DebugPivots.GetData();
		INT*		Parents		= (INT*)DebugParents.GetData();
		FColor		BoneColor	= FColor( Actor->bSelected ? FPlane(0.3f,1.2f,0.3f,0.f) : FPlane(2.f,2.f,2.f,0.f) );
		for( INT i=0; i<DebugPivots.Num(); i++ )
#else
		if( bDrawWireframe )
#endif
		{
#if U2_RETAIL
			if( Parents[i] != i )
				LineBatcher.DrawLine( Pivots[i], Pivots[Parents[i]], BoneColor );
#else
			UEngine*	Engine = SceneNode->Viewport->GetOuterUClient()->Engine;
			FColor		WireColor = Engine->C_BrushWire;
			if( Actor->bSelected && (SceneNode->Viewport->Actor->ShowFlags & SHOW_SelectionHighlight))
				RI->SetAmbientLight(FColor(120,255,75,255)); // higlight wire with a yellowish green.
			else
				RI->SetAmbientLight(FColor(WireColor.Plane())); 			
#endif
		}
#if U2_RETAIL
		if( DebugPivots.Num() )
			LineBatcher.DrawLine( FVector(0,0,0), Pivots[0], FColor(220,0,245,0) );
		LineBatcher.Flush( 0 );

		// Each bone's axes, in world space.
		RI->SetTransform( TT_LocalToWorld, FMatrix::Identity );
		FColor XColor = FColor( FPlane(1.f,0.f,0.f,0.f) );
		FColor YColor = FColor( FPlane(0.f,1.f,0.f,0.f) );
		FColor ZColor = FColor( FPlane(0.f,0.f,1.f,0.f) );
		for( INT i=0; i<DebugPivots.Num(); i++ )
#else
		RI->SetIndexBuffer( &(SkelMesh->LODModels(CurrentLODLevel).RigidIndexBuffer), 0 ); // NON-dynamic index buffer.
		FVertexStream*	VertexStreams[1] = { &SkelMesh->LODModels(CurrentLODLevel).RigidVertexStream };
		RI->SetVertexStreams( VS_FixedFunction, VertexStreams, 1 );		
				
		TArray<FMatrix> FinalMatrices;		
		FinalMatrices.Add( SpaceBases.Num() );

		for( INT s=0; s< SpaceBases.Num(); s++ ) 
#endif
		{
#if U2_RETAIL
			if( Parents[i] != i && CachedSpaceBases.Num() >= DebugPivots.Num() )
#else
			FCoords& SpaceBaseRef   = SpaceBases(s);
			FCoords& SpaceCopy      = SkelMesh->RefBasesInverse(s); 
			FMatrix& SpaceFinal     = FinalMatrices(s);

			FVector XAxis = SpaceCopy.XAxis * SpaceBaseRef.XAxis.X + SpaceCopy.YAxis * SpaceBaseRef.XAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.XAxis.Z;
			FVector YAxis = SpaceCopy.XAxis * SpaceBaseRef.YAxis.X + SpaceCopy.YAxis * SpaceBaseRef.YAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.YAxis.Z;
			FVector ZAxis = SpaceCopy.XAxis * SpaceBaseRef.ZAxis.X + SpaceCopy.YAxis * SpaceBaseRef.ZAxis.Y + SpaceCopy.ZAxis * SpaceBaseRef.ZAxis.Z;			
			
			SpaceFinal.M[3][0] = SpaceBaseRef.Origin.X + ( SpaceBaseRef.XAxis | SpaceCopy.Origin );
			SpaceFinal.M[3][1] = SpaceBaseRef.Origin.Y + ( SpaceBaseRef.YAxis | SpaceCopy.Origin );
			SpaceFinal.M[3][2] = SpaceBaseRef.Origin.Z + ( SpaceBaseRef.ZAxis | SpaceCopy.Origin );
			SpaceFinal.M[3][3] = 1.0f;	

			SpaceFinal.M[0][0] = XAxis.X;
			SpaceFinal.M[0][1] = YAxis.X;
			SpaceFinal.M[0][2] = ZAxis.X;
			SpaceFinal.M[0][3] = 0.0f;
			SpaceFinal.M[1][0] = XAxis.Y;
			SpaceFinal.M[1][1] = YAxis.Y;
			SpaceFinal.M[1][2] = ZAxis.Y;
			SpaceFinal.M[1][3] = 0.0f;
			SpaceFinal.M[2][0] = XAxis.Z;
			SpaceFinal.M[2][1] = YAxis.Z;
			SpaceFinal.M[2][2] = ZAxis.Z;
			SpaceFinal.M[2][3] = 0.0f;
		}

		UMaterial*	Material = NULL;
		
		INT LastMaterialIndexSet = -1;
		INT LastTrafoJointSet = -1;
		for( INT SectionIndex = 0; SectionIndex < SkelMesh->LODModels(CurrentLODLevel).RigidSections.Num(); SectionIndex++ )
#endif
			{
#if U2_RETAIL
				FVector Pivot		= Pivots[i];
				FMatrix BoneMatrix	= CachedSpaceBases(i).Matrix() * LocalToWorld;
				FVector Origin		= LocalToWorld.TransformFPlane( FPlane(Pivot,1.f) );

				FVector Axis = BoneMatrix.TransformFPlane( FPlane(1.f,0.f,0.f,0.f) );
				Axis.Normalize();
				LineBatcher.DrawLine( Origin, Origin + Axis*7.f, XColor );

				Axis = BoneMatrix.TransformFPlane( FPlane(0.f,1.f,0.f,0.f) );
				Axis.Normalize();
				LineBatcher.DrawLine( Origin, Origin + Axis*7.f, YColor );

				Axis = BoneMatrix.TransformFPlane( FPlane(0.f,0.f,1.f,0.f) );
				Axis.Normalize();
				LineBatcher.DrawLine( Origin, Origin + Axis*7.f, ZColor );
#else
			FSkelMeshSection& Section = SkelMesh->LODModels(CurrentLODLevel).RigidSections(SectionIndex);						
			INT JointIndex = Section.MaxInfluences; // Re-used as bone index.
			
			// Joint shared between sections - possible when materials differ.
			if( LastTrafoJointSet != JointIndex && SpaceBases.Num() > JointIndex )
			{
				LastTrafoJointSet = JointIndex;
				FMatrix SectionToWorldMatrix = FinalMatrices( JointIndex ) * MeshToWorldMatrix; 
				RI->SetTransform( TT_LocalToWorld, SectionToWorldMatrix );				
#endif
			}
#if !U2_RETAIL
			if( Section.TotalFaces )
			{						
				// Materials shared between sections - possible when joints differ.
				if( Section.MaterialIndex != LastMaterialIndexSet ) 
				{
					LastMaterialIndexSet = Section.MaterialIndex;
					Material = GetMaterial( SkelMesh->MeshMaterials(Section.MaterialIndex).MaterialIndex, Actor );
					if( bDrawWireframe ) 
					{
						DECLARE_STATIC_UOBJECT
						(
							UShader,
							MeshWireframeShader,
							{
								MeshWireframeShader->Wireframe = 1;
#endif
		}
#if U2_RETAIL
		LineBatcher.Flush( 0 );
		RI->SetTransform( TT_LocalToWorld, LocalToWorld );
	}

	if( SceneNode )
	{
		// The visibility bounding box.
		if( SceneNode->Viewport->bShowBounds )
		{
			FLineBatcher LineBatcher( RI, 1 );
			FBox Box = Owner->BoundingBox;
			RI->SetTransform( TT_LocalToWorld, FMatrix::Identity );
			LineBatcher.DrawBox( Box, FColor(72,90,255,255) );
		}

		// The skin's normals (points in wireframe), coloured by the number of influences of their vertex.
		if( SceneNode && SceneNode->Viewport->bShowNormals )
		{
			FLineBatcher LineBatcher( RI, 1 );
			RI->SetTransform( TT_LocalToWorld, FMatrix::Identity );
			if( DebugInfluences.Num() )
			{
				for( INT s=0; s<Mesh->SmoothSections.Num(); s++ )
				{
					INT SectionVerts = Mesh->SmoothSections(s).VertexStream.GetPartialSize();
					for( INT v=0; v<SectionVerts; v++ )
					{
						FLODMeshSection& Section = Mesh->SmoothSections(s);
						FVector Position = Section.VertexStream.Vertices(v).Position;
						INT     Point    = Mesh->Wedges(Section.MinIndex + v).iVertex;
						BYTE    Influences;
						FColor  Color;
						if( Point < DebugInfluences.Num() && Point < LODRequest )
						{
							Influences = DebugInfluences(Point);
							if( Influences == 1 )
								Color = FColor( FPlane(0.f,0.8f,0.f,0.f) );
							else if( Influences == 2 )
								Color = FColor( FPlane(0.8f,0.2f,0.f,0.f) );
							else if( Influences == 3 )
								Color = FColor( FPlane(0.8f,0.f,1.f,0.f) );
							else if( Influences == 4 )
								Color = FColor( FPlane(0.15f,0.75f,1.f,0.f) );
							else if( Influences >= 5 )
								Color = FColor( FPlane(0.9f,0.9f,0.9f,0.f) );
						}
						else Influences = 0;

						APlayerController* ViewActor = SceneNode->Viewport->Actor;
						if( (!ViewActor || (ViewActor->RendMap!=REN_OrthXY && ViewActor->RendMap!=REN_OrthXZ && ViewActor->RendMap!=REN_OrthYZ)) && Influences )
						{
							if( bWire )
							{
								FVector WorldPosition = LocalToWorld.TransformFPlane( FPlane(Position,1.f) );
								LineBatcher.DrawPoint( SceneNode, WorldPosition, Color );
#else
						);

						RI->SetMaterial(MeshWireframeShader);
#endif
							}
							else
							{
#if U2_RETAIL
								FVector Normal = LocalToWorld.TransformFPlane( FPlane(Section.VertexStream.Vertices(v).Normal,0.f) );
								Normal.Normalize();
								FVector WorldPosition = LocalToWorld.TransformFPlane( FPlane(Position,1.f) );
								LineBatcher.DrawLine( WorldPosition, WorldPosition + Normal*3.f, Color );
#else
						RI->SetMaterial( Material );			
#endif
							}
						}
#if !U2_RETAIL
				RI->DrawPrimitive
					( 
					PT_TriangleList,                              // 
					Section.FirstIndex,					          //  First index of this section in the index buffer.
					Section.TotalFaces,                           //  Total faces to be drawn.
					Section.MinIndex,							  //  Lowest used index into the vertex buffer for this section.
					Section.MaxIndex                              //  Highest used index into the vertex buffer for this section.
					);
				
				// Render the projectors hitting the section.
				AActor* ProjectorBase = Owner->Actor->GetProjectorBase();
				if( (ProjectorBase->Projectors.Num() || Projectors) && !SceneNode->Viewport->IsWire() && (SceneNode->Viewport->Actor->ShowFlags & SHOW_Projectors) )
				{
					//#SKEL!-> Move shadow drawing into a per-material re-render instead of per rigidsection- saves material state changes..
					LastMaterialIndexSet = -1; 

					RI->PushState();
					RI->SetZBias(1);
					RI->EnableLighting(0,0);
					for( INT i=0;i<ProjectorBase->Projectors.Num();i++ )
					{
						FProjectorRenderInfo* P = ProjectorBase->Projectors(i);
						if( !P->Render( Owner->Actor->Level->TimeSeconds ) )
						{
							ProjectorBase->Projectors.Remove(i--);
							continue;
#endif
					}
#if !U2_RETAIL
						if( (ExtraFlags&PF_Unlit) && !(P->ProjectorFlags&PRF_ProjectOnUnlit) )
							continue;

						// Setup blending.
						RI->SetMaterial(P->GetMaterial(SceneNode,ProjectorBase,Material));

						RI->DrawPrimitive
						( 
							PT_TriangleList,
							Section.FirstIndex,
							Section.TotalFaces,
							Section.MinIndex,
							Section.MaxIndex
						);
					}

					// Render the dynamic projectors hitting the skeletal mesh section.
					for(TList<FProjectorRenderInfo*>* ProjectorList = Projectors;ProjectorList;ProjectorList = ProjectorList->Next)
					{
						FProjectorRenderInfo*	Projector = ProjectorList->Element;

						if(!Projector->Render( Owner->Actor->Level->TimeSeconds ) || ((ExtraFlags & PF_Unlit) && !(Projector->ProjectorFlags & PRF_ProjectOnUnlit)))
							continue;

						// Render the projector.
						RI->SetMaterial(Projector->GetMaterial(SceneNode,ProjectorBase,Material));

						RI->DrawPrimitive
						(
							PT_TriangleList,
							Section.FirstIndex,
							Section.TotalFaces,
							Section.MinIndex,
							Section.MaxIndex
						);
					}
					RI->PopState();				
#endif
				}
			}
		}
	}

	unclock(RenderCycles);
#if U2_RETAIL
	SKEL_RENDER_STATS->Mesh_RenderCycles += RenderCycles;

	unguard;
}
#undef SKEL_RENDER_STATS

/*-----------------------------------------------------------------------------
	USkeletalMeshInstance: bounds, bones and root motion.
-----------------------------------------------------------------------------*/

// (Stock 0x1042ea00.) Bounds from the reference pose's points, extended (the animations are only linked at run time).
void USkeletalMeshInstance::MeshBuildBounds()
#else
	GStats.DWORDStats( GEngineStats.STATS_Mesh_SkelCycles ) += RenderCycles;
	
	//
    // Debug bone/normal/influence drawing code ( all unlit )
	//

	// Draw skeleton (REND BONE console command) for debugging purposes.
	if( DrawBones )
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::MeshBuildBounds);

	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();

	GWarn->StatusUpdatef( 0, 0, TEXT("Bounding skeletal mesh") );

	Mesh->BoundingBox    = FBox   ( (FVector*)Mesh->Points.GetData(), Mesh->Points.Num() );
	Mesh->BoundingSphere = FSphere( (FVector*)Mesh->Points.GetData(), Mesh->Points.Num() );

	FBox Temp = Mesh->BoundingBox;

	// Tighter: scale up by + S x the distance from the midpoint; conservative bounds for players/models.
	FVector MidMesh = 0.5f*(Temp.Min + Temp.Max);
	Mesh->BoundingBox.Min = Temp.Min + 1.0f*(Temp.Min - MidMesh);
	Mesh->BoundingBox.Max = Temp.Max + 1.0f*(Temp.Max - MidMesh);

	// Tuck up the bottom. - this rarely extends lower than a reference pose's ( having its feet on the floor.)
	Mesh->BoundingBox.Min.Z = Temp.Min.Z + 0.1f*(Temp.Min.Z - MidMesh.Z);

	Mesh->BoundingSphere.W *= 1.4f;

	debugf( NAME_Log, TEXT("BoundingBox (mesh) (%f,%f,%f)-(%f,%f,%f) BoundingSphere (%f,%f,%f) %f"),
		Mesh->BoundingBox.Min.X, Mesh->BoundingBox.Min.Y, Mesh->BoundingBox.Min.Z,
		Mesh->BoundingBox.Max.X, Mesh->BoundingBox.Max.Y, Mesh->BoundingBox.Max.Z,
		Mesh->BoundingSphere.X, Mesh->BoundingSphere.Y, Mesh->BoundingSphere.Z, Mesh->BoundingSphere.W );

	unguard;
}

// (Stock 0x1042dbe0.)
void USkeletalMeshInstance::SetScale( FVector NewScale )
#else
		RI->SetTransform(TT_LocalToWorld,MeshToWorldMatrix); 

		FLineBatcher LineBatcher(RI);

		FVector* Pivots  = &DebugPivots(0);
		INT* ParentIndex = &DebugParents(0);

		// Draw bones - use same trafo already set for the mesh.
		FColor BoneColor = FColor( Actor->bSelected ? FPlane( .3f,1.2f,.3f,0.f ) : FPlane( 2.f,2.f,2.f, 0.f ) );
		for( INT b=0; b< DebugPivots.Num(); b++)
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::SetScale);
	USkeletalMesh* Mesh = (USkeletalMesh*)GetMesh();

	Mesh->Scale = NewScale;
	// Maximum mesh scaling dimension for LOD gauging. Somewhat arbitrary.
	Mesh->MeshScaleMax = Max( Abs(Mesh->Scale.X), Max( Abs(Mesh->Scale.Y), Abs(Mesh->Scale.Z) ) ) * Mesh->BoundingSphere.W * ( 5.0f * 1.0f / 128.0f );
	unguard;
}

// (Stock 0x1042f1e0.) A bone's coordinates in world space; the pose is brought up to date first. (The rotation
// from CachedSpaceBases, the origin from SpaceBases.)
FCoords USkeletalMeshInstance::GetBoneCoords( DWORD BoneIdx )
#else
			if( ParentIndex[b] != b )
#endif
{
	// Evaluate skeleton if not already present / updated.
#if U2_RETAIL
	if( !CachedSpaceBases.Num() || (LastGTicks < GTicks) )
	{
		AActor* Owner = GetActor();
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_BonesOnly );
#else
				FVector B1 = Pivots[b]; //.TransformPointBy(LocalCoords);
				FVector B2 = Pivots[ParentIndex[b]];//.TransformPointBy(LocalCoords);				
				LineBatcher.DrawLine(B1,B2,BoneColor);
#endif
		}
	}

#if U2_RETAIL
	if( CachedSpaceBases.Num() && BoneIdx < (DWORD)CachedSpaceBases.Num() )
#else
		if( DebugPivots.Num() )
#endif
	{
#if U2_RETAIL
		FMatrix MeshToWorldMatrix = MeshToWorld();
		FMatrix JointMatrix = CachedSpaceBases(BoneIdx).Matrix();
#else
			FVector B1 =  FVector(0.0f,0.0f,0.0f);
			FVector B2 =  Pivots[0];
			LineBatcher.DrawLine( B1,B2, FColor( 220,0,245,0 ) );
		}

		LineBatcher.Flush();
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);

		FColor RedColor   = FColor( FPlane(1.0f,0.0f,0.0f,0.f) );
		FColor GreenColor = FColor( FPlane(0.0f,1.0f,0.0f,0.f) );
		FColor BlueColor  = FColor( FPlane(0.0f,0.0f,1.0f,0.f) );

		// Draw coordinate axi
		for( INT b=0; b< DebugPivots.Num(); b++)
		{		
			if( ( ParentIndex[b] != b ) && SpaceBases.Num()>= DebugPivots.Num() )
			{
				FVector B1 = Pivots[b]; 

				// Now for each node, draw a tiny XYZ axis system.
				FMatrix JointMatrix =  SpaceBases(b).Matrix();
#endif
		JointMatrix = JointMatrix * MeshToWorldMatrix;

#if U2_RETAIL
		FVector Origin, XAxis, YAxis, ZAxis, Axis = FVector(1.0f,0.0f,0.0f);
		XAxis = JointMatrix.TransformNormal( Axis );
		XAxis.Normalize();
#else
				FVector B2;
				B1 = MeshToWorldMatrix.TransformFVector( B1 );

				// X-axis - red
				FVector Axis = FVector(1.0f,0.0f,0.0f);
				Axis = JointMatrix.TransformNormal( Axis ); // Axis.TransformVectorBy( JointTrafo );   
				Axis.Normalize();									
				B2 = B1 + Axis * 7.0f; 
				LineBatcher.DrawLine(B1,B2,RedColor);
#endif

		Axis = FVector(0.0f,1.0f,0.0f);
#if U2_RETAIL
		YAxis = JointMatrix.TransformNormal( Axis );
		YAxis.Normalize();
#else
				Axis = JointMatrix.TransformNormal( Axis ); // Axis.TransformVectorBy( JointTrafo ); 				
				Axis.Normalize();
				B2 = B1 + Axis * 7.0f;
				LineBatcher.DrawLine(B1,B2,GreenColor);		
#endif

		Axis = FVector(0.0f,0.0f,1.0f);
#if U2_RETAIL
		ZAxis = JointMatrix.TransformNormal( Axis );
		ZAxis.Normalize();

		Origin = MeshToWorldMatrix.TransformFVector( SpaceBases(BoneIdx).Origin );

		return FCoords( Origin, XAxis, YAxis, ZAxis );
	}
	else
		return GMath.UnitCoords;
}

// (Stock 0x1042f8a0.) The coordinates of a tag's bone (as of the last pose; not brought up to date).
FCoords USkeletalMeshInstance::GetTagCoords( FName TagAlias )
{
	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();

	FName BoneName = NAME_None;
	for( INT i=0; i<Mesh.TagAliases.Num(); i++ )
	{
		if( Mesh.TagAliases(i) == TagAlias )
		{
			BoneName = Mesh.TagNames(i);
			break;
#else
				Axis = JointMatrix.TransformNormal( Axis ); // Axis.TransformVectorBy( JointTrafo ); 				
				Axis.Normalize();
				B2 = B1 + Axis * 7.0f;
				LineBatcher.DrawLine(B1,B2,BlueColor);				
#endif
		}
	}
#if U2_RETAIL
	INT BoneIdx = MatchRefBone( BoneName );

	if( (BoneIdx > -1) && CachedSpaceBases.Num() && BoneIdx < CachedSpaceBases.Num() )
		return CachedSpaceBases(BoneIdx) * CachedMeshTrafo;
	else
		return GMath.UnitCoords;
#else
		LineBatcher.Flush();
		RI->SetTransform(TT_LocalToWorld,MeshToWorldMatrix); // Restore.
#endif
}

// (Stock 0x1042f830.)
#if U2_RETAIL
FRotator USkeletalMeshInstance::GetBoneRotation( FName BoneName, INT Space )
#else
	if( SceneNode && SceneNode->Viewport->bShowBounds )
#endif
{
#if U2_RETAIL
	INT BoneIdx = MatchRefBone( BoneName );
	if( BoneIdx < 0 )
#else
		FLineBatcher LineBatcher(RI);
		FBox BoundBox = Owner->BoundingBox; // Bounding box in world space.
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		LineBatcher.DrawBox( BoundBox, FColor(72,90,255) );
		LineBatcher.DrawCircle( Owner->BoundingSphere, FVector(1,0,0), FVector(0,1,0), FColor(72,90,255), Owner->BoundingSphere.W, 16 );
		LineBatcher.DrawCircle( Owner->BoundingSphere, FVector(1,0,0), FVector(0,0,1), FColor(72,90,255), Owner->BoundingSphere.W, 16 );
		LineBatcher.DrawCircle( Owner->BoundingSphere, FVector(0,1,0), FVector(0,0,1), FColor(72,90,255), Owner->BoundingSphere.W, 16 );
		LineBatcher.Flush();
	}
	
	FVector UseScale = SkelMesh->Scale * Actor->DrawScale3D * Actor->DrawScale;

	// Collision geometry drawing. Only supported if draw scale is uniform.
	if( UseScale.IsUniform() &&
		SceneNode && 
		SceneNode->Viewport && 
		SceneNode->Viewport->Actor && 
		SceneNode->Viewport->Actor->ShowFlags & SHOW_Collision )
#endif
	{
#if U2_RETAIL
		debugf( TEXT("GetBoneRotation: Bone [%s] not found in skeleton."), *BoneName );
		return FRotator(0,0,0);
#else
		FColor CollisionColor = FColor(72,255,180);

		FLineBatcher LineBatcher(RI);
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);

		for( INT i=0; i<SkelMesh->BoneCollisionSpheres.Num(); i++ )
		{
			FSkelBoneSphere* s = &SkelMesh->BoneCollisionSpheres(i);

			// Find the bone this collision sphere is for.
			INT BoneIx = MatchRefBone(*(s->BoneName));
			if(BoneIx == INDEX_NONE)
				continue;

			FMatrix BoneMatrix = SpaceBases(BoneIx).Matrix() * MeshToWorldMatrix; // Bone -> World TM
			FMatrix BoneMatrix2 = SpaceBases(BoneIx).Matrix().Inverse() * MeshToWorldMatrix;

			BoneMatrix.M[3][0] = BoneMatrix2.M[3][0];
			BoneMatrix.M[3][1] = BoneMatrix2.M[3][1];
			BoneMatrix.M[3][2] = BoneMatrix2.M[3][2];

			BoneMatrix.RemoveScaling();

			FVector WorldCollOrigin = BoneMatrix.TransformFVector( s->Offset * UseScale ); // Transform collision prim into world space
			
			// Draw 2 circles to indicate sphere
			LineBatcher.DrawCircle( WorldCollOrigin, FVector(1,0,0), FVector(0,1,0), CollisionColor, s->Radius * UseScale.X, 16 );
			LineBatcher.DrawCircle( WorldCollOrigin, FVector(1,0,0), FVector(0,0,1), CollisionColor, s->Radius * UseScale.X, 16 );
			LineBatcher.DrawCircle( WorldCollOrigin, FVector(0,1,0), FVector(0,0,1), CollisionColor, s->Radius * UseScale.X, 16 );
			LineBatcher.Flush();
#endif
	}
#if U2_RETAIL
	return GetBoneRotation( (DWORD)BoneIdx, Space );
}

// (Stock 0x1042f740.) Rotation: separate since it needs special handling that's cumbersome in script.
FRotator USkeletalMeshInstance::GetBoneRotation( DWORD BoneIdx, INT Space )
#else
		for( INT i=0; i<SkelMesh->BoneCollisionBoxes.Num(); i++ )
#endif
{
	// Evaluate skeleton if not already present / updated.
#if U2_RETAIL
	if( !CachedSpaceBases.Num() || (LastGTicks < GTicks) )
#else
			FSkelBoneBox* b = &SkelMesh->BoneCollisionBoxes(i);

			// Find the bone this collision sphere is for.
			INT BoneIx = MatchRefBone(*(b->BoneName));
			if(BoneIx == INDEX_NONE)
				continue;

			FMatrix BoneMatrix = SpaceBases(BoneIx).Matrix() * MeshToWorldMatrix; // Bone -> World TM
			FMatrix BoneMatrix2 = SpaceBases(BoneIx).Matrix().Inverse() * MeshToWorldMatrix;

			BoneMatrix.M[3][0] = BoneMatrix2.M[3][0];
			BoneMatrix.M[3][1] = BoneMatrix2.M[3][1];
			BoneMatrix.M[3][2] = BoneMatrix2.M[3][2];

			BoneMatrix.RemoveScaling();

			// Draw box (transform from bone space to world space)
			FVector	B[2],P,Q;
			int j,k;

			// Top left/bottom right corner.
			B[0] = (b->Offset - b->Radii) * UseScale;
			B[1] = (b->Offset + b->Radii) * UseScale;

			for( j=0; j<2; j++ ) 
#endif
	{
#if U2_RETAIL
		AActor* Owner = GetActor();
		if( Owner )
#else
				for( k=0; k<2; k++ )
#endif
		{
#if U2_RETAIL
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_BonesOnly );
#else
					P.X=B[j].X; Q.X=B[j].X;
					P.Y=B[k].Y; Q.Y=B[k].Y;
					P.Z=B[0].Z; Q.Z=B[1].Z;
					LineBatcher.DrawLine( BoneMatrix.TransformFVector(P), BoneMatrix.TransformFVector(Q), CollisionColor );

					P.Y=B[j].Y; Q.Y=B[j].Y;
					P.Z=B[k].Z; Q.Z=B[k].Z;
					P.X=B[0].X; Q.X=B[1].X;
					LineBatcher.DrawLine( BoneMatrix.TransformFVector(P), BoneMatrix.TransformFVector(Q), CollisionColor );

					P.Z=B[j].Z; Q.Z=B[j].Z;
					P.X=B[k].X; Q.X=B[k].X;
					P.Y=B[0].Y; Q.Y=B[1].Y;
					LineBatcher.DrawLine( BoneMatrix.TransformFVector(P), BoneMatrix.TransformFVector(Q), CollisionColor );
#endif
		}
	}
#if U2_RETAIL
	if( CachedSpaceBases.Num() && BoneIdx < (DWORD)CachedSpaceBases.Num() )
	{
		// Construct global.
		FCoords Cached = CachedSpaceBases(BoneIdx).Transpose();
		FCoords LocalSpace = Cached * CachedMeshTrafo;
		return LocalSpace.OrthoRotation();
	}
	else
	{
		return FRotator(0,0,0);
#else
			LineBatcher.Flush();
#endif
	}
}

// (Stock 0x1042d000.) Retrieve the rotation since the last lock directly from the root bone animation.
#if U2_RETAIL
FRotator USkeletalMeshInstance::GetRootRotation()
{
	// Update RootRotation directly from root track via calling GetFrame.
	if( bRootTrafoStale )
	{
		AActor* Owner = GetActor();
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly );
		}
	}
	return RootRotation;
}

// (Stock 0x1042cfa0.) Retrieve the location since the last lock directly from the root bone animation.
FVector USkeletalMeshInstance::GetRootLocation()
#else
#ifdef WITH_KARMA
	if(SkelMesh->KPhysicsProps)
	{
		// For in-game, draw the actual model
		McdModelID model = Actor->getKModel();
		if( model )
		{
			KModelDraw(model, KGData->DebugDrawOpt, KLineDraw);
		}
		// This is mostly for editor where we dont instance the model
		else if( SceneNode && SceneNode->Viewport && SceneNode->Viewport->Actor )
		{
			RI->SetTransform( TT_LocalToWorld, Actor->LocalToWorld() );
			SkelMesh->KPhysicsProps->Draw(RI, SceneNode->Viewport->Actor->ShowFlags);
		}
	}
#endif

	// Normals/influence-colors drawing.
	if( bDisplayNormals && DebugInfluences.Num() && !SceneNode->Viewport->IsOrtho())
#endif
{
	// Update RootLocation directly from root track via calling GetFrame.
#if U2_RETAIL
	if( bRootTrafoStale )
#else
		if( !DrawSkin ) 
#endif
	{
#if U2_RETAIL
		AActor* Owner = GetActor();
		if( Owner )
#else
			if( SkelMesh->LODModels.Num() && ( SkelMesh->LODModels(CurrentLODLevel).SmoothStreamWedges > 0 ) )
#endif
		{
#if U2_RETAIL
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly );
#else
				TArray <FAnimMeshVertex> NewVerts;
				INT VertCount = SkelMesh->LODModels(CurrentLODLevel).SmoothStreamWedges;
				NewVerts.AddZeroed( VertCount );																
				ComputeSkinVerts( SkelMesh, this, &NewVerts(0), sizeof(FAnimMeshVertex), VertCount );
				NewVerts.Empty();
#endif
		}
	}
#if U2_RETAIL
	return RootLocation;
#else
		FLineBatcher LineBatcher(RI);
		//RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		RI->SetTransform(TT_LocalToWorld, MeshToWorldMatrix);
		for(INT i=0; i<DebugInfluences.Num(); i++)
		{
			// Original 3d index: gleam from SkelMesh->Wedges.				
			INT VertInfluences = DebugInfluences(i).InfluenceCount;

			FColor Color;
			if( VertInfluences==1 )
				Color = FPlane( 0.f,0.8f,0.f,0.f );  // Green for single influence.
			else if( VertInfluences==2 )
				Color = FPlane( 0.8f,0.2f,0.f,0.f ); // Red for two.
			else if( VertInfluences==3 )
				Color = FPlane( 0.8f,0.f,1.f,0.f );  // Pink for three.
			else if( VertInfluences==4 )				
				Color = FPlane(0.15f,0.75f,1.f,0.f); // Light blue.
			else if( VertInfluences>=5 )
				Color = FPlane(0.9f,0.9f,0.9f,0.f);  // White for 5 +...  using this many links is often unnecessary.
							
			// Draw small influence-colored normal linesegments.
			// #TODO - scale the normals to a reasonable screensize regardless of mesh distance ?						
			FVector &Point = DebugInfluences(i).Vertex;
			FVector Norm =  DebugInfluences(i).Normal; 
			// Normalize and scale down a bit. // Norm.Normalize();
			FLOAT SquareSum = Norm.X*Norm.X+Norm.Y*Norm.Y+Norm.Z*Norm.Z;
			if( SquareSum >= SMALL_NUMBER )
			{
				FLOAT Scale = 0.35f/appSqrt(SquareSum);
				Norm.X *= Scale; 
				Norm.Y *= Scale; 
				Norm.Z *= Scale;
#endif
}

// (Stock 0x1042d060.) The root track is brought up to date; the rotation delta itself is not implemented (zero).
#if U2_RETAIL
FRotator USkeletalMeshInstance::GetRootRotationDelta()
#else
			LineBatcher.DrawLine(Point,Point+Norm,Color);
			// Draw little squares in wireframe mode.
			// if( bDrawWireframe )LineBatcher.DrawPoint( SceneNode, Point, Color );											
		}						
		LineBatcher.Flush();
	} 		

	// Actor's light debugging
	// #SKEL - this bone # criterium helps focus on player lighting - still a hack, though.	
	if( (SceneNode->Viewport->Actor->GetLevel()->Engine->StatFlags & STAT_ShowLightStats) && (NumHardwareLights>0) && (SkelMesh->RefSkeleton.Num() > 30) &&  SceneNode && SceneNode->Viewport ) 
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::GetRootRotationDelta);
	if( bRootTrafoStale )
#else
		if( Blends.Num() && SceneNode->Viewport->Canvas )
#endif
	{
#if U2_RETAIL
		AActor* Owner = GetActor();
		if( Owner )
#else
			UCanvas* Canvas = SceneNode->Viewport->Canvas;
			FString	LightString;			
			LightString = FString::Printf(TEXT(" Lighting - mesh:%s actor:%s sphereradius %f "), SkelMesh->GetName(), AnimOwner->GetName(), LightSphere.W ); //#SKEL
			
			Canvas->CurY += 16; //skip line

			DrawStat(Canvas, FColor(255,255,0),4,TEXT("%s"),*LightString); //Title string

			Canvas->CurY += 3;
			INT Number = 0;
			INT LightsLimit = Actor->MaxLights; 
			INT	NumHardwareLights = 0;

			for(TList<FDynamicLight*>* LightList = Lights;LightList && NumHardwareLights < LightsLimit;LightList = LightList->Next)
#endif
		{
#if U2_RETAIL
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly );
#else
				if( LightList->Element && LightList->Element->Actor )
				{
					FLOAT OurDistance =  FDist( LightList->Element->Position, (FVector)LightSphere ); // Actor->Location );
					
					LightString = FString::Printf(TEXT("[%i]{%2i}(%s) Rad %4.4f Col %3.2f %3.2f %3.2f Alph %4.4f Dst %4.5f Ky %i br %3.2f"), 
						        Number, 
								LightList->Element->Actor->LightEffect,
								LightList->Element->Actor->GetName(), 
								LightList->Element->Radius,
								LightList->Element->Color.X,
								LightList->Element->Color.Y,
								LightList->Element->Color.Z,
								LightList->Element->Alpha,
								OurDistance,								
								LightList->Element->SortKey,
								LightList->Element->Actor->LightBrightness
								);

					DrawStat(Canvas,FColor(255,255,0),4,TEXT("%s"),*LightString);
#endif
		}
#if U2_RETAIL
	}
	FRotator OutRot = FRotator(0,0,0);
	return OutRot;
	unguard;
}

// (Stock 0x1042f980.) Retrieve location since last retrieval OR lock.
FVector USkeletalMeshInstance::GetRootLocationDelta()
{
	guard(USkeletalMeshInstance::GetRootLocationDelta);
	if( bRootTrafoStale )
	{
		AActor* Owner = GetActor();
		if( Owner )
		{
			INT DummyVerts;
			GetFrame( Owner, NULL, NULL, 0, DummyVerts, GF_RootOnly );
		}
	}

	FVector OutLoc = RootLocation - LastRootLocation;
	LastRootLocation = RootLocation;

	if( bRelockRoot )
		LockRootMotion(1);

	return OutLoc;
	unguard;
}

// (Stock 0x1042d120.) Locks the current setup of turning raw root motion into world motion. Retail: one mode only
// (no separate cinematic lock).
UBOOL USkeletalMeshInstance::LockRootMotion( INT Lock )
{
	guard(USkeletalMeshInstance::LockRootMotion);

	RootMotionMode = Lock;
	bRootTrafoStale = 1;
	PrevFrame = 0.0f;

	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();
	AActor* Owner = GetActor();
	if( !Owner )
		return 0;

	FScale SkeletalScale = FScale( Mesh.Scale * Owner->DrawScale * Owner->DrawScale3D, 0.0f, SHEER_None );
	LockedLocalTrafo = GMath.UnitCoords * ( Owner->Location + Owner->PrePivot ) * Owner->Rotation * Mesh.RotOrigin * SkeletalScale;

	// Get and lock current location.
	GetRootLocation();
	LastRootLocation = RootLocation;	// Current actor pos is 'relative 0' again.
	LockedRootTrafo  = NewRootRaw;		// Raw root bone FCoords.
	PrevRootTrafo    = NewRootTrafo;	// Cooked root trafo.
	LastRootRotation = RootRotation;	// Rotation update.

	bRelockRoot = 0;
	return 1;
	unguard;
}

// (Stock 0x1042faa0.)
UBOOL USkeletalMeshInstance::EnableChannelNotify( INT Channel, INT Switch )
{
	guard(USkeletalMeshInstance::EnableChannelNotify);
	if( !ValidateAnimChannel(Channel) )
		return 0;
	Blends( Channel ).bNotifyIgnore = !Switch;
	return 1;
	unguard;
}

// (Stock 0x1042dae0.) A bone by name, or by a tag's alias for it.
INT USkeletalMeshInstance::MatchRefBone( FName StartBoneName )
{
	USkeletalMesh& Mesh = *(USkeletalMesh*)GetMesh();
	INT Bone = -1;
	if( StartBoneName != NAME_None )
	{
		// Match possible 'attachtag' bone names first.
		for( INT t=0; t<Mesh.TagAliases.Num(); t++ )
		{
			if( StartBoneName == Mesh.TagAliases(t) )
			{
				StartBoneName = Mesh.TagNames(t);
				break;
			}
		}
		// Search though regular bone names.
		for( INT p=0; p<((USkeletalMesh*)GetMesh())->RefSkeleton.Num(); p++ )
		{
			if( ((USkeletalMesh*)GetMesh())->RefSkeleton(p).Name == StartBoneName )
			{
				Bone = p;
				break;
#else
				Number++;
#endif
			}
		}
	}
#if U2_RETAIL
	return Bone;
}

// (Stock 0x1042dcf0.) Note: channel 0 is the base channel.
UBOOL USkeletalMeshInstance::ValidateAnimChannel( INT TestChannel )
{
	if( TestChannel > MAXSKELANIMCHANNELS || TestChannel < 0 )
		return 0; // Arbitrary limit.

	// Make sure up to TestChannel channels are allocated but no more.
	if( Blends.Num() <= TestChannel )
	{
		while( Blends.Num() <= TestChannel )
			Blends.AddZeroed(1);
		Blends.Shrink();
	}
	return 1;
}

// (Stock 0x1042e350.)
UBOOL USkeletalMeshInstance::SetBoneScale( INT Slot, FLOAT BoneScale, FName BoneName )
{
	guard(USkeletalMeshInstance::SetBoneScale);

	if( (Slot < 0) || (Slot > MAXSKELBONESCALERS) )
		return 0; // Arbitrary limit.

	if( Scalers.Num() <= Slot )
	{
		while( Scalers.Num() <= Slot )
		{
			// Add empty scalers.
			Scalers.AddZeroed(1);
			Scalers(Scalers.Num()-1).Bone = -1;
		}
		Scalers.Shrink();
	}

	// Set or clear the bone scaler.
	if( (BoneScale == 1.0f) || (BoneName == NAME_None) )
	{
		// Erase scaler.
		Scalers(Slot).Bone = -1;
		Scalers(Slot).BoneName = NAME_None;
	}
	else
	{
		INT StartBone = MatchRefBone( BoneName );
		if( StartBone >= 0 )
		{
			// Located bone.
			Scalers(Slot).Bone         = StartBone;
			Scalers(Slot).BoneName     = BoneName;
			Scalers(Slot).ScaleUniform = BoneScale;
		}
	}
	return 1;
	unguard;
}

// (Stock 0x1042e4d0.)
UBOOL USkeletalMeshInstance::SetBoneLocation( FName BoneName, FVector BoneTrans, FLOAT Alpha )
{
	if( Directors.Num() >= MAXSKELBONEMOVERS )
		return 0; // Arbitrary limit.

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		for( INT t=0; t<Directors.Num(); t++ )
		{
			if( Directors(t).BoneName == BoneName )
			{
				ThisDir = t;
				break;
			}
		}
		if( ThisDir < 0 )
		{
			// New bone controller.
			ThisDir = Directors.Num();
			Directors.Add();
			Directors(ThisDir).BoneName  = BoneName;
			Directors(ThisDir).TurnAlpha = 0.0f;
			Directors(ThisDir).Bone      = StartBone;
		}
		Directors(ThisDir).TransAlpha = Alpha;
		Directors(ThisDir).Trans      = BoneTrans;
		return 1;
	}
	return 0;
}

// (Stock 0x1042e5c0.)
UBOOL USkeletalMeshInstance::SetBoneRotation( FName BoneName, FRotator BoneTurn, INT Space, FLOAT Alpha )
{
	if( Directors.Num() >= MAXSKELBONEMOVERS )
		return 0; // Arbitrary limit.

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		for( INT t=0; t<Directors.Num(); t++ )
		{
			if( Directors(t).BoneName == BoneName )
			{
				ThisDir = t;
				break;
			}
		}
		if( ThisDir < 0 )
		{
			// New bone controller.
			ThisDir = Directors.Num();
			Directors.Add();
			Directors(ThisDir).BoneName   = BoneName;
			Directors(ThisDir).TransAlpha = 0.0f;
			Directors(ThisDir).Bone       = StartBone;
		}
		Directors(ThisDir).Flags     = Space; // 0=local 1=global 2=refpose space.
		Directors(ThisDir).TurnAlpha = Alpha;
		Directors(ThisDir).Turn      = BoneTurn;
		return 1;
	}
	return 0;
}

// (Stock 0x1042e6b0.) Set a bone direction in worldspace.
UBOOL USkeletalMeshInstance::SetBoneDirection( FName BoneName, FRotator BoneTurn, FVector BoneTrans, FLOAT Alpha )
{
	if( WorldSpacers.Num() >= MAXSKELBONEMOVERS )
		return 0; // Arbitrary limit.

	INT StartBone = MatchRefBone( BoneName );
	if( StartBone >= 0 )
	{
		INT ThisDir = -1;
		// Existing controller?
		for( INT t=0; t<WorldSpacers.Num(); t++ )
		{
			if( WorldSpacers(t).BoneName == BoneName )
			{
				ThisDir = t;
				break;
			}
		}
		if( ThisDir < 0 )
		{
			// New bone controller.
			ThisDir = WorldSpacers.Num();
			WorldSpacers.Add();
			WorldSpacers(ThisDir).BoneName   = BoneName;
			WorldSpacers(ThisDir).TransAlpha = 0.0f;
			WorldSpacers(ThisDir).Bone       = StartBone;
		}
		WorldSpacers(ThisDir).Flags      = 0;
		WorldSpacers(ThisDir).TurnAlpha  = Alpha;
		WorldSpacers(ThisDir).TransAlpha = Alpha;
		WorldSpacers(ThisDir).Turn       = BoneTurn;
		WorldSpacers(ThisDir).Trans      = BoneTrans;
		return 1;
	}
	return 0;
}

/*-----------------------------------------------------------------------------
	USkeletalMeshInstance: channel accessors.
-----------------------------------------------------------------------------*/

// (Stock 0x10430170.) Multiplies the animator-defined rate.
void USkeletalMeshInstance::SetAnimRate( INT Channel, FLOAT NewRate )
{
	guard(USkeletalMeshInstance::SetAnimRate);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);
	Blend->AnimRate = NewRate * Blend->OrigRate;
	unguard;
}

// (Stock 0x10430210: its guard is SetAnimRate's name.) Overrides whatever the animation's rate was.
void USkeletalMeshInstance::ForceAnimRate( INT Channel, FLOAT NewRate )
{
	guard(USkeletalMeshInstance::SetAnimRate);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);
	Blend->AnimRate = NewRate;
	unguard;
}

// (Stock 0x10430380.)
FLOAT USkeletalMeshInstance::GetBlendAlpha( INT Channel )
{
	guard(USkeletalMeshInstance::GetBlendAlpha);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return 0.f;
	MeshAnimChannel* Blend = &Blends(Channel);
	return Blend->BlendAlpha;
	unguard;
}

// (Stock 0x104302b0.)
void USkeletalMeshInstance::SetBlendAlpha( INT Channel, FLOAT NewAlpha )
{
	guard(USkeletalMeshInstance::SetBlendAlpha);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);
	Blend->BlendAlpha = Clamp( NewAlpha, 0.f, 1.f );
	unguard;
}

// (Stock 0x104304d0.)
FLOAT USkeletalMeshInstance::GetAnimFrame( INT Channel )
{
	guard(USkeletalMeshInstance::GetAnimFrame);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return 0.f;
	MeshAnimChannel* Blend = &Blends(Channel);
	return Blend->AnimFrame;
	unguard;
}

// (Stock 0x10430430.) NewFrame in the 0-1 range.
void USkeletalMeshInstance::SetAnimFrame( INT Channel, FLOAT NewFrame )
{
	guard(USkeletalMeshInstance::SetAnimFrame);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);
	Blend->AnimFrame = NewFrame;
#endif
	unguard;
}

// (Stock 0x10430060.)
void USkeletalMeshInstance::CopyAnimation( INT SrcChannel, INT DestChannel )
{
	guard(USkeletalMeshInstance::CopyAnimation);

	if( (SrcChannel < 0) || (SrcChannel >= Blends.Num()) || (DestChannel < 0) )
		return;
	if( !ValidateAnimChannel( DestChannel ) )
		return;

	MeshAnimChannel* SrcBlend  = &Blends(SrcChannel);
	MeshAnimChannel* DestBlend = &Blends(DestChannel);

	DestBlend->AnimSequence  = SrcBlend->AnimSequence;
	DestBlend->MeshAnimIndex = SrcBlend->MeshAnimIndex;

	DestBlend->AnimRate      = SrcBlend->AnimRate;
	DestBlend->OrigRate      = SrcBlend->OrigRate;
	DestBlend->AnimFrame     = SrcBlend->AnimFrame;
	DestBlend->BlendAlpha    = SrcBlend->BlendAlpha;
	DestBlend->AnimLast      = SrcBlend->AnimLast;
	DestBlend->bAnimNotify   = SrcBlend->bAnimNotify;
	DestBlend->bAnimFinished = SrcBlend->bAnimFinished;
	DestBlend->bAnimLoop     = SrcBlend->bAnimLoop;
	DestBlend->TweenRate     = SrcBlend->TweenRate;
	DestBlend->OldAnimRate   = SrcBlend->OldAnimRate;

	DestBlend->bTimedBlend         = SrcBlend->bTimedBlend;
	DestBlend->BlendTargetAlpha    = SrcBlend->BlendTargetAlpha;
	DestBlend->BlendTargetInterval = SrcBlend->BlendTargetInterval;

	unguard;
}
#if !U2_RETAIL
void USkeletalMeshInstance::SetAnimRate(INT Channel, FLOAT NewRate)
{
	guard(USkeletalMeshInstance::SetAnimRate);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel *Blend = &Blends(Channel);
	
	//debugf(TEXT(">>SetAnimRATE: Channel %i  Rate %f  Mesh: %s  Origrate: %f OldAnimRate %f"),Channel,NewRate,GetMesh()->GetName(),Blend->OrigRate,Blend->OldAnimRate ); 

	Blend->AnimRate = NewRate * Blend->OrigRate; 
	unguard;
}

//
// ForceAnimRate - overrides whatever the animation's rate was.
//
void USkeletalMeshInstance::ForceAnimRate(INT Channel, FLOAT NewRate)
{
	guard(USkeletalMeshInstance::ForceAnimRate);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel *Blend = &Blends(Channel);
	
	Blend->AnimRate = NewRate; 
	unguard;
}

void USkeletalMeshInstance::SetBlendAlpha(INT Channel, FLOAT NewAlpha)
{
	guard(USkeletalMeshInstance::SetBlendAlpha);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel *Blend = &Blends(Channel);

	Blend->BlendAlpha = Clamp(NewAlpha,0.f,1.f);
	unguard;
}

FLOAT USkeletalMeshInstance::GetBlendAlpha(INT Channel)
{
	guard(USkeletalMeshInstance::GetBlendAlpha);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return 0.f;
	MeshAnimChannel *Blend = &Blends(Channel);
	return Blend->BlendAlpha;
	unguard;
}

void USkeletalMeshInstance::SetAnimFrame(INT Channel, FLOAT NewFrame, INT UnitFlag )
{
	guard(USkeletalMeshInstance::SetAnimFrame);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel *Blend = &Blends(Channel);

	if( UnitFlag == 0)
	{
		// NewFrame in 0-1 range
		Blend->AnimFrame = NewFrame;
	}
	else
	{
		// NewFrame in 0-(TotalFrames-1) range, where the interfalc (TotalFrames-2)  up to (TotalFrames-1) cycles the pose from the last frame to the first..
		FLOAT NumFrames = AnimGetFrameCount( GetAnimNamed( Blend->AnimSequence ) );		
		Blend->AnimFrame = (NumFrames >= 1.0f) ? NewFrame/(NumFrames-1.0f) : NewFrame ;
	}
	unguard;
}

FLOAT USkeletalMeshInstance::GetAnimFrame(INT Channel)
{
	guard(USkeletalMeshInstance::GetAnimFrame);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return 0.f;
	MeshAnimChannel *Blend = &Blends(Channel);
	return Blend->AnimFrame;
	unguard;
}
#endif

// (Stock 0x10430580.) Change the blendalpha in the specified channel by StepSize towards the GoalAlpha.
void USkeletalMeshInstance::UpdateBlendAlpha( INT Channel, FLOAT GoalAlpha, FLOAT StepSize )
{
	guard(USkeletalMeshInstance::UpdateBlendAlpha);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);

	if( Abs(Blend->BlendAlpha - GoalAlpha) <= StepSize )
	{
		Blend->BlendAlpha = GoalAlpha;
		return;
	}
	if( GoalAlpha > Blend->BlendAlpha )
		Blend->BlendAlpha += StepSize;
	else
		Blend->BlendAlpha -= StepSize;
	unguard;
}
#if !U2_RETAIL
void USkeletalMeshInstance::SetAnimSequence(INT Channel, FName NewSequence)
{
	guard(USkeletalMeshInstance::SetAnimSequence);

	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel *Blend = &Blends(Channel);

	Blend->AnimSequence = NewSequence;	
	HMeshAnim InAnim = GetAnimNamed( NewSequence );
	// Important to update OrigRate with _any_ change of aequence being played.
	if( InAnim )
		Blend->OrigRate = AnimGetRate( InAnim) / AnimGetFrameCount( InAnim );
	else 
		Blend->OrigRate = 0.0f; 

	unguard;
}
#endif

// (Stock 0x10430740.)
FName USkeletalMeshInstance::GetAnimSequence( INT Channel )
{
	guard(USkeletalMeshInstance::GetAnimSequence);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return NAME_None;
	MeshAnimChannel* Blend = &Blends(Channel);
	return Blend->AnimSequence;
	unguard;
}

// (Stock 0x10430650.)
#if U2_RETAIL
void USkeletalMeshInstance::SetAnimSequence( INT Channel, FName NewSeq )
#else
void USkeletalMeshInstance::BlendToAlpha(INT Channel, FLOAT TargetAlpha, FLOAT TimeInterval)
#endif
{
#if U2_RETAIL
	guard(USkeletalMeshInstance::SetAnimSequence);
	if( (Channel < 0) || (Channel >= Blends.Num()) )
		return;
	MeshAnimChannel* Blend = &Blends(Channel);

	Blend->AnimSequence = NewSeq;
	HMeshAnim InAnim = GetAnimNamed( NewSeq );
	// Important to update OrigRate with _any_ change of sequence being played.
	if( InAnim )
		Blend->OrigRate = AnimGetRate( InAnim ) / AnimGetFrameCount( InAnim );
	else
		Blend->OrigRate = 0.0f;
	unguard;
}

// (Stock 0x10430800.)
void USkeletalMeshInstance::BlendToAlpha( INT Channel, FLOAT DestAlpha, FLOAT TimeInterval )
{
	guard(USkeletalMeshInstance::BlendToAlpha);
#else
	guard(USkeletalMeshInstance::BlendToAlpha)
#endif
	if( ((Channel < 0) || (Channel >= Blends.Num())) && (TimeInterval >= 0.f) )
		return;

	MeshAnimChannel* Blend = &Blends(Channel);
#if U2_RETAIL
	Blend->BlendTargetAlpha    = DestAlpha;
#else
	Blend->BlendTargetAlpha = TargetAlpha;
#endif
	Blend->BlendTargetInterval = TimeInterval;
#if U2_RETAIL
	Blend->bTimedBlend         = 1;
#else
	Blend->bTimedBlend = true;
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	USkeletalMesh.
-----------------------------------------------------------------------------*/

// (Stock 0x10435c40.) Once per mesh: the normals (as points moved along them, for the skinning) and each smooth
// section's vertex stream with the wedges' texture coordinates (the skinning fills in positions and normals).
#if U2_STOCK_ABI
static_assert( __builtin_offsetof(FLODMeshSection,VertexStream)+__builtin_offsetof(FAnimMeshVertexStream,Revision)==0x30, "the stock RenderPreProcess clears the stream's Revision (section +0x30)" );
#endif
#if U2_RETAIL
INT USkeletalMesh::RenderPreProcess()
#else
UBOOL USkeletalMesh::SetAttachmentLocation(AActor * Actor, AActor *AttachedActor)
#endif
{
#if U2_RETAIL
	guard(USkeletalMesh::RenderPreProcess);

	if( NormalPoints.Num() )
		return 0;

	NormalPoints.Empty();
	CalculateNormals( NormalPoints, 1 );

	for( INT s=0; s<SmoothSections.Num(); s++ )
#else
	guard(USkeletalMesh::SetAttachmentLocation)

	// AttachmentBone has FName of the (alias of) the bone of the base parent, to which - if matched - it will be attached to.
	UBOOL FoundAttachSpot = false;
	FCoords AttachCoords;
	FCoords AttachTagCoords;

	//debugf(TEXT("Attachment bone plug: %s"),*(AttachedActor->AttachmentBone));
	INT TagIndex = TagAliases.FindItemIndex(AttachedActor->AttachmentBone);	
											
	// Try to get an attachment FCoords and adjustment FCoords if available.
	if( TagIndex != INDEX_NONE )
#endif
	{
#if U2_RETAIL
		SmoothSections(s).VertexStream.Vertices.Empty();
		SmoothSections(s).VertexStream.Revision = 0;
		for( INT i=SmoothSections(s).MinIndex; i<=SmoothSections(s).MaxIndex; i++ )
#else
		FName RealBone = TagNames(TagIndex);
		INT RealIndex = -1;
		for( int n=0; n< RefSkeleton.Num(); n++)
#endif
		{
#if U2_RETAIL
			FAnimMeshVertex Vertex;
			Vertex.U = Wedges(i).TexUV.U;
			Vertex.V = Wedges(i).TexUV.V;
			SmoothSections(s).VertexStream.Vertices.AddItem( Vertex );
#else
			if( RealBone == RefSkeleton(n).Name )
			{
				RealIndex = n;
				break;
#endif
		}
	}
#if U2_RETAIL
	return 1;
#else
		if( RealIndex > -1 )
		{												
			MeshGetInstance(Actor); 
			USkeletalMeshInstance *MInst= ((USkeletalMeshInstance*)Actor->MeshInstance);							
			if( MInst->SpaceBases.Num() > RealIndex ) 
			{
				// The per-tag adjustment. 
				AttachCoords = MInst->SpaceBases(RealIndex);
				AttachTagCoords = TagCoords(TagIndex);
				FoundAttachSpot = true;
			}
		}						
	}
	else // Attach to a 'raw' bone if present.
	{
		INT RealIndex = -1;
		for( int n=0; n< RefSkeleton.Num(); n++)
		{
			if( AttachedActor->AttachmentBone == RefSkeleton(n).Name )
			{
				RealIndex = n;
				break;
			}
		}
		if( RealIndex > -1 )
		{
			MeshGetInstance(Actor); 
			USkeletalMeshInstance *MInst= ((USkeletalMeshInstance*)Actor->MeshInstance);

			if( MInst->SpaceBases.Num() > RealIndex ) 
			{
				// The per-tag adjustment. 
				AttachCoords = MInst->SpaceBases(RealIndex); 
				AttachTagCoords = GMath.UnitCoords;
				FoundAttachSpot = true;
			}							
		}												
	}

	if( FoundAttachSpot )
	{				
		// 'Bone link' responsible for updating location/rotation of the attachment just before rendering it. 
		USkeletalMeshInstance *MInst= ((USkeletalMeshInstance*)Actor->MeshInstance);
		
		// Apply the per-tag adjustment. 
		FCoords LinkupCoords = AttachTagCoords.ApplyPivot( AttachCoords );

		// Add Actor's ->RelativeRotation and ->RelativeLocation too..
		FVector  RelLoc = AttachedActor->RelativeLocation.TransformVectorBy( LinkupCoords);
		//FRotator RelRot = AttachedActor->RelativeRotation;
		FCoords  RelRotCoords = GMath.UnitCoords / AttachedActor->RelativeRotation;

		// Handle location and rotation separately 
		if( AttachedActor->bCollideActors && AttachedActor->GetLevel()->Hash )  
			AttachedActor->GetLevel()->Hash->RemoveActor( AttachedActor );

		LinkupCoords.Origin += RelLoc; 
		FVector WorldBoneLocation = ( LinkupCoords * MInst->CachedMeshTrafo ).Origin;
		AttachedActor->Location = WorldBoneLocation;

		LinkupCoords *= RelRotCoords;
		FCoords WorldBoneCoords = LinkupCoords.Transpose()*MInst->CachedMeshTrafo;
		AttachedActor->Rotation = WorldBoneCoords.OrthoRotation();								

		if( AttachedActor->bCollideActors && AttachedActor->GetLevel()->Hash )
			AttachedActor->GetLevel()->Hash->AddActor( AttachedActor );
		return true;
	}
						
	debugf(TEXT("Attachment not found for bone %s "),*(AttachedActor->AttachmentBone) );
	return false;
#endif
	unguard;
}

// The instance's, as for vertex meshes (one function in the stock DLL: 0x1046fde0).
#if U2_RETAIL
FBox USkeletalMesh::GetRenderBoundingBox( const AActor* Owner )
#else
void UAnimNotify::PostEditChange()
#endif
{
#if U2_RETAIL
	return MeshGetInstance(Owner)->GetRenderBoundingBox( Owner );
#else
	guard(UAnimNotify::PostEditChange);
	Revision++;
	unguard;
#endif
}

// (Stock 0x1046fe10.)
#if U2_RETAIL
FSphere USkeletalMesh::GetRenderBoundingSphere( const AActor* Owner )
#else
IMPLEMENT_CLASS(UAnimNotify);

//
// UAnimNotify_Effect
//
void UAnimNotify_Effect::Notify( UMeshInstance *Instance, AActor *Owner )
#endif
{
#if U2_RETAIL
	return MeshGetInstance(Owner)->GetRenderBoundingSphere( Owner );
#else
	guard(UAnimNotify_Effect::Notify);

	if( EffectClass )
	{
		if( GIsEditor )
			debugf( TEXT("UAnimNotify_Effect: spawning %s"), EffectClass->GetName() );

		FVector Location = Owner->Location;
		FRotator Rotation = Owner->Rotation;

		USkeletalMeshInstance* SkelInstance = Cast<USkeletalMeshInstance>(Instance);
		if( Bone!=NAME_None )
		{
			// Spawn at bone location but don't attach.
			if( SkelInstance && !Attach )
			{
				FCoords BoneCoords = SkelInstance->GetBoneCoords( SkelInstance->MatchRefBone(Bone) );
				FCoords InverseBoneCoords = BoneCoords.Inverse();

				Location = BoneCoords.Origin + OffsetLocation.TransformVectorBy( InverseBoneCoords );				
				Rotation = ((GMath.UnitCoords/OffsetRotation) * InverseBoneCoords).OrthoRotation();
#endif
}
#if !U2_RETAIL
		}
		else
		{
			// Spawn relative to actor location/rotation.
			FCoords OwnerRotationCoords = GMath.UnitCoords * Owner->Rotation;
			Location = Location + OffsetLocation.TransformVectorBy(OwnerRotationCoords);
			Rotation = ((GMath.UnitCoords/OffsetRotation) * OwnerRotationCoords).OrthoRotation();
		}

		AActor* EffectActor = Owner->GetLevel()->SpawnActor( EffectClass, NAME_None, Location, Rotation, NULL, GIsEditor, 0, Owner );
		if( !EffectActor )
			return;

		if( Tag != NAME_None )
			EffectActor->Tag = Tag;
		EffectActor->DrawScale = DrawScale;
		EffectActor->DrawScale3D = DrawScale3D;
		
		// Attach to bone
		if( Attach && SkelInstance && Bone!=NAME_None )
		{
			Owner->AttachToBone( EffectActor, Bone );
			EffectActor->RelativeLocation = OffsetLocation;
			EffectActor->RelativeRotation = OffsetRotation;
		}

		if( GIsEditor )
			LastSpawnedEffect = EffectActor;
	}

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_Effect);

//
// UAnimNotify_DestroyEffect
//
void UAnimNotify_DestroyEffect::Notify( UMeshInstance *Instance, AActor *Owner )
{
	guard(UAnimNotify_DestroyEffect::Notify);
	if( DestroyTag != NAME_None )
	{
		for( INT ActorNum=Owner->GetLevel()->Actors.Num()-1; ActorNum>=0; --ActorNum )
		{
			AActor* Actor = Owner->GetLevel()->Actors(ActorNum);
			if( Actor && 
				Actor->Owner == Owner && 
				Actor->Tag == DestroyTag )
			{
					Owner->GetLevel()->DestroyActor( Actor );
			}
		}
	}
	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_DestroyEffect);

//
// UAnimNotify_Sound
//
void UAnimNotify_Sound::Notify( UMeshInstance *Instance, AActor *Owner )
{
	guard(UAnimNotify_Sound::Notify);

	if( GIsEditor && Sound )
		debugf( TEXT("UAnimNotify_Sound: playing %s"), Sound->GetName() );

	if( Sound && Owner && Owner->GetLevel()->Engine->Audio )
		Owner->GetLevel()->Engine->Audio->PlaySound( Owner, SLOT_None, Sound, Owner->Location, Volume, Radius ? Radius : GAudioDefaultRadius, 1.f, 0, 0.f );

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_Sound);

//
// UAnimNotify_Script
//
void UAnimNotify_Script::Notify( UMeshInstance *Instance, AActor *Owner )
{
	guard(UAnimNotify_Script::Notify);

	if( NotifyName != NAME_None )
	{
		if( GIsEditor )
		{
			debugf( NAME_Log, TEXT("Editor: skipping AnimNotify_Script %s"), *NotifyName );
		}
		else
		{
			UFunction* Function = Owner->FindFunction( NotifyName );
			if( Function )
			{
				if( Function->FunctionFlags & FUNC_Delegate )
				{
					UDelegateProperty* DelegateProperty = FindField<UDelegateProperty>( Owner->GetClass(), *FString::Printf(TEXT("__%s__Delegate"),*NotifyName) );
					FScriptDelegate* ScriptDelegate = (FScriptDelegate*)((BYTE*)Owner + DelegateProperty->Offset);
                    Owner->ProcessDelegate( NotifyName, ScriptDelegate, NULL );
				}
				else
					Owner->ProcessEvent( Function, NULL );								
			}
		}
	}

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_Script);

//
// UAnimNotify_Scripted
//
void UAnimNotify_Scripted::Notify( UMeshInstance *Instance, AActor *Owner )
{
	guard(UAnimNotify_Scripted::Notify);

	if( GIsEditor )
		debugf( NAME_Log, TEXT("Editor: skipping AnimNotify_Scripted %s"), GetName() );
	else
		eventNotify( Owner );

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_Scripted);

//
// AnimNotify_MatSubAction
//
void UAnimNotify_MatSubAction::Notify( UMeshInstance *Instance, AActor *Owner )
{
	guard(UAnimNotify_MatSubAction::Notify);
	
	if( GIsEditor )
	{
		debugf( NAME_Log, TEXT("Editor: skipping AnimNotify_MatSubAction %s"), GetName() );
	}
	else
	if( SubAction )
	{
		ASceneManager* SceneManager = NULL;
		for( INT i=0;i<Owner->GetLevel()->Actors.Num();i++ )
		{
			AActor* Actor = Owner->GetLevel()->Actors(i);
			if( Actor && !Actor->bDeleteMe )
			{
				ASceneManager* SM = Cast<ASceneManager>(Actor);
				if( SM && SM->bIsRunning )
				{
					SceneManager = SM;
					break;
				}
			}
		}

		if( SceneManager )
		{
			SceneManager->SubActions.AddItem( SubAction );
			SubAction->PctStarting = SceneManager->CurrentTime / SceneManager->TotalSceneTime; 
			SubAction->PctEnding = (SceneManager->CurrentTime + SubAction->Duration) / SceneManager->TotalSceneTime; 
			SubAction->PctDuration = SubAction->PctEnding - SubAction->PctStarting;
			SubAction->Status = SASTATUS_Running;
			debugf( NAME_Log, TEXT("AnimNotify_MatSubAction %s: attached subaction %s to scene %s"), GetName(), SubAction->GetName(), SceneManager->GetName() );
		}
		else
			debugf( NAME_Log, TEXT("AnimNotify_MatSubAction %s: unable to find current SceneManager"), GetName() );
	}

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_MatSubAction);
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
