/*============================================================================
	Karma Integration Support

    - TriList BSP/Terrain/StaticMesh query

	The retail Unreal II's version (Legend's Karma integration of build 829),
	written from the stock Engine.dll. The level is one Karma triangle-list
	model; when a ragdoll's model comes near it, Karma calls KTriListGenerator
	for the level's triangles inside a sphere, and gets them straight into its
	own list: terrain, level BSP, blocking volumes and static meshes. Later
	engines (XMP's source) keep a list per actor and tag every triangle with
	its material; the retail game does neither.
============================================================================*/

#include "EnginePrivate.h"
#if !U2_RETAIL
#define OLD_COLLISION_CODE 0
#endif

#ifdef WITH_KARMA

// Which kinds of geometry the generator hands to Karma (exec variables, all on).
#if U2_RETAIL
EXECVAR( UBOOL, KarmaUseTerrain, 1 );
EXECVAR( UBOOL, KarmaUseBSP, 1 );
EXECVAR( UBOOL, KarmaUseSM, 1 );

// The actor whose brush or static mesh is being added: its triangles are moved to the world. (Stock 0x105f01e0.)
static AActor* GKTriListActor = NULL;

// The static mesh being added: world to its space and back, and the query's box in its space.
// (Stock 0x105f01e8, 0x105f0228 and 0x105f0268.)
static FMatrix GKWorldToLocal, GKLocalToWorld;
static FBox GKLocalBox;

// Logs the collision tree of every static mesh that is added, while it is set (nothing in the stock DLL sets
// it; the generator clears it. Stock 0x105f02d8.)
static UBOOL GKDumpStaticMeshes = 0;
#endif

/*********************** TRI LIST GENERATOR *********************/

/*  Gets the offset in the vertex_memory of a vertex at position
    (lx, ly) within region. */
#define GET_VERT(lx, ly) ((lx) + ((ly)*spanX))

/*  Add all visible tris in region to trilist. (Stock 0x103564d0.) */
#if U2_RETAIL
void MEAPI KAddHeightmapTriangles(ATerrainInfo* t, INT min[2], INT max[2], McdUserTriangle* triangles)
#else
static void MEAPI KAddHeightmapTriangles(ATerrainInfo* t, 
                                         INT min[2], INT max[2], 
                                         KarmaTriListData *triData)
