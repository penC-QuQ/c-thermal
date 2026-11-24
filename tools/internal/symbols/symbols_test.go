package symbols

import (
	"debug/dwarf"
	"fmt"
	"path/filepath"
	"testing"
)

func openTestDB(t *testing.T) *DB {
	t.Helper()
	path := filepath.Join("..", "..", "..", "mdk_v5", "objects", "thermal_camera.axf")
	if !fileExists(path) {
		t.Skip("未编译，跳过")
	}
	db, err := Open(path)
	if err != nil {
		t.Fatalf("Open 失败: %v", err)
	}
	return db
}

// memMock 模拟一段连续内存，按地址偏移切片
type memMock struct {
	base uint64
	data []byte
}

func (m *memMock) ReadMem(addr uint64, n int) ([]byte, error) {
	if n < 0 || addr < m.base || addr-m.base > uint64(len(m.data)) || n > len(m.data)-int(addr-m.base) {
		return nil, fmt.Errorf("地址 0x%08x 读取 %d 字节失败", addr, n)
	}
	off := int(addr - m.base)
	return m.data[off : off+n], nil
}

func TestThermalSnapshotLayout(t *testing.T) {
	db := openTestDB(t)
	typ, err := db.LookupType("thermal_snapshot_t")
	if err != nil {
		t.Fatalf("LookupType 失败: %v", err)
	}
	if got := typ.Size(); got != 20 {
		t.Fatalf("thermal_snapshot_t 大小 = %d，期望 20", got)
	}
	st, ok := underlying(typ).(*dwarf.StructType)
	if !ok {
		t.Fatalf("thermal_snapshot_t 解析结果不是结构体: %T", underlying(typ))
	}
	want := []struct {
		name     string
		off      int64
		size     int64
		baseName string
	}{
		{"seq", 0, 4, "unsigned int"},
		{"ta_raw", 4, 2, "short"},
		{"ta_used", 6, 2, "short"},
		{"tmin", 8, 2, "short"},
		{"tmax", 10, 2, "short"},
		{"tcenter", 12, 2, "short"},
		{"flags", 14, 1, "unsigned char"},
		{"scale_min", 16, 2, "short"},
		{"scale_max", 18, 2, "short"},
	}
	if len(st.Field) != len(want) {
		t.Fatalf("字段数 = %d，期望 %d", len(st.Field), len(want))
	}
	prefixed, err := db.LookupType("struct thermal_snapshot_t")
	if err != nil {
		t.Fatalf("LookupType 带 struct 前缀失败: %v", err)
	}
	if got := prefixed.Size(); got != 20 {
		t.Errorf("struct thermal_snapshot_t 大小 = %d，期望 20", got)
	}
	for i, w := range want {
		f := st.Field[i]
		if f.Name != w.name {
			t.Fatalf("第 %d 个字段名为 %q，期望 %q", i, f.Name, w.name)
		}
		if f.ByteOffset != w.off {
			t.Errorf("字段 %s 偏移 = %d，期望 %d", f.Name, f.ByteOffset, w.off)
		}
		if got := f.Type.Size(); got != w.size {
			t.Errorf("字段 %s 大小 = %d，期望 %d", f.Name, got, w.size)
		}
		if got := underlying(f.Type).Common().Name; got != w.baseName {
			t.Errorf("字段 %s 底层类型 = %q，期望 %q", f.Name, got, w.baseName)
		}
	}
}

// 全局变量地址会随固件版本变化，断言具体数值只会让测试一编译就红。
// 这里只校验：符号存在、不是函数、地址落在 SRAM 区、类型信息完整。
func TestGlobalAddresses(t *testing.T) {
	db := openTestDB(t)
	const (
		sramStart = 0x20000000
		sramEnd   = 0x20070000
	)
	for _, name := range []string{
		"watchdog_counters",
		"emissivity",
		"pxCurrentTCB",
		"usb_host_active",
		"thermal_data_tx_busy",
	} {
		sym, err := db.Lookup(name)
		if err != nil {
			t.Errorf("Lookup(%q) 失败: %v", name, err)
			continue
		}
		if sym.IsFunc {
			t.Errorf("%s 被识别为函数", name)
		}
		if sym.Addr < sramStart || sym.Addr >= sramEnd {
			t.Errorf("%s 地址 0x%08x 不在 SRAM 范围", name, sym.Addr)
		}
		if sym.Type == nil {
			t.Errorf("%s 缺少类型信息", name)
		}
	}
}
