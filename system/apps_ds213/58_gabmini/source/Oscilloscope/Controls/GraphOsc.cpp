#include "GraphOsc.h"
#include <MainWnd.h>
#include "Phosphor.h"
#include <Oscilloscope/Core/CoreOscilloscope.h>
#include <Oscilloscope/Tools/Fft.h>
#include <Oscilloscope/Tools/MenuTools.h>
#include "../../../../common/noflicker.h"

// beam width of an analog trace (channel list: Beam): the segment of the
// column is joined with the segments of the previous columns, so steep edges
// get wider too, and it is widened vertically for flat parts
struct TBeam
{
	int nB[2], nT[2];
	bool bInit;
};

static void DrawBeam( ui16* column, TBeam& b, int nBottom, int nTop, int nWidth, ui16 clr, int nHeight )
{
	if ( !b.bInit )
	{
		b.nB[0] = b.nB[1] = nBottom;
		b.nT[0] = b.nT[1] = nTop;
		b.bInit = true;
	}
	int nB = nBottom, nT = nTop;
	for ( int i = 0; i < nWidth - 1 && i < 2; i++ )
	{
		nB = min( nB, b.nB[i] );
		nT = max( nT, b.nT[i] );
	}
	if ( nWidth >= 2 )
		nT++;
	if ( nWidth >= 3 )
		nB--;
	if ( nB < 0 )
		nB = 0;
	if ( nT > nHeight - 1 )
		nT = nHeight - 1;
	for ( int _y = nB; _y <= nT; _y++ )
		column[_y] = clr;
	b.nB[1] = b.nB[0]; b.nT[1] = b.nT[0];
	b.nB[0] = nBottom; b.nT[0] = nTop;
}

CWndOscGraph::CWndOscGraph()
{
	ClearAverage();
	m_bPersistReset = false;
	m_bNeedRedraw = true;
	m_nPhosphorSeq = 0;
	m_nXyKey = 0;
	m_bFull = false;
	m_bFullInfo = false;
	m_nFullCh = 0;
}

// The full screen draws the signal as it is: one pixel per sample (320 columns,
// 10 divisions of 30 and a part) and the whole height (240 rows, 8 divisions
// of 30). The geometry is taken from the rectangle of the window.
void CWndOscGraph::SetFull( bool bFull, int nChannel )
{
	m_bFull = bFull;
	m_bFullInfo = bFull;
	m_nFullCh = nChannel;
	if ( bFull )
		m_rcClient = CRect( 0, 0, BIOS::LCD::Width, BIOS::LCD::Height );
	else
		m_rcClient = CRect( 12, 22, 12 + DivsX * BlkX, 22 + DivsY * BlkY );
	CWndGraph::Columns() = m_rcClient.Width();
	m_bNeedRedraw = true;
}

void CWndOscGraph::PaintFullInfo()
{
	if ( !m_bFull )
		return;
	m_bFullInfo = false;
	const CSettings::AnalogChannel& ch = m_nFullCh ? Settings.CH2 : Settings.CH1;
	ui16 clr = ch.Enabled == CSettings::AnalogChannel::_YES ? ch.u16Color : RGB565(808080);
	NoFlicker::Row r1( 0, 16, RGB565(000000), 0, InfoW );
	r1.Text( 4, clr, ch.pszName );
	r1.Text( r1.X() + 8, clr, CSettings::AnalogChannel::ppszTextResolutionByProbe[ ch.Probe ][ ch.Resolution ] );
	r1.Text( r1.X(), clr, "/div" );
	r1.End();
	NoFlicker::Row r2( 16, InfoH - 16, RGB565(000000), 0, InfoW );
	r2.Text( 4, RGB565(ffffff), CSettings::TimeBase::ppszTextResolution[ Settings.Time.Resolution ] );
	r2.Text( r2.X(), RGB565(ffffff), "/div" );
	r2.End();
}

// settings that change the meaning of the stored history
uint32_t CWndOscGraph::_PersistKey()
{
	const int arr[] = { Settings.Time.Resolution, Settings.Time.Shift, Settings.Disp.Axes,
		Settings.Disp.Persist, Settings.Disp.Average,
		Settings.CH1.Enabled, Settings.CH1.Resolution, Settings.CH1.u16Position, Settings.CH1.Coupling,
		Settings.CH2.Enabled, Settings.CH2.Resolution, Settings.CH2.u16Position, Settings.CH2.Coupling, m_bFull ? 1 : 0 };
	uint32_t nKey = 5381;
	for ( int i = 0; i < (int)COUNT(arr); i++ )
		nKey = nKey * 33 + (uint32_t)arr[i];
	return nKey;
}

// analog channels of one column from the history: phosphor (graded) or the
// envelope of the last frames
void CWndOscGraph::_PhosphorColumn( ui16* column, int x, bool bLines, bool bGraded,
	bool en1, bool en2, ui16 clr1, ui16 clr2 )
{
	static ui16 arrLut1[Phosphor::LutSize], arrLut2[Phosphor::LutSize];
	static ui16 clrLut1 = 0, clrLut2 = 0;
	if ( bGraded && (clrLut1 != clr1 || arrLut1[Phosphor::LutSize-1] == 0) )
	{
		clrLut1 = clr1;
		Phosphor::MakeLut( clr1, arrLut1 );
	}
	if ( bGraded && (clrLut2 != clr2 || arrLut2[Phosphor::LutSize-1] == 0) )
	{
		clrLut2 = clr2;
		Phosphor::MakeLut( clr2, arrLut2 );
	}

	uint8_t* arrSum1 = Phosphor::Scratch();
	uint8_t* arrSum2 = arrSum1 + Phosphor::Height;
	if ( en1 )
		Phosphor::SumColumn( x, 0, bLines, bGraded, arrSum1 );
	else
		memset( arrSum1, 0, Phosphor::Height );
	if ( en2 )
		Phosphor::SumColumn( x, 1, bLines, bGraded, arrSum2 );
	else
		memset( arrSum2, 0, Phosphor::Height );

	for ( int y = 0; y < Phosphor::Height; y++ )
	{
		int v1 = arrSum1[y], v2 = arrSum2[y];
		if ( v1 == 0 && v2 == 0 )
			continue;
		if ( bGraded )
			column[y] = v1 >= v2 ? arrLut1[Phosphor::LutIndex(v1)] : arrLut2[Phosphor::LutIndex(v2)];
		else
			column[y] = v1 ? clr1 : clr2;   // CH1 on top
	}
}

