// StunClient.h - STUN客户端实现

#pragma once

#include "StunCommon.h"
#include <string>
#include <atomic>

class StunClient {
public:
	StunClient(const std::string& serverHost, uint16_t serverPort,
		const std::string& localIp = "", uint16_t localPort = 0,
		int timeout = 1500, int retries = 1, bool enableRfc5780 = false);
	~StunClient();

	// 执行完整的NAT检测测试
	// 注意: 此方法不是线程安全的，不能同时从多个线程调用
	// 一个StunClient对象只能被单个线程使用，且Test()只能调用一次
	NatType Test();

	// 获取映射地址字符串
	std::string GetMappedAddressString() const;

	// 获取行为测试结果
	NatBehavior GetBehavior() const { return m_behavior; }

private:
	struct TestResult {
		bool success = false;
		bool timeout = false;
		bool unsupportedChangeRequest = false;
		StunMessage response;
		StunAddress source; // 响应实际来源地址
	};

	// 执行单个STUN绑定事务
	TestResult PerformTransaction(const StunAddress& server,
		uint32_t changeRequestFlags);

	// 运行经典RFC 3489测试套件
	NatType RunRfc3489Test();

	// 运行RFC 5780行为发现测试
	NatBehavior DiscoverBehavior();

	std::string m_serverHost;
	uint16_t m_serverPort;
	std::string m_localIp;
	uint16_t m_localPort;
	int m_timeout;
	int m_retries;
	bool m_enableRfc5780; // 是否启用RFC5780行为测试
	bool m_serverSupportsChangeRequest = true; // 服务器是否支持CHANGE-REQUEST
	std::atomic<bool> m_testInProgress{false}; // 防止重入: 标记测试是否正在进行

	SOCKET m_socket = INVALID_SOCKET;
	StunAddress m_serverAddress;
	StunAddress m_localAddress;
	StunAddress m_mappedAddress; // 保存映射地址
	NatBehavior m_behavior; // RFC5780行为
};
