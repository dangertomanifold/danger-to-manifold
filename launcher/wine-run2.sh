#!/bin/bash
# Third part: closing in the middle and carrying on, a wrong disc, the uninstaller. After wine-run.sh, same folder.
cd "$1"; T=$PWD; export DISPLAY=:78
python3 -m http.server 8123 --bind 127.0.0.1 -d srv >/dev/null 2>&1 & A=$!
Xvfb :78 -screen 0 1366x820x24 >/dev/null 2>&1 & B=$!
trap 'kill $A $B; env -i PATH=$PATH HOME=$T WINEPREFIX=$T/wp wineserver -k' EXIT
W="env -i PATH=$PATH HOME=$T DISPLAY=:78 WINEPREFIX=$T/wp WINEDEBUG=-all"
G="wp/drive_c/Games/Danger to Manifold"
at() { eval $(xdotool search --name "^Danger to Manifold$" getwindowgeometry --shell 2>/dev/null | head -5); K=$(echo "$WIDTH/1280" | bc -l); xdotool mousemove $(printf %.0f $(echo "$X+$1*$K" | bc -l)) $(printf %.0f $(echo "$Y+$2*$K" | bc -l)); sleep .15; xdotool click 1; sleep ${3:-.5}; }
shot() { import -window root "shots/$1.png"; }
$W wine "$G/DangerToManifold.exe" --uninstall & sleep 5; shot 20-ask; xdotool key Return; sleep 3; shot 21-gone; xdotool key Return; sleep 1
echo "after uninstall:"; find "$G" -type f; find wp/drive_c/users -name "Danger*.lnk"
$W wine Setup.exe & sleep 7; at 280 382 2; shot 22-dialog; xdotool key Escape; sleep 1
at 70 477; at 1140 626; at 1140 626; at 1140 626 4; at 1251 17 .6; shot 23-close; at 1251 17 2
echo "helpers left: $(pgrep -fc 'powershell.exe')"; tail -2 "$G/logs/install.log"
$W wine Setup.exe & sleep 7; shot 24-resume; at 1140 626; at 1140 626; at 1140 626 3
for i in $(seq 25); do grep -q " done" "$G/logs/install.log" && break; sleep 1; done; grep -c "gt2install.exe prepare" "$G/logs/install.log"; tail -1 "$G/logs/install.log"; cat "$G/data/saves/simulation/career.bin"
