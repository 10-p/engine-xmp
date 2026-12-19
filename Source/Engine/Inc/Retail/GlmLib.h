/*=============================================================================
	Retail/GlmLib.h: what Engine uses of the Golem library (GlmLib.dll,
	Legend's mesh and animation system of the retail Unreal II), import only.

	The library has no source and no headers here. Engine.dll imports 84 names
	from it (functions and the classes Engine derives from: analysis/
	engine-work/d/engine-glm-imports.txt) and otherwise talks to it through
	the virtual tables of its objects. What is declared here:

	- the functions and static members Engine imports by name, with the
	  parameters their exported names give;
	- the interfaces Engine calls through, slot by slot at the offsets the
	  stock Engine.dll uses. GlmLib exports no names for the functions of its
	  abstract classes (REntEntity's table is 38 pure calls), so a slot's name
	  here is ours, chosen from what the caller does with it, and marked
	  (name?) unless a text of the library or an exported implementation
	  gives it. Slots nothing here calls yet are RetailSlotNN.

	The particle systems (ParticleSystems.dll) and the game DLL (U2.dll) use
	the same declarations: vertex evaluation, models, nodes and attachments
	were read from their stock code.

	Natively (not U2_STOCK_ABI) the slots are the Itanium C++ ABI's: a
	virtual destructor fills two slots (complete, then deleting), where
	Visual C++ has one (the deleting destructor). The library's RObject has
	its destructor at slot 2, so every interface below that is an RObject
	in the library (REntNode, REntAttachment, REntMaterial, REntEntity,
	RClass) has one slot more after slot 2 natively.
=============================================================================*/

#ifndef _INC_RETAIL_GLMLIB
#define _INC_RETAIL_GLMLIB

#define GLMLIB_API DLL_IMPORT

namespace GLM
{
	class RClass;
	class REntEntity;
	class IEntAnim;
	class ILibApp;
	class ILogTarget;
	class RGemWorkspaceFolder;

	// The library's unsigned long (Visual C++'s, 32 bits), as Golem's own GlmPlatform.h has it: unsigned int where
	// long is 64 bits.
#if defined(__SIZEOF_LONG__) && __SIZEOF_LONG__ > 4
	typedef unsigned int GlmUnsignedLong;
#else
	typedef unsigned long GlmUnsignedLong;
#endif

	/*-------------------------------------------------------------------------
		Functions Engine.dll imports by name.
	-------------------------------------------------------------------------*/

	enum ELogLevel { LOGLEVEL_0, LOGLEVEL_1, LOGLEVEL_2 };	// (ULegendMesh::StaticInit passes 2)

	GLMLIB_API void LIB_SetApp( ILibApp* App );
	GLMLIB_API void LOG_Init( ELogLevel Level, GlmUnsignedLong Flags );
	GLMLIB_API GlmUnsignedLong LOG_AddTarget( ILogTarget* Target );
	GLMLIB_API void LOG_Logf( char* Format, ... );
	GLMLIB_API void LOG_Shutdown();
	GLMLIB_API void TIME_Init();
	GLMLIB_API void TIME_Shutdown();
	GLMLIB_API bool PLG_Init( const char* Path );
	GLMLIB_API bool PLG_Shutdown();
	GLMLIB_API void GEM_Init();
	GLMLIB_API void GEM_Shutdown();
	GLMLIB_API void ENT_Init();
	GLMLIB_API void ENT_Shutdown();
#if !U2_STOCK_ABI
	// (Natively only: the generator Golem draws its random numbers from, the engine's, as the stock engine and Golem
	// shared MSVCR70's rand; Source/GlmLib/Inc/GlmCore.h. ULegendMesh::StaticInit hands it appRand.)
	GLMLIB_API void LIB_SetRandom( int (*Rand)() );
	#define GLM_SET_ENGINE_RANDOM() GLM::LIB_SetRandom( appRand )
#else
	#define GLM_SET_ENGINE_RANDOM()
#endif
	// (ULegendMesh::StaticBuildPackages, stock 0x103abff0: the texture files of a folder, the name of one without
	// its path and extension, and a text formatted from the arguments that follow Fmt where it lies.)
	class CDatString;
	template<class T> class TDatArray;
	GLMLIB_API bool DISK_FindFiles( const char* Pattern, TDatArray<CDatString>& Files, bool Folders, bool Recursive );
	GLMLIB_API char* STR_FileRoot( const char* Name, bool bUnknown );
	GLMLIB_API char* STR_Va( char*& Fmt, char* Buffer );

	/*-------------------------------------------------------------------------
		Vectors, frames, vertex evaluation, models, nodes and attachments: the
		part the particle systems and the game DLL use (read from the stock
		ParticleSystems.dll and U2.dll; it was Source/ParticleSystems/Inc/
		ParticleLegendMesh.h, where the reasons for each name are).
	-------------------------------------------------------------------------*/

	// A vector, a rotation and a frame of the Golem library (its axes: see GolemToUnreal).
	struct VVec3
	{
		FLOAT x, y, z;
		VVec3() {}
		VVec3( FLOAT InX, FLOAT InY, FLOAT InZ ) : x(InX), y(InY), z(InZ) {}
	};
	struct VMat3
	{
		VVec3 R0, R1, R2;	// rows
	};
	class VBox3;	// (only named by the node functions Engine imports; nothing here reads one)
	class VCoords3	// (a class, as the names GlmLib.dll exports say: ...ABVVCoords3@2@...)
	{
	public:
		VMat3 r;	// rotation
		VVec3 t;	// translation
		VVec3 s;	// scale
		VCoords3()
		{
			r.R0=VVec3(1,0,0); r.R1=VVec3(0,1,0); r.R2=VVec3(0,0,1);
			t=VVec3(0,0,0);
			s=VVec3(1,1,1);
		}
	};
	// V, given in the frame C, in the frame that holds C.
	inline VVec3 operator<<( const VVec3& V, const VCoords3& C )
	{
		FLOAT X=V.x*C.s.x, Y=V.y*C.s.y, Z=V.z*C.s.z;
		return VVec3
		(	X*C.r.R0.x + Y*C.r.R1.x + Z*C.r.R2.x + C.t.x
		,	X*C.r.R0.y + Y*C.r.R1.y + Z*C.r.R2.y + C.t.y
		,	X*C.r.R0.z + Y*C.r.R1.z + Z*C.r.R2.z + C.t.z
		);
	}
	// The frame A, given in the frame C, in the frame that holds C.
	inline VCoords3 operator<<( const VCoords3& A, const VCoords3& C )
	{
		VCoords3 R;
		#define GLM_ROW(Row) \
			R.r.Row.x = A.r.Row.x*C.r.R0.x + A.r.Row.y*C.r.R1.x + A.r.Row.z*C.r.R2.x; \
			R.r.Row.y = A.r.Row.x*C.r.R0.y + A.r.Row.y*C.r.R1.y + A.r.Row.z*C.r.R2.y; \
			R.r.Row.z = A.r.Row.x*C.r.R0.z + A.r.Row.y*C.r.R1.z + A.r.Row.z*C.r.R2.z;
		GLM_ROW(R0) GLM_ROW(R1) GLM_ROW(R2)
		#undef GLM_ROW
		R.t = A.t << C;
		R.s = VVec3( A.s.x*C.s.x, A.s.y*C.s.y, A.s.z*C.s.z );
		return R;
	}
	// The frame A, given in the frame that holds C, in the frame C: the other way round. (Written from the stock
	// Engine.dll's ULegendMeshInstance::Render, which has it inline for an A of no rotation, translation or scale:
	// the rows on C's rows, the translation less C's on C's rows over C's scale, the scale over C's.)
	inline VCoords3 operator>>( const VCoords3& A, const VCoords3& C )
	{
		VCoords3 R;
		#define GLM_ROW(Row) \
			R.r.Row.x = A.r.Row.x*C.r.R0.x + A.r.Row.y*C.r.R0.y + A.r.Row.z*C.r.R0.z; \
			R.r.Row.y = A.r.Row.x*C.r.R1.x + A.r.Row.y*C.r.R1.y + A.r.Row.z*C.r.R1.z; \
			R.r.Row.z = A.r.Row.x*C.r.R2.x + A.r.Row.y*C.r.R2.y + A.r.Row.z*C.r.R2.z;
		GLM_ROW(R0) GLM_ROW(R1) GLM_ROW(R2)
		#undef GLM_ROW
		FLOAT X=A.t.x-C.t.x, Y=A.t.y-C.t.y, Z=A.t.z-C.t.z;
		R.t = VVec3
		(	(X*C.r.R0.x + Y*C.r.R0.y + Z*C.r.R0.z) / C.s.x
		,	(X*C.r.R1.x + Y*C.r.R1.y + Z*C.r.R1.z) / C.s.y
		,	(X*C.r.R2.x + Y*C.r.R2.y + Z*C.r.R2.z) / C.s.z
		);
		R.s = VVec3( A.s.x/C.s.x, A.s.y/C.s.y, A.s.z/C.s.z );
		return R;
	}

