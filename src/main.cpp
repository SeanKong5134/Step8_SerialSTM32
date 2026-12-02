// =============================================================================
// Step 8：CSerialPort + OBJECT/TYPE 串口协议的主机演示
//
// 结构：
//   - SerialLink：唯一的类（串口）；
//   - protocol.*：帧/CRC/各 OBJECT 命令（自由函数）；
//   - stm32_sim.*：模拟 STM32（自由函数）；
//   - 本文件：发送命令、等 RESULT、打印 HEART/TRACE、自测。
//
//   ./build/step8             # PTY + 模拟 STM32
//   ./build/step8 --self-test # 协议/通信验收
//   ./build/step8 --device /dev/ttyUSB0
// =============================================================================

#include "protocol.hpp"
#include "serial_link.hpp"
#include "stm32_sim.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

// 通信统计。
struct Stats
{
    int result_ok = 0; // RESULT=0
    int result_fail = 0; // RESULT=1
    int trace = 0; // TRACE 帧数
    int heart = 0; // HEART 帧数
};

// 打印 HEX。
// bytes：数据；max_bytes：最多几个；label：前缀。
static void printHex(const std::vector<uint8_t> &bytes, size_t max_bytes, const char *label)
{
    std::printf("%s (%zu B):", label, bytes.size());
    const size_t n = std::min(bytes.size(), max_bytes);
    for (size_t i = 0; i < n; ++i) std::printf(" %02X", bytes[i]);
    if (bytes.size() > n) std::printf(" ...");
    std::printf("\n");
}

// 打印并统计一帧。
// f：帧；stats：统计。
static void printRx(const proto::Frame &f, Stats &stats)
{
    std::printf("[HOST RX] %s/%s seq=%u len=%zu\n", proto::objectName(f.object),
                proto::typeName(f.object, f.type), f.seq, f.payload.size());
    if (f.object == proto::Object::RPi && f.type == proto::type::kResult)
    {
        uint8_t code = 0;
        if (proto::parseResult(f, &code))
        {
            std::printf("[HOST]   RESULT code=%u\n", code);
            if (code == 0) ++stats.result_ok;
            else ++stats.result_fail;
        }
    } else if (f.object == proto::Object::RPi && f.type == proto::type::kTrace)
    {
        uint8_t bits = 0;
        if (proto::parseTrace(f, &bits))
        {
            std::printf("[HOST]   TRACE bits=%u\n", bits);
            ++stats.trace;
        }
    } else if (f.type == proto::type::kHeart)
    {
        uint8_t state = 0;
        if (proto::parseHeart(f, &state))
        {
            std::printf("[HOST]   HEART object=%s state=%u\n", proto::objectName(f.object), state);
            ++stats.heart;
        }
    }
}

// 发送一帧并打印。
// link：串口；f：帧；返回：写成功 true。
static bool sendFrame(SerialLink &link, const proto::Frame &f)
{
    const std::vector<uint8_t> bytes = proto::encodeFrame(f);
    printHex(bytes, 32, "[HOST TX]");
    return link.send(f);
}

// 读一帧并打印。
// link：串口；f：输出；timeout_ms：超时；stats：统计；返回：读到 true。
static bool readFrame(SerialLink &link, proto::Frame *f, int timeout_ms, Stats &stats)
{
    if (!link.waitFrame(f, timeout_ms)) return false;
    printRx(*f, stats);
    return true;
}

// 发送命令并等待 R_PI/RESULT（一次只允许一个命令在途）。
// link：串口；cmd：命令；timeout_ms：超时；stats：统计；
// 返回：RESULT=0 true；超时/失败 false。
static bool runCommand(SerialLink &link, const proto::Frame &cmd, int timeout_ms, Stats &stats)
{
    if (!sendFrame(link, cmd)) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline)
    {
        proto::Frame f;
        if (!readFrame(link, &f, 100, stats)) continue;
        if (f.object == proto::Object::RPi && f.type == proto::type::kResult)
        {
            uint8_t code = 0;
            if (proto::parseResult(f, &code)) return code == 0;
        }
    }
    std::printf("[HOST] 等待 RESULT 超时: %s/%s\n", proto::objectName(cmd.object),
                proto::typeName(cmd.object, cmd.type));
    return false;
}

