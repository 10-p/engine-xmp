/*=============================================================================
	UnPointerWords.h: C++ pointers the games hand to script as ints
	(mesh nodes, the UI's key listeners, a spring's stiffness).

	The games' packages and the stock DLLs are 32-bit: there a script int holds
	the pointer itself. Where pointers are wider, it holds a number given to the
	pointer (UnPointerWords.cpp). (A pointer in an archive: Core's
	AR_POINTER_WORD, UnArc.h.)
=============================================================================*/

#ifndef _INC_UNPOINTERWORDS
#define _INC_UNPOINTERWORDS

#if PLATFORM_64BITS
// The script int of a pointer: a number from 1 on, the same for a pointer each time it is asked for, never given
// to another pointer; 0 for NULL.
ENGINE_API INT ScriptIntFromPointer( void* Pointer );
// The pointer of a script int (NULL for 0 and for a number never given out, such as a pointer a 32-bit build saved).
ENGINE_API void* ScriptIntToPointer( INT Handle );
// The number is not asked for again (its pointer is freed); it is never given out again.
ENGINE_API void ScriptIntForget( INT Handle );
#else
inline INT ScriptIntFromPointer( void* Pointer ) { return (INT)Pointer; }
inline void* ScriptIntToPointer( INT Handle ) { return (void*)Handle; }
inline void ScriptIntForget( INT Handle ) {}
#endif

#endif
