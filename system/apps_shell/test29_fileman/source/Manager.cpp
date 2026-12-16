#include "Manager.h"

#include "../../os_host/source/gui/Gui.h"
#include "../../os_host/source/framework/Utils.h"
#include "../../os_host/source/framework/BufferedIo.h"
#include "../../os_host/source/framework/Serialize.h"

#include "Icons.h"

#define MaxLines 14

int nSelected = 0;
int nScroll = 0;
bool bFirstAccess = false;
//bool mCheckAutorun = false;
bool redrawTimer = false;

const char CShapes_sel_left[] =
"\x0e"
"              "
"              "
"              "
"              "
"  ..........  "
" ............ "
".............."
"..............";

const char CShapes_sel_right[] =
"\x0e"
".............."
".............."
" ............ "
"  ..........  "
"              "
"              "
"              "
"              ";

void CFolder::Init()
{
        mpFlashReadRange = (uint32_t*)BIOS::SYS::GetAttribute(BIOS::SYS::EAttribute::FlashReadRange);
        mpFlashWriteRange = (uint32_t*)BIOS::SYS::GetAttribute(BIOS::SYS::EAttribute::FlashWriteRange);
        mpFlashAlertRange = (uint32_t*)BIOS::SYS::GetAttribute(BIOS::SYS::EAttribute::FlashAlertRange);

	if (!mpFlashReadRange)
		return;

	_ASSERT(mpFlashReadRange && mpFlashWriteRange && mpFlashAlertRange);

	mpFlashWriteRange[0] = -1;
	mpFlashWriteRange[1] = 0;
}

void CFolder::BeginRead()
{
	if (!mpFlashReadRange)
		return;

	mpFlashReadRange[0] = -1;
	mpFlashReadRange[1] = 0;
}

void CFolder::EndRead()
{
	if (!mpFlashReadRange)
		return;

	if (mpFlashReadRange[0] <= mpFlashReadRange[1])
	{
		mCurrentFolderMin = mpFlashReadRange[0];
		mCurrentFolderMax = mpFlashReadRange[1];
	} else 
	{
		// nothing was read - probably accessed from cache?
	}

	mpFlashAlertRange[0] = mCurrentFolderMin;
	mpFlashAlertRange[1] = mCurrentFolderMax;
	mAlertSet = mCurrentFolderMin <= mCurrentFolderMax;

	if (bFirstAccess)
	{
		BeginRead();
	}
}


void CFolder::Test()
{
/*
	int y = BIOS::LCD::Height-14;
        CRect rcBack( 0, y, BIOS::LCD::Width, y+14);
	GUI::Background(rcBack, RGB565(404040), RGB565(404040));
	BIOS::LCD::Printf( 4, y, RGB565(808080), RGBTRANS, "Access: RD %d..%d WR %d..%d AL %d..%d", (int)mCurrentFolderMin/BIOS::FAT::SectorSize, (int)mCurrentFolderMax/BIOS::FAT::SectorSize,
(int)mpFlashWriteRange[0]/BIOS::FAT::SectorSize, (int)mpFlashWriteRange[1]/BIOS::FAT::SectorSize,
(int)mpFlashAlertRange[0]/BIOS::FAT::SectorSize, (int)mpFlashAlertRange[1]/BIOS::FAT::SectorSize);

mpFlashReadRange[0] = -1;
mpFlashReadRange[1] = 0;
mpFlashWriteRange[0] = -1;
mpFlashWriteRange[1] = 0;
*/
}

bool CFolder::CheckModification()
{
	if (!mpFlashReadRange)
		return false;

	if (bFirstAccess && (
             (mpFlashReadRange[0] <= mpFlashReadRange[1]) ||
             (mpFlashWriteRange[0] <= mpFlashWriteRange[1])
           ))
	{
		// host os reads of writes fs for the first time - usb device is attached and ready to access
		bFirstAccess = false;
		BIOS::SYS::Beep(20);		
	}

	if (!mAlertSet)
		return false;
	if (mpFlashAlertRange[0] <= mpFlashAlertRange[1])
		return false;
	mAlertSet = false;
	BIOS::SYS::Beep(20);
	return true;
}

