/*=============================================================================
	UCC.cpp: Unreal command-line launcher.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Tim Sweeney.
=============================================================================*/

#if _MSC_VER	// MinGW takes the portable path (FFileManagerUnix, argv)
	#include <windows.h>
#else
	#include <errno.h>
	#include <sys/stat.h>
#endif
#include <malloc.h>
#include <stdio.h>

// Core and Engine
#if __STATIC_LINK
#include "Engine.h"
#else
#include "Core.h"		// (As a program beside the DLLs, UCC uses Core alone: it builds whatever state the Engine headers are in.)
#endif

#if __STATIC_LINK

// Extra stuff for static links for Engine.
//#include "UnCon.h"
#include "UnRender.h"
#include "UnNet.h"

// NullNetDriver static stuff
//#include "NullNetDriver.h"

#if !defined(_MSC_VER)
// The packages whose native class layouts `ucc verifyclasses` checks.
#include "UnIpDrv.h"
#include "Legend.h"
#include "ParticleSystems.h"
#include "UI.h"
#include "U2.h"
#endif

#endif

INT GFilesOpen, GFilesOpened;

/*-----------------------------------------------------------------------------
	Global variables.
-----------------------------------------------------------------------------*/

// General.
#if _MSC_VER
	extern "C" {HINSTANCE hInstance;}
#endif
extern "C" {TCHAR GPackage[64]=TEXT("UCC");}

// Log.
#include "FOutputDeviceFile.h"
FOutputDeviceFile Log;

// Error.
#include "FOutputDeviceAnsiError.h"
FOutputDeviceAnsiError Error;

// Feedback.
#include "FFeedbackContextAnsi.h"
FFeedbackContextAnsi Warn;

// File manager.
#if _MSC_VER
	#include "FFileManagerWindows.h"
	FFileManagerWindows FileManager;
	#include "FMallocAnsi.h"
	FMallocAnsi Malloc;
#elif __LINUX_X86__ || defined(__MINGW32__)
	#include "FFileManagerLinux.h"
	FFileManagerLinux FileManager;
	#include "FMallocAnsi.h"
	FMallocAnsi Malloc;
#else
	#include "FFileManagerAnsi.h"
	FFileManagerAnsi FileManager;
	#include "FMallocAnsi.h"
	FMallocAnsi Malloc;
#endif

// Config.
#include "FConfigCacheIni.h"

/*-----------------------------------------------------------------------------
	Main.
-----------------------------------------------------------------------------*/

// Unreal command-line applet executor.
FString RightPad( FString In, INT Count )
{
	while( In.Len()<Count )
		In += TEXT(" ");
	return In;
}
static INT Compare( FString& A, FString& B )
{
	return appStricmp( *A, *B );
}
void ShowBanner( FOutputDevice& Warn )
{
	Warn.Logf( TEXT("=======================================") );
	Warn.Logf( TEXT("ucc.exe: UnrealOS execution environment") );
	Warn.Logf( TEXT("Copyright 2001 Epic Games Inc") );
	Warn.Logf( TEXT("=======================================") );
	Warn.Logf( TEXT("") );
}

#if __DO_LINUX_MCHECKING__
extern "C"
{
    int mcheck(void *feh);
}
#endif
#include "UCCNative.h"	// (the native ucc-bin's additions; empty elsewhere)
#if __STATIC_LINK && !defined(_MSC_VER) && U2_RETAIL
static UBOOL VerifyNativeClasses() { return VerifyRetailClasses(); }	// (UCCNative.h: the retail headers carry no member lists)
#elif __STATIC_LINK && !defined(_MSC_VER)
// "ucc verifyclasses" (XMP): compare the script layout of every native class with the C++ layout, using the lists
// the generated class headers carry for the check in UGameEngine::LoadMap (too late for a layout that breaks loading).
static UBOOL VerifyNativeClasses()
{
	static const TCHAR* Packages[] = { TEXT("Engine"), TEXT("Fire"), TEXT("IpDrv"), TEXT("UWeb"), TEXT("Legend"), TEXT("ParticleSystems"), TEXT("UI"), TEXT("U2") };
	for( INT i=0; i<ARRAY_COUNT(Packages); i++ )
	{
		debugf( TEXT("VERIFY: loading package %s"), Packages[i] );
		UObject::LoadPackage( NULL, Packages[i], LOAD_NoFail );
	}
	UBOOL Mismatch = UCCVerifyNativeExtras()!=0;
	#define VERIFY_CLASS_SIZES
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name)
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
#if U2_RETAIL
	#include "Retail/EngineClasses.h"
