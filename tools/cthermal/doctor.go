package main

import (
	"context"
	"fmt"
	"io"
	"os"
	"strings"

	"cthermal-tools/internal/keil"
	"cthermal-tools/internal/serial"
	"cthermal-tools/internal/transport"
)

type doctorOptions struct {
	repo    string
	uv4Path string
	project string
}

type doctorResult struct {
	ok   int
	warn int
	fail int
}

func (r *doctorResult) line(out io.Writer, status, name, detail string) {
	switch status {
	case "OK":
		r.ok++
	case "WARN":
		r.warn++
	case "FAIL":
		r.fail++
	}
	fmt.Fprintf(out, "[%-4s] %-10s %s\n", status, name, detail)
}

func executeDoctor(_ context.Context, args []string, out, errOut io.Writer) int {
	opts := doctorOptions{uv4Path: keil.DefaultUV4Path, project: "app"}
	cmd := &command{
		name:  "doctor",
		usage: "[options]",
		brief: "诊断构建环境、设备占用、串口与编译日志",
		flags: []*flagDef{
			{name: "repo", takesValue: true, meta: "PATH", help: "固件仓库根目录（默认自动查找）", set: stringFlag(&opts.repo)},
			{name: "uv4-path", takesValue: true, meta: "PATH", help: "Keil UV4.exe 路径", set: stringFlag(&opts.uv4Path)},
			{name: "project", takesValue: true, meta: "app|bootloader", help: "检查的工程（默认 app）", set: choiceFlag(&opts.project, "app", "bootloader")},
		},
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	fmt.Fprintln(out, "C-thermal 环境诊断")
	fmt.Fprintln(out, "------------------")
	var result doctorResult

	root, err := keil.ResolveRepoRoot(opts.repo)
	if err != nil {
		result.line(out, "FAIL", "仓库", err.Error())
		return finishDoctor(result, out)
	}
	result.line(out, "OK", "仓库", root)

	uvprojx, buildLog, _, err := keil.ProjectPaths(root, opts.project)
	if err != nil {
		result.line(out, "FAIL", "工程", err.Error())
		return finishDoctor(result, out)
	}
	if info, err := os.Stat(uvprojx); err != nil || info.IsDir() {
		result.line(out, "FAIL", "工程", "未找到 "+uvprojx)
	} else {
		result.line(out, "OK", "工程", uvprojx)
	}

	if info, err := os.Stat(opts.uv4Path); err != nil || info.IsDir() {
		result.line(out, "FAIL", "Keil UV4", "未找到 "+opts.uv4Path+"（可用 --uv4-path 指定）")
	} else {
		result.line(out, "OK", "Keil UV4", opts.uv4Path)
	}
	if fromelf, ok := keil.FindFromelf(opts.uv4Path); ok {
		result.line(out, "OK", "fromelf", fromelf)
	} else {
		result.line(out, "WARN", "fromelf", "未找到，USB UF2 烧录需要它（UV4 烧录不受影响）")
	}

	if info, err := os.Stat(buildLog); err != nil || info.IsDir() {
		result.line(out, "WARN", "编译日志", "尚未编译（缺少 "+buildLog+"）")
	} else if text, err := os.ReadFile(buildLog); err != nil {
		result.line(out, "WARN", "编译日志", err.Error())
	} else {
		summary := keil.ParseBuildLog(string(text))
		detail := buildLog + "  " + info.ModTime().Format("2006-01-02 15:04")
		switch {
		case !summary.HasSummary:
			result.line(out, "WARN", "编译日志", detail+"  日志无编译摘要")
		case summary.Errors > 0:
			result.line(out, "WARN", "编译日志", detail+"  "+summary.SummaryLine)
		default:
			result.line(out, "OK", "编译日志", detail+"  "+summary.SummaryLine)
		}
	}

	if _, err := transport.NewWinUSB(transport.Options{}).FindDevicePath(); err != nil {
		result.line(out, "WARN", "设备", "未找到 VID FFE7/PID 0721 设备（确认 USB 线与供电）")
	} else {
		client, err := openDevice()
		if err != nil {
			result.line(out, "FAIL", "设备", err.Error())
			printDeviceBusyHint(err, out)
		} else {
			info, pingErr := client.Ping()
			closeDevice(client, out)
			if pingErr != nil {
				result.line(out, "FAIL", "设备", pingErr.Error())
			} else {
				result.line(out, "OK", "设备", fmt.Sprintf("v%s  %dx%d", info.Version(), info.Width, info.Height))
			}
		}
	}

	procs := findDeviceProcesses()
	if len(procs) == 0 {
		result.line(out, "OK", "占用进程", "无")
	} else {
		names := make([]string, 0, len(procs))
		for _, p := range procs {
			names = append(names, fmt.Sprintf("PID %d %s", p.PID, p.Name))
		}
		result.line(out, "WARN", "占用进程", strings.Join(names, "; ")+"（联机前建议关闭）")
	}

	ports, err := serial.ListPorts()
	if err != nil {
		result.line(out, "WARN", "串口", err.Error())
	} else if vcp, found := serial.FindVCPPort(ports, 0xFFE7, 0x0721); found {
		result.line(out, "OK", "串口", vcp.Device+"  "+vcp.Description)
	} else {
		result.line(out, "WARN", "串口", fmt.Sprintf("未找到 VID FFE7 虚拟串口（共 %d 个串口）", len(ports)))
	}

	return finishDoctor(result, out)
}

func finishDoctor(result doctorResult, out io.Writer) int {
	fmt.Fprintf(out, "\n诊断完成: %d 通过, %d 警告, %d 失败\n", result.ok, result.warn, result.fail)
	if result.fail > 0 {
		return 1
	}
	return 0
}
