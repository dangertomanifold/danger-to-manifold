#!/bin/bash
# program_folder.sh <source> <Windows build folder> <openxr_loader zip from Khronos> <new folder>
# The Windows program as launcher/cmd/release takes it.
set -e
R=$(cd "$(dirname "$0")/.." && pwd) # the repository
S=$1 B=$2 X=$3 O=$4
[ -e "$O" ] && { echo "$O already exists"; exit 1; }
mkdir -p "$O"/{tools,scripts,LICENSES}
for t in gt2game gt2install gt2tool gt4assettool gt4nativemetadata gt4materialmetadata gt4specdbexport gt4showroomexport; do
  x86_64-w64-mingw32-strip -o "$O/tools/$t.exe" "$B/$t.exe"; done
unzip -qjo "$X" x64/bin/openxr_loader.dll -d "$O/tools"
grep -oE "^ +'[^']+'" "$S/scripts/gt4-import-files.ps1" | tr -d " '" | while read -r f; do install -Dm644 "$S/$f" "$O/$f"; done
for f in windows-prerequisites.ps1 windows-prerequisites.json package-quest-gt4.py install-gt4-pack.py; do install -m644 "$S/scripts/$f" "$O/scripts/$f"; done
install -m644 "$R/LICENSE" "$R/CREDITS.md" "$O/"; install -m644 "$S/THIRD_PARTY.md" "$O/"
L=$S/third_party
cp "$L/roboto/LICENSE" "$O/LICENSES/Roboto-Apache-2.0.txt"; cp "$L/openxr/LICENSE" "$O/LICENSES/OpenXR-Apache-2.0.txt"
cp "$L/openxr/JSONCPP-LICENSE.txt" "$O/LICENSES/JsonCpp-LICENSE.txt"; cp "$L/vrhands/ULTIMATEXR_LICENSE.txt" "$O/LICENSES/UltimateXR-MIT.txt"
cp "$L/stb/LICENSE.txt" "$O/LICENSES/stb-LICENSE.txt"; cp "$L/xbr/LICENSE.txt" "$O/LICENSES/xBR-MIT.txt"; cp "$L/libretro/LICENSE.txt" "$O/LICENSES/libretro-MIT.txt"
cp "$R"/third_party/*-OFL.txt "$R"/launcher/licences/* "$O/LICENSES/"
find "$O" -type f | wc -l; du -sh "$O"
