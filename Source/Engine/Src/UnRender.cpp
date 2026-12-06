/*=============================================================================
	UnRender.cpp: High-level rendering code.
	Copyright 2001-2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Andrew Scheidecker
=============================================================================*/

#include "EnginePrivate.h"
#include "UnRenderPrivate.h"

//
//	FSceneNode::FSceneNode
//
#if U2_RETAIL
FSceneNode::FSceneNode(UViewport* InViewport)
#else
FSceneNode::FSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget)
#endif
{
	Parent = NULL;
	Viewport = InViewport;
#if !U2_RETAIL
	RenderTarget = InRenderTarget;
#endif
	Recursion = 0;
}

//
//	FSceneNode::FSceneNode
//
FSceneNode::FSceneNode(FSceneNode* InParent)
{
	Parent = InParent;
	Viewport = Parent->Viewport;
#if !U2_RETAIL
	RenderTarget = Parent->RenderTarget;
#endif
	Recursion = Parent->Recursion + 1;

	WorldToCamera = InParent->WorldToCamera;
	CameraToScreen = InParent->CameraToScreen;
	ScreenToCamera = InParent->ScreenToCamera;
	CameraToWorld = InParent->CameraToWorld;

	WorldToScreen = InParent->WorldToScreen;
	ScreenToWorld = InParent->ScreenToWorld;

	ViewOrigin = Parent->ViewOrigin;
	CameraX = InParent->CameraX;
	CameraY = InParent->CameraY;

	Determinant = WorldToScreen.Determinant();
}

//
//	FSceneNode::~FSceneNode
//
FSceneNode::~FSceneNode()
{
}

//
//	FSceneNode::Project
//
FPlane FSceneNode::Project(FVector V)
{
	FPlane	Result = WorldToScreen.TransformFPlane(FPlane(V,1));
	FLOAT	RHW = 1.0f / Result.W;

	return FPlane(Result.X * RHW,Result.Y * RHW,Result.Z * RHW,Result.W);
}

//
//	FSceneNode::Deproject
//
FVector FSceneNode::Deproject(FPlane P)
{
	return ScreenToWorld.TransformFPlane(FPlane(P.X * P.W,P.Y * P.W,P.Z * P.W,P.W));
}


//
//	FCoronaRender
//
FCoronaRender::FCoronaRender()
{
	// (Stock 0x103f86d0.)
#if U2_RETAIL
	for( INT i=0; i<MAX_CORONA_LIGHTS; i++ )
	{
		CoronaLights[i].Actor	= NULL;
		CoronaLights[i].iActor	= 0;
		CoronaLights[i].Bright	= 0.f;
	}
	Delta		= 0.f;
	LastTime	= appSeconds();
	iFree		= 0;
	iVisible	= 0;
	appMemzero(CoronaLights, sizeof(CoronaLights));
	appMemzero(VisibleLights, sizeof(VisibleLights));
#else
    Reset();
#endif
}

void FCoronaRender::Reset()
{
	Delta		= 0.f;
#if U2_RETAIL
	LastTime	= appSeconds();
#else
	LastTime	= 0;
#endif
	iFree		= 0;
	iVisible	= 0;
	appMemzero(CoronaLights, sizeof(CoronaLights));
	appMemzero(VisibleLights, sizeof(VisibleLights));
}

void FCoronaRender::AddVisibleLight( AActor* Light )
{
	// (Stock 0x103f7a30.)
	INT i;
	for( i=0; i<iVisible; i++ )
		if( VisibleLights[i] == Light )
			break;
	if( i == iVisible )
		VisibleLights[iVisible++] = Light;

	iVisible %= MAX_CORONA_LIGHTS;
}
#if !U2_RETAIL
UBOOL FCoronaRender::IsOccluded( FLevelSceneNode* SceneNode, AActor* Actor )
{
	guard(FCoronaRender::IsOccluded);

	UBOOL	Occluded,
			Traced = false;

	INT i;
	for( i=0; i<MAX_CORONA_LIGHTS; i++ )
		if( CoronaLights[i].Actor == Actor )
			break;

	if( i<MAX_CORONA_LIGHTS && ((LastTime - CoronaLights[i].LastTrace) < (appFrand()*0.33f + 0.33f)) )
	{
		Occluded	= CoronaLights[i].LastOccluded;
	}
	else
	{
		FCheckResult Hit;
		Occluded = !Actor->GetLevel()->SingleLineCheck( 
						Hit, 
						SceneNode->Viewport->Actor->bBehindView ? NULL : SceneNode->ViewActor, 
						Actor->Location, 
						SceneNode->ViewOrigin, 
						TRACE_Corona | TRACE_World | TRACE_StopAtFirstHit | TRACE_Pawns, 
						FVector(0,0,0)
		);
		Traced = true;
	}
	
	if( i<MAX_CORONA_LIGHTS )
	{
		CoronaLights[i].LastOccluded = Occluded;
		if( Traced )
			CoronaLights[i].LastTrace = LastTime;
	}

	return Occluded;
	unguard;
}
#endif

void FCoronaRender::AddCoronaLight( FLevelSceneNode* SceneNode, AActor* Actor, FLOAT Delta )
{
#if !U2_RETAIL
	guard(FCoronaRender::AddCoronaLight);
	clock(GStats.DWORDStats(GEngineStats.STATS_Corona_CollisionCycles));
#endif
	// (Stock 0x103f9380. A corona brightens while the line from it to the viewer is free; the level decides
	// whether pawns block it.)
	if
	(	Actor
	&&	Actor->bCorona
	&&	Actor->Skins.Num()
	&&	Cast<UTexture>(Actor->Skins(0))
	&& !Actor->bDeleteMe
#if !U2_RETAIL
	&& !IsOccluded( SceneNode, Actor )
#endif
	)
#if U2_RETAIL
	{
		AActor*			SourceActor = (SceneNode->Viewport && SceneNode->Viewport->Actor) ? SceneNode->Viewport->Actor->Pawn : NULL;
		FCheckResult	Hit;

		if( Actor->XLevel->SingleLineCheck(
				Hit,
				SourceActor,
				Actor->Location,
				SceneNode->ViewOrigin,
				TRACE_World | TRACE_StopAtFirstHit | (Actor->XLevel->GetLevelInfo()->bCoronaPawnTrace ? TRACE_Pawns : 0),
				FVector(0,0,0)
				) )
#endif
		{
			INT i;
			for( i=0; i<MAX_CORONA_LIGHTS; i++ )
				if( CoronaLights[i].Actor == Actor )
					break;
			if( i<MAX_CORONA_LIGHTS )
			{
#if U2_RETAIL
				CoronaLights[i].Bright = Min(1.f,CoronaLights[i].Bright+2.f*Delta);
#else
			CoronaLights[i].Bright = Min(1.f,CoronaLights[i].Bright+2.f*Delta*CoronaLights[i].Actor->ScaleGlow ); 
#endif
			}
			else
			{
				while( iFree<MAX_CORONA_LIGHTS && CoronaLights[iFree].Actor )
					iFree++;
				if( iFree<MAX_CORONA_LIGHTS )
				{
					CoronaLights[iFree].Actor	= Actor;
#if U2_RETAIL
					CoronaLights[iFree].iActor	= Actor->XLevel->GetActorIndex(Actor);
					CoronaLights[iFree].Bright	= Min(1.f,2.f*Delta);
#else
				CoronaLights[iFree].iActor	= Actor->GetLevel()->GetActorIndex(Actor);
				CoronaLights[iFree].Bright			= Min(1.f,2.f*Delta*CoronaLights[iFree].Actor->ScaleGlow); 
				CoronaLights[iFree].LastOccluded	= 0;
				CoronaLights[iFree].LastTrace		= LastTime;
#endif
				}
			}
		}
#if U2_RETAIL
	}
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Corona_CollisionCycles));
	unguard;
#endif
}

