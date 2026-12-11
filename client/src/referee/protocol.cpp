#include "referee/protocol.hpp"

#include <algorithm>

namespace rm::referee {
namespace {

std::uint16_t ReadU16Le(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

void WriteU16Le(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

}  // namespace

std::uint8_t Crc8(const std::uint8_t* data, std::size_t len) {
  std::uint8_t crc = 0xFF;
  for (std::size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x01) ? static_cast<std::uint8_t>((crc >> 1) ^ 0x8C)
                         : static_cast<std::uint8_t>(crc >> 1);
    }
  }
  return crc;
}

std::uint16_t Crc16(const std::uint8_t* data, std::size_t len) {
  std::uint16_t crc = 0xFFFF;
  for (std::size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x0001) ? static_cast<std::uint16_t>((crc >> 1) ^ 0xA001)
                           : static_cast<std::uint16_t>(crc >> 1);
    }
  }
  return crc;
}

void FrameParser::DropFront(std::size_t n) {
  n = std::min(n, buf_.size());
  if (n == 0) return;
  buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(n));
  dropped_bytes_ += n;
}

void FrameParser::Feed(const std::uint8_t* data, std::size_t len) {
  if (data == nullptr || len == 0) return;
  buf_.insert(buf_.end(), data, data + len);
}

std::optional<Frame> FrameParser::Next() {
  while (buf_.size() >= kHeaderSize) {
    if (buf_[0] != kSof) {
      const auto it = std::find(buf_.begin() + 1, buf_.end(), kSof);
      DropFront(static_cast<std::size_t>(it - buf_.begin()));
      continue;
    }

    const std::uint16_t data_len = ReadU16Le(&buf_[1]);
    if (data_len > kMaxDataLength) {
      // 长度非法：不能按该长度等待，前移一字节重新同步
      DropFront(1);
      continue;
    }

    const std::size_t total = kHeaderSize + kCmdIdSize + data_len + kTailSize;
    if (buf_.size() < total) return std::nullopt;  // 半包，等更多数据

    if (Crc8(buf_.data(), 4) != buf_[4]) {
      ++crc_errors_;
      DropFront(1);
      continue;
    }

    const std::size_t crc16_len = kHeaderSize + kCmdIdSize + data_len;
    if (Crc16(buf_.data(), crc16_len) != ReadU16Le(&buf_[crc16_len])) {
      ++crc_errors_;
      DropFront(1);
      continue;
    }

    Frame frame;
    frame.seq = buf_[3];
    frame.cmd_id = ReadU16Le(&buf_[kHeaderSize]);
    frame.data.assign(buf_.begin() + static_cast<std::ptrdiff_t>(kHeaderSize + kCmdIdSize),
                      buf_.begin() + static_cast<std::ptrdiff_t>(crc16_len));
    DropFront(total);
    return frame;
  }
  return std::nullopt;
}

std::vector<std::uint8_t> Encode(std::uint16_t cmd_id, std::uint8_t seq,
                                 const std::vector<std::uint8_t>& data) {
  std::vector<std::uint8_t> out;
  out.reserve(kHeaderSize + kCmdIdSize + data.size() + kTailSize);
  out.push_back(kSof);
  WriteU16Le(out, static_cast<std::uint16_t>(data.size()));
  out.push_back(seq);
  out.push_back(Crc8(out.data(), out.size()));
  WriteU16Le(out, cmd_id);
  out.insert(out.end(), data.begin(), data.end());
  WriteU16Le(out, Crc16(out.data(), out.size()));
  return out;
}

}  // namespace rm::referee
