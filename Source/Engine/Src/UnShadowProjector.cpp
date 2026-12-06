/*=============================================================================
	UnShaderProjector.cpp: Projected shadow rendering code.
	Copyright 2002 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

#include "EnginePrivate.h"

IMPLEMENT_CLASS(UShadowBitmapMaterial);

#if U2_RETAIL
//
//	Legend's pool of the temporary render targets a shadow is drawn into before it is blurred: one square target
//	per size, shared by all shadow materials of that size and counted (stock: a TMap at 0x10760fc0 made on first
//	use, 0x1042c020; get 0x1042c080, release 0x1042c140).
//

struct FShadowTempTarget
{
	FAuxRenderTarget*	RenderTarget;
	INT					RefCount;
};

static TMap<INT,FShadowTempTarget>& ShadowTempTargets()
{
	static TMap<INT,FShadowTempTarget> Targets;
	return Targets;
}

static FAuxRenderTarget* GetShadowTempTarget(INT Size,ETextureFormat Format)
{
	FShadowTempTarget* Info = ShadowTempTargets().Find(Size);
	if(Info)
	{
		Info->RefCount++;
		return Info->RenderTarget;
	}
	FShadowTempTarget NewInfo;
	NewInfo.RenderTarget = new FAuxRenderTarget(Size,Size,Format);
	NewInfo.RefCount = 1;
	ShadowTempTargets().Set(Size,NewInfo);
	return NewInfo.RenderTarget;
}

static void ReleaseShadowTempTarget(FAuxRenderTarget* RenderTarget)
{
	INT Size = RenderTarget->GetWidth();
	FShadowTempTarget* Info = ShadowTempTargets().Find(Size);
	check(Info!=NULL);
	if(--Info->RefCount == 0)
	{
		appFree(Info->RenderTarget);	// (the stock frees the memory only, no destructor)
		ShadowTempTargets().Remove(Size);
	}
}
#endif

//
//	UShadowBitmapMaterial::Destroy
//

void UShadowBitmapMaterial::Destroy()
{
	guard(UShadowBitmapMaterial::Destroy);

	FAuxRenderTarget*&	ShadowTexture = *(FAuxRenderTarget**)&TextureInterfaces[0];
	FAuxRenderTarget*&	TempRenderTarget = *(FAuxRenderTarget**)&TextureInterfaces[1];

#if U2_RETAIL
	// Stock 0x1042c1a0: the shadow texture's memory is freed (no destructor), the temporary target goes back to the
	// shared pool.
	if(ShadowTexture)
	{
		appFree(ShadowTexture);
		ShadowTexture = NULL;
	}

	if(TempRenderTarget)
	{
		ReleaseShadowTempTarget(TempRenderTarget);
		TempRenderTarget = NULL;
	}
#else
	if(ShadowTexture)
	{
		delete ShadowTexture;
		ShadowTexture = NULL;
	}

	if(TempRenderTarget)
	{
		delete TempRenderTarget;
		TempRenderTarget = NULL;
	}
#endif

	Super::Destroy();

#if U2_RETAIL
	unguard;
}

//
//	UShadowBitmapMaterial::SetRes (retail only, stock 0x1030a4b0) - the square size of the shadow's texture.
//

void UShadowBitmapMaterial::SetRes(INT Res)
{
	USize = VSize = UClamp = VClamp = Res;
}

void UShadowBitmapMaterial::execSetRes( FFrame& Stack, RESULT_DECL )
{
	guard(UShadowBitmapMaterial::execSetRes);
	P_GET_INT(Res);
	P_FINISH;
	SetRes(Res);
	unguard;
}

//
//	UShadowBitmapMaterial::GetShadowLocation (retail only, stock 0x1042b9d0) - the point the shadow is taken at:
//	five units above the actor, or the first node of its Golem mesh.
//

FVector UShadowBitmapMaterial::GetShadowLocation()
{
	guard(UShadowBitmapMaterial::GetShadowLocation);

	FVector	Result = ShadowActor->Location + FVector(0,0,5);

	if(ShadowActor->DrawType == DT_Mesh && ShadowActor->Mesh)
	{
		ULegendMeshInstance*	MeshInstance = Cast<ULegendMeshInstance>(ShadowActor->Mesh->MeshGetInstance(ShadowActor));

		if(MeshInstance)
		{
			HMeshNode	Node = MeshInstance->GetNodeIndexed(0,0);

			if(Node)
				Result = MeshInstance->NodeGetTranslation(Node,(EMeshNodeRelType)0);
		}
	}

	return Result;

	unguard;
}

void UShadowBitmapMaterial::execGetShadowLocation( FFrame& Stack, RESULT_DECL )
{
	guard(UShadowBitmapMaterial::execGetShadowLocation);
	P_FINISH;
	*(FVector*)Result = GetShadowLocation();
#endif
	unguard;
}

//
//	UShadowBitmapMaterial::GetRenderInterface
//

FBaseTexture* UShadowBitmapMaterial::GetRenderInterface()
{
	static FSolidColorTexture	InvalidShadowTexture(FColor(127,127,127));

	if(Invalid)
		return &InvalidShadowTexture;
	else
		return *(FBaseTexture**)&TextureInterfaces[0];
}

//
//	FShadowBitmapRenderInterface
//

class FShadowBitmapRenderInterface : public FRenderInterface
{
public:

	BYTE				Darkness;
	FRenderInterface*	RI;

	// Constructor/destructor.

	FShadowBitmapRenderInterface(FRenderInterface* InRI,BYTE InDarkness)
	{
		RI = InRI;
		Darkness = InDarkness;

		RI->PushState();
		RI->EnableLighting(0,0);
#if U2_RETAIL
		RI->SetAmbientLight(FColor(0,0,0,255));	// (stock 0x1042b7e0)
#endif
	}

	~FShadowBitmapRenderInterface()
	{
		RI->PopState();
	}

	// FRenderInterface interface.

	virtual void PushState()
	{
		RI->PushState();
	}

	virtual void PopState()
	{
		RI->PopState();
	}

	virtual UBOOL SetRenderTarget(FRenderTarget* RenderTarget)
	{
		return RI->SetRenderTarget(RenderTarget);
	}

	virtual void SetViewport(INT X,INT Y,INT Width,INT Height)
	{
		RI->SetViewport(X,Y,Width,Height);
	}

	virtual void Clear(UBOOL UseColor,FColor Color,UBOOL UseDepth,FLOAT Depth,UBOOL UseStencil,DWORD Stencil)
	{
		RI->Clear(UseColor,Color,UseDepth,Depth,UseStencil,Stencil);
	}

	virtual void PushHit(const BYTE* Data,INT Count)
	{
		RI->PushHit(Data,Count);
	}

	virtual void PopHit(INT Count,UBOOL Force)
	{
		RI->PopHit(Count,Force);
	}

	virtual void SetCullMode(ECullMode CullMode)
	{
	}

	virtual void SetAmbientLight(FColor Color)
	{
	}

	virtual void EnableLighting(UBOOL UseDynamic,UBOOL UseStatic,UBOOL Modulate2X,FBaseTexture* LightMap,UBOOL LightingOnly,FSphere LitSphere)
	{
	}

	virtual void SetLight(INT LightIndex,FDynamicLight* Light,FLOAT scale)
	{
	}

	virtual void SetNPatchTesselation( FLOAT Tesselation )
	{
	}

	virtual void SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color)
	{
	}

	virtual void SetGlobalColor(FColor Color)
	{
	}

	virtual void SetTransform(ETransformType Type,FMatrix Matrix)
	{
		RI->SetTransform(Type,Matrix);
	}

	virtual void SetZBias(INT ZBias)
	{
		RI->SetZBias(ZBias);
	}

	virtual void SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask)
	{
		RI->SetStencilOp(Test,Ref,Mask,FailOp,ZFailOp,PassOp,WriteMask);
	}

	virtual void SetPrecacheMode( EPrecacheMode PrecacheMode )
	{
		RI->SetPrecacheMode( PrecacheMode );
	}

#if U2_RETAIL
	virtual void SetMaterial(UMaterial* Material,FString* ErrorString,UMaterial** ErrorMaterial)
#else
	virtual void SetMaterial(UMaterial* Material,FString* ErrorString,UMaterial** ErrorMaterial,INT* NumPasses)
#endif
	{
		UShader*	Shader = Cast<UShader>(Material);

		DECLARE_STATIC_UOBJECT(
			UConstantColor,
			ShadowColor,
			{
			}
			);

		ShadowColor->Color = FColor(128,128,128,255 - Darkness);

		if(Shader)
		{
			DECLARE_STATIC_UOBJECT(
				UShader,
				ShadowShader,
				{
				}
				);

			ShadowShader->Diffuse = ShadowColor;
			ShadowShader->Opacity = Shader->Opacity;

			RI->SetMaterial(ShadowShader);
		}
		else
			RI->SetMaterial(ShadowColor);
	}

	virtual INT SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams)
	{
		return RI->SetVertexStreams(Shader,Streams,NumStreams);
	}

	virtual INT SetDynamicStream(EVertexShader Shader,FVertexStream* Stream)
	{
		return RI->SetDynamicStream(Shader,Stream);
	}

	virtual INT SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
	{
		return RI->SetIndexBuffer(IndexBuffer,BaseIndex);
	}

	virtual INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
	{
		return RI->SetDynamicIndexBuffer(IndexBuffer,BaseIndex);
	}

	virtual INT LockDynamicStream(FVertexStream* Stream,BYTE** VertexBufferContents)
	{
		return RI->LockDynamicStream(Stream,VertexBufferContents);
	}
	virtual void UnlockDynamicStream(FVertexStream* Stream)
	{
		RI->UnlockDynamicStream(Stream);
	}

	virtual INT LockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,BYTE** IndexBufferContents)
	{
		return RI->LockDynamicIndexBuffer(IndexBuffer,IndexBufferContents);
	}
	virtual void UnlockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
	{
		RI->UnlockDynamicIndexBuffer(IndexBuffer,BaseIndex);
	}

	virtual void SetVertexShader(EVertexShader Shader,FVertexStream* Stream)
	{
		RI->SetVertexShader(Shader,Stream);
	}

	virtual void DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex = INDEX_NONE,INT MaxIndex = INDEX_NONE)
	{
		RI->DrawPrimitive(PrimitiveType,FirstIndex,NumPrimitives,MinIndex,MaxIndex);
	}

	// (Retail only: Legend's dynamic streams and the Golem mesh draw; passed on as they come.)
#if U2_RETAIL
	virtual INT LockDynamicStreamEx( TArray<FVertexStream*>* Streams, INT FirstVertex, INT NumVertices, TArray<BYTE*>* OutData, UBOOL* OutDiscarded, UBOOL bNoOverwrite )
	{
		return RI->LockDynamicStreamEx( Streams, FirstVertex, NumVertices, OutData, OutDiscarded, bNoOverwrite );
	}

	virtual void UnlockDynamicStreamEx( TArray<FVertexStream*>* Streams )
	{
		RI->UnlockDynamicStreamEx( Streams );
	}

	virtual void SetVertexShaderEx( EVertexShader Shader, TArray<FVertexStream*>* Streams )
	{
		RI->SetVertexShaderEx( Shader, Streams );
	}

	virtual void DrawGolemMesh( class ULegendMeshInstance* Instance, FLOAT Detail, FVector LightDirection, DWORD Flags, INT* OutTriangles )
	{
		RI->DrawGolemMesh( Instance, Detail, LightDirection, Flags, OutTriangles );
	}
#endif

	virtual void SetPointSprite( UBOOL EnablePointSprite )
	{
		RI->SetPointSprite( EnablePointSprite );
	}

	virtual void SetPointScale( UBOOL EnablePointScale, DWORD A, DWORD B, DWORD C )
	{
		RI->SetPointScale( EnablePointScale, A, B, C );
	}
};

//
//  FShadowSceneNode
//
class ENGINE_API FShadowSceneNode : public FActorSceneNode
{
public:

	// Constructor.
#if U2_RETAIL
    FShadowSceneNode(UViewport* InViewport,AActor* InActor,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FActorSceneNode(InViewport,InActor,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#else
    FShadowSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget,AActor* InActor,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FActorSceneNode(InViewport,InRenderTarget,InActor,CameraActor,CameraLocation,CameraRotation,CameraFOV)
#endif
    {
    }

    virtual UBOOL FilterAttachment(AActor* AttachedActor)
    {
        if( AttachedActor && !AttachedActor->bActorShadows )
            return 0;
        return FActorSceneNode::FilterAttachment(AttachedActor);
#if !U2_RETAIL
    }

	virtual FSceneNode* GetLodSceneNode()
	{
		if(Viewport->LodSceneNode)
			return Viewport->LodSceneNode;
		else
			return this;
#endif
    }

};

//
//	UShadowBitmapMaterial::Get
//

#if !U2_RETAIL
// (CE Engine.dll 0x104cfcd0)
#endif
UBitmapMaterial* UShadowBitmapMaterial::Get(FTime Time,UViewport* Viewport)
{
	guard(UShadowBitmapMaterial::Get);

#if U2_RETAIL
	// Stock 0x1042c240 (Legend's version): render targets made while the viewport precaches (halving the size
	// until the device takes them), the temporary target from a shared pool, the shadow blurred only when
	// bBlurShadow, then the edge filter; the viewport's show flags are left alone.
	FAuxRenderTarget*&	ShadowTexture = *(FAuxRenderTarget**)&TextureInterfaces[0];
	FAuxRenderTarget*&	TempRenderTarget = *(FAuxRenderTarget**)&TextureInterfaces[1];

	if( bBlobShadow )
		return BlobShadow;

	if( Viewport->Precaching )
	{
		FRenderInterface* RI = Viewport->RI;
		Invalid = 1;
		while( Invalid )
		{
			if( USize < 64 )
			{
				if( TempRenderTarget )
				{
					ReleaseShadowTempTarget(TempRenderTarget);
					TempRenderTarget = NULL;
				}
				if( ShadowTexture )
				{
					appFree(ShadowTexture);
					ShadowTexture = NULL;
				}
				return BlobShadow;
			}
			RI->PushState();
			if( TempRenderTarget && (TempRenderTarget->GetWidth() != USize || TempRenderTarget->GetHeight() != VSize) )
			{
				ReleaseShadowTempTarget(TempRenderTarget);
				TempRenderTarget = NULL;
			}
			if( !TempRenderTarget )
				TempRenderTarget = GetShadowTempTarget(USize,(ETextureFormat)Format);
			if( ShadowTexture && (ShadowTexture->GetWidth() != USize || ShadowTexture->GetHeight() != VSize) )
			{
				appFree(ShadowTexture);
				ShadowTexture = NULL;
			}
			if( !ShadowTexture )
				ShadowTexture = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);
			if( RI->SetRenderTarget(TempRenderTarget) && RI->SetRenderTarget(ShadowTexture) )
			{
				Invalid = 0;
				RI->PopState();
			}
			else
			{
				SetRes(USize >> 1);
				RI->PopState();
			}
		}
		return this;
	}

	if( Invalid && USize > 64 )
	{
		SetRes(USize >> 1);
		Invalid = 0;
	}
	if( Invalid )
		return BlobShadow;

	if( Dirty && ShadowActor )
	{
		FLOAT				SavedLastRenderTime = ShadowActor->LastRenderTime;
		FRenderInterface*	RI = Viewport->RI;
		AActor*				CameraActor = Viewport->Actor;
		FVector				SavedLocation = CameraActor->Location;
		FRotator			SavedRotation = CameraActor->Rotation;
		INT					SavedSizeX = Viewport->SizeX,
							SavedSizeY = Viewport->SizeY;
		FLOAT				SavedScaleX = Viewport->ScaleX,
							SavedScaleY = Viewport->ScaleY;
		DWORD				SavedShowFlags = Viewport->Actor->ShowFlags;
		UBOOL				SavedCinematics = Viewport->bRenderCinematics;
		FVector				CameraLocation;
		FRotator			CameraRotation;
		FLOAT				FovBias = 1.0f;

		if( CameraActor )
		{
			CameraLocation = CameraActor->Location;
			CameraRotation = CameraActor->Rotation;
			FovBias = appTan( Viewport->Actor->FovAngle*(PI/360.f) );
			Viewport->Actor->eventPlayerCalcView(CameraActor,CameraLocation,CameraRotation);
		}

		FVector ShadowLocation = ShadowActor->Location;

		Viewport->Actor->Location = FrustumOrigin;
		Viewport->Actor->Rotation = (-LightDirection).Rotation();
		Viewport->SizeX = USize;
		Viewport->SizeY = VSize;
		Viewport->ScaleY = 1.0f;
		Viewport->ScaleX = 1.0f;
		Viewport->bRenderCinematics = 0;

		// Render the shadow into the temporary texture.

		RI->PushState();

		if( TempRenderTarget && (TempRenderTarget->GetWidth() != USize || TempRenderTarget->GetHeight() != VSize) )
		{
			ReleaseShadowTempTarget(TempRenderTarget);
			TempRenderTarget = NULL;
		}
		if( !TempRenderTarget )
			TempRenderTarget = GetShadowTempTarget(USize,(ETextureFormat)Format);

		if( RI->SetRenderTarget(TempRenderTarget) )
		{
			// Distance fade.
			DOUBLE ShadowAtten = 1.0;
			if( CameraActor && CullDistance > 0.0f )
			{
				FLOAT Distance = (ShadowLocation - CameraLocation).Size();
				ShadowAtten = 1.0 - Clamp( appPow( Distance*FovBias/CullDistance, 2.0 ), 0.0, 1.0 );
			}

			FShadowBitmapRenderInterface	ShadowRI(RI,(BYTE)(INT)(ShadowDarkness * ShadowAtten));
			FShadowSceneNode				SceneNode(Viewport,ShadowActor,Viewport->Actor,Viewport->Actor->Location,Viewport->Actor->Rotation,LightFOV);

			RI->Clear(1,FColor(128,128,128,255),1,1.0f,1,~DEPTH_COMPLEXITY_MASK(Viewport));
			SceneNode.Render(&ShadowRI);

			RI->PopState();

			// Blur the shadow into the shadow texture.

			RI->PushState();

			if( ShadowTexture && (ShadowTexture->GetWidth() != USize || ShadowTexture->GetHeight() != VSize) )
			{
				appFree(ShadowTexture);	// (stock: operator delete, the memory only)
				ShadowTexture = NULL;
			}
			if( !ShadowTexture )
				ShadowTexture = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);

			if( RI->SetRenderTarget(ShadowTexture) )
			{
				RI->Clear( 1, FColor(0,0,0) );

				FLOAT	Filter[3][3] =
				{
					{ 1, 1, 1 },
					{ 1, 1, 1 },
					{ 1, 1, 1 }
				};
				FLOAT	FilterSum = 0.0f;

				for(INT Y = 0;Y < 3;Y++)
					for(INT X = 0;X < 3;X++)
						FilterSum += Filter[X][Y];

				DECLARE_STATIC_UOBJECT(
					UProxyBitmapMaterial,
					ShadowProxyMaterial,
					{
					}
					);

				ShadowProxyMaterial->SetTextureInterface(TempRenderTarget);

				DECLARE_STATIC_UOBJECT(
					UFinalBlend,
					BlurBlend,
					{
						BlurBlend->FrameBufferBlending = FB_ShadowBlend;
						BlurBlend->Material = ShadowProxyMaterial;
						BlurBlend->ZWrite = 0;
						BlurBlend->ZTest = 0;
					}
					);

				RI->EnableLighting(0,1);

				if( bBlurShadow )
				{
					for(INT I = 0;I < 3;I++)
						for(INT J = 0;J < 3;J++)
							FCanvasUtil(Viewport,RI).DrawTile(
								0,
								0,
								USize,
								VSize,
								1.5f - J * 1.5f,
								1.5f - I * 1.5f,
								USize - J * 1.5f + 1.5f,
								VSize - I * 1.5f + 1.5f,
								1.0f,
								BlurBlend,
								FColor(FPlane(1,1,1,(&Filter[0][0])[I + J * 3] / FilterSum))
								);
				}
				else
					FCanvasUtil(Viewport,RI).DrawTile(0,0,USize,VSize,0,0,USize,VSize,1.0f,BlurBlend,FColor(FPlane(1,1,1,1)));

				if( EdgeFilter )
				{
					DECLARE_STATIC_UOBJECT(
						UFinalBlend,
						EdgeBlend,
						{
							EdgeBlend->FrameBufferBlending = FB_AlphaBlend;
							EdgeBlend->Material = EdgeFilter;
							EdgeBlend->AlphaTest = 1;
							EdgeBlend->AlphaRef = 0;
							EdgeBlend->ZWrite = 0;
							EdgeBlend->ZTest = 0;
						}
						);
					FCanvasUtil(Viewport,RI).DrawTile(0,0,USize,VSize,0,0,EdgeFilter->USize,EdgeFilter->VSize,1.0f,EdgeBlend,FColor(FPlane(1,1,1,1)));
				}

				// Let go of the temporary target.
				ShadowProxyMaterial->SetTextureInterface(BlobShadow->GetRenderInterface());
				RI->SetMaterial(NULL);

				Invalid = 0;
			}
			else
				Invalid = 1;
		}
		else
			Invalid = 1;

		RI->PopState();

		Viewport->Actor->Location = SavedLocation;
		Viewport->Actor->Rotation = SavedRotation;
		Viewport->SizeX = SavedSizeX;
		Viewport->SizeY = SavedSizeY;
		Viewport->ScaleX = SavedScaleX;
		Viewport->ScaleY = SavedScaleY;
		Viewport->bRenderCinematics = SavedCinematics;
		Viewport->Actor->ShowFlags = SavedShowFlags;

		Dirty = 0;
		ShadowActor->LastRenderTime = SavedLastRenderTime;
	}

	if( Invalid )
		return BlobShadow;
	return this;
#else
	//!!vogel: Only blob shadows with OpenGL.
	if( bBlobShadow || Invalid || GIsOpenGL || GIsPixomatic )
		return BlobShadow;

	if(Dirty && ShadowActor) 
	{
	    FLOAT SavedLastRenderTime = ShadowActor->LastRenderTime; 
	    
		FRenderInterface*	RI = Viewport->RI;
		FAuxRenderTarget*&	ShadowTexture = *(FAuxRenderTarget**)&TextureInterfaces[0];
		FAuxRenderTarget*&	TempRenderTarget = *(FAuxRenderTarget**)&TextureInterfaces[1];

		FVector		SavedLocation = Viewport->Actor->Location;
		FRotator	SavedRotation = Viewport->Actor->Rotation;
		INT			SavedSizeX = Viewport->SizeX,
					SavedSizeY = Viewport->SizeY;
		FLOAT		SavedScaleX = Viewport->ScaleX,
					SavedScaleY = Viewport->ScaleY;
		DWORD		SavedShowFlags = Viewport->Actor->ShowFlags;
		UBOOL		SavedCinematics = Viewport->bRenderCinematics;

        AActor*		CameraActor = Viewport->Actor;
	    FVector		CameraLocation;
	    FRotator	CameraRotation;
        FLOAT FovBias  = 1.0f;
        if( CameraActor )
        {
            CameraLocation = CameraActor->Location;
            CameraRotation = CameraActor->Rotation;
            FovBias = appTan( Viewport->Actor->FovAngle*(PI/360.f) );
            Viewport->Actor->eventPlayerCalcView(CameraActor,CameraLocation,CameraRotation);
        }

		// (Retail, stock 0x1042c240: the frustum's origin is the material's own - the script sets it, from
		// GetShadowLocation - and the fade is measured from the actor's place.)
		USkeletalMeshInstance*	MeshInstance = (ShadowActor->DrawType == DT_Mesh && ShadowActor->Mesh) ? Cast<USkeletalMeshInstance>(ShadowActor->Mesh->MeshGetInstance(ShadowActor)) : NULL;

		FVector ShadowLocation = MeshInstance ? MeshInstance->GetBoneCoords(0).Origin : ShadowActor->Location + FVector(0,0,5),
				FrustumOrigin = ShadowLocation + LightDirection * LightDistance;

		// A vehicle's shadow comes from its root bone moved by its SpawnOffset (turned with the vehicle).
		if( ShadowActor->IsA(AVehicle::StaticClass()) )
		{
			ShadowLocation = Cast<AVehicle>(ShadowActor)->SpawnOffset.TransformVectorBy(GMath.UnitCoords * ShadowActor->Rotation) + MeshInstance->GetBoneCoords(0).Origin;
			FrustumOrigin = ShadowLocation + LightDirection * LightDistance;
		}

		Viewport->Actor->Location = FrustumOrigin;
		Viewport->Actor->Rotation = (-LightDirection).Rotation();
		// (Retail: the scene node and the canvas take their size from the viewport, so it is given the
		// shadow texture's for the time of the drawing - stock UShadowBitmapMaterial::Get, 0x1042b9xx.)
		Viewport->ScaleX = Viewport->ScaleY = 1.0f;
		Viewport->bRenderCinematics = 0;
		Viewport->Actor->ShowFlags &= ~SHOW_Projectors;

		// Render the shadow into a temporary texture.

		RI->PushState();

		if(!TempRenderTarget)
			TempRenderTarget = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);

		if(RI->SetRenderTarget(TempRenderTarget))
		{
			// distance fade shadows
            float ShadowAtten = 1.0f;
            if( CameraActor && CullDistance > 0.0f )
            {
                float effectiveDist = (ShadowLocation - CameraLocation).Size() * FovBias;
                float distRatio = effectiveDist / CullDistance;
                ShadowAtten = 1.0f-Clamp(appPow(distRatio,2.0f), 0.0, 1.0);
            }

			// Render the actor into the shadow texture.

			FShadowBitmapRenderInterface	ShadowRI(RI,ShadowDarkness * ShadowAtten);
			FShadowSceneNode				SceneNode(Viewport,TempRenderTarget,ShadowActor,Viewport->Actor,Viewport->Actor->Location,Viewport->Actor->Rotation,LightFOV);

			RI->Clear(1,FColor(128,128,128,255),1,1.0f,1,~DEPTH_COMPLEXITY_MASK(Viewport));
			SceneNode.Render(&ShadowRI); 

			RI->PopState();

			// Blur the shadow into the shadow texture.

			RI->PushState();

			if(!ShadowTexture)
				ShadowTexture = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);

			if(RI->SetRenderTarget(ShadowTexture))
			{
				RI->Clear( 1, FColor(0,0,0) );

				FLOAT	Filter[3][3] = 
				{
					{ 1, 1, 1 },
					{ 1, 1, 1 },
					{ 1, 1, 1 }
				};
				FLOAT	FilterSum = 0.0f;

				for(INT Y = 0;Y < 3;Y++)
					for(INT X = 0;X < 3;X++)
						FilterSum += Filter[X][Y];

				DECLARE_STATIC_UOBJECT(
					UProxyBitmapMaterial,
					ShadowBitmapMaterial,
					{
					}
					);

				ShadowBitmapMaterial->SetTextureInterface(TempRenderTarget);

				DECLARE_STATIC_UOBJECT(
					UFinalBlend,
					BlurBlend,
					{
						BlurBlend->FrameBufferBlending = FB_ShadowBlend;
						BlurBlend->Material = ShadowBitmapMaterial;
						BlurBlend->ZWrite = 0;
						BlurBlend->ZTest = 0;
					}
					);

				RI->EnableLighting(0,1);

				for(INT Y = 0;Y < 3;Y++)
					for(INT X = 0;X < 3;X++)
						FCanvasUtil(ShadowTexture,RI).DrawTile(
							0,
							0,
							USize,
							VSize,
							-X * 1.5f + 1 * 1.5f,
							-Y * 1.5f + 1 * 1.5f,
							-X * 1.5f + USize + 1 * 1.5f,
							-Y * 1.5f + VSize + 1 * 1.5f,
							1.0f,
							BlurBlend,
							FColor(FPlane(1,1,1,Filter[X][Y] / FilterSum))
							);

				RI->SetMaterial(NULL);

				Invalid = 0;
			}
			else
				Invalid = 1;
		}
		else
			Invalid = 1;

		RI->PopState();

		Viewport->Actor->Location = SavedLocation;
		Viewport->Actor->Rotation = SavedRotation;
		Viewport->SizeX = SavedSizeX;
		Viewport->SizeY = SavedSizeY;
		Viewport->ScaleX = SavedScaleX;
		Viewport->ScaleY = SavedScaleY;
		Viewport->bRenderCinematics = SavedCinematics;
		Viewport->Actor->ShowFlags = SavedShowFlags;

		Dirty = 0;
    	ShadowActor->LastRenderTime = SavedLastRenderTime; 
	}

	if( Invalid )
		return BlobShadow;
	else
		return this;
#endif

	unguard;
}

