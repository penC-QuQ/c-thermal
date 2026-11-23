package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"strings"
	"time"

	"cthermal-tools/internal/openocd"
	"cthermal-tools/internal/symbols"
)

// serveRequest 是 serve 模式下从 stdin 读入的一条指令（JSON 行）
type serveRequest struct {
	Cmd     string `json:"cmd"`
	Target  string `json:"target,omitempty"`
	Task    string `json:"task,omitempty"`
	Addr    string `json:"addr,omitempty"`
	RW      string `json:"rw,omitempty"`
	Size    int    `json:"size,omitempty"`
	Timeout int    `json:"timeout_ms,omitempty"`
	N       int    `json:"n,omitempty"`
	Depth   int    `json:"depth,omitempty"`
	Live    bool   `json:"live,omitempty"`
}

// serveResponse 是一条应答
type serveResponse struct {
	OK    bool     `json:"ok"`
	Cmd   string   `json:"cmd"`
	Error string   `json:"error,omitempty"`
	Lines []string `json:"lines,omitempty"`
	Data  any      `json:"data,omitempty"`
}

// swdServe 常驻会话：断点和观察点在这里才真正能跨命令保留
func swdServe(args []string, out, errOut io.Writer) int {
	opts := swdOptions{}
	cmd := &command{
		name:  "swd serve",
		brief: "常驻调试会话（JSON 行协议），断点/观察点在会话内保持有效",
		flags: swdFlagDefs(&opts),
	}
	var haltOnStart bool
	cmd.flags = append(cmd.flags,
		&flagDef{name: "halt", help: "会话建立后立即暂停内核", set: func(string) error { haltOnStart = true; return nil }},
	)
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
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

	s, err := openSWD(opts, out, errOut)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}
	defer s.Close()

	if haltOnStart {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
	}

	// 握手：告诉调用方会话已就绪（stdout 只输出 JSON 行）
	enc := json.NewEncoder(out)
	enc.Encode(serveResponse{OK: true, Cmd: "ready", Lines: []string{"会话已就绪，可用命令见 docs"}})

	in := bufio.NewScanner(os.Stdin)
	in.Buffer(make([]byte, 0, 64<<10), 1<<20)
	for in.Scan() {
		line := strings.TrimSpace(in.Text())
		if line == "" {
			continue
		}
		var req serveRequest
		if err := json.Unmarshal([]byte(line), &req); err != nil {
			enc.Encode(serveResponse{OK: false, Error: "无效的 JSON: " + err.Error()})
			continue
		}
		resp := handleServeCmd(s, db, req)
		enc.Encode(resp)
		if req.Cmd == "quit" || req.Cmd == "exit" {
			return 0
		}
	}
	if err := in.Err(); err != nil {
		fmt.Fprintf(errOut, "[错误] 读取指令失败: %v\n", err)
		return 1
	}
	return 0
}

