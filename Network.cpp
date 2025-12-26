#include "Network.h"
#include "Platform.h"
#include "Logger.h"
#include <cstring>
#include <sstream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>

#ifdef _WIN32
// Platform.h已经包含了必要的头文件
#else
#include <ifaddrs.h>
#include <net/if.h>
#endif

bool InitializeNetwork() {
	bool success = Platform::InitializeNetworking();
	if (!success) {
		Logger::Error("网络子系统初始化失败: " + Platform::GetErrorString(Platform::GetLastSocketError()));
	}
	return success;
}

void ShutdownNetwork() {
	Platform::ShutdownNetworking();
}

std::vector<StunAddress> GetLocalIPs() {
	std::vector<StunAddress> ips;
#ifdef _WIN32
	char hostname[256];
	if (gethostname(hostname, sizeof(hostname)) == 0) {
		addrinfo hints = {};
		hints.ai_family = AF_INET; // IPv4
		addrinfo* result = nullptr;
		if (getaddrinfo(hostname, nullptr, &hints, &result) == 0) {
			for (addrinfo* ptr = result; ptr != nullptr; ptr = ptr->ai_next) {
				if (ptr->ai_family == AF_INET) {
					sockaddr_in* sockaddr = (struct sockaddr_in*)ptr->ai_addr;
					uint32_t ip = ntohl(sockaddr->sin_addr.s_addr);
					// 过滤回环地址范围 127.0.0.0/8
					if ((ip & 0xFF000000) != 0x7F000000) {
						ips.push_back({ ip, 0 });
					}
				}
			}
			freeaddrinfo(result);
		} else {
			Logger::Warning("gethostname成功但getaddrinfo失败: " + 
				Platform::GetErrorString(Platform::GetLastSocketError()));
		}
	} else {
		Logger::Warning("gethostname失败: " + 
			Platform::GetErrorString(Platform::GetLastSocketError()));
	}
#else
	struct ifaddrs* ifaddr;
	if (getifaddrs(&ifaddr) == -1) {
		Logger::Error("getifaddrs失败: " + Platform::GetErrorString(errno));
		return ips;
	}
	for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
		if (ifa->ifa_addr == nullptr || ifa->ifa_addr->sa_family != AF_INET) {
			continue;
		}
		// 确保接口已启动且非回环
		if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) {
			continue;
		}
		sockaddr_in* sockaddr = (struct sockaddr_in*)ifa->ifa_addr;
		uint32_t ip = ntohl(sockaddr->sin_addr.s_addr);
		ips.push_back({ ip, 0 });
	}
	freeifaddrs(ifaddr);
#endif
	
	Logger::Debug("发现 " + std::to_string(ips.size()) + " 个本地IP地址");
	for (const auto& ip : ips) {
		// 只显示IP地址，不显示端口（端口为0无意义）
		char ip_str[INET_ADDRSTRLEN];
		in_addr in;
		in.s_addr = htonl(ip.ip);
		inet_ntop(AF_INET, &in, ip_str, INET_ADDRSTRLEN);
		Logger::Debug("本地IP: " + std::string(ip_str));
	}
	
	return ips;
}

// DNS解析结果结构（用于带超时的DNS解析）
struct DnsResolveResult {
	std::atomic<bool> completed;
	bool success;
	StunAddress address;
	std::string errorMsg;
	
	DnsResolveResult() : completed(false), success(false) {}
};

