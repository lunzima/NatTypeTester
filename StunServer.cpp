// StunServer.cpp - NAT类型测试用STUN服务器实现
// 本工具实现了一个专门用于NAT类型检测的STUN服务器，支持 RFC 3489、RFC 5389 和 RFC 5780
// 规范中用于 NAT 行为分析的核心功能。这不是一个完整的 STUN 服务器实现，而是针对 NAT 检测
// 需求优化的版本。
//
// 支持的核心功能（NAT 检测必需）: 
// - 处理 RFC3489 的 CHANGE-REQUEST 属性（区分圆锥型 NAT 的关键）
// - 提供 RFC5780 的 OTHER-ADDRESS、RESPONSE-ORIGIN 属性（NAT 行为发现）
// - 返回 XOR-MAPPED-ADDRESS（RFC5389）与 MAPPED-ADDRESS（RFC3489 兼容）
// - 校验并在响应中附带 FINGERPRINT（提升互操作性）
// - 多 IP、多端口监听（支持 RFC3489 四步测试）
// - 兼容 RFC3489 旧报文格式（无魔术 Cookie），并按旧格式回包
//
// 不支持的功能（NAT 检测不需要）: 
// - TURN 中继
// - ICE 连接建立
// - 长期凭证认证
// - TCP/TLS/DTLS 传输
// - IPv6
// - MESSAGE-INTEGRITY 属性校验
//
// 服务器架构: 
// - 多线程: 每个监听套接字独立线程
// - 支持同时监听多个本地 IP 地址
// - 为每个 IP 创建主端口与备用端口
// - 仅处理 UDP Binding 请求
//
// CHANGE-REQUEST 处理（RFC3489 核心）: 
// - CHANGE-IP (0x04): 从不同 IP 地址响应
// - CHANGE-PORT (0x02): 从不同端口响应
// - CHANGE-IP + CHANGE-PORT (0x06): 从不同 IP 和端口响应
// - 无法满足请求时不发送响应（符合规范）
//
// 响应属性策略: 
// 1. XOR-MAPPED-ADDRESS: 客户端映射地址（主要属性，RFC 5389）
// 2. MAPPED-ADDRESS: 兼容旧客户端（总是附带，RFC 3489兼容）
// 3. OTHER-ADDRESS: 选择一个不同于发送源且尽量不同于主端口的地址（RFC 5780）
// 4. RESPONSE-ORIGIN: 响应实际来源（RFC 5780）
// 5. SOFTWARE: 服务器标识 "NatTypeTester-Daemon"
// 6. FINGERPRINT: 始终附带（RFC 5389）
//
// 注意: RFC 5389/8489 中已移除以下 RFC 3489 属性: 
// - SOURCE-ADDRESS: 已在 RFC 5389 中废弃（使用 RESPONSE-ORIGIN 替代）
// - CHANGED-ADDRESS: 已在 RFC 5389 中废弃（使用 OTHER-ADDRESS 替代）
/// 部署要求: 
/// - 完整测试: 至少 2 个不同 IP × 2 个端口 = 4 个监听套接字
/// - 基本测试: 1 个 IP × 2 个端口（无法完全测试对称 NAT）
/// - 防火墙: 需允许 UDP 入站到所有配置的 IP 和端口
///
/// 与完整 STUN 服务器的区别: 
/// - 仅实现 Binding 方法，不支持 TURN 相关方法
/// - 不实现认证与长期凭证
/// - 不支持 TCP、TLS、DTLS 传输
/// - 面向 NAT 检测优化，不适用于通用 STUN 服务
///
/// 适用场景: 
/// - 企业内网 NAT 检测与分析
/// - NAT 类型测试工具配套服务器
/// - P2P 连通性预测
/// - 网络环境评估与 NAT 设备特性研究

#include "StunServer.h"
#include "Network.h"
#include "StunProtocol.h"
#include "Logger.h"
#include "Platform.h"
#include <algorithm>
#include <cstring>

StunServer::StunServer(const std::vector<std::string>& localIps,
    uint16_t primaryPort, uint16_t alternatePort)
    : m_localIpStrings(localIps), m_primaryPort(primaryPort),
    m_alternatePort(alternatePort), m_running(false) {
}

