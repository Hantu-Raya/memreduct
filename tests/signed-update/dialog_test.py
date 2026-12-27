"""Cancelling an update, and the language file: the real dialog against a local server.

usage: python dialog_test.py        run build_variants.sh first; takes about a minute

Runs only the test client in out/app. Nothing is installed: the exe download is always cancelled.
Only one copy can run at a time, so a running installed copy is stopped and started again after.
Exits nonzero when a check fails.
"""
import hashlib, http.server, pathlib, subprocess, sys, threading, time

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parent / "live"), str(HERE.parent / "updater")]
import sign_version as sv
from harness import dialogs_of, main_window, u, uia_names
from installed import processes, source_version, start_installed, stop_all

CLIENT_VERSION = "3.5.3.0"  # as in build_variants.sh
IDCANCEL, IDYES = 2, 6
IDM_CHECKUPDATES = 162
TDM_CLICK_BUTTON = 0x466

APP = HERE / "out" / "app"
CLIENT = APP / "memreduct.exe"
LANGUAGE = APP / "memreduct.lng"
CACHE = APP / "cache"
KEY = sv.load_key(HERE / "out" / "test-key.pem")
EXE = next((HERE / "out" / "www").glob("memreduct-plusplus-*-x64.exe")).read_bytes()
NEW_LANGUAGE = (HERE.parents[1] / "bin" / "memreduct.lng").read_bytes()
OLD_LANGUAGE = "\ufeff[Russian]\r\n000=5\r\n".encode("utf-16-le")
URL = "http://127.0.0.1:8765"

manifest = b""
manifest_delay = 0
stalled = False
sent = {}
failures = 0


