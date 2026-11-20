#!/usr/bin/env python3
"""C-thermal SDK: 基于 Windows ctypes 与 WinUSB 的独立 USB 调试与控制库。

提供零外部 USB 依赖的底层 WinUSB 传输封装 (`WinUSBTransport`) 
与功能完善的高级客户端 (`CThermalClient`)，支持设备连接、
状态 Ping、按键模拟、自动化动作序列、屏幕抓取（原始/RGB/PIL/ASCII/截图/实时预览）
以及参数与 RTC 时间读写。

打开设备时会通过 EP0 厂商请求（bRequest = 0x18）告诉固件"SDK 已连接"，关闭时通知断开；
后台线程每秒发一次心跳续命，固件侧 3 秒收不到心跳即按掉线处理（状态栏 USB 图标随之熄灭）。
"""

from __future__ import annotations

import array
import ctypes
import ctypes.wintypes as wt
import struct
import threading
import time
from pathlib import Path
from typing import Any, Iterable

# 协议常量与映射字典
GUID_DEVINTERFACE_USB_DEVICE_STR = "{A5DCBF10-6530-11D2-901F-00C04FB951ED}"
THERMAL_WINUSB_GUID_STR = "{CDB3B5AD-293B-4663-AA36-1AAE46463776}"

DIGCF_PRESENT = 0x00000002
DIGCF_DEVICEINTERFACE = 0x00000010
INVALID_HANDLE_VALUE = wt.HANDLE(-1).value
SPDRP_HARDWAREID = 0x00000001

# 上位机会话：EP0 厂商请求 bRequest = 0x18，wValue 为操作码（对应固件 src/usb_protocol.h）
SESSION_REQUEST_CODE = 0x18
SESSION_OP_DETACH = 0
SESSION_OP_ATTACH = 1
SESSION_OP_KEEPALIVE = 2
SESSION_HEARTBEAT_S = 1.0
VENDOR_REQUEST_DEVICE_OUT = 0x40

KEY_NAME_MAP = {
    "left": 1,
    "right": 2,
    "enter": 3,
    "up": 3,
    "click": 3,
    "power": 4,
    "snap": 4,
}

STYLE_NAME_MAP = {
    "iron": 0, "0": 0,
    "rainbow": 1, "1": 1,
    "white_hot": 2, "white": 2, "2": 2,
    "black_hot": 3, "black": 3, "3": 3,
}

FPS_VAL_MAP = {
    0.5: 0, 1.0: 1, 2.0: 2, 4.0: 3, 8.0: 4, 16.0: 5, 32.0: 6, 64.0: 7,
}

LANGUAGE_NAME_MAP = {
    "en": 0, "english": 0, "0": 0,
    "zh": 1, "zh_cn": 1, "cn": 1, "chinese": 1, "1": 1,
}


def _rgb565_be_to_array(raw: bytes, bgr: bool = False) -> Any:
    """把大端 RGB565 帧转换为 (240, 320, 3) uint8 数组；未安装 numpy 时返回 None。"""
    try:
        import numpy as np
    except ImportError:
        return None

    need = 320 * 240 * 2
    if len(raw) < need:
        raise ValueError(f"屏幕数据长度不足: {len(raw)} < {need}")

    b = np.frombuffer(raw[:need], dtype=np.uint8)
    val = ((b[0::2].astype(np.uint16) << 8) | b[1::2]).reshape((240, 320))
    out = np.empty((240, 320, 3), dtype=np.uint8)
    if bgr:
        out[..., 0] = (val & 0x1F) * 255 // 31
        out[..., 1] = ((val >> 5) & 0x3F) * 255 // 63
        out[..., 2] = ((val >> 11) & 0x1F) * 255 // 31
    else:
        out[..., 0] = ((val >> 11) & 0x1F) * 255 // 31
        out[..., 1] = ((val >> 5) & 0x3F) * 255 // 63
        out[..., 2] = (val & 0x1F) * 255 // 31
    return out


