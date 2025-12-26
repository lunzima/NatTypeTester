// MainDlg.cpp - 主对话框实现

#include "stdafx.h"
#include "MainDlg.h"
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cwctype>

// 辅助函数: 去除前后空白
static std::wstring Trim(const std::wstring& s)
{
    size_t start = 0; while(start < s.size() && iswspace(s[start])) ++start;
    size_t end = s.size(); while(end > start && iswspace(s[end-1])) --end;
    return s.substr(start, end - start);
}

static int CompareNoCase(const std::wstring& a, const std::wstring& b)
{ return _wcsicmp(a.c_str(), b.c_str()); }

static std::wstring GetWindowTextWString(HWND h)
{
    int len = ::GetWindowTextLengthW(h);
    std::wstring r(len, L'\0');
    if(len > 0) { ::GetWindowTextW(h, &r[0], len + 1); r.resize(wcslen(r.c_str())); }
    else r.clear();
    return r;
}

// 辅助函数: 将 std::string 转换为 std::wstring
// 修改: 自动检测编码，优先尝试 UTF-8，失败则使用 ANSI/GBK
static std::wstring StringToWString(const std::string& str)
{
	if (str.empty()) return std::wstring();
	int size_needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), NULL, 0);
	if (size_needed > 0) {
		std::wstring wstrTo(size_needed, 0);
		int result = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), (int)str.size(), &wstrTo[0], size_needed);
		if (result > 0) return wstrTo;
	}
	size_needed = MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.size(), NULL, 0);
	std::wstring wstrTo(size_needed, 0);
	MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.size(), &wstrTo[0], size_needed);
	return wstrTo;
}

// 辅助函数: 将 std::wstring 转换为 std::string
static std::string WStringToString(const std::wstring& wstr)
{
	if (wstr.empty()) return std::string();
	int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
	std::string strTo(size_needed, 0);
	WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &strTo[0], size_needed, NULL, NULL);
	return strTo;
}

LRESULT CMainDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
{
	// 居中对话框
	CenterWindow();

	// 设置图标
	HICON hIcon = (HICON)::LoadImage(_Module.GetResourceInstance(), MAKEINTRESOURCE(IDI_APP_ICON), 
		IMAGE_ICON, ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
	SetIcon(hIcon, TRUE);
	HICON hIconSmall = (HICON)::LoadImage(_Module.GetResourceInstance(), MAKEINTRESOURCE(IDI_APP_ICON), 
		IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
	SetIcon(hIconSmall, FALSE);

	// 注册对象用于消息过滤和空闲更新
	WTL::CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != NULL);
	pLoop->AddMessageFilter(this);
	pLoop->AddIdleHandler(this);

	// 初始化控件
	m_comboServer.Attach(::GetDlgItem(m_hWnd, IDC_COMBO_SERVER));
	m_editServer.Attach(::GetDlgItem(m_hWnd, IDC_EDIT_SERVER));
	m_editTimeout.Attach(::GetDlgItem(m_hWnd, IDC_EDIT_TIMEOUT));
	m_editRetries.Attach(::GetDlgItem(m_hWnd, IDC_EDIT_RETRIES));
	m_btnTest.Attach(::GetDlgItem(m_hWnd, IDC_BUTTON_TEST));
	m_checkRfc5780.Attach(::GetDlgItem(m_hWnd, IDC_CHECK_RFC5780));
	m_editResult.Attach(::GetDlgItem(m_hWnd, IDC_EDIT_RESULT));
	m_staticStatus.Attach(::GetDlgItem(m_hWnd, IDC_STATIC_STATUS));
	m_progress.Attach(::GetDlgItem(m_hWnd, IDC_PROGRESS));

	InitializeUI();

	m_testing = false;
	m_progressValue = 0;
	m_lastNatType = NatType::Unknown;
	m_lastMapping = NatMappingBehavior::Unknown;
	m_lastFiltering = NatFilteringBehavior::Unknown;

	return TRUE;
}

LRESULT CMainDlg::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
{
	// 停止所有定时器
	KillTimer(1);
	KillTimer(2);
	
	// 取消注册消息过滤和空闲处理
	WTL::CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != NULL);
	pLoop->RemoveMessageFilter(this);
	pLoop->RemoveIdleHandler(this);

	// 标记不再测试，防止线程继续发送消息
	m_testing = false;
	
	// 等待测试线程结束（增加超时保护）
	if (m_testThread && m_testThread->joinable()) {
		// 给线程一些时间自然结束
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		m_testThread->join();
	}

	return 0;
}

LRESULT CMainDlg::OnOK(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	// 按 Enter 时开始测试
	if (!m_testing) {
		BOOL bHandled = FALSE;
		OnTest(0, IDC_BUTTON_TEST, NULL, bHandled);
	}
	return 0;
}

