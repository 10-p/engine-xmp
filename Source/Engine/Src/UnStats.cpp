/*=============================================================================
	UnStats.cpp: In game performance statistics of the retail Unreal II.

	The retail engine keeps its statistics in one FStats object (UEngine::Stats;
	Retail/UnStats.h): a member per counter, cleared every time the display has
	shown them, and an accumulator per displayed value (Legend's: the minimum,
	maximum and average since STAT CLEAR). XMP's later FStats (GStats, counters
	registered by name) is not in this file any more.

	Written from the stock Engine.dll (FStats::FStats 0x10445870, Reset
	0x10444f90, ResetFrameTimeWindow 0x10444f30, ClearStats 0x10444fd0,
	LogHitchStats 0x10445700, Update 0x10446110, Render 0x10447e70). Render is
	56 KB of code in the stock DLL, nearly all of it one line of display after
	another: it is written here from the tables read out of it (which counter,
	which accumulator, which label, in which order: analysis/engine-work/a) and
	from reading the code around them, with the lines as macros. Compared
	since with the stock disassembly line by line (rev2: the three copies of
	the quick statistics, the column layout, the conversions, the colours).
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"
#include "../../UI/Inc/UnUIRender.h"
#include "FTimerManager.h"

// The frame rate under which the statistics lock themselves and the game pauses (never, as shipped).
EXECVAR( FLOAT, MinFPS, -1.0f );

// When set, the quick statistics are counted and not drawn (an exec variable: 0x10765758 in the stock DLL).
#if U2_RETAIL
EXECVAR( INT, bStatQuiet, 0 );

// The count of Matinee scenes that are running: 0x4c of GMatineeTools in the stock DLL (ASceneManager::SceneStarted
// counts it up, SceneEnded down). It is FMatineeTools::ScenesExecuting; our FMatineeTools (XMP's, with the
// preview actor list the retail one has not) keeps it at 0x64.
#define RETAIL_MATINEE_RUNNING_SCENES (GMatineeTools.ScenesExecuting)

// The cycles FStats::Render itself takes, taken out of the frame it measures (0x107657ac).
static DWORD GStatsCycles = 0;
#else
EXECVAR( UBOOL, bStatAdjust, true );

class FCountAssetMem : public FArchive
{
public:
	FCountAssetMem(UObject* InObject)
		: Num(0), Max(0), StaticNum(0), StaticMax(0)
		, Context(InObject)
		, FirstObject(1)
	{
		guard(FArchiveTagUsed::FArchiveTagUsed);

		// Tag all objects as unreachable.
		for( FObjectIterator It; It; ++It )
			It->SetFlags( RF_Unreachable );

		*this << Context;

		for( FObjectIterator It; It; ++It )
			It->ClearFlags( RF_Unreachable );

		unguard;
	}
	SIZE_T GetNum() { return Num; }
	SIZE_T GetMax()	{ return Max; }

	FArchive& operator<<( UObject*& Object )
	{
		guardSlow(FArchiveTagUsed<<Obj);

		// Object could be a misaligned pointer.
		// Copy the contents of the pointer into a temporary and work on that.
		UObject* Obj;
		appMemcpy(&Obj, &Object, sizeof(INT));
		
		UBOOL BadType = true;

		if (!Obj)
			return *this;
		if (
			Obj->IsA(UStaticMeshInstance::StaticClass()) || 
			Obj->IsA(USkeletalMeshInstance::StaticClass()) || 
			0)
		{
			BadType = false;
			IsStatic = false;
		}
		if (
			Obj->IsA(USkeletalMesh::StaticClass()) || 
			Obj->IsA(UMeshAnimation::StaticClass()) || 
			Obj->GetClass()->IsChildOf(UMaterial::StaticClass()) || 
			Obj->IsA(UStaticMesh::StaticClass()) || 
			FirstObject)
		{
			BadType = false;
			IsStatic = true;
		}

		if (BadType)
			return *this;

		FirstObject = false;

		if( Obj && (Obj->GetFlags() & RF_Unreachable) )
		{
			// Only recurse the first time object is claimed.
			Obj->ClearFlags( RF_Unreachable );

			// Recurse.
			UObject* OldContext = Context;
			Context = Object;
			Obj->Serialize( *this );
			Context = OldContext;
		}

		return *this;
		unguardSlow;
	}
	FArchive& operator<<( FName& Name )
	{
		return *this;
	}
	struct FItem
	{
		UClass*	Class;
		SIZE_T	Num, Max;
		FItem( UClass* InClass=NULL )
		: Class(InClass), Num(0), Max(0)
		{}
		void Add( INT InNum, INT InMax )
		{Num+=InNum; Max+=InMax;}
	};
	void CountBytes( SIZE_T InNum, SIZE_T InMax )
	{
		TArray<FItem> &WhichClassCounts = (IsStatic ? StaticClassCounts : ClassCounts);
		INT ClassCountIndex=0;
		INT i;
		for (i=0; i<WhichClassCounts.Num(); i++)
			if (WhichClassCounts(i).Class == Context->GetClass())
			{
				break;
			}
		ClassCountIndex = i;
		if (i == WhichClassCounts.Num())
		{
			WhichClassCounts.AddZeroed(1);
			WhichClassCounts(ClassCountIndex).Class = Context->GetClass();
		}
		WhichClassCounts(ClassCountIndex).Add(InNum, InMax);

		if (IsStatic)
		{
			StaticNum += InNum;
			StaticMax += InMax;
		}
		else
		{
			Num += InNum;
			Max += InMax;
		}
	}
public:
	UObject* Context;
	TArray<FItem> StaticClassCounts;
	TArray<FItem> ClassCounts;
	SIZE_T StaticNum, StaticMax;
	SIZE_T Num, Max;
	UBOOL FirstObject, IsStatic;
};
// Global stats.
FStats GStats;
FEngineStats GEngineStats;
#endif

/*-----------------------------------------------------------------------------
	FStats.
-----------------------------------------------------------------------------*/

FStats::FStats()
{
#if U2_RETAIL
	Mode				= 0;
	LastFrameCycles		= 0;
	LastHitchCycles		= 0;
	FPSDeviation		= 0;
	FPSDeviationCount	= 0;
	Reset();
#else
	for( INT i=0; i<STATSTYPE_MAX; i++ )
		Registered[i] = 0;
	MemCount = NULL;
	CheckObject = NULL;
	OldCheckObject = NULL;
#endif
	ResetFrameTimeWindow();
}

FStats::~FStats()
{
#if !U2_RETAIL
	if(MemCount) delete(MemCount);
#endif
}

