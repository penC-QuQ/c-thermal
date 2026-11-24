package openocd

import (
	"archive/tar"
	"archive/zip"
	"bufio"
	"bytes"
	"compress/gzip"
	"fmt"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// fakeServer 起一个本地假 OpenOCD tcl 服务，按 0x1a 分帧应答。
type fakeServer struct {
	t    *testing.T
	ln   net.Listener
	reqs chan string
	errs chan error
}

func newFake(t *testing.T, handler func(cmd string) (string, error)) (*Server, *fakeServer) {
	t.Helper()
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatalf("listen: %v", err)
	}
	fs := &fakeServer{t: t, ln: ln, reqs: make(chan string, 64), errs: make(chan error, 1)}
	ready := make(chan struct{})
	go func() {
		conn, err := ln.Accept()
		close(ready)
		if err != nil {
			fs.errs <- err
			return
		}
		defer conn.Close()
		r := bufio.NewReader(conn)
		w := bufio.NewWriter(conn)
		for {
			cmd, err := r.ReadString(0x1a)
			if err != nil {
				return
			}
			cmd = strings.TrimSuffix(cmd, "\x1a")
			fs.reqs <- cmd
			resp, err := handler(cmd)
			if err != nil {
				return
			}
			w.WriteString(resp)
			w.WriteByte(0x1a)
			if err := w.Flush(); err != nil {
				return
			}
		}
	}()

	conn, err := net.Dial("tcp", ln.Addr().String())
	if err != nil {
		t.Fatalf("dial: %v", err)
	}
	<-ready
	s := &Server{
		cfg:  Config{Timeout: 2 * time.Second, Speed: 2000, ExpectedID: DefaultExpectedID},
		conn: conn,
		br:   bufio.NewReader(conn),
		bw:   bufio.NewWriter(conn),
		log:  &logBuffer{},
		done: make(chan struct{}),
	}
	t.Cleanup(func() {
		s.mu.Lock()
		if s.conn != nil {
			s.conn.Close()
		}
		s.mu.Unlock()
		ln.Close()
	})
	return s, fs
}

func TestCommandSingleLine(t *testing.T) {
	s, fs := newFake(t, func(cmd string) (string, error) {
		return "pc (/32): 0x08001234\n", nil
	})
	got, err := s.Command("reg pc")
	if err != nil {
		t.Fatalf("Command: %v", err)
	}
	if got != "pc (/32): 0x08001234\n" {
		t.Fatalf("got %q", got)
	}
	if cmd := <-fs.reqs; cmd != "reg pc" {
		t.Fatalf("server saw %q", cmd)
	}
}

func TestCommandMultiLine(t *testing.T) {
	const resp = "0x2003e1a8: 2005b428 2005b708 2005b738 20053918 2005b750 2005b720 00000001 2005b430 \n" +
		"0x2003e1c8: ffffffff ffffffff 2005b430 2005b430 \n"
	s, _ := newFake(t, func(cmd string) (string, error) { return resp, nil })

	got, err := s.Command("mdw 0x2003e1a8 12")
	if err != nil {
		t.Fatalf("Command: %v", err)
	}
	if got != resp {
		t.Fatalf("got %q, want %q", got, resp)
	}
	words, err := parseMDW(got)
	if err != nil {
		t.Fatalf("parseMDW: %v", err)
	}
	if len(words) != 12 {
		t.Fatalf("words = %d, want 12", len(words))
	}
	if words[0] != 0x2005b428 || words[11] != 0x2005b430 {
		t.Fatalf("words = %08x", words)
	}
}

func TestCommandErrorText(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) {
		return "Error: can't add write watchpoint at 0x2005b6f8, target running\n", nil
	})
	got, err := s.Command("wp 0x2005b6f8 4 w")
	var ce *CommandError
	if err == nil || !asCommandError(err, &ce) {
		t.Fatalf("err = %v, want CommandError", err)
	}
	if !strings.Contains(ce.Text, "target running") {
		t.Fatalf("text = %q", ce.Text)
	}
	if !strings.HasPrefix(got, "Error:") {
		t.Fatalf("got = %q", got)
	}
}

func asCommandError(err error, target **CommandError) bool {
	ce, ok := err.(*CommandError)
	if ok {
		*target = ce
	}
	return ok
}

