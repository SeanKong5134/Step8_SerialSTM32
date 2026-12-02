// =============================================================================
// 模拟 STM32（自由函数，不封装成类）
//
// 通过 PTY master fd 收到主机帧，回 R_PI/RESULT，并周期发 TRACE/HEART。
// 真实 STM32 按 PROTOCOL.md 实现；这个函数只用于无硬件自测。
// =============================================================================
#pragma once

#include <atomic>

// 运行模拟 STM32 循环，直到 running=false。
// fd：PTY master 文件描述符；
// running：外部控制的运行标志（主线程置 false 后 join）。
void runStm32Sim(int fd, std::atomic<bool>& running);
