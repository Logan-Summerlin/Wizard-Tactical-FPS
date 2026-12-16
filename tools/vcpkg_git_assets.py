#!/usr/bin/env python3
"""vcpkg asset source that rebuilds GitHub archive tarballs with git.

Some networks (proxies, cloud sandboxes) refuse GitHub's archive downloads
(`https://github.com/<owner>/<repo>/archive/<ref>.tar.gz`, and its
`codeload.github.com` redirect) but allow `git clone`. vcpkg downloads most
port sources as such archives. This script is a vcpkg `x-script` asset source
(https://learn.microsoft.com/vcpkg/users/assetcaching) that makes the same
tarball with `git archive` from a clone, so vcpkg's SHA512 check still
decides whether the bytes are the pinned ones:

    export X_VCPKG_ASSET_SOURCES="x-script,python3 $PWD/tools/vcpkg_git_assets.py {url} {sha512} {dst}"

The CMake option GRIM_VCPKG_GIT_ASSETS (cmake/GrimVcpkg.cmake; default: the
environment variable GRIM_VCPKG_GIT_ASSETS) sets this up, and
`tools/setup_env.py --git-assets` uses it. Any other URL is downloaded directly (vcpkg
gives the script every download once the variable is set). GitHub builds its
archives with `git archive --format=tar --prefix=<repo>-<ref>/` (a leading
`v` of a tag dropped from the prefix) compressed by `gzip -n`; this script
does the same, so the result is byte-identical (the SHA512 is checked here
and again by vcpkg). Clones are cached in
$GRIM_GIT_ASSET_CACHE (default ~/.cache/grim-git-assets).

Usage:  python3 tools/vcpkg_git_assets.py <url> <sha512> <dst>
Exit status 0 on success, 1 on failure (vcpkg then reports the download).
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import subprocess
import sys
import urllib.request
from dataclasses import dataclass
from pathlib import Path

# https://github.com/<owner>/<repo>/archive/<ref>.tar.gz, also refs/tags/<tag> and refs/heads/<branch>.
_GITHUB_ARCHIVE = re.compile(
    r"^https://(?:github\.com/(?P<owner>[^/]+)/(?P<repo>[^/]+)/archive/(?:refs/(?:tags|heads)/)?"
    r"|codeload\.github\.com/(?P<owner2>[^/]+)/(?P<repo2>[^/]+)/tar\.gz/(?:refs/(?:tags|heads)/)?)"
    r"(?P<ref>.+?)(?:\.tar\.gz)?$")


@dataclass(frozen=True)
class Archive:
    owner: str
    repo: str
    ref: str

    @property
    def clone_url(self) -> str:
        return f"https://github.com/{self.owner}/{self.repo}.git"

    @property
    def prefix(self) -> str:
        # GitHub names the top directory <repo>-<ref>, without a tag's leading 'v' before a digit.
        ref = self.ref[1:] if re.match(r"^v\d", self.ref) else self.ref
        return f"{self.repo}-{ref.replace('/', '-')}/"


def parse_archive_url(url: str) -> Archive | None:
    """The repository and ref of a GitHub archive URL, or None for any other URL."""
    m = _GITHUB_ARCHIVE.match(url)
    if not m:
        return None
    owner = m.group("owner") or m.group("owner2")
    repo = m.group("repo") or m.group("repo2")
    return Archive(owner, repo, m.group("ref"))


def cache_dir() -> Path:
    env = os.environ.get("GRIM_GIT_ASSET_CACHE")
    return Path(env) if env else Path.home() / ".cache" / "grim-git-assets"


def git(*args: str, cwd: Path | None = None) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], cwd=cwd, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def bare_clone(archive: Archive) -> Path:
    """A bare clone of the archive's repository that holds its ref (cloned or fetched on demand)."""
    path = cache_dir() / archive.owner / f"{archive.repo}.git"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        git("clone", "--bare", "--quiet", archive.clone_url, str(path))
    try:
        git("rev-parse", "--verify", "--quiet", f"{archive.ref}^{{commit}}", cwd=path)
    except subprocess.CalledProcessError:
        # A commit or tag newer than the cached clone.
        git("fetch", "--quiet", "--tags", "origin", "+refs/heads/*:refs/heads/*", cwd=path)
        try:
            git("rev-parse", "--verify", "--quiet", f"{archive.ref}^{{commit}}", cwd=path)
        except subprocess.CalledProcessError:
            git("fetch", "--quiet", "origin", archive.ref, cwd=path)
    return path


def git_archive(archive: Archive, dst: Path) -> None:
    repo = bare_clone(archive)
    ref = archive.ref
    try:
        git("rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}", cwd=repo)
    except subprocess.CalledProcessError:
        ref = "FETCH_HEAD"
    with open(dst, "wb") as out:
        # GitHub compresses with gzip -n (git's own gzip writes different bytes).
        subprocess.run(["git", "-c", "tar.tar.gz.command=gzip -cn", "archive", "--format=tar.gz",
                        f"--prefix={archive.prefix}", ref], cwd=repo, check=True, stdout=out)


def download(url: str, dst: Path) -> None:
    with urllib.request.urlopen(url, timeout=300) as response, open(dst, "wb") as out:
        shutil.copyfileobj(response, out)


def sha512_of(path: Path) -> str:
    h = hashlib.sha512()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def fetch(url: str, sha512: str, dst: Path) -> str:
    """Writes `url`'s bytes to `dst`; returns a message for a SHA512 mismatch, else ''."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    archive = parse_archive_url(url)
    if archive:
        git_archive(archive, dst)
    else:
        download(url, dst)
    actual = sha512_of(dst)
    if sha512 and actual != sha512.lower():
        return f"SHA512 mismatch for {url}: expected {sha512}, got {actual}"
    return ""


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    url, sha512, dst = argv
    try:
        problem = fetch(url, sha512, Path(dst))
    except (OSError, subprocess.CalledProcessError) as e:
        detail = e.stderr.decode(errors="replace").strip() if isinstance(e, subprocess.CalledProcessError) and e.stderr else str(e)
        print(f"vcpkg_git_assets: {url}: {detail}", file=sys.stderr)
        return 1
    if problem:
        # vcpkg checks the hash again and reports it; say why here as well.
        print(f"vcpkg_git_assets: {problem}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
