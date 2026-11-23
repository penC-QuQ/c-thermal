package main

import (
	"context"
	"debug/dwarf"

	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"cthermal-tools/internal/openocd"
	"cthermal-tools/internal/symbols"
)

// resolveAXF 定位固件的调试符号文件
func resolveAXF(explicit string) (string, error) {
	if explicit != "" {
		if _, err := os.Stat(explicit); err != nil {
			return "", fmt.Errorf("找不到固件文件 %s: %w", explicit, err)
		}
		return explicit, nil
	}
	root, err := repoRootDir()
	if err != nil {
		return "", err
	}
	for _, name := range []string{"thermal_camera.axf", "thermal_camera.elf"} {
		p := filepath.Join(root, "mdk_v5", "objects", name)
		if _, err := os.Stat(p); err == nil {
			return p, nil
		}
	}
	return "", fmt.Errorf("未找到 mdk_v5/objects/thermal_camera.axf，请先编译固件或用 --axf 指定")
}

func repoRootDir() (string, error) {
	dir, err := os.Getwd()
	if err != nil {
		return "", err
	}
	for {
		if _, err := os.Stat(filepath.Join(dir, "mdk_v5", "thermal_camera.uvprojx")); err == nil {
			return dir, nil
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			return "", fmt.Errorf("未找到固件仓库根目录（缺少 mdk_v5/thermal_camera.uvprojx）")
		}
		dir = parent
	}
}

// swdOptions 是所有 swd 子命令共享的连接参数
type swdOptions struct {
	axf   string
	exe   string
	speed int
	live  bool
}

func swdFlagDefs(opts *swdOptions) []*flagDef {
	return []*flagDef{
		{name: "axf", takesValue: true, meta: "FILE", help: "固件调试符号文件（默认 mdk_v5/objects/thermal_camera.axf）", set: stringFlag(&opts.axf)},
		{name: "openocd", takesValue: true, meta: "FILE", help: "openocd.exe 路径（也可用环境变量 CTHERMAL_OPENOCD）", set: stringFlag(&opts.exe)},
		{name: "speed", takesValue: true, meta: "KHZ", help: "SWD 时钟 kHz（默认 2000）", set: intFlag(&opts.speed)},
	}
}

// openSWD 启动 OpenOCD 会话
func openSWD(opts swdOptions, out, errOut io.Writer) (*openocd.Server, error) {
	exe := opts.exe
	if exe == "" {
		found, err := openocd.Find()
		if err != nil {
			fmt.Fprintln(errOut, "[提示] 未找到 OpenOCD，执行下列命令安装：")
			fmt.Fprintln(errOut, "         cthermal swd setup")
			return nil, err
		}
		exe = found
	}
	cfg := openocd.Config{ExePath: exe}
	if opts.speed > 0 {
		cfg.Speed = opts.speed
	}
	fmt.Fprintf(out, "[swd] 启动 OpenOCD: %s\n", exe)
	s, err := openocd.Start(cfg)
	if err != nil {
		return nil, err
	}
	return s, nil
}

// typeName 把 dwarf 类型压成简短的 C 类型名
func typeName(t interface{ String() string }) string {
	return t.String()
}

func executeSWD(ctx context.Context, args []string, out, errOut io.Writer) int {
	if len(args) == 0 {
		printSWDHelp(errOut)
		return 2
	}
	sub := args[0]
	rest := args[1:]

	if sub == "-h" || sub == "--help" || sub == "help" {
		printSWDHelp(out)
		return 0
	}

	switch sub {
	case "setup":
		return swdSetup(rest, out, errOut)
	case "info":
		return swdInfo(rest, out, errOut)
	case "mem":
		return swdMem(rest, out, errOut)
	case "regs":
		return swdRegs(rest, out, errOut)
	case "halt":
		return swdSimple(rest, out, errOut, "halt", "暂停内核")
	case "resume":
		return swdSimple(rest, out, errOut, "resume", "恢复运行")
	case "reset":
		return swdSimple(rest, out, errOut, "reset", "复位并从复位向量开始")
	case "tasks":
		return swdTasks(rest, out, errOut)
	case "bt":
		return swdBacktrace(rest, out, errOut)
	case "scb":
		return swdSCB(rest, out, errOut)
	case "bp":
		return swdBreakpoint(rest, out, errOut)
	case "watch":
		return swdWatchpoint(rest, out, errOut)
	case "wait":
		return swdWait(rest, out, errOut)
	case "serve":
		return swdServe(rest, out, errOut)
	case "step":
		return swdStep(rest, out, errOut)
	default:
		fmt.Fprintf(errOut, "[错误] 未知的 swd 子命令: %s\n\n", sub)
		printSWDHelp(errOut)
		return 2
	}
}

