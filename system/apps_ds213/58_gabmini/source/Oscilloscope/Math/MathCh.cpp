#include "MathCh.h"
#include <Oscilloscope/Tools/MenuTools.h>
#include <MainWnd.h>

namespace MathCh
{
	static const char* const s_arrOp[OpCount] = { "Off", "A", "A+B+C", "A-B+C", "B-A+C", "A*B+C", "A*B*C",
		"A/B+C", "min+C", "max+C", "A>B+C", "A<B+C", "F(A)+C", "F(A)/B+C" };
	static const char* const s_arrOperand[OperandCount] = { "CH1", "CH2", "R1", "R2", "R3", "R4", "K" };

	// FIR: coefficients * 256, the raw values of A (ring); in .bss_hi
	__attribute__((section(".bss_hi"), aligned(4))) static int16_t s_arrCoef[MaxTaps];
	__attribute__((section(".bss_hi"), aligned(4))) static uint8_t s_arrRing[MaxTaps];
	static int s_nTaps = 0;
	static int s_nCoefSum = 0;          // sum of the coefficients * 256
	static int s_nRingPos = 0, s_nLastIndex = -0x7fffffff;
	static bool s_bTried = false;

	// volts = fA + fB * raw of CH1 / CH2 now
	static float s_arrA[2], s_arrB[2];

	const char* OpName( int nOp ) { return nOp >= 0 && nOp < OpCount ? s_arrOp[nOp] : "?"; }
	const char* OperandName( int nOperand ) { return nOperand >= 0 && nOperand < OperandCount ? s_arrOperand[nOperand] : "?"; }

	bool Uses( int nOp, int nWhich )
	{
		switch ( nOp )
		{
			case Off: return false;
			case OpA: return nWhich == 0;
			case FirAdd: return nWhich != 1;
			default: return true;
		}
	}

	bool NeedsRef( int nRef )
	{
		int nOp = Settings.Extra.nMath;
		const uint8_t arr[3] = { Settings.Extra.nMathA, Settings.Extra.nMathB, Settings.Extra.nMathC };
		for ( int k = 0; k < 3; k++ )
			if ( Uses( nOp, k ) && arr[k] == OR1 + nRef )
				return true;
		return false;
	}

	void Begin( CSettings::Calibrator::FastCalc& fc1, CSettings::Calibrator::FastCalc& fc2 )
	{
		float fP1 = CSettings::AnalogChannel::pfValueProbe[ Settings.CH1.Probe ];
		float fP2 = CSettings::AnalogChannel::pfValueProbe[ Settings.CH2.Probe ];
		s_arrA[0] = fc1.Q * fc1.fMultiplier / 65536.0f * fP1;
		s_arrB[0] = fc1.K * fc1.fMultiplier / 65536.0f * fP1;
		s_arrA[1] = fc2.Q * fc2.fMultiplier / 65536.0f * fP2;
		s_arrB[1] = fc2.K * fc2.fMultiplier / 65536.0f * fP2;
		s_nLastIndex = -0x7fffffff;
	}

	// the first use of F(A): the file, a sample one when there is none
	// (from the menu, not from the paint: the file needs a sector buffer)
	void FirPrepare()
	{
		int nOp = Settings.Extra.nMath;
		if ( ( nOp == FirAdd || nOp == FirDivAdd ) && !s_nTaps && !s_bTried )
		{
			s_bTried = true;
			if ( !FirLoad() )
			{
				FirSample();
				FirLoad();
			}
		}
	}

	// the operand at the index: volts (K: the constant, digital: 0 / 1)
	static bool Operand( int nOperand, uint32_t nSample, const float* arrRefV, const bool* arrRefHave, float& v )
	{
		switch ( nOperand )
		{
			case OCh1:
			case OCh2:
			{
				if ( nSample == BIOS::ADC::NoData )
					return false;
				int ch = nOperand - OCh1;
				v = s_arrA[ch] + s_arrB[ch] * ( ( nSample >> ( ch * 8 ) ) & 0xff );
				return true;
			}
			case OK:
				v = Settings.Extra.nMathK * 0.01f;
				return true;
			default:
			{
				int r = nOperand - OR1;
				if ( !arrRefHave[r] )
					return false;
				v = arrRefV[r];
				return true;
			}
		}
	}

