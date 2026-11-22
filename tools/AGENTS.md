# AGENTS.md（tools/）

本文件只约束 `tools/` 下的 PC 端配套工具；固件的编码原则、构建与测试仍以仓库根目录的 [AGENTS.md](../AGENTS.md) 为准。

## 目录内容

本目录是独立纯 Go（`CGO_ENABLED=0`）工具模块（`module cthermal-tools`），无需 Python 或 `pyserial`/`Pillow` 即可编译与运行（仅 `gen_boot_font.py` 仍保留用于 Bootloader 字体生成）：

| 路径 | 作用 |
|---|---|
| `cthermal/` | 统一总入口 CLI 源码，编译产物为 `tools/cthermal.exe`（已写入 `.gitignore`） |
| `internal/transport/` | 纯 Go WinUSB 传输层与 EP0 `0x18` 会话心跳（对应固件 `src/usb_protocol.*`） |
| `internal/protocol/` | `AA55` 协议编解码、设备客户端、参数与 RGB565 截图转换 |
| `internal/uf2/` | 向量表校验、`.bin` 转 `.uf2` 与 `C-THERMAL` 盘升级流程 |
| `internal/serial/` | 纯 Go Win32 串口枚举、CDC VCP 自动匹配与串口日志监听 |
| `internal/keil/` | Keil `UV4.exe` 编译、`fromelf` 导出与 `UV4 -f` 烧录封装 |
| `internal/usbsniff/` | USB 总线抓包与 `AA55`/MSC 协议解码（USBPcap + tshark） |
| `internal/photo/` | BMP 尾部 `CTH1` 温度数据解析、元数据读取与 CSV 导出 |
| `gen_boot_font.py` | Bootloader ASCII 字库生成脚本（仅重生成字库时偶发使用） |
| `blender/export_bocchi.py` | 从 `assets/波奇.blend` 导出关于页 3D 团子网格 `src/UI/settings_page/bocchi_model.h`（需 Blender） |
| `assets/波奇.blend` | 关于页 3D 团子的 Blender 源文件；仅资产生成用，不参与固件构建 |

### 编译与测试 Go 工具

```powershell
# 编译 tools/cthermal.exe（纯 Go，零 CGO）
$env:CGO_ENABLED='0'
go build -C tools -o cthermal.exe ./cthermal

# 静态检查与单元测试
go vet -C tools ./...
go test -C tools ./...
```

日常可直接运行 `tools\cthermal.exe <command>`；临时免编译运行也可用 `go run -C tools ./cthermal <command>`。

## 环境诊断（`cthermal doctor`）

联机或排查构建问题前先跑一次，避免逐项试错：

```powershell
tools\cthermal.exe doctor
```

一次检查仓库路径、App/Bootloader 工程、`UV4.exe`/`fromelf.exe`、最近一次编译日志摘要、WinUSB 设备（含版本/分辨率）、可能占用设备的进程，以及 VID `FFE7` 的虚拟串口。输出 `[OK]/[WARN]/[FAIL]`，有 FAIL 时返回 1。

- 设备被占用时（`Access is denied`），`ping`/`key`/`screen`/`config` 会直接列出可能的占用进程（`cthermal.exe`、C-thermal Studio 等）、`Stop-Process` 释放命令，以及 `pnputil /restart-device` 的实例 ID。
- 同一台 WinUSB 设备同一时刻只允许一个句柄；真机 `go test` 用 `-p 1` 串行跑，避免多个包互抢。

## 照片温度数据（`cthermal photo`）

固件保存的 32×24 BMP 照片在 2358 字节 BMP 本体之后追加 1536 字节温度载荷与 40 字节 `CTH1` trailer：

- 载荷为 768 个 int16 小端，单位 0.01°C，行主序 32 列 × 24 行，row 0 对应画面顶部（与 BMP 自底向上的像素行序相反）；`-32768` 表示无效像素。
- trailer 记录 magic/version/kind/宽高/载荷长度、CRC-32/ISO-HDLC（仅覆盖载荷）、seq、Ta、量程、伪彩、flags 与辐射率。

常用命令：

- **查看元数据**：`tools\cthermal.exe photo <文件.bmp>`，打印尺寸、seq、Ta raw/used、量程、palette、flags 与 CRC 校验结果。
- **导出 CSV**：`tools\cthermal.exe photo <文件.bmp> -o temps.csv`，表头 `row,col,temp_c`，共 24 行 × 32 列，无效像素留空、有效温度保留两位小数。
- 没有 `CTH1` 尾部的普通 BMP 会提示 `无温度数据（普通 BMP）` 并返回 2；尾部 magic 正确但字段或 CRC 不合法时按损坏报错并返回 1。

格式常量与校验实现在 `internal/photo/photo.go`。

## 固件编译与烧录

固件分两级：`bootloader/`（`0x08000000`，64KB）与 App（`0x08010000`）。`tools\cthermal.exe` 已支持两者。烧录一律先试 USB UF2，失败后再改用烧录器；Bootloader 没有 USB 升级通道，只能走烧录器：

