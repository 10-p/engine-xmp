/*=============================================================================
	AStatLog.cpp: Unreal Tournament stat logging.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney

	(retail: the stock Engine.dll still has every native of StatLog and StatLogFile; each function below is
	written from the stock code, its address in a comment. The natives are registered by the class header,
	Inc/Retail/EngineClasses.h, expanded in UnEngine.cpp.)
=============================================================================*/

#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Stat Log Implementation.
-----------------------------------------------------------------------------*/

// (Both are native classes of the retail Engine.u: the stock DLL exports their PrivateStaticClass.
// XMP's Engine had neither, so nothing registered them.)
#if U2_RETAIL
IMPLEMENT_CLASS(AStatLog);
IMPLEMENT_CLASS(AStatLogFile);

// (stock 0x1031ce90)
void AStatLog::execExecuteLocalLogBatcher( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execExecuteLocalLogBatcher);
	P_FINISH;

	appCreateProc( *LocalBatcherURL, *eventGetLocalLogFileName() );

	unguardexec;
}

// (stock 0x1031cfb0)
void AStatLog::execExecuteSilentLogBatcher( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execExecuteSilentLogBatcher);
	P_FINISH;

	FString ProcArgs = FString::Printf( TEXT("-b false %s"), *eventGetLocalLogFileName() );
	appCreateProc( *LocalBatcherURL, *ProcArgs );

	unguardexec;
}

// (stock 0x103167e0)
void AStatLog::execBatchLocal( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execBatchLocal);
	P_FINISH;

	appCreateProc( *(((AStatLog*)GetClass()->GetDefaultObject())->LocalBatcherURL), *(((AStatLog*)GetClass()->GetDefaultObject())->LocalLogDir) );

	unguardexec;
}

// (stock 0x10316910)
void AStatLog::execBrowseRelativeLocalURL( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execBrowseRelativeLocalURL);
	P_GET_STR(URL);
	P_FINISH;

	appLaunchURL( *(GFileManager->GetDefaultDirectory() * URL) );

	unguardexec;
}

// (stock 0x1031d100: no bExternalBatcher test; a return code of 0 counts as a failure, and the message says "0")
void AStatLog::execExecuteWorldLogBatcher( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execExecuteWorldLogBatcher);
	P_FINISH;
	check(Level->Game);

	debugf( TEXT("ngWorldStats: ExecuteWorldLogBatcher") );
	static void* LogBatcherHandle = NULL;
	if( LogBatcherHandle )
	{
		INT ReturnCode = 0;
		if( !appGetProcReturnCode( LogBatcherHandle, &ReturnCode ) )
		{
			debugf( TEXT("ngWorldStats: Old batcher was still running or handle was invalid.") );
			// If the batcher was still running, just launch a new copy which will clobber the old one.
		}
		else
		{
			if( ReturnCode > 0 )
				bWorldBatcherError = 0;
			else
			{
				debugf( TEXT("ngWorldStats: Previous batcher failed with return code 0.") );
				bWorldBatcherError = 1;
			}
		}
	}
	LogBatcherHandle = appCreateProc( *WorldBatcherURL, *WorldBatcherParams );
	if( !LogBatcherHandle )
	{
		debugf( TEXT("ngWorldStats: Failed to launch batcher.") );
		bWorldBatcherError = 1;
	}
	debugf( TEXT("bWorldBatchError is %d"), bWorldBatcherError );
	Cast<AStatLog>(AStatLog::StaticClass()->GetDefaultObject())->bWorldBatcherError = bWorldBatcherError;
	SaveConfig();

	unguardexec;
}

