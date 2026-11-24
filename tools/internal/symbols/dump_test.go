package symbols

import (
	"debug/dwarf"
	"encoding/binary"
	"fmt"
	"os"
	"strings"
	"testing"
)

func fileExists(path string) bool {
	st, err := os.Stat(path)
	return err == nil && !st.IsDir()
}

func TestDumpThermalSnapshot(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("thermal_snapshot_info")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	buf := make([]byte, 20)
	binary.LittleEndian.PutUint32(buf[0:], 10432)
	binary.LittleEndian.PutUint16(buf[4:], 2100)
	binary.LittleEndian.PutUint16(buf[6:], 2150)
	binary.LittleEndian.PutUint16(buf[8:], 2150)
	binary.LittleEndian.PutUint16(buf[10:], 3125)
	binary.LittleEndian.PutUint16(buf[12:], 2650)
	buf[14] = 3
	binary.LittleEndian.PutUint16(buf[16:], 1000)
	binary.LittleEndian.PutUint16(buf[18:], 4000)
	mem := &memMock{base: sym.Addr, data: buf}

	vals, err := db.Dump(mem, sym.Addr, sym.Type, 2)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	got := map[string]string{}
	for _, v := range vals {
		got[v.Name] = v.Text
	}
	want := map[string]string{
		"seq":       "10432",
		"ta_raw":    "21.00",
		"ta_used":   "21.50",
		"tmin":      "21.50",
		"tmax":      "31.25",
		"tcenter":   "26.50",
		"flags":     "3",
		"scale_min": "10.00",
		"scale_max": "40.00",
	}
	for k, v := range want {
		if got[k] != v {
			t.Errorf("字段 %s = %q，期望 %q", k, got[k], v)
		}
	}
	if len(vals) != 9 {
		t.Errorf("字段数 = %d，期望 9", len(vals))
	}
	for _, v := range vals {
		if v.Depth != 1 {
			t.Errorf("字段 %s 的 Depth = %d，期望 1", v.Name, v.Depth)
		}
	}
}

func TestDumpArray(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("watchdog_counters")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	buf := make([]byte, 16)
	for i := 0; i < 4; i++ {
		binary.LittleEndian.PutUint32(buf[i*4:], uint32(100+i))
	}
	vals, err := db.Dump(&memMock{base: sym.Addr, data: buf}, sym.Addr, sym.Type, 3)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	if len(vals) == 0 {
		t.Fatal("Dump 返回空")
	}
	got := map[string]string{}
	for _, v := range vals {
		got[v.Name] = v.Text
	}
	for i := 0; i < 4; i++ {
		key := fmt.Sprintf("[%d]", i)
		if want := fmt.Sprint(100 + i); got[key] != want {
			t.Errorf("%s = %q，期望 %q", key, got[key], want)
		}
	}

	big, err := db.Lookup("mlx90640To")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	fbuf := make([]byte, 768*4)
	binary.LittleEndian.PutUint32(fbuf[0:], 0x41f80000)
	binary.LittleEndian.PutUint32(fbuf[4:], 0x42000000)
	vals, err = db.Dump(&memMock{base: big.Addr, data: fbuf}, big.Addr, big.Type, 2)
	if err != nil {
		t.Fatalf("Dump 大数组失败: %v", err)
	}
	if len(vals) == 0 {
		t.Fatal("大数组 Dump 返回空")
	}
	if vals[0].Name != "[0..767]" {
		t.Errorf("大数组首项 = %q，期望 [0..767]", vals[0].Name)
	}
	if n := len(vals); n != 1+4 {
		t.Errorf("大数组输出项数 = %d，期望 5", n)
	}
	if vals[1].Text != "31" {
		t.Errorf("[0] = %q，期望 31", vals[1].Text)
	}
	if !strings.Contains(vals[0].Type, "[768]") {
		t.Errorf("大数组类型 = %q，期望包含 [768]", vals[0].Type)
	}
}

