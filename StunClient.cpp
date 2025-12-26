// StunClient.cpp - NAT类型测试用STUN客户端实现
// 本工具实现了一个专门用于NAT类型检测的 STUN 客户端，配合支持 RFC3489/RFC5780 的服务器
// 完成经典四步测试与 NAT 行为发现。这不是通用 STUN/ICE 客户端，而是针对 NAT 检测优化的实现。
//
// 功能概述: 
// - 发送 STUN Binding 请求并解析响应（优先使用 XOR-MAPPED-ADDRESS，兼容 MAPPED-ADDRESS）
// - 基于 RFC3489 的 CHANGE-REQUEST 执行 Test I/II/III 与 I-Alt 判定 NAT 类型
// - 基于 RFC5780 的 OTHER-ADDRESS/RESPONSE-ORIGIN 辅助发现 NAT 映射与过滤行为
// - 同一 UDP 套接字完成整套测试，避免本地端口变化导致的误判
// - 完整错误处理与重试（指数退避），提升在复杂网络环境下的稳定性
//
// 协议支持与兼容性: 
// - 报文格式遵循 RFC8489（魔术 Cookie、XOR 编码、属性对齐），兼容解析旧属性
// - 使用 RFC3489 的 CHANGE-REQUEST/CHANGED-ADDRESS（已在 5389/8489 废弃），
//   但公网 STUN 服务器通常忽略该属性，导致部分测试降级
// - 支持解析 RFC5780 的 OTHER-ADDRESS、RESPONSE-ORIGIN，用于 I-Alt 与行为发现
//
// 检测流程（RFC3489 经典四步）: 
// 1) Test I: 普通 Binding 请求 -> 获得映射地址与备用地址（OTHER-ADDRESS/CHANGED-ADDRESS）
//    - 无响应 -> Blocked
//    - 本地地址=映射地址且本地非私网 -> 继续 Test II 区分 OpenInternet / Symmetric UDP Firewall
//    - 否则 -> 存在 NAT，继续 Test II
// 2) Test II: 带 CHANGE-REQUEST(IP+Port) 的请求 -> 成功则 Full Cone，否则执行 Test I-Alt
// 3) Test I-Alt: 向 OTHER-ADDRESS（优先）或 CHANGED-ADDRESS 发请求 -> 比较映射是否变化
//    - 映射改变 -> Symmetric NAT；未变 -> 继续 Test III
// 4) Test III: 带 CHANGE-REQUEST(仅 Port) 的请求 -> 成功则 Restricted Cone，否则 Port Restricted Cone
//
// RFC5780 行为发现（补充）: 
// - 映射行为（EIM/ADM/APDM）: 向不同服务器地址发送请求并比较映射
// - 过滤行为（EIF/ADF/APDF）: 利用 CHANGE-REQUEST 观察不同来源响应是否可达
//   注意: 若服务器不支持或忽略 CHANGE-REQUEST，则只能给出“未知/受限结论”
//
// 不支持/限制（与通用 STUN/ICE 客户端的区别）: 
// - 不实现 ICE 候选收集/连通性检查
// - 不实现长期凭证与 MESSAGE-INTEGRITY 校验
// - 不支持 TCP/TLS/DTLS 传输
// - 仅支持 IPv4/UDP
//
// 实现特性: 
// - 单 UDP 套接字贯穿测试，避免端口改变带来的对称 NAT 误判
// - 事务级超时与重试，指数退避，日志可追踪
// - 多服务器并行测试与结果共识（可选）
//
// 使用建议: 
// - 公网 STUN（如 Google）通常不支持 CHANGE-REQUEST/OTHER-ADDRESS，仅能获得映射地址与连通性
// - 建议配合支持 RFC5780 的服务器（如 coturn 或本项目的测试服务器）以获得完整分类
// - 结果中若标注 unsupportedChangeRequest，表示服务器忽略了 RFC3489 变更请求

#include "StunClient.h"
#include "Logger.h"
#include "Network.h"
#include "StunProtocol.h"
#include "Platform.h"
#include <cstring>
#include <sstream>
#include <vector>
#include <chrono>

#ifdef _WIN32
// Windows特殊常量: 禁用UDP套接字的ICMP Port Unreachable错误
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#endif

