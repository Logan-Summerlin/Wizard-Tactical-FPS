#!/usr/bin/env python3
"""vcpkg asset source (x-script) that rebuilds GitHub archive tarballs with git, for networks that refuse the archives.

cmake/GrimVcpkg.cmake sets it up with -DGRIM_VCPKG_GIT_ASSETS=ON or the environment variable of that name. GitHub makes
an archive with `git archive` and `gzip -n`, so the same commands give the same bytes; the SHA512 is checked here and by
vcpkg. Other URLs are downloaded. Clones are kept in $GRIM_GIT_ASSET_CACHE (default ~/.cache/grim-git-assets).

Usage: vcpkg_git_assets.py <url> <sha512> <destination>
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

ARCHIVE = re.compile(r"https://(?:github\.com/([^/]+/[^/]+)/archive|codeload\.github\.com/([^/]+/[^/]+)/tar\.gz)/"
                     r"(?:refs/(?:tags|heads)/)?(.+?)(?:\.tar\.gz)?")


def git_archive(repo: str, ref: str, dst: Path) -> None:
    cache = Path(os.environ.get("GRIM_GIT_ASSET_CACHE") or Path.home() / ".cache" / "grim-git-assets")
    clone = cache / f"{repo}.git"
    if not clone.exists():
        clone.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["git", "clone", "--bare", "--quiet", f"https://github.com/{repo}.git", str(clone)], check=True)

    def has(name: str) -> bool:
        return subprocess.run(["git", "rev-parse", "--verify", "--quiet", f"{name}^{{commit}}"], cwd=clone,
                              stdout=subprocess.DEVNULL).returncode == 0

    if not has(ref):  # newer than the clone, or on no branch
        everything = ["git", "fetch", "--quiet", "--tags", "origin", "+refs/heads/*:refs/heads/*"]
        subprocess.run(everything, cwd=clone, check=True)
    if not has(ref):
        subprocess.run(["git", "fetch", "--quiet", "origin", ref], cwd=clone, check=True)
        ref_to_archive = "FETCH_HEAD"
    else:
        ref_to_archive = ref
    # GitHub's top directory is <repo>-<ref>, without the "v" of a version tag.
    prefix = f"{repo.split('/')[1]}-{re.sub(r'^v(?=[0-9])', '', ref).replace('/', '-')}/"
    with open(dst, "wb") as out:
        subprocess.run(["git", "-c", "tar.tar.gz.command=gzip -cn", "archive", "--format=tar.gz", f"--prefix={prefix}",
                        ref_to_archive], cwd=clone, check=True, stdout=out)


def main() -> int:
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    url, sha512, dst = sys.argv[1], sys.argv[2].lower(), Path(sys.argv[3])
    dst.parent.mkdir(parents=True, exist_ok=True)
    m = ARCHIVE.fullmatch(url)
    try:
        if m:
            git_archive(m[1] or m[2], m[3], dst)
        else:
            with urllib.request.urlopen(url, timeout=300) as response, open(dst, "wb") as out:
                shutil.copyfileobj(response, out)
    except (OSError, subprocess.CalledProcessError) as e:
        print(f"vcpkg_git_assets: {url}: {e}", file=sys.stderr)
        return 1
    with open(dst, "rb") as f:
        actual = hashlib.file_digest(f, "sha512").hexdigest()
    if sha512 and actual != sha512:
        print(f"vcpkg_git_assets: {url}: SHA512 {actual}, expected {sha512}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