StunAddress ResolveStunServer(const std::string& host, uint16_t defaultPort) {
	std::string hostname = host;
	uint16_t port = defaultPort;

	size_t colon_pos = host.find(':');
	if (colon_pos != std::string::npos) {
		hostname = host.substr(0, colon_pos);
		try {
			int p = std::stoi(host.substr(colon_pos + 1));
			if (p > 0 && p < 65536) {
				port = static_cast<uint16_t>(p);
			}
		}
		catch (...) {
			Logger::Warning("解析端口号失败，使用默认端口 " + std::to_string(defaultPort));
		}
	}

	if (port == 0) {
		port = STUN_DEFAULT_PORT;
	}

	Logger::Info("开始DNS解析: " + hostname);

	// 使用带超时的DNS解析机制
	const int DNS_TIMEOUT_MS = 10000; // 10秒DNS解析超时
	
	auto resultPtr = std::make_shared<DnsResolveResult>();
	std::mutex mtx;
	std::condition_variable cv;
	
	// 在独立线程中执行DNS解析
	std::thread resolveThread([resultPtr, hostname, port, &mtx, &cv]() {
		try {
			Logger::Debug("DNS解析线程启动: " + hostname);
			
			addrinfo hints = {};
			hints.ai_family = AF_INET;
			hints.ai_socktype = SOCK_DGRAM;
			addrinfo* addrResult = nullptr;

			int ret = getaddrinfo(hostname.c_str(), nullptr, &hints, &addrResult);
			
			{
				std::lock_guard<std::mutex> lock(mtx);
				
				if (ret != 0) {
#ifdef _WIN32
					resultPtr->errorMsg = Platform::GetErrorString(WSAGetLastError());
#else
					resultPtr->errorMsg = std::string(gai_strerror(ret));
#endif
					resultPtr->success = false;
				} else if (addrResult) {
					sockaddr_in* sockaddr = (struct sockaddr_in*)addrResult->ai_addr;
					resultPtr->address.ip = ntohl(sockaddr->sin_addr.s_addr);
					resultPtr->address.port = port;
					resultPtr->success = true;
					freeaddrinfo(addrResult);
					Logger::Debug("DNS解析成功: " + AddressToString(resultPtr->address));
				} else {
					resultPtr->errorMsg = "getaddrinfo返回空结果";
					resultPtr->success = false;
				}
				
				resultPtr->completed.store(true, std::memory_order_release);
			}
			
			cv.notify_one();
			Logger::Debug("DNS解析线程结束");
			
		} catch (const std::exception& e) {
			std::lock_guard<std::mutex> lock(mtx);
			resultPtr->completed.store(true, std::memory_order_release);
			resultPtr->success = false;
			resultPtr->errorMsg = std::string("DNS解析异常: ") + e.what();
			cv.notify_one();
			Logger::Error("DNS解析线程异常: " + std::string(e.what()));
		} catch (...) {
			std::lock_guard<std::mutex> lock(mtx);
			resultPtr->completed.store(true, std::memory_order_release);
			resultPtr->success = false;
			resultPtr->errorMsg = "DNS解析未知异常";
			cv.notify_one();
			Logger::Error("DNS解析线程未知异常");
		}
	});
	
	// 等待DNS解析完成或超时
	bool timedOut = false;
	{
		std::unique_lock<std::mutex> lock(mtx);
		if (!cv.wait_for(lock, std::chrono::milliseconds(DNS_TIMEOUT_MS), 
			[&resultPtr]() { return resultPtr->completed.load(std::memory_order_acquire); })) {
			// 超时
			timedOut = true;
			Logger::Error("DNS解析超时 (" + std::to_string(DNS_TIMEOUT_MS) + "ms): " + hostname);
		}
	}
	
	if (timedOut) {
		// detach线程，让它在后台完成（避免terminate）
		resolveThread.detach();
		return {}; // 返回无效地址
	}
	
	// 等待线程正常结束
	if (resolveThread.joinable()) {
		Logger::Debug("等待DNS解析线程结束");
		resolveThread.join();
	}
	
	if (resultPtr->success) {
		Logger::Info("DNS解析成功 " + hostname + " -> " + AddressToString(resultPtr->address));
		return resultPtr->address;
	} else {
		Logger::Error("DNS解析失败 " + hostname + ": " + resultPtr->errorMsg);
		return {};
	}
}

SOCKET CreateUdpSocket(const std::string& localIp, uint16_t localPort) {
	SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (!Platform::IsValidSocket(sock)) {
		Logger::Error("创建UDP套接字失败: " + Platform::GetErrorString(Platform::GetLastSocketError()));
		return INVALID_SOCKET;
	}

	// 设置端口重用
#ifdef _WIN32
	BOOL reuse = TRUE;
	if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse)) != 0) {
		Logger::Warning("设置SO_REUSEADDR失败: " + Platform::GetErrorString(Platform::GetLastSocketError()));
	}
