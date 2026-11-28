<h1 align="center">C-thermal</h1>

<p align="center">
    <a href="https://www.arterytek.com/"><img src="https://img.shields.io/badge/MCU-AT32F435RGT7-0052cc?style=flat-square" alt="AT32F435RGT7"></a>
    <a href="https://github.com/lvgl/lvgl"><img src="https://img.shields.io/badge/LVGL-v9.2.2-green?style=flat-square" alt="LVGL v9.2.2"></a>
    <a href="https://github.com/FreeRTOS/FreeRTOS-Kernel"><img src="https://img.shields.io/badge/FreeRTOS-v11.2.0-blue?style=flat-square" alt="FreeRTOS v11.2.0"></a>
    <a href="https://github.com/cherry-embedded/CherryUSB"><img src="https://img.shields.io/badge/CherryUSB-v1.6.0-3066a1?style=flat-square" alt="CherryUSB v1.6.0"></a>
    <a href="http://elm-chan.org/fsw/ff/"><img src="https://img.shields.io/badge/FatFS-R0.16-orange?style=flat-square" alt="FatFS R0.16"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/Software-GPL--3.0-blue?style=flat-square" alt="Software License GPL-3.0"></a>
    <a href="LICENSE-HARDWARE"><img src="https://img.shields.io/badge/Hardware%20%26%20Docs-CC%20BY--NC--SA%204.0-lightgrey?style=flat-square" alt="Hardware & Docs CC BY-NC-SA 4.0"></a>
    <a href="https://oshwhub.com/penc/re-cheng-xiang-yi"><img src="https://img.shields.io/badge/PCB-OSHWHub-1890ff?style=flat-square" alt="OSHWHub PCB"></a>
    <a href="https://www.bilibili.com/video/BV1fn13z4EP2/"><img src="https://img.shields.io/badge/Bilibili-%E6%BC%94%E7%A4%BA%E8%A7%86%E9%A2%91-fb7299?style=flat-square&logo=bilibili&logoColor=white" alt="Bilibili 演示视频"></a>
</p>

<p align="center"><strong>基于 AT32F435 与 MLX90640 的手持式红外热成像相机</strong></p>

<p align="center">
    <a href="FIRST_FLASH_DFU.md"><strong>👉 首次烧录教程（USB DFU，免烧录器）</strong></a>
    &nbsp;·&nbsp;
    <a href="bootloader/README.md">UF2 固件升级说明</a>
    &nbsp;·&nbsp;
    <a href="https://github.com/penC-QuQ/c-thermal-studio">桌面端软件（C-thermal Studio）</a>
    &nbsp;·&nbsp;
    <a href="https://oshwhub.com/penc/re-cheng-xiang-yi">PCB 开源工程（立创开源平台）</a>
    &nbsp;·&nbsp;
    <a href="https://www.bilibili.com/video/BV1fn13z4EP2/">演示视频（Bilibili）</a>
</p>

<p align="center">
    <img src="device_pictures1.jpg" alt="C-thermal 实物图" width="760">
</p>

---

## 功能特性

- **热成像与测温**：支持 MLX90640 `0.5~64 Hz` 刷新率与坏点插值修复；内置 **铁红 / 彩虹 / 白热 / 黑热** 4 种伪彩及 **快速双线性 / 最近邻** 插值；支持最高/最低/中心温叠加（60 fps 弹簧平滑追踪）、实时色阶条、温度直方图与滚轮展开的 120 点温度时间曲线。
- **双语 UI 与相册**：320×240 横屏深色卡片界面（LVGL v9.2.2），支持 **中/英无重启切换**、灵动岛状态栏与通知、本地相册回看（叠加温度与拍摄参数）、Flash 掉电保存设置（`0x080FF800`）及 CRT 关机动画。
- **SD 卡与原始温度照片**：SDIO + FatFS 异步拍照与弹窗格式化；照片保存为 32×24 BMP 并在尾部附加 0.01 °C 精度全帧温度矩阵与 `CTH1` 校验元数据（CRC-32 / 环境温度 / 辐射率），可直接看图或用 CLI 导出 CSV。
- **USB 四合一免驱复合设备**（`VID: 0xFFE7 / PID: 0x0721`）：
  - **UVC**：`32×24 YUY2` 免驱摄像头实时预览。
  - **MSC**：只读 U 盘挂载 SD 卡，快速导出照片。
  - **CDC ACM**：免驱虚拟串口实时镜像固件日志。
  - **WinUSB**：`AA55` 控制/数据通道，支持按键模拟、参数与 RTC 读写、分块截屏、原始温度帧读取（`0x07`）与一键重启进 UF2（`0x06`）。