func TestCommandTimeout(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) {
		time.Sleep(3 * time.Second)
		return "", nil
	})
	s.cfg.Timeout = 200 * time.Millisecond
	start := time.Now()
	_, err := s.Command("halt")
	if err == nil {
		t.Fatal("expected timeout error")
	}
	if time.Since(start) > 2*time.Second {
		t.Fatalf("timeout took too long: %v", time.Since(start))
	}
	if !strings.Contains(err.Error(), "超时") {
		t.Fatalf("err = %v", err)
	}
}

func TestCommandRejectsTerminator(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) { return "", nil })
	if _, err := s.Command("halt\x1a"); err == nil {
		t.Fatal("expected error for embedded terminator")
	}
}

func TestReadMemChunks(t *testing.T) {
	s, fs := newFake(t, func(cmd string) (string, error) {
		var addr uint64
		var n int
		if _, err := fmt.Sscanf(cmd, "mdb 0x%x %d", &addr, &n); err != nil {
			return "Error: bad command\n", nil
		}
		var b strings.Builder
		fmt.Fprintf(&b, "0x%08x:", addr)
		for i := 0; i < n; i++ {
			fmt.Fprintf(&b, " %02x", byte(int(addr)+i))
		}
		b.WriteString(" \n")
		return b.String(), nil
	})

	data, err := s.ReadMem(0x20000000, 40)
	if err != nil {
		t.Fatalf("ReadMem: %v", err)
	}
	if len(data) != 40 {
		t.Fatalf("len = %d, want 40", len(data))
	}
	for i, b := range data {
		if want := byte(0x00 + i); b != want {
			t.Fatalf("data[%d] = %02x, want %02x", i, b, want)
		}
	}
	want := []string{"mdb 0x20000000 16", "mdb 0x20000010 16", "mdb 0x20000020 8"}
	for i, w := range want {
		if got := <-fs.reqs; got != w {
			t.Fatalf("req[%d] = %q, want %q", i, got, w)
		}
	}
}

func TestReadMemShortAnswer(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) {
		return "0x20000000: 01 02 \n", nil
	})
	if _, err := s.ReadMem(0x20000000, 4); err == nil {
		t.Fatal("expected short-answer error")
	}
}

func TestParseMDBMultiLine(t *testing.T) {
	const resp = "0x2003e1a8: 20 ed 04 20 08 b7 05 20 38 b7 05 20 18 39 05 20 50 b7 05 20 20 b7 05 20 01 00 00 00 30 b4 05 20 \n" +
		"0x2003e1c8: ff \n"
	got, err := parseMDB(resp)
	if err != nil {
		t.Fatalf("parseMDB: %v", err)
	}
	if len(got) != 33 {
		t.Fatalf("len = %d, want 33", len(got))
	}
	if got[0] != 0x20 || got[32] != 0xff {
		t.Fatalf("got = % x", got)
	}
}

func TestParseMDBRejectsGarbage(t *testing.T) {
	if _, err := parseMDB("Error: cannot read memory\n"); err == nil {
		t.Fatal("expected error")
	}
}

func TestParseRegister(t *testing.T) {
	cases := []struct {
		text string
		want uint64
	}{
		{"pc (/32): 0x08001234\n", 0x08001234},
		{"sp (/32): 0x200611e0\n", 0x200611e0},
		{"xPSR (/32): 0x21000000", 0x21000000},
	}
	for _, c := range cases {
		got, ok := parseRegister(c.text)
		if !ok || got != c.want {
			t.Fatalf("parseRegister(%q) = 0x%x, %v", c.text, got, ok)
		}
	}
	if _, ok := parseRegister("Error: no such register"); ok {
		t.Fatal("expected parse failure")
	}
}

func TestRegister(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) {
		if cmd != "reg pc" {
			return "Error: bad\n", nil
		}
		return "pc (/32): 0x08001234\n", nil
	})
	got, err := s.Register("pc")
	if err != nil {
		t.Fatalf("Register: %v", err)
	}
	if got != 0x08001234 {
		t.Fatalf("got 0x%x", got)
	}
}

func TestParseBreakpoints(t *testing.T) {
	text := "IVA breakpoint: 0x08046230, 0x2, 0x00\n" +
		"IVA breakpoint: 0x08001000, 0x2, 0x00\n"
	got := parseBreakpoints(text)
	if len(got) != 2 || got[0] != 0x08046230 || got[1] != 0x08001000 {
		t.Fatalf("got %v", got)
	}
	if got := parseBreakpoints(""); len(got) != 0 {
		t.Fatalf("got %v, want empty", got)
	}
}

