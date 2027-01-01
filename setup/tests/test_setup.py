"""Runs the tool against a small FTP server on this computer, with invented files."""
import hashlib, http.server, json, os, socket, socketserver, sys, tempfile, threading, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import core, download
from game import NAME


EXTRA = "data/prepared/u/romfs/x.gar" if NAME == "majora" else "data/mods/topscreen/u/x.o3tu"


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        s = self.server; self.say("220 ok"); data = None; old = None
        real = lambda n: s.root / n.lstrip("/")
        for line in self.rfile:
            cmd, _, arg = line.decode().rstrip("\r\n").partition(" "); cmd = cmd.upper(); s.seen.append((cmd, arg))
            if cmd in ("USER", "TYPE", "NOOP"): self.say("230 ok" if cmd == "USER" else "200 ok")
            elif cmd == "PASV":
                data = socket.create_server(("127.0.0.1", 0)); p = data.getsockname()[1]
                self.say(f"227 ok (127,0,0,1,{p >> 8},{p & 255})")
            elif cmd == "EPSV":
                self.say("500 no")
            elif cmd == "SIZE":
                self.say(f"213 {real(arg).stat().st_size}" if real(arg).is_file() else "550 none")
            elif cmd == "MKD":
                if real(arg).exists(): self.say("550 exists")
                else: real(arg).mkdir(); self.say("257 made")
            elif cmd == "DELE":
                if real(arg).is_file(): real(arg).unlink(); self.say("226 File deleted")
                else: self.say("550 none")
            elif cmd == "RNFR": old = real(arg); self.say("350 ok")
            elif cmd == "RNTO": old.rename(real(arg)); self.say("250 ok")
            elif cmd == "STOR":
                if s.drops: s.drops -= 1; data.close(); return           # the connection breaks
                self.say("150 ok"); c, _ = data.accept(); b = b""
                while x := c.recv(65536): b += x
                if s.damage: s.damage -= 1; b = b[:-1] + b"?"
                c.close(); data.close(); real(arg).write_bytes(b); self.say("226 ok")
            elif cmd == "RETR":
                if not real(arg).is_file(): self.say("550 none"); continue
                self.say("150 ok"); c, _ = data.accept(); c.sendall(real(arg).read_bytes()); c.close(); data.close(); self.say("226 ok")
            else: self.say("500 no")

    def say(self, t): self.wfile.write((t + "\r\n").encode())


class Server(socketserver.ThreadingTCPServer): daemon_threads = True; allow_reuse_address = True


