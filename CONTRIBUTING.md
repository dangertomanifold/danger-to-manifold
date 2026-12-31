# Contributing

Bug reports and ideas are welcome as issues. For a larger change, please open an
issue before you start. Without a GitHub account, write to
[dangertomanifold.mod@gmail.com](mailto:dangertomanifold.mod@gmail.com).

## What can be added

- Your own work, or work under a license that allows publishing and changing it
  (for example CC0, CC BY or MIT). List third-party work in
  [CREDITS.md](CREDITS.md) with its author, source and license.
- No disc images or data extracted from games, no models or sounds taken from
  other games or mods, and no company logos.

Your contribution is published under the project's [MIT License](LICENSE).
Third-party work keeps its own license.

## Before a pull request

Run the content check from the main folder, after committing:

```
python3 tools/check_content.py
```

It also runs on GitHub. If it stops a file that may be published, add the file
to `tools/allowed-files.txt` with its source and license.

All text shown in the game is in English.
