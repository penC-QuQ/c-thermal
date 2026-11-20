#!/usr/bin/env python3
"""C-thermal AI 烧录与调试 CLI 工具。

支持 Keil MDK 构建 (build)、固件烧录 (flash)、串口枚举 (ports)、
串口监视 (monitor)、一键构建烧录监视 (run)，以及基于独立 SDK
(`cthermal_sdk.py`) 的 USB 调试通信功能（ping、模拟按键/自动化测试、屏幕截图与实时预览、参数读写）。
"""

from __future__ import annotations

import argparse
import ctypes
import os
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Iterable

# 确保能从同目录下导入 cthermal_sdk
SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from cthermal_sdk import CThermalClient, STYLE_NAME_MAP, FPS_VAL_MAP

REPO_ROOT = SCRIPT_DIR.parent
DEFAULT_UV4_PATH = Path(r"C:\Program Files\Keil_v5\UV4\UV4.exe")
DEFAULT_PROJECT_PATH = REPO_ROOT / "mdk_v5" / "thermal_camera.uvprojx"
DEFAULT_BUILD_LOG = REPO_ROOT / "mdk_v5" / "build_log.txt"
DEFAULT_FLASH_LOG = REPO_ROOT / "mdk_v5" / "flash_log.txt"

BOOTLOADER_PROJECT_PATH = REPO_ROOT / "bootloader" / "mdk_v5" / "bootloader.uvprojx"
BOOTLOADER_BUILD_LOG = REPO_ROOT / "bootloader" / "mdk_v5" / "build_log.txt"
BOOTLOADER_FLASH_LOG = REPO_ROOT / "bootloader" / "mdk_v5" / "flash_log.txt"

APP_AXF_PATH = REPO_ROOT / "mdk_v5" / "objects" / "thermal_camera.axf"
APP_BIN_PATH = REPO_ROOT / "mdk_v5" / "objects" / "thermal_camera.bin"
APP_UF2_PATH = REPO_ROOT / "mdk_v5" / "objects" / "thermal_camera.uf2"

UF2_VOLUME_LABEL = "C-THERMAL"
UF2_MOUNT_WAIT_S = 20.0
APP_RETURN_WAIT_S = 30.0

# 常见调试器 / USB 转串口芯片识别规则: (正则, 标注名称, 自动选择优先级)
PORT_SIGNATURES: list[tuple[re.Pattern[str], str, int]] = [
    (re.compile(r"CMSIS-DAP|DAPLink|0D28:0204", re.IGNORECASE), "CMSIS-DAP / DAPLink", 100),
    (re.compile(r"AT-Link|2E3C:", re.IGNORECASE), "AT-Link / AT32", 95),
    (re.compile(r"ST-?Link|0483:374", re.IGNORECASE), "STLink", 90),
    (re.compile(r"J-?Link|1366:", re.IGNORECASE), "J-Link", 90),
    (re.compile(r"CH340|CH341|CH343|1A86:", re.IGNORECASE), "CH340/CH34x", 80),
    (re.compile(r"CP210|10C4:", re.IGNORECASE), "CP210x", 80),
    (re.compile(r"FT232|FTDI|0403:", re.IGNORECASE), "FTDI", 80),
    (re.compile(r"USB Serial|USB 串行设备|USB-SERIAL", re.IGNORECASE), "USB Serial", 70),
]

BUILD_DIAG_RE = re.compile(r"(?i)\b(?:fatal\s+)?(?:error|warning)\s*:")
BUILD_SIZE_RE = re.compile(r"Program Size:\s*Code=\d+\s+RO-data=\d+\s+RW-data=\d+\s+ZI-data=\d+")
BUILD_SUMMARY_RE = re.compile(r"(\d+)\s+Error\(s\),\s*(\d+)\s+Warning\(s\)")
BUILD_TIME_RE = re.compile(r"Build Time Elapsed:\s*.+")


def eprint(msg: str) -> None:
    """刷新 stdout 后再输出到 stderr，避免日志顺序错乱。"""
    sys.stdout.flush()
    print(msg, file=sys.stderr, flush=True)


def configure_console_encoding() -> None:
    """确保 Windows 控制台下中文输出不会抛出编码异常。"""
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            try:
                stream.reconfigure(encoding="utf-8", errors="replace")
            except Exception:
                pass


def read_text_compat(path: Path) -> str:
    """兼容 UTF-8 / GBK / Latin1 读取日志文件。"""
    raw = path.read_bytes()
    for encoding in ("utf-8", "gbk", "latin1"):
        try:
            return raw.decode(encoding)
        except UnicodeDecodeError:
            continue
    return raw.decode("utf-8", errors="replace")


def decode_serial_bytes(raw: bytes) -> str:
    """按 UTF-8 -> GBK -> UTF-8(replace) 顺序解码串口单行字节。"""
    for encoding in ("utf-8", "gbk"):
        try:
            return raw.decode(encoding)
        except UnicodeDecodeError:
            continue
    return raw.decode("utf-8", errors="replace")


def import_serial():
    """延迟导入 pyserial，未安装时给出友好提示。"""
    try:
        import serial  # type: ignore
        from serial.tools import list_ports  # type: ignore

        return serial, list_ports
    except ImportError:
        print(
            "[错误] 未检测到 pyserial 库，无法使用串口功能。\n"
            "请先执行以下命令安装：\n"
            "  pip install pyserial",
            file=sys.stderr,
        )
        return None, None


def classify_port(description: str, hwid: str) -> tuple[str | None, int]:
    """根据描述与 HWID 判断是否为调试器或 USB 串口设备。"""
    target = f"{description} {hwid}"
    for pattern, label, score in PORT_SIGNATURES:
        if pattern.search(target):
            return label, score
    return None, 0


