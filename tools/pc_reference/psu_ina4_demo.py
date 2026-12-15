#!/usr/bin/env python3
"""Tham khao PC cho loai ban tin INA4 (mach 4 DCM + 4 INA, nhanh claude/ina4-variant). Xem docs/PSU_INA4_PROTOCOL.md.

  python psu_ina4_demo.py --selftest                      # doi chieu khung mau do firmware sinh, khong can phan cung
  python psu_ina4_demo.py --port COM5 --addr 1 mon        # hoi giam sat 02 12, in 4 kenh + trip
  python psu_ina4_demo.py --port COM5 --addr 1 on 1 2     # bat cum 1 va 2 (01 11), roi in trang thai
  python psu_ina4_demo.py --port COM5 --addr 1 off        # tat het
  python psu_ina4_demo.py --port COM5 --addr 1 clear      # ClearTrip
"""
import argparse
import sys
import time

CMD_CONTROL, CMD_MON_REQ, CMD_CFG_QUERY, CMD_CFG_WRITE = 0x0111, 0x0212, 0x0313, 0x0414
CMD_MONITOR, CMD_CFG_REPLY = 0x8112, 0x8213
LEN_MON = 310

VBUS_LSB = 195.3125e-6      # V / LSB cua gia tri 20 bit
CUR_LSB = 78.125e-6         # A / LSB (R_shunt 1 mOhm, ADCRANGE=1)
TEMP_LSB = 7.8125e-3        # degC / LSB
STATE = {0: "BOOT", 1: "OFF", 2: "ARMING", 3: "ON", 4: "TRIPPED"}
INA_BITS = ["TMPOL (qua nhiet INA)", "SHNTOL (qua dong)", "SHNTUL (dong duoi nguong)", "BUSOL (qua ap dau ra)", "BUSUL (sut ap dau ra)"]
SYS_BITS = ["cau hinh INA khong hop le", "khong doc duoc INA1", "khong doc duoc INA2", "khong doc duoc INA3",
            "khong doc duoc INA4", "mat lien lac I2C", "ALERT cat nhung khong ro nguyen nhan"]


def crc16(data: bytes, crc: int = 0xFFFF) -> int:
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def frame(cmd: int, addr: int, payload: bytes = b"", total: int = 13) -> bytes:
    body = bytes([addr]) + payload
    body = body.ljust(total - 8, b"\x00")            # 8 = AB CD + CMD(2) + CRC(2) + E1 E2
    f = bytes([0xAB, 0xCD, cmd >> 8, cmd & 0xFF]) + body
    c = crc16(body)
    return f + bytes([c >> 8, c & 0xFF, 0xE1, 0xE2])


def control_frame(addr: int, mask: int, clear: bool = False) -> bytes:
    return frame(CMD_CONTROL, addr, bytes([mask & 0x0F, 0x01 if clear else 0x00]))


def mon_req_frame(addr: int) -> bytes:
    return frame(CMD_MON_REQ, addr)


def s24(v: int) -> int:                  # thanh ghi 24 bit, du lieu 20 bit o bit 23..4, co dau
    v &= 0xFFFFFF
    if v & 0x800000:
        v -= 0x1000000
    return v >> 4


def parse_monitor(f: bytes):
    """Tra ve dict hoac None neu khung sai."""
    if len(f) != LEN_MON or f[:2] != b"\xAB\xCD" or f[2:4] != bytes([CMD_MONITOR >> 8, CMD_MONITOR & 0xFF]) or f[-2:] != b"\xE1\xE2":
        return None
    if crc16(f[4:306]) != (f[306] << 8 | f[307]):
        return None
    if f[78] != 0x02:
        return None                      # khong phai loai INA4
    ch = []
    for i in range(4):
        p = 5 + 9 * i
        vbus = (int.from_bytes(f[p:p + 3], "big") >> 4) * VBUS_LSB
        cur = s24(int.from_bytes(f[p + 3:p + 6], "big")) * CUR_LSB
        t = int.from_bytes(f[p + 7:p + 9], "big")
        t = (t - 0x10000 if t & 0x8000 else t) * TEMP_LSB
        ch.append({"vbus_V": vbus, "current_A": cur, "temp_C": t,
                   "fresh": bool(f[41] >> i & 1), "cfg_ok": bool(f[41] >> (4 + i) & 1),
                   "pwr_en": bool(f[42] >> i & 1), "state": STATE.get(f[43 + i], "?"),
                   "trip_count": f[47 + 2 * i] << 8 | f[48 + 2 * i],
                   "last_cause": None if f[55 + i] == 0xFF else f[55 + i]})
    return {"addr": f[4], "channels": ch, "trip_bytes": list(f[59:64]), "slot": chr(f[64]),
            "last_cmd": f[65], "last_result": f[66], "cmd_count": f[67] << 8 | f[68],
            "rx_badcrc": f[69] << 8 | f[70], "tx_skipped": f[71] << 8 | f[72],
            "uptime_s": int.from_bytes(f[73:77], "big"), "proto_rev": f[77], "type": f[78]}


