// Platform.cpp - 平台抽象层实现

#include "Platform.h"
#include <sstream>
#include <csignal>

#ifdef _WIN32
#include <io.h>
#include <process.h>
#else
#include <sys/utsname.h>
#endif

namespace Platform {

bool InitializeNetworking() {
#ifdef _WIN32
	WSADATA wsaData;
	int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (result != 0) {
		return false;
	}
	return true;
#else
	// Linux不需要显式初始化网络
	return true;
#endif
}

void ShutdownNetworking() {
#ifdef _WIN32
	WSACleanup();
#else
	// Linux不需要显式清理网络
#endif
}

int GetLastSocketError() {
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

bool IsSocketTimeout(int error) {
#ifdef _WIN32
	return (error == WSAETIMEDOUT || error == WSAEWOULDBLOCK);
#else
	return (error == EAGAIN || error == EWOULDBLOCK || error == ETIMEDOUT);
#endif
}

bool IsConnectionRefused(int error) {
#ifdef _WIN32
	return (error == WSAECONNREFUSED);
#else
	return (error == ECONNREFUSED);
#endif
}

bool IsNetworkUnreachable(int error) {
#ifdef _WIN32
	return (error == WSAENETUNREACH || error == WSAEHOSTUNREACH);
#else
	return (error == ENETUNREACH || error == EHOSTUNREACH);
#endif
}

bool SetSocketNonBlocking(SOCKET sock, bool nonBlocking) {
#ifdef _WIN32
	u_long mode = nonBlocking ? 1 : 0;
	return ioctlsocket(sock, FIONBIO, &mode) == 0;
#else
	int flags = fcntl(sock, F_GETFL, 0);
	if (flags == -1) {
		return false;
	}
	if (nonBlocking) {
		flags |= O_NONBLOCK;
	} else {
		flags &= ~O_NONBLOCK;
	}
	return fcntl(sock, F_SETFL, flags) == 0;
#endif
}

uint64_t GetTickCount() {
#ifdef _WIN32
	return ::GetTickCount64();
#else
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
		// Fallback to gettimeofday if clock_gettime fails
		struct timeval tv;
		gettimeofday(&tv, nullptr);
		return static_cast<uint64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
	}
	return static_cast<uint64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
#endif
}

void SleepMs(uint32_t milliseconds) {
#ifdef _WIN32
	Sleep(milliseconds);
#else
	usleep(milliseconds * 1000);
#endif
}

std::string GetErrorString(int errorCode) {
#ifdef _WIN32
	char* messageBuffer = nullptr;
	size_t size = FormatMessageA(
		FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		(LPSTR)&messageBuffer, 0, nullptr);

	std::string message(messageBuffer, size);
	LocalFree(messageBuffer);
	
	// Remove trailing newlines
	while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
		message.pop_back();
	}
	return message;
#else
	return strerror(errorCode);
#endif
}

bool InstallSignalHandler(int signal, void(*handler)(int)) {
#ifdef _WIN32
	return std::signal(signal, handler) != SIG_ERR;
#else
	struct sigaction sa;
	sa.sa_handler = handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	return sigaction(signal, &sa, nullptr) == 0;
#endif
}

bool IsValidSocket(SOCKET sock) {
#ifdef _WIN32
	return sock != INVALID_SOCKET;
#else
	return sock >= 0;
#endif
}

uint64_t htonll(uint64_t value) {
#ifdef _WIN32
	// Windows没有内置的htonll，使用自定义实现
	if (std::is_same<uint32_t, unsigned long>::value) {
		// 在32位Windows中，unsigned long是32位
		return static_cast<uint64_t>(htonl(static_cast<uint32_t>(value >> 32))) |
		       static_cast<uint64_t>(htonl(static_cast<uint32_t>(value & 0xFFFFFFFFULL))) << 32;
	} else {
		// 在64位Windows中，unsigned long可能是64位
		if (htonl(1) != 1) {
			return value; // 系统已经是大端序
		}
	}
#else
	// Linux/Unix系统通常有htonll
#ifdef htonll
	return htonll(value);
#else
	if (std::is_same<uint32_t, unsigned long>::value) {
		// 在32位系统中
		return static_cast<uint64_t>(htonl(static_cast<uint32_t>(value >> 32))) |
		       static_cast<uint64_t>(htonl(static_cast<uint32_t>(value & 0xFFFFFFFFULL))) << 32;
	} else {
		// 在64位系统中，如果系统是大端序
		if (htonl(1) != 1) {
			return value; // 系统已经是大端序
		}
		// 否则使用系统函数
		if (sizeof(unsigned long) == 8) {
			return htonl(static_cast<uint32_t>(value >> 32)) |
			       static_cast<uint64_t>(htonl(static_cast<uint32_t>(value & 0xFFFFFFFFULL))) << 32;
		}
	}
#endif
#endif
	// 默认实现
	value = ((value & 0xFFFFFFFFULL) << 32) | ((value >> 32) & 0xFFFFFFFFULL);
	value = ((value & 0xFFFF0000FFFF0000ULL) << 16) | ((value >> 16) & 0xFFFF0000FFFF0000ULL);
	value = ((value & 0xFF00FF00FF00FF00ULL) << 8) | ((value >> 8) & 0xFF00FF00FF00FF00ULL);
	return value;
}

uint64_t ntohll(uint64_t value) {
	return htonll(value);
}

} // namespace Platform
