package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"os"
	"os/exec"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"time"

	"cthermal-tools/internal/usbsniff"
)

const sniffUsageText = `用法:
  cthermal sniff capture [--run "命令" | --seconds N] [--out pcap] [--hub N] [--max-hub N]
                         [--snaplen N] [--settle S] [--tail S] [--json] [--hex] [--addr N] [--msc]
  cthermal sniff decode <pcap> [--hub N] [--json] [--hex] [--addr N] [--msc]
  cthermal sniff hubs [--max-hub N] [--json]
`

type sniffConfig struct {
	cmd         string
	run         string
	seconds     float64
	out         string
	hub         int
	maxHub      int
	snaplen     int
	settle      float64
	tail        float64
	json        bool
	hex         bool
	addr        int
	msc         bool
	pcap        string
	help        bool
	elevatedLog string
	rawArgs     []string
}

var (
	sniffIsAdmin  = usbsniff.IsAdmin
	sniffRelaunch = usbsniff.RelaunchAsAdminWait
)

// executeSniff 实现 cthermal sniff 子命令。
func executeSniff(ctx context.Context, args []string, out, errOut io.Writer) int {
	_ = ctx
	if out == nil {
		out = io.Discard
	}
	if errOut == nil {
		errOut = io.Discard
	}

	if len(args) == 0 {
		fmt.Fprint(errOut, sniffUsageText)
		return 2
	}
	switch args[0] {
	case "-h", "--help", "help":
		fmt.Fprint(out, sniffUsageText)
		return 0
	}

	_, logPath := splitSniffElevatedLog(args)
	var logFile *os.File
	if logPath != "" {
		file, err := os.Create(logPath)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] 无法写入提权日志 %s：%v\n", logPath, err)
			return 1
		}
		logFile = file
		out = file
		errOut = file
	}
	if logFile != nil {
		defer logFile.Close()
	}

	return runSniffCLI(args, out, errOut)
}

func runSniffCLI(args []string, stdout, stderr io.Writer) int {
	cfg, err := parseSniffArgs(args)
	if err != nil {
		fmt.Fprintf(stderr, "[错误] %v\n", err)
		return 2
	}
	if cfg.help {
		fmt.Fprint(stdout, sniffUsageText)
		return 0
	}
	return runSniff(cfg, stdout, stderr)
}

func runSniff(cfg sniffConfig, stdout, stderr io.Writer) int {
	if cfg.cmd == "capture" && cfg.run == "" && cfg.seconds <= 0 {
		fmt.Fprintln(stderr, "[错误] 需要 --run \"命令\" 或 --seconds N 二者之一。")
		return 1
	}
	if cfg.cmd == "decode" {
		return runSniffDecode(cfg, stdout, stderr)
	}
	if cfg.elevatedLog == "" && !sniffIsAdmin() {
		return elevateSniff(cfg, stdout, stderr)
	}
	if cfg.cmd == "capture" {
		return runSniffCapture(cfg, stdout, stderr)
	}
	return runSniffHubs(cfg, stdout, stderr)
}

func elevateSniff(cfg sniffConfig, stdout, stderr io.Writer) int {
	file, err := os.CreateTemp("", "usbsniff_*.log")
	if err != nil {
		fmt.Fprintf(stderr, "[错误] 创建临时日志失败：%v\n", err)
		return 1
	}
	logPath := file.Name()
	file.Close()

	fmt.Fprintln(stdout, "[提权] 以管理员身份重新运行（静默 UAC）...")
	childArgs := append([]string{"sniff"}, cfg.rawArgs...)
	childArgs = append(childArgs, "--_elevated-log", logPath)
	rc, runErr := sniffRelaunch(childArgs, logPath)

	text, _ := os.ReadFile(logPath)
	if len(text) > 0 {
		fmt.Fprint(stdout, string(text))
	}
	if os.Getenv("USB_SNIFF_KEEP_LOG") != "" {
		fmt.Fprintf(stdout, "[调试] 提权子进程日志保留在：%s\n", logPath)
	} else {
		_ = os.Remove(logPath)
	}
	if runErr != nil {
		fmt.Fprintf(stderr, "[错误] 提权失败：%v\n", runErr)
		return 1
	}
	if rc < 0 {
		return 1
	}
	return rc
}