def run_uv4(
    uv4_path: Path,
    args: list[str],
    timeout: float | None = None,
    project_path: Path = DEFAULT_PROJECT_PATH,
) -> int | None:
    """调用 Keil UV4.exe 并返回退出码。"""
    if not uv4_path.exists():
        print(f"[错误] 未找到 Keil UV4.exe: {uv4_path}", file=sys.stderr)
        print("可通过 --uv4-path 参数指定正确的 UV4.exe 路径。", file=sys.stderr)
        return None
    if not project_path.exists():
        print(f"[错误] 未找到 Keil 工程文件: {project_path}", file=sys.stderr)
        return None

    cmd = [str(uv4_path), *args]
    print(f"[exec] {' '.join(cmd)}", flush=True)
    try:
        result = subprocess.run(cmd, cwd=str(REPO_ROOT), timeout=timeout)
        return result.returncode
    except subprocess.TimeoutExpired:
        print(
            f"[错误] UV4.exe 执行超时（>{timeout:.0f}s），可能存在模态弹窗阻塞或硬件访问受限。\n"
            "请检查调试器连接、目标板供电，或在非沙盒权限下运行。",
            file=sys.stderr,
        )
        return None
    except OSError as exc:
        print(f"[错误] 启动 UV4.exe 失败: {exc}", file=sys.stderr)
        return None


def build_project(
    uv4_path: Path,
    project_path: Path,
    log_path: Path,
    rebuild: bool,
    allow_warnings: bool,
) -> int:
    """编译单个 Keil 工程并解析 build_log.txt 输出精简摘要。"""
    build_flag = "-r" if rebuild else "-b"

    rc = run_uv4(
        uv4_path,
        [build_flag, str(project_path), "-j0", "-o", str(log_path)],
        timeout=180.0,
        project_path=project_path,
    )
    if rc is None:
        return 2

    if not log_path.exists():
        print(f"[错误] 未生成编译日志: {log_path} (UV4 退出码: {rc})", file=sys.stderr)
        return rc if rc != 0 else 2

    log_text = read_text_compat(log_path)
    lines = [line.rstrip() for line in log_text.splitlines()]

    diag_lines: list[str] = []
    size_line: str | None = None
    summary_line: str | None = None
    time_line: str | None = None
    errors_count: int | None = None
    warnings_count: int | None = None

    for line in lines:
        summary_match = BUILD_SUMMARY_RE.search(line)
        if summary_match:
            errors_count = int(summary_match.group(1))
            warnings_count = int(summary_match.group(2))
            summary_line = line.strip()
            continue

        if BUILD_SIZE_RE.search(line):
            size_line = line.strip()
        elif BUILD_TIME_RE.search(line):
            time_line = line.strip()

        if BUILD_DIAG_RE.search(line):
            diag_lines.append(line)

    print(f"\n=== 编译结果摘要 ({project_path.name}) ===")
    if diag_lines:
        print(f"[诊断信息] 共 {len(diag_lines)} 条:")
        for item in diag_lines:
            print(f"  {item}")

    if size_line:
        print(f"  {size_line}")
    if summary_line:
        print(f"  {summary_line}")
    else:
        print(f"  [警告] 未在日志中匹配到 Error(s)/Warning(s) 统计行 (UV4 退出码: {rc})")
    if time_line:
        print(f"  {time_line}")

    if errors_count is not None and warnings_count is not None:
        if errors_count > 0:
            return rc if rc >= 2 else 2
        if warnings_count > 0 and not allow_warnings:
            print("[失败] 存在编译警告（可使用 --allow-warnings 放宽限制）。", file=sys.stderr)
            return rc if rc != 0 else 1
        if rc >= 2:
            return rc
        return 0

    if rc == 0:
        return 0
    if rc == 1 and allow_warnings:
        return 0
    return rc


def cmd_build(args: argparse.Namespace) -> int:
    """按 --project 编译 App / Bootloader，均需 0 Error(s), 0 Warning(s)。"""
    uv4_path = Path(args.uv4_path)
    projects = {
        "app": (DEFAULT_PROJECT_PATH, DEFAULT_BUILD_LOG),
        "bootloader": (BOOTLOADER_PROJECT_PATH, BOOTLOADER_BUILD_LOG),
    }
    selection = ["bootloader", "app"] if args.project == "all" else [args.project]

    worst_rc = 0
    for name in selection:
        project_path, log_path = projects[name]
        print(f"\n[build] 工程: {name} -> {project_path}", flush=True)
        rc = build_project(uv4_path, project_path, log_path, args.rebuild, args.allow_warnings)
        if rc != 0:
            worst_rc = rc
            if args.project == "all":
                print(f"[build] 工程 {name} 编译失败，继续编译其余工程。", file=sys.stderr)
    return worst_rc


def run_uv4_flash(
    uv4_path: Path,
    log_path: Path,
    timeout: float = 60.0,
    project_path: Path = DEFAULT_PROJECT_PATH,
) -> tuple[int | None, bool]:
    """调用 UV4 -f 烧录固件；若日志已显示完成但 GUI 未退出，短时宽限后回收进程。"""
    if not uv4_path.exists():
        eprint(f"[错误] 未找到 Keil UV4.exe: {uv4_path}")
        eprint("可通过 --uv4-path 参数指定正确的 UV4.exe 路径。")
        return None, False
    if not project_path.exists():
        eprint(f"[错误] 未找到 Keil 工程文件: {project_path}")
        return None, False

    if log_path.exists():
        log_path.write_text("", encoding="utf-8")

    cmd = [str(uv4_path), "-f", str(project_path), "-o", str(log_path)]
    print(f"[exec] {' '.join(cmd)}", flush=True)
    try:
        proc = subprocess.Popen(cmd, cwd=str(REPO_ROOT))
    except OSError as exc:
        eprint(f"[错误] 启动 UV4.exe 失败: {exc}")
        return None, False

    start = time.monotonic()
    finished_seen_at: float | None = None
    grace_seconds = 2.0

    while True:
        rc = proc.poll()
        if rc is not None:
            return rc, False

        now = time.monotonic()
        if log_path.exists():
            text = read_text_compat(log_path)
            if "Flash Load finished at" in text:
                if finished_seen_at is None:
                    finished_seen_at = now
                elif now - finished_seen_at >= grace_seconds:
                    proc.terminate()
                    try:
                        proc.wait(timeout=3.0)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait(timeout=3.0)
                    return 0, True

        if now - start >= timeout:
            proc.terminate()
            try:
                proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=3.0)
            eprint(
                f"[错误] UV4.exe 执行超时（>{timeout:.0f}s），可能存在模态弹窗阻塞或硬件访问受限。\n"
                "请检查调试器连接、目标板供电，或在非沙盒权限下运行。"
            )
            return None, False

        time.sleep(0.2)


