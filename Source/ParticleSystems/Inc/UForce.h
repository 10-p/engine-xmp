
void Destroy();

virtual void AddTemplate( UParticleTemplate* T );
virtual void RemoveTemplate( UParticleTemplate* T, UBOOL bNoRemove=false );
#if !U2_RETAIL
virtual void AddExternalTemplate( UParticleTemplate* T );
virtual void RemoveExternalTemplate( UParticleTemplate* T, UBOOL bNoRemove=false );
#endif

virtual void Apply( AParticleGenerator* System, FLOAT DeltaTime ) {}
#if U2_RETAIL
virtual FPlane Light( AParticleGenerator* System, FSceneNode* SceneNode, FTransSample& Sample, DWORD Flags ) { return FPlane(0,0,0,0); }
#endif

virtual void NotifyAttachedToSystem( AParticleGenerator* System ) {}
#if !U2_RETAIL
virtual void NotifyExternallyAttached( UParticleTemplate* Template ) {}
#endif
virtual void NotifyParticleCreated( AParticleGenerator* System, UParticle* &P ) {}

virtual void NotifyDetachedFromSystem( AParticleGenerator* System );
#if !U2_RETAIL
virtual void NotifyExternallyDetached( UParticleTemplate* Template ) {}
#endif
virtual void NotifyParticleDestroyed( AParticleGenerator* System, UParticle* &P ) {}

virtual UForce* Duplicate( UObject* NewOuter );

virtual FLOAT GetMaxLifeSpan( AParticleGenerator* System ){ return 0.0f; }	// override if you affect how long a particle system should be displayed (after it's turned off).

UBOOL IsLessThan( const UObject* A ) const { return Priority < CastChecked<UForce>(A)->Priority; }

