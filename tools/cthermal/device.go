package main

import (
	"context"
	"fmt"
	"io"
	"strings"
	"time"

	"cthermal-tools/internal/protocol"
	"cthermal-tools/internal/transport"
)

func openDevice() (*protocol.Client, error) {
	client := protocol.NewClient(transport.NewWinUSB(transport.Options{}))
	if err := client.Open(); err != nil {
		return nil, err
	}
	return client, nil
}

func closeDevice(client *protocol.Client, errOut io.Writer) {
	if client == nil {
		return
	}
	if err := client.Close(); err != nil {
		fmt.Fprintf(errOut, "[警告] 关闭设备失败: %v\n", err)
	}
}

func executePing(_ context.Context, args []string, out, errOut io.Writer) int {
	cmd := &command{
		name:  "ping",
		brief: "通过 USB WinUSB 检测固件连接状态与版本分辨率",
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	client, err := openDevice()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] PING 失败: %v\n", err)
		printDeviceBusyHint(err, errOut)
		return 1
	}
	defer closeDevice(client, errOut)

	info, err := client.Ping()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] PING 失败: %v\n", err)
		return 1
	}

	fmt.Fprintln(out, "=== C-thermal 设备连接成功 (PING) ===")
	fmt.Fprintf(out, "  分辨率     : %d x %d\n", info.Width, info.Height)
	fmt.Fprintf(out, "  像素格式   : 0x%02X (RGB565 SWAP)\n", info.PixelFormat)
	fmt.Fprintf(out, "  固件版本   : v%s\n", info.Version())
	return 0
}

type keyOptions struct {
	count    int
	hold     int
	interval int
	seq      string
}

func keyFlagDefs(opts *keyOptions) []*flagDef {
	return []*flagDef{
		{name: "count", takesValue: true, meta: "N", help: "重复按键次数（默认 1）", set: intFlag(&opts.count)},
		{name: "hold", takesValue: true, meta: "MS", help: "按住按键时长毫秒（默认 60ms）", set: intFlag(&opts.hold)},
		{name: "interval", takesValue: true, meta: "MS", help: "多次按键间隔毫秒（默认 150ms）", set: intFlag(&opts.interval)},
		{name: "seq", takesValue: true, meta: "SCRIPT", help: "自动化测试序列，例如: 'enter,wait:600,right,shot:test.png'", set: stringFlag(&opts.seq)},
	}
}

func executeKey(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := keyOptions{count: 1, hold: 60, interval: 150}
	cmd := &command{
		name:  "key",
		usage: "[key_name] [options]",
		brief: "通过 USB WinUSB 模拟按键或执行自动化测试序列",
		flags: keyFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if len(pos) > 1 {
		fmt.Fprintf(errOut, "[错误] 多余的位置参数: %s\n", strings.Join(pos[1:], " "))
		return 2
	}
	if opts.count < 0 {
		fmt.Fprintf(errOut, "[错误] --count 不能为负数: %d\n", opts.count)
		return 2
	}
	if opts.hold < 0 || opts.hold > 65535 {
		fmt.Fprintf(errOut, "[错误] --hold 必须在 0..65535 毫秒之间: %d\n", opts.hold)
		return 2
	}
	if opts.interval < 0 {
		fmt.Fprintf(errOut, "[错误] --interval 不能为负数: %d\n", opts.interval)
		return 2
	}

	if opts.seq == "" && len(pos) == 0 {
		fmt.Fprintln(errOut, "[错误] 请指定按键名称（left, right, enter/up, power/snap）或使用 --seq。")
		return 2
	}

	var key protocol.Key
	if opts.seq == "" {
		parsed, err := protocol.ParseKey(pos[0])
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 2
		}
		key = parsed
	}

	client, err := openDevice()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 按键模拟失败: %v\n", err)
		printDeviceBusyHint(err, errOut)
		return 1
	}
	defer closeDevice(client, errOut)

	if opts.seq != "" {
		fmt.Fprintf(out, "[key] 执行自动化序列: %s\n", opts.seq)
		if err := client.RunSequence(ctx, opts.seq); err != nil {
			fmt.Fprintf(errOut, "[错误] 按键模拟失败: %v\n", err)
			return 1
		}
		return 0
	}

	fmt.Fprintf(out, "[key] 发送按键 %s, count=%d, hold=%dms, interval=%dms\n", pos[0], opts.count, opts.hold, opts.interval)
	if err := client.PressKey(ctx, key, opts.count, uint16(opts.hold), time.Duration(opts.interval)*time.Millisecond); err != nil {
		fmt.Fprintf(errOut, "[错误] 按键模拟失败: %v\n", err)
		return 1
	}
	return 0
}
