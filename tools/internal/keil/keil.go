package keil

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"
)

const (
	DefaultUV4Path = "C:\\Program Files\\Keil_v5\\UV4\\UV4.exe"

	buildTimeout  = 180 * time.Second
	flashTimeout  = 60 * time.Second
	flashGrace    = 2 * time.Second
	flashPollTick = 200 * time.Millisecond
	stopWait      = 3 * time.Second
)

var (
	buildDiagRE    = regexp.MustCompile(`(?i)\b(?:fatal\s+)?(?:error|warning)\s*:`)
	buildSizeRE    = regexp.MustCompile(`Program Size:\s*Code=\d+\s+RO-data=\d+\s+RW-data=\d+\s+ZI-data=\d+`)
	buildSummaryRE = regexp.MustCompile(`(\d+)\s+Error\(s\),\s*(\d+)\s+Warning\(s\)`)
	buildTimeRE    = regexp.MustCompile(`Build Time Elapsed:\s*.+`)

	flashErrorMarkers = []string{
		"Error:",
		"Flash Download failed",
		"Cannot Load",
		"Cannot Write to RAM",
		"Erase Failed",
		"Programming Failed",
		"Verify Failed",
		"No ULINK",
		"RDDI-DAP Error",
		"Could not stop",
		"No Cortex-M",
	}
)

type BuildSummary struct {
	Diagnostics []string
	SizeLine    string
	SummaryLine string
	TimeLine    string
	Errors      int
	Warnings    int
	HasSummary  bool
}

type FlashSummary struct {
	Lines    []string
	HasOK    bool
	HasError bool
}

// ResolveRepoRoot 定位包含 mdk_v5/thermal_camera.uvprojx 的固件仓库根目录。
func ResolveRepoRoot(explicit string) (string, error) {
	marker := filepath.Join("mdk_v5", "thermal_camera.uvprojx")
	if strings.TrimSpace(explicit) != "" {
		root, err := filepath.Abs(explicit)
		if err != nil {
			return "", fmt.Errorf("解析固件仓库路径失败: %w", err)
		}
		if hasRepoMarker(root, marker) {
			return root, nil
		}
		return "", fmt.Errorf("固件仓库缺少 %s: %s", marker, root)
	}

	cwd, err := os.Getwd()
	if err != nil {
		return "", fmt.Errorf("获取当前工作目录失败: %w", err)
	}

	for dir := cwd; ; {
		if hasRepoMarker(dir, marker) {
			return dir, nil
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			break
		}
		dir = parent
	}

	for dir := cwd; ; {
		sibling := filepath.Join(filepath.Dir(dir), "c-thermal")
		if hasRepoMarker(sibling, marker) {
			return sibling, nil
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			break
		}
		dir = parent
	}

	return "", fmt.Errorf("未找到固件仓库 %s", marker)
}

func hasRepoMarker(root, marker string) bool {
	info, err := os.Stat(filepath.Join(root, marker))
	return err == nil && !info.IsDir()
}

// ProjectPaths 返回 Keil 工程、编译日志与烧录日志的路径。
func ProjectPaths(repoRoot, project string) (uvprojx, buildLog, flashLog string, err error) {
	switch strings.ToLower(strings.TrimSpace(project)) {
	case "app":
		dir := filepath.Join(repoRoot, "mdk_v5")
		return filepath.Join(dir, "thermal_camera.uvprojx"),
			filepath.Join(dir, "build_log.txt"),
			filepath.Join(dir, "flash_log.txt"), nil
	case "bootloader":
		dir := filepath.Join(repoRoot, "bootloader", "mdk_v5")
		return filepath.Join(dir, "bootloader.uvprojx"),
			filepath.Join(dir, "build_log.txt"),
			filepath.Join(dir, "flash_log.txt"), nil
	default:
		return "", "", "", fmt.Errorf("未知工程 %q: 仅支持 app 或 bootloader", project)
	}
}

// FindFromelf 查找 Keil 安装目录下的 fromelf.exe。
func FindFromelf(uv4Path string) (string, bool) {
	base := filepath.Dir(filepath.Dir(uv4Path))
	candidates := []string{
		filepath.Join(base, "ARM", "ARMCLANG", "bin", "fromelf.exe"),
		filepath.Join(base, "ARM", "ARMCC", "bin", "fromelf.exe"),
	}
	for _, candidate := range candidates {
		info, err := os.Stat(candidate)
		if err == nil && !info.IsDir() {
			return candidate, true
		}
	}
	return "", false
}