	// What an entity is asked to work out for its vertices (REntEntity::EntityVertexEval): a buffer for each
	// kind of vertex data, filled where its flags say so.
	enum { ENTVEBF_Evaluate = 1 };
	struct CEntVertexEvalBuffer
	{
		DWORD	mFlags;
		void*	mData;
		void*	mData2;		// (name?) the third argument of Init: the particle systems pass NULL
		DWORD	mFirst;
		DWORD	mCount;
		DWORD	mUnknown;
		void Init( DWORD InFlags, void* InData, void* InData2, DWORD InFirst, DWORD InCount )
		{
			mFlags=InFlags; mData=InData; mData2=InData2; mFirst=InFirst; mCount=InCount; mUnknown=0;
		}
	};
	struct CEntVertexEval
	{
		CEntVertexEvalBuffer	mPoints;
		// (Engine's ULegendMeshInstance::RefreshVertexCache fills the points, the normals and the texture
		// coordinates of stage 0, each buffer's mUnknown with the model level's evaluation style of that kind
		// (0 for the coordinates); it sets bit 0 of mUnknown[0] and keeps mUnknown[1] from one evaluation of an
		// entity to the next.)
		CEntVertexEvalBuffer	mNormals;
		CEntVertexEvalBuffer	mUnknownBuffers[2];
		CEntVertexEvalBuffer	mTexUVs[8];
		DWORD					mUnknown[2];
		CEntVertexEval() { appMemzero( this, sizeof(*this) ); }
	};

	// A model's vertex (which point it is at) and triangle.
	struct SEntModelVertex
	{
		_WORD	mPointIndex;
		_WORD	mNormalIndex;	// (Engine's RefreshVertexCache reads the normal by it)
		_WORD	mUnknown[2];
	};
	struct SEntModelTrisTri
	{
		_WORD	mUnknown;
		_WORD	mVerts[3];
	};

	class IEntModelTris
	{
	public:
		virtual DWORD TrisGetTriangleCount()=0;	// slot 0 (+0x0)
		virtual SEntModelTrisTri* TrisGetTriangles()=0;	// slot 1 (+0x4)
	};
	// The primitives of a level of detail: what the render device draws (names: RGemTrianglesData::CTriLevel's
	// exported functions, stock GlmLib.dll table 0x1021f490).
	class IEntModelPrims
	{
	public:
		virtual DWORD PrimsGetBatchCount()=0;						// slot 0 (+0x0)
		virtual struct SEntModelPrimsBatch* PrimsGetBatches()=0;		// slot 1 (+0x4)
		virtual DWORD PrimsGetCommandCount()=0;						// slot 2 (+0x8)
		virtual struct SEntModelPrimsCommand* PrimsGetCommands()=0;	// slot 3 (+0xc)
		virtual DWORD PrimsGetIndexCount()=0;						// slot 4 (+0x10)
		virtual _WORD* PrimsGetIndices()=0;							// slot 5 (+0x14)
	};
	// (Names: RGemTrianglesData::CTriLevel's exported functions, stock GlmLib.dll table 0x1021f4b0.)
	class IEntModelLevel
	{
	public:
		virtual DWORD LevelGetIndex()=0;				// slot 0 (+0x0)
		virtual FLOAT LevelGetDetail()=0;				// slot 1 (+0x4)
		virtual DWORD LevelGetVertexCount()=0;			// slot 2 (+0x8)
		virtual DWORD LevelGetPointCount()=0;			// slot 3 (+0xc)
		virtual DWORD LevelGetNormalCount()=0;			// slot 4 (+0x10)
		virtual DWORD LevelGetPointEvalStyle()=0;		// slot 5 (+0x14)
		virtual DWORD LevelGetNormalEvalStyle()=0;		// slot 6 (+0x18)
		virtual IEntModelTris* LevelGetTris()=0;	// slot 7 (+0x1c)
		virtual IEntModelPrims* LevelGetPrims()=0;		// slot 8 (+0x20)
		virtual class IEntModelLinks* LevelGetLinks()=0;	// slot 9 (+0x24)
	};
	// (Names: RGemModel's exported functions, stock GlmLib.dll table 0x1021f5a8.)
	class IEntModel
	{
	public:
		virtual DWORD ModelGetVertexCount()=0;			// slot 0 (+0x0)
		virtual SEntModelVertex* ModelGetVertices()=0;	// slot 1 (+0x4)
		virtual DWORD ModelGetTextureStageCount()=0;	// slot 2 (+0x8)
		virtual _WORD* ModelGetVertexUVs( DWORD Stage )=0;	// slot 3 (+0xc): for each vertex the index of its texture coordinates
		virtual DWORD ModelGetLevelCount()=0;			// slot 4 (+0x10)
		virtual IEntModelLevel* ModelGetLevel( DWORD Index )=0;	// slot 5 (+0x14)
		virtual IEntModelLevel* ModelGetLevelForDetail( FLOAT Detail )=0;	// slot 6 (+0x18)
		virtual class IEntModelSkin* ModelGetSkin()=0;	// slot 7 (+0x1c)
	};

