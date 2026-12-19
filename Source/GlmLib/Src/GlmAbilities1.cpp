/*=============================================================================
	GlmAbilities1.cpp: abilities of the stock module 10158000-10162800 (part
	6a of the rewrite): child scripts, hiding an entity, sounds, material
	fades and the surface walkers, written from the stock GlmLib.dll; each
	function names the stock function it is. Declarations: GlmAbilities1.h.
	(Lip sync: GlmLipsyncAbility.cpp.)

	Hook groups (GLM_HOOKS pieces): one per class, its name.
=============================================================================*/

#include "GlmAbilities1Private.h"

#if U2_STOCK_ABI
extern "C" __declspec(dllimport) int __stdcall PlaySoundA( const char* Sound, void* Module, unsigned long Flags );
#else
// (Natively Golem plays no sound files of its own: the stock one played a .wav by name, asynchronously. Logged.)
static int PlaySoundA( const char* Sound, void* Module, GLM::GlmUnsignedLong Flags )
{
	GLM::LOG_Logf( (char*)"APlaySound: \"%s\" not played (no sound of Golem's own natively)", Sound ? Sound : "" );
	return 0;
}
#endif

namespace GLM
{

// The classes' registrations, all alike: an ability class (an AClass) or a plain class, with the class's StaticNew,
// under the base class (also as its interface at 0), then StaticClassInit.
#define ABIL_CLASS(Class,ClassType,BaseClass,Init) \
	{ \
		if( !sClass ) \
		{ \
			sClass = ClassType::StaticNew(); \
			sClass->ClassInit( #Class, BaseClass::StaticGetClass(), 0, (RObject* (*)())StaticNew ); \
			sClass->AddInterface( BaseClass::StaticGetClass(), 0 ); \
			Init; \
		} \
		return sClass; \
	}

// A new object of a class whose constructor the stock StaticNew has inline: the memory cleared first.
template<class T> static T* AbilNew()
{
	void* Memory = MEM_GetAlloc()->MemMalloc( sizeof(T) );
	memset( Memory, 0, sizeof(T) );
	return Memory ? GlmConstruct<T>( Memory ) : 0;
}

/*-----------------------------------------------------------------------------
	AExecChildScript.
-----------------------------------------------------------------------------*/

// (Stock: inline in StaticNew 0x1015f280.)
AExecChildScript::AExecChildScript()
{}
// (Stock 0x1015eb90.)
AExecChildScript::~AExecChildScript()
{}
GLM_HOOK_SYM( 0x1015eb90, "??1AExecChildScript@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015ec50, FScriptDeleter<AExecChildScript>::Delete )

// (Stock 0x1015f280.)
AExecChildScript* AExecChildScript::StaticNew()
{
	return AbilNew<AExecChildScript>();
}
GLM_HOOK( 0x1015f280, AExecChildScript::StaticNew )

// (Stock 0x10161ba0.)
AClass* AExecChildScript::StaticGetClass()
ABIL_CLASS( AExecChildScript, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161ba0, AExecChildScript::StaticGetClass )
// (Stock 0x10161f10.)
RClass* AExecChildScript::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x10161f10, "?GetClass@AExecChildScript@GLM@@UAEPAVRClass@2@XZ" )

// (Stock 0x101616e0.)
void AExecChildScript::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "ExecChildScript";
	Class->mNames[1] = "Execute Child Script";
	StaticGetClass()->AbilityClassSetCategoryName( "General Abilities" );
	StaticGetClass()->mDescription = "Executes another script as a child process of this thread";
	StaticGetClass()->AbilityClassAddParamString( "ScriptName", 1, "Name of child script to execute" )->ParamGetValue( 0, true )->ValueSetString( "" );
	StaticGetClass()->AbilityClassAddParamFloat( "RateMultiplier", 1, "Multiplies the child script playrate by this amount" )->ParamGetValue( 0, true )->ValueSetFloat( 1.f );
	StaticGetClass()->AbilityClassAddParamFloat( "StartFrame", 1, "Frame in child script to begin execution" )->ParamGetValue( 0, true )->ValueSetFloat( 0.f );
}
GLM_HOOK( 0x101616e0, AExecChildScript::StaticClassInit )

// The child: the entity's script ScriptName, spawned on the entity. (Stock 0x1015f8c0.)
bool AExecChildScript::AbilityInit()
{
	mRate = AbilParam( mParams, "RateMultiplier" )->ValueGetFloat();
	mStartFrame = AbilParam( mParams, "StartFrame" )->ValueGetFloat();
	mProcess = 0;
	AClass::IParamValue* Name = AbilParam( mParams, "ScriptName" );
	REntEntity* Entity = AbilEntity( mThread );
	const char* ScriptName = Name->ValueGetString();
	IEntScript* Script = Entity->EntityGetAnimNamed( ScriptName );
	if( !Script )
		return false;
	IEntScriptProcess* Process = mThread->ThreadGetProcess();
	mProcess = Script->EntScriptSpawnProcess( Process->ProcessGetEntity() );
	return mProcess!=0;
}
GLM_HOOK_SYM( 0x1015f8c0, "?AbilityInit@AExecChildScript@GLM@@UAE_NXZ" )

// The child's frame follows the thread's time (looped over the child's frames, backwards too), its blend the
// process's; then it runs. (Stock 0x1015def0.)
bool AExecChildScript::AbilityEval()
{
	if( !mProcess )
		return false;
	IEntScript* Script = mProcess->ProcessGetScript();
	if( !Script )
		return false;
	float Frame;
	double Time = mThread->ThreadGetTime() * mRate + mStartFrame;
	if( Time >= 0.f )
		Frame = (float)fmod( Time, (double)Script->EntScriptGetFrameCount() );
	else
	{
		double Back = -Time;
		float Rest = (float)fmod( Back, (double)Script->EntScriptGetFrameCount() );
		Frame = Script->EntScriptGetFrameCount() - Rest;
	}
	mProcess->ProcessSetFrame( Frame );
	mProcess->ProcessSetBlend( mThread->ThreadGetProcess()->ProcessGetBlend() );
	mProcess->ProcessSetBlendTime( mThread->ThreadGetProcess()->ProcessGetBlendTime() );
	return mProcess->ProcessUpdate();
}
GLM_HOOK_SYM( 0x1015def0, "?AbilityEval@AExecChildScript@GLM@@UAE_NXZ" )

// (Stock 0x1015da90.)
EEntVertexEvalBufferUse AExecChildScript::AbilityVertexEvalGetUse( EEntVertexEvalBuffer Buffer )
{
	if( mProcess )
		return mProcess->ProcessVertexEvalGetUse( Buffer );
	return ENTVEBU_None;
}
GLM_HOOK_SYM( 0x1015da90, "?AbilityVertexEvalGetUse@AExecChildScript@GLM@@UAE?AW4EEntVertexEvalBufferUse@2@W4EEntVertexEvalBuffer@2@@Z" )

// (Stock 0x1015dab0.)
bool AExecChildScript::AbilityVertexEval( CEntVertexEval& Eval )
{
	if( mProcess )
		return mProcess->ProcessVertexEval( Eval );
	return false;
}
GLM_HOOK_SYM( 0x1015dab0, "?AbilityVertexEval@AExecChildScript@GLM@@UAE_NAAVCEntVertexEval@2@@Z" )

// (Stock 0x1015dad0: the child process destroyed; the pointer is kept.)
bool AExecChildScript::AbilityExit()
{
	if( mProcess )
		mProcess->ProcessDestroy();
	return true;
}
GLM_HOOK_SYM( 0x1015dad0, "?AbilityExit@AExecChildScript@GLM@@UAE_NXZ" )

/*-----------------------------------------------------------------------------
	AHideEntity and its count, RAbilHideEntityProp.
-----------------------------------------------------------------------------*/

// (Stock: inline in StaticNew 0x1015f2c0 and AHideEntity::AbilityInit 0x10161f40.)
RAbilHideEntityProp::RAbilHideEntityProp()
:	mCount( 0 )
{}
// (Stock 0x1015ecd0.)
RAbilHideEntityProp::~RAbilHideEntityProp()
{}
GLM_HOOK_SYM( 0x1015ecd0, "??1RAbilHideEntityProp@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015ed70, FScriptDeleter<RAbilHideEntityProp>::Delete )

// (Stock 0x1015f2c0.)
RAbilHideEntityProp* RAbilHideEntityProp::StaticNew()
{
	return AbilNew<RAbilHideEntityProp>();
}
GLM_HOOK( 0x1015f2c0, RAbilHideEntityProp::StaticNew )

// (Stock 0x10161bf0: no StaticClassInit.)
RClass* RAbilHideEntityProp::StaticGetClass()
ABIL_CLASS( RAbilHideEntityProp, RClass, REntPropertyObject, (void)0 )
GLM_HOOK( 0x10161bf0, RAbilHideEntityProp::StaticGetClass )
// (Stock 0x10161f20.)
RClass* RAbilHideEntityProp::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x10161f20, "?GetClass@RAbilHideEntityProp@GLM@@UAEPAVRClass@2@XZ" )
// (Stock 0x10161ed0.)
GLM_HOOK( 0x10161ed0, GlmCast<RAbilHideEntityProp> )

// (Stock: inline in StaticNew 0x1015f310.)
AHideEntity::AHideEntity()
{}
// (Stock 0x1015edf0.)
AHideEntity::~AHideEntity()
{}
GLM_HOOK_SYM( 0x1015edf0, "??1AHideEntity@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015ee90, FScriptDeleter<AHideEntity>::Delete )

// (Stock 0x1015f310.)
AHideEntity* AHideEntity::StaticNew()
{
	return AbilNew<AHideEntity>();
}
GLM_HOOK( 0x1015f310, AHideEntity::StaticNew )

// (Stock 0x10161c40.)
AClass* AHideEntity::StaticGetClass()
ABIL_CLASS( AHideEntity, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161c40, AHideEntity::StaticGetClass )
// (Stock 0x10161f30.)
RClass* AHideEntity::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x10161f30, "?GetClass@AHideEntity@GLM@@UAEPAVRClass@2@XZ" )

// (Stock 0x1015f980.)
void AHideEntity::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "HideEntity";
	Class->mNames[1] = "Hide Entity";
	StaticGetClass()->AbilityClassSetCategoryName( "General Abilities" );
	StaticGetClass()->mDescription = "Sets the entity's \"hidden\" flag for the duration of the ability.\nScripts are processed normally on hidden entities, but rendering will\nnot be performed.  Note that this flag does not propogate to attachments,\nwhich would need to use Hide Entity themselves in order to be hidden.";
}
GLM_HOOK( 0x1015f980, AHideEntity::StaticClassInit )

