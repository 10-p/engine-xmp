/*=============================================================================
	UnLaunchTest.h: the launchers' test run (Launch.cpp, SDLLaunch.cpp).

	-TESTRUN makes a run repeatable: every tick is 1/30 s whatever the machine's
	speed, the random number generator starts from a fixed seed and the inis are
	not written back. On top of it:

		-TESTSHOTS=<frame>[,<frame>...]	"shot" at those ticks (..\ScreenShots)
		-TESTEXEC=<frame>:<command>[|<frame>:<command>...]
										console commands at those ticks (natively ';'
										separates them too); "KEY <n>" presses
										input key n (EInputKey) at the tick and lets it go
										at the next, "KEYDOWN <n>" holds it until
										"KEYUP <n>", "AXIS <n> <delta>" moves axis n
										(IK_MouseX...) by delta, "USE <Class>" makes the
										player use the nearest actor of that class as if
										looking at it (a network client turns to it and uses
										it three ticks later; "USE" alone is the console's),
										"DUMP <Class>" logs every property of the nearest actor of
										that class ("DUMP <Package.Object>": of that object) (the
										last switch: it runs to the end of the command line)
		-TESTEXIT=<frame>				leave the game at that tick
		-TESTREALTIME					(native) each tick lasts at least 1/30 s of wall time, so a
										test run keeps pace with a network game it joins
		-TESTRANDTRACE=<file>			(Linux, Android; XMP's stock-layout build) every random number's callers, one line each
										(the web: the scripts' notes and a line per number, with no callers)
		-TESTCAMERA					with every shot: the camera PlayerCalcView gives, the FOV and the viewport's
										frame count and size
		-TESTRANDCHECK					every 10 ticks one random number is logged and the
										generator seeded again with the tick, so two runs'
										logs show in which 10 ticks their draws first differ
										(it changes the numbers drawn; without it the
										generator's state is logged every 10 ticks and the
										draws are left as they are)
		-TESTRANDTICKS=<first>:<last>	the random state after every tick from <first> to <last>, not
										only every tenth
		-TESTPAWN=<ticks>				for the first <ticks> ticks (and before the first, as tick 0):
										the player's pawn (location, velocity, physics, base) and,
										the first time, the terrain vertices of the quad under it,
										the projectors around it and what the engine's point checks
										find there (members read by layout, the engine called through
										its exports and interfaces: works with the stock DLLs too)
		-TESTPROBE=<Class>:<first>:<last>:<hex offset>[,<hex offset>...]
										from tick <first> to <last> (0 = before the first tick), for
										every actor of <Class> (or a subclass): its address and the
										4-byte members at those offsets, as float and hex (layout
										reads: stock DLLs too); the offset "s" adds the script's
										state, function, code offset and latent action
		-TESTTRACE=<Actor>:<first>:<last>:<dx>,<dy>,<dz>[:<x>,<y>,<z>]
										from tick <first> to <last>, the line check the level makes from
										that actor's location (or from the start given as the floats'
										hex bits) by that offset with its cylinder (and the level's BSP
										alone), as hex: for looking only, a check moves the collision
										hash's tag

	The log gets one "TestRun:" line per event and, at the exit, the next value
	of the random number generator: two runs that simulated the same thing print
	the same value. tools/test/ runs the builds this way and compares them.
=============================================================================*/

#ifndef _INC_UNLAUNCHTEST
#define _INC_UNLAUNCHTEST

// The random number generator's state. The MSVC build has the C runtime's (state = state*214013+2531011, each
// number (state>>16)&0x7fff), which cannot be read: three numbers drawn give the state they came from, and the
// generator is seeded with it again, so the run draws on as if nothing had been drawn.
#if _MSC_VER
static INT LaunchTestRandState()
{
	DWORD R0 = appRand(), R1 = appRand(), R2 = appRand();
	for( DWORD Unknown=0; Unknown<0x20000; Unknown++ )
	{
		DWORD S1 = (R0<<16) | (Unknown&0xffff) | ((Unknown&0x10000)<<15);
		DWORD S2 = S1*214013u + 2531011u;
		DWORD S3 = S2*214013u + 2531011u;
		if( ((S2>>16)&0x7fff)==R1 && ((S3>>16)&0x7fff)==R2 )
		{
			// The state before the first of the three (0xb9b33155 is 214013's inverse modulo 2^32).
			DWORD S0 = (S1 - 2531011u) * 0xb9b33155u;
			appRandInit( (INT)S0 );
			return (INT)S0;
		}
	}
	return 0;
}
#define LAUNCHTEST_RANDSTATE LaunchTestRandState()
#else
#define LAUNCHTEST_RANDSTATE appRandPeek()
#endif