	// A node of an entity (a bone). It is an item of a tree (TDatTreeItem<REntNode>, at +0x14): the stock DLL
	// imports the four Tree functions below from GlmLib.dll; they are written out here, from GlmLib's code,
	// so this package links without an import library of GlmLib.
	class REntNode;
	struct TDatTreeLink
	{
		TDatTreeLink*	mPrev;
		TDatTreeLink*	mNext;
		REntNode*		mOwner;
	};
	class REntNode
	{
	public:
		virtual void REntNode_Slot0()=0;
		virtual void REntNode_Slot1()=0;
		virtual void REntNode_Slot2()=0;
#if !U2_STOCK_ABI
		virtual void REntNode_Slot2b()=0;	// (Itanium ABI: the destructor's second slot)
#endif
		virtual void REntNode_Slot3()=0;
		// (Slots 4 to 16 are named by RGemBoneHierarchyNode's exported functions, stock table 0x1021f4d8.)
		virtual bool NodeSetEntity( class REntEntity* Entity )=0;	// slot 4 (+0x10)
		virtual class REntEntity* NodeGetEntity()=0;	// slot 5 (+0x14)
		virtual bool NodeSetIndex( GlmUnsignedLong Index )=0;	// slot 6 (+0x18)
		virtual DWORD NodeGetIndex()=0;	// slot 7 (+0x1c)
		virtual bool NodeSetName( const char* Name )=0;	// slot 8 (+0x20)
		virtual const char* NodeGetName()=0;	// slot 9 (+0x24) (U2.dll's weapon asks its hand node's name)
		virtual bool NodeSetCoords( const VCoords3& Coords, bool bUnknown )=0;	// slot 10 (+0x28)
		virtual VCoords3 NodeGetCoords( bool bUnknown )=0;	// slot 11 (+0x2c) (Engine: true for the frame in the entity, false for the node's own)
		virtual bool NodeSetBoundingBox( const VBox3& Box )=0;	// slot 12 (+0x30)
		virtual VBox3 NodeGetBoundingBox()=0;	// slot 13 (+0x34)
		virtual bool NodeSetBlend( FLOAT Blend )=0;	// slot 14 (+0x38)
		virtual FLOAT NodeGetBlend()=0;	// slot 15 (+0x3c)
		virtual REntNode* NodeClone()=0;	// slot 16 (+0x40)
		void*			mUnknown[4];	// (RObject's list of references to it: four pointers)
		// TDatTreeItem<REntNode>:
		TDatTreeLink	mParentLink;	// (name?) this node in the list of its parent's children
		REntNode*		mParent;
		TDatTreeLink	mChildren;		// the list of children: a ring through this
		REntNode* TreeGetParent()
		{
			return mParent;
		}
		bool TreeHasChildren()
		{
			return mChildren.mNext != &mChildren;
		}
		DWORD TreeGetChildCount()
		{
			DWORD Count=0;
			for( TDatTreeLink* Link=mChildren.mNext; Link!=&mChildren; Link=Link->mNext )
				Count++;
			return Count;
		}
		REntNode* TreeGetChild( DWORD Index )
		{
			TDatTreeLink* Link=mChildren.mNext;
			for( ; Link!=&mChildren && Index; Index-- )
				Link = Link->mNext;
			return Link!=&mChildren ? Link->mOwner : NULL;
		}
	};

	// The tree item of a node (REntNode + 0x14) as a class of the library: ULegendMeshInstance::Render gives a node it
	// makes no parent with this import.
	template<class T> class TDatTreeItem
	{
	public:
		GLMLIB_API void TreeSetParent( T* Parent, bool bUnknown );
	};

	// Something attached to an entity at one of its nodes (a weapon in a hand).
	class REntEntity;
	class REntAttachment
	{
	public:
		virtual void REntAttachment_Slot0()=0;
		virtual void REntAttachment_Slot1()=0;
		virtual void REntAttachment_Slot2()=0;
#if !U2_STOCK_ABI
		virtual void REntAttachment_Slot2b()=0;	// (Itanium ABI: the destructor's second slot)
#endif
		virtual void REntAttachment_Slot3()=0;
		virtual void REntAttachment_Slot4()=0;
		virtual void REntAttachment_Slot5()=0;
		virtual void REntAttachment_Slot6()=0;
		virtual void REntAttachment_Slot7()=0;
		virtual void REntAttachment_Slot8()=0;
		virtual void REntAttachment_Slot9()=0;
		virtual void REntAttachment_Slot10()=0;
		virtual REntNode* AttachmentGetNode()=0;		// (name?) the node it is attached at, or NULL	// slot 11 (+0x2c)
		virtual void REntAttachment_Slot12()=0;
		virtual REntEntity* AttachmentGetEntity()=0;	// (name?) the attached entity	// slot 13 (+0x34)
		// (Slots 14 to 16 as the library's entity attachment has them, stock GlmLib.dll table 0x10222850: it has one
		// frame, takes index 0 only and gives the identity for any other; Engine's Render draws an attachment once
		// for each frame.)
		virtual DWORD AttachmentGetCoordsCount()=0;	// (name?) its number of frames	// slot 14 (+0x38)
		virtual void REntAttachment_Slot15()=0;	// (sets the frame of an index: `ret 8`)
		virtual VCoords3 AttachmentGetCoords( DWORD Index )=0;	// (name?) its frame at that node	// slot 16 (+0x40)
		virtual void REntAttachment_Slot17()=0;
		virtual DWORD AttachmentGetFlags()=0;	// (name?) bit 0: it has a saved state of its own	// slot 18 (+0x48)
		virtual void REntAttachment_Slot19()=0;
		virtual void REntAttachment_Slot20()=0;
		virtual void REntAttachment_Slot21()=0;
		virtual void REntAttachment_Slot22()=0;
		virtual VCoords3 AttachmentModifiersUpdateCoords( const VCoords3& Coords )=0;	// slot 23 (+0x5c)
	};

	/*-------------------------------------------------------------------------
		Interfaces, by the slots the stock Engine.dll calls.
	-------------------------------------------------------------------------*/

	// The properties of an animation (IEntAnim::AnimGetProps): values by name and index.
	// "NotifyCount", "NotifyTime", "AnimGroupName", "AnimBaseName", "AnimSlotName", "AnimVersion",
	// "AnimWeaponExt", "AnimPostureExt" are the names ULegendMeshInstance asks for.
	class RObject;
	class IEntProps	// (name?)
	{
	public:
		virtual void RetailSlot00()=0;
		virtual void RetailSlot04()=0;
		virtual void RetailSlot08()=0;
		virtual void RetailSlot0c()=0;
		// +0x10 (name?): a handle of the Index-th value of that name. The stock callers push the default of the
		// Get call that takes the handle before they call this one, which makes it look like a third argument.
		virtual DWORD PropFind( const char* Name, INT Index )=0;
		virtual void RetailSlot14()=0;
		virtual void RetailSlot18()=0;
		virtual void RetailSlot1c()=0;
		virtual void RetailSlot20()=0;
		virtual void RetailSlot24()=0;
		virtual void RetailSlot28()=0;
		virtual void RetailSlot2c()=0;
		virtual void RetailSlot30()=0;
		virtual void RetailSlot34()=0;
		virtual void RetailSlot38()=0;
		virtual void RetailSlot3c()=0;
		virtual INT PropGetInt( DWORD Handle, INT Default )=0;					// +0x40 (name?)
		virtual void RetailSlot44()=0;
		virtual FLOAT PropGetFloat( DWORD Handle, FLOAT Default )=0;				// +0x48 (name?)
		virtual void RetailSlot4c()=0;
		virtual const char* PropGetString( DWORD Handle, const char* Default )=0;	// +0x50 (name?)
		virtual void RetailSlot54()=0;
		virtual RObject* PropGetObject( DWORD Handle, RObject* Default )=0;		// +0x58 (name?) e.g. "Model", "AttachBlueprint"
	};

