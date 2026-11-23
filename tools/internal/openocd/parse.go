package openocd

import (
	"fmt"
	"strconv"
	"strings"
)

// parseMDB 解析 mdb 应答：每行 "0xADDR: b0 b1 ..."，可能多行。
func parseMDB(text string) ([]byte, error) {
	var out []byte
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}
		i := strings.Index(line, ":")
		if i < 0 {
			return nil, fmt.Errorf("缺少冒号: %q", line)
		}
		for _, f := range strings.Fields(line[i+1:]) {
			f = strings.TrimPrefix(f, "0x")
			v, err := strconv.ParseUint(f, 16, 8)
			if err != nil {
				return nil, fmt.Errorf("非法字节 %q: %w", f, err)
			}
			out = append(out, byte(v))
		}
	}
	return out, nil
}

// parseMDW 解析 mdw 应答：每行 "0xADDR: w0 w1 ..."，可能多行。
func parseMDW(text string) ([]uint32, error) {
	var out []uint32
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}
		i := strings.Index(line, ":")
		if i < 0 {
			return nil, fmt.Errorf("缺少冒号: %q", line)
		}
		for _, f := range strings.Fields(line[i+1:]) {
			f = strings.TrimPrefix(f, "0x")
			v, err := strconv.ParseUint(f, 16, 32)
			if err != nil {
				return nil, fmt.Errorf("非法字 %q: %w", f, err)
			}
			out = append(out, uint32(v))
		}
	}
	return out, nil
}

// ReadWords 用 mdw 批量读取 32 位字。
func (s *Server) ReadWords(addr uint64, n int) ([]uint32, error) {
	if n <= 0 {
		return nil, nil
	}
	text, err := s.Command(fmt.Sprintf("mdw 0x%08x %d", addr, n))
	if err != nil {
		return nil, fmt.Errorf("读内存 0x%08x 失败: %w", addr, err)
	}
	words, err := parseMDW(text)
	if err != nil {
		return nil, fmt.Errorf("解析 mdw 应答失败: %w", err)
	}
	if len(words) < n {
		return nil, fmt.Errorf("mdw 返回字数不足: 期望 %d，实际 %d", n, len(words))
	}
	return words[:n], nil
}

// WriteU32 写一个 32 位字。
func (s *Server) WriteU32(addr uint64, v uint32) error {
	_, err := s.Command(fmt.Sprintf("mww 0x%08x 0x%08x", addr, v))
	return err
}