def flash_uv4(uv4_path: Path, project: str = "app") -> int:
    """使用 Keil UV4 下载固件并解析 flash_log.txt。"""
    if project == "bootloader":
        project_path = BOOTLOADER_PROJECT_PATH
        log_path = BOOTLOADER_FLASH_LOG
    else:
        project_path = DEFAULT_PROJECT_PATH
        log_path = DEFAULT_FLASH_LOG

    rc, terminated_after_finish = run_uv4_flash(
        uv4_path, log_path, timeout=60.0, project_path=project_path
    )
    if rc is None:
        return 2

    if not log_path.exists():
        eprint(f"[错误] 未生成烧录日志: {log_path} (UV4 退出码: {rc})")
        return rc if rc != 0 else 2

    log_text = read_text_compat(log_path)
    non_empty_lines = [line.strip() for line in log_text.splitlines() if line.strip()]

    print(f"\n=== 烧录日志摘要 (uv4 / {project}) ===", flush=True)
    for line in non_empty_lines:
        print(f"  {line}", flush=True)

    has_ok = ("Programming Done" in log_text) and ("Verify OK" in log_text)
    error_markers = (
        "Error:",
        "Flash Download failed",
        "Cannot Load",
        "Cannot Write to RAM",
        "Erase Failed",
        "Programming Failed",
        "Verify Failed",
        "No ULINK",
        "RDDI-DAP Error",
        "Could not stop",
        "No Cortex-M",
    )
    has_error = any(marker in log_text for marker in error_markers)

    if rc == 0 and has_ok and not has_error:
        note = "（UV4 完成后未自动关闭，已自动回收进程）" if terminated_after_finish else ""
        print(f"[烧录成功] 固件已写入并校验通过。{note}", flush=True)
        return 0

    eprint(f"[烧录失败] UV4 退出码={rc}, has_ok={has_ok}, has_error={has_error}")
    return rc if rc != 0 else 1


def find_volume_by_label(label: str) -> str | None:
    """按卷标查找盘符根路径（如 'G:\\\\'），仅使用 Windows API。"""
    kernel32 = ctypes.windll.kernel32
    get_volume_info = kernel32.GetVolumeInformationW
    get_volume_info.argtypes = [
        ctypes.c_wchar_p,
        ctypes.c_wchar_p,
        ctypes.c_uint32,
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.c_wchar_p,
        ctypes.c_uint32,
    ]
    get_volume_info.restype = ctypes.c_int

    drives = kernel32.GetLogicalDrives()
    for i in range(26):
        if not (drives & (1 << i)):
            continue
        root = f"{chr(ord('A') + i)}:\\"
        name = ctypes.create_unicode_buffer(256)
        fs_name = ctypes.create_unicode_buffer(256)
        serial = ctypes.c_uint32()
        max_len = ctypes.c_uint32()
        flags = ctypes.c_uint32()
        ok = get_volume_info(
            root,
            name,
            256,
            ctypes.byref(serial),
            ctypes.byref(max_len),
            ctypes.byref(flags),
            fs_name,
            256,
        )
        if ok and name.value.strip().upper() == label.upper():
            return root
    return None


def wait_for_volume(label: str, timeout_s: float) -> str | None:
    deadline = time.monotonic() + timeout_s
    reported = False
    while time.monotonic() < deadline:
        root = find_volume_by_label(label)
        if root:
            return root
        if not reported:
            print(f"[usb] 等待 {label} 盘出现...", flush=True)
            reported = True
        time.sleep(0.5)
    return None


def wait_for_volume_gone(label: str, timeout_s: float) -> bool:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if find_volume_by_label(label) is None:
            return True
        time.sleep(0.3)
    return False


def reboot_app_to_bootloader() -> bool:
    """通过 AA55 0x06 命令让 App 主动重启进 UF2。"""
    print("[usb] 通过 App AA55 0x06 命令触发重启...", flush=True)
    try:
        with CThermalClient(attach_session=False) as client:
            return client.reboot_to_bootloader()
    except Exception as exc:
        print(f"[usb] 触发失败（设备可能已不在 App 中）: {exc}")
        return False


def wait_for_app(timeout_s: float) -> dict | None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        try:
            with CThermalClient(attach_session=False) as client:
                return client.ping()
        except Exception:
            time.sleep(0.5)
    return None


def find_fromelf(uv4_path: Path) -> Path | None:
    candidates = [
        uv4_path.parent.parent / "ARM" / "ARMCLANG" / "bin" / "fromelf.exe",
        uv4_path.parent.parent / "ARM" / "ARMCC" / "bin" / "fromelf.exe",
    ]
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return None


