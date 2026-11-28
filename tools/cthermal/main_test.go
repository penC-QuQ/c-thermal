package main

import (
	"bytes"
	"context"
	"image"
	"image/color"
	"regexp"
	"strings"
	"testing"
	"unicode/utf8"

	"cthermal-tools/internal/protocol"
)

func TestParseBoolFlag(t *testing.T) {
	cases := []struct {
		input string
		want  bool
	}{
		{"on", true},
		{"ON", true},
		{"1", true},
		{"true", true},
		{"TRUE", true},
		{"yes", true},
		{" off ", false},
		{"0", false},
		{"false", false},
		{"no", false},
	}
	for _, tc := range cases {
		got, err := parseBoolFlag(tc.input)
		if err != nil {
			t.Fatalf("parseBoolFlag(%q) 返回错误: %v", tc.input, err)
		}
		if got != tc.want {
			t.Errorf("parseBoolFlag(%q) = %v, 期望 %v", tc.input, got, tc.want)
		}
	}

	for _, input := range []string{"", "maybe", "2", "y"} {
		if _, err := parseBoolFlag(input); err == nil {
			t.Errorf("parseBoolFlag(%q) 期望返回错误", input)
		}
	}
}

func TestRenderANSIScreenSizeAndSequences(t *testing.T) {
	img := image.NewRGBA(image.Rect(0, 0, 320, 240))
	for y := 0; y < 240; y++ {
		for x := 0; x < 320; x++ {
			img.SetRGBA(x, y, color.RGBA{R: uint8(x), G: uint8(y), B: uint8((x + y) % 256), A: 255})
		}
	}

	var out bytes.Buffer
	if err := renderANSIScreen(&out, img, asciiColumns, asciiRows); err != nil {
		t.Fatalf("renderANSIScreen 返回错误: %v", err)
	}

	rendered := out.String()
	if !strings.Contains(rendered, "\x1b[38;2;") {
		t.Error("输出缺少 ANSI 24 位前景色序列")
	}
	if !strings.Contains(rendered, "\x1b[48;2;") {
		t.Error("输出缺少 ANSI 24 位背景色序列")
	}
	if !strings.Contains(rendered, "\x1b[0m") {
		t.Error("输出缺少 ANSI 颜色重置序列")
	}
	if !strings.Contains(rendered, "▀") {
		t.Error("输出缺少半块字符 ▀")
	}

	ansi := regexp.MustCompile(`\x1b\[[0-9;]*m`)
	plain := ansi.ReplaceAllString(rendered, "")
	lines := strings.Split(strings.TrimSuffix(plain, "\n"), "\n")
	wantLines := (asciiRows + 1) / 2
	if len(lines) != wantLines {
		t.Fatalf("ASCII 渲染行数 = %d, 期望 %d", len(lines), wantLines)
	}
	for index, line := range lines {
		if got := utf8.RuneCountInString(line); got != asciiColumns {
			t.Errorf("第 %d 行宽度 = %d, 期望 %d", index, got, asciiColumns)
		}
		if strings.Trim(line, "▀") != "" {
			t.Errorf("第 %d 行包含非半块字符: %q", index, line)
		}
	}
}

func TestRenderANSIScreenRejectsInvalidImage(t *testing.T) {
	var out bytes.Buffer
	if err := renderANSIScreen(&out, nil, asciiColumns, asciiRows); err == nil {
		t.Error("nil 图像期望返回错误")
	}
	if err := renderANSIScreen(&out, image.NewRGBA(image.Rect(0, 0, 4, 4)), 0, 10); err == nil {
		t.Error("非法尺寸期望返回错误")
	}
}

