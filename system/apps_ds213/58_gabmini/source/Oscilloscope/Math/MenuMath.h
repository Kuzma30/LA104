#pragma once
#include <Framework.h>
#include <Settings.h>
#include "MathCh.h"

// LA104: tab Math (gabonator/DS203 Oscilloscope/Math): the math trace
//   Math     the operator: Off, A, A+B+C, A-B+C, B-A+C, A*B+C, A*B*C, A/B+C,
//            min(A,B)+C, max(A,B)+C, A>B+C, A<B+C (1 V when true),
//            F(A)+C, F(A)/B+C (F: the FIR filter of FILTER.TXT)
//   A, B, C  operands: CH1, CH2, R1..R4 (references, tab Tools), K
//   K        the constant in volts, Left / Right, F4: the step 0.01 / 0.1 / 1 V
//   V/d      the scale of the math trace
//   FIR      F4 loads FILTER.TXT (a sample derivation filter is written when
//            the file is missing), the number of coefficients
class CItemMath : public CWndMenuItem
{
public:
	enum { Op, A, B, C, K, Res, Fir, Count };
	int m_nSel;
	int m_nStep;          // K: 0 0.01, 1 0.1, 2 1 V
	char m_strFir[12];
	void Create( CWnd* pParent );
	virtual void OnPaint() override;
	virtual void OnKey( int nKey ) override;
};

class CWndMenuMath : public CWnd
{
public:
	CItemMath m_itmMath;
	virtual void Create( CWnd* pParent, int dwFlags );
	virtual void OnMessage( CWnd* pSender, int code, uintptr_t data ) override;
};
