package main

import (
	"bytes"
	"context"
	"encoding/binary"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
)

func writeValidFirmwareBin(t *testing.T, path string, reset uint32) {
	t.Helper()
	data := make([]byte, 512)
	binary.LittleEndian.PutUint32(data[0:], 0x20020000)
	binary.LittleEndian.PutUint32(data[4:], reset)
	if err := os.WriteFile(path, data, 0o644); err != nil {
		t.Fatalf("写入测试镜像失败: %v", err)
	}
}

func TestExecuteUF2DefaultOutput(t *testing.T) {
	dir := t.TempDir()
	bin := filepath.Join(dir, "app.bin")
	writeValidFirmwareBin(t, bin, 0x08010101)

	var out, errOut bytes.Buffer
	code := executeUF2(context.Background(), []string{bin}, &out, &errOut)
	if code != 0 {
		t.Fatalf("executeUF2() = %d, stderr = %s", code, errOut.String())
	}
	if !strings.Contains(out.String(), "[完成]") {
		t.Fatalf("输出缺少完成标记: %s", out.String())
	}
	uf2Path := strings.TrimSuffix(bin, filepath.Ext(bin)) + ".uf2"
	info, err := os.Stat(uf2Path)
	if err != nil || info.Size() == 0 {
		t.Fatalf("默认输出文件未生成: %v", err)
	}
}

func TestExecuteUF2OutFlagPositions(t *testing.T) {
	dir := t.TempDir()
	bin := filepath.Join(dir, "app.bin")
	writeValidFirmwareBin(t, bin, 0x08010101)

	cases := []struct {
		name string
		args func(string) []string
	}{
		{"before", func(out string) []string { return []string{"-o", out, bin} }},
		{"after", func(out string) []string { return []string{bin, "-o", out} }},
	}
	for _, tc := range cases {
		outPath := filepath.Join(dir, tc.name+".uf2")
		var out, errOut bytes.Buffer
		if code := executeUF2(context.Background(), tc.args(outPath), &out, &errOut); code != 0 {
			t.Fatalf("%s: executeUF2() = %d, stderr = %s", tc.name, code, errOut.String())
		}
		if info, err := os.Stat(outPath); err != nil || info.Size() == 0 {
			t.Fatalf("%s: 指定输出文件未生成: %v", tc.name, err)
		}
	}
}

func TestExecuteUF2CustomBase(t *testing.T) {
	dir := t.TempDir()
	bin := filepath.Join(dir, "custom.bin")
	writeValidFirmwareBin(t, bin, 0x08020101)
	outPath := filepath.Join(dir, "custom.uf2")

	var out, errOut bytes.Buffer
	args := []string{"--base", "0x08020000", bin, "-o", outPath}
	if code := executeUF2(context.Background(), args, &out, &errOut); code != 0 {
		t.Fatalf("executeUF2() = %d, stderr = %s", code, errOut.String())
	}
	if !strings.Contains(out.String(), "0x08020000") {
		t.Fatalf("输出未体现自定义基址: %s", out.String())
	}
}

func TestExecuteUF2MissingInput(t *testing.T) {
	for _, args := range [][]string{nil, {"missing.bin"}} {
		var out, errOut bytes.Buffer
		if code := executeUF2(context.Background(), args, &out, &errOut); code != 2 {
			t.Fatalf("executeUF2(%v) = %d, 期望 2", args, code)
		}
	}
}

func TestExecuteUF2InvalidImage(t *testing.T) {
	dir := t.TempDir()
	bin := filepath.Join(dir, "bad.bin")
	if err := os.WriteFile(bin, make([]byte, 512), 0o644); err != nil {
		t.Fatal(err)
	}
	var out, errOut bytes.Buffer
	if code := executeUF2(context.Background(), []string{bin}, &out, &errOut); code != 1 {
		t.Fatalf("executeUF2() = %d, stderr = %s", code, errOut.String())
	}
	if !strings.Contains(errOut.String(), "UF2 生成失败") {
		t.Fatalf("错误信息不符合预期: %s", errOut.String())
	}
}

