//=============================================================================
// ParticleSystems.h: ParticleSystems-specific package header
//=============================================================================

#ifndef _INC_ParticleSystems
#define _INC_ParticleSystems

/*-----------------------------------------------------------------------------
	Dependencies.
-----------------------------------------------------------------------------*/

#include "Core.h"
#include "Engine.h"

/*----------------------------------------------------------------------------
	API.
----------------------------------------------------------------------------*/

#ifndef PARTICLESYSTEMS_API
	#define PARTICLESYSTEMS_API DLL_IMPORT
#endif

class AParticleGenerator;
class UParticleTemplate;
class UParticle;
class UForce;
class UForceVars;

typedef UParticle* FParticleHandle;

/*-----------------------------------------------------------------------------
	Statistics.
-----------------------------------------------------------------------------*/

// The retail game keeps its statistics in the engine's FStats object (UEngine::Stats), as plain counters.
// Engine's UnStats.h declares XMP's FStats (GStats, tables of named counters), which the retail Engine.dll
// does not have, so the five counters the particle systems write are declared here, at their places in the
// retail FStats (read from the stock ParticleSystems.dll: AParticleGenerator::ManualTick and Render).
// !!This belongs in Engine's UnStats.h, with the rest of the retail FStats.
#if U2_RETAIL
struct FParticleStats
{
	DWORD DrawCycles;		// FStats+0x28: cycles in AParticleGenerator::Render's templates
	DWORD TickCycles;		// FStats+0x2c: cycles in ParticleTick
	DWORD ForceCycles;		// FStats+0x30: cycles in ForceTick
	DWORD NumForces;		// FStats+0x34
	DWORD NumParticles;		// FStats+0x38: particles drawn
	DWORD Flushes;			// FStats+0x3c: sprite buffers drawn because they were full (FSpriteRenderer::Flush)
};
inline FParticleStats& ParticleStats( class FStats* Stats )
{
	return *(FParticleStats*)((BYTE*)Stats + 0x28);
}
inline FParticleStats& ParticleStats( ULevel* Level )
{
	return ParticleStats( Level->Engine->Stats );
}

/*-----------------------------------------------------------------------------
	Floating point as the stock code rounds it.
-----------------------------------------------------------------------------*/

// The game runs the x87 at 53 bits (the stock D3DDrv creates its device with D3DCREATE_FPU_PRESERVE and nothing
// sets the precision): a float the stock code stores and reads back is rounded to float, while clang keeps the
// value it just stored in a register unrounded (fsts) and goes on with that. PSRound is the stored float: use it
// where the stock code stores a value and reads it back, and where an accumulated value decides a count (the
// emission timers: a last-digit difference there makes a particle come a tick early, and then every random draw
// after it differs).
inline FLOAT PSRound( FLOAT X )
{
	volatile FLOAT Stored = X;
	return Stored;
}

/*-----------------------------------------------------------------------------
	Client settings.
-----------------------------------------------------------------------------*/

// UClient::GetDefaultSettings(), by a call of Engine.dll's copy, as the stock DLL does. The function is inline in
// UnCamera.h with a static variable; compiled into this package, clang refers to that variable in Engine.dll
// under another decorated name than the one Visual C++ gave it there (the number of its scope), which does not
// link. !!Take this out when UnCamera.h no longer has the body in the header for the retail build.
inline UClient* ParticleClientSettings()
{
	static UClient* (*volatile GetDefaultSettings)() = &UClient::GetDefaultSettings;
	return GetDefaultSettings();
}
#endif


/*-----------------------------------------------------------------------------
	Macros.
-----------------------------------------------------------------------------*/

#define ZERO_OUT(a) appMemset(&(a),0,sizeof((a)));
#define FOR_ALL(a) for(INT i=0;i<(a).Num();i++)


/*-----------------------------------------------------------------------------
	Particle creation.
-----------------------------------------------------------------------------*/

#define NEW_PARTICLE(clas) CreateParticle<clas>()
template< class T > T* CreateParticle()
{
	T* P = new T();
	return P;
}

class particleClass* StringFindParticleClass( const TCHAR* Class );

template< class T > T* ParticleCast( UParticle* A )
{
	return (A && A->IsA(T::StaticClass())) ? (T*)A : NULL;
}

