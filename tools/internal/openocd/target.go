package openocd

import (
	"errors"
	"fmt"
	"regexp"
	"strconv"
	"strings"
	"time"
)

const (
	DHCSR  = 0xE000EDF0
	CFSR   = 0xE000ED28
	HFSR   = 0xE000ED2C
	MMFAR  = 0xE000ED34
	BFAR   = 0xE000ED38
	IWDGPR = 0x40003004
	IWDGSR = 0x4000300C

	fpCtrlReg = 0xE0002000
	fpCompReg = 0xE0002008

	dhcsrSHalt = 1 << 17

	memChunk = 16
)

var (
	dpidrRE = regexp.MustCompile(`SWD DPIDR (0x[0-9a-fA-F]+)`)
	capsRE  = regexp.MustCompile(`target has (\d+) breakpoints, (\d+) watchpoints`)
	nameRE  = regexp.MustCompile(`\[([^\]]+)\] Cortex-M`)
)

// Watchpoint 描述一个 DWT 观察点。
type Watchpoint struct {
	Addr uint64
	Len  int
	RW   int
}

// TargetInfo 描述目标芯片。
type TargetInfo struct {
	Name        string
	DPIDR       uint64
	Breakpoints int
	Watchpoints int
}

// Halt 请求目标停止运行。
func (s *Server) Halt() error {
	_, err := s.Command("halt")
	return err
}

// Resume 让目标继续运行。
func (s *Server) Resume() error {
	_, err := s.Command("resume")
	return err
}

// WaitHalt 等待目标因断点或观察点停止。
// OpenOCD 的 wait_halt 先返回、目标随后才停，直接读 PC 会拿到 0，
// 所以要等 DHCSR.S_HALT 真正置位。
func (s *Server) WaitHalt(timeout time.Duration) error {
	ms := int(timeout / time.Millisecond)
	if ms <= 0 {
		ms = 1
	}
	wait := timeout + s.cfg.Timeout
	if _, err := s.command(fmt.Sprintf("wait_halt %d", ms), wait); err != nil {
		return err
	}
	// 断点命中瞬间 S_HALT 由硬件置位，正常几十毫秒内就能看到；
	// 用 stopped 状态兜底，避免个别驱动下 DHCSR 读到旧值。
	for i := 0; i < 100; i++ {
		if halted, err := s.IsHalted(); err == nil && halted {
			return nil
		}
		if text, err := s.Command("halt"); err == nil && strings.Contains(text, "halted") {
			return nil
		}
		time.Sleep(10 * time.Millisecond)
	}
	return errors.New("等待内核停稳超时")
}

// Reset 复位并停在复位向量。
func (s *Server) Reset() error {
	_, err := s.Command("reset halt")
	return err
}

// ReadMem 按 16 字节分块读取内存。
func (s *Server) ReadMem(addr uint64, n int) ([]byte, error) {
	if n < 0 {
		return nil, fmt.Errorf("读取长度非法: %d", n)
	}
	out := make([]byte, 0, n)
	for len(out) < n {
		cnt := n - len(out)
		if cnt > memChunk {
			cnt = memChunk
		}
		chunk, err := s.readBlock(addr+uint64(len(out)), cnt)
		if err != nil {
			return out, err
		}
		out = append(out, chunk...)
	}
	return out, nil
}

func (s *Server) readBlock(addr uint64, n int) ([]byte, error) {
	text, err := s.Command(fmt.Sprintf("mdb 0x%08x %d", addr, n))
	if err != nil {
		return nil, fmt.Errorf("读内存 0x%08x 失败: %w", addr, err)
	}
	data, err := parseMDB(text)
	if err != nil {
		return nil, fmt.Errorf("解析 mdb 应答失败: %w", err)
	}
	if len(data) < n {
		return nil, fmt.Errorf("mdb 返回字节数不足: 期望 %d，实际 %d", n, len(data))
	}
	return data[:n], nil
}

