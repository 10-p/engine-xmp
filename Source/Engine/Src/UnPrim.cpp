/*=============================================================================
	UnPrim.cpp: Unreal primitive functions.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"

/*----------------------------------------------------------------------------
	UPrimitive object implementation.
----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UPrimitive);

/*----------------------------------------------------------------------------
	UPrimitive collision checking.
----------------------------------------------------------------------------*/

// Serialize.
// (Stock 0x103ed8a0, compared (rev1): same.)
void UPrimitive::Serialize( FArchive& Ar )
{
	guard(UPrimitive::Serialize);
	Super::Serialize( Ar );

	Ar << BoundingBox << BoundingSphere;

	unguard;
}

#if !U2_RETAIL	// (not in the retail engine)
UBOOL UPrimitive::UseCylinderCollision( const AActor* Owner )
{
	guardSlow(UPrimitive::UseCylinderCollision);

	return true;
	unguardSlow;
}
#endif


//
// GetCollisionBoundingBox.
// Treats the primitive as a cylinder.
//
FBox UPrimitive::GetCollisionBoundingBox( const AActor *Owner ) const
{
	guard(UPrimitive::GetCollisionBoundingBox);
	if( Owner )
	{
		FVector Extent( Owner->CollisionRadius+1, Owner->CollisionRadius+1, Owner->CollisionHeight+1 );
		return FBox( Owner->Location - Extent, Owner->Location + Extent );
	}
	else
	{
		return BoundingBox;
	}
	unguard;
}

//
// GetRenderBoundingBox.
// Treats the primitive as a cylinder.
//
FBox UPrimitive::GetRenderBoundingBox( const AActor* Owner )
{
	guard(UPrimitive::GetRenderBoundingBox);
	if( Owner )
	{
		FVector Extent( Owner->CollisionRadius+1, Owner->CollisionRadius+1, Owner->CollisionHeight+1 );
		return FBox( -Extent, Extent );
	}
	else
	{
		return BoundingBox;
	}
	unguard;
}

//
// GetRenderBoundingSphere.
// Treats the primitive as a cylinder.
//
FSphere UPrimitive::GetRenderBoundingSphere( const AActor* Owner )
{
	guard(UPrimitive::GetRenderBoundingSphere);
	if( Owner )
	{
		return FSphere( FVector(0,0,0), appSqrt( Square(Owner->CollisionRadius) + Square(Owner->CollisionHeight) ) );
	}
	else
	{
		return BoundingSphere;
	}
	return BoundingSphere;
	unguard;
}

FVector UPrimitive::GetEncroachExtent(AActor* Owner)
{ 
	return Owner->GetCylinderExtent(); 
}

FVector UPrimitive::GetEncroachCenter(AActor* Owner)
{ 
	return Owner->Location; 
}


//
// PointCheck.
// Treats the primitive as a cylinder.
//
UBOOL UPrimitive::PointCheck
(
	FCheckResult&	Result,
	AActor*			Owner,
	FVector			Location,
	FVector			Extent,
	DWORD           ExtraNodeFlags
)
{
	guard(UPrimitive::PointCheck);
	if
	(	Owner
	&&	Square(Owner->Location.Z-Location.Z)                                      < Square(Owner->CollisionHeight+Extent.Z)
	&&	Square(Owner->Location.X-Location.X)+Square(Owner->Location.Y-Location.Y) < Square(Owner->CollisionRadius+Extent.X) )
	{
		// Hit.
		Result.Actor    = Owner;
		Result.Normal   = (Location - Owner->Location).SafeNormal();
		if     ( Result.Normal.Z < -0.5 ) Result.Location = FVector( Location.X, Location.Y, Owner->Location.Z - Extent.Z);
		else if( Result.Normal.Z > +0.5 ) Result.Location = FVector( Location.X, Location.Y, Owner->Location.Z - Extent.Z);
		else                              Result.Location = (Owner->Location - Extent.X * (Result.Normal*FVector(1,1,0)).SafeNormal()) + FVector(0,0,Location.Z);
		return 0;
	}
	else return 1;
	unguard;
}