func runSniffDecode(cfg sniffConfig, stdout, stderr io.Writer) int {
	tshark := usbsniff.FindTool("USB_SNIFF_TSHARK", usbsniff.DefaultTshark, "tshark")
	pcap, err := filepath.Abs(cfg.pcap)
	if err != nil {
		fmt.Fprintf(stderr, "[错误] 解析抓包路径失败：%v\n", err)
		return 1
	}
	info, err := os.Stat(pcap)
	if err != nil || info.IsDir() {
		fmt.Fprintf(stderr, "[错误] 找不到抓包文件：%s\n", pcap)
		return 1
	}
	return renderSniffReport(pcap, tshark, cfg, cfg.hub, "", 0, stdout, stderr)
}

func runSniffHubs(cfg sniffConfig, stdout, stderr io.Writer) int {
	captureExe := usbsniff.FindTool("USB_SNIFF_USBCAPCMD", usbsniff.DefaultUSBPcapCMD, "USBPcapCMD.exe")
	if captureExe == "" {
		fmt.Fprintln(stderr, "[错误] 未找到 USBPcapCMD.exe，请安装 USBPcap。")
		return 1
	}
	workdir, err := os.MkdirTemp("", "usbsniff_")
	if err != nil {
		fmt.Fprintf(stderr, "[错误] 创建临时目录失败：%v\n", err)
		return 1
	}
	defer os.RemoveAll(workdir)

	fmt.Fprintf(stdout, "[探测] 扫描 USBPcap1..%d，每个约 1.2s ...\n", cfg.maxHub)
	hubs := usbsniff.ProbeHubs(captureExe, cfg.maxHub, 1200*time.Millisecond, workdir)

	if cfg.json {
		data, err := json.MarshalIndent(hubs, "", "  ")
		if err != nil {
			fmt.Fprintf(stderr, "[错误] JSON 输出失败：%v\n", err)
			return 1
		}
		fmt.Fprintln(stdout, string(data))
		return 0
	}
	if len(hubs) == 0 {
		fmt.Fprintln(stderr, "[结果] 没有探测到任何根集线器上的设备。")
		return 1
	}

	ids := make([]int, 0, len(hubs))
	for hub := range hubs {
		ids = append(ids, hub)
	}
	sort.Ints(ids)
	for _, hub := range ids {
		mark := ""
		for _, vid := range hubs[hub] {
			if strings.EqualFold(vid, fmt.Sprintf("0x%04X", usbsniff.VID)) {
				mark = "  <- C-thermal"
				break
			}
		}
		fmt.Fprintf(stdout, "  USBPcap%d: %s%s\n", hub, strings.Join(hubs[hub], ", "), mark)
	}
	return 0
}

func runSniffCapture(cfg sniffConfig, stdout, stderr io.Writer) int {
	captureExe := usbsniff.FindTool("USB_SNIFF_USBCAPCMD", usbsniff.DefaultUSBPcapCMD, "USBPcapCMD.exe")
	if captureExe == "" {
		fmt.Fprintln(stderr, "[错误] 未找到 USBPcapCMD.exe，请安装 USBPcap。")
		return 1
	}
	tshark := usbsniff.FindTool("USB_SNIFF_TSHARK", usbsniff.DefaultTshark, "tshark")

	out := cfg.out
	if out == "" {
		out = filepath.Join("tools", "usb_cap_"+time.Now().Format("20060102_150405")+".pcap")
	}
	out, err := filepath.Abs(out)
	if err != nil {
		fmt.Fprintf(stderr, "[错误] 解析输出路径失败：%v\n", err)
		return 1
	}
	if err := os.MkdirAll(filepath.Dir(out), 0o755); err != nil {
		fmt.Fprintf(stderr, "[错误] 创建输出目录失败：%v\n", err)
		return 1
	}

	workdir, err := os.MkdirTemp("", "usbsniff_")
	if err != nil {
		fmt.Fprintf(stderr, "[错误] 创建临时目录失败：%v\n", err)
		return 1
	}
	defer os.RemoveAll(workdir)

	hub := cfg.hub
	if hub <= 0 {
		fmt.Fprintln(stdout, "[探测] 定位 C-thermal 所在根集线器 ...")
		hub = usbsniff.FindDeviceHub(captureExe, cfg.maxHub, workdir)
		if hub == 0 {
			fmt.Fprintln(stderr, "[错误] 没有找到 VID_FFE7 设备。请确认设备已插好，或用 --hub N 手工指定。")
			return 1
		}
	}
	fmt.Fprintf(stdout, "[探测] 设备在 USBPcap%d\n", hub)
	fmt.Fprintf(stdout, "[抓包] 开始 -> %s\n", out)

	proc, err := usbsniff.StartCapture(captureExe, hub, out, cfg.snaplen, cfg.addr)
	if err != nil {
		fmt.Fprintf(stderr, "[错误] %v\n", err)
		return 1
	}

	start := time.Now()
	childRC := 0
	func() {
		defer proc.Stop()
		sniffSleep(cfg.settle)
		if cfg.run != "" {
			fmt.Fprintf(stdout, "[执行] %s\n", cfg.run)
			childRC = runSniffChild(cfg.run, stdout, stderr)
		} else {
			sniffSleep(cfg.seconds)
		}
		sniffSleep(cfg.tail)
	}()
	duration := time.Since(start).Seconds()
	time.Sleep(200 * time.Millisecond)

	info, err := os.Stat(out)
	if err != nil || info.Size() == 0 {
		fmt.Fprintln(stderr, "[错误] 抓包文件为空，未采集到数据。")
		return 1
	}

	rc := renderSniffReport(out, tshark, cfg, hub, cfg.run, duration, stdout, stderr)
	fmt.Fprintf(stdout, "[文件] %s\n", out)
	if childRC != 0 {
		fmt.Fprintf(stdout, "[注意] 被测命令退出码 %d\n", childRC)
	}
	return rc
}