#else
	#include "EngineClasses.h"
#endif
#if U2_RETAIL
	#include "Retail/IpDrvClasses.h"
#else
	#include "IpDrvClasses.h"
#endif
#if U2_RETAIL
	#include "Retail/LegendClasses.h"
#else
	#include "LegendClasses.h"
#endif
#if U2_RETAIL
	#include "Retail/ParticleSystemsClasses.h"
#else
	#include "ParticleSystemsClasses.h"
#endif
#if U2_RETAIL
	#include "Retail/UIClasses.h"
#else
	#include "UIClasses.h"
#endif
#if U2_RETAIL
	#include "Retail/U2Classes.h"
#else
	#include "U2Classes.h"
#endif
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
	#undef VERIFY_CLASS_SIZES
	debugf( TEXT("VERIFY: %s"), Mismatch ? TEXT("C++ / script class layout MISMATCH") : TEXT("all native class layouts match") );
	return !Mismatch;
}
#endif

/*-----------------------------------------------------------------------------
	Layout dump.
-----------------------------------------------------------------------------*/

// "ucc layoutdump <out file> <package> [<package>...]": loads the packages and writes where the running DLLs keep
// the data of every class and struct, as the script system knows it: one "C" line per class and one "S" line per
// struct (name, parent, size), each followed by a "P" line per variable of its own (name, kind, offset, element
// size, array size, bit of a bool, what it refers to). Run inside the retail game this is the retail layout, the
// truth our headers have to match; tools/msvcabi/layout.py compares two dumps.
static void LayoutDumpLine( FArchive* Ar, const FString& Line )
{
	for( INT i=0; i<Line.Len(); i++ )
	{
		ANSICHAR Ch = (ANSICHAR)(*Line)[i];
		Ar->Serialize( &Ch, 1 );
	}
	ANSICHAR Nl = '\n';
	Ar->Serialize( &Nl, 1 );
}
static FString LayoutDumpRef( UProperty* Prop )
{
	if( Cast<UStructProperty>(Prop) && ((UStructProperty*)Prop)->Struct )
		return ((UStructProperty*)Prop)->Struct->GetPathName();
	if( Cast<UClassProperty>(Prop) && ((UClassProperty*)Prop)->MetaClass )
		return FString(TEXT("class:")) + ((UClassProperty*)Prop)->MetaClass->GetPathName();
	if( Cast<UObjectProperty>(Prop) && ((UObjectProperty*)Prop)->PropertyClass )
		return ((UObjectProperty*)Prop)->PropertyClass->GetPathName();
	if( Cast<UByteProperty>(Prop) && ((UByteProperty*)Prop)->Enum )
		return ((UByteProperty*)Prop)->Enum->GetPathName();
	return TEXT("-");
}
static INT LayoutDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutName, Package;
	if( !ParseToken(Parms,OutName,0) )
	{
		Warn.Logf( TEXT("Usage: ucc layoutdump <out file> <package> [<package>...]") );
		return 1;
	}
	while( ParseToken(Parms,Package,0) )
		UObject::LoadPackage( NULL, *Package, LOAD_NoWarn );
	FArchive* Ar = GFileManager->CreateFileWriter( *OutName );
	if( !Ar )
	{
		Warn.Logf( TEXT("Cannot write %s"), *OutName );
		return 1;
	}
	INT Count = 0;
	for( TObjectIterator<UStruct> It; It; ++It )
	{
		UStruct* Struct = *It;
		UBOOL IsClass = Struct->GetClass()==UClass::StaticClass();
		if( !IsClass && Struct->GetClass()!=UStruct::StaticClass() )
			continue;
		UStruct* Super = Struct->GetSuperStruct();
		FString StructName = Struct->GetPathName();		// (GetPathName answers in one shared buffer.)
		FString SuperName  = Super ? Super->GetPathName() : TEXT("None");
		LayoutDumpLine( Ar, FString::Printf( TEXT("%s %s %s %d %s"), IsClass ? TEXT("C") : TEXT("S"), *StructName,
			*SuperName, Struct->GetPropertiesSize(), (Struct->GetFlags() & RF_Native) ? TEXT("native") : TEXT("script") ) );
		Count++;
		for( UField* Field=Struct->Children; Field; Field=Field->Next )
		{
			UProperty* Prop = Cast<UProperty>( Field );
			if( !Prop )
				continue;
			DWORD   Bit = 0;
			FString Ref = LayoutDumpRef( Prop );
			if( Cast<UBoolProperty>(Prop) )
				Bit = ((UBoolProperty*)Prop)->BitMask;
			else if( Cast<UArrayProperty>(Prop) && ((UArrayProperty*)Prop)->Inner )
			{
				// A dynamic array names its element: kind, and what that refers to.
				UProperty* Inner = ((UArrayProperty*)Prop)->Inner;
				Ref = FString(Inner->GetClass()->GetName()) + TEXT(":") + LayoutDumpRef( Inner );
			}
			LayoutDumpLine( Ar, FString::Printf( TEXT("P %s %s %d %d %d %08X %s %08X"), Prop->GetName(), Prop->GetClass()->GetName(),
				Prop->Offset, Prop->ElementSize, Prop->ArrayDim, Bit, *Ref, Prop->PropertyFlags ) );
		}
	}
	delete Ar;
	Warn.Logf( TEXT("Layout of %d classes and structs written to %s"), Count, *OutName );
	return 0;
}


