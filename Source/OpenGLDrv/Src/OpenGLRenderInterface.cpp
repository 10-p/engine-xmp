/*=============================================================================
	OpenGLRenderInterface.cpp: Unreal OpenGL support.
	Copyright 2002 Epic Games, Inc. All Rights Reserved.
	
	Revision history:
	* Created by Daniel Vogel

=============================================================================*/

#include "OpenGLDrv.h"


//
//	FOpenGLRenderInterface::FOpenGLRenderInterface
//
FOpenGLRenderInterface::FOpenGLRenderInterface(UOpenGLRenderDevice* InRenDev)
{
	guard(FOpenGLRenderInterface::FOpenGLRenderInterface);
	
	RenDev			= InRenDev;
	Viewport		= NULL;
	PrecacheMode	= PRECACHE_All;

	LightsDirty		= 0;
	MatricesDirty	= 0;
	ArraysDirty		= 0;

	SavedStateIndex	= 0;
	CurrentState	= &SavedStates[SavedStateIndex];

#if U2_RETAIL
	GolemDebugCalls	= 0;
#endif

	unguard;
}


//
//	FOpenGLRenderInterface::PushState
//
void FOpenGLRenderInterface::PushState()
{
	guard(FOpenGLRenderInterface::PushState);
	
	// Push matrices and assorted state.
	check(SavedStateIndex+1 < MAX_STATESTACKDEPTH);

	CurrentState = &SavedStates[SavedStateIndex+1];
	appMemcpy( CurrentState, &SavedStates[SavedStateIndex], sizeof(FOpenGLSavedState) );
	SavedStateIndex++;

	for(INT PassIndex = 0;PassIndex < CurrentState->NumMaterialPasses;PassIndex++)
		CurrentState->MaterialPasses[PassIndex]->NumRefs++;

	unguard;
}


//
//	FOpenGLRenderInterface::PopState
//
void FOpenGLRenderInterface::PopState()
{
	guard(FOpenGLRenderInterface::PopState);

	// Pop a saved state off the saved state stack.
	if( SavedStateIndex == 0 )
		appErrorf(TEXT("PopState stack underflow"));

	FOpenGLSavedState&	OldState	= SavedStates[SavedStateIndex--];
	CurrentState					= &SavedStates[SavedStateIndex];

	// Apply the restored state.
	if (RenDev->SUPPORTS_GL_EXT_framebuffer_object)
	{
		if( OldState.RenderTargetSurface != CurrentState->RenderTargetSurface ||
			OldState.DepthStencilSurface != CurrentState->DepthStencilSurface)
		{
			RenDev->glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, CurrentState->RenderTargetSurface);
		}
	}

	// Set popped state.
	SetTransform( TT_LocalToWorld  , CurrentState->LocalToWorld   );
	SetTransform( TT_WorldToCamera , CurrentState->WorldToCamera  );
	SetTransform( TT_CameraToScreen, CurrentState->CameraToScreen );

	// Set changed state.
	if( OldState.ZBias != CurrentState->ZBias )
	{
		if( RenDev->IsR100 && CurrentState->ZBias )
			RenDev->glPolygonOffset( -1 * CurrentState->ZBias, -255.f );
		else
			RenDev->glPolygonOffset( -1 * CurrentState->ZBias, -1 * CurrentState->ZBias );
	}

	if( OldState.CullMode != CurrentState->CullMode )
		SetCullMode( CurrentState->CullMode );

	if(
		OldState.ViewportX != CurrentState->ViewportX
	||  OldState.ViewportY != CurrentState->ViewportY
	||  OldState.ViewportWidth  != CurrentState->ViewportWidth
	||  OldState.ViewportHeight != CurrentState->ViewportHeight
	)
		SetViewport( CurrentState->ViewportX, CurrentState->ViewportY, CurrentState->ViewportWidth, CurrentState->ViewportHeight );

	if( 		
		OldState.DistanceFogColor	!= CurrentState->DistanceFogColor
	||	OldState.DistanceFogEnabled != CurrentState->DistanceFogEnabled
	||	OldState.DistanceFogStart	!= CurrentState->DistanceFogStart
	||	OldState.DistanceFogEnd		!= CurrentState->DistanceFogEnd
	)
		SetDistanceFog( CurrentState->DistanceFogEnabled, CurrentState->DistanceFogStart, CurrentState->DistanceFogEnd, CurrentState->DistanceFogColor );

	if( OldState.AlphaRef != CurrentState->AlphaRef )
		RenDev->glAlphaFunc( GL_GREATER, CurrentState->AlphaRef / 255.f );
	
	if( OldState.AlphaTest != CurrentState->AlphaTest )
	{
		if( CurrentState->AlphaTest )
			RenDev->glEnable( GL_ALPHA_TEST );
		else
			RenDev->glDisable( GL_ALPHA_TEST );
	}

	if( OldState.ZTest != CurrentState->ZTest )
		RenDev->glDepthFunc( CurrentState->ZTest ? GL_LEQUAL : GL_ALWAYS );

	if( OldState.ZWrite != CurrentState->ZWrite )
		RenDev->glDepthMask( CurrentState->ZWrite ? GL_TRUE : GL_FALSE );

	// Restore material state.
	for(INT PassIndex = 0;OldState.MaterialPasses[PassIndex];PassIndex++)
	{
		if(--OldState.MaterialPasses[PassIndex]->NumRefs == 0)
			MaterialStatePool.FreeState(OldState.MaterialPasses[PassIndex]);
		OldState.MaterialPasses[PassIndex] = NULL;
	}

	CurrentState->CurrentMaterialState	= NULL;
	LightsDirty							= 1;

	unguard;
}


//
//	FOpenGLRenderInterface::SetRenderTarget
//
UBOOL FOpenGLRenderInterface::SetRenderTarget(FRenderTarget* RenderTarget)
{
	guard(FOpenGLRenderInterface::SetRenderTarget);

	// If we don't have EXT_framebuffer_object, we'll "succeed" and just not render.
	if (!RenDev->SUPPORTS_GL_EXT_framebuffer_object)
	{
		CurrentState->OtherRenderTarget = 1;
		return 1;
	}

	QWORD			CacheId = RenderTarget->GetCacheId();
	FOpenGLTexture*	OpenGLTexture = (FOpenGLTexture*) RenDev->GetCachedResource(CacheId);

	if(!OpenGLTexture)
		OpenGLTexture = new(TEXT("FOpenGLTexture")) FOpenGLTexture(RenDev,CacheId);

	if(OpenGLTexture->CachedRevision != RenderTarget->GetRevision())
		OpenGLTexture->Cache(RenderTarget);

	if( !OpenGLTexture->RenderTargetSurface )
		return 0;

	if( !OpenGLTexture->DepthStencilSurface )
		return 0;

	if(   CurrentState->RenderTargetSurface != OpenGLTexture->RenderTargetSurface
	     || CurrentState->DepthStencilSurface != OpenGLTexture->DepthStencilSurface
	)
	{
		RenDev->glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, OpenGLTexture->RenderTargetSurface);
		CurrentState->OtherRenderTarget = 1;
		CurrentState->RenderTargetSurface = OpenGLTexture->RenderTargetSurface;
		CurrentState->DepthStencilSurface = OpenGLTexture->DepthStencilSurface;
		CurrentState->ViewportX = 0;
		CurrentState->ViewportY = 0;
		CurrentState->ViewportWidth = OpenGLTexture->CachedWidth;
		CurrentState->ViewportHeight = OpenGLTexture->CachedHeight;
		CurrentState->RenderTargetHeight = OpenGLTexture->CachedHeight;
		RenDev->glViewport( 0, 0, OpenGLTexture->CachedWidth, OpenGLTexture->CachedHeight );
		RenDev->glScissor( 0, 0, OpenGLTexture->CachedWidth, OpenGLTexture->CachedHeight );
	}

	return 1;

	unguard;
}


//
//	FOpenGLRenderInterface::SetViewport
//
void FOpenGLRenderInterface::SetViewport(INT X,INT Y,INT Width,INT Height)
{
	guard(FOpenGLRenderInterface::SetViewport);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if( RenDev->LockedViewport )
	{
		// GL's window coordinates count from the bottom of the surface drawn to: the render target's, else the
		// frame's (not the viewport's SizeY, which a shadow's render changes to the target's size meanwhile).
		INT SurfaceHeight = CurrentState->OtherRenderTarget ? CurrentState->RenderTargetHeight : RenDev->LockedHeight;
		RenDev->glViewport( X, SurfaceHeight - Y - Height, Width, Height );
		RenDev->glScissor( X, SurfaceHeight - Y - Height, Width, Height );
	}
	else
	{
		RenDev->glViewport( X, Y, Width, Height );
		RenDev->glScissor( X, Y, Width, Height );
	}

	CurrentState->ViewportX = X;
	CurrentState->ViewportY = Y;
	CurrentState->ViewportWidth	= Width;
	CurrentState->ViewportHeight = Height;

	unguard;
}


//
//	FOpenGLRenderInterface::Clear
//
void FOpenGLRenderInterface::Clear(UBOOL UseColor,FColor Color,UBOOL UseDepth,FLOAT Depth,UBOOL UseStencil,DWORD Stencil)
{
	guard(FOpenGLRenderInterface::Clear);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	DWORD ClearFlags = 0;

	if( UseColor )
	{
		RenDev->glClearColor( Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, Color.A / 255.f );
		ClearFlags |= GL_COLOR_BUFFER_BIT;
	}

	if( UseDepth )
	{
		RenDev->glClearDepth( Depth );
		ClearFlags |= GL_DEPTH_BUFFER_BIT;
	}

	if( UseStencil && (RenDev->UseStencil || GIsEditor) )
	{
		RenDev->glClearStencil( Stencil );
		ClearFlags |= GL_STENCIL_BUFFER_BIT;
	}

	// GL clears depth only while depth writes are on, D3D's Clear whatever the material's ZWrite: a shadow's render
	// follows the last shadow's blur, which writes no depth, and would test against that shadow's depth.
	if( (ClearFlags & GL_DEPTH_BUFFER_BIT) && !CurrentState->ZWrite )
		RenDev->glDepthMask( GL_TRUE );

	RenDev->glClear( ClearFlags );

	if( (ClearFlags & GL_DEPTH_BUFFER_BIT) && !CurrentState->ZWrite )
		RenDev->glDepthMask( GL_FALSE );

	unguard;
}


//
//	FOpenGLRenderInterface::PushHit
//
void FOpenGLRenderInterface::PushHit(const BYTE* Data,INT Count)
{
	guard(FOpenGLRenderInterface::PushHit);
	unguard;
}


//
//	FOpenGLRenderInterface::PopHit
//
void FOpenGLRenderInterface::PopHit(INT Count,UBOOL Force)
{
	guard(FOpenGLRenderInterface::PopHit);
	unguard;
}


//
//	FOpenGLRenderInterface::SetCullMode
//
void FOpenGLRenderInterface::SetCullMode(ECullMode CullMode)
{
	guard(FOpenGLRenderInterface::SetCullMode);

	CurrentState->CullMode = CullMode;
	ApplyCullMode( CullMode );

	unguard;
}

//
//	FOpenGLRenderInterface::ApplyCullMode: culling in OpenGL only.
//
void FOpenGLRenderInterface::ApplyCullMode(ECullMode CullMode)
{
	switch( CullMode )
	{
	case CM_CW:
		RenDev->glEnable( GL_CULL_FACE );
		RenDev->glCullFace( GL_BACK );
		break;
	case CM_CCW:
		RenDev->glEnable( GL_CULL_FACE );
		RenDev->glCullFace( GL_FRONT );
		break;
	case CM_None:
		RenDev->glDisable( GL_CULL_FACE );
		break;
	}
}


