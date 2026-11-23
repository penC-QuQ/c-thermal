package symbols

import (
	"debug/dwarf"
	"encoding/binary"
	"errors"
	"fmt"
	"math"
	"strconv"
	"strings"
)

// MemReader 由调用方提供，用于读取目标内存
type MemReader interface {
	ReadMem(addr uint64, n int) ([]byte, error)
}

// FieldValue 是一个渲染好的字段
type FieldValue struct {
	Name  string
	Addr  uint64
	Type  string
	Bytes []byte
	Text  string
	Depth int
}

const (
	defaultDepth = 8
	stringMaxLen = 64
	arrayListMax = 16
	arrayPeek    = 4
	maxScalar    = 1024
)

// 固件温度字段以 0.01 摄氏度存放，按两位小数显示
var tempFields = map[string]bool{
	"ta_raw": true, "ta_used": true, "tmin": true, "tmax": true,
	"tcenter": true, "scale_min": true, "scale_max": true,
}

// Dump 把 addr 处、类型为 typ 的对象展开成字段列表，depth 为嵌套展开层数上限
func (db *DB) Dump(r MemReader, addr uint64, typ dwarf.Type, depth int) ([]FieldValue, error) {
	if typ == nil {
		return nil, errors.New("类型为空，无法展开")
	}
	if r == nil {
		return nil, errors.New("未提供内存读取器")
	}
	if depth <= 0 {
		depth = defaultDepth
	}
	w := &dumper{r: r, maxDepth: depth}
	if isAggregate(typ) {
		w.object(addr, typ, "", 0)
	} else {
		w.scalar(addr, typ, "", 0)
	}
	return w.out, nil
}

type dumper struct {
	r        MemReader
	maxDepth int
	out      []FieldValue
}

// FormatScalar 把小端字节按标量类型格式化成文本
func FormatScalar(t dwarf.Type, b []byte) string {
	base := underlying(t)
	switch bt := base.(type) {
	case *dwarf.BoolType:
		if len(b) < 1 {
			return "<读取失败>"
		}
		if b[0] != 0 {
			return "true"
		}
		return "false"
	case *dwarf.IntType:
		if v, ok := readSigned(b, bt.ByteSize); ok {
			return strconv.FormatInt(v, 10)
		}
	case *dwarf.CharType:
		if v, ok := readSigned(b, bt.ByteSize); ok {
			return strconv.FormatInt(v, 10)
		}
	case *dwarf.UintType:
		if v, ok := readUnsigned(b, bt.ByteSize); ok {
			return strconv.FormatUint(v, 10)
		}
	case *dwarf.UcharType:
		if v, ok := readUnsigned(b, bt.ByteSize); ok {
			return strconv.FormatUint(v, 10)
		}
	case *dwarf.FloatType:
		return formatFloat(bt.ByteSize, b)
	case *dwarf.PtrType:
		if v, ok := readUnsigned(b, int64(len(b))); ok {
			return fmt.Sprintf("0x%08x", v)
		}
	case *dwarf.EnumType:
		if v, ok := readSigned(b, bt.ByteSize); ok {
			for _, ev := range bt.Val {
				if ev.Val == v {
					return ev.Name
				}
			}
			return strconv.FormatInt(v, 10)
		}
	case *dwarf.StructType, *dwarf.ArrayType:
		return "{...}"
	}
	return "<无法解析>"
}

func formatFloat(size int64, b []byte) string {
	switch size {
	case 4:
		if len(b) < 4 {
			return "<读取失败>"
		}
		v := math.Float32frombits(binary.LittleEndian.Uint32(b))
		return strconv.FormatFloat(float64(v), 'g', -1, 32)
	case 8:
		if len(b) < 8 {
			return "<读取失败>"
		}
		v := math.Float64frombits(binary.LittleEndian.Uint64(b))
		return strconv.FormatFloat(v, 'g', -1, 64)
	}
	return "<无法解析>"
}