// "ucc scriptdump <out folder> <package> [<package>...]": writes the script source the packages carry, one file
// per class: <out folder>\<Package>\<Class>.uc, and <Class>.cpptext for the C++ text a native class adds to its
// generated header. (The stock "batchexport ... class uc" stops at the first class it cannot write.)
static void ScriptDumpText( const FString& Filename, const FString& Text )
{
	FArchive* Ar = GFileManager->CreateFileWriter( *Filename );
	if( !Ar )
		return;
	for( INT i=0; i<Text.Len(); i++ )
	{
		ANSICHAR Ch = (ANSICHAR)(*Text)[i];
		Ar->Serialize( &Ch, 1 );
	}
	delete Ar;
}
static INT ScriptDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutDir, Package;
	if( !ParseToken(Parms,OutDir,0) )
	{
		Warn.Logf( TEXT("Usage: ucc scriptdump <out folder> <package> [<package>...]") );
		return 1;
	}
	INT Count = 0, Without = 0;
	while( ParseToken(Parms,Package,0) )
	{
		UObject* Pkg = UObject::LoadPackage( NULL, *Package, LOAD_NoWarn );
		if( !Pkg )
			continue;
		FString Dir = OutDir + TEXT("\\") + Pkg->GetName();
		GFileManager->MakeDirectory( *Dir, 1 );
		for( TObjectIterator<UClass> It; It; ++It )
		{
			if( It->GetOuter()!=Pkg )
				continue;
			if( !It->ScriptText )
			{
				Without++;
				continue;
			}
			ScriptDumpText( Dir + TEXT("\\") + It->GetName() + TEXT(".uc"), It->ScriptText->Text );
			if( It->CppText && It->CppText->Text.Len() )
				ScriptDumpText( Dir + TEXT("\\") + It->GetName() + TEXT(".cpptext"), It->CppText->Text );
			Count++;
		}
	}
	Warn.Logf( TEXT("Script source of %d classes written to %s (%d classes carry none)"), Count, *OutDir, Without );
	return 0;
}


