// Main.cpp - NAT类型测试工具统一入口 (客户端/服务端)

#include "Config.h"
#include "ConsoleOutput.h"
#include "Logger.h"
#include "Network.h"
#include "Platform.h"
#include "StunClient.h"
#include "StunServer.h"
#include "DefaultStunServers.h"
#include "LogUtils.h"
#include <iomanip>
#include <map>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>
#include <atomic>
#include <csignal>
#include <mutex>

// 声明基础模块单元测试函数（定义在 Tests/UnitTests.cpp）
extern void RunBasicModuleUnitTests();

// 全局服务器指针用于信号处理
std::unique_ptr<StunServer> g_server;
// 使用 signal-safe 类型用于 signal handler 到主线程的简单通知
volatile sig_atomic_t g_shutdownRequested{0};
volatile sig_atomic_t g_receivedSignal{0};

// 线程间传递服务器线程异常的安全结构
static std::mutex g_serverExceptionMutex;
static std::exception_ptr g_serverException = nullptr;
static std::atomic<bool> g_serverExceptionFlag{false};

void signalHandler(int signum) {
    // 在 signal handler 中只执行 async-signal-safe 的最小操作：记录信号编号并设置标志
    g_receivedSignal = signum;
    g_shutdownRequested = 1; // 使用 sig_atomic_t 写操作
}

// 客户端测试线程数据结构
struct TestThreadData {
    std::string serverName;
    uint16_t serverPort;
    std::string localIp;
    uint16_t localPort;
    int timeout;
    int retries;
    bool enableRfc5780;
    NatType result;
    std::string mappedAddress;
    NatBehavior behavior;
    bool success;
    std::string errorMessage;
};

// 工作线程函数
void workerThread(TestThreadData* data) {
    std::string serverStr = data->serverName + ":" + std::to_string(data->serverPort);

    Logger::Info("测试: " + serverStr);

    try {
        StunClient client(data->serverName, data->serverPort, data->localIp,
            data->localPort, data->timeout, data->retries, data->enableRfc5780);
        data->result = client.Test();
        data->mappedAddress = client.GetMappedAddressString();
        data->behavior = client.GetBehavior();
        data->success = true;

        // 移除重复的成功日志，在结果汇总中统一输出
        if (data->result == NatType::Unknown || data->result == NatType::Blocked) {
            LogUtils::LogTestFailure(data->serverName, data->serverPort, "测试失败或被阻止");
        }
    } catch (const std::exception& e) {
        data->success = false;
        data->errorMessage = e.what();
        data->result = NatType::Unknown;
        LogUtils::LogException(serverStr, e.what());
    } catch (...) {
        data->success = false;
        data->errorMessage = "未知异常";
        data->result = NatType::Unknown;
        LogUtils::LogException(serverStr, "未知异常");
    }
}

// 运行客户端模式
int runClientMode(const AppConfig& config) {
    std::vector<std::pair<std::string, uint16_t>> servers;

    if (!config.serverHost.empty()) {
        // 用户指定了自定义服务器
        servers.push_back({config.serverHost, config.serverPort > 0 ? config.serverPort : 3478});

        // 默认只测试指定的服务器
        // 只有当明确使用了其他参数时才添加默认服务器（此功能已移除，-s 参数默认只测试单个服务器）
        // 如果未来需要同时测试多个服务器，可以多次使用 -s 参数或实现服务器列表功能
    } else {
        // 未指定服务器，使用默认服务器配置
        servers = DefaultStunServers::GetDefaultServers();
    }

    std::vector<TestThreadData> threadData(servers.size());
    std::vector<std::thread> threads;

    for (size_t i = 0; i < servers.size(); ++i) {
        threadData[i].serverName = servers[i].first;
        threadData[i].serverPort = servers[i].second;
        threadData[i].localIp = config.localIp;
        threadData[i].localPort = config.localPort;
        threadData[i].timeout = config.timeout;
        threadData[i].retries = config.retries;
        threadData[i].enableRfc5780 = config.enableRfc5780;
        threadData[i].success = false;
        threads.emplace_back([&threadData, i]() { workerThread(&threadData[i]); });
    }

    for (auto& t : threads) { 
        if (t.joinable()) t.join(); 
    }

    LogUtils::LogTestResultsHeader();

    int successCount = 0;
    for (size_t i = 0; i < threadData.size(); ++i) {
        const auto& data = threadData[i];
        if (data.success) successCount++;

        std::stringstream ss;
        ss << "[" << (i + 1) << "] " << std::setw(30) << std::left
            << (data.serverName + ":" + std::to_string(data.serverPort)) << " -> "
            << GetNatTypeString(data.result);
        Logger::Info(ss.str());

        if (data.success && !data.mappedAddress.empty()) {
            LogUtils::LogMappedAddress(data.serverName, data.serverPort, data.mappedAddress);
        }

        if (data.success && (data.behavior.mapping != NatMappingBehavior::Unknown || 
            data.behavior.filtering != NatFilteringBehavior::Unknown)) {
            LogUtils::LogNatBehavior(data.serverName, data.serverPort, 
                                   data.behavior.mapping, data.behavior.filtering);
            if (!data.behavior.details.empty()) {
                Logger::Info("行为详情: " + data.behavior.details);
            }
        }

        if (!data.success) {
            Logger::Error("错误: " + data.errorMessage);
        }
    }

    // 统计投票结果
    std::map<NatType, int> voteCounts;
    for (const auto& data : threadData) {
        if (data.success && data.result != NatType::Unknown && data.result != NatType::Blocked) {
            voteCounts[data.result]++;
        }
    }

    // 确定最终结果
    NatType consensus = NatType::Unknown; 
    int maxVotes = 0;
    for (const auto& kv : voteCounts) { 
        if (kv.second > maxVotes) { 
            maxVotes = kv.second; 
            consensus = kv.first; 
        } 
    }

    LogUtils::LogFinalResult(consensus);
    LogUtils::LogSuccessCount(successCount, threadData.size());

    if (successCount == 0) { 
        Logger::Warning("所有测试均失败，建议: 检查网络连接或防火墙设置"); 
    }

    return 0;
}

