// Platform.h - 平台抽象层
// 为Win32 only函数提供包装，实现跨平台支持

#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
// Define socklen_t for Windows
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
#include <signal.h>
#define SOCKET int
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define closesocket close
// Windows-style error codes for cross-platform compatibility
#define WSAETIMEDOUT ETIMEDOUT
#define WSAEWOULDBLOCK EWOULDBLOCK
#define WSAEINPROGRESS EINPROGRESS
#define WSAENETUNREACH ENETUNREACH
#define WSAEHOSTUNREACH EHOSTUNREACH
#define WSAECONNREFUSED ECONNREFUSED
#endif

namespace Platform {

// 初始化网络子系统
bool InitializeNetworking();

// 清理网络子系统
void ShutdownNetworking();

// 获取最后的错误码
int GetLastSocketError();

// 检查错误是否为超时
bool IsSocketTimeout(int error);

// 检查错误是否为连接被拒绝
bool IsConnectionRefused(int error);

// 检查错误是否为网络不可达
bool IsNetworkUnreachable(int error);

// 设置套接字为非阻塞模式
bool SetSocketNonBlocking(SOCKET sock, bool nonBlocking);

// 获取当前时间戳（毫秒）
uint64_t GetTickCount();

// 线程休眠（毫秒）
void SleepMs(uint32_t milliseconds);

// 获取系统错误描述
std::string GetErrorString(int errorCode);

// 安装信号处理器（跨平台）
bool InstallSignalHandler(int signal, void(*handler)(int));

// 检查套接字是否有效
bool IsValidSocket(SOCKET sock);

// 64位网络序转换函数
uint64_t htonll(uint64_t value);
uint64_t ntohll(uint64_t value);

} // namespace Platform