// ReadU32 读取一个 32 位字。
func (s *Server) ReadU32(addr uint64) (uint32, error) {
	words, err := s.ReadWords(addr, 1)
	if err != nil {
		return 0, err
	}
	return words[0], nil
}

// WriteMem 写字节，未对齐部分逐字节写，对齐部分整字写。
func (s *Server) WriteMem(addr uint64, data []byte) error {
	i := 0
	if rem := addr % 4; rem != 0 && len(data) > 0 {
		n := int(4 - rem)
		if n > len(data) {
			n = len(data)
		}
		for _, b := range data[:n] {
			if _, err := s.Command(fmt.Sprintf("mwb 0x%08x 0x%02x", addr+uint64(i), b)); err != nil {
				return fmt.Errorf("写内存 0x%08x 失败: %w", addr+uint64(i), err)
			}
			i++
		}
	}
	for ; i+4 <= len(data); i += 4 {
		v := le32(data[i:])
		if _, err := s.Command(fmt.Sprintf("mww 0x%08x 0x%08x", addr+uint64(i), v)); err != nil {
			return fmt.Errorf("写内存 0x%08x 失败: %w", addr+uint64(i), err)
		}
	}
	for ; i < len(data); i++ {
		if _, err := s.Command(fmt.Sprintf("mwb 0x%08x 0x%02x", addr+uint64(i), data[i])); err != nil {
			return fmt.Errorf("写内存 0x%08x 失败: %w", addr+uint64(i), err)
		}
	}
	return nil
}

// Register 读取一个核心寄存器。
func (s *Server) Register(name string) (uint64, error) {
	text, err := s.Command("reg " + name)
	if err != nil {
		return 0, fmt.Errorf("读寄存器 %s 失败: %w", name, err)
	}
	v, ok := parseRegister(text)
	if !ok {
		return 0, fmt.Errorf("解析寄存器 %s 应答失败: %q", name, strings.TrimSpace(text))
	}
	return v, nil
}

func parseRegister(text string) (uint64, bool) {
	i := strings.LastIndex(text, ":")
	if i < 0 {
		return 0, false
	}
	v, err := parseUint(strings.TrimSpace(text[i+1:]))
	if err != nil {
		return 0, false
	}
	return v, true
}

// SetBreakpoint 设置 Thumb 硬件断点。
// 实测本机 OpenOCD 0.12.0（MSYS2 构建）的 `bp` 只把地址记进内部表，
// 并不写 FPB 硬件（FP_COMPn 始终为 0，手动写入也不触发），
// 所以设完必须回读验证，不让调用方误以为断点生效了。
func (s *Server) SetBreakpoint(addr uint64) error {
	if _, err := s.Command(fmt.Sprintf("bp 0x%08x 2", addr)); err != nil {
		return err
	}
	return s.verifyFPB(addr)
}

// verifyFPB 回读 FPB 比较器，确认断点地址真的进了硬件。
func (s *Server) verifyFPB(addr uint64) error {
	ctrl, err := s.ReadU32(fpCtrlReg)
	if err != nil {
		return err
	}
	numCode := int((ctrl>>12)&0xF)*2 + 2
	if numCode > 8 {
		numCode = 8
	}
	want := addr &^ 1
	for i := 0; i < numCode; i++ {
		v, err := s.ReadU32(fpCompReg + uint64(i)*4)
		if err != nil {
			continue
		}
		if uint64(v&^1) == want {
			return nil
		}
	}
	return errors.New(
		"断点只记入了 OpenOCD 内部表，没有写进 FPB 硬件（FP_COMP 全为 0），实际不会触发。\n" +
			"这是 OpenOCD 0.12.0 在 AT32F435 上的已知限制，替代方案：\n" +
			"  · DWT 观察点抓变量访问：cthermal swd watch add <符号>（实测可用）\n" +
			"  · 任意时刻看现场：cthermal swd halt 然后 cthermal swd bt\n" +
			"  · 单步：swd serve 后发 {\"cmd\":\"step\"}")
}

