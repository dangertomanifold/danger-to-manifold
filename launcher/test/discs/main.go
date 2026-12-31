// Discs makes two empty stand-in disc images that only a test build accepts, and prints the checksums it needs.
package main

import (
	"bytes"
	"crypto/sha1"
	"crypto/sha256"
	"encoding/binary"
	"fmt"
	"os"
)

func root(name string, size int, extra string) []byte {
	b := make([]byte, 22*2048)
	copy(b[16*2048:], "\x01CD001\x01")
	le := binary.LittleEndian
	le.PutUint32(b[16*2048+158:], 20)
	le.PutUint32(b[16*2048+166:], 2048)
	p := 20 * 2048
	add := func(id string, lba, n int) {
		l := 34 + len(id)
		b[p], b[p+32] = byte(l), byte(len(id))
		le.PutUint32(b[p+2:], uint32(lba))
		le.PutUint32(b[p+10:], uint32(n))
		copy(b[p+33:], id)
		p += l
	}
	add(name, 21, size)
	if extra != "" {
		add(extra, 30, 2048*20)
	}
	return b
}

func main() {
	d := os.Args[1]
	a := root("SCUS_944.88;1", 2048, "")
	f, _ := os.Create(d + "/GT2 Simulation.bin")
	for i := 0; i < len(a)/2048; i++ {
		s := make([]byte, 2352)
		copy(s, "\x00\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\x00")
		s[15] = 2
		copy(s[24:], a[i*2048:(i+1)*2048])
		f.Write(s)
	}
	f.Truncate(2352 * 300000)
	f.Close()
	g, _ := os.Create(d + "/GT4.iso")
	g.Write(root("SCUS_973.28;1", 2048, "GT4.VOL;1"))
	h := make([]byte, 20)
	copy(h, "RoFS")
	binary.LittleEndian.PutUint32(h[4:], 0x30001)
	binary.LittleEndian.PutUint16(h[18:], 1)
	raw := make([]byte, 8)
	binary.LittleEndian.PutUint32(raw, 100)
	binary.LittleEndian.PutUint32(raw[4:], 200)
	g.WriteAt(h, 30*2048)
	g.WriteAt(raw, 30*2048+64)
	g.Truncate(3<<30 + 2048)
	g.Close()
	fmt.Printf("-X dtm/core.gt2Exe=%x -X dtm/core.gt4Toc=%x", sha1.Sum(make([]byte, 2048)), sha256.Sum256(bytes.Join([][]byte{h, raw, make([]byte, 100)}, nil)))
}