//
//	FOpenGLRenderInterface::SetAmbientLight
//
void FOpenGLRenderInterface::SetAmbientLight(FColor Color)
{
	guard(FOpenGLRenderInterface::SetAmbientLight);
	CurrentState->AmbientLightColor = Color;
	LightsDirty						= 1;
	unguard;
}


//
//	FOpenGLRenderInterface::EnableLighting
//
void FOpenGLRenderInterface::EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* LightmapTexture, UBOOL LightingOnly, FSphere LitSphere )
{
	guard(FOpenGLRenderInterface::EnableLighting);
	
	FOpenGLTexture* Lightmap = NULL;
	if( LightmapTexture )
		Lightmap = CacheTexture( LightmapTexture );

	CurrentState->Lightmap				= Lightmap;		
	CurrentState->LightingOnly			= LightingOnly;

	CurrentState->UseDynamicLighting	= UseDynamic;
	CurrentState->UseStaticLighting		= UseStatic;

#if U2_RETAIL
	// (stock D3DDrv 0x100126a0: no doubling for the lighting-only view)
	CurrentState->LightingModulate2X	= Modulate2X && !LightingOnly;
#else
	CurrentState->LightingModulate2X	= Modulate2X;
#endif
	CurrentState->LitSphere				= LitSphere;

	LightsDirty							= 1;

	unguard;
}


//
//	UnrealAttenuation
//
static FLOAT UnrealAttenuation(FLOAT Distance,FLOAT Radius)
{
	if(Distance <= Radius)
	{
		FLOAT	A = Distance / Radius,					// Unreal's lighting model.
				B = (2 * A * A * A - 3 * A * A + 1);

#if U2_RETAIL
		// The stock retail D3DDrv's scale (0x10010800): the attenuation SetLight fits from it is half, a light twice as
		// bright.
		return B / A * A * 4.0f;
#else
		return B / A * A * 2.0f;
#endif
	}
	else
		return 0.0f;
}

#if U2_RETAIL
//
//	D3DSpotExponent
//	The GL spot exponent whose cone, cut off at the outer angle, gives as much light as Direct3D's spot with the same
//	outer cone, that inner cone and falloff 1 (factor 1 inside the inner cone, falling linearly in the cosine to 0 at
//	the outer one). Both are integrated over the cone's solid angle: GL's cosine power gives (1 - CosOuter^(e+1)) / (e+1).
//
static FLOAT D3DSpotExponent( FLOAT CosOuter, FLOAT CosInner )
{
	DOUBLE	Target	= (1.0 - CosInner) + (CosInner - CosOuter) * 0.5,
			Low		= 0.0,
			High	= 128.0;	// (GL's largest spot exponent)
	if( Target <= 0.0 || CosOuter >= 1.0f )
		return 0.0f;
	for( INT Step=0; Step<40; Step++ )
	{
		DOUBLE	Exponent	= (Low + High) * 0.5,
				Light		= (1.0 - appPow( CosOuter, Exponent + 1.0 )) / (Exponent + 1.0);
		if( Light > Target )
			Low = Exponent;
		else
			High = Exponent;
	}
	return (FLOAT)((Low + High) * 0.5);
}
#endif

//
//	FOpenGLRenderInterface::SetLight
//
void FOpenGLRenderInterface::SetLight(INT LightIndex,FDynamicLight* Light,FLOAT Scale)
{
	guard(FOpenGLRenderInterface::SetLight);

	if( LightIndex < 8 )
	{
		if(Light)
		{
			CurrentState->Lights[LightIndex].Enabled		= 1;
			CurrentState->Lights[LightIndex].UseDirection	= 0;

#if !U2_RETAIL
			// Half the light under 2x lighting, as XMP's D3DDrv (FD3DRenderInterface::SetLight). The retail driver
			// halves every dynamic light through the device material's diffuse 0.5 instead (SetRes).
			if( CurrentState->LightingModulate2X )
				Scale *= 0.5f;
#endif

			FPlane Diffuse = FPlane
			(
				Light->Color.X * Light->Alpha * Scale,
				Light->Color.Y * Light->Alpha * Scale,
				Light->Color.Z * Light->Alpha * Scale,
				1.0f
			);

			if(Light->Actor && Light->Actor->LightEffect == LE_Sunlight) // gam
			{
#if U2_RETAIL
				// The stock retail D3DDrv's factor (SetLight 0x100127c0: 3.5, under the material's diffuse 0.5), and
				// the diffuse alpha it leaves 0.
				Diffuse.X *= 3.5f; Diffuse.Y *= 3.5f; Diffuse.Z *= 3.5f; Diffuse.W = 0.0f;
#else
				// D3DDrv's factor (the UT2004 OpenGL driver has 2.25 here, and 1.25 on the other lights).
				Diffuse.X *= 1.75f; Diffuse.Y *= 1.75f; Diffuse.Z *= 1.75f;
#endif

				CurrentState->Lights[LightIndex].Position = -Light->Direction;

				CurrentState->Lights[LightIndex].SpotCutoff				= 180.f;
				CurrentState->Lights[LightIndex].SpotExponent			= 0.f;

				CurrentState->Lights[LightIndex].ConstantAttenuation	= 1.0f;
				CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				CurrentState->Lights[LightIndex].QuadraticAttenuation	= 0.0f;

				CurrentState->Lights[LightIndex].Diffuse				= Diffuse;
			}
			else if(Light->Actor && Light->Actor->LightEffect == LE_QuadraticNonIncidence || CurrentState->LitSphere.W == -1.0f ) // sjs
			{
				CurrentState->Lights[LightIndex].Position				= Light->Position;
				CurrentState->Lights[LightIndex].Position.W				= 1.0f;

				CurrentState->Lights[LightIndex].SpotCutoff				= 180.f;
				CurrentState->Lights[LightIndex].SpotExponent			= 0.f;

				CurrentState->Lights[LightIndex].ConstantAttenuation	= 0.0f;
				CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				CurrentState->Lights[LightIndex].QuadraticAttenuation	= 8.0f / Square(Light->Radius);

				CurrentState->Lights[LightIndex].Diffuse				= Diffuse;
			}
			else
			{

				CurrentState->Lights[LightIndex].Position				= Light->Position;
				CurrentState->Lights[LightIndex].Position.W				= 1.0f;
		
				if(Light->Actor && ( Light->Actor->LightEffect == LE_StaticSpot || Light->Actor->LightEffect == LE_Spotlight) ) // gam
				{
					CurrentState->Lights[LightIndex].UseDirection		= 1;
#if U2_RETAIL
					// The stock retail D3DDrv's spot light (SetLight 0x100127c0): it shines along the light's direction,
					// its outer cone is 1.15 acos((1 - LightCone/256)^2) wide, its inner cone a twentieth of that, with a
					// linear falloff between them. GL has one cone and a cosine power: the cutoff is the outer half-angle
					// and the power gives the cone the same total light (D3DSpotExponent).
					CurrentState->Lights[LightIndex].Direction			= Light->Direction;
					FLOAT	Phi		= appAcos( Square(1.0f - Light->Actor->LightCone / 256.0f) ) * 1.15f,
							Theta	= Phi * 0.05f;
					CurrentState->Lights[LightIndex].SpotCutoff			= Phi * 0.5f * 180.0f / PI;
					CurrentState->Lights[LightIndex].SpotExponent		= D3DSpotExponent( appCos(Phi * 0.5f), appCos(Theta * 0.5f) );
#else
					CurrentState->Lights[LightIndex].Direction			= -Light->Direction;
			
					CurrentState->Lights[LightIndex].SpotCutoff			= Light->Actor->LightCone / 256.0f * 90.f;
					CurrentState->Lights[LightIndex].SpotExponent		= 2.f;
#endif
				}
				else
				{
					CurrentState->Lights[LightIndex].SpotCutoff			= 180.f;
					CurrentState->Lights[LightIndex].SpotExponent		= 0.f;
				}

				// Attempt to approximate Unreal's light attenuation using the provided attenuation factors.
				// This is REALLY limited by OpenGL & D3D forcing positive attenuation factors. :(
				FLOAT		CenterDistance = Max(0.1f,(CurrentState->LitSphere - Light->Position).Size()),
							MaxDistance = Clamp(CenterDistance + CurrentState->LitSphere.W,Light->Radius * 0.05f,Light->Radius * 0.9f),
							MinDistance = Clamp(CenterDistance - CurrentState->LitSphere.W,Light->Radius * 0.1f,Light->Radius * 0.95f),
							MinAttenuation = 1.0f / UnrealAttenuation(MinDistance,Light->Radius),
							MaxAttenuation = 1.0f / UnrealAttenuation(MaxDistance,Light->Radius);

				if( Abs(MinAttenuation - MaxAttenuation) < SMALL_NUMBER )
				{
					CurrentState->Lights[LightIndex].ConstantAttenuation	= MinAttenuation;
					CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				}
				else
				{
					FLOAT ConstantAttenuation = Max(0.01f,MinAttenuation - (MaxAttenuation - MinAttenuation) / (MaxDistance - MinDistance) * MinDistance);
					CurrentState->Lights[LightIndex].ConstantAttenuation	= ConstantAttenuation;
					CurrentState->Lights[LightIndex].LinearAttenuation		= Max(0.0f,(MinAttenuation - ConstantAttenuation) / MinDistance);
				}

				CurrentState->Lights[LightIndex].QuadraticAttenuation = 0.f;

				CurrentState->Lights[LightIndex].Diffuse = Diffuse;
			}
		}
		else
			CurrentState->Lights[LightIndex].Enabled = 0;
	}

	LightsDirty = 1;

	unguard;
}
 

//
// FOpenGLRenderInterface::SetNPatchTesselation
//
#if !U2_RETAIL
void FOpenGLRenderInterface::SetNPatchTesselation( FLOAT Tesselation )
{
	guard(FOpenGLRenderInterface::SetNPatchTesselation);
	unguard;
}
#endif


//
//	FOpenGLRenderInterface::SetDistanceFog
//
void FOpenGLRenderInterface::SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color)
{
	guard(FOpenGLRenderInterface::SetDistanceFog);

	// Workaround for certain ATI drivers that don't handle fogstart == fogend correctly.
	if( Abs(FogStart - FogEnd) < 1.f )
		FogStart = Max( 0.f, FogEnd - 1.f );

	if( Enable )
	{
		FPlane FogColor = Color.Plane();

		RenDev->glEnable( GL_FOG );
		RenDev->glFogf(	GL_FOG_START, FogStart );
		RenDev->glFogf( GL_FOG_END, FogEnd );
		RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
	}
	else
		RenDev->glDisable( GL_FOG );

	CurrentState->DistanceFogEnabled	= Enable;
	CurrentState->DistanceFogColor		= Color;
	CurrentState->DistanceFogStart		= FogStart;
	CurrentState->DistanceFogEnd		= FogEnd;

	unguard;
}


