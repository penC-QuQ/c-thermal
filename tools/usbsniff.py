#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""C-thermal USB 总线抓包与协议解码工具（基于 USBPcap + tshark）。

用途
----
在真实的 USB 总线上抓取固件与上位机的通信（不是 SDK 层的软件日志），
并按 src/usb_protocol.h 的 AA55 协议逐帧解码，便于排查：

  * 上位机发送的请求是否真的到了设备（端点、长度、字节序）
  * 设备回包的状态字、长度字段是否正确
  * 单次事务的往返耗时（尤其是 SCREEN_READ 分块的延迟）
  * 枚举阶段是否正常（描述符、接口、端点分配）

为什么需要提权
--------------
USBPcap 驱动只允许管理员打开控制设备；本机 UAC 策略为静默提权，
因此脚本会自动用 runas 重新拉起自己（无弹窗），子进程结束后回传输出。

依赖
----
  * USBPcap（默认 C:\\Program Files\\USBPcap\\USBPcapCMD.exe）
  * Wireshark/tshark（默认 C:\\Program Files\\Wireshark\\tshark.exe）

用法示例
--------
  # 抓一次 PING，抓完自动解码
  python tools\\usbsniff.py capture --run "python tools\\cthermal.py ping"

  # 抓截图分块传输（覆盖 0x05/0x85/0x86 三种包）
  python tools\\usbsniff.py capture --run "python tools\\cthermal.py screen --out tools\\snap.png"

  # 只抓 5 秒总线流量（不发命令）
  python tools\\usbsniff.py capture --seconds 5

  # 解析已有 pcap（可加 --hex 看原始字节）
  python tools\\usbsniff.py decode tools\\usb_cap_20261118_004012.pcap --hex

  # 列出各根集线器上挂了哪些设备
  python tools\\usbsniff.py hubs
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import unicodedata
from pathlib import Path
from typing import Any

# ---------------------------------------------------------------------------
# 常量
# ---------------------------------------------------------------------------

VID = 0xFFE7
PID = 0x0721

# 设备描述符里 idVendor/idProduct 的原始字节（小端），用于在裸 pcap 里快速识别设备
VIDPID_BYTES = bytes([VID & 0xFF, (VID >> 8) & 0xFF, PID & 0xFF, (PID >> 8) & 0xFF])

DEFAULT_USBCAPCMD = r"C:\Program Files\USBPcap\USBPcapCMD.exe"
DEFAULT_TSHARK = r"C:\Program Files\Wireshark\tshark.exe"

CREATE_NO_WINDOW = 0x08000000

# 端点（与 src/usb_protocol.c 一致）
EP_REQ = 0x05      # 上位机 -> 设备，请求
EP_RESP = 0x85     # 设备 -> 上位机，应答
EP_DATA = 0x86     # 设备 -> 上位机，截图分块数据

CMD_NAMES = {
    0x01: "PING",
    0x02: "KEY_SIM",
    0x03: "SETTINGS_GET",
    0x04: "SETTINGS_SET",
    0x05: "SCREEN_CHUNK",
}

PARAM_NAMES = {
    0: "show_max",
    1: "show_min",
    2: "show_center",
    3: "show_histogram",
    4: "style",
    5: "fps",
    6: "date",
    7: "time",
    8: "backlight",
    9: "emissivity",
    10: "reset",
    11: "language",
}

KEY_NAMES = {1: "left", 2: "right", 3: "enter/click", 4: "power/snap"}
STYLE_NAMES = {0: "iron", 1: "rainbow", 2: "white_hot", 3: "black_hot"}
LANG_NAMES = {0: "en", 1: "zh"}

TRANSFER_NAMES = {0: "ISO", 1: "INT", 2: "CTRL", 3: "BULK"}

# Mass Storage（设备上的 SD 卡接口）命令状态码
CSW_STATUS = {0: "PASS", 1: "FAILED", 2: "PHASE_ERROR"}


# ---------------------------------------------------------------------------
# 提权
# ---------------------------------------------------------------------------

def is_admin() -> bool:
    """当前进程是否具备管理员令牌。"""
    try:
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


def _ps_quote(text: str) -> str:
    """把字符串安全嵌入 PowerShell 单引号字面量。"""
    return text.replace("'", "''")