func TestListBreakpoints(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) {
		if cmd != "bp" {
			return "Error: bad\n", nil
		}
		return "IVA breakpoint: 0x08046230, 0x2, 0x00\n", nil
	})
	got, err := s.ListBreakpoints()
	if err != nil {
		t.Fatalf("ListBreakpoints: %v", err)
	}
	if len(got) != 1 || got[0] != 0x08046230 {
		t.Fatalf("got %v", got)
	}
}

func TestParseWatchpoints(t *testing.T) {
	text := "address: 0x2005b6f8, len: 0x00000004, r/w/a: 1, value: 0x00000000, mask: 0xffffffff\n" +
		"address: 0x2005b700, len: 0x00000002, r/w/a: 3, value: 0x00000000, mask: 0xffffffff\n"
	got := parseWatchpoints(text)
	if len(got) != 2 {
		t.Fatalf("got %d watchpoints", len(got))
	}
	if got[0] != (Watchpoint{Addr: 0x2005b6f8, Len: 4, RW: 1}) {
		t.Fatalf("got[0] = %+v", got[0])
	}
	if got[1] != (Watchpoint{Addr: 0x2005b700, Len: 2, RW: 3}) {
		t.Fatalf("got[1] = %+v", got[1])
	}
}

func TestSetWatchpointValidatesRW(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) { return "", nil })
	if err := s.SetWatchpoint(0x20000000, 4, "x"); err == nil {
		t.Fatal("expected error for invalid rw")
	}
	if err := s.SetWatchpoint(0x20000000, 4, "w"); err != nil {
		t.Fatalf("SetWatchpoint: %v", err)
	}
}

func TestIsHalted(t *testing.T) {
	for _, c := range []struct {
		val  uint32
		want bool
	}{
		{0x01010001, false},
		{0x00030003, true},
	} {
		v := c.val
		s, _ := newFake(t, func(cmd string) (string, error) {
			return fmt.Sprintf("0xe000edf0: %08x \n", v), nil
		})
		got, err := s.IsHalted()
		if err != nil {
			t.Fatalf("IsHalted: %v", err)
		}
		if got != c.want {
			t.Fatalf("DHCSR 0x%08x -> %v, want %v", c.val, got, c.want)
		}
	}
}

func TestWriteMemAligned(t *testing.T) {
	s, fs := newFake(t, func(cmd string) (string, error) { return "", nil })
	if err := s.WriteMem(0x20000000, []byte{0x11, 0x22, 0x33, 0x44, 0x55, 0x66}); err != nil {
		t.Fatalf("WriteMem: %v", err)
	}
	want := []string{
		"mww 0x20000000 0x44332211",
		"mwb 0x20000004 0x55",
		"mwb 0x20000005 0x66",
	}
	for i, w := range want {
		if got := <-fs.reqs; got != w {
			t.Fatalf("req[%d] = %q, want %q", i, got, w)
		}
	}
}

func TestWriteMemAlignment(t *testing.T) {
	s, fs := newFake(t, func(cmd string) (string, error) { return "", nil })
	data := []byte{0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa}
	if err := s.WriteMem(0x20000002, data); err != nil {
		t.Fatalf("WriteMem: %v", err)
	}
	want := []string{
		"mwb 0x20000002 0x11",
		"mwb 0x20000003 0x22",
		"mww 0x20000004 0x66554433",
		"mww 0x20000008 0xaa998877",
	}
	for i, w := range want {
		if got := <-fs.reqs; got != w {
			t.Fatalf("req[%d] = %q, want %q", i, got, w)
		}
	}
}

func TestParseDPIDRFromLog(t *testing.T) {
	logText := `Info : clock speed 2000 kHz
Info : SWD DPIDR 0x2ba01477
Info : [at32.cpu] Cortex-M4 r0p1 processor detected
Info : [at32.cpu] target has 6 breakpoints, 4 watchpoints
Info : Listening on port 6666 for tcl connections
`
	m := dpidrRE.FindStringSubmatch(logText)
	if m == nil {
		t.Fatal("dpidr regexp did not match")
	}
	if m[1] != "0x2ba01477" {
		t.Fatalf("m[1] = %q", m[1])
	}
	caps := capsRE.FindStringSubmatch(logText)
	if caps == nil || caps[1] != "6" || caps[2] != "4" {
		t.Fatalf("caps = %v", caps)
	}
	names := nameRE.FindStringSubmatch(logText)
	if names == nil || names[1] != "at32.cpu" {
		t.Fatalf("names = %v", names)
	}
}

