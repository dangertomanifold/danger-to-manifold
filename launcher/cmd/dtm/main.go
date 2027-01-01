//go:build windows

// Danger to Manifold: the launcher, and the installer when it runs outside an installation. One file, nothing to set up.
package main

import (
	"context"
	"dtm/lang"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"sync/atomic"
	"syscall"
	"time"
	"unsafe"

	"golang.org/x/sys/windows"
	"golang.org/x/sys/windows/registry"

	"dtm/core"
	"dtm/ctl"
	"dtm/ui"
)

const appName = "Danger to Manifold"

var (
	user  = windows.NewLazySystemDLL("user32.dll")
	gdi   = windows.NewLazySystemDLL("gdi32.dll")
	k32   = windows.NewLazySystemDLL("kernel32.dll")
	shell = windows.NewLazySystemDLL("shell32.dll")
	dlg   = windows.NewLazySystemDLL("comdlg32.dll")
	dwm   = windows.NewLazySystemDLL("dwmapi.dll")

	wnd    uintptr
	cv     = ui.New()
	c      *ctl.Ctl
	dirty  atomic.Bool
	late   int // ticks a redraw has been waiting for its message
	hidden atomic.Bool
	pix    []byte
	hand   uintptr
	arrow  uintptr
	job    windows.Handle
)

func u(s string) uintptr { p, _ := windows.UTF16PtrFromString(s); return uintptr(unsafe.Pointer(p)) }

func call(d *windows.LazyDLL, name string, a ...uintptr) uintptr {
	r, _, _ := d.NewProc(name).Call(a...)
	return r
}

const (
	wmPaint = 0x0F
	wmApp   = 0x8000 // redraw
	wmShow  = 0x8001
)

type host struct{}

func (host) Redraw() {
	if wnd != 0 && !dirty.Swap(true) && call(user, "PostMessageW", wnd, wmApp, 0, 0) == 0 {
		dirty.Store(false) // Windows did not take the message; the next change asks again
	}
}
func (host) Quit()     { call(user, "PostMessageW", wnd, 0x12, 0, 0) }
func (host) Minimize() { call(user, "ShowWindow", wnd, 6) }
func (host) Show(on bool) {
	v := uintptr(0)
	if on {
		v = 1
	}
	call(user, "PostMessageW", wnd, wmShow, v, 0)
}

func (host) Open(p string) {
	call(shell, "ShellExecuteW", wnd, u("open"), u(p), 0, 0, 1)
}

func (host) Reveal(p string) {
	call(shell, "ShellExecuteW", wnd, u("open"), u("explorer.exe"), u(`/select,"`+p+`"`), 0, 1)
}

func (host) Copy(t string) {
	q, err := windows.UTF16FromString(t)
	if err != nil || call(user, "OpenClipboard", wnd) == 0 {
		return
	}
	defer call(user, "CloseClipboard")
	call(user, "EmptyClipboard")
	h := call(k32, "GlobalAlloc", 2, uintptr(len(q)*2)) // movable, as the clipboard wants it
	if p := call(k32, "GlobalLock", h); p != 0 {
		call(k32, "RtlMoveMemory", p, uintptr(unsafe.Pointer(&q[0])), uintptr(len(q)*2))
		call(k32, "GlobalUnlock", h)
		call(user, "SetClipboardData", 13, h) // the clipboard owns it from here
	}
}

func (host) About(r *core.Report) {
	v := windows.RtlGetVersion()
	name := "Windows 10"
	if v.BuildNumber >= 22000 {
		name = "Windows 11"
	} else if v.MajorVersion < 10 {
		name = fmt.Sprintf("Windows %d.%d", v.MajorVersion, v.MinorVersion)
	}
	r.Win = fmt.Sprintf("%s (build %d)", name, v.BuildNumber)
	type device struct {
		size     uint32
		name     [32]uint16
		text     [128]uint16
		flags    uint32
		id, key_ [128]uint16
	}
	seen := map[string]bool{}
	var cards []string
	for i := uintptr(0); i < 32; i++ {
		var d device
		d.size = uint32(unsafe.Sizeof(d))
		if call(user, "EnumDisplayDevicesW", 0, i, uintptr(unsafe.Pointer(&d)), 0) == 0 {
			break
		}
		if t := strings.TrimSpace(windows.UTF16ToString(d.text[:])); t != "" && d.flags&8 == 0 && !seen[t] { // 8: a mirror, not a card
			seen[t] = true
			cards = append(cards, t)
		}
	}
	r.GPU = strings.Join(cards, " and ")
	if k, err := registry.OpenKey(registry.LOCAL_MACHINE, `HARDWARE\DESCRIPTION\System\CentralProcessor\0`, registry.QUERY_VALUE); err == nil {
		if s, _, err := k.GetStringValue("ProcessorNameString"); err == nil {
			r.PC = append(r.PC, fmt.Sprintf("%s, %d threads", strings.TrimSpace(s), runtime.NumCPU()))
		}
		k.Close()
	}
	var m struct {
		size, load uint32
		total      uint64
		rest       [6]uint64
	}
	m.size = uint32(unsafe.Sizeof(m))
	if call(k32, "GlobalMemoryStatusEx", uintptr(unsafe.Pointer(&m))) != 0 {
		r.PC = append(r.PC, fmt.Sprintf("%.0f GB of memory", float64(m.total)/(1<<30)))
	}
	r.PC = append(r.PC, fmt.Sprintf("Screen %d x %d", call(user, "GetSystemMetrics", 0), call(user, "GetSystemMetrics", 1)))
}