def relaunch_as_admin_wait(log_path: str) -> int | None:
    """用 runas 重新拉起本脚本并等待结束，返回子进程退出码；失败返回 None。

    走 PowerShell 的 Start-Process -Verb RunAs：实测在非交互沙箱里这是唯一
    稳定可用的提权通道（直接 ShellExecuteExW 会拿不到子进程输出）。
    """
    # -FilePath 已经指定了解释器，这里的命令行只包含脚本 + 参数
    inner = subprocess.list2cmdline(
        [os.path.abspath(__file__)] + sys.argv[1:] + ["--_elevated-log", log_path]
    )
    script = (
        "$ErrorActionPreference = 'Stop'\n"
        f"$p = Start-Process -FilePath '{_ps_quote(sys.executable)}' "
        f"-ArgumentList '{_ps_quote(inner)}' "
        f"-WorkingDirectory '{_ps_quote(os.getcwd())}' "
        "-Verb RunAs -Wait -PassThru -WindowStyle Hidden\n"
        "exit $p.ExitCode\n"
    )

    fd, ps_path = tempfile.mkstemp(prefix="usbsniff_", suffix=".ps1")
    os.close(fd)
    try:
        Path(ps_path).write_text(script, encoding="utf-8-sig")
        proc = subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ps_path],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            creationflags=CREATE_NO_WINDOW,
        )
    finally:
        Path(ps_path).unlink(missing_ok=True)

    if proc.returncode != 0 and not Path(log_path).is_file():
        err = (proc.stderr or proc.stdout or "").strip()
        print(f"[错误] 提权失败（rc={proc.returncode}）：{err[:300]}")
        return None
    if os.environ.get("USB_SNIFF_KEEP_LOG"):
        print(f"[调试] ps1：{script}")
        print(f"[调试] powershell rc={proc.returncode} stdout={proc.stdout.strip()[:300]} stderr={proc.stderr.strip()[:300]}")
    return proc.returncode


# ---------------------------------------------------------------------------
# 外部工具定位
# ---------------------------------------------------------------------------

def find_tool(env_name: str, default_path: str, exe_name: str) -> str | None:
    """按 环境变量 -> 默认路径 -> PATH 的顺序查找外部工具。"""
    override = os.environ.get(env_name)
    if override and Path(override).is_file():
        return override
    if Path(default_path).is_file():
        return default_path
    from shutil import which

    return which(exe_name)


# ---------------------------------------------------------------------------
# USBPcap 控制
# ---------------------------------------------------------------------------

class CaptureError(RuntimeError):
    pass


def _start_capture(
    capture_exe: str,
    hub: int,
    out_path: Path,
    snaplen: int,
    device_addr: int | None,
) -> subprocess.Popen:
    """启动一个 USBPcapCMD 抓包进程（无控制台窗口）。"""
    args = [
        capture_exe,
        "-d", f"\\\\.\\USBPcap{hub}",
        "-s", str(snaplen),
        "-b", "67108864",
        "-o", str(out_path),
        "--inject-descriptors",
    ]
    if device_addr is not None:
        args += ["--devices", str(device_addr)]
    else:
        args += ["-A"]

    out_path.unlink(missing_ok=True)
    proc = subprocess.Popen(
        args,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        creationflags=CREATE_NO_WINDOW,
    )
    # 等驱动就绪：USBPcapCMD 打开控制设备需要一点时间
    deadline = time.time() + 3.0
    while time.time() < deadline:
        if proc.poll() is not None:
            raise CaptureError(
                f"USBPcapCMD 退出（码 {proc.returncode}），无法在 USBPcap{hub} 上抓包。"
            )
        if out_path.exists() and out_path.stat().st_size > 0:
            return proc
        time.sleep(0.05)
    proc.kill()
    raise CaptureError(f"USBPcapCMD 在 USBPcap{hub} 上 3 秒内没有开始写入数据。")


def _stop_capture(proc: subprocess.Popen) -> None:
    """结束抓包进程；先温和 terminate，失败再 taskkill。"""
    if proc.poll() is not None:
        return
    proc.terminate()
    try:
        proc.wait(timeout=3)
        return
    except subprocess.TimeoutExpired:
        pass
    subprocess.run(
        ["taskkill", "/F", "/PID", str(proc.pid)],
        capture_output=True,
        creationflags=CREATE_NO_WINDOW,
    )
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        pass


def probe_hubs(capture_exe: str, max_hub: int, probe_secs: float, workdir: Path) -> dict[int, list[str]]:
    """逐个根集线器短抓，返回 {集线器号: [VID 列表]}，用于定位设备所在总线。"""
    result: dict[int, list[str]] = {}
    for hub in range(1, max_hub + 1):
        probe = workdir / f"probe_hub{hub}.pcap"
        try:
            proc = _start_capture(capture_exe, hub, probe, 64, None)
        except CaptureError:
            continue
        time.sleep(probe_secs)
        _stop_capture(proc)
        time.sleep(0.15)
        if not probe.exists():
            continue
        vids = _scan_vids(probe)
        if vids:
            result[hub] = vids
        probe.unlink(missing_ok=True)
    return result


def _scan_vids(pcap: Path) -> list[str]:
    """在裸 pcap 里扫描设备描述符中的 idVendor（不依赖 tshark）。"""
    try:
        raw = pcap.read_bytes()
    except OSError:
        return []
    vids: list[str] = []
    # 设备描述符固定布局：bLength(0) bDescriptorType(1) bcdUSB(2..3) ... idVendor(8..9) idProduct(10..11)
    for i in range(len(raw) - 12):
        if raw[i] == 0x12 and raw[i + 1] == 0x01:  # 18 字节设备描述符
            vid = raw[i + 8] | (raw[i + 9] << 8)
            if 0 < vid <= 0xFFFF:
                text = f"0x{vid:04X}"
                if text not in vids:
                    vids.append(text)
    return vids


