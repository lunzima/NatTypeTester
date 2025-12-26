// WinMain.cpp - Windows GUI 应用程序入口点

#include "stdafx.h"
#include "resource.h"
#include "MainDlg.h"
#include "Network.h"
#include "ConsoleOutput.h"
#include <shellapi.h>
#include <conio.h>
#include <vector>
#include <io.h>
#include <fcntl.h>
#include <locale.h> // 添加头文件用于 setlocale

// 声明 main.cpp 中的 main 函数
extern int main(int argc, char* argv[]);

CAppModule _Module;

// 将 LPWSTR 转换为 std::string (UTF-8)
std::string WideToUtf8(LPCWSTR wstr) {
	if (!wstr) return "";
	int size = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
	if (size <= 0) return "";
	std::vector<char> buffer(size);
	WideCharToMultiByte(CP_UTF8, 0, wstr, -1, buffer.data(), size, nullptr, nullptr);
	return std::string(buffer.data());
}

// 运行命令行模式
int RunConsoleMode(LPTSTR lpstrCmdLine) {
	// 分配控制台窗口
	if (!AllocConsole()) {
		::MessageBox(NULL, L"无法创建控制台窗口", L"错误", MB_OK | MB_ICONERROR);
		return 1;
	}
	
	// 重定向标准输入输出到控制台
	FILE* fp = nullptr;
	freopen_s(&fp, "CONOUT$", "w", stdout);
	freopen_s(&fp, "CONOUT$", "w", stderr);
	freopen_s(&fp, "CONIN$", "r", stdin);
	
	// 设置控制台代码页为 UTF-8
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);
	
	// 设置 C 运行时库的区域设置为 UTF-8
	// 这对于正确处理 std::cout 和 printf 系列函数很重要
	setlocale(LC_ALL, ".UTF-8");
	
	// 解析命令行参数
	int argc = 0;
	LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argvW) {
		FreeConsole();
		return 1;
	}
	
	// 转换参数为 UTF-8
	std::vector<std::string> args;
	std::vector<char*> argv;
	
	for (int i = 0; i < argc; ++i) {
		args.push_back(WideToUtf8(argvW[i]));
	}
	
	for (auto& arg : args) {
		argv.push_back(const_cast<char*>(arg.c_str()));
	}
	
	// 检查是否为守护进程模式（不需要等待按键）
	bool isDaemonMode = false;
	for (int i = 1; i < argc; ++i) {
		std::wstring arg = argvW[i];
		if (arg == L"-d" || arg == L"--daemon") {
			isDaemonMode = true;
			break;
		}
	}
	
	LocalFree(argvW);
	
	// 调用 main.cpp 中的 main 函数
	int result = main(argc, argv.data());
	
	// 等待用户按键后关闭（守护进程模式除外）
	// 守护进程模式会持续运行，由用户主动终止（Ctrl+C），不需要额外的按键提示
	if (!isDaemonMode) {
		ConsoleOutput::Newline();
		ConsoleOutput::Println("按任意键退出...");
		_getch();
	}
	
	FreeConsole();
	return result;
}

int WINAPI _tWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, LPTSTR lpstrCmdLine, int nCmdShow)
{
	// 检查是否有命令行参数（跳过程序名本身）
	int argc = 0;
	LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argc);
	bool hasCommandLineArgs = (argc > 1);  // argc > 1 表示有除程序名外的参数
	
	if (argvW) {
		LocalFree(argvW);
	}
	
	// 如果有命令行参数，进入控制台模式
	if (hasCommandLineArgs) {
		return RunConsoleMode(lpstrCmdLine);
	}
	
	// 否则继续 GUI 模式
	// 初始化网络
	if (!InitializeNetwork()) {
		::MessageBox(NULL, L"网络初始化失败", L"错误", MB_OK | MB_ICONERROR);
		return 1;
	}

	HRESULT hRes = ::CoInitialize(NULL);
	ATLASSERT(SUCCEEDED(hRes));

	// this resolves ATL window thunking problem when Microsoft Layer for Unicode (MSLU) is used
	::DefWindowProc(NULL, 0, 0, 0L);

	AtlInitCommonControls(ICC_BAR_CLASSES);	// add flags to support other controls

	hRes = _Module.Init(NULL, hInstance);
	ATLASSERT(SUCCEEDED(hRes));

	int nRet = 0;
	// BLOCK: Run application
	{
		CMainDlg dlgMain;
		WTL::CMessageLoop theLoop;
		_Module.AddMessageLoop(&theLoop);
		
		if(dlgMain.Create(NULL) == NULL)
		{
			ATLTRACE(_T("Main dialog creation failed!\n"));
			nRet = 1;
		}
		else
		{
			dlgMain.ShowWindow(nCmdShow);
			nRet = theLoop.Run();
		}

		_Module.RemoveMessageLoop();
	}

	_Module.Term();
	::CoUninitialize();

	// 清理网络
	ShutdownNetwork();

	return nRet;
}