StunServer::~StunServer() {
    Stop();

    // 等待所有线程完成
    for (auto& thread : m_threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }

    // 关闭所有套接字
    std::lock_guard<std::mutex> lock(m_listenersMutex);
    for (const auto& listener : m_listeners) {
        if (Platform::IsValidSocket(listener.sock)) {
            closesocket(listener.sock);
        }
    }
}

void StunServer::Run() {
    if (m_localIpStrings.empty()) {
        Logger::Error("服务器错误: 未指定本地IP地址");
        return;
    }

    Logger::Info("正在创建监听套接字...");

    // 为每个IP在主端口和备用端口创建监听套接字
    for (const auto& ipStr : m_localIpStrings) {
        // 创建主端口套接字
        SOCKET primarySock = CreateUdpSocket(ipStr, m_primaryPort);
        if (Platform::IsValidSocket(primarySock)) {
            StunAddress addr = GetSocketName(primarySock);
            std::lock_guard<std::mutex> lock(m_listenersMutex);
            m_listeners.push_back({ primarySock, addr });
            Logger::Info("主端口监听: " + AddressToString(addr));
        }
        else {
            Logger::Warning("无法创建主端口套接字: " + ipStr + ":" + std::to_string(m_primaryPort));
        }

        // 创建备用端口套接字
        SOCKET alternateSock = CreateUdpSocket(ipStr, m_alternatePort);
        if (Platform::IsValidSocket(alternateSock)) {
            StunAddress addr = GetSocketName(alternateSock);
            std::lock_guard<std::mutex> lock(m_listenersMutex);
            m_listeners.push_back({ alternateSock, addr });
            Logger::Info("备用端口监听: " + AddressToString(addr));
        }
        else {
            Logger::Warning("无法创建备用端口套接字: " + ipStr + ":" + std::to_string(m_alternatePort));
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        if (m_listeners.empty()) {
            Logger::Error("服务器错误: 无法创建任何监听套接字");
            return;
        }
    }

    Logger::Info("成功创建 " + std::to_string(m_listeners.size()) + " 个监听套接字");
    m_running.store(true);

    // 为每个监听套接字创建工作线程
    {
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        for (const auto& listener : m_listeners) {
            // 设置接收超时，使得Stop可以更快中断线程
            SetSocketRecvTimeout(listener.sock, 1000); // 1s
            m_threads.emplace_back(&StunServer::ListenerThread, this, listener);
        }
    }

    Logger::Info("STUN服务器已启动，按Ctrl+C停止...");

    // 保持主线程存活，直到服务器停止
    for (auto& thread : m_threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }

    Logger::Info("所有监听线程已退出");
}

void StunServer::Stop() {
    if (m_running.load()) {
        Logger::Info("正在停止STUN服务器...");
        m_running.store(false);

        // 关闭所有监听套接字，这会导致recvfrom解除阻塞，线程退出
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        for (auto& listener : m_listeners) {
            if (Platform::IsValidSocket(listener.sock)) {
                closesocket(listener.sock);
                listener.sock = INVALID_SOCKET; // 防止析构再次关闭
            }
        }
    }
}

void StunServer::ListenerThread(ServerSocket listener) {
    Logger::Debug("监听线程启动: " + AddressToString(listener.address));

    uint8_t buffer[STUN_MAX_MESSAGE_SIZE];
    while (m_running.load()) {
        if (!Platform::IsValidSocket(listener.sock)) {
            // 如果套接字无效，稍作等待后检查运行状态
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        sockaddr_in from_addr = {};
        socklen_t from_len = sizeof(from_addr);

        int bytes = recvfrom(listener.sock, (char*)buffer, sizeof(buffer), 0,
            (sockaddr*)&from_addr, &from_len);

        if (bytes > 0) {
            if (bytes >= STUN_HEADER_LENGTH) {
                StunAddress from;
                from.ip = ntohl(from_addr.sin_addr.s_addr);
                from.port = ntohs(from_addr.sin_port);
                HandleRequest(buffer, bytes, from, listener);
            } else {
                Logger::Warning("收到长度不足的数据包: " + std::to_string(bytes) + " 字节");
            }
        }
        else {
            // recvfrom失败或超时，检查是否仍应继续运行
            if (m_running.load()) {
                int error = Platform::GetLastSocketError();
                if (!Platform::IsSocketTimeout(error)) {
                    Logger::Warning("recvfrom失败: " + Platform::GetErrorString(error));
                    // 可能是套接字被关闭或其他错误，退出线程
                    break;
                }
                // 超时则继续循环以检查 m_running
                continue;
            } else {
                break;
            }
        }
    }

    Logger::Debug("监听线程退出: " + AddressToString(listener.address));
}

void StunServer::HandleRequest(const uint8_t* buffer, int size,
    const StunAddress& from,
    const ServerSocket& listener) {

    StunMessage request;
    // 解析请求时不需要匹配事务ID，传入 nullptr
    if (!StunProtocol::ParseMessage(buffer, size, request, nullptr) ||
        request.type != STUN_BINDING_REQUEST) {
        Logger::Warning("收到非STUN Binding请求或解析失败，来自: " + AddressToString(from));
        return; // 不是我们能处理的有效绑定请求
    }

    // 检测是否为RFC3489旧格式（无魔术Cookie）
    bool isLegacyRequest = false;
    if (size >= 8) {
        uint32_t cookieNet = 0;
        memcpy(&cookieNet, buffer + 4, sizeof(cookieNet));
        uint32_t cookie = ntohl(cookieNet);
        isLegacyRequest = (cookie != STUN_MAGIC_COOKIE);
    }
    uint8_t legacyTid16[16] = {0};
    if (isLegacyRequest && size >= 20) {
        memcpy(legacyTid16, buffer + 4, 16);
    }

    Logger::Debug("收到Binding请求: " + AddressToString(from) + " -> " + AddressToString(listener.address));

    // 处理CHANGE-REQUEST属性
    uint32_t changeFlags = request.hasChangeRequest ? request.changeRequest : 0;
    bool changeIp = (changeFlags & 0x04) != 0;
    bool changePort = (changeFlags & 0x02) != 0;

    SOCKET responseSocket = listener.sock;
    StunAddress responseOrigin = listener.address; // RFC5780 RESPONSE-ORIGIN
    bool foundAlternateSocket = false;

    if (changeIp || changePort) {
        // 尝试找到符合 CHANGE-REQUEST 的套接字
        // 策略: 优先完全匹配，其次部分匹配（仅端口或仅IP），最后使用原套接字
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        
        // 第一轮: 尝试完全匹配 (IP+Port 都不同)
        if (changeIp && changePort) {
            for (const auto& l : m_listeners) {
                bool ipDifferent = (l.address.ip != listener.address.ip);
                bool portDifferent = (l.address.port != listener.address.port);
                
                if (ipDifferent && portDifferent) {
                    responseSocket = l.sock;
                    responseOrigin = l.address;
                    foundAlternateSocket = true;
                    Logger::Debug("使用备用套接字响应(IP+Port): " + AddressToString(l.address));
                    break;
                }
            }
        }
        
        // 第二轮: 如果要求 CHANGE-IP，尝试仅切换 IP（保持端口）
        if (!foundAlternateSocket && changeIp && !changePort) {
            for (const auto& l : m_listeners) {
                bool ipDifferent = (l.address.ip != listener.address.ip);
                bool portSame = (l.address.port == listener.address.port);
                
                if (ipDifferent && portSame) {
                    responseSocket = l.sock;
                    responseOrigin = l.address;
                    foundAlternateSocket = true;
                    Logger::Debug("使用备用套接字响应(仅IP): " + AddressToString(l.address));
                    break;
                }
            }
        }
        
        // 第三轮: 如果要求 CHANGE-PORT 或部分满足 CHANGE-IP+PORT，尝试仅切换端口
        if (!foundAlternateSocket && changePort) {
            for (const auto& l : m_listeners) {
                bool ipSame = (l.address.ip == listener.address.ip);
                bool portDifferent = (l.address.port != listener.address.port);
                
                if (ipSame && portDifferent) {
                    responseSocket = l.sock;
                    responseOrigin = l.address;
                    foundAlternateSocket = true;
                    if (changeIp) {
                        // 客户端请求了 IP+Port 切换，但服务器只能切换端口
                        // 这在单IP部署时是正常行为，不应报告为错误或警告
                        Logger::Debug("满足CHANGE-PORT请求(CHANGE-IP不可用，当前配置为单IP部署): " + AddressToString(l.address));
                    } else {
                        Logger::Debug("使用备用套接字响应(仅Port): " + AddressToString(l.address));
                    }
                    break;
                }
            }
        }

        // 如果仍未找到备用套接字，检查是否应该发送响应
        if (!foundAlternateSocket) {
            // 如果要求 CHANGE-IP 且无法满足，不发送响应（符合 RFC3489 规范）
            if (changeIp) {
                Logger::Warning("无法满足CHANGE-IP请求，忽略请求（符合RFC3489规范）");
                return;
            }
            // 如果只要求 CHANGE-PORT 但无法满足，仍从原套接字响应
            Logger::Debug("无法满足CHANGE-PORT请求，从原套接字响应");
            // responseSocket 和 responseOrigin 保持为 listener 的值
        }
    }

    // 此时 responseOrigin 为实际发送的本地地址
    StunAddress sourceAddress = responseOrigin; // RFC3489 SOURCE-ADDRESS 应与发送地址一致

    // 按 RFC3489: CHANGED-ADDRESS/OTHER-ADDRESS 相对于接收该请求的地址(listener.address)进行挑选
    const StunAddress refAddr = listener.address;

    StunAddress changedAddress = {};
    StunAddress otherAddress = {};
    {
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        if (m_listeners.size() > 1) {
            // 优先选择同时不同IP且不同端口
            for (const auto& l : m_listeners) {
                if (l.address.ip != refAddr.ip && l.address.port != refAddr.port) {
                    changedAddress = l.address;
                    break;
                }
            }
            // 次选: 不同IP相同端口
            if (!changedAddress.IsValid()) {
                for (const auto& l : m_listeners) {
                    if (l.address.ip != refAddr.ip && l.address.port == refAddr.port) {
                        changedAddress = l.address;
                        break;
                    }
                }
            }
            // 备选: 相同IP不同端口
            if (!changedAddress.IsValid()) {
                for (const auto& l : m_listeners) {
                    if (l.address.ip == refAddr.ip && l.address.port != refAddr.port) {
                        changedAddress = l.address;
                        break;
                    }
                }
            }

            // OTHER-ADDRESS: 尽量选择一个不同于 refAddr 且不同于 changedAddress 的地址
            for (const auto& l : m_listeners) {
                if (l.address != refAddr && l.address != changedAddress) {
                    otherAddress = l.address;
                    break;
                }
            }
        }
    }

    // 如果仍未找到，尽量保证存在一个地址
    if (!changedAddress.IsValid() && !m_listeners.empty()) {
        // 选择第一个与refAddr不同的，否则就用第一个
        std::lock_guard<std::mutex> lock(m_listenersMutex);
        changedAddress = (m_listeners[0].address != refAddr) ? m_listeners[0].address : m_listeners.back().address;
    }
    if (!otherAddress.IsValid()) {
        otherAddress = changedAddress;
    }

    // 构造响应（最大兼容性: 旧格式请求用旧格式响应；否则用现代格式，且始终带指纹，并包含 MAPPED-ADDRESS 与 XOR-MAPPED-ADDRESS）
    StunAddress mappedAddress = from;

    std::vector<uint8_t> response;
    if (isLegacyRequest) {
        response = StunProtocol::BuildBindingResponseLegacy(
            legacyTid16,
            mappedAddress,
            sourceAddress,
            changedAddress,
            otherAddress,
            responseOrigin,
            /*addFingerprint*/ true);
    } else {
        response = StunProtocol::BuildBindingResponse(
            request.transactionId,
            mappedAddress,
            sourceAddress,
            changedAddress,
            otherAddress,
            responseOrigin,
            /*addFingerprint*/ true);
    }

    sockaddr_in to_addr = {};
    to_addr.sin_family = AF_INET;
    to_addr.sin_port = htons(from.port);
    to_addr.sin_addr.s_addr = htonl(from.ip);

    if (!Platform::IsValidSocket(responseSocket)) {
        Logger::Error("发送响应失败: 套接字无效");
        return;
    }

    int sent = sendto(responseSocket, (const char*)response.data(), (int)response.size(), 0,
        (sockaddr*)&to_addr, sizeof(to_addr));

    if (sent == (int)response.size()) {
        Logger::Debug("成功发送响应: " + AddressToString(responseOrigin) + " -> " + AddressToString(from));
    } else {
        int error = Platform::GetLastSocketError();
        Logger::Error("发送响应失败: " + Platform::GetErrorString(error));
    }
}
