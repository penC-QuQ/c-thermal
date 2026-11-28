package main

import (
	"context"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"time"

	"cthermal-tools/internal/keil"
	"cthermal-tools/internal/uf2"
)

const (
	uf2MountTimeout  = 20 * time.Second
	uf2ReturnTimeout = 30 * time.Second
)

type flashOptions struct {
	backend string
	project string
	uv4Path string
	uf2     string
	repo    string
}

func flashFlagDefs(opts *flashOptions) []*flagDef {
	return []*flagDef{
		{name: "backend", takesValue: true, meta: "uv4|usb", help: "烧录后端（默认 uv4；usb = UF2 拖拽升级）", set: choiceFlag(&opts.backend, "uv4", "usb")},
		{name: "project", takesValue: true, meta: "app|bootloader", help: "uv4 烧录的工程（默认 app）", set: choiceFlag(&opts.project, "app", "bootloader")},
		{name: "uv4-path", takesValue: true, meta: "PATH", help: "Keil UV4.exe 路径", set: stringFlag(&opts.uv4Path)},
		{name: "uf2", takesValue: true, meta: "PATH", help: "USB 后端直接使用现成 .uf2（省略时自动编译 App 并生成）", set: stringFlag(&opts.uf2)},
		{name: "repo", takesValue: true, meta: "PATH", help: "固件仓库根目录（默认自动查找）", set: stringFlag(&opts.repo)},
	}
}

func executeFlash(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := flashOptions{backend: "uv4", project: "app", uv4Path: keil.DefaultUV4Path}
	cmd := &command{
		name:  "flash",
		usage: "[options]",
		brief: "烧录固件至目标板（UV4 或 UF2）",
		flags: flashFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	return doFlash(ctx, opts, out, errOut)
}

func doFlash(ctx context.Context, opts flashOptions, out, errOut io.Writer) int {
	switch opts.backend {
	case "uv4":
		repoRoot, err := keil.ResolveRepoRoot(opts.repo)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 2
		}
		_, rc := keil.FlashUV4(ctx, opts.uv4Path, repoRoot, opts.project, out, errOut)
		if ctx.Err() != nil {
			return 130
		}
		return rc
	case "usb":
		return doFlashUSB(ctx, opts, out, errOut)
	default:
		fmt.Fprintf(errOut, "[错误] 未知烧录后端: %s\n", opts.backend)
		return 2
	}
}

func doFlashUSB(ctx context.Context, opts flashOptions, out, errOut io.Writer) int {
	if opts.project == "bootloader" {
		fmt.Fprintln(errOut, "[错误] Bootloader 自身只能通过 UV4/SWD 更新，USB 后端只支持 App。")
		return 2
	}

	var uf2Path string
	if strings.TrimSpace(opts.uf2) != "" {
		path, err := filepath.Abs(opts.uf2)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] 解析 UF2 路径失败: %v\n", err)
			return 2
		}
		if _, err := os.Stat(path); err != nil {
			fmt.Fprintf(errOut, "[错误] 指定的 UF2 文件不存在: %s\n", path)
			return 2
		}
		uf2Path = path
		fmt.Fprintf(out, "[usb] 使用现成 UF2: %s\n", uf2Path)
	} else {
		repoRoot, err := keil.ResolveRepoRoot(opts.repo)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 2
		}
		generated, rc := buildAppUF2(ctx, opts.uv4Path, repoRoot, out, errOut)
		if rc != 0 {
			return rc
		}
		uf2Path = generated
	}

	info, err := uf2.FlashUF2File(ctx, uf2Path, uf2.FlashOptions{
		VolumeLabel:   uf2.DefaultVolumeLabel,
		MountTimeout:  uf2MountTimeout,
		ReturnTimeout: uf2ReturnTimeout,
		Log: func(line string) {
			fmt.Fprintf(out, "[usb] %s\n", line)
		},
	})
	if err != nil {
		if ctx.Err() != nil {
			fmt.Fprintln(errOut, "[usb] UF2 升级已取消。")
			return 130
		}
		fmt.Fprintf(errOut, "[错误] UF2 升级失败: %v\n", err)
		if strings.Contains(err.Error(), "UF2 盘") || strings.Contains(err.Error(), "App 未在") {
			printManualUF2Steps(out)
		}
		return 1
	}

	fmt.Fprintf(out, "[usb] 升级完成，App 已恢复: %dx%d, 版本 v%s\n", info.Width, info.Height, info.Version())
	return 0
}

func buildAppUF2(ctx context.Context, uv4Path, repoRoot string, out, errOut io.Writer) (string, int) {
	projectPath, buildLog, _, err := keil.ProjectPaths(repoRoot, "app")
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return "", 2
	}

	fmt.Fprintf(out, "[usb] 编译 App 工程: %s\n", projectPath)
	if _, rc := keil.BuildProject(ctx, uv4Path, repoRoot, projectPath, buildLog, false, false, out, errOut); rc != 0 {
		fmt.Fprintln(errOut, "[usb] App 编译失败，无法生成 UF2。")
		return "", 2
	}

	objects := filepath.Join(repoRoot, "mdk_v5", "objects")
	axfPath := filepath.Join(objects, "thermal_camera.axf")
	binPath := filepath.Join(objects, "thermal_camera.bin")
	uf2Path := filepath.Join(objects, "thermal_camera.uf2")

	fmt.Fprintf(out, "[usb] 生成 bin: %s\n", binPath)
	if err := keil.ExportBin(ctx, uv4Path, repoRoot, axfPath, binPath); err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return "", 2
	}

	blocks, err := uf2.BinFileToUF2File(binPath, uf2Path, uf2.AppStart)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return "", 2
	}
	fmt.Fprintf(out, "[usb] 已生成 %s（%d 块）\n", uf2Path, blocks)
	return uf2Path, 0
}

func printManualUF2Steps(out io.Writer) {
	fmt.Fprintln(out)
	fmt.Fprintln(out, "[提示] 未检测到 C-THERMAL 盘，请手动进入 UF2 模式：")
	fmt.Fprintln(out, "  1. 长按电源键关机")
	fmt.Fprintln(out, "  2. 按住滚轮中键不松")
	fmt.Fprintln(out, "  3. 长按电源键约 2 秒开机")
	fmt.Fprintln(out, "  4. 出现 C-THERMAL 盘后松开中键")
}