// The entity's count of hide abilities up by one (the property made at the first); the first sets the entity's flag
// 1 (not drawn). (Stock 0x10161f40.)
bool AHideEntity::AbilityInit()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	IEntProperty* Property = Entity->EntityGetProperty( "HideEntityRefCount" );
	RAbilHideEntityProp* Count;
	if( !Property )
	{
		Count = AbilNew<RAbilHideEntityProp>();
		Entity->EntitySetProperty( "HideEntityRefCount", Count, false );
	}
	else
		Count = GlmCast<RAbilHideEntityProp>( Property->PropertyGetObject() );
	if( !Count )
		return false;
	if( !Count->mCount )
		Entity->EntitySetFlags( Entity->EntityGetFlags() | 1 );
	Count->mCount++;
	return true;
}
GLM_HOOK_SYM( 0x10161f40, "?AbilityInit@AHideEntity@GLM@@UAE_NXZ" )

// (Stock 0x1015db90.)
bool AHideEntity::AbilityEval()
{
	return true;
}
GLM_HOOK_SYM( 0x1015db90, "?AbilityEval@AHideEntity@GLM@@UAE_NXZ" )

// The count down by one; at none, the flag cleared and the property gone. (Stock 0x10162010.)
bool AHideEntity::AbilityExit()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	IEntProperty* Property = Entity->EntityGetProperty( "HideEntityRefCount" );
	if( !Property )
		return false;
	RAbilHideEntityProp* Count = GlmCast<RAbilHideEntityProp>( Property->PropertyGetObject() );
	if( !Count )
		return false;
	if( Count->mCount )
		Count->mCount--;
	if( !Count->mCount )
	{
		Entity->EntitySetFlags( Entity->EntityGetFlags() & ~1u );
		Property->PropertyDestroy();
	}
	return true;
}
GLM_HOOK_SYM( 0x10162010, "?AbilityExit@AHideEntity@GLM@@UAE_NXZ" )

/*-----------------------------------------------------------------------------
	APlaySound.
-----------------------------------------------------------------------------*/

// (Stock 0x1015f640.)
APlaySound::APlaySound()
{}
GLM_HOOK_SYM( 0x1015f640, "??0APlaySound@GLM@@QAE@XZ" )
// (Stock 0x1015f690.)
APlaySound::~APlaySound()
{}
GLM_HOOK_SYM( 0x1015f690, "??1APlaySound@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015f7a0, FScriptDeleter<APlaySound>::Delete )

// (Stock 0x1015f860.)
APlaySound* APlaySound::StaticNew()
{
	return AbilNew<APlaySound>();
}
GLM_HOOK( 0x1015f860, APlaySound::StaticNew )

// (Stock 0x10161e70.)
AClass* APlaySound::StaticGetClass()
ABIL_CLASS( APlaySound, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161e70, APlaySound::StaticGetClass )
// (Stock 0x101627e0.)
RClass* APlaySound::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x101627e0, "?GetClass@APlaySound@GLM@@UAEPAVRClass@2@XZ" )

// (Stock 0x10161b20.)
void APlaySound::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "PlaySound";
	Class->mNames[1] = "Play Sound File";
	StaticGetClass()->AbilityClassSetCategoryName( "Editor-Only Abilities" );
	StaticGetClass()->mDescription = "Plays a WAV sound within the editor.  The ability is ignored by external programs.";
	StaticGetClass()->AbilityClassAddParamString( "SoundFileName", 1, "Full path of sound file to play" )->ParamGetValue( 0, true )->ValueSetString( "c:\\MyDirectory\\MySound.wav" );
}
GLM_HOOK( 0x10161b20, APlaySound::StaticClassInit )

// Only in the editor (the application "GlmEd"); elsewhere the sound counts as played. (Stock 0x10161620.)
bool APlaySound::AbilityInit()
{
	if( !_stricmp( LIB_GetAppName( false ), "GlmEd" ) )
	{
		mFileName = AbilParam( mParams, "SoundFileName" )->ValueGetString();
		mPlayed = false;
		return true;
	}
	mPlayed = true;
	return true;
}
GLM_HOOK_SYM( 0x10161620, "?AbilityInit@APlaySound@GLM@@UAE_NXZ" )

// (Stock 0x1015dd40: SND_ASYNC | SND_FILENAME.)
bool APlaySound::AbilityEval()
{
	if( !mPlayed )
	{
		PlaySoundA( *mFileName, 0, 0x20001 );
		mPlayed = true;
	}
	return true;
}
GLM_HOOK_SYM( 0x1015dd40, "?AbilityEval@APlaySound@GLM@@UAE_NXZ" )

/*-----------------------------------------------------------------------------
	AMaterialAlphaFader and AMaterialColorTest.
-----------------------------------------------------------------------------*/

