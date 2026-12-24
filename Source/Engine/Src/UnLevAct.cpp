/*=============================================================================
	UnLevAct.cpp: Level actor functions
	Copyright 1997-2001 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"
#include "FTimerManager.h"

#if 1 //NEW (mdf)
//#define SPAWNDEBUG(func) func
#define SPAWNDEBUG(func)
#endif

//#define VALIDATEREFS	1 //NEW (mdf)

/*-----------------------------------------------------------------------------
	Level actor management.
-----------------------------------------------------------------------------*/

//
// Create a new actor. Returns the new actor, or NULL if failure.
// (Stock 0x103ad370. The two last parameters are the retail game's: an actor whose ModifyDefaultProperties
// event gets the new actor before it begins play, and a switch that keeps it out of the level's actor list.)
//
AActor* ULevel::SpawnActor
(
	UClass*			Class,
	FName			InName,
	FVector			Location,
	FRotator		Rotation,
	AActor*			Template,
	UBOOL			bNoCollisionFail,
	UBOOL			bRemoteOwned,
	AActor*			Owner,
#if U2_RETAIL
	APawn*			Instigator,
	AActor*			DefaultsModifier,
	UBOOL			bNotInActorList
#else
	APawn*			Instigator
#endif
)
{
	guard(ULevel::SpawnActor);

	// Make sure this class is spawnable.
	if( !Class )
	{
		debugf( NAME_Warning, TEXT("SpawnActor failed because no class was specified") );
		return NULL;
	}
	if( Class->ClassFlags & CLASS_Abstract )
	{
		debugf( NAME_Warning, TEXT("SpawnActor failed because class %s is abstract"), Class->GetName() );
		return NULL;
	}
	else if( !Class->IsChildOf(AActor::StaticClass()) )
	{
		debugf( NAME_Warning, TEXT("SpawnActor failed because %s is not an actor class"), Class->GetName() );
		return NULL;
	}
	else if( !GIsEditor && (Class->GetDefaultActor()->bStatic || Class->GetDefaultActor()->bNoDelete) )
	{
		debugf( NAME_Warning, TEXT("SpawnActor failed because class %s has bStatic or bNoDelete"), Class->GetName() );
		return NULL;		
	}
#if !U2_RETAIL
	SPAWNDEBUG( debugf( TEXT("%8.3f SpawnActor trying to spawn a %s"), TimeSeconds, Class->GetName() ) );
	
	// don't spawn bHighDetail actors if not wanted
	if( !GIsEditor && Class->GetDefaultActor()->bHighDetail )
	{
	    if( GetLevelInfo()->DetailMode == DM_Low || GetLevelInfo()->bDropDetail || (GetLevelInfo()->NetMode == NM_DedicatedServer) )
		{
			//debugf(TEXT("%s not spawned"),Class->GetName());
			return NULL;
		}
    }
#endif

	// Use class's default actor as a template.
	if( !Template )
		Template = Class->GetDefaultActor();
	check(Template!=NULL);

	// Make sure actor will fit at desired location, and adjust location if necessary.
	if( (Template->bCollideWorld || (Template->bCollideWhenPlacing && (GetLevelInfo()->NetMode != NM_Client))) && !bNoCollisionFail )
		if( !FindSpot( Template->GetCylinderExtent(), Location ) )
			return NULL;

	// Add at end of list.
#if U2_RETAIL
	AActor* Actor = (AActor*)StaticConstructObject( Class, GetOuter(), InName, 0, Template );
	if( !bNotInActorList )
		Actors.AddItem( Actor );
#else
	INT iActor = Actors.Add();
    AActor* Actor = Actors(iActor) = (AActor*)StaticConstructObject( Class, GetOuter(), InName, 0, Template );

	SPAWNDEBUG( debugf( TEXT("%8.3f SpawnActor spawned %s"), TimeSeconds, Actor->GetName() ) );
#endif

	Actor->SetFlags( RF_Transactional );

	// Set base actor properties.
	Actor->Tag		= Class->GetFName();
	Actor->Region	= FPointRegion( GetLevelInfo() );
	Actor->Level	= GetLevelInfo();
	Actor->bTicked  = !Ticked;
	Actor->XLevel	= this;

	// Set network role.
	check(Actor->Role==ROLE_Authority);
	if( bRemoteOwned )
		Exchange( Actor->Role, Actor->RemoteRole );

	// Remove the actor's brush, if it has one, because moving brushes are not duplicatable.
	if( Actor->Brush )
		Actor->Brush = NULL;

	// Set the actor's location and rotation.
	Actor->Location = Location;
	Actor->Rotation = Rotation;
	if( Actor->bCollideActors && Hash  )
		Hash->AddActor( Actor );

	// init actor's region and physics volume
#if U2_RETAIL
	Actor->Region	= FPointRegion( GetLevelInfo() );
#endif
	Actor->PhysicsVolume = 	GetLevelInfo()->PhysicsVolume; 

	// Set owner.
	Actor->SetOwner( Owner );

	// Set instigator
	Actor->Instigator = Instigator;

	// (Legend) The level's lists of actors by class.
#if U2_RETAIL
	GetLevelInfo()->FilterActor( Actor );

	// (Here the stock code calls an empty function with the actor and 0, XMP's KInitActorKarma: the retail Karma
	// glue has no body for it.)

	// (Legend) Let the spawner's helper change the actor before it begins play.
	if( DefaultsModifier )
		DefaultsModifier->eventModifyDefaultProperties( Actor );
#else
#ifdef WITH_KARMA
    // Initilise Karma physics for this actor (if there are any)
    KInitActorKarma(Actor);
#endif
#endif

	// Send messages.
	Actor->InitExecution();
	Actor->Spawned();
	Actor->eventPreBeginPlay();
#if !U2_RETAIL
	if( Actor->bDeleteMe )
		return NULL;
#endif
	Actor->eventBeginPlay();
	if( Actor->bDeleteMe )
		return NULL;

	// Set the actor's zone.
#if U2_RETAIL
	Actor->SetZone( 1, 1 );
#else
	Actor->SetZone( iActor==0, 1 );
#endif

	// Update the list of leaves this actor is in.
	Actor->ClearRenderData();

	// Check for encroachment.
	if( !bNoCollisionFail )
	{
		if( Actor->bCollideActors && Hash )
			Hash->RemoveActor( Actor );

		if( CheckEncroachment( Actor, Actor->Location, Actor->Rotation, 1 ) )
		{
			DestroyActor( Actor );
			return NULL;
		}
		if( Actor->bCollideActors && Hash )
			Hash->AddActor( Actor );
	}

	// Send PostBeginPlay.
	Actor->eventPostBeginPlay();
#if !U2_RETAIL
	if( Actor->bDeleteMe )
		return NULL;

	Actor->PostBeginPlay();
#endif

	// Init scripting.
	Actor->eventSetInitialState();

	// Find Base
#if U2_RETAIL
	if( !Actor->Base && Actor->bCollideWorld
		 && (Actor->IsA(ADecoration::StaticClass()) || Actor->IsA(APickup::StaticClass()) || Actor->IsA(APawn::StaticClass()))
#else
	if( !GIsEditor && !Actor->Base && Actor->bCollideWorld && Actor->bShouldBaseAtStartup 
#endif
		 && ((Actor->Physics == PHYS_None) || (Actor->Physics == PHYS_Rotating)) )
		Actor->FindBase();

	// Success: Return the actor.
	if( InTick )
		NewlySpawned = new(GEngineMem)FActorLink(Actor,NewlySpawned);
#if !U2_RETAIL
	if ( !bRemoteOwned )
		Actor->eventPostNetBeginPlay();
	
	SPAWNDEBUG( debugf( TEXT("%8.3f SpawnActor %s not deleted during initialization -- really spawned"), TimeSeconds, Actor->GetName() ) );
#endif

	return Actor;
	unguardf(( TEXT("(%s)"), Class->GetName() ));
}

//
// Spawn a brush.
//
ABrush* ULevel::SpawnBrush()
{
	guard(ULevel::SpawnBrush);

	ABrush* Result = (ABrush*)SpawnActor( ABrush::StaticClass() );
	check(Result);

	return Result;
	unguard;
}

#if U2_RETAIL
/*-----------------------------------------------------------------------------
	The surface a line check hit (retail).
-----------------------------------------------------------------------------*/

// Stock 0x104261e0 (not exported): the surface of the node, or of the first node coplanar with it, whose polygon
// holds Location (seen along the surface's normal); -1 for none. (Not static: UnTrace.cpp's LineCheck 0x1046a620 calls
// it too, for the material of a BSP hit.)
INT FindCoplanarSurface( UModel* Model, INT iNode, FVector Location, INT Depth )
{
	guard(FindCoplanarSurface);
	if( iNode == -1 )
		return -1;
	FBspNode& Node = Model->Nodes(iNode);
	if( Node.NumVertices )
	{
		FVert*   VertPool = &Model->Verts(Node.iVertPool);
		FVector& Normal   = Model->Vectors( Model->Surfs(Node.iSurf).vNormal );
		FVector* Prev     = &Model->Points( VertPool[Node.NumVertices-1].pVertex );
		FLOAT    LastSide = 0.f;
		INT i;
		for( i=0; i<Node.NumVertices; i++ )
		{
			FVector& Point = Model->Points( VertPool[i].pVertex );
			FVector SideNormal = Normal ^ (Point - *Prev);
			FLOAT Side = (Location | SideNormal) - (Point | SideNormal);
			if( Side < 0.f && LastSide > 0.f )
				break;
			Prev = &Point;
			if( Side > 0.f && LastSide < 0.f )
				break;
			LastSide = Side;
		}
		if( i >= Node.NumVertices )
			return Node.iSurf;
	}
	return FindCoplanarSurface( Model, Node.iPlane, Location, Depth + 1 );
	unguard;
}

// Stock 0x103ad0c0 (its guard says APawn::): the BSP surface a hit on the level or on a mover is on, or NULL.
const FBspSurf* ULevel::GetCoPlanarSurface( const FCheckResult& Hit )
{
	guard(APawn::GetCoPlanarSurface);
	UModel* HitModel;
	if( Hit.Actor && Hit.Actor->IsA(AMover::StaticClass()) )
		HitModel = Hit.Actor->Brush;
	else
		HitModel = Hit.Actor->XLevel->Model;
	INT iSurf = FindCoplanarSurface( HitModel, Hit.Item, Hit.Location, 0 );
	return (iSurf != -1) ? &HitModel->Surfs(iSurf) : NULL;
	unguard;
}

// Stock 0x103ad1a0: the material of the BSP surface hit.
UMaterial* ALevelInfo::GetHitTexture( const FCheckResult& Hit )
{
	guard(ALevelInfo::GetHitTexture);
	const FBspSurf* Surf = XLevel->GetCoPlanarSurface( Hit );
	return Surf ? Surf->Material : NULL;
	unguard;
}

// Stock 0x103ad290: the path sizes the path builder uses (the level info's PathSizes), to the log.
void ULevel::CheckPathSizes()
{
	guard(ULevel::CheckPathSizes);
	ALevelInfo* Info = GetLevelInfo();
	GLog->Logf( NAME_DevPath, TEXT("Using the following path sizes (from PathSizes array):") );
	for( INT i=0; i<Info->PathSizes.Num(); i++ )
		GLog->Logf( NAME_DevPath, TEXT("%2d: R=%7.3f H=%7.3f"), i, Info->PathSizes(i).Radius, Info->PathSizes(i).Height );
	unguard;
}
#endif

/* EditorDestroyActor()
version of DestroyActor() which should be called by the editor
*/
// (Stock 0x103ad890.)
UBOOL ULevel::EditorDestroyActor( AActor* ThisActor )
{
	guard(ULevel::EditorDestroyActor);
	check(ThisActor);
	check(ThisActor->IsValid());

	if ( (ThisActor->bPathColliding && ThisActor->bBlockActors)
		|| ThisActor->IsA(ANavigationPoint::StaticClass()) 
		|| ThisActor->IsA(APickup::StaticClass()) )
#if U2_RETAIL
	{
		GetLevelInfo()->PathsRebuiltStamp = 0;
		if( Engine )
			Engine->EdCallback( EDC_RedrawAllViewports, 0, 0 );
	}
#else
		GetLevelInfo()->bPathsRebuilt = 0;
#endif

	return DestroyActor(ThisActor);
	unguard;
}

#if VALIDATEREFS	//NEW (mdf)
static INT DestroyLevel = 0;
#endif

/*-----------------------------------------------------------------------------
Go through all non-Actor objects in the level and clean up any references that
these have to actors. If such objects are serialized, the game will crash 
(Actors with references to other Actors are cleaned up in CleanupDestroyed).

We may want to only use this code during development to check for bogus 
situations but currently the performance hit seems to be fairly negligible
(about 5ms to check 30000 objects on a 1GHz machine) and this seems like a 
very useful sanity check.
*/

void ULevel::ValidateRefs()
{
	guard(ULevel::ValidateRefs);
	
	debugf( TEXT("ValidateRefs %s BEGIN"), GetFullName() );
	DWORD StartCycles = appCycles();
	INT Count=0;
	
	for( TObjectIterator<UObject> It; It; ++It )
	{
		//check( It && It->IsValid() ); //!!mdf-tbr:
		if( !It->IsA( AActor::StaticClass() ) )
		{
			//debugf( L"  checking object %s (%s)", It->GetName(), It->GetClass()->GetName() );
			//Count++;
			if( !It->GetClass()->ValidateRefs( (BYTE*)*It ) )
				debugf( TEXT("  WARNING (ASSERT): %s had references to destroyed actor(s)!"), It->GetName() );
		}
	}
	
	if( !FTimerManager::GetInstance()->ValidateRefs() )
		debugf( TEXT("WARNING (ULevel::ValidateRefs): FTimerManager had references to destroyed actor(s)!") );

	DWORD EndCycles = appCycles() - CLOCK_OVERHEAD;
	debugf( TEXT("%0.3f ValidateRefs checked %d objects in %0.3f ms"), TimeSeconds, Count, 1000*(EndCycles - StartCycles)*GSecondsPerCycle );
	unguard;
}		
#if !U2_RETAIL

// (CE Engine.dll 0x1042d100) Destroys the actors DestroyActor was given while the scene was drawn.
void ULevel::PostRender()
{
	guard(ULevel::PostRender);
	for( INT i=0; i<PostRenderDestroyActors.Num(); i++ )
		if( PostRenderDestroyActors(i) )
			DestroyActor( PostRenderDestroyActors(i) );
	PostRenderDestroyActors.Empty();
	unguard;
}
#endif

//
// Destroy an actor.
// Returns 1 if destroyed, 0 if it couldn't be destroyed.
//
// What this routine does:
// * Remove the actor from the actor list.
// * Generally cleans up the engine's internal state.
//
// What this routine does not do, but is done in ULevel::Tick instead:
// * Removing references to this actor from all other actors.
// * Killing the actor resource.
//
// This routine is set up so that no problems occur even if the actor
// being destroyed inside its recursion stack.
//
// (Stock 0x103ad9b0. bNotInActorList: the actor was spawned outside the level's actor list.)
#if U2_RETAIL
UBOOL ULevel::DestroyActor( AActor* ThisActor, UBOOL bNetForce, UBOOL bNotInActorList )
#else
// (CE Engine.dll 0x1042d1f0) While the scene is drawn (GUglyHackFlags 64) the actor is destroyed after the drawing.
UBOOL ULevel::DestroyActor( AActor* ThisActor, UBOOL bNetForce )
#endif
{
	guard(ULevel::DestroyActor);
	check(ThisActor);
	check(ThisActor->IsValid());
#if !U2_RETAIL
	SPAWNDEBUG( debugf( TEXT("%8.3f DestroyActor %s (Role: %d)"), TimeSeconds, ThisActor->GetFullName(), ThisActor->Role ) );

	if( GUglyHackFlags & 64 )
	{
		PostRenderDestroyActors.AddItem( ThisActor );
		return 0;
	}
#endif

	// In-game deletion rules.
	guardSlow(DestroyRules);
	if( !GIsEditor )
	{
		// Can't kill bStatic and bNoDelete actors during play.
		if( ThisActor->bStatic || ThisActor->bNoDelete )
			return 0;

		// If already on list to be deleted, pretend the call was successful.
		if( ThisActor->bDeleteMe )
			return 1;

		// Can't kill if wrong role.
		if( ThisActor->Role!=ROLE_Authority && !bNetForce && !ThisActor->bNetTemporary )
			return 0;
#if !U2_RETAIL
		if ( ThisActor->IsAPlayerController() )
		{
#endif

		// Don't destroy player actors.
		APlayerController* PC = Cast<APlayerController>(ThisActor);
		if ( PC )
		{
			UNetConnection* C = Cast<UNetConnection>(PC->Player);
			if( C && C->Channels[0] && C->State!=USOCK_Closed )
			{
#if !U2_RETAIL
				PC->bPendingDestroy = true;
#endif
				C->Channels[0]->Close();
				return 0;
			}
		}
	}
#if !U2_RETAIL
	}
#endif
	unguardSlow;

	// Get index.
#if U2_RETAIL
	INT iActor = INDEX_NONE;
	if( !bNotInActorList )
	{
		iActor = GetActorIndex( ThisActor );
#else
	INT iActor = GetActorIndex( ThisActor );
#endif
		guardSlow(ModifyActor);
		Actors.ModifyItem( iActor );
		ThisActor->Modify();
		unguardSlow;
#if U2_RETAIL
	}
#endif

	ThisActor->bPendingDelete = true;

	// Send EndState notification.
	guardSlow(EndState);
	if( ThisActor->GetStateFrame() && ThisActor->GetStateFrame()->StateNode )
	{
		ThisActor->eventEndState();
		if( ThisActor->bDeleteMe )
			return 1;
	}
	unguardSlow;
#if !U2_RETAIL
	guardSlow(ProcessDestroyed);
#if VALIDATEREFS	//NEW (mdf)
	DestroyLevel++;
#endif	
	ThisActor->eventDestroyed();
#if VALIDATEREFS	//NEW (mdf)
	DestroyLevel--;
#endif	
	ThisActor->PostScriptDestroyed();
	unguardSlow;
#endif

	// Remove from base.
	guardSlow(Debase);
#if !U2_RETAIL
	if( ThisActor->Base )
	{
#endif
	ThisActor->SetBase( NULL );
	if( ThisActor->bDeleteMe )
		return 1;
#if !U2_RETAIL
	}
#endif
#if U2_RETAIL
	if( ThisActor->Attached.Num() > 0 )
		for( INT i=0; i<ThisActor->Attached.Num(); i++ )
			if ( ThisActor->Attached(i) )
			{
				// (Legend) what stood on it falls
				AActor* A = ThisActor->Attached(i);
				A->setPhysics( PHYS_Falling );
				A->SetBase( NULL );
			}
	unguardSlow;

	// Tell this actor it's about to be destroyed.
	guardSlow(ProcessDestroyed);
	ThisActor->eventDestroyed();
#else
	for( INT i=ThisActor->Attached.Num()-1; i>=0; i-- )
		if ( ThisActor->Attached(i) )
			ThisActor->Attached(i)->SetBase( NULL );
#endif
	unguardSlow;
	if( ThisActor->bDeleteMe )
		return 1;

	// Clean up what the other actors of the level have of this one.
	guard(CleanupStandardRefs);
#if U2_RETAIL
	for( INT iOther=0; iOther<Actors.Num(); iOther++ )
#else
	INT iTemp = 0;
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
	for ( INT i=0; i<ThisActor->Touching.Num(); i++ )
		if ( ThisActor->Touching(i) && ThisActor->Touching(i)->Touching.FindItem(ThisActor, iTemp) )
#endif
	{
#if U2_RETAIL
		AActor* Other = Actors(iOther);
		if( !Other )
			continue;

		// (Legend) Actors mounted on this one come off, or go with it.
		if( Other->MountParentActor == ThisActor )
#else
			ThisActor->EndTouch( ThisActor->Touching(i), 1 );
			i--;
			if( ThisActor->bDeleteMe )
#endif
		{
#if U2_RETAIL
			Other->MountParentActor = NULL;
			if( Other->bMountDetachDestroy )
			{
				DestroyActor( Other );
				if( ThisActor->bDeleteMe )
#else
				unclock(GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
#endif
					return 1;
			}
#if U2_RETAIL
			else
				Other->setPhysics( Other->MountDetachPhysics );
#endif
		}

#if U2_RETAIL
		if( Other->Owner == ThisActor )
		{
			Other->SetOwner( NULL );
			if( ThisActor->bDeleteMe )
				return 1;
		}

		INT iTemp = 0;
		if( Other->Touching.FindItem( ThisActor, iTemp ) )
		{
			ThisActor->EndTouch( Other, 1 );
			if( ThisActor->bDeleteMe )
				return 1;
		}

		// (Legend) The particle generators attached to the nodes of a Golem mesh. (The stock code has this
		// inside the loop over the actors; after the first round there is nothing left to do.)
		ULegendMeshInstance* LegendInst = Cast<ULegendMeshInstance>( ThisActor->MeshInstance );
		if( LegendInst )
		{
			TArray< TArray<AActor*> >& Generators = LegendInst->ParticleActors;
			for( INT iNode=0; iNode<Generators.Num(); iNode++ )
				for( INT i=0; i<Generators(iNode).Num(); i++ )
				{
					AActor*& Generator = Generators(iNode)(i);
					if( Generator )
					{
						if( !GIsEditor )
							Generator->ProcessEvent( Generator->FindFunctionChecked( FName(TEXT("ParticleDestroy"),FNAME_Intrinsic) ), NULL );
						else
							DestroyActor( Generator );
						Generator = NULL;
					}
				}
		}
	}
#else
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
#endif
	unguard;

	// If this actor has an owner, notify it that it has lost a child.
	guardSlow(Disown);
	if( ThisActor->Owner )
	{
		ThisActor->Owner->eventLostChild( ThisActor );
		if( ThisActor->bDeleteMe )
			return 1;
	}
	unguardSlow;

	// Notify net players that this guy has been destroyed.
	if( NetDriver )
		NetDriver->NotifyActorDestroyed( ThisActor );

	// If demo recording, notify the demo.
	if( DemoRecDriver && !DemoRecDriver->ServerConnection )
		DemoRecDriver->NotifyActorDestroyed( ThisActor );

	// (Legend) Out of the level's lists of actors by class.
#if U2_RETAIL
	GetLevelInfo()->UnFilterActor( ThisActor );
#endif

	// Remove from world collision hash.
	guardSlow(Unhash);
	if( Hash )
	{
		if( ThisActor->bCollideActors )
			Hash->RemoveActor( ThisActor );
#if U2_RETAIL
		Hash->CheckActorNotReferenced( ThisActor );
#endif
	}
	unguardSlow;

	// Clear the actor's render data.
	ThisActor->ClearRenderData();

	// Remove the actor from the actor list.
	guardSlow(Unlist);
#if U2_RETAIL
	if( !bNotInActorList )
	{
#endif
		check(Actors(iActor)==ThisActor);
		Actors(iActor) = NULL;
#if U2_RETAIL
	}
#endif
	ThisActor->bDeleteMe = 1;
	unguardSlow;

	// Do object destroy.
	guardSlow(ShutupSound);
	if( Engine->Audio )
		Engine->Audio->NoteDestroy( ThisActor );
	ThisActor->ConditionalDestroy();
	unguardSlow;

	// Cleanup.
	guardSlow(Cleanup);
	if( !GIsEditor )
	{
		// During play, just add to delete-list list and destroy when level is unlocked.
		ThisActor->Deleted = FirstDeleted;
		FirstDeleted       = ThisActor;
#if !U2_RETAIL
#if VALIDATEREFS //NEW (mdf)
		if( DestroyLevel == 0 )
		{
			static UBOOL bCheckedValidateRefs = false;
			static UBOOL bValidateRefs = false;
		
			if( !bCheckedValidateRefs )
			{
				bValidateRefs = ParseParam( appCmdLine(), TEXT("validaterefs") );
				bCheckedValidateRefs = true;
			}
			if( bValidateRefs )
				ValidateRefs();
		}
#endif
#endif
	}
	else
	{
		// Destroy them now.
		CleanupDestroyed( 1 );
	}
	unguardSlow;

	// Return success.
	return 1;
	unguardf(( TEXT("(%s)"), ThisActor->GetFullName() ));
#if U2_RETAIL
}

//
// Destroy an actor that is static or cannot be deleted, while the level starts up (the level's filtering of
// actors by detail and difficulty). (Stock 0x103ae140; retail only.)
//
UBOOL ULevel::DestroyStaticActor( AActor* ThisActor, UBOOL bNetForce )
{
	guard(ULevel::DestroyStaticActor);
	check(ThisActor);

	if( !GetLevelInfo()->bStartup )
		return 0;

	if( ThisActor->bNoDelete )
	{
		debugf( NAME_DevSpam, TEXT("Filtering out (destroying) a bNoDelete actor ( %s )"), ThisActor->GetFullName() );
		ThisActor->bNoDelete = 0;
	}
	if( ThisActor->bStatic )
	{
		debugf( NAME_DevSpam, TEXT("Filtering out (destroying) a bStatic actor ( %s )"), ThisActor->GetFullName() );
		RemoveStaticRenderData( ThisActor );
		ThisActor->bStatic = 0;
	}

	UBOOL Result = DestroyActor( ThisActor, bNetForce );

	// The static actors are in front of the list: find where they end now.
	INT i;
	for( i=2; i<Actors.Num(); i++ )
		if( Actors(i) && !Actors(i)->bStatic )
			break;
	iFirstDynamicActor = i;

	return Result;
	unguard;
}

//
// Take a static actor out of what PostLoad built for drawing the static actors: the lists of the leaves and
// the static mesh batches. (Stock 0x103b8b20; retail only.)
//
void ULevel::RemoveStaticRenderData( AActor* Actor )
{
	guard(ULevel::RemoveStaticRenderData);
	check(Actor);
	check(Actor->bStatic);

	if( !GIsEditor )
	{
		Actor->GetActorRenderData();
		for( INT LeafIndex=0; LeafIndex<Actor->Leaves.Num(); LeafIndex++ )
			LeafRenderInfo(Actor->Leaves(LeafIndex)).RenderActors.RemoveItem(Actor);

		if( Actor->DrawType == DT_StaticMesh && Actor->StaticMesh && !Actor->Projectors.Num() && Actor->Style == STY_Normal )
		{
			for( INT SectionIndex=0; SectionIndex<Actor->StaticMesh->Sections.Num(); SectionIndex++ )
			{
				UMaterial* Material = Actor->StaticMesh->GetSkin(Actor,SectionIndex);
				for( INT BatchIndex=0; BatchIndex<StaticMeshBatches.Num(); BatchIndex++ )
					if( StaticMeshBatches(BatchIndex).Material == Material )
						StaticMeshBatches(BatchIndex).RemoveElement( Actor, SectionIndex );
			}
			Actor->StaticSectionBatches.Remove( 0, Actor->StaticSectionBatches.Num() );
		}
	}

	unguard;
#endif
}

//
// Compact the actor list.
//
void ULevel::CompactActors()
{
	guard(ULevel::CompactActors);
	INT c = iFirstDynamicActor;
	for( INT i=iFirstDynamicActor; i<Actors.Num(); i++ )
	{
		if( Actors(i) )
		{
			if( !Actors(i)->bDeleteMe )
			{
				if(c != i)
					Actors.ModifyItem(c);

				Actors(c++) = Actors(i);
			}
			else
				debugf( TEXT("Undeleted %s"), Actors(i)->GetFullName() );
		}
	}
	if( c != Actors.Num() )
		Actors.Remove( c, Actors.Num()-c );
	unguard;
}

//
// Cleanup destroyed actors.
// During gameplay, called in ULevel::Unlock.
// During editing, called after each actor is deleted.
//
void ULevel::CleanupDestroyed( UBOOL bForce )
{
	guard(ULevel::CleanupDestroyed);

#if 1 //NEW (mdf)
	UObject::CleanupDeleted();
#endif

	// Pack actor list.
	if( !GIsEditor && !bForce )
		CompactActors();

#if !U2_RETAIL
	// If nothing deleted, exit.
	if( !FirstDeleted )
		return;
#endif

	// Don't do anything unless a bunch of actors are in line to be destroyed.
	guard(CheckDeleted);
	if( !bForce ) 
    {
		INT c=0;
		for( AActor* A=FirstDeleted; A; A=A->Deleted )
			c++;
		if( c<128 )
		return;
    }
	unguard;

#if VALIDATEREFS //NEW (mdf)
	debugf( TEXT("ULevel::CleanupDestroyed() calling ValidateRefs") );
	ValidateRefs();
#endif	

	// Remove all references to actors tagged for deletion.
	guard(CleanupRefs);
#if U2_RETAIL
	// The retail game clears them in every object outside the transient package, not only in the level's actors
	// (stock 0x103b1ab0): script objects such as U2AI's ScriptControllerBase (an Object kept in the level) hold
	// actor references too (ScriptControllerBase.SavedEventOther), which were left dangling and crashed the save.
	for( TObjectIterator<UObject> It; It; ++It )
		if( It->GetOuter()!=UObject::GetTransientPackage() )
			It->GetClass()->CleanupDestroyed( (BYTE*)*It );
#else
	for( INT iActor=0; iActor<Actors.Num(); iActor++ )
	{
		AActor* Actor = Actors(iActor);
		if( Actor )
		{
			// Would be nice to say if(!Actor->bStatic), but we can't count on it.
			checkSlow(!Actor->bDeleteMe);
			Actor->GetClass()->CleanupDestroyed( (BYTE*)Actor );
		}
	}
#endif
	unguard;

	FTimerManager::GetInstance()->CleanupDestroyed();

	// If editor, let garbage collector destroy objects.
	if( GIsEditor )
		return;

	guard(FinishDestroyedActors);
	while( FirstDeleted!=NULL )
	{
		// Physically destroy the actor-to-delete.
		check(FirstDeleted->bDeleteMe);
		AActor* ActorToKill = FirstDeleted;
		FirstDeleted        = FirstDeleted->Deleted;
		check(ActorToKill->bDeleteMe);

		// Clean up mesh instance. (Not in retail, stock 0x103b1ab0: the actor's Destroy lets go of its instances,
		// AActor::Destroy and AInventory::Destroy.)
#if !U2_RETAIL
		guard(ClearMeshInstance)
		if( ActorToKill->MeshInstance )
		{
			// debugf( NAME_Warning,TEXT("Deleting meshinstance for %s"),ActorToKill->GetName()); 
			delete ActorToKill->MeshInstance;
			ActorToKill->MeshInstance = NULL;
		}
		unguard;
#endif

		// Destroy the actor.
		delete ActorToKill;
	}
	unguard;

	unguard;
}

/*-----------------------------------------------------------------------------
	Player spawning.
-----------------------------------------------------------------------------*/

//
// Find an available camera actor in the level and return it, or spawn a new
// one if none are available.  Returns actor number or NULL if none are
// available.
//
void ULevel::SpawnViewActor( UViewport* Viewport )
{
	guard(ULevel::SpawnViewActor);
	check(Engine->Client);
	check(Viewport->Actor==NULL);

	// Find an existing camera actor.
	guard(FindExisting);
	for( INT iActor=0; iActor<Actors.Num(); iActor++ )
	{
		ACamera* P = Cast<ACamera>( Actors(iActor) );
		if ( P && !P->Player && (Viewport->GetFName()==P->Tag) ) 
		{
			Viewport->Actor = P;
			break;
		}
    }
	unguard;

	guard(SpawnNew);
    if( !Viewport->Actor )
	{
		// None found, spawn a new one and set default position.
		ACamera* NewCamera = (ACamera*)SpawnActor( ACamera::StaticClass(), NAME_None, FVector(-500,-300,+300), FRotator(0,0,0), NULL, 1 );
		Viewport->Actor = NewCamera;
		check(Viewport->Actor);
		Viewport->Actor->ViewTarget = NewCamera;
		NewCamera->Tag = Viewport->GetFName();
	}
	unguard;

	// Set the new actor's properties.
	guard(SetProperties);
	if ( !Viewport->Actor->PlayerInput )
	{
		Viewport->Actor->eventInitInputSystem();
		if ( !Viewport->Actor->PlayerInput )
		Viewport->Actor->PlayerInput = Cast<UPlayerInput>(StaticConstructObject(UPlayerInput::StaticClass(), Viewport->Actor ));
	}
	Viewport->Actor->SetFlags( RF_NotForClient | RF_NotForServer );
	Viewport->Actor->ClearFlags( RF_Transactional );
	Viewport->Actor->Player		= Viewport;
	Viewport->Actor->ShowFlags	= SHOW_Frame | SHOW_MovingBrushes | SHOW_Volumes | SHOW_Actors | SHOW_Brush | SHOW_StaticMeshes | SHOW_Terrain | SHOW_Backdrop | SHOW_SelectionHighlight | SHOW_Coronas | SHOW_Particles | SHOW_BSP | SHOW_FluidSurfaces | SHOW_Projectors;
	Viewport->Actor->RendMap    = REN_DynLight;
	unguard;

	// Set the zone.
	Viewport->Actor->SetZone( 0, 1 );

	unguard;
}

//
// Spawn an actor for gameplay.
//
struct FAcceptInfo
{
	AActor*			Actor;
	FString			Name;
	TArray<FString> Parms;
	FAcceptInfo( AActor* InActor, const TCHAR* InName )
	: Actor( InActor ), Name( InName ), Parms()
	{}
};
APlayerController* ULevel::SpawnPlayActor( UPlayer* Player, ENetRole RemoteRole, const FURL& URL, FString& Error )
{
	guard(ULevel::SpawnPlayActor);
	Error=TEXT("");

	// Get package map.
	UPackageMap*    PackageMap = NULL;
	UNetConnection* Conn       = Cast<UNetConnection>( Player );
	if( Conn )
		PackageMap = Conn->PackageMap;

	// Make the option string.
	TCHAR Options[1024]=TEXT("");
	for( INT i=0; i<URL.Op.Num(); i++ )
	{
		appStrncat( Options, TEXT("?"), ARRAY_COUNT(Options) );
		appStrncat( Options, *URL.Op(i), ARRAY_COUNT(Options) );
	}

	// Tell UnrealScript to log in.
	INT SavedActorCount = Actors.Num();//oldver: Login should say whether to accept inventory.
	APlayerController* Actor = GetLevelInfo()->Game->eventLogin( *URL.Portal, Options, Error );
	if( !Actor )
	{
		debugf( NAME_Warning, TEXT("Login failed: %s"), *Error);
		return NULL;
	}

	UBOOL AcceptInventory = (SavedActorCount!=Actors.Num());//oldver: Hack, accepts inventory iff actor was spawned.

	// Possess the newly-spawned player.
	Actor->SetPlayer( Player );
	debugf(TEXT("%s got player %s"),Actor->GetName(), Player->GetName());
	Actor->Role       = ROLE_Authority;
	Actor->RemoteRole = RemoteRole;
	// Stock 0x103b2530 stores 0x434cc80c: the named flags and bit 0x40000000, whose retail meaning is not known here
	// (SHOW_NoFallbackMaterials in the XMP list; the retail list has no fluid surface or projector flag set).
#if U2_RETAIL
	Actor->ShowFlags  = SHOW_Backdrop | SHOW_Actors | SHOW_StaticMeshes | SHOW_Terrain | SHOW_DistanceFog | SHOW_PlayerCtrl | SHOW_RealTime | SHOW_Coronas | SHOW_Particles | SHOW_BSP | 0x40000000;
#else
	Actor->ShowFlags  = SHOW_Backdrop | SHOW_Actors | SHOW_StaticMeshes | SHOW_Terrain | SHOW_DistanceFog | SHOW_Backdrop | SHOW_PlayerCtrl | SHOW_RealTime | SHOW_Coronas | SHOW_Particles | SHOW_BSP | SHOW_FluidSurfaces | SHOW_Projectors;
#endif
	Actor->RendMap	  = REN_DynLight;

#if U2_RETAIL
	if ( Actor->Pawn && !URL.HasOption(TEXT("load")) )
#else
	GetLevelInfo()->Game->eventPostLogin( Actor );

	if ( Actor->Pawn )
#endif
	{
		Actor->eventTravelPreAccept();
		Actor->Pawn->eventTravelPreAccept();

		// Any saved items?
		const TCHAR* Str = NULL;
		if( AcceptInventory )
		{
			const TCHAR* PlayerName = URL.GetOption( TEXT("NAME="), *FURL::DefaultName );
			if( PlayerName )
			{
				FString* FoundItems = TravelInfo.Find( PlayerName );
				if( FoundItems )
					Str = **FoundItems;
			}
			if( !Str && GetLevelInfo()->NetMode==NM_Standalone )
			{
				TMap<FString,FString>::TIterator It(TravelInfo);
				if( It )
					Str = *It.Value();
			}
		}

		// Handle inventory items.
		TCHAR ClassName[256], ActorName[256];
		TArray<FAcceptInfo> Accepted;
		while( Str && Parse(Str,TEXT("CLASS="),ClassName,ARRAY_COUNT(ClassName)) && Parse(Str,TEXT("NAME="),ActorName,ARRAY_COUNT(ActorName)) )
		{
			// Load class.
#if U2_RETAIL	// (stock 0x103b26d1: logged as Progress, which the ini suppresses)
			debugf( NAME_Progress, TEXT("Incoming travelling actor of class %s"), ClassName );
#else
			debugf( TEXT("Incoming travelling actor of class %s"), ClassName );//!!xyzzy
#endif
			FAcceptInfo* Accept=NULL;
			AActor* Spawned=NULL;
#if U2_RETAIL
			UClass* Class=StaticLoadClass( AActor::StaticClass(), NULL, ClassName, NULL, LOAD_NoWarn|LOAD_Quiet, PackageMap );
#else
			UClass* Class=StaticLoadClass( AActor::StaticClass(), NULL, ClassName, NULL, LOAD_NoWarn|LOAD_AllowDll, PackageMap );
#endif
			if( !Class )
			{
				debugf( NAME_Log, TEXT("SpawnPlayActor: Cannot accept travelling class '%s'"), ClassName );
			}
			else if( Class->IsChildOf(APawn::StaticClass()) )
			{
				Accept = new(Accepted)FAcceptInfo(Actor->Pawn,ActorName);
			}
			else if( (Spawned=SpawnActor( Class, NAME_None, Actor->Pawn->Location, Actor->Pawn->Rotation, NULL, 1,0,Actor->Pawn ))==NULL )
			{
				debugf( NAME_Log, TEXT("SpawnPlayActor: Failed to spawn travelling class '%s'"), ClassName );
			}
			else
			{
				debugf( NAME_Log, TEXT("SpawnPlayActor: Spawned travelling actor") );
				Accept = new(Accepted)FAcceptInfo(Spawned,ActorName);
			}

			// Save properties.
			TCHAR Buffer[256];
			ParseLine(&Str,Buffer,ARRAY_COUNT(Buffer),1);
			ParseLine(&Str,Buffer,ARRAY_COUNT(Buffer),1);
			while( ParseLine(&Str,Buffer,ARRAY_COUNT(Buffer),1) && appStrcmp(Buffer,TEXT("}"))!=0 )
				if( Accept )
					new(Accept->Parms)FString(Buffer);
		}

		// Import properties.
		for( INT i=0; i<Accepted.Num(); i++ )
		{
			// Parse all properties.
			for( INT j=0; j<Accepted(i).Parms.Num(); j++ )
			{
				const TCHAR* Ptr = *Accepted(i).Parms(j);
				while( *Ptr==' ' )
					Ptr++;
				TCHAR VarName[256], *VarEnd=VarName;
				while( appIsAlnum(*Ptr) || *Ptr=='_' )
					*VarEnd++ = *Ptr++;
				*VarEnd=0;
				INT Element=0;
				if( *Ptr=='[' )
				{
					Element=appAtoi(++Ptr);
					while( appIsDigit(*Ptr) )
						Ptr++;
					if( *Ptr++!=']' )
						continue;
				}
				if( *Ptr++!='=' )
					continue;
				for( TFieldIterator<UProperty,CLASS_IsAUProperty> It(Accepted(i).Actor->GetClass()); It; ++It )
				{
					if
					(	(It->PropertyFlags & CPF_Travel)
					&&	appStricmp( It->GetName(), VarName )==0 
					&&	Element<It->ArrayDim )
					{
						// Import the property.
						BYTE* Data = (BYTE*)Accepted(i).Actor + It->Offset + Element*It->ElementSize;
						UObjectProperty* Ref = Cast<UObjectProperty>( *It );
						if( Ref && Ref->PropertyClass->IsChildOf(AActor::StaticClass()) )
						{
							for( INT k=0; k<Accepted.Num(); k++ )
							{
								if( Accepted(k).Name==Ptr )
								{
									*(UObject**)Data = Accepted(k).Actor;
									break;
								}
							}
						}
						else It->ImportText( Ptr, Data, 0 );
					}
				}
			}
		}

		// Call travel-acceptance functions in reverse order to avoid inventory flipping.
		for( INT i=Accepted.Num()-1; i>=0; i-- )
			Accepted(i).Actor->eventTravelPreAccept();
		GetLevelInfo()->Game->eventAcceptInventory( Actor->Pawn );
		for( INT i=Accepted.Num()-1; i>=0; i-- )
			Accepted(i).Actor->eventTravelPostAccept();
		Actor->eventTravelPostAccept();
	}

	// Stock 0x103b2cd0: the game gives the default inventory only to a player that neither loads a saved game
	// nor travels with one.
#if U2_RETAIL
	GetLevelInfo()->Game->eventPostLogin( Actor, !URL.HasOption(TEXT("load")) && TravelInfo.Num()==0 );
#endif

	return Actor;
	unguard;
}

/*-----------------------------------------------------------------------------
	Level actor moving/placing.
-----------------------------------------------------------------------------*/

// FindSpot()
// Find a suitable nearby location to place a collision box.
// No suitable location will ever be found if Location is not a valid point inside the level 

#if U2_RETAIL
// CheckSlice() used by FindSpot()
// (Stock 0x103ae5b0, compared: the world is tested with SinglePointCheck(...,GetLevelInfo(),0) - the level and the
// terrain, no actors - where UT2004's code (below) has EncroachingWorldGeometry, whose MultiPointCheck keeps only
// the actors' hits; and when nothing is above, "push back up" moves up by the whole Down. No guard in the stock.)
UBOOL ULevel::CheckSlice( FVector& Location, FVector Extent, INT& bKeepTrying )
{
	FCheckResult Hit(1.f);
	FVector SliceExtent = Extent;
	SliceExtent.Z = 1.f;
	bKeepTrying = 0;

	if( SinglePointCheck( Hit, Location, SliceExtent, 0, GetLevelInfo(), 0 )==1 )
	{
		// trace down to find floor
		FVector Down = FVector(0.f,0.f,Extent.Z);
		SingleLineCheck( Hit, NULL, Location - 2.f*Down, Location, TRACE_World, SliceExtent );
		FVector FloorNormal = Hit.Normal;
		if ( !Hit.Actor || (Hit.Time > 0.5f) )
		{
			// assume ceiling was causing problem
			if ( !Hit.Actor )
				Location = Location - Down;
			else
				Location = Location - (2.f*Hit.Time-1.f) * Down + FVector(0.f,0.f,1.f);

			if( SinglePointCheck( Hit, Location, Extent, 0, GetLevelInfo(), 0 )==1 )
			{
				// push back up to ceiling, and return
				SingleLineCheck( Hit, NULL, Location + Down, Location, TRACE_World, Extent );
				if ( Hit.Actor )
					Location = Hit.Location;
				else
					Location = Location + Down;
				return 1;
			}
			else
			{
				// push out from floor, try to fit
				FloorNormal.Z = 0.f;
				Location = Location + FloorNormal * Extent.X;
				return SinglePointCheck( Hit, Location, Extent, 0, GetLevelInfo(), 0 )==1;
			}
		}
		else
		{
			// assume Floor was causing problem
			Location = Location + (0.5f-Hit.Time) * 2.f*Down + FVector(0.f,0.f,1.f);
			if( SinglePointCheck( Hit, Location, Extent, 0, GetLevelInfo(), 0 )==1 )
				return 1;
			else
			{
				// push out from floor, try to fit
				FloorNormal.Z = 0.f;
				Location = Location + FloorNormal * Extent.X;
				return SinglePointCheck( Hit, Location, Extent, 0, GetLevelInfo(), 0 )==1;
			}
		}
	}
	bKeepTrying = 1;
	return 0;
}

// (Stock 0x103aeaa0, compared: SinglePointCheck without actors as in CheckSlice; the half-slices are half the
// extent, tested from where the earlier ones moved Location; then the whole slice is checked with CheckSlice and
// the location pulled back along a line to the far side of the start: to the hit, or to the start itself.)
UBOOL ULevel::FindSpot(	FVector  Extent, FVector& Location )
{
	guard(ULevel::FindSpot);

	FCheckResult Hit(1.f);

	// check if fits at desired location
	if( SinglePointCheck( Hit, Location, Extent, 0, GetLevelInfo(), 0 )==1 )
		return 1;
	if( Extent==FVector(0.f,0.f,0.f) )
		return 0;

	FVector StartLoc = Location;

	// Check if slice fits
	INT bKeepTrying = 1;
	if ( CheckSlice(Location,Extent,bKeepTrying) )
		return 1;
	else if ( !bKeepTrying )
		return 0;

	// Try to fit half-slices (CheckSlice left Location as it was)
	FVector SliceExtent( 0.5f*Extent.X, 0.5f*Extent.Y, 1.f );
	INT NumFit = 0;
	for (INT i=-1;i<2;i+=2)
		for (INT j=-1;j<2;j+=2)
			if ( NumFit < 2 )
			{
				FLOAT OffsetY = j * Extent.Y * 0.5f;
				FLOAT OffsetX = i * Extent.X * 0.5f;
				if( SinglePointCheck( Hit, FVector(OffsetX + Location.X, OffsetY + Location.Y, Location.Z), SliceExtent, 0, GetLevelInfo(), 0 )==1 )
				{
					NumFit++;
					Location.X = OffsetX + Location.X;
					Location.Y = OffsetY + Location.Y;
				}
			}
	if ( NumFit == 0 )
		return 0;

	// find full-sized slice to check
	if ( NumFit == 1 )
		Location = 2.f * Location - StartLoc;
	if( !CheckSlice(Location,Extent,bKeepTrying) )
		return 0;

	// adjust toward center
	SingleLineCheck( Hit, NULL, 2.f * StartLoc - Location, Location, TRACE_World, Extent );
	if ( Hit.Actor )
		Location = Hit.Location;
	else
		Location = StartLoc;
	return 1;
	unguard;
}
#else
// CheckSlice() used by FindSpot()
UBOOL ULevel::CheckSlice( FVector& Location, FVector Extent, INT& bKeepTrying )
{
	guardSlow(ULevel::CheckSlice);
	FCheckResult Hit(1.f);
	FVector SliceExtent = Extent;
	SliceExtent.Z = 1.f;
	bKeepTrying = 0;

	if( !EncroachingWorldGeometry( Hit,Location, SliceExtent, 0, GetLevelInfo() ) )
	{
		// trace down to find floor
		FVector Down = FVector(0.f,0.f,Extent.Z);
		SingleLineCheck( Hit, NULL, Location - 2.f*Down, Location, TRACE_World, SliceExtent );
		FVector FloorNormal = Hit.Normal;
		if ( !Hit.Actor || (Hit.Time > 0.5f) )
		{
			// assume ceiling was causing problem
			if ( !Hit.Actor )
				Location = Location - Down; 
			else
				Location = Location - (2.f*Hit.Time-1.f) * Down + FVector(0.f,0.f,1.f);

			if( !EncroachingWorldGeometry( Hit,Location, Extent, 0, GetLevelInfo() ) )
			{
				// push back up to ceiling, and return
				SingleLineCheck( Hit, NULL, Location + Down, Location, TRACE_World, Extent );
				if ( Hit.Actor )
					Location = Hit.Location;
				return true;
			}
			else
			{
				// push out from floor, try to fit
				FloorNormal.Z = 0.f;
				Location = Location + FloorNormal * Extent.X;
				return ( !EncroachingWorldGeometry( Hit,Location, Extent, 0, GetLevelInfo() ) );
			}
		}
		else
		{
			// assume Floor was causing problem
			Location = Location + (0.5f-Hit.Time) * 2.f*Down + FVector(0.f,0.f,1.f);
			if( !EncroachingWorldGeometry( Hit,Location, Extent, 0, GetLevelInfo() ) )
				return true;
			else
			{
				// push out from floor, try to fit
				FloorNormal.Z = 0.f;
				Location = Location + FloorNormal * Extent.X;
				return ( !EncroachingWorldGeometry( Hit,Location, Extent, 0, GetLevelInfo() ) );
			}
		}
	}
	bKeepTrying = 1;
	return false;
	unguardSlow;
}

UBOOL ULevel::FindSpot(	FVector  Extent, FVector& Location )
{
	guard(ULevel::FindSpot);

	FCheckResult Hit(1.f);

	// check if fits at desired location
	if( !EncroachingWorldGeometry( Hit,Location, Extent, 0, GetLevelInfo() ) )
		return true;
	if( Extent==FVector(0.f,0.f,0.f) )
		return false;

	FVector StartLoc = Location;

	// Check if slice fits
	INT bKeepTrying = 1;
	if ( CheckSlice(Location,Extent,bKeepTrying) )
		return true;
	else if ( !bKeepTrying )
		return false;

	// Try to fit half-slices
	Location = StartLoc;
	FVector SliceExtent = 0.5f * Extent;
	SliceExtent.Z = 1.f;
	INT NumFit = 0;
	for (INT i=-1;i<2;i+=2)
		for (INT j=-1;j<2;j+=2)
			if ( NumFit < 2 )
			{
				FVector SliceOffset = FVector(0.55f*Extent.X*i, 0.55f*Extent.Y*j, 0.f);
				if ( !EncroachingWorldGeometry(Hit,StartLoc+SliceOffset, SliceExtent, 0, GetLevelInfo()) )
				{
					NumFit++;
					if ( GIsEditor )
					Location += 1.1f * SliceOffset;
					else
						Location += SliceOffset;
				}
			}
	if ( NumFit == 0 )
		return false;

	// find full-sized slice to check
	if ( NumFit == 1 )
		Location = 2.f * Location - StartLoc;
	SingleLineCheck( Hit, NULL, Location, StartLoc, TRACE_World );
	if ( Hit.Actor )
		return false;

	if ( !EncroachingWorldGeometry(Hit,Location, Extent, 0, GetLevelInfo()) )
	{
		// adjust toward center
		SingleLineCheck( Hit, NULL, StartLoc + 0.2f * (StartLoc - Location), Location, TRACE_World, Extent );
		if ( Hit.Actor )
			Location = Hit.Location;
		return true;
	}
	return false;
	unguard;
}
#endif

//
// Try to place an actor that has moved a long way.  This is for
// moving actors through teleporters, adding them to levels, and
// starting them out in levels.  The results of this function is independent
// of the actor's current location and rotation.
//
// If the actor doesn't fit exactly in the location specified, tries
// to slightly move it out of walls and such.
//
// Returns 1 if the actor has been successfully moved, or 0 if it couldn't fit.
//
// Updates the actor's Zone and PhysicsVolume.
//
// (Stock 0x103aee50.)
#if !U2_RETAIL
// (CE Engine.dll 0x1042e780) An actor without a base is not debased.
#endif
UBOOL ULevel::FarMoveActor( AActor* Actor, FVector DestLocation,  UBOOL test, UBOOL bNoCheck, UBOOL bAttachedMove )
{
	guard(ULevel::FarMoveActor);
	check(Actor!=NULL);
	if( (Actor->bStatic || !Actor->bMovable) && !GIsEditor )
		return 0;

	if( Actor->bCollideActors && Hash ) 
		Hash->RemoveActor( Actor );
#if !U2_RETAIL
    FVector prevLocation = Actor->Location;
#endif

	FVector newLocation = DestLocation;
	int result = 1;

	if (!bNoCheck && (Actor->bCollideWorld || (Actor->bCollideWhenPlacing && (GetLevelInfo()->NetMode != NM_Client))) ) 
		result = FindSpot( Actor->GetCylinderExtent(), newLocation );

	if (result && !test && !bNoCheck)
		result = !CheckEncroachment( Actor, newLocation, Actor->Rotation, 1);
#if !U2_RETAIL
    if( prevLocation != Actor->Location && !test ) // CheckEncroachment moved this actor (teleported), we're done
    {
        // todo: ensure the actor was placed back into the collision hash
        //debugf(TEXT("CheckEncroachment moved this actor, we're done!"));
        //farMoveStackCnt--;
        return result;
    }
#endif
	
	if( result )
	{
		//move based actors and remove base unles this farmove was done as a test
		if ( !test )
		{
			Actor->bJustTeleported = true;
#if U2_RETAIL
			if ( !bAttachedMove )
#else
			if ( !bAttachedMove && Actor->Base )
#endif
				Actor->SetBase(NULL);
			for ( INT i=0; i<Actor->Attached.Num(); i++ )
#if !U2_RETAIL
				if ( Actor->Attached(i) && (Actor->Attached(i)->AttachmentBone == NAME_None) )
				{
#endif
				FarMoveActor(Actor->Attached(i),
					newLocation + Actor->Attached(i)->Location - Actor->Location,false,bNoCheck,true);
#if !U2_RETAIL
				}
		}

		// Bit nasty this, but just in case FarMoveActor has triggered an event that has
		// re-inserted the Actor into the Octree (eg. called FarMoveActor again), we make
		// sure the Actor is not in the Octree before changing its location.
		if(Actor->IsInOctree())
		{
			//debugf(TEXT("FarMoveActor: Actor (%s) still in Octree. Removing."), Actor->GetName());
			Hash->RemoveActor( Actor );
#endif
		}
		Actor->Location = newLocation;
	}

	if( Actor->bCollideActors && Hash ) 
		Hash->AddActor( Actor );

	// Set the zone after moving, so that if a PhysicsVolumeChange or ActorEntered/ActorEntered message
	// tries to move the actor, the hashing will be correct.
	if( result )
		Actor->SetZone( test,0 );

	if ( !test )
#if !U2_RETAIL
	{	
#endif
		Actor->ClearRenderData();
#if !U2_RETAIL
	}
#endif

	return result;
	unguard;
}

//
// Tries to move the actor by a movement vector.  If no collision occurs, this function 
// just does a Location+=Move.
//
// Assumes that the actor's Location is valid and that the actor
// does fit in its current Location. Assumes that the level's 
// Dynamics member is locked, which will always be the case during
// a call to ULevel::Tick; if not locked, no actor-actor collision
// checking is performed.
//
// If bTest is true, the actor is moved without notification (Touch, UnTouch, bump).
//
// (Stock 0x103af160: Epic's of build 829 - Unreal Tournament 2003's source has it nearly so - with Legend's
// offset on terrain.)
//
#if U2_RETAIL
// A vector the stock MoveActor keeps in its stack frame (ebp-0x20): the end of the collision test, then the final
// delta, the encroachment test's location, the last attached actor's turn motion. APawn::stepUp reads that stack
// slot again as a vector it does not always set (UnPhysic.cpp): this holds what the last MoveActor left there.
FVector GRetailMoveActorFrame(0.f,0.f,0.f);

// What a MoveActor call leaves in GRetailMoveActorFrame: its own copy, kept whatever the calls inside it do.
struct FRetailMoveActorFrame
{
	FVector V;
	FRetailMoveActorFrame() : V(GRetailMoveActorFrame) {}
	~FRetailMoveActorFrame() { GRetailMoveActorFrame = V; }
};
#else
// (CE Engine.dll 0x1042ec00) A conglomerate's part that is not a vehicle moves with its base by its attachment matrix.
#endif
UBOOL ULevel::MoveActor
(
	AActor*			Actor,
	FVector			Delta,
	FRotator		NewRotation,
	FCheckResult&	Hit,
	UBOOL			bTest,
	UBOOL			bIgnorePawns,
	UBOOL			bIgnoreBases,
	UBOOL			bNoFail
)
{
	guard(ULevel::MoveActor);
	check(Actor!=NULL);
#if U2_RETAIL
	FRetailMoveActorFrame Frame;
#endif
#if U2_RETAIL
	Hit = FCheckResult(1.f);
#endif
	if( (Actor->bStatic || !Actor->bMovable) && !GIsEditor )
		return 0;

	// Skip if no vector.
#if U2_RETAIL
	if( Delta.IsNearlyZero() )
#else
	UBOOL bRelevantAttachments = (Actor->Attached.Num() != 0);
	if ( bRelevantAttachments )
	{
		bRelevantAttachments = false;
		for ( INT i=0; i<Actor->Attached.Num(); i++ )
			if ( Actor->Attached(i) && Actor->Attached(i)->AttachmentBone == NAME_None )
			{
				bRelevantAttachments = true;
				break;
			}
	}

	// Skip if no vector.
	if( Delta.IsZero() )
#endif
	{
		if( NewRotation==Actor->Rotation )
#if !U2_RETAIL
		{
#endif
			return 1;

		// (only the rotation changes, and it does not change what the actor collides with)
#if U2_RETAIL
		if( !Actor->Attached.Num() && (!Actor->bBlockActors || Actor->DrawType!=DT_StaticMesh || Actor->bNoStaticMeshCollide) )
#else
		}
		if( !bRelevantAttachments && Actor->GetPrimitive()->UseCylinderCollision(Actor) )
#endif
		{
#if U2_RETAIL
			if( Actor->bCollideActors && Hash )
				Hash->RemoveActor( Actor );
#endif
			Actor->Rotation = NewRotation;
#if !U2_RETAIL
			if ( !bTest )
			{
#endif
			Actor->UpdateRelativeRotation();
#if U2_RETAIL
			if( Actor->bCollideActors && Hash )
				Hash->AddActor( Actor );
			if ( !bTest )
#endif
				Actor->ClearRenderData();
#if !U2_RETAIL
			}
#endif
			return 1;
		}
	}

	// Set up.
#if U2_RETAIL
	NumMoves++;
	clock(MoveCycles);
#else
	if ( !bRelevantAttachments && !Actor->bCollideActors && !Actor->bCollideWorld )
	{
		Actor->Location += Delta;
		if ( !bTest )
		{
			Actor->ClearRenderData();
		}
		if ( NewRotation == Actor->Rotation )
			return 1;
		Actor->Rotation = NewRotation;
		if ( !bTest )
		{
			Actor->UpdateRelativeRotation();
		}
		return 1;
	}

	// Set up.

	GStats.DWORDStats(GEngineStats.STATS_Game_NumMoves)++;
	clock(GStats.DWORDStats(GEngineStats.STATS_Game_MoveCycles));
#endif
	FMemMark Mark(GMem);
#if !U2_RETAIL
	Hit = FCheckResult(1.f);
#endif
	FLOAT DeltaSize;
	FVector DeltaDir;
	if( Delta.IsNearlyZero() )
	{
		DeltaSize = 0;
		DeltaDir = Delta;
	}
	else
	{
#if U2_RETAIL
		DeltaSize = appStoredFloat( Delta.Size() );
#else
		DeltaSize = Delta.Size();
#endif
		DeltaDir       = Delta/DeltaSize;
	}
	FLOAT TestAdjust	   = 2.f;
#if U2_RETAIL
	// (Stock 0x103af38f: the test delta stored before the location is added to it.)
	FVector TestDelta( appStoredFloat( (DOUBLE)Delta.X + 2.0*DeltaDir.X ), appStoredFloat( (DOUBLE)Delta.Y + 2.0*DeltaDir.Y ),
		appStoredFloat( (DOUBLE)Delta.Z + 2.0*DeltaDir.Z ) );
#else
	FVector TestDelta      = Delta + TestAdjust * DeltaDir;
#endif
	INT     MaybeTouched   = 0;
	FCheckResult* FirstHit = NULL;
#if !U2_RETAIL
	UBOOL doEncroachTouch = 1;
#endif

	// Perform movement collision checking if needed for this actor.
	if((Actor->bCollideActors || Actor->bCollideWorld) && 
		!Actor->IsEncroacher() && 
		(DeltaSize != 0.f) )
	{
#if !U2_RETAIL
		doEncroachTouch = 0;
#endif
		// Check collision along the line.
		BYTE TraceFlags = 0;
		if ( Actor->bCollideActors )
		{
			if ( !bIgnorePawns )
				TraceFlags |= TRACE_Pawns;
			TraceFlags |= TRACE_Others | TRACE_Volumes;
		}
		if ( Actor->bCollideWorld )
			TraceFlags |= TRACE_World;
#if U2_RETAIL
		Frame.V = Actor->Location + TestDelta;
#endif
		FirstHit = MultiLineCheck
		(
			GMem,
			Actor->Location + TestDelta,
			Actor->Location,
			Actor->GetCylinderExtent(),
			Actor->bCollideWorld  ? GetLevelInfo() : NULL,
			TraceFlags,
			Actor
		);

		// Handle first blocking actor.
		if( Actor->bCollideWorld || Actor->bBlockActors || Actor->bBlockPlayers )
		{
			for( FCheckResult* Test=FirstHit; Test; Test=Test->GetNext() )
			{
#if U2_RETAIL
				if( (bIgnorePawns && !Test->Actor->bStatic && (Test->Actor->IsA(APawn::StaticClass()) || Test->Actor->IsA(ADecoration::StaticClass())))
				||	(bIgnoreBases && Actor->IsBasedOn(Test->Actor))
				||	Test->Actor->IsBasedOn(Actor) )
					continue;
#else
				if( (!bIgnoreBases || !Actor->IsBasedOn(Test->Actor)) && !Test->Actor->IsBasedOn(Actor) )
				{
#endif
				MaybeTouched = 1;
				if( Actor->IsBlockedBy(Test->Actor) )
				{
					Hit = *Test;
					break;
#if !U2_RETAIL
					}
#endif
				}
			}
		}
	}

	// Attenuate movement.
	FVector FinalDelta = Delta;
	if( Hit.Time < 1.f && !bNoFail )
	{
		// Fix up delta, given that TestDelta = Delta + TestAdjust.
#if U2_RETAIL
		DOUBLE FinalDeltaSize = ((DOUBLE)TestAdjust + DeltaSize) * Hit.Time;
#else
		FLOAT FinalDeltaSize = (DeltaSize + TestAdjust) * Hit.Time;
#endif
		if ( FinalDeltaSize <= TestAdjust)
		{
			FinalDelta = FVector(0.f,0.f,0.f);
			Hit.Time = 0.f;
		}
		else
		{
#if U2_RETAIL
			// (Stock 0x103af60c: each part of TestDelta times the time stored before twice the direction is taken
			// off; the size unrounded.)
			FinalDelta = FVector( (FLOAT)((DOUBLE)appStoredFloat( (DOUBLE)TestDelta.X*Hit.Time ) - 2.0*DeltaDir.X ),
				(FLOAT)((DOUBLE)appStoredFloat( (DOUBLE)TestDelta.Y*Hit.Time ) - 2.0*DeltaDir.Y ),
				(FLOAT)((DOUBLE)appStoredFloat( (DOUBLE)TestDelta.Z*Hit.Time ) - 2.0*DeltaDir.Z ) );
			Hit.Time   = (FinalDeltaSize - TestAdjust) / DeltaSize;
#else
			FinalDelta = TestDelta * Hit.Time - TestAdjust * DeltaDir;
			Hit.Time   = (FinalDeltaSize - TestAdjust) / DeltaSize;
#endif
		}
#if U2_RETAIL
		Frame.V = FinalDelta;
#endif
	}

	// Abort if encroachment declined.
#if U2_RETAIL
	if( !bTest && !bNoFail && Actor->IsA(AMover::StaticClass()) && Actor->bCollideActors && CheckEncroachment( Actor, Frame.V = Actor->Location + FinalDelta, NewRotation, 0 ) )
#else
	if( !bTest && !bNoFail && Actor->IsEncroacher() && CheckEncroachment( Actor, Actor->Location + FinalDelta, NewRotation, doEncroachTouch ) )
#endif
	{
#if U2_RETAIL
		unclock(MoveCycles);
#else
		unclock(GStats.DWORDStats(GEngineStats.STATS_Game_MoveCycles));
#endif
		Mark.Pop();
		return 0;
	}

	// Update the location.
	if( Actor->bCollideActors && Hash )
		Hash->RemoveActor( Actor );

	// (Legend) Standing on terrain that is not steep, the actor's TerrainZOffset comes on top.
#if U2_RETAIL
	if( Hit.Actor && Hit.Actor->IsA(ATerrainInfo::StaticClass()) && Hit.Normal.Z > 0.707 )
		FinalDelta.Z += Actor->TerrainZOffset;
#endif

	Actor->Location += FinalDelta;
	FRotator OldRotation = Actor->Rotation;
	Actor->Rotation  = NewRotation;
#if U2_RETAIL
	if( Actor->bCollideActors && Hash )
		Hash->AddActor( Actor );
#endif

	// Move the based actors.
	if( (Actor->Attached.Num() > 0) && !bTest )
	{
		// Move base.
		FRotator ReducedRotation(0,0,0);
		FCoords Coords = GMath.UnitCoords / OldRotation;
		FCoords NewCoords = GMath.UnitCoords / NewRotation;
		if( OldRotation != Actor->Rotation )
			ReducedRotation = FRotator( ReduceAngle(Actor->Rotation.Pitch) - ReduceAngle(OldRotation.Pitch),
										ReduceAngle(Actor->Rotation.Yaw) - ReduceAngle(OldRotation.Yaw), 
										ReduceAngle(Actor->Rotation.Roll) - ReduceAngle(OldRotation.Roll) );
#if !U2_RETAIL
		FMatrix BaseTM = FRotationMatrix(Actor->Rotation) * FTranslationMatrix(Actor->Location);
#endif

		for( INT i=0; i<Actor->Attached.Num(); i++ )
		{
			AActor* Other = Actor->Attached(i);
			if ( Other )
			{
				FVector   RotMotion( 0, 0, 0 );
#if !U2_RETAIL
				FCheckResult OtherHit(1.f);

				if( (Other->bHardAttach && !Other->bBlockActors && !Other->bBlockPlayers)
					|| (Other->ConglomerateID && !Other->ConglomerateID->IsA(AVehicle::StaticClass())) )
				{
					FMatrix NewWorldTM = Other->HardRelMatrix * BaseTM;
					FVector NewWorldPos( NewWorldTM.M[3][0], NewWorldTM.M[3][1], NewWorldTM.M[3][2] );


					FRotator NewWorldRot = (GMath.UnitCoords * NewWorldTM.Coords()).OrthoRotation();

					MoveActor( Other, NewWorldPos - Other->Location, NewWorldRot, OtherHit, 0, 0, 1 );
				}
				else if ( Other->AttachmentBone == NAME_None )
				{
					FRotator finalRotation = Other->Rotation + ReducedRotation;
#endif
				if( OldRotation != Actor->Rotation )
				{
					// update player view rotation
#if U2_RETAIL
					APawn *P = Cast<APawn>(Other);
#else
					APawn *P = Other->IsAPawn() ? Cast<APawn>(Other): NULL;
					FLOAT ControllerRoll = 0;
#endif
					if( P && P->Controller )
#if !U2_RETAIL
						{
							ControllerRoll = P->Controller->Rotation.Roll;
#endif
						P->Controller->Rotation += ReducedRotation;
#if !U2_RETAIL
						}

						// If its a pawn, and its not a crawler, remove roll.
						if( P && !P->bCrawler )
						{
							finalRotation.Roll = Other->Rotation.Roll;
							if( P->Controller )
								P->Controller->Rotation.Roll = ControllerRoll;
						}
#endif

					// Handle rotation-induced motion.
					RotMotion = NewCoords.XAxis * (Coords.XAxis | Other->RelativeLocation)
						        + NewCoords.YAxis * (Coords.YAxis | Other->RelativeLocation)
						        + NewCoords.ZAxis * (Coords.ZAxis | Other->RelativeLocation)
						        - Other->RelativeLocation;
#if U2_RETAIL
					Frame.V = RotMotion;
#endif
				}

				// move attached actor
#if U2_RETAIL
				FCheckResult OtherHit(1.f);
				MoveActor( Other, FinalDelta + RotMotion, Other->Rotation + ReducedRotation, OtherHit, 0, 0, 1 );
#else
					MoveActor( Other, FinalDelta + RotMotion, finalRotation, OtherHit, 0, 0, 1 );
				}

				if ( !bNoFail && Other->IsBlockedBy(Actor) )
				{
					// check if encroached
					FCheckResult TestHit(1.f);
					UBOOL bStillEncroaching = Other->IsVolumeBrush() 
								? Other->GetPrimitive()->PointCheck( TestHit, Other, Actor->Location, Actor->GetCylinderExtent(), 0 )==0
								: Actor->GetPrimitive()->PointCheck( TestHit, Actor, Other->Location, Other->GetCylinderExtent(), 0 )==0;

					// if encroachment declined, move back to old location
					if ( bStillEncroaching && Actor->eventEncroachingOn(Other) )
					{
						Actor->Location -= FinalDelta;
						Actor->Rotation = OldRotation;
						if( Actor->bCollideActors && Hash )
							Hash->AddActor( Actor );
						for( INT j=0; j<Actor->Attached.Num(); j++ )
							if ( Actor->Attached(j) )
								MoveActor( Actor->Attached(j), -1.f * FinalDelta, Actor->Attached(j)->Rotation, OtherHit, 0, 0, 1 );
						Mark.Pop();
						unclock(GStats.DWORDStats(GEngineStats.STATS_Game_MoveCycles));
						return 0;
#endif
			}
		}
	}
#if !U2_RETAIL
		}
	}

	// Update the location.

	// update relative location of this actor
	if ( !bTest && !Actor->bOnlyDrawIfAttached )
	{
#endif

	// update relative location of this actor
	if ( Actor->Base && (Actor->AttachmentBone == NAME_None) )
		Actor->RelativeLocation = Actor->Location - Actor->Base->Location;
	if ( OldRotation != Actor->Rotation )
		Actor->UpdateRelativeRotation();
#if !U2_RETAIL
	}
	if( Actor->bCollideActors && Hash )
		Hash->AddActor( Actor );

#ifdef WITH_KARMA
	// If this actor has a Karma Model, but has no dynamics body and it is not Static,
	// then update its transform from the Unreal actor.
	// This allows moving movers/players etc. to have Karma collision.
	
	McdModelID model = Actor->getKModel();
	if(model && !McdModelGetBody(model) && !Actor->bStatic)
	{
		MeMatrix4Ptr modelTM = McdModelGetTransformPtr(model);
		KU2METransform(modelTM, Actor->Location, Actor->Rotation);

		if(McdGeometryGetTypeId(McdModelGetGeometry(model)) != kMcdGeometryTypeNull)
			McdModelUpdate(model);
	}
#endif
#endif

	// Handle bump and touch notifications.
	if( !bTest )
	{
		// Notify first bumped actor unless it's the level or the actor's base.
		if( Hit.Actor && !Hit.Actor->bWorldGeometry && !Actor->IsBasedOn(Hit.Actor) )
		{
			// Notify both actors of the bump.
			Hit.Actor->NotifyBump(Actor);
			Actor->NotifyBump(Hit.Actor);
		}

		// Handle Touch notifications.
		if( MaybeTouched || !Actor->bBlockActors || !Actor->bBlockPlayers )
			for( FCheckResult* Test=FirstHit; Test && Test->Time<Hit.Time; Test=Test->GetNext() )
			{
				if
#if U2_RETAIL
				(	!Test->Actor->IsBasedOn(Actor)
				&&	(!bIgnoreBases || !Actor->IsBasedOn(Test->Actor))
				&&	(!Actor->IsBlockedBy(Test->Actor)) )
#else
				(	(!bIgnoreBases || !Actor->IsJoinedTo(Test->Actor))
				&&	(!Actor->IsBlockedBy(Test->Actor)) 
				&&  Actor != Test->Actor)
#endif
					Actor->BeginTouch( Test->Actor );
			}

		// UnTouch notifications.
		for( int i=0; i<Actor->Touching.Num(); )
		{
			if( Actor->Touching(i) && !Actor->IsOverlapping(Actor->Touching(i)) )
				Actor->EndTouch( Actor->Touching(i), 0 );
			else
				i++;
		}
	}

	// Set actor zone.
	Actor->SetZone( bTest,0 );
	Mark.Pop();
	if ( !bTest )
#if !U2_RETAIL
	{	
#endif
		Actor->ClearRenderData();

	// Return whether we moved at all.
#if U2_RETAIL
	unclock(MoveCycles);
#else
	}

	// Return whether we moved at all.
	unclock(GStats.DWORDStats(GEngineStats.STATS_Game_MoveCycles));
#endif

	return Hit.Time>0.f;
	unguardf((TEXT("%s "),Actor->GetName()));
}

void AActor::NotifyBump(AActor *Other)
{
	eventBump(Other);
}

void APawn::NotifyBump(AActor *Other)
{
	guardSlow(APawn::NotifyBump);
	if ( !Controller || !Controller->eventNotifyBump(Other) )
		eventBump(Other);
	unguardSlow;
}
/*-----------------------------------------------------------------------------
	Encroachment.
-----------------------------------------------------------------------------*/

//
// Check whether Actor is encroaching other actors after a move, and return
// 0 to ok the move, or 1 to abort it.
//
// (Stock 0x103afe20: Epic's of build 829; only movers push.)
#if !U2_RETAIL
// (CE Engine.dll 0x10430500) An actor whose IgnoreEncroachingMovement event says so is not pushed.
#endif
UBOOL ULevel::CheckEncroachment
(
	AActor*		Actor,
	FVector		TestLocation,
	FRotator	TestRotation,
	UBOOL		bTouchNotify
)
{
	guard(ULevel::CheckEncroachment);
	check(Actor);

	// If this actor doesn't need encroachment checking, allow the move.
	if( !Actor->bCollideActors && 
		!Actor->bBlockActors && 
		!Actor->bBlockPlayers && 
#if U2_RETAIL
		!Actor->IsMovingBrush() )
#else
		!Actor->IsEncroacher() )
#endif
		return 0;

	// set up matrices for calculating movement caused by mover rotation
	FMatrix WorldToLocal, TestLocalToWorld;
#if U2_RETAIL
	if ( Actor->IsMovingBrush() )
#else
	if ( Actor->IsEncroacher() )
#endif
	{
		WorldToLocal = Actor->WorldToLocal();
		FVector RealLocation = Actor->Location;
		FRotator RealRotation = Actor->Rotation;
		Actor->Location = TestLocation;
		Actor->Rotation = TestRotation;
		TestLocalToWorld = Actor->LocalToWorld();
		Actor->Location = RealLocation;
		Actor->Rotation = RealRotation;
	}

	// Query the mover about what he wants to do with the actors he is encroaching.
	FMemMark Mark(GMem);
#if U2_RETAIL
	FCheckResult* FirstHit = Hash ? Hash->ActorEncroachmentCheck( GMem, Actor, TestLocation, TestRotation, 0 ) : NULL;	
#else
	FCheckResult* FirstHit = Hash ? Hash->ActorEncroachmentCheck( GMem, Actor, TestLocation, TestRotation, TRACE_AllColliding, 0 ) : NULL;	
#endif
	for( FCheckResult* Test = FirstHit; Test!=NULL; Test=Test->GetNext() )
	{
		if
		(	Test->Actor!=Actor
		&&	Test->Actor!=GetLevelInfo()
#if U2_RETAIL
		&&  !Test->Actor->IsBasedOn(Actor)
#else
		&&  !Test->Actor->IsJoinedTo(Actor)
#endif
		&&	Actor->IsBlockedBy( Test->Actor ) )
		{
			UBOOL bStillEncroaching = true;

			// Actors can be pushed by movers.
#if U2_RETAIL
			if ( Actor->IsMovingBrush() && !Test->Actor->IsMovingBrush() )
#else
			if ( Actor->IsEncroacher() && !Test->Actor->IsEncroacher() && !Test->Actor->eventIgnoreEncroachingMovement(Actor) )
#endif
			{
				// check if mover can safely push encroached actor
				// Move test actor away from mover
				FVector MoveDir = TestLocation - Actor->Location;
#if !U2_RETAIL
				FVector OldLoc = Test->Actor->Location;
				FVector Dest = Test->Actor->Location + MoveDir;
#endif
				if ( TestRotation != Actor->Rotation )
				{
					FVector TestLocalLoc = WorldToLocal.TransformFVector(Test->Actor->Location);
					// multiply X 1.5 to account for max bounding box center to colliding edge dist change
#if U2_RETAIL
					MoveDir = 1.5f * (TestLocalToWorld.TransformFVector(TestLocalLoc) - Test->Actor->Location); 
#else
					MoveDir += 1.5f * (TestLocalToWorld.TransformFVector(TestLocalLoc) - Test->Actor->Location); 
#endif
				}
				Test->Actor->moveSmooth(MoveDir);

				// see if mover still encroaches test actor
				// Save actor's location and rotation.
				Exchange( TestLocation, Actor->Location );
				Exchange( TestRotation, Actor->Rotation );

				FCheckResult TestHit(1.f);
				bStillEncroaching = Test->Actor->IsVolumeBrush() 
							? Test->Actor->GetPrimitive()->PointCheck( TestHit, Test->Actor, Actor->Location, Actor->GetCylinderExtent(), 0 )==0
							: Actor->GetPrimitive()->PointCheck( TestHit, Actor, Test->Actor->Location, Test->Actor->GetCylinderExtent(), 0 )==0;

				// Restore actor's location and rotation.
				Exchange( TestLocation, Actor->Location );
				Exchange( TestRotation, Actor->Rotation );

				if ( !bStillEncroaching ) //push test actor back toward brush
				{
					FVector realLoc = Actor->Location;
					Actor->Location = TestLocation;
					MoveActor( Test->Actor, -1.f * MoveDir, Test->Actor->Rotation, TestHit );
					Actor->Location = realLoc;
				}
			}
			if ( bStillEncroaching && Actor->eventEncroachingOn(Test->Actor) )
			{
				Mark.Pop();
				return 1;
			}
		}
	}

	// If bTouchNotify, send Touch and UnTouch notifies.
	if( bTouchNotify )
	{
		// UnTouch notifications.
		for( int i=0; i<Actor->Touching.Num(); )
		{
			if( Actor->Touching(i) && !Actor->IsOverlapping(Actor->Touching(i)) )
				Actor->EndTouch( Actor->Touching(i), 0 );
			else
				i++;
		}
	}

	// Notify the encroached actors but not the level.
	for( FCheckResult* Test = FirstHit; Test; Test=Test->GetNext() )
		if
		(	Test->Actor!=Actor
#if U2_RETAIL
		&&  !Test->Actor->IsBasedOn(Actor)
#else
		&&  !Test->Actor->IsJoinedTo(Actor)
#endif
		&&	Test->Actor!=GetLevelInfo() )
		{ 
			if( Actor->IsBlockedBy(Test->Actor) ) 
				Test->Actor->eventEncroachedBy(Actor);
			else if( bTouchNotify )
				Actor->BeginTouch( Test->Actor );
		}
							
	Mark.Pop();

	// Ok the move.
	return 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	SinglePointCheck.
-----------------------------------------------------------------------------*/

//
// Check for nearest hit.
// Return 1 if no hit, 0 if hit.
//
UBOOL ULevel::SinglePointCheck
(
	FCheckResult&	Hit,
	FVector			Location,
	FVector			Extent,
	DWORD			ExtraNodeFlags,
	ALevelInfo*		Level,
	UBOOL			bActors
)
{
	guard(ULevel::SinglePointCheck);
	FMemMark Mark(GMem);
	FCheckResult* Hits = MultiPointCheck( GMem, Location, Extent, ExtraNodeFlags, Level, bActors );
	if( !Hits )
	{
		Mark.Pop();
		return 1;
	}
	Hit = *Hits;
	for( Hits = Hits->GetNext(); Hits!=NULL; Hits = Hits->GetNext() )
		if( (Hits->Location-Location).SizeSquared() < (Hit.Location-Location).SizeSquared() )
			Hit = *Hits;
	Mark.Pop();
	return 0;
	unguard;
}

/* 
  EncroachingWorldGeometry
  return true if Extent encroaches on level, terrain, or bWorldGeometry actors
*/
UBOOL ULevel::EncroachingWorldGeometry
(
	FCheckResult&	Hit,
	FVector			Location,
	FVector			Extent,
	DWORD			ExtraNodeFlags,
	ALevelInfo*		Level
)
{
	guard(ULevel::EncroachingWorldGeometry);



	FMemMark Mark(GMem);
#if U2_RETAIL
	FCheckResult* Hits = MultiPointCheck( GMem, Location, Extent, ExtraNodeFlags, Level, true );	// (stock 0x103acbb0)
#else
	FCheckResult* Hits = MultiPointCheck( GMem, Location, Extent, ExtraNodeFlags, Level, true, true, true );
#endif
	if ( !Hits )
	{
		Mark.Pop();
		return false;
	}
	Hit = *Hits;
	Mark.Pop();
	return true;
	unguard;
}

/*-----------------------------------------------------------------------------
	MultiPointCheck.
-----------------------------------------------------------------------------*/

// (Stock 0x103b0700.)
#if U2_RETAIL
FCheckResult* ULevel::MultiPointCheck( FMemStack& Mem, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors )
#else
FCheckResult* ULevel::MultiPointCheck( FMemStack& Mem, FVector Location, FVector Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors, UBOOL bOnlyWorldGeometry, UBOOL bSingleResult )
#endif
{
	guard(ULevel::MultiPointCheck);
	FCheckResult* Result=NULL;
#if !U2_RETAIL
	if(this->bShowPointChecks && GTempLineBatcher)
	{
		// Draw box showing extent of point check.
		GTempLineBatcher->AddBox(FBox(Location-Extent, Location+Extent), FColor(0, 128, 255));
	}

	INT		StartCycles = appCycles();
#endif

	// Check with level.
	if( Level )
	{
		FCheckResult TestHit(1.f);
		if( Level->GetLevel()->Model->PointCheck( TestHit, NULL, Location, Extent, 0 )==0 )
		{
			// Hit.
#if U2_RETAIL
			TestHit.GetNext() = NULL;
#else
			TestHit.GetNext() = Result;
#endif
			Result            = new(Mem)FCheckResult(TestHit);
			Result->Actor     = Level;
#if !U2_RETAIL
			if ( bSingleResult )
			{
				GStats.DWORDStats(GEngineStats.STATS_Game_MPCheckCycles) += (appCycles() - StartCycles);
				return Result;
			}
#endif
		}
	}

	// check with terrain.
	guard(CheckWithTerrain);
	for( INT z=0;z<64;z++ )
	{
		AZoneInfo* Z = GetZoneActor(z);
		if( Z && Z->bTerrainZone ) 
		{
			for( INT t=0;t<Z->Terrains.Num();t++ )
			{
				// (the retail terrain's checks answer whether they hit)
				FCheckResult	TestHit(1.0f);
#if U2_RETAIL
				if( Z->Terrains(t)->PointCheck( TestHit, Location, Extent, 0 ) )
#else
				if( Z->Terrains(t)->PointCheck( TestHit, Location, Extent )==0 )
#endif
				{
					FPointRegion HitRegion = Model->PointRegion( GetLevelInfo(), TestHit.Location );
					if( HitRegion.Zone == Z )
					{
						TestHit.GetNext() = Result;
						Result            = new(Mem)FCheckResult(TestHit);
						Result->Actor	  = Z->Terrains(t);
#if !U2_RETAIL
						if( bSingleResult )
						{
							GStats.DWORDStats(GEngineStats.STATS_Game_MPCheckCycles) += (appCycles() - StartCycles);
							return Result;
						}
#endif
					}
				}
			}
		}
	}
	unguard;

	// Check with actors.
	if( bActors && Hash )
#if U2_RETAIL
		Result = Hash->ActorPointCheck( Mem, Location, Extent, TRACE_AllColliding, ExtraNodeFlags, 0 );
#else
		Result = Hash->ActorPointCheck( Mem, Location, Extent, 
							bOnlyWorldGeometry ? TRACE_World : TRACE_AllColliding,
							ExtraNodeFlags, bSingleResult );

	GStats.DWORDStats(GEngineStats.STATS_Game_MPCheckCycles) += (appCycles() - StartCycles);
#endif

	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	SingleLineCheck.
-----------------------------------------------------------------------------*/

//
// Trace a line and return the first hit actor (Actor->bWorldGeometry means hit the world geomtry).
//
UBOOL ULevel::SingleLineCheck
(
	FCheckResult&	Hit,
	AActor*			SourceActor,
	const FVector&	End,
	const FVector&	Start,
	DWORD           TraceFlags,
	FVector			Extent
)
{
	guard(ULevel::SingleLineCheck);

	// Get list of hit actors.
	FMemMark Mark(GMem);
    
	TraceFlags = TraceFlags | TRACE_SingleResult; 
	FCheckResult* FirstHit = MultiLineCheck
	(
		GMem,
		End,
		Start,
		Extent,
		(TraceFlags&TRACE_Level) ? GetLevelInfo() : NULL,
		TraceFlags,
		SourceActor
	);

	FCheckResult* Check;
	for( Check = FirstHit; Check!=NULL; Check=Check->GetNext() )
	{
		// (Stock 0x103b0a00.) Skip the source actor and its owners.
#if U2_RETAIL
		UBOOL bOwnHit = 0;
		for( AActor* A=SourceActor; A; A=A->Owner )
			if( A == Check->Actor )
			{
				bOwnHit = 1;
				break;
			}
		if( bOwnHit )
			continue;
#endif

		// Skip skybox geometry when raytracing for shadows
		if( (Check->Actor==GetLevelInfo()) && (TraceFlags&TRACE_ShadowCast) && (Model->Surfs(Model->Nodes(Check->Item).iSurf).PolyFlags&PF_FakeBackdrop) )
			continue;

		break;
	}
	if( Check )
#if !U2_RETAIL
	{
#endif
		Hit = *Check;
#if !U2_RETAIL
	}
#endif
	else
	{
		Hit.Time = 1.f;
#if !U2_RETAIL
		Hit.Actor = NULL;
#endif
#if U2_RETAIL
		// (Stock 0x103b0b18: no hit also clears Hit.Actor. Without it a caller that reuses its FCheckResult kept the
		// actor of an earlier check: AActor::execVisibleCollidingActors skipped M11's colonist as "behind Mover228",
		// which the line to an earlier victim had hit, so HurtRadius never reached it.)
		Hit.Actor = NULL;
#endif
	}

	Mark.Pop();
	return Check==NULL;
	unguard;
}

#if U2_RETAIL
#if 1 //NEW (mdf) trace debug support (also check for "collision" with certain visible, non-colliding actors
// An actor to whose hits the stock line checks (here and in FCollisionHash::ActorLineCheck) can be cut down: a
// global at 0x10641ffc of the stock DLL, which nothing in the code read so far sets.
AActor* GRetailLineCheckActor = NULL;

static UBOOL IncludeInVisibleNonCollidingTraces( AActor* A, AActor* SourceActor, DWORD TraceFlags, const FVector& Start )
{
	// NOTE: actors like pickups and triggers have bCollideActors but get filterered out in ShouldTrace
	if( !A ||											// invalid
		A->bHidden ||									// invisible
		A->bDeleteMe || 								// deleted
		A->ShouldTrace( SourceActor, TraceFlags ) ||	// already traced
		A->DrawType == DT_None || 						// not being drawn
		A->DrawType == DT_Brush || 						// ignore brushes
		A->DrawType == DT_Custom ||						// ignore particle systems
		A->IsA(ALight::StaticClass()) ) 				// ignore lights
		return false;

	FVector Delta = A->Location - Start;

	if( Abs(Delta.Z) <= A->CollisionHeight && Delta.Size2D() <= A->CollisionRadius )
		return false;									// inside actor

	return true;
}
#endif
#else
static UBOOL IncludeInVisibleNonCollidingTraces( AActor* A, AActor* SourceActor, DWORD TraceFlags, const FVector& Start )
{
	// NOTE: actors like pickups and triggers have bCollideActors but get filterered out in ShouldTrace
	if( !A ||											// invalid
		A->bHidden ||									// invisible
		A->bDeleteMe || 								// deleted
		A->ShouldTrace( SourceActor, TraceFlags ) ||	// already traced
		A->DrawType == DT_None || 						// not being drawn
		A->DrawType == DT_Brush || 						// ignore brushes
		A->DrawType == DT_Custom ||						// ignore particle systems
		A->IsA(ALight::StaticClass()) ) 				// ignore lights
		return false;

	FVector Delta = A->Location - Start;

	if( Abs(Delta.Z) <= A->CollisionHeight && Delta.Size2D() <= A->CollisionRadius )
		return false;									// inside actor

	return true;
}
#endif

/*-----------------------------------------------------------------------------
	MultiLineCheck.
-----------------------------------------------------------------------------*/

// (Stock 0x103b0b80: terrain first, then the level, then the actors; four of the level's counters time it.)
FCheckResult* ULevel::MultiLineCheck
(
	FMemStack&		Mem,
	FVector			End,
	FVector			Start,
	FVector			Extent,
	ALevelInfo*		LevelInfo,
	DWORD			TraceFlags,
	AActor*			SourceActor
)
{
	guard(ULevel::MultiLineCheck);
#if U2_RETAIL
	clock( TraceCycles[0] );
#else
	clock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceCycles) ); //NEW (mdf) stats
#endif

	INT NumHits=0;
	FCheckResult Hits[64];
#if !U2_RETAIL
	if(this->bShowLineChecks && Extent.IsZero() && GTempLineBatcher)
	{
		GTempLineBatcher->AddLine(Start, End, FColor(0, 255, 128));
		
	}
	else if(this->bShowExtentLineChecks && !Extent.IsZero() && GTempLineBatcher)
	{
		GTempLineBatcher->AddLine(Start, End, FColor(0, 255, 255));
		GTempLineBatcher->AddBox(FBox(End-Extent, End+Extent), FColor(0, 255, 255));
	}
#endif

	FLOAT Dilation = 1.f;
	FVector OriginalEnd = End;

	// check with terrain.
#if U2_RETAIL
	clock( TraceCycles[1] );
#else
	clock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceLevelCycles) ); //NEW (mdf) stats
	guard(CheckWithLevel);
	if( (TraceFlags & TRACE_Level) && LevelInfo && LevelInfo->GetLevel()->Model->LineCheck( Hits[NumHits], NULL, End, Start, Extent, 0, TraceFlags )==0 )
	{
		Hits[NumHits].Actor = LevelInfo;
		FLOAT Dist = (Hits[NumHits].Location - Start).Size();
		Hits[NumHits].Time *= Dilation;
		Dilation = ::Min(1.f, Hits[NumHits].Time * (Dist + 5)/(Dist+0.0001f));
		End = Start + (OriginalEnd - Start) * Dilation;
		//OLD (mdf) not used? WorldNum = NumHits;
		NumHits++;
	}
	unguard;
	unclock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceLevelCycles) ); //NEW (mdf) stats
	if ( NumHits && (TraceFlags & TRACE_StopAtFirstHit) )
		goto SortList;

	// check with terrain.
	clock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceTerrainCycles) ); //NEW (mdf) stats