// ------------------------------------------------------------ programs
// known programs: the file, the names (English, Ukrainian), the icon, the color
struct TApp { const char* strFile; const char* strEn; const char* strUk; uint8_t nIcon; uint16_t clr; };
static const TApp arrApps[] = {
	{ "MINIOSC.ELF",  "Oscilloscope", "Осцилограф",   0, RGB565(ffff00) },
	{ "LOGIC.ELF",    "Logic",        "Логіка",       1, RGB565(40ff40) },
	{ "FREQ.ELF",     "Freq. resp.",  "АЧХ",          2, RGB565(00ffff) },
	{ "MINICAL.ELF",  "Calibration",  "Калібрування", 3, RGB565(ff9020) },
	{ "FPGATEST.ELF", "FPGA test",    "Тест FPGA",    4, RGB565(ff60ff) },
	{ "FPGALOAD.ELF", "FPGA load",    "FPGA завант.", 5, RGB565(60a0ff) },
	{ "FTIME.ELF",    "Freq vs time", "Частота(t)",   6, RGB565(ff8080) },
	{ "DMM.ELF",      "Multimeter",   "Мультиметр",   7, RGB565(ffd040) },
};
static const int OtherIcon = 8;

static bool SameName(const char* a, const char* b)
{
	for (;; a++, b++)
	{
		char ca = *a, cb = *b;
		if (ca >= 'a' && ca <= 'z') ca -= 32;
		if (cb >= 'a' && cb <= 'z') cb -= 32;
		if (ca != cb)
			return false;
		if (!ca)
			return true;
	}
}

static bool IsProgram(const char* strName)
{
	const char* pExt = strrchr(strName, '.');
	return pExt && SameName(pExt, ".ELF") && !SameName(strName, "SHELL.ELF");
}

// index in arrApps, -1 for another program
static int AppIndex(const char* strName)
{
	for (int i = 0; i < (int)COUNT(arrApps); i++)
		if (SameName(strName, arrApps[i].strFile))
			return i;
	return -1;
}

// the known programs in the order of the table, the others after them by name
/*static*/ int CWndUserManager::CompareApp( BIOS::FAT::TFindFile& fA, BIOS::FAT::TFindFile& fB )
{
	int a = AppIndex(fA.strName), b = AppIndex(fB.strName);
	if (a < 0) a = COUNT(arrApps);
	if (b < 0) b = COUNT(arrApps);
	if (a != b)
		return b - a;
	return strcmp(fB.strName, fA.strName);
}

// a small text file of the disk: the first line into str
static bool ReadLine(const char* strFile, char* str, int nMax)
{
	uint8_t sector[BIOS::FAT::SectorSize];
	str[0] = 0;
	if (BIOS::FAT::Open(strFile, BIOS::FAT::IoRead) != BIOS::FAT::EOk)
		return false;
	bool ok = BIOS::FAT::Read(sector) == BIOS::FAT::EOk;
	BIOS::FAT::Close();
	if (!ok)
		return false;
	int i = 0, j = 0;
	while (i < 16 && (sector[i] == ' ' || sector[i] >= 0x80))   // spaces, UTF-8 mark
		i++;
	while (j < nMax - 1 && i < (int)sizeof(sector) && sector[i] >= ' ' && sector[i] < 127)
		str[j++] = (char)sector[i++];
	str[j] = 0;
	return j > 0;
}

// UTF-8 text: characters, not bytes
static int TextWidth(const char* str)
{
	int n = 0;
	for (; *str; str++)
		if ((*str & 0xc0) != 0x80)
			n++;
	return n * 8;
}

// the code of a language: up to 3 letters, upper case ("" -> EN)
static void LangCode(char* code, const char* str)
{
	int n = 0;
	while (n < 3 && ((str[n] >= 'a' && str[n] <= 'z') || (str[n] >= 'A' && str[n] <= 'Z')))
	{
		code[n] = str[n] >= 'a' ? str[n] - 32 : str[n];
		n++;
	}
	code[n] = 0;
	if (n < 2)
		strcpy(code, "EN");
}

void CWndUserManager::ReadConfig()
{
	char str[16];
	ReadLine("LANG.CFG", str, sizeof(str));
	LangCode(m_strLang, str);
	m_bUk = strcmp(m_strLang, "UK") == 0;
	// SHELL.CFG: F = the file list, otherwise the programs
	ReadLine("SHELL.CFG", str, sizeof(str));
	m_bApps = !(str[0] == 'F' || str[0] == 'f');
}

void CWndUserManager::Reload()
{
	static char strRoot[1] = "";
	LoadFileList(m_bApps ? strRoot : m_strCurrentPath);
	SortFileList();
	if (nSelected >= m_arrFiles.GetSize())
		nSelected = 0;
	if (m_nApp >= m_arrFiles.GetSize())
		m_nApp = 0;
}

