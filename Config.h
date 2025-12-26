// Config.h - 配置管理
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// 应用程序配置
struct AppConfig {
	// 通用选项
	bool verbose = false;
	
	// 客户端模式选项
	bool clientMode = true; // 默认为客户端模式
	std::string serverHost;
	uint16_t serverPort = 0;
	std::string localIp;
	uint16_t localPort = 0;
	int timeout = 1500; // 与StunClient默认值保持一致
	int retries = 1;
	bool enableRfc5780 = false; // 是否启用RFC5780行为测试（默认关闭以提升速度）
	
	// 服务端模式选项
	bool daemonMode = false;
	uint16_t primaryPort = 3478;
	uint16_t alternatePort = 3479;
	std::vector<std::string> serverLocalIps;
};

// 解析命令行参数
AppConfig ParseCommandLine(int argc, char* argv[]);

// 打印使用帮助
void PrintUsage(const char* progName);
