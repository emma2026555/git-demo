// 协议层单元测试：零第三方依赖，可直接 g++ 编译
// 编译：g++ -std=c++17 -O2 -Isrc tests/test_protocol.cpp src/referee/protocol.cpp -o test_protocol
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>

#include "referee/protocol.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* expr, const char* file, int line) {
  ++g_checks;
  if (!ok) {
    ++g_failures;
    std::printf("  FAILED  %s:%d  %s\n", file, line, expr);
  }
}

#define CHECK(cond) Check((cond), #cond, __FILE__, __LINE__)

using rm::referee::CmdId;
using rm::referee::Crc16;
using rm::referee::Crc8;
using rm::referee::Encode;
using rm::referee::Frame;
using rm::referee::FrameParser;

// 从缓冲里找出下一个可解析帧（跳过坏帧）
std::optional<Frame> Drain(FrameParser& parser, int max_loops = 1000) {
  for (int i = 0; i < max_loops; ++i) {
    auto frame = parser.Next();
    if (frame.has_value()) return frame;
    if (parser.buffered() < rm::referee::kHeaderSize) return std::nullopt;
  }
  return std::nullopt;
}

void TestCrcInitialValues() {
  std::puts("[1] CRC 初值");
  CHECK(Crc8(nullptr, 0) == 0xFF);
  CHECK(Crc16(nullptr, 0) == 0xFFFF);
  const std::vector<std::uint8_t> zeros(4, 0x00);
  CHECK(Crc8(zeros.data(), zeros.size()) != 0xFF);
  CHECK(Crc16(zeros.data(), zeros.size()) != 0xFFFF);
}

void TestEncodeLayout() {
  std::puts("[2] 组帧长度与字段");
  const std::vector<std::uint8_t> payload{1, 2, 3, 4, 5, 6};
  const auto bytes = Encode(0x0003, 7, payload);
  CHECK(bytes.size() == 5 + 2 + payload.size() + 2);
  CHECK(bytes[0] == 0xA5);
  CHECK(bytes[1] == 6 && bytes[2] == 0);  // data_length = 6
  CHECK(bytes[3] == 7);                   // seq
  CHECK(bytes[5] == 0x03 && bytes[6] == 0x00);
}

void TestSingleFrame() {
  std::puts("[3] 整包解析");
  const std::vector<std::uint8_t> payload{1, 2, 3, 4, 5, 6};
  const auto bytes = Encode(0x0003, 7, payload);
  FrameParser parser;
  parser.Feed(bytes.data(), bytes.size());
  auto frame = parser.Next();
  CHECK(frame.has_value());
  if (frame) {
    CHECK(frame->cmd_id == 0x0003);
    CHECK(frame->seq == 7);
    CHECK(frame->data == payload);
  }
  CHECK(!parser.Next().has_value());
  CHECK(parser.crc_errors() == 0);
}

void TestByteByByte() {
  std::puts("[4] 逐字节喂入");
  const auto bytes = Encode(0x0201, 3, {0xDE, 0xAD, 0xBE, 0xEF});
  FrameParser parser;
  std::optional<Frame> last;
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    parser.Feed(&bytes[i], 1);
    auto frame = parser.Next();
    if (frame) last = frame;
    if (i + 1 < bytes.size()) CHECK(!last.has_value());
  }
  CHECK(last.has_value() && last->cmd_id == 0x0201 && last->data.size() == 4);
}

void TestTwoFramesInOneBuffer() {
  std::puts("[5] 粘包：两帧一次喂入");
  auto first = Encode(0x0001, 1, {0xAA});
  const auto second = Encode(0x0202, 2, {0x01, 0x02, 0x03});
  first.insert(first.end(), second.begin(), second.end());
  FrameParser parser;
  parser.Feed(first.data(), first.size());
  auto f1 = parser.Next();
  auto f2 = parser.Next();
  CHECK(f1.has_value() && f1->cmd_id == 0x0001 && f1->data.size() == 1);
  CHECK(f2.has_value() && f2->cmd_id == 0x0202 && f2->data.size() == 3);
  CHECK(!parser.Next().has_value());
}