// ParseBuildLog 提取编译诊断、Program Size、耗时与错误告警统计。
func ParseBuildLog(text string) BuildSummary {
	var summary BuildSummary
	for _, raw := range strings.Split(text, "\n") {
		line := strings.TrimRightFunc(raw, unicode.IsSpace)
		if match := buildSummaryRE.FindStringSubmatch(line); match != nil {
			summary.Errors, _ = strconv.Atoi(match[1])
			summary.Warnings, _ = strconv.Atoi(match[2])
			summary.SummaryLine = strings.TrimSpace(line)
			summary.HasSummary = true
			continue
		}

		if buildSizeRE.MatchString(line) {
			summary.SizeLine = strings.TrimSpace(line)
		} else if buildTimeRE.MatchString(line) {
			summary.TimeLine = strings.TrimSpace(line)
		}

		if buildDiagRE.MatchString(line) {
			summary.Diagnostics = append(summary.Diagnostics, line)
		}
	}
	return summary
}

// BuildProject 调用 UV4 编译工程并解析日志，返回码规则与 cthermal.py 一致。
func BuildProject(ctx context.Context, uv4Path, repoRoot, projectPath, logPath string, rebuild, allowWarnings bool, out, errOut io.Writer) (BuildSummary, int) {
	out = normalizeWriter(out)
	errOut = normalizeWriter(errOut)
	if ctx == nil {
		ctx = context.Background()
	}

	if _, err := os.Stat(uv4Path); err != nil {
		fmt.Fprintf(errOut, "[错误] 未找到 Keil UV4.exe: %s\n", uv4Path)
		fmt.Fprintln(errOut, "可通过 --uv4-path 参数指定正确的 UV4.exe 路径。")
		return BuildSummary{}, 2
	}
	if _, err := os.Stat(projectPath); err != nil {
		fmt.Fprintf(errOut, "[错误] 未找到 Keil 工程文件: %s\n", projectPath)
		return BuildSummary{}, 2
	}

	buildFlag := "-b"
	if rebuild {
		buildFlag = "-r"
	}
	args := []string{buildFlag, projectPath, "-j0", "-o", logPath}
	fmt.Fprintf(out, "[exec] %s\n", strings.Join(append([]string{uv4Path}, args...), " "))

	runCtx, cancel := context.WithTimeout(ctx, buildTimeout)
	defer cancel()

	cmd := exec.CommandContext(runCtx, uv4Path, args...)
	cmd.Dir = repoRoot
	cmd.Stdout = out
	cmd.Stderr = errOut

	runErr := cmd.Run()
	if runErr != nil {
		if runCtx.Err() == context.DeadlineExceeded {
			fmt.Fprintln(errOut, "[错误] UV4.exe 执行超时（>180s），可能存在模态弹窗阻塞或硬件访问受限。")
			fmt.Fprintln(errOut, "请检查调试器连接、目标板供电，或在非沙盒权限下运行。")
			return BuildSummary{}, 2
		}
		if runCtx.Err() == context.Canceled {
			fmt.Fprintln(errOut, "[错误] UV4.exe 执行已取消。")
			return BuildSummary{}, 2
		}
		var exitErr *exec.ExitError
		if !errors.As(runErr, &exitErr) {
			fmt.Fprintf(errOut, "[错误] 启动 UV4.exe 失败: %v\n", runErr)
			return BuildSummary{}, 2
		}
	}

	rc := commandExitCode(runErr)
	if _, err := os.Stat(logPath); err != nil {
		fmt.Fprintf(errOut, "[错误] 未生成编译日志: %s (UV4 退出码: %d)\n", logPath, rc)
		if rc != 0 {
			return BuildSummary{}, rc
		}
		return BuildSummary{}, 2
	}

	text, err := readTextCompat(logPath)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 读取编译日志失败: %v\n", err)
		if rc != 0 {
			return BuildSummary{}, rc
		}
		return BuildSummary{}, 2
	}

	summary := ParseBuildLog(text)
	fmt.Fprintf(out, "\n=== 编译结果摘要 (%s) ===\n", filepath.Base(projectPath))
	if len(summary.Diagnostics) > 0 {
		fmt.Fprintf(out, "[诊断信息] 共 %d 条:\n", len(summary.Diagnostics))
		for _, item := range summary.Diagnostics {
			fmt.Fprintf(out, "  %s\n", item)
		}
	}
	if summary.SizeLine != "" {
		fmt.Fprintf(out, "  %s\n", summary.SizeLine)
	}
	if summary.SummaryLine != "" {
		fmt.Fprintf(out, "  %s\n", summary.SummaryLine)
	} else {
		fmt.Fprintf(out, "  [警告] 未在日志中匹配到 Error(s)/Warning(s) 统计行 (UV4 退出码: %d)\n", rc)
	}
	if summary.TimeLine != "" {
		fmt.Fprintf(out, "  %s\n", summary.TimeLine)
	}

	if summary.HasSummary {
		if summary.Errors > 0 {
			if rc >= 2 {
				return summary, rc
			}
			return summary, 2
		}
		if summary.Warnings > 0 && !allowWarnings {
			fmt.Fprintln(errOut, "[失败] 存在编译警告（可使用 --allow-warnings 放宽限制）。")
			if rc != 0 {
				return summary, rc
			}
			return summary, 1
		}
		if rc >= 2 {
			return summary, rc
		}
		return summary, 0
	}

	if rc == 0 {
		return summary, 0
	}
	if rc == 1 && allowWarnings {
		return summary, 0
	}
	return summary, rc
}