//
// LineCheck.
// Treats the primitive as a cylinder.
//
#if U2_RETAIL
// Stock 0x103edcc0, at the game's 53-bit x87 (DOUBLE) with its stores (appStoredFloat): the X and Y rejects against
// unrounded bounds, the Z bounds stored; the clip times stored; A, B, C and the discriminant stored, from the
// unrounded offsets; the hit point stored before the normal is taken from it. The result's time is left as it was
// when nothing is hit.
UBOOL UPrimitive::LineCheck
(
	FCheckResult&	Result,
	AActor*			Owner,
	FVector			End,
	FVector			Start,
	FVector			Extent,
	DWORD           ExtraNodeFlags,
	DWORD           TraceFlags
)
{
	guard(UPrimitive::LineCheck);

	if( !Owner )
		return 1;

	// Treat this actor as a cylinder.
	const FVector&	Loc		= Owner->Location;
	FLOAT			NetZ	= appStoredFloat( (DOUBLE)Extent.Z + Owner->CollisionHeight );
	FLOAT			NetY	= appStoredFloat( (DOUBLE)Extent.Y + Owner->CollisionRadius );
	DOUBLE			NetXD	= (DOUBLE)Extent.X + Owner->CollisionRadius;
	FLOAT			NetX	= appStoredFloat( NetXD );

	// Quick X reject.
	DOUBLE MaxX = NetXD + Loc.X;
	if( Start.X>MaxX && End.X>MaxX )
		return 1;
	DOUBLE MinX = (DOUBLE)Loc.X - NetX;
	if( Start.X<MinX && End.X<MinX )
		return 1;

	// Quick Y reject.
	DOUBLE MaxY = (DOUBLE)NetY + Loc.Y;
	if( Start.Y>MaxY && End.Y>MaxY )
		return 1;
	DOUBLE MinY = (DOUBLE)Loc.Y - NetY;
	if( Start.Y<MinY && End.Y<MinY )
		return 1;

	// Quick Z reject.
	FLOAT TopZ = appStoredFloat( (DOUBLE)NetZ + Loc.Z );
	if( Start.Z>TopZ && End.Z>TopZ )
		return 1;
	FLOAT BotZ = appStoredFloat( (DOUBLE)Loc.Z - NetZ );
	if( Start.Z<BotZ && End.Z<BotZ )
		return 1;

	// Clip to top of cylinder.
	FLOAT T0=0.f, T1=1.f;
	if( Start.Z>TopZ && End.Z<TopZ )
	{
		DOUBLE T = ((DOUBLE)TopZ - Start.Z)/((DOUBLE)End.Z - Start.Z);
		if( T > 0.0 )
		{
			T0 = ::Max( 0.f, appStoredFloat(T) );
			Result.Normal = FVector(0,0,1);
		}
	}
	else if( Start.Z<TopZ && End.Z>TopZ )
		T1 = ::Min( 1.f, appStoredFloat( ((DOUBLE)TopZ - Start.Z)/((DOUBLE)End.Z - Start.Z) ) );

	// Clip to bottom of cylinder.
	if( Start.Z<BotZ && End.Z>BotZ )
	{
		DOUBLE T = ((DOUBLE)BotZ - Start.Z)/((DOUBLE)End.Z - Start.Z);
		if( T > T0 )
		{
			T0 = ::Max( T0, appStoredFloat(T) );
			Result.Normal = FVector(0,0,-1);
		}
	}
	else if( Start.Z>BotZ && End.Z<BotZ )
		T1 = ::Min( T1, appStoredFloat( ((DOUBLE)BotZ - Start.Z)/((DOUBLE)End.Z - Start.Z) ) );

	// Reject.
	if( !(T0 < T1) )
		return 1;

	// Test setup: the offsets and the move unrounded, the move also stored.
	DOUBLE	Kx		= (DOUBLE)Start.X - Loc.X;
	DOUBLE	Ky		= (DOUBLE)Start.Y - Loc.Y;
	DOUBLE	VxD		= (DOUBLE)End.X - Start.X;
	DOUBLE	VyD		= (DOUBLE)End.Y - Start.Y;
	FLOAT	Vx		= appStoredFloat( VxD );
	FLOAT	Vy		= appStoredFloat( VyD );

	// 2D circle clip about origin.
	FLOAT	A		= appStoredFloat( VyD*VyD + VxD*VxD );
	FLOAT	B		= appStoredFloat( (VyD*Ky + VxD*Kx) * 2.0 );
	FLOAT	C		= appStoredFloat( (Ky*Ky + Kx*Kx) - (DOUBLE)NetX*NetX );
	FLOAT	Discrim	= appStoredFloat( (DOUBLE)B*B - (DOUBLE)C*A*4.0 );

	// If already inside sphere, oppose further movement inward.
	if( C<1.f && Start.Z>BotZ && Start.Z<TopZ )
	{
		DOUBLE	Kz		= (DOUBLE)Start.Z - Loc.Z;
		FLOAT	VzZero	= appStoredFloat( (DOUBLE)appStoredFloat( (DOUBLE)End.Z - Start.Z ) * 0.f );
		DOUBLE	Dir		= ((DOUBLE)Vx*Kx + (DOUBLE)Vy*Ky) + (DOUBLE)VzZero*Kz;
		if( Dir < -0.1f )
		{
			Result.Time      = 0.f;
			Result.Location  = Start;
			Result.Normal    = FVector( appStoredFloat(Kx), appStoredFloat(Ky), appStoredFloat(Kz*0.f) ).SafeNormal();
			Result.Actor     = Owner;
			Result.Primitive = NULL;
			if( Owner && Owner->Skins.Num() )
				Result.Material = Owner->Skins(0);
			else
				Result.Material = NULL;
			return 0;
		}
		else return 1;
	}

	// No intersection if discriminant is negative.
	if( Discrim < 0 )
		return 1;

	// Unstable intersection if velocity is tiny.
	if( A < Square(0.0001f) )
	{
		// Outside.
		if( C > 0 )
			return 1;
	}
	else
	{
		// Compute intersection times.
		FLOAT	Root	= appStoredFloat( appSqrt(Discrim) );
		FLOAT	R2A		= appStoredFloat( 0.5/A );
		T1				= ::Min( T1, appStoredFloat( ((DOUBLE)Root - B) * R2A ) );
		DOUBLE	T		= -(((DOUBLE)Root + B) * R2A);
		if( T > T0 )
		{
			T0 = appStoredFloat( T );
			FLOAT	PZ	= appStoredFloat( (DOUBLE)appStoredFloat( ((DOUBLE)End.Z - Start.Z) * T0 ) + Start.Z );
			FLOAT	PY	= appStoredFloat( (DOUBLE)Vy*T0 + Start.Y );
			FLOAT	PX	= appStoredFloat( (DOUBLE)Vx*T0 + Start.X );
			Result.Normal = FVector( appStoredFloat( (DOUBLE)PX - Loc.X ), appStoredFloat( (DOUBLE)PY - Loc.Y ),
				appStoredFloat( (DOUBLE)PZ - Loc.Z ) );
			Result.Normal.Z = 0;
			Result.Normal.Normalize();
		}
		if( !(T0 < T1) )
			return 1;
	}
	FLOAT Time = Clamp( appStoredFloat( (DOUBLE)T0 - 0.001f ), 0.f, 1.f );
	Result.Time      = Time;
	Result.Location  = FVector( appStoredFloat( (DOUBLE)Vx*Time + Start.X ), appStoredFloat( (DOUBLE)Vy*Time + Start.Y ),
		appStoredFloat( (DOUBLE)appStoredFloat( (DOUBLE)appStoredFloat( (DOUBLE)End.Z - Start.Z ) * Time ) + Start.Z ) );
	Result.Actor     = Owner;
	Result.Primitive = NULL;
	return 0;

	unguard;
}
#else
UBOOL UPrimitive::LineCheck
(
	FCheckResult&	Result,
	AActor*			Owner,
	FVector			End,
	FVector			Start,
	FVector			Extent,
	DWORD           ExtraNodeFlags,
	DWORD           TraceFlags
)
{
	guard(UPrimitive::LineCheck);

	Result.Time = 1.f;
	if( !Owner )
		return 1;

	// Treat this actor as a cylinder.
	FVector NetExtent = Extent + Owner->GetCylinderExtent();

	// Quick X reject.
	FLOAT MaxX = Owner->Location.X + NetExtent.X;
	if( Start.X>MaxX && End.X>MaxX )
		return 1;
	FLOAT MinX = Owner->Location.X - NetExtent.X;
	if( Start.X<MinX && End.X<MinX )
		return 1;

	// Quick Y reject.
	FLOAT MaxY = Owner->Location.Y + NetExtent.Y;
	if( Start.Y>MaxY && End.Y>MaxY )
		return 1;
	FLOAT MinY = Owner->Location.Y - NetExtent.Y;
	if( Start.Y<MinY && End.Y<MinY )
		return 1;

	// Quick Z reject.
	FLOAT TopZ = Owner->Location.Z + NetExtent.Z;
	if( Start.Z>TopZ && End.Z>TopZ )
		return 1;
	FLOAT BotZ = Owner->Location.Z - NetExtent.Z;
	if( Start.Z<BotZ && End.Z<BotZ )
		return 1;

	// A line that starts level with the top or the bottom meets that one; any other sets its own normal below.
	Result.Normal = FVector( 0, 0, Start.Z>=TopZ ? 1 : -1 );

	// Clip to top of cylinder.
	FLOAT T0=0.f, T1=1.f;
	if( Start.Z>TopZ && End.Z<TopZ )
	{
		FLOAT T = (TopZ - Start.Z)/(End.Z - Start.Z);
		if( T > T0 )
		{
			T0 = ::Max(T0,T);
			Result.Normal = FVector(0,0,1);
		}
	}
	else if( Start.Z<TopZ && End.Z>TopZ )
		T1 = ::Min( T1, (TopZ - Start.Z)/(End.Z - Start.Z) );

	// Clip to bottom of cylinder.
	if( Start.Z<BotZ && End.Z>BotZ )
	{
		FLOAT T = (BotZ - Start.Z)/(End.Z - Start.Z);
		if( T > T0 )
		{
			T0 = ::Max(T0,T);
			Result.Normal = FVector(0,0,-1);
		}
	}
	else if( Start.Z>BotZ && End.Z<BotZ )
		T1 = ::Min( T1, (BotZ - Start.Z)/(End.Z - Start.Z) );

	// Reject.
	if( T0 >= T1 )
		return 1;

	// Test setup.
	FLOAT   Kx        = Start.X - Owner->Location.X;
	FLOAT   Ky        = Start.Y - Owner->Location.Y;

	// 2D circle clip about origin.
	FLOAT   Vx        = End.X - Start.X;
	FLOAT   Vy        = End.Y - Start.Y;
	FLOAT   A         = Vx*Vx + Vy*Vy;
	FLOAT   B         = 2.f * (Kx*Vx + Ky*Vy);
	FLOAT   C         = Kx*Kx + Ky*Ky - Square(NetExtent.X);
	FLOAT   Discrim   = B*B - 4.f*A*C;

	// If already inside sphere, oppose further movement inward.
	if( C<Square(1.f) && Start.Z>BotZ && Start.Z<TopZ )
	{
		FLOAT Dir = ((End-Start)*FVector(1,1,0)) | (Start-Owner->Location);
		if( Dir < -0.1f )
		{
			Result.Time      = 0.f;
			Result.Location  = Start;
			Result.Normal    = ((Start-Owner->Location)*FVector(1,1,0)).SafeNormal();
			Result.Actor     = Owner;
			Result.Primitive = NULL;
			if( Owner && Owner->Skins.Num() )
				Result.Material = Owner->Skins(0);
			else
				Result.Material = NULL;
			return 0;
		}
		else return 1;
	}

	// No intersection if discriminant is negative.
	if( Discrim < 0 )
		return 1;

	// Unstable intersection if velocity is tiny.
	if( A < Square(0.0001f) )
	{
		// Outside.
		if( C > 0 )
			return 1;
	}
	else
	{
		// Compute intersection times.
		Discrim   = appSqrt(Discrim);
		FLOAT R2A = 0.5/A;
		T1        = ::Min( T1, +(Discrim-B) * R2A );
		FLOAT T   = -(Discrim+B) * R2A;
		if( T > T0 )
		{
			T0 = T;
			Result.Normal   = (Start + (End-Start)*T0 - Owner->Location);
			Result.Normal.Z = 0;
			Result.Normal.Normalize();
		}
		if( T0 >= T1 )
			return 1;
	}
	Result.Time      = Clamp(T0-0.001f,0.f,1.f);
	Result.Location  = Start + (End-Start) * Result.Time;
	Result.Actor     = Owner;
	Result.Primitive = NULL;
	return 0;

	unguard;
}
#endif

/*----------------------------------------------------------------------------
	The End.
----------------------------------------------------------------------------*/