def _rgb565_be_to_rgb_bytes(raw: bytes) -> bytes:
    """纯 Python 兜底：把大端 RGB565 帧转换为 RGB888 字节流。"""
    need = 320 * 240 * 2
    if len(raw) < need:
        raise ValueError(f"屏幕数据长度不足: {len(raw)} < {need}")

    out = bytearray(320 * 240 * 3)
    idx_in = 0
    idx_out = 0
    for _ in range(320 * 240):
        val = (raw[idx_in] << 8) | raw[idx_in + 1]
        idx_in += 2
        out[idx_out] = ((val >> 11) & 0x1F) * 255 // 31
        out[idx_out + 1] = ((val >> 5) & 0x3F) * 255 // 63
        out[idx_out + 2] = (val & 0x1F) * 255 // 31
        idx_out += 3
    return bytes(out)


class GUID(ctypes.Structure):
    _fields_ = [
        ("Data1", wt.DWORD),
        ("Data2", wt.WORD),
        ("Data3", wt.WORD),
        ("Data4", wt.BYTE * 8),
    ]


class WINUSB_SETUP_PACKET(ctypes.Structure):
    _fields_ = [
        ("RequestType", ctypes.c_ubyte),
        ("Request", ctypes.c_ubyte),
        ("Value", ctypes.c_ushort),
        ("Index", ctypes.c_ushort),
        ("Length", ctypes.c_ushort),
    ]


class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
    _fields_ = [
        ("cbSize", wt.DWORD),
        ("InterfaceClassGuid", GUID),
        ("Flags", wt.DWORD),
        ("Reserved", ctypes.c_ulonglong),
    ]


def string_to_guid(guid_str: str) -> GUID:
    guid = GUID()
    if ctypes.windll.ole32.CLSIDFromString(ctypes.c_wchar_p(guid_str), ctypes.byref(guid)) != 0:
        raise ValueError(f"无效的 GUID 字符串: {guid_str}")
    return guid


