#!/bin/bash
# Second part of the wine test: clicks through everything. ./wine-run.sh <the folder from wine-test.sh>
cd "$1"; T=$PWD
python3 -m http.server 8123 --bind 127.0.0.1 -d srv >/dev/null 2>&1 & A=$!
Xvfb :77 -screen 0 1366x820x24 >/dev/null 2>&1 & B=$!
trap 'kill $A $B; env -i PATH=$PATH HOME=$T WINEPREFIX=$T/wp wineserver -k' EXIT
W="env -i PATH=$PATH HOME=$T DISPLAY=:77 WINEPREFIX=$T/wp WINEDEBUG=-all"
export DISPLAY=:77
[ -d wp/drive_c/windows ] || $W wineboot -i >/dev/null 2>&1
P=wp/drive_c/windows/system32/WindowsPowerShell/v1.0; mkdir -p $P; rm -f $P/powershell.exe; cp fake.exe $P/powershell.exe
D=$(ls -d wp/drive_c/users/*/ | grep -v Public | head -1)Downloads; [ -L "$D" ] && rm "$D"; mkdir -p "$D"; cp --sparse=always discs/* "$D/"
G="wp/drive_c/Games/Danger to Manifold"
start() { $W wine "$1" >/dev/null 2>&1 & sleep ${2:-5}; }
at() { eval $(xdotool search --name "^Danger to Manifold$" getwindowgeometry --shell 2>/dev/null | head -5); K=$(echo "$WIDTH/1280" | bc -l); xdotool mousemove $(printf %.0f $(echo "$X+$1*$K" | bc -l)) $(printf %.0f $(echo "$Y+$2*$K" | bc -l)); sleep .15; [ -n "$3" ] || xdotool click 1; sleep ${4:-.5}; }
shot() { import -window root "shots/$1.png"; }
cp v1.exe Setup.exe; start Setup.exe 9; shot 01-found
at 70 477; shot 02-owned; at 1140 626; shot 03-place; at 1140 626; shot 03-notice; at 1140 626 "" 4; shot 04-working
for i in $(seq 40); do grep -q " done" "$G/logs/install.log" 2>/dev/null && break; sleep 1; done; sleep 1; shot 05-done
cat "$G/logs/install.log"; ls -R "$G" | head -60; cat "$G/install.json"
at 140 528; sleep 1; shot 06-home
at 230 338 "" 5; cat "$G/data/played.txt"; shot 07-after-play
mkdir -p "$G/data/saves/simulation"; echo day1 > "$G/data/saves/simulation/career.bin"
ln -sfn ../download/v1.1 srv/latest/download; at 1251 17; sleep 2
start "$G/DangerToManifold.exe" 5; shot 08-update; at 1159 94 "" 4; shot 09-updated
ls "$G/versions" "$G/backups"; cmp "$G/DangerToManifold.exe" v2.exe && echo "launcher renewed itself"
at 230 414; shot 10-versions; at 1141 265 "" 2; shot 11-back; grep '"Version"' "$G/install.json"; at 100 628
at 230 459; at 150 181 "" 2; shot 12-saves; at 100 628
xdotool key Down Down; sleep .3; at 230 504; at 1192 270; at 1192 348; shot 13-graphics; cat "$G"/data/saves/simulation/settings.txt.overlay
at 100 628; touch "$G/data/crash"; at 230 338 "" 5; shot 14-crashed
at 230 594; shot 15-report; at 160 379 "" 3; shot 16-mail; R="$G/logs/report/DangerToManifold-report.txt"; cat "$R"
grep -i "$(whoami)" "$R" && echo "THE USER NAME IS IN THE REPORT"; at 410 379; sleep .3; echo "clipboard: $(timeout 5 xclip -o -selection clipboard 2>&1)"
at 1251 17; sleep 1; find wp/drive_c/users -name "Danger*.lnk"
$W wine reg query 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\DangerToManifold' 2>/dev/null
