"""The PS5 Setup of the recompiled 3DS Zeldas: sends the player's own prepared TriAevum installation to a PS5 over FTP.

The installation is only read. Nothing here contains game data: the player makes it from their own
dump with the official TriAevum. Saves and settings already on the PS5 are never replaced.
"""
import ftplib, hashlib, io, json, os, re, sys, time, urllib.request
from pathlib import Path
from game import GAME, RELEASE_PAGE

DRIVES = ("/data", "/mnt/ext1", "/mnt/ext0", "/mnt/usb0")
TITLE, LAUNCH, FOLDER, CODE_SHA256 = GAME["TITLE"], GAME["LAUNCH"], GAME["FOLDER"], GAME["CODE_SHA256"]
RECIPES = GAME["RECIPES"]
RUNTIME = "${runtime_dir}/"
# Whole folders of the installation the console reads; saves, logs, textures and settings are not among them.
FOLDERS, OPTIONAL_FOLDERS = GAME["FOLDERS"], GAME["OPTIONAL_FOLDERS"]
KEEP_ON_CONSOLE = GAME["KEEP"]              # sent only when the PS5 has none
PC_ONLY = (".dll", ".exe", ".so", ".dylib")
# The console draws in 1080p and has the translated game inside its own program.
DROP = ("--title-plugin", "--config")
REPLACE = {"--width": "1920", "--height": "1080"}


class Problem(Exception):
    """A reason to stop, in words for the player."""


def sha256(path, size=1 << 20):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(size):
            h.update(block)
    return h.hexdigest()


def find_root(folder):
    """The installation: the folder itself, or the one above when its data folder was chosen."""
    folder = Path(folder)
    for root in (folder, folder.parent):
        if (root / "data" / LAUNCH).is_file():
            return root.resolve()
    raise Problem(f"This is not a prepared {TITLE} folder. Run TriAevumForge there first, choose your own dump "
                  "and wait until it says the game is ready.")


def console_profile(launch):
    if launch.get("format") != "oot3d_native_game_launch_profile_v1":
        raise Problem("This TriAevum version is not supported yet: its start file has another format.")
    out, args, i = [], launch["arguments"], 0
    while i < len(args):
        name = args[i]
        if name in DROP:
            i += 2
        elif name in REPLACE:
            out += [name, REPLACE[name]]; i += 2
        else:
            out.append(name); i += 1
    for value in out:
        if re.match(r"^([A-Za-z]:[\\/]|/)", value) or ("${" in value and not value.startswith(RUNTIME)):
            raise Problem("The start file points outside the installation: " + value)
    out += ["--config", RUNTIME + "data/config/TriAevum.json", "--initialize-config", "product"]
    return {"format": launch["format"], "variables": {"runtime_dir": "${profile_dir}"}, "arguments": out}


def plan(folder):
    """Checks the installation. Returns (files, profile bytes); files are (path, name on the PS5, sha256 or None)."""
    root = find_root(folder)
    launch = json.loads((root / "data" / LAUNCH).read_text("utf-8-sig"))
    active = json.loads((root / "data/active-title.json").read_text("utf-8-sig"))
    if active.get("recipe") not in RECIPES:
        raise Problem("This installation was made from another game version. The PS5 version needs the "
                      + GAME["WANTED"] + ".")
    codes = list((root / "data/sources").glob("*/code.bin"))
    if not any(sha256(c) == CODE_SHA256 for c in codes):
        raise Problem("The game code in this installation is not the supported version, or is damaged.")
    profile = console_profile(launch)
    files = []
    for name in FOLDERS + OPTIONAL_FOLDERS:
        base = root / name
        if not base.is_dir():
            if name in OPTIONAL_FOLDERS: continue
            raise Problem(f"The folder {name} is missing. Prepare the game again with TriAevumForge.")
        for path in sorted(base.rglob("*")):
            if path.is_symlink():
                raise Problem(f"Unexpected link: {path}")
            if path.is_file() and path.suffix.lower() not in PC_ONLY:
                files.append((path, path.relative_to(root).as_posix()))
    files += [(root / n, n) for n in KEEP_ON_CONSOLE if (root / n).is_file()]
    names = {n for _, n in files}
    for value in profile["arguments"]:        # everything the start file needs must be in the list
        name = value.removeprefix(RUNTIME)
        if name == value or not (root / name).exists() or name.startswith("data/config/"):
            continue
        if name.split("/")[1:2] and name.split("/")[1] in ("savedata", "logs", "savestates", "textures", "runtime-state.json"):
            continue
        if name == "data/cache/renderer":
            continue
        if name not in names and not any(n.startswith(name + "/") for n in names):
            raise Problem("A needed file would be left out: " + name)
    return files, (json.dumps(profile, indent=2) + "\n").encode()