void CWndOscGraph::_PrepareColumn( ui16 *column, ui16 n, ui16 clr )
{
	// the geometry of the window: 300 x 200 or the full screen 320 x 240
	const int W = m_rcClient.Width(), H = m_rcClient.Height();
	const int BlkY = H / DivsY, CenterY = H / 2, CenterTop = H / 4, CenterBottom = 3 * ( H / 4 );
	for (ui16 y=0; y<DivsY*BlkY; y++)
		column[y] = clr;
//		memset( column, clr, DivsY*BlkY*2 );
	if ( n == 0 )
		return;
	// Grid display logic
	if(Settings.Disp.Grid != CSettings::Display::_GridNone)
	{
		if ( (n % BlkX) == 0)
		{	// Display vertical line or dots
			ui8 inc = (Settings.Disp.Grid == CSettings::Display::_GridLines) ? 1 : 5;
			for (ui16 y=0; y<DivsY*BlkY; y += inc)
				column[y] = RGB565(808080);
		} else
		if ((Settings.Disp.Grid == CSettings::Display::_GridLines) || ((n%6) == 0 ))
		{	// Display horizontal line or dots
			for (ui16 y=BlkY; y<DivsY*BlkY-1; y += BlkY)
				column[y] = RGB565(808080);
		}
	}
	// Axis display logic
	if(Settings.Disp.Axis != CSettings::Display::_AxisNone)
	{
		if (n == CenterX)
		{	// Display center X axis
			for (ui16 y=0; y<DivsY*BlkY; y += 1)
				column[y] = RGB565(808080);
		}
		else if( (n==1) || (n == (W-1)) || (n == CenterX-1) || (n == CenterX+1))
		{	// Display X axis sub divisions
			for (ui16 y=5; y<DivsY*BlkY; y += 5)
				column[y] = RGB565(808080);
		}
		else if( (n==2) || (n == (W-2)) || (n == CenterX-2) || (n == CenterX+2))
		{	// Display X axis main divisions
			for (ui16 y=BlkY; y<DivsY*BlkY; y += BlkY)
				column[y] = RGB565(808080);
		}
		// Display horizontal main axis
		column[CenterY] = RGB565(808080);
		if (Settings.Disp.Axis == CSettings::Display::_AxisDouble)
		{	// Display horizontal double axis
			column[CenterTop] = RGB565(808080);
			column[CenterBottom] = RGB565(808080);
		}
		if((n%6) == 0 )
		{	// Displau horizontal sub divisions
			column[0] = RGB565(808080);
			column[CenterY-1] = RGB565(808080);
			column[CenterY+1] = RGB565(808080);
			column[H-1] = RGB565(808080);
			if (Settings.Disp.Axis == CSettings::Display::_AxisDouble)
			{
				column[CenterTop+1] = RGB565(808080);
				column[CenterTop-1] = RGB565(808080);
				column[CenterBottom+1] = RGB565(808080);
				column[CenterBottom-1] = RGB565(808080);
			}
		}
		if((n%BlkX) == 0 )
		{	// Display horizontal main divisions
			column[1] = RGB565(808080);
			column[CenterY+2] = RGB565(808080);
			column[CenterY-2] = RGB565(808080);
			column[H-2] = RGB565(808080);
			if (Settings.Disp.Axis == CSettings::Display::_AxisDouble)
			{
				column[CenterTop+2] = RGB565(808080);
				column[CenterTop-2] = RGB565(808080);
				column[CenterBottom+2] = RGB565(808080);
				column[CenterBottom-2] = RGB565(808080);
			}
		}
	}
}

ui16 CWndOscGraph::_Interpolate( ui16 clrA, ui16 clrB )
{
	int ar = Get565R(clrA);
	int ag = Get565G(clrA);
	int ab = Get565B(clrA);
	int br = Get565R(clrB);
	int bg = Get565G(clrB);
	int bb = Get565B(clrB);
	ar = (ar+br)/2;
	ag = (ag+bg)/2;
	ab = (ab+bb)/2;
	return RGB565RGB(ar, ag, ab);
}

/*virtual*/ void CWndOscGraph::Create(CWnd *pParent, int dwFlags)
{
	CWndGraph::Create( pParent, dwFlags | CWnd::WsListener );
}

/*virtual*/ void CWndOscGraph::OnMessage(CWnd* pSender, int code, uintptr_t data)
{
	if ( pSender == NULL && code == WmBroadcast && data == ToWord('d', 'g') )
	{
		DecodeUi::Update();
		Invalidate();
		CCoreOscilloscope::UpdateConstants();
		return;
	}
	if ( pSender == this && code == ToWord('S', 'H') && data == 1 )
	{
		m_bNeedRedraw = true;
	}
}

/*virtual*/ void CWndOscGraph::OnPaint()
{
	// the label of the state first: the columns leave its place out
	PaintTrigState();
	if ( Settings.Extra.nFft )
		Fft::Paint( this, Settings.Extra.nFft, GetScratch() );
	else
	if ( Settings.Disp.Axes == CSettings::Display::_TY )
		OnPaintTY();
	else
		OnPaintXY();

	// the label of the corner: when it changed (the columns keep its place),
	// the accumulated X-Y draws over it every time; FFT has its own labels
	if ( m_bFull && !Settings.Extra.nFft && ( m_bFullInfo ||
		( Settings.Disp.Axes != CSettings::Display::_TY && Settings.Disp.Persist == CSettings::Display::_PerYes ) ) )
		PaintFullInfo();
}

// The zero levels of the channels and the trigger level, as the references
// to the left of the graph show them (11 x 9 shapes, the tip at the level),
// in the first columns of the full screen. They are in the columns, so they
// do not flicker.
void CWndOscGraph::_FullMarkers( ui16* column, int x, int H, int nTrig, ui16 clrTrig,
	int nMath, int nZ1, int nZ2 )
{
	struct TMark { const char* pShape; int nLevel; ui16 clr; };
	TMark arrMark[4];
	int nCount = 0;
	if ( nTrig >= 0 )
		arrMark[nCount++] = { CShapes::trig_base, nTrig, clrTrig };
	if ( nMath >= 0 )
		arrMark[nCount++] = { CShapes::chm_base, nMath, Settings.Math.uiColor };
	if ( nZ2 >= 0 )
		arrMark[nCount++] = { CShapes::chb_base, nZ2, Settings.CH2.u16Color };
	if ( nZ1 >= 0 )
		arrMark[nCount++] = { CShapes::cha_base, nZ1, Settings.CH1.u16Color };
	for ( int m = 0; m < nCount; m++ )
	{
		const char* p = arrMark[m].pShape;
		int h = *p++;
		// screen row of the top of the shape, the level row is the middle
		int nTop = H - arrMark[m].nLevel - 5;
		for ( int y = 0; y < h; y++ )
		{
			if ( !( p[x * h + y] & 4 ) )
				continue;
			int i = H - 1 - ( nTop + y );
			if ( i >= 0 && i < H )
				column[i] = arrMark[m].clr;
		}
	}
}

extern long m_lLastAcquired;

