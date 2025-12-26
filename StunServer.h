// StunServer.h - STUN服务器实现

#pragma once

#include "StunCommon.h"
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>


class StunServer {
public:
	/**
	 * 构造函数
	 * @param localIps 本地IP地址列表
	 * @param primaryPort 主端口
	 * @param alternatePort 辅助端口
	 */
	StunServer(const std::vector<std::string>& localIps, uint16_t primaryPort,
		uint16_t alternatePort);

	/**
	 * 析构函数
	 */
	~StunServer();

	/**
	 * 启动服务器
	 */
	void Run();

	/**
	 * 停止服务器
	 */
	void Stop();

private:
	struct ServerSocket {
		SOCKET sock = INVALID_SOCKET;
		StunAddress address;
	};

	void ListenerThread(ServerSocket listener);
	void HandleRequest(const uint8_t* buffer, int size, const StunAddress& from,
		const ServerSocket& listener);

	std::vector<std::string> m_localIpStrings;
	uint16_t m_primaryPort;
	uint16_t m_alternatePort;

	std::vector<ServerSocket> m_listeners;
	std::vector<std::thread> m_threads;
	std::atomic<bool> m_running;
	// 保护 m_listeners 并发访问
	std::mutex m_listenersMutex;
};
