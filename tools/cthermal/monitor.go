package main

import (
	"context"
	"fmt"
	"io"
	"time"

	"cthermal-tools/internal/serial"
)

type monitorOptions struct {
	port     string
	vcp      bool
	baud     int
	duration float64
	until    string
	failOn   []string
	resetDTR bool
}

func monitorFlagDefs(opts *monitorOptions) []*flagDef {
	return []*flagDef{
		{name: "port", takesValue: true, meta: "COMx", help: "串口设备名（如 COM5）；省略时自动匹配", set: stringFlag(&opts.port)},
		{name: "vcp", help: "改为监听固件的 USB 虚拟串口（按 VID:PID=FFE7:0721 匹配）", set: boolFlag(&opts.vcp)},
		{name: "baud", takesValue: true, meta: "N", help: "串口波特率（默认 115200）", set: intFlag(&opts.baud)},
		{name: "duration", takesValue: true, meta: "SEC", help: "最大监听时长（秒，默认 5.0）", set: floatFlag(&opts.duration)},
		{name: "until", takesValue: true, meta: "TEXT", help: "匹配到指定字符串时提前成功退出", set: stringFlag(&opts.until)},
		{name: "fail-on", takesValue: true, meta: "TEXT", help: "匹配到指定错误字符串时立即失败退出，可多次指定", set: appendStringFlag(&opts.failOn)},
		{name: "reset-dtr", help: "打开串口后发送 DTR 复位脉冲", set: boolFlag(&opts.resetDTR)},
	}
}

func executeMonitorCommand(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := monitorOptions{baud: 115200, duration: 5.0}
	cmd := &command{
		name:  "monitor",
		usage: "[options]",
		brief: "监听串口日志并支持关键字判定",
		flags: monitorFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	return doMonitor(ctx, opts, out, errOut)
}

func doMonitor(ctx context.Context, opts monitorOptions, out, errOut io.Writer) int {
	if opts.duration <= 0 {
		fmt.Fprintf(errOut, "[错误] --duration 必须大于 0，当前值: %g\n", opts.duration)
		return 2
	}
	if opts.baud <= 0 {
		fmt.Fprintf(errOut, "[错误] --baud 必须大于 0，当前值: %d\n", opts.baud)
		return 2
	}

	result, err := serial.Monitor(ctx, serial.MonitorOptions{
		Port:     opts.port,
		VCP:      opts.vcp,
		Baud:     opts.baud,
		Duration: time.Duration(opts.duration * float64(time.Second)),
		Until:    opts.until,
		FailOn:   opts.failOn,
		ResetDTR: opts.resetDTR,
		Out:      out,
	})
	if err != nil {
		if ctx.Err() != nil {
			fmt.Fprintln(errOut, "[monitor] 已中断。")
			return 130
		}
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 2
	}
	return result.ExitCode
}
