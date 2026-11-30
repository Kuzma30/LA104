#include "MenuTools.h"
#include <MainWnd.h>
#include <Oscilloscope/Meas/MeasCore.h>
#include <Oscilloscope/Core/CoreOscilloscope.h>

namespace Tools
{
	TRef arrRefs[Refs];
	const uint16_t arrRefColor[Refs] = { RGB565(a0a0a0), RGB565(d0a070), RGB565(70b0d0), RGB565(b090d0) };
	static uint8_t s_arrPool[PoolSize];
	static float s_arrRefRatio[Refs];

	// ------------------------------------------------------------ file output
	// sector buffer: the averaging buffer of the graph (600 bytes, cleared after)
	struct TWriter
	{
		uint8_t* pBuf;
		int nPos, nTotal;
		bool bOk;

		void Put( uint8_t c )
		{
			pBuf[nPos++] = c;
			nTotal++;
			if ( nPos == BIOS::FAT::SectorSize )
			{
				if ( BIOS::FAT::Write( pBuf ) != BIOS::FAT::EOk )
					bOk = false;
				nPos = 0;
			}
		}
		void Str( const char* p )
		{
			while ( *p )
				Put( *p++ );
		}
		void Int( int n )
		{
			char tmp[12];
			int i = 0;
			if ( n < 0 )
			{
				Put( '-' );
				n = -n;
			}
			do { tmp[i++] = '0' + n % 10; n /= 10; } while ( n );
			while ( i )
				Put( tmp[--i] );
		}
		// fixed point with 3 decimals
		void Fixed3( float f )
		{
			if ( f < 0 )
			{
				Put( '-' );
				f = -f;
			}
			int n = (int)( f * 1000.0f + 0.5f );
			Int( n / 1000 );
			Put( '.' );
			int r = n % 1000;
			Put( '0' + r / 100 );
			Put( '0' + r / 10 % 10 );
			Put( '0' + r % 10 );
		}
		void Le16( uint16_t v ) { Put( v & 0xff ); Put( v >> 8 ); }
		void Le32( uint32_t v ) { Le16( v & 0xffff ); Le16( v >> 16 ); }
	};

	// first free name: pPattern "WAV000.CSV", the digits are replaced
	static bool OpenNew( char* pName, const char* pPattern )
	{
		strcpy( pName, pPattern );
		for ( int i = 0; i < 1000; i++ )
		{
			pName[3] = '0' + i / 100;
			pName[4] = '0' + i / 10 % 10;
			pName[5] = '0' + i % 10;
			if ( BIOS::FAT::Open( pName, BIOS::FAT::IoRead ) == BIOS::FAT::EOk )
			{
				BIOS::FAT::Close();
				continue;
			}
			return BIOS::FAT::Open( pName, BIOS::FAT::IoWrite ) == BIOS::FAT::EOk;
		}
		return false;
	}

	static bool Finish( TWriter& w )
	{
		if ( w.nPos > 0 )
		{
			memset( w.pBuf + w.nPos, 0, BIOS::FAT::SectorSize - w.nPos );
			if ( BIOS::FAT::Write( w.pBuf ) != BIOS::FAT::EOk )
				w.bOk = false;
		}
		if ( BIOS::FAT::Close( w.nTotal ) != BIOS::FAT::EOk )
			w.bOk = false;
		MainWnd.m_wndGraph.ClearAverage();
		return w.bOk;
	}

	static void Scale( CSettings::AnalogChannel* pCh, CSettings::Calibrator& cal, float& fA, float& fB )
	{
		CSettings::Calibrator::FastCalc fast;
		cal.Prepare( pCh, fast );
		float fProbe = CSettings::AnalogChannel::pfValueProbe[ pCh->Probe ];
		fA = fast.Q * fast.fMultiplier / 65536.0f * fProbe;
		fB = fast.K * fast.fMultiplier / 65536.0f * fProbe;
	}

	bool SaveCsv( char* pName )
	{
		if ( !OpenNew( pName, "WAV000.CSV" ) )
			return false;
		TWriter w = { MainWnd.m_wndGraph.GetScratch(), 0, 0, true };
		float fA1, fB1, fA2, fB2;
		Scale( &Settings.CH1, Settings.CH1Calib, fA1, fB1 );
		Scale( &Settings.CH2, Settings.CH2Calib, fA2, fB2 );

		char str[16];
		w.Str( "# DS203 LA104 gabmini, sample rate " );
		MeasCore::FormatSI( MeasCore::SampleRate(), "Hz", str );
		w.Str( str );
		w.Str( ", trigger at sample " );
		w.Int( CSettings::Trigger::Position );
		w.Str( "\r\nsample,CH1_V,CH2_V,CH3,CH4\r\n" );
		int nEnd = Sampler::GetValid();
		for ( int i = Settings.Time.InvalidFirst; i < nEnd && w.bOk; i++ )
		{
			uint32_t v = Sampler::GetAt( i );
			w.Int( i );
			w.Put( ',' );
			w.Fixed3( fA1 + fB1 * ( v & 0xff ) );
			w.Put( ',' );
			w.Fixed3( fA2 + fB2 * ( ( v >> 8 ) & 0xff ) );
			w.Put( ',' );
			w.Put( '0' + ( ( v >> 16 ) & 1 ) );
			w.Put( ',' );
			w.Put( '0' + ( ( v >> 17 ) & 1 ) );
			w.Str( "\r\n" );
		}
		return Finish( w );
	}

