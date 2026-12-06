/*=============================================================================
	UnReach.cpp: Reachspec creation and management

	These methods are members of the UReachSpec class, 

	Copyright 1997-2001 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Steven Polge 3/97
=============================================================================*/
#include "EnginePrivate.h"
#include "UnPath.h"

// (Stock 0x103f3790.)
#if U2_RETAIL
void UReachSpec::Init( FLOAT Radius, FLOAT Height, INT Flags )
#else
void UReachSpec::Init()
#endif
{
	guard(UReachSpec::Init);
	// Init everything here.
	Start = End = NULL;
#if U2_RETAIL
	Distance = 0;
	CollisionRadius = (INT)Radius;
	CollisionHeight = (INT)Height;
	reachFlags = Flags;
#else
	Distance = CollisionRadius = CollisionHeight = 0;
	reachFlags = 0;
	bPruned = 0;
	bForced = 0;
#endif
	MaxLandingVelocity = 0;
#if U2_RETAIL
	bPruned = 0;
	bProscribed = 0;
	bForced = 0;
#else
	unguard;
};


/* Path Color
returns the color to use when displaying this path in the editor
 */
FPlane UReachSpec::PathColor()
{
	guard(UReachSpec::MonsterPath);

	if ( reachFlags & R_FORCED ) // yellow for forced paths
		return FPlane(1.f, 1.f, 0.f, 0.f);

	if ( reachFlags & R_PROSCRIBED ) // red is reserved for proscribed paths
		return FPlane(1.f, 0.f, 0.f, 0.f);

	if ( reachFlags & R_SPECIAL )
		return FPlane(1.f,0.f,1.f, 0.f);	// purple path = special (lift or teleporter)

	if ( reachFlags & R_LADDER )
		return FPlane(1.f,0.5f, 1.f,0.f);	// light purple = ladder

	if ( (CollisionRadius >= MAXCOMMONRADIUS) && (CollisionHeight >= MINCOMMONHEIGHT)
			&& !(reachFlags & R_FLY) )
		return FPlane(1.f,1.f,1.f,0.f);  // white path = very wide

	if ( (CollisionRadius >= COMMONRADIUS) && (CollisionHeight >= MINCOMMONHEIGHT)
			&& !(reachFlags & R_FLY) )
		return FPlane(0.f,1.f,0.f,0.f);  // green path = wide

	return FPlane(0.f,0.f,1.f,0.f); // blue path = narrow
	unguard;
}

int UReachSpec::BotOnlyPath()
{
	guard(UReachSpec::BotOnlyPath);

	return ( CollisionRadius < MINCOMMONRADIUS );
	
	unguard;
}
/* 
+ adds two reachspecs - returning the combined reachability requirements and total distance 
Note that Start and End are not set
*/
UReachSpec* UReachSpec::operator+ (const UReachSpec &Spec) const
{
	guard(UReachSpec::operator+);
	UReachSpec* Combined = ConstructObject<UReachSpec>(UReachSpec::StaticClass(),GetOuter(),NAME_None,RF_Public);
	
	Combined->CollisionRadius = Min(CollisionRadius, Spec.CollisionRadius);
	Combined->CollisionHeight = Min(CollisionHeight, Spec.CollisionHeight);
	Combined->reachFlags = (reachFlags | Spec.reachFlags);
	Combined->Distance = Distance + Spec.Distance;
	Combined->MaxLandingVelocity = ::Max(MaxLandingVelocity, Spec.MaxLandingVelocity);

	return Combined; 
#endif
	unguard;
}


/* Path Color
returns the color to use when displaying this path in the editor
 */

/* 
+ adds two reachspecs - returning the combined reachability requirements and total distance 
Note that Start and End are not set
*/
/* operator <=
Used for comparing reachspecs reach requirements
less than means that this has easier reach requirements (equal or easier in all categories,
does not compare distance, start, and end
*/
int UReachSpec::operator<= (const UReachSpec &Spec)
{
	guard(UReachSpec::operator<=);
	int result =  
		(CollisionRadius >= Spec.CollisionRadius) &&
		(CollisionHeight >= Spec.CollisionHeight) &&
		((reachFlags | Spec.reachFlags) == Spec.reachFlags) &&
		(MaxLandingVelocity <= ::Max(TESTSTANDARDFALLSPEED,Spec.MaxLandingVelocity));

	return result; 
	unguard;
}
#if !U2_RETAIL
int UReachSpec::operator== (const UReachSpec &Spec)
{
	guard(UReachSpec::operator ==);
	int result = (Distance == Spec.Distance) && 
		(CollisionRadius == Spec.CollisionRadius) &&
		(CollisionHeight == Spec.CollisionHeight) &&
		(reachFlags == Spec.reachFlags) &&
		((MaxLandingVelocity <= TESTSTANDARDFALLSPEED) == (Spec.MaxLandingVelocity <= TESTSTANDARDFALLSPEED));
	
	return result; 
	unguard;
}

void AScout::InitForPathing()
{
	guard(AScout::InitForPathing);

	Physics = PHYS_Walking;
	JumpZ = TESTJUMPZ; 
	bCanWalk = 1;
	bJumpCapable = 1;
	bCanJump = 1;
	bCanSwim = 1;
	bCanClimbLadders = 1;
	bCanFly = 0;
	GroundSpeed = TESTGROUNDSPEED;
	MaxFallSpeed = TESTMAXFALLSPEED;
	unguard;
}
#endif

/* operator ==
Used for comparing reachspecs for choosing the best one
does not compare start and end
*/

/* defineFor()
initialize the reachspec for a  traversal from start actor to end actor.
Note - this must be a direct traversal (no routing).
Returns 1 if the definition was successful (there is such a reachspec), and zero
if no definition was possible
*/

int UReachSpec::defineFor(ANavigationPoint *begin, ANavigationPoint *dest, APawn *ScoutPawn)
{
	guard(UReachSpec::defineFor);

	Start = begin;
	End = dest;
	AScout *Scout = Cast<AScout>(ScoutPawn);
	// (the stock code sets the scout up here: 0x103f3e90)
#if U2_RETAIL
	Scout->Physics = PHYS_Walking;
	Scout->JumpZ = 470.f;	// (the stock value; UnPath.h has XMP's TESTJUMPZ)
	Scout->bCanWalk = 1;
	Scout->bCanJump = 1;
	Scout->bCanSwim = 1;
	Scout->bCanClimbLadders = 1;
	Scout->bCanFly = 0;
	Scout->GroundSpeed = Scout->GetLevel()->GetLevelInfo()->PathsGroundSpeed;
	Scout->MaxFallSpeed = TESTMAXFALLSPEED;
#else
	Scout->InitForPathing();
#endif
	Start->PrePath();
	End->PrePath();
	debugf(TEXT("Define path from %s to %s"),begin->GetName(), dest->GetName());
	INT result = findBestReachable((AScout *)Scout);
	Start->PostPath();
	End->PostPath();
	return result;
	unguard;
}