// -TESTEXEC's other separator: ';' natively (the web launcher's engine options keep no '|').
#if _MSC_VER
#define LAUNCHTEST_EXEC_SEPARATOR(C) 0
#else
#define LAUNCHTEST_EXEC_SEPARATOR(C) ((C)==';')
#endif

struct FLaunchTestRun
{
	UBOOL			Enabled;
	INT				Frame;
	INT				ExitFrame;
	TArray<INT>		ShotFrames;
	TArray<INT>		ExecFrames;
	TArray<FString>	ExecCommands;
	TArray<INT>		ReleaseKeys;
	UBOOL			RandCheck;
	UBOOL			CameraLog;
	UBOOL			RealTime;
	INT				UseFrame;
	INT				PawnTicks;
	INT				RandTickFirst, RandTickLast;
	UBOOL			PawnTerrainDone;
	FString			ProbeClass;
	INT				ProbeFirst, ProbeLast;
	TArray<INT>		ProbeOffsets;
	UBOOL			ProbeState;
	FString			TraceActor;
	INT				TraceFirst, TraceLast;
	FVector			TraceDelta;
	UBOOL			TraceHasStart;
	DWORD			TraceStart[3];

	FLaunchTestRun()
	:	Enabled(0), Frame(0), ExitFrame(0), RandCheck(0), CameraLog(0), RealTime(0), UseFrame(0), PawnTicks(0), PawnTerrainDone(0), ProbeFirst(0), ProbeLast(-1), ProbeState(0), RandTickFirst(0), RandTickLast(-1),
		TraceFirst(0), TraceLast(-1), TraceDelta(0,0,0), TraceHasStart(0)
	{}

	// -TESTTRACE: the level's line checks from an actor, through the engine's interfaces.
	void Trace( UEngine* Engine )
	{
		if( Frame<TraceFirst || Frame>TraceLast || !Engine->Client || !Engine->Client->Viewports.Num() )
			return;
		UViewport* Viewport = Engine->Client->Viewports(0);
		ULevel* Level = Viewport->Actor ? Viewport->Actor->XLevel : NULL;
		for( INT i=0; Level && i<Level->Actors.Num(); i++ )
		{
			AActor* A = Level->Actors(i);
			if( !A || appStricmp(A->GetName(),*TraceActor)!=0 )
				continue;
			FVector Start = A->Location;
			if( TraceHasStart )
				Start = FVector( *(FLOAT*)&TraceStart[0], *(FLOAT*)&TraceStart[1], *(FLOAT*)&TraceStart[2] );
			FVector End = Start + TraceDelta, Extent = A->GetCylinderExtent();
			FCheckResult Hit(1.f);
			Level->SingleLineCheck( Hit, A, End, Start, TRACE_AllBlocking, Extent );
			FCheckResult BspHit(1.f);
			UBOOL BspFree = Level->Model->LineCheck( BspHit, NULL, End, Start, Extent, 0, 0 );
			debugf( TEXT("TestRun: tick %i trace %s start %08x %08x %08x end %08x %08x %08x level time %08x loc %08x %08x %08x normal %08x %08x %08x %s bsp %i time %08x loc %08x %08x %08x"),
				Frame, A->GetName(), *(DWORD*)&Start.X, *(DWORD*)&Start.Y, *(DWORD*)&Start.Z, *(DWORD*)&End.X, *(DWORD*)&End.Y, *(DWORD*)&End.Z,
				*(DWORD*)&Hit.Time, *(DWORD*)&Hit.Location.X, *(DWORD*)&Hit.Location.Y, *(DWORD*)&Hit.Location.Z,
				*(DWORD*)&Hit.Normal.X, *(DWORD*)&Hit.Normal.Y, *(DWORD*)&Hit.Normal.Z, Hit.Actor ? Hit.Actor->GetName() : TEXT("none"),
				BspFree, *(DWORD*)&BspHit.Time, *(DWORD*)&BspHit.Location.X, *(DWORD*)&BspHit.Location.Y, *(DWORD*)&BspHit.Location.Z );
		}
	}