def find_device_hub(capture_exe: str, max_hub: int, workdir: Path) -> int | None:
    """找到挂着 C-thermal（VID:PID 匹配）的根集线器号。"""
    for hub in range(1, max_hub + 1):
        probe = workdir / f"find_hub{hub}.pcap"
        try:
            proc = _start_capture(capture_exe, hub, probe, 256, None)
        except CaptureError:
            continue
        time.sleep(1.2)
        _stop_capture(proc)
        time.sleep(0.15)
        hit = probe.exists() and VIDPID_BYTES in probe.read_bytes()
        probe.unlink(missing_ok=True)
        if hit:
            return hub
    return None


# ---------------------------------------------------------------------------
# tshark 解析
# ---------------------------------------------------------------------------

TSHARK_FIELDS = [
    "frame.number",
    "frame.time_relative",
    "usb.device_address",
    "usb.endpoint_address",
    "usb.transfer_type",
    "usb.data_len",
    "usb.capdata",
    "usb.idVendor",
    "usb.idProduct",
    # Mass Storage：USBPcap 的 bulk 帧没有 usb.capdata，靠 usbms 解析器还原
    "usbms.dCBWSignature",
    "usbms.dCBWTag",
    "usbms.dCBWDataTransferLength",
    "usbms.dCBWFlags",
    "usbms.dCBWLUN",
    "usbms.dCSWSignature",
    "usbms.dCSWDataResidue",
    "usbms.dCSWStatus",
    "_ws.col.Info",
]


def read_frames(tshark: str | None, pcap: Path) -> list[dict[str, str]]:
    """用 tshark 把 pcap 摊平成字段字典列表。"""
    if not tshark:
        raise CaptureError("找不到 tshark.exe，无法解析 pcap；请安装 Wireshark 或设置环境变量 USB_SNIFF_TSHARK。")
    cmd = [tshark, "-r", str(pcap), "-T", "fields", "-E", "separator=\t", "-E", "occurrence=f"]
    for field in TSHARK_FIELDS:
        cmd += ["-e", field]
    proc = subprocess.run(
        cmd, capture_output=True, text=True, encoding="utf-8", errors="replace",
        creationflags=CREATE_NO_WINDOW,
    )
    if proc.returncode != 0 and not proc.stdout:
        raise CaptureError(f"tshark 解析失败：{proc.stderr.strip()[:400]}")

    frames: list[dict[str, str]] = []
    for line in proc.stdout.splitlines():
        parts = line.split("\t")
        parts += [""] * (len(TSHARK_FIELDS) - len(parts))
        frames.append(dict(zip(TSHARK_FIELDS, parts)))
    return frames


def _parse_endpoint(text: str) -> int:
    text = (text or "").strip().lower()
    if text.startswith("0x"):
        try:
            return int(text, 16)
        except ValueError:
            return -1
    try:
        return int(text)
    except ValueError:
        return -1


def _hex_bytes(text: str) -> bytes:
    """把 tshark 的 'aa:55:01:00' 变成 bytes。"""
    cleaned = (text or "").replace(":", "").replace(" ", "").replace("-", "")
    if len(cleaned) % 2 or not cleaned:
        return b""
    try:
        return bytes.fromhex(cleaned)
    except ValueError:
        return b""


# ---------------------------------------------------------------------------
# 协议解码
# ---------------------------------------------------------------------------

def _u16(data: bytes, off: int) -> int:
    return data[off] | (data[off + 1] << 8)


def _u32(data: bytes, off: int) -> int:
    return data[off] | (data[off + 1] << 8) | (data[off + 2] << 16) | (data[off + 3] << 24)


def _f32(data: bytes, off: int) -> float:
    return struct.unpack("<f", data[off:off + 4])[0]


def decode_request(data: bytes) -> dict[str, Any]:
    """解码 0x05 端点上的请求帧。"""
    info: dict[str, Any] = {"cmd": data[2], "name": CMD_NAMES.get(data[2], f"0x{data[2]:02X}"), "raw": data}
    cmd = data[2]
    if cmd == 0x02 and len(data) >= 8:
        key = data[4]
        info.update(
            key_id=key,
            key_name=KEY_NAMES.get(key, f"0x{key:02X}"),
            count=data[5],
            hold_ms=_u16(data, 6),
        )
    elif cmd == 0x04 and len(data) >= 12:
        param = data[4]
        value = _u32(data, 8)
        info.update(param_id=param, param=PARAM_NAMES.get(param, f"0x{param:02X}"), value=value)
        if param in (4,):
            info["value_text"] = STYLE_NAMES.get(value, str(value))
        elif param == 5:
            info["value_text"] = f"档位 {value}"
        elif param == 6:
            info["value_text"] = f"20{value & 0xFF:02d}-{(value >> 8) & 0xFF:02d}-{(value >> 16) & 0xFF:02d}"
        elif param == 7:
            info["value_text"] = f"{(value >> 8) & 0xFF:02d}:{value & 0xFF:02d}"
        elif param == 9:
            info["value_text"] = f"{_f32(data, 8):.3f}"
        elif param == 11:
            info["value_text"] = LANG_NAMES.get(value, str(value))
    elif cmd == 0x05 and len(data) >= 12:
        info.update(offset=_u32(data, 4), length=_u32(data, 8))
    return info


