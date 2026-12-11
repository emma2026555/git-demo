cmake_minimum_required(VERSION 3.20)
project(rvc_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 协议层：不依赖 Qt，可被单测与命令行工具独立编译
add_library(rvc_referee STATIC src/referee/protocol.cpp)
target_include_directories(rvc_referee PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(rvc_test_protocol tests/test_protocol.cpp)
target_link_libraries(rvc_test_protocol PRIVATE rvc_referee)

# Mock 数据源（纯 C++）：无硬件也能联调
add_executable(rvc_mock_server ${CMAKE_CURRENT_SOURCE_DIR}/../tools/mock_referee_server.cpp)
target_link_libraries(rvc_mock_server PRIVATE rvc_referee)
if(WIN32)
  target_link_libraries(rvc_mock_server PRIVATE ws2_32)
endif()

if(MSVC)
  target_compile_options(rvc_referee PRIVATE /W4 /WX)
  target_compile_options(rvc_test_protocol PRIVATE /W4)
else()
  target_compile_options(rvc_referee PRIVATE -Wall -Wextra -Wpedantic -Werror)
  target_compile_options(rvc_test_protocol PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME referee_protocol COMMAND rvc_test_protocol)
add_test(NAME mock_selftest COMMAND rvc_mock_server --selftest)

# Qt6/QML 客户端外壳与视频、视觉模块在 W04 起接入（见 docs/方案文档.md 第 6 节）