class WinUSBTransport:
    """基于 Windows ctypes 与 WinUSB 的零第三方依赖底层传输类。"""

    def __init__(self, vid: int = 0xFFE7, pid: int = 0x0721, attach_session: bool = True):
        self.vid = vid
        self.pid = pid
        self.handle = INVALID_HANDLE_VALUE
        self.winusb_handle = wt.HANDLE(0)
        self.attach_session = attach_session
        self.session_thread: threading.Thread | None = None
        self.session_stop: threading.Event | None = None
        self.session_attached = False
        self.setupapi = ctypes.windll.setupapi
        self.kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self.last_error = 0
        try:
            self.winusb = ctypes.WinDLL("winusb", use_last_error=True)
        except OSError:
            self.winusb = None

        # 显式声明 Win32 / WinUSB API 的 restype 和 argtypes 避免 64 位指针截断与 OverflowError
        try:
            self.setupapi.SetupDiGetClassDevsW.restype = ctypes.c_void_p
            self.setupapi.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), wt.LPCWSTR, wt.HWND, wt.DWORD]

            self.setupapi.SetupDiEnumDeviceInterfaces.restype = wt.BOOL
            self.setupapi.SetupDiEnumDeviceInterfaces.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(GUID), wt.DWORD, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA)]

            self.setupapi.SetupDiGetDeviceInterfaceDetailW.restype = wt.BOOL
            self.setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [ctypes.c_void_p, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA), ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]

            self.setupapi.SetupDiDestroyDeviceInfoList.restype = wt.BOOL
            self.setupapi.SetupDiDestroyDeviceInfoList.argtypes = [ctypes.c_void_p]

            self.kernel32.CreateFileW.restype = wt.HANDLE
            self.kernel32.CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, ctypes.c_void_p, wt.DWORD, wt.DWORD, wt.HANDLE]

            self.kernel32.CloseHandle.restype = wt.BOOL
            self.kernel32.CloseHandle.argtypes = [wt.HANDLE]

            if self.winusb:
                self.winusb.WinUsb_Initialize.restype = wt.BOOL
                self.winusb.WinUsb_Initialize.argtypes = [wt.HANDLE, ctypes.POINTER(wt.HANDLE)]

                self.winusb.WinUsb_Free.restype = wt.BOOL
                self.winusb.WinUsb_Free.argtypes = [wt.HANDLE]

                self.winusb.WinUsb_WritePipe.restype = wt.BOOL
                self.winusb.WinUsb_WritePipe.argtypes = [wt.HANDLE, wt.BYTE, ctypes.c_char_p, wt.DWORD, wt.PDWORD, ctypes.c_void_p]

                self.winusb.WinUsb_ReadPipe.restype = wt.BOOL
                self.winusb.WinUsb_ReadPipe.argtypes = [wt.HANDLE, wt.BYTE, ctypes.c_char_p, wt.DWORD, wt.PDWORD, ctypes.c_void_p]

                self.winusb.WinUsb_FlushPipe.restype = wt.BOOL
                self.winusb.WinUsb_FlushPipe.argtypes = [wt.HANDLE, wt.BYTE]

                self.winusb.WinUsb_AbortPipe.restype = wt.BOOL
                self.winusb.WinUsb_AbortPipe.argtypes = [wt.HANDLE, wt.BYTE]

                self.winusb.WinUsb_ResetPipe.restype = wt.BOOL
                self.winusb.WinUsb_ResetPipe.argtypes = [wt.HANDLE, wt.BYTE]

                self.winusb.WinUsb_SetPipePolicy.restype = wt.BOOL
                self.winusb.WinUsb_SetPipePolicy.argtypes = [wt.HANDLE, wt.BYTE, wt.ULONG, wt.ULONG, ctypes.c_void_p]

                self.winusb.WinUsb_ControlTransfer.restype = wt.BOOL
                self.winusb.WinUsb_ControlTransfer.argtypes = [
                    wt.HANDLE, WINUSB_SETUP_PACKET, ctypes.c_char_p, wt.DWORD,
                    ctypes.POINTER(wt.DWORD), ctypes.c_void_p,
                ]
        except Exception:
            pass

    def find_device_path(self) -> str | None:
        """通过 SetupAPI 枚举匹配 VID/PID 的设备路径。"""
        guid_strs = [THERMAL_WINUSB_GUID_STR, GUID_DEVINTERFACE_USB_DEVICE_STR]
        vid_tag = f"vid_{self.vid:04x}".lower()
        pid_tag = f"pid_{self.pid:04x}".lower()

        for gstr in guid_strs:
            try:
                g = string_to_guid(gstr)
            except Exception:
                continue

            h_devs = self.setupapi.SetupDiGetClassDevsW(
                ctypes.byref(g), None, None, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
            )
            if h_devs == INVALID_HANDLE_VALUE:
                continue

            try:
                interface_data = SP_DEVICE_INTERFACE_DATA()
                interface_data.cbSize = ctypes.sizeof(SP_DEVICE_INTERFACE_DATA)
                intf_idx = 0
                while self.setupapi.SetupDiEnumDeviceInterfaces(
                    h_devs, None, ctypes.byref(g), intf_idx, ctypes.byref(interface_data)
                ):
                    intf_idx += 1
                    detail_size = wt.DWORD(0)
                    self.setupapi.SetupDiGetDeviceInterfaceDetailW(
                        h_devs, ctypes.byref(interface_data), None, 0, ctypes.byref(detail_size), None
                    )
                    if detail_size.value > 0:
                        class SP_DETAIL_FIXED(ctypes.Structure):
                            _fields_ = [("cbSize", wt.DWORD), ("DevicePath", wt.WCHAR * 512)]
                        detail = SP_DETAIL_FIXED()
                        detail.cbSize = 8 if ctypes.sizeof(ctypes.c_void_p) == 8 else 6
                        if self.setupapi.SetupDiGetDeviceInterfaceDetailW(
                            h_devs, ctypes.byref(interface_data), ctypes.byref(detail), ctypes.sizeof(detail), None, None
                        ):
                            path_str = detail.DevicePath
                            if vid_tag in path_str.lower() and pid_tag in path_str.lower():
                                return path_str
            finally:
                self.setupapi.SetupDiDestroyDeviceInfoList(h_devs)
        return None

    def open(self) -> bool:
        if self.winusb is None:
            return False

        # 已经打开时直接返回，避免重复 open 把上一份句柄顶掉
        if getattr(self.winusb_handle, "value", None):
            return True

        self._stop_session()

        # 上一次进程刚退出时设备偶尔还会忙一下，这里给一次短重试
        for attempt in range(2):
            path = self.find_device_path()
            if not path:
                if attempt == 0:
                    time.sleep(0.2)
                    continue
                return False

            self.handle = self.kernel32.CreateFileW(
                path,
                wt.DWORD(0x80000000 | 0x40000000),  # GENERIC_READ | GENERIC_WRITE
                wt.DWORD(1 | 2),  # FILE_SHARE_READ | FILE_SHARE_WRITE
                None,
                wt.DWORD(3),  # OPEN_EXISTING
                wt.DWORD(0x40000000),  # FILE_FLAG_OVERLAPPED
                None,
            )
            if self.handle == INVALID_HANDLE_VALUE:
                if attempt == 0:
                    time.sleep(0.2)
                    continue
                return False

            if not self.winusb.WinUsb_Initialize(self.handle, ctypes.byref(self.winusb_handle)):
                self.close()
                if attempt == 0:
                    time.sleep(0.2)
                    continue
                return False

            for ep in (0x05, 0x85, 0x86):
                self.winusb.WinUsb_FlushPipe(self.winusb_handle, wt.BYTE(ep))

            timeout_val = wt.DWORD(2000)
            for ep in (0x05, 0x85, 0x86):
                self.winusb.WinUsb_SetPipePolicy(
                    self.winusb_handle, wt.BYTE(ep), wt.ULONG(0x03), wt.ULONG(4), ctypes.byref(timeout_val)
                )

            self._start_session()
            return True

        return False

    def control_write(self, request: int, value: int = 0, index: int = 0,
                      request_type: int = VENDOR_REQUEST_DEVICE_OUT) -> bool:
        """发一条无数据的 EP0 控制请求（厂商自定义请求走这里，不占用 bulk 管道）。"""
        if not self.winusb or not self.winusb_handle:
            return False

        packet = WINUSB_SETUP_PACKET(request_type, request, value, index, 0)
        transferred = wt.DWORD(0)
        buf = ctypes.create_string_buffer(1)
        self.last_error = 0
        ok = self.winusb.WinUsb_ControlTransfer(
            self.winusb_handle, packet, buf, wt.DWORD(0), ctypes.byref(transferred), None
        )
        if not ok:
            self.last_error = ctypes.get_last_error()
        return bool(ok)

    def _send_session(self, op: int) -> bool:
        return self.control_write(SESSION_REQUEST_CODE, op)

    def _session_loop(self) -> None:
        stop = self.session_stop
        while stop is not None and not stop.wait(SESSION_HEARTBEAT_S):
            self._send_session(SESSION_OP_KEEPALIVE)

    def _start_session(self) -> None:
        """通知固件 SDK 已连接，并启动心跳续命线程（attach_session=False 时完全不参与会话）。"""
        if not self.attach_session:
            return
        self._send_session(SESSION_OP_ATTACH)
        self.session_attached = True
        self.session_stop = threading.Event()
        self.session_thread = threading.Thread(
            target=self._session_loop, name="cthermal-session", daemon=True
        )
        self.session_thread.start()

    def _stop_session(self) -> None:
        """停心跳并通知固件断开；设备已拔线时失败也无所谓。"""
        stop = self.session_stop
        self.session_stop = None
        if stop is not None:
            stop.set()

        thread = self.session_thread
        self.session_thread = None
        if thread is not None and thread.is_alive():
            thread.join(timeout=2.0)

        if self.session_attached:
            self._send_session(SESSION_OP_DETACH)
            self.session_attached = False

    def close(self) -> None:
        self._stop_session()
        if self.winusb and self.winusb_handle:
            try:
                self.winusb.WinUsb_Free(self.winusb_handle)
            except Exception:
                pass
            self.winusb_handle = wt.HANDLE(0)
        if self.handle != INVALID_HANDLE_VALUE:
            try:
                self.kernel32.CloseHandle(self.handle)
            except Exception:
                pass
            self.handle = INVALID_HANDLE_VALUE

    def flush_pipes(self, eps: tuple[int, ...] = (0x85, 0x86)) -> None:
        if not self.winusb or not self.winusb_handle:
            return
        for ep in eps:
            try:
                self.winusb.WinUsb_AbortPipe(self.winusb_handle, wt.BYTE(ep))
                self.winusb.WinUsb_FlushPipe(self.winusb_handle, wt.BYTE(ep))
            except Exception:
                pass

    def write_pipe(self, ep: int, data: bytes) -> bool:
        if not self.winusb or not self.winusb_handle:
            return False
        self.last_error = 0
        written = wt.DWORD(0)
        buf = ctypes.create_string_buffer(data)
        ok = self.winusb.WinUsb_WritePipe(
            self.winusb_handle, wt.BYTE(ep), buf, wt.DWORD(len(data)), ctypes.byref(written), None
        )
        if not ok:
            self.last_error = ctypes.get_last_error()
        return bool(ok and written.value == len(data))

    def read_pipe(self, ep: int, length: int) -> bytes:
        if not self.winusb or not self.winusb_handle:
            return b""
        self.last_error = 0
        read_bytes = wt.DWORD(0)
        buf = ctypes.create_string_buffer(length)
        ok = self.winusb.WinUsb_ReadPipe(
            self.winusb_handle, wt.BYTE(ep), buf, wt.DWORD(length), ctypes.byref(read_bytes), None
        )
        if not ok:
            self.last_error = ctypes.get_last_error()
            return b""
        if read_bytes.value > 0:
            return bytes(buf.raw[:read_bytes.value])
        return b""