// ClearBreakpoint 清除指定地址的硬件断点。
func (s *Server) ClearBreakpoint(addr uint64) error {
	_, err := s.Command(fmt.Sprintf("rbp 0x%08x", addr))
	return err
}

// ListBreakpoints 列出所有硬件断点地址。
func (s *Server) ListBreakpoints() ([]uint64, error) {
	text, err := s.Command("bp")
	if err != nil {
		return nil, err
	}
	return parseBreakpoints(text), nil
}

func parseBreakpoints(text string) []uint64 {
	var out []uint64
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if !strings.Contains(line, "breakpoint:") {
			continue
		}
		i := strings.Index(line, ":")
		if i < 0 {
			continue
		}
		fields := strings.Split(line[i+1:], ",")
		if len(fields) == 0 {
			continue
		}
		v, err := parseUint(strings.TrimSpace(fields[0]))
		if err != nil {
			continue
		}
		out = append(out, v)
	}
	return out
}

// SetWatchpoint 设置 DWT 观察点，rw 取 "r"、"w" 或 "a"。
func (s *Server) SetWatchpoint(addr uint64, size int, rw string) error {
	if size <= 0 {
		size = 4
	}
	switch rw {
	case "r", "w", "a":
	default:
		return fmt.Errorf("观察点类型非法: %q（可选 r/w/a）", rw)
	}
	_, err := s.Command(fmt.Sprintf("wp 0x%08x %d %s", addr, size, rw))
	return err
}

// ClearWatchpoint 清除指定地址的观察点。
func (s *Server) ClearWatchpoint(addr uint64) error {
	_, err := s.Command(fmt.Sprintf("rwp 0x%08x", addr))
	return err
}

// ListWatchpoints 列出所有 DWT 观察点。
func (s *Server) ListWatchpoints() ([]Watchpoint, error) {
	text, err := s.Command("wp")
	if err != nil {
		return nil, err
	}
	return parseWatchpoints(text), nil
}

func parseWatchpoints(text string) []Watchpoint {
	var out []Watchpoint
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if !strings.Contains(line, "address:") {
			continue
		}
		var w Watchpoint
		ok := true
		for _, part := range strings.Split(line, ",") {
			k, v, found := strings.Cut(part, ":")
			if !found {
				continue
			}
			k = strings.TrimSpace(k)
			v = strings.TrimSpace(v)
			var err error
			switch k {
			case "address":
				w.Addr, err = parseUint(v)
			case "len":
				var n uint64
				n, err = parseUint(v)
				w.Len = int(n)
			case "r/w/a":
				var n uint64
				n, err = parseUint(v)
				w.RW = int(n)
			}
			if err != nil {
				ok = false
				break
			}
		}
		if ok && w.Addr != 0 {
			out = append(out, w)
		}
	}
	return out
}

// IsHalted 通过 DHCSR.S_HALT 判断目标是否已停止。
func (s *Server) IsHalted() (bool, error) {
	v, err := s.ReadU32(DHCSR)
	if err != nil {
		return false, err
	}
	return v&dhcsrSHalt != 0, nil
}

// currentImage 判断目标当前运行的是 App 还是 Bootloader。
// 依据 SCB->VTOR：Bootloader 用 0x08000000，App 用 0x08010000。
// 这个判断很重要：停在 Bootloader 时，RAM 里还是 App 上次运行的残留数据，
// 直接解引用 pxCurrentTCB 会读到看起来"正常"但其实过期的任务表。
func (s *Server) CurrentImage() (string, uint64, error) {
	vtor, err := s.ReadU32(0xE000ED08)
	if err != nil {
		return "", 0, err
	}
	switch {
	case vtor == 0x08000000:
		return "Bootloader", uint64(vtor), nil
	case vtor == 0x08010000:
		return "App", uint64(vtor), nil
	default:
		return fmt.Sprintf("未知(VTOR=0x%08X)", vtor), uint64(vtor), nil
	}
}

