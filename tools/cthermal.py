#!/usr/bin/env python3
"""C-thermal AI 烧录与调试 CLI 工具。

支持 Keil MDK 构建 (build)、固件烧录 (flash)、串口枚举 (ports)、
串口监视 (monitor) 以及一键构建烧录监视 (run)。
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Iterable

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_UV4_PATH = Path(r"C:\Program Files\Keil_v5\UV4\UV4.exe")
DEFAULT_PROJECT_PATH = REPO_ROOT / "mdk_v5" / "thermal_camera.uvprojx"
DEFAULT_BUILD_LOG = REPO_ROOT / "mdk_v5" / "build_log.txt"
DEFAULT_FLASH_LOG = REPO_ROOT / "mdk_v5" / "flash_log.txt"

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


def run_uv4(uv4_path: Path, args: list[str], timeout: float | None = None) -> int | None:
    """调用 Keil UV4.exe 并返回退出码。"""
    if not uv4_path.exists():
        print(f"[错误] 未找到 Keil UV4.exe: {uv4_path}", file=sys.stderr)
        print("可通过 --uv4-path 参数指定正确的 UV4.exe 路径。", file=sys.stderr)
        return None
    if not DEFAULT_PROJECT_PATH.exists():
        print(f"[错误] 未找到 Keil 工程文件: {DEFAULT_PROJECT_PATH}", file=sys.stderr)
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


def cmd_build(args: argparse.Namespace) -> int:
    """执行 Keil 编译并解析 build_log.txt 输出精简摘要。"""
    uv4_path = Path(args.uv4_path)
    build_flag = "-r" if args.rebuild else "-b"
    log_path = DEFAULT_BUILD_LOG

    rc = run_uv4(
        uv4_path,
        [build_flag, str(DEFAULT_PROJECT_PATH), "-j0", "-o", str(log_path)],
        timeout=180.0,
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

    print("\n=== 编译结果摘要 ===")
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
        if warnings_count > 0 and not args.allow_warnings:
            print("[失败] 存在编译警告（可使用 --allow-warnings 放宽限制）。", file=sys.stderr)
            return rc if rc != 0 else 1
        if rc >= 2:
            return rc
        return 0

    if rc == 0:
        return 0
    if rc == 1 and args.allow_warnings:
        return 0
    return rc


def run_uv4_flash(uv4_path: Path, log_path: Path, timeout: float = 60.0) -> tuple[int | None, bool]:
    """调用 UV4 -f 烧录固件；若日志已显示完成但 GUI 未退出，短时宽限后回收进程。"""
    if not uv4_path.exists():
        eprint(f"[错误] 未找到 Keil UV4.exe: {uv4_path}")
        eprint("可通过 --uv4-path 参数指定正确的 UV4.exe 路径。")
        return None, False
    if not DEFAULT_PROJECT_PATH.exists():
        eprint(f"[错误] 未找到 Keil 工程文件: {DEFAULT_PROJECT_PATH}")
        return None, False

    if log_path.exists():
        log_path.write_text("", encoding="utf-8")

    # 注意：UV4 -f 携带 -j0 会导致 CMSIS-DAP 擦除失败，仅构建命令使用 -j0
    cmd = [str(uv4_path), "-f", str(DEFAULT_PROJECT_PATH), "-o", str(log_path)]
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


def flash_uv4(uv4_path: Path) -> int:
    """使用 Keil UV4 下载固件并解析 flash_log.txt。"""
    log_path = DEFAULT_FLASH_LOG
    rc, terminated_after_finish = run_uv4_flash(uv4_path, log_path, timeout=60.0)
    if rc is None:
        return 2

    if not log_path.exists():
        eprint(f"[错误] 未生成烧录日志: {log_path} (UV4 退出码: {rc})")
        return rc if rc != 0 else 2

    log_text = read_text_compat(log_path)
    non_empty_lines = [line.strip() for line in log_text.splitlines() if line.strip()]

    print("\n=== 烧录日志摘要 (uv4) ===", flush=True)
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


def flash_usb(vid: str, pid: str, bin_path: str | None) -> int:
    """预留的 USB Bootloader 烧录后端骨架。"""
    print("\n=== USB 烧录后端 (预留接口) ===")
    print(f"  目标 VID:PID : {vid}:{pid}")
    print(f"  固件路径     : {bin_path or '(未指定，后续默认关联构建产物 .bin)'}")
    print("[提示] USB Bootloader 烧录通道尚未接入，当前为预留接口，待后续 USB Bootloader 完善后实现。")
    return 2


def cmd_flash(args: argparse.Namespace) -> int:
    """执行固件烧录。"""
    if args.backend == "uv4":
        return flash_uv4(Path(args.uv4_path))
    if args.backend == "usb":
        return flash_usb(args.vid, args.pid, args.bin)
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
                print(f"[警告] DTR 复位操作不受当前驱动支持: {exc}", file=sys.stderr)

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
    return monitor_serial(
        port_name=args.port,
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
        print("[run] 已跳过编译阶段 (--skip-build)。", flush=True)

    flash_rc = cmd_flash(args)
    if flash_rc != 0:
        eprint("[run] 烧录阶段失败，中止串口监视。")
        return flash_rc

    return monitor_serial(
        port_name=args.port,
        baud=args.baud,
        duration=args.duration,
        until_text=args.until,
        fail_patterns=args.fail_on or [],
        reset_dtr=args.reset_dtr,
    )


def add_build_args(parser: argparse.ArgumentParser) -> None:
    """注册编译相关参数。"""
    parser.add_argument("--rebuild", action="store_true", help="使用 -r 全量重新编译")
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


def add_flash_args(parser: argparse.ArgumentParser, include_uv4_path: bool = True) -> None:
    """注册烧录相关参数。"""
    parser.add_argument(
        "--backend",
        choices=("uv4", "usb"),
        default="uv4",
        help="烧录后端 (默认: uv4)",
    )
    if include_uv4_path:
        parser.add_argument(
            "--uv4-path",
            default=str(DEFAULT_UV4_PATH),
            help=f"Keil UV4.exe 路径 (默认: {DEFAULT_UV4_PATH})",
        )
    parser.add_argument("--vid", default="0x2E3C", help="USB Bootloader 设备 VID (预留)")
    parser.add_argument("--pid", default="0xDF11", help="USB Bootloader 设备 PID (预留)")
    parser.add_argument("--bin", default=None, help="USB Bootloader 烧录固件路径 (预留)")


def add_monitor_args(parser: argparse.ArgumentParser) -> None:
    """注册串口监视相关参数。"""
    parser.add_argument("--port", default=None, help="串口设备名（如 COM5）；省略时自动匹配")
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
    """构建顶层 CLI 参数解析器。"""
    parser = argparse.ArgumentParser(
        prog="cthermal.py",
        description="C-thermal 固件 AI 辅助构建、烧录与串口调试工具",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    p_build = subparsers.add_parser("build", help="使用 Keil UV4 编译工程并输出精简摘要")
    add_build_args(p_build)
    p_build.set_defaults(func=cmd_build)

    p_flash = subparsers.add_parser("flash", help="烧录固件至目标板")
    add_flash_args(p_flash, include_uv4_path=True)
    p_flash.set_defaults(func=cmd_flash)

    p_ports = subparsers.add_parser("ports", help="列出当前可用串口并标注调试器/串口芯片")
    p_ports.set_defaults(func=cmd_ports)

    p_monitor = subparsers.add_parser("monitor", help="监听串口日志并支持关键字判定")
    add_monitor_args(p_monitor)
    p_monitor.set_defaults(func=cmd_monitor)

    p_run = subparsers.add_parser("run", help="一键执行 build -> flash -> monitor")
    p_run.add_argument("--skip-build", action="store_true", help="跳过编译，直接烧录并监视")
    add_build_args(p_run)
    add_flash_args(p_run, include_uv4_path=False)
    add_monitor_args(p_run)
    p_run.set_defaults(func=cmd_run)

    return parser


def main(argv: list[str] | None = None) -> int:
    configure_console_encoding()
    parser = build_parser()
    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