//
//	FOpenGLRenderInterface::SetGlobalColor
//
void FOpenGLRenderInterface::SetGlobalColor(FColor Color)
{
	guard(FOpenGLRenderInterface::SetGlobalColor);

	CurrentState->MaterialPasses[CurrentState->NumMaterialPasses-1]->TFactorColor = Color;
	
	FPlane TFactorColor = Color.Plane();
	for( INT i=0; i<CurrentState->MaterialPasses[CurrentState->NumMaterialPasses-1]->StagesUsed; i++ )
	{
		RenDev->glActiveTextureARB( GL_TEXTURE0 + i );
		RenDev->glTexEnvfv( GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, (GLfloat*) &TFactorColor );
	}

	unguard;
}


//
//	FOpenGLRenderInterface::SetTransform
//
void FOpenGLRenderInterface::SetTransform(ETransformType Type,FMatrix Matrix)
{
	guard(FOpenGLRenderInterface::SetTransform);

	switch( Type )
	{
	case TT_LocalToWorld:
		CurrentState->LocalToWorld	 = Matrix;
		MatricesDirty				|= MATRIX_Modelview;
		break;
	case TT_WorldToCamera:
		CurrentState->WorldToCamera	 = Matrix;
		MatricesDirty				|= MATRIX_Modelview;
		if( CurrentState->UseDynamicLighting )
			LightsDirty				 = 1;
		break;
	case TT_CameraToScreen:
		CurrentState->CameraToScreen = Matrix;
		MatricesDirty				|= MATRIX_Projection;
		break;
	}
	unguard;
}


//
//	FOpenGLRenderInterface::SetTexture
//
void FOpenGLRenderInterface::SetTexture( FOpenGLTexture* Texture )
{
	guard(FOpenGLRenderInterface::SetTexture);

	if( Texture )
	{
		if( Texture->IsCubemap )
			RenDev->glBindTexture( GL_TEXTURE_CUBE_MAP, Texture->TextureID );
		else
			RenDev->glBindTexture( GL_TEXTURE_2D, Texture->TextureID );
	}
	else
	{
		RenDev->glBindTexture( GL_TEXTURE_2D, RenDev->NullTextureID );
	}

	unguard;
}


//
//	FOpenGLRenderInterface::SetMaterialBlending
//

#define COMMIT_TEXTURE_ENV( A, B )								\
	if( RenDev->HardwareState[s].A != Stage.A )				\
	{															\
		RenDev->HardwareState[s].A = Stage.A;				\
		RenDev->glTexEnvi( GL_TEXTURE_ENV, B, Stage.A );	\
	}

void FOpenGLRenderInterface::SetMaterialBlending( FOpenGLMaterialState* NewMaterialState )
{
	SetMaterialBlending( NewMaterialState, CurrentState->CullMode );
}

void FOpenGLRenderInterface::SetMaterialBlending( FOpenGLMaterialState* NewMaterialState, ECullMode PassCullMode )
{
	guard(FOpenGLRenderInterface::SetMaterialBlending);

	if(CurrentState->CurrentMaterialState == NewMaterialState)
		return;

	if(NewMaterialState->PixelShader != PS_None)
		RenDev->SetPixelShader( RenDev->GetPixelShader(NewMaterialState->PixelShader)->Handle );
	else
		RenDev->SetPixelShader( 0 );

	// Fillmode
	switch(NewMaterialState->FillMode)
	{
	case FM_Wireframe:
	case FM_Solid:
		RenDev->glPolygonMode( GL_FRONT_AND_BACK, FM_Wireframe ? GL_LINE : GL_FILL );
		//!!RenDev->DeferredState.SetTextureStageState( 0, TSS_COLOROP, D3DTOP_MODULATE );
		break;
	case FM_FlatShaded:
		check(0);
		//!!RenDev->DeferredState.SetTextureStageState( 0, TSS_COLOROP, D3DTOP_SELECTARG2 );
		//!!RenDev->DeferredState.SetRenderState( RS_FILLMODE, D3DFILL_SOLID );
		break;
	}

	// Alpha test.
	RenDev->glAlphaFunc( GL_GREATER, NewMaterialState->AlphaRef / 255.f );
	if( NewMaterialState->AlphaTest )
		RenDev->glEnable( GL_ALPHA_TEST );
	else
		RenDev->glDisable( GL_ALPHA_TEST );

	// Depth buffer.
	RenDev->glDepthFunc( NewMaterialState->ZTest ? GL_LEQUAL : GL_ALWAYS );
	RenDev->glDepthMask( NewMaterialState->ZWrite ? GL_TRUE : GL_FALSE );

	// For push/pop state.
	CurrentState->ZWrite	= NewMaterialState->ZWrite;
	CurrentState->ZTest		= NewMaterialState->ZTest;
	CurrentState->AlphaRef	= NewMaterialState->AlphaRef;
	CurrentState->AlphaTest	= NewMaterialState->AlphaTest;

	// Culling for this pass only, as D3DDrv's SetMaterialBlending (UT2003, stock retail 0x10010010) sets the render
	// state: calling SetCullMode here left a two-sided pass's CM_None in CurrentState->CullMode for every later draw.
	ApplyCullMode( NewMaterialState->TwoSided ? CM_None : PassCullMode );

	// Source/destination blending
	RenDev->glBlendFunc( NewMaterialState->SrcBlend, NewMaterialState->DestBlend );

	// Avoid redundant calls into driver.
	RenDev->glMatrixMode( GL_TEXTURE );
	FPlane TFactorColor	= NewMaterialState->TFactorColor.Plane();

	// Texture stages and blending
	for( INT s=0;s<NewMaterialState->StagesUsed;s++ )
	{
		FOpenGLMaterialStateStage& Stage = NewMaterialState->Stages[s];

		// Enable stage.	
		RenDev->glActiveTextureARB( GL_TEXTURE0 + s );
		RenDev->glEnable( GL_TEXTURE_2D );
		if( Stage.Texture && Stage.Texture->IsCubemap )
			RenDev->glEnable( GL_TEXTURE_CUBE_MAP );	
		else
			RenDev->glDisable( GL_TEXTURE_CUBE_MAP );	


		// Texture factor
		RenDev->glTexEnvfv( GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, (GLfloat*) &TFactorColor );

		SetTexture( Stage.Texture );
		
		// Set texture clamping.
		if( Stage.Texture && (Stage.Texture->IsCubemap || Stage.Texture->WasCubemap) )
		{
			RenDev->glTexParameteri( GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			RenDev->glTexParameteri( GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
			RenDev->glTexParameteri( GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE );
		}
		else
		{
			RenDev->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, Stage.TextureAddressU );
			RenDev->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, Stage.TextureAddressV );
			RenDev->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_R, Stage.TextureAddressW );
		}

		// Part of OpenGL 1.4 but we only require 1.3.
		if( RenDev->SUPPORTS_GL_EXT_texture_lod_bias && RenDev->HardwareState[s].TextureMipLODBias != Stage.TextureMipLODBias )
		{
       		RenDev->glTexEnvf( GL_TEXTURE_FILTER_CONTROL_EXT, GL_TEXTURE_LOD_BIAS_EXT, Stage.TextureMipLODBias );
			RenDev->HardwareState[s].TextureMipLODBias = Stage.TextureMipLODBias;
		}

		// Combine4 blending.
		if( RenDev->SUPPORTS_GL_NV_texture_env_combine4 && !RenDev->SUPPORTS_GL_ATI_texture_env_combine3 )
		{
			if( Stage.UseNVCombine4 )
			{			
				if( !RenDev->HardwareState[s].UseNVCombine4 )
				{
					RenDev->glTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE4_NV );
					RenDev->HardwareState[s].UseNVCombine4 = 1;
				}
			}
			else if( RenDev->HardwareState[s].UseNVCombine4 )
			{
				RenDev->glTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE_ARB );
				RenDev->HardwareState[s].UseNVCombine4 = 0;
			}
		}

		// Set blend stage state.
		COMMIT_TEXTURE_ENV( ColorOp		, GL_COMBINE_RGB	);
		COMMIT_TEXTURE_ENV( AlphaOp		, GL_COMBINE_ALPHA	);
		COMMIT_TEXTURE_ENV( ColorScale	, GL_RGB_SCALE		);
		COMMIT_TEXTURE_ENV( AlphaScale	, GL_ALPHA_SCALE	);
		COMMIT_TEXTURE_ENV( ColorArg1	, GL_SOURCE0_RGB	);
		COMMIT_TEXTURE_ENV( ColorArg2	, GL_SOURCE1_RGB	);
		COMMIT_TEXTURE_ENV( ColorArg0	, GL_SOURCE2_RGB	);
		COMMIT_TEXTURE_ENV( AlphaArg1	, GL_SOURCE0_ALPHA	);
		COMMIT_TEXTURE_ENV( AlphaArg2	, GL_SOURCE1_ALPHA	);
		COMMIT_TEXTURE_ENV( AlphaArg0	, GL_SOURCE2_ALPHA	);
		COMMIT_TEXTURE_ENV( ColorMod1	, GL_OPERAND0_RGB	);
		COMMIT_TEXTURE_ENV( ColorMod2	, GL_OPERAND1_RGB	);
		COMMIT_TEXTURE_ENV( ColorMod0	, GL_OPERAND2_RGB	);
		COMMIT_TEXTURE_ENV( AlphaMod1	, GL_OPERAND0_ALPHA	);
		COMMIT_TEXTURE_ENV( AlphaMod2	, GL_OPERAND1_ALPHA	);
		COMMIT_TEXTURE_ENV( AlphaMod0	, GL_OPERAND2_ALPHA	);

		// Figure out how many coords to automatically generate.
		INT TexCoordCount;
		switch( Stage.TexCoordCount )
		{
		case TCN_2DCoords:
			TexCoordCount = 2;
			break;
		case TCN_3DCoords:
			TexCoordCount = 3;
			break;
		case TCN_4DCoords:
			TexCoordCount = 4;
		default:
			TexCoordCount = 0;
		}

		// Handle texgen.
		FLOAT		TexFPlaneFloat[4];
		FPlane&		TexFPlane = *((FPlane*) &TexFPlaneFloat);
		UBOOL		Transpose = 0;
		GLenum		TexGenGLMode = 0;

		switch( Stage.TexGenMode )
		{
		case TCS_WorldCoords:
			{
				TexGenGLMode = GL_OBJECT_LINEAR;
				for( INT i=0; i<TexCoordCount; i++ )
				{
					appMemzero( TexFPlaneFloat, sizeof(TexFPlaneFloat) );
					TexFPlaneFloat[i] = 1.0f;
					
					CurrentState->LocalToWorld.TransformFPlane( TexFPlane );

					RenDev->glTexGeni( GL_S + i, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR );
					RenDev->glTexGenfv( GL_S + i, GL_OBJECT_PLANE, (GLfloat*) &TexFPlane );
					RenDev->glEnable( GL_TEXTURE_GEN_S + i);
				}

				Stage.TextureTransformsEnabled = Stage.UseTexGenMatrix;

				break;
			}
		case TCS_WorldEnvMapCoords:
			{
				TexGenGLMode = GL_REFLECTION_MAP;
				for( INT i=0; i<TexCoordCount; i++ )
				{
					RenDev->glTexGeni( GL_S + i, GL_TEXTURE_GEN_MODE, GL_REFLECTION_MAP );
					RenDev->glEnable( GL_TEXTURE_GEN_S + i);
				}

				if( Stage.UseTexGenMatrix )
					Stage.TextureTransformMatrix = CurrentState->WorldToCamera * Stage.TextureTransformMatrix;
				else
					Stage.TextureTransformMatrix = CurrentState->WorldToCamera;

				Transpose						= 1;
				Stage.TextureTransformsEnabled	= 1;

				break;
			}
		case TCS_CameraCoords:
			{
				FMatrix LocalToCamera = CurrentState->LocalToWorld * CurrentState->WorldToCamera;
				TexGenGLMode = GL_OBJECT_LINEAR;
		
				for( INT i=0; i<TexCoordCount; i++ )
				{
					appMemzero( TexFPlaneFloat, sizeof(TexFPlaneFloat) );
					TexFPlaneFloat[i] = 1.0f;

					LocalToCamera.TransformFPlane( TexFPlane );
			
					RenDev->glTexGeni( GL_S + i, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR );
					RenDev->glTexGenfv( GL_S + i, GL_OBJECT_PLANE, (GLfloat*) &TexFPlane );	
					RenDev->glEnable( GL_TEXTURE_GEN_S + i);
				}

				Stage.TextureTransformsEnabled = Stage.UseTexGenMatrix;

				break;
			}
		case TCS_CameraEnvMapCoords:			
			{
				TexGenGLMode = GL_REFLECTION_MAP;
				for( INT i=0; i<TexCoordCount; i++ )
				{
					RenDev->glTexGeni( GL_S + i, GL_TEXTURE_GEN_MODE, GL_REFLECTION_MAP );
					RenDev->glEnable( GL_TEXTURE_GEN_S + i);
				}

				Stage.TextureTransformsEnabled = Stage.UseTexGenMatrix;

				break;
			}
		case TCS_ProjectorCoords:
			{
				TexGenGLMode = GL_NORMAL_MAP;
				for( INT i=0; i<TexCoordCount; i++ )
				{
					RenDev->glTexGeni( GL_S + i, GL_TEXTURE_GEN_MODE, GL_NORMAL_MAP );
					RenDev->glEnable( GL_TEXTURE_GEN_S + i);
				}

				Stage.TextureTransformsEnabled = Stage.UseTexGenMatrix;

				break;
			}
		case TCS_NoChange:
		default:
			TexCoordCount	= 0;
			break;
		}

		// Disable unwanted texgen.		
		for( INT i=TexCoordCount; i<4; i++ )
			RenDev->glDisable( GL_TEXTURE_GEN_S + i );
		Stage.TexGenModeApplied		= TexCoordCount ? TexGenGLMode : 0;
		Stage.TexGenCountApplied	= TexCoordCount;
		
		// Convert D3D matrix to OpenGL and also handle 'PROJECTED'.
    	if( Stage.TexGenProjected || Stage.TextureTransformsEnabled )
		{
			if( !Stage.TextureTransformsEnabled )
			{
				Stage.TextureTransformMatrix	= FMatrix::Identity;
				Stage.TextureTransformsEnabled	= 1;
			}

			if( Stage.TexGenProjected )
			{
				Stage.TextureTransformMatrix.M[0][3] = Stage.TextureTransformMatrix.M[0][2]; 
				Stage.TextureTransformMatrix.M[1][3] = Stage.TextureTransformMatrix.M[1][2];
				Stage.TextureTransformMatrix.M[2][3] = Stage.TextureTransformMatrix.M[2][2];
				Stage.TextureTransformMatrix.M[3][3] = Stage.TextureTransformMatrix.M[3][2];
			}	
			else
			if( Stage.TexCoordCount == TCN_2DCoords )
			{
				// The lift is valid only for 2D texcoords: for COUNT3/COUNT4 texgen (the projector
				// gradient stage) the translation is already in row 3 and the lift would overwrite it.
				Stage.TextureTransformMatrix.M[3][0] = Stage.TextureTransformMatrix.M[2][0];
				Stage.TextureTransformMatrix.M[3][1] = Stage.TextureTransformMatrix.M[2][1];
			}

			if( Transpose )
				Stage.TextureTransformMatrix = Stage.TextureTransformMatrix.Transpose();
		}

		// Set texture transform matrix.
		if( Stage.TextureTransformsEnabled )	
			RenDev->glLoadMatrixf( (GLfloat*) &Stage.TextureTransformMatrix );
		else
			RenDev->glLoadIdentity();
	}

	// Disable unused stages.
	for( INT s=NewMaterialState->StagesUsed; s<RenDev->NumTextureUnits; s++ )
	{
		RenDev->glActiveTextureARB( GL_TEXTURE0 + s );
		RenDev->glDisable( GL_TEXTURE_2D );
		RenDev->glDisable( GL_TEXTURE_CUBE_MAP );
	}

	CurrentState->CurrentMaterialState = NewMaterialState;

	unguard;
}


