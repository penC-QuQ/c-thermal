package main

import (
	"encoding/binary"
	"fmt"
	"io"

	"cthermal-tools/internal/openocd"
	"cthermal-tools/internal/symbols"
)

// tcbLayout 是 FreeRTOS TCB_t 的字段偏移，全部从 DWARF 现场解析，不硬编码
type tcbLayout struct {
	size       uint64
	topOfStack uint64
	stateItem  uint64
	priority   uint64
	stack      uint64
	taskName   uint64
}

type listLayout struct {
	size    uint64
	count   uint64
	listEnd uint64
}

type itemLayout struct {
	next uint64
}

type taskInfo struct {
	Addr       uint32
	Name       string
	Prio       uint32
	Stack      uint32
	List       string
	TopOfStack uint32
}

// loadRTLayout 从符号表里读出 FreeRTOS 的关键结构布局
func loadRTLayout(db *symbols.DB) (*tcbLayout, *listLayout, *itemLayout, error) {
	tcbType, err := db.LookupType("TCB_t")
	if err != nil {
		return nil, nil, nil, fmt.Errorf("符号表缺少 TCB_t，可能不是 FreeRTOS 固件: %w", err)
	}
	listType, err := db.LookupType("List_t")
	if err != nil {
		return nil, nil, nil, fmt.Errorf("符号表缺少 List_t: %w", err)
	}
	itemType, err := db.LookupType("ListItem_t")
	if err != nil {
		return nil, nil, nil, fmt.Errorf("符号表缺少 ListItem_t: %w", err)
	}

	st, ok := underlyingStruct(tcbType)
	if !ok {
		return nil, nil, nil, fmt.Errorf("TCB_t 不是结构体")
	}
	lt := &tcbLayout{size: uint64(st.ByteSize)}
	for _, f := range st.Field {
		switch f.Name {
		case "pxTopOfStack":
			lt.topOfStack = uint64(f.ByteOffset)
		case "xStateListItem":
			lt.stateItem = uint64(f.ByteOffset)
		case "uxPriority":
			lt.priority = uint64(f.ByteOffset)
		case "pxStack":
			lt.stack = uint64(f.ByteOffset)
		case "pcTaskName":
			lt.taskName = uint64(f.ByteOffset)
		}
	}

	ls, ok := underlyingStruct(listType)
	if !ok {
		return nil, nil, nil, fmt.Errorf("List_t 不是结构体")
	}
	ll := &listLayout{size: uint64(ls.ByteSize)}
	for _, f := range ls.Field {
		switch f.Name {
		case "uxNumberOfItems":
			ll.count = uint64(f.ByteOffset)
		case "xListEnd":
			ll.listEnd = uint64(f.ByteOffset)
		}
	}

	is, ok := underlyingStruct(itemType)
	if !ok {
		return nil, nil, nil, fmt.Errorf("ListItem_t 不是结构体")
	}
	il := &itemLayout{}
	for _, f := range is.Field {
		if f.Name == "pxNext" {
			il.next = uint64(f.ByteOffset)
		}
	}

	// 关键自检：这三个偏移必须存在，否则说明结构假设错了
	if lt.taskName == 0 && lt.stateItem == 0 {
		return nil, nil, nil, fmt.Errorf("TCB_t 字段解析异常（未找到 pcTaskName/xStateListItem）")
	}
	return lt, ll, il, nil
}

