package main

import (
	"context"
	"errors"
	"flag"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"

	"cthermal-tools/internal/uf2"
)

func executeUF2(ctx context.Context, args []string, out, errOut io.Writer) int {
	if out == nil {
		out = io.Discard
	}
	if errOut == nil {
		errOut = io.Discard
	}
	if uf2HelpRequested(args) {
		printUF2Usage(out)
		return 0
	}

	fs := flag.NewFlagSet("uf2", flag.ContinueOnError)
	fs.SetOutput(errOut)

	var outPath string
	fs.StringVar(&outPath, "o", "", "输出 .uf2 路径（默认与输入同名）")
	fs.StringVar(&outPath, "out", "", "输出 .uf2 路径（默认与输入同名）")
	baseText := fs.String("base", fmt.Sprintf("0x%08X", uf2.AppStart), "镜像起始地址")
	fs.Usage = func() { printUF2Usage(errOut) }

	if err := fs.Parse(uf2ReorderArgs(args)); err != nil {
		if errors.Is(err, flag.ErrHelp) {
			printUF2Usage(out)
			return 0
		}
		return 2
	}
	if fs.NArg() != 1 {
		fmt.Fprintln(errOut, "[错误] 需要且仅需要一个输入 .bin 文件")
		printUF2Usage(errOut)
		return 2
	}
	binPath := fs.Arg(0)

	if _, err := os.Stat(binPath); err != nil {
		fmt.Fprintf(errOut, "[错误] 找不到输入文件: %s\n", binPath)
		return 2
	}

	baseValue, err := strconv.ParseUint(*baseText, 0, 32)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] UF2 生成失败: 无效的基址 %q\n", *baseText)
		return 1
	}
	base := uint32(baseValue)

	if outPath == "" {
		outPath = strings.TrimSuffix(binPath, filepath.Ext(binPath)) + ".uf2"
	}

	blocks, err := uf2.BinFileToUF2File(binPath, outPath, base)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] UF2 生成失败: %v\n", err)
		return 1
	}

	fmt.Fprintf(out, "[完成] %s -> %s\n", binPath, outPath)
	fmt.Fprintf(out, "       基址 0x%08X，%d 块，共 %d 字节\n", base, blocks, int64(blocks)*uf2.BlockSize)
	return 0
}

func printUF2Usage(w io.Writer) {
	fmt.Fprintln(w, "用法: cthermal uf2 [-o|--out <path>] [--base 0x08010000] <input.bin>")
	fmt.Fprintln(w)
	fmt.Fprintln(w, "  -o, --out string")
	fmt.Fprintln(w, "        输出 .uf2 路径（默认与输入同名）")
	fmt.Fprintln(w, "  --base string")
	fmt.Fprintf(w, "        镜像起始地址（默认 0x%08X）\n", uf2.AppStart)
}

func uf2HelpRequested(args []string) bool {
	for i := 0; i < len(args); i++ {
		switch arg := args[i]; arg {
		case "--":
			return false
		case "-h", "--help":
			return true
		case "-o", "--out", "--base":
			i++
		}
	}
	return false
}

// uf2ReorderArgs 把标志提前，避免 Go flag 遇到位置参数后停止解析。
func uf2ReorderArgs(args []string) []string {
	var flags, positional []string
	for i := 0; i < len(args); i++ {
		arg := args[i]
		switch {
		case arg == "--":
			positional = append(positional, args[i+1:]...)
			return append(flags, positional...)
		case arg == "-o" || arg == "--out" || arg == "--base":
			flags = append(flags, arg)
			if i+1 < len(args) {
				i++
				flags = append(flags, args[i])
			}
		case strings.HasPrefix(arg, "-o=") || strings.HasPrefix(arg, "--out=") || strings.HasPrefix(arg, "--base="):
			flags = append(flags, arg)
		case strings.HasPrefix(arg, "-") && arg != "-":
			flags = append(flags, arg)
		default:
			positional = append(positional, arg)
		}
	}
	return append(flags, positional...)
}
