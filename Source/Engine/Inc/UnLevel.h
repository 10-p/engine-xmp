/*=============================================================================
	UnLevel.h: ULevel definition.
	Copyright 1997-2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

/*-----------------------------------------------------------------------------
	Network notification sink.
-----------------------------------------------------------------------------*/

#define TIMESECONDS			(GetLevel()->TimeSeconds)

//
// Accepting connection responses.
//
enum EAcceptConnection
{
	ACCEPTC_Reject,	// Reject the connection.
	ACCEPTC_Accept, // Accept the connection.
	ACCEPTC_Ignore, // Ignore it, sending no reply, while server travelling.
};

//
// The net code uses this to send notifications.
//
class ENGINE_API FNetworkNotify
{
public:
	virtual EAcceptConnection NotifyAcceptingConnection()=0;
	virtual void NotifyAcceptedConnection( class UNetConnection* Connection )=0;
	virtual UBOOL NotifyAcceptingChannel( class UChannel* Channel )=0;
	virtual ULevel* NotifyGetLevel()=0;
	virtual void NotifyReceivedText( UNetConnection* Connection, const TCHAR* Text )=0;
	virtual UBOOL NotifySendingFile( UNetConnection* Connection, FGuid GUID )=0;
	virtual void NotifyReceivedFile( UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped )=0;
	virtual void NotifyProgress( const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds )=0;
};

/*-----------------------------------------------------------------------------
	FCollisionHashBase.
-----------------------------------------------------------------------------*/

class FCollisionHashBase
{
public:
	// FCollisionHashBase interface.
	virtual ~FCollisionHashBase() {};
	virtual void Tick()=0;
	virtual void AddActor( AActor *Actor )=0;
	virtual void RemoveActor( AActor *Actor )=0;
	virtual FCheckResult* ActorLineCheck( FMemStack& Mem, FVector End, FVector Start, FVector Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor *SourceActor )=0;
	virtual FCheckResult* ActorPointCheck( FMemStack& Mem, FVector Location, FVector Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, UBOOL bSingleResult=0 )=0;
	virtual FCheckResult* ActorRadiusCheck( FMemStack& Mem, FVector Location, FLOAT Radius, DWORD ExtraNodeFlags )=0;
#if U2_RETAIL	// (the retail interface ends with CheckActorNotReferenced: the stock FCollisionHash's table)
	virtual FCheckResult* ActorEncroachmentCheck( FMemStack& Mem, AActor* Actor, FVector Location, FRotator Rotation, DWORD ExtraNodeFlags )=0;
	virtual void CheckActorNotReferenced( AActor* Actor )=0;
#else
	virtual FCheckResult* ActorEncroachmentCheck( FMemStack& Mem, AActor* Actor, FVector Location, FRotator Rotation, DWORD TraceFlags, DWORD ExtraNodeFlags )=0;
	virtual FCheckResult* ActorOverlapCheck( FMemStack& Mem, AActor* Actor, FBox* Box, UBOOL bBlockKarmaOnly)=0;
	virtual void CheckActorNotReferenced( AActor* Actor )=0;
	virtual void CheckIsEmpty( )=0;
	virtual void CheckActorLocations( ULevel *level )=0;
	virtual void Dump( ULevel *Level )=0; //NEW (mdf)
#endif
};

ENGINE_API FCollisionHashBase* GNewCollisionHash();

/*-----------------------------------------------------------------------------
	ULevel base.
-----------------------------------------------------------------------------*/

//
// A game level.
//
class ENGINE_API ULevelBase : public UObject, public FNetworkNotify
{
	DECLARE_ABSTRACT_CLASS(ULevelBase,UObject,0,Engine)

	// Database.
	TTransArray<AActor*> Actors;

	// Variables.
	class UNetDriver*	NetDriver;
	class UEngine*		Engine;
	FURL				URL;
	class UDemoRecDriver*	DemoRecDriver;

	// Constructors.
	ULevelBase( UEngine* InOwner, const FURL& InURL=FURL(NULL) );

	// UObject interface.
	void Serialize( FArchive& Ar );
	void Destroy();

