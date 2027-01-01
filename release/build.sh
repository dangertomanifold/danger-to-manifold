#!/bin/bash
# release/build.sh <new folder>: builds the release in release/version.txt on Ubuntu 24.04. It publishes nothing.
# Needs: g++-mingw-w64-x86-64-posix ninja-build cmake glslc libvulkan-dev unzip and Go 1.26.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); mkdir -p "$1"; W=$(cd "$1" && pwd)
V=$(tr -d '[:space:]' < "$R/release/version.txt")

# Import library for Vulkan, made from the function names in the headers.
mkdir -p "$W/vk/include"; cp -r /usr/include/vulkan /usr/include/vk_video "$W/vk/include/"
{ echo "LIBRARY vulkan-1.dll"; echo EXPORTS; grep -rhoE 'VKAPI_CALL +vk[A-Za-z0-9]+\(' "$W/vk/include/vulkan" | grep -oE 'vk[A-Za-z0-9]+' | sort -u; } > "$W/vk/vulkan-1.def"
x86_64-w64-mingw32-dlltool -d "$W/vk/vulkan-1.def" -l "$W/vk/libvulkan-1.a"

# The same source gives the same files: no build time and no folder names in the programs.
export CFLAGS="-ffile-prefix-map=$R=. -ffile-prefix-map=$W=build"; export CXXFLAGS=$CFLAGS
cmake -G Ninja -S "$R" -B "$W/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DGT2_WARNINGS_AS_ERRORS=OFF \
  -DCMAKE_TOOLCHAIN_FILE="$R/cmake/mingw.cmake" -DVulkan_GLSLC_EXECUTABLE="$(command -v glslc)" \
  -DVulkan_INCLUDE_DIR="$W/vk/include" -DVulkan_LIBRARY="$W/vk/libvulkan-1.a"
cmake --build "$W/build" --target gt2game gt2tool gt2install gt4-import-tools

curl -fsSL --retry 3 -o "$W/openxr.zip" https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/download/release-1.1.58/openxr_loader_windows-1.1.58.zip
echo "1a66ebd33dbe651317cf6f427550ad17113c002d557b02e2dd64bba4816e9fbb  $W/openxr.zip" | sha256sum -c
bash "$R/launcher/program_folder.sh" "$R" "$W/build" "$W/openxr.zip" "$W/program"

# Unchanged files stay in the release that first had them.
P=(); L=https://github.com/dangertomanifold/danger-to-manifold/releases/latest/download/manifest.json
curl -fsSL --retry 3 -o "$W/previous.json" "$L"
[ "$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' "$W/previous.json")" = "$V" ] || P=(-previous "$W/previous.json")
B=(); case $V in *-*) B=(-beta);; esac
cd "$R/launcher"; go test ./...; bash build.sh "$W/DangerToManifold.exe"
go run ./cmd/release -program "$W/program" -launcher "$W/DangerToManifold.exe" -version "$V" "${P[@]}" "${B[@]}" \
  -notes "$R/release/changes.txt" -notes-pl "$R/release/changes-pl.txt" -contact dangertomanifold.mod@gmail.com -out "$W/files"

(cd "$W/program" && sha256sum tools/*); (cd "$W/files" && sha256sum *)
