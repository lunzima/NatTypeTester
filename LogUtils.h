#pragma once

#include <string>
#include <sstream>
#include <iomanip>
#include "Logger.h"

/**
 * 日志工具类 - 提供统一的日志格式化输出
 */
class LogUtils {
public:
    /**
     * 格式化服务器测试结果日志
     */
    static void LogTestResult(const std::string& serverName, uint16_t serverPort, 
                             const std::string& serverAddr, NatType result) {
        (void)result; // Unused - kept for API compatibility
        std::stringstream ss;
        ss << "测试: " << serverName << ":" << serverPort << " (" << serverAddr << ")";
        Logger::Info(ss.str());
    }

    /**
     * 格式化服务器测试成功日志
     */
    static void LogTestSuccess(const std::string& serverName, uint16_t serverPort, 
                              NatType result) {
        std::stringstream ss;
        ss << "成功: " << serverName << ":" << serverPort << " -> " << GetNatTypeString(result);
        Logger::Info(ss.str());
    }

    /**
     * 格式化服务器测试失败日志
     */
    static void LogTestFailure(const std::string& serverName, uint16_t serverPort, 
                              const std::string& error) {
        std::stringstream ss;
        ss << "失败: " << serverName << ":" << serverPort << " - " << error;
        Logger::Warning(ss.str());
    }

    /**
     * 格式化网络操作日志
     */
    static void LogNetworkOperation(const std::string& operation, const std::string& details) {
        Logger::Info(operation + ": " + details);
    }

    /**
     * 格式化成功计数日志
     */
    static void LogSuccessCount(int successCount, size_t totalCount) {
        std::stringstream ss;
        ss << "成功测试: " << successCount << "/" << totalCount;
        Logger::Info(ss.str());
    }

    /**
     * 格式化地址映射日志
     */
    static void LogMappedAddress(const std::string& serverName, uint16_t serverPort,
                                const std::string& mappedAddress) {
        std::stringstream ss;
        ss << "[" << serverName << ":" << serverPort << "] 映射地址: " << mappedAddress;
        Logger::Info(ss.str());
    }

    /**
     * 格式化NAT行为日志
     */
    static void LogNatBehavior(const std::string& serverName, uint16_t serverPort,
                              NatMappingBehavior mapping, NatFilteringBehavior filtering) {
        (void)serverPort; // Unused - kept for API compatibility
        std::stringstream ss;
        ss << "[" << serverName << "] 映射行为: " << GetNatMappingBehaviorString(mapping);
        Logger::Info(ss.str());
        ss.str(""); // 清空stringstream
        ss << "[" << serverName << "] 过滤行为: " << GetNatFilteringBehaviorString(filtering);
        Logger::Info(ss.str());
    }

    /**
     * 格式化测试结果汇总表
     */
    static void LogTestResultsHeader() {
        Logger::Info("");
        Logger::Info("====================================");
        Logger::Info(" 测试结果");
        Logger::Info("====================================");
    }

    /**
     * 格式化最终判断结果
     */
    static void LogFinalResult(NatType consensus) {
        Logger::Info("");
        Logger::Info("====================================");
        Logger::Info("最终判断: " + GetNatTypeString(consensus));
        Logger::Info("====================================");
    }

    /**
     * 格式化服务器启动日志
     */
    static void LogServerStartup(uint16_t primaryPort, uint16_t alternatePort, 
                                const std::vector<std::string>& localIps) {
        Logger::Info("正在启动STUN服务器Daemon模式...");
        Logger::Info("主端口: " + std::to_string(primaryPort));
        Logger::Info("备用端口: " + std::to_string(alternatePort));
        
        for (const auto& ip : localIps) {
            Logger::Info("监听IP: " + ip);
        }
    }

    /**
     * 格式化异常日志
     */
    static void LogException(const std::string& context, const std::string& error) {
        Logger::Error("异常: " + context + " - " + error);
    }

    /**
     * 格式化程序版本信息
     */
    static void LogVersionInfo() {
        Logger::Info("NAT类型检测工具 v1.0");
        Logger::Info("支持RFC 3489/5389/5780/8489标准");
    }

private:
    LogUtils() = default; // 防止实例化
};