#pragma once

#include <cstdint>
#include <string>

// ====== 核心STUN常量定义 ======

// RFC常量
constexpr uint32_t STUN_MAGIC_COOKIE = 0x2112A442u;
constexpr int STUN_MAX_MESSAGE_SIZE = 1280; // RFC 8489推荐至少1280字节
constexpr uint16_t STUN_DEFAULT_PORT = 3478;
constexpr int STUN_TRANSACTION_ID_LENGTH = 12;
constexpr int STUN_HEADER_LENGTH = 20;
constexpr uint32_t STUN_FINGERPRINT_XOR = 0x5354554e;

// 默认端口常量
constexpr uint16_t DEFAULT_STUN_PORT = 3478;
constexpr uint16_t GOOGLE_STUN_PORT = 19302;

// 默认超时和重试设置
constexpr int DEFAULT_TIMEOUT_MS = 2000;
constexpr int DEFAULT_RETRY_COUNT = 1;

// ====== STUN消息类型定义 (RFC 5389) =====
constexpr uint16_t STUN_BINDING_REQUEST = 0x0001;
constexpr uint16_t STUN_BINDING_RESPONSE = 0x0101;
constexpr uint16_t STUN_BINDING_ERROR_RESPONSE = 0x0111;

// ====== STUN属性类型定义 ======
// RFC 3489 经典属性
constexpr uint16_t ATTR_MAPPED_ADDRESS = 0x0001;
constexpr uint16_t ATTR_RESPONSE_ADDRESS = 0x0002;
constexpr uint16_t ATTR_CHANGE_REQUEST = 0x0003;
constexpr uint16_t ATTR_SOURCE_ADDRESS = 0x0004;
constexpr uint16_t ATTR_CHANGED_ADDRESS = 0x0005;

// RFC 5389 新属性
constexpr uint16_t ATTR_XOR_MAPPED_ADDRESS = 0x0020;
constexpr uint16_t ATTR_SOFTWARE = 0x8022;
constexpr uint16_t ATTR_ALTERNATE_SERVER = 0x8023;
constexpr uint16_t ATTR_FINGERPRINT = 0x8028;

// RFC 5780 行为发现属性
constexpr uint16_t ATTR_RESPONSE_ORIGIN = 0x802B;
constexpr uint16_t ATTR_OTHER_ADDRESS = 0x802C;
constexpr uint16_t ATTR_OTHER_ADDRESS_FAMILY = 0x8030;

// RFC 8489 新增属性
constexpr uint16_t ATTR_PRIORITY = 0x0024;
constexpr uint16_t ATTR_USE_CANDIDATE = 0x0025;
constexpr uint16_t ATTR_TIMER_VALUES = 0x8033;
constexpr uint16_t ATTR_REQUESTED_ADDRESS_FAMILY = 0x8037;
constexpr uint16_t ATTR_ICE_CONTROLLED = 0x0029;
constexpr uint16_t ATTR_ICE_CONTROLLING = 0x002A;
constexpr uint16_t ATTR_CONNECTION_ID = 0x005a;

// 错误代码属性
constexpr uint16_t ATTR_ERROR_CODE = 0x0009;
constexpr uint16_t ATTR_PASSWORD = 0x0007;

// ====== CHANGE-REQUEST 标志定义 =====
constexpr uint32_t CHANGE_IP_FLAG = 0x04;
constexpr uint32_t CHANGE_PORT_FLAG = 0x02;

// ====== 工具类用于常量字符串 =====
namespace StunConstants {
    // 获取默认值字符串
    constexpr const char* DEFAULT_TIMEOUT_STRING = "2000";
    constexpr const char* DEFAULT_RETRY_STRING = "1";
    constexpr const char* DEFAULT_PORT_STRING = "3478";
    constexpr const char* GOOGLE_PORT_STRING = "19302";
    
    // 版本信息
    constexpr const char* VERSION = "1.0";
    constexpr const char* PROTOCOL_VERSION = "RFC 3489/5389/5780/8489";
}