func printSWDHelp(w io.Writer) {
	fmt.Fprintln(w, "用法: cthermal swd <子命令> [参数]")
	fmt.Fprintln(w)
	fmt.Fprintln(w, "SWD 硬件调试（需要 CMSIS-DAP 调试器，与 Keil 调试会话互斥）")
	fmt.Fprintln(w)
	fmt.Fprintln(w, "子命令:")
	for _, line := range [][2]string{
		{"setup", "下载安装 OpenOCD"},
		{"info", "显示调试器、芯片与固件版本信息"},
		{"mem", "读取变量/内存，按结构体字段展开"},
		{"regs", "显示 CPU 寄存器"},
		{"halt", "暂停内核"},
		{"resume", "恢复运行"},
		{"reset", "复位并从复位向量开始"},
		{"tasks", "列出 FreeRTOS 任务与栈用量"},
		{"bt", "栈回溯"},
		{"scb", "读取系统故障寄存器 CFSR/HFSR/MMFAR/BFAR"},
		{"bp", "硬件断点 add/del/list"},
		{"watch", "数据观察点 add/del/list"},
		{"wait", "等待断点或观察点命中"},
		{"step", "单步执行 N 条指令"},
	} {
		fmt.Fprintf(w, "  %-9s %s\n", line[0], line[1])
	}
	fmt.Fprintln(w)
	fmt.Fprintln(w, `通用参数: --axf <FILE>  --openocd <FILE>  --speed <KHZ>`)
	fmt.Fprintln(w, `使用 "cthermal swd <子命令> --help" 查看详细参数。`)
}

func swdSetup(args []string, out, errOut io.Writer) int {
	cmd := &command{
		name:  "swd setup",
		usage: "[参数]",
		brief: "下载并安装 OpenOCD 到 tools/bin/openocd",
	}
	var dir string
	cmd.flags = []*flagDef{
		{name: "dir", takesValue: true, meta: "DIR", help: "安装目录（默认 tools/bin/openocd）", set: stringFlag(&dir)},
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	if dir == "" {
		d, err := openocd.DefaultDir()
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 1
		}
		dir = d
	}

	lastStage := ""
	exe, err := openocd.Install(dir, func(stage string, done, total int64) {
		if stage == lastStage {
			return
		}
		lastStage = stage
		if total > 0 {
			fmt.Fprintf(out, "  %s (%d/%d)\n", stage, done, total)
		} else if stage != "" {
			fmt.Fprintf(out, "  %s\n", stage)
		}
	})
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 安装失败: %v\n", err)
		return 1
	}
	fmt.Fprintf(out, "[OK] OpenOCD 就绪: %s\n", exe)
	return 0
}