class CThermalClient:
    """C-thermal 高级 USB 客户端，供命令行及上位机 GUI/自动化脚本调用。"""

    def __init__(self, vid: int = 0xFFE7, pid: int = 0x0721, attach_session: bool = True):
        self.transport = WinUSBTransport(vid=vid, pid=pid, attach_session=attach_session)

    def __enter__(self) -> CThermalClient:
        if not self.open():
            raise ConnectionError("无法通过 WinUSB 连接到 C-thermal 设备。")
        return self

    def __exit__(self, exc_type, exc_val, exc_tb) -> None:
        self.close()

    def open(self) -> bool:
        return self.transport.open()

    def close(self) -> None:
        self.transport.close()

    def ping(self) -> dict[str, Any]:
        """向设备发送 PING 请求，返回设备状态字典。"""
        req = struct.pack("<BBBB", 0xAA, 0x55, 0x01, 0x00)
        if not self.transport.write_pipe(0x05, req):
            raise RuntimeError("发送 PING 请求失败。")
        resp = self.transport.read_pipe(0x85, 64)
        if len(resp) < 11:
            raise RuntimeError(f"PING 响应长度不足: {len(resp)} 字节")
        magic0, magic1, cmd, status, width, height, pixfmt, ver_maj, ver_min = struct.unpack("<BBBBHHBBB", resp[:11])
        if magic0 != 0xAA or magic1 != 0x55 or cmd != 0x01 or status != 0:
            raise RuntimeError(f"PING 响应异常: magic=0x{magic0:02X}{magic1:02X}, status={status}")
        return {
            "width": width,
            "height": height,
            "pixel_format": pixfmt,
            "version": f"{ver_maj}.{ver_min}",
        }

    def reboot_to_bootloader(self) -> bool:
        """发 AA55 0x06 让 App 重启进 UF2。设备随即复位，读不到 ACK 也按成功处理。"""
        req = struct.pack("<BBBB", 0xAA, 0x55, 0x06, 0x00)
        if not self.transport.write_pipe(0x05, req):
            return False
        try:
            resp = self.transport.read_pipe(0x85, 64)
        except Exception:
            return True
        if len(resp) >= 4 and resp[0] == 0xAA and resp[1] == 0x55 and resp[2] == 0x06:
            return resp[3] == 0
        return True

    def press_key(self, key: str | int, count: int = 1, hold_ms: int = 60, interval_ms: int = 150) -> bool:
        """模拟按键输入。"""
        if isinstance(key, str):
            klower = key.lower()
            if klower not in KEY_NAME_MAP:
                raise ValueError(f"未知按键名称: {key}. 支持: {list(KEY_NAME_MAP.keys())}")
            key_id = KEY_NAME_MAP[klower]
        else:
            key_id = int(key)

        for i in range(count):
            req = struct.pack("<BBBBBBH", 0xAA, 0x55, 0x02, 0x04, key_id, 1, hold_ms)
            if not self.transport.write_pipe(0x05, req):
                return False
            resp = self.transport.read_pipe(0x85, 64)
            if len(resp) < 4 or resp[0] != 0xAA or resp[1] != 0x55 or resp[2] != 0x02 or resp[3] != 0:
                return False
            if i < count - 1 and interval_ms > 0:
                time.sleep(interval_ms / 1000.0)
        return True

    def run_sequence(self, seq: str | list[str]) -> bool:
        """执行自动化动作序列，例如 'enter,wait:600,right,shot:out.png'。"""
        if isinstance(seq, str):
            tokens = [t.strip() for t in seq.split(",") if t.strip()]
        else:
            tokens = seq

        for token in tokens:
            if token.startswith("wait:"):
                ms = int(token.split(":")[1])
                time.sleep(ms / 1000.0)
            elif token.startswith("shot:") or token.startswith("screenshot:"):
                path = token.split(":", 1)[1]
                if not self.save_screenshot(path):
                    return False
            elif token in KEY_NAME_MAP:
                if not self.press_key(token, count=1, hold_ms=60, interval_ms=100):
                    return False
            else:
                raise ValueError(f"自动化序列中出现未知指令: {token}")
        return True

    def get_screen_raw(self, chunk_retries: int = 3) -> bytes:
        """分块读取并返回 153600 字节原始 RGB565 (Big-Endian) 帧缓冲数据。"""
        total_size = 320 * 240 * 2
        chunk_size = 30720
        full_data = bytearray()
        offset = 0

        while offset < total_size:
            length = min(chunk_size, total_size - offset)
            req = struct.pack("<BBBBII", 0xAA, 0x55, 0x05, 0x08, offset, length)

            chunk_data = b""
            last_err_msg = ""
            for attempt in range(max(1, chunk_retries)):
                if not self.transport.write_pipe(0x05, req):
                    last_err_msg = f"发送 SCREEN_READ 请求失败 (offset={offset}, winerr={self.transport.last_error})。"
                else:
                    resp = self.transport.read_pipe(0x85, 64)
                    if len(resp) < 8 or resp[0] != 0xAA or resp[1] != 0x55 or resp[2] != 0x05 or resp[3] != 0:
                        status = resp[3] if len(resp) >= 4 else -1
                        last_err_msg = (
                            f"SCREEN_READ 响应异常 (offset={offset}, resp_len={len(resp)}, status={status}, "
                            f"winerr={self.transport.last_error})。"
                        )
                        if status == 1:
                            last_err_msg += "固件截屏忙或上一次传输未完成，必要时重新插拔设备。"
                    else:
                        actual_len = struct.unpack("<I", resp[4:8])[0]
                        if actual_len != length:
                            last_err_msg = f"SCREEN_READ 长度不匹配: 期望 {length}, 实际 {actual_len}"
                        else:
                            chunk_data = self.transport.read_pipe(0x86, actual_len)
                            if len(chunk_data) == actual_len:
                                break
                            last_err_msg = (
                                f"读取屏幕数据分块不完整 (offset={offset}, 期望 {actual_len}, "
                                f"实际 {len(chunk_data)}, winerr={self.transport.last_error})。"
                            )

                if attempt + 1 < chunk_retries:
                    self.transport.flush_pipes((0x85, 0x86))
                    time.sleep(0.02)
            else:
                raise RuntimeError(last_err_msg or "读取屏幕数据分块不完整。")

            full_data.extend(chunk_data)
            offset += length
        return bytes(full_data)

    def get_screen_array(self, bgr: bool = False) -> Any:
        """返回 (240, 320, 3) 的 numpy 数组；未安装 numpy 时返回 None。"""
        return _rgb565_be_to_array(self.get_screen_raw(), bgr=bgr)

    def get_screen_rgb(self) -> bytes:
        """将原始 RGB565 转换为 320x240 标准 RGB888 字节流 (230400 字节)。"""
        raw = self.get_screen_raw()
        arr = _rgb565_be_to_array(raw)
        if arr is not None:
            return arr.tobytes()
        return _rgb565_be_to_rgb_bytes(raw)

    def get_screen_image(self) -> Any:
        """返回 PIL.Image.Image 对象 (320x240 RGB)。"""
        try:
            from PIL import Image  # type: ignore
        except ImportError:
            raise ImportError("未安装 Pillow 库，无法生成 PIL.Image。请执行: pip install Pillow")

        need = 320 * 240 * 2
        raw = self.get_screen_raw()
        if len(raw) < need:
            raise ValueError(f"屏幕数据长度不足: {len(raw)} < {need}")

        # 设备发来的是大端 RGB565；PIL 的 BGR;16 只认小端，先按 16 位整体换字节序
        pixels = array.array("H")
        pixels.frombytes(raw[:need])
        pixels.byteswap()
        return Image.frombytes("RGB", (320, 240), pixels.tobytes(), "raw", "BGR;16", 0, 1)

    def save_screenshot(self, path: str | Path) -> bool:
        """保存屏幕截图到 PNG/BMP 文件。"""
        img = self.get_screen_image()
        img.save(str(path))
        return True

    def render_ascii_screen(self, width: int = 80, height: int = 60) -> str:
        """返回终端用 ANSI 半块字符画字符串。"""
        img = self.get_screen_image()
        img_small = img.resize((width, height))
        pixels = img_small.load()
        w, h = img_small.size

        lines = ["=" * (w + 2)]
        for y in range(0, h, 2):
            line_str = ""
            for x in range(w):
                r1, g1, b1 = pixels[x, y]
                r2, g2, b2 = pixels[x, y + 1] if y + 1 < h else (0, 0, 0)
                line_str += f"\033[48;2;{r1};{g1};{b1}m\033[38;2;{r2};{g2};{b2}m▀\033[0m"
            lines.append(line_str)
        lines.append("=" * (w + 2))
        return "\n".join(lines)

    def get_settings(self) -> dict[str, Any]:
        """读取并返回所有设备内部参数字典。"""
        req = struct.pack("<BBBB", 0xAA, 0x55, 0x03, 0x00)
        if not self.transport.write_pipe(0x05, req):
            raise RuntimeError("发送 SETTINGS_GET 失败。")
        resp = self.transport.read_pipe(0x85, 64)
        if len(resp) < 40 or resp[0] != 0xAA or resp[1] != 0x55 or resp[2] != 0x03 or resp[3] != 0:
            raise RuntimeError("SETTINGS_GET 响应异常。")

        show_max, show_min, show_center, show_histogram, gradient_style, fps = struct.unpack("<IIIIII", resp[4:28])
        yy, mm, dd, hh, min_, ss = resp[28], resp[29], resp[30], resp[31], resp[32], resp[33]
        backlight = struct.unpack("<H", resp[34:36])[0]
        emissivity = struct.unpack("<f", resp[36:40])[0]
        language = struct.unpack("<I", resp[40:44])[0] if len(resp) >= 44 else 1

        style_inv_map = {0: "iron", 1: "rainbow", 2: "white_hot", 3: "black_hot"}
        fps_inv_map = {0: 0.5, 1: 1.0, 2: 2.0, 3: 4.0, 4: 8.0, 5: 16.0, 6: 32.0, 7: 64.0}
        lang_inv_map = {0: "en", 1: "zh"}

        return {
            "show_max": bool(show_max),
            "show_min": bool(show_min),
            "show_center": bool(show_center),
            "show_histogram": bool(show_histogram),
            "style": gradient_style,
            "style_name": style_inv_map.get(gradient_style, "iron"),
            "fps_index": fps,
            "fps_value": fps_inv_map.get(fps, 8.0),
            "datetime": f"20{yy:02d}-{mm:02d}-{dd:02d} {hh:02d}:{min_:02d}:{ss:02d}",
            "year": 2000 + yy,
            "month": mm,
            "day": dd,
            "hour": hh,
            "minute": min_,
            "second": ss,
            "backlight": backlight,
            "emissivity": emissivity,
            "language": language,
            "language_name": lang_inv_map.get(language, "zh"),
        }

    def set_setting(self, param_id: int, value_u32: int) -> bool:
        """设置单个底层参数 ID。"""
        req = struct.pack("<BBBBBBHI", 0xAA, 0x55, 0x04, 0x08, param_id, 0, 0, value_u32)
        if not self.transport.write_pipe(0x05, req):
            return False
        resp = self.transport.read_pipe(0x85, 64)
        return bool(len(resp) >= 4 and resp[0] == 0xAA and resp[1] == 0x55 and resp[2] == 0x04 and resp[3] == 0)

    def update_settings(self, **kwargs: Any) -> bool:
        """批量修改参数。"""
        def parse_bool_val(v: Any) -> int:
            if isinstance(v, bool):
                return 1 if v else 0
            v_low = str(v).lower()
            if v_low in ("on", "1", "true", "yes"):
                return 1
            if v_low in ("off", "0", "false", "no"):
                return 0
            return int(v)

        settings_to_apply = []

        if "show_max" in kwargs and kwargs["show_max"] is not None:
            settings_to_apply.append((0, parse_bool_val(kwargs["show_max"])))
        if "show_min" in kwargs and kwargs["show_min"] is not None:
            settings_to_apply.append((1, parse_bool_val(kwargs["show_min"])))
        if "show_center" in kwargs and kwargs["show_center"] is not None:
            settings_to_apply.append((2, parse_bool_val(kwargs["show_center"])))
        if "show_histogram" in kwargs and kwargs["show_histogram"] is not None:
            settings_to_apply.append((3, parse_bool_val(kwargs["show_histogram"])))

        if "style" in kwargs and kwargs["style"] is not None:
            s = kwargs["style"]
            if isinstance(s, str) and s.lower() in STYLE_NAME_MAP:
                scode = STYLE_NAME_MAP[s.lower()]
            else:
                scode = int(s)
            settings_to_apply.append((4, scode))

        if "fps" in kwargs and kwargs["fps"] is not None:
            f_val = float(kwargs["fps"])
            if f_val in FPS_VAL_MAP:
                fcode = FPS_VAL_MAP[f_val]
            else:
                closest = min(FPS_VAL_MAP.keys(), key=lambda k: abs(k - f_val))
                fcode = FPS_VAL_MAP[closest]
            settings_to_apply.append((5, fcode))
        elif "fps_index" in kwargs and kwargs["fps_index"] is not None:
            settings_to_apply.append((5, int(kwargs["fps_index"])))

        if kwargs.get("sync_time"):
            now_t = time.localtime()
            y, m, d = now_t.tm_year, now_t.tm_mon, now_t.tm_mday
            hh, mm = now_t.tm_hour, now_t.tm_min
            date_val = ((y - 2000) << 16) | (m << 8) | d
            time_val = (hh << 8) | mm
            settings_to_apply.append((6, date_val))
            settings_to_apply.append((7, time_val))

        if "date" in kwargs and kwargs["date"] is not None:
            import re
            m_date = re.match(r"^(\d{4})[-./](\d{1,2})[-./](\d{1,2})$", str(kwargs["date"]))
            if not m_date:
                raise ValueError(f"日期格式错误: {kwargs['date']} (期望 YYYY-MM-DD)")
            y, m, d = int(m_date.group(1)), int(m_date.group(2)), int(m_date.group(3))
            date_val = ((y - 2000) << 16) | (m << 8) | d
            settings_to_apply.append((6, date_val))

        if "time" in kwargs and kwargs["time"] is not None:
            import re
            m_time = re.match(r"^(\d{1,2}):(\d{1,2})$", str(kwargs["time"]))
            if not m_time:
                raise ValueError(f"时间格式错误: {kwargs['time']} (期望 HH:MM)")
            hh, mm = int(m_time.group(1)), int(m_time.group(2))
            time_val = (hh << 8) | mm
            settings_to_apply.append((7, time_val))

        if "backlight" in kwargs and kwargs["backlight"] is not None:
            bl = int(kwargs["backlight"])
            if not (0 <= bl <= 1000):
                raise ValueError(f"背光亮度必须在 0..1000 之间: {bl}")
            settings_to_apply.append((8, bl))

        if "emissivity" in kwargs and kwargs["emissivity"] is not None:
            em = float(kwargs["emissivity"])
            if not (0.01 <= em <= 1.0):
                raise ValueError(f"发射率必须在 0.01..1.0 之间: {em}")
            em_u32 = struct.unpack("<I", struct.pack("<f", em))[0]
            settings_to_apply.append((9, em_u32))

        if "reset" in kwargs and kwargs["reset"]:
            settings_to_apply.append((10, 1))

        if "language" in kwargs and kwargs["language"] is not None:
            lang = kwargs["language"]
            if isinstance(lang, str) and lang.lower() in LANGUAGE_NAME_MAP:
                lcode = LANGUAGE_NAME_MAP[lang.lower()]
            else:
                lcode = int(lang)
            if lcode not in (0, 1):
                raise ValueError(f"语言参数必须是 0(en) 或 1(zh): {lang}")
            settings_to_apply.append((11, lcode))

        for param_id, val_u32 in settings_to_apply:
            if not self.set_setting(param_id, val_u32):
                return False
        return True
