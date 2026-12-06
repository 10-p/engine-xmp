#include "ParticleSystems.h"
#if U2_RETAIL
#include "ParticleLegendMesh.h"
#endif

// Fix ARL: Most of this really needs to be factored out to a separate class with ParticleSalamander.

// Fix ARL: Interpolate vertex normals to generate smother direction vectors for particle velocities.

#define RADIATOR_ERROR(err) return;
//#define RADIATOR_ERROR(err) { debugf(TEXT("(%s) %s: %s"), GetFullName(), Mesh ? Mesh->GetFullName() : TEXT("NULL"), TEXT(err)); return; }

// The retail game's radiator: particles from the triangles of a Golem mesh (XMP's reads a skeletal mesh). Written
// from the stock ParticleSystems.dll (AParticleRadiator::ParticleTick), in the manner of the retail code XMP's
// source keeps in comments for AElectricGenerator.
void AParticleRadiator::ParticleTick( FLOAT DeltaSeconds, FVector& Location, FRotator& Rotation, FLOAT AdditionalStasisTime )
{
	guard(AParticleRadiator::ParticleTick);
	NOTE(debugf(TEXT("(%s)AParticleRadiator::ParticleTick"), GetFullName() ));

	//
	// Get the appropriate actor to use the mesh from.
	//

#if U2_RETAIL
	AActor* Owner = MeshOwner ? MeshOwner : this;

	//
	// Get mesh data.
	//

	ULegendMesh* Mesh = Cast<ULegendMesh>(Owner->Mesh);
	if(!Mesh) RADIATOR_ERROR("Mesh not set");

	ULegendMeshInstance* MeshInstance = CastChecked<ULegendMeshInstance>(Mesh->MeshGetInstance(Owner));
	if(!MeshInstance) RADIATOR_ERROR("MeshInstance not set");

	GLM::REntEntity* Entity = MeshInstance->GetEntity();
	if(!Entity) RADIATOR_ERROR("Entity not set");

	GLM::VCoords3 OriginCoords = Entity->EntityGetOriginCoords();

	//
	// With AttachName, radiate from what is attached to the mesh under that name (a weapon in a hand): that
	// entity is put where it is on the mesh while its vertices are worked out, and put back at the end.
	//

	if( AttachName.Len() )
	{
		GLM::REntAttachment* Attachment = Entity->EntityGetAttachment( appToAnsi(*AttachName) );
		if(!Attachment) RADIATOR_ERROR("Attachment not found");

		GLM::REntEntity* AttachedEntity = Attachment->AttachmentGetEntity();
		if(!AttachedEntity) RADIATOR_ERROR("Nothing attached");

		GLM::VCoords3 AttachedCoords = AttachedEntity->EntityGetOriginCoords();

		GLM::REntNode* Node = Attachment->AttachmentGetNode();
		GLM::VCoords3 Coords = Attachment->AttachmentGetCoords(false);
		if( Node )
		{
			Coords = Coords << Node->NodeGetCoords(true);
			Coords = Coords << Entity->EntityGetOriginCoords();
		}
		else
		{
			// Not at a node: the mesh's scale alone.
			GLM::VCoords3 Scale;
			Scale.s = Entity->EntityGetOriginCoords().s;
			Coords = Coords << Scale;
		}

		Coords = AttachedCoords << Attachment->AttachmentModifiersUpdateCoords( Coords );
		AttachedEntity->EntitySetOriginCoords( Coords );

		OriginCoords = AttachedCoords;
		Entity = AttachedEntity;
	}

	FLOAT MeshVertLOD = 0.f;	// use the full version.
	GLM::IEntModelLevel* ModelLevel = Entity->EntityGetModel()->ModelGetLevelForDetail(MeshVertLOD);
	if(!ModelLevel) RADIATOR_ERROR("ModelLevel not present");

	GLM::IEntModelTris* ModelTris = ModelLevel->LevelGetTris();
	if(!ModelTris) RADIATOR_ERROR("ModelTris don't exist");

	FCoords MeshCoords = GMath.UnitCoords * (Owner->Location + Owner->PrePivot) * Owner->Rotation * FScale(Owner->DrawScale3D * Owner->DrawScale, 0.f, SHEER_None);
#else
	AActor* SklOwner = MeshOwner ? MeshOwner : this;
	if(bStopIfHidden && SklOwner->bHidden)
		return;

	//
	// Get mesh data.
	//

	USkeletalMesh* SklMesh = Cast<USkeletalMesh>(SklOwner->Mesh);
	if(!SklMesh) RADIATOR_ERROR("Mesh not set");

	USkeletalMeshInstance* SklMeshInstance = CastChecked<USkeletalMeshInstance>(SklMesh->MeshGetInstance(SklOwner));
	if(!SklMeshInstance) RADIATOR_ERROR("MeshInstance not set");
	FMatrix MeshToWorld = SklMeshInstance->MeshToWorld();

	if(!SklMesh->LODModels.Num()) RADIATOR_ERROR("No LOD levels");
	FStaticLODModel* Model = &SklMesh->LODModels( Min( LODLevel, SklMesh->LODModels.Num()-1 ) );
	INT NumWedges = Model->SmoothStreamWedges;

	// The radiator's stat is never registered (CE's neither: its index stays INDEX_NONE), so its time is not taken.
	if( GEngineStats.STATS_Particle_RadiatorTick != INDEX_NONE )
		clock(GStats.DWORDStats(GEngineStats.STATS_Particle_RadiatorTick));
#endif

	FMemMark Mark(GMem);
#if U2_RETAIL
	FVector* Points = New<FVector>(GMem,Entity->EntityGetPointCount());

	GLM::SEntModelVertex* ModelVerts = Entity->EntityGetModel()->ModelGetVertices();

	GLM::CEntVertexEval Eval;
	Eval.mPoints.Init( GLM::ENTVEBF_Evaluate, (GLM::VVec3*)Points, NULL, 0, Entity->EntityGetPointCount() );
	Entity->EntityVertexEval(Eval);
#else
	FVector* Verts=NULL;
	INT NumFaces=0;

	UBOOL bMeshInitialized=false;
#endif

	//
	// Scale the volume based on the global ParticleDensity value from MinVolume to Volume.
	//

	FLOAT ScaledVolume = GetVolume();

	//
	// Create new particles as needed.
	//

	if
	(	bOn
	&&	ScaledVolume > 0.f
	&&	ParticleTemplates.Num() > 0
	)
	{
#if U2_RETAIL
		// (Stock 0x1000df00: the volume, its reciprocal and the timer are stored as floats and read back.)
		FLOAT SecondsPerParticle = PSRound( 1.f / PSRound( ScaledVolume ) );
#else
		FLOAT SecondsPerParticle = 1.f / ScaledVolume;
#endif

		ParticleTimer += DeltaSeconds;
#if U2_RETAIL
		while( PSRound( ParticleTimer ) >= SecondsPerParticle )
#else
		while( ParticleTimer >= SecondsPerParticle )
#endif
		{
			// Update the timer according to the set Volume.
#if U2_RETAIL
			ParticleTimer = PSRound( ParticleTimer ) - SecondsPerParticle;
#else
			ParticleTimer -= SecondsPerParticle;
#endif

			// Get the next ParticleTemplate.
			UParticleTemplate* Template = GetNextTemplate();
			if(!Template) break;	// fail silently (if there are no valid templates defined).

			// Get a new (initialized) Particle from the ParticleManager.
			UParticle* Particle = Template->GetParticle();
#if !U2_RETAIL
			if( !bMeshInitialized )
			{
				bMeshInitialized=true;

				// GetMeshVerts for skeletal meshes returns vertices in order of vertex buffer (i.e wedges; textured vertices.)
				Verts = New<FVector>(GMem,NumWedges);
				SklMeshInstance->GetMeshVerts( SklOwner, Verts, sizeof(FVector), NumWedges );

				// Ensure lazy arrays are loaded.
				Model->Wedges.Load();
				Model->Faces.Load();

				NumFaces = Model->Faces.Num();
			}
#endif

			// Select triangle.
			switch( TriSelectMethod )
			{
			case TS_Random:		iTri = appRand();									break;
			case TS_Linear:		iTri++;												break;
			case TS_Indexed:	iTri = TriIndices(iIndex++ % TriIndices.Num());		break;
			case TS_RandIndex:	iTri = TriIndices(appRand() % TriIndices.Num());	break;
			}
#if U2_RETAIL
			iTri = (DWORD)iTri % ModelTris->TrisGetTriangleCount();
			GLM::SEntModelTrisTri* Tri = &ModelTris->TrisGetTriangles()[iTri];

			// Get current tri vert locations.
			FVector A = Points[ ModelVerts[ Tri->mVerts[0] ].mPointIndex ];
			FVector B = Points[ ModelVerts[ Tri->mVerts[1] ].mPointIndex ];
			FVector C = Points[ ModelVerts[ Tri->mVerts[2] ].mPointIndex ];

			A = GolemToUnreal(A).TransformPointBy(MeshCoords);
			B = GolemToUnreal(B).TransformPointBy(MeshCoords);
			C = GolemToUnreal(C).TransformPointBy(MeshCoords);
#else
			iTri = iTri % NumFaces;
			FMeshFace& Face = Model->Faces(iTri);

			// Get current tri vert locations.
			FVector A = MeshToWorld.TransformFVector( Verts[ Face.iWedge[0] ] );
			FVector B = MeshToWorld.TransformFVector( Verts[ Face.iWedge[1] ] );
			FVector C = MeshToWorld.TransformFVector( Verts[ Face.iWedge[2] ] );
#endif

			// Calculate the spawn location.
			FVector P;
			if( bOrgiSpawn )	// Use triangle's midpoint.
			{
				P = (A + B + C) / 3.f;
			}
			else				// Randomly distribute across the surface of the triangle.
			{
				// Generate three randomly distributed numbers such that a+b+c=1.
				FLOAT a = appFrand();
				FLOAT b = appFrand();
				if( a+b > 1.f )
				{
					a = 1.f - a;
					b = 1.f - b;
				}
				FLOAT c = 1.f - a - b;

				P = A*a + B*b + C*c;
			}

			// Calculate the tri's normal vector.
#if U2_RETAIL
			FVector Normal = ((B - A) ^ (C - B)).SafeNormal();
#else
			FVector Normal = ((A - B) ^ (C - A)) * 1000.f;
			Normal = Normal / appSqrt( Normal.SizeSquared() + 0.0001f );
#endif

			// Set initial position and direction.
			Template->SetParticleDirection( Particle, Normal );
			Template->SetParticleLocation( Particle, P );

			// Hack to limit particle's from going past a specified object (should be moved elsewhere).
			if( Template->LifeSpanLimitor )
				Particle->LifeSpan = (Template->LifeSpanLimitor->Location - Particle->Location).Size() / Particle->Velocity.Size();

			// Randomly distribute new particles.
#if U2_RETAIL
			// (Stock: (DeltaSeconds - ParticleTimer) + StasisTimer, in this order.)
			Particle->StasisTimer = (DeltaSeconds - PSRound( ParticleTimer )) + Particle->StasisTimer;
#else
			Particle->StasisTimer += (DeltaSeconds - ParticleTimer);
#endif
		}
	}

#if U2_RETAIL
	Entity->EntitySetOriginCoords( OriginCoords );
#endif

	Mark.Pop();
#if !U2_RETAIL
	if( GEngineStats.STATS_Particle_RadiatorTick != INDEX_NONE )
		unclock(GStats.DWORDStats(GEngineStats.STATS_Particle_RadiatorTick));
#endif

	unguardf(( TEXT("(%s)"), GetFullName() ));
}


IMPLEMENT_CLASS(AParticleRadiator);