void FCoronaRender::RenderCoronas( FLevelSceneNode* SceneNode, FRenderInterface* RI )
{
	guard(FCoronaRender::RenderCoronas);

	// (Stock 0x103fa910.)
	FSpriteVertexStream CoronaVertices;

#if U2_RETAIL
	Delta	 = (appSeconds() - LastTime) * 3.0;
	LastTime = appSeconds();
#else
	Delta	 = Min<FLOAT>( 1.0f, 3.0f * (SceneNode->Viewport->CurrentTime - LastTime) );
	LastTime = SceneNode->Viewport->CurrentTime;
#endif

	// Fade out existing coronas, and remove if they've faded out completely.
	for( INT i=0; i<MAX_CORONA_LIGHTS; i++ )
#if U2_RETAIL
		if( CoronaLights[i].Actor && (CoronaLights[i].Bright -= Delta) < 0.f )
#else
		if( CoronaLights[i].Actor && (CoronaLights[i].Bright -= Delta * CoronaLights[i].Actor->ScaleGlow ) < 0.f ) 
#endif
			CoronaLights[i].Actor = NULL;

	// Update coronas.
	for( INT i=0; i<MAX_CORONA_LIGHTS; i++ )
		AddCoronaLight( SceneNode, VisibleLights[i], Delta );

	// Reset arrays & indices.
	iFree = 0;

	// Coronas shouldn't be fogged.
	RI->SetDistanceFog( 0, 0, 0, 0 );
#if !U2_RETAIL
	RI->SetTransform(TT_LocalToWorld,FMatrix::Identity);
#endif

	// Render the coronas.
	INT Count = 0;
	for( INT i=0; i<MAX_CORONA_LIGHTS; i++ )
	{
		AActor* Actor = CoronaLights[i].Actor;
#if !U2_RETAIL
		ALight* Light = Cast<ALight>(Actor);
#endif

		if(		!Actor
#if U2_RETAIL
			||	!((CoronaLights[i].iActor <= SceneNode->Viewport->Actor->XLevel->Actors.Num()) && 
				(SceneNode->Viewport->Actor->XLevel->Actors(CoronaLights[i].iActor)==Actor))
#else
			||	!((CoronaLights[i].iActor <= SceneNode->Viewport->Actor->GetLevel()->Actors.Num()) && 
				(SceneNode->Viewport->Actor->GetLevel()->Actors(CoronaLights[i].iActor)==Actor))
#endif
			||	Actor->bDeleteMe
			||	!Actor->Skins.Num()
		)
		{
			CoronaLights[i].Actor = NULL;
			continue;
		}
		
		PUSH_HIT(SceneNode->Viewport,HActor(Actor));

		FVector ProjBase     = SceneNode->Deproject(FPlane(0,0,0,1));	
		FVector ProjUp		 = SceneNode->Deproject(FPlane(0,-1,0,1)) - ProjBase;
		FVector ProjRight	 = SceneNode->Deproject(FPlane(1,0,0,1)) - ProjBase;
		FVector ProjFront	 = ProjRight ^ ProjUp;

		ProjUp.Normalize();
		ProjRight.Normalize();
		ProjFront.Normalize();

		BYTE    H		= Actor->LightHue;
		FVector Hue		= (H<86) ? FVector((85-H)/85.f,(H-0)/85.f,0) : (H<171) ? FVector(0,(170-H)/85.f,(H-85)/85.f) : FVector((H-170)/85.f,0,(255-H)/84.f);
		FLOAT	Alpha	= Actor->LightSaturation / 255.0f;
		FPlane  Color	= (Hue + Alpha * (FVector(1,1,1) - Hue)) * CoronaLights[i].Bright;
#if U2_RETAIL
		Color.W			= 0.f;
#endif
		FLOAT Distance	= FDist(SceneNode->ViewOrigin,Actor->Location);

		// Legend: coronas fade out towards their visibility radius (32 units for each unit of the light's radius
		// if the actor has none); they are at full brightness up to half of it.
#if U2_RETAIL
		FLOAT	FadeRadius	= Actor->VisibilityRadius == 0.f ? Actor->LightRadius * 32.f : Actor->VisibilityRadius;
		FLOAT	Fade		= (FadeRadius - Distance) / FadeRadius;
		Fade += Fade;
		if( Fade >= 1.f )
			Fade = 1.f;
		Color *= Fade;
		Color.X = Clamp( Color.X, 0.f, 1.f );
		Color.Y = Clamp( Color.Y, 0.f, 1.f );
		Color.Z = Clamp( Color.Z, 0.f, 1.f );
		Color.W = 1.f;

		// Legend: a corona with a volume radius keeps its size in the world (it shrinks on the screen with the
		// distance) in place of growing with the distance.
		FLOAT	Scale = Distance / 1000.f;
		if( Actor->VolumeRadius == 0 )
			Scale = Clamp<FLOAT>( Scale, 0.01f, 10.f );
		else
			Scale = (Actor->VolumeRadius * 0.01f) / Clamp<FLOAT>( Scale, 0.1f, 10.f );
#else
		Distance		= Clamp<FLOAT>( Distance / 1000.f, 0.01f, 10.f );
#endif

		FVector Right, Up;

		if ( (Actor->DrawScale3D.X != Actor->DrawScale3D.Y) && (Actor->DrawScale3D.Z > 0) )
		{
			// Non square coronas.
			FVector X		= FVector(1,0,0).TransformVectorBy( GMath.UnitCoords * Actor->Rotation );
			FVector Y		= FVector(0,1,0).TransformVectorBy( GMath.UnitCoords * Actor->Rotation );
			FVector Z		= FVector(0,0,1).TransformVectorBy( GMath.UnitCoords * Actor->Rotation );
			FLOAT   Angle	= appSqrt((1 - Abs(ProjFront | X)) * (1 - Abs(ProjFront | Y)));
			Color			= FColor(Color * Angle);
			Right			= X;
			Up				= Y;
		}
		else
		{
			// Square Coronas.
			Right			= ProjRight;
			Up				= ProjUp;
#if !U2_RETAIL
			if( Light && (Light->CoronaRotation || Light->CoronaRotationOffset) )
			{
				FLOAT Angle;
				Angle	= Light->CoronaRotation * 16384.f * Distance + Light->CoronaRotationOffset;
				Right	= Right.RotateAngleAxis( Angle, ProjFront );
				Up		= Up.RotateAngleAxis( Angle, ProjFront );
#endif
		}

#if U2_RETAIL
		FLOAT	CoronaFudgeFactor	= 512.f;

		Right	*= Actor->DrawScale3D.X * Actor->DrawScale * Scale * CoronaFudgeFactor;
		Up		*= Scale * Actor->DrawScale * Actor->DrawScale3D.Y * CoronaFudgeFactor;

		FColor RenderColor	= FColor(Color);
#else
		}

		FLOAT	CoronaFudgeFactor	= 512.f,
				ScaleX				= Actor->DrawScale * Actor->DrawScale3D.X * Distance * CoronaFudgeFactor,
				ScaleY				= Actor->DrawScale * Actor->DrawScale3D.Y * Distance * CoronaFudgeFactor;

		// Clamp size.
		if( Light )
		{
			ScaleX = Clamp( ScaleX, Light->MinCoronaSize, Light->MaxCoronaSize );
			ScaleY = Clamp( ScaleY, Light->MinCoronaSize, Light->MaxCoronaSize );
		}

		Right	*= ScaleX;
		Up		*= ScaleY;

		FColor RenderColor	= Color;
		RenderColor			= RenderColor.RenderColor();
		RenderColor.A		= 255;
#endif

		CoronaVertices.Vertices[0].Position	= Actor->Location - Right - Up;
		CoronaVertices.Vertices[0].U		= 0.f;
		CoronaVertices.Vertices[0].V		= 0.f;
		CoronaVertices.Vertices[0].Diffuse	= RenderColor;
			
		CoronaVertices.Vertices[1].Position	= Actor->Location + Right - Up;
		CoronaVertices.Vertices[1].U		= 1.f;
		CoronaVertices.Vertices[1].V		= 0.f;
		CoronaVertices.Vertices[1].Diffuse	= RenderColor;
			
		CoronaVertices.Vertices[2].Position	= Actor->Location + Right + Up;
		CoronaVertices.Vertices[2].U		= 1.f;
		CoronaVertices.Vertices[2].V		= 1.f;
		CoronaVertices.Vertices[2].Diffuse	= RenderColor;
			
		CoronaVertices.Vertices[3].Position	= Actor->Location - Right + Up;
		CoronaVertices.Vertices[3].U		= 0.f;
		CoronaVertices.Vertices[3].V		= 1.f;
		CoronaVertices.Vertices[3].Diffuse	= RenderColor;

#if U2_RETAIL
		INT BaseVertexIndex = RI->SetDynamicStream(VS_FixedFunction,&CoronaVertices);

		// Set identity matrix.
		RI->SetTransform(TT_LocalToWorld,FMatrix::Identity);

		RI->EnableLighting(0,1);
#else
		UBOOL AlphaTest = 0;
		UTexture* Texture = Cast<UTexture>(Actor->Skins(0));
		if( Texture && Texture->bAlphaTexture )
			AlphaTest = 1;
#endif

		DECLARE_STATIC_UOBJECT( UFinalBlend, FinalBlend, {} );
		FinalBlend->Material			= Actor->Skins(0);
		FinalBlend->TwoSided			= 1;
#if U2_RETAIL
		FinalBlend->FrameBufferBlending = FB_Translucent;	// (4: the retail enum's name for the additive blend)
#else
		FinalBlend->FrameBufferBlending = FB_Brighten;
#endif
		FinalBlend->ZWrite				= 0;
		FinalBlend->ZTest				= 0;
#if U2_RETAIL
		FinalBlend->AlphaTest			= 0;

		RI->SetMaterial( FinalBlend );
#else
		FinalBlend->AlphaTest			= AlphaTest;
		FinalBlend->AlphaRef			= 0;

		RI->EnableLighting(0,1);
		RI->SetMaterial( Light && Light->UseOwnFinalBlend ? Actor->Skins(0) : FinalBlend );

		// Had to move this because SetMaterial now sets up the vertex shader, which SetDynamicStreams tries to do
		INT BaseVertexIndex = RI->SetDynamicStream(VS_FixedFunction,&CoronaVertices);
#endif

		RI->SetIndexBuffer(NULL,0);
		RI->DrawPrimitive(PT_TriangleFan,BaseVertexIndex,2);

		POP_HIT( SceneNode->Viewport );

		Count++;
	}

	unguard;
}