// (Stock: inline in StaticNew 0x1015f390.)
AMaterialAlphaFader::AMaterialAlphaFader()
{}
// (Stock 0x1015f0b0.)
AMaterialAlphaFader::~AMaterialAlphaFader()
{}
GLM_HOOK_SYM( 0x1015f0b0, "??1AMaterialAlphaFader@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015f180, FScriptDeleter<AMaterialAlphaFader>::Delete )

// (Stock 0x1015f390.)
AMaterialAlphaFader* AMaterialAlphaFader::StaticNew()
{
	return AbilNew<AMaterialAlphaFader>();
}
GLM_HOOK( 0x1015f390, AMaterialAlphaFader::StaticNew )

// (Stock 0x10161e20.)
AClass* AMaterialAlphaFader::StaticGetClass()
ABIL_CLASS( AMaterialAlphaFader, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161e20, AMaterialAlphaFader::StaticGetClass )
// (Stock 0x101627d0.)
RClass* AMaterialAlphaFader::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x101627d0, "?GetClass@AMaterialAlphaFader@GLM@@UAEPAVRClass@2@XZ" )

// (Stock 0x10161a70.)
void AMaterialAlphaFader::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "MaterialAlphaFader";
	Class->mNames[1] = "Material Alpha Fader";
	StaticGetClass()->AbilityClassSetCategoryName( "Material Abilities" );
	StaticGetClass()->mDescription = "Fades the constant color alpha value of an entity's materials over time";
	StaticGetClass()->AbilityClassAddParamFloat( "FadeFrameCount", 1, "Number of frames to fade alpha from opaque to invisible" )->ParamGetValue( 0, true )->ValueSetFloat( 30.f );
	StaticGetClass()->AbilityClassAddParamBoolean( "UseNoDepthWrite", 1, "Force no-depth-write material flag on during the fade" )->ParamGetValue( 0, true )->ValueSetInt( 0 );
}
GLM_HOOK( 0x10161a70, AMaterialAlphaFader::StaticClassInit )

// (Stock 0x101615d0.)
bool AMaterialAlphaFader::AbilityInit()
{
	mFadeFrames = AbilParam( mParams, "FadeFrameCount" )->ValueGetFloat();
	mNoDepthWrite = AbilParam( mParams, "UseNoDepthWrite" )->ValueGetInt()!=0;
	return true;
}
GLM_HOOK_SYM( 0x101615d0, "?AbilityInit@AMaterialAlphaFader@GLM@@UAE_NXZ" )

// The alpha of colour 4 (the constant colour) of every material of the entity: from opaque to none over the fade's
// frames (a negative count fades in). (Stock 0x1015e6e0.)
bool AMaterialAlphaFader::AbilityEval()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	float Faded;
	if( mFadeFrames > 0.f )
	{
		Faded = mThread->ThreadGetTime() / mFadeFrames;
		if( Faded > 1.f )
			Faded = 1.f;
	}
	else
	{
		Faded = 1.f - -(mThread->ThreadGetTime() / mFadeFrames);
		if( Faded < 0.f )
			Faded = 0.f;
	}
	float Alpha = 1.f - Faded;
	for( GlmUnsignedLong i=0; i<Entity->EntityGetMaterialCount(); i++ )
	{
		REntMaterial* Material = Entity->EntityGetMaterial( i, false );
		if( Material )
		{
			GlmUnsignedLong Color = Material->MaterialGetColor( (EEntMaterialColor)4 ) & 0xffffff;
			Material->MaterialSetColor( (EEntMaterialColor)4, Color | ((GlmUnsignedLong)(GlmLong)(Alpha * 255.f) << 24) );
			if( mNoDepthWrite )
				Material->MaterialSetFlags( Material->MaterialGetFlags() | 0x10000 );
		}
	}
	return true;
}
GLM_HOOK_SYM( 0x1015e6e0, "?AbilityEval@AMaterialAlphaFader@GLM@@UAE_NXZ" )

// Each material's colour 4 and flags back to the model's. (Stock 0x1015e800.)
bool AMaterialAlphaFader::AbilityExit()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	for( GlmUnsignedLong i=0; i<Entity->EntityGetMaterialCount(); i++ )
	{
		REntMaterial* Material = Entity->EntityGetMaterial( i, false );
		REntMaterial* Model;
		if( Material && (Model = Entity->EntityGetMaterial( i, true ))!=0 )
		{
			Material->MaterialSetColor( (EEntMaterialColor)4, Model->MaterialGetColor( (EEntMaterialColor)4 ) );
			Material->MaterialSetFlags( Model->MaterialGetFlags() );
		}
	}
	return true;
}
GLM_HOOK_SYM( 0x1015e800, "?AbilityExit@AMaterialAlphaFader@GLM@@UAE_NXZ" )

// (Stock 0x10161dd0.)
AClass* AMaterialColorTest::StaticGetClass()
ABIL_CLASS( AMaterialColorTest, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161dd0, AMaterialColorTest::StaticGetClass )

// (Stock 0x101619f0.)
void AMaterialColorTest::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "MaterialColorTest";
	Class->mNames[1] = "Material Color Warp";
	StaticGetClass()->AbilityClassSetCategoryName( "Material Abilities" );
	StaticGetClass()->mDescription = "Experimental ability which performs a hue warping of the constant color of a material.";
	StaticGetClass()->AbilityClassAddParamFloat( "RateMultiplier", 1, "Multiplies the script playrate by this amount to determine actual playrate" )->ParamGetValue( 0, true )->ValueSetFloat( 1.f );
}
GLM_HOOK( 0x101619f0, AMaterialColorTest::StaticClassInit )

/*-----------------------------------------------------------------------------
	RSurfaceWalkerAttachment.
-----------------------------------------------------------------------------*/

// (Stock 0x1015f9d0; the memory is cleared by StaticNew.)
RSurfaceWalkerAttachment::RSurfaceWalkerAttachment()
:	mOwner( 0 )
,	mIndex( 0 )
,	mNode( 0 )
,	mEntity( 0 )
,	mCoords( 0 )
,	mFlags( 2 )
,	mBlueprint( 0 )
,	mWalkers( 0 )
,	mEmitBlend( 1.f )
{}
GLM_HOOK_SYM( 0x1015f9d0, "??0RSurfaceWalkerAttachment@GLM@@QAE@XZ" )		// (every virtual of the class is written)

// The walkers' entity deleted with the attachment. (Stock 0x101621a0.)
RSurfaceWalkerAttachment::~RSurfaceWalkerAttachment()
{
	if( GlmCast<REntEntity>( mEntity.mLink->mObject ) )
	{
		if( REntEntity* Entity = GlmCast<REntEntity>( mEntity.mLink->mObject ) )
			delete Entity;
	}
}
GLM_HOOK_SYM( 0x101621a0, "??1RSurfaceWalkerAttachment@GLM@@UAE@XZ" )
GLM_HOOK( 0x10162170, FScriptDeleter<RSurfaceWalkerAttachment>::Delete )

// (Stock 0x10161680.)
RObject* RSurfaceWalkerAttachment::StaticNew()
{
	return AbilNew<RSurfaceWalkerAttachment>();
}
GLM_HOOK( 0x10161680, RSurfaceWalkerAttachment::StaticNew )

// (Stock 0x10161c90 and its thunk 0x10162090, the class's GetClass.)
GLM_VAR( RClass*, GSurfaceWalkerClass, 0x102b7650 )
RClass* RSurfaceWalkerAttachment::StaticGetClass()
{
	RClass*& sClass = GSurfaceWalkerClass();
	ABIL_CLASS( RSurfaceWalkerAttachment, RClass, REntAttachment, (void)0 )
}
GLM_HOOK( 0x10161c90, RSurfaceWalkerAttachment::StaticGetClass )
RClass* RSurfaceWalkerAttachment::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x10162090, "?GetClass@RSurfaceWalkerAttachment@GLM@@UAEPAVRClass@2@XZ" )
// (Stock 0x10161ef0.)
GLM_HOOK( 0x10161ef0, GlmCast<RSurfaceWalkerAttachment> )

