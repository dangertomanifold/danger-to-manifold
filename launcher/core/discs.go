package core

import (
	"crypto/sha1"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

// The two discs the mod is built from. (Variables only so that the test build can use made-up discs.)
var (
	gt2Exe = "3030aa271c0a4022fc69ce09d76a6bc75e69a32a"                         // SCUS_944.88 of Simulation v1.2
	gt4Toc = "9ea0707b27466488fe14f68ebace3af31759efb13559d13584a3c714ef35a43c" // file table of SCUS-97328 v1.01
)

// Refused is a disc problem written for the player.
type Refused struct{ Text string }

func (r Refused) Error() string { return r.Text }

func no(s string) error { return Refused{s} }

type image struct {
	f             *os.File
	size          int64
	sector, start int64
}

func (d *image) read(lba, n int64) ([]byte, error) {
	out := make([]byte, 0, n)
	for ; n > 0; lba, n = lba+1, n-2048 {
		b := make([]byte, min(n, 2048))
		if _, err := d.f.ReadAt(b, lba*d.sector+d.start); err != nil {
			return nil, err
		}
		out = append(out, b...)
	}
	return out, nil
}

type entry struct {
	name      string
	lba, size int64
}

func (d *image) root() ([]entry, error) {
	pvd, err := d.read(16, 2048)
	if err != nil || string(pvd[1:6]) != "CD001" {
		return nil, errors.New("no disc table")
	}
	le := binary.LittleEndian
	lba, size := int64(le.Uint32(pvd[158:])), int64(le.Uint32(pvd[166:]))
	if size > 1<<20 {
		return nil, errors.New("no disc table")
	}
	dir, err := d.read(lba, size)
	if err != nil {
		return nil, err
	}
	var out []entry
	for p := 0; p < len(dir); {
		n := int(dir[p])
		if n == 0 {
			p = (p/2048 + 1) * 2048
			continue
		}
		if n < 34 || p+n > len(dir) || 33+int(dir[p+32]) > n {
			return nil, errors.New("damaged disc table")
		}
		r := dir[p : p+n]
		name, _, _ := strings.Cut(string(r[33:33+int(r[32])]), ";")
		out = append(out, entry{name, int64(le.Uint32(r[2:])), int64(le.Uint32(r[10:]))})
		p += n
	}
	return out, nil
}

func cueTrack(path string) (string, error) {
	b, err := os.ReadFile(path)
	if err != nil {
		return "", err
	}
	if len(b) > 1<<16 {
		return "", no("This CUE file does not look right. Choose the BIN file next to it.")
	}
	var bins []string
	for _, l := range strings.Split(strings.TrimPrefix(string(b), "\ufeff"), "\n") {
		l = strings.TrimSpace(l)
		if len(l) < 5 || !strings.EqualFold(l[:5], "FILE ") {
			continue
		}
		if a, z := strings.Index(l, `"`), strings.LastIndex(l, `"`); a >= 0 && z > a {
			bins = append(bins, l[a+1:z])
		}
	}
	if len(bins) != 1 {
		return "", no("This CUE file does not point to one BIN file. Make the copy again as a single BIN and CUE.")
	}
	p := bins[0]
	if !filepath.IsAbs(p) {
		p = filepath.Join(filepath.Dir(path), p)
	}
	if _, err := os.Stat(p); err != nil {
		return "", no("The BIN file is missing. Keep the CUE and the BIN in the same folder, with their original names.")
	}
	return p, nil
}

func open(path string) (*image, error) {
	f, err := os.Open(path)
	if err != nil {
		if errors.Is(err, os.ErrNotExist) {
			return nil, no("This file is not there any more. If it is on a USB drive, plug the drive in.")
		}
		return nil, no("Windows does not let the installer read this file. Close other programs that use it and try again.")
	}
	s, err := f.Stat()
	if err != nil || s.IsDir() {
		f.Close()
		return nil, no("This is a folder. Choose the disc image itself.")
	}
	d := &image{f: f, size: s.Size(), sector: 2048}
	head := make([]byte, 12)
	f.ReadAt(head, 0)
	if hex.EncodeToString(head) == "00ffffffffffffffffffff00" {
		mode := make([]byte, 1)
		f.ReadAt(mode, 16*2352+15)
		d.sector, d.start = 2352, 24
		if mode[0] == 1 {
			d.start = 16
		}
	}
	return d, nil
}

var archives = map[string]string{".zip": "ZIP", ".7z": "7Z", ".rar": "RAR", ".chd": "CHD", ".cso": "CSO", ".ecm": "ECM", ".pbp": "PBP", ".gz": "GZ"}

// CheckDisc looks at the chosen file. slot 0 is GT2, slot 1 is GT4. It returns the file to use, and a Refused
// error says in plain words what is wrong.
func CheckDisc(slot int, path string) (string, error) {
	ext := strings.ToLower(filepath.Ext(path))
	if n := archives[ext]; n != "" {
		if slot == 0 {
			return "", no("This is a packed " + n + " file. Unpack it first, then choose the BIN or CUE inside.")
		}
		return "", no("This is a packed " + n + " file. Unpack it first, then choose the ISO inside.")
	}
	if ext == ".cue" {
		p, err := cueTrack(path)
		if err != nil {
			return "", err
		}
		path = p
	}
	d, err := open(path)
	if err != nil {
		return "", err
	}
	defer d.f.Close()
	files, err := d.root()
	if err != nil {
		if d.size < 100<<20 {
			return "", no("This file is too small to be a disc image. Choose the BIN or ISO itself.")
		}
		return "", no("This is not a disc image the installer can read. Make a new copy from your own disc.")
	}
	id := ""
	var exe entry
	for _, f := range files {
		if len(f.name) == 11 && f.name[4] == '_' && f.name[8] == '.' && f.name[0] == 'S' {
			id, exe = f.name[:4]+"-"+f.name[5:8]+f.name[9:], f
		}
	}
	switch id {
	case "SCUS-94488", "SCUS-94455", "SCES-12380", "SCES-02380", "SCPS-10116", "SCPS-10117":
		if slot == 1 {
			return "", no("This is Gran Turismo 2. Gran Turismo 4 goes here: the American disc, version 1.01.")
		}
	case "SCUS-97328", "SCES-51719", "SCPS-17001", "SCUS-97436":
		if slot == 0 {
			return "", no("This is Gran Turismo 4. Gran Turismo 2 goes here: the American Simulation disc, version 1.2.")
		}
	}
	if slot == 0 {
		return path, checkGT2(d, id, exe)
	}
	return path, checkGT4(d, id, files)
}

func checkGT2(d *image, id string, exe entry) error {
	switch {
	case id == "SCUS-94455":
		return no("This is the Arcade disc. The mod needs the other disc from the same box, Simulation.")
	case strings.HasPrefix(id, "SCES"):
		return no("This is the European version. The mod needs the American Simulation disc, marked SCUS-94488, version 1.2.")
	case strings.HasPrefix(id, "SCPS"):
		return no("This is the Japanese version. The mod needs the American Simulation disc, marked SCUS-94488, version 1.2.")
	case id != "SCUS-94488":
		return no("This is a different game. The mod needs the American Gran Turismo 2 Simulation disc, version 1.2.")
	case d.sector != 2352 || d.size%2352 != 0:
		return no("This copy has no music and films in it. Copy the disc again as BIN and CUE, not as ISO.")
	}
	if exe.size > 16<<20 {
		return no("This copy is damaged. Make a new one from your disc.")
	}
	b, err := d.read(exe.lba, exe.size)
	if err != nil {
		return no("This copy is cut short. Make a new one from your disc.")
	}
	if h := sha1.Sum(b); hex.EncodeToString(h[:]) != gt2Exe {
		return no("Right disc, wrong version: this is not a clean 1.2. Earlier prints (1.0 and 1.1) and patched copies will not work.")
	}
	return nil
}

func checkGT4(d *image, id string, files []entry) error {
	switch {
	case strings.HasPrefix(id, "SCES"):
		return no("This is the European version. The mod needs the American disc, marked SCUS-97328, version 1.01.")
	case strings.HasPrefix(id, "SCPS"), strings.HasPrefix(id, "SCAJ"), strings.HasPrefix(id, "SCKA"):
		return no("This is the Asian version. The mod needs the American disc, marked SCUS-97328, version 1.01.")
	case id != "SCUS-97328" && id != "SCUS-97436":
		return no("This is a different game. The mod needs the American Gran Turismo 4 disc, version 1.01.")
	case d.sector != 2048:
		return no("This copy has an unusual format. Copy the disc again as a plain ISO file.")
	}
	for _, f := range files {
		if f.name == "GT4.VOL" {
			sum, err := gt4Table(d, f)
			if err != nil {
				return no("This copy is damaged or cut short. Make a new ISO from your disc.")
			}
			if sum != gt4Toc {
				return no("Right game, wrong version: this is not a clean 1.01. The first print (1.00) and modded copies will not work.")
			}
			if last := f.lba*2048 + f.size; last > d.size {
				return no("This copy is cut short. Make a new ISO from your disc.")
			}
			return nil
		}
	}
	return no("This copy is damaged or cut short. Make a new ISO from your disc.")
}

// gt4Table is the same fingerprint the converter asks for later (scripts/gt4_iso.py), so a wrong disc is refused here
// and not an hour into the installation.
func gt4Table(d *image, vol entry) (string, error) {
	le := binary.LittleEndian
	at := func(off, n int64) ([]byte, error) {
		b := make([]byte, n)
		_, err := io.ReadFull(io.NewSectionReader(d.f, off, n), b)
		return b, err
	}
	var head []byte
	var base int64
	for s := int64(0); s < min(10000, vol.size/2048); s++ {
		b, err := at(vol.lba*2048+s*2048, 20)
		if err != nil {
			return "", err
		}
		if m := string(b[:4]); (m == "RoFS" || m == "\xad\x90\xb9\xac") && le.Uint32(b[4:]) == 0x30001 {
			head, base = b, vol.lba*2048+s*2048
			break
		}
	}
	if head == nil {
		return "", errors.New("no table")
	}
	count := int64(le.Uint16(head[18:]))
	raw, err := at(base+64, 4*(count+1))
	if err != nil {
		return "", err
	}
	off := make([]int64, count+1)
	for i := range off {
		v := le.Uint32(raw[i*4:])
		if string(head[:4]) != "RoFS" {
			v ^= uint32(i+1) * 0x14ac327a
		}
		off[i] = int64(v)
	}
	h := sha256.New()
	h.Write(head)
	h.Write(raw)
	for i := range off[1:] {
		n := off[i+1] - off[i]
		if n <= 0 || n > 65536 {
			return "", errors.New("damaged table")
		}
		b, err := at(base+off[i], n)
		if err != nil {
			return "", err
		}
		h.Write(b)
	}
	return hex.EncodeToString(h.Sum(nil)), nil
}

// FindDiscs looks through the usual folders for both discs. found is called for each disc that passes the check.
func FindDiscs(dirs []string, limit time.Duration, found func(slot int, path string)) {
	end := time.Now().Add(limit)
	type cand struct {
		path string
		slot int
		dir  int
	}
	var list []cand
	seen := map[string]bool{}
	var walk func(dir string, depth, n int)
	walk = func(dir string, depth, n int) {
		if key := strings.ToLower(filepath.Clean(dir)); seen[key] || time.Now().After(end) {
			return
		} else {
			seen[key] = true
		}
		es, err := os.ReadDir(dir)
		if err != nil {
			return
		}
		for _, e := range es {
			p, name := filepath.Join(dir, e.Name()), strings.ToLower(e.Name())
			if e.IsDir() {
				if depth > 0 && name[0] != '.' && name[0] != '$' && !skipDir[name] {
					walk(p, depth-1, n)
				}
				continue
			}
			s, err := e.Info()
			if err != nil || s.Mode()&os.ModeType != 0 {
				continue
			}
			switch x := filepath.Ext(name); {
			case (x == ".bin" || x == ".img") && s.Size() > 300<<20 && s.Size() < 900<<20:
				list = append(list, cand{p, 0, n})
			case x == ".iso" && s.Size() > 3<<30:
				list = append(list, cand{p, 1, n})
			}
		}
	}
	for i, d := range dirs {
		walk(d, 3, i)
	}
	sort.SliceStable(list, func(i, j int) bool { return list[i].dir < list[j].dir })
	var got [2]bool
	for _, c := range list {
		if got[c.slot] || time.Now().After(end) {
			continue
		}
		if p, err := CheckDisc(c.slot, c.path); err == nil {
			got[c.slot] = true
			found(c.slot, p)
		}
	}
}

var skipDir = map[string]bool{"windows": true, "program files": true, "program files (x86)": true, "programdata": true, "appdata": true,
	"node_modules": true, "system volume information": true, "recovery": true, "perflogs": true}
