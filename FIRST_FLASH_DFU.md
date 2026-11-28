# 首次烧录教程（USB DFU）

面向**全新空片**或**未烧录 Bootloader 的主板**，无需 SWD 烧录器，仅用一根 USB 数据线配合雅特力官方 **Artery ISP Programmer** 即可完成首次烧录。

> 烧完后主板即自带 USB UF2 Bootloader，后续更新 App 直接走 `C-THERMAL` U 盘或 `tools\cthermal.exe flash --backend usb`，不再需要按「烧录」按钮。

## 一、准备

- **工具**：Windows 7+（.NET 4.6+）、USB 数据线（非纯充电线）、官方 `Artery_ISP_Programmer`（V2.0.21 及以上，雅特力官网下载解压即用）。
- **固件（推荐 `.hex`，自带烧录地址）**：
  - `bootloader/mdk_v5/objects/bootloader.hex`（`0x08000000`）
  - `mdk_v5/objects/thermal_camera.hex`（`0x08010000`）

> 未编译可先执行 `tools\cthermal.exe build --project all`（或用 Keil 分别编译两个工程）。也支持只用 DFU 烧 `bootloader.hex`，重启后把 `thermal_camera.uf2` 拖入自动弹出的 `C-THERMAL` U 盘。若改用 `.bin`，需手动填写对应起始地址。

## 二、进入 DFU 并安装驱动

1. **进入 DFU**：断电状态下**按住主板「烧录」按钮（`BOOT0`）不放**，插 USB 上电/复位；设备管理器出现 `AT32 Bootloader DFU`（`VID: 2E3C / PID: DF11`）后松开按钮。
2. **安装驱动（仅首次）**：
   - **自动（推荐）**：以管理员运行 `Artery_DFU_DriverInstall\Artery_DFU_DriverInstall.exe`，确认扫描到设备后点击 **`Install driver`**。
   - **手动（失败兜底）**：点 **`Extract driver`** 生成 `usb_driver` 目录 → 设备管理器右键 `AT32 Bootloader DFU` → 更新驱动程序 → 手动指定该目录。

## 三、使用 Artery ISP Programmer 烧录

运行 `ArteryISPProgrammer.exe`（底部可选「简体中文」），按向导操作：

1. **芯片连接页**：**接口类型**选 `USB DFU`，勾选设备（`2E3C / DF11 / AT32`），点「下一步」。

<p align="center">
    <img src="images/dfu_connect.png" alt="USB DFU 连接界面" width="520">
</p>

2. **Flash 状态页 / 芯片信息页**：确认识别为 `AT32F435RGT7_1024K`（`1024 KB`、未勾外部存储器），连续点「下一步」。
3. **操作配置页**：
   - 选 **「下载到设备」**，点 **「添加」** 依次加入 `bootloader.hex` 与 `thermal_camera.hex`（地址自动识别为 `08000000-...` 和 `08010000-...`）。
   - **擦除选项**：选 **「擦除对应文件大小的扇区」**（保留设置区请勿全擦除）。
   - **勾选「下载后执行」**（确保「烧录」按钮已松开；可选勾选「下载后校验」）。
   - 其余保护 / sLib / 序列号选项**全部不勾选**，点「下一步」。

<p align="center">
    <img src="images/dfu_download.jpg" alt="下载到设备配置界面" width="520">
</p>

> [!CAUTION]
> **切勿勾选「下载后启用访问保护」中的「高级访问保护」**，启用后永久不可解除且调试口永久禁用。

4. **等待完成**：进度条到 `100%` 并提示 **「操作成功！」** 后点「关闭」。

## 四、启动验证与后续升级

- 勾选「下载后执行」会自动进入热成像主界面；未勾选则断电重上电启动（仅烧了 Bootloader 时会自动弹出 `C-THERMAL` U 盘，拖入 `thermal_camera.uf2` 即可）。
- 可运行 `tools\cthermal.exe ping` 验证 USB 联机。后续日常升级请直接用 `tools\cthermal.exe flash --backend usb` 或机内 `设置 → 固件升级`，详见 [bootloader/README.md](bootloader/README.md)。
