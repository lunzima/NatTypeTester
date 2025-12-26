// Logger.cpp - 日志系统实现

#include "Logger.h"
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/time.h>
#endif

Logger::Level Logger::s_level = Logger::Level::Info;
std::mutex Logger::s_mutex;
std::ofstream Logger::s_logFile;
bool Logger::s_fileLoggingEnabled = false;

void Logger::SetLevel(Level level) {
	std::lock_guard<std::mutex> lock(s_mutex);
	s_level = level;
}

void Logger::EnableFileLogging(const std::string& filename) {
	std::lock_guard<std::mutex> lock(s_mutex);
	if (s_logFile.is_open()) {
		s_logFile.close();
	}
	s_logFile.open(filename, std::ios::out | std::ios::app);
	s_fileLoggingEnabled = s_logFile.is_open();
}

void Logger::DisableFileLogging() {
	std::lock_guard<std::mutex> lock(s_mutex);
	if (s_logFile.is_open()) {
		s_logFile.close();
	}
	s_fileLoggingEnabled = false;
}

std::string Logger::GetTimeString() {
	time_t now = time(nullptr);
	struct tm timeinfo;
#ifdef _WIN32
	localtime_s(&timeinfo, &now);
#else
	localtime_r(&now, &timeinfo);
#endif
	
	char buffer[32];
	strftime(buffer, sizeof(buffer), "%H:%M:%S", &timeinfo);
	
	// 添加毫秒精度
#ifdef _WIN32
	SYSTEMTIME st;
	GetLocalTime(&st);
	snprintf(buffer + 8, sizeof(buffer) - 8, ".%03d", st.wMilliseconds);
#else
	struct timeval tv;
	gettimeofday(&tv, nullptr);
	snprintf(buffer + 8, sizeof(buffer) - 8, ".%03d", (int)(tv.tv_usec / 1000));
#endif
	
	return std::string(buffer);
}

const char* Logger::GetPrefix(Level level) {
	switch (level) {
	case Level::Debug:
		return "[DEBUG] ";
	case Level::Info:
		return "[INFO]  ";
	case Level::Warning:
		return "[WARN]  ";
	case Level::Error:
		return "[ERROR] ";
	default:
		return "[UNKN]  ";
	}
}

void Logger::Log(Level level, const std::string& message) {
	// 快速检查，避免不必要的锁
	if (level < s_level) {
		return;
	}

	std::lock_guard<std::mutex> lock(s_mutex);
	
	// 双重检查，确保线程安全
	if (level < s_level) {
		return;
	}

	std::string timeStr = GetTimeString();
	const char* prefix = GetPrefix(level);

	// 构建完整的日志消息
	std::ostringstream oss;
	oss << timeStr << " " << prefix << message;
	std::string fullMessage = oss.str();

	// 写入文件（如果启用）
	if (s_fileLoggingEnabled && s_logFile.is_open()) {
		s_logFile << fullMessage << std::endl;
		s_logFile.flush(); // 立即刷新以便实时查看
	}

#ifdef _WIN32
	// Windows: 检测是否有控制台窗口
	HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD consoleMode;
	bool hasConsole = (hConsole != INVALID_HANDLE_VALUE && hConsole != NULL && 
	                   GetConsoleMode(hConsole, &consoleMode));
	
	if (hasConsole) {
		// 有控制台: 输出到控制台（控制台应用）
		// 检查控制台代码页，使用相应的输出方式
		UINT codePage = GetConsoleOutputCP();
		
		if (codePage == CP_UTF8) {
			// UTF-8 控制台: 需要处理字符串编码
			// 假设源文件字符串是 GBK/CP_ACP 编码（Visual Studio 默认）
			// 先转换为 UTF-16，再输出
			
			// 第一步: 从 CP_ACP (GBK) 转换为 UTF-16
			int wideSize = MultiByteToWideChar(CP_ACP, 0, fullMessage.c_str(), -1, NULL, 0);
			if (wideSize > 0) {
				std::wstring wideMessage(wideSize - 1, L'\0');
				MultiByteToWideChar(CP_ACP, 0, fullMessage.c_str(), -1, &wideMessage[0], wideSize);
				wideMessage.push_back(L'\n');
				
				HANDLE hOutput = (level == Level::Error) ? GetStdHandle(STD_ERROR_HANDLE) : hConsole;
				DWORD written;
				WriteConsoleW(hOutput, wideMessage.c_str(), static_cast<DWORD>(wideMessage.length()), &written, NULL);
			}
		} else {
			// 非 UTF-8 控制台: 使用标准流（适用于旧版 Windows 或 GBK 控制台）
			if (level == Level::Error) {
				std::cerr << fullMessage << std::endl;
				std::cerr.flush();
			}
			else {
				std::cout << fullMessage << std::endl;
				if (level == Level::Warning) {
					std::cout.flush();
				}
			}
		}
	}
	else {
		// 无控制台: 输出到调试器（GUI 应用）
		// std::string 在 Windows 上默认使用系统 ANSI 代码页（GBK/GB2312）
		// 直接使用 CP_ACP 转换为 UTF-16
		int wideSize = MultiByteToWideChar(CP_ACP, 0, fullMessage.c_str(), -1, NULL, 0);
		
		if (wideSize > 0) {
			std::wstring wideMessage(wideSize - 1, L'\0');  // 不包含 null terminator
			MultiByteToWideChar(CP_ACP, 0, fullMessage.c_str(), -1, &wideMessage[0], wideSize);
			wideMessage.push_back(L'\n');
			OutputDebugStringW(wideMessage.c_str());
		}
	}
#else
	// Linux/Unix: 直接输出到控制台
	if (level == Level::Error) {
		std::cerr << fullMessage << std::endl;
		std::cerr.flush();
	}
	else {
		std::cout << fullMessage << std::endl;
		if (level == Level::Warning) {
			std::cout.flush();
		}
	}
#endif
}

void Logger::Info(const std::string& message) { 
	Log(Level::Info, message); 
}

void Logger::Warning(const std::string& message) {
	Log(Level::Warning, message);
}

void Logger::Error(const std::string& message) { 
	Log(Level::Error, message); 
}

void Logger::Debug(const std::string& message) {
	Log(Level::Debug, message);
}