StunClient::StunClient(const std::string& serverHost, uint16_t serverPort,
    const std::string& localIp, uint16_t localPort,
    int timeout, int retries, bool enableRfc5780)
    : m_serverHost(serverHost), m_serverPort(serverPort), m_localIp(localIp),
    m_localPort(localPort), m_timeout(timeout), m_retries(retries), m_enableRfc5780(enableRfc5780),
    m_serverSupportsChangeRequest(true) {
    m_behavior = NatBehavior{}; // 初始化
}

StunClient::~StunClient() {
    if (Platform::IsValidSocket(m_socket)) {
        closesocket(m_socket);
    }
}

NatType StunClient::Test() {
    // 防止重入: 检查是否已有测试在进行
    bool expected = false;
    if (!m_testInProgress.compare_exchange_strong(expected, true)) {
        Logger::Error("StunClient::Test() 重入错误: 测试已在进行中或已完成");
        return NatType::Unknown;
    }

    m_serverAddress = ResolveStunServer(m_serverHost, m_serverPort);
    if (!m_serverAddress.IsValid()) {
        Logger::Error("无法解析服务器地址: " + m_serverHost);
        return NatType::Blocked;
    }
    
    // 如果测试回环服务器且未指定本地IP，自动使用回环地址
    std::string localIp = m_localIp;
    if (localIp.empty() && (m_serverAddress.ip & 0xFF000000) == 0x7F000000) {
        // 将服务器IP地址转换为字符串（不含端口）
        char ip_str[INET_ADDRSTRLEN];
        in_addr in;
        in.s_addr = htonl(m_serverAddress.ip);
        inet_ntop(AF_INET, &in, ip_str, INET_ADDRSTRLEN);
        localIp = ip_str;
        Logger::Info("检测到回环服务器地址，自动设置本地IP: " + localIp);
    }
    
    m_socket = CreateUdpSocket(localIp, m_localPort);
    if (!Platform::IsValidSocket(m_socket)) {
        Logger::Error("无法创建UDP套接字");
        return NatType::Blocked;
    }
    
    m_localAddress = GetSocketName(m_socket);
    if (!m_localAddress.IsValid()) {
        Logger::Error("无法获取本地套接字地址，测试无法继续: 本地地址未知");
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
        return NatType::Unknown;
    }
    
#ifdef _WIN32
    // Windows UDP套接字特殊处理: 禁用SIO_UDP_CONNRESET以避免ICMP错误导致套接字状态异常
    if ((m_localAddress.ip & 0xFF000000) == 0x7F000000) {
        DWORD dwBytesReturned = 0;
        BOOL bNewBehavior = FALSE;
        if (WSAIoctl(m_socket, SIO_UDP_CONNRESET, &bNewBehavior, sizeof(bNewBehavior),
                     NULL, 0, &dwBytesReturned, NULL, NULL) == SOCKET_ERROR) {
            Logger::Warning("无法禁用SIO_UDP_CONNRESET: " + Platform::GetErrorString(Platform::GetLastSocketError()));
        }
    }
#endif
    
    NatType rfc3489_type = RunRfc3489Test();
    if (m_enableRfc5780 && rfc3489_type != NatType::Blocked && rfc3489_type != NatType::Unknown) {
        Logger::Info("RFC5780行为测试已启用，开始执行详细行为发现...");
        m_behavior = DiscoverBehavior();
    } else {
        if (rfc3489_type != NatType::Blocked && rfc3489_type != NatType::Unknown) {
            Logger::Debug("RFC5780行为测试未启用，跳过详细行为发现（使用 --enable-rfc5780 启用）");
        }
    }
    
    return rfc3489_type;
}

std::string StunClient::GetMappedAddressString() const {
    if (m_mappedAddress.IsValid()) {
        return AddressToString(m_mappedAddress);
    }
    return "";
}

