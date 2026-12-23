#include "../../../../common/noflicker.h"

class CWndZoomBar : public CWnd
{
public:
	virtual void Create(CWnd* pParent, ui16 nFlags, CWnd* pGraph)
	{
		CRect rcClient( pGraph->m_rcClient );
		rcClient.top = rcClient.bottom + 4;
		rcClient.bottom = rcClient.top + 7;
		CWnd::Create("CWndZoomBar", nFlags | WsNoActivate | WsListener, rcClient, pParent);
	}

	virtual void OnMessage(CWnd* pSender, int code, uintptr_t data) override
	{
		// new waveform captured, refresh the preview
		if ( pSender == NULL && code == WmBroadcast && data == ToWord('d', 'g') && IsVisible() )
			Invalidate();
	}

	virtual void OnPaint()
	{
		// built column by column, each written once (no flicker)
		// the bar shows the samples of one acquisition (whole buffer or one screen)
		int nLength = Sampler::Length();
		int nWidth = m_rcClient.Width();
		int nHeight = m_rcClient.Height() - 2;
		int nBegin = Settings.Time.Shift * nWidth / nLength;
		int nEnd = ( Settings.Time.Shift + CWndGraph::DivsX*CWndGraph::BlkX ) * nWidth / nLength;
		bool bWave = Settings.CH1.Enabled == CSettings::AnalogChannel::_YES;

		NoFlicker::Begin();
		NoFlicker::TColumn<8> col;
		col.y0 = m_rcClient.top;
		col.h = nHeight + 2;
		for ( int x = -1; x <= nWidth; x++ )
		{
			col.Begin( m_rcClient.left + x, RGB565(808080) );
			if ( x >= nBegin && x < nEnd )
				col.Set( col.y0 + 1, col.y0 + 1 + nHeight, RGB565(000000) );
			// Preview of the whole sample buffer: min/max envelope of CH1 in every
			// column shows where in the buffer the interesting part of signal is
			if ( bWave && x >= 0 && x < nWidth )
			{
				int nLast = (x+1) * nLength / nWidth;
				int nMin = 255, nMax = 0;
				for ( int i = x * nLength / nWidth; i < nLast; i++ )
				{
					BIOS::ADC::TSample::SampleType value = Sampler::GetAt(i);
					if ( value == BIOS::ADC::NoData )
						continue;
					int nValue = value & 0xff;
					nMin = min(nMin, nValue);
					nMax = max(nMax, nValue);
				}
				int nBase = m_rcClient.bottom - 2;
				if ( nMin <= nMax )
					col.Set( nBase - ((nMax * nHeight) >> 8), nBase - ((nMin * nHeight) >> 8) + 1, Settings.CH1.u16Color );
			}
			col.End();
		}
	}

};
