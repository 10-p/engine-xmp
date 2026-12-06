/*=============================================================================
 FStatAccumulator.h

 See FStatAccumulator.cpp. (The retail Unreal II class: 20 bytes, with the
 "Safe" readers the stock Engine.dll exports.)
=============================================================================*/

#ifndef _INC_FStatAccumulator
#define _INC_FStatAccumulator

class ENGINE_API FStatAccumulator
{
private:
	DOUBLE  Total;							// grand total since we started collecting stats
	DWORD	NumStats;						// grand total number of stats collected
	FLOAT 	MinStat;						// minimum since stats were cleared
	FLOAT 	MaxStat;						// maximum since stats were cleared

public:
	FStatAccumulator();
	~FStatAccumulator();

	// accept new stat and return current running average
	FLOAT AddStat( FLOAT Val );		// add a stat and return the current average
	FLOAT GetStatsAvg() const;		// returns current average (no stats: a division by zero, as in the stock code)
	FLOAT GetStatsMin() const;		// returns current min
	FLOAT GetStatsMax() const; 		// returns current max
#if U2_RETAIL
	FLOAT GetStatsAvgSafe() const;	// returns current average or 0.0 if NumStats is 0
	FLOAT GetStatsMinSafe() const;	// returns current min or 0.0 if NumStats is 0
	FLOAT GetStatsMaxSafe() const;	// returns current max or 0.0 if NumStats is 0
#endif
	void  ClearStats();				// clear min, max, total, num
};

#endif //_INC_FStatAccumulator_
// end of FStatAccumulator.h
