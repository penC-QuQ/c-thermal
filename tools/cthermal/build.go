package main

import (
	"context"
	"fmt"
	"io"

	"cthermal-tools/internal/keil"
)

type buildOptions struct {
	rebuild       bool
	project       string
	uv4Path       string
	allowWarnings bool
	repo          string
}

func buildFlagDefs(opts *buildOptions) []*flagDef {
	return []*flagDef{
		{name: "rebuild", help: "使用 -r 全量重新编译", set: boolFlag(&opts.rebuild)},
		{name: "project", takesValue: true, meta: "app|bootloader|all", help: "编译目标（默认 app；all 先 Bootloader 后 App）", set: choiceFlag(&opts.project, "app", "bootloader", "all")},
		{name: "uv4-path", takesValue: true, meta: "PATH", help: "Keil UV4.exe 路径", set: stringFlag(&opts.uv4Path)},
		{name: "allow-warnings", help: "允许编译存在 Warning 时仍返回 0", set: boolFlag(&opts.allowWarnings)},
		{name: "repo", takesValue: true, meta: "PATH", help: "固件仓库根目录（默认自动查找）", set: stringFlag(&opts.repo)},
	}
}

func executeBuild(ctx context.Context, args []string, out, errOut io.Writer) int {
	opts := buildOptions{project: "app", uv4Path: keil.DefaultUV4Path}
	cmd := &command{
		name:  "build",
		usage: "[options]",
		brief: "使用 Keil UV4 编译工程并输出精简摘要",
		flags: buildFlagDefs(&opts),
	}
	pos, code, ok := parseCommand(cmd, args, out, errOut)
	if !ok {
		return code
	}
	if code := rejectPositionals(pos, errOut); code != 0 {
		return code
	}
	return doBuild(ctx, opts, out, errOut)
}

func doBuild(ctx context.Context, opts buildOptions, out, errOut io.Writer) int {
	repoRoot, err := keil.ResolveRepoRoot(opts.repo)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return 2
	}

	names := []string{opts.project}
	if opts.project == "all" {
		names = []string{"bootloader", "app"}
	}

	worst := 0
	for _, name := range names {
		projectPath, buildLog, _, err := keil.ProjectPaths(repoRoot, name)
		if err != nil {
			fmt.Fprintf(errOut, "[错误] %v\n", err)
			return 2
		}
		fmt.Fprintf(out, "\n[build] 工程: %s -> %s\n", name, projectPath)
		_, rc := keil.BuildProject(ctx, opts.uv4Path, repoRoot, projectPath, buildLog, opts.rebuild, opts.allowWarnings, out, errOut)
		if rc != 0 {
			worst = rc
			if opts.project == "all" {
				fmt.Fprintf(errOut, "[build] 工程 %s 编译失败，继续编译其余工程。\n", name)
			}
		}
	}
	return worst
}
