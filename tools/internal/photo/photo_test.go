package photo

import (
	"bytes"
	"encoding/binary"
	"errors"
	"hash/crc32"
	"math"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const sampleBMPSize = BMPHeaderSize + TempWidth*TempHeight*3

func sampleTemps() []int16 {
	temps := make([]int16, TempWidth*TempHeight)
	for row := 0; row < TempHeight; row++ {
		for col := 0; col < TempWidth; col++ {
			temps[row*TempWidth+col] = int16(2000 + row*10 + col)
		}
	}
	temps[0] = 2530
	temps[1] = InvalidTemp
	temps[len(temps)-1] = -500
	return temps
}

func buildPhoto(temps []int16) []byte {
	data := make([]byte, sampleBMPSize+PayloadSize+TrailerSize)
	copy(data[0:2], "BM")
	binary.LittleEndian.PutUint32(data[2:6], uint32(sampleBMPSize))
	binary.LittleEndian.PutUint32(data[10:14], BMPHeaderSize)

	payload := data[sampleBMPSize : sampleBMPSize+PayloadSize]
	for i, temp := range temps {
		binary.LittleEndian.PutUint16(payload[i*2:i*2+2], uint16(temp))
	}

	trailer := data[len(data)-TrailerSize:]
	copy(trailer[0:4], Magic)
	binary.LittleEndian.PutUint16(trailer[4:6], Version)
	binary.LittleEndian.PutUint16(trailer[6:8], KindInt16)
	binary.LittleEndian.PutUint16(trailer[8:10], TempWidth)
	binary.LittleEndian.PutUint16(trailer[10:12], TempHeight)
	binary.LittleEndian.PutUint32(trailer[12:16], PayloadSize)
	binary.LittleEndian.PutUint32(trailer[16:20], crc32.ChecksumIEEE(payload))
	binary.LittleEndian.PutUint32(trailer[20:24], 42)
	binary.LittleEndian.PutUint16(trailer[24:26], uint16(int16(2612)))
	binary.LittleEndian.PutUint16(trailer[26:28], uint16(int16(2588)))
	binary.LittleEndian.PutUint16(trailer[28:30], uint16(int16(1500)))
	binary.LittleEndian.PutUint16(trailer[30:32], uint16(int16(4200)))
	binary.LittleEndian.PutUint16(trailer[32:34], 1)
	binary.LittleEndian.PutUint16(trailer[34:36], FlagSTALE|FlagXFlip)
	binary.LittleEndian.PutUint16(trailer[36:38], 950)
	return data
}

func parseSample(t *testing.T, data []byte) *Meta {
	t.Helper()
	meta, err := Parse(bytes.NewReader(data), int64(len(data)))
	if err != nil {
		t.Fatalf("Parse 返回错误: %v", err)
	}
	return meta
}

func TestParseFields(t *testing.T) {
	data := buildPhoto(sampleTemps())
	meta := parseSample(t, data)

	if meta.Version != Version || meta.Kind != KindInt16 {
		t.Errorf("version/kind = %d/%d", meta.Version, meta.Kind)
	}
	if meta.Width != TempWidth || meta.Height != TempHeight {
		t.Errorf("尺寸 = %dx%d", meta.Width, meta.Height)
	}
	if meta.PayloadLen != PayloadSize {
		t.Errorf("payload_len = %d", meta.PayloadLen)
	}
	wantCRC := crc32.ChecksumIEEE(data[sampleBMPSize : sampleBMPSize+PayloadSize])
	if meta.CRC != wantCRC {
		t.Errorf("CRC = 0x%08X, 期望 0x%08X", meta.CRC, wantCRC)
	}
	if meta.Seq != 42 {
		t.Errorf("seq = %d", meta.Seq)
	}
	if meta.TaRaw != 2612 || meta.TaUsed != 2588 {
		t.Errorf("ta = %d/%d", meta.TaRaw, meta.TaUsed)
	}
	if meta.ScaleMin != 1500 || meta.ScaleMax != 4200 {
		t.Errorf("量程 = %d..%d", meta.ScaleMin, meta.ScaleMax)
	}
	if meta.Palette != 1 || meta.Flags != 3 || meta.EmissivityX1000 != 950 {
		t.Errorf("palette/flags/emissivity = %d/%d/%d", meta.Palette, meta.Flags, meta.EmissivityX1000)
	}
	if len(meta.Temps) != TempWidth*TempHeight {
		t.Fatalf("温度点数 = %d", len(meta.Temps))
	}
	if meta.Temps[0] != 2530 || meta.Temps[1] != InvalidTemp || meta.Temps[len(meta.Temps)-1] != -500 {
		t.Errorf("温度载荷解码错误: %v", meta.Temps[:2])
	}
}

func TestTempAt(t *testing.T) {
	meta := parseSample(t, buildPhoto(sampleTemps()))

	cases := []struct {
		col, row int
		want     float64
		valid    bool
	}{
		{0, 0, 25.30, true},
		{1, 0, 0, false},
		{3, 2, 20.23, true},
		{TempWidth - 1, TempHeight - 1, -5.00, true},
		{TempWidth, 0, 0, false},
		{0, TempHeight, 0, false},
		{-1, 0, 0, false},
		{0, -1, 0, false},
	}
	for _, tc := range cases {
		got, valid := meta.TempAt(tc.col, tc.row)
		if valid != tc.valid {
			t.Errorf("TempAt(%d,%d) 有效 = %v, 期望 %v", tc.col, tc.row, valid, tc.valid)
			continue
		}
		if valid && math.Abs(got-tc.want) > 1e-9 {
			t.Errorf("TempAt(%d,%d) = %v, 期望 %v", tc.col, tc.row, got, tc.want)
		}
	}

	var nilMeta *Meta
	if _, valid := nilMeta.TempAt(0, 0); valid {
		t.Error("nil Meta 不应返回有效温度")
	}
}

func TestWriteCSV(t *testing.T) {
	meta := parseSample(t, buildPhoto(sampleTemps()))

	var buf bytes.Buffer
	if err := meta.WriteCSV(&buf); err != nil {
		t.Fatalf("WriteCSV 返回错误: %v", err)
	}

	lines := strings.Split(strings.TrimSuffix(buf.String(), "\n"), "\n")
	if len(lines) != 1+TempWidth*TempHeight {
		t.Fatalf("CSV 行数 = %d, 期望 %d", len(lines), 1+TempWidth*TempHeight)
	}
	if lines[0] != "row,col,temp_c" {
		t.Errorf("表头 = %q", lines[0])
	}
	if lines[1] != "0,0,25.30" {
		t.Errorf("第 1 行 = %q", lines[1])
	}
	if lines[2] != "0,1," {
		t.Errorf("无效像素行 = %q, 期望留空", lines[2])
	}
	if got := lines[1+2*TempWidth+3]; got != "2,3,20.23" {
		t.Errorf("row=2,col=3 = %q", got)
	}
	if got := lines[len(lines)-1]; got != "23,31,-5.00" {
		t.Errorf("最后一行 = %q", got)
	}
	for index, line := range lines[1:] {
		if strings.Count(line, ",") != 2 {
			t.Errorf("第 %d 行列数不为 3: %q", index+1, line)
			break
		}
	}
}

func TestParseFile(t *testing.T) {
	path := filepath.Join(t.TempDir(), "photo.bmp")
	if err := os.WriteFile(path, buildPhoto(sampleTemps()), 0o644); err != nil {
		t.Fatalf("写入测试文件失败: %v", err)
	}

	meta, err := ParseFile(path)
	if err != nil {
		t.Fatalf("ParseFile 返回错误: %v", err)
	}
	if meta.Seq != 42 || len(meta.Temps) != TempWidth*TempHeight {
		t.Errorf("ParseFile 结果异常: seq=%d, temps=%d", meta.Seq, len(meta.Temps))
	}

	if _, err := ParseFile(filepath.Join(t.TempDir(), "missing.bmp")); err == nil {
		t.Error("不存在的文件期望返回错误")
	}
}

func TestParseErrors(t *testing.T) {
	base := buildPhoto(sampleTemps())
	trailerAt := len(base) - TrailerSize

	mutate := func(fn func([]byte)) []byte {
		data := append([]byte(nil), base...)
		fn(data)
		return data
	}

	shortWithTrailer := append(make([]byte, 10), base[trailerAt:]...)

	cases := []struct {
		name string
		data []byte
		size int64
		want error
	}{
		{"无 tail", base[:sampleBMPSize], 0, ErrNoTail},
		{"文件过短", base[:20], 0, ErrNoTail},
		{"magic 错", mutate(func(b []byte) { b[trailerAt] = 'X' }), 0, ErrNoTail},
		{"CRC 错", mutate(func(b []byte) {
			b[sampleBMPSize] ^= 0xFF
		}), 0, ErrCorrupt},
		{"payload_len 错", mutate(func(b []byte) {
			binary.LittleEndian.PutUint32(b[trailerAt+12:trailerAt+16], PayloadSize-1)
		}), 0, ErrCorrupt},
		{"未知 version", mutate(func(b []byte) {
			binary.LittleEndian.PutUint16(b[trailerAt+4:trailerAt+6], Version+1)
		}), 0, ErrCorrupt},
		{"未知 kind", mutate(func(b []byte) {
			binary.LittleEndian.PutUint16(b[trailerAt+6:trailerAt+8], KindInt16+1)
		}), 0, ErrCorrupt},
		{"宽度错", mutate(func(b []byte) {
			binary.LittleEndian.PutUint16(b[trailerAt+8:trailerAt+10], 16)
		}), 0, ErrCorrupt},
		{"高度错", mutate(func(b []byte) {
			binary.LittleEndian.PutUint16(b[trailerAt+10:trailerAt+12], 12)
		}), 0, ErrCorrupt},
		{"尾部截断", base[:len(base)-1], 0, ErrNoTail},
		{"payload 起点不足", shortWithTrailer, 0, ErrCorrupt},
	}
	for _, tc := range cases {
		size := tc.size
		if size == 0 {
			size = int64(len(tc.data))
		}
		_, err := Parse(bytes.NewReader(tc.data), size)
		if !errors.Is(err, tc.want) {
			t.Errorf("%s: err = %v, 期望 %v", tc.name, err, tc.want)
		}
	}

	// 声明的文件长度大于实际可读数据，属于截断损坏。
	_, err := Parse(bytes.NewReader(base[:1000]), int64(len(base)))
	if !errors.Is(err, ErrCorrupt) {
		t.Errorf("读取器截断: err = %v, 期望 ErrCorrupt", err)
	}
}

func TestFlagValues(t *testing.T) {
	if FlagSTALE != 0x01 || FlagXFlip != 0x02 || FlagFrameSkew != 0x04 {
		t.Errorf("flags 常量 = 0x%02X/0x%02X/0x%02X", FlagSTALE, FlagXFlip, FlagFrameSkew)
	}
}
