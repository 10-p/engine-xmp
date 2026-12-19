/*=============================================================================
	GlmGemWorkspace.cpp: Golem's workspace (part 2 of the rewrite): the root
	folder of the tree of .gem files, read from a .gws file (the game's
	System/U2.gws: [Workspace] RootFolder, Title, NoEdit), and its clock,
	which decides what object data is let go of. Written from the stock
	GlmLib.dll; each function names the stock function it is.

	The source control (VSS) settings of a .gws are read as the stock does;
	VSS_CreateDatabase is a tool-side entry (part 1 stubs it).
=============================================================================*/

#include "GlmGemPrivate.h"

#if U2_STOCK_ABI
extern "C"
{
	__declspec(dllimport) unsigned long __stdcall GetPrivateProfileStringA( const char* Section, const char* Key, const char* Default, char* Result, unsigned long Size, const char* File );
	__declspec(dllimport) unsigned int __stdcall GetDriveTypeA( const char* Root );
	__declspec(dllimport) void __stdcall Sleep( unsigned long Milliseconds );
	int __cdecl _stricmp( const char* A, const char* B );
}
#else
// The Win32 calls of this file, natively (GlmPlatform.h): the .gws read by Golem's own .ini reader; every root is
// on a local, writable drive (DRIVE_FIXED); Sleep( 0 ) only lets other threads run, and Golem's loading has none.
static inline GLM::GlmUnsignedLong GetPrivateProfileStringA( const char* Section, const char* Key, const char* Default, char* Result, GLM::GlmUnsignedLong Size, const char* File )
{
	return GLM::PLAT_ReadIniString( Section, Key, Default, Result, Size, File );
}
static inline unsigned int GetDriveTypeA( const char* Root ) { return 3; }
static inline void Sleep( GLM::GlmUnsignedLong Milliseconds ) {}
#endif