LRESULT CMainDlg::OnCancel(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	// 如果正在测试，先警告用户
	if (m_testing) {
		int result = MessageBox(L"测试正在进行中，确定要退出吗？", L"确认", MB_YESNO | MB_ICONQUESTION);
		if (result != IDYES) {
			return 0;
		}
		// 用户确认退出，标记停止测试
		m_testing = false;
	}
	
	CloseDialog(wID);
	return 0;
}

LRESULT CMainDlg::OnTest(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	if (m_testing) {
		MessageBox(L"测试正在进行中，请稍候...", L"提示", MB_OK | MB_ICONINFORMATION);
		return 0;
	}

	RunTest();
	return 0;
}

LRESULT CMainDlg::OnAbout(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	std::wstring aboutText = L"NAT 类型检测工具\n";
	aboutText += L"版本: 1.0\n\n";
	aboutText += L"支持协议: RFC 3489/5389/5780/8489\n";
	aboutText += L"用于检测 NAT 类型和行为特征\n\n";
	aboutText += L"Copyright (c) 2025 Lunzima <lunzima@lunzima.net>\n";
	aboutText += L"Licensed under the MIT License\n\n";

	MessageBox(aboutText.c_str(), L"关于", MB_OK | MB_ICONINFORMATION);
	return 0;
}

LRESULT CMainDlg::OnCopy(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	if (m_lastResult.empty()) {
		::MessageBox(m_hWnd, L"没有可复制的结果", L"提示", MB_OK | MB_ICONINFORMATION);
		return 0;
	}

	if (::OpenClipboard(m_hWnd)) {
		EmptyClipboard();
		
		size_t size = (m_lastResult.length() + 1) * sizeof(wchar_t);
		HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
		if (hMem) {
			wchar_t* pMem = (wchar_t*)GlobalLock(hMem);
			if (pMem) {
				wcscpy_s(pMem, m_lastResult.length() + 1, m_lastResult.c_str());
				GlobalUnlock(hMem);
				SetClipboardData(CF_UNICODETEXT, hMem);
			}
		}
		CloseClipboard();
		
		UpdateStatus(L"结果已复制到剪贴板");
	}
	
	return 0;
}

void CMainDlg::CloseDialog(int nVal)
{
	::DestroyWindow(m_hWnd);
	::PostQuitMessage(nVal);
}

void CMainDlg::InitializeUI()
{
	// 添加默认服务器到下拉列表
	auto servers = DefaultStunServers::GetDefaultServers();
	m_comboServer.AddString(L"[使用默认服务器]");
	for (const auto& server : servers) {
		std::wstring serverStr = StringToWString(server.first + ":" + std::to_string(server.second));
		m_comboServer.AddString(serverStr.c_str());
	}
	// 避免 CBS_SORT 导致索引变化，按文本选择占位项
	int placeholderIndex = m_comboServer.FindStringExact(-1, L"[使用默认服务器]");
	if (placeholderIndex >= 0) {
		m_comboServer.SetCurSel(placeholderIndex);
	}

	// 设置默认值（与StunClient.h和Config.h保持一致）
	m_editTimeout.SetWindowText(L"1500");
	m_editRetries.SetWindowText(L"1");
	
	// RFC5780测试默认关闭
	m_checkRfc5780.SetCheck(BST_UNCHECKED);
	
	// 设置进度条范围
	m_progress.SetRange(0, 100);
	m_progress.SetPos(0);

	// 设置结果框为多行只读
	m_editResult.SetWindowText(L"点击\"开始测试\"按钮开始 NAT 类型检测");
	
	UpdateStatus(L"就绪");
}