// formatCenti 把以 0.01 为单位的整数渲染成两位小数
func formatCenti(v int64) string {
	sign := ""
	if v < 0 {
		sign = "-"
		v = -v
	}
	return fmt.Sprintf("%s%d.%02d", sign, v/100, v%100)
}

func readSigned(b []byte, size int64) (int64, bool) {
	switch size {
	case 1:
		if len(b) < 1 {
			return 0, false
		}
		return int64(int8(b[0])), true
	case 2:
		if len(b) < 2 {
			return 0, false
		}
		return int64(int16(binary.LittleEndian.Uint16(b))), true
	case 4:
		if len(b) < 4 {
			return 0, false
		}
		return int64(int32(binary.LittleEndian.Uint32(b))), true
	case 8:
		if len(b) < 8 {
			return 0, false
		}
		return int64(binary.LittleEndian.Uint64(b)), true
	}
	return 0, false
}

func readUnsigned(b []byte, size int64) (uint64, bool) {
	switch size {
	case 1:
		if len(b) < 1 {
			return 0, false
		}
		return uint64(b[0]), true
	case 2:
		if len(b) < 2 {
			return 0, false
		}
		return uint64(binary.LittleEndian.Uint16(b)), true
	case 4:
		if len(b) < 4 {
			return 0, false
		}
		return uint64(binary.LittleEndian.Uint32(b)), true
	case 8:
		if len(b) < 8 {
			return 0, false
		}
		return binary.LittleEndian.Uint64(b), true
	}
	return 0, false
}

func (w *dumper) object(addr uint64, typ dwarf.Type, name string, level int) {
	switch bt := underlying(typ).(type) {
	case *dwarf.StructType:
		if name != "" {
			w.out = append(w.out, FieldValue{Name: name, Addr: addr, Type: typeName(typ), Text: "{...}", Depth: level})
		}
		if level >= w.maxDepth {
			return
		}
		for _, f := range bt.Field {
			if f.Name == "" {
				if isAggregate(f.Type) {
					w.value(addr+uint64(f.ByteOffset), f.Type, "", level+1)
				}
				continue
			}
			if f.BitSize > 0 {
				w.bitfield(addr, f, level+1)
				continue
			}
			w.value(addr+uint64(f.ByteOffset), f.Type, f.Name, level+1)
		}
	case *dwarf.ArrayType:
		w.array(addr, typ, bt, name, level)
	}
}

func (w *dumper) array(addr uint64, typ dwarf.Type, at *dwarf.ArrayType, name string, level int) {
	showName := name != ""
	if at.Count <= 0 {
		if showName {
			w.out = append(w.out, FieldValue{Name: name, Addr: addr, Type: typeName(typ), Text: "<未知长度数组>", Depth: level})
		}
		return
	}
	if isCharType(at.Type) {
		fv := w.stringValue(addr, at.Count, name, level)
		fv.Type = typeName(typ)
		w.out = append(w.out, fv)
		return
	}
	elemSize := at.Type.Size()
	if elemSize <= 0 {
		if showName {
			w.out = append(w.out, FieldValue{Name: name, Addr: addr, Type: typeName(typ), Text: "<元素大小未知>", Depth: level})
		}
		return
	}
	childLevel := level
	if showName {
		w.out = append(w.out, FieldValue{Name: name, Addr: addr, Type: typeName(typ), Text: "{...}", Depth: level})
		childLevel = level + 1
	}
	if isScalar(at.Type) && at.Count <= arrayListMax {
		for i := int64(0); i < at.Count; i++ {
			w.value(addr+uint64(i)*uint64(elemSize), at.Type, fmt.Sprintf("[%d]", i), childLevel)
		}
		return
	}
	w.out = append(w.out, FieldValue{
		Name:  fmt.Sprintf("[0..%d]", at.Count-1),
		Addr:  addr,
		Type:  typeName(typ),
		Text:  fmt.Sprintf("%d 个元素", at.Count),
		Depth: childLevel,
	})
	if childLevel >= w.maxDepth {
		return
	}
	n := at.Count
	if n > arrayPeek {
		n = arrayPeek
	}
	for i := int64(0); i < n; i++ {
		w.value(addr+uint64(i)*uint64(elemSize), at.Type, fmt.Sprintf("[%d]", i), childLevel+1)
	}
}

