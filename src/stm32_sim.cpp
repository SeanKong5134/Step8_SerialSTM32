#include "stm32_sim.hpp"

#include "protocol.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <poll.h>
#include <unistd.h>
#include <vector>

// 模拟器状态（纯数据）。
struct SimState {
  uint8_t seq = 0;       // 发送序号
  uint8_t rod_pos = 1;   // 丝杆预设位置
  uint8_t jaw = 0;       // 夹爪 0 开/1 关
  uint8_t turret = 1;    // 转盘位置
};

// 写整段字节（处理 EAGAIN）。
// fd：master；bytes：数据；running：运行标志；返回：写完 true。
static bool writeAllFd(int fd, const std::vector<uint8_t>& bytes, const std::atomic<bool>& running) {
  size_t off = 0;
  while (off < bytes.size() && running) {
    const ssize_t n = ::write(fd, bytes.data() + off, bytes.size() - off);
    if (n > 0) {
      off += static_cast<size_t>(n);
    } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      pollfd p{fd, POLLOUT, 0};
      ::poll(&p, 1, 20);
    } else {
      return false;
    }
  }
  return off == bytes.size();
}

// 发送一帧。
// fd：master；f：帧；running：运行标志。
static void sendFrame(int fd, const proto::Frame& f, const std::atomic<bool>& running) {
  writeAllFd(fd, proto::encodeFrame(f), running);
}

// 发送 R_PI/RESULT。
// fd：master；state：递增 seq；code：0 成功/1 失败；running：运行标志。
static void sendResult(int fd, SimState& state, uint8_t code, const std::atomic<bool>& running) {
  sendFrame(fd, proto::makeResult(state.seq++, code), running);
}

// 发送 R_PI/TRACE（中间两路压线）。
// fd：master；state：seq；running：运行标志。
static void sendTrace(int fd, SimState& state, const std::atomic<bool>& running) {
  sendFrame(fd, proto::makeTrace(state.seq++, 0b00011000), running);
}

// 发送 OBJECT/HEART。
// fd：master；state：seq；object：对象；state_code：0 正常/1 故障；running：运行标志。
static void sendHeart(int fd, SimState& state, proto::Object object, uint8_t state_code,
                      const std::atomic<bool>& running) {
  sendFrame(fd, proto::makeHeart(state.seq++, object, state_code), running);
}

// 处理主机命令，执行后回 RESULT。
// fd：master；state：模拟器；f：命令；running：运行标志。
static void handleFrame(int fd, SimState& state, const proto::Frame& f,
                        const std::atomic<bool>& running) {
  std::printf("[STM32] RX %s/%s seq=%u len=%zu\n", proto::objectName(f.object),
              proto::typeName(f.object, f.type), f.seq, f.payload.size());
  uint8_t code = 0;
  switch (f.object) {
    case proto::Object::Wheel:
      if (f.type == proto::type::kMove && f.payload.size() == 3) {
        std::printf("[STM32]   WHEEL MOVE speed=%u dir=%u dist=%u\n", f.payload[0], f.payload[1],
                    f.payload[2]);
      } else if (f.type == proto::type::kRotate && f.payload.size() == 2) {
        std::printf("[STM32]   WHEEL ROTATE speed=%u angle=%u\n", f.payload[0], f.payload[1]);
      } else {
        code = 1;
      }
      break;
    case proto::Object::Rod:
      if (f.type == proto::type::kMove && f.payload.size() == 1 && f.payload[0] >= 1 &&
          f.payload[0] <= 3) {
        state.rod_pos = f.payload[0];
        std::printf("[STM32]   ROD MOVE pos=%u\n", state.rod_pos);
      } else {
        code = 1;
      }
      break;
    case proto::Object::Jaw:
      if (f.type == proto::type::kSwitch && f.payload.size() == 1 && f.payload[0] <= 1) {
        state.jaw = f.payload[0];
        std::printf("[STM32]   JAW SWITCH state=%u\n", state.jaw);
      } else {
        code = 1;
      }
      break;
    case proto::Object::Rotation:
      if (f.type == proto::type::kRotatePos && f.payload.size() == 1 && f.payload[0] >= 1 &&
          f.payload[0] <= 3) {
        state.turret = f.payload[0];
        std::printf("[STM32]   ROTATION pos=%u\n", state.turret);
      } else {
        code = 1;
      }
      break;
    case proto::Object::RPi:
      // 主机一般不会给 R_PI 发命令；收到就当作无效。
      code = 1;
      break;
    default:
      code = 1;
      break;
  }
  if (f.type == proto::type::kHeart) {
    // 心跳不需要 RESULT，只表示主机还活着。
    std::printf("[STM32]   HEART from host\n");
    return;
  }
  sendResult(fd, state, code, running);
}

// 运行模拟 STM32，直到 running=false。
void runStm32Sim(int fd, std::atomic<bool>& running) {
  SimState state;
  proto::Parser parser;
  auto last_trace = std::chrono::steady_clock::now();
  auto last_heart = std::chrono::steady_clock::now();

  // 先发一组心跳/寻迹，主机不用等 500ms。
  for (proto::Object o : {proto::Object::Wheel, proto::Object::Rod, proto::Object::Jaw,
                          proto::Object::Rotation, proto::Object::RPi}) {
    sendHeart(fd, state, o, 0, running);
  }
  sendTrace(fd, state, running);

  while (running) {
    pollfd p{fd, POLLIN, 0};
    const int pr = ::poll(&p, 1, 20);
    if (pr > 0) {
      uint8_t buf[256];
      const ssize_t n = ::read(fd, buf, sizeof(buf));
      if (n > 0) {
        parser.feed(buf, static_cast<size_t>(n));
        proto::Frame f;
        while (parser.pop(&f)) handleFrame(fd, state, f, running);
      }
    }

    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_trace).count() >= 100) {
      last_trace = now;
      sendTrace(fd, state, running);
    }
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_heart).count() >= 500) {
      last_heart = now;
      for (proto::Object o : {proto::Object::Wheel, proto::Object::Rod, proto::Object::Jaw,
                              proto::Object::Rotation, proto::Object::RPi}) {
        sendHeart(fd, state, o, 0, running);
      }
    }
  }
}