void CMainDlg::RunTest()
{
	m_testing = true;
	EnableControls(false);
	UpdateStatus(L"正在测试...");
	m_progress.SetPos(0);
	
	// 清空结果文本框
	m_editResult.SetWindowText(L"");
	m_lastResult.clear();
	m_lastMappedAddr.clear();
	m_lastNatType = NatType::Unknown;
	m_lastMapping = NatMappingBehavior::Unknown;
	m_lastFiltering = NatFilteringBehavior::Unknown;
	
	// 获取参数
	std::wstring serverStr = Trim(GetWindowTextWString(m_editServer));
	
	// 如果自定义服务器为空，从下拉框读取当前选择（优先取选中项文本，不然取可编辑文本）
	if (serverStr.empty()) {
		std::wstring comboText; int sel = m_comboServer.GetCurSel();
		if (sel != CB_ERR) {
			int len = m_comboServer.GetLBTextLen(sel);
			std::wstring buf(len, L'\0');
			m_comboServer.GetLBText(sel, &buf[0]);
			buf.resize(wcslen(buf.c_str()));
			comboText = buf;
		} else {
			comboText = GetWindowTextWString(m_comboServer);
		}
		comboText = Trim(comboText);
		if (CompareNoCase(comboText, L"[使用默认服务器]") != 0 && !comboText.empty()) {
			serverStr = comboText;
		}
	}
	
	int timeout = _wtoi(Trim(GetWindowTextWString(m_editTimeout)).c_str()); 
	if (timeout <= 0) timeout = 1500; // 使用与StunClient一致的默认值
	
	int retries = _wtoi(Trim(GetWindowTextWString(m_editRetries)).c_str());
	if (retries <= 0) retries = 1; // 避免0导致行为异常
	
	// 获取RFC5780测试选项
	bool enableRfc5780 = (m_checkRfc5780.GetCheck() == BST_CHECKED);
	
	// 启动进度模拟定时器（每500ms更新一次，最多到90%）
	SetTimer(1, 500, nullptr);
	
	// 复制 CString 到 std::wstring 以便捕获
	std::wstring serverWStr = serverStr; HWND hWnd = m_hWnd;  
	
	// 启动测试线程（不再detach，保持joinable，退出时join）
	m_testThread = std::make_unique<std::thread>([hWnd, serverWStr, timeout, retries, enableRfc5780, this](){
		try{
			Logger::Info("=== 开始NAT测试 ==="); 
			std::string server = WStringToString(serverWStr); 
			std::string serverHost; 
			uint16_t serverPort=3478;
			
			// 解析服务器地址，支持 IPv6 字面量 "[addr]:port"、纯 IPv6、以及 host:port
			if(!server.empty()){
				// IPv6 字面量形式，以 '[' 开头
				if(server.front()=='['){
					size_t closePos = server.find(']');
					if(closePos!=std::string::npos && closePos>1){
						serverHost = server.substr(1, closePos-1);
						// 尝试解析端口，格式可能是 "[addr]:port"
						size_t colonAfter = server.find(':', closePos);
						if(colonAfter!=std::string::npos){
							try{ int p=std::stoi(server.substr(colonAfter+1)); if(p>0 && p<65536) serverPort=(uint16_t)p; }catch(...){} 
						}
					} else serverHost = server; // 回退
				} else {
					// 查找最后一个冒号，若字符串含多个冒号且未使用方括号，视为 IPv6 未带端口，保留完整字符串
					size_t lastColon = server.rfind(':');
					if(lastColon==std::string::npos) {
						serverHost = server;
					} else {
						size_t firstColon = server.find(':');
						if(firstColon!=lastColon){
							// 多个冒号 -> 可能是 IPv6 字面量没有端口
							serverHost = server;
						} else {
							// 单个冒号 -> host:port
							serverHost = server.substr(0, lastColon);
							try{ int p=std::stoi(server.substr(lastColon+1)); if(p>0 && p<65536) serverPort=(uint16_t)p; }catch(...){} 
						}
					}
				}
			} else {
				// 使用默认服务器
				auto servers = DefaultStunServers::GetDefaultServers();
				if(!servers.empty()){
					serverHost = servers[0].first;
					serverPort = servers[0].second;
				}
			}
			
			Logger::Info("目标服务器: "+serverHost+":"+std::to_string(serverPort));
			Logger::Info("超时设置: "+std::to_string(timeout)+"ms, 重试次数: "+std::to_string(retries));
			Logger::Info("RFC5780行为测试: "+std::string(enableRfc5780?"启用":"禁用"));
			
			Logger::Info("创建STUN客户端...");
			// 执行测试
			StunClient client(serverHost, serverPort, "", 0, timeout, retries, enableRfc5780);
			
			Logger::Info("开始执行NAT类型测试...");
			NatType result = client.Test(); 
			Logger::Info("NAT类型测试完成，结果: "+GetNatTypeString(result)); 
			std::string mappedAddr = client.GetMappedAddressString(); 
			NatBehavior behavior = client.GetBehavior();
			
			// 构建结果文本
			std::wostringstream woss;
			woss << L"=================================\r\n";
			woss << L"测试服务器: " << StringToWString(serverHost+":"+std::to_string(serverPort)) << L"\r\n";
			woss << L"=================================\r\n\r\n";
			woss << L"NAT 类型: " << StringToWString(GetNatTypeString(result)) << L"\r\n";
			if(!mappedAddr.empty()) woss << L"映射地址: " << StringToWString(mappedAddr) << L"\r\n";
			if(behavior.mapping!=NatMappingBehavior::Unknown) woss << L"映射行为: " << StringToWString(GetNatMappingBehaviorString(behavior.mapping)) << L"\r\n";
			if(behavior.filtering!=NatFilteringBehavior::Unknown) woss << L"过滤行为: " << StringToWString(GetNatFilteringBehaviorString(behavior.filtering)) << L"\r\n";

			m_lastResult = woss.str(); 
			m_lastNatType = result;
			m_lastMappedAddr = StringToWString(mappedAddr); 
			m_lastMapping = behavior.mapping;
			m_lastFiltering = behavior.filtering;
			
			Logger::Info("=== NAT测试完成 ===");
			
			// 发送完成消息前检查窗口是否仍然有效
			if(::IsWindow(hWnd)) {
				::PostMessage(hWnd, WM_USER+2, 0, 0);
			}
			
		} catch (const std::exception& e) {
			Logger::Error("测试异常: "+std::string(e.what()));
			
			// 使用智能指针管理内存，避免内存泄漏
			auto error = std::make_unique<std::wstring>(L"测试失败: "+StringToWString(e.what()));
			
			// 发送错误消息前检查窗口是否仍然有效
			if(::IsWindow(hWnd)) {
				::PostMessage(hWnd, WM_USER+3, 0, (LPARAM)error.release());
			}
		} catch (...) {
			Logger::Error("未知异常");
			
			std::unique_ptr<std::wstring> error = std::make_unique<std::wstring>(L"测试失败: 未知错误");
			
			if(::IsWindow(hWnd)) {
				::PostMessage(hWnd, WM_USER+3, 0, (LPARAM)error.release());
			}
		}
	});
}

