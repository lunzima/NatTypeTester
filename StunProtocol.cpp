// StunProtocol.cpp - STUN Protocol Implementation
// 完整实现基于RFC3489/RFC8489的STUN协议（精简为本项目所需子集）

#include "StunProtocol.h"
#include <algorithm>
#include <cstring>


#ifdef _WIN32
// winsock2.h already included via StunCommon.h
#else
#include <arpa/inet.h>
#endif

namespace {
	// ------- 内部帮助函数（仅文件内使用） -------
	constexpr uint16_t HDR_LEN_5389 = 20; // 2+2+4+12
	constexpr uint16_t HDR_LEN_3489 = 20; // 2+2+16

	uint32_t CalcFingerprint(const uint8_t* data, size_t size) {
		return Crc32(data, size) ^ STUN_FINGERPRINT_XOR;
	}

	void WriteHeader(uint8_t* buffer, uint16_t type, uint16_t length,
		const StunTransactionId& id) {
		*(uint16_t*)buffer = htons(type);
		*(uint16_t*)(buffer + 2) = htons(length);
		*(uint32_t*)(buffer + 4) = htonl(STUN_MAGIC_COOKIE);
		memcpy(buffer + 8, id.bytes, STUN_TRANSACTION_ID_LENGTH);
	}

	void WriteLegacyHeader(uint8_t* buffer, uint16_t type, uint16_t length,
		const uint8_t legacyTid16[16]) {
		*(uint16_t*)buffer = htons(type);
		*(uint16_t*)(buffer + 2) = htons(length);
		memcpy(buffer + 4, legacyTid16, 16); // RFC3489: 无Cookie
	}

	void WriteAttributeHeader(uint8_t* buffer, uint16_t type, uint16_t length) {
		*(uint16_t*)buffer = htons(type);
		*(uint16_t*)(buffer + 2) = htons(length);
	}