func TestDumpReadFailureKeepsGoing(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("thermal_snapshot_info")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	buf := make([]byte, 16)
	mem := &memMock{base: sym.Addr, data: buf}
	vals, err := db.Dump(mem, sym.Addr, sym.Type, 2)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	if len(vals) != 9 {
		t.Fatalf("字段数 = %d，期望 9（读取失败不应中止）", len(vals))
	}
	failed := 0
	for _, v := range vals {
		if v.Text == "<读取失败>" {
			failed++
		}
	}
	if failed != 2 {
		t.Errorf("读取失败字段数 = %d，期望 2（scale_min/scale_max）", failed)
	}
}

func TestResolveField(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("watchdog_counters")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	for i := 0; i < 4; i++ {
		addr, typ, err := db.ResolveField(fmt.Sprintf("watchdog_counters[%d]", i))
		if err != nil {
			t.Fatalf("ResolveField 下标 %d 失败: %v", i, err)
		}
		if want := sym.Addr + uint64(i*4); addr != want {
			t.Errorf("watchdog_counters[%d] 地址 = 0x%08x，期望 0x%08x", i, addr, want)
		}
		if typ.Size() != 4 {
			t.Errorf("watchdog_counters[%d] 大小 = %d，期望 4", i, typ.Size())
		}
	}

	addr, typ, err := db.ResolveField("emissivity")
	if err != nil {
		t.Fatalf("ResolveField(emissivity) 失败: %v", err)
	}
	emissivity, err := db.Lookup("emissivity")
	if err != nil {
		t.Fatalf("Lookup(emissivity) 失败: %v", err)
	}
	if addr != emissivity.Addr {
		t.Errorf("emissivity 地址 = 0x%08x，期望 0x%08x", addr, emissivity.Addr)
	}
	if _, ok := underlying(typ).(*dwarf.FloatType); !ok {
		t.Errorf("emissivity 类型 = %T，期望 float", underlying(typ))
	}

	settings, err := db.Lookup("settings")
	if err != nil {
		t.Fatalf("Lookup(settings) 失败: %v", err)
	}
	addr, typ, err = db.ResolveField("settings.thermal.show_max")
	if err != nil {
		t.Fatalf("ResolveField 嵌套失败: %v", err)
	}
	if want := settings.Addr + 4; addr != want {
		t.Errorf("settings.thermal.show_max 地址 = 0x%08x，期望 0x%08x", addr, want)
	}
	if typ.Size() != 4 {
		t.Errorf("settings.thermal.show_max 大小 = %d，期望 4", typ.Size())
	}
	if _, _, err := db.ResolveField("settings.nope"); err == nil {
		t.Error("解析不存在的成员应当报错")
	}
	if _, _, err := db.ResolveField("settings.thermal.show_max[99]"); err == nil {
		t.Error("对标量下标应当报错")
	}
}

func TestIsCodeAndSymbolize(t *testing.T) {
	db := openTestDB(t)
	mainFn, err := db.Lookup("main")
	if err != nil {
		t.Fatalf("Lookup(main) 失败: %v", err)
	}
	if !mainFn.IsFunc || mainFn.HighPC <= mainFn.Addr {
		t.Fatalf("main 的函数范围不合法: %+v", mainFn)
	}
	if mainFn.Addr < 0x08010000 || mainFn.Addr >= 0x080C0000 {
		t.Fatalf("main 地址 0x%08x 不在 Flash 代码段内", mainFn.Addr)
	}
	if !db.IsCode(mainFn.Addr) {
		t.Error("main 地址应当属于代码")
	}
	if db.IsCode(0x20000000) {
		t.Error("0x20000000 不应当属于代码")
	}
	if !db.IsCode(0x20068000) || !db.IsCode(0x20069a20) {
		t.Error("RAM 执行段 ER_RAMCODE 应当属于代码")
	}

	name, off := db.Symbolize(mainFn.Addr + 0x10)
	if name != "main" || off != 0x10 {
		t.Errorf("Symbolize(main+0x10) = %q+0x%x", name, off)
	}
	pxCurrentTCB, err := db.Lookup("pxCurrentTCB")
	if err != nil {
		t.Fatalf("Lookup(pxCurrentTCB) 失败: %v", err)
	}
	name, off = db.Symbolize(pxCurrentTCB.Addr)
	if name != "pxCurrentTCB" || off != 0 {
		t.Errorf("Symbolize(pxCurrentTCB) = %q+0x%x", name, off)
	}
	if name, _ := db.Symbolize(0x30000000); name != "" {
		t.Errorf("未知地址应当返回空名字，实际 %q", name)
	}
}