func swdInfo(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd info", brief: "显示调试器、芯片与固件信息", flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	info, err := s.Info()
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 读取目标信息失败: %v\n", err)
		return 1
	}
	fmt.Fprintln(out, "=== SWD 目标 ===")
	fmt.Fprintf(out, "  目标      : %s\n", info.Name)
	fmt.Fprintf(out, "  DPIDR     : 0x%08X\n", info.DPIDR)
	fmt.Fprintf(out, "  硬件断点  : %d 个\n", info.Breakpoints)
	fmt.Fprintf(out, "  观察点    : %d 个\n", info.Watchpoints)

	halted, _ := s.IsHalted()
	state := "运行中"
	if halted {
		state = "已暂停"
	}
	fmt.Fprintf(out, "  内核状态  : %s\n", state)

	// 当前跑的是 App 还是 Bootloader：这决定了 RAM 里的数据是否可信
	if img, vtor, err := s.CurrentImage(); err == nil {
		mark := ""
		if img != "App" {
			mark = "  ⚠ 不是 App，RAM 里是上次运行的残留数据"
		}
		fmt.Fprintf(out, "  当前镜像  : %s（VTOR=0x%08X）%s\n", img, vtor, mark)
	}

	// 固件符号与版本
	if axf, err := resolveAXF(opts.axf); err == nil {
		db, err := symbols.Open(axf)
		if err == nil {
			fmt.Fprintf(out, "  符号文件  : %s\n", filepath.Base(axf))
			fmt.Fprintf(out, "  可执行区  : ")
			if sym, err := db.Lookup("main"); err == nil {
				fmt.Fprintf(out, "main @ 0x%08X\n", sym.Addr)
			} else {
				fmt.Fprintln(out, "（未找到 main）")
			}
		}
	}

	// 看门狗状态：IWDG 是否在跑决定能否长时间 halt
	iwdg, err := s.ReadU32(0x40003004) // IWDG_PR
	if err == nil && iwdg != 0 {
		fmt.Fprintf(out, "  IWDG      : 运行中（PR=0x%X），单次 halt 勿超过 8 秒\n", iwdg)
	} else {
		fmt.Fprintln(out, "  IWDG      : 未启动，可安全长时间 halt")
	}
	return 0
}

func swdMem(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{
		name:  "swd mem",
		usage: "<符号名|0x地址> [参数]",
		brief: "读取变量或内存；符号会自动按 DWARF 类型展开",
		flags: swdFlagDefs(&opts),
	}
	var depth int
	var force, live bool
	cmd.flags = append(cmd.flags,
		&flagDef{name: "depth", takesValue: true, meta: "N", help: "结构体展开深度（默认 2）", set: intFlag(&depth)},
		&flagDef{name: "force", help: "允许读取外设寄存器区（可能有副作用）", set: func(string) error { force = true; return nil }},
		&flagDef{name: "live", help: "不暂停内核直接读（运行态）", set: func(string) error { live = true; return nil }},
	)

	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if len(pos) != 1 {
		fmt.Fprintln(errOut, "[错误] 需要且只需要一个符号名或地址")
		return 2
	}
	if depth <= 0 {
		depth = 2
	}
	target := pos[0]

	axf, err := resolveAXF(opts.axf)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	db, err := symbols.Open(axf)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 解析符号失败: %v\n", err)
		return 1
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	addr, typ, size, err := resolveTarget(db, target)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	if !force && !inAllowedRegion(addr, size) {
		fmt.Fprintf(errOut, "[错误] 地址 0x%08X 不在 RAM/Flash 范围内；读取外设寄存器请加 --force on\n", addr)
		return 1
	}

	// --live 不 halt，直接读
	if !live {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
		defer s.Resume()
	}

	// 只有读 App 的 RAM 才需要确认在跑 App；直接读地址的不做限制
	if target != "" && !strings.HasPrefix(target, "0x") {
		if err := s.EnsureApp(); err != nil {
			fmt.Fprintf(errOut, "[警告] %v\n", err)
		}
	}

	r := &swdReader{s: s}
	fields, err := db.Dump(r, addr, typ, depth)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 读取 0x%08X 失败: %v\n", addr, err)
		return 1
	}

	mode := ""
	if live {
		mode = "（运行态）"
	}
	fmt.Fprintf(out, "%s @ 0x%08X  %s%s\n", target, addr, typeName(typ), mode)
	for _, f := range fields {
		indent := strings.Repeat("  ", f.Depth+1)
		fmt.Fprintf(out, "%s%-18s = %-14s 0x%08X\n", indent, f.Name, f.Text, f.Addr)
	}
	return 0
}

// swdReader 把 openocd.Server 适配成 symbols.MemReader
type swdReader struct{ s *openocd.Server }

func (r *swdReader) ReadMem(addr uint64, n int) ([]byte, error) {
	return r.s.ReadMem(addr, n)
}