	void AppendAddressAttribute(std::vector<uint8_t>& buffer, uint16_t type,
		const StunAddress& addr) {
		if (!addr.IsValid()) return;
		size_t base = buffer.size();
		buffer.resize(base + 12);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, type, 8);
		p[4] = 0x00; // reserved
		p[5] = 0x01; // IPv4
		*(uint16_t*)(p + 6) = htons(addr.port);
		*(uint32_t*)(p + 8) = htonl(addr.ip);
	}

	void AppendXorMapped(std::vector<uint8_t>& buffer, const StunAddress& addr) {
		if (!addr.IsValid()) return;
		size_t base = buffer.size();
		buffer.resize(base + 12);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, ATTR_XOR_MAPPED_ADDRESS, 8);
		p[4] = 0x00; // reserved
		p[5] = 0x01; // IPv4
		*(uint16_t*)(p + 6) = htons(addr.port ^ (STUN_MAGIC_COOKIE >> 16));
		*(uint32_t*)(p + 8) = htonl(addr.ip ^ STUN_MAGIC_COOKIE);
	}

	void AppendChangeRequest(std::vector<uint8_t>& buffer, uint32_t flags) {
		if (flags == 0) return;
		size_t base = buffer.size();
		buffer.resize(base + 8);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, ATTR_CHANGE_REQUEST, 4);
		*(uint32_t*)(p + 4) = htonl(flags);
	}

	void AppendSoftware(std::vector<uint8_t>& buffer, const std::string& name) {
		if (name.empty()) return;
		uint16_t len = static_cast<uint16_t>(name.size());
		uint16_t padded = (len + 3) & ~3;
		size_t base = buffer.size();
		buffer.resize(base + 4 + padded);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, ATTR_SOFTWARE, len);
		memcpy(p + 4, name.data(), len);
		if (padded > len) memset(p + 4 + len, 0, padded - len);
	}

	void AppendErrorCode(std::vector<uint8_t>& buffer, int code, const std::string& reason) {
		uint16_t rlen = static_cast<uint16_t>(reason.size());
		uint16_t len = 4 + rlen;
		uint16_t padded = (len + 3) & ~3;
		size_t base = buffer.size();
		buffer.resize(base + 4 + padded);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, ATTR_ERROR_CODE, len);
		p[4] = 0; p[5] = 0; p[6] = static_cast<uint8_t>(code / 100); p[7] = static_cast<uint8_t>(code % 100);
		memcpy(p + 8, reason.data(), rlen);
		if (padded > len) memset(p + 8 + rlen, 0, padded - len);
	}

	// Append fingerprint per RFC5389: set header length to include fingerprint when computing CRC,
	// compute CRC over message up to (but excluding) the fingerprint attribute, then append attribute.
	// RFC5389 FINGERPRINT 属性添加流程:
	// 1. 调用前: 消息头部的长度字段已设置为不含 FINGERPRINT 的长度
	// 2. 更新长度字段: 加上 FINGERPRINT 属性的 8 字节
	// 3. 计算 CRC32: 对消息（从头部到 FINGERPRINT 属性之前的所有内容）计算 CRC
	// 4. 追加属性: 写入 FINGERPRINT 属性类型、长度和 CRC 值
	// 
	// 注意: CRC 计算时消息头部的长度字段已包含 FINGERPRINT 的 8 字节，
	// 但实际的 FINGERPRINT 属性内容尚未追加到消息中，这符合 RFC5389 规范
	void AppendFingerprint5389(std::vector<uint8_t>& buffer) {
		// 步骤1: 计算当前消息长度（不含 FINGERPRINT）
		uint16_t msgLen = static_cast<uint16_t>(buffer.size() - HDR_LEN_5389);
		uint16_t totalLen = msgLen + 8; // FINGERPRINT 属性占 8 字节

		// 步骤2: 更新消息头部的长度字段以包含即将添加的 FINGERPRINT
		*(uint16_t*)(buffer.data() + 2) = htons(totalLen);

		// 步骤3: 记录当前消息结束位置，准备追加 FINGERPRINT 属性
		size_t base = buffer.size();
		buffer.resize(base + 8);
		uint8_t* p = buffer.data() + base;
		
		// 步骤4: 写入 FINGERPRINT 属性头部（类型=0x8028，长度=4）
		WriteAttributeHeader(p, ATTR_FINGERPRINT, 4);
		
		// 步骤5: 计算 CRC32 并写入（计算范围: 消息头部到 FINGERPRINT 属性之前）
		uint32_t crc = CalcFingerprint(buffer.data(), base);
		*(uint32_t*)(p + 4) = htonl(crc);
	}

	// RFC3489 Legacy FINGERPRINT 处理（流程与 RFC5389 相同）
	void AppendFingerprint3489(std::vector<uint8_t>& buffer) {
		uint16_t msgLen = static_cast<uint16_t>(buffer.size() - HDR_LEN_3489);
		uint16_t totalLen = msgLen + 8;
		*(uint16_t*)(buffer.data() + 2) = htons(totalLen);
		size_t base = buffer.size();
		buffer.resize(base + 8);
		uint8_t* p = buffer.data() + base;
		WriteAttributeHeader(p, ATTR_FINGERPRINT, 4);
		uint32_t crc = CalcFingerprint(buffer.data(), base);
		*(uint32_t*)(p + 4) = htonl(crc);
	}

	inline bool IsTransactionIdAllZero(const StunTransactionId& tid) {
		for (size_t i = 0; i < STUN_TRANSACTION_ID_LENGTH; ++i) if (tid.bytes[i] != 0) return false;
		return true;
	}
} // namespace

namespace StunProtocol {

