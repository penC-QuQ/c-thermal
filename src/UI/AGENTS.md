# AGENTS.md（UI 多语言与字体维护指南）

本目录包含 C-thermal 的 LVGL 界面实现、双语词条管理与中文字体资源。新增或修改任何界面文字时，请遵循以下规范。

## 核心文件说明

- `i18n.h` / `i18n.c`：双语字符串 ID（`i18n_str_id_t`）与中英文对照表（`i18n_table`），通过 `i18n_get(id)` 获取当前语言文本。
- `ui_font_sourcehan_14.c`：裁剪版思源黑体（14 px，4 bpp），仅包含实际使用到的中文字符与全角标点，并通过 `.fallback = &lv_font_montserrat_14` 回退渲染 ASCII、数字与 LVGL 内置图标符号；在 `lvgl/lv_conf.h` 中作为 `LV_FONT_DEFAULT`。
- `NotoSansSC-Medium.otf`：思源黑体（Noto Sans CJK SC Medium）源字体文件，专供重新生成 `ui_font_sourcehan_14.c` 使用。

## 添加或修改 UI 文字的步骤

### 1. 在 `i18n.h` / `i18n.c` 中注册词条

1. 在 `src/UI/i18n.h` 的 `i18n_str_id_t` 枚举中添加新的 ID（放在 `I18N_STR_COUNT` 之前）。
2. 在 `src/UI/i18n.c` 的 `i18n_table` 中补全对应词条的英文与简体中文 UTF-8 文本：
   ```c
   [I18N_STR_NEW_ITEM] = { "English Text", "中文文本" },
   ```

### 2. 在 UI 代码中引用文本与字体

- 使用 `i18n_get(I18N_STR_NEW_ITEM)` 设置标签文本，不要在 UI 代码中直接硬编码界面显示字符串。
- **不要**在控件样式上硬编码 `&lv_font_montserrat_14`，否则中文字符会显示异常；请使用 `LV_FONT_DEFAULT` 或不单独覆盖字体以继承默认字体 `ui_font_sourcehan_14`。
- 如果页面支持不重启即时切换语言（例如设置页通过 `LV_EVENT_REFRESH` 刷新），请在页面刷新回调中同步更新对应标签（如 `card_list.h` 提供的 `list_item_set_text()`）。

### 3. 重新裁剪生成 `ui_font_sourcehan_14.c`（关键步骤）

`ui_font_sourcehan_14.c` **只包含已有词条用到的非 ASCII 字符**。每次新增汉字或中文全角标点（如 `，` `。` `？` `：`）后，必须使用本目录下的 `NotoSansSC-Medium.otf` 重新生成字库，否则新字符无法显示。

在仓库根目录执行以下 Python 命令即可自动提取 `src/UI/i18n.c` 中全部非 ASCII 字符并重新生成（依赖 Node.js 与 `lv_font_conv`，生成的 `.line_height` 和 `.base_line` 会自动对齐 `lv_font_montserrat_14` 的 `16 / 3`）：

```powershell
python -c "
import pathlib, subprocess
text = pathlib.Path('src/UI/i18n.c').read_text(encoding='utf-8') + '开始温度电压最高低中心'
syms = ''.join(sorted(set(c for c in text if ord(c) > 127)))
print('Chars:', len(syms), syms)
subprocess.run([
    'npx.cmd', '--no-install', 'lv_font_conv',
    '--bpp', '4', '--size', '14', '--no-compress', '--format', 'lvgl',
    '--lv-include', 'lvgl.h',
    '--lv-font-name', 'ui_font_sourcehan_14',
    '--lv-fallback', 'lv_font_montserrat_14',
    '--font', 'src/UI/NotoSansSC-Medium.otf',
    '--symbols', syms,
    '-o', 'src/UI/ui_font_sourcehan_14.c',
], check=True)
out = pathlib.Path('src/UI/ui_font_sourcehan_14.c')
src = out.read_text(encoding='utf-8')
src = src.replace('.line_height = 15,', '.line_height = 16,', 1).replace('.base_line = 2,', '.base_line = 3,', 1)
out.write_text(src, encoding='utf-8')
"
```

> [!WARNING]
> **Flash 空间约束**：Bootloader 占 `0x08000000..0x0800FFFF`（64 KB），App 从 `0x08010000` 开始，`src/settings.c` 将掉电配置固定在最后的 `0x080FF800` 扇区。请勿往 `ui_font_sourcehan_14.c` 中加入大范围全量汉字集，务必保持按需裁剪，并确保编译后的 `Code + RO-data` 不越过 `0xEF800`（980,992 字节）。

### 4. 编译与联机验证

1. 执行 `python tools\cthermal.py build`（或先查看 `mdk_v5/build_log.txt`），确认 `src/` 下无任何编译错误与警告。
2. 烧录至目标板：先用 `python tools\cthermal.py flash --backend usb`；USB 烧录失败（找不到 `C-THERMAL` 盘、拷贝失败或 `ping` 不通）再改用烧录器 `python tools\cthermal.py flash --backend uv4`。
3. 使用 WinUSB 工具切换语言并截图核对文字渲染与排版（确认无乱码、缺字或截断）：
   ```powershell
   python tools\cthermal.py config --language zh
   python tools\cthermal.py config --language en
   python tools\cthermal.py screen -o tools/screen_check.png
   ```
