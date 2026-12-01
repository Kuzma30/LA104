#pragma once
#include <Framework.h>
#include <Settings.h>

// LA104: the math trace (tab Math), as in gabonator/DS203 Oscilloscope/Math:
// an operator of three operands A, B, C. Operands: CH1, CH2 (volts), the
// references R1..R4 (Tools, analog in volts, digital 0 / 1) and the constant
// K. FIR(A): a filter of up to 255 coefficients from FILTER.TXT (created
// with a sample filter when missing), applied to the operand A.
namespace MathCh
{
	enum EOp { Off, OpA, AddAdd, SubAdd, RSubAdd, MulAdd, MulMul, DivAdd, MinAB, MaxAB,
		Greater, Less, FirAdd, FirDivAdd, OpCount };
	enum EOperand { OCh1, OCh2, OR1, OR2, OR3, OR4, OK, OperandCount };
	enum { MaxTaps = 255 };

	const char* OpName( int nOp );
	const char* OperandName( int nOperand );
	// the operand A, B or C (0..2) is used by the operator
	bool Uses( int nOp, int nWhich );
	// a reference R1..R4 (0..3) is needed by the math
	bool NeedsRef( int nRef );

	// before a paint: the scales of CH1 / CH2 (fast calibration), the FIR
	void Begin( CSettings::Calibrator::FastCalc& fc1, CSettings::Calibrator::FastCalc& fc2 );
	// the math at the buffer index (the sample of this index, the values of
	// the references there); false: an operand has no value here
	bool At( int nIndex, uint32_t nSample, const float* arrRefV, const bool* arrRefHave, float& fValue );

	// FILTER.TXT: lines of numbers (# comments): the count, then the
	// coefficients (decimals allowed, -128 .. 127); false: no file / error
	bool FirLoad();
	int FirTaps();      // 0: not loaded
	void FirSample();   // writes the sample filter (a derivation: 1, -1)
	void FirPrepare();  // F(A) chosen: the file loaded once (from the menu)
}