// (stock 0x10328c90)
void AStatLog::execInitialCheck( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execInitialCheck);
	P_GET_OBJECT(AGameInfo, Game);
	P_FINISH;

	// Log the class in C++ to avoid trickery.
	eventLogGameSpecial(TEXT("GameClass"), Game->GetClass()->GetFullName());

	// Log all the loaded code packages and their checksums.
	TArray<UPackage*> Packages;
	for( TObjectIterator<UClass> It; It; ++It )
		Packages.AddUniqueItem(CastChecked<UPackage>((*It)->GetOuter()));
	for (INT i=0; i<Packages.Num(); i++)
	{
		// Get checksum values.
		FString FileName = FString::Printf( TEXT("%s.u"), Packages(i)->GetFullName() );
		INT Space = FileName.InStr(TEXT(" "));
		FileName = FileName.Right( FileName.Len() - (Space+1) );
		INT FileSize = GFileManager->FileSize( *FileName );

		// Promote lowercase character values (a cool way of saying CAPITALIZE)
		FString CapsName;
		INT j;
		for (j=0; j<FileName.Len(); j++)
		{
			TCHAR c = (*FileName)[j];
			if ((c >= 'a') && (c <= 'z'))
				c = c + ('A' - 'a');
			CapsName += FString::Printf( TEXT("%c"), c );
		}

		// Checksum the .u files.
		FString CheckString = CapsName + FString::Printf( TEXT("%i"), FileSize );
		if (FileSize != -1)
		{
			FMD5Context PContext;
			appMD5Init( &PContext );
			appMD5Update( &PContext, (BYTE*) *CheckString, CheckString.Len() * sizeof(TCHAR) );
			BYTE Digest[16];
			appMD5Final( Digest, &PContext );
			FString Checksum;
			for (INT k=0; k<16; k++)
				Checksum += FString::Printf(TEXT("%02x"), Digest[k]);
			eventLogGameSpecial2(TEXT("CodePackageChecksum"), *FileName, *Checksum);
		}

		// Get checksum values.
		FileName = FString::Printf( TEXT("%s%s"), Packages(i)->GetFullName(), DLLEXT );
		Space = FileName.InStr(TEXT(" "));
		FileName = FileName.Right( FileName.Len() - (Space+1) );
		FileSize = GFileManager->FileSize( *FileName );

		// Capitalize. (As in the stock code, onto the name of the .u file.)
		for (j=0; j<FileName.Len(); j++)
		{
			TCHAR c = (*FileName)[j];
			if ((c >= 'a') && (c <= 'z'))
				c = c + ('A' - 'a');
			CapsName += FString::Printf( TEXT("%c"), c );
		}

		// Checksum the .dll files.
		CheckString = CapsName + FString::Printf( TEXT("%i"), FileSize );
		if (FileSize != -1)
		{
			FMD5Context PContext;
			appMD5Init( &PContext );
			appMD5Update( &PContext, (BYTE*) *CheckString, CheckString.Len() * sizeof(TCHAR) );
			BYTE Digest[16];
			appMD5Final( Digest, &PContext );
			FString Checksum;
			for (INT k=0; k<16; k++)
				Checksum += FString::Printf(TEXT("%02x"), Digest[k]);
			eventLogGameSpecial2(TEXT("CodePackageChecksum"), *FileName, *Checksum);
		}
	}

	unguardexec;
}

// (stock 0x1031d350; its guard names execInitialCheck, as in Epic's code)
void AStatLog::execLogMutator( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execInitialCheck);
	P_GET_OBJECT(AMutator, M);
	P_FINISH;

	eventLogGameSpecial(TEXT("GameMutator"), M->GetClass()->GetFullName());

	unguardexec;
}

// (stock 0x10316aa0)
void AStatLog::execGetGMTRef( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execGetGMTRef);
	P_FINISH;

	*(FString*)Result = appGetGMTRef();

	unguardexec;
}

// (stock 0x10316bb0)
void AStatLog::execGetMapFileName( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execGetMapFileName);
	P_FINISH;

	*(FString*)Result = XLevel->URL.Map;

	unguardexec;
}

// (stock 0x10316cb0: a static function of a PlayerController)
void AStatLog::execGetPlayerChecksum( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execGetPlayerChecksum);
	P_GET_OBJECT(APlayerController, P);
	P_GET_STR_REF(Checksum);
	P_FINISH;

	if( P->ngWorldSecret.Len() == 0 )
		*Checksum = FString::Printf( TEXT("NoChecksum") );
	else
	{
		FMD5Context PContext;
		appMD5Init( &PContext );
		appMD5Update( &PContext, (BYTE*)*(P->PlayerReplicationInfo->PlayerName), P->PlayerReplicationInfo->PlayerName.Len()*sizeof(TCHAR) );
		appMD5Update( &PContext, (BYTE*)*(P->ngWorldSecret), P->ngWorldSecret.Len()*sizeof(TCHAR) );
		BYTE Digest[16];
		appMD5Final( Digest, &PContext );
		*Checksum = FString::Printf( TEXT("") );
		for (INT i=0; i<16; i++)
			*Checksum += FString::Printf(TEXT("%02x"), Digest[i]);
	}

	unguardexec;
}

