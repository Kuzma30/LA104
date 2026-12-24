#ifndef __ITEMGENOFFSET_H__
#define __ITEMGENOFFSET_H__

// the voltage of the DC level: the DAC calibration of MiniCal
#include "../../../../common/daccal.h"

class CItemOffset : public CWndMenuItem
{
	int m_nLevel;       // 0..0x10000
	bool m_bDc;

public:
	virtual void Create(const char* pszId, ui16 clr, ui8 rows, CWnd *pParent)
	{
		m_nLevel = 0x8000;
		m_bDc = false;
		CWndMenuItem::Create(pszId, clr, rows, pParent);
	}

	// In DC mode the offset is the output level: finer steps, shown in volts
	void SetDcMode(bool bDc)
	{
		if ( m_bDc == bDc )
			return;
		m_bDc = bDc;
		m_pszId = bDc ? "Level" : "Offset";
		Invalidate();
	}

	virtual void OnKey(int nKey) override
	{
		int nNew = m_nLevel;
		int nDir = nKey == BIOS::KEY::Right ? 1 : nKey == BIOS::KEY::Left ? -1 : 0;
		if ( nDir && m_bDc )
		{
			// 10 mV steps
			int nMv = DacCal::Mv( m_nLevel ) + 5;
			nNew = DacCal::LevelOf( nMv - nMv % 10 + nDir * 10 );
		} else
		if ( nDir )
			nNew = ( ( m_nLevel * 100 + 0x8000 ) / 0x10000 + nDir * 5 ) * 0x10000 / 100;
		if ( nNew < 0 )
			nNew = 0;
		if ( nNew > 0x10000 )
			nNew = 0x10000;
		if ( nNew != m_nLevel )
		{
			m_nLevel = nNew;
			Invalidate();
			SendMessage(m_pParent, ToWord('i', 'u'), 0);
		}
		CWndMenuItem::OnKey( nKey );
	}

	virtual void OnPaint()
	{
		CWndMenuItem::OnPaint();
		int x = m_rcClient.left + 12 + 16;
		int y = m_rcClient.top + 16;
		if ( m_bDc )
		{
			int nMv = DacCal::Mv( m_nLevel );
			if ( nMv < 0 )
				nMv = 0;
			BIOS::LCD::Printf( x, y, RGB565(000000), RGBTRANS, "%d.%03dV", nMv / 1000, nMv % 1000 );
		} else
			BIOS::LCD::Printf( x, y, RGB565(000000), RGBTRANS, "%d%%", ( m_nLevel * 100 + 0x8000 ) / 0x10000 );
	}

	// 0.0 .. 2.0 (2.0 = 100 %), scale kept for existing callers
	float GetOffset()
	{
		return m_nLevel / 32768.0f;
	}
	void SetOffset(float fValue)
	{
		m_nLevel = (int)(fValue * 32768.0f + 0.5f);
		if ( m_nLevel < 0 )
			m_nLevel = 0;
		if ( m_nLevel > 0x10000 )
			m_nLevel = 0x10000;
	}

};

#endif
