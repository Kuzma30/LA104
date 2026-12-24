#include <library.h>
#include "Sampler.h"
#include <Settings.h>
#include "../Oscilloscope/Core/FpgaBus.h"

namespace Sampler
{
	// DS203: in the RAM above the OS (app_ds203.lds, .bss_hi), 12 KB less in
	// the region of the application
#if defined(DS203)
	__attribute__((section(".bss_hi")))
#endif
	__attribute__((aligned(4))) static uint8_t memory[Samples * BytesPerSample];
	static int nValid = 0;
	static uint32_t nSequence = 0;
	static int nLength = Samples;
	// a screen buffer is captured a little longer: AlignTrigger moves the
	// samples to the left, the end of the screen stays filled
	enum { AlignMargin = 48 };
	static int nValidAll = 0;       // samples read by the last Copy (with the margin)
	static int nCapRes = -1;        // time base of the samples (-1: not known)
	static bool bPeakMode = false;  // the next capture is peak detection
	static bool bCapPeak = false;   // the stored samples are peak pairs
	static inline int _Limit() { return bPeakMode ? (int)PeakSamples : (int)Samples; }
	static inline int _CaptureLen() { return nLength + AlignMargin < _Limit() ? nLength + AlignMargin : _Limit(); }
	// V/div and position of CH1 / CH2 when the samples were taken
	static int arrCapVRes[2] = { -1, -1 }, arrCapPos[2] = { 0, 0 };

	// the sample memory as scratch before the first capture (translation)
	uint8_t* Scratch(int& size)
	{
		size = sizeof(memory);
		return memory;
	}

	static inline void _Captured()
	{
		bCapPeak = bPeakMode;
		nCapRes = (int)Settings.Time.Resolution;
		arrCapVRes[0] = (int)Settings.CH1.Resolution; arrCapPos[0] = Settings.CH1.u16Position;
		arrCapVRes[1] = (int)Settings.CH2.Resolution; arrCapPos[1] = Settings.CH2.u16Position;
	}

