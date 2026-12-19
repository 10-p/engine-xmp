/*=============================================================================
	UnLegendMesh.cpp: the Golem mesh of the retail Unreal II (U2_RETAIL; see
	UnLegendMesh.h), from the stock Engine.dll.

	STATE (the running notes are in <work>/analysis/engine-work/d1/STATE.md;
	the members, Serialize/Destroy and the comparison: .../lmesh/STATE.md).
	Every function here is compared with the stock code (each says so).
	Written from the stock code: the vertex streams, the constructors, the
	owner, mesh, status and entity accessors, the animation and node handle
	queries, the channel tickers, the agent, satellites and notifications;
	the library's start-up and shutdown with Engine's application object, log
	target and workspace class, the package loading, and GetEntity (its
	attachment collector, Karma properties and reload of a saved state are in
	UnLegendMeshAnim.cpp).
	Elsewhere: the animation and node half in UnLegendMeshAnim.cpp (notes in
	<work>/analysis/engine-work/ga/STATE.md), the drawing half in
	UnLegendMeshRender.cpp (which also has the editor's StaticBuildPackages).
=============================================================================*/

#include "EnginePrivate.h"

#if U2_RETAIL

// (Win32: the stock DLL imports it from KERNEL32 for the satellites' actor check.)
#if U2_STOCK_ABI
extern "C" __declspec(dllimport) int __stdcall IsBadReadPtr( const void* Pointer, unsigned int Size );
#endif

/*-----------------------------------------------------------------------------
	Vertex streams.
-----------------------------------------------------------------------------*/

// (Stock 0x10354520, compared. Nothing in the stock DLL makes one: the class is unused.)
FLegendMeshVertexStream::FLegendMeshVertexStream()
{
	RetailUnknown04 = NULL;
	CacheId = MakeCacheID(CID_RenderVertices);
	Revision = 0;
	bPartial = 0;
}
// (Stock 0x103545a0, compared.)
FLegendMeshVertexStream::~FLegendMeshVertexStream()
{}
// (Stock 0x10306520 and 0x103064c0, FAnimMeshVertexStream's, compared.)
QWORD FLegendMeshVertexStream::GetCacheId()
{
	return CacheId;
}
INT FLegendMeshVertexStream::GetRevision()
{
	return Revision;
}
// (Stock 0x10389ea0, compared.)
INT FLegendMeshVertexStream::GetStride()
{
	return sizeof(FLegendMeshVertex);
}
// (Stock 0x10351340, compared.)
INT FLegendMeshVertexStream::GetSize()
{
	return GetPartialSize() * sizeof(FLegendMeshVertex);
}
// (Stock 0x10388650, compared.)
INT FLegendMeshVertexStream::GetComponents(FVertexComponent* OutComponents)
{
	OutComponents[0].Type = CT_Float3;
	OutComponents[0].Function = FVF_Position;
	OutComponents[1].Type = CT_Float3;
	OutComponents[1].Function = FVF_Normal;
	OutComponents[2].Type = CT_Color;
	OutComponents[2].Function = FVF_Diffuse;
	OutComponents[3].Type = CT_Float2;
	OutComponents[3].Function = FVF_TexCoord0;
	return 4;
}
// (Stock 0x10352630, compared.)
void FLegendMeshVertexStream::GetStreamData(void* Dest)
{
	appMemcpy( Dest, Vertices.GetData(), GetPartialSize() * sizeof(FLegendMeshVertex) );
}
// (Stock 0x10352660, compared.)
void FLegendMeshVertexStream::GetRawStreamData(void** Dest, INT FirstVertex)
{
	*Dest = (FLegendMeshVertex*)Vertices.GetData() + FirstVertex;
}
// (The stock DLL shares FAnimMeshVertexStream's functions: 0x10352600 and 0x10319ca0, compared.)
INT FLegendMeshVertexStream::GetPartialSize()
{
	return bPartial ? Min(Vertices.Num(),PartialVerts) : Vertices.Num();
}
INT FLegendMeshVertexStream::SetPartialSize(INT Size)
{
	if( Size >= 0 )
	{
		PartialVerts = Min( Size, Vertices.Num() );
		bPartial = true;
		return PartialVerts;
	}
	else
	{
		PartialVerts = 0;
		bPartial = false;
		return Vertices.Num();
	}
}
// (Stock 0x103512b0, compared: nine DWORDs, the colour as one.)
static FArchive& operator<<( FArchive& Ar, FLegendMeshVertex& V )
{
	return Ar << V.Position << V.Normal << *(DWORD*)&V.Color << V.U << V.V;
}

// (Stock 0x10354570, compared; the vertex array, 0x24 bytes each, 0x10354150.)
FArchive& operator<<(FArchive& Ar,FLegendMeshVertexStream& VertexStream)
{
	return Ar << VertexStream.Vertices << VertexStream.Revision;
}

// (Stock 0x1039e470, compared.)
FLegendMeshVertexStreamBase::FLegendMeshVertexStreamBase()
{
	CacheId = MakeCacheID(CID_RenderVertices);
	Revision = 0;
	Count = 0;
}
// (Stock 0x103fecf0, 0x103fed00, compared.)
QWORD FLegendMeshVertexStreamBase::GetCacheId()
{
	return CacheId;
}
INT FLegendMeshVertexStreamBase::GetRevision()
{
	return Revision;
}
// (Stock 0x1039a350, compared.)
INT FLegendMeshVertexStreamBase::GetSize()
{
	return GetStride() * Count;
}
// (GetStreamData and GetRawStreamData: UnLegendMeshRender.cpp.)

// (Stock 0x1039e4e0, 0x1039a380 (shared with the normals), 0x1039a360, compared.)
FLegendMeshVertexStreamPosition::FLegendMeshVertexStreamPosition()
{}
INT FLegendMeshVertexStreamPosition::GetStride()
{
	return sizeof(FVector);
}
INT FLegendMeshVertexStreamPosition::GetComponents(FVertexComponent* OutComponents)
{
	OutComponents[0].Type = CT_Float3;
	OutComponents[0].Function = FVF_Position;
	return 1;
}

// (Stock 0x1039e560, 0x1039a380, 0x1039a390, compared.)
FLegendMeshVertexStreamNormal::FLegendMeshVertexStreamNormal()
{}
INT FLegendMeshVertexStreamNormal::GetStride()
{
	return sizeof(FVector);
}
INT FLegendMeshVertexStreamNormal::GetComponents(FVertexComponent* OutComponents)
{
	OutComponents[0].Type = CT_Float3;
	OutComponents[0].Function = FVF_Normal;
	return 1;
}

// (Stock 0x1039e5e0, 0x1039a3b0, 0x1039a3c0, compared.)
FLegendMeshVertexStreamTexUV::FLegendMeshVertexStreamTexUV()
{}
INT FLegendMeshVertexStreamTexUV::GetStride()
{
	return 2*sizeof(FLOAT);
}
INT FLegendMeshVertexStreamTexUV::GetComponents(FVertexComponent* OutComponents)
{
	OutComponents[0].Type = CT_Float2;
	OutComponents[0].Function = FVF_TexCoord0;
	return 1;
}

/*-----------------------------------------------------------------------------
	ULegendMesh.
-----------------------------------------------------------------------------*/

INT ULegendMesh::StaticNoAutoLoadPackages = 0;
GLM::RGemWorkspaceFolder* ULegendMesh::StaticWorkspace = NULL;

// (Stock 0x10355780, compared: NodeWeapon is left as it is.)
ULegendMesh::ULegendMesh()
{
	Factory = NULL;
}

// (Stock 0x103513f0, compared.)
UClass* ULegendMesh::MeshGetInstanceClass()
{
	return ULegendMeshInstance::StaticClass();
}

