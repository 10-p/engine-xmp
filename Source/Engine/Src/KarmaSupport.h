/*=============================================================================
	KarmaSupport.h

    Engine-internal Karma Integration Functions
=============================================================================*/
#ifndef KARMA_SUPPORT_H
#define KARMA_SUPPORT_H
#include "KDebugDraw.h"

const int K_collisionModelsMaxCount = 2500;

#define ME_GRAVSCALE			((MeReal)1)

// These are in Unreal units
#define ME_MAX_KARMA_SPEED		(2500.0f)
#define ME_MAX_RAGDOLL_SPEED	(800.0f)

/* Karma integration global data. */
typedef struct _KarmaGlobals
{
    /* Used for batching/displaying Karma debug lines */
    // (Retail: the level's KDebugLines - ULevel+0x11b8 - set by the level's Karma step. The retail struct is
    // this pointer, XMP's members up to bAutoEvolve, and nothing after: 0x12230 bytes, the framework at 0x12010.)
#if U2_RETAIL
    struct ULevel::FKDebugLines* DebugLines;
#endif

    /* Temporary storage for querying/colliding triangles. */
    KarmaTriListData TriListData;

    /* We need one McdFramework throughout lifetime to persist McdGeometry. */
    McdFrameworkID Framework;
    
    /* This holds all mefiles loaded */
    MeAssetDB* AssetDB;

    /*  This acts as a 'cache' for McdGeometrys. 
        Also use to keep track of total number of McdModels and McdGeometrys */
    McdGeomMan* GeomMan;

    /* Used by memory manager to mark where allocations occur. */
    TCHAR SectionName[256];

    /* We should shutdown GameKarma when possible. */
    MeBool bShutdownPending;

    MeReal TimeStep;

    /* Debug-draw flags. */
    int DebugDrawOpt; /* SEE EKDebugDrawOptions */

    MeBool bDoTick;
    MeBool bAutoEvolve;
#if !U2_RETAIL
	MeBool bUseSafeTime;
	// (CE Engine.dll KInitGameKarma 0x103d2960 allocates 0x15250 bytes: CE's struct has these two; nothing reads them)
	MeBool bDisableTriCollision; // only for testing safe-time and such...
	MeBool bDebugContacts;

	int ModelCount;
	int GeometryCount;

	// Temporary model pair container, for filtering pairs.
	McdModelPairContainer* filterPairs;

	// Temporary array of triangle collision pointers.
	// Used when querying staticmeshes to find nearby triangles in KTriListQuery.
	TArray<FStaticMeshCollisionTriangle*> StaticMeshTris;
#endif

} KarmaGlobals;
#if U2_STOCK_ABI
static_assert( sizeof(KarmaGlobals)==0x12230 && __builtin_offsetof(KarmaGlobals,Framework)==0x12010 && __builtin_offsetof(KarmaGlobals,SectionName)==0x1201c
	&& __builtin_offsetof(KarmaGlobals,DebugDrawOpt)==0x12224 && __builtin_offsetof(KarmaGlobals,bAutoEvolve)==0x1222c, "the retail KarmaGlobals" );
#endif



// Useful in a few places...
#define RTN_WITH_ERR_IF(test, error) {if(test) {debugf(TEXT(error)); return;}}

extern ENGINE_API KarmaGlobals* KGData;

const MeReal K_ME2UMassScale = (MeReal)100;
const MeReal K_U2MEMassScale = (MeReal)0.01;

void    MEAPI KLineDraw(MeVector3 start, MeVector3 end, MeReal r, MeReal g, MeReal b);
void    MEAPI KSetSecName(TCHAR* name);


/* KTODO: Maybe make C++ methods. This way keeps them separate though. */
void    MEAPI KInitGameKarma();
void    ENGINE_API KTermGameKarma();

void    MEAPI KInitLevelKarma(ULevel* level);
void    MEAPI KTermLevelKarma(ULevel* level);

void    MEAPI KTickLevelKarma(ULevel* level, FLOAT DeltaSeconds);

void    MEAPI KInitActorCollision(AActor* actor, UBOOL makeNull);
void    MEAPI KTermActorCollision(AActor* actor);

void    MEAPI KInitActorDynamics(AActor* actor);
void    MEAPI KTermActorDynamics(AActor* actor);

void    MEAPI KInitActorKarma(AActor* actor);
void    MEAPI KTermActorKarma(AActor* actor);

void    MEAPI KInitConstraintKarma(AKConstraint* con);
void    MEAPI KTermConstraintKarma(AKConstraint* con);

void    MEAPI KInitSkeletonKarma(USkeletalMeshInstance* inst);
void    MEAPI KTermSkeletonKarma(USkeletalMeshInstance* inst);

void	MEAPI KTermStaticMeshCollision(UStaticMesh* smesh);

void    MEAPI KModelDestroy(McdModelID model);
void    MEAPI KGeometryDestroy(McdGeometryID geom);

UBOOL   MEAPI KExecCommand(const TCHAR* Cmd, FOutputDevice* Ar);

void	MEAPI KCheckActor(AActor* actor);

AActor*	MEAPI KBodyGetActor(MdtBodyID body);
AActor*	MEAPI KModelGetActor(McdModelID model);

void	MEAPI KUpdateJoined(AActor* actor, UBOOL newTag);