	// -TESTPROBE: the members of every actor of a class, by offset.
	void Probe( UEngine* Engine )
	{
		if( Frame<ProbeFirst || Frame>ProbeLast || !Engine->Client || !Engine->Client->Viewports.Num() )
			return;
		UViewport* Viewport = Engine->Client->Viewports(0);
		ULevel* Level = Viewport->Actor ? Viewport->Actor->XLevel : NULL;
		// "*Class": every object of the class, in the level or not (full names).
		UBOOL AllObjects = (*ProbeClass)[0]=='*';
		const TCHAR* ClassName = *ProbeClass + (AllObjects ? 1 : 0);
		TArray<UObject*> Objects;
		if( AllObjects )
		{
			for( TObjectIterator<UObject> It; It; ++It )
				Objects.AddItem( *It );
		}
		else for( INT i=0; Level && i<Level->Actors.Num(); i++ )
			Objects.AddItem( Level->Actors(i) );
		for( INT i=0; i<Objects.Num(); i++ )
		{
			UObject* A = Objects(i);
			UBOOL Match = 0;
			for( UClass* C = A ? A->GetClass() : NULL; C && !Match; C = C->GetSuperClass() )
				Match = appStricmp( C->GetName(), ClassName )==0;
			if( !Match )
				continue;
			// (With the object's address, so that pointers among the probed members can be followed.)
			// (At most 24 members a line: the stock Core's log lines are short.)
			FString Head = FString::Printf( TEXT("TestRun: tick %i probe %s @%08x"), Frame, AllObjects ? A->GetFullName() : A->GetName(), (DWORD)(PTRINT)A );
			FString Line = Head;
			FStateFrame* SF = A ? A->GetStateFrame() : NULL;
			if( ProbeState && SF )
				Line += FString::Printf( TEXT(" state=%s func=%s code=%i latent=%i"), SF->StateNode ? SF->StateNode->GetName() : TEXT("None"),
					SF->Node ? SF->Node->GetName() : TEXT("None"), (SF->Code && SF->Node && SF->Node->Script.Num()) ? (INT)(SF->Code - &SF->Node->Script(0)) : -1, SF->LatentAction );
			for( INT j=0; j<ProbeOffsets.Num(); j++ )
			{
				DWORD V = *(DWORD*)((BYTE*)A + ProbeOffsets(j));
				Line += FString::Printf( TEXT(" %x=%.9g/%08x"), ProbeOffsets(j), *(FLOAT*)&V, V );
				if( (j%24)==23 && j+1<ProbeOffsets.Num() )
				{
					debugf( TEXT("%s"), *Line );
					Line = Head;
				}
			}
			debugf( TEXT("%s"), *Line );
		}
	}

	// Around the engine's start (the first map's load) in a test run: XMP's UEngine::Init seeds the random numbers
	// from the clock unless the engine is benchmarking, so the launcher says it is while the engine starts. The actors
	// the first map sets up at random are then the same in every run, on the stock DLLs as on ours.
	static UBOOL StartupSeedBegin()
	{
		if( GIsBenchmarking || !ParseParam( appCmdLine(), TEXT("TESTRUN") ) )
			return 0;
		GIsBenchmarking = 1;
		return 1;
	}
	static void StartupSeedEnd( UBOOL Began )
	{
		if( Began )
			GIsBenchmarking = 0;
	}

