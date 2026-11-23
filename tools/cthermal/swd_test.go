package main

import (
	"bytes"
	"strings"
	"testing"
)

func TestSWDHelp(t *testing.T) {
	var out, errOut bytes.Buffer
	code := executeSWD(nil, nil, &out, &errOut)
	if code != 2 {
		t.Fatalf("无参数应返回 2，实际 %d", code)
	}
	if !strings.Contains(errOut.String(), "swd") {
		t.Fatalf("帮助信息异常: %q", errOut.String())
	}

	out.Reset()
	errOut.Reset()
	if code := executeSWD(nil, []string{"--help"}, &out, &errOut); code != 0 {
		t.Fatalf("--help 应返回 0，实际 %d", code)
	}
	for _, want := range []string{"tasks", "watch", "bt", "scb"} {
		if !strings.Contains(out.String(), want) {
			t.Errorf("帮助缺少子命令 %q", want)
		}
	}
}

func TestSWDUnknownSubcommand(t *testing.T) {
	var out, errOut bytes.Buffer
	if code := executeSWD(nil, []string{"nope"}, &out, &errOut); code != 2 {
		t.Fatalf("未知子命令应返回 2，实际 %d", code)
	}
	if !strings.Contains(errOut.String(), "未知的 swd 子命令") {
		t.Fatalf("错误信息异常: %q", errOut.String())
	}
}

func TestDecodeFault(t *testing.T) {
	// DIVBYZERO(bit25) + BFARVALID(bit15)
	got := decodeFault(1<<25|1<<15, 0)
	joined := strings.Join(got, "|")
	if !strings.Contains(joined, "整数除零") {
		t.Errorf("未识别除零: %v", got)
	}
	if !strings.Contains(joined, "BFARVALID") {
		t.Errorf("未识别 BFARVALID: %v", got)
	}

	// IMPRECISERR + FORCED
	got = decodeFault(1<<10, 1<<30)
	joined = strings.Join(got, "|")
	if !strings.Contains(joined, "非精确") {
		t.Errorf("未识别 IMPRECISERR: %v", got)
	}
	if !strings.Contains(joined, "FORCED") {
		t.Errorf("未识别 FORCED: %v", got)
	}

	// INVSTATE 是函数指针丢失 Thumb 位的典型症状，提示要够明确
	got = decodeFault(1<<17, 0)
	if !strings.Contains(strings.Join(got, "|"), "Thumb") {
		t.Errorf("INVSTATE 提示不够明确: %v", got)
	}

	if got := decodeFault(0, 0); len(got) != 1 || !strings.Contains(got[0], "未识别") {
		t.Errorf("全 0 时应给出「未识别」提示: %v", got)
	}
}

func TestFirstIdent(t *testing.T) {
	cases := map[string]string{
		"thermal_state":           "thermal_state",
		"thermal_state.seq":       "thermal_state",
		"thermal_snapshot_buf[1]": "thermal_snapshot_buf",
		"a.b[2].c":                "a",
	}
	for in, want := range cases {
		if got := firstIdent(in); got != want {
			t.Errorf("firstIdent(%q) = %q, want %q", in, got, want)
		}
	}
}

func TestInAllowedRegion(t *testing.T) {
	cases := []struct {
		addr uint64
		size int
		want bool
	}{
		{0x20000000, 4, true},  // SRAM 起点
		{0x20068000, 4, true},  // RW_IRAM1 内
		{0x08010000, 4, true},  // Flash App 起点
		{0x080FF000, 4, true},  // Flash 末尾附近
		{0x40003004, 4, false}, // IWDG 寄存器
		{0xE000ED28, 4, false}, // SCB 寄存器
		{0x10000000, 4, false}, // 非内存区
		{0x1FFFFFFC, 8, false}, // 跨越 SRAM 起点
	}
	for _, c := range cases {
		if got := inAllowedRegion(c.addr, c.size); got != c.want {
			t.Errorf("inAllowedRegion(0x%08X, %d) = %v, want %v", c.addr, c.size, got, c.want)
		}
	}
}

func TestResolveAXFDefault(t *testing.T) {
	// 仓库里已有编译产物，默认解析应当成功
	p, err := resolveAXF("")
	if err != nil {
		t.Skipf("未编译固件，跳过: %v", err)
	}
	if !strings.HasSuffix(p, "thermal_camera.axf") {
		t.Fatalf("解析到非预期文件: %s", p)
	}
}

func TestResolveAXFMissing(t *testing.T) {
	if _, err := resolveAXF("不存在的文件.axf"); err == nil {
		t.Fatal("期望报错，实际成功")
	}
}