func TestExecuteUF2Help(t *testing.T) {
	cases := [][]string{{"--help"}, {"-h"}}
	for _, args := range cases {
		var out, errOut bytes.Buffer
		if code := executeUF2(context.Background(), args, &out, &errOut); code != 0 {
			t.Fatalf("executeUF2(%v) = %d, 期望 0", args, code)
		}
		if !strings.Contains(out.String(), "用法: cthermal uf2") {
			t.Fatalf("帮助未输出到 out: %s", out.String())
		}
	}
	var out, errOut bytes.Buffer
	if code := execute(context.Background(), []string{"help", "uf2"}, &out, &errOut); code != 0 {
		t.Fatalf("help uf2 = %d, 期望 0", code)
	}
}

func TestExecuteUF2InvalidFlag(t *testing.T) {
	var out, errOut bytes.Buffer
	if code := executeUF2(context.Background(), []string{"--bogus"}, &out, &errOut); code != 2 {
		t.Fatalf("executeUF2(--bogus) = %d, 期望 2", code)
	}
}

func TestExecuteSniffHelp(t *testing.T) {
	cases := [][]string{{"--help"}, {"-h"}, {"help"}}
	for _, args := range cases {
		var out, errOut bytes.Buffer
		if code := executeSniff(context.Background(), args, &out, &errOut); code != 0 {
			t.Fatalf("executeSniff(%v) = %d, 期望 0", args, code)
		}
		if !strings.Contains(out.String(), "cthermal sniff capture") {
			t.Fatalf("帮助未输出到 out: %s", out.String())
		}
	}
	var out, errOut bytes.Buffer
	if code := execute(context.Background(), []string{"help", "sniff"}, &out, &errOut); code != 0 {
		t.Fatalf("help sniff = %d, 期望 0", code)
	}
	if !strings.Contains(out.String(), "cthermal sniff decode") {
		t.Fatalf("help sniff 未输出帮助: %s", out.String())
	}
}

func TestParseSniffArgsMixed(t *testing.T) {
	capture, err := parseSniffArgs([]string{
		"capture", "--seconds", "3", "--run", "ping", "--out", "cap.pcap",
		"--hub", "2", "--max-hub", "5", "--snaplen", "9000",
		"--settle", "0.5", "--tail", "0.2", "--json", "--hex", "--addr", "9", "--msc",
	})
	if err != nil {
		t.Fatalf("capture 参数解析失败: %v", err)
	}
	if capture.cmd != "capture" || capture.seconds != 3 || capture.run != "ping" ||
		capture.out != "cap.pcap" || capture.hub != 2 || capture.maxHub != 5 ||
		capture.snaplen != 9000 || capture.settle != 0.5 || capture.tail != 0.2 ||
		!capture.json || !capture.hex || !capture.msc || capture.addr != 9 {
		t.Fatalf("capture 解析结果不符合预期: %+v", capture)
	}

	decode, err := parseSniffArgs([]string{"decode", "--hub", "4", "cap.pcap", "--json", "--addr", "7", "--hex"})
	if err != nil {
		t.Fatalf("decode 参数解析失败: %v", err)
	}
	if decode.cmd != "decode" || decode.pcap != "cap.pcap" || decode.hub != 4 ||
		decode.addr != 7 || !decode.json || !decode.hex || decode.msc {
		t.Fatalf("decode 解析结果不符合预期: %+v", decode)
	}

	hubs, err := parseSniffArgs([]string{"hubs", "--max-hub", "3", "--json"})
	if err != nil {
		t.Fatalf("hubs 参数解析失败: %v", err)
	}
	if hubs.cmd != "hubs" || hubs.maxHub != 3 || !hubs.json {
		t.Fatalf("hubs 解析结果不符合预期: %+v", hubs)
	}
}

