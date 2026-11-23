// Package openocd 提供 OpenOCD 子进程管理与 tcl RPC 客户端。
package openocd

import (
	"bufio"
	"bytes"
	"errors"
	"fmt"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

const (
	DefaultSpeed      = 2000
	DefaultExpectedID = "0x2ba01477"
	DefaultTimeout    = 10 * time.Second
	TargetName        = "at32.cpu"

	tclTerminator    = 0x1a
	startTimeout     = 15 * time.Second
	startPollPeriod  = 100 * time.Millisecond
	startDialTimeout = 300 * time.Millisecond
	logLimit         = 64 << 10
)

// Config 描述 OpenOCD 的启动参数。
type Config struct {
	ExePath    string        // openocd.exe 路径
	ScriptsDir string        // 可为空（我们用自包含配置，不依赖 scripts）
	Speed      int           // kHz，默认 2000
	Port       int           // tcl 端口，0 = 自动选空闲端口
	ExpectedID string        // 默认 "0x2ba01477"
	Timeout    time.Duration // 单条命令超时，默认 10s
}

// Server 管理一个 OpenOCD 子进程 + 它的 tcl_port 连接。
type Server struct {
	mu      sync.Mutex
	cfg     Config
	port    int
	tmpDir  string
	cmd     *exec.Cmd
	log     *logBuffer
	done    chan struct{}
	waitErr error
	conn    net.Conn
	br      *bufio.Reader
	bw      *bufio.Writer
	closed  bool
	broken  bool
	info    *TargetInfo
}

// CommandError 表示 OpenOCD 把错误文本直接作为应答返回的情况。
type CommandError struct {
	Command string
	Text    string
}

func (e *CommandError) Error() string { return e.Text }

// logBuffer 是并发安全的日志缓冲，只保留最近 64KB。
type logBuffer struct {
	mu  sync.Mutex
	buf bytes.Buffer
}

func (b *logBuffer) Write(p []byte) (int, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	n, err := b.buf.Write(p)
	if b.buf.Len() > logLimit {
		data := b.buf.Bytes()
		keep := make([]byte, logLimit)
		copy(keep, data[len(data)-logLimit:])
		b.buf.Reset()
		b.buf.Write(keep)
	}
	return n, err
}

func (b *logBuffer) String() string {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.buf.String()
}

func (b *logBuffer) tail(n int) string {
	s := b.String()
	if len(s) <= n {
		return s
	}
	return s[len(s)-n:]
}

// Start 启动 OpenOCD 并等待 tcl_port 就绪。
func Start(cfg Config) (*Server, error) {
	cfg = normalizeConfig(cfg)

	exe := cfg.ExePath
	if strings.TrimSpace(exe) == "" {
		p, err := Find()
		if err != nil {
			return nil, err
		}
		exe = p
	}
	abs, err := filepath.Abs(exe)
	if err != nil {
		return nil, fmt.Errorf("解析 openocd.exe 路径失败: %w", err)
	}
	if info, err := os.Stat(abs); err != nil || info.IsDir() {
		return nil, fmt.Errorf("找不到 openocd.exe: %s", abs)
	}

	attempts := 3
	if cfg.Port != 0 {
		attempts = 1
	}
	var lastErr error
	for i := 0; i < attempts; i++ {
		port := cfg.Port
		if port == 0 {
			p, err := freePort()
			if err != nil {
				return nil, err
			}
			port = p
		}
		s, err := startOn(cfg, abs, port)
		if err == nil {
			return s, nil
		}
		lastErr = err
		if s == nil || !isPortConflict(s.log.String()) {
			break
		}
	}
	return nil, lastErr
}

func normalizeConfig(cfg Config) Config {
	if cfg.Speed <= 0 {
		cfg.Speed = DefaultSpeed
	}
	if strings.TrimSpace(cfg.ExpectedID) == "" {
		cfg.ExpectedID = DefaultExpectedID
	}
	if cfg.Timeout <= 0 {
		cfg.Timeout = DefaultTimeout
	}
	if cfg.ScriptsDir != "" {
		if abs, err := filepath.Abs(cfg.ScriptsDir); err == nil {
			cfg.ScriptsDir = abs
		}
	}
	return cfg
}

func configText(cfg Config, port int) string {
	return fmt.Sprintf(`adapter driver cmsis-dap
transport select swd
adapter speed %d
tcl_port %d
gdb_port disabled
telnet_port disabled

swd newdap at32 cpu -expected-id %s
dap create at32.dap -chain-position at32.cpu
target create at32.cpu cortex_m -dap at32.dap

init
`, cfg.Speed, port, cfg.ExpectedID)
}

func startOn(cfg Config, exe string, port int) (*Server, error) {
	dir, err := os.MkdirTemp("", "cthermal-ocd-")
	if err != nil {
		return nil, fmt.Errorf("创建临时目录失败: %w", err)
	}
	cfgPath := filepath.Join(dir, "at32.cfg")
	if err := os.WriteFile(cfgPath, []byte(configText(cfg, port)), 0o644); err != nil {
		os.RemoveAll(dir)
		return nil, fmt.Errorf("写入 OpenOCD 配置失败: %w", err)
	}

	args := []string{"-f", cfgPath}
	if cfg.ScriptsDir != "" {
		args = append([]string{"-s", cfg.ScriptsDir}, args...)
	}
	cmd := exec.Command(exe, args...)
	logs := &logBuffer{}
	cmd.Stdout = logs
	cmd.Stderr = logs
	if err := cmd.Start(); err != nil {
		os.RemoveAll(dir)
		return nil, fmt.Errorf("启动 OpenOCD 失败: %w", err)
	}

	s := &Server{
		cfg:    cfg,
		port:   port,
		tmpDir: dir,
		cmd:    cmd,
		log:    logs,
		done:   make(chan struct{}),
	}
	go func() {
		s.waitErr = cmd.Wait()
		close(s.done)
	}()

	if err := s.connect(); err != nil {
		wrapped := s.failError(err)
		s.kill()
		<-s.done
		os.RemoveAll(s.tmpDir)
		return s, wrapped
	}
	return s, nil
}

func (s *Server) connect() error {
	addr := fmt.Sprintf("127.0.0.1:%d", s.port)
	deadline := time.Now().Add(startTimeout)
	for {
		conn, err := net.DialTimeout("tcp", addr, startDialTimeout)
		if err == nil {
			s.conn = conn
			s.br = bufio.NewReader(conn)
			s.bw = bufio.NewWriter(conn)
			return nil
		}
		if e := s.exitErr(); e != nil {
			return fmt.Errorf("OpenOCD 启动失败（%v）", e)
		}
		if time.Now().After(deadline) {
			return fmt.Errorf("等待 OpenOCD tcl 端口 %d 超时", s.port)
		}
		time.Sleep(startPollPeriod)
	}
}

func (s *Server) failError(err error) error {
	tail := strings.TrimSpace(s.log.tail(3000))
	hint := logHint(tail)
	if hint == "" {
		if code, ok := exitCode(s.exitErr()); ok && code == 0xC0000135 {
			hint = "提示：openocd.exe 缺少依赖 DLL，需保证 libcapstone/libftdi1/libhidapi-0/libjaylink-0/libusb-1.0 与它在同一目录。"
		}
	}
	var b strings.Builder
	b.WriteString(err.Error())
	if hint != "" {
		b.WriteString("\n")
		b.WriteString(hint)
	}
	if tail != "" {
		b.WriteString("\nOpenOCD 日志:\n")
		b.WriteString(tail)
	}
	return errors.New(b.String())
}

func logHint(text string) string {
	l := strings.ToLower(text)
	switch {
	case strings.Contains(l, "no device found"),
		strings.Contains(l, "unable to find"),
		strings.Contains(l, "cmd_info failed"),
		strings.Contains(l, "cannot read idr"),
		strings.Contains(l, "open failed"),
		strings.Contains(l, "could not initialize the dap"),
		strings.Contains(l, "libusb_error"):
		return "提示：调试器未响应，可能被 Keil 调试会话占用、未连接或供电不足；请关闭 Keil 的调试会话后重试。"
	case strings.Contains(l, "expected id"),
		strings.Contains(l, "expected-id"),
		strings.Contains(l, "idcode"):
		return "提示：SWD DPIDR 与预期值不符，检查 ExpectedID 或目标供电。"
	case strings.Contains(l, "dll"):
		return "提示：缺少 OpenOCD 依赖 DLL。"
	}
	return ""
}

func isPortConflict(text string) bool {
	l := strings.ToLower(text)
	return strings.Contains(l, "already in use") ||
		strings.Contains(l, "couldn't bind") ||
		strings.Contains(l, "couldn't listen") ||
		strings.Contains(l, "cannot bind") ||
		strings.Contains(l, "bind to port")
}

// Command 发送一条 tcl 命令并读取以 0x1a 终止的应答。
func (s *Server) Command(cmd string) (string, error) {
	return s.command(cmd, s.cfg.Timeout)
}

func (s *Server) command(cmd string, timeout time.Duration) (string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.commandLocked(cmd, timeout)
}

func (s *Server) commandLocked(cmd string, timeout time.Duration) (string, error) {
	if strings.ContainsRune(cmd, tclTerminator) {
		return "", errors.New("命令不能包含 0x1a 终止符")
	}
	if s.conn == nil || s.closed {
		return "", errors.New("OpenOCD 连接已关闭")
	}
	if s.broken {
		return "", errors.New("OpenOCD 连接已失效，请重新 Start")
	}
	if timeout <= 0 {
		timeout = DefaultTimeout
	}
	if err := s.conn.SetDeadline(time.Now().Add(timeout)); err != nil {
		return "", err
	}
	if _, err := s.bw.WriteString(cmd); err != nil {
		s.breakConn()
		return "", s.wrapIO(err)
	}
	if err := s.bw.WriteByte(tclTerminator); err != nil {
		s.breakConn()
		return "", s.wrapIO(err)
	}
	if err := s.bw.Flush(); err != nil {
		s.breakConn()
		return "", s.wrapIO(err)
	}
	line, err := s.br.ReadString(tclTerminator)
	if err != nil {
		s.breakConn()
		return strings.TrimSuffix(line, "\x1a"), s.wrapIO(err)
	}
	text := strings.TrimSuffix(line, "\x1a")
	if isErrorText(text) {
		return text, &CommandError{Command: cmd, Text: strings.TrimSpace(text)}
	}
	return text, nil
}

func (s *Server) breakConn() {
	s.broken = true
	if s.conn != nil {
		s.conn.Close()
		s.conn = nil
	}
}

func (s *Server) wrapIO(err error) error {
	var ne net.Error
	if errors.As(err, &ne) && ne.Timeout() {
		return fmt.Errorf("OpenOCD 命令超时（目标可能无响应）: %w", err)
	}
	if e := s.exitErr(); e != nil {
		return fmt.Errorf("OpenOCD 进程已退出（%v）: %w\n日志:\n%s", e, err, strings.TrimSpace(s.log.tail(2000)))
	}
	if tail := strings.TrimSpace(s.log.tail(800)); tail != "" {
		return fmt.Errorf("OpenOCD 连接中断: %w\n日志:\n%s", err, tail)
	}
	return fmt.Errorf("OpenOCD 连接中断: %w", err)
}

func isErrorText(text string) bool {
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}
		switch {
		case strings.HasPrefix(line, "Error:"),
			strings.HasPrefix(line, "wrong # args"),
			strings.HasPrefix(line, "invalid command name"),
			strings.HasPrefix(line, "unknown command"):
			return true
		}
	}
	return false
}