// "ucc headerdump <out folder> <package> [<package>...]": has the game's own Editor DLL write the C++ header of
// each package's native classes (<out folder>\<Package>Classes.h), as "ucc make" does after compiling a package.
// Run inside the retail game this gives the retail game's class declarations, from the script source its
// packages carry.
static INT HeaderDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutDir, Package;
	if( !ParseToken(Parms,OutDir,0) )
	{
		Warn.Logf( TEXT("Usage: ucc headerdump <out folder> <package> [<package>...]") );
		return 1;
	}
	UClass* ExporterClass = UObject::StaticLoadClass( UExporter::StaticClass(), NULL, TEXT("Editor.ClassExporterH"), NULL, LOAD_NoFail, NULL );
	UExporter* Exporter = ConstructObject<UExporter>( ExporterClass );
	GFileManager->MakeDirectory( *OutDir, 1 );
	INT Bad = 0;
	while( ParseToken(Parms,Package,0) )
	{
		UObject* Pkg = UObject::LoadPackage( NULL, *Package, LOAD_NoWarn );
		if( !Pkg )
			continue;
		INT ClassCount = 0;
		for( TObjectIterator<UClass> It; It; ++It )
		{
			It->ClearFlags( RF_TagImp | RF_TagExp );
			if( It->GetOuter()==Pkg && It->ScriptText && (It->GetFlags()&RF_Native) && !(It->ClassFlags&CLASS_NoExport) )
				ClassCount++, It->SetFlags( RF_TagExp );
		}
		if( !ClassCount )
			continue;
		FString Filename = OutDir + TEXT("\\") + Pkg->GetName() + TEXT("Classes.h");
		UBOOL Ok = UExporter::ExportToFile( UObject::StaticClass(), Exporter, *Filename, 0, 0 );
		Warn.Logf( TEXT("%s: %d native classes, %s"), *Filename, ClassCount, Ok ? TEXT("written") : TEXT("FAILED") );
		Bad += !Ok;
	}
	return Bad ? 1 : 0;
}


// "ucc namedump <out file>": the names the running Core.dll has built in, with their numbers (the NAME_ constants
// of UnNames.h). The numbers are compiled into every DLL that uses a NAME_ constant, so they must be the game's.
static INT NameDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutName;
	if( !ParseToken(Parms,OutName,0) )
	{
		Warn.Logf( TEXT("Usage: ucc namedump <out file>") );
		return 1;
	}
	FArchive* Ar = GFileManager->CreateFileWriter( *OutName );
	if( !Ar )
		return 1;
	INT Count = 0;
	for( INT i=0; i<FName::GetMaxNames(); i++ )
	{
		FNameEntry* Entry = FName::GetEntry( i );
		if( Entry && (Entry->Flags & RF_Native) )
		{
			LayoutDumpLine( Ar, FString::Printf( TEXT("%d %s"), i, Entry->Name ) );
			Count++;
		}
	}
	delete Ar;
	Warn.Logf( TEXT("%d built-in names written to %s"), Count, *OutName );
	return 0;
}


