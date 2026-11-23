// Package symbols 解析 Keil MDK 产出的 .axf（ARM ELF + DWARF），提供符号地址、类型布局与行号查询。
package symbols

import (
	"debug/dwarf"
	"debug/elf"
	"encoding/binary"
	"errors"
	"fmt"
	"sort"
	"strconv"
	"strings"
)

// DB 是解析好的符号数据库
type DB struct {
	d        *dwarf.Data
	order    binary.ByteOrder
	addrSize int
	addrBase []byte
	syms     map[string]*Symbol
	names    []string
	funcs    []funcRange
	vars     []*Symbol
	funcHi   []uint64
	varEnd   []uint64
	lines    []lineRow
	code     []interval
	types    map[string]dwarf.Offset
	named    map[string]dwarf.Offset
	interned map[string]string
}

// Symbol 是一个全局变量或函数
type Symbol struct {
	Name   string
	Addr   uint64
	Size   int64
	Type   dwarf.Type
	IsFunc bool
	HighPC uint64
}

type funcRange struct {
	lo   uint64
	hi   uint64
	name string
}

type interval struct {
	start uint64
	end   uint64
}

type lineRow struct {
	start uint64
	end   uint64
	file  string
	line  int
}

// Open 加载 .axf 文件并建立符号、类型与行号索引
func Open(path string) (*DB, error) {
	f, err := elf.Open(path)
	if err != nil {
		return nil, fmt.Errorf("打开 %s 失败: %w", path, err)
	}
	defer f.Close()

	d, err := f.DWARF()
	if err != nil {
		return nil, fmt.Errorf("读取 %s 的 DWARF 失败: %w", path, err)
	}

	db := &DB{
		d:        d,
		order:    f.ByteOrder,
		addrSize: d.Reader().AddressSize(),
		syms:     make(map[string]*Symbol),
		types:    make(map[string]dwarf.Offset),
		named:    make(map[string]dwarf.Offset),
		interned: make(map[string]string),
	}
	if sec := f.Section(".debug_addr"); sec != nil {
		if b, err := sec.Data(); err == nil {
			db.addrBase = b
		}
	}

	var sections []interval
	for _, sec := range f.Sections {
		if sec.Flags&elf.SHF_EXECINSTR == 0 || sec.Size == 0 || sec.Addr == 0 {
			continue
		}
		sections = append(sections, interval{sec.Addr, sec.Addr + sec.Size})
	}

	var allFuncs, allVars []*Symbol
	cand := make(map[string][]*Symbol)
	r := d.Reader()
	var cu *dwarf.Entry
	for {
		e, err := r.Next()
		if err != nil {
			return nil, fmt.Errorf("解析 DWARF 条目失败: %w", err)
		}
		if e == nil {
			break
		}
		switch e.Tag {
		case dwarf.TagCompileUnit:
			cu = e
			db.readLineTable(e)
		case dwarf.TagTypedef:
			name, _ := e.Val(dwarf.AttrName).(string)
			if name != "" {
				if _, ok := db.types[name]; !ok {
					db.types[name] = e.Offset
				}
			}
		case dwarf.TagStructType, dwarf.TagUnionType, dwarf.TagEnumerationType:
			name, _ := e.Val(dwarf.AttrName).(string)
			if name != "" {
				if _, ok := db.named[name]; !ok {
					db.named[name] = e.Offset
				}
			}
		case dwarf.TagSubprogram:
			if sym := db.readFunc(e); sym != nil {
				cand[sym.Name] = append(cand[sym.Name], sym)
				allFuncs = append(allFuncs, sym)
			}
		case dwarf.TagVariable:
			if sym := db.readVar(e, cu); sym != nil {
				cand[sym.Name] = append(cand[sym.Name], sym)
				allVars = append(allVars, sym)
			}
		}
	}

	for name, list := range cand {
		db.syms[name] = pickSymbol(list)
		db.names = append(db.names, name)
	}
	sort.Strings(db.names)
	db.buildIndexes(sections, allFuncs, allVars)
	return db, nil
}

func pickSymbol(list []*Symbol) *Symbol {
	best := list[0]
	for _, s := range list[1:] {
		if s.Size > best.Size || (s.Size == best.Size && s.Addr < best.Addr) {
			best = s
		}
	}
	return best
}

func (db *DB) readFunc(e *dwarf.Entry) *Symbol {
	name, _ := e.Val(dwarf.AttrName).(string)
	if name == "" {
		return nil
	}
	lo, ok := asUint64(e.Val(dwarf.AttrLowpc))
	if !ok || lo == 0 {
		return nil
	}
	sym := &Symbol{Name: name, Addr: lo, IsFunc: true}
	if hi, ok := asHighPC(e.Val(dwarf.AttrHighpc), lo); ok && hi > lo {
		sym.HighPC = hi
		sym.Size = int64(hi - lo)
	}
	return sym
}