// (Stock 0x101614f0.)
bool RSurfaceWalkerAttachment::AttachmentSetEntity( REntEntity* Entity )
{
	mOwner.Set( (RObject*)Entity );
	return true;
}
GLM_HOOK_SYM( 0x101614f0, "?AttachmentSetEntity@RSurfaceWalkerAttachment@GLM@@UAE_NPAVREntEntity@2@@Z" )
// (Stock 0x10162140.)
REntEntity* RSurfaceWalkerAttachment::AttachmentGetOwner()
{
	return GlmCast<REntEntity>( mOwner.mLink->mObject );
}
GLM_HOOK_SYM( 0x10162140, "?AttachmentGetOwner@RSurfaceWalkerAttachment@GLM@@UAEPAVREntEntity@2@XZ" )
// (Stock 0x1015fbb0.)
bool RSurfaceWalkerAttachment::AttachmentSetIndex( GlmUnsignedLong Index )
{
	mIndex = Index;
	return true;
}
GLM_HOOK_SYM( 0x1015fbb0, "?AttachmentSetIndex@RSurfaceWalkerAttachment@GLM@@UAE_NK@Z" )
// (Stock 0x1015fbc0.)
GlmUnsignedLong RSurfaceWalkerAttachment::AttachmentGetIndex()
{
	return mIndex;
}
GLM_HOOK_SYM( 0x1015fbc0, "?AttachmentGetIndex@RSurfaceWalkerAttachment@GLM@@UAEKXZ" )
// (Stock 0x10161550.)
bool RSurfaceWalkerAttachment::AttachmentSetName( const char* Name )
{
	mName = Name;
	return true;
}
GLM_HOOK_SYM( 0x10161550, "?AttachmentSetName@RSurfaceWalkerAttachment@GLM@@UAE_NPBD@Z" )
// (Stock 0x10161570.)
const char* RSurfaceWalkerAttachment::AttachmentGetName()
{
	return ScriptRefText( mName.mIndex );
}
GLM_HOOK_SYM( 0x10161570, "?AttachmentGetName@RSurfaceWalkerAttachment@GLM@@UAEPBDXZ" )
// (Stock 0x10161510.)
bool RSurfaceWalkerAttachment::AttachmentSetNode( REntNode* Node )
{
	mNode.Set( (RObject*)Node );
	return true;
}
GLM_HOOK_SYM( 0x10161510, "?AttachmentSetNode@RSurfaceWalkerAttachment@GLM@@UAE_NPAVREntNode@2@@Z" )
// (Stock 0x10162150.)
REntNode* RSurfaceWalkerAttachment::AttachmentGetNode()
{
	return GlmCast<REntNode>( mNode.mLink->mObject );
}
GLM_HOOK_SYM( 0x10162150, "?AttachmentGetNode@RSurfaceWalkerAttachment@GLM@@UAEPAVREntNode@2@XZ" )
// (Stock 0x10161530.)
bool RSurfaceWalkerAttachment::AttachmentSetAttached( REntEntity* Entity )
{
	mEntity.Set( (RObject*)Entity );
	return true;
}
GLM_HOOK_SYM( 0x10161530, "?AttachmentSetAttached@RSurfaceWalkerAttachment@GLM@@UAE_NPAVREntEntity@2@@Z" )
// (Stock 0x10162160.)
REntEntity* RSurfaceWalkerAttachment::AttachmentGetEntity()
{
	return GlmCast<REntEntity>( mEntity.mLink->mObject );
}
GLM_HOOK_SYM( 0x10162160, "?AttachmentGetEntity@RSurfaceWalkerAttachment@GLM@@UAEPAVREntEntity@2@XZ" )
// (Stock 0x1015fbf0.)
GlmUnsignedLong RSurfaceWalkerAttachment::AttachmentGetCoordsCount()
{
	return mCoords.mCount;
}
GLM_HOOK_SYM( 0x1015fbf0, "?AttachmentGetCoordsCount@RSurfaceWalkerAttachment@GLM@@UAEKXZ" )
// (Stock 0x1015fcb0: the array grows to Index.)
bool RSurfaceWalkerAttachment::AttachmentSetCoords( GlmUnsignedLong Index, const VCoords3& Coords )
{
	if( Index>=mCoords.mCount )
		((FScriptArray<VCoords3>&)mCoords).AddNew( Index - mCoords.mCount + 1 );	// (stock 0x1014eb60)
	mCoords.mData[Index] = Coords;
	return true;
}
GLM_HOOK_SYM( 0x1015fcb0, "?AttachmentSetCoords@RSurfaceWalkerAttachment@GLM@@UAE_NKABVVCoords3@2@@Z" )
// (Stock 0x1015fc00: the identity past the end.)
VCoords3 RSurfaceWalkerAttachment::AttachmentGetCoords( GlmUnsignedLong Index )
{
	if( Index>=mCoords.mCount )
		return VCoords3();
	return mCoords.mData[Index];
}
GLM_HOOK_SYM( 0x1015fc00, "?AttachmentGetCoords@RSurfaceWalkerAttachment@GLM@@UAE?AVVCoords3@2@K@Z" )
// (Stock 0x1015fbd0: flag 2 always set.)
bool RSurfaceWalkerAttachment::AttachmentSetFlags( GlmUnsignedLong Flags )
{
	mFlags = Flags | 2;
	return true;
}
GLM_HOOK_SYM( 0x1015fbd0, "?AttachmentSetFlags@RSurfaceWalkerAttachment@GLM@@UAE_NK@Z" )
// (Stock 0x1015fbe0.)
GlmUnsignedLong RSurfaceWalkerAttachment::AttachmentGetFlags()
{
	return mFlags;
}
GLM_HOOK_SYM( 0x1015fbe0, "?AttachmentGetFlags@RSurfaceWalkerAttachment@GLM@@UAEKXZ" )

// From the blueprint's attributes of the attachment's index: AttachBlueprint (the walkers' blueprint), AttachName,
// AttachScript; the walkers' entity is made by WalkersSetActive. (Stock 0x10161ce0.)
bool RSurfaceWalkerAttachment::AttachmentInit( REntEntity* Entity, IGemAttrTable* Attributes, GlmUnsignedLong Index )
{
	RGemBlueprintBase* Blueprint = GlmCast<RGemBlueprintBase>( Attributes->AttrGetObject( Attributes->AttrFind( "AttachBlueprint", Index ), 0 ) );
	if( !Blueprint )
		return false;
	AttachmentSetName( Attributes->AttrGetString( Attributes->AttrFind( "AttachName", Index ), "" ) );
	mBlueprint.Set( Blueprint );
	mScript = Attributes->AttrGetString( Attributes->AttrFind( "AttachScript", Index ), 0 );
	return true;
}
GLM_HOOK_SYM( 0x10161ce0, "?AttachmentInit@RSurfaceWalkerAttachment@GLM@@UAE_NPAVREntEntity@2@PAVIGemAttrTable@2@K@Z" )

// Active: the walkers' entity made from the blueprint (when there is none), running AttachScript on its channel 0;
// else the entity deleted. (Stock 0x101620a0.)
bool RSurfaceWalkerAttachment::WalkersSetActive( bool Active )
{
	REntEntity* Entity = AttachmentGetEntity();
	if( !Active )
	{
		if( Entity )
		{
			delete Entity;
			AttachmentSetAttached( 0 );
		}
		return true;
	}
	if( Entity )
		return true;
	RGemBlueprintBase* Blueprint = GlmCast<RGemBlueprintBase>( mBlueprint.mLink->mObject );
	Entity = static_cast<IEntEntityFactory*>( Blueprint )->EntityFactoryNew( 0 );
	if( !Entity )
		return false;
	if( mScript.mIndex )
	{
		if( IEntScript* Script = Entity->EntityGetAnimNamed( *mScript ) )
			Entity->EntitySetChannelProcess( 0, Script->EntScriptSpawnProcess( Entity ), false );
	}
	AttachmentSetAttached( Entity );
	return true;
}
GLM_HOOK( 0x101620a0, RSurfaceWalkerAttachment::WalkersSetActive )

/*-----------------------------------------------------------------------------
	The walkers' walk (AttachmentVertexUpdate and its helpers). Floating
	point as the stock's x87 code has it: what the stock keeps in a
	register is a double here, what it stores a float.
-----------------------------------------------------------------------------*/