	// raw value of the operand at a buffer index and its scale (volts = fA + fB * raw)
	static bool Raw( int nOperand, int nIndex, int& nRaw )
	{
		if ( nOperand == OCh1 || nOperand == OCh2 )
		{
			uint32_t s = Sampler::GetAt( nIndex );
			if ( s == BIOS::ADC::NoData )
				return false;
			nRaw = ( s >> ( ( nOperand - OCh1 ) * 8 ) ) & 0xff;
			return true;
		}
		if ( nOperand >= OR1 && nOperand <= OR4 )
			return Tools::RefRaw( nOperand - OR1, nIndex, nRaw );
		nRaw = 0;
		return true;
	}

	static void Scale( int nOperand, float& fA, float& fB )
	{
		fA = 0; fB = 1;
		if ( nOperand == OCh1 || nOperand == OCh2 )
		{
			fA = s_arrA[nOperand - OCh1];
			fB = s_arrB[nOperand - OCh1];
		} else
		if ( nOperand >= OR1 && nOperand <= OR4 )
			Tools::RefScale( nOperand - OR1, fA, fB );
		else
		{
			fA = Settings.Extra.nMathK * 0.01f;
			fB = 0;
		}
	}

	// FIR of A at the index: the raw values in a ring, refilled when the
	// index does not follow the last one (time scaled, first column); the
	// samples before the buffer repeat its first one
	static bool Fir( int nIndex, float& v )
	{
		if ( !s_nTaps )
			return false;
		int nOperand = Settings.Extra.nMathA;
		int nRaw;
		if ( nIndex == s_nLastIndex + 1 )
		{
			if ( !Raw( nOperand, nIndex, nRaw ) )
				return false;
			s_arrRing[s_nRingPos] = (uint8_t)nRaw;
			if ( ++s_nRingPos == s_nTaps ) s_nRingPos = 0;
		} else
		{
			int nFirst = -1;
			for ( int i = 0; i < s_nTaps; i++ )
			{
				int j = nIndex - s_nTaps + 1 + i;
				if ( j < 0 || !Raw( nOperand, j, nRaw ) )
				{
					// before the samples: the first one that exists
					if ( nFirst < 0 )
					{
						int k = j < 0 ? 0 : j;
						while ( k <= nIndex && !Raw( nOperand, k, nFirst ) ) k++;
						if ( k > nIndex ) return false;
					}
					nRaw = nFirst;
				}
				s_arrRing[i] = (uint8_t)nRaw;
			}
			s_nRingPos = 0;
			if ( !Raw( nOperand, nIndex, nRaw ) )
				return false;
		}
		s_nLastIndex = nIndex;
		// coefficient 0 to the newest sample
		int32_t nSum = 0;
		int p = s_nRingPos;
		for ( int i = 0; i < s_nTaps; i++ )
		{
			if ( --p < 0 ) p = s_nTaps - 1;
			nSum += s_arrCoef[i] * ( (int)s_arrRing[p] - 128 );
		}
		float fA, fB;
		Scale( nOperand, fA, fB );
		// sum c * (fA + fB * raw) = fA * sum c + fB * (sum c * (raw - 128) + 128 * sum c)
		v = ( fA * s_nCoefSum + fB * ( nSum + 128.0f * s_nCoefSum ) ) / 256.0f;
		return true;
	}

	bool At( int nIndex, uint32_t nSample, const float* arrRefV, const bool* arrRefHave, float& fValue )
	{
		int nOp = Settings.Extra.nMath;
		const uint8_t arrOps[3] = { Settings.Extra.nMathA, Settings.Extra.nMathB, Settings.Extra.nMathC };
		float v[3] = { 0, 0, 0 };
		for ( int k = 0; k < 3; k++ )
		{
			if ( !Uses( nOp, k ) || ( k == 0 && ( nOp == FirAdd || nOp == FirDivAdd ) ) )
				continue;
			if ( !Operand( arrOps[k], nSample, arrRefV, arrRefHave, v[k] ) )
				return false;
		}
		float a = v[0], b = v[1], c = v[2];
		switch ( nOp )
		{
			case OpA: fValue = a; break;
			case AddAdd: fValue = a + b + c; break;
			case SubAdd: fValue = a - b + c; break;
			case RSubAdd: fValue = b - a + c; break;
			case MulAdd: fValue = a * b + c; break;
			case MulMul: fValue = a * b * c; break;
			case DivAdd:
				if ( b > -1e-6f && b < 1e-6f ) return false;
				fValue = a / b + c; break;
			case MinAB: fValue = ( a < b ? a : b ) + c; break;
			case MaxAB: fValue = ( a > b ? a : b ) + c; break;
			// 1 V when true (one division at 1 V/div)
			case Greater: fValue = ( a > b ? 1.0f : 0.0f ) + c; break;
			case Less: fValue = ( a < b ? 1.0f : 0.0f ) + c; break;
			case FirAdd:
			case FirDivAdd:
				if ( !Fir( nIndex, a ) ) return false;
				if ( nOp == FirAdd ) { fValue = a + c; break; }
				if ( b > -1e-6f && b < 1e-6f ) return false;
				fValue = a / b + c;
				break;
			default: return false;
		}
		return true;
	}

