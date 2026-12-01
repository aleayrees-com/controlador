"""Local command bridge between the phone page and one Pads Worship VST instance."""

from __future__ import annotations

import json
import hmac
import secrets
import socket
import socketserver
import threading
import time
from dataclasses import dataclass, field

from pairing_store import PairingStore, token_digest


def fresh_pin(previous: str) -> str:
    """Make a fresh pairing PIN; e.g. fresh_pin('1234')."""
    candidate = f"{secrets.randbelow(10_000):04d}"
    while candidate == previous:
        candidate = f"{secrets.randbelow(10_000):04d}"
    return candidate


@dataclass
class PluginConnection:
    """Keep a connected VST and its latest snapshot; e.g. PluginConnection(sock)."""

    socket: socket.socket
    state: dict[str, object] = field(default_factory=dict)
    lock: threading.Lock = field(default_factory=threading.Lock)
    updated_at: float = 0.0

    def send(self, command: dict[str, object]) -> None:
        """Send one bounded command to the VST; e.g. send({'cmd': 'stop'})."""
        message = json.dumps(command, separators=(",", ":")).encode() + b"\n"
        if len(message) > 2048:
            raise ValueError(f"command has {len(message)} bytes; expected at most 2048")
        with self.lock:
            self.socket.sendall(message)


class BridgeState:
    """Own pairing and the active VST connection; e.g. BridgeState()."""

    def __init__(self, store: PairingStore | None = None) -> None:
        self.pin = fresh_pin("")
        self.pin_issued_at = time.monotonic()
        self.pin_failures = 0
        self.store = store
        self.active_digest = store.digest if store else ""
        self.invitation = ""
        self.invitation_expires = 0.0
        self.plugin: PluginConnection | None = None
        self.lock = threading.Lock()
        self.attempts: dict[str, list[float]] = {}

    def pair(self, address: str, pin: str) -> str | None:
        """Grant a session after a limited PIN attempt; e.g. pair('192.168.1.2', pin)."""
        now = time.monotonic()
        with self.lock:
            self.refresh_pin(now)
            recent = [value for value in self.attempts.get(address, []) if now - value < 60]
            if len(recent) >= 5 or self.pin_failures >= 5:
                return None
            recent.append(now)
            self.attempts[address] = recent
            if not secrets.compare_digest(pin, self.pin):
                self.pin_failures += 1
                return None
            return self.grant_session(now)

    def grant_session(self, now: float) -> str:
        """Trust one phone after verified pairing; e.g. grant_session(time.monotonic())."""
        token = secrets.token_urlsafe(32)
        if self.store:
            self.store.save(token)
        self.active_digest = token_digest(token)
        self.pin = fresh_pin(self.pin)
        self.pin_issued_at = now
        self.pin_failures = 0
        self.invitation = ""
        return token

    def current_invitation(self) -> tuple[str, int]:
        """Issue one short-lived QR invitation; e.g. current_invitation()."""
        now = time.monotonic()
        with self.lock:
            if not self.invitation or now >= self.invitation_expires:
                self.invitation = secrets.token_urlsafe(24)
                self.invitation_expires = now + 90
            return self.invitation, max(0, int(self.invitation_expires - now))

    def pair_invitation(self, invitation: str) -> str | None:
        """Consume a valid QR invitation once; e.g. pair_invitation('opaque')."""
        with self.lock:
            valid = invitation and time.monotonic() < self.invitation_expires
            if not valid or not hmac.compare_digest(invitation, self.invitation):
                return None
            self.invitation = ""
            self.invitation_expires = 0.0
            return self.grant_session(time.monotonic())

    def refresh_pin(self, now: float) -> None:
        """Rotate an expired code while preserving live sessions; e.g. refresh_pin(time.monotonic())."""
        if now - self.pin_issued_at < 120:
            return
        self.pin = fresh_pin(self.pin)
        self.pin_issued_at = now
        self.pin_failures = 0

    def current_pin(self) -> str:
        """Return the currently valid short PIN; e.g. current_pin()."""
        with self.lock:
            self.refresh_pin(time.monotonic())
            return self.pin

    def valid_session(self, token: str) -> bool:
        """Accept the trusted phone across app restarts; e.g. valid_session('opaque-token')."""
        with self.lock:
            return bool(token and self.active_digest and hmac.compare_digest(
                token_digest(token), self.active_digest))

    def revoke(self) -> None:
        """Forget the trusted phone; e.g. revoke()."""
        with self.lock:
            if self.store:
                self.store.clear()
            self.active_digest = ""
            self.invitation = ""

    def register(self, connection: PluginConnection) -> None:
        """Select the most recent VST instance; e.g. register(connection)."""
        with self.lock:
            self.plugin = connection

    def disconnect(self, connection: PluginConnection) -> None:
        """Clear a departed VST only if it is active; e.g. disconnect(connection)."""
        with self.lock:
            if self.plugin is connection:
                self.plugin = None

    def snapshot(self) -> dict[str, object]:
        """Read the latest VST state; e.g. snapshot()['connected']."""
        with self.lock:
            plugin = self.plugin
            if plugin is None or time.monotonic() - plugin.updated_at > 3:
                return {"connected": False}
            return {"connected": True, **plugin.state}

    def command(self, command: dict[str, object]) -> bool:
        """Forward to the active VST; e.g. command({'cmd': 'stop'})."""
        with self.lock:
            plugin = self.plugin
        if plugin is None or time.monotonic() - plugin.updated_at > 3:
            return False
        try:
            plugin.send(command)
            return True
        except OSError:
            self.disconnect(plugin)
            return False


class PluginHandler(socketserver.StreamRequestHandler):
    """Receive newline JSON snapshots from a loopback VST connection."""

    def handle(self) -> None:
        connection = PluginConnection(self.request)
        self.server.bridge.register(connection)  # type: ignore[attr-defined]
        try:
            while line := self.rfile.readline(16385):
                if len(line) > 16384:
                    break
                snapshot = json.loads(line)
                if not isinstance(snapshot, dict):
                    break
                connection.state = snapshot
                connection.updated_at = time.monotonic()
        except (ConnectionError, json.JSONDecodeError, OSError):
            pass
        finally:
            self.server.bridge.disconnect(connection)  # type: ignore[attr-defined]


class PluginServer(socketserver.ThreadingTCPServer):
    """Accept only local VST clients; e.g. PluginServer(('127.0.0.1', 8766), bridge)."""

    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, address: tuple[str, int], bridge: BridgeState) -> None:
        self.bridge = bridge
        super().__init__(address, PluginHandler)
