package core

import (
	"context"
	"errors"
	"strings"
	"time"
)

// errNoNet: the converter fetches its own tools first, and that did not work.
var errNoNet = errors.New("the tools for the conversion could not be downloaded")

// Waits are the pauses before the converter is started again after a lost connection.
var Waits = []time.Duration{10 * time.Second, 20 * time.Second, 40 * time.Second}

// offline tells whether a line of the converter is about a failed download. It is the last thing PowerShell, Python
// and dotnet say about it; the line after it is only "failed (exit code 1)".
func offline(line string) bool {
	t := strings.ToLower(line)
	for _, s := range []string{"cannot download", "download failed", "urlopen error", "http error", "getaddrinfo", "nu1301",
		"remote end closed connection", "errno 11001", "winerror 10054", "winerror 10060", "winerror 10061", "incompleteread", "ssl: "} {
		if strings.Contains(t, s) {
			return true
		}
	}
	return false
}

func pause(ctx context.Context, d time.Duration) error {
	select {
	case <-ctx.Done():
		return ctx.Err()
	case <-time.After(d):
		return nil
	}
}
