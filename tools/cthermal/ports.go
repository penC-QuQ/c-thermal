package main

import (
	"context"
	"fmt"
	"io"

	"cthermal-tools/internal/serial"
)

func executePorts(_ context.Context, args []string, out, errOut io.Writer) int {
	cmd := &command{
		name:  "ports",
		brief: "列出当前可用串口并标注调试器/串口芯片",
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	ports, err := serial.ListPorts()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 枚举串口失败: %v\n", err)
		return 1
	}
	if len(ports) == 0 {
		fmt.Fprintln(out, "当前未检测到任何串口设备。")
		return 0
	}

	fmt.Fprintf(out, "检测到 %d 个串口设备:\n", len(ports))
	for _, port := range ports {
		label, _ := serial.ClassifyPort(port.Description, port.HWID)
		tag := ""
		if label != "" {
			tag = fmt.Sprintf(" [调试器/USB串口: %s]", label)
		}
		fmt.Fprintf(out, "  %-6s | %s%s\n", port.Device, port.Description, tag)
		fmt.Fprintf(out, "           HWID: %s\n", port.HWID)
	}
	return 0
}
