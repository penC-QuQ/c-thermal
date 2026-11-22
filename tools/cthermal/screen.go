package main

import (
	"context"
	"fmt"
	"io"
)

type screenOptions struct {
	output string
	ascii  bool
	view   bool
	fps    float64
}

func screenFlagDefs(opts *screenOptions) []*flagDef {
	return []*flagDef{
		{name: "output", aliases: []string{"o"}, takesValue: true, meta: "PATH", help: "保存截图路径（默认 screen.png）", set: stringFlag(&opts.output)},
		{name: "ascii", help: "在终端用 ANSI 半块字符打印缩略屏幕画面", set: boolFlag(&opts.ascii)},
		{name: "view", aliases: []string{"live"}, help: "实时预览（CLI 下仅提示改用原生 GUI）", set: boolFlag(&opts.view)},
		{name: "fps", takesValue: true, meta: "N", help: "实时预览限速，0 表示不限速（兼容参数）", set: floatFlag(&opts.fps)},
	}
}

func executeScreen(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := screenOptions{output: "screen.png"}
	cmd := &command{
		name:  "screen",
		usage: "[options]",
		brief: "通过 USB WinUSB 获取屏幕截图、ASCII 预览",
		flags: screenFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	if opts.view && !opts.ascii {
		printScreenViewHint(out)
		return 0
	}

	client, err := openDevice()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 屏幕操作失败: %v\n", err)
		printDeviceBusyHint(err, errOut)
		return 1
	}
	defer closeDevice(client, errOut)

	if opts.ascii {
		img, err := client.GetScreenImage(ctx)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] 屏幕操作失败: %v\n", err)
			return 1
		}
		if err := renderANSIScreen(out, img, asciiColumns, asciiRows); err != nil {
			fmt.Fprintf(errOut, "[错误] 屏幕操作失败: %v\n", err)
			return 1
		}
	}

	if opts.view {
		printScreenViewHint(out)
		return 0
	}

	if err := client.SaveScreenshotPNG(ctx, opts.output); err != nil {
		fmt.Fprintf(errOut, "[错误] 屏幕操作失败: %v\n", err)
		return 1
	}
	fmt.Fprintf(out, "[screen] 屏幕截图已成功保存至: %s\n", opts.output)
	return 0
}

func printScreenViewHint(out io.Writer) {
	fmt.Fprintln(out, "[screen] 图形实时预览将由 C-thermal Studio 原生 GUI 提供，CLI 下可使用 --ascii 或 -o 保存截图。")
}