def decode_response(data: bytes) -> dict[str, Any]:
    """解码 0x85 端点上的应答帧。"""
    cmd = data[2]
    info: dict[str, Any] = {
        "cmd": cmd,
        "name": CMD_NAMES.get(cmd, f"0x{cmd:02X}"),
        "status": data[3] if len(data) > 3 else None,
        "raw": data,
    }
    if cmd == 0x01 and len(data) >= 11:
        info.update(
            width=_u16(data, 4),
            height=_u16(data, 6),
            pixel_format=data[8],
            version=f"{data[9]}.{data[10]}",
        )
    elif cmd == 0x03 and len(data) >= 44:
        info["settings"] = {
            "show_max": _u32(data, 4),
            "show_min": _u32(data, 8),
            "show_center": _u32(data, 12),
            "show_histogram": _u32(data, 16),
            "style": _u32(data, 20),
            "style_name": STYLE_NAMES.get(_u32(data, 20), "?"),
            "fps_index": _u32(data, 24),
            "rtc": {
                "year": 2000 + data[28], "month": data[29], "day": data[30],
                "hour": data[31], "minute": data[32], "second": data[33],
            },
            "backlight": _u16(data, 34),
            "emissivity": round(_f32(data, 36), 4),
            "language": _u32(data, 40),
            "language_name": LANG_NAMES.get(_u32(data, 40), "?"),
        }
    elif cmd == 0x05 and len(data) >= 8:
        info["length"] = _u32(data, 4)
    return info


def summarize_request(info: dict[str, Any]) -> str:
    """把请求字典格式化成一行可读文本。"""
    name = info["name"]
    if name == "PING":
        return name
    if name == "KEY_SIM":
        return f"{name} key={info.get('key_name')} count={info.get('count')} hold={info.get('hold_ms')}ms"
    if name == "SETTINGS_GET":
        return name
    if name == "SETTINGS_SET":
        extra = info.get("value_text")
        tail = f" ({extra})" if extra else ""
        return f"{name} {info.get('param')}={info.get('value')}{tail}"
    if name == "SCREEN_CHUNK":
        return f"{name} off={info.get('offset')} len={info.get('length')}"
    return f"{name} {info['raw'].hex(' ')}"


def summarize_response(info: dict[str, Any]) -> str:
    """把应答字典格式化成一行可读文本。"""
    name = info["name"]
    status = info.get("status")
    flag = "" if status == 0 else f" ❌status={status}"
    if name == "PING":
        return f"status={status} {info.get('width')}x{info.get('height')} fmt={info.get('pixel_format')} v{info.get('version')}"
    if name == "SETTINGS_GET" and "settings" in info:
        s = info["settings"]
        rtc = s["rtc"]
        return (
            f"status={status} fps_idx={s['fps_index']} style={s['style_name']} "
            f"bl={s['backlight']} lang={s['language_name']} "
            f"rtc={rtc['year']}-{rtc['month']:02d}-{rtc['day']:02d} {rtc['hour']:02d}:{rtc['minute']:02d}:{rtc['second']:02d}"
        ) + flag
    if name == "SCREEN_CHUNK":
        return f"status={status} len={info.get('length')}{flag}"
    return f"status={status}{flag}"