	// FNetworkNotify interface.
	void NotifyProgress( const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds );

protected:
	ULevelBase()
	: Actors( this )
	{}
};

/*-----------------------------------------------------------------------------
	ULevel class.
-----------------------------------------------------------------------------*/

//
// Trace options.
//
enum ETraceFlags
{
	// Bitflags.
	TRACE_Pawns				= 0x0001, // Check collision with pawns.
	TRACE_Movers			= 0x0002, // Check collision with movers.
	TRACE_Level				= 0x0004, // Check collision with BSP level geometry.
	TRACE_Volumes			= 0x0008, // Check collision with soft volume boundaries.
	TRACE_Others			= 0x0010, // Check collision with all other kinds of actors.
	TRACE_OnlyProjActor		= 0x0020, // Check collision with other actors only if they are projectile targets
	TRACE_Blocking			= 0x0040, // Check collision with other actors only if they block the check actor
	TRACE_LevelGeometry		= 0x0080, // Check collision with other actors which are static level geometry
	TRACE_ShadowCast		= 0x0100, // Check collision with shadow casting actors
	TRACE_StopAtFirstHit	= 0x0200, // Stop when find any collision (for visibility checks)
	TRACE_SingleResult		= 0x0400, // Stop when find guaranteed first nearest collision (for SingleLineCheck)
	TRACE_Debug				= 0x0800, // used for debugging specific traces
	TRACE_Material			= 0x1000, // Request that Hit.Material return the material the trace hit.
	TRACE_Corona			= 0x2000, // Special trace flag when checking coronas. Lime not included,
	TRACE_Projectors		= 0x4000, // Check collision with projectors
	TRACE_AcceptProjectors	= 0x8000, // Check collision with Actors with bAcceptsProjectors == true
#if U2_RETAIL
	TRACE_VisibleNonColliding=0x2000,	// (the retail value: ULevel::MultiLineCheck, 0x103b0b80)
	TRACE_Usable			= 0x4000,	// (retail: all visible or usable actors, Actor.uc; XMP's TRACE_Projectors)
#else
	TRACE_VisibleNonColliding=0x10000,//NEW (mdf) trace debug support
#endif

	// Combinations.
	TRACE_Actors		= TRACE_Pawns | TRACE_Movers | TRACE_Others | TRACE_LevelGeometry,
	TRACE_AllColliding  = TRACE_Level | TRACE_Actors | TRACE_Volumes,
	TRACE_ProjTargets	= TRACE_OnlyProjActor | TRACE_AllColliding,
	TRACE_AllBlocking	= TRACE_Blocking | TRACE_AllColliding,
	TRACE_World = TRACE_Level | TRACE_Movers | TRACE_LevelGeometry,
	TRACE_Hash = TRACE_Pawns | TRACE_Movers | TRACE_Volumes | TRACE_Others | TRACE_LevelGeometry,
};

//
// Level updating.
//
#if _MSC_VER
enum ELevelTick
{
	LEVELTICK_TimeOnly		= 0,	// Update the level time only.
	LEVELTICK_ViewportsOnly	= 1,	// Update time and viewports.
	LEVELTICK_All			= 2,	// Update all.
};
#endif

//
//	FLeafRenderInfo
//

struct ENGINE_API FLeafRenderInfo
{
	TArray<AActor*>	RenderActors;
};

//
//	FStaticMeshBatchVertex
//

struct ENGINE_API FStaticMeshBatchVertex
{
	FVector	Position;
	FColor	Lighting;
	FLOAT	UVs[0];
};

//
//	FStaticMeshBatchNormalVertex
//

struct ENGINE_API FStaticMeshBatchNormalVertex
{
	FVector	Position,
			Normal;
	FColor	Lighting;
	FLOAT	UVs[0];
};

//
//	FStaticMeshBatchVertexStream
//

class ENGINE_API FStaticMeshBatchVertexStream : public FVertexStream
{
public:

	class FStaticMeshBatch*	Batch;
	QWORD					CacheId;
	INT						Size,
							NumUVs,
							Stride;
	UBOOL					Normal;

	// Constructor.