	bool SaveBmp( char* pName )
	{
		const int W = BIOS::LCD::Width, H = BIOS::LCD::Height;
		if ( !OpenNew( pName, "SCR000.BMP" ) )
			return false;
		TWriter w = { MainWnd.m_wndGraph.GetScratch(), 0, 0, true };
		const uint32_t nHeader = 14 + 40 + 12;
		const uint32_t nData = W * H * 2;
		// file header
		w.Put( 'B' ); w.Put( 'M' );
		w.Le32( nHeader + nData );
		w.Le32( 0 );
		w.Le32( nHeader );
		// BITMAPINFOHEADER, 16 bit RGB565 (BI_BITFIELDS), rows bottom up
		w.Le32( 40 );
		w.Le32( W );
		w.Le32( H );
		w.Le16( 1 );
		w.Le16( 16 );
		w.Le32( 3 );
		w.Le32( nData );
		w.Le32( 2835 ); w.Le32( 2835 );
		w.Le32( 0 ); w.Le32( 0 );
		w.Le32( 0xf800 ); w.Le32( 0x07e0 ); w.Le32( 0x001f );
		for ( int y = H - 1; y >= 0 && w.bOk; y-- )
			for ( int x = 0; x < W; x++ )
				w.Le16( BIOS::LCD::GetPixel( x, y ) );
		return Finish( w );
	}

	// ------------------------------------------------------------ zero calibration
	static const char* const CalFile = "MINICAL.CFG";
	enum { CalMagic = 0x41434d47, CalVersion = 3 };   // 2: without the gain K   // "GMCA"
	enum { QinSize = sizeof( CSettings::LinCalibCurve::m_arrCurveQin ),
		QoutSize = sizeof( CSettings::LinCalibCurve::m_arrCurveQout ),
		CalPoints = CSettings::LinCalibCurve::eQPoints };
	static const int16_t arrCalPos[CalPoints] = { 40, 128, 216 };
	enum { CalStep = 24, CalTries = 5, CalMinGap = 16 };
	// 500 us/div = 60 kS/s: 3600 samples are 60 ms, whole periods of 50 Hz
	// and of 60 Hz, so mains hum on the input does not move the mean
	enum { CalBegin = 160, CalSamples = 3600 };
	enum { MeanLow = -1, MeanHigh = -2, MeanNone = -3 };

	// mean ADC value of a channel in 1/2048 (as the calibration Q);
	// MeanLow / MeanHigh when samples touch the bottom / top of the ADC
	static int32_t Mean2048( int ch )
	{
		int nBegin = CalBegin, nEnd = Sampler::GetValid();
		if ( nEnd > CalBegin + CalSamples )
			nEnd = CalBegin + CalSamples;
		if ( nEnd - nBegin < 100 )
			return MeanNone;
		int32_t nSum = 0;
		for ( int i = nBegin; i < nEnd; i++ )
		{
			int v = ( Sampler::GetAt( i ) >> ( ch * 8 ) ) & 0xff;
			if ( v <= 1 )
				return MeanLow;
			if ( v >= 254 )
				return MeanHigh;
			nSum += v;
		}
		return (int32_t)( ( (int64_t)nSum * 2048 + ( nEnd - nBegin ) / 2 ) / ( nEnd - nBegin ) );
	}

	static void Capture( int nSettleMs )
	{
		CCoreOscilloscope::ConfigureAdc();
		BIOS::ADC::ConfigureTrigger( 0, 0, BIOS::ADC::ETriggerType::None, BIOS::ADC::EInput::CH1 );
		BIOS::SYS::DelayMs( nSettleMs );    // range switch, offset DAC and input settle
		BIOS::ADC::Restart( 0 );
		uint32_t t0 = BIOS::SYS::GetTick();
		while ( BIOS::ADC::GetState() != BIOS::ADC::EState::Full && BIOS::SYS::GetTick() - t0 < 300 );
		Sampler::Copy();
	}

	// MiniCal stores the DAC calibration in a trailer after the ADC data
	// (magic "GDAC", 20 bytes); the zero calibration keeps it
	enum { DacMagic = 0x43414447, DacTail = 20 };

	static bool SaveCalibration()
	{
		uint8_t* p = MainWnd.m_wndGraph.GetScratch();
		uint8_t arrTail[DacTail];
		bool bTail = false;
		if ( BIOS::FAT::Open( CalFile, BIOS::FAT::IoRead ) == BIOS::FAT::EOk )
		{
			uint32_t nHead[2], nMagic;
			const int nTailAt = 12 + 2 * ( CSettings::AnalogChannel::_ResolutionMax + 1 ) * ( QinSize + QoutSize + 4 );
			if ( BIOS::FAT::Read( p ) == BIOS::FAT::EOk )
			{
				memcpy( nHead, p, 8 );
				memcpy( &nMagic, p + nTailAt, 4 );
				if ( nHead[0] == CalMagic && nHead[1] == 3 && nMagic == DacMagic )
				{
					memcpy( arrTail, p + nTailAt, DacTail );
					bTail = true;
				}
			}
			BIOS::FAT::Close();
		}
		memset( p, 0, BIOS::FAT::SectorSize );
		uint32_t* pHead = (uint32_t*)p;
		pHead[0] = CalMagic;
		pHead[1] = CalVersion;
		uint8_t* q = p + 12;
		CSettings::Calibrator* arrCal[2] = { &Settings.CH1Calib, &Settings.CH2Calib };
		for ( int c = 0; c < 2; c++ )
			for ( int r = 0; r <= CSettings::AnalogChannel::_ResolutionMax; r++ )
			{
				memcpy( q, arrCal[c]->CalData[r].m_arrCurveQin, QinSize ); q += QinSize;
				memcpy( q, arrCal[c]->CalData[r].m_arrCurveQout, QoutSize ); q += QoutSize;
				memcpy( q, &arrCal[c]->CalData[r].m_arrCurveKout[0], 4 ); q += 4;
			}
		uint32_t nSum = 5381;
		for ( uint8_t* i = p + 12; i < q; i++ )
			nSum = nSum * 33 + *i;
		pHead[2] = nSum;
		if ( bTail )
		{
			memcpy( q, arrTail, DacTail );
			q += DacTail;
		}
		bool bOk = BIOS::FAT::Open( CalFile, BIOS::FAT::IoWrite ) == BIOS::FAT::EOk &&
			BIOS::FAT::Write( p ) == BIOS::FAT::EOk;
		if ( BIOS::FAT::Close( q - p ) != BIOS::FAT::EOk )
			bOk = false;
		MainWnd.m_wndGraph.ClearAverage();
		return bOk;
	}

