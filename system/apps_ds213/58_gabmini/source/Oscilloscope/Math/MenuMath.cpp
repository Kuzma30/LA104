#include "MenuMath.h"
#include <MainWnd.h>

static const char* const s_arrMathIds[CItemMath::Count] = { "Math", "A", "B", "C", "K", "V/d", "FIR F4" };
static const uint8_t s_arrMathRows[CItemMath::Count] = { 2, 1, 1, 1, 2, 1, 2 };

void CItemMath::Create( CWnd* pParent )
{
	m_nSel = 0;
	m_nStep = 1;
	m_strFir[0] = 0;
	int nRows = 0;
	for ( int i = 0; i < Count; i++ )
		nRows += s_arrMathRows[i];
	CWndMenuItem::Create( NULL, RGB565(b0b0b0), nRows, pParent );
}

static void _Volts( int n, char* str )
{
	// 10 mV units: -12.34
	if ( n < 0 ) { *str++ = '-'; n = -n; }
	int nInt = n / 100, nDec = n % 100;
	if ( nInt >= 10 ) *str++ = '0' + nInt / 10;
	*str++ = '0' + nInt % 10;
	*str++ = '.';
	*str++ = '0' + nDec / 10;
	*str++ = '0' + nDec % 10;
	*str++ = 'V';
	*str = 0;
}

void CItemMath::OnPaint()
{
	PaintGrayPanel( this, RGB565(b0b0b0) );
	int x = m_rcClient.left + 12 + MarginLeft - 9;
	int y = m_rcClient.top;
	const CSettings::TExtra& e = Settings.Extra;
	for ( int i = 0; i < Count; i++ )
	{
		int h = s_arrMathRows[i] * 17;
		bool bSel = HasFocus() && i == m_nSel;
		bool bUsed = i == Op || i == Fir || e.nMath != MathCh::Off;
		if ( i >= A && i <= C )
			bUsed = MathCh::Uses( e.nMath, i - A );
		ui16 clr = bUsed ? RGB565(000000) : RGB565(606060);
		if ( bSel )
		{
			BIOS::LCD::Bar( x - 2, y, m_rcClient.right - 3, y + h - 1, RGB565(000000) );
			clr = bUsed ? RGB565(ffffff) : RGB565(a0a0a0);
		}
		const char* pLabel = s_arrMathIds[i];
		if ( i == K )
			pLabel = m_nStep == 0 ? "K .01" : m_nStep == 1 ? "K 0.1" : "K 1";
		int w = UI::Print( x, y, clr, RGBTRANS, pLabel );
		char str[12];
		const char* p = str;
		switch ( i )
		{
			case Op: p = MathCh::OpName( e.nMath ); break;
			case A: p = MathCh::OperandName( e.nMathA ); break;
			case B: p = MathCh::OperandName( e.nMathB ); break;
			case C: p = MathCh::OperandName( e.nMathC ); break;
			case K: _Volts( e.nMathK, str ); break;
			case Res: p = CSettings::AnalogChannel::ppszTextResolution[ e.nMathRes ]; break;
			case Fir:
				p = m_strFir[0] ? m_strFir : MathCh::FirTaps() ? "loaded" : "-";
				break;
		}
		if ( s_arrMathRows[i] == 2 )
			UI::Print( x + 8, y + 16, clr, RGBTRANS, p );
		else
			UI::Print( x + w + 8, y, clr, RGBTRANS, p );
		y += h;
	}
}

void CItemMath::OnKey( int nKey )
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
		case Op:
			if ( d )
			{
				e.nMath = ( e.nMath + d + MathCh::OpCount ) % MathCh::OpCount;
				MathCh::FirPrepare();
				bGraph = true;
			}
			break;
		case A: case B: case C:
			if ( d )
			{
				uint8_t& o = m_nSel == A ? e.nMathA : m_nSel == B ? e.nMathB : e.nMathC;
				o = ( o + d + MathCh::OperandCount ) % MathCh::OperandCount;
				bGraph = true;
			}
			break;
		case K:
			if ( bEnter )
			{
				m_nStep = ( m_nStep + 1 ) % 3;
				Invalidate();
				return;
			}
			if ( d )
			{
				static const int arrStep[3] = { 1, 10, 100 };
				int n = e.nMathK + d * arrStep[m_nStep];
				e.nMathK = (int16_t)( n < -9999 ? -9999 : n > 9999 ? 9999 : n );
				bGraph = true;
			}
			break;
		case Res:
			if ( bLeft && e.nMathRes > 0 ) { e.nMathRes--; bGraph = true; }
			if ( bRight && e.nMathRes < CSettings::AnalogChannel::_ResolutionMax ) { e.nMathRes++; bGraph = true; }
			break;
		case Fir:
			if ( bEnter )
			{
				bool bOk = MathCh::FirLoad();
				if ( !bOk )
				{
					MathCh::FirSample();
					bOk = MathCh::FirLoad();
					strcpy( m_strFir, bOk ? "sample" : "error" );
				} else
				{
					// "n=nnn": the number of coefficients
					int n = MathCh::FirTaps();
					char* q = m_strFir;
					*q++ = 'n'; *q++ = '=';
					if ( n >= 100 ) *q++ = '0' + n / 100;
					if ( n >= 10 ) *q++ = '0' + n / 10 % 10;
					*q++ = '0' + n % 10;
					*q = 0;
				}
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

/*virtual*/ void CWndMenuMath::Create( CWnd* pParent, int dwFlags )
{
	CWnd::Create( "CWndMenuMath", dwFlags, CRect( 320 - CWndMenuItem::MarginLeft, 20, 400, 240 ), pParent );
	CSettings::TExtra& e = Settings.Extra;
	if ( e.nMath >= MathCh::OpCount ) e.nMath = 0;
	if ( e.nMathA >= MathCh::OperandCount ) e.nMathA = 0;
	if ( e.nMathB >= MathCh::OperandCount ) e.nMathB = 1;
	if ( e.nMathC >= MathCh::OperandCount ) e.nMathC = MathCh::OK;
	if ( e.nMathRes > CSettings::AnalogChannel::_ResolutionMax ) e.nMathRes = CSettings::AnalogChannel::_1V;
	m_itmMath.Create( this );
	MathCh::FirPrepare();   // F(A) stored in the settings
}

/*virtual*/ void CWndMenuMath::OnMessage( CWnd* pSender, int code, uintptr_t data )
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