void CWndUserManager::SetMode(bool bApps)
{
	m_bApps = bApps;
	// remembered for the next start (written only here)
	uint8_t sector[BIOS::FAT::SectorSize];
	memset(sector, 0, sizeof(sector));
	sector[0] = bApps ? 'A' : 'F';
	sector[1] = '\n';
	if (BIOS::FAT::Open("SHELL.CFG", BIOS::FAT::IoWrite) == BIOS::FAT::EOk)
	{
		BIOS::FAT::Write(sector);
		BIOS::FAT::Close(2);
	}
	nSelected = nScroll = 0;
	m_nApp = m_nAppRow = 0;
	Reload();
	Invalidate();
}

// the language of the programs (LANG.CFG, as the System menu of the
// oscilloscope): EN and the directories of LANG/ in turn; the shell itself
// is in English or Ukrainian, the programs take the file at their start
void CWndUserManager::NextLanguage()
{
	enum { MaxLang = 8 };
	char codes[MaxLang][4];
	int n = 1;
	strcpy(codes[0], "EN");
	char path[8];
	strcpy(path, "LANG");
	if (BIOS::FAT::OpenDir(path) == BIOS::FAT::EOk)
	{
		BIOS::FAT::TFindFile f;
		while (n < MaxLang && BIOS::FAT::FindNext(&f) == BIOS::FAT::EOk)
		{
			int k = strlen(f.strName);
			if (!(f.nAtrib & BIOS::FAT::EDirectory) || f.strName[0] == '.' || k < 2 || k > 3)
				continue;
			char c[4];
			LangCode(c, f.strName);
			if (strcmp(c, "EN") != 0)
				strcpy(codes[n++], c);
		}
	}
	int i = 0;
	while (i < n && strcmp(codes[i], m_strLang) != 0)
		i++;
	const char* next = codes[(i + 1) % n];       // an unknown code: the first after EN
	if (n == 1)
	{
		BIOS::SYS::Beep(100);                    // no LANG/ directory: English only
		PaintHint(m_bUk ? "Немає теки LANG/" : "No LANG/ directory");
		return;
	}
	uint8_t sector[BIOS::FAT::SectorSize];
	memset(sector, 0, sizeof(sector));
	int len = strlen(next);
	memcpy(sector, next, len);
	sector[len++] = '\r';
	sector[len++] = '\n';
	if (BIOS::FAT::Open("LANG.CFG", BIOS::FAT::IoWrite) != BIOS::FAT::EOk)
	{
		PaintHint(m_bUk ? "Помилка запису LANG.CFG" : "LANG.CFG: write error");
		return;
	}
	BIOS::FAT::Write(sector);
	BIOS::FAT::Close(len);
	strcpy(m_strLang, next);
	m_bUk = strcmp(m_strLang, "UK") == 0;
	Reload();
	Invalidate();
}

const char* CWndUserManager::AppsHint()
{
	static char str[48];
	strcpy(str, m_bUk ? "F1 запуск  F3 файли  F4 мова " : "F1 run  F3 files  F4 language ");
	strcat(str, m_strLang);
	return str;
}

// tiles: columns of at least 100 pixels, rows between the title and the hint
static const int AppTop = 16, AppBottom = BIOS::LCD::Height - 14;
static const int AppCols = BIOS::LCD::Width / 100, AppRows = (AppBottom - AppTop) / 100;
static const int TileW = BIOS::LCD::Width / AppCols, TileH = (AppBottom - AppTop) / AppRows;

void CWndUserManager::PaintTitle(const char* strTitle)
{
	CRect rcTop(0, 0, BIOS::LCD::Width, 16);
	GUI::Background(rcTop, RGB565(101010), RGB565(404040));
	int x = BIOS::LCD::Print(0, 0, RGB565(000000), RGB565(b0b0b0), strTitle);
	BIOS::LCD::Draw( x, 0, RGB565(b0b0b0), RGBTRANS, CShapes_sel_right);
}

void CWndUserManager::PaintHint(const char* strHint)
{
	CRect rcBack(0, BIOS::LCD::Height - 14, BIOS::LCD::Width, BIOS::LCD::Height);
	GUI::Background(rcBack, RGB565(404040), RGB565(404040));
	BIOS::LCD::Print( 4, rcBack.top, RGB565(b0b0b0), RGBTRANS, strHint);
	if (m_bApps && m_arrFiles.GetSize() > 0)
	{
		char str[12];
		sprintf(str, "%d/%d", m_nApp + 1, m_arrFiles.GetSize());
		BIOS::LCD::Print( BIOS::LCD::Width - 4 - TextWidth(str), rcBack.top, RGB565(b0b0b0), RGBTRANS, str);
	}
}

