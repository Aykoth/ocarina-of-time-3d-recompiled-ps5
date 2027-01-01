#!/usr/bin/env python3
"""Link a PS5 title: PIE with the kit's lld recipe, then convert and sign.

Follows link_and_package() of eow-ps5-recomp (GPL-3.0-or-later).
usage: link.py OUT.elf INPUT... (objects and archives)   env PS5_KIT
Exits 1 and lists every symbol that neither the inputs nor the console provide.
"""
import json, os, re, subprocess, sys
from pathlib import Path

root = Path(os.environ.get("PS5_KIT", "/opt/ps5-sdk"))
kit, tools = root / "kit", root / "tools" / "bin"
out, inputs = Path(sys.argv[1]).resolve(), [str(Path(p).resolve()) for p in sys.argv[2:]]
link = json.loads((kit / "kit.json").read_text())["link"]
place = lambda s: s.replace("{kit}", str(kit))
libs = kit / "sdk/target/lib"
stubs = [str(kit / "lib/stubs" / n) for n in ("libSceAgc.so", "libSceAgcDriver.so")]
objects = [p for p in inputs if not p.endswith(".a")]
# RADV carries zlib 1.3.1 and is linked whole, so a second copy would clash.
archives = [p for p in inputs if p.endswith(".a") and Path(p).name != "libz.a"]
pie = out.with_suffix(".pie")
args = ["-m", "elf_x86_64", "-pie", "--eh-frame-hdr", "-z", "max-page-size=0x4000", "-mllvm", "-emulated-tls",
        "--error-limit=0", *map(place, link["script"]), *map(place, link["flags"]),
        "--version-script", str(kit / "link/native/app-symbols.map"), "--version-script",
        str(Path(__file__).resolve().parent / "local-symbols.map"), "--exclude-libs=ALL", "--gc-sections",
        "-e", "_start", f"-Map={out.with_suffix('.map')}", "-o", str(pie), str(kit / "obj/app_crt.o"),
        *objects, "--start-group", *dict.fromkeys(archives), "--end-group", *stubs,
        *map(place, link["inputs"]), str(libs / "libc++experimental.a"), "--as-needed",
        *sorted(str(p) for p in libs.glob("*.so")), "--hash-style=gnu"]


def run(cmd, what):
    r = subprocess.run(list(map(str, cmd)), capture_output=True, text=True)
    if r.returncode:
        text = r.stdout + r.stderr
        missing = sorted(set(re.findall(r"undefined (?:hidden )?symbol: (.+)", text)))
        print(f"{what} failed; {len(missing)} undefined symbols")
        print("\n".join(missing) if missing else text[-6000:])
        sys.exit(1)
    return r.stdout + r.stderr


def lld(extra=()):
    rsp = out.with_suffix(".rsp")
    rsp.write_text("\n".join('"%s"' % a.replace("\\", "\\\\").replace('"', '\\"') for a in [*args, *extra]))
    run([tools / "ld.lld", f"@{rsp}"], "ld.lld")


def undefined(kinds):
    text = run([tools / "llvm-nm", "-D", "--undefined-only", pie], "llvm-nm")
    rows = (line.split() for line in text.splitlines())
    return sorted({r[1].split("@")[0] for r in rows if len(r) == 2 and r[0] in kinds})


exported = set((kit / "link/exported.txt").read_text().split())
lld()
weak = [s for s in undefined("wv") if s not in exported]
if weak:
    # RADV's dispatch tables name hundreds of entry points of unbuilt layers.
    known = re.compile(r"(annotate|ctx_roll|rra|rmv|sqtt|metro_exodus|rage2|quantic_dream|no_mans_sky|vk_|radv_|wsi_|ZSTD_trace)")
    print(len(weak), "weak symbols set to zero; unusual:", " ".join(s for s in weak if not known.match(s)))
    lld(f"--defsym={s}=0" for s in weak)
missing = [s for s in undefined("U") if s not in exported]
if missing:
    print(f"{len(missing)} imports the console does not export:\n" + "\n".join(missing))
    sys.exit(1)
native, eboot = tools / "ps5-native-tool", out.with_name("eboot.bin")
run([native, "link", "--in", pie, "--out", out, "--stub-dir", libs, "--stub", stubs[0], "--stub", stubs[1],
     "--module-sdk", "0x02000009", "--companion-sdk", "0x08050001", "--file-name", "eboot.elf"], "native link")
run([native, "self", "--sign", "--in", out, "--out", eboot, "--magic", "0x1D3D154F"], "sign")
report = run([native, "self", "--inspect", "--file", eboot], "inspect")
if not re.search(r"\bvalid\b", report, re.I) or re.search(r"\binvalid\b", report, re.I):
    sys.exit("inspection failed:\n" + report)
print(f"OK {eboot} {eboot.stat().st_size} bytes")