	// After appInit.
	void Init()
	{
		Enabled = ParseParam( appCmdLine(), TEXT("TESTRUN") );
		if( !Enabled )
			return;
		Parse( appCmdLine(), TEXT("TESTEXIT="), ExitFrame );
		// (Parse stops at a comma.)
		const TCHAR* S = appStrfind( appCmdLine(), TEXT("TESTSHOTS=") );
		if( S )
		{
			S += 10;
			while( appIsDigit(*S) )
			{
				ShotFrames.AddItem( appAtoi(S) );
				while( appIsDigit(*S) )
					S++;
				if( *S==',' )
					S++;
			}
		}
		// The commands run to the end of the command line: it is the last switch. (Quotes the shell put
		// around it are skipped.)
		const TCHAR* Exec = appStrfind( appCmdLine(), TEXT("TESTEXEC=") );
		if( Exec )
		{
			Exec += 9;
			while( *Exec )
			{
				while( *Exec=='"' || *Exec=='|' || LAUNCHTEST_EXEC_SEPARATOR(*Exec) )
					Exec++;
				if( !appIsDigit(*Exec) )
					break;
				INT ExecFrame = appAtoi( Exec );
				while( *Exec && *Exec!=':' )
					Exec++;
				if( *Exec!=':' )
					break;
				Exec++;
				FString Command;
				while( *Exec && *Exec!='|' && !LAUNCHTEST_EXEC_SEPARATOR(*Exec) && *Exec!='"' )
				{
					TCHAR C[2] = { *Exec++, 0 };
					Command += C;
				}
				ExecFrames.AddItem( ExecFrame );
				new(ExecCommands) FString( Command );
			}
		}
#if !_MSC_VER || !U2_RETAIL
		FString RandTrace;
		if( Parse( appCmdLine(), TEXT("TESTRANDTRACE="), RandTrace ) )
		{
			extern CORE_API void appRandTrace( const ANSICHAR* Filename );
			appRandTrace( TCHAR_TO_ANSI(*RandTrace) );
		}
#endif
#if U2_RETAIL
		// (The retail game's Core has no GIni and GUserIni: the files are the program's name and User.)
		GConfig->Detach( *(FString(appPackage())+TEXT(".ini")) );
		GConfig->Detach( TEXT("User.ini") );
#else
		GConfig->Detach( GIni );
		GConfig->Detach( GUserIni );
#endif
		RandCheck = ParseParam( appCmdLine(), TEXT("TESTRANDCHECK") );
		CameraLog = ParseParam( appCmdLine(), TEXT("TESTCAMERA") );
		RealTime = ParseParam( appCmdLine(), TEXT("TESTREALTIME") );
		Parse( appCmdLine(), TEXT("TESTPAWN="), PawnTicks );
		const TCHAR* RT = appStrfind( appCmdLine(), TEXT("TESTRANDTICKS=") );
		if( RT )
		{
			RT += 14;
			RandTickFirst = appAtoi( RT );
			while( appIsDigit(*RT) ) RT++;
			if( *RT==':' ) RandTickLast = appAtoi( RT+1 );
		}
		const TCHAR* P = appStrfind( appCmdLine(), TEXT("TESTPROBE=") );
		if( P )
		{
			P += 10;
			while( *P && *P!=':' )
			{
				TCHAR C[2] = { *P++, 0 };
				ProbeClass += C;
			}
			if( *P==':' ) { ProbeFirst = appAtoi( ++P ); while( appIsDigit(*P) ) P++; }
			if( *P==':' ) { ProbeLast = appAtoi( ++P ); while( appIsDigit(*P) ) P++; }
			while( *P==':' || *P==',' )
			{
				P++;
				if( *P=='s' )
				{
					ProbeState = 1;
					P++;
					continue;
				}
				INT Off = 0;
				for( ; appIsDigit(*P) || (*P>='a' && *P<='f') || (*P>='A' && *P<='F'); P++ )
					Off = Off*16 + (appIsDigit(*P) ? *P-'0' : (*P|0x20)-'a'+10);
				ProbeOffsets.AddItem( Off );
			}
		}
		const TCHAR* TR = appStrfind( appCmdLine(), TEXT("TESTTRACE=") );
		if( TR )
		{
			TR += 10;
			while( *TR && *TR!=':' )
			{
				TCHAR C[2] = { *TR++, 0 };
				TraceActor += C;
			}
			if( *TR==':' ) { TraceFirst = appAtoi( ++TR ); while( appIsDigit(*TR) ) TR++; }
			if( *TR==':' ) { TraceLast = appAtoi( ++TR ); while( appIsDigit(*TR) ) TR++; }
			for( INT k=0; k<3 && (*TR==':' || *TR==','); k++ )
			{
				TraceDelta[k] = appAtof( ++TR );
				while( *TR && *TR!=',' && *TR!=':' && *TR!=' ' )
					TR++;
			}
			for( INT k=0; k<3 && (*TR==':' || *TR==','); k++ )
			{
				TR++;
				DWORD Bits = 0;
				for( ; appIsDigit(*TR) || (*TR>='a' && *TR<='f') || (*TR>='A' && *TR<='F'); TR++ )
					Bits = Bits*16 + (appIsDigit(*TR) ? *TR-'0' : (*TR|0x20)-'a'+10);
				TraceStart[k] = Bits;
				TraceHasStart = (k==2);
			}
		}
		if( RandCheck )
			debugf( TEXT("TestRun: before tick 0 rand %i"), appRand() );
		appRandInit( 0 );
		debugf( TEXT("TestRun: fixed 1/30 s ticks, exit at tick %i, %i shots"), ExitFrame, ShotFrames.Num() );
	}

