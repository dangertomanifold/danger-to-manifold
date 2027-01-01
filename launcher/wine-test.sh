#!/bin/bash
# Whole path under wine with a local server and stand-in discs: install, launcher, play, update, back, backup, settings.
# ./wine-test.sh <empty work folder>. Needs wine, Xvfb, xdotool, imagemagick (import).
set -e
S=$(cd "$(dirname "$0")" && pwd); T=$1; mkdir -p "$T"/{prog/tools,prog/scripts,srv/download,shots,wp}; T=$(cd "$T" && pwd); cd "$S"
L=$(mkdir -p "$T/discs" && go run ./test/discs "$T/discs")
./build.sh "$T/v1.exe" http://127.0.0.1:8123 "$L"
GOOS=windows go build -o "$T/fake.exe" ./test/fake
cp "$T/fake.exe" "$T/prog/tools/gt2install.exe"; cp "$T/fake.exe" "$T/prog/tools/gt2game.exe"; echo x > "$T/prog/scripts/import-gt4-models.ps1"; echo MIT > "$T/prog/LICENSE"
printf 'Tuning shop, dyno and ECU maps\nUsed cars with hidden faults and an OBD scanner\n' > "$T/n1"; printf 'Your rivals got faster\n' > "$T/n2"
go build -o "$T/release" ./cmd/release
"$T/release" -program "$T/prog" -launcher "$T/v1.exe" -version 1.0 -date "2 January 2027" -notes "$T/n1" -contact mod@example.org -out "$T/srv/download/v1.0"
echo 1 > "$T/prog/scripts/finish-gt4-data.version"; echo x > "$T/prog/scripts/finish-gt4-data.ps1"
echo more >> "$T/prog/tools/gt2game.exe"; cp "$T/v1.exe" "$T/v2.exe"; echo x >> "$T/v2.exe"
"$T/release" -program "$T/prog" -launcher "$T/v2.exe" -version 1.1 -date "14 January 2027" -notes "$T/n2" -contact mod@example.org -previous "$T/srv/download/v1.0/manifest.json" -out "$T/srv/download/v1.1"
sed -i '/"textures": {/,/},/d' "$T"/srv/download/*/manifest.json # the real pack is 1.3 GB
mkdir -p "$T/srv/latest"; ln -sfn ../download/v1.0 "$T/srv/latest/download"