func runSniffChild(command string, stdout, stderr io.Writer) int {
	cmd := exec.Command("cmd", "/C", command)
	var childOut, childErr bytes.Buffer
	cmd.Stdout = &childOut
	cmd.Stderr = &childErr
	err := cmd.Run()
	if cmd.ProcessState == nil {
		if err != nil {
			fmt.Fprintf(stderr, "[错误] 执行命令失败：%v\n", err)
		}
		return -1
	}
	if text := strings.TrimRight(childOut.String(), "\r\n"); text != "" {
		fmt.Fprintln(stdout, text)
	}
	if text := strings.TrimRight(childErr.String(), "\r\n"); text != "" {
		fmt.Fprintln(stderr, "[stderr] "+text)
	}
	return cmd.ProcessState.ExitCode()
}

func renderSniffReport(pcapPath, tshark string, cfg sniffConfig, hub int, command string, duration float64, stdout, stderr io.Writer) int {
	frames, err := usbsniff.ReadFrames(tshark, pcapPath)
	if err != nil {
		fmt.Fprintf(stderr, "[错误] %v\n", err)
		return 1
	}

	addr := 0
	var addrs map[int]bool
	if cfg.addr > 0 {
		addr = cfg.addr
		addrs = map[int]bool{addr: true}
	} else if detected := usbsniff.DetectDeviceAddresses(frames); len(detected) > 0 {
		addr = detected[0]
		addrs = map[int]bool{}
		for _, item := range detected {
			addrs[item] = true
		}
	}

	txs := usbsniff.BuildTransactions(frames, addrs, cfg.msc)
	report := usbsniff.Report{Transactions: txs}
	report.Meta.Pcap = pcapPath
	report.Meta.Frames = len(frames)
	if info, err := os.Stat(pcapPath); err == nil {
		report.Meta.SizeMB = math.Round(float64(info.Size())/(1024*1024)*100) / 100
	}
	if addr > 0 {
		report.Meta.Addr = &addr
	}
	if hub > 0 {
		report.Meta.Hub = &hub
	}
	if command != "" {
		report.Meta.Command = &command
	}
	if duration > 0 {
		report.Meta.DurationS = &duration
	}
	if addr == 0 {
		report.Warnings = append(report.Warnings, "抓包中没有看到 VID_FFE7 的设备描述符，可能未注入描述符或设备不在该总线上。")
	}
	if len(txs) == 0 {
		report.Warnings = append(report.Warnings, "没有解析到 AA55 协议帧；确认抓包期间确实有 USB 命令在跑。")
	}

	if cfg.json {
		data, err := report.MarshalJSONIndent()
		if err != nil {
			fmt.Fprintf(stderr, "[错误] JSON 输出失败：%v\n", err)
			return 1
		}
		fmt.Fprintln(stdout, string(data))
		return 0
	}
	fmt.Fprintln(stdout, report.Render(cfg.hex))
	return 0
}

func sniffSleep(seconds float64) {
	if seconds > 0 {
		time.Sleep(time.Duration(seconds * float64(time.Second)))
	}
}