//
//	FOpenGLRenderInterface::SetLightmapProgram
//
// With UseBicubicLightmaps on, a pass with a lightmap stage draws through the GLSL program that does what its
// texture stages do (FixedFunctionPrograms.h), the lightmap read bicubic; the fixed-function state stays set
// under it. Every other pass, and one the programs do not reproduce (hardware lighting, an ARB fragment
// program, NV_texture_env_combine4), draws fixed function.
//
void FOpenGLRenderInterface::SetLightmapProgram( FOpenGLMaterialState* State )
{
	guard(FOpenGLRenderInterface::SetLightmapProgram);

	FFFProgram*	Program			= NULL;
	INT			LightmapStage	= -1;

	if( RenDev->UseBicubicLightmaps && RenDev->BicubicLightmapsSupported && State->PixelShader == PS_None
	&&	!CurrentState->UseDynamicLighting && State->StagesUsed <= FF_MAX_STAGES )
	{
		UBOOL Combine4 = RenDev->SUPPORTS_GL_NV_texture_env_combine4 && !RenDev->SUPPORTS_GL_ATI_texture_env_combine3;
		for( INT s=0; s<State->StagesUsed; s++ )
		{
			FOpenGLMaterialStateStage& Stage = State->Stages[s];
			if( Stage.IsLightmap && Stage.Texture && !Stage.Texture->IsCubemap )
				LightmapStage = s;
			if( Combine4 && Stage.UseNVCombine4 )
			{
				LightmapStage = -1;
				break;
			}
		}

		if( LightmapStage >= 0 )
		{
			FFFProgramKey Key;
			appMemzero( &Key, sizeof(Key) );
			Key.NumStages	= State->StagesUsed;
			Key.Fog			= CurrentState->DistanceFogEnabled ? 1 : 0;
			for( INT s=0; s<State->StagesUsed; s++ )
				FFKeyStage( Key.Stages[s], State->Stages[s], s == LightmapStage, RenDev->LightmapProgramOptions.ShaderLodBias );
			Program = RenDev->LightmapPrograms.Find( RenDev, Key, RenDev->LightmapProgramOptions, TEXT("OpenGL") );
		}
	}

	if( Program && Program->Program )
	{
		RenDev->LightmapPrograms.Use( RenDev, Program->Program );
		FOpenGLTexture* Lightmap = State->Stages[LightmapStage].Texture;
		RenDev->LightmapPrograms.SetLightmapSize( RenDev, Program, Lightmap->CachedWidth, Lightmap->CachedHeight );
	}
	else
		RenDev->LightmapPrograms.Use( RenDev, 0 );

	unguard;
}