/* findBestReachable()

  This is the function that determines what radii and heights of pawns are checked for setting up reachspecs

  Modify this function if you want a different set of parameters checked

  Note that reachable regions are also determined by this routine, so allow a wide max radius to be tested

  What is checked currently (in order):

	Crouched human (HUMANRADIUS, CROUCHEDHUMANHEIGHT)
	Standing human (HUMANRADIUS, HUMANHEIGHT)
	Small non-human
	Common non-human (COMMONRADIUS, COMMONHEIGHT)
	Large non-human (MAXCOMMONRADIUS, MAXCOMMONHEIGHT)

	Then, with the largest height that was successful, determine the reachable region

  TODO: it might be a good idea to look at what pawns are referenced by the level, and check for all their radii/height combos.
  This won't work for a UT type game where pawns are dynamically loaded

*/

INT UReachSpec::findBestReachable(AScout * Scout)
{
	guard(UReachSpec::findBestReachable);

	// if MINCOMMONRADIUS AND HEIGHT ARE SMALLER THAN HUMANRADIUS AND crouched HUMANHEIGHT, TRY THEM FIRST
	FVector TestPawnSize[7];
	if ( (MINCOMMONRADIUS < HUMANRADIUS) && (MINCOMMONHEIGHT < CROUCHEDHUMANHEIGHT) )
	{
		TestPawnSize[0] = FVector(MINCOMMONRADIUS, MINCOMMONHEIGHT, 0.f);
		TestPawnSize[1] = FVector(HUMANRADIUS,CROUCHEDHUMANHEIGHT, 0.f);
		TestPawnSize[2] = FVector(HUMANRADIUS,HUMANHEIGHT, 0.f);
	}
	else
	{
		TestPawnSize[0] = FVector(HUMANRADIUS,CROUCHEDHUMANHEIGHT, 0.f);
		if ( (MINCOMMONRADIUS < HUMANRADIUS) && (MINCOMMONHEIGHT < HUMANHEIGHT) )
		{
			TestPawnSize[1] = FVector(MINCOMMONRADIUS, MINCOMMONHEIGHT, 0.f);
			TestPawnSize[2] = FVector(HUMANRADIUS,HUMANHEIGHT, 0.f);
		}
		else
		{
			TestPawnSize[1] = FVector(HUMANRADIUS,HUMANHEIGHT, 0.f);
			TestPawnSize[2] = FVector(MINCOMMONRADIUS, MINCOMMONHEIGHT, 0.f);
		}
	}

	TestPawnSize[3] = FVector(COMMONRADIUS, MINCOMMONHEIGHT, 0.f);
	TestPawnSize[4] = FVector(COMMONRADIUS, COMMONHEIGHT, 0.f);
	TestPawnSize[5] = FVector(MAXCOMMONRADIUS, COMMONHEIGHT, 0.f);
	TestPawnSize[6] = FVector(MAXCOMMONRADIUS, MAXCOMMONHEIGHT, 0.f);

	// Crouched human (HUMANRADIUS, CROUCHEDHUMANHEIGHT)
	FLOAT bestRadius = TestPawnSize[0].X;
	FLOAT bestHeight = TestPawnSize[0].Y;
	Scout->SetCollisionSize( bestRadius, bestHeight );

	INT	success = PlaceScout( Scout );
	if ( success )
	{
		FCheckResult Hit(1.f);
		Scout->MaxLandingVelocity = 0.f;
		FVector ViewPoint = Start->Location;
		ViewPoint.Z += Start->CollisionHeight;
		Scout->GetLevel()->SingleLineCheck(Hit, Scout, End->Location, ViewPoint, TRACE_World);
		if ( Hit.Time != 1.f )
		{
			Scout->GetLevel()->SingleLineCheck(Hit, Scout, End->Location, Scout->Location, TRACE_World);
			if( Hit.Time!=1.f )
				return 0;
		}
		success = Scout->actorReachable(End,1,1); 
	}

	if ( !success )
		return 0; // No path at all

	MaxLandingVelocity = (int)(Scout->MaxLandingVelocity);
	reachFlags = success;

	// Find largest supported pawn size
	for ( INT i=1; i<7; i++ )
	{
		Scout->SetCollisionSize( TestPawnSize[i].X, TestPawnSize[i].Y );
		INT	success = PlaceScout( Scout );
		if ( success )
			success = Scout->actorReachable(End,1,1); 
		if ( success )
		{
			bestRadius = TestPawnSize[i].X;
			bestHeight = TestPawnSize[i].Y;
		}
		else
			break;
	}

	// init path based on results
	CollisionRadius = (INT) bestRadius;
	CollisionHeight = (INT) bestHeight;
	Distance = (int)(End->Location - Start->Location).Size(); 
	if ( reachFlags & R_SWIM )
		Distance = (INT) (Distance * SWIMCOSTMULTIPLIER);
	return 1; 
	unguard;
}

UBOOL UReachSpec::PlaceScout(AScout * Scout)
{
	guard(UReachSpec::PlaceScout);

	// try placing above and moving down
	FCheckResult Hit(1.f);
	UBOOL bSuccess = false;

	if ( Start->Base )
	{
		FVector Up(0.f,0.f, Scout->CollisionHeight - Start->CollisionHeight + ::Max(0.f, Scout->CollisionRadius - Start->CollisionRadius)); 
		if ( Scout->GetLevel()->FarMoveActor(Scout, Start->Location + Up) )
		{
			bSuccess = true;
			Scout->GetLevel()->MoveActor(Scout, -1.f * Up, Scout->Rotation, Hit);
		}
	}
	if ( !bSuccess && !Scout->GetLevel()->FarMoveActor(Scout, Start->Location) )
		return false;

	// if scout is walking, make sure it is on the ground
	if ( (Scout->Physics == PHYS_Walking) && !Scout->PhysicsVolume->bWaterVolume )
		Scout->GetLevel()->MoveActor(Scout, FVector(0,0,-1*Start->CollisionHeight), Scout->Rotation, Hit);
	return true;
	unguard;
}


#if U2_RETAIL
/*-----------------------------------------------------------------------------
	Showing the paths (retail, Legend's UnReachUtil.cpp): the reach specs as
	coloured lines and arrows, from the stock Engine.dll (0x103f37d0 to
	0x103f4ef4). ShowFlags: 1 normal specs, 2 proscribed, 4 pruned, 8 clip
	the lines.
-----------------------------------------------------------------------------*/
#include "FLineManager.h"

// Stock 0x105c93bc: the line list of the paths.
static INT GRetailPathsLineList = -1;

// Stock 0x1074f6c4 (an exec variable, its FExecVar at 0x1074f6c8): path tests log their tries.
EXECVAR(INT, PathsDebug, 0);

// Stock 0x103f3af0: whether the scout, at the given size, gets from the start to the end (and the path is not
// filtered out); the size index and the reach flags of a success are kept.
INT UReachSpec::TestReach( AScout* Scout, INT SizeIndex, FLOAT Radius, FLOAT Height, INT& OutSizeIndex, INT& OutReachFlags )
{
	guard(UReachSpec::TestReach);
	Scout->SetCollisionSize( Radius, Height );
	INT Reach = 0;
	if( PlaceScout( Scout ) )
	{
		Reach = Scout->actorReachable( End, 1, 1, 1440000.f );
		if( Reach )
		{
			if( !ShouldFilterPath( Reach ) )
			{
				OutSizeIndex = SizeIndex;
				OutReachFlags |= Reach;
			}
			else
				Reach = 0;
		}
	}
	if( PathsDebug )
		GLog->Logf( TEXT("  TestReach tried R=%0.1f H=%0.1f  %s"), Radius, Height, Reach ? TEXT("Success") : TEXT("Failed") );
	return Reach;
	unguard;
}

