package ctl

import (
	"context"
	"sync/atomic"
	"testing"
	"time"
)

type idle struct {
	Host
	cpu, io atomic.Int64
	grow    atomic.Int64 // 0 nothing, 1 the processor, 2 the drive
}

func (h *idle) Redraw() {}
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
	go c.pulse(ctx, nil)
	quiet := func() time.Duration { c.mu.Lock(); defer c.mu.Unlock(); return c.s.Quiet }
	for i, busy := range []int64{0, 1, 0, 2, 0} {
		h.grow.Store(busy)
		time.Sleep(300 * time.Millisecond)
		if q := quiet(); (busy == 0) != (q > 150*time.Millisecond) || (busy != 0 && q != 0) {
			t.Fatalf("round %d: quiet for %v", i, q)
		}
	}
}
