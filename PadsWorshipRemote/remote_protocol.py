"""Command shape shared by the desktop and public portal."""

from __future__ import annotations

import math

ALLOWED = {"tone", "family", "gain", "play", "drumGain", "arm", "drum", "stop"}


def valid_command(value: object) -> bool:
    """Reject malformed remote commands; e.g. valid_command({'cmd': 'stop'})."""
    if not isinstance(value, dict) or value.get("cmd") not in ALLOWED:
        return False
    command = value["cmd"]
    if command == "stop":
        return True
    numeric = value.get("value")
    if command in {"arm", "drumGain", "tone"}:
        return isinstance(numeric, (bool, int, float)) and math.isfinite(numeric)
    if command == "drum":
        return isinstance(value.get("slot"), int) and 0 <= value["slot"] < 12
    return (isinstance(value.get("slot"), int) and 0 <= value["slot"] < 4
            and isinstance(numeric, (bool, int, float)) and math.isfinite(numeric))