// Stock 0x103f37d0: whether the path is filtered out (ShowFlags 2, 8, 4: the start is not a ...; NavigationPoint
// bits 0x3f4 4, 8, 0x10).
INT UReachSpec::ShouldFilterPath( INT ShowFlags )
{
	BYTE Bits = *((BYTE*)Start + 0x3f4);
	if( (!(ShowFlags & 2) || (Bits & 4)) && (!(ShowFlags & 8) || (Bits & 8)) && (!(ShowFlags & 4) || (Bits & 0x10)) )
		return 0;
	return 1;
}

// Stock 0x103f3f90: the kinds of specs ShowFlags shows (1 the ordinary ones, 2 the proscribed, 4 the pruned).
INT UReachSpec::ShouldDraw( INT ShowFlags )
{
	if( !Start || !End )
		return 0;
	if( bPruned || bProscribed || !(ShowFlags & 1) )
	{
		if( bPruned )
		{
			if( !(ShowFlags & 4) )
				return 0;
		}
		else if( bProscribed )
		{
			if( !(ShowFlags & 2) )
				return 0;
		}
		else
			return 0;
	}
	return 1;
}

// Stock 0x103f4100: lifts, teleporters and warp zones.
INT UReachSpec::IsSpecialEndPoint( AActor* Actor )
{
	if( !Actor )
		return 0;
	if
	(	Actor->IsA(ALiftCenter::StaticClass())
	||	Actor->IsA(ALiftExit::StaticClass())
	||	Actor->IsA(ATeleporter::StaticClass())
	||	Actor->IsA(AWarpZoneMarker::StaticClass())
	)
		return 1;
	return 0;
}

// Stock 0x103f4160: forced, or a special move (reach flag 0x10), or between two special end points.
INT UReachSpec::IsSpecialReachSpec()
{
	if( bForced || (reachFlags & 0x10) )
		return 1;
	if( IsSpecialEndPoint( Start ) && IsSpecialEndPoint( End ) )
		return 1;
	return 0;
}

// Stock 0x103f41a0: the size class of the spec: 4 the level's largest path size (the last of PathSizes), 2 at
// least 34 by 70, 8 at least 28 by 54, 0x10 at least 28 by 32, else 1.
DWORD UReachSpec::GetReachSizeFlags( ULevel* Level )
{
	guard(UReachSpec::GetReachSizeFlags);
	ALevelInfo* Info = Level->GetLevelInfo();
	INT Num = Info->PathSizes.Num();
	FLOAT MaxHeight = 0.f;
	FLOAT MaxRadius = 0.f;
	if( Num > 0 )
	{
		MaxHeight = Info->PathSizes(Num-1).Height;
		MaxRadius = Info->PathSizes(Num-1).Radius;
	}
	if( MaxRadius <= (FLOAT)CollisionRadius && MaxHeight <= (FLOAT)CollisionHeight )
		return 4;
	if( (DOUBLE)CollisionRadius >= 34.0 && (DOUBLE)CollisionHeight >= 70.0 )
		return 2;
	if( (DOUBLE)CollisionRadius >= 28.0 && (DOUBLE)CollisionHeight >= 54.0 )
		return 8;
	if( (DOUBLE)CollisionRadius >= 28.0 && (DOUBLE)CollisionHeight >= 32.0 )
		return 0x10;
	return 1;
	unguard;
}

// Stock 0x103f4330: the spec's size class, whether the path is one way, and whether the way back (when there
// is one) has the same size and reach flags. Unless bQuiet, logs a way back the end's path list and the
// level's specs disagree about.
void UReachSpec::GetPathCharacteristics( ULevel* Level, DWORD& SizeFlags, INT& bOneWay, INT& bSameBothWays, INT bQuiet )
{
	guard(UReachSpec::GetPathCharacteristics);
	ANavigationPoint* EndNav = (ANavigationPoint*)End;
	SizeFlags = GetReachSizeFlags( Level );
	bOneWay = 1;
	bSameBothWays = 1;
	if( EndNav )
	{
		INT i;
		for( i=0; i<EndNav->PathList.Num(); i++ )
		{
			UReachSpec* Back = EndNav->PathList(i);
			if( !Back->bPruned && Back->End == Start )
			{
				if( Back->GetReachSizeFlags( Level ) != SizeFlags || Back->reachFlags != reachFlags )
					bSameBothWays = 0;
				bOneWay = 0;
				break;
			}
		}
		if( i >= EndNav->PathList.Num() )
		{
			INT Num = Level->GetLevelInfo()->ReachSpecs.Num();
			for( INT j=0; j<Num; j++ )
			{
				UReachSpec* Back = Level->GetLevelInfo()->ReachSpecs(j);
				if( Back->End == Start && Back->Start == End )
				{
					if( bProscribed )
					{
						bOneWay = 0;
						if( Back->GetReachSizeFlags( Level ) != SizeFlags || Back->reachFlags != reachFlags )
							bSameBothWays = 0;
					}
					break;
				}
			}
		}
	}
	if( !bQuiet )
	{
		if( !bOneWay )
		{
			if( !bProscribed )
			{
				INT i;
				for( i=0; i<Start->XLevel->GetLevelInfo()->ReachSpecs.Num(); i++ )
				{
					UReachSpec* Back = Start->XLevel->GetLevelInfo()->ReachSpecs(i);
					if( !Back->bPruned && Back->End == Start && Back->Start == End )
						break;
				}
				if( i >= Start->XLevel->GetLevelInfo()->ReachSpecs.Num() )
				{
					GLog->Logf( TEXT("UReachSpec::GetPathCharacteristics: %s-->%s is 2-way according to End PathList but no return reachspec found!!!"), Start->GetName(), End->GetName() );
					return;
				}
			}
		}
		else
		{
			for( INT i=0; i<Level->GetLevelInfo()->ReachSpecs.Num(); i++ )
			{
				UReachSpec* Back = Level->GetLevelInfo()->ReachSpecs(i);
				if( !Back->bPruned && Back->End == Start && Back->Start == End )
				{
					GLog->Logf( TEXT("UReachSpec::GetPathCharacteristics: %s --> %s is 1-way but found %s-->%s!!!"), Start->GetName(), End->GetName(), Back->Start->GetName(), Back->End->GetName() );
					break;
				}
			}
		}
	}
	unguard;
}

