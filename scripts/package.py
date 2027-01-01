#!/usr/bin/env python3
"""Make the PS5 app folder of one title. No game data goes in.
usage: package.py oot3d|mm3d EBOOT OUTDIR"""
import hashlib, json, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KIT = Path(os.environ.get("PS5_KIT", "/opt/ps5-sdk")) / "kit/title"
TITLES = {
    "oot3d": ("PPSA83151", "Zelda: Ocarina of Time 3D Recompiled", "tools/triaevum_release/branding/masters/game_icon.png"),
    "mm3d": ("PPSA83150", "Zelda: Majora's Mask 3D Recompiled", "titles/mm3d/branding/masters/game_icon.png"),
}
name, eboot, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
title_id, title, icon = TITLES[name]
app = out / title_id
if app.exists():
    sys.exit(f"exists: {app}")
(app / "sce_sys").mkdir(parents=True)
shutil.copytree(KIT / "sce_module", app / "sce_module")
shutil.copyfile(eboot, app / "eboot.bin")
param = json.loads((KIT / "sce_sys/param.json").read_text())
param.update(contentVersion={"oot3d": "01.000.000", "mm3d": "01.000.002"}[name],   # goes up with every release
             titleId=title_id, conceptId=title_id[4:], contentId=f"UP9000-{title_id}_00-TRIAEVUM{name.upper():0>8}")
param["localizedParameters"]["en-US"]["titleName"] = title
assert len(param["contentId"]) == 36, param["contentId"]
(app / "sce_sys/param.json").write_text(json.dumps(param, indent=2) + "\n")
subprocess.run(["ffmpeg", "-v", "error", "-i", str(ROOT / "upstream" / icon), "-vf", "scale=512:512", "-pix_fmt", "rgb24",
                str(app / "sce_sys/icon0.png")], check=True)
files = sorted(p for p in app.rglob("*") if p.is_file())
(out / f"{title_id}.sha256").write_text("".join(
    f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(out)}\n" for p in files))
print(app, sum(p.stat().st_size for p in files), "bytes")