func (w *dumper) value(addr uint64, typ dwarf.Type, name string, level int) {
	if typ == nil {
		w.out = append(w.out, FieldValue{Name: name, Addr: addr, Type: "<未知类型>", Text: "<类型缺失>", Depth: level})
		return
	}
	if isAggregate(typ) {
		w.object(addr, typ, name, level)
		return
	}
	w.scalar(addr, typ, name, level)
}

func (w *dumper) scalar(addr uint64, typ dwarf.Type, name string, level int) {
	fv := FieldValue{Name: name, Addr: addr, Type: typeName(typ), Depth: level}
	base := underlying(typ)
	size := base.Size()
	if size <= 0 || size > maxScalar {
		fv.Text = "<类型大小未知>"
		w.out = append(w.out, fv)
		return
	}
	b, err := w.read(addr, int(size))
	if err != nil {
		if _, ok := base.(*dwarf.PtrType); ok {
			fv.Text = fmt.Sprintf("0x%08x", addr)
		} else {
			fv.Text = "<读取失败>"
		}
		w.out = append(w.out, fv)
		return
	}
	fv.Bytes = b
	fv.Text = FormatScalar(typ, b)
	if pt, ok := base.(*dwarf.PtrType); ok && isCharType(pt.Type) {
		if s, ok := w.cstring(readPointer(b)); ok {
			fv.Text = fmt.Sprintf("%s %q", fv.Text, s)
		}
	}
	if tempFields[name] {
		if it, ok := base.(*dwarf.IntType); ok && it.ByteSize <= 2 {
			if v, ok := readSigned(b, size); ok {
				fv.Text = formatCenti(v)
			}
		}
	}
	w.out = append(w.out, fv)
}

func (w *dumper) bitfield(addr uint64, f *dwarf.StructField, level int) {
	fv := FieldValue{
		Name:  f.Name,
		Addr:  addr + uint64(f.ByteOffset),
		Type:  fmt.Sprintf("%s:%d", typeName(f.Type), f.BitSize),
		Depth: level,
	}
	if f.BitSize <= 0 || f.BitSize > 64 {
		fv.Text = "<位域暂不支持>"
		w.out = append(w.out, fv)
		return
	}
	if f.DataBitOffset == 0 && f.BitOffset > 0 {
		// DWARF4 之前只有 bit_offset（从存储单元最高位起算），本文件未使用
		fv.Text = "<位域暂不支持>"
		w.out = append(w.out, fv)
		return
	}
	byteOff := f.DataBitOffset / 8
	shift := f.DataBitOffset % 8
	n := (shift + f.BitSize + 7) / 8
	base := addr + uint64(byteOff)
	fv.Addr = base
	b, err := w.read(base, int(n))
	if err != nil {
		fv.Text = "<读取失败>"
		w.out = append(w.out, fv)
		return
	}
	fv.Bytes = b
	var word uint64
	for i := len(b) - 1; i >= 0; i-- {
		word = word<<8 | uint64(b[i])
	}
	mask := uint64(1)<<uint(f.BitSize) - 1
	v := (word >> uint(shift)) & mask
	if isEnumLike(f.Type) {
		fv.Text = FormatScalar(f.Type, putBits(v, f.Type.Size()))
	} else {
		fv.Text = strconv.FormatUint(v, 10)
	}
	w.out = append(w.out, fv)
}

