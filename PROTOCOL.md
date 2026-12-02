# 主机 ↔ STM32 UART 协议（v1.0，OBJECT/TYPE + HEART）

> 主机：Linux / Step8（CSerialPort）；下位机：STM32。
> 串口： **115200 8N1，无流控**；多字节值小端（本版负载都是 `u8`，字节序无影响）。

## 1. 帧格式

```
偏移  长度  字段
0     1     0xAA        帧头 1
1     1     0x55        帧头 2
2     1     SEQ         发送方序号 0~255，递增
3     1     OBJECT      接收对象
4     1     TYPE        该对象的消息类型
5     1     LEN         负载长度 0~48
6     LEN   PAYLOAD     负载
6+LEN 1     CRC8        校验
```

- 固定头 6 字节，整帧长度 = **7 + LEN**。
- **CRC8**：多项式 `0x07`，初值 `0x00`，不反射，xorout=0。
- 校验范围：`SEQ, OBJECT, TYPE, LEN, PAYLOAD`，即从偏移 2 开始、长度 `4 + LEN` 的字节； **不包含** `AA 55` 和 CRC 本身。
- 本版没有 `VER` 字段；协议固定为 v1，双方同时升级。以后要演进时再加版本或能力协商。

C 参考：

```c
static uint8_t crc8(const uint8_t *p, uint16_t n)
{
    uint8_t crc = 0x00;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07)
                               : (uint8_t)(crc << 1);
    }
    return crc;
}
```

## 2. OBJECT（接收对象）与方向

| OBJECT | 名称     | 作用              | 命令方向   | 状态/心跳方向 |
|--------|----------|-------------------|------------|---------------|
| 0x01   | WHEEL    | 底盘平移/旋转     | Pi → STM32 | STM32 → Pi    |
| 0x02   | ROD      | 丝杆升降          | Pi → STM32 | STM32 → Pi    |
| 0x03   | JAW      | 夹爪开合          | Pi → STM32 | STM32 → Pi    |
| 0x04   | ROTATION | 转盘三位          | Pi → STM32 | STM32 → Pi    |
| 0x05   | R_PI     | 树莓派：结果/寻迹 | —          | STM32 → Pi    |

> 所有 OBJECT 的 `TYPE=0x0F` 都是 **HEART**；方向统一为 **STM32 → Pi**，负载 1 字节状态。
> 本版是“有限动作 + 请求/应答”协议：主机同一时间只允许一条命令在途，因此 RESULT 不需要
> 再带命令序号；以后要支持流水线，需要在 RESULT 里加 `cmd_seq`。

## 3. 消息表

### 3.1 WHEEL

| TYPE | 名称   | 负载长度 | 负载                                | 补充                                                                                 |
|------|--------|----------|-------------------------------------|--------------------------------------------------------------------------------------|
| 0x01 | MOVE   | 3        | u8 speed, u8 direction, u8 distance | speed×10 mm/s；direction 0~255 ↔ 0~2π（0=前，64=左，128=后，192=右）；distance×10 mm |
| 0x02 | ROTATE | 2        | u8 speed, u8 angle                  | 相对旋转；speed×10 mm/s；angle 0~255 ↔ 0~2π（64≈90°）                                |
| 0x0F | HEART  | 1        | u8 state                            | 0=正常，1=故障；周期 500ms                                                           |

### 3.2 ROD

| TYPE | 名称  | 负载长度 | 负载        | 补充                                   |
|------|-------|----------|-------------|----------------------------------------|
| 0x01 | MOVE  | 1        | u8 position | 1=抓取高度，2=放置高度，3=顶部；0 保留 |
| 0x0F | HEART | 1        | u8 state    | 0=正常，1=故障；周期 500ms             |

### 3.3 JAW

| TYPE | 名称   | 负载长度 | 负载     | 补充                       |
|------|--------|----------|----------|----------------------------|
| 0x01 | SWITCH | 1        | u8 state | 0=打开，1=关闭             |
| 0x0F | HEART  | 1        | u8 state | 0=正常，1=故障；周期 500ms |

### 3.4 ROTATION

| TYPE | 名称   | 负载长度 | 负载        | 补充                       |
|------|--------|----------|-------------|----------------------------|
| 0x01 | ROTATE | 1        | u8 position | 1/2/3=三个托盘位；0 保留   |
| 0x0F | HEART  | 1        | u8 state    | 0=正常，1=故障；周期 500ms |

### 3.5 R_PI

| TYPE | 名称   | 负载长度 | 负载     | 补充                                          |
|------|--------|----------|----------|-----------------------------------------------|
| 0x01 | RESULT | 1        | u8 code  | 0=成功，1=失败；对应最近一条在途命令          |
| 0x02 | TRACE  | 1        | u8 bits  | bit0 最左、bit7 最右；1=该探头压黑线          |
| 0x0F | HEART  | 1        | u8 state | 0=正常，1=故障；R_PI 心跳丢失视为整条链路故障 |

## 4. 交互规则

1. **请求/应答**：主机发一条命令 → STM32 执行完回 `R_PI/RESULT`；主机收到 RESULT 后再发下一条。 **不要流水线发送**，因为
   RESULT 只有 1 字节、没有命令序号。
