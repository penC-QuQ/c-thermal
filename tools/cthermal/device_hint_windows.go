//go:build windows

package main

import (
	"errors"
	"fmt"
	"io"
	"os"
	"strconv"
	"strings"
	"unsafe"

	"cthermal-tools/internal/transport"
	"golang.org/x/sys/windows"
)

type deviceProcess struct {
	PID  uint32
	Name string
	Path string
}

func deviceBusy(err error) bool {
	return errors.Is(err, windows.ERROR_ACCESS_DENIED) || errors.Is(err, windows.ERROR_SHARING_VIOLATION)
}

// printDeviceBusyHint 在设备被占用时列出可能的占用进程与释放方式。
func printDeviceBusyHint(err error, errOut io.Writer) {
	if !deviceBusy(err) {
		return
	}

	fmt.Fprintln(errOut, "[提示] WinUSB 接口被其他进程占用。")
	procs := findDeviceProcesses()
	if len(procs) == 0 {
		fmt.Fprintln(errOut, "       未发现 cthermal / C-thermal Studio 进程，可尝试重新插拔 USB 线。")
	} else {
		ids := make([]string, 0, len(procs))
		for _, p := range procs {
			if p.Path != "" {
				fmt.Fprintf(errOut, "       PID %-6d %s  (%s)\n", p.PID, p.Name, p.Path)
			} else {
				fmt.Fprintf(errOut, "       PID %-6d %s\n", p.PID, p.Name)
			}
			ids = append(ids, strconv.Itoa(int(p.PID)))
		}
		fmt.Fprintf(errOut, "       释放: Stop-Process -Id %s -Force\n", strings.Join(ids, ","))
	}

	if id, ok := deviceInstanceID(); ok {
		fmt.Fprintf(errOut, "       仍失败可复位 USB: pnputil /restart-device \"%s\"\n", id)
	}
}

func findDeviceProcesses() []deviceProcess {
	snapshot, err := windows.CreateToolhelp32Snapshot(windows.TH32CS_SNAPPROCESS, 0)
	if err != nil {
		return nil
	}
	defer windows.CloseHandle(snapshot)

	var entry windows.ProcessEntry32
	entry.Size = uint32(unsafe.Sizeof(entry))
	self := uint32(os.Getpid())
	var out []deviceProcess
	for err := windows.Process32First(snapshot, &entry); err == nil; err = windows.Process32Next(snapshot, &entry) {
		if entry.ProcessID == self {
			continue
		}
		name := windows.UTF16ToString(entry.ExeFile[:])
		lower := strings.ToLower(name)
		if !strings.Contains(lower, "cthermal") && !strings.Contains(lower, "c-thermal") {
			continue
		}
		out = append(out, deviceProcess{PID: entry.ProcessID, Name: name, Path: processImagePath(entry.ProcessID)})
	}
	return out
}

func processImagePath(pid uint32) string {
	handle, err := windows.OpenProcess(windows.PROCESS_QUERY_LIMITED_INFORMATION, false, pid)
	if err != nil {
		return ""
	}
	defer windows.CloseHandle(handle)

	buf := make([]uint16, 1024)
	size := uint32(len(buf))
	if err := windows.QueryFullProcessImageName(handle, 0, &buf[0], &size); err != nil {
		return ""
	}
	return windows.UTF16ToString(buf[:size])
}

func deviceInstanceID() (string, bool) {
	t := transport.NewWinUSB(transport.Options{})
	path, err := t.FindDevicePath()
	if err != nil {
		return "", false
	}
	return instanceIDFromInterfacePath(path)
}

// instanceIDFromInterfacePath 把 WinUSB 接口路径转换为 pnputil 可用的 PnP 实例 ID。
func instanceIDFromInterfacePath(path string) (string, bool) {
	p := strings.TrimPrefix(path, `\\?\`)
	if i := strings.Index(p, "#{"); i >= 0 {
		p = p[:i]
	}
	p = strings.ReplaceAll(p, "#", `\`)
	if len(p) < 4 || !strings.EqualFold(p[:4], `usb\`) {
		return "", false
	}
	return "USB\\" + strings.ToUpper(p[4:]), true
}