func parseSniffArgs(args []string) (sniffConfig, error) {
	cfg := sniffConfig{maxHub: 8, snaplen: 65535, settle: 1.5, tail: 0.6}

	rest, logPath := splitSniffElevatedLog(args)
	cfg.elevatedLog = logPath
	cfg.rawArgs = append([]string(nil), rest...)
	if len(rest) == 0 {
		return cfg, errors.New("需要子命令：capture | decode | hubs")
	}
	cfg.cmd = rest[0]
	switch cfg.cmd {
	case "capture", "decode", "hubs":
	default:
		return cfg, fmt.Errorf("未知子命令 %q", cfg.cmd)
	}

	positionals := []string{}
	for i := 1; i < len(rest); i++ {
		token := rest[i]
		if token == "--" {
			positionals = append(positionals, rest[i+1:]...)
			break
		}
		if token == "-" || !strings.HasPrefix(token, "-") {
			positionals = append(positionals, token)
			continue
		}

		name, inlineValue, hasInline := strings.Cut(token, "=")
		nextValue := func() (string, error) {
			if hasInline {
				return inlineValue, nil
			}
			if i+1 >= len(rest) {
				return "", fmt.Errorf("参数 %s 缺少值", name)
			}
			i++
			return rest[i], nil
		}

		switch name {
		case "-h", "--help":
			cfg.help = true
		case "--json":
			if cfg.cmd == "hubs" || cfg.cmd == "capture" || cfg.cmd == "decode" {
				cfg.json = true
			}
		case "--hex", "--msc":
			if cfg.cmd == "hubs" {
				return cfg, fmt.Errorf("%s 不支持 %s", cfg.cmd, name)
			}
			if name == "--hex" {
				cfg.hex = true
			} else {
				cfg.msc = true
			}
		case "--run":
			if cfg.cmd != "capture" {
				return cfg, fmt.Errorf("%s 不支持 --run", cfg.cmd)
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			cfg.run = value
		case "--seconds", "--settle", "--tail":
			if cfg.cmd != "capture" {
				return cfg, fmt.Errorf("%s 不支持 %s", cfg.cmd, name)
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			number, err := strconv.ParseFloat(value, 64)
			if err != nil {
				return cfg, fmt.Errorf("%s 需要数字：%q", name, value)
			}
			switch name {
			case "--seconds":
				cfg.seconds = number
			case "--settle":
				cfg.settle = number
			case "--tail":
				cfg.tail = number
			}
		case "--out", "--snaplen":
			if cfg.cmd != "capture" {
				return cfg, fmt.Errorf("%s 不支持 %s", cfg.cmd, name)
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			if name == "--out" {
				cfg.out = value
				continue
			}
			number, err := strconv.Atoi(value)
			if err != nil {
				return cfg, fmt.Errorf("--snaplen 需要整数：%q", value)
			}
			cfg.snaplen = number
		case "--hub":
			if cfg.cmd == "hubs" {
				return cfg, errors.New("hubs 不支持 --hub")
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			number, err := strconv.Atoi(value)
			if err != nil {
				return cfg, fmt.Errorf("--hub 需要整数：%q", value)
			}
			cfg.hub = number
		case "--max-hub":
			if cfg.cmd == "decode" {
				return cfg, errors.New("decode 不支持 --max-hub")
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			number, err := strconv.Atoi(value)
			if err != nil {
				return cfg, fmt.Errorf("--max-hub 需要整数：%q", value)
			}
			cfg.maxHub = number
		case "--addr":
			if cfg.cmd == "hubs" {
				return cfg, errors.New("hubs 不支持 --addr")
			}
			value, err := nextValue()
			if err != nil {
				return cfg, err
			}
			number, err := strconv.Atoi(value)
			if err != nil {
				return cfg, fmt.Errorf("--addr 需要整数：%q", value)
			}
			cfg.addr = number
		default:
			return cfg, fmt.Errorf("未知参数 %q", name)
		}
	}

	if cfg.help {
		return cfg, nil
	}
	switch cfg.cmd {
	case "decode":
		if len(positionals) == 0 {
			return cfg, errors.New("decode 需要 pcap 文件参数")
		}
		if len(positionals) > 1 {
			return cfg, fmt.Errorf("decode 只接受一个 pcap 文件参数，多出：%v", positionals[1:])
		}
		cfg.pcap = positionals[0]
	default:
		if len(positionals) > 0 {
			return cfg, fmt.Errorf("%s 不接受位置参数：%v", cfg.cmd, positionals)
		}
	}
	return cfg, nil
}

func splitSniffElevatedLog(args []string) ([]string, string) {
	cleaned := make([]string, 0, len(args))
	logPath := ""
	for i := 0; i < len(args); i++ {
		token := args[i]
		if token == "--_elevated-log" {
			if i+1 < len(args) {
				logPath = args[i+1]
				i++
			}
			continue
		}
		if strings.HasPrefix(token, "--_elevated-log=") {
			logPath = strings.TrimPrefix(token, "--_elevated-log=")
			continue
		}
		cleaned = append(cleaned, token)
	}
	return cleaned, logPath
}
