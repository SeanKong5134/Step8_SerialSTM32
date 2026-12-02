# Step 8 · 协议编码/解码/流式解析器验证

> 当前工程只验证协议本身，不启动串口、不启动模拟 STM32、不需要 PTY 或显示器。
> 代码只依赖标准 C++17；`protocol.hpp/.cpp` 是唯一被测试的模块。
> `serial_link.*` 和 `include/CSerialPort` 仍保留在工程里，但当前未加入构建目标；
> 以后恢复串口通信时再把它们加回 CMake 即可。

## 验证内容

按 6 步测试：

1. WHEEL/MOVE 编码：帧长、帧头、SEQ/OBJECT/TYPE/LEN；
2. WHEEL/MOVE 解码：Parser 取出帧并检查负载；
3. 分片接收：一字节一字节喂给 Parser；
4. 坏 CRC：拒绝坏帧，并能在随后重新同步；
5. RESULT/TRACE/HEART：构造、打印、解析；
6. ROTATION/ROTATE：类型和负载。

## 文件

| 文件 | 内容 |
|---|---|
| [`src/protocol.hpp`](src/protocol.hpp) / [`src/protocol.cpp`](src/protocol.cpp) | 帧格式、CRC8、编码、流式 Parser、消息构造/解析、打印 |
| [`src/main.cpp`](src/main.cpp) | 6 步协议测试 |
| [`PROTOCOL.md`](PROTOCOL.md) | 协议文档 |

## 构建和运行

```bash
cd Step8_SerialSTM32
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/step8
```

预期：**11/11 PASS**，退出码 0。

CLion：打开本文件夹，target `step8`，直接运行即可；不需要摄像头/串口。旧的 `cmake-build-debug` 先 Reload CMake Project。

## 说明

- 没有 `stm32_sim.hpp/.cpp`，不再模拟下位机；
- 没有串口线程、没有 PTY；
- `SerialLink`/CSerialPort 文件保留，但当前 `step8` 不编译它们；只验证协议时不需要。