	std::vector<uint8_t> BuildBindingRequest(const StunTransactionId& id,
		uint32_t changeRequestFlags,
		bool addFingerprint) {
		std::vector<uint8_t> buf(HDR_LEN_5389);
		
		// 修复: 先初始化消息头（长度字段暂时设为0）
		WriteHeader(buf.data(), STUN_BINDING_REQUEST, 0, id);
		
		// 添加属性
		AppendChangeRequest(buf, changeRequestFlags);
		AppendSoftware(buf, std::string("NatTypeTester/") + StunConstants::VERSION);
		
		// 更新头部长度字段（不含 FINGERPRINT）
		uint16_t msgLen = static_cast<uint16_t>(buf.size() - HDR_LEN_5389);
		*(uint16_t*)(buf.data() + 2) = htons(msgLen);
		
		if (addFingerprint) {
			AppendFingerprint5389(buf);
		}
		return buf;
	}

	std::vector<uint8_t> BuildBindingResponse(const StunTransactionId& id,
		const StunAddress& mapped,
		const StunAddress& source,
		const StunAddress& changed,
		const StunAddress& other,
		const StunAddress& origin,
		bool addFingerprint) {
		// Mark unused parameters (kept for API compatibility)
		(void)source;
		(void)changed;
		
		std::vector<uint8_t> buf(HDR_LEN_5389);
		
		// 修复: 先初始化消息头（长度字段暂时设为0）
		WriteHeader(buf.data(), STUN_BINDING_RESPONSE, 0, id);
		
		// 添加属性 - RFC 5389/8489 响应
		// 保留的属性: 
		// - XOR-MAPPED-ADDRESS: RFC 5389 标准映射地址（主要属性）
		// - MAPPED-ADDRESS: RFC 3489 兼容属性
		// - OTHER-ADDRESS: RFC 5780 NAT行为发现
		// - RESPONSE-ORIGIN: RFC 5780 实际响应来源
		// 
		// 移除的属性（RFC 3489 已废弃）: 
		// - SOURCE-ADDRESS: RFC 3489 属性，在 RFC 5389 中已移除
		// - CHANGED-ADDRESS: RFC 3489 属性，在 RFC 5389 中已移除
		AppendXorMapped(buf, mapped);
		AppendAddressAttribute(buf, ATTR_MAPPED_ADDRESS, mapped);
		AppendAddressAttribute(buf, ATTR_OTHER_ADDRESS, other);
		AppendAddressAttribute(buf, ATTR_RESPONSE_ORIGIN, origin);
		AppendSoftware(buf, std::string("NatTypeTester-Daemon/") + StunConstants::VERSION);
		
		// 更新头部长度字段（不含 FINGERPRINT）
		uint16_t msgLen = static_cast<uint16_t>(buf.size() - HDR_LEN_5389);
		*(uint16_t*)(buf.data() + 2) = htons(msgLen);
		
		if (addFingerprint) {
			AppendFingerprint5389(buf);
		}
		return buf;
	}

	std::vector<uint8_t> BuildBindingResponseLegacy(const uint8_t legacyTid16[16],
		const StunAddress& mapped,
		const StunAddress& source,
		const StunAddress& changed,
		const StunAddress& other,
		const StunAddress& origin,
		bool addFingerprint) {
		// Mark unused parameters (kept for API compatibility with RFC 3489)
		(void)other;
		(void)origin;
		(void)addFingerprint;
		
		std::vector<uint8_t> buf(HDR_LEN_3489);
		
		// 先初始化消息头（长度字段暂时设为0）
		WriteLegacyHeader(buf.data(), STUN_BINDING_RESPONSE, 0, legacyTid16);
		
		// RFC 3489 仅添加以下属性: 
		// - MAPPED-ADDRESS (0x0001)
		// - SOURCE-ADDRESS (0x0004)  
		// - CHANGED-ADDRESS (0x0005)
		// 不添加 RFC 5780 属性（OTHER-ADDRESS 0x802C, RESPONSE-ORIGIN 0x802B）
		// 不添加 RFC 5389 属性（FINGERPRINT 0x8028, 除非客户端明确支持）
		
		AppendAddressAttribute(buf, ATTR_MAPPED_ADDRESS, mapped);
		AppendAddressAttribute(buf, ATTR_SOURCE_ADDRESS, source);
		AppendAddressAttribute(buf, ATTR_CHANGED_ADDRESS, changed);
		// 注意: 不添加 OTHER-ADDRESS 和 RESPONSE-ORIGIN
		// AppendAddressAttribute(buf, ATTR_OTHER_ADDRESS, other);
		// AppendAddressAttribute(buf, ATTR_RESPONSE_ORIGIN, origin);
		
		// RFC 3489 可选: 添加 SOFTWARE 属性（通常被接受）
		AppendSoftware(buf, std::string("NatTypeTester-Daemon/") + StunConstants::VERSION);
		
		// 更新头部长度字段（不含 FINGERPRINT）
		uint16_t msgLen = static_cast<uint16_t>(buf.size() - HDR_LEN_3489);
		*(uint16_t*)(buf.data() + 2) = htons(msgLen);
		
		// RFC 3489 不使用 FINGERPRINT
		// if (addFingerprint) {
		//     AppendFingerprint3489(buf);
		// }
		
		return buf;
	}