//
// Nothing of a Golem mesh is in the file: its data is the library's, found by the mesh's name. What the mesh
// keeps for its instances goes only to archives that are not files (the garbage collector's finds the static
// meshes, materials and particle templates it holds). (Stock 0x103ac5a0, no guard; the four arrays' serializers
// 0x103aa2d0, 0x103abea0, 0x103a1c90 and 0x103aa420 are TArray's.)
//
void ULegendMesh::Serialize( FArchive& Ar )
{
	Super::Serialize( Ar );
	if( !Ar.IsPersistent() )
		Ar << IndexCaches << StaticMeshAttachments << ParticleAttachments << Materials;
}

//
// The attachments go before the object (the index caches and materials stay to the destructor). (Stock
// 0x103abb40, no guard.)
//
void ULegendMesh::Destroy()
{
	for( INT i=0; i<StaticMeshAttachments.Num(); i++ )
		StaticMeshAttachments(i).Empty();
	StaticMeshAttachments.Empty();
	for( INT i=0; i<ParticleAttachments.Num(); i++ )
		ParticleAttachments(i).Empty();
	ParticleAttachments.Empty();
	Super::Destroy();
}

IMPLEMENT_CLASS(ULegendMesh);

/*-----------------------------------------------------------------------------
	ULegendMeshInstance: what is written.
-----------------------------------------------------------------------------*/

ULegendMeshInstance::CVertexCache ULegendMeshInstance::StaticVertexCache;

// (Stock 0x103abc60, compared: RetailUnknownc4 is left as it is, RetailUnknownc8 is FCoords' own.)
ULegendMeshInstance::ULegendMeshInstance()
{
	OurMesh = NULL;
	OurActor = NULL;
	Entity = NULL;
	PointSkip = 0;
	NormalSkip = 0;
	RefreshTicks = -1;
	AttachmentDrawn = 0;
	NotifyChannel = 0;
	AnimEndChannel = 0;
	StatusFlags = 0;
	RagdollCount = 0;
	SavedState = NULL;
}

//
// The particle generators are let go (ULevel::DestroyActor destroys them with the actor), the entity is deleted and
// a saved state nobody took is closed. (Stock 0x103a29c0.)
//
void ULegendMeshInstance::Destroy()
{
	guard(ULegendMeshInstance::Destroy);
	for( INT i=0; i<ParticleActors.Num(); i++ )
		ParticleActors(i).Empty();
	ParticleActors.Empty();
	SetEntity( NULL, 0 );
	if( SavedState )
	{
		SavedState->FileClose();	// (slot 0 of the files' shared base: the memory file deletes itself)
		SavedState = NULL;
	}
	Super::Destroy();
	unguard;
}

//
// None of the instance is in a file (the class is transient); other archives, such as the garbage collector's, get
// the objects it holds. (Stock 0x103abd40; the arrays' serializers 0x1039fe00, 0x1039ff60, 0x1038c340, 0x103aa180
// and 0x103ab9f0 are TArray's.)
//
void ULegendMeshInstance::Serialize( FArchive& Ar )
{
	guard(ULegendMeshInstance::Serialize);
	UPrimitive::Serialize( Ar );
	if( !Ar.IsPersistent() )
	{
		Ar << OurMesh << OurActor;
		Ar << Satellites << Tickers << ResolvedTextures << ParticleActors << StaticMeshStates;
	}
	unguard;
}

// (Stock 0x10312ff0, 0x10351390, compared.)
AActor* ULegendMeshInstance::GetActor()
{
	return OurActor;
}
void ULegendMeshInstance::SetActor(AActor* InActor)
{
	OurActor = InActor;
}

// (Stock 0x10305cc0, 0x10352680, compared.)
UMesh* ULegendMeshInstance::GetMesh()
{
	return OurMesh;
}
void ULegendMeshInstance::SetMesh(UMesh* InMesh)
{
	OurMesh = Cast<ULegendMesh>( InMesh );
}

// (Stock 0x103513a0, 0x1047b270, compared.)
void ULegendMeshInstance::SetStatus(INT Flags)
{
	StatusFlags = Flags;
}
INT ULegendMeshInstance::GetStatus()
{
	return StatusFlags;
}

//
// The entity changes hands: the old one is deleted unless the caller keeps it. (Stock 0x1039a560, compared.)
//
void ULegendMeshInstance::SetEntity( GLM::REntEntity* InEntity, INT bKeepOld )
{
	guard(ULegendMeshInstance::SetEntity);
	if( Entity && !bKeepOld )
	{
		guard(DeleteExistingEntity);
		GLM_DELETE_ENTITY( Entity );
		unguard;
	}
	Entity = InEntity;
	unguardf(( TEXT("(%s)"), OurActor ? OurActor->GetName() : GetName() ));
}

static GLM::RGemBlueprintBase* LegendFindBlueprint( const TCHAR* Name, GLM::RGemTreeItem* Folder );

//
// Engine's own property of an entity, "MaterialInfo": the materials of its sections, by the names its "Material"
// values give (stock class "RMaterialInfoProp": constructor 0x103a1240, StaticNew 0x103a1df0, class 0x103a1e50,
// destructor 0x103a1ed0 with the array's 0x103a1020, Add 0x1039b160, table 0x10525c24; all compared).
//
class RMaterialInfoProp : public GLM::REntPropertyObject
{
public:
	// (The library's own array: data, count, room, item size. Stock Add: 0x1039b160.)
	UMaterial**	mData;		// 0x14
	DWORD		mCount;		// 0x18
	DWORD		mMax;		// 0x1c
	DWORD		mItemSize;	// 0x20
	RMaterialInfoProp()
	:	mData(NULL), mCount(0), mMax(0), mItemSize(4)
	{}
	~RMaterialInfoProp()
	{
		if( mData )
			GLM::MEM_GetAlloc()->MemFree( mData );	// (stock 0x103a1020, read rev2: empties, shrinks (frees) and frees: once)
	}
	static void* operator new( size_t Size )
	{
		void* Result = GLM::MEM_GetAlloc()->MemAlloc( Size );
		appMemzero( Result, Size );
		return Result;
	}
	static void operator delete( void* Ptr )
	{
		GLM::MEM_GetAlloc()->MemFree( Ptr );
	}
	static GLM::RObject* StaticNew()
	{
		return new RMaterialInfoProp;
	}
	static GLM::RClass* StaticGetClass()
	{
		static GLM::RClass* Class = NULL;
		if( !Class )
		{
			Class = GLM::RClass::StaticNew();
			Class->ClassInit( "RMaterialInfoProp", GLM::REntPropertyObject::StaticGetClass(), 0, StaticNew );
			Class->AddInterface( GLM::REntPropertyObject::StaticGetClass(), 0 );
		}
		return Class;
	}
	GLM::RClass* GetClass()
	{
		return StaticGetClass();
	}
	DWORD Add( DWORD Count )
	{
		DWORD Index = mCount;
		mCount += Count;
		if( mMax < mCount )
		{
			mMax = (mCount>>2) + 0x20 + mCount;
			mItemSize = 4;
			if( !mData )
				mData = (UMaterial**)GLM::MEM_GetAlloc()->MemAlloc( mItemSize*mMax );
			else
				mData = (UMaterial**)GLM::MEM_GetAlloc()->MemRealloc( mData, mItemSize*mMax );
		}
		return Index;
	}
	// The "Material" values of an entity, as materials. (Twice in stock GetEntity: 0x103a2630, 0x103a26e1, compared.)
	static void Give( GLM::REntEntity* InEntity )
	{
		RMaterialInfoProp* Info = new RMaterialInfoProp;
		InEntity->EntitySetProperty( "MaterialInfo", Info, 0 );
		for( INT i=0; ; i++ )
		{
			GLM::IEntProps* Props = InEntity->EntityGetProps();
			const char* Name = Props->PropGetString( Props->PropFind( "Material", i ), NULL );
			if( !Name )
				break;
			UObject* Material = UObject::StaticLoadObject( UMaterial::StaticClass(), NULL, appFromAnsi(Name), NULL, LOAD_NoWarn, NULL );
			if( Material && !Material->IsA(UMaterial::StaticClass()) )
				Material = NULL;
			DWORD Index = Info->Add( 1 );
			Info->mData[Index] = (UMaterial*)Material;
		}
	}
};

