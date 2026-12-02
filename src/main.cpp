// =============================================================================
// Step 8：协议编码/解码/流式解析器验证
//
// 只依赖 protocol.hpp/.cpp；不启动串口、不启动模拟 STM32。
// 验证内容：编码、解码、分片接收、坏 CRC、RESULT/TRACE/HEART、ROTATION。
// =============================================================================

#include "protocol.hpp"

#include <cstdio>
#include <vector>

// 单条断言：打印 PASS/FAIL，返回是否通过。
// cond：条件；name：断言名称；返回：cond。
static bool expect(bool cond, const char* name)
{
    std::printf("[%s] %s\n", cond ? "PASS" : "FAIL", name);
    return cond;
}

// 协议单元测试，按步骤独立验证。
// 返回：全部通过 true。
static bool protocolUnitTests()
{
    bool ok = true;

    // Step 1：WHEEL/MOVE 编码
    std::printf("\n[STEP 1] WHEEL/MOVE 编码\n");
    const proto::Frame cmd = proto::makeWheelMove(7, 60, 0, 100);
    proto::printRx(cmd);
    const std::vector<uint8_t> bytes = proto::encodeFrame(cmd);
    proto::printHex(bytes, "  bytes", 64);
    if (!expect(bytes.size() == 10 && bytes[0] == 0xAA && bytes[1] == 0x55, "帧长度/帧头")) ok = false;
    if (!expect(bytes[2] == 7 && bytes[3] == 1 && bytes[4] == 1 && bytes[5] == 3,
                "SEQ/OBJECT/TYPE/LEN")) ok = false;

    // Step 2：解码并检查负载
    std::printf("\n[STEP 2] WHEEL/MOVE 解码\n");
    proto::Parser parser;
    parser.feed(bytes.data(), bytes.size());
    proto::Frame decoded;
    const bool decoded_ok = parser.pop(&decoded);
    if (decoded_ok) proto::printRx(decoded);
    if (!expect(decoded_ok && decoded.object == proto::Object::Wheel && decoded.seq == 7,
                "WHEEL/MOVE 解码")) ok = false;
    if (!expect(decoded.type == proto::type::kMove && decoded.payload.size() == 3 &&
                decoded.payload[0] == 60 && decoded.payload[2] == 100,
                "WHEEL/MOVE 负载")) ok = false;

    // Step 3：一字节一字节喂，模拟串口分片
    std::printf("\n[STEP 3] 分片接收\n");
    proto::Parser frag;
    for (uint8_t b : bytes) frag.feed(&b, 1);
    proto::Frame f2;
    if (!expect(frag.pop(&f2) && f2.payload == decoded.payload, "分片接收")) ok = false;

    // Step 4：坏 CRC 拒绝，然后重新同步
    std::printf("\n[STEP 4] 坏 CRC 与重同步\n");
    std::vector<uint8_t> bad = bytes;
    bad.back() ^= 0xFF;
    proto::Parser resync;
    resync.feed(bad.data(), bad.size());
    proto::Frame bad_frame;
    if (!expect(!resync.pop(&bad_frame), "坏 CRC 拒绝")) ok = false;
    resync.feed(bytes.data(), bytes.size());
    if (!expect(resync.pop(&bad_frame), "坏帧后重同步")) ok = false;

    // Step 5：RESULT / TRACE / HEART
    std::printf("\n[STEP 5] RESULT/TRACE/HEART\n");
    const proto::Frame result = proto::makeResult(9, 0);
    proto::printRx(result);
    uint8_t code = 1;
    if (!expect(proto::parseResult(result, &code) && code == 0, "RESULT 解析")) ok = false;

    const proto::Frame trace = proto::makeTrace(10, 0b00011000);
    proto::printRx(trace);
    uint8_t bits = 0;
    if (!expect(proto::parseTrace(trace, &bits) && bits == 0b00011000, "TRACE 解析")) ok = false;

    const proto::Frame heart = proto::makeHeart(11, proto::Object::Rod, 0);
    proto::printRx(heart);
    uint8_t state = 1;
    if (!expect(proto::parseHeart(heart, &state) && state == 0, "HEART 解析")) ok = false;

    // Step 6：ROTATION 的类型和负载
    std::printf("\n[STEP 6] ROTATION/ROTATE\n");
    const proto::Frame rot = proto::makeRotationMove(12, 1);
    proto::printRx(rot);
    if (!expect(rot.object == proto::Object::Rotation && rot.type == proto::type::kRotatePos &&
                rot.payload.size() == 1 && rot.payload[0] == 1,
                "ROTATION/ROTATE 类型/负载")) ok = false;

    return ok;
}

// 程序入口：只跑协议测试。
int main()
{
    std::printf("==================----- Step 8 · 协议单元测试 -----==================\n");
    return protocolUnitTests() ? 0 : 1;
}