// The links of a model level as the walkers read them (GlmModel.h's SEntModelLinksPoint, ...Edge, ...Tri): a point's
// edges and triangles are runs of the connect list; an edge goes from one point to another and knows its twin (the
// edge back); a triangle names its three edges.
struct FWalkerLinkPoint
{
	unsigned short	mEdgeCount;			// 0x00: the edges from the point
	unsigned short	mTriCount;			// 0x02: the triangles at the point
	GlmUnsignedLong	mFirstEdge;			// 0x04: in the connect list
	GlmUnsignedLong	mFirstTri;			// 0x08: in the connect list
};
struct FWalkerLinkEdge
{
	unsigned short	mPoint0;			// 0x00: from
	unsigned short	mPoint1;			// 0x02: to
	unsigned short	mTwin;				// 0x04: the edge from mPoint1 to mPoint0
	unsigned short	mRetailUnknown06;	// 0x06
	GlmUnsignedLong	mRetailUnknown08;	// 0x08
};
struct FWalkerLinkTri
{
	unsigned short	mEdges[3];			// 0x00
	unsigned short	mRetailUnknown06;	// 0x06
};
GLM_LAYOUT( sizeof(FWalkerLinkPoint)==sizeof(SEntModelLinksPoint) && sizeof(FWalkerLinkEdge)==sizeof(SEntModelLinksEdge) );
GLM_LAYOUT( sizeof(FWalkerLinkTri)==sizeof(SEntModelLinksTri) );

//
// The normal at a point: the sum of the unit normals of its triangles (from the first corner of each of a triangle's
// edges, at Positions), made unit. (Stock 0x1015e020.)
//
static VVec3* WalkerPointNormal( VVec3* Out, IEntModelLinks* Links, const FWalkerLinkPoint* Point, const VVec3* Positions )
{
	const unsigned short* Tris = Links->LinksGetConnects() + Point->mFirstTri;
	float Sx = 0.f, Sy = 0.f, Sz = 0.f;
	for( GlmUnsignedLong i=0; i<Point->mTriCount; i++ )
	{
		const FWalkerLinkTri& Tri = ((const FWalkerLinkTri*)Links->LinksGetTris())[Tris[i]];
		VVec3 V[3];
		for( GlmUnsignedLong c=0; c<3; c++ )
			V[c] = Positions[((const FWalkerLinkEdge*)Links->LinksGetEdges())[Tri.mEdges[c]].mPoint0];
		double Ax = (double)V[0].x - V[1].x, Ay = (double)V[0].y - V[1].y, Az = (double)V[0].z - V[1].z;
		float Bx = (float)((double)V[2].x - V[1].x), By = (float)((double)V[2].y - V[1].y);
		double Bz = (double)V[2].z - V[1].z;
		float Nx = (float)(Bz*Ay - (double)By*Az);
		float Ny = (float)(Az*Bx - Bz*Ax);
		double Nz = Ax*By - Ay*Bx;
		double Inv = 1.0 / AbilFsqrt( (Nz*Nz + (double)Ny*Ny) + (double)Nx*Nx );
		float Ux = (float)((double)Nx*Inv), Uy = (float)((double)Ny*Inv);
		Sx = (float)((double)Ux + Sx);
		Sy = (float)((double)Uy + Sy);
		Sz = (float)(Nz*Inv + Sz);
	}
	double Inv = 1.0 / AbilFsqrt( ((double)Sz*Sz + (double)Sy*Sy) + (double)Sx*Sx );
	float InvR = (float)Inv;
	Out->x = (float)(Inv*Sx);
	Out->y = (float)((double)Sy*InvR);
	Out->z = (float)((double)Sz*InvR);
	return Out;
}
GLM_HOOK( 0x1015e020, WalkerPointNormal )

//
// The ends of an edge where the evaluation has them (its points; false when either is not among them), and the
// normals there. (Stock 0x1015e200.)
//
static bool WalkerEdgeEnds( IEntModelLinks* Links, const FWalkerLinkEdge* Edge, CEntVertexEval* Eval, VVec3* PA, VVec3* PB, VVec3* NA, VVec3* NB )
{
	GlmUnsignedLong A = Edge->mPoint0, B = Edge->mPoint1;
	GlmUnsignedLong First = Eval->mPoints.mFirst;
	if( A < First || A >= First + Eval->mPoints.mCount || B < First || B >= First + Eval->mPoints.mCount )
		return false;
	const VVec3* Positions = (const VVec3*)Eval->mPoints.mData;
	*PA = Positions[A];
	*PB = Positions[B];
	VVec3 Normal;
	*NA = *WalkerPointNormal( &Normal, Links, (const FWalkerLinkPoint*)Links->LinksGetPoints() + A, (const VVec3*)Eval->mPoints.mData );
	*NB = *WalkerPointNormal( &Normal, Links, (const FWalkerLinkPoint*)Links->LinksGetPoints() + B, (const VVec3*)Eval->mPoints.mData );
	return true;
}
GLM_HOOK( 0x1015e200, WalkerEdgeEnds )

//
// The axes of a walker at T along the edge from PA to PB: the second the normals of the ends blended, made unit; the
// third the edge's direction; the first their cross product, made unit. (Stock 0x1015e300.)
//
static VAxes3* WalkerEdgeFrame( VAxes3* Out, float T, const VVec3* PA, const VVec3* PB, const VVec3* NA, const VVec3* NB )
{
	double K = 1.0 - T;
	float KNy = (float)(K*NA->y), KNz = (float)(K*NA->z);
	float TNy = (float)((double)T*NB->y), TNz = (float)((double)T*NB->z);
	double Nx = K*NA->x + (double)T*NB->x;
	float Ny = (float)((double)TNy + KNy);
	double NzH = (double)TNz + KNz;
	float Nz = (float)NzH;
	float InvN = (float)(1.0 / AbilFsqrt( (NzH*Nz + (double)Ny*Ny) + Nx*Nx ));
	double Nxn = Nx*InvN, Nyn = (double)Ny*InvN;
	float Nzn = (float)((double)Nz*InvN);
	double Dx = (double)PB->x - PA->x, Dy = (double)PB->y - PA->y, DzH = (double)PB->z - PA->z;
	float Dz = (float)DzH;
	float InvD = (float)(1.0 / AbilFsqrt( (DzH*Dz + Dy*Dy) + Dx*Dx ));
	float Dxn = (float)(Dx*InvD), Dyn = (float)(Dy*InvD);
	double DznH = (double)Dz*InvD;
	float Dzn = (float)DznH;
	double Cx = DznH*Nyn - (double)Dyn*Nzn;
	float Cy = (float)((double)Nzn*Dxn - (double)Dzn*Nxn);
	double CzH = (double)Dyn*Nxn - Nyn*Dxn;
	float Cz = (float)CzH;
	float InvC = (float)(1.0 / AbilFsqrt( (CzH*Cz + (double)Cy*Cy) + Cx*Cx ));
	Out->vX.x = (float)(Cx*InvC);
	Out->vX.y = (float)((double)Cy*InvC);
	Out->vX.z = (float)((double)Cz*InvC);
	Out->vY.x = (float)Nxn;
	Out->vY.y = (float)Nyn;
	Out->vY.z = Nzn;
	Out->vZ.x = Dxn;
	Out->vZ.y = Dyn;
	Out->vZ.z = Dzn;
	return Out;
}
GLM_HOOK( 0x1015e300, WalkerEdgeFrame )

