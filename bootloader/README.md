# C-thermal UF2 Bootloader

基于 [CherryUF2](https://github.com/zhaqian12/Cherryuf2)（TinyUF2 的 CherryUSB 分支）移植的 USB UF2 Bootloader，
配合仓库内现有的 CherryUSB v1.6.0 使用：设备进入 Bootloader 后枚举成一个名为 `C-THERMAL` 的 FAT16 U 盘，
把 App 的 `.uf2` 拖进去即可完成升级，Windows 下免驱。

## 内存布局

| 区域 | 起始地址 | 大小 | 说明 |
|---|---|---|---|
| Bootloader | `0x08000000` | 64 KB (`0x10000`) | 本工程，实际占用约 31 KB（含屏幕/按键 UI） |
| App | `0x08010000` | 958 KB (`0xEF800`) | 主固件，`mdk_v5/thermal_camera.uvprojx` |
| 设置区 | `0x080FF800` | 2 KB | `src/settings.c` 掉电保存，最后一个扇区 |

- Flash 扇区 2 KB、块 64 KB，App 区共 479 个扇区；AT32F435RGT7 的 Flash 跨 bank1/bank2（bank2 从 `0x08080000` 开始）。
- Bootloader 的 UF2 family ID 为 `0x43544852`，只接受落在 `0x08010000..0x080FF800` 的块。
- UF2 写入缓存固定为 2048 字节（等于扇区大小），保证一次 flush 不会跨扇区漏擦。
- 擦除以 64 KB 块为单位：某块第一次被写入时整块擦除（典型 0.2 s/块），比逐 2 KB 扇区擦（典型 50 ms/扇区）快约 8 倍。
  含设置区的最后一块 `0x080F0000..0x080FFFFF` 不参与块擦除，仍按 2 KB 扇区擦，避免升级清掉设置。
- 每块首次写入时先比对落在该块的首个 2 KB 扇区：内容相同即认为该块没有变化，之后逐扇区比对、未变化的扇区直接跳过；
  内容不同才整块擦除后重写。重复烧同一个镜像时 Flash 侧几乎不产生擦写。
- MSC 传输缓冲 `CONFIG_USBDEV_MSC_MAX_BUFSIZE` 取 16 KB，比 512 字节时 USB 侧快约 35%（多占 16 KB RAM）。

## 编译

```powershell
# 只编译 Bootloader
python tools\cthermal.py build --project bootloader

# 同时编译 Bootloader 与 App
python tools\cthermal.py build --project all
```

也可以直接用 Keil MDK 打开 `bootloader/mdk_v5/bootloader.uvprojx`。
产物：`bootloader/mdk_v5/objects/bootloader.hex` / `.axf`。

Bootloader 界面的 ASCII 字库已提交到仓库，正常编译不需要 Python。修改字号或字符集后重新生成：

```powershell
python tools\gen_boot_font.py
```

脚本从 `src/UI/NotoSansSC-Medium.otf` 生成 16 px、4bpp、比例宽度的可打印 ASCII
（`0x20~0x7E`）到 `bootloader/src/boot_font.c/.h`。

## 首次烧录

Bootloader 自身只能通过 SWD 更新（DAPLink 等可在 Keil 中使用的烧录器），不能用 UF2 给自己升级：

```powershell
python tools\cthermal.py flash --backend uv4 --project bootloader
python tools\cthermal.py flash --backend uv4 --project app
```

Keil 下载只擦除 hex 覆盖的扇区，先烧 Bootloader 再烧 App 不会互相覆盖。

> `.uvoptx` 含本机调试器和断点配置，不入库；在新机器上首次打开 `bootloader.uvprojx` 时，请在
> `Options for Target → Debug` 里选择 CMSIS-DAP（DAPLink）或所用烧录器对应的驱动。

## 进入 UF2 的三种方式

1. **上位机命令（推荐）**：App 收到 `AA 55 06 00`（EP `0x05`）后回 ACK，延时 50 ms 写 BPR 强制标志并复位，
   下次启动直接进 UF2。`python tools\cthermal.py flash --backend usb` 会自动走这条路。
2. **上电长按滚轮中键**：PB12 低有效，上电/复位时按住约 1 秒（20 ms 消抖）强制进 UF2；中途松开则正常启动。
3. **异常自动进入**：HardFault / MemManage / BusFault / UsageFault / FreeRTOS 栈溢出、以及任务心跳超时
   统一调用 `boot_flag_panic()`，写入 BPR 强制标志后 `NVIC_SystemReset()`，下次启动进 UF2，方便保留现场升级。

另外 Bootloader 记录连续启动次数（BPR DT11）：App 启动后若没来得及调用 `boot_flag_mark_app_ok()` 就再次复位，
计数会累加；超过 3 次后自动停在 UF2，避免 App 早期崩溃导致反复重启、无法升级。

## 屏幕与按键

- 只在进入 UF2 后初始化 320×240 ST7789（XMC 8 位并口、PA7 复位、TMR5_CH2/PA1 背光，MADCTL=0x60 横屏）；
  正常启动保持现有快启动，不显示 Bootloader 画面。
- 背光亮度从设置区 `0x080FF800` 的 `settings_t.brightness` 读取，限制在 100~1000，设置无效时回退 500。
- 编码器：左右拨动选择菜单，中键确认；电源键短按取消临时提示，长按 2 秒关机。
- 只在等待 USB、空闲、写入失败时显示三行菜单：
  1. `Wait for update`：留在 UF2 等文件，取消 120 秒自动启动；主状态不变，副行右侧显示 `Auto start off`。
  2. `Start firmware`：立即启动 App；App 无效、已开始写入或 Flash 出错时置灰不可确认。
  3. `Power off`：关机。
- 写入过程中菜单隐藏，只显示 `Updating...`、百分比、进度条和 `Do not unplug`；写完 800 ms 后自动复位。
  只要已经开始写入，就禁止手动启动 App 和 120 秒空闲复位，避免启动写了一半的固件；电源长按仍可强制关机。
- 屏幕初始化不读取 LCD ID，屏幕缺失或排线断开时 Bootloader 仍能正常枚举 U 盘完成升级。
- Bootloader 画面无法用 App 的 `screen` 命令截图，只能人眼确认。

## 看门狗

- App 启动后开启 IWDG（LICK、128 分频、重装 2499，约 8 秒），只由 `task_watchdog` 每秒喂一次；
  其他任务、中断和 tick hook 都不喂狗。
- `task_usb` / `task_indev` / `task_thermal` / `task_lvgl` 在各自主循环顶部更新心跳；`task_watchdog`
  每秒检查一次，启动后 10 秒为宽限期，超时阈值分别为 USB/INDEV 5 秒、THERMAL 10 秒、LVGL 15 秒。
  任一任务超时先打印 `看门狗：任务 x 无心跳`，再调用 `boot_flag_panic()` 复位进 UF2。
- 如果健康任务本身也被卡死（纯死循环、关中断死等），IWDG 约 8 秒后硬件复位；Bootloader 统计连续看门狗复位，
  连续 2 次后停在 UF2，避免坏 App 反复启动。
- 调试器已连接（`CoreDebug->DHCSR` 的 `C_DEBUGEN`）时 App 跳过 IWDG 启动，方便断点调试；健康任务仍会运行。
- App 打开的 IWDG 会跨系统复位继续运行，Bootloader 在 `board_init()` 和 UF2 主循环里持续喂狗，保证升级过程不被复位。
- 正常上电 / NRST / 低功耗复位会清零连续看门狗计数；`boot_flag_mark_app_ok()` 只清启动计数，不清看门狗计数，
  这样“晚发生的挂死”也能在第二次看门狗复位后停在 UF2。

## 升级 App

### 自动（推荐）

```powershell
python tools\cthermal.py flash --backend usb
```

流程：编译 App → `fromelf` 生成 `.bin` → `tools/uf2conv.py` 生成 `.uf2` → 通过 `AA 55 06` 让 App 重启进 UF2
（如果 `C-THERMAL` 盘已经存在则直接使用）→ 等盘出现 → 拷贝 → 等 App 回来并 `ping` 成功。
已有 `.uf2` 时可用 `--uf2 path\to\app.uf2` 跳过编译。

实测 App 镜像 462,744 字节（452 KB，对应 925,696 字节 UF2）的拷贝阶段：

- 镜像内容全部变化（整包重写）：约 5.3 s（旧版逐 2 KB 扇区擦约 15 s）。
- 镜像与设备内完全相同：约 2.1 s（Flash 侧只做比对，耗时基本是 USB 传输）。
- 940 KB 大镜像、其中约 488 KB 有变化：约 8.2 s。

Flash 字编程仍是硬件下限（数据手册典型 50 µs/字），要再快只能继续减少实际写入量。

### 手动

1. 让设备进入 UF2（上面三种方式任选）。
2. 资源管理器出现 `C-THERMAL` 盘后，把 `thermal_camera.uf2` 拖到盘根目录。
3. 拷贝完成后约 800 ms 设备自动复位并启动新 App；若 App 有效，UF2 模式下连续 120 秒没有任何写入也会自动回 App。

## 卡死恢复

- 设备还能进 UF2：按上面的手动方式重新拖入 `.uf2`。
- 完全进不了 UF2、也不响应 USB：用 DAPLink 等 SWD 烧录器重新烧 `bootloader.hex`，再烧 App。
- App 里出现纯死循环（不触发异常）：IWDG 约 8 秒自动复位；连续 2 次看门狗复位后 Bootloader 会停在 UF2，
  直接用 U 盘升级即可，不需要拆机。

## 限制

- 从旧固件（App 位于 `0x08000000`）升级到本布局后，设置区从 `0x0807F000` 搬到 `0x080FF800`，
  旧设置会被新 App 镜像覆盖，**升级后设置会恢复一次默认值**。
- Bootloader 自身没有 DFU，只能通过 SWD 更新；UF2 只写 App 区，不会碰 Bootloader 和设置区。
- Bootloader 不主动启动 IWDG，只负责喂 App 已经打开的看门狗；全新上电时看门狗由 App 启动。
- Bootloader 只用 HICK（sclk 48 MHz，USB 时钟源同为 HICK48），不依赖 HEXT/PLL，晶振损坏也能升级。

## 许可

- `bootloader/src/bootuf2.c`、`bootuf2.h`、`bootuf2_desc.c/h` 来自 CherryUF2，MIT / Apache-2.0，
  原始版权见文件头与 `LICENSE-CherryUF2`。
- CherryUSB 为 Apache-2.0，版权声明见 `library/CherryUSB` 源码文件头。
- 本仓库新增的 `board_*.c`、`boot_entry.c`、`main.c` 等适配代码沿用仓库自身许可。