void CWndUserManager::DrawTile(int i, bool bSelected)
{
	int nRow = i / AppCols - m_nAppRow;
	if (nRow < 0 || nRow >= AppRows)
		return;
	CRect rcTile((i % AppCols) * TileW, AppTop + nRow * TileH, 0, 0);
	rcTile.right = rcTile.left + TileW;
	rcTile.bottom = rcTile.top + TileH;
	BIOS::LCD::Bar(rcTile, RGB565(000000));
	if (i >= m_arrFiles.GetSize())
		return;
	CRect rc(rcTile.left + 2, rcTile.top + 2, rcTile.right - 2, rcTile.bottom - 2);
	if (bSelected)
		GUI::Background(rc, RGB565(007070), RGB565(004040));
	else
		GUI::Background(rc, RGB565(303030), RGB565(181818));

	const char* strName = m_arrFiles[i].strName;
	int nApp = AppIndex(strName);
	int nIcon = nApp >= 0 ? arrApps[nApp].nIcon : OtherIcon;
	ui16 clr = nApp >= 0 ? arrApps[nApp].clr : RGB565(c0c0c0);
	if (bSelected)
	{
		CRect rcFrame(rc.left, rc.top, rc.right, rc.top + 2);
		BIOS::LCD::Bar(rcFrame, clr);
		rcFrame = CRect(rc.left, rc.bottom - 2, rc.right, rc.bottom);
		BIOS::LCD::Bar(rcFrame, clr);
	}

	// the icon twice as large, a bar for every run of set pixels
	int x0 = rcTile.left + (TileW - 48) / 2, y0 = rcTile.top + 12;
	const uint8_t* p = arrIcons[nIcon];
	for (int y = 0; y < 24; y++, p += 3)
	{
		uint32_t bits = (p[0] << 16) | (p[1] << 8) | p[2];
		for (int x = 0; x < 24; )
		{
			if (!(bits & (0x800000 >> x)))
			{
				x++;
				continue;
			}
			int x1 = x;
			while (x < 24 && (bits & (0x800000 >> x)))
				x++;
			BIOS::LCD::Bar(x0 + 2 * x1, y0 + 2 * y, x0 + 2 * x, y0 + 2 * y + 2, clr);
		}
	}

	char strLabel[16];
	const char* pLabel = strLabel;
	if (nApp >= 0)
		pLabel = m_bUk ? arrApps[nApp].strUk : arrApps[nApp].strEn;
	else
	{
		// another program: the name without .ELF
		strncpy(strLabel, strName, sizeof(strLabel) - 1);
		strLabel[sizeof(strLabel) - 1] = 0;
		char* pDot = strrchr(strLabel, '.');
		if (pDot)
			*pDot = 0;
	}
	int w = TextWidth(pLabel);
	BIOS::LCD::Print(rcTile.left + (TileW - w) / 2, y0 + 48 + 12,
		bSelected ? RGB565(ffffff) : RGB565(c0c0c0), RGBTRANS, pLabel);
}

void CWndUserManager::PaintApps()
{
	PaintTitle(m_bUk ? " Програми" : " Programs");
	int nCount = m_arrFiles.GetSize();
	if (nCount == 0)
	{
		CRect rc(0, AppTop, BIOS::LCD::Width, AppBottom);
		BIOS::LCD::Bar(rc, RGB565(000000));
		BIOS::LCD::Print(8, AppTop + 8, RGB565(c0c0c0), RGBTRANS,
			m_bUk ? "Немає програм (*.ELF)" : "No programs (*.ELF)");
	}
	else
		for (int i = m_nAppRow * AppCols; i < (m_nAppRow + AppRows) * AppCols; i++)
			DrawTile(i, i == m_nApp);
	PaintHint(AppsHint());
}

void CWndUserManager::OnKeyApps(int nKey)
{
	if (nKey == BIOS::KEY::F4)
	{
		NextLanguage();
		return;
	}
	int nCount = m_arrFiles.GetSize();
	if (nCount == 0)
		return;
	if (nKey == BIOS::KEY::Enter)
	{
		static char strRoot[1] = "";
		Exec(strRoot, m_arrFiles[m_nApp].strName);
		return;
	}
	int nOld = m_nApp;
	if (nKey == BIOS::KEY::Right && m_nApp + 1 < nCount)
		m_nApp++;
	if (nKey == BIOS::KEY::Left && m_nApp > 0)
		m_nApp--;
	if (nKey == BIOS::KEY::Down && m_nApp / AppCols < (nCount - 1) / AppCols)
		m_nApp = min(m_nApp + AppCols, nCount - 1);
	if (nKey == BIOS::KEY::Up && m_nApp >= AppCols)
		m_nApp -= AppCols;
	if (m_nApp == nOld)
		return;
	int nRow = m_nApp / AppCols;
	if (nRow < m_nAppRow || nRow >= m_nAppRow + AppRows)
	{
		m_nAppRow = nRow < m_nAppRow ? nRow : nRow - AppRows + 1;
		PaintApps();
		return;
	}
	DrawTile(nOld, false);
	DrawTile(m_nApp, true);
	PaintHint(AppsHint());
}