// The material an entity's "MaterialInfo" has at an index, or NULL. (The first half of stock 0x103ab770, compared,
// which ULegendMeshInstance::GetTexture calls: UnLegendMeshRender.cpp has the rest.)
UMaterial* LegendMaterialInfoGet( GLM::REntEntity* InEntity, DWORD Index )
{
	GLM::IEntProperty* Property = InEntity->EntityGetProperty( "MaterialInfo" );
	GLM::REntPropertyObject* Object = Property ? Property->PropertyGetObject() : NULL;
	RMaterialInfoProp* Info = Object ? (RMaterialInfoProp*)Object->Cast( RMaterialInfoProp::StaticGetClass() ) : NULL;
	return Info && Index<Info->mCount ? Info->mData[Index] : NULL;
}

// The parameters of ParticleSystems' PulseLineGenerator.SetMeshOwner( int i, Actor A ), as the script's frame has
// them: 4-byte aligned at every pointer width.
#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,4)
#endif
struct APulseLineGenerator_eventSetMeshOwner_Parms
{
	INT i;
	AActor* A;
};
#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

//
// The entity of this instance, made from the mesh's blueprint in the workspace when first asked for; the mesh's
// attachments are collected when its first instance makes its entity. (Stock 0x103a1f20, compared: the guard
// covers only the making of the entity.)
//
GLM::REntEntity* ULegendMeshInstance::GetEntity( INT bNoCreate )
{
	if( !Entity )
	{
		guard(ULegendMeshInstance::GetEntity);
		ULegendMesh* Mesh = (ULegendMesh*)GetMesh();
		if( bNoCreate || !Mesh || !Mesh->IsA(ULegendMesh::StaticClass()) )
			return NULL;

		// The mesh's blueprint, by the mesh's name, the first time.
		GLM::RGemBlueprintBase* Blueprint = NULL;
		if( !Mesh->Factory )
		{
			if( !ULegendMesh::StaticWorkspace )
			{
				GLog->Logf( NAME_Warning, TEXT("ULegendMeshInstance::GetEntity: Cannot construct entity (no workspace)") );
				return NULL;
			}
			Blueprint = LegendFindBlueprint( Mesh->GetName(), ULegendMesh::StaticWorkspace );
			Mesh->Factory = Blueprint ? GLM_BLUEPRINT_FACTORY( Blueprint ) : NULL;
			if( !Mesh->Factory )
			{
				GLog->Logf( NAME_Warning, TEXT("ULegendMeshInstance::GetEntity: Cannot construct entity (no factory)") );
				return NULL;
			}
		}

		Entity = Mesh->Factory->FactoryCreateEntity( OurActor ? appToAnsi(*OurActor->MeshParams) : NULL );
		if( Entity )
			Entity->EntitySetOwner( this );

		// What the mesh keeps for all its instances.
		if( Blueprint )
		{
			GLM::IEntProps* Props = Entity->EntityGetProps();
			GLM::RObject* ModelObject = Props->PropGetObject( Props->PropFind( "Model", 0 ), NULL );
			BYTE* Model = ModelObject ? (BYTE*)ModelObject->Cast( GLM::RGemModel::StaticGetClass() ) : NULL;
			if( Model )
			{
				// (The model's own values: at 0x6c of it in the stock library.)
				GLM::IEntProps* ModelProps = GLM_MODEL_PROPS( Model );
				GLM::REntNode* Node = Entity->EntityGetNodeNamed( ModelProps->PropGetString( ModelProps->PropFind( "WeaponNode", 0 ), "handpointr02" ), false );
				Mesh->NodeWeapon = Node ? Node->NodeGetIndex() : (DWORD)-1;
			}
			if( Mesh->StaticMeshAttachments.Num()==0 )
			{
				guard(StaticMeshAttachments);
				Mesh->StaticMeshAttachments.AddZeroed();
				Mesh->ParticleAttachments.AddZeroed();
				Mesh->Materials.AddZeroed();
				LegendCollectAttachments( Blueprint, Entity, &Mesh->StaticMeshAttachments(0), &Mesh->ParticleAttachments(0), &Mesh->Materials(0) );
				for( INT i=0; ; i++ )
				{
					GLM::IEntProps* P = Entity->EntityGetProps();
					GLM::RObject* AttachedObject = P->PropGetObject( P->PropFind( "AttachBlueprint", i ), NULL );
					GLM::RGemBlueprintBase* AttachedBlueprint = AttachedObject ? (GLM::RGemBlueprintBase*)AttachedObject->Cast( GLM::RGemBlueprintBase::StaticGetClass() ) : NULL;	// (stock 0x1039b2e0)
					if( !AttachedBlueprint )
						break;
					Mesh->StaticMeshAttachments.AddZeroed();
					Mesh->ParticleAttachments.AddZeroed();
					Mesh->Materials.AddZeroed();
					// (What the attachment of the same index carries goes in the new items.)
					GLM::REntAttachment* Attachment;
					GLM::REntEntity* Attached;
					if( i<(INT)Entity->EntityGetAttachmentCount()
					&&	(Attachment=Entity->EntityGetAttachmentIndexed( i ))!=NULL
					&&	(Attached=Attachment->AttachmentGetEntity())!=NULL )
						LegendCollectAttachments( AttachedBlueprint, Attached, &Mesh->StaticMeshAttachments(i+1), &Mesh->ParticleAttachments(i+1), &Mesh->Materials(i+1) );
				}
				unguard;
			}
		}

		// This instance's own state for the mesh's static meshes, and its own particle generators.
		if( Mesh->StaticMeshAttachments.Num() )
		{
			StaticMeshStates.AddZeroed( Mesh->StaticMeshAttachments.Num() );
			for( INT i=0; i<Mesh->StaticMeshAttachments.Num(); i++ )
				StaticMeshStates(i).AddZeroed( Mesh->StaticMeshAttachments(i).Num() );
		}
		for( INT i=0; i<Mesh->ParticleAttachments.Num(); i++ )
		{
			guard(ParticleAttachments);
			ParticleActors.AddZeroed();
			for( INT j=0; j<Mesh->ParticleAttachments(i).Num(); j++ )
			{
				UObject* Template = Mesh->ParticleAttachments(i)(j).Template;
				AActor* Generator = NULL;
				if( OurActor )
				{
					Generator = OurActor->XLevel->SpawnActor( Template->GetClass(), NAME_None, OurActor->Location, OurActor->Rotation, (AActor*)Template, 0, 0, NULL, NULL, NULL, 1 );
					if( Generator )
					{
						UBOOL SavedIsScriptable = GIsScriptable;
						GIsScriptable = 1;
						struct { UObject* Template; INT RetailUnknown; } ConformParms = { Template, 0 };
						Generator->ProcessEvent( Generator->FindFunctionChecked( FName(TEXT("Conform"),FNAME_Intrinsic) ), &ConformParms );
						struct { UBOOL bAttachment; } AttachParms = { 1 };
						Generator->ProcessEvent( Generator->FindFunctionChecked( FName(TEXT("SetAttachment"),FNAME_Intrinsic) ), &AttachParms );
						Generator->DrawType = DT_None;
						Generator->SetFlags( RF_Transient );
						Generator->bManualTick = 1;
						if( Generator->IsA( TEXT("PulseLineGenerator") ) )
						{
							APulseLineGenerator_eventSetMeshOwner_Parms OwnerParms = { 0, OurActor };
							Generator->ProcessEvent( Generator->FindFunctionChecked( FName(TEXT("SetMeshOwner"),FNAME_Intrinsic) ), &OwnerParms );
						}
						GIsScriptable = SavedIsScriptable;
					}
				}
				ParticleActors(i).AddItem( Generator );
			}
			unguard;
		}

		// The ragdoll's properties "KarmaSetup" and "KarmaImpulse" (UnLegendMeshAnim.cpp).
		LegendGiveKarmaProps( this );

		guard(MaterialInfo);
		RMaterialInfoProp::Give( Entity );
		for( DWORD i=0; i<Entity->EntityGetAttachmentCount(); i++ )
		{
			GLM::REntAttachment* Attachment = Entity->EntityGetAttachmentIndexed( i );
			GLM::REntEntity* Attached = Attachment ? Attachment->AttachmentGetEntity() : NULL;
			if( Attached )
				RMaterialInfoProp::Give( Attached );
		}
		unguard;

		// The agent's channels run from the start for an actor that wants it.
		if( !GIsEditor && GetActor() && GetActor()->bAutoEnableAgent )
		{
			GLM::IEntAgent* Agent = Entity->EntityGetAgent();
			if( Agent && Agent->AgentGetChannelCount() )
				for( DWORD i=0; i<Agent->AgentGetChannelCount(); i++ )
					AgentEnableChannel( i, 1 );
		}
		unguard;
	}
	// The state SerializeState loaded, if any (UnLegendMeshAnim.cpp).
	LegendLoadSavedState( this );
	return Entity;
}