//
// The walkers walk and their frames are set (the vertex evaluation must have the points): each walker that is to be
// placed is put at the start of a random edge of the owner's model (level 0's links); then it walks its distance
// along its edge, from the edge's end on along another edge from that point (a random one, not the edge back unless
// there is no other), while there is distance left. Its frame: on its edge, turned on the first half of the edge from
// the frame at the end of the edge it came from; the walker's own frame (its offset turned, its scale) put in; drawn
// towards the emit point while the ability blends from it; in the owner's frame (its scale taken off). (Stock
// 0x1015fd40.)
//
void RSurfaceWalkerAttachment::AttachmentVertexUpdate( CEntVertexEval* Eval )
{
	if( !Eval || !(Eval->mPoints.mFlags & 1) )
		return;
	REntEntity* Owner = AttachmentGetOwner();
	if( !Owner )
		return;
	IEntModel* Model = Owner->EntityGetModel();
	if( !Model )
		return;
	IEntModelLevel* Level = Model->ModelGetLevel( 0 );
	if( !Level )
		return;
	IEntModelLinks* Links = Level->LevelGetLinks();
	if( !Links || !Links->LinksGetPointCount() || !Links->LinksGetEdgeCount() )
		return;
	for( GlmUnsignedLong i=0; i<mWalkers.mCount; i++ )
	{
		SWalker& W = mWalkers.mData[i];
		if( W.mEdge==(GlmUnsignedLong)-1 )
		{
			GlmUnsignedLong Count = Links->LinksGetEdgeCount();
			GlmUnsignedLong Random = AbilRand();
			W.mEdgePos = 0.f;
			W.mDistance = 0.f;
			W.mEdge = Random % Count;
			W.mFirstEdge = Random % Count;
		}
		const FWalkerLinkPoint* Points = (const FWalkerLinkPoint*)Links->LinksGetPoints();
		const FWalkerLinkEdge* Edges = (const FWalkerLinkEdge*)Links->LinksGetEdges();
		VVec3 PA, PB, NA, NB;
		if( !WalkerEdgeEnds( Links, &Edges[W.mEdge], Eval, &PA, &PB, &NA, &NB ) )
			continue;
		GlmUnsignedLong NextPoint = Edges[W.mEdge].mPoint1;

		// The walk.
		while( W.mDistance > 0.f )
		{
			float Dist = W.mDistance;
			double Dx = (double)PB.x - PA.x, Dy = (double)PB.y - PA.y;
			float Dz = (float)((double)PB.z - PA.z);
			float Inv = (float)(1.0 / AbilFsqrt( (Dy*Dy + Dx*Dx) + (double)Dz*Dz ));
			float Ux = (float)(Dx*Inv), Uy = (float)(Dy*Inv);
			double Uz = (double)Inv*Dz;
			double Keep = 1.0 - W.mEdgePos;
			float AyK = (float)((double)PA.y*Keep), AzK = (float)((double)PA.z*Keep);
			float BxT = (float)((double)PB.x*W.mEdgePos), ByT = (float)((double)PB.y*W.mEdgePos), BzT = (float)((double)PB.z*W.mEdgePos);
			float Px = (float)((double)BxT + (double)PA.x*Keep);
			double Py = (double)ByT + AyK;
			float Pz = (float)((double)BzT + AzK);
			double Rx = (double)PB.x - Px, Ry = (double)PB.y - Py, Rz = (double)PB.z - Pz;
			if( AbilFsqrt( (Rx*Rx + Rz*Rz) + Ry*Ry ) > Dist )
			{
				// On along this edge: the new place's distance from PA over the edge's length.
				W.mDistance = 0.f;
				float Mz = (float)(Uz*Dist);
				float Mx = (float)((double)Ux*Dist + Px);
				float Ex = (float)((double)PA.x - Mx);
				float Ey = (float)((double)PA.y - ((double)Uy*Dist + Py));
				double Ez = (double)PA.z - ((double)Mz + Pz);
				double Lx = (double)PA.x - PB.x, Ly = (double)PA.y - PB.y, Lz = (double)PA.z - PB.z;
				double Length = AbilFsqrt( (Lx*Lx + Lz*Lz) + Ly*Ly );
				W.mEdgePos = (float)(AbilFsqrt( ((double)Ex*Ex + Ez*Ez) + (double)Ey*Ey ) / Length);
			}
			else
			{
				// Past the end: the next edge from that point, from a random place in its edges (the random number
				// masked by the count, as the stock does).
				const FWalkerLinkPoint& Point = Points[NextPoint];
				GlmUnsignedLong k = AbilRand() & Point.mEdgeCount;
				const unsigned short* Connects = Links->LinksGetConnects() + Point.mFirstEdge;
				bool Back = false;
				GlmUnsignedLong Next;
				for( ;; )
				{
					Next = Connects[k];
					const FWalkerLinkEdge& E = Edges[Next];
					if( E.mPoint0==NextPoint )
					{
						if( E.mTwin!=W.mEdge || Back )
							break;
						Back = true;
					}
					k = (k + 1) % Point.mEdgeCount;
				}
				if( WalkerEdgeEnds( Links, &Edges[Next], Eval, &PA, &PB, &NA, &NB ) )
				{
					W.mDistance = (float)((double)W.mDistance - Dist);
					W.mFirstEdge = W.mEdge;
					W.mEdge = Next;
					W.mEdgePos = 0.f;
					NextPoint = Edges[Next].mPoint1;
				}
			}
		}

		// The axes on this edge, and at the end of the edge it came from (the same when that one has no ends).
		VAxes3 Axes, FromAxes, EndAxes;
		WalkerEdgeFrame( &Axes, W.mEdgePos, &PA, &PB, &NA, &NB );
		VVec3 QA, QB, QNA, QNB;
		if( WalkerEdgeEnds( Links, &Edges[W.mFirstEdge], Eval, &QA, &QB, &QNA, &QNB ) )
			FromAxes = *WalkerEdgeFrame( &EndAxes, 1.f, &QA, &QB, &QNA, &QNB );
		else
			FromAxes = Axes;

		// Where it is, drawn towards the emit point (in the owner's frame) while the ability blends from it.
		VCoords3 Origin = Owner->EntityGetOriginCoords();
		VCoords3 Out;
		{
			double Keep = 1.0 - W.mEdgePos;
			float AxK = (float)((double)PA.x*Keep), AyK = (float)((double)PA.y*Keep);
			float BxT = (float)((double)PB.x*W.mEdgePos), ByT = (float)((double)PB.y*W.mEdgePos), BzT = (float)((double)PB.z*W.mEdgePos);
			Out.t.z = (float)((double)BzT + Keep*PA.z);
			Out.t.x = (float)((double)BxT + AxK);
			Out.t.y = (float)((double)ByT + AyK);
		}
		if( mEmitBlend < 1.f )
		{
			VCoords3 E = Owner->EntityGetOriginCoords();
			double Ex = (double)E.s.x*mEmitPoint.x, Ey = (double)E.s.y*mEmitPoint.y, Ez = (double)E.s.z*mEmitPoint.z;
			float Gx = (float)((Ez*E.r.vZ.x + Ey*E.r.vY.x) + Ex*E.r.vX.x);
			float Gy = (float)((Ez*E.r.vZ.y + Ey*E.r.vY.y) + Ex*E.r.vX.y);
			float Hy = (float)((double)Gy + E.t.y);
			float Hz = (float)(((Ez*E.r.vZ.z + Ey*E.r.vY.z) + Ex*E.r.vX.z) + E.t.z);
			float K = (float)(1.0 - mEmitBlend);
			float KHy = (float)((double)K*Hy), KHz = (float)((double)K*Hz);
			float TxB = (float)((double)Out.t.x*mEmitBlend), TyB = (float)((double)Out.t.y*mEmitBlend), TzB = (float)((double)mEmitBlend*Out.t.z);
			Out.t.z = (float)((double)TzB + KHz);
			Out.t.x = (float)(((double)Gx + E.t.x)*K + TxB);
			Out.t.y = (float)((double)TyB + KHy);
		}

		// The axes: from the edge it came from to this one over the first half of the edge.
		float Turn = (float)((double)W.mEdgePos + W.mEdgePos);
		if( Turn > 1.f )
			Turn = 1.f;
		FAbilHeldQuat QOn = AbilAxesQuat( Axes, ABILAQ_Sums011|ABILAQ_First );
		FAbilHeldQuat QFrom = AbilAxesQuat( FromAxes, ABILAQ_Sums011 );
		FAbilHeldQuat Q = AbilSlerp( QFrom, QOn, (float)(1.0 - Turn), Turn, true );
		VAxes3 R;
		AbilQuatAxes( Q.x, Q.y, Q.z, Q.w, R, ABILQ_HeldYW|ABILQ_HeldZW );

		// The walker's offset turned and added, its scale; then in the owner's frame (the identity's zero terms kept as
		// the stock computes them, the owner's scale taken off). The stock's temporaries are numbered.
		float f54 = (float)((((double)R.vZ.y * W.mCoords.t.z) + ((double)R.vY.y * W.mCoords.t.y)) + ((double)R.vX.y * W.mCoords.t.x));
		float f60 = (float)((((double)R.vZ.z * W.mCoords.t.z) + ((double)R.vY.z * W.mCoords.t.y)) + ((double)R.vX.z * W.mCoords.t.x));
		double t61 = ((((double)R.vZ.x * W.mCoords.t.z) + ((double)R.vY.x * W.mCoords.t.y)) + ((double)R.vX.x * W.mCoords.t.x)) + Out.t.x;
		float f63 = (float)((double)f54 + Out.t.y);
		float f65 = (float)((double)f60 + Out.t.z);
		float f67 = (float)(1.0 / Origin.s.x);
		float f70 = (float)(1.0 / Origin.s.y);
		float f72 = (float)((double)W.mCoords.s.y * f70);
		float f74 = (float)(1.0 / Origin.s.z);
		float f76 = (float)((double)W.mCoords.s.z * f74);
		float f77 = (float)(f65);
		double t78 = (double)f65 * 0.f;
		float f80 = (float)((double)f63 * 0.f);
		float f83 = (float)((t61 + f80) + t78);
		float f85 = (float)(t61 * 0.f);
		float f88 = (float)(((double)f63 + f85) + t78);
		float f91 = (float)(((double)f77 + f85) + f80);
		float f95 = (float)((double)f91 * f74);
		float f97 = (float)((double)R.vZ.z * 0.f);
		float f99 = (float)((double)R.vZ.y * 0.f);
		double t102 = (double)R.vZ.x * 0.f;
		float f103 = (float)(t102);
		float f108 = (float)(((double)f103 + f99) + R.vZ.z);
		float f110 = (float)((double)R.vY.z * 0.f);
		float f112 = (float)((double)R.vY.y * 0.f);
		double t115 = (double)R.vY.x * 0.f;
		float f116 = (float)(t115);
		float f119 = (float)((t115 + f110) + R.vY.y);
		float f122 = (float)(((double)f116 + f112) + R.vY.z);
		float f124 = (float)((double)R.vX.z * 0.f);
		float f126 = (float)((double)R.vX.y * 0.f);
		float f129 = (float)(((double)R.vX.x + f126) + f124);
		double t130 = (double)R.vX.x * 0.f;
		float f131 = (float)(t130);
		float f134 = (float)((t130 + f124) + R.vX.y);
		float f137 = (float)(((double)f131 + f126) + R.vX.z);
		float f138 = (float)(((double)R.vY.x + f112) + f110);
		float f139 = (float)(((double)R.vZ.x + f99) + f97);
		float f140 = (float)((t102 + f97) + R.vZ.y);
		float f141 = (float)((double)f83 * f67);
		float f142 = (float)((double)f88 * f70);
		float f143 = (float)((double)W.mCoords.s.x * f67);
		Out.r.vX.x = f129;
		Out.r.vX.y = f134;
		Out.r.vX.z = f137;
		Out.r.vY.x = f138;
		Out.r.vY.y = f119;
		Out.r.vY.z = f122;
		Out.r.vZ.x = f139;
		Out.r.vZ.y = f140;
		Out.r.vZ.z = f108;
		Out.t.x = f141;
		Out.t.y = f142;
		Out.t.z = f95;
		Out.s.x = f143;
		Out.s.y = f72;
		Out.s.z = f76;
		AttachmentSetCoords( i, Out );
	}
}
GLM_HOOK_SYM( 0x1015fd40, "?AttachmentVertexUpdate@RSurfaceWalkerAttachment@GLM@@UAEXPAVCEntVertexEval@2@@Z" )

