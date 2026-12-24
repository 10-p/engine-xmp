/*=============================================================================
	UnRenDev.h: 3D rendering device class.

	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.
	Compiled with Visual C++ 4.0. Best viewed with Tabs=4.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#ifndef _UNRENDEV_H_
#define _UNRENDEV_H_

/*
	FRenderInterface
*/

// Cull modes.

enum ECullMode
{
	CM_CW,
	CM_CCW,
	CM_None
};

// Transform types.

enum ETransformType
{
	TT_LocalToWorld,
	TT_WorldToCamera,
	TT_CameraToScreen
};

// Texture coordinate sources.
enum ETexCoordSource
{
	TC_UVStream,
	TC_CameraPosition,
	TC_CameraNormal,
	TC_CameraReflectionVector
};

// Primitive types for DrawPrimitive.

enum EPrimitiveType
{
	PT_TriangleList,
	PT_TriangleStrip,
	PT_TriangleFan,
	PT_PointList,
	PT_LineList
};

// Vertex shaders for SetVertexStreams.

enum EVertexShader
{
	VS_FixedFunction,
	VS_HardwareShaderDefined
};

// Stencil buffer operations.

enum EStencilOp
{
	SO_Keep			= 1,
	SO_Zero			= 2,
	SO_Replace		= 3,
	SO_IncrementSat	= 4,
	SO_DecrementSat	= 5,
	SO_Invert		= 6,
	SO_Increment	= 7,
	SO_Decrement	= 8
};

// Comparison functions.

enum ECompareFunction
{
	CF_Never		= 1,
	CF_Less			= 2,
	CF_Equal		= 3,
	CF_LessEqual	= 4,
	CF_Greater		= 5,
	CF_NotEqual		= 6,
	CF_GreaterEqual	= 7,
	CF_Always		= 8
};

enum EFogState
{
	FS_Store		= 0,
	FS_Restore		= 1,
	FS_Ignore		= 2
};

enum EHardwareEmulationMode
{
	HEM_None		= 0,
	HEM_GeForce1	= 1,
	HEM_XBox		= 2,
};

// Precaching options.
enum EPrecacheMode
{
	PRECACHE_VertexBuffers,
	PRECACHE_All
};

enum EPixoHint
{
	PIXOHINT_Bilinear   = 1,
	PIXOHINT_HUD		= 2,
	PIXOHINT_Skybox		= 4,
	
	PIXOHINT_All		= PIXOHINT_Bilinear | PIXOHINT_HUD | PIXOHINT_Skybox
};

class ENGINE_API FRenderInterface
{
public:

	// The retail FRenderInterface: the 34 slots of the stock D3DDrv.dll's render interface, each identified by the
	// function's own name text and its argument size (tools/re/scripts/VtableNames.java "str:FD3DRenderInterface::SetMaterial").
	// Against XMP's: no SetNPatchTesselation, SetMaterial without the pass count, three "Ex" functions of Legend's
	// dynamic streams and the Golem mesh draw before the point sprite ones, no Pixomatic helpers.
	virtual void PushState() = 0;
	virtual void PopState() = 0;

	virtual UBOOL SetRenderTarget(FRenderTarget* RenderTarget) = 0;
	virtual void SetViewport(INT X,INT Y,INT Width,INT Height) = 0;
	virtual void Clear(UBOOL UseColor = 1,FColor Color = FColor(0,0,0),UBOOL UseDepth = 1,FLOAT Depth = 1.0f,UBOOL UseStencil = 1,DWORD Stencil = 0) = 0;

	virtual void PushHit(const BYTE* Data,INT Count) = 0;
	virtual void PopHit(INT Count,UBOOL Force) = 0;

	virtual void SetCullMode(ECullMode CullMode) = 0;

	virtual void SetAmbientLight(FColor Color) = 0;
	virtual void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic=1, UBOOL Modulate2X=0, FBaseTexture* UseLightmap=NULL, UBOOL LightingOnly=0, FSphere LitSphere=FSphere(FVector(0,0,0),0)) = 0;
	virtual void SetLight(INT LightIndex,class FDynamicLight* Light, FLOAT Scale=1.0f) = 0;
#if !U2_RETAIL
	virtual void SetNPatchTesselation( FLOAT Tesselation ) = 0;
#endif

	virtual void SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color) = 0;
	virtual void SetGlobalColor(FColor Color) = 0;
	virtual void SetTransform(ETransformType Type,FMatrix Matrix) = 0;
#if U2_RETAIL
	virtual void SetMaterial(UMaterial* Material,FString* ErrorString=NULL, UMaterial** ErrorMaterial=NULL) = 0;
#else
	virtual void SetMaterial(UMaterial* Material,FString* ErrorString=NULL, UMaterial** ErrorMaterial=NULL, INT* NumPasses=NULL) = 0;