	// An animation of an entity: what UMeshInstance's HMeshAnim is for a Golem mesh.
	class IEntAnim	// (name?)
	{
	public:
		virtual const char* AnimGetName()=0;		// +0x00 (name?)
		virtual FLOAT AnimGetFrameCount()=0;		// +0x04 (name?)
		virtual FLOAT AnimGetRate()=0;				// +0x08 (name?)
		// +0x0c: what runs the animation on an entity. (The library's own names of this class's functions are
		// RGemScriptsData::CScript's exports: EntScriptGetName, EntScriptGetFrameCount, EntScriptGetFrameRate,
		// EntScriptSpawnProcess, EntScriptGetAttributes, EntScriptGetGroup; the class is IEntScript there.)
		virtual class IEntScriptProcess* EntScriptSpawnProcess( REntEntity* Entity )=0;
		virtual IEntProps* AnimGetProps()=0;		// +0x10 (name?) the table itself: stock 0x1039a8e1 calls slot 0x10 and uses the result as the object
	};

	// An animation running on an entity (IEntScript::EntScriptSpawnProcess makes it; the entity keeps two for each
	// channel, the current one and the one it blends out of). The class's name is an exported one; its functions
	// have none: the names are ours (name?), the slots and parameters are those of the library's only class of
	// it (stock GlmLib.dll table 0x102258c0, parameters from each function's `ret N`).
	class IEntScriptProcess
	{
	public:
		virtual void ProcessDestroy()=0;									// +0x00 (deletes it)
		virtual IEntAnim* ProcessGetScript()=0;								// +0x04
		virtual REntEntity* ProcessGetEntity()=0;							// +0x08
		virtual DWORD ProcessGetThreadCount()=0;							// +0x0c
		virtual void* ProcessGetThread( DWORD Index )=0;					// +0x10
		virtual void ProcessSetFrame( FLOAT Frame )=0;						// +0x14 (in frames of the script)
		virtual FLOAT ProcessGetFrame()=0;									// +0x18
		virtual void ProcessSetBlend( FLOAT Blend )=0;						// +0x1c (kept within 0 and 1)
		virtual FLOAT ProcessGetBlend()=0;									// +0x20
		virtual void ProcessSetBlendTime( FLOAT Seconds )=0;				// +0x24
		virtual FLOAT ProcessGetBlendTime()=0;								// +0x28
		virtual void ProcessSetFlags( DWORD Flags )=0;						// +0x2c
		virtual DWORD ProcessGetFlags()=0;									// +0x30
		virtual void RetailSlot34()=0;
		virtual void ProcessAddNotify( FLOAT Time, const char* Text )=0;	// +0x38
		virtual DWORD ProcessGetNotifyCount()=0;							// +0x3c
		virtual FLOAT ProcessGetNotifyTime( DWORD Index )=0;				// +0x40
		virtual const char* ProcessGetNotifyText( DWORD Index )=0;			// +0x44
		virtual bool ProcessUpdate()=0;										// +0x48 (runs its threads at the frame set)
	};

	// The agent of an entity: the character's channels (each runs one bound action), inputs (named values the
	// game sets) and actions. Slots as ULegendMeshInstance's Agent* functions call them; all names are ours
	// (name?) except AgentExecuteImmediateAction, which a text of the library gives.
	class IEntAgent;
	class IEntAgentAction
	{
	public:
		virtual const char* ActionGetName()=0;						// +0x00
		virtual FLOAT ActionCall( IEntAgent* Agent )=0;				// +0x04
	};
	class IEntAgentChannel
	{
	public:
		// (Stock GlmLib.dll table 0x1022202c: 15 slots; parameters from each function's `ret N`.)
		virtual DWORD ChannelGetIndex()=0;							// +0x00
		virtual const char* ChannelGetName()=0;						// +0x04
		virtual const char* ChannelGetScriptName()=0;				// +0x08
		virtual FLOAT ChannelGetScriptRate()=0;						// +0x0c the rate the channel's script is played at
		virtual FLOAT ChannelGetScriptBlendTime()=0;				// +0x10 the time it blends in over
		virtual DWORD ChannelGetFlags()=0;							// +0x14 bit 0: loop; 1: play again; 3 to 6: flags of the process
		virtual IEntAgentChannel* ChannelGetSyncChannel()=0;		// +0x18 the channel this one starts in step with, or NULL
		virtual FLOAT ChannelGetStartFraction()=0;					// +0x1c where in the script it starts (0 to 1)
		virtual DWORD ChannelGetNotifyCount()=0;					// +0x20
		virtual FLOAT ChannelGetNotifyTime( DWORD Index )=0;		// +0x24
		virtual const char* ChannelGetNotifyText( DWORD Index )=0;	// +0x28
		virtual FLOAT ChannelGetBoundTime()=0;						// +0x2c
		virtual IEntAgentAction* ChannelGetBoundAction()=0;			// +0x30
		virtual DWORD ChannelGetBoundLevel()=0;						// +0x34
		virtual bool ChannelReset()=0;								// +0x38
	};
	class IEntAgentInput
	{
	public:
		virtual void RetailSlot00()=0;
		virtual const char* InputGetName()=0;						// +0x04
		virtual DWORD InputGetValueCount()=0;						// +0x08
		virtual const char* InputGetValueName( DWORD Index )=0;		// +0x0c
		virtual bool InputSetCurValue( const char* Value )=0;		// +0x10
		virtual const char* InputGetCurValue()=0;					// +0x14
		virtual bool InputSetFlags( DWORD Flags )=0;				// +0x18 (bit 0: locked)
		virtual DWORD InputGetFlags()=0;							// +0x1c
	};
	class IEntAgent
	{
	public:
		virtual void RetailSlot00()=0;
		virtual void RetailSlot04()=0;
		virtual void RetailSlot08()=0;
		virtual bool AgentUpdate( FLOAT DeltaSeconds )=0;			// +0x0c (ULegendMeshInstance::UpdateAnimation; `ret 4`)
		virtual void RetailSlot10()=0;
		virtual DWORD AgentGetChannelCount()=0;						// +0x14
		virtual IEntAgentChannel* AgentGetChannel( DWORD Index )=0;	// +0x18
		virtual void RetailSlot1c()=0;
		virtual DWORD AgentGetInputCount()=0;						// +0x20
		virtual IEntAgentInput* AgentGetInput( DWORD Index )=0;		// +0x24
		virtual IEntAgentInput* AgentGetInputNamed( const char* Name )=0;	// +0x28
		virtual DWORD AgentGetActionCount()=0;						// +0x2c
		virtual IEntAgentAction* AgentGetAction( DWORD Index )=0;	// +0x30
		virtual IEntAgentAction* AgentGetActionNamed( const char* Name )=0;	// +0x34
		virtual FLOAT AgentExecuteImmediateAction( const char* Text )=0;	// +0x38
	};