void TestHalfFrame() {
  std::puts("[6] 半包：数据不足时不产出帧");
  const auto bytes = Encode(0x0104, 9, {0x11, 0x22, 0x33, 0x44, 0x55});
  FrameParser parser;
  parser.Feed(bytes.data(), 4);
  CHECK(!parser.Next().has_value());
  parser.Feed(bytes.data() + 4, bytes.size() - 4);
  CHECK(parser.Next().has_value());
}

void TestCorruptedPayloadAndRecovery() {
  std::puts("[7] 坏帧：CRC 失败后恢复");
  auto bad = Encode(0x0003, 1, {1, 2, 3, 4, 5, 6});
  bad[8] ^= 0x5A;  // 翻转 payload 中的一个字节
  const auto good = Encode(0x0201, 2, {0x7F});

  std::vector<std::uint8_t> stream = bad;
  stream.insert(stream.end(), good.begin(), good.end());

  FrameParser parser;
  parser.Feed(stream.data(), stream.size());
  auto frame = Drain(parser);
  CHECK(frame.has_value() && frame->cmd_id == 0x0201);
  CHECK(parser.crc_errors() >= 1);
  CHECK(parser.dropped_bytes() > 0);
}

void TestNoisePrefix() {
  std::puts("[8] 噪声前缀：自动重新同步");
  const auto good = Encode(0x0001, 5, {0x00, 0xA5, 0x00});
  std::vector<std::uint8_t> stream{0x00, 0x00, 0x12, 0xA5};
  stream.insert(stream.end(), good.begin(), good.end());

  FrameParser parser;
  parser.Feed(stream.data(), stream.size());
  auto frame = parser.Next();
  CHECK(frame.has_value() && frame->cmd_id == 0x0001 && frame->data.size() == 3);
  CHECK(parser.dropped_bytes() >= 4);
}

void TestOversizedLength() {
  std::puts("[9] 非法长度：不卡死且能恢复");
  std::vector<std::uint8_t> stream{0xA5, 0xFF, 0xFF, 0x00, 0x00};
  const auto good = Encode(0x0002, 1, {0x01});
  stream.insert(stream.end(), good.begin(), good.end());

  FrameParser parser;
  parser.Feed(stream.data(), stream.size());
  auto frame = parser.Next();
  CHECK(frame.has_value() && frame->cmd_id == 0x0002);
}

void TestEmptyPayload() {
  std::puts("[10] 空载荷帧");
  const auto bytes = Encode(0x0301, 0, {});
  CHECK(bytes.size() == 5 + 2 + 2);
  FrameParser parser;
  parser.Feed(bytes.data(), bytes.size());
  auto frame = parser.Next();
  CHECK(frame.has_value() && frame->cmd_id == 0x0301 && frame->data.empty());
}

void TestNoiseBetweenFrames() {
  std::puts("[11] 帧间噪声：两帧都能解析");
  const auto first = Encode(0x0207, 4, {0x10, 0x20});
  const auto second = Encode(0x0208, 5, {0x30});
  std::vector<std::uint8_t> stream = first;
  stream.insert(stream.end(), {0x00, 0xA5, 0x7F, 0xA5});
  stream.insert(stream.end(), second.begin(), second.end());

  FrameParser parser;
  parser.Feed(stream.data(), stream.size());
  auto f1 = Drain(parser);
  auto f2 = Drain(parser);
  CHECK(f1.has_value() && f1->cmd_id == 0x0207);
  CHECK(f2.has_value() && f2->cmd_id == 0x0208);
}

}  // namespace

int main() {
  std::puts("== 裁判系统协议解析测试 ==");
  TestCrcInitialValues();
  TestEncodeLayout();
  TestSingleFrame();
  TestByteByByte();
  TestTwoFramesInOneBuffer();
  TestHalfFrame();
  TestCorruptedPayloadAndRecovery();
  TestNoisePrefix();
  TestOversizedLength();
  TestEmptyPayload();
  TestNoiseBetweenFrames();

  std::printf("\n%d 项检查，%d 项失败\n", g_checks, g_failures);
  if (g_failures == 0) {
    std::puts("全部通过");
    return 0;
  }
  std::puts("存在失败项");
  return 1;
}
