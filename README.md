<h1 align="center" style="margin: 30px 0 30px; font-weight: bold;">C-thermal</h1>
<p align="center">
    <a href="https://github.com/lvgl/lvgl"><img src="https://img.shields.io/badge/LVGL-v9.2-green.svg"></a>
    <a href="https://github.com/FreeRTOS/FreeRTOS-Kernel"><img src="https://img.shields.io/badge/FreeRTOS-v11.2.0-blue.svg"></a>
    <a href="https://github.com/cherry-embedded/CherryUSB"><img src="https://img.shields.io/badge/CherryUSB-v1.6.0-3066a1.svg"></a>
</p>
<h2 align="center" style="margin: 30px 0 30px; font-weight: bold;">基于 AT32F435 微控制器的热成像相机</h2>

![C-thermal](device_pictures1.jpg)

## 开发进度

###  待完成 
- 支持配置掉电保存
- 相册
- 直方图
- 温度曲线
- UI 美化



## 硬件平台

- MCU: AT32F435
- 显示屏: 320x240 LCD
- 热传感器: MLX90640
- 存储: SD 卡

## 软件架构

- RTOS: FreeRTOS
- UI: LVGL
- 文件系统: FatFS
- USB: CherryUSB
- 可靠性: IWDG 看门狗 + 任务心跳监控

## 功能特性

- UVC 免驱摄像头：支持模拟 USB 摄像头协议，电脑端免驱直连预览热成像画面。
- USB 虚拟串口：枚举为免驱 CDC ACM 串口，固件日志同步从该端口输出，用串口工具打开即可查看（`tools\cthermal.exe monitor --vcp`）。
- 本地存储：支持 SD 卡存储，可保存高分辨率热成像图片。
- 数据导出：支持 USB 连接，快速导出已存储的图像数据。
- 实时温标：画面叠加实时温度色阶/图例，直观显示温度分布。
- 看门狗保护：8 秒 IWDG 加关键任务心跳监控，任务卡死自动复位进 UF2；连续 2 次看门狗复位后停在 UF2 等待升级。

## 配套上位机软件
待开发...

## 目录结构

```
src/                  # 应用代码
  Apps/               # 任务模块 (thermal, sd, usb, image, lvgl, battery, watchdog)
  UI/                 # 界面组件
bootloader/           # USB UF2 Bootloader 独立工程（0x08000000，64KB）
  src/                # Bootloader 源码（CherryUF2 + 板级适配）
  mdk_v5/             # Keil MDK 工程文件
library/              # 库
  ff16/               # FatFS
  CherryUSB/          # USB 驱动
  mlx90640-library/   # 热传感器驱动
  image/              # 图像处理
mdk_v5/               # Keil MDK 工程文件
PCB/                  # PCB 设计文件
数据手册/             # 芯片数据手册
```

## 构建

使用 Keil MDK 5 打开 `mdk_v5/thermal_camera.uvprojx` 工程文件进行编译。

## 固件升级

固件分为两级：`0x08000000` 起 64 KB 的 UF2 Bootloader 和 `0x08010000` 起的 App。

```powershell
# 若首次使用尚未生成 tools\cthermal.exe，先在仓库根目录构建一次（纯 Go，零 CGO）
go build -C tools -o cthermal.exe ./cthermal

# 编译（App / Bootloader / 两者）
tools\cthermal.exe build --project app
tools\cthermal.exe build --project bootloader
tools\cthermal.exe build --project all

# 通过 USB UF2 升级 App（自动编译、生成 .uf2、触发重启并校验）
tools\cthermal.exe flash --backend usb

# USB 升级失败时，改用 DAPLink 等可在 Keil 中使用的 SWD 烧录器
tools\cthermal.exe flash --backend uv4 --project app
tools\cthermal.exe flash --backend uv4 --project bootloader
```

进入 UF2 的三种方式：上位机 `AA 55 06` 命令、上电时长按滚轮中键约 1 秒、HardFault 等异常自动进入。
进入后屏幕显示升级状态和三行菜单（滚轮选择、中键确认、电源键长按关机），正常启动不显示 Bootloader 画面。
设备会枚举出名为 `C-THERMAL` 的 U 盘，也可以手动把 `thermal_camera.uf2` 拖进去升级。
细节见 [bootloader/README.md](bootloader/README.md)。

