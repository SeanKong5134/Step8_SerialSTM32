# =============================================================================
# Step 8：独立串口项目 —— CSerialPort + 与 STM32 的 UART 协议
#
# 目录：
#   include/CSerialPort/  CSerialPort 库（从 MySerialProject 拷贝的精简副本）
#   src/protocol.*        协议帧/CRC/消息（自由函数）
#   src/serial_link.*     唯一的封装：串口（内部使用 CSerialPort）
#   src/stm32_sim.*       模拟 STM32（自由函数，不封装类）
#   src/main.cpp          主机流程
# =============================================================================
cmake_minimum_required(VERSION 3.16)
project(Step8_SerialSTM32 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

# CSerialPort 以子目录方式编译；静态链接，关闭示例/测试/C 绑定/文档。
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Force static linking" FORCE)
set(CSERIALPORT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CSERIALPORT_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(CSERIALPORT_BUILD_BINDING_C OFF CACHE BOOL "" FORCE)
set(CSERIALPORT_BUILD_DOC OFF CACHE BOOL "" FORCE)
set(CSERIALPORT_ENABLE_NATIVE_SYNC OFF CACHE BOOL "" FORCE)
add_subdirectory(include/CSerialPort)

# 主机程序：协议 + 串口封装 + 模拟 STM32 + 主流程
add_executable(step8
  src/main.cpp
  src/protocol.cpp
  src/serial_link.cpp
  src/stm32_sim.cpp
)
target_include_directories(step8 PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/include/CSerialPort/include
)
target_link_libraries(step8 PRIVATE libcserialport Threads::Threads)

# CTest：--self-test 会跑协议单元测试 + PTY 虚拟串口通信。
enable_testing()
add_test(NAME step8_selftest COMMAND step8 --self-test)