// The walkers' arrays (stock 0x1015e890 count constructor, 0x1015eab0 adder, 0x1015de10 room, 0x1015dda0 fit,
// 0x1015f240 emptied, 0x1015f3d0 destructor).
template<class T> class FAbilArray : public TDatArray<T>
{
public:
	void AddNew( GlmUnsignedLong Num )	{ TDatArray<T>::Add( Num ); }
	void EmptyKeep()					{ this->Empty(); }
};
GLM_HOOK( 0x1015e890, FScriptArray<RSurfaceWalkerAttachment::SWalker>::Construct )
GLM_HOOK( 0x1015eab0, FAbilArray<RSurfaceWalkerAttachment::SWalker>::AddNew )
GLM_HOOK( 0x1015de10, FScriptArray<RSurfaceWalkerAttachment::SWalker>::Add )
GLM_HOOK( 0x1015dda0, FScriptArray<RSurfaceWalkerAttachment::SWalker>::Fit )
GLM_HOOK( 0x1015f240, FAbilArray<RSurfaceWalkerAttachment::SWalker>::EmptyKeep )
GLM_HOOK( 0x1015f3d0, FScriptArray<RSurfaceWalkerAttachment::SWalker>::Destroy )

/*-----------------------------------------------------------------------------
	ASurfaceWalkers.
-----------------------------------------------------------------------------*/

// (Stock 0x1015f460.)
ASurfaceWalkers::ASurfaceWalkers()
{}
GLM_HOOK_SYM( 0x1015f460, "??0ASurfaceWalkers@GLM@@QAE@XZ" )
// (Stock 0x1015f4b0.)
ASurfaceWalkers::~ASurfaceWalkers()
{}
GLM_HOOK_SYM( 0x1015f4b0, "??1ASurfaceWalkers@GLM@@UAE@XZ" )
GLM_HOOK( 0x1015f5e0, FScriptDeleter<ASurfaceWalkers>::Delete )

// (Stock 0x1015f800.)
ASurfaceWalkers* ASurfaceWalkers::StaticNew()
{
	return AbilNew<ASurfaceWalkers>();
}
GLM_HOOK( 0x1015f800, ASurfaceWalkers::StaticNew )

// (Stock 0x10161d80.)
AClass* ASurfaceWalkers::StaticGetClass()
ABIL_CLASS( ASurfaceWalkers, AClass, AAbility, StaticClassInit() )
GLM_HOOK( 0x10161d80, ASurfaceWalkers::StaticGetClass )
// (Stock 0x101622c0.)
RClass* ASurfaceWalkers::GetClass()		{ return StaticGetClass(); }
GLM_HOOK_SYM( 0x101622c0, "?GetClass@ASurfaceWalkers@GLM@@UAEPAVRClass@2@XZ" )

