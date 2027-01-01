# Installation guide

## What you need

- A 64-bit Windows PC with a graphics driver that supports Vulkan 1.1 or newer
- About 30 GB of free space, best on an SSD, and an internet connection
- **Gran Turismo 2, Simulation Mode, USA v1.2**, from your own disc, as a complete BIN/CUE image with 2352-byte sectors.
  Keep the `.bin` and `.cue` files together in one folder. A plain `.iso` of GT2 is not enough
- **Gran Turismo 4, USA v1.01**, from your own disc, as an ISO image

We cannot supply disc images or tell you where to download them.

## Steps

1. Download `DangerToManifold-Setup.exe` from the [latest release](https://github.com/dangertomanifold/danger-to-manifold/releases/latest)
   and open it. It is not signed, so Windows may show a SmartScreen window. Get the file only from that page.
2. Choose the images of both discs. The installer checks that they are the right versions.
3. Choose a folder. It must be on a drive of this PC, not on the network.
4. Wait for the installation to finish. The installer downloads the program, the tools it needs and the HD textures, then
   converts the cars and tracks of GT4. This takes about 20 minutes on a fast PC and up to an hour and a half on a slow one. If it is interrupted, start it again and it continues.
5. Press **Play** in the launcher.

Your disc images are only read, never changed. The converted files are for your own use: please do not share them.

## Updating

The launcher shows when a new version is available. Before updating it backs up your saves. You can also go back to an
older version. Keep the GT4 image where it was: some updates read it again.

## Problems

**Your antivirus blocks the installer or the launcher.** Microsoft Defender may name it `Trojan:Win32/Bearfoos.A!ml`. We
believe this is a false alarm: the program is new and unsigned, and that name comes from an automatic guess, not from a
known virus. Do not turn your antivirus off for it. The source is in this repository. To check the file yourself, build
the launcher of the same version with `launcher/build.sh` and compare its SHA-256 with the one on the release page
(possible from version 1.1). Please tell us the exact name your antivirus shows.

Use **Report a bug** in the launcher, or open an issue here. Do not attach game data.
