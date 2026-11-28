# Third-Party Notices（第三方组件与资料许可声明）

本仓库中的第三方代码、驱动、字库、参考文档与外部素材各自保留其原有版权与许可证，**不适用**本项目的 GPL-3.0 或 CC BY-NC-SA 4.0 授权条款。

## 第三方开源软件与库

| 组件 | 仓库路径 | 版本 | 许可证 | 说明 / 版权方 |
|---|---|---|---|---|
| **FreeRTOS Kernel** | `freertos/` | v11.2.0 | MIT | Copyright (C) Amazon.com, Inc. or its affiliates |
| **LVGL** | `lvgl/` | v9.2.2 | MIT | Copyright (c) LVGL Kft |
| **CherryUSB** | `library/CherryUSB/` | v1.6.0 | Apache-2.0 | Copyright (c) sakumisu |
| **MLX90640 Library** | `library/mlx90640-library-master/` | — | Apache-2.0 | Melexis，完整许可见 `library/mlx90640-library-master/LICENSE` |
| **FatFS** | `library/ff16/` | R0.16 | FatFS License（类 BSD 宽松协议） | Copyright (C) 2025, ChaN |
| **stb (`stb_image.h` / `stb_image_write.h`)** | `library/image/` | — | MIT / Public Domain（双许可） | Sean Barrett |
| **CherryUF2 / TinyUF2** | `bootloader/` | — | MIT | Bootloader UF2 协议部分基于 CherryUF2 移植，完整许可见 `bootloader/LICENSE-CherryUF2` |
| **ARM CMSIS / CMSIS-DSP** | `drivers/cmsis/cm4/core_support/`、`drivers/cmsis/dsp/` | — | Apache-2.0 | Copyright (C) ARM Limited |
| **Go `golang.org/x/sys`** | `tools/go.mod` | v0.50.0 | BSD-3-Clause | The Go Authors（PC 端工具链构建依赖） |

## 厂商专有 BSP 与字库

| 资源 | 仓库路径 | 许可证 | 使用约束 |
|---|---|---|---|
| **Artery AT32F435/437 BSP** | `drivers/drivers/`、`drivers/cmsis/cm4/device_support/` | Artery 厂商专有许可 | 雅特力官方板级支持包，仅授权用于搭配 Artery 微控制器的设计、开发与分发（详见各源文件头部声明） |
| **思源黑体（Noto Sans CJK SC Medium）** | `src/UI/NotoSansSC-Medium.otf`、`src/UI/ui_font_sourcehan_14.c` | SIL OFL-1.1 | 可免费嵌入软件与按需裁剪，不得单独售卖字体本身，再分发须保留原字库版权与 OFL 许可声明 |

## 非开源参考资料与素材

- **原厂数据手册与模组资料**（`数据手册/`）：包含 Artery、Melexis、Sitronix 等厂商的技术手册、参考代码与规格书，版权归各自原厂商所有，仅作硬件查阅参考，不包含在本项目开源授权范围内。
- **彩蛋 3D 角色模型素材**（`tools/assets/波奇.blend` 及由其导出的演示网格数据）：仅用于个人兴趣与软光栅渲染测试，角色相关知识产权归原版权方所有，不包含在本项目开源授权范围内。