//
//	FOpenGLRenderInterface::SetMaterial
//
#if U2_RETAIL
void FOpenGLRenderInterface::SetMaterial(UMaterial* InMaterial, FString* ErrorString, UMaterial** ErrorMaterial)
#else
void FOpenGLRenderInterface::SetMaterial(UMaterial* InMaterial, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses)
#endif
{
	guard(FOpenGLRenderInterface::SetMaterial);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	// Release old material state.
	for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
	{
		if(--CurrentState->MaterialPasses[PassIndex]->NumRefs == 0)
			MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);

		CurrentState->MaterialPasses[PassIndex] = NULL;
	}

	// Set default texture if Material is NULL
	if( !InMaterial || (PrecacheMode == PRECACHE_VertexBuffers) )
		InMaterial = Cast<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;

	// Initialized default state.
	CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
	CurrentState->NumMaterialPasses = 1;

	// Check for circular material references
	if( GIsEditor )
	{
		static TArray<UMaterial*> History;
		History.Empty();
		if( !InMaterial->CheckCircularReferences(History) )
		{
			INT ErrorIndex = History.Num()-1;
			if( ErrorIndex >= 0 )
			{
				if( ErrorMaterial ) *ErrorMaterial = History(ErrorIndex);
				if( ErrorMaterial ) *ErrorString   = FString::Printf(TEXT("Circular material reference in %s"), History(ErrorIndex)->GetName() );
			}

			// Set null state
			return;
		}
	}

	if( CurrentState->LightingOnly )
	{
		SetLightingOnlyMaterial();
	}
	else
	{
		UBOOL UseFallbacks = !(Viewport->Actor->ShowFlags & SHOW_NoFallbackMaterials);

		// Keep going until we have an renderable material, using fallbacks where necessary.
		for(;;)
		{
		    // Check material type, stripping off and processing final modifiers.
		    FOpenGLModifierInfo	ModifierInfo;
		    UShader*			Shader;
		    UBitmapMaterial*	BitmapMaterial;
		    UConstantMaterial*	ConstantMaterial;
		    UCombiner*			Combiner;
		    UTerrainMaterial*	TerrainMaterial;
#if U2_RETAIL
		    UParticleMaterial*	ParticleMaterial;
#endif
			UProjectorMaterial*	ProjectorMaterial;
		    UMaterial*			NonModifier;
    
			// Notify material it's being set.
			InMaterial->CheckFallback()->PreSetMaterial( Viewport->Actor->Level->TimeSeconds );

		    UBOOL Result = 0;
		    if( (NonModifier=Shader=CheckMaterial<UShader,MT_Shader>(this, InMaterial, &ModifierInfo, UseFallbacks)) != NULL )
		    {
			    Result = SetShaderMaterial( Shader, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=Combiner=CheckMaterial<UCombiner,MT_Combiner>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( Combiner, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=ConstantMaterial=CheckMaterial<UConstantMaterial,MT_ConstantMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( ConstantMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=BitmapMaterial=CheckMaterial<UBitmapMaterial,MT_BitmapMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( BitmapMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=TerrainMaterial=CheckMaterial<UTerrainMaterial,MT_TerrainMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
		    {
			    Result = SetTerrainMaterial( TerrainMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
#if U2_RETAIL	// (stock SetMaterial 0x10014ed0: CheckMaterial<UParticleMaterial> 0x10015c10 between terrain and projector, as UT2003)
			if( (NonModifier=ParticleMaterial=CheckMaterial<UParticleMaterial,MT_ParticleMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
			{
				Result = SetParticleMaterial( ParticleMaterial, ModifierInfo, ErrorString, ErrorMaterial );
			}
			else
#endif
			if( (NonModifier=ProjectorMaterial=CheckMaterial<UProjectorMaterial,MT_ProjectorMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
			{
				Result = SetProjectorMaterial( ProjectorMaterial, ModifierInfo, ErrorString, ErrorMaterial );
			}
		    else
			    break;
    
		    // Fall out if we're not interested in fallback materials for this viewport.
		    // eg Texture Browser.
		    if( !UseFallbacks  )
		    {
			    if( !Result )
			    {
				    // Clear any state we got part way through setting.
					for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
					{
						MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);
						CurrentState->MaterialPasses[PassIndex] = NULL;
					}
					CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
				    CurrentState->NumMaterialPasses = 1;
				}
			    break;
		    }
    
		    // Material looks renderable to the SetXxxMaterial code.
		    if( Result )
				break;

		    // Material is not renderable.  Find a fallback.
		    if( ModifierInfo.BestFallbackPoint )
		    {
			    // Try using a fallback somewhere in the modifier chain.
			    ModifierInfo.BestFallbackPoint->UseFallback = 1;
		    }
		    else
			if( NonModifier->HasFallback() )
			{
				// Try using the fallback 
				NonModifier->UseFallback = 1;

				if( ErrorMaterial ) 
					*ErrorMaterial = NULL;
				if( ErrorString ) 
					*ErrorString = TEXT("");
		    }
		    else
		    {
				// No fallbacks are available, use the default texture.
				InMaterial = Cast<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
			}

			// Clear any state we got part way through setting.
			for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
			{
				MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);
				CurrentState->MaterialPasses[PassIndex] = NULL;
			}
			CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
			CurrentState->NumMaterialPasses = 1;
		}
	}

	if( CurrentState->MaterialPasses[0]->StagesUsed > RenDev->NumTextureUnits )
	{
		debugf(TEXT("Internal error decoding %s"), InMaterial->GetPathName() );
		appErrorf(TEXT("Internal error decoding %s"), InMaterial->GetPathName() );
	}

#if 0	// Blending debugging info.
	debugf(TEXT("%s:"),InMaterial->GetFullName());
	for(INT PassIndex = 0;PassIndex < CurrentState->NumMaterialPasses;PassIndex++)
	{
		debugf(TEXT("	Pass %u:"),PassIndex);
		debugf(TEXT("		Color = %s"),*DescribeStage(CurrentState->MaterialPasses[PassIndex],CurrentState->MaterialPasses[PassIndex]->StagesUsed - 1,0));
		debugf(TEXT("		Alpha = %s"),*DescribeStage(CurrentState->MaterialPasses[PassIndex],CurrentState->MaterialPasses[PassIndex]->StagesUsed - 1,1));
	}
#endif

#if !U2_RETAIL
	if( NumPasses )
		*NumPasses = CurrentState->NumMaterialPasses;
#endif

	CurrentState->CurrentMaterialState	= NULL;
	CurrentState->Material				= InMaterial;
	ArraysDirty							= 1;

	unguard;
}


//
//	FOpenGLRenderInterface::SetZBias
//
void FOpenGLRenderInterface::SetZBias(INT ZBias)
{
	guard(FOpenGLRenderInterface::SetZBias);
	if( RenDev->IsR100 && ZBias )
		RenDev->glPolygonOffset( -1 * ZBias, -255.f );
	else
		RenDev->glPolygonOffset( -1 * ZBias, -1 * ZBias );
	CurrentState->ZBias = ZBias;
	unguard;
}


//
//	FOpenGLRenderInterface::SetStencilOp
//
void FOpenGLRenderInterface::SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask)
{
	guard(FOpenGLRenderInterface::SetStencilOp);
	unguard;
}


//
//	FOpenGLRenderInterface::SetPrecacheMode
//
void FOpenGLRenderInterface::SetPrecacheMode( EPrecacheMode InPrecacheMode )
{
	guard(FOpenGLRenderInterface::SetPrecacheMode);
	PrecacheMode = InPrecacheMode;
	unguard;
}
	

//
//	FOpenGLRenderInterface::SetVertexStreams
//
INT FOpenGLRenderInterface::SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams)
{
	guard(FOpenGLRenderInterface::SetVertexStreams);
	
	// Unset any additional old streams.
	for(INT StreamIndex = NumStreams;StreamIndex < CurrentState->NumStreams;StreamIndex++)
		CurrentState->Streams[StreamIndex] = NULL;

	// Build the shader declarations.
	FShaderDeclaration	ShaderDeclaration;

	ShaderDeclaration.NumStreams = NumStreams;

	// Add the vertex stream components to the shader declaration.
	for(INT StreamIndex = 0;StreamIndex < NumStreams;StreamIndex++)
		ShaderDeclaration.Streams[StreamIndex] = FStreamDeclaration(Streams[StreamIndex]);

	// Find or create an appropriate vertex shader.
	FOpenGLVertexShader* VertexShader = RenDev->GetVertexShader(Shader,ShaderDeclaration);

	// Set the vertex shader.
	CurrentState->VertexShader = VertexShader;

	INT Size		= 0;
	INT TotalSize	= 0;

	if( RenDev->SUPPORTS_GL_NV_vertex_array_range || RenDev->SUPPORTS_GL_APPLE_vertex_array_range )
	{
		for(INT StreamIndex = 0;StreamIndex < NumStreams;StreamIndex++)
			TotalSize += Streams[StreamIndex]->GetSize();
	}

	// Set the vertex streams.
	for(INT StreamIndex = 0;StreamIndex < NumStreams;StreamIndex++)
	{
		// Cache the vertex stream.
		QWORD					CacheId				= Streams[StreamIndex]->GetCacheId();
		FOpenGLVertexStream*	OpenGLVertexStream	= (FOpenGLVertexStream*) RenDev->GetCachedResource(CacheId);

		if( !OpenGLVertexStream )
		{
			if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
				OpenGLVertexStream = new(TEXT("FOpenGLVertexStreamARB_VBO")) FOpenGLVertexStreamARB_VBO(RenDev,CacheId,false);
			else
			if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
				OpenGLVertexStream = new(TEXT("FOpenGLVertexStreamATI_VAO")) FOpenGLVertexStreamATI_VAO(RenDev,CacheId,false);
			else 
			if( (RenDev->SUPPORTS_GL_NV_vertex_array_range || RenDev->SUPPORTS_GL_APPLE_vertex_array_range )
				&& !Streams[StreamIndex]->HintDynamic() 
				&& (RenDev->VARIndex + TotalSize) < RenDev->VARSize )
					OpenGLVertexStream = new(TEXT("FOpenGLVertexStreamNV_VAR")) FOpenGLVertexStreamNV_VAR(RenDev,CacheId,false);
			else
			if( RenDev->SUPPORTS_GL_APPLE_vertex_array_object 
				&& !Streams[StreamIndex]->HintDynamic() )
				OpenGLVertexStream = new(TEXT("FOpenGLVertexStreamAPPLE_VAO")) FOpenGLVertexStreamAPPLE_VAO(RenDev,CacheId,false);
			else
				OpenGLVertexStream = new(TEXT("FOpenGLVertexStreamARB_VA")) FOpenGLVertexStreamARB_VA(RenDev,CacheId,false);

		}

		if( OpenGLVertexStream->CachedRevision != Streams[StreamIndex]->GetRevision() )
		{
			Size += Streams[StreamIndex]->GetSize();
#if U2_RETAIL
			// Without BGRA vertex arrays the colours go up with red and blue exchanged (a Golem stream's copy does
			// that itself).
			FOpenGLSwappedColorStream SwappedColors( Streams[StreamIndex] );
			if( RenDev->SwapVertexColors && !OpenGLVertexStream->GetVertexStreamEx() )
				OpenGLVertexStream->Cache( &SwappedColors );
			else
#endif
			OpenGLVertexStream->Cache(Streams[StreamIndex]);
		}

		OpenGLVertexStream->LastFrameUsed = RenDev->FrameCounter;

		// Set the vertex stream.
		INT	Stride = Streams[StreamIndex]->GetStride();

		CurrentState->Streams[StreamIndex]			= OpenGLVertexStream;
		CurrentState->StreamStrides[StreamIndex]	= Stride;
	}

	CurrentState->NumStreams	= NumStreams;
	ArraysDirty					= 1;

	return Size;

	unguard;
}


//
//	FOpenGLRenderInterface::SetDynamicStream
//
INT FOpenGLRenderInterface::SetDynamicStream(EVertexShader Shader,FVertexStream* Stream)
{
	guard(FOpenGLRenderInterface::SetDynamicStream);

	// If there isn't a dynamic vertex stream already, allocate one.
	if(!RenDev->DynamicVertexStream)
	{
		if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamARB_VBO(RenDev,NULL,true);
		else
		if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamATI_VAO(RenDev,NULL,true);
		else
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamARB_VA(RenDev,NULL,true);
	}

	// Add the vertices in Stream to the dynamic vertex stream.
#if U2_RETAIL
	// Without BGRA vertex arrays the colours go up with red and blue exchanged.
	FOpenGLSwappedColorStream SwappedColors( Stream );
	INT	BaseVertexIndex = RenDev->DynamicVertexStream->AddVertices( RenDev->SwapVertexColors ? &SwappedColors : Stream ),
		Stride = Stream->GetStride();
#else
	INT	BaseVertexIndex = RenDev->DynamicVertexStream->AddVertices(Stream),
		Stride = Stream->GetStride();
#endif

	// Set the dynamic vertex stream.
	CurrentState->Streams[0]		= RenDev->DynamicVertexStream;
	CurrentState->StreamStrides[0]	= Stride;

	// Unset any additional old streams.
	for(INT StreamIndex = 1;StreamIndex < CurrentState->NumStreams;StreamIndex++)
		CurrentState->Streams[StreamIndex] = NULL;

	CurrentState->NumStreams = 1;

	// Find or create an appropriate vertex shader.
	FShaderDeclaration	ShaderDeclaration;

	ShaderDeclaration.NumStreams = 1;
	ShaderDeclaration.Streams[0] = FStreamDeclaration(Stream);

	// Find or create an appropriate vertex shader.
	FOpenGLVertexShader*	VertexShader = RenDev->GetVertexShader(Shader,ShaderDeclaration);

	CurrentState->VertexShader	= VertexShader;
	ArraysDirty					= 1;

	return BaseVertexIndex;

	unguard;
}


//
//	FOpenGLRenderInterface::SetIndexBuffer
//
INT FOpenGLRenderInterface::SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex)
{
	guard(FOpenGLRenderInterface::SetIndexBuffer);
	
	UBOOL RequiresCaching = 0;
	if( IndexBuffer )
	{
		// Cache the index buffer.
		QWORD				CacheId				= IndexBuffer->GetCacheId();
		FOpenGLIndexBuffer*	OpenGLIndexBuffer	= (FOpenGLIndexBuffer*) RenDev->GetCachedResource(CacheId);

		if( !OpenGLIndexBuffer )
		{
			if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
				OpenGLIndexBuffer = new FOpenGLIndexBufferARB_VBO(RenDev,CacheId,false);
			else
			if( RenDev->SUPPORTS_GL_ATI_element_array )
				OpenGLIndexBuffer = new FOpenGLIndexBufferATI(RenDev,CacheId,false);
			else
				OpenGLIndexBuffer = new FOpenGLIndexBufferARB(RenDev,CacheId,false);
		}

		if( OpenGLIndexBuffer->CachedRevision != IndexBuffer->GetRevision() )
		{
			OpenGLIndexBuffer->Cache(IndexBuffer);
			RequiresCaching |= 1;
		}

		OpenGLIndexBuffer->LastFrameUsed = RenDev->FrameCounter;

		// Set the index buffer.
		CurrentState->IndexBuffer			= OpenGLIndexBuffer;
		CurrentState->IndexBufferBase		= BaseVertexIndex;
	}
	else
	{
		// Clear the index buffer.
		if(CurrentState->IndexBuffer != NULL)
		{
			CurrentState->IndexBuffer		= NULL;
			CurrentState->IndexBufferBase	= 0;
		}
	}

	ArraysDirty = 1;

	return RequiresCaching ? IndexBuffer->GetSize() : 0;

	unguard;
}


//
//	FOpenGLRenderInterface::SetDynamicIndexBuffer
//
INT FOpenGLRenderInterface::SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex)
{
	guard( FOpenGLRenderInterface::SetDynamicIndexBuffer);

	check( IndexBuffer->GetIndexSize() == sizeof(_WORD) );

	// If there isn't a dynamic index buffer already, allocate one.
	if( !RenDev->DynamicIndexBuffer )
	{
		if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferARB_VBO(RenDev,NULL,true);
		else
		if( RenDev->SUPPORTS_GL_ATI_element_array )
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferATI(RenDev,NULL,true);
		else
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferARB(RenDev,NULL,true);
	}

	// Add the indices in the index buffer to the dynamic index buffer.
	INT	BaseIndex = RenDev->DynamicIndexBuffer->AddIndices(IndexBuffer);

	// Set the dynamic index buffer.
	CurrentState->IndexBuffer		= RenDev->DynamicIndexBuffer;
	CurrentState->IndexBufferBase	= BaseVertexIndex;
	ArraysDirty						= 1;

	return BaseIndex;

	unguard;
}


//
//	FOpenGLRenderInterface::CommitLights
//
void FOpenGLRenderInterface::CommitLights()
{
	guard(FOpenGLRenderInterface::CommitLights());

	if( CurrentState->UseDynamicLighting )
	{
		RenDev->glMatrixMode( GL_MODELVIEW );
		RenDev->glPushMatrix();
		RenDev->glLoadIdentity();

		for( INT LightIndex=0; LightIndex<8; LightIndex++ )
		{
			if( CurrentState->Lights[LightIndex].Enabled )
			{		
				FPlane Position	= CurrentState->Lights[LightIndex].Position;
				Position = CurrentState->WorldToCamera.TransformFPlane( Position );
				RenDev->glLightfv( GL_LIGHT0 + LightIndex, GL_POSITION, (GLfloat*) &Position );
		
				if( CurrentState->Lights[LightIndex].UseDirection )
				{
					FPlane Direction = CurrentState->Lights[LightIndex].Direction;
					Direction = CurrentState->WorldToCamera.TransformFPlane( Direction );
					RenDev->glLightfv( GL_LIGHT0 + LightIndex, GL_SPOT_DIRECTION, (GLfloat*) &Direction );
				}

				RenDev->glLightf( GL_LIGHT0 + LightIndex, GL_SPOT_CUTOFF  , CurrentState->Lights[LightIndex].SpotCutoff		);
				RenDev->glLightf( GL_LIGHT0 + LightIndex, GL_SPOT_EXPONENT, CurrentState->Lights[LightIndex].SpotExponent	);

				RenDev->glLightf( GL_LIGHT0 + LightIndex, GL_CONSTANT_ATTENUATION , CurrentState->Lights[LightIndex].ConstantAttenuation	);
				RenDev->glLightf( GL_LIGHT0 + LightIndex, GL_LINEAR_ATTENUATION	  , CurrentState->Lights[LightIndex].LinearAttenuation		);
				RenDev->glLightf( GL_LIGHT0 + LightIndex, GL_QUADRATIC_ATTENUATION, CurrentState->Lights[LightIndex].QuadraticAttenuation	);
				
				RenDev->glLightfv( GL_LIGHT0 + LightIndex, GL_DIFFUSE, (GLfloat*) &CurrentState->Lights[LightIndex].Diffuse );
			
				RenDev->glEnable( GL_LIGHT0 + LightIndex );
			}
			else
				RenDev->glDisable( GL_LIGHT0 + LightIndex );
		}

		FPlane AmbientColor = CurrentState->AmbientLightColor.Plane();
		RenDev->glLightModelfv( GL_LIGHT_MODEL_AMBIENT, (GLfloat*) &AmbientColor );
		RenDev->glEnable( GL_LIGHTING );
		RenDev->glPopMatrix();
	}
	else
		RenDev->glDisable( GL_LIGHTING );
	
	LightsDirty = 0;

	unguard;
}

//
//	FOpenGLRenderInterface::CommitStreams
//
void FOpenGLRenderInterface::CommitStreams( INT FirstIndex, INT Pass )
{
	CommitStreams( FirstIndex, CurrentState->MaterialPasses[Pass] );
}

void FOpenGLRenderInterface::CommitStreams( INT FirstIndex, FOpenGLMaterialState* PassState )
{
	guard(FOpenGLRenderInterface::CommitStreams());

	UBOOL	NoIndexBuffer	= CurrentState->IndexBuffer == NULL;
	INT		IndexBufferBase = CurrentState->IndexBufferBase;

	struct
	{
		INT		NumCoords;
		INT		Stride;
		INT		VertexOffset;
		void*	VertexBuffer;
		GLuint	Buffer;			// the VBO this texcoord lives in (rebound below)
	} TexCoordInfo[8];

	INT		NumTexCoords	= 0;

	UBOOL	HasNormals		= 0,
			HasDiffuse		= 0,
			IsVAR			= 1;

	if( NoIndexBuffer )
		IndexBufferBase += FirstIndex;

	if( RenDev->SUPPORTS_GL_APPLE_vertex_array_object )
	{
		GLuint VARId = CurrentState->Streams[0]->IsVAR();
		if( VARId && (CurrentState->NumStreams == 1) )
			RenDev->glBindVertexArrayAPPLE( VARId );
		else
			RenDev->glBindVertexArrayAPPLE( 0 );
	}

	for( INT StreamIndex=0; StreamIndex<CurrentState->NumStreams; StreamIndex++ )
	{
		IsVAR = IsVAR && CurrentState->Streams[StreamIndex]->IsVAR();

		INT		VertexStride	= CurrentState->StreamStrides[StreamIndex];
		INT		VertexOffset	= VertexStride * IndexBufferBase;
		BYTE*	VertexBuffer	= (BYTE*) CurrentState->Streams[StreamIndex]->GetVertexData();
		GLuint	BufferATI		= (GLuint) ((PTRINT) CurrentState->Streams[StreamIndex]->GetVertexData());

		if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
		{
			RenDev->glBindBufferARB( GL_ARRAY_BUFFER_ARB, BufferATI );
			VertexBuffer = NULL;
		}

		#if MACOSX
		if( RenDev->SUPPORTS_GL_ATI_array_rev_comps_in_4_bytes )
			RenDev->glVertexArrayParameteriAPPLE( GL_ARRAY_REV_COMPS_IN_4_BYTES_ATI, GL_TRUE );
		#endif

		INT Offset = 0;
		for( INT ComponentIndex=0; ComponentIndex<CurrentState->VertexShader->Declaration.Streams[StreamIndex].NumComponents; ComponentIndex++ )
		{
			FVertexComponent	Component		= CurrentState->VertexShader->Declaration.Streams[StreamIndex].Components[ComponentIndex];
			INT					ComponentSize	= 0;

			switch( Component.Type )
			{
			case CT_Float4:
				ComponentSize = 4*4;
				break;
			case CT_Float3:
				ComponentSize = 3*4;
				break;
			case CT_Float2:
				ComponentSize = 2*4;
				break;
			case CT_Float1:
			case CT_Color:
				ComponentSize = 1*4;
				break;
			}

			switch( Component.Function )
			{
			case FVF_Position:
				check( Offset == 0 );
				if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
					RenDev->glArrayObjectATI( GL_VERTEX_ARRAY, 3, GL_FLOAT, VertexStride, BufferATI, VertexOffset + Offset);
				else
					RenDev->glVertexPointer( 3, GL_FLOAT, VertexStride, VertexBuffer + VertexOffset + Offset );
				break;
			case FVF_Normal:
				if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
					RenDev->glArrayObjectATI( GL_NORMAL_ARRAY, 3, GL_FLOAT, VertexStride, BufferATI, VertexOffset + Offset);
				else					
					RenDev->glNormalPointer( GL_FLOAT, VertexStride, VertexBuffer + VertexOffset + Offset );
				HasNormals = 1;
				break;
			case FVF_Diffuse:
				if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
					RenDev->glArrayObjectATI( GL_COLOR_ARRAY, 4, GL_UNSIGNED_BYTE, VertexStride, BufferATI, VertexOffset + Offset );
				else
				{
#if U2_RETAIL
					// The retail engine's vertex colours are FColor as Direct3D reads them (B, G, R, A; its
					// RenderColor swaps nothing): read in that order where the device can, else they were
					// uploaded with red and blue exchanged.
					if( !RenDev->SwapVertexColors )
						RenDev->glColorPointer( GL_BGRA, GL_UNSIGNED_BYTE, VertexStride, VertexBuffer + VertexOffset + Offset );
					else
#endif
					RenDev->glColorPointer( 4, GL_UNSIGNED_BYTE, VertexStride, VertexBuffer + VertexOffset + Offset );
				}
				HasDiffuse = 1;
				break;
			case FVF_TexCoord0:
			case FVF_TexCoord1:
			case FVF_TexCoord2:
			case FVF_TexCoord3:
			case FVF_TexCoord4:
			case FVF_TexCoord5:
			case FVF_TexCoord6:
			case FVF_TexCoord7:
				TexCoordInfo[NumTexCoords].NumCoords	= ComponentSize / 4;
				TexCoordInfo[NumTexCoords].VertexBuffer	= VertexBuffer;
				TexCoordInfo[NumTexCoords].VertexOffset = VertexOffset + Offset;
				TexCoordInfo[NumTexCoords].Stride		= VertexStride;
				TexCoordInfo[NumTexCoords].Buffer		= BufferATI;	// rebound below
				NumTexCoords++;
			}

			Offset += ComponentSize;
		}
	}

	if( HasNormals )
		RenDev->glEnableClientState( GL_NORMAL_ARRAY );
	else
		RenDev->glDisableClientState( GL_NORMAL_ARRAY );

	if( HasDiffuse && CurrentState->UseStaticLighting )
		RenDev->glEnableClientState( GL_COLOR_ARRAY );
	else
		RenDev->glDisableClientState( GL_COLOR_ARRAY );
		
	if( !HasDiffuse )
		RenDev->glColor4f( 1.0f, 1.0f, 1.0f, 1.0f );

	if( HasDiffuse && !CurrentState->UseStaticLighting )
		RenDev->glColor4f( 0.0f, 0.0f, 0.0f, 0.0f );

	CurrentState->HasDiffuse = HasDiffuse;

	INT	CurrentCoord = 0;
	for( INT StageIndex=0; StageIndex<PassState->StagesUsed; StageIndex++ )
	{
		FOpenGLMaterialStateStage& Stage = PassState->Stages[StageIndex];

		INT CoordIndex = 0;
		switch( Stage.TexCoordIndex )
		{
		case TCS_NoChange:
			CoordIndex = CurrentCoord;
		case TCS_Stream0:
			CoordIndex = 0; break;
		case TCS_Stream1:
			CoordIndex = 1; break;
		case TCS_Stream2:
			CoordIndex = 2; break;
		case TCS_Stream3:
			CoordIndex = 3; break;
		case TCS_Stream4:
			CoordIndex = 4; break;
		case TCS_Stream5:
			CoordIndex = 5; break;
		case TCS_Stream6:
			CoordIndex = 6; break;
		case TCS_Stream7:
			CoordIndex = 7; break;
		default:
			CoordIndex = -1;
		}
		
		check(StageIndex < RenDev->NumTextureUnits);
	
		RenDev->glClientActiveTextureARB( GL_TEXTURE0 + StageIndex );

		if( NumTexCoords && (CoordIndex >= 0) && (CoordIndex < NumTexCoords) )
		{
			if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
			{
				RenDev->glArrayObjectATI( 
					GL_TEXTURE_COORD_ARRAY, 
					TexCoordInfo[CoordIndex].NumCoords, 
					GL_FLOAT,
					TexCoordInfo[CoordIndex].Stride, 
					(GLuint) ((PTRINT) TexCoordInfo[CoordIndex].VertexBuffer),
					TexCoordInfo[CoordIndex].VertexOffset 
				);
			}
			else
			{
				// Rebind this texcoord's own vertex buffer first: glTexCoordPointer captures whatever is
				// bound to GL_ARRAY_BUFFER, and the stream loop above leaves the last stream's VBO bound.
				// With VBOs the recorded VertexBuffer is a pure offset, so a texcoord in a separate stream
				// (UStaticMesh UV streams: terrain decoration layers, skybox sheets) would read the wrong
				// buffer.
				if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
					RenDev->glBindBufferARB( GL_ARRAY_BUFFER_ARB, TexCoordInfo[CoordIndex].Buffer );

				RenDev->glTexCoordPointer( 
					TexCoordInfo[CoordIndex].NumCoords, 
					GL_FLOAT,
					TexCoordInfo[CoordIndex].Stride,
					(BYTE*) TexCoordInfo[CoordIndex].VertexBuffer + TexCoordInfo[CoordIndex].VertexOffset
				);
			}
			CurrentCoord++;

			RenDev->glEnableClientState( GL_TEXTURE_COORD_ARRAY );
		}
		else
			RenDev->glDisableClientState( GL_TEXTURE_COORD_ARRAY );

	}
	for( INT StageIndex=PassState->StagesUsed; StageIndex<RenDev->NumTextureUnits; StageIndex++ )
	{
		RenDev->glClientActiveTextureARB( GL_TEXTURE0 + StageIndex );
		RenDev->glDisableClientState( GL_TEXTURE_COORD_ARRAY );
	}

	if( RenDev->SUPPORTS_GL_NV_vertex_array_range || RenDev->SUPPORTS_GL_APPLE_vertex_array_range || RenDev->SUPPORTS_GL_APPLE_vertex_array_object )
	{
		if( !CurrentState->NumStreams )
			IsVAR = 0;

		if( RenDev->SUPPORTS_GL_APPLE_vertex_array_object && (CurrentState->NumStreams > 1) )
			IsVAR = 0;

		if( RenDev->SUPPORTS_GL_APPLE_vertex_array_object || (IsVAR != RenDev->IsVAR) )
		{
			RenDev->IsVAR = IsVAR;
#if MACOSX
#define GL_VERTEX_ARRAY_RANGE GL_VERTEX_ARRAY_RANGE_APPLE
#else
#define GL_VERTEX_ARRAY_RANGE GL_VERTEX_ARRAY_RANGE_WITHOUT_FLUSH_NV
#endif
			if( RenDev->IsVAR )
				RenDev->glEnableClientState( GL_VERTEX_ARRAY_RANGE );
			else
				RenDev->glDisableClientState( GL_VERTEX_ARRAY_RANGE );
		}
	}

	ArraysDirty = 0;

	unguard;
}

//
//	FOpenGLRenderInterface::CommitMatrices
//
void FOpenGLRenderInterface::CommitMatrices()
{
	guard(FOpenGLRenderInterface::CommitMatrices);

	if( MatricesDirty & MATRIX_Modelview )
	{
		FMatrix ModelView = CurrentState->LocalToWorld * CurrentState->WorldToCamera;
		RenDev->glMatrixMode( GL_MODELVIEW );
		RenDev->glLoadMatrixf( (GLfloat*) &ModelView );
	}
	 
	if( MatricesDirty & MATRIX_Projection )
	{
		RenDev->glMatrixMode( GL_PROJECTION );
		RenDev->glLoadMatrixf( (GLfloat*) &CurrentState->CameraToScreen );
	}

	MatricesDirty = 0;

	unguard;
}

// gl4es_drawName where the device runs on gl4es (GL4ESDrv sets it): each draw is named for gl4es.
void (*GOpenGLDrawName)( unsigned long long Name ) = NULL;

static inline QWORD DrawNameMix( QWORD H, QWORD V )
{
	H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
	H *= 0xFF51AFD7ED558CCDULL;
	return H ^ (H >> 33);
}

// A draw's name: its material, the vertex and index data it draws when they are a mesh's own (the dynamic buffers
// have no cache id), and the first index it draws there.
static QWORD DrawName( FOpenGLRenderInterface::FOpenGLSavedState* State, INT FirstIndex )
{
	QWORD Name = DrawNameMix( 0x4E414D45ULL, (QWORD)(PTRINT)State->Material );
	if( State->NumStreams && State->Streams[0] && State->Streams[0]->CacheId )
		Name = DrawNameMix( Name, State->Streams[0]->CacheId );
	if( State->IndexBuffer && State->IndexBuffer->CacheId )
		Name = DrawNameMix( DrawNameMix( Name, State->IndexBuffer->CacheId ), (QWORD)FirstIndex );
	return Name;
}

//
//	FOpenGLRenderInterface::DrawPrimitive
//
void FOpenGLRenderInterface::DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex,INT MaxIndex)
{
	guard(FOpenGLRenderInterface::DrawPrimitive);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if( MatricesDirty )
		CommitMatrices();

	if( LightsDirty )
		CommitLights();

	QWORD Name = GOpenGLDrawName ? DrawName( CurrentState, FirstIndex ) : 0;

	for( INT Pass=0; Pass<CurrentState->NumMaterialPasses; Pass++ )
	{
		// Each pass of a material is a draw of its own.
		if( GOpenGLDrawName )
			GOpenGLDrawName( DrawNameMix( Name, (QWORD)Pass + 1 ) );

		SetMaterialBlending( CurrentState->MaterialPasses[Pass] );
		SetLightmapProgram( CurrentState->MaterialPasses[Pass] );

		// Fog hacks needed for translucent objects.
		UBOOL RestoreFogColor = 0;
		if( CurrentState->DistanceFogEnabled && CurrentState->CurrentMaterialState->OverrideFogColor )
		{
			FPlane FogColor = CurrentState->CurrentMaterialState->OverriddenFogColor.Plane();
			RestoreFogColor = 1;
			RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
		}

		try
		{ APP_THROWF_CATCHER
			UBOOL	NoIndexBuffer	= CurrentState->IndexBuffer == NULL;
			_WORD*	IndexBuffer		= NoIndexBuffer ? NULL : (_WORD*) CurrentState->IndexBuffer->GetIndexData();
			GLuint	IndexBufferATI	= NoIndexBuffer ? 0 : (GLuint) ((PTRINT) CurrentState->IndexBuffer->GetIndexData());
			DWORD	Count			= NumPrimitives;
			GLenum	Type;

			if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object && !NoIndexBuffer )
			{
				RenDev->glBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, IndexBufferATI );
				IndexBuffer = NULL;
			}

			if( NoIndexBuffer || ArraysDirty || (CurrentState->NumMaterialPasses > 1) )
				CommitStreams( FirstIndex, Pass );

			switch( PrimitiveType )
			{
			case PT_TriangleList:
				Type	= GL_TRIANGLES;
				Count	*= 3; 
				break;
			case PT_TriangleStrip:
				Type	= GL_TRIANGLE_STRIP;
				Count	+= 2;
				break;
			case PT_TriangleFan:
				Type	= GL_TRIANGLE_FAN;
				Count	+= 2;
				break;
			case PT_PointList:
				Type	= GL_POINTS;
				break;
			case PT_LineList:
				Type	= GL_LINES;
				Count	*= 2;
				break;
			default:
				Type	= GL_TRIANGLES;
				Count	= 0;
			}
	
			if( CurrentState->UseDynamicLighting )
			{
				if( CurrentState->HasDiffuse )
				{
					RenDev->glEnable( GL_COLOR_MATERIAL );
				}
				else
				{
					RenDev->glDisable( GL_COLOR_MATERIAL );
					FLOAT ColorZero[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
					RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_EMISSION, (GLfloat*) ColorZero );
				}
			}

			if( NoIndexBuffer )
			{
				if( RenDev->SUPPORTS_GL_ATI_element_array )
					RenDev->glDisableClientState( GL_ELEMENT_ARRAY_ATI );
				RenDev->glDrawArrays( Type, 0, Count );
			}
			else
			{
				INT	IndexOffset	= FirstIndex;
				if( RenDev->SUPPORTS_GL_ATI_element_array )
				{
					RenDev->glEnableClientState( GL_ELEMENT_ARRAY_ATI );
					RenDev->glArrayObjectATI( GL_ELEMENT_ARRAY_ATI, 1, GL_UNSIGNED_SHORT, 0, IndexBufferATI, IndexOffset * sizeof(_WORD) );
					RenDev->glDrawRangeElementArrayATI( Type, MinIndex, MaxIndex, Count );
				}
				else
					RenDev->glDrawRangeElements( Type, MinIndex, MaxIndex, Count, GL_UNSIGNED_SHORT, IndexBuffer + IndexOffset );
			}
		}
		catch( ... )
		{
			static UBOOL LogOnce = 0;
			if( LogOnce == 0 )
			{
				LogOnce = 1;
				debugf(TEXT("This could be a mode switch related crash... silently ignoring it is probably less harmful than crashing!"));
			}
		}

		if( RestoreFogColor )
		{
			FPlane FogColor = CurrentState->DistanceFogColor.Plane();
			RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
		}

	}

	unguard;
}


//
//	FOpenGLRenderInterface::Locked
//
void FOpenGLRenderInterface::Locked( UViewport* InViewport, BYTE* InHitData,INT* InHitSize)
{
	guard(FOpenGLRenderInterface::Locked);

	Viewport = InViewport;

	// Store the render state.
	SavedStateIndex = 0;
	PushState();

	CurrentState->ViewportX				= 0;
	CurrentState->ViewportY				= 0;
	CurrentState->ViewportWidth			= Viewport->SizeX;
	CurrentState->ViewportHeight		= Viewport->SizeY;
	CurrentState->RenderTargetHeight	= 0;

	unguard;
}


//
//	FOpenGLRenderInterface::Unlocked
//
void FOpenGLRenderInterface::Unlocked()
{
	guard(FOpenGLRenderInterface::Unlocked);

	Viewport = NULL;

	// Restore initial state.
	PopState();
	check(SavedStateIndex == 0);

	unguard;
}


//
//	DE's additions
//

//
//	The caller-filled dynamic buffers of the 2226 interface (Legend's UI and particle renderers): the caller
//	locks a stream, writes its vertices and indices where the lock points, unlocks both and sets the vertex
//	shader. The lock hands out memory of the driver's own; the unlock sends it through the same dynamic buffers
//	SetDynamicStream and SetDynamicIndexBuffer use.
//
//	The callers write FColor as it is in memory (Direct3D's order) and never ask FColor::RenderColor. XMP: the
//	unlock reorders the color components, as FOpenGLVertexStream::Cache does for static streams. Retail: every
//	stream keeps Direct3D's order, as the colour arrays are read (UOpenGLRenderDevice::SwapVertexColors).
//
static TArray<BYTE>	GLockedVertices;
static TArray<BYTE>	GLockedIndices;
static INT			GLockedVertexBase = 0;

// The locked memory as the stream the dynamic vertex buffer reads.
class FOpenGLLockedVertexStream : public FVertexStream
{
public:
	FVertexStream* Source;
	FOpenGLLockedVertexStream( FVertexStream* InSource ) : Source(InSource) {}
	virtual QWORD GetCacheId() { return 0; }
	virtual INT GetRevision() { return 0; }
	virtual INT GetStride() { return Source->GetStride(); }
	virtual INT GetSize() { return GLockedVertices.Num(); }
	virtual UBOOL HintDynamic() { return 1; }
	virtual INT GetComponents(FVertexComponent* Components) { return Source->GetComponents(Components); }
	virtual void GetStreamData(void* Dest) { appMemcpy( Dest, &GLockedVertices(0), GLockedVertices.Num() ); }
	virtual void GetRawStreamData(void** Dest,INT FirstVertex) { *Dest = &GLockedVertices(0) + FirstVertex * Source->GetStride(); }
};

// The locked memory as the index buffer the dynamic index buffer reads.
class FOpenGLLockedIndexBuffer : public FIndexBuffer
{
public:
	FIndexBuffer* Source;
	FOpenGLLockedIndexBuffer( FIndexBuffer* InSource ) : Source(InSource) {}
	virtual QWORD GetCacheId() { return 0; }
	virtual INT GetRevision() { return 0; }
	virtual INT GetSize() { return GLockedIndices.Num(); }
	virtual void GetContents(INDEXDATA* Data) { appMemcpy( Data, &GLockedIndices(0), GLockedIndices.Num() ); }
	virtual INT GetIndexSize() { return Source->GetIndexSize(); }
};

INT FOpenGLRenderInterface::LockDynamicStream(FVertexStream* Stream,BYTE** VertexBufferContents)
{
	guard(FOpenGLRenderInterface::LockDynamicStream);
	INT Size = Abs(Stream->GetSize());
	GLockedVertices.Empty( Size );
	GLockedVertices.Add( Size );
	*VertexBufferContents = &GLockedVertices(0);
	// The base index the caller gets back to hand to UnlockDynamicIndexBuffer; the unlock knows the real one.
	return 0;
	unguard;
}

void FOpenGLRenderInterface::UnlockDynamicStream(FVertexStream* Stream)
{
	guard(FOpenGLRenderInterface::UnlockDynamicStream);

	INT Stride = Stream->GetStride();
#if !U2_RETAIL
	// Direct3D's color order to OpenGL's.
	FVertexComponent Components[MAX_VERTEX_COMPONENTS];
	INT NumComponents = Stream->GetComponents( Components );
	INT Offset = 0;
	for( INT i=0; i<NumComponents; i++ )
	{
		switch( Components[i].Type )
		{
		case CT_Float4:	Offset += 4*4; break;
		case CT_Float3:	Offset += 3*4; break;
		case CT_Float2:	Offset += 2*4; break;
		case CT_Float1:	Offset += 1*4; break;
		case CT_Color:
			for( INT Vertex=Offset; Vertex+4<=GLockedVertices.Num(); Vertex+=Stride )
				Exchange( GLockedVertices(Vertex), GLockedVertices(Vertex+2) );
			Offset += 4;
			break;
		}
	}
#endif

	// The same path as SetDynamicStream, vertex shader left to SetVertexShader.
	if(!RenDev->DynamicVertexStream)
	{
		if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamARB_VBO(RenDev,NULL,true);
		else
		if( RenDev->SUPPORTS_GL_ATI_vertex_array_object )
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamATI_VAO(RenDev,NULL,true);
		else
			RenDev->DynamicVertexStream = new FOpenGLVertexStreamARB_VA(RenDev,NULL,true);
	}
	FOpenGLLockedVertexStream Locked( Stream );
#if U2_RETAIL
	FOpenGLSwappedColorStream SwappedColors( &Locked );
	GLockedVertexBase = RenDev->DynamicVertexStream->AddVertices( RenDev->SwapVertexColors ? (FVertexStream*) &SwappedColors : &Locked );
#else
	GLockedVertexBase = RenDev->DynamicVertexStream->AddVertices( &Locked );
#endif

	CurrentState->Streams[0]		= RenDev->DynamicVertexStream;
	CurrentState->StreamStrides[0]	= Stride;
	for(INT StreamIndex = 1;StreamIndex < CurrentState->NumStreams;StreamIndex++)
		CurrentState->Streams[StreamIndex] = NULL;
	CurrentState->NumStreams = 1;
	ArraysDirty = 1;

	unguard;
}

INT FOpenGLRenderInterface::LockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,BYTE** IndexBufferContents)
{
	guard(FOpenGLRenderInterface::LockDynamicIndexBuffer);
	check( IndexBuffer->GetIndexSize() == sizeof(_WORD) );
	INT Size = IndexBuffer->GetSize();
	GLockedIndices.Empty( Size );
	GLockedIndices.Add( Size );
	*IndexBufferContents = &GLockedIndices(0);
	// The first index the caller draws from: the unlock puts the indices at the start of the dynamic buffer.
	return 0;
	unguard;
}