	// What an entity keeps of a property given to it by name (REntEntity::EntityGetProperty): 0x28 bytes, stock
	// GlmLib.dll table 0x10222840 (destructor, name, object). Names ours (name?).
	class REntPropertyObject;
	class IEntProperty
	{
	public:
		virtual bool PropertyDestroy()=0;							// +0x00 (stock GlmLib.dll 0x100bea60, `ret 0`: deletes the object too unless it was given as kept)
		virtual const char* PropertyGetName()=0;					// +0x04
		virtual REntPropertyObject* PropertyGetObject()=0;			// +0x08
	};

	// A stage of a material (REntMaterial::MaterialGetStage: 0x18-byte items of the material's data). Only the slots
	// Engine calls; names ours (name?).
	class IEntMaterialStage
	{
	public:
		virtual void RetailSlot00()=0;
		virtual const char* StageGetTextureName()=0;				// +0x04 (ULegendMeshInstance::GetTexture resolves it)
		virtual void RetailSlot08()=0;
		virtual DWORD StageGetFlags()=0;							// +0x0c bit 0: the stage is off (the material editor's "StageDisabled"?)
		// (The render device's: stock D3DDrv.dll DrawGolemMesh 0x100141a0. Names as Source/GlmLib/Inc/GlmGemNode.h.)
		virtual void RetailSlot10()=0;
		virtual DWORD StageGetColorOp()=0;							// +0x14 operation and arguments (D3DDRV-GOLEM.md section 4)
		virtual void RetailSlot18()=0;
		virtual DWORD StageGetAlphaOp()=0;							// +0x1c
		virtual void RetailSlot20()=0;
		virtual bool StageGetTexCoordSrc( BYTE* Index, BYTE* AutoGen )=0;	// +0x24
	};
	enum EEntMaterialBlend : int;	// (as Source/GlmLib/Inc/GlmGemNode.h: 0 zero, 1 one, 2 source colour ... 0x8000 "one minus")
	enum EEntMaterialColor : int;	// (0 diffuse, 1 specular, 2 ambient, 3 emissive, 4 constant)
	// A material of an entity or model. The functions are named by RGemMaterialsMat's exported ones (stock GlmLib.dll
	// table 0x1021fb48); only the slots Engine and the render device call are declared with their parameters.
	class REntMaterial
	{
	public:
		virtual void RetailSlot00()=0;	virtual void RetailSlot04()=0;	virtual void RetailSlot08()=0;
#if !U2_STOCK_ABI
		virtual void RetailSlot08b()=0;	// (Itanium ABI: the destructor's second slot)
#endif
		virtual void RetailSlot0c()=0;
		virtual void RetailSlot10()=0;	virtual void RetailSlot14()=0;	virtual void RetailSlot18()=0;	virtual void RetailSlot1c()=0;
		virtual void RetailSlot20()=0;	virtual void RetailSlot24()=0;	virtual void RetailSlot28()=0;
		virtual DWORD MaterialGetBlendMode()=0;	// +0x2c (name?) 4: AActor::RequiresSorting (stock 0x10369250) sorts the actor (GlmGemNode.h: MaterialGetFlags)
		virtual void RetailSlot30()=0;
		virtual BYTE MaterialGetPriority()=0;							// +0x34 (the render device's pass)
		virtual void RetailSlot38()=0;
		virtual EEntMaterialBlend MaterialGetSrcBlend()=0;				// +0x3c
		virtual EEntMaterialBlend MaterialGetDstBlend()=0;				// +0x40
		virtual void RetailSlot44()=0;
		virtual DWORD MaterialGetColor( EEntMaterialColor Which )=0;	// +0x48
		virtual void RetailSlot4c()=0;
		virtual void RetailSlot50()=0;	virtual void RetailSlot54()=0;	virtual void RetailSlot58()=0;
		virtual DWORD MaterialGetStageCount()=0;					// +0x5c
		virtual IEntMaterialStage* MaterialGetStage( DWORD Index )=0;	// +0x60 (NULL past stage 7)
	};

	// An entity: an instance of a Golem model with its nodes, animations and agent. REntEntity's table in
	// GlmLib.dll is RObject's four functions (slot 2 the deleting destructor, slot 3 GetClass) and 38 pure ones,
	// which have no exported names: the names here are from the retail code XMP's particle source keeps in
	// comments (EntityGetModel, EntityGetOriginCoords, EntityGetNodeCount, EntityGetNode, EntityGetPointCount,
	// EntityVertexEval) or ours, marked (name?).
	class REntEntity
	{
	public:
		virtual void RetailSlot00()=0;
		virtual void RetailSlot04()=0;
#if !U2_STOCK_ABI
		// (Itanium ABI: the destructor's two slots, complete and deleting, neither with an argument.)
		virtual void CompleteDestructor()=0;
		virtual void DeletingDestructor()=0;	// ULegendMeshInstance::SetEntity deletes the old entity (GLM_DELETE_ENTITY)
#define GLM_DELETE_ENTITY(E) (E)->DeletingDestructor()
#else
		virtual void* DeletingDestructor( DWORD Flags )=0;	// +0x08: ULegendMeshInstance::SetEntity deletes the old entity with (1)
#define GLM_DELETE_ENTITY(E) (E)->DeletingDestructor( 1 )
#endif
		virtual RClass* GetClass()=0;						// +0x0c (exported name)
		virtual void EntitySetOwner( void* Owner )=0;		// +0x10 (name?) ULegendMeshInstance::GetEntity gives the instance
		virtual void* EntityGetOwner()=0;					// +0x14 (name?) the ULegendMeshInstance, for Engine's entities
		virtual IEntModel* EntityGetModel()=0;				// +0x18
		virtual IEntAgent* EntityGetAgent()=0;				// +0x1c (name?) NULL when the entity has none
		virtual VCoords3 EntityGetOriginCoords()=0;			// +0x20
		virtual bool EntitySetOriginCoords( const VCoords3& Coords )=0;	// +0x24 (name?)
		virtual INT EntityGetAnimCount()=0;							// +0x28 (name?)
		virtual IEntAnim* EntityGetAnimIndexed( INT Index )=0;		// +0x2c (name?)
		virtual IEntAnim* EntityGetAnimNamed( const char* Name )=0;	// +0x30 (name?)
		// The script processes of the entity's channels: for each channel the current one (bOld false) and the
		// one being blended out (bOld true). Names ours (name?); parameters from RGemEntity's functions (stock
		// GlmLib.dll 0x100bfb50, 0x100c2640 `ret 0xc`, 0x100c2980 `ret 8`, which read the last one as a byte).
		virtual DWORD EntityGetChannelCount()=0;								// +0x34
		virtual bool EntitySetChannelProcess( DWORD Channel, class IEntScriptProcess* Process, bool bOld )=0;	// +0x38
		virtual class IEntScriptProcess* EntityGetChannelProcess( DWORD Channel, bool bOld )=0;	// +0x3c
		virtual void RetailSlot40()=0;
		virtual void RetailSlot44()=0;
		virtual void RetailSlot48()=0;
		virtual DWORD EntityGetNodeCount()=0;									// +0x4c
		virtual bool EntitySetNode( DWORD Index, REntNode* Node )=0;			// +0x50 (name?) puts a node at an index (the entity grows; stock GlmLib.dll 0x100c2a70, `ret 8`)
		virtual REntNode* EntityGetNode( DWORD Index, bool bDefinition )=0;		// +0x54
		virtual REntNode* EntityGetNodeNamed( const char* Name, bool bDefinition )=0;	// +0x58 (name?)
		// (+0x5c, +0x60, +0x84: stock GlmLib.dll RGemEntity 0x100bfba0, 0x100c2da0 `ret 8`, 0x100c31e0, which is the
		// model's GemModelGetTexUVCount.)
		virtual DWORD EntityGetMaterialCount()=0;								// +0x5c (name?)
		virtual class REntMaterial* EntityGetMaterial( DWORD Index, bool bModel )=0;	// +0x60 (name?) its own material, or with bModel the model's (GemModelGetMaterial)
		virtual DWORD EntityGetAttachmentCount()=0;							// +0x64 (name?)
		virtual void RetailSlot68()=0;
		virtual REntAttachment* EntityGetAttachmentIndexed( DWORD Index )=0;	// +0x6c (name?)
		virtual REntAttachment* EntityGetAttachment( const char* Name )=0;		// +0x70 (name?)
		virtual DWORD EntityGetPointCount()=0;									// +0x74
		virtual void RetailSlot78()=0;
		virtual void RetailSlot7c()=0;
		virtual void RetailSlot80()=0;
		virtual DWORD EntityGetTexUVCount( DWORD Stage )=0;						// +0x84 (name?) the texture coordinates of a stage
		virtual bool EntityVertexEval( CEntVertexEval& Eval )=0;				// +0x88
		virtual IEntProps* EntityGetProps()=0;									// +0x8c (name?) the entity's values by name: "Model", "Material", "AttachBlueprint"...
		virtual bool EntitySetProperty( const char* Name, class REntPropertyObject* Object, DWORD RetailUnknown )=0;	// +0x90 (name?) "MaterialInfo", "KarmaSetup", "KarmaImpulse", "VertexCacheItem"
		virtual class IEntProperty* EntityGetProperty( const char* Name )=0;	// +0x94 (name?) what EntitySetProperty gave, or NULL (stock GlmLib.dll 0x100bfbc0)
		virtual bool EntitySetFlags( DWORD Flags )=0;							// +0x98 (name?) (stock 0x100bf9e0: stores them, returns 1)
		virtual DWORD EntityGetFlags()=0;										// +0x9c (name?) bit 0: not drawn (Render)
		virtual bool EntityLoadState( class IFileRead* File )=0;				// +0xa0 (name?) from the memory file ULegendMeshInstance::SerializeState keeps (`ret 4`)
		virtual bool EntitySaveState( class IFileWrite* File )=0;				// +0xa4 (name?) (`ret 4`)
	};