//
// Clears the counters of the frame.
//
#if U2_RETAIL
void FStats::Reset()
#else
INT FStats::RegisterStats( EStatsType Type, EStatsDataType DataType, FString Description, FString SectionDescription, EStatsUnit StatsUnit )
#endif
{
#if U2_RETAIL
	appMemzero( this, 0x190 );
	Frames = 1;
#else
	guard(FStats::RegisterStats);
	INT Index		= -1;
	switch( DataType )
	{
	case STATSDATATYPE_DWORD:
		Index = DWORDStats.Add( 1 );
		DWORDOldStats.Add( 1 );
		new(DWORDStatsDescriptions)FString(Description);
		new(DWORDStatsSectionDescriptions)FString(SectionDescription + TEXT(" ") + Description);
		break;
	case STATSDATATYPE_FLOAT:
		Index = FLOATStats.Add( 1 );
		FLOATOldStats.Add( 1 );
		new(FLOATStatsDescriptions)FString(Description);
		new(FLOATStatsSectionDescriptions)FString(SectionDescription + TEXT(" ") + Description);
		break;
	case STATSDATATYPE_STRING:
		Index = FSTRINGStats.Add( 1 );
		FSTRINGOldStats.Add( 1 );
		new(FSTRINGStatsDescriptions)FString(Description);
		new(FSTRINGStatsSectionDescriptions)FString(SectionDescription + TEXT(" ") + Description);
		break;
#endif
}

#if U2_RETAIL
void FStats::ResetFrameTimeWindow()
{
	TotalFrameRate = 0.f;
	ListStart = 0;
	ListEnd = 0;
	ListCount = 0;
	for( INT i=0; i<ARRAY_COUNT(FrameTimeSamples); i++ )
		FrameTimeSamples[i] = -1.0f;
	TotalFrameTime = 0.f;
	NumFrameSamples = 0;
	MinLastSec =  9999.0f;
	MaxLastSec = -9999.0f;
}

//
// Clears the accumulators (STAT CLEAR).
//
void FStats::ClearStats()
{
	guard(FStats::ClearStats);

	// (The stock function leaves six accumulators as they are: these.)
	FStatAccumulator* First = &BSP_DynamicLightingCyclesA;
	for( INT i=0; i<127; i++ )
	{
		FStatAccumulator* A = First + i;
		if( A==&BSP_DynamicLightingCyclesA || A==&BSP_DynamicLightsA || A==&BSP_SectionsA || A==&BSP_TrianglesA
		||	A==&RetailUnknown48cA || A==&Stencil_TrianglesA )
			continue;
		A->ClearStats();
	}
	LastHitchCycles = 0;
	LastSecondCycles = appCycles();
	FPSDeviation = 0;
	FPSDeviationCount = 0;
#else
	FSingleStatsInfo SI;
	SI.Index		= Index;
	SI.DataType		= DataType; 
	SI.StatsUnit	= StatsUnit;

	AllStats.AddItem( SI );

	Stats[Type].AddItem( SI );

	return Index;
#endif

	unguard;
}

#if U2_RETAIL
void FStats::LogHitchStats()
#else
void FStats::UpdateString( FString& Result, UBOOL Descriptions )
#endif
{
#if U2_RETAIL
	guard(FStats::LogHitchStats);

	debugf( TEXT("Hitch Stats: %d hitches over %d seconds"), (INT)Frame_HitchesA.GetStatsMax(), (INT)Frame_SecondsA.GetStatsMax() );

	FLOAT Deviation = appSqrt( FPSDeviation / (FLOAT)(DWORD)FPSDeviationCount );
	debugf( TEXT("Stats: %4.1f Min FPS %4.1f Max FPS %4.1f Avg FPS"),
		Frame_FPSA.GetStatsAvg() - (Deviation + Deviation),
		Frame_FPSA.GetStatsMax(),
		Frame_FPSA.GetStatsAvg() );
#else
	guard(FStats::UpdateString);
	DWORD UpdateCycles = 0;
	clock(UpdateCycles);
	if( Descriptions )
	{
		for( INT i=0; i<STATSTYPE_MAX; i++ )
		{
			for( INT n=0; n<Stats[i].Num(); n++ )
			{
				Result += FString::Printf(TEXT("%s,"), *DWORDStatsSectionDescriptions(Stats[i](n).Index) );
			}
		}
	}
	else
	{
		for( INT i=0; i<STATSTYPE_MAX; i++ )
		{
			for( INT n=0; n<Stats[i].Num(); n++ )
			{
				switch( Stats[i](n).DataType )
				{
				case STATSDATATYPE_DWORD:
					{
						DWORD Value = DWORDStats(Stats[i](n).Index);
						switch( Stats[i](n).StatsUnit )
						{
						case STATSUNIT_Default:
						case STATSUNIT_Combined_Default_MSec:
						case STATSUNIT_Combined_Default_Default:
						case STATSUNIT_Byte:
						case STATSUNIT_KByte:
						case STATSUNIT_MByte:
							Result += FString::Printf(TEXT("%u,"), Value );
							break;
						case STATSUNIT_MSec:
							Result += FString::Printf(TEXT("%f,"), (FLOAT) (Value * GSecondsPerCycle * 1000.0f) );
							break;
						}
						break;
					}
				case STATSDATATYPE_FLOAT:
				case STATSDATATYPE_STRING:
					appErrorf(TEXT("Implement me!"));
				}
			}
		}
	}
	unclock(UpdateCycles);
	
	// Stat update time.
	if( Descriptions )
		Result += TEXT("Stats Update");
	else
		Result += FString::Printf(TEXT("%f"), (FLOAT) (UpdateCycles * GSecondsPerCycle * 1000.0f) );
	Result += TEXT("\n");
#endif

	unguard;
}

//
// Called once a frame with what is displayed (0: nothing): the counters start again when that changes, and while
// something is displayed the frames are counted, for the display to show values per frame.
//
#if U2_RETAIL
void FStats::Update( INT InMode )
#else
void FStats::Clear()
#endif
{
#if U2_RETAIL
	guard(FStats::Update);
	if( Mode != InMode )
	{
		Reset();
		Mode = InMode;
	}
	if( Mode )
		Frames++;
#else
	guard(FStats::Clear);

	// Update old stats.
	if( DWORDStats.Num() )
		appMemcpy( &DWORDOldStats(0), &DWORDStats(0), DWORDStats.Num() * sizeof(DWORD) );
	if( FLOATStats.Num() )
		appMemcpy( &FLOATOldStats(0), &FLOATStats(0), FLOATStats.Num() * sizeof(FLOAT) );
	for( INT i=0; i<FSTRINGStats.Num(); i++ )
		FSTRINGOldStats(i) = FSTRINGStats(i);

	// Clear new ones.
	if( DWORDStats.Num() )
		appMemzero( &DWORDStats(0), DWORDStats.Num() * sizeof(DWORD) );
	if( FLOATStats.Num() )
		appMemzero( &FLOATStats(0), FLOATStats.Num() * sizeof(FLOAT) );
	for( INT i=0; i<FSTRINGStats.Num(); i++ )
		FSTRINGStats(i) = TEXT("");

	FTimerManager::FTimerCycles = 0;
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	The display.
-----------------------------------------------------------------------------*/

// Budgets (milliseconds of a frame) the quick statistics colour their lines by (stock: locals of Render).
#if U2_RETAIL
static const FLOAT FrameBudget			= 33.3f;
static const FLOAT GameBudget			= 12.0f;
static const FLOAT UnknownBudget		=  0.2f;
static const FLOAT UIBudget				=  0.5f;
static const FLOAT PresentBudget		=  0.1f;
static const FLOAT RenderUnknownBudget	=  0.5f;
static const FLOAT RenderBudget			= 20.0f;

enum { LINEHEIGHT=8 };		// vertical space between lines.
enum { SECTIONSPACE=170 };	// horizontal space between sections.
enum { ROWSPACE=8 };		// vertical space between rows.
enum { ROWSTART=16 };		// starting sectional X position.

static const FColor StatWhite ( 255, 255, 255, 255 );
static const FColor StatGreen (   0, 255,   0, 255 );
static const FColor StatYellow( 255, 255,   0, 255 );
static const FColor StatRed   ( 255,   0,   0, 255 );
static const FColor StatGrey  ( 128, 128, 128, 255 );

//
// A line of text through the canvas, at X and the canvas' current line. Returns the text. (Stock 0x10444eb0.)
//
static FString VARARGS DrawStat( UCanvas* Canvas, FColor Color, INT X, const TCHAR* Fmt, ... )
#else
void FStats::CalcMovingAverage( INT StatIndex, DWORD CycleSize )
#endif
{
#if U2_RETAIL
	TCHAR Text[4096];
	GET_VARARGS( Text, ARRAY_COUNT(Text), Fmt, Fmt );
	Canvas->CurX = X;
	Canvas->Color = Color;
	Canvas->WrappedPrintf( Canvas->DebugFont, 0, Text );
	return FString(Text);
#else
#define DISCARDFIRST 3 
	// Automatic custom-size cyclic running average for MSEC timing parameters.

	DWORD* LatestCycles = &(DWORDStats( StatIndex ));

	INT NewElements = (StatIndex+1) -  Averages.Num();
	if( NewElements > 0 )
		Averages.AddZeroed( NewElements );	

	if( Averages(StatIndex).CycBufferSize != (INT)CycleSize )
	{
		Averages(StatIndex).CycBufferSize = CycleSize;
		Averages(StatIndex).Samples.Empty();
		Averages(StatIndex).Samples.AddZeroed( CycleSize );
		Averages(StatIndex).Count = 0;
#endif
}

//
// The columns of lines drawn with the UI's renderer (the quick and the render statistics; stock: locals of Render).
// A section's header goes beside the last section, or under the row when the viewport has no room, and is then drawn
// at ROWSTART-SECTIONSPACE; a section's count of lines starts at one (zero after such a wrap) before the header is
// counted; a row ends ROWSPACE under its longest section. (All as the stock code does.)
//
#if U2_RETAIL
#define STAT_COUNTED	{ NumLines++; MaxLines = Max( NumLines, MaxLines ); }
#define STAT_LINE( Ren, Color )	Ren.DrawString( Text, PosX, PosY, Canvas->DebugFont, 0, PF_AlphaTexture, Color )
#define STAT_HEADER( Ren, Header )\
{\
	PosX += SECTIONSPACE;\
	NumLines = 1;\
	if( PosX > Canvas->Viewport->SizeX )\
	{\
		RowHeight += ROWSPACE + MaxLines*LINEHEIGHT;\
		NumLines = 0;\
		MaxLines = 0;\
		PosX = ROWSTART - SECTIONSPACE;\
	}\
	appSprintf( Text, TEXT("%s"), Header );\
	Ren.DrawString( Text, PosX, RowHeight, Canvas->DebugFont, 0, PF_AlphaTexture, StatWhite );\
	STAT_COUNTED;\
	PosY = RowHeight;\
}

//
// Draws the statistics the engine's flags ask for onto the viewport's canvas, and clears the counters when nothing
// counts frames (FStats::Update). Returns the lines that went through the canvas, for the log.
//
FString FStats::Render( UViewport* Viewport, UEngine* Engine )
#else
	Averages(StatIndex).Count = Min( Averages(StatIndex).CycBufferSize + DISCARDFIRST, Averages(StatIndex).Count + 1 );

	if( Averages(StatIndex).Count > DISCARDFIRST )
#endif
{
#if U2_RETAIL
	guard(FStats::Render);

	if( Engine->Audio && Engine->bShowAudioStats )
		Engine->Audio->PrintStats();

	// (0x64 of the engine is the net statistics' flag in the stock code; the retail Engine.uc calls it bShowAnimStats.)
	UBOOL bShowNet = Engine->bShowAnimStats;

	if( !Engine->bShowFrameRate && !Engine->bShowGameStats && !Engine->bShowHardwareStats && !Engine->bShowMatineeStats
	&&	!bShowNet && !Engine->bShowQuickStats && !Engine->bShowRenderStats && !Engine->bShowXboxMemStats )
		return TEXT("");

	// The display is not part of the frame it shows.
	unclock(Engine->ClientCycles);
	Frame_StatsCycles = GStatsCycles;
	GStatsCycles = 0;
	clock(GStatsCycles);

	FString		Result, Line;
#else
		INT TotalElements = Averages(StatIndex).Count - DISCARDFIRST;
				
		Averages(StatIndex).Samples( Averages(StatIndex).CycIndex ) = *LatestCycles;
		SQWORD DAv = 0;
		for( INT i=0; i< TotalElements; i++ )
			DAv += Averages(StatIndex).Samples(i);

		Averages(StatIndex).CycIndex = ( Averages(StatIndex).CycIndex + 1) % Averages(StatIndex).CycBufferSize;
		*LatestCycles = (INT)(DAv/(SQWORD)TotalElements);
	}		
}


#define MAYBE_WRAP				if( (Canvas->CurY + 32) >= Viewport->SizeY ) {CurX += 200; Canvas->CurY = 8;}
#define DRAW_STRING(Arg)		MAYBE_WRAP Canvas->CurX = CurX; Canvas->WrappedPrintf(Canvas->TinyFont,0,*Arg);
#define TIME_PRINTF				FString::Printf(TEXT("%2.2f %s ms")	
#define TIME_ARGUMENTS(Arg)		(FLOAT) (DWORDOldStats(GEngineStats.Arg) * GSecondsPerCycle * 1000.0f), *DWORDStatsDescriptions(GEngineStats.Arg) )
#define DWORD_PRINTF			FString::Printf(TEXT("%u %s")	
#define DWORD_ARGUMENTS(Arg)	DWORDOldStats(GEngineStats.Arg), *DWORDStatsDescriptions(GEngineStats.Arg) )
#define DRAW_HEADLINE(Arg)		Canvas->Color = FColor(0,255,255); Canvas->CurY += 4; Dummy = Arg; DRAW_STRING( Dummy ); Canvas->Color = FColor(0,255,0);

#define DRAW_ALL(Arg)			\
for( INT i=0; i<Stats[Arg].Num(); i++ )	\
{	\
	FSingleStatsInfo* StatsInfo = &Stats[Arg](i);	\
	switch( StatsInfo->StatsUnit )	\
	{	\
		case STATSUNIT_Default:	\
		case STATSUNIT_Byte:	\
		{	\
			DRAW_STRING( FString::Printf(TEXT("%u %s"), DWORDOldStats(StatsInfo->Index), *DWORDStatsDescriptions(StatsInfo->Index)) );	\
			break;	\
		}	\
		case STATSUNIT_KByte:	\
		{	\
			DRAW_STRING( FString::Printf(TEXT("%u KByte %s"), DWORDOldStats(StatsInfo->Index) / 1024, *DWORDStatsDescriptions(StatsInfo->Index)) );	\
			break;	\
		}	\
		case STATSUNIT_MByte:	\
		{	\
			DRAW_STRING( FString::Printf(TEXT("%u MByte %s"), DWORDOldStats(StatsInfo->Index) / 1024 / 1024, *DWORDStatsDescriptions(StatsInfo->Index)) );	\
			break;	\
		}	\
		case STATSUNIT_MSec:	\
		{	\
			DRAW_STRING( FString::Printf(TEXT("%2.1f %s ms"), (FLOAT)(DWORDOldStats(StatsInfo->Index) * GSecondsPerCycle * 1000.0f), *DWORDStatsDescriptions(StatsInfo->Index) ));	\
			break;	\
		}	\
		case STATSUNIT_Combined_Default_MSec:	\
		{	\
			FSingleStatsInfo* NextInfo = StatsInfo + 1;	\
			DRAW_STRING( FString::Printf(TEXT("%2.1f %s ms [%u]"), (FLOAT)(DWORDOldStats(NextInfo->Index) * GSecondsPerCycle * 1000.0f), *DWORDStatsDescriptions(StatsInfo->Index), DWORDOldStats(StatsInfo->Index)) );	\
			i++;	\
			break;	\
		}	\
		case STATSUNIT_Combined_Default_Default:	\
		{	\
			FSingleStatsInfo* NextInfo = StatsInfo + 1;	\
			DRAW_STRING( FString::Printf(TEXT("In: %i, Out: %i %s"), DWORDOldStats(StatsInfo->Index), DWORDOldStats(NextInfo->Index), *DWORDStatsDescriptions(StatsInfo->Index) ));	\
			i++;	\
			break;	\
		}	\
	}	\
}

//---------------------------------------------------------------------------

// Budgets for 256MB P4/1.5GHz, 64MB GeForce3 (800x600 32bit, Medium Detail)
const FLOAT FrameBudget			= 33.3f;
const FLOAT GameBudget			= 12.0f;
const FLOAT UnknownBudget		=  0.2f;
const FLOAT UIBudget			=  1.5f; // was 0.5f
const FLOAT RenderUnknownBudget	=  0.5f;
const FLOAT RenderBudget		= FrameBudget - (GameBudget + UnknownBudget + UIBudget + RenderUnknownBudget); // what remains

const FLOAT GenericBudget		=  4.0f;

const INT LINEHEIGHT=8;			// vertical space between lines.
const INT SECTIONSPACE=170;		// horizontal space between sections.
const INT ROWSPACE=8;			// vertical space between rows.
				
#define BUDGET_COLOR(a,b)	((a)>=(b*1.5)) ? FColor(255,0,0) : (a>=b)     ? FColor(255,255,0) : FColor(0,255,0)
#define NEW_ROW				RowHeight+=(MaxLines*LINEHEIGHT)+ROWSPACE;NumLines=MaxLines=0;PosX=RowStart-SECTIONSPACE;
#define NEWLINE				MaxLines = Max( ++NumLines, MaxLines ); PosY += LINEHEIGHT;
#define STATFONT			Canvas->DebugFont
	
//---------------------------------------------------------------------------

inline void FStats::Header( FDefaultUIRenderer& Ren, UFont* StatFont, TCHAR* HeaderStr, UCanvas* Canvas )
{
	NumLines = 1;
	PosX += SECTIONSPACE;
	
	if( PosX > Canvas->Viewport->SizeX )
	{
		NEW_ROW
	}
	
	PosY = RowHeight;
	Ren.DrawString( HeaderStr, PosX, PosY, StatFont, 0, PF_AlphaTexture, FColor(255,255,255) );
}

//---------------------------------------------------------------------------

inline void FStats::AccumulateStat( FLOAT Val, FStatAccumulator& Acc, UBOOL bAccum )
{
	if( bAccum )
		Acc.AddStat( Val );
}

//---------------------------------------------------------------------------

inline void FStats::DrawAccumulatedStat( FDefaultUIRenderer& Ren, UFont* StatFont, TCHAR* Str, FLOAT Val, FStatAccumulator& Acc, FLOAT FrameTime, FLOAT Budget, UBOOL bRaw, TCHAR* AppendStr )
{
	NEWLINE
	
	TCHAR TempStr[256];
	FLOAT Avg = Acc.GetStatsAvg();
	FLOAT Pct = (Val/FrameTime)*100.0f;

	FLOAT Multiplier = 1.0f;
	if( !bRaw )
		Multiplier = GSecondsPerCycle*1000.0f;
	
	if( Budget > 100.0f )
		Pct = 0.0f;

	appSprintf( TempStr, TEXT("%6.1f%% %7.2f %7.2f %7.2f %7.2f %s%s"), 
		Pct, 
		Multiplier*Acc.GetStatsMin(), 
		Multiplier*Acc.GetStatsMax(), 
		Multiplier*Avg, 
		Multiplier*Val, 
		Str,
		AppendStr ? AppendStr : TEXT("") );

	if( Budget < 0.0f )
		Budget = GenericBudget;
			
	Ren.DrawString( TempStr, PosX, PosY, StatFont, 0, PF_AlphaTexture, BUDGET_COLOR( Val*Multiplier, Budget ) );
}

//---------------------------------------------------------------------------

void FStats::RenderStatQuick( class UViewport* Viewport, class UEngine* Engine )
{
	//debugf( L"STATS_Frame_TotalCycles cur: %d", DWORDStats(GEngineStats.STATS_Frame_TotalCycles) );
	//debugf( L"STATS_Frame_TotalCycles old: %d", DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles) );
	// set raw stats
	DWORD	Frame_Cycles				= DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles);
	FLOAT	Frame_FPS					= 1.f / (Frame_Cycles * GSecondsPerCycle);
	DWORD	Frame_Temp1Cycles			= DWORDOldStats(GEngineStats.STATS_Frame_Temp1Cycles);
	DWORD	Frame_Temp2Cycles			= DWORDOldStats(GEngineStats.STATS_Frame_Temp2Cycles);
	DWORD	Frame_Temp3Cycles			= DWORDOldStats(GEngineStats.STATS_Frame_Temp3Cycles);
	DWORD	Game_ActorTickCycles    	= DWORDOldStats(GEngineStats.STATS_Game_ActorTickCycles);
	DWORD	Game_AnimationCycles    	= DWORDOldStats(GEngineStats.STATS_Game_AnimationCycles);
	DWORD	Game_Cycles					= Engine->GameCycles;
	DWORD	Game_HearCycles    			= DWORDOldStats(GEngineStats.STATS_Game_HearCycles);
	//DWORD	Game_KarmaCycles    		= Karma_CollisionFar + Karma_CollisionNear + Karma_Dynamics;
	DWORD	Game_MoveCycles				= DWORDOldStats(GEngineStats.STATS_Game_MoveCycles);
	DWORD	Game_PathCycles    			= DWORDOldStats(GEngineStats.STATS_Game_FindPathCycles);
	DWORD	Game_CScriptCycles  		= DWORDOldStats(GEngineStats.STATS_Game_CScriptCycles);
	DWORD	Game_PhysicsCycles    		= DWORDOldStats(GEngineStats.STATS_Game_PhysicsCycles);
	DWORD	Game_ScriptCycles  			= DWORDOldStats(GEngineStats.STATS_Game_ScriptCycles);
	DWORD	Game_ScriptTickCycles		= DWORDOldStats(GEngineStats.STATS_Game_ScriptCycles);
	DWORD	Game_SeeCycles     			= DWORDOldStats(GEngineStats.STATS_Game_SeePlayerCycles);
	DWORD	Game_TimerCycles			= FTimerManager::FTimerCycles;
	DWORD	Game_TraceCycles			= DWORDOldStats(GEngineStats.STATS_Game_TraceCycles);
	DWORD	Game_TraceActorCycles		= DWORDOldStats(GEngineStats.STATS_Game_TraceActorCycles);
	DWORD	Game_TraceLevelCycles		= DWORDOldStats(GEngineStats.STATS_Game_TraceLevelCycles);
	DWORD	Game_TraceTerrainCycles		= DWORDOldStats(GEngineStats.STATS_Game_TraceTerrainCycles);
	DWORD	Particle_DrawCycles			= DWORDOldStats(GEngineStats.STATS_Particle_DrawCycles);
	DWORD	Particle_TickCycles			= DWORDOldStats(GEngineStats.STATS_Particle_TickCycles);
	DWORD	Particle_ForceCycles		= DWORDOldStats(GEngineStats.STATS_Particle_ForceCycles);
	DWORD	Particle_Cycles				= Particle_TickCycles + Particle_ForceCycles;
	DWORD	Render_BSPCycles			= DWORDOldStats(GEngineStats.STATS_BSP_RenderCycles);
	DWORD	Render_Cycles				= Engine->ClientCycles;
	DWORD	Render_DecoLayerCycles		= DWORDOldStats(GEngineStats.STATS_DecoLayer_RenderCycles);
	DWORD	Render_LightingCycles		= DWORDOldStats(GEngineStats.STATS_Visibility_MeshLightCycles);
	DWORD	Render_MeshCycles			= DWORDOldStats(GEngineStats.STATS_Mesh_DrawCycles) + //mdf: this seems to be adding up to more than it should
											DWORDOldStats(GEngineStats.STATS_Mesh_LODCycles) + 
											DWORDOldStats(GEngineStats.STATS_Mesh_PoseCycles) + 
											DWORDOldStats(GEngineStats.STATS_Mesh_ResultCycles) + 
											DWORDOldStats(GEngineStats.STATS_Mesh_RigidCycles) + 
											DWORDOldStats(GEngineStats.STATS_Mesh_SkelCycles) + 
											DWORDOldStats(GEngineStats.STATS_Mesh_SkinCycles);
	DWORD	Render_OverlayCycles		= DWORDOldStats(GEngineStats.STATS_Frame_RenderOverlayCycles);
	DWORD	Render_ProjectorCycles		= DWORDOldStats(GEngineStats.STATS_Projector_AttachCycles) +
											DWORDOldStats(GEngineStats.STATS_Projector_Projectors) +
											DWORDOldStats(GEngineStats.STATS_Projector_RenderCycles) +
											DWORDOldStats(GEngineStats.STATS_Projector_Triangles);
	
	DWORD	Render_StaticMeshCycles		= DWORDOldStats(GEngineStats.STATS_StaticMesh_RenderCycles);
	DWORD	Render_TerrainCycles		= DWORDOldStats(GEngineStats.STATS_Terrain_RenderCycles);
	DWORD	Render_VisibilityCycles		= DWORDOldStats(GEngineStats.STATS_Visibility_SetupCycles) + 
											DWORDOldStats(GEngineStats.STATS_Visibility_TraverseCycles) + 
											DWORDOldStats(GEngineStats.STATS_Game_UpdateRenderData);
	DWORD	UI_GameCycles				= DWORDOldStats(GEngineStats.STATS_UI_GameCycles);
	DWORD	UI_RenderCycles				= DWORDOldStats(GEngineStats.STATS_UI_RenderCycles);
	DWORD	UI_TotalCycles				= UI_GameCycles + UI_RenderCycles;
	
//	DWORD	Render_Other_Cycles			= -1; //Projector_RenderCycles + Stencil_RenderCycles + Stencil_SkyCycles + ShadowCycles;
	INT	Render_UnknownCycles			= Render_Cycles
											- Render_BSPCycles
											- Render_DecoLayerCycles
											- Render_LightingCycles
											- Render_MeshCycles
											//- Render_OtherCycles
											- Render_StaticMeshCycles
											- Render_TerrainCycles
											- Render_OverlayCycles
											- Render_VisibilityCycles
											- Particle_DrawCycles
											- UI_RenderCycles
											;

	if( !bStatAdjust )
		Render_UnknownCycles -= Frame_StatsCycles;

	if( Render_UnknownCycles < 0 )
		Render_UnknownCycles = 0; // probably due to taking stats off?

	/*		
	if( Render_UnknownCycles > 4*1024*1024 )
	{
	debugf( L"Render_UnknownCycles: %9d  Render_Cycles: %9d  Render_BSPCycles: %9d  Render_DecoLayerCycles: %9d  Render_LightingCycles: %9d  Render_MeshCycles: %9d  Render_StaticMeshCycles: %9d  Render_TerrainCycles: %9d  Render_OverlayCycles: %9d  Render_VisibilityCycles: %9d  UI_RenderCycles: %9d",
				Render_UnknownCycles,
				Render_Cycles,
				Render_BSPCycles,
				Render_DecoLayerCycles,
				Render_LightingCycles,
				Render_MeshCycles,
				Render_StaticMeshCycles,
				Render_TerrainCycles,
				Render_OverlayCycles,
				Render_VisibilityCycles,
				UI_RenderCycles );
	}
	*/
	
	INT	Frame_UnknownCycles	= Frame_Cycles - Game_Cycles - Render_Cycles;
	if( !bStatAdjust )
		Frame_UnknownCycles -= Frame_StatsCycles;

	TCHAR TimerCountStr[256];
	appSprintf( TimerCountStr, TEXT("x(%d)"), FTimerManager::NumTimers() );

	//debugf( L"FPS: ", FPS );
	//debugf( L"T: %d  TA: %d  TL: %d  TT: %d", TraceCycles, TraceActorCycles, TraceLevelCycles, TraceTerrainCycles );
	//debugf( L"GEngineStats.STATS_Game_SeePlayerCycles: %d  SeeCycles: %d  SeeCyclesA: %0.3f  GSecondsPerCycle*1000.0f: %0.3f  FrameTime: %0.3f", DWORDOldStats(GEngineStats.STATS_Game_SeePlayerCycles), SeeCycles, SeeCyclesA.GetStatsAvg(), GSecondsPerCycle*1000.0f, FrameTime );
	//debugf( L"NumTimers: %d", FTimerManager::NumTimers() );	
	//debugf( L"GEngineStats.STATS_Game_PhysicsCycles: %d", DWORDOldStats(GEngineStats.STATS_Game_PhysicsCycles) );
	//debugf( L"Frame_Cycles: %lu  FrameSeconds: %0.3f  FrameTime: %0.3f (%d)", Frame_Cycles, Frame_Cycles * GSecondsPerCycle*1000.f, FrameTime, DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles) );

	// display stats
	PosX		= 0;
	PosY		= 0;
	RowStart	= 16;
	RowHeight	= 96;
	NumLines	= 0;
	MaxLines	= 0;
#endif
	UCanvas*	Canvas	= Viewport->Canvas;
#if U2_RETAIL
	ULevel*		Level	= Viewport->Actor->GetLevel();

	DWORD	Now			= appCycles();
	DWORD	FrameCycles	= Now - Frame_StatsCycles - LastFrameCycles;
	LastFrameCycles		= Now;
	FLOAT	PerFrame	= 1.0f / (FLOAT)(DWORD)Frames;

	/*-----------------------------------------------------------------------------
		Frame rate.
	-----------------------------------------------------------------------------*/

	if( Engine->bShowFrameRate || MinFPS > 0.0f )
#else
	FDefaultUIRenderer Ren(Canvas->Viewport);

	FLOAT FrameTime = Frame_Cycles;
	UBOOL bAccum = !(Engine->StatFlags & STAT_Lock); // accummulate stats unless locked
	
	#define HEADER( HeaderStr )\
		Header( Ren, STATFONT, TEXT(HeaderStr), Canvas );
		
	#define PROCESS_STAT1(label, stat)\
		AccumulateStat( stat, stat##A, bAccum );\
		DrawAccumulatedStat( Ren, STATFONT, TEXT(label), stat, stat##A, FrameTime );
	
	#define PROCESS_STAT2(label, stat, budget, bRaw, AppendStr )\
		AccumulateStat( stat, stat##A, bAccum );\
		DrawAccumulatedStat( Ren, STATFONT, TEXT(label), stat, stat##A, FrameTime, budget, bRaw, AppendStr );

	NEW_ROW
	HEADER( "   Pct      Min     Max     Avg     Cur" );
	PROCESS_STAT2( "FPS",				Frame_FPS,					999.9f,			true,	TEXT("") );
	PROCESS_STAT2( "frame",				Frame_Cycles,				FrameBudget,	false,	TEXT("") );
	PROCESS_STAT2( "  game",			Game_Cycles,				GameBudget,		false,	TEXT("") );
	PROCESS_STAT1( "    actortick",		Game_ActorTickCycles		);
	PROCESS_STAT1( "      animation",	Game_AnimationCycles		);
//	PROCESS_STAT1( "      karma",		Game_KarmaCycles			);
	PROCESS_STAT1( "      scripttick",	Game_ScriptTickCycles		);
	PROCESS_STAT1( "      cscript",		Game_CScriptCycles			);
	PROCESS_STAT1( "      script",		Game_ScriptCycles			);
	PROCESS_STAT1( "    move",			Game_MoveCycles				);
	PROCESS_STAT1( "    path",			Game_PathCycles				);
	PROCESS_STAT1( "    hear",			Game_HearCycles				);
	PROCESS_STAT1( "    see",			Game_SeeCycles 				);
	PROCESS_STAT1( "    physics",		Game_PhysicsCycles			);
	PROCESS_STAT1( "    trace",			Game_TraceCycles			);
	PROCESS_STAT1( "      terrain",		Game_TraceTerrainCycles		);
	PROCESS_STAT1( "      level",		Game_TraceLevelCycles		);
	PROCESS_STAT1( "      actor",		Game_TraceActorCycles		);
	PROCESS_STAT2( "    ftimers",		Game_TimerCycles,			-1.0f,			false,	TimerCountStr );
	PROCESS_STAT1( "    particletick",	Particle_Cycles			);
	PROCESS_STAT2( "  render",			Render_Cycles,				RenderBudget,	false,	TEXT("") );
	PROCESS_STAT1( "    mesh",			Render_MeshCycles			);
	PROCESS_STAT1( "    lighting",		Render_LightingCycles		);
	PROCESS_STAT1( "    visibility",	Render_VisibilityCycles		);
	PROCESS_STAT1( "    bsp",			Render_BSPCycles			);
	PROCESS_STAT1( "    staticmesh",	Render_StaticMeshCycles		);
	PROCESS_STAT1( "    terrain",		Render_TerrainCycles		);
	PROCESS_STAT1( "    decolayer",		Render_DecoLayerCycles		);
	PROCESS_STAT1( "    overlay",		Render_OverlayCycles		);
	PROCESS_STAT1( "    projector",		Render_ProjectorCycles		);
	PROCESS_STAT1( "    particle",		Particle_DrawCycles			);
//	PROCESS_STAT1( "    other",			Render_Other_Cycles			);
	PROCESS_STAT2( "    unknown",		Render_UnknownCycles,		999.9f /*Render_UnknownCycles >= 0.0f ? RenderUnknownBudget : 0.0f*/, false, TEXT("") );
	PROCESS_STAT2( "  ui",				UI_TotalCycles,				UIBudget,		false,	TEXT("") );
	PROCESS_STAT2( "  unknown",			Frame_UnknownCycles,		999.9f,	false,	TEXT("") );
	PROCESS_STAT1( "temp1",				Frame_Temp1Cycles 			);
	PROCESS_STAT1( "temp2",				Frame_Temp2Cycles 			);
	PROCESS_STAT1( "temp3",				Frame_Temp3Cycles 			);
	PROCESS_STAT2( "stats",				Frame_StatsCycles, 			999.9f,			false,	TEXT("") );

	NEW_ROW
	Canvas->CurY = RowHeight;
	Ren.Release();
}

//---------------------------------------------------------------------------

void FStats::RenderFrameRate( class UViewport* Viewport, class UEngine* Engine )
#endif
	{
#if U2_RETAIL
		INT		FrameRate = (INT)( 1.0 / ((DOUBLE)FrameCycles * GSecondsPerCycle) );	// (stock: in double precision)
#else
	DWORD	Frame_Cycles = DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles);
	INT		FrameRate = 1.f / (Frame_Cycles * GSecondsPerCycle);
#endif
		FLOAT	FrameTime = 1000.0f / (FLOAT)FrameRate;

		// maintain a "window" one second long containing all the frame times during that period
#if U2_RETAIL
		const FLOAT MaxFrameTime = 1000.0f;
#else
	const INT WindowSizeSecs = 1; // size of sample window (secs)
	const FLOAT MaxFrameTime = WindowSizeSecs*1000.0f; // size of sample window (ms)
	
	UCanvas* Canvas	= Viewport->Canvas;
#endif

		// add new frame time to end of list
		if( ListEnd == ListStart && FrameTimeSamples[ ListStart ] >= 0.0f )
		{
			// about to spam start of list (list full)
			TotalFrameTime -= FrameTimeSamples[ ListStart ];
			ListCount--;
			ListStart++;
#if U2_RETAIL
			if( (DWORD)ListStart >= ARRAY_COUNT(FrameTimeSamples) )
#else
		if( ListStart >= ARRAY_COUNT(FrameTimeSamples) )
#endif
				ListStart = 0; // wrap
		}

		FrameTimeSamples[ ListEnd ] = FrameTime;
		TotalFrameTime += FrameTime;
		ListCount++;

		ListEnd++;
#if U2_RETAIL
		if( (DWORD)ListEnd >= ARRAY_COUNT(FrameTimeSamples) )
#else
	if( ListEnd >= ARRAY_COUNT(FrameTimeSamples) )
#endif
			ListEnd = 0; // wrap

		// make sure total frame time is always <= 1 sec
		while( TotalFrameTime > MaxFrameTime && ListCount > 1 )
		{
			TotalFrameTime -= FrameTimeSamples[ ListStart ];
			ListCount--;
			ListStart++;
#if U2_RETAIL
			if( (DWORD)ListStart >= ARRAY_COUNT(FrameTimeSamples) )
#else
		if( ListStart >= ARRAY_COUNT(FrameTimeSamples) )
#endif
				ListStart = 0; // wrap
		}

		FLOAT ThisTotalFrameTime = Min( MaxFrameTime, TotalFrameTime );
#if U2_RETAIL
		FLOAT AverageFPS = ((FLOAT)ListCount / ThisTotalFrameTime) * 1000.0f;
#else
	FLOAT AverageFPS = 1000.0f*ListCount / ThisTotalFrameTime;
#endif

		if( AverageFPS < MinLastSec )
			MinLastSec = AverageFPS;
		if( AverageFPS > MaxLastSec )
			MaxLastSec = AverageFPS;

		TotalFrameRate += FrameRate;
		NumFrameSamples++;

#if U2_RETAIL
		if( Engine->bShowFrameRate )
#else
	if( Engine->StatFlags & STAT_ShowFPSEx )
#endif
		{
			INT Width = 0, Height = 0;

			if( FrameRate <= 0 )
#if !U2_RETAIL
			FrameRate = 999;
			
		if(FrameRate < 30)
			Canvas->Color = FColor(255,0,0);
		else if(FrameRate < 60)
			Canvas->Color = FColor(255,255,0);
		else
			Canvas->Color = FColor(0,255,0);

		UFont* Font = STATFONT;

		FLOAT AverageFrameRate = TotalFrameRate/NumFrameSamples;

		FString Dummy = FString::Printf(TEXT("%4u FPS  %4.0f AVG (%0.1f ms)"), FrameRate, AverageFrameRate, 1000.0f / AverageFrameRate );
		Canvas->WrappedStrLenf( Font, Width, Height, *Dummy );
		Canvas->CurX = (Viewport->SizeX - Width - 16)/2;
		Canvas->CurY = 2*Height;
		Canvas->WrappedPrintf( Font, 0, *Dummy );

		Dummy = FString::Printf(TEXT("LastSec: %4.0f  Min: %4.0f  Max: %4.0f"), AverageFPS, MinLastSec, MaxLastSec );
		Canvas->WrappedStrLenf( Font, Width, Height, *Dummy );
		Canvas->CurX = (Viewport->SizeX - Width - 16)/2;
		Canvas->CurY = 3*Height;
		Canvas->WrappedPrintf( Font, 0, *Dummy );
	}

	//if( FrameRate < MinFPS )
	if( MinFPS > 0.0f && NumFrameSamples >= (0.5*MinFPS) && MinLastSec < MinFPS )
#endif
			{
#if U2_RETAIL
				FrameRate = 999;
				Canvas->Color = StatGreen;
#else
		Engine->StatFlags |= STAT_Lock;
		Viewport->Actor->GetLevel()->GetLevelInfo()->bPlayersOnly = true;
#endif
			}
#if U2_RETAIL
			else if( FrameRate < 30 )
				Canvas->Color = StatRed;
			else if( FrameRate < 60 )
				Canvas->Color = StatYellow;
#else
}

//---------------------------------------------------------------------------

//NOTE (mdf): called once per frame from FPlayerSceneNode::Render
// (CE Engine.dll 0x1050ba60) The render statistics have a UI section, the memory statistics the small object allocator's.
void FStats::Render(class UViewport* Viewport, class UEngine* Engine)
{
	guard(FStats::Render);

	if( !Engine->StatFlags )
		return;

	Frame_StatsCycles = GStats.DWORDOldStats(GEngineStats.STATS_Stats_RenderCycles);
	
	if( bStatAdjust )
	{
		// This seems to be accurate as long as there is enough other render 
		// overhead, otherwise rendering hit ends up occuring under stat time
		// which causes the frame/client time to be reduced by too much.
		DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles) -= Frame_StatsCycles;
		Engine->ClientCycles -= Frame_StatsCycles;
	}

/*
	if( Engine->Audio && Engine->StatFlags & STAT_ShowAudioStats )
		Engine->Audio->PrintStats();
*/

	UCanvas* Canvas	= Viewport->Canvas;
	FString Dummy;

	// Render the framerate.
	if( (Engine->StatFlags & STAT_ShowFPSEx) || (MinFPS > 0.0f) )
		RenderFrameRate( Viewport, Engine );
		
	if( Engine->StatFlags & STAT_ShowFPS )
	{
		FLOAT FrameTime		= DWORDOldStats(GEngineStats.STATS_Frame_TotalCycles) * GSecondsPerCycle;
		FPSAvg				= FPSAvg ? FPSAvg * 0.98f + FrameTime * 0.02f : FrameTime;
		INT	AvgFrameRate	= FPSAvg ? 1.f / FPSAvg : 0,
			FrameRate		= 1.f / FrameTime,
			Width			= 0,
			Height			= 0;

		if(AvgFrameRate < 20)
			Canvas->Color = FColor(255,0,0);
		else if ( AvgFrameRate < 30 )
			Canvas->Color = FColor(255,0,255);
		else if(AvgFrameRate < 40)
			Canvas->Color = FColor(255,255,0);
#endif
			else
#if U2_RETAIL
				Canvas->Color = StatGreen;
#else
			Canvas->Color = FColor(0,255,0);
#endif

			Canvas->CurX = 0;
			Canvas->CurY = 0;
#if U2_RETAIL
			UFont* Font = Canvas->DebugFont;

			Line = FString::Printf( TEXT("%4u FPS  %4.0f AVG"), FrameRate, TotalFrameRate / (FLOAT)NumFrameSamples );
			Canvas->WrappedStrLenf( Font, Width, Height, *Line );
			Canvas->CurX = (Viewport->SizeX - Width - 16) / 2;
			Canvas->CurY = Height;
			Canvas->WrappedPrintf( Font, 0, *Line );
			Result += Line;

			Line = FString::Printf( TEXT("LastSec: %4.0f  Min: %4.0f  Max: %4.0f"), AverageFPS, MinLastSec, MaxLastSec );
			Canvas->WrappedStrLenf( Font, Width, Height, *Line );
			Canvas->CurX = (Viewport->SizeX - Width - 16) / 2;
			Canvas->CurY = Height * 2;
			Canvas->WrappedPrintf( Font, 0, *Line );
			Result += Line;
#else
		Dummy = FString::Printf(TEXT("%u avg FPS"),AvgFrameRate);
		Canvas->WrappedStrLenf(Canvas->MedFont,Width,Height,*Dummy);

		Canvas->CurX = Viewport->SizeX - Width - 16;
		Canvas->CurY = 96;
		Canvas->WrappedPrintf(Canvas->MedFont,0,*FString::Printf(TEXT("%u cur FPS"),FrameRate));
		Canvas->CurX = Viewport->SizeX - Width - 16;
		Canvas->WrappedPrintf(Canvas->MedFont,0,*Dummy);
#endif
		}

#if U2_RETAIL
		if( MinFPS > 0.0f && (FLOAT)NumFrameSamples >= 0.5*MinFPS && MinLastSec < MinFPS )
#else
	INT CurX		= 8;
	Canvas->CurY	= 8;

	if( Engine->StatFlags & STAT_ShowQuick )
		RenderStatQuick( Viewport, Engine );

	// Render stats.
	if( Engine->StatFlags & STAT_ShowRenderStats )
#endif
		{
#if U2_RETAIL
			Engine->bStatLock = 1;
			Level->GetLevelInfo()->bPlayersOnly = 1;
#else
		DRAW_HEADLINE( TEXT("- Frame ---------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Frame_TotalCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Frame_RenderCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Stats_RenderCycles			) ));

		DRAW_HEADLINE( TEXT("- BSP -----------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_BSP_RenderCycles				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_BSP_Sections					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_BSP_Nodes					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_BSP_Triangles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_BSP_DynamicLightingCycles	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_BSP_DynamicLights			) ));

		DRAW_HEADLINE( TEXT("- LightMap ------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_LightMap_Cycles				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_LightMap_Updates				) ));

		DRAW_HEADLINE( TEXT("- Projector -----") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Projector_RenderCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Projector_AttachCycles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Projector_Projectors			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Projector_Triangles			) ));
		
		DRAW_HEADLINE( TEXT("- Stencil -------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Stencil_RenderCycles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Stencil_Nodes				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Stencil_Triangles			) ));

		DRAW_HEADLINE( TEXT("- Visibility ----") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Visibility_SetupCycles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Visibility_MaskTests			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Visibility_MaskRejects		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Visibility_BoxTests			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Visibility_BoxRejects		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Visibility_TraverseCycles	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Visibility_ScratchBytes		) ));
		DRAW_STRING( (TIME_PRINTF ,	TIME_ARGUMENTS ( STATS_Visibility_MeshLightCycles	) ));

		DRAW_HEADLINE( TEXT("- Terrain ------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Terrain_RenderCycles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Terrain_Sectors				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Terrain_Triangles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Terrain_DrawPrimitives		) ));

		DRAW_HEADLINE( TEXT("- DecoLayer ----") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_DecoLayer_RenderCycles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_DecoLayer_Triangles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_DecoLayer_Decorations		) ));

		DRAW_HEADLINE( TEXT("- Particle -----") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Particle_DrawCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Particle_TickCycles			) ));
		if( GEngineStats.STATS_Particle_RadiatorTick != INDEX_NONE )	// (never registered, CE's neither)
		{
			DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Particle_RadiatorTick		) ));
		}
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Particle_ForceCycles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Particle_NumForces			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Particle_NumParticles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Particle_Flushes				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Particle_Projectors			) ));

		DRAW_HEADLINE( TEXT("- UI -----------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_GameCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_RenderCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_DrawQuadCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_DrawTileCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_DrawStringCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_InRenderCycles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Triangles					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_NumFlushes				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_GetScreenCoordsCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_FindNameCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_CreateNameCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_CreateTransientNameCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermWidthCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermHeightCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermXCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermYCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermScreenXCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermScreenYCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermAlphaCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermRCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermGCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermBCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermACycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermSliderValueCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermSliderNormValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermSliderIntValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermSliderStringValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermParentCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermRootCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_TermStateCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprWidthCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprHeightCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprXCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprYCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprScreenXCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprScreenYCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprAlphaCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprRCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprGCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprBCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprACycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprSliderValueCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprSliderNormValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprSliderIntValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprSliderStringValueCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprParentCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprRootCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprStateCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprFieldCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExprParentNamedCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_UI_ExpressionEventCycles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_NumExpressions			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_FindLooseComponents		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused0					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused1					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused2					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused3					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused4					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused5					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused6					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_UI_Unused7					) ));

		DRAW_HEADLINE( TEXT("- Mesh ---------") );
		CalcMovingAverage( GEngineStats.STATS_Mesh_SkinCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_ResultCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_LODCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_PoseCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_SkelCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_RigidCycles	,40);
		CalcMovingAverage( GEngineStats.STATS_Mesh_DrawCycles	,40);		
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_SkinCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_ResultCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_LODCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_PoseCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_SkelCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_RigidCycles				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Mesh_DrawCycles				) ));
		
		DRAW_HEADLINE( TEXT("- StaticMesh ---") );
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_Triangles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_RenderCycles	) ));
		Canvas->CurY += 4;
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_Batches					) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_BatchedSortedTriangles	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_BatchedSortedSections		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_BatchedSortCycles			) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_BatchedUnsortedSections	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_BatchedUnsortedTriangles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_BatchedRenderCycles		) ));
		Canvas->CurY += 4;
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_UnbatchedSortedTriangles	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_UnbatchedSortedSections	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_UnbatchedSortCycles		) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_UnbatchedUnsortedSections	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_UnbatchedUnsortedTriangles) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_UnbatchedRenderCycles		) ));

		DRAW_HEADLINE( TEXT("- Batch --------") );
		DRAW_STRING( (DWORD_PRINTF,	DWORD_ARGUMENTS( STATS_Batch_Batches				) ));
		DRAW_STRING( (DWORD_PRINTF,	DWORD_ARGUMENTS( STATS_Batch_Primitives				) ));
		DRAW_STRING( (TIME_PRINTF,	TIME_ARGUMENTS ( STATS_Batch_RenderCycles			) ));
	}
	
	// Render game stats.
	if( Engine->StatFlags & STAT_ShowGameStats )
	{
		DRAW_HEADLINE( TEXT("- Collision ----") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_StaticMesh_CollisionCycles	) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_CollisionCacheHits) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_CollisionCacheMisses) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_StaticMesh_CollisionCacheFlushes) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_BSP_CollisionCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Terrain_CollisionCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Corona_CollisionCycles		) ));

		DRAW_HEADLINE( TEXT("- Karma --------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_Collision			    ) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_CollisionContactGen	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_TrilistGen				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_RagdollTrilist			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_Dynamics				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_physKarma				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_physKarma_Con			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_physKarmaRagDoll		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Karma_Temp					) ));
		
		DRAW_HEADLINE( TEXT("- Fluid  --------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Fluid_SimulateCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Fluid_VertexGenCycles	    ) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Fluid_RenderCycles			) ));

		DRAW_HEADLINE( TEXT("- Game ---------") );
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_ScriptCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_ScriptTickCycles		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_ActorTickCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_FindPathCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_SeePlayerCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_SpawningCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_AudioTickCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_CleanupDestroyedCycles	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_UnusedCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_NetTickCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_CanvasCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_PhysicsCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_MoveCycles				) ));
		DRAW_STRING( (DWORD_PRINTF, DWORD_ARGUMENTS( STATS_Game_NumMoves				) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_MLCheckCycles			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_MPCheckCycles			) ));	
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_UpdateRenderData		) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_HUDPostRender			) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_InteractionPreRender	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_InteractionPostRender	) ));
		DRAW_STRING( (TIME_PRINTF , TIME_ARGUMENTS ( STATS_Game_ScriptDebugTime	) ));


		/* SCRIPTTIME
		if ( DWORDStats(GEngineStats.STATS_Game_ActorTickCycles) * GSecondsPerCycle * 1000.0f > 30.f )
		{
			debugf(TEXT(" ****************************************************************"));
			debugf(TEXT(" ActorTick Cycles %f"), DWORDStats(GEngineStats.STATS_Game_ActorTickCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" Script Cycles %f"), GScriptCycles * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" ScriptTick Cycles %f"), DWORDStats(GEngineStats.STATS_Game_ScriptTickCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" FindPath Cycles %f"), DWORDStats(GEngineStats.STATS_Game_FindPathCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" SeePlayer Cycles %f"), DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" Spawning Cycles %f"), DWORDStats(GEngineStats.STATS_Game_SpawningCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" CleanupDestroyed Cycles %f"), DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" AudioTick Cycles %f"), DWORDStats(GEngineStats.STATS_Game_AudioTickCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" Canvas Cycles %f"), DWORDStats(GEngineStats.STATS_Game_CanvasCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" Physics Cycles %f"), DWORDStats(GEngineStats.STATS_Game_PhysicsCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" Move Cycles %f"), DWORDStats(GEngineStats.STATS_Game_MoveCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" MLCheck Cycles %f"), DWORDStats(GEngineStats.STATS_Game_MLCheckCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" MPCheck Cycles %f"), DWORDStats(GEngineStats.STATS_Game_MPCheckCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" UpdateRenderData Cycles %f"), DWORDStats(GEngineStats.STATS_Game_UpdateRenderData) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" NetTick Cycles %f"), DWORDStats(GEngineStats.STATS_Game_NetTickCycles) * GSecondsPerCycle * 1000.0f);
			debugf(TEXT(" HUD PostRender Cycles %f"), DWORDStats(GEngineStats.STATS_Game_HUDPostRender) * GSecondsPerCycle * 1000.0f);
		}
		*/
	}

	// Render hardware stats.
	if( Engine->StatFlags & STAT_ShowHardwareStats )
	{
		DRAW_HEADLINE( TEXT("- Hardware -----") );
		DRAW_ALL(STATSTYPE_Hardware);
	}

	// Render audio stats.
	if( Engine->StatFlags & STAT_ShowAudioStats )
	{
		DRAW_HEADLINE( TEXT("- Audio --------") );
		DRAW_ALL(STATSTYPE_Audio);
	}

	// Render network stats.
	if( Engine->StatFlags & STAT_ShowNetStats )
	{	
		// Update net stats (yeah, this is a hack).
		UNetConnection*	Conn = NULL;
		if( Viewport->Actor->XLevel->NetDriver && ((Conn = Viewport->Actor->XLevel->NetDriver->ServerConnection) != NULL) )
		{
			INT	NumChannels = 0;

			for(INT ChannelIndex = 0;ChannelIndex < UNetConnection::MAX_CHANNELS;ChannelIndex++)
				NumChannels += (Conn->Channels[ChannelIndex] != NULL);

			DWORDStats(GEngineStats.STATS_Net_Ping			) = (DWORD) 1000.0f*Conn->BestLag;
			DWORDStats(GEngineStats.STATS_Net_Channels		) = (DWORD) NumChannels;
			DWORDStats(GEngineStats.STATS_Net_InUnordered	) = (DWORD) Conn->InOrder;
			DWORDStats(GEngineStats.STATS_Net_OutUnordered	) = (DWORD) Conn->OutOrder;
			DWORDStats(GEngineStats.STATS_Net_InPacketLoss	) = (DWORD) Conn->InLoss;
			DWORDStats(GEngineStats.STATS_Net_OutPacketLoss	) = (DWORD) Conn->OutLoss;
			DWORDStats(GEngineStats.STATS_Net_InPackets		) = (DWORD) Conn->InPackets;
			DWORDStats(GEngineStats.STATS_Net_OutPackets	) = (DWORD) Conn->OutPackets;
			DWORDStats(GEngineStats.STATS_Net_InBunches		) = (DWORD) Conn->InBunches;
			DWORDStats(GEngineStats.STATS_Net_OutBunches	) = (DWORD) Conn->OutBunches;
			DWORDStats(GEngineStats.STATS_Net_InBytes		) = (DWORD) Conn->InRate;
			DWORDStats(GEngineStats.STATS_Net_OutBytes		) = (DWORD) Conn->OutRate;
			DWORDStats(GEngineStats.STATS_Net_Speed			) = (DWORD) Conn->CurrentNetSpeed;			
		}
		DRAW_HEADLINE( TEXT("- Net ----------") );
		DRAW_ALL(STATSTYPE_Net);
	}

	if(bShowAssetMemStats )
	{
		//UObject* OldCheckObject = CheckObject;

		if (GIsEditor)
		{
			for (TObjectIterator<AActor> It; It; ++It)
			{
				if( *It && It->bSelected )
				{
					CheckObject = *It;
					break;
#endif
		}
	}

#if U2_RETAIL
	Canvas->CurY = 96.0f;

	/*-----------------------------------------------------------------------------
		Quick statistics: where the frame's time went, with the accumulators.
	-----------------------------------------------------------------------------*/

	// (Stock 0x10447e70, compared line by line with its code; see the comments below for what is the stock's own.)
	INT		PosX, PosY = 0, RowHeight, NumLines = 0, MaxLines;
	TCHAR	Text[256];

	if( Engine->bShowQuickStats )
#else
		}
		/*
		else
		{
			CheckObject = Engine->memStatObject;
		}
		*/
	
		if((CheckObject != OldCheckObject || MemCount == NULL) && CheckObject)
#endif
	{
		// Milliseconds per frame of a count of cycles over the frames counted (a double product, as the stock's).
#if U2_RETAIL
		FLOAT	Mult			= PerFrame * GSecondsPerCycle * 1000.0;
		FLOAT	FrameAvg		= Frame_CyclesA.GetStatsAvg();		// (before this frame is added)
		FLOAT	InvFrameAvg		= 1.0f / FrameAvg;					// (the stock computes it at the frame line)
		FLOAT	Pct				= 0.0f;	// the last line's share of the frame: the FPS line is coloured by it (0: green)

		FDefaultUIRenderer Ren( Canvas->Viewport );

		// set raw stats
		FLOAT	Frame_FPS				= 1.0f / ((DOUBLE)FrameCycles * GSecondsPerCycle);
		DWORD	Game_KarmaCycles		= Karma_DynamicsCycles + Karma_CollisionNearCycles + Karma_CollisionFarCycles;
		DWORD	Render_Cycles			= Engine->ClientCycles;
		DWORD	Game_Cycles				= Engine->GameCycles;
		DWORD	Particle_TotalCycles	= Particle_ForceCycles + Particle_TickCycles;
		DWORD	Render_VisibilityCycles	= Visibility_TraverseCycles + Visibility_SetupCycles + Visibility_UpdateCycles;
		DWORD	Render_OtherCycles		= Projector_RenderCycles + Stencil_RenderCycles + Stencil_SkyCycles
										+ Shadow_SetLightCycles + Shadow_PrerenderCycles + Shadow_UpdateCycles;
		INT		Render_UnknownCycles	= Render_Cycles
										- UI_TotalCycles
										- DecoLayer_RenderCycles
										- Mesh_RenderCycles
										- StaticMesh_RenderCycles
										- BSP_RenderCycles
										- Terrain_RenderCycles
										- Visibility_LightingCycles
										- Particle_DrawCycles
										- Render_OverlayCycles
										- Render_PresentCycles
										- Render_OtherCycles
										- Render_VisibilityCycles;
		INT		Frame_UnknownCycles		= FrameCycles - Render_Cycles - Game_Cycles;
		INT		NumTimers				= FTimerManager::NumTimers();

		// Seconds the statistics have run, and seconds in which a frame took over a tenth of one (hitches).
		while( (DOUBLE)(DWORD)(appCycles() - LastSecondCycles) * GSecondsPerCycle >= 1.0 )
#else
			OldCheckObject = CheckObject;
			if(MemCount)
#endif
		{
#if U2_RETAIL
			Frame_SecondsA.AddStat( Frame_SecondsA.GetStatsMax() + 1.0f );
			LastSecondCycles = (DWORD)( (DOUBLE)LastSecondCycles + 1.0 / GSecondsPerCycle );
#else
				delete MemCount;
				MemCount = NULL;
#endif
		}
#if U2_RETAIL
		if( Frame_FPS < 10.0f && (DOUBLE)(DWORD)(Now - LastHitchCycles) * GSecondsPerCycle > 1.0 )
#else
			MemCount = new FCountAssetMem(CheckObject);
		}


		DRAW_HEADLINE( TEXT("- AssetMem ------") );
		if (CheckObject)
#endif
		{
#if U2_RETAIL
			Frame_HitchesA.AddStat( Frame_HitchesA.GetStatsMax() + 1.0f );
			LastHitchCycles = Now;
#else
			DRAW_STRING( FString::Printf(TEXT("Total Memory for '%s': %.2f kb"), CheckObject->GetFullName(), (MemCount->StaticNum + MemCount->Num) / 1024.0f) );
			DRAW_STRING( FString::Printf(TEXT("Static Memory for '%s': %.2f kb"), CheckObject->GetFullName(), MemCount->StaticNum / 1024.0f) );
			for (INT i = 0; i < MemCount->StaticClassCounts.Num(); i++)
			{
				DRAW_STRING( FString::Printf(TEXT("'%s': %.2f kb"), MemCount->StaticClassCounts(i).Class->GetName(), MemCount->StaticClassCounts(i).Num / 1024.0f) );
#endif
		}

#if U2_RETAIL
		PosX		= ROWSTART - SECTIONSPACE;
		RowHeight	= 104;
		MaxLines	= 0;

		// The colour of a line: by its share of the frame, or by its budget.
		#define QUICK_SHARE			(!(Pct < 20.0f) ? StatRed : Pct < 25.0f ? StatGreen : StatYellow)
		#define QUICK_BUDGET( b )	(!(Val < (DOUBLE)(b) * 1.5) ? StatRed : Val < (b) ? StatGreen : StatYellow)

		// The lines in the stock order (the timers line and the render's unknown or free time come between the lists):
		// label, milliseconds of the frame, accumulator, colour.
		#define QUICK_LINES_GAME( L )\
			L( "frame",				(FLOAT)FrameCycles * Mult,							Frame_CyclesA,				QUICK_BUDGET(FrameBudget) )\
			L( "  unknown",			(FLOAT)Frame_UnknownCycles * Mult,					Frame_UnknownCyclesA,		QUICK_BUDGET(UnknownBudget) )\
			L( "  game",			(FLOAT)Game_Cycles * Mult,							Game_CyclesA,				QUICK_BUDGET(GameBudget) )\
			L( "    actortick",		(FLOAT)(DWORD)Level->ActorTickCycles * Mult,		Game_ActorTickCyclesA,		QUICK_SHARE )\
			L( "      animation",	(FLOAT)(DWORD)Level->AnimTickCycles * Mult,			Game_AnimationCyclesA,		QUICK_SHARE )\
			L( "      karma",		(FLOAT)Game_KarmaCycles * Mult,						Game_KarmaCyclesA,			QUICK_SHARE )\
			L( "      scripttick",	(FLOAT)(DWORD)Level->ScriptTickCycles * Mult,		Game_ScriptTickCyclesA,		QUICK_SHARE )\
			L( "        cscript",	(FLOAT)(DWORD)Level->PCNPCScriptCycles * Mult,		Game_CScriptCyclesA,		QUICK_SHARE )\
			L( "      script",		(FLOAT)(DWORD)GScriptCycles * Mult,					Game_ScriptCyclesA,			QUICK_SHARE )\
			L( "    move",			(FLOAT)(DWORD)Level->MoveCycles * Mult,				Game_MoveCyclesA,			QUICK_SHARE )\
			L( "    path",			(FLOAT)(DWORD)Level->FindPathCycles * Mult,			Game_PathCyclesA,			QUICK_SHARE )\
			L( "    hear",			(FLOAT)(DWORD)Level->HearCycles * Mult,				Game_HearCyclesA,			QUICK_SHARE )\
			L( "    see",			(FLOAT)(DWORD)Level->SeeCycles * Mult,				Game_SeeCyclesA,			QUICK_SHARE )\
			L( "    physics",		(FLOAT)(DWORD)Level->PhysicsCycles * Mult,			Game_PhysicsCyclesA,		QUICK_SHARE )\
			L( "    trace",			(FLOAT)(DWORD)Level->TraceCycles[0] * Mult,			Game_TraceCyclesA,			QUICK_SHARE )\
			L( "      terrain",		(FLOAT)(DWORD)Level->TraceCycles[1] * Mult,			Game_TraceTerrainCyclesA,	QUICK_SHARE )\
			L( "      level",		(FLOAT)(DWORD)Level->TraceCycles[2] * Mult,			Game_TraceLevelCyclesA,		QUICK_SHARE )\
			L( "      actor",		(FLOAT)(DWORD)Level->TraceCycles[3] * Mult,			Game_TraceActorCyclesA,		QUICK_SHARE )\
			L( "    timer",			(FLOAT)(DWORD)FTimerManager::FTimerCycles * Mult,	Game_TimerCyclesA,			QUICK_SHARE )
		#define QUICK_LINES_RENDER( L )\
			L( "    particle tick",	(FLOAT)Particle_TotalCycles * Mult,					Particle_TotalCyclesA,		QUICK_SHARE )\
			L( "  render",			(FLOAT)Render_Cycles * Mult,						Render_CyclesA,				QUICK_BUDGET(RenderBudget) )\
			L( "    golem",			(FLOAT)Mesh_RenderCycles * Mult,					Mesh_RenderCyclesA,			QUICK_SHARE )\
			L( "    visibility",	(FLOAT)Render_VisibilityCycles * Mult,				Render_VisibilityCyclesA,	QUICK_SHARE )\
			L( "    lighting",		(FLOAT)Visibility_LightingCycles * Mult,			Visibility_LightingCyclesA,	QUICK_SHARE )\
			L( "    bsp",			(FLOAT)BSP_RenderCycles * Mult,						BSP_RenderCyclesA,			QUICK_SHARE )\
			L( "    staticmesh",	(FLOAT)StaticMesh_RenderCycles * Mult,				StaticMesh_RenderCyclesA,	QUICK_SHARE )\
			L( "    terrain",		(FLOAT)Terrain_RenderCycles * Mult,					Terrain_RenderCyclesA,		QUICK_SHARE )\
			L( "    decolayer",		(FLOAT)DecoLayer_RenderCycles * Mult,				DecoLayer_RenderCyclesA,	QUICK_SHARE )\
			L( "    particle",		(FLOAT)Particle_DrawCycles * Mult,					Particle_DrawCyclesA,		QUICK_SHARE )\
			L( "    other",			(FLOAT)Render_OtherCycles * Mult,					Render_OtherCyclesA,		QUICK_SHARE )\
			L( "    overlay",		(FLOAT)Render_OverlayCycles * Mult,					Render_OverlayCyclesA,		QUICK_SHARE )\
			L( "    ui",			(FLOAT)UI_TotalCycles * Mult,						UI_TotalCyclesA,			QUICK_BUDGET(UIBudget) )
		#define QUICK_LINES_REST( L )\
			L( "    present",		(FLOAT)Render_PresentCycles * Mult,					Render_PresentCyclesA,		QUICK_BUDGET(PresentBudget) )\
			L( "stats",				(FLOAT)Frame_StatsCycles * Mult,					Frame_StatsCyclesA,			QUICK_SHARE )\
			L( "temp1",				(FLOAT)(DWORD)Level->Temp1Cycles * Mult,			Frame_Temp1CyclesA,			QUICK_SHARE )\
			L( "temp2",				(FLOAT)(DWORD)Level->Temp2Cycles * Mult,			Frame_Temp2CyclesA,			QUICK_SHARE )\
			L( "temp3",				(FLOAT)(DWORD)Level->Temp3Cycles * Mult,			Frame_Temp3CyclesA,			QUICK_SHARE )

		// The stock code has three copies of the lines: STAT QUIET (bStatQuiet) adds to the accumulators and draws
		// only the header and the FPS line (that one not counted); a locked display (bStatLock) draws what the
		// accumulators hold; else they are added to and drawn. A drawn line: the share of the frame of its average,
		// the smallest, largest and average since the accumulators were cleared, and this frame's.
		if( bStatQuiet )
#else
			DRAW_STRING( FString::Printf(TEXT("Instance Memory: %.2f kb"), MemCount->Num / 1024.0f) );
			for (INT i = 0; i < MemCount->ClassCounts.Num(); i++)
#endif
		{
#if U2_RETAIL
			STAT_HEADER( Ren, TEXT("           Min    Max    Avg    Cur") );
			PosY += LINEHEIGHT;
			FLOAT Avg		= Frame_FPSA.AddStat( Frame_FPS );
			FLOAT Top		= Frame_FPSA.GetStatsMax();
			FLOAT Bottom	= Frame_FPSA.GetStatsMin();
			appSprintf( Text, TEXT("        %6.1f %6.1f %6.1f %6.1f %s"), Bottom, Top, Avg, Frame_FPS, TEXT("FPS") );
			STAT_LINE( Ren, QUICK_SHARE );

			#define QUICK_ADD( label, val, acc, color )		acc.AddStat( val );
			QUICK_LINES_GAME( QUICK_ADD )
			QUICK_LINES_RENDER( QUICK_ADD )
			if( Render_UnknownCycles > 0 )
				Render_UnknownCyclesA.AddStat( (FLOAT)Render_UnknownCycles * Mult );
			QUICK_LINES_REST( QUICK_ADD )
			#undef QUICK_ADD
#else
				DRAW_STRING( FString::Printf(TEXT("'%s': %.2f kb"), MemCount->ClassCounts(i).Class->GetName(), MemCount->ClassCounts(i).Num / 1024.0f) );
			}
#endif
		}
		else
		{
#if U2_RETAIL
			UBOOL Locked = Engine->bStatLock;
			STAT_HEADER( Ren, Locked ? TEXT("(LOCKED!)  Min    Max    Avg    Cur") : TEXT("           Min    Max    Avg    Cur") );
			{
				PosY += LINEHEIGHT;
				FLOAT Avg		= Locked ? Frame_FPSA.GetStatsAvgSafe() : Frame_FPSA.AddStat( Frame_FPS );
				FLOAT Top		= Frame_FPSA.GetStatsMax();
				FLOAT Bottom	= Frame_FPSA.GetStatsMin();
				appSprintf( Text, TEXT("        %6.1f %6.1f %6.1f %6.1f %s"), Bottom, Top, Avg, Frame_FPS, TEXT("FPS") );
				STAT_LINE( Ren, QUICK_SHARE );
				STAT_COUNTED;
			}

			#define QUICK_DRAW( label, val, acc, color )\
			{\
				PosY += LINEHEIGHT;\
				FLOAT Val		= (val);\
				FLOAT Avg		= Locked ? acc.GetStatsAvgSafe() : acc.AddStat( Val );\
				Pct				= InvFrameAvg * Avg * 100.0f;\
				FLOAT Top		= Locked ? acc.GetStatsMaxSafe() : acc.GetStatsMax();\
				FLOAT Bottom	= Locked ? acc.GetStatsMinSafe() : acc.GetStatsMin();\
				appSprintf( Text, TEXT("%6.1f%% %6.1f %6.1f %6.1f %6.1f %s"), Pct, Bottom, Top, Avg, Val, TEXT(label) );\
				STAT_LINE( Ren, color );\
				STAT_COUNTED;\
			}
			QUICK_LINES_GAME( QUICK_DRAW )
			PosY += LINEHEIGHT;
			appSprintf( Text, TEXT("%35u %s"), (DWORD)((FLOAT)NumTimers * PerFrame), TEXT("    timers") );
			STAT_LINE( Ren, StatGreen );
			STAT_COUNTED;
			QUICK_LINES_RENDER( QUICK_DRAW )
			// (More counted under render than render took: the display calls the difference free, against a budget of 0.)
			if( Render_UnknownCycles < 0 )
				QUICK_DRAW( "    free",		(FLOAT)(-Render_UnknownCycles) * Mult,		Render_UnknownCyclesA,		QUICK_BUDGET(0.0f) )
			else
				QUICK_DRAW( "    unknown",	(FLOAT)Render_UnknownCycles * Mult,			Render_UnknownCyclesA,		QUICK_BUDGET(RenderUnknownBudget) )
			QUICK_LINES_REST( QUICK_DRAW )
			#undef QUICK_DRAW

			// (Not counted in the lines.)
			PosY += LINEHEIGHT;
			appSprintf( Text, TEXT("Hitches %4u Seconds %4u"), (DWORD)Frame_HitchesA.GetStatsMax(), (DWORD)Frame_SecondsA.GetStatsMax() );
			STAT_LINE( Ren, StatGreen );
		}
		#undef QUICK_LINES_GAME
		#undef QUICK_LINES_RENDER
		#undef QUICK_LINES_REST
		#undef QUICK_SHARE
		#undef QUICK_BUDGET

		RowHeight += ROWSPACE + MaxLines*LINEHEIGHT;
		Canvas->CurY = RowHeight;
		Ren.Release();
	}

	/*-----------------------------------------------------------------------------
		Render statistics: the counters of the renderers, in columns.
	-----------------------------------------------------------------------------*/

	if( Engine->bShowRenderStats )
	{
		DWORD	Particle_TotalCycles	= Particle_TickCycles + Particle_DrawCycles;
		DWORD	Shadow_TotalCycles		= Shadow_SetLightCycles + Shadow_PrerenderCycles + Shadow_UpdateCycles;

		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Render:") );

		FLOAT	Mult = PerFrame * GSecondsPerCycle * 1000.0;	// (a double product, as the stock's)
		PosX		= ROWSTART - SECTIONSPACE;
		RowHeight	= 104;
		MaxLines	= 0;

		// A count per frame counted: the largest, the average and this frame's (green). A time in milliseconds: the
		// largest, the average and this frame's (red over 5 ms, yellow over 1; the stock code computes the time
		// again for the text and the colour). A size in kilobytes per frame counted (green).
		#define COUNT( label, counter, acc )\
		{\
			PosY += LINEHEIGHT;\
			DWORD Cur = (DWORD)((FLOAT)(counter) * PerFrame);\
			FLOAT Avg = acc.AddStat( (FLOAT)(INT)Cur );\
			FLOAT Top = acc.GetStatsMax();\
			appSprintf( Text, TEXT("%4u %4u %4u %s"), (DWORD)Top, (DWORD)Avg, (DWORD)((FLOAT)(counter) * PerFrame), TEXT(label) );\
			STAT_LINE( Ren, StatGreen );\
			STAT_COUNTED;\
		}
		#define TIME( label, counter, acc )\
		{\
			PosY += LINEHEIGHT;\
			FLOAT Avg = acc.AddStat( (FLOAT)(counter) * Mult );\
			FLOAT Top = acc.GetStatsMax();\
			appSprintf( Text, TEXT("%*.1f %*.1f %*.1f %s"), 4, Top, 4, Avg, 4, (FLOAT)(counter) * Mult, TEXT(label) );\
			STAT_LINE( Ren, (FLOAT)(counter) * Mult > 5.0f ? StatRed : (FLOAT)(counter) * Mult > 1.0f ? StatYellow : StatGreen );\
			STAT_COUNTED;\
		}
		#define KBYTES( label, bytes )\
		{\
			PosY += LINEHEIGHT;\
			appSprintf( Text, TEXT("%14u %s KB"), (DWORD)((FLOAT)((bytes) >> 10) * PerFrame), TEXT(label) );\
			STAT_LINE( Ren, StatGreen );\
			STAT_COUNTED;\
		}
		{
			FDefaultUIRenderer Ren( Canvas->Viewport );

			STAT_HEADER( Ren, TEXT("=Visibility======") );
			KBYTES( "scratch",			Visibility_ScratchBytes );
			TIME ( "setup",				Visibility_SetupCycles,			Visibility_SetupCyclesA );
			PosY += LINEHEIGHT;
			appSprintf( Text, TEXT("%9u(%3u) %s"), (DWORD)((FLOAT)Visibility_MaskRejects * PerFrame), (DWORD)((FLOAT)Visibility_MaskTests * PerFrame), TEXT("mask rejects") );
			STAT_LINE( Ren, StatGreen );
			STAT_COUNTED;
			PosY += LINEHEIGHT;
			appSprintf( Text, TEXT("%9u(%3u) %s"), (DWORD)((FLOAT)Visibility_BoxRejects * PerFrame), (DWORD)((FLOAT)Visibility_BoxTests * PerFrame), TEXT("box rejects") );
			STAT_LINE( Ren, StatGreen );
			STAT_COUNTED;
			TIME ( "traverse",			Visibility_TraverseCycles,		Visibility_TraverseCyclesA );

			STAT_HEADER( Ren, TEXT("=BSP=============") );
			COUNT( "surfaces",			BSP_Surfaces,					BSP_SurfacesA );
			COUNT( "nodes",				BSP_Nodes,						BSP_NodesA );
			COUNT( "sections",			BSP_Sections,					BSP_SectionsA );
			COUNT( "triangles",			BSP_Triangles,					BSP_TrianglesA );
			TIME ( "lighting",			BSP_LightingCycles,				BSP_LightingCyclesA );
			TIME ( "dynamic lighting",	BSP_DynamicLightingCycles,		BSP_DynamicLightingCyclesA );
			COUNT( "dynamic lights",	BSP_DynamicLights,				BSP_DynamicLightsA );
			TIME ( "render",			BSP_RenderCycles,				BSP_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=LightMap========") );
			COUNT( "creations",			LightMap_Creations,				LightMap_CreationsA );
			COUNT( "updates",			LightMap_Updates,				LightMap_UpdatesA );
			KBYTES( "cache",			LightMap_CacheBytes );
			KBYTES( "vidmem",			LightMap_VidMemBytes );

			STAT_HEADER( Ren, TEXT("=StaticMesh======") );
			COUNT( "sections",			StaticMesh_Sections,			StaticMesh_SectionsA );
			COUNT( "triangles",			StaticMesh_Triangles,			StaticMesh_TrianglesA );
			COUNT( "sorted sects",		StaticMesh_SortedSections,		StaticMesh_SortedSectionsA );
			COUNT( "sorted tris",		StaticMesh_SortedTriangles,		StaticMesh_SortedTrianglesA );
			TIME ( "sort",				StaticMesh_SortCycles,			StaticMesh_SortCyclesA );
			TIME ( "render",			StaticMesh_RenderCycles,		StaticMesh_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=Terrain=========") );
			COUNT( "sectors",			Terrain_Sectors,				Terrain_SectorsA );
			COUNT( "triangles",			Terrain_Triangles,				Terrain_TrianglesA );
			TIME ( "render",			Terrain_RenderCycles,			Terrain_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=Projectors======") );
			COUNT( "projectors",		Projector_Projectors,			Projector_ProjectorsA );
			COUNT( "triangles",			Projector_Triangles,			Projector_TrianglesA );
			TIME ( "render",			Projector_RenderCycles,			Projector_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=Stencil=========") );
			COUNT( "surfaces",			Stencil_Surfaces,				Stencil_SurfacesA );
			COUNT( "nodes",				Stencil_Nodes,					Stencil_NodesA );
			TIME ( "sky",				Stencil_SkyCycles,				Stencil_SkyCyclesA );
			TIME ( "render",			Stencil_RenderCycles,			Stencil_RenderCyclesA );
			COUNT( "triangles",			Stencil_Triangles,				Stencil_TrianglesA );

			STAT_HEADER( Ren, TEXT("=DecoLayer=======") );
			COUNT( "triangles",			DecoLayer_Triangles,			DecoLayer_TrianglesA );
			COUNT( "decorations",		DecoLayer_Decorations,			DecoLayer_DecorationsA );
			TIME ( "render",			DecoLayer_RenderCycles,			DecoLayer_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=Mesh============") );
			COUNT( "triangles",			Mesh_Triangles,					Mesh_TrianglesA );
			COUNT( "wedges",			Mesh_Wedges,					Mesh_WedgesA );
			COUNT( "sections",			Mesh_Sections,					Mesh_SectionsA );
			TIME ( "Skn",				Mesh_SkinCycles,				Mesh_SkinCyclesA );
			TIME ( "Res",				Mesh_ResultCycles,				Mesh_ResultCyclesA );
			TIME ( "LOD",				Mesh_LODCycles,					Mesh_LODCyclesA );
			TIME ( "mounting",			Mesh_MountingCycles,			Mesh_MountingCyclesA );
			TIME ( "Ib",				Mesh_IbCycles,					Mesh_IbCyclesA );
			TIME ( "Fr",				Mesh_FrCycles,					Mesh_FrCyclesA );
			TIME ( "render",			Mesh_RenderCycles,				Mesh_RenderCyclesA );

			STAT_HEADER( Ren, TEXT("=UI==============") );
			COUNT( "triangles",			UI_Triangles,					UI_TrianglesA );
			COUNT( "flushes",			UI_NumFlushes,					UI_NumFlushesA );
			COUNT( "chunks",			UI_Chunks,						UI_ChunksA );
			TIME ( "quad",				UI_DrawQuadCycles,				UI_DrawQuadCyclesA );
			TIME ( "tile",				UI_DrawTileCycles,				UI_DrawTileCyclesA );
			TIME ( "string",			UI_DrawStringCycles,			UI_DrawStringCyclesA );
			TIME ( "render",			UI_RenderCycles,				UI_RenderCyclesA );
			TIME ( "total",				UI_TotalCycles,					UI_TotalCyclesA );

			STAT_HEADER( Ren, TEXT("=Particle========") );
			COUNT( "particles",			Particle_NumParticles,			Particle_NumParticlesA );
			COUNT( "forces",			Particle_NumForces,				Particle_NumForcesA );
			COUNT( "flushes",			Particle_Flushes,				Particle_FlushesA );
			COUNT( "projectors",		Particle_Projectors,			Particle_ProjectorsA );
			TIME ( "draw",				Particle_DrawCycles,			Particle_DrawCyclesA );
			TIME ( "force",				Particle_ForceCycles,			Particle_ForceCyclesA );
			TIME ( "tick",				Particle_TickCycles,			Particle_TickCyclesA );
			TIME ( "total",				Particle_TotalCycles,			Particle_TotalCyclesA );

			STAT_HEADER( Ren, TEXT("=Shadows=========") );
			COUNT( "static",			Shadow_Static,					Shadow_StaticA );
			COUNT( "dynamic",			Shadow_Dynamic,					Shadow_DynamicA );
			COUNT( "other",				(INT)(Shadow_Projectors - Shadow_Dynamic - Shadow_Static), Shadow_OtherA );	// (signed in the stock)
			TIME ( "update",			Shadow_UpdateCycles,			Shadow_UpdateCyclesA );
			TIME ( "setlight",			Shadow_SetLightCycles,			Shadow_SetLightCyclesA );
			TIME ( "prerender",			Shadow_PrerenderCycles,			Shadow_PrerenderCyclesA );
			TIME ( "(render)",			Shadow_RenderCycles,			Shadow_RenderCyclesA );
			TIME ( "(attach)",			Shadow_AttachCycles,			Shadow_AttachCyclesA );
			TIME ( "(setup)",			Shadow_SetupCycles,				Shadow_SetupCyclesA );
			TIME ( "(filter)",			Shadow_FilterCycles,			Shadow_FilterCyclesA );
			TIME ( "(create)",			Shadow_CreateCycles,			Shadow_CreateCyclesA );
			TIME ( "total",				Shadow_TotalCycles,				Shadow_TotalCyclesA );

			Ren.Release();
		}

		// The frame as a whole, in the next column (with a renderer of its own in the stock code). A time of this
		// column is computed once (the stock keeps it for the colour); the engine's and the level's counters are
		// signed here, the stock's own counters not.
		{
			DWORD	StatsCycles		= Frame_StatsCycles;
			FDefaultUIRenderer Ren( Canvas->Viewport );

			FLOAT	Frame_FPS		= 1.0 / ((DOUBLE)FrameCycles * GSecondsPerCycle);
			INT		Render_Cycles	= Engine->ClientCycles;
			INT		Game_Cycles		= Engine->GameCycles;
			INT		NumTimers		= FTimerManager::NumTimers();
			INT		UnknownCycles	= FrameCycles - Game_Cycles - Render_Cycles;

			#define MAIN_TIME( label, val, acc )\
			{\
				PosY += LINEHEIGHT;\
				FLOAT Val = (val);\
				FLOAT Avg = acc.AddStat( Val );\
				FLOAT Top = acc.GetStatsMax();\
				appSprintf( Text, TEXT("%*.1f %*.1f %*.1f %s"), 4, Top, 4, Avg, 4, Val, TEXT(label) );\
				STAT_LINE( Ren, Val > 5.0f ? StatRed : Val > 1.0f ? StatYellow : StatGreen );\
				STAT_COUNTED;\
			}
			STAT_HEADER( Ren, TEXT("=MAIN===========") );
			MAIN_TIME( "STATS",			(FLOAT)StatsCycles * Mult,					Main_StatsCyclesA );
			MAIN_TIME( "frame",			(FLOAT)FrameCycles * Mult,					Frame_CyclesA );
			MAIN_TIME( "render",		(FLOAT)Render_Cycles * Mult,				Render_CyclesA );
			MAIN_TIME( "game",			(FLOAT)Game_Cycles * Mult,					Game_CyclesA );
			MAIN_TIME( "trace",			(FLOAT)Level->TraceCycles[0] * Mult,		Game_TraceCyclesA );
			MAIN_TIME( " terrain",		(FLOAT)Level->TraceCycles[1] * Mult,		Game_TraceTerrainCyclesA );
			MAIN_TIME( " level",		(FLOAT)Level->TraceCycles[2] * Mult,		Game_TraceLevelCyclesA );
			MAIN_TIME( " actor",		(FLOAT)Level->TraceCycles[3] * Mult,		Game_TraceActorCyclesA );
			MAIN_TIME( "timer",			(FLOAT)FTimerManager::FTimerCycles * Mult,	Game_TimerCyclesA );
			PosY += LINEHEIGHT;
			appSprintf( Text, TEXT("%4u %s"), NumTimers, TEXT("timers") );
			STAT_LINE( Ren, StatGreen );
			STAT_COUNTED;
			MAIN_TIME( "unknown",		(FLOAT)UnknownCycles * Mult,				Main_UnknownCyclesA );
			#undef MAIN_TIME

			// The frame rate, per frame counted (the last line: not counted).
			PosY += LINEHEIGHT;
			DWORD Cur = (DWORD)(Frame_FPS * PerFrame);
			FLOAT Avg = Frame_FPSA.AddStat( (FLOAT)(INT)Cur );
			FLOAT Top = Frame_FPSA.GetStatsMax();
			appSprintf( Text, TEXT("%4u %4u %4u %s"), (DWORD)Top, (DWORD)Avg, Cur, TEXT("FPS") );
			STAT_LINE( Ren, StatGreen );

			RowHeight += ROWSPACE + MaxLines*LINEHEIGHT;
			Canvas->CurY = RowHeight;
			Ren.Release();
		}
		#undef COUNT
		#undef TIME
		#undef KBYTES
	}

	/*-----------------------------------------------------------------------------
		Game, net, hardware and Matinee statistics: lines through the canvas.
	-----------------------------------------------------------------------------*/

	Canvas->CurY += 8.0f;
	if( Engine->bShowGameStats )
	{
		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Game:") );

		// (Yellow when collision with static meshes takes a quarter of the frame.)
		Result += DrawStat( Canvas, (FLOAT)StaticMesh_CollisionCycles / (FLOAT)FrameCycles < 0.25f ? StatGreen : StatYellow, 16,
			TEXT("Collision: %2.1f staticmesh"),
			(DOUBLE)StaticMesh_CollisionCycles * (DOUBLE)PerFrame * GSecondsPerCycle * 1000.0 );

		// The level's own counters, a line each.
		FString LevelStats = Level->GetStats( Mode, PerFrame );
		Result += LevelStats;
		while( LevelStats.InStr(TEXT("\n")) != -1 )
		{
			FString Left = LevelStats.Left( LevelStats.InStr(TEXT("\n")) );
			DrawStat( Canvas, StatGreen, 16, *Left );
			LevelStats = LevelStats.Mid( Left.Len()+1 );
		}

		Result += DrawStat( Canvas, StatGreen, 16, TEXT("Karma Collision: (Far) %2.1f (Near) %2.1f, Karma Dynamics %2.1f"),
			(DOUBLE)Karma_CollisionFarCycles  * (DOUBLE)PerFrame * GSecondsPerCycle * 1000.0,
			(DOUBLE)Karma_CollisionNearCycles * (DOUBLE)PerFrame * GSecondsPerCycle * 1000.0,
			(DOUBLE)Karma_DynamicsCycles      * (DOUBLE)PerFrame * GSecondsPerCycle * 1000.0 );
	}

	Canvas->CurY += 8.0f;
	if( bShowNet )
	{
		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Net:") );
		UNetConnection* Conn;
		if( Level->NetDriver && (Conn=Level->NetDriver->ServerConnection)!=NULL )
		{
			INT ChCount=0;
			for( INT i=0; i<UNetConnection::MAX_CHANNELS; i++ )
				ChCount += (Conn->Channels[i]!=NULL);
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("  % 4i Ping"),					(INT)(Conn->BestLag*1000.0f) );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("  % 4i Channels"),				ChCount );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("  % 4i    % 4i Unordered/Sec"),	(INT)Conn->InOrder, (INT)Conn->OutOrder );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT(" % 4i%%   % 4i%% Packet Loss"),	(INT)Conn->InLoss, (INT)Conn->OutLoss );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("% 6i  % 6i Packets/Sec"),		(INT)Conn->InPackets, (INT)Conn->OutPackets );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("% 6i  % 6i Bunches/Sec"),		(INT)Conn->InBunches, (INT)Conn->OutBunches );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("% 6i%s % 6i%s Bytes/Sec"),
				(INT)Conn->InRate,  !(Conn->InRate *0.95<=Conn->CurrentNetSpeed) ? TEXT("*") : TEXT(" "),	// (0.95: a double in the stock)
				(INT)Conn->OutRate, !(Conn->OutRate*0.95<=Conn->CurrentNetSpeed) ? TEXT("*") : TEXT(" ") );
			Result += DrawStat( Canvas, StatGreen, 16, TEXT("% 6i  % 6i %sSpeed"),
				(INT)Conn->CurrentNetSpeed, (INT)Conn->CurrentNetSpeed,
				(Level->NetDriver && Level->NetDriver->ServerConnection->URL.HasOption(TEXT("LAN"))) ? TEXT("Lan") : TEXT("Net") );	// (stock: "Lan")
