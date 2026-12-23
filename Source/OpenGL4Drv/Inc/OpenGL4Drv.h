/*=============================================================================
	OpenGL4Drv.h: OpenGL4Drv's package header (OpenGL 4.1 core, OpenGL ES 3.0, WebGL 2).
=============================================================================*/

#ifndef HEADER_OPENGL4DRV
#define HEADER_OPENGL4DRV

#include "SDL.h"
#include "OpenGL4Api.h"

#include "Engine.h"

// The components of the quad vertex buffer (LockDynBuffer).
enum EVertexComponents
{
	VF_Position = 1 << 0,
	VF_Normal   = 1 << 1,
	VF_Diffuse  = 1 << 2,
	VF_Specular = 1 << 3,
	VF_Tex1     = 1 << 4,
	VF_Tex2     = 1 << 5,
	VF_Tex3     = 1 << 6,
	VF_Tex4     = 1 << 7,
};

FORCEINLINE INT GetResourceHashIndex(QWORD CacheId)
{
	return ((DWORD) CacheId & 0xfff) ^ (((DWORD) CacheId & 0xff00) >> 4) + (((DWORD) CacheId & 0xf0000) >> 16);
}

// UMaterial has no MaterialType hint here: the material type checks are Cast<>() (MaterialCast).
enum
{
	MT_Modifier = 0, MT_BitmapMaterial = 0, MT_Texture = 0, MT_ConstantMaterial = 0, MT_VertexColor = 0,
	MT_Combiner = 0, MT_Shader = 0, MT_TerrainMaterial = 0, MT_ProjectorMaterial = 0, MT_TexModifier = 0,
	MT_FinalBlend = 0, MT_ColorModifier = 0, MT_OpacityModifier = 0, MT_MaterialSequence = 0, MT_MaterialSwitch = 0,
	MT_ParticleMaterial = 0,
};

#include "GL4Transcode.h"
#include "OpenGL4Programs.h"
#include "OpenGL4Resource.h"
#include "OpenGL4RenderInterface.h"
#include "OpenGL4RenderDevice.h"

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
