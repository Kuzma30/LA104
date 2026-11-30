#pragma once
#include <Framework.h>
#include <Settings.h>

// LA104: tab Tools
//   Math     X op Y of A = CH1, B = CH2, R1..R4 (references), + - *, in
//            volts: Left / Right changes the field in [ ], F4 the next field
//   Math V/d scale of the math trace (V/div, for A*B V^2/div)
//   FFT      Off, CH1, CH2: spectrum of 1024 samples from the screen start
//            (256 with the buffer Buf:Scr), the peak interpolated between bins
//   R1..R4   Off / CH1 / CH2 / CH3 / CH4; Enter stores the whole buffer of
//            that channel (analog in volts: shown at the V/div and position
//            of its channel now, at its time scale; operands of Math)
//   Save     Left / Right CSV / BMP; Enter saves the samples to WAVnnn.CSV
//            or the screen to SCRnnn.BMP
//   Zero     Enter twice: zero calibration of CH1 / CH2 for all V/div
//            (inputs disconnected or grounded), stored in MINICAL.CFG

// one menu item with all six tools (RAM: one window instead of six);
// Up / Down move between the tools inside it
class CItemTools : public CWndMenuItem
{
public:
	enum { Math, MathRes, Fft, Ref1, Ref2, Ref3, Ref4, Save, Zero, Count };
	int m_nSel;
	int m_nField;            // Math: 0 X, 1 op, 2 Y
	bool m_bBmp;             // Save: BMP (else CSV)
	int m_nRefErr;           // the reference that did not fit (-1 none)
	char m_strInfo[3][32];   // result of the last save (CSV, BMP), calibration
	bool m_bArmed;           // Zero: first Enter asks, the second runs
	void Create( CWnd* pParent );
	virtual void OnPaint() override;
	virtual void OnKey( int nKey ) override;
};

// LA104: tab System (system.h, shared with the logic analyzer)
//   Language    EN or a directory of LANG/ (LANG.CFG), the texts change at once
//   Brightness  SYS (as set at power up), 10..100 %
//   Volume      of the beeper, Off, 10..100 % (a test beep)
//   Sleep       Off, 1, 2, 5, 10, 30 minutes without keys and signal
// brightness, volume, sleep: SYSTEM.CFG
class CItemSystem : public CWndMenuItem
{
public:
	// Battery: the voltage the SYS reports (read only)
	enum { Language, Brightness, Volume, SleepTime, Battery, Count };
	int m_nSel;
	void Create( CWnd* pParent );
	virtual void OnPaint() override;
	virtual void OnKey( int nKey ) override;
};

class CWndMenuSystem : public CWnd
{
public:
	CItemSystem m_itmSystem;

	virtual void Create( CWnd* pParent, int dwFlags );
	virtual void OnMessage( CWnd* pSender, int code, uintptr_t data ) override;
};

class CWndMenuTools : public CWnd
{
public:
	CItemTools m_itmTools;

	virtual void Create( CWnd* pParent, int dwFlags );
	virtual void OnMessage( CWnd* pSender, int code, uintptr_t data ) override;
};

namespace Tools
{
	// 4 references R1..R4: the samples of the whole buffer of a channel
	// (CH1 / CH2 raw ADC with the scale in volts, CH3 / CH4 one bit) in a
	// shared pool; a buffer that does not fit is kept with every 2nd, 4th ..
	// sample (the whole time, coarser)
	enum { Refs = 4, PoolSize = 9216 };
	struct TRef
	{
		bool bValid;
		uint8_t nCh;            // 0 CH1, 1 CH2, 2 CH3, 3 CH4: its scale / position show it
		uint8_t nStep;          // 1, 2, 4 ..: every nStep-th sample kept
		uint16_t nOffset, nBytes;   // in the pool
		int nFirst, nCount;     // buffer indices with samples
		float fA, fB;           // analog: volts = fA + fB * raw (probe included)
		float fDt;              // seconds per sample (of the buffer)
	};
	extern TRef arrRefs[Refs];
	extern const uint16_t arrRefColor[Refs];

	// before a paint: the ratio of the sample periods now / stored
	void RefBegin();
	// the reference at the buffer index nIndex of now: analog in volts,
	// digital 0 / 1
	bool RefValue( int nSlot, int nIndex, float& fValue );
	bool RefShown( int nSlot );
	int RefFree();                       // bytes of the pool not used

	// math: operands 0 A (CH1), 1 B (CH2), 2..5 R1..R4; ops 1 +, 2 -, 3 *
	// (Settings.Extra.nMath = 0 off, else 1 + (op - 1) * 36 + x * 6 + y)
	enum { MathOperands = 6 };
	inline int MathOp( int n ) { return n ? 1 + ( n - 1 ) / 36 : 0; }
	inline int MathX( int n ) { return n ? ( n - 1 ) / 6 % 6 : 0; }
	inline int MathY( int n ) { return n ? ( n - 1 ) % 6 : 1; }
	inline int MathCode( int op, int x, int y ) { return op ? 1 + ( op - 1 ) * 36 + x * 6 + y : 0; }
	void MathText( int nMath, char* str );

	bool SaveCsv( char* pName );        // pName gets the file name
	bool SaveBmp( char* pName );
	// false: no samples or no room in the pool
	bool StoreRef( int nSlot, int nCh );

	// zero of CH1 / CH2 for every V/div: the ADC value of 0 V at two
	// positions gives the offset curve (Calibrator Q); K is kept
	bool ZeroCalibrate( char* strResult );   // strResult: 32 bytes (UTF-8)
	bool LoadCalibration();             // at start, false: defaults kept
}