- **编译**：`tools\cthermal.exe build --project {app,bootloader,all}`，Bootloader 工程固定在 `bootloader\mdk_v5\bootloader.uvprojx`，日志同名目录下 `build_log.txt`。
- **USB 烧录 App（首选）**：`tools\cthermal.exe flash --backend usb`（可加 `--uf2 <文件>` 跳过编译）。`--backend` 默认值是 `uv4`，走 USB 必须显式传参。流程：编译 App → `fromelf` 生成 `mdk_v5/objects/thermal_camera.bin` → 生成 `.uf2` → 按卷标找 `C-THERMAL` 盘（没有就发 `AA 55 06` 让 App 重启进 Bootloader，约 20s）→ 拷贝并 `Sync` → 等盘消失 → 轮询 `ping`（约 30s）。
- **手动生成 UF2**：`tools\cthermal.exe uf2 [-o <out.uf2>] <in.bin>`。
- **烧录器（SWD）兜底**：USB 烧录失败（找不到 `C-THERMAL` 盘、拷贝失败或烧录后 `ping` 不通）时执行 `tools\cthermal.exe flash --backend uv4 --project {app,bootloader}`；DAPLink 等可在 Keil 中使用的 SWD 烧录器只擦除 hex 覆盖的扇区，先烧 Bootloader 再烧 App 不会互相覆盖。
- 拷贝末尾设备可能已复位，`cthermal.exe` 会容忍写入末端错误，最终以 `ping` 成功为准。找不到盘时会打印手动按键步骤（长按电源关机 → 按住滚轮中键 → 短按电源开机）；仍不成功再走烧录器。

## USB 虚拟串口与会话

固件把 CDC ACM 虚拟串口和 UVC/MSC/WinUSB 一起做成复合设备（VID:PID = FFE7:0721）。

- **看固件日志**：`tools\cthermal.exe monitor --vcp`（按 VID:PID 匹配到 CDC 串口，免去 `--port COMx`）。打开串口时固件会同时把 `printf` 日志镜像到这个端口；未打开前日志不进缓冲，不占总线。
- **状态栏 USB 图标**：显示条件是"虚拟串口被主机打开（DTR 置位）"或"SDK 会话在线"，与是否插着 USB 线无关。
- **会话握手**（`WinUSBTransport` 内部完成，走 EP0 厂商请求 `bRequest = 0x18`，不占用 bulk 控制管道）：`wValue` 1 = attach、2 = keepalive（每秒一次）、0 = detach；固件 3 秒收不到心跳按掉线处理，上位机异常退出后图标会自动熄灭。

## USB 抓包调试

固件与上位机的真实总线流量用 `tools\cthermal.exe sniff`（USBPcap + Wireshark/tshark）抓取并按 `AA55` 协议解码，比 SDK 层日志更可信：能看到端点、长度、字节序与往返耗时。

- **抓包 + 解码**：`tools\cthermal.exe sniff capture --run "tools\cthermal.exe ping"`，抓完自动打印事务表；加 `--hex` 看原始字节，加 `--json` 供程序处理。
- **离线复看**：`tools\cthermal.exe sniff decode tools\usb_cap_<时间戳>.pcap --hex`。
- **定位总线**：`tools\cthermal.exe sniff hubs`，列出各根集线器上的设备 VID。
- **协议字段**以 `src/usb_protocol.c` 为准：`AA 55 | cmd | ...`；请求走端点 `0x05`、应答走 `0x85`、截屏分块数据走 `0x86`。

已知约束（踩过的坑，别重复踩）：

- USBPcap 驱动只允许管理员打开控制设备，`sniff capture` / `sniff hubs` 会自动静默提权（本机 UAC 为 `ConsentPromptBehaviorAdmin=0`）；`sniff decode` 不需要提权。
- `dumpcap -D` 列不出 USBPcap 接口、`dumpcap -i \\.\USBPcapN` 会报 error 123，原因是它不自提权；抓包请始终走 `tools\cthermal.exe sniff`（内部调用 `USBPcapCMD.exe`）。
- 抓包默认 snaplen 65535：设小于 30720 会把屏幕分块截断，长度校验会误报“不匹配”。
- 抓出的 pcap 默认落在 `tools/usb_cap_<时间戳>.pcap`（已在 `.gitignore` 中忽略）；单次可能几十 MB 以上，用完及时清理。
- 设备是复合设备（UVC + Mass Storage + WinUSB），同一 USB 地址上的 31 字节 OUT / 13 字节 IN 是 U 盘的 CBW/CSW，不是固件协议，解码时已按端点过滤。
- 抓包进程经提权启动后，普通 shell 的 `Stop-Process` / `taskkill` 会 Access denied；`cthermal.exe sniff` 内部负责收尾，手工抓包时需用同样的提权上下文终止。
- 截屏传输（`0x86`）中途强杀进程或拔线，固件可能卡在 `thermal_data_tx_busy=true`，之后所有 `SCREEN_READ` 都返回 `status=1`（每次约 100 ms 超时）。恢复办法：重新插拔，或用管理员 PowerShell 执行 `pnputil /restart-device` 重启该 USB 设备。
- 临时截屏命名为 `screen*.png`，放在 `tools/` 下（已被 `.gitignore` 忽略）；`usb_cap_*.pcap` 同理。