func TestConfigPatchFromArgs(t *testing.T) {
	opts := configOptions{}
	cmd := &command{name: "config", flags: configFlagDefs(&opts)}
	pos, err := cmd.parse([]string{
		"set",
		"--show-max", "on",
		"--show-histogram", "no",
		"--style", "rainbow",
		"--fps", "16",
		"--date", "2026-11-20",
		"--time", "08:30",
		"--sync-time",
		"--backlight", "500",
		"--emissivity", "0.95",
		"--language", "zh",
		"--scale", "nearest",
		"--reset",
	})
	if err != nil {
		t.Fatalf("解析 config 参数失败: %v", err)
	}
	if len(pos) != 1 || pos[0] != "set" {
		t.Fatalf("位置参数 = %v, 期望 [set]", pos)
	}

	patch, changed := opts.buildPatch()
	if !changed {
		t.Fatal("buildPatch 未标记为已修改")
	}
	if patch.ShowMax == nil || !*patch.ShowMax {
		t.Error("ShowMax 缺失或不为 true")
	}
	if patch.ShowHistogram == nil || *patch.ShowHistogram {
		t.Error("ShowHistogram 缺失或不为 false")
	}
	if patch.Style == nil || *patch.Style != protocol.StyleRainbow {
		t.Error("Style 应为 rainbow")
	}
	if patch.FPSHz == nil || *patch.FPSHz != 16 {
		t.Error("FPSHz 应为 16")
	}
	if patch.Date == nil || *patch.Date != "2026-11-20" {
		t.Error("Date 应为 2026-11-20")
	}
	if patch.Time == nil || *patch.Time != "08:30" {
		t.Error("Time 应为 08:30")
	}
	if patch.SyncTime == nil || !*patch.SyncTime {
		t.Error("SyncTime 应为 true")
	}
	if patch.Backlight == nil || *patch.Backlight != 500 {
		t.Error("Backlight 应为 500")
	}
	if patch.Emissivity == nil || *patch.Emissivity != 0.95 {
		t.Error("Emissivity 应为 0.95")
	}
	if patch.Language == nil || *patch.Language != protocol.LanguageZH {
		t.Error("Language 应为 zh")
	}
	if patch.ScaleAlgorithm == nil || *patch.ScaleAlgorithm != protocol.ScaleNearestNeighbor {
		t.Error("ScaleAlgorithm 应为 nearest")
	}
	if patch.Reset == nil || !*patch.Reset {
		t.Error("Reset 应为 true")
	}
}

func TestConfigPatchFPSIndex(t *testing.T) {
	opts := configOptions{}
	cmd := &command{name: "config", flags: configFlagDefs(&opts)}
	if _, err := cmd.parse([]string{"--fps-index", "3"}); err != nil {
		t.Fatalf("解析 --fps-index 失败: %v", err)
	}
	patch, changed := opts.buildPatch()
	if !changed {
		t.Fatal("buildPatch 未标记为已修改")
	}
	if patch.FPS == nil || *patch.FPS != protocol.FPS4 {
		t.Fatalf("FPS = %v, 期望 FPS4", patch.FPS)
	}
	if patch.FPSHz != nil {
		t.Error("仅传 --fps-index 时 FPSHz 应为 nil")
	}
}

func TestConfigPatchEmpty(t *testing.T) {
	opts := configOptions{}
	patch, changed := opts.buildPatch()
	if changed {
		t.Error("空配置不应标记为已修改")
	}
	if patch != (protocol.SettingsPatch{}) {
		t.Error("空配置应返回零值 SettingsPatch")
	}
}

func TestConfigInvalidValues(t *testing.T) {
	cases := [][]string{
		{"--show-max", "maybe"},
		{"--fps-index", "9"},
		{"--fps", "0"},
		{"--backlight", "1200"},
		{"--emissivity", "0.01"},
		{"--language", "fr"},
		{"--style", "unknown"},
		{"--scale", "cubic"},
	}
	for _, args := range cases {
		opts := configOptions{}
		cmd := &command{name: "config", flags: configFlagDefs(&opts)}
		if _, err := cmd.parse(args); err == nil {
			t.Errorf("参数 %v 期望返回错误", args)
		}
	}
}

func TestSubcommandHelp(t *testing.T) {
	var out, errOut bytes.Buffer
	code := execute(context.Background(), []string{"build", "--help"}, &out, &errOut)
	if code != 0 {
		t.Fatalf("build --help 返回码 = %d, 期望 0", code)
	}
	text := out.String()
	if !strings.Contains(text, "用法: cthermal build") {
		t.Errorf("帮助缺少用法行:\n%s", text)
	}
	if !strings.Contains(text, "--rebuild") || !strings.Contains(text, "--project") {
		t.Errorf("帮助缺少 build 参数:\n%s", text)
	}

	out.Reset()
	errOut.Reset()
	code = execute(context.Background(), []string{"--help"}, &out, &errOut)
	if code != 0 {
		t.Fatalf("--help 返回码 = %d, 期望 0", code)
	}
	for _, name := range []string{"build", "flash", "ports", "monitor", "run", "ping", "key", "screen", "config"} {
		if !strings.Contains(out.String(), name) {
			t.Errorf("根帮助缺少子命令 %s", name)
		}
	}
}

func TestInvalidArgumentsExitCode2(t *testing.T) {
	cases := [][]string{
		{},
		{"no-such-command"},
		{"build", "--no-such-flag"},
		{"flash", "--backend", "bad"},
		{"key", "left", "right"},
		{"config", "bogus"},
		{"monitor", "--duration", "0"},
		{"build", "--project", "firmware"},
	}
	for _, args := range cases {
		var out, errOut bytes.Buffer
		if code := execute(context.Background(), args, &out, &errOut); code != 2 {
			t.Errorf("execute(%v) 返回码 = %d, 期望 2（stderr: %s）", args, code, errOut.String())
		}
	}
}