// (Stock 0x1039ad20, compared.)
void ULegendMeshInstance::GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* ResultVerts, INT Size, INT& LODRequest, DWORD TaskFlag)
{
	GError->Logf( TEXT("ULegendMeshInstance::GetFrame() is obsolete.  Use RefreshVertexCache() for rendering, or EntityVertexEval() for other evaluations.") );
}

// (Stock 0x1039ad40, 0x1039ad50, compared: both return 1, no hit.)
UBOOL ULegendMeshInstance::PointCheck(FCheckResult& Result, AActor* Owner, FVector Location, FVector Extent, DWORD ExtraNodeFlags)
{
	return 1;
}
UBOOL ULegendMeshInstance::LineCheck(FCheckResult& Result, AActor* Owner, FVector End, FVector Start, FVector Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	return 1;
}

// (Stock 0x10312d90, 0x10312db0, 0x1039dcd0, compared: the mesh's.)
FBox ULegendMeshInstance::GetRenderBoundingBox( const AActor* Owner )
{
	return GetMesh()->GetRenderBoundingBox( Owner );
}
FSphere ULegendMeshInstance::GetRenderBoundingSphere( const AActor* Owner )
{
	return GetMesh()->GetRenderBoundingSphere( Owner );
}
FBox ULegendMeshInstance::GetCollisionBoundingBox( const AActor* Owner )
{
	return GetMesh()->GetCollisionBoundingBox( Owner );
}

// (Stock 0x103a31e0, 0x103a3200, 0x103a3220, compared.)
INT ULegendMeshInstance::GetAnimCount()
{
	if( !GetEntity(0) )
		return 0;
	return Entity->EntityGetAnimCount();
}
HMeshAnim ULegendMeshInstance::GetAnimIndexed(INT InIndex)
{
	if( !GetEntity(0) )
		return NULL;
	return Entity->EntityGetAnimIndexed( InIndex );
}
HMeshAnim ULegendMeshInstance::GetAnimNamed(FName InName)
{
	if( !GetEntity(0) )
		return NULL;
	return Entity->EntityGetAnimNamed( appToAnsi(*InName) );
}

// (Stock 0x1039a740, compared.)
FName ULegendMeshInstance::AnimGetName(HMeshAnim InAnim)
{
	if( InAnim )
	{
		const char* Name = ((GLM::IEntAnim*)InAnim)->AnimGetName();
		if( Name )
			return FName( appFromAnsi(Name), FNAME_Add );
	}
	return NAME_None;
}

// (Stock 0x1039a890, 0x1039a8b0, compared: 0 frames and a rate of 1 (0x105050a4) without an animation.)
FLOAT ULegendMeshInstance::AnimGetFrameCount(HMeshAnim InAnim)
{
	if( !InAnim )
		return 0.f;
	return ((GLM::IEntAnim*)InAnim)->AnimGetFrameCount();
}
FLOAT ULegendMeshInstance::AnimGetRate(HMeshAnim InAnim)
{
	if( !InAnim )
		return 1.f;
	return ((GLM::IEntAnim*)InAnim)->AnimGetRate();
}

// What an animation's properties say under a name. (The stock functions each do this inline.)
static GLM::IEntProps* LegendAnimProps( HMeshAnim InAnim )
{
	return ((GLM::IEntAnim*)InAnim)->AnimGetProps();	// (no further dereference: stock 0x1039a8d0)
}

// (Stock 0x1039a8d0, 0x1039a910, compared.)
INT ULegendMeshInstance::AnimGetNotifyCount(HMeshAnim InAnim)
{
	if( !InAnim )
		return 0;
	GLM::IEntProps* Props = LegendAnimProps( InAnim );
	return Props->PropGetInt( Props->PropFind( "NotifyCount", 0 ), 0 );
}
FLOAT ULegendMeshInstance::AnimGetNotifyTime(HMeshAnim InAnim, INT InNotifyIndex)
{
	if( !InAnim )
		return 0.f;
	GLM::IEntProps* Props = LegendAnimProps( InAnim );
	return Props->PropGetFloat( Props->PropFind( "NotifyTime", InNotifyIndex ), 0.f );
}

// One of an animation's names. (Stock 0x1039aae0, 0x1039ab40, 0x1039aba0, 0x1039ac00, compared: the default text
// is the empty one at 0x10525030, and the name is made (FNAME_Add, `pushl $1`).)
static FName LegendAnimPropName( HMeshAnim InAnim, const char* PropName )
{
	if( !InAnim )
		return NAME_None;
	GLM::IEntProps* Props = LegendAnimProps( InAnim );
	const char* Text = Props->PropGetString( Props->PropFind( PropName, 0 ), "" );
	return FName( appFromAnsi(Text), FNAME_Add );
}
FName ULegendMeshInstance::AnimGetBaseName(HMeshAnim InAnim)
{
	return LegendAnimPropName( InAnim, "AnimBaseName" );
}
FName ULegendMeshInstance::AnimGetSlotName(HMeshAnim InAnim)
{
	return LegendAnimPropName( InAnim, "AnimSlotName" );
}
FName ULegendMeshInstance::AnimGetVersionName(HMeshAnim InAnim)
{
	return LegendAnimPropName( InAnim, "AnimVersion" );
}
FName ULegendMeshInstance::AnimGetExtInfoName(HMeshAnim InAnim, DWORD InIndex)
{
	if( InIndex==0 )
		return LegendAnimPropName( InAnim, "AnimWeaponExt" );
	if( InIndex==1 )
		return LegendAnimPropName( InAnim, "AnimPostureExt" );
	return NAME_None;
}

// (Stock 0x1039a790, compared.)
FName ULegendMeshInstance::AnimGetGroup(HMeshAnim InAnim)
{
	if( InAnim )
	{
		GLM::IEntProps* Props = LegendAnimProps( InAnim );
		const char* Text = Props->PropGetString( Props->PropFind( "AnimGroupName", 0 ), NULL );
		if( Text && *Text )
			return FName( appFromAnsi(Text), FNAME_Add );
	}
	return NAME_None;
}

// (Stock 0x103a3350, 0x103a33d0, 0x103a3460, 0x1039ac90, compared: the stock does not test GetEntity's result.)
INT ULegendMeshInstance::GetNodeCount(INT Unknown)
{
	guard(ULegendMeshInstance::GetNodeCount);
	return GetEntity(0)->EntityGetNodeCount();
	unguard;
}
HMeshNode ULegendMeshInstance::GetNodeIndexed(INT InIndex, INT Unknown)
{
	guard(ULegendMeshInstance::GetNodeIndexed);
	return (HMeshNode)GetEntity(0)->EntityGetNode( InIndex, Unknown!=0 );
	unguard;
}
HMeshNode ULegendMeshInstance::GetNodeNamed(const TCHAR* InName, INT Unknown)
{
	guard(ULegendMeshInstance::GetNodeNamed);
	return (HMeshNode)GetEntity(0)->EntityGetNodeNamed( appToAnsi(InName), Unknown!=0 );
	unguard;
}
INT ULegendMeshInstance::NodeGetIndex(HMeshNode InNode)
{
	guard(ULegendMeshInstance::NodeGetIndex);
	if( !InNode )
		return 0;
	return ((GLM::REntNode*)InNode)->NodeGetIndex();
	unguard;
}

