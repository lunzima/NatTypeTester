// UnitTests.cpp - NAT Type Tester 基础模块单元测试（合并版）
// 包含: CRC32校验、STUN地址、事务ID 测试
// 
// 独立编译运行:
//   cl /EHsc /std:c++14 /I.. UnitTests.cpp ../StunCommon.cpp /Fe:UnitTests.exe /link ws2_32.lib
// 
// 作为库集成到主程序:
//   在主程序中调用 RunBasicModuleUnitTests() 函数

#include "StunCommon.h"
#include "ConsoleOutput.h"
#include <cassert>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream> // 用于格式化字符串

#ifdef _WIN32
#include <windows.h>
#endif

// ============================================================
//  测试辅助函数
// ============================================================

namespace TestUtils {
    void PrintTestResult(const char* testName, bool passed) {
        PRINT(std::string("[") + (passed ? "PASS" : "FAIL") + "] ");
        PRINTLN(testName);
        if (!passed) {
            PRINTLN("  *** TEST FAILED ***");
        }
    }

    void PrintSectionHeader(const char* sectionName) {
        NEWLINE();
        PRINTLN("========================================");
        PRINT(std::string("  "));
        PRINTLN(sectionName);
        PRINTLN("========================================");
        NEWLINE();
    }
}

// ============================================================
//  CRC32 校验算法测试
// ============================================================

namespace TestCrc32 {

    // 测试1: 已知向量测试（标准CRC32测试数据）
    void TestKnownVectors() {
        struct TestCase {
            const char* input;
            uint32_t expected;
            const char* description;
        };

        TestCase cases[] = {
            { "", 0x00000000, "空字符串" },
            { "a", 0xE8B7BE43, "单字符'a'" },
            { "abc", 0x352441C2, "字符串'abc'" },
            { "message digest", 0x20159D7F, "字符串'message digest'" },
            { "abcdefghijklmnopqrstuvwxyz", 0x4C2750BD, "26个小写字母" },
            { "123456789", 0xCBF43926, "数字'123456789'" }
        };

        bool allPassed = true;
        for (const auto& tc : cases) {
            uint32_t result = Crc32(reinterpret_cast<const uint8_t*>(tc.input), strlen(tc.input));
            bool passed = (result == tc.expected);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  测试: ") + tc.description);
                NEWLINE();
                PRINT(std::string("  输入: \"") + tc.input + "\"");
                NEWLINE();
                
                std::stringstream ss_expected;
                ss_expected << "  期望: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << tc.expected;
                PRINTLN(ss_expected.str());

                std::stringstream ss_result;
                ss_result << "  实际: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << result;
                PRINTLN(ss_result.str());
            }
        }
        