	FStaticMeshBatchVertexStream(UMaterial* Material);

	// FRenderResource interface.

	QWORD GetCacheId() { return CacheId; }
	INT GetRevision() { return 1; }

	// FVertexStream interface.

	virtual INT GetSize() { return Size; }
	virtual INT GetStride() { return Stride; }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest);
	virtual void GetRawStreamData(void** Dest,INT FirstVertex) {}
};

//
//	FStaticMeshBatchIndexBuffer
//

class ENGINE_API FStaticMeshBatchIndexBuffer : public FIndexBuffer
{
public:

	class FStaticMeshBatch*	Batch;
	QWORD					CacheId;
	INT						Size;

	// Constructor.

	FStaticMeshBatchIndexBuffer();

	// FRenderResource interface.

	QWORD GetCacheId() { return CacheId; }
	INT GetRevision() { return 1; }

	// FIndexBuffer interface.

	virtual INT GetSize() { return Size; }
#if U2_RETAIL
	virtual void GetContents(INDEXDATA* Dest);
	virtual INT GetIndexSize() { return sizeof(_WORD); }	// (retail: a function of this class alone, slot 5 of its stock table, after GetBaseIndex)
#else
	XMP_VIRTUAL INT GetIndexSize() { return sizeof(_WORD); }
	virtual void GetContents(void* Dest);
#endif
};

//
//	FStaticMeshBatch
//

class ENGINE_API FStaticMeshBatch
{
public:

	struct FBatchElement
	{
		AActor*	Actor;
		INT		SectionIndex,
				FirstIndex,
				NumPrimitives;
		_WORD	MinVertexIndex,
				MaxVertexIndex;
	};

	UMaterial*						Material;
	UBOOL							Sorted;
	TArray<FBatchElement>			Elements;
	FStaticMeshBatchVertexStream	Vertices;
	FStaticMeshBatchIndexBuffer		Indices;

	// Constructor.

	FStaticMeshBatch(UMaterial* InMaterial,UBOOL DisableSorting);

	// AddElement

	INT AddElement(AActor* Actor,INT SectionIndex);
#if U2_RETAIL
	void RemoveElement(AActor* Actor,INT SectionIndex);	// (retail only: ULevel::RemoveStaticRenderData)
#endif
};

//
//	FZoneRenderInfo
//

struct ENGINE_API FZoneRenderInfo
{
	TArray<AActor*>	AntiPortals;
};