#if _MSC_VER
// "ucc nativedump <out file> [<package>...]": loads the packages and writes which function the running DLLs
// have behind every number of the script machine (the byte code's tokens and the numbered native functions):
// "<number> <dll> <offset in the dll>". tools/re/natives.py turns the offsets into the functions' exported names.
static INT NativeDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutName, Package;
	if( !ParseToken(Parms,OutName,0) )
	{
		Warn.Logf( TEXT("Usage: ucc nativedump <out file> [<package>...]") );
		return 1;
	}
	while( ParseToken(Parms,Package,0) )
		UObject::LoadPackage( NULL, *Package, LOAD_NoWarn );
	FArchive* Ar = GFileManager->CreateFileWriter( *OutName );
	if( !Ar )
		return 1;
	INT Count = 0;
	for( INT i=0; i<EX_Max; i++ )
	{
		void* Address = *(void**)&GNatives[i];
		HMODULE Module = NULL;
		TCHAR Name[512] = TEXT("?");
		if( GetModuleHandleExW( 4/*GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS*/|2/*UNCHANGED_REFCOUNT*/, (const TCHAR*)Address, &Module ) && Module )
			GetModuleFileNameW( Module, Name, ARRAY_COUNT(Name) );
		const TCHAR* Base = Name;
		for( const TCHAR* C=Name; *C; C++ )
			if( *C=='\\' || *C=='/' )
				Base = C+1;
		LayoutDumpLine( Ar, FString::Printf( TEXT("%d %s %08X"), i, Base, (DWORD)((BYTE*)Address-(BYTE*)Module) ) );
		Count++;
	}
	delete Ar;
	Warn.Logf( TEXT("%d numbers written to %s"), Count, *OutName );
	return 0;
}
#endif


// "ucc u2sdump <out file>": has the game's U2AI package load every AI script under ..\Scripts (its native
// LoadCommandsFromFile) and writes what came of each: the result and the commands with their label indices. Run
// with the stock U2AI.dll and with ours, the two files must be the same.
static INT U2SDump( const TCHAR* Parms, FFeedbackContext& Warn )
{
	FString OutName;
	if( !ParseToken(Parms,OutName,0) )
	{
		Warn.Logf( TEXT("Usage: ucc u2sdump <out file>") );
		return 1;
	}
	UClass* Class = UObject::StaticLoadClass( UObject::StaticClass(), NULL, TEXT("U2AI.ScriptControllerBase"), NULL, LOAD_NoFail, NULL );
	UObject* Controller = UObject::StaticConstructObject( Class );
	UFunction* Function = Controller->FindFunctionChecked( FName(TEXT("LoadCommandsFromFile")) );
	UArrayProperty* Commands = NULL;
	for( TFieldIterator<UProperty> It(Class); It; ++It )
		if( appStricmp(It->GetName(),TEXT("Commands"))==0 )
			Commands = Cast<UArrayProperty>( *It );
	if( !Commands )
		return 1;
	FArchive* Ar = GFileManager->CreateFileWriter( *OutName );
	if( !Ar )
		return 1;
	// The scripts: ..\Scripts\*.u2s and one folder level below.
	TArray<FString> Scripts;
	TArray<FString> Top = GFileManager->FindFiles( TEXT("..\\Scripts\\*.u2s"), 1, 0 );
	for( INT i=0; i<Top.Num(); i++ )
		new(Scripts)FString( Top(i).Left(Top(i).Len()-4) );
	TArray<FString> Dirs = GFileManager->FindFiles( TEXT("..\\Scripts\\*"), 0, 1 );
	for( INT d=0; d<Dirs.Num(); d++ )
	{
		TArray<FString> Sub = GFileManager->FindFiles( *(FString(TEXT("..\\Scripts\\")) + Dirs(d) + TEXT("\\*.u2s")), 1, 0 );
		for( INT i=0; i<Sub.Num(); i++ )
			new(Scripts)FString( Dirs(d) + TEXT("\\") + Sub(i).Left(Sub(i).Len()-4) );
	}
	Sort( &Scripts(0), Scripts.Num() );
	INT Total = 0;
	for( INT i=0; i<Scripts.Num(); i++ )
	{
		struct { FString FileName; UObject* Level; BITFIELD ReturnValue; } P;
		// (A name with a folder in it is loaded from ScriptPath as it is, and the level is not looked at.)
		P.FileName    = Scripts(i).InStr(TEXT("\\"))>=0 ? Scripts(i) : FString(TEXT(".\\")) + Scripts(i);
		P.Level       = NULL;
		P.ReturnValue = 0;
		Controller->ProcessEvent( Function, &P );
		FArray* Array = (FArray*)((BYTE*)Controller + Commands->Offset);
		LayoutDumpLine( Ar, FString::Printf( TEXT("== %s: result %d, %d commands"), *Scripts(i), P.ReturnValue ? 1 : 0, Array->Num() ) );
		for( INT c=0; c<Array->Num(); c++ )
		{
			BYTE* Command = (BYTE*)Array->GetData() + c*Commands->Inner->ElementSize;
			LayoutDumpLine( Ar, FString::Printf( TEXT("%d %d: "), c, *(INT*)(Command+sizeof(FString)) ) + *(FString*)Command );
		}
		Total += Array->Num();
	}
	delete Ar;
	Warn.Logf( TEXT("%d scripts, %d commands written to %s"), Scripts.Num(), Total, *OutName );
	return 0;
}