func putBits(v uint64, size int64) []byte {
	b := make([]byte, size)
	switch size {
	case 1:
		b[0] = byte(v)
	case 2:
		binary.LittleEndian.PutUint16(b, uint16(v))
	case 4:
		binary.LittleEndian.PutUint32(b, uint32(v))
	case 8:
		binary.LittleEndian.PutUint64(b, v)
	}
	return b
}

func isEnumLike(t dwarf.Type) bool {
	_, ok := underlying(t).(*dwarf.EnumType)
	return ok
}

func (w *dumper) stringValue(addr uint64, count int64, name string, level int) FieldValue {
	fv := FieldValue{
		Name:  name,
		Addr:  addr,
		Type:  fmt.Sprintf("char[%d]", count),
		Depth: level,
	}
	n := count
	if n > stringMaxLen {
		n = stringMaxLen
	}
	b, err := w.read(addr, int(n))
	if err != nil {
		fv.Text = "<读取失败>"
		return fv
	}
	fv.Bytes = b
	fv.Text = strconv.Quote(trimNul(b))
	return fv
}

func (w *dumper) cstring(addr uint64) (string, bool) {
	if addr == 0 {
		return "", false
	}
	for n := stringMaxLen; n >= 1; n /= 2 {
		b, err := w.read(addr, n)
		if err == nil {
			return trimNul(b), true
		}
	}
	return "", false
}

func (w *dumper) read(addr uint64, n int) ([]byte, error) {
	if n <= 0 {
		return nil, errors.New("读取长度为 0")
	}
	b, err := w.r.ReadMem(addr, n)
	if err != nil {
		return nil, err
	}
	if len(b) < n {
		return nil, fmt.Errorf("内存读取长度不足：需要 %d 字节，实际 %d 字节", n, len(b))
	}
	return b[:n], nil
}

func readPointer(b []byte) uint64 {
	switch len(b) {
	case 4:
		return uint64(binary.LittleEndian.Uint32(b))
	case 8:
		return binary.LittleEndian.Uint64(b)
	}
	return 0
}

func trimNul(b []byte) string {
	if i := strings.IndexByte(string(b), 0); i >= 0 {
		b = b[:i]
	}
	return string(b)
}

func isAggregate(t dwarf.Type) bool {
	switch underlying(t).(type) {
	case *dwarf.StructType, *dwarf.ArrayType:
		return true
	}
	return false
}

func isScalar(t dwarf.Type) bool {
	return !isAggregate(t)
}

func isCharType(t dwarf.Type) bool {
	base := underlying(t)
	var name string
	var size int64
	switch bt := base.(type) {
	case *dwarf.CharType:
		name, size = bt.Name, bt.ByteSize
	case *dwarf.UcharType:
		name, size = bt.Name, bt.ByteSize
	default:
		return false
	}
	return size == 1 && strings.TrimSpace(name) == "char"
}

func typeName(t dwarf.Type) string {
	if t == nil {
		return "<未知类型>"
	}
	switch tt := t.(type) {
	case *dwarf.TypedefType:
		return tt.Name
	case *dwarf.QualType:
		return tt.Qual + " " + typeName(tt.Type)
	case *dwarf.ArrayType:
		var dims []string
		var cur dwarf.Type = tt
		for {
			at, ok := cur.(*dwarf.ArrayType)
			if !ok {
				break
			}
			if at.Count < 0 {
				dims = append(dims, "[]")
			} else {
				dims = append(dims, fmt.Sprintf("[%d]", at.Count))
			}
			cur = at.Type
		}
		return typeName(cur) + strings.Join(dims, "")
	case *dwarf.PtrType:
		return "*" + typeName(tt.Type)
	case *dwarf.StructType:
		if tt.StructName != "" {
			return tt.Kind + " " + tt.StructName
		}
		return tt.Kind + " {...}"
	case *dwarf.EnumType:
		if tt.EnumName != "" {
			return "enum " + tt.EnumName
		}
		return "enum {...}"
	case *dwarf.FuncType:
		return "func"
	case *dwarf.VoidType:
		return "void"
	}
	return t.String()
}
