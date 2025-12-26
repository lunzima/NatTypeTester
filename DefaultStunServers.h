#pragma once

#include <vector>
#include <string>
#include <utility>

// 默认STUN服务器配置列表
namespace DefaultStunServers {

// 默认STUN服务器列表
inline const std::vector<std::pair<std::string, uint16_t>>& GetDefaultServers() {
    static const std::vector<std::pair<std::string, uint16_t>> defaultServers = {
        {"stun.cloudflare.com", 3478},
        {"stun.bethesda.net", 3478},
        {"stun.miwifi.com", 3478},
        {"stun.chat.bilibili.com", 3478},
        {"stun.voip.blackberry.com", 3478},
        {"stun.nextcloud.com", 3478},
        {"stun.freeswitch.org", 3478}
    };
    return defaultServers;
}

// 获取STUN服务器字符串列表（用于显示和命令行输出）
inline const std::vector<std::string>& GetDefaultServerStrings() {
    static const std::vector<std::string> serverStrings = {
        "stun.cloudflare.com:3478",
        "stun.bethesda.net:3478",
        "stun.miwifi.com:3478",
        "stun.chat.bilibili.com:3478",
        "stun.voip.blackberry.com:3478",
        "stun.nextcloud.com:3478",
        "stun.freeswitch.org:3478"
    };
    return serverStrings;
}

} // namespace DefaultStunServers
