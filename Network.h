#pragma once

#include "StunCommon.h"
#include "Platform.h"
#include <string>
#include <vector>

// 初始化网络栈 (Windows上为WSAStartup)
bool InitializeNetwork();

// 关闭网络栈 (Windows上为WSACleanup)
void ShutdownNetwork();

// 获取本地IPv4地址列表
std::vector<StunAddress> GetLocalIPs();

// 将主机名解析为StunAddress
StunAddress ResolveStunServer(const std::string& host, uint16_t defaultPort);

// 创建UDP套接字，可选绑定到特定IP和端口
SOCKET CreateUdpSocket(const std::string& localIp = "", uint16_t localPort = 0);

// 设置套接字接收超时
bool SetSocketRecvTimeout(SOCKET sock, int timeoutMs);

// 获取套接字的本地地址
StunAddress GetSocketName(SOCKET sock);
