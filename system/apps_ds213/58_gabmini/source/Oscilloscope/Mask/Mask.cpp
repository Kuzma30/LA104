#include "Mask.h"
#include "../../../../common/system.h"
#include <Oscilloscope/Controls/GraphBase.h>

namespace Mask
{
	__attribute__((section(".bss_hi"), aligned(4))) static uint8_t s_arrLow[Columns];
	__attribute__((section(".bss_hi"), aligned(4))) static uint8_t s_arrHigh[Columns];
	static int s_nCols = 0;              // 0: no envelope
	static bool s_bCollect = false;
	static uint32_t s_nPassed = 0, s_nFailed = 0;
	static int s_nLastFail = -1;

	bool Valid() { return s_nCols > 0; }
	int Cols() { return s_nCols; }
	bool Collecting() { return s_bCollect; }
	uint32_t Passed() { return s_nPassed; }
	uint32_t Failed() { return s_nFailed; }
	int LastFailX() { return s_nLastFail; }
	void ResetStats() { s_nPassed = s_nFailed = 0; s_nLastFail = -1; }
	void Clear() { s_nCols = 0; s_bCollect = false; ResetStats(); }

	void Envelope( int x, int& nLow, int& nHigh )
	{
		nLow = s_arrLow[x];
		nHigh = s_arrHigh[x];
	}

	// the calibrated value of the source at column x (false: no sample)
	static bool Value( CSettings::Calibrator::FastCalc& fast, int x, int& v )
	{
		uint32_t s = Sampler::GetAt( Settings.Time.Shift + x );
		if ( s == BIOS::ADC::NoData || Settings.Time.Shift + x >= Sampler::GetValid() )
			return false;
		int nRaw = Settings.Extra.nMaskSrc ? ( s >> 8 ) & 0xff : s & 0xff;
		v = Settings.Extra.nMaskSrc ? Settings.CH2Calib.Correct( fast, nRaw ) : Settings.CH1Calib.Correct( fast, nRaw );
		if ( v < 0 ) v = 0;
		if ( v > 255 ) v = 255;
		return true;
	}

	static void Prepare( CSettings::Calibrator::FastCalc& fast )
	{
		if ( Settings.Extra.nMaskSrc )
			Settings.CH2Calib.Prepare( &Settings.CH2, fast );
		else
			Settings.CH1Calib.Prepare( &Settings.CH1, fast );
	}

	void Reset()
	{
		CSettings::Calibrator::FastCalc fast;
		Prepare( fast );
		int nCols = CWndGraph::Columns();
		if ( nCols > Columns ) nCols = Columns;
		int nLast = -1;
		for ( int x = 0; x < nCols; x++ )
		{
			int v;
			if ( !Value( fast, x, v ) )
				v = nLast >= 0 ? nLast : 128;
			nLast = v;
			s_arrLow[x] = s_arrHigh[x] = (uint8_t)v;
		}
		s_nCols = nCols;
		ResetStats();
	}

	void Expand( int d )
	{
		for ( int x = 0; x < s_nCols; x++ )
		{
			int l = s_arrLow[x] - d, h = s_arrHigh[x] + d;
			if ( l > h ) l = h = ( l + h ) / 2;     // narrower: not below a line
			s_arrLow[x] = (uint8_t)( l < 0 ? 0 : l > 255 ? 255 : l );
			s_arrHigh[x] = (uint8_t)( h < 0 ? 0 : h > 255 ? 255 : h );
		}
	}

	// +1: each column takes the widest of itself and its neighbours (the
	// signal may move by one sample), -1: the narrowest (erode)
	void Blur( int d )
	{
		if ( !s_nCols )
			return;
		uint8_t nPrevL = s_arrLow[0], nPrevH = s_arrHigh[0];
		for ( int x = 0; x < s_nCols; x++ )
		{
			uint8_t l = s_arrLow[x], h = s_arrHigh[x];
			uint8_t nl = x + 1 < s_nCols ? s_arrLow[x + 1] : l;
			uint8_t nh = x + 1 < s_nCols ? s_arrHigh[x + 1] : h;
			int L, H;
			if ( d > 0 )
			{
				L = min( l, min( nPrevL, nl ) );
				H = max( h, max( nPrevH, nh ) );
			} else
			{
				L = max( l, max( nPrevL, nl ) );
				H = min( h, min( nPrevH, nh ) );
				if ( L > H ) L = H = ( l + h ) / 2;
			}
			nPrevL = l; nPrevH = h;
			s_arrLow[x] = (uint8_t)L;
			s_arrHigh[x] = (uint8_t)H;
		}
	}

	void SetCollect( bool b )
	{
		s_bCollect = b;
		if ( b && !s_nCols )
			Reset();
	}

	bool OnCapture()
	{
		if ( !s_nCols || s_nCols != (int)CWndGraph::Columns() )   // not in the full screen
			return false;
		CSettings::Calibrator::FastCalc fast;
		Prepare( fast );
		int nFail = -1, nAny = 0;
		for ( int x = 0; x < s_nCols; x++ )
		{
			int v;
			if ( !Value( fast, x, v ) )
				continue;
			nAny++;
			if ( s_bCollect )
			{
				if ( v < s_arrLow[x] ) s_arrLow[x] = (uint8_t)v;
				if ( v > s_arrHigh[x] ) s_arrHigh[x] = (uint8_t)v;
			} else
			if ( nFail < 0 && ( v < s_arrLow[x] || v > s_arrHigh[x] ) )
				nFail = x;
		}
		if ( s_bCollect || !nAny )
			return false;
		if ( nFail < 0 )
		{
			s_nPassed++;
			return false;
		}
		s_nFailed++;
		s_nLastFail = nFail;
		int a = Settings.Extra.nMaskAction;
		if ( a == Beep || a == BeepStop )
			System::Beep( 50 );
		if ( a == BeepStop || a == Stop )
			Settings.Trig.State = CSettings::Trigger::_Stop;
		return true;
	}
}
