#!/bin/sh
# A trial that installs without GitHub: ./trial.sh <program folder> <new output folder> [extra ldflags]
set -e
cd "$(dirname "$0")"; O=$2; mkdir -p "$O/release/download" "$O/release/latest/download"
./build.sh "$O/DangerToManifold-Trial.exe" local "$3"
echo "Trial version, not published" > "$O.notes"
go run ./cmd/release -program "$1" -launcher "$O/DangerToManifold-Trial.exe" -version 0.9.12 -notes "$O.notes" -contact dangertomanifold.mod@gmail.com -out "$O/release/download/v0.9.12"
mv "$O/release/download/v0.9.12/DangerToManifold-Setup.exe" "$O.setup" # the same program is already next to the folder
cp "$O/release/download/v0.9.12/manifest.json" "$O/release/latest/download/"