//
// The level object.  Contains the level's actor list, Bsp information, and brush list.
//
class ENGINE_API ULevel : public ULevelBase
{
	DECLARE_CLASS(ULevel,ULevelBase,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(ULevel)

	// Number of blocks of descriptive text to allocate with levels.
	enum {NUM_LEVEL_TEXT_BLOCKS=16};

	// Main variables, always valid.
	UModel*					Model;
	UTextBuffer*			TextBlocks[NUM_LEVEL_TEXT_BLOCKS];
	DOUBLE                  TimeSeconds;
	TMap<FString,FString>	TravelInfo;

#if U2_RETAIL
	// Only valid in memory. (The retail class: 4812 bytes. Offsets from the stock constructors and ULevel::Tick.)
	FCollisionHashBase* Hash;							// 0xec
	AActor* FirstDeleted;
	struct FActorLink* NewlySpawned;
	UBOOL InTick, Ticked;
	INT iFirstDynamicActor, iFirstNetRelevantActor, NetTag;	// 0x100
	BYTE ZoneDist[64][64];								// 0x10c

	TArray<FStaticMeshBatch>		StaticMeshBatches;	// 0x110c: Only valid in game.
	TArray<FLeafRenderInfo>			LeafRenderInfo;		// Only valid in game.
	TArray<FZoneRenderInfo>			ZoneRenderInfo;		// Only valid in game.
	TArray<FProjectorRenderInfo*>	DynamicProjectors;
	TArray<AActor*>					AntiPortals;		// Only valid in game, for placed antiportals

	// 0x1148: the level's counters of the frame (ULevel::ClearStats zeroes them, ULevel::GetStats prints them:
	// "ActorTick=... Anim=... ScriptTick=... Script=... PCNPCScript=... Path=... Hear=... See=... Physics=...
	// Audio=... Move=... (NumMoves) Net=... Canvas=... T1=... T2=... T3=..."). The offsets are the stock code's;
	// the names follow GetStats' labels and the functions that count (the net counts as Unreal Tournament has them).
	INT ActorTickCycles;		// 0x1148: ULevel::Tick, around the ticks of the actors
	INT AnimTickCycles;			// 0x114c: AActor::Tick, the animation update
	INT AudioTickCycles;		// 0x1150
	INT CanvasCycles;			// 0x1154: UCanvas' drawing functions
	INT FindPathCycles;			// 0x1158: AController's path finding and reach tests
	INT PCNPCScriptCycles;		// 0x115c: AAIController::ClockScriptCycles / UnClockScriptCycles
	INT HearCycles;				// 0x1160: AActor::execMakeNoise
	INT MoveCycles;				// 0x1164: ULevel::MoveActor
	INT NetTickCycles;			// 0x1168: ULevel::TickNetClient and TickNetServer
	INT NumMoves;				// 0x116c: ULevel::MoveActor
	INT NumPV;					// 0x1170: ULevel::ServerTickClient
	INT NumReps;				// 0x1174: UActorChannel::ReplicateActor
	INT NumRPC;					// 0x1178
	INT ParticleTickCycles;		// 0x117c: AEmitter::Tick
	INT SeeCycles;				// 0x1180: AController's enemy range and visibility checks
	INT PhysicsCycles;			// 0x1184: performPhysics of actors, pawns, movers and vehicles
	INT ScriptTickCycles;		// 0x1188: the script Tick events (UConsole::Tick, AActor::TickAuthoritative)
	INT Temp1Cycles;			// 0x118c: ("T1") ULevel::Tick, the tick of the actors that were there
	INT Temp2Cycles;			// 0x1190: ("T2") ULevel::Tick, the tick of the newly spawned actors
	INT Temp3Cycles;			// 0x1194: ("T3")
	INT TraceCycles[4];			// 0x1198: ULevel::MultiLineCheck's four (FStats::Render shows them: trace, terrain, level, actor)

#ifdef WITH_KARMA
	// 0x11a8: Karma, as the stock KInitLevelKarma (0x10359420, not exported: MathEngine's libraries are linked
	// into the stock Engine.dll) fills them. The retail order: a collision space between the world and the bridge,
	// no asset factory.
	MdtWorldID      KWorld;			// 0x11a8: Dynamics
	McdSpaceID      KSpace;			// 0x11ac: Collision space (far field)
	MstBridgeID     KBridge;		// 0x11b0: Glue (callbacks etc.)
	McdModelID      KLevelModel;	// 0x11b4: Level collision model (tri-list)
#else
	void* RetailKarma11a8[4];
#endif

	// 0x11b8: Karma's debug lines (KGData, the stock 0x105f0340, keeps a pointer to this: set by ULevel::PostLoad
	// and by the level's Karma step). FLevelSceneNode::Render draws and empties them each frame.
	struct FKDebugLines
	{
		TArray<FVector> Starts;
		TArray<FVector> Ends;
		TArray<FColor> Colors;
	} KDebugLines;

	// 0x11dc: Legend's accumulators of the counters (minimum, maximum and average over the frames).
	FStatAccumulator RetailAccumulators[12];
#else
	// Only valid in memory.
	FCollisionHashBase* Hash;
	AActor* FirstDeleted;
	struct FActorLink* NewlySpawned;
	UBOOL InTick, Ticked, FinishedPrecaching;
	INT iFirstDynamicActor, iFirstNetRelevantActor, NetTag;
	BYTE ZoneDist[64][64];

	TArray<FStaticMeshBatch>		StaticMeshBatches;	// Only valid in game.
	TArray<FLeafRenderInfo>			LeafRenderInfo;		// Only valid in game.
	TArray<FZoneRenderInfo>			ZoneRenderInfo;		// Only valid in game.
	TArray<FProjectorRenderInfo*>	DynamicProjectors;
	TArray<AActor*>					AntiPortals;		// Only valid in game, for placed antiportals
	TArray<AActor*>					PostRenderDestroyActors;	// actors DestroyActor was given while the scene was drawn: PostRender destroys them
	UBOOL							BuiltRenderData;

	UBOOL bShowLineChecks;
	UBOOL bShowExtentLineChecks;
	UBOOL bShowPointChecks;

	// Temporary stats.
//	INT NetTickCycles, ActorTickCycles, AudioTickCycles, FindPathCycles; 
//	INT	MoveCycles, NumMoves, NumReps, NumPV, NumRPC, SeePlayer, CanvasCycles;
//	INT Spawning, Unused;
    
#ifdef WITH_KARMA
    MdtWorldID      KWorld; /* Dyanmics */
    MstBridgeID     KBridge; /* Glue (callbacks etc.) */
	MeAssetFactory*	KAssetFactory; /* Used for instancing ragdolls etc. */
    
    McdModelID      KLevelModel; /* Level collision model (usually tri-list) */    

	TArray<AActor*> Ragdolls; // Currently active ragdolls. Oldest first.
	TArray<KarmaTriListData*> TriListPool; // 'Spare' tri-lists to be used by ragdolls etc.

	// This is the list that is iterated over when generating contacts.
	// Things in this list should have Physics of PHYS_Karma or PHYS_KarmaRagDoll, and bBlockKarma == true.
	// This list will still contain actors even if their geometry is NULL though.
	TArray<AActor*> KContactGenActors;

	TMap<KModelPairType, McdModelPairID> OverlapPairs;

	// Contains pairs of models that have no collision between them.
	// This does NOT include intra-skeletal disabled models. Those are held in USkeletalMeshInstance KSkelDisableTable.
	TMap<KModelPairType, UBOOL>	KDisableTable; 
#endif
	
#endif

	// Constructor.
	ULevel( UEngine* InEngine, UBOOL RootOutside );

	// UObject interface.
	void Serialize( FArchive& Ar );
	void Destroy();
	void PostLoad();

	// ULevel interface.
	// The retail ULevel's own virtual functions, slots 28 to 71 of the stock Engine.dll's table, in its order and
	// with its signatures (tools/re/slots.py). What XMP has differently is noted; XMP's own follow as plain functions.
	virtual void Modify( UBOOL DoTransArrays=0 );
	virtual void SetActorCollision( UBOOL bCollision, UBOOL bFastClear = 0 );
#if !U2_RETAIL
	virtual void ShowControllers(); //NEW (mdf)
#endif
	virtual void Tick( ELevelTick TickType, FLOAT DeltaSeconds );
	virtual void TickNetClient( FLOAT DeltaSeconds );
	virtual void TickNetServer( FLOAT DeltaSeconds );
#if U2_RETAIL
	virtual INT ServerTickClient( UNetConnection* Conn, FLOAT DeltaSeconds );		// (XMP: ServerTickClients, all at once)
#else
	virtual INT ServerTickClients( FLOAT DeltaSeconds );
#endif
	virtual void ReconcileActors();
	virtual void RememberActors();
	virtual UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar=*GLog );
	virtual void ShrinkLevel();
	virtual void CompactActors();
	virtual UBOOL Listen( FString& Error );
	virtual UBOOL IsServer();
	virtual UBOOL MoveActor( AActor *Actor, FVector Delta, FRotator NewRotation, FCheckResult &Hit, UBOOL Test=0, UBOOL IgnorePawns=0, UBOOL bIgnoreBases=0, UBOOL bNoFail=0 );
	virtual UBOOL FarMoveActor( AActor* Actor, FVector DestLocation, UBOOL Test=0, UBOOL bNoCheck=0, UBOOL bAttachedMove=0 );
	virtual void ValidateRefs(); //NEW (mdf) tbd: object refs validation
#if U2_RETAIL
	virtual void CheckPathSizes();													// (retail only)
	virtual UBOOL DestroyActor( AActor* Actor, UBOOL bNetForce=0, UBOOL bNotInActorList=0 );	// (XMP: two parameters)
	virtual UBOOL DestroyStaticActor( AActor* Actor, UBOOL bNetForce=0 );			// (retail only)
#else
	UBOOL EditorDestroyActor( AActor* Actor );
	virtual UBOOL DestroyActor( AActor* Actor, UBOOL bNetForce=0 );
#endif
	virtual void CleanupDestroyed( UBOOL bForce );
#if U2_RETAIL
	virtual AActor* SpawnActor( UClass* Class, FName InName=NAME_None, FVector Location=FVector(0,0,0), FRotator Rotation=FRotator(0,0,0), AActor* Template=NULL, UBOOL bNoCollisionFail=0, UBOOL bRemoteOwned=0, AActor* Owner=NULL, APawn* Instigator=NULL, AActor* DefaultsModifier=NULL, UBOOL bNotInActorList=0 );	// (XMP: nine parameters)
#else
	virtual AActor* SpawnActor( UClass* Class, FName InName=NAME_None, FVector Location=FVector(0,0,0), FRotator Rotation=FRotator(0,0,0), AActor* Template=NULL, UBOOL bNoCollisionFail=0, UBOOL bRemoteOwned=0, AActor* Owner=NULL, APawn* Instigator=NULL );
#endif
	virtual ABrush*	SpawnBrush();
	virtual void SpawnViewActor( UViewport* Viewport );
	virtual APlayerController* SpawnPlayActor( UPlayer* Viewport, ENetRole RemoteRole, const FURL& URL, FString& Error );
	virtual UBOOL FindSpot( FVector Extent, FVector& Location );
	virtual UBOOL CheckSlice( FVector& Location, FVector Extent, INT& bKeepTrying );
	virtual UBOOL CheckEncroachment( AActor* Actor, FVector TestLocation, FRotator TestRotation, UBOOL bTouchNotify );
	virtual UBOOL SinglePointCheck( FCheckResult& Hit, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors );
	virtual UBOOL EncroachingWorldGeometry( FCheckResult& Hit, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level);
	virtual UBOOL SingleLineCheck( FCheckResult& Hit, AActor* SourceActor, const FVector& End, const FVector& Start, DWORD TraceFlags, FVector Extent=FVector(0,0,0) );
#if U2_RETAIL
	virtual FCheckResult* MultiPointCheck( FMemStack& Mem, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors );	// (XMP: two more parameters)
#else
	virtual FCheckResult* MultiPointCheck( FMemStack& Mem, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors, UBOOL bOnlyWorldGeometry=0, UBOOL bSingleResult=0 );
#endif
	virtual FCheckResult* MultiLineCheck( FMemStack& Mem, FVector End, FVector Start, FVector Size, ALevelInfo* LevelInfo, DWORD TraceFlags, AActor* SourceActor );
#if U2_RETAIL
	virtual FString GetStats( INT RetailUnknown, FLOAT RetailUnknownTime );			// (retail only)
	virtual void ClearStats();														// (retail only)
	virtual const struct FBspSurf* GetCoPlanarSurface( const FCheckResult& Hit );	// (retail only)
	virtual void DetailChange( UBOOL NewDetail );									// (XMP: three detail modes)
#else
	virtual void DetailChange( EDetailMode NewDetailMode );
#endif
	virtual INT TickDemoRecord( FLOAT DeltaSeconds );
	virtual INT TickDemoPlayback( FLOAT DeltaSeconds );
	virtual void UpdateTime( ALevelInfo* Info );
	virtual UBOOL IsPaused();
#if U2_RETAIL
	virtual void ShowControllers(); //NEW (mdf)
	virtual void WelcomePlayer( UNetConnection* Connection, TCHAR* Optional=TEXT("") );
#else
	#if UNICODE
	virtual void WelcomePlayer( UNetConnection* Connection, TCHAR* Optional=TEXT("") );
	#else
	virtual void WelcomePlayer( UNetConnection* Connection, char* Optional = "" );
	#endif
	virtual void PostRender();
	virtual void BuildRenderData();
#endif