#else
			DRAW_STRING( FString::Printf(TEXT(" NO TARGET! 'TraceForMemStats' to target")));
#endif
		}
	}

#if U2_RETAIL
	Canvas->CurY += 8.0f;
	if( Engine->bShowHardwareStats )
#else
	if(bShowMemStats )
#endif
	{
#if U2_RETAIL
		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Hardware:") );

		// The render device's lines, indented.
		Canvas->OrgX = 32.0f;
		Canvas->ClipX = Viewport->SizeX - 32;
		FString DeviceStats = Viewport->RenDev->GetStats( Mode, PerFrame );
		Result += DeviceStats;
		while( DeviceStats.InStr(TEXT("\n")) != -1 )
		{
			FString Left = DeviceStats.Left( DeviceStats.InStr(TEXT("\n")) );
			DrawStat( Canvas, StatGreen, 16, *Left );
			DeviceStats = DeviceStats.Mid( Left.Len()+1 );
#else
		DRAW_HEADLINE( TEXT("- Memory ------") );

		FString tempString;
		FStringOutputDevice StrOut;
		Engine->Exec( TEXT("MEMINFO"), StrOut );
		tempString = *StrOut;
		const TCHAR* Str = *tempString;

		TCHAR tmp[20];

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Phys Mem Usage"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Total Phys Mem"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Page File Usage"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Total Page File"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Virtual Mem Usage"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("%s Total Virtual Mem"), tmp));

		ParseToken(Str, tmp, 20, 0);
		DRAW_STRING( FString::Printf(TEXT("0.%s  Memory Load"), tmp));

		DRAW_HEADLINE( TEXT("- Loki ---------") );
		DRAW_STRING( Loki::SmallObject::GetStats() );
#endif
		}
#if U2_RETAIL
		Canvas->OrgX = 0.0f;
		Canvas->ClipX = Viewport->SizeX;

		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Loki memory:") );
		FString LokiStats = Loki::SmallObject::GetStats();
		Canvas->OrgX = 32.0f;
		Canvas->ClipX = Viewport->SizeX - 32;
		DrawStat( Canvas, StatGreen, 16, *LokiStats );
		Canvas->OrgX = 0.0f;
		Canvas->ClipX = Viewport->SizeX;
	}

	Canvas->CurY += 8.0f;
	if( Engine->bShowMatineeStats )
	{
		Result += DrawStat( Canvas, StatWhite, 16, TEXT("Matinee:") );
		Canvas->OrgX = 32.0f;
		Canvas->ClipX = Viewport->SizeX - 32;

		Result += DrawStat( Canvas, StatGreen, 16, TEXT("Scenes: %d\n"), RETAIL_MATINEE_RUNNING_SCENES );

		INT SceneCount = 0;
		for( INT i=0; i<Level->Actors.Num(); i++ )
		{
			ASceneManager* SM = Cast<ASceneManager>( Level->Actors(i) );
			if( SM && SM->bIsRunning )
			{
				Result += DrawStat( Canvas, StatGreen, 0, TEXT(" \n") );
				SceneCount++;
				Result += DrawStat( Canvas, StatRed, 24, TEXT("SCENE #%d  NAME: %s\n"), SceneCount, *SM->Tag );	// (red in the stock)
				Result += DrawStat( Canvas, StatGreen, 24, TEXT("Complete : %2.1f%%%%, %2.1f tick\n"),
					(DOUBLE)(SM->PctSceneComplete * 100.0f),
					(DOUBLE)Matinee_TickCycles * (DOUBLE)PerFrame * GSecondsPerCycle * 1000.0 );
				Result += DrawStat( Canvas, StatGreen, 0, TEXT(" \n") );
				Result += DrawStat( Canvas, StatGreen, 24, TEXT("SUBACTIONS\n") );
				for( INT s=0; s<SM->SubActions.Num(); s++ )
				{
					UMatSubAction* SubAction = SM->SubActions(s);
					// (Stock: running yellow, expired grey, else green.)
					FColor Color = SubAction->Status==SASTATUS_Running ? StatYellow : SubAction->Status==SASTATUS_Expired ? StatGrey : StatGreen;
					Result += DrawStat( Canvas, Color, 32, *SubAction->GetStatString() );
				}
			}
		}

		Canvas->OrgX = 0.0f;
		Canvas->ClipX = Viewport->SizeX;
	}

	// Nobody counts frames: the counters are this frame's alone and start again.
	if( Mode == 0 )
		Reset();

	Level->TraceCycles[0] = 0;
	Level->TraceCycles[1] = 0;
	Level->TraceCycles[2] = 0;
	Level->TraceCycles[3] = 0;
	FTimerManager::FTimerCycles = 0;
	Level->ClearStats();

	unclock(GStatsCycles);
	clock(Engine->ClientCycles);

	return Result;
