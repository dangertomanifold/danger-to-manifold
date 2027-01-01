package core

import (
	"errors"
	"fmt"
	"os"
	"strings"
	"syscall"
	"testing"
)

func TestGuarded(t *testing.T) {
	for _, n := range []syscall.Errno{225, 226} {
		err := fmt.Errorf("x: %w", &os.PathError{Op: "open", Path: "DangerToManifold.exe", Err: n})
		if !Guarded(err) || !strings.Contains(Explain(err), "antivirus") {
			t.Fatal(err, Explain(err))
		}
	}
	if Guarded(nil) || Guarded(os.ErrNotExist) || Guarded(os.ErrPermission) {
		t.Fatal("not every error is the antivirus")
	}
	err := errors.New("open x: Operation did not complete successfully because the file contains a virus or potentially unwanted software.")
	if !Guarded(err) {
		t.Fatal("the sentence of Windows")
	}
}