void CWndOscGraph::PaintTrigState()
{
	NoFlicker::Begin();
	if ( CWnd::GetOverlay().IsValid() )
		return;
	const char* str = nullptr;
	ui16 clr = RGB565(c00000);
	// acquisition stopped (F1 or Single), the waveform is frozen
	if ( Settings.Trig.State == CSettings::Trigger::_Stop )
		str = "STOP";
	else
	if ( ( Settings.Trig.Sync == CSettings::Trigger::_Norm || Settings.Trig.Sync == CSettings::Trigger::_Single ) &&
		!Settings.Extra.nFft && Settings.Disp.Axes == CSettings::Display::_TY )
	{
		// no trigger for longer than one buffer (+ 0.3 s): the level or the edge
		// does not match the signal (the FPGA needs the level +-12 counts inside it)
		float fBufferMs = CCoreOscilloscope::BufferLength() * 1000.0f * Settings.Runtime.m_fTimeRes / BlkX;
		bool bWait = BIOS::SYS::GetTick() - m_lLastAcquired > (long)fBufferMs + 300;
		str = bWait ? "WAIT" : "TRIG";
		clr = bWait ? RGB565(c0a000) : RGB565(00a000);
	}
	if ( str )
		NoFlicker::Label( m_rcClient.right - 4*8 - 4, m_rcClient.top + 2, RGB565(ffffff), clr, UI::T( str ), 2 );
}

// X-Y (Lissajous figures): CH1 horizontal and CH2 vertical (Y-X swapped) in
// a square of 8 x 8 divisions in the middle of the graph, all samples of the
// acquisition, dots or lines between the samples.
// Persist No: every acquisition alone; Yes: accumulates on the screen until
// a setting changes; Phosphor: the last frames fade out
// a strip of columns of the square in the memory of the spectrum, 1 or 4 bits
// per pixel (one color, or the age of a frame + 1); without a strip the
// pixels go to the LCD (accumulated on the screen)
struct TXyStrip
{
	uint8_t* pBuf;
	int nFirst, nCols, nStride, nBits;
	CRect rc;
	ui16 clr;

	void Put( int x, int y, int v )
	{
		if ( !pBuf )
		{
			BIOS::LCD::PutPixel( rc.left + x, rc.bottom - 1 - y, clr );
			return;
		}
		x -= nFirst;
		if ( x < 0 || x >= nCols )
			return;
		uint8_t* p = pBuf + x * nStride;
		if ( nBits == 1 )
			p[y >> 3] |= 1 << ( y & 7 );
		else
		{
			int nShift = ( y & 1 ) * 4;
			p[y >> 1] = ( p[y >> 1] & ~( 15 << nShift ) ) | ( v << nShift );
		}
	}
	int Get( int x, int y )
	{
		const uint8_t* p = pBuf + ( x - nFirst ) * nStride;
		return nBits == 1 ? ( p[y >> 3] >> ( y & 7 ) ) & 1 : ( p[y >> 1] >> ( ( y & 1 ) * 4 ) ) & 15;
	}
	void Line( int x1, int y1, int x2, int y2, int v )
	{
		// beside the strip
		if ( pBuf && ( ( x1 < nFirst && x2 < nFirst ) || ( x1 >= nFirst + nCols && x2 >= nFirst + nCols ) ) )
			return;
		int dx = x2 > x1 ? x2 - x1 : x1 - x2, sx = x1 < x2 ? 1 : -1;
		int dy = y2 > y1 ? y1 - y2 : y2 - y1, sy = y1 < y2 ? 1 : -1;
		int err = dx + dy;
		while ( true )
		{
			Put( x1, y1, v );
			if ( x1 == x2 && y1 == y2 )
				break;
			int e2 = 2 * err;
			if ( e2 >= dy ) { err += dy; x1 += sx; }
			if ( e2 <= dx ) { err += dx; y1 += sy; }
		}
	}
};

// the background of a column of the square of nSize x nSize: grid and frame
void CWndOscGraph::_XyColumn( ui16* column, int x, int nSize )
{
	const ui16 clrGrid = RGB565(404040), clrAxis = RGB565(707070);
	for ( int y = 0; y < nSize; y++ )
		column[y] = x < 0 || x >= nSize ? 0x0101 : ( x == 0 || x == nSize - 1 ? RGB565(505050) : 0x0101 );
	if ( x < 0 || x >= nSize )
		return;
	column[0] = column[nSize - 1] = RGB565(505050);
	if ( Settings.Disp.Grid == CSettings::Display::_GridNone || x == 0 || x == nSize - 1 )
		return;
	const int nStep = Settings.Disp.Grid == CSettings::Display::_GridLines ? 1 : 5, nDiv = nSize / DivsY;
	if ( x % nStep == 0 )
		for ( int i = 1; i < DivsY; i++ )
			column[nSize - 1 - i * nDiv] = i == DivsY/2 ? clrAxis : clrGrid;
	if ( x % nDiv == 0 )
		for ( int y = nStep; y < nSize - 1; y += nStep )
			column[nSize - 1 - y] = x == nSize/2 ? clrAxis : clrGrid;
}

