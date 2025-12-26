// ConsoleOutput.h - 跨平台控制台输出工具和便利宏
// 统一处理 Windows 和 Linux 下的中文字符输出
//
// 核心函数接口: 
//   ConsoleOutput::Print(text)       - 输出文本（不换行）
//   ConsoleOutput::Println(text)     - 输出文本（自动换行）
//   ConsoleOutput::Newline()         - 输出空行
//   ConsoleOutput::Flush()           - 刷新缓冲区
//
// 便利宏（推荐使用）: 
//   PRINT(text)                      - 简化的 Print
//   PRINTLN(text)                    - 简化的 Println
//   NEWLINE()                        - 简化的 Newline
//   FLUSH()                          - 简化的 Flush
//   LOG_INFO/WARNING/ERROR/DEBUG()   - 日志输出（详见下文）

#ifndef CONSOLEOUTPUT_H
#define CONSOLEOUTPUT_H

#include <string>

namespace ConsoleOutput {
	// ============================================================
	// 核心控制台输出函数
	// ============================================================
	// 用途: 安全输出字符串（自动处理编码）
	// 特点: 支持多字节编码，跨平台兼容，自动 UTF-8/GBK 转换
	
	/// 输出文本（不换行）
	void Print(const char* str);
	void Print(const std::string& str);
	
	/// 输出文本（自动换行）
	void Println(const char* str);
	void Println(const std::string& str);
	
	/// 仅输出换行符
	void Newline();
	
	/// 刷新输出缓冲区
	void Flush();
}

// ============================================================
// 便利宏（推荐在应用代码中使用）
// ============================================================

// 用户界面输出宏（包装 ConsoleOutput）
// 用途: 帮助信息、菜单、进度提示等与用户交互的输出
// 特点: 代码简洁，支持多字节编码，跨平台兼容

/// 输出文本（不换行）
#define PRINT(text) ConsoleOutput::Print(text)

/// 输出文本（自动换行）
#define PRINTLN(text) ConsoleOutput::Println(text)

/// 输出空行
#define NEWLINE() ConsoleOutput::Newline()

/// 刷新输出缓冲
#define FLUSH() ConsoleOutput::Flush()

// ============================================================
// 应用日志输出宏（使用 Logger 系统）
// ============================================================
// 用途: 应用逻辑日志、调试信息、错误追踪等
// 特点: 包含时间戳、日志级别、支持文件输出

// Logger 类的前向声明（完整定义在 Logger.h 中）
class Logger;

/// 输出信息级日志（前缀: [INFO]）
#define LOG_INFO(message) Logger::Info(message)

/// 输出警告级日志（前缀: [WARN]）
#define LOG_WARNING(message) Logger::Warning(message)

/// 输出错误级日志（前缀: [ERROR]）
#define LOG_ERROR(message) Logger::Error(message)

/// 输出调试级日志（前缀: [DEBUG]，需启用调试级别）
#define LOG_DEBUG(message) Logger::Debug(message)

// ============================================================
// 条件编译支持
// ============================================================

/// 仅在调试模式输出文本（不换行）
#ifdef _DEBUG
#define DEBUG_PRINT(text) PRINT(text)
#else
#define DEBUG_PRINT(text) (void)0
#endif

/// 仅在调试模式输出文本（换行）
#ifdef _DEBUG
#define DEBUG_PRINTLN(text) PRINTLN(text)
#else
#define DEBUG_PRINTLN(text) (void)0
#endif

/// 仅在调试模式输出调试日志
#ifdef _DEBUG
#define DEBUG_LOG(message) LOG_DEBUG(message)
#else
#define DEBUG_LOG(message) (void)0
#endif

#endif // CONSOLEOUTPUT_H