#endif
	guard(CheckWithTerrain);
	// Terrain self-shadowing is kinda slow and doesn't look that good.
#if U2_RETAIL
	if ( (TraceFlags & TRACE_Level) && !(TraceFlags&TRACE_ShadowCast) )
#else
	if ( (TraceFlags & TRACE_Level) )// && !(TraceFlags&TRACE_ShadowCast) )
#endif
	{
		for( INT z=0;z<64;z++ )
		{
			AZoneInfo* Z = GetZoneActor(z);
			if( Z && Z->bTerrainZone ) 
			{
				for( INT t=0;t<Z->Terrains.Num();t++ )
				{
					// (the retail terrain's checks answer whether they hit)
#if U2_RETAIL
					if( !Z->Terrains(t)->bNonColliding && Z->Terrains(t)->LineCheck( Hits[NumHits], End, Start, Extent, 0 ) )
#else
					if( Z->Terrains(t)->LineCheck( Hits[NumHits], End, Start, Extent, TraceFlags, 0 )==0 )
#endif
					{
						FPointRegion HitRegion = Model->PointRegion( GetLevelInfo(), Hits[NumHits].Location );
						if( HitRegion.Zone == Z )
						{
							Hits[NumHits].Actor = Z->Terrains(t);
							Hits[NumHits].Time *= Dilation;
							FLOAT Dist = (Hits[NumHits].Location - Start).Size();
							Dilation = ::Min(1.f, Hits[NumHits].Time * (Dist + 20.f)/(Dist+0.0001f));
							End = Start + (OriginalEnd - Start) * Dilation;
							NumHits++;
						}
					}
				}
			}
		}
	}
	unguard;