def build_app_uf2(uv4_path: Path) -> Path | None:
    """编译 App -> fromelf 生成 bin -> uf2conv 生成 .uf2。"""
    rc = build_project(uv4_path, DEFAULT_PROJECT_PATH, DEFAULT_BUILD_LOG, False, False)
    if rc != 0:
        eprint("[usb] App 编译失败，无法生成 UF2。")
        return None

    fromelf = find_fromelf(uv4_path)
    if fromelf is None:
        eprint("[usb] 未找到 fromelf.exe（Keil ARMCLANG/ARMCC 目录）。")
        return None
    if not APP_AXF_PATH.exists():
        eprint(f"[usb] 未找到 App 可执行文件: {APP_AXF_PATH}")
        return None

    print(f"[usb] 生成 bin: {APP_BIN_PATH}", flush=True)
    result = subprocess.run(
        [str(fromelf), "--bin", "--output", str(APP_BIN_PATH), str(APP_AXF_PATH)],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
    )
    if result.returncode != 0 or not APP_BIN_PATH.exists():
        eprint(f"[usb] fromelf 失败: {result.stdout}{result.stderr}")
        return None

    import uf2conv

    try:
        blocks = uf2conv.bin_to_uf2(APP_BIN_PATH, APP_UF2_PATH)
    except uf2conv.Uf2Error as exc:
        eprint(f"[usb] UF2 生成失败: {exc}")
        return None
    print(f"[usb] 已生成 {APP_UF2_PATH}（{blocks} 块）", flush=True)
    return APP_UF2_PATH


def print_manual_uf2_steps() -> None:
    print("\n[提示] 未检测到 C-THERMAL 盘，请手动进入 UF2 模式：")
    print("  1. 长按电源键关机")
    print("  2. 按住滚轮中键不松")
    print("  3. 短按电源键开机")
    print("  4. 出现 C-THERMAL 盘后松开中键")


def flash_usb(uv4_path: Path, project: str, uf2_arg: str | None) -> int:
    """UF2 升级：触发重启 -> 等盘 -> 拷贝 .uf2 -> 等 App 回来并 ping。"""
    if project == "bootloader":
        eprint("[错误] Bootloader 自身只能通过 UV4/SWD 更新，USB 后端只支持 App。")
        return 2

    if uf2_arg:
        uf2_path = Path(uf2_arg).resolve()
        if not uf2_path.exists():
            eprint(f"[错误] 指定的 UF2 文件不存在: {uf2_path}")
            return 2
        print(f"[usb] 使用现成 UF2: {uf2_path}", flush=True)
    else:
        uf2_path = build_app_uf2(uv4_path)
        if uf2_path is None:
            return 2

    root = find_volume_by_label(UF2_VOLUME_LABEL)
    if root is None:
        reboot_app_to_bootloader()
        root = wait_for_volume(UF2_VOLUME_LABEL, UF2_MOUNT_WAIT_S)

    if root is None:
        print_manual_uf2_steps()
        return 1

    print(f"[usb] 找到 UF2 盘: {root}", flush=True)
    dest = Path(root) / uf2_path.name
    payload = uf2_path.read_bytes()
    print(f"[usb] 拷贝 {uf2_path.name} ({len(payload)} 字节) -> {dest}", flush=True)

    copy_error: OSError | None = None
    try:
        with open(dest, "wb") as handle:
            handle.write(payload)
            handle.flush()
            os.fsync(handle.fileno())
    except OSError as exc:
        # 设备写完最后一组块后约 250ms 自动复位，拷贝末尾可能报错，最终以 ping 为准
        copy_error = exc
        print(f"[usb] 拷贝过程设备已复位（可忽略）: {exc}", flush=True)

    wait_for_volume_gone(UF2_VOLUME_LABEL, 20.0)

    print("[usb] 等待 App 启动并响应 PING...", flush=True)
    info = wait_for_app(APP_RETURN_WAIT_S)
    if info is None:
        eprint("[usb] App 未在预期时间内恢复，请检查设备状态。")
        if copy_error is not None:
            eprint(f"  最后一次拷贝错误: {copy_error}")
        print_manual_uf2_steps()
        return 1

    print(
        f"[usb] 升级完成，App 已恢复: {info['width']}x{info['height']}, "
        f"版本 {info['version']}",
        flush=True,
    )
    return 0


def cmd_flash(args: argparse.Namespace) -> int:
    """执行固件烧录。"""
    if args.backend == "uv4":
        return flash_uv4(Path(args.uv4_path), args.project)
    if args.backend == "usb":
        return flash_usb(Path(args.uv4_path), args.project, args.uf2)
    print(f"[错误] 未知烧录后端: {args.backend}", file=sys.stderr)
    return 2


def cmd_ports(_args: argparse.Namespace) -> int:
    """列出当前所有可用串口并标注疑似调试器/串口芯片。"""
    _, list_ports = import_serial()
    if list_ports is None:
        return 2

    ports = sorted(list_ports.comports(), key=lambda p: p.device)
    if not ports:
        print("当前未检测到任何串口设备。")
        return 0

    print(f"检测到 {len(ports)} 个串口设备:")
    for port in ports:
        label, _ = classify_port(port.description or "", port.hwid or "")
        tag = f" [调试器/USB串口: {label}]" if label else ""
        print(f"  {port.device:<6} | {port.description}{tag}")
        print(f"           HWID: {port.hwid}")
    return 0


def find_vcp_port(list_ports_mod) -> str | None:
    """按设备 VID/PID 找到固件枚举出来的 USB 虚拟串口（CDC ACM）。"""
    for port in list_ports_mod.comports():
        if "VID:PID=FFE7:0721" in (port.hwid or "").upper():
            return port.device
    print(
        "[错误] 未找到 C-thermal 的 USB 虚拟串口，请确认设备已连接且固件已包含 CDC 功能。",
        file=sys.stderr,
    )
    return None


def resolve_monitor_port(args: argparse.Namespace) -> str | None:
    """--vcp 时按 VID/PID 选 USB 虚拟串口，否则沿用 --port / 自动匹配。"""
    if not getattr(args, "vcp", False):
        return args.port

    _, list_ports = import_serial()
    if list_ports is None:
        return None
    return find_vcp_port(list_ports)


