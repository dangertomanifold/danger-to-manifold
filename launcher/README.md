# Launcher and installer

One Windows program in Go. Outside the game's folder it is the installer; beside `install.json` it is the launcher.

## Build (Linux, Go 1.26 or newer)

    ./build.sh /somewhere/DangerToManifold.exe

## Make a release

GitHub does this by itself, see [release](../release/README.md). By hand:

1. Build the game and its tools for Windows: `gt2game`, `gt2tool`, `gt2install` and the target `gt4-import-tools`.
2. Put the program folder together. The OpenXR loader is the Windows zip of
   [OpenXR SDK Source 1.1.58](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases):

       ./program_folder.sh <source> <build folder> <openxr zip> <new folder>

3. Turn it into the files of one release:

       go run ./cmd/release -program <folder> -launcher DangerToManifold.exe -version 1.0 -notes changes.txt -contact dangertomanifold.mod@gmail.com -out <new folder>

   Later releases add `-previous manifest.json` from the release before. A beta is `-version 1.1-beta.1 -beta`,
   marked as a pre-release on GitHub.
4. Upload every file from the new folder to the release with the tag `v1.0`.

`DangerToManifold-Setup.exe` keeps its name in every release: the download button points to it. Never delete an old
release, because unchanged files are still downloaded from the release that first had them.

The release tool stops if it finds a disc image or a game recording in the folder.

## On the player's PC

`versions/<version>` holds the program, `data` the discs' files, models, textures and saves, `backups` copies of the
saves, and `logs/install.log` what the installer did.

## Bug reports

"Report a bug" is in the menu and on the page of a failed installation. It writes `logs/report/DangerToManifold-report.txt`: versions, Windows, graphics card, settings and the ends of `logs/game.log` and `install.log`. The player can read it, and sends it by e-mail (the address of `-contact`) or with the form `bug.yml` on GitHub. `Clean` in `core/report.go` takes out names and folders of the player. Saves and discs are never in it. Before an installation a page says that the game is still work in progress.

## Progress of an installation

An interrupted GT4 conversion is carried on, also one left by an older version (`carryOn` in `core/setup.go`).

Every second `pulse` in `ctl/ctl.go` looks at the processor time and disk traffic of the helper programs, at the new files that Windows reports (`flow.go`) and at the bar. After two minutes without any movement the page asks the player to look for a message from Windows, after ten it says that the installation looks stuck. The log gets a line about it every two minutes. The parts of the GT4 conversion and the counting of finished files are in `stages` and `follow` in `core/setup.go`. Wine reports wrong processor times for other programs, so a hang is tested in `ctl/pulse_test.go`.

## Test

    go test ./...
    ./wine-test.sh <empty folder>

The second one runs the whole path under Wine with stand-in discs and a local server.
