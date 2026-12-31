# Launcher and installer

One Windows program in Go. Outside the game's folder it is the installer; beside `install.json` it is the launcher.

## Build (Linux, Go 1.26 or newer)

    ./build.sh /somewhere/DangerToManifold.exe

## Make a release

1. Build the game and its tools for Windows: `gt2game`, `gt2tool`, `gt2install` and the target `gt4-import-tools`.
2. Put the program folder together. The OpenXR loader is the Windows zip of
   [OpenXR SDK Source 1.1.58](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases):

       ./program_folder.sh <source> <build folder> <openxr zip> <new folder>

3. Turn it into the files of one release:

       go run ./cmd/release -program <folder> -launcher DangerToManifold.exe -version 1.0 -notes changes.txt -contact <the mod's e-mail> -out <new folder>

   Later releases add `-previous manifest.json` from the release before. A beta is `-version 1.1-beta.1 -beta`,
   marked as a pre-release on GitHub.
4. Upload every file from the new folder to the release with the tag `v1.0`.

`DangerToManifold-Setup.exe` keeps its name in every release: the download button points to it. Never delete an old
release, because unchanged files are still downloaded from the release that first had them.

The release tool stops if it finds a disc image or a game recording in the folder.

## On the player's PC

`versions/<version>` holds the program, `data` the discs' files, models, textures and saves, `backups` copies of the
saves, and `logs/install.log` what the installer did.

## Test

    go test ./...
    ./wine-test.sh <empty folder>

The second one runs the whole path under Wine with stand-in discs and a local server.