def resolve_serial_port(requested_port: str | None, list_ports_mod) -> str | None:
    """解析或自动选择要监听的串口。"""
    if requested_port:
        return requested_port

    ports = sorted(list_ports_mod.comports(), key=lambda p: p.device)
    if not ports:
        print("[错误] 未检测到任何可用串口，请检查调试器/USB 连接或使用 --port 指定。", file=sys.stderr)
        return None

    if len(ports) == 1:
        sole = ports[0]
        print(f"[monitor] 自动选择唯一串口: {sole.device} ({sole.description})")
        return sole.device

    scored: list[tuple[int, str, object]] = []
    for port in ports:
        label, score = classify_port(port.description or "", port.hwid or "")
        if score > 0:
            scored.append((score, label or "USB串口", port))

    if scored:
        max_score = max(item[0] for item in scored)
        top_matches = [item for item in scored if item[0] == max_score]
        if len(top_matches) == 1:
            _, label, port = top_matches[0]
            print(f"[monitor] 自动选择最匹配串口: {port.device} ({port.description}, {label})")
            return port.device

    print("[错误] 存在多个串口且无法唯一自动匹配，请通过 --port 显式指定：", file=sys.stderr)
    for port in ports:
        label, _ = classify_port(port.description or "", port.hwid or "")
        tag = f" [{label}]" if label else ""
        print(f"  - {port.device}: {port.description}{tag}", file=sys.stderr)
    return None


def check_line_conditions(
    text: str,
    until_text: str | None,
    fail_patterns: Iterable[str],
) -> tuple[str, str] | None:
    """检查单行日志是否触发 fail-on 或 until 结束条件。"""
    for pattern in fail_patterns:
        if pattern and pattern in text:
            return ("fail", pattern)
    if until_text and until_text in text:
        return ("until", until_text)
    return None


def monitor_serial(
    port_name: str | None,
    baud: int,
    duration: float,
    until_text: str | None,
    fail_patterns: list[str],
    reset_dtr: bool,
) -> int:
    """打开串口并实时打印带时间戳的日志行。"""
    serial_mod, list_ports_mod = import_serial()
    if serial_mod is None or list_ports_mod is None:
        return 2

    target_port = resolve_serial_port(port_name, list_ports_mod)
    if not target_port:
        return 2

    if duration <= 0:
        print(f"[错误] --duration 必须大于 0，当前值: {duration}", file=sys.stderr)
        return 2

    print(
        f"[monitor] 打开 {target_port} @ {baud} bps, 监听 {duration:.1f}s"
        + (f", until={until_text!r}" if until_text else "")
        + (f", fail_on={fail_patterns}" if fail_patterns else "")
    )

    try:
        ser = serial_mod.Serial(port=target_port, baudrate=baud, timeout=0.05)
    except Exception as exc:
        print(f"[错误] 无法打开串口 {target_port}: {exc}", file=sys.stderr)
        return 2

    line_count = 0
    start = time.monotonic()
    deadline = start + duration
    status = "监听超时结束"
    exit_code = 0
    buffer = bytearray()

    try:
        if reset_dtr:
            try:
                ser.dtr = False
                time.sleep(0.05)
                ser.dtr = True
                print("[monitor] 已触发 DTR 复位脉冲。")
            except Exception as exc:
                print(f"[警告] DTR 复位不受当前驱动支持: {exc}", file=sys.stderr)

        while time.monotonic() < deadline:
            waiting = ser.in_waiting
            chunk = ser.read(waiting if waiting > 0 else 1)
            if not chunk:
                continue
            buffer.extend(chunk)

            while b"\n" in buffer:
                raw_line, _, rest = buffer.partition(b"\n")
                buffer = bytearray(rest)
                text = decode_serial_bytes(raw_line.rstrip(b"\r"))
                elapsed = time.monotonic() - start
                line_count += 1
                print(f"[+{elapsed:.2f}s] {text}", flush=True)

                matched = check_line_conditions(text, until_text, fail_patterns)
                if matched:
                    kind, token = matched
                    if kind == "fail":
                        status = f"命中失败关键字 {token!r}"
                        exit_code = 1
                    else:
                        status = f"命中目标关键字 {token!r} 提前结束"
                        exit_code = 0
                    return exit_code

        if buffer:
            text = decode_serial_bytes(bytes(buffer).rstrip(b"\r"))
            elapsed = time.monotonic() - start
            line_count += 1
            print(f"[+{elapsed:.2f}s] {text}", flush=True)
            matched = check_line_conditions(text, until_text, fail_patterns)
            if matched:
                kind, token = matched
                if kind == "fail":
                    status = f"命中失败关键字 {token!r}"
                    exit_code = 1
                else:
                    status = f"命中目标关键字 {token!r} 提前结束"
                    exit_code = 0

        if until_text and exit_code == 0 and status == "监听超时结束":
            status = f"监听超时（未匹配到 {until_text!r}）"
            exit_code = 1
        return exit_code

    except KeyboardInterrupt:
        status = "用户中断 (Ctrl+C)"
        exit_code = 130
        return exit_code
    finally:
        ser.close()
        total_elapsed = time.monotonic() - start
        print(f"[monitor] 汇总: 共捕获 {line_count} 行, 耗时 {total_elapsed:.2f}s, 状态: {status}")


def cmd_monitor(args: argparse.Namespace) -> int:
    """串口监视子命令入口。"""
    port = resolve_monitor_port(args)
    if port is None and getattr(args, "vcp", False):
        return 2
    return monitor_serial(
        port_name=port,
        baud=args.baud,
        duration=args.duration,
        until_text=args.until,
        fail_patterns=args.fail_on or [],
        reset_dtr=args.reset_dtr,
    )


def cmd_run(args: argparse.Namespace) -> int:
    """一键执行 build -> flash -> monitor。"""
    if not args.skip_build:
        build_rc = cmd_build(args)
        if build_rc != 0:
            eprint("[run] 编译阶段失败，中止后续烧录与监视。")
            return build_rc
    else:
        print("[run] 已跳过编译阶段 (--skip-build).", flush=True)

    flash_rc = cmd_flash(args)
    if flash_rc != 0:
        eprint("[run] 烧录阶段失败，中止串口监视。")
        return flash_rc

    port = resolve_monitor_port(args)
    if port is None and getattr(args, "vcp", False):
        return 2
    return monitor_serial(
        port_name=port,
        baud=args.baud,
        duration=args.duration,
        until_text=args.until,
        fail_patterns=args.fail_on or [],
        reset_dtr=args.reset_dtr,
    )