// Close 关闭 tcl 连接并终止 OpenOCD 进程。
func (s *Server) Close() error {
	s.mu.Lock()
	if s.closed {
		s.mu.Unlock()
		return nil
	}
	s.closed = true
	conn := s.conn
	if conn != nil {
		conn.SetWriteDeadline(time.Now().Add(300 * time.Millisecond))
		conn.Write([]byte("shutdown\x1a"))
	}
	s.mu.Unlock()

	if conn != nil {
		conn.Close()
	}
	s.mu.Lock()
	s.conn = nil
	tmpDir := s.tmpDir
	s.tmpDir = ""
	hasProcess := s.cmd != nil
	s.mu.Unlock()
	if hasProcess {
		select {
		case <-s.done:
		case <-time.After(3 * time.Second):
			s.kill()
			<-s.done
		}
	}
	if tmpDir != "" {
		os.RemoveAll(tmpDir)
	}
	return nil
}

func (s *Server) kill() {
	if s.cmd != nil && s.cmd.Process != nil {
		s.cmd.Process.Kill()
	}
}

func (s *Server) exitErr() error {
	select {
	case <-s.done:
		return s.waitErr
	default:
		return nil
	}
}

func freePort() (int, error) {
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		return 0, fmt.Errorf("分配空闲端口失败: %w", err)
	}
	defer l.Close()
	return l.Addr().(*net.TCPAddr).Port, nil
}

func exitCode(err error) (uint32, bool) {
	var ee *exec.ExitError
	if err == nil || !errors.As(err, &ee) {
		return 0, false
	}
	return uint32(ee.ExitCode()), true
}