// (Stock: the three share one empty function, 0x10359c50, compared.)
void ULegendMeshInstance::NodeSetTranslation(HMeshNode InNode, const FVector& InTranslation, EMeshNodeRelType InRelType)
{}
void ULegendMeshInstance::NodeSetRotation(HMeshNode InNode, const FRotator& InRotation, EMeshNodeRelType InRelType)
{}
void ULegendMeshInstance::NodeSetScale(HMeshNode InNode, const FVector& InScale, EMeshNodeRelType InRelType)
{}

// (Stock: the shared empty function 0x10359c50, compared; the stock DLL exports SetScale under ULegendMeshInstance's
// name too.)
void ULegendMeshInstance::SetScale( FVector NewScale )
{}

// (Stock 0x10439a10, compared: empty.)
void ULegendMeshInstance::MeshBuildBounds()
{}

IMPLEMENT_CLASS(ULegendMeshInstance);

/*-----------------------------------------------------------------------------
	ULegendMeshInstance: channels (tickers) and the animation state.
-----------------------------------------------------------------------------*/

// (Stock 0x1039a450, 0x1039a490, compared. The loop flag is the actor's SimAnim.bAnimLoop.)
void ULegendMeshInstance::CLegendMeshTicker::FromActor( AActor* Actor )
{
	if( Actor )
	{
		AnimSequence = Actor->AnimSequence;
		AnimRate = Actor->AnimRate;
		AnimFrame = Actor->AnimFrame;
		bAnimLoop = Actor->SimAnim.bAnimLoop ? ~0 : 0;
	}
}
void ULegendMeshInstance::CLegendMeshTicker::ToActor( AActor* Actor )
{
	if( Actor )
	{
		Actor->AnimSequence = AnimSequence;
		Actor->AnimRate = AnimRate;
		Actor->AnimFrame = AnimFrame;
		Actor->SimAnim.bAnimLoop = bAnimLoop & 1;
	}
}
// (Stock 0x1039a280, compared.)
FArchive& operator<<( FArchive& Ar, ULegendMeshInstance::CLegendMeshTicker& T )
{
	Ar << T.AnimSequence << T.AnimRate << T.AnimFrame << T.AnimBlend << T.bAnimLoop << T.bAnimNotify;
	Ar << T.DeprecatedAnimSequence << T.DeprecatedAnimRate << T.DeprecatedAnimFrame << T.DeprecatedAnimBlend;
	return Ar << T.DeprecatedbAnimLoop << T.AnimTweenTime << T.bActorChannel << T.bEnabled;
}

// A channel's ticker, read from the actor first where it stands for the actor's variables.
#define LEGEND_TICKER_SYNC(T)	if( GetActor() && (T).bActorChannel ) (T).FromActor( GetActor() );
#define LEGEND_TICKER_STORE(T)	if( GetActor() && (T).bActorChannel ) (T).ToActor( GetActor() );

//
// The ticker of a channel; with bCreate, made if the instance has not that many yet. (Stock 0x1039d150, compared.)
//
ULegendMeshInstance::CLegendMeshTicker* ULegendMeshInstance::GetTicker( DWORD Channel, INT bCreate )
{
	if( Channel >= (DWORD)Tickers.Num() )
	{
		if( !bCreate )
			return NULL;
		for( INT Count=Channel-Tickers.Num()+1; Count; Count-- )
			new(Tickers) CLegendMeshTicker;
	}
	return &Tickers(Channel);
}

// (Stock 0x103a3260, compared. The entity's slot +0x3c says whether the channel runs anything.)
UBOOL ULegendMeshInstance::IsAnimating(INT Channel)
{
	if( !GetEntity(0) )
		return 0;
	if( Entity->EntityGetChannelProcess( Channel, 0 ) && (DWORD)Channel<(DWORD)Tickers.Num() )
	{
		CLegendMeshTicker& T = Tickers(Channel);
		FLOAT Rate;
		if( !GetActor() || !T.bActorChannel )
		{
			if( T.AnimSequence==NAME_None )
				return 0;
			Rate = T.AnimRate;
		}
		else
		{
			if( GetActor()->AnimSequence==NAME_None )
				return 0;
			Rate = GetActor()->AnimRate;
		}
		if( Rate != 0.f )
			return 1;
	}
	return 0;
}

// (Stock 0x1039d1c0, compared: every channel's rate becomes 0.)
UBOOL ULegendMeshInstance::StopAnimating()
{
	for( INT i=0; i<Tickers.Num(); i++ )
	{
		LEGEND_TICKER_SYNC( Tickers(i) );
		Tickers(i).AnimRate = 0.f;
		LEGEND_TICKER_STORE( Tickers(i) );
	}
	return 1;	// (the stock returns 1: read rev2)
}

// (Stock 0x1039d2c0, compared: tweening is a frame below 0.)
UBOOL ULegendMeshInstance::IsAnimTweening(INT Channel)
{
	return IsAnimating(Channel) && Tickers(Channel).AnimFrame < 0.f;
}

// (Stock 0x1039d300, compared.)
UBOOL ULegendMeshInstance::IsAnimLooping(INT Channel)
{
	if( (DWORD)Channel < (DWORD)Tickers.Num() )
	{
		LEGEND_TICKER_SYNC( Tickers(Channel) );
		return Tickers(Channel).bAnimLoop;
	}
	return 0;
}

// (Stock 0x1039d360, compared: the last frame of N is at 1-1/N.)
UBOOL ULegendMeshInstance::IsAnimPastLastFrame(INT Channel)
{
	if( (DWORD)Channel < (DWORD)Tickers.Num() )
	{
		CLegendMeshTicker& T = Tickers(Channel);
		LEGEND_TICKER_SYNC( T );
		FLOAT Last = 0.f;
		HMeshAnim Anim;
		FLOAT Frames;
		if( T.AnimSequence!=NAME_None && (Anim=GetAnimNamed(T.AnimSequence))!=NULL && (Frames=AnimGetFrameCount(Anim))>1.f )
			Last = 1.f - 1.f/Frames;
		if( Last < T.AnimFrame )
			return 1;
	}
	return 0;
}

// (Stock 0x1039d440, compared.)
UBOOL ULegendMeshInstance::AnimStopLooping(INT Channel)
{
	if( (DWORD)Channel < (DWORD)Tickers.Num() )
	{
		Tickers(Channel).bAnimLoop = 0;
		if( OurActor && Tickers(Channel).bActorChannel )
			OurActor->bAnimFinished = 0;
		return 1;
	}
	return 0;
}

// (Stock 0x1039d4a0 to 0x1039d7c0, compared: eight functions of one shape.)
#define LEGEND_TICKER_GET(Type,Func,Member,None) \
	Type ULegendMeshInstance::Func(INT Channel) \
	{ \
		if( (DWORD)Channel < (DWORD)Tickers.Num() ) \
		{ \
			LEGEND_TICKER_SYNC( Tickers(Channel) ); \
			return Tickers(Channel).Member; \
		} \
		return None; \
	}
LEGEND_TICKER_GET( FName, GetActiveAnimSequence, AnimSequence, NAME_None )
LEGEND_TICKER_GET( FLOAT, GetActiveAnimRate, AnimRate, 0.f )
LEGEND_TICKER_GET( FLOAT, GetActiveAnimFrame, AnimFrame, 0.f )
LEGEND_TICKER_GET( FLOAT, GetActiveAnimBlend, AnimBlend, 0.f )
LEGEND_TICKER_GET( FName, GetDeprecatedAnimSequence, DeprecatedAnimSequence, NAME_None )
LEGEND_TICKER_GET( FLOAT, GetDeprecatedAnimRate, DeprecatedAnimRate, 0.f )
LEGEND_TICKER_GET( FLOAT, GetDeprecatedAnimFrame, DeprecatedAnimFrame, 0.f )
LEGEND_TICKER_GET( FLOAT, GetDeprecatedAnimBlend, DeprecatedAnimBlend, 0.f )
#undef LEGEND_TICKER_GET

