/*=============================================================================
	OpenGLGolem.cpp: the retail render interface's slots 28 to 31 for OpenGL:
	Legend's dynamic streams of several streams (LockDynamicStreamEx,
	UnlockDynamicStreamEx, SetVertexShaderEx) and the Golem mesh draw
	(DrawGolemMesh).

	Written from the stock retail D3DDrv.dll (decompiled whole into
	analysis/ghidra/D3DDrv.dll.c; the account is
	analysis/native-work/D3DDRV-GOLEM.md). Each function carries its stock
	address. Direct3D's fixed-function states become the OpenGL 1.3 fixed
	function OpenGLDrv already uses (texture_env_combine, client arrays or
	ARB_vertex_buffer_object, glDrawRangeElements), which gl4es runs too.
=============================================================================*/

#include "OpenGLDrv.h"

// gl4es_drawName where the device runs on gl4es (OpenGLRenderInterface.cpp).
extern void (*GOpenGLDrawName)( unsigned long long Name );

#if U2_RETAIL

/*-----------------------------------------------------------------------------
	FOpenGLVertexStreamEx.
-----------------------------------------------------------------------------*/

FOpenGLVertexStreamEx::FOpenGLVertexStreamEx(UOpenGLRenderDevice* InRenDev,QWORD InCacheId)
:	FOpenGLVertexStream(InRenDev,InCacheId,0)
,	Buffer(0)
,	LockFirstByte(0)
,	LockNumBytes(0)
{
}

FOpenGLVertexStreamEx::~FOpenGLVertexStreamEx()
{
	guard(FOpenGLVertexStreamEx::~FOpenGLVertexStreamEx);
	if( Buffer )
		RenDev->glDeleteBuffersARB( 1, &Buffer );
	Buffer = 0;
	unguard;
}

// The storage of the whole stream; made again only when the stream's size changes (stock 0x100139f0 makes its D3D
// vertex buffer again then).
UBOOL FOpenGLVertexStreamEx::Allocate( INT SizeInBytes )
{
	guard(FOpenGLVertexStreamEx::Allocate);
	if( CachedSize == SizeInBytes && Data.Num() == SizeInBytes )
		return 0;
	Data.Empty( SizeInBytes );
	Data.Add( SizeInBytes );
	CachedSize = SizeInBytes;
	if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
	{
		if( !Buffer )
			RenDev->glGenBuffersARB( 1, &Buffer );
		RenDev->glBindBufferARB( GL_ARRAY_BUFFER_ARB, Buffer );
		RenDev->glBufferDataARB( GL_ARRAY_BUFFER_ARB, SizeInBytes, NULL, GL_DYNAMIC_DRAW_ARB );
	}
	return 1;
	unguard;
}

BYTE* FOpenGLVertexStreamEx::Lock( INT FirstByte, INT NumBytes )
{
	check( FirstByte >= 0 && FirstByte + NumBytes <= Data.Num() );
	LockFirstByte	= FirstByte;
	LockNumBytes	= NumBytes;
	return (BYTE*) Data.GetData() + FirstByte;
}

// The locked range into the buffer object; client arrays read Data directly. A device without BGRA vertex arrays
// reads Swapped: the range copied there with red and blue exchanged.
void FOpenGLVertexStreamEx::Unlock( FVertexStream* Layout )
{
	guard(FOpenGLVertexStreamEx::Unlock);
	if( LockNumBytes > 0 )
	{
		BYTE* Upload = (BYTE*) Data.GetData() + LockFirstByte;
		if( RenDev->SwapVertexColors )
		{
			if( Swapped.Num() != Data.Num() )
			{
				Swapped.Empty( Data.Num() );
				Swapped.Add( Data.Num() );
			}
			appMemcpy( &Swapped(LockFirstByte), Upload, LockNumBytes );
			Upload = &Swapped(LockFirstByte);
			SwapVertexColorsRB( Layout, Upload, LockNumBytes );
		}
		if( Buffer )
		{
			RenDev->glBindBufferARB( GL_ARRAY_BUFFER_ARB, Buffer );
			RenDev->glBufferSubDataARB( GL_ARRAY_BUFFER_ARB, LockFirstByte, LockNumBytes, Upload );
		}
	}
	LockNumBytes = 0;
	unguard;
}

void FOpenGLVertexStreamEx::Cache(FVertexStream* SourceStream)
{
	guard(FOpenGLVertexStreamEx::Cache);
	INT Size = Abs( SourceStream->GetSize() );
	Allocate( Size );
	if( Size )
		SourceStream->GetStreamData( Data.GetData() );
	Lock( 0, Size );
	Unlock( SourceStream );
	CachedRevision = SourceStream->GetRevision();
	unguard;
}

