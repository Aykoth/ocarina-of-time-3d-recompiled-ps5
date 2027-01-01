#!/usr/bin/env python3
"""usage: read-report.py REPORT [PIE]   Sums up a player's problem report (or a console.log): the build, the place,
what went wrong, and which source files to open first. PIE names crash frames (default: the build's own
artifacts/<build>/TriAevum.pie)."""
import collections, pathlib, re, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
T = pathlib.Path(sys.argv[1]).read_text(errors="replace")
SCENES = dict(enumerate("""Deku Tree|Dodongo's Cavern|Jabu-Jabu|Forest Temple|Fire Temple|Water Temple|Spirit Temple|Shadow Temple|Bottom of the Well|Ice Cavern|Ganon's Tower|Gerudo Training Ground|Thieves' Hideout|Inside Ganon's Castle|Ganon's Tower (collapsing)|Inside Ganon's Castle (collapsing)|Treasure Chest Shop|Gohma|King Dodongo|Barinade|Phantom Ganon|Volvagia|Morpha|Twinrova|Bongo Bongo|Ganondorf|Tower collapse exterior|Market entrance (day)|Market entrance (night)|Market entrance (ruins)|Back alley (day)|Back alley (night)|Market (day)|Market (night)|Market (ruins)|Temple of Time exterior (day)|Temple of Time exterior (night)|Temple of Time exterior (ruins)|Know-It-All Brothers|Twins' house|Mido's house|Saria's house|Carpenter boss's house|Back alley house|Bazaar|Kokiri Shop|Goron Shop|Zora Shop|Kakariko Potion Shop|Market Potion Shop|Bombchu Shop|Happy Mask Shop|Link's house|Dog lady's house|Stable|Impa's house|Lakeside lab|Carpenters' tent|Gravekeeper's hut|Great Fairy (upgrades)|Fairy's Fountain|Great Fairy (spells)|Grottos|Grave (redead)|Grave (fairy)|Royal Family's Tomb|Shooting Gallery|Temple of Time|Chamber of the Sages|Castle hedge maze (day)|Castle hedge maze (night)|Cutscene map|Dampe's grave|Fishing pond|Castle courtyard|Bombchu Bowling|Lon Lon ranch house|Guard house|Granny's potion shop|Ganon battle|House of Skulltula|Hyrule Field|Kakariko|Graveyard|Zora's River|Kokiri Forest|Sacred Forest Meadow|Lake Hylia|Zora's Domain|Zora's Fountain|Gerudo Valley|Lost Woods|Desert Colossus|Gerudo's Fortress|Haunted Wasteland|Hyrule Castle|Death Mountain Trail|Death Mountain Crater|Goron City|Lon Lon Ranch|Outside Ganon's Castle""".split("|")))
PADS = ["Cross", "Circle", "Square", "Triangle", "Create", "PS", "Options", "L3", "R3", "L1", "R1", "Up", "Down", "Left", "Right"]
pad = lambda v: "+".join([n for i, n in enumerate(PADS) if v >> i & 1] + [n for b, n in ((30, "L2"), (31, "R2")) if v >> b & 1]) or "-"
get = lambda k: (re.search(rf"^{k}[= ](.*)$", T, re.M) or [None, "?"])[1].strip()
title = get("title")
if title == "?": title = (re.search(r"PS5_START title=(\w+)", T) or [0, "?"])[1]
build = get("build")
if build == "?": build = get("PS5_BUILD")
place = lambda s: f"scene {s:02x}" + (f" {SCENES.get(s, '?')}" if title == "oot3d" else "")
print("BUILD ", build, "\nGAME  ", title, "\nCHEATS", get("cheats"))
log = T[T.find("== LOG"):] if "== LOG" in T else T
def files(*names):
    for n in names: print("      look at:", n)
W, G, R = "upstream/tools/oot3d/native_game_runtime/", "upstream/runtime/three_ds_recomp/src/fast/", "ps5/src/"
# 1. The recorder.
rec = []
for m in re.finditer(r"^REC f=(\d+) ms=(-?\d+) dt=(-?\d+) pad=(\w+)(?: noplay| sc=(\w+) rm=(-?\d+) st=(\S+) p=(\S+) y=(\w+) e=(\S+) hp=(\d+) clk=(\w+))", T, re.M):
    rec.append(m.groups())
if rec:
    l = rec[-1]
    print("\nWHERE ", (f"{place(int(l[4], 16))}, room {l[5]}, Link at {l[7]}, camera at {l[9]}, state {l[6]}, clock {l[11]}" if l[4] else "not in play (title or loading)"))
    print(f"LAST {(int(l[1]) - int(rec[0][1])) / 1000:.0f} s OF PLAY (time before the end: what changed)")
    end, old, slow = int(l[1]), None, [int(r[2]) for r in rec[1:]]
    shown = []
    for r in rec:
        now = (r[3], r[4], r[5], r[6])
        if now != old: shown.append(f"  -{(end - int(r[1])) / 1000:6.2f} s  buttons {pad(int(r[3], 16)):24} " + (f"{place(int(r[4], 16))} room {r[5]} at {r[7]} state {r[6]}" if r[4] else "not in play"))
        old = now
    if len(shown) > 45: print(f"  ({len(shown) - 45} earlier changes not shown)")
    print("\n".join(shown[-45:]))
    late = [(r[1], int(r[2])) for r in rec[1:] if int(r[2]) > 50]
    if slow: print(f"SPEED  average {sum(slow) / len(slow):.1f} ms a frame (33.3 is full speed); {len(late)} slow frames, worst {max(slow)} ms")
    # An actor or the camera jumping is a fault of place, not of drawing.
    for a, b in zip(rec, rec[1:]):
        if a[4] and a[4] == b[4] and a[7] and b[7]:
            d = sum((int(x) - int(y)) ** 2 for x, y in zip(a[7].split(","), b[7].split(","))) ** .5
            if d > 150: print(f"  JUMP  Link moved {d:.0f} units in one frame, {(end - int(b[1])) / 1000:.2f} s before the end")
            if int(b[7].split(",")[1]) < -5000: print("  FELL  Link is far below the map"); break
