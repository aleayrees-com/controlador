"""Optional outbound SSH tunnel for a private Pads Worship domain."""

from __future__ import annotations

import json
import ctypes
import os
import pathlib
import re
import subprocess
import sys
import threading
from dataclasses import dataclass


@dataclass(frozen=True)
class TunnelSettings:
    """Describe one domain relay; e.g. TunnelSettings('pads.example.com', ...)."""

    public_host: str
    device_id: str
    server: str
    user: str
    key_file: str
    listen_host: str
    listen_port: int


def roaming_directory() -> pathlib.Path:
    """Find the active Windows profile config; e.g. roaming_directory()."""
    candidates = [pathlib.Path(os.environ.get("APPDATA", pathlib.Path.home()))]
    candidates.append(pathlib.Path.home() / "AppData" / "Roaming")
    if os.name == "nt":
        location = ctypes.create_unicode_buffer(4096)
        if ctypes.windll.shell32.SHGetFolderPathW(None, 26, None, 0, location) == 0:
            candidates.append(pathlib.Path(location.value))
    for candidate in candidates:
        if (candidate / "Pads Worship Remote" / "domain.json").is_file():
            return candidate
    return candidates[0]


def tunnel_config_path() -> pathlib.Path:
    """Locate notebook-specific relay settings; e.g. tunnel_config_path()."""
    roaming_path = roaming_directory() / "Pads Worship Remote" / "domain.json"
    installed_path = pathlib.Path(sys.executable).parent / "domain.json"
    if getattr(sys, "frozen", False) and installed_path.is_file():
        return installed_path
    return roaming_path


def load_tunnel_settings() -> TunnelSettings | None:
    """Read an owner-specific relay config; e.g. load_tunnel_settings()."""
    path = tunnel_config_path()
    if not path.exists():
        return None
    value = json.loads(path.read_text(encoding="utf-8"))
    required = ("public_host", "device_id", "server", "user", "key_file", "listen_host", "listen_port")
    if not isinstance(value, dict) or any(field not in value for field in required):
        raise ValueError(f"{path} has {value!r}; expected fields {required}")
    if any(not isinstance(value[field], str) for field in required[:-1]):
        raise ValueError(f"{path} has {value!r}; expected six strings and one integer")
    if not isinstance(value["listen_port"], int) or not 1 <= value["listen_port"] <= 65535:
        raise ValueError(f"{path} has port {value['listen_port']!r}; expected 1..65535")
    if not re.fullmatch(r"[a-z0-9-]+(?:\.[a-z0-9-]+)+", value["public_host"]):
        raise ValueError(f"{path} has host {value['public_host']!r}; expected DNS hostname")
    if not re.fullmatch(r"[a-f0-9]{32}", value["device_id"]):
        raise ValueError(f"{path} has device_id {value['device_id']!r}; expected 32 hex digits")
    return TunnelSettings(**{field: value[field] for field in required})


class RemoteTunnel:
    """Keep a reverse SSH forward alive while the desktop control is open."""

    def __init__(self, settings: TunnelSettings) -> None:
        self.settings = settings
        self.stopping = threading.Event()
        self.process: subprocess.Popen[bytes] | None = None
        self.thread = threading.Thread(target=self.run, daemon=True)

    def start(self) -> None:
        """Start the outbound relay; e.g. RemoteTunnel(settings).start()."""
        self.thread.start()

    def stop(self) -> None:
        """Stop forwarding when the desktop window closes; e.g. tunnel.stop()."""
        self.stopping.set()
        if self.process is not None:
            self.process.terminate()
        self.thread.join(timeout=3)

    def command(self) -> list[str]:
        """Build a restricted SSH forward command; e.g. tunnel.command()."""
        destination = f"{self.settings.user}@{self.settings.server}"
        forward = f"{self.settings.listen_host}:{self.settings.listen_port}:127.0.0.1:8765"
        return ["ssh.exe", "-N", "-T", "-o", "BatchMode=yes",
                "-o", "ExitOnForwardFailure=yes", "-o", "ServerAliveInterval=15",
                "-o", "ServerAliveCountMax=3", "-o", "StrictHostKeyChecking=yes",
                "-i", self.settings.key_file, "-R", forward, destination]

    def run(self) -> None:
        """Reconnect after network changes; e.g. thread target run()."""
        while not self.stopping.is_set():
            try:
                self.process = subprocess.Popen(self.command(), stdin=subprocess.DEVNULL,
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                    creationflags=subprocess.CREATE_NO_WINDOW)
                self.process.wait()
            except OSError:
                pass
            self.process = None
            self.stopping.wait(3)
