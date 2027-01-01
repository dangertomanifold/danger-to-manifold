#!/bin/sh
# Builds the Windows program on Linux: ./build.sh <where to put DangerToManifold.exe> [test server address] [extra ldflags]
# VERSION=1.1 writes the version of the release into the details of the file; without it, release/version.txt counts.
# The symbols stay in, so that anyone, an antivirus too, can see what the program is made of, and the git stamp stays
# out: the same source and Go version always give the same file. Sign it after this and before cmd/release, which takes
# the checksum of the finished file.
set -e
cd "$(dirname "$0")"
V=${VERSION:-$(tr -d '[:space:]' < ../release/version.txt)}; V=${V%%-*}; while [ "$(echo "$V" | tr -cd . | wc -c)" -lt 3 ]; do V=$V.0; done
(cd cmd/dtm && go run github.com/tc-hib/go-winres@v0.3.3 make --in winres.json --arch amd64 --file-version "$V" --product-version "$V")
F="-H windowsgui"; [ -n "$2" ] && F="$F -X dtm/core.Feed=$2 -X dtm/core.List=$2/list.json $3"
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -buildvcs=false -ldflags "$F" -o "$1" ./cmd/dtm
ls -l "$1"
