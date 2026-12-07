/*=============================================================================
	EngineStructs.h: Engine's script structs that the generated EngineClasses.h
	leaves out, declared as Engine exports them (Engine.Info's server state
	reports, Engine.Actor's Face).
=============================================================================*/

// Laid out as the generated headers lay out theirs.
#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,4)
#endif

struct ENGINE_API FKeyValuePair
{
    FString Key;
    FString Value;
    friend ENGINE_API FArchive& operator<<(FArchive& Ar,FKeyValuePair& MyKeyValuePair)
    {
        return Ar << MyKeyValuePair.Key << MyKeyValuePair.Value;
    }
};

struct ENGINE_API FPlayerResponseLine
{
    INT PlayerNum;
    INT PlayerID;
    FString PlayerName;
    INT Ping;
    INT Score;
    INT StatsID;
    TArray<FKeyValuePair> PlayerInfo;
    friend ENGINE_API FArchive& operator<<(FArchive& Ar,FPlayerResponseLine& MyPlayerResponseLine)
    {
        return Ar << MyPlayerResponseLine.PlayerNum << MyPlayerResponseLine.PlayerID << MyPlayerResponseLine.PlayerName << MyPlayerResponseLine.Ping << MyPlayerResponseLine.Score << MyPlayerResponseLine.StatsID << MyPlayerResponseLine.PlayerInfo;
    }
};

struct ENGINE_API FServerResponseLine
{
    INT ServerID;
    FString IP;
    INT Port;
    INT QueryPort;
    FString ServerName;
    FString MapName;
    FString GameType;
    INT CurrentPlayers;
    INT MaxPlayers;
    INT Ping;
    TArray<FKeyValuePair> ServerInfo;
    TArray<FPlayerResponseLine> PlayerInfo;
    friend ENGINE_API FArchive& operator<<(FArchive& Ar,FServerResponseLine& MyServerResponseLine)
    {
        return Ar << MyServerResponseLine.ServerID << MyServerResponseLine.IP << MyServerResponseLine.Port << MyServerResponseLine.QueryPort << MyServerResponseLine.ServerName << MyServerResponseLine.MapName << MyServerResponseLine.GameType << MyServerResponseLine.CurrentPlayers << MyServerResponseLine.MaxPlayers << MyServerResponseLine.Ping << MyServerResponseLine.ServerInfo << MyServerResponseLine.PlayerInfo;
    }
};

struct ENGINE_API FFace
{
    TArrayNoInit<FVector> Points;
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

// Script structs the generated header defines without ENGINE_API while Engine exports their constructors and
// assignment: declared with it here, ahead of their definitions.
struct ENGINE_API FSquibInfo;
struct ENGINE_API FTAmmoFlags;
struct ENGINE_API FUIComponentInfo;
struct ENGINE_API FTerrainMaterialLayer;
struct ENGINE_API FMaterialSequenceItem;

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
