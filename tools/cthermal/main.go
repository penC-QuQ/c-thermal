package main

import (
	"context"
	"fmt"
	"io"
	"os"
	"os/signal"
)

type subcommand struct {
	name  string
	brief string
	run   func(context.Context, []string, io.Writer, io.Writer) int
}

var subcommands = []subcommand{
	{"build", "使用 Keil UV4 编译工程并输出精简摘要", executeBuild},
	{"flash", "烧录固件至目标板（UV4 或 UF2）", executeFlash},
	{"uf2", "把 App 的 .bin 转换为 UF2 固件包", executeUF2},
	{"ports", "列出当前可用串口并标注调试器/串口芯片", executePorts},
	{"doctor", "诊断构建环境、设备占用、串口与编译日志", executeDoctor},
	{"monitor", "监听串口日志并支持关键字判定", executeMonitorCommand},
	{"run", "一键执行 build -> flash -> monitor", executeRun},
	{"ping", "通过 USB WinUSB 检测固件连接状态与版本分辨率", executePing},
	{"key", "通过 USB WinUSB 模拟按键或执行自动化测试序列", executeKey},
	{"screen", "通过 USB WinUSB 获取屏幕截图、ASCII 预览", executeScreen},
	{"photo", "解析照片尾部温度数据并导出 CSV", executePhoto},
	{"config", "通过 USB WinUSB 读取或设置设备内部参数与 RTC 时间", executeConfig},
	{"sniff", "USB 总线抓包与 AA55/MSC 协议解码", executeSniff},
	{"swd", "SWD 硬件调试：断点、观察点、内存与 FreeRTOS 任务", executeSWD},
}

func findSubcommand(name string) *subcommand {
	for i := range subcommands {
		if subcommands[i].name == name {
			return &subcommands[i]
		}
	}
	return nil
}

func printRootHelp(w io.Writer) {
	fmt.Fprintln(w, "C-thermal 固件构建、烧录与 USB/串口调试工具")
	fmt.Fprintln(w)
	fmt.Fprintln(w, "用法: cthermal <command> [options]")
	fmt.Fprintln(w)
	fmt.Fprintln(w, "命令:")
	for _, sub := range subcommands {
		fmt.Fprintf(w, "  %-9s %s\n", sub.name, sub.brief)
	}
	fmt.Fprintln(w)
	fmt.Fprintln(w, `使用 "cthermal <command> --help" 查看子命令参数。`)
}

func execute(ctx context.Context, args []string, out, errOut io.Writer) int {
	if ctx == nil {
		ctx = context.Background()
	}
	if out == nil {
		out = io.Discard
	}
	if errOut == nil {
		errOut = io.Discard
	}

	if len(args) == 0 {
		printRootHelp(errOut)
		return 2
	}

	switch args[0] {
	case "-h", "--help":
		printRootHelp(out)
		return 0
	case "help":
		if len(args) > 1 {
			sub := findSubcommand(args[1])
			if sub == nil {
				fmt.Fprintf(errOut, "[错误] 未知子命令: %s\n\n", args[1])
				printRootHelp(errOut)
				return 2
			}
			return sub.run(ctx, []string{"--help"}, out, errOut)
		}
		printRootHelp(out)
		return 0
	}

	sub := findSubcommand(args[0])
	if sub == nil {
		fmt.Fprintf(errOut, "[错误] 未知子命令: %s\n\n", args[0])
		printRootHelp(errOut)
		return 2
	}
	return sub.run(ctx, args[1:], out, errOut)
}

func main() {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt)
	defer stop()
	os.Exit(execute(ctx, os.Args[1:], consoleOutput(os.Stdout), consoleOutput(os.Stderr)))
}
