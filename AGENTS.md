# AGENTS.md

本仓库为基于 **AT32F435** 微控制器的热成像相机固件项目（C-thermal），使用 FreeRTOS + LVGL v9.2 + FatFS + CherryUSB，通过 Keil MDK v5 构建。

## 编码原则

- **最小改动**：只碰与当前任务相关的代码，不为将来需求提前抽象、不顺手重构无关文件。
- **简单优先**：能直白写就不包一层；重复两三处好过猜错的抽象（Karpathy：宁可复制粘贴，不要过早抽象）。
- **先读后写**：改文件前先读懂它怎么被用；不熟悉的代码当作用户的工作，查清再动。
- **不删除、Git 只读**：不删文件、代码、注释；可执行只读 git 命令读取信息（如 `git status`、`git diff`、`git log`、`git show`），禁止执行任何会修改工作区、暂存区或提交历史的 git 操作（如 `add`、`commit`、`checkout`、`restore`、`reset`、`clean`、`rm`、`push` 等）；需要清理的改动先说清理由，交给用户决定。
- **小步可验证**：一次只做一件事，每步都能构建通过（见「构建与测试」）；失败不要静默吞掉。

## 目录结构速览

- `src/`：应用入口（`main.c`）、板级与外设驱动（`power.*`、`encoder.*`、`flash.*`、`rtc.*`、`settings.*`、`watchdog.*`、`xmc_lcd.*`、`soft_i2c.*`、`at32_sdio.*`、`usb_protocol.*` 等）
  - `src/Apps/`：FreeRTOS 任务模块（`task_thermal`、`task_sd`、`task_lvgl`、`task_indev`、`task_usb`、`task_battery_monitor`、`task_watchdog`、`task_print_sys_status`）
  - `src/UI/`：LVGL 界面与组件（`thermal_page/`、`settings_page/`、`photo_page/`、`image_resource/` 及 `dialog.*`、`snackbar.*`、`temperature_scale.*`、`histogram_ui.*` 等）
- `bootloader/`：USB UF2 Bootloader 独立 Keil 工程（`bootloader/mdk_v5/bootloader.uvprojx`），固定在 `0x08000000`、64KB；App 从 `0x08010000` 开始，设置区在 `0x080FF800`；进入方式与升级流程见 `bootloader/README.md`
- `library/`：第三方库与图像/热成像算法（`CherryUSB/`、`ff16/`、`mlx90640-library-master/`、`thermal_imagery/`、`image/`）
- `drivers/`、`freertos/`、`lvgl/`：芯片固件库、RTOS 内核与 LVGL 源码（一般不改动）
- `mdk_v5/`：Keil MDK 工程（`thermal_camera.uvprojx`）与编译输出
- `tools/`：PC 端纯 Go 构建、烧录、串口监听、抓包解码与 USB 联机调试工具（`cthermal/`、`internal/`），编译为 `tools/cthermal.exe`；细节见 `tools/AGENTS.md`

## 代码风格（基于现有代码）

- **缩进与格式**：
  - 使用 4 空格缩进；大括号位置（K&R 与 Allman）在同一文件内与周边代码保持一致即可。
  - 头文件保护使用 `#ifndef __MODULE_H_` / `#define __MODULE_H_` ... `#endif`。
- **命名约定**：
  - **类型与结构体**：`snake_case_t`（如 `settings_t`、`settings_config_t`、`encoder_pin_t`、`card_state_t`）；颜色/像素结构使用大写缩写加 `_t`（`RGB888_t`、`RGB565_t`、`YUYV_t`）。
  - **枚举与宏常量**：全大写下划线 `UPPER_SNAKE_CASE`，带模块前缀（如 `SETTINGS_CONFIG_SWITCH_SHOW_MAX`、`ENCODER_PIN_LEFT`、`CARD_INSERTED`）。
  - **函数**：应用与 UI 模块多用 `snake_case` 并带模块前缀（如 `settings_get_config`、`snackbar_show`、`status_bar_create`），底层外设与部分图像接口使用 `PascalCase_Snake`（如 `Power_Init`、`Encoder_SetState`、`Scale_Image`）；FreeRTOS 任务函数以 `task_` 开头（如 `task_thermal`、`task_sd`）。
  - **文件内私有函数与回调**：统一加 `static`；LVGL 事件、动画、定时器回调以 `_cb` 结尾（如 `back_btn_event_cb`、`anim_y_cb`、`timer_anim_end_cb`）。
- **注释与日志**：
  - **尽量基本不写注释**：新代码默认不写注释，不要用 Doxygen 块注释（`/** @brief ... */`），也不逐行解释“这段在做什么”。只允许两类：函数顶端一行简短中文注释说明该函数的作用；硬件时序约束、LVGL 非常规行为、绕开某个 bug 这类必须交代“为什么”的一句 `//` 注释。已有注释保持不动（见「不删除」原则）。
  - 串口日志统一使用 `src/log.h` 的 `log_info`、`log_warning`、`log_error`、`log_printf`，行尾使用 `\r\n`；日志信息使用中文。
- **并发与 LVGL 约定**：
  - 在非 `task_lvgl` 的任务中操作 LVGL 对象时，必须用 `lv_lock()` / `lv_unlock()` 成对加锁。
  - 页面切换通过 `lv_screen_load_anim(..., true)` 自动释放旧页面；页面私有 `lv_group_t` 在 `LV_EVENT_DELETE` 回调中调用 `lv_group_delete()` 清理。
  - 掉电保存的配置项通过 `src/settings.h` / `src/settings.c` 的 `settings_get_config()` / `settings_set_config()` 统一读写。

## 构建与测试

- **写完自测**：完成代码编写或修改后，必须自行编译（确保 `0 Error(s), 0 Warning(s)`）、烧录到设备并通过联机工具/串口进行实际测试验证。
- **构建方式**：使用 Keil MDK-ARM v5（ARM Compiler V6.23）打开 `mdk_v5/thermal_camera.uvprojx` 编译，或执行 `tools\cthermal.exe build`（无 exe 时可先 `go build -C tools -o cthermal.exe ./cthermal` 或直接 `go run -C tools ./cthermal build`；也可调用 `UV4.exe -b mdk_v5\thermal_camera.uvprojx -j0 -o mdk_v5\build_log.txt`）。
- **验证标准**：查看 `mdk_v5/build_log.txt`（或 `build` 摘要），确保输出 `0 Error(s), 0 Warning(s)`。
- **烧录与联机测试**：本项目为嵌入式固件（AT32F435），无本地单元测试套件。烧录先试 USB、失败再用烧录器，编译/烧录/串口监听/联机测试的命令与参数见 `tools/AGENTS.md`。联机异常（找不到设备、`Access is denied`）先跑 `tools\cthermal.exe doctor`。临时截屏建议命名为 `screen*.png` 或 `tools/screen*.png`（已在 `.gitignore` 中忽略）。