//
// The animation a client was sent for a channel. (Stock 0x1039d830, compared: the rate and frame bytes are taken as
// they are.)
//
void ULegendMeshInstance::SetAnimFromNet( FAnimRep& Rep, INT Channel )
{
	CLegendMeshTicker* T = GetTicker( Channel, 1 );
	if( T )
	{
		LEGEND_TICKER_SYNC( *T );
		T->AnimSequence = Rep.AnimSequence;
		T->AnimFrame = (FLOAT)Rep.AnimFrame;
		T->AnimRate = (FLOAT)Rep.AnimRate;
		T->bAnimLoop = Rep.bAnimLoop ? ~0 : 0;
		HMeshAnim Anim = GetAnimNamed( T->AnimSequence );
		if( Anim )
		{
			AnimGetFrameCount( Anim );
			T->bAnimNotify = AnimGetNotifyCount( Anim )!=0;
		}
		LEGEND_TICKER_STORE( *T );
	}
}

// (Stock 0x1039d910, compared.)
UBOOL ULegendMeshInstance::AnimForcePose( FName SeqName, FLOAT AnimFrame, INT Channel )
{
	CLegendMeshTicker* T = GetTicker( Channel, 1 );
	if( !T )
		return 0;
	LEGEND_TICKER_SYNC( *T );
	T->AnimSequence = SeqName;
	T->AnimFrame = AnimFrame;
	LEGEND_TICKER_STORE( *T );
	return 1;
}

/*-----------------------------------------------------------------------------
	ULegendMeshInstance: animation groups and notifications.
-----------------------------------------------------------------------------*/

// (Stock 0x1039a800, compared: an animation has any number of "AnimGroupName" values.)
UBOOL ULegendMeshInstance::AnimIsInGroup(HMeshAnim InAnim, FName Group)
{
	if( !InAnim )
		return 0;
	for( INT i=0; ; i++ )
	{
		GLM::IEntProps* Props = LegendAnimProps( InAnim );
		const char* Text = Props->PropGetString( Props->PropFind( "AnimGroupName", i ), NULL );
		if( !Text )
			return 0;
		if( appStricmp( *Group, appFromAnsi(Text) )==0 )
			return 1;
	}
}

// A notification's text ("NotifyText", empty when there is none), as the name of the actor function it calls:
// "Notify" and the text, up to the first space unless all of it is asked for. (Inline in the two stock functions
// below; stock 0x1039a4d0 is UnLegendMeshAnim.cpp's LegendNotifyFunctionText, the same on a given text.)
static const TCHAR* LegendNotifyText( HMeshAnim InAnim, INT InNotifyIndex, UBOOL bWhole )
{
	GLM::IEntProps* Props = LegendAnimProps( InAnim );
	const char* Text = Props->PropGetString( Props->PropFind( "NotifyText", InNotifyIndex ), "" );
	char Buffer[256] = "Notify";
	strcat( Buffer, Text );
	if( !bWhole )
	{
		char* Space = strchr( Buffer, ' ' );
		if( Space )
			*Space = 0;
	}
	return appFromAnsi( Buffer );
}
// (Stock 0x1039a950, 0x1039aa00, compared.)
const TCHAR* ULegendMeshInstance::AnimGetNotifyText(HMeshAnim InAnim, INT InNotifyIndex)
{
	if( !InAnim )
		return TEXT("");
	return LegendNotifyText( InAnim, InNotifyIndex, 1 );
}
FName ULegendMeshInstance::AnimGetNotifyFunction(HMeshAnim InAnim, INT InNotifyIndex)
{
	if( !InAnim )
		return NAME_None;
	return FName( LegendNotifyText( InAnim, InNotifyIndex, 0 ), FNAME_Add );
}

/*-----------------------------------------------------------------------------
	ULegendMeshInstance: satellites.
-----------------------------------------------------------------------------*/

// (Stock 0x1039a650, compared.)
void ULegendMeshInstance::FSatellite::SetActor( AActor* InActor )
{
	Actor = InActor;
	if( !InActor )
	{
		ActorIndex = INDEX_NONE;
		ActorName = NAME_None;
		ActorClass = NULL;
	}
	else
	{
		ActorIndex = InActor->GetIndex();
		ActorName = InActor->GetFName();
		ActorClass = InActor->GetClass();
	}
}
// (Stock 0x1039a6c0, compared.)
UBOOL ULegendMeshInstance::FSatellite::ActorIsValid()
{
	return Actor
#if U2_STOCK_ABI
		&& !IsBadReadPtr( Actor, 0x28 )
#else
		// (No Win32 call: the object table says whether Actor is still a live object, before Actor is read.)
		&& UObject::GetIndexedObject( ActorIndex )==Actor
#endif
		&& Actor->GetIndex()==ActorIndex
		&& Actor->GetFName()==ActorName
		&& Actor->GetClass()==ActorClass
		&& Actor->IsValid()
		&& !Actor->bDeleteMe;
}