	// Whether a box comes within 64 units of a point.
	static UBOOL BoxNear( const FBox& B, const FVector& V )
	{
		return B.IsValid && V.X>B.Min.X-64.f && V.X<B.Max.X+64.f && V.Y>B.Min.Y-64.f && V.Y<B.Max.Y+64.f && V.Z>B.Min.Z-64.f && V.Z<B.Max.Z+64.f;
	}

	// -TESTPAWN: the pawn's state, and once what is around it.
	void LogPawn( APawn* P )
	{
		if( !P )
		{
			debugf( TEXT("TestRun: tick %i pawn none"), Frame );
			return;
		}
		debugf( TEXT("TestRun: tick %i pawn %s loc %.4f %.4f %.4f vel %.4f %.4f %.4f phys %i base %s cyl %.2f %.2f"), Frame,
			P->GetName(), P->Location.X, P->Location.Y, P->Location.Z, P->Velocity.X, P->Velocity.Y, P->Velocity.Z,
			(INT)P->Physics, P->Base ? P->Base->GetName() : TEXT("none"), P->CollisionRadius, P->CollisionHeight );
#if U2_RETAIL
		if( PawnTerrainDone || !P->XLevel )
			return;
		PawnTerrainDone = 1;
		for( INT i=0; i<P->XLevel->Actors.Num(); i++ )
		{
			AActor* A = P->XLevel->Actors(i);
			if( A && A->IsA(AProjector::StaticClass()) && ((A->Location-P->Location).Size() < 512.f || BoxNear(((AProjector*)A)->Box, P->Location)) )
			{
				AProjector* J = (AProjector*)A;
				debugf( TEXT("TestRun: projector %s loc %.4f %.4f %.4f rot %i %i %i fov %i maxtrace %i scale %.4f collide %i %i %i box %.4f %.4f %.4f - %.4f %.4f %.4f valid %i"),
					J->GetName(), J->Location.X, J->Location.Y, J->Location.Z, J->Rotation.Pitch, J->Rotation.Yaw, J->Rotation.Roll,
					J->FOV, J->MaxTraceDistance, J->DrawScale, (INT)J->bCollideActors, (INT)J->bBlockActors, (INT)J->bBlockNonZeroExtentTraces,
					J->Box.Min.X, J->Box.Min.Y, J->Box.Min.Z, J->Box.Max.X, J->Box.Max.Y, J->Box.Max.Z, (INT)J->Box.IsValid );
				for( INT p=0; p<6; p++ )
					debugf( TEXT("TestRun: projector %s plane %i %.5f %.5f %.5f %.4f"), J->GetName(), p,
						J->FrustumPlanes[p].X, J->FrustumPlanes[p].Y, J->FrustumPlanes[p].Z, J->FrustumPlanes[p].W );
			}
			if( !A || !A->IsA(ATerrainInfo::StaticClass()) )
				continue;
			ATerrainInfo* T = (ATerrainInfo*)A;
			FVector H = P->Location.TransformPointBy( T->ToHeightmap );
			debugf( TEXT("TestRun: terrain %s loc %.4f %.4f %.4f scale %.4f %.4f %.4f inverted %i size %i %i vertices %i pawn at heightmap %.4f %.4f %.4f"),
				T->GetName(), T->Location.X, T->Location.Y, T->Location.Z, T->TerrainScale.X, T->TerrainScale.Y, T->TerrainScale.Z,
				(INT)T->Inverted, T->HeightmapX, T->HeightmapY, T->Vertices.Num(), H.X, H.Y, H.Z );
			INT X = appFloor(H.X), Y = appFloor(H.Y);
			for( INT dy=0; dy<2; dy++ )
				for( INT dx=0; dx<2; dx++ )
				{
					INT VX = X+dx, VY = Y+dy;
					if( VX<0 || VY<0 || VX>=T->HeightmapX || VY>=T->HeightmapY || VX+VY*T->HeightmapX>=T->Vertices.Num() )
						continue;
					FVector V = T->Vertices( VX + VY*T->HeightmapX );
					debugf( TEXT("TestRun: terrain %s vertex %i %i = %.4f %.4f %.4f"), T->GetName(), VX, VY, V.X, V.Y, V.Z );
				}
		}
		// What the engine's own point checks (through its interfaces) find at the pawn: the collision hash's actors,
		// EncroachingWorldGeometry, and the level and terrain alone (SinglePointCheck without actors, as FindSpot).
		// (They move the hash's collision tag: a -TESTPAWN run is for looking, not for comparing random numbers.)
		FMemMark Mark(GMem);
		for( FCheckResult* C = P->XLevel->Hash ? P->XLevel->Hash->ActorPointCheck( GMem, P->Location, P->GetCylinderExtent(), 0x9f, 0, 0 ) : NULL; C; C=C->GetNext() )
			debugf( TEXT("TestRun: hash point check: %s loc %.4f %.4f %.4f"), C->Actor ? C->Actor->GetName() : TEXT("none"), C->Location.X, C->Location.Y, C->Location.Z );
		FCheckResult Hit(1.f);
		UBOOL Enc = P->XLevel->EncroachingWorldGeometry( Hit, P->Location, P->GetCylinderExtent(), 0, P->Level );
		debugf( TEXT("TestRun: encroaching world: %i %s"), Enc, Enc && Hit.Actor ? Hit.Actor->GetName() : TEXT("none") );
		FCheckResult WorldHit(1.f);
		UBOOL Free = P->XLevel->SinglePointCheck( WorldHit, P->Location, P->GetCylinderExtent(), 0, P->Level, 0 );
		debugf( TEXT("TestRun: level and terrain point check: %s %s"), Free ? TEXT("free") : TEXT("hit"), !Free && WorldHit.Actor ? WorldHit.Actor->GetName() : TEXT("") );
		Mark.Pop();
#endif
	}