	// ---------------------------------------------------------------- V/div
	// A new V/div or position of CH1 / CH2 while stopped: the stored ADC
	// values are converted to the values the ADC would give for the same
	// voltage at the current V/div and position (table of 256 values per
	// channel, made when the settings change)
#if defined(DS203)
	__attribute__((section(".bss_hi")))
#endif
	static uint8_t arrLut[2][256];
	static int arrLutKey[2][4] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } };

	static bool _VScaled( int ch )
	{
		const CSettings::AnalogChannel& c = ch ? Settings.CH2 : Settings.CH1;
		return arrCapVRes[ch] >= 0 && ( arrCapVRes[ch] != (int)c.Resolution || arrCapPos[ch] != c.u16Position );
	}

	static const uint8_t* _Lut( int ch )
	{
		CSettings::AnalogChannel& c = ch ? Settings.CH2 : Settings.CH1;
		CSettings::Calibrator& cal = ch ? Settings.CH2Calib : Settings.CH1Calib;
		int key[4] = { arrCapVRes[ch], arrCapPos[ch], (int)c.Resolution, c.u16Position };
		if ( memcmp( key, arrLutKey[ch], sizeof(key) ) != 0 )
		{
			memcpy( arrLutKey[ch], key, sizeof(key) );
			CSettings::Calibrator::FastCalc fOld, fNew;
			CSettings::Calibrator::Prepare( arrCapVRes[ch], arrCapPos[ch], cal.CalData[arrCapVRes[ch]], fOld );
			CSettings::Calibrator::Prepare( (int)c.Resolution, c.u16Position, cal.CalData[c.Resolution], fNew );
			for ( int v = 0; v < 256; v++ )
			{
				// volts = (Q + adc * K) * multiplier / 65536
				float fVolt = ( fOld.Q + v * (float)fOld.K ) * fOld.fMultiplier;
				float fAdc = ( fVolt / fNew.fMultiplier - fNew.Q ) / (float)fNew.K;
				int n = (int)( fAdc + ( fAdc < 0 ? -0.5f : 0.5f ) );
				arrLut[ch][v] = (uint8_t)( n < 0 ? 0 : n > 255 ? 255 : n );
			}
		}
		return arrLut[ch];
	}

	bool VScaled()
	{
		return _VScaled( 0 ) || _VScaled( 1 );
	}

	static inline uint32_t _Volts( uint32_t v )
	{
		if ( v == BIOS::ADC::NoData )
			return v;
		if ( _VScaled( 0 ) )
			v = ( v & ~0xffu ) | _Lut( 0 )[v & 0xff];
		if ( _VScaled( 1 ) )
			v = ( v & ~0xff00u ) | ( (uint32_t)_Lut( 1 )[(v >> 8) & 0xff] << 8 );
		return v;
	}

	// sample period of a time base in 1/72 us (DS203: the divider of the
	// sampling clock, as BIOS::ADC::ConfigureTimebase); other devices: in ns
	static int64_t _Period(int nRes)
	{
#if defined(DS203)
		static const uint32_t arrDiv[] = {1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800,
			12000, 24000, 48000, 120000, 240000, 480000, 1200000, 2400000};
		if ( nRes < 0 ) nRes = 0;
		if ( nRes >= (int)(sizeof(arrDiv)/sizeof(arrDiv[0])) ) nRes = sizeof(arrDiv)/sizeof(arrDiv[0]) - 1;
		return arrDiv[nRes];
#else
		return (int64_t)( CSettings::TimeBase::pfValueResolution[nRes] * 1e9f / 30.0f + 0.5f );
#endif
	}

	int64_t Period(int nRes)
	{
		return _Period( nRes );
	}

	bool Scaled()
	{
		return nCapRes >= 0 && nCapRes != (int)Settings.Time.Resolution &&
			_Period( nCapRes ) != _Period( Settings.Time.Resolution );
	}

	int CaptureRes()
	{
		return nCapRes >= 0 ? nCapRes : (int)Settings.Time.Resolution;
	}

	static inline int64_t _FloorDiv(int64_t a, int64_t b)
	{
		return a >= 0 ? a / b : -((-a + b - 1) / b);
	}

	// the trigger position stays where it is
	enum { Anchor = CSettings::Trigger::Position };

	int VirtToPhys(int v)
	{
		if ( !Scaled() )
			return v;
		return Anchor + (int)_FloorDiv( (int64_t)(v - Anchor) * _Period( Settings.Time.Resolution ), _Period( nCapRes ) );
	}

	int PhysToVirt(int p)
	{
		if ( !Scaled() )
			return p;
		return Anchor + (int)_FloorDiv( (int64_t)(p - Anchor) * _Period( nCapRes ), _Period( Settings.Time.Resolution ) );
	}

	static inline void _Store(uint8_t* p, uint32_t value)
	{
		p[0] = value & 0xff;
		p[1] = (value >> 8) & 0xff;
		p[2] = (value >> 16) & 0x03;
	}

	void SetPeak(bool bPeak)
	{
		bPeakMode = bPeak;
	}

	bool Peak()
	{
		return bCapPeak;
	}

	void SetLength(int n)
	{
		if ( n < 16 ) n = 16;
		if ( n > _Limit() ) n = _Limit();
		nLength = n;
		if ( nValid > nLength )
			nValid = nLength;
	}

	int Length()
	{
		return nLength;
	}

	int CaptureLength()
	{
		return _CaptureLen();
	}

	uint8_t* HistoryArea(int& nBytes)
	{
		int n = _CaptureLen();
		if ( bPeakMode )
			n += PeakSamples;       // after the maxima
		nBytes = (Samples - n) * BytesPerSample;
		return memory + n * BytesPerSample;
	}

	void RollStart(int nFirst)
	{
		_Captured();
		if ( nFirst > nLength ) nFirst = nLength;
		nValid = nFirst;
		memset( memory, 0x80, nFirst * BytesPerSample );
	}

	void RollAppend(const uint32_t* pSamples, int nCount, int nFirst, int nWidth)
	{
		_Captured();
		int nEnd = nFirst + nWidth;
		if ( nEnd > nLength || nCount <= 0 )
			return;
		if ( nValid < nFirst )
			RollStart( nFirst );
		if ( nCount > nWidth )
		{
			// only the newest fit to the window
			pSamples += nCount - nWidth;
			nCount = nWidth;
		}
		int nOver = nValid + nCount - nEnd;
		if ( nOver > 0 )
		{
			memmove( memory + nFirst * BytesPerSample,
				memory + (nFirst + nOver) * BytesPerSample,
				(nValid - nFirst - nOver) * BytesPerSample );
			nValid -= nOver;
		}
		for ( int i = 0; i < nCount; i++ )
			_Store( memory + (nValid++) * BytesPerSample, pSamples[i] );
	}

	// peak pairs: the first word read is the old read pointer of the FPGA
	// (as sample 0 without peak detection), it is replaced by the first
	// pair, so the trigger stays at the same index. The marks of the words
	// (bits 16, 17: 0 minimum, 1 maximum) keep the pairs in step.
	static void _CopyPeak(int nCap)
	{
		uint8_t* pMin = memory;
		uint8_t* pMax = memory + PeakSamples * BytesPerSample;
		BIOS::ADC::Get();
		for ( int i = 1; i < nCap; i++ )
		{
			uint32_t lo = BIOS::ADC::Get();
			uint32_t hi = BIOS::ADC::Get();
			if ( ( (lo >> 16) & 3 ) != 0 || ( (hi >> 16) & 3 ) != 1 )
			{
				lo = hi;
				hi = BIOS::ADC::Get();
			}
			_Store( pMin + i * BytesPerSample, lo & 0xffff );
			_Store( pMax + i * BytesPerSample, hi & 0xffff );
		}
		memcpy( pMin, pMin + BytesPerSample, BytesPerSample );
		memcpy( pMax, pMax + BytesPerSample, BytesPerSample );
	}

	// ------------------------------------------------- unfinished buffers
	// Auto without a trigger reads the buffer before the FPGA filled it. The
	// write pointer of the FPGA is not reset by a restart, so the buffer read
	// from address 0 was a mix of the new samples and of the old ones, also
	// of samples taken with the previous time base or V/div (slow time
	// bases). Restart() reads the FIFO up to the write pointer (status
	// Empty), the reading then starts with the first sample taken after the
	// restart; Copy(.., true) stops at the write pointer (the status of every
	// word has Empty) and keeps the older part of the screen only when it was
	// taken with the same settings.
	static bool bSynced = false;            // the read pointer was at the write pointer after the restart
	const uint32_t StatusEmpty = 1u << 20;  // Empty in the status word (bits 31..16 of ADC::Get)

	// slow time bases (at least 50 ms for the 4096 samples): only there the
	// write pointer is behind the reading for long
	static bool _Slow()
	{
		return _Period( (int)Settings.Time.Resolution ) * BIOS::ADC::NumSamples >= 72000000LL / 20;
	}

	static bool bFree = false;              // RestartFree

	void Restart()
	{
		BIOS::ADC::Restart(0);
		bSynced = false;
		bFree = false;
#ifdef DS203
		// None: the FPGA starts at once and fills the buffer. SkipToWrite
		// could read a word while it starts, then the read pointer was set
		// from the previous start: a frame of two pieces now and then
		if ( !_Slow() || bPeakMode || Settings.Trig.Sync == CSettings::Trigger::_None )
			return;
		// read up to the write pointer (FIFO empty), not when the trigger
		// started (its first read sets the read pointer)
		bSynced = FpgaBus::SkipToWrite();
#endif
	}

	void RestartFree()
	{
		BIOS::ADC::Restart(0);
		bSynced = false;
		bFree = true;
	}

	bool Free()
	{
		return bFree;
	}

	void Discard()
	{
		_Captured();
		nValid = nValidAll = 0;
		nSequence++;
	}

	void Copy(bool bNew, bool bPartial)
	{
		// the screen beyond the write pointer may stay: the same settings
		bool bSame = nCapRes == (int)Settings.Time.Resolution && bCapPeak == bPeakMode &&
			arrCapVRes[0] == (int)Settings.CH1.Resolution && arrCapPos[0] == Settings.CH1.u16Position &&
			arrCapVRes[1] == (int)Settings.CH2.Resolution && arrCapPos[1] == Settings.CH2.u16Position;
		int nOldValid = nValid;
		_Captured();
		uint8_t* p = memory;
		int nCap = _CaptureLen();
		if ( bFree )
		{
			// the samples before the start (peak: pairs of words)
			int nMax = ( bCapPeak ? (int)PeakSamples : (int)Samples ) - FreeSkip;
			if ( nCap > nMax )
				nCap = nMax;
			for ( int i = FreeSkip * ( bCapPeak ? 2 : 1 ); i > 0; i-- )
				BIOS::ADC::Get();
		}
		nValid = nCap;
		if ( bNew )
			nSequence++;
		if ( bCapPeak )
		{
			_CopyPeak( nCap );
			nValidAll = nValid;
			if ( nValid > nLength )
				nValid = nLength;
			return;
		}
		bool bFresh = bPartial && bSynced && BIOS::ADC::GetPointer() < BIOS::ADC::NumSamples;
		int nFresh = nCap;
		for (int i=0; i<nCap; i++, p += BytesPerSample)
		{
			uint32_t value = BIOS::ADC::Get();
			if ( bFresh && nFresh == nCap && i > 0 && ( value & StatusEmpty ) )
				nFresh = i;
			if ( value == BIOS::ADC::NoData && nValid == nCap )
				nValid = i;
			if ( i < nFresh )
				_Store( p, value );
		}
		if ( bPartial )
		{
			// the read pointer back where it was: the next copy reads the
			// same samples again (4096 words in all)
			for ( int i = nCap; i < BIOS::ADC::NumSamples; i++ )
				BIOS::ADC::Get();
		}
		if ( nFresh < nCap )
		{
			// the older samples of the screen when they were taken with the
			// same settings, nothing otherwise
			int n = bSame && nOldValid > nFresh ? nOldValid : nFresh;
			if ( n < nValid )
				nValid = n;
		}
		nValidAll = nValid;
		if ( nValid > nLength )
			nValid = nLength;
	}

	// The FPGA marks the trigger in its sample clock, but at the fastest
	// time bases the mark moves by some samples from capture to capture
	// (72 MS/s on the device). The edge itself is in the data: the crossing
	// of the level nearest to the trigger position (at most TrigWindow
	// samples away) is moved to the trigger position. Edge triggers only.
	// nearest crossing within the pretrigger part (half a period of the
	// signal at most: a longer jump can not be told from the next edge)
	enum { TrigWindow = 140 };
	static int nLastAlign = AlignNone;

	int LastAlign()
	{
		return nLastAlign;
	}
	static inline BIOS::ADC::TSample::SampleType _Raw(int i);

	static inline int _Level(uint32_t v, int nSource)
	{
		switch ( nSource )
		{
			case 0: return v & 0xff;
			case 1: return (v >> 8) & 0xff;
			case 2: return (v >> 16) & 1 ? 255 : 0;
			default: return (v >> 17) & 1 ? 255 : 0;
		}
	}

	int AlignTrigger(int nSource, bool bRising, int nLevel)
	{
		nLastAlign = AlignNone;
		if ( bCapPeak )
			return 0;       // 5 us/div and slower: the FPGA mark is exact
		if ( nValidAll < nValid )
			nValidAll = nValid;
		if ( nSource < 0 || nSource > 3 || nValidAll < Anchor + 2 )
			return 0;
		nLastAlign = AlignNotFound;
		if ( nSource >= 2 )
			nLevel = 127;
		int nBest = -1;
		for ( int d = 0; d <= TrigWindow && nBest < 0; d++ )
			for ( int sgn = 0; sgn < 2 && nBest < 0; sgn++ )
			{
				int i = Anchor + ( sgn ? -d : d );
				if ( i < 1 || i >= nValidAll )
					continue;
				int a = _Level( _Raw( i - 1 ), nSource ), b = _Level( _Raw( i ), nSource );
				bool cross = bRising ? ( a <= nLevel && b > nLevel ) : ( a >= nLevel && b < nLevel );
				if ( cross )
					nBest = i;
			}
		if ( nBest < 0 )
			return 0;
		int nShift = nBest - Anchor;
		nLastAlign = nShift;
		if ( nShift == 0 )
			return 0;
		if ( nShift > 0 )
		{
			// earlier: the end gets shorter
			memmove( memory, memory + nShift * BytesPerSample, (nValidAll - nShift) * BytesPerSample );
			nValidAll -= nShift;
			nValid = nValidAll < nLength ? nValidAll : nLength;
		} else
		{
			// later: the first samples repeat the first one
			int n = -nShift;
			int nKeep = nValidAll - n;
			memmove( memory + n * BytesPerSample, memory, nKeep * BytesPerSample );
			for ( int i = 0; i < n; i++ )
				memcpy( memory + i * BytesPerSample, memory + n * BytesPerSample, BytesPerSample );
		}
		return nShift;
	}

	uint8_t* GetBuffer()
	{
		return memory;
	}

	int GetValidRaw()
	{
		return nValid;
	}

	int GetValid()
	{
		if ( !Scaled() )
			return nValid;
		// the virtual samples up to the end of the data, at most the buffer
		int v = PhysToVirt( nValid );
		while ( v > 0 && VirtToPhys( v - 1 ) >= nValid )
			v--;
		if ( v > nLength ) v = nLength;
		if ( v < 0 ) v = 0;
		return v;
	}

	uint32_t GetSequence()
	{
		return nSequence;
	}

	// which: 0 the sample (peak: middle of the band), 1 minimum, 2 maximum
	static inline BIOS::ADC::TSample::SampleType _RawOf(int i, int which)
	{
		i = (unsigned)i % Samples;
		if ( i >= nValid )
			return BIOS::ADC::NoData;
		const uint8_t* p = memory + i * BytesPerSample;
		if ( !bCapPeak || which == 1 )
			return p[0] | (p[1] << 8) | ((p[2] & 0x03) << 16);
		const uint8_t* q = p + PeakSamples * BytesPerSample;
		if ( which == 2 )
			return q[0] | (q[1] << 8);
		return ( ( p[0] + q[0] + 1 ) >> 1 ) | ( ( ( p[1] + q[1] + 1 ) >> 1 ) << 8 );
	}

	static inline BIOS::ADC::TSample::SampleType _Raw(int i)
	{
		return _RawOf( i, 0 );
	}

	static BIOS::ADC::TSample::SampleType _GetAtTime(int i, int which);

	BIOS::ADC::TSample::SampleType GetAt(int i)
	{
		return _Volts( _GetAtTime( i, 0 ) );
	}

	BIOS::ADC::TSample::SampleType GetMinAt(int i)
	{
		return _Volts( _GetAtTime( i, bCapPeak ? 1 : 0 ) );
	}

	BIOS::ADC::TSample::SampleType GetMaxAt(int i)
	{
		return _Volts( _GetAtTime( i, bCapPeak ? 2 : 0 ) );
	}

	static BIOS::ADC::TSample::SampleType _GetAtTime(int i, int which)
	{
		if ( !Scaled() )
			return _RawOf( i, which );
		if ( i < 0 || i >= nLength )
			return BIOS::ADC::NoData;
		// position in the buffer: p0 + frac / den
		int64_t den = _Period( nCapRes );
		int64_t num = (int64_t)(i - Anchor) * _Period( Settings.Time.Resolution );
		int64_t q = _FloorDiv( num, den );
		int p0 = Anchor + (int)q;
		int64_t frac = num - q * den;
		if ( p0 < 0 || p0 >= nValid )
			return BIOS::ADC::NoData;
		uint32_t a = _RawOf( p0, which );
		if ( frac == 0 || p0 + 1 >= nValid )
			return a;
		// stretched: CH1 / CH2 linear between two samples, CH3 / CH4 of the first
		uint32_t b = _RawOf( p0 + 1, which );
		int a1 = a & 0xff, b1 = b & 0xff, a2 = (a >> 8) & 0xff, b2 = (b >> 8) & 0xff;
		int c1 = a1 + (int)((b1 - a1) * frac / den), c2 = a2 + (int)((b2 - a2) * frac / den);
		return (uint32_t)c1 | ((uint32_t)c2 << 8) | (a & 0x30000);
	}
}
