package main

import (
	"os"
	"strings"
	"syscall"
)

func privateRAM(dir string) bool {
	var fs syscall.Statfs_t
	return syscall.Statfs(dir, &fs) == nil && (uint32(fs.Type) == 0x01021994 || uint32(fs.Type) == 0x858458f6)
}
func processGroup() *syscall.SysProcAttr {
	return &syscall.SysProcAttr{Setpgid: true, Pdeathsig: syscall.SIGKILL}
}
func storageAvailable() bool {
	mounts, e := os.ReadFile("/proc/mounts")
	return e == nil && strings.Contains(string(mounts), " /mnt/onboard ")
}
