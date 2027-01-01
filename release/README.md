# The next release

`.github/workflows/release.yml` builds the Windows game, launcher and installer
from this repository when something in this folder changes.

- In a pull request it only builds. The files are kept for a week as the
  artifact `release-files`.
- On `main` it also makes a **draft** release. Only people with write access
  see a draft. A person tests it and presses **Publish release**.

For a new version change all four files:

- `version.txt`: for example `1.1`
- `changes.txt` and `changes-pl.txt`: one short line for each change, shown in
  the launcher
- `page.md`: the text of the release on GitHub

A version that is already published is never touched. Never delete an old
release, because the launcher still downloads unchanged files from it.

Keep `changes.txt` at 14 lines or fewer, or the page "What's new" in the
launcher stays empty. The first three are shown on its home page, so keep them
short (about 65 characters).