// (Stock 0x1039d990, compared.)
AActor* ULegendMeshInstance::GetSatelliteActor(FName InName)
{
	guard(ULegendMeshInstance::GetSatelliteActor);
	if( InName!=NAME_None )
		for( INT i=0; i<Satellites.Num(); i++ )
			if( Satellites(i).Name==InName )
			{
				if( !Satellites(i).ActorIsValid() )
					Satellites(i).SetActor( NULL );
				return Satellites(i).Actor;
			}
	return NULL;
	unguard;
}
// (Stock 0x1039daa0, compared.)
FVector ULegendMeshInstance::GetSatelliteLocation(FName InName)
{
	guard(ULegendMeshInstance::GetSatelliteLocation);
	if( InName!=NAME_None )
		for( INT i=0; i<Satellites.Num(); i++ )
			if( Satellites(i).Name==InName )
				return Satellites(i).Location;
	return FVector(0,0,0);
	unguard;
}
// (Stock 0x1039dba0, compared.)
UBOOL ULegendMeshInstance::SetSatellite(FName InName, AActor* InActor, const FVector& InLocation)
{
	guard(ULegendMeshInstance::SetSatellite);
	if( InName==NAME_None )
		return 0;
	FSatellite* Sat = NULL;
	for( INT i=0; i<Satellites.Num(); i++ )
		if( Satellites(i).Name==InName )
		{
			Sat = &Satellites(i);
			break;
		}
	if( !Sat )
		Sat = &Satellites( Satellites.Add() );
	Sat->Name = InName;
	Sat->SetActor( InActor );
	Sat->Location = InLocation;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	ULegendMeshInstance: the agent.
-----------------------------------------------------------------------------*/

// The entity's agent, or NULL. (Every stock Agent* function starts with these two steps. All eighteen below,
// stock 0x103a37c0 to 0x103a3ea0, are compared with the stock: each one's address is with it.)
#define LEGEND_AGENT(Agent,None) \
	if( !GetEntity(0) ) return None; \
	GLM::IEntAgent* Agent = Entity->EntityGetAgent(); \
	if( !Agent ) return None;
static FName LegendName( const char* Text )
{
	return Text ? FName( appFromAnsi(Text), FNAME_Add ) : FName(NAME_None);
}

// (Stock 0x103a37c0.)
UBOOL ULegendMeshInstance::AgentEnableChannel(DWORD InChannel, UBOOL bEnable)
{
	LEGEND_AGENT( Agent, 0 );
	CLegendMeshTicker* T = GetTicker( InChannel, 1 );
	if( !T )
		return 0;
	T->bEnabled = bEnable;
	return 1;
}
// (Stock 0x103a3810.)
UBOOL ULegendMeshInstance::AgentSetInputCurValue(FName InInput, FName InValue)
{
	if( InInput==NAME_None )
		return 0;
	LEGEND_AGENT( Agent, 0 );
	GLM::IEntAgentInput* Input = Agent->AgentGetInputNamed( appToAnsi(*InInput) );
	if( !Input )
		return 0;
	return Input->InputSetCurValue( appToAnsi(*InValue) );
}
// (Stock 0x103a38b0.)
FName ULegendMeshInstance::AgentGetInputCurValue(FName InInput)
{
	if( InInput==NAME_None )
		return NAME_None;
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentInput* Input = Agent->AgentGetInputNamed( appToAnsi(*InInput) );
	return Input ? LegendName( Input->InputGetCurValue() ) : FName(NAME_None);
}
// (Stock 0x103a3950.)
UBOOL ULegendMeshInstance::AgentSetInputLock(FName InInput, UBOOL bLock)
{
	if( InInput==NAME_None )
		return 0;
	LEGEND_AGENT( Agent, 0 );
	GLM::IEntAgentInput* Input = Agent->AgentGetInputNamed( appToAnsi(*InInput) );
	if( !Input )
		return 0;
	if( bLock )
		return Input->InputSetFlags( Input->InputGetFlags() | 1 );
	return Input->InputSetFlags( Input->InputGetFlags() & ~1 );
}
// (Stock 0x103a3a00.)
FLOAT ULegendMeshInstance::AgentCallAction(FName InAction)
{
	if( InAction==NAME_None )
		return 0.f;
	LEGEND_AGENT( Agent, 0.f );
	GLM::IEntAgentAction* Action = Agent->AgentGetActionNamed( appToAnsi(*InAction) );
	return Action ? Action->ActionCall( Agent ) : 0.f;
}
// (Stock 0x103a3a80.)
FLOAT ULegendMeshInstance::AgentImmediateAction(const TCHAR* InAction)
{
	if( !InAction )
		return 0.f;
	LEGEND_AGENT( Agent, 0.f );
	return Agent->AgentExecuteImmediateAction( appToAnsi(InAction) );
}
// (Stock 0x103a3ad0.)
UBOOL ULegendMeshInstance::AgentResetChannel(DWORD InChannel)
{
	LEGEND_AGENT( Agent, 0 );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	return Channel ? Channel->ChannelReset() : 0;
}
// (Stock 0x103a3b10.)
DWORD ULegendMeshInstance::AgentGetChannelBoundLevel(DWORD InChannel)
{
	LEGEND_AGENT( Agent, 0 );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	return Channel ? Channel->ChannelGetBoundLevel() : 0;
}
// (Stock 0x103a3b50.)
FLOAT ULegendMeshInstance::AgentGetChannelBoundTime(DWORD InChannel)
{
	LEGEND_AGENT( Agent, 0.f );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	return Channel ? Channel->ChannelGetBoundTime() : 0.f;
}
// (Stock 0x103a3b90.)
FName ULegendMeshInstance::AgentGetChannelBoundAction(DWORD InChannel)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	GLM::IEntAgentAction* Action = Channel ? Channel->ChannelGetBoundAction() : NULL;
	return Action ? LegendName( Action->ActionGetName() ) : FName(NAME_None);
}
// (Stock 0x103a3c10: no name for an empty text.)
FName ULegendMeshInstance::AgentGetChannelScriptName(DWORD InChannel)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	const char* Text = Channel ? Channel->ChannelGetScriptName() : NULL;
	return (Text && *Text) ? LegendName( Text ) : FName(NAME_None);
}
// (Stock 0x103a3c80.)
DWORD ULegendMeshInstance::AgentGetChannelCount()
{
	LEGEND_AGENT( Agent, 0 );
	return Agent->AgentGetChannelCount();
}
// (Stock 0x103a3cb0.)
FName ULegendMeshInstance::AgentGetChannelName(DWORD InChannel)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentChannel* Channel = Agent->AgentGetChannel( InChannel );
	return Channel ? LegendName( Channel->ChannelGetName() ) : FName(NAME_None);
}
// (Stock 0x103a3d20.)
DWORD ULegendMeshInstance::AgentGetInputCount()
{
	LEGEND_AGENT( Agent, 0 );
	return Agent->AgentGetInputCount();
}
// (Stock 0x103a3d50.)
FName ULegendMeshInstance::AgentGetInputName(DWORD InInput)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentInput* Input = Agent->AgentGetInput( InInput );
	return Input ? LegendName( Input->InputGetName() ) : FName(NAME_None);
}
// (Stock 0x103a3dc0.)
DWORD ULegendMeshInstance::AgentGetInputValueCount(DWORD InInput)
{
	LEGEND_AGENT( Agent, 0 );
	GLM::IEntAgentInput* Input = Agent->AgentGetInput( InInput );
	return Input ? Input->InputGetValueCount() : 0;
}
// (Stock 0x103a3e00.)
FName ULegendMeshInstance::AgentGetInputValueName(DWORD InInput, DWORD InValue)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentInput* Input = Agent->AgentGetInput( InInput );
	return Input ? LegendName( Input->InputGetValueName( InValue ) ) : FName(NAME_None);
}
// (Stock 0x103a3e70.)
DWORD ULegendMeshInstance::AgentGetActionCount()
{
	LEGEND_AGENT( Agent, 0 );
	return Agent->AgentGetActionCount();
}
// (Stock 0x103a3ea0.)
FName ULegendMeshInstance::AgentGetActionName(DWORD InAction)
{
	LEGEND_AGENT( Agent, NAME_None );
	GLM::IEntAgentAction* Action = Agent->AgentGetAction( InAction );
	return Action ? LegendName( Action->ActionGetName() ) : FName(NAME_None);
}

// (SerializeState, UpdateAnimation, PlayAnim, NodeGetTranslation, NodeGetRotation, NodeGetScale, MeshToWorld and
// RefreshScriptProcesses: UnLegendMeshAnim.cpp.)

// (Render: UnLegendMeshRender.cpp.)

// (GetTexture, RefreshVertexCache, ResolveTexture, ULegendMesh::GetRenderBoundingBox and GetRenderBoundingSphere:
// UnLegendMeshRender.cpp.)

/*-----------------------------------------------------------------------------
	The Golem library: Engine's side of it, start-up and shutdown.
-----------------------------------------------------------------------------*/

// The application as the library sees it (stock table 0x10525324; the library's LIB_GetAppName and the others
// call it). (All compared.)
class FLegendLibApp : public GLM::ILibApp
{
public:
	const char* AppGetName( bool bLong )	{ return bLong ? "Unreal 2" : "U2"; }	// stock 0x1039b600
	FLOAT AppGetVersion()					{ return 2001.f; }						// stock 0x1039b620
	void AppQuit()							{ GError->Logf( TEXT("Golem Quit Request") ); }	// stock 0x1039b630
	void AppError( const char* Text )		{ GError->Logf( TEXT("Golem Fatal Error : %s"), appFromAnsi(Text) ); }	// stock 0x1039b650
	DWORD AppArgc()							{ return 1; }							// stock 0x1043bb80 (shared)
	const char* AppArgv( DWORD Index )		{ return Index==0 ? AppGetName(false) : NULL; }	// stock 0x1039b680
};

// The library's log, into ours (stock table 0x105253a8, object 0x105c92e0; Open and Close are the shared empty
// 0x10439a10; all compared).
class FLegendLogTarget : public GLM::ILogTarget
{
public:
	void LogTargetOpen() {}
	void LogTargetClose() {}
	// (Stock 0x1039b6a0: the line without its last character, the line end.)
	void LogTargetWrite( const char* Text )
	{
		if( Text )
		{
			char Line[256];
			strcpy( Line, Text );
			if( Line[0] )
				Line[strlen(Line)-1] = 0;
			GLog->Logf( TEXT("Golem: %s"), appFromAnsi(Line) );
		}
	}
};
static FLegendLogTarget GLegendLogTarget;

// The workspace as Engine makes it (stock table 0x10525ee4: the library's, with Engine's destructor).
class FLegendWorkspaceFolder : public GLM::RGemWorkspaceFolder
{
};