#endif
{
    guard(KAddHeightmapTriangles);
    /* Defines how me make 2 triangles out of a heightfield square.
       First/second triangle, vertex1/2/3, dx/dy */
    static int normalOrder[2][3][2] =
    {
        {{0, 0}, {1, 1}, {0, 1}},
        {{0, 0}, {1, 0}, {1, 1}}
    };
    static int turnedOrder[2][3][2] =
    {
        {{0, 0}, {1, 0}, {0, 1}},
        {{1, 0}, {1, 1}, {0, 1}}
    };
#if U2_RETAIL
    KarmaTriListData* triData = &KGData->TriListData;
    INT ix, iy, k, m, vert_count = 0, tri_count = 0;

    /* First, copy all vertices into vertex_memory */
    for(iy=min[1]; iy<=max[1]; iy++)
#else
    INT ix, iy, k, m, spanX, spanY, vert_count = 0, tri_count = 0;

	INT stride = 1;
	if(t->bKCollisionHalfRes)
#endif
    {
#if U2_RETAIL
        for(ix=min[0]; ix<=max[0]; ix++)
        {
            KU2MEPosition(triData->vertex_memory[triData->num_vert+vert_count],
                t->Vertices(t->GetGlobalVertex(ix, iy)));
#else
		if( (max[0] - min[0]) & 0x01 ) // If size is odd.
		{
			if(min[0] > 0)
				min[0] -= 1;
			else if(max[0] < t->HeightmapX-1)
				max[0] += 1;
		}

		if( (max[1] - min[1]) & 0x01 )
		{
			if(min[1] > 0)
				min[1] -= 1;
			else if(max[1] < t->HeightmapY-1)
				max[1] += 1;
		}

		check(((max[0] - min[0]) & 0x01) == 0);
		check(((max[1] - min[1]) & 0x01) == 0);

		stride = 2;

		/* Number of vertices in X and Y directions. */
		spanX = (max[0] - min[0])/2 + 1;
		spanY = (max[1] - min[1])/2 + 1;
	}
	else
	{
		spanX = max[0] - min[0] + 1;
		spanY = max[1] - min[1] + 1;
	}

    /* First, copy all vertices into vertex_memory */
    for(iy=min[1]; iy<=max[1]; iy += stride)
    {
        for(ix=min[0]; ix<=max[0]; ix += stride)
        {
			if(triData->num_vert+vert_count >= KTRILIST_SIZE*3)
				return;

#if TERRAIN_MEM
			if(t->Vertices.Num() > 0)
			{
#endif
            KU2MEPosition(triData->vertex_memory[triData->num_vert+vert_count],
                t->Vertices(t->GetGlobalVertex(ix, iy)));
#if TERRAIN_MEM
			}
			else
			{
				KU2MEPosition(triData->vertex_memory[triData->num_vert+vert_count],
					t->GetVertexFromStreamData(ix, iy)->Position);
			}
#endif
#endif
            vert_count++;
        }
    }

    /* Number of vertices in X and Y directions. */
#if U2_RETAIL
    INT spanX = max[0] - min[0] + 1;
    INT spanY = max[1] - min[1] + 1;

    /* Then make each triangle. */
    for(iy=0; iy<spanY-1; iy++)
#else
	INT lix, liy; // These are indices into the 2-d array of verts generated above.
    for(iy=min[1], liy=0; iy<max[1]; iy += stride, liy++)
#endif
    {
#if U2_RETAIL
        for(ix=0; ix<spanX-1; ix++)
#else
        for(ix=min[0], lix=0; ix<max[0]; ix += stride, lix++)
#endif
        {
            /* Check if this sqare is 'visible' */
#if U2_RETAIL
            if(t->GetQuadVisibilityBitmap(min[0]+ix, min[1]+iy))
#else
            if(t->bKCollisionHalfRes || t->GetQuadVisibilityBitmap(ix, iy))
#endif
            {
#if !U2_RETAIL
				MeReal quadFriction = 1, quadRestitution = 1;
				UMaterial* quadMaterial = t->GetQuadDomMaterialBitmap(ix, iy);
#endif
                /* [ix,iy] now points at bottom left-hand corner of possible square (2 triangles). */
                for(k=0; k<2; k++)
                {
#if U2_RETAIL
                    McdUserTriangle *tri = &(triangles[triData->num_tri + tri_count]);
                    MeBool turn = t->GetEdgeTurnBitmap(min[0]+ix, min[1]+iy);
#else
					if(triData->num_tri + tri_count >= KTRILIST_SIZE)
						return;

                    McdUserTriangle *tri = &(triData->triangles[triData->num_tri + tri_count]);

					// If bKCollisionHalfRes, ignore edge turn bitmap.
                    MeBool turn;
					if(t->bKCollisionHalfRes)
						turn = 0;
					else
						turn = t->GetEdgeTurnBitmap(ix, iy);
#endif

                    for(m=0; m<3; m++)
                    {
                        INT vOffset;

                        if(turn)
#if U2_RETAIL
                            vOffset = GET_VERT(ix + turnedOrder[k][m][0], iy + turnedOrder[k][m][1]);
#else
                            vOffset = GET_VERT(lix + turnedOrder[k][m][0], liy + turnedOrder[k][m][1]);
#endif
                        else
#if U2_RETAIL
                            vOffset = GET_VERT(ix + normalOrder[k][m][0], iy + normalOrder[k][m][1]);
#else
                            vOffset = GET_VERT(lix + normalOrder[k][m][0], liy + normalOrder[k][m][1]);

						check(vOffset >= 0 && vOffset < vert_count);
#endif

                        tri->vertices[m] = &(triData->vertex_memory[triData->num_vert+vOffset]);
                    }

                    /* Calculate Normal -- Must be related to vertices / edges using RH rule */
                    MeVector3 edge1, edge2;

                    MeVector3Subtract(edge1, *(tri->vertices[1]), *(tri->vertices[0]));
                    MeVector3Subtract(edge2, *(tri->vertices[2]), *(tri->vertices[1]));

                    int nix = triData->num_norm + tri_count;
#if !U2_RETAIL
					if(nix >= KTRILIST_SIZE)
						return;
#endif

                    MeVector3Cross(triData->normal_memory[nix], edge1, edge2);
                    MeVector3Normalize(triData->normal_memory[nix]);

                    tri->normal = (&triData->normal_memory[nix]);
#if !U2_RETAIL
                    tri->flags = (McdTriangleFlags)(kMcdTriangleUseEdge0 | kMcdTriangleUseEdge1 | kMcdTriangleUseEdge2 | kMcdTriangleUseSmallestPenetration);

					KarmaTriUserData* tUData = &triData->tri_list_udata[nix];
					tUData->localFriction = quadFriction;
                    tUData->localRestitution = quadRestitution;
					tUData->localMaterial = quadMaterial;
                    tri->triangleData.ptr = tUData;
#endif

                    tri_count++;

#if U2_RETAIL
                    tri->flags = kMcdTriangleUseSmallestPenetration;
                    tri->triangleData.ptr = NULL;
#endif
                } /* for k (each triangle) */
            } /* if visible */
        } /* for ix */
    } /* for iy */

    triData->num_tri += tri_count;
    triData->num_norm += tri_count;
    triData->num_vert += vert_count;
    unguard;
}

// (Stock 0x103559d0.)
static UBOOL MEAPI KSphereCheck(const FSphere* s1, const FSphere* s2)
{
    FVector delta = *s2 - *s1;
    if(delta.SizeSquared() < (s1->W + s2->W) * (s1->W + s2->W))
        return 1;
    else
        return 0;
}

/* Traverse BSP tree (iterate/recurse) adding relevant tris. For a volume's or a static mesh's own model
   (GKTriListActor) the model is moved to the world first. (Stock 0x10355a30.) */
#if U2_RETAIL
void MEAPI KAddBSPTriangles(UModel* model, INT iNode, const FSphere* Sphere, McdUserTriangle* triangles)
#else
static void MEAPI KAddBSPTriangles(UModel* model, INT iNode, const FSphere* Sphere, KarmaTriListData *triData)
#endif
{
    guard(KAddBSPTriangles);
#if U2_RETAIL
    KarmaTriListData* triData = &KGData->TriListData;
#endif
	do
	{
		FBspNode* Node   = &model->Nodes( iNode );

#if U2_RETAIL
		FCoords  Coords;
		FCoords* ToWorld = NULL;
		if( GKTriListActor )
		{
			Coords  = GKTriListActor->ToWorld();
			ToWorld = &Coords;
		}

		FLOAT Dist = ToWorld ? Node->Plane.TransformPlaneByOrtho(*ToWorld).PlaneDot(*Sphere) : Node->Plane.PlaneDot(*Sphere);
#else
		FLOAT Dist       = Node->Plane.PlaneDot(*Sphere);
#endif

		if( Dist < -Sphere->W ) /* Entirely behind plane */
			iNode = Node->iBack;
		else if(Dist > Sphere->W) /* Entirely in front of plane */
            iNode = Node->iFront;
        else /* Overlapping plane - add all coplanar polys.. */
        {
            INT iPNode = iNode;
            while(iPNode != INDEX_NONE)
            {
                FBspNode* PNode = &model->Nodes( iPNode );
    			FBspSurf* Surf = &model->Surfs(PNode->iSurf);

                int i, fVert = PNode->iVertPool;

#if U2_RETAIL
                FSphere Bound = ToWorld
					? FSphere( PNode->ExclusiveSphereBound.TransformPointBy(*ToWorld), PNode->ExclusiveSphereBound.W )
					: PNode->ExclusiveSphereBound;
                UBOOL overlap = KSphereCheck(Sphere, &Bound);
#else
                UBOOL overlap = KSphereCheck(&PNode->ExclusiveSphereBound, Sphere);
#endif

                if(overlap && PNode->NumVertices > 0 && !(Surf->PolyFlags & PF_NotSolid)) /* If there are any triangles to add. */
                {
                    /* Add Vertices */
                    for(i=0; i<PNode->NumVertices; i++)
                    {
						FVector uPoint = model->Points(model->Verts(fVert+i).pVertex);
#if U2_RETAIL
						if( ToWorld )
							uPoint = uPoint.TransformPointBy(*ToWorld);
#else
						if(triData->num_vert+i >= KTRILIST_SIZE*3)
							return;
#endif

                        KU2MEPosition(triData->vertex_memory[triData->num_vert+i],
                            uPoint);
                    }

                    /* Add Normal */
#if U2_RETAIL
                    FPlane Plane = ToWorld ? PNode->Plane.TransformPlaneByOrtho(*ToWorld) : PNode->Plane;
                    triData->normal_memory[triData->num_norm][0] = Plane.X;
                    triData->normal_memory[triData->num_norm][1] = Plane.Y;
                    triData->normal_memory[triData->num_norm][2] = Plane.Z;
#else
					if(triData->num_norm >= KTRILIST_SIZE)
						return;

                    /* Add Normal */
                    triData->normal_memory[triData->num_norm][0] = PNode->Plane.X;
                    triData->normal_memory[triData->num_norm][1] = PNode->Plane.Y;
                    triData->normal_memory[triData->num_norm][2] = PNode->Plane.Z;
#endif

                    /* Add Triangles (as a fan about first vertex) */
                    for(i=0; i<PNode->NumVertices-2; i++)
                    {
#if U2_RETAIL
                        McdUserTriangle *tri = &(triangles[triData->num_tri+i]);

                        tri->normal = &triData->normal_memory[triData->num_norm];
#else
						if(triData->num_tri >= KTRILIST_SIZE)
								return;

                        McdUserTriangle *tri = &(triData->triangles[triData->num_tri]);
#endif

                        tri->vertices[0] = &(triData->vertex_memory[triData->num_vert+0]);
                        tri->vertices[1] = &(triData->vertex_memory[triData->num_vert+i+1]);
                        tri->vertices[2] = &(triData->vertex_memory[triData->num_vert+i+2]);
#if !U2_RETAIL
						MeVector3 edge1, edge2, triNorm;
						MeVector3Subtract(edge1, *(tri->vertices[1]), *(tri->vertices[0]));
						MeVector3Subtract(edge2, *(tri->vertices[2]), *(tri->vertices[1]));
						MeVector3Cross(triNorm, edge1, edge2);
						if( MeVector3MagnitudeSqr(triNorm) < (MeReal)0.01 * (MeReal)0.01 )
							continue;

                        tri->normal = &triData->normal_memory[triData->num_norm];
#endif

                        // We only want 'edge' contacts for interior edges of the polygon.
                        tri->flags = (McdTriangleFlags)(kMcdTriangleUseSmallestPenetration | kMcdTriangleUseEdge1);

                        if(i == 0)
                            tri->flags = (McdTriangleFlags)(tri->flags | kMcdTriangleUseEdge0);

                        // (Never true inside this loop, in the stock code as in Epic's.)
                        if(i == PNode->NumVertices-2)
                            tri->flags = (McdTriangleFlags)(tri->flags | kMcdTriangleUseEdge2);

#if U2_RETAIL
                        tri->triangleData.ptr = NULL;
#else
						KarmaTriUserData* tUData = &triData->tri_list_udata[triData->num_tri];
						tUData->localFriction = 1;
						tUData->localRestitution = 1;
						tUData->localMaterial = Surf->Material;
						tri->triangleData.ptr = tUData;

						triData->num_tri++;
#endif
                    }

#if U2_RETAIL
                    triData->num_tri += PNode->NumVertices-2;
#endif
                    triData->num_vert += PNode->NumVertices;
                    triData->num_norm += 1;
                }
                iPNode = PNode->iPlane;
            }

			if( Node->iBack != INDEX_NONE )
#if U2_RETAIL
			    KAddBSPTriangles(model, Node->iBack, Sphere, triangles);
#else
			    KAddBSPTriangles(model, Node->iBack, Sphere, triData);
#endif
			iNode = Node->iFront;
		}
	}
	while(iNode != INDEX_NONE);
    unguard;
}

// Logs a static mesh's collision tree. (Stock 0x10355ec0.)
#if U2_RETAIL
static void KDumpStaticMesh( UStaticMesh* mesh )
#else
void MEAPI KTriListQuery(ULevel* level, FSphere* sphere, KarmaTriListData* triData)
#endif
{
#if U2_RETAIL
	debugf( TEXT("SM %s"), mesh->GetFullName() );
	for( INT i=0; i<mesh->CollisionNodes.Num(); i++ )
#else
	guard(KTriListQuery);

	check(level);


	triData->num_tri = 0;
    triData->num_norm = 0;
    triData->num_vert = 0;

    /* ***** TERRAIN TRIANGLES ***** */
    guard(AddTerrain);
    for( INT z=0; z<64; z++ )
#endif
	{
#if U2_RETAIL
		FStaticMeshCollisionNode& Node = mesh->CollisionNodes(i);
		debugf( TEXT("Node %d: Tri %d, Back %d, Front %d, Coplanar %d"), i, Node.TriangleIndex, Node.ChildIndices[0], Node.ChildIndices[1], Node.CoplanarIndex );
	}
	for( INT i=0; i<mesh->CollisionTriangles.Num(); i++ )
#else
        AZoneInfo* Z = level->GetZoneActor(z);
        if(Z && Z->bTerrainZone) 
#endif
	{
#if U2_RETAIL
		FStaticMeshCollisionTriangle& Tri = mesh->CollisionTriangles(i);
		debugf( TEXT("Tri %d: V(%d, %d, %d), N(%.3f, %.3f, %.3f)"), i, Tri.VertexIndices[0], Tri.VertexIndices[1], Tri.VertexIndices[2], Tri.Plane.X, Tri.Plane.Y, Tri.Plane.Z );
#else
            for(INT t=0; t<Z->Terrains.Num(); t++)
            {
                ATerrainInfo* tInfo = Z->Terrains(t);
                INT min[2], max[2];

                FVector hPos = sphere->TransformPointBy(tInfo->ToHeightmap);

                MeReal rangeX = fabs((sphere->W)/tInfo->TerrainScale.X);
                MeReal rangeY = fabs((sphere->W)/tInfo->TerrainScale.Y);

                min[0] = MeCLAMP(appFloor(hPos[0] - rangeX), 0, tInfo->HeightmapX-1);
                max[0] = MeCLAMP(appCeil(hPos[0] + rangeX), 0, tInfo->HeightmapX-1);

                min[1] = MeCLAMP(appFloor(hPos[1] - rangeY), 0, tInfo->HeightmapY-1);
                max[1] = MeCLAMP(appCeil(hPos[1] + rangeY), 0, tInfo->HeightmapY-1);

                /* If there are some triangles under this object, add to list. */
                if((max[0] > min[0]) || (max[1] > min[1]))
                {
                    KAddHeightmapTriangles(tInfo, min, max, triData);
#endif
	}
}

/* Traverse a static mesh's collision tree adding relevant tris: the mesh's triangles whose boxes touch the
   query's box (GKLocalBox, in the mesh's space), moved to the world (GKLocalToWorld). Stops when Karma's list is
   nearly full. (Stock 0x10355fc0.) */
#if U2_RETAIL
void MEAPI KAddStaticMeshTriangles(UStaticMesh* mesh, INT iNode, const FSphere* Sphere, McdUserTriangle* triangles)
#else
        }
    }
    unguard;

    /* ***** BSP TRIANGLES ***** */
	guard(AddBSP);
    KAddBSPTriangles(level->Model, 0, sphere, triData);
	unguard;


    /* ***** STATIC-MESH TRIANGLES ***** */
	guard(AddStaticMesh);

	FMemMark Mark(GMem);

	// Query to find all actors we are overlapping.
	FVector bMin = FVector(sphere->X - sphere->W, sphere->Y - sphere->W, sphere->Z - sphere->W);
	FVector bMax = FVector(sphere->X + sphere->W, sphere->Y + sphere->W, sphere->Z + sphere->W);
	FBox box = FBox(bMin, bMax);

	// We use a box check, with the extent the radius of the sphere
	FCheckResult* first = level->Hash->ActorOverlapCheck(GMem, NULL, &box, 1);
	for(FCheckResult* result = first; result; result=result->GetNext())
#endif
{
#if U2_RETAIL
    guard(KAddStaticMeshTriangles);
    KarmaTriListData* triData = &KGData->TriListData;
	while( iNode != INDEX_NONE )
#else
		AActor* nearActor = result->Actor;

		// If this actor is set up so we shoul collide against it per-triangle, add triangles to the list here.
		if(	nearActor && nearActor->StaticMesh && 
			nearActor->bBlockKarma &&
			!nearActor->StaticMesh->UseSimpleKarmaCollision )
#endif
	{
#if U2_RETAIL
		FStaticMeshCollisionNode* Node = &mesh->CollisionNodes( iNode );
		if( !Node->BoundingBox.Intersect( GKLocalBox ) )
#else
			KGData->StaticMeshTris.Empty();
			nearActor->StaticMesh->TriangleSphereQuery(nearActor, *sphere, KGData->StaticMeshTris);

			FMatrix local2World = nearActor->LocalToWorld();
			FLOAT   l2w_det = local2World.Determinant();
			FMatrix l2w_TA = local2World.TransposeAdjoint();
			TArray<FStaticMeshVertex> *meshVerts = &nearActor->StaticMesh->VertexStream.Vertices;

			// Then transform to Karma space and add to tri-list data.
			for(INT i=0; i<KGData->StaticMeshTris.Num(); i++)
			{
				if(	triData->num_tri >= KTRILIST_SIZE || 
					triData->num_vert+2 >= KTRILIST_SIZE*3 ||
					triData->num_norm >= KTRILIST_SIZE)
#endif
			return;

		// (As the stock code has it: the distance is in the mesh's space, the radius in the world's.)
#if U2_RETAIL
		FStaticMeshCollisionTriangle* Triangle = &mesh->CollisionTriangles( Node->TriangleIndex );
		FLOAT Dist = Triangle->Plane.PlaneDot( GKWorldToLocal.TransformFVector( *Sphere ) );

		if( Dist < -Sphere->W ) /* Entirely behind plane */
			iNode = Node->ChildIndices[0];
		else if( Dist > Sphere->W ) /* Entirely in front of plane */
			iNode = Node->ChildIndices[1];
#else
				McdUserTriangle *tri = &(triData->triangles[triData->num_tri]);

				tri->vertices[0] = &(triData->vertex_memory[triData->num_vert+0]);
				tri->vertices[1] = &(triData->vertex_memory[triData->num_vert+1]);
				tri->vertices[2] = &(triData->vertex_memory[triData->num_vert+2]);
                tri->normal = &triData->normal_memory[triData->num_norm];

				FStaticMeshCollisionTriangle* meshTri =  KGData->StaticMeshTris(i);

#if !OLD_COLLISION_CODE
				FVector verts[3] = 
				{ 
					(*meshVerts)(meshTri->VertexIndices[0]).Position, 
					(*meshVerts)(meshTri->VertexIndices[1]).Position,
					(*meshVerts)(meshTri->VertexIndices[2]).Position
				};
				FPlane meshTriPlane	= FPlane( verts[0], ((verts[1]-verts[2]) ^ (verts[0]-verts[2])).SafeNormal() );
#endif

				// transform vertices and normal into world space.
				// note - this takes into account the static mesh scaling.
				FVector tmp;

				// If negative draw-scale - reverse triangle winding/direction
				if(l2w_det > 0.0f) // NORMAL
				{
					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[0]).Position);
					KU2MEPosition(*tri->vertices[0], tmp);

					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[2]).Position);
					KU2MEPosition(*tri->vertices[1], tmp);

					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[1]).Position);
					KU2MEPosition(*tri->vertices[2], tmp);