void FOpenGLRenderInterface::UnlockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
{
	guard(FOpenGLRenderInterface::UnlockDynamicIndexBuffer);

	if( !RenDev->DynamicIndexBuffer )
	{
		if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferARB_VBO(RenDev,NULL,true);
		else
		if( RenDev->SUPPORTS_GL_ATI_element_array )
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferATI(RenDev,NULL,true);
		else
			RenDev->DynamicIndexBuffer = new FOpenGLIndexBufferARB(RenDev,NULL,true);
	}
	FOpenGLLockedIndexBuffer Locked( IndexBuffer );
	INT First = RenDev->DynamicIndexBuffer->AddIndices( &Locked );
	// The caller already has 0 as its first index (LockDynamicIndexBuffer): a dynamic index buffer that appends
	// (the paths without GL_ARB_vertex_buffer_object) cannot serve a lock.
	if( First != 0 )
		appErrorf(TEXT("OpenGLDrv: dynamic index buffer locks need GL_ARB_vertex_buffer_object"));

	// BaseIndex is what LockDynamicStream returned (0) plus the caller's own offset; the vertices are at GLockedVertexBase.
	CurrentState->IndexBuffer		= RenDev->DynamicIndexBuffer;
	CurrentState->IndexBufferBase	= BaseIndex + GLockedVertexBase;
	ArraysDirty						= 1;

	unguard;
}

