// StunProtocol.h - STUN协议消息处理模块
// 基于 RFC 3489, RFC 5389, RFC 5780, RFC 8489

#pragma once

#include "StunCommon.h"
#include <vector>

namespace StunProtocol {

// ====== 消息构建函数（服务器/客户端实际使用） ======

/**
 * 构建STUN绑定请求消息（RFC5389样式，带魔术Cookie）
 */
std::vector<uint8_t> BuildBindingRequest(const StunTransactionId& id,
                                        uint32_t changeRequestFlags = 0,
                                        bool addFingerprint = true);

/**
 * 构建STUN绑定响应消息（RFC5389/5780样式，带魔术Cookie、12字节TID）
 */
std::vector<uint8_t> BuildBindingResponse(const StunTransactionId& id,
                                         const StunAddress& mappedAddress,
                                         const StunAddress& sourceAddress,
                                         const StunAddress& changedAddress,
                                         const StunAddress& otherAddress,
                                         const StunAddress& responseOrigin,
                                         bool addFingerprint = true);

/**
 * 构建STUN绑定响应消息（RFC3489兼容样式，无魔术Cookie、16字节TID）
 */
std::vector<uint8_t> BuildBindingResponseLegacy(const uint8_t legacyTid16[16],
                                               const StunAddress& mappedAddress,
                                               const StunAddress& sourceAddress,
                                               const StunAddress& changedAddress,
                                               const StunAddress& otherAddress,
                                               const StunAddress& responseOrigin,
                                               bool addFingerprint = true);

/**
 * 从原始缓冲区解析STUN消息（自动兼容RFC5389与RFC3489格式）
 *
 * 注意: requestTid 为可选参数。传入 nullptr 表示不对事务ID进行验证。
 */
bool ParseMessage(const uint8_t* buffer, size_t size, StunMessage& message,
                 const StunTransactionId* requestTid = nullptr);

} // namespace StunProtocol