func TestFileLine(t *testing.T) {
	db := openTestDB(t)
	mainFn, err := db.Lookup("main")
	if err != nil {
		t.Fatalf("Lookup(main) 失败: %v", err)
	}
	file, line := db.FileLine(mainFn.Addr + 8)
	if file == "" || line <= 0 {
		t.Fatalf("FileLine(main+8) = %q:%d", file, line)
	}
	if !strings.HasSuffix(strings.ReplaceAll(file, "\\", "/"), "src/main.c") {
		t.Errorf("FileLine(main+8) 文件 = %q，期望以 src/main.c 结尾", file)
	}
	if file, line := db.FileLine(0x30000000); file != "" || line != 0 {
		t.Errorf("未知地址 FileLine 应返回空，实际 %q:%d", file, line)
	}
}

func TestLookupPrefixAndErrors(t *testing.T) {
	db := openTestDB(t)
	names := db.LookupPrefix("watchdog_counter", 10)
	if len(names) == 0 || names[0] != "watchdog_counters" {
		t.Fatalf("LookupPrefix = %v", names)
	}
	if names := db.LookupPrefix("watchdog_count", 1); len(names) != 1 {
		t.Errorf("limit=1 应当只返回 1 个，实际 %d 个", len(names))
	}
	if names := db.LookupPrefix("绝不存在的前缀", 5); len(names) != 0 {
		t.Errorf("不存在的前缀返回 %v", names)
	}
	if _, err := db.Lookup("不存在的符号"); err == nil {
		t.Error("查找不存在的符号应当报错")
	}
}

func TestDumpBitfields(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("img_histogram")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	buf := make([]byte, 24)
	binary.LittleEndian.PutUint32(buf[0:], 0x12345678)
	vals, err := db.Dump(&memMock{base: sym.Addr, data: buf}, sym.Addr, sym.Type, 3)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	got := map[string]string{}
	for _, v := range vals {
		got[v.Name] = v.Text
	}
	want := map[string]string{
		"magic": "120",
		"cf":    "86",
		"flags": "4660",
		"w":     "0",
	}
	for k, v := range want {
		if got[k] != v {
			t.Errorf("位域 %s = %q，期望 %q", k, got[k], v)
		}
	}
}

func charType() dwarf.Type {
	return &dwarf.UcharType{BasicType: dwarf.BasicType{
		CommonType: dwarf.CommonType{Name: "char", ByteSize: 1},
	}}
}

func TestDumpCString(t *testing.T) {
	db := openTestDB(t)
	arr := &dwarf.ArrayType{Type: charType(), Count: 8}
	arr.ByteSize = 8
	const at = 0x20001000
	vals, err := db.Dump(&memMock{base: at, data: []byte("hello\x00zz")}, at, arr, 1)
	if err != nil {
		t.Fatalf("Dump char[] 失败: %v", err)
	}
	if len(vals) != 1 || vals[0].Text != `"hello"` {
		t.Fatalf("char[] 渲染 = %+v", vals)
	}
	if vals[0].Type != "char[8]" {
		t.Errorf("char[] 类型 = %q", vals[0].Type)
	}

	ptr := &dwarf.PtrType{Type: charType()}
	ptr.ByteSize = 4
	const ptrAt = 0x20002000
	mem := &memMock{base: ptrAt, data: make([]byte, 4+16)}
	binary.LittleEndian.PutUint32(mem.data, ptrAt+4)
	copy(mem.data[4:], "world\x00")
	vals, err = db.Dump(mem, ptrAt, ptr, 1)
	if err != nil {
		t.Fatalf("Dump char* 失败: %v", err)
	}
	if len(vals) != 1 || !strings.Contains(vals[0].Text, `"world"`) {
		t.Fatalf("char* 渲染 = %+v", vals)
	}
}

func TestDumpPointerUnreadable(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("container")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	vals, err := db.Dump(&memMock{base: sym.Addr, data: make([]byte, 4)}, sym.Addr, sym.Type, 1)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	if len(vals) != 1 {
		t.Fatalf("输出项数 = %d，期望 1", len(vals))
	}
	if !strings.HasPrefix(vals[0].Text, "0x") {
		t.Errorf("不可读指针应当输出地址本身，实际 %q", vals[0].Text)
	}
}

