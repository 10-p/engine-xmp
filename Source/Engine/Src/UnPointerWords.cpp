/*=============================================================================
	UnPointerWords.cpp: the numbers script ints hold for C++ pointers where
	pointers are wider than a script int (UnPointerWords.h). Nothing where
	pointers are 32 bits: there the int is the pointer, as in the stock game.
=============================================================================*/

// (Core.h's PLATFORM_64BITS test, before any include: elsewhere the file is empty.)
#if defined(__x86_64__) || defined(_WIN64) || defined(__aarch64__) || defined(__LP64__)

#include "EnginePrivate.h"

// The pointer of each number given out (the number is the index; 0 is NULL), and the number of each pointer. Made
// when first used and never freed, so that no static destructor runs after the allocator is gone.
static TArray<void*>* GScriptIntPointers = NULL;
static TMap<QWORD,INT>* GScriptIntNumbers = NULL;

INT ScriptIntFromPointer( void* Pointer )
{
	guardSlow(ScriptIntFromPointer);
	if( !Pointer )
		return 0;
	if( !GScriptIntPointers )
	{
		GScriptIntPointers = new TArray<void*>;
		GScriptIntNumbers = new TMap<QWORD,INT>;
		GScriptIntPointers->AddItem( NULL );
	}
	const QWORD Key = (QWORD)(PTRINT)Pointer;
	INT* Found = GScriptIntNumbers->Find( Key );
	if( Found )
		return *Found;
	const INT Number = GScriptIntPointers->AddItem( Pointer );
	GScriptIntNumbers->Set( Key, Number );
	return Number;
	unguardSlow;
}

void* ScriptIntToPointer( INT Handle )
{
	guardSlow(ScriptIntToPointer);
	if( !GScriptIntPointers || Handle<=0 || Handle>=GScriptIntPointers->Num() )
		return NULL;
	return (*GScriptIntPointers)(Handle);
	unguardSlow;
}

void ScriptIntForget( INT Handle )
{
	guardSlow(ScriptIntForget);
	void* Pointer = ScriptIntToPointer( Handle );
	if( Pointer )
	{
		GScriptIntNumbers->Remove( (QWORD)(PTRINT)Pointer );
		(*GScriptIntPointers)(Handle) = NULL;
	}
	unguardSlow;
}

#endif
