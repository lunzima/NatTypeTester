#include "StunCommon.h"
#include <cstring>
#include <iomanip>
#include <random>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#endif

bool StunTransactionId::operator==(const StunTransactionId& other) const {
	return memcmp(bytes, other.bytes, STUN_TRANSACTION_ID_LENGTH) == 0;
}

std::string StunTransactionId::ToString() const {
	std::stringstream ss;
	ss << std::hex << std::setfill('0');
	for (int i = 0; i < STUN_TRANSACTION_ID_LENGTH; ++i) {
		ss << std::setw(2) << static_cast<int>(bytes[i]);
	}
	return ss.str();
}

StunAddress StunMessage::GetMappedAddress() const {
	if (hasXorMappedAddress && xorMappedAddress.IsValid()) {
		return xorMappedAddress;
	}
	if (hasMappedAddress && mappedAddress.IsValid()) {
		return mappedAddress;
	}
	return StunAddress();
}

std::string GetNatTypeString(NatType type) {
	switch (type) {
	case NatType::OpenInternet:
		return "开放Internet";
	case NatType::SymmetricUdpFirewall:
		return "对称UDP防火墙";
	case NatType::FullCone:
		return "完全圆锥型NAT";
	case NatType::RestrictedCone:
		return "受限圆锥型NAT";
	case NatType::PortRestrictedCone:
		return "端口受限圆锥型NAT";
	case NatType::Symmetric:
		return "对称型NAT";
	case NatType::Blocked:
		return "网络阻塞";
	case NatType::Unknown:
	default:
		return "未知";
	}
}

std::string GetNatMappingBehaviorString(NatMappingBehavior behavior) {
	switch (behavior) {
	case NatMappingBehavior::EndpointIndependent:
		return "端点无关映射";
	case NatMappingBehavior::AddressDependent:
		return "地址相关映射";
	case NatMappingBehavior::AddressAndPortDependent:
		return "地址端口相关映射";
	case NatMappingBehavior::Unknown:
	default:
		return "未知";
	}
}

std::string GetNatFilteringBehaviorString(NatFilteringBehavior behavior) {
	switch (behavior) {
	case NatFilteringBehavior::EndpointIndependent:
		return "端点无关过滤";
	case NatFilteringBehavior::AddressDependent:
		return "地址相关过滤";
	case NatFilteringBehavior::AddressAndPortDependent:
		return "地址端口相关过滤";
	case NatFilteringBehavior::Unknown:
	default:
		return "未知";
	}
}

std::string AddressToIpString(const StunAddress& addr) {
    char ip_str[INET_ADDRSTRLEN];
    in_addr in;
    in.s_addr = htonl(addr.ip);
    inet_ntop(AF_INET, &in, ip_str, INET_ADDRSTRLEN);
    return std::string(ip_str);
}

std::string AddressToString(const StunAddress& addr) {
    // 保持原有行为: IP:port（用于单元测试兼容）
    return AddressToIpString(addr) + ":" + std::to_string(addr.port);
}

StunAddress StringToAddress(const std::string& str) {
	StunAddress addr;
	size_t colon_pos = str.find(':');
	if (colon_pos == std::string::npos) {
		inet_pton(AF_INET, str.c_str(), &(addr.ip));
		addr.ip = ntohl(addr.ip);
		addr.port = 0;
	}
	else {
		std::string ip_str = str.substr(0, colon_pos);
		std::string port_str = str.substr(colon_pos + 1);
		in_addr in;
		inet_pton(AF_INET, ip_str.c_str(), &in);
		addr.ip = ntohl(in.s_addr);
		try {
			addr.port = static_cast<uint16_t>(std::stoul(port_str));
		}
		catch (...) {
			addr.port = 0;
		}
	}
	return addr;
}

bool IsPrivateIP(uint32_t ip) {
	// 私网: 10/8、172.16/12、192.168/16
	bool rfc1918 = ((ip & 0xFF000000) == 0x0A000000) ||
		((ip & 0xFFF00000) == 0xAC100000) ||
		((ip & 0xFFFF0000) == 0xC0A80000);
	// CGNAT: 100.64.0.0/10
	bool cgnat = ((ip & 0xFFC00000) == 0x64400000);
	// 链路本地: 169.254.0.0/16
	bool linkLocal = ((ip & 0xFFFF0000) == 0xA9FE0000);
	// 回环: 127.0.0.0/8
	bool loopback = ((ip & 0xFF000000) == 0x7F000000);
	return rfc1918 || cgnat || linkLocal || loopback;
}

void GenerateTransactionId(StunTransactionId& id) {
	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_int_distribution<uint32_t> dis;

	for (size_t i = 0; i < STUN_TRANSACTION_ID_LENGTH; i += 4) {
		uint32_t val = dis(gen);
		memcpy(id.bytes + i, &val, sizeof(uint32_t));
	}
}

static uint32_t crc_table[256];
static bool crc_table_computed = false;

static void make_crc_table() {
	for (uint32_t n = 0; n < 256; n++) {
		uint32_t c = n;
		for (int k = 0; k < 8; k++) {
			if (c & 1) {
				c = 0xEDB88320UL ^ (c >> 1);
			}
			else {
				c = c >> 1;
			}
		}
		crc_table[n] = c;
	}
	crc_table_computed = true;
}

uint32_t Crc32(const uint8_t* data, size_t length) {
	if (!crc_table_computed) {
		make_crc_table();
	}
	
	// Handle null pointer or zero length
	if (data == nullptr || length == 0) {
		return 0x00000000;
	}
	
	uint32_t c = 0xFFFFFFFFUL;
	for (size_t i = 0; i < length; i++) {
		c = crc_table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
	}
	return c ^ 0xFFFFFFFFUL;
}

bool IsValidIP(uint32_t ip) {
	return ip != 0 && ip != 0xFFFFFFFF; // 非零且非广播地址
}

StunAddress ResolveHost(const std::string& hostname, uint16_t port) {
	StunAddress addr;
	
	// 尝试解析为IP地址
	struct addrinfo hints = {};
	hints.ai_family = AF_INET; // 只支持IPv4
	hints.ai_socktype = SOCK_DGRAM;
	
	struct addrinfo* result = nullptr;
	int error = getaddrinfo(hostname.c_str(), nullptr, &hints, &result);
	
	if (error == 0 && result != nullptr) {
		struct sockaddr_in* sockaddr = reinterpret_cast<struct sockaddr_in*>(result->ai_addr);
		addr.ip = ntohl(sockaddr->sin_addr.s_addr);
		addr.port = port;
		
		// 检查解析到的IP是否有效
		if (!IsValidIP(addr.ip)) {
			addr.ip = 0;
			addr.port = 0;
		}
		
		freeaddrinfo(result);
	}
	
	return addr;
}
