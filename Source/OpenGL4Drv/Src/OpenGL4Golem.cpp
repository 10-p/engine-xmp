/*=============================================================================
	OpenGL4Golem.cpp: the retail render interface's slots 28 to 31: Legend's
	dynamic streams of several streams (LockDynamicStreamEx,
	UnlockDynamicStreamEx, SetVertexShaderEx) and the Golem mesh draw
	(DrawGolemMesh), from OpenGLDrv's OpenGLGolem.cpp. Each function carries the
	address of the stock retail D3DDrv.dll's.
=============================================================================*/

#include "OpenGL4Drv.h"

#if U2_RETAIL

/*-----------------------------------------------------------------------------
	Slots 28 to 30: the dynamic streams.
-----------------------------------------------------------------------------*/

//
//	FGL4RenderInterface::LockDynamicStreamEx (slot 28, stock 0x100139f0)
//	Gives pointers to vertex FirstVertex of each stream's copy. A copy made (first use, or the stream's size changed)
//	sets *OutDiscarded and every stream starts at vertex 0: a Golem mesh's streams are made and resized together, so
//	the decision is taken for all of them first. bNoOverwrite only tells Direct3D not to synchronise.
//
INT FGL4RenderInterface::LockDynamicStreamEx( TArray<FVertexStream*>* Streams, INT FirstVertex, INT NumVertices, TArray<BYTE*>* OutData, UBOOL* OutDiscarded, UBOOL bNoOverwrite )
{
	guard(FGL4RenderInterface::LockDynamicStreamEx);

	const INT n = Streams->Num();
	OutData->Empty();
	OutData->AddZeroed( n );
	*OutDiscarded = 0;

	TArray<FGL4VertexStreamEx*> Copies;
	for( INT i=0; i<n; i++ )
	{
		FVertexStream*		Stream	= (*Streams)(i);
		FGL4Resource*		Cached	= RenDev->GetCachedResource( Stream->GetCacheId() );
		FGL4VertexStreamEx*	Copy	= Cached ? Cached->GetVertexStreamEx() : NULL;
		if( Cached && !Copy )
			delete Cached;	// the id belonged to another kind of resource
		if( !Copy )
		{
			Copy = new(TEXT("FGL4VertexStreamEx")) FGL4VertexStreamEx( RenDev, Stream->GetCacheId() );
			*OutDiscarded = 1;
		}
		if( Copy->Allocate( Abs(Stream->GetSize()) ) )
			*OutDiscarded = 1;
		Copies.AddItem( Copy );
	}
	if( *OutDiscarded )
		FirstVertex = 0;

	for( INT i=0; i<n; i++ )
	{
		const INT Stride			= (*Streams)(i)->GetStride();
		(*OutData)(i)				= Copies(i)->Lock( Stride * FirstVertex, Stride * NumVertices );
		Copies(i)->CachedRevision	= (*Streams)(i)->GetRevision();
	}
	return FirstVertex;

	unguard;
}

//
//	FGL4RenderInterface::UnlockDynamicStreamEx (slot 29, stock 0x10013700)
//	Unlocks the streams and makes them the vertex streams.
//
void FGL4RenderInterface::UnlockDynamicStreamEx( TArray<FVertexStream*>* Streams )
{
	guard(FGL4RenderInterface::UnlockDynamicStreamEx);

	const INT n = Min( Streams->Num(), (INT)ARRAY_COUNT(CurrentState->Streams) );
	for( INT i=0; i<n; i++ )
	{
		FVertexStream*		Stream	= (*Streams)(i);
		FGL4Resource*		Cached	= RenDev->GetCachedResource( Stream->GetCacheId() );
		FGL4VertexStreamEx*	Copy	= Cached ? Cached->GetVertexStreamEx() : NULL;
		if( !Copy )
			appErrorf( TEXT("Call to UnlockDynamicStreamEx with uncached streams!") );
		Copy->Unlock();
		Copy->LastFrameUsed				= RenDev->FrameCounter;
		CurrentState->Streams[i]		= Copy;
		CurrentState->StreamStrides[i]	= Stream->GetStride();
	}
	CurrentState->NumStreams	= n;
	ArraysDirty					= 1;

	unguard;
}

//
//	FGL4RenderInterface::SetVertexShaderEx (slot 30, stock 0x100138e0)
//	The layout of the streams; slot 29 sets the streams themselves.
//
void FGL4RenderInterface::SetVertexShaderEx( EVertexShader Shader, TArray<FVertexStream*>* Streams )
{
	guard(FGL4RenderInterface::SetVertexShaderEx);

	for( INT i=0; i<Min( Streams->Num(), (INT)ARRAY_COUNT(CurrentState->Declarations) ); i++ )
		CurrentState->Declarations[i] = FGL4StreamDeclaration( (*Streams)(i) );
	ArraysDirty = 1;

	unguard;
}

/*-----------------------------------------------------------------------------
	Golem materials as Direct3D states (the stock driver's mapping functions),
	then as OpenGL.
-----------------------------------------------------------------------------*/