	/*-------------------------------------------------------------------------
		The library's objects that Engine derives from or makes itself. Their
		functions are imported one by one (the names GlmLib.dll exports and the
		stock Engine.dll imports), not class by class: the first two functions
		of RObject's table are inline in the library's headers (the stock
		Engine.dll has its own copies, 0x103a11d0 and an empty one).
		Tables: analysis/glmlib/CLASSES.md.
	-------------------------------------------------------------------------*/

	// The library's allocator (MEM_GetAlloc): slots as the stock Engine.dll calls them.
	class IMemAlloc
	{
	public:
		virtual void* MemAlloc( DWORD Size )=0;					// +0x00
		virtual void* MemRealloc( void* Ptr, DWORD Size )=0;	// +0x04
		virtual void MemFree( void* Ptr )=0;					// +0x08
	};
	GLMLIB_API IMemAlloc* MEM_GetAlloc();

	// The library's files. A file that reads and writes is two interfaces over one shared base (the stock
	// Engine.dll reaches the base through the table of offsets at +4 of the object, as a virtual base is
	// reached). The class names are exported ones (MEM_CreateMemoryFile, DISK_OpenFileRead); the functions have
	// no names: ours (name?), slots and parameters from the memory file's tables (stock GlmLib.dll 0x1021a660
	// for the base, 0x1021a684 reading, 0x1021a680 writing).
	class IFile
	{
	public:
		virtual bool FileClose()=0;								// +0x00 (deletes the file object)
		virtual bool RetailSlot04()=0;
		virtual bool FileSeek( DWORD Position )=0;				// +0x08
		virtual bool RetailSlot0c()=0;
		virtual bool RetailSlot10()=0;
		virtual DWORD FileTell()=0;								// +0x14
		virtual DWORD FileGetSize()=0;							// +0x18
		virtual void* FileGetData()=0;							// +0x1c (a memory file's bytes, NULL when empty)
	};
	class IFileRead : public virtual IFile
	{
	public:
		virtual bool FileRead( void* Buffer, DWORD Size )=0;	// +0x00
	};
	class IFileWrite : public virtual IFile
	{
	public:
		virtual bool FileWrite( void* Buffer, DWORD Size )=0;	// +0x00
	};
	class IFileReadWrite : public IFileRead, public IFileWrite
	{
	};
	// (With no memory given: an empty file that grows as it is written.)
	GLMLIB_API IFileReadWrite* MEM_CreateMemoryFile( void* Memory, GlmUnsignedLong Size );

	// The application the library runs in (LIB_SetApp). The slots are what the library's LIB_GetAppName,
	// LIB_GetAppVersion, LIB_Quit, LIB_Errorf, LIB_Argc and LIB_Argv call.
	class ILibApp
	{
	public:
		virtual const char* AppGetName( bool bLong )=0;		// +0x00
		virtual FLOAT AppGetVersion()=0;					// +0x04
		virtual void AppQuit()=0;							// +0x08
		virtual void AppError( const char* Text )=0;		// +0x0c
		virtual DWORD AppArgc()=0;							// +0x10
		virtual const char* AppArgv( DWORD Index )=0;		// +0x14
	};

	// Where the library's log lines go (LOG_AddTarget). The first two slots are empty in Engine's target
	// (names ours); the third gets each line.
	class ILogTarget
	{
	public:
		virtual void LogTargetOpen()=0;						// +0x00 (name?)
		virtual void LogTargetClose()=0;					// +0x04 (name?)
		virtual void LogTargetWrite( const char* Text )=0;	// +0x08 (name?)
	};

	// A string of the library (16 bytes; an empty one is three zeroes and a 1: stock Engine.dll 0x103a11f0).
	class CDatString
	{
	public:
		char*	mData;
		DWORD	mLength;
		DWORD	mMax;
		DWORD	mGrow;
		CDatString() : mData(NULL), mLength(0), mMax(0), mGrow(1) {}
	};
	// A growing array of the library (16 bytes: the items, their count, the room, the size of an item; stock
	// Engine.dll 0x103a1c00 makes an empty one of strings).
	template<class T> class TDatArray
	{
	public:
		T*		mData;
		DWORD	mCount;
		DWORD	mMax;
		DWORD	mItemSize;
		TDatArray() : mData(NULL), mCount(0), mMax(0), mItemSize(sizeof(T)) {}
	};
	// A shared, counted name of the library's files and items.
	class CGemRefString
	{
	public:
		GlmUnsignedLong mRef;	// the name's index in the library's table, plus one (0: no name)
		GLMLIB_API CGemRefString( const char* Text );
		GLMLIB_API ~CGemRefString();
		GLMLIB_API CGemRefString& operator=( const char* Text );
		GLMLIB_API const char* operator*() const;
	};