void	MEAPI KSetActorCollision(AActor* actor, UBOOL newBlock);

void		  KSetSkelVel(USkeletalMeshInstance* inst, FVector Velocity, FVector AngVelocity);


/* *** INTEGRATION INTERNAL *** */

// Farfield stuff
#if !U2_RETAIL
KModelPairType KModelsToKey(McdModelID m1, McdModelID m2);
#endif

void		  KUpdateContacts(TArray<AActor*> &actors, ULevel* level, UBOOL bDoubleRateActors);
void          KHandleCollisions(McdModelPairContainer* pairs, ULevel* level);

void		  KHelloModelPair(McdModelPairID pair, ULevel* level);
void		  KGoodbyeModelPair(McdModelPairID pair, ULevel* level);
void          KGoodbyePair(McdModelID model1, McdModelID model2, ULevel* level);
void		  KGoodbyeAffectedPairs(McdModelID model, ULevel* level);
void		  KGoodbyeActorAffectedPairs(AActor* actor);

void		  KEnablePairCollision(McdModelID m1, McdModelID m2, ULevel* level);
void		  KDisablePairCollision(McdModelID m1, McdModelID m2, ULevel* level);

void		  KActorContactGen(AActor* actor, UBOOL gen);

MeBool		  KBatchIntersectEach(McdBatchContext *context,
                      McdModelPairContainer *pairs,
                      McdIntersectResult* resultArray, 
                      int *resultCount,
                      int resultMaxCount,
                      McdContact* contactArray,
                      int *contactCount,
                      int contactMaxCount);

// Trilist stuff
void		  KUpdateRagdollTrilist(AActor* actor, UBOOL bDoubleRateActors);
void	MEAPI KTriListQuery(ULevel* level, FSphere* sphere, KarmaTriListData* triData);
// (Retail: these put their triangles straight into the list Karma hands the generator.)
#if U2_RETAIL
void	MEAPI KAddBSPTriangles(UModel* model, INT iNode, const FSphere* Sphere, McdUserTriangle* triangles);
void	MEAPI KAddStaticMeshTriangles(UStaticMesh* mesh, INT iNode, const FSphere* Sphere, McdUserTriangle* triangles);
void	MEAPI KAddHeightmapTriangles(ATerrainInfo* t, INT min[2], INT max[2], McdUserTriangle* triangles);
#endif
int		MEAPI KTriListGenerator(McdModelPair* modelTriListPair,
								McdUserTriangle *triangle,
								MeVector3 pos, 
								MeReal radius,
								int maxTriangles);
#if !U2_RETAIL
MeBool		  KBoxTriangleListIntersect( McdModelPair* p, McdIntersectResult *result );
UBOOL		  KShouldStopKarma(AActor* actor);
#endif

// Asset DB
void    MEAPI KCreateAssetDB(MeAssetDB** db, McdGeomMan** gm);
McdModelID MEAPI KModelCreateFromMeFAssetPart(MeFAssetPart *part, McdGeometryID g, MdtWorldID world, MeMatrix4Ptr assetTM);

// Other
void    MEAPI KWorldStepSafeTime(MdtWorldID w, MeReal stepSize, ULevel* level, UBOOL bDoubleRateActors);

void		  KBodySetInertiaTensor(const MdtBodyID b, const MeMatrix3 i);
void		  KBodySetMass(const MdtBodyID b, const MeReal mass);
void		  KGMDestroyGeometry(McdGeomMan* gm, McdGeometryID geom);

void	MEAPI KLevelDebugDrawConstraints(const ULevel* Level);

void    MEAPI KFindNearestActorBody(AActor* actor, MeVector3 pos, FName boneName, MdtBodyID* ab, McdModelID* am);

void		  KBodyTermKConstraints(MdtBodyID body);

FName		  KBoneNameFromElementIndex(USkeletalMesh* smesh, INT ElementIndex);

#if U2_RETAIL
class ASVehicle;
#endif
void		  KTermSVehicleDynamics(ASVehicle* v);

// Memory Handlers
void*   MEAPI KMemCreate(size_t bytes);
void    MEAPI KMemDestroy(void *const block);
void*   MEAPI KMemResize(void *const block, size_t bytes);
void*   MEAPI KMemCreateZeroed(size_t bytes);

void	MEAPI KPoolMallocInit(MePool* pool, int poolSize, int structSize, int alignment);
void	MEAPI KPoolMallocDestroy(MePool* pool);
void	MEAPI KPoolMallocReset(MePool* pool);
void*	MEAPI KPoolMallocGetStruct(MePool* pool);
void	MEAPI KPoolMallocPutStruct(MePool* pool, void* s);
int		MEAPI KPoolMallocGetUsed(MePool* pool);
int		MEAPI KPoolMallocGetUnused (MePool* pool);

// Message Handlers
// (Retail: two show functions and one handler; the names are those of the stock functions' guards.)
#if U2_RETAIL
void    MEAPI KDebugShow(const int level,const char *const string);
void    MEAPI KErrorShow(const int level,const char *const string);
void    MEAPI KMessageHandler(const int level, const char *const format,va_list ap);
#else
void    MEAPI KMessageShow(const int level,const char *const string);
void    MEAPI KDebugHandler(const int level, const char *const format,va_list ap);
void    MEAPI KErrorHandler(const int level, const char *const format,va_list ap);
#endif

#endif