#endif
	unguard;
}
#if !U2_RETAIL
FEngineStats::FEngineStats()
{
	guard(FEngineStats::FEngineStats);
	
	//NEW (mdf) spam: debugf( L"FEngineStats::FEngineStats()" );
	appMemset( &STATS_FirstEntry, 0xFF, (PTRINT) &STATS_LastEntry - (PTRINT) &STATS_FirstEntry );
	unguard;
}

// (CE Engine.dll 0x10502f00) The UI section has its drawing and expression-term timings.
void FEngineStats::Init()
{
	guard(FEngineStats::Init);

	//NEW (mdf) spam: debugf( L"FEngineStats::Init()" );

	// If already initialized retrieve indices from GStats.
	if( GStats.Registered[STATSTYPE_Render] )
	{
		INT* Dummy = &STATS_Frame_TotalCycles;
		for( INT i=0; i<GStats.Stats[STATSTYPE_Render].Num(); i++ )
			*(Dummy++) = GStats.Stats[STATSTYPE_Render](i).Index;

		Dummy = &STATS_Game_ScriptCycles;
		for( INT i=0; i<GStats.Stats[STATSTYPE_Game].Num(); i++ )
			*(Dummy++) = GStats.Stats[STATSTYPE_Game](i).Index;

		Dummy = &STATS_Net_Ping;
		for( INT i=0; i<GStats.Stats[STATSTYPE_Net].Num(); i++ )
			*(Dummy++) = GStats.Stats[STATSTYPE_Net](i).Index;

		return;
	}

	// Register all stats with GStats.
	STATS_Batch_Batches							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Batches"			), TEXT("Batch"		), STATSUNIT_Default				);
	STATS_Batch_Primitives						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Primitives"		), TEXT("Batch"		), STATSUNIT_Default				);
	STATS_Batch_RenderCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Batch"		), STATSUNIT_MSec					);

	STATS_BSP_CollisionCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("BSP"				), TEXT("Collision"	),	STATSUNIT_MSec			);
	STATS_BSP_DynamicLightingCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DynamicLighting"	), TEXT("BSP"		), STATSUNIT_MSec					);
	STATS_BSP_DynamicLights						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DynamicLights"		), TEXT("BSP"		), STATSUNIT_Default				);
	STATS_BSP_Nodes								= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Nodes"				), TEXT("BSP"		), STATSUNIT_Default				);
	STATS_BSP_RenderCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("BSP"		), STATSUNIT_MSec					);
	STATS_BSP_Sections							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Sections"			), TEXT("BSP"		), STATSUNIT_Default				);
	STATS_BSP_Triangles							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("BSP"		), STATSUNIT_Default				);

	STATS_Corona_CollisionCycles				= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Corona"					), TEXT("Collision"	),	STATSUNIT_MSec			);

	STATS_DecoLayer_Decorations					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Decorations"		), TEXT("DecoLayer"	), STATSUNIT_Default				);
	STATS_DecoLayer_RenderCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("DecoLayer"	), STATSUNIT_MSec					);
	STATS_DecoLayer_Triangles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("DecoLayer"	), STATSUNIT_Default				);

	STATS_Fluid_RenderCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Fluid"		), STATSUNIT_MSec					);
	STATS_Fluid_SimulateCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Simulate"			), TEXT("Fluid"		), STATSUNIT_MSec					);
	STATS_Fluid_VertexGenCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("VertexGen"			), TEXT("Fluid"		), STATSUNIT_MSec					);

	STATS_Frame_RenderCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Frame"		), STATSUNIT_MSec					);
	STATS_Frame_RenderOverlayCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Overlay"			), TEXT("Frame"		), STATSUNIT_MSec					);
	STATS_Frame_Temp1Cycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Temp1"				), TEXT("Frame"		), STATSUNIT_MSec					);
	STATS_Frame_Temp2Cycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Temp2"				), TEXT("Frame"		), STATSUNIT_MSec					);
	STATS_Frame_Temp3Cycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Temp3"				), TEXT("Frame"		), STATSUNIT_MSec					);
	STATS_Frame_TotalCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Frame"				), TEXT("Frame"		), STATSUNIT_MSec					);

	STATS_Game_ActorTickCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Actor"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_AnimationCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Animation"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_AudioTickCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Audio"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_CanvasCycles						= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Canvas"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_CleanupDestroyedCycles			= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("CleanupDestroyed"	), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_FindPathCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Path"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_HUDPostRender					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("HUD PostRender"	), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_InteractionPostRender			= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Interaction Post"	), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_InteractionPreRender				= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Interaction Pre"	), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_MLCheckCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("MLChecks"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_MoveCycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Move"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_MPCheckCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("MPChecks"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_NetTickCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Net"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_NumMoves							= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Move"				), TEXT("Game"		), STATSUNIT_Combined_Default_MSec	);
	STATS_Game_PhysicsCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Physics"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_ScriptCycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Script"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_ScriptDebugTime					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("ScriptDebug"		), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_ScriptTickCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("ScriptTick"		), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_SeePlayerCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("See"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_SpawningCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Spawning"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_UnusedCycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_UpdateRenderData					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("RenderData"		), TEXT("Game"		), STATSUNIT_MSec					);

	STATS_Game_HearCycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Hear"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_CScriptCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("CScript"			), TEXT("Game"		), STATSUNIT_MSec					);

	STATS_Game_TraceCycles						= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Trace"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_TraceActorCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Actor"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_TraceLevelCycles					= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Level"				), TEXT("Game"		), STATSUNIT_MSec					);
	STATS_Game_TraceTerrainCycles				= GStats.RegisterStats( STATSTYPE_Game,	  STATSDATATYPE_DWORD, TEXT("Terrain"			), TEXT("Game"		), STATSUNIT_MSec					);

	STATS_Karma_Collision						= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Collision"				), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_CollisionContactGen				= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("  ContactGen"			), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_Dynamics						= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Dynamics"				), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_physKarma						= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("physKarma"				), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_physKarma_Con					= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("physKarma Constraint"  ), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_physKarmaRagDoll				= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("physKarmaRagdoll"		), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_RagdollTrilist					= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("RagdollTrilist"		), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_Temp							= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Temp"					), TEXT("Karma"	    ), STATSUNIT_MSec				);
	STATS_Karma_TrilistGen						= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("  TrilistGen"			), TEXT("Karma"	    ), STATSUNIT_MSec				);

	STATS_LightMap_Cycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Time"				), TEXT("LightMap"	), STATSUNIT_MSec					);
	STATS_LightMap_Updates						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Updates"			), TEXT("LightMap"	), STATSUNIT_Default				);

	STATS_Matinee_TickCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Tick"				), TEXT("Matinee"	), STATSUNIT_MSec					);

	STATS_Mesh_DrawCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Draw"				), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_LODCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("LOD"				), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_PoseCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Pose"				), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_ResultCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Result"			), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_RigidCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Rigid"				), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_SkelCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Skel"				), TEXT("Mesh"		), STATSUNIT_MSec					);
	STATS_Mesh_SkinCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Skin"				), TEXT("Mesh"		), STATSUNIT_MSec					);

	STATS_Net_Channels							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Channels"			), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_InBunches							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Bunches"			), TEXT("Net"		), STATSUNIT_Combined_Default_Default	);
	STATS_Net_InBytes							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Bytes"				), TEXT("Net"		), STATSUNIT_Combined_Default_Default	);
	STATS_Net_InPacketLoss						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("PacketLoss"		), TEXT("Net"		), STATSUNIT_Combined_Default_Default	);
	STATS_Net_InPackets							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Packets"			), TEXT("Net"		), STATSUNIT_Combined_Default_Default	);
	STATS_Net_InUnordered						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Unorderd"			), TEXT("Net"		), STATSUNIT_Combined_Default_Default	);
	STATS_Net_NumPV								= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("PV"				), TEXT("Game"		), STATSUNIT_Default					);
	STATS_Net_NumReps							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Reps"				), TEXT("Game"		), STATSUNIT_Default					);
	STATS_Net_NumRPC							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("RPC"				), TEXT("Game"		), STATSUNIT_Default					);
	STATS_Net_OutBunches						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Bunches"			), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_OutBytes							= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Bytes"				), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_OutPacketLoss						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("PacketLoss"		), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_OutPackets						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Packets"			), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_OutUnordered						= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Unordered"			), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_Ping								= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Ping"				), TEXT("Net"		), STATSUNIT_Default					);
	STATS_Net_Speed								= GStats.RegisterStats( STATSTYPE_Net,	  STATSDATATYPE_DWORD, TEXT("Speed"				), TEXT("Net"		), STATSUNIT_Default					);

	STATS_Projector_AttachCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Attach"			), TEXT("Projector"	), STATSUNIT_MSec						);
	STATS_Projector_Projectors					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Projectors"		), TEXT("Projector"	), STATSUNIT_Default					);
	STATS_Projector_RenderCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Projector"	), STATSUNIT_MSec						);
	STATS_Projector_Triangles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("Projector"	), STATSUNIT_Default					);

	STATS_Particle_DrawCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DrawCycles"		), TEXT("Particle"	), STATSUNIT_MSec						);
	STATS_Particle_TickCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TickCycles"		), TEXT("Particle"	), STATSUNIT_MSec						);
	STATS_Particle_ForceCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ForceCycles"		), TEXT("Particle"	), STATSUNIT_MSec						);
	STATS_Particle_NumForces					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("NumForces"			), TEXT("Particle"	), STATSUNIT_Default						);
	STATS_Particle_NumParticles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("NumParticles"		), TEXT("Particle"	), STATSUNIT_Default						);
	STATS_Particle_Flushes						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Flushes"			), TEXT("Particle"	), STATSUNIT_Default						);
	STATS_Particle_Projectors					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Projectors"		), TEXT("Particle"	), STATSUNIT_Default						);

	STATS_UI_GameCycles							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UIGame"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_RenderCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UIRender"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_DrawQuadCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DrawQuad"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_DrawTileCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DrawTile"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_DrawStringCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DrawString"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_InRenderCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("InRender"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_Triangles							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_NumFlushes							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("NumFlushes"		), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_GetScreenCoordsCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("GetScreenCoords"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_FindNameCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("FindName"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_CreateNameCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("CreateName"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_CreateTransientNameCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("CreateTransientName"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermWidthCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermWidth"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermHeightCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermHeight"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermXCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermX"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermYCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermY"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermScreenXCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermScreenX"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermScreenYCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermScreenY"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermAlphaCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermAlpha"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermRCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermR"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermGCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermG"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermBCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermB"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermACycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermA"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermSliderValueCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermSliderValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermSliderNormValueCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermSliderNormValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermSliderIntValueCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermSliderIntValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermSliderStringValueCycles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermSliderStringValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermParentCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermParent"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermRootCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermRoot"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_TermStateCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("TermState"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprWidthCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprWidth"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprHeightCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprHeight"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprXCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprX"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprYCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprY"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprScreenXCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprScreenX"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprScreenYCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprScreenY"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprAlphaCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprAlpha"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprRCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprR"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprGCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprG"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprBCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprB"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprACycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprA"				), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprSliderValueCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprSliderValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprSliderNormValueCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprSliderNormValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprSliderIntValueCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprSliderIntValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprSliderStringValueCycles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprSliderStringValue"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprParentCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprParent"		), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprRootCycles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprRoot"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprStateCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprState"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprFieldCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprField"			), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExprParentNamedCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExprParentNamed"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_ExpressionEventCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ExpressionEvent"	), TEXT("UI"		), STATSUNIT_MSec						);
	STATS_UI_NumExpressions						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("NumExpressions"	), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_FindLooseComponents				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("FindLooseComponents"	), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused0							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused1							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused2							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused3							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused4							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused5							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused6							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	STATS_UI_Unused7							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Unused"			), TEXT("UI"		), STATSUNIT_Default					);
	
	STATS_StaticMesh_BatchedRenderCycles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedRender"				), TEXT("StaticMesh"), STATSUNIT_MSec				);
	STATS_StaticMesh_BatchedSortCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedSort"				), TEXT("StaticMesh"), STATSUNIT_MSec				);
	STATS_StaticMesh_BatchedSortedSections		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedSortedSections"		), TEXT("StaticMesh"), STATSUNIT_Default			);
	STATS_StaticMesh_BatchedSortedTriangles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedSortedTriangles"	), TEXT("StaticMesh"), STATSUNIT_Default			);
	STATS_StaticMesh_BatchedUnsortedSections	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedUnsortedSections"	), TEXT("StaticMesh"), STATSUNIT_Default			);
	STATS_StaticMesh_BatchedUnsortedTriangles	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BatchedUnsortedTriangles"	), TEXT("StaticMesh"), STATSUNIT_Default			);
	STATS_StaticMesh_Batches					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Batches"					), TEXT("StaticMesh"), STATSUNIT_Default			);
	STATS_StaticMesh_CollisionCacheFlushes		= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("StaticMesh Cache Flushes"	), TEXT("" ),			STATSUNIT_Default			);
	STATS_StaticMesh_CollisionCacheHits			= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("StaticMesh Cache Hits"		), TEXT("" ),			STATSUNIT_Default			);
	STATS_StaticMesh_CollisionCacheMisses		= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("StaticMesh Cache Misses"	), TEXT("" ),			STATSUNIT_Default			);
	STATS_StaticMesh_CollisionCycles			= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("StaticMesh"				), TEXT("Collision" ),	STATSUNIT_MSec				);
	STATS_StaticMesh_RenderCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"), TEXT("StaticMesh"), STATSUNIT_MSec );
	STATS_StaticMesh_Triangles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"), TEXT("StaticMesh"), STATSUNIT_Default );
	STATS_StaticMesh_UnbatchedRenderCycles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedRender"			), TEXT("StaticMesh"), STATSUNIT_MSec		);
	STATS_StaticMesh_UnbatchedSortCycles		= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedSort"				), TEXT("StaticMesh"), STATSUNIT_MSec		);
	STATS_StaticMesh_UnbatchedSortedSections	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedSortedSections"	), TEXT("StaticMesh"), STATSUNIT_Default	);
	STATS_StaticMesh_UnbatchedSortedTriangles	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedSortedTriangles"	), TEXT("StaticMesh"), STATSUNIT_Default	);
	STATS_StaticMesh_UnbatchedUnsortedSections	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedUnsortedSections"	), TEXT("StaticMesh"), STATSUNIT_Default	);
	STATS_StaticMesh_UnbatchedUnsortedTriangles	= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("UnbatchedUnsortedTriangles"), TEXT("StaticMesh"), STATSUNIT_Default	);

	STATS_Stats_RenderCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Stats Render"		), TEXT("Frame"		), STATSUNIT_MSec					);

	STATS_Stencil_Nodes							= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Nodes"				), TEXT("Stencil"	), STATSUNIT_Default				);
	STATS_Stencil_RenderCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Stencil"	), STATSUNIT_MSec					);
	STATS_Stencil_Triangles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("Stencil"	), STATSUNIT_Default				);

	STATS_Terrain_CollisionCycles				= GStats.RegisterStats( STATSTYPE_Game,   STATSDATATYPE_DWORD, TEXT("Terrain"					), TEXT("Collision"	),	STATSUNIT_MSec			);
	STATS_Terrain_DrawPrimitives				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("DrawPrimitives"	), TEXT("Terrain"	), STATSUNIT_Default				);
	STATS_Terrain_RenderCycles					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Render"			), TEXT("Terrain"	), STATSUNIT_MSec					);
	STATS_Terrain_Sectors						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Sectors"			), TEXT("Terrain"	), STATSUNIT_Default				);
	STATS_Terrain_Triangles						= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Triangles"			), TEXT("Terrain"	), STATSUNIT_Default				);

	STATS_Visibility_BoxRejects					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BoxRejects"		), TEXT("Visibility"), STATSUNIT_Default				);
	STATS_Visibility_BoxTests					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("BoxTests"			), TEXT("Visibility"), STATSUNIT_Default				);
	STATS_Visibility_MaskRejects				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("MaskRejects"		), TEXT("Visibility"), STATSUNIT_Default				);
	STATS_Visibility_MaskTests					= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("MaskTests"			), TEXT("Visibility"), STATSUNIT_Default				);
	STATS_Visibility_MeshLightCycles			= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("MeshLight"			), TEXT("Visibility"), STATSUNIT_MSec					);
	STATS_Visibility_ScratchBytes				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("ScratchBytes"		), TEXT("Visibility"), STATSUNIT_KByte					);
	STATS_Visibility_SetupCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Setup"				), TEXT("Visibility"), STATSUNIT_MSec					);
	STATS_Visibility_TraverseCycles				= GStats.RegisterStats( STATSTYPE_Render, STATSDATATYPE_DWORD, TEXT("Traverse"			), TEXT("Visibility"), STATSUNIT_MSec					);

	// Initialized.
	GStats.Registered[STATSTYPE_Render] = 1;
	GStats.Registered[STATSTYPE_Game]	= 1;
	GStats.Registered[STATSTYPE_Net]	= 1;

	unguard;
}