	// ------------------------------------------------------------ file
	static int s_nFilePos, s_nFileLen;
	static uint8_t* s_pSector;

	// the next number of the file (lines with # are comments); false: end
	static bool NextNumber( float& f )
	{
		char str[24];
		while ( true )
		{
			// a line
			int n = 0;
			bool bAny = false;
			while ( true )
			{
				if ( s_nFilePos >= s_nFileLen )
				{
					if ( !bAny ) return false;
					break;
				}
				if ( ( s_nFilePos & 511 ) == 0 && s_nFilePos > 0 )
					if ( BIOS::FAT::Read( s_pSector ) != BIOS::FAT::EOk ) return false;
				char ch = (char)s_pSector[s_nFilePos & 511];
				s_nFilePos++;
				bAny = true;
				if ( ch == '\n' ) break;
				if ( n < (int)sizeof( str ) - 1 ) str[n++] = ch;
			}
			str[n] = 0;
			char* p = str;
			while ( *p == ' ' || *p == '\t' ) p++;
			if ( *p == '#' || *p == 0 || *p == '\r' ) continue;
			// sign, integer part, decimals
			bool bNeg = *p == '-';
			if ( *p == '-' || *p == '+' ) p++;
			float v = 0, d = 0;
			bool bDigit = false;
			for ( ; *p; p++ )
			{
				if ( *p >= '0' && *p <= '9' )
				{
					bDigit = true;
					if ( d ) { v += ( *p - '0' ) * d; d *= 0.1f; }
					else v = v * 10 + ( *p - '0' );
				} else
				if ( ( *p == '.' || *p == ',' ) && !d ) d = 0.1f;
				else break;
			}
			if ( !bDigit ) continue;
			f = bNeg ? -v : v;
			return true;
		}
	}

	bool FirLoad()
	{
		// the sector: the averaging buffer of the graph (the stack is short)
		uint8_t* sector = MainWnd.m_wndGraph.GetScratch();
		s_nTaps = 0;
		if ( BIOS::FAT::Open( "FILTER.TXT", BIOS::FAT::IoRead ) != BIOS::FAT::EOk )
			return false;
		s_nFileLen = BIOS::FAT::GetFileSize();
		s_nFilePos = 0;
		s_pSector = sector;
		bool bOk = BIOS::FAT::Read( sector ) == BIOS::FAT::EOk;
		float f;
		int n = 0;
		if ( bOk && NextNumber( f ) && f >= 1 && f <= MaxTaps )
		{
			int nCount = (int)f;
			s_nCoefSum = 0;
			for ( n = 0; n < nCount && NextNumber( f ); n++ )
			{
				if ( f < -128 ) f = -128;
				if ( f > 127.99f ) f = 127.99f;
				s_arrCoef[n] = (int16_t)( f * 256 + ( f < 0 ? -0.5f : 0.5f ) );
				s_nCoefSum += s_arrCoef[n];
			}
			if ( n != nCount ) n = 0;
		}
		BIOS::FAT::Close();
		MainWnd.m_wndGraph.ClearAverage();
		s_nTaps = n;
		s_nLastIndex = -0x7fffffff;
		return n > 0;
	}

	int FirTaps()
	{
		return s_nTaps;
	}

	void FirSample()
	{
		static const char strSample[] =
			"# DS203 FIR filter file (LA104 oscilloscope, tab Math, F(A))\n"
			"# Name: simple derivation\n"
			"# Lines with # are comments. The filter length 1..255:\n"
			"2\n"
			"# The coefficients -128 .. 127 (decimals allowed, e.g. 0.25),\n"
			"# the first one to the newest sample:\n"
			"1\n"
			"-1\n";
		uint8_t* sector = MainWnd.m_wndGraph.GetScratch();
		memset( sector, 0, BIOS::FAT::SectorSize );
		memcpy( sector, strSample, sizeof( strSample ) - 1 );
		if ( BIOS::FAT::Open( "FILTER.TXT", BIOS::FAT::IoWrite ) == BIOS::FAT::EOk )
		{
			BIOS::FAT::Write( sector );
			BIOS::FAT::Close( sizeof( strSample ) - 1 );
		}
		MainWnd.m_wndGraph.ClearAverage();
	}
}