namespace GLM
{

class RGemImageList
{
public:
	static RGemImageList* StaticGetInstance();
};

// A source control object's own table, as the stock code calls it (the classes stay the stock DLL's).
#if U2_STOCK_ABI
static inline void* VssCall( void* Object, int Slot, const char* Arg )
{
	return ((void* (__thiscall*)( void*, const char* ))(*(void***)Object)[Slot])( Object, Arg );
}
static inline void VssDelete( void* Object )
{
	((void* (__thiscall*)( void*, unsigned int ))(*(void***)Object)[2])( Object, 1 );
}
#else
// (Natively there is no source control: VSS_CreateDatabase, GlmTool.cpp, makes no database, so these are not
// reached; the slot numbers above are MSVC's.)
static inline void* VssCall( void* Object, int Slot, const char* Arg ) { return 0; }
static inline void VssDelete( void* Object ) {}
#endif

/*-----------------------------------------------------------------------------
	Making and closing.
-----------------------------------------------------------------------------*/

// (Stock 0x100a69f0: 32 places for event spies.)
RGemWorkspaceFolder::RGemWorkspaceFolder()
:	mReadOnly( false ), mVssDatabase( 0 ), mFlushList( 0 ), mTime( 0.f )
{
	GlmUnsignedLong First = mEventSpies.AddUninitialized( 32 );
	for( GlmUnsignedLong i=0; i<32; i++ )
		mEventSpies.mData[First+i] = 0;
}
GLM_HOOK_SYM( 0x100a69f0, "??0RGemWorkspaceFolder@GLM@@QAE@XZ" )

// (Stock 0x100a9680.)
RGemWorkspaceFolder::~RGemWorkspaceFolder()
{
	GemWorkspaceClose();
}
GLM_HOOK_SYM( 0x100a9680, "??1RGemWorkspaceFolder@GLM@@UAE@XZ" )
GLM_HOOK_SYM( 0x10087330, "??_GRGemWorkspaceFolder@GLM@@UAEPAXI@Z" )

// (Stock 0x100871e0: always the size of a workspace, zeroed.)
void* RGemWorkspaceFolder::operator new( size_t Size )
{
	void* Memory = MEM_GetAlloc()->MemMalloc( sizeof(RGemWorkspaceFolder) );
	memset( Memory, 0, sizeof(RGemWorkspaceFolder) );
	return Memory;
}
GLM_HOOK_SYM( 0x100871e0, "??2RGemWorkspaceFolder@GLM@@SAPAXI@Z" )

// (Stock 0x10087210.)
void RGemWorkspaceFolder::operator delete( void* Memory )
{
	MEM_GetAlloc()->MemFree( Memory );
}
GLM_HOOK_SYM( 0x10087210, "??3RGemWorkspaceFolder@GLM@@SAXPAX@Z" )

// (Stock 0x10087fd0.)
RGemWorkspaceFolder* RGemWorkspaceFolder::StaticNew()
{
	void* Memory = MEM_GetAlloc()->MemMalloc( sizeof(RGemWorkspaceFolder) );
	memset( Memory, 0, sizeof(RGemWorkspaceFolder) );
	return Memory ? GlmConstruct<RGemWorkspaceFolder>( Memory ) : 0;
}
GLM_HOOK( 0x10087fd0, RGemWorkspaceFolder::StaticNew )

// (Stock 0x1008b0c0; GetClass, 0x1008b450, is the same code.)
RClass* RGemWorkspaceFolder::StaticGetClass()
{
	if( !sClass )
	{
		sClass = RClass::StaticNew();
		sClass->ClassInit( "RGemWorkspaceFolder", RGemFolder::StaticGetClass(), 0, (RObject* (*)())StaticNew );
		sClass->AddInterface( RGemFolder::StaticGetClass(), 0 );
	}
	return sClass;
}
GLM_HOOK( 0x1008b0c0, RGemWorkspaceFolder::StaticGetClass )

RClass* RGemWorkspaceFolder::GetClass()
{
	return StaticGetClass();
}
GLM_HOOK_SYM( 0x1008b450, "?GetClass@RGemWorkspaceFolder@GLM@@UAEPAVRClass@2@XZ" )

//
// Marks every object of the tree below Item as not to be modified (while it is being closed). (Stock
// 0x100a94f0.)
//
bool RGemWorkspaceFolder::GemWorkspaceClosePreventModify( RGemTreeItem* Item )
{
	for( FGemChildIterator It( Item ); It; ++It )
	{
		if( !GlmCast<RGemObject>( *It ) )
			GemWorkspaceClosePreventModify( *It );
		else
			GlmCast<RGemObject>( *It )->mNoModify = true;
	}
	return true;
}
GLM_HOOK_SYM( 0x100a94f0, "?GemWorkspaceClosePreventModify@RGemWorkspaceFolder@GLM@@AAE_NPAVRGemTreeItem@2@@Z" )

//
// Everything let go of: the source control database, the tree, the file name, the root, the title. (Stock
// 0x100a9560.)
//
bool RGemWorkspaceFolder::GemWorkspaceClose()
{
	if( mVssDatabase )
	{
		VssDelete( mVssDatabase );
		mVssDatabase = 0;
	}
	GemWorkspaceClosePreventModify( this );
	TDatTreeItem<RGemTreeItem>* Link = mChildPrev;
	TDatTreeItem<RGemTreeItem>* Next = Link->mPrev;
	while( Link && Link->mObject )
	{
		delete Link->mObject;
		Link = Next;
		Next = Next->mPrev;
	}
	mFlushList.ListUnlink();
	mFileName = (const char*)0;
	GemWorkspaceSetRoot( 0 );
	GemItemSetName( CGemRefString() );
	return true;
}
GLM_HOOK_SYM( 0x100a9560, "?GemWorkspaceClose@RGemWorkspaceFolder@GLM@@AAE_NXZ" )

/*-----------------------------------------------------------------------------
	The workspace's data.
-----------------------------------------------------------------------------*/

// (Stock 0x10087270.)
const char* RGemWorkspaceFolder::GemWorkspaceGetRoot()
{
	return *mRoot;
}
GLM_HOOK( 0x10087270, RGemWorkspaceFolder::GemWorkspaceGetRoot )

// The folder the files are under, made a full path (0: none). (Stock 0x100a5980.)
void RGemWorkspaceFolder::GemWorkspaceSetRoot( const char* Root )
{
	mRoot = Root;
	if( Root )
		mRoot = DISK_GetFullPath( Root );
}
GLM_HOOK( 0x100a5980, RGemWorkspaceFolder::GemWorkspaceSetRoot )

// The folder of the textures, made a full path (0: the root). (Stock 0x100a59f0.)
void RGemWorkspaceFolder::GemWorkspaceSetTexturesRoot( const char* Root )
{
	mTexturesRoot = Root;
	if( !Root )
		mTexturesRoot = *mRoot;
	else
		mTexturesRoot = DISK_GetFullPath( Root );
}
GLM_HOOK( 0x100a59f0, RGemWorkspaceFolder::GemWorkspaceSetTexturesRoot )

// (Stock 0x100a6600: Disk, the root folder on disk; else nothing, so that the items below are named from it.)
CDatString RGemWorkspaceFolder::GemItemGetFullName( bool Disk )
{
	if( Disk )
		return CDatString( mRoot );
	return CDatString( (const char*)0 );
}
GLM_HOOK_SYM( 0x100a6600, "?GemItemGetFullName@RGemWorkspaceFolder@GLM@@UAE?AVCDatString@2@_N@Z" )

// (Stock 0x100a6640.)
CDatString RGemWorkspaceFolder::RefPtrOwnerGetName()
{
	CDatString Name;
	Name.Printf( (char*)"Workspace: %s", GemItemGetName() );
	return Name;
}
GLM_HOOK_SYM( 0x100a6640, "?RefPtrOwnerGetName@RGemWorkspaceFolder@GLM@@UAE?AVCDatString@2@XZ" )

// (Stock 0x100aae80.)
GlmUnsignedLong RGemWorkspaceFolder::GemItemGetImageListIndex( bool )
{
	RGemImageList::StaticGetInstance();
	return 9;
}
GLM_HOOK_SYM( 0x100aae80, "?GemItemGetImageListIndex@RGemWorkspaceFolder@GLM@@UAEK_N@Z" )

// Tells every event spy. (Stock 0x100a51b0.)
void RGemWorkspaceFolder::GemWorkspaceEventSpyEvent( RGemTreeItem* Item, EGemTreeItemEvent Event )
{
	for( GlmUnsignedLong i=0; i<mEventSpies.mCount; i++ )
		if( IGemItemEventSpy* Spy = mEventSpies.mData[i] )
			Spy->GemItemEventSpyEvent( Item, Event );
}
GLM_HOOK( 0x100a51b0, RGemWorkspaceFolder::GemWorkspaceEventSpyEvent )

/*-----------------------------------------------------------------------------
	Loading.
-----------------------------------------------------------------------------*/

//
// Every .gem file of the current folder, as a file of Folder, and every folder below as a folder of it, loaded.
// (Stock 0x100acc90.)
//
static void GemWorkspaceLoadFolder( RGemFolder* Folder )
{
	TDatArray<CDatString> Names;
	DISK_FindFiles( "*.gem", Names, false, false );
	GlmUnsignedLong Progress = 0;
	for( GlmUnsignedLong i=0; i<Names.mCount; i++, Progress+=100 )
	{
		RGemFile* File = RGemFile::StaticNew();
		File->GemItemSetParent( Folder );
		File->GemItemSetName( CGemRefString( *Names.mData[i] ) );
		if( File->GemFileLoad() )
		{
			CDatString Text;
			Text.Printf( (char*)"Loaded \"%s\"", File->GemItemGetName() );
			LIB_SetProgress( Progress/Names.mCount, *Text, 0 );
		}
		else
			delete File;
	}
	DISK_FindFiles( "*.*", Names, true, false );
	for( GlmUnsignedLong i=0; i<Names.mCount; i++ )
	{
		CDatString Current;
		Current = DISK_GetCurrentFolder();
		if( DISK_SetCurrentFolder( *Names.mData[i] ) )
		{
			RGemFolder* Sub = RGemFolder::StaticNew();
			Sub->GemItemSetParent( Folder );
			Sub->GemItemSetName( CGemRefString( *Names.mData[i] ) );
			GemWorkspaceLoadFolder( Sub );
			DISK_SetCurrentFolder( *Current );
		}
	}
}
GLM_HOOK( 0x100acc90, GemWorkspaceLoadFolder )

//
// Reads a workspace file: the root folder of the files, the title, the textures' folder, the source control
// settings; then every file below the root, and the objects' links and attributes. (Stock 0x100ad090.)
//
bool RGemWorkspaceFolder::GemWorkspaceLoad( const char* FileName )
{
	GemWorkspaceClose();
	LIB_SetProgress( 0, "Reading workspace...", 0 );
	if( !FileName )
		return false;
	CDatString Path( DISK_GetFullPath( FileName ) );
	IFileRead* File = DISK_OpenFileRead( *Path );
	if( !File )
		return false;
	File->FileClose();

	char Value[256];
	GetPrivateProfileStringA( "Workspace", "RootFolder", "NULL", Value, sizeof(Value), *Path );
	if( !Value[0] || _stricmp( Value, "NULL" )==0 )
		return false;
	if( Value[strlen( Value )-1]=='\\' )
		Value[strlen( Value )-1] = 0;
	GemWorkspaceSetRoot( Value );
	GetPrivateProfileStringA( "Workspace", "Title", "Untitled", Value, sizeof(Value), *Path );
	GemItemSetName( CGemRefString( Value ) );
	mFileName = *Path;
	GetPrivateProfileStringA( "Workspace", "TexturesRoot", "NULL", Value, sizeof(Value), *Path );
	GemWorkspaceSetTexturesRoot( (Value[0] && _stricmp( Value, "NULL" )!=0) ? Value : 0 );
	if( _stricmp( LIB_GetAppName( false ), "GlmEd" )==0 )
	{
		GetPrivateProfileStringA( "Workspace", "NoEdit", "false", Value, sizeof(Value), *Path );
		if( _stricmp( Value, "true" )==0
		&&	!WIN_YesNoBox( "Load Workspace", (char*)"This workspace is marked as \"NoEdit\", meaning that it is\nintended for read-only use by another application.  Continuing\nto use this workspace may produce undesirable behavior.\n\nAre you sure you want to continue loading this workspace?" ) )
		{
			GemWorkspaceClose();
			return false;
		}
	}
	CDatString Current( DISK_GetCurrentFolder() );
	if( !DISK_SetCurrentFolder( *mRoot ) )
	{
		GemWorkspaceClose();
		return false;
	}
	if( !LIB_ArgOption( "novss", 0 ) )
	{
		CDatString IniPath, ProjectRoot, User, Password;
		GetPrivateProfileStringA( "Workspace", "VssIniPath", "NULL", Value, sizeof(Value), *Path );
		if( Value[0] && _stricmp( Value, "NULL" )!=0 )
			IniPath = Value;
		GetPrivateProfileStringA( "Workspace", "VssProjectRoot", "NULL", Value, sizeof(Value), *Path );
		if( Value[0] && _stricmp( Value, "NULL" )!=0 )
		{
			if( Value[strlen( Value )-1]=='/' )
				Value[strlen( Value )-1] = 0;
			ProjectRoot = Value;
		}
		GetPrivateProfileStringA( "Workspace", "VssUserName", "NULL", Value, sizeof(Value), *Path );
		if( Value[0] && _stricmp( Value, "NULL" )!=0 )
			User = Value;
		GetPrivateProfileStringA( "Workspace", "VssPassword", "NULL", Value, sizeof(Value), *Path );
		if( Value[0] && _stricmp( Value, "NULL" )!=0 )
			Password = Value;
		if( IniPath.mCount!=0 && IniPath.mCount-1!=0 && ProjectRoot.mCount!=0 && ProjectRoot.mCount-1!=0 )
		{
			LIB_SetProgress( 0, "Connecting to VSS Database...", 0 );
			RVssDatabase* Database = VSS_CreateDatabase( *IniPath, *User, *Password );
			void* Project = 0;
			if( Database )
			{
				Project = VssCall( Database, 9, *ProjectRoot );
				if( Project )
				{
					VssDelete( Project );
					mVssDatabase = Database;
					mVssProjectRoot = ProjectRoot;
				}
				else
					VssDelete( Database );
			}
			if( !Project && !WIN_YesNoBox( "Load Workspace", (char*)"Unable to bind to source control project.\nDo you want to continue to load and work disconnected?" ) )
			{
				GemWorkspaceClose();
				return false;
			}
		}
	}
	GemWorkspaceBeginFileLoading();
	LIB_SetProgress( 0, "Loading files...", 0 );
	GemWorkspaceLoadFolder( this );
	GemWorkspaceEndFileLoading( true );
	DISK_SetCurrentFolder( *Current );

	// Read-only when the root is not on a local drive.
	char Drive[256];
	strcpy( Drive, *mRoot );
	Drive[3] = 0;
	unsigned int DriveType = GetDriveTypeA( Drive );
	CDatString Message( "This workspace is being loaded in read-only mode.  You will not be allowed\nto add, rename, or delete files/folders, nor will you be allowed to save the\ncontents of modified files.  You may make modifications to files in memory,\nbut these changes will be lost when the workspace is closed.\n\n" );
	mReadOnly = false;
	const char* Why = 0;
	if( DriveType==0 /*DRIVE_UNKNOWN*/ || DriveType==1 /*DRIVE_NO_ROOT_DIR*/ )
		Why = "Read-only mode is being set because the workspace root's drive type is unrecognized.";
	else if( DriveType==4 /*DRIVE_REMOTE*/ )
		Why = "Read-only mode is being set because the workspace root is on a networked\ndrive, and may be accessed by other users while the workspace is open.\nIf you wish to make changes to workspace data and propogate these changes\nto a network, you should edit the data using a mirror on a local drive.";
	else if( DriveType==5 /*DRIVE_CDROM*/ )
		Why = "Read-only mode is being set because the workspace root is on a CD-ROM drive.";
	if( Why )
	{
		mReadOnly = true;
		Message.Appendf( (char*)Why );
	}
	if( mReadOnly )
		WIN_OkBox( "Read-Only Mode", (char*)*Message );
	return true;
}
GLM_HOOK( 0x100ad090, RGemWorkspaceFolder::GemWorkspaceLoad )

// Whether no file is being loaded. (Stock 0x100a51a0.)
bool RGemWorkspaceFolder::GemWorkspaceBeginFileLoading()
{
	return mLoadedFiles.mCount==0;
}
GLM_HOOK( 0x100a51a0, RGemWorkspaceFolder::GemWorkspaceBeginFileLoading )

//
// After the files are loaded: their links to each other found, their objects' attributes made, and files that
// were loaded again put in place of the old ones (the old objects' references moved to the new objects of the
// same name and type). (Stock 0x100aae90.)
//
bool RGemWorkspaceFolder::GemWorkspaceEndFileLoading( bool Progress )
{
	bool BrokenLinks = false;
	LIB_SetProgress( 0, "Postloading files...", 0 );
	for( GlmUnsignedLong i=0; i<mLoadedFiles.mCount; i++ )
	{
		RGemFile* File = mLoadedFiles.mData[i];
		if( !File )
			continue;
		if( File->mReloaded )
			File = File->mReloaded;
		File->GemFilePostLoad();
		if( File->mFlags & RGemFile::GEMFILE_BrokenLinks )
			BrokenLinks = true;
	}
	LIB_SetProgress( 0, "Initializing attributes...", 0 );
	for( GlmUnsignedLong i=0; i<mLoadedFiles.mCount; i++ )
	{
		RGemFile* File = mLoadedFiles.mData[i];
		if( !File )
			continue;
		if( File->mReloaded )
			File = File->mReloaded;
		for( FGemChildIterator It( File ); It; ++It )
			if( RGemObject* Object = GlmCast<RGemObject>( *It ) )
			{
				Object->mAttributes->AttrSetNotifyModify( false );
				Object->GemObjInitAttributes();
				Object->mAttributes->AttrSetNotifyModify( true );
			}
	}
	GlmUnsignedLong Percent = 0;
	for( GlmUnsignedLong i=0; i<mLoadedFiles.mCount; i++, Percent+=100 )
	{
		RGemFile* File = mLoadedFiles.mData[i];
		if( !File )
			continue;
		CDatString Text;
		if( !File->mReloaded )
		{
			Text.Printf( (char*)"Refreshing \"%s\"...", File->GemItemGetName() );
			LIB_SetProgress( Percent/mLoadedFiles.mCount, *Text, 0 );
			for( FGemChildIterator It( File ); It; ++It )
				if( RGemObject* Object = GlmCast<RGemObject>( *It ) )
					Object->GemItemPostEvent( GEMITEM_Added );
			continue;
		}
		Text.Printf( (char*)"Reloading \"%s\"...", File->GemItemGetName() );
		LIB_SetProgress( Percent/mLoadedFiles.mCount, *Text, 0 );
		// Every reference to an old object to the new one of the same name and type, or to nothing.
		for( FGemChildIterator It( File ); It; ++It )
		{
			RGemObject* Old = GlmCast<RGemObject>( *It );
			if( !Old )
				continue;
			bool Found = false;
			for( FGemChildIterator New( File->mReloaded ); New; ++New )
			{
				RGemObject* Object = GlmCast<RGemObject>( *New );
				if( Object
				&&	Old->GemItemGetNameRef().mIndex==Object->GemItemGetNameRef().mIndex
				&&	Old->GemObjGetTypeNameRef().mIndex==Object->GemObjGetTypeNameRef().mIndex )
				{
					Old->SetReferences( Object, false );
					Found = true;
					break;
				}
			}
			if( !Found )
				Old->SetReferences( 0, true );
		}
		// The old objects deleted, the new ones moved over.
		for( FGemChildIterator It( File ); It; ++It )
			if( RGemObject* Old = GlmCast<RGemObject>( *It ) )
				delete Old;
		for( FGemChildIterator It( File->mReloaded ); It; ++It )
			if( RGemObject* Object = GlmCast<RGemObject>( *It ) )
				Object->GemItemSetParent( File );
		RGemFile* Reloaded = File->mReloaded;
		GlmUnsignedLong Left = 0;
		for( TDatTreeItem<RGemTreeItem>* Link = Reloaded->mChildPrev; Link!=Reloaded->ChildHead(); Link = Link->mPrev )
			Left++;
		if( Left )
			LOG_Logf( (char*)"RGemWorkspaceFolder::GemWorkspaceEndFileLoading : Reloader file for \"%s\" not empty", File->GemItemGetName() );
		File->mFlags &= ~RGemFile::GEMFILE_BrokenLinks;
		if( Reloaded->mFlags & RGemFile::GEMFILE_BrokenLinks )
			File->mFlags |= RGemFile::GEMFILE_BrokenLinks;
		File->mFlags &= ~RGemFile::GEMFILE_Modified;
		File->GemItemPostEvent( GEMITEM_Reloaded );
		if( File->mReloaded )
			delete File->mReloaded;
		File->mReloaded = 0;
		Sleep( 0 );
	}
	if( BrokenLinks && Progress )
		WIN_OkBox( "Load Files", (char*)"One or more files was loaded with broken object links.\n\nMake sure to reload these files once the link destination(s) are re-established,\nor re-establish the links manually, before making other extensive changes.\nDo not modify and save these files while the links are still broken, or the links\nmay be permanently lost.\n\nCheck the log window (or log file) for details on which files and links need repair." );
	mLoadedFiles.Remove( 0, mLoadedFiles.mCount );
	mLoadedFiles.Shrink();
	return true;
}
GLM_HOOK( 0x100aae90, RGemWorkspaceFolder::GemWorkspaceEndFileLoading )

/*-----------------------------------------------------------------------------
	The clock: letting go of data not used.
-----------------------------------------------------------------------------*/

//
// The data of every object that was last asked for more than Seconds ago and is not modified is deleted (it is
// read again when it is asked for). The bytes of memory that came free. (Stock 0x100a9770.)
//
GlmUnsignedLong RGemWorkspaceFolder::GemWorkspaceFlush( float Seconds )
{
	float Now = mTime;
	GlmUnsignedLong Freed = 0;
	RGemObject::CFlushLink* Link = mFlushList.mNext;
	while( Link!=&mFlushList )
	{
		RGemObject::CFlushLink* Next = Link->mNext;
		if( Link->mTime > Now - Seconds )
			break;
		RGemObject* Object = Link->mObject;
		if( Object && !Object->GemItemGetModified() )
		{
			RGemObjectData* Data = GlmCast<RGemObjectData>( Object->FirstChild() );
			if( Data )
			{
				GlmUnsignedLong Before = MEM_GetAlloc()->MemGetBytes();
				Data->Unlink();
				Data->mParent = 0;
				delete Data;
				GlmUnsignedLong After = MEM_GetAlloc()->MemGetBytes();
				Link->ListUnlink();
				Freed += Before - After;
			}
		}
		Link = Next;
	}
	return Freed;
}
GLM_HOOK( 0x100a9770, RGemWorkspaceFolder::GemWorkspaceFlush )

} // namespace GLM

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