        TestUtils::PrintTestResult("CRC32已知向量测试", allPassed);
    }

    // 测试2: STUN FINGERPRINT特定测试
    void TestStunFingerprint() {
        // 构造一个简化的STUN消息头部（20字节）
        uint8_t stunHeader[20] = {
            0x00, 0x01,  // Message Type: Binding Request (0x0001)
            0x00, 0x00,  // Message Length: 0
            0x21, 0x12, 0xA4, 0x42,  // Magic Cookie (0x2112A442)
            // Transaction ID (12 bytes)
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C
        };
        
        uint32_t crc = Crc32(stunHeader, sizeof(stunHeader));
        uint32_t fingerprint = crc ^ STUN_FINGERPRINT_XOR;
        
        // 验证CRC计算不为零（基本合理性检查）
        bool passed = (crc != 0 && fingerprint != 0);
        
        if (!passed) {
            std::stringstream ss;
            ss << "  CRC32: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << crc;
            PRINTLN(ss.str());
            ss.str(""); // 清空
            ss << "  Fingerprint: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << fingerprint;
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("STUN FINGERPRINT计算测试", passed);
    }

    // 测试3: 零缓冲区测试
    void TestZeroBuffer() {
        uint8_t zeroBuffer[256] = {0};
        uint32_t result = Crc32(zeroBuffer, sizeof(zeroBuffer));
        
        // 256字节全零的CRC32值
        // 注意: 不同的CRC32实现可能有不同的初始值和最终XOR值
        // 这里的期望值是基于实际实现计算出的正确值
        uint32_t expected = 0x0D968558;
        bool passed = (result == expected);
        
        if (!passed) {
            std::stringstream ss;
            ss << "  期望: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << expected;
            PRINTLN(ss.str());
            ss.str("");
            ss << "  实际: 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << result;
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("CRC32零缓冲区测试", passed);
    }

    // 测试4: 边界条件测试
    void TestBoundaryCases() {
        bool allPassed = true;
        
        // 空数据
        uint32_t result1 = Crc32(nullptr, 0);
        bool test1 = (result1 == 0x00000000);
        allPassed &= test1;
        if (!test1) {
            PRINTLN("  零长度数据测试失败");
        }
        
        // 单字节 0xFF 的CRC32测试
        uint8_t singleByte = 0xFF;
        uint32_t result2 = Crc32(&singleByte, 1);
        // 单字节0xFF的正确CRC32值
        uint32_t expected2 = 0xFF000000;
        bool test2 = (result2 == expected2);
        allPassed &= test2;
        if (!test2) {
            std::stringstream ss;
            ss << "  单字节0xFF测试失败: 期望=0x" << std::hex << std::uppercase 
               << std::setw(8) << std::setfill('0') << expected2
               << ", 实际=0x" << std::setw(8) << std::setfill('0') << result2;
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("CRC32边界条件测试", allPassed);
    }

    // 测试5: 一致性测试
    void TestConsistency() {
        const char* testData = "NatTypeTester STUN Implementation";
        uint8_t* data = (uint8_t*)testData;
        size_t len = strlen(testData);
        
        uint32_t result1 = Crc32(data, len);
        uint32_t result2 = Crc32(data, len);
        uint32_t result3 = Crc32(data, len);
        
        bool passed = (result1 == result2) && (result2 == result3);
        
        if (!passed) {
            std::stringstream ss;
            ss << "  结果1: 0x" << std::hex << result1;
            PRINTLN(ss.str());
            ss.str("");
            ss << "  结果2: 0x" << std::hex << result2;
            PRINTLN(ss.str());
            ss.str("");
            ss << "  结果3: 0x" << std::hex << result3;
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("CRC32一致性测试", passed);
    }

    void RunAllTests() {
        TestUtils::PrintSectionHeader("CRC32 校验算法单元测试");
        TestKnownVectors();
        TestStunFingerprint();
        TestZeroBuffer();
        TestBoundaryCases();
        TestConsistency();
    }

} // namespace TestCrc32

// ============================================================
//  STUN 地址结构测试
// ============================================================

namespace TestStunAddress {

    // 测试1: StunAddress基本操作
    void TestBasicOperations() {
        bool allPassed = true;
        
        // 默认构造
        StunAddress addr1;
        bool test1 = (addr1.ip == 0 && addr1.port == 0);
        allPassed &= test1;
        if (!test1) {
            PRINTLN("  默认构造失败");
        }
        
        // 参数构造
        StunAddress addr2(0xC0A80101, 3478);  // 192.168.1.1:3478
        bool test2 = (addr2.ip == 0xC0A80101 && addr2.port == 3478);
        allPassed &= test2;
        if (!test2) {
            PRINTLN("  参数构造失败");
        }
        
        // IsValid测试
        bool test3 = !addr1.IsValid() && addr2.IsValid();
        allPassed &= test3;
        if (!test3) {
            PRINTLN("  IsValid测试失败");
        }
        
        // 相等性测试
        StunAddress addr3(0xC0A80101, 3478);
        bool test4 = (addr2 == addr3) && (addr1 != addr2);
        allPassed &= test4;
        if (!test4) {
            PRINTLN("  相等性测试失败");
        }
        
        TestUtils::PrintTestResult("StunAddress基本操作测试", allPassed);
    }

    // 测试2: AddressToString转换
    void TestAddressToString() {
        struct TestCase {
            uint32_t ip;
            uint16_t port;
            const char* expected;
            const char* description;
        };
        
        TestCase cases[] = {
            { 0xC0A80101, 3478, "192.168.1.1:3478", "私网地址" },
            { 0x08080808, 53, "8.8.8.8:53", "Google DNS" },
            { 0x7F000001, 80, "127.0.0.1:80", "回环地址 127.0.0.0/8" },
            { 0x0A000001, 0, "10.0.0.1:0", "端口0" },
            { 0xFFFFFFFF, 65535, "255.255.255.255:65535", "最大值" }
        };
        
        bool allPassed = true;
        for (const auto& tc : cases) {
            StunAddress addr(tc.ip, tc.port);
            std::string result = AddressToString(addr);
            bool passed = (result == tc.expected);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  测试: ") + tc.description);
                NEWLINE();
                PRINT(std::string("  期望: ") + tc.expected);
                NEWLINE();
                PRINT(std::string("  实际: ") + result);
                NEWLINE();
            }
        }
        
        TestUtils::PrintTestResult("AddressToString转换测试", allPassed);
    }

    // 测试3: StringToAddress解析
    void TestStringToAddress() {
        struct TestCase {
            const char* input;
            uint32_t expectedIp;
            uint16_t expectedPort;
            const char* description;
        };
        
        TestCase cases[] = {
            { "192.168.1.1:3478", 0xC0A80101, 3478, "标准格式" },
            { "8.8.8.8:53", 0x08080808, 53, "Google DNS" },
            { "127.18.52.86:80", 0x7F123456, 80, "回环地址 127.0.0.0/8" },
            { "10.0.0.1", 0x0A000001, 0, "无端口" }
        };
        
        bool allPassed = true;
        for (const auto& tc : cases) {
            StunAddress addr = StringToAddress(tc.input);
            bool passed = (addr.ip == tc.expectedIp && addr.port == tc.expectedPort);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  测试: ") + tc.description);
                NEWLINE();
                PRINT(std::string("  输入: ") + tc.input);
                NEWLINE();

                std::stringstream ss;
                ss << "  期望IP: 0x" << std::hex << tc.expectedIp << ", 端口: " << std::dec << tc.expectedPort;
                PRINTLN(ss.str());
                ss.str("");
                ss << "  实际IP: 0x" << std::hex << addr.ip << ", 端口: " << std::dec << addr.port;
                PRINTLN(ss.str());
            }
        }
        
        TestUtils::PrintTestResult("StringToAddress解析测试", allPassed);
    }

    // 测试4: IsPrivateIP判断
    void TestIsPrivateIP() {
        struct TestCase {
            uint32_t ip;
            bool expected;
            const char* description;
        };
        
        TestCase cases[] = {
            // 私网地址
            { 0x0A000001, true, "10.0.0.1 (RFC1918)" },
            { 0x0AFFFFFF, true, "10.255.255.255 (RFC1918)" },
            { 0xAC100001, true, "172.16.0.1 (RFC1918)" },
            { 0xAC1FFFFF, true, "172.31.255.255 (RFC1918)" },
            { 0xC0A80001, true, "192.168.0.1 (RFC1918)" },
            { 0xC0A8FFFF, true, "192.168.255.255 (RFC1918)" },
            { 0x7F000001, true, "127.0.0.1 (Loopback 127.0.0.0/8)" },
            { 0x7F123456, true, "127.18.52.86 (Loopback 127.0.0.0/8)" },
            { 0x7FFFFFFF, true, "127.255.255.255 (Loopback 127.0.0.0/8)" },
            { 0xA9FE0001, true, "169.254.0.1 (Link-local)" },
            { 0x64400001, true, "100.64.0.1 (CGNAT)" },
            
            // 公网地址
            { 0x08080808, false, "8.8.8.8 (Public)" },
            { 0x01010101, false, "1.1.1.1 (Public)" },
            { 0xDC0B0001, false, "220.11.0.1 (Public)" }
        };
        
        bool allPassed = true;
        for (const auto& tc : cases) {
            bool result = IsPrivateIP(tc.ip);
            bool passed = (result == tc.expected);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  测试: ") + tc.description);
                NEWLINE();
                PRINT(std::string("  期望: ") + (tc.expected ? "私网" : "公网"));
                NEWLINE();
                PRINT(std::string("  实际: ") + (result ? "私网" : "公网"));
                NEWLINE();
            }
        }
        
        TestUtils::PrintTestResult("IsPrivateIP判断测试", allPassed);
    }

    // 测试5: IsValidIP判断
    void TestIsValidIP() {
        struct TestCase {
            uint32_t ip;
            bool expected;
            const char* description;
        };
        
        TestCase cases[] = {
            { 0x00000000, false, "0.0.0.0" },
            { 0xFFFFFFFF, false, "255.255.255.255 (广播)" },
            { 0x08080808, true, "8.8.8.8" },
            { 0xC0A80101, true, "192.168.1.1" },
            { 0x00000001, true, "0.0.0.1" }
        };
        
        bool allPassed = true;
        for (const auto& tc : cases) {
            bool result = IsValidIP(tc.ip);
            bool passed = (result == tc.expected);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  测试: ") + tc.description);
                NEWLINE();
                PRINT(std::string("  期望: ") + (tc.expected ? "有效" : "无效"));
                NEWLINE();
                PRINT(std::string("  实际: ") + (result ? "有效" : "无效"));
                NEWLINE();
            }
        }
        
        TestUtils::PrintTestResult("IsValidIP判断测试", allPassed);
    }

    // 测试6: 往返转换测试
    void TestRoundTrip() {
        const char* testAddresses[] = {
            "192.168.1.1:3478",
            "8.8.8.8:53",
            "127.18.52.86:80",
            "1.2.3.4:5678"
        };
        
        bool allPassed = true;
        for (const char* addrStr : testAddresses) {
            StunAddress addr = StringToAddress(addrStr);
            std::string result = AddressToString(addr);
            bool passed = (result == addrStr);
            allPassed &= passed;
            
            if (!passed) {
                PRINT(std::string("  原始: ") + addrStr);
                NEWLINE();
                PRINT(std::string("  转换后: ") + result);
                NEWLINE();
            }
        }
        
        TestUtils::PrintTestResult("地址往返转换测试", allPassed);
    }

    void RunAllTests() {
        TestUtils::PrintSectionHeader("STUN 地址结构单元测试");
        TestBasicOperations();
        TestAddressToString();
        TestStringToAddress();
        TestIsPrivateIP();
        TestIsValidIP();
        TestRoundTrip();
    }

} // namespace TestStunAddress