	// The tick's length: the fixed step of a test run, else the measured one.
	FLOAT DeltaTime( FLOAT Measured )
	{
		return Enabled ? 1.f/30.f : Measured;
	}

	// Before the engine's tick (-TESTPAWN: the pawn as the map load left it, logged as tick 0).
	void PreTick( UEngine* Engine )
	{
		if( !Enabled || Frame )
			return;
		UViewport* Viewport = (Engine->Client && Engine->Client->Viewports.Num()) ? Engine->Client->Viewports(0) : NULL;
		if( PawnTicks && Viewport && Viewport->Actor )
			LogPawn( FindPawn(Viewport) );
		Probe( Engine );
		Trace( Engine );
	}

	// The player's pawn (in a cinematic the player's controller has none: then a pawn of a class named *Player*).
	APawn* FindPawn( UViewport* Viewport )
	{
		APawn* P = Viewport->Actor->Pawn;
		for( INT i=0; !P && Viewport->Actor->XLevel && i<Viewport->Actor->XLevel->Actors.Num(); i++ )
		{
			AActor* A = Viewport->Actor->XLevel->Actors(i);
			if( A && A->IsA(APawn::StaticClass()) && appStrstr(A->GetClass()->GetName(),TEXT("Player")) )
				P = (APawn*)A;
		}
		return P;
	}

	// KEYDOWN and KEYUP: Windows' viewport releases, at each input update, every key the system's keyboard state has
	// up (WinViewport.cpp, UpdateInput), so there a held key is down in that state too.
	static void SetKeyHeld( INT Key, UBOOL Held )
	{
#if _MSC_VER
		BYTE State[256];
		if( Key>0 && Key<256 && GetKeyboardState( State ) )
		{
			State[Key] = Held ? 0x80 : 0;
			SetKeyboardState( State );
		}
#endif
	}

