#include "MenuMask.h"
#include <MainWnd.h>

static const char* const s_arrMaskIds[CItemMask::Count] = { "Src", "Reset", "Coll", "Exp", "Blur", "Action", "Show", "Pass", "Fail" };
static const uint8_t s_arrMaskRows[CItemMask::Count] = { 1, 1, 1, 1, 1, 2, 1, 2, 2 };
static const char* const s_arrMaskAction[Mask::ActionCount] = { "None", "Beep", "Beep+Stop", "Stop" };

void CItemMask::Create( CWnd* pParent )
{
	m_nSel = 0;
	int nRows = 0;
	for ( int i = 0; i < Count; i++ )
		nRows += s_arrMaskRows[i];
	CWndMenuItem::Create( NULL, RGB565(b0b0b0), nRows, pParent );
}

static void _Count( uint32_t n, char* str )
{
	char tmp[12];
	int i = 0;
	do { tmp[i++] = '0' + n % 10; n /= 10; } while ( n );
	while ( i ) *str++ = tmp[--i];
	*str = 0;
}

void CItemMask::OnPaint()
{
	PaintGrayPanel( this, RGB565(b0b0b0) );
	int x = m_rcClient.left + 12 + MarginLeft - 9;
	int y = m_rcClient.top;
	const CSettings::TExtra& e = Settings.Extra;
	for ( int i = 0; i < Count; i++ )
	{
		int h = s_arrMaskRows[i] * 17;
		bool bSel = HasFocus() && i == m_nSel;
		ui16 clr = RGB565(000000);
		if ( bSel )
		{
			BIOS::LCD::Bar( x - 2, y, m_rcClient.right - 3, y + h - 1, RGB565(000000) );
			clr = RGB565(ffffff);
		}
		int w = UI::Print( x, y, clr, RGBTRANS, s_arrMaskIds[i] );
		char str[12];
		const char* p = str;
		str[0] = 0;
		switch ( i )
		{
			case Source: p = e.nMaskSrc ? "CH2" : "CH1"; break;
			case Reset: p = Mask::Valid() ? "F4" : "F4 !"; break;
			case Collect: p = Mask::Collecting() ? "On" : "Off"; break;
			case Expand: case Blur: p = "-/+"; break;
			case Action: p = s_arrMaskAction[ e.nMaskAction ]; break;
			case Show: p = e.nMaskShow ? "On" : "Off"; break;
			case Pass: _Count( Mask::Passed(), str ); break;
			case Fail:
				_Count( Mask::Failed(), str );
				if ( Mask::Failed() && !bSel ) clr = RGB565(c00000);
				break;
		}
		if ( s_arrMaskRows[i] == 2 )
			UI::Print( x + 8, y + 16, clr, RGBTRANS, p );
		else
			UI::Print( x + w + 8, y, clr, RGBTRANS, p );
		y += h;
	}
}

void CItemMask::OnKey( int nKey )
{
	bool bLeft = nKey == BIOS::KEY::Left, bRight = nKey == BIOS::KEY::Right;
	bool bEnter = nKey == BIOS::KEY::Enter;
	CSettings::TExtra& e = Settings.Extra;
	bool bGraph = false;
	int d = bRight ? 1 : bLeft ? -1 : 0;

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
		case Source:
			if ( d )
			{
				e.nMaskSrc = !e.nMaskSrc;
				Mask::Clear();   // the envelope belongs to the other channel
				bGraph = true;
			}
			break;
		case Reset:
			if ( bEnter )
			{
				Mask::Reset();
				bGraph = true;
			}
			break;
		case Collect:
			if ( d || bEnter )
			{
				Mask::SetCollect( !Mask::Collecting() );
				bGraph = true;
			}
			break;
		case Expand:
			if ( d && Mask::Valid() )
			{
				Mask::Expand( d );
				bGraph = true;
			}
			break;
		case Blur:
			if ( d && Mask::Valid() )
			{
				Mask::Blur( d );
				bGraph = true;
			}
			break;
		case Action:
			if ( d )
			{
				e.nMaskAction = ( e.nMaskAction + d + Mask::ActionCount ) % Mask::ActionCount;
				bGraph = true;
			}
			break;
		case Show:
			if ( d )
			{
				e.nMaskShow = !e.nMaskShow;
				bGraph = true;
			}
			break;
		case Pass: case Fail:
			if ( bEnter )
			{
				Mask::ResetStats();
				bGraph = true;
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

/*virtual*/ void CWndMenuMask::Create( CWnd* pParent, int dwFlags )
{
	CWnd::Create( "CWndMenuMask", dwFlags | CWnd::WsListener, CRect( 320 - CWndMenuItem::MarginLeft, 20, 400, 240 ), pParent );
	CSettings::TExtra& e = Settings.Extra;
	if ( e.nMaskSrc > 1 ) e.nMaskSrc = 0;
	if ( e.nMaskAction >= Mask::ActionCount ) e.nMaskAction = 0;
	m_itmMask.Create( this );
}

/*virtual*/ void CWndMenuMask::OnMessage( CWnd* pSender, int code, uintptr_t data )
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
	// new waveform: the counters
	if ( pSender == NULL && code == WmBroadcast && data == ToWord('d', 'g') && IsVisible() && Mask::Valid() )
		m_itmMask.Invalidate();
}