func TestExecuteSniffElevateAddsSubcommandPrefix(t *testing.T) {
	oldAdmin, oldRelaunch := sniffIsAdmin, sniffRelaunch
	defer func() {
		sniffIsAdmin = oldAdmin
		sniffRelaunch = oldRelaunch
	}()
	sniffIsAdmin = func() bool { return false }

	var calls [][]string
	var logs []string
	sniffRelaunch = func(args []string, logPath string) (int, error) {
		calls = append(calls, append([]string(nil), args...))
		logs = append(logs, logPath)
		return 0, nil
	}

	inputs := [][]string{
		{"capture", "--seconds", "0.01"},
		{"hubs", "--json"},
	}
	for _, input := range inputs {
		var out, errOut bytes.Buffer
		if code := executeSniff(context.Background(), input, &out, &errOut); code != 0 {
			t.Fatalf("executeSniff(%v) = %d, stderr = %s", input, code, errOut.String())
		}
	}
	if len(calls) != len(inputs) {
		t.Fatalf("提权重启次数 = %d, 期望 %d", len(calls), len(inputs))
	}
	for i, input := range inputs {
		if logs[i] == "" {
			t.Fatalf("第 %d 次提权未传入日志路径", i)
		}
		want := append(append([]string{"sniff"}, input...), "--_elevated-log", logs[i])
		if !reflect.DeepEqual(calls[i], want) {
			t.Fatalf("第 %d 次提权参数 = %v, 期望 %v", i, calls[i], want)
		}
	}
}

func TestExecuteSniffElevatedLogRedirect(t *testing.T) {
	cases := []struct {
		name string
		args func(string) []string
	}{
		{"separate", func(logPath string) []string {
			return []string{"capture", "--help", "--_elevated-log", logPath}
		}},
		{"equals", func(logPath string) []string {
			return []string{"capture", "--help", "--_elevated-log=" + logPath}
		}},
	}
	for _, tc := range cases {
		logPath := filepath.Join(t.TempDir(), tc.name+".log")
		var out, errOut bytes.Buffer
		if code := executeSniff(context.Background(), tc.args(logPath), &out, &errOut); code != 0 {
			t.Fatalf("%s: executeSniff() = %d, stderr = %s", tc.name, code, errOut.String())
		}
		if out.Len() != 0 || errOut.Len() != 0 {
			t.Fatalf("%s: 提权日志模式下不应写回原输出, out=%q err=%q", tc.name, out.String(), errOut.String())
		}
		data, err := os.ReadFile(logPath)
		if err != nil {
			t.Fatalf("%s: 读取提权日志失败: %v", tc.name, err)
		}
		text := string(data)
		if !strings.Contains(text, "cthermal sniff capture") {
			t.Fatalf("%s: 日志未包含帮助内容: %s", tc.name, text)
		}
		if strings.Contains(text, "--_elevated-log") {
			t.Fatalf("%s: 日志中残留提权参数: %s", tc.name, text)
		}
	}
}

func TestExecuteSniffDecodeMissingPcap(t *testing.T) {
	var out, errOut bytes.Buffer
	if code := executeSniff(context.Background(), []string{"decode"}, &out, &errOut); code != 2 {
		t.Fatalf("decode 缺少 pcap = %d, 期望 2", code)
	}
	if !strings.Contains(errOut.String(), "pcap") {
		t.Fatalf("错误信息未提及 pcap: %s", errOut.String())
	}
}

func TestExecuteSniffDecodeMissingFile(t *testing.T) {
	pcap := filepath.Join(t.TempDir(), "missing.pcap")
	var out, errOut bytes.Buffer
	if code := executeSniff(context.Background(), []string{"decode", pcap}, &out, &errOut); code != 1 {
		t.Fatalf("decode 文件不存在 = %d, 期望 1", code)
	}
	if !strings.Contains(errOut.String(), "找不到抓包文件") {
		t.Fatalf("错误信息不符合预期: %s", errOut.String())
	}
}

func TestExecuteSniffInvalidArgs(t *testing.T) {
	cases := [][]string{
		nil,
		{"bogus"},
		{"capture", "--bogus"},
		{"hubs", "--hub", "1"},
		{"decode", "a.pcap", "b.pcap"},
	}
	for _, args := range cases {
		var out, errOut bytes.Buffer
		if code := executeSniff(context.Background(), args, &out, &errOut); code != 2 {
			t.Fatalf("executeSniff(%v) = %d, 期望 2", args, code)
		}
	}
}