	// "DUMP <Class>": every property of the nearest actor of that class (or of the object of that path), one log line
	// each, as the console's get prints a class default.
	void Dump( APlayerController* PC, const TCHAR* ClassName )
	{
		UClass* Class = FindObject<UClass>( ANY_PACKAGE, ClassName );
		FVector From = PC->Pawn ? PC->Pawn->Location : PC->Location;
		UObject* Target = NULL;
		for( INT i=0; Class && PC->XLevel && i<PC->XLevel->Actors.Num(); i++ )
		{
			AActor* A = PC->XLevel->Actors(i);
			if( A && !A->bDeleteMe && A->IsA(Class) && (!Target || (A->Location-From).SizeSquared() < (((AActor*)Target)->Location-From).SizeSquared()) )
				Target = A;
		}
		if( !Class )
			Target = FindObject<UObject>( ANY_PACKAGE, ClassName );
		debugf( TEXT("TestRun: tick %i dump %s"), Frame, Target ? Target->GetFullName() : TEXT("none") );
		if( !Target )
			return;
		TCHAR* Value = new TCHAR[65536];
		for( TFieldIterator<UProperty> It(Target->GetClass()); It; ++It )
			for( INT Index=0; Index<It->ArrayDim; Index++ )
			{
				Value[0] = 0;
				It->ExportText( Index, Value, (BYTE*)Target, (BYTE*)Target, PPF_Localized );
				debugf( TEXT("TestRun: dump %s %s(%i)=%s"), It->GetOwnerClass()->GetName(), It->GetName(), Index, Value );
			}
		delete[] Value;
	}

	// "USE <Class>": what PlayerController.TargetUse does with the actor the player looks at (the pawn's NotifyUse,
	// then the actor's OnUse), with the nearest actor of that class.
	void Use( APlayerController* PC, const TCHAR* ClassName )
	{
		UClass* Class = FindObject<UClass>( ANY_PACKAGE, ClassName );
		FVector From = PC->Pawn ? PC->Pawn->Location : PC->Location;
		AActor* Target = NULL;
		for( INT i=0; Class && PC->XLevel && i<PC->XLevel->Actors.Num(); i++ )
		{
			AActor* A = PC->XLevel->Actors(i);
			if( A && !A->bDeleteMe && A->IsA(Class) && (!Target || (A->Location-From).SizeSquared() < (Target->Location-From).SizeSquared()) )
				Target = A;
		}
		debugf( TEXT("TestRun: tick %i use %s"), Frame, Target ? Target->GetName() : TEXT("none") );
		if( !Target )
			return;
		// A network client: the server uses what it sees the player look at, so the player turns to the actor and,
		// once the server has had the turn, uses as the console does.
		if( PC->Role < ROLE_Authority )
		{
			FVector Eye = PC->Pawn ? PC->Pawn->Location + FVector(0,0,PC->Pawn->BaseEyeHeight) : PC->Location;
			PC->Rotation = (Target->Location - Eye).Rotation();
			UseFrame = Frame + 3;
			return;
		}
		FName NotifyUse( TEXT("NotifyUse"), FNAME_Find ), OnUse( TEXT("OnUse"), FNAME_Find );
		UFunction* Notify = PC->Pawn && NotifyUse!=NAME_None ? PC->Pawn->FindFunction( NotifyUse ) : NULL;
		if( Notify )
			PC->Pawn->ProcessEvent( Notify, &Target );
		UFunction* Used = OnUse!=NAME_None ? Target->FindFunction( OnUse ) : NULL;
		if( Used )
			Target->ProcessEvent( Used, &PC );
	}