StunClient::TestResult StunClient::PerformTransaction(const StunAddress& server,
    uint32_t changeRequestFlags) {
    
    if (!Platform::IsValidSocket(m_socket)) {
        TestResult tr;
        tr.timeout = true;
        return tr;
    }
    
    // 早期检测: 如果已知服务器不支持CHANGE-REQUEST，且当前请求需要该功能，则快速失败
    if (!m_serverSupportsChangeRequest && changeRequestFlags != 0) {
        Logger::Debug("跳过CHANGE-REQUEST请求: 服务器已知不支持此功能");
        TestResult tr;
        tr.timeout = true;
        tr.unsupportedChangeRequest = true;
        return tr;
    }
    
    StunTransactionId tid;
    GenerateTransactionId(tid);
    // 改为携带 FINGERPRINT，提高互操作性
    auto request = StunProtocol::BuildBindingRequest(tid, changeRequestFlags, true);
    
    int attempts = m_retries + 1;
    
    // 详细日志: STUN事务开始
    Logger::Debug("STUN事务: 将进行 " + std::to_string(attempts) + " 次尝试，初始超时=" + 
        std::to_string(m_timeout) + "ms");
    
    // 优化的重试延迟策略: 
    // 1. 重试次数<2时: 所有尝试使用相同超时（快速失败）
    // 2. 重试次数>=2时: 从第三次尝试（第二次重试）开始使用指数退避（1.5倍递增）
    // 3. 最大超时限制为30秒（参考常见NAT/防火墙UDP会话超时: 一般30-300秒）
    std::vector<int> timeoutValues;
    timeoutValues.reserve(attempts);
    
    for (int i = 0; i < attempts; ++i) {
        int currentTimeout;
        
        if (m_retries < 2) {
            // 重试次数<2（即0或1次重试）: 所有尝试使用相同超时
            currentTimeout = m_timeout;
        } else {
            // 重试次数>=2: 从第三次尝试（第二次重试）开始指数退避
            if (i < 2) {
                // 第一次尝试和第二次尝试（第一次重试）: 使用初始超时
                currentTimeout = m_timeout;
            } else if (i == 2) {
                // 第三次尝试（第二次重试）: 开始指数退避
                currentTimeout = static_cast<int>(m_timeout * 1.5);
            } else {
                // 后续尝试: 继续指数退避
                currentTimeout = static_cast<int>(timeoutValues[i - 1] * 1.5);
            }
        }
        
        // 限制超时范围
        if (currentTimeout < 100) currentTimeout = 100;       // 最小100ms
        if (currentTimeout > 30000) currentTimeout = 30000;   // 最大30秒（常见NAT UDP超时范围）
        
        timeoutValues.push_back(currentTimeout);
    }
    
    for (int i = 0; i < attempts; ++i) {
        if (!SetSocketRecvTimeout(m_socket, timeoutValues[i])) {
            Logger::Warning("设置接收超时失败");
        }
        
        if (i > 0) {
            Logger::Debug("STUN事务: 尝试 " + std::to_string(i + 1) + "/" + 
                std::to_string(attempts) + ", 超时=" + std::to_string(timeoutValues[i]) + "ms");
        }
        
        sockaddr_in to_addr{};
        to_addr.sin_family = AF_INET;
        to_addr.sin_port = htons(server.port);
        to_addr.sin_addr.s_addr = htonl(server.ip);
        
        int sent = sendto(m_socket, (const char*)request.data(), (int)request.size(), 0, 
            (sockaddr*)&to_addr, sizeof(to_addr));
        
        if (sent != (int)request.size()) {
            int ec = Platform::GetLastSocketError();
            Logger::Warning("sendto失败: " + Platform::GetErrorString(ec));
            // 继续尝试，不立即失败
        }
        
        uint8_t buffer[STUN_MAX_MESSAGE_SIZE];
        sockaddr_in from_addr{};
        socklen_t from_len = sizeof(from_addr);
        
        int bytes = recvfrom(m_socket, (char*)buffer, sizeof(buffer), 0, 
            (sockaddr*)&from_addr, &from_len);
        
        if (bytes > 0) {
            // 先尝试解析响应（使用事务ID进行匹配）
            StunMessage parsed;
            bool parsedOk = StunProtocol::ParseMessage(buffer, bytes, parsed, &tid);
            uint32_t fromIp = ntohl(from_addr.sin_addr.s_addr);
            uint16_t fromPort = ntohs(from_addr.sin_port);

            if (!parsedOk) {
                // 解析失败（可能事务ID不匹配或Fingerprint错误）
                Logger::Warning("收到STUN响应但解析或事务ID匹配失败，来自: " + AddressToString({fromIp, fromPort}));
                continue;
            }

            // 如果没有CHANGE-REQUEST（期望来自相同源），但响应来自不同源，则尝试基于属性判断是否可接受
            bool expectSameSource = (changeRequestFlags == 0);
            if (expectSameSource && (fromIp != server.ip || fromPort != server.port)) {
                // 如果消息包含 RESPONSE-ORIGIN 或 SOURCE-ADDRESS，且这些字段指示原始服务器为期望的服务器，则接受
                bool originMatches = false;
                if (parsed.hasResponseOrigin) {
                    if (parsed.responseOrigin.ip == server.ip && parsed.responseOrigin.port == server.port) originMatches = true;
                }
                if (parsed.hasSourceAddress) {
                    if (parsed.sourceAddress.ip == server.ip && parsed.sourceAddress.port == server.port) originMatches = true;
                }
                if (!originMatches) {
                    Logger::Warning("收到来自非期望源的响应(未包含响应来源或来源不匹配)，来源: " + AddressToString({fromIp, fromPort}) + ", 期望: " + AddressToString(server));
                    // 接受但记录该情况以便分析，避免在复杂网络中误判
                    // continue; // 改为接受以提高互操作性
                } else {
                    Logger::Debug("收到来自不同UDP源但报文内标识原始响应来源与期望服务器匹配，接受响应");
                }
            }

            // 如果是带CHANGE-REQUEST的请求，但响应来自原服务器，说明服务器忽略了CHANGE-REQUEST
            if (!expectSameSource) {
                if (fromIp == server.ip && fromPort == server.port) {
                    // 立即标记服务器不支持CHANGE-REQUEST，避免后续测试浪费时间
                    m_serverSupportsChangeRequest = false;
                    Logger::Debug("服务器忽略了CHANGE-REQUEST属性 (响应仍来自原服务器)，已标记服务器不支持此功能");
                    // 立即返回失败，不再等待剩余重试（优化: 避免浪费3.75秒等待时间）
                    TestResult tr;
                    tr.timeout = true;
                    tr.unsupportedChangeRequest = true;
                    return tr;
                }
            }

            // 通过解析并匹配事务ID的响应被接受
            TestResult tr;
            tr.success = true;
            tr.response = parsed;
            tr.source.ip = fromIp;
            tr.source.port = fromPort;
            return tr;
        } else {
            int ec = Platform::GetLastSocketError();
            if (Platform::IsSocketTimeout(ec)) {
                Logger::Debug("接收超时，尝试 " + std::to_string(i + 1) + "/" + 
                    std::to_string(attempts));
                
                // 优化: 如果是CHANGE-REQUEST测试的第一次超时，标记服务器不支持
                // 这样可以跳过后续的CHANGE-REQUEST测试，避免浪费时间
                if (changeRequestFlags != 0 && i == 0) {
                    m_serverSupportsChangeRequest = false;
                    Logger::Debug("CHANGE-REQUEST测试首次超时，假定服务器不支持此功能");
                    // 不立即返回，继续完成当前测试的重试（保持可靠性）
                }
                continue; // 重试
            } 
#ifdef _WIN32
            else if (ec == WSAECONNRESET) {
                Logger::Debug("收到ICMP Port Unreachable (WSAECONNRESET)，尝试 " + 
                    std::to_string(i + 1) + "/" + std::to_string(attempts));
                continue; // 重试
            }
#endif
            else {
                Logger::Error("接收错误: " + Platform::GetErrorString(ec));
                break; // 其他错误直接结束事务
            }
        }
    }
    
    TestResult tr;
    tr.timeout = true;
    if (changeRequestFlags != 0) {
        // CHANGE-REQUEST测试超时，标记为不支持
        tr.unsupportedChangeRequest = true;
    }
    return tr;
}