def build_transactions(frames: list[dict[str, str]], addrs: set[int] | None,
                       include_msc: bool = False) -> list[dict[str, Any]]:
    """把帧序列拼成事务列表（AA55 请求->应答，MSC 为 CBW->CSW）。"""
    txs: list[dict[str, Any]] = []
    pending_req: dict[int, dict[str, Any]] = {}
    pending_cbw: dict[int, dict[str, Any]] = {}
    last_screen_tx: dict[str, Any] | None = None

    for frame in frames:
        if addrs:
            try:
                if int(frame["usb.device_address"] or -1) not in addrs:
                    continue
            except ValueError:
                continue
        endpoint = _parse_endpoint(frame["usb.endpoint_address"])
        data = _hex_bytes(frame["usb.capdata"])
        try:
            t_ms = float(frame["frame.time_relative"] or 0) * 1000.0
        except ValueError:
            t_ms = 0.0

        # MSC 的 CBW/CSW 由 tshark 的 usbms 解析器给出（USBPcap 的 bulk 帧没有 capdata）
        if include_msc and frame.get("usbms.dCBWSignature"):
            try:
                tag = int(frame["usbms.dCBWTag"] or "0", 0)
            except ValueError:
                tag = 0
            info = (frame.get("_ws.col.Info") or "").strip()
            name = info.replace("SCSI ", "")
            name = name.split(" LUN:")[0].strip() or "UNKNOWN"
            tx = {
                "t_ms": t_ms, "kind": "msc", "endpoint": endpoint, "tag": tag,
                "name": name,
                "dlen": int(frame["usbms.dCBWDataTransferLength"] or 0),
                "flags": int(frame["usbms.dCBWFlags"] or "0", 0),
                "lun": int(frame["usbms.dCBWLUN"] or "0", 0),
                "csw": None,
            }
            txs.append(tx)
            pending_cbw[tag] = tx
            continue
        if include_msc and frame.get("usbms.dCSWSignature"):
            try:
                tag = int(frame["usbms.dCBWTag"] or "0", 0)
                residue = int(frame["usbms.dCSWDataResidue"] or 0)
                status = int(frame["usbms.dCSWStatus"] or "0", 0)
            except ValueError:
                tag, residue, status = 0, 0, 0
            tx = pending_cbw.pop(tag, None)
            if tx is not None:
                tx["csw"] = {"residue": residue, "status": status}
                tx["latency_ms"] = t_ms - tx["t_ms"]
            else:
                txs.append({"t_ms": t_ms, "kind": "msc_csw", "endpoint": endpoint,
                            "tag": tag, "residue": residue, "status": status})
            continue

        if not data:
            continue

        if endpoint == EP_REQ:
            if len(data) < 4 or data[0] != 0xAA or data[1] != 0x55:
                txs.append({"t_ms": t_ms, "kind": "request", "endpoint": endpoint,
                            "decoded": {"name": "RAW", "raw": data}})
                continue
            req = decode_request(data)
            tx = {"t_ms": t_ms, "kind": "request", "endpoint": endpoint, "req": req, "resp": None}
            txs.append(tx)
            pending_req[req["cmd"]] = tx
            last_screen_tx = tx if req["cmd"] == 0x05 else last_screen_tx
        elif endpoint == EP_RESP:
            if len(data) < 4 or data[0] != 0xAA or data[1] != 0x55:
                txs.append({"t_ms": t_ms, "kind": "response", "endpoint": endpoint,
                            "decoded": {"name": "RAW", "raw": data}})
                continue
            resp = decode_response(data)
            tx = pending_req.pop(resp["cmd"], None)
            if tx is not None:
                tx["resp"] = resp
                tx["latency_ms"] = t_ms - tx["t_ms"]
                if resp["cmd"] == 0x05:
                    tx["expect_bytes"] = resp.get("length")
            else:
                txs.append({"t_ms": t_ms, "kind": "response", "endpoint": endpoint,
                            "resp": resp, "latency_ms": None})
        elif endpoint == EP_DATA:
            # 大块传输以 URB 声明长度为准：pcap 可能因 snaplen 截断载荷
            try:
                size = int(frame["usb.data_len"] or len(data))
            except (TypeError, ValueError):
                size = len(data)
            truncated = len(data) < size
            if last_screen_tx is not None and "data_bytes" not in last_screen_tx:
                last_screen_tx["data_bytes"] = size
                last_screen_tx["data_truncated"] = truncated
                last_screen_tx["data_t_ms"] = t_ms
            else:
                txs.append({"t_ms": t_ms, "kind": "data", "endpoint": endpoint,
                            "size": size, "truncated": truncated})
    return txs


# ---------------------------------------------------------------------------
# 输出格式化
# ---------------------------------------------------------------------------

def dwidth(text: str) -> int:
    """按终端显示宽度计算字符串宽度（中文算 2 列）。"""
    return sum(2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1 for ch in text)


def pad(text: str, width: int) -> str:
    return text + " " * max(0, width - dwidth(text))


