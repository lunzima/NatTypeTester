// Config.cpp - 配置管理实现

#include "Config.h"
#include "ConsoleOutput.h"
#include <vector>
#include <string>
#include <cstdlib>
#include <cstdint>

void PrintUsage(const char* progName) {
	PRINTLN("====================================");
	PRINTLN(" NAT 类型检测工具");
	PRINTLN("====================================");
	NEWLINE();
	PRINTLN("Copyright (c) 2025 Lunzima <lunzima@lunzima.net>");
	PRINTLN("Licensed under the MIT License");
	NEWLINE();
	PRINTLN(std::string("用法: ") + progName + " [选项]");
	
	NEWLINE();
	PRINTLN("通用选项:");
	PRINTLN("  -h, --help, -?               显示此帮助信息");

	NEWLINE();
	PRINTLN("客户端模式（命令行客户端）选项:");
	PRINTLN("  注：在非Windows平台，此模式为默认行为。");
	PRINTLN("  -c, --client                 以命令行客户端模式运行（非Windows平台默认，无需指定）");
	PRINTLN("  -v, --verbose                显示详细输出信息");
	PRINTLN("  -s, --server <地址>          指定自定义STUN服务器 (格式: host:port)");
	PRINTLN("  -t, --timeout <毫秒>         设置初始超时(默认: 1500ms，范围: 100-30000ms)");
	PRINTLN("  -r, --retries <次数>         设置重试次数(默认: 1)");
	PRINTLN("  -p, --port <端口>            指定本地绑定端口(1-65535, 默认: 随机)");
	PRINTLN("  --enable-rfc5780             启用RFC5780行为测试(映射/过滤行为,较耗时)");
	
	NEWLINE();
	PRINTLN("服务端模式选项:");
	PRINTLN("  -d, --daemon                      以STUN服务器Daemon模式运行");
	PRINTLN("      --primary-port <端口>         服务器监听的主端口(默认: 3478)");
	PRINTLN("      --alternate-port <端口>       服务器监听的备用端口(默认: 3479)");
	PRINTLN("      --local-ips <IP列表>          服务器使用的本地IP(逗号分隔, 默认: 全部)");
	
	NEWLINE();
	PRINTLN("示例:");
	PRINTLN("  客户端模式:");
	PRINTLN(std::string("    ") + progName + "                                # 使用默认服务器测试");
	PRINTLN(std::string("    ") + progName + " -s stun.example.com:3478       # 使用自定义服务器");
	PRINTLN(std::string("    ") + progName + " -t 3000 -r 2                   # 自定义超时和重试");
	PRINTLN(std::string("    ") + progName + " -p 12345                       # 指定本地端口");
	PRINTLN(std::string("    ") + progName + " --enable-rfc5780               # 启用详细行为测试");
	
	NEWLINE();
	PRINTLN("  服务端模式:");
	PRINTLN(std::string("    ") + progName + " -d                             # 启动服务器(自动检测IP)");
	PRINTLN(std::string("    ") + progName + " -d --local-ips 192.168.1.100,192.168.1.101");
	PRINTLN(std::string("    ") + progName + " -d --primary-port 3478 --alternate-port 3479");
	
	FLUSH();
}

AppConfig ParseCommandLine(int argc, char* argv[]) {
	AppConfig config;
	
	for (int i = 1; i < argc; ++i) {
		std::string arg = argv[i];
		
		// 帮助参数
		if (arg == "-h" || arg == "--help" || arg == "-?" || arg == "/?") {
			PrintUsage(argv[0]);
			config.clientMode = false;
			config.daemonMode = false;
			return config;
		}
		// 客户端模式参数
		else if (arg == "-c" || arg == "--client" || arg == "/c") {
			config.clientMode = true;
			config.daemonMode = false;
		}
		// 详细输出参数
		else if (arg == "-v" || arg == "--verbose" || arg == "/v") {
			config.verbose = true;
		}
		// 守护进程模式参数
		else if (arg == "-d" || arg == "--daemon" || arg == "/d") {
			config.daemonMode = true;
			config.clientMode = false;
		}
		// RFC5780行为测试启用参数
		else if (arg == "--enable-rfc5780" || arg == "/enable-rfc5780") {
			config.enableRfc5780 = true;
		}
		// 服务器参数
		else if ((arg == "-s" || arg == "--server" || arg == "/s") && i + 1 < argc) {
			std::string serverStr = argv[++i];
			size_t colonPos = serverStr.find(':');
			if (colonPos != std::string::npos) {
				config.serverHost = serverStr.substr(0, colonPos);
				try {
					config.serverPort = static_cast<uint16_t>(std::stoi(serverStr.substr(colonPos + 1)));
				} catch (...) {
					config.serverPort = 3478;
				}
			} else {
				config.serverHost = serverStr;
				config.serverPort = 3478;
			}
		}
		// 本地端口参数
		else if ((arg == "-p" || arg == "--port" || arg == "/p") && i + 1 < argc) {
			try {
				int port = std::stoi(argv[++i]);
				if (port >= 1 && port <= 65535) {
					config.localPort = static_cast<uint16_t>(port);
				}
			} catch (...) {}
		}
		// 超时参数
		else if ((arg == "-t" || arg == "--timeout" || arg == "/t") && i + 1 < argc) {
			try {
				config.timeout = std::stoi(argv[++i]);
				if (config.timeout < 100) config.timeout = 100;
			} catch (...) {}
		}
		// 重试次数参数
		else if ((arg == "-r" || arg == "--retries" || arg == "/r") && i + 1 < argc) {
			try {
				config.retries = std::stoi(argv[++i]);
				if (config.retries < 0) config.retries = 0;
			} catch (...) {}
		}
		// 主端口参数
		else if ((arg == "--primary-port" || arg == "/primary-port") && i + 1 < argc) {
			try {
				config.primaryPort = static_cast<uint16_t>(std::stoi(argv[++i]));
			} catch (...) {}
		}
		// 备用端口参数
		else if ((arg == "--alternate-port" || arg == "/alternate-port") && i + 1 < argc) {
			try {
				config.alternatePort = static_cast<uint16_t>(std::stoi(argv[++i]));
			} catch (...) {}
		}
		// 本地IP列表参数
		else if ((arg == "--local-ips" || arg == "/local-ips") && i + 1 < argc) {
			std::string ips = argv[++i];
			size_t start = 0;
			size_t end = ips.find(',');
			while (end != std::string::npos) {
				config.serverLocalIps.push_back(ips.substr(start, end - start));
				start = end + 1;
				end = ips.find(',', start);
			}
			config.serverLocalIps.push_back(ips.substr(start));
		}
	}
	
	return config;
}
