/*=============================================================================
	SerializeParticles.cpp: Serialization code for particles.
	Copyright 2002 Legend Entertainment. All Rights Reserved.

	Revision history:
		* Created by Aaron Leiby
=============================================================================*/

#include "ParticleSystems.h"

#if U2_RETAIL
#if U2_STOCK_ABI

/*----------------------------------------------------------------------------
	LoadParticles.
----------------------------------------------------------------------------*/

FArchiveParticles& LoadParticles::operator<<( UParticle* &P )
{
	guard(LoadParticles<<);
	*this << *(DWORD*)&P;
	if( P )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)P;	// use old memory address as our key.
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			particleClass* C = StringFindParticleClass(*ClassName);
			if( C )
			{
				P = C->CreateInstance();
				NOTE(debugf(TEXT("Created new particle %s (%d)"),P->GetClassName(),P));
			}
			else
			{
				P = NULL;
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& LoadParticles::operator<<( UForceVars* &V )
{
	guard(LoadForceVars<<);
	*this << *(DWORD*)&V;
	if( V )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)V;	// use old memory address as our key.
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if this particle hasn't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			forcevarsClass* C = StringFindForceVarsClass(*ClassName);
			if( C )
			{
				V = C->CreateInstance();
				NOTE(debugf(TEXT("Created new particle %s (%d)"),V->GetClassName(),V));
			}
			else
			{
				V = NULL;
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}


/*----------------------------------------------------------------------------
	SaveParticles.
----------------------------------------------------------------------------*/

FArchiveParticles& SaveParticles::operator<<( UParticle* &P )
{
	guard(SaveParticles<<);
	*this << *(DWORD*)&P;
	if( P )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)P;	// use old memory address as our key.
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously saved...
		{
			FString ClassName = P->GetClassName();
			*this << ClassName;
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& SaveParticles::operator<<( UForceVars* &V )
{
	guard(SaveForceVars<<);
	*this << *(DWORD*)&V;
	if( V )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)V;	// use old memory address as our key.
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if this particle hasn't been previously saved...
		{
			FString ClassName = V->GetClassName();
			*this << ClassName;
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}

#else

/*----------------------------------------------------------------------------
	Keys.

	The archive keeps a particle (or force variables) as a 32-bit key, then,
	the first time, its class and data; loading tells particles apart by the
	key only. The stock code's key is the object's address, which does not
	fit where pointers are wider: here the key is a number from 1 on per
	object written. Either loads anywhere.
----------------------------------------------------------------------------*/

DWORD SaveParticles::KeyOf( void* Object )
{
	guard(SaveParticles::KeyOf);
	if( !Object )
		return 0;
	const QWORD Address = (QWORD)(PTRINT)Object;
	DWORD* Found = Keys.Find( Address );
	if( Found )
		return *Found;
	const DWORD Key = Keys.Num() + 1;
	Keys.Set( Address, Key );
	return Key;
	unguard;
}

/*----------------------------------------------------------------------------
	LoadParticles.
----------------------------------------------------------------------------*/

FArchiveParticles& LoadParticles::operator<<( UParticle* &P )
{
	guard(LoadParticles<<);
	DWORD Key = 0;
	*this << Key;
	P = NULL;
	if( Key )	// if the key is 0 then we're done.
	{
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			particleClass* C = StringFindParticleClass(*ClassName);
			if( C )
			{
				P = C->CreateInstance();
			}
			else
			{
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& LoadParticles::operator<<( UForceVars* &V )
{
	guard(LoadForceVars<<);
	DWORD Key = 0;
	*this << Key;
	V = NULL;
	if( Key )	// if the key is 0 then we're done.
	{
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if these force variables haven't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			forcevarsClass* C = StringFindForceVarsClass(*ClassName);
			if( C )
			{
				V = C->CreateInstance();
			}
			else
			{
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}

/*----------------------------------------------------------------------------
	SaveParticles.
----------------------------------------------------------------------------*/

FArchiveParticles& SaveParticles::operator<<( UParticle* &P )
{
	guard(SaveParticles<<);
	DWORD Key = KeyOf( P );
	*this << Key;
	if( P )	// if the pointer is NULL then we're done.
	{
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously saved...
		{
			FString ClassName = P->GetClassName();
			*this << ClassName;
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& SaveParticles::operator<<( UForceVars* &V )
{
	guard(SaveForceVars<<);
	DWORD Key = KeyOf( V );
	*this << Key;
	if( V )	// if the pointer is NULL then we're done.
	{
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if these force variables haven't been previously saved...
		{
			FString ClassName = V->GetClassName();
			*this << ClassName;
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}

#endif
#else
FArchiveParticles& LoadParticles::operator<<( UParticle* &P )
{
	guard(LoadParticles<<);
	*this << *(DWORD*)&P;
	if( P )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)P;	// use old memory address as our key.
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			particleClass* C = StringFindParticleClass(*ClassName);
			if( C )
			{
				P = C->CreateInstance();
				NOTE(debugf(TEXT("Created new particle %s (%d)"),P->GetClassName(),P));
			}
			else
			{
				P = NULL;
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& LoadParticles::operator<<( UForceVars* &V )
{
	guard(LoadForceVars<<);
	*this << *(DWORD*)&V;
	if( V )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)V;	// use old memory address as our key.
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if this particle hasn't been previously loaded...
		{
			FString ClassName;
			*this << ClassName;
			forcevarsClass* C = StringFindForceVarsClass(*ClassName);
			if( C )
			{
				V = C->CreateInstance();
				NOTE(debugf(TEXT("Created new particle %s (%d)"),V->GetClassName(),V));
			}
			else
			{
				V = NULL;
				appErrorf(TEXT("Error loading particle!  Class not found: '%s'"),*ClassName);
			}
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}


/*----------------------------------------------------------------------------
	SaveParticles.
----------------------------------------------------------------------------*/

FArchiveParticles& SaveParticles::operator<<( UParticle* &P )
{
	guard(SaveParticles<<);
	*this << *(DWORD*)&P;
	if( P )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)P;	// use old memory address as our key.
		UParticle* Ref = ParticleMap.FindRef(Key);
		if( Ref )
		{
			P = Ref;
		}
		else	// if this particle hasn't been previously saved...
		{
			FString ClassName = P->GetClassName();
			*this << ClassName;
			P->Serialize(*this);
			ParticleMap.Set(Key,P);
		}
	}
	return *this;
	unguard;
}

FArchiveParticles& SaveParticles::operator<<( UForceVars* &V )
{
	guard(SaveForceVars<<);
	*this << *(DWORD*)&V;
	if( V )	// if the pointer is NULL then we're done.
	{
		DWORD Key = (DWORD)V;	// use old memory address as our key.
		UForceVars* Ref = ForceVarsMap.FindRef(Key);
		if( Ref )
		{
			V = Ref;
		}
		else	// if this particle hasn't been previously saved...
		{
			FString ClassName = V->GetClassName();
			*this << ClassName;
			V->Serialize(*this);
			ForceVarsMap.Set(Key,V);
		}
	}
	return *this;
	unguard;
}
#endif