class Console:
    """An FTP connection that is opened again when it drops."""
    def __init__(self, host, port=2121, tries=4):
        self.host, self.port, self.tries, self.ftp = host, port, tries, None

    def open(self):
        self.close()
        ftp = ftplib.FTP()
        ftp.connect(self.host, self.port, timeout=30)
        ftp.login()
        ftp.voidcmd("TYPE I")
        self.ftp = ftp

    def close(self):
        if self.ftp:
            self.ftp.close()
        self.ftp = None

    def run(self, action):
        for attempt in range(self.tries):
            try:
                if self.ftp is None:
                    self.open()
                return action(self.ftp)
            except ftplib.error_perm:
                raise
            except (OSError, EOFError, ftplib.Error) as error:
                self.close()
                if attempt + 1 == self.tries:
                    raise Problem(f"The PS5 does not answer at {self.host}:{self.port} ({error}). Is the FTP server on?")
                time.sleep(1 + attempt)

    def size(self, name):
        try:
            return self.run(lambda f: (f.voidcmd("TYPE I"), f.size(name))[1])
        except ftplib.error_perm:
            return None

    def digest(self, name):
        def get(f):
            h = hashlib.sha256(); f.retrbinary("RETR " + name, h.update, 1 << 20); return h.hexdigest()
        try:
            return self.run(get)
        except ftplib.error_perm:
            return None

    def folder(self, name):
        made = ""
        for part in name.strip("/").split("/"):
            made += "/" + part
            try:
                self.run(lambda f: f.mkd(made))
            except ftplib.error_perm:
                pass                                    # it exists; a real refusal shows when the file is sent

    def put(self, source, name, progress=lambda n: None):
        """Sends to NAME.part, reads it back, and only then gives it its name."""
        part = name + ".part"
        def send(f):
            with (io.BytesIO(source) if isinstance(source, bytes) else open(source, "rb")) as data:
                h = hashlib.sha256()
                def sent(block):
                    h.update(block); progress(len(block))
                f.storbinary("STOR " + part, data, 1 << 20, sent)
                return h.hexdigest()
        want = self.run(send)
        if self.digest(part) != want:
            raise Problem("A file arrived damaged: " + name + ". Try again; finished files are kept.")
        def rename(f):
            try: f.voidcmd("DELE " + name)      # not f.delete: PS5 servers answer 226, which it refuses
            except ftplib.error_perm: pass
            f.rename(part, name)
        self.run(rename)


def first_settings(path, name):
    """The TopScreen settings of a first installation: the PC's, with the right stick moving the camera."""
    settings = json.loads(path.read_text("utf-8-sig")); settings["free_camera_enabled"] = True
    return (json.dumps(settings, indent=2) + "\n").encode()


def send(folder, host, port=2121, drive="/data", say=print, progress=lambda done, total: None, stop=lambda: False):
    if drive not in DRIVES:
        raise Problem("Unknown drive: " + drive)
    say("Checking your installation...")
    files, profile = plan(folder)
    total = sum(p.stat().st_size for p, _ in files); done = 0
    say(f"{len(files)} files, {total / 1e6:.0f} MB")
    ps5, base = Console(host, port), f"{drive}/{FOLDER}"
    ps5.run(lambda f: f.voidcmd("NOOP"))
    made = set(); same = 0
    for path, name in files:
        if stop():
            raise Problem("Stopped. Start again to continue where it ended.")
        target, size = f"{base}/{name}", path.stat().st_size
        there = ps5.size(target)
        if there is not None and (name in KEEP_ON_CONSOLE or (there == size and ps5.digest(target) == sha256(path))):
            same += 1
        else:
            parent = target.rsplit("/", 1)[0]
            if parent not in made:
                ps5.folder(parent); made.add(parent)
            say("Sending " + name)
            begun = done
            def tell(n):
                nonlocal begun
                begun += n; progress(min(begun, total), total)
            ps5.put(first_settings(path, name) if name.endswith("topscreen_ui.json") else path, target, tell)
        done += size; progress(done, total)
    # Last, so the game never starts with half of its files.
    if ps5.digest(f"{base}/launch_profile.json") != hashlib.sha256(profile).hexdigest():
        ps5.put(profile, f"{base}/launch_profile.json")
    ps5.close()
    say(f"Finished and checked. {same} files were already on the PS5. You can start Zelda: {GAME['NAME']}.")


if __name__ == "__main__":
    import argparse
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("folder"); a.add_argument("ps5"); a.add_argument("--port", type=int, default=2121)
    a.add_argument("--drive", default="/data", choices=DRIVES)
    a = a.parse_args()
    try: send(a.folder, a.ps5, a.port, a.drive)
    except Problem as problem: sys.exit(str(problem))
