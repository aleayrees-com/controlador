"""PIN protected phone interface for the Pads Worship local bridge."""

from __future__ import annotations

import json
import ipaddress
import pathlib
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from collections.abc import Callable
from urllib.parse import urlsplit

from remote_bridge import BridgeState
from remote_protocol import valid_command
from remote_qr import qr_rows

PAGE = pathlib.Path(__file__).with_name("phone.html")
STYLE = pathlib.Path(__file__).with_name("phone.css")
SCRIPT = pathlib.Path(__file__).with_name("phone.js")


def local_phone_host(hostname: str) -> bool:
    """Allow a phone on the same LAN; e.g. local_phone_host('192.168.1.2')."""
    if hostname == "localhost":
        return True
    try:
        address = ipaddress.ip_address(hostname)
    except ValueError:
        return False
    return address.is_private or address.is_loopback


def trusted_origin(origin: str | None, host_header: str, public_host: str) -> bool:
    """Keep browser commands on the LAN or configured domain; e.g. trusted_origin(None, 'localhost:8765', '')."""
    try:
        target = urlsplit(f"//{host_header}")
        hostname = (target.hostname or "").lower()
        if target.username or target.password or target.path or target.query:
            return False
        public = bool(public_host) and hostname == public_host.lower()
        if not public and not local_phone_host(hostname):
            return False
        if origin is None:
            return True
        source = urlsplit(origin)
        scheme = "https" if public else "http"
        default_port = 443 if public else 80
        return (source.scheme == scheme and source.hostname == hostname
                and (source.port or default_port) == (target.port or default_port))
    except ValueError:
        return False


class PhoneHandler(BaseHTTPRequestHandler):
    """Serve the phone page and authenticated commands on the hotspot LAN."""

    def do_GET(self) -> None:
        """Serve the page or live state; e.g. GET /state."""
        if self.path in ("/setup", "/show", "/alive"):
            self.handle_local_get()
        elif self.path in ("/", "/phone.html"):
            self.reply(200, PAGE.read_bytes(), "text/html; charset=utf-8")
        elif self.path == "/phone.css":
            self.reply(200, STYLE.read_bytes(), "text/css; charset=utf-8")
        elif self.path == "/phone.js":
            self.reply(200, SCRIPT.read_bytes(), "text/javascript; charset=utf-8")
        elif self.path == "/state" and self.authorized():
            self.json_reply(200, self.server.bridge.snapshot())  # type: ignore[attr-defined]
        else:
            self.json_reply(401, {"error": "PIN necessário"})

    def local_request(self) -> bool:
        """Restrict setup secrets to notebook processes; e.g. local_request()."""
        return (self.client_address[0] == "127.0.0.1"
            and self.headers.get("Host", "") == "127.0.0.1:8765")

    def handle_local_get(self) -> None:
        """Show setup data only to the VST; e.g. GET /setup."""
        if not self.local_request():
            self.json_reply(403, {"error": "Acesso local necessário"})
            return
        if self.path == "/show":
            self.server.show_requested.set()  # type: ignore[attr-defined]
            self.json_reply(200, {"ok": True})
            return
        if self.path == "/alive":
            self.json_reply(200, {"ok": True})
            return
        self.json_reply(200, self.server.setup_snapshot())  # type: ignore[attr-defined]

    def do_POST(self) -> None:
        """Pair a phone or forward its command; e.g. POST /command."""
        if self.path == "/revoke":
            self.handle_local_revoke()
            return
        if not trusted_origin(self.headers.get("Origin"), self.headers.get("Host", ""),
                              self.server.public_host):  # type: ignore[attr-defined]
            self.json_reply(403, {"error": "Origem inválida"})
            return
        try:
            value = self.read_json_body()
        except (ValueError, json.JSONDecodeError):
            self.json_reply(400, {"error": "JSON inválido"})
            return
        self.dispatch_post(value)

    def handle_local_revoke(self) -> None:
        """Let this notebook forget a paired phone; e.g. POST /revoke."""
        if not self.local_request():
            self.json_reply(403, {"error": "Acesso local necessário"})
            return
        self.server.bridge.revoke()  # type: ignore[attr-defined]
        self.json_reply(200, {"ok": True})

    def read_json_body(self) -> dict[str, object]:
        """Parse a small JSON object; e.g. read_json_body()."""
        length = int(self.headers.get("Content-Length", "0"))
        if length < 1 or length > 2048:
            raise ValueError(f"body has {length} bytes; expected 1..2048")
        value = json.loads(self.rfile.read(length))
        if not isinstance(value, dict):
            raise ValueError(f"body is {type(value).__name__}; expected JSON object")
        return value

    def dispatch_post(self, value: dict[str, object]) -> None:
        """Route pairing or one authenticated command; e.g. dispatch_post({'pin': '123456'})."""
        if self.path == "/pair":
            address = self.client_address[0]
            if address == "127.0.0.1" and self.server.public_host:  # type: ignore[attr-defined]
                address = self.headers.get("X-Pads-Client-IP", address)
            bridge = self.server.bridge  # type: ignore[attr-defined]
            token = (bridge.pair_invitation(str(value["invite"])) if "invite" in value
                else bridge.pair(address, str(value.get("pin", ""))))
            self.json_reply(200 if token else 403, {"token": token} if token else {"error": "PIN inválido ou limite atingido"})
        elif self.path == "/command" and self.authorized() and valid_command(value):
            sent = self.server.bridge.command(value)  # type: ignore[attr-defined]
            self.json_reply(200 if sent else 503, {"ok": sent})
        else:
            self.json_reply(400, {"error": "Comando inválido ou acesso negado"})

    def authorized(self) -> bool:
        """Check the private session token; e.g. authorized()."""
        token = self.headers.get("X-Pads-Token", "")
        return bool(token) and self.server.bridge.valid_session(token)  # type: ignore[attr-defined]

    def json_reply(self, status: int, value: dict[str, object]) -> None:
        """Send a compact JSON response; e.g. json_reply(200, {'ok': True})."""
        self.reply(status, json.dumps(value).encode(), "application/json")

    def reply(self, status: int, body: bytes, content_type: str) -> None:
        """Return one uncached response; e.g. reply(200, b'ok', 'text/plain')."""
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: object) -> None:
        """Suppress HTTP noise in the desktop interface; e.g. log_message('%s', '/')."""