//
//	DrawSprite
//
static void DrawSprite(AActor* Actor,FLevelSceneNode* SceneNode,FRenderInterface* RI)
{
	guard(DrawSprite);

	// Calculate the sprite right and down vectors.

	FVector	SpriteX = SceneNode->CameraX.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.X * Actor->Texture->MaterialUSize() / 2.0f,
			SpriteY = -SceneNode->CameraY.SafeNormal() * Actor->DrawScale * Actor->DrawScale3D.Y * Actor->Texture->MaterialUSize() / 2.0f;

	// Calculate the display color.

	FPlane	ColorPlane = FPlane(1.0f,1.0f,1.0f,1.0f);

	if(GIsEditor)
	{
		if(SceneNode->Viewport->Actor->ShowFlags & SHOW_SelectionHighlight && Actor->bSelected)
			ColorPlane = FPlane(0.5f,0.9f,0.5f,1.0f);
		else if(Actor->LightType != LT_None)
			ColorPlane = FGetHSV(Actor->LightHue,Actor->LightSaturation,255);
	}

	// Setup the sprite vertices.
	FSpriteVertexStream	SpriteVertices;
	FColor	Color = FColor(ColorPlane);
	FVector	SpriteBase = Actor->Location;

	UMaterial* Material = Actor->Texture;
	UTexture* Texture = Cast<UTexture>(Material);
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
#if !U2_RETAIL
		else
		if( Actor->Style==STY_Additive )
		{
			FinalBlend->FrameBufferBlending = FB_Brighten;
			FinalBlend->ZWrite				= 0;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 0;
		}
		else
		if( Actor->Style==STY_Subtractive )
		{
			FinalBlend->FrameBufferBlending = FB_Darken;
			FinalBlend->ZWrite				= 0;
			FinalBlend->ZTest				= 1;
			FinalBlend->AlphaTest			= 0;
		}
#endif

		Material = FinalBlend;
	}

	SpriteVertices.Vertices[0].Position = SpriteBase - SpriteX - SpriteY;
	SpriteVertices.Vertices[0].Diffuse = Color;
	SpriteVertices.Vertices[0].U = 0.0f;
	SpriteVertices.Vertices[0].V = 0.0f;

	SpriteVertices.Vertices[1].Position = SpriteBase + SpriteX - SpriteY;
	SpriteVertices.Vertices[1].Diffuse = Color;
	SpriteVertices.Vertices[1].U = 1.0f;
	SpriteVertices.Vertices[1].V = 0.0f;

	SpriteVertices.Vertices[2].Position = SpriteBase + SpriteX + SpriteY;
	SpriteVertices.Vertices[2].Diffuse = Color;
	SpriteVertices.Vertices[2].U = 1.0f;
	SpriteVertices.Vertices[2].V = 1.0f;

	SpriteVertices.Vertices[3].Position = SpriteBase - SpriteX + SpriteY;
	SpriteVertices.Vertices[3].Diffuse = Color;
	SpriteVertices.Vertices[3].U = 0.0f;
	SpriteVertices.Vertices[3].V = 1.0f;

	// Draw the sprite.

	INT BaseVertexIndex = RI->SetDynamicStream(VS_FixedFunction,&SpriteVertices);

	RI->SetTransform(TT_LocalToWorld,FMatrix::Identity);
	//!!MAT
	//RI->SetBlending(PolyFlags | PF_TwoSided | Texture->PolyFlags);
	//RI->SetTexture(0,Texture->GetRenderInterface());
	RI->EnableLighting(0,1);
	RI->SetMaterial(Material);
	RI->SetIndexBuffer(NULL,0);

	RI->DrawPrimitive(PT_TriangleFan,BaseVertexIndex,2);

	unguard;
}
#if !U2_RETAIL
UBOOL RequiresSorting(AActor* Actor)
{
	guard(RequiresSorting);

	if(Actor->bDisableSorting)
		return 0;

	if(Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
	{
		for(INT MaterialIndex = 0;MaterialIndex < Actor->StaticMesh->Materials.Num();MaterialIndex++)
		{
			UMaterial*	Material = Actor->StaticMesh->GetSkin(Actor,MaterialIndex);

			if(Material && Material->RequiresSorting())
				return 1;
		}
	}
	else if(Actor->DrawType == DT_Mesh && Cast<ULodMesh>(Actor->Mesh))
	{
		ULodMesh*	LodMesh = Cast<ULodMesh>(Actor->Mesh);

		for(INT MaterialIndex = 0;MaterialIndex < LodMesh->Materials.Num();MaterialIndex++)
		{
			if(LodMesh->Materials(MaterialIndex) && LodMesh->Materials(MaterialIndex)->RequiresSorting())
				return 1;
		}
	}
	else if( Actor->DrawType == DT_Custom && Actor->Style == STY_Masked )
		return 1;
	else if( Actor->DrawType == DT_Custom && Actor->Style != STY_Normal )
		return -1;
	else if(Actor->DrawType == DT_Brush)
		return 1;
	else if(Actor->DrawType == DT_AntiPortal)
		return 1;
	else if(Actor->DrawType == DT_Sprite)
		return 1;

	if(Actor->DrawType == DT_Mesh || Actor->DrawType == DT_FluidSurface)
	{
		for(INT SkinIndex = 0;SkinIndex < Actor->Skins.Num();SkinIndex++)
		{
			if(Actor->Skins(SkinIndex) && Actor->Skins(SkinIndex)->RequiresSorting())
				return 1;
		}
	}

	for(INT AttachmentIndex = 0;AttachmentIndex < Actor->Attached.Num();AttachmentIndex++)
		if(Actor->Attached(AttachmentIndex) && RequiresSorting(Actor->Attached(AttachmentIndex)))
			return 1;

	return 0;

	unguard;
}
#endif

//
//	FDynamicActor::FDynamicActor
//

FDynamicActor::FDynamicActor(AActor* InActor)
{
	// (Stock 0x103f7aa0.)
	Actor = InActor;
	VisibilityTag = 0;
	Revision = INDEX_NONE;
    PredictedBox.Init();
}

//
//	FDynamicActor::Update
//	(Stock 0x103f95c0.)
//

void FDynamicActor::Update()
{
	guard(FDynamicActor::Update);

#if U2_RETAIL
	if( Actor->DrawType == DT_Mesh && Actor->Mesh && Actor->Mesh->MeshGetInstance(Actor) )
#else
	if( Actor->DrawType == DT_Mesh && Actor->Mesh )
#endif
	{
		// Set up specific mesh-to-world matrix.
		LocalToWorld = Actor->Mesh->MeshGetInstance(Actor)->MeshToWorld();
	}
	else
	{
		LocalToWorld = Actor->LocalToWorld();
	}

	WorldToLocal = LocalToWorld.Inverse();
	Determinant = LocalToWorld.Determinant();

#if U2_RETAIL
	if( Actor->DrawType == DT_Particle )
	{
		// Emitters keep their own bounding box, in world space.
		BoundingBox = Cast<AEmitter>(Actor)->BoundingBox;
		if( GIsEditor )
		{
			BoundingBox += Actor->Location;
			BoundingBox = BoundingBox.ExpandBy( Abs(Actor->DrawScale) * Actor->DrawScale3D.GetAbsMax() );
		}
		BoundingSphere = FSphere(&BoundingBox.Min,2);
	}
	else if(Actor->GetPrimitive())
#else
	if(Actor->GetPrimitive())
#endif
	{
		BoundingBox = Actor->GetPrimitive()->GetRenderBoundingBox(Actor).TransformBy(LocalToWorld);
		BoundingSphere = Actor->GetPrimitive()->GetRenderBoundingSphere(Actor).TransformBy(LocalToWorld);
	}
	else
	{
		BoundingBox = FBox(0);
		BoundingBox += Actor->Location;
	}

	AmbientColor = FColor(0,0,0);
#if U2_RETAIL
	Translucent = Actor->RequiresSorting();
#else
	Translucent = RequiresSorting(Actor);
#endif

	Revision = Actor->RenderRevision;

	unguard;
}

//
//	FDynamicActor::Render
//	(Stock 0x103fbdc0.)
//
void FDynamicActor::Render(FLevelSceneNode* SceneNode,TList<FDynamicLight*>* Lights,TList<FProjectorRenderInfo*>* Projectors,FRenderInterface* RI)
{
	guard(FDynamicActor::Render);

	PUSH_HIT(SceneNode->Viewport,HActor(Actor));

	// An actor attached to a bone of its base is drawn with the base.
#if U2_RETAIL
	if( Actor->Base && Actor->AttachmentBone != NAME_None )
		return;

	// Legend: an actor can be drawn with its own field of view (weapons).
	FLOAT	SavedFovAngle = SceneNode->Viewport->Actor->FovAngle;
	if( Actor->ActorFOV != 0.f )
#else
	if(SceneNode->Viewport->bShowBounds)
#endif
	{
#if U2_RETAIL
		SceneNode->Viewport->Actor->FovAngle = Actor->ActorFOV;
#if U2_RETAIL
		SceneNode->SetFOV(ufrontActorFov(Actor->ActorFOV,SceneNode->Viewport));
#else
		SceneNode->SetFOV(SceneNode->Viewport->Actor->FovAngle);
#endif
		RI->SetTransform(TT_WorldToCamera,SceneNode->WorldToCamera);
		RI->SetTransform(TT_CameraToScreen,SceneNode->CameraToScreen);
#else
		RI->SetTransform(TT_LocalToWorld,FMatrix::Identity);
		FLineBatcher(RI).DrawBox(BoundingBox,FColor(255,0,0));
        FLineBatcher(RI).DrawBox(PredictedBox,FColor(0,255,0)); 
#endif
	}

	// Legend: the actor's primary static and dynamic light, of the lights that reach it (the one it had if it
	// is still at least as bright as the first found, else the first found).
#if U2_RETAIL
	AActor*			OldStaticLight = Actor->PrimaryStaticLight;
	AActor*			OldDynamicLight = Actor->PrimaryDynamicLight;
	FDynamicLight*	StaticLight = NULL;
	FDynamicLight*	DynamicLight = NULL;
	Actor->PrimaryStaticLight = NULL;
	Actor->PrimaryDynamicLight = NULL;
	for( TList<FDynamicLight*>* LightList = Lights; LightList; LightList = LightList->Next )
#else
	if( Actor->IsAPawn() )
		SceneNode->PawnList.AddItem( (APawn*)Actor );

	Actor->LastRenderTime = Actor->Level->TimeSeconds;
	if(Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
		RenderStaticMesh(this,SceneNode,Lights,Projectors,RI);
	else if(Actor->DrawType == DT_Mesh && Actor->Mesh)
#endif
	{
#if U2_RETAIL
		FDynamicLight*	Light = LightList->Element;
		AActor*			LightActor = Light->Actor;

		if( LightActor->bStatic )
#else
		Actor->Mesh->MeshGetInstance(Actor)->Render(this,SceneNode,Lights,Projectors,RI);			

		// Draw Skeletal-mesh specific attachments. - universal recursive support.
		USkeletalMesh *SkelMesh = Cast<USkeletalMesh>(Actor->Mesh);
		if ( SkelMesh )
#endif
		{
#if U2_RETAIL
			if( !Actor->PrimaryStaticLight )
#else
			for(INT i=0; i< Actor->Attached.Num();i++)
#endif
			{
#if U2_RETAIL
				Actor->PrimaryStaticLight = LightActor;
				StaticLight = Light;
			}
			if( LightActor == OldStaticLight && StaticLight->SortKey <= Light->SortKey )
#else
				AActor* AttachedActor = Actor->Attached(i);
				if ( AttachedActor && !AttachedActor->bDeleteMe && AttachedActor->AttachmentBone != NAME_None )
#endif
			{
#if U2_RETAIL
				Actor->PrimaryStaticLight = LightActor;
				StaticLight = Light;
			}
		}
		else
#else
					FName StoreBone = AttachedActor->AttachmentBone;
					AttachedActor->AttachmentBone = NAME_None;
					UBOOL bShouldDrawAttachment = SceneNode->FilterActor(AttachedActor); 
					AttachedActor->AttachmentBone = StoreBone;

			        if( bShouldDrawAttachment )
			            bShouldDrawAttachment = SceneNode->FilterAttachment(AttachedActor );

					if ( bShouldDrawAttachment && SkelMesh->SetAttachmentLocation(Actor, AttachedActor) )
#endif
		{
#if U2_RETAIL
			if( !Actor->PrimaryDynamicLight )
			{
				Actor->PrimaryDynamicLight = LightActor;
				DynamicLight = Light;
			}
			if( LightActor == OldDynamicLight && DynamicLight->SortKey <= Light->SortKey )
			{
				Actor->PrimaryDynamicLight = LightActor;
				DynamicLight = Light;
#else
						AttachedActor->ClearRenderData(); 
				        AttachedActor->GetActorRenderData()->Render(SceneNode,Lights,Projectors,RI);
#endif
			}
		}
	}

#if U2_RETAIL
	UBOOL	InGame = 0;	// (the stock code leaves the function's tail differently for the antiportal's game case)

	if(Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
		RenderStaticMesh(this,SceneNode,Lights,Projectors,RI);
	else if(Actor->DrawType == DT_Mesh && Actor->Mesh)
		Actor->Mesh->MeshGetInstance(Actor)->Render(this,SceneNode,Lights,RI);
#else
        }
	}
#endif
	else if(Actor->DrawType == DT_Brush && Actor->IsA(ABrush::StaticClass()) && Actor->Brush)
		Actor->Brush->Render(this,SceneNode,RI);
	else if(Actor->DrawType == DT_Sprite && Actor->Texture && SceneNode->Viewport->Actor->RendMap!=REN_MatineePreview)
		DrawSprite(Actor,SceneNode,RI);
#if U2_RETAIL
	else if(Actor->DrawType == DT_AntiPortal && Actor->AntiPortal)
#else
	else if(Actor->DrawType == DT_FluidSurface && Actor->IsA(AFluidSurfaceInfo::StaticClass()) )
		Cast<AFluidSurfaceInfo>(Actor)->Render(this, SceneNode, Lights, RI);
	else if(Actor->DrawType == DT_Custom)
		Actor->Render(this,SceneNode,Lights,RI);

	// AntiPortal
	if( (Actor->DrawType == DT_AntiPortal) && Actor->AntiPortal 
		&& ((GIsEditor && !(SceneNode->Viewport->Actor->ShowFlags & SHOW_PlayerCtrl))
		|| (!GIsEditor && (SceneNode->Viewport->Actor->ShowFlags & SHOW_Volumes))))
#endif
	{
#if U2_RETAIL
		if( !GIsEditor )
			InGame = 1;
		else if( !(SceneNode->Viewport->Actor->ShowFlags & SHOW_PlayerCtrl) )
		{
			FLineBatcher	LineBatcher(RI,!SceneNode->Viewport->IsOrtho() && (SceneNode->Viewport->Actor->ShowFlags & SHOW_RetailZTestLines));
#else
		FLineBatcher	LineBatcher(RI,0);
#endif
			FColor			LineColor = Actor->bSelected ? FColor(255,128,0) : FColor(128,64,0);

			RI->SetTransform(TT_LocalToWorld,LocalToWorld);

			for(INT FaceIndex = 0;FaceIndex < Actor->AntiPortal->Faces.Num();FaceIndex++)
			{
				FConvexVolumeFace*	Face = &Actor->AntiPortal->Faces(FaceIndex);

				for(INT VertexIndex = 0;VertexIndex < Face->Vertices.Num();VertexIndex++)
					LineBatcher.DrawLine(Face->Vertices(VertexIndex),Face->Vertices((VertexIndex + 1) % Face->Vertices.Num()),LineColor);
			}
		}
#if !U2_RETAIL
	if(GIsEditor )
		Actor->RenderEditorInfo(SceneNode,RI,this);

	POP_HIT(SceneNode->Viewport);

	if(SceneNode->Viewport->bShowCollision &&
	   (Actor->bCollideActors || Actor->bCollideWorld || Actor->bUseCylinderCollision) &&
	   (Actor->DrawType == DT_Sprite ||
	   Actor->DrawType == DT_StaticMesh ||
	   Actor->DrawType == DT_Mesh) &&
	   (Actor->Physics != PHYS_Karma &&
	   Actor->Physics != PHYS_KarmaRagDoll)
	   )	
	{
		FLineBatcher LineBatcher(RI);
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		LineBatcher.DrawCylinder(RI, Actor->Location, FVector(1,0,0), FVector(0,1,0), FVector(0,0,1), FColor(64,128,128), Actor->CollisionRadius, Actor->CollisionHeight, 20);
		LineBatcher.Flush();
#endif
	}
#if U2_RETAIL
	else if(Actor->DrawType == DT_Particle && Actor->IsA(AEmitter::StaticClass()))
	{
		Cast<AEmitter>(Actor)->Render(this,SceneNode,Lights,RI);
		if( !GIsEditor )
			InGame = 1;
		else if( Actor->Texture )
			DrawSprite(Actor,SceneNode,RI);
	}
	else if(Actor->DrawType == DT_Custom)
		Actor->Render(this,SceneNode,Lights,RI);
	else if(Actor->DrawType == DT_FluidSurface && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
		CastChecked<AFluidSurfaceInfo>(Actor)->Render(this,SceneNode,Lights,RI);

	if( GIsEditor && !InGame )
		Actor->RenderEditorInfo(SceneNode,RI,this);
	else
	{
		// The collision cylinders of colliding actors (SHOW_ActorRadii).
		if(	(SceneNode->Viewport->Actor->ShowFlags & SHOW_ActorRadii)
		&&	!(Actor->Brush && Actor->IsA(ABrush::StaticClass()))
		&&	Actor->bCollideActors )
		{
			FLineBatcher LineBatcher(RI,1);
			LineBatcher.DrawCylinder(RI, Actor->Location, FVector(1,0,0), FVector(0,1,0), FVector(0,0,1), SceneNode->Viewport->GetOuterUClient()->Engine->C_BrushWire, Actor->CollisionRadius, Actor->CollisionHeight, 16);
		}
	}

	Actor->LastRenderTime = Actor->Level->TimeSeconds;

	if( Actor->ActorFOV != 0.f )
	{
		SceneNode->Viewport->Actor->FovAngle = SavedFovAngle;
#if U2_RETAIL
		SceneNode->SetFOV(ufrontEffectiveFov(SavedFovAngle,SceneNode->Viewport->SizeX,SceneNode->Viewport->SizeY));
#else
		SceneNode->SetFOV(SceneNode->Viewport->Actor->FovAngle);
#endif
		RI->SetTransform(TT_WorldToCamera,SceneNode->WorldToCamera);
		RI->SetTransform(TT_CameraToScreen,SceneNode->CameraToScreen);
	}

	POP_HIT(SceneNode->Viewport);
#endif

	unguard;
}

void AFluidSurfaceInfo::RenderEditorInfo(FLevelSceneNode* SceneNode,FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(AFluidSurfaceInfo::RenderEditorInfo);

	Super::RenderEditorInfo(SceneNode,RI,FDA);
	if( Texture )
		DrawSprite(this,SceneNode,RI);
	unguard;
}

//
//	FLevelSceneNode::FLevelSceneNode
//
#if U2_RETAIL
FLevelSceneNode::FLevelSceneNode(UViewport* InViewport) : FSceneNode(InViewport)
#else
FLevelSceneNode::FLevelSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget) : FSceneNode(InViewport,InRenderTarget)
#endif
{
	// (Stock 0x103f7b20.)
	Level = Viewport->Actor->XLevel;
	Model = Level->Model;
	ViewZone = INDEX_NONE;
	InvisibleZone = INDEX_NONE;
	ViewActor = NULL;

	StencilMask = 0;

	// If necessary, build model render data.
	if(!Model->Sections.Num())
		Model->BuildRenderData();
#if !U2_RETAIL
	if(!Level->BuiltRenderData)
		Level->BuildRenderData();
#endif
}

//
//	FLevelSceneNode::FLevelSceneNode
//
FLevelSceneNode::FLevelSceneNode(FLevelSceneNode* InParent,INT InViewZone,FMatrix LocalToParent) : FSceneNode(InParent)
{
	Level = InParent->Level;
	Model = InParent->Model;
	ViewZone = InViewZone;
	InvisibleZone = INDEX_NONE;
	ViewActor = NULL;

	StencilMask = Viewport->NextStencilMask;
	Viewport->NextStencilMask <<= 1;

	FMatrix	ParentToLocal = LocalToParent.Inverse();

	WorldToCamera = LocalToParent * Parent->WorldToCamera;
	CameraToWorld = Parent->CameraToWorld * ParentToLocal;

	WorldToScreen = WorldToCamera * CameraToScreen;
	ScreenToWorld = ScreenToCamera * CameraToWorld;

	Determinant = WorldToScreen.Determinant();

	ViewOrigin = ParentToLocal.TransformFVector(Parent->ViewOrigin);

	CameraX = ScreenToWorld.TransformNormal(FVector(2.0f / Viewport->SizeX,0,0));
	CameraY = ScreenToWorld.TransformNormal(FVector(0,2.0f / Viewport->SizeY,0));
}

//
//	FLevelSceneNode::~FLevelSceneNode
//
FLevelSceneNode::~FLevelSceneNode()
{
}

//
//	FLevelSceneNode::GetViewFrustum
//
FConvexVolume FLevelSceneNode::GetViewFrustum()
{
	FConvexVolume	ViewFrustum;
	FLOAT			Determinant = WorldToScreen.Determinant();

	if(Viewport->IsOrtho())
	{
		FVector	ViewSides[2][2][2];
		FLOAT	TempSigns[2] = { -1.0f, 1.0f };

		for(INT X = 0;X < 2;X++)
			for(INT Y = 0;Y < 2;Y++)
				for(INT Z = 0;Z < 2;Z++)
					ViewSides[X][Y][Z] = Deproject(FPlane(TempSigns[X],TempSigns[Y],TempSigns[Z],1.0f));

		if(Determinant < 0.0f)
		{
			ViewFrustum.BoundingPlanes[0] = FPlane(ViewSides[0][0][0],ViewSides[0][0][1],ViewSides[1][0][1]);
			ViewFrustum.BoundingPlanes[1] = FPlane(ViewSides[1][0][0],ViewSides[1][0][1],ViewSides[1][1][1]);
			ViewFrustum.BoundingPlanes[2] = FPlane(ViewSides[1][1][0],ViewSides[1][1][1],ViewSides[0][1][1]);
			ViewFrustum.BoundingPlanes[3] = FPlane(ViewSides[0][1][0],ViewSides[0][1][1],ViewSides[0][0][1]);
		}
		else
		{
			ViewFrustum.BoundingPlanes[0] = FPlane(ViewSides[0][0][0],ViewSides[1][0][1],ViewSides[0][0][1]);
			ViewFrustum.BoundingPlanes[1] = FPlane(ViewSides[1][0][0],ViewSides[1][1][1],ViewSides[1][0][1]);
			ViewFrustum.BoundingPlanes[2] = FPlane(ViewSides[1][1][0],ViewSides[0][1][1],ViewSides[1][1][1]);
			ViewFrustum.BoundingPlanes[3] = FPlane(ViewSides[0][1][0],ViewSides[0][0][1],ViewSides[0][1][1]);
		}

		ViewFrustum.NumPlanes = 4;
	}
	else
	{
		FVector	ViewSides[4];
		FLOAT	TempSigns[2] = { -1.0f, 1.0f };

		for(INT X = 0;X < 2;X++)
			for(INT Y = 0;Y < 2;Y++)
				ViewSides[X * 2 + Y] = Deproject(FPlane(TempSigns[X],TempSigns[Y],0.0f,NEAR_CLIPPING_PLANE));

		if(Determinant < 0.0f)
		{
			ViewFrustum.BoundingPlanes[0] = FPlane(ViewOrigin,ViewSides[1],ViewSides[0]);
			ViewFrustum.BoundingPlanes[1] = FPlane(ViewOrigin,ViewSides[0],ViewSides[2]);
			ViewFrustum.BoundingPlanes[2] = FPlane(ViewOrigin,ViewSides[2],ViewSides[3]);
			ViewFrustum.BoundingPlanes[3] = FPlane(ViewOrigin,ViewSides[3],ViewSides[1]);
		}
		else
		{
			ViewFrustum.BoundingPlanes[0] = FPlane(ViewOrigin,ViewSides[0],ViewSides[1]);
			ViewFrustum.BoundingPlanes[1] = FPlane(ViewOrigin,ViewSides[2],ViewSides[0]);
			ViewFrustum.BoundingPlanes[2] = FPlane(ViewOrigin,ViewSides[3],ViewSides[2]);
			ViewFrustum.BoundingPlanes[3] = FPlane(ViewOrigin,ViewSides[1],ViewSides[3]);
		}

		if(!Viewport->IsWire())
		{
			// Calculate the far clipping plane.

			AZoneInfo*	ViewZoneInfo = Level->GetZoneActor(ViewZone);
#if U2_RETAIL
			// (Stock 0x103f9880: the view zone's own fog end; the fog blend's CurrentDistanceFogEnd is not used.)
			FLOAT		FarClip = (ViewZoneInfo->bDistanceFog && (Viewport->Actor->ShowFlags & SHOW_DistanceFog)) ? ViewZoneInfo->DistanceFogEnd : FAR_CLIPPING_PLANE;
#else
			FLOAT		FarClip = (ViewZoneInfo->bDistanceFog && (Viewport->Actor->ShowFlags & SHOW_DistanceFog)) ? Max(ViewZoneInfo->DistanceFogEnd,Viewport->Actor->CurrentDistanceFogEnd) : FAR_CLIPPING_PLANE;
#endif
			FVector		Z = (Deproject(FPlane(0,0,0,NEAR_CLIPPING_PLANE)) - ViewOrigin).SafeNormal();

#if U2_RETAIL
			// (Stock 0x103fa2d5: the far point's X and Z * FarClip stored, its Y not; W summed Y, Z, X.)
			const DOUBLE	FarX = appStoredFloat( (DOUBLE)Z.X * FarClip + ViewOrigin.X ),
							FarY = (DOUBLE)Z.Y * FarClip + ViewOrigin.Y,
							FarZ = (DOUBLE)appStoredFloat( (DOUBLE)Z.Z * FarClip ) + ViewOrigin.Z;
			ViewFrustum.BoundingPlanes[4] = FPlane( Z, appStoredFloat( (FarY * Z.Y + FarZ * Z.Z) + FarX * Z.X ) );
#else
			ViewFrustum.BoundingPlanes[4] = FPlane(ViewOrigin + Z * FarClip,Z);
#endif
			ViewFrustum.NumPlanes = 5;
		}
		else
			ViewFrustum.NumPlanes = 4;
	}

	return ViewFrustum;
}

//
//	FLevelSceneNode::FilterActor
//
UBOOL FLevelSceneNode::FilterActor(AActor* Actor)
{
	// (Stock 0x103f8790.)
#if U2_RETAIL
	DWORD	ShowFlags = Viewport->Actor->ShowFlags;

	if( ShowFlags == SHOW_RetailGameDefault || ((ShowFlags & SHOW_RetailZTestLines) && !GIsEditor) )
#else
	if(!(Viewport->Actor->ShowFlags & SHOW_Actors) && !Actor->IsA(ABrush::StaticClass()))
		return 0;

	//WD: rearranged if() statement arguments
	if(!(Viewport->Actor->ShowFlags & SHOW_StaticMeshes) && Actor->StaticMesh)
		return 0;

	//WD: rearranged if() statement arguements
	if(!(Viewport->Actor->ShowFlags & SHOW_FluidSurfaces) && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
		return 0;

	// Draw blocking volumes if SHOW_Collision or KDRAW_Collision is set.
	if( (Viewport->Actor->ShowFlags & SHOW_Collision) && Actor->IsA(ABlockingVolume::StaticClass()) )
		return 1;

	//WD: changed if(GIsEditor) to if(!GIsEditor), and swapped instruction blocks
	if( !GIsEditor )
#endif
	{
		// The game's view.
		if(Actor->bCorona)
		{
			Actor->DrawType = DT_None;
			return 1;
		}

#if U2_RETAIL
		if(Actor->bHidden)
#else
		else
		{
			if((Viewport->Actor->ShowFlags & SHOW_Volumes) && Actor->IsVolumeBrush())
				return 1;
			else if(Actor->bHidden)
#endif
			return 0;

#if U2_RETAIL
		if(Actor->bHighDetail && !Viewport->RenDev->HighDetailActors)
#else
			else if ( Actor->bOnlyDrawIfAttached && !Actor->Base )
#endif
			return 0;

		// Legend: the client's detail and gore levels.
#if U2_RETAIL
		UClient*	Client = Actor->XLevel->Engine->Client;
		if(Actor->DetailLevel > Client->MaxDetailLevel)
			return 0;
		if(Actor->GoreLevel > Client->GoreDetailLevel)
			return 0;

		if(Actor->bOnlyOwnerSee)
		{
			if(!Actor->IsOwnedBy(ViewActor))
#else
			if ( Actor->IsOwnedBy(ViewActor) ? (Actor->bOwnerNoSee && !Viewport->Actor->bBehindView) : Actor->bOnlyOwnerSee )
#endif
				return 0;
		}
#if U2_RETAIL
		else if(	Actor->bOwnerNoSee
				&&	!Viewport->Actor->bBehindView
				&&	(ViewActor == Viewport->Actor || ViewActor == Viewport->Actor->Pawn)
				&&	Actor->IsOwnedBy(ViewActor) )
#else
		if((Actor->bHighDetail && Actor->Level->DetailMode == DM_Low) || (Actor->bSuperHighDetail && Actor->Level->DetailMode != DM_SuperHigh))
#endif
			return 0;
	}
	else
	{
#if U2_RETAIL
		if(!(ShowFlags & SHOW_Actors) && !Actor->IsA(ABrush::StaticClass()))
#else
		if( (Actor->IsVolumeBrush() || Cast<AAntiPortalActor>(Actor)) && !(Viewport->Actor->ShowFlags & SHOW_Volumes))
#endif
			return 0;

#if U2_RETAIL
		if(!(Viewport->Actor->ShowFlags & SHOW_StaticMeshes) && Actor->StaticMesh)
#else
		if(Actor->IsMovingBrush() && !(Viewport->Actor->ShowFlags & SHOW_MovingBrushes))
#endif
			return 0;

#if U2_RETAIL
		if(!GIsEditor)
			return 1;

		if(!(Viewport->Actor->ShowFlags & SHOW_Volumes) && Actor->IsVolumeBrush())
			return 0;

		if(!(Viewport->Actor->ShowFlags & SHOW_MovingBrushes) && Actor->IsMovingBrush())
			return 0;

		if(Actor->bHiddenEd || Actor->bHiddenEdGroup)
#else
		if( Actor->IsHiddenEd() )
#endif
			return 0;
	}
#if !U2_RETAIL
	if( Actor->Base && (Actor->AttachmentBone != NAME_None) && Cast<USkeletalMesh>(Actor->Base->Mesh) ) 
			return 0;
#endif

	return 1;
}


//
//	FLevelSceneNode::FilterProjector
//

#if U2_RETAIL
UBOOL FLevelSceneNode::FilterProjector(AProjector* Actor)
{
	// (Stock 0x103f8900.)
    if( !Actor )
		return 1;

	if(Viewport->IsWire())
		return 0;

	// A projector the view actor owns (at any depth of owners).
	UBOOL	Owned = 0;
	for( AActor* Owner = Actor; Owner; Owner = Owner->Owner )
		if( Owner == ViewActor )
		{
			Owned = 1;
			break;
		}

	if( Owned )
	{
		if( Actor->bOwnerNoSee && !Viewport->Actor->bBehindView )
			return 0;
	}
	else if( Actor->bOnlyOwnerSee )
		return 0;

	// Legend: projectors have a visibility radius (scaled with the field of view) and a detail switch.
	FLOAT	FovScale = appTan( Viewport->Actor->FovAngle * (PI/360.f) );
	FLOAT	DistSquared = (Actor->Location - ViewOrigin).SizeSquared();

	if(		(Actor->VisibilityRadius <= 0.f || DistSquared * FovScale * FovScale <= Actor->VisibilityRadius * Actor->VisibilityRadius)
		&&	(!Actor->bHighDetail || Actor->Level->bHighDetailMode) )
	{
		Actor->eventPreRender();
		return 1;
	}

	return 0;
}

//
//	FLevelSceneNode::SetFOV
//
void FLevelSceneNode::SetFOV( FLOAT NewFOV )
{
}
#else
// (CE Engine.dll 0x1048e300) With a pawn to view from, a projector farther from it than its CullDistance (scaled
// with the field of view) is not drawn.
UBOOL FLevelSceneNode::FilterProjector(AProjector* Actor)
{
    if( !Actor )
		return 1;

	if(Viewport->IsWire())
		return 0;

	// A projector the view actor owns (at any depth of owners).
	if ( Actor->IsOwnedBy(ViewActor) ? (Actor->bOwnerNoSee && !Viewport->Actor->bBehindView) : Actor->bOnlyOwnerSee )
		return 0;
	if((Actor->bHighDetail && Actor->Level->DetailMode == DM_Low) || (Actor->bSuperHighDetail && Actor->Level->DetailMode != DM_SuperHigh))
		return 0;

	if( Viewport->Actor->Pawn )
	{
		DOUBLE FovScale = appTan( Viewport->Actor->FovAngle * (PI/360.0) );
		if( Actor->CullDistance * Actor->CullDistance < FDistSquared( Actor->Location, Viewport->Actor->Pawn->Location ) * FovScale * FovScale )
			return 0;
	}
	return 1;
}
#endif

//
//  FLevelSceneNode::Render
//

void FLevelSceneNode::Render(FRenderInterface* RI)
{
	guard(FLevelSceneNode::Render);

	DECLARE_STATIC_UOBJECT(
		UProxyBitmapMaterial,
		HackMaterial,
		{
			static FSolidColorTexture	BlackTexture(FColor(0,0,0));
			HackMaterial->SetTextureInterface(&BlackTexture);
		}
		);

	DECLARE_STATIC_UOBJECT(
		UFinalBlend,
		StencilFinalBlend,
		{
			StencilFinalBlend->Material = HackMaterial;
			StencilFinalBlend->FrameBufferBlending = FB_Invisible;
			StencilFinalBlend->ZWrite = 1;
			StencilFinalBlend->ZTest = 0;
		}
		);

	RI->PushState();

	if( StencilMask && (GIsEditor || Viewport->RenDev->UseStencil) )
	{
		RI->SetStencilOp(CF_NotEqual,StencilMask,StencilMask,SO_Keep,SO_Keep,SO_Increment,DEPTH_COMPLEXITY_MASK(Viewport));

#if U2_RETAIL
		FCanvasUtil(Viewport,RI).DrawTile(
#else
		FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
			0,0,
			Viewport->SizeX,Viewport->SizeY,
			0,0,
			0,0,
			1,
			StencilFinalBlend,
			FColor(0,0,0)
			);
	}

	// Calculate distance fog.
	UBOOL bVolumeFog = 0;

#if U2_RETAIL
	if ( !Parent && Viewport->Actor && Viewport->Actor->ViewTarget )
#else
	if ( !Parent && Viewport->Actor )
#endif
	{
#if U2_RETAIL
		APhysicsVolume *V = Viewport->Actor->ViewTarget->PhysicsVolume;
		APawn *P = Cast<APawn>(Viewport->Actor->ViewTarget);
#else
		APhysicsVolume *V = Viewport->Actor->GetViewTarget()->PhysicsVolume;
		APawn *P = (Viewport->Actor->ViewTarget && Viewport->Actor->ViewTarget->IsAPawn()) ? Cast<APawn>(Viewport->Actor->ViewTarget) : NULL; 
#endif
		if ( P )
			V = P->HeadVolume;
		if ( V && V->bDistanceFog )
		{
			UBOOL bShowFog = GEdShowFogInViewports && !Viewport->IsWire();
			bVolumeFog = true;
			RI->SetDistanceFog( bShowFog, V->DistanceFogStart, V->DistanceFogEnd, V->DistanceFogColor );
		}
	}

	if(!bVolumeFog)
	{
		AZoneInfo*	ViewZoneInfo = Level->GetZoneActor(ViewZone);
		APlayerController*	Player			= Viewport->Actor;

		// Interpolate between fog zones.
		if( !Parent && Viewport->IsRealtime() )
		{
			// Handle zone changes.
			if( Player->LastZone != ViewZone )
			{
				// Use correct fog color if transitioning from a zone without fog.
				if( ViewZoneInfo->bDistanceFog && (Player->LastDistanceFogStart == FAR_CLIPPING_PLANE) )
					Player->LastDistanceFogColor = ViewZoneInfo->DistanceFogColor;

				// Don't transition out of zone 0
				if( Player->LastZone == 0 )
					Player->TimeSinceLastFogChange	= 1000000.f; //!! can't use FLT_MAX as value will be increased.
				else
					Player->TimeSinceLastFogChange	= 0.f;

				Player->LastZone = ViewZone;
			}

			FLOAT	Alpha = ViewZoneInfo->DistanceFogBlendTime ? Player->TimeSinceLastFogChange / ViewZoneInfo->DistanceFogBlendTime : 1.f;

			FLOAT	WantedDistanceFogStart,
					WantedDistanceFogEnd;
			FColor	WantedDistanceFogColor;

			// Handle case of transitioning from a fog zone to one without fog.
			if( ViewZoneInfo->bDistanceFog )
			{
				WantedDistanceFogStart	= ViewZoneInfo->DistanceFogStart;
				WantedDistanceFogEnd	= ViewZoneInfo->DistanceFogEnd;
				WantedDistanceFogColor	= ViewZoneInfo->DistanceFogColor;
			}
			else
			{
				WantedDistanceFogStart	= FAR_CLIPPING_PLANE;
				WantedDistanceFogEnd	= FAR_CLIPPING_PLANE;
				WantedDistanceFogColor	= Player->LastDistanceFogColor;
			}

			// Blend completed - also, don't transition into zone 0.
			if( Alpha > 1.f || ViewZone == 0 )
			{
				Player->LastDistanceFogStart	= WantedDistanceFogStart;
				Player->LastDistanceFogEnd		= WantedDistanceFogEnd;
				Player->LastDistanceFogColor	= WantedDistanceFogColor;
				Player->TimeSinceLastFogChange	= 1000000.f; //!! can't use FLT_MAX as value will be increased.
				Alpha = 1.f;
			}

			// Lerp between fog state.
			FLOAT	DistanceFogStart	= Lerp( Player->LastDistanceFogStart, WantedDistanceFogStart, Alpha ),
					DistanceFogEnd		= Lerp( Player->LastDistanceFogEnd  , WantedDistanceFogEnd  , Alpha );
			FColor	DistanceFogColor;	// Can't lerp directly as it will cast to DWORD and lerp there.
			
			DistanceFogColor.R = Lerp( Player->LastDistanceFogColor.R, WantedDistanceFogColor.R, Alpha );
			DistanceFogColor.G = Lerp( Player->LastDistanceFogColor.G, WantedDistanceFogColor.G, Alpha );
			DistanceFogColor.B = Lerp( Player->LastDistanceFogColor.B, WantedDistanceFogColor.B, Alpha );

			// Keep track of current max fog distance for culling.
			Player->CurrentDistanceFogEnd = DistanceFogEnd;

			UBOOL UseFog = ViewZoneInfo->bDistanceFog || Alpha < 1.f;
			RI->SetDistanceFog(UseFog && (Viewport->Actor->ShowFlags & SHOW_DistanceFog),DistanceFogStart,DistanceFogEnd,DistanceFogColor);
		}
		else
		{
			RI->SetDistanceFog(ViewZoneInfo->bDistanceFog && (Viewport->Actor->ShowFlags & SHOW_DistanceFog),ViewZoneInfo->DistanceFogStart,ViewZoneInfo->DistanceFogEnd,ViewZoneInfo->DistanceFogColor);
		}

	}

	RenderLevel(this,RI);

	// Legend: the level's lines of the frame (ULevel::KDebugLines), for the top scene node.
#if U2_RETAIL
	if(!Parent)
	{
		FLineBatcher	LineBatcher(RI,1);

		RI->SetTransform(TT_WorldToCamera,WorldToCamera);
		RI->SetTransform(TT_CameraToScreen,CameraToScreen);

		for(INT LineIndex = 0;LineIndex < Level->KDebugLines.Starts.Num();LineIndex++)
			LineBatcher.DrawLine(Level->KDebugLines.Starts(LineIndex),Level->KDebugLines.Ends(LineIndex),Level->KDebugLines.Colors(LineIndex));

		LineBatcher.Flush(0);

		Level->KDebugLines.Starts.Empty();
		Level->KDebugLines.Ends.Empty();
		Level->KDebugLines.Colors.Empty();
	}
#else
#ifdef WITH_KARMA
	if(!Parent && Level->KWorld)
	{
		// go through world drawing constraints
		// done here instead of tick, so we get contacts etc. even if Karma is paused etc.
		KLevelDebugDrawConstraints(Level);
	}
#endif
#endif

	if( StencilMask && (GIsEditor || Viewport->RenDev->UseStencil) )
	{
#if U2_RETAIL
		FCanvasUtil(Viewport,RI).DrawTile(
#else
		FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
			0,0,
			Viewport->SizeX,Viewport->SizeY,
			0,0,
			0,0,
			1,
			StencilFinalBlend,
			FColor(0,0,0)
			);
	}

	// The HUD's drawing in world space.
#if U2_RETAIL
	if(Viewport->Actor->myHUD)
		Viewport->Actor->myHUD->eventWorldSpaceOverlays();
#else
	if(GTempLineBatcher)
	{
		RI->PushState();
		RI->SetTransform(TT_WorldToCamera,WorldToCamera);
		RI->SetTransform(TT_CameraToScreen,CameraToScreen);
		GTempLineBatcher->Render(RI);
		RI->PopState();
	}

	// Render the graph
	if(GStatGraph)
		GStatGraph->Render(Viewport, RI);
#endif

	RI->PopState();

	unguard;
}

#if U2_RETAIL
/*-----------------------------------------------------------------------------
	AutoFOV.
-----------------------------------------------------------------------------*/

static UBOOL	GAutoFovParsed		= 0;
static UBOOL	GAutoFovLog			= 0;
static INT		GAutoFovMode		= AUTOFOV_Adaptive;
static FLOAT	GAutoFovRef			= 4.f / 3.f;
static INT		GAutoFovLastX		= -1;
static INT		GAutoFovLastY		= -1;
static FLOAT	GAutoFovLastBase	= -1.f;
static INT		GAutoFovActorX		= -1;
static INT		GAutoFovActorY		= -1;
static FLOAT	GAutoFovActorLogged[4];
static INT		GAutoFovActorNum	= 0;

// [ufront.AutoFOV], read once: the -ini: switch of the command line has set it before the first view is drawn.
static void ufrontParseAutoFov()
{
	guard(ufrontParseAutoFov);
	GAutoFovParsed	= 1;
	GAutoFovLog		= ParseParam( appCmdLine(), TEXT("UFRONTLOG") );
	INT		Mode	= GAutoFovMode;
	FLOAT	Ref		= GAutoFovRef;
	GConfig->GetInt  ( TEXT("ufront.AutoFOV"), TEXT("AutoFOV"),         Mode );
	GConfig->GetFloat( TEXT("ufront.AutoFOV"), TEXT("ReferenceAspect"), Ref  );
	GAutoFovMode	= Clamp( Mode, (INT)AUTOFOV_Off, (INT)AUTOFOV_Adaptive );
	GAutoFovRef		= Ref > 0.01f ? Ref : 4.f / 3.f;
	if( GAutoFovLog )
		debugf( NAME_Log, TEXT("[AutoFOV] mode=%i referenceAspect=%f"), GAutoFovMode, GAutoFovRef );
	unguard;
}

FLOAT ufrontEffectiveFov( FLOAT BaseFov, INT SizeX, INT SizeY, UBOOL bLog )
{
	guard(ufrontEffectiveFov);
	if( !GAutoFovParsed )
		ufrontParseAutoFov();
	if( GAutoFovMode == AUTOFOV_Off || SizeX <= 0 || SizeY <= 0 || BaseFov <= 0.f || BaseFov >= 180.f )
		return BaseFov;

	// A view of the reference aspect, to the ini's six digits, keeps its FOV exactly.
	const DOUBLE	Ratio		= ((DOUBLE)SizeX / SizeY) / GAutoFovRef;
	FLOAT			Effective	= BaseFov;
	if( Abs(Ratio - 1.0) > 1e-4 && (Ratio > 1.0 || GAutoFovMode == AUTOFOV_HorPlus) )
	{
		Effective = Clamp( (FLOAT)(appAtan( appTan( BaseFov * (PI / 360.0) ) * Ratio ) * (360.0 / PI)), 1.f, 170.f );
		if( GAutoFovMode == AUTOFOV_Adaptive )
			Effective = Max( Effective, BaseFov );
	}

	if( bLog && (SizeX != GAutoFovLastX || SizeY != GAutoFovLastY || Abs(BaseFov - GAutoFovLastBase) > 0.5f) )
	{
		GAutoFovLastX		= SizeX;
		GAutoFovLastY		= SizeY;
		GAutoFovLastBase	= BaseFov;
		if( GAutoFovLog )
			debugf( NAME_Log, TEXT("[AutoFOV] viewport=%ix%i aspect=%f base=%f effective=%f"), SizeX, SizeY, (FLOAT)SizeX / SizeY, BaseFov, Effective );
	}
	return Effective;
	unguard;
}

FLOAT ufrontActorFov( FLOAT ActorFov, UViewport* Viewport )
{
	guard(ufrontActorFov);
	const FLOAT	Drawn = ufrontEffectiveFov( ActorFov, Viewport->SizeX, Viewport->SizeY );
	if( GAutoFovLog && GAutoFovMode != AUTOFOV_Off )
	{
		// One line per FOV and viewport size, for the first few FOVs seen at a size.
		if( Viewport->SizeX != GAutoFovActorX || Viewport->SizeY != GAutoFovActorY )
		{
			GAutoFovActorX		= Viewport->SizeX;
			GAutoFovActorY		= Viewport->SizeY;
			GAutoFovActorNum	= 0;
		}
		UBOOL Logged = 0;
		for( INT i=0; i<GAutoFovActorNum; i++ )
			Logged |= GAutoFovActorLogged[i] == ActorFov;
		if( !Logged && GAutoFovActorNum < ARRAY_COUNT(GAutoFovActorLogged) )
		{
			GAutoFovActorLogged[GAutoFovActorNum++] = ActorFov;
			debugf( NAME_Log, TEXT("[AutoFOV] actor viewport=%ix%i actorFov=%f drawFov=%f"), Viewport->SizeX, Viewport->SizeY, ActorFov, Drawn );
		}
	}
	return Drawn;
	unguard;
}
#endif

//
//	FCameraSceneNode::FCameraSceneNode
//
#if U2_RETAIL
FCameraSceneNode::FCameraSceneNode(UViewport* InViewport,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FLevelSceneNode(InViewport)
#else
FCameraSceneNode::FCameraSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FLevelSceneNode(InViewport,InRenderTarget)
#endif
{
	guard(FCameraSceneNode::FCameraSceneNode);

	// Determine which zone the camera is in.
	FPointRegion	CameraZone = Model->PointRegion(CameraActor->Level,CameraLocation);

	ViewOrigin		= CameraLocation;
	ViewActor		= CameraActor;
	ViewZone		= (GIsEditor && Viewport->IsWire()) || Viewport->Precaching ? 0 : Model->PointRegion(ViewActor->Level,ViewOrigin).ZoneNumber;
	ViewRotation	= CameraRotation;
	ViewFOV			= CameraFOV;

	UpdateMatrices();

	unguard;
}

#if U2_RETAIL
//
//	The perspective projection as the stock's FPerspectiveMatrix(FOV, Width, Height, MinZ, MaxZ) (0x103f7580) builds
//	it at the 53-bit x87: the tangent and MaxZ / (MaxZ - MinZ) unrounded, each element stored.
//
static FMatrix RetailPerspectiveMatrix( FLOAT FOV, FLOAT Width, FLOAT Height, FLOAT MinZ, FLOAT MaxZ )
{
	const DOUBLE	ZScale = (DOUBLE)MaxZ / ((DOUBLE)MaxZ - MinZ),
					Tan = appTan( FOV );
	FMatrix			Result;

	for( INT i=0; i<4; i++ )
		for( INT j=0; j<4; j++ )
			Result.M[i][j] = 0.f;
	Result.M[0][0] = appStoredFloat( 1.0 / Tan );
	Result.M[1][1] = appStoredFloat( (Width / Tan) / Height );
	Result.M[2][2] = appStoredFloat( ZScale );
	Result.M[2][3] = 1.f;
	Result.M[3][2] = appStoredFloat( -(MinZ * ZScale) );
	return Result;
}
#endif

//
//	FCameraSceneNode::UpdateMatrices
//
void FCameraSceneNode::UpdateMatrices()
{
	// Initialize the view matrix.
	WorldToCamera = FTranslationMatrix(-ViewOrigin);

	if(!Viewport->IsOrtho())
		WorldToCamera = WorldToCamera * FInverseRotationMatrix(ViewRotation);

	if(Viewport->Actor->RendMap == REN_OrthXY)
		WorldToCamera = WorldToCamera * FMatrix(
									FPlane(Viewport->ScaleX,	0,					0,					0),
									FPlane(0,					-Viewport->ScaleY,	0,					0),
									FPlane(0,					0,					-1,					0),
									FPlane(0,					0,					-ViewOrigin.Z,		1));
	else if(Viewport->Actor->RendMap == REN_OrthXZ)
		WorldToCamera = WorldToCamera * FMatrix(
									FPlane(Viewport->ScaleX,	0,					0,					0),
									FPlane(0,					0,					-1,					0),
									FPlane(0,					Viewport->ScaleY,	0,					0),
									FPlane(0,					0,					-ViewOrigin.Y,		1));
	else if(Viewport->Actor->RendMap == REN_OrthYZ)
		WorldToCamera = WorldToCamera * FMatrix(
									FPlane(0,					0,					1,					0),
									FPlane(Viewport->ScaleX,	0,					0,					0),
									FPlane(0,					Viewport->ScaleY,	0,					0),
									FPlane(0,					0,					ViewOrigin.X,		1));
	else
		WorldToCamera = WorldToCamera * FMatrix(
									FPlane(0,					0,					1,	0),
									FPlane(Viewport->ScaleX,	0,					0,	0),
									FPlane(0,					Viewport->ScaleY,	0,	0),
									FPlane(0,					0,					0,	1));

	CameraToWorld = WorldToCamera.Inverse();

	// Initialize the projection matrix.
	if(Viewport->IsOrtho())
	{
		FLOAT	Zoom = Viewport->Actor->OrthoZoom / (Viewport->SizeX * 15.0f);

#if U2_RETAIL
		CameraToScreen = FOrthoMatrix(Zoom * Viewport->SizeX / 2,Zoom * Viewport->SizeY / 2,0.5f / HALF_WORLD_MAX,HALF_WORLD_MAX);
#else
		CameraToScreen = FOrthoMatrix(Zoom * RenderTarget->GetWidth() / 2,Zoom * RenderTarget->GetHeight() / 2,0.5f / HALF_WORLD_MAX,HALF_WORLD_MAX);
#endif
	}
	else
	{
#if U2_RETAIL
		// (Stock 0x103f8a40: the half angle (FOV * 0.5) * (PI / 180) stored, the matrix from the viewport's size.)
		CameraToScreen = RetailPerspectiveMatrix(
							appStoredFloat( (DOUBLE)ViewFOV * 0.5 * (PI / 180.0) ),
							(FLOAT)Viewport->SizeX,
							(FLOAT)Viewport->SizeY,
							NEAR_CLIPPING_PLANE,
							FAR_CLIPPING_PLANE
							);
#else
		FLOAT		FOV		= ViewFOV * PI / 360.0f;
		CameraToScreen = FPerspectiveMatrix(
							FOV,
							FOV,
							1.f,
							(FLOAT) RenderTarget->GetWidth() / RenderTarget->GetHeight(),
							NEAR_CLIPPING_PLANE,
							FAR_CLIPPING_PLANE
							);
#endif
	}

	ScreenToCamera = CameraToScreen.Inverse();

	WorldToScreen = WorldToCamera * CameraToScreen;
	ScreenToWorld = ScreenToCamera * CameraToWorld;

	Determinant = WorldToScreen.Determinant();

	CameraX = ScreenToWorld.TransformNormal(FVector(2.0f / Viewport->SizeX,0,0));
	CameraY = ScreenToWorld.TransformNormal(FVector(0,2.0f / Viewport->SizeY,0));
#if U2_RETAIL
}


//
//	FCameraSceneNode::SetFOV
//	(Stock 0x103f8100.)
//
void FCameraSceneNode::SetFOV( FLOAT NewFOV )
{
	ViewFOV = NewFOV;
	UpdateMatrices();
#endif
}

//
//	FCameraSceneNode::~FCameraSceneNode
//
FCameraSceneNode::~FCameraSceneNode()
{
}

//
//	FCameraSceneNode::Render
//
void FCameraSceneNode::Render(FRenderInterface* RI)
{
	guard(FCameraSceneNode::Render);

	RI->PushState();

	if(Viewport->Actor->RendMap == REN_DepthComplexity)
		RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Increment,DEPTH_COMPLEXITY_MASK(Viewport));

	// Clear the screen.
	if( !GIsEditor && Viewport->IsWire() )
		RI->Clear();

	// Render the level.
	FLevelSceneNode::Render(RI);

	// Use the stencil buffer to render depth complexity.
	if(Viewport->Actor->RendMap == REN_DepthComplexity)
	{
		DECLARE_STATIC_UOBJECT(
			UProxyBitmapMaterial,
			HackMaterial,
			{
				static FSolidColorTexture	WhiteTexture(FColor(255,255,255));
				HackMaterial->SetTextureInterface(&WhiteTexture);
			}
			);

		DECLARE_STATIC_UOBJECT(
			UFinalBlend,
			DepthComplexityBlend,
			{
				DepthComplexityBlend->ZTest = 0;
				DepthComplexityBlend->Material = HackMaterial;
			}
			);

		FLOAT	LegendHeight = Viewport->SizeY / 16.0f;

		for(DWORD Stencil = 0;Stencil < 4;Stencil++)
		{
			RI->SetStencilOp(CF_Equal,(Stencil + 1) | ~DEPTH_COMPLEXITY_MASK(Viewport),DEPTH_COMPLEXITY_MASK(Viewport),SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				0,0,
				Viewport->SizeX - 32,Viewport->SizeY,
				0,0,
				0,0,
				0,
				DepthComplexityBlend,
				FColor(
					Stencil * 64,
					255,
					0
					)
				);

			RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				Viewport->SizeX - 32,Stencil * LegendHeight,
				Viewport->SizeX,(Stencil + 1) * LegendHeight,
				0,0,
				0,0,
				0.0f,
				DepthComplexityBlend,
				FColor(
					Stencil * 64,
					255,
					0
					)
				);
		}

		for(DWORD Stencil = 4;Stencil < 16;Stencil++)
		{
			RI->SetStencilOp(CF_Equal,(Stencil + 1) | ~DEPTH_COMPLEXITY_MASK(Viewport),DEPTH_COMPLEXITY_MASK(Viewport),SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				0,0,
				Viewport->SizeX - 32,Viewport->SizeY,
				0,0,
				0,0,
				0,
				DepthComplexityBlend,
				FColor(
					255,
					231 - (Stencil - 4) * 21,
					0
					)
				);

			RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				Viewport->SizeX - 32,Stencil * LegendHeight,
				Viewport->SizeX,(Stencil + 1) * LegendHeight,
				0,0,
				0,0,
				0.0f,
				DepthComplexityBlend,
				FColor(
					255,
					231 - (Stencil - 4) * 21,
					0
					)
				);
		}
	}
#if !U2_RETAIL
	UpdateVertexPools(Viewport);

	if ( Viewport->Canvas->pCanvasUtil ) 
        Viewport->Canvas->pCanvasUtil->Flush();
#endif

	RI->PopState();

	unguard;
}

//
//	FPlayerSceneNode::FPlayerSceneNode
//
#if U2_RETAIL
FPlayerSceneNode::FPlayerSceneNode(UViewport* InViewport,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FCameraSceneNode(InViewport,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#else
FPlayerSceneNode::FPlayerSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FCameraSceneNode(InViewport,InRenderTarget,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#endif
{
}

//
//	FPlayerSceneNode::Render
//
void FPlayerSceneNode::Render(FRenderInterface* RI)
{
	guard(FPlayerSceneNode::Render);
#if !U2_RETAIL
	APlayerController*	Controller = Viewport->Actor;
#endif

	// (Stock 0x103fd280.)
	RI->PushState();

	if(Viewport->Actor->RendMap == REN_DepthComplexity)
		RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Increment,DEPTH_COMPLEXITY_MASK(Viewport));

	// Clear the screen.
	if(!GIsEditor && Viewport->IsWire())
		RI->Clear();

	// Update the console.
	Viewport->Canvas->Update();

	if(Viewport->Console)
		Viewport->Console->PreRender(this);
#if !U2_RETAIL
    if ( Viewport->Canvas->pCanvasUtil ) 
        Viewport->Canvas->pCanvasUtil->Flush();
#endif

	// Fiddle with the projection matrix to produce a letterbox viewport.
	if( Viewport->bRenderCinematics )
	{
		RI->Clear( 1, FColor(0,0,0), 0, 0, 0, 0 );
		Viewport->ScaleY = Viewport->CinematicsRatio;
		UpdateMatrices();
		FLOAT SizeY	= Viewport->SizeY / Viewport->ScaleY;
		RI->SetViewport( 0, (Viewport->SizeY - SizeY ) / 2, Viewport->SizeX, SizeY );
	}
#if !U2_RETAIL
	INT	LastCameraEffect = 0;

	for(INT EffectIndex = Controller->CameraEffects.Num() - 1;EffectIndex >= 0;EffectIndex--)
	{
		Controller->CameraEffects(EffectIndex)->PreRender(Viewport,RI);
		LastCameraEffect = EffectIndex;

		if(Controller->CameraEffects(EffectIndex)->FinalEffect)
			break;
	}
#endif

	// Render the level.
	if( !Viewport->Console || Viewport->Console->GetDrawWorld() || Viewport->Precaching )
		FLevelSceneNode::Render(RI);
#if !U2_RETAIL
	if ( Viewport->Canvas->pCanvasUtil ) 
        Viewport->Canvas->pCanvasUtil->Flush();
#endif

	// Undo the letterbox viewport.
	if( Viewport->bRenderCinematics )
	{
		Viewport->ScaleY = 1;
		UpdateMatrices();
		RI->SetViewport( 0, 0, Viewport->SizeX, Viewport->SizeY );
	}

	// The player's overlays (first person weapon and so on), counted as UI time less what the call itself
	// counts into the counter at 0x13c.
#if U2_RETAIL
	if( !GIsEditor && (Viewport->Actor->ShowFlags & SHOW_Actors) )
#else
	for(INT EffectIndex = LastCameraEffect;EffectIndex < Controller->CameraEffects.Num();EffectIndex++)
#endif
	{
#if U2_RETAIL
		GUglyHackFlags |= 1;
		if( Viewport->Actor )
		{
			FStats*	Stats = GRetailStats;
			DWORD	Before = RETAIL_STAT(Stats,0x13c);
			DWORD	Cycles = 0;
			clock(Cycles);
			Viewport->Actor->eventRenderOverlays(Viewport->Canvas);
			unclock(Cycles);
			Stats = GRetailStats;
			Stats->UI_TotalCycles += Cycles - RETAIL_STAT(Stats,0x13c) + Before;
#else
		Controller->CameraEffects(EffectIndex)->PostRender(Viewport,RI);

		if(Controller->CameraEffects(EffectIndex)->FinalEffect)
			break;
#endif
		}
#if U2_RETAIL
		GUglyHackFlags &= ~1;
	}

	// Render the screen flash.
	FPlane	FlashScale = Viewport->GetOuterUClient()->ScreenFlashes ? Viewport->Actor->FlashScale : FVector(1.f,1.f,1.f),
			FlashFog   = Viewport->GetOuterUClient()->ScreenFlashes ? Viewport->Actor->FlashFog : FVector(0,0,0);

	FlashScale.X = Clamp( FlashScale.X, 0.f, 1.f );
	FlashFog.X   = Clamp( FlashFog.X  , 0.f, 1.f );
	FlashFog.Y   = Clamp( FlashFog.Y  , 0.f, 1.f );
	FlashFog.Z   = Clamp( FlashFog.Z  , 0.f, 1.f );

	if(FlashScale.X < 1.0f)
	{
		static FSolidColorTexture	WhiteTexture(FColor(255,255,255,255));

		DECLARE_STATIC_UOBJECT(
			UProxyBitmapMaterial,
			WhiteTextureMaterial,
			{
				WhiteTextureMaterial->SetTextureInterface(&WhiteTexture);
			}
			);

		DECLARE_STATIC_UOBJECT(
			UFinalBlend,
			ScreenFlashBlend,
			{
				ScreenFlashBlend->FrameBufferBlending = FB_AlphaBlend;
				ScreenFlashBlend->Material = WhiteTextureMaterial;
				ScreenFlashBlend->ZWrite = 0;
			}
			);

		FCanvasUtil(Viewport,RI).DrawTile(
			0,0,
			Viewport->SizeX,Viewport->SizeY,
			0,0,
			0,0,
			0,
			ScreenFlashBlend,
			FColor(
				FPlane(
					FlashFog.X,
					FlashFog.Y,
					FlashFog.Z,
					1.0f - FlashScale.X
					)
				)
			);
	}
#else
	RI->PixoSetHint( PIXOHINT_HUD );

	// Render the screen flash.

	// Render the HUD and first person weapon.
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_HUDPostRender));

		if ( Viewport->Actor->Pawn && Viewport->Actor->Pawn->Weapon )
			Viewport->Actor->Pawn->Weapon->eventRenderOverlays(Viewport->Canvas);

		if ( Viewport->Canvas->pCanvasUtil ) 
			Viewport->Canvas->pCanvasUtil->Flush();
#endif

	if( Viewport->Console )
		Viewport->Console->PostRender(this);

	// Render performance stats.
#if U2_RETAIL
	GRetailStats->Render( Viewport, Level->Engine );
	GRetailStats->Update( Level->Engine->bAccumulateStats );
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_HUDPostRender));

	// Render performance stats.
	clock(GStats.DWORDStats(GEngineStats.STATS_Stats_RenderCycles));
	GStats.Render( Viewport, Level->Engine );
	unclock(GStats.DWORDStats(GEngineStats.STATS_Stats_RenderCycles));
#endif

	// Use the stencil buffer to render depth complexity.
	if(Viewport->Actor->RendMap == REN_DepthComplexity)
	{
		DECLARE_STATIC_UOBJECT(
			UProxyBitmapMaterial,
			HackMaterial,
			{
				static FSolidColorTexture	WhiteTexture(FColor(255,255,255));
				HackMaterial->SetTextureInterface(&WhiteTexture);
			}
			);

		DECLARE_STATIC_UOBJECT(
			UFinalBlend,
			DepthComplexityBlend,
			{
				DepthComplexityBlend->ZTest = 0;
				DepthComplexityBlend->Material = HackMaterial;
			}
			);

		FLOAT	LegendHeight = Viewport->SizeY / 16.0f;

		for(DWORD Stencil = 0;Stencil < 4;Stencil++)
		{
			RI->SetStencilOp(CF_Equal,(Stencil + 1) | ~DEPTH_COMPLEXITY_MASK(Viewport),DEPTH_COMPLEXITY_MASK(Viewport),SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				0,0,
				Viewport->SizeX - 32,Viewport->SizeY,
				0,0,
				0,0,
				0,
				DepthComplexityBlend,
				FColor(
					Stencil * 64,
					255,
					0
					)
				);

			RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				Viewport->SizeX - 32,Stencil * LegendHeight,
				Viewport->SizeX,(Stencil + 1) * LegendHeight,
				0,0,
				0,0,
				0.0f,
				DepthComplexityBlend,
				FColor(
					Stencil * 64,
					255,
					0
					)
				);
		}

		for(DWORD Stencil = 4;Stencil < 16;Stencil++)
		{
			RI->SetStencilOp(CF_Equal,(Stencil + 1) | ~DEPTH_COMPLEXITY_MASK(Viewport),DEPTH_COMPLEXITY_MASK(Viewport),SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				0,0,
				Viewport->SizeX - 32,Viewport->SizeY,
				0,0,
				0,0,
				0,
				DepthComplexityBlend,
				FColor(
					255,
					231 - (Stencil - 4) * 21,
					0
					)
				);

			RI->SetStencilOp(CF_Always,0,0,SO_Keep,SO_Keep,SO_Keep,0);

#if U2_RETAIL
			FCanvasUtil(Viewport,RI).DrawTile(
#else
			FCanvasUtil(&Viewport->RenderTarget,RI).DrawTile(
#endif
				Viewport->SizeX - 32,Stencil * LegendHeight,
				Viewport->SizeX,(Stencil + 1) * LegendHeight,
				0,0,
				0,0,
				0.0f,
				DepthComplexityBlend,
				FColor(
					255,
					231 - (Stencil - 4) * 21,
					0
					)
				);
		}
	}
#if !U2_RETAIL
	UpdateVertexPools(Viewport);

	if ( Viewport->Canvas->pCanvasUtil ) 
        Viewport->Canvas->pCanvasUtil->Flush();
#endif



	RI->PopState();

	unguard;
}