	// A class of the library's own type system. Table slots as the stock Engine.dll calls them.
	class RClass
	{
	public:
		virtual void RetailSlot00()=0;
		virtual void RetailSlot04()=0;
		virtual void RetailSlot08()=0;
#if !U2_STOCK_ABI
		virtual void RetailSlot08b()=0;	// (Itanium ABI: the destructor's second slot)
#endif
		virtual void RetailSlot0c()=0;
		// +0x10: gives a new class its name, parent and maker (name?). Engine registers "RMaterialInfoProp" and
		// "RVertexCacheProp" with it.
		virtual void ClassInit( const char* Name, RClass* Parent, DWORD Flags, class RObject* (*StaticNew)() )=0;
		GLMLIB_API static RClass* StaticNew();
		GLMLIB_API void AddInterface( RClass* Interface, GlmUnsignedLong Offset );
	};
	class RGemObjectClass : public RClass {};

	// The base of the library's objects (0x14 bytes).
	class RObject
	{
	public:
#if U2_STOCK_ABI
		virtual CDatString RefPtrOwnerGetName() { return CDatString(); }	// +0x00 (stock Engine.dll 0x103a11d0)
		virtual void RefPtrOwnerPtrModified() {}							// +0x04
#else
		// (Golem's own, in the same program: GlmObject.cpp.)
		virtual CDatString RefPtrOwnerGetName();							// +0x00
		virtual void RefPtrOwnerPtrModified();								// +0x04
#endif
	protected:
		GLMLIB_API virtual ~RObject();										// +0x08
	public:
		virtual RClass* GetClass()=0;										// +0x0c
		GLMLIB_API void* Cast( RClass* Class );
		void*	mRefPtrOwner[4];	// the list of references to the object (a CRefPtrLink: four pointers)
	};

	// An item of the library's tree of files ("workspace"): folders, files and what is in them.
	class RGemTreeItem : public RObject
	{
	public:
		GLMLIB_API virtual void RefPtrOwnerPtrModified();
		GLMLIB_API virtual const char* GemItemGetName();						// +0x10
		GLMLIB_API virtual const CGemRefString& GemItemGetNameRef();			// +0x14
		GLMLIB_API virtual void GemItemSetName( const CGemRefString& Name );	// +0x18
		virtual CDatString GemItemGetFullName( bool bUnknown )=0;				// +0x1c
		virtual bool GemItemGetModified()=0;									// +0x20
		virtual GlmUnsignedLong GemItemGetImageListIndex( bool bUnknown )=0;		// +0x24
		// TDatTreeItem<RGemTreeItem>, as REntNode has it: this item among its parent's children, the parent,
		// and the ring of its own children (which ends at a link without an owner).
		struct FTreeLink
		{
			FTreeLink*		mPrev;
			FTreeLink*		mNext;
			RGemTreeItem*	mOwner;
		};
		FTreeLink		mParentLink;	// 0x14
		RGemTreeItem*	mParent;		// 0x20
		FTreeLink		mChildren;		// 0x24 (mChildren.mNext, at 0x28, is the first child's link)
	};
	// Whether a link met on Item's ring of children (from Item->mChildren.mNext on) is a child. The ring ends at
	// mChildren, whose third word the library leaves 0; that word is 32 bits, so where pointers are wider the end is
	// told by its address.
#if U2_STOCK_ABI
	#define GLM_TREE_CHILD( Link, Item ) ((Link) && (Link)->mOwner)
#else
	#define GLM_TREE_CHILD( Link, Item ) ((Link) && (Link)!=&(Item)->mChildren)
#endif
	class RGemFolder : public RGemTreeItem
	{
	public:
		GLMLIB_API virtual bool GemItemGetModified();
		GLMLIB_API static RClass* StaticGetClass();
		void*			mUnknown30;		// 0x30: the item again (its tree item's second pointer to it)
		GlmUnsignedLong	mUnknown34;		// 0x34: the item's name (a CGemRefString)
	};
	class RGemFile
	{
	public:
		GLMLIB_API static RClass* StaticGetClass();
	};
	// What an entity is made from: a model with its animations and scripts, in a file of the workspace. The
	// maker of entities is inside it, at 0x90 (ULegendMeshInstance::GetEntity).
	class IEntFactory	// (name?)
	{
	public:
		virtual void RetailSlot00()=0;
		virtual REntEntity* FactoryCreateEntity( const char* Name )=0;	// +0x04 (name?) Name: the actor's Tag text, or NULL
	};
	class RGemBlueprintBase
	{
	public:
		GLMLIB_API static RGemObjectClass* StaticGetClass();
	};
	class RGemModel
	{
	public:
		GLMLIB_API static RGemObjectClass* StaticGetClass();
	};
	// A blueprint's maker of entities, a model's own values (an IEntProps). The stock engine reads them at Visual
	// C++'s offsets in the library's objects; elsewhere the library says where they are (GlmNative.cpp).
#if U2_STOCK_ABI
	#define GLM_BLUEPRINT_FACTORY( Blueprint ) ((GLM::IEntFactory*)((BYTE*)(Blueprint) + 0x90))
	#define GLM_MODEL_PROPS( Model ) (*(GLM::IEntProps**)((BYTE*)(Model) + 0x6c))
#else
	void* GemBlueprintGetFactory( RGemBlueprintBase* Blueprint );
	void* GemModelGetAttributes( RGemModel* Model );
	#define GLM_BLUEPRINT_FACTORY( Blueprint ) ((GLM::IEntFactory*)GLM::GemBlueprintGetFactory( Blueprint ))
	#define GLM_MODEL_PROPS( Model ) ((GLM::IEntProps*)GLM::GemModelGetAttributes( (GLM::RGemModel*)(Model) ))
#endif

	// The workspace: the tree of Golem files the meshes come from ("U2.gws"), 0xd4 bytes. Engine makes its own
	// class of it (stock table 0x10525ee4: nothing replaced but the destructor).
	class RGemWorkspaceFolder : public RGemFolder
	{
	public:
		GLMLIB_API RGemWorkspaceFolder();
		GLMLIB_API virtual ~RGemWorkspaceFolder();
		GLMLIB_API virtual CDatString RefPtrOwnerGetName();
		GLMLIB_API virtual RClass* GetClass();
		GLMLIB_API virtual CDatString GemItemGetFullName( bool bUnknown );
		GLMLIB_API virtual GlmUnsignedLong GemItemGetImageListIndex( bool bUnknown );
		GLMLIB_API static void* operator new( size_t Size );
		GLMLIB_API static void operator delete( void* Ptr );
		GLMLIB_API bool GemWorkspaceLoad( const char* FileName );
		GLMLIB_API const char* GemWorkspaceGetRoot();
		GLMLIB_API GlmUnsignedLong GemWorkspaceFlush( float Seconds );
		CDatString			mFileName;			// 0x38: the .gws file, full path
		CDatString			mUnknown48;			// 0x48
		CDatString			mRoot;				// 0x58: the folder the files are under
		CDatString			mUnknown68;			// 0x68
		CDatString			mTexturesRoot;		// 0x78
		TDatArray<void*>	mEventSpies;		// 0x88
		bool				mReadOnly;			// 0x98
		void*				mVssDatabase;		// 0x9c
		CDatString			mVssProjectRoot;	// 0xa0
		TDatArray<void*>	mLoadedFiles;		// 0xb0
		struct { void* mNext; void* mPrev; void* mObject; FLOAT mTime; } mFlushList;	// 0xc0: the objects whose data can be let go of
		FLOAT	mTime;					// 0xd0: the workspace's clock, in seconds: the stock UGameEngine::Tick (0x103938f0) adds each frame's time, and GemWorkspaceFlush lets go of what was not used for the seconds it is given
	};