def _jsonable(value: Any) -> Any:
    """把 bytes 等不可序列化对象转成 JSON 友好的形式。"""
    if isinstance(value, bytes):
        return value.hex(" ")
    if isinstance(value, dict):
        return {str(k): _jsonable(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [_jsonable(v) for v in value]
    return value


class Report:
    """抓包结果的结构化输出（文本 / JSON 双通道）。"""

    def __init__(self) -> None:
        self.txs: list[dict[str, Any]] = []
        self.meta: dict[str, Any] = {}
        self.warnings: list[str] = []

    def to_json(self) -> dict[str, Any]:
        return _jsonable({"meta": self.meta, "warnings": self.warnings, "transactions": self.txs})

    def render(self, hexdump: bool = False) -> str:
        lines: list[str] = []
        meta = self.meta
        lines.append("=" * 78)
        lines.append(f"[抓包] {meta.get('pcap')}")
        if meta.get("duration_s") is not None:
            lines.append(
                f"[概况] 时长 {meta.get('duration_s'):.2f}s | 帧数 {meta.get('frames')} | "
                f"文件 {meta.get('size_mb', 0):.2f} MB"
            )
        hub_text = f"USBPcap{meta.get('hub')}" if meta.get("hub") else "自动识别"
        lines.append(
            f"[拓扑] 根集线器 {hub_text} | 设备地址 {meta.get('addr')} | "
            f"VID_FFE7 PID_0721"
        )
        lines.append(f"[命令] {meta.get('command') or '(无，纯时间抓包)'}")
        lines.append("-" * 78)
        lines.append(
            pad("  时间(ms)", 12) + pad("方向", 6) + pad("EP", 7) + pad("事务", 34) + pad("结果", 32) + "用时"
        )

        paired = 0
        anomalies = 0
        for tx in self.txs:
            if tx["kind"] == "request":
                req = tx["req"]
                resp = tx.get("resp")
                detail = summarize_request(req)
                if resp is None:
                    result = "（无应答）"
                    latency = ""
                    anomalies += 1
                else:
                    paired += 1
                    result = summarize_response(resp)
                    latency = f"+{tx['latency_ms']:.2f}ms"
                    if resp.get("status") not in (0, None):
                        anomalies += 1
                    expect = tx.get("expect_bytes")
                    got = tx.get("data_bytes")
                    if expect is not None and got is not None and expect != got:
                        result += f" 数据长度 {got}/{expect} ❌"
                        anomalies += 1
                lines.append(
                    pad(f"{tx['t_ms']:9.2f}", 12) + pad("OUT", 6) + pad("0x05", 7)
                    + pad(detail, 34) + pad(result, 32) + latency
                )
                if tx.get("data_bytes") is not None:
                    note = "（pcap 截断）" if tx.get("data_truncated") else ""
                    lines.append(
                        pad("", 12) + pad("IN", 6) + pad("0x86", 7)
                        + pad(f"屏幕数据块", 34) + pad(f"{tx['data_bytes']} 字节{note}", 32)
                        + f"+{tx['data_t_ms'] - tx['t_ms']:.2f}ms"
                    )
                if hexdump and req.get("raw"):
                    lines.append(" " * 12 + "  req: " + req["raw"].hex(" "))
                    if resp and resp.get("raw"):
                        lines.append(" " * 12 + "  rsp: " + resp["raw"].hex(" "))
            elif tx["kind"] == "response":
                resp = tx["resp"]
                lines.append(
                    pad(f"{tx['t_ms']:9.2f}", 12) + pad("IN", 6) + pad(f"0x{tx['endpoint']:02X}", 7)
                    + pad(summarize_response(resp), 34) + pad("（无对应请求）", 32)
                )
            elif tx["kind"] == "data":
                note = "（pcap 截断）" if tx.get("truncated") else ""
                lines.append(
                    pad(f"{tx['t_ms']:9.2f}", 12) + pad("IN", 6) + pad(f"0x{tx['endpoint']:02X}", 7)
                    + pad("孤立数据块", 34) + pad(f"{tx['size']} 字节{note}", 32)
                )
            elif tx["kind"] == "msc":
                csw = tx.get("csw")
                direction = "IN" if tx.get("flags", 0) & 0x80 else "OUT"
                detail = f"MSC {tx['name']}"
                if tx.get("dlen"):
                    detail += f" {direction} {tx['dlen']}B"
                if csw is None:
                    result = "（无 CSW）"
                    latency = ""
                    anomalies += 1
                else:
                    paired += 1
                    status_name = CSW_STATUS.get(csw["status"], f"0x{csw['status']:02X}")
                    result = f"{status_name} residue={csw['residue']}"
                    latency = f"+{tx['latency_ms']:.2f}ms"
                    if csw["status"] != 0:
                        anomalies += 1
                lines.append(
                    pad(f"{tx['t_ms']:9.2f}", 12) + pad("OUT", 6) + pad("0x04", 7)
                    + pad(detail, 34) + pad(result, 32) + latency
                )
                if hexdump:
                    lines.append(" " * 12 + f"  tag: 0x{tx['tag']:08x} lun={tx['lun']} flags=0x{tx['flags']:02x}")

        lines.append("-" * 78)
        counts: dict[str, int] = {}
        for tx in self.txs:
            if tx["kind"] == "request":
                counts[tx["req"]["name"]] = counts.get(tx["req"]["name"], 0) + 1
            elif tx["kind"] == "msc":
                counts[f"MSC:{tx['name']}"] = counts.get(f"MSC:{tx['name']}", 0) + 1
        summary = "  ".join(f"{name}x{count}" for name, count in counts.items()) or "无请求"
        lines.append(f"[统计] {summary} | 已配对 {paired} 组 | 异常 {anomalies} 处")
        if self.warnings:
            for warning in self.warnings:
                lines.append(f"[警告] {warning}")
        lines.append("=" * 78)
        return "\n".join(lines)


# ---------------------------------------------------------------------------
# 子命令实现
# ---------------------------------------------------------------------------

def cmd_hubs(args: argparse.Namespace) -> int:
    capture_exe = find_tool("USB_SNIFF_USBCAPCMD", DEFAULT_USBCAPCMD, "USBPcapCMD.exe")
    if not capture_exe:
        print("[错误] 未找到 USBPcapCMD.exe，请安装 USBPcap。")
        return 1

    with tempfile.TemporaryDirectory(prefix="usbsniff_") as tmp:
        workdir = Path(tmp)
        print(f"[探测] 扫描 USBPcap1..{args.max_hub}，每个约 1.2s ...")
        hubs = probe_hubs(capture_exe, args.max_hub, 1.2, workdir)

    if args.json:
        print(json.dumps(hubs, ensure_ascii=False, indent=2))
        return 0

    if not hubs:
        print("[结果] 没有探测到任何根集线器上的设备。")
        return 1
    for hub, vids in sorted(hubs.items()):
        mark = "  <- C-thermal" if f"0x{VID:04X}" in [v.upper() for v in vids] else ""
        print(f"  USBPcap{hub}: {', '.join(vids)}{mark}")
    return 0


def cmd_decode(args: argparse.Namespace) -> int:
    pcap = Path(args.pcap).expanduser().resolve()
    if not pcap.is_file():
        print(f"[错误] 找不到抓包文件：{pcap}")
        return 1
    tshark = find_tool("USB_SNIFF_TSHARK", DEFAULT_TSHARK, "tshark")
    return _report(pcap, tshark, address=args.addr or None, hexdump=args.hex, as_json=args.json,
                   include_msc=args.msc,
                   meta_extra={"hub": args.hub or None, "command": None, "pcap": str(pcap)})


def _report(pcap: Path, tshark: str | None, address: int | None, hexdump: bool,
            as_json: bool, meta_extra: dict[str, Any], include_msc: bool = False) -> int:
    """读取 pcap -> 解码 -> 输出（capture 和 decode 共用）。"""
    frames = read_frames(tshark, pcap)

    # 自动识别 C-thermal 的 USB 地址：重枚举后地址会变，因此收集全部匹配地址
    addrs: set[int] = set()
    for frame in frames:
        if (frame.get("usb.idVendor") or "").lower() == f"0x{VID:04x}":
            try:
                addrs.add(int(frame["usb.device_address"]))
            except (TypeError, ValueError):
                pass
    if address is not None:
        addrs = {address}
    addr = sorted(addrs)[0] if addrs else None

    report = Report()
    report.txs = build_transactions(frames, addrs or None, include_msc=include_msc)
    report.meta = {
        "pcap": str(pcap),
        "frames": len(frames),
        "size_mb": round(pcap.stat().st_size / (1024 * 1024), 2),
        "addr": addr,
        "hub": meta_extra.get("hub"),
        "command": meta_extra.get("command"),
        "duration_s": meta_extra.get("duration_s"),
    }
    if addr is None:
        report.warnings.append("抓包中没有看到 VID_FFE7 的设备描述符，可能未注入描述符或设备不在该总线上。")
    if not report.txs:
        report.warnings.append("没有解析到 AA55 协议帧；确认抓包期间确实有 USB 命令在跑。")

    if as_json:
        print(json.dumps(report.to_json(), ensure_ascii=False, indent=2))
    else:
        print(report.render(hexdump=hexdump))
    return 0


def cmd_capture(args: argparse.Namespace) -> int:
    capture_exe = find_tool("USB_SNIFF_USBCAPCMD", DEFAULT_USBCAPCMD, "USBPcapCMD.exe")
    tshark = find_tool("USB_SNIFF_TSHARK", DEFAULT_TSHARK, "tshark")
    if not capture_exe:
        print("[错误] 未找到 USBPcapCMD.exe，请安装 USBPcap。")
        return 1
    if not args.run and not args.seconds:
        print("[错误] 需要 --run \"命令\" 或 --seconds N 二者之一。")
        return 1

    out = Path(args.out).expanduser() if args.out else (
        Path("tools") / f"usb_cap_{time.strftime('%Y%m%d_%H%M%S')}.pcap"
    )
    out = out.resolve()

    with tempfile.TemporaryDirectory(prefix="usbsniff_") as tmp:
        workdir = Path(tmp)
        hub = args.hub
        if hub <= 0:
            print("[探测] 定位 C-thermal 所在根集线器 ...")
            hub = find_device_hub(capture_exe, args.max_hub, workdir)
            if hub is None:
                print("[错误] 没有找到 VID_FFE7 设备。请确认设备已插好，或用 --hub N 手工指定。")
                return 1
        print(f"[探测] 设备在 USBPcap{hub}")

        print(f"[抓包] 开始 -> {out}")
        proc = _start_capture(capture_exe, hub, out, args.snaplen, args.addr or None)
        t_start = time.time()
        child_rc = None
        try:
            time.sleep(args.settle)
            if args.run:
                print(f"[执行] {args.run}")
                child = subprocess.run(
                    args.run, shell=True, capture_output=True, text=True,
                    encoding="utf-8", errors="replace", cwd=os.getcwd(),
                )
                child_rc = child.returncode
                if child.stdout.strip():
                    print(child.stdout.rstrip())
                if child.stderr.strip():
                    print("[stderr] " + child.stderr.strip())
            else:
                time.sleep(args.seconds)
            time.sleep(args.tail)
        finally:
            _stop_capture(proc)
        duration = time.time() - t_start
        time.sleep(0.2)

    if not out.is_file() or out.stat().st_size == 0:
        print("[错误] 抓包文件为空，未采集到数据。")
        return 1

    rc = _report(out, tshark, address=args.addr or None, hexdump=args.hex, as_json=args.json,
                 include_msc=args.msc,
                 meta_extra={"hub": hub, "command": args.run, "duration_s": duration})
    print(f"[文件] {out}")
    if child_rc not in (None, 0):
        print(f"[注意] 被测命令退出码 {child_rc}")
    return rc


# ---------------------------------------------------------------------------
# 入口
# ---------------------------------------------------------------------------

def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="usbsniff.py",
        description="C-thermal USB 总线抓包与 AA55 协议解码工具（USBPcap + tshark，自动提权）",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "示例:\n"
            "  python tools\\usbsniff.py capture --run \"python tools\\cthermal.py ping\"\n"
            "  python tools\\usbsniff.py capture --run \"python tools\\cthermal.py screen --out tools\\snap.png\"\n"
            "  python tools\\usbsniff.py capture --seconds 5\n"
            "  python tools\\usbsniff.py decode tools\\usb_cap_20261118_004012.pcap --hex\n"
            "  python tools\\usbsniff.py hubs\n"
        ),
    )
    sub = parser.add_subparsers(dest="command", required=True)

    def add_common(p: argparse.ArgumentParser) -> None:
        p.add_argument("--json", action="store_true", help="以 JSON 输出，便于程序处理")
        p.add_argument("--hex", action="store_true", help="额外打印请求/应答原始字节")
        p.add_argument("--addr", type=int, default=0, help="只显示指定 USB 设备地址（默认自动识别）")
        p.add_argument("--msc", action="store_true", help="同时解码 SD 卡的 Mass Storage 命令（CBW/CSW）")

    cap = sub.add_parser("capture", help="抓取总线流量并解码（可顺带执行一条命令）")
    cap.add_argument("--run", default="", help="抓包期间执行的命令，例如 \"python tools/cthermal.py ping\"")
    cap.add_argument("--seconds", type=float, default=0.0, help="不执行命令时的抓包时长（秒）")
    cap.add_argument("--out", default="", help="pcap 输出路径（默认 tools/usb_cap_<时间戳>.pcap）")
    cap.add_argument("--hub", type=int, default=0, help="根集线器编号（默认自动探测）")
    cap.add_argument("--max-hub", type=int, default=8, help="自动探测时最多扫描到 USBPcapN")
    cap.add_argument("--snaplen", type=int, default=65535, help="每包截取长度（默认 65535，足够装下 30KB 屏幕块）")
    cap.add_argument("--settle", type=float, default=1.5, help="开始抓包后等待多久再执行命令（秒）")
    cap.add_argument("--tail", type=float, default=0.6, help="命令结束后继续抓多久（秒）")
    add_common(cap)
    cap.set_defaults(func=cmd_capture)

    dec = sub.add_parser("decode", help="解析已有的 pcap 文件")
    dec.add_argument("pcap", help="pcap 文件路径")
    dec.add_argument("--hub", type=int, default=0, help="仅用于显示，无实际作用")
    add_common(dec)
    dec.set_defaults(func=cmd_decode)

    hubs = sub.add_parser("hubs", help="列出各根集线器上的设备 VID")
    hubs.add_argument("--max-hub", type=int, default=8, help="最多扫描到 USBPcapN")
    hubs.add_argument("--json", action="store_true", help="以 JSON 输出")
    hubs.set_defaults(func=cmd_hubs)

    return parser


