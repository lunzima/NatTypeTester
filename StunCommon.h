// StunCommon.h - STUN协议核心数据类型定义
// 基于 RFC 3489, RFC 5389, RFC 5780, RFC 8489

#pragma once

#include "Platform.h"
#include "Constants.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// ====== NAT 类型定义 ======
// 基于 RFC 3489 的分类
enum class NatType {
	Unknown,          // 未知类型
	Blocked,          // 网络阻塞
	OpenInternet,     // 开放互联网
	SymmetricUdpFirewall, // 对称UDP防火墙
	
	// RFC 3489 圆锥型NAT分类
	FullCone,         // 完全圆锥型NAT
	RestrictedCone,   // 受限圆锥型NAT  
	PortRestrictedCone, // 端口受限圆锥型NAT
	Symmetric,        // 对称型NAT
};

// ====== NAT 行为定义 (RFC 5780) ======
enum class NatMappingBehavior {
	Unknown,
	EndpointIndependent,    // 端点无关映射 (EIM)
	AddressDependent,       // 地址相关映射 (ADM) 
	AddressAndPortDependent // 地址端口相关映射 (APDM)
};

enum class NatFilteringBehavior {
	Unknown,
	EndpointIndependent,    // 端点无关过滤 (EIF)
	AddressDependent,       // 地址相关过滤 (ADF)
	AddressAndPortDependent // 地址端口相关过滤 (APDF)
};

struct NatBehavior {
	NatMappingBehavior mapping = NatMappingBehavior::Unknown;
	NatFilteringBehavior filtering = NatFilteringBehavior::Unknown;
	std::string details;
};

// ====== 核心数据结构 ======

// 网络地址结构
struct StunAddress {
	uint32_t ip = 0;   // 主机序
	uint16_t port = 0; // 主机序

	StunAddress() = default;
	StunAddress(uint32_t i, uint16_t p) : ip(i), port(p) {}

	bool IsValid() const { return ip != 0 || port != 0; }
	bool operator==(const StunAddress& other) const {
		return ip == other.ip && port == other.port;
	}
	bool operator!=(const StunAddress& other) const { return !(*this == other); }
};

// 事务ID (12字节)
struct StunTransactionId {
	uint8_t bytes[STUN_TRANSACTION_ID_LENGTH] = {0}; // Initialize to zero to avoid uninitialized warnings

	bool operator==(const StunTransactionId& other) const;
	std::string ToString() const;
};

// STUN消息结构
struct StunMessage {
	uint16_t type = 0;
	StunTransactionId transactionId;

	// 解析出的属性 - NAT类型测试基本属性
	StunAddress mappedAddress;
	StunAddress xorMappedAddress;
	StunAddress otherAddress;
	StunAddress changedAddress;
	StunAddress responseOrigin;
	StunAddress sourceAddress;
	std::string software;
	uint32_t changeRequest = 0;
	uint32_t fingerprint = 0;
	int errorCode = 0;
	std::string errorReason;

	// 标志位 - NAT类型测试基本标志
	bool hasMappedAddress = false;
	bool hasXorMappedAddress = false;
	bool hasOtherAddress = false;
	bool hasChangedAddress = false;
	bool hasResponseOrigin = false;
	bool hasSourceAddress = false;
	bool hasChangeRequest = false;
	bool hasSoftware = false;
	bool hasFingerprint = false;
	bool hasErrorCode = false;

	StunAddress GetMappedAddress() const;
};

// ====== 辅助函数声明 ======

// 字符串操作
std::string GetNatTypeString(NatType type);
std::string GetNatMappingBehaviorString(NatMappingBehavior behavior);
std::string GetNatFilteringBehaviorString(NatFilteringBehavior behavior);
std::string AddressToString(const StunAddress& addr);
std::string AddressToIpString(const StunAddress& addr); // 返回不带端口的IP字符串
StunAddress StringToAddress(const std::string& str);

// IP地址操作
bool IsPrivateIP(uint32_t ip);
bool IsValidIP(uint32_t ip);

// 工具函数
void GenerateTransactionId(StunTransactionId& id);
uint32_t Crc32(const uint8_t* data, size_t length);

// 地址解析
StunAddress ResolveHost(const std::string& hostname, uint16_t port);