// The primitive data of a level of detail (IEntModelPrims), as DrawGolemMesh reads it. Declared here under names of
// our own, so this file does not depend on which declaration of the Golem library Engine includes.
struct FGolemPrimsBatch
{
	_WORD	Material;
	_WORD	Unused;
	_WORD	NumCommands;
	_WORD	FirstCommand;
};
struct FGolemPrimsCommand
{
	_WORD	Type;			// 0 triangle list, 1 strip, 2 fan, other: skipped
	_WORD	NumIndices;
	DWORD	FirstIndex;
	_WORD	NumVertices;
	_WORD	MinVertex;
};

// Direct3D 8 codes the stock driver works in.
enum
{
	D3DBLEND_ZERO_ = 1, D3DBLEND_ONE_, D3DBLEND_SRCCOLOR_, D3DBLEND_INVSRCCOLOR_, D3DBLEND_SRCALPHA_, D3DBLEND_INVSRCALPHA_,
	D3DBLEND_DESTALPHA_, D3DBLEND_INVDESTALPHA_, D3DBLEND_DESTCOLOR_, D3DBLEND_INVDESTCOLOR_, D3DBLEND_SRCALPHASAT_,
};
enum
{
	D3DTOP_DISABLE_ = 1, D3DTOP_SELECTARG1_, D3DTOP_SELECTARG2_, D3DTOP_MODULATE_, D3DTOP_MODULATE2X_, D3DTOP_MODULATE4X_,
	D3DTOP_ADD_, D3DTOP_ADDSIGNED_, D3DTOP_ADDSIGNED2X_, D3DTOP_SUBTRACT_, D3DTOP_ADDSMOOTH_, D3DTOP_BLENDDIFFUSEALPHA_,
	D3DTOP_BLENDTEXTUREALPHA_, D3DTOP_BLENDFACTORALPHA_, D3DTOP_BLENDTEXTUREALPHAPM_, D3DTOP_BLENDCURRENTALPHA_,
	D3DTOP_PREMODULATE_, D3DTOP_MODULATEALPHA_ADDCOLOR_, D3DTOP_MODULATECOLOR_ADDALPHA_, D3DTOP_MODULATEINVALPHA_ADDCOLOR_,
	D3DTOP_MODULATEINVCOLOR_ADDALPHA_, D3DTOP_BUMPENVMAP_, D3DTOP_BUMPENVMAPLUMINANCE_, D3DTOP_DOTPRODUCT3_,
};
enum
{
	D3DTA_DIFFUSE_ = 0, D3DTA_CURRENT_ = 1, D3DTA_TEXTURE_ = 2, D3DTA_TFACTOR_ = 3, D3DTA_SPECULAR_ = 4,
	D3DTA_COMPLEMENT_ = 0x10, D3DTA_ALPHAREPLICATE_ = 0x20,
};
enum
{
	D3DTSS_TCI_PASSTHRU_ = 0, D3DTSS_TCI_CAMERASPACENORMAL_ = 0x10000, D3DTSS_TCI_CAMERASPACEPOSITION_ = 0x20000,
	D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR_ = 0x30000,
};

// Golem blend (EEntMaterialBlend) to D3DBLEND; anything else ZERO. (stock 0x10011870)
static DWORD GolemBlendToD3D( DWORD Blend )
{
	switch( Blend )
	{
	case 0x0001: return D3DBLEND_ONE_;
	case 0x0002: return D3DBLEND_SRCCOLOR_;
	case 0x0004: return D3DBLEND_DESTCOLOR_;
	case 0x0008: return D3DBLEND_SRCALPHA_;
	case 0x0010: return D3DBLEND_DESTALPHA_;
	case 0x0020: return D3DBLEND_SRCALPHASAT_;
	case 0x8002: return D3DBLEND_INVSRCCOLOR_;
	case 0x8004: return D3DBLEND_INVDESTCOLOR_;
	case 0x8008: return D3DBLEND_INVSRCALPHA_;
	case 0x8010: return D3DBLEND_INVDESTALPHA_;
	default:	 return D3DBLEND_ZERO_;
	}
}

static GLenum D3DBlendToGL( DWORD Blend )
{
	switch( Blend )
	{
	case D3DBLEND_ONE_:				return GL_ONE;
	case D3DBLEND_SRCCOLOR_:		return GL_SRC_COLOR;
	case D3DBLEND_INVSRCCOLOR_:		return GL_ONE_MINUS_SRC_COLOR;
	case D3DBLEND_SRCALPHA_:		return GL_SRC_ALPHA;
	case D3DBLEND_INVSRCALPHA_:		return GL_ONE_MINUS_SRC_ALPHA;
	case D3DBLEND_DESTALPHA_:		return GL_DST_ALPHA;
	case D3DBLEND_INVDESTALPHA_:	return GL_ONE_MINUS_DST_ALPHA;
	case D3DBLEND_DESTCOLOR_:		return GL_DST_COLOR;
	case D3DBLEND_INVDESTCOLOR_:	return GL_ONE_MINUS_DST_COLOR;
	case D3DBLEND_SRCALPHASAT_:		return GL_SRC_ALPHA_SATURATE;
	default:						return GL_ZERO;
	}
}

