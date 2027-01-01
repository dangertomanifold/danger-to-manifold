// Package ui draws the whole window in software, so it looks the same on every PC and needs no runtime.
package ui

import (
	"dtm/lang"

	"bytes"
	"embed"
	"image"
	"image/color"
	_ "image/jpeg"
	_ "image/png"
	"math"
	"strings"

	"golang.org/x/image/draw"
	"golang.org/x/image/font"
	"golang.org/x/image/font/opentype"
	"golang.org/x/image/font/sfnt"
	"golang.org/x/image/math/fixed"
	"golang.org/x/image/vector"
)

//go:embed assets/*
var assets embed.FS

// Logical size of the window. Everything is laid out in these units.
const W, H = 1280, 720

type C = color.NRGBA

// The colours shared with the game (palette 1).
var (
	Blue   = C{78, 156, 255, 255}
	Red    = C{236, 42, 48, 255}
	Grey   = C{128, 136, 150, 255}
	Soft   = C{186, 193, 205, 255}
	White  = C{240, 243, 248, 255}
	Back   = C{9, 10, 16, 255}
	Panel  = C{12, 15, 24, 226}
	Line   = C{78, 156, 255, 105}
	Amber  = C{255, 196, 61, 255}
	Green  = C{86, 214, 130, 255}
	DarkTx = C{6, 14, 30, 255}
)

func A(c C, a uint8) C { c.A = a; return c }

type Face int

const (
	Title Face = iota
	Regular
	Bold
)

type Canvas struct {
	Img   *image.RGBA
	S     float64
	Hits  []Hit
	fonts [3]*sfnt.Font
	faces map[[2]int]font.Face
	pics  map[string]image.Image
	scale map[string]*image.RGBA
	key   string
	kept  *image.RGBA
}

// Hit is something the player can point at or reach with the keyboard or pad.
type Hit struct {
	ID         string
	X, Y, W, H float64
}

func New() *Canvas {
	c := &Canvas{pics: map[string]image.Image{}}
	for i, n := range []string{"title", "regular", "bold"} {
		b, err := assets.ReadFile("assets/" + n + ".ttf")
		if err == nil {
			c.fonts[i], err = opentype.Parse(b)
		}
		if err != nil {
			panic(err)
		}
	}
	return c
}

func (c *Canvas) Begin(w, h int) {
	s := math.Min(float64(w)/W, float64(h)/H)
	if c.Img == nil || c.Img.Rect.Dx() != w || c.Img.Rect.Dy() != h {
		c.Img = image.NewRGBA(image.Rect(0, 0, w, h))
		c.S, c.faces, c.scale = s, map[[2]int]font.Face{}, map[string]*image.RGBA{}
	}
	c.Hits = c.Hits[:0]
}

// Keep draws what does not change under a key only once and copies it from then on. Nothing in it may be a Hit.
func (c *Canvas) Keep(key string, draw func()) {
	if c.kept != nil && c.key == key && c.kept.Rect == c.Img.Rect {
		copy(c.Img.Pix, c.kept.Pix)
		return
	}
	draw()
	if c.kept == nil || c.kept.Rect != c.Img.Rect {
		c.kept = image.NewRGBA(c.Img.Rect)
	}
	copy(c.kept.Pix, c.Img.Pix)
	c.key = key
}

func (c *Canvas) face(f Face, size float64) font.Face {
	k := [2]int{int(f), int(size * 10)}
	if v, ok := c.faces[k]; ok {
		return v
	}
	v, err := opentype.NewFace(c.fonts[f], &opentype.FaceOptions{Size: size * c.S, DPI: 72, Hinting: font.HintingNone})
	if err != nil {
		panic(err)
	}
	c.faces[k] = v
	return v
}

func (c *Canvas) TextW(f Face, size float64, s string) float64 {
	s = lang.T(s)
	return float64(font.MeasureString(c.face(f, size), s)) / 64 / c.S
}

// Text draws one line. y is the baseline; align is -1 left, 0 middle, 1 right.
func (c *Canvas) Text(f Face, size, x, y float64, align int, col C, s string) {
	s = lang.T(s)
	w := c.TextW(f, size, s)
	x -= w * float64(align+1) / 2
	d := font.Drawer{Dst: c.Img, Src: image.NewUniform(col), Face: c.face(f, size), Dot: fixed.Point26_6{X: fixed.Int26_6(x * c.S * 64), Y: fixed.Int26_6(y * c.S * 64)}}
	d.DrawString(s)
}

func (c *Canvas) Wrap(f Face, size, width float64, s string) []string {
	s = lang.T(s)
	var out []string
	for _, para := range strings.Split(s, "\n") {
		l := ""
		for _, w := range strings.Fields(para) {
			t := strings.TrimSpace(l + " " + w)
			if l != "" && c.TextW(f, size, t) > width {
				out = append(out, l)
				t = w
			}
			l = t
		}
		out = append(out, l)
	}
	return out
}