class Server(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = {"/VERSION": manifest, "/app.exe": EXE, "/new.lng": NEW_LANGUAGE}[self.path]
        if self.path == "/VERSION":
            time.sleep(manifest_delay)
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        sent[self.path] = 0
        step = 8192 if self.path == "/app.exe" else len(body)
        try:
            for at in range(0, len(body), step):
                self.wfile.write(body[at:at + step])
                self.wfile.flush()
                sent[self.path] = at + step
                if self.path == "/app.exe":
                    time.sleep(8 if stalled and at >= step * 4 else .1)
        except OSError:
            sent[self.path + " closed"] = True

    def log_message(self, *_):
        pass


def check(name, ok, seen=""):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", name, "" if ok else seen, flush=True)


def publish(*records):
    global manifest
    manifest = sv.sign(KEY, "".join(r + ";\n" for r in records)).encode()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def until(condition, seconds):
    end = time.time() + seconds
    while time.time() < end:
        value = condition()
        if value:
            return value
        time.sleep(.1)
    return condition()


class Client:
    def __enter__(self):
        LANGUAGE.write_bytes(OLD_LANGUAGE)
        for path in CACHE.glob("*"):
            path.unlink()
        sent.clear()
        self.process = subprocess.Popen([str(CLIENT)], cwd=APP)
        self.main = until(lambda: main_window(self.process.pid), 10)
        time.sleep(1)
        return self

    def __exit__(self, *_):
        self.process.kill()
        self.process.wait()
        time.sleep(.5)

    def dialogs(self):
        return dialogs_of(self.process.pid, self.main)

    def ask(self):
        """Choose "Check for updates" and return the dialog, or None when none opens."""
        u.PostMessageW(self.main, 0x111, IDM_CHECKUPDATES, 0)
        found = until(self.dialogs, 5)
        return found[0] if found else None

    def text(self, dialog, wanted, seconds=12):
        names = []
        end = time.time() + seconds
        while time.time() < end:
            names = " | ".join(n for n in uia_names(dialog) if n)
            if any(w in names for w in wanted):
                break
        return names

    def click(self, dialog, button):
        u.PostMessageW(dialog, TDM_CLICK_BUTTON, button, 0)

    def alive(self):
        return self.process.poll() is None


OFFER = ["Update available"]
END = ["No updates", "finished", "does not match", "error"]
app_new = f"memreduct={source_version()}|{URL}/app.exe|{sha(EXE)}"
app_same = f"memreduct={CLIENT_VERSION}|{URL}/app.exe|{sha(EXE)}"


def language_tests():
    publish(app_same, f"language=1999999999|{URL}/new.lng|{sha(NEW_LANGUAGE)}")
    with Client() as c:
        dialog = c.ask()
        check("a language file with a hash is offered", "Language pack" in c.text(dialog, OFFER))
        c.click(dialog, IDYES)
        text = c.text(dialog, END)
        check("it replaces the old file", LANGUAGE.read_bytes() == NEW_LANGUAGE and "finished" in text, text)
        check("nothing is left behind", not list(APP.glob("*.new")) and not list(CACHE.glob("*")))

    publish(app_same, f"language=1999999999|{URL}/new.lng|{'0' * 64}")
    with Client() as c:
        dialog = c.ask()
        c.text(dialog, OFFER)
        c.click(dialog, IDYES)
        text = c.text(dialog, END)
        check("a language file with a wrong hash is refused", "does not match" in text, text)
        check("the old file stays", LANGUAGE.read_bytes() == OLD_LANGUAGE and not list(CACHE.glob("*")))

    no_hash = f"language=1999999999|{URL}/new.lng"
    publish(app_same, no_hash)
    with Client() as c:
        text = c.text(c.ask(), OFFER + END)
        check("a language file without a hash is not offered", "No updates" in text, text)

    publish(app_new, no_hash)
    with Client() as c:
        text = c.text(c.ask(), OFFER + END)
        check("the program is still offered next to it", "Update available" in text and "Language" not in text, text)


def cancel_tests():
    global stalled, manifest_delay
    publish(app_new)
    with Client() as c:
        dialog = c.ask()
        c.text(dialog, OFFER)
        c.click(dialog, IDYES)
        check("the download runs", until(lambda: sent.get("/app.exe", 0) > 40000, 5), sent)
        c.click(dialog, IDCANCEL)
        check("Cancel closes the dialog at once", until(lambda: not c.dialogs(), 1.5))
        check("the connection is closed", until(lambda: sent.get("/app.exe closed"), 5), sent)
        check("most of the file was not fetched", sent["/app.exe"] < len(EXE) // 2, sent)
        check("the partial file is gone", until(lambda: not list(CACHE.glob("*")), 3), list(CACHE.glob("*")))
        time.sleep(2)
        check("no dialog comes back", c.alive() and not c.dialogs())
        again = c.ask()
        check("the next check works", again and "Update available" in c.text(again, OFFER))
        c.click(again, IDCANCEL)

    stalled = True
    with Client() as c:
        dialog = c.ask()
        c.text(dialog, OFFER)
        c.click(dialog, IDYES)
        until(lambda: sent.get("/app.exe", 0) > 32768, 5)
        time.sleep(1)
        c.click(dialog, IDCANCEL)
        check("Cancel closes the dialog while the server is silent", until(lambda: not c.dialogs(), 1.5))
        time.sleep(10)
        check("the download ends when the server answers", c.alive() and not c.dialogs() and not list(CACHE.glob("*")))
        again = c.ask()
        check("the next check works after that", again and "Update available" in c.text(again, OFFER))
    stalled = False

    manifest_delay = 3
    with Client() as c:
        dialog = c.ask()
        time.sleep(.5)
        c.click(dialog, IDCANCEL)
        check("Cancel closes the dialog while it looks for updates", until(lambda: not c.dialogs(), 1.5))
        time.sleep(4)
        check("the late answer opens no dialog", c.alive() and not c.dialogs())
    manifest_delay = 0


threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", 8765), Server).serve_forever, daemon=True).start()
was_running = bool(processes())
stop_all()
try:
    language_tests()
    cancel_tests()
finally:
    stop_all()
    if was_running:
        start_installed()
print("all passed" if not failures else f"{failures} failed")
sys.exit(failures != 0)