// 协议单元测试。
// 返回：全部通过 true。
static bool protocolUnitTests()
{
    bool ok = true;
    auto check = [&ok](bool cond, const char *name)
    {
        std::printf("[%s] %s\n", cond ? "PASS" : "FAIL", name);
        if (!cond) ok = false;
    };

    const proto::Frame cmd = proto::makeWheelMove(7, 60, 0, 100);
    const std::vector<uint8_t> bytes = proto::encodeFrame(cmd);
    check(bytes.size() == 10 && bytes[0] == 0xAA && bytes[1] == 0x55, "WHEEL/MOVE 帧长/帧头");
    check(bytes[2] == 7 && bytes[3] == 1 && bytes[4] == 1 && bytes[5] == 3, "SEQ/OBJECT/TYPE/LEN");

    proto::Parser parser;
    parser.feed(bytes.data(), bytes.size());
    proto::Frame decoded;
    check(parser.pop(&decoded) && decoded.object == proto::Object::Wheel && decoded.seq == 7,
          "WHEEL/MOVE 解码");
    check(decoded.type == proto::type::kMove && decoded.payload.size() == 3 &&
          decoded.payload[0] == 60 && decoded.payload[2] == 100,
          "WHEEL/MOVE 负载");

    proto::Parser frag;
    for (uint8_t b: bytes) frag.feed(&b, 1);
    proto::Frame f2;
    check(frag.pop(&f2) && f2.payload == decoded.payload, "分片接收");

    std::vector<uint8_t> bad = bytes;
    bad.back() ^= 0xFF;
    proto::Parser resync;
    resync.feed(bad.data(), bad.size());
    proto::Frame bad_frame;
    check(!resync.pop(&bad_frame), "坏 CRC 拒绝");
    resync.feed(bytes.data(), bytes.size());
    check(resync.pop(&bad_frame), "坏帧后重同步");

    uint8_t code = 0;
    check(proto::parseResult(proto::makeResult(9, 0), &code) && code == 0, "RESULT 解析");
    uint8_t bits = 0;
    check(proto::parseTrace(proto::makeTrace(10, 0b00011000), &bits) && bits == 0b00011000,
          "TRACE 解析");
    uint8_t state = 1;
    check(proto::parseHeart(proto::makeHeart(11, proto::Object::Rod, 0), &state) && state == 0,
          "HEART 解析");

    const proto::Frame rot = proto::makeRotationMove(12, 1);
    check(rot.object == proto::Object::Rotation && rot.type == proto::type::kRotatePos &&
          rot.payload.size() == 1 && rot.payload[0] == 1,
          "ROTATION/ROTATE 类型/负载");
    return ok;
}

// 运行通信演示。
// self_test：是否验收；device：真实串口（空=PTY+模拟 STM32）。
// 返回：0 成功；1 失败。
static int runCommunication(bool self_test, const std::string &device)
{
    std::string slave;
    int master_fd = -1;
    std::atomic<bool> sim_running{false};
    std::thread sim_thread;

    if (device.empty())
    {
        std::string err;
        if (!createPty(&slave, &master_fd, &err))
        {
            std::printf("创建 PTY 失败: %s\n", err.c_str());
            return 1;
        }
    } else
    {
        slave = device;
    }

    SerialLink link;
    std::string err;
    if (!link.open(slave, 115200, &err))
    {
        std::printf("打开串口失败: %s\n", err.c_str());
        if (master_fd >= 0) ::close(master_fd);
        return 1;
    }
    std::printf("[HOST] 串口: %s (115200 8N1, CSerialPort)\n", slave.c_str());

    if (device.empty())
    {
        sim_running = true;
        sim_thread = std::thread(runStm32Sim, master_fd, std::ref(sim_running));
    }

    Stats stats;
    uint8_t seq = 1;
    int commands = 0;
    int ok_results = 0;

    // 5 条命令：底盘移动/旋转、丝杆、夹爪、转盘。
    const proto::Frame cmds[] = {
        proto::makeWheelMove(seq++, 60, 0, 100),
        proto::makeWheelRotate(seq++, 40, 64),
        proto::makeRodMove(seq++, 1),
        proto::makeJawSwitch(seq++, 1),
        proto::makeRotationMove(seq++, 1),
    };
    const int timeouts_ms[] = {1000, 1000, 3000, 1000, 1000};
    for (int i = 0; i < 5; ++i)
    {
        ++commands;
        if (runCommand(link, cmds[i], timeouts_ms[i], stats)) ++ok_results;
    }

    // 再等一会儿，确保能看到 TRACE / HEART。
    for (int i = 0; i < 20 && (stats.trace == 0 || stats.heart == 0); ++i)
    {
        proto::Frame f;
        readFrame(link, &f, 100, stats);
    }

    std::printf("[HOST] 统计: 命令=%d 成功RESULT=%d 失败RESULT=%d TRACE=%d HEART=%d\n", commands,
                stats.result_ok, stats.result_fail, stats.trace, stats.heart);

    if (sim_running)
    {
        sim_running = false;
        if (sim_thread.joinable()) sim_thread.join();
    }
    link.close();
    if (master_fd >= 0) ::close(master_fd);

    if (!self_test) return 0;

    bool ok = true;
    auto check = [&ok](bool cond, const char *name)
    {
        std::printf("[%s] %s\n", cond ? "PASS" : "FAIL", name);
        if (!cond) ok = false;
    };
    check(ok_results == commands, "所有命令收到成功 RESULT");
    check(stats.result_fail == 0, "没有失败 RESULT");
    check(stats.trace >= 1, "收到 TRACE");
    check(stats.heart >= 1, "收到 HEART");
    std::printf("------------------------------------------------------------\n");
    std::printf("验收: Step 8  %s\n", ok ? "全部通过" : "有失败");
    return ok ? 0 : 1;
}

// 程序入口：--self-test / --device。
int main(int argc, char **argv)
{
    bool self_test = false;
    std::string device;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--self-test") self_test = true;
        else if (a == "--device" && i + 1 < argc) device = argv[++i];
        else if (a == "--help" || a == "-h")
        {
            std::printf("用法: step8 [--self-test] [--device /dev/ttyUSB0]\n");
            return 0;
        }
    }
    if (self_test)
    {
        std::printf("==================== Step 8 · 协议单元测试 ====================\n");
        const bool unit = protocolUnitTests();
        std::printf("==================== Step 8 · 虚拟串口通信 ====================\n");
        return (unit && runCommunication(true, "") == 0) ? 0 : 1;
    }
    return runCommunication(false, device);
}