	bool LoadCalibration()
	{
		uint8_t* p = MainWnd.m_wndGraph.GetScratch();
		if ( BIOS::FAT::Open( CalFile, BIOS::FAT::IoRead ) != BIOS::FAT::EOk )
			return false;
		bool bRead = BIOS::FAT::Read( p ) == BIOS::FAT::EOk;
		BIOS::FAT::Close();
		uint32_t* pHead = (uint32_t*)p;
		// version 3: gain K after every curve (MiniCal), version 2: K = 1
		int nItem = QinSize + QoutSize + ( pHead[1] == 3 ? 4 : 0 );
		const int nData = 2 * ( CSettings::AnalogChannel::_ResolutionMax + 1 ) * nItem;
		uint32_t nSum = 5381;
		for ( uint8_t* i = p + 12; i < p + 12 + nData; i++ )
			nSum = nSum * 33 + *i;
		bool bOk = bRead && pHead[0] == CalMagic && ( pHead[1] == 2 || pHead[1] == 3 ) && pHead[2] == nSum;
		if ( bOk )
		{
			uint8_t* q = p + 12;
			CSettings::Calibrator* arrCal[2] = { &Settings.CH1Calib, &Settings.CH2Calib };
			for ( int c = 0; c < 2; c++ )
				for ( int r = 0; r <= CSettings::AnalogChannel::_ResolutionMax; r++ )
				{
					CSettings::LinCalibCurve& cur = arrCal[c]->CalData[r];
					memcpy( cur.m_arrCurveQin, q, QinSize ); q += QinSize;
					memcpy( cur.m_arrCurveQout, q, QoutSize ); q += QoutSize;
					int32_t k = 2048;
					if ( nItem > QinSize + QoutSize )
					{
						memcpy( &k, q, 4 ); q += 4;
					}
					if ( k < 1024 || k > 4096 )
						k = 2048;
					for ( int i = 0; i < CSettings::LinCalibCurve::eKPoints; i++ )
						cur.m_arrCurveKout[i] = k;
				}
		}
		MainWnd.m_wndGraph.ClearAverage();
		return bOk;
	}

	// line through the points (p, q) of a channel, CalPoints of them
	static void SetCurve( CSettings::LinCalibCurve& cur, const int16_t* pPos, const int32_t* pQ, int n, int32_t nSlope )
	{
		int16_t p0, p1;
		int32_t q0, q1;
		if ( n >= 2 )
		{
			p0 = pPos[0]; q0 = pQ[0];
			p1 = pPos[n - 1]; q1 = pQ[n - 1];
		} else
		{
			// one point: slope given (per position step)
			p0 = pPos[0]; q0 = pQ[0];
			p1 = p0 < 128 ? p0 + 128 : p0 - 128;
			q1 = q0 + nSlope * ( p1 - p0 );
			if ( p1 < p0 )
			{
				int16_t p = p0; p0 = p1; p1 = p;
				int32_t q = q0; q0 = q1; q1 = q;
			}
		}
		if ( n == CalPoints )
		{
			for ( int i = 0; i < CalPoints; i++ )
			{
				cur.m_arrCurveQin[i] = pPos[i];
				cur.m_arrCurveQout[i] = pQ[i];
			}
			return;
		}
		// fewer points: a straight line, the middle point on it
		for ( int i = 0; i < CalPoints; i++ )
		{
			int16_t p = p0 + ( p1 - p0 ) * i / ( CalPoints - 1 );
			cur.m_arrCurveQin[i] = p;
			cur.m_arrCurveQout[i] = q0 + (int32_t)( (int64_t)( q1 - q0 ) * ( p - p0 ) / ( p1 - p0 ) );
		}
	}