// 运行服务端模式
int runDaemonMode(const AppConfig& config) {
    // 安装信号处理器
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
#ifdef _WIN32
    signal(SIGABRT, signalHandler);
#else
    signal(SIGQUIT, signalHandler);
    signal(SIGHUP, signalHandler);
#endif

    std::vector<std::string> localIps = config.serverLocalIps;
    if (localIps.empty()) {
        auto ips = GetLocalIPs();
        for (const auto& ipAddr : ips) {
            // Use AddressToIpString which returns IP without port and handles formatting
            std::string host = AddressToIpString(ipAddr);
            if (!host.empty()) {
                localIps.push_back(host);
            }
        }
    }

    if (localIps.empty()) {
        Logger::Error("无法确定服务器模式的本地IP。请使用 --local-ips 指定");
        return 1;
    }

    g_server = std::make_unique<StunServer>(localIps, config.primaryPort, config.alternatePort);
    LogUtils::LogServerStartup(config.primaryPort, config.alternatePort, localIps);

    // 在后台线程运行服务器，以便主线程可以响应信号并使用 g_shutdownRequested 控制关闭
    std::thread serverThread([&]() {
        try {
            g_server->Run();
        } catch (...) {
            std::lock_guard<std::mutex> lock(g_serverExceptionMutex);
            g_serverException = std::current_exception();
            g_serverExceptionFlag.store(true);
        }
    });

    // 主线程等待关闭请求
    while (!g_shutdownRequested) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        // 如果服务器线程异常退出，跳出并记录（使用原子标志避免竞态）
        if (g_serverExceptionFlag.load()) break;
    }

    // 如果是外部触发的关闭，确保服务器停止（在主线程安全地调用）
    if (g_server) {
        g_server->Stop();
    }

    // 在停止前记录触发信号（如果有）——在主线程中安全地进行日志记录
    if (g_receivedSignal != 0) {
        const char* signame = "UNKNOWN";
        switch (g_receivedSignal) {
#ifdef _WIN32
        case SIGINT: signame = "SIGINT"; break;
        case SIGTERM: signame = "SIGTERM"; break;
        case SIGABRT: signame = "SIGABRT"; break;
#else
        case SIGINT: signame = "SIGINT"; break;
        case SIGTERM: signame = "SIGTERM"; break;
        case SIGQUIT: signame = "SIGQUIT"; break;
        case SIGHUP: signame = "SIGHUP"; break;
#endif
        }
        Logger::Info(std::string("收到中断信号 ") + signame + std::string(" (") + std::to_string(g_receivedSignal) + std::string(")。正在关闭..."));
    }

    if (serverThread.joinable()) {
        serverThread.join();
    }

    if (g_serverExceptionFlag.load()) {
        std::lock_guard<std::mutex> lock(g_serverExceptionMutex);
        try {
            if (g_serverException) std::rethrow_exception(g_serverException);
        } catch (const std::exception& e) {
            LogUtils::LogException("服务器运行异常", e.what());
            return 1;
        } catch (...) {
            LogUtils::LogException("服务器运行", "未知异常");
            return 1;
        }
    }

    Logger::Info("服务器已关闭");
    return 0;
}

int main(int argc, char* argv[]) {
    // 隐藏的单元测试入口: 使用特殊参数 --run-unit-tests
    if (argc >= 2) {
        std::string firstArg = argv[1];
        if (firstArg == "--run-unit-tests") {
            ConsoleOutput::Println("正在运行基础模块单元测试...");
            RunBasicModuleUnitTests();
            return 0;
        }
    }

    // 解析命令行参数
    AppConfig config = ParseCommandLine(argc, argv);

    // 如果显示了帮助信息（clientMode 和 daemonMode 都为 false），直接返回
    if (!config.clientMode && !config.daemonMode) {
        return 0;
    }

    // 初始化网络
    if (!InitializeNetwork()) { 
        Logger::Error("网络初始化失败"); 
        return 1; 
    }

    // 设置日志级别: verbose 模式显示所有日志(Debug+)，否则只显示 Info+
    Logger::SetLevel(config.verbose ? Logger::Level::Debug : Logger::Level::Info);

    // 显示版本信息
    LogUtils::LogVersionInfo();

    int result = 0; 

    try {
        if (config.daemonMode) {
            result = runDaemonMode(config); 
        } else {
            result = runClientMode(config);
        }
    } catch (const std::exception& e) {
        LogUtils::LogException("程序", e.what());
        result = 1;
    } catch (...) {
        LogUtils::LogException("程序", "未知异常");
        result = 1;
    }

    ShutdownNetwork();
    return result;
}