func (db *DB) readVar(e *dwarf.Entry, cu *dwarf.Entry) *Symbol {
	name, _ := e.Val(dwarf.AttrName).(string)
	if name == "" {
		return nil
	}
	addr, ok := db.locationAddr(e, cu)
	if !ok || addr == 0 {
		return nil
	}
	sym := &Symbol{Name: name, Addr: addr}
	if off, ok := e.Val(dwarf.AttrType).(dwarf.Offset); ok {
		if t, err := db.d.Type(off); err == nil && t != nil {
			sym.Type = t
			if size := t.Size(); size > 0 {
				sym.Size = size
			}
		}
	}
	return sym
}

func (db *DB) locationAddr(e *dwarf.Entry, cu *dwarf.Entry) (uint64, bool) {
	b, ok := e.Val(dwarf.AttrLocation).([]byte)
	if !ok || len(b) < 1 {
		return 0, false
	}
	switch b[0] {
	case 0x03:
		if len(b) != db.addrSize+1 {
			// 只有纯粹的 DW_OP_addr 才是可直接取址的全局变量
			return 0, false
		}
		if db.addrSize == 4 {
			return uint64(db.order.Uint32(b[1:5])), true
		}
		return db.order.Uint64(b[1:9]), true
	case 0xa1:
		idx, ok := readULEB(b[1:])
		if !ok || cu == nil {
			return 0, false
		}
		return db.addrIndex(cu, idx)
	}
	return 0, false
}

func (db *DB) addrIndex(cu *dwarf.Entry, idx uint64) (uint64, bool) {
	base, ok := asUint64(cu.Val(dwarf.AttrAddrBase))
	if !ok || len(db.addrBase) == 0 {
		return 0, false
	}
	size := uint64(db.addrSize)
	off := base + idx*size
	if off > uint64(len(db.addrBase)) || size > uint64(len(db.addrBase))-off {
		return 0, false
	}
	if size == 4 {
		return uint64(db.order.Uint32(db.addrBase[off : off+4])), true
	}
	return db.order.Uint64(db.addrBase[off : off+8]), true
}

func (db *DB) readLineTable(cu *dwarf.Entry) {
	lr, err := db.d.LineReader(cu)
	if err != nil || lr == nil {
		return
	}
	var seq []lineRow
	flush := func(end uint64) {
		for i := range seq {
			seq[i].end = end
			if i+1 < len(seq) {
				seq[i].end = seq[i+1].start
			}
			if seq[i].file != "" && seq[i].end > seq[i].start {
				db.lines = append(db.lines, seq[i])
			}
		}
		seq = seq[:0]
	}
	for {
		var le dwarf.LineEntry
		if err := lr.Next(&le); err != nil {
			flush(0)
			return
		}
		if le.EndSequence {
			flush(le.Address)
			continue
		}
		row := lineRow{start: le.Address}
		if le.File != nil && le.Line > 0 {
			row.file = db.intern(le.File.Name)
			row.line = le.Line
		}
		seq = append(seq, row)
	}
}

func (db *DB) intern(s string) string {
	if v, ok := db.interned[s]; ok {
		return v
	}
	db.interned[s] = s
	return s
}

func (db *DB) buildIndexes(sections []interval, funcs []*Symbol, vars []*Symbol) {
	for _, s := range funcs {
		if s.HighPC <= s.Addr {
			continue
		}
		db.funcs = append(db.funcs, funcRange{s.Addr, s.HighPC, s.Name})
	}
	sort.Slice(db.funcs, func(i, j int) bool {
		if db.funcs[i].lo != db.funcs[j].lo {
			return db.funcs[i].lo < db.funcs[j].lo
		}
		return db.funcs[i].hi < db.funcs[j].hi
	})
	uniq := db.funcs[:0]
	for _, f := range db.funcs {
		if n := len(uniq); n > 0 && uniq[n-1].lo == f.lo && uniq[n-1].hi == f.hi {
			continue
		}
		uniq = append(uniq, f)
	}
	db.funcs = uniq
	db.funcHi = make([]uint64, len(db.funcs))
	var hiMax uint64
	for i, f := range db.funcs {
		if f.hi > hiMax {
			hiMax = f.hi
		}
		db.funcHi[i] = hiMax
	}

	for _, s := range vars {
		if s.Size <= 0 {
			continue
		}
		db.vars = append(db.vars, s)
	}
	sort.Slice(db.vars, func(i, j int) bool {
		if db.vars[i].Addr != db.vars[j].Addr {
			return db.vars[i].Addr < db.vars[j].Addr
		}
		if db.vars[i].Size != db.vars[j].Size {
			return db.vars[i].Size < db.vars[j].Size
		}
		return db.vars[i].Name < db.vars[j].Name
	})
	db.varEnd = make([]uint64, len(db.vars))
	var endMax uint64
	for i, v := range db.vars {
		if end := v.Addr + uint64(v.Size); end > endMax {
			endMax = end
		}
		db.varEnd[i] = endMax
	}

	sort.SliceStable(db.lines, func(i, j int) bool {
		if db.lines[i].start != db.lines[j].start {
			return db.lines[i].start < db.lines[j].start
		}
		return db.lines[i].end > db.lines[j].end
	})

	iv := append([]interval{}, sections...)
	for _, f := range db.funcs {
		iv = append(iv, interval{f.lo, f.hi})
	}
	sort.Slice(iv, func(i, j int) bool {
		if iv[i].start != iv[j].start {
			return iv[i].start < iv[j].start
		}
		return iv[i].end < iv[j].end
	})
	for _, x := range iv {
		if x.end <= x.start {
			continue
		}
		if n := len(db.code); n > 0 && x.start <= db.code[n-1].end {
			if x.end > db.code[n-1].end {
				db.code[n-1].end = x.end
			}
			continue
		}
		db.code = append(db.code, x)
	}
}