	// The zero of every V/div range of both channels is measured with DC
	// coupling at three positions; the curve goes through them. A point
	// whose samples clip is measured again at a position moved towards the
	// middle. A range that cannot be measured keeps its previous
	// calibration; the others are stored.
	bool ZeroCalibrate( char* strResult )
	{
		CSettings::AnalogChannel* arrCh[2] = { &Settings.CH1, &Settings.CH2 };
		CSettings::Calibrator* arrCal[2] = { &Settings.CH1Calib, &Settings.CH2Calib };
		CSettings::AnalogChannel arrSaved[2] = { Settings.CH1, Settings.CH2 };
		CSettings::TimeBase::EResolution savedTime = Settings.Time.Resolution;
		// the mean needs 3760 samples: whole buffer (Buf:Scr and the history
		// of Persist / Phosph keep only one screen)
		CSettings::TimeBase::EBuffer savedBuffer = Settings.Time.Buffer;
		NATIVEENUM savedPersist = (NATIVEENUM)Settings.Disp.Persist;
		Settings.Time.Buffer = CSettings::TimeBase::_BufFull;
		Settings.Disp.Persist = CSettings::Display::_PerNo;

		Settings.Time.Resolution = CSettings::TimeBase::_500us;
		int nFailCh = -1, nFailRes = 0, nFails = 0;
		for ( int r = 0; r <= CSettings::AnalogChannel::_ResolutionMax; r++ )
		{
			int16_t arrPos[2][CalPoints];
			int32_t arrMean[2][CalPoints];
			for ( int c = 0; c < 2; c++ )
				for ( int k = 0; k < CalPoints; k++ )
				{
					arrPos[c][k] = arrCalPos[k];
					arrMean[c][k] = MeanNone;
				}
			bool bFirst = true;
			for ( int k = 0; k < CalPoints; k++ )
				for ( int t = 0; t < CalTries; t++ )
				{
					for ( int c = 0; c < 2; c++ )
					{
						arrCh[c]->Resolution = (CSettings::AnalogChannel::eResolution)r;
						arrCh[c]->Coupling = CSettings::AnalogChannel::_DC;
						arrCh[c]->u16Position = arrPos[c][k];
					}
					Capture( bFirst ? 250 : 100 );
					bFirst = false;
					bool bAll = true;
					for ( int c = 0; c < 2; c++ )
					{
						if ( arrMean[c][k] >= 0 )
							continue;
						int32_t m = Mean2048( c );
						if ( m >= 0 )
						{
							arrMean[c][k] = m;
							continue;
						}
						bAll = false;
						// zero below the ADC range: up, above it: down
						if ( m == MeanLow )
							arrPos[c][k] += CalStep;
						else if ( m == MeanHigh )
							arrPos[c][k] -= CalStep;
						if ( arrPos[c][k] < 0 ) arrPos[c][k] = 0;
						if ( arrPos[c][k] > 255 ) arrPos[c][k] = 255;
					}
					if ( bAll )
						break;
				}

			for ( int c = 0; c < 2; c++ )
			{
				// good points, ascending positions, not too close together
				int16_t arrP[CalPoints];
				int32_t arrQ[CalPoints];
				int n = 0;
				for ( int k = 0; k < CalPoints; k++ )
				{
					if ( arrMean[c][k] < 0 )
						continue;
					int16_t p = arrPos[c][k];
					// 0 V: Q + raw * K = 0, the gain K of the range stays
					int32_t q = -(int32_t)( (int64_t)arrMean[c][k] * arrCal[c]->CalData[r].m_arrCurveKout[0] / 2048 );
					int i = n;
					while ( i > 0 && arrP[i - 1] > p )
					{
						arrP[i] = arrP[i - 1];
						arrQ[i] = arrQ[i - 1];
						i--;
					}
					arrP[i] = p;
					arrQ[i] = q;
					n++;
				}
				for ( int i = 1; i < n; )
					if ( arrP[i] - arrP[i - 1] < CalMinGap )
					{
						for ( int j = i; j < n - 1; j++ )
						{
							arrP[j] = arrP[j + 1];
							arrQ[j] = arrQ[j + 1];
						}
						n--;
					} else
						i++;
				if ( n == 0 )
				{
					// nothing measured: the previous calibration stays
					if ( nFailCh < 0 )
					{
						nFailCh = c;
						nFailRes = r;
					}
					nFails++;
					continue;
				}
				int32_t nSlope = -arrCal[c]->CalData[r].m_arrCurveKout[0];      // Qout per position step
				if ( n == 1 && r > 0 )
				{
					CSettings::LinCalibCurve& prev = arrCal[c]->CalData[r - 1];
					int nIn = prev.m_arrCurveQin[CalPoints - 1] - prev.m_arrCurveQin[0];
					if ( nIn != 0 )
						nSlope = ( prev.m_arrCurveQout[CalPoints - 1] - prev.m_arrCurveQout[0] ) / nIn;
				}
				SetCurve( arrCal[c]->CalData[r], arrP, arrQ, n, nSlope );
			}
		}

		Settings.CH1 = arrSaved[0];
		Settings.CH2 = arrSaved[1];
		Settings.Time.Resolution = savedTime;
		Settings.Time.Buffer = savedBuffer;
		*(NATIVEENUM*)&Settings.Disp.Persist = savedPersist;
		MainWnd.m_wndGraph.ClearPersist();
		CCoreOscilloscope::ConfigureAdc();
		CCoreOscilloscope::ConfigureTrigger();
		bool bSaved = SaveCalibration();
		// at most 8 characters fit to the row
		if ( !bSaved )
			strcpy( strResult, "Err file" );
		else if ( nFails )
		{
			strcpy( strResult, UI::T(nFailCh ? "Err2 " : "Err1 ") );
			strcat( strResult, CSettings::AnalogChannel::ppszTextResolution[ nFailRes ] );
		} else
			strcpy( strResult, "done" );
		return bSaved && !nFails;
	}

	// volts = fA + fB * raw of a channel now (as the math trace)
	static void ChannelVolts( int nCh, float& fA, float& fB )
	{
		CSettings::Calibrator::FastCalc fast;
		CSettings::AnalogChannel& ch = nCh ? Settings.CH2 : Settings.CH1;
		( nCh ? Settings.CH2Calib : Settings.CH1Calib ).Prepare( &ch, fast );
		float fP = CSettings::AnalogChannel::pfValueProbe[ ch.Probe ];
		fA = fast.Q * fast.fMultiplier / 65536.0f * fP;
		fB = fast.K * fast.fMultiplier / 65536.0f * fP;
	}