	std::vector<uint8_t> BuildBindingErrorResponse(const StunTransactionId& id,
		int errorCode,
		const std::string& errorReason,
		bool addFingerprint) {
		std::vector<uint8_t> buffer;
		buffer.resize(STUN_HEADER_LENGTH);

		// 修复: 先初始化消息头（长度字段暂时设为0）
		WriteHeader(buffer.data(), STUN_BINDING_ERROR_RESPONSE, 0, id);
		
		// 添加属性
		AppendErrorCode(buffer, errorCode, errorReason);
		
		// 更新头部长度字段（不含 FINGERPRINT）
		uint16_t msgLen = static_cast<uint16_t>(buffer.size() - STUN_HEADER_LENGTH);
		*(uint16_t*)(buffer.data() + 2) = htons(msgLen);
		
		if (addFingerprint) {
			AppendFingerprint5389(buffer);
		}
		return buffer;
	}

	bool ParseMessage(const uint8_t* buffer, size_t size, StunMessage& message,
		const StunTransactionId* requestTid) {
		if (size < 20) return false;

		message.type = ntohs(*(const uint16_t*)buffer);
		uint16_t length = ntohs(*(const uint16_t*)(buffer + 2));
		bool is5389 = ntohl(*(const uint32_t*)(buffer + 4)) == STUN_MAGIC_COOKIE;

		const uint8_t* attrsStart = buffer + 20;
		const uint8_t* end_of_msg = attrsStart + length;
		// Ensure the buffer actually contains the declared length
		if (end_of_msg > buffer + size) return false;
		if (is5389) {
			memcpy(message.transactionId.bytes, buffer + 8, STUN_TRANSACTION_ID_LENGTH);
		} else {
			// Legacy (RFC3489): 头部从偏移4开始存放16字节的TID。
			// 为兼容现有12字节TID结构，取后12字节用于匹配（常见做法）。
			memcpy(message.transactionId.bytes, buffer + 8, STUN_TRANSACTION_ID_LENGTH);
		}

		// 可选FINGERPRINT校验
		const uint8_t* p = attrsStart;
		const uint8_t* fingerprint_ptr = nullptr;
		while (p + 4 <= buffer + size && p + 4 <= end_of_msg) {
			uint16_t t = ntohs(*(const uint16_t*)p);
			uint16_t l = ntohs(*(const uint16_t*)(p + 2));
			if (t == ATTR_FINGERPRINT) { fingerprint_ptr = p; break; }
			p += 4 + ((l + 3) & ~3);
		}

		if (fingerprint_ptr) {
			// Fingerprint found; ensure it fits within the declared attributes area
			if (fingerprint_ptr + 8 > end_of_msg) return false;
			uint32_t recv_crc = ntohl(*(const uint32_t*)(fingerprint_ptr + 4));
			uint32_t calc_crc = CalcFingerprint(buffer, fingerprint_ptr - buffer);
			if (recv_crc != calc_crc) return false;
			message.hasFingerprint = true;
			message.fingerprint = recv_crc;
		} else {
			// 不强制要求外部buffer大小严格等于头部长度声明，但必须至少包含声明的数据
			if (size < 20u + static_cast<size_t>(length)) return false;
		}

		// 非请求消息需匹配事务ID（仅当调用者提供了非零的 requestTid 时进行匹配）
		if (message.type != STUN_BINDING_REQUEST) {
			if (requestTid != nullptr) {
				if (!(message.transactionId == *requestTid)) return false;
			}
		}

		// 解析属性
		const uint8_t* ptr = attrsStart;
		const uint8_t* end = end_of_msg;
		while (ptr + 4 <= end) {
			uint16_t at = ntohs(*(const uint16_t*)ptr);
			uint16_t al = ntohs(*(const uint16_t*)(ptr + 2));
			ptr += 4; if (ptr + al > end) return false;
			const uint8_t* v = ptr;
			// If this is the fingerprint attribute, record and skip it
			if (at == ATTR_FINGERPRINT) {
				if (al != 4) return false;
				message.hasFingerprint = true;
				message.fingerprint = ntohl(*(const uint32_t*)v);
				ptr += (al + 3) & ~3;
				continue;
			}
			switch (at) {
			case ATTR_MAPPED_ADDRESS:
				if (al == 8 && v[1] == 0x01) { message.hasMappedAddress = true; message.mappedAddress.port = ntohs(*(const uint16_t*)(v + 2)); message.mappedAddress.ip = ntohl(*(const uint32_t*)(v + 4)); }
				break;
			case ATTR_XOR_MAPPED_ADDRESS:
				if (al == 8 && v[1] == 0x01) { message.hasXorMappedAddress = true; message.xorMappedAddress.port = ntohs(*(const uint16_t*)(v + 2)) ^ (STUN_MAGIC_COOKIE >> 16); message.xorMappedAddress.ip = ntohl(*(const uint32_t*)(v + 4)) ^ STUN_MAGIC_COOKIE; }
				break;
			case ATTR_OTHER_ADDRESS:
				if (al == 8 && v[1] == 0x01) { message.hasOtherAddress = true; message.otherAddress.port = ntohs(*(const uint16_t*)(v + 2)); message.otherAddress.ip = ntohl(*(const uint32_t*)(v + 4)); }
				break;
			case ATTR_CHANGED_ADDRESS:
				if (al == 8 && v[1] == 0x01) { message.hasChangedAddress = true; message.changedAddress.port = ntohs(*(const uint16_t*)(v + 2)); message.changedAddress.ip = ntohl(*(const uint32_t*)(v + 4)); }
				break;
			case ATTR_RESPONSE_ORIGIN:
				if (al == 8 && v[1] == 0x01) { message.hasResponseOrigin = true; message.responseOrigin.port = ntohs(*(const uint16_t*)(v + 2)); message.responseOrigin.ip = ntohl(*(const uint32_t*)(v + 4)); }
				break;
			case ATTR_SOURCE_ADDRESS:
				if (al == 8 && v[1] == 0x01) { message.hasSourceAddress = true; message.sourceAddress.port = ntohs(*(const uint16_t*)(v + 2)); message.sourceAddress.ip = ntohl(*(const uint32_t*)(v + 4)); }
				break;
			case ATTR_CHANGE_REQUEST:
				if (al == 4) { message.hasChangeRequest = true; message.changeRequest = ntohl(*(const uint32_t*)v); }
				break;
			case ATTR_SOFTWARE:
				if (al > 0) { message.hasSoftware = true; message.software.assign((const char*)v, al); }
				break;
			// ATTR_FINGERPRINT handled above
			case ATTR_ERROR_CODE:
				if (al >= 4) { message.hasErrorCode = true; message.errorCode = v[2] * 100 + v[3]; if (al > 4) message.errorReason.assign((const char*)(v + 4), al - 4); }
				break;
			default: break; // 忽略未知属性
			}
			ptr += (al + 3) & ~3;
		}
		return true;
	}

} // namespace StunProtocol