func handleServeCmd(s *openocd.Server, db *symbols.DB, req serveRequest) serveResponse {
	resp := serveResponse{Cmd: req.Cmd}

	fail := func(format string, a ...any) serveResponse {
		resp.OK = false
		resp.Error = fmt.Sprintf(format, a...)
		return resp
	}

	switch req.Cmd {
	case "quit", "exit":
		resp.OK = true
		return resp

	case "halt":
		if err := s.Halt(); err != nil {
			return fail("%v", err)
		}
		resp.OK = true

	case "resume":
		if err := s.Resume(); err != nil {
			return fail("%v", err)
		}
		resp.OK = true

	case "reset":
		if err := s.Reset(); err != nil {
			return fail("%v", err)
		}
		resp.OK = true

	case "regs":
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				return fail("%v", err)
			}
		}
		for _, name := range []string{"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
			"r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc", "xpsr"} {
			v, err := s.Register(name)
			if err != nil {
				continue
			}
			resp.Lines = append(resp.Lines, fmt.Sprintf("%-5s = 0x%08X", strings.ToUpper(name), v))
		}
		resp.OK = true

	case "pc":
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				return fail("%v", err)
			}
		}
		pc, err := s.Register("pc")
		if err != nil {
			return fail("%v", err)
		}
		name, off := db.Symbolize(pc)
		file, line := db.FileLine(pc)
		resp.Lines = []string{fmt.Sprintf("PC=0x%08X %s+0x%X %s:%d", pc, name, off, file, line)}
		resp.OK = true

	case "mem":
		addr, typ, _, err := resolveTarget(db, req.Target)
		if err != nil {
			return fail("%v", err)
		}
		if !req.Live {
			if halted, _ := s.IsHalted(); !halted {
				if err := s.Halt(); err != nil {
					return fail("%v", err)
				}
			}
		}
		depth := req.Depth
		if depth <= 0 {
			depth = 2
		}
		fields, err := db.Dump(&swdReader{s: s}, addr, typ, depth)
		if err != nil {
			return fail("%v", err)
		}
		for _, f := range fields {
			resp.Lines = append(resp.Lines, fmt.Sprintf("%s%s = %s", strings.Repeat("  ", f.Depth+1), f.Name, f.Text))
		}
		resp.Data = fields
		resp.OK = true

	case "tasks":
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				return fail("%v", err)
			}
		}
		tasks, cur, err := enumerateTasks(s, db)
		if err != nil {
			return fail("%v", err)
		}
		type taskOut struct {
			Name  string `json:"name"`
			TCB   uint32 `json:"tcb"`
			Prio  uint32 `json:"prio"`
			Stack uint32 `json:"stack"`
			List  string `json:"list"`
			Cur   bool   `json:"current"`
		}
		var list []taskOut
		for _, t := range tasks {
			list = append(list, taskOut{t.Name, t.Addr, t.Prio, t.Stack, t.List, t.Addr == cur})
			resp.Lines = append(resp.Lines, fmt.Sprintf("%-16s 0x%08X prio=%d stack=0x%08X %s", t.Name, t.Addr, t.Prio, t.Stack, t.List))
		}
		resp.Data = list
		resp.OK = true

	case "bt":
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				return fail("%v", err)
			}
		}
		var sp uint64
		if req.Task == "" {
			v, err := s.Register("sp")
			if err != nil {
				return fail("%v", err)
			}
			sp = v
		} else {
			tasks, _, err := enumerateTasks(s, db)
			if err != nil {
				return fail("%v", err)
			}
			var found *taskInfo
			for i := range tasks {
				if tasks[i].Name == req.Task {
					found = &tasks[i]
					break
				}
			}
			if found == nil {
				return fail("找不到任务 %q", req.Task)
			}
			sp = uint64(found.TopOfStack) + 32
		}
		frames, err := backtraceTask(s, db, sp, 16)
		if err != nil {
			return fail("%v", err)
		}
		for i, f := range frames {
			conf := "可能"
			if f.Exact {
				conf = "精确"
			}
			resp.Lines = append(resp.Lines, fmt.Sprintf("#%-2d 0x%08X %s+0x%X %s:%d [%s]", i, f.Addr, f.Symbol, f.Offset, f.File, f.Line, conf))
		}
		resp.Data = frames
		resp.OK = true

	case "bp":
		// bp 带 addr/target + action
		action := req.RW // 复用 RW 字段传 action: add/del
		if action == "" {
			list, err := s.ListBreakpoints()
			if err != nil {
				return fail("%v", err)
			}
			for _, a := range list {
				name, off := db.Symbolize(a)
				resp.Lines = append(resp.Lines, fmt.Sprintf("0x%08X %s+0x%X", a, name, off))
			}
			resp.Data = list
			resp.OK = true
			return resp
		}
		addr, _, _, err := resolveTarget(db, req.Target)
		if err != nil {
			return fail("%v", err)
		}
		if action == "add" {
			err = s.SetBreakpoint(addr)
		} else {
			err = s.ClearBreakpoint(addr)
		}
		if err != nil {
			return fail("%v", err)
		}
		resp.Lines = []string{fmt.Sprintf("0x%08X", addr)}
		resp.OK = true

	case "watch":
		action := req.RW
		if action == "" || action == "w" || action == "r" || action == "a" {
			// 无 action 时按 list 处理；带 r/w/a 时是 add 的访问类型
			if req.Target == "" && req.Addr == "" {
				list, err := s.ListWatchpoints()
				if err != nil {
					return fail("%v", err)
				}
				for _, w := range list {
					name, off := db.Symbolize(w.Addr)
					resp.Lines = append(resp.Lines, fmt.Sprintf("0x%08X %s+0x%X len=%d rw=%d", w.Addr, name, off, w.Len, w.RW))
				}
				resp.Data = list
				resp.OK = true
				return resp
			}
			action = "add"
		}
		addr, _, _, err := resolveTarget(db, req.Target)
		if err != nil {
			return fail("%v", err)
		}
		switch action {
		case "add":
			size := req.Size
			if size <= 0 {
				size = 4
			}
			rw := req.RW
			if rw == "add" || rw == "" {
				rw = "w"
			}
			if err := s.SetWatchpoint(addr, size, rw); err != nil {
				return fail("%v", err)
			}
		case "del":
			if err := s.ClearWatchpoint(addr); err != nil {
				return fail("%v", err)
			}
		}
		resp.Lines = []string{fmt.Sprintf("0x%08X", addr)}
		resp.OK = true

	case "wait":
		timeout := req.Timeout
		if timeout <= 0 {
			timeout = 30000
		}
		// wait_halt 可能因为任意一次内核停止而返回（并不一定是断点），
		// 所以只在设了代码断点时才核对 PC；观察点命中位置无法预知，任何停止都算命中。
		bps, _ := s.ListBreakpoints()
		bpSet := map[uint64]bool{}
		for _, a := range bps {
			bpSet[a] = true
			bpSet[a&^1] = true
		}
		deadline := time.Now().Add(time.Duration(timeout) * time.Millisecond)
		for {
			remain := time.Until(deadline)
			if remain <= 0 {
				return fail("超时未命中")
			}
			if err := s.Resume(); err != nil {
				return fail("%v", err)
			}
			if err := s.WaitHalt(remain); err != nil {
				return fail("超时未命中: %v", err)
			}
			pc, err := s.Register("pc")
			if err != nil {
				return fail("%v", err)
			}
			// 没有代码断点时（例如只设了观察点），任何停止都算命中
			if len(bpSet) == 0 || bpSet[pc] {
				name, off := db.Symbolize(pc)
				file, line := db.FileLine(pc)
				msg := fmt.Sprintf("命中 PC=0x%08X", pc)
				if name != "" {
					msg += fmt.Sprintf(" %s+0x%X", name, off)
				}
				if file != "" {
					msg += fmt.Sprintf(" %s:%d", file, line)
				}
				resp.Lines = []string{msg}
				resp.OK = true
				return resp
			}
			// PC 不在断点上，说明是别的原因停止，继续等
			time.Sleep(10 * time.Millisecond)
		}

	case "step":
		n := req.N
		if n <= 0 {
			n = 1
		}
		for i := 0; i < n; i++ {
			if _, err := s.Command("step"); err != nil {
				return fail("第 %d 步失败: %v", i+1, err)
			}
		}
		pc, _ := s.Register("pc")
		name, off := db.Symbolize(pc)
		resp.Lines = []string{fmt.Sprintf("PC=0x%08X %s+0x%X", pc, name, off)}
		resp.OK = true

	case "scb":
		if halted, _ := s.IsHalted(); !halted {
			if err := s.Halt(); err != nil {
				return fail("%v", err)
			}
		}
		cfsr, _ := s.ReadU32(0xE000ED28)
		hfsr, _ := s.ReadU32(0xE000ED2C)
		mmfar, _ := s.ReadU32(0xE000ED34)
		bfar, _ := s.ReadU32(0xE000ED38)
		resp.Lines = append(resp.Lines,
			fmt.Sprintf("CFSR=0x%08X HFSR=0x%08X", cfsr, hfsr))
		if cfsr&(1<<7) != 0 {
			resp.Lines = append(resp.Lines, fmt.Sprintf("MMFAR=0x%08X", mmfar))
		}
		if cfsr&(1<<15) != 0 {
			resp.Lines = append(resp.Lines, fmt.Sprintf("BFAR=0x%08X", bfar))
		}
		for _, d := range decodeFault(cfsr, hfsr) {
			resp.Lines = append(resp.Lines, " - "+d)
		}
		resp.OK = true

	default:
		return fail("未知命令 %q", req.Cmd)
	}
	return resp
}
