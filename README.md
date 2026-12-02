# Step 8 · 独立串口项目：CSerialPort + STM32 UART 协议

> 完全独立工程：C++17 + pthread + CSerialPort，不依赖 OpenCV，不引用其它 Step。
> CSerialPort 已拷贝到 `include/CSerialPort/`；代码只封装一个 `SerialLink`（串口），
> 协议、模拟 STM32、主流程全部是自由函数/结构体。
> 协议详见 [`PROTOCOL.md`](PROTOCOL.md)。

## 演示内容

- 帧：`AA 55 | SEQ | OBJECT | TYPE | LEN | PAYLOAD | CRC8`（无 VER，CRC 覆盖 SEQ..PAYLOAD）；
- OBJECT：`WHEEL / ROD / JAW / ROTATION / R_PI`；
- 主机 → STM32：
  - `WHEEL/MOVE`（速度、方向、距离）、`WHEEL/ROTATE`（速度、角度）；
  - `ROD/MOVE`（1 抓取/2 放置/3 顶部）；
  - `JAW/SWITCH`（0 开/1 关）；
  - `ROTATION/ROTATE`（1/2/3 三个托盘位）；
- STM32 → 主机：
  - `R_PI/RESULT`（0 成功/1 失败，对应最近一条在途命令）；
  - `R_PI/TRACE`（8 路寻迹位图）；
  - **每个 OBJECT 都有 `HEART`（type=0x0F，state 0 正常/1 故障，500ms 周期）**；
- 流式 Parser：半帧、粘包、坏 CRC、重新同步；
- 默认 **PTY 虚拟串口 + 模拟 STM32**，无硬件可跑；`--device` 接真实 STM32。

## 文件

| 文件 | 内容 |
|---|---|
| [`PROTOCOL.md`](PROTOCOL.md) | 帧格式、OBJECT/TYPE 表、HEART、交互规则、示例 HEX、STM32 实现建议 |
| [`src/protocol.hpp`](src/protocol.hpp) / [`src/protocol.cpp`](src/protocol.cpp) | CRC8、帧编码/流式解析、各 OBJECT 命令构造/解析（自由函数） |
| [`include/CSerialPort/`](include/CSerialPort/) | 拷贝的 CSerialPort 核心库（异步串口） |
| [`src/serial_link.hpp`](src/serial_link.hpp) / [`src/serial_link.cpp`](src/serial_link.cpp) | **唯一的封装**：串口打开/发送/收帧队列/关闭 |
| [`src/stm32_sim.hpp`](src/stm32_sim.hpp) / [`src/stm32_sim.cpp`](src/stm32_sim.cpp) | 模拟 STM32：**自由函数**，回 RESULT、发 TRACE/HEART |
| [`src/main.cpp`](src/main.cpp) | 主机演示、等 RESULT、统计 HEART/TRACE、自测 |

## 运行

```bash
cd Step8_SerialSTM32
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

./build/step8             # PTY + 模拟 STM32
./build/step8 --self-test # 协议单元测试 + 通信验收
./build/step8 --device /dev/ttyUSB0   # 接真实 STM32
```

CLion：打开本文件夹，target `step8`，参数 `--self-test`；旧的 `cmake-build-debug` 先 Reload CMake Project。

## 验收

- 协议单元测试 **11 项**：帧头/长度、负载、分片、坏 CRC/重同步、RESULT/TRACE/HEART、ROTATION 类型；
- 通信 **4 项**：5 条命令全部成功 RESULT、无失败 RESULT、收到 TRACE、收到 HEART；
- 合计 **15/15**，CTest 1/1。

示例输出（节选）：

```
[HOST TX] (10 B): AA 55 01 01 01 03 3C 00 64 8E
[STM32] RX WHEEL/MOVE seq=1 len=3
[STM32]   WHEEL MOVE speed=60 dir=0 dist=100
[HOST RX] WHEEL/HEART seq=0 len=1
[HOST]   HEART object=WHEEL state=0
[HOST RX] R_PI/TRACE seq=5 len=1
[HOST]   TRACE bits=24
[HOST RX] R_PI/RESULT seq=6 len=1
[HOST]   RESULT code=0
[HOST] 统计: 命令=5 成功RESULT=5 失败RESULT=0 TRACE=1 HEART=5
```

## 注意

- 本版没有 VER/ACK/HELLO/LOG；主机一次只发一条命令，收到 `RESULT` 再发下一条；
- 心跳是 **STM32 → Pi**，主机按 OBJECT 做 1.5s 看门狗（当前演示只统计 HEART，真实主控可加计时）；
- 真实 STM32 需按 `PROTOCOL.md` 实现 OBJECT/TYPE 分发、RESULT、TRACE、HEART；串口 115200 8N1；
- `dialout` 权限：`sudo usermod -aG dialout $USER` 后重新登录；
- CSerialPort 是第三方库（LGPLv3 with linking exception），LICENSE 已随 `include/CSerialPort` 拷贝。
