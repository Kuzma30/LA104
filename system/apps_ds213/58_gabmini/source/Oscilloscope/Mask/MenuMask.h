#pragma once
#include <Framework.h>
#include <Settings.h>
#include "Mask.h"

// LA104: tab Mask (gabonator/DS203 Oscilloscope/Mask), the mask test
//   Src      the source: CH1 / CH2
//   Reset    F4: the envelope is the trace now (the counters cleared)
//   Coll     collect On: every capture widens the envelope (no test)
//   Exp      expand, Left / Right: the envelope narrower / wider by 1 unit
//            (1/32 div)
//   Blur     Left / Right: narrower / wider by the neighbour columns
//   Action   on a fail: None, Beep, Beep+Stop, Stop
//   Show     the envelope on the graph
//   Pass, Fail  counters of the tested captures, F4: cleared
class CItemMask : public CWndMenuItem
{
public:
	enum { Source, Reset, Collect, Expand, Blur, Action, Show, Pass, Fail, Count };
	int m_nSel;
	void Create( CWnd* pParent );
	virtual void OnPaint() override;
	virtual void OnKey( int nKey ) override;
};

class CWndMenuMask : public CWnd
{
public:
	CItemMask m_itmMask;
	virtual void Create( CWnd* pParent, int dwFlags );
	virtual void OnMessage( CWnd* pSender, int code, uintptr_t data ) override;
};
