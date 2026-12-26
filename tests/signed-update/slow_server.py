"""Serve out/www like http.server, but send .exe files slowly (about 3 s), like a real download."""
import http.server, os, pathlib, time

class Slow(http.server.SimpleHTTPRequestHandler):
    def copyfile(self, source, outputfile):
        if not self.path.endswith(".exe"):
            return super().copyfile(source, outputfile)
        while chunk := source.read(16384):
            outputfile.write(chunk)
            outputfile.flush()
            time.sleep(0.12)

WWW = pathlib.Path(__file__).resolve().parent / "out" / "www"
WWW.mkdir(parents=True, exist_ok=True)
os.chdir(WWW)
http.server.ThreadingHTTPServer(("127.0.0.1", 8765), Slow).serve_forever()
