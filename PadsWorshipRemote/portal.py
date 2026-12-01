"""Route each public phone session to its own notebook tunnel."""

from __future__ import annotations

import http.client
import json
import pathlib
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

DEVICE_PATH = re.compile(r"^/d/([a-f0-9]{32})/(|phone\.html|phone\.css|phone\.js|pair|state|command)$")


def load_devices(path: pathlib.Path) -> dict[str, int]:
    """Read an explicit device-to-loopback map; e.g. load_devices(Path('devices.json'))."""
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict):
        raise ValueError(f"{path} has {type(value).__name__}; expected JSON object")
    devices: dict[str, int] = {}
    for device_id, port in value.items():
        if not isinstance(device_id, str) or not re.fullmatch(r"[a-f0-9]{32}", device_id):
            raise ValueError(f"{path} has ID {device_id!r}; expected 32 hex digits")
        if not isinstance(port, int) or not 1024 <= port <= 65535:
            raise ValueError(f"{path} has port {port!r}; expected 1024..65535")
        devices[device_id] = port
    return devices


def portal_page() -> bytes:
    """Show the shared entry without revealing connected devices; e.g. portal_page()."""
    return ("<!doctype html><html lang='pt-BR'><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>Pads Worship</title><style>body{margin:0;background:#0c1220;color:white;"
            "font:17px system-ui;display:grid;place-items:center;min-height:100dvh}main{width:min(90vw,420px);"
            "background:#192337;padding:28px;border-radius:18px}h1{margin:0 0 12px}p{color:#becbe1}"
            "input,button{box-sizing:border-box;width:100%;padding:16px;border-radius:10px;font:inherit}"
            "input{background:#29354a;color:white;border:1px solid #61748e}"
            "button{margin-top:14px;background:#225f85;color:white;border:0}</style>"
            "<main><h1>Pads Worship</h1><p>Cole o código do seu notebook ou abra o link "
            "que ele mostra. O PIN é solicitado na próxima tela.</p><form id='device'>"
            "<input id='code' aria-label='Código do notebook' autocomplete='off' "
            "placeholder='Código do notebook' required pattern='[a-fA-F0-9]{32}' maxlength='32'>"
            "<button>ABRIR CONTROLE</button></form></main><script>"
            "document.getElementById('device').onsubmit=e=>{e.preventDefault();"
            "location.href='/d/'+document.getElementById('code').value.toLowerCase()+'/'}"
            "</script></html>").encode()


class PairLimiter:
    """Bound PIN guesses before they reach any notebook."""

    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.attempts: dict[str, list[float]] = {}

    def allow(self, device_id: str, address: str) -> bool:
        """Limit attempts per phone and per device; e.g. allow('id', '192.0.2.1')."""
        now = time.monotonic()
        keys = (f"{device_id}:{address}", device_id)
        with self.lock:
            for key, limit in zip(keys, (5, 30)):
                recent = [stamp for stamp in self.attempts.get(key, []) if now - stamp < 60]
                if len(recent) >= limit:
                    return False
            for key in keys:
                self.attempts.setdefault(key, []).append(now)
        return True


class PortalHandler(BaseHTTPRequestHandler):
    """Proxy only known routes to a configured local SSH endpoint."""

    def do_GET(self) -> None:
        """Serve portal or a device page; e.g. GET /d/<id>/."""
        if self.path == "/":
            self.reply(200, portal_page(), "text/html; charset=utf-8")
            return
        self.route_request()

    def do_POST(self) -> None:
        """Forward a bounded pair or command request; e.g. POST /d/<id>/pair."""
        self.route_request()

    def route_request(self) -> None:
        """Resolve a single device and route; e.g. route_request()."""
        match = DEVICE_PATH.fullmatch(urlsplit(self.path).path)
        if not match or urlsplit(self.path).query:
            self.reply(404, b"Not found", "text/plain")
            return
        device_id, route = match.groups()
        port = self.server.devices.get(device_id)  # type: ignore[attr-defined]
        if port is None or not self.allowed_route(route, device_id):
            self.reply(404, b"Not found", "text/plain")
            return
        self.forward(port, f"/{route}" if route else "/")

    def allowed_route(self, route: str, device_id: str) -> bool:
        """Restrict methods and pairing guesses; e.g. allowed_route('pair', id)."""
        if self.command == "GET":
            return route in ("", "phone.html", "phone.css", "phone.js", "state")
        if route not in ("pair", "command"):
            return False
        if route == "pair":
            return self.server.limiter.allow(device_id, self.client_ip())  # type: ignore[attr-defined]
        return True

    def client_ip(self) -> str:
        """Use the nearest forwarded client hop; e.g. client_ip()."""
        forwarded = self.headers.get("X-Forwarded-For", "")
        return forwarded.split(",")[-1].strip() or self.client_address[0]

    def request_body(self) -> bytes:
        """Accept only small JSON commands; e.g. request_body()."""
        length = int(self.headers.get("Content-Length", "0"))
        if length < 1 or length > 2048:
            raise ValueError(f"body has {length} bytes; expected 1..2048")
        return self.rfile.read(length)

    def forward(self, port: int, route: str) -> None:
        """Send a request to exactly one device's loopback port; e.g. forward(28765, '/state')."""
        try:
            body = self.request_body() if self.command == "POST" else None
            headers = {"Host": self.server.public_host,  # type: ignore[attr-defined]
                       "X-Pads-Client-IP": self.client_ip()}
            for name in ("Origin", "X-Pads-Token", "Content-Type"):
                if self.headers.get(name):
                    headers[name] = self.headers[name]
            connection = http.client.HTTPConnection("127.0.0.1", port, timeout=4)
            connection.request(self.command, route, body=body, headers=headers)
            response = connection.getresponse()
            payload = response.read(1_000_001)
            if len(payload) > 1_000_000:
                raise ValueError(f"response has >1000000 bytes; expected <=1000000")
            self.reply(response.status, payload, response.getheader("Content-Type", "application/octet-stream"))
            connection.close()
        except (OSError, ValueError, http.client.HTTPException):
            self.reply(503, b"Notebook indisponivel", "text/plain; charset=utf-8")

    def reply(self, status: int, body: bytes, content_type: str) -> None:
        """Return no-cache content; e.g. reply(404, b'', 'text/plain')."""
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-Frame-Options", "DENY")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: object) -> None:
        """Keep request paths out of logs; e.g. log_message('%s', '/')."""


class PortalServer(ThreadingHTTPServer):
    """Serve routed devices behind the existing HTTPS proxy."""

    daemon_threads = True

    def __init__(self, address: tuple[str, int], public_host: str,
                 devices: dict[str, int]) -> None:
        self.public_host = public_host
        self.devices = devices
        self.limiter = PairLimiter()
        super().__init__(address, PortalHandler)


def main() -> None:
    """Run a configured portal; e.g. python portal.py devices.json."""
    path = pathlib.Path(sys.argv[1])
    address = sys.argv[2] if len(sys.argv) > 2 else "127.0.0.1"
    PortalServer((address, 8767), "pads.ayresads.com.br", load_devices(path)).serve_forever()


if __name__ == "__main__":
    main()
