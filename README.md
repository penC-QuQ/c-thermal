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

## 功能特性

- UVC 免驱摄像头：支持模拟 USB 摄像头协议，电脑端免驱直连预览热成像画面。
- USB 虚拟串口：枚举为免驱 CDC ACM 串口，固件日志同步从该端口输出，用串口工具打开即可查看（`python tools\cthermal.py monitor --vcp`）。
- 本地存储：支持 SD 卡存储，可保存高分辨率热成像图片。
- 数据导出：支持 USB 连接，快速导出已存储的图像数据。
- 实时温标：画面叠加实时温度色阶/图例，直观显示温度分布。

## 配套上位机软件
待开发...

## 目录结构

```
src/                  # 应用代码
  Apps/               # 任务模块 (thermal, sd, usb, image, lvgl, battery)
  UI/                 # 界面组件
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