NatType StunClient::RunRfc3489Test() {
    Logger::Debug("执行 Test I - 基本 Binding 请求");
    TestResult test1 = PerformTransaction(m_serverAddress, 0);
    if (!test1.success) { 
        Logger::Error("Test I 失败");
        return NatType::Blocked; 
    }
    
    StunAddress mappedAddr1 = test1.response.GetMappedAddress();
    m_mappedAddress = mappedAddr1;
    
    if (!mappedAddr1.IsValid()) {
        Logger::Error("Test I 未获取到有效的映射地址");
        return NatType::Unknown;
    }
    
    bool isNat = (mappedAddr1 != m_localAddress);
    // 取消 IsPrivateIP 特判: 只要本地地址=映射地址，就进入无NAT检测分支
    if (!isNat) {
        // 本地地址 = 显示没有NAT（包括公网、回环、同网段私网等场景）
        Logger::Debug("检测到无NAT场景（本地地址=映射地址）");
        Logger::Debug("执行 Test II - CHANGE-REQUEST (IP+Port)");
        TestResult test2 = PerformTransaction(m_serverAddress, 0x06);
        if (test2.success && !test2.unsupportedChangeRequest) { 
            Logger::Info("最终判断 = 开放Internet"); 
            return NatType::OpenInternet; 
        }
        Logger::Info("最终判断 = 对称UDP防火墙"); 
        return NatType::SymmetricUdpFirewall;
    }
    
    Logger::Debug("执行 Test II - CHANGE-REQUEST (IP+Port)");
    TestResult test2 = PerformTransaction(m_serverAddress, 0x06);
    if (test2.success && !test2.unsupportedChangeRequest) { 
        Logger::Info("Test II 成功 -> 完全圆锥型NAT"); 
        return NatType::FullCone; 
    }
    
    Logger::Debug("Test II失败，执行 Test I-Alt - 检测对称NAT");
    StunAddress altServer; 
    if (test1.response.hasOtherAddress) {
        altServer = test1.response.otherAddress;
    } else if (test1.response.hasChangedAddress) {
        altServer = test1.response.changedAddress;
    } else if (test1.response.hasResponseOrigin) {
        altServer = test1.response.responseOrigin;
    }
    
    if (altServer.IsValid() && altServer != m_serverAddress) {
        TestResult test1_alt = PerformTransaction(altServer, 0);
        if (test1_alt.success) { 
            StunAddress mappedAddr2 = test1_alt.response.GetMappedAddress(); 
            if (mappedAddr1 != mappedAddr2) { 
                Logger::Info("最终判断 = 对称型NAT"); 
                return NatType::Symmetric; 
            } 
        } else {
            Logger::Warning("Test I-Alt失败，无法确定是否为对称NAT");
        }
    } else {
        Logger::Warning("服务器未提供备用地址，无法进行对称NAT检测");
    }
    
    Logger::Debug("执行 Test III - CHANGE-REQUEST (仅Port)");
    TestResult test3 = PerformTransaction(m_serverAddress, 0x02);
    if (test3.success && !test3.unsupportedChangeRequest) { 
        Logger::Info("Test III 成功 -> 受限圆锥型NAT"); 
        return NatType::RestrictedCone; 
    }
    
    Logger::Info("基于测试结果，判定为: 端口受限圆锥型NAT");
    return NatType::PortRestrictedCone;
}