#if U2_RETAIL
	unclock( TraceCycles[1] );
#else
	unclock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceTerrainCycles) ); //NEW (mdf) stats
#endif

	if ( NumHits && (TraceFlags & TRACE_StopAtFirstHit) )
		goto SortList;

	// Check for collision with the level, and cull by the end point for speed.
#if U2_RETAIL
	clock( TraceCycles[2] );
	guard(CheckWithLevel);
	if( (TraceFlags & TRACE_Level) && LevelInfo && LevelInfo->GetLevel()->Model->LineCheck( Hits[NumHits], NULL, End, Start, Extent, 0, TraceFlags )==0 )
	{
		Hits[NumHits].Actor = LevelInfo;
		FLOAT Dist = (Hits[NumHits].Location - Start).Size();
		Hits[NumHits].Time *= Dilation;
		Dilation = ::Min(1.f, Hits[NumHits].Time * (Dist + 5)/(Dist+0.0001f));
		End = Start + (OriginalEnd - Start) * Dilation;
		NumHits++;
	}
	unguard;
	unclock( TraceCycles[2] );

	if ( NumHits && (TraceFlags & TRACE_StopAtFirstHit) )
		goto SortList;

	// Check with actors.
	clock( TraceCycles[3] );
#else
	clock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceActorCycles) );  //NEW (mdf) stats