# 2. What the log says.
crash = re.findall(r"PS5_CRASH (?!frame).*", log)
stall = re.findall(r"PS5_STALL no frame.*", log)
if crash or stall:
    print("\n" + ("CRASH  " + crash[-1] if crash else "FROZEN " + stall[-1]))
    pie = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parent / "artifacts" / build.split()[0] / "TriAevum.pie"
    if pie.exists():
        named = subprocess.run([sys.executable, str(HERE / "symbolize.py"), str(pie), sys.argv[1]], capture_output=True, text=True).stdout
        print("\n".join("  " + x for x in named.splitlines() if "outside the title" not in x and "anchor" in x)[:6000])
        print("      look at: the first function above that is ours")
    else: print("  no symbols for this build:", pie)
RULES = [
    (r"VK_ERROR|device_lost|DEVICE_LOST|device fault", "the graphics chip refused or lost work", (G + "backends/gfx_vulkan_frame.cpp", G + "backends/gfx_vulkan_device.cpp")),
    (r"GUEST_FAULT|guest fault|unmapped|missing function|unresolved", "the translated game code stopped", (W + "oot3d_native_a32_process.cpp", "the function at the printed address")),
    (r"\[error\]|\[critical\]", "an error line", ()),
    (r"FAILED|failed to|could not", "something failed", ()),
    (r"PS5_TEST_ENV", "recording switches are on (slower than a player's game)", ()),
]
print("\nLOG")
for pattern, meaning, where in RULES:
    found = [l for l in log.splitlines() if re.search(pattern, l)]
    if found:
        print(f"  {len(found)}x {meaning}: {found[-1][:220]}"); files(*where)
# Long pauses, with what the log did just before each.
lines = log.splitlines(); why = collections.Counter(); worst = 0
NAMES = [("SHADER_PART_CREATED|FRAGMENT_ARTIFACT_MISS|PIPELINE_CREATED", "a shader was built during play", G + "renderer3ds/nri_pica_pipeline_bridge.cpp"),
         ("TRIAEVUM_SONG_TEXT", "song names", "upstream/titles/oot3d/topscreen/oot3d_top_screen_ocarina_text_runtime.cpp"),
         ("TRIAEVUM_PLACE|PS5_ENVIRONMENT", "a new area was loaded", "upstream/titles/oot3d/environment/oot3d_scene_environment.cpp"),
         ("Texture cache", "texture memory was freed", G + "backends/gfx_vulkan_pica_textures.cpp"),
         ("saved state|SAVE", "a save", W + "oot3d_native_a32_window_savestate.cpp"),
         ("MENU_PAGE", "a menu page", W + "oot3d_native_a32_window_frame.cpp")]
for i, l in enumerate(lines):
    m = re.search(r"PRESENTATION_HITCH interval_ms=([\d.]+)", l)
    if m and float(m[1]) > 50:
        worst = max(worst, float(m[1])); near = "\n".join(x for x in lines[max(0, i - 6):i] if "HITCH" not in x)
        why[next((n for n in NAMES if re.search(n[0], near)), ("", "nothing in the log explains it", W + "oot3d_native_presentation_pacer.cpp"))] += 1
for (_, text, where), n in why.most_common(): print(f"  {n}x pause over 50 ms: {text}"); files(where)
if worst: print(f"  worst pause {worst:.0f} ms")
m = re.findall(r"PS5_MEMORY s=(\d+).*?heap_used=(\d+).*?direct_largest_free=(\d+)", log)
if m:
    print(f"  memory at {m[-1][0]} s: {m[-1][1]} MiB used, largest free block {m[-1][2]} MiB" + ("   LOW" if int(m[-1][2]) < 700 else ""))
    if int(m[-1][2]) < 700: files(G + "backends/gfx_vulkan_pica_textures.cpp", R + "ps5_start.cpp")
# 3. What stood near Link.
actors = re.findall(r"^ACTOR id=(\w+) cat=(\d+) room=(-?\d+) at=(-?\d+),(-?\d+),(-?\d+) params=(\w+)( player)?", T, re.M)
link = next((a for a in actors if a[7]), None)
if link:
    far = lambda a: sum((int(a[i]) - int(link[i])) ** 2 for i in (3, 4, 5)) ** .5
    print(f"\nNEAREST OF {len(actors)} OBJECTS (number, kind, distance, parameters)")
    for a in sorted((a for a in actors if not a[7]), key=far)[:12]: print(f"  {a[0]}  kind {a[1]:>2}  {far(a):6.0f}  {a[6]}")