// ExportBin 调用 fromelf 将 axf 转换为 bin。
func ExportBin(ctx context.Context, uv4Path, repoRoot, axfPath, binPath string) error {
	if ctx == nil {
		ctx = context.Background()
	}
	fromelf, ok := FindFromelf(uv4Path)
	if !ok {
		return fmt.Errorf("未找到 fromelf.exe（Keil ARMCLANG/ARMCC 目录）")
	}
	if info, err := os.Stat(axfPath); err != nil || info.IsDir() {
		return fmt.Errorf("未找到可执行文件: %s", axfPath)
	}

	// 多个装载域（如 RAM 执行代码）时 --bin 会输出目录，--bincombined 始终输出单个镜像，
	// 间隙按擦除态填充，起始地址仍是最低装载地址（App 起始）
	cmd := exec.CommandContext(ctx, fromelf, "--bincombined", "--output", binPath, axfPath)
	cmd.Dir = repoRoot
	output, err := cmd.CombinedOutput()
	if err != nil {
		detail := strings.TrimSpace(string(output))
		if detail != "" {
			return fmt.Errorf("fromelf 失败: %w: %s", err, detail)
		}
		return fmt.Errorf("fromelf 失败: %w", err)
	}
	if info, err := os.Stat(binPath); err != nil || info.IsDir() {
		return fmt.Errorf("fromelf 未生成 bin 文件: %s", binPath)
	}
	return nil
}

// ParseFlashLog 提取烧录日志的非空行并判定成功/错误标记。
func ParseFlashLog(text string) FlashSummary {
	var summary FlashSummary
	for _, raw := range strings.Split(text, "\n") {
		line := strings.TrimSpace(raw)
		if line != "" {
			summary.Lines = append(summary.Lines, line)
		}
	}
	summary.HasOK = strings.Contains(text, "Programming Done") && strings.Contains(text, "Verify OK")
	for _, marker := range flashErrorMarkers {
		if strings.Contains(text, marker) {
			summary.HasError = true
			break
		}
	}
	return summary
}