#if OLD_COLLISION_CODE
					tmp = meshTri->Plane.TransformByUsingAdjointT(local2World, l2w_TA);
#else
					tmp = meshTriPlane.TransformByUsingAdjointT(local2World, l2w_TA);
#endif
					KU2MEVecCopy(*tri->normal, tmp);
				}
#endif
		else /* Overlapping plane - add all coplanar triangles.. */
		{
#if U2_RETAIL
			guard(OverlappingPlane);
			INT iCNode = iNode;
			while( iCNode != INDEX_NONE )
#else
					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[0]).Position);
					KU2MEPosition(*tri->vertices[0], tmp);

					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[1]).Position);
					KU2MEPosition(*tri->vertices[1], tmp);

					tmp = local2World.TransformFVector((*meshVerts)(meshTri->VertexIndices[2]).Position);
					KU2MEPosition(*tri->vertices[2], tmp);

#if OLD_COLLISION_CODE
					tmp = -1.0f * meshTri->Plane.TransformByUsingAdjointT(local2World, l2w_TA);
#else
					tmp = -1.0f * meshTriPlane.TransformByUsingAdjointT(local2World, l2w_TA);
#endif
					KU2MEVecCopy(*tri->normal, tmp);
				}

				// one sided, use all edges, dont use smallest penetration
				tri->flags = (McdTriangleFlags)(kMcdTriangleUseEdge0 | kMcdTriangleUseEdge1 | kMcdTriangleUseEdge2 | kMcdTriangleUseSmallestPenetration );

				// default tri list data.
				KarmaTriUserData* tUData = &triData->tri_list_udata[triData->num_tri];
				tUData->localFriction = 1;
				tUData->localRestitution = 1;
				tUData->localMaterial = nearActor->StaticMesh->GetSkin(nearActor, meshTri->MaterialIndex);
				tri->triangleData.ptr = tUData;

				(triData->num_tri) += 1;
				(triData->num_vert) += 3;
				(triData->num_norm) += 3;
			}
		}
	}

	Mark.Pop();

	unguard;

    /* debug drawing */
    if(KGData->DebugDrawOpt & KDRAW_Triangles)