// A stage operation word's operation: 1-24 are the D3DTEXTUREOP values (the stock table 0x1002d0c0 is the identity);
// 0 is, on stage 0, MODULATE for colour and SELECTARG1 for alpha, else DISABLE. (stock 0x10011910; values above 24
// read past the stock table: taken as DISABLE here.)
static DWORD GolemOpToD3D( INT Stage, DWORD Word, UBOOL bAlpha )
{
	DWORD Op = Word & 0xff;
	if( Op )
		return Op <= D3DTOP_DOTPRODUCT3_ ? Op : D3DTOP_DISABLE_;
	if( Stage == 0 )
		return bAlpha ? D3DTOP_SELECTARG1_ : D3DTOP_MODULATE_;
	return D3DTOP_DISABLE_;
}

// An argument of the word (Which 0: argument 1, bits 8-11, 12 alpha-replicate, 13 complement; Which 1: argument 2,
// bits 16-19, 20, 21). Code 0 is TEXTURE for argument 1, DIFFUSE for argument 2. (stock 0x10011950, table 0x1002d124:
// codes above 5 read past it, taken as CURRENT here.)
static DWORD GolemArgToD3D( DWORD Word, INT Which )
{
	static const DWORD Table[6] = { D3DTA_CURRENT_, D3DTA_CURRENT_, D3DTA_TEXTURE_, D3DTA_DIFFUSE_, D3DTA_SPECULAR_, D3DTA_TFACTOR_ };
	DWORD Code	= Which ? (Word >> 16) & 0xf : (Word >> 8) & 0xf;
	DWORD Arg	= Code ? (Code < 6 ? Table[Code] : D3DTA_CURRENT_) : (Which ? D3DTA_DIFFUSE_ : D3DTA_TEXTURE_);
	if( Word & (Which ? 0x100000 : 0x1000) )
		Arg |= D3DTA_ALPHAREPLICATE_;
	if( Word & (Which ? 0x200000 : 0x2000) )
		Arg |= D3DTA_COMPLEMENT_;
	return Arg;
}

// The texture coordinates: the set index and the generation. (stock 0x100119c0, table 0x1002d13c: AutoGen 5-7 read
// past it, taken as PASSTHRU here.)
static DWORD GolemTexGenToD3D( BYTE Index, BYTE AutoGen )
{
	static const DWORD Table[5] = { D3DTSS_TCI_PASSTHRU_, D3DTSS_TCI_CAMERASPACEPOSITION_, D3DTSS_TCI_CAMERASPACENORMAL_, D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR_, D3DTSS_TCI_PASSTHRU_ };
	return (AutoGen < 5 ? Table[AutoGen] : D3DTSS_TCI_PASSTHRU_) | Index;
}

// A Direct3D argument as a GL_COMBINE source and operand. SPECULAR has no source in OpenGL's combiners; it is black
// here (lighting has no specular: D3DRS_SPECULARENABLE 0), and the data does not use it:
// taken as the constant.
static void D3DArgToGL( DWORD Arg, UBOOL bAlpha, DWORD& Source, DWORD& Operand )
{
	switch( Arg & 0xf )
	{
	case D3DTA_DIFFUSE_:	Source = GL_PRIMARY_COLOR;	break;
	case D3DTA_CURRENT_:	Source = GL_PREVIOUS;		break;
	case D3DTA_TEXTURE_:	Source = GL_TEXTURE;		break;
	default:				Source = GL_CONSTANT;		break;
	}
	UBOOL Complement = (Arg & D3DTA_COMPLEMENT_) != 0;
	if( bAlpha || (Arg & D3DTA_ALPHAREPLICATE_) )
		Operand = Complement ? GL_ONE_MINUS_SRC_ALPHA : GL_SRC_ALPHA;
	else
		Operand = Complement ? GL_ONE_MINUS_SRC_COLOR : GL_SRC_COLOR;
}

static DWORD FlipOperand( DWORD Operand )
{
	switch( Operand )
	{
	case GL_SRC_COLOR:				return GL_ONE_MINUS_SRC_COLOR;
	case GL_ONE_MINUS_SRC_COLOR:	return GL_SRC_COLOR;
	case GL_SRC_ALPHA:				return GL_ONE_MINUS_SRC_ALPHA;
	default:						return GL_SRC_ALPHA;
	}
}

static DWORD AlphaOperand( DWORD Operand )
{
	return (Operand == GL_ONE_MINUS_SRC_COLOR || Operand == GL_ONE_MINUS_SRC_ALPHA) ? GL_ONE_MINUS_SRC_ALPHA : GL_SRC_ALPHA;
}

// One combiner of a texture unit, colour or alpha. Sources 0, 1, 2 are GL_SOURCE0/1/2 (the stage's Arg1, Arg2, Arg0).
struct FGolemCombiner
{
	DWORD	Op;
	DWORD	Source[3];
	DWORD	Operand[3];
	FLOAT	Scale;
};