#endif
	guard(CheckWithActors);
	if( (TraceFlags & TRACE_Hash) && Hash )
	{
		for( FCheckResult* Link=Hash->ActorLineCheck( Mem, End, Start, Extent, TraceFlags, 0, SourceActor ); Link && NumHits<ARRAY_COUNT(Hits); Link=Link->GetNext() )
		{
			Link->Time *= Dilation;
			Hits[NumHits++] = *Link;
#if U2_RETAIL
			if( GRetailLineCheckActor && Link->Actor != GRetailLineCheckActor )
				break;
#endif
		}
	}
	unguard;
#if U2_RETAIL
	unclock( TraceCycles[3] );

	if( (NumHits <= 0 || !(TraceFlags & TRACE_StopAtFirstHit)) && (TraceFlags & TRACE_VisibleNonColliding) )
#else
	unclock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceActorCycles) );  //NEW (mdf) stats

	if( NumHits > 0 && (TraceFlags & TRACE_StopAtFirstHit) )
	  goto SortList;

	if( TraceFlags & TRACE_VisibleNonColliding )
#endif
	{
		// also check for "collision" with certain visible, non-colliding actors
		guard(TraceVisibleNonColliding);
		for( INT iActor=0; iActor<Actors.Num(); iActor++ )
		{
			AActor* Other = Actors(iActor);
			if( IncludeInVisibleNonCollidingTraces( Other, SourceActor, TraceFlags, Start ) )
			{
				// Check collision.
				FCheckResult Hit(0);
				if( !Other->GetPrimitive()->LineCheck( Hit, Other, End, Start, Extent, 0, TraceFlags ) )
				{
					FCheckResult* Link = new(Mem)FCheckResult(Hit);
					Link->Time *= Dilation;
					Hits[NumHits++] = *Link;
				}
			}
		}
		unguard;
	}

	// Sort the list.
