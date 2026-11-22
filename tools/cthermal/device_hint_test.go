//go:build windows

package main

import (
	"fmt"
	"testing"

	"golang.org/x/sys/windows"
)

func TestInstanceIDFromInterfacePath(t *testing.T) {
	cases := []struct {
		name string
		path string
		want string
		ok   bool
	}{
		{
			name: "winusb",
			path: `\\?\usb#vid_ffe7&pid_0721&mi_03#8&1126a9e8&1&0003#{cdb3b5ad-293b-4663-aa36-1aae46463776}`,
			want: `USB\VID_FFE7&PID_0721&MI_03\8&1126A9E8&1&0003`,
			ok:   true,
		},
		{
			name: "usb device",
			path: `\\?\usb#vid_ffe7&pid_0721#114514#{a5dcbf10-6530-11d2-901f-00c04fb951ed}`,
			want: `USB\VID_FFE7&PID_0721\114514`,
			ok:   true,
		},
		{name: "not usb", path: `\\?\hid#vid_1234&pid_5678#{abc}`, ok: false},
		{name: "empty", path: "", ok: false},
	}

	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			got, ok := instanceIDFromInterfacePath(tc.path)
			if ok != tc.ok {
				t.Fatalf("ok = %v, want %v", ok, tc.ok)
			}
			if ok && got != tc.want {
				t.Fatalf("instance id = %q, want %q", got, tc.want)
			}
		})
	}
}

func TestDeviceBusy(t *testing.T) {
	if !deviceBusy(fmt.Errorf("打开设备失败: %w", windows.ERROR_ACCESS_DENIED)) {
		t.Fatal("ERROR_ACCESS_DENIED 应判定为设备被占用")
	}
	if !deviceBusy(fmt.Errorf("打开设备失败: %w", windows.ERROR_SHARING_VIOLATION)) {
		t.Fatal("ERROR_SHARING_VIOLATION 应判定为设备被占用")
	}
	if deviceBusy(fmt.Errorf("未找到设备")) {
		t.Fatal("普通错误不应判定为设备被占用")
	}
}