// EnsureApp 确认当前跑的是 App，否则返回明确错误。
// 调试 FreeRTOS 任务、变量等功能前必须先通过它。
func (s *Server) EnsureApp() error {
	name, vtor, err := s.CurrentImage()
	if err != nil {
		return err
	}
	if name == "App" {
		return nil
	}
	return fmt.Errorf(
		"目标当前运行的是 %s（VTOR=0x%08X），不是 App。\n"+
			"此时 RAM 里是 App 上次运行的残留数据，任务表/变量都会看起来正常但实际是过期的。\n"+
			"请先让设备进入 App：cthermal swd reset（复位后由 Bootloader 跳转），"+
			"或用 cthermal flash --backend usb 重新烧录", name, vtor)
}

// Info 从启动日志提取芯片名称、DPIDR 与断点/观察点数量。
func (s *Server) Info() (*TargetInfo, error) {
	s.mu.Lock()
	cached := s.info
	s.mu.Unlock()
	if cached != nil {
		return cached, nil
	}

	logText := s.log.String()
	if !strings.Contains(logText, "SWD DPIDR") {
		if e := s.exitErr(); e != nil {
			return nil, fmt.Errorf("OpenOCD 已退出，无法获取目标信息: %v", e)
		}
		return nil, errors.New("OpenOCD 日志中还没有目标信息（尚未连接成功或目标未响应）")
	}
	info := &TargetInfo{}
	if m := dpidrRE.FindStringSubmatch(logText); m != nil {
		info.DPIDR, _ = strconv.ParseUint(strings.TrimPrefix(m[1], "0x"), 16, 64)
	}
	if m := capsRE.FindStringSubmatch(logText); m != nil {
		info.Breakpoints, _ = strconv.Atoi(m[1])
		info.Watchpoints, _ = strconv.Atoi(m[2])
	}
	if m := nameRE.FindStringSubmatch(logText); m != nil {
		info.Name = m[1]
	}
	if info.DPIDR == 0 {
		return nil, errors.New("未能从 OpenOCD 日志解析 DPIDR")
	}

	s.mu.Lock()
	s.info = info
	s.mu.Unlock()
	return info, nil
}

// DPIDR 读取 SWD DPIDR。
func (s *Server) DPIDR() (uint64, error) {
	info, err := s.Info()
	if err != nil {
		return 0, err
	}
	return info.DPIDR, nil
}

func parseDPIDR(text string) (uint64, bool) {
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if !strings.Contains(strings.ToLower(line), "dpidr") {
			continue
		}
		i := strings.LastIndex(line, "0x")
		if i < 0 {
			continue
		}
		end := i + 2
		for end < len(line) && isHexDigit(line[end]) {
			end++
		}
		if end == i+2 {
			continue
		}
		v, err := strconv.ParseUint(line[i+2:end], 16, 64)
		if err != nil {
			continue
		}
		return v, true
	}
	return 0, false
}

func isHexDigit(c byte) bool {
	return c >= '0' && c <= '9' || c >= 'a' && c <= 'f' || c >= 'A' && c <= 'F'
}

func parseUint(s string) (uint64, error) {
	s = strings.TrimSpace(s)
	if s == "" {
		return 0, fmt.Errorf("空数值")
	}
	if strings.HasPrefix(s, "0x") || strings.HasPrefix(s, "0X") {
		return strconv.ParseUint(s[2:], 16, 64)
	}
	v, err := strconv.ParseUint(s, 10, 64)
	if err == nil {
		return v, nil
	}
	return strconv.ParseUint(s, 16, 64)
}

func le32(b []byte) uint32 {
	return uint32(b[0]) | uint32(b[1])<<8 | uint32(b[2])<<16 | uint32(b[3])<<24
}
