/*=============================================================================
	UnLodMesh.cpp: Unreal LOD mesh pseudo-abstract base.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Erik de Neve		 
	    
=============================================================================*/ 

#include "EnginePrivate.h"
#include "UnRender.h"

/*-----------------------------------------------------------------------------
	ULodMesh/Instance object implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(ULodMeshInstance);
IMPLEMENT_CLASS(ULodMesh);


void ULodMesh::Serialize( FArchive& Ar )
{
	guard(ULodMesh::Serialize);

	// Serialize parent's variables
	Super::Serialize(Ar);

	// Any re-saving of mesh: stamp with current version number.
	if( Ar.IsSaving() )
		InternalVersion = LODMESH_VERSION;

	Ar << InternalVersion;

	// Serialize the additional LodMesh variables.
	Ar << ModelVerts;
	Ar << Verts;
#if !U2_RETAIL
	if( InternalVersion < 2 ) 
	{
		// Dummy legacy data.
		TArray<FMeshTri> Tris;
#endif

	// (The retail game's meshes are version 1: Tris and CollapsePointThus are members and always in the file.
	// Stock 0x103bcfe0.)
	Ar << Tris;
#if !U2_RETAIL
	}
#endif
	Ar << Materials;
	Ar << Scale << Origin << RotOrigin;
#if !U2_RETAIL
	if( InternalVersion < 2 ) 
	{
		// Dummy legacy data.
		TArray<_WORD> CollapsePointThus;
#endif
	Ar << CollapsePointThus;
#if !U2_RETAIL
	}
#endif
	Ar << FaceLevel;
	Ar << Faces;
	Ar << CollapseWedgeThus;
	Ar << Wedges;
	Ar << MeshMaterials;
	Ar << MeshScaleMax;
	Ar << LODHysteresis << LODStrength << LODMinVerts << LODMorph << LODZDisplace;
#if !U2_RETAIL
	if( InternalVersion >= 3)
	{
		Ar << bImpostorPresent; 
		Ar << ImpostorProps;
	}	

	if( InternalVersion >= 4)
	{
		Ar << SkinTesselationFactor; 
	}	
#endif

	if( !Ar.IsPersistent() )
	{		
	}

	unguardobj;
}


void ULodMeshInstance::Serialize( FArchive& Ar )
{
	guard(ULodMeshInstance::Serialize);
	// Serialize parent
	Super::Serialize(Ar);

	// Serialize - when not loading or saving:
	if( !Ar.IsPersistent() )
	{
	}

	unguardobj;
}



// (Stock 0x103bc630, 0x103bc660, 0x103bc690, 0x103bc6c0.)
#if U2_RETAIL
FName ULodMeshInstance::AnimGetBaseName(HMeshAnim InAnim)
{
	return InAnim ? ((FMeshAnimSeq*)InAnim)->BaseName : FName(NAME_None);
}
FName ULodMeshInstance::AnimGetSlotName(HMeshAnim InAnim)
{
	return InAnim ? ((FMeshAnimSeq*)InAnim)->SlotName : FName(NAME_None);
}
FName ULodMeshInstance::AnimGetVersionName(HMeshAnim InAnim)
{
	return InAnim ? ((FMeshAnimSeq*)InAnim)->VersionName : FName(NAME_None);
}
FName ULodMeshInstance::AnimGetExtInfoName(HMeshAnim InAnim, DWORD InIndex)
{
	if( InAnim && InIndex<2 )
		return ((FMeshAnimSeq*)InAnim)->ExtInfoName[InIndex];
	return NAME_None;
}

// (Stock 0x10359cb0, compared rev2: folded with the other functions that return 0.)
UMaterial* ULodMeshInstance::GetTexture( INT Count, AActor* Owner )
{
	return NULL;
}
#endif

/*-----------------------------------------------------------------------------
	The end.
-----------------------------------------------------------------------------*/

