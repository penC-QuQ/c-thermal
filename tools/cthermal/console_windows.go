//go:build windows

package main

import (
	"io"
	"os"
	"unicode/utf8"

	"golang.org/x/sys/windows"
)

const consoleWriteChunk = 4096

type consoleWriter struct {
	handle windows.Handle
}

// consoleOutput 在标准输出为控制台时改用 WriteConsoleW，避免代码页导致中文乱码。
func consoleOutput(f *os.File) io.Writer {
	handle := windows.Handle(f.Fd())
	var mode uint32
	if err := windows.GetConsoleMode(handle, &mode); err != nil {
		return f
	}
	return consoleWriter{handle: handle}
}

func (w consoleWriter) Write(p []byte) (int, error) {
	total := 0
	for len(p) > 0 {
		buf := make([]uint16, 0, consoleWriteChunk+1)
		consumed := 0
		for consumed < len(p) && len(buf) < consoleWriteChunk {
			r, size := utf8.DecodeRune(p[consumed:])
			if r >= 0x10000 {
				r -= 0x10000
				buf = append(buf, uint16(0xD800+(r>>10)), uint16(0xDC00+(r&0x3FF)))
			} else {
				buf = append(buf, uint16(r))
			}
			consumed += size
		}

		var written uint32
		if err := windows.WriteConsole(w.handle, &buf[0], uint32(len(buf)), &written, nil); err != nil {
			return total, err
		}
		if int(written) < len(buf) {
			n := utf8BytesForUTF16(p[:consumed], int(written))
			if n == 0 {
				return total, io.ErrShortWrite
			}
			total += n
			p = p[n:]
			continue
		}
		total += consumed
		p = p[consumed:]
	}
	return total, nil
}

func utf8BytesForUTF16(p []byte, units int) int {
	used := 0
	n := 0
	for used < units && n < len(p) {
		r, size := utf8.DecodeRune(p[n:])
		width := 1
		if r >= 0x10000 {
			width = 2
		}
		if used+width > units {
			break
		}
		used += width
		n += size
	}
	return n
}