2. **RESULT 含义**：0=成功，1=失败。失败后主机停止后续动作，进入安全处理。
3. **超时**：WHEEL/JAW/ROTATION 1s，ROD 3s；超时后主机停车并报错。 **运动命令不要自动重发**，避免丝杆/底盘动作执行两次。
4. **心跳**：STM32 每 500ms 为每个 OBJECT 发一条 HEART（WHEEL/ROD/JAW/ROTATION/R_PI），
   state=0 正常、1 故障。主机对每个对象做 1.5s 看门狗：
    - R_PI 心跳丢失 → 整条链路故障，停车；
    - 某个执行器心跳丢失 → 该对象故障，停止相关动作。
5. **TRACE**：STM32 每 100ms 发 `R_PI/TRACE`，8 位寻迹；主机据此算循迹误差。
   TRACE/HEART 可以与 RESULT 交错，主机必须按 `(OBJECT, TYPE)` 分发，不能把 HEART 当 RESULT。
6. **CRC/长度错误**：丢弃该帧并重新找 `AA 55`；不要回复 RESULT（避免坏帧引起动作）。
7. **非法命令**：未知 OBJECT/TYPE、LEN 不对、参数越界 → 回 `R_PI/RESULT(1)`，不执行动作。
8. **范围检查**：STM32 对 speed/direction/distance/position 做范围检查；越界按非法命令处理。
9. **有限动作**：WHEEL/MOVE 是“按方向走 distance”的有限动作，不是持续速度；掉线不会无限跑。
10. **版本**：本版无 VER；修改帧/字段时主机和 STM32 必须同时升级，并在本文件更新版本号。

## 5. 交互实例（含 CRC）

### 5.1 底盘移动

主机 → STM32：WHEEL/MOVE，seq=1，speed=60（×10=600mm/s），direction=0（前），distance=100（×10=1000mm）

```
AA 55 01 01 01 03 3C 00 64 8E
```

STM32 执行完 → 主机：R_PI/RESULT，seq=6，code=0

```
AA 55 06 05 01 01 00 7B
```

在此期间 STM32 还会发心跳/寻迹（示例）：

```
WHEEL/HEART  seq=8  : AA 55 08 01 0F 01 00 5D
R_PI/TRACE   seq=7  : AA 55 07 05 02 01 18 EC
```

### 5.2 底盘原地旋转

主机 → STM32：WHEEL/ROTATE，seq=2，speed=40（×10=400mm/s），angle=64（≈90°）

```
AA 55 02 01 02 02 28 40 0B
```

STM32 → 主机：R_PI/RESULT，code=0（seq 由 STM32 递增）

```
AA 55 07 05 01 01 00 19
```

### 5.3 丝杆/夹爪/转盘

```
ROD/MOVE       seq=3 : AA 55 03 02 01 01 01 F3
JAW/SWITCH     seq=4 : AA 55 04 03 01 01 01 CC
ROTATION/ROTATE seq=5: AA 55 05 04 01 01 01 CC
```

每条命令执行完回一条 `R_PI/RESULT`：

```
AA 55 08 05 01 01 00 29
AA 55 09 05 01 01 00 4B
AA 55 0A 05 01 01 00 ED
```

> 上面的 RESULT seq 只是示例；实际由 STM32 的发送序号递增，主机按“最近一条在途命令”匹配
> （所以一次只能有一条命令在途）。

### 5.4 完整时序

```
HOST  TX WHEEL/MOVE   seq=1
STM32 RX WHEEL/MOVE
STM32 TX HEART(WHEEL) seq=8     (周期 500ms，可交错)
STM32 TX TRACE        seq=7     (周期 100ms，可交错)
STM32 TX RESULT       seq=6 code=0
HOST  RX RESULT       → 成功，发下一条
HOST  TX WHEEL/ROTATE seq=2
...
```

## 6. STM32 端实现建议

1. `HAL_UART_Receive_IT(&huart, &rx_byte, 1)`，回调里把字节放入环形缓冲，再次开启接收；
2. 主循环从环形缓冲取字节，找 `AA 55`，读 `LEN`，等齐 **6 + LEN + 1** 字节；
3. 计算 CRC：从 SEQ（偏移 2）开始，长度 `4 + LEN`，与最后 1 字节比较；
4. 通过后按 `OBJECT + TYPE` 分发；未知组合回 `R_PI/RESULT(1)`，不执行；
5. 执行动作后通过 `HAL_UART_Transmit_DMA`/中断发 `R_PI/RESULT`；
6. 用定时器每 500ms 发 5 个 OBJECT 的 HEART，每 100ms 发 TRACE；
7. 所有发送走队列，ISR 里只做入队；不要在主循环/ISR 里阻塞；
8. 对 speed/direction/distance/position 做范围检查；非法值回 RESULT (1)；
9. 心跳/结果发送与动作执行解耦，避免长动作阻塞心跳；
10. 本版没有 VER/HELLO/ACK/LOG；不要按旧版实现。

最小解析伪代码：

```c
typedef struct { uint8_t buf[128]; uint16_t head, tail; } ring_t;
static void on_rx_byte(uint8_t b) { ring_push(&g_ring, b); }

void poll_protocol(void) {
    uint8_t b;
    while (ring_pop(&g_ring, &b)) {
        g_parser.buf[g_parser.len++] = b;
        // 找 AA 55，读 LEN，等齐 6+LEN+1，CRC 校验
        // 通过 → dispatch(object, type, seq, payload, len);
        // 失败 → 丢 1 字节重新同步
    }
}
```

主机侧实现见 [`src/protocol.cpp`](src/protocol.cpp)；下位机按本文用 C 重写即可。