SortList:
	FCheckResult* Result = NULL;
	if( NumHits )
	{
		appQsort( Hits, NumHits, sizeof(Hits[0]), (QSORT_COMPARE)CompareHits );
		Result = new(Mem,NumHits)FCheckResult;
		for( INT i=0; i<NumHits; i++ )
		{
			Result[i]      = Hits[i];
			Result[i].Next = (i+1<NumHits) ? &Result[i+1] : NULL;
		}
	}
#if U2_RETAIL
	unclock( TraceCycles[0] );
#else
	unclock( GStats.DWORDStats(GEngineStats.STATS_Game_TraceCycles) ); //NEW (mdf) stats
#endif
	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	ULevel zone functions.
-----------------------------------------------------------------------------*/

//
// Figure out which zone an actor is in, update the actor's iZone,
// and notify the actor of the zone change.  Skips the zone notification
// if the zone hasn't changed.
//

void AActor::SetZone( UBOOL bTest, UBOOL bForceRefresh )
{
	guard(AActor::SetZone);

	if( bDeleteMe )
		return;

	// If refreshing, init the actor's current zone.
	if( bForceRefresh )
	{
		// Init the actor's zone.
		Region = FPointRegion(Level);
	}

	// Find zone based on actor's location and see if it has changed.
	FPointRegion	NewRegion = GetLevel()->Model->PointRegion( Level, Location );

	if( NewRegion.Zone!=Region.Zone )
	{
		// Notify old zone info of actor leaving.
		if( !bTest )
		{
			Region.Zone->eventActorLeaving(this);
			eventZoneChange( NewRegion.Zone );
		}
		Region = NewRegion;
		if( !bTest )
			Region.Zone->eventActorEntered(this);
	}
	else Region = NewRegion;

	// update physics volume
	APhysicsVolume *NewVolume = Level->GetPhysicsVolume(Location,this,bCollideActors && !bTest && !bForceRefresh);
	if ( !bTest )
	{
		if ( NewVolume != PhysicsVolume )
		{
			if ( PhysicsVolume )
			{
				PhysicsVolume->eventActorLeavingVolume(this);
				eventPhysicsVolumeChange(NewVolume);
			}
			PhysicsVolume = NewVolume;
			PhysicsVolume->eventActorEnteredVolume(this);
		}
	}
	else
		PhysicsVolume = NewVolume;
	checkSlow(Region.Zone!=NULL);
	unguard;
}

