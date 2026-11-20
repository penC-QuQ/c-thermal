package main

import (
	"fmt"
	"image"
	"io"
	"strings"
)

const (
	asciiColumns = 80
	asciiRows    = 60
)

func renderANSIScreen(w io.Writer, img *image.RGBA, cols, rows int) error {
	if img == nil {
		return fmt.Errorf("屏幕图像为空")
	}
	if cols <= 0 || rows <= 0 {
		return fmt.Errorf("渲染尺寸无效: %dx%d", cols, rows)
	}

	bounds := img.Bounds()
	if bounds.Dx() <= 0 || bounds.Dy() <= 0 {
		return fmt.Errorf("屏幕图像尺寸无效: %dx%d", bounds.Dx(), bounds.Dy())
	}

	for y := 0; y < rows; y += 2 {
		var line strings.Builder
		line.Grow(cols * 40)
		for x := 0; x < cols; x++ {
			tr, tg, tb := samplePixel(img, x, y, cols, rows)
			br, bg, bb := tr, tg, tb
			if y+1 < rows {
				br, bg, bb = samplePixel(img, x, y+1, cols, rows)
			}
			fmt.Fprintf(&line, "\x1b[38;2;%d;%d;%dm\x1b[48;2;%d;%d;%dm▀", tr, tg, tb, br, bg, bb)
		}
		line.WriteString("\x1b[0m\n")
		if _, err := io.WriteString(w, line.String()); err != nil {
			return err
		}
	}
	return nil
}

func samplePixel(img *image.RGBA, x, y, cols, rows int) (uint8, uint8, uint8) {
	bounds := img.Bounds()
	sx := bounds.Min.X + x*bounds.Dx()/cols
	sy := bounds.Min.Y + y*bounds.Dy()/rows
	c := img.RGBAAt(sx, sy)
	return c.R, c.G, c.B
}
