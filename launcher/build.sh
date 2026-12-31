#!/bin/sh
# Builds the Windows program on Linux: ./build.sh <where to put DangerToManifold.exe> [test server address]
set -e
cd "$(dirname "$0")"
(cd cmd/dtm && go run github.com/tc-hib/go-winres@v0.3.3 make --in winres.json --arch amd64)
F="-s -w -H windowsgui"; [ -n "$2" ] && F="$F -X dtm/core.Feed=$2 -X dtm/core.List=$2/list.json $3"
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -ldflags "$F" -o "$1" ./cmd/dtm
ls -l "$1"
