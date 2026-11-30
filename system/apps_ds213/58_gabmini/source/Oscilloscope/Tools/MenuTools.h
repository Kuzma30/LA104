#pragma once
#include <Framework.h>
#include <Settings.h>

// LA104: tab Tools
//   Math     Off, A+B, A-B, B-A, A*B, A+R, A-R, R-A, A*R, B+R, B-R, R-B, B*R
//            (A = CH1, B = CH2, R = the reference, in volts), Left / Right
//   Math V/d scale of the math trace (V/div, for A*B V^2/div)
//   FFT      Off, CH1, CH2: spectrum of 1024 samples from the screen start
//            (256 with the buffer Buf:Scr), the peak interpolated between bins
//   Ref      Off / CH1 / CH2; Enter stores the whole buffer of that channel
//            as the reference (in volts: shown at the V/div and position of
//            its channel now, at its time scale; also an operand of Math)
//   CSV      Enter saves the samples to WAVnnn.CSV
//   BMP      Enter saves the screen to SCRnnn.BMP
//   Zero     Enter twice: zero calibration of CH1 / CH2 for all V/div
//            (inputs disconnected or grounded), stored in MINICAL.CFG

// one menu item with all six tools (RAM: one window instead of six);
// Up / Down move between the tools inside it
class CItemTools : public CWndMenuItem
{
public:
	enum { Math, MathRes, Fft, Ref, Csv, Bmp, Zero, Count };
	int m_nSel;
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
	// the reference: the samples of the whole buffer of a channel (raw ADC)
	// and their scale when stored
	enum { RefLen = Sampler::Samples };
	struct TRef
	{
		bool bValid;
		uint8_t nCh;            // 0 CH1, 1 CH2: its V/div and position show it
		int nFirst, nCount;     // buffer indices with samples
		float fA, fB;           // volts = fA + fB * raw (probe included)
		float fDt;              // seconds per sample
	};
	extern TRef Ref;
	extern uint8_t arrRef[RefLen];

	// before a paint: the ratio of the sample periods now / stored
	void RefBegin();
	// the reference at the buffer index nIndex of now, in volts
	bool RefVolts( int nIndex, float& fVolts );
	bool RefShown();

	bool SaveCsv( char* pName );        // pName gets the file name
	bool SaveBmp( char* pName );
	void StoreRef( int nCh );

	// zero of CH1 / CH2 for every V/div: the ADC value of 0 V at two
	// positions gives the offset curve (Calibrator Q); K is kept
	bool ZeroCalibrate( char* strResult );   // strResult: 32 bytes (UTF-8)
	bool LoadCalibration();             // at start, false: defaults kept
}