// A D3DTEXTUREOP with its two arguments as a GL_COMBINE combiner. DISABLE is
// "the incoming colour" (unit 0's GL_PREVIOUS is the primary colour, as D3D's stage 0 CURRENT is the diffuse).
static FGolemCombiner D3DOpToGL( DWORD Op, DWORD Arg1, DWORD Arg2, UBOOL bAlpha )
{
	FGolemCombiner C;
	C.Scale			= 1.0f;
	D3DArgToGL( Arg1, bAlpha, C.Source[0], C.Operand[0] );
	D3DArgToGL( Arg2, bAlpha, C.Source[1], C.Operand[1] );
	C.Source[2]		= GL_PREVIOUS;
	C.Operand[2]	= bAlpha ? GL_SRC_ALPHA : GL_SRC_COLOR;

	switch( Op )
	{
	case D3DTOP_SELECTARG1_:
		C.Op = GL_REPLACE;
		break;
	case D3DTOP_SELECTARG2_:
		C.Op = GL_REPLACE;
		C.Source[0] = C.Source[1]; C.Operand[0] = C.Operand[1];
		break;
	case D3DTOP_MODULATE_:		C.Op = GL_MODULATE;							break;
	case D3DTOP_MODULATE2X_:	C.Op = GL_MODULATE;		C.Scale = 2.0f;		break;
	case D3DTOP_MODULATE4X_:	C.Op = GL_MODULATE;		C.Scale = 4.0f;		break;
	case D3DTOP_ADD_:			C.Op = GL_ADD;								break;
	case D3DTOP_ADDSIGNED_:		C.Op = GL_ADD_SIGNED;						break;
	case D3DTOP_ADDSIGNED2X_:	C.Op = GL_ADD_SIGNED;	C.Scale = 2.0f;		break;
	case D3DTOP_SUBTRACT_:		C.Op = GL_SUBTRACT;							break;
	case D3DTOP_BLENDDIFFUSEALPHA_:
	case D3DTOP_BLENDTEXTUREALPHA_:
	case D3DTOP_BLENDFACTORALPHA_:
	case D3DTOP_BLENDCURRENTALPHA_:
		// lerp: Arg1*a + Arg2*(1-a) = GL_INTERPOLATE with SOURCE2 = the alpha's source.
		C.Op			= GL_INTERPOLATE;
		C.Source[2]		= Op == D3DTOP_BLENDDIFFUSEALPHA_ ? GL_PRIMARY_COLOR : Op == D3DTOP_BLENDTEXTUREALPHA_ ? GL_TEXTURE : Op == D3DTOP_BLENDFACTORALPHA_ ? GL_CONSTANT : GL_PREVIOUS;
		C.Operand[2]	= GL_SRC_ALPHA;
		break;
	case D3DTOP_DOTPRODUCT3_:
		C.Op = bAlpha ? GL_REPLACE : GL_DOT3_RGBA;	// (DOT3_RGBA writes the alpha too)
		break;
	case D3DTOP_ADDSMOOTH_:					// Arg1 + Arg2*(1-Arg1)
	case D3DTOP_BLENDTEXTUREALPHAPM_:		// Arg1 + Arg2*(1-TextureAlpha)
	case D3DTOP_MODULATEALPHA_ADDCOLOR_:	// Arg1 + Arg1.a*Arg2
	case D3DTOP_MODULATECOLOR_ADDALPHA_:	// Arg1*Arg2 + Arg1.a
	case D3DTOP_MODULATEINVALPHA_ADDCOLOR_:	// Arg1 + (1-Arg1.a)*Arg2
	case D3DTOP_MODULATEINVCOLOR_ADDALPHA_:	// (1-Arg1)*Arg2 + Arg1.a
		{
			// GL_MODULATE_ADD_ATI: SOURCE0*SOURCE2 + SOURCE1.
			DWORD S1 = C.Source[0], O1 = C.Operand[0], S2 = C.Source[1], O2 = C.Operand[1];
			C.Op = GL_MODULATE_ADD_ATI;
			switch( Op )
			{
			case D3DTOP_ADDSMOOTH_:
				C.Source[0] = S2; C.Operand[0] = O2; C.Source[2] = S1; C.Operand[2] = FlipOperand(O1); C.Source[1] = S1; C.Operand[1] = O1; break;
			case D3DTOP_BLENDTEXTUREALPHAPM_:
				C.Source[0] = S2; C.Operand[0] = O2; C.Source[2] = GL_TEXTURE; C.Operand[2] = GL_ONE_MINUS_SRC_ALPHA; C.Source[1] = S1; C.Operand[1] = O1; break;
			case D3DTOP_MODULATEALPHA_ADDCOLOR_:
				C.Source[0] = S1; C.Operand[0] = AlphaOperand(O1); C.Source[2] = S2; C.Operand[2] = O2; C.Source[1] = S1; C.Operand[1] = O1; break;
			case D3DTOP_MODULATECOLOR_ADDALPHA_:
				C.Source[0] = S1; C.Operand[0] = O1; C.Source[2] = S2; C.Operand[2] = O2; C.Source[1] = S1; C.Operand[1] = AlphaOperand(O1); break;
			case D3DTOP_MODULATEINVALPHA_ADDCOLOR_:
				C.Source[0] = S1; C.Operand[0] = FlipOperand(AlphaOperand(O1)); C.Source[2] = S2; C.Operand[2] = O2; C.Source[1] = S1; C.Operand[1] = O1; break;
			default:	// D3DTOP_MODULATEINVCOLOR_ADDALPHA_
				C.Source[0] = S1; C.Operand[0] = FlipOperand(O1); C.Source[2] = S2; C.Operand[2] = O2; C.Source[1] = S1; C.Operand[1] = AlphaOperand(O1); break;
			}
		}
		break;
	case D3DTOP_PREMODULATE_:
	case D3DTOP_BUMPENVMAP_:
	case D3DTOP_BUMPENVMAPLUMINANCE_:
		// They read the next stage's texture, and there is one stage: the first argument.
		C.Op			= GL_REPLACE;
		break;
	default:	// D3DTOP_DISABLE_: the incoming colour
		C.Op			= GL_REPLACE;
		C.Source[0]		= GL_PREVIOUS;
		C.Operand[0]	= bAlpha ? GL_SRC_ALPHA : GL_SRC_COLOR;
		break;
	}
	return C;
}