#else
	int reuse = 1;
	if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != 0) {
		Logger::Warning("设置SO_REUSEADDR失败: " + Platform::GetErrorString(Platform::GetLastSocketError()));
	}
#endif

	// 优化缓冲区大小，根据STUN协议特点调整
	int bufSize = 65536; // 64KB，足够处理大量STUN消息
#ifdef _WIN32
	if (setsockopt(sock, SOL_SOCKET, SO_SNDBUF, (const char*)&bufSize, sizeof(bufSize)) != 0) {
		Logger::Warning("设置发送缓冲区大小失败");
	}
	if (setsockopt(sock, SOL_SOCKET, SO_RCVBUF, (const char*)&bufSize, sizeof(bufSize)) != 0) {
		Logger::Warning("设置接收缓冲区大小失败");
	}
#else
	if (setsockopt(sock, SOL_SOCKET, SO_SNDBUF, &bufSize, sizeof(bufSize)) != 0) {
		Logger::Warning("设置发送缓冲区大小失败");
	}
	if (setsockopt(sock, SOL_SOCKET, SO_RCVBUF, &bufSize, sizeof(bufSize)) != 0) {
		Logger::Warning("设置接收缓冲区大小失败");
	}
#endif

	sockaddr_in addr = {};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(localPort);

	if (localIp.empty()) {
		addr.sin_addr.s_addr = INADDR_ANY;
	}
	else {
		if (inet_pton(AF_INET, localIp.c_str(), &addr.sin_addr) != 1) {
			Logger::Error("无效的本地IP地址: " + localIp);
			closesocket(sock);
			return INVALID_SOCKET;
		}
	}

	if (bind(sock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
		int error = Platform::GetLastSocketError();
		Logger::Error("绑定套接字失败 " + localIp + ":" + std::to_string(localPort) + 
			" - " + Platform::GetErrorString(error));
		closesocket(sock);
		return INVALID_SOCKET;
	}

	// 获取实际绑定的地址（当端口为0时，系统会自动分配）
	StunAddress actualAddr = GetSocketName(sock);
	if (actualAddr.IsValid()) {
		Logger::Debug("UDP套接字创建并绑定成功: " + AddressToString(actualAddr));
	} else {
		// 降级方案: 如果无法获取实际地址，使用请求的地址
		std::string bindInfo = localIp.empty() ? "0.0.0.0" : localIp;
		Logger::Debug("UDP套接字创建并绑定成功: " + bindInfo + ":" + std::to_string(localPort));
	}
	
	return sock;
}

bool SetSocketRecvTimeout(SOCKET sock, int timeoutMs) {
	if (!Platform::IsValidSocket(sock)) {
		return false;
	}
	
#ifdef _WIN32
	DWORD timeout = static_cast<DWORD>(timeoutMs);
	bool success = (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout)) == 0);
#else
	struct timeval timeout;
	timeout.tv_sec = timeoutMs / 1000;
	timeout.tv_usec = (timeoutMs % 1000) * 1000;
	bool success = (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0);
#endif

	if (!success) {
		Logger::Warning("设置套接字接收超时失败 (" + std::to_string(timeoutMs) + "ms): " + 
			Platform::GetErrorString(Platform::GetLastSocketError()));
	}
	return success;
}

StunAddress GetSocketName(SOCKET sock) {
	if (!Platform::IsValidSocket(sock)) {
		return {};
	}
	
	sockaddr_in addr = {};
	socklen_t len = sizeof(addr);
	if (getsockname(sock, (sockaddr*)&addr, &len) == 0) {
		return { ntohl(addr.sin_addr.s_addr), ntohs(addr.sin_port) };
	} else {
		Logger::Warning("获取套接字本地地址失败: " + Platform::GetErrorString(Platform::GetLastSocketError()));
	}
	return {};
}
