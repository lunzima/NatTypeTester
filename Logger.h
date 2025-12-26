// Logger.h - 日志系统接口

#pragma once

#include <string>
#include <mutex>
#include <fstream>

class Logger {
public:
	enum class Level {
		Debug = 0,
		Info = 1,
		Warning = 2,
		Error = 3
	};

	static void SetLevel(Level level);
	static void EnableFileLogging(const std::string& filename);
	static void DisableFileLogging();

	static void Debug(const std::string& message);
	static void Info(const std::string& message);
	static void Warning(const std::string& message);
	static void Error(const std::string& message);

private:
	static void Log(Level level, const std::string& message);
	static std::string GetTimeString();
	static const char* GetPrefix(Level level);

	static Level s_level;
	static std::mutex s_mutex;
	static std::ofstream s_logFile;
	static bool s_fileLoggingEnabled;
};