// FlashUV4 调用 UV4 -f 烧录工程，完成后解析日志并输出摘要。
func FlashUV4(ctx context.Context, uv4Path, repoRoot, project string, out, errOut io.Writer) (FlashSummary, int) {
	out = normalizeWriter(out)
	errOut = normalizeWriter(errOut)
	if ctx == nil {
		ctx = context.Background()
	}

	projectPath, _, logPath, err := ProjectPaths(repoRoot, project)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] %v\n", err)
		return FlashSummary{}, 2
	}
	if _, err := os.Stat(uv4Path); err != nil {
		fmt.Fprintf(errOut, "[错误] 未找到 Keil UV4.exe: %s\n", uv4Path)
		fmt.Fprintln(errOut, "可通过 --uv4-path 参数指定正确的 UV4.exe 路径。")
		return FlashSummary{}, 2
	}
	if _, err := os.Stat(projectPath); err != nil {
		fmt.Fprintf(errOut, "[错误] 未找到 Keil 工程文件: %s\n", projectPath)
		return FlashSummary{}, 2
	}
	if _, err := os.Stat(logPath); err == nil {
		if err := os.WriteFile(logPath, nil, 0o644); err != nil {
			fmt.Fprintf(errOut, "[错误] 清空烧录日志失败: %v\n", err)
			return FlashSummary{}, 2
		}
	}

	args := []string{"-f", projectPath, "-o", logPath}
	fmt.Fprintf(out, "[exec] %s\n", strings.Join(append([]string{uv4Path}, args...), " "))

	cmd := exec.Command(uv4Path, args...)
	cmd.Dir = repoRoot
	cmd.Stdout = out
	cmd.Stderr = errOut
	if err := cmd.Start(); err != nil {
		fmt.Fprintf(errOut, "[错误] 启动 UV4.exe 失败: %v\n", err)
		return FlashSummary{}, 2
	}

	done := make(chan error, 1)
	go func() {
		done <- cmd.Wait()
	}()

	start := time.Now()
	var finishedAt time.Time
	ticker := time.NewTicker(flashPollTick)
	defer ticker.Stop()

	for {
		select {
		case waitErr := <-done:
			return finishFlash(logPath, project, commandExitCode(waitErr), false, out, errOut)
		case <-ctx.Done():
			stopProcess(cmd.Process, done)
			fmt.Fprintln(errOut, "[错误] UV4.exe 执行已取消。")
			return FlashSummary{}, 2
		case now := <-ticker.C:
			if now.Sub(start) >= flashTimeout {
				stopProcess(cmd.Process, done)
				fmt.Fprintln(errOut, "[错误] UV4.exe 执行超时（>60s），可能存在模态弹窗阻塞或硬件访问受限。")
				fmt.Fprintln(errOut, "请检查调试器连接、目标板供电，或在非沙盒权限下运行。")
				return FlashSummary{}, 2
			}
			if !finishedAt.IsZero() && now.Sub(finishedAt) >= flashGrace {
				stopProcess(cmd.Process, done)
				return finishFlash(logPath, project, 0, true, out, errOut)
			}
			if text, err := readTextCompat(logPath); err == nil && strings.Contains(text, "Flash Load finished at") && finishedAt.IsZero() {
				finishedAt = now
			}
		}
	}
}

func finishFlash(logPath, project string, rc int, terminated bool, out, errOut io.Writer) (FlashSummary, int) {
	if _, err := os.Stat(logPath); err != nil {
		fmt.Fprintf(errOut, "[错误] 未生成烧录日志: %s (UV4 退出码: %d)\n", logPath, rc)
		if rc != 0 {
			return FlashSummary{}, rc
		}
		return FlashSummary{}, 2
	}
	text, err := readTextCompat(logPath)
	if err != nil {
		fmt.Fprintf(errOut, "[错误] 读取烧录日志失败: %v\n", err)
		if rc != 0 {
			return FlashSummary{}, rc
		}
		return FlashSummary{}, 2
	}

	summary := ParseFlashLog(text)
	fmt.Fprintf(out, "\n=== 烧录日志摘要 (uv4 / %s) ===\n", project)
	for _, line := range summary.Lines {
		fmt.Fprintf(out, "  %s\n", line)
	}

	if rc == 0 && summary.HasOK && !summary.HasError {
		note := ""
		if terminated {
			note = "（UV4 完成后未自动关闭，已自动回收进程）"
		}
		fmt.Fprintf(out, "[烧录成功] 固件已写入并校验通过。%s\n", note)
		return summary, 0
	}

	fmt.Fprintf(errOut, "[烧录失败] UV4 退出码=%d, has_ok=%t, has_error=%t\n", rc, summary.HasOK, summary.HasError)
	if rc != 0 {
		return summary, rc
	}
	return summary, 1
}

func stopProcess(process *os.Process, done <-chan error) {
	if process == nil {
		return
	}
	_ = process.Kill()
	select {
	case <-done:
	case <-time.After(stopWait):
	}
}

func commandExitCode(err error) int {
	if err == nil {
		return 0
	}
	var exitErr *exec.ExitError
	if errors.As(err, &exitErr) {
		return exitErr.ExitCode()
	}
	return 1
}

func readTextCompat(path string) (string, error) {
	raw, err := os.ReadFile(path)
	if err != nil {
		return "", err
	}
	text := strings.TrimPrefix(string(raw), "\ufeff")
	if !utf8.ValidString(text) {
		text = strings.ToValidUTF8(text, "\uFFFD")
	}
	return text, nil
}

func normalizeWriter(w io.Writer) io.Writer {
	if w == nil {
		return io.Discard
	}
	return w
}
