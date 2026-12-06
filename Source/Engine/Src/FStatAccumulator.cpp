/*=============================================================================
 FStatAccumulator.cpp

 Helper class for accumulating stats so we can track the running average, min
 and max for stats. (As in the stock retail Engine.dll, 0x10350830 to
 0x10350960: the plain readers do not test for an empty accumulator, the
 "Safe" ones do.)
=============================================================================*/

#include "EnginePrivate.h"
#include "FStatAccumulator.h"

FStatAccumulator::FStatAccumulator()
{
#if U2_RETAIL
	MinStat = FLT_MAX;
	MaxStat = FLT_MIN;
	Total = 0.0;
	NumStats = 0;
#else
	ClearStats();
#endif
}

FStatAccumulator::~FStatAccumulator()
{
}

FLOAT FStatAccumulator::AddStat( FLOAT Val )
{
#if U2_RETAIL
	FLOAT NewTotal = (FLOAT)Total + Val;	// (the stock code adds as floats)
#else
	Total += Val; 
#endif
	NumStats++;
#if U2_RETAIL
	Total = NewTotal;
#endif

	if( Val > MaxStat )
		MaxStat = Val;
	if( Val < MinStat )
		MinStat = Val;

#if U2_RETAIL
	return NewTotal / (FLOAT)NumStats;
#else
	return (FLOAT)(Total/NumStats);
#endif
}

FLOAT FStatAccumulator::GetStatsAvg() const
{
#if U2_RETAIL
	return (FLOAT)Total / (FLOAT)NumStats;
#else
	if( NumStats == 0 )
		return 0.0f;
	else
		return Total/NumStats; 
#endif
}

#if U2_RETAIL
FLOAT FStatAccumulator::GetStatsAvgSafe() const
#else
FLOAT FStatAccumulator::GetStatsMin() const 		
#endif
{
	if( NumStats == 0 )
		return 0.0f;
#if U2_RETAIL
	return (FLOAT)Total / (FLOAT)NumStats;
}

FLOAT FStatAccumulator::GetStatsMin() const
{
	return MinStat;
}

FLOAT FStatAccumulator::GetStatsMinSafe() const
{
	if( NumStats == 0 )
		return 0.0f;
#else
	else
#endif
	return MinStat;
}

FLOAT FStatAccumulator::GetStatsMax() const
{
#if U2_RETAIL
	return MaxStat;
}

FLOAT FStatAccumulator::GetStatsMaxSafe() const
{
#endif
	if( NumStats == 0 )
		return 0.0f;
#if !U2_RETAIL
	else
#endif
	return MaxStat;
}

void FStatAccumulator::ClearStats()
{
	MinStat = FLT_MAX;
	MaxStat = FLT_MIN;
	Total = 0.0;
	NumStats = 0;
}

// end of FStatAccumulator.cpp