static void SetStageColor( FGL4MaterialStateStage& Stage, const FGolemCombiner& C )
{
	Stage.ColorOp	= C.Op;
	Stage.ColorArg1	= C.Source[0];	Stage.ColorMod1 = C.Operand[0];
	Stage.ColorArg2	= C.Source[1];	Stage.ColorMod2 = C.Operand[1];
	Stage.ColorArg0	= C.Source[2];	Stage.ColorMod0 = C.Operand[2];
	Stage.ColorScale= C.Scale;
}

static void SetStageAlpha( FGL4MaterialStateStage& Stage, const FGolemCombiner& C )
{
	Stage.AlphaOp	= C.Op;
	Stage.AlphaArg1	= C.Source[0];	Stage.AlphaMod1 = AlphaOperand(C.Operand[0]);
	Stage.AlphaArg2	= C.Source[1];	Stage.AlphaMod2 = AlphaOperand(C.Operand[1]);
	Stage.AlphaArg0	= C.Source[2];	Stage.AlphaMod0 = AlphaOperand(C.Operand[2]);
	Stage.AlphaScale= C.Scale;
}

// A Golem material's values. Read once per batch through the library's interface, or the default material's (an
// entity with no material at an index: the stock driver makes one RGemMaterialsMat with the library's constructor,
// whose record is flags 0, ONE/ZERO, colours 0xffffffff then four 0xff000000, priority 0, and eight stages, the first
// with both operations 0; Source/GlmLib/Src/GlmGemNode.cpp RGemMaterialsMat::SRecord::SRecord, stock GlmLib.dll
// 0x1009f4e0).
struct FGolemMaterialValues
{
	UBOOL	bDefault;
	DWORD	Flags;
	DWORD	Priority;
	DWORD	SrcBlend, DstBlend;
	DWORD	Colors[5];
	UBOOL	bStage0;
	DWORD	ColorWord, AlphaWord;
	BYTE	TexIndex, TexAutoGen;
};

// (Engine's Retail/GlmLib.h calls slot +0x2c MaterialGetBlendMode; the library's own header MaterialGetFlags.)
#define GOLEM_MATERIAL_FLAGS(Material) (Material)->MaterialGetBlendMode()

static void GetGolemMaterial( GLM::REntMaterial* Material, FGolemMaterialValues& V )
{
	appMemzero( &V, sizeof(V) );
	if( !Material )
	{
		V.bDefault	= 1;
		V.SrcBlend	= 1;
		V.DstBlend	= 0;
		V.Colors[0]	= 0xffffffff;
		for( INT i=1; i<5; i++ )
			V.Colors[i] = 0xff000000;
		V.bStage0	= 1;
		return;
	}
	V.Flags		= GOLEM_MATERIAL_FLAGS(Material);
	V.Priority	= (BYTE)Material->MaterialGetPriority();
	V.SrcBlend	= (DWORD)Material->MaterialGetSrcBlend();
	V.DstBlend	= (DWORD)Material->MaterialGetDstBlend();
	for( INT i=0; i<5; i++ )
		V.Colors[i] = Material->MaterialGetColor( (GLM::EEntMaterialColor)i );
	GLM::IEntMaterialStage* Stage = Material->MaterialGetStageCount() ? Material->MaterialGetStage(0) : NULL;
	if( Stage )
	{
		V.bStage0	= 1;
		V.ColorWord	= Stage->StageGetColorOp();
		V.AlphaWord	= Stage->StageGetAlphaOp();
		Stage->StageGetTexCoordSrc( &V.TexIndex, &V.TexAutoGen );
	}
}

static FPlane D3DColorPlane( DWORD C )
{
	return FPlane( ((C >> 16) & 0xff) / 255.f, ((C >> 8) & 0xff) / 255.f, (C & 0xff) / 255.f, (C >> 24) / 255.f );
}

/*-----------------------------------------------------------------------------
	Slot 31: DrawGolemMesh.
-----------------------------------------------------------------------------*/