void CMainDlg::UpdateStatus(const std::wstring& status)
{
	m_staticStatus.SetWindowText(status.c_str());
}

void CMainDlg::UpdateResult(const std::wstring& result)
{
	m_editResult.SetWindowText(result.c_str());
}

void CMainDlg::EnableControls(bool enable)
{
	m_comboServer.EnableWindow(enable);
	m_editServer.EnableWindow(enable);
	m_editTimeout.EnableWindow(enable);
	m_editRetries.EnableWindow(enable);
	m_checkRfc5780.EnableWindow(enable);
	m_btnTest.EnableWindow(enable);
}

LRESULT CMainDlg::OnProgress(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& /*bHandled*/)
{
	int progress = (int)wParam;
	m_progressValue = progress;
	m_progress.SetPos(progress);
	return 0;
}

LRESULT CMainDlg::OnTestComplete(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
{
	// 停止定时器
	KillTimer(1);
	
	m_testing = false;
	// 回收工作线程，避免下次启动时析构未join的线程导致终止/卡死
	if (m_testThread && m_testThread->joinable()) {
		m_testThread->join();
	}
	m_testThread.reset();

	EnableControls(true);
	UpdateStatus(L"测试完成");
	UpdateResult(m_lastResult);
	
	// 设置进度条到100%
	m_progressValue = 100;
	m_progress.SetPos(100);
	
	// 1秒后重置进度条
	SetTimer(2, 1000, nullptr);
	
	return 0;
}

LRESULT CMainDlg::OnTestError(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/)
{
	// 停止定时器
	KillTimer(1);
	
	m_testing = false;
	// 回收工作线程，避免下次启动时析构未join的线程导致终止/卡死
	if (m_testThread && m_testThread->joinable()) {
		m_testThread->join();
	}
	m_testThread.reset();

	EnableControls(true);
	UpdateStatus(L"测试失败");
	m_progress.SetPos(0);
	m_progressValue = 0;
	
	// 使用unique_ptr安全管理内存
	std::unique_ptr<std::wstring> errorMsg(reinterpret_cast<std::wstring*>(lParam));
	if (errorMsg) {
		UpdateResult(*errorMsg);
	}
	
	return 0;
}

// 当用户切换下拉框选项时，同步到自定义服务器编辑框
LRESULT CMainDlg::OnServerComboSelChange(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
{
	std::wstring text; int sel = m_comboServer.GetCurSel();
	if(sel!=CB_ERR){ int len = m_comboServer.GetLBTextLen(sel); std::wstring buf(len, L'\0'); m_comboServer.GetLBText(sel, &buf[0]); buf.resize(wcslen(buf.c_str())); text = buf; } else { text = GetWindowTextWString(m_comboServer); }
	text = Trim(text);
	if(CompareNoCase(text, L"[使用默认服务器]")==0) m_editServer.SetWindowText(L""); else m_editServer.SetWindowText(text.c_str());
	return 0;
}

LRESULT CMainDlg::OnTimer(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& /*bHandled*/)
{
	if (wParam == 1 && m_testing) {
		// 进度条平滑增长，最多到90%（剩余10%留给完成时设置）
		if (m_progressValue < 90) {
			m_progressValue += 2; // 每500ms增加2%
			if (m_progressValue > 90) m_progressValue = 90;
			m_progress.SetPos(m_progressValue);
		}
	}
	else if (wParam == 2) {
		// 重置进度条定时器（一次性）
		KillTimer(2);
		m_progress.SetPos(0);
		m_progressValue = 0;
	}
	return 0;
}