/*-----------------------------------------------------------------------------
	Slots 28 to 30: the dynamic streams.
-----------------------------------------------------------------------------*/

//
//	FOpenGLRenderInterface::LockDynamicStreamEx (slot 28, stock 0x100139f0)
//	Gives pointers to vertex FirstVertex of each stream's persistent copy. A copy made (first use, or the stream's
//	size changed) sets *OutDiscarded and every stream starts at vertex 0. (The stock driver decides that stream by
//	stream, so a stream locked before the new one would keep the old first vertex; all of a Golem mesh's streams are
//	made and resized together, so here the decision is taken for all of them first.) bNoOverwrite only tells
//	Direct3D not to synchronise: the copy is ours, nothing to wait for.
//
INT FOpenGLRenderInterface::LockDynamicStreamEx( TArray<FVertexStream*>* Streams, INT FirstVertex, INT NumVertices, TArray<BYTE*>* OutData, UBOOL* OutDiscarded, UBOOL bNoOverwrite )
{
	guard(FOpenGLRenderInterface::LockDynamicStreamEx);

	INT n = Streams->Num();
	OutData->Empty();
	OutData->AddZeroed( n );
	*OutDiscarded = 0;

	TArray<FOpenGLVertexStreamEx*> Copies;
	for( INT i=0; i<n; i++ )
	{
		FVertexStream*			Stream	= (*Streams)(i);
		QWORD					CacheId	= Stream->GetCacheId();
		FOpenGLResource*		Cached	= RenDev->GetCachedResource( CacheId );
		FOpenGLVertexStreamEx*	Copy	= Cached ? Cached->GetVertexStreamEx() : NULL;
		if( Cached && !Copy )
		{
			// The cache id belongs to another kind of resource: take it over.
			delete Cached;
		}
		if( !Copy )
		{
			Copy = new(TEXT("FOpenGLVertexStreamEx")) FOpenGLVertexStreamEx( RenDev, CacheId );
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
		FVertexStream*	Stream	= (*Streams)(i);
		INT				Stride	= Stream->GetStride();
		(*OutData)(i) = Copies(i)->Lock( Stride * FirstVertex, Stride * NumVertices );
		Copies(i)->CachedRevision = Stream->GetRevision();
	}

	return FirstVertex;

	unguard;
}

//
//	FOpenGLRenderInterface::UnlockDynamicStreamEx (slot 29, stock 0x10013700)
//	Unlocks the streams and makes them the vertex streams, stream i of the declaration SetVertexShaderEx made.
//
void FOpenGLRenderInterface::UnlockDynamicStreamEx( TArray<FVertexStream*>* Streams )
{
	guard(FOpenGLRenderInterface::UnlockDynamicStreamEx);

	INT n = Streams->Num();

	// Streams left over from the previous draw.
	for( INT i=n; i<CurrentState->NumStreams; i++ )
		CurrentState->Streams[i] = NULL;

	for( INT i=0; i<n; i++ )
	{
		FVertexStream*			Stream	= (*Streams)(i);
		FOpenGLResource*		Cached	= RenDev->GetCachedResource( Stream->GetCacheId() );
		FOpenGLVertexStreamEx*	Copy	= Cached ? Cached->GetVertexStreamEx() : NULL;
		if( !Copy )
			appErrorf( TEXT("Call to UnlockDynamicStreamEx with uncached streams!") );
		Copy->Unlock( Stream );
		Copy->LastFrameUsed				= RenDev->FrameCounter;
		CurrentState->Streams[i]		= Copy;
		CurrentState->StreamStrides[i]	= Stream->GetStride();
	}
	CurrentState->NumStreams	= n;
	ArraysDirty					= 1;

	unguard;
}

//
//	FOpenGLRenderInterface::SetVertexShaderEx (slot 30, stock 0x100138e0)
//	One declaration of all the streams' components, stream i = Streams(i). Sets no streams (slot 29 does).
//
void FOpenGLRenderInterface::SetVertexShaderEx( EVertexShader Shader, TArray<FVertexStream*>* Streams )
{
	guard(FOpenGLRenderInterface::SetVertexShaderEx);

	FShaderDeclaration Declaration;
	Declaration.NumStreams = Min( Streams->Num(), (INT)ARRAY_COUNT(Declaration.Streams) );
	for( INT i=0; i<Declaration.NumStreams; i++ )
		Declaration.Streams[i] = FStreamDeclaration( (*Streams)(i) );

	CurrentState->VertexShader	= RenDev->GetVertexShader( Shader, Declaration );
	ArraysDirty					= 1;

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

// Direct3D 8 codes the stock driver works in, kept for the log (compared with the stock driver's behaviour).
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
// here (lighting has no specular: D3DRS_SPECULARENABLE 0), and the data does not use it (D3DDRV-GOLEM.md section 9):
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
	UBOOL	Approximated;	// no exact fixed-function equivalent on this device
};

// A D3DTEXTUREOP with its two arguments as a GL_COMBINE combiner (D3DDRV-GOLEM.md section 4's table). DISABLE is
// "the incoming colour" (unit 0's GL_PREVIOUS is the primary colour, as D3D's stage 0 CURRENT is the diffuse).
static FGolemCombiner D3DOpToGL( UOpenGLRenderDevice* RenDev, DWORD Op, DWORD Arg1, DWORD Arg2, UBOOL bAlpha )
{
	FGolemCombiner C;
	C.Scale			= 1.0f;
	C.Approximated	= 0;
	D3DArgToGL( Arg1, bAlpha, C.Source[0], C.Operand[0] );
	D3DArgToGL( Arg2, bAlpha, C.Source[1], C.Operand[1] );
	C.Source[2]		= GL_PREVIOUS;
	C.Operand[2]	= bAlpha ? GL_SRC_ALPHA : GL_SRC_COLOR;

	UBOOL Combine3 = RenDev->SUPPORTS_GL_ATI_texture_env_combine3;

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
		C.Op = bAlpha ? GL_REPLACE : GL_DOT3_RGBA_ARB;	// (DOT3_RGBA writes the alpha too)
		break;
	case D3DTOP_ADDSMOOTH_:					// Arg1 + Arg2*(1-Arg1)
	case D3DTOP_BLENDTEXTUREALPHAPM_:		// Arg1 + Arg2*(1-TextureAlpha)
	case D3DTOP_MODULATEALPHA_ADDCOLOR_:	// Arg1 + Arg1.a*Arg2
	case D3DTOP_MODULATECOLOR_ADDALPHA_:	// Arg1*Arg2 + Arg1.a
	case D3DTOP_MODULATEINVALPHA_ADDCOLOR_:	// Arg1 + (1-Arg1.a)*Arg2
	case D3DTOP_MODULATEINVCOLOR_ADDALPHA_:	// (1-Arg1)*Arg2 + Arg1.a
		if( Combine3 )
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
		else
		{
			C.Op			= GL_ADD;
			C.Approximated	= 1;
		}
		break;
	case D3DTOP_PREMODULATE_:
	case D3DTOP_BUMPENVMAP_:
	case D3DTOP_BUMPENVMAPLUMINANCE_:
		// No fixed-function equivalent: the first argument.
		C.Op			= GL_REPLACE;
		C.Approximated	= 1;
		break;
	default:	// D3DTOP_DISABLE_: the incoming colour
		C.Op			= GL_REPLACE;
		C.Source[0]		= GL_PREVIOUS;
		C.Operand[0]	= bAlpha ? GL_SRC_ALPHA : GL_SRC_COLOR;
		break;
	}
	return C;
}