class SetupTest(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup); t = Path(t.name)
        self.pc, self.ps5 = t / "pc's folder", t / "ps5"; (self.ps5 / "data").mkdir(parents=True)
        self.server = Server(("127.0.0.1", 0), Handler); self.server.root = self.ps5; self.server.seen = []; self.server.drops = self.server.damage = 0
        threading.Thread(target=self.server.serve_forever, daemon=True).start(); self.addCleanup(self.server.server_close); self.addCleanup(self.server.shutdown)
        def w(n, b=b"x"):
            p = self.pc / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b if isinstance(b, bytes) else json.dumps(b).encode())
        self.w = w
        code = b"invented code"; core.CODE_SHA256 = hashlib.sha256(code).hexdigest()
        w("data/sources/a/code.bin", code); w("data/sources/a/romfs.bin", os.urandom(3000000))
        w("data/titles/t/process-manifest.json"); w("data/titles/t/title.dll"); w("resources/a b.json")
        w(EXTRA); w("data/shader-seeds/s/portable.o3ps"); w("data/cache/water/w/w.txt"); w("data/cache/scene-lights/l/l.json")
        w("data/config/game_language.json", b"pc"); w("data/config/TriAevum.json", b"pc"); w("data/savedata/save", b"pc"); w("data/logs/log")
        w("data/active-title.json", {"recipe": core.RECIPES[0]}); r = core.RUNTIME
        self.launch = ["--title-plugin", r + "private/x.dll", "--a32-process-manifest", r + "data/titles/t/process-manifest.json", "--config", r + "data/config/TriAevum.json",
                       "--save-data", r + "data/savedata", "--width", "1280", "--height", "720", "--title-romfs-layer", r + EXTRA.rsplit("/", 1)[0]]
        w("data/" + core.LAUNCH, {"format": "oot3d_native_game_launch_profile_v1", "arguments": self.launch})
        self.game = self.ps5 / "data" / core.FOLDER

    def send(self, folder=None): core.send(folder or self.pc, "127.0.0.1", self.server.server_address[1], say=lambda t: None)

    def test_sends_only_what_is_needed(self):
        self.send(); have = {p.relative_to(self.game).as_posix() for p in self.game.rglob("*") if p.is_file()}
        self.assertEqual(have, {"data/sources/a/code.bin", "data/sources/a/romfs.bin", "data/titles/t/process-manifest.json", "resources/a b.json", EXTRA,
                                "data/shader-seeds/s/portable.o3ps", "data/cache/water/w/w.txt", "data/cache/scene-lights/l/l.json", "data/config/game_language.json", "launch_profile.json"})
        a = json.loads((self.game / "launch_profile.json").read_text())["arguments"]
        self.assertEqual(a[a.index("--width") + 1], "1920"); self.assertNotIn("--title-plugin", a); self.assertEqual(a.count("--config"), 1)
        self.assertTrue([x for c, x in self.server.seen if c == "RNTO"][-1].endswith("launch_profile.json"))

    def test_keeps_saves_and_settings_and_resumes(self):
        for n in ("data/savedata/save", "data/config/TriAevum.json", "data/config/game_language.json"):
            p = self.game / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_text("ps5")
        self.send(); self.server.seen.clear(); (self.game / "resources/a b.json").write_bytes(b"y"); self.send()
        self.assertEqual([x for c, x in self.server.seen if c == "STOR"], [f"/data/{core.FOLDER}/resources/a b.json.part"])
        for n in ("data/savedata/save", "data/config/TriAevum.json", "data/config/game_language.json"): self.assertEqual((self.game / n).read_text(), "ps5")

    @unittest.skipIf(NAME == "majora", "Ocarina only")
    def test_first_settings_turn_the_camera_on(self):
        name = "data/config/topscreen_ui.json"
        self.w(name, {"free_camera_enabled": False, "hud_scale": 0.7}); self.w("data/mods/romfs/o/romfs_overlay.o3ro"); self.w("data/mods/romfs-sources/s/big.zar"); self.send()
        self.assertEqual(json.loads((self.game / name).read_text()), {"free_camera_enabled": True, "hud_scale": 0.7})
        self.assertTrue((self.game / "data/mods/romfs/o/romfs_overlay.o3ro").is_file()); self.assertFalse((self.game / "data/mods/romfs-sources").exists())
        (self.game / name).write_text("ps5"); self.send(); self.assertEqual((self.game / name).read_text(), "ps5")

    def test_broken_connection_is_retried(self): self.server.drops = 2; self.send(); self.assertTrue((self.game / "launch_profile.json").is_file())

    def test_damage_is_found(self):
        self.server.damage = 1
        with self.assertRaisesRegex(core.Problem, "damaged"): self.send()
        self.assertFalse((self.game / "launch_profile.json").exists()); self.send()

    def test_wrong_game(self):
        self.w("data/sources/a/code.bin", b"other")
        with self.assertRaisesRegex(core.Problem, "supported version"): self.send()
        self.assertFalse(self.game.exists())

    def test_wrong_folder(self):
        with self.assertRaisesRegex(core.Problem, "prepared"): self.send(self.ps5)
        self.send(self.pc / "data")

    def test_needed_file_left_out(self):
        self.w("elsewhere/f"); self.w("data/" + core.LAUNCH, {"format": "oot3d_native_game_launch_profile_v1", "arguments": self.launch + ["--new", core.RUNTIME + "elsewhere/f"]})
        with self.assertRaisesRegex(core.Problem, "left out"): self.send()

    def test_download_is_checked(self):
        web = self.pc / "web"; web.mkdir(); (web / "p.zip").write_bytes(b"package"); H = lambda *a: http.server.SimpleHTTPRequestHandler(*a, directory=str(web))
        H = type("H", (http.server.SimpleHTTPRequestHandler,), {"__init__": lambda s, *a: http.server.SimpleHTTPRequestHandler.__init__(s, *a, directory=str(web)), "log_message": lambda *a: None})
        s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); self.addCleanup(s.server_close); self.addCleanup(s.shutdown)
        base = f"http://127.0.0.1:{s.server_address[1]}/"
        download.PACKAGES["t"] = ("p.zip", 7, hashlib.sha256(b"package").hexdigest()); self.assertEqual(download.fetch("t", self.ps5, base=base).read_bytes(), b"package")
        download.PACKAGES["t"] = ("p.zip", 7, "0" * 64)
        with self.assertRaises(core.Problem): download.fetch("t", self.pc, base=base)
        self.assertFalse((self.pc / "p.zip").exists() or (self.pc / "p.zip.part").exists())


if __name__ == "__main__": unittest.main()