// Stock 0x103f46e0: the spec as a line (a two-way plain path, drawn once from the start with the greater name)
// or as arrows, coloured by its kind; the arrow's own colour tells its size class, more arrows its moves.
void UReachSpec::DrawReachSpec( ULevel* Level, INT ShowFlags )
{
	guard(UReachSpec::DrawReachSpec);
	DWORD SizeFlags;
	INT bOneWay, bSameBothWays;
	GetPathCharacteristics( Level, SizeFlags, bOneWay, bSameBothWays, 1 );

	FPlane IndicatorColor;
	if( bProscribed )				IndicatorColor = FPlane(1.f,0.f,1.f,0.f);
	else if( SizeFlags & 4 )		IndicatorColor = FPlane(0.f,1.f,0.f,0.f);
	else if( SizeFlags & 2 )		IndicatorColor = FPlane(0.f,0.5f,0.f,0.f);
	else if( SizeFlags & 8 )		IndicatorColor = FPlane(0.f,0.f,1.f,0.f);
	else if( SizeFlags & 0x30 )		IndicatorColor = FPlane(0.f,1.f,1.f,0.f);
	else							IndicatorColor = FPlane(1.f,0.f,0.f,0.f);

	UBOOL bSpecial = 0;
	FPlane LineColor;
	UBOOL bArrows;
	if( bPruned )
	{
		LineColor = FPlane(0.f,1.f,1.f,0.f);
		bArrows = bOneWay;
	}
	else if( bProscribed )
	{
		LineColor = FPlane(1.f,0.f,1.f,0.f);
		bArrows = bOneWay;
	}
	else if( IsSpecialReachSpec() )
	{
		bSpecial = 1;
		LineColor = FPlane(1.f,1.f,1.f,0.f);
		bArrows = bOneWay;
	}
	else if( (reachFlags & ~1) == 8 )
	{
		bSpecial = 1;
		LineColor = FPlane(1.f,0.5f,0.f,0.f);
		bArrows = bOneWay;
	}
	else if( (reachFlags & ~1) == 0x40 )
	{
		bSpecial = 1;
		LineColor = FPlane(1.f,1.f,1.f,0.f);
		bArrows = bOneWay;
	}
	else if( (reachFlags & 0x4e) || DisabledCount > 0 || ExtraCost > 0 || bSpecialPath || SpecialTeamNumber >= 0 )
	{
		bSpecial = 1;
		LineColor = FPlane(1.f,0.f,1.f,0.f);
		bArrows = bOneWay;
	}
	else if( bOneWay )
	{
		LineColor = FPlane(1.f,1.f,0.f,0.f);
		bArrows = 1;
	}
	else
	{
		LineColor = IndicatorColor;
		bArrows = 0;
	}

	if( !bArrows && bSameBothWays && !bSpecial && !bPruned )
	{
		if( Start->GetFName() > End->GetFName() )
		{
			check(LineColor == IndicatorColor);
			FLineManager::GetInstance()->AddLine( GRetailPathsLineList, Start->Location, End->Location, LineColor );
		}
		return;
	}

	INT ArrowOffset = (INT)(16.f - (Start->Location - End->Location).Size());
	FVector Offset(0.f,0.f,0.f);
	if( !bSameBothWays )
	{
		Offset = FVector(0.f,0.f,8.f);
		FLineManager::GetInstance()->AddLine( GRetailPathsLineList, Start->Location, Start->Location + FVector(0.f,0.f,8.f), LineColor );
	}
	FLineManager::GetInstance()->AddArrow( GRetailPathsLineList, Start->Location + Offset, End->Location, LineColor, IndicatorColor, (FLOAT)ArrowOffset, 2.f, 8.f );
	if( LineColor != FPlane(1.f,0.5f,0.f,0.f) && (reachFlags & 8) )
	{
		ArrowOffset += 8;
		FLineManager::GetInstance()->AddArrow( GRetailPathsLineList, Start->Location + Offset, End->Location, LineColor, FPlane(1.f,0.5f,0.f,0.f), (FLOAT)ArrowOffset, 2.f, 8.f );
	}
	if( (reachFlags & 0x4e) || DisabledCount > 0 || ExtraCost > 0 )
	{
		ArrowOffset += 8;
		FLineManager::GetInstance()->AddArrow( GRetailPathsLineList, Start->Location + Offset, End->Location, LineColor, FPlane(1.f,0.f,1.f,0.f), (FLOAT)ArrowOffset, 2.f, 8.f );
	}
	FPlane MoveColor;
	if( reachFlags & 2 )			MoveColor = FPlane(1.f,1.f,0.f,0.f);
	else if( reachFlags & 4 )		MoveColor = FPlane(0.f,1.f,1.f,0.f);
	else if( reachFlags & 0x40 )	MoveColor = FPlane(1.f,1.f,1.f,0.f);
	else
		return;
	ArrowOffset += 8;
	FLineManager::GetInstance()->AddArrow( GRetailPathsLineList, Start->Location + Offset, End->Location, LineColor, MoveColor, (FLOAT)ArrowOffset, 2.f, 8.f );
	unguard;
}

// Stock 0x103f3fe0 (no guard; the actor in ESI, the navigation point in EDI): whether a static actor's cylinder
// overlaps the navigation point's (heights first, then the distance in the horizontal plane).
static UBOOL PathsTestOverlaps( AActor* Other, ANavigationPoint* Nav )
{
	if( Nav->Location.Z - Nav->CollisionHeight > Other->Location.Z + Other->CollisionHeight )
		return 0;
	if( Nav->Location.Z + Nav->CollisionHeight < Other->Location.Z - Other->CollisionHeight )
		return 0;
	FLOAT Dist2D = FVector( Nav->Location.X - Other->Location.X, Nav->Location.Y - Other->Location.Y, 0.f ).Size();
	if( Nav->CollisionRadius + Other->CollisionRadius < Dist2D )
		return 0;
	return 1;
}

// Stock 0x103f40b0 (appQsort's compare for PathsTest2): the unpruned specs first, then by the start's name,
// then by the end's.
static QSORT_RETURN CDECL CompareReachSpecs( UReachSpec** A, UReachSpec** B )
{
	INT Result = (*A)->bPruned - (*B)->bPruned;
	if( Result == 0 )
	{
		Result = CompareObjectNames( (const UObject**)&(*A)->Start, (const UObject**)&(*B)->Start );
		if( Result == 0 )
			Result = CompareObjectNames( (const UObject**)&(*A)->End, (const UObject**)&(*B)->End );
	}
	return Result;
}

// Two navigation points too close together, as PathsTest1 reports them (once for both ways).
struct FPathsTestPair
{
	ANavigationPoint* A;
	ANavigationPoint* B;
};