//
//	FActorSceneNode::FActorSceneNode
//
#if U2_RETAIL
FActorSceneNode::FActorSceneNode(UViewport* InViewport,AActor* InActor,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FCameraSceneNode(InViewport,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#else
FActorSceneNode::FActorSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget,AActor* InActor,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FCameraSceneNode(InViewport,InRenderTarget,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#endif
{
	RenderActor = InActor;
}

//
//	FActorSceneNode::Render
//
#if !U2_RETAIL
// (CE Engine.dll 0x10493210)
#endif
void FActorSceneNode::Render(FRenderInterface* RI)
{
	guard(FActorSceneNode::Render);

	FMemMark	MemMark(GSceneMem);

	RI->PushState();
#if !U2_RETAIL
	if( Viewport->Actor->UseFixedVisibility )
		RI->SetTransform(TT_WorldToCamera,Viewport->Actor->RenderWorldToCamera);
	else
#endif

	// Set the view and projection matrices.
	RI->SetTransform(TT_WorldToCamera,WorldToCamera);
	RI->SetTransform(TT_CameraToScreen,CameraToScreen);

	// Cache actor rendering data.
	FDynamicActor*	DynamicActor = RenderActor->GetActorRenderData();

	// Find lights that affect this actor.
	TList<FDynamicLight*>*	ActorLights = NULL;

#if U2_RETAIL
	if(Viewport->IsLit() && !RenderActor->bUnlit)
#else
	if(Viewport->IsLit())
#endif
	{
		FDynamicLight*	Consider[256];
		INT				NumConsider = 0;

		for(INT LeafIndex = 0;LeafIndex < RenderActor->Leaves.Num();LeafIndex++)
		{
			FLeaf&	Leaf = Model->Leaves(RenderActor->Leaves(LeafIndex));

			if(Leaf.iPermeating != INDEX_NONE && NumConsider < 256)
				for(INT PermeatingIndex = Leaf.iPermeating;Model->Lights(PermeatingIndex);PermeatingIndex++)
				{
					AActor*			LightActor = Model->Lights(PermeatingIndex);
					FDynamicLight*	DynamicLight = LightActor->GetLightRenderData();

					// Cull lights.
					if(RenderActor->DrawType == DT_StaticMesh && RenderActor->bStatic && !RenderActor->bLightChanged && !(DynamicLight->Dynamic || DynamicLight->Changed))
						continue;

					if(DynamicLight->Actor->bSpecialLit != RenderActor->bSpecialLit)
						continue;

					FLOAT	DistanceSquared = (DynamicLight->Position - DynamicActor->BoundingSphere).SizeSquared();

					if(LightActor->LightEffect != LE_Sunlight && DistanceSquared > Square(DynamicLight->Radius + DynamicActor->BoundingSphere.W))
						continue;

					UBOOL	Exists = 0;

					for(INT ConsiderIndex = 0;ConsiderIndex < NumConsider;ConsiderIndex++)
						if(Consider[ConsiderIndex] == DynamicLight)
						{
							Exists = 1;
							break;
						}

					if(Exists)
						continue;

					Consider[NumConsider++] = DynamicLight;

					if(NumConsider >= 256)
						break;
				}
		}

		ActorLights = GetRelevantLights(this,DynamicActor,DynamicActor->BoundingSphere,Consider,NumConsider);
	}

	// Find dynamic projectors that affect this actor.
	TList<FProjectorRenderInfo*>*	ActorProjectors = NULL;

	if(RenderActor->bAcceptsProjectors)
	{
		for(INT ProjectorIndex = 0;ProjectorIndex < Level->DynamicProjectors.Num();ProjectorIndex++)
		{
			FProjectorRenderInfo*	ProjectorInfo = Level->DynamicProjectors(ProjectorIndex);

			if(!ProjectorInfo->Render(Level->GetLevelInfo()->TimeSeconds))
			{
				// Replace this projector with the last dynamic projector, and remove an item from the end of the array.
				Level->DynamicProjectors(ProjectorIndex--) = Level->DynamicProjectors(Level->DynamicProjectors.Num() - 1);
				Level->DynamicProjectors.Remove(Level->DynamicProjectors.Num() - 1);
				continue;
			}

			check(ProjectorInfo->Projector); // There should never be a dynamic projector without an attached actor!

			if(FilterProjector(ProjectorInfo->Projector))
			{
				if(!ProjectorInfo->Projector->bProjectActor && RenderActor->Mesh)
					continue;
#if !U2_RETAIL

				// Not on the projector owner's conglomerate.
				if(!ProjectorInfo->Projector->bProjectActor && RenderActor->ConglomerateID && ProjectorInfo->Projector->Owner && RenderActor->ConglomerateID == ProjectorInfo->Projector->Owner)
					continue;
#endif

				if(!ProjectorInfo->Projector->bProjectStaticMesh && RenderActor->StaticMesh)
					continue;

				UBOOL	Inside = 1;
				FVector	ActorCenter = DynamicActor->BoundingBox.GetCenter(),
						ActorExtent = DynamicActor->BoundingBox.GetExtent();

				for(INT PlaneIndex = 0;PlaneIndex < 6;PlaneIndex++)
				{
					FLOAT	PushOut = FBoxPushOut(ProjectorInfo->FrustumPlanes[PlaneIndex],ActorExtent),
							Dist = ProjectorInfo->FrustumPlanes[PlaneIndex].PlaneDot(ActorCenter);

					if(Dist < -PushOut)
					{
						Inside = 0;
						break;
					}
				}

				if(Inside)
					ActorProjectors = new(GSceneMem) TList<FProjectorRenderInfo*>(ProjectorInfo,ActorProjectors);
			}
		}
	}

	// Draw the actor.
	DynamicActor->Render(this,ActorLights,ActorProjectors,RI);

	RI->PopState();

	MemMark.Pop();

	unguard;
}

//
//	FSkySceneNode::FSkySceneNode
//
FSkySceneNode::FSkySceneNode(FLevelSceneNode* InParent,INT InViewZone) :
	FLevelSceneNode(
		InParent,
		InViewZone,
		FTranslationMatrix(-InParent->Level->GetZoneActor(InViewZone)->Location) *
			FInverseRotationMatrix(InParent->Level->GetZoneActor(InViewZone)->Rotation) *
			FTranslationMatrix(InParent->ViewOrigin)
		)
{
}

//
// MirrorMatrix
//
FMatrix MirrorMatrix(FPlane Plane)
{
	FVector	Origin = -2 * Plane * -Plane.W,
			X = FVector(1,0,0) - 2 * Plane * (FVector(1,0,0) | Plane),
			Y = FVector(0,1,0) - 2 * Plane * (FVector(0,1,0) | Plane),
			Z = FVector(0,0,1) - 2 * Plane * (FVector(0,0,1) | Plane);
	FMatrix	Mirrored(
				FPlane(	X.X,			Y.X,			Z.X,			0	),
				FPlane(	X.Y,			Y.Y,			Z.Y,			0	),
				FPlane(	X.Z,			Y.Z,			Z.Z,			0	),
				FPlane(	-Origin | X,	-Origin | Y,	-Origin | Z,	1	)
				);

	return Mirrored;
}

//
//	FMirrorSceneNode::FMirrorSceneNode
//
FMirrorSceneNode::FMirrorSceneNode(FLevelSceneNode* InParent,FPlane MirrorPlane,INT InViewZone,INT InMirrorSurface) :
	FLevelSceneNode(
		InParent,
		InViewZone,
		MirrorMatrix(
			MirrorPlane
			)
		)
{
	MirrorSurface = InMirrorSurface;
}

//
//  FWarpZoneSceneNode::FWarpZoneSceneNode
//
FWarpZoneSceneNode::FWarpZoneSceneNode(FLevelSceneNode* InParent,AWarpZoneInfo* WarpZone) :
	FLevelSceneNode(
		InParent,
		WarpZone->OtherSideActor->Region.ZoneNumber,
		WarpZone->OtherSideActor->WarpCoords.Matrix() * WarpZone->WarpCoords.Transpose().Matrix()
		)
{
	InvisibleZone = ViewZone;
}

//
//  Globals.
//
FSceneMemStack	GSceneMem;

//
//  FSceneMemStack::FSceneMemStack
//
FSceneMemStack::FSceneMemStack()
{
	Init(32768);
}

//
//  FSceneMemStack::~FSceneMemStack
//
FSceneMemStack::~FSceneMemStack()
{
	Exit();
}