#endif
			{
#if U2_RETAIL
				FStaticMeshCollisionNode* CNode = &mesh->CollisionNodes( iCNode );
				FStaticMeshCollisionTriangle* CTriangle = &mesh->CollisionTriangles( CNode->TriangleIndex );
				if( CNode->BoundingBox.Intersect( GKLocalBox ) )
#else
        for(INT t=0; t<triData->num_tri; t++)
#endif
				{
#if U2_RETAIL
					guard(AddTriangle);

					/* Add Vertices, the other way round */
					for( INT i=0; i<3; i++ )
					{
						FVector uPoint = GKLocalToWorld.TransformFVector( mesh->VertexStream.Vertices( CTriangle->VertexIndices[2-i] ).Position );
						KU2MEPosition( triData->vertex_memory[triData->num_vert+i], uPoint );
					}

					/* Add Normal */
					FPlane Plane = CTriangle->Plane.TransformPlaneByOrtho( GKLocalToWorld );
					Plane /= Plane.Size();
					triData->normal_memory[triData->num_norm][0] = Plane.X;
					triData->normal_memory[triData->num_norm][1] = Plane.Y;
					triData->normal_memory[triData->num_norm][2] = Plane.Z;

					McdUserTriangle *tri = &(triangles[triData->num_tri]);
					tri->normal = &triData->normal_memory[triData->num_norm];
					tri->vertices[0] = &(triData->vertex_memory[triData->num_vert+0]);
					tri->vertices[1] = &(triData->vertex_memory[triData->num_vert+1]);
					tri->flags = (McdTriangleFlags)(kMcdTriangleUseEdge0 | kMcdTriangleUseEdge1 | kMcdTriangleUseEdge2 | kMcdTriangleUseSmallestPenetration);
					tri->triangleData.ptr = NULL;
					tri->vertices[2] = &(triData->vertex_memory[triData->num_vert+2]);

					triData->num_tri += 1;
					triData->num_vert += 3;
					triData->num_norm += 1;
					if( triData->num_tri >= KTRILIST_SIZE-1 )
						return;

					unguard;
				}
				iCNode = CNode->CoplanarIndex;
			}
			unguard;

			if( Node->ChildIndices[0] != INDEX_NONE )
			{
				KAddStaticMeshTriangles( mesh, Node->ChildIndices[0], Sphere, triangles );
				if( triData->num_tri >= KTRILIST_SIZE-1 )
					return;
			}
			iNode = Node->ChildIndices[1];