	// Sound
	virtual UBOOL IsAudibleAt( FVector SoundLocation, FVector ListenerLocation, AActor* SoundActor = NULL, ESoundOcclusion SoundOcclusion = OCCLUSION_Default );
	virtual FLOAT CalculateRadiusMultiplier( INT Zone1, INT Zone2 );

	// (no BuildRenderData in the retail ULevel: PostLoad does it)

	// FNetworkNotify interface.
	EAcceptConnection NotifyAcceptingConnection();
	void NotifyAcceptedConnection( class UNetConnection* Connection );
	UBOOL NotifyAcceptingChannel( class UChannel* Channel );
	ULevel* NotifyGetLevel() {return this;}
	void NotifyReceivedText( UNetConnection* Connection, const TCHAR* Text );
	void NotifyReceivedFile( UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped );
	UBOOL NotifySendingFile( UNetConnection* Connection, FGuid GUID );

	// Accessors.
	ABrush* Brush()
	{
		guardSlow(ULevel::Brush);
		check(Actors.Num()>=2);
		check(Actors(1)!=NULL);
		check(Actors(1)->Brush!=NULL);
		return (ABrush*)Actors(1);
		unguardSlow;
	}
	INT GetActorIndex( AActor* Actor )
	{
		guard(ULevel::GetActorIndex);
		for( INT i=0; i<Actors.Num(); i++ )
			if( Actors(i) == Actor )
				return i;
		appErrorf( TEXT("Actor not found: %s"), Actor->GetFullName() );
		return INDEX_NONE;
		unguard;
	}
	ALevelInfo* GetLevelInfo()
	{
		guardSlow(ULevel::GetLevelInfo);
		checkSlow(Actors(0));
		checkSlow(Actors(0)->IsA(ALevelInfo::StaticClass()));
		return (ALevelInfo*)Actors(0);
		unguardSlow;
	}
	AZoneInfo* GetZoneActor( INT iZone )
	{
		guardSlow(ULevel::GetZoneActor);
		return Model->Zones[iZone].ZoneActor ? Model->Zones[iZone].ZoneActor : GetLevelInfo();
		unguardSlow;
	}
	void UpdateTerrainArrays();
#if U2_RETAIL
	void RemoveStaticRenderData( AActor* Actor );	// (retail only)
#endif
#if U2_RETAIL
	void KForceConFrameUpdate();	// (retail only: stock 0x10353d10, in KConstraint.cpp)
	class ULevelDesc* GetLevelDesc();	// (retail only: stock 0x103198f0)
#endif
#if U2_RETAIL
	UBOOL EditorDestroyActor( AActor* Actor );	// (retail)
#else
	UBOOL ToFloor( AActor* InActor, UBOOL InAlign, AActor* InIgnoreActor );
#endif
};