// (Stock 0x101617c0.)
void ASurfaceWalkers::StaticClassInit()
{
	AClass* Class = StaticGetClass();
	Class->mNames[0] = "SurfaceWalkers";
	Class->mNames[1] = "Surface Walkers";
	StaticGetClass()->AbilityClassSetCategoryName( "Attachment Abilities" );
	StaticGetClass()->mDescription = "Creates a set of attached entities based on a given attachment name,\nwhich will walk along the edges of the parent entity's mesh surface\nwhile the ability is active.";
	StaticGetClass()->AbilityClassAddParamInteger( "WalkerCount", 1, "Number of walkers to create" )->ParamGetValue( 0, true )->ValueSetInt( 1 );
	StaticGetClass()->AbilityClassAddParamString( "AttachName", 1, "Name of attachment to use for walkers.  The attachment must have an AttachClass of \"RSurfaceWalkerAttachment\"." )->ParamGetValue( 0, true )->ValueSetString( "" );
	StaticGetClass()->AbilityClassAddParamFloat( "MoveDistance", 1, "Number of units each walker should move by, over the course of MoveFrameCount frames" )->ParamGetValue( 0, true )->ValueSetFloat( 1.f );
	StaticGetClass()->AbilityClassAddParamFloat( "MoveFrameCount", 1, "Number of frames over which each walker should move by MoveDistance" )->ParamGetValue( 0, true )->ValueSetFloat( 30.f );
	AClass::IParam* Param = StaticGetClass()->AbilityClassAddParamFloat( "ResetDistance", 2, "Number of units (random range) that each walker should move before being reset to a random position (use zero for no resets)" );
	Param->ParamGetValue( 0, true )->ValueSetFloat( 0.f );
	Param->ParamGetValue( 1, true )->ValueSetFloat( 0.f );
	StaticGetClass()->AbilityClassAddParamFloat( "WalkerScale", 1, "Walker attachment scale factor" )->ParamGetValue( 0, true )->ValueSetFloat( 1.f );
	Param = StaticGetClass()->AbilityClassAddParamFloat( "WalkerOffset", 3, "Walker origin offset used as a translation adjustment" );
	Param->ParamGetValue( 0, true )->ValueSetFloat( 0.f );
	Param->ParamGetValue( 1, true )->ValueSetFloat( 0.f );
	Param->ParamGetValue( 2, true )->ValueSetFloat( 0.f );
	StaticGetClass()->AbilityClassAddParamString( "EmitNodeName", 1, "Optional node name where walkers emit from before interpolating to surface" )->ParamGetValue( 0, true )->ValueSetString( "" );
	StaticGetClass()->AbilityClassAddParamFloat( "EmitFrameCount", 1, "Number of frames over which walkers should move from EmitNode to surface" )->ParamGetValue( 0, true )->ValueSetFloat( 30.f );
}
GLM_HOOK( 0x101617c0, ASurfaceWalkers::StaticClassInit )

// The walkers of the attachment AttachName made anew: WalkerCount of them, with the walker's scale and offset and a
// first random reset distance; then the walkers' entity. (Stock 0x101622d0.)
bool ASurfaceWalkers::AbilityInit()
{
	GlmUnsignedLong Count = AbilParam( mParams, "WalkerCount" )->ValueGetInt();
	mAttachName = AbilParam( mParams, "AttachName" )->ValueGetString();
	mMoveDistance = AbilParam( mParams, "MoveDistance" )->ValueGetFloat();
	mMoveFrames = AbilParam( mParams, "MoveFrameCount" )->ValueGetFloat();
	mResetMin = AbilParam( mParams, "ResetDistance", 0 )->ValueGetFloat();
	mResetMax = AbilParam( mParams, "ResetDistance", 1 )->ValueGetFloat();
	float Scale = AbilParam( mParams, "WalkerScale" )->ValueGetFloat();
	float OffsetX = AbilParam( mParams, "WalkerOffset", 0 )->ValueGetFloat();
	float OffsetY = AbilParam( mParams, "WalkerOffset", 1 )->ValueGetFloat();
	float OffsetZ = AbilParam( mParams, "WalkerOffset", 2 )->ValueGetFloat();
	mWalked = 0.f;
	if( mResetMax < mResetMin )
	{
		mResetMax = 0.f;
		mResetMin = 0.f;
	}
	mEmitFrames = AbilParam( mParams, "EmitFrameCount" )->ValueGetFloat();
	if( !Count || !mAttachName.mCount || mAttachName.mCount==1 )
		return false;
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	RSurfaceWalkerAttachment* Walkers = GlmCast<RSurfaceWalkerAttachment>( Entity->EntityGetAttachment( *mAttachName ) );
	if( !Walkers )
		return false;
	Walkers->mWalkers.Empty();
	Walkers->mWalkers.Add( Count );
	for( GlmUnsignedLong i=0; i<Count; i++ )
	{
		RSurfaceWalkerAttachment::SWalker& Walker = Walkers->mWalkers.mData[i];
		Walker.mCoords.s.x = Scale;
		Walker.mCoords.s.y = Scale;
		Walker.mCoords.s.z = Scale;
		Walker.mCoords.t.x = OffsetX;
		Walker.mCoords.t.y = OffsetY;
		Walker.mCoords.t.z = OffsetZ;
		float Random = AbilRandomUnit();
		Walker.mResetDistance = Random * (mResetMax - mResetMin) + mResetMin;
	}
	Walkers->WalkersSetActive( true );
	return true;
}
GLM_HOOK_SYM( 0x101622d0, "?AbilityInit@ASurfaceWalkers@GLM@@UAE_NXZ" )

// The walkers' share of the distance walked since the last evaluation (MoveDistance every MoveFrameCount frames;
// when the script loops, the distance goes on); the emit point's blend over EmitFrameCount frames. False when the
// walkers did not move. (Stock 0x10162540.)
bool ASurfaceWalkers::AbilityEval()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	RSurfaceWalkerAttachment* Walkers = GlmCast<RSurfaceWalkerAttachment>( Entity->EntityGetAttachment( *mAttachName ) );
	if( !Walkers )
		return false;
	Walkers->mEmitBlend = 1.f;
	if( mEmitFrames > 0.f )
	{
		AClass::IParamValue* NodeName = AbilParam( mParams, "EmitNodeName" );
		if( REntNode* Node = Entity->EntityGetNodeNamed( NodeName->ValueGetString(), false ) )
		{
			VCoords3 Coords = Node->NodeGetCoords( true );
			Walkers->mEmitPoint = Coords.t;
			float Blend = mThread->ThreadGetTime() * (1.f / mEmitFrames);
			Walkers->mEmitBlend = Blend;
			if( Blend > 1.f )
			{
				Walkers->mEmitBlend = 1.f;
				mEmitFrames = 0.f;
			}
		}
	}
	float Walked = 0.f;
	if( mMoveFrames > 0.f )
		Walked = mThread->ThreadGetTime() / mMoveFrames * mMoveDistance;
	if( Walked < mWalked )
		mWalked = mWalked - mThread->ThreadGetProcess()->ProcessGetScript()->EntScriptGetFrameCount() / mMoveFrames * mMoveDistance;
	float Delta = Walked - mWalked;
	mWalked = Walked;
	if( Delta < 0.f || Delta == 0.f )
		return false;
	for( GlmUnsignedLong i=0; i<Walkers->mWalkers.mCount; i++ )
	{
		RSurfaceWalkerAttachment::SWalker* Walker = &Walkers->mWalkers.mData[i];
		if( Walker->mResetDistance > 0.f )
		{
			Walker->mResetDistance -= Delta;
			Walker = &Walkers->mWalkers.mData[i];
			if( Walker->mResetDistance < 0.f || Walker->mResetDistance == 0.f )
			{
				Walker->mEdge = (GlmUnsignedLong)-1;
				Walker = &Walkers->mWalkers.mData[i];
				float Random = AbilRandomUnit();
				Walker->mResetDistance = Random * (mResetMax - mResetMin) + mResetMin;
			}
		}
		Walker = &Walkers->mWalkers.mData[i];
		Walker->mDistance = Delta + Walker->mDistance;
	}
	return true;
}
GLM_HOOK_SYM( 0x10162540, "?AbilityEval@ASurfaceWalkers@GLM@@UAE_NXZ" )

// The walkers gone, and their entity. (Stock 0x10162750.)
bool ASurfaceWalkers::AbilityExit()
{
	REntEntity* Entity = AbilEntity( mThread );
	if( !Entity )
		return false;
	RSurfaceWalkerAttachment* Walkers = GlmCast<RSurfaceWalkerAttachment>( Entity->EntityGetAttachment( *mAttachName ) );
	if( Walkers )
	{
		Walkers->mWalkers.Empty();
		REntEntity* Attached = Walkers->AttachmentGetEntity();
		if( Attached )
		{
			delete Attached;
			Walkers->AttachmentSetAttached( 0 );
		}
	}
	return true;
}
GLM_HOOK_SYM( 0x10162750, "?AbilityExit@ASurfaceWalkers@GLM@@UAE_NXZ" )

} // namespace GLM

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