# =====================================================================
# USB CLI 协议动作实现 (通过 CThermalClient SDK)
# =====================================================================


def cmd_ping(_args: argparse.Namespace) -> int:
    try:
        with CThermalClient() as client:
            info = client.ping()
            print("=== C-thermal 设备连接成功 (PING) ===")
            print(f"  分辨率     : {info['width']} x {info['height']}")
            print(f"  像素格式   : 0x{info['pixel_format']:02X} (RGB565 SWAP)")
            print(f"  固件版本   : v{info['version']}")
            return 0
    except Exception as exc:
        eprint(f"[错误] PING 失败: {exc}")
        return 1


def cmd_key(args: argparse.Namespace) -> int:
    try:
        with CThermalClient() as client:
            if args.seq:
                print(f"[key] 执行自动化序列: {args.seq}")
                client.run_sequence(args.seq)
                return 0

            if not args.key_name:
                eprint("[错误] 请指定按键名称（left, right, enter/up, power/snap）或使用 --seq。")
                return 2

            print(f"[key] 发送按键 {args.key_name}, count={args.count}, hold={args.hold}ms, interval={args.interval}ms")
            client.press_key(args.key_name, count=args.count, hold_ms=args.hold, interval_ms=args.interval)
            return 0
    except Exception as exc:
        eprint(f"[错误] 按键模拟失败: {exc}")
        return 1


def run_live_preview(client: CThermalClient, fps_limit: float) -> int:
    """打开实时预览窗口（优先 OpenCV cv2，其次 Tkinter）。"""
    try:
        import cv2  # type: ignore
        import numpy as np  # type: ignore
        use_cv2 = True
    except ImportError:
        use_cv2 = False

    if use_cv2:
        print("[preview] 使用 OpenCV 实时预览窗口。按 ESC 或 q 退出，方向键/回车/空格直接映射为设备按键。")
        print("[preview] 受 USB 全速带宽限制，320x240 原始画面通常 5~7 fps。")
        cv2.namedWindow("C-thermal Live", cv2.WINDOW_NORMAL)
        cv2.resizeWindow("C-thermal Live", 640, 480)
        interval_s = 0.0 if fps_limit <= 0 else 1.0 / max(1.0, fps_limit)
        consecutive_errors = 0
        fps_frames = 0
        fps_t0 = time.time()

        try:
            while True:
                t_start = time.time()
                try:
                    frame_bgr = client.get_screen_array(bgr=True)
                    if frame_bgr is None:
                        rgb_bytes = client.get_screen_rgb()
                        frame_np = np.frombuffer(rgb_bytes, dtype=np.uint8).reshape((240, 320, 3))
                        frame_bgr = cv2.cvtColor(frame_np, cv2.COLOR_RGB2BGR)
                    consecutive_errors = 0
                    frame_big = cv2.resize(frame_bgr, (640, 480), interpolation=cv2.INTER_NEAREST)
                    cv2.imshow("C-thermal Live", frame_big)

                    fps_frames += 1
                    now = time.time()
                    if now - fps_t0 >= 1.0:
                        fps_value = fps_frames / (now - fps_t0)
                        cv2.setWindowTitle("C-thermal Live", f"C-thermal Live  {fps_value:.1f} fps")
                        fps_frames = 0
                        fps_t0 = now
                except Exception as exc:
                    consecutive_errors += 1
                    eprint(f"[warn] 屏幕读取异常 ({consecutive_errors}/5): {exc}")
                    if consecutive_errors >= 5:
                        raise
                    client.transport.flush_pipes((0x85, 0x86))
                    if consecutive_errors >= 2:
                        client.close()
                        time.sleep(0.1)
                        if not client.open():
                            raise RuntimeError("重新打开设备失败。")
                    else:
                        time.sleep(0.05)

                key = cv2.waitKey(1) & 0xFF
                if key == 27 or key == ord('q'):
                    break
                try:
                    window_visible = cv2.getWindowProperty("C-thermal Live", cv2.WND_PROP_VISIBLE) >= 1
                except cv2.error:
                    window_visible = False
                if not window_visible:
                    break
                if key == 81 or key == ord('a'):
                    client.press_key("left", 1, 60, 0)
                elif key == 83 or key == ord('d'):
                    client.press_key("right", 1, 60, 0)
                elif key == 13 or key == ord('w'):
                    client.press_key("enter", 1, 60, 0)
                elif key == 32 or key == ord('s'):
                    client.press_key("power", 1, 60, 0)

                if interval_s > 0:
                    elapsed = time.time() - t_start
                    if elapsed < interval_s:
                        time.sleep(interval_s - elapsed)
        except KeyboardInterrupt:
            pass
        finally:
            cv2.destroyAllWindows()
        return 0
    else:
        try:
            import tkinter as tk
            from PIL import Image, ImageTk
        except ImportError:
            eprint("[错误] 实时预览需要安装 OpenCV (`pip install opencv-python`) 或 Pillow/Tkinter。")
            return 2

        print("[preview] 使用 Tkinter 实时预览窗口。")
        root = tk.Tk()
        root.title("C-thermal Live Preview")
        canvas = tk.Canvas(root, width=640, height=480)
        canvas.pack()
        canvas_image = canvas.create_image(0, 0, anchor=tk.NW)

        def on_key_press(event):
            if event.keysym in ("Left", "a"):
                client.press_key("left", 1, 60, 0)
            elif event.keysym in ("Right", "d"):
                client.press_key("right", 1, 60, 0)
            elif event.keysym in ("Return", "Up", "w"):
                client.press_key("enter", 1, 60, 0)
            elif event.keysym in ("space", "s"):
                client.press_key("power", 1, 60, 0)

        root.bind("<Key>", on_key_press)
        running = True
        consecutive_errors = 0
        fps_frames = 0
        fps_t0 = time.time()

        def on_close():
            nonlocal running
            running = False
            root.destroy()

        root.protocol("WM_DELETE_WINDOW", on_close)

        def update_loop():
            nonlocal consecutive_errors, fps_frames, fps_t0
            if not running:
                return
            try:
                img = client.get_screen_image()
                if img:
                    img_big = img.resize((640, 480), Image.NEAREST)
                    photo = ImageTk.PhotoImage(img_big)
                    canvas.itemconfigure(canvas_image, image=photo)
                    canvas.image = photo  # type: ignore

                    consecutive_errors = 0
                    fps_frames += 1
                    now = time.time()
                    if now - fps_t0 >= 1.0:
                        root.title(f"C-thermal Live Preview  {fps_frames / (now - fps_t0):.1f} fps")
                        fps_frames = 0
                        fps_t0 = now
            except Exception as exc:
                consecutive_errors += 1
                eprint(f"[warn] 屏幕读取异常 ({consecutive_errors}/3): {exc}")
                if consecutive_errors >= 3:
                    consecutive_errors = 0
                    client.close()
                    time.sleep(0.1)
                    client.open()
            root.after(1, update_loop)

        root.after(100, update_loop)
        root.mainloop()
        return 0


