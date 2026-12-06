/*=============================================================================
	UnProjector.h: Projected textures & Decals
	Copyright 2000 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

#define DECALREMOVETIME 1.f

class AProjector;

enum EProjectorFlags
{
	PRF_Projected		= 0x01,
	PRF_ProjectOnUnlit	= 0x02,
	PRF_Gradient		= 0x04,
	PRF_ProjectOnAlpha  = 0x08,
	PRF_ProjectOnBackfaces	= 0x10
};

struct FProjectorRenderInfo
{
	AProjector*			Projector;			// May not be valid.
	INT					ReferenceCount;		// Number of surfaces, actors etc referencing this data structure
	DOUBLE				LastRenderTime;		// Time of last render
	DOUBLE				Expires;			// Time the projector can be removed, 0 = never
	UMaterial*			Material;			// 0x1c (retail: the object starts with a function table; no highlight or use target)
#if !U2_RETAIL
	UMaterial*			Highlight;
#endif
	UTexture*			GradientTexture;
#if !U2_RETAIL
	AActor*				UseTarget;
#endif

	BYTE				MaterialBlendingOp,
						FrameBufferBlendingOp;
	FMatrix				Matrix,
						InverseMatrix;
	FVector				BoundingBoxCenter,
						BoundingBoxExtent;
	FPlane				FrustumPlanes[6];
	FMatrix				GradientMatrix;
	DWORD				ProjectorFlags;

	FProjectorRenderInfo( AProjector* InProjector, FLOAT InExpires = 0 );
#if U2_RETAIL
	virtual ~FProjectorRenderInfo()
#else
	~FProjectorRenderInfo()
#endif
	{
		check(ReferenceCount==0);
	}
	inline FProjectorRenderInfo* AddReference()
	{
		ReferenceCount++;
		return this;
	}
	inline void RemoveReference()
	{
		if( --ReferenceCount == 0 )
			delete this;
	}
	inline UBOOL Render( DOUBLE Now )
	{
#if !U2_RETAIL
        if( 
			Expires!=0 
		&&  (		UTexture::__Client->Decals==0 
				||	UTexture::__Client->Projectors==0 
				||	UTexture::__Client->Engine->GRenDev->SupportsZBIAS==0
			) 
		)
        {
            RemoveReference();
			return 0;
        }
#endif
		// (As the stock code has it inline, e.g. in ATerrainInfo::Render: a projector that never expires is
		// always drawn; one that does is dropped when its time is over or when it was last drawn too long ago.)
		if( Expires!=0 && (Expires<=Now || (LastRenderTime!=0.0f && (Now-LastRenderTime>DECALREMOVETIME))) )
		{
			RemoveReference();
			return 0;
		}

		LastRenderTime = Now;
		return 1;
	}
#if U2_RETAIL
	virtual UMaterial* GetMaterial(class FSceneNode* SceneNode,UMaterial* BaseMaterial);
#else
	UMaterial* GetMaterial(class FSceneNode* SceneNode,AActor* Owner,UMaterial* BaseMaterial);
#endif
	
	ENGINE_API friend FArchive& operator<<( FArchive& Ar, FProjectorRenderInfo* Info )
	{
		return Ar << Info->Material << Info->GradientTexture;
	}
};

struct ENGINE_API FStaticProjectorVertex
{
	FVector	WorldPosition;
	FLOAT	Attenuation;
};

struct ENGINE_API FStaticProjectorUV
{
	FLOAT	U,
			V;
};

struct ENGINE_API FStaticProjectorInfo
{
	FProjectorRenderInfo*			RenderInfo;
	UMaterial*						BaseMaterial;
	TArray<FStaticProjectorVertex>	Vertices;
	TArray<FStaticProjectorUV>		BaseUVs;	// Only if RenderInfo->BaseMaterialBlendingOp != PB_None or base material has opacity.
	TArray<_WORD>					Indices;
	UBOOL							TwoSided;

	ENGINE_API friend FArchive& operator<<(FArchive& Ar,FStaticProjectorInfo* ProjectorInfo)
	{
		return Ar << ProjectorInfo->RenderInfo << ProjectorInfo->BaseMaterial;
	}
};

class ENGINE_API UProjectorPrimitive : public UPrimitive
{
	DECLARE_CLASS(UProjectorPrimitive,UPrimitive,0,Engine);

	// UPrimitive interface
#if !U2_RETAIL	// (not in the retail engine: its UPrimitive has no such function; only the fluid surface's primitive has one, of its own)
	XMP_VIRTUAL UBOOL UseCylinderCollision( const AActor* Owner );
#endif
	virtual FBox GetCollisionBoundingBox( const AActor* Owner ) const;
	virtual UBOOL PointCheck
	(
		FCheckResult	&Result,
		AActor			*Actor,
		FVector			Location,
		FVector			Extent,
		DWORD           ExtraNodeFlags
	);
	virtual UBOOL LineCheck
	(
		FCheckResult&	Result,
		AActor*			Owner,
		FVector			End,
		FVector			Start,
		FVector			Extent,
		DWORD           ExtraNodeFlags,
		DWORD			TraceFlags
	);
	virtual void Destroy();
	
#if !U2_RETAIL	// (the retail projector primitive keeps UPrimitive's)
	virtual FVector GetEncroachExtent(AActor* Owner) { return GetCollisionBoundingBox(Owner).GetExtent(); }
	virtual FVector GetEncroachCenter(AActor* Owner) { return GetCollisionBoundingBox(Owner).GetCenter(); }
#endif
};

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