#endif

	virtual void SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask) = 0;

	virtual void SetPrecacheMode( EPrecacheMode PrecacheMode ) = 0;		// (slot 16: no name text; one argument stored)

	virtual void SetZBias(INT ZBias) = 0;

	virtual INT  SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams) = 0;
	virtual INT SetDynamicStream(EVertexShader Shader,FVertexStream* Stream) = 0;

	virtual INT SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex) = 0;
	virtual INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex) = 0;

	virtual INT LockDynamicStream(FVertexStream* Stream,BYTE** VertexBufferContents) = 0;
	virtual void UnlockDynamicStream(FVertexStream* Stream) = 0;

	virtual INT LockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,BYTE** IndexBufferContents) = 0;
	virtual void UnlockDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex) = 0;

	virtual void SetVertexShader(EVertexShader Shader,FVertexStream* Stream) = 0;

	virtual void DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex = INDEX_NONE,INT MaxIndex = INDEX_NONE) = 0;

	// Retail only: Legend's dynamic streams of several streams at once and the Golem mesh draw. Parameters from what
	// the stock Engine.dll pushes (ULegendMeshInstance::RefreshVertexCache, Render) and the stock D3DDrv.dll's
	// bodies and `ret N` (slots 28 to 31 of its table 0x1001e490: 0x100139f0, 0x10013700, 0x100138e0, 0x100141a0).
	// Slot 28: locks NumVertices vertices from FirstVertex in each stream's dynamic buffer (D3DLOCK_NOOVERWRITE when
	// bNoOverwrite) and gives each stream's pointer in OutData; a buffer made again (its size changed) sets
	// *OutDiscarded and starts at vertex 0. Returns the first vertex used.
#if U2_RETAIL
	virtual INT LockDynamicStreamEx( TArray<FVertexStream*>* Streams, INT FirstVertex, INT NumVertices, TArray<BYTE*>* OutData, UBOOL* OutDiscarded, UBOOL bNoOverwrite ) = 0;	// slot 28
	virtual void UnlockDynamicStreamEx( TArray<FVertexStream*>* Streams ) = 0;		// slot 29: unlocks them and sets them as the stream sources
	virtual void SetVertexShaderEx( EVertexShader Shader, TArray<FVertexStream*>* Streams ) = 0;	// slot 30: a declaration of all the streams' components
	// Slot 31 draws the entity of a Golem mesh instance with the vertices RefreshVertexCache left in the streams:
	// Detail is the level of detail's vertex count over the model's, LightDirection the direction to the first light;
	// Flags 0x200000 wireframe, 0x20 the vertex cache thrashed this frame; *OutTriangles gets the triangles drawn.
	virtual void DrawGolemMesh( class ULegendMeshInstance* Instance, FLOAT Detail, FVector LightDirection, DWORD Flags, INT* OutTriangles ) = 0;
#endif

	virtual void SetPointSprite( UBOOL EnablePointSprite ) = 0;
	virtual void SetPointScale( UBOOL EnablePointScale, DWORD A, DWORD B, DWORD C ) = 0;

	// XMP's; no slots in the retail interface.
#if U2_RETAIL
	void SetNPatchTesselation( FLOAT Tesselation ) {}
	void PixoSetHint(DWORD Hint){}
	void PixoResetHint(DWORD Hint){}
	UTexture* PixoCreateTexture( FRenderTarget* RenderTarget, UBOOL CreateMips ) { return NULL; }
	UBOOL PixoIsVisible( FBox& BoundingBox ){ return 1; }
#else
	virtual void PixoSetHint(DWORD Hint){}
	virtual void PixoResetHint(DWORD Hint){}
	virtual UTexture* PixoCreateTexture( FRenderTarget* RenderTarget, UBOOL CreateMips ) { return NULL; }
	virtual UBOOL PixoIsVisible( FBox& BoundingBox ){ return 1; }
#endif
};

/*
	URenderDevice
*/

enum EDescriptionFlags
{
	RDDESCF_Certified       = 1,
	RDDESCF_Incompatible    = 2,
	RDDESCF_LowDetailWorld  = 4,
	RDDESCF_LowDetailSkins  = 8,
	RDDESCF_LowDetailActors = 16,
};

// Usage types (determine hardware/software shader and buffer choices)
enum EUsageType
{
	UT_Terrain,
	UT_Static,
	UT_Skin,	
	UT_Morphed,
	UT_World
};