// Para draws wrapped text and returns the baseline for whatever follows.
func (c *Canvas) Para(f Face, size, x, y, width, lead float64, col C, s string) float64 {
	for _, l := range c.Wrap(f, size, width, s) {
		c.Text(f, size, x, y, -1, col, l)
		y += lead
	}
	return y
}

// Fit cuts text in the middle, for long folder names.
func (c *Canvas) Fit(f Face, size, width float64, s string) string {
	s = lang.T(s)
	if c.TextW(f, size, s) <= width {
		return s
	}
	r := []rune(s)
	for n := len(r) - 1; n > 4; n-- {
		t := string(r[:n/2]) + "…" + string(r[len(r)-n+n/2:])
		if c.TextW(f, size, t) <= width {
			return t
		}
	}
	return s
}

func (c *Canvas) path(src image.Image, x0, y0, x1, y1 float64, build func(r *vector.Rasterizer, p func(x, y float64) (float32, float32))) {
	b := image.Rect(int(math.Floor(x0*c.S))-1, int(math.Floor(y0*c.S))-1, int(math.Ceil(x1*c.S))+1, int(math.Ceil(y1*c.S))+1).Intersect(c.Img.Rect)
	if b.Empty() {
		return
	}
	r := vector.NewRasterizer(b.Dx(), b.Dy())
	build(r, func(x, y float64) (float32, float32) {
		return float32(x*c.S - float64(b.Min.X)), float32(y*c.S - float64(b.Min.Y))
	})
	r.Draw(c.Img, b, src, b.Min)
}

type grad struct {
	a, b   C
	y0, y1 float64
}

func (g grad) ColorModel() color.Model { return color.NRGBAModel }
func (g grad) Bounds() image.Rectangle { return image.Rect(-1e6, -1e6, 1e6, 1e6) }
func (g grad) At(_, y int) color.Color {
	t := math.Max(0, math.Min(1, (float64(y)-g.y0)/(g.y1-g.y0)))
	m := func(p, q uint8) uint8 { return uint8(float64(p) + (float64(q)-float64(p))*t) }
	return C{m(g.a.R, g.b.R), m(g.a.G, g.b.G), m(g.a.B, g.b.B), m(g.a.A, g.b.A)}
}

func round(r *vector.Rasterizer, p func(x, y float64) (float32, float32), x, y, w, h, q float64, back bool) {
	q = math.Min(q, math.Min(w, h)/2)
	k := q * .4477
	type pt struct{ x, y float64 }
	s := []pt{{x + q, y}, {x + w - q, y}, {x + w - k, y}, {x + w, y + k}, {x + w, y + q}, {x + w, y + h - q}, {x + w, y + h - k}, {x + w - k, y + h}, {x + w - q, y + h}, {x + q, y + h}, {x + k, y + h}, {x, y + h - k}, {x, y + h - q}, {x, y + q}, {x, y + k}, {x + k, y}, {x + q, y}}
	if back {
		for i, j := 0, len(s)-1; i < j; i, j = i+1, j-1 {
			s[i], s[j] = s[j], s[i]
		}
	}
	a, b := p(s[0].x, s[0].y)
	r.MoveTo(a, b)
	i := 1
	line := func() { a, b := p(s[i].x, s[i].y); r.LineTo(a, b); i++ }
	cube := func() {
		a, b := p(s[i].x, s[i].y)
		e, f := p(s[i+1].x, s[i+1].y)
		g, h := p(s[i+2].x, s[i+2].y)
		r.CubeTo(a, b, e, f, g, h)
		i += 3
	}
	for i < len(s) {
		if back {
			cube()
			line()
		} else {
			line()
			cube()
		}
	}
	r.ClosePath()
}

func (c *Canvas) Box(x, y, w, h, q float64, col C) { c.Grad(x, y, w, h, q, col, col) }

func (c *Canvas) Grad(x, y, w, h, q float64, a, b C) {
	var src image.Image = image.NewUniform(a)
	if a != b {
		src = grad{a, b, y * c.S, (y + h) * c.S}
	}
	c.path(src, x, y, x+w, y+h, func(r *vector.Rasterizer, p func(x, y float64) (float32, float32)) { round(r, p, x, y, w, h, q, false) })
}

func (c *Canvas) Edge(x, y, w, h, q, t float64, col C) {
	c.path(image.NewUniform(col), x, y, x+w, y+h, func(r *vector.Rasterizer, p func(x, y float64) (float32, float32)) {
		round(r, p, x, y, w, h, q, false)
		round(r, p, x+t, y+t, w-2*t, h-2*t, math.Max(0, q-t), true)
	})
}