// Stock 0x103f5770 (ULevel::Exec "PATHS TEST1"): the editor's check of the navigation points - points too close
// together (under 31.623 units), static colliding actors that overlap one, inventory spots without an item,
// each point's reach specs (CheckReachSpecsFor) and its height above the floor against the PathNode's
// CollisionHeight (between 0.9 and 1.1 times), with a summary when no single point is given. Returns the number
// of errors (1 when there is no point to test).
INT UReachSpec::PathsTest1( ULevel* Level, FOutputDevice& Ar, INT bVerbose, ANavigationPoint* OnlyNav )
{
	guard(UReachSpec::PathsTest1);

	INT NumProximityErrors = 0, NumHeightErrors = 0, NumReachErrors = 0;
	INT NumPathNodes = 0;
	FLOAT PathNodeHeights = 0.f, MinPathNodeHeight = 999999.9f, MaxPathNodeHeight = -999999.9f;
	ANavigationPoint* MinPathNode = NULL;
	ANavigationPoint* MaxPathNode = NULL;
	INT NumOtherNavs = 0;
	FLOAT OtherNavHeights = 0.f, MinOtherNavHeight = 999999.9f, MaxOtherNavHeight = -999999.9f;
	ANavigationPoint* MinOtherNav = NULL;
	ANavigationPoint* MaxOtherNav = NULL;
	INT NumNoFix = 0, NumInWater = 0, NumInventorySpots = 0, NumTotal = 0;
	TArray<FPathsTestPair> ClosePairs;

	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("PathsTest1 (%s) -- checking NavigationPoints (Target=%s)"), Level->GetOuter()->GetFullName(), OnlyNav ? OnlyNav->GetFullName() : TEXT("ALL") );
	Ar.Logf( TEXT(" ") );

	TArray<ANavigationPoint*> Navs;
	for( ANavigationPoint* Nav=Level->GetLevelInfo()->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if( !Nav->bDeleteMe && (!OnlyNav || Nav == OnlyNav) )
			Navs.AddItem( Nav );
	if( Navs.Num() == 0 )
	{
		Ar.Logf( TEXT("No applicable NavigationPoints in %s!"), Level->GetLevelInfo()->GetFullName() );
		return 1;
	}
	appQsort( &Navs(0), Navs.Num(), sizeof(ANavigationPoint*), (QSORT_COMPARE)CompareObjectNames );
	if( OnlyNav )
		bVerbose = 1;
	FLOAT PathNodeHeight = ((APathNode*)APathNode::StaticClass()->GetDefaultObject())->CollisionHeight;

	// Points too close together.
	for( INT i=0; i<Navs.Num(); i++ )
	{
		ANavigationPoint* Nav = Navs(i);
		if( Nav->bDeleteMe )
			continue;
		for( ANavigationPoint* Other=Level->GetLevelInfo()->NavigationPointList; Other; Other=Other->nextNavigationPoint )
		{
			if( Other->bDeleteMe || Nav == Other )
				continue;
			FLOAT Dist = (Nav->Location - Other->Location).Size();
			if( Dist < 31.623f )
			{
				UBOOL bReported = 0;
				for( INT j=0; j<ClosePairs.Num(); j++ )
					if( ClosePairs(j).A == Other && ClosePairs(j).B == Nav )
					{
						bReported = 1;
						break;
					}
				if( !bReported )
				{
					NumProximityErrors++;
					INT Index = ClosePairs.Add();
					ClosePairs(Index).A = Nav;
					ClosePairs(Index).B = Other;
					Ar.Logf( TEXT("WARNING: %s and %s are too close (%0.3f units < %0.3f)!"), Nav->GetName(), Other->GetName(), Dist, 31.623f );
				}
			}
		}
	}
	if( NumProximityErrors )
		Ar.Logf( TEXT(" ") );

	INT NumNotPlayerStarts = 0;
	for( ANavigationPoint* Nav=Level->GetLevelInfo()->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		if( !Nav->IsA(APlayerStart::StaticClass()) )
			NumNotPlayerStarts++;

	for( INT i=0; i<Navs.Num(); i++ )
	{
		FString TraceError, HeightError;
		NumTotal++;
		ANavigationPoint* Nav = Navs(i);
		UBOOL bInWater = 0;
		FLOAT Height = -1.f;

		if( Nav->IsA(AInventorySpot::StaticClass()) && !((AInventorySpot*)Nav)->markedItem )
			debugf( NAME_DevPath, TEXT("WARNING: InventorySpot %s has no associated item?"), Nav->GetName() );
		for( INT j=0; j<Level->Actors.Num(); j++ )
		{
			AActor* Other = Level->Actors(j);
			if( Other && Other != Nav && Other->bStatic && Other->bCollideActors && PathsTestOverlaps( Other, Nav ) )
				debugf( NAME_DevPath, TEXT("WARNING: %s intersects %s!"), Nav->GetName(), Other->GetName() );
		}
		NumReachErrors += CheckReachSpecsFor( Level, Ar, Nav, NumNotPlayerStarts );

		if( Nav->PhysicsVolume && Nav->PhysicsVolume->bWaterVolume )
			bInWater = 1;
		else if( !Nav->IsA(AInventorySpot::StaticClass()) )
		{
			Height = Nav->GetHeightAboveFloor( Level, 1, 0.f, 0 );
			if( Height < 0.f )
			{
				NumHeightErrors++;
				TraceError = TEXT("ERRTRACE");
			}
			else if( Height > PathNodeHeight * 1.1f )
			{
				NumHeightErrors++;
				HeightError = TEXT("TOO HIGH");
			}
			else if( Height < PathNodeHeight * 0.9f )
			{
				NumHeightErrors++;
				HeightError = TEXT("TOO LOW");
			}
		}

		if( bVerbose || TraceError.Len() || HeightError.Len() )
			Ar.Logf( TEXT("%-15s %7.3f %10s%10s%10s%10s"), Nav->GetName(), Height, bInWater ? TEXT("INWATER") : TEXT(""), Nav->bFindBase ? TEXT("NOFIX") : TEXT(""), *HeightError, *TraceError );

		if( Nav->bFindBase )
			NumNoFix++;
		else if( bInWater )
			NumInWater++;
		else if( Nav->IsA(AInventorySpot::StaticClass()) )
			NumInventorySpots++;
		else if( TraceError.Len() == 0 )
		{
			if( Nav->IsA(APathNode::StaticClass()) )
			{
				PathNodeHeights += Height;
				NumPathNodes++;
				if( Height > MaxPathNodeHeight )
				{
					MaxPathNodeHeight = Height;
					MaxPathNode = Nav;
				}
				if( Height < MinPathNodeHeight )
				{
					MinPathNodeHeight = Height;
					MinPathNode = Nav;
				}
			}
			else
			{
				OtherNavHeights += Height;
				NumOtherNavs++;
				if( Height > MaxOtherNavHeight )
				{
					MaxOtherNavHeight = Height;
					MaxOtherNav = Nav;
				}
				if( Height < MinOtherNavHeight )
				{
					MinOtherNavHeight = Height;
					MinOtherNav = Nav;
				}
			}
		}
	}
	if( NumHeightErrors || NumReachErrors )
		Ar.Logf( TEXT(" ") );

	INT NumErrors = NumReachErrors + NumHeightErrors + NumProximityErrors;
	if( !OnlyNav )
	{
		Ar.Logf( TEXT("total navigation points:          %d"), NumTotal );
		Ar.Logf( TEXT("nofix navigation points:          %d"), NumNoFix );
		Ar.Logf( TEXT("waterzone navigation points:      %d"), NumInWater );
		Ar.Logf( TEXT("inventory spots:                  %d"), NumInventorySpots );
		Ar.Logf( TEXT("# fixable path nodes:             %d"), NumPathNodes );
		Ar.Logf( TEXT("average pathnode height:          %0.3f"), NumPathNodes ? PathNodeHeights / NumPathNodes : 0.f );
		Ar.Logf( TEXT("minimum pathnode height:          %0.3f (%s)"), MinPathNodeHeight, MinPathNode ? MinPathNode->GetName() : TEXT("None?") );
		Ar.Logf( TEXT("maximum pathnode height:          %0.3f (%s)"), MaxPathNodeHeight, MaxPathNode ? MaxPathNode->GetName() : TEXT("None?") );
		Ar.Logf( TEXT("# fixable navigation points:      %d"), NumOtherNavs );
		Ar.Logf( TEXT("average navigationpoint height:   %0.3f"), NumOtherNavs ? OtherNavHeights / NumOtherNavs : 0.f );
		Ar.Logf( TEXT("minimum navigationpoint height:   %0.3f (%s)"), MinOtherNavHeight, MinOtherNav ? MinOtherNav->GetName() : TEXT("None?") );
		Ar.Logf( TEXT("maximum navigationpoint height:   %0.3f (%s)"), MaxOtherNavHeight, MaxOtherNav ? MaxOtherNav->GetName() : TEXT("None?") );
		Ar.Logf( TEXT(" ") );
		Ar.Logf( TEXT("Height Errors:                    %d"), NumHeightErrors );
		Ar.Logf( TEXT("Proximity Errors:                 %d"), NumProximityErrors );
		Ar.Logf( TEXT("Other Errors:                     %d"), NumHeightErrors );	// (sic: the stock prints the height errors again)
		Ar.Logf( TEXT("Total Errors:                     %d"), NumErrors );
		Ar.Logf( TEXT(" ") );
	}
	return NumErrors;
	unguard;
}

// Stock 0x103f60c0 (ULevel::Exec "PATHS TEST2 [VERBOSE] [PRUNED] [NAME=]"): the editor's report of the reach
// specs - bad ones (no start or end: marked pruned), each listed when verbose (the pruned ones under their own
// heading), each usable one checked (CheckReachSpecBetween), counts by size class and direction, the smallest,
// largest and average radius, height and distance, and the volume they span. Returns errors plus bad specs (1
// when there is no spec to test).
INT UReachSpec::PathsTest2( ULevel* Level, FOutputDevice& Ar, INT bVerbose, INT bPruned, ANavigationPoint* OnlyNav )
{
	guard(UReachSpec::PathsTest2);

	INT NumMax = 0, NumMed = 0, NumMin = 0;
	INT NumTwoWayMax = 0, NumTwoWayMed = 0, NumTwoWayMin = 0;
	INT NumOneWayMax = 0, NumOneWayMed = 0, NumOneWayMin = 0;
	INT NumSpecial = 0, NumOneWaySpecial = 0;
	INT NumPruned = 0, NumProscribed = 0, NumBad = 0, NumErrors = 0;
	FLOAT Volume = 0.f;
	DOUBLE RadiusSum = 0.0;
	INT MinRadiusIndex = -1, MaxRadiusIndex = -1, NumRadius = 0, MinRadius = 999999, MaxRadius = -999999;
	DOUBLE HeightSum = 0.0;
	INT MinHeightIndex = -1, MaxHeightIndex = -1, NumHeight = 0, MinHeight = 999999, MaxHeight = -999999;
	DOUBLE DistanceSum = 0.0;
	INT MinDistanceIndex = -1, MaxDistanceIndex = -1, NumDistance = 0, MinDistance = 999999, MaxDistance = -999999;

	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("PathsTest2 (%s) -- checking ReachSpecs (Target=%s  Verbose=%d  ShowPruned=%d)"), Level->GetOuter()->GetName(), OnlyNav ? OnlyNav->GetName() : TEXT("ALL"), bVerbose, bPruned );
	Ar.Logf( TEXT(" ") );

	TArray<UReachSpec*> Specs;
	INT NumSpecs = Level->GetLevelInfo()->ReachSpecs.Num();
	for( INT i=0; i<NumSpecs; i++ )
	{
		UReachSpec* Spec = Level->GetLevelInfo()->ReachSpecs(i);
		if( !Spec->Start || !Spec->End )
		{
			NumBad++;
			Ar.Logf( TEXT("  WARNING: bad ReachSpec #%d (bPruned: %d). Start and/or End is NULL -- rebuild paths!"), i, Spec->bPruned );
			Spec->bPruned = 1;
			continue;
		}
		if( !OnlyNav || Spec->Start == OnlyNav || Spec->End == OnlyNav )
			Specs.AddItem( Spec );
		if( Spec->bPruned )
			NumPruned++;
	}
	if( Specs.Num() == 0 )
	{
		Ar.Logf( TEXT("No applicable ReachSpecs!") );
		return 1;
	}
	appQsort( &Specs(0), Specs.Num(), sizeof(UReachSpec*), (QSORT_COMPARE)CompareReachSpecs );
	if( OnlyNav )
	{
		bVerbose = 1;
		bPruned = 1;
	}
	if( bVerbose || bPruned )
	{
		Ar.Logf( TEXT(" ") );
		Ar.Logf( TEXT("#####: %-64s Dist  Rd x Ht  Flags Type Index P"), TEXT("Start --> End") );
	}

	UBOOL bPrunedHeading = 0;
	for( INT i=0; i<Specs.Num(); i++ )
	{
		UReachSpec* Spec = Specs(i);
		DWORD SizeFlags;
		INT bOneWay, bSameBothWays;
		Spec->GetPathCharacteristics( Level, SizeFlags, bOneWay, bSameBothWays, 0 );
		UBOOL bSpecPruned = Spec->bPruned;
		if( Spec->bProscribed )
		{
			NumProscribed++;
			continue;
		}
		if( bVerbose || bPruned )
		{
			if( bSpecPruned && bPruned && !bPrunedHeading )
			{
				Ar.Logf( TEXT(" ") );
				Ar.Logf( TEXT("(pruned reachspecs)") );
				Ar.Logf( TEXT(" ") );
				bPrunedHeading = 1;
			}
			if( (bVerbose && !bSpecPruned) || (bPruned && bSpecPruned) )
			{
				FString Path = FString::Printf( TEXT("%s --> %s"), Spec->Start->GetName(), Spec->End->GetName() );
				const TCHAR* SizeName = (SizeFlags & 4) ? TEXT("MAX") : (SizeFlags & 2) ? TEXT("MED") : (SizeFlags & 8) ? TEXT("HUM") : TEXT("MIN");
				Ar.Logf( TEXT("%-5d: %-64s %4d %3d x %-3d %05X  %3s %08x %s"), i, *Path, Spec->Distance, Spec->CollisionRadius, Spec->CollisionHeight, Spec->reachFlags, SizeName, Spec, bSpecPruned ? TEXT("X") : TEXT(" ") );
			}
		}
		if( bSpecPruned )
			continue;

		NumErrors += Spec->CheckReachSpecBetween( Level, Ar );

		if( Spec->CollisionRadius < MinRadius )
		{
			MinRadius = Spec->CollisionRadius;
			MinRadiusIndex = i;
		}
		if( Spec->CollisionRadius > MaxRadius )
		{
			MaxRadius = Spec->CollisionRadius;
			MaxRadiusIndex = i;
		}
		RadiusSum += Spec->CollisionRadius;
		NumRadius++;

		if( Spec->CollisionHeight < MinHeight )
		{
			MinHeight = Spec->CollisionHeight;
			MinHeightIndex = i;
		}
		if( Spec->CollisionHeight > MaxHeight )
		{
			MaxHeight = Spec->CollisionHeight;
			MaxHeightIndex = i;
		}
		HeightSum += Spec->CollisionHeight;
		NumHeight++;

		if( Spec->Distance < MinDistance )
		{
			MinDistance = Spec->Distance;
			MinDistanceIndex = i;
		}
		if( Spec->Distance > MaxDistance )
		{
			MaxDistance = Spec->Distance;
			MaxDistanceIndex = i;
		}
		DistanceSum += Spec->Distance;
		NumDistance++;

		// (The cylinder's bounding box along the path: 2 radius x 2 height x distance.)
		Volume += Spec->CollisionRadius * Spec->Distance * Spec->CollisionHeight * 4;

		// (IsSpecialReachSpec, inline in the stock code.)
		if( Spec->IsSpecialReachSpec() )
		{
			NumSpecial++;
			if( bOneWay )
				NumOneWaySpecial++;
		}
		else if( SizeFlags & 4 )
		{
			NumMax++;
			if( bOneWay )
				NumOneWayMax++;
			if( bSameBothWays )
				NumTwoWayMax++;
		}
		else if( SizeFlags & 2 )
		{
			NumMed++;
			if( bOneWay )
				NumOneWayMed++;
			if( bSameBothWays )
				NumTwoWayMed++;
		}
		else
		{
			NumMin++;
			if( bOneWay )
				NumOneWayMin++;
			if( bSameBothWays )
				NumTwoWayMin++;
		}
	}
	Volume *= 0.000001f;

	INT NumNavs = 0;
	for( INT i=0; i<Level->Actors.Num(); i++ )
	{
		AActor* Actor = Level->Actors(i);
		if( Actor && !Actor->bDeleteMe && Actor->IsA(ANavigationPoint::StaticClass()) )
			NumNavs++;
	}

	INT NumUsable = NumSpecs - NumProscribed - NumPruned;
	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("Max (green) paths:         %8d"), NumMax );
	Ar.Logf( TEXT("Med (blue) paths:          %8d"), NumMed );
	Ar.Logf( TEXT("Min (red) paths:           %8d"), NumMin );
	Ar.Logf( TEXT("2-way max paths X2:        %8d"), NumTwoWayMax );
	Ar.Logf( TEXT("2-way med paths X2:        %8d"), NumTwoWayMed );
	Ar.Logf( TEXT("2-way min paths X2:        %8d"), NumTwoWayMin );
	Ar.Logf( TEXT("1-way max paths:           %8d"), NumOneWayMax );
	Ar.Logf( TEXT("1-way med paths:           %8d"), NumOneWayMed );
	Ar.Logf( TEXT("1-way min paths:           %8d"), NumOneWayMin );
	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("special paths:             %8d"), NumSpecial );
	Ar.Logf( TEXT("one-way special paths:     %8d"), NumOneWaySpecial );
	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("usable paths:              %8d"), NumUsable );
	Ar.Logf( TEXT("pruned paths:              %8d"), NumPruned );
	Ar.Logf( TEXT("proscribed paths:          %8d"), NumProscribed );
	Ar.Logf( TEXT("total paths:               %8d"), NumSpecs );
	Ar.Logf( TEXT(" ") );
	if( NumUsable > 0 )
	{
		Ar.Logf( TEXT("Min Radius:                %8.1f %s --> %s (%d)"), (DOUBLE)MinRadius, Specs(MinRadiusIndex)->Start->GetName(), Specs(MinRadiusIndex)->End->GetName(), MinRadiusIndex );
		Ar.Logf( TEXT("Max Radius:                %8.1f %s --> %s (%d)"), (DOUBLE)MaxRadius, Specs(MaxRadiusIndex)->Start->GetName(), Specs(MaxRadiusIndex)->End->GetName(), MaxRadiusIndex );
		Ar.Logf( TEXT("Avg Radius:                %8.1f"), NumRadius ? RadiusSum / NumRadius : 0.0 );
		Ar.Logf( TEXT("Min Height:                %8.1f %s --> %s (%d)"), (DOUBLE)MinHeight, Specs(MinHeightIndex)->Start->GetName(), Specs(MinHeightIndex)->End->GetName(), MinHeightIndex );
		Ar.Logf( TEXT("Max Height:                %8.1f %s --> %s (%d)"), (DOUBLE)MaxHeight, Specs(MaxHeightIndex)->Start->GetName(), Specs(MaxHeightIndex)->End->GetName(), MaxHeightIndex );
		Ar.Logf( TEXT("Avg Height:                %8.1f"), NumHeight ? HeightSum / NumHeight : 0.0 );
		Ar.Logf( TEXT("Min Distance:              %8.1f %s --> %s (%d)"), (DOUBLE)MinDistance, Specs(MinDistanceIndex)->Start->GetName(), Specs(MinDistanceIndex)->End->GetName(), MinDistanceIndex );
		Ar.Logf( TEXT("Max Distance:              %8.1f %s --> %s (%d)"), (DOUBLE)MaxDistance, Specs(MaxDistanceIndex)->Start->GetName(), Specs(MaxDistanceIndex)->End->GetName(), MaxDistanceIndex );
		Ar.Logf( TEXT("Avg Distance:              %8.1f"), NumDistance ? DistanceSum / NumDistance : 0.0 );
		Ar.Logf( TEXT(" ") );
	}
	Ar.Logf( TEXT("Total Navigation Points:   %8d"), NumNavs );
	Ar.Logf( TEXT("Total ReachSpec Volume:    %8.2f M cu. units"), Volume );
	Ar.Logf( TEXT("Weighted ReachSpec Volume: %8.2f M cu. units/NP"), NumNavs ? Volume / NumNavs : 0.f );
	Ar.Logf( TEXT(" ") );
	Ar.Logf( TEXT("Bad paths (rebuild):       %8d"), NumBad );
	Ar.Logf( TEXT("Errors:                    %8d"), NumErrors );
	Ar.Logf( TEXT(" ") );
	return NumErrors + NumBad;
	unguard;
}

