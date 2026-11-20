package keil

import (
	"bytes"
	"context"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

func TestMain(m *testing.M) {
	if os.Getenv("KEIL_FAKE_UV4") != "" {
		os.Exit(fakeUV4())
	}
	os.Exit(m.Run())
}

func fakeUV4() int {
	logPath := ""
	for i := 0; i+1 < len(os.Args); i++ {
		if os.Args[i] == "-o" {
			logPath = os.Args[i+1]
			break
		}
	}
	if logPath == "" {
		return 2
	}
	text, err := os.ReadFile(os.Getenv("KEIL_FAKE_LOG_SOURCE"))
	if err != nil {
		return 2
	}
	if err := os.WriteFile(logPath, text, 0o644); err != nil {
		return 2
	}
	rc, err := strconv.Atoi(os.Getenv("KEIL_FAKE_RC"))
	if err != nil {
		return 0
	}
	return rc
}

func TestParseBuildLogZero(t *testing.T) {
	text := "Rebuild target 'thermal_camera'\r\n" +
		"compiling main.c...\r\n" +
		"Program Size: Code=12000 RO-data=800 RW-data=120 ZI-data=2400\r\n" +
		"Build Time Elapsed:  00:00:02\r\n" +
		"\r\n" +
		"0 Error(s), 0 Warning(s).\r\n"

	got := ParseBuildLog(text)
	if !got.HasSummary {
		t.Fatal("HasSummary = false, want true")
	}
	if got.Errors != 0 || got.Warnings != 0 {
		t.Fatalf("Errors/Warnings = %d/%d, want 0/0", got.Errors, got.Warnings)
	}
	if len(got.Diagnostics) != 0 {
		t.Fatalf("Diagnostics = %v, want empty", got.Diagnostics)
	}
	if got.SizeLine != "Program Size: Code=12000 RO-data=800 RW-data=120 ZI-data=2400" {
		t.Fatalf("SizeLine = %q", got.SizeLine)
	}
	if got.SummaryLine != "0 Error(s), 0 Warning(s)." {
		t.Fatalf("SummaryLine = %q", got.SummaryLine)
	}
	if got.TimeLine != "Build Time Elapsed:  00:00:02" {
		t.Fatalf("TimeLine = %q", got.TimeLine)
	}
}

func TestParseBuildLogWarnings(t *testing.T) {
	warning := `  ..\src\main.c(10): warning:  #1-D: last line of file ends without a newline`
	text := "compiling main.c...\n" +
		warning + "\n" +
		"Program Size: Code=1 RO-data=2 RW-data=3 ZI-data=4\n" +
		"Build Time Elapsed:  00:00:01\n" +
		"0 Error(s), 1 Warning(s).\n"

	got := ParseBuildLog(text)
	if !got.HasSummary || got.Errors != 0 || got.Warnings != 1 {
		t.Fatalf("summary = %+v", got)
	}
	if len(got.Diagnostics) != 1 || got.Diagnostics[0] != warning {
		t.Fatalf("Diagnostics = %#v, want %q", got.Diagnostics, warning)
	}
}

func TestParseBuildLogErrors(t *testing.T) {
	first := `..\src\main.c(20): error:  #20-D: identifier "value" is undefined`
	second := `..\src\uart.c(5): fatal error: cannot open source input file`
	text := first + "\n" + second + "\n" + "2 Error(s), 0 Warning(s).\n"

	got := ParseBuildLog(text)
	if !got.HasSummary || got.Errors != 2 || got.Warnings != 0 {
		t.Fatalf("summary = %+v", got)
	}
	if len(got.Diagnostics) != 2 || got.Diagnostics[0] != first || got.Diagnostics[1] != second {
		t.Fatalf("Diagnostics = %#v", got.Diagnostics)
	}
}

func TestParseBuildLogExtraWhitespace(t *testing.T) {
	text := "  Program Size: Code=42 RO-data=1 RW-data=2 ZI-data=3   \r\n" +
		"  Build Time Elapsed:  00:00:09  \r\n" +
		"  0 Error(s),   0 Warning(s)   \r\n"

	got := ParseBuildLog(text)
	if got.SizeLine != "Program Size: Code=42 RO-data=1 RW-data=2 ZI-data=3" {
		t.Fatalf("SizeLine = %q", got.SizeLine)
	}
	if got.TimeLine != "Build Time Elapsed:  00:00:09" {
		t.Fatalf("TimeLine = %q", got.TimeLine)
	}
	if got.SummaryLine != "0 Error(s),   0 Warning(s)" {
		t.Fatalf("SummaryLine = %q", got.SummaryLine)
	}
}

func TestParseBuildLogNoSummary(t *testing.T) {
	got := ParseBuildLog("compiling main.c...\n")
	if got.HasSummary {
		t.Fatal("HasSummary = true, want false")
	}
	if got.Errors != 0 || got.Warnings != 0 {
		t.Fatalf("Errors/Warnings = %d/%d, want 0/0", got.Errors, got.Warnings)
	}
	if got.SizeLine != "" || got.SummaryLine != "" || got.TimeLine != "" {
		t.Fatalf("unexpected fields: %+v", got)
	}
}

func TestBuildProjectReturnCodes(t *testing.T) {
	exe, err := os.Executable()
	if err != nil {
		t.Fatal(err)
	}
	root := t.TempDir()
	projectPath := filepath.Join(root, "thermal_camera.uvprojx")
	if err := os.WriteFile(projectPath, []byte("project"), 0o644); err != nil {
		t.Fatal(err)
	}
	logPath := filepath.Join(root, "build_log.txt")
	sourcePath := filepath.Join(root, "fake_log.txt")

	zeroLog := "Program Size: Code=10 RO-data=1 RW-data=2 ZI-data=3\n" +
		"Build Time Elapsed:  00:00:01\n" +
		"0 Error(s), 0 Warning(s).\n"
	warnLog := "..\\src\\main.c(10): warning:  #1-D: test warning\n" +
		"0 Error(s), 1 Warning(s).\n"
	errorLog := "..\\src\\main.c(20): error:  #20-D: test error\n" +
		"1 Error(s), 0 Warning(s).\n"
	noSummaryLog := "compiling main.c...\n"

	tests := []struct {
		name          string
		log           string
		uv4RC         int
		allowWarnings bool
		wantRC        int
		wantHas       bool
		wantErrors    int
		wantWarnings  int
	}{
		{"zero", zeroLog, 0, false, 0, true, 0, 0},
		{"warning rejected", warnLog, 0, false, 1, true, 0, 1},
		{"warning allowed", warnLog, 0, true, 0, true, 0, 1},
		{"error", errorLog, 0, false, 2, true, 1, 0},
		{"error keeps uv4 rc", errorLog, 3, false, 3, true, 1, 0},
		{"no summary rc0", noSummaryLog, 0, false, 0, false, 0, 0},
		{"no summary rc1", noSummaryLog, 1, false, 1, false, 0, 0},
		{"no summary rc1 allowed", noSummaryLog, 1, true, 0, false, 0, 0},
	}

	for _, tc := range tests {
		t.Run(tc.name, func(t *testing.T) {
			if err := os.WriteFile(sourcePath, []byte(tc.log), 0o644); err != nil {
				t.Fatal(err)
			}
			t.Setenv("KEIL_FAKE_UV4", "build")
			t.Setenv("KEIL_FAKE_LOG_SOURCE", sourcePath)
			t.Setenv("KEIL_FAKE_RC", strconv.Itoa(tc.uv4RC))

			var out, errOut bytes.Buffer
			summary, rc := BuildProject(context.Background(), exe, root, projectPath, logPath, true, tc.allowWarnings, &out, &errOut)
			if rc != tc.wantRC {
				t.Fatalf("rc = %d, want %d (stderr: %s)", rc, tc.wantRC, errOut.String())
			}
			if summary.HasSummary != tc.wantHas {
				t.Fatalf("HasSummary = %t, want %t", summary.HasSummary, tc.wantHas)
			}
			if summary.Errors != tc.wantErrors || summary.Warnings != tc.wantWarnings {
				t.Fatalf("Errors/Warnings = %d/%d, want %d/%d", summary.Errors, summary.Warnings, tc.wantErrors, tc.wantWarnings)
			}
			if !strings.Contains(out.String(), "=== 编译结果摘要 (thermal_camera.uvprojx) ===") {
				t.Fatalf("missing summary header: %s", out.String())
			}
			if tc.name == "warning rejected" && !strings.Contains(errOut.String(), "[失败]") {
				t.Fatalf("missing warning failure message: %s", errOut.String())
			}
		})
	}
}

func TestBuildProjectMissingUV4(t *testing.T) {
	root := t.TempDir()
	projectPath := filepath.Join(root, "thermal_camera.uvprojx")
	if err := os.WriteFile(projectPath, []byte("project"), 0o644); err != nil {
		t.Fatal(err)
	}

	var out, errOut bytes.Buffer
	summary, rc := BuildProject(context.Background(), filepath.Join(root, "UV4.exe"), root, projectPath, filepath.Join(root, "build_log.txt"), false, false, &out, &errOut)
	if rc != 2 {
		t.Fatalf("rc = %d, want 2", rc)
	}
	if summary.HasSummary || summary.Errors != 0 || summary.Warnings != 0 || summary.SizeLine != "" || summary.SummaryLine != "" || summary.TimeLine != "" || len(summary.Diagnostics) != 0 {
		t.Fatalf("summary = %+v, want zero value", summary)
	}
	if !strings.Contains(errOut.String(), "未找到 Keil UV4.exe") {
		t.Fatalf("stderr = %q", errOut.String())
	}
}

func TestParseFlashLogSuccess(t *testing.T) {
	text := "Load \"..\\\\objects\\\\thermal_camera.axf\"\r\n" +
		"Erase Done.\r\n" +
		"Programming Done.\r\n" +
		"Verify OK.\r\n" +
		"\r\n" +
		"Flash Load finished at 14:22:01\r\n"

	got := ParseFlashLog(text)
	if !got.HasOK {
		t.Fatal("HasOK = false, want true")
	}
	if got.HasError {
		t.Fatal("HasError = true, want false")
	}
	if len(got.Lines) != 5 {
		t.Fatalf("Lines = %#v", got.Lines)
	}
	if got.Lines[0] != "Load \"..\\\\objects\\\\thermal_camera.axf\"" {
		t.Fatalf("Lines[0] = %q", got.Lines[0])
	}
	if got.Lines[4] != "Flash Load finished at 14:22:01" {
		t.Fatalf("Lines[4] = %q", got.Lines[4])
	}
}

func TestParseFlashLogErrors(t *testing.T) {
	markers := []string{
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
	for _, marker := range markers {
		t.Run(marker, func(t *testing.T) {
			text := "Programming Done.\nVerify OK.\n" + marker + " - target failure\n"
			got := ParseFlashLog(text)
			if !got.HasError {
				t.Fatalf("HasError = false for marker %q", marker)
			}
			if !got.HasOK {
				t.Fatalf("HasOK = false for marker %q", marker)
			}
		})
	}
}

func TestParseFlashLogIncompleteOrEmpty(t *testing.T) {
	if got := ParseFlashLog("Programming Done.\n"); got.HasOK {
		t.Fatal("HasOK = true without Verify OK")
	}
	if got := ParseFlashLog("Verify OK.\n"); got.HasOK {
		t.Fatal("HasOK = true without Programming Done")
	}
	if got := ParseFlashLog("Erase Done.\n"); got.HasError {
		t.Fatal("HasError = true without an error marker")
	}
	got := ParseFlashLog("\r\n  \n\t\n")
	if len(got.Lines) != 0 {
		t.Fatalf("Lines = %#v, want empty", got.Lines)
	}
}

func TestProjectPaths(t *testing.T) {
	root := t.TempDir()

	uvprojx, buildLog, flashLog, err := ProjectPaths(root, "app")
	if err != nil {
		t.Fatal(err)
	}
	if want := filepath.Join(root, "mdk_v5", "thermal_camera.uvprojx"); uvprojx != want {
		t.Fatalf("uvprojx = %q, want %q", uvprojx, want)
	}
	if want := filepath.Join(root, "mdk_v5", "build_log.txt"); buildLog != want {
		t.Fatalf("buildLog = %q, want %q", buildLog, want)
	}
	if want := filepath.Join(root, "mdk_v5", "flash_log.txt"); flashLog != want {
		t.Fatalf("flashLog = %q, want %q", flashLog, want)
	}

	uvprojx, buildLog, flashLog, err = ProjectPaths(root, "bootloader")
	if err != nil {
		t.Fatal(err)
	}
	if want := filepath.Join(root, "bootloader", "mdk_v5", "bootloader.uvprojx"); uvprojx != want {
		t.Fatalf("uvprojx = %q, want %q", uvprojx, want)
	}
	if want := filepath.Join(root, "bootloader", "mdk_v5", "build_log.txt"); buildLog != want {
		t.Fatalf("buildLog = %q, want %q", buildLog, want)
	}
	if want := filepath.Join(root, "bootloader", "mdk_v5", "flash_log.txt"); flashLog != want {
		t.Fatalf("flashLog = %q, want %q", flashLog, want)
	}

	if _, _, _, err := ProjectPaths(root, "other"); err == nil {
		t.Fatal("expected error for unknown project")
	}
	if _, _, _, err := ProjectPaths(root, ""); err == nil {
		t.Fatal("expected error for empty project")
	}
}

func TestFindFromelf(t *testing.T) {
	root := t.TempDir()
	uv4Path := filepath.Join(root, "UV4", "UV4.exe")
	if err := os.MkdirAll(filepath.Dir(uv4Path), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(uv4Path, []byte("uv4"), 0o644); err != nil {
		t.Fatal(err)
	}

	armclang := filepath.Join(root, "ARM", "ARMCLANG", "bin", "fromelf.exe")
	if err := os.MkdirAll(filepath.Dir(armclang), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(armclang, []byte("fromelf"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got, ok := FindFromelf(uv4Path); !ok || got != armclang {
		t.Fatalf("FindFromelf = %q, %t; want %q, true", got, ok, armclang)
	}

	root = t.TempDir()
	uv4Path = filepath.Join(root, "UV4", "UV4.exe")
	if err := os.MkdirAll(filepath.Dir(uv4Path), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(uv4Path, []byte("uv4"), 0o644); err != nil {
		t.Fatal(err)
	}
	armcc := filepath.Join(root, "ARM", "ARMCC", "bin", "fromelf.exe")
	if err := os.MkdirAll(filepath.Dir(armcc), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(armcc, []byte("fromelf"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got, ok := FindFromelf(uv4Path); !ok || got != armcc {
		t.Fatalf("FindFromelf fallback = %q, %t; want %q, true", got, ok, armcc)
	}

	if got, ok := FindFromelf(filepath.Join(t.TempDir(), "UV4", "UV4.exe")); ok || got != "" {
		t.Fatalf("FindFromelf missing = %q, %t; want empty, false", got, ok)
	}
}

func TestResolveRepoRootExplicit(t *testing.T) {
	root := t.TempDir()
	writeRepoMarker(t, root)

	got, err := ResolveRepoRoot(root)
	if err != nil {
		t.Fatal(err)
	}
	want, err := filepath.Abs(root)
	if err != nil {
		t.Fatal(err)
	}
	if !samePath(got, want) {
		t.Fatalf("ResolveRepoRoot = %q, want %q", got, want)
	}

	if _, err := ResolveRepoRoot(t.TempDir()); err == nil {
		t.Fatal("expected error for directory without repository marker")
	}
}

func TestResolveRepoRootFromWorkingDirectory(t *testing.T) {
	root := t.TempDir()
	writeRepoMarker(t, root)
	changeWorkingDirectory(t, root)

	got, err := ResolveRepoRoot("")
	if err != nil {
		t.Fatal(err)
	}
	if !samePath(got, root) {
		t.Fatalf("ResolveRepoRoot = %q, want %q", got, root)
	}
}

func TestResolveRepoRootFromParent(t *testing.T) {
	root := t.TempDir()
	writeRepoMarker(t, root)
	subdir := filepath.Join(root, "internal", "keil")
	if err := os.MkdirAll(subdir, 0o755); err != nil {
		t.Fatal(err)
	}
	changeWorkingDirectory(t, subdir)

	got, err := ResolveRepoRoot("")
	if err != nil {
		t.Fatal(err)
	}
	if !samePath(got, root) {
		t.Fatalf("ResolveRepoRoot = %q, want %q", got, root)
	}
}

func TestResolveRepoRootFromSibling(t *testing.T) {
	parent := t.TempDir()
	repo := filepath.Join(parent, "c-thermal")
	writeRepoMarker(t, repo)
	studio := filepath.Join(parent, "c-thermal-studio", "internal", "keil")
	if err := os.MkdirAll(studio, 0o755); err != nil {
		t.Fatal(err)
	}
	changeWorkingDirectory(t, studio)

	got, err := ResolveRepoRoot("")
	if err != nil {
		t.Fatal(err)
	}
	if !samePath(got, repo) {
		t.Fatalf("ResolveRepoRoot = %q, want %q", got, repo)
	}
}

func writeRepoMarker(t *testing.T, root string) {
	t.Helper()
	dir := filepath.Join(root, "mdk_v5")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(dir, "thermal_camera.uvprojx"), []byte("project"), 0o644); err != nil {
		t.Fatal(err)
	}
}

func changeWorkingDirectory(t *testing.T, dir string) {
	t.Helper()
	old, err := os.Getwd()
	if err != nil {
		t.Fatal(err)
	}
	if err := os.Chdir(dir); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		if err := os.Chdir(old); err != nil {
			t.Errorf("restore working directory: %v", err)
		}
	})
}

func samePath(a, b string) bool {
	return strings.EqualFold(filepath.Clean(a), filepath.Clean(b))
}