- **UF2 Bootloader 与看门狗**：64 KB 独立 USB UF2 Bootloader（`C-THERMAL` 盘拖拽升级，64 KB 块擦除 + 内容比对跳过）；8 秒 IWDG + 关键任务心跳监控，异常或连续看门狗复位自动进 UF2 防变砖。

## 演示视频

<p align="center">
    <a href="https://www.bilibili.com/video/BV1fn13z4EP2/">
        <img src="images/video_cover.jpg" alt="【开源】做了一台红外热成像仪 | C-thermal（点击观看 Bilibili 演示视频）" width="760">
    </a>
</p>
<p align="center">
    <a href="https://www.bilibili.com/video/BV1fn13z4EP2/">▶ 点击前往 Bilibili 观看演示视频：《【开源】做了一台红外热成像仪 | C-thermal》</a>
</p>

## 硬件平台

| 模块 | 规格 |
|---|---|
| 主控 | AT32F435RGT7（Cortex-M4F，288 MHz，1 MB Flash） |
| 传感器 | MLX90640（32×24 红外阵列，软件 I2C） |
| 屏幕 | 2.0 寸 320×240 ST7789（XMC 8 位并口 + DMA 双缓冲，PWM 背光） |
| 输入 | 三向拨轮编码器（长按连发/加速）+ 电源/快门键 + 「烧录」按钮（BOOT0） |
| 存储与电源 | MicroSD（SDIO）、锂电电压 ADC / 充电检测、片内 ERTC |