void CWndUserManager::InitFileList()
{
	m_arrFiles.Init( m_arrFilesData, COUNT(m_arrFilesData) );
}

bool CWndUserManager::LoadFileList(char* strPath)
{
	CFolder::BeginRead();
	if ( BIOS::FAT::OpenDir(strPath) != BIOS::FAT::EOk )
	{
		CFolder::EndRead();
		return false;
	}

	m_arrFiles.RemoveAll();

	BIOS::FAT::TFindFile curFile;
	if ( strPath[0] != 0 && !m_bApps )
	{
		strcpy( curFile.strName, ".." );
		curFile.nAtrib = BIOS::FAT::EDirectory;
		curFile.nDate = 0;
		curFile.nTime = 0;
		curFile.nFileLength = 0;
		m_arrFiles.Add( curFile );
	}

	while ( BIOS::FAT::FindNext( &curFile ) == BIOS::FAT::EOk )
	{
		if ( curFile.strName[0] == '.' )
			continue;
		// programs mode: only the programs, not the shell itself
		if ( m_bApps && ( ( curFile.nAtrib & BIOS::FAT::EDirectory ) || !IsProgram( curFile.strName ) ) )
			continue;
		m_arrFiles.Add( curFile );
		if ( m_arrFiles.GetSize() >= m_arrFiles.GetMaxSize() )
			break;
	}
	CFolder::EndRead();
	return true;
}

void CWndUserManager::SortFileList()
{
	m_arrFiles.Sort( m_bApps ? CompareApp : CompareFile );
/*
	if (!mCheckAutorun)
		return;
	mCheckAutorun = false;
	// TODO: check duplicity or rename?
	for (int i=0; i<m_arrFiles.GetSize(); i++)
		if (strcmp(m_arrFiles[i].strName, "AUTORUN.ELF") == 0)
		{
			Exec(m_strCurrentPath, m_arrFiles[i].strName);
			return;
		}
*/
}

CWndUserManager::CWndUserManager()
{
	strcpy( m_strCurrentPath, "" );
	strcpy( m_strLang, "EN" );
}

void CWndUserManager::Create(CWnd *pParent, ui16 dwFlags)
{
	CWnd::Create("CWndManager", dwFlags, CRect(0, 16, BIOS::LCD::Width, BIOS::LCD::Height), pParent);
	InitFileList();
	strcpy(mExtraArgument, "");
	CFolder::Init();
        SetTimer(150);
}

/*static*/ int CWndUserManager::CompareFile( BIOS::FAT::TFindFile& fA, BIOS::FAT::TFindFile& fB )
{
	auto copyext = [](char* ext, char* to) 
        { 
        	if (!ext)
		{
			*to = 0;
			return;
		}
		strcpy(to, ext+1);
        };

	auto prefix = [](BIOS::FAT::TFindFile& f)
	{
		if (f.strName[0] == '.')
			return '0';
	        if (f.nAtrib & BIOS::FAT::EDirectory)
			return '1';
		return '2';
	};

	char fileA[8];
	char fileB[8];
	fileA[0] = prefix(fA);
	fileB[0] = prefix(fB);
	copyext(strstr(fA.strName, "."), fileA+1);
	copyext(strstr(fB.strName, "."), fileB+1);

        int diff = strcmp(fileB, fileA);
        if (diff != 0)
          return diff;

	return strcmp(fB.strName, fA.strName);
}

void DrawDelimLines(int y, ui16 clr)
{
	CRect rcLine(3, y, 5, y+14);
	rcLine.Offset(13*8+4, 0);
	BIOS::LCD::Bar( rcLine, clr );
	rcLine.Offset(8*8, 0);
	BIOS::LCD::Bar( rcLine, clr );
	rcLine.Offset(10*8, 0);
	BIOS::LCD::Bar( rcLine, clr );
}