// enumerateTasks 遍历所有 FreeRTOS 链表，返回去重后的任务列表
func enumerateTasks(s *openocd.Server, db *symbols.DB) ([]taskInfo, uint32, error) {
	lt, ll, il, err := loadRTLayout(db)
	if err != nil {
		return nil, 0, err
	}

	curSym, err := db.Lookup("pxCurrentTCB")
	if err != nil {
		return nil, 0, fmt.Errorf("找不到 pxCurrentTCB: %w", err)
	}
	cur, err := s.ReadU32(curSym.Addr)
	if err != nil {
		return nil, 0, fmt.Errorf("读取 pxCurrentTCB 失败: %w", err)
	}

	seen := map[uint32]bool{}
	var tasks []taskInfo

	// 收集要遍历的链表：就绪链表数组 + 延迟链表 + 溢出延迟链表
	type listRef struct {
		addr  uint64
		label string
	}
	var refs []listRef

	if sym, err := db.Lookup("pxReadyTasksLists"); err == nil {
		// configMAX_PRIORITIES = 5，但用 uxTopReadyPriority 上界更稳；这里按 5 走，
		// 越界的链表 uxNumberOfItems 会是 0 或垃圾值，会被下面的合法性检查滤掉
		for prio := 0; prio < 5; prio++ {
			refs = append(refs, listRef{sym.Addr + uint64(prio)*ll.size, fmt.Sprintf("ready%d", prio)})
		}
	}
	for _, name := range []string{"pxDelayedTaskList", "pxOverflowDelayedTaskList", "pxSuspendedTaskList"} {
		sym, err := db.Lookup(name)
		if err != nil {
			continue
		}
		// 这些是 List_t*，先解引用
		ptr, err := s.ReadU32(sym.Addr)
		if err != nil || ptr == 0 {
			continue
		}
		refs = append(refs, listRef{uint64(ptr), name})
	}

	for _, ref := range refs {
		countBuf, err := s.ReadMem(ref.addr+ll.count, 4)
		if err != nil {
			continue
		}
		count := binary.LittleEndian.Uint32(countBuf)
		// 链表元素数量不可能是天文数字，超出说明这不是有效链表
		if count == 0 || count > 64 {
			continue
		}

		// 从 xListEnd.pxNext 开始走
		endAddr := uint32(ref.addr + ll.listEnd)
		headBuf, err := s.ReadMem(uint64(endAddr)+il.next, 4)
		if err != nil {
			continue
		}
		next := binary.LittleEndian.Uint32(headBuf)

		for step := uint32(0); step <= count+2; step++ {
			if next == 0 || next == endAddr {
				break
			}
			tcbAddr := next - uint32(lt.stateItem)
			if tcbAddr != 0 && !seen[tcbAddr] {
				seen[tcbAddr] = true
				if info, err := readTask(s, uint64(tcbAddr), lt, ref.label); err == nil {
					tasks = append(tasks, info)
				}
			}
			nb, err := s.ReadMem(uint64(next)+il.next, 4)
			if err != nil {
				break
			}
			prev := next
			next = binary.LittleEndian.Uint32(nb)
			if next == prev {
				break
			}
		}
	}

	return tasks, cur, nil
}

func readTask(s *openocd.Server, addr uint64, lt *tcbLayout, label string) (taskInfo, error) {
	need := lt.taskName + 16
	if need > lt.size {
		need = lt.size
	}
	buf, err := s.ReadMem(addr, int(need))
	if err != nil {
		return taskInfo{}, err
	}

	t := taskInfo{Addr: uint32(addr), List: label}
	if lt.topOfStack+4 <= uint64(len(buf)) {
		t.TopOfStack = binary.LittleEndian.Uint32(buf[lt.topOfStack:])
	}
	if lt.priority+4 <= uint64(len(buf)) {
		t.Prio = binary.LittleEndian.Uint32(buf[lt.priority:])
	}
	if lt.stack+4 <= uint64(len(buf)) {
		t.Stack = binary.LittleEndian.Uint32(buf[lt.stack:])
	}
	if lt.taskName+16 <= uint64(len(buf)) {
		name := buf[lt.taskName : lt.taskName+16]
		if i := indexZero(name); i >= 0 {
			name = name[:i]
		}
		t.Name = string(name)
	}
	return t, nil
}

func indexZero(b []byte) int {
	for i, c := range b {
		if c == 0 {
			return i
		}
	}
	return -1
}

func swdTasksImpl(opts swdOptions, out, errOut io.Writer) int {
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

	wasHalted, _ := s.IsHalted()
	if !wasHalted {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
		defer s.Resume()
	}

	if err := s.EnsureApp(); err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}

	tasks, cur, err := enumerateTasks(s, db)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}

	fmt.Fprintf(out, "=== FreeRTOS 任务（%d 个，当前 TCB=0x%08X）===\n", len(tasks), cur)
	fmt.Fprintf(out, "%-16s %-11s %-5s %-11s %s\n", "NAME", "TCB", "PRIO", "STACK", "状态")

	// 当前任务排最前，其余按优先级降序
	for i := range tasks {
		if tasks[i].Addr == cur {
			tasks[i], tasks[0] = tasks[0], tasks[i]
			break
		}
	}
	for _, t := range tasks {
		mark := " "
		if t.Addr == cur {
			mark = "*"
		}
		fmt.Fprintf(out, "%s%-15s 0x%08X  %-4d 0x%08X  %s\n", mark, t.Name, t.Addr, t.Prio, t.Stack, t.List)
	}
	fmt.Fprintln(out, "\n  * = 当前运行的任务")
	return 0
}

// frame 是回溯出的一帧。Exact=true 表示来自硬件栈帧，可信；否则是栈扫描的猜测
type frame struct {
	Addr   uint64
	Symbol string
	Offset uint64
	File   string
	Line   int
	Exact  bool
}

