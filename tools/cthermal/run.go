package main

import (
	"context"
	"fmt"
	"io"

	"cthermal-tools/internal/keil"
)

type runOptions struct {
	skipBuild     bool
	project       string
	uv4Path       string
	rebuild       bool
	allowWarnings bool
	repo          string
	backend       string
	uf2           string
	monitor       monitorOptions
}

func runFlagDefs(opts *runOptions) []*flagDef {
	defs := []*flagDef{
		{name: "skip-build", help: "跳过编译，直接烧录并监视", set: boolFlag(&opts.skipBuild)},
		{name: "project", takesValue: true, meta: "app|bootloader|all", help: "编译目标（默认 app；all 先 Bootloader 后 App）", set: choiceFlag(&opts.project, "app", "bootloader", "all")},
		{name: "uv4-path", takesValue: true, meta: "PATH", help: "Keil UV4.exe 路径", set: stringFlag(&opts.uv4Path)},
		{name: "rebuild", help: "使用 -r 全量重新编译", set: boolFlag(&opts.rebuild)},
		{name: "allow-warnings", help: "允许编译存在 Warning 时仍返回 0", set: boolFlag(&opts.allowWarnings)},
		{name: "repo", takesValue: true, meta: "PATH", help: "固件仓库根目录（默认自动查找）", set: stringFlag(&opts.repo)},
		{name: "backend", takesValue: true, meta: "uv4|usb", help: "烧录后端（默认 uv4）", set: choiceFlag(&opts.backend, "uv4", "usb")},
		{name: "uf2", takesValue: true, meta: "PATH", help: "USB 后端直接使用现成 .uf2", set: stringFlag(&opts.uf2)},
	}
	return append(defs, monitorFlagDefs(&opts.monitor)...)
}

func executeRun(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := runOptions{
		project: "app",
		uv4Path: keil.DefaultUV4Path,
		backend: "uv4",
		monitor: monitorOptions{baud: 115200, duration: 5.0},
	}
	cmd := &command{
		name:  "run",
		usage: "[options]",
		brief: "一键执行 build -> flash -> monitor",
		flags: runFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}

	if opts.skipBuild {
		fmt.Fprintln(out, "[run] 已跳过编译阶段 (--skip-build).")
	} else {
		buildOpts := buildOptions{
			rebuild:       opts.rebuild,
			project:       opts.project,
			uv4Path:       opts.uv4Path,
			allowWarnings: opts.allowWarnings,
			repo:          opts.repo,
		}
		if rc := doBuild(ctx, buildOpts, out, errOut); rc != 0 {
			fmt.Fprintln(errOut, "[run] 编译阶段失败，中止后续烧录与监视。")
			return rc
		}
	}

	flashProject := "app"
	if opts.project == "bootloader" {
		flashProject = "bootloader"
	}
	flashOpts := flashOptions{
		backend: opts.backend,
		project: flashProject,
		uv4Path: opts.uv4Path,
		uf2:     opts.uf2,
		repo:    opts.repo,
	}
	if rc := doFlash(ctx, flashOpts, out, errOut); rc != 0 {
		fmt.Fprintln(errOut, "[run] 烧录阶段失败，中止串口监视。")
		return rc
	}

	return doMonitor(ctx, opts.monitor, out, errOut)
}
