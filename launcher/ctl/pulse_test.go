package ctl

import (
	"context"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

type idle struct {
	Host
	cpu, io atomic.Int64
	grow    atomic.Int64 // 0 nothing, 1 the processor, 2 the drive
}

func (h *idle) Redraw()               {}
func (h *idle) Moved() (uint64, bool) { return 0, false }
func (h *idle) Helpers() []Helper {
	switch h.grow.Load() {
	case 1:
		h.cpu.Add(int64(50 * time.Millisecond))
	case 2:
		h.io.Add(1 << 20)
	}
	return []Helper{{1, "powershell.exe", time.Second, 5}, {2, "python.exe", time.Duration(h.cpu.Load()), uint64(h.io.Load())}}
}

// A program that is there but does nothing must not look like work.
func TestPulse(t *testing.T) {
	beat = 10 * time.Millisecond
	h := &idle{}
	c := &Ctl{Host: h}
	ctx, stop := context.WithCancel(context.Background())
	defer stop()
	go c.pulse(ctx, nil, &flow{})
	quiet := func() time.Duration { c.mu.Lock(); defer c.mu.Unlock(); return c.s.Quiet }
	for i, busy := range []int64{0, 1, 0, 2, 0} {
		h.grow.Store(busy)
		time.Sleep(300 * time.Millisecond)
		if q := quiet(); (busy == 0) != (q > 150*time.Millisecond) || (busy != 0 && q != 0) {
			t.Fatalf("round %d: quiet for %v", i, q)
		}
	}
}

func TestFlow(t *testing.T) {
	f := &flow{}
	for _, n := range []string{`logs\install.log`, `data\a.bin`, `versions\1\work\g5.preparing\modelsets\gt4\x\body.gltf`, `data\b.tmp`, `data\c`, `data\.gt4-stage-12\modelsets\d`} {
		f.wrote(n, false)
	}
	l, n, over := f.now()
	if n != 3 || over || strings.Join(l, " ") != "modelsets/gt4/x/body.gltf data/c modelsets/d" {
		t.Fatal(l, n, over)
	}
	f.wrote("", true)
	if _, n, over := f.now(); n != 3 || !over {
		t.Fatal(n, over)
	}
}