def cmd_screen(args: argparse.Namespace) -> int:
    try:
        with CThermalClient() as client:
            if args.ascii:
                print(client.render_ascii_screen())

            if args.view:
                return run_live_preview(client, args.fps)

            client.save_screenshot(args.output)
            print(f"[screen] 屏幕截图已成功保存至: {args.output}")
            return 0
    except Exception as exc:
        eprint(f"[错误] 屏幕操作失败: {exc}")
        return 1


def cmd_config(args: argparse.Namespace) -> int:
    try:
        with CThermalClient() as client:
            is_set_action = any([
                args.show_max is not None,
                args.show_min is not None,
                args.show_center is not None,
                args.show_histogram is not None,
                args.style is not None,
                args.fps is not None,
                args.fps_index is not None,
                args.date is not None,
                args.time is not None,
                args.sync_time,
                args.backlight is not None,
                args.emissivity is not None,
                args.language is not None,
                args.reset,
            ])

            if is_set_action:
                client.update_settings(
                    show_max=args.show_max,
                    show_min=args.show_min,
                    show_center=args.show_center,
                    show_histogram=args.show_histogram,
                    style=args.style,
                    fps=args.fps,
                    fps_index=args.fps_index,
                    date=args.date,
                    time=args.time,
                    sync_time=args.sync_time,
                    backlight=args.backlight,
                    emissivity=args.emissivity,
                    language=args.language,
                    reset=args.reset,
                )
                print("[config] 所有参数已成功写入设备。")

            st = client.get_settings()
            style_inv_map = {0: "铁红 (Iron)", 1: "彩虹 (Rainbow)", 2: "白热 (White Hot)", 3: "黑热 (Black Hot)"}
            lang_inv_map = {0: "English (en)", 1: "简体中文 (zh)"}

            print("\n=== C-thermal 设备当前配置 (SETTINGS) ===")
            print(f"  最高温标记 (Max)   : {'开启 (ON)' if st['show_max'] else '关闭 (OFF)'}")
            print(f"  最低温标记 (Min)   : {'开启 (ON)' if st['show_min'] else '关闭 (OFF)'}")
            print(f"  中心温标记 (Center): {'开启 (ON)' if st['show_center'] else '关闭 (OFF)'}")
            print(f"  直方图UI (Hist)    : {'开启 (ON)' if st['show_histogram'] else '关闭 (OFF)'}")
            print(f"  伪彩样式 (Style)   : {style_inv_map.get(st['style'], st['style'])}")
            print(f"  刷新率 (FPS)       : {st['fps_value']} FPS")
            print(f"  设备 RTC 日期时间  : {st['datetime']}")
            print(f"  背光亮度 (Backlit) : {st['backlight']} / 1000")
            print(f"  辐射率 (Emissivity): {st['emissivity']:.2f}")
            print(f"  系统语言 (Language): {lang_inv_map.get(st['language'], st['language'])}")
            return 0
    except Exception as exc:
        eprint(f"[错误] 参数读写失败: {exc}")
        return 1


# =====================================================================
# CLI 参数解析器配置
# =====================================================================

def add_build_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--rebuild", action="store_true", help="使用 -r 全量重新编译")
    parser.add_argument(
        "--project",
        choices=("app", "bootloader", "all"),
        default="app",
        help="编译目标 (默认: app；all = 先 Bootloader 后 App)",
    )
    parser.add_argument(
        "--uv4-path",
        default=str(DEFAULT_UV4_PATH),
        help=f"Keil UV4.exe 路径 (默认: {DEFAULT_UV4_PATH})",
    )
    parser.add_argument(
        "--allow-warnings",
        action="store_true",
        help="允许编译存在 Warning 时仍返回 0",
    )


def add_flash_args(
    parser: argparse.ArgumentParser, include_uv4_path: bool = True, include_project: bool = True
) -> None:
    parser.add_argument(
        "--backend",
        choices=("uv4", "usb"),
        default="uv4",
        help="烧录后端 (默认: uv4；usb = UF2 拖拽升级)",
    )
    if include_project:
        parser.add_argument(
            "--project",
            choices=("app", "bootloader"),
            default="app",
            help="uv4 烧录的工程 (默认: app)",
        )
    if include_uv4_path:
        parser.add_argument(
            "--uv4-path",
            default=str(DEFAULT_UV4_PATH),
            help=f"Keil UV4.exe 路径 (默认: {DEFAULT_UV4_PATH})",
        )
    parser.add_argument(
        "--uf2",
        default=None,
        help="USB 后端直接使用现成 .uf2（省略时自动编译 App 并生成）",
    )