void CWndUserManager::OnPaint()
{
	if ( m_bApps )
	{
		PaintApps();
		return;
	}
	if ( HasFocus() && nSelected == -1 )
		nSelected = 0; // enters the list

	CRect rcTop(0, 0, BIOS::LCD::Width, 16);
	GUI::Background(rcTop, RGB565(101010), RGB565(404040));

        int x = 0, y = 0;
        x += BIOS::LCD::Print(x, 0, RGB565(000000), RGB565(b0b0b0), m_bUk ? " Файли" : " File Manager");
        x += BIOS::LCD::Draw( x, 0, RGB565(b0b0b0), RGBTRANS, CShapes_sel_right);

        x += 8;
        x += BIOS::LCD::Draw( x, 0, RGB565(b0b0b0), RGBTRANS, CShapes_sel_left);
        x += BIOS::LCD::Print(x, 0, RGB565(000000), RGB565(b0b0b0), "/");
        x += BIOS::LCD::Print(x, 0, RGB565(000000), RGB565(b0b0b0), m_strCurrentPath);
        x += BIOS::LCD::Draw( x, 0, RGB565(b0b0b0), RGBTRANS, CShapes_sel_right);

//	CRect rcBack( m_rcClient.left, m_rcClient.top, m_rcClient.right-8, m_rcClient.top + 20);
//	Background(rcBack, RGB565(404040), RGB565(101010));
//	Background(rcBack, RGB565(404040), RGB565(404040));
//	BIOS::LCD::Bar( m_rcClient.left, m_rcClient.top, m_rcClient.right-8, m_rcClient.top + 20, RGB565(0000b0) );
	y = 16;

	CRect rcHeading(0, y, BIOS::LCD::Width-8, y+16);
	GUI::Background(rcHeading, RGB565(202020), RGB565(202020));
	BIOS::LCD::Print( 4, y, RGB565(ffff00), RGBTRANS, "     Name       Size     Date    Time");
	DrawDelimLines(y, RGB565(0fffff));
	y += 14;

	if ( nSelected-nScroll >= MaxLines )
		nScroll = nSelected - MaxLines + 1;
	if ( nSelected != -1 && nSelected-nScroll < 0 )
		nScroll = nSelected;

	int i;
	for ( i = 0; i < MaxLines; i++)
	{
		if ( i + nScroll >= m_arrFiles.GetSize() )
			break;
		
		BIOS::FAT::TFindFile& fileInfo = m_arrFiles[i+nScroll];
		DrawLine( fileInfo, y, (nSelected == i+nScroll) );
		y += 14;
	}
	for ( ; i < MaxLines; i++)
	{
          CRect rcBack( 0, y, /*320*/BIOS::LCD::Width-8, y+14);

	  GUI::Background(rcBack, RGB565(101010), RGB565(404040));

		DrawDelimLines(y, RGB565(0fffff));
		y += 14;
	}
	DrawProgress();
	PaintHint(m_bUk ? "F1 відкрити  F3 програми  F4 аргумент" : "F1 open  F3 programs  F4 argument");
}

void CWndUserManager::DrawProgress()
{
	// update scroll pos
	CRect rcProgress(BIOS::LCD::Width-8, m_rcClient.top, BIOS::LCD::Width, m_rcClient.top + (1+MaxLines)*14);
	GUI::Background(rcProgress, RGB565(101010), RGB565(404040));
//	BIOS::LCD::Bar( rcProgress, RGB565(0000b0) );
	int nPercentTop = 0;
	int nPercentBottom = 1024;
	ui16 clr = RGB565(808080);
	if ( m_arrFiles.GetSize() > MaxLines )
	{
		nPercentTop = nScroll * 1024 / m_arrFiles.GetSize();
		nPercentBottom = (nScroll + MaxLines) * 1024 / m_arrFiles.GetSize();
		clr = RGB565(ffffff);
	} 
	CRect rcRange;
	rcRange.left = rcProgress.left + 2;
	rcRange.right = rcProgress.right - 2;
	rcRange.top = rcProgress.top + rcProgress.Height() * nPercentTop / 1024;
	rcRange.bottom = rcProgress.top + rcProgress.Height() * nPercentBottom / 1024;
	BIOS::LCD::Bar( rcRange, clr );
//	BIOS::LCD::PutPixel( rcRange.left, rcRange.top, RGB565(0000b0) );
//	BIOS::LCD::PutPixel( rcRange.right-1, rcRange.top, RGB565(0000b0) );
//	BIOS::LCD::PutPixel( rcRange.left, rcRange.bottom-1, RGB565(0000b0) );
//	BIOS::LCD::PutPixel( rcRange.right-1, rcRange.bottom-1, RGB565(0000b0) );
}

void CWndUserManager::DrawLine(int nLine, bool bHighlight)
{
	BIOS::FAT::TFindFile& fileInfo = m_arrFiles[nLine];
	DrawLine( fileInfo, 30+(nLine-nScroll)*14, bHighlight );
}