void CWndOscGraph::OnPaintXY()
{
	if ( CWnd::GetOverlay().IsValid() )
		return;

	ui8 bEnabled1 = Settings.CH1.Enabled == CSettings::AnalogChannel::_YES;
	ui8 bEnabled2 = Settings.CH2.Enabled == CSettings::AnalogChannel::_YES;
	ui16 clrPoint = _Interpolate( Settings.CH1.u16Color, Settings.CH2.u16Color );
	bool bLines = Settings.Disp.Draw != CSettings::Display::_Points;
	bool bSwap = Settings.Disp.Axes == CSettings::Display::_YX;

	CSettings::Calibrator::FastCalc calCh1, calCh2;
	Settings.CH1Calib.Prepare( &Settings.CH1, calCh1 );
	Settings.CH2Calib.Prepare( &Settings.CH2, calCh2 );

	if ( !m_bFull )
	{
		CRect rc = m_rcClient;
		rc.Inflate( 1, 1, 1, 1 );
		BIOS::LCD::Rectangle( rc, RGB565(b0b0b0) );
	}
	// a square of 8 x 8 divisions: 200 x 200, 240 x 240 in the full screen
	const int nSize = m_rcClient.Height();
	CRect rcXy( m_rcClient.left + (m_rcClient.Width() - nSize) / 2, m_rcClient.top,
		m_rcClient.left + (m_rcClient.Width() - nSize) / 2 + nSize, m_rcClient.top + nSize );

	int nPersist = Settings.Disp.Persist;
	uint32_t nKey = _PersistKey();
	bool bAccumulate = nPersist == CSettings::Display::_PerYes;
	bool bClear = !bAccumulate || m_bPersistReset || m_bNeedRedraw || nKey != m_nXyKey;
	m_nXyKey = nKey;
	m_bPersistReset = false;
	m_bNeedRedraw = false;
	bool bData = bEnabled1 && bEnabled2;
	if ( !bData )
		NoFlicker::Label( m_rcClient.left + 4, m_rcClient.bottom - 18, RGB565(ffffff), 0x0101, UI::T( "Enable CH1 and CH2" ) );

	// coordinates of a sample, 0..nSize-1
	auto Point = [&](int nIndex, int& x, int& y) -> bool
	{
		ui32 nSample = Sampler::GetAt( nIndex );
		if ( nSample == BIOS::ADC::NoData )
			return false;
		int ch1 = Settings.CH1Calib.Correct( calCh1, (ui8)(nSample & 0xff) );
		int ch2 = Settings.CH2Calib.Correct( calCh2, (ui8)((nSample >> 8) & 0xff) );
		ch1 = max(0, min(ch1, 255));
		ch2 = max(0, min(ch2, 255));
		x = (ch1 * nSize) >> 8;
		y = (ch2 * nSize) >> 8;
		if ( bSwap )
		{
			int t = x; x = y; y = t;
		}
		return true;
	};

	int nFirst = Settings.Time.InvalidFirst;
	int nLast = Sampler::GetValid();

	bool bPhosphor = false;
	if ( bData && nPersist == CSettings::Display::_PerPhosphor )
	{
		// store this acquisition decimated to 256 points, draw the frames
		// from the oldest (dim) to the newest (full color)
		uint32_t nSeq = Sampler::GetSequence();
		bool bNew = nSeq != m_nPhosphorSeq;
		m_nPhosphorSeq = nSeq;
		int nBytes;
		uint8_t* pArea = Sampler::HistoryArea( nBytes );
		// no room for the history: as without persistence
		bPhosphor = Phosphor::BeginXY( pArea, nBytes, nKey, bNew );
		if ( bPhosphor && bNew )
		{
			uint8_t* arrX = Phosphor::Scratch();
			uint8_t* arrY = arrX + Phosphor::MaxPoints;
			int nCount = nLast - nFirst;
			int nStep = (nCount + Phosphor::MaxPoints - 1) / Phosphor::MaxPoints;
			if ( nStep < 1 ) nStep = 1;
			int nPoints = 0;
			for ( int i = nFirst; i < nLast && nPoints < Phosphor::MaxPoints; i += nStep )
			{
				int x, y;
				if ( !Point( i, x, y ) )
					break;
				arrX[nPoints] = (uint8_t)x;
				arrY[nPoints] = (uint8_t)y;
				nPoints++;
			}
			Phosphor::StoreXY( nPoints, arrX, arrY );
		}
	}

	// the figure (or its columns in the strip)
	TXyStrip strip;
	strip.pBuf = nullptr;
	strip.rc = rcXy;
	strip.clr = clrPoint;
	strip.nBits = bPhosphor ? 4 : 1;
	strip.nStride = ( nSize * strip.nBits + 7 ) / 8;
	auto Figure = [&]()
	{
		if ( !bData )
			return;
		if ( bPhosphor )
		{
			for ( int nAge = Phosphor::Frames() - 1; nAge >= 0; nAge-- )
			{
				int nPoints;
				const uint8_t* p = Phosphor::FrameXY( nAge, nPoints );
				int v = min( nAge + 1, 15 );
				for ( int i = 0; i < nPoints; i++ )
				{
					int j = bLines && i > 0 ? i - 1 : i;
					strip.Line( p[2*j], p[2*j+1], p[2*i], p[2*i+1], v );
				}
			}
			return;
		}
		int xPrev = -1, yPrev = -1;
		for ( int i = nFirst; i < nLast; i++ )
		{
			int x, y;
			if ( !Point( i, x, y ) )
				break;
			if ( !bLines || xPrev < 0 )
			{
				xPrev = x;
				yPrev = y;
			}
			strip.Line( xPrev, yPrev, x, y, 1 );
			xPrev = x;
			yPrev = y;
		}
	};

	if ( bClear )
	{
		// strip by strip: the background and the figure in RAM, every column
		// is written once (no flicker)
		int nBytes;
		uint8_t* pBuf = Fft::Buffer( nBytes );
		ui16 arrLut[Phosphor::LutSize];
		if ( bPhosphor )
			Phosphor::MakeLut( clrPoint, arrLut );
		ui16 column[BIOS::LCD::Height];
		const int nLeft = rcXy.left - m_rcClient.left;
		strip.nFirst = strip.nCols = 0;
		for ( int sx = 0; sx < m_rcClient.Width(); sx++ )
		{
			int x = sx - nLeft;
			bool bIn = x >= 0 && x < nSize;
			if ( bIn && x >= strip.nFirst + strip.nCols )
			{
				strip.nFirst = x;
				strip.nCols = min( nBytes / strip.nStride, nSize - x );
				strip.pBuf = pBuf;
				memset( pBuf, 0, nBytes );
				Figure();
			}
			_XyColumn( column, x, nSize );
			if ( bIn )
				for ( int y = 0; y < nSize; y++ )
				{
					int v = strip.Get( x, y );
					if ( v )
						column[y] = bPhosphor ? arrLut[Phosphor::AgeIndex( v - 1 )] : clrPoint;
				}
			// the corner label is not written over
			int nKeepTop = m_bFull && sx < (int)InfoW ? (int)InfoH : 0;
			NoFlicker::Column( m_rcClient.left + sx, m_rcClient.top + nKeepTop, m_rcClient.bottom, column );
		}
		return;
	}
	Figure();
}

