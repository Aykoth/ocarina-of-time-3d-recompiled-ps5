"""Downloads the official TriAevum package from its own release page, when the player asks for it.

The package carries the third-party parts (such as M-1's SingleScreen font) under the permissions TriAevum
has. This project does not host, change or pass on any of them.
"""
import hashlib, os, urllib.request
from pathlib import Path
from core import Problem
from game import DOWNLOADS, GAME

BASE = DOWNLOADS
PACKAGES = {"windows": GAME["PACKAGE"]}      # file name, size, sha256 as published on the release page


def fetch(platform, folder, progress=lambda done, total: None, stop=lambda: False, base=BASE):
    name, size, digest = PACKAGES[platform]
    target = Path(folder) / name
    if target.exists():
        if hashlib.sha256(target.read_bytes()).hexdigest() == digest:
            return target
        raise Problem(f"{target} exists and is a different file. Move it away first.")
    part = target.with_name(name + ".part"); h = hashlib.sha256(); done = 0
    try:
        with urllib.request.urlopen(urllib.request.Request(base + name, headers={"User-Agent": "ps5-setup"}), timeout=60) as r, open(part, "wb") as out:
            while block := r.read(1 << 20):
                if stop(): raise Problem("Stopped.")
                out.write(block); h.update(block); done += len(block); progress(done, size)
        if h.hexdigest() != digest:
            raise Problem("The download is damaged or was replaced. Nothing was kept.")
        os.replace(part, target)
    except OSError as error:
        raise Problem(f"The download failed: {error}")
    finally:
        part.unlink(missing_ok=True)
    return target