void APhysicsVolume::SetZone( UBOOL bTest, UBOOL bForceRefresh )
{
	guard(APhysicsVolume::SetZone);

	if( bDeleteMe )
		return;

	// If refreshing, init the actor's current zone.
	if( bForceRefresh )
	{
		// Init the actor's zone.
		Region = FPointRegion(Level);
	}

	// Find zone based on actor's location and see if it has changed.
	FPointRegion	NewRegion = GetLevel()->Model->PointRegion( Level, Location );

	if( NewRegion.Zone!=Region.Zone )
	{
		// Notify old zone info of actor leaving.
		if( !bTest )
		{
			Region.Zone->eventActorLeaving(this);
			eventZoneChange( NewRegion.Zone );
		}
		Region = NewRegion;
		if( !bTest )
			Region.Zone->eventActorEntered(this);
	}
	else Region = NewRegion;

	PhysicsVolume = this;
	checkSlow(Region.Zone!=NULL);
	unguard;
}

void APawn::SetZone( UBOOL bTest, UBOOL bForceRefresh )
{
	guard(APawn::SetZone);

	if( bDeleteMe )
		return;

	// If refreshing, init the actor's current zone.
	if( bForceRefresh )
	{
		// Init the actor's zone.
		Region = FPointRegion(Level);
	}

	// Find zone based on actor's location and see if it has changed.
	FPointRegion NewRegion = GetLevel()->Model->PointRegion( Level, Location );

	if( NewRegion.Zone!=Region.Zone )
	{
		// Notify old zone info of player leaving.
		if( !bTest )
		{
			Region.Zone->eventActorLeaving(this);
			eventZoneChange( NewRegion.Zone );
		}
		Region = NewRegion;
		if( !bTest )
			Region.Zone->eventActorEntered(this);
	}
	else Region = NewRegion;

	// update physics volume
	APhysicsVolume *NewVolume = Level->GetPhysicsVolume(Location,this,bCollideActors && !bTest && !bForceRefresh);
	APhysicsVolume *NewHeadVolume = Level->GetPhysicsVolume(Location + FVector(0,0,BaseEyeHeight),this,bCollideActors && !bTest && !bForceRefresh);
	if ( NewVolume != PhysicsVolume )
	{
		if ( !bTest )
		{
			if ( PhysicsVolume )
			{
				PhysicsVolume->eventPawnLeavingVolume(this);
				eventPhysicsVolumeChange(NewVolume);
			}
			if ( Controller )
				Controller->eventNotifyPhysicsVolumeChange( NewVolume );
		}
		PhysicsVolume = NewVolume;
		if ( !bTest )
			PhysicsVolume->eventPawnEnteredVolume(this);
	}
	if ( NewHeadVolume != HeadVolume )
	{
		if ( !bTest && (!Controller || !Controller->eventNotifyHeadVolumeChange(NewHeadVolume)) )
			eventHeadVolumeChange(NewHeadVolume);
		HeadVolume = NewHeadVolume;
	}
	checkSlow(PhysicsVolume);
	checkSlow(Region.Zone!=NULL);
	unguard;
}

