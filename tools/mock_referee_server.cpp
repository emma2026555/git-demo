// 裁判系统 / 赛事引擎 Mock 数据源（纯 C++17，Windows/Linux 通用）
//
// 用法：
//   rvc_mock_server --port 8888 --rate 10
//   rvc_mock_server --selftest
//   rvc_mock_server --dump
//
// 字段布局仅用于本地联调，正式字段以官方协议手册为准。
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "referee/protocol.hpp"

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601  // inet_pton 需要 Vista 及以上
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace {

using rm::referee::Encode;
using rm::referee::FrameParser;

void PutU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

// 比赛状态：stage / phase / 倒计时秒 / 剩余金币（示例）
std::vector<std::uint8_t> GameStatusPayload() {
  return {1, 4, 0x2C, 0x01, 0x64, 0x00};
}

// 机器人血量：robot_id / hp / max_hp / reserved
std::vector<std::uint8_t> RobotHpPayload() {
  std::vector<std::uint8_t> p;
  PutU16(p, 1);
  PutU16(p, 350);
  PutU16(p, 500);
  PutU16(p, 0);
  return p;
}

// 功率与热量：chassis_power / buffer_energy / shooter_heat / heat_limit
std::vector<std::uint8_t> PowerHeatPayload() {
  std::vector<std::uint8_t> p;
  PutU16(p, 60);
  PutU16(p, 60);
  PutU16(p, 40);
  PutU16(p, 240);
  return p;
}

// 机器人状态：robot_id / level / hp / heat / ammo（示例）
std::vector<std::uint8_t> RobotStatusPayload() {
  std::vector<std::uint8_t> p;
  p.push_back(1);
  p.push_back(3);
  PutU16(p, 350);
  PutU16(p, 40);
  p.push_back(120);
  return p;
}

std::vector<std::uint8_t> BuildFrame(int kind, int seq) {
  const auto s = static_cast<std::uint8_t>(seq & 0xFF);
  switch (kind % 4) {
    case 0: return Encode(0x0001, s, GameStatusPayload());
    case 1: return Encode(0x0003, s, RobotHpPayload());
    case 2: return Encode(0x0202, s, PowerHeatPayload());
    default: return Encode(0x0201, s, RobotStatusPayload());
  }
}

void PrintHex(const std::vector<std::uint8_t>& data) {
  for (std::uint8_t b : data) std::printf("%02x ", b);
  std::printf("\n");
}

// 编解码自检：与 C++ 协议层共享同一实现
int SelfTest() {
  std::vector<std::uint8_t> stream;
  for (int i = 0; i < 4; ++i) {
    const auto frame = BuildFrame(i, i);
    stream.insert(stream.end(), frame.begin(), frame.end());
  }

  FrameParser parser;
  parser.Feed(stream.data(), stream.size());
  std::vector<std::uint16_t> got;
  while (auto frame = parser.Next()) got.push_back(frame->cmd_id);

  const std::vector<std::uint16_t> expected{0x0001, 0x0003, 0x0202, 0x0201};
  bool ok = (got == expected);

  // 坏帧恢复
  auto bad = BuildFrame(3, 9);
  bad[8] ^= 0x5A;
  const auto good = BuildFrame(0, 10);
  std::vector<std::uint8_t> mixed = bad;
  mixed.insert(mixed.end(), good.begin(), good.end());

  FrameParser parser2;
  parser2.Feed(mixed.data(), mixed.size());
  std::uint16_t recovered = 0;
  for (int i = 0; i < 1000; ++i) {
    const auto frame = parser2.Next();
    if (frame) {
      recovered = frame->cmd_id;
      break;
    }
  }
  ok = ok && recovered == 0x0001 && parser2.crc_errors() >= 1;

  std::printf("selftest: parsed=%zu recovered=0x%04X crc_errors=%u -> %s\n", got.size(), recovered,
              parser2.crc_errors(), ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

void Dump() {
  for (int i = 0; i < 4; ++i) PrintHex(BuildFrame(i, i));
}

#ifdef _WIN32
void CloseSocket(SocketHandle s) { closesocket(s); }
#else
void CloseSocket(SocketHandle s) { close(s); }
#endif

int ServeClient(SocketHandle client, double rate_hz) {
  const auto interval = std::chrono::duration<double>(1.0 / (rate_hz > 0.1 ? rate_hz : 0.1));
  int seq = 0;
  std::printf("[mock] client connected\n");
  for (;;) {
    const auto frame = BuildFrame(seq, seq);
    const int sent = send(client, reinterpret_cast<const char*>(frame.data()),
                          static_cast<int>(frame.size()), 0);
    if (sent <= 0) break;
    ++seq;
    std::this_thread::sleep_for(interval);
  }
  std::printf("[mock] client disconnected\n");
  CloseSocket(client);
  return 0;
}

int Serve(const char* host, int port, double rate_hz) {
#ifdef _WIN32
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    std::fprintf(stderr, "WSAStartup failed\n");
    return 1;
  }
#endif
  const SocketHandle server = socket(AF_INET, SOCK_STREAM, 0);
  if (server == kInvalidSocket) {
    std::fprintf(stderr, "socket failed\n");
    return 1;
  }
  int reuse = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<unsigned short>(port));
  addr.sin_addr.s_addr = inet_addr(host);  // 仅支持 IPv4，开发期足够

  if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    std::fprintf(stderr, "bind %s:%d failed\n", host, port);
    CloseSocket(server);
    return 1;
  }
  if (listen(server, 4) != 0) {
    std::fprintf(stderr, "listen failed\n");
    CloseSocket(server);
    return 1;
  }
  std::printf("[mock] listening on %s:%d, %.1f Hz\n", host, port, rate_hz);

  for (;;) {
    SocketHandle client = accept(server, nullptr, nullptr);
    if (client == kInvalidSocket) continue;
    ServeClient(client, rate_hz);  // 单客户端串行服务，够开发期用
  }
}

void Usage() {
  std::printf(
      "用法: rvc_mock_server [--host 127.0.0.1] [--port 8888] [--rate 10] [--selftest] [--dump]\n");
}

}  // namespace

int main(int argc, char** argv) {
  const char* host = "127.0.0.1";
  int port = 8888;
  double rate = 10.0;

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--selftest") == 0) return SelfTest();
    if (std::strcmp(argv[i], "--dump") == 0) {
      Dump();
      return 0;
    }
    if (std::strcmp(argv[i], "--help") == 0) {
      Usage();
      return 0;
    }
    if (std::strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
      host = argv[++i];
    } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      port = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--rate") == 0 && i + 1 < argc) {
      rate = std::atof(argv[++i]);
    } else {
      Usage();
      return 1;
    }
  }
  return Serve(host, port, rate);
}
