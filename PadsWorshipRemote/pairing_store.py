"""Persist one trusted phone per notebook without saving its bearer token."""

from __future__ import annotations

import hashlib
import json
import os
import pathlib


def token_digest(token: str) -> str:
    """Hash a random phone token; e.g. token_digest('opaque-token')."""
    return hashlib.sha256(token.encode("utf-8")).hexdigest()


class PairingStore:
    """Keep one notebook-bound phone digest; e.g. PairingStore(path, device_id)."""

    def __init__(self, path: pathlib.Path, device_id: str) -> None:
        self.path = path
        self.device_id = device_id
        self.digest = self.load()

    def load(self) -> str:
        """Read only a digest for this notebook; e.g. load()."""
        if not self.path.exists():
            return ""
        try:
            value = json.loads(self.path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return ""
        if not isinstance(value, dict) or value.get("device_id") != self.device_id:
            return ""
        digest = value.get("digest", "")
        return digest if isinstance(digest, str) and len(digest) == 64 else ""

    def save(self, token: str) -> None:
        """Replace the trusted phone atomically; e.g. save('opaque-token')."""
        digest = token_digest(token)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.path.with_suffix(".tmp")
        temporary.write_text(json.dumps({"device_id": self.device_id,
            "digest": digest}), encoding="utf-8")
        os.replace(temporary, self.path)
        self.digest = digest

    def clear(self) -> None:
        """Revoke the trusted phone; e.g. clear()."""
        self.path.unlink(missing_ok=True)
        self.digest = ""