int main( int argc, char* argv[] )
{
    #if __LINUX__ || defined(__MINGW32__)
        setbuf(stdout, NULL);
        setbuf(stderr, NULL);
        #if __DO_LINUX_MCHECKING__
            mcheck(NULL);
        #endif
    #endif

	// (The static lookup tables are filled after appInit, with the class registrants; see below.)

	INT ErrorLevel = 0;
	GIsStarted     = 1;
#ifndef _DEBUG
	try
#endif
	{
		GIsGuarded = 1;

		#if !_MSC_VER
		// Set module name.
		strcpy( GModule, "ucc" );
		//!!vogel: pathname might be too long
		//appStrcpy( GModule, argv[0] );
		#endif
		
		// Parse command line.
		TCHAR CmdLine[1024], *CmdLinePtr=CmdLine;
		*CmdLinePtr = 0;
		#if _MSC_VER
			ANSICHAR* Ch = GetCommandLineA();
			while( *Ch && *Ch!=' ' )
				Ch++;
			while( *Ch==' ' )
				Ch++;
			while( *Ch )
				*CmdLinePtr++ = *Ch++;
			*CmdLinePtr++ = 0;
		#else
			for( INT i=2; i<argc; i++ )
			{
				if( i>2 )
					appStrcat( CmdLine, TEXT(" ") );
				appStrcat( CmdLine, ANSI_TO_TCHAR(argv[i]) );
			}
		#endif

		// Init engine core.
		// The game whose ini the commandlets read: Unreal2.ini for the retail game, U2XMP.ini for XMP.
#if U2_RETAIL
		appInit( TEXT("Unreal2"), CmdLine, &Malloc, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1 );
#else
		appInit( TEXT("U2XMP"), CmdLine, &Malloc, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1 ); //!!
#endif

		// Get the ucc stuff going.	
		UObject::SetLanguage(TEXT("int")); UCC_NATIVE_STARTUP();
		FString Token = argc>1 ? appFromAnsi(argv[1]) : TEXT("");
		TArray<FRegistryObjectInfo> List;
		UObject::GetRegistryObjects( List, UClass::StaticClass(), UCommandlet::StaticClass(), 0 );
		GIsClient = GIsServer = GIsEditor = GIsScriptable = GIsUCC = 1;
		GLazyLoad = 0;
		UBOOL Help = 0;
		DWORD LoadFlags = LOAD_NoWarn | LOAD_Quiet;
		if( Token==TEXT("") )
		{
			ShowBanner( Warn );
			Warn.Logf( TEXT("Use \"ucc help\" for help") );
		}
#if __STATIC_LINK && !defined(_MSC_VER)
		else if( Token==TEXT("VERIFYCLASSES") )
		{
			UBOOL Ok = VerifyNativeClasses();
			Warn.Logf( TEXT("%s (details: the VERIFY lines in the log)"), Ok ? TEXT("All native class layouts match") : TEXT("Class layout mismatches found") );
			ErrorLevel = Ok ? 0 : 1;
		}
#endif
		else if( Token==TEXT("LAYOUTDUMP") || Token==TEXT("SCRIPTDUMP") || Token==TEXT("HEADERDUMP") || Token==TEXT("NAMEDUMP") || Token==TEXT("NATIVEDUMP") || Token==TEXT("U2SDUMP") )
		{
			const TCHAR* Tmp = appCmdLine();
			FString Skip;
			ParseToken( Tmp, Skip, 0 );
			if( Skip!=Token )
				Tmp = appCmdLine();
			// (As the editor: a native class the DLLs do not have is then no error.)
			ErrorLevel = Token==TEXT("LAYOUTDUMP") ? LayoutDump( Tmp, Warn ) : Token==TEXT("SCRIPTDUMP") ? ScriptDump( Tmp, Warn ) : Token==TEXT("HEADERDUMP") ? HeaderDump( Tmp, Warn )
				: Token==TEXT("U2SDUMP") ? U2SDump( Tmp, Warn )
#if _MSC_VER || U2_UCC_NATIVEDUMP
				: Token==TEXT("NATIVEDUMP") ? NativeDump( Tmp, Warn )
#endif
				: NameDump( Tmp, Warn );
		}
		else if( Token==TEXT("HELP") )
		{
			ShowBanner( Warn );
			verify(UObject::StaticLoadClass( UCommandlet::StaticClass(), NULL, TEXT("Core.Commandlet"), NULL, LOAD_NoFail, NULL )==UCommandlet::StaticClass());
			const TCHAR* Tmp = appCmdLine();
			GIsEditor = 0; // To enable loading localized text.
			if( !ParseToken( Tmp, Token, 0 ) )
			{
				INT i;
				Warn.Logf( TEXT("Usage:") );
				Warn.Logf( TEXT("   ucc <command> <parameters>") );
				Warn.Logf( TEXT("") );
				Warn.Logf( TEXT("Commands for \"ucc\":") );
				TArray<FString> Items;
				for( i=0; i<List.Num(); i++ )
				{
					UClass* Class = UObject::StaticLoadClass( UCommandlet::StaticClass(), NULL, *List(i).Object, NULL, LoadFlags, NULL );
					if( Class )
					{
						UCommandlet* Default = (UCommandlet*)Class->GetDefaultObject();
						Default->LoadLocalized();	// (the texts are in the localization files)
						new(Items)FString( FString(TEXT("   ucc ")) + RightPad(Default->HelpCmd,21) + TEXT(" ") + Default->HelpOneLiner );
					}
				}
				new(Items)FString( TEXT("   ucc help <command>        Get help on a command") );
				Sort( &Items(0), Items.Num() );
				for( i=0; i<Items.Num(); i++ )
					Warn.Log( Items(i) );
			}
			else
			{
				Help = 1;
				goto Process;
			}
		}
		else
		{
			// Look it up.
			if( Token==TEXT("Make") )
				LoadFlags |= LOAD_DisallowFiles;
		Process:
			UClass* Class = UObject::StaticLoadClass( UCommandlet::StaticClass(), NULL, *Token, NULL, LoadFlags, NULL );
			if( !Class )
				Class = UObject::StaticLoadClass( UCommandlet::StaticClass(), NULL, *(Token+TEXT("Commandlet")), NULL, LoadFlags, NULL );
			if( !Class )
			{
				INT i;
				for( i=0; i<List.Num(); i++ )
				{
					FString Str = List(i).Object;
					while( Str.InStr(TEXT("."))>=0 )
						Str = Str.Mid(Str.InStr(TEXT("."))+1);
					if( Token==Str || Token+TEXT("Commandlet")==Str )
						break;
				}
				if( i<List.Num() )
					Class = UObject::StaticLoadClass( UCommandlet::StaticClass(), NULL, *List(i).Object, NULL, LoadFlags, NULL );
			}
			if( Class )
			{
				UCommandlet* Default = (UCommandlet*)Class->GetDefaultObject();
				if( Help )
				{
					Default->LoadLocalized();
					// Get help on it.
					if( Default->HelpUsage!=TEXT("") )
					{
						Warn.Logf( TEXT("Usage:") );
						Warn.Logf( TEXT("   ucc %s"), *Default->HelpUsage );
					}
					if( Default->HelpParm[0]!=TEXT("") )
					{
						Warn.Logf( TEXT("") );
						Warn.Logf( TEXT("Parameters:") );
						for( INT i=0; i<ARRAY_COUNT(Default->HelpParm) && Default->HelpParm[i]!=TEXT(""); i++ )
							Warn.Logf( TEXT("   %s %s"), *RightPad(Default->HelpParm[i],16), *Default->HelpDesc[i] );
					}
					if( Default->HelpWebLink!=TEXT("") )
					{
						Warn.Logf( TEXT("") );
						Warn.Logf( TEXT("For more info, see") );
						Warn.Logf( TEXT("   %s"), *Default->HelpWebLink );
					}
				}
				else
				{
					// Run it.
					if( Default->LogToStdout )
					{
						Warn.AuxOut = GLog;
						GLog        = &Warn;
					}
					if( Default->ShowBanner )
					{
						ShowBanner( Warn );
					}
					debugf( TEXT("Executing %s"), Class->GetFullName() );
					GIsClient = Default->IsClient;
					GIsServer = Default->IsServer;
					GIsEditor = Default->IsEditor;
					GLazyLoad = Default->LazyLoad;
					UCommandlet* Commandlet = ConstructObject<UCommandlet>( Class );
					// Rooted while it runs: a commandlet that collects garbage (the server's) would free itself.
					Commandlet->AddToRoot();
					Commandlet->InitExecution();
					Commandlet->ParseParms( appCmdLine() );
					Commandlet->Main( appCmdLine() );
					UBOOL ShowErrorCount = Commandlet->ShowErrorCount;
					Commandlet->RemoveFromRoot();
					if( ShowErrorCount )
					{
                        if ( Warn.ErrorCount == 0 )
#if 1 //NEW (mdf) hack to show # changed header files when build ends					
						{
						    GWarn->Logf( TEXT("Success - %d error(s), %d warning(s), %d update(s)"), Warn.ErrorCount, Warn.WarningCount, GWarn->WarningCount );                        
						}
#else
						    GWarn->Logf( TEXT("Success - %d error(s), %d warning(s)"), Warn.ErrorCount, Warn.WarningCount );                        
#endif
					    else
                        {
#if 1 //NEW (mdf) hack to show # changed header files when build ends					
						    GWarn->Logf( TEXT("Failure - %d error(s), %d warning(s), %d update(s)"), Warn.ErrorCount, Warn.WarningCount, GWarn->WarningCount );
#else
						    GWarn->Logf( TEXT("Failure - %d error(s), %d warning(s)"), Warn.ErrorCount, Warn.WarningCount );
#endif
                            ErrorLevel = 1;
                        }
					}
					if( Default->LogToStdout )
					{
						Warn.AuxOut = NULL;
						GLog        = &Log;
					}
				}
			}
			else
			{
				ShowBanner( Warn );
				Warn.Logf( TEXT("Commandlet %s not found"), *Token );
				ErrorLevel = 1;
			}
		}
		appPreExit();
		GIsGuarded = 0;
	}
#ifndef _DEBUG
	catch( ... )
	{
		// Crashed.
		ErrorLevel = 1;
		GIsGuarded = 0;
		Error.HandleError();
	}
#endif
	appExit();
	GIsStarted = 0;
	return ErrorLevel;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