static void SetStageColor( FOpenGLMaterialStateStage& Stage, const FGolemCombiner& C )
{
	Stage.ColorOp	= C.Op;
	Stage.ColorArg1	= C.Source[0];	Stage.ColorMod1 = C.Operand[0];
	Stage.ColorArg2	= C.Source[1];	Stage.ColorMod2 = C.Operand[1];
	Stage.ColorArg0	= C.Source[2];	Stage.ColorMod0 = C.Operand[2];
	Stage.ColorScale= C.Scale;
}

static void SetStageAlpha( FOpenGLMaterialStateStage& Stage, const FGolemCombiner& C )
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

static const TCHAR* CullName( ECullMode Cull )
{
	return Cull == CM_CW ? TEXT("CW") : Cull == CM_CCW ? TEXT("CCW") : TEXT("None");
}

/*-----------------------------------------------------------------------------
	Slot 31: DrawGolemMesh.
-----------------------------------------------------------------------------*/

//
//	FOpenGLRenderInterface::DrawGolemMesh (slot 31, stock 0x100141a0; D3DDRV-GOLEM.md section 3)
//	Draws the entity of a Golem mesh instance with the vertices the engine left in the three streams and the level's
//	indices it bound: for each pass (0 to the highest material index of the batches), each batch whose material's
//	priority is the pass, with the batch's Unreal material (a material that is not a plain bitmap: all its own
//	passes) or its Golem material (one pass: the bitmap on unit 0, the Golem material's blending, flags, colours and
//	stage 0 operations). LightDirection is not read. Flags: 0x200000 wireframe, 0x20 the vertex cache thrashed
//	(both: no texture from the Golem stage, one pass), 1 draw with the material the caller set.
//
void FOpenGLRenderInterface::DrawGolemMesh( ULegendMeshInstance* Instance, FLOAT Detail, FVector LightDirection, DWORD Flags, INT* OutTriangles )
{
	guard(FOpenGLRenderInterface::DrawGolemMesh);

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

	UBOOL Log = GolemDebugCalls > 0;
	if( Log )
		debugf( TEXT("GolemDraw: %s actor %s detail %.4f flags 0x%x level %i (index %u, %u verts; want %u of %u) batches %u passes 0-%u cull %s base %i lighting %i/%i 2x %i ambient %u,%u,%u"),
			Instance->GetFullName(), Instance->GetActor() ? Instance->GetActor()->GetName() : TEXT("None"), Detail, Flags,
			ChosenIndex, LevelIndex, Chosen->LevelGetVertexCount(), Want, Model->ModelGetVertexCount(), NumBatches, MaxPass,
			CullName(CurrentState->CullMode), CurrentState->IndexBufferBase, CurrentState->UseDynamicLighting, CurrentState->UseStaticLighting,
			CurrentState->LightingModulate2X, CurrentState->AmbientLightColor.R, CurrentState->AmbientLightColor.G, CurrentState->AmbientLightColor.B );
	if( Log )
	{
		debugf( TEXT("GolemDraw:  lit sphere %.1f %.1f %.1f radius %.1f"), CurrentState->LitSphere.X, CurrentState->LitSphere.Y, CurrentState->LitSphere.Z, CurrentState->LitSphere.W );
		for( INT l=0; l<8; l++ )
			if( CurrentState->Lights[l].Enabled )
				debugf( TEXT("GolemDraw:  light %i position %.1f %.1f %.1f %.0f (%.1f from the sphere) direction %.3f %.3f %.3f spot %i cutoff %.2f exponent %.2f attenuation %g %g %g diffuse %.3f %.3f %.3f %.3f"),
					l, CurrentState->Lights[l].Position.X, CurrentState->Lights[l].Position.Y, CurrentState->Lights[l].Position.Z, CurrentState->Lights[l].Position.W,
					FVector(CurrentState->Lights[l].Position - CurrentState->LitSphere).Size(),
					CurrentState->Lights[l].Direction.X, CurrentState->Lights[l].Direction.Y, CurrentState->Lights[l].Direction.Z, CurrentState->Lights[l].UseDirection,
					CurrentState->Lights[l].SpotCutoff, CurrentState->Lights[l].SpotExponent, CurrentState->Lights[l].ConstantAttenuation,
					CurrentState->Lights[l].LinearAttenuation, CurrentState->Lights[l].QuadraticAttenuation, CurrentState->Lights[l].Diffuse.X,
					CurrentState->Lights[l].Diffuse.Y, CurrentState->Lights[l].Diffuse.Z, CurrentState->Lights[l].Diffuse.W );
	}

	// What the stock driver gets back by restoring its whole deferred state at the end (step 7): here the depth and
	// alpha-test fields PopState compares, the cull mode, the fog colour, the lighting colours.
	UBOOL	SavedZWrite		= CurrentState->ZWrite,
			SavedZTest		= CurrentState->ZTest,
			SavedAlphaTest	= CurrentState->AlphaTest;
	INT		SavedAlphaRef	= CurrentState->AlphaRef;

	if( MatricesDirty )
		CommitMatrices();
	if( LightsDirty )
		CommitLights();

	// Lighting takes every colour from the material, none from the vertices (D3DRS_*MATERIALSOURCE = MATERIAL).
	// The material is the device's default until a Golem-path batch sets its own (SetRes's: the stock driver puts it
	// back after every Golem draw); GL's emission would otherwise keep the last colour the colour material tracked.
	RenDev->glDisable( GL_COLOR_MATERIAL );
	{
		FLOAT	DefaultHalf[4]	= { 0.5f, 0.5f, 0.5f, 1.0f },
				DefaultOne[4]	= { 1.0f, 1.0f, 1.0f, 1.0f },
				DefaultZero[4]	= { 0.0f, 0.0f, 0.0f, 1.0f };
		RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_DIFFUSE,  DefaultHalf );
		RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_AMBIENT,  DefaultOne );
		RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_SPECULAR, DefaultZero );
		RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_EMISSION, DefaultZero );
		RenDev->glMaterialf ( GL_FRONT_AND_BACK, GL_SHININESS, 0.f );
	}

	// The Golem path's FinalBlend over the plain bitmap (stock: one static UFinalBlend, made once, kept from the
	// garbage collector).
	DECLARE_STATIC_UOBJECT( UFinalBlend, GolemFinalBlend, {} );

	ECullMode	SwappedCull		= CurrentState->CullMode == CM_CW ? CM_CCW : CurrentState->CullMode == CM_CCW ? CM_CW : CM_None;
	UBOOL		FogOverridden	= 0;
	UBOOL		LoggedApprox	= 0;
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
				bUnreal = 1;	// (the stock engine never passes it) the material the caller set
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
			FOpenGLMaterialState*	GolemState	= NULL;
			DWORD					D3DSrc = 0, D3DDst = 0, D3DColorOp = 0, D3DAlphaOp = 0, D3DTexGen = 0;
			if( !bUnreal )
			{
				GolemState = MaterialStatePool.AllocateState( CurrentState->MaterialPasses[0] );

				UBOOL bAlphaBlend	= (Mat.Flags >> 2) & 1;		// FlagAlphaBlend
				D3DSrc				= GolemBlendToD3D( Mat.SrcBlend );
				D3DDst				= GolemBlendToD3D( Mat.DstBlend );
				GolemState->AlphaBlending	= bAlphaBlend;
				GolemState->SrcBlend		= bAlphaBlend ? D3DBlendToGL( D3DSrc ) : GL_ONE;
				GolemState->DestBlend		= bAlphaBlend ? D3DBlendToGL( D3DDst ) : GL_ZERO;
				GolemState->ZWrite			= !((Mat.Flags >> 16) & 1);	// FlagNoDepthWrite
				GolemState->TwoSided		= Mat.Flags & 1;			// FlagTwoSided
				GolemState->AlphaTest		= 0;
				GolemState->PixelShader		= PS_None;
				GolemState->TFactorColor	= FColor( (Mat.Colors[4] >> 16) & 0xff, (Mat.Colors[4] >> 8) & 0xff, Mat.Colors[4] & 0xff, Mat.Colors[4] >> 24 );
				GolemState->StagesUsed		= 1;

				FOpenGLMaterialStateStage& Stage = GolemState->Stages[0];
				Stage.UseNVCombine4	= 0;
				Stage.IsLightmap	= 0;
				if( !bStage0 )
				{
					// COLOR = ALPHA = SELECTARG2 DIFFUSE.
					D3DColorOp = D3DAlphaOp = D3DTOP_SELECTARG2_;
					SetStageColor( Stage, D3DOpToGL( RenDev, D3DTOP_SELECTARG2_, D3DTA_TEXTURE_, D3DTA_DIFFUSE_, 0 ) );
					SetStageAlpha( Stage, D3DOpToGL( RenDev, D3DTOP_SELECTARG2_, D3DTA_TEXTURE_, D3DTA_DIFFUSE_, 1 ) );
					Stage.TexCoordIndex	= TCS_Stream0;
					Stage.TexGenMode	= TCS_NoChange;
				}
				else
				{
					// The colour MODULATE (explicit or the default) becomes MODULATE2X: the lighting is at half through
					// the material's diffuse 0.5 below.
					D3DColorOp = GolemOpToD3D( 0, Mat.ColorWord, 0 );
					if( D3DColorOp == D3DTOP_MODULATE_ )
						D3DColorOp = D3DTOP_MODULATE2X_;
					D3DAlphaOp = GolemOpToD3D( 0, Mat.AlphaWord, 1 );
					FGolemCombiner ColorC = D3DOpToGL( RenDev, D3DColorOp, GolemArgToD3D(Mat.ColorWord,0), GolemArgToD3D(Mat.ColorWord,1), 0 );
					FGolemCombiner AlphaC = D3DOpToGL( RenDev, D3DAlphaOp, GolemArgToD3D(Mat.AlphaWord,0), GolemArgToD3D(Mat.AlphaWord,1), 1 );
					SetStageColor( Stage, ColorC );
					SetStageAlpha( Stage, AlphaC );
					if( (ColorC.Approximated || AlphaC.Approximated) && !LoggedApprox )
					{
						static INT Warned = 0;
						if( Warned++ < 8 )
							debugf( NAME_Warning, TEXT("OpenGLDrv: %s: Golem material %u stage 0 operations %08x/%08x have no exact fixed-function equivalent here"), Instance->GetFullName(), Batch.Material, Mat.ColorWord, Mat.AlphaWord );
						LoggedApprox = 1;
					}
					D3DTexGen = GolemTexGenToD3D( Mat.TexIndex, Mat.TexAutoGen );
					Stage.TexCoordIndex	= TCS_Stream0 + Min<INT>( Mat.TexIndex, 7 );
					switch( D3DTexGen & 0xffff0000 )
					{
					case D3DTSS_TCI_CAMERASPACEPOSITION_:			Stage.TexGenMode = TCS_CameraCoords;		break;
					case D3DTSS_TCI_CAMERASPACENORMAL_:				Stage.TexGenMode = TCS_ProjectorCoords;		break;	// (GL_NORMAL_MAP in SetMaterialBlending)
					case D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR_:	Stage.TexGenMode = TCS_CameraEnvMapCoords;	break;
					default:										Stage.TexGenMode = TCS_NoChange;			break;
					}
					Stage.UseTexGenMatrix	= 0;
					Stage.TexCoordCount		= TCN_2DCoords;
				}
			}

			// The first pass's blending, the cull mode swapped (Golem's geometry is mirrored); the Golem path culls
			// D3DCULL_CCW absolutely (none when two-sided), not the swapped mode.
			FOpenGLMaterialState* FirstState = GolemState ? GolemState : CurrentState->MaterialPasses[0];
			SetMaterialBlending( FirstState, GolemState ? CM_CCW : SwappedCull );
			SetLightmapProgram( FirstState );
			if( GolemState && !GolemState->Stages[0].Texture )
			{
				// An untextured Golem stage reads opaque white (D3DDRV-GOLEM.md section 9: not established for D3D8).
				RenDev->glActiveTextureARB( GL_TEXTURE0 );
				RenDev->glBindTexture( GL_TEXTURE_2D, RenDev->WhiteTextureID );
			}
			if( Flags & 0x200000 )
				RenDev->glPolygonMode( GL_FRONT_AND_BACK, GL_LINE );

			// Pass 0's fog colour override stays until the end (as the stock code).
			if( CurrentState->DistanceFogEnabled && CurrentState->MaterialPasses[0]->OverrideFogColor )
			{
				FPlane FogColor = CurrentState->MaterialPasses[0]->OverriddenFogColor.Plane();
				RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
				FogOverridden = 1;
			}

			if( GolemState )
			{
				// The lighting colours (the stock driver's D3D material, set on the device): diffuse half the Golem
				// diffuse, alpha whole; specular (no effect: the lights have none); ambient 1; emissive.
				FPlane Diffuse	= D3DColorPlane( Mat.Colors[0] );
				Diffuse.X *= 0.5f; Diffuse.Y *= 0.5f; Diffuse.Z *= 0.5f;
				FPlane Specular	= D3DColorPlane( Mat.Colors[1] ),
					   Ambient	= FPlane( 1.f, 1.f, 1.f, 1.f ),
					   Emissive	= D3DColorPlane( Mat.Colors[3] );
				RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_DIFFUSE,  (GLfloat*) &Diffuse  );
				RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_SPECULAR, (GLfloat*) &Specular );
				RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_AMBIENT,  (GLfloat*) &Ambient  );
				RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_EMISSION, (GLfloat*) &Emissive );
				RenDev->glMaterialf ( GL_FRONT_AND_BACK, GL_SHININESS, 0.f );

				// The global ambient: the Golem ambient plus the scene's, each byte saturated (FColor::operator+=).
				DWORD	GolemAmbient = Mat.Colors[2];
				FColor	SceneAmbient = CurrentState->AmbientLightColor;
				FColor	Sum(
					Min<INT>( 255, ((GolemAmbient >> 16) & 0xff) + SceneAmbient.R ),
					Min<INT>( 255, ((GolemAmbient >> 8) & 0xff) + SceneAmbient.G ),
					Min<INT>( 255, (GolemAmbient & 0xff) + SceneAmbient.B ),
					Min<INT>( 255, (GolemAmbient >> 24) + SceneAmbient.A ) );
				FPlane	AmbientColor = Sum.Plane();
				RenDev->glLightModelfv( GL_LIGHT_MODEL_AMBIENT, (GLfloat*) &AmbientColor );
			}

			if( Log )
			{
				if( GolemState )
				{
					FOpenGLMaterialStateStage& S = GolemState->Stages[0];
					debugf( TEXT("GolemDraw:  pass %u batch %u mat %u%s prio %u flags 0x%x Golem path: tex %s; D3D src/dst %u/%u blend %i zwrite %i cull %s stage0 %s colorop %u (%02x,%02x) alphaop %u (%02x,%02x) texcoord %08x; GL rgb %04x(%04x/%04x,%04x/%04x,%04x/%04x)x%g a %04x(%04x/%04x,%04x/%04x)x%g; colours %08x %08x %08x %08x %08x; cmds %u"),
						Pass, b, Batch.Material, Mat.bDefault ? TEXT(" (default)") : TEXT(""), Mat.Priority, Mat.Flags, UMat ? UMat->GetPathName() : TEXT("None"),
						D3DSrc, D3DDst, GolemState->AlphaBlending, GolemState->ZWrite, GolemState->TwoSided ? TEXT("None") : TEXT("CCW"),
						bStage0 ? TEXT("golem") : TEXT("lit colour only"), D3DColorOp, GolemArgToD3D(Mat.ColorWord,0), GolemArgToD3D(Mat.ColorWord,1),
						D3DAlphaOp, GolemArgToD3D(Mat.AlphaWord,0), GolemArgToD3D(Mat.AlphaWord,1), D3DTexGen,
						S.ColorOp, S.ColorArg1, S.ColorMod1, S.ColorArg2, S.ColorMod2, S.ColorArg0, S.ColorMod0, S.ColorScale,
						S.AlphaOp, S.AlphaArg1, S.AlphaMod1, S.AlphaArg2, S.AlphaMod2, S.AlphaScale,
						Mat.Colors[0], Mat.Colors[1], Mat.Colors[2], Mat.Colors[3], Mat.Colors[4], Batch.NumCommands );
				}
				else
					debugf( TEXT("GolemDraw:  pass %u batch %u mat %u%s prio %u flags 0x%x Unreal path: %s, %i pass(es), cull %s, stages %i, src/dst %04x/%04x zwrite %i twosided %i; cmds %u"),
						Pass, b, Batch.Material, Mat.bDefault ? TEXT(" (default)") : TEXT(""), Mat.Priority, Mat.Flags,
						(Flags & 1) ? TEXT("the caller's material") : UMat->GetPathName(), NumPasses, CullName(SwappedCull),
						CurrentState->MaterialPasses[0]->StagesUsed, CurrentState->MaterialPasses[0]->SrcBlend, CurrentState->MaterialPasses[0]->DestBlend,
						CurrentState->MaterialPasses[0]->ZWrite, CurrentState->MaterialPasses[0]->TwoSided, Batch.NumCommands );
				if( !GolemState )
					for( INT p=0; p<NumPasses; p++ )
						for( INT s=0; s<CurrentState->MaterialPasses[p]->StagesUsed; s++ )
						{
							FOpenGLMaterialStateStage& S = CurrentState->MaterialPasses[p]->Stages[s];
							debugf( TEXT("GolemDraw:   pass %i stage %i tex %i%s coords %i texgen %i rgb %04x(%04x/%04x,%04x/%04x,%04x/%04x)x%g a %04x(%04x/%04x,%04x/%04x)x%g"),
								p, s, S.Texture != NULL, S.IsLightmap ? TEXT(" lightmap") : TEXT(""), S.TexCoordIndex, S.TexGenMode,
								S.ColorOp, S.ColorArg1, S.ColorMod1, S.ColorArg2, S.ColorMod2, S.ColorArg0, S.ColorMod0, S.ColorScale,
								S.AlphaOp, S.AlphaArg1, S.AlphaMod1, S.AlphaArg2, S.AlphaMod2, S.AlphaScale );
						}
			}

			// The index buffer: the level's, bound by the engine with the base vertex of the entity's vertices.
			UBOOL	NoIndexBuffer	= CurrentState->IndexBuffer == NULL;
			_WORD*	IndexBuffer		= NoIndexBuffer ? NULL : (_WORD*) CurrentState->IndexBuffer->GetIndexData();
			GLuint	IndexBufferID	= NoIndexBuffer ? 0 : (GLuint) ((PTRINT) CurrentState->IndexBuffer->GetIndexData());
			if( NoIndexBuffer )
			{
				if( GolemState && --GolemState->NumRefs == 0 )
					MaterialStatePool.FreeState( GolemState );
				CurrentState->CurrentMaterialState = NULL;
				continue;
			}

			for( INT p=0; p<NumPasses; p++ )
			{
				FOpenGLMaterialState* PassState = GolemState ? GolemState : CurrentState->MaterialPasses[p];
				UBOOL RestoreFogColor = 0;
				if( bUnreal && p > 0 )
				{
					SetMaterialBlending( PassState, SwappedCull );
					SetLightmapProgram( PassState );
					if( CurrentState->DistanceFogEnabled && PassState->OverrideFogColor )
					{
						FPlane FogColor = PassState->OverriddenFogColor.Plane();
						RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
						RestoreFogColor = 1;
					}
				}

				if( RenDev->SUPPORTS_GL_ARB_vertex_buffer_object )
				{
					RenDev->glBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, IndexBufferID );
					IndexBuffer = NULL;
				}
				CommitStreams( 0, PassState );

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
					INT MinIndex = Cmd.MinVertex, MaxIndex = Cmd.MinVertex + Max<INT>( Cmd.NumVertices, 1 ) - 1;
					// Named for gl4es: the mesh instance (the actor's), the batch's material and the pass.
					if( GOpenGLDrawName )
						GOpenGLDrawName( ((QWORD)(PTRINT)Instance * 0x9E3779B97F4A7C15ULL) ^ ((QWORD)Batch.Material << 40) ^ ((QWORD)(Pass * 8 + p) << 20) ^ 0x474F4C454DULL );
					if( RenDev->SUPPORTS_GL_ATI_element_array )
					{
						RenDev->glEnableClientState( GL_ELEMENT_ARRAY_ATI );
						RenDev->glArrayObjectATI( GL_ELEMENT_ARRAY_ATI, 1, GL_UNSIGNED_SHORT, 0, IndexBufferID, Cmd.FirstIndex * sizeof(_WORD) );
						RenDev->glDrawRangeElementArrayATI( Mode, MinIndex, MaxIndex, Count );
					}
					else
						RenDev->glDrawRangeElements( Mode, MinIndex, MaxIndex, Count, GL_UNSIGNED_SHORT, IndexBuffer + Cmd.FirstIndex );
					Triangles += Prims;
				}

				if( RestoreFogColor )
				{
					FPlane FogColor = CurrentState->DistanceFogColor.Plane();
					RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
				}
			}

			if( GolemState )
			{
				if( --GolemState->NumRefs == 0 )
					MaterialStatePool.FreeState( GolemState );
				CurrentState->CurrentMaterialState = NULL;
			}
		}
	}

	if( OutTriangles )
		*OutTriangles = Triangles;

	// The restore (step 7): the default lighting colours (SetRes's), the colours from the vertices again, the cull
	// mode, depth and alpha test, the fog colour, solid fill; the next draw sets its blending, units and lights anew.
	FLOAT	ColorHalf[4]	= { 0.5f, 0.5f, 0.5f, 1.0f },
			ColorOne[4]		= { 1.0f, 1.0f, 1.0f, 1.0f },
			ColorZero[4]	= { 0.0f, 0.0f, 0.0f, 1.0f };
	RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_DIFFUSE,  ColorHalf );
	RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_AMBIENT,  ColorOne );
	RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_SPECULAR, ColorZero );
	RenDev->glMaterialfv( GL_FRONT_AND_BACK, GL_EMISSION, ColorZero );
	RenDev->glMaterialf ( GL_FRONT_AND_BACK, GL_SHININESS, 0.f );
	RenDev->glEnable( GL_COLOR_MATERIAL );
	RenDev->glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	if( FogOverridden && CurrentState->DistanceFogEnabled )
	{
		FPlane FogColor = CurrentState->DistanceFogColor.Plane();
		RenDev->glFogfv( GL_FOG_COLOR, (GLfloat*) &FogColor );
	}
	ApplyCullMode( CurrentState->CullMode );
	CurrentState->ZWrite	= SavedZWrite;
	CurrentState->ZTest		= SavedZTest;
	CurrentState->AlphaTest	= SavedAlphaTest;
	CurrentState->AlphaRef	= SavedAlphaRef;
	RenDev->glDepthMask( SavedZWrite ? GL_TRUE : GL_FALSE );
	RenDev->glDepthFunc( SavedZTest ? GL_LEQUAL : GL_ALWAYS );
	RenDev->glAlphaFunc( GL_GREATER, SavedAlphaRef / 255.f );
	if( SavedAlphaTest )
		RenDev->glEnable( GL_ALPHA_TEST );
	else
		RenDev->glDisable( GL_ALPHA_TEST );
	CurrentState->CurrentMaterialState	= NULL;
	LightsDirty							= 1;
	ArraysDirty							= 1;

	if( Log )
	{
		debugf( TEXT("GolemDraw:  %i triangles"), Triangles );
		GolemDebugCalls--;
	}

	unguard;
}

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
