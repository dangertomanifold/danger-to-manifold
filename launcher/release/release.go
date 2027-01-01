// Package release turns a finished program folder into the files of one GitHub release.
package release

import (
	"archive/zip"
	"compress/gzip"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"

	"dtm/core"
)

type Options struct {
	Program  string // the folder: tools/gt2game.exe, scripts/…, LICENSE…
	Launcher string // DangerToManifold.exe
	Previous string // manifest.json of the release before, empty for the first one
	Out      string // a new, empty folder
	Version  string
	Date     string
	Notes    []string
	Polish   []string // the same notes in Polish, may be empty
	Contact  string
	Beta     bool
	Textures *core.Pack
}

// SetupName never changes: the download button on the page uses /releases/latest/download/<this name>.
const SetupName = "DangerToManifold-Setup.exe"

const small = 256 << 10

var mail = regexp.MustCompile(`^[^@\s]+@[^@\s]+\.[a-z]{2,}$`)

// Files that would mean game data or a private folder got into the release.
var never = map[string]bool{".bin": true, ".cue": true, ".iso": true, ".raw2352": true, ".vol": true, ".tar": true, ".mcr": true, ".log": true, ".bank": true, ".kn5": true, ".pdb": true}

func Build(o Options) (*core.Manifest, error) {
	if !core.ValidVersion(o.Version) {
		return nil, errors.New("version: use numbers and dots, for example 1.0 or 1.1-beta.1")
	}
	if strings.Contains(o.Version, "-") != o.Beta {
		return nil, errors.New("a beta has a version like 1.1-beta.1, a stable one has only numbers")
	}
	if !mail.MatchString(o.Contact) {
		return nil, errors.New("contact: the mod's own public e-mail is missing (rights card and About page)")
	}
	if len(o.Notes) == 0 || o.Date == "" {
		return nil, errors.New("notes and date are needed for What's new")
	}
	for _, p := range []string{"tools/gt2game.exe", "tools/gt2install.exe", "scripts/import-gt4-models.ps1", "LICENSE"} {
		if _, err := os.Stat(filepath.Join(o.Program, p)); err != nil {
			return nil, fmt.Errorf("the program folder has no %s", p)
		}
	}
	m := &core.Manifest{Format: 1, Version: o.Version, Tag: "v" + o.Version, Beta: o.Beta, Contact: o.Contact, Textures: o.Textures}
	old := map[string]core.File{}
	if o.Previous != "" {
		b, err := os.ReadFile(o.Previous)
		if err != nil {
			return nil, err
		}
		p, err := core.ParseManifest(b)
		if err != nil {
			return nil, err
		}
		if !core.Newer(o.Version, p.Version) {
			return nil, fmt.Errorf("version %s is not newer than %s", o.Version, p.Version)
		}
		for _, f := range p.Files {
			old[f.SHA256] = f
		}
		for _, n := range p.History {
			if !n.Beta || o.Beta { // a stable version's list shows only stable versions
				m.History = append(m.History, n)
			}
		}
		if len(m.History) > 30 {
			m.History = m.History[:30]
		}
	}
	m.History = append([]core.Note{{Version: o.Version, Tag: m.Tag, Date: o.Date, Notes: o.Notes, Polish: o.Polish, Beta: o.Beta}}, m.History...)

	if l, err := os.ReadDir(o.Out); err == nil && len(l) > 0 {
		return nil, errors.New("the output folder is not empty")
	}
	if err := os.MkdirAll(o.Out, 0o755); err != nil {
		return nil, err
	}
	src := map[string]string{core.LauncherFile: o.Launcher}
	err := filepath.WalkDir(o.Program, func(p string, d fs.DirEntry, err error) error {
		if err != nil || d.IsDir() {
			return err
		}
		if !d.Type().IsRegular() {
			return fmt.Errorf("%s is a link", p)
		}
		if never[strings.ToLower(filepath.Ext(p))] {
			return fmt.Errorf("%s must not be in a release", p)
		}
		rel, _ := filepath.Rel(o.Program, p)
		src[filepath.ToSlash(rel)] = p
		return nil
	})
	if err != nil {
		return nil, err
	}
	var names []string
	for n := range src {
		names = append(names, n)
	}
	sort.Strings(names)
	var little []core.File
	made := map[string]core.File{}
	for _, n := range names {
		s, err := os.Stat(src[n])
		if err != nil {
			return nil, err
		}
		sum, err := core.FileSum(src[n])
		if err != nil {
			return nil, err
		}
		f := core.File{Path: n, Size: s.Size(), SHA256: sum}
		if q, ok := old[sum]; ok {
			f.Release, f.Asset, f.Entry, f.Packed = q.Release, q.Asset, q.Entry, q.Packed
		} else if q, ok := made[sum]; ok {
			f.Release, f.Asset, f.Entry, f.Packed = q.Release, q.Asset, q.Entry, q.Packed
		} else if s.Size() <= small {
			f.Release, f.Asset, f.Entry = m.Tag, "files-"+o.Version+".zip", n
			little = append(little, f)
		} else {
			f.Release, f.Asset = m.Tag, sum[:16]+".gz"
			if f.Packed, err = squeeze(src[n], filepath.Join(o.Out, f.Asset)); err != nil {
				return nil, err
			}
		}
		made[sum] = f
		m.Files = append(m.Files, f)
	}
	if len(little) > 0 {
		to := filepath.Join(o.Out, little[0].Asset)
		n, err := bundle(to, little, src)
		if err != nil {
			return nil, err
		}
		for i := range m.Files {
			if m.Files[i].Release == m.Tag && m.Files[i].Entry != "" {
				m.Files[i].Packed = n
			}
		}
	}
	b, _ := json.MarshalIndent(m, "", " ")
	if _, err := core.ParseManifest(b); err != nil {
		return nil, err
	}
	if err := os.WriteFile(filepath.Join(o.Out, "manifest.json"), b, 0o644); err != nil {
		return nil, err
	}
	l, err := os.ReadFile(o.Launcher)
	if err != nil {
		return nil, err
	}
	return m, os.WriteFile(filepath.Join(o.Out, SetupName), l, 0o755)
}

