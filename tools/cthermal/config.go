package main

import (
	"context"
	"fmt"
	"io"
	"math"
	"strconv"
	"strings"

	"cthermal-tools/internal/protocol"
)

type configOptions struct {
	showMax       *bool
	showMin       *bool
	showCenter    *bool
	showHistogram *bool
	style         *protocol.GradientStyle
	fps           *float64
	fpsIndex      *protocol.FPSLevel
	date          *string
	time          *string
	syncTime      bool
	backlight     *uint16
	emissivity    *float32
	language      *protocol.Language
	scale         *protocol.ScaleAlgorithm
	reset         bool
}

func configFlagDefs(opts *configOptions) []*flagDef {
	return []*flagDef{
		{name: "show-max", takesValue: true, meta: "on|off", help: "最高温标记开关 on/off/1/0/true/false/yes/no", set: optBoolFlag(&opts.showMax)},
		{name: "show-min", takesValue: true, meta: "on|off", help: "最低温标记开关", set: optBoolFlag(&opts.showMin)},
		{name: "show-center", takesValue: true, meta: "on|off", help: "中心温标记开关", set: optBoolFlag(&opts.showCenter)},
		{name: "show-histogram", takesValue: true, meta: "on|off", help: "直方图 UI 开关", set: optBoolFlag(&opts.showHistogram)},
		{name: "style", takesValue: true, meta: "NAME|0..3", help: "伪彩样式 iron/rainbow/white_hot/black_hot 或 0..3", set: func(value string) error {
			v, err := protocol.ParseGradientStyle(value)
			if err != nil {
				return err
			}
			opts.style = &v
			return nil
		}},
		{name: "fps", takesValue: true, meta: "HZ", help: "刷新率数值 0.5, 1, 2, 4, 8, 16, 32, 64", set: func(value string) error {
			v, err := strconv.ParseFloat(strings.TrimSpace(value), 64)
			if err != nil {
				return fmt.Errorf("无效数值: %q", value)
			}
			if v <= 0 {
				return fmt.Errorf("刷新率必须大于 0: %g", v)
			}
			opts.fps = &v
			return nil
		}},
		{name: "fps-index", takesValue: true, meta: "0..7", help: "刷新率索引 0..7", set: func(value string) error {
			v, err := strconv.Atoi(strings.TrimSpace(value))
			if err != nil {
				return fmt.Errorf("无效整数: %q", value)
			}
			if v < 0 || v > 7 {
				return fmt.Errorf("刷新率索引必须在 0..7 之间: %d", v)
			}
			level := protocol.FPSLevel(v)
			opts.fpsIndex = &level
			return nil
		}},
		{name: "date", takesValue: true, meta: "YYYY-MM-DD", help: "设备日期", set: optStringFlag(&opts.date)},
		{name: "time", takesValue: true, meta: "HH:MM", help: "设备时间", set: optStringFlag(&opts.time)},
		{name: "sync-time", help: "自动将电脑当前系统日期时间同步到设备 RTC", set: boolFlag(&opts.syncTime)},
		{name: "backlight", takesValue: true, meta: "0..1000", help: "背光亮度 0..1000", set: func(value string) error {
			v, err := strconv.Atoi(strings.TrimSpace(value))
			if err != nil {
				return fmt.Errorf("无效整数: %q", value)
			}
			if v < 0 || v > 1000 {
				return fmt.Errorf("背光亮度必须在 0..1000 之间: %d", v)
			}
			level := uint16(v)
			opts.backlight = &level
			return nil
		}},
		{name: "emissivity", takesValue: true, meta: "0.1..1.0", help: "辐射率发射率 0.1..1.0", set: func(value string) error {
			v, err := strconv.ParseFloat(strings.TrimSpace(value), 32)
			if err != nil {
				return fmt.Errorf("无效数值: %q", value)
			}
			if math.IsNaN(v) || v < 0.1 || v > 1.0 {
				return fmt.Errorf("发射率必须在 0.1..1.0 之间: %v", v)
			}
			emissivity := float32(v)
			opts.emissivity = &emissivity
			return nil
		}},
		{name: "language", takesValue: true, meta: "en|zh", help: "系统语言 en/zh 或 0/1", set: func(value string) error {
			v, err := protocol.ParseLanguage(value)
			if err != nil {
				return err
			}
			opts.language = &v
			return nil
		}},
		{name: "scale", takesValue: true, meta: "nearest|bilinear", help: "热成像缩放插值 nearest/bilinear 或 0/1", set: func(value string) error {
			v, err := protocol.ParseScaleAlgorithm(value)
			if err != nil {
				return err
			}
			opts.scale = &v
			return nil
		}},
		{name: "reset", help: "恢复出厂默认设置", set: boolFlag(&opts.reset)},
	}
}