func TestInfo(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) { return "", nil })
	s.log.Write([]byte("Info : SWD DPIDR 0x2ba01477\n" +
		"Info : [at32.cpu] Cortex-M4 r0p1 processor detected\n" +
		"Info : [at32.cpu] target has 6 breakpoints, 4 watchpoints\n"))
	info, err := s.Info()
	if err != nil {
		t.Fatalf("Info: %v", err)
	}
	if info.DPIDR != 0x2ba01477 || info.Breakpoints != 6 || info.Watchpoints != 4 || info.Name != "at32.cpu" {
		t.Fatalf("info = %+v", info)
	}
	again, err := s.Info()
	if err != nil || again != info {
		t.Fatalf("cached Info = %+v, %v", again, err)
	}
}

func TestInfoWithoutTarget(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) { return "", nil })
	if _, err := s.Info(); err == nil {
		t.Fatal("expected error when log has no target info")
	}
}

func TestCurrentImage(t *testing.T) {
	cases := []struct {
		vtor uint32
		want string
	}{
		{0x08000000, "Bootloader"},
		{0x08010000, "App"},
		{0x20000000, "未知(VTOR=0x20000000)"},
	}
	for _, c := range cases {
		v := c.vtor
		s, _ := newFake(t, func(cmd string) (string, error) {
			return fmt.Sprintf("0xe000ed08: %08x \n", v), nil
		})
		got, vtor, err := s.CurrentImage()
		if err != nil {
			t.Fatalf("CurrentImage: %v", err)
		}
		if got != c.want || vtor != uint64(c.vtor) {
			t.Fatalf("VTOR 0x%08x -> %q, 0x%x", c.vtor, got, vtor)
		}
	}
}

func TestEnsureApp(t *testing.T) {
	v := uint32(0x08000000)
	s, _ := newFake(t, func(cmd string) (string, error) {
		return fmt.Sprintf("0xe000ed08: %08x \n", v), nil
	})
	if err := s.EnsureApp(); err == nil || !strings.Contains(err.Error(), "Bootloader") {
		t.Fatalf("EnsureApp on bootloader = %v", err)
	}

	v = 0x08010000
	s2, _ := newFake(t, func(cmd string) (string, error) {
		return fmt.Sprintf("0xe000ed08: %08x \n", v), nil
	})
	if err := s2.EnsureApp(); err != nil {
		t.Fatalf("EnsureApp on app: %v", err)
	}
}

func TestSetBreakpointFPBVerify(t *testing.T) {
	ctrl := uint32(0x00000261)
	base := uint64(0xE0002008)
	s, fs := newFake(t, func(cmd string) (string, error) {
		switch {
		case cmd == "bp 0x08046230 2":
			return "breakpoint set at 0x08046230\n", nil
		case cmd == "mdw 0xe0002000 1":
			return fmt.Sprintf("0xe0002000: %08x \n", ctrl), nil
		case strings.HasPrefix(cmd, "mdw 0xe0002008"):
			return "0xe0002008: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 \n", nil
		}
		return "", nil
	})
	err := s.SetBreakpoint(0x08046230)
	if err == nil || !strings.Contains(err.Error(), "FPB") {
		t.Fatalf("SetBreakpoint = %v, want FPB warning", err)
	}
	drew := 0
	for {
		select {
		case <-fs.reqs:
			drew++
			continue
		default:
		}
		break
	}
	if drew < 3 {
		t.Fatalf("只发了 %d 条命令，应包含回读验证", drew)
	}
	_ = base
}

func TestWaitHaltSettles(t *testing.T) {
	n := 0
	s, _ := newFake(t, func(cmd string) (string, error) {
		switch {
		case cmd == "wait_halt 5000":
			return "", nil
		case cmd == "mdw 0xe000edf0 1":
			n++
			if n < 3 {
				return "0xe000edf0: 01010001 \n", nil
			}
			return "0xe000edf0: 00030003 \n", nil
		}
		return "", nil
	})
	if err := s.WaitHalt(5 * time.Second); err != nil {
		t.Fatalf("WaitHalt: %v", err)
	}
}

func TestConfigText(t *testing.T) {
	text := configText(Config{Speed: 2000, ExpectedID: "0x2ba01477"}, 6666)
	for _, want := range []string{
		"adapter driver cmsis-dap",
		"transport select swd",
		"adapter speed 2000",
		"tcl_port 6666",
		"gdb_port disabled",
		"telnet_port disabled",
		"swd newdap at32 cpu -expected-id 0x2ba01477",
		"target create at32.cpu cortex_m -dap at32.dap",
		"init",
	} {
		if !strings.Contains(text, want) {
			t.Fatalf("config missing %q:\n%s", want, text)
		}
	}
	if strings.Index(text, "tcl_port") > strings.Index(text, "\ninit") {
		t.Fatal("tcl_port must precede init")
	}
}

