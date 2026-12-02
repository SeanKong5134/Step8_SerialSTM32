# =============================================================================
# Step 8：协议编码/解码/流式解析器验证
#
# 当前只构建 main.cpp + protocol.cpp，不依赖串口库、不依赖模拟 STM32。
# serial_link.* 和 include/CSerialPort 保留在工程里，但未加入本目标；
# 以后恢复串口通信时再把它们加回 CMake 即可。
# =============================================================================
cmake_minimum_required(VERSION 3.16)
project(Step8_SerialSTM32 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_executable(step8
  src/main.cpp
  src/protocol.cpp
)
target_include_directories(step8 PRIVATE src)

# CTest：只跑协议单元测试，不需要串口/PTY/STM32。
enable_testing()
add_test(NAME step8_selftest COMMAND step8)
