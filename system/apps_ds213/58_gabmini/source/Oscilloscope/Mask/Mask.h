#pragma once
#include <Framework.h>
#include <Settings.h>

// LA104: mask test (tab Mask), as in gabonator/DS203 Oscilloscope/Mask: an
// envelope (low, high) of a channel for each column of the screen in the
// calibrated units of the graph (0..255 = 8 divisions). Reset: the envelope
// is the trace now; Collect: every capture widens it; Expand / Blur: wider
// (or narrower) up and down / to the neighbour columns. Each new capture is
// tested: a sample outside the envelope is a fail (beep / stop).
namespace Mask
{
	enum { Columns = 300 };   // the graph without the full screen (CWndGraph::MaxX)
	enum EAction { None, Beep, BeepStop, Stop, ActionCount };

	bool Valid();
	int Cols();             // columns of the envelope (the graph width at Reset)
	void Envelope( int x, int& nLow, int& nHigh );   // 0..255
	void Reset();           // from the trace now (false: no samples)
	void Expand( int d );   // +-1 unit up and down
	void Blur( int d );     // +1: max / min of the neighbours, -1: back
	void Clear();
	bool Collecting();
	void SetCollect( bool b );

	// after a complete capture: test (or collect); true: failed
	bool OnCapture();
	uint32_t Passed();
	uint32_t Failed();
	void ResetStats();
	// the last failed capture: the column of the first sample outside
	int LastFailX();
}