//
// FRenderCaps - render device capabilities exposed to the engine
//
struct FRenderCaps
{
	INT MaxSimultaneousTerrainLayers;
	INT MaxMergedTerrainLayers;	// more than 1: the device blends as many layers of an alpha-mapped terrain pass (ATerrainInfo::GenerateMergedPasses)
	INT		PixelShaderVersion;	//!!powervr_aaron: Terrain optimisation code needs to know whether pixel shaders are being used
	UBOOL	HardwareTL;			//!!powervr_aaron: Terrain optimisation code needs to know whether SW TnL is being used

	// set default render caps in constructor
	FRenderCaps()
	:	MaxSimultaneousTerrainLayers(1),
		MaxMergedTerrainLayers(1),
		PixelShaderVersion(0),
		HardwareTL(0)
	{}
};

//
// A low-level 3D rendering device.
//
class ENGINE_API URenderDevice : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(URenderDevice,USubsystem,CLASS_Config,Engine)

	// Variables.
	// (Retail, 188 bytes. The offsets of the variables its script names are checked against the running game:
	// Description 52, DescFlags 64, HighDetailActors 72, DetailTextures 76, UseCompressedLightmaps 92 ... The
	// word at 68 and the two before the padding have no script names: taken to be XMP's TerrainLOD,
	// LowQualityTerrain and SkyboxHack. No SuperHighDetailActors.)
	BYTE			DecompFormat;
	INT				RecommendedLOD;
#if U2_RETAIL
	FString			Description;
	DWORD			DescFlags;
#endif
	DWORD			TerrainLOD;
	BITFIELD		HighDetailActors;
#if !U2_RETAIL
	BITFIELD		SuperHighDetailActors;
#endif
	BITFIELD		DetailTextures;
	BITFIELD		PrecacheOnFlip;
	BITFIELD		SupportsCubemaps;
	BITFIELD		SupportsZBIAS;
	BITFIELD		UseCompressedLightmaps;
	BITFIELD		UseStencil;
	BITFIELD		Use16bit;
	BITFIELD		Use16bitTextures;
	BITFIELD		IsVoodoo3;
	BITFIELD		Is3dfx;
	BITFIELD		LowQualityTerrain;
	BITFIELD		SkyboxHack;
	BITFIELD		Pad1[8];
	DWORD			Pad0[8];

	// Constructors.
	void StaticConstructor();

	// URenderDevice low-level functions that drivers must implement.
	virtual UBOOL Init()=0;
#if U2_RETAIL	// (retail: five parameters, as the stock UNullRenderDevice::SetRes is exported)
	virtual UBOOL SetRes( UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes=0 )=0;
#else
	virtual UBOOL SetRes( UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes=0,UBOOL bSaveSize=true)=0;
#endif
	virtual void Exit( UViewport* Viewport )=0;

	virtual void Flush( UViewport* Viewport )=0;
	virtual void FlushResource( QWORD CacheId )=0;
#if !U2_RETAIL	// (not in the retail table: UpdateGamma follows FlushResource in the stock D3DDrv.dll and Engine.dll)
	virtual UBOOL ResourceCached( QWORD CacheId ) { return 0; }
#endif

	virtual void UpdateGamma( UViewport* Viewport )=0;
	virtual void RestoreGamma()=0;

	virtual UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar ) = 0;

	virtual FRenderInterface* Lock( UViewport* Viewport, BYTE* HitData, INT* HitSize )=0;
	virtual void Unlock( FRenderInterface* RI ) = 0;
	virtual void Present( UViewport* Viewport ) = 0;

	virtual void ReadPixels( UViewport* Viewport, FColor* Pixels )=0;
#if U2_RETAIL
	// (retail only, slots 40 and 41 of the stock drivers' tables) The driver's lines for the statistics display
	// (FStats::Render, "Hardware:"), separated by line feeds; and whether it can draw a texture format.
	virtual FString GetStats( INT Mode, FLOAT PerFrame )=0;
	// (SupportsTextureFormat, slot 41 of the stock drivers' tables, is not URenderDevice's: the stock Engine.dll's
	// table of this class ends with GetStats. Each driver declares it as its own first virtual function.)
#endif
#if !U2_RETAIL	// (XMP's: the stock Engine.dll has none of these, and nothing in the retail build calls them)
	XMP_VIRTUAL void SetEmulationMode(EHardwareEmulationMode Mode) XMP_PURE
	XMP_VIRTUAL FRenderCaps* GetRenderCaps() XMP_PURE

	// Added by Demiurge Studios (Movie) - not pure virtual for integrating convenience
	XMP_VIRTUAL void RenderMovie(UViewport* Viewport) {};
	XMP_VIRTUAL class FMovie* GetNewMovie(ECodecType CodecType, FString Filename, UBOOL UseSound, INT FrameRate) { return NULL; };
	// End Demiurge Studios (Movie)
#endif
};

#endif
/*------------------------------------------------------------------------------------
	The End.
------------------------------------------------------------------------------------*/

