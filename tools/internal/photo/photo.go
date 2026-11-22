package photo

import (
	"bufio"
	"encoding/binary"
	"errors"
	"fmt"
	"hash/crc32"
	"io"
	"os"
	"strconv"
)

const (
	Magic      = "CTH1"
	Version    = 1
	KindInt16  = 1
	TempWidth  = 32
	TempHeight = 24

	PayloadSize   = TempWidth * TempHeight * 2
	TrailerSize   = 40
	BMPHeaderSize = 54
	MinFileSize   = BMPHeaderSize + PayloadSize + TrailerSize

	InvalidTemp int16 = -32768

	FlagSTALE     uint16 = 0x01
	FlagXFlip     uint16 = 0x02
	FlagFrameSkew uint16 = 0x04
)

var (
	ErrNoTail  = errors.New("照片末尾没有 CTH1 温度数据")
	ErrCorrupt = errors.New("CTH1 温度数据损坏")
)

type Meta struct {
	Version         uint16
	Kind            uint16
	Width           uint16
	Height          uint16
	PayloadLen      uint32
	CRC             uint32
	Seq             uint32
	TaRaw           int16
	TaUsed          int16
	ScaleMin        int16
	ScaleMax        int16
	Palette         uint16
	Flags           uint16
	EmissivityX1000 uint16
	Temps           []int16
}

// ParseFile 打开照片文件并解析尾部温度数据。
func ParseFile(path string) (*Meta, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer f.Close()

	info, err := f.Stat()
	if err != nil {
		return nil, err
	}
	return Parse(f, info.Size())
}

// Parse 从文件末尾解析 40 字节 trailer 与 1536 字节温度载荷。
func Parse(r io.ReaderAt, size int64) (*Meta, error) {
	if r == nil {
		return nil, fmt.Errorf("%w: 读取器为空", ErrCorrupt)
	}
	if size < TrailerSize {
		return nil, fmt.Errorf("%w: 文件只有 %d 字节", ErrNoTail, size)
	}

	trailer := make([]byte, TrailerSize)
	if _, err := r.ReadAt(trailer, size-TrailerSize); err != nil {
		return nil, fmt.Errorf("%w: 读取 trailer 失败: %v", ErrCorrupt, err)
	}
	if string(trailer[:4]) != Magic {
		return nil, fmt.Errorf("%w: 文件末尾不是 %s 标记", ErrNoTail, Magic)
	}
	if size < MinFileSize {
		return nil, fmt.Errorf("%w: 文件 %d 字节，至少需要 %d 字节", ErrCorrupt, size, MinFileSize)
	}

	meta := &Meta{
		Version:         binary.LittleEndian.Uint16(trailer[4:6]),
		Kind:            binary.LittleEndian.Uint16(trailer[6:8]),
		Width:           binary.LittleEndian.Uint16(trailer[8:10]),
		Height:          binary.LittleEndian.Uint16(trailer[10:12]),
		PayloadLen:      binary.LittleEndian.Uint32(trailer[12:16]),
		CRC:             binary.LittleEndian.Uint32(trailer[16:20]),
		Seq:             binary.LittleEndian.Uint32(trailer[20:24]),
		TaRaw:           int16(binary.LittleEndian.Uint16(trailer[24:26])),
		TaUsed:          int16(binary.LittleEndian.Uint16(trailer[26:28])),
		ScaleMin:        int16(binary.LittleEndian.Uint16(trailer[28:30])),
		ScaleMax:        int16(binary.LittleEndian.Uint16(trailer[30:32])),
		Palette:         binary.LittleEndian.Uint16(trailer[32:34]),
		Flags:           binary.LittleEndian.Uint16(trailer[34:36]),
		EmissivityX1000: binary.LittleEndian.Uint16(trailer[36:38]),
	}

	if meta.Version != Version {
		return nil, fmt.Errorf("%w: 版本 %d 不受支持", ErrCorrupt, meta.Version)
	}
	if meta.Kind != KindInt16 {
		return nil, fmt.Errorf("%w: 数据类型 %d 不受支持", ErrCorrupt, meta.Kind)
	}
	if meta.Width != TempWidth || meta.Height != TempHeight {
		return nil, fmt.Errorf("%w: 尺寸 %dx%d 应为 %dx%d", ErrCorrupt, meta.Width, meta.Height, TempWidth, TempHeight)
	}
	if meta.PayloadLen != PayloadSize {
		return nil, fmt.Errorf("%w: 载荷长度 %d 应为 %d", ErrCorrupt, meta.PayloadLen, PayloadSize)
	}

	payloadStart := size - TrailerSize - PayloadSize
	if payloadStart < BMPHeaderSize {
		return nil, fmt.Errorf("%w: 文件 %d 字节，不足以容纳 BMP 与温度数据", ErrCorrupt, size)
	}

	payload := make([]byte, PayloadSize)
	if _, err := r.ReadAt(payload, payloadStart); err != nil {
		return nil, fmt.Errorf("%w: 读取温度载荷失败: %v", ErrCorrupt, err)
	}
	if actual := crc32.ChecksumIEEE(payload); actual != meta.CRC {
		return nil, fmt.Errorf("%w: CRC32 不匹配（记录 0x%08X，实际 0x%08X）", ErrCorrupt, meta.CRC, actual)
	}

	meta.Temps = make([]int16, TempWidth*TempHeight)
	for i := range meta.Temps {
		meta.Temps[i] = int16(binary.LittleEndian.Uint16(payload[i*2 : i*2+2]))
	}
	return meta, nil
}

// TempAt 返回第 row 行第 col 列的温度（°C），无效像素返回 false。
func (m *Meta) TempAt(col, row int) (float64, bool) {
	if m == nil || col < 0 || row < 0 || col >= int(m.Width) || row >= int(m.Height) {
		return 0, false
	}
	index := row*int(m.Width) + col
	if index >= len(m.Temps) {
		return 0, false
	}
	raw := m.Temps[index]
	if raw == InvalidTemp {
		return 0, false
	}
	return float64(raw) / 100, true
}

// WriteCSV 按 row,col,temp_c 表头输出 24 行 × 32 列温度，无效像素留空。
func (m *Meta) WriteCSV(w io.Writer) error {
	if m == nil {
		return errors.New("photo: 温度数据为空")
	}
	width, height := int(m.Width), int(m.Height)
	if width <= 0 || height <= 0 || len(m.Temps) < width*height {
		return fmt.Errorf("photo: 温度矩阵不完整（%dx%d，%d 个采样）", width, height, len(m.Temps))
	}

	bw := bufio.NewWriter(w)
	if _, err := bw.WriteString("row,col,temp_c\n"); err != nil {
		return err
	}

	var line []byte
	for row := 0; row < height; row++ {
		for col := 0; col < width; col++ {
			line = line[:0]
			line = strconv.AppendInt(line, int64(row), 10)
			line = append(line, ',')
			line = strconv.AppendInt(line, int64(col), 10)
			line = append(line, ',')
			if raw := m.Temps[row*width+col]; raw != InvalidTemp {
				line = strconv.AppendFloat(line, float64(raw)/100, 'f', 2, 64)
			}
			line = append(line, '\n')
			if _, err := bw.Write(line); err != nil {
				return err
			}
		}
	}
	return bw.Flush()
}