// Lines strokes a polyline with rounded joints.
func (c *Canvas) Lines(t float64, col C, q ...float64) {
	x0, y0, x1, y1 := q[0], q[1], q[0], q[1]
	for i := 0; i < len(q); i += 2 {
		x0, x1, y0, y1 = math.Min(x0, q[i]), math.Max(x1, q[i]), math.Min(y0, q[i+1]), math.Max(y1, q[i+1])
	}
	b := image.Rect(int((x0-t)*c.S)-1, int((y0-t)*c.S)-1, int((x1+t)*c.S)+2, int((y1+t)*c.S)+2).Intersect(c.Img.Rect)
	if b.Empty() {
		return
	}
	// Distance to the nearest segment: exact joints and no overlap in see-through colours.
	for py := b.Min.Y; py < b.Max.Y; py++ {
		for px := b.Min.X; px < b.Max.X; px++ {
			x, y, d := (float64(px)+.5)/c.S, (float64(py)+.5)/c.S, 1e9
			for i := 0; i+3 < len(q); i += 2 {
				ax, ay, bx, by := q[i], q[i+1], q[i+2]-q[i], q[i+3]-q[i+1]
				u := 0.0
				if n := bx*bx + by*by; n > 0 {
					u = math.Max(0, math.Min(1, ((x-ax)*bx+(y-ay)*by)/n))
				}
				d = math.Min(d, math.Hypot(x-ax-bx*u, y-ay-by*u))
			}
			v := math.Max(0, math.Min(1, (t/2-d)*c.S+.5)) * float64(col.A) / 255
			if v <= 0 {
				continue
			}
			o := c.Img.PixOffset(px, py)
			s := c.Img.Pix[o : o+4 : o+4]
			s[0] = uint8(float64(s[0])*(1-v) + float64(col.R)*v)
			s[1] = uint8(float64(s[1])*(1-v) + float64(col.G)*v)
			s[2] = uint8(float64(s[2])*(1-v) + float64(col.B)*v)
			s[3] = 255
		}
	}
}

func (c *Canvas) Poly(col C, q ...float64) {
	x0, y0, x1, y1 := q[0], q[1], q[0], q[1]
	for i := 0; i < len(q); i += 2 {
		x0, x1, y0, y1 = math.Min(x0, q[i]), math.Max(x1, q[i]), math.Min(y0, q[i+1]), math.Max(y1, q[i+1])
	}
	c.path(image.NewUniform(col), x0, y0, x1, y1, func(r *vector.Rasterizer, p func(x, y float64) (float32, float32)) {
		a, b := p(q[0], q[1])
		r.MoveTo(a, b)
		for i := 2; i < len(q); i += 2 {
			a, b = p(q[i], q[i+1])
			r.LineTo(a, b)
		}
		r.ClosePath()
	})
}

// Pic draws an embedded picture; the resized copy is kept, so redrawing is cheap.
func (c *Canvas) Pic(name string, x, y, w, h float64) {
	r := image.Rect(int(x*c.S), int(y*c.S), int(math.Ceil((x+w)*c.S)), int(math.Ceil((y+h)*c.S)))
	im := c.scale[name]
	if im == nil || im.Rect.Size() != r.Size() {
		src := c.pics[name]
		if src == nil {
			b, err := assets.ReadFile("assets/" + name)
			if err != nil {
				return
			}
			if src, _, err = image.Decode(bytes.NewReader(b)); err != nil {
				return
			}
			c.pics[name] = src
		}
		im = image.NewRGBA(image.Rectangle{Max: r.Size()})
		draw.CatmullRom.Scale(im, im.Rect, src, src.Bounds(), draw.Src, nil)
		c.scale[name] = im
	}
	draw.Draw(c.Img, r, im, image.Point{}, draw.Over)
}

func (c *Canvas) Shade(x, y, w, h float64, a, b C, across bool) {
	r := image.Rect(int(x*c.S), int(y*c.S), int(math.Ceil((x+w)*c.S)), int(math.Ceil((y+h)*c.S))).Intersect(c.Img.Rect)
	n := r.Dy()
	if across {
		n = r.Dx()
	}
	for i := 0; i < n; i++ {
		g := grad{a, b, 0, float64(n)}.At(0, i)
		q := image.Rect(r.Min.X, r.Min.Y+i, r.Max.X, r.Min.Y+i+1)
		if across {
			q = image.Rect(r.Min.X+i, r.Min.Y, r.Min.X+i+1, r.Max.Y)
		}
		draw.Draw(c.Img, q, image.NewUniform(g), image.Point{}, draw.Over)
	}
}

func (c *Canvas) At(x, y float64) string {
	for i := len(c.Hits) - 1; i >= 0; i-- {
		if h := c.Hits[i]; x >= h.X && x < h.X+h.W && y >= h.Y && y < h.Y+h.H {
			return h.ID
		}
	}
	return ""
}