// Stock 0x103f51d0: the spec checked against its start's path list and its distance (500 for a lift, 100 for
// a teleporter or a warp zone, else the straight distance, doubled for reach flag 4). Returns the number of
// problems logged to Ar (the path lists go to the log).
INT UReachSpec::CheckReachSpecBetween( ULevel* Level, FOutputDevice& Ar )
{
	INT NumErrors = 0;
	if( !Start->IsA(ANavigationPoint::StaticClass()) || !End->IsA(ANavigationPoint::StaticClass()) )
	{
		Ar.Logf( TEXT("UReachSpec::CheckReachSpecBetween -- Start/End isn't a ANavigationPoint: %s/%s!!!"), Start->GetName(), End->GetName() );
		NumErrors = 1;
	}
	else
	{
		ANavigationPoint* StartNav = (ANavigationPoint*)Start;
		UBOOL bFound = 0;
		INT ii;
		for( ii=0; ii<StartNav->PathList.Num(); ii++ )
		{
			UReachSpec* Spec = StartNav->PathList(ii);
			if( !Spec->bPruned )
			{
				if( Spec->Start != Start )
				{
					Ar.Logf( TEXT("UReachSpec::CheckReachSpecBetween: Start for Start->PathList(ii) isn't equal to Start (%s --> %s)!!!"), Start->GetName(), Spec->Start->GetName() );
					NumErrors++;
				}
				if( Spec->End == End )
					bFound = 1;
			}
		}
		if( !bFound )
		{
			Ar.Logf( TEXT("UReachSpec::CheckReachSpecBetween: %s --> %s is a reachspec but no reachspec in Start.PathList has this End (paths dumped to log)!!!"), Start->GetName(), End->GetName() );
			NumErrors++;
			for( ii=0; ii<StartNav->PathList.Num(); ii++ )
			{
				UReachSpec* Spec = StartNav->PathList(ii);
				GLog->Logf( TEXT("  PathList[%d]: %08x (%d) %s --> %s"), ii, Spec, Spec->bPruned, Spec->Start->GetName(), Spec->End->GetName() );
			}
			for( INT i=0; i<Level->GetLevelInfo()->ReachSpecs.Num(); i++ )
			{
				UReachSpec* Spec = Level->GetLevelInfo()->ReachSpecs(i);
				if( Spec->End == StartNav )
					GLog->Logf( TEXT("  Path In #%d: %08x (%d) %s --> %s"), i, Spec, Spec->bPruned, Spec->Start->GetName(), Spec->End->GetName() );
			}
		}
	}
	FLOAT CompareDistance;
	if( Start->IsA(ALiftExit::StaticClass()) && End->IsA(ALiftCenter::StaticClass()) )
		CompareDistance = 500.f;
	else if( Start->IsA(ALiftCenter::StaticClass()) && End->IsA(ALiftExit::StaticClass()) )
		CompareDistance = 500.f;
	else if( Start->IsA(ATeleporter::StaticClass()) && End->IsA(ATeleporter::StaticClass()) )
		CompareDistance = 100.f;
	else if( Start->IsA(AWarpZoneMarker::StaticClass()) && End->IsA(AWarpZoneMarker::StaticClass()) )
		CompareDistance = 100.f;
	else
	{
		CompareDistance = (Start->Location - End->Location).Size();
		if( reachFlags & 4 )
			CompareDistance += CompareDistance;
	}
	if( Abs((FLOAT)Distance - CompareDistance) < 1.0 )
		return NumErrors;
	Ar.Logf( TEXT("UReachSpec::CheckReachSpecBetween -- distance (%d) for %s --> %s isn't equal to compare distance (%0.3f)"), Distance, Start->GetName(), End->GetName(), CompareDistance );
	return NumErrors + 1;
}