def describe_cause(cid: int) -> str:
    byte, bit = divmod(cid, 8)
    if byte < 4:
        return f"INA{byte + 1}: {INA_BITS[bit] if bit < 5 else 'bit %d' % bit}"
    return f"he thong: {SYS_BITS[bit] if bit < len(SYS_BITS) else 'bit %d' % bit}"


def describe_trip_bytes(tb):
    out = []
    for byte, v in enumerate(tb):
        for bit in range(8):
            if v >> bit & 1:
                out.append(describe_cause(byte * 8 + bit))
    return out


def selftest() -> int:
    ok = True

    def chk(c, msg):
        nonlocal ok
        if not c:
            print("FAIL:", msg)
            ok = False

    chk(crc16(b"123456789") == 0x29B1, "crc16 vector chuan")
    chk(len(control_frame(1, 0x05)) == 13 and control_frame(1, 0x05)[2:4] == b"\x01\x11", "control 01 11")
    chk(mon_req_frame(1)[2:4] == b"\x02\x12" and len(mon_req_frame(1)) == 13, "mon req 02 12")
    # khung mau do firmware sinh (docs/PSU_FRAME_EXAMPLES.md): cum 2 TRIPPED do INA2 SHNTOL
    ex = bytes.fromhex(EXAMPLE_HEX)
    m = parse_monitor(ex)
    chk(m is not None, "parse khung mau (CRC + ma loai)")
    if m:
        c0, c1 = m["channels"][0], m["channels"][1]
        chk(c0["state"] == "ON" and c1["state"] == "TRIPPED", "state cum 1 ON, cum 2 TRIPPED")
        chk(abs(c0["vbus_V"] - 24.0) < 0.05, "VBUS INA1 ~ 24 V (%.3f)" % c0["vbus_V"])
        chk(abs(c0["current_A"] - 20.0) < 0.01, "CURRENT INA1 = 20 A (%.3f)" % c0["current_A"])
        chk(abs(c0["temp_C"] - 20.0) < 0.1, "DIETEMP INA1 = 20 C (%.3f)" % c0["temp_C"])
        chk(c1["trip_count"] == 1 and c1["last_cause"] == 9, "trip_count 1, nguyen nhan 9")
        chk(describe_cause(9) == "INA2: SHNTOL (qua dong)", "mo ta nguyen nhan 9")
        chk(describe_trip_bytes(m["trip_bytes"]) == ["INA2: SHNTOL (qua dong)"], "mo ta trip byte")
        chk(not m["channels"][2]["fresh"] and m["channels"][2]["vbus_V"] == 0, "INA3 khong tuoi -> 0")
    bad = bytearray(ex); bad[100] ^= 1
    chk(parse_monitor(bytes(bad)) is None, "sai CRC bi tu choi")
    print("selftest", "OK" if ok else "FAIL")
    return 0 if ok else 1


def exchange(ser, req: bytes, length: int, timeout=0.3, tries=3) -> bytes:
    for _ in range(tries):
        ser.reset_input_buffer()
        ser.write(req)
        end = time.time() + timeout
        buf = b""
        while len(buf) < length and time.time() < end:
            buf += ser.read(length - len(buf))
        if len(buf) == length:
            return buf
    raise TimeoutError("PSU khong tra loi")


def show(m):
    for i, c in enumerate(m["channels"]):
        print(f"cum {i + 1}: {c['state']:8s} EN={int(c['pwr_en'])} {c['vbus_V']:7.3f} V {c['current_A']:7.3f} A {c['temp_C']:6.1f} C "
              f"fresh={int(c['fresh'])} cfg_ok={int(c['cfg_ok'])} trip_count={c['trip_count']} cause="
              f"{describe_cause(c['last_cause']) if c['last_cause'] is not None else '-'}")
    for t in describe_trip_bytes(m["trip_bytes"]):
        print("  trip:", t)
    print(f"slot={m['slot']} lenh cuoi={m['last_cmd']:#04x} ket qua={m['last_result']} dem={m['cmd_count']} "
          f"badcrc={m['rx_badcrc']} tx_skipped={m['tx_skipped']} uptime={m['uptime_s']}s rev={m['proto_rev']}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--port")
    ap.add_argument("--addr", type=int, default=1)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("action", nargs="?", choices=["mon", "on", "off", "clear"])
    ap.add_argument("clusters", nargs="*", type=int)
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if not a.port or not a.action:
        ap.error("can --port va lenh (mon/on/off/clear) hoac --selftest")
    import serial  # pip install pyserial
    with serial.Serial(a.port, a.baud, timeout=0.05) as ser:
        if a.action in ("on", "off", "clear"):
            mask = sum(1 << (c - 1) for c in a.clusters) if a.action == "on" else 0
            ser.write(control_frame(a.addr, mask, a.action == "clear"))     # khong ACK
            time.sleep(0.1)
        m = parse_monitor(exchange(ser, mon_req_frame(a.addr), LEN_MON))
        if m is None:
            print("khung sai / khong phai loai INA4")
            return 1
        show(m)
    return 0


EXAMPLE_HEX = "ABCD8112011E00003E8000000A000000007D0000000A10000000000000000000000000000000000000F301030401010000000100000000FF09FFFF000200000041000000000000000000000078010200000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001573E1E2"

if __name__ == "__main__":
    sys.exit(main())