func (o configOptions) buildPatch() (protocol.SettingsPatch, bool) {
	var patch protocol.SettingsPatch
	changed := false

	if o.showMax != nil {
		patch.ShowMax = o.showMax
		changed = true
	}
	if o.showMin != nil {
		patch.ShowMin = o.showMin
		changed = true
	}
	if o.showCenter != nil {
		patch.ShowCenter = o.showCenter
		changed = true
	}
	if o.showHistogram != nil {
		patch.ShowHistogram = o.showHistogram
		changed = true
	}
	if o.style != nil {
		patch.Style = o.style
		changed = true
	}
	if o.fpsIndex != nil {
		patch.FPS = o.fpsIndex
		changed = true
	}
	if o.fps != nil {
		patch.FPSHz = o.fps
		changed = true
	}
	if o.date != nil {
		patch.Date = o.date
		changed = true
	}
	if o.time != nil {
		patch.Time = o.time
		changed = true
	}
	if o.syncTime {
		value := true
		patch.SyncTime = &value
		changed = true
	}
	if o.backlight != nil {
		patch.Backlight = o.backlight
		changed = true
	}
	if o.emissivity != nil {
		patch.Emissivity = o.emissivity
		changed = true
	}
	if o.language != nil {
		patch.Language = o.language
		changed = true
	}
	if o.scale != nil {
		patch.ScaleAlgorithm = o.scale
		changed = true
	}
	if o.reset {
		value := true
		patch.Reset = &value
		changed = true
	}
	return patch, changed
}

func executeConfig(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := configOptions{}
	cmd := &command{
		name:  "config",
		usage: "[get|set] [options]",
		brief: "通过 USB WinUSB 读取或设置设备内部参数与 RTC 时间",
		flags: configFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if len(pos) > 1 {
		fmt.Fprintf(errOut, "[错误] 多余的位置参数: %s\n", strings.Join(pos[1:], " "))
		return 2
	}
	if len(pos) == 1 {
		action := strings.ToLower(pos[0])
		if action != "get" && action != "set" {
			fmt.Fprintf(errOut, "[错误] 未知操作: %q（支持 get 或 set）\n", pos[0])
			return 2
		}
	}

	patch, changed := opts.buildPatch()

	client, err := openDevice()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 参数读写失败: %v\n", err)
		printDeviceBusyHint(err, errOut)
		return 1
	}
	defer closeDevice(client, errOut)

	if changed {
		if err := client.UpdateSettings(patch); err != nil {
			fmt.Fprintf(errOut, "[错误] 参数读写失败: %v\n", err)
			return 1
		}
		fmt.Fprintln(out, "[config] 所有参数已成功写入设备。")
	}

	settings, err := client.GetSettings()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 参数读写失败: %v\n", err)
		return 1
	}
	printSettings(out, settings)
	return 0
}

func printSettings(out io.Writer, settings protocol.Settings) {
	fmt.Fprintln(out)
	fmt.Fprintln(out, "=== C-thermal 设备当前配置 (SETTINGS) ===")
	fmt.Fprintf(out, "  最高温标记 (Max)   : %s\n", onOffLabel(settings.ShowMax))
	fmt.Fprintf(out, "  最低温标记 (Min)   : %s\n", onOffLabel(settings.ShowMin))
	fmt.Fprintf(out, "  中心温标记 (Center): %s\n", onOffLabel(settings.ShowCenter))
	fmt.Fprintf(out, "  直方图UI (Hist)    : %s\n", onOffLabel(settings.ShowHistogram))
	fmt.Fprintf(out, "  伪彩样式 (Style)   : %s\n", styleLabel(settings.Style))
	fmt.Fprintf(out, "  刷新率 (FPS)       : %g FPS\n", settings.FPS.Hz())
	fmt.Fprintf(out, "  设备 RTC 日期时间  : %04d-%02d-%02d %02d:%02d:%02d\n",
		settings.Year, settings.Month, settings.Day,
		settings.Hour, settings.Minute, settings.Second)
	fmt.Fprintf(out, "  背光亮度 (Backlit) : %d / 1000\n", settings.Backlight)
	fmt.Fprintf(out, "  辐射率 (Emissivity): %.2f\n", settings.Emissivity)
	fmt.Fprintf(out, "  系统语言 (Language): %s\n", languageLabel(settings.Language))
	if settings.HasScaleAlgorithm {
		fmt.Fprintf(out, "  插值方式 (Scale)   : %s\n", scaleLabel(settings.ScaleAlgorithm))
	}
}

func onOffLabel(value bool) string {
	if value {
		return "开启 (ON)"
	}
	return "关闭 (OFF)"
}

func styleLabel(style protocol.GradientStyle) string {
	switch style {
	case protocol.StyleIron:
		return "铁红 (Iron)"
	case protocol.StyleRainbow:
		return "彩虹 (Rainbow)"
	case protocol.StyleWhiteHot:
		return "白热 (White Hot)"
	case protocol.StyleBlackHot:
		return "黑热 (Black Hot)"
	default:
		return style.String()
	}
}

func languageLabel(language protocol.Language) string {
	switch language {
	case protocol.LanguageEN:
		return "English (en)"
	case protocol.LanguageZH:
		return "简体中文 (zh)"
	default:
		return fmt.Sprintf("%d", byte(language))
	}
}

func scaleLabel(scale protocol.ScaleAlgorithm) string {
	switch scale {
	case protocol.ScaleNearestNeighbor:
		return "最近邻 (nearest)"
	case protocol.ScaleBilinearFast:
		return "双线性 (bilinear)"
	default:
		return fmt.Sprintf("%d", byte(scale))
	}
}