/*-----------------------------------------------------------------------------
	Iterators.
-----------------------------------------------------------------------------*/

//
// Iterate through all static brushes in a level.
//
class FStaticBrushIterator
{
public:
	// Public constructor.
	FStaticBrushIterator( ULevel *InLevel )
	:	Level   ( InLevel   )
	,	Index   ( -1        )
	{
		checkSlow(Level!=NULL);
		++*this;
	}
	void operator++()
	{
		do
		{
			if( ++Index >= Level->Actors.Num() )
			{
				Level = NULL;
				break;
			}
		} while
		(	!Level->Actors(Index)
		||	!Level->Actors(Index)->IsStaticBrush() );
	}
	ABrush* operator* ()
	{
		checkSlow(Level);
		checkSlow(Index<Level->Actors.Num());
		checkSlow(Level->Actors(Index));
		checkSlow(Level->Actors(Index)->IsStaticBrush());
		return (ABrush*)Level->Actors(Index);
	}
	ABrush* operator-> ()
	{
		checkSlow(Level);
		checkSlow(Index<Level->Actors.Num());
		checkSlow(Level->Actors(Index));
		checkSlow(Level->Actors(Index)->IsStaticBrush());
		return (ABrush*)Level->Actors(Index);
	}
	operator UBOOL()
	{
		return Level != NULL;
	}
protected:
	ULevel*		Level;
	INT		    Index;
};

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