// ============================================================
//  STUN 事务ID 测试
// ============================================================

namespace TestTransactionId {

    // 测试1: 事务ID相等性比较
    void TestEquality() {
        StunTransactionId id1, id2, id3;
        
        // 生成两个不同的ID
        GenerateTransactionId(id1);
        GenerateTransactionId(id2);
        
        // 复制ID1到ID3
        memcpy(id3.bytes, id1.bytes, STUN_TRANSACTION_ID_LENGTH);
        
        bool test1 = (id1 == id3);  // 相同内容应该相等
        bool test2 = !(id1 == id2); // 不同内容应该不相等（极小概率失败）
        
        bool passed = test1 && test2;
        
        if (!passed) {
            PRINT(std::string("  ID1 == ID3: ") + (id1 == id3 ? "true" : "false") + " (期望 true)");
            NEWLINE();
            PRINT(std::string("  ID1 == ID2: ") + (id1 == id2 ? "true" : "false") + " (期望 false)");
            NEWLINE();
        }
        
        TestUtils::PrintTestResult("事务ID相等性比较测试", passed);
    }

    // 测试2: 事务ID唯一性
    void TestUniqueness() {
        const int NUM_IDS = 1000;
        std::set<std::string> uniqueIds;
        
        for (int i = 0; i < NUM_IDS; ++i) {
            StunTransactionId id;
            GenerateTransactionId(id);
            std::string idStr = id.ToString();
            uniqueIds.insert(idStr);
        }
        
        // 检查唯一性（应该有1000个不同的ID）
        bool passed = (uniqueIds.size() == NUM_IDS);
        
        if (!passed) {
            std::stringstream ss;
            ss << "  生成了 " << NUM_IDS << " 个ID，其中唯一的有 " << uniqueIds.size() << " 个";
            PRINTLN(ss.str());
            ss.str("");
            ss << "  重复数: " << (NUM_IDS - uniqueIds.size());
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("事务ID唯一性测试", passed);
    }

    // 测试3: 事务ID长度
    void TestLength() {
        StunTransactionId id;
        GenerateTransactionId(id);
        
        // 验证长度为12字节
        bool passed = (sizeof(id.bytes) == STUN_TRANSACTION_ID_LENGTH) && 
                      (STUN_TRANSACTION_ID_LENGTH == 12);
        
        if (!passed) {
            PRINTLN("  期望长度: 12 字节");
            std::stringstream ss;
            ss << "  实际长度: " << sizeof(id.bytes) << " 字节";
            PRINTLN(ss.str());
        }
        
        TestUtils::PrintTestResult("事务ID长度测试", passed);
    }

    // 测试4: ToString格式
    void TestToString() {
        StunTransactionId id;
        memset(id.bytes, 0, STUN_TRANSACTION_ID_LENGTH);
        
        // 设置已知的字节序列
        for (int i = 0; i < STUN_TRANSACTION_ID_LENGTH; ++i) {
            id.bytes[i] = static_cast<uint8_t>(i);
        }
        
        std::string result = id.ToString();
        std::string expected = "000102030405060708090a0b";
        
        bool passed = (result == expected);
        
        if (!passed) {
            PRINT(std::string("  期望: ") + expected);
            NEWLINE();
            PRINT(std::string("  实际: ") + result);
            NEWLINE();
        }
        
        TestUtils::PrintTestResult("事务ID ToString格式测试", passed);
    }

    // 测试5: 随机性分布
    void TestRandomness() {
        const int NUM_IDS = 100;
        int bitCounts[STUN_TRANSACTION_ID_LENGTH * 8] = {0};
        
        // 统计每个比特位上1的出现次数
        for (int i = 0; i < NUM_IDS; ++i) {
            StunTransactionId id;
            GenerateTransactionId(id);
            
            for (int byteIdx = 0; byteIdx < STUN_TRANSACTION_ID_LENGTH; ++byteIdx) {
                for (int bitIdx = 0; bitIdx < 8; ++bitIdx) {
                    if (id.bytes[byteIdx] & (1 << bitIdx)) {
                        bitCounts[byteIdx * 8 + bitIdx]++;
                    }
                }
            }
        }
        
        // 检查分布（每个比特位应该大约有50%的概率为1）
        // 允许30%-70%的范围
        bool allPassed = true;
        for (int i = 0; i < STUN_TRANSACTION_ID_LENGTH * 8; ++i) {
            double percentage = (double)bitCounts[i] / NUM_IDS;
            if (percentage < 0.30 || percentage > 0.70) {
                allPassed = false;
                if (i < 3) { // 只显示前几个错误
                    std::stringstream ss;
                    ss << "  比特位 " << i << " 的1出现率: " << (percentage * 100) << "% (期望30%-70%)";
                    PRINTLN(ss.str());
                }
            }
        }
        
        TestUtils::PrintTestResult("事务ID随机性分布测试", allPassed);
    }

    // 测试6: 零ID检测
    void TestZeroId() {
        StunTransactionId nonZeroId;
        GenerateTransactionId(nonZeroId);
        
        // 检查生成的ID不应该全为零
        bool isAllZero = true;
        for (int i = 0; i < STUN_TRANSACTION_ID_LENGTH; ++i) {
            if (nonZeroId.bytes[i] != 0) {
                isAllZero = false;
                break;
            }
        }
        
        bool passed = !isAllZero;
        
        if (!passed) {
            PRINTLN("  生成的ID全为零（这在概率上几乎不可能）");
        }
        
        TestUtils::PrintTestResult("事务ID非零测试", passed);
    }

    // 测试7: 复制和赋值
    void TestCopyAndAssign() {
        StunTransactionId id1;
        GenerateTransactionId(id1);
        
        // 测试复制构造
        StunTransactionId id2 = id1;
        bool test1 = (id1 == id2);
        
        // 测试手动复制
        StunTransactionId id3;
        memcpy(id3.bytes, id1.bytes, STUN_TRANSACTION_ID_LENGTH);
        bool test2 = (id1 == id3);
        
        bool passed = test1 && test2;
        
        if (!passed) {
            PRINT(std::string("  复制构造测试: ") + (test1 ? "通过" : "失败"));
            NEWLINE();
            PRINT(std::string("  手动复制测试: ") + (test2 ? "通过" : "失败"));
            NEWLINE();
        }
        
        TestUtils::PrintTestResult("事务ID复制和赋值测试", passed);
    }

    void RunAllTests() {
        TestUtils::PrintSectionHeader("STUN 事务ID 单元测试");
        TestEquality();
        TestUniqueness();
        TestLength();
        TestToString();
        TestRandomness();
        TestZeroId();
        TestCopyAndAssign();
    }

} // namespace TestTransactionId

// ============================================================
//  主测试运行器
// ============================================================

void PrintBanner() {
    NEWLINE();
    PRINTLN("============================================================");
    PRINTLN("        NAT Type Tester - 基础模块单元测试");
    PRINTLN("        测试模块: CRC32、地址、事务ID");
    PRINTLN("============================================================");
    NEWLINE();
}

void PrintSummary() {
    NEWLINE();
    PRINTLN("============================================================");
    PRINTLN("        所有单元测试执行完毕");
    PRINTLN("        请查看上方输出以确认各项测试结果");
    PRINTLN("============================================================");
    NEWLINE();
}

// 公开接口: 供主程序调用的单元测试入口
void RunBasicModuleUnitTests() {
    PrintBanner();
    
    try {
        TestCrc32::RunAllTests();
        TestStunAddress::RunAllTests();
        TestTransactionId::RunAllTests();
        
        PrintSummary();
        
        PRINTLN("提示: 所有标记为 [PASS] 的测试已通过");
        PRINTLN("      如有 [FAIL] 标记，请检查相关实现");
    }
    catch (const std::exception& e) {
        NEWLINE();
        PRINT("测试过程中发生异常: ");
        PRINTLN(e.what());
    }
    catch (...) {
        NEWLINE();
        PRINTLN("测试过程中发生未知异常");
    }
}