bool CWndUserManager::FixScrollPosition()
{
	if ( nSelected-nScroll >= MaxLines )
	{
		nScroll = nSelected - MaxLines + 1;
		return true;
	}
	if ( nSelected != -1 && nSelected-nScroll < 0 )
	{
		nScroll = nSelected;
		return true;
	}
	return false;
}

void CWndUserManager::DrawLine( BIOS::FAT::TFindFile& fileInfo, int y, bool bSelected )
{
	char strFile[13], strExt[4];
	char *pComma = strstr(fileInfo.strName, ".");

	bool bDir = (fileInfo.nAtrib & BIOS::FAT::EDirectory) ? true : false;
	bool bUp = false;
	//bool bSelected = (nSelected == i+nScroll);

	if ( strcmp(fileInfo.strName, "..") == 0 )
	{
		strcpy(strFile, fileInfo.strName);
		strcpy(strExt, "");
		bUp = true;
	} else
	if ( pComma )
	{
		_ASSERT( pComma );
		strcpy(strFile, fileInfo.strName);
		strFile[pComma - fileInfo.strName] = 0;

		memcpy(strExt, pComma+1, 3);
		strExt[3] = 0;
	} else
	{
		strcpy(strFile, fileInfo.strName);
		strcpy(strExt, "");
	}

	ui16 clr = bSelected ? RGB565(000000) : RGB565(00ffff);
	if ( bDir )
		clr = RGB565(ffffff);
	if ((fileInfo.nAtrib & BIOS::FAT::EHidden) || strncmp(strExt, "TM", 2) == 0)
		clr = RGB565(008080);
	ui16 clrBack = bSelected ? RGB565(00b0b0) : RGB565(0000b0);

        CRect rcBack( 0, y, /*320*/BIOS::LCD::Width-8, y+14);

	if (bSelected)
        {
#ifdef DS213
	  GUI::Background(rcBack, RGB565(008080), RGB565(00b0b0));
#else
	  GUI::Background(rcBack, RGB565(004040), RGB565(007070));
#endif
	} else {
	  GUI::Background(rcBack, RGB565(101010), RGB565(404040));
//  	  BIOS::LCD::Bar( 0, y, /*320*/400-8, y+14, clrBack );
  	}
        clrBack = RGBTRANS;

	if ( strcmp( strExt, "HEX" ) == 0 || strcmp( strExt, "ELF" ) == 0 || 
		 strcmp( strExt, "ADR" ) == 0 || strcmp( strExt, "EXE" ) == 0 )
	{
		clr = RGB565(00ff00);
	}
	if (bDir)
          clr = RGB565(ffffff);
	
	BIOS::LCD::Print( 4, y, clr, clrBack, strFile);
	if ( strExt[0] )
		BIOS::LCD::Print( 4+9*8+4, y, clr, clrBack, strExt);

	char strAux[16];
	if ( bUp )
		strcpy(strAux, "  Up");
	else if ( bDir )
		strcpy(strAux, "Folder");
	else if ( fileInfo.nFileLength < 1000000 )
		sprintf( strAux, "%6d", fileInfo.nFileLength );
	else 
		sprintf( strAux, "%5dk", fileInfo.nFileLength/1024 );

 	BIOS::LCD::Print( 4+15*8-4, y, clr, clrBack, strAux);
	const ui16 dwJpaDate = (2000 - 1980) << 9 | (1 << 5) | (1 << 0);

	if ( fileInfo.nDate != 0 && fileInfo.nDate != dwJpaDate )
	{
		sprintf( strAux, "%02d/%02d/%02d", (fileInfo.nDate>>5)&15, (fileInfo.nDate)&31, (fileInfo.nDate>>9)-20);
		BIOS::LCD::Print( 4+22*8+4, y, clr, clrBack, strAux);
		sprintf( strAux, "%02d:%02d", (fileInfo.nTime>>11), (fileInfo.nTime>>5)&63);
		BIOS::LCD::Print( 4+32*8+4, y, clr, clrBack, strAux);
	}
	
	DrawDelimLines(y, clr);
}