func TestIsPortConflict(t *testing.T) {
	yes := []string{
		"Error: couldn't bind tcl to socket on port 6666: Address already in use",
		"Error: cannot bind socket",
	}
	for _, s := range yes {
		if !isPortConflict(s) {
			t.Fatalf("isPortConflict(%q) = false", s)
		}
	}
	if isPortConflict("Info : SWD DPIDR 0x2ba01477") {
		t.Fatal("unexpected port conflict")
	}
}

func TestLogHint(t *testing.T) {
	cases := map[string]string{
		"Error: CMSIS-DAP command CMD_INFO failed.":   "调试器未响应",
		"Error: Error connecting DP: cannot read IDR": "调试器未响应",
		"Error: expected id 0x2ba01477 not found":     "SWD DPIDR",
	}
	for text, want := range cases {
		if got := logHint(text); !strings.Contains(got, want) {
			t.Fatalf("logHint(%q) = %q, want contains %q", text, got, want)
		}
	}
	if logHint("Info : Listening on port 6666") != "" {
		t.Fatal("expected empty hint")
	}
}

func TestParseUint(t *testing.T) {
	cases := map[string]uint64{
		"0x08001234": 0x08001234,
		"2004ab70":   0x2004ab70,
		"1234":       1234,
	}
	for in, want := range cases {
		got, err := parseUint(in)
		if err != nil || got != want {
			t.Fatalf("parseUint(%q) = 0x%x, %v; want 0x%x", in, got, err, want)
		}
	}
	if _, err := parseUint("zz"); err == nil {
		t.Fatal("expected error")
	}
}

func TestProbeURLFallbackToRange(t *testing.T) {
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer ln.Close()
	srv := &http.Server{Handler: http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Method == http.MethodHead {
			w.WriteHeader(http.StatusMethodNotAllowed)
			return
		}
		if r.Header.Get("Range") == "" {
			w.WriteHeader(http.StatusBadRequest)
			return
		}
		w.WriteHeader(http.StatusPartialContent)
		w.Write([]byte("P"))
	})}
	go srv.Serve(ln)
	defer srv.Close()

	url := "http://" + ln.Addr().String() + "/a.zip"
	if err := probeURL(url); err != nil {
		t.Fatalf("probeURL: %v", err)
	}

	notFound := ln2(t)
	badSrv := &http.Server{Handler: http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.WriteHeader(http.StatusNotFound)
	})}
	go badSrv.Serve(notFound)
	defer badSrv.Close()
	if err := probeURL("http://" + notFound.Addr().String() + "/nope.zip"); err == nil {
		t.Fatal("expected error for 404")
	}
}

func ln2(t *testing.T) net.Listener {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { l.Close() })
	return l
}

func TestDetectArchive(t *testing.T) {
	dir := t.TempDir()
	cases := map[string][]byte{
		"a.zip":     {'P', 'K', 0x03, 0x04, 0, 0},
		"a.tar.gz":  {0x1f, 0x8b, 8, 0, 0, 0},
		"a.tar.zst": {0x28, 0xb5, 0x2f, 0xfd, 0, 0},
		"a.tar":     {'u', 's', 't', 'a', 'r', 0},
	}
	for name, head := range cases {
		p := filepath.Join(dir, name)
		if err := os.WriteFile(p, head, 0o644); err != nil {
			t.Fatal(err)
		}
		got, err := detectArchive(p)
		if err != nil {
			t.Fatalf("detectArchive(%s): %v", name, err)
		}
		if want := strings.TrimPrefix(name, "a."); got != want {
			t.Fatalf("detectArchive(%s) = %q, want %q", name, got, want)
		}
	}
	bad := filepath.Join(dir, "bad.bin")
	os.WriteFile(bad, []byte("hello world"), 0o644)
	if _, err := detectArchive(bad); err == nil {
		t.Fatal("expected error for unknown format")
	}
}

