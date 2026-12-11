// 裁判系统串口/赛事引擎协议：帧结构与流式解析
// 帧格式：0xA5 | data_length(2) | seq(1) | CRC8(1) | cmd_id(2) | data(n) | CRC16(2)，小端序
// 参数以官方《裁判系统串口协议附录》为准
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace rm::referee {

inline constexpr std::uint8_t kSof = 0xA5;
inline constexpr std::size_t kHeaderSize = 5;    // SOF + data_length + seq + CRC8
inline constexpr std::size_t kTailSize = 2;      // CRC16
inline constexpr std::size_t kCmdIdSize = 2;
inline constexpr std::size_t kMaxDataLength = 300;

// CRC8：多项式 0x31（反射 0x8C），初值 0xFF
std::uint8_t Crc8(const std::uint8_t* data, std::size_t len);
// CRC16：多项式 0x8005（反射 0xA001），初值 0xFFFF
std::uint16_t Crc16(const std::uint8_t* data, std::size_t len);

enum class CmdId : std::uint16_t {
  kGameStatus = 0x0001,
  kGameResult = 0x0002,
  kRobotHp = 0x0003,
  kFieldEvent = 0x0101,
  kRobotPosition = 0x0104,
  kRobotBuff = 0x0105,
  kRobotStatus = 0x0201,
  kPowerHeat = 0x0202,
  kShootInfo = 0x0207,
  kBulletLeft = 0x0208,
  kRobotInteract = 0x0301,
  kClientCommand = 0x0303,
  kMapCommand = 0x0305,
  kRadarMark = 0x0307,
};

struct Frame {
  std::uint16_t cmd_id{0};
  std::uint8_t seq{0};
  std::vector<std::uint8_t> data;
};

// 流式解析器：可喂入任意长度的字节流，按帧输出
class FrameParser {
 public:
  void Feed(const std::uint8_t* data, std::size_t len);

  // 取下一帧：数据不足返回 nullopt；坏帧会被跳过并继续尝试
  std::optional<Frame> Next();

  std::uint64_t dropped_bytes() const { return dropped_bytes_; }
  std::uint32_t crc_errors() const { return crc_errors_; }
  std::size_t buffered() const { return buf_.size(); }

 private:
  void DropFront(std::size_t n);

  std::vector<std::uint8_t> buf_;
  std::uint64_t dropped_bytes_{0};
  std::uint32_t crc_errors_{0};
};

// 组帧（开发/测试/模拟器用）
std::vector<std::uint8_t> Encode(std::uint16_t cmd_id, std::uint8_t seq,
                                 const std::vector<std::uint8_t>& data);

}  // namespace rm::referee