// (stock 0x10316fa0)
void AStatLogFile::execOpenLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execOpenLog);
	P_FINISH;

	GFileManager->MakeDirectory( TEXT("..") PATH_SEPARATOR TEXT("Logs") );
	LogAr = (PTRINT) GFileManager->CreateFileWriter( *StatLogFile, FILEWRITE_EvenIfReadOnly );
	if( bWorld )
	{
		Context = (PTRINT) new FMD5Context;
		appMD5Init((FMD5Context*)(PTRINT) Context);
	}

	unguardexec;
}

// (stock 0x103170f0)
void AStatLogFile::execCloseLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execCloseLog);
	P_FINISH;

	if( Context )
		delete (FMD5Context*)(PTRINT)Context;
	Context = 0;

	if( LogAr )
		delete (FArchive*)(PTRINT)LogAr;
	LogAr = 0;

	GFileManager->Move( *StatLogFinal, *StatLogFile, 1, 1, 1 );

	unguardexec;
}

// (stock 0x10317240)
void AStatLogFile::execWatermark( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execWatermark);
	P_GET_STR(EventString);
	P_FINISH;

	// Update the context...
	EventString += TEXT("\r\n");
	appMD5Update( (FMD5Context*)(PTRINT) Context, (BYTE*)*EventString, EventString.Len()*sizeof(TCHAR) );

	unguardexec;
}

// (stock 0x103173b0)
void AStatLogFile::execGetChecksum( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execGetChecksum);
	P_GET_STR_REF(Checksum);
	P_FINISH;

	BYTE Secret[16];	// Must be bytes.  Used by MD5.
	Secret[0] = 'M';
	Secret[5] = 'p';
	Secret[2] = 'y';
	Secret[3] = 'f';
	Secret[1] = '4';
	Secret[11] = 'd';
	Secret[7] = '9';
	Secret[4] = 'G';
	Secret[12] = 'D';
	Secret[6] = '6';
	Secret[9] = 'e';
	Secret[10] = 'J';
	Secret[14] = '1';
	Secret[15] = 'q';
	Secret[8] = 'k';
	Secret[13] = 'V';

	BYTE Digest[16];

	appMD5Update( (FMD5Context*)(PTRINT) Context, Secret, 16 );
	appMD5Final( Digest, (FMD5Context*)(PTRINT) Context ); // Outputs a 16 byte digest.

	// Copy each byte into a string of arbitrary character size. (UNICODE safe.)
	for( INT i=0; i<16; i++ )
		*Checksum += FString::Printf(TEXT("%02x"), Digest[i]);

	unguardexec;
}

// (stock 0x103175d0)
void AStatLogFile::execFileFlush( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execFileFlush);
	P_FINISH;

	if( LogAr )
		((FArchive*)(PTRINT)LogAr)->Flush();

	unguardexec;
}

// (stock 0x103176d0)
void AStatLogFile::execFileLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execFileLog);
	P_GET_STR(EventString);
	P_FINISH;

	FString LogString = EventString + TEXT("\r\n");
	if( bWorld )
	{
		FString EncodedString;
		for( INT i=0; i<LogString.Len(); i++ )
		{
			TCHAR c = 0;
			BYTE* a = (BYTE*) &(*LogString)[i];
			BYTE* b = (BYTE*) &c;
			for( INT j=0; j<sizeof(TCHAR); j++ )
				b[j] = a[j] ^ 0xa7;
			EncodedString += FString::Printf(TEXT("%c"), c);
		}
		if ( LogAr )
			((FArchive*)(PTRINT)LogAr)->Serialize( const_cast<TCHAR*>(*EncodedString), EncodedString.Len()*sizeof(TCHAR) );
	}
	else
	{
		if( LogAr )
			((FArchive*)(PTRINT)LogAr)->Serialize( const_cast<TCHAR*>(*LogString), LogString.Len()*sizeof(TCHAR) );
	}

	unguardexec;
}
#endif

/*-----------------------------------------------------------------------------
	The end.
-----------------------------------------------------------------------------*/