func TestBinTargetFlattening(t *testing.T) {
	cases := []struct {
		name string
		want string
		ok   bool
	}{
		{"mingw64/bin/openocd.exe", "openocd.exe", true},
		{"mingw64/bin/libcapstone.dll", "libcapstone.dll", true},
		{"mingw64/include/libusb-1.0/libusb.h", "", false},
		{"mingw64/share/openocd/scripts/target/at32f435.cfg", "", false},
		{"bundle/bin/cstool.exe", "", false},
		{"bundle/bin/ftdi_eeprom.exe", "", false},
		{"xpack-openocd/bin/openocd.exe", "openocd.exe", true},
	}
	for _, c := range cases {
		got, ok, err := binTarget(c.name)
		if err != nil {
			t.Fatalf("binTarget(%q): %v", c.name, err)
		}
		if ok != c.ok || got != c.want {
			t.Fatalf("binTarget(%q) = %q,%v; want %q,%v", c.name, got, ok, c.want, c.ok)
		}
	}
}

func TestScriptTarget(t *testing.T) {
	got, ok := scriptTarget("mingw64/share/openocd/scripts/target/cortex_m.cfg")
	if !ok || got != filepath.Join("scripts", "target", "cortex_m.cfg") {
		t.Fatalf("got %q,%v", got, ok)
	}
	if _, ok := scriptTarget("mingw64/bin/openocd.exe"); ok {
		t.Fatal("should not treat binary as script")
	}
}

func TestExtractTarGzFlattens(t *testing.T) {
	var buf bytes.Buffer
	gz := gzip.NewWriter(&buf)
	tw := tar.NewWriter(gz)
	entries := map[string]string{
		"mingw64/bin/openocd.exe":                       "MZ fake exe",
		"mingw64/bin/libcapstone.dll":                   "fake dll",
		"mingw64/include/libusb-1.0/libusb.h":           "header",
		"mingw64/share/openocd/scripts/target/at32.cfg": "adapter driver cmsys-dap\n",
	}
	for name, body := range entries {
		if err := tw.WriteHeader(&tar.Header{Name: name, Mode: 0o644, Size: int64(len(body)), Typeflag: tar.TypeReg}); err != nil {
			t.Fatal(err)
		}
		if _, err := tw.Write([]byte(body)); err != nil {
			t.Fatal(err)
		}
	}
	if err := tw.Close(); err != nil {
		t.Fatal(err)
	}
	if err := gz.Close(); err != nil {
		t.Fatal(err)
	}

	src := filepath.Join(t.TempDir(), "pkg.tar.gz")
	if err := os.WriteFile(src, buf.Bytes(), 0o644); err != nil {
		t.Fatal(err)
	}
	dest := t.TempDir()
	if err := extractTarLike(src, "tar.gz", dest); err != nil {
		t.Fatalf("extractTarLike: %v", err)
	}
	for _, name := range []string{"openocd.exe", "libcapstone.dll"} {
		if _, err := os.Stat(filepath.Join(dest, name)); err != nil {
			t.Fatalf("missing %s: %v", name, err)
		}
	}
	if _, err := os.Stat(filepath.Join(dest, "libusb.h")); err == nil {
		t.Fatal("header should not be extracted")
	}
	if _, err := os.Stat(filepath.Join(dest, "scripts", "target", "at32.cfg")); err != nil {
		t.Fatalf("missing script: %v", err)
	}
}

func TestExtractTarZstFlattens(t *testing.T) {
	zstd, err := findZstd()
	if err != nil {
		t.Skip("本机没有 zstd.exe")
	}

	var tarBuf bytes.Buffer
	tw := tar.NewWriter(&tarBuf)
	entries := map[string]string{
		"mingw64/bin/openocd.exe":                       "MZ fake exe",
		"mingw64/bin/libcapstone.dll":                   "fake dll",
		"mingw64/bin/cstool.exe":                        "should be skipped",
		"mingw64/share/openocd/scripts/target/at32.cfg": "adapter driver cmsis-dap\n",
	}
	for name, body := range entries {
		if err := tw.WriteHeader(&tar.Header{Name: name, Mode: 0o644, Size: int64(len(body)), Typeflag: tar.TypeReg}); err != nil {
			t.Fatal(err)
		}
		if _, err := tw.Write([]byte(body)); err != nil {
			t.Fatal(err)
		}
	}
	if err := tw.Close(); err != nil {
		t.Fatal(err)
	}

	plain := filepath.Join(t.TempDir(), "pkg.tar")
	if err := os.WriteFile(plain, tarBuf.Bytes(), 0o644); err != nil {
		t.Fatal(err)
	}
	zst := plain + ".zst"
	cmd := exec.Command(zstd, "-q", "-f", "-o", zst, plain)
	if out, err := cmd.CombinedOutput(); err != nil {
		t.Fatalf("zstd 压缩失败: %v\n%s", err, out)
	}

	dest := t.TempDir()
	done := make(chan error, 1)
	go func() { done <- extractTarLike(zst, "tar.zst", dest) }()
	select {
	case err := <-done:
		if err != nil {
			t.Fatalf("extractTarLike: %v", err)
		}
	case <-time.After(30 * time.Second):
		t.Fatal("extractTarLike 卡住（zstd 管道死锁）")
	}

	for _, name := range []string{"openocd.exe", "libcapstone.dll"} {
		if _, err := os.Stat(filepath.Join(dest, name)); err != nil {
			t.Fatalf("missing %s: %v", name, err)
		}
	}
	if _, err := os.Stat(filepath.Join(dest, "cstool.exe")); err == nil {
		t.Fatal("cstool.exe 不应被提取")
	}
	if _, err := os.Stat(filepath.Join(dest, "scripts", "target", "at32.cfg")); err != nil {
		t.Fatalf("missing script: %v", err)
	}
}

