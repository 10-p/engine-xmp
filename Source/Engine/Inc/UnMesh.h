/*=============================================================================

	UnMesh.h: Unreal Engine mesh instance / abstract base object.
	Copyright 2001-2002 Epic Games, Inc. All Rights Reserved.

    Pseudo-abstract mesh base.

=============================================================================*/

#ifndef _INC_UNMESH
#define _INC_UNMESH

// Forward declaration
class UMesh;
class UMeshInstance;

// Flags
enum MInstanceFlags
{
	MINST_InUse        = 0x00000001,
	MINST_DeleteMe     = 0x00000002
};

enum GetFrameFlags
{
	GF_FullSkin  = 0,
	GF_RawVerts  = 1,
	GF_BonesOnly = 2,
	GF_RootOnly  = 3,
};


/*-----------------------------------------------------------------------------
	UMesh - pseudo-abstract mesh class.
-----------------------------------------------------------------------------*/
class ENGINE_API UMesh : public UPrimitive
{
	DECLARE_CLASS(UMesh, UPrimitive, 0, Engine)

protected:
    UMeshInstance* DefMeshInstance; // Default instance, used with null actor GetInstance calls.

public:
    // constructor
    UMesh()
	{
		DefMeshInstance=NULL;
	}
	
    // Retrieve instance class associated with this mesh class.
    virtual UClass* MeshGetInstanceClass() { return NULL; }
	
    // Get a mesh instance for a particular actor (default implementation exists but may be overridden)
    virtual UMeshInstance* MeshGetInstance( const AActor* InActor );	

	// Serialization ( garbage collection! )
	void Serialize( FArchive& Ar );		

	

};

/*----------------------------------------------------------------------------
	A function of the stock retail DLL that is not written yet (Golem mesh
	glue, Legend's Karma support, the legacy skeletal mesh): it says so in the
	log, once per function, and does nothing. Every use is a piece of work
	still to do: grep RETAIL_NOT_PORTED.
----------------------------------------------------------------------------*/
#if U2_RETAIL
#define RETAIL_NOT_PORTED(Name) \
	{ static UBOOL RetailNotPortedSaid=0; if( !RetailNotPortedSaid ) { RetailNotPortedSaid=1; debugf( NAME_Warning, TEXT("Not ported from the retail Engine.dll yet: %s"), Name ); } }
#endif

/*----------------------------------------------------------------------------
  UMeshInstance - pseudo-abstract mesh instance class.
----------------------------------------------------------------------------*/
class ENGINE_API UMeshInstance : public UPrimitive
{
	DECLARE_CLASS( UMeshInstance, UPrimitive, 0, Engine)

	// The retail Unreal II's mesh instance interface: Legend's own, with animation by name, mesh nodes,
	// satellites and the "agent" calls that drive a Golem character. Slots 36 to 115 of the stock Engine.dll's
	// table, each identified from the classes that implement it (ULegendMeshInstance, the Golem one, and the
	// vertex and skeletal ones): analysis/vtables/retail-UMeshInstance-family.txt. XMP's interface, Epic's later
	// skeletal one, follows as plain functions.

	// Owner and mesh.
	virtual AActor* GetActor() { return NULL; }
	virtual void SetActor(AActor* InActor) {}
	virtual UMesh* GetMesh() { return NULL; }
	virtual void SetMesh(UMesh* InMesh) {}
	virtual void SetStatus(INT Flags) {}
#if U2_RETAIL
	virtual INT GetStatus() { return 0; }
	virtual DWORD SerializeState( FArchive& Ar ) { return 0; }
#else
	virtual int  GetStatus() {return 0;}
#endif

