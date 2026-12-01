"""Back up the notes and tools of log/ (gitignored in the main repo) to a separate PRIVATE git repo.

Mariano, 2026-12-01 (G35-6): log/ had no backup and the 2026-11-18 loss cost run outputs, notes and scripts.

The backup repo's git directory is .log-backup.git at the repo root (ignored by the main repo); its work tree is log/, so
nothing is copied and no .git folder sits inside log/. Only small text files are taken: notes, scripts, tables, patches,
briefs, small logs. Run outputs, recordings, screenshots, saves and build trees are not (log/ is about 110 GB).

    py -3.12 scripts/log_backup.py --dry-run     # count what would be taken
    py -3.12 scripts/log_backup.py               # add, commit, push (no-op when nothing changed)
    py -3.12 scripts/log_backup.py --no-push

Remote: the `origin` of .log-backup.git (github.com/nanofives/simgolfRE-log, private). Never add the public repo as a remote.
"""
from __future__ import annotations

import argparse
import datetime
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOG = ROOT / "log"
GITDIR = ROOT / ".log-backup.git"

TEXT = {".md", ".py", ".sh", ".ps1", ".bat", ".js", ".java", ".cpp", ".h", ".inc", ".c", ".tsv", ".csv", ".json",
        ".jsonl", ".txt", ".patch", ".diff", ".ini", ".cfg", ".yml", ".yaml", ".html", ".css", ".paths", ".queue"}
SMALL = {".log", ".out"}             # run output: only when small
MAX_TEXT = 1 << 20                   # 1 MB
MAX_SMALL = 256 << 10                # 256 KB
SKIP_DIRS = {"__pycache__", ".git", "ttd", "diff"}   # log/diff is tracked by the main repo


def git(*args, check=True, capture=False, stdin=None):
    cmd = ["git", f"--git-dir={GITDIR}", f"--work-tree={LOG}", *args]
    return subprocess.run(cmd, check=check, text=True, input=stdin, capture_output=capture, cwd=LOG)


def is_link(p: str) -> bool:
    try:
        return os.path.islink(p) or bool(os.lstat(p).st_file_attributes & 0x400)   # FILE_ATTRIBUTE_REPARSE_POINT
    except OSError:
        return True


def collect():
    out, total = [], 0
    for base, dirs, files in os.walk(LOG):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS and not is_link(os.path.join(base, d))]
        for name in files:
            ext = os.path.splitext(name)[1].lower()
            cap = MAX_TEXT if ext in TEXT else MAX_SMALL if ext in SMALL else 0
            if not cap:
                continue
            full = os.path.join(base, name)
            try:
                size = os.path.getsize(full)
            except OSError:
                continue
            if size > cap:
                continue
            out.append(os.path.relpath(full, LOG).replace("\\", "/"))
            total += size
    return out, total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--no-push", action="store_true")
    a = ap.parse_args()
    files, total = collect()
    print(f"[log-backup] {len(files)} files, {total / 1e6:.1f} MB selected under {LOG}")
    if a.dry_run:
        return 0
    if not GITDIR.exists():
        print("[log-backup] .log-backup.git is missing: git init --bare it and set its origin first")
        return 2
    git("config", "core.autocrlf", "false")
    git("config", "core.longpaths", "true")
    # the index becomes exactly the selected set: files that left the selection (deleted or grown) are dropped from it
    git("read-tree", "--empty")
    git("add", "-f", "--pathspec-from-file=-", "--pathspec-file-nul", stdin="\0".join(files))
    if git("diff", "--cached", "--quiet", "HEAD", check=False).returncode == 0:
        print("[log-backup] nothing changed")
    else:
        stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
        git("-c", "user.name=nanofives", "-c", "user.email=nanofives@users.noreply.github.com",
            "commit", "-q", "-m", f"log backup {stamp} ({len(files)} files)")
        print("[log-backup] committed")
    if not a.no_push:
        r = git("push", "-q", "origin", "HEAD:main", check=False)
        print("[log-backup] push", "ok" if r.returncode == 0 else f"FAILED rc={r.returncode}")
        return r.returncode
    return 0


if __name__ == "__main__":
    sys.exit(main())