func TestExtractZipFlattens(t *testing.T) {
	src := filepath.Join(t.TempDir(), "x.zip")
	f, err := os.Create(src)
	if err != nil {
		t.Fatal(err)
	}
	zw := zip.NewWriter(f)
	for name, body := range map[string]string{
		"bin/openocd.exe":      "MZ",
		"bin/libusb-1.0.dll":   "dll",
		"share/doc/readme.txt": "doc",
	} {
		w, err := zw.Create(name)
		if err != nil {
			t.Fatal(err)
		}
		w.Write([]byte(body))
	}
	zw.Close()
	f.Close()

	dest := t.TempDir()
	if err := extractZip(src, dest); err != nil {
		t.Fatalf("extractZip: %v", err)
	}
	for _, name := range []string{"openocd.exe", "libusb-1.0.dll"} {
		if _, err := os.Stat(filepath.Join(dest, name)); err != nil {
			t.Fatalf("missing %s: %v", name, err)
		}
	}
	if _, err := os.Stat(filepath.Join(dest, "readme.txt")); err == nil {
		t.Fatal("doc should not be extracted")
	}
}

func TestKeepBinary(t *testing.T) {
	for _, name := range append([]string{"openocd.exe"}, RequiredDLLs...) {
		if !keepBinary(name) {
			t.Fatalf("keepBinary(%q) = false", name)
		}
	}
	for _, name := range []string{"cstool.exe", "ftdi_eeprom.exe", "libftdi1-config"} {
		if keepBinary(name) {
			t.Fatalf("keepBinary(%q) = true", name)
		}
	}
}

