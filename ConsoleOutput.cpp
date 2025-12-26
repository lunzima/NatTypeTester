// ConsoleOutput.cpp - 跨平台控制台输出工具实现

#include "ConsoleOutput.h"
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#include <vector>
#endif

namespace ConsoleOutput {

#ifdef _WIN32
	// Windows: 使用 WriteConsoleW 输出 UTF-16 以正确显示中文
	static void WriteToConsole(const char* str, bool addNewline = false) {
		HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
		DWORD consoleMode;
		bool hasConsole = (hConsole != INVALID_HANDLE_VALUE && hConsole != NULL && 
		                   GetConsoleMode(hConsole, &consoleMode));
		
		if (hasConsole && GetConsoleOutputCP() == CP_UTF8) {
			// UTF-8 控制台: 从 CP_ACP (GBK) 转换为 UTF-16 后输出
			int wideSize = MultiByteToWideChar(CP_ACP, 0, str, -1, nullptr, 0);
			if (wideSize > 0) {
				std::wstring wideStr(wideSize - 1, L'\0');
				MultiByteToWideChar(CP_ACP, 0, str, -1, &wideStr[0], wideSize);
				
				if (addNewline) {
					wideStr.push_back(L'\n');
				}
				
				DWORD written;
				WriteConsoleW(hConsole, wideStr.c_str(), 
				             static_cast<DWORD>(wideStr.length()), &written, nullptr);
				return;
			}
		}
		
		// 非 UTF-8 控制台或转换失败: 使用标准流
		std::cout << str;
		if (addNewline) {
			std::cout << '\n';
		}
	}
#else
	// Linux: 直接使用标准流（假设终端已正确配置 UTF-8）
	static void WriteToConsole(const char* str, bool addNewline = false) {
		std::cout << str;
		if (addNewline) {
			std::cout << '\n';
		}
	}
#endif

	void Print(const char* str) {
		if (str) {
			WriteToConsole(str, false);
		}
	}

	void Print(const std::string& str) {
		WriteToConsole(str.c_str(), false);
	}

	void Println(const char* str) {
		if (str) {
			WriteToConsole(str, true);
		}
	}

	void Println(const std::string& str) {
		WriteToConsole(str.c_str(), true);
	}

	void Newline() {
#ifdef _WIN32
		HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
		DWORD consoleMode;
		bool hasConsole = (hConsole != INVALID_HANDLE_VALUE && hConsole != NULL && 
		                   GetConsoleMode(hConsole, &consoleMode));
		
		if (hasConsole && GetConsoleOutputCP() == CP_UTF8) {
			DWORD written;
			WriteConsoleW(hConsole, L"\n", 1, &written, nullptr);
			return;
		}
#endif
		std::cout << '\n';
	}

	void Flush() {
		std::cout.flush();
	}

} // namespace ConsoleOutput
