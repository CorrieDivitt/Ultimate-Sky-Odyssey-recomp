"""Stops game material from reaching git. Called by the pre-commit and pre-push hooks next to this file.
Turn on once per clone:  git config core.hooksPath tools/git_hooks
  check_content.py staged   files in the commit being made
  check_content.py push     every file added or changed by commits that origin doesn't have (reads git's ref list on stdin)
  check_content.py tree     report on everything tracked now (changes nothing)
A file that was looked at and is our own work can be listed, one path per line, in allowed_files.txt."""
import os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DIRS = ("gamefiles/", "extracted/", "external/", "build/", "saves/", "games/")
# the owner's working notes: kept on the PC in build/notes.git (tools/save_notes.sh)
NOTES = re.compile(r"(claude\.md|\.claude/.*|docs/(hypotheses|handoff)[^/]*|docs/(tracker|go_public|owner_flight_run1)\.md|docs/dashboard\.html)$")
EXTS = set("png jpg jpeg webp gif bmp tga dds tm2 tim ppm ktx avif heic "           # pictures
           "mp4 mkv avi mov webm pss wav mp3 ogg flac vag adpcm "                    # video, sound
           "iso bin img cue mdf chd elf irx mpd dat arc psu ps2 mcd p2s gs xz zst inputs "  # disc, saves, recordings
           "exe dll obj o a lib pdb zip 7z rar gz".split())
MAX_BYTES = 1_000_000
MAX_ASM = 30    # lines that look like PS2 machine-code listings
ASM = re.compile(rb"\b(?:addiu|daddiu|daddu|addu|lui|ori|jal|jalr|lqc2|sqc2|lq|sq|lw|sw|lwc1|swc1|beq|bne|beql|bnel|mtc1|mfc1|vmul\w*|vmadd\w*)\s+"
                 rb"(?:\$?(?:v[01]|a[0-3]|t\d|s[0-8]|sp|ra|gp|fp|zero|r\d+|f\d+|vf\d+)\b|0x[0-9a-f]{5,})", re.I)

def git(*a, data=None):
    return subprocess.run(("git",) + a, input=data, stdout=subprocess.PIPE, check=True).stdout

def names(raw):
    return [n.decode("utf-8", "replace") for n in raw.split(b"\0") if n]

def why_blocked(path, read):
    low = path.lower()
    if low.startswith(DIRS): return "local-only folder"
    if NOTES.match(low): return "working note, stays on the PC"
    if re.match(r"slus_\d", os.path.basename(low)) and not low.endswith((".pnach", ".md")): return "game program file"
    if os.path.splitext(low)[1][1:] in EXTS: return "picture, media, disc, save or binary file"
    data = read()
    if len(data) > MAX_BYTES: return "larger than 1 MB"
    if b"\0" in data[:65536]: return "binary content"
    n = sum(1 for line in data.splitlines() if ASM.search(line))
    if n > MAX_ASM: return "%d lines look like game machine code" % n

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    if mode == "staged":
        items = [(p, ":" + p) for p in names(git("diff", "--cached", "--name-only", "--no-renames", "--diff-filter=ACMT", "-z"))]
    elif mode == "tree":
        items = [(p, ":" + p) for p in names(git("ls-files", "-z"))]
    elif mode == "push":
        items, seen = [], set()
        for line in sys.stdin.read().splitlines():
            sha = line.split()[1]
            if set(sha) == {"0"}: continue              # deleting a branch
            for c in git("rev-list", sha, "--not", "--remotes=origin").decode().split():
                for p in names(git("diff-tree", "-r", "-m", "--root", "--no-commit-id", "--name-only", "--no-renames", "--diff-filter=ACMT", "-z", c)):
                    if (c, p) not in seen:
                        seen.add((c, p)); items.append((p, c + ":" + p))
    else:
        sys.exit(__doc__)
    allow_file = os.path.join(HERE, "allowed_files.txt")
    allowed = set()
    if os.path.exists(allow_file):
        with open(allow_file, encoding="utf-8") as f:
            allowed = {l.strip() for l in f if l.strip() and not l.startswith("#")}
    bad = {}
    for path, spec in items:
        if path in allowed: continue
        reason = why_blocked(path, lambda: git("cat-file", "blob", spec))
        if reason: bad[path] = reason
    if bad:
        print("BLOCKED: these files may hold game material (tools/git_hooks/check_content.py):", file=sys.stderr)
        for p, r in sorted(bad.items()): print("  %s: %s" % (p, r), file=sys.stderr)
        sys.exit(1)

main()