	// Animation.
	virtual UBOOL UpdateAnimation(FLOAT DeltaSeconds) { return 0; }
	virtual UBOOL PlayAnim(INT Channel,FName SequenceName, FLOAT InRate, FLOAT InTweenTime, UBOOL InLooping) { return 0; }
	virtual INT GetAnimCount() { return 0; }
	virtual HMeshAnim GetAnimIndexed(INT InIndex) { return NULL; }
	virtual HMeshAnim GetAnimNamed(FName InName) { return NULL; }
	virtual FName AnimGetName(HMeshAnim InAnim) { return NAME_None; }
	virtual FName AnimGetGroup(HMeshAnim InAnim) { return NAME_None; }
	virtual UBOOL AnimIsInGroup(HMeshAnim InAnim, FName Group) { return false; }
	virtual FLOAT AnimGetFrameCount(HMeshAnim InAnim) { return 0.f; }
	virtual FLOAT AnimGetRate(HMeshAnim InAnim) { return 15.f; }
	virtual INT AnimGetNotifyCount(HMeshAnim InAnim) { return 0; }
	virtual FLOAT AnimGetNotifyTime(HMeshAnim InAnim, INT InNotifyIndex) { return 0.f; }
	virtual const TCHAR* AnimGetNotifyText(HMeshAnim InAnim, INT InNotifyIndex) { return TEXT(""); }
#if U2_RETAIL
	virtual FName AnimGetNotifyFunction(HMeshAnim InAnim, INT InNotifyIndex) { return NAME_None; }
#else
	virtual UAnimNotify* AnimGetNotifyObject(HMeshAnim InAnim, INT InNotifyIndex){ return NULL; }
#endif
	virtual UBOOL IsAnimating(INT Channel=0) { return false; }
	virtual UBOOL StopAnimating() { return false; }
#if U2_RETAIL
	virtual FName AnimGetBaseName(HMeshAnim InAnim) { return NAME_None; }
	virtual FName AnimGetSlotName(HMeshAnim InAnim) { return NAME_None; }
	virtual FName AnimGetVersionName(HMeshAnim InAnim) { return NAME_None; }
	virtual FName AnimGetExtInfoName(HMeshAnim InAnim, DWORD InIndex) { return NAME_None; }
#else
	virtual UBOOL FreezeAnimAt( FLOAT Time, INT Channel ){ return false; }
#endif
	virtual UBOOL IsAnimTweening(INT Channel=0) { return false; }
	virtual UBOOL IsAnimLooping(INT Channel=0) { return false; }
	virtual UBOOL IsAnimPastLastFrame(INT Channel=0) { return false; }
	virtual UBOOL AnimStopLooping(INT Channel=0) { return false; }
	virtual FName GetActiveAnimSequence(INT Channel=0) { return NAME_None; }
	virtual FLOAT GetActiveAnimRate(INT Channel=0) { return 0.f; }
	virtual FLOAT GetActiveAnimFrame(INT Channel=0) { return 0.f; }
#if U2_RETAIL
	virtual FLOAT GetActiveAnimBlend(INT Channel=0) { return 0.f; }
	virtual FName GetDeprecatedAnimSequence(INT Channel=0) { return NAME_None; }
	virtual FLOAT GetDeprecatedAnimRate(INT Channel=0) { return 0.f; }
	virtual FLOAT GetDeprecatedAnimFrame(INT Channel=0) { return 0.f; }
	virtual FLOAT GetDeprecatedAnimBlend(INT Channel=0) { return 0.f; }
	virtual void SetAnimFrame(INT Channel, FLOAT NewFrame) {}
	virtual UBOOL AnimForcePose( FName SeqName, FLOAT AnimFrame, INT Channel=0 ) { return false; }

	// Mesh nodes (bones and the like), by handle.
	virtual INT GetNodeCount(INT Unknown) { return 0; }
	virtual HMeshNode GetNodeIndexed(INT InIndex, INT Unknown) { return NULL; }
	virtual HMeshNode GetNodeNamed(const TCHAR* InName, INT Unknown) { return NULL; }
	virtual INT NodeGetIndex(HMeshNode InNode) { return 0; }
	virtual FVector NodeGetTranslation(HMeshNode InNode, EMeshNodeRelType InRelType) { return FVector(0,0,0); }
	virtual void NodeSetTranslation(HMeshNode InNode, const FVector& InTranslation, EMeshNodeRelType InRelType) {}
	virtual FRotator NodeGetRotation(HMeshNode InNode, EMeshNodeRelType InRelType) { return FRotator(0,0,0); }
	virtual void NodeSetRotation(HMeshNode InNode, const FRotator& InRotation, EMeshNodeRelType InRelType) {}
	virtual FVector NodeGetScale(HMeshNode InNode, EMeshNodeRelType InRelType) { return FVector(1,1,1); }
	virtual void NodeSetScale(HMeshNode InNode, const FVector& InScale, EMeshNodeRelType InRelType) {}

	// Satellites: actors or points a character keeps track of (looks at, reaches for).
	virtual AActor* GetSatelliteActor(FName InName) { return NULL; }
	virtual FVector GetSatelliteLocation(FName InName) { return FVector(0,0,0); }
	virtual UBOOL SetSatellite(FName InName, AActor* InActor, const FVector& InLocation) { return 0; }

