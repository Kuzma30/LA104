#pragma once

#include "Framework.h"
#include "Oscilloscope/Oscilloscope.h"
#include "Generator/Generator.h"
#include "ToolBar.h"

#define MainWnd (*CMainWnd::m_pInstance)

class CMainWnd : public CWnd
{
public:
	static CMainWnd	*m_pInstance;

	CWndToolBar mWndToolBar;

	CWndOscGraph		m_wndGraph;

	CWndMenuInput		m_wndMenuInput;
	CWndMenuCursor		m_wndMenuCursor;
	CWndMenuDisplay		m_wndMenuDisplay;
	CWndMenuDecode		m_wndMenuDecode;
	CWndMenuMeas		m_wndMenuMeas;
	CWndMenuTools		m_wndMenuTools;
	CWndMenuMath		m_wndMenuMath;
	CWndMenuMask		m_wndMenuMask;
	CWndMenuSystem		m_wndMenuSystem;

	CWndSigGraph		m_wndSignalGraph;
	CWndMenuGenerator	m_wndMenuGenerator;
	CWndMenuGeneratorMod	m_wndMenuGeneratorMod;
	CWndMenuGeneratorEdit	m_wndMenuGeneratorEdit;
	CWndPidGraph		m_wndPidGraph;
	CWndMenuPid			m_wndMenuPid;

	CWndMessageBox		m_wndMessage;	
	CWndZoomBar			m_wndZoomBar;
	CWndOscInfo			m_wndInfoBar;
	CWndLevelReferences	m_wndLReferences;
	CWndTimeReferences	m_wndTReferences;

	bool				mRunning{true};

	// full screen: only the oscilloscope picture, stretched, with the active
	// channel in the corner (F2 on the Input menu, F2 again leaves it)
	bool				m_bFull{false};
	int					m_nFullCh{0};		// 0: CH1, 1: CH2
	CWnd*				m_pFullFocus{nullptr};
	void EnterFull();
	void LeaveFull();
	// short F2: the full screen on / off; false: not handled, the key goes on
	bool OnShortF2();
	// keys of the full screen (all of them are taken)
	void OnFullKey(int nKey);
	void ApplyFullInput();
	void SwitchFullChannel(int nDirection);
	void ChangeFullTime(int nDirection);
	void ChangeFullVolts(int nDirection);
	
	void Create();
	virtual void OnMessage(CWnd* pSender, int code, uintptr_t data) override;
	virtual void WindowMessage(int nMsg, int nParam = 0) override;
	virtual void OnPaint() override;
	bool IsRunning();
	void ToggleRunStop();
	void AutoSet();
};