def main() -> int:
    global _ELEVATED_LOG
    _ELEVATED_LOG = None

    # 统一 UTF-8 输出，避免中文在 cp936 控制台下乱码
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass

    # 提权子进程专用参数：把输出重定向到日志文件
    if "--_elevated-log" in sys.argv:
        idx = sys.argv.index("--_elevated-log")
        _ELEVATED_LOG = sys.argv[idx + 1]
        del sys.argv[idx:idx + 2]

    if _ELEVATED_LOG:
        handle = open(_ELEVATED_LOG, "w", encoding="utf-8", buffering=1)
        sys.stdout = handle
        sys.stderr = handle

    parser = build_parser()
    args = parser.parse_args()

    # 需要提权：USBPcap 驱动只允许管理员打开（解码已有 pcap 不需要）
    needs_admin = args.func in (cmd_capture, cmd_hubs)
    if needs_admin and not _ELEVATED_LOG and not is_admin():
        with tempfile.NamedTemporaryFile(
            prefix="usbsniff_", suffix=".log", delete=False, mode="w", encoding="utf-8"
        ) as tmp:
            log_path = tmp.name
        print("[提权] 以管理员身份重新运行（静默 UAC）...")
        code = relaunch_as_admin_wait(log_path)
        try:
            text = Path(log_path).read_text(encoding="utf-8", errors="replace")
        except OSError:
            text = ""
        if text:
            print(text.rstrip())
        if os.environ.get("USB_SNIFF_KEEP_LOG"):
            print(f"[调试] 提权子进程日志保留在：{log_path}")
        else:
            Path(log_path).unlink(missing_ok=True)
        return code if code is not None else 1

    try:
        rc = args.func(args)
    except CaptureError as exc:
        print(f"[错误] {exc}")
        rc = 1
    if _ELEVATED_LOG and sys.stdout is not None:
        sys.stdout.flush()
    return rc


_ELEVATED_LOG: str | None = None

if __name__ == "__main__":
    sys.exit(main())