func TestFormatScalarSigned(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("thermal_snapshot_info")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	field, err := fieldType(sym.Type, "tmin")
	if err != nil {
		t.Fatalf("fieldType 失败: %v", err)
	}
	b := make([]byte, 2)
	binary.LittleEndian.PutUint16(b, 0x8001)
	if got := FormatScalar(field, b); got != "-32767" {
		t.Errorf("int16 格式化 = %q，期望 -32767", got)
	}
}

func fieldType(t dwarf.Type, name string) (dwarf.Type, error) {
	st, ok := underlying(t).(*dwarf.StructType)
	if !ok {
		return nil, fmt.Errorf("%s 不是结构体", typeName(t))
	}
	for _, f := range st.Field {
		if f.Name == name {
			return f.Type, nil
		}
	}
	return nil, fmt.Errorf("没有成员 %s", name)
}

func TestDumpNestedArrayAndIndex(t *testing.T) {
	db := openTestDB(t)
	sym, err := db.Lookup("thermal_snapshot_buf")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	if sym.Size != 3072 {
		t.Fatalf("thermal_snapshot_buf 大小 = %d，期望 3072", sym.Size)
	}
	buf := make([]byte, 3072)
	binary.LittleEndian.PutUint16(buf[0:], 2150)
	binary.LittleEndian.PutUint16(buf[768*2:], 3000)
	vals, err := db.Dump(&memMock{base: sym.Addr, data: buf}, sym.Addr, sym.Type, 2)
	if err != nil {
		t.Fatalf("Dump 失败: %v", err)
	}
	got := map[string]string{}
	for _, v := range vals {
		got[fmt.Sprintf("%d/%s", v.Depth, v.Name)] = v.Text
	}
	if got["0/[0..1]"] != "2 个元素" {
		t.Errorf("二维数组首项 = %q，期望 2 个元素", got["0/[0..1]"])
	}
	if got["1/[1]"] != "{...}" {
		t.Errorf("第二行摘要 = %q，期望 {...}", got["1/[1]"])
	}

	addr, typ, err := db.ResolveField("thermal_snapshot_buf[1][3]")
	if err != nil {
		t.Fatalf("ResolveField 二维下标失败: %v", err)
	}
	if want := sym.Addr + 768*2 + 3*2; addr != want {
		t.Errorf("thermal_snapshot_buf[1][3] 地址 = 0x%08x，期望 0x%08x", addr, want)
	}
	if typ.Size() != 2 {
		t.Errorf("thermal_snapshot_buf[1][3] 大小 = %d，期望 2", typ.Size())
	}
}

func TestFormatScalar(t *testing.T) {
	db := openTestDB(t)
	emiss, err := db.Lookup("emissivity")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	b := make([]byte, 4)
	binary.LittleEndian.PutUint32(b, 0x41ac0000)
	if got := FormatScalar(emiss.Type, b); got != "21.5" {
		t.Errorf("float 格式化 = %q，期望 21.5", got)
	}
	boolSym, err := db.Lookup("usb_host_active")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	if got := FormatScalar(boolSym.Type, []byte{1}); got != "true" {
		t.Errorf("bool 格式化 = %q，期望 true", got)
	}
	if got := FormatScalar(boolSym.Type, []byte{0}); got != "false" {
		t.Errorf("bool 格式化 = %q，期望 false", got)
	}
	enumSym, err := db.Lookup("card_type")
	if err != nil {
		t.Fatalf("Lookup 失败: %v", err)
	}
	if typ, ok := underlying(enumSym.Type).(*dwarf.EnumType); ok {
		v := typ.Val[0]
		raw := make([]byte, 1)
		raw[0] = byte(v.Val)
		if got := FormatScalar(enumSym.Type, raw); got != v.Name {
			t.Errorf("枚举格式化 = %q，期望 %q", got, v.Name)
		}
	} else {
		t.Errorf("card_type 类型 = %T，期望枚举", underlying(enumSym.Type))
	}
}