def add_monitor_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--port", default=None, help="串口设备名（如 COM5）；省略时自动匹配")
    parser.add_argument(
        "--vcp",
        action="store_true",
        help="改为监听固件的 USB 虚拟串口（按 VID:PID=FFE7:0721 匹配）",
    )
    parser.add_argument("--baud", type=int, default=115200, help="串口波特率 (默认: 115200)")
    parser.add_argument(
        "--duration",
        type=float,
        default=5.0,
        help="最大监听时长（秒，默认: 5.0）",
    )
    parser.add_argument("--until", default=None, help="匹配到指定字符串时提前成功退出")
    parser.add_argument(
        "--fail-on",
        action="append",
        default=None,
        help="匹配到指定错误字符串（如 [Error]）时立即失败退出，可多次指定",
    )
    parser.add_argument("--reset-dtr", action="store_true", help="打开串口后发送 DTR 复位脉冲")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="cthermal.py",
        description="C-thermal 固件 AI 辅助构建、烧录与 USB/串口调试工具",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    # 1. build
    p_build = subparsers.add_parser("build", help="使用 Keil UV4 编译工程并输出精简摘要")
    add_build_args(p_build)
    p_build.set_defaults(func=cmd_build)

    # 2. flash
    p_flash = subparsers.add_parser("flash", help="烧录固件至目标板")
    add_flash_args(p_flash, include_uv4_path=True)
    p_flash.set_defaults(func=cmd_flash)

    # 3. ports
    p_ports = subparsers.add_parser("ports", help="列出当前可用串口并标注调试器/串口芯片")
    p_ports.set_defaults(func=cmd_ports)

    # 4. monitor
    p_monitor = subparsers.add_parser("monitor", help="监听串口日志并支持关键字判定")
    add_monitor_args(p_monitor)
    p_monitor.set_defaults(func=cmd_monitor)

    # 5. run
    p_run = subparsers.add_parser("run", help="一键执行 build -> flash -> monitor")
    p_run.add_argument("--skip-build", action="store_true", help="跳过编译，直接烧录并监视")
    add_build_args(p_run)
    add_flash_args(p_run, include_uv4_path=False, include_project=False)
    add_monitor_args(p_run)
    p_run.set_defaults(func=cmd_run)

    # 6. ping (USB WinUSB)
    p_ping = subparsers.add_parser("ping", help="通过 USB WinUSB 检测固件连接状态与版本分辨率")
    p_ping.set_defaults(func=cmd_ping)

    # 7. key (模拟按键与自动化测试序列)
    p_key = subparsers.add_parser("key", help="通过 USB WinUSB 模拟按键或执行自动化测试脚本序列")
    p_key.add_argument("key_name", nargs="?", default=None, help="按键名称: left, right, enter(up), power(snap)")
    p_key.add_argument("--count", type=int, default=1, help="重复按键次数 (默认: 1)")
    p_key.add_argument("--hold", type=int, default=60, help="按住按键时长毫秒 (默认: 60ms)")
    p_key.add_argument("--interval", type=int, default=150, help="多次按键间隔毫秒 (默认: 150ms)")
    p_key.add_argument("--seq", default=None, help="自动化测试序列脚本，例如: 'enter,wait:600,right,shot:test.png'")
    p_key.set_defaults(func=cmd_key)

    # 8. screen (查看屏幕实际情况与实时预览)
    p_screen = subparsers.add_parser("screen", help="通过 USB WinUSB 获取设备屏幕截图、ASCII 预览或实时交互窗口")
    p_screen.add_argument("-o", "--output", default="screen.png", help="保存截图路径 (默认: screen.png)")
    p_screen.add_argument("--view", "--live", action="store_true", help="打开实时屏幕预览与键盘映射窗口")
    p_screen.add_argument("--fps", type=float, default=0.0, help="实时预览限速，0 表示不限速 (默认: 0)")
    p_screen.add_argument("--ascii", action="store_true", help="在终端用 ANSI 半块字符打印缩略屏幕画面")
    p_screen.set_defaults(func=cmd_screen)

    # 9. config (查看与设置内部参数)
    p_config = subparsers.add_parser("config", help="通过 USB WinUSB 读取或设置设备内部参数与 RTC 时间")
    p_config.add_argument("action", nargs="?", default=None, choices=("get", "set"), help="操作类型 (可选 get 或 set)")
    p_config.add_argument("--show-max", default=None, help="最高温标记开关 on/off/1/0")
    p_config.add_argument("--show-min", default=None, help="最低温标记开关 on/off/1/0")
    p_config.add_argument("--show-center", default=None, help="中心温标记开关 on/off/1/0")
    p_config.add_argument("--show-histogram", default=None, help="直方图UI开关 on/off/1/0")
    p_config.add_argument("--style", default=None, help="伪彩样式 iron/rainbow/white_hot/black_hot 或 0..3")
    p_config.add_argument("--fps", default=None, help="刷新率数值 0.5, 1, 2, 4, 8, 16, 32, 64")
    p_config.add_argument("--fps-index", type=int, default=None, help="刷新率索引 0..7")
    p_config.add_argument("--date", default=None, help="设备日期 YYYY-MM-DD")
    p_config.add_argument("--time", default=None, help="设备时间 HH:MM")
    p_config.add_argument("--sync-time", action="store_true", help="自动将电脑当前系统日期时间同步到设备 RTC")
    p_config.add_argument("--backlight", type=int, default=None, help="背光亮度 0..1000")
    p_config.add_argument("--emissivity", type=float, default=None, help="辐射率发射率 0.05..1.0")
    p_config.add_argument("--language", default=None, help="系统语言 en/zh 或 0/1")
    p_config.add_argument("--reset", action="store_true", help="恢复出厂默认设置")
    p_config.set_defaults(func=cmd_config)

    return parser


def main(argv: list[str] | None = None) -> int:
    configure_console_encoding()
    parser = build_parser()
    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