// underlyingStruct 沿 typedef/qualifier 链解到结构体
func underlyingStruct(t dwarf.Type) (*dwarf.StructType, bool) {
	for {
		switch x := t.(type) {
		case *dwarf.TypedefType:
			t = x.Type
		case *dwarf.QualType:
			t = x.Type
		case *dwarf.StructType:
			return x, true
		default:
			return nil, false
		}
	}
}

// resolveTarget 把符号名/地址解析成 (地址, 类型, 大小)
func resolveTarget(db *symbols.DB, target string) (uint64, dwarf.Type, int, error) {
	target = strings.TrimSpace(target)

	// 纯地址形式
	if strings.HasPrefix(target, "0x") || strings.HasPrefix(target, "0X") {
		v, err := strconv.ParseUint(target[2:], 16, 64)
		if err != nil {
			return 0, nil, 0, fmt.Errorf("无效地址 %q", target)
		}
		// 无类型信息，按 4 字节 uint32 显示
		u32, err := db.LookupType("uint32_t")
		if err != nil {
			return 0, nil, 0, fmt.Errorf("符号表缺少 uint32_t")
		}
		return v, u32, 4, nil
	}

	// 符号名（可带 .field 或 [N] 下标）
	if sym, err := db.Lookup(target); err == nil {
		size := int(sym.Size)
		if size <= 0 && sym.Type != nil {
			size = int(sym.Type.Size())
		}
		return sym.Addr, sym.Type, size, nil
	}

	// 成员路径
	addr, typ, err := db.ResolveField(target)
	if err != nil {
		// 找不到时给出接近的候选，方便纠正拼写
		hint := db.LookupPrefix(firstIdent(target), 5)
		if len(hint) > 0 {
			return 0, nil, 0, fmt.Errorf("找不到符号 %q，是否想找: %s", target, strings.Join(hint, ", "))
		}
		return 0, nil, 0, fmt.Errorf("找不到符号 %q", target)
	}
	return addr, typ, int(typ.Size()), nil
}

func firstIdent(s string) string {
	for i := 0; i < len(s); i++ {
		c := s[i]
		if c == '.' || c == '[' {
			return s[:i]
		}
	}
	return s
}

func inAllowedRegion(addr uint64, size int) bool {
	end := addr + uint64(size)
	const sramStart, sramEnd = 0x20000000, 0x20070000
	const flashStart, flashEnd = 0x08000000, 0x08100000
	if addr >= sramStart && end <= sramEnd {
		return true
	}
	if addr >= flashStart && end <= flashEnd {
		return true
	}
	return false
}

func swdRegs(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd regs", brief: "显示 CPU 寄存器", flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	wasHalted, _ := s.IsHalted()
	if !wasHalted {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
		defer s.Resume()
	}

	fmt.Fprintln(out, "=== 通用寄存器 ===")
	for _, name := range []string{"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc", "xpsr"} {
		v, err := s.Register(name)
		if err != nil {
			continue
		}
		fmt.Fprintf(out, "  %-5s = 0x%08X\n", strings.ToUpper(name), v)
	}
	return 0
}