	static float SamplePeriod()
	{
		return CSettings::TimeBase::pfValueResolution[ Settings.Time.Resolution ] / 30.0f;
	}

	static int PoolUsed()
	{
		int n = 0;
		for ( int i = 0; i < Refs; i++ )
			if ( arrRefs[i].bValid )
				n += arrRefs[i].nBytes;
		return n;
	}

	int RefFree()
	{
		return PoolSize - PoolUsed();
	}

	// the data of a slot out of the pool, the others moved down
	static void RefRemove( int nSlot )
	{
		TRef& r = arrRefs[nSlot];
		if ( !r.bValid )
			return;
		r.bValid = false;
		int nEnd = r.nOffset + r.nBytes;
		memmove( s_arrPool + r.nOffset, s_arrPool + nEnd, PoolSize - nEnd );
		for ( int i = 0; i < Refs; i++ )
			if ( arrRefs[i].bValid && arrRefs[i].nOffset > r.nOffset )
				arrRefs[i].nOffset -= r.nBytes;
	}

	bool StoreRef( int nSlot, int nCh )
	{
		RefRemove( nSlot );
		TRef& r = arrRefs[nSlot];
		bool bDig = nCh >= 2;
		int nValid = Sampler::GetValid();
		if ( nValid > Sampler::Samples ) nValid = Sampler::Samples;
		int nFree = RefFree();
		// every 2nd, 4th .. sample when the whole buffer does not fit
		int nStep = 1;
		auto bytes = [&]( int st ) { int n = ( nValid + st - 1 ) / st; return bDig ? ( n + 7 ) / 8 : n; };
		while ( bytes( nStep ) > nFree && nStep < 64 )
			nStep *= 2;
		if ( nValid <= 0 || bytes( nStep ) > nFree )
			return false;
		r.nOffset = (uint16_t)PoolUsed();
		r.nBytes = (uint16_t)bytes( nStep );
		r.nStep = (uint8_t)nStep;
		r.nCh = (uint8_t)nCh;
		uint8_t* p = s_arrPool + r.nOffset;
		memset( p, 0, r.nBytes );
		r.nFirst = -1;
		r.nCount = 0;
		uint8_t nLast = 0x80;
		for ( int i = 0, k = 0; i < nValid; i += nStep, k++ )
		{
			uint32_t v = Sampler::GetAt( i );
			uint8_t x = nLast;                  // a gap keeps the level
			if ( v != BIOS::ADC::NoData )
			{
				BIOS::ADC::TSample smp;
				smp.value = v;
				x = nCh == 0 ? smp.CH1 : nCh == 1 ? smp.CH2 : nCh == 2 ? smp.CH3 : smp.CH4;
				if ( r.nFirst < 0 ) r.nFirst = i;
				r.nCount = i + 1;
				nLast = x;
			}
			if ( bDig )
			{
				if ( x ) p[k >> 3] |= 1 << ( k & 7 );
			} else
				p[k] = x;
		}
		if ( r.nFirst < 0 )
			return false;
		if ( nStep > 1 )
			r.nCount = nValid;
		r.fA = 0;
		r.fB = 1;
		if ( !bDig )
			ChannelVolts( nCh, r.fA, r.fB );
		r.fDt = SamplePeriod();
		r.bValid = true;
		return true;
	}

	bool RefShown( int nSlot )
	{
		return Settings.Extra.arrRef[nSlot] && arrRefs[nSlot].bValid;
	}

	void RefBegin()
	{
		for ( int i = 0; i < Refs; i++ )
			s_arrRefRatio[i] = arrRefs[i].bValid ? SamplePeriod() / arrRefs[i].fDt : 1;
	}

	bool RefValue( int nSlot, int nIndex, float& fValue )
	{
		const TRef& r = arrRefs[nSlot];
		if ( !r.bValid )
			return false;
		// the same time from the start of the buffer (another time base: scaled)
		float fJ = s_arrRefRatio[nSlot] == 1 ? (float)nIndex : nIndex * s_arrRefRatio[nSlot];
		int j = (int)( fJ + 0.5f );
		if ( j < r.nFirst || j >= r.nCount )
			return false;
		const uint8_t* p = s_arrPool + r.nOffset;
		if ( r.nCh >= 2 )
		{
			int k = ( j + r.nStep / 2 ) / r.nStep;
			fValue = ( p[k >> 3] >> ( k & 7 ) ) & 1;
			return true;
		}
		// analog: between two kept samples linearly
		float fK = fJ / r.nStep;
		int k = (int)fK;
		int nLastK = ( r.nCount - 1 ) / r.nStep;
		float x = p[k];
		if ( k < nLastK )
			x += ( p[k + 1] - x ) * ( fK - k );
		fValue = r.fA + r.fB * x;
		return true;
	}

	void MathText( int nMath, char* str )
	{
		static const char arrOp[4] = { '?', '+', '-', '*' };
		if ( !nMath )
		{
			strcpy( str, "Off" );
			return;
		}
		auto put = [&]( int o ) {
			if ( o < 2 ) *str++ = o ? 'B' : 'A';
			else { *str++ = 'R'; *str++ = (char)( '1' + o - 2 ); }
		};
		put( MathX( nMath ) );
		*str++ = arrOp[ MathOp( nMath ) ];
		put( MathY( nMath ) );
		*str = 0;
	}
}

#include "../../../../common/system.h"
#include "../../../../common/battery.h"