void ALevelInfo::SetZone( UBOOL bTest, UBOOL bForceRefresh )
{
	guard(ALevelInfo::SetZone);

	if( bDeleteMe )
		return;

	// handle levelinfo specially.
	Region = FPointRegion( Level );
	unguard;
}

// init actor volumes
void AActor::SetVolumes()
{
	guard(AActor::SetVolumes);

	for( INT i=0; i<GetLevel()->Actors.Num(); i++ )
	{
		AVolume *V = Cast<AVolume>(GetLevel()->Actors(i));
		if ( V )
		{
			if ( V->Encompasses(Location) )
			{
				if ( bCollideActors && V->bCollideActors )
				{
					V->Touching.AddItem(this);
					Touching.AddItem(V);
				}
				APhysicsVolume *P = Cast<APhysicsVolume>(V);
				if ( P && (P->Priority > PhysicsVolume->Priority) )
				{
					PhysicsVolume = P;
				}
			}
		}
	}

	unguard;
}

// Allow actors to initialize themselves on the C++ side
void AActor::PostBeginPlay()
{
	guard(AActor::PostBeginPlay);
	unguard;
}

void AVolume::SetVolumes()
{
	guard(AVolume::SetVolumes);
	unguard;
}

void ALevelInfo::SetVolumes()
{
	guard(ALevelInfo::SetVolumes);
	unguard;
}

