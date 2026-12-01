"""Desktop launcher for the Pads Worship phone controller."""

from __future__ import annotations

import socket
import ipaddress
import sys
import threading
import time
import tkinter as tk
import urllib.request

from remote_bridge import BridgeState, PluginServer
from remote_http import PhoneServer
from remote_tunnel import RemoteTunnel, load_tunnel_settings, roaming_directory, tunnel_config_path
from pairing_store import PairingStore


def local_addresses() -> list[str]:
    """Find LAN addresses after joining a phone hotspot; e.g. local_addresses()."""
    preferred = ""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.connect(("1.1.1.1", 80))
            preferred = probe.getsockname()[0]
    except OSError:
        pass
    try:
        entries = socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)
    except socket.gaierror:
        entries = []
    addresses = {item[4][0] for item in entries}
    if preferred:
        addresses.add(preferred)
    private = [item for item in addresses if ipaddress.ip_address(item).is_private
        and not ipaddress.ip_address(item).is_loopback
        and not ipaddress.ip_address(item).is_link_local]
    return sorted(private, key=lambda item: (item != preferred, item))


class RemoteWindow:
    """Show pairing data and connection status; e.g. RemoteWindow(root)."""

    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.copy_feedback_until = 0.0
        settings = load_tunnel_settings()
        appdata = roaming_directory()
        store = PairingStore(appdata / "Pads Worship Remote" / "paired.json",
            settings.device_id if settings else socket.gethostname())
        self.bridge = BridgeState(store)
        self.public_host = settings.public_host if settings else ""
        self.device_id = settings.device_id if settings else ""
        self.tunnel = RemoteTunnel(settings) if settings else None
        self.plugin_server = PluginServer(("127.0.0.1", 8766), self.bridge)
        self.phone_server = PhoneServer(self.bridge, public_host=self.public_host,
            device_id=self.device_id, config_path=tunnel_config_path())
        threading.Thread(target=self.plugin_server.serve_forever, daemon=True).start()
        threading.Thread(target=self.phone_server.serve_forever, daemon=True).start()
        if self.tunnel:
            self.tunnel.start()
        self.build_window()
        self.refresh()
        root.protocol("WM_DELETE_WINDOW", root.withdraw)

    def build_window(self) -> None:
        """Render the local setup steps; e.g. build_window()."""
        self.root.title("Pads Worship · Controle pelo celular")
        self.root.geometry("590x390")
        self.root.minsize(590, 390)
        self.root.configure(bg="#101521")
        self.title = tk.Label(self.root, text="PADS WORSHIP", fg="white", bg="#101521", font=("Segoe UI", 19, "bold"))
        self.title.pack(anchor="w", padx=22, pady=(20, 7))
        self.help = tk.Label(self.root, text="1. Deixe o notebook com internet e abra o VST no REAPER.\n2. Abra o link abaixo no celular e digite o PIN exibido.", fg="#b9c7da", bg="#101521", justify="left", font=("Segoe UI", 11))
        self.help.pack(anchor="w", padx=22)
        self.build_links()
        self.pin = tk.Label(self.root, fg="#ffe263", bg="#101521", font=("Segoe UI", 15, "bold"))
        self.pin.pack(anchor="w", padx=22, pady=(10, 0))
        self.status = tk.Label(self.root, fg="#a9b8c9", bg="#101521", font=("Segoe UI", 11))
        self.status.pack(anchor="w", padx=22, pady=(15, 5))

    def build_links(self) -> None:
        """Give each complete URL its own click target; e.g. build_links()."""
        self.public_link = ""
        self.local_link = ""
        self.public_address = tk.Label(self.root, fg="#6ed6ff", bg="#101521",
            font=("Consolas", 11, "underline"), justify="left", cursor="hand2")
        self.public_address.pack(anchor="w", padx=22, pady=(15, 0))
        self.public_address.bind("<Button-1>", lambda _: self.copy_value(self.public_link))
        self.local_address = tk.Label(self.root, fg="#6ed6ff", bg="#101521",
            font=("Consolas", 11, "underline"), justify="left", cursor="hand2")
        self.local_address.pack(anchor="w", padx=22, pady=(3, 0))
        self.local_address.bind("<Button-1>", lambda _: self.copy_value(self.local_link))

    def refresh(self) -> None:
        """Refresh hotspot addresses and VST status; e.g. refresh()."""
        addresses = local_addresses()
        self.phone_server.local_url = f"http://{addresses[0]}:8765/" if addresses else ""
        if self.phone_server.show_requested.is_set():
            self.phone_server.show_requested.clear()
            self.root.deiconify()
            self.root.lift()
        self.public_link = (f"https://{self.public_host}/d/{self.device_id}/"
            if self.public_host else "")
        self.local_link = f"http://{addresses[0]}:8765" if addresses else ""
        visible = self.public_link.replace("/d/", "/\nd/", 1)
        self.public_address.configure(text=visible or "Sem link público configurado")
        self.local_address.configure(text=self.local_link or "Aguardando Wi-Fi local…")
        self.pin.configure(text=f"PIN de uso único: {self.bridge.current_pin()}")
        connected = self.bridge.snapshot()["connected"]
        if time.monotonic() >= self.copy_feedback_until:
            self.status.configure(text="VST conectado ao REAPER" if connected else "Aguardando VST aberto no REAPER")
        self.root.after(2000, self.refresh)

    def copy_value(self, link: str) -> None:
        """Copy the clicked complete URL; e.g. copy_value('https://example.com')."""
        if not link:
            return
        self.root.clipboard_clear()
        self.root.clipboard_append(link)
        self.copy_feedback_until = time.monotonic() + 5
        self.status.configure(text="Link completo copiado. Agora é só colar.")

def main() -> None:
    """Start the laptop companion; e.g. main()."""
    background = "--background" in sys.argv
    route = "alive" if background else "show"
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:8765/{route}", timeout=0.5) as response:
            if response.status == 200:
                return
    except (OSError, ValueError):
        pass
    root = tk.Tk()
    RemoteWindow(root)
    if background:
        root.withdraw()
    root.mainloop()


if __name__ == "__main__":
    main()