//
//	FGL4RenderInterface::DrawGolemMesh (slot 31, stock 0x100141a0)
//	Draws the entity of a Golem mesh instance with the vertices the engine left in the three streams and the level's
//	indices it bound: for each pass (0 to the highest material index of the batches), each batch whose material's
//	priority is the pass, with the batch's Unreal material (a material that is not a plain bitmap: all its own
//	passes) or its Golem material (one pass: the bitmap on unit 0, the Golem material's blending, flags, colours and
//	stage 0 operations). LightDirection is not read. Flags: 0x200000 wireframe, 0x20 the vertex cache thrashed
//	(both: no texture from the Golem stage, one pass), 1 draw every batch with the material the caller set (the
//	shadow bitmap's render interface passes it, its shadow colour set).
//
void FGL4RenderInterface::DrawGolemMesh( ULegendMeshInstance* Instance, FLOAT Detail, FVector LightDirection, DWORD Flags, INT* OutTriangles )
{
	guard(FGL4RenderInterface::DrawGolemMesh);

	if( OutTriangles )
		*OutTriangles = 0;

	// if zero, we failed to create a render target...
	if( (CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0) )
		return;

	if( !Instance || !Instance->IsA(ULegendMeshInstance::StaticClass()) )
		return;
	GLM::REntEntity* Ent = Instance->GetEntity( 0 );
	if( !Ent )
		return;

	// The level of detail: the last one with at least Detail times the model's vertices (with the engine's Detail,
	// level 0, whose indices it bound). The stock code converts with _ftol (truncation).
	GLM::IEntModel*			Model	= Ent->EntityGetModel();
	DWORD					Want	= (DWORD)(SQWORD)( Model->ModelGetVertexCount() * Detail );
	GLM::IEntModelLevel*	Chosen	= NULL;
	INT						ChosenIndex = -1;
	for( DWORD i=0; i<Model->ModelGetLevelCount(); i++ )
	{
		GLM::IEntModelLevel* Level = Model->ModelGetLevel( i );
		if( Level->LevelGetVertexCount() >= Want )
		{
			Chosen		= Level;
			ChosenIndex	= i;
		}
	}
	if( !Chosen )
		return;
	DWORD					LevelIndex	= Chosen->LevelGetIndex();	// (the stock code calls it and drops the result)
	GLM::IEntModelPrims*	Prims		= Chosen->LevelGetPrims();
	if( !Prims )
		return;

	DWORD						NumBatches	= Prims->PrimsGetBatchCount();
	FGolemPrimsBatch*			Batches		= (FGolemPrimsBatch*) Prims->PrimsGetBatches();
	FGolemPrimsCommand*			Commands	= (FGolemPrimsCommand*) Prims->PrimsGetCommands();

	// The pass loop's bound: the highest material index of the batches (not the highest priority, as the stock code).
	DWORD MaxPass = 0;
	for( DWORD b=0; b<NumBatches; b++ )
		MaxPass = Max<DWORD>( MaxPass, Batches[b].Material );

	// The depth state DrawPrimitive's callers left, which PopState compares.
	const UBOOL	SavedZWrite	= CurrentState->ZWrite,
				SavedZTest	= CurrentState->ZTest;

	if( MatricesDirty )
		CommitMatrices();
	// Lighting takes every color from the material, none from the vertices: the device's material until a Golem-path
	// batch sets its own.
	CommitLights();

	// The Golem path's FinalBlend over the plain bitmap (stock: one static UFinalBlend, made once, kept from the
	// garbage collector).
	DECLARE_STATIC_UOBJECT( UFinalBlend, GolemFinalBlend, {} );

	ECullMode	SwappedCull		= CurrentState->CullMode == CM_CW ? CM_CCW : CurrentState->CullMode == CM_CCW ? CM_CW : CM_None;
	FColor		FogColor;
	INT			Triangles		= 0;

	for( DWORD Pass=0; Pass<=MaxPass; Pass++ )
	{
		for( DWORD b=0; b<NumBatches; b++ )
		{
			FGolemPrimsBatch& Batch = Batches[b];

			FGolemMaterialValues Mat;
			GetGolemMaterial( Ent->EntityGetMaterial( Batch.Material, false ), Mat );
			if( Mat.Priority != Pass )
				continue;

			// The Unreal material: the actor's skin for the index, else the entity's MaterialInfo material, else the
			// texture the Golem stage names. A material that is not a plain bitmap does everything itself.
			UMaterial*	UMat	= Instance->GetTexture( Batch.Material, Instance->GetActor() );
			UBOOL		bUnreal	= UMat && !UMat->IsA(UBitmapMaterial::StaticClass());
			if( Flags & 1 )
			{
				bUnreal = 1;	// the material the caller set (a shadow's render interface: UnShadowProjector.cpp)
				if( !CurrentState->NumMaterialPasses )
					continue;
			}
			else if( bUnreal )
				SetMaterial( UMat, NULL, NULL );
			else
			{
				GolemFinalBlend->Material				= UMat;
				GolemFinalBlend->FrameBufferBlending	= FB_Overwrite;
				GolemFinalBlend->ZWrite					= 1;
				GolemFinalBlend->ZTest					= 1;
				GolemFinalBlend->AlphaTest				= 0;
				GolemFinalBlend->TwoSided				= 0;
				GolemFinalBlend->AlphaRef				= 0;
				SetMaterial( GolemFinalBlend, NULL, NULL );
			}
			INT NumPasses = (!bUnreal || (Flags & 0x200020)) ? 1 : CurrentState->NumMaterialPasses;
			UBOOL bStage0 = Mat.bStage0 && !(Flags & 0x200020);	// wireframe or thrashed: the lit colour only

			// The Golem path's pass: the FinalBlend pass's unit 0 (the bitmap, its address modes, LOD bias), the
			// Golem material's blending, flags and stage 0 operations, units 1-7 off.
			FGL4MaterialState*	GolemState	= NULL;
			if( !bUnreal )
			{
				GolemState = MaterialStatePool.AllocateState( CurrentState->MaterialPasses[0] );

				UBOOL bAlphaBlend	= (Mat.Flags >> 2) & 1;		// FlagAlphaBlend
				GolemState->AlphaBlending	= bAlphaBlend;
				GolemState->SrcBlend		= bAlphaBlend ? D3DBlendToGL( GolemBlendToD3D( Mat.SrcBlend ) ) : GL_ONE;
				GolemState->DestBlend		= bAlphaBlend ? D3DBlendToGL( GolemBlendToD3D( Mat.DstBlend ) ) : GL_ZERO;
				GolemState->ZWrite			= !((Mat.Flags >> 16) & 1);	// FlagNoDepthWrite
				GolemState->TwoSided		= Mat.Flags & 1;			// FlagTwoSided
				GolemState->AlphaTest		= 0;
				GolemState->PixelShader		= GL4PS_None;
				GolemState->TFactorColor	= FColor( (Mat.Colors[4] >> 16) & 0xff, (Mat.Colors[4] >> 8) & 0xff, Mat.Colors[4] & 0xff, Mat.Colors[4] >> 24 );
				GolemState->StagesUsed		= 1;

				FGL4MaterialStateStage& Stage = GolemState->Stages[0];
				Stage.IsLightmap	= 0;
				if( !bStage0 )
				{
					// COLOR = ALPHA = SELECTARG2 DIFFUSE.
					SetStageColor( Stage, D3DOpToGL( D3DTOP_SELECTARG2_, D3DTA_TEXTURE_, D3DTA_DIFFUSE_, 0 ) );
					SetStageAlpha( Stage, D3DOpToGL( D3DTOP_SELECTARG2_, D3DTA_TEXTURE_, D3DTA_DIFFUSE_, 1 ) );
					Stage.TexCoordIndex	= TCS_Stream0;
					Stage.TexGenMode	= TCS_NoChange;
				}
				else
				{
					// The colour MODULATE (explicit or the default) becomes MODULATE2X: the lighting is at half through
					// the material's diffuse 0.5 below.
					DWORD D3DColorOp = GolemOpToD3D( 0, Mat.ColorWord, 0 );
					if( D3DColorOp == D3DTOP_MODULATE_ )
						D3DColorOp = D3DTOP_MODULATE2X_;
					FGolemCombiner ColorC = D3DOpToGL( D3DColorOp, GolemArgToD3D(Mat.ColorWord,0), GolemArgToD3D(Mat.ColorWord,1), 0 );
					FGolemCombiner AlphaC = D3DOpToGL( GolemOpToD3D( 0, Mat.AlphaWord, 1 ), GolemArgToD3D(Mat.AlphaWord,0), GolemArgToD3D(Mat.AlphaWord,1), 1 );
					SetStageColor( Stage, ColorC );
					SetStageAlpha( Stage, AlphaC );
					Stage.TexCoordIndex	= TCS_Stream0 + Min<INT>( Mat.TexIndex, 7 );
					switch( GolemTexGenToD3D( Mat.TexIndex, Mat.TexAutoGen ) & 0xffff0000 )
					{
					case D3DTSS_TCI_CAMERASPACEPOSITION_:			Stage.TexGenMode = TCS_CameraCoords;		break;
					case D3DTSS_TCI_CAMERASPACENORMAL_:				Stage.TexGenMode = TCS_ProjectorCoords;		break;
					case D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR_:	Stage.TexGenMode = TCS_CameraEnvMapCoords;	break;
					default:										Stage.TexGenMode = TCS_NoChange;			break;
					}
					Stage.UseTexGenMatrix	= 0;
					Stage.TexCoordCount		= TCN_2DCoords;
				}
			}

			// The level's indices, bound by the engine with the base vertex of the entity's vertices.
			FGL4IndexBuffer* IndexBuffer = CurrentState->IndexBuffer;
			if( !IndexBuffer )
			{
				if( GolemState && --GolemState->NumRefs == 0 )
					MaterialStatePool.FreeState( GolemState );
				continue;
			}

			CommitStreams( CurrentState->IndexBufferBase );
			RenDev->BindBuffer( GL_ELEMENT_ARRAY_BUFFER, IndexBuffer->Buffer );
			if( GolemState && CurrentState->UseDynamicLighting )
			{
				// The lighting colors (the stock driver's D3D material): diffuse half the Golem diffuse, alpha whole;
				// ambient 1; emissive. The global ambient: the Golem ambient plus the scene's, each byte saturated.
				FPlane	Diffuse			= D3DColorPlane( Mat.Colors[0] ),
						Emissive		= D3DColorPlane( Mat.Colors[3] );
				DWORD	GolemAmbient	= Mat.Colors[2];
				FColor	SceneAmbient	= CurrentState->AmbientLightColor;
				FColor	Sum(
					Min<INT>( 255, ((GolemAmbient >> 16) & 0xff) + SceneAmbient.R ),
					Min<INT>( 255, ((GolemAmbient >> 8) & 0xff) + SceneAmbient.G ),
					Min<INT>( 255, (GolemAmbient & 0xff) + SceneAmbient.B ),
					Min<INT>( 255, (GolemAmbient >> 24) + SceneAmbient.A ) );
				CommitLights( FPlane( Diffuse.X * 0.5f, Diffuse.Y * 0.5f, Diffuse.Z * 0.5f, 1.f ), Sum.Plane() );
				// Vertex colors are B, G, R, A; the second one carries the alpha.
				GL4.VertexAttrib4f( GL4ATTR_Color, Emissive.Z, Emissive.Y, Emissive.X, 1.f );
				GL4.VertexAttrib4f( GL4ATTR_Color2, 1.f, 1.f, 1.f, Diffuse.W );
				CommittedArrays.NumStreams = INDEX_NONE;
			}
			else if( LightsDirty )
				CommitLights();
			// The next batch's material is another one.
			LightsDirty = GolemState != NULL;

			if( (Flags & 0x200000) && GL4.PolygonMode )
				GL4.PolygonMode( GL_FRONT_AND_BACK, GL_LINE );

			// Pass 0's fog color override stays for the batches after it (as the stock code), until a later pass that
			// has its own puts the scene's back.
			if( CurrentState->DistanceFogEnabled && CurrentState->MaterialPasses[0]->OverrideFogColor )
			{
				FogColor			= CurrentState->MaterialPasses[0]->OverriddenFogColor;
				FogColorOverride	= &FogColor;
			}

			for( INT p=0; p<NumPasses; p++ )
			{
				FGL4MaterialState* PassState = GolemState ? GolemState : CurrentState->MaterialPasses[p];
				// The cull mode swapped (Golem's geometry is mirrored); the Golem path culls D3DCULL_CCW absolutely
				// (none when two-sided), not the swapped mode.
				SetMaterialBlending( PassState, GolemState ? CM_CCW : SwappedCull );
				if( GolemState && !GolemState->Stages[0].Texture )
				{
					// An untextured Golem stage reads opaque white.
					RenDev->UseTexture( 0, GL_TEXTURE_2D, RenDev->WhiteTextureID );
				}
				const UBOOL Drawable = SetProgram( PassState );
				if( p > 0 && PassState->OverrideFogColor )
					FogColorOverride = NULL;
				if( !Drawable )
					continue;

				for( DWORD c=0; c<Batch.NumCommands; c++ )
				{
					FGolemPrimsCommand& Cmd = Commands[Batch.FirstCommand + c];
					GLenum	Mode;
					INT		Count, Prims;
					switch( Cmd.Type )
					{
					case 0:	Mode = GL_TRIANGLES;		Prims = Cmd.NumIndices / 3;	Count = Prims * 3;		break;
					case 1:	Mode = GL_TRIANGLE_STRIP;	Prims = Cmd.NumIndices - 2;	Count = Cmd.NumIndices;	break;
					case 2:	Mode = GL_TRIANGLE_FAN;		Prims = Cmd.NumIndices - 2;	Count = Cmd.NumIndices;	break;
					default: continue;
					}
					if( Prims <= 0 )
						continue;
					GL4.DrawElements( Mode, Count, GL_UNSIGNED_SHORT, (const void*)(size_t)(Cmd.FirstIndex * sizeof(_WORD)) );
					Triangles += Prims;
				}
			}

			if( GolemState && --GolemState->NumRefs == 0 )
				MaterialStatePool.FreeState( GolemState );
			// A freed state's address may be the next one's.
			CurrentState->CurrentMaterialState = NULL;
		}
	}

	if( OutTriangles )
		*OutTriangles = Triangles;

	// What the next draw does not set itself.
	FogColorOverride = NULL;
	GL4.VertexAttrib4f( GL4ATTR_Color2, 1.f, 1.f, 1.f, 1.f );
	if( (Flags & 0x200000) && GL4.PolygonMode )
		GL4.PolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	ApplyCullMode( CurrentState->CullMode );
	CurrentState->ZWrite	= SavedZWrite;
	CurrentState->ZTest		= SavedZTest;
	RenDev->SetDepthMask( SavedZWrite );
	RenDev->SetDepthFunc( SavedZTest ? GL_LEQUAL : GL_ALWAYS );
	CurrentState->CurrentMaterialState	= NULL;
	LightsDirty							= 1;
	ArraysDirty							= 1;

	unguard;
}

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
