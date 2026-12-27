"""Stands in for GitHub's releases page while testing the updater."""
import hashlib, http.server, json
BODY = bytes(range(256)) * 1171 + bytes(224)
BASE = "http://127.0.0.1:8765/"
def release(tag, url, digest):
    return {"tag_name": tag, "assets": [{"name": "DKC-LAB-Vox-Effect-Setup.exe", "browser_download_url": url, "size": len(BODY), "digest": "sha256:" + digest}]}
good = hashlib.sha256(BODY).hexdigest()
PAGES = {"/good": release("v9.2.0", BASE + "download/setup.exe", good), "/tampered": release("v9.2.0", BASE + "download/setup.exe", "0" * 64),
         "/wronghost": release("v9.2.0", "http://127.0.0.1:8765/elsewhere/setup.exe", good), "/old": release("v1.0.0", BASE + "download/setup.exe", good)}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        page = PAGES.get(self.path); body = json.dumps(page).encode() if page else BODY if self.path.startswith("/download/") else None
        self.send_response(200 if body else 404); self.send_header("Content-Length", str(len(body or b""))); self.end_headers(); self.wfile.write(body or b"")
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(("127.0.0.1", 8765), H).serve_forever()