void CWndOscGraph::OnPaintTY()
{
	// 300 x 200 or the full screen 320 x 240: the geometry from the window
	const int H = m_rcClient.Height();
	const int BlkY = H / DivsY;
	ui16 column[BIOS::LCD::Height];
	if ( !m_bFull && !CWnd::GetOverlay().IsValid() /*&& m_bNeedRedraw*/ )
	{
		CRect rc = m_rcClient;
		rc.Inflate( 1, 1, 1, 1 );
		BIOS::LCD::Rectangle( rc, RGB565(b0b0b0) );
		m_bNeedRedraw = false;
	}

	ui16 clr1 = Settings.CH1.u16Color;
	ui16 clr2 = Settings.CH2.u16Color;
	ui16 clr3 = Settings.CH3.u16Color;
	ui16 clr4 = Settings.CH4.u16Color;
	ui8 en1 = Settings.CH1.Enabled == CSettings::AnalogChannel::_YES;
	ui8 en2 = Settings.CH2.Enabled == CSettings::AnalogChannel::_YES;
	ui8 en3 = Settings.CH3.Enabled == CSettings::DigitalChannel::_YES;
	ui8 en4 = Settings.CH4.Enabled == CSettings::DigitalChannel::_YES;
	ui16 clrShade1 = 0, clrShade2 = 0, clrShade12 = 0;

	ui8 bTrigger = (BIOS::SYS::GetTick() - Settings.Trig.nLastChange) < 5000;
	ui16 nTriggerTime = (CSettings::Trigger::Position - Settings.Time.Shift);
	// the trigger position is always marked by a small triangle at the top
	// (the dotted line only for 5 s after a change of the trigger)
	int nTrigMark = CSettings::Trigger::Position - Settings.Time.Shift;
	if (!bTrigger)
		nTriggerTime = -1;

	int nCut = CWnd::GetOverlay().IsValid() ? CWnd::GetOverlay().left - m_rcClient.left : m_rcClient.Width();
	int nCutTop = CWnd::GetOverlay().IsValid() ? CWnd::GetOverlay().bottom - m_rcClient.top : 0;
	if ( nCutTop >= m_rcClient.Height() )
		nCut = m_rcClient.Width();
	int nFirstTop = CWnd::GetOverlay().IsValid() ? CWnd::GetOverlay().top - m_rcClient.top : 0;

	int nMax = m_rcClient.Width();
	if ( CWnd::GetOverlay().IsValid() && CWnd::GetOverlay().left - m_rcClient.left <= 0 )
		return;

	CSettings::Calibrator::FastCalc Ch1fast, Ch2fast;
	Settings.CH1Calib.Prepare( &Settings.CH1, Ch1fast );
	Settings.CH2Calib.Prepare( &Settings.CH2, Ch2fast );

	// full screen: markers (0 V of the channels, trigger level, math) in the
	// first columns instead of the references left of the graph
	int nMkTrig = -1, nMkMath = -1, nMkZ1 = -1, nMkZ2 = -1;
	ui16 clrMkTrig = RGB565(ff00ff);
	if ( m_bFull )
	{
		nMkTrig = ( (int)Settings.Trig.nLevel * H ) >> 8;
		switch ( Settings.Trig.Source )
		{
			case CSettings::Trigger::_CH1: clrMkTrig = Settings.CH1.u16Color; break;
			case CSettings::Trigger::_CH2: clrMkTrig = Settings.CH2.u16Color; break;
			case CSettings::Trigger::_CH3: clrMkTrig = Settings.CH3.u16Color; break;
			case CSettings::Trigger::_CH4: clrMkTrig = Settings.CH4.u16Color; break;
			default: break;
		}
		if ( Settings.CH1.Enabled )
		{
			int nZ = Settings.CH1Calib.GetZero( Ch1fast );
			CUtils::Clamp<int>( nZ, 0, 255 );
			nMkZ1 = ( nZ * H ) >> 8;
		}
		if ( Settings.CH2.Enabled )
		{
			int nZ = Settings.CH2Calib.GetZero( Ch2fast );
			CUtils::Clamp<int>( nZ, 0, 255 );
			nMkZ2 = ( nZ * H ) >> 8;
		}
		if ( Settings.Math.Type != CSettings::MathOperator::_Off )
		{
			int nZ = Settings.Math.Position;
			CUtils::Clamp<int>( nZ, 0, 255 );
			nMkMath = ( nZ * H ) >> 8;
		}
	}

	// if window is outside...
	int nMaxIndex = BIOS::ADC::NumSamples;
	bool bLines = Settings.Disp.Draw != CSettings::Display::_Points;
	bool bFill = Settings.Disp.Draw == CSettings::Display::_Fill;
	bool bAverage1 = Settings.Disp.Average == CSettings::Display::_AvgCh1;
	bool bAverage2 = Settings.Disp.Average == CSettings::Display::_AvgCh2;
	int nPrev1 = -1, nPrev2 = -1, nPrevm = -1, nPrev3 = -1, nPrev4 = -1;
	// peak detection: CH1 / CH2 are drawn as the band between the minimum
	// and the maximum of every sample (not with averaging)
	bool bPeak = Sampler::Peak();
	int nPrevLo1 = -1, nPrevHi1 = -1, nPrevLo2 = -1, nPrevHi2 = -1;
	TBeam beam1, beam2;
	beam1.bInit = beam2.bInit = false;
	int nBeam1 = Settings.Extra.arrBeam[0] + 1, nBeam2 = Settings.Extra.arrBeam[1] + 1;

	int nMarkerT1 = -1, nMarkerT2 = -1, nMarkerY1 = -1, nMarkerY2 = -1;
	bool bAreaT = false;
	int nSampleY2 = 0, nSampleY1 = 0;
	// cursors were declared but never filled, so they were never drawn
	SetupMarkers( Ch1fast, Ch2fast, nMarkerT1, nMarkerT2, nMarkerY1, nMarkerY2 );
	SetupSelection( bAreaT, nMarkerT1, nMarkerT2 );

	int nY3High = 0;
	int nY3Low = 0;
	int nY4High = 0;
	int nY4Low = 0;
	int nSampleY3 = 0, nSampleY4 = 0;

	if ( en3 )
	{
		nY3Low = Settings.CH3.u16Position;
		nY3High = Settings.CH3.Polarity == CSettings::DigitalChannel::_POS ?
			nY3Low + 32 : nY3Low - 32;
		CUtils::Clamp<int>( nY3Low, 0, 255 );
		CUtils::Clamp<int>( nY3High, 0, 255 );
		nY3Low = (nY3Low*(H))>>8;
		nY3High = (nY3High*(H))>>8;
	}
	if ( en4 )
	{
		nY4Low = Settings.CH4.u16Position;
		nY4High = Settings.CH4.Polarity == CSettings::DigitalChannel::_POS ?
			nY4Low + 32 : nY4Low - 32;
		CUtils::Clamp<int>( nY4Low, 0, 255 );
		CUtils::Clamp<int>( nY4High, 0, 255 );
		nY4Low = (nY4Low*(H))>>8;
		nY4High = (nY4High*(H))>>8;
	}

	int nZeroY1 = 0, nZeroY2 = 0;
	if ( bFill )
	{
		int nZero1 = Settings.CH1Calib.GetZero( Ch1fast ), nZero2 = Settings.CH2Calib.GetZero( Ch2fast );
		CUtils::Clamp<int>( nZero1, 0, 255 );
		CUtils::Clamp<int>( nZero2, 0, 255 );
		nZeroY1 = ( nZero1 * ( H ) ) >> 8;
		nZeroY2 = ( nZero2 * ( H ) ) >> 8;
		clrShade1 = _Interpolate( clr1, 0x0101 );
		clrShade2 = _Interpolate( clr2, 0x0101 );
		clrShade12 = _Interpolate( _Interpolate(clr2, 0x0101), clr1 );
	}

	ui16 clrm = Settings.Math.uiColor;

	// LA104: math trace (tab Math, MathCh), in volts, scale Extra.nMathRes
	int nMath = Settings.Extra.nMath;
	float fMathK = 0;
	if ( nMath )
	{
		MathCh::Begin( Ch1fast, Ch2fast );
		// volts -> pixels (25 per division)
		fMathK = BlkY / CSettings::AnalogChannel::pfValueResolution[ Settings.Extra.nMathRes ];
	}
	// the references R1..R4 (Tools): analog in volts at the V/div and
	// position of their channel now, digital at the position of CH3 / CH4
	bool arrRefOn[Tools::Refs], bAnyRef = false;
	float arrRefK[Tools::Refs];
	int arrRefZero[Tools::Refs], arrRefLow[Tools::Refs], arrRefHigh[Tools::Refs], arrPrevRef[Tools::Refs];
	for ( int r = 0; r < Tools::Refs; r++ )
	{
		arrPrevRef[r] = -1;
		arrRefOn[r] = Tools::RefShown( r );
		bool bUsed = arrRefOn[r] || MathCh::NeedsRef( r );
		bAnyRef = bAnyRef || bUsed;
		const Tools::TRef& ref = Tools::arrRefs[r];
		if ( !ref.bValid )
		{
			arrRefOn[r] = false;
			continue;
		}
		if ( r < 2 )
		{
			CSettings::AnalogChannel& rc = r ? Settings.CH2 : Settings.CH1;
			int nZero = r ? Settings.CH2Calib.GetZero( Ch2fast ) : Settings.CH1Calib.GetZero( Ch1fast );
			arrRefZero[r] = ( nZero * H ) >> 8;
			arrRefK[r] = BlkY / ( CSettings::AnalogChannel::pfValueResolution[ rc.Resolution ] *
				CSettings::AnalogChannel::pfValueProbe[ rc.Probe ] );
		} else
		{
			CSettings::DigitalChannel& dc = r == 2 ? Settings.CH3 : Settings.CH4;
			int nLow = dc.u16Position;
			int nHigh = dc.Polarity == CSettings::DigitalChannel::_POS ? nLow + 32 : nLow - 32;
			CUtils::Clamp<int>( nLow, 0, 255 );
			CUtils::Clamp<int>( nHigh, 0, 255 );
			arrRefLow[r] = ( nLow * H ) >> 8;
			arrRefHigh[r] = ( nHigh * H ) >> 8;
		}
	}
	if ( bAnyRef || nMath )
		Tools::RefBegin();
	// the mask envelope (tab Mask) when made at this width
	bool bMask = Settings.Extra.nMaskShow && Mask::Valid() && Mask::Cols() == nMax;
	int nPrevMaskL = -1, nPrevMaskH = -1;
	const ui16 clrMask = RGB565(ff6000);
	int nIndex = Settings.Time.Shift;
	bool bDecode = DecodeUi::BeginFrame( nIndex, nMax );

	// persistence / phosphor: the analog traces come from the history of the
	// last acquisitions, a new acquisition is stored first
	// (the history is kept for 300 x 200, not in the full screen)
	bool bHist = Settings.Disp.Persist != CSettings::Display::_PerNo && !CCoreOscilloscope::Rolling() && !m_bFull;
	bool bGraded = Settings.Disp.Persist == CSettings::Display::_PerPhosphor;
	bool bStore = false;
	if ( bHist )
	{
		uint32_t nSeq = Sampler::GetSequence();
		bStore = nSeq != m_nPhosphorSeq;
		m_nPhosphorSeq = nSeq;
		int nBytes;
		uint8_t* pArea = Sampler::HistoryArea( nBytes );
		bHist = Phosphor::BeginTY( pArea, nBytes, _PersistKey(), bStore );
	}
	bool bHistEn1 = en1, bHistEn2 = en2;
	// channels of the columns with data: a column without data (before the
	// start of the samples when a stopped capture is shown at a slower time
	// base, or after their end) hides only itself
	const ui8 en1All = en1, en2All = en2, en3All = en3, en4All = en4;

	for (ui16 x=0; x<nMax; x++, nIndex++)
	{
		int clrCol = 0x0101;

		// area between the cursors X1 and X2, the cursors themselves are drawn
		// over the traces below
		if ( bAreaT && nIndex > nMarkerT1 && nIndex < nMarkerT2 )
			clrCol = RGB565(101060);

		_PrepareColumn( column, x, clrCol );


		BIOS::ADC::TSample Sample;
		Sample.value = nIndex < nMaxIndex ? Sampler::GetAt(nIndex) : 0;

		en1 = en1All; en2 = en2All; en3 = en3All; en4 = en4All;
		if (Sample.value == BIOS::ADC::NoData)
		{
			en1 = en2 = en3 = en4 = false;
			nPrev1 = nPrev2 = nPrev3 = nPrev4 = -1;
			nPrevLo1 = nPrevLo2 = -1;
			beam1.bInit = beam2.bInit = false;
		}

		if ( en1 )
		{
			si16 ch1 = Sample.CH1;
			ch1 = Settings.CH1Calib.Correct( Ch1fast, ch1 );
			CUtils::Clamp<si16>( ch1, 0, 255 );

			if ( bAverage1 )
			{
				ui16& nMemory = m_arrAverageBuf[x];
				int nNew = (nMemory*7 + (ch1<<8)*1)/8;  // 7:1
				nMemory = (ui16)nNew;
				ch1 = nMemory >> 8;
			}

			nSampleY1 = (ch1*(H))>>8;
		}
		if ( en2 )
		{
			si16 ch2 = Sample.CH2;
			ch2 = Settings.CH2Calib.Correct( Ch2fast, ch2 );
			CUtils::Clamp<si16>( ch2, 0, 255 );

			if ( bAverage2 )
			{
				ui16& nMemory = m_arrAverageBuf[x];
				int nNew = (nMemory*7 + (ch2<<8)*1)/8;
				nMemory = (ui16)nNew;
				ch2 = nMemory >> 8;
			}

			nSampleY2 = (ch2*(H))>>8;
		}
		if ( en3 )
		{
			nSampleY3 = Sample.CH3 ? nY3High : nY3Low;
		}
		if ( en4 )
		{
			nSampleY4 = Sample.CH4 ? nY4High : nY4Low;
		}

		int nLoY1 = nSampleY1, nHiY1 = nSampleY1, nLoY2 = nSampleY2, nHiY2 = nSampleY2;
		if ( bPeak && ( en1 || en2 ) )
		{
			BIOS::ADC::TSample lo, hi;
			lo.value = Sampler::GetMinAt( nIndex );
			hi.value = Sampler::GetMaxAt( nIndex );
			if ( en1 && !bAverage1 )
			{
				si16 a = Settings.CH1Calib.Correct( Ch1fast, (si16)lo.CH1 );
				si16 b = Settings.CH1Calib.Correct( Ch1fast, (si16)hi.CH1 );
				CUtils::Clamp<si16>( a, 0, 255 );
				CUtils::Clamp<si16>( b, 0, 255 );
				a = (a*(H))>>8; b = (b*(H))>>8;
				nLoY1 = min( a, b ); nHiY1 = max( a, b );
			}
			if ( en2 && !bAverage2 )
			{
				si16 a = Settings.CH2Calib.Correct( Ch2fast, (si16)lo.CH2 );
				si16 b = Settings.CH2Calib.Correct( Ch2fast, (si16)hi.CH2 );
				CUtils::Clamp<si16>( a, 0, 255 );
				CUtils::Clamp<si16>( b, 0, 255 );
				a = (a*(H))>>8; b = (b*(H))>>8;
				nLoY2 = min( a, b ); nHiY2 = max( a, b );
			}
		}

		if ( bHist && bStore )
		{
			Phosphor::StoreTY( x, 0, en1 ? nSampleY1 : Phosphor::None );
			Phosphor::StoreTY( x, 1, en2 ? nSampleY2 : Phosphor::None );
		}

		if ( bFill && !bHist )
		{
			// area between the trace and its 0 V level, mixed where both overlap
			int nB1 = 1, nT1 = 0, nB2 = 1, nT2 = 0;
			if ( en1 )
			{
				nB1 = min( nSampleY1, nZeroY1 );
				nT1 = max( nSampleY1, nZeroY1 );
			}
			if ( en2 )
			{
				nB2 = min( nSampleY2, nZeroY2 );
				nT2 = max( nSampleY2, nZeroY2 );
			}
			for ( int _y = nB2; _y <= nT2; _y++ )
				column[_y] = ( _y >= nB1 && _y <= nT1 ) ? clrShade12 : clrShade2;
			for ( int _y = nB1; _y <= nT1; _y++ )
				if ( _y < nB2 || _y > nT2 )
					column[_y] = clrShade1;
		}

		if ( en3 )
		{
			if ( !bLines )
				column[nSampleY3] = clr3;
			else
			{
				if ( nPrev3 == -1 )
					nPrev3 = nSampleY3;
				int nBottom = min(nSampleY3, nPrev3);
				int nTop = max(nSampleY3, nPrev3);
				for ( int _y = nBottom; _y <= nTop; _y++)
					column[_y] = clr3;
				nPrev3 = nSampleY3;
			}
		}
		if ( en4 )
		{
			if ( !bLines )
				column[nSampleY4] = clr4;
			else
			{
				if ( nPrev4 == -1 )
					nPrev4 = nSampleY4;
				int nBottom = min(nSampleY4, nPrev4);
				int nTop = max(nSampleY4, nPrev4);
				for ( int _y = nBottom; _y <= nTop; _y++)
					column[_y] = clr4;
				nPrev4 = nSampleY4;
			}
		}
		// references: their values here (also for the math)
		float arrRefV[Tools::Refs];
		bool arrRefHave[Tools::Refs];
		for ( int r = 0; r < Tools::Refs; r++ )
		{
			arrRefHave[r] = bAnyRef && Tools::RefValue( r, nIndex, arrRefV[r] );
			if ( !arrRefOn[r] || !arrRefHave[r] )
			{
				arrPrevRef[r] = -1;
				continue;
			}
			int nY = r < 2 ? arrRefZero[r] + (int)( arrRefV[r] * arrRefK[r] ) :
				( arrRefV[r] > 0.5f ? arrRefHigh[r] : arrRefLow[r] );
			CUtils::Clamp<int>( nY, 0, H - 1 );
			if ( arrPrevRef[r] < 0 )
				arrPrevRef[r] = nY;
			for ( int _y = min( nY, arrPrevRef[r] ); _y <= max( nY, arrPrevRef[r] ); _y++ )
				column[_y] = Tools::arrRefColor[r];
			arrPrevRef[r] = nY;
		}

		// math of A, B, C (a missing operand: no point)
		float m = 0;
		bool bMath = nMath != 0 && MathCh::At( nIndex, nIndex < nMaxIndex ? Sample.value : BIOS::ADC::NoData, arrRefV, arrRefHave, m );
		if ( !bMath )
			nPrevm = -1;
		if ( bMath )
		{
			int nY = H / 2 + (int)( m * fMathK );
			CUtils::Clamp<int>( nY, 0, H - 1 );
			if ( nPrevm == -1 )
				nPrevm = nY;
			int nBottom = min( nY, nPrevm ), nTop = max( nY, nPrevm );
			for ( int _y = nBottom; _y <= nTop; _y++ )
				column[_y] = clrm;
			nPrevm = nY;
		}

		// mask envelope (tab Mask): the low and high lines
		if ( bMask )
		{
			int nLow, nHigh;
			Mask::Envelope( x, nLow, nHigh );
			int yl = ( nLow * H ) >> 8, yh = ( nHigh * H ) >> 8;
			if ( nPrevMaskL < 0 ) { nPrevMaskL = yl; nPrevMaskH = yh; }
			for ( int _y = min( yl, nPrevMaskL ); _y <= max( yl, nPrevMaskL ); _y++ )
				column[_y] = clrMask;
			for ( int _y = min( yh, nPrevMaskH ); _y <= max( yh, nPrevMaskH ); _y++ )
				column[_y] = clrMask;
			nPrevMaskL = yl; nPrevMaskH = yh;
		}

		if ( bHist )
		{
			_PhosphorColumn( column, x, bLines, bGraded, bHistEn1, bHistEn2, clr1, clr2 );
		} else
		{
		if ( en2 && bPeak && !bAverage2 )
		{
			// the band, joined to the band of the previous column
			int nBottom = nLoY2, nTop = nHiY2;
			if ( bLines && nPrevLo2 >= 0 )
			{
				nBottom = min( nBottom, nPrevHi2 );
				nTop = max( nTop, nPrevLo2 );
			}
			nPrevLo2 = nLoY2; nPrevHi2 = nHiY2;
			DrawBeam( column, beam2, nBottom, nTop, nBeam2, clr2, H );
		} else
		if ( en2 )
		{
			int nBottom = nSampleY2, nTop = nSampleY2;
			if ( bLines )
			{
				if ( nPrev2 == -1 )
					nPrev2 = nSampleY2;
				nBottom = min(nSampleY2, nPrev2);
				nTop = max(nSampleY2, nPrev2);
				nPrev2 = nSampleY2;
			}
			DrawBeam( column, beam2, nBottom, nTop, nBeam2, clr2, H );
		}

		if ( en1 && bPeak && !bAverage1 )
		{
			int nBottom = nLoY1, nTop = nHiY1;
			if ( bLines && nPrevLo1 >= 0 )
			{
				nBottom = min( nBottom, nPrevHi1 );
				nTop = max( nTop, nPrevLo1 );
			}
			nPrevLo1 = nLoY1; nPrevHi1 = nHiY1;
			DrawBeam( column, beam1, nBottom, nTop, nBeam1, clr1, H );
		} else
		if ( en1 )
		{
			int nBottom = nSampleY1, nTop = nSampleY1;
			if ( bLines )
			{
				if ( nPrev1 == -1 )
					nPrev1 = nSampleY1;
				nBottom = min(nSampleY1, nPrev1);
				nTop = max(nSampleY1, nPrev1);
				nPrev1 = nSampleY1;
			}
			DrawBeam( column, beam1, nBottom, nTop, nBeam1, clr1, H );
		}
		}

		// decoded protocol data
		if ( bDecode )
			DecodeUi::RenderColumn( column, H, nIndex );

		// trigger cursor drawn over the traces in white, so it stays visible
		// while the level (Y) or position (X) is being changed
		if ( bTrigger && (x & 1) == 1 )
		{
			ui16 y = (Settings.Trig.nLevel*(H))>>8;
			column[y] = RGB565(ffffff);
		}
		{
			int d = (int)x - nTrigMark;
			if ( d >= -3 && d <= 3 )
			{
				int h = 4 - ( d < 0 ? -d : d );
				for ( int k = 0; k < h; k++ )
					column[H - 1 - k] = RGB565(ffffff);
			}
		}
		if ( nTriggerTime == x )
		{
			for ( int _y = 0; _y < H; _y += 3 )
				column[_y] = RGB565(ffffff);
		}
		// cursors: dashed lines in their own colors over everything, they
		// were gray full lines that could not be told from the grid
		if ( nMarkerY1 > 0 && (x & 3) < 2 )
			column[nMarkerY1] = Settings.MarkY1.u16Color;
		if ( nMarkerY2 > 0 && (x & 3) >= 2 )
			column[nMarkerY2] = Settings.MarkY2.u16Color;
		if ( nMarkerT1 == nIndex )
			for ( int _y = 0; _y < H; _y += 4 )
				column[_y] = column[_y+1] = Settings.MarkT1.u16Color;
		if ( nMarkerT2 == nIndex )
			for ( int _y = 2; _y < H; _y += 4 )
				column[_y] = column[_y+1] = Settings.MarkT2.u16Color;

		if ( m_bFull && x < 11 )
			_FullMarkers( column, x, H, nMkTrig, clrMkTrig, nMkMath, nMkZ1, nMkZ2 );

		// the corner label is not written over (drawn when it changes)
		int nKeepTop = m_bFull && x < (int)InfoW ? (int)InfoH : 0;
		if ( x <= nCut )
			NoFlicker::Column( m_rcClient.left + x, m_rcClient.top + nKeepTop, m_rcClient.top + H, column );
		else
		{
			if ( nCutTop > 0 )
			{
				BIOS::LCD::BufferBegin( CRect(m_rcClient.left + x, m_rcClient.top + nCutTop, m_rcClient.left + x + 1, m_rcClient.top + nCutTop + H - nCutTop));
				BIOS::LCD::BufferWrite( column, H - nCutTop);
				BIOS::LCD::BufferEnd();
			}
			if ( nFirstTop > 0 )
			{
				BIOS::LCD::BufferBegin( CRect(m_rcClient.left + x, m_rcClient.top, m_rcClient.left + x + 1, m_rcClient.top + nFirstTop));
				BIOS::LCD::BufferWrite( column + H - nFirstTop, nFirstTop );
				BIOS::LCD::BufferEnd();
			}
		}
	}
}