void CWndUserManager::OnKey(int nKey)
{
	if ( nKey == BIOS::KEY::F3 )
	{
		SetMode( !m_bApps );
		return;
	}
	if ( m_bApps )
	{
		OnKeyApps( nKey );
		return;
	}
	if ( m_arrFiles.GetSize() == 0 )
		return;
	if ( nKey == BIOS::KEY::Down ) 
	{
		if ( nSelected + 1 < m_arrFiles.GetSize() )
		{
			nSelected++;
			if ( FixScrollPosition() )
			{
				//KillTimer();
				//SetTimer(150);
				redrawTimer = true;
				DrawLine( nSelected, true );
				DrawProgress();
			}
			else
			{
				DrawLine( nSelected-1, false );
				DrawLine( nSelected, true );
			}
		}
	}
	if ( nKey == BIOS::KEY::Up ) 
	{
/*
		nSelected--;
		if ( nSelected == -1 )
			CWnd::OnKey( nKey );
		else
*/
		if (nSelected > 0)
		{
			nSelected--;
			if ( FixScrollPosition() )
			{
				redrawTimer = true;
				DrawLine( nSelected, true );
				DrawProgress();
			}
			else
			{
				DrawLine( nSelected+1, false );
				DrawLine( nSelected, true );
			}
		}
	}

	if ( nKey == BIOS::KEY::F4 )
        {
          strcpy(mExtraArgument, m_strCurrentPath);
          strcat(mExtraArgument, "/");
          strcat(mExtraArgument, m_arrFiles[nSelected].strName);
//          BIOS::OS::SetArgument(m_arrFiles[nSelected].strName);
	  m_wndMessage.Show(this, "Manager", "File selected as argument", RGB565(00FF00));
        }

	if ( nKey == BIOS::KEY::Enter )
	{
		if ( m_arrFiles[nSelected].nAtrib & BIOS::FAT::EDirectory )
		{
			char strBack[16];
			strcpy(strBack, "");
			if ( m_strCurrentPath[0] == 0 )
				strcpy(m_strCurrentPath, m_arrFiles[nSelected].strName);
			else
			{
				if ( strcmp(m_arrFiles[nSelected].strName, "..") == 0 )
				{
					char* delim = strrchr( m_strCurrentPath, '/' );
					if ( delim )
					{
						strcpy(strBack, delim+1);
						*delim = 0;
					}
					else
					{
						strcpy(strBack, m_strCurrentPath);
						strcpy(m_strCurrentPath, "");
					}
				} else
				{
					strcat(m_strCurrentPath, "/");
					strcat(m_strCurrentPath, m_arrFiles[nSelected].strName);
				}
			}
			nSelected = 0;
			nScroll = 0;
			LoadFileList(m_strCurrentPath);
			SortFileList();
			if ( strlen(strBack) != 0 )
				SelectFile( strBack );
			Invalidate();
		} else
		{
			Exec(m_strCurrentPath, m_arrFiles[nSelected].strName);
		}
	}
}

void CWndUserManager::OnTimer()
{
        if (CFolder::CheckModification())
	{
		Reload();

//		mCheckAutorun = true;
		redrawTimer = true;
	}

	if (redrawTimer)
	{
		Invalidate();	
		redrawTimer = false;
	}
}

void CWndUserManager::SelectFile(char* strName)
{
	for (int i=0; i<m_arrFiles.GetSize(); i++)
		if ( strcmp( strName, m_arrFiles[i].strName ) == 0 )
		{
			// found!
			nSelected = i;
			FixScrollPosition();
			return;
		}
	_ASSERT(0);
}


void CWndUserManager::OnMessage(CWnd* pSender, int code, uintptr_t data)
{
	// LAYOUT ENABLE/DISABLE FROM TOP MENU BAR
	if (code == ToWord('L', 'D') )
	{
		return;
	}

	if (code == ToWord('L', 'E') )
	{
		ReadConfig();
		Reload();
		// the program started last is selected
		char strLast[16];
		if ( m_bApps && ReadLine("LASTAPP.CFG", strLast, sizeof(strLast)) )
			for ( int i = 0; i < m_arrFiles.GetSize(); i++ )
				if ( SameName( strLast, m_arrFiles[i].strName ) )
				{
					m_nApp = i;
					m_nAppRow = max( 0, i / AppCols - AppRows + 1 );
				}
		return;
	}
}

void CWndUserManager::Exec(char* strPath, char* strFile)
{
	char strFullName[128];
	if ( strPath[0] == 0 )
	{
		strcpy(strFullName, "");
	} else
	{
		strcpy(strFullName, strPath);
		strcat(strFullName, "/");
	}
	strcat(strFullName, strFile);

	char* strSuffix = strrchr(strFile, '.');
	if (!strSuffix || strcmp(strSuffix, ".ELF") != 0)
	{
		m_wndMessage.Show(this, "Manager", "Unknown file suffix", RGB565(FF0000));
		return;
	}

	if (strlen(mExtraArgument) > 0)
	{
	  strcat(strFullName, " ");
	  strcat(strFullName, mExtraArgument);
	}
        BIOS::OS::SetArgument(strFullName);
}