// ---------------------------------------------------------------- item
static const char* const s_arrRefSrc[] = { "Off", "CH1", "CH2", "CH3", "CH4" };
static const char* const s_arrFft[] = { "Off", "CH1", "CH2" };
static const char* const s_arrIds[CItemTools::Count] = { "Math", "V/d", "FFT", "R1", "R2", "R3", "R4", "Save", "Zero cal" };
// rows of a tool: label above the value, or both on one row
static const uint8_t s_arrRows[CItemTools::Count] = { 2, 1, 1, 1, 1, 1, 1, 2, 2 };

void CItemTools::Create( CWnd* pParent )
{
	m_nSel = 0;
	m_nField = 0;
	m_bBmp = false;
	m_nRefErr = -1;
	m_bArmed = false;
	m_strInfo[0][0] = m_strInfo[1][0] = m_strInfo[2][0] = 0;
	int nRows = 0;
	for ( int i = 0; i < Count; i++ )
		nRows += s_arrRows[i];
	CWndMenuItem::Create( NULL, RGB565(b0b0b0), nRows, pParent );
}

void CItemTools::OnPaint()
{
	PaintGrayPanel( this, RGB565(b0b0b0) );
	int x = m_rcClient.left + 12 + MarginLeft - 9;
	int y = m_rcClient.top;
	for ( int i = 0; i < Count; i++ )
	{
		int h = s_arrRows[i] * 17;
		bool bSel = HasFocus() && i == m_nSel;
		ui16 clr = RGB565(000000);
		if ( bSel )
		{
			BIOS::LCD::Bar( x - 2, y, m_rcClient.right - 3, y + h - 1, RGB565(000000) );
			clr = RGB565(ffffff);
		}
		const char* pLabel = s_arrIds[i];
		if ( i == Save )
			pLabel = m_bBmp ? "Save BMP" : "Save CSV";
		int w = UI::Print( x, y, clr, RGBTRANS, pLabel );
		char str[16];
		const char* p = str;
		str[0] = 0;
		switch ( i )
		{
			case Math:
			{
				// the field changed by Left / Right in [ ] (F4: the next one)
				int n = Settings.Extra.nMath;
				Tools::MathText( n, str );
				if ( bSel && n )
				{
					char t[16], *q = t;
					const char* s0 = str;
					int nLenX = str[0] == 'R' ? 2 : 1;
					for ( int f = 0; f < 3; f++ )
					{
						int nLen = f == 0 ? nLenX : f == 1 ? 1 : (int)strlen( s0 );
						if ( f == m_nField ) *q++ = '[';
						memcpy( q, s0, nLen ); q += nLen; s0 += nLen;
						if ( f == m_nField ) *q++ = ']';
					}
					*q = 0;
					strcpy( str, t );
				}
				break;
			}
			case MathRes: p = CSettings::AnalogChannel::ppszTextResolution[ Settings.Extra.nMathRes ]; break;
			case Fft: p = s_arrFft[ Settings.Extra.nFft ]; break;
			case Ref1: case Ref2: case Ref3: case Ref4:
			{
				int k = i - Ref1;
				const Tools::TRef& r = Tools::arrRefs[k];
				strcpy( str, s_arrRefSrc[ Settings.Extra.arrRef[k] ] );
				// stored: its channel (when another is chosen), coarser: /n
				if ( r.bValid )
				{
					// * stored from it, =n stored from CHn, /n every n-th sample
					char* q = str + strlen( str );
					*q++ = ' ';
					if ( r.nCh + 1 != Settings.Extra.arrRef[k] ) { *q++ = '='; *q++ = (char)( '1' + r.nCh ); }
					else if ( r.nStep == 1 ) *q++ = '*';
					if ( r.nStep > 1 ) { *q++ = '/'; strcpy( q, CUtils::itoa( r.nStep ) ); q += strlen( q ); }
					*q = 0;
				}
				if ( m_nRefErr == k )
					strcpy( str + strlen( str ), " full" );   // the pool has no room
				// the color of the trace before the name
				BIOS::LCD::Bar( x - 8, y + 5, x - 4, y + 11, Tools::arrRefColor[k] );
				break;
			}
			case Zero:
				p = m_bArmed ? "sure? F4" : m_strInfo[2][0] ? m_strInfo[2] : "F4";
				break;
			default: p = m_strInfo[m_bBmp][0] ? m_strInfo[m_bBmp] : "F4: save"; break;
		}
		if ( s_arrRows[i] == 2 )
			UI::Print( x + 8, y + 16, clr, RGBTRANS, p );
		else
			UI::Print( x + w + 8, y, clr, RGBTRANS, p );
		y += h;
	}
}