func TestSearchRoot(t *testing.T) {
	root := t.TempDir()
	if err := os.MkdirAll(filepath.Join(root, "mdk_v5"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(root, "mdk_v5", "thermal_camera.uvprojx"), []byte("<Project/>"), 0o644); err != nil {
		t.Fatal(err)
	}
	deep := filepath.Join(root, "tools", "internal", "openocd")
	if err := os.MkdirAll(deep, 0o755); err != nil {
		t.Fatal(err)
	}
	if got := searchRoot(deep); got != root {
		t.Fatalf("searchRoot = %q, want %q", got, root)
	}
	if got := searchRoot(t.TempDir()); got != "" {
		t.Fatalf("searchRoot on unrelated dir = %q, want empty", got)
	}
}

func TestFetchLocalFile(t *testing.T) {
	src := filepath.Join(t.TempDir(), "a.zip")
	if err := os.WriteFile(src, []byte("PK\x03\x04data"), 0o644); err != nil {
		t.Fatal(err)
	}
	dest := filepath.Join(t.TempDir(), "copy.zip")
	var stages []string
	err := fetch(src, dest, func(stage string, done, total int64) {
		stages = append(stages, fmt.Sprintf("%s:%d/%d", stage, done, total))
	})
	if err != nil {
		t.Fatalf("fetch: %v", err)
	}
	got, err := os.ReadFile(dest)
	if err != nil || string(got) != "PK\x03\x04data" {
		t.Fatalf("copied = %q, %v", got, err)
	}
	if len(stages) != 1 || !strings.Contains(stages[0], "复制 a.zip") {
		t.Fatalf("stages = %v", stages)
	}
	if err := fetch(filepath.Join(t.TempDir(), "nope.zip"), dest, nil); err == nil {
		t.Fatal("expected error for missing local file")
	}
}

func TestVerifyRunsRejectsNonOpenOCD(t *testing.T) {
	if err := verifyRuns(os.Args[0]); err == nil {
		t.Fatal("expected error for non-openocd binary")
	}
}

func TestInstallRejectsEmptyDir(t *testing.T) {
	if _, err := Install("", nil); err == nil {
		t.Fatal("expected error for empty destDir")
	}
}

func TestInstallUsesExisting(t *testing.T) {
	dir := t.TempDir()
	fakeExe := filepath.Join(dir, exeName)
	if err := os.WriteFile(fakeExe, []byte("MZ"), 0o755); err != nil {
		t.Fatal(err)
	}
	// 假文件跑不起来，这里替换校验函数来测"已安装即复用"的分支本身
	orig := verifyBinary
	verifyBinary = func(string) error { return nil }
	defer func() { verifyBinary = orig }()

	var stage string
	got, err := Install(dir, func(s string, done, total int64) { stage = s })
	if err != nil {
		t.Fatalf("Install: %v", err)
	}
	if got != fakeExe {
		t.Fatalf("got %q, want %q", got, fakeExe)
	}
	if stage != "已安装" {
		t.Fatalf("stage = %q", stage)
	}
}

// 目录里有 openocd.exe 但跑不起来时，应立刻报错而不是继续联网下载
func TestInstallBrokenExistingFailsFast(t *testing.T) {
	dir := t.TempDir()
	if err := os.WriteFile(filepath.Join(dir, exeName), []byte("MZ"), 0o755); err != nil {
		t.Fatal(err)
	}
	t.Setenv(EnvURL, "")

	start := time.Now()
	_, err := Install(dir, nil)
	if err == nil {
		t.Fatal("期望报错，实际成功")
	}
	if !strings.Contains(err.Error(), "已存在但无法运行") {
		t.Fatalf("错误信息不含预期内容: %v", err)
	}
	if elapsed := time.Since(start); elapsed > 5*time.Second {
		t.Fatalf("失败太慢（%v），说明还在尝试联网", elapsed)
	}
}

func TestCloseIdempotent(t *testing.T) {
	s, _ := newFake(t, func(cmd string) (string, error) { return "", nil })
	if err := s.Close(); err != nil {
		t.Fatalf("Close: %v", err)
	}
	if err := s.Close(); err != nil {
		t.Fatalf("second Close: %v", err)
	}
	if _, err := s.Command("halt"); err == nil {
		t.Fatal("expected error after Close")
	}
}

// TestIntegration 需要真机与 CTHERMAL_OPENOCD 指向的 openocd.exe。
func TestIntegration(t *testing.T) {
	if testing.Short() {
		t.Skip("集成测试在 -short 下跳过")
	}
	exe := strings.TrimSpace(os.Getenv(EnvExe))
	if exe == "" {
		t.Skip("未设置 CTHERMAL_OPENOCD，跳过集成测试")
	}
	if info, err := os.Stat(exe); err != nil || info.IsDir() {
		t.Skipf("CTHERMAL_OPENOCD 指向的文件不存在: %s", exe)
	}

	s, err := Start(Config{ExePath: exe})
	if err != nil {
		t.Fatalf("Start: %v", err)
	}
	defer s.Close()

	info, err := s.Info()
	if err != nil {
		t.Fatalf("Info: %v", err)
	}
	t.Logf("目标: %s DPIDR=0x%x 断点=%d 观察点=%d", info.Name, info.DPIDR, info.Breakpoints, info.Watchpoints)
	if info.DPIDR != 0x2ba01477 {
		t.Fatalf("DPIDR = 0x%x, want 0x2ba01477", info.DPIDR)
	}

	if err := s.Halt(); err != nil {
		t.Fatalf("Halt: %v", err)
	}
	dhcsr, err := s.ReadU32(DHCSR)
	if err != nil {
		t.Fatalf("ReadU32(DHCSR): %v", err)
	}
	t.Logf("DHCSR = 0x%08x", dhcsr)
	if dhcsr&dhcsrSHalt == 0 {
		t.Fatalf("halt 后 DHCSR.S_HALT 未置位: 0x%08x", dhcsr)
	}
	pc, err := s.Register("pc")
	if err != nil {
		t.Fatalf("Register(pc): %v", err)
	}
	t.Logf("PC = 0x%08x", pc)
	mem, err := s.ReadMem(0, 32)
	if err != nil {
		t.Fatalf("ReadMem: %v", err)
	}
	t.Logf("0x00000000 = % x", mem)
	if err := s.Resume(); err != nil {
		t.Fatalf("Resume: %v", err)
	}
}
