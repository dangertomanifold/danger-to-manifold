#!/usr/bin/env python3
"""Stop files that must not be published: disc data, Assetto Corsa content,
recordings, saves and packages.

Checks every file in the history of HEAD, because a file that was deleted
later can still be downloaded. Run: python3 tools/check_content.py

It cannot recognise a recording, photo or data table pasted into source code
or saved as an ordinary image. Those still need a person to check them.
"""
import subprocess
import sys

ALLOWED = "tools/allowed-files.txt"
MAX_SIZE = 20 * 1024 * 1024

EXTENSIONS = {
    "disc image or game data": "iso cue bin img mdf mds chd ecm vol",
    "Assetto Corsa content": "kn5 acd bank fsb",
    "recording or music": "wav ogg mp3 flac m4a aac wma aif aiff ads vag xa",
    "game save": "mcr mcd mc ps2 srm sav",
    "package or program": "7z rar zip exe dll msi",
}
BY_EXTENSION = {e: why for why, exts in EXTENSIONS.items() for e in exts.split()}

# (offset, bytes, reason): catches files that were renamed.
SIGNATURES = [
    (0, b"\x00" + b"\xff" * 10 + b"\x00", "raw disc image"),
    (0x8001, b"CD001", "ISO disc image"),
    (0, b"GTFS", "Gran Turismo volume"),
    (0, b"sc6969", "Assetto Corsa model"),
    (0, b"FSB5", "FMOD sound bank"),
    (8, b"FEV ", "FMOD sound bank"),
    (8, b"WAVE", "recording"),
    (0, b"OggS", "recording"),
    (0, b"fLaC", "recording"),
    (0, b"ID3", "recording"),
    (0, b"SShd", "PS2 audio"),
    (0, b"VAGp", "PlayStation audio"),
    (0, b"MC\x00", "PS1 memory card"),
    (0, b"Sony PS2 Memory Card", "PS2 memory card"),
    (0, b"7z\xbc\xaf\x27\x1c", "archive"),
    (0, b"Rar!", "archive"),
    (0, b"PK\x03\x04", "archive"),
    (0, b"MZ\x90\x00", "Windows program"),
]


def git(*args, stdin=None):
    return subprocess.run(["git", *args], input=stdin, check=True,
                          stdout=subprocess.PIPE).stdout


def contents(blobs):
    """The files' bytes, one after another, from a single git process."""
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as p:
        for blob in blobs:
            p.stdin.write(blob.encode() + b"\n")
            p.stdin.flush()
            size = int(p.stdout.readline().split()[2])
            yield blob, p.stdout.read(size)
            p.stdout.read(1)
        p.stdin.close()


def main():
    allowed = set()
    with open(git("rev-parse", "--show-toplevel").decode().strip() + "/" + ALLOWED,
              encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            path, _, source = line.partition("|")
            if not source.strip():
                sys.exit(f"{ALLOWED}:{number}: write the source and license after '|'")
            allowed.add(path.strip())

    # Every (blob, path) pair ever added or changed, merges included.
    log = git("log", "HEAD", "-m", "--root", "--raw", "--no-abbrev", "-z",
              "--no-renames", "--format=")
    fields = log.split(b"\0")
    files = set()
    i = 0
    while i < len(fields):
        meta = fields[i].strip()
        if meta.startswith(b":"):
            _, mode, _, blob, _ = meta.split()
            # Skip deletions and submodules.
            if mode not in (b"000000", b"160000"):
                files.add((blob.decode(), fields[i + 1].decode("utf-8", "replace")))
            i += 2
        else:
            i += 1

    problems = []
    found = {}
    for blob, data in contents(sorted({b for b, path in files if path not in allowed})):
        why = next((w for at, sig, w in SIGNATURES if data[at:at + len(sig)] == sig), None)
        found[blob] = why or ("larger than 20 MB" if len(data) > MAX_SIZE else None)
    for blob, path in sorted(files, key=lambda f: f[1]):
        if path in allowed:
            continue
        name = path.rsplit("/", 1)[-1]
        why = BY_EXTENSION.get(name.rsplit(".", 1)[-1].lower()) if "." in name else None
        if not why:
            why = found[blob]
        if why:
            problems.append(f"{path}: {why}")

    if problems:
        print("These files must not be published:")
        print("\n".join("  " + p for p in sorted(set(problems))))
        print("Remove them from the branch history too, not only in a new commit.")
        return 1
    print(f"OK: checked {len(files)} file versions, nothing forbidden found.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