void CItemTools::OnKey( int nKey )
{
	bool bLeft = nKey == BIOS::KEY::Left, bRight = nKey == BIOS::KEY::Right;
	bool bEnter = nKey == BIOS::KEY::Enter;
	CSettings::TExtra& e = Settings.Extra;
	bool bGraph = false;

	if ( nKey != BIOS::KEY::Enter )
		m_bArmed = false;
	if ( nKey == BIOS::KEY::Up && m_nSel > 0 )
	{
		m_nSel--;
		Invalidate();
		return;
	}
	if ( nKey == BIOS::KEY::Down && m_nSel < Count - 1 )
	{
		m_nSel++;
		Invalidate();
		return;
	}

	switch ( m_nSel )
	{
		case Math:
		{
			static int s_nLast = Tools::MathCode( 1, 0, 1 );   // A+B
			int n = e.nMath;
			if ( bEnter && n )
			{
				m_nField = ( m_nField + 1 ) % 3;
				Invalidate();
				return;
			}
			if ( bLeft || bRight )
			{
				int d = bRight ? 1 : -1;
				if ( !n )
				{
					// on again with the last combination
					n = s_nLast;
					m_nField = 1;
				} else
				{
					int op = Tools::MathOp( n ), x = Tools::MathX( n ), y = Tools::MathY( n );
					const int N = Tools::MathOperands;
					if ( m_nField == 0 ) x = ( x + d + N ) % N;
					if ( m_nField == 2 ) y = ( y + d + N ) % N;
					if ( m_nField == 1 ) op = ( op + d + 4 ) % 4;      // 0: off
					n = Tools::MathCode( op, x, y );
					if ( n ) s_nLast = n;
				}
				e.nMath = n;
				bGraph = true;
			}
			break;
		}
		case MathRes:
			if ( bLeft && e.nMathRes > 0 ) { e.nMathRes--; bGraph = true; }
			if ( bRight && e.nMathRes < CSettings::AnalogChannel::_ResolutionMax ) { e.nMathRes++; bGraph = true; }
			break;
		case Fft:
			if ( bLeft || bRight )
			{
				e.nFft = ( e.nFft + ( bRight ? 1 : 2 ) ) % 3;
				MainWnd.m_wndGraph.ClearAverage();
				bGraph = true;
			}
			break;
		case Ref1: case Ref2: case Ref3: case Ref4:
		{
			int k = m_nSel - Ref1;
			if ( bLeft || bRight )
			{
				m_nRefErr = -1;
				e.arrRef[k] = ( e.arrRef[k] + ( bRight ? 1 : 4 ) ) % 5;
				bGraph = true;
			}
			if ( bEnter )
			{
				// the channel chosen (Off: CH1) is stored and shown
				if ( !e.arrRef[k] )
					e.arrRef[k] = 1;
				m_nRefErr = Tools::StoreRef( k, e.arrRef[k] - 1 ) ? -1 : k;
				bGraph = true;
			}
			break;
		}
		case Save:
			if ( bLeft || bRight )
			{
				m_bBmp = !m_bBmp;
				Invalidate();
				return;
			}
			if ( bEnter )
			{
				char strName[14];
				Invalidate();   // the screen as it is, without the result text
				bool bOk = m_bBmp ? Tools::SaveBmp( strName ) : Tools::SaveCsv( strName );
				strcpy( m_strInfo[m_bBmp], bOk ? strName : "Error" );
				Invalidate();
				return;
			}
			break;
		case Zero:
			if ( bEnter )
			{
				if ( !m_bArmed )
				{
					m_bArmed = true;
					Invalidate();
					return;
				}
				m_bArmed = false;
				strcpy( m_strInfo[2], "running" );
				Invalidate();
				WindowMessage( CWnd::WmPaint );
				Tools::ZeroCalibrate( m_strInfo[2] );
				Invalidate();
				MainWnd.m_wndGraph.Invalidate();
				MainWnd.m_wndLReferences.Invalidate();
				return;
			}
			break;
	}
	if ( bGraph )
	{
		Invalidate();
		MainWnd.m_wndGraph.Invalidate();
		return;
	}
	if ( bLeft || bRight || bEnter )
		return;
	CWndMenuItem::OnKey( nKey );
}

// ---------------------------------------------------------------- menu
/*virtual*/ void CWndMenuTools::Create( CWnd* pParent, int dwFlags )
{
	CWnd::Create( "CWndMenuTools", dwFlags, CRect( 320 - CWndMenuItem::MarginLeft, 20, 400, 240 ), pParent );
	CSettings::TExtra& e = Settings.Extra;
	if ( e.nMath > Tools::MathCode( 3, 5, 5 ) ) e.nMath = 0;
	if ( e.nMathRes > CSettings::AnalogChannel::_ResolutionMax ) e.nMathRes = CSettings::AnalogChannel::_1V;
	if ( e.nFft > 2 ) e.nFft = 0;
	memset( e.arrRef, 0, sizeof( e.arrRef ) );   // the references are not stored
	m_itmTools.Create( this );
}

/*virtual*/ void CWndMenuTools::OnMessage( CWnd* pSender, int code, uintptr_t data )
{
	if ( code == ToWord('L', 'D') )
	{
		MainWnd.m_wndGraph.ShowWindow( false );
		MainWnd.m_wndLReferences.ShowWindow( false );
		MainWnd.m_wndTReferences.ShowWindow( false );
		return;
	}
	if ( code == ToWord('L', 'E') )
	{
		MainWnd.m_wndGraph.ShowWindow( true );
		MainWnd.m_wndLReferences.ShowWindow( true );
		MainWnd.m_wndTReferences.ShowWindow( true );
		return;
	}
}

// ---------------------------------------------------------------- system
static const char* const s_arrSysIds[CItemSystem::Count] = { "Language", "Bright", "Volume", "Sleep", "Battery" };
static const char* const s_arrSleep[Sleep::Choices] = { "Off", "1 min", "2 min", "5 min", "10 min", "30 min" };
static System::TLanguages s_langs;
static char s_strLang[4];

void CItemSystem::Create( CWnd* pParent )
{
	m_nSel = 0;
	System::FindLanguages( s_langs );
	System::CurrentLanguage( s_strLang );
	CWndMenuItem::Create( NULL, RGB565(b0b0b0), Count * 2, pParent );
}

static char* _Percent( char* p, int v )
{
	if ( v >= 100 ) *p++ = '0' + v / 100;
	if ( v >= 10 ) *p++ = '0' + v / 10 % 10;
	*p++ = '0' + v % 10;
	*p++ = '%';
	*p = 0;
	return p;
}