void CWndOscGraph::SetupSelection( bool& bSelection, int& nMarkerT1, int& nMarkerT2 )
{
	bSelection = ( Settings.MarkT1.Mode == CSettings::Marker::_On &&
		Settings.MarkT2.Mode == CSettings::Marker::_On );

	if ( !bSelection )
		return;
	if ( Settings.MarkT1.nValue >= Settings.MarkT2.nValue )
		return;

	nMarkerT1 = Settings.MarkT1.nValue;
	nMarkerT2 = Settings.MarkT2.nValue;
}

void CWndOscGraph::SetupMarkers( CSettings::Calibrator::FastCalc& Ch1fast, CSettings::Calibrator::FastCalc& Ch2fast,
	int& nMarkerT1, int& nMarkerT2, int& nMarkerY1, int& nMarkerY2 )
{
	const int H = m_rcClient.Height();
	if ( Settings.MarkT1.Mode == CSettings::Marker::_On )
	{
		nMarkerT1 = Settings.MarkT1.nValue;
	}
	if ( Settings.MarkT2.Mode == CSettings::Marker::_On )
	{
		nMarkerT2 = Settings.MarkT2.nValue;
	}
	if ( Settings.MarkY1.Mode == CSettings::Marker::_On )
	{
		nMarkerY1 = Settings.MarkY1.nValue;
		if ( Settings.MarkY1.Source == CSettings::Marker::_CH1 )
		{
			nMarkerY1 = Settings.CH1Calib.Correct( Ch1fast, nMarkerY1 );
		} else
		{
			nMarkerY1 = Settings.CH2Calib.Correct( Ch2fast, nMarkerY1 );
		}
		nMarkerY1 = (nMarkerY1*(H))>>8;
	}
	if ( Settings.MarkY2.Mode == CSettings::Marker::_On )
	{
		nMarkerY2 = Settings.MarkY2.nValue;
		if ( Settings.MarkY2.Source == CSettings::Marker::_CH1 )
		{
			nMarkerY2 = Settings.CH1Calib.Correct( Ch1fast, nMarkerY2 );
		} else
		{
			nMarkerY2 = Settings.CH2Calib.Correct( Ch2fast, nMarkerY2 );
		}
		nMarkerY2 = (nMarkerY2*(H))>>8;
	}
	if ( Settings.MarkY1.Mode == CSettings::Marker::_Auto )
	{
		nMarkerY1 = Sampler::GetAt( Settings.MarkT1.nValue );
		if ( Settings.MarkY1.Source == CSettings::Marker::_CH1 )
		{
			nMarkerY1 = (ui8)((nMarkerY1) & 0xff);
			Settings.MarkY1.nValue = nMarkerY1;
			nMarkerY1 = Settings.CH1Calib.Correct( Ch1fast, nMarkerY1 );
		} else
		{
			nMarkerY1 = (ui8)((nMarkerY1>>8) & 0xff);
			Settings.MarkY1.nValue = nMarkerY1;
			nMarkerY1 = Settings.CH2Calib.Correct( Ch2fast, nMarkerY1 );
		}
		nMarkerY1 = (nMarkerY1*(H))>>8;
	}
	if ( Settings.MarkY2.Mode == CSettings::Marker::_Auto )
	{
		nMarkerY2 = Sampler::GetAt( Settings.MarkT2.nValue );
		if ( Settings.MarkY2.Source == CSettings::Marker::_CH1 )
		{
			nMarkerY2 = (ui8)((nMarkerY2) & 0xff);
			Settings.MarkY2.nValue = nMarkerY2;
			nMarkerY2 = Settings.CH1Calib.Correct( Ch1fast, nMarkerY2 );
		} else
		{
			nMarkerY2 = (ui8)((nMarkerY2>>8) & 0xff);
			Settings.MarkY2.nValue = nMarkerY2;
			nMarkerY2 = Settings.CH2Calib.Correct( Ch2fast, nMarkerY2 );
		}
		nMarkerY2 = (nMarkerY2*(H))>>8;
	}
	if ( nMarkerY1 >= H )
		nMarkerY1 = -1;
	if ( nMarkerY2 >= H )
		nMarkerY2 = -1;
}

void CWndOscGraph::GetCurrentRange(int& nBegin, int& nEnd)
{
	nBegin = Settings.Time.Shift;
	nEnd = nBegin + m_rcClient.Width();
	nEnd = min( nEnd, (int)BIOS::ADC::NumSamples );
}

// Move to better place

void CWndOscGraph::ClearAverage()
{
	memset(m_arrAverageBuf, 0, sizeof(m_arrAverageBuf));
}
void CWndOscGraph::ClearPersist()
{
	m_bPersistReset = true;
	Phosphor::Clear();
}