template< class T > T* ParticleCastChecked( UParticle* A )
{
	T* P = ParticleCast<T>(A);
	if(!P) appErrorf(TEXT("ParticleCastChecked of %s to %s failed!"),A?*A->GetClassName():TEXT("NULL"),T::StaticClass()->GetName());
	return P;
}

/*-----------------------------------------------------------------------------
	ForceVar creation.
-----------------------------------------------------------------------------*/

#define NEW_FORCEVARS(clas) CreateForceVars<clas>()
template< class T > T* CreateForceVars()
{
	T* V = new T();
	return V;
}

class forcevarsClass* StringFindForceVarsClass( const TCHAR* Class );

template< class T > T* ForceVarsCast( UForceVars* A )
{
	return (A && A->IsA(T::StaticClass())) ? (T*)A : NULL;
}

template< class T > T* ForceVarsCastChecked( UForceVars* A )
{
	T* V = ForceVarsCast<T>(A);
	if(!V) appErrorf(TEXT("ForceVarsCastChecked of %s to %s failed!"),A?*A->GetClassName():TEXT("NULL"),T::StaticClass()->GetName());
	return V;
}

/*-----------------------------------------------------------------------------
	FSTRUCT_Particle.
-----------------------------------------------------------------------------*/

class PARTICLESYSTEMS_API FSTRUCT_Particle
{
public:
	// Variables.
	FLOAT LifeSpan;

	FLOAT Weight;

	FLOAT MaxInitialVelocity;
	FLOAT MinInitialVelocity;

	FLOAT MaxDrawScale;
	FLOAT MinDrawScale;

	FLOAT MaxScaleGlow;
	FLOAT MinScaleGlow;

	BYTE GrowPhase;
	FLOAT MaxGrowRate;
	FLOAT MinGrowRate;

	BYTE FadePhase;
	FLOAT MaxFadeRate;
	FLOAT MinFadeRate;

	// Constructors.
	FSTRUCT_Particle() {}

	// Serializer.
	friend FArchive& operator<<( FArchive &Ar, FSTRUCT_Particle &P )
	{
		return Ar << P.LifeSpan << P.Weight << P.MaxInitialVelocity << P.MinInitialVelocity << P.MaxDrawScale << P.MinDrawScale << P.MaxScaleGlow << P.MinScaleGlow << P.GrowPhase << P.MaxGrowRate << P.MinGrowRate << P.FadePhase << P.MaxFadeRate << P.MinFadeRate;
	}
};

class PARTICLESYSTEMS_API FAdditionalData
{
public:
	// Variables.
	FRotator MaxInitialRotation;
	FRotator MinInitialRotation;
	FRotator MaxRotationRate;
	FRotator MinRotationRate;

	// Constructors.
	FAdditionalData() {}

	// Serializer.
	friend FArchive& operator<<( FArchive &Ar, FAdditionalData &D )
	{
		return Ar << D.MaxInitialRotation << D.MinInitialRotation << D.MaxRotationRate << D.MinRotationRate;
	}
};

class PARTICLESYSTEMS_API FElectricArc
{
public:
	// Variables.
	AActor* Actor;
	FVector Offset;
	FVector Point;
	FLOAT LifeSpan;
	INT iTri;
	class ABendiBeamGenerator* Arc;

	// Constructors.
	FElectricArc() {}
};

struct PARTICLESYSTEMS_API QuadPointInfo
{
	FVector Location;
	FColor Color;
	FLOAT Width;
};


/*-----------------------------------------------------------------------------
	Macros.
-----------------------------------------------------------------------------*/

#define NOTE(func)
//#define NOTE(func) func
#define NOTE1(func) func

#define RADIANS(d)	(FLOAT)((FLOAT)(d)*PI/180.f)
#define DEG(r)		(INT)(((r)*180.f/PI)+0.5f)

inline FLOAT AccuteDifference( FLOAT A, FLOAT B )
{
	FLOAT R = B - A;

	if( R < 0  ) R = -R;
	if( R > PI ) R = 2*PI - R;

	return R;
}

inline FVector CalcPerpAxis( FVector& A, FVector& B )
{
	FVector Seg = (A - B).SafeNormal();
	return FVector( Seg.Y, -Seg.X, 0 );	// Seg CROSS vect(0,0,1)
}

#define FORCE_EVENT(evnt) \
{ \
	UBOOL GIsScriptableSaved=1; \
	Exchange(GIsScriptable,GIsScriptableSaved); \
	evnt; \
	Exchange(GIsScriptable,GIsScriptableSaved); \
}