APhysicsVolume* ALevelInfo::GetDefaultPhysicsVolume()
{
	guard(ALevelInfo::GetDefaultPhysicsVolume);

	if ( !PhysicsVolume )
	{
		PhysicsVolume = Cast<APhysicsVolume>(GetLevel()->SpawnActor(ADefaultPhysicsVolume::StaticClass()));
		check(PhysicsVolume);
		PhysicsVolume->Priority = -1000000;
		PhysicsVolume->bNoDelete = true;
	}
	return PhysicsVolume;
	unguard;
}

APhysicsVolume* ALevelInfo::GetPhysicsVolume(FVector Loc, AActor* A, UBOOL bUseTouch)
{
	guard(ALevelInfo::GetPhysicsVolume);
	APhysicsVolume *NewVolume = Level->GetDefaultPhysicsVolume();

	if ( A->Base && (A->AttachmentBone != NAME_None) && Cast<USkeletalMesh>(A->Base->Mesh) )
		return A->Base->PhysicsVolume ? A->Base->PhysicsVolume : NewVolume;
	if ( bUseTouch && A )
	{
		for ( INT i=0; i<A->Touching.Num(); i++ )
		{
			APhysicsVolume *V = Cast<APhysicsVolume>(A->Touching(i));
			if ( V && (V->Priority > NewVolume->Priority) && V->Encompasses(Loc) )
				NewVolume = V;
		}
	}
	else if ( GetLevel()->Hash )
				{
		FMemMark Mark(GMem);

		for( FCheckResult* Link=GetLevel()->Hash->ActorPointCheck( GMem, Loc, FVector(0.f,0.f,0.f), TRACE_Volumes, 0, 0); Link; Link=Link->GetNext() )
		{
			APhysicsVolume *V = Cast<APhysicsVolume>(Link->Actor);
			if ( V && (V->Priority > NewVolume->Priority) )
				NewVolume = V;
	}
		Mark.Pop();
	}
	return NewVolume;
	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

