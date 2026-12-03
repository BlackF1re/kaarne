"""Local read-only plugin host. No credentials or design snapshots are served."""
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
from urllib.parse import urlsplit
from functools import partial

FILES = {"/manifest.json", "/plugin.js", "/index.html", "/ui.js", "/icon.svg", "/import-manifest.json", "/import.js", "/import.html", "/import-ui.js"}
class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, HEAD, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Allow-Private-Network", "true")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()
    def do_OPTIONS(self):
        self.send_response(204 if urlsplit(self.path).path in FILES else 404)
        self.end_headers()
    def do_GET(self):
        if urlsplit(self.path).path not in FILES:
            self.send_error(404)
        else:
            super().do_GET()
    def do_HEAD(self):
        if urlsplit(self.path).path not in FILES:
            self.send_error(404)
        else:
            super().do_HEAD()
if __name__ == "__main__":
    root = str(Path(__file__).resolve().parent)
    server = ThreadingHTTPServer(("127.0.0.1", 8765), partial(Handler, directory=root))
    print("Install this manifest in Penpot: http://localhost:8765/manifest.json", flush=True)
    print("One-time source importer: http://localhost:8765/import-manifest.json", flush=True)
    print("Leave this window open. Ctrl+C stops the server.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
