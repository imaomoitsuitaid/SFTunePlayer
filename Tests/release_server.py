# A pretend GitHub release for HotReloadTest --update:  release_server.py <core file> <asset name> <version> <port>
import hashlib, http.server, json, sys
core, name, version, port = sys.argv[1:5]
data = open(core, "rb").read()
base = f"http://127.0.0.1:{port}"
release = json.dumps({"tag_name": "v" + version, "html_url": base, "body": "", "assets": [
    {"name": name, "size": len(data), "digest": "sha256:" + hashlib.sha256(data).hexdigest(), "browser_download_url": base + "/core"}]}).encode()

class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = data if self.path == "/core" else release
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

http.server.ThreadingHTTPServer(("127.0.0.1", int(port)), Handler).serve_forever()