// [Engine.LegendMesh] of the configuration (stock 0x10641320, 0x10641324; UnLegendMeshRender.cpp reads them).
INT		GLegendVertexCacheCount			= 0x8000;
UBOOL	GLegendShowVertexCacheThrashing	= 0;

//
// Starts the library and loads the workspace, the tree of Golem files the meshes come from. (Stock 0x103a1560,
// compared: no guard.)
//
INT ULegendMesh::StaticInit()
{
	static FLegendLibApp App;
	GLM::LIB_SetApp( &App );
	GLM::LOG_Init( GLM::LOGLEVEL_2, 0 );
	GLM::LOG_AddTarget( &GLegendLogTarget );
	GLM::TIME_Init();	GLM_SET_ENGINE_RANDOM();	// (natively Golem draws from appRand: Retail/GlmLib.h)
	GLM::PLG_Init( "plugins" );
	GLM::GEM_Init();
	GLM::ENT_Init();

	GLM::RGemWorkspaceFolder* Workspace = new FLegendWorkspaceFolder;
	if( Workspace->GemWorkspaceLoad( "U2.gws" ) )
		StaticWorkspace = Workspace;
	else
		GLM::LOG_Logf( (char*)"ULegendMesh::StaticInit: Unable to load U2.gws workspace" );

	// The package the meshes are objects of.
	UPackage* Package = CreatePackage( NULL, TEXT("Golem") );
	if( !Package )
		GError->Logf( TEXT("UEngine::Init : Cannot create Golem.u") );
	SavePackage( Package, NULL, RF_Standalone, TEXT("Golem.u"), GError, NULL );
	if( !GIsEditor )
	{
		LoadPackage( NULL, TEXT("Core"), LOAD_Quiet|LOAD_NoVerify|LOAD_Verify|LOAD_NoWarn );
		UObject* EnginePackage = LoadPackage( NULL, TEXT("Engine"), LOAD_Quiet|LOAD_NoVerify|LOAD_Verify|LOAD_NoWarn );
		if( !StaticLoadClass( UTexture::StaticClass(), EnginePackage, TEXT("Texture"), NULL, LOAD_Quiet|LOAD_NoVerify|LOAD_NoWarn, NULL ) )
			GLM::LOG_Logf( (char*)"ULegendMesh::StaticInit: Unable to load Texture class" );
	}

	GLegendVertexCacheCount = 0x8000;
	GConfig->GetInt( TEXT("Engine.LegendMesh"), GIsEditor ? TEXT("EditorVertexCacheCount") : TEXT("GameVertexCacheCount"), GLegendVertexCacheCount, NULL );
	if( GLegendVertexCacheCount < 0x8000 )
		GLegendVertexCacheCount = 0x8000;
	else if( GLegendVertexCacheCount > 0xfffff )
		GLegendVertexCacheCount = 0x100000;
	GLegendShowVertexCacheThrashing = 0;
	GConfig->GetBool( TEXT("Engine.LegendMesh"), TEXT("ShowVertexCacheThrashing"), GLegendShowVertexCacheThrashing );

	if( !StaticNoAutoLoadPackages )
		StaticLoadPackages( NULL, 1 );
	GLM::LOG_Logf( (char*)"Library initialized" );
	return 1;	// (the stock returns 1: read rev2)
}

//
// Takes the entities from all instances and closes the workspace; with bWorkspaceOnly 0 the library too.
// (Stock 0x103a0480, compared.)
//
INT ULegendMesh::StaticShutdown( INT bWorkspaceOnly )
{
	guard(ULegendMesh::StaticShutdown);
	if( StaticWorkspace )
	{
		guard(ShutdownWorkspace);
		GLM::LOG_Logf( (char*)"Workspace shutting down" );
		for( TObjectIterator<ULegendMeshInstance> It; It; ++It )
			It->SetEntity( NULL, 0 );
		if( StaticWorkspace )
			delete StaticWorkspace;
		StaticWorkspace = NULL;
		unguard;
	}
	if( !bWorkspaceOnly )
	{
		guard(ShutdownLibrary);
		GLM::LOG_Logf( (char*)"Library shutting down" );
		GLM::ENT_Shutdown();
		GLM::GEM_Shutdown();
		GLM::PLG_Shutdown();
		GLM::TIME_Shutdown();
		GLM::LOG_Shutdown();
		unguard;
	}
	return 1;	// (the stock returns 1: read rev2)
	unguard;
}

//
// Loads the texture and mesh packages of every folder of the workspace: "<Prefix><folder>T" and
// "<Prefix><folder>G" (GlmCharactersT.utx and GlmCharactersG.ugx for the folder Characters). (Stock 0x103a13e0,
// compared: no guard.)
//
INT ULegendMesh::StaticLoadPackages( const TCHAR* Prefix, INT bQuiet )
{
	if( !StaticWorkspace )
		return 0;
	if( !Prefix || !*Prefix )
		Prefix = TEXT("Glm");
	for( GLM::RGemTreeItem::FTreeLink* Link=StaticWorkspace->mChildren.mNext; GLM_TREE_CHILD( Link, StaticWorkspace ); Link=Link->mNext )
	{
		if( Link->mOwner->Cast( GLM::RGemFolder::StaticGetClass() ) )
		{
			TCHAR TexturePackage[256], MeshPackage[256];
			appSprintf( TexturePackage, TEXT("%s%sT"), Prefix, appFromAnsi(Link->mOwner->GemItemGetName()) );
			appSprintf( MeshPackage, TEXT("%s%sG"), Prefix, appFromAnsi(Link->mOwner->GemItemGetName()) );
			DWORD LoadFlags = bQuiet ? (LOAD_Quiet|LOAD_NoWarn) : 0;
			if( !GIsEditor )
				LoadFlags |= LOAD_Verify;
			if( !LoadPackage( NULL, TexturePackage, LoadFlags ) && !bQuiet )
				GLog->Logf( NAME_Warning, TEXT("ULegendMesh::StaticLoadPackages: Unable to load %s.utx"), TexturePackage );
			if( !LoadPackage( NULL, MeshPackage, LoadFlags ) && !bQuiet )
				GLog->Logf( NAME_Warning, TEXT("ULegendMesh::StaticLoadPackages: Unable to load %s.ugx"), MeshPackage );
		}
	}
	return 1;	// (the stock returns 1 here, 0 without a workspace: read rev2)
}

//
// The blueprint of the workspace a mesh is made from: the item of that name in a file of the folder or of the
// folders in it. (Stock 0x103a17b0, compared.)
//
static GLM::RGemBlueprintBase* LegendFindBlueprint( const TCHAR* Name, GLM::RGemTreeItem* Folder )
{
	if( !Folder )
		return NULL;
	for( GLM::RGemTreeItem::FTreeLink* Link=Folder->mChildren.mNext; GLM_TREE_CHILD( Link, Folder ); Link=Link->mNext )
	{
		GLM::RGemTreeItem* Item = Link->mOwner;
		if( Item->Cast( GLM::RGemFile::StaticGetClass() ) )
		{
			for( GLM::RGemTreeItem::FTreeLink* In=Item->mChildren.mNext; GLM_TREE_CHILD( In, Item ); In=In->mNext )
				if( In->mOwner->Cast( GLM::RGemBlueprintBase::StaticGetClass() ) )
					if( appStricmp( Name, appFromAnsi(In->mOwner->GemItemGetName()) )==0 )
						return (GLM::RGemBlueprintBase*)In->mOwner->Cast( GLM::RGemBlueprintBase::StaticGetClass() );
		}
		else if( Item->Cast( GLM::RGemFolder::StaticGetClass() ) )
		{
			GLM::RGemBlueprintBase* Found = LegendFindBlueprint( Name, (GLM::RGemTreeItem*)Item->Cast( GLM::RGemFolder::StaticGetClass() ) );
			if( Found )
				return Found;
		}
	}
	return NULL;
}

// (ULegendMesh::StaticBuildPackages, stock 0x103abff0: in UnLegendMeshRender.cpp.)

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
