package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"strings"

	"cthermal-tools/internal/photo"
)

type photoOptions struct {
	output string
}

func photoFlagDefs(opts *photoOptions) []*flagDef {
	return []*flagDef{
		{name: "output", aliases: []string{"o"}, takesValue: true, meta: "PATH", help: "把温度矩阵导出为 CSV", set: stringFlag(&opts.output)},
	}
}

// executePhoto 解析 BMP 尾部温度数据，可选导出 CSV。
func executePhoto(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := photoOptions{}
	cmd := &command{
		name:  "photo",
		usage: "<文件.bmp> [-o out.csv]",
		brief: "解析照片尾部温度数据并导出 CSV",
		flags: photoFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if len(pos) != 1 {
		fmt.Fprintln(errOut, "[错误] 需要且仅需要一个 BMP 文件")
		cmd.printHelp(errOut)
		return 2
	}

	path := pos[0]
	if _, err := os.Stat(path); err != nil {
		if errors.Is(err, os.ErrNotExist) {
			fmt.Fprintf(errOut, "[错误] 找不到输入文件: %s\n", path)
		} else {
			fmt.Fprintf(errOut, "[错误] 无法访问输入文件: %v\n", err)
		}
		return 2
	}

	meta, err := photo.ParseFile(path)
	if err != nil {
		switch {
		case errors.Is(err, photo.ErrNoTail):
			fmt.Fprintf(out, "%s: 无温度数据（普通 BMP）\n", path)
			return 2
		case errors.Is(err, photo.ErrCorrupt):
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 1
		default:
			fmt.Fprintf(errOut, "[错误] 读取照片失败: %v\n", err)
			return 1
		}
	}

	fmt.Fprintf(out, "[photo] %s\n", path)
	fmt.Fprintf(out, "  尺寸    : %d x %d\n", meta.Width, meta.Height)
	fmt.Fprintf(out, "  seq     : %d\n", meta.Seq)
	fmt.Fprintf(out, "  Ta raw  : %.2f °C\n", float64(meta.TaRaw)/100)
	fmt.Fprintf(out, "  Ta used : %.2f °C\n", float64(meta.TaUsed)/100)
	fmt.Fprintf(out, "  量程    : %.2f .. %.2f °C\n", float64(meta.ScaleMin)/100, float64(meta.ScaleMax)/100)
	fmt.Fprintf(out, "  palette : %s\n", photoPaletteLabel(meta.Palette))
	fmt.Fprintf(out, "  flags   : %s (0x%04X)\n", photoFlagsLabel(meta.Flags), meta.Flags)
	fmt.Fprintf(out, "  CRC32   : 通过 (0x%08X)\n", meta.CRC)

	if opts.output != "" {
		if err := writePhotoCSV(meta, opts.output); err != nil {
			fmt.Fprintf(errOut, "[错误] 写入 CSV 失败: %v\n", err)
			return 1
		}
		fmt.Fprintf(out, "[photo] CSV 已导出: %s（%d 行）\n", opts.output, int(meta.Width)*int(meta.Height))
	}
	return 0
}

func writePhotoCSV(meta *photo.Meta, path string) error {
	f, err := os.Create(path)
	if err != nil {
		return err
	}
	if err := meta.WriteCSV(f); err != nil {
		f.Close()
		return err
	}
	return f.Close()
}

func photoPaletteLabel(palette uint16) string {
	switch palette {
	case 0:
		return "铁红 (iron)"
	case 1:
		return "彩虹 (rainbow)"
	case 2:
		return "白热 (white hot)"
	case 3:
		return "黑热 (black hot)"
	default:
		return fmt.Sprintf("未知 (%d)", palette)
	}
}

func photoFlagsLabel(flags uint16) string {
	names := make([]string, 0, 3)
	if flags&photo.FlagSTALE != 0 {
		names = append(names, "STALE")
	}
	if flags&photo.FlagXFlip != 0 {
		names = append(names, "XFLIP")
	}
	if flags&photo.FlagFrameSkew != 0 {
		names = append(names, "FRAME_SKEW")
	}
	if len(names) == 0 {
		return "无"
	}
	return strings.Join(names, "|")
}
