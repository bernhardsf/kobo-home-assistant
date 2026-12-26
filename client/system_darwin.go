// Desktop is for simulations only.
package main

import "syscall"

func privateRAM(string) bool             { return false }
func processGroup() *syscall.SysProcAttr { return nil }
func storageAvailable() bool             { return false }