// Lookup 按名字查全局变量或函数（精确匹配）
func (db *DB) Lookup(name string) (*Symbol, error) {
	if s, ok := db.syms[name]; ok {
		return s, nil
	}
	return nil, fmt.Errorf("找不到符号 %q", name)
}

// LookupType 按名字查类型（typedef 优先，其次 struct/union/enum）
func (db *DB) LookupType(name string) (dwarf.Type, error) {
	key := strings.TrimSpace(name)
	if off, ok := db.types[key]; ok {
		if t, err := db.d.Type(off); err == nil && t != nil {
			return t, nil
		}
	}
	if off, ok := db.named[key]; ok {
		if t, err := db.d.Type(off); err == nil && t != nil {
			return t, nil
		}
	}
	for _, prefix := range []string{"struct ", "union ", "enum "} {
		if strings.HasPrefix(key, prefix) {
			return db.LookupType(strings.TrimSpace(strings.TrimPrefix(key, prefix)))
		}
	}
	return nil, fmt.Errorf("找不到类型 %q", name)
}

// LookupPrefix 返回所有以 prefix 开头的符号名
func (db *DB) LookupPrefix(prefix string, limit int) []string {
	if limit <= 0 {
		limit = 20
	}
	i := sort.SearchStrings(db.names, prefix)
	var out []string
	for ; i < len(db.names) && len(out) < limit; i++ {
		if !strings.HasPrefix(db.names[i], prefix) {
			break
		}
		out = append(out, db.names[i])
	}
	return out
}

// Symbolize 把地址映射成符号名与偏移
func (db *DB) Symbolize(addr uint64) (string, uint64) {
	if n := len(db.funcs); n > 0 {
		i := sort.Search(n, func(i int) bool { return db.funcs[i].lo > addr }) - 1
		for j := i; j >= 0; j-- {
			if db.funcHi[j] <= addr {
				break
			}
			if addr < db.funcs[j].hi {
				return db.funcs[j].name, addr - db.funcs[j].lo
			}
		}
	}
	if n := len(db.vars); n > 0 {
		i := sort.Search(n, func(i int) bool { return db.vars[i].Addr > addr }) - 1
		for j := i; j >= 0; j-- {
			if db.varEnd[j] <= addr {
				break
			}
			v := db.vars[j]
			if addr < v.Addr+uint64(v.Size) {
				return v.Name, addr - v.Addr
			}
		}
	}
	return "", 0
}

// FileLine 把地址映射成文件与行号
func (db *DB) FileLine(addr uint64) (string, int) {
	i := sort.Search(len(db.lines), func(i int) bool { return db.lines[i].start > addr })
	for j := i - 1; j >= 0 && j >= i-64; j-- {
		if addr < db.lines[j].end {
			return db.lines[j].file, db.lines[j].line
		}
	}
	return "", 0
}

// IsCode 判断地址是否落在可执行代码范围内（SHF_EXECINSTR 节与函数区间取并集）
func (db *DB) IsCode(addr uint64) bool {
	i := sort.Search(len(db.code), func(i int) bool { return db.code[i].end > addr })
	return i < len(db.code) && db.code[i].start <= addr
}

