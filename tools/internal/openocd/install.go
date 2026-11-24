package openocd

import (
	"archive/tar"
	"archive/zip"
	"bytes"
	"compress/gzip"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

// 安装校验策略：MSYS2 镜像只有 .sig 没有明文 sha256 清单，所以不做哈希校验，
// 改为校验压缩包魔数 + 解压后 `openocd.exe --version` 输出含 "Open On-Chip Debugger"，
// 这能真正证明二进制可运行（包括依赖 DLL 齐全），比哈希更实用。
const (
	EnvURL    = "CTHERMAL_OPENOCD_URL"
	EnvExe    = "CTHERMAL_OPENOCD"
	EnvBinDir = "CTHERMAL_OPENOCD_DIR"
	exeName   = "openocd.exe"
	httpTime  = 10 * time.Minute
)

// Packages 是 MSYS2 源需要下载的包（openocd 及其依赖）。
var Packages = []string{
	"mingw-w64-x86_64-openocd-0.12.0-4-any.pkg.tar.zst",
	"mingw-w64-x86_64-capstone-5.0.7-1-any.pkg.tar.zst",
	"mingw-w64-x86_64-libftdi-1.5-13-any.pkg.tar.zst",
	"mingw-w64-x86_64-hidapi-0.15.0-2-any.pkg.tar.zst",
	"mingw-w64-x86_64-libjaylink-0.4.0-2-any.pkg.tar.zst",
	"mingw-w64-x86_64-libusb-1.0.30-1-any.pkg.tar.zst",
}

// Source 是一个安装来源。
type Source struct {
	Name  string
	URL   string
	Local string
	Note  string
}

// 内置源：用户指定 > 本地已有 > xpack zip > MSYS2 zst（需要外部 zstd）。
var Sources = []Source{
	{Name: "env-url", Note: "环境变量 CTHERMAL_OPENOCD_URL 指定的压缩包"},
	{Name: "local", Note: "本机已有的 openocd.exe"},
	{
		Name: "xpack",
		URL:  "https://github.com/xpack-dev-tools/openocd-xpack/releases/download/v0.12.0-6/xpack-openocd-0.12.0-6-win32-x64.zip",
	},
	{
		Name: "msys2",
		URL:  "https://mirrors.tuna.tsinghua.edu.cn/msys2/mingw/mingw64/",
		Note: "需要 zstd.exe 解压 .tar.zst",
	},
}

type progressFn func(stage string, done, total int64)

// Install 下载并安装 OpenOCD 到 destDir，返回 exe 路径。
func Install(destDir string, progress func(stage string, done, total int64)) (string, error) {
	if strings.TrimSpace(destDir) == "" {
		return "", errors.New("未指定 OpenOCD 安装目录")
	}
	abs, err := filepath.Abs(destDir)
	if err != nil {
		return "", fmt.Errorf("解析安装目录失败: %w", err)
	}
	if err := os.MkdirAll(abs, 0o755); err != nil {
		return "", fmt.Errorf("创建安装目录失败: %w", err)
	}
	report := func(stage string, done, total int64) {
		if progress != nil {
			progress(stage, done, total)
		}
	}

	// 目录里已有 openocd.exe 但跑不起来时，多半是缺 DLL 或被手动替换坏了。
	// 此时继续联网下载既慢又可能挂死，直接报错让人处理更可靠。
	if p, ok := installedExe(abs); ok {
		if err := verifyBinary(p); err == nil {
			report("已安装", 1, 1)
			return p, nil
		} else if strings.TrimSpace(os.Getenv(EnvURL)) == "" {
			return "", fmt.Errorf("%s 已存在但无法运行，请删除后重试或设置 %s:\n%w", p, EnvURL, err)
		}
	}

	var problems []string
	for _, src := range Sources {
		if err := checkSource(src); err != nil {
			problems = append(problems, fmt.Sprintf("%s: %v", src.Name, err))
			continue
		}
		report("尝试来源 "+src.Name, 0, 0)
		p, err := installFrom(src, abs, report)
		if err == nil {
			return p, nil
		}
		problems = append(problems, fmt.Sprintf("%s: %v", src.Name, err))
	}
	msg := "所有 OpenOCD 安装源均失败"
	if len(problems) > 0 {
		msg += ":\n  " + strings.Join(problems, "\n  ")
	}
	return "", errors.New(msg)
}

func installedExe(dir string) (string, bool) {
	p := filepath.Join(dir, exeName)
	if info, err := os.Stat(p); err == nil && !info.IsDir() {
		return p, true
	}
	return "", false
}

func checkSource(src Source) error {
	switch src.Name {
	case "env-url":
		if strings.TrimSpace(os.Getenv(EnvURL)) == "" {
			return errors.New("未设置")
		}
	case "local":
		if _, err := Find(); err != nil {
			return err
		}
	case "msys2":
		if _, err := findZstd(); err != nil {
			return err
		}
	}
	return nil
}

func installFrom(src Source, destDir string, report progressFn) (string, error) {
	switch src.Name {
	case "env-url":
		url := strings.TrimSpace(os.Getenv(EnvURL))
		return installArchive(url, destDir, report)
	case "local":
		exe, err := Find()
		if err != nil {
			return "", err
		}
		if filepath.Dir(exe) == destDir {
			return exe, nil
		}
		report("复制本地 OpenOCD", 0, 0)
		if err := copyWithDLLs(filepath.Dir(exe), destDir); err != nil {
			return "", err
		}
		return verifyInstalled(destDir)
	case "xpack":
		if err := probeURL(src.URL); err != nil {
			return "", fmt.Errorf("下载源不可达: %w", err)
		}
		return installArchive(src.URL, destDir, report)
	case "msys2":
		return installMSYS2(destDir, report)
	}
	return "", fmt.Errorf("未知来源 %s", src.Name)
}

// Find 返回可用的 openocd.exe：环境变量 > 默认安装目录 > PATH。
func Find() (string, error) {
	if p := strings.TrimSpace(os.Getenv(EnvExe)); p != "" {
		if info, err := os.Stat(p); err == nil && !info.IsDir() {
			return p, nil
		}
		return "", fmt.Errorf("%s 指向的 openocd.exe 不存在: %s", EnvExe, p)
	}
	if p := strings.TrimSpace(os.Getenv(EnvBinDir)); p != "" {
		candidate := filepath.Join(p, exeName)
		if info, err := os.Stat(candidate); err == nil && !info.IsDir() {
			return candidate, nil
		}
	}
	if p, err := exec.LookPath(exeName); err == nil {
		return p, nil
	}
	if d, err := DefaultDir(); err == nil {
		if p, ok := installedExe(d); ok {
			return p, nil
		}
	}
	return "", errors.New("未找到 openocd.exe")
}

// DefaultDir 返回仓库内的安装目录 tools/bin/openocd。
// 该目录是本地二进制缓存，不入库（.gitignore 已忽略 tools/bin/）。
func DefaultDir() (string, error) {
	root, err := repoRoot()
	if err != nil {
		return "", err
	}
	return filepath.Join(root, "tools", "bin", "openocd"), nil
}

func repoRoot() (string, error) {
	if exe, err := os.Executable(); err == nil {
		if dir := searchRoot(filepath.Dir(exe)); dir != "" {
			return dir, nil
		}
	}
	cwd, err := os.Getwd()
	if err != nil {
		return "", err
	}
	if dir := searchRoot(cwd); dir != "" {
		return dir, nil
	}
	return "", errors.New("未找到固件仓库根目录")
}

func searchRoot(start string) string {
	marker := filepath.Join("mdk_v5", "thermal_camera.uvprojx")
	for dir := start; ; {
		if _, err := os.Stat(filepath.Join(dir, marker)); err == nil {
			return dir
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			return ""
		}
		dir = parent
	}
}

func verifyInstalled(destDir string) (string, error) {
	exe := filepath.Join(destDir, exeName)
	if info, err := os.Stat(exe); err != nil || info.IsDir() {
		return "", fmt.Errorf("安装后未找到 %s", exe)
	}
	if err := verifyRuns(exe); err != nil {
		return "", err
	}
	return exe, nil
}

// verifyBinary 校验二进制可运行；测试里可替换。
var verifyBinary = verifyRuns

// verifyRuns 用 --version 验证二进制真正可运行，比哈希更能证明可用性。
func verifyRuns(exe string) error {
	cmd := exec.Command(exe, "--version")
	cmd.Dir = filepath.Dir(exe)
	out, err := cmd.CombinedOutput()
	if err != nil {
		code := ""
		if ec, ok := exitCode(err); ok && ec == 0xC0000135 {
			code = "（0xC0000135：缺少依赖 DLL）"
		}
		return fmt.Errorf("openocd.exe 无法运行%s: %v\n%s", code, err, strings.TrimSpace(string(out)))
	}
	if !strings.Contains(string(out), "Open On-Chip Debugger") {
		return fmt.Errorf("openocd.exe 输出异常: %s", strings.TrimSpace(string(out)))
	}
	return nil
}

func findZstd() (string, error) {
	if p, err := exec.LookPath("zstd"); err == nil {
		return p, nil
	}
	for _, p := range []string{
		`C:\msys64\ucrt64\bin\zstd.exe`,
		`C:\msys64\mingw64\bin\zstd.exe`,
		`C:\msys64\usr\bin\zstd.exe`,
	} {
		if info, err := os.Stat(p); err == nil && !info.IsDir() {
			return p, nil
		}
	}
	return "", errors.New("未找到 zstd.exe，无法解压 .tar.zst")
}

func installArchive(url, destDir string, report progressFn) (string, error) {
	tmp, err := os.MkdirTemp("", "cthermal-ocd-dl-")
	if err != nil {
		return "", err
	}
	defer os.RemoveAll(tmp)

	archive := filepath.Join(tmp, archiveName(url))
	if err := fetch(url, archive, report); err != nil {
		return "", err
	}
	kind, err := detectArchive(archive)
	if err != nil {
		return "", err
	}
	switch kind {
	case "zip":
		if err := extractZip(archive, destDir); err != nil {
			return "", err
		}
	default:
		if err := extractTarLike(archive, kind, destDir); err != nil {
			return "", err
		}
	}
	return finalizeInstall(destDir, report)
}

// fetch 支持 http(s) 与本地文件路径。
func fetch(url, dest string, report progressFn) error {
	if strings.HasPrefix(url, "http://") || strings.HasPrefix(url, "https://") {
		return download(url, dest, report)
	}
	src := strings.TrimPrefix(url, "file://")
	info, err := os.Stat(src)
	if err != nil {
		return fmt.Errorf("本地压缩包不存在: %w", err)
	}
	if report != nil {
		report("复制 "+filepath.Base(src), info.Size(), info.Size())
	}
	return copyFile(src, dest)
}

func archiveName(url string) string {
	name := filepath.Base(strings.Split(url, "?")[0])
	if name == "." || name == "/" || name == "" {
		return "download.bin"
	}
	return name
}

func detectArchive(path string) (string, error) {
	f, err := os.Open(path)
	if err != nil {
		return "", err
	}
	defer f.Close()
	head := make([]byte, 6)
	n, err := io.ReadFull(f, head)
	if err != nil && !errors.Is(err, io.ErrUnexpectedEOF) {
		return "", err
	}
	head = head[:n]
	switch {
	case len(head) >= 4 && bytes.Equal(head[:4], []byte("PK\x03\x04")):
		return "zip", nil
	case len(head) >= 2 && head[0] == 0x1f && head[1] == 0x8b:
		return "tar.gz", nil
	case len(head) >= 4 && bytes.Equal(head[:4], []byte{0x28, 0xb5, 0x2f, 0xfd}):
		return "tar.zst", nil
	case len(head) >= 6 && bytes.Equal(head[:5], []byte("ustar")):
		return "tar", nil
	}
	return "", errors.New("无法识别的压缩包格式（仅支持 zip/tar/tar.gz/tar.zst）")
}

func download(url, dest string, report progressFn) error {
	// 不能用 http.Client.Timeout：它限的是整个传输，大包下载会被误杀。
	// 只约束"建连 + 等响应头"，传输阶段靠 TCP 自身的超时。
	client := &http.Client{Transport: &http.Transport{
		Proxy:                 http.ProxyFromEnvironment,
		DialContext:           (&net.Dialer{Timeout: 10 * time.Second}).DialContext,
		TLSHandshakeTimeout:   10 * time.Second,
		ResponseHeaderTimeout: 15 * time.Second,
	}}
	req, err := http.NewRequest(http.MethodGet, url, nil)
	if err != nil {
		return fmt.Errorf("构造请求失败: %w", err)
	}
	req.Header.Set("User-Agent", "cthermal-tools")
	resp, err := client.Do(req)
	if err != nil {
		return fmt.Errorf("下载失败: %w", err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return fmt.Errorf("下载失败: HTTP %d", resp.StatusCode)
	}
	f, err := os.Create(dest)
	if err != nil {
		return err
	}
	defer f.Close()

	total := resp.ContentLength
	var done int64
	buf := make([]byte, 128<<10)
	last := time.Time{}
	for {
		n, rerr := resp.Body.Read(buf)
		if n > 0 {
			if _, err := f.Write(buf[:n]); err != nil {
				return err
			}
			done += int64(n)
			if report != nil && time.Since(last) > 200*time.Millisecond {
				last = time.Now()
				report("下载 "+filepath.Base(dest), done, total)
			}
		}
		if rerr == io.EOF {
			break
		}
		if rerr != nil {
			return fmt.Errorf("下载中断: %w", rerr)
		}
	}
	if report != nil {
		report("下载 "+filepath.Base(dest), done, total)
	}
	if err := f.Sync(); err != nil {
		return err
	}
	return f.Close()
}

// probeURL 用短超时探活：GitHub 在当前网络下 TLS 握手会长时间吊住，
// 用 20 秒会把一次安装拖成分钟级；不支持 HEAD 的源改用 Range 请求只取 1 字节。
func probeURL(url string) error {
	client := &http.Client{Timeout: 8 * time.Second}
	resp, err := probeOnce(client, http.MethodHead, url, "")
	if err != nil {
		return err
	}
	if resp.StatusCode == http.StatusOK {
		resp.Body.Close()
		return nil
	}
	resp.Body.Close()

	resp, err = probeOnce(client, http.MethodGet, url, "bytes=0-0")
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK && resp.StatusCode != http.StatusPartialContent {
		return fmt.Errorf("HTTP %d", resp.StatusCode)
	}
	return nil
}

func probeOnce(client *http.Client, method, url, rng string) (*http.Response, error) {
	req, err := http.NewRequest(method, url, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("User-Agent", "cthermal-tools")
	if rng != "" {
		req.Header.Set("Range", rng)
	}
	return client.Do(req)
}

func extractZip(path, destDir string) error {
	r, err := zip.OpenReader(path)
	if err != nil {
		return fmt.Errorf("打开 zip 失败: %w", err)
	}
	defer r.Close()
	for _, f := range r.File {
		if f.FileInfo().IsDir() {
			continue
		}
		target, ok, err := binTarget(f.Name)
		if err != nil {
			return err
		}
		if !ok {
			if rel, ok := scriptTarget(f.Name); ok {
				if err := writeZipFile(f, filepath.Join(destDir, rel)); err != nil {
					return err
				}
			}
			continue
		}
		if err := writeZipFile(f, filepath.Join(destDir, target)); err != nil {
			return err
		}
	}
	return nil
}

func writeZipFile(f *zip.File, dest string) error {
	if err := os.MkdirAll(filepath.Dir(dest), 0o755); err != nil {
		return err
	}
	rc, err := f.Open()
	if err != nil {
		return err
	}
	defer rc.Close()
	out, err := os.Create(dest)
	if err != nil {
		return err
	}
	defer out.Close()
	if _, err := io.Copy(out, rc); err != nil {
		return err
	}
	return out.Close()
}

// extractTarLike 解包 tar/tar.gz/tar.zst。
// .tar.zst 先由外部 zstd.exe 解压成临时 .tar 再解包：
// Go 标准库没有 zstd 解码器，而走 stdout 管道时 tar.Reader 读到结束标记就停，
// zstd 还会阻塞在剩余数据的写入上，cmd.Wait() 会永久挂住。
func extractTarLike(path, kind, destDir string) error {
	if kind == "tar.zst" {
		zstd, err := findZstd()
		if err != nil {
			return err
		}
		tarPath := filepath.Join(os.TempDir(), fmt.Sprintf("cthermal-ocd-%d.tar", time.Now().UnixNano()))
		defer os.Remove(tarPath)
		out, err := os.Create(tarPath)
		if err != nil {
			return err
		}
		cmd := exec.Command(zstd, "-d", "-c", "-q", path)
		cmd.Stdout = out
		var stderr bytes.Buffer
		cmd.Stderr = &stderr
		runErr := cmd.Run()
		out.Close()
		if runErr != nil {
			return fmt.Errorf("zstd 解压失败: %w\n%s", runErr, strings.TrimSpace(stderr.String()))
		}
		path = tarPath
	}

	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()

	var reader io.Reader = f
	if kind == "tar.gz" {
		gz, err := gzip.NewReader(f)
		if err != nil {
			return fmt.Errorf("解压 gzip 失败: %w", err)
		}
		defer gz.Close()
		reader = gz
	}

	tr := tar.NewReader(reader)
	for {
		hdr, err := tr.Next()
		if errors.Is(err, io.EOF) {
			break
		}
		if err != nil {
			return fmt.Errorf("读取 tar 失败: %w", err)
		}
		if hdr.Typeflag != tar.TypeReg && hdr.Typeflag != tar.TypeRegA {
			continue
		}
		name := strings.ReplaceAll(hdr.Name, "\\", "/")
		if target, ok, err := binTarget(name); err != nil {
			return err
		} else if ok {
			if err := writeTarEntry(tr, filepath.Join(destDir, target), hdr.FileInfo().Mode()); err != nil {
				return err
			}
			continue
		}
		if rel, ok := scriptTarget(name); ok {
			if err := writeTarEntry(tr, filepath.Join(destDir, rel), hdr.FileInfo().Mode()); err != nil {
				return err
			}
		}
	}
	return nil
}

func writeTarEntry(r io.Reader, dest string, mode os.FileMode) error {
	if err := os.MkdirAll(filepath.Dir(dest), 0o755); err != nil {
		return err
	}
	out, err := os.Create(dest)
	if err != nil {
		return err
	}
	defer out.Close()
	if _, err := io.Copy(out, r); err != nil {
		return err
	}
	return out.Close()
}

// binTarget 判断压缩包条目是否是 bin 目录下需要拍平的文件。
// 只收 openocd.exe 和它依赖的 DLL：cstool/ftdi_eeprom 等同目录工具不带，
// 避免把无关的大文件（cstool.exe 约 8MB）也搬进安装目录。
func binTarget(name string) (string, bool, error) {
	lower := strings.ToLower(strings.ReplaceAll(name, "\\", "/"))
	if !strings.HasPrefix(lower, "bin/") && !strings.Contains(lower, "/bin/") {
		return "", false, nil
	}
	base := filepath.Base(name)
	if !keepBinary(base) {
		return "", false, nil
	}
	return base, true, nil
}

// scriptTarget 保留 share/openocd/scripts 下的脚本。
func scriptTarget(name string) (string, bool) {
	const marker = "share/openocd/scripts/"
	i := strings.Index(strings.ToLower(name), marker)
	if i < 0 {
		return "", false
	}
	rel := name[i+len(marker):]
	if rel == "" {
		return "", false
	}
	return filepath.Join("scripts", filepath.FromSlash(rel)), true
}

// finalizeInstall 校验安装结果，必要时补拷依赖 DLL。
func finalizeInstall(destDir string, report progressFn) (string, error) {
	if _, ok := installedExe(destDir); !ok {
		return "", fmt.Errorf("压缩包内未找到 %s", exeName)
	}
	if err := verifyRuns(filepath.Join(destDir, exeName)); err != nil {
		return "", err
	}
	if report != nil {
		report("安装完成", 1, 1)
	}
	return filepath.Join(destDir, exeName), nil
}

func copyWithDLLs(srcDir, destDir string) error {
	entries, err := os.ReadDir(srcDir)
	if err != nil {
		return err
	}
	for _, e := range entries {
		if e.IsDir() {
			continue
		}
		name := strings.ToLower(e.Name())
		if !strings.HasSuffix(name, ".exe") && !strings.HasSuffix(name, ".dll") {
			continue
		}
		if !keepBinary(e.Name()) {
			continue
		}
		if err := copyFile(filepath.Join(srcDir, e.Name()), filepath.Join(destDir, e.Name())); err != nil {
			return err
		}
	}
	return nil
}

// keepBinary 只保留 openocd.exe 和它依赖的 DLL。
func keepBinary(name string) bool {
	lower := strings.ToLower(name)
	if lower == exeName {
		return true
	}
	for _, dll := range RequiredDLLs {
		if lower == strings.ToLower(dll) {
			return true
		}
	}
	return false
}

// RequiredDLLs 是 openocd.exe 的运行时依赖。
var RequiredDLLs = []string{
	"libcapstone.dll",
	"libftdi1.dll",
	"libhidapi-0.dll",
	"libjaylink-0.dll",
	"libusb-1.0.dll",
}

func copyFile(src, dest string) error {
	in, err := os.Open(src)
	if err != nil {
		return err
	}
	defer in.Close()
	if err := os.MkdirAll(filepath.Dir(dest), 0o755); err != nil {
		return err
	}
	out, err := os.Create(dest)
	if err != nil {
		return err
	}
	defer out.Close()
	if _, err := io.Copy(out, in); err != nil {
		return err
	}
	return out.Close()
}

func installMSYS2(destDir string, report progressFn) (string, error) {
	base := ""
	for _, src := range Sources {
		if src.Name == "msys2" {
			base = strings.TrimSuffix(src.URL, "/") + "/"
		}
	}
	if base == "" {
		return "", errors.New("未配置 MSYS2 镜像地址")
	}
	tmp, err := os.MkdirTemp("", "cthermal-ocd-msys2-")
	if err != nil {
		return "", err
	}
	defer os.RemoveAll(tmp)

	for i, pkg := range Packages {
		report(fmt.Sprintf("下载 %s (%d/%d)", pkg, i+1, len(Packages)), 0, 0)
		dest := filepath.Join(tmp, pkg)
		if err := download(base+pkg, dest, report); err != nil {
			return "", fmt.Errorf("%s: %w", pkg, err)
		}
		if err := extractTarLike(dest, "tar.zst", destDir); err != nil {
			return "", fmt.Errorf("%s: %w", pkg, err)
		}
	}
	return finalizeInstall(destDir, report)
}