// ctxFrame 从 FreeRTOS 保存的硬件栈帧里取出精确的 PC 和 LR。
// 布局：pxTopOfStack+0..31 是软件保存的 r4-r11，+32 起是硬件压栈的
// r0,r1,r2,r3,r12,lr,pc,xpsr（Cortex-M 异常入栈顺序）。
func ctxFrame(s *openocd.Server, topOfStack uint64) (pc, lr uint64, err error) {
	const hwFrame = 32
	buf, err := s.ReadMem(topOfStack+hwFrame+20, 8)
	if err != nil {
		return 0, 0, err
	}
	lr = uint64(binary.LittleEndian.Uint32(buf[0:]))
	pc = uint64(binary.LittleEndian.Uint32(buf[4:]))
	return pc, lr, nil
}

// backtraceTask 回溯任务栈：先用硬件栈帧给出精确帧，再用栈扫描补充启发式帧
func backtraceTask(s *openocd.Server, db *symbols.DB, sp uint64, limit int) ([]frame, error) {
	var frames []frame
	seen := map[uint64]bool{}

	add := func(v uint64, exact bool) {
		if v == 0 {
			return
		}
		addr := v &^ 1
		if !db.IsFuncAddr(addr) {
			return
		}
		key := v &^ 1
		if seen[key] {
			return
		}
		seen[key] = true
		name, off := db.Symbolize(addr)
		file, line := db.FileLine(addr)
		frames = append(frames, frame{
			Addr: v, Symbol: name, Offset: off, File: file, Line: line, Exact: exact,
		})
	}

	// 精确帧：直接从保存的硬件栈帧取
	if pc, lr, err := ctxFrame(s, sp-32); err == nil {
		add(pc, true)
		add(lr, true)
	}

	// 启发式帧：扫 SP 以上的栈，找像返回地址的字
	const scanBytes = 512
	if sp >= scanBytes {
		if buf, err := s.ReadMem(sp, scanBytes); err == nil {
			for i := 0; i+4 <= len(buf) && len(frames) < limit; i += 4 {
				// 栈上偶发的代码地址也算候选，供人工判断
				add(uint64(binary.LittleEndian.Uint32(buf[i:])), false)
			}
		}
	}
	if len(frames) > limit {
		frames = frames[:limit]
	}
	return frames, nil
}

func swdBacktraceImpl(opts swdOptions, taskName string, out, errOut io.Writer) int {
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

	wasHalted, _ := s.IsHalted()
	if !wasHalted {
		if err := s.Halt(); err != nil {
			fmt.Fprintf(errOut, "[错误] 暂停内核失败: %v\n", err)
			return 1
		}
		defer s.Resume()
	}

	_, _, _, err = loadRTLayout(db)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 1
	}

	var sp uint64
	var title string

	if taskName == "" {
		// 当前任务：用真实寄存器，最准
		sp, err = s.Register("sp")
		if err != nil {
			fmt.Fprintf(errOut, "[错误] 读取 SP 失败: %v\n", err)
			return 1
		}
		pc, _ := s.Register("pc")
		title = fmt.Sprintf("当前任务（PC=0x%08X SP=0x%08X）", pc, sp)
	} else {
		// 指定任务：从它保存的栈顶还原 SP
		if err := s.EnsureApp(); err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 1
		}

		tasks, cur, err := enumerateTasks(s, db)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 1
		}
		var found *taskInfo
		for i := range tasks {
			if tasks[i].Name == taskName {
				found = &tasks[i]
				break
			}
		}
		if found == nil {
			fmt.Fprintf(errOut, "[错误] 找不到任务 %q，可用: ", taskName)
			for _, t := range tasks {
				fmt.Fprintf(errOut, "%s ", t.Name)
			}
			fmt.Fprintln(errOut)
			return 1
		}
		// pxTopOfStack 指向保存的 r4-r11 起点，硬件栈帧在其上方 32 字节
		sp = uint64(found.TopOfStack) + 32
		title = fmt.Sprintf("任务 %s（TCB=0x%08X，保存的 SP=0x%08X）", found.Name, found.Addr, sp)
		_ = cur
	}

	frames, err := backtraceTask(s, db, sp, 16)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 栈回溯失败: %v\n", err)
		return 1
	}

	fmt.Fprintf(out, "=== 栈回溯：%s ===\n", title)
	if len(frames) == 0 {
		fmt.Fprintln(out, "  栈中没有找到可识别的返回地址")
		return 0
	}
	for i, f := range frames {
		confidence := "  [可能]"
		if f.Exact {
			confidence = "  [精确]"
		}
		loc := ""
		if f.File != "" {
			loc = fmt.Sprintf("  %s:%d", f.File, f.Line)
		}
		fmt.Fprintf(out, "  #%-2d 0x%08X  %s+0x%X%s%s\n", i, f.Addr, f.Symbol, f.Offset, loc, confidence)
	}
	fmt.Fprintln(out, "\n  [精确] = 来自 FreeRTOS 保存的硬件栈帧")
	fmt.Fprintln(out, "  [可能] = 栈扫描得到，需人工确认")
	return 0
}