class PhoneServer(ThreadingHTTPServer):
    """Host the phone page on all laptop adapters; e.g. PhoneServer(bridge)."""

    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, bridge: BridgeState, address: tuple[str, int] = ("0.0.0.0", 8765),
                 public_host: str = "", device_id: str = "",
                 qr_factory: Callable[[str], list[str]] = qr_rows,
                 config_path: pathlib.Path | None = None) -> None:
        self.bridge = bridge
        self.public_host = public_host
        self.public_url = (f"https://{public_host}/d/{device_id}/" if public_host else "")
        self.local_url = ""
        self.qr_factory = qr_factory
        self.config_path = config_path
        self.show_requested = threading.Event()
        self.qr_cache_token = ""
        self.qr_cache_rows: list[str] = []
        super().__init__(address, PhoneHandler)

    def setup_snapshot(self) -> dict[str, object]:
        """Describe the active pairing invitation; e.g. setup_snapshot()['pin']."""
        invitation, remaining = self.bridge.current_invitation()
        link = self.public_url or self.local_url
        config_present, config_error = self.probe_config()
        if link and invitation != self.qr_cache_token:
            self.qr_cache_rows = self.qr_factory(f"{link}#invite={invitation}")
            self.qr_cache_token = invitation
        return {"link": link, "local_link": self.local_url,
            "pin": self.bridge.current_pin(), "paired": bool(self.bridge.active_digest),
            "expires_in": remaining, "qr": self.qr_cache_rows if link else [],
            "config_path": str(self.config_path) if self.config_path else "",
            "config_present": config_present, "config_error": config_error}

    def probe_config(self) -> tuple[bool, str]:
        """Explain a local config lookup failure; e.g. probe_config()[0]."""
        if self.config_path is None:
            return False, "path unset"
        try:
            self.config_path.stat()
            return True, ""
        except OSError as error:
            return False, f"{type(error).__name__}: errno={error.errno}, winerror={getattr(error, 'winerror', None)}"
