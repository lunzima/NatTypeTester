// MainDlg.h - 主对话框类定义

#pragma once

#include "stdafx.h"
#include "resource.h"

class CMainDlg : public ATL::CDialogImpl<CMainDlg>, public WTL::CUpdateUI<CMainDlg>,
		public WTL::CMessageFilter, public WTL::CIdleHandler
{
public:
	enum { IDD = IDD_MAINDLG };

	virtual BOOL PreTranslateMessage(MSG* pMsg)
	{
		return IsDialogMessage(pMsg);
	}

	virtual BOOL OnIdle()
	{
		return FALSE;
	}

	BEGIN_UPDATE_UI_MAP(CMainDlg)
	END_UPDATE_UI_MAP()

	BEGIN_MSG_MAP(CMainDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_TIMER, OnTimer)
		MESSAGE_HANDLER(WM_USER + 1, OnProgress)
		MESSAGE_HANDLER(WM_USER + 2, OnTestComplete)
		MESSAGE_HANDLER(WM_USER + 3, OnTestError)
		COMMAND_ID_HANDLER(IDOK, OnOK)
		COMMAND_ID_HANDLER(IDCANCEL, OnCancel)
		COMMAND_ID_HANDLER(IDC_BUTTON_TEST, OnTest)
		COMMAND_ID_HANDLER(IDC_BUTTON_ABOUT, OnAbout)
		COMMAND_ID_HANDLER(IDC_BUTTON_COPY, OnCopy)
		COMMAND_ID_HANDLER(ID_APP_ABOUT, OnAbout)
		COMMAND_ID_HANDLER(ID_APP_EXIT, OnCancel)
		// 当下拉框选择变化时，同步到自定义服务器编辑框
		COMMAND_HANDLER(IDC_COMBO_SERVER, CBN_SELCHANGE, OnServerComboSelChange)
	END_MSG_MAP()

// 消息处理函数
	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnTimer(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnProgress(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnTestComplete(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnTestError(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/);
	LRESULT OnOK(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCancel(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnTest(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnAbout(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	// 服务器下拉框选择变更
	LRESULT OnServerComboSelChange(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	void CloseDialog(int nVal);

private:
	void InitializeUI();
	void RunTest();
	void UpdateStatus(const std::wstring& status);
	void UpdateResult(const std::wstring& result);
	void EnableControls(bool enable);
	
	// 控件成员
	WTL::CComboBox m_comboServer;
	WTL::CEdit m_editServer;
	WTL::CEdit m_editTimeout;
	WTL::CEdit m_editRetries;
	WTL::CButton m_btnTest;
	WTL::CButton m_checkRfc5780;
	WTL::CEdit m_editResult;
	WTL::CStatic m_staticStatus;
	WTL::CProgressBarCtrl m_progress;

	// 测试线程
	std::unique_ptr<std::thread> m_testThread;
	bool m_testing;
	int m_progressValue; // 当前进度值
	
	// 测试结果
	std::wstring m_lastResult;
	NatType m_lastNatType;
	std::wstring m_lastMappedAddr;
	NatMappingBehavior m_lastMapping;
	NatFilteringBehavior m_lastFiltering;
};