void FStats::ResetFrameTimeWindow()
{
	TotalFrameRate = 0.0f;
	
	ListStart = 0;
	ListEnd = 0; //ARRAY_COUNT(FrameTimeSamples)-1;
	ListCount = 0;

	for( INT ii=0; ii<ARRAY_COUNT(FrameTimeSamples); ii++ )
		FrameTimeSamples[ ii ] = -1.0f;
		
	TotalFrameTime = 0.0f;
	NumFrameSamples = 0;
	MinLastSec =  9999.f;
	MaxLastSec = -9999.f;
}

void FStats::ClearStats()
{
	guard(FStats::ClearStats);

	// NOTE: let's try to keep this sorted by group and within groups except for misc at the bottom
	Frame_CyclesA.ClearStats();
	Frame_FPSA.ClearStats();
	Frame_StatsCyclesA.ClearStats();
	Frame_Temp1CyclesA.ClearStats();
	Frame_Temp2CyclesA.ClearStats();
	Frame_Temp3CyclesA.ClearStats();
	Frame_UnknownCyclesA.ClearStats();

	Game_ActorTickCyclesA.ClearStats();
	Game_AnimationCyclesA.ClearStats();
	Game_CyclesA.ClearStats();
	Game_HearCyclesA.ClearStats();
	Game_KarmaCyclesA.ClearStats();
	Game_MoveCyclesA.ClearStats();
	Game_CScriptCyclesA.ClearStats();
	Game_PathCyclesA.ClearStats();
	Game_ScriptCyclesA.ClearStats();
	Game_ScriptTickCyclesA.ClearStats();
	Game_SeeCyclesA.ClearStats();
	Game_PhysicsCyclesA.ClearStats();
	Game_TickCyclesA.ClearStats();
	Game_TimerCyclesA.ClearStats();
	Game_TraceCyclesA.ClearStats();
	Game_TraceActorCyclesA.ClearStats();
	Game_TraceLevelCyclesA.ClearStats();
	Game_TraceTerrainCyclesA.ClearStats();

	Particle_CyclesA.ClearStats();
	Particle_DrawCyclesA.ClearStats();

	Render_BSPCyclesA.ClearStats();
	Render_CyclesA.ClearStats();
	Render_DecoLayerCyclesA.ClearStats();
	Render_LightingCyclesA.ClearStats();
	Render_MeshCyclesA.ClearStats();
	Render_OverlayCyclesA.ClearStats();
	Render_ProjectorCyclesA.ClearStats();
	Render_StaticMeshCyclesA.ClearStats();
	Render_TerrainCyclesA.ClearStats();
	Render_VisibilityCyclesA.ClearStats();
	Render_UnknownCyclesA.ClearStats();

	UI_TotalCyclesA.ClearStats();
	
	unguard;
}
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