func squeeze(from, to string) (int64, error) {
	s, err := os.Open(from)
	if err != nil {
		return 0, err
	}
	defer s.Close()
	d, err := os.Create(to)
	if err != nil {
		return 0, err
	}
	z, _ := gzip.NewWriterLevel(d, 9)
	_, err = io.Copy(z, s)
	if e := z.Close(); err == nil {
		err = e
	}
	n, _ := d.Seek(0, io.SeekEnd)
	if e := d.Close(); err == nil {
		err = e
	}
	return n, err
}

func bundle(to string, files []core.File, src map[string]string) (int64, error) {
	d, err := os.Create(to)
	if err != nil {
		return 0, err
	}
	z := zip.NewWriter(d)
	for _, f := range files {
		b, e := os.ReadFile(src[f.Path])
		if e != nil {
			d.Close()
			return 0, e
		}
		w, e := z.Create(f.Entry)
		if e == nil {
			_, e = w.Write(b)
		}
		if e != nil {
			d.Close()
			return 0, e
		}
	}
	err = z.Close()
	n, _ := d.Seek(0, io.SeekEnd)
	if e := d.Close(); err == nil {
		err = e
	}
	return n, err
}

// HD is the Simulation texture pack of the gt-2-pc author, without the folder made for the Quest.
var HD = &core.Pack{URL: "https://github.com/dubrovskiy-yevhen-stakelogic/gt-2-pc/releases/download/v1.0.0/GT2-HD-textures-simulation-1.0.0.zip",
	Size: 1324295140, SHA256: "743d84df7b461b2fb91fceba2d69dbcbfe4c3f5d1e8e5fbcfb30926a87b585cd", Prefix: "textures/simulation/", Skip: []string{"_gpu"}}