	// Something an entity carries by name (REntEntity's property calls): 0x14 bytes, an RObject.
	class REntPropertyObject : public RObject
	{
	public:
		GLMLIB_API REntPropertyObject();
		GLMLIB_API virtual ~REntPropertyObject();
		GLMLIB_API static RClass* StaticGetClass();
	};

	// The library's own node class (0xbc bytes). Engine makes nodes of a class of its own derived from it (stock
	// table 0x10526760: nothing replaced but the destructor) for the satellites of a character. It is an REntNode
	// (RObject's four functions, then the thirteen of REntNode): declared from RObject here so that the names
	// Engine imports come out, and handed to the library as the REntNode it is with Node().
	class RGemBoneHierarchyNode : public RObject
	{
	public:
		GLMLIB_API RGemBoneHierarchyNode();
		GLMLIB_API virtual ~RGemBoneHierarchyNode();
		GLMLIB_API virtual RClass* GetClass();
		GLMLIB_API virtual bool NodeSetEntity( REntEntity* Entity );
		GLMLIB_API virtual REntEntity* NodeGetEntity();
		GLMLIB_API virtual bool NodeSetIndex( GlmUnsignedLong Index );
		GLMLIB_API virtual GlmUnsignedLong NodeGetIndex();
		GLMLIB_API virtual bool NodeSetName( const char* Name );
		GLMLIB_API virtual const char* NodeGetName();
		GLMLIB_API virtual bool NodeSetCoords( const VCoords3& Coords, bool bUnknown );
		GLMLIB_API virtual VCoords3 NodeGetCoords( bool bUnknown );
		GLMLIB_API virtual bool NodeSetBoundingBox( const VBox3& Box );
		GLMLIB_API virtual VBox3 NodeGetBoundingBox();
		GLMLIB_API virtual bool NodeSetBlend( float Blend );
		GLMLIB_API virtual float NodeGetBlend();
		GLMLIB_API virtual REntNode* NodeClone();
		GLMLIB_API static void* operator new( size_t Size );
		GLMLIB_API static void operator delete( void* Ptr );
		REntNode* Node() { return (REntNode*)this; }
		// (The library's members: REntNode's tree item, then the node's own.)
		void*			mTreeLinks[6];	// 0x14: TDatTreeItem<REntNode>: links, object, parent, the children's ring
		GlmUnsignedLong	mTreeUnknown;	// 0x2c
		void*			mTreeObject;	// 0x30
		void*			mEntity;		// 0x34: a CRefPtr
		GlmUnsignedLong	mIndex;			// 0x38
		GlmUnsignedLong	mName;			// 0x3c: a CGemRefString
		FLOAT			mCoords[15];	// 0x40: a VCoords3, in the parent's frame
		FLOAT			mBox[15];		// 0x7c: a VBox3
		FLOAT			mBlend;			// 0xb8
	};

	// What an entity needs to become a ragdoll: the property "KarmaSetup" (0x74 bytes; Engine's class of it,
	// stock table 0x1052608c, replaces nothing but the destructor). Members as ULegendMeshInstance::GetEntity
	// fills them; the Karma types are the SDK's (declared as plain pointers here: this header does not include it).
	class RKarmaSetupProp : public REntPropertyObject
	{
	public:
		GLMLIB_API RKarmaSetupProp();
		GLMLIB_API virtual ~RKarmaSetupProp();
		GLMLIB_API virtual RClass* GetClass();
		GLMLIB_API static RClass* StaticGetClass();
		GLMLIB_API static void* operator new( size_t Size );
		GLMLIB_API static void operator delete( void* Ptr );
		// 0x14 (name?): where the ragdoll puts the Karma world in the entity. The library's constructor (stock GlmLib.dll
		// 0x1014ec50) makes it the identity; Engine's callback sets it from the actor on events 0 and 2 (rows: the
		// actor's frame's axes; translation: the world's origin through the frame's inverse; scale 50), and the
		// library copies it to the ragdoll's state right after each (0x101522b0, 0x10154f00).
		VCoords3	mWorldCoords;
		void*	mOwner;				// 0x50: the actor
		void*	mFramework;			// 0x54: McdFrameworkID* (the address of Engine's)
		void*	mSpace;				// 0x58: McdSpaceID* (of the level)
		void*	mBridge;			// 0x5c: MstBridgeID*
		void*	mWorld;				// 0x60: MdtWorldID*
		void*	mMemoryApi;			// 0x64: the SDK's MeMemoryAPI of Engine
		void*	mPoolApi;			// 0x68: the SDK's MePoolAPI of Engine
		void	(__cdecl* mCallback)( INT Event, class IEntKarmaEvent* Info );	// 0x6c: Engine's answer to the ragdoll's events
		void*	mCallbackOwner;		// 0x70: the actor again
	};
	// What the events of a ragdoll are about (the callback's second argument): the interface the ragdoll's state
	// (RKarmaEntityState, 0x168 bytes, made by AKarmaDriver::AbilityEval) has at +0x14, stock GlmLib.dll table
	// 0x1022cab8. Names ours (name?); parameters from each function's `ret N`.
	class IEntKarmaEvent
	{
	public:
		virtual REntEntity* EventGetEntity()=0;				// +0x00 (0x10151480)
		virtual void* EventGetOwner()=0;					// +0x04 (0x10151490) the setup's mCallbackOwner, the actor
		virtual bool EventHasRootMotion()=0;				// +0x08 (0x101514a0) the ability's attribute "HasRootMotion": the actor follows the ragdoll's root (Engine's guard has that name)
		virtual DWORD EventGetConstraintCount()=0;			// +0x0c (0x101514b0)
		virtual void* EventGetConstraint( DWORD Index )=0;	// +0x10 (0x101514c0, `ret 4`) an MdtConstraintID
		virtual DWORD EventGetBodyCount()=0;				// +0x14 (0x101514d0) the ragdoll's parts
		virtual void* EventGetBody( DWORD Index )=0;		// +0x18 (0x101514e0, `ret 4`) the part's MdtBodyID, NULL for a part without one
	};
	// An impulse waiting for the ragdoll: the property "KarmaImpulse" (0x24 bytes; Engine's class of it, stock
	// table 0x1052607c).
	class RKarmaImpulseProp : public REntPropertyObject
	{
	public:
		GLMLIB_API RKarmaImpulseProp();
		GLMLIB_API virtual ~RKarmaImpulseProp();
		GLMLIB_API virtual RClass* GetClass();
		GLMLIB_API static RClass* StaticGetClass();
		GLMLIB_API static void* operator new( size_t Size );
		GLMLIB_API static void operator delete( void* Ptr );
		// One impulse (0x14 bytes): the node hit, the impulse, whether it is a velocity (times the part's mass).
		struct SImpulse
		{
			CGemRefString	mNode;
			FLOAT			mImpulse[3];
			bool			mAdjustForMass;
		};
		TDatArray<SImpulse>	mImpulses;	// 0x14
	};
}

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