func swdSimple(args []string, out, errOut io.Writer, action, brief string) int {
	opts := swdOptions{}
	cmd := &command{name: "swd " + action, brief: brief, flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	switch action {
	case "halt":
		err = s.Halt()
	case "resume":
		err = s.Resume()
	case "reset":
		err = s.Reset()
	}
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	fmt.Fprintf(out, "[OK] %s 完成\n", brief)
	return 0
}

func swdTasks(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd tasks", brief: "列出 FreeRTOS 任务与栈用量", flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	return swdTasksImpl(opts, out, errOut)
}

func swdBacktrace(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd bt", brief: "栈回溯", flags: swdFlagDefs(&opts)}
	var task string
	cmd.flags = append(cmd.flags, &flagDef{name: "task", takesValue: true, meta: "NAME", help: "回溯指定任务（默认当前任务）", set: stringFlag(&task)})
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	return swdBacktraceImpl(opts, task, out, errOut)
}

func swdSCB(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd scb", brief: "读取系统故障寄存器", flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	axf, _ := resolveAXF(opts.axf)
	var db *symbols.DB
	if axf != "" {
		db, _ = symbols.Open(axf)
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	wasHalted, _ := s.IsHalted()
	if !wasHalted {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
		defer s.Resume()
	}

	regs := []struct {
		name     string
		addr     uint64
		desc     string
		validBit uint32
	}{
		{"CFSR ", 0xE000ED28, "可配置故障状态", 0},
		{"HFSR ", 0xE000ED2C, "硬故障状态", 0},
		{"MMFAR", 0xE000ED34, "内存管理故障地址", 1 << 7},
		{"BFAR ", 0xE000ED38, "总线故障地址", 1 << 15},
	}
	fmt.Fprintln(out, "=== 系统故障寄存器 ===")
	var cfsr, hfsr uint32
	for _, r := range regs {
		v, err := s.ReadU32(r.addr)
		if err != nil {
			continue
		}
		suffix := ""
		// MMFAR/BFAR 只有在 CFSR 的 VALID 位置位时才有意义，否则是复位残留
		if r.validBit != 0 && cfsr&r.validBit == 0 {
			suffix = "  （无效：CFSR 对应 VALID 位未置位）"
		}
		fmt.Fprintf(out, "  %s = 0x%08X  %s%s\n", r.name, v, r.desc, suffix)
		switch r.name {
		case "CFSR ":
			cfsr = v
		case "HFSR ":
			hfsr = v
		}
	}

	if cfsr == 0 && hfsr == 0 {
		fmt.Fprintln(out, "\n  未发现故障记录（均为 0）")
	} else {
		fmt.Fprintln(out, "\n  检测到故障记录：")
		for _, d := range decodeFault(cfsr, hfsr) {
			fmt.Fprintf(out, "    - %s\n", d)
		}
	}

	pc, err := s.Register("pc")
	if err == nil {
		fmt.Fprintf(out, "\n  当前 PC : 0x%08X", pc)
		if db != nil {
			if name, off := db.Symbolize(pc); name != "" {
				fmt.Fprintf(out, "  (%s+0x%X)", name, off)
			}
		}
		fmt.Fprintln(out)
	}
	return 0
}

func decodeFault(cfsr, hfsr uint32) []string {
	var out []string
	if cfsr&(1<<0) != 0 {
		out = append(out, "IACCVIOL：取指访问违例（执行了不可执行内存）")
	}
	if cfsr&(1<<1) != 0 {
		out = append(out, "DACCVIOL：数据访问违例")
	}
	if cfsr&(1<<3) != 0 {
		out = append(out, "MUNSTKERR：异常返回时出栈失败")
	}
	if cfsr&(1<<4) != 0 {
		out = append(out, "MSTKERR：异常入栈失败（栈指针非法）")
	}
	if cfsr&(1<<7) != 0 {
		out = append(out, "MMARVALID：MMFAR 中的地址有效")
	}
	if cfsr&(1<<8) != 0 {
		out = append(out, "IBUSERR：取指总线错误")
	}
	if cfsr&(1<<9) != 0 {
		out = append(out, "PRECISERR：精确数据总线错误")
	}
	if cfsr&(1<<10) != 0 {
		out = append(out, "IMPRECISERR：非精确数据总线错误")
	}
	if cfsr&(1<<11) != 0 {
		out = append(out, "UNSTKERR：异常返回时出栈总线错误")
	}
	if cfsr&(1<<12) != 0 {
		out = append(out, "STKERR：异常入栈总线错误")
	}
	if cfsr&(1<<15) != 0 {
		out = append(out, "BFARVALID：BFAR 中的地址有效")
	}
	if cfsr&(1<<16) != 0 {
		out = append(out, "UNDEFINSTR：执行了未定义指令")
	}
	if cfsr&(1<<17) != 0 {
		out = append(out, "INVSTATE：非法状态（通常是函数指针低位不是 1，即 ARM/Thumb 位丢失）")
	}
	if cfsr&(1<<18) != 0 {
		out = append(out, "INVPC：非法 PC 值")
	}
	if cfsr&(1<<19) != 0 {
		out = append(out, "NOCP：未启用协处理器")
	}
	if cfsr&(1<<24) != 0 {
		out = append(out, "UNALIGNED：非对齐访问")
	}
	if cfsr&(1<<25) != 0 {
		out = append(out, "DIVBYZERO：整数除零")
	}
	if hfsr&(1<<1) != 0 {
		out = append(out, "VECTTBL：向量表读取失败")
	}
	if hfsr&(1<<30) != 0 {
		out = append(out, "FORCED：由其它故障升级而来的硬故障（先看 CFSR）")
	}
	if hfsr&(1<<31) != 0 {
		out = append(out, "DEBUGEVT：调试事件触发的硬故障")
	}
	if len(out) == 0 {
		out = append(out, fmt.Sprintf("未识别的故障位（CFSR=0x%08X HFSR=0x%08X）", cfsr, hfsr))
	}
	return out
}

func swdBreakpoint(args []string, out, errOut io.Writer) int {
	return swdPointCommand(args, out, errOut, "bp")
}

func swdWatchpoint(args []string, out, errOut io.Writer) int {
	return swdPointCommand(args, out, errOut, "watch")
}

func swdPointCommand(args []string, out, errOut io.Writer, kind string) int {
	opts := swdOptions{}
	cmd := &command{name: "swd " + kind, usage: "add|del|list [符号名|地址]", flags: swdFlagDefs(&opts)}
	var rw string
	var size int
	if kind == "watch" {
		rw = "w"
		size = 4
		cmd.flags = append(cmd.flags,
			&flagDef{name: "rw", takesValue: true, meta: "r|w|a", help: "访问类型：r=读 w=写 a=读写（默认 w）", set: stringFlag(&rw)},
			&flagDef{name: "size", takesValue: true, meta: "N", help: "监视字节数 1/2/4（默认 4）", set: intFlag(&size)},
		)
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if len(pos) == 0 {
		fmt.Fprintf(errOut, "[错误] 需要 add/del/list\n")
		return 2
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	action := pos[0]
	switch action {
	case "list":
		if kind == "bp" {
			addrs, err := s.ListBreakpoints()
			if err != nil {
				fmt.Fprintf(errOut, "[错误] %v\n", err)
				return 1
			}
			if len(addrs) == 0 {
				fmt.Fprintln(out, "（无断点）")
			}
			for _, a := range addrs {
				fmt.Fprintf(out, "  断点  0x%08X\n", a)
			}
		} else {
			wps, err := s.ListWatchpoints()
			if err != nil {
				fmt.Fprintf(errOut, "[错误] %v\n", err)
				return 1
			}
			if len(wps) == 0 {
				fmt.Fprintln(out, "（无观察点）")
			}
			for _, wp := range wps {
				fmt.Fprintf(out, "  观察点 0x%08X  len=%d  rw=%d\n", wp.Addr, wp.Len, wp.RW)
			}
		}
		return 0
	case "add", "del":
	default:
		fmt.Fprintf(errOut, "[错误] 未知操作 %s（支持 add/del/list）\n", action)
		return 2
	}

	if len(pos) < 2 {
		fmt.Fprintf(errOut, "[错误] %s %s 需要指定符号名或地址\n", kind, action)
		return 2
	}
	axf, err := resolveAXF(opts.axf)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	db, err := symbols.Open(axf)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 解析符号失败: %v\n", err)
		return 1
	}
	addr, _, _, err := resolveTarget(db, pos[1])
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}

	if kind == "bp" {
		if action == "add" {
			err = s.SetBreakpoint(addr)
		} else {
			err = s.ClearBreakpoint(addr)
		}
	} else {
		if action == "add" {
			err = s.SetWatchpoint(addr, size, rw)
		} else {
			err = s.ClearWatchpoint(addr)
		}
	}
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	fmt.Fprintf(out, "[OK] %s %s @ 0x%08X\n", kind, action, addr)
	return 0
}

func swdWait(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd wait", brief: "等待断点或观察点命中", flags: swdFlagDefs(&opts)}
	var timeoutMs int
	cmd.flags = append(cmd.flags, &flagDef{name: "timeout", takesValue: true, meta: "MS", help: "超时毫秒（默认 30000）", set: intFlag(&timeoutMs)})
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	if timeoutMs <= 0 {
		timeoutMs = 30000
	}

	axf, _ := resolveAXF(opts.axf)
	var db *symbols.DB
	if axf != "" {
		db, _ = symbols.Open(axf)
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	bps, _ := s.ListBreakpoints()
	wps, _ := s.ListWatchpoints()
	if len(bps) == 0 && len(wps) == 0 {
		fmt.Fprintln(errOut, "[错误] 还没有设置断点或观察点，先用 swd bp add / swd watch add。")
		fmt.Fprintln(errOut, "[提示] 断点只存在于当前 OpenOCD 会话，单次命令之间不会保留；")
		fmt.Fprintln(errOut, "       要做「设断点 -> 等命中 -> 看现场」的连续操作，请用同一次 swd wait 之前先 add。")
		return 1
	}

	if err := s.Resume(); err != nil {
		fmt.Fprintf(errOut, "[错误] 恢复运行失败: %v\n", err)
		return 1
	}

	fmt.Fprintf(out, "[swd] 已恢复运行，等待命中（最多 %d ms）...\n", timeoutMs)
	if err := s.WaitHalt(time.Duration(timeoutMs) * time.Millisecond); err != nil {
		fmt.Fprintf(errOut, "[超时] 未命中: %v\n", err)
		return 1
	}
	return printHaltContext(s, db, out, errOut, "命中")
}

// printHaltContext 打印停下来的现场：PC、SP、符号、故障寄存器
func printHaltContext(s *openocd.Server, db *symbols.DB, out, errOut io.Writer, why string) int {
	fmt.Fprintf(out, "\n=== %s ===\n", why)

	pc, err := s.Register("pc")
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 读取 PC 失败: %v\n", err)
		return 1
	}
	sp, _ := s.Register("sp")
	lr, _ := s.Register("lr")

	fmt.Fprintf(out, "  PC = 0x%08X", pc)
	if db != nil {
		if name, off := db.Symbolize(pc); name != "" {
			fmt.Fprintf(out, "  %s+0x%X", name, off)
		}
		if file, line := db.FileLine(pc); file != "" {
			fmt.Fprintf(out, "  (%s:%d)", file, line)
		}
	}
	fmt.Fprintln(out)
	fmt.Fprintf(out, "  SP = 0x%08X\n", sp)
	fmt.Fprintf(out, "  LR = 0x%08X", lr)
	if db != nil {
		if name, off := db.Symbolize(lr &^ 1); name != "" {
			fmt.Fprintf(out, "  %s+0x%X", name, off)
		}
	}
	fmt.Fprintln(out)

	if cfsr, err := s.ReadU32(0xE000ED28); err == nil && cfsr != 0 {
		fmt.Fprintf(out, "\n  注意：CFSR=0x%08X 有故障记录\n", cfsr)
		for _, d := range decodeFault(cfsr, 0) {
			fmt.Fprintf(out, "    - %s\n", d)
		}
	}
	return 0
}

func swdStep(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{name: "swd step", usage: "[N]", brief: "单步执行 N 条指令", flags: swdFlagDefs(&opts)}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	n := 1
	if len(pos) > 1 {
		fmt.Fprintf(errOut, "[错误] 至多一个位置参数\n")
		return 2
	}
	if len(pos) == 1 {
		v, err := strconv.Atoi(pos[0])
		if err != nil || v <= 0 {
			fmt.Fprintf(errOut, "[错误] 无效步数 %q\n", pos[0])
			return 2
		}
		n = v
	}

	axf, _ := resolveAXF(opts.axf)
	var db *symbols.DB
	if axf != "" {
		db, _ = symbols.Open(axf)
	}

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	for i := 0; i < n; i++ {
		// step 要求目标处于 halt 状态；若已运行先停下来
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				fmt.Fprintf(errOut, "[错误] 第 %d 步前暂停失败: %v\n", i+1, err)
				return 1
			}
		}
		if _, err := s.Command("step"); err != nil {
			fmt.Fprintf(errOut, "[错误] 第 %d 步失败: %v\n", i+1, err)
			return 1
		}
	}
	// step 之后目标会停在新位置，等它稳定
	time.Sleep(20 * time.Millisecond)
	return printHaltContext(s, db, out, errOut, fmt.Sprintf("单步 %d 条后", n))
}
