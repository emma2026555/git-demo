#!/usr/bin/env python3
"""裁判系统 / 赛事引擎 Mock 数据源。

用法：
    python tools/mock_referee_server.py --port 8888 --rate 10
    python tools/mock_referee_server.py --selftest
    python tools/mock_referee_server.py --dump

说明：字段布局仅用于本地联调，正式字段以官方协议手册为准。
"""

from __future__ import annotations

import argparse
import socket
import struct
import sys
import threading
import time

SOF = 0xA5
MAX_DATA_LEN = 300


def crc8(data: bytes) -> int:
    """多项式 0x31（反射 0x8C），初值 0xFF。"""
    crc = 0xFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = ((crc >> 1) ^ 0x8C) if (crc & 0x01) else (crc >> 1)
    return crc & 0xFF


def crc16(data: bytes) -> int:
    """多项式 0x8005（反射 0xA001），初值 0xFFFF。"""
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = ((crc >> 1) ^ 0xA001) if (crc & 0x01) else (crc >> 1)
    return crc & 0xFFFF


def encode(cmd_id: int, seq: int, payload: bytes) -> bytes:
    header = bytes([SOF]) + struct.pack("<H", len(payload)) + bytes([seq & 0xFF])
    header += bytes([crc8(header)])
    body = header + struct.pack("<H", cmd_id) + payload
    return body + struct.pack("<H", crc16(body))


class FrameParser:
    """与 C++ 端同构的流式解析实现，用于自检。"""

    def __init__(self) -> None:
        self.buf = bytearray()
        self.crc_errors = 0
        self.dropped = 0

    def feed(self, data: bytes) -> None:
        self.buf.extend(data)

    def next_frame(self):
        while len(self.buf) >= 5:
            if self.buf[0] != SOF:
                idx = self.buf.find(bytes([SOF]), 1)
                n = idx if idx != -1 else len(self.buf)
                del self.buf[:n]
                self.dropped += n
                continue

            data_len = struct.unpack_from("<H", self.buf, 1)[0]
            if data_len > MAX_DATA_LEN:
                del self.buf[:1]
                self.dropped += 1
                continue

            total = 5 + 2 + data_len + 2
            if len(self.buf) < total:
                return None

            if crc8(bytes(self.buf[:4])) != self.buf[4]:
                self.crc_errors += 1
                del self.buf[:1]
                self.dropped += 1
                continue

            crc16_len = 5 + 2 + data_len
            if crc16(bytes(self.buf[:crc16_len])) != struct.unpack_from("<H", self.buf, crc16_len)[0]:
                self.crc_errors += 1
                del self.buf[:1]
                self.dropped += 1
                continue

            cmd_id = struct.unpack_from("<H", self.buf, 5)[0]
            seq = self.buf[3]
            payload = bytes(self.buf[7:crc16_len])
            del self.buf[:total]
            return cmd_id, seq, payload
        return None


def game_status(seq: int) -> bytes:
    # stage: 1=准备 4=比赛中
    return encode(0x0001, seq, struct.pack("<BBHH", 0x01, 0x04, 300, 100))


def robot_hp(seq: int) -> bytes:
    # robot_id / hp / max_hp / reserved
    return encode(0x0003, seq, struct.pack("<HHHH", 1, 350, 500, 0))


def power_heat(seq: int) -> bytes:
    # chassis_power / buffer_energy / shooter_heat / heat_limit
    return encode(0x0202, seq, struct.pack("<HHHH", 60, 60, 40, 240))


def robot_status(seq: int) -> bytes:
    # robot_id / level / hp / heat / ammo（示例布局）
    return encode(0x0201, seq, struct.pack("<BBHHB", 1, 3, 350, 40, 120))


def selftest() -> int:
    payload = bytes(range(16))
    frames = [
        encode(0x0001, 1, game_status_bytes()),
        encode(0x0003, 2, robot_hp_bytes()),
        encode(0x0202, 3, power_heat_bytes()),
    ]
    parser = FrameParser()
    parser.feed(b"".join(frames))
    got = []
    while True:
        frame = parser.next_frame()
        if frame is None:
            break
        got.append(frame[0])
    expected = [0x0001, 0x0003, 0x0202]

    # 坏帧恢复
    bad = bytearray(encode(0x0201, 9, payload))
    bad[8] ^= 0x5A
    parser2 = FrameParser()
    parser2.feed(bytes(bad) + encode(0x0001, 10, game_status_bytes()))
    recovered = parser2.next_frame()
    recovered_id = recovered[0] if recovered else None

    ok = got == expected and recovered_id == 0x0001 and parser2.crc_errors >= 1
    print(f"selftest: parsed={got} recovered=0x{(recovered_id or 0):04X} "
          f"crc_errors={parser2.crc_errors} -> {'PASS' if ok else 'FAIL'}")
    return 0 if ok else 1


def game_status_bytes() -> bytes:
    return struct.pack("<BBHH", 0x01, 0x04, 300, 100)


def robot_hp_bytes() -> bytes:
    return struct.pack("<HHHH", 1, 350, 500, 0)


def power_heat_bytes() -> bytes:
    return struct.pack("<HHHH", 60, 60, 40, 240)


BUILDERS = (game_status, robot_hp, power_heat, robot_status)


def serve_client(conn: socket.socket, addr, rate_hz: float) -> None:
    print(f"[mock] client connected: {addr}")
    seq = 0
    interval = 1.0 / max(rate_hz, 0.1)
    try:
        while True:
            builder = BUILDERS[seq % len(BUILDERS)]
            conn.sendall(builder(seq & 0xFF))
            seq += 1
            time.sleep(interval)
    except (ConnectionResetError, OSError):
        print(f"[mock] client disconnected: {addr}")
    finally:
        conn.close()


def serve(port: int, rate_hz: float, host: str = "127.0.0.1") -> None:
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind((host, port))
    server.listen(4)
    print(f"[mock] listening on {host}:{port}, {rate_hz:.1f} Hz")
    try:
        while True:
            conn, addr = server.accept()
            threading.Thread(target=serve_client, args=(conn, addr, rate_hz), daemon=True).start()
    except KeyboardInterrupt:
        print("\n[mock] stopped")
    finally:
        server.close()


def dump() -> None:
    for builder in BUILDERS:
        data = builder(0)
        print(data.hex(" "))


def main() -> int:
    parser = argparse.ArgumentParser(description="RoboMaster 裁判系统 Mock 数据源")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8888)
    parser.add_argument("--rate", type=float, default=10.0, help="每秒帧组数")
    parser.add_argument("--selftest", action="store_true", help="只跑编解码自检")
    parser.add_argument("--dump", action="store_true", help="打印示例帧十六进制")
    args = parser.parse_args()

    if args.selftest:
        return selftest()
    if args.dump:
        dump()
        return 0
    serve(args.port, args.rate, args.host)
    return 0


if __name__ == "__main__":
    sys.exit(main())