> 引脚与资料见 [引脚.xlsx](引脚.xlsx)、[PCB/](PCB/)、[数据手册/](数据手册/)，原理图与 PCB 在线工程见 [立创开源硬件平台（OSHWHub）](https://oshwhub.com/penc/re-cheng-xiang-yi)。

## 按键操作

| 场景 | 操作 | 功能 |
|---|---|---|
| 热成像界面 | 拨轮左右 / 中键 / 电源短按 | 展开收起温度曲线 / 主菜单 / 拍照 |
| 相册 / 设置 | 拨轮左右 / 中键短按 | 切图或移动焦点 / 呼出菜单或确认 |
| 关机 / 待机 | 长按电源键（约 2 秒） | 开机；不足 2 秒松开保持待机 |
| 任意界面 | 电源键长按（约 2 秒） | 保存设置并关机 |
| 上电 / 复位时 | 按住滚轮中键（约 1 秒） | 进入 USB UF2 Bootloader 升级模式 |
| 上电 / 复位时 | 按住主板「烧录」按钮 | 拉高 `BOOT0`，进入芯片内置 USB DFU（见 [FIRST_FLASH_DFU.md](FIRST_FLASH_DFU.md)） |

升级/恢复默认/异常回跳后自动回 App，正常冷启动仍需长按约 2 秒。

## Flash 分区

| 分区 | 起始地址 | 大小 | 说明 |
|---|---|---|---|
| Bootloader | `0x08000000` | 64 KB (`0x10000`) | `bootloader/mdk_v5/bootloader.uvprojx`，通过 USB DFU 或 SWD 烧录 |
| App 主固件 | `0x08010000` | 958 KB (`0xEF800`) | `mdk_v5/thermal_camera.uvprojx`，支持 USB UF2 升级 |
| 设置区 | `0x080FF800` | 2 KB (`0x800`) | 掉电保存设置，UF2 升级时保留 |

## 目录结构

```text
c-thermal/
├── src/                        # App 主固件（Apps/ 任务、UI/ 界面、3d/ 渲染器与外设驱动）
├── bootloader/                 # 64 KB USB UF2 Bootloader 独立工程与说明
├── library/                    # CherryUSB、FatFS(ff16)、MLX90640、thermal_imagery、image
├── tools/                      # PC 端纯 Go 构建/烧录/联机/抓包/SWD/照片解析工具链
├── mdk_v5/                     # App Keil MDK 5 工程（thermal_camera.uvprojx）
├── drivers/ freertos/ lvgl/    # 芯片固件库、FreeRTOS v11.2、LVGL v9.2
├── PCB/ 数据手册/ 引脚.xlsx     # 硬件设计与芯片参考资料
└── FIRST_FLASH_DFU.md          # 首次烧录教学（USB DFU）
```

## 快速开始

- **环境**：Keil MDK 5（ARM Compiler V6.23 + `AT32F435_437_DFP`）；Go 1.26+（零 CGO 构建 `tools/cthermal.exe`）。
- **首次烧录（免烧录器推荐）**：按住「烧录」按钮上电进 USB DFU，用官方 Artery ISP Programmer 一次写入 Bootloader 与 App，详见 [FIRST_FLASH_DFU.md](FIRST_FLASH_DFU.md)。
- **日常编译与升级**：

```powershell
# 首次构建 PC 工具链
go build -C tools -o cthermal.exe ./cthermal

# 环境诊断 / 编译（app | bootloader | all）
tools\cthermal.exe doctor
tools\cthermal.exe build --project all

# USB UF2 升级 App（推荐：自动编译、转 UF2、重启升级并校验）
tools\cthermal.exe flash --backend usb

# SWD 烧录器兜底（DAPLink 等 Keil 可用烧录器）
tools\cthermal.exe flash --backend uv4 --project bootloader
tools\cthermal.exe flash --backend uv4 --project app
```

进入 UF2 的四种方式：上位机命令、`设置 → 固件升级`、上电长按滚轮中键约 1 秒、异常/看门狗自动进入；拖入 `thermal_camera.uf2` 至 `C-THERMAL` 盘亦可手动升级，详见 [bootloader/README.md](bootloader/README.md)。

## 配套桌面端与调试工具

- **图形化桌面端**：[**C-thermal Studio**](https://github.com/penC-QuQ/c-thermal-studio) — Windows 桌面工作台，集成屏幕镜像、虚拟遥控、参数配置、实时热成像、测温分析、SD 卡相册、串口日志与 UF2 固件升级。
- **命令行工具**：`tools\cthermal.exe`（纯 Go 构建），适合开发调试与自动化脚本：

```powershell
tools\cthermal.exe monitor --vcp                              # 查看免驱虚拟串口日志
tools\cthermal.exe ping                                       # 检测联机状态与版本
tools\cthermal.exe screen -o tools/screen.png                 # 远程截屏
tools\cthermal.exe config get                                 # 读取参数（支持 --style/--scale/--sync-time 等）
tools\cthermal.exe photo IMG_0001.BMP -o temps.csv            # 解析 CTH1 温度并导出 CSV
```

> 更多 CLI 命令（`key` / `run` / `sniff` / `swd`）运行 `tools\cthermal.exe --help` 或查阅 [tools/AGENTS.md](tools/AGENTS.md)。

## 相关文档

- [FIRST_FLASH_DFU.md](FIRST_FLASH_DFU.md) — 首次烧录教学（官方 Artery ISP Programmer · USB DFU）
- [bootloader/README.md](bootloader/README.md) — UF2 Bootloader 架构、菜单操作与看门狗机制
- [tools/AGENTS.md](tools/AGENTS.md) — `cthermal.exe` 联机调试、USB 抓包与 SWD 硬件调试说明
- [src/UI/AGENTS.md](src/UI/AGENTS.md) — UI 双语词条与裁剪中文字库维护指南

## 开源协议

Copyright © 2025-2026 penC_QuQ

本项目采用**软硬件分离授权**，使用或再分发时请分别遵守对应条款：

| 范围 | 涵盖内容 | 许可证 |
|---|---|---|
| **软件代码** | 自研固件（`src/`、`library/thermal_imagery/`、`library/image/image.*`）、Bootloader 自研部分（`bootloader/src/`）及 PC 端工具链（`tools/`） | [GNU GPL v3.0](LICENSE) |
| **硬件与文档** | 硬件/外观矢量资料（`PCB/`）、引脚定义（`引脚.xlsx`）、教程、说明文档与项目图片（`*.md`、`docs/`、`images/`、`device_pictures1.jpg`） | [CC BY-NC-SA 4.0](LICENSE-HARDWARE) |
| **第三方组件与原厂资料** | `drivers/`、`freertos/`、`lvgl/`、`library/` 下第三方库、思源黑体字库及 `数据手册/` 等 | 遵循各自原许可证，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) |

- **个人学习与 DIY**：可按上述协议自由学习、复刻与二次开发。
- **商业用途说明**：硬件设计与文档遵循 **CC BY-NC-SA 4.0**（署名-非商业性使用-相同方式共享），**未经作者书面授权，禁止用于任何形式的商业量产或成品售卖**；软件代码遵循 **GPL-3.0**，任何修改后的分发版本须同步公开源代码并保留原版权声明。如需商业授权请联系作者。