	// After the engine's tick.
	void Tick( UEngine* Engine )
	{
		if( !Enabled )
			return;
		Frame++;
#if (defined(__clang__) || defined(__GNUC__)) && (defined(__i386__) || defined(__x86_64__))
		if( Frame==1 && ProbeOffsets.Num() )
		{
			// The x87 control word the engine ticks with (precision bits 8-9: 0 = 24 bit, 2 = 53, 3 = 64).
			_WORD CW = 0;
			__asm__ volatile( "fnstcw %0" : "=m"(CW) );
			debugf( TEXT("TestRun: x87 control word %04x"), CW );
		}
#endif
		if( Frame<=ExitFrame && ((Frame%10)==0 || (!RandCheck && Frame>=RandTickFirst && Frame<=RandTickLast)) )
		{
			if( RandCheck )
			{
				debugf( TEXT("TestRun: tick %i rand %i"), Frame, appRand() );
				appRandInit( Frame );
			}
			else
				debugf( TEXT("TestRun: tick %i rand state %i"), Frame, LAUNCHTEST_RANDSTATE );
		}
		Probe( Engine );
		Trace( Engine );
		UViewport* Viewport = (Engine->Client && Engine->Client->Viewports.Num()) ? Engine->Client->Viewports(0) : NULL;
		if( Frame<=PawnTicks && Viewport && Viewport->Actor )
			LogPawn( FindPawn(Viewport) );
		for( INT i=0; i<ReleaseKeys.Num() && Viewport; i++ )
			Engine->InputEvent( Viewport, (EInputKey)ReleaseKeys(i), IST_Release );
		ReleaseKeys.Empty();
		if( UseFrame && Frame>=UseFrame && Viewport )
		{
			UseFrame = 0;
			Viewport->Exec( TEXT("use"), *GLog );
		}
		for( INT i=0; i<ExecFrames.Num(); i++ )
		{
			if( ExecFrames(i)!=Frame || !Viewport )
				continue;
			debugf( TEXT("TestRun: tick %i exec '%s'"), Frame, *ExecCommands(i) );
			const TCHAR* Cmd = *ExecCommands(i);
			if( ParseCommand( &Cmd, TEXT("KEY") ) )
			{
				INT Key = appAtoi( Cmd );
				Engine->InputEvent( Viewport, (EInputKey)Key, IST_Press );
				ReleaseKeys.AddItem( Key );
			}
			else if( ParseCommand( &Cmd, TEXT("KEYDOWN") ) )
			{
				SetKeyHeld( appAtoi( Cmd ), 1 );
				Engine->InputEvent( Viewport, (EInputKey)appAtoi( Cmd ), IST_Press );
			}
			else if( ParseCommand( &Cmd, TEXT("KEYUP") ) )
			{
				SetKeyHeld( appAtoi( Cmd ), 0 );
				Engine->InputEvent( Viewport, (EInputKey)appAtoi( Cmd ), IST_Release );
			}
			else if( ParseCommand( &Cmd, TEXT("AXIS") ) )
			{
				FString Key;
				ParseToken( Cmd, Key, 0 );
				Engine->InputEvent( Viewport, (EInputKey)appAtoi( *Key ), IST_Axis, appAtof( Cmd ) );
			}
			else if( ParseCommand( &Cmd, TEXT("DUMP") ) && *Cmd )
				Dump( Viewport->Actor, Cmd );
			else if( ParseCommand( &Cmd, TEXT("USE") ) && *Cmd )
				Use( Viewport->Actor, Cmd );
			else
				Viewport->Exec( *ExecCommands(i), *GLog );
		}
		if( ShotFrames.FindItemIndex(Frame)!=INDEX_NONE && Viewport )
		{
			debugf( TEXT("TestRun: tick %i shot"), Frame );
			if( CameraLog && Viewport->Actor )
			{
				// The camera the shot shows (as the frame's draw asks the controller), and the viewport's frames.
				APlayerController* PC = Viewport->Actor;
				AActor* ViewActor = PC;
				FVector CameraLocation = PC->Location;
				FRotator CameraRotation = PC->Rotation;
				PC->eventPlayerCalcView( ViewActor, CameraLocation, CameraRotation );
				debugf( TEXT("TestRun: tick %i camera %.4f %.4f %.4f rot %i %i %i fov %.4f view %s frames %i size %ix%i"), Frame,
					CameraLocation.X, CameraLocation.Y, CameraLocation.Z, CameraRotation.Pitch, CameraRotation.Yaw, CameraRotation.Roll,
					PC->FovAngle, ViewActor ? ViewActor->GetName() : TEXT("none"), Viewport->FrameCount, Viewport->SizeX, Viewport->SizeY );
			}
			Viewport->Exec( TEXT("shot"), *GLog );
		}
		if( ExitFrame && Frame>=ExitFrame && !GIsRequestingExit )
		{
			debugf( TEXT("TestRun: tick %i exit rand[%i]"), Frame, appRand() );
			appRequestExit( 0 );
		}
	}
};

#endif