// Stock 0x103f4f70 (its guard says VerifyPaths): the reach specs of one navigation point, checked; with
// bReportConnections, a point with no way in or out (that its ConnectFlags does not allow) too. A problem goes
// to the map check and to Ar; returns how many (0 or 1: the last message found).
INT UReachSpec::CheckReachSpecsFor( ULevel* Level, FOutputDevice& Ar, ANavigationPoint* Nav, INT bReportConnections )
{
	guard(UReachSpec::VerifyPaths);
	INT NumErrors = 0;
	if( Nav->bDisabled )
		return 0;
	if( Nav->ConnectFlags == 3 )
		return 0;
	UBOOL bIncoming = 0;
	for( INT i=0; i<Level->GetLevelInfo()->ReachSpecs.Num(); i++ )
		if( Level->GetLevelInfo()->ReachSpecs(i)->End == Nav )
		{
			bIncoming = 1;
			break;
		}
	INT NumOut = Nav->PathList.Num();
	TCHAR Msg[256];
	Msg[0] = 0;
	INT j;
	for( j=0; j<Nav->PathList.Num(); j++ )
		if( Nav->PathList(j)->bPruned )
			appSprintf( Msg, TEXT("PathList contains a pruned reachspec???") );
	for( j=0; j<Nav->PathList.Num(); j++ )
		if( Nav->PathList(j)->DisabledCount < 0 || Nav->PathList(j)->ExtraCost < 0 )
			appSprintf( Msg, TEXT("disabled count or ExtraCost is < 0???") );
	for( j=0; j<Nav->PathList.Num(); j++ )
		if( Nav->PathList(j)->Start != Nav )
			appSprintf( Msg, TEXT("PathList contains a reachspec which doesn't start with this navigation point???") );
	if( bReportConnections > 0 )
	{
		if( !bIncoming && NumOut == 0 && Nav->ConnectFlags == 0 )
			appSprintf( Msg, TEXT("Navigation point has no paths into or out of it") );
		else
		{
			UBOOL bCheckIn = 1;
			if( NumOut == 0 && Nav->ConnectFlags != 2 )
			{
				appSprintf( Msg, TEXT("Navigation point has no paths out of it") );
				bCheckIn = 0;
			}
			if( bCheckIn && !bIncoming && Nav->ConnectFlags != 1 )
				appSprintf( Msg, TEXT("Navigation point has no paths into it") );
		}
	}
	if( appStrlen( Msg ) )
	{
		GWarn->MapCheck_Add( 0, Nav, Msg );
		Ar.Logf( TEXT("%s: %s"), Nav->GetName(), Msg );
		NumErrors++;
	}
	return NumErrors;
	unguard;
}