void CItemSystem::OnPaint()
{
	PaintGrayPanel( this, RGB565(b0b0b0) );
	int x = m_rcClient.left + 12 + MarginLeft - 9;
	int y = m_rcClient.top;
	for ( int i = 0; i < Count; i++ )
	{
		ui16 clr = RGB565(000000);
		if ( HasFocus() && i == m_nSel )
		{
			BIOS::LCD::Bar( x - 2, y, m_rcClient.right - 3, y + 33, RGB565(000000) );
			clr = RGB565(ffffff);
		}
		UI::Print( x, y, clr, RGBTRANS, s_arrSysIds[i] );
		char str[16];
		const char* p = str;
		switch ( i )
		{
			case Language: p = s_strLang; break;
			case Brightness:
				if ( Sleep::Brightness() <= 0 ) p = "SYS";
				else _Percent( str, Sleep::Brightness() );
				break;
			case Volume:
				if ( System::Volume() <= 0 ) p = "Off";
				else _Percent( str, System::Volume() );
				break;
			case SleepTime: p = s_arrSleep[ Sleep::Choice() ]; break;
			default:
			{
				// PC2 / ADC2 (common/battery.h), mV
				int mV = Battery::ReadMv();
				char* q = str;
				if ( mV < 0 ) mV = 0;
				if ( mV > 99999 ) mV = 99999;
				*q++ = '0' + mV / 1000 % 10;
				*q++ = '.';
				*q++ = '0' + mV / 100 % 10;
				*q++ = '0' + mV / 10 % 10;
				*q++ = 'V';
				*q = 0;
				if ( Battery::External( mV ) )
					strcpy( str + 3, "V USB" );    // "4.6V USB": fits the row
				if ( mV >= 10000 ) strcpy( str, CUtils::itoa( mV ) );
				break;
			}
		}
		// the value with arrows when selected
		int vx = x + 8;
		if ( HasFocus() && i == m_nSel )
			vx += UI::Print( vx - 8, y + 16, clr, RGBTRANS, "\x11" );
		vx += UI::Print( vx, y + 16, clr, RGBTRANS, p );
		if ( HasFocus() && i == m_nSel )
			UI::Print( vx, y + 16, clr, RGBTRANS, "\x10" );
		y += 34;
	}
}

void CItemSystem::OnKey( int nKey )
{
	bool bLeft = nKey == BIOS::KEY::Left, bRight = nKey == BIOS::KEY::Right;
	if ( nKey == BIOS::KEY::Up && m_nSel > 0 )
	{
		m_nSel--;
		Invalidate();
		return;
	}
	if ( nKey == BIOS::KEY::Down && m_nSel < Count - 2 )   // Battery: not selectable
	{
		m_nSel++;
		Invalidate();
		return;
	}
	if ( !bLeft && !bRight )
	{
		CWndMenuItem::OnKey( nKey );
		return;
	}
	int d = bRight ? 1 : -1;
	switch ( m_nSel )
	{
		case Language:
		{
			int k = 0;
			for ( int i = 0; i < s_langs.n; i++ )
				if ( strcmp( s_langs.code[i], s_strLang ) == 0 )
					k = i;
			k = ( k + d + s_langs.n ) % s_langs.n;
			if ( strcmp( s_langs.code[k], s_strLang ) == 0 )
				return;
			strcpy( s_strLang, s_langs.code[k] );
			System::SetLanguage( s_strLang );
			// the translation again (scratch: the sample memory, the
			// acquisition starts again), then the whole screen
			int n;
			uint8_t* pScratch = Sampler::Scratch( n );
			Lang::Init( "OSC", pScratch, n );
			memset( pScratch, 0, n );
			Sampler::SetLength( Sampler::Length() );
			CCoreOscilloscope::ConfigureTrigger();
			MainWnd.WindowMessage( CWnd::WmPaint );
			return;
		}
		case Brightness:
		{
			int v = Sleep::Brightness() + d * 10;
			if ( v < 0 ) v = 0;
			if ( v > 100 ) v = 100;
			if ( v == 0 && Sleep::Brightness() == 10 )
				v = 10;     // SYS only at the start (the level of the SYS is not known)
			Sleep::Brightness() = v;
			System::ApplyBrightness();
			break;
		}
		case Volume:
		{
			int v = System::Volume() + d * 10;
			System::Volume() = v < 0 ? 0 : v > 100 ? 100 : v;
			System::Beep( 60 );
			break;
		}
		default:
			Sleep::SetChoice( Sleep::Choice() + d );
			break;
	}
	System::Save();
	Invalidate();
}

/*virtual*/ void CWndMenuSystem::Create( CWnd* pParent, int dwFlags )
{
	CWnd::Create( "CWndMenuSystem", dwFlags, CRect( 320 - CWndMenuItem::MarginLeft, 20, 400, 240 ), pParent );
	m_itmSystem.Create( this );
}

/*virtual*/ void CWndMenuSystem::OnMessage( CWnd* pSender, int code, uintptr_t data )
{
	if ( code == ToWord('L', 'D') )
	{
		MainWnd.m_wndGraph.ShowWindow( false );
		MainWnd.m_wndLReferences.ShowWindow( false );
		MainWnd.m_wndTReferences.ShowWindow( false );
		return;
	}
	if ( code == ToWord('L', 'E') )
	{
		MainWnd.m_wndGraph.ShowWindow( true );
		MainWnd.m_wndLReferences.ShowWindow( true );
		MainWnd.m_wndTReferences.ShowWindow( true );
		return;
	}
}