void FOpenGLRenderInterface::SetVertexShader(EVertexShader Shader,FVertexStream* Stream)
{
	guard(FOpenGLRenderInterface::SetVertexShader);

	FShaderDeclaration	ShaderDeclaration;
	ShaderDeclaration.NumStreams = 1;
	ShaderDeclaration.Streams[0] = FStreamDeclaration(Stream);

	CurrentState->VertexShader	= RenDev->GetVertexShader(Shader,ShaderDeclaration);
	ArraysDirty					= 1;

	unguard;
}

//
//	FOpenGLRenderInterface::SetPointSprite
//	Retail: the stock D3DDrv sets D3DRS_POINTSPRITEENABLE (0x10010540) and its commit (0x10018410) sends it, so a point
//	is a square textured (0,0)-(1,1) on every stage: GL_ARB_point_sprite with coordinate replacement on each unit.
//	Nothing but the caller turns it off; it affects only points.
//	XMP: its D3DDrv records the request and never sends it to Direct3D (its state commit has no line for
//	RS_POINTSPRITEENABLE): points are drawn untextured there, and here.
//
void FOpenGLRenderInterface::SetPointSprite( UBOOL EnablePointSprite )
{
#if U2_RETAIL
	guard(FOpenGLRenderInterface::SetPointSprite);
	if( RenDev->SUPPORTS_GL_ARB_point_sprite )
	{
		if( EnablePointSprite )
			RenDev->glEnable( GL_POINT_SPRITE_ARB );
		else
			RenDev->glDisable( GL_POINT_SPRITE_ARB );
		for( INT i=0; i<RenDev->NumTextureUnits; i++ )
		{
			RenDev->glActiveTextureARB( GL_TEXTURE0 + i );
			RenDev->glTexEnvi( GL_POINT_SPRITE_ARB, GL_COORD_REPLACE_ARB, EnablePointSprite ? GL_TRUE : GL_FALSE );
		}
		RenDev->glActiveTextureARB( GL_TEXTURE0 );
	}
	unguard;
#endif
}