NatBehavior StunClient::DiscoverBehavior() {
    NatBehavior behavior; 
    std::stringstream details; 
    Logger::Debug("开始RFC5780 NAT行为发现测试");
    
    Logger::Debug("RFC5780: 开始映射行为测试");
    TestResult res1 = PerformTransaction(m_serverAddress, 0);
    if (!res1.success) { 
        behavior.details = "映射行为测试失败: 无法完成基础STUN绑定"; 
        details << behavior.details; 
        behavior.details = details.str(); 
        return behavior; 
    }
    
    StunAddress mapped1 = res1.response.GetMappedAddress();

    // 选取备用服务器（优先 OTHER-ADDRESS，其次 CHANGED-ADDRESS，最后 RESPONSE-ORIGIN）
    StunAddress otherServer; 
    if (res1.response.hasOtherAddress) {
        otherServer = res1.response.otherAddress;
    } else if (res1.response.hasChangedAddress) {
        otherServer = res1.response.changedAddress;
    } else if (res1.response.hasResponseOrigin) {
        otherServer = res1.response.responseOrigin;
    }

    // 捕获"同IP不同端口"的服务器地址用于 ADM 细分
    StunAddress sameIpAltPort; 
    bool hasSameIpAltPort = false;
    if (res1.response.hasOtherAddress && 
        res1.response.otherAddress.ip == m_serverAddress.ip && 
        res1.response.otherAddress.port != m_serverAddress.port) {
        sameIpAltPort = res1.response.otherAddress;
        hasSameIpAltPort = true;
    }
    if (!hasSameIpAltPort && res1.response.hasChangedAddress && 
        res1.response.changedAddress.ip == m_serverAddress.ip && 
        res1.response.changedAddress.port != m_serverAddress.port) {
        sameIpAltPort = res1.response.changedAddress;
        hasSameIpAltPort = true;
    }
    if (!hasSameIpAltPort && res1.response.hasResponseOrigin && 
        res1.response.responseOrigin.ip == m_serverAddress.ip && 
        res1.response.responseOrigin.port != m_serverAddress.port) {
        sameIpAltPort = res1.response.responseOrigin;
        hasSameIpAltPort = true;
    }
    
    if (otherServer.IsValid() && otherServer != m_serverAddress) {
        TestResult res2 = PerformTransaction(otherServer, 0);
        if (res2.success) {
            StunAddress mapped2 = res2.response.GetMappedAddress();
            if (mapped1 == mapped2) { 
                behavior.mapping = NatMappingBehavior::EndpointIndependent; 
                details << "端点无关映射(EIM): 不同服务器返回相同映射地址; "; 
            } else { 
                // 非EIM，尝试区分 ADM 与 APDM
                if (hasSameIpAltPort && sameIpAltPort != m_serverAddress) {
                    TestResult resSameIp = PerformTransaction(sameIpAltPort, 0);
                    if (resSameIp.success) {
                        StunAddress mappedSameIp = resSameIp.response.GetMappedAddress();
                        if (mappedSameIp == mapped1) {
                            behavior.mapping = NatMappingBehavior::AddressDependent;
                            details << "地址相关映射(ADM): 同IP不同端口保持映射不变; ";
                        } else {
                            behavior.mapping = NatMappingBehavior::AddressAndPortDependent;
                            details << "地址端口相关映射(APDM): 同IP不同端口导致映射改变; ";
                        }
                    } else {
                        behavior.mapping = NatMappingBehavior::AddressAndPortDependent;
                        details << "地址端口相关映射(APDM): 同IP不同端口测试失败，依据不同服务器映射不同推断; ";
                    }
                } else {
                    behavior.mapping = NatMappingBehavior::AddressAndPortDependent; 
                    details << "地址端口相关映射(APDM): 不同服务器映射不同(缺少同IP不同端口测试数据); "; 
                }
            }
        } else { 
            details << "映射行为未知:备用服务器测试失败; "; 
        }
    } else { 
        details << "映射行为未知:服务器不支持RFC5780(无OTHER-ADDRESS); "; 
    }
    
    Logger::Debug("RFC5780: 开始过滤行为测试 (基于RFC3489 CHANGE-REQUEST方法)");
    
    // 如果已知服务器不支持CHANGE-REQUEST，跳过所有过滤测试
    if (!m_serverSupportsChangeRequest) {
        Logger::Debug("跳过过滤行为测试: 服务器不支持CHANGE-REQUEST");
        details << "过滤行为未知:服务器不支持/忽略CHANGE-REQUEST属性(RFC3489已废弃)";
    } else {
        TestResult res_filter_ip_port = PerformTransaction(m_serverAddress, 0x06);
        if (res_filter_ip_port.success && !res_filter_ip_port.unsupportedChangeRequest) { 
            behavior.filtering = NatFilteringBehavior::EndpointIndependent; 
            details << "端点无关过滤(EIF): 可以接收来自任意地址的响应"; 
        } else {
            // 如果第一次测试就检测到不支持，后续测试已被自动跳过
            if (!m_serverSupportsChangeRequest) {
                details << "过滤行为未知:服务器不支持/忽略CHANGE-REQUEST属性(RFC3489已废弃)";
            } else {
                TestResult res_filter_ip = PerformTransaction(m_serverAddress, 0x04);
                if (res_filter_ip.success && !res_filter_ip.unsupportedChangeRequest) { 
                    behavior.filtering = NatFilteringBehavior::AddressDependent; 
                    details << "地址相关过滤(ADF): 可以接收来自相同端口但不同IP的响应"; 
                } else {
                    if (!m_serverSupportsChangeRequest) {
                        details << "过滤行为未知:服务器不支持/忽略CHANGE-REQUEST属性(RFC3489已废弃)";
                    } else {
                        TestResult res_filter_port = PerformTransaction(m_serverAddress, 0x02);
                        if (res_filter_port.success && !res_filter_port.unsupportedChangeRequest) { 
                            behavior.filtering = NatFilteringBehavior::AddressDependent; 
                            details << "地址相关过滤(ADF): 可以接收来自相同IP但不同端口的响应"; 
                        } else {
                            if (res_filter_ip_port.unsupportedChangeRequest || 
                                res_filter_ip.unsupportedChangeRequest || 
                                res_filter_port.unsupportedChangeRequest) { 
                                details << "过滤行为未知:服务器不支持/忽略CHANGE-REQUEST属性(RFC3489已废弃)"; 
                            } else { 
                                behavior.filtering = NatFilteringBehavior::AddressAndPortDependent; 
                                details << "地址端口相关过滤(APDF):仅允许来自已通信IP和端口的数据包"; 
                            }
                        }
                    }
                }
            }
        }
    }
    
    behavior.details = details.str();
    Logger::Debug("RFC5780 NAT行为发现完成: 映射行为=" + 
        GetNatMappingBehaviorString(behavior.mapping) + 
        ",过滤行为=" + GetNatFilteringBehaviorString(behavior.filtering));
    return behavior;
}