	// The agent: a Golem character's channels, inputs and actions.
	virtual UBOOL AgentEnableChannel(DWORD InChannel, UBOOL bEnable) { return 0; }
	virtual UBOOL AgentSetInputCurValue(FName InInput, FName InValue) { return 0; }
	virtual FName AgentGetInputCurValue(FName InInput) { return NAME_None; }
	virtual UBOOL AgentSetInputLock(FName InInput, UBOOL bLock) { return 0; }
	virtual FLOAT AgentCallAction(FName InAction) { return 0.f; }
	virtual FLOAT AgentImmediateAction(const TCHAR* InAction) { return 0.f; }
	virtual UBOOL AgentResetChannel(DWORD InChannel) { return 0; }
	virtual DWORD AgentGetChannelBoundLevel(DWORD InChannel) { return 0; }
	virtual FLOAT AgentGetChannelBoundTime(DWORD InChannel) { return 0.f; }
	virtual FName AgentGetChannelBoundAction(DWORD InChannel) { return NAME_None; }
	virtual FName AgentGetChannelScriptName(DWORD InChannel) { return NAME_None; }
	virtual DWORD AgentGetChannelCount() { return 0; }
	virtual FName AgentGetChannelName(DWORD InChannel) { return NAME_None; }
	virtual DWORD AgentGetInputCount() { return 0; }
	virtual FName AgentGetInputName(DWORD InInput) { return NAME_None; }
	virtual DWORD AgentGetInputValueCount(DWORD InInput) { return 0; }
	virtual FName AgentGetInputValueName(DWORD InInput, DWORD InValue) { return NAME_None; }
	virtual DWORD AgentGetActionCount() { return 0; }
	virtual FName AgentGetActionName(DWORD InAction) { return NAME_None; }
#else
	virtual UBOOL SetBlendParams( INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose ) { return 1; }
    virtual UBOOL GetAttachMatrix( FName boneName, FMatrix& mat ) { return false; }
    virtual INT GetAttachCount() { return 0; }
    virtual UBOOL GetAttachIdx( int idx, FName& outName, FMatrix& outMat ) { return false; }
    virtual UBOOL CheckAnimFinished(INT channel) { return true; }
    virtual UBOOL SetBoneLocation( FName boneName, FVector boneTrans, float alpha ) { return false; }
    virtual UBOOL SetBoneRotation( FName boneName, FRotator boneRot, INT Space, float alpha ) { return false; }
    virtual UBOOL SetBoneScale( INT slot, FLOAT scale, FName boneName ) { return false; }
    virtual INT   MatchRefBone( FName StartBoneName ) { return -1; }
    virtual void DrawVolume( AActor* Owner, FRenderInterface* RI, FVector volDir ) {}
	virtual bool InitSkeletalPhysics(void) { return false; }
	virtual bool TickSkeletalPhysics(float delta) { return false; }
	// --- sjs
	
	// PostNetReceive animation state network reconstruction.
	virtual void SetAnimFrame(INT Channel, FLOAT NewFrame, INT UnitFlag = 0 ) {}
	virtual UBOOL AnimForcePose( FName SeqName, FLOAT AnimFrame, FLOAT Delta, INT Channel = 0 ){ return false; };

	// UPrimitive interface. Default implementations point back to source mesh.

	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, FVector Location, FVector Extent, DWORD ExtraNodeFlags)
	{
		return GetMesh()->PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	}
	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, FVector End, FVector Start, FVector Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
	{
		return GetMesh()->LineCheck(Result, Owner, End, Start, Extent, ExtraNodeFlags, TraceFlags);
	}
	virtual FBox GetRenderBoundingBox(const AActor* Owner)
	{
		return GetMesh()->GetRenderBoundingBox(Owner);
	}
	virtual FSphere GetRenderBoundingSphere( const AActor* Owner)
	{
		return GetMesh()->GetRenderBoundingSphere(Owner);
	}
#endif

	// Collision and rendering. (GetCollisionBoundingBox here is a slot of its own: UPrimitive's is const.)
	virtual FBox GetCollisionBoundingBox(const AActor* Owner)
	{
		return GetMesh()->GetCollisionBoundingBox(Owner);
	}
#if U2_RETAIL
	virtual UMaterial* GetTexture( INT Count, AActor* Owner ) { return NULL; }
	virtual void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* ResultVerts, INT Size, INT& LODRequest, DWORD TaskFlag) {}
#else
	virtual UMaterial* GetMaterial( INT Count, AActor* Owner ){ return NULL; }

	virtual void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector*	ResultVerts, INT Size, INT& LODRequest, DWORD TaskFlag){};		
#endif
	virtual FMatrix MeshToWorld() { return FMatrix::Identity; }
#if U2_RETAIL
	virtual void Render(FDynamicActor* Owner,FLevelSceneNode* SceneNode,TList<FDynamicLight*>* Lights,FRenderInterface* RI) {}
	virtual void SetScale( FVector NewScale ) {}
	virtual void MeshBuildBounds() {}

	// UPrimitive interface. Default implementations point back to source mesh.
	UBOOL PointCheck(FCheckResult& Result, AActor* Owner, FVector Location, FVector Extent, DWORD ExtraNodeFlags)
	{
		return GetMesh()->PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	}
	UBOOL LineCheck(FCheckResult& Result, AActor* Owner, FVector End, FVector Start, FVector Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
	{
		return GetMesh()->LineCheck(Result, Owner, End, Start, Extent, ExtraNodeFlags, TraceFlags);
	}
	FBox GetRenderBoundingBox(const AActor* Owner)
	{
		return GetMesh()->GetRenderBoundingBox(Owner);
	}
	FSphere GetRenderBoundingSphere( const AActor* Owner)
	{
		return GetMesh()->GetRenderBoundingSphere(Owner);
	}
#else
	virtual void Render(FDynamicActor* Owner,FLevelSceneNode* SceneNode,TList<FDynamicLight*>* Lights,TList<FProjectorRenderInfo*>* Projectors,FRenderInterface* RI){};

	// Mesh creation methods. Usually point back to the mesh.
	// Set drawing scale.
	virtual void SetScale( FVector NewScale ) {};
	// Bounds generation. 
	virtual void MeshBuildBounds(){};
#endif

};


/*----------------------------------------------------------------------------
	The End.
----------------------------------------------------------------------------*/
#endif