// Stock 0x103f5630: CheckReachSpecsFor for all the level's navigation points; the connections are reported when
// the level has any navigation point that is not a player start. Returns the number of problems.
INT UReachSpec::VerifyPaths( ULevel* Level, FOutputDevice& Ar )
{
	guard(UReachSpec::VerifyPaths);
	INT NumErrors = 0;
	// (Stock 0x103f4f30, a function of its own there: the navigation points that are not player starts.)
	INT NumNonStarts = 0;
	for( ANavigationPoint* N=Level->GetLevelInfo()->NavigationPointList; N; N=N->nextNavigationPoint )
		if( !N->IsA(APlayerStart::StaticClass()) )
			NumNonStarts++;
	for( ANavigationPoint* Nav=Level->GetLevelInfo()->NavigationPointList; Nav; Nav=Nav->nextNavigationPoint )
		NumErrors += CheckReachSpecsFor( Level, Ar, Nav, NumNonStarts );
	return NumErrors;
	unguard;
}

// Stock 0x103f4de0: the level's reach specs that ShowFlags shows (ShouldDraw's test, inline in the stock code).
void UReachSpec::DrawReachSpecs( ULevel* Level, INT ShowFlags )
{
	guard(UReachSpec::DrawReachSpecs);
	if( GRetailPathsLineList == -1 )
		GRetailPathsLineList = FLineManager::GetInstance()->AllocateLineList( 1, 0, 0 );
	else
	{
		FLineManager::GetInstance()->ClearLines( GRetailPathsLineList );
		FLineManager::GetInstance()->SetClipLines( GRetailPathsLineList, (ShowFlags >> 3) & 1 );
	}
	if( ShowFlags & 7 )
	{
		INT Num = Level->GetLevelInfo()->ReachSpecs.Num();
		ALevelInfo* Info = Level->GetLevelInfo();
		for( INT i=0; i<Num; i++ )
		{
			UReachSpec* Spec = Info->ReachSpecs(i);
			if( Spec->ShouldDraw( ShowFlags ) )
				Spec->DrawReachSpec( Level, ShowFlags );
		}
	}
	unguard;
}
#endif
