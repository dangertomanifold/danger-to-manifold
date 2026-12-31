# Installation guide (draft)

> **This is a draft. There is no release to install yet.** It describes how
> installation is expected to work, based on how gt-2-pc works. Steps and
> requirements may change before the first release.

## What you need

- A 64-bit Windows PC with a graphics driver that supports Vulkan 1.1 or newer
- **Gran Turismo 2, Simulation Mode, USA v1.2**, from your own disc
- Optional: **Gran Turismo 4, USA v1.01**, from your own disc, for content
  imported from GT4

We cannot supply disc images or tell you where to download them.

## Your GT2 disc image

The game reads a complete BIN/CUE image with 2352-byte sectors. Keep the `.bin`
and `.cue` files together in one folder. A plain `.iso` of GT2 is not enough.

## Expected steps

1. Download the release from this repository's Releases page.
2. Install or unpack it, then start the game.
3. Choose a folder for game data and saves.
4. Select the `.cue` file of your GT2 disc.
5. Wait for the conversion to finish. The game then starts.

## What the conversion does

It reads your disc image and writes the files the game needs to your data
folder. It runs on your PC. Your disc image is only read, not changed, and the
converted files are for your own use: please do not share them.

## GT4 content

gt-2-pc has a separate tool that builds a data pack from a GT4 disc image. How
Danger to Manifold will use it will be described here once it has been tested.

## Updating

Back up your saves before installing a new version.

## Problems

Open a bug report under Issues and include your Windows version, graphics card
and disc versions. Do not attach game data.