// Particle iteration macros.
//
// Generally you'll want to use the pair:
//
// PARTICLE_ITERATOR_BEGIN
//     [insert per-particle code here]
// PARTICLE_ITERATOR_END
//
// When you need to also do stuff on a per-template basis, you can split things up as follows:
//
// TEMPLATE_ITERATOR_BEGIN
//     [insert per-template code here]
//     PARTICLE_ITERATOR_BEGIN1               (note the 1)
//         [insert per-particle code here]
//     PARTICLE_ITERATOR_END1                 (note the 1)
// TEMPLATE_ITERATOR_END
//
// PARTICLE_ITERATOR_BEGIN1 can also be replaced by:
// PARTICLE_ITERATOR_NO_STASIS_BEGIN1 if you need to affect all particle regardless of stasis status, and:
// PARTICLE_ITERATOR_SAFE_BEGIN1 which is slower but necessary if you're planning to screw with the ParticleList (example: deleting particles).

#define TEMPLATE_ITERATOR_BEGIN \
	for( INT iTemplate = 0; iTemplate < (bIterateAll ? System->ParticleTemplates.Num() : AffectedTemplates.Num()); iTemplate++ ) { \
		UParticleTemplate* Template = (bIterateAll ? System->ParticleTemplates(iTemplate) : AffectedTemplates(iTemplate)); \
		check(Template!=NULL); /*!!Slow*/

// (Retail: the stock code stores the particle's time step as a float.)
#if U2_RETAIL
#define PARTICLE_ITERATOR_STASIS_CHECK \
			if( Particle->StasisTimer < DeltaSeconds ) { \
				FLOAT DeltaTime = PSRound( DeltaSeconds - Particle->StasisTimer ); \
				(void)DeltaTime; /* Shut up compiler warning */
#else
#define PARTICLE_ITERATOR_STASIS_CHECK \
			if( Particle->StasisTimer < DeltaSeconds ) { \
				FLOAT DeltaTime = DeltaSeconds - Particle->StasisTimer; \
				(void)DeltaTime; /* Shut up compiler warning */
#endif

#define PARTICLE_ITERATOR_LIFESPAN_CHECK \
				if( Particle->LifeSpan > 0.f ){

#define PARTICLE_ITERATOR_BEGIN1 \
		for( INT i=0; i<Template->ParticleList.Num(); i++ ){ UParticle* Particle = Template->ParticleList(i); \
			PARTICLE_ITERATOR_STASIS_CHECK \
			PARTICLE_ITERATOR_LIFESPAN_CHECK

#define PARTICLE_ITERATOR_NO_STASIS_BEGIN1 \
		for( INT i=0; i<Template->ParticleList.Num(); i++ ){ UParticle* Particle = Template->ParticleList(i);

#define PARTICLE_ITERATOR_SAFE_BEGIN1 \
		for( INT i=0; i<Template->ParticleList.Num(); i++ ){ UParticle* Particle = Template->ParticleList(i); \
			PARTICLE_ITERATOR_STASIS_CHECK

#define PARTICLE_ITERATOR_BEGIN \
	TEMPLATE_ITERATOR_BEGIN \
	PARTICLE_ITERATOR_BEGIN1

#define PARTICLE_ITERATOR_NO_STASIS_BEGIN \
	TEMPLATE_ITERATOR_BEGIN \
	PARTICLE_ITERATOR_NO_STASIS_BEGIN1

#define TEMPLATE_ITERATOR_END	}
#define PARTICLE_ITERATOR_END1	} } }
#define PARTICLE_ITERATOR_NO_STASIS_END1 }
#define PARTICLE_ITERATOR_SAFE_END1 } }

#define PARTICLE_ITERATOR_END \
	PARTICLE_ITERATOR_END1 \
	TEMPLATE_ITERATOR_END

#define PARTICLE_ITERATOR_NO_STASIS_END \
	PARTICLE_ITERATOR_NO_STASIS_END1 \
	TEMPLATE_ITERATOR_END


// ForceVar macros.
//
// IMPORTANT: These are implemented as macros so we can avoid unnecessary casting with calls to GET_FORCEVARS, etc.
// We could get around this in C++ using template classes, unfortunately though, UnrealScript doesn't support templated classes.
//
// NOTE: These should only be used within subclasses of UForce.
//
// GET_FORCEVARS(t,p) should usually be followed by if(Vars){...}, otherwise use GET_FORCEVARS_CHECKED.
//
// Any force that needs to do things on a per-particle basis should use ForceVars.
// Just put a DECLARE_ADDITIONALVARS_CLASS in your .h file, and a
// IMPLEMENT_ADDITIONALVARS_CLASS(n) in your .cpp file.  See existing classes for example usage.
// You'll also need to implement InitParticle().  This is usually where you'll use ATTACH_FORCEVARS.

#define GET_FORCEVARS(type,particle) \
	type* Vars = (type*)particle->AdditionalVars.FindRef( this );

#if U2_RETAIL
#define GET_FORCEVARS_CHECKED(type,particle) \
	type* Vars = (type*)particle->AdditionalVars.FindRef( this ); \
	if(!Vars){ debugf(NAME_Warning,TEXT("Failed to get ForceVars (%s) of %s!"),TEXT(#type),particle?*particle->GetClassName():TEXT("NULL")); return; }
#else
// (CE ParticleSystems.dll, e.g. UFadeOutForce::Apply 0x10051530) A particle without the force's vars ends the
// force's work, with no warning.
#define GET_FORCEVARS_CHECKED(type,particle) \
	type* Vars = (type*)particle->AdditionalVars.FindRef( this ); \
	if(!Vars) return;
#endif
//	check(Vars!=NULL);	/*checkSlow(Vars!=NULL);*/

#define ATTACH_FORCEVARS(type,particle) \
	type* Vars = ForceVarsCastChecked<type>(type::StaticClass()->CreateInstance()); \
	particle->AdditionalVars.Set( this, Vars ); \
	NOTE(debugf(TEXT("(%s) Attached %s to %s"), GetFullName(), Vars->GetClassName(), particle->GetClassName() ));

#define DETACH_FORCEVARS(type,particle) \
	NOTE(debugf(TEXT("(%s)DETACH_FORCEVARS( %s )"), GetFullName(), particle->GetClassName() )); \
	GET_FORCEVARS(type,particle); \
	if( Vars ) \
	{ \
		particle->AdditionalVars.Remove( this ); \
		NOTE(debugf(TEXT("(%s) Detached %s from %s"), GetFullName(), Vars->GetClassName(), particle->GetClassName() )); \
		delete Vars; \
	} else { NOTE(debugf(TEXT("(%s) Attempt to detatch ForceVar from %s failed: ForceVar not found."), GetFullName(), particle->GetClassName() )); }

#if U2_RETAIL
#define DECLARE_ADDITIONALVARS_CLASS \
	public: \
	void NotifyAttachedToSystem( AParticleGenerator* System ); \
	void NotifyParticleCreated( AParticleGenerator* System, UParticle* &Particle ); \
	void NotifyDetachedFromSystem( AParticleGenerator* System ); \
	void NotifyParticleDestroyed( AParticleGenerator* System, UParticle* &Particle ); \
	private: \
	void InitParticle( UParticle* Particle ); \
	void UnInitParticle( UParticle* Particle ); \
	public:
#else
#define DECLARE_ADDITIONALVARS_CLASS \
	public: \
	void NotifyAttachedToSystem( AParticleGenerator* System ); \
	void NotifyExternallyAttached( UParticleTemplate* Template ); \
	void NotifyParticleCreated( AParticleGenerator* System, UParticle* &Particle ); \
	void NotifyDetachedFromSystem( AParticleGenerator* System ); \
	void NotifyExternallyDetached( UParticleTemplate* Template ); \
	void NotifyParticleDestroyed( AParticleGenerator* System, UParticle* &Particle ); \
	private: \
	void InitParticle( UParticle* Particle ); \
	void UnInitParticle( UParticle* Particle ); \
	public:
#endif

// *cough*HACK*cough*
//
// Because we don't have the ability to override these functions within the same class (see IMPORTANT note above for why),
// I've added pre- and post- entry points within these functions to allow you to specify additional functions to call before or after.
//
// Be careful.

#define IMPLEMENT_ADDITIONALVARS_CLASS(name) \
	IMPLEMENT_ADDITIONALVARS_CLASS_OVERRIDE(name,{},{},{},{},{},{},{},{},{},{})

#define IMPLEMENT_ADDITIONALVARS_CLASS_PREOVERRIDE(name,preoverride1,preoverride2,preoverride3,preoverride4,preoverride5) \
	IMPLEMENT_ADDITIONALVARS_CLASS_OVERRIDE(name,preoverride1,preoverride2,preoverride3,preoverride4,preoverride5,{},{},{},{},{})

#define IMPLEMENT_ADDITIONALVARS_CLASS_POSTOVERRIDE(name,postoverride1,postoverride2,postoverride3,postoverride4,postoverride5) \
	IMPLEMENT_ADDITIONALVARS_CLASS_OVERRIDE(name,{},{},{},{},{},postoverride1,postoverride2,postoverride3,postoverride4,postoverride5)

#if U2_RETAIL
#define IMPLEMENT_ADDITIONALVARS_CLASS_OVERRIDE(name,preoverride1,preoverride2,preoverride3,preoverride4,preoverride5,postoverride1,postoverride2,postoverride3,postoverride4,postoverride5) \
	void name::NotifyAttachedToSystem( AParticleGenerator* System ) \
	{ \
		guard(name::NotifyAttachedToSystem); \
		NOTE(debugf(TEXT("(%s)::NotifyAttachedToSystem( %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL") )); \
		preoverride1; \
		PARTICLE_ITERATOR_NO_STASIS_BEGIN \
			InitParticle( Particle ); \
		PARTICLE_ITERATOR_NO_STASIS_END \
		postoverride1; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyParticleCreated( AParticleGenerator* System, UParticle* &Particle ) \
	{ \
		guard(name::NotifyParticleCreated); \
		NOTE(debugf(TEXT("(%s)::NotifyParticleCreated( %s, %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL"), Particle ? Particle->GetClassName() : TEXT("NULL") )); \
		preoverride2; \
		InitParticle( Particle ); \
		postoverride2; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyDetachedFromSystem( AParticleGenerator* System ) \
	{ \
		guard(name::NotifyDetachedFromSystem); \
		NOTE(debugf(TEXT("(%s)::NotifyDetachedFromSystem( %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL") )); \
		preoverride3; \
		PARTICLE_ITERATOR_NO_STASIS_BEGIN \
			UnInitParticle( Particle ); \
		PARTICLE_ITERATOR_NO_STASIS_END \
		Super::NotifyDetachedFromSystem( System ); \
		postoverride3; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyParticleDestroyed( AParticleGenerator* System, UParticle* &Particle ) \
	{ \
		guard(name::NotifyParticleDestroyed); \
		NOTE(debugf(TEXT("(%s)::NotifyParticleDestroyed( %s, %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL"), Particle ? Particle->GetClassName() : TEXT("NULL") )); \
		preoverride4; \
		UnInitParticle( Particle ); \
		postoverride4; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::UnInitParticle( UParticle* Particle ) \
	{ \
		guard(name::UnInitParticle); \
		preoverride5; \
		DETACH_FORCEVARS(name##Vars,Particle); \
		postoverride5; \
		unguardf(( TEXT("(%s)"), Particle ? *Particle->GetClassName() : TEXT("None") )); \
	}
#else
#define IMPLEMENT_ADDITIONALVARS_CLASS_OVERRIDE(name,preoverride1,preoverride2,preoverride3,preoverride4,preoverride5,postoverride1,postoverride2,postoverride3,postoverride4,postoverride5) \
	void name::NotifyAttachedToSystem( AParticleGenerator* System ) \
	{ \
		guard(name::NotifyAttachedToSystem); \
		NOTE(debugf(TEXT("(%s)::NotifyAttachedToSystem( %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL") )); \
		preoverride1; \
		PARTICLE_ITERATOR_NO_STASIS_BEGIN \
			InitParticle( Particle ); \
		PARTICLE_ITERATOR_NO_STASIS_END \
		postoverride1; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyExternallyAttached( UParticleTemplate* Template ) \
	{ \
		guard(name::NotifyExternallyAttached); \
		NOTE(debugf(TEXT("(%s)::NotifyExternallyAttached( %s )"), GetFullName(), Template ? Template->GetFullName() : TEXT("NULL") )); \
		for( INT i=0; i<Template->ParticleList.Num(); i++ ) \
		{ \
			UParticle* Particle = Template->ParticleList(i); \
			InitParticle(Particle); \
		} \
		unguardf(( TEXT("(%s)"), Template ? Template->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyParticleCreated( AParticleGenerator* System, UParticle* &Particle ) \
	{ \
		guard(name::NotifyParticleCreated); \
		NOTE(debugf(TEXT("(%s)::NotifyParticleCreated( %s, %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL"), Particle ? Particle->GetClassName() : TEXT("NULL") )); \
		preoverride2; \
		InitParticle( Particle ); \
		postoverride2; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyDetachedFromSystem( AParticleGenerator* System ) \
	{ \
		guard(name::NotifyDetachedFromSystem); \
		NOTE(debugf(TEXT("(%s)::NotifyDetachedFromSystem( %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL") )); \
		preoverride3; \
		PARTICLE_ITERATOR_NO_STASIS_BEGIN \
			UnInitParticle( Particle ); \
		PARTICLE_ITERATOR_NO_STASIS_END \
		Super::NotifyDetachedFromSystem( System ); \
		postoverride3; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyExternallyDetached( UParticleTemplate* Template ) \
	{ \
		guard(name::NotifyExternallyDetached); \
		NOTE(debugf(TEXT("(%s)::NotifyExternallyDetached( %s )"), GetFullName(), Template ? Template->GetFullName() : TEXT("NULL") )); \
		for( INT i=0; i<Template->ParticleList.Num(); i++ ) \
		{ \
			UParticle* Particle = Template->ParticleList(i); \
			UnInitParticle(Particle); \
		} \
		unguardf(( TEXT("(%s)"), Template ? Template->GetFullName() : TEXT("None") )); \
	} \
	void name::NotifyParticleDestroyed( AParticleGenerator* System, UParticle* &Particle ) \
	{ \
		guard(name::NotifyParticleDestroyed); \
		NOTE(debugf(TEXT("(%s)::NotifyParticleDestroyed( %s, %s )"), GetFullName(), System ? System->GetFullName() : TEXT("NULL"), Particle ? Particle->GetClassName() : TEXT("NULL") )); \
		preoverride4; \
		UnInitParticle( Particle ); \
		postoverride4; \
		unguardf(( TEXT("(%s)"), System ? System->GetFullName() : TEXT("None") )); \
	} \
	void name::UnInitParticle( UParticle* Particle ) \
	{ \
		guard(name::UnInitParticle); \
		preoverride5; \
		DETACH_FORCEVARS(name##Vars,Particle); \
		postoverride5; \
		unguardf(( TEXT("(%s)"), Particle ? *Particle->GetClassName() : TEXT("None") )); \
	}
#endif


/*-----------------------------------------------------------------------------
	Includes.
-----------------------------------------------------------------------------*/

//contains basic particlesystem stream types for rendering
#include "UnParticleRenderTypes.h"

#if U2_RETAIL
#include "Retail/ParticleSystemsClasses.h"
#else
// The package's exported script structs, which the class header's exporter does not write (the DLL exports their
// members), laid out as the generated headers lay out theirs.
#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,4)
#endif
struct PARTICLESYSTEMS_API FTConnectionInfo
{
    FVector Start;
    FVector End;
    FLOAT Length;
    class AActor* StartActor;
    class AActor* EndActor;
};
struct PARTICLESYSTEMS_API FProjSettings
{
    BYTE MaterialBlendingOp;
    BYTE FrameBufferBlendingOp;
    class UMaterial* ProjTexture GCC_PACK(4);
    INT FOV;
    INT MaxTraceDistance;
    BITFIELD bProjectBSP:1 GCC_PACK(4);
    BITFIELD bProjectTerrain:1;
    BITFIELD bProjectStaticMesh:1;
    BITFIELD bProjectParticles:1;
    BITFIELD bProjectActor:1;
    BITFIELD bClipBSP:1;
    BITFIELD bClipStaticMesh:1;
    BITFIELD bProjectOnUnlit:1;
    BITFIELD bGradient:1;
    BITFIELD bProjectOnBackfaces:1;
    BITFIELD bProjectOnAlpha:1;
    BITFIELD bProjectOnParallelBSP:1;
    FName ProjectTag GCC_PACK(4);
    FName ExcludedActorsTag;
    FRange Size;
    FRange Alpha;
};
#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif
#include "ParticleSystemsClasses.h"
#endif

#if U2_RETAIL
#include "UParticleSprayerRI.h"		// (retail only: a class its script does not export)
#endif

#include "SerializeParticles.h"

#include "UnParticles.h"
#include "UnForceVars.h"

#endif //_INC_ParticleSystems

//-----------------------------------------------------------------------------
//	end of ParticleSystems.h
//-----------------------------------------------------------------------------