func (host) Free(p string) int64 {
	for {
		var n uint64
		q, err := windows.UTF16PtrFromString(p)
		if err == nil && windows.GetDiskFreeSpaceEx(q, &n, nil, nil) == nil {
			return int64(n)
		}
		up := filepath.Dir(p)
		if up == p {
			return -1
		}
		p = up
	}
}

func fixedDrives() []string {
	var out []string
	m, _ := windows.GetLogicalDrives()
	for i := 0; i < 26; i++ {
		d := string(rune('A'+i)) + `:\`
		if m&(1<<i) != 0 {
			q, _ := windows.UTF16PtrFromString(d)
			if windows.GetDriveType(q) == windows.DRIVE_FIXED {
				out = append(out, d)
			}
		}
	}
	return out
}

func (host) SearchDirs() []string {
	self, _ := os.Executable()
	out := []string{filepath.Dir(self)}
	for _, id := range []*windows.KNOWNFOLDERID{windows.FOLDERID_Downloads, windows.FOLDERID_Desktop, windows.FOLDERID_Documents} {
		if p, err := windows.KnownFolderPath(id, 0); err == nil {
			out = append(out, p)
		}
	}
	out = append(out, fixedDrives()...)
	m, _ := windows.GetLogicalDrives()
	for i := 2; i < 26; i++ {
		d := string(rune('A'+i)) + `:\`
		q, _ := windows.UTF16PtrFromString(d)
		if m&(1<<i) != 0 && windows.GetDriveType(q) == windows.DRIVE_REMOVABLE {
			out = append(out, d)
		}
	}
	return out
}

func (h host) Folder(need int64) string {
	sys := filepath.VolumeName(os.Getenv("SystemRoot")) + `\`
	best := sys
	if need += 20 << 30; h.Free(sys) < need { // leave Windows some air
		for _, d := range fixedDrives() {
			if h.Free(d) > h.Free(best) {
				best = d
			}
		}
	}
	p := filepath.Join(best, "Games", appName)
	for i, q := 2, p; core.IsInstall(p); i++ { // a second copy next to the first one
		p = fmt.Sprintf("%s %d", q, i)
	}
	return p
}

const regHome = `Software\DangerToManifold`
const regUninstall = `Software\Microsoft\Windows\CurrentVersion\Uninstall\DangerToManifold`

func remembered() string {
	k, err := registry.OpenKey(registry.CURRENT_USER, regHome, registry.QUERY_VALUE)
	if err != nil {
		return ""
	}
	defer k.Close()
	s, _, _ := k.GetStringValue("Folder")
	return s
}

func (host) Remember(root string) {
	if k, _, err := registry.CreateKey(registry.CURRENT_USER, regHome, registry.SET_VALUE); err == nil {
		k.SetStringValue("Folder", root)
		k.Close()
	}
}

func (host) Finish(root string) error {
	exe := filepath.Join(root, core.LauncherFile)
	for _, id := range []*windows.KNOWNFOLDERID{windows.FOLDERID_Desktop, windows.FOLDERID_Programs} {
		if p, err := windows.KnownFolderPath(id, 0); err == nil {
			shortcut(filepath.Join(p, appName+".lnk"), exe, root)
		}
	}
	if k, _, err := registry.CreateKey(registry.CURRENT_USER, regUninstall, registry.SET_VALUE); err == nil {
		k.SetStringValue("DisplayName", appName)
		k.SetStringValue("DisplayIcon", exe)
		k.SetStringValue("InstallLocation", root)
		k.SetStringValue("UninstallString", `"`+exe+`" --uninstall`)
		k.SetDWordValue("NoModify", 1)
		k.SetDWordValue("NoRepair", 1)
		k.Close()
	}
	return nil // the game is ready even when Windows refuses a shortcut
}

type ioCounters struct{ ReadOps, WriteOps, OtherOps, Read, Write, Other uint64 }

func (host) Tongue() string {
	if call(k32, "GetUserDefaultUILanguage")&0x3ff == 0x15 {
		return "pl"
	}
	return "en"
}

// Slow asks Windows what kind of drive a folder is on. No administrator rights are needed for that.
func (host) Slow(p string) string {
	q, _ := windows.UTF16PtrFromString(`\\.\` + filepath.VolumeName(p))
	h, err := windows.CreateFile(q, 0, windows.FILE_SHARE_READ|windows.FILE_SHARE_WRITE, nil, windows.OPEN_EXISTING, 0, 0)
	if err != nil {
		return ""
	}
	defer windows.CloseHandle(h)
	ask := func(id uint32, out []byte) uint32 { // IOCTL_STORAGE_QUERY_PROPERTY
		in, n := [3]uint32{id}, uint32(0)
		if windows.DeviceIoControl(h, 0x2D1400, (*byte)(unsafe.Pointer(&in[0])), 12, &out[0], uint32(len(out)), &n, nil) != nil {
			return 0
		}
		return n
	}
	var d [1024]byte
	if ask(0, d[:]) >= 32 && d[28] == 7 { // STORAGE_DEVICE_DESCRIPTOR.BusType
		return "a USB drive"
	}
	var s [12]byte
	if ask(7, s[:]) >= 9 && s[8] != 0 { // DEVICE_SEEK_PENALTY_DESCRIPTOR
		return "a hard disk"
	}
	return ""
}

// Moved is what the job counts for this program and everything it has started, also for programs that are gone.
func (host) Moved() (uint64, bool) {
	if job == 0 {
		return 0, false
	}
	var q struct {
		times [4]int64
		count [4]uint32
		io    ioCounters
	}
	if windows.QueryInformationJobObject(job, windows.JobObjectBasicAndIoAccountingInformation, uintptr(unsafe.Pointer(&q)), uint32(unsafe.Sizeof(q)), nil) != nil {
		return 0, false
	}
	return q.io.Read + q.io.Write, true
}

// Watch lets Windows report new files, so nobody has to search the folders for them.
func (host) Watch(ctx context.Context, root string, wrote func(string, bool)) {
	q, err := windows.UTF16PtrFromString(root)
	if err != nil {
		return
	}
	h, err := windows.CreateFile(q, windows.FILE_LIST_DIRECTORY, windows.FILE_SHARE_READ|windows.FILE_SHARE_WRITE|windows.FILE_SHARE_DELETE, nil,
		windows.OPEN_EXISTING, windows.FILE_FLAG_BACKUP_SEMANTICS|windows.FILE_FLAG_OVERLAPPED, 0)
	if err != nil {
		return
	}
	defer windows.CloseHandle(h)
	ev, err := windows.CreateEvent(nil, 1, 0, nil)
	if err != nil {
		return
	}
	defer windows.CloseHandle(ev)
	buf, o := make([]uint32, 16<<10), &windows.Overlapped{HEvent: ev}
	from := ""
	for {
		windows.ResetEvent(ev)
		if windows.ReadDirectoryChanges(h, (*byte)(unsafe.Pointer(&buf[0])), uint32(len(buf)*4), true, windows.FILE_NOTIFY_CHANGE_FILE_NAME, nil, o, 0) != nil {
			return
		}
		for {
			if w, _ := windows.WaitForSingleObject(ev, 500); w == windows.WAIT_OBJECT_0 {
				break
			}
			if ctx.Err() != nil {
				windows.CancelIoEx(h, o)
			}
		}
		var n uint32
		if windows.GetOverlappedResult(h, o, &n, true) != nil || ctx.Err() != nil {
			return
		}
		if n == 0 { // more at once than fits
			wrote("", true)
		}
		for at := uint32(0); at < n; {
			i := (*windows.FileNotifyInformation)(unsafe.Add(unsafe.Pointer(&buf[0]), at))
			name := windows.UTF16ToString(unsafe.Slice(&i.FileName, i.FileNameLength/2))
			switch i.Action {
			case windows.FILE_ACTION_ADDED:
				wrote(name, false)
			case windows.FILE_ACTION_RENAMED_OLD_NAME:
				from = name
			case windows.FILE_ACTION_RENAMED_NEW_NAME:
				if ctl.Unfinished(from) {
					wrote(name, false)
				}
			}
			if i.NextEntryOffset == 0 {
				break
			}
			at += i.NextEntryOffset
		}
	}
}

// Helpers finds everything that was started from here, however deep.
func (host) Helpers() []ctl.Helper {
	h, err := windows.CreateToolhelp32Snapshot(windows.TH32CS_SNAPPROCESS, 0)
	if err != nil {
		return nil
	}
	defer windows.CloseHandle(h)
	var all []windows.ProcessEntry32
	e := windows.ProcessEntry32{}
	e.Size = uint32(unsafe.Sizeof(e))
	for err = windows.Process32First(h, &e); err == nil; err = windows.Process32Next(h, &e) {
		all = append(all, e)
	}
	ours := map[uint32]bool{windows.GetCurrentProcessId(): true}
	var out []ctl.Helper
	for more := true; more; {
		more = false
		for _, e := range all {
			if !ours[e.ParentProcessID] || ours[e.ProcessID] || e.ProcessID == 0 {
				continue
			}
			ours[e.ProcessID], more = true, true
			q := ctl.Helper{ID: e.ProcessID, Name: windows.UTF16ToString(e.ExeFile[:])}
			if p, err := windows.OpenProcess(windows.PROCESS_QUERY_LIMITED_INFORMATION, false, e.ProcessID); err == nil {
				var a, b, k, u windows.Filetime
				if windows.GetProcessTimes(p, &a, &b, &k, &u) == nil {
					ticks := func(f windows.Filetime) int64 { return int64(f.HighDateTime)<<32 | int64(f.LowDateTime) }
					q.CPU = time.Duration(ticks(k)+ticks(u)) * 100
				}
				var i ioCounters
				if call(k32, "GetProcessIoCounters", uintptr(p), uintptr(unsafe.Pointer(&i))) != 0 {
					q.IO = i.Read + i.Write
				}
				windows.CloseHandle(p)
			}
			out = append(out, q)
		}
	}
	return out
}

func (host) Guard(on bool) {
	if !on {
		guard.Store(false)
		return
	}
	// ES_CONTINUOUS counts for the thread that asks, so the window's thread repeats it with its timer (see WM_TIMER).
	guard.Store(true)
	if job == 0 {
		h, err := windows.CreateJobObject(nil, nil)
		if err != nil {
			return
		}
		i := windows.JOBOBJECT_EXTENDED_LIMIT_INFORMATION{}
		i.BasicLimitInformation.LimitFlags = windows.JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | windows.JOB_OBJECT_LIMIT_BREAKAWAY_OK
		windows.SetInformationJobObject(h, windows.JobObjectExtendedLimitInformation, uintptr(unsafe.Pointer(&i)), uint32(unsafe.Sizeof(i)))
		if windows.AssignProcessToJobObject(h, windows.CurrentProcess()) == nil {
			job = h
		}
	}
}

var guard atomic.Bool

func (host) Launch(exe, dir string, args, env []string, out *os.File) (func() error, error) {
	x := exec.Command(exe, args...)
	x.Dir = dir
	x.Env = append(os.Environ(), env...)
	if out != nil {
		x.Stdout, x.Stderr = out, out
	}
	x.SysProcAttr = &syscall.SysProcAttr{CreationFlags: windows.CREATE_NO_WINDOW}
	if job != 0 {
		x.SysProcAttr.CreationFlags |= windows.CREATE_BREAKAWAY_FROM_JOB
	}
	call(user, "AllowSetForegroundWindow", 0xFFFFFFFF)
	if err := x.Start(); err != nil {
		return nil, err
	}
	return x.Wait, nil
}

func (host) PickFile(title, name, pattern, dir string) string {
	type ofn struct {
		size                      uint32
		owner, inst               uintptr
		filter, custom            uintptr
		maxCustom, index          uint32
		file                      uintptr
		maxFile                   uint32
		fileTitle                 uintptr
		maxTitle                  uint32
		initial, title            uintptr
		flags                     uint32
		offFile, offExt           uint16
		def, data, hook, tmpl, pv uintptr
		reserved, flagsEx         uint32
	}
	buf := make([]uint16, 4096)
	var f []uint16
	for _, s := range []string{name, pattern, lang.T("All files"), "*.*"} {
		q, _ := windows.UTF16FromString(s)
		f = append(f, q...)
	}
	f = append(f, 0)
	o := ofn{owner: wnd, filter: uintptr(unsafe.Pointer(&f[0])), index: 1, file: uintptr(unsafe.Pointer(&buf[0])), maxFile: 4096,
		title: u(lang.T(title)), flags: 0x00080000 | 0x1000 | 0x800 | 0x4 | 0x8} // EXPLORER, FILE/PATHMUSTEXIST, HIDEREADONLY, NOCHANGEDIR
	if dir != "" {
		o.initial = u(dir)
	}
	o.size = uint32(unsafe.Sizeof(o))
	r := call(dlg, "GetOpenFileNameW", uintptr(unsafe.Pointer(&o)))
	runtime.KeepAlive(f)
	if r == 0 {
		return ""
	}
	return windows.UTF16ToString(buf)
}

func (host) PickFolder(title, dir string) string {
	type info struct {
		owner, root, name, title uintptr
		flags                    uint32
		cb, param                uintptr
		image                    int32
	}
	name := make([]uint16, 260)
	b := info{owner: wnd, name: uintptr(unsafe.Pointer(&name[0])), title: u(lang.T(title)), flags: 0x1 | 0x40} // file system only, new look with "New folder"
	id := call(shell, "SHBrowseForFolderW", uintptr(unsafe.Pointer(&b)))
	if id == 0 {
		return ""
	}
	out := make([]uint16, 1024)
	call(shell, "SHGetPathFromIDListW", id, uintptr(unsafe.Pointer(&out[0])))
	windows.CoTaskMemFree(unsafe.Pointer(id))
	return windows.UTF16ToString(out)
}

// shortcut writes a .lnk through the shell's own IShellLink.
func shortcut(to, exe, dir string) error {
	clsid := windows.GUID{Data1: 0x21401, Data4: [8]byte{0xC0, 0, 0, 0, 0, 0, 0, 0x46}}
	iid := windows.GUID{Data1: 0x214F9, Data4: [8]byte{0xC0, 0, 0, 0, 0, 0, 0, 0x46}}
	file := windows.GUID{Data1: 0x10B, Data4: [8]byte{0xC0, 0, 0, 0, 0, 0, 0, 0x46}}
	runtime.LockOSThread()
	defer runtime.UnlockOSThread()
	if windows.CoInitializeEx(0, windows.COINIT_APARTMENTTHREADED) == nil {
		defer windows.CoUninitialize()
	}
	var l, f *struct{ vt *[32]uintptr }
	ole := windows.NewLazySystemDLL("ole32.dll")
	if r := call(ole, "CoCreateInstance", uintptr(unsafe.Pointer(&clsid)), 0, 1, uintptr(unsafe.Pointer(&iid)), uintptr(unsafe.Pointer(&l))); int32(r) < 0 || l == nil {
		return fmt.Errorf("shortcut: %x", r)
	}
	me := uintptr(unsafe.Pointer(l))
	do := func(i int, a ...uintptr) uintptr {
		r, _, _ := syscall.SyscallN(l.vt[i], append([]uintptr{me}, a...)...)
		return r
	}
	defer do(2)
	do(20, u(exe)) // SetPath
	do(9, u(dir))  // SetWorkingDirectory
	do(17, u(exe), 0)
	if r := do(0, uintptr(unsafe.Pointer(&file)), uintptr(unsafe.Pointer(&f))); int32(r) < 0 || f == nil {
		return fmt.Errorf("shortcut: %x", r)
	}
	os.MkdirAll(filepath.Dir(to), 0o755)
	r, _, _ := syscall.SyscallN(f.vt[6], uintptr(unsafe.Pointer(f)), u(to), 1) // Save
	syscall.SyscallN(f.vt[2], uintptr(unsafe.Pointer(f)))
	if int32(r) < 0 {
		return fmt.Errorf("shortcut: %x", r)
	}
	return nil
}

type point struct{ X, Y int32 }
type rect struct{ L, T, R, B int32 }

func logical(l uintptr) (float64, float64) {
	return float64(int16(l)) / cv.S, float64(int16(l>>16)) / cv.S
}

func client() (int, int) {
	var r rect
	call(user, "GetClientRect", wnd, uintptr(unsafe.Pointer(&r)))
	return int(r.R), int(r.B)
}

func paint() {
	var ps [128]byte
	dc := call(user, "BeginPaint", wnd, uintptr(unsafe.Pointer(&ps[0])))
	defer call(user, "EndPaint", wnd, uintptr(unsafe.Pointer(&ps[0])))
	w, h := client()
	if w < 100 || h < 100 || cv.Img == nil || cv.Img.Rect.Dx() != w || cv.Img.Rect.Dy() != h {
		return
	}
	hdr := struct {
		size          uint32
		w, h          int32
		planes, bits  uint16
		comp, sizeImg uint32
		x, y          int32
		used, imp     uint32
	}{40, int32(w), -int32(h), 1, 32, 0, 0, 0, 0, 0, 0}
	call(gdi, "SetDIBitsToDevice", dc, 0, 0, uintptr(w), uintptr(h), 0, 0, 0, uintptr(h), uintptr(unsafe.Pointer(&pix[0])), uintptr(unsafe.Pointer(&hdr)), 0)
}

func draw() {
	w, h := client()
	if w < 100 || h < 100 {
		return
	}
	c.Draw(cv, w, h)
	if len(pix) != len(cv.Img.Pix) {
		pix = make([]byte, len(cv.Img.Pix))
	}
	for i, p := 0, cv.Img.Pix; i+3 < len(p); i += 4 {
		pix[i], pix[i+1], pix[i+2] = p[i+2], p[i+1], p[i]
	}
	call(user, "InvalidateRect", wnd, 0, 0)
}

func proc(h, m, w, l uintptr) uintptr {
	switch m {
	case wmPaint:
		paint()
		return 0
	case 0x14: // ERASEBKGND
		return 1
	case wmApp:
		dirty.Store(false)
		late = 0
		draw()
		return 0
	case 0x7E, 0x218: // DISPLAYCHANGE, POWERBROADCAST: the screen was off or is another one now
		host{}.Redraw()
	case 0x1C: // ACTIVATEAPP: the player came back to the launcher
		if w != 0 && c != nil {
			c.Peek(ctl.Return)
		}
	case wmShow:
		hidden.Store(w == 0)
		if w == 0 {
			call(user, "ShowWindow", h, 0)
		} else {
			call(user, "ShowWindow", h, 9)
			call(user, "SetForegroundWindow", h)
		}
		return 0
	case 0x05: // SIZE
		if w != 1 {
			host{}.Redraw()
		}
	case 0x84: // NCHITTEST: any empty place moves the window
		p := point{int32(int16(l)), int32(int16(l >> 16))}
		call(user, "ScreenToClient", h, uintptr(unsafe.Pointer(&p)))
		if cv.S > 0 && c.At(float64(p.X)/cv.S, float64(p.Y)/cv.S) == "" {
			return 2
		}
		return 1
	case 0xA0, 0x2A3: // NCMOUSEMOVE, MOUSELEAVE
		c.Hover("")
	case 0xA3: // no maximising by double click
		return 0
	case 0x200:
		x, y := logical(l)
		c.Hover(c.At(x, y))
		t := struct {
			size, flags uint32
			wnd         uintptr
			time        uint32
		}{flags: 2, wnd: h}
		t.size = uint32(unsafe.Sizeof(t))
		call(user, "TrackMouseEvent", uintptr(unsafe.Pointer(&t)))
		return 0
	case 0x20: // SETCURSOR
		if l&0xffff == 1 {
			call(user, "SetCursor", hand)
			return 1
		}
	case 0x202: // LBUTTONUP
		x, y := logical(l)
		if id := c.At(x, y); id != "" {
			c.Click(id)
		}
		return 0
	case 0x100:
		switch w {
		case 0x25:
			c.Move(-1, 0)
		case 0x26:
			c.Move(0, -1)
		case 0x27:
			c.Move(1, 0)
		case 0x28:
			c.Move(0, 1)
		case 0x09:
			c.Tab(int16(call(user, "GetKeyState", 0x10)) < 0)
		case 0x0D, 0x20:
			c.Enter()
		case 0x1B:
			c.Back()
		}
		return 0
	case 0x10: // CLOSE
		c.Close()
		return 0
	case 0x113: // TIMER
		if w == 1 {
			pad()
			// A redraw whose message got lost would leave the picture as it is for good.
			if !dirty.Load() {
				late = 0
			} else if late++; late > 33 {
				dirty.Store(false)
				late = 0
				draw()
			}
		} else {
			c.Peek(ctl.Often)
			if guard.Load() {
				call(k32, "SetThreadExecutionState", 0x80000001)
			} else {
				call(k32, "SetThreadExecutionState", 0x80000000)
			}
		}
		return 0
	case 0x02E0: // DPICHANGED
		r := (*rect)(unsafe.Pointer(l))
		call(user, "SetWindowPos", h, 0, uintptr(r.L), uintptr(r.T), uintptr(r.R-r.L), uintptr(r.B-r.T), 0x14)
		return 0
	case 0x02, 0x12:
		call(user, "PostQuitMessage", 0)
		return 0
	}
	return call(user, "DefWindowProcW", h, m, w, l)
}

// The pad works like in the game: A chooses, X goes back (B too, because that is what a Windows user tries first).
var xinput *windows.LazyProc
var last [4]uint16
var again time.Time

func pad() {
	if hidden.Load() || call(user, "GetForegroundWindow") != wnd {
		return
	}
	if xinput == nil {
		for _, n := range []string{"xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll"} {
			if p := windows.NewLazySystemDLL(n).NewProc("XInputGetState"); p.Find() == nil {
				xinput = p
				break
			}
		}
		if xinput == nil {
			call(user, "KillTimer", wnd, 1)
			return
		}
	}
	for i := range last {
		var s struct {
			n              uint32
			b              uint16
			lt, rt         byte
			lx, ly, rx, ry int16
		}
		if r, _, _ := xinput.Call(uintptr(i), uintptr(unsafe.Pointer(&s))); r != 0 {
			last[i] = 0xffff // a pad that appears with a button held does nothing yet
			continue
		}
		b := s.b
		if s.ly > 18000 {
			b |= 1
		} else if s.ly < -18000 {
			b |= 2
		}
		if s.lx < -18000 {
			b |= 4
		} else if s.lx > 18000 {
			b |= 8
		}
		now := b &^ last[i]
		if now != 0 {
			again = time.Now().Add(450 * time.Millisecond)
		} else if b&15 != 0 && last[i] != 0xffff && time.Now().After(again) {
			now, again = b&15, time.Now().Add(130*time.Millisecond)
		}
		last[i] = b
		switch {
		case now&1 != 0:
			c.Move(0, -1)
		case now&2 != 0:
			c.Move(0, 1)
		case now&4 != 0:
			c.Move(-1, 0)
		case now&8 != 0:
			c.Move(1, 0)
		case now&0x1000 != 0, now&0x10 != 0: // A, Start
			c.Enter()
		case now&0x4000 != 0, now&0x2000 != 0: // X, B
			c.Back()
		}
	}
}

func box(text string, flags uintptr) uintptr {
	if wnd == 0 {
		flags |= 0x50000 // no window of ours to stand on: in front of the others
	}
	return call(user, "MessageBoxW", wnd, u(lang.T(text)), u(appName), flags)
}

// progress opens the progress window of Windows itself (IProgressDialog). It lives on a thread of its own.
func progress(text string) (show func(done, all int), hide func()) {
	type step struct{ done, all int }
	steps, end := make(chan step, 1), make(chan struct{})
	go func() {
		defer close(end)
		runtime.LockOSThread()
		defer runtime.UnlockOSThread()
		if windows.CoInitializeEx(0, windows.COINIT_APARTMENTTHREADED) == nil {
			defer windows.CoUninitialize()
		}
		clsid := windows.GUID{Data1: 0xF8383852, Data2: 0xFCD3, Data3: 0x11D1, Data4: [8]byte{0xA6, 0xB9, 0, 0x60, 0x97, 0xDF, 0x5B, 0xD4}}
		iid := windows.GUID{Data1: 0xEBBC7C04, Data2: 0x315E, Data3: 0x11D2, Data4: [8]byte{0xB6, 0x2F, 0, 0x60, 0x97, 0xDF, 0x5B, 0xD4}}
		var d *struct{ vt *[13]uintptr }
		r := call(windows.NewLazySystemDLL("ole32.dll"), "CoCreateInstance", uintptr(unsafe.Pointer(&clsid)), 0, 1, uintptr(unsafe.Pointer(&iid)), uintptr(unsafe.Pointer(&d)))
		do := func(i int, a ...uintptr) {
			if int32(r) >= 0 && d != nil {
				syscall.SyscallN(d.vt[i], append([]uintptr{uintptr(unsafe.Pointer(d))}, a...)...)
			}
		}
		defer do(2)
		do(5, u(appName))                // SetTitle
		do(10, 1, u(lang.T(text)), 0, 0) // SetLine
		do(3, 0, 0, 0x44, 0)             // StartProgressDialog: no time left, no Cancel
		for s := range steps {
			do(8, uintptr(s.done), uintptr(max(s.all, 1))) // SetProgress
			do(10, 2, u(fmt.Sprintf("%d / %d", s.done, s.all)), 0, 0)
		}
		do(4) // StopProgressDialog
	}()
	show = func(done, all int) {
		select {
		case steps <- step{done, all}:
		default: // the window is busy with the one before
		}
	}
	return show, func() { close(steps); <-end }
}

// uninstall removes what the installer made. The saves go to the backups folder first, and that folder stays.
func uninstall(root string) {
	if !core.IsInstall(root) {
		box("Danger to Manifold is not installed on this PC.", 0x40)
		return
	}
	in, err := core.Open(root)
	if err != nil {
		box("The installation could not be read. Nothing was deleted.", 0x10)
		return
	}
	l, ok := lang.Load(in.Saves())
	if !ok {
		l = host{}.Tongue()
	}
	lang.Set(l)
	_, hide := progress("Checking the installation…")
	n, files := in.Weight()
	hide()
	gb := fmt.Sprintf("%.1f", float64(n)/(1<<30))
	if box("Uninstall Danger to Manifold?\n\nFolder: "+root+"\nSpace freed: "+gb+" GB\n\nYour saves will be copied to the backups folder first. Backups, disc images and other games are not deleted.\n\nThis can take a few minutes.", 0x24) != 6 {
		return
	}
	for in.Busy() {
		if box("Close the game and the launcher, then try again.", 0x35) != 4 {
			return
		}
	}
	show, hide := progress("Deleting files…")
	var done atomic.Int64
	saved, left, err := in.Remove(func(k int) { show(int(done.Add(int64(k))), files) })
	hide()
	if err != nil {
		box("The saves could not be backed up. Nothing was deleted.", 0x10)
		return
	}
	if left {
		box("Some files could not be deleted. Restart the PC and uninstall again. Your saves are in\n"+in.Path("backups"), 0x30)
		return
	}
	if strings.EqualFold(filepath.Clean(remembered()), filepath.Clean(root)) { // else they belong to another copy
		for _, id := range []*windows.KNOWNFOLDERID{windows.FOLDERID_Desktop, windows.FOLDERID_Programs} {
			if p, err := windows.KnownFolderPath(id, 0); err == nil {
				os.Remove(filepath.Join(p, appName+".lnk"))
			}
		}
		registry.DeleteKey(registry.CURRENT_USER, regUninstall)
		registry.DeleteKey(registry.CURRENT_USER, regHome)
	}
	if saved.Path == "" {
		box("Danger to Manifold has been removed.", 0x40)
		return
	}
	box("Danger to Manifold has been removed. Your saves are in\n"+saved.Path, 0x40)
}

// Uninstall starts the removal. A running program cannot delete itself, so a copy in the temporary folder does it.
func (host) Uninstall(root string) error {
	self, err := os.Executable()
	if err != nil {
		return err
	}
	to := filepath.Join(os.TempDir(), "DangerToManifold-remove.exe")
	if err := ctl.CopySelf(self, to); err != nil {
		return err
	}
	x := exec.Command(to, "--remove", root)
	x.Dir = os.TempDir()
	return x.Start()
}

func main() {
	runtime.LockOSThread()
	self, err := os.Executable()
	if err != nil {
		return
	}
	if len(os.Args) > 2 && os.Args[1] == "--remove" {
		time.Sleep(700 * time.Millisecond) // the program that started this one has to be gone
		uninstall(strings.Join(os.Args[2:], " "))
		return
	}
	if len(os.Args) > 1 && os.Args[1] == "--uninstall" {
		root := filepath.Dir(self)
		if !core.IsInstall(root) {
			root = remembered()
		}
		host{}.Uninstall(root)
		return
	}
	mu, err := windows.CreateMutex(nil, false, windows.StringToUTF16Ptr("DangerToManifold.Launcher"))
	if err == windows.ERROR_ALREADY_EXISTS {
		if w := call(user, "FindWindowW", u("DangerToManifold"), 0); w != 0 {
			call(user, "PostMessageW", w, wmShow, 1, 0)
			call(user, "SetForegroundWindow", w)
		}
		return
	}
	defer windows.CloseHandle(mu)
	core.Hide = func(x *exec.Cmd) {
		x.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: windows.CREATE_NO_WINDOW}
	}
	windows.CoInitializeEx(0, windows.COINIT_APARTMENTTHREADED)
	hand, arrow = call(user, "LoadCursorW", 0, 32649), call(user, "LoadCursorW", 0, 32512)
	trial(self)
	known := remembered()
	if len(os.Args) > 1 && os.Args[1] == "--new" { // install once more, whatever is on this PC already
		if core.IsInstall(known) {
			if in, err := core.Open(known); err != nil || in.Conf().Done["setup"] { // an unfinished one is continued
				known = ""
			}
		}
	}
	c = ctl.New(host{}, self, known)

	inst := call(k32, "GetModuleHandleW", 0)
	wc := struct {
		size, style            uint32
		proc                   uintptr
		clsExtra, wndExtra     int32
		inst, icon, cursor, bg uintptr
		menu, name, smallIcon  uintptr
	}{style: 0x20000, proc: syscall.NewCallback(proc), inst: inst, icon: call(user, "LoadIconW", inst, 1), cursor: arrow, name: u("DangerToManifold")}
	wc.size = uint32(unsafe.Sizeof(wc))
	call(user, "RegisterClassExW", uintptr(unsafe.Pointer(&wc)))

	var area rect
	call(user, "SystemParametersInfoW", 0x30, 0, uintptr(unsafe.Pointer(&area)), 0)
	dpi := 96.0
	if p := user.NewProc("GetDpiForSystem"); p.Find() == nil {
		r, _, _ := p.Call()
		dpi = float64(r)
	}
	k := dpi / 96
	aw, ah := float64(area.R-area.L), float64(area.B-area.T)
	k = max(.5, min(k, aw/ui.W*.96, ah/ui.H*.96))
	if ah > 1300 && k < 1.5 { // a big screen without scaling: 1280x720 would look lost
		k = 1.5
	}
	w, h := int(ui.W*k), int(ui.H*k)
	wnd = call(user, "CreateWindowExW", 0x40000, u("DangerToManifold"), u(appName), 0x80000000|0x20000|0x80000,
		uintptr(int(area.L)+(int(aw)-w)/2), uintptr(int(area.T)+(int(ah)-h)/2), uintptr(w), uintptr(h), 0, 0, inst, 0)
	if wnd == 0 {
		box("The window could not be opened.", 0x10)
		return
	}
	if dwm.Load() == nil { // rounded corners on Windows 11
		v := uint32(2)
		dwm.NewProc("DwmSetWindowAttribute").Call(wnd, 33, uintptr(unsafe.Pointer(&v)), 4)
	}
	draw()
	call(user, "ShowWindow", wnd, 1)
	call(user, "SetForegroundWindow", wnd)
	call(user, "SetTimer", wnd, 1, 30, 0)
	call(user, "SetTimer", wnd, 2, 30000, 0)
	var msg [48]byte
	for int32(call(user, "GetMessageW", uintptr(unsafe.Pointer(&msg[0])), 0, 0, 0)) > 0 {
		call(user, "DispatchMessageW", uintptr(unsafe.Pointer(&msg[0])))
	}
}