//
//	FOpenGLRenderInterface::SetPointScale
//	Direct3D's point scale: a point (of size 1, D3DDrv sets none) covers
//	ViewportHeight * sqrt( 1 / (A + B*d + C*d*d) ) pixels at eye distance d. A, B and C are floats passed as DWORDs.
//
void FOpenGLRenderInterface::SetPointScale( UBOOL EnablePointScale, DWORD A, DWORD B, DWORD C )
{
	guard(FOpenGLRenderInterface::SetPointScale);
	GLfloat Attenuation[3] = { 1.f, 0.f, 0.f };
	if( EnablePointScale )
	{
		Attenuation[0] = *(FLOAT*)&A;
		Attenuation[1] = *(FLOAT*)&B;
		Attenuation[2] = *(FLOAT*)&C;
	}
	if( RenDev->SUPPORTS_GL_ARB_point_parameters )
		RenDev->glPointParameterfvARB( GL_POINT_DISTANCE_ATTENUATION_ARB, Attenuation );
	RenDev->glPointSize( EnablePointScale && RenDev->SUPPORTS_GL_ARB_point_parameters ? Max( 1, CurrentState->ViewportHeight ) : 1.f );
	unguard;
}

//
//	FOpenGLRenderInterface::LockDynBuffer
//
INT FOpenGLRenderInterface::LockDynBuffer(BYTE** pOutBuffer, int numVerts, int stride, DWORD componentFlags)
{
    guard( FOpenGLRenderInterface::LockDynBuffer );
    if ( numVerts == 0 )
	{
		(*pOutBuffer) = NULL;
		return 0;
	}

    if( numVerts >= RenDev->DE_QuadIndexBuffer.MaxVertIndex ) // prevent quad index overflow
        numVerts = RenDev->DE_QuadIndexBuffer.MaxVertIndex-1;

    RenDev->DE_DynamicVertexStream.Init( pOutBuffer, numVerts, stride, componentFlags );
	return numVerts;
	unguard;
}

//
//	FOpenGLRenderInterface::UnlockDynBuffer
//
INT FOpenGLRenderInterface::UnlockDynBuffer( void )
{
	INT first = SetDynamicStream(VS_FixedFunction,&RenDev->DE_DynamicVertexStream);
	return first;
}

//
//	FOpenGLRenderInterface::DrawDynQuads
//
void FOpenGLRenderInterface::DrawDynQuads(INT NumPrimitives)
{
	guard(FOpenGLRenderInterface::DrawDynQuads);
	
	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if (!NumPrimitives)
		return;

    INT first = UnlockDynBuffer();
    SetIndexBuffer( &RenDev->DE_QuadIndexBuffer, first );
	DrawPrimitive( PT_TriangleList, 0, NumPrimitives * 2, 0, NumPrimitives * 4 - 1 );
	
	unguard;
}

//
//	FOpenGLRenderInterface::DrawQuads
//
void FOpenGLRenderInterface::DrawQuads(INT FirstVertex, INT NumPrimitives)
{
	guard(FOpenGLRenderInterface::DrawQuads);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if (!NumPrimitives)
		return;

	SetIndexBuffer( &RenDev->DE_QuadIndexBuffer, FirstVertex );
    DrawPrimitive( PT_TriangleList, 0, NumPrimitives * 2, 0, NumPrimitives * 4 - 1 );
	
	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

