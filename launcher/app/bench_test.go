package app

import (
	"testing"
	"time"

	. "dtm/ui"
)

func BenchmarkWorking(b *testing.B) {
	c := New()
	s := State{Screen: Working, Step: "Finishing the car bodies", Left: "Step 3 of 4", Progress: .6, Ran: time.Hour, Pulse: make([]float64, 40), Card: 1}
	for b.Loop() {
		c.Begin(1280, 720)
		s.Draw(c)
	}
}