// IsFuncAddr 判断地址是否落在某个已知函数体内（比 IsCode 严格）。
// 栈回溯用它：Flash 里还有字体、图像等只读数据，IsCode 会把它们也当成代码。
func (db *DB) IsFuncAddr(addr uint64) bool {
	n := len(db.funcs)
	if n == 0 {
		return false
	}
	i := sort.Search(n, func(i int) bool { return db.funcs[i].lo > addr }) - 1
	for j := i; j >= 0; j-- {
		if db.funcHi[j] <= addr {
			break
		}
		if addr < db.funcs[j].hi {
			return true
		}
	}
	return false
}

// ResolveField 解析 "符号名.字段.子字段" 或带 [N] 下标的路径
func (db *DB) ResolveField(path string) (uint64, dwarf.Type, error) {
	p := strings.TrimSpace(path)
	if p == "" {
		return 0, nil, errors.New("路径为空")
	}
	cut := strings.IndexAny(p, ".[")
	root, rest := p, ""
	if cut >= 0 {
		root, rest = p[:cut], p[cut:]
	}
	sym, err := db.Lookup(root)
	if err != nil {
		return 0, nil, err
	}
	if sym.IsFunc {
		return 0, nil, fmt.Errorf("%s 是函数，没有成员", root)
	}
	if sym.Type == nil {
		return 0, nil, fmt.Errorf("%s 没有类型信息", root)
	}
	addr := sym.Addr
	typ := sym.Type
	for len(rest) > 0 {
		switch rest[0] {
		case '.':
			name, remain := readIdent(rest[1:])
			if name == "" {
				return 0, nil, fmt.Errorf("路径 %q 中成员名为空", path)
			}
			rest = remain
			st, ok := underlying(typ).(*dwarf.StructType)
			if !ok {
				return 0, nil, fmt.Errorf("%s 不是结构体或联合体，无法访问成员 %s", typeName(typ), name)
			}
			var field *dwarf.StructField
			for _, f := range st.Field {
				if f.Name == name {
					field = f
					break
				}
			}
			if field == nil {
				return 0, nil, fmt.Errorf("%s 没有成员 %s", typeName(typ), name)
			}
			if field.BitSize > 0 {
				return 0, nil, fmt.Errorf("成员 %s 是位域，暂不支持", name)
			}
			addr += uint64(field.ByteOffset)
			typ = field.Type
		case '[':
			end := strings.IndexByte(rest, ']')
			if end < 0 {
				return 0, nil, fmt.Errorf("路径 %q 缺少 ]", path)
			}
			idx, err := strconv.Atoi(strings.TrimSpace(rest[1:end]))
			if err != nil {
				return 0, nil, fmt.Errorf("路径 %q 的下标不是整数", path)
			}
			rest = rest[end+1:]
			at, ok := underlying(typ).(*dwarf.ArrayType)
			if !ok {
				return 0, nil, fmt.Errorf("%s 不是数组，无法下标访问", typeName(typ))
			}
			if at.Count < 0 {
				return 0, nil, fmt.Errorf("%s 是未知长度数组，无法下标访问", typeName(typ))
			}
			if idx < 0 || int64(idx) >= at.Count {
				return 0, nil, fmt.Errorf("下标 %d 超出 %s 的范围 [0,%d)", idx, typeName(typ), at.Count)
			}
			elemSize := at.Type.Size()
			if elemSize <= 0 {
				return 0, nil, fmt.Errorf("%s 的元素大小未知，无法下标访问", typeName(typ))
			}
			addr += uint64(idx) * uint64(elemSize)
			typ = at.Type
		default:
			return 0, nil, fmt.Errorf("路径 %q 含无法识别的内容 %q", path, rest)
		}
	}
	return addr, typ, nil
}

func readIdent(s string) (string, string) {
	i := 0
	for i < len(s) && s[i] != '.' && s[i] != '[' {
		i++
	}
	return strings.TrimSpace(s[:i]), s[i:]
}

func underlying(t dwarf.Type) dwarf.Type {
	for t != nil {
		switch tt := t.(type) {
		case *dwarf.TypedefType:
			t = tt.Type
		case *dwarf.QualType:
			t = tt.Type
		default:
			return t
		}
	}
	return t
}

func asUint64(v interface{}) (uint64, bool) {
	switch x := v.(type) {
	case uint64:
		return x, true
	case int64:
		if x < 0 {
			return 0, false
		}
		return uint64(x), true
	}
	return 0, false
}

func asHighPC(v interface{}, lo uint64) (uint64, bool) {
	switch x := v.(type) {
	case uint64:
		return x, true
	case int64:
		if x < 0 {
			return 0, false
		}
		return lo + uint64(x), true
	}
	return 0, false
}

func readULEB(b []byte) (uint64, bool) {
	var v uint64
	var shift uint
	for _, c := range b {
		if shift >= 64 {
			return 0, false
		}
		v |= uint64(c&0x7f) << shift
		if c&0x80 == 0 {
			return v, true
		}
		shift += 7
	}
	return 0, false
}