#else
            McdUserTriangle *tri = &(triData->triangles[t]);
            
            MeReal coffset = (MeReal)t/triData->num_tri;

			MeVector3 normStart, normEnd;

			// Find point on surface of triangle.
			MeVector3Add(normStart, *(tri->vertices[0]), *(tri->vertices[1]));
			MeVector3Add(normStart, normStart, *(tri->vertices[2]));
			MeVector3Scale(normStart, (MeReal)0.333333);

			MeVector3ScaleAndAdd(normEnd, normStart, 1, *(tri->normal));

            KLineDraw(*(tri->vertices[0]), *(tri->vertices[1]), coffset, 0, 1-coffset);
            KLineDraw(*(tri->vertices[1]), *(tri->vertices[2]), coffset, 0, 1-coffset);
            KLineDraw(*(tri->vertices[2]), *(tri->vertices[0]), coffset, 0, 1-coffset);

			KLineDraw(normStart, normEnd, coffset, 0, 1-coffset);
#endif
		}
	}
    unguard;
}

/* Fill in Karma's list with 'relevant' triangles (stock 0x10356850) */
int MEAPI KTriListGenerator(McdModelPair* modelTriListPair,
							McdUserTriangle *triangles,
							MeVector3 pos,
							MeReal radius,
							int maxTriangles)
{
    guard(KTriListGenerator);
#if !U2_RETAIL
	clock(GStats.DWORDStats(GEngineStats.STATS_Karma_TrilistGen));
#endif

    /* Transform sphere from ME scale to Unreal scale */
    FVector fpos = FVector(0, 0, 0);
    KME2UPosition(&fpos, pos);

    FSphere sphere = FSphere(fpos, K_ME2UScale * radius);

	// Get the userdata from the triangle-list geometry, which is the level in question.
	McdModelID m1, m2;
	McdModelPairGetModels(modelTriListPair, &m1, &m2);
	McdGeometryID geom1 = McdModelGetGeometry(m1);
	McdGeometryID geom2 = McdModelGetGeometry(m2);
#if !U2_RETAIL
	McdTriangleList* tlGeom = 0;
#endif

    ULevel* level = 0;
#if !U2_RETAIL
	AActor* actor = 0;
#endif
	if(McdGeometryGetTypeId(geom1) == kMcdGeometryTypeTriangleList)
#if !U2_RETAIL
	{
#endif
		level = (ULevel*)(McdTriangleListGetUserData(geom1));
#if !U2_RETAIL
		actor = (AActor*)KModelGetActor(m2);
		tlGeom = (McdTriangleList*)geom1;
	}
	else if(McdGeometryGetTypeId(geom2) == kMcdGeometryTypeTriangleList)
	{
		level = (ULevel*)(McdTriangleListGetUserData(geom2));
		actor = (AActor*)KModelGetActor(m1);
		tlGeom = (McdTriangleList*)geom2;
	}
    
	check(level && actor && tlGeom);

	KarmaTriListData* triData = 0;
	UKarmaParams* kp = 0;
	if(actor->KParams) 
		kp = Cast<UKarmaParams>(actor->KParams);

	if(kp && kp->KTriList)
	{
		// Now, if this actor already has an associated triangle list, we use that, and dont do the query.
		triData = (KarmaTriListData*)kp->KTriList;
	}
#endif
	else
	{
#if U2_RETAIL
		if(McdGeometryGetTypeId(geom2) != kMcdGeometryTypeTriangleList)
			appErrorf(TEXT("(Karma:) Trilist Generator With No Trilist Geometry."));
		level = (ULevel*)(McdTriangleListGetUserData(geom2));
#else
		triData = &(KGData->TriListData);
		KTriListQuery(level, &sphere, triData);
#endif
	}
#if U2_RETAIL
	if( !level )
		return 0;

	KarmaTriListData* triData = &(KGData->TriListData);
	triData->num_tri = 0;
    triData->num_norm = 0;
    triData->num_vert = 0;

    /* ***** TERRAIN TRIANGLES ***** */
    guard(AddTerrain);
    for( INT z=0; z<64 && KarmaUseTerrain; z++ )
    {
        AZoneInfo* Z = level->GetZoneActor(z);
        if(Z && Z->bTerrainZone)
        {
            for(INT t=0; t<Z->Terrains.Num(); t++)
            {
                ATerrainInfo* tInfo = Z->Terrains(t);
                INT min[2], max[2];

                FVector hPos = sphere.TransformPointBy(tInfo->ToHeightmap);

                MeReal rangeX = fabs((sphere.W)/tInfo->TerrainScale.X);
                MeReal rangeY = fabs((sphere.W)/tInfo->TerrainScale.Y);

                min[0] = MeCLAMP(appFloor(hPos[0] - rangeX), 0, tInfo->HeightmapX-1);
                max[0] = MeCLAMP(appCeil(hPos[0] + rangeX), 0, tInfo->HeightmapX-1);

                min[1] = MeCLAMP(appFloor(hPos[1] - rangeY), 0, tInfo->HeightmapY-1);
                max[1] = MeCLAMP(appCeil(hPos[1] + rangeY), 0, tInfo->HeightmapY-1);

                /* If there are some triangles under this object, add to list. */
                if((max[0] > min[0]) || (max[1] > min[1]))
                {
                    KAddHeightmapTriangles(tInfo, min, max, triangles);
                }
            }
        }
    }
    unguard;
    INT TerrainTris = triData->num_tri;

    /* ***** BSP TRIANGLES: the level's, then the blocking volumes' ***** */
    if( KarmaUseBSP )
        KAddBSPTriangles(level->Model, 0, &sphere, triangles);

    for( INT i=0; i<level->Actors.Num() && KarmaUseBSP && triData->num_tri<KTRILIST_SIZE-1; i++ )
    {
        AActor* Actor = level->Actors(i);
        if( Actor && Actor->IsA(AVolume::StaticClass()) && (Actor->bBlockActors || Actor->bBlockPlayers) )
        {
            GKTriListActor = Actor;
            KAddBSPTriangles(Actor->Brush, 0, &sphere, triangles);
            GKTriListActor = NULL;
        }
    }
    INT BSPTris = triData->num_tri;

    /* ***** STATIC-MESH TRIANGLES ***** */
    if( KarmaUseSM && level->Hash )
    {
        // Query to find all actors we are overlapping.
        FVector bMin = FVector(sphere.X - sphere.W, sphere.Y - sphere.W, sphere.Z - sphere.W);
        FVector bMax = FVector(sphere.X + sphere.W, sphere.Y + sphere.W, sphere.Z + sphere.W);
        FBox box = FBox(bMin, bMax);

        FMemMark Mark(GMem);
        for( FCheckResult* result = level->Hash->ActorRadiusCheck(GMem, sphere, sphere.W, 0);
             result && triData->num_tri<KTRILIST_SIZE-1; result=result->GetNext() )
        {
            AActor* nearActor = result->Actor;
            if( !nearActor
            ||  !nearActor->bBlockNonZeroExtentTraces
            ||  !(nearActor->bBlockActors || nearActor->bBlockPlayers)
            ||  !nearActor->StaticMesh
            ||  nearActor->DrawType != DT_StaticMesh )
                continue;
            UStaticMesh* mesh = nearActor->StaticMesh;

            // A mesh with a simple collision model gives that model's polygons...
            if( mesh->CollisionModel )
            {
                GKTriListActor = nearActor;
                KAddBSPTriangles(mesh->CollisionModel, 0, &sphere, triangles);
                GKTriListActor = NULL;
                continue;
            }

            // ...any other its own triangles.
            if( mesh->CollisionNodes.Num() )
            {
                if( GKDumpStaticMeshes )
                    KDumpStaticMesh( mesh );

                // (The stock code takes the two matrices from the static mesh collision's cache entry for this actor
                // and mesh - its helper 0x104418b0, which UnStaticMeshCollision.cpp keeps to itself here - and
                // unlocks the entry afterwards. They are the actor's.)
                GKWorldToLocal = nearActor->WorldToLocal();
                GKLocalToWorld = nearActor->LocalToWorld();

                // The mesh's sphere against the query's, in the mesh's space.
                FSphere meshSphere( mesh->BoundingBox.GetCenter(), mesh->BoundingBox.GetExtent().Size() );
                FVector localCentre = GKWorldToLocal.TransformFVector( sphere );
                FVector localEdge   = GKWorldToLocal.TransformFVector( sphere + FVector(sphere.W,0,0) );
                FSphere localSphere( localCentre, (localEdge - localCentre).Size() );
                if( KSphereCheck( &meshSphere, &localSphere ) )
                {
                    GKLocalBox = box.TransformBy( GKWorldToLocal );
                    if( mesh->BoundingBox.Intersect( GKLocalBox ) )
                    {
                        GKTriListActor = nearActor;
                        KAddStaticMeshTriangles( mesh, 0, &sphere, triangles );
                        GKTriListActor = NULL;
                    }
                }
            }
        }
        GKDumpStaticMeshes = 0;
        Mark.Pop();
    }

    /* debug drawing: terrain red, BSP green, static meshes blue */
    if(KGData->DebugDrawOpt & KDRAW_Triangles)
    {
        INT AllTris = triData->num_tri;
        for(INT t=0; t<triData->num_tri; t++)
        {
            McdUserTriangle *tri = &(triangles[t]);

            MeReal r, g, b;
            if( t < TerrainTris )
                { r = 0.9f; g = 0; b = 0; }
            else if( t < BSPTris )
                { r = 0; g = 0.9f; b = 0; }
            else
                { r = g = (t < AllTris ? 0.f : 0.9f); b = 0.9f; }

            KLineDraw(*(tri->vertices[0]), *(tri->vertices[1]), r, g, b);
            KLineDraw(*(tri->vertices[1]), *(tri->vertices[2]), r, g, b);
            KLineDraw(*(tri->vertices[2]), *(tri->vertices[0]), r, g, b);
        }
    }
#else
	tlGeom->list = triData->triangles;

	unclock(GStats.DWORDStats(GEngineStats.STATS_Karma_TrilistGen));
#endif

    return triData->num_tri;

    unguard;
}

#endif // WITH_KARMA
