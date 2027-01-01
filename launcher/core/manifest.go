package core

import (
	"archive/zip"
	"bytes"
	"compress/gzip"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

// Feed is where releases live. A test build points it at a local server with -ldflags "-X dtm/core.Feed=…".
var Feed = "https://github.com/dangertomanifold/danger-to-manifold/releases"

// List is GitHub's own list of releases, needed only for the Beta channel ("latest" never points at a pre-release).
var List = "https://api.github.com/repos/dangertomanifold/danger-to-manifold/releases?per_page=20"

const manifestName = "manifest.json"

// LauncherFile is this very program inside every release, so that it updates itself together with the game.
const LauncherFile = "DangerToManifold.exe"

// File is one file of the program folder and the release asset that holds it. An unchanged file keeps pointing
// at the older release it came with, so an update downloads only what changed.
type File struct {
	Path    string `json:"path"`
	Size    int64  `json:"size"`
	SHA256  string `json:"sha256"`
	Release string `json:"release"`         // the release's tag
	Asset   string `json:"asset"`           // a .gz with this one file, or a .zip with many small ones
	Entry   string `json:"entry,omitempty"` // the name inside the .zip
	Packed  int64  `json:"packed"`          // bytes to download for the asset
}

type Note struct {
	Version string   `json:"version"`
	Tag     string   `json:"tag"`
	Date    string   `json:"date"`
	Notes   []string `json:"notes"`
	Polish  []string `json:"notes_pl,omitempty"`
	Beta    bool     `json:"beta,omitempty"`
}

// In returns the notes in a language, in English when there are no others.
func (n Note) In(l string) []string {
	if l == "pl" && len(n.Polish) > 0 {
		return n.Polish
	}
	return n.Notes
}

// Pack is the HD texture pack, taken from its author's own release.
type Pack struct {
	URL    string   `json:"url"`
	Size   int64    `json:"size"`
	SHA256 string   `json:"sha256"`
	Prefix string   `json:"prefix"`
	Skip   []string `json:"skip"`
}

type Manifest struct {
	Format   int    `json:"format"`
	Version  string `json:"version"`
	Tag      string `json:"tag"`
	Beta     bool   `json:"beta,omitempty"`
	Contact  string `json:"contact"`
	Textures *Pack  `json:"textures,omitempty"`
	Files    []File `json:"files"`
	History  []Note `json:"history"` // newest first, this version included
}

func (m *Manifest) Note() Note {
	for _, n := range m.History {
		if n.Version == m.Version {
			return n
		}
	}
	return Note{Version: m.Version, Tag: m.Tag}
}

func plainName(s string) bool {
	return s != "" && len(s) < 200 && !strings.ContainsAny(s, `/\:?#%"<>| `) && !strings.Contains(s, "..")
}

func (m *Manifest) check() error {
	if m.Format != 1 {
		return errors.New("this version needs a newer launcher, download the installer again")
	}
	if !ValidVersion(m.Version) || len(m.Files) == 0 {
		return errors.New("the version list is damaged")
	}
	seen := map[string]bool{}
	for _, f := range m.Files {
		p := strings.ToLower(f.Path)
		if !filepath.IsLocal(filepath.FromSlash(f.Path)) || strings.ContainsAny(f.Path, `\:`) || seen[p] || p == manifestName ||
			!plainName(f.Release) || !plainName(f.Asset) || len(f.SHA256) != 64 || f.Size < 0 {
			return fmt.Errorf("the version list is damaged at %q", f.Path)
		}
		seen[p] = true
	}
	return nil
}

func readManifest(path string) (*Manifest, error) {
	b, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	return ParseManifest(b)
}

func ParseManifest(b []byte) (*Manifest, error) {
	m := &Manifest{}
	if err := json.Unmarshal(b, m); err != nil {
		return nil, errors.New("the version list is damaged")
	}
	return m, m.check()
}

var client = &http.Client{Transport: &http.Transport{Proxy: http.ProxyFromEnvironment, TLSHandshakeTimeout: 20 * time.Second,
	ResponseHeaderTimeout: 40 * time.Second, IdleConnTimeout: 60 * time.Second, ForceAttemptHTTP2: true}}

var ErrOffline = errors.New("no answer from the download server")

func get(ctx context.Context, url string, from int64) (*http.Response, error) {
	q, err := http.NewRequestWithContext(ctx, "GET", url, nil)
	if err != nil {
		return nil, err
	}
	q.Header.Set("User-Agent", "DangerToManifold-Launcher")
	if from > 0 {
		q.Header.Set("Range", fmt.Sprintf("bytes=%d-", from))
	}
	r, err := client.Do(q)
	if err != nil {
		if ctx.Err() != nil {
			return nil, ctx.Err()
		}
		return nil, fmt.Errorf("%w (%v)", ErrOffline, err)
	}
	if r.StatusCode != 200 && r.StatusCode != 206 {
		r.Body.Close()
		return nil, fmt.Errorf("%w (%s: %s)", ErrOffline, url, r.Status)
	}
	return r, nil
}

func fetch(ctx context.Context, url string, limit int64) ([]byte, error) {
	r, err := get(ctx, url, 0)
	if err != nil {
		return nil, err
	}
	defer r.Body.Close()
	b, err := io.ReadAll(io.LimitReader(r.Body, limit+1))
	if err != nil {
		return nil, fmt.Errorf("%w (%v)", ErrOffline, err)
	}
	if int64(len(b)) > limit {
		return nil, errors.New("the downloaded file has the wrong size")
	}
	return b, nil
}

func assetURL(tag, asset string) string { return Feed + "/download/" + tag + "/" + asset }

// Latest finds the newest version of the channel.
func Latest(ctx context.Context, channel string) (*Manifest, error) {
	url := Feed + "/latest/download/" + manifestName
	if channel == "beta" {
		var list []struct {
			Tag    string `json:"tag_name"`
			Draft  bool
			Assets []struct{ Name string }
		}
		// Without the list the stable version is still found.
		if b, err := fetch(ctx, List, 8<<20); err == nil && json.Unmarshal(b, &list) == nil {
		search:
			for _, r := range list {
				for _, a := range r.Assets {
					if a.Name == manifestName && !r.Draft && plainName(r.Tag) {
						url = assetURL(r.Tag, manifestName)
						break search
					}
				}
			}
		}
	}
	b, err := fetch(ctx, url, 8<<20)
	if err != nil {
		return nil, err
	}
	return ParseManifest(b)
}

// Release loads one particular version, for going back.
func Release(ctx context.Context, tag string) (*Manifest, error) {
	if !plainName(tag) {
		return nil, errors.New("the version list is damaged")
	}
	b, err := fetch(ctx, assetURL(tag, manifestName), 8<<20)
	if err != nil {
		return nil, err
	}
	return ParseManifest(b)
}

func FileSum(path string) (string, error) {
	f, err := os.Open(path)
	if err != nil {
		return "", err
	}
	defer f.Close()
	h := sha256.New()
	if _, err = io.Copy(h, f); err != nil {
		return "", err
	}
	return hex.EncodeToString(h.Sum(nil)), nil
}

// have finds files already on this PC, by checksum, in any installed version.
func (in *Install) have() map[string]string {
	out := map[string]string{}
	for _, m := range in.Installed() {
		for _, f := range m.Files {
			if _, ok := out[f.SHA256]; ok {
				continue
			}
			p := filepath.Join(in.Program(m.Version), filepath.FromSlash(f.Path))
			if s, err := os.Stat(p); err == nil && s.Size() == f.Size {
				out[f.SHA256] = p
			}
		}
	}
	return out
}

// Download tells how many bytes installing this version takes.
func (in *Install) Download(m *Manifest) int64 {
	have, seen, n := in.have(), map[string]bool{}, int64(0)
	for _, f := range m.Files {
		if k := f.Release + "/" + f.Asset; have[f.SHA256] == "" && !seen[k] {
			seen[k] = true
			n += f.Packed
		}
	}
	return n
}

func (m *Manifest) Size() (n int64) {
	for _, f := range m.Files {
		n += f.Size
	}
	return
}

// Add puts a version next to the others. Nothing in use is touched until the whole version is in place and checked.
func (in *Install) Add(ctx context.Context, m *Manifest, progress func(float64)) error {
	if in.Has(m.Version) && in.Check(m.Version) == nil {
		progress(1)
		return nil
	}
	stage := in.Path("versions", ".new-"+m.Version)
	if err := os.RemoveAll(stage); err != nil {
		return err
	}
	if err := os.MkdirAll(stage, 0o755); err != nil {
		return err
	}
	defer os.RemoveAll(stage)

	have := in.have()
	need := map[string][]File{}
	var order []string
	for _, f := range m.Files {
		to := filepath.Join(stage, filepath.FromSlash(f.Path))
		if from := have[f.SHA256]; from != "" {
			if sum, err := FileSum(from); err == nil && sum == f.SHA256 {
				if err := place(from, to); err != nil && !(f.Path == LauncherFile && Guarded(err)) {
					return err
				}
				continue
			}
		}
		k := f.Release + "/" + f.Asset
		if need[k] == nil {
			order = append(order, k)
		}
		need[k] = append(need[k], f)
	}
	var total, done int64
	for _, k := range order {
		total += max(need[k][0].Packed, 1)
	}
	for _, k := range order {
		files := need[k]
		packed := max(files[0].Packed, 1)
		if files[0].Packed > 1<<30 {
			return errors.New("the version list is damaged")
		}
		var err error
		for try := 0; try < 3; try++ {
			if try > 0 {
				select {
				case <-ctx.Done():
				case <-time.After(time.Duration(try*2) * time.Second):
				}
			}
			if err = ctx.Err(); err != nil {
				return err
			}
			if err = in.asset(ctx, stage, files, func(n int64) { progress(float64(done+min(n, packed)) / float64(total)) }); err == nil {
				break
			}
			if files[0].Path == LauncherFile && len(files) == 1 && Guarded(err) {
				err = nil // see SpareMissing
				break
			}
			var disk *os.PathError
			if errors.As(err, &disk) {
				return err // the disk, not the network: trying again will not help
			}
		}
		if err != nil {
			return err
		}
		done += packed
		progress(float64(done) / float64(total))
	}
	b, _ := json.MarshalIndent(m, "", " ")
	if err := WriteFile(filepath.Join(stage, manifestName), b); err != nil {
		return err
	}
	target := in.Program(m.Version)
	if _, err := os.Stat(target); err == nil {
		// A damaged copy of the same version: keep it until the new one has its name.
		old := in.Path("versions", ".old-"+m.Version)
		os.RemoveAll(old)
		if err := os.Rename(target, old); err != nil {
			return err
		}
		if err := os.Rename(stage, target); err != nil {
			os.Rename(old, target)
			return err
		}
		os.RemoveAll(old)
		return nil
	}
	return os.Rename(stage, target)
}

func place(from, to string) error {
	if err := os.MkdirAll(filepath.Dir(to), 0o755); err != nil {
		return err
	}
	if os.Link(from, to) == nil {
		return nil
	}
	s, err := os.Open(from)
	if err != nil {
		return err
	}
	defer s.Close()
	d, err := os.Create(to)
	if err != nil {
		return err
	}
	_, err = io.Copy(d, s)
	if e := d.Close(); err == nil {
		err = e
	}
	return err
}

type counter struct {
	r io.Reader
	n int64
	f func(int64)
}

func (c *counter) Read(b []byte) (int, error) {
	n, err := c.r.Read(b)
	c.n += int64(n)
	c.f(c.n)
	return n, err
}

func (in *Install) asset(ctx context.Context, stage string, files []File, progress func(int64)) error {
	f := files[0]
	r, err := get(ctx, assetURL(f.Release, f.Asset), 0)
	if err != nil {
		return err
	}
	defer r.Body.Close()
	src := &counter{r: io.LimitReader(r.Body, f.Packed+1), f: progress}
	if f.Entry == "" {
		z, err := gzip.NewReader(src)
		if err != nil {
			return fmt.Errorf("%w (%s: %v)", ErrOffline, f.Asset, err)
		}
		for _, q := range files[1:] {
			if q.SHA256 != f.SHA256 {
				return errors.New("the version list is damaged")
			}
		}
		if err := store(stage, f, z); err != nil {
			return err
		}
		for _, q := range files[1:] { // the same content under another name
			if err := place(filepath.Join(stage, filepath.FromSlash(f.Path)), filepath.Join(stage, filepath.FromSlash(q.Path))); err != nil {
				return err
			}
		}
		return nil
	}
	b, err := io.ReadAll(src)
	if err != nil {
		return fmt.Errorf("%w (%v)", ErrOffline, err)
	}
	z, err := zip.NewReader(bytes.NewReader(b), int64(len(b)))
	if err != nil {
		return fmt.Errorf("%w (%s: %v)", ErrOffline, f.Asset, err)
	}
	for _, q := range files {
		e, err := z.Open(q.Entry)
		if err != nil {
			return fmt.Errorf("%s is missing from the download", q.Path)
		}
		err = store(stage, q, e)
		e.Close()
		if err != nil {
			return err
		}
	}
	return nil
}

func store(stage string, f File, r io.Reader) error {
	to := filepath.Join(stage, filepath.FromSlash(f.Path))
	if err := os.MkdirAll(filepath.Dir(to), 0o755); err != nil {
		return err
	}
	d, err := os.Create(to)
	if err != nil {
		return err
	}
	h := sha256.New()
	n, err := io.Copy(io.MultiWriter(d, h), io.LimitReader(r, f.Size+1))
	if e := d.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if n != f.Size || hex.EncodeToString(h.Sum(nil)) != f.SHA256 {
		return fmt.Errorf("%s did not arrive in one piece", f.Path)
	}
	return nil
}

// Check compares an installed version with its own list.
func (in *Install) Check(v string) error {
	m, err := readManifest(filepath.Join(in.Program(v), manifestName))
	if err != nil {
		return err
	}
	for _, f := range m.Files {
		sum, err := FileSum(filepath.Join(in.Program(v), filepath.FromSlash(f.Path)))
		if f.Path == LauncherFile && in.SpareMissing(v) {
			continue
		}
		if err != nil {
			return err
		}
		if sum != f.SHA256 {
			return errors.New(f.Path + " is damaged")
		}
	}
	return nil
}

// Update adds the version, backs the saves up and only then makes it the one Play starts.
func (in *Install) Update(ctx context.Context, m *Manifest, progress func(float64)) error {
	if err := in.Add(ctx, m, progress); err != nil {
		return err
	}
	if err := in.Check(m.Version); err != nil {
		return err
	}
	if err := in.Select(m.Version); err != nil {
		return err
	}
	in.Prune(4)
	return